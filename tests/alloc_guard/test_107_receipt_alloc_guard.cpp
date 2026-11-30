// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/alloc_guard/test_107_receipt_alloc_guard.cpp
//
// 107-too-low-peer-logout T163a (plan Constraints; Article VIII §5, XV §1): an allocation
// reading of the received-Logout routes 107 gives fromAdmin. Each cell drives the real Engine
// read pump over loopback TCP (tests/session/plain_engine_rig.hpp) to the route's state, has the
// peer write its Logout synchronously, arms the counter, and runs the io_context one handler at a
// time until fromAdmin for that Logout disarms it. The count is compared with row D1's, the
// in-sequence Logout, read the same way in the same cell.
//
// What it is: evidence, not a witness. Its window ends inside fromAdmin, so the reset tail after
// it is outside; it counts global operator new only, so the frames asio serves through
// std::aligned_alloc are not seen; and every handler runs in a scheduler call of its own
// (run_one_for), so asio's recycler starts each one empty. The route witness is
// tests/alloc_guard/test_107_receipt_windows.cpp (tasks.md T163c).
//
// Standalone ([const §VII.8]): it replaces global operator new for the whole binary. Under
// ASan, TSan and MSan the counter is compiled out and each cell checks reachability only.
//
// Every cell asserts after Rig::stop(): the route's setup was reached, the Logout was written,
// and fromAdmin for it ran inside the armed window once. A window that never reached fromAdmin
// cannot pass.

#include <gtest/gtest.h>

#include <asio/buffer.hpp>
#include <asio/co_spawn.hpp>
#include <asio/detached.hpp>
#include <asio/write.hpp>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <functional>
#include <memory>
#include <new>
#include <string>
#include <system_error>

#include "session/plain_engine_rig.hpp"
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

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables) — the counter's state
static std::atomic<std::size_t> g_new_count{0};
static std::atomic<bool> g_arming{false};
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

#if !FIXPP_SANITIZER_REPLACES_NEW

// The replacement obtains and releases raw storage with malloc/free by design: it is the
// interceptor the counter needs, and it must not re-enter operator new.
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

// GCC's -Wmismatched-new-delete pairs std::free with the STANDARD operator new; it cannot see
// that the replacement above allocates with std::malloc.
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

#endif  // !FIXPP_SANITIZER_REPLACES_NEW

namespace {

namespace pr = fixpp::test_support::plain_rig;
using fixpp::session::fsm_state;
using fixpp::session::session_role;

void arm() noexcept {
    g_new_count.store(0, std::memory_order_relaxed);
    g_arming.store(true, std::memory_order_relaxed);
}
std::size_t disarm() noexcept {
    g_arming.store(false, std::memory_order_relaxed);
    return g_new_count.load(std::memory_order_relaxed);
}

std::uint32_t next_inbound(fixpp::session::Session& s) {
    return fixpp::session::session_test_access::seqnum_mgr(s).next_inbound_unsafe();
}

// fromAdmin for a Logout(35=5) disarms the counter when it is armed, and keeps the count. It
// allocates nothing on that path: the counts are atomics.
struct ReceiptApp final : fixpp::session::Application {
    std::atomic<int> logout_from_admin{0};
    std::atomic<bool> closed_in_from_admin{false};
    std::atomic<std::size_t> count{0};
    int logouts = 0;

    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        if (msg.msg_type() != "5") return {};
        logout_from_admin.fetch_add(1, std::memory_order_relaxed);
        if (g_arming.load(std::memory_order_relaxed)) {
            count.store(disarm(), std::memory_order_relaxed);
            closed_in_from_admin.store(true, std::memory_order_relaxed);
        }
        return {};
    }
    void onLogout(const fixpp::session::SessionId& /*id*/) override { ++logouts; }
};

// One route: the session's role and settings, the steps that bring it to the route's state,
// and the peer's Logout for that state.
struct route_spec {
    char const* name = "";
    session_role role = session_role::acceptor;
    bool reset_on_logout = true;
    bool validate_sequence_numbers = true;
    std::uint32_t logout_disconnect_timeout_ms = 500;
    std::chrono::seconds heartbeat{30};
    // After the setup: true when the route's state was reached. Absent: the warm-up only.
    std::function<bool(pr::Rig&)> stage{};
    std::function<std::string(pr::Rig&)> logout{};
    // When set, fixpp's Logout after the peer's carries a Text(58) that starts with it: the
    // route's own ending, and not another's that also calls fromAdmin.
    char const* want_text = nullptr;
};

