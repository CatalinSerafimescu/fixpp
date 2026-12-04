// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/alloc_guard/test_544_run_thread_windows.cpp
//
// fixpp#544 (B35; `.specify/544-hot-path-zero-alloc.md` §3): the windows that run the real
// Engine read pump, on the run-thread rig (tests/support/run_thread_engine_rig.hpp):
//
//   W-A    an Active inbound Heartbeat;
//   W-B    an Active inbound application message through parse -> validate -> dispatch;
//   W-E    W-B interleaved with `Session::send`s from a long-lived sender, and the
//          veto-then-zero cell (a vetoed send before the window);
//   (e)    W-E with the send slot's flag set by the test before the warm-up and left set,
//          so every send takes the fallback leaf, whose frame is over the recycler's limit;
//          its twin is W-E;
//   (a)    W-A with the Engine on a work-tracked executor, which takes the strand's
//          fallback path; its twin is W-A;
//   (b-L)  W-A with a planted frame over, and under, the recycler's size limit;
//   (b-S)  W-A with a planted nest that, with the pending read's r frames, is one over,
//          or exactly, the slot count;
//   (s)    W-A driven by a `run_one_for` loop on the test thread, T044's shape; it must
//          allocate whatever the tree, because every handler starts a scheduler call;
//   W108   the inbound Reject with and without an Application, its log record included, and
//          the in-sequence GapFill (at the end of the file).
//
// TWO BINARIES FROM THIS SOURCE. `mallocnesia.c` refuses a process that defines the
// allocator names, so the interceptor runs a build without a counter, and the build with
// FIXPP_B35_TU_COUNTER replaces global operator new and counts it (T044's counter, the
// platform-portable half). The interceptor registrations are Release-only, one gtest case
// each (`alloc_guard_end()` exits on any interception).
//
// Every cell asserts its post-conditions after `Rig::stop()`: the session reached Active,
// every frame of the warm-up and of the window was processed, the session is still Active
// with the expected NextNumIn, and the cell's own hook ran once per frame. A window that
// never reached the pump cannot pass.

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fixpp/core/error.hpp>
#include <fixpp/log/logger.hpp>
#include <fixpp/log/record.hpp>
#include <fixpp/log/sink.hpp>
#include <fixpp/session/admin_messages.hpp>
#include <fixpp/session/memory_store_factory.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <memory>
#include <memory_resource>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "session/session_strand.hpp"  // fixpp#544 §2.1: the target-type oracle
#include "support/recycler_driver.hpp"
#include "support/run_thread_engine_rig.hpp"
#include "support/session_test_access.hpp"

// ── Sanitizer-detection guard (tests/alloc_guard/test_validate_gate_alloc_guard.cpp) ──
#ifdef __has_feature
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

#if defined(FIXPP_B35_TU_COUNTER) && !FIXPP_SANITIZER_REPLACES_NEW
#define FIXPP_B35_COUNTS_NEW 1
#else
#define FIXPP_B35_COUNTS_NEW 0
#endif

#if FIXPP_B35_COUNTS_NEW

// Counts global operator new calls, from every thread, while armed.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables) — the counter's state
static std::atomic<std::size_t> g_new_count{0};
static std::atomic<bool> g_arming{false};
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

// NOLINTBEGIN(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc,hicpp-no-malloc)
// NOLINTNEXTLINE(cert-dcl58-cpp) — replacing global operator new/delete is intentional
void* operator new(std::size_t n) {
    if (g_arming.load(std::memory_order_relaxed)) {
        g_new_count.fetch_add(1, std::memory_order_relaxed);
    }
    void* p = std::malloc(n == 0 ? 1 : n);
    if (!p) throw std::bad_alloc{};
    return p;
}

// NOLINTNEXTLINE(cert-dcl58-cpp)
void* operator new[](std::size_t n) {
    if (g_arming.load(std::memory_order_relaxed)) {
        g_new_count.fetch_add(1, std::memory_order_relaxed);
    }
    void* p = std::malloc(n == 0 ? 1 : n);
    if (!p) throw std::bad_alloc{};
    return p;
}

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
// NOLINTEND(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc,hicpp-no-malloc)

#endif  // FIXPP_B35_COUNTS_NEW

