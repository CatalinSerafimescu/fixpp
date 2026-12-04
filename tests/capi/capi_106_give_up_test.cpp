// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/capi/capi_106_give_up_test.cpp — 106-logon-guards-write-bounds (contract C-6; spec FR-009):
// the C-ABI witness of two observers of the give-up with a write blocked, driven through the public
// C ABI only.
//
// One C-ABI initiator on the real-time clock, HeartBtInt H = 1 s, so test_request_threshold
// T = 1.2 s (B-105-5), and logout_disconnect_timeout_ms B = 2000 ms, the default, which no C setter
// changes. Its raw peer's receive buffer is set small before it listens; the peer answers the
// Logon, then never reads until the session has ended. A second thread calls fixpp_session_send
// with frames near the session's outbound ceiling until one call returns an error: once the peer's
// window and the engine's socket buffer are full, a call's write is blocked.
//
// While the flood fills the send path the peer writes a Heartbeat every kKeepalive, so the
// session's inbound is never silent for T and its liveness loop writes no TestRequest, however
// long the fill takes. Once one call has been in flight for kParkedFor, and the last Heartbeat was
// written kParkedFor ago, the peer writes one NewOrderSingle, the re-base: its Span (before the
// write, and after the receive callback saw it) brackets L, the session's last inbound instant,
// and the peer then writes nothing more. A call still in flight for kParkedFor that then completes
// makes the cell re-base again. The liveness loop issues its TestRequest at L + T; it queues
// behind the write in flight then, and the give-up instant G depends on whether that TestRequest's
// write returns before the give-up (B-105-5's fresh window; data-model E-4, row 1):
//   - not written: G = L + 3T + 1 ns, the connection bound's (held_test_request_cap);
//   - written at w: G is the later of L + 2T and w + T, plus 1 ns. The TestRequest is issued no
//     earlier than L + T, so G is at or after L + 2T; while it is unwritten at L + 3T the bound
//     decides there, so G is before L + 4T.
// The close follows at G + B, and the call in flight then returns. Which path ran is read after
// the ending: the peer reads everything the session wrote, to end-of-stream, and the path is
// "written" when a TestRequest(35=1) is among those frames. A read that ends on an error or at its
// bound cannot tell, and fails the cell.
//
// fixpp_session_is_established is sampled every kSlice from the re-base until the flood's last
// call returns, each sample with the call in flight on both sides of it. With lo and hi the
// re-base's Span and G's lower side lo + 3T (not written) or lo + 2T (written), the cell asserts:
//   - reach: one sample ended before G's lower side while the returning call was in flight;
//   - every sample that ended before G's lower side read true;
//   - the returning call's result was FIXPP_ERR_CANCELLED (B-105-8's value), no earlier than
//     G's lower side + B and no later than hi + 3T + B + kMargin (not written) or
//     hi + 4T + B + kMargin (written);
//   - written: the TestRequest's SendingTime(52) is no earlier than the system clock read just
//     before lo, plus T, less kUtcTolerance: the session issues no TestRequest before L + T. On
//     this path the close follows w, not L. A session that did not read the re-base (L the last
//     keepalive, written kParkedFor or more before lo) issues its TestRequest that much earlier
//     when its loop is free then, and this clause sees it; when the loop's earlier emit (a
//     Heartbeat queued behind the parked write) returns after L + T, the TestRequest is issued
//     at that return whatever L is, and no clause of this cell can tell whether the session read
//     the re-base. The not-written path's lower side is the witness of the re-base;
//   - written: the call in flight at the re-base is not the one that returned (the write gate
//     holds a parked write until it completes, so no TestRequest passes it);
//   - fixpp_session_is_established read false after the ending.
// The instants are the C++ cells' (GiveUp106.* in ctest session_106_tests); the band's upper side
// here separates "returns" from "hangs". SendFlood's destructor disconnects the peer before the
// engine is destroyed, so a call still parked then fails on the reset connection rather than
// holding the destroy. The cell writes its path to stdout.
//
// CONDITIONS this cell depends on, checked by reading: the loopback peer's window closes once its
// receive buffer is full and the engine's send buffer then fills, so a write parks; a platform
// whose loopback buffering never parks a write fails the setup rather than passing. A platform
// that grows its send buffer while a write is parked can let that write return after the
// re-base, which is the written path. The session reads inbound frames while a write is parked.
// kParkedFor is under kKeepalive, and kKeepalive plus kParkedFor under T. kParkedFor is longer than
// one completing call on the slowest lane, or the cell re-bases more than once (a slower setup,
// not a weaker check). The session's close sends what its socket holds and then end-of-stream, so
// the peer can read every frame whose write returned. The session's SendingTime(52) has
// millisecond precision, as the peer's comparison string does.

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "fix/c_api/session.h"
#include "recovery_liveness_capi_support.hpp"