struct reading {
    bool up = false;
    bool staged = false;
    bool written = false;
    bool closed_in_from_admin = false;
    bool text_ok = true;
    int logout_from_admin = 0;
    std::size_t count = 0;
};

reading read_route(route_spec const& spec) {
    reading r;
    auto app = std::make_shared<ReceiptApp>();
    pr::Rig rig{app};
    auto c = rig.cfg(spec.role);
    c.reset_on_logout = spec.reset_on_logout;
    c.validate_sequence_numbers = spec.validate_sequence_numbers;
    c.logout_disconnect_timeout_ms = spec.logout_disconnect_timeout_ms;
    c.heartbeat_interval = spec.heartbeat;
    c.test_request_threshold = std::chrono::milliseconds{spec.heartbeat};
    if (spec.role == session_role::initiator) {
        // The initiator's Logon is on the wire and the session is in LogonSent; the route
        // starts there.
        r.up = rig.start(std::move(c)) && rig.run_until([&] {
            return !pr::frames_of_type(rig.peer.received, "A").empty() &&
                   rig.state() == fsm_state::LogonSent;
        });
        r.staged = r.up;
    } else {
        r.up = rig.start(std::move(c)) && rig.to_active();
        auto const sess = rig.session();
        // The warm-up: one Heartbeat processed after Active.
        r.staged = r.up && sess && rig.deliver(rig.heartbeat(2)) &&
                   rig.run_until([&] { return next_inbound(*sess) == 3U; });
        if (r.staged && spec.stage) r.staged = spec.stage(rig);
    }
    std::size_t mark = 0;
    if (r.staged) {
        mark = rig.peer.received.size();
        std::string const logout = spec.logout(rig);
        std::error_code ec;
        asio::write(rig.peer.sock, asio::buffer(logout), ec);
        r.written = !ec;
    }
    if (r.written) {
        auto const limit = std::chrono::steady_clock::now() + std::chrono::seconds{10};
        arm();
        while (!app->closed_in_from_admin.load(std::memory_order_relaxed) &&
               std::chrono::steady_clock::now() < limit) {
            rig.ioc.run_one_for(std::chrono::milliseconds{1});
        }
        (void)disarm();
        // The rest of the ending runs outside the window.
        if (spec.want_text != nullptr) {
            std::string text;
            (void)rig.run_until([&] {
                auto const logouts = pr::frames_of_type(rig.peer.received.substr(mark), "5");
                if (!logouts.empty()) text = pr::field_value(logouts.front(), "58");
                return !logouts.empty();
            });
            r.text_ok = text.starts_with(spec.want_text);
        } else {
            rig.settle();
        }
    }
    rig.stop();
    r.closed_in_from_admin = app->closed_in_from_admin.load();
    r.logout_from_admin = app->logout_from_admin.load();
    r.count = app->count.load();
    return r;
}

bool expect_reached(reading const& r, char const* name) {
    EXPECT_TRUE(r.up) << name << ": the session did not start";
    EXPECT_TRUE(r.staged) << name << ": the route's state was not reached";
    EXPECT_TRUE(r.written) << name << ": the peer's Logout was not written";
    EXPECT_TRUE(r.closed_in_from_admin)
        << name << ": fromAdmin for the Logout did not run inside the window";
    EXPECT_EQ(r.logout_from_admin, 1) << name << ": fromAdmin for the Logout";
    EXPECT_TRUE(r.text_ok) << name << ": fixpp's Logout is not the route's own ending";
    return r.up && r.staged && r.written && r.closed_in_from_admin && r.logout_from_admin == 1 &&
           r.text_ok;
}

// Row D1: the in-sequence Logout, the reference every route is read against.
route_spec d1() {
    return route_spec{.name = "D1", .logout = [](pr::Rig& rig) { return rig.msg("5", 3); }};
}