namespace {

namespace rt = fixpp::test_support::run_thread_rig;
namespace rc = fixpp::test_support::recycler;
using fixpp::session::fsm_state;

// K: frames processed before the window opens. M: frames whose read cycle lies wholly
// inside the window; the window writes M + 1.
constexpr int kWarmFrames = 8;
constexpr int kMeasuredFrames = 20;

// A reading run may set FIXPP_B35_MEASURED to change M, so that a per-frame rate can be
// told from a fixed cost by two readings.
int measured_frames() {
#ifndef _WIN32
    // NOLINTNEXTLINE(concurrency-mt-unsafe): safe while nothing calls setenv
    if (char const* v = std::getenv("FIXPP_B35_MEASURED")) {
        // NOLINTNEXTLINE(bugprone-unchecked-string-to-number-conversion,cert-err34-c): n > 0
        int const n = std::atoi(v);
        if (n > 0) return n;
    }
#endif
    return kMeasuredFrames;
}

void open_window() {
    if (alloc_guard_start) alloc_guard_start();
#if FIXPP_B35_COUNTS_NEW
    g_new_count.store(0, std::memory_order_relaxed);
    g_arming.store(true, std::memory_order_relaxed);
#endif
}

// Returns the operator new count, or 0 in a build without the counter.
std::size_t close_window() {
    std::size_t n = 0;
#if FIXPP_B35_COUNTS_NEW
    g_arming.store(false, std::memory_order_relaxed);
    n = g_new_count.load(std::memory_order_relaxed);
#endif
    if (alloc_guard_end) alloc_guard_end();
    return n;
}

// What the operator new count of a cell must show. `zero` is a window, which makes no
// operator new call; `allocates` is an arm, which allocates on every tree. Debug builds
// print the count and assert nothing (R-4: zero is gated on Release only).
enum class tu_expect : std::uint8_t { print_only, zero, allocates };

void check_tu_count([[maybe_unused]] std::size_t n, [[maybe_unused]] tu_expect e,
                    [[maybe_unused]] char const* cell) {
#if FIXPP_B35_COUNTS_NEW
    // NOLINTNEXTLINE(modernize-use-std-print): std::println is C++23
    std::printf("[b35] %s: global operator new calls in the window = %zu\n", cell, n);
#ifdef NDEBUG
    if (e == tu_expect::zero) {
        EXPECT_EQ(n, 0U) << cell << ": global operator new calls in the window";
    } else if (e == tu_expect::allocates) {
        EXPECT_GT(n, 0U) << cell << ": the counter saw no operator new call in the window";
    }
#endif
#endif
}

struct window_result {
    bool up = false;
    bool warmed = false;
    bool window_done = false;
    bool stopped = false;
    std::uint64_t completions = 0;
    std::uint64_t heartbeats = 0;
    std::uint64_t app_messages = 0;
    std::uint64_t vetoed = 0;
    std::uint64_t loop_ok = 0;
    std::size_t peer_app_frames = 0;
    rt::session_snapshot snap;
    std::size_t tu_count = 0;
    int warm = 0;
    int measured = 0;
    std::uint32_t seq_step = 1;
    // The target-type oracle (§2.1), read on the session strand after the window: the
    // session executor's target is the fast-path strand, or the fallback strand. Each is
    // -1 when the read did not run.
    int fast_path_strand = -1;
    int fallback_strand = -1;
};

enum class inbound : std::uint8_t { heartbeat, new_order, reject, gap_fill };

// A body a woken loop runs: a plant, or a send.
enum class loop_kind : std::uint8_t { none, plant, sender };

struct cell_spec {
    rt::options opt;
    inbound frames = inbound::heartbeat;
    loop_kind loop = loop_kind::none;
    bool veto_one_before_window = false;
    // Arm (e): the test holds the send slot, on the session strand, before the warm-up.
    bool hold_send_slot = false;
    // 108 (tasks.md T206): the counter each frame raises by one; the Application's completions
    // when null.
    std::atomic<std::uint64_t>* done = nullptr;
    // 108: the known positive, an over-limit frame made and destroyed after the last frame's
    // completion and before the window closes.
    bool tail_plant = false;
};

// 108: the known positive's coroutine, called through a pointer the compiler cannot see through,
// so that its frame's allocation is not elided (test_107_receipt_windows.cpp's form).
using plant_fn = asio::awaitable<void> (*)(asio::any_io_executor);
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): the opaque pointer
plant_fn volatile g_tail_plant = &rc::hold_across_post<rc::kOverLimitPlantBytes>::run;

