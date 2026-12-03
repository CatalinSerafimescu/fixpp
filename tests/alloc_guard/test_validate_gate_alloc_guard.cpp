// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/alloc_guard/test_validate_gate_alloc_guard.cpp
//
// 041-validation-gate-wiring: alloc-guard witness for the validate-ON
// (validate_inbound_messages=true) hot path.  Closes the blind spot in the
// existing alloc-guard suite: the prior cells exercised the validation-OFF
// default path only and could not detect a per-message coroutine-frame heap
// allocation if validate_inbound_ were (re-)introduced as an asio::awaitable<>.
//
// WHAT IS MEASURED
// ----------------
// The production path in validate_inbound_() (session.cpp):
//   (1) Framer::feed()               — stack-local pmr_carry_buffer
//   (2) Parser<Index>::parse()       — PMR-arena backed (vg_buf: stack array)
//   (3) Validator::validate()        — zero-heap per [2b §6.5] spec
//
// All three steps are bounded to stack-local arenas in the synchronous helper.
// The awaitable-frame regression: when validate_inbound_ was an asio::awaitable<>
// (pre-simplify-triage), co_await created a heap-allocated coroutine frame
// (~hundreds of bytes via operator new) detectable by mallocnesia.  After the
// synchronous rewrite there is NO heap allocation on this path.
//
// DISCRIMINATION
// --------------
// If validate_inbound_ were re-introduced as an awaitable coroutine, the measured
// window would intercept the coroutine-frame allocation (global operator new) and
// the mallocnesia interceptor would exit 1 → ctest FAILS.  The test discriminates
// the regression because only the synchronous form avoids the heap alloc.
//
// MECHANISM
// ---------
// The test replicates the sequence in validate_inbound_():
//   - the session's parse buffer B(L) at the default L, from the session's own formula
//     (src/session/parse_capacity.hpp), allocated before main as open() allocates it
//     before any frame; the parse runs under the entry cap N(L) with an up-front
//     reserve (093-inbound-frame-dispositions, data-model E-2, re-based this from a
//     stack array)
//   - Framer + pmr_carry_buffer on the stack
//   - Parser<Index>::parse() using the arena
//   - dictionary_driven_validator::validate() using a scratch arena
// All arenas have null_memory_resource() upstream so any over-run is a hard
// failure rather than a heap fall-back that hides an alloc.
//
// Run under mallocnesia via tools/check_alloc.py:
// clang-format off
//   python3 tools/check_alloc.py --binary build/linux-clang-debug/bin/test_validate_gate_alloc_guard
// clang-format on
//
// [041-validation-gate-wiring; const §VIII.5; data-model E-4; SC-005]

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fixpp/core/error.hpp>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/load_any.hpp>
#include <fixpp/dict/table_view.hpp>
#include <fixpp/wire/framer.hpp>
#include <fixpp/wire/parser.hpp>
#include <fixpp/wire/validator.hpp>
#include <initializer_list>
#include <memory_resource>
#include <new>
#include <string>
#include <string_view>
#include <vector>

#include "../support/msvc_debug_arena_skip.hpp"
#include "support/validation_test_dictionary.hpp"

// mallocnesia provides these markers at runtime. They are weak UNDEFINED
// declarations (no body) so they become PLT-routed dynamic symbols the
// LD_PRELOAD interceptor can interpose; a local definition would bind
// intra-executable and silently disable interception (item 13, 2026-06-19).
#include "session/parse_capacity.hpp"  // 093 E-2: B(L) and N(L), the session's formula
#include "support/alloc_guard_markers.hpp"

// ── Sanitizer-detection guard ─────────────────────────────────────────────────
//
// ASan and TSan ship their own strong operator new/delete replacements.  Under
// those sanitizers our TU-local replacement conflicts:
//   - ASan: operator new allocates via ASan's allocator; our operator delete
//     calls std::free directly → runtime alloc-dealloc-mismatch abort.
//   - TSan: multiply-defined operator new at link time.
// Under MSan the same conflict applies.
//
// Detection follows the established pattern in
// tests/session/test_business_messages_build.cpp: clang exposes
// __has_feature(address_sanitizer/thread_sanitizer/memory_sanitizer); GCC
// defines __SANITIZE_ADDRESS__/__SANITIZE_THREAD__ directly.
//
// When FIXPP_SANITIZER_REPLACES_NEW is 1:
//   - The TU-local operator new/delete replacements are compiled out.
//   - The g_arming / g_new_count statics are compiled out.
//   - LongMsgTypeNoGlobalHeapAlloc skips the count assertion (GTEST_SKIP) but
//     still runs the validation-correctness path so the cell is not inert.
//   - mallocnesia remains the CI-tier cross-check on the alloc-guard window.
//   - UBSan is unaffected and keeps the full witness.
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer) || \
    __has_feature(memory_sanitizer)