namespace {

namespace rl = fixpp::capi_test::rl;
using rl::SendFlood;
using rl::steady;
using rl::time_point;

constexpr std::uint32_t kHeartbeatS = 1;
constexpr std::chrono::milliseconds kThreshold{1200};      // 1.2 x HeartBtInt (B-105-5)
constexpr std::chrono::milliseconds kLogoutTimeout{2000};  // logout_disconnect_timeout_ms's default
// Scheduling margin past G + B. Re-derive by reading returned_at - (hi + 3T + B) in this cell's
// failure message on the slowest lane it runs on (asan, tsan, MSVC debug) and keeping this above
// it.
constexpr std::chrono::milliseconds kMargin{3000};
// How often the peer writes a Heartbeat while it waits for the park.
constexpr std::chrono::milliseconds kKeepalive{400};
// How long one call stays in flight, with no Heartbeat written, before the cell takes it as parked
// and re-bases.
constexpr std::chrono::milliseconds kParkedFor{300};
// How long the cell waits for a call of the flood to park; longer than the fill on the slowest lane
// the cell runs on, which the setup failure's message reports by its count of returned calls.
constexpr std::chrono::milliseconds kParkBudget{20000};
// The peer's SO_RCVBUF.
constexpr int kPeerReceiveBuffer = 4096;
// How far the system clock may move against the steady clock between the re-base and the
// TestRequest's stamp; under kParkedFor, by which the TestRequest of a session that did not read the
// re-base is stamped earlier.
constexpr std::chrono::milliseconds kUtcTolerance{50};
// How long the peer reads what the session wrote, after the ending, before it stops short of
// end-of-stream.
constexpr std::chrono::milliseconds kDrainBudget{20000};
[[nodiscard]] long long ms_of(steady::duration d) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(d).count();
}

// The re-base: the peer's last frame, written once one call of the flood has been in flight for
// kParkedFor, and that call's index.
struct Rebase {
    rl::Span at;
    std::uint64_t call = 0;
    // The system clock, read just before at.lo.
    std::chrono::system_clock::time_point utc_lo;
};

// SendingTime(52)'s text for `at`, as the session writes it (millisecond precision); two such
// texts compare as their instants do.
std::string sending_time_of(std::chrono::system_clock::time_point at) {
    std::array<char, 32> buf{};
    auto const r = fixpp::core::utc_time_to_fix_string(at, fixpp::core::fix_time_precision::millis,
                                                       std::span<char>{buf});
    if (!r) {
        ADD_FAILURE() << "utc_time_to_fix_string failed";
        return {};
    }
    return std::string{r->data(), r->size()};
}

// One sample of fixpp_session_is_established, bracketed by two readings of the clock, and the
// flood's call in flight on both sides of it (empty when none was, or the call changed).
struct Sample {
    time_point from;
    time_point to;
    bool established = false;
    std::optional<std::uint64_t> call;
};