// One inbound frame of the cell's kind.
std::string make_frame(rt::Rig const& rig, inbound kind, std::uint32_t seq) {
    switch (kind) {
        case inbound::heartbeat:
            return rig.heartbeat(seq);
        case inbound::new_order:
            return rig.new_order(seq);
        case inbound::reject:
            return rig.msg("3", seq,
                           "45=1\x01"
                           "371=58\x01"
                           "372=D\x01"
                           "373=5\x01"
                           "58=Value is incorrect (out of range) for this tag\x01");
        case inbound::gap_fill:
            // NewSeqNo(36) two above its own number, so it moves NextNumIn past the +1.
            return rig.msg("4", seq,
                           "123=Y\x01"
                           "36=" +
                               std::to_string(seq + 2) + "\x01");
    }
    return {};
}

// Runs one window: setup, K warm-up frames, the window over M + 1 frames, a strand-side
// state read, teardown. `make_body(rig)` builds the woken loop's body, when the cell has
// one; it lives on this frame until the rig has stopped.
template <class MakeBody>
window_result run_window(cell_spec const& spec, MakeBody make_body) {
    window_result r;
    r.warm = kWarmFrames;
    r.measured = measured_frames();
    r.seq_step = spec.frames == inbound::gap_fill ? 2U : 1U;
    rt::Rig rig{spec.opt};
    if (spec.frames == inbound::reject) rig.app->admin_type = "3";
    if (spec.frames == inbound::gap_fill) rig.app->admin_type = "4";

    // Every frame is built before the run thread starts. Seq 1 is the Logon.
    int const veto_frames = spec.veto_one_before_window ? 1 : 0;
    int const total = r.warm + veto_frames + r.measured + 1;
    std::vector<std::string> frames;
    frames.reserve(static_cast<std::size_t>(total));
    for (int i = 0; i < total; ++i) {
        frames.push_back(
            make_frame(rig, spec.frames, 2U + (static_cast<std::uint32_t>(i) * r.seq_step)));
    }
    std::vector<std::byte> const payload = rig.send_payload();

    auto& done = spec.done != nullptr ? *spec.done : rig.app->completions;
    r.up = rig.start_and_logon();
    auto sess = rig.session();
    auto body = make_body(rig, sess.get(), std::span<const std::byte>{payload});
    if (r.up && sess && spec.loop != loop_kind::none) r.up = rig.start_woken_loop(body);
    if (r.up && sess && spec.hold_send_slot) {
        r.up = rig.on_strand(
            [sess] { fixpp::session::session_test_access::send_slot_in_use(*sess) = true; });
    }

    int next = 0;
    if (r.up) {
        r.warmed = true;
        for (int i = 0; i < r.warm && r.warmed; ++i, ++next) {
            r.warmed = rig.write_and_wait(frames[next], done, static_cast<std::uint64_t>(next + 1));
        }
    }
    if (r.warmed && spec.veto_one_before_window) {
        r.warmed = rig.set_veto(1) &&
                   rig.write_and_wait(frames[next], done, static_cast<std::uint64_t>(next + 1));
        ++next;
    }
    if (r.warmed) {
        bool ok = true;
        open_window();
        for (int j = 0; j <= r.measured && ok; ++j, ++next) {
            ok = rig.write_and_wait(frames[next], done, static_cast<std::uint64_t>(next + 1));
        }
        if (spec.tail_plant) {
            auto frame = g_tail_plant(asio::any_io_executor{rig.ioc.get_executor()});
            (void)frame;
        }
        r.tu_count = close_window();
        r.window_done = ok;
    }
    if (spec.loop == loop_kind::sender) {
        // The sends' bytes reach the peer after their writes complete; wait for them,
        // outside the window, before reading the count.
        auto const want = static_cast<std::size_t>(rig.loop_ok.load());
        (void)rig.wait_until([&] { return rig.reader.app_frames.load() >= want; });
    }
    r.snap = rig.observe();
    if (sess) {
        // Shared, so a handler still queued after a missed wait writes into live state.
        auto oracle = std::make_shared<std::pair<std::atomic<int>, std::atomic<int>>>(-1, -1);
        (void)rig.on_strand([oracle, sess] {
            asio::any_io_executor const ex = sess->executor().underlying();
            using fast_t = asio::strand<fixpp::session::detail::session_inner_executor_t>;
            oracle->first = ex.target<fast_t>() != nullptr ? 1 : 0;
            oracle->second = ex.target<asio::strand<asio::any_io_executor>>() != nullptr ? 1 : 0;
        });
        r.fast_path_strand = oracle->first.load();
        r.fallback_strand = oracle->second.load();
    }
    r.stopped = rig.stop();
    r.completions = done.load();
    r.heartbeats = rig.app->heartbeats.load();
    r.app_messages = rig.app->app_messages.load();
    r.vetoed = rig.app->vetoed.load();
    r.loop_ok = rig.loop_ok.load();
    r.peer_app_frames = rig.reader.app_frames.load();
    return r;
}