#define FIXPP_SANITIZER_REPLACES_NEW 1
#endif
#endif
#if !defined(FIXPP_SANITIZER_REPLACES_NEW) && \
    (defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__))
#define FIXPP_SANITIZER_REPLACES_NEW 1
#endif
#ifndef FIXPP_SANITIZER_REPLACES_NEW
#define FIXPP_SANITIZER_REPLACES_NEW 0
#endif

// ── TU-local global operator new counter ─────────────────────────────────────
//
// WHY: historically mallocnesia was inert for the alloc-guard window because the
// test binary's alloc_guard_start/end markers were locally-defined (not dynamic
// symbols), so the LD_PRELOAD interceptor could not arm itself.  That marker bug
// is now FIXED (item 13, 2026-06-19): the markers are weak UNDEFINED symbols and
// mallocnesia arms correctly (RED-injection proven).  This TU-local counter is
// retained as a sanitizer-independent local cross-check that needs no LD_PRELOAD
// and also catches std::string's global operator new, which counting_resource
// (PMR-scoped) cannot.
//
// This TU-local replacement of operator new/delete intercepts ALL global
// allocations unconditionally, so it catches std::string{msg_type} constructed
// inside table_view::field_valid_for / required_fields (the pre-fix P1 bug).
// It is the deterministic local discriminator; mallocnesia enforcement is CI-side.
//
// The g_arming flag ensures that only the explicitly armed window is counted;
// setup and warm-up allocations (std::string / std::vector construction before
// the window) are not measured.  The flag is set/cleared by the owning test cell,
// never by the operator-new body itself (no re-entrant logic needed).
//
// Both g_arming and g_new_count are constant-initialized (trivial types at
// namespace scope), so they are safe to read from operator new during dynamic
// initialisation of other TUs (g_arming == false at that point).
//
// Compiled out under ASan/TSan/MSan (FIXPP_SANITIZER_REPLACES_NEW == 1) because
// those sanitizers supply their own operator new/delete and our replacement
// conflicts (alloc-dealloc-mismatch / link multiply-defined).  See guard above.

#if !FIXPP_SANITIZER_REPLACES_NEW

static std::atomic<std::size_t> g_new_count{0};
static bool g_arming = false;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

// Full replacement set: new + new[] + delete + delete[] (sized and unsized).
// Uses std::malloc/std::free to avoid re-entrant operator new calls.
// NOLINTNEXTLINE(cert-dcl58-cpp) — replacing global operator new/delete is intentional here
void* operator new(std::size_t n) {
    if (g_arming) {
        g_new_count.fetch_add(1, std::memory_order_relaxed);
    }
    void* p = std::malloc(n);
    if (!p) throw std::bad_alloc{};
    return p;
}

// NOLINTNEXTLINE(cert-dcl58-cpp)
void* operator new[](std::size_t n) {
    if (g_arming) {
        g_new_count.fetch_add(1, std::memory_order_relaxed);
    }
    void* p = std::malloc(n);
    if (!p) throw std::bad_alloc{};
    return p;
}

// GCC's -Wmismatched-new-delete pairs std::free with the STANDARD operator new;
// it cannot see that the replacement operator new above allocates with
// std::malloc, so the matching std::free below is flagged although it is correct.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
// NOLINTNEXTLINE(cert-dcl58-cpp)
void operator delete(void* p) noexcept { std::free(p); }

// NOLINTNEXTLINE(cert-dcl58-cpp)
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

// NOLINTNEXTLINE(cert-dcl58-cpp)
void operator delete[](void* p) noexcept { std::free(p); }

// NOLINTNEXTLINE(cert-dcl58-cpp)
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

#endif  // !FIXPP_SANITIZER_REPLACES_NEW