// Reads row D1 and the route in the same cell, prints both, and on a Release build without a
// sanitizer requires the route's count to be no greater than row D1's.
void read_against_d1(route_spec const& spec) {
    reading const ref = read_route(d1());
    reading const got = read_route(spec);
    bool const ok = expect_reached(ref, "D1") && expect_reached(got, spec.name);
#if FIXPP_SANITIZER_REPLACES_NEW
    (void)ok;
    GTEST_SKIP() << "operator-new replacement disabled under sanitizers; the route was reached";
#else
    // NOLINTNEXTLINE(modernize-use-std-print): std::println is C++23
    std::printf("[107 T163a] D1: %zu, %s: %zu global operator new calls in the window\n", ref.count,
                spec.name, got.count);
#ifdef NDEBUG
    if (ok) {
        EXPECT_LE(got.count, ref.count)
            << spec.name << ": more global operator new calls than row D1's";
    }
#else
    (void)ok;
#endif
#endif
}

// The counter counts: an allocation in an armed window is seen. Without this a zero below
// could mean only that the replacement is not linked.
TEST(Alloc107Receipt, TheCounterCountsAKnownAllocation) {
#if FIXPP_SANITIZER_REPLACES_NEW
    GTEST_SKIP() << "operator-new replacement disabled under sanitizers";
#else
    arm();
    // A raw new/delete pair on purpose: the known operator new the counter must see.
    // NOLINTBEGIN(cppcoreguidelines-owning-memory)
    int* volatile p = new int(7);
    delete p;
    // NOLINTEND(cppcoreguidelines-owning-memory)
    std::size_t const n = disarm();
    EXPECT_GE(n, 1U) << "the armed counter did not see a known operator new";
#endif
}

TEST(Alloc107Receipt, D1_InSequenceLogout) {
    reading const r = read_route(d1());
    bool const ok = expect_reached(r, "D1");
#if !FIXPP_SANITIZER_REPLACES_NEW
    // NOLINTNEXTLINE(modernize-use-std-print): std::println is C++23
    std::printf("[107 T163a] D1: %zu global operator new calls in the window\n", r.count);
#endif
    (void)ok;
}

// Row D5: Arm B's too-low Logout, below NextNumIn, no 43=Y, validation on.
TEST(Alloc107Receipt, D5_TooLowLogout) {
    read_against_d1(route_spec{.name = "D5",
                               .logout = [](pr::Rig& rig) { return rig.msg("5", 2); },
                               .want_text = "MsgSeqNum too low, expecting "});
}

// Row C3: fixpp's wait armed by its too-low Logout to a too-low Heartbeat, then the peer's
// Logout below NextNumIn.
TEST(Alloc107Receipt, C3_ArmedWait_TooLowLogout) {
    read_against_d1(
        route_spec{.name = "C3",
                   .stage =
                       [](pr::Rig& rig) {
                           rig.peer.send(rig.heartbeat(2));
                           return rig.run_until([&] {
                               return !pr::frames_of_type(rig.peer.received, "5").empty();
                           }) && !rig.peer.read_ended &&
                                  rig.state() != fsm_state::Disconnected;
                       },
                   .logout = [](pr::Rig& rig) { return rig.msg("5", 2); }});
}

// Row E1: validation off, a Logout below NextNumIn, no 43=Y.
TEST(Alloc107Receipt, E1_ValidationOff_OutOfSequenceLogout) {
    read_against_d1(route_spec{.name = "E1",
                               .validate_sequence_numbers = false,
                               .logout = [](pr::Rig& rig) { return rig.msg("5", 2); }});
}

// Row E2-upper: validation off, a 43=Y Logout above NextNumIn with a valid OrigSendingTime.
TEST(Alloc107Receipt, E2Upper_ValidationOff_PossDupLogoutAbove) {
    read_against_d1(route_spec{
        .name = "E2-upper", .validate_sequence_numbers = false, .logout = [](pr::Rig& rig) {
            return rig.msg("5", 10,
                           "43=Y\x01"
                           "122=" +
                               rig.sending_time() + "\x01");
        }});
}

// Rows A2 and A3: the initiator in LogonSent, the peer's Logout in place of its Logon, with
// and without reset_on_logout.
TEST(Alloc107Receipt, A2_LogonSent_Logout_KnobOn) {
    read_against_d1(route_spec{.name = "A2",
                               .role = session_role::initiator,
                               .logout = [](pr::Rig& rig) { return rig.msg("5", 1); }});
}