window_result run_window(cell_spec const& spec) {
    // No woken loop: the body is never started, but it must be a valid one.
    return run_window(spec, [](rt::Rig&, fixpp::session::Session*, std::span<const std::byte>) {
        return rc::nest_plant<0>{};
    });
}

// The post-conditions every cell shares.
void expect_window_ran(window_result const& r, int extra_frames = 0) {
    ASSERT_TRUE(r.up) << "the session did not reach Active";
    ASSERT_TRUE(r.warmed) << "a warm-up frame was not processed";
    EXPECT_TRUE(r.window_done) << "a frame written inside the window was not processed";
    EXPECT_TRUE(r.stopped) << "Engine::stop() did not complete";
    auto const frames = static_cast<std::uint64_t>(r.warm + extra_frames + r.measured + 1);
    EXPECT_EQ(r.completions, frames) << "the completion signal did not fire once per frame";
    ASSERT_TRUE(r.snap.read) << "the strand-side state read did not run";
    EXPECT_EQ(r.snap.state, fsm_state::Active);
    EXPECT_EQ(r.snap.next_inbound, static_cast<fixpp::session::seqnum_t>(2 + (frames * r.seq_step)))
        << "NextNumIn does not show every frame processed";
}

// ── W-A ──────────────────────────────────────────────────────────────────────

TEST(B35RunThreadWindows, WA_ActiveHeartbeat) {
    auto const r = run_window(cell_spec{.opt = {.mode = rt::hook::signal_from_admin}});
    expect_window_ran(r);
    EXPECT_EQ(r.heartbeats, r.completions);
    EXPECT_EQ(r.fast_path_strand, 1) << "the session strand is not the fast-path strand";
    check_tu_count(r.tu_count, tu_expect::zero, "W-A");
}

// ── W-B ──────────────────────────────────────────────────────────────────────

TEST(B35RunThreadWindows, WB_ActiveAppMessage) {
    auto const r =
        run_window(cell_spec{.opt = {.mode = rt::hook::signal_from_app, .validating = true},
                             .frames = inbound::new_order});
    expect_window_ran(r);
    EXPECT_TRUE(r.snap.has_validator) << "validation is off, so the window never validated";
    EXPECT_EQ(r.app_messages, r.completions) << "a NewOrderSingle did not reach fromApp";
    EXPECT_EQ(r.fast_path_strand, 1) << "the session strand is not the fast-path strand";
    check_tu_count(r.tu_count, tu_expect::zero, "W-B");
}

// ── W-E and the veto-then-zero cell ──────────────────────────────────────────

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): a stateless lambda
auto make_sender = [](rt::Rig&, fixpp::session::Session* s, std::span<const std::byte> payload) {
    return rt::send_body{.session = s, .payload = payload};
};

cell_spec sender_spec(bool veto) {
    return cell_spec{.opt = {.mode = rt::hook::wake_from_app, .validating = true},
                     .frames = inbound::new_order,
                     .loop = loop_kind::sender,
                     .veto_one_before_window = veto};
}

TEST(B35RunThreadWindows, WE_InboundPairInterleavedWithSends) {
    auto const r = run_window(sender_spec(false), make_sender);
    expect_window_ran(r);
    EXPECT_EQ(r.app_messages, r.completions);
    EXPECT_EQ(r.loop_ok, r.completions) << "a send in the window did not succeed";
    EXPECT_GE(r.peer_app_frames, r.loop_ok) << "a successful send did not reach the peer";
    check_tu_count(r.tu_count, tu_expect::print_only, "W-E");
}