namespace {

using fixpp::wire::access_mode;
using fixpp::wire::dictionary_driven_validator;
using fixpp::wire::Framer;
using fixpp::wire::Parser;
using fixpp::wire::pmr_carry_buffer;

// The parse buffer validate_inbound_() parses over (093, data-model E-2). A bad_alloc
// while building it before main aborts the binary, which fails the run.
constexpr std::uint32_t kLimit = fixpp::session::kDefaultInboundLimit;
// NOLINTNEXTLINE(bugprone-throwing-static-initialization,cert-err58-cpp,cppcoreguidelines-avoid-non-const-global-variables)
std::vector<std::byte> g_parse_buffer(fixpp::session::detail::parse_capacity::buffer_bytes(kLimit));

// The parse's entry cap and reserve, as validate_inbound_() passes them.
fixpp::wire::OffsetTable::Config parse_config() {
    return {.max_offset_entries = fixpp::session::detail::parse_capacity::entry_cap_for(kLimit)};
}
std::size_t parse_reserve(std::size_t frame_size) {
    return fixpp::session::detail::parse_capacity::reserve_for(
        fixpp::session::detail::parse_capacity::entry_cap_for(kLimit), frame_size);
}

// Arena sizes matching validate_inbound_() in session.cpp.
constexpr std::size_t kCarryArena = 512;
constexpr std::size_t kScratchArena = 512;

// Build a CheckSum-correct FIX 4.2 conformant Heartbeat(35=0) frame.
// Heartbeat is an admin message with no required body fields beyond header.
// This is a small frame (~80 bytes) — the alloc-guard proves the validate path
// is stack-only regardless of frame size (the parse arena is pre-allocated).
std::vector<std::byte> make_heartbeat_frame(std::string_view begin_string, std::uint32_t seq,
                                            std::string_view sender, std::string_view target) {
    std::string body;
    body += "35=0\x01";
    body += "34=" + std::to_string(seq) + "\x01";
    body += "49=" + std::string(sender) + "\x01";
    body += "52=20240101-00:00:00.000\x01";
    body += "56=" + std::string(target) + "\x01";

    std::string hdr;
    hdr += "8=" + std::string(begin_string) + "\x01";
    hdr += "9=" + std::to_string(body.size()) + "\x01";

    std::string full = hdr + body;
    unsigned int cs = 0;
    for (unsigned char c : full) {
        cs += c;
    }
    cs &= 0xFFU;
    char csbuf[4];
    std::snprintf(csbuf, sizeof(csbuf), "%03u", cs);
    full += "10=" + std::string(csbuf) + "\x01";

    std::vector<std::byte> frame;
    frame.reserve(full.size());
    for (char c : full) {
        frame.push_back(static_cast<std::byte>(c));
    }
    return frame;
}

// ── ValidateGateAllocGuard / HotPathNoGlobalHeapAlloc ─────────────────────────
//
// Replicates the exact sequence of validate_inbound_() (session.cpp) with
// stack-local arenas.  The measured window covers one parse→validate cycle on a
// conformant Heartbeat(35=0) frame.
//
// WARM-UP PASS:
//   Drives one parse→validate round BEFORE the guard markers.  This primes any
//   one-time lazy-init data in the Framer/Parser (vtable resolves, STL
//   thread-local storage, etc.).  The warm-up round may allocate; only the
//   MEASURED round is zero-heap.
//
// MEASURED WINDOW (alloc_guard_start … alloc_guard_end):
//   One conformant Heartbeat frame is validated.  All storage is drawn from the
//   stack-local arenas built BEFORE the markers.  Under mallocnesia the window
//   must produce zero intercepted malloc/calloc/realloc calls.
//
// DISCRIMINATION:
//   If validate_inbound_() were re-written as an asio::awaitable<> and the
//   caller used co_await, the coroutine promise/frame would be heap-allocated
//   (operator new) in the measured window → mallocnesia intercepts it → test
//   fails.  The synchronous form eliminates this allocation.
TEST(ValidateGateAllocGuard, HotPathNoGlobalHeapAlloc) {
    FIXPP_SKIP_ON_MSVC_DEBUG_ARENA();
    // ── Build dictionary + validator BEFORE the guard markers ─────────────────
    auto dict_ptr = fixpp::test_support::make_validation_test_dictionary();
    ASSERT_NE(dict_ptr, nullptr) << "dictionary build failed";

    auto tv = dict_ptr->as_table_view();
    dictionary_driven_validator validator{tv};

    // ── Build the conformant frame BEFORE the guard markers ───────────────────
    // Heartbeat(35=0) with required header fields only.  All defined fields are
    // present (the test dict marks SendingTime(52) as required); no extra tags.
    auto frame = make_heartbeat_frame("FIX.4.2", 1, "TW", "ISLD");
    ASSERT_FALSE(frame.empty());

    // ── Helper lambda: one parse→validate round ──────────────────────────────
    // Mirrors validate_inbound_(): Framer + carry on the stack, parse into a
    // monotonic_buffer_resource over the parse buffer, validate with a scratch mr.
    // null_memory_resource() upstream ensures any arena over-run is a hard fail
    // (bad_alloc from the PMR) rather than a silent global-heap fall-back.
    auto run_validate = [&]() -> bool {
        std::pmr::monotonic_buffer_resource vg_mr{g_parse_buffer.data(), g_parse_buffer.size(),
                                                  std::pmr::null_memory_resource()};
        std::array<std::byte, kCarryArena> vg_carry_store{};
        std::pmr::monotonic_buffer_resource vg_carry_mr{
            vg_carry_store.data(), vg_carry_store.size(), std::pmr::null_memory_resource()};
        pmr_carry_buffer vg_carry{vg_carry_store.size(), &vg_carry_mr};

        Framer vg_framer;
        std::array<fixpp::wire::frame_view, 1> vg_out{};
        auto vg_feed = vg_framer.feed(std::span<const std::byte>{frame.data(), frame.size()},
                                      vg_carry, std::span<fixpp::wire::frame_view>{vg_out});
        if (!vg_feed || vg_feed->empty()) {
            return false;
        }

        Parser<access_mode::Index> vg_parser;
        std::array<std::byte, kScratchArena> vg_scratch_buf{};
        std::pmr::monotonic_buffer_resource vg_scratch_mr{
            vg_scratch_buf.data(), vg_scratch_buf.size(), std::pmr::null_memory_resource()};
        auto vg_mv_r = vg_parser.parse((*vg_feed)[0], &vg_mr, parse_config(),
                                       parse_reserve((*vg_feed)[0].bytes().size()));
        if (!vg_mv_r) {
            return false;
        }

        auto val_r = validator.validate(*vg_mv_r, &vg_scratch_mr, nullptr);
        // Conformant Heartbeat: must validate cleanly (no error).
        return val_r.has_value();
    };

    // ── Warm-up pass ──────────────────────────────────────────────────────────
    // Drive one round before the guard markers to prime any lazy-init paths
    // (Framer internal buffers, Parser template instantiation caches, etc.).
    bool warmup_ok = run_validate();
    ASSERT_TRUE(warmup_ok) << "warm-up parse+validate failed — conformant Heartbeat must pass";

    // ── Measured window ────────────────────────────────────────────────────────
    // Under mallocnesia, any call to malloc/calloc/realloc inside this window
    // increments the interceptor's counter.  Zero is the required outcome.
    bool measured_ok = false;
    if (alloc_guard_start) alloc_guard_start();
    measured_ok = run_validate();
    if (alloc_guard_end) alloc_guard_end();

    // ── Post-guard assertions (always run, even without mallocnesia) ──────────
    EXPECT_TRUE(measured_ok)
        << "measured parse+validate failed — conformant Heartbeat must pass validation";
}

// ── ValidateGateAllocGuard / LongMsgTypeNoGlobalHeapAlloc ─────────────────────
//
// P1-fix witness (gate-b/r1): proves that field_valid_for/required_fields do NOT
// heap-allocate when the MsgType is LONGER than SSO on any standard stdlib
// (libstdc++ SSO ~15, libc++ SSO ~22 — this test uses a 31-char MsgType, which
// exceeds both). Pre-fix, table_view::field_valid_for() and required_fields()
// constructed a std::string{msg_type} temporary per call, causing a heap alloc
// for every validated field on the hot path and risking std::terminate() on
// bad_alloc inside the noexcept methods. Post-fix (transparent string_hash +
// std::equal_to<>), the .find(string_view) call is allocation-free.
//
// DISCRIMINATION (TU-local operator-new counter — the load-bearing gate):
//   The g_new_count / g_arming mechanism intercepts ALL global operator new calls
//   regardless of mallocnesia availability (see file-top comment on WHY).
//   Pre-fix: std::string{msg_type} constructs a 31-char heap string for each
//   field_valid_for call (8 calls, one per tag) + one required_fields call →
//   g_new_count > 0 → ASSERT_EQ FAILS (RED confirmed 2026-06-16: count == 9).
//   Post-fix: .find(string_view) with transparent hash → 0 allocations →
//   g_new_count == 0 → ASSERT_EQ PASSES (GREEN confirmed 2026-06-16: count == 0).
//
//   mallocnesia + counting_resource assertions are retained (belt-and-suspenders;
//   mallocnesia is now discriminating locally too after the item-13 marker fix).
//
// The table_view is built locally (not via the XML loader) so this test is
// fully self-contained and independent of validation_test_dictionary.hpp.
// It drives the real validator.validate() path, not a proxy, so the alloc-guard
// window covers field_valid_for (called once per field) AND required_fields
// (called once per message).
//
// [gate-b/r1 FIX-1 witness; const §VIII.5 / §XV.1; P3 fold-in]
TEST(ValidateGateAllocGuard, LongMsgTypeNoGlobalHeapAlloc) {
    FIXPP_SKIP_ON_MSVC_DEBUG_ARENA();
    // 31-char MsgType: exceeds SSO on libstdc++ (~15) and libc++ (~22).
    // "CustomAppMessageTypeXYZ12345678" is exactly 31 chars.
    constexpr std::string_view kLongMsgType = "CustomAppMessageTypeXYZ12345678";
    static_assert(kLongMsgType.size() == 31,
                  "MsgType must exceed both libstdc++ SSO (~15) and libc++ SSO (~22)");

    // ── Build a local table_view for kLongMsgType ─────────────────────────────
    // Inline build: no XML loader, no heap-alloc on the lookup path.
    // The validator calls field_valid_for(msg_type, tag) for EVERY field in the
    // parsed message, including framing tags (8, 9, 10, 35). We must declare them
    // all as valid for kLongMsgType, otherwise the unexpected-tag check fires.
    fixpp::dict::table_view_builder tvb;
    // Framing tags — always present in every FIX frame (8, 9, 35, 10).
    tvb.add_valid(kLongMsgType, 8);   // BeginString
    tvb.add_valid(kLongMsgType, 9);   // BodyLength
    tvb.add_valid(kLongMsgType, 10);  // CheckSum
    tvb.add_valid(kLongMsgType, 35);  // MsgType
    // Required header fields for kLongMsgType.
    tvb.add_required(kLongMsgType, 34);  // MsgSeqNum
    tvb.add_required(kLongMsgType, 49);  // SenderCompID
    tvb.add_required(kLongMsgType, 52);  // SendingTime
    tvb.add_required(kLongMsgType, 56);  // TargetCompID
    fixpp::dict::table_view const tv = std::move(tvb).build();

    fixpp::wire::dictionary_driven_validator validator{tv};

    // ── Build a conformant frame with the 32-char MsgType ─────────────────────
    // Body: 35=<kLongMsgType>, then the required tags.
    // All strings are stack-only here; this frame is built before the markers.
    std::string body;
    body += "35=";
    body += kLongMsgType;
    body += '\x01';
    body += "34=1\x01";
    body += "49=SENDER\x01";
    body += "52=20240101-00:00:00.000\x01";
    body += "56=TARGET\x01";

    std::string hdr;
    hdr += "8=FIX.4.2\x01";
    hdr += "9=" + std::to_string(body.size()) + '\x01';

    std::string full = hdr + body;
    unsigned int cs = 0;
    for (unsigned char c : full) {
        cs += c;
    }
    cs &= 0xFFU;
    char csbuf[4];
    std::snprintf(csbuf, sizeof(csbuf), "%03u", cs);
    full += "10=" + std::string(csbuf) + '\x01';

    std::vector<std::byte> frame_bytes;
    frame_bytes.reserve(full.size());
    for (char c : full) {
        frame_bytes.push_back(static_cast<std::byte>(c));
    }
    ASSERT_FALSE(frame_bytes.empty());

    // ── Helper lambda: one parse→validate round ───────────────────────────────
    auto run_long_validate = [&]() -> bool {
        std::pmr::monotonic_buffer_resource vg_mr{g_parse_buffer.data(), g_parse_buffer.size(),
                                                  std::pmr::null_memory_resource()};
        std::array<std::byte, kCarryArena> vg_carry_store{};
        std::pmr::monotonic_buffer_resource vg_carry_mr{
            vg_carry_store.data(), vg_carry_store.size(), std::pmr::null_memory_resource()};
        fixpp::wire::pmr_carry_buffer vg_carry{vg_carry_store.size(), &vg_carry_mr};

        Framer vg_framer;
        std::array<fixpp::wire::frame_view, 1> vg_out{};
        auto vg_feed =
            vg_framer.feed(std::span<const std::byte>{frame_bytes.data(), frame_bytes.size()},
                           vg_carry, std::span<fixpp::wire::frame_view>{vg_out});
        if (!vg_feed || vg_feed->empty()) {
            return false;
        }

        Parser<access_mode::Index> vg_parser;
        std::array<std::byte, kScratchArena> vg_scratch_buf{};
        std::pmr::monotonic_buffer_resource vg_scratch_mr{
            vg_scratch_buf.data(), vg_scratch_buf.size(), std::pmr::null_memory_resource()};
        auto vg_mv_r = vg_parser.parse((*vg_feed)[0], &vg_mr, parse_config(),
                                       parse_reserve((*vg_feed)[0].bytes().size()));
        if (!vg_mv_r) {
            return false;
        }

        auto val_r = validator.validate(*vg_mv_r, &vg_scratch_mr, nullptr);
        return val_r.has_value();
    };

    // ── Warm-up pass (before markers, may allocate) ───────────────────────────
    bool warmup_ok = run_long_validate();
    ASSERT_TRUE(warmup_ok) << "warm-up parse+validate failed for long-MsgType frame";

    // ── Measured window ────────────────────────────────────────────────────────
    // PRIMARY gate: TU-local operator-new counter (g_arming / g_new_count).
    // Arm the counter, run one parse→validate cycle, disarm, assert zero.
    // Pre-fix (std::string{msg_type} temporary in field_valid_for / required_fields):
    //   count == 9 (8 field_valid_for calls × 1 alloc each + 1 required_fields)
    //   → ASSERT_EQ FAILS → RED (confirmed 2026-06-16).
    // Post-fix (transparent string_hash, .find(string_view)):
    //   count == 0 → ASSERT_EQ PASSES → GREEN (confirmed 2026-06-16).
    //
    // Under ASan/TSan/MSan: the TU-local operator new replacement is compiled out
    // (FIXPP_SANITIZER_REPLACES_NEW == 1) so we cannot count allocations here.
    // We still run the validation-correctness path to keep the cell non-inert;
    // the count assertion is skipped with GTEST_SKIP.  mallocnesia remains the
    // CI-tier cross-check on the alloc-guard window.
    //
    // SECONDARY gate: mallocnesia LD_PRELOAD (alloc_guard_start/end markers).
    // Now discriminating: the markers are weak UNDEFINED symbols (item 13,
    // 2026-06-19) so the interceptor arms; the TU-local operator-new counter
    // below is retained as a sanitizer-independent local cross-check.
#if !FIXPP_SANITIZER_REPLACES_NEW
    g_new_count.store(0, std::memory_order_relaxed);
    g_arming = true;
#endif
    if (alloc_guard_start) alloc_guard_start();
    bool measured_ok = run_long_validate();
    if (alloc_guard_end) alloc_guard_end();
#if !FIXPP_SANITIZER_REPLACES_NEW
    g_arming = false;
    std::size_t global_new_count = g_new_count.load(std::memory_order_relaxed);
#endif

    EXPECT_TRUE(measured_ok)
        << "measured parse+validate failed for long-MsgType — conformant frame must pass";

#if !FIXPP_SANITIZER_REPLACES_NEW
    // PRIMARY alloc-guard assertion: zero global operator new calls in the window.
    // This is the discriminating gate for the transparent-hash P1 fix.
    ASSERT_EQ(global_new_count, std::size_t{0})
        << "global operator new fired " << global_new_count
        << " time(s) during parse+validate with 31-char MsgType — "
           "table_view lookups must not construct std::string temporaries "
           "(post-fix: transparent string_hash / std::equal_to<> on valid_/required_ maps)";
#else
    GTEST_SKIP() << "operator-new replacement disabled under sanitizers (ASan/TSan/MSan own "
                    "the allocator) — count assertion skipped; mallocnesia is the CI-tier gate";
#endif
}

}  // namespace

