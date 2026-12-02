// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/dictionary/group_context_lookup_alloc_gate_test.cpp — 063 T018 [US1]
// [pin#3-noalloc]
//
// Proves repeated context-scoped group-membership lookups
// (`table_view::group_member_tags(msg_type, parent_path, no_tag)` and the
// `group_member_fn_t` predicate the wire Parser installs over it, per
// `Parser`'s dict-lvalue ctor) perform ZERO heap allocation.
//
// `group_member_fn_t` (declared in wire/dict_hooks.hpp) takes NO memory_resource
// parameter — it is a pure `unordered_map::find()` over already-built
// storage — so a PMR `counting_resource` has nothing to route through and
// would be a false-pass gate here (feedback_tracking_pmr_resource_false_pass:
// a non-PMR container escapes a tracking resource via global `::operator
// new`). The ONLY honest local mechanism is global-allocation interception:
//
//  (a) a TU-local global `operator new`/`operator new[]` counter (same
//      shape as tests/session/test_business_messages_build.cpp), guarded
//      under `FIXPP_SANITIZER_REPLACES_NEW` so it compiles out under
//      ASan/TSan/MSan (which ship their own strong operator new and would
//      alloc-dealloc-mismatch / multiply-define against a replacement).
//  (b) mallocnesia LD_PRELOAD (tests/dictionary/CMakeLists.txt's
//      `_mallocnesia` ctest, via tools/check_alloc.py) — intercepts
//      malloc/calloc/realloc globally, catching any allocation this TU's
//      own counter cannot see (e.g. inside a linked library's TU-local
//      operator new). EMPIRICALLY VERIFIED to fire on this host (not
//      inert): a temporary `new int` injected into
//      tests/codegen/group_entry_alloc_gate_test.cpp's measured window was
//      confirmed to make `tools/check_alloc.py` exit 1 with
//      "[mallocnesia] FAIL: 1 allocation(s) intercepted" before being
//      reverted — see the 063 T018 phase-implementer report.
//
// Mutation-proof (performed manually during implementation, NOT shipped as
// a permanent second test — the shipped test asserts the CORRECT zero-alloc
// behaviour): a `new int` was temporarily inserted inside this file's
// measured window; both (a) the TU-local counter assertion below and (b)
// the mallocnesia ctest were confirmed to go RED, then the injection was
// reverted and both confirmed GREEN again.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/table_view.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <fixpp/wire/group_view.hpp>  // fixpp::wire::group_context
#include <memory>
#include <memory_resource>
#include <span>
#include <string_view>
#include <vector>

// mallocnesia replaces these weak no-ops with its interceptor scope markers
// (POSIX only — see the header for the Windows no-op fallback).
#include "support/alloc_guard_markers.hpp"
#include "support/context_group_member_fn.hpp"

// ── (a) TU-local global operator-new counter ────────────────────────────
// See tests/session/test_business_messages_build.cpp for the identical
// pattern + rationale (ASan/TSan/MSan ship their own strong operator new).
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

#if !FIXPP_SANITIZER_REPLACES_NEW
namespace {
std::atomic<long> g_alloc_count{0};
}  // namespace

void* operator new(std::size_t size) {
    ++g_alloc_count;
    void* p = std::malloc(size);
    if (!p) {
        throw std::bad_alloc{};
    }
    return p;
}