// Feature 103 (tasks T015, research D5′ "Allocation"): W-E's twin with a MemoryStore, so each
// send in the window also runs the outbound store call. The interceptor registration for it
// expects zero, as W-E's does. The store is bounded, so its slab is allocated once, at open,
// before the window; its capacity must hold every frame the cell stores, and the default
// capacity's slab exceeds the engine's store-memory guard, which fails the open.
TEST(B35RunThreadWindows, WE103_MemoryStoreTwin_InboundPairInterleavedWithSends) {
    cell_spec spec = sender_spec(false);
    spec.opt.shape_session = [](fixpp::session::SessionConfig& c) {
        fixpp::session::MemoryStore::Config sc;
        sc.inbound_capacity = 256;
        sc.outbound_capacity = 256;
        sc.max_frame_bytes = 4096;
        c.store_factory = std::make_shared<fixpp::session::MemoryStoreFactory>(sc);
    };
    auto const r = run_window(spec, make_sender);
    expect_window_ran(r);
    EXPECT_EQ(r.app_messages, r.completions);
    EXPECT_EQ(r.loop_ok, r.completions) << "a send in the window did not succeed";
    EXPECT_GE(r.peer_app_frames, r.loop_ok) << "a successful send did not reach the peer";
    check_tu_count(r.tu_count, tu_expect::print_only, "W-E MemoryStore twin");
}

TEST(B35RunThreadWindows, VetoThenZero_SendsAfterAVetoedSend) {
    auto const r = run_window(sender_spec(true), make_sender);
    expect_window_ran(r, /*extra_frames=*/1);
    EXPECT_EQ(r.vetoed, 1U) << "toApp did not veto the send before the window";
    EXPECT_EQ(r.loop_ok, r.completions - 1) << "a send after the vetoed one did not succeed";
    EXPECT_GE(r.peer_app_frames, r.loop_ok);
    check_tu_count(r.tu_count, tu_expect::print_only, "veto-then-zero");
}

// ── Arm (e): every send takes the fallback leaf ──────────────────────────────

TEST(B35RunThreadWindows, ArmE_SlotHeldSendsTakeTheLeaf) {
    cell_spec spec = sender_spec(false);
    spec.hold_send_slot = true;
    auto const r = run_window(spec, make_sender);
    expect_window_ran(r);
    EXPECT_EQ(r.app_messages, r.completions);
    EXPECT_EQ(r.loop_ok, r.completions) << "a send in the window did not succeed";
    EXPECT_GE(r.peer_app_frames, r.loop_ok) << "a successful send did not reach the peer";
    check_tu_count(r.tu_count, tu_expect::print_only, "arm (e)");
}

// ── Arm (a): the strand's fallback executor ──────────────────────────────────

// The entry is the allocator the arm's class reaches (design §1): class (a) through global
// operator new (`new impl<E>` in asio's shared_target_executor), which reaches `malloc`; the
// recycler classes through its fall-through, which reaches `aligned_alloc`.
TEST(B35RunThreadWindows, ArmA_TrackedExecutorFallback) {
    auto const r = run_window(
        cell_spec{.opt = {.mode = rt::hook::signal_from_admin, .tracked_executor = true}});
    expect_window_ran(r);
    // The oracle half (T1.7): a work-tracked executor's target type is not
    // io_context::executor_type, so make_session_strand takes the fallback.
    EXPECT_EQ(r.fast_path_strand, 0) << "a tracked executor reached the fast-path strand";
    EXPECT_EQ(r.fallback_strand, 1) << "the session strand is not the fallback strand";
    check_tu_count(r.tu_count, tu_expect::allocates, "arm (a)");
}

// ── W-A's (b-L) and (b-S) pairs, planted through a launcher woken by fromAdmin ──

template <class Plant>
window_result run_planted() {
    return run_window(
        cell_spec{.opt = {.mode = rt::hook::wake_from_admin}, .loop = loop_kind::plant},
        [](rt::Rig&, fixpp::session::Session* s, std::span<const std::byte>) {
            return Plant{.ex = s != nullptr ? s->executor().underlying() : asio::any_io_executor{}};
        });
}

void expect_planted_ran(window_result const& r) {
    expect_window_ran(r);
    EXPECT_EQ(r.loop_ok, r.completions) << "a plant iteration did not complete";
    EXPECT_EQ(r.heartbeats, r.completions);
}