// ── ValidateGateAllocGuard / W2WrongLevelEndingNoGlobalHeapAlloc ─────────────────────────────────
//
// W2 D-666-2 (fixpp#666; .specify/665-736-group-context.md §12 item 11): the root scanner's new
// probes, the three-bit accessor and the root-scalar store, on the validate() path after a parse.
// Two tables:
//   (a) FIX 4.4 D (FIXPP_DICT_DATA_DIR) with §5.5 item 4's frames: a count tag refused at the
//       root (802; 457 after a complete NoPartyIDs instance), a count not met, and a registered
//       root and nested group. "D" fits every standard library's small-string buffer, so these
//       frames measure the whole path but cannot show a probe that builds an owned key.
//   (b) a hand-built table whose message type is 32 characters: one frame the root-scalar store
//       accepts (step 3) and one it refuses (step 4), both reaching the probe, which would
//       allocate here if it built an owned group_ctx_key.
// Each frame is validated once before the window and once inside it, under the TU-local
// counter; its verdict is asserted after the window.
namespace {

struct w2_verdict {
    bool ran = false;
    bool ok = false;
    fixpp::core::error err{};
    std::uint16_t ref_tag = 0;
};

std::vector<std::byte> w2_frame(std::string_view begin_string, std::string const& body) {
    std::string full = "8=" + std::string(begin_string) + "\x01" +
                       "9=" + std::to_string(body.size()) + "\x01" + body;
    unsigned int cs = 0;
    for (unsigned char c : full) {
        cs += c;
    }
    cs &= 0xFFU;
    char csbuf[4];
    std::snprintf(csbuf, sizeof(csbuf), "%03u", cs);
    full += "10=" + std::string(csbuf) + "\x01";
    std::vector<std::byte> frame;
    frame.reserve(full.size());
    for (char c : full) {
        frame.push_back(static_cast<std::byte>(c));
    }
    return frame;
}

// One parse→validate round as validate_inbound_() runs it (the arenas of the cells above).
w2_verdict w2_validate(dictionary_driven_validator const& validator,
                       std::vector<std::byte> const& frame) {
    w2_verdict out;
    std::pmr::monotonic_buffer_resource vg_mr{g_parse_buffer.data(), g_parse_buffer.size(),
                                              std::pmr::null_memory_resource()};
    std::array<std::byte, kCarryArena> vg_carry_store{};
    std::pmr::monotonic_buffer_resource vg_carry_mr{vg_carry_store.data(), vg_carry_store.size(),
                                                    std::pmr::null_memory_resource()};
    pmr_carry_buffer vg_carry{vg_carry_store.size(), &vg_carry_mr};
    Framer vg_framer;
    std::array<fixpp::wire::frame_view, 1> vg_out{};
    auto vg_feed = vg_framer.feed(std::span<const std::byte>{frame.data(), frame.size()}, vg_carry,
                                  std::span<fixpp::wire::frame_view>{vg_out});
    if (!vg_feed || vg_feed->empty()) {
        return out;
    }
    Parser<access_mode::Index> vg_parser;
    std::array<std::byte, kScratchArena> vg_scratch_buf{};
    std::pmr::monotonic_buffer_resource vg_scratch_mr{vg_scratch_buf.data(), vg_scratch_buf.size(),
                                                      std::pmr::null_memory_resource()};
    auto vg_mv_r = vg_parser.parse((*vg_feed)[0], &vg_mr, parse_config(),
                                   parse_reserve((*vg_feed)[0].bytes().size()));
    if (!vg_mv_r) {
        return out;
    }
    out.ran = true;
    auto const r = validator.validate(*vg_mv_r, &vg_scratch_mr, &out.ref_tag);
    out.ok = r.has_value();
    if (!r) {
        out.err = r.error();
    }
    return out;
}

struct w2_case {
    char const* name;
    std::vector<std::byte> frame;
    bool ok;
    fixpp::core::error err;
    std::uint16_t ref_tag;
};

// Validates each case once outside the window and once inside it; returns the window's count of
// global operator new calls (0 under a sanitizer, which owns the allocator).
std::size_t w2_measure(dictionary_driven_validator const& validator,
                       std::vector<w2_case> const& cases) {
    for (auto const& c : cases) {
        auto const warm = w2_validate(validator, c.frame);
        EXPECT_TRUE(warm.ran) << c.name << ": warm-up parse";
    }
    std::vector<w2_verdict> got(cases.size());
#if !FIXPP_SANITIZER_REPLACES_NEW
    g_new_count.store(0, std::memory_order_relaxed);
    g_arming = true;
#endif
    if (alloc_guard_start) alloc_guard_start();
    for (std::size_t i = 0; i < cases.size(); ++i) {
        got[i] = w2_validate(validator, cases[i].frame);
    }
    if (alloc_guard_end) alloc_guard_end();
#if !FIXPP_SANITIZER_REPLACES_NEW
    g_arming = false;
    std::size_t const count = g_new_count.load(std::memory_order_relaxed);
#else
    std::size_t const count = 0;
#endif
    for (std::size_t i = 0; i < cases.size(); ++i) {
        auto const& c = cases[i];
        EXPECT_TRUE(got[i].ran) << c.name << ": parse inside the window";
        EXPECT_EQ(got[i].ok, c.ok) << c.name;
        if (!c.ok) {
            EXPECT_EQ(got[i].err, c.err) << c.name;
            EXPECT_EQ(got[i].ref_tag, c.ref_tag) << c.name;
        }
    }
    return count;
}

}  // namespace