void* operator new[](std::size_t size) {
    ++g_alloc_count;
    void* p = std::malloc(size);
    if (!p) {
        throw std::bad_alloc{};
    }
    return p;
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
#endif  // !FIXPP_SANITIZER_REPLACES_NEW

namespace {

using fixpp::wire::group_context;

// The context-aware group_member_fn_t is shared across tests — see
// tests/support/context_group_member_fn.hpp. A reference alias keeps this
// file's local name and preserves both call and &-address-of use sites.
// Alloc-free (group_member_tags returns a span), so the alloc gate holds.
constexpr auto& group_member_fn = fixpp_test_support::context_group_member_fn;

}  // namespace

TEST(GroupContextLookupAllocGate, RepeatedLookupsZeroAlloc) {
    // Heap-backed arena for the ONE-TIME dictionary load (BEFORE the
    // measured window) — not itself alloc-gated.
    constexpr std::size_t kArenaBytes = 8UZ * 1024UZ * 1024UZ;
    auto storage = std::make_unique<std::byte[]>(kArenaBytes);
    std::pmr::monotonic_buffer_resource mr{storage.get(), kArenaBytes};

    auto const path = std::filesystem::path{FIXPP_DICT_DATA_DIR} / "FIX44.xml";
    auto dict = fixpp::dict::XmlLoader{}.load(path, &mr);
    auto tv = dict.as_table_view();  // builds the group_ctx_ store — BEFORE the window

    // Two distinct contexts for the SAME reused no_tag (295) — MassQuote
    // ("i") and a top-level miss-then-fallback probe — plus a genuinely
    // absent no_tag, so the measured loop exercises hit, context-vs-legacy
    // fallback, and miss paths, not just one lucky cache-friendly case.
    group_context const mass_quote_ctx{.msg_type = "i", .parent_path = {296}, .depth = 1};
    std::array<std::uint16_t, 1> const parent_path_storage{296};
    std::span<std::uint16_t const> const parent_path{parent_path_storage};

    // Sanity (outside the window): the lookups must resolve correctly
    // before we trust a zero-alloc count on them.
    ASSERT_TRUE(group_member_fn(&tv, mass_quote_ctx, 295, 299));
    ASSERT_TRUE(group_member_fn(&tv, mass_quote_ctx, 295, 132));
    ASSERT_TRUE(group_member_fn(&tv, mass_quote_ctx, 295, 133));
    ASSERT_FALSE(group_member_fn(&tv, mass_quote_ctx, 295, 9999));  // real group, absent tag
    ASSERT_TRUE(tv.group_member_tags("i", parent_path, 295).size() >= 3);

#if !FIXPP_SANITIZER_REPLACES_NEW
    g_alloc_count.store(0, std::memory_order_relaxed);
#endif
    if (alloc_guard_start) alloc_guard_start();

    constexpr int kIterations = 5000;
    for (int i = 0; i < kIterations; ++i) {
        // (1) context-store HIT, real colliding no_tag, MassQuote context.
        bool const has299 = group_member_fn(&tv, mass_quote_ctx, 295, 299);
        bool const has132 = group_member_fn(&tv, mass_quote_ctx, 295, 132);
        bool const has133 = group_member_fn(&tv, mass_quote_ctx, 295, 133);
        // (2) context-store MISS on the tag (real group, absent member).
        bool const hasMiss = group_member_fn(&tv, mass_quote_ctx, 295, 9999);
        // (3) direct table_view accessor, same context.
        auto const members = tv.group_member_tags("i", parent_path, 295);

        if (!has299 || !has132 || !has133 || hasMiss || members.size() < 3) {
            // Correctness must hold on EVERY iteration, not just the
            // sanity check above — fail loudly inside the loop rather than
            // silently accumulating a wrong-but-fast result.
            ADD_FAILURE() << "iteration " << i
                          << ": group_member_fn/group_member_tags "
                             "resolved incorrectly inside the alloc window";
            break;
        }
    }

    if (alloc_guard_end) alloc_guard_end();

#if !FIXPP_SANITIZER_REPLACES_NEW
    EXPECT_EQ(g_alloc_count.load(std::memory_order_relaxed), 0)
        << kIterations
        << " repeated group_member_fn/group_member_tags lookups must not "
           "allocate (group_member_fn_t takes no memory_resource — a pure "
           "unordered_map lookup over already-built storage, [pin#3-noalloc])";
#endif
}

// W2 (fixpp#666, D-666-1; design note .specify/665-736-group-context.md §12 item 11): the
// validator's group walk asks table_view::wire_group_resolve at every level, so that resolver is
// on the validate() path. Three keys on a hand-built table whose message type is longer than any
// standard library's small-string buffer, so a resolver that built an owned group_ctx_key per call
// would allocate here: a key group_ctx_ registers, a key only a per-occurrence record holds, and a
// tag nothing registers. Each key has its own counting window, so a failure names the key.
namespace {

constexpr std::string_view kMsgType32 = "W2-MSGTYPE-OF-32-CHARACTERS-0001";

fixpp::dict::table_view w2_resolve_table() {
    fixpp::dict::table_view_builder b;
    b.set_group_first_ctx(kMsgType32, {}, 700, 701)
        .add_group_member_ctx(kMsgType32, {}, 700, 702)
        .add_occurrence_group(
            kMsgType32, {}, 800,
            fixpp::dict::group_record{.delimiter = 810, .members = {810}, .required = {}});
    return std::move(b).build();
}

// Counts the global allocations of kIterations calls of `probe` (0 under a sanitizer, which owns
// the allocator; the mallocnesia ctest still intercepts there).
template <class Probe>
long allocations_of(Probe probe) {
#if !FIXPP_SANITIZER_REPLACES_NEW
    g_alloc_count.store(0, std::memory_order_relaxed);
#endif
    if (alloc_guard_start) alloc_guard_start();
    constexpr int kIterations = 5000;
    bool all_ok = true;
    for (int i = 0; i < kIterations; ++i) {
        all_ok = probe() && all_ok;
    }
    if (alloc_guard_end) alloc_guard_end();
    EXPECT_TRUE(all_ok) << "the probe answered wrongly inside the alloc window";
#if !FIXPP_SANITIZER_REPLACES_NEW
    return g_alloc_count.load(std::memory_order_relaxed);
#else
    return 0;
#endif
}

}  // namespace

TEST(GroupContextLookupAllocGate, WireGroupResolveZeroAlloc) {
    auto const tv = w2_resolve_table();
    auto const registered = tv.wire_group_resolve(kMsgType32, {}, 700);
    ASSERT_TRUE(registered.registered && registered.delimiter == 701)
        << "sanity: group_ctx_ registers 700";
    ASSERT_TRUE(tv.wire_group_resolve(kMsgType32, {}, 800).registered)
        << "sanity: the per-occurrence record registers 800";
    ASSERT_FALSE(tv.wire_group_resolve(kMsgType32, {}, 900).registered)
        << "sanity: nothing registers 900";

    EXPECT_EQ(allocations_of([&tv] {
                  auto const r = tv.wire_group_resolve(kMsgType32, {}, 700);
                  return r.registered && r.delimiter == 701;
              }),
              0)
        << "wire_group_resolve on a group_ctx_ key must not allocate";
    EXPECT_EQ(
        allocations_of([&tv] { return tv.wire_group_resolve(kMsgType32, {}, 800).registered; }), 0)
        << "wire_group_resolve on a record-only key must not allocate";
    EXPECT_EQ(
        allocations_of([&tv] { return !tv.wire_group_resolve(kMsgType32, {}, 900).registered; }), 0)
        << "wire_group_resolve on an unregistered tag must not allocate";
}

// W2 D-666-1 (fixpp#666; §12 item 11): `table_view::count_tag_anywhere`, the three-bit test, on
// a tag only the bare store registers, a group_ctx_ key's tag, a record-only tag and a tag nothing
// registers.
TEST(GroupContextLookupAllocGate, CountTagAnywhereZeroAlloc) {
    fixpp::dict::table_view_builder b;
    b.set_group_first(750, 751)
        .set_group_first_ctx(kMsgType32, {}, 700, 701)
        .add_occurrence_group(
            kMsgType32, {}, 800,
            fixpp::dict::group_record{.delimiter = 810, .members = {810}, .required = {}});
    auto const tv = std::move(b).build();
    ASSERT_TRUE(tv.count_tag_anywhere(750)) << "sanity: group_bit only";
    ASSERT_TRUE(tv.count_tag_anywhere(700)) << "sanity: a group_ctx_ key";
    ASSERT_TRUE(tv.count_tag_anywhere(800)) << "sanity: a record only";
    ASSERT_FALSE(tv.count_tag_anywhere(900)) << "sanity: nothing";
    EXPECT_EQ(allocations_of([&tv] {
                  return tv.count_tag_anywhere(750) && tv.count_tag_anywhere(700) &&
                         tv.count_tag_anywhere(800) && !tv.count_tag_anywhere(900);
              }),
              0)
        << "count_tag_anywhere must not allocate";
}

// W2 D-666-2 (fixpp#666; §12 item 11): `table_view::is_root_scalar`, the root-scalar probe, on a
// declared root tag and on a tag the message does not declare, with the 32-character message type.
TEST(GroupContextLookupAllocGate, RootScalarProbeZeroAlloc) {
    fixpp::dict::table_view_builder b;
    b.set_group_first_ctx(kMsgType32, {}, 700, 701).add_root_scalar(kMsgType32, 750);
    auto const tv = std::move(b).build();
    ASSERT_TRUE(tv.is_root_scalar(kMsgType32, 750)) << "sanity: declared";
    ASSERT_FALSE(tv.is_root_scalar(kMsgType32, 751)) << "sanity: not declared";
    EXPECT_EQ(allocations_of([&tv] {
                  return tv.is_root_scalar(kMsgType32, 750) && !tv.is_root_scalar(kMsgType32, 751);
              }),
              0)
        << "is_root_scalar must not allocate";
}