TEST(B35RunThreadWindows, WA_BL_Arm_OverLimitPlant) {
    expect_planted_ran(run_planted<rc::buffer_plant<rc::kOverLimitPlantBytes>>());
}

TEST(B35RunThreadWindows, WA_BL_Twin_InLimitPlant) {
    expect_planted_ran(run_planted<rc::buffer_plant<rc::kInLimitPlantBytes>>());
}

// Shifted by r: the pending read holds r cycled frames while the plant runs, so a nest of
// N - r fills the slots exactly and one frame more is over them.
inline constexpr int kShiftedTwinNest = rc::kCacheSize - rc::kPendingReadCycledFrames;

TEST(B35RunThreadWindows, WA_BS_Arm_NestOneOverSlots) {
    expect_planted_ran(run_planted<rc::nest_plant<kShiftedTwinNest + 1>>());
}

TEST(B35RunThreadWindows, WA_BS_Twin_NestFillsSlots) {
    expect_planted_ran(run_planted<rc::nest_plant<kShiftedTwinNest>>());
}

// ── Arm (s): the scope control ───────────────────────────────────────────────

TEST(B35RunThreadWindows, ArmS_RunOneForScope) {
    auto const r = run_window(
        cell_spec{.opt = {.mode = rt::hook::signal_from_admin, .driven_by_test_thread = true}});
    expect_window_ran(r);
    check_tu_count(r.tu_count, tu_expect::print_only, "arm (s)");
}

// ── 101-inbound-reject-fidelity (tasks.md T014, W101-45): reply windows ──────
//
// Each window frame draws one reply, which the peer reader counts, and the window waits on
// that count, so a reply's own chain runs inside the window. The overflow cells use a
// MsgType whose reply overflows the reply site's own buffer and fits the engine's outbound
// ceiling, Session::kSendFrameBytes: half of the longest MsgType whose reply builds into a
// buffer of that size, derived here from the frame's own values. Their twins use a MsgType
// of two bytes, which fits every buffer.
//   BMR: validation off, fromApp rejects, so each frame draws a BusinessMessageReject.
//   Reject: a validating session and an undefined MsgType, so each draws a gate Reject.

enum class reply_kind : std::uint8_t { bmr, reject };

std::string reply_msg_type(rt::Rig const& rig, reply_kind kind, bool overflow) {
    if (!overflow) return "U1";
    std::size_t const ceiling = fixpp::session::session_test_access::send_frame_bytes();
    std::vector<std::byte> buf(ceiling);
    auto fits = [&](std::size_t n) {
        std::string const mt(n == 0 ? 1 : n, 'U');
        std::span<std::byte> const out{buf.data(), buf.size()};
        return kind == reply_kind::bmr
                   ? fixpp::session::build_business_message_reject(
                         out, 99, "ISLD", "TW", 99, mt, 0, rig.begin_string, rig.sending_time())
                         .has_value()
                   : fixpp::session::build_reject_with_text(out, 99, "ISLD", "TW", 99, 0, mt, 11,
                                                            rig.begin_string, rig.sending_time(),
                                                            "Invalid MsgType")
                         .has_value();
    };
    std::size_t lo = 0;
    std::size_t hi = ceiling + 1;
    while (hi - lo > 1) {
        std::size_t const mid = lo + (hi - lo) / 2;
        (fits(mid) ? lo : hi) = mid;
    }
    std::string mt = "U";
    while (mt.size() < lo / 2) mt += static_cast<char>('0' + (mt.size() % 10));
    return mt;
}

struct reply_result {
    window_result w;
    std::uint64_t fields_372 = 0;
    std::size_t msg_type_bytes = 0;
};