TEST(ValidateGateAllocGuard, W2WrongLevelEndingNoGlobalHeapAlloc) {
    FIXPP_SKIP_ON_MSVC_DEBUG_ARENA();
    using fixpp::core::error;

    // (a) FIX 4.4 D: its required fields, each with a value its type and enum domain accept.
    std::pmr::monotonic_buffer_resource dict_mr;
    auto const d44 =
        fixpp::dict::load_any(std::filesystem::path{FIXPP_DICT_DATA_DIR} / "FIX44.xml", &dict_mr);
    auto const tv44 = d44.as_table_view();
    dictionary_driven_validator const v44{tv44};
    std::string skeleton = "35=D\x01";
    for (auto const t : tv44.required_fields("D")) {
        if (t == 8 || t == 9 || t == 10 || t == 35) {
            continue;
        }
        std::string value = "x";
        if (auto const codes = d44.enum_values(t); !codes.empty()) {
            value = std::string{codes.front().value};
        } else {
            switch (tv44.field_type_of_with_framing(t)) {
                case fixpp::dict::field_type::Int:
                case fixpp::dict::field_type::Float:
                case fixpp::dict::field_type::Length:
                    value = "1";
                    break;
                case fixpp::dict::field_type::Char:
                    value = "Y";
                    break;
                default:
                    break;
            }
        }
        skeleton += std::to_string(t) + "=" + value + "\x01";
    }
    std::vector<w2_case> const fix44{{"802 at the root",
                                      w2_frame("FIX.4.4", skeleton + "802=2\x01"
                                                                     "523=x\x01"),
                                      false, error::wire_unexpected_tag, 802},
                                     {"457 after a complete NoPartyIDs instance",
                                      w2_frame("FIX.4.4", skeleton + "453=1\x01"
                                                                     "448=a\x01"
                                                                     "457=1\x01"
                                                                     "458=x\x01"),
                                      false, error::wire_unexpected_tag, 457},
                                     {"count not met",
                                      w2_frame("FIX.4.4", skeleton + "453=2\x01"
                                                                     "448=a\x01"
                                                                     "457=1\x01"
                                                                     "458=x\x01"),
                                      false, error::wire_required_field_missing, 448},
                                     {"registered root group",
                                      w2_frame("FIX.4.4", skeleton + "453=1\x01"
                                                                     "448=a\x01"),
                                      true, error{}, 0},
                                     {"registered nested group",
                                      w2_frame("FIX.4.4", skeleton + "453=1\x01"
                                                                     "448=a\x01"
                                                                     "802=1\x01"
                                                                     "523=x\x01"),
                                      true, error{}, 0}};
    std::size_t const fix44_count = w2_measure(v44, fix44);

    // (b) The 32-character message type: 600 is a group at its root with member 601; 601 is a
    // count tag only under [600]; 602 is a count tag only at another message and is declared a
    // root-level field of this one.
    constexpr std::string_view kLong = "W2-MSGTYPE-OF-32-CHARACTERS-0001";
    static_assert(kLong.size() == 32);
    std::vector<std::uint16_t> const under_600{600};
    fixpp::dict::table_view_builder b;
    for (std::uint16_t const t :
         std::initializer_list<std::uint16_t>{8, 9, 10, 35, 58, 600, 601, 602, 610, 620}) {
        b.add_valid(kLong, t);
    }
    b.set_group_first_ctx(kLong, {}, 600, 610)
        .add_group_member_ctx(kLong, {}, 600, 601)
        .set_group_first_ctx(kLong, under_600, 601, 620)
        .set_group_first_ctx("OTHER", {}, 602, 610)
        .add_root_scalar(kLong, 602);
    auto const tv_long = std::move(b).build();
    dictionary_driven_validator const v_long{tv_long};
    std::string const head = "35=" + std::string{kLong} + "\x01";
    std::vector<w2_case> const long_type{{"root-scalar store: declared",
                                          w2_frame("FIX.4.4", head + "602=2\x01"
                                                                     "58=t\x01"),
                                          true, error{}, 0},
                                         {"root-scalar store: not declared",
                                          w2_frame("FIX.4.4", head + "601=1\x01"
                                                                     "58=t\x01"),
                                          false, error::wire_unexpected_tag, 601}};
    std::size_t const long_count = w2_measure(v_long, long_type);

#if !FIXPP_SANITIZER_REPLACES_NEW
    EXPECT_EQ(fix44_count, std::size_t{0}) << "FIX 4.4 D frames: global operator new in the window";
    EXPECT_EQ(long_count, std::size_t{0})
        << "32-character message type: global operator new in the window";
#else
    (void)fix44_count;
    (void)long_count;
    GTEST_SKIP() << "operator-new replacement disabled under sanitizers; mallocnesia is the gate";
#endif
}