// Writes the peer's keepalive Heartbeats until one call of the flood has been in flight for
// kParkedFor, and the last Heartbeat was written kParkedFor ago, then the re-base; returns it once
// the same call is still in flight kParkedFor after the re-base was received. A call that completes
// in the meantime makes it re-base again. Nullopt when the flood ends, a write or the re-base's
// receipt fails, or no park holds within kParkBudget.
std::optional<Rebase> rebase_once_parked(rl::CSession& s, rl::PeerLine& line,
                                         SendFlood const& flood) {
    auto const until = steady::now() + kParkBudget;
    auto keepalive_at = steady::now() - kKeepalive;
    std::optional<Rebase> rebase;
    for (std::uint64_t k = 0;;) {
        auto const now = steady::now();
        if (flood.done() || now >= until) return std::nullopt;
        auto const call = flood.in_flight();
        if (rebase) {
            if (call && call->call == rebase->call) {
                if (now - rebase->at.hi >= kParkedFor) return rebase;
            } else {
                rebase.reset();
            }
        }
        if (!rebase && call && now - call->started >= kParkedFor &&
            now - keepalive_at >= kParkedFor) {
            std::string const id = "R106-" + std::to_string(k++);
            auto const utc_lo = std::chrono::system_clock::now();
            Rebase next{{steady::now(), {}}, call->call, utc_lo};
            if (!line.write(line.wire.order(line.next_seq++, id))) return std::nullopt;
            while (!s.rec.received_id(id)) {
                if (steady::now() >= until) return std::nullopt;
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            next.at.hi = steady::now();
            rebase = next;
            continue;
        }
        if (!rebase && now - keepalive_at >= kKeepalive) {
            if (!line.write(line.wire.heartbeat(line.next_seq++))) return std::nullopt;
            keepalive_at = now;
        }
        std::this_thread::sleep_for(rl::kSlice);
    }
}

// Contract C-6: fixpp_session_send's 1.19 clause (a send blocked at the give-up's close returns
// FIXPP_ERR_CANCELLED) and fixpp_session_is_established's (false at the give-up's ending with a
// write blocked).
TEST(Capi106GiveUp, SendBlockedAtGiveUp_ReturnsCancelled_IsEstablishedFalse) {
    rl::Dictionary dict;
    ASSERT_NE(dict.handle, nullptr) << "setup: FIX44.xml did not load";
    rl::PeerLine line{rl::Wire{"INI-106", "ACC-106"}, kPeerReceiveBuffer};
    rl::CEngine engine{dict, {line.spec(kHeartbeatS)}};
    ASSERT_TRUE(engine.start()) << "setup: the engine did not start";
    rl::CSession& s = engine.session(0);
    ASSERT_TRUE(rl::answer_logon(s, line, kHeartbeatS).has_value())
        << "setup: the session did not establish";

    SendFlood flood{s, line};
    auto const rebase = rebase_once_parked(s, line, flood);
    if (!rebase) {
        ADD_FAILURE() << "setup: no call of the flood parked within the budget, or the re-base "
                         "failed; calls returned "
                      << flood.calls() << ", flood ended " << flood.done();
        return;
    }
    auto const& at = rebase->at;
    // The flood's last call returns by the written path's latest close plus kMargin.
    auto const wait_until = at.hi + 4 * kThreshold + kLogoutTimeout + kMargin;

    std::vector<Sample> samples;
    while (!flood.done() && steady::now() < wait_until) {
        Sample smp;
        auto const before = flood.in_flight();
        smp.from = steady::now();
        smp.established = s.established();
        smp.to = steady::now();
        auto const after = flood.in_flight();
        if (before && after && before->call == after->call) smp.call = before->call;
        samples.push_back(smp);
        std::this_thread::sleep_for(rl::kSlice);
    }
    bool const returned = flood.wait_done(steady::now());
    EXPECT_TRUE(returned)
        << "the parked send did not return by hi + 4T + B + margin; calls returned "
        << flood.calls();
    if (!returned) return;
    rl::EstablishedWatch watch{s};
    watch.watch_until(steady::now() + rl::kStepBudget);
    EXPECT_TRUE(watch.first_false.has_value())
        << "fixpp_session_is_established still read true after the ending";

    // The path: the peer reads what the session wrote, to end-of-stream.
    auto const drain_until = steady::now() + kDrainBudget;
    while (line.read_next(drain_until)) {
    }
    if (!line.sock.eof()) {
        ADD_FAILURE() << "the peer's read of what the session wrote ended "
                      << (line.read_failed ? "on an error" : "at its bound")
                      << " before end-of-stream, so whether a TestRequest was written cannot be "
                         "told; frames read "
                      << line.seen.size();
        return;
    }
    std::optional<std::size_t> test_request;
    for (std::size_t i = 0; i < line.seen.size(); ++i) {
        if (rl::is_type(line.seen[i].frame, "1")) {
            test_request = i;
            break;
        }
    }
    bool const written = test_request.has_value();
    auto const give_up_lo = at.lo + (written ? 2 : 3) * kThreshold;
    auto const close_lo = give_up_lo + kLogoutTimeout;
    auto const close_hi = at.hi + (written ? 4 : 3) * kThreshold + kLogoutTimeout;

    // The readings kMargin's recipe and the path count are re-derived from, on every run.
    std::cout << "[capi_106_give_up] path: "
              << (written ? "TestRequest written (frame " + std::to_string(*test_request + 1) +
                                " of " + std::to_string(line.seen.size()) + " read)"
                          : "no TestRequest written (" + std::to_string(line.seen.size()) +
                                " frames read)")
              << "; returning call " << flood.last_call() << " (in flight at the re-base: call "
              << rebase->call << ") started at lo - " << ms_of(at.lo - flood.started_at())
              << " ms; returned at lo + " << ms_of(flood.returned_at() - at.lo)
              << " ms; the path's close band is lo + " << ms_of(close_lo - at.lo) << " ms to hi + "
              << ms_of(close_hi - at.hi) << " ms + margin\n";

    bool reached = false;
    for (auto const& smp : samples) {
        if (smp.to >= give_up_lo) break;
        EXPECT_TRUE(smp.established)
            << "fixpp_session_is_established read false at lo + " << ms_of(smp.from - at.lo)
            << " ms, before the give-up's lower side, with a send parked";
        reached = reached || (smp.established && smp.call == flood.last_call());
    }
    EXPECT_TRUE(reached) << "setup: no sample ended before the give-up's lower side while the "
                            "returning call was in flight";

    EXPECT_EQ(flood.rc(), FIXPP_ERR_CANCELLED) << "the parked send's result";
    EXPECT_GE(flood.returned_at(), close_lo - rl::kSlice)
        << "returned " << ms_of(close_lo - flood.returned_at()) << " ms before the path's lo + "
        << ms_of(close_lo - at.lo) << " ms";
    EXPECT_LE(flood.returned_at(), close_hi + kMargin)
        << "returned " << ms_of(flood.returned_at() - close_hi) << " ms after the path's hi + "
        << ms_of(close_hi - at.hi) << " ms";

    if (written) {
        std::string const stamped = rl::field(line.seen[*test_request].frame, 52);
        std::string const floor = sending_time_of(rebase->utc_lo + kThreshold - kUtcTolerance);
        EXPECT_GE(stamped, floor)
            << "the TestRequest's SendingTime(52) " << stamped
            << " is before the re-base's system time plus T (" << floor
            << ", less the tolerance): the session issued it as if the re-base was not read";
        EXPECT_NE(flood.last_call(), rebase->call)
            << "a TestRequest was written while the call in flight at the re-base stayed parked";
    }
}

}  // namespace