reply_result run_reply_window(reply_kind kind, bool overflow) {
    reply_result out;
    window_result& r = out.w;
    r.warm = kWarmFrames;
    r.measured = measured_frames();
    rt::Rig rig{
        rt::options{.mode = rt::hook::wake_from_app, .validating = kind == reply_kind::reject}};
    rig.app->reject_from_app = kind == reply_kind::bmr;
    std::string const mt = reply_msg_type(rig, kind, overflow);
    out.msg_type_bytes = mt.size();
    rig.reader.expect_372(mt);

    int const total = r.warm + r.measured + 1;
    std::vector<std::string> frames;
    frames.reserve(static_cast<std::size_t>(total));
    for (int i = 0; i < total; ++i) {
        frames.push_back(rig.msg(mt, static_cast<std::uint32_t>(2 + i)));
    }
    auto& done = rig.reader.reply_frames;
    r.up = rig.start_and_logon();
    int next = 0;
    if (r.up) {
        r.warmed = true;
        for (int i = 0; i < r.warm && r.warmed; ++i, ++next) {
            r.warmed = rig.write_and_wait(frames[next], done, static_cast<std::uint64_t>(next + 1));
        }
    }
    if (r.warmed) {
        bool ok = true;
        open_window();
        for (int j = 0; j <= r.measured && ok; ++j, ++next) {
            ok = rig.write_and_wait(frames[next], done, static_cast<std::uint64_t>(next + 1));
        }
        r.tu_count = close_window();
        r.window_done = ok;
    }
    r.snap = rig.observe();
    r.stopped = rig.stop();
    r.completions = done.load();
    out.fields_372 = rig.reader.fields_372.load();
    return out;
}

// One reply per frame, each carrying 372 equal to the frame's MsgType, the session still
// Active with every frame consumed.
void expect_replies(reply_result const& rr) {
    window_result const& r = rr.w;
    ASSERT_TRUE(r.up) << "the session did not reach Active";
    ASSERT_TRUE(r.warmed) << "a warm-up frame drew no reply";
    EXPECT_TRUE(r.window_done) << "a frame written inside the window drew no reply";
    EXPECT_TRUE(r.stopped) << "Engine::stop() did not complete";
    auto const frames = static_cast<std::uint64_t>(r.warm + r.measured + 1);
    EXPECT_EQ(r.completions, frames) << "replies";
    EXPECT_EQ(rr.fields_372, frames) << "replies whose 372 equals the inbound MsgType";
    ASSERT_TRUE(r.snap.read) << "the strand-side state read did not run";
    EXPECT_EQ(r.snap.state, fsm_state::Active);
    EXPECT_EQ(r.snap.next_inbound, static_cast<fixpp::session::seqnum_t>(2 + frames));
}

TEST(B35RunThreadWindows, W101_45_BmrOverflow) {
    auto const rr = run_reply_window(reply_kind::bmr, /*overflow=*/true);
    expect_replies(rr);
    check_tu_count(rr.w.tu_count, tu_expect::zero, "W101-45 BMR overflow");
}

TEST(B35RunThreadWindows, W101_45_BmrFittingTwin) {
    auto const rr = run_reply_window(reply_kind::bmr, /*overflow=*/false);
    expect_replies(rr);
    check_tu_count(rr.w.tu_count, tu_expect::zero, "W101-45 BMR twin");
}

TEST(B35RunThreadWindows, W101_45_RejectOverflow) {
    auto const rr = run_reply_window(reply_kind::reject, /*overflow=*/true);
    expect_replies(rr);
    EXPECT_TRUE(rr.w.snap.has_validator) << "validation is off, so no gate Reject was drawn";
    check_tu_count(rr.w.tu_count, tu_expect::zero, "W101-45 Reject overflow");
}

TEST(B35RunThreadWindows, W101_45_RejectFittingTwin) {
    auto const rr = run_reply_window(reply_kind::reject, /*overflow=*/false);
    expect_replies(rr);
    EXPECT_TRUE(rr.w.snap.has_validator) << "validation is off, so no gate Reject was drawn";
    check_tu_count(rr.w.tu_count, tu_expect::zero, "W101-45 Reject twin");
}

// ── 108-inbound-refusal-reasons (tasks.md T206; research D16) ────────────────
//
// The peer drives these per message, so 544's once-per-connection exemption (R-6) does not cover
// them: an in-sequence inbound Reject in Active, with an accepting fromAdmin and with no
// Application (the record-only parse), each with its log record, and an in-sequence GapFill
// (123=Y) with sequence validation on and an accepting fromAdmin. Each window has an arm with the
// known positive planted at its tail.

// The record the session writes at each inbound Reject (session.cpp's note_inbound_reject).
constexpr char const kInboundRejectRecordFormat[] =
    "inbound Reject: RefSeqNum={} RefTagID={} RefMsgType={} SessionRejectReason={} "
    "Text={} TextLength={}";