TEST(Alloc107Receipt, A3_LogonSent_Logout_KnobOff) {
    read_against_d1(route_spec{.name = "A3",
                               .role = session_role::initiator,
                               .reset_on_logout = false,
                               .logout = [](pr::Rig& rig) { return rig.msg("5", 1); }});
}

// Row A7: fixpp's close(graceful) Logout on the wire (LogoutSent), then the peer's Logout.
TEST(Alloc107Receipt, A7_LogoutSent_PeerLogout) {
    read_against_d1(route_spec{
        .name = "A7",
        .stage =
            [](pr::Rig& rig) {
                auto const s = rig.session();
                if (!s) return false;
                // close() runs on the session's strand (its precondition in session.hpp).
                asio::co_spawn(s->executor().underlying(),
                               s->close(fixpp::session::close_mode::graceful), asio::detached);
                return rig.run_until([&] {
                    return !pr::frames_of_type(rig.peer.received, "5").empty() &&
                           rig.state() == fsm_state::LogoutSent;
                });
            },
        .logout = [](pr::Rig& rig) { return rig.msg("5", 3); }});
}

// Row D9: a Logout above NextNumIn acknowledged at once (logout_disconnect_timeout_ms 0).
TEST(Alloc107Receipt, D9_TooHighLogout_AcknowledgedAtOnce) {
    read_against_d1(route_spec{.name = "D9",
                               .logout_disconnect_timeout_ms = 0,
                               .logout = [](pr::Rig& rig) { return rig.msg("5", 10); }});
}

// Row D10: a Logout above NextNumIn with the 103 mark set; fromAdmin at its receipt.
TEST(Alloc107Receipt, D10_TooHighLogout_MarkSet_FromAdminAtReceipt) {
    read_against_d1(
        route_spec{.name = "D10", .logout = [](pr::Rig& rig) { return rig.msg("5", 10); }});
}

// The gap deadline: a Heartbeat at 5 opens a gap (fixpp's ResendRequest), then the mock clock
// is stepped to the deadline in halves of HeartBtInt, a Heartbeat above NextNumIn delivered
// after each step but the last, as tests/session/test_105_wait_rig.hpp's
// run_logout_at_gap_deadline does. The peer's next number is then 9.
bool stage_gap_deadline(pr::Rig& rig) {
    auto const mark = rig.peer.received.size();
    rig.peer.send(rig.heartbeat(5));
    if (!rig.run_until(
            [&] { return !pr::frames_of_type(rig.peer.received.substr(mark), "2").empty(); })) {
        return false;
    }
    std::uint32_t seq = 6;
    for (int i = 0; i < 3; ++i) {
        // Staging (ci/mock-clock-staging-sweep.sh): KIND A, the gap deadline is read from the
        // clock by the next inbound frame's handler, with no waiter; a liveness sleep the
        // advance may wake is not the oracle.
        rig.clock->advance(std::chrono::seconds{5});
        if (!rig.deliver(rig.heartbeat(seq++))) return false;
    }
    // Staging (ci/mock-clock-staging-sweep.sh): KIND A, as the loop's advance above: the
    // peer's Logout after it reads the gap deadline from the clock.
    rig.clock->advance(std::chrono::seconds{5});
    // The handlers the advance made ready (the session's own liveness timers) run here, before
    // the window, so the window holds the Logout's handling only.
    rig.settle();
    return pr::frames_of_type(rig.peer.received.substr(mark), "5").empty() &&
           rig.state() != fsm_state::Disconnected;
}

// Rows D8a and D8b: at the gap deadline, a Logout below NextNumIn, and one above it.
TEST(Alloc107Receipt, D8a_GapDeadline_LogoutBelow) {
    read_against_d1(route_spec{.name = "D8a",
                               .heartbeat = std::chrono::seconds{10},
                               .stage = stage_gap_deadline,
                               .logout = [](pr::Rig& rig) { return rig.msg("5", 2); },
                               .want_text = "ResendRequest unanswered, expecting MsgSeqNum "});
}

TEST(Alloc107Receipt, D8b_GapDeadline_LogoutAbove) {
    read_against_d1(route_spec{.name = "D8b",
                               .heartbeat = std::chrono::seconds{10},
                               .stage = stage_gap_deadline,
                               .logout = [](pr::Rig& rig) { return rig.msg("5", 9); },
                               .want_text = "ResendRequest unanswered, expecting MsgSeqNum "});
}

}  // namespace