// Counts the inbound Reject's records on the logger's own thread and stores nothing.
class RejectRecordSink final : public fixpp::log::Sink {
public:
    explicit RejectRecordSink(std::atomic<std::uint64_t>& n) : n_{&n} {}
    [[nodiscard]] fixpp::core::expected_t<void> open() override { return {}; }
    void emit(fixpp::log::Record const& rec) noexcept override {
        if (rec.format_id == FIXPP_FORMAT_ID(kInboundRejectRecordFormat)) {
            n_->fetch_add(1, std::memory_order_release);
        }
    }
    void flush(std::chrono::milliseconds /*deadline*/) noexcept override {}
    void close() noexcept override {}

private:
    std::atomic<std::uint64_t>* n_;
};

struct reject_records {
    std::atomic<std::uint64_t> count{0};
    std::shared_ptr<fixpp::log::Logger> logger;  // after `count`: its drain thread writes it

    reject_records() {
        std::pmr::vector<std::unique_ptr<fixpp::log::Sink>> sinks(std::pmr::get_default_resource());
        sinks.push_back(std::make_unique<RejectRecordSink>(count));
        logger = std::make_shared<fixpp::log::Logger>(fixpp::log::LoggerConfig{}, std::move(sinks));
    }
};

// With an Application, fromAdmin's signal ends each frame's wait; without one, the record's does.
void run_reject_window(bool with_application, bool tail_plant, char const* cell) {
    reject_records records;
    cell_spec spec{
        .opt = {.mode = rt::hook::signal_from_admin, .with_application = with_application},
        .frames = inbound::reject,
        .tail_plant = tail_plant};
    spec.opt.shape_session = [&records](fixpp::session::SessionConfig& c) {
        c.logger_override = records.logger;
    };
    if (!with_application) spec.done = &records.count;
    auto const r = run_window(spec);
    (void)records.logger->shutdown();
    expect_window_ran(r);
    EXPECT_EQ(r.heartbeats, with_application ? r.completions : 0U)
        << "fromAdmin calls for the inbound Rejects";
    EXPECT_EQ(records.count.load(), r.completions) << "the records of the inbound Rejects";
    EXPECT_EQ(r.fast_path_strand, 1) << "the session strand is not the fast-path strand";
    check_tu_count(r.tu_count, tail_plant ? tu_expect::print_only : tu_expect::zero, cell);
}

void run_gap_fill_window(bool tail_plant, char const* cell) {
    cell_spec spec{.opt = {.mode = rt::hook::signal_from_admin},
                   .frames = inbound::gap_fill,
                   .tail_plant = tail_plant};
    spec.opt.shape_session = [](fixpp::session::SessionConfig& c) {
        c.validate_sequence_numbers = true;
    };
    auto const r = run_window(spec);
    expect_window_ran(r);
    EXPECT_EQ(r.heartbeats, r.completions) << "fromAdmin calls for the GapFills";
    EXPECT_EQ(r.fast_path_strand, 1) << "the session strand is not the fast-path strand";
    check_tu_count(r.tu_count, tail_plant ? tu_expect::print_only : tu_expect::zero, cell);
}

TEST(B35RunThreadWindows, W108_InboundReject_AcceptingFromAdmin) {
    run_reject_window(/*with_application=*/true, /*tail_plant=*/false, "W108 Reject");
}

TEST(B35RunThreadWindows, W108_InboundReject_AcceptingFromAdmin_TailPlantArm) {
    run_reject_window(/*with_application=*/true, /*tail_plant=*/true, "W108 Reject, planted");
}

TEST(B35RunThreadWindows, W108_InboundReject_NoApplication) {
    run_reject_window(/*with_application=*/false, /*tail_plant=*/false, "W108 Reject, no app");
}

TEST(B35RunThreadWindows, W108_InboundReject_NoApplication_TailPlantArm) {
    run_reject_window(/*with_application=*/false, /*tail_plant=*/true,
                      "W108 Reject, no app, planted");
}

TEST(B35RunThreadWindows, W108_GapFill_AcceptingFromAdmin) {
    run_gap_fill_window(/*tail_plant=*/false, "W108 GapFill");
}

TEST(B35RunThreadWindows, W108_GapFill_AcceptingFromAdmin_TailPlantArm) {
    run_gap_fill_window(/*tail_plant=*/true, "W108 GapFill, planted");
}

}  // namespace
