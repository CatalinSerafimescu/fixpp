// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/capi/recovery_liveness_capi_witness_test.cpp — fixpp#536, fixpp#537, fixpp#538: the
//
// 105-transport-liveness (the R-2 wait, contract C-2) supersedes, for every Logout on C-2's
// "Which Logouts" list, the "Logout, then Disconnected at once" ending this file pinned: the
// session stays Active until the peer's Logout or the bound (logout_disconnect_timeout_ms from
// the Logout's write start), and ends there; the cells read it through
// tests/support/r2_wait_reading.hpp or their fixture's form of it.
// C-ABI witnesses of the 1.12 clause (.specify/536-537-538-recovery-liveness.md §6.2,
// owner ruling R-8). One cell per witness of that section's table; each cell's comment
// names its row by the row's first words.
//
// In every cell a C-ABI engine on a real clock faces raw TCP peers
// (recovery_liveness_capi_support.hpp). The cell asserts only what a C caller and the
// peer can see (the Capi107Edge cells also read the underlying Session through the engine's
// internal registry, and lower its inbound entry cap there; their block says why):
//   - fixpp_session_is_established, sampled while the peer waits;
//   - the result of fixpp_session_close, and when the call returned;
//   - the messages the receive callback was invoked for, in order;
//   - the frames the peer read, when it read them, and whether its connection ended.
//
// How a cell is laid out:
//   - a check that the trace was set up (the session established, the stimulus was
//     written, the session reacted to it) is an ASSERT whose message begins "setup:";
//   - the assertions of the row are EXPECTs. Their messages print what the cell saw, so
//     the output of a failing cell says what the tree under test did.
//
// Controls. A cell named Control_* runs a witness's body with another stimulus, one
// whose outcome the 1.12 clause does not change: it shows that the witness's observers
// can report the value the witness expects. The witness and its control differ in the
// arguments of one call.
//
// Times. A cell that samples inside a window runs at a heartbeat interval of two
// seconds, the value §6.2 gives, so that half an interval is a margin of one second on
// either side of a sample. Every bound is derived from the timer it competes with, and
// the derivation is at the constant or at the wait.
//
// The suites are named by issue, so that `--gtest_filter=Capi538Witness.*` selects the
// cells of one mechanism, and `--gtest_filter=*.Control_*` the controls.

#include <gtest/gtest.h>

#include <algorithm>
#include <asio/error.hpp>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include "fix/c_api/session.h"
#include "recovery_liveness_capi_support.hpp"

// 107 (tasks.md T029): the reach witness's internal-access seam and the cap seam.
#include <asio/any_io_executor.hpp>
#include <asio/awaitable.hpp>
#include <asio/co_spawn.hpp>
#include <asio/use_future.hpp>
#include <future>
#include <iostream>
#include <memory>

#include "capi_internal.hpp"
#include "fixpp/session/session.hpp"
#include "fixpp/wire/offset_table.hpp"
#include "support/session_test_access.hpp"

using namespace std::chrono_literals;
using namespace fixpp::capi_test::rl;

namespace {

// The heartbeat interval of a cell that samples inside a window (§6.2).
constexpr std::uint32_t kWindowHeartBtInt = 2;
constexpr std::chrono::milliseconds kHb{kWindowHeartBtInt * 1000};

// The heartbeat interval of a cell whose trace needs no liveness traffic: longer than
// the cell runs, so the session's liveness loop writes nothing during it.
constexpr std::uint32_t kQuietHeartBtInt = 30;

// SessionConfig's default logout_disconnect_timeout_ms, which the C ABI has no setter
// for: how long fixpp_session_close waits for the peer's answer to its Logout.
constexpr std::chrono::milliseconds kLogoutTimeout{2000};

// The CompIDs of a cell with one session.
Wire one_session() { return Wire{"INI-RL", "ACC-RL"}; }

// A frame as its distinguishing fields, for a failure message.
std::string summary(std::string_view frame) {
    std::string out;
    for (int const tag : {35, 34, 43, 7, 16, 36, 45, 58, 112, 123, 371, 372, 373, 11}) {
        if (auto const v = field(frame, tag); !v.empty()) {
            out += std::to_string(tag) + "=" + v + " ";
        }
    }
    return out;
}

// The frames of `seen` as summaries, one per line, each with its time after `origin`.
std::string summaries(std::vector<Seen> const& seen, time_point origin) {
    if (seen.empty()) return " (none)";
    std::string out;
    for (auto const& s : seen) {
        out += "\n    " + std::to_string(ms_between(origin, s.at).count()) + " ms  " +
               summary(s.frame);
    }
    return out;
}

// What a cell saw, for a failure message: when fixpp_session_is_established first
// read false, whether the peer's connection ended, and what the peer read. Times are
// counted from `origin`, which `since` names.
std::string observed(PeerLine const& line, EstablishedWatch const& watch, time_point origin,
                     std::string_view since) {
    std::string out = "\n  times are in ms after " + std::string{since};
    out += "\n  fixpp_session_is_established: ";
    out += watch.first_false
               ? "first read false at " +
                     std::to_string(ms_between(origin, *watch.first_false).count()) + " ms"
               : std::string{"never read false while it was sampled"};
    out += "\n  the peer's connection: ";
    out += line.sock.eof() ? "ended by end-of-stream" : line.read_failed ? "a read failed" : "open";
    out += "\n  frames the peer read:" + summaries(line.seen, origin);
    return out;
}

// The origin of a cell with a gap: the peer's write of the frame that opened it.
constexpr std::string_view kSinceGap = "the peer wrote the frame that opened the gap";
// The origin of a cell whose peer went silent: its read of the session's TestRequest.
constexpr std::string_view kSinceTestRequest = "the peer read the session's TestRequest";

bool read_any(PeerLine const& line, std::string_view msg_type) {
    return std::ranges::any_of(line.seen,
                               [&](Seen const& s) { return is_type(s.frame, msg_type); });
}

// A Heartbeat of the peer's, by its MsgSeqNum and its TestReqID(112).
enum class Number { above_expected, in_sequence };
enum class TestReqId { the_requested, another };

// ── fixpp#537: the traffic of an unfilled gap ───────────────────────────────

// How often the peer writes into an open gap: twice per interval. Every such frame
// refreshes the session's inbound liveness, so the liveness loop, which asks for a
// Heartbeat after one interval without a frame, asks for none.
constexpr std::chrono::milliseconds kGapTrafficPeriod = kHb / 2;

// What the peer did and read while it wrote into an open gap.
struct GapRun {
    std::vector<std::uint32_t> written;  // MsgSeqNum of each frame written into the gap
    std::optional<Seen> logout;          // the Logout that ended the run, when one was read
};

// The peer writes `stimulus(seq)` into the gap every kGapTrafficPeriod, starting one
// period after it read the ResendRequest, each frame with its next MsgSeqNum, which is
// above the gap. The run ends only when the peer reads a Logout, or at its bound: a
// verdict that the peer read no Logout holds only if the peer went on writing and
// reading past the gap's deadline. That deadline is two intervals after
// the gap opened, and it is tested when a frame arrives; the first frame written at or
// after it is at most one period late, and the bound allows half an interval more for
// the session's answer to be read.
// With `answer_test_requests`, the peer answers a TestRequest with a Heartbeat that
// carries its TestReqID(112) and the next MsgSeqNum.
GapRun run_gap_traffic(PeerLine& line, EstablishedWatch& watch, Gap const& gap,
                       std::function<std::string(std::uint32_t)> const& stimulus,
                       bool answer_test_requests = false) {
    auto const until = gap.at.hi + (2 * kHb) + kGapTrafficPeriod + (kHb / 2);
    GapRun run;
    auto next_write = gap.at.hi + kGapTrafficPeriod;
    while (!line.ended()) {
        auto const now = steady::now();
        if (now >= until) break;
        if (now >= next_write) {
            std::uint32_t const seq = line.next_seq++;
            if (!line.write(stimulus(seq))) break;
            run.written.push_back(seq);
            next_write += kGapTrafficPeriod;
        }
        if (auto s = line.read_next(std::min(until, now + kSlice))) {
            if (is_type(s->frame, "5")) {
                run.logout = s;
                break;
            }
            if (answer_test_requests && is_type(s->frame, "1")) {
                (void)line.write(line.wire.heartbeat(line.next_seq++, field(s->frame, 112)));
            }
        }
        watch.sample();
    }
    return run;
}

// The ending of §4.6's condition (a), as the row "With a heartbeat interval set" states
// it for each of its witnesses: the peer reads a Logout with Text(58), no earlier than
// two intervals after it opened the gap; then 105-transport-liveness's R-2 wait (below).
void expect_deadline_logout(PeerLine& line, EstablishedWatch& watch, Gap const& gap,
                            GapRun const& run) {
    bool const logout_with_text = run.logout && !field(run.logout->frame, 58).empty();
    EXPECT_TRUE(logout_with_text)
        << "the peer reads a Logout with Text(58) once the gap has gone two intervals "
           "without an advance"
        << observed(line, watch, gap.at.lo, kSinceGap);
    if (run.logout) {
        // The peer wrote the frame that opened the gap at gap.at.lo, so the session
        // entered the gap no earlier than that.
        EXPECT_GE(ms_between(gap.at.lo, run.logout->at).count(), (2 * kHb).count())
            << "the Logout was read before two intervals had passed since the gap opened";
    }
    // 105-transport-liveness (R-2, contract C-2) supersedes "fixpp_session_is_established
    // turns false at the Logout, and the connection is still open (fixpp#534)": the session
    // stays established and the connection open through the wait, and both end at its bound,
    // kLogoutTimeout after the Logout's write started, which is no later than the peer's read
    // of it. The band is kHb / 4 before that instant and kHb / 2 after it, so a bound widened by
    // less than kHb / 2 passes here: a priced survivor on this real-time cell, whose exact bound
    // the mock-clock cells pin (LogoutWait105.Bound_EofAtExactlyTheBound).
    if (!run.logout) return;
    auto const bound = run.logout->at + kLogoutTimeout;
    EXPECT_TRUE(line.open_through(bound - (kHb / 4)))
        << "the connection ended before the wait's bound"
        << observed(line, watch, gap.at.lo, kSinceGap);
    watch.sample();
    EXPECT_FALSE(watch.first_false.has_value())
        << "fixpp_session_is_established turned false before the wait's bound"
        << observed(line, watch, gap.at.lo, kSinceGap);
    EXPECT_FALSE(line.open_through(bound + (kHb / 2)))
        << "no end of the connection at the wait's bound"
        << observed(line, watch, gap.at.lo, kSinceGap);
    watch.sample();
    EXPECT_TRUE(watch.first_false.has_value())
        << "fixpp_session_is_established did not turn false at the wait's bound"
        << observed(line, watch, gap.at.lo, kSinceGap);
}

// One session at a two-second interval, established, with a gap its peer opened.
struct GapScene {
    Dictionary dict;
    PeerLine line;
    CEngine engine;
    std::optional<Gap> gap;

    explicit GapScene(Wire wire = one_session())
        : line{std::move(wire)}, engine{dict, {line.spec(kWindowHeartBtInt)}} {}

    [[nodiscard]] CSession& session() { return engine.session(0); }

    // Starts the engine, answers the Logon and opens the gap. Empty on success, else
    // the step that failed.
    [[nodiscard]] std::string open() {
        if (!engine.start()) return "the engine did not start";
        if (!answer_logon(session(), line, kWindowHeartBtInt)) {
            return "the session did not establish";
        }
        gap = open_gap(line, "OPENS-GAP");
        if (!gap) return "the frame above the expected number drew no ResendRequest from it";
        if (!session().established()) return "the session ended at the frame that opened the gap";
        return {};
    }
};

// ── Row: "A second too-high frame while a resend is outstanding is ignored" ──

// The peer withholds two numbers and writes a third: the gap. It then writes
// `frames_above` more frames above the expected number, and only then the replay of
// every number from the gap's first, each with PossDupFlag(43)=Y and
// OrigSendingTime(122), and a TestRequest in sequence. The answer to that TestRequest
// shows that every frame before it has been processed.
//
// fixpp_session_is_established stays true, sampled from the peer's writes to the
// TestRequest's answer; the peer reads no second ResendRequest; and after the replay
// the receive callback has each message once, in order.
void frames_above_then_replay_cell(std::uint32_t frames_above) {
    Dictionary dict;
    PeerLine line{one_session()};
    CEngine engine{dict, {line.spec(kQuietHeartBtInt)}};
    ASSERT_TRUE(engine.start()) << "setup: the engine did not start";
    CSession& s = engine.session(0);
    ASSERT_TRUE(answer_logon(s, line, kQuietHeartBtInt).has_value())
        << "setup: the session did not establish";

    auto const gap = open_gap(line, "M" + std::to_string(line.next_seq + 2));
    ASSERT_TRUE(gap.has_value())
        << "setup: the frame above the expected number drew no ResendRequest from it";
    ASSERT_TRUE(s.established()) << "setup: the session ended at the frame that opened the gap";
    std::size_t const read_before = line.seen.size();

    // The peer's next number is the one after the frame that opened the gap.
    std::uint32_t const last = line.next_seq - 1U + frames_above;
    bool written = true;
    for (std::uint32_t seq = line.next_seq; seq <= last; ++seq) {
        written = written && line.write(line.wire.order(seq, "M" + std::to_string(seq)));
    }
    auto const above_written = steady::now();
    std::vector<std::string> replayed;
    for (std::uint32_t seq = gap->begin; seq <= last; ++seq) {
        std::string const orig = utc_now_sending_time();
        replayed.push_back("M" + std::to_string(seq));
        written = written && line.write(line.wire.poss_dup_order(seq, replayed.back(), orig));
    }
    written = written && line.write(line.wire.test_request(last + 1U, "AFTER-REPLAY"));
    ASSERT_TRUE(written) << "setup: the peer could not write its frames";

    // The session answers a TestRequest at once; kStepBudget bounds the wait and
    // competes with no timer of the session, whose heartbeat interval is longer.
    EstablishedWatch watch{s};
    bool answered = false;
    auto const until = steady::now() + kStepBudget;
    while (!answered && !line.ended() && steady::now() < until) {
        watch.sample();
        if (auto f = line.read_next(std::min(until, steady::now() + kSlice))) {
            answered = is_type(f->frame, "0") && field(f->frame, 112) == "AFTER-REPLAY";
        }
    }
    watch.sample();

    EXPECT_FALSE(watch.first_false.has_value())
        << "fixpp_session_is_established stays true through the frames above the expected "
           "number and the replay"
        << observed(line, watch, above_written,
                    "the peer wrote its frames above the expected number");
    auto const second_requests =
        std::count_if(line.seen.begin() + static_cast<std::ptrdiff_t>(read_before), line.seen.end(),
                      [](Seen const& f) { return is_type(f.frame, "2"); });
    EXPECT_EQ(second_requests, 0) << "the peer reads no second ResendRequest";
    EXPECT_TRUE(answered) << "the session answers a TestRequest written after the replay";
    EXPECT_EQ(s.rec.received_snapshot(), replayed)
        << "after the replay the receive callback has each message once, in order";
}

TEST(Capi537Witness, SecondTooHighFrame_IsIgnored) { frames_above_then_replay_cell(1); }

// The same trace with no second frame above the expected number.
TEST(Capi537Witness, Control_OneTooHighFrame_ReplayIsDelivered) {
    frames_above_then_replay_cell(0);
}

// ── Row: "With a heartbeat interval set, an unfilled gap ends with a Logout" ──

// Witness (1): the peer keeps writing application frames above the expected number,
// and answers each TestRequest.
TEST(Capi537Witness, Deadline_TooHighApplicationFrames_Logout) {
    GapScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    EstablishedWatch watch{scene.session()};
    auto const run = run_gap_traffic(
        scene.line, watch, *scene.gap,
        [&](std::uint32_t seq) { return scene.line.wire.order(seq, "ABOVE"); },
        /*answer_test_requests=*/true);
    ASSERT_GE(run.written.size(), 1U) << "setup: no second frame above the expected number";
    expect_deadline_logout(scene.line, watch, *scene.gap, run);
}

// 105-transport-liveness (spec.md Clarifications, the Phase 4 implementation session; the
// ~Session assertion): the C ABI's destroy during the R-2 wait. The scene, and with it
// fixpp_engine_destroy, ends while the session still waits after the deadline's Logout (the
// session established and the connection open there); the engine's stop closes the session,
// whose close() joins the ending bound before the Session is destroyed. The discriminating
// oracle is ~Session's assertion on the bound's counter, compiled in this build's assertions;
// the cell's own assertions show the destroy is reached inside the wait.
TEST(Capi537Witness, Deadline_DestroyDuringTheWait_NoBoundOutlivesTheSession) {
    bool in_wait = false;
    {
        GapScene scene;
        ASSERT_EQ(scene.open(), "") << "setup";
        EstablishedWatch watch{scene.session()};
        auto const run = run_gap_traffic(
            scene.line, watch, *scene.gap,
            [&](std::uint32_t seq) { return scene.line.wire.order(seq, "ABOVE"); },
            /*answer_test_requests=*/true);
        ASSERT_TRUE(run.logout.has_value()) << "setup: no deadline Logout";
        watch.sample();
        in_wait = !watch.first_false.has_value() && !scene.line.ended();
    }
    EXPECT_TRUE(in_wait) << "the destroy was not reached inside the wait";
}

// The two other forms of witness (1): every frame the peer writes after opening the
// gap is `stimulus`. A session that reads none of them inside an interval asks for a
// Heartbeat, so a TestRequest read by the peer means its frames did not arrive as
// traffic.
void deadline_form_cell(std::function<std::string(PeerLine&, std::uint32_t)> const& stimulus) {
    GapScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    EstablishedWatch watch{scene.session()};
    auto const run = run_gap_traffic(scene.line, watch, *scene.gap,
                                     [&](std::uint32_t seq) { return stimulus(scene.line, seq); });
    ASSERT_GE(run.written.size(), 1U) << "setup: no frame was written into the gap";
    ASSERT_FALSE(read_any(scene.line, "1"))
        << "setup: the session asked for a Heartbeat, so the peer's frames did not reach it "
           "inside every interval"
        << observed(scene.line, watch, scene.gap->at.lo, kSinceGap);
    expect_deadline_logout(scene.line, watch, *scene.gap, run);
}

// The Heartbeat form: a Heartbeat above the expected number.
TEST(Capi537Witness, Deadline_TooHighHeartbeats_Logout) {
    deadline_form_cell([](PeerLine& line, std::uint32_t seq) { return line.wire.heartbeat(seq); });
}

// The PossDup form: an application frame above the expected number with
// PossDupFlag(43)=Y and an OrigSendingTime(122) that is not later than its
// SendingTime(52).
TEST(Capi537Witness, Deadline_TooHighPossDupFrames_Logout) {
    deadline_form_cell([](PeerLine& line, std::uint32_t seq) {
        std::string const orig = utc_now_sending_time();
        return line.wire.poss_dup_order(seq, "DUP", orig);
    });
}

// The Rejects the peer read that name `ref_tag` in RefTagID(371).
std::size_t rejects_naming(PeerLine const& line, std::string_view ref_tag) {
    return static_cast<std::size_t>(std::ranges::count_if(line.seen, [&](Seen const& s) {
        return is_type(s.frame, "3") && field(s.frame, 371) == ref_tag;
    }));
}

// Witness (2): inside every interval the peer writes an application frame above the
// expected number with PossDupFlag(43)=Y and the OrigSendingTime(122) that
// `orig_sending_time` gives. It reads Rejects, then the Logout.
void deadline_after_rejected_poss_dup(std::optional<std::string> const& orig_sending_time) {
    GapScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    EstablishedWatch watch{scene.session()};
    auto const run = run_gap_traffic(scene.line, watch, *scene.gap, [&](std::uint32_t seq) {
        return scene.line.wire.poss_dup_order(seq, "DUP", orig_sending_time);
    });
    ASSERT_GE(run.written.size(), 1U) << "setup: no PossDup frame above the expected number";
    EXPECT_GE(rejects_naming(scene.line, "122"), 1U)
        << "the peer reads Rejects naming OrigSendingTime(122) before the Logout"
        << observed(scene.line, watch, scene.gap->at.lo, kSinceGap);
    expect_deadline_logout(scene.line, watch, *scene.gap, run);
}

TEST(Capi537Witness, Deadline_PossDupWithoutOrigSendingTime_RejectsThenLogout) {
    deadline_after_rejected_poss_dup(std::nullopt);
}

// The second form of witness (2): a 122 that does not parse.
TEST(Capi537Witness, Deadline_PossDupWithUnparseableOrigSendingTime_RejectsThenLogout) {
    deadline_after_rejected_poss_dup(std::string{"NOT-A-TIME"});
}

// Witness (3): inside every interval the peer writes a Reset-mode SequenceReset whose
// own MsgSeqNum is above the expected number and whose NewSeqNo(36) is below it. It
// reads a Reject for each, and for the one that meets the deadline a Reject and then
// the Logout.
TEST(Capi537Witness, Deadline_ResetBelowExpected_RejectsThenLogout) {
    GapScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    ASSERT_GT(scene.gap->begin, 1U) << "setup: no NewSeqNo below the expected number";
    EstablishedWatch watch{scene.session()};
    auto const run = run_gap_traffic(scene.line, watch, *scene.gap, [&](std::uint32_t seq) {
        return scene.line.wire.sequence_reset(seq, scene.gap->begin - 1U);
    });
    ASSERT_GE(run.written.size(), 1U) << "setup: no SequenceReset above the expected number";
    EXPECT_GE(rejects_naming(scene.line, "36"), 1U)
        << "the peer reads Rejects naming NewSeqNo(36) before the Logout"
        << observed(scene.line, watch, scene.gap->at.lo, kSinceGap);
    // The run ends at the Logout, so the Logout is the last frame read.
    bool reject_then_logout = false;
    if (run.logout && scene.line.seen.size() >= 2) {
        auto const& before = scene.line.seen[scene.line.seen.size() - 2].frame;
        reject_then_logout = is_type(before, "3") && field(before, 371) == "36" &&
                             field(before, 45) == std::to_string(run.written.back());
    }
    EXPECT_TRUE(reject_then_logout)
        << "the frame read just before the Logout is the Reject of the last SequenceReset "
           "the peer wrote";
    expect_deadline_logout(scene.line, watch, *scene.gap, run);
}

// ── Row: "With CompIDs that leave no room for the Logout's text" ─────────────

// A session of its own, whose SenderCompID is the longest at which the peer still
// reads the session's Logon, found on this cell's configuration. The Logout the
// deadline writes carries a text and so does not fit where the Logon just did; the
// ResendRequest for a small expected number does. The peer opens a gap and writes an
// application frame above the expected number inside every interval, which also keeps
// the session from sending a TestRequest.
//
// Sampled from the peer's second frame until half an interval before the deadline,
// fixpp_session_is_established stays true. After two intervals with no advance it
// turns false, the peer has read no Logout, and the connection closes at once
// (105-transport-liveness, FR-001: no Logout was sent, so no wait is armed).
// The control is Deadline_TooHighApplicationFrames_Logout: the same trace at CompIDs
// that leave room, where the peer reads the Logout.
TEST(Capi537Witness, Deadline_CompIdsLeaveNoRoomForTheLogout_EndsSilentlyAndClosesAtOnce) {
    Dictionary dict;
    auto const boundary = longest_sender_comp_id_with_logon(dict, kWindowHeartBtInt);
    ASSERT_TRUE(boundary.has_value())
        << "setup: no SenderCompID length was found at which the peer reads the session's "
           "Logon and at one byte more it does not";

    GapScene scene{wire_with_sender_of(*boundary)};
    ASSERT_EQ(scene.open(), "") << "setup, at the boundary CompIDs";
    EstablishedWatch watch{scene.session()};
    auto const run = run_gap_traffic(scene.line, watch, *scene.gap, [&](std::uint32_t seq) {
        return scene.line.wire.order(seq, "ABOVE");
    });
    ASSERT_GE(run.written.size(), 1U) << "setup: no second frame above the expected number";

    // The deadline is two intervals after the session entered the gap, which is no
    // earlier than the peer's write at gap.at.lo.
    auto const before_the_bound = scene.gap->at.lo + (2 * kHb) - (kHb / 2);
    EXPECT_TRUE(!watch.first_false || *watch.first_false >= before_the_bound)
        << "fixpp_session_is_established is still true after the second frame above the "
           "expected number, sampled until half an interval before the deadline"
        << observed(scene.line, watch, scene.gap->at.lo, kSinceGap);
    EXPECT_TRUE(watch.first_false.has_value())
        << "fixpp_session_is_established turns false once the gap has gone two intervals "
           "without an advance"
        << observed(scene.line, watch, scene.gap->at.lo, kSinceGap);
    EXPECT_FALSE(read_any(scene.line, "5"))
        << "the peer reads no Logout" << observed(scene.line, watch, scene.gap->at.lo, kSinceGap);
    EXPECT_FALSE(scene.line.open_through(steady::now() + (kHb / 4)))
        << "the connection is still open after the silent ending";
}

// The row's sentence for an interval never set: such a session runs at the session's
// default interval, and has the deadline. A C cell of the deadline itself would wait two
// default intervals on the real clock, so the deadline's half is the C++ cell
// GapDeadlineIntervalNeverSet.OutOfSequenceSite_FrameAtTwiceTheDefaultIntervalDrawsTheLogout
// (tests/session/test_537_gap_deadline.cpp). This half: a C session configured without a
// call of fixpp_session_config_set_heartbeat_seconds has its interval unset, which its Logon
// shows as HeartBtInt(108)=30, the session's default. The control sets the interval to 0,
// which its Logon carries as 0: the two differ in the spec of the one session.
void logon_heartbeat_interval_cell(bool set_to_zero, std::string_view expected_108) {
    Dictionary dict;
    PeerLine line{one_session()};
    CEngine engine{dict, {set_to_zero ? line.spec(0) : line.spec_interval_never_set()}};
    ASSERT_TRUE(engine.start()) << "setup: the engine did not start";
    ASSERT_TRUE(line.sock.accept()) << "setup: the session did not connect";
    auto const logon = line.read_until([](std::string const& f) { return is_type(f, "A"); },
                                       steady::now() + kStepBudget);
    ASSERT_TRUE(logon.has_value()) << "setup: the peer read no Logon";
    EXPECT_EQ(field(logon->frame, 108), expected_108)
        << "HeartBtInt(108) of the session's Logon, with the interval "
        << (set_to_zero ? "set to 0" : "never set");
}

TEST(Capi537Witness, IntervalNeverSet_LogonCarriesTheDefaultInterval) {
    logon_heartbeat_interval_cell(false, "30");
}

TEST(Capi537Witness, Control_IntervalSetToZero_LogonCarriesZero) {
    logon_heartbeat_interval_cell(true, "0");
}

// ── Row: "While a resend is outstanding, a too-high Heartbeat answers" ───────

// The peer opens a gap at E and goes silent. One interval later the liveness loop asks
// for a Heartbeat; the returned TestRequest is that one, read no later than a quarter
// interval after E + HB.
struct GapTestRequest {
    std::string failed;  // empty on success, else the step that failed
    std::string id;      // its TestReqID(112)
};
GapTestRequest read_gap_test_request(GapScene& scene) {
    if (auto failed = scene.open(); !failed.empty()) return {failed, {}};
    auto const& gap = *scene.gap;
    // The sample offsets below are counted on the peer's side; they hold for the
    // session's clock only while the two sides agree on E to within their margin.
    if (gap.at.hi - gap.at.lo >= kHb / 4) {
        return {"the gap opened too slowly for its time to be known to a quarter interval", {}};
    }
    auto const tr = scene.line.read_until([](std::string const& f) { return is_type(f, "1"); },
                                          gap.at.hi + kHb + (kHb / 4));
    if (!tr) return {"no TestRequest was read one interval after the gap opened", {}};
    if (tr->at < gap.at.lo + kHb)
        return {"the TestRequest came before one interval had passed", {}};
    std::string id = field(tr->frame, 112);
    if (id.empty()) return {"the TestRequest carries no TestReqID(112)", {}};
    return {{}, std::move(id)};
}

// The peer answers that TestRequest with a Heartbeat and writes nothing more. The
// Heartbeat's MsgSeqNum is above the expected number, or is the expected number; its
// TestReqID(112) is the TestRequest's, or another.
//
// With the TestRequest's id (witness (1)), the window is one interval wide: a session
// whose TestRequest went unanswered ends at its grace check, at E + 2 HB, and one
// whose answer was taken ends at the grace check of the next TestRequest, near
// E + 3 HB. fixpp_session_is_established is sampled from the answer until E + 2.5 HB,
// and stays true.
//
// With another id (witness (2)), 109 (FR-011) supersedes the session's ending at that
// frame: fixpp_session_is_established is still true when sampled at E + 1.5 HB, counted
// from the peer's write that opened the gap, which is not later than E. That is half an
// interval before the unanswered TestRequest's grace check.
void gap_heartbeat_cell(Number number, TestReqId id) {
    GapScene scene;
    auto const tr = read_gap_test_request(scene);
    ASSERT_EQ(tr.failed, "") << "setup";
    std::uint32_t const seq =
        number == Number::above_expected ? scene.line.next_seq++ : scene.gap->begin;
    std::string const answer_id = id == TestReqId::the_requested ? tr.id : tr.id + "-OTHER";
    ASSERT_TRUE(scene.line.write(scene.line.wire.heartbeat(seq, answer_id)))
        << "setup: the peer could not write its answer";

    EstablishedWatch watch{scene.session()};
    if (id == TestReqId::the_requested) {
        watch.watch_until(scene.gap->at.hi + (2 * kHb) + (kHb / 2));
        EXPECT_FALSE(watch.first_false.has_value())
            << "fixpp_session_is_established is true two and a half intervals after the gap "
               "opened, the peer's Heartbeat having answered the session's TestRequest"
            << observed(scene.line, watch, scene.gap->at.lo, kSinceGap);
    } else {
        std::this_thread::sleep_until(scene.gap->at.lo + kHb + (kHb / 2));
        watch.sample();
        EXPECT_FALSE(watch.first_false.has_value())
            << "fixpp_session_is_established is true one and a half intervals after the gap "
               "opened, the peer's Heartbeat having carried another TestReqID(112)"
            << observed(scene.line, watch, scene.gap->at.lo, kSinceGap);
    }
}

TEST(Capi537Witness, GapHeartbeat_AnswersTheTestRequest) {
    gap_heartbeat_cell(Number::above_expected, TestReqId::the_requested);
}

TEST(Capi537Witness, GapHeartbeat_OtherTestReqId_StaysEstablished) {
    gap_heartbeat_cell(Number::above_expected, TestReqId::another);
}

// The same answers in a Heartbeat that carries the expected number.
TEST(Capi537Witness, Control_GapHeartbeatInSequence_AnswersTheTestRequest) {
    gap_heartbeat_cell(Number::in_sequence, TestReqId::the_requested);
}

TEST(Capi537Witness, Control_GapHeartbeatInSequence_OtherTestReqId_StaysEstablished) {
    gap_heartbeat_cell(Number::in_sequence, TestReqId::another);
}

// ── Row: "A too-high Heartbeat that opens a gap answers fixpp's TestRequest" ──

// One session at a two-second interval whose peer goes silent after the Logon
// exchange. One interval later the liveness loop asks for a Heartbeat.
struct SilentPeerScene {
    Dictionary dict;
    PeerLine line{one_session()};
    CEngine engine{dict, {line.spec(kWindowHeartBtInt)}};
    time_point test_request_at;  // T: when the peer read the TestRequest
    std::string test_req_id;

    [[nodiscard]] CSession& session() { return engine.session(0); }

    // Starts the engine, answers the Logon and reads the TestRequest. Empty on
    // success, else the step that failed. The TestRequest is read no later than a
    // quarter interval after one interval from the establishment, so that offsets from
    // T hold for the session's clock to that margin.
    [[nodiscard]] std::string read_test_request() {
        if (!engine.start()) return "the engine did not start";
        auto const established = answer_logon(session(), line, kWindowHeartBtInt);
        if (!established) return "the session did not establish";
        auto const tr = line.read_until([](std::string const& f) { return is_type(f, "1"); },
                                        established->hi + kHb + (kHb / 4));
        if (!tr) return "no TestRequest was read one interval after the establishment";
        if (tr->at < established->lo + kHb) {
            return "the TestRequest came before one interval had passed";
        }
        test_request_at = tr->at;
        test_req_id = field(tr->frame, 112);
        return test_req_id.empty() ? "the TestRequest carries no TestReqID(112)" : "";
    }
};

// How far above the expected number the gap-opening Heartbeat is.
constexpr std::uint32_t kHeartbeatAbove = 3;

// The peer answers the TestRequest, read at T, with a Heartbeat. The Heartbeat's
// MsgSeqNum is above the expected number, so that it opens a gap, or is the expected
// number; its TestReqID(112) is the TestRequest's, or another.
//
// With the TestRequest's id (witness (1)), a Heartbeat that opens a gap draws a
// ResendRequest, which the peer reads; the peer fills the gap with a GapFill whose
// NewSeqNo(36) is the Heartbeat's number plus one, because the request runs to 0, and
// writes nothing more. The window is one interval wide: a session whose TestRequest
// went unanswered ends at its grace check, at T + HB, and one whose answer was taken
// ends at the grace check of the next TestRequest, near T + 2 HB.
// fixpp_session_is_established is sampled until T + 1.5 HB, and stays true.
//
// With another id (witness (2)), 109 (FR-011) supersedes the session's ending at that
// frame: a Heartbeat that opens a gap draws its ResendRequest, one in sequence draws
// none, and fixpp_session_is_established is still true when sampled at T + 0.5 HB, half
// an interval before the unanswered TestRequest's grace check.
void silent_peer_heartbeat_cell(Number number, TestReqId id) {
    SilentPeerScene scene;
    ASSERT_EQ(scene.read_test_request(), "") << "setup";
    PeerLine& line = scene.line;
    std::uint32_t const expected = line.next_seq;
    std::uint32_t const seq =
        number == Number::above_expected ? expected + kHeartbeatAbove : expected;
    std::string const answer_id =
        id == TestReqId::the_requested ? scene.test_req_id : scene.test_req_id + "-OTHER";
    ASSERT_TRUE(line.write(line.wire.heartbeat(seq, answer_id)))
        << "setup: the peer could not write its answer";

    EstablishedWatch watch{scene.session()};
    if (id == TestReqId::the_requested) {
        if (number == Number::above_expected) {
            // A quarter interval: the peer's own steps stay well inside the window,
            // which ends at T + 1.5 HB.
            auto const rr = line.read_until(
                [&](std::string const& f) {
                    return is_type(f, "2") && field(f, 7) == std::to_string(expected);
                },
                steady::now() + (kHb / 4));
            ASSERT_TRUE(rr.has_value())
                << "setup: the Heartbeat above the expected number drew no ResendRequest";
            ASSERT_TRUE(line.write(line.wire.gap_fill(expected, seq + 1U)))
                << "setup: the peer could not write the GapFill";
        }
        watch.watch_until(scene.test_request_at + kHb + (kHb / 2));
        EXPECT_FALSE(watch.first_false.has_value())
            << "fixpp_session_is_established is true one and a half intervals after the "
               "TestRequest, which the peer's Heartbeat answered"
            << observed(line, watch, scene.test_request_at, kSinceTestRequest);
    } else {
        auto const sample_at = scene.test_request_at + (kHb / 2);
        auto const rr =
            line.read_until([](std::string const& f) { return is_type(f, "2"); }, sample_at);
        std::this_thread::sleep_until(sample_at);
        watch.sample();
        EXPECT_EQ(rr.has_value(), number == Number::above_expected)
            << "the peer reads a ResendRequest exactly when the Heartbeat opened a gap"
            << observed(line, watch, scene.test_request_at, kSinceTestRequest);
        EXPECT_FALSE(watch.first_false.has_value())
            << "fixpp_session_is_established is true half an interval after the "
               "TestRequest, the peer's Heartbeat having carried another TestReqID(112)"
            << observed(line, watch, scene.test_request_at, kSinceTestRequest);
    }
}

TEST(Capi537Witness, GapOpeningHeartbeat_AnswersTheTestRequest) {
    silent_peer_heartbeat_cell(Number::above_expected, TestReqId::the_requested);
}

TEST(Capi537Witness, GapOpeningHeartbeat_OtherTestReqId_DrawsTheResendRequest) {
    silent_peer_heartbeat_cell(Number::above_expected, TestReqId::another);
}

// The same answers in a Heartbeat that carries the expected number and opens no gap.
TEST(Capi537Witness, Control_HeartbeatInSequence_AnswersTheTestRequest) {
    silent_peer_heartbeat_cell(Number::in_sequence, TestReqId::the_requested);
}

TEST(Capi537Witness, Control_HeartbeatInSequence_OtherTestReqId_StaysEstablished) {
    silent_peer_heartbeat_cell(Number::in_sequence, TestReqId::another);
}

// ── Row: "A ResendRequest that cannot be built ends the session" ─────────────

// The heartbeat interval of that row's cell. Its digits are in D-537-7's inequality:
// the ResendRequest outgrows the Logon only when BeginSeqNo(7) has more digits than
// the Logon's own fields leave room for, so the Logon is kept short by an interval of
// one digit. If the cell reports that every NewSeqNo drew a ResendRequest, this
// configuration leaves no boundary and the Logon must be made shorter still.
constexpr std::uint32_t kUnbuildableHeartBtInt = 9;

// How long that cell watches a session for its end. It is shorter than one interval
// of that cell, so the liveness loop has asked for nothing, and its dead-peer ending
// cannot be what ends the session inside the window.
constexpr std::chrono::milliseconds kUnbuildableWindow{kUnbuildableHeartBtInt * 500};

// What a session at the boundary did with the frame above a Reset-mode
// SequenceReset's NewSeqNo.
struct AfterReset {
    bool drove = false;  // the reset raised the expected number to its NewSeqNo
    std::optional<std::string> begin_seq_no;  // BeginSeqNo(7) of the ResendRequest, if one was read
    bool asked_after = false;     // the peer wrote a TestRequest in sequence after the frame above
    bool answered_after = false;  // and the session answered it
    Ending ending;                // watched only when no ResendRequest was read
    std::string seen;             // the frames the peer read after the Logon exchange
};

// How long the peer waits, after the frame above, before it writes anything more. Its
// length decides only which form of ending the peer of a session that ends at that
// frame sees, never the cell's verdict: see after_reset.
constexpr std::chrono::milliseconds kAloneAfterTheFrameAbove = kStepBudget / 10;

// D-537-7's recipe on a session whose SenderCompID has `sender_len` bytes: the peer
// writes a Reset-mode SequenceReset to `new_seq_no`, and a TestRequest with that
// number, whose answer shows the expected number is now `new_seq_no`. It then writes a
// frame above the expected number, alone.
//   - A ResendRequest read after it: the request was built.
//   - The connection over after it: the session ended at that frame. The peer had
//     written nothing more, so nothing was unread at the close, and it reads
//     end-of-stream.
//   - Neither: the peer writes a TestRequest in sequence. Its answer shows the frame
//     above has been processed and drew nothing. A session that ends only now can
//     close with that TestRequest unread, and the peer's connection is then reset.
AfterReset after_reset(Dictionary const& dict, std::size_t sender_len, std::uint32_t new_seq_no) {
    AfterReset out;
    PeerLine line{wire_with_sender_of(sender_len)};
    CEngine engine{dict, {line.spec(kUnbuildableHeartBtInt)}};
    if (!engine.start()) return out;
    CSession& s = engine.session(0);
    if (!answer_logon(s, line, kUnbuildableHeartBtInt)) return out;
    auto const origin = steady::now();
    auto answer_to = [](std::string_view id) {
        return [id](std::string const& f) { return is_type(f, "0") && field(f, 112) == id; };
    };

    if (!line.write(line.wire.sequence_reset(line.next_seq, new_seq_no)) ||
        !line.write(line.wire.test_request(new_seq_no, "RAISED")) ||
        !line.read_until(answer_to("RAISED"), steady::now() + kStepBudget)) {
        out.seen = summaries(line.seen, origin);
        return out;
    }

    constexpr std::uint32_t kAbove = 5;
    if (!line.write(line.wire.order(new_seq_no + kAbove, "ABOVE"))) return out;
    out.drove = true;
    auto const alone_until = steady::now() + kAloneAfterTheFrameAbove;
    while (!out.begin_seq_no && !line.ended()) {
        auto const f = line.read_next(alone_until);
        if (!f) break;
        if (is_type(f->frame, "2")) out.begin_seq_no = field(f->frame, 7);
    }
    if (!out.begin_seq_no && !line.ended()) {
        out.asked_after = line.write(line.wire.test_request(new_seq_no + 1U, "AFTER"));
        auto const until = steady::now() + kStepBudget;
        while (auto f = line.read_next(until)) {
            if (is_type(f->frame, "2")) out.begin_seq_no = field(f->frame, 7);
            if (answer_to("AFTER")(f->frame)) {
                out.answered_after = true;
                break;
            }
        }
    }
    if (!out.begin_seq_no) out.ending = watch_ending(s, line, kUnbuildableWindow);
    out.seen = summaries(line.seen, origin);
    return out;
}

// One NewSeqNo(36) per digit count a sequence number can have, from two digits up,
// smallest first.
std::vector<std::uint32_t> new_seq_nos_by_digit_count() {
    std::vector<std::uint32_t> out;
    std::uint32_t v = 1;
    for (int digits = 2; digits <= std::numeric_limits<std::uint32_t>::digits10 + 1; ++digits) {
        v *= 10;
        out.push_back(v);
    }
    return out;
}

// A session of its own, whose SenderCompID is the longest at which the peer still
// reads the session's Logon, found on this cell's configuration. The NewSeqNo is found
// by building too: the smallest digit count at which the frame above draws no
// ResendRequest. A shorter NewSeqNo at the same CompIDs draws one whose BeginSeqNo(7)
// is the expected number, so the missing request comes from the frame's size and the
// search can report both outcomes.
//
// For the session that drew no ResendRequest: fixpp_session_is_established turns false
// and fixpp closes the connection. Either form of a close by the far side counts, and
// the failure message names the one that was seen (after_reset says which trace gives
// which).
TEST(Capi537Witness, UnbuildableResendRequest_EndsTheSession) {
    Dictionary dict;
    auto const boundary = longest_sender_comp_id_with_logon(dict, kUnbuildableHeartBtInt);
    ASSERT_TRUE(boundary.has_value())
        << "setup: no SenderCompID length was found at which the peer reads the session's "
           "Logon and at one byte more it does not";

    std::optional<AfterReset> unbuilt;
    bool built_at_some_digit_count = false;
    for (auto const new_seq_no : new_seq_nos_by_digit_count()) {
        auto const r = after_reset(dict, *boundary, new_seq_no);
        ASSERT_TRUE(r.drove) << "setup: the Reset-mode SequenceReset to " << new_seq_no
                             << " did not raise the expected number on a session at the "
                                "boundary; the peer read:"
                             << r.seen;
        if (r.begin_seq_no) {
            built_at_some_digit_count = true;
            ASSERT_EQ(*r.begin_seq_no, std::to_string(new_seq_no + 1U))
                << "setup: the ResendRequest does not start at the expected number";
            continue;
        }
        unbuilt = r;
        break;
    }
    ASSERT_TRUE(built_at_some_digit_count)
        << "setup: no NewSeqNo drew a ResendRequest at the boundary, so a missing one would "
           "not show that the frame could not be built";
    ASSERT_TRUE(unbuilt.has_value())
        << "setup: at the longest SenderCompID at which the peer reads the Logon, every "
           "NewSeqNo drew a ResendRequest: this configuration has no boundary at which the "
           "ResendRequest cannot be built";

    // The peer read no ResendRequest: that is how the session was selected.
    EXPECT_TRUE(unbuilt->ending.not_established)
        << "fixpp_session_is_established turns false when the ResendRequest cannot be built"
        << "\n  a TestRequest in sequence after the frame above was "
        << (!unbuilt->asked_after     ? "not written"
            : unbuilt->answered_after ? "answered"
                                      : "not answered")
        << "\n  frames the peer read, by time in ms after the Logon exchange:" << unbuilt->seen;
    auto const connection = unbuilt->ending.connection;
    EXPECT_TRUE(connection == ConnectionEnd::end_of_stream || connection == ConnectionEnd::reset)
        << "fixpp closes the connection; the peer's connection is " << name_of(connection);
}

// The same observers on a session that ends in the same way for another reason. The
// peer raises the expected number to the largest sequence number with a Reset-mode
// SequenceReset and then writes a Heartbeat with that number, in sequence. No next
// number exists, so SeqnumManager::check_inbound refuses the frame;
// Session::on_inbound_active_out_of_sequence_ records Disconnected and returns the
// error for a frame the read pump delivered, and run_read_pump then closes the session
// and its transport. An unbuildable ResendRequest is designed to end that way
// (D-537-7): its leaf records Disconnected and returns an error to the same pump.
// The peer writes nothing after the Heartbeat, so nothing is unread at the close.
TEST(Capi537Witness, Control_SequenceNumberOverflow_EndsTheSessionAndClosesTheConnection) {
    Dictionary dict;
    PeerLine line{one_session()};
    CEngine engine{dict, {line.spec(kUnbuildableHeartBtInt)}};
    ASSERT_TRUE(engine.start()) << "setup: the engine did not start";
    CSession& s = engine.session(0);
    ASSERT_TRUE(answer_logon(s, line, kUnbuildableHeartBtInt).has_value())
        << "setup: the session did not establish";

    constexpr std::uint32_t kLargest = std::numeric_limits<std::uint32_t>::max();
    ASSERT_TRUE(line.write(line.wire.sequence_reset(line.next_seq, kLargest)))
        << "setup: the peer could not write the SequenceReset";
    ASSERT_TRUE(line.write(line.wire.heartbeat(kLargest)))
        << "setup: the peer could not write the Heartbeat";

    auto const ending = watch_ending(s, line, kUnbuildableWindow);
    EXPECT_TRUE(ending.not_established) << "fixpp_session_is_established turns false";
    EXPECT_TRUE(ending.connection == ConnectionEnd::end_of_stream ||
                ending.connection == ConnectionEnd::reset)
        << "fixpp closes the connection; the peer's connection is " << name_of(ending.connection);
}

// ── fixpp#536: two sessions on one engine ───────────────────────────────────

// How often a peer whose session must stay up writes its keepalive Heartbeat: twice
// per interval, so the session's liveness loop asks for none.
constexpr std::chrono::milliseconds kKeepalive = kHb / 2;

// Two C sessions, A and B, on one engine and so on one clock, each facing a raw peer
// of its own. The member order is the teardown order in reverse: a blocked close is
// joined before the engine is destroyed, and the engine before the peers go.
struct TwoSessions {
    Dictionary dict;
    PeerLine a{Wire{"INI-A", "ACC-A"}};
    PeerLine b{Wire{"INI-B", "ACC-B"}};
    CEngine engine;
    BlockedClose close;

    explicit TwoSessions(std::uint32_t heartbeat_s)
        : engine{dict, {a.spec(heartbeat_s), b.spec(heartbeat_s)}}, heartbeat_s_{heartbeat_s} {}

    [[nodiscard]] CSession& sa() { return engine.session(0); }
    [[nodiscard]] CSession& sb() { return engine.session(1); }

    [[nodiscard]] bool establish() {
        return engine.start() && answer_logon(sa(), a, heartbeat_s_).has_value() &&
               answer_logon(sb(), b, heartbeat_s_).has_value();
    }

    // Both peers write keepalive Heartbeats from now on.
    void keep_both_alive() {
        a.keepalive_due = steady::now() + kKeepalive;
        b.keepalive_due = a.keepalive_due;
    }

private:
    std::uint32_t heartbeat_s_;
};

// The Heartbeats `line`'s peer read from its session's liveness loop, by time after
// `origin`, for a failure message.
std::string loop_heartbeats(PeerLine const& line, time_point origin) {
    std::string out;
    for (auto const& s : line.seen) {
        if (is_loop_heartbeat(s.frame)) {
            out += " " + std::to_string(ms_between(origin, s.at).count());
        }
    }
    return out.empty() ? " (none)" : out + " (ms)";
}

// How one of the two sessions is closed while the other's Heartbeats are counted. The
// letters are those of §6.2's rows.
enum class OtherClose {
    none,            // no session is closed; B's Heartbeats are counted
    by_application,  // fixpp_session_close(A), whose Logout A's peer does not answer
    answered,        // fixpp_session_close(A), whose Logout A's peer answers
    by_engine,       // B's peer drops its connection, and the engine closes B
};

// Two sessions whose peers write keepalive Heartbeats. Once the peer of the session
// that survives has read a Heartbeat from that session's liveness loop, the other
// session is closed in the way `how` names. The survivor's peer, still serviced with
// keepalives, then reads a Heartbeat from the survivor's liveness loop more than one
// interval after the close ended.
//
// One loop sends both frame types (run_liveness_loop), so a Heartbeat read shows the
// loop is alive, and a loop that is alive sends one every interval: one falls in the
// interval that starts one interval after the close, and the bound allows half an
// interval more. A Heartbeat read that late was sent after the close: one sent before
// it is read as soon as the peer is serviced.
void other_sessions_close_cell(OtherClose how) {
    TwoSessions t{kWindowHeartBtInt};
    ASSERT_TRUE(t.establish()) << "setup: the two sessions did not establish";
    bool const b_closes = how == OtherClose::by_engine;
    PeerLine& closing = b_closes ? t.b : t.a;
    PeerLine& surviving = b_closes ? t.a : t.b;
    CSession& closing_session = b_closes ? t.sb() : t.sa();
    CSession& survivor = b_closes ? t.sa() : t.sb();
    t.keep_both_alive();
    // The first Heartbeat of a liveness loop is due one interval after the session's
    // last outbound frame; the bound allows half an interval more.
    auto const from = steady::now();
    ASSERT_TRUE(service({&t.a, &t.b}, kKeepalive, from + kHb + (kHb / 2),
                        [&] { return first_loop_heartbeat_after(surviving, from).has_value(); }))
        << "setup: the survivor's peer read no Heartbeat from its liveness loop before the "
           "other session's close";

    // When the close ended, as the test thread can bound it from above.
    time_point closed = steady::now();
    if (how == OtherClose::by_application || how == OtherClose::answered) {
        closing.keepalive_due.reset();
        t.close.start(closing_session);
        if (how == OtherClose::answered) {
            ASSERT_TRUE(service({&t.a, &t.b}, kKeepalive,
                                t.close.started_at() + (kLogoutTimeout / 4),
                                [&] { return read_any(closing, "5"); }))
                << "setup: A's peer did not read A's Logout";
            ASSERT_TRUE(closing.write(closing.wire.logout(closing.next_seq++)))
                << "setup: A's peer could not write its answer";
        }
        // The close is bounded by the session's logout timeout.
        ASSERT_TRUE(service({&t.a, &t.b}, kKeepalive,
                            t.close.started_at() + kLogoutTimeout + kStepBudget,
                            [&] { return t.close.done(); }))
            << "setup: fixpp_session_close(A) did not return";
        ASSERT_EQ(t.close.rc(), FIXPP_ERR_OK) << "setup: fixpp_session_close(A)";
        auto const took = ms_between(t.close.started_at(), t.close.returned_at());
        if (how == OtherClose::answered) {
            ASSERT_LT(took.count(), (kLogoutTimeout / 2).count())
                << "setup: fixpp_session_close(A) did not end on the peer's answer: it ran "
                   "towards its logout timeout";
        } else {
            ASSERT_GE(took.count(), (kLogoutTimeout / 2).count())
                << "setup: fixpp_session_close(A) did not wait for the answer its peer "
                   "withheld";
        }
        closed = t.close.returned_at();
    } else if (how == OtherClose::by_engine) {
        // fixpp_session_is_established(B) reading false is when the engine's close of B
        // began.
        closing.sock.disconnect();
        auto const dropped = steady::now();
        EstablishedWatch closing_watch{closing_session};
        ASSERT_TRUE(service({&surviving}, kKeepalive, dropped + kStepBudget, [&] {
            closing_watch.sample();
            return closing_watch.first_false.has_value();
        })) << "setup: the engine did not close B after its peer dropped the connection";
        closed = *closing_watch.first_false;
    }

    auto const later = closed + kHb;
    (void)service({&surviving}, kKeepalive, later + kHb + (kHb / 2),
                  [&] { return first_loop_heartbeat_after(surviving, later).has_value(); });
    ASSERT_TRUE(survivor.established())
        << "setup: the surviving session is no longer established, so its missing "
           "Heartbeats would not show that its liveness loop was stopped";
    EXPECT_TRUE(first_loop_heartbeat_after(surviving, later).has_value())
        << "the surviving session's peer reads a Heartbeat from that session's liveness loop "
           "more than one interval after the other session's close ended"
        << "\n  Heartbeats it read from the liveness loop, by time after that close ended:"
        << loop_heartbeats(surviving, closed);
}

// ── Row: "A session's close, whether the application called it or the engine ran it" ──

// Witness (1), the application's close: A is closed, and B's Heartbeats are counted.
TEST(Capi536Witness, ApplicationClose_OtherSessionKeepsItsHeartbeats) {
    other_sessions_close_cell(OtherClose::by_application);
}

// Witness (2), the engine's close: B is closed, and A's Heartbeats are counted.
TEST(Capi536Witness, EngineClose_OtherSessionKeepsItsHeartbeats) {
    other_sessions_close_cell(OtherClose::by_engine);
}

// ── Row: "The peer's answer to a close's Logout on one session" ──────────────

TEST(Capi536Witness, AnsweredLogout_OtherSessionKeepsItsHeartbeats) {
    other_sessions_close_cell(OtherClose::answered);
}

// The same count with no close.
TEST(Capi536Witness, Control_NoClose_OtherSessionKeepsItsHeartbeats) {
    other_sessions_close_cell(OtherClose::none);
}

// ── Row: "Another session's close no longer ends this session's logout wait early" ──

// How much earlier than the logout timeout fixpp_session_close may return. The wait is
// armed after the call starts and the time is counted from before the call, so the
// margin covers only the granularity of the two clocks.
constexpr std::chrono::milliseconds kLogoutMargin{100};

// A's peer does not answer A's Logout. With `b_drops`, half the logout timeout into
// the blocked fixpp_session_close(A), B's peer drops its connection, and the engine
// closes B. fixpp_session_close(A) returns, and A's peer reads end-of-stream, no
// earlier than the logout timeout less kLogoutMargin after the call started.
void logout_wait_cell(bool b_drops) {
    TwoSessions t{kQuietHeartBtInt};
    ASSERT_TRUE(t.establish()) << "setup: the two sessions did not establish";

    t.close.start(t.sa());
    auto const started = t.close.started_at();
    ASSERT_TRUE(service({&t.a}, 0ms, started + (kLogoutTimeout / 4), [&] {
        return read_any(t.a, "5");
    })) << "setup: A's peer did not read A's Logout";
    (void)service({&t.a}, 0ms, started + (kLogoutTimeout / 2), [] { return false; });
    ASSERT_FALSE(t.close.done())
        << "setup: fixpp_session_close(A) had returned half its logout timeout in";
    ASSERT_FALSE(t.a.ended()) << "setup: A's connection had ended half its logout timeout in";

    std::string after_the_drop;
    if (b_drops) {
        t.b.sock.disconnect();
        auto const dropped = steady::now();
        EstablishedWatch b_watch{t.sb()};
        ASSERT_TRUE(service({&t.a}, 0ms, dropped + (kLogoutTimeout / 4), [&] {
            b_watch.sample();
            return b_watch.first_false.has_value();
        })) << "setup: the engine did not close B while A's logout wait was still running";
        after_the_drop = "; B's peer dropped its connection " +
                         std::to_string(ms_between(started, dropped).count()) +
                         " ms after the call started";
    }

    // The close is bounded by the session's logout timeout.
    (void)service({&t.a}, 0ms, started + kLogoutTimeout + kStepBudget,
                  [&] { return t.close.done() && t.a.sock.ended_at().has_value(); });
    ASSERT_TRUE(t.close.done()) << "setup: fixpp_session_close(A) did not return";
    EXPECT_EQ(t.close.rc(), FIXPP_ERR_OK) << "fixpp_session_close(A)";
    EXPECT_GE(ms_between(started, t.close.returned_at()).count(),
              (kLogoutTimeout - kLogoutMargin).count())
        << "fixpp_session_close(A) returns no earlier than its logout timeout after the call "
           "started (times in ms)"
        << after_the_drop;
    // The engine's close shows to the peer as end-of-stream or as a reset, as the
    // Capi537Witness cells accept; the property read here is when the connection ended.
    auto const ended = t.a.sock.ended_at();
    std::error_code const end_code = t.a.sock.end_code();
    std::string const route =
        !ended ? std::string{"open"}
        : end_code == asio::error::eof
            ? std::string{"end-of-stream"}
            : "a read error (" + end_code.message() + ", " + std::to_string(end_code.value()) + ")";
    ::testing::Test::RecordProperty("a_connection_end", route);
    ASSERT_TRUE(ended.has_value())
        << "A's connection ends (end-of-stream or a read error); A's peer read: " << route;
    EXPECT_GE(ms_between(started, *ended).count(), (kLogoutTimeout - kLogoutMargin).count())
        << "A's connection ends (" << route
        << ") no earlier than the logout timeout after the call started (times in ms)"
        << after_the_drop;
}

TEST(Capi536Witness, OtherSessionsClose_DoesNotEndTheLogoutWait) { logout_wait_cell(true); }

// The same wait while session B stays up.
TEST(Capi536Witness, Control_NoOtherClose_LogoutWaitRunsToItsTimeout) { logout_wait_cell(false); }

// ── Row: "After a 141=Y exchange that leaves the first outbound number at 2" ──

// A C initiator; with `reset_exchange`, it sets ResetSeqNumFlag on its Logon and the
// peer acknowledges with 141=Y. One fixpp_session_send: the peer reads the message
// under MsgSeqNum 2, the first outbound number after the Logon. The peer then asks for
// that number again and reads the message with PossDupFlag(43)=Y, not a GapFill.
void resend_after_logon_cell(bool reset_exchange) {
    Dictionary dict;
    PeerLine line{one_session()};
    CEngine engine{dict, {line.spec(kQuietHeartBtInt, reset_exchange)}};
    ASSERT_TRUE(engine.start()) << "setup: the engine did not start";
    CSession& s = engine.session(0);
    ASSERT_TRUE(answer_logon(s, line, kQuietHeartBtInt, reset_exchange).has_value())
        << "setup: the session did not establish";

    ASSERT_EQ(s.send_order("SENT"), FIXPP_ERR_OK) << "setup: fixpp_session_send";
    auto const sent = line.read_until([](std::string const& f) { return is_type(f, "D"); },
                                      steady::now() + kStepBudget);
    ASSERT_TRUE(sent.has_value()) << "setup: the peer did not read the message";
    ASSERT_EQ(field(sent->frame, 34), "2")
        << "setup: the Logon exchange did not leave the first outbound number at 2";
    ASSERT_EQ(field(sent->frame, 11), "SENT");
    ASSERT_EQ(field(sent->frame, 43), "") << "setup: the original carries no PossDupFlag(43)";

    ASSERT_TRUE(line.write(line.wire.resend_request(line.next_seq++, 2)))
        << "setup: the peer could not write its ResendRequest";
    auto const answer = line.read_next(steady::now() + kStepBudget);
    ASSERT_TRUE(answer.has_value()) << "setup: the session did not answer the ResendRequest";

    bool const replayed = is_type(answer->frame, "D") && field(answer->frame, 34) == "2" &&
                          field(answer->frame, 43) == "Y" && field(answer->frame, 11) == "SENT";
    EXPECT_TRUE(replayed)
        << "the peer reads the message again, under its own MsgSeqNum, with PossDupFlag(43)=Y; "
           "it read: "
        << printable(answer->frame);
    EXPECT_FALSE(is_type(answer->frame, "4") && field(answer->frame, 123) == "Y")
        << "the answer to the ResendRequest is not a GapFill";
}

TEST(Capi538Witness, SentAfterResetLogon_IsReplayed) { resend_after_logon_cell(true); }

// The same exchange on a session that does not reset at its Logon.
TEST(Capi538Witness, Control_NoResetLogon_SentMessageIsReplayed) { resend_after_logon_cell(false); }

// ── 105-transport-liveness: the observers of contract C-9 during an R-2 wait ──

// The cells of this section read the five observers contract C-9 gives a 1.18 clause
// while an R-2 wait after Active runs (contract C-2). The route into the wait is the
// SendingTime Reject's Logout: the peer's numbers stay in sequence on it (contract C-2.2),
// so a frame the peer writes during the wait is at NextNumIn. The wait ends at the peer's
// Logout (W-1) or at its bound, kLogoutTimeout after the Logout's write started, which is
// no later than the peer's read of it. "At once" below is a quarter of that bound: a call
// or an end that waited for the bound misses it by more than half the bound.
constexpr std::chrono::milliseconds kAtOnce = kLogoutTimeout / 4;

// A SendingTime(52) the session's SendingTime tolerance refuses on a real clock.
constexpr char const* kStaleSendingTime = "20230101-00:00:00.000";

std::string stale_heartbeat(Wire const& w, std::uint32_t seq) {
    return frame44("35=0\x01" + fix_fields({{34, std::to_string(seq)},
                                            {49, w.peer_comp_id},
                                            {52, kStaleSendingTime},
                                            {56, w.engine_comp_id}}));
}

std::size_t logouts_after(PeerLine const& line, time_point after) {
    return static_cast<std::size_t>(std::ranges::count_if(
        line.seen, [&](Seen const& s) { return s.at > after && is_type(s.frame, "5"); }));
}

// One session on a quiet interval, so that no liveness traffic runs during a cell. The
// engine is held in an optional so that a cell can destroy it inside the wait.
struct WaitScene {
    Dictionary dict;
    PeerLine line{one_session()};
    std::optional<CEngine> engine;
    std::optional<Seen> logout;  // the session's Logout, as the peer read it

    WaitScene() { engine.emplace(dict, std::vector<SessionSpec>{line.spec(kQuietHeartBtInt)}); }

    [[nodiscard]] CSession& session() { return engine->session(0); }

    // Starts the engine, answers the Logon, and shows both callbacks working before the
    // wait: the peer's order reaches the receive callback, and a send reaches the peer
    // and the send callback. Empty on success, else the step that failed.
    [[nodiscard]] std::string open() {
        if (!engine->start()) return "the engine did not start";
        if (!answer_logon(session(), line, kQuietHeartBtInt)) {
            return "the session did not establish";
        }
        if (!line.write(line.wire.order(line.next_seq++, "BEFORE-WAIT"))) {
            return "the peer could not write its order";
        }
        auto const until = steady::now() + kStepBudget;
        while (!session().rec.received_id("BEFORE-WAIT")) {
            if (steady::now() >= until) return "the receive callback did not see the peer's order";
            std::this_thread::sleep_for(kSlice);
        }
        if (session().send_order("SENT-BEFORE-WAIT") != FIXPP_ERR_OK) {
            return "fixpp_session_send failed before the wait";
        }
        auto const sent = line.read_until(
            [](std::string const& f) {
                return is_type(f, "D") && field(f, 11) == "SENT-BEFORE-WAIT";
            },
            steady::now() + kStepBudget);
        if (!sent) return "the peer did not read the send before the wait";
        if (session().rec.to_app.load() != 1) return "the send callback did not see the send";
        return {};
    }

    // The peer writes a Heartbeat with a stale SendingTime(52) at NextNumIn, and reads the
    // Reject it draws, then the session's Logout. Empty on success, else the step that failed.
    [[nodiscard]] std::string enter_wait() {
        if (!line.write(stale_heartbeat(line.wire, line.next_seq++))) {
            return "the peer could not write the stale Heartbeat";
        }
        auto const until = steady::now() + kStepBudget;
        if (!line.read_until([](std::string const& f) { return is_type(f, "3"); }, until)) {
            return "the stale SendingTime drew no Reject";
        }
        logout = line.read_until([](std::string const& f) { return is_type(f, "5"); }, until);
        if (!logout) return "no Logout after the Reject";
        return {};
    }

    // The wait's bound, on the peer's side: no later than this.
    [[nodiscard]] time_point bound() const { return logout->at + kLogoutTimeout; }
};

// fixpp_session_is_established is true from the Logout's write to the wait's end, and turns
// false at the peer's Logout, before the bound (W-1, contract C-2.1).
TEST(Capi105Wait, IsEstablished_TrueDuringTheWait_FalseAtThePeersLogout) {
    WaitScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    ASSERT_EQ(scene.enter_wait(), "") << "setup";
    EstablishedWatch watch{scene.session()};
    auto const mid = scene.logout->at + (kLogoutTimeout / 2);
    while (steady::now() < mid && !scene.line.ended()) {
        watch.sample();
        (void)scene.line.read_next(std::min(mid, steady::now() + kSlice));
    }
    watch.sample();
    EXPECT_FALSE(watch.first_false.has_value())
        << "fixpp_session_is_established turned false inside the wait"
        << observed(scene.line, watch, scene.logout->at, "the peer read the session's Logout");

    ASSERT_TRUE(scene.line.write(scene.line.wire.logout(scene.line.next_seq++)))
        << "setup: the peer could not write its Logout";
    auto const answered = steady::now();
    watch.watch_until(answered + kStepBudget);
    ASSERT_TRUE(watch.first_false.has_value())
        << "fixpp_session_is_established did not turn false after the peer's Logout";
    EXPECT_LT(ms_between(answered, *watch.first_false).count(), kAtOnce.count())
        << "fixpp_session_is_established turned false later than at once after the peer's "
           "Logout (times in ms)";
}

// fixpp_session_send during the wait is refused with FIXPP_ERR_SESSION_INVALID_STATE and
// returns at once (W-10); the session stays established through the call, and the peer
// reads no message from it.
TEST(Capi105Wait, Send_RefusedDuringTheWait_ReturnsAtOnce) {
    WaitScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    ASSERT_EQ(scene.enter_wait(), "") << "setup";
    EXPECT_TRUE(scene.session().established())
        << "fixpp_session_is_established is false inside the wait, before the send";
    auto const called = steady::now();
    fixpp_error_t const rc = scene.session().send_order("SENT-IN-WAIT");
    auto const returned = steady::now();
    EXPECT_EQ(rc, FIXPP_ERR_SESSION_INVALID_STATE) << "fixpp_session_send during the wait";
    EXPECT_LT(ms_between(called, returned).count(), kAtOnce.count())
        << "fixpp_session_send did not return at once (times in ms)";
    EXPECT_TRUE(scene.session().established())
        << "fixpp_session_is_established is false inside the wait, after the send";
    (void)scene.line.open_through(scene.logout->at + (kLogoutTimeout / 2));
    EXPECT_FALSE(std::ranges::any_of(scene.line.seen, [](Seen const& s) {
        return is_type(s.frame, "D") && field(s.frame, 11) == "SENT-IN-WAIT";
    })) << "the peer read the message the refused send carried";
}

// The send callback is not invoked for a send fixpp_session_send refuses during the wait;
// it was invoked for the send before the wait (WaitScene::open).
TEST(Capi105Wait, SendCallback_NotInvokedForASendDuringTheWait) {
    WaitScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    ASSERT_EQ(scene.enter_wait(), "") << "setup";
    EXPECT_TRUE(scene.session().established())
        << "fixpp_session_is_established is false inside the wait, before the send";
    (void)scene.session().send_order("SENT-IN-WAIT");
    EXPECT_TRUE(scene.session().established())
        << "fixpp_session_is_established is false inside the wait, after the send";
    EXPECT_EQ(scene.session().rec.to_app.load(), 1)
        << "the send callback was invoked for the send during the wait";
}

// The receive callback is invoked for an application message at NextNumIn during the wait
// (W-2), and the session stays established.
TEST(Capi105Wait, ReceiveCallback_MessageAtNextNumIn_DeliveredDuringTheWait) {
    WaitScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    ASSERT_EQ(scene.enter_wait(), "") << "setup";
    ASSERT_TRUE(scene.line.write(scene.line.wire.order(scene.line.next_seq++, "IN-WAIT")))
        << "setup: the peer could not write its order";
    auto const until = scene.logout->at + (kLogoutTimeout / 2);
    while (!scene.session().rec.received_id("IN-WAIT") && steady::now() < until) {
        (void)scene.line.read_next(std::min(until, steady::now() + kSlice));
    }
    EXPECT_TRUE(scene.session().rec.received_id("IN-WAIT"))
        << "the receive callback was not invoked for the order at NextNumIn during the wait";
    EXPECT_TRUE(scene.session().established())
        << "fixpp_session_is_established is false inside the wait, after the order";
}

// fixpp_session_close (graceful) during the wait returns at the wait's end, the peer's
// Logout, and not before it (W-13); the session writes no second Logout, and the peer reads
// end-of-stream.
TEST(Capi105Wait, Close_DuringTheWait_ReturnsAtThePeersLogout_OneClose) {
    WaitScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    ASSERT_EQ(scene.enter_wait(), "") << "setup";
    EXPECT_TRUE(scene.session().established())
        << "fixpp_session_is_established is false inside the wait, before the close";
    BlockedClose close;
    close.start(scene.session());
    EXPECT_TRUE(scene.line.open_through(scene.logout->at + (kLogoutTimeout / 2)))
        << "the connection ended inside the wait, before the peer's Logout";
    EXPECT_FALSE(close.done()) << "fixpp_session_close returned inside the wait";
    ASSERT_TRUE(scene.line.write(scene.line.wire.logout(scene.line.next_seq++)))
        << "setup: the peer could not write its Logout";
    auto const answered = steady::now();
    auto const until = answered + kStepBudget;
    while (!(close.done() && scene.line.ended()) && steady::now() < until) {
        (void)scene.line.read_next(std::min(until, steady::now() + kSlice));
    }
    // How the loop ended, for the end-of-stream assertion's message.
    bool const budget_spent = steady::now() >= until;
    std::error_code const end = scene.line.sock.end_code();
    ASSERT_TRUE(close.done()) << "setup: fixpp_session_close did not return";
    EXPECT_EQ(close.rc(), FIXPP_ERR_OK) << "fixpp_session_close";
    EXPECT_LT(ms_between(answered, close.returned_at()).count(), kAtOnce.count())
        << "fixpp_session_close did not return at once after the peer's Logout (times in ms)";
    EXPECT_EQ(logouts_after(scene.line, scene.logout->at), 0U)
        << "the session wrote a second Logout";
    EXPECT_TRUE(scene.line.sock.eof())
        << "the peer did not read end-of-stream; at the loop's exit ended() " << scene.line.ended()
        << ", read_failed " << scene.line.read_failed << ", end_code " << end.value() << " ["
        << end.category().name() << "] " << end.message() << ", step budget "
        << (budget_spent ? "spent" : "not spent");
}

// fixpp_engine_destroy, the C ABI's terminal close (Engine::stop runs Session::close(terminal),
// contract C-9 "Lifetime at the C ABI"), during the wait ends it at once (W-14): the call
// returns and the peer reads the end of its connection well before the bound, with no second
// Logout.
TEST(Capi105Wait, EngineDestroy_DuringTheWait_EndsItAtOnce_OneClose) {
    WaitScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    ASSERT_EQ(scene.enter_wait(), "") << "setup";
    EXPECT_TRUE(scene.session().established())
        << "fixpp_session_is_established is false inside the wait, before the destroy";
    auto const called = steady::now();
    scene.engine.reset();
    auto const returned = steady::now();
    EXPECT_LT(ms_between(called, returned).count(), kAtOnce.count())
        << "fixpp_engine_destroy did not return at once (times in ms)";
    (void)scene.line.open_through(returned + kAtOnce);
    auto const ended = scene.line.sock.ended_at();
    ASSERT_TRUE(ended.has_value()) << "the peer's connection did not end after the destroy";
    EXPECT_LT(ms_between(called, *ended).count(), kAtOnce.count())
        << "the peer's connection did not end at once after the destroy (times in ms)";
    EXPECT_EQ(logouts_after(scene.line, scene.logout->at), 0U)
        << "the session wrote a second Logout";
}

// An ending reached through the C ABI closes the connection: after the peer's Logout ends the
// wait (W-1), the peer reads end-of-stream at once, and no frame of the session's before it.
TEST(Capi105Wait, PeersLogout_EndsTheWait_PeerReadsEofAtOnce) {
    WaitScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    ASSERT_EQ(scene.enter_wait(), "") << "setup";
    ASSERT_TRUE(scene.line.write(scene.line.wire.logout(scene.line.next_seq++)))
        << "setup: the peer could not write its Logout";
    auto const answered = steady::now();
    (void)scene.line.open_through(answered + kStepBudget);
    auto const ended = scene.line.sock.ended_at();
    ASSERT_TRUE(ended.has_value()) << "the peer's connection did not end after its Logout";
    EXPECT_TRUE(scene.line.sock.eof()) << "the connection ended otherwise than by end-of-stream";
    EXPECT_LT(ms_between(answered, *ended).count(), kAtOnce.count())
        << "the peer's connection did not end at once after its Logout (times in ms)";
    EXPECT_FALSE(std::ranges::any_of(scene.line.seen, [&](Seen const& s) {
        return s.at > answered;
    })) << "the session wrote a frame after the peer's Logout";
}

// T143b (contract C-2 "Which Logouts"; spec.md Clarifications, the Phase 9 implementation
// session): the peer's own Logout below NextNumIn draws the too-low Logout
// and arms no wait. The peer reads that Logout, with the too-low Text(58), then end-of-stream
// at once, where a wait would hold the connection open until its bound.
TEST(Capi105Wait, PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce) {
    WaitScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    ASSERT_EQ(scene.line.next_seq, 3U) << "setup: the Logon and the order are the peer's 1 and 2";
    ASSERT_TRUE(scene.line.write(scene.line.wire.logout(2)))
        << "setup: the peer could not write its Logout";
    auto const written = steady::now();
    (void)scene.line.open_through(written + kStepBudget);
    auto const ended = scene.line.sock.ended_at();
    std::vector<std::string> logouts;
    for (Seen const& s : scene.line.seen) {
        if (s.at > written && is_type(s.frame, "5")) logouts.push_back(s.frame);
    }
    EXPECT_EQ(logouts.size(), 1U) << "the too-low Logout was not read once";
    EXPECT_TRUE(!logouts.empty() &&
                field(logouts.front(), 58) == "MsgSeqNum too low, expecting 3 but received 2")
        << "the Logout's Text(58): " << (logouts.empty() ? std::string{} : logouts.front());
    ASSERT_TRUE(ended.has_value()) << "the peer's connection did not end after its Logout";
    EXPECT_TRUE(scene.line.sock.eof()) << "the connection ended otherwise than by end-of-stream";
    EXPECT_LT(ms_between(written, *ended).count(), kAtOnce.count())
        << "the peer's connection did not end at once after its Logout (times in ms)";
    EXPECT_FALSE(scene.session().established())
        << "fixpp_session_is_established is true after the too-low Logout";
}

// T143c (contract C-2 "Which Logouts"; spec.md Clarifications, the Phase 9 implementation
// session): the peer's own Logout as the frame that meets the gap's deadline draws the
// deadline's Logout and arms no wait. The peer writes Heartbeats into the gap until two
// intervals after it read the ResendRequest, then its Logout; it reads the deadline's Logout,
// with its Text(58), then end-of-stream at once, where a wait would hold the connection open
// until its bound.
TEST(Capi105Wait, PeersLogoutAtTheGapDeadline_DeadlineLogoutThenEofAtOnce) {
    GapScene scene;
    ASSERT_EQ(scene.open(), "") << "setup";
    EstablishedWatch watch{scene.session()};
    auto const due = scene.gap->at.hi + (2 * kHb);
    std::optional<time_point> logout_written;
    auto const run = run_gap_traffic(scene.line, watch, *scene.gap, [&](std::uint32_t seq) {
        if (steady::now() < due) return scene.line.wire.heartbeat(seq);
        if (!logout_written) logout_written = steady::now();
        return scene.line.wire.logout(seq);
    });
    ASSERT_TRUE(logout_written.has_value()) << "setup: the peer wrote no Logout at the deadline";
    ASSERT_TRUE(run.logout.has_value())
        << "the peer read no Logout" << observed(scene.line, watch, scene.gap->at.lo, kSinceGap);
    EXPECT_EQ(field(run.logout->frame, 58),
              "ResendRequest unanswered, expecting MsgSeqNum " + std::to_string(scene.gap->begin))
        << "the Logout's Text(58): " << summary(run.logout->frame);
    (void)scene.line.open_through(run.logout->at + kAtOnce);
    auto const ended = scene.line.sock.ended_at();
    ASSERT_TRUE(ended.has_value()) << "the peer's connection did not end after the Logout"
                                   << observed(scene.line, watch, scene.gap->at.lo, kSinceGap);
    EXPECT_TRUE(scene.line.sock.eof()) << "the connection ended otherwise than by end-of-stream";
    EXPECT_LT(ms_between(*logout_written, *ended).count(), kAtOnce.count())
        << "the peer's connection did not end at once after its Logout (times in ms)";
    EXPECT_FALSE(scene.session().established())
        << "fixpp_session_is_established is true after the deadline's Logout";
}

// ══════════════════════════════════════════════════════════════════════════════════════════
// 107-too-low-peer-logout (B126, fixpp#719), ruling R4 (claim-ok: a ruling id): the C-reachable
// edge of research decision D6 (tasks.md T029, the base half; T146 reads the same cells at the
// head; contract C-9.3, C-9.10, C-9.13; quickstart §1).
//
// A C session, inbound validation off (the C config's default), is fed a peer Logout that frames
// but fails its parse: more fields than the session's inbound entry cap, which the cell lowers to
// the offset table's default through session_test_access, as the late-site cells of
// unparseable_frame_disposition_test.cpp lower it (with the cap open() derives, N(L) = L / 3 + 1,
// no frame within L fails on its field count). The cell then reads, in this order,
// fixpp_session_garbled_frame_count (a control), fixpp_session_close, fixpp_session_send and
// fixpp_session_is_established, and pins the values the same scene returns on the base, where
// these routes parse no Logout. "Returns differently" at T146 is a different value of close,
// send or is_established. A twin of each scene, fed a parseable Logout, records the same
// returns; on the base it must read the same as the unparseable scene.
//
// The reach witness: the cell reads the C session's underlying Session through the engine's
// registry (capi_internal.hpp; lookup() as inbound_frame_dispositions_capi_test.cpp does), on
// the session's executor, once the peer's connection has ended (where the cell pins it closed,
// until it reads closed, within kEdgeClosedBound): whether the Session is still open (a
// late-parse close is a terminal close, which leaves it closed) and its state history.
// Its known positive is Capi107Edge.Witness_InSequenceUnparseableHeartbeat_LateParseCloses with
// its parseable twin: an in-sequence Heartbeat's fromAdmin parse runs on the base. On a Logout
// route the ending closes the Session whether or not the parse failed, so the witness shows the
// route reached (its state history) and not, by itself, the parse's failure there.
//
// ImmediateAck (row D9 with logout_disconnect_timeout_ms 0) has no cell: the C ABI has no setter
// for that timeout and an Engine requires a clock, so no C session reaches it.
// ══════════════════════════════════════════════════════════════════════════════════════════

// More fields than the offset table's default entry cap, with distinct user-defined tags, as
// the late-site cells' filler.
std::string edge_filler() {
    std::string out;
    for (std::size_t i = 0; i < fixpp::wire::default_max_offset_entries + 100; ++i) {
        out += std::to_string(5000 + i) + "=v\x01";
    }
    return out;
}

enum class EdgeFrame : std::uint8_t { unparseable, parseable };

// The peer's Heartbeat at seq, with the filler when unparseable: the witness's known positive.
std::string edge_heartbeat(Wire const& w, std::uint32_t seq, EdgeFrame kind) {
    return frame44("35=0" + w.header(seq) +
                   (kind == EdgeFrame::unparseable ? edge_filler() : std::string{}));
}

// The peer's Logout at seq, with the filler when unparseable.
std::string edge_logout(Wire const& w, std::uint32_t seq, EdgeFrame kind) {
    return frame44("35=5\x01" + w.header(seq) +
                   (kind == EdgeFrame::unparseable ? edge_filler() : std::string{}));
}

// The Session behind a C handle, or null before its connection has built it. The returned
// pointer holds an Engine::lookup lease; drop it before the engine is destroyed.
std::shared_ptr<fixpp::session::Session> edge_session_of(CSession& s) {
    auto* h = reinterpret_cast<fixpp_session*>(s.handle);
    auto* e = h->engine;
    if (e == nullptr || e->state_ == nullptr || !e->state_->engine_.has_value()) return nullptr;
    return e->state_->engine_->lookup(h->id);
}

// Runs fn on the session's executor and waits for it; false when there is no Session, or the
// call did not return within kStepBudget. The lease is dropped on return.
template <class Fn>
bool edge_on_strand(CSession& s, Fn fn) {
    // The lease is held until the call has returned: the weak pointer below shares its control
    // block, so it expires with the lease.
    auto const p = edge_session_of(s);
    if (!p) return false;
    std::weak_ptr<fixpp::session::Session> const weak = p;
    auto fut = asio::co_spawn(
        p->executor().underlying(),
        [weak, fn]() -> asio::awaitable<bool> {
            if (auto q = weak.lock()) {
                fn(*q);
                co_return true;
            }
            co_return false;
        },
        asio::use_future);
    if (fut.wait_for(kStepBudget) != std::future_status::ready) return false;
    return fut.get();
}

bool edge_lower_cap(CSession& s) {
    // An initiator's Session is published to lookup() after its open() has written the Logon, so
    // a peer that has read the Logon can look before the publish; wait for it within kStepBudget.
    auto const until = steady::now() + kStepBudget;
    while (!edge_session_of(s)) {
        if (steady::now() >= until) return false;
        std::this_thread::sleep_for(kSlice);
    }
    return edge_on_strand(s, [](fixpp::session::Session& q) {
        fixpp::session::session_test_access::lower_inbound_entry_cap(
            q, fixpp::wire::default_max_offset_entries);
    });
}

// The reach witness, read after the peer's connection ended.
struct EdgeReach {
    bool read = false;             // the Session was found and the read returned
    bool open = false;             // Session::is_open()
    std::size_t disconnected = 0;  // Disconnected entries in the state history
    std::size_t logout_sent = 0;   // LogoutSent entries
};

// The reading is shared with the spawned read, so a read that outlives kStepBudget writes into
// storage the caller no longer reads, and the caller copies it only once the read has returned.
EdgeReach edge_read_once(CSession& s) {
    auto const st = std::make_shared<EdgeReach>();
    auto const history_count = [](fixpp::session::Session const& q, fixpp::session::fsm_state f) {
        auto const h = q.fsm_visit_history();
        return static_cast<std::size_t>(std::count(h.begin(), h.end(), f));
    };
    bool const read = edge_on_strand(s, [st, history_count](fixpp::session::Session& q) {
        st->open = q.is_open();
        st->disconnected = history_count(q, fixpp::session::fsm_state::Disconnected);
        st->logout_sent = history_count(q, fixpp::session::fsm_state::LogoutSent);
    });
    if (!read) return EdgeReach{};
    EdgeReach r = *st;
    r.read = true;
    return r;
}

// 107, ruling R47 (2) (claim-ok: a ruling id). A route can close the connection before the
// Session's close() runs (Session::spawn_connection_close_), and the read pump's close follows
// the end of stream, so one read at the end of stream can find the Session still open. The
// competing timer is the session's logout timeout, the longest timer a route here runs before
// its close (kEdgeReadBound's derivation); a step is the margin.
constexpr std::chrono::milliseconds kEdgeClosedBound = kLogoutTimeout + kStepBudget;

// What the cell's base pins for Session::is_open().
enum class EdgePin : std::uint8_t { closed, open };

// The reach witness. For a closed pin it reads until the Session reads closed or kEdgeClosedBound
// has passed, and returns the reading that ended the wait, so a Session still open at the bound
// reads open and its pin fails; a read that did not return counts as no reading. For an open pin
// it reads once.
EdgeReach edge_reach(CSession& s, EdgePin pin) {
    auto const until = steady::now() + kEdgeClosedBound;
    for (;;) {
        EdgeReach const r = edge_read_once(s);
        if (pin == EdgePin::open || (r.read && !r.open) || steady::now() >= until) return r;
        std::this_thread::sleep_for(kSlice);
    }
}

// What a C caller reads after the ending, in the order the cell makes the calls: first
// fixpp_session_is_established and fixpp_session_send while the handle is still valid, then the
// garbled-frame count, fixpp_session_close, and send and is_established again. Once the close has
// returned the handle is invalid, so the last two return FIXPP_ERR_INVALID_HANDLE on every route
// by construction; the readings before the close are the ones a route's ending can move.
struct EdgeReturns {
    fixpp_error_t established_before_rc = -1;
    bool established_before = false;
    fixpp_error_t send_before_rc = -1;
    fixpp_error_t garbled_rc = -1;
    std::uint64_t garbled = 0;
    fixpp_error_t close_rc = -1;
    fixpp_error_t send_rc = -1;
    fixpp_error_t established_rc = -1;
    bool established = false;
};

// close_rc: a close the scene already made (LogoutSent's), else the close made here. With a close
// already made, the readings before the close are not taken.
EdgeReturns edge_returns(CSession& s, std::optional<fixpp_error_t> close_rc = std::nullopt) {
    EdgeReturns r;
    if (!close_rc) {
        r.established_before_rc = fixpp_session_is_established(s.handle, &r.established_before);
        r.send_before_rc = s.send_order("BEFORE-CLOSE");
    }
    r.garbled_rc = fixpp_session_garbled_frame_count(s.handle, &r.garbled);
    r.close_rc = close_rc ? *close_rc : fixpp_session_close(s.handle);
    r.send_rc = s.send_order("AFTER-EDGE");
    r.established_rc = fixpp_session_is_established(s.handle, &r.established);
    return r;
}

// One scene's readings.
// InFlight scenes only: what became of the flood's tracked call (the InFlight comment), read once
// the flood has ended. Every InFlight cell accepts read or failed (ruling R56 (1), claim-ok: a
// ruling id); unseen fails it.
//   failed: it was the flood's failing call, so it never completed; whether its bytes reached the
//     peer depends on the platform's send path, so the peer's reading of its frame is not part of
//     it;
//   read: it completed and the peer read its frame;
//   unseen: it completed and the peer did not read its frame (a write discarded by the close).
enum class EdgeHeld : std::uint8_t { not_applicable, read, failed, unseen };

std::string_view edge_held_name(EdgeHeld h) {
    switch (h) {
        case EdgeHeld::read:
            return "read";
        case EdgeHeld::failed:
            return "failed";
        case EdgeHeld::unseen:
            return "unseen";
        case EdgeHeld::not_applicable:
            break;
    }
    return "not_applicable";
}

struct EdgeRun {
    std::string setup;  // empty, or the setup step that failed
    std::size_t logouts_after = 0;
    std::size_t rejects_after = 0;
    std::size_t resend_requests_after = 0;
    bool eof = false;
    std::string first_logout_text;  // Text(58) of the first Logout the peer read after the mark
    EdgeReach reach;
    EdgeReturns returns;
    // InFlight scenes only: the flood's call in flight before the writer started; the call in
    // flight when the peer wrote its Logout, which the readings below follow (for close, the same
    // call, checked); and the call whose error ended the flood.
    std::optional<std::uint64_t> held_call;
    std::uint64_t tracked_call = 0;
    std::uint64_t last_call = 0;
    bool logouts_follow_parked = false;
    EdgeHeld held = EdgeHeld::not_applicable;
    // The session's next outbound number less one, less the highest MsgSeqNum the peer read: a
    // frame numbered and then lost to the close (a Logout written and discarded) leaves it above 0.
    std::int64_t numbered_unread = 0;
    // The flood's calls that returned OK (every call before last_call), how many of them have no
    // frame the peer read, and the first such call.
    std::uint64_t ok_calls = 0;
    std::uint64_t ok_unread = 0;
    std::optional<std::uint64_t> first_ok_unread;
};

std::string edge_describe(EdgeRun const& r) {
    return "logouts=" + std::to_string(r.logouts_after) + " text='" + r.first_logout_text + "'" +
           " rejects=" + std::to_string(r.rejects_after) +
           " resend_requests=" + std::to_string(r.resend_requests_after) +
           " eof=" + std::to_string(static_cast<int>(r.eof)) +
           " reach{read=" + std::to_string(static_cast<int>(r.reach.read)) +
           " open=" + std::to_string(static_cast<int>(r.reach.open)) +
           " disconnected=" + std::to_string(r.reach.disconnected) +
           " logout_sent=" + std::to_string(r.reach.logout_sent) +

           "} established_before_rc=" + std::to_string(r.returns.established_before_rc) +
           " established_before=" + std::to_string(static_cast<int>(r.returns.established_before)) +
           " send_before_rc=" + std::to_string(r.returns.send_before_rc) +
           " garbled_rc=" + std::to_string(r.returns.garbled_rc) +
           " garbled=" + std::to_string(r.returns.garbled) +
           " close_rc=" + std::to_string(r.returns.close_rc) +
           " send_rc=" + std::to_string(r.returns.send_rc) +
           " established_rc=" + std::to_string(r.returns.established_rc) +
           " established=" + std::to_string(static_cast<int>(r.returns.established)) +
           (r.held_call
                ? " held_call=" + std::to_string(*r.held_call) +
                      " tracked_call=" + std::to_string(r.tracked_call) +
                      " last_call=" + std::to_string(r.last_call) + " logouts_follow_parked=" +
                      std::to_string(static_cast<int>(r.logouts_follow_parked)) +
                      " held=" + std::string{edge_held_name(r.held)} +
                      " numbered_unread=" + std::to_string(r.numbered_unread) + " ok_calls=" +
                      std::to_string(r.ok_calls) + " ok_unread=" + std::to_string(r.ok_unread) +
                      (r.first_ok_unread ? " first_ok_unread=" + std::to_string(*r.first_ok_unread)
                                         : std::string{})
                : std::string{});
}

// Reads the peer's line until its connection ends or the deadline, then counts what the peer
// read from index mark of line.seen on.
void edge_read_to_end(PeerLine& line, time_point until, std::size_t mark, EdgeRun& out) {
    while (!line.ended() && steady::now() < until) {
        (void)line.read_next(std::min(until, steady::now() + kSlice));
    }
    out.eof = line.sock.eof();
    for (std::size_t i = mark; i < line.seen.size(); ++i) {
        auto const& f = line.seen[i].frame;
        if (is_type(f, "5") && out.logouts_after == 0) out.first_logout_text = field(f, 58);
        out.logouts_after += static_cast<std::size_t>(is_type(f, "5"));
        out.rejects_after += static_cast<std::size_t>(is_type(f, "3"));
        out.resend_requests_after += static_cast<std::size_t>(is_type(f, "2"));
    }
}

// How long a scene reads after its stimulus: the session's logout timeout (the longest timer a
// route here can run before the connection ends) plus a step.
constexpr std::chrono::milliseconds kEdgeReadBound = kLogoutTimeout + kStepBudget;

// One session on a quiet interval, established, with the peer's order at 2 delivered, so
// NextNumIn is 3, and the inbound entry cap lowered.
struct EdgeScene {
    Dictionary dict;
    PeerLine line{one_session()};
    CEngine engine;

    EdgeScene() : engine{dict, {line.spec(kQuietHeartBtInt)}} {}

    [[nodiscard]] CSession& session() { return engine.session(0); }

    [[nodiscard]] std::string open_active() {
        if (!engine.start()) return "the engine did not start";
        if (!answer_logon(session(), line, kQuietHeartBtInt))
            return "the session did not establish";
        if (!line.write(line.wire.order(line.next_seq++, "BEFORE-EDGE"))) {
            return "the peer could not write its order";
        }
        auto const until = steady::now() + kStepBudget;
        while (!session().rec.received_id("BEFORE-EDGE")) {
            if (steady::now() >= until) return "the receive callback did not see the peer's order";
            std::this_thread::sleep_for(kSlice);
        }
        if (!edge_lower_cap(session())) return "the inbound entry cap could not be lowered";
        return {};
    }
};

// Unarmed (row D5), and the witness's known positive (row D1, seq 0 meaning NextNumIn): the
// peer's Logout at seq, no ending wait armed.
EdgeRun edge_unarmed(EdgeFrame kind, std::uint32_t seq_or_zero_for_next) {
    EdgeScene scene;
    EdgeRun out;
    out.setup = scene.open_active();
    if (!out.setup.empty()) return out;
    std::uint32_t const seq =
        seq_or_zero_for_next == 0 ? scene.line.next_seq++ : seq_or_zero_for_next;
    auto const mark = scene.line.seen.size();
    if (!scene.line.write(edge_logout(scene.line.wire, seq, kind))) {
        out.setup = "the peer could not write its Logout";
        return out;
    }
    edge_read_to_end(scene.line, steady::now() + kEdgeReadBound, mark, out);
    out.reach = edge_reach(scene.session(), EdgePin::closed);
    out.returns = edge_returns(scene.session());
    return out;
}

// The mechanism's known positive: the peer's in-sequence Heartbeat, whose fromAdmin parse runs
// on the base. Unparseable, its late-parse close ends the connection; parseable, the session
// stays established. The cell reads until the connection ends or kStepBudget.
EdgeRun edge_heartbeat_witness(EdgeFrame kind) {
    EdgeScene scene;
    EdgeRun out;
    out.setup = scene.open_active();
    if (!out.setup.empty()) return out;
    auto const mark = scene.line.seen.size();
    if (!scene.line.write(edge_heartbeat(scene.line.wire, scene.line.next_seq++, kind))) {
        out.setup = "the peer could not write its Heartbeat";
        return out;
    }
    edge_read_to_end(scene.line, steady::now() + kStepBudget, mark, out);
    out.reach = edge_reach(scene.session(),
                           kind == EdgeFrame::unparseable ? EdgePin::closed : EdgePin::open);
    out.returns = edge_returns(scene.session());
    return out;
}

// Armed (rows C3, C4): the session's own ending wait armed by a stale-SendingTime Heartbeat's
// Reject and Logout, then the peer's Logout below or above NextNumIn.
enum class EdgeSide : std::uint8_t { below, above };

EdgeRun edge_armed(EdgeFrame kind, EdgeSide side) {
    EdgeScene scene;
    EdgeRun out;
    out.setup = scene.open_active();
    if (!out.setup.empty()) return out;
    if (!scene.line.write(stale_heartbeat(scene.line.wire, scene.line.next_seq++))) {
        out.setup = "the peer could not write the stale Heartbeat";
        return out;
    }
    auto const until = steady::now() + kStepBudget;
    if (!scene.line.read_until([](std::string const& f) { return is_type(f, "3"); }, until) ||
        !scene.line.read_until([](std::string const& f) { return is_type(f, "5"); }, until)) {
        out.setup = "the stale Heartbeat drew no Reject and Logout";
        return out;
    }
    // NextNumIn is the peer's next number now: the stale Heartbeat's number was consumed.
    std::uint32_t const seq = side == EdgeSide::below ? 2U : scene.line.next_seq + 3U;
    auto const mark = scene.line.seen.size();
    if (!scene.line.write(edge_logout(scene.line.wire, seq, kind))) {
        out.setup = "the peer could not write its Logout";
        return out;
    }
    edge_read_to_end(scene.line, steady::now() + kEdgeReadBound, mark, out);
    out.reach = edge_reach(scene.session(), EdgePin::closed);
    out.returns = edge_returns(scene.session());
    return out;
}

// LogoutSent (row A7): fixpp_session_close on a second thread; the peer reads the session's
// Logout and answers with its own.
EdgeRun edge_logout_sent(EdgeFrame kind) {
    EdgeScene scene;
    EdgeRun out;
    out.setup = scene.open_active();
    if (!out.setup.empty()) return out;
    BlockedClose close;
    close.start(scene.session());
    if (!scene.line.read_until([](std::string const& f) { return is_type(f, "5"); },
                               steady::now() + kStepBudget)) {
        out.setup = "the peer read no Logout after fixpp_session_close";
        return out;
    }
    auto const mark = scene.line.seen.size();
    if (!scene.line.write(edge_logout(scene.line.wire, scene.line.next_seq++, kind))) {
        out.setup = "the peer could not write its Logout";
        return out;
    }
    edge_read_to_end(scene.line, steady::now() + kEdgeReadBound, mark, out);
    out.reach = edge_reach(scene.session(), EdgePin::closed);
    auto const close_until = steady::now() + kEdgeReadBound;
    while (!close.done() && steady::now() < close_until) std::this_thread::sleep_for(kSlice);
    if (!close.done()) {
        out.setup = "fixpp_session_close did not return";
        return out;
    }
    out.returns = edge_returns(scene.session(), close.rc());
    return out;
}

// LogonSent (rows A2, A3): the peer accepts, reads the session's Logon and refuses it with its
// Logout (MsgSeqNum 1).
EdgeRun edge_logon_sent(EdgeFrame kind) {
    EdgeScene scene;
    EdgeRun out;
    if (!scene.engine.start()) {
        out.setup = "the engine did not start";
        return out;
    }
    if (!scene.line.sock.accept() || !scene.line.sock.read_logon()) {
        out.setup = "the peer read no Logon";
        return out;
    }
    if (!edge_lower_cap(scene.session())) {
        out.setup = "the inbound entry cap could not be lowered";
        return out;
    }
    auto const mark = scene.line.seen.size();
    if (!scene.line.write(edge_logout(scene.line.wire, 1, kind))) {
        out.setup = "the peer could not write its Logout";
        return out;
    }
    edge_read_to_end(scene.line, steady::now() + kEdgeReadBound, mark, out);
    out.reach = edge_reach(scene.session(), EdgePin::closed);
    out.returns = edge_returns(scene.session());
    return out;
}

// Mark (row D10): the peer's Logout above NextNumIn with no resend outstanding; the session's
// logout timeout (above 0) and its clock set the 103 mark at the receipt.
EdgeRun edge_mark(EdgeFrame kind) {
    EdgeScene scene;
    EdgeRun out;
    out.setup = scene.open_active();
    if (!out.setup.empty()) return out;
    auto const mark = scene.line.seen.size();
    if (!scene.line.write(edge_logout(scene.line.wire, scene.line.next_seq + 3U, kind))) {
        out.setup = "the peer could not write its Logout";
        return out;
    }
    edge_read_to_end(scene.line, steady::now() + kEdgeReadBound, mark, out);
    out.reach = edge_reach(scene.session(), EdgePin::closed);
    out.returns = edge_returns(scene.session());
    return out;
}

// Deadline (rows D8a, D8b): a resend outstanding past its deadline; the peer's Logout below
// NextNumIn or above it is the frame that meets the deadline.
EdgeRun edge_deadline(EdgeFrame kind, EdgeSide side) {
    GapScene scene;
    EdgeRun out;
    out.setup = scene.open();
    if (!out.setup.empty()) return out;
    if (!edge_lower_cap(scene.session())) {
        out.setup = "the inbound entry cap could not be lowered";
        return out;
    }
    EstablishedWatch watch{scene.session()};
    auto const due = scene.gap->at.hi + (2 * kHb);
    auto const mark = scene.line.seen.size();
    bool logout_written = false;
    (void)run_gap_traffic(scene.line, watch, *scene.gap, [&](std::uint32_t seq) {
        if (steady::now() < due) return scene.line.wire.heartbeat(seq);
        logout_written = true;
        return edge_logout(scene.line.wire, side == EdgeSide::below ? 1U : seq, kind);
    });
    if (!logout_written) {
        out.setup = "the peer wrote no Logout at the deadline";
        return out;
    }
    edge_read_to_end(scene.line, steady::now() + kEdgeReadBound, mark, out);
    out.reach = edge_reach(scene.session(), EdgePin::closed);
    out.returns = edge_returns(scene.session());
    return out;
}

// InFlight (rows D14 (ii), D15): a Logout of fixpp's in flight behind a write that the peer's full
// receive window parks, on 106's blocked-write rig (SendFlood): a C session at HeartBtInt 1 s whose
// peer answers the Logon with a small receive buffer and then never reads, while a second thread
// floods fixpp_session_send. Once one call has been in flight for kFloodParkedFor, the writer:
//   - give_up (row D14 (ii)): the peer writes nothing more, so the liveness loop gives up, and its
//     Logout waits behind the parked write; the peer's Logout is then above NextNumIn, which row
//     D14 (ii) routes to D9's immediate acknowledgement;
//   - close (row D15): fixpp_session_close on a third thread, whose phase-1 Logout waits the same
//     way; the peer's Logout is then below NextNumIn, D5's route with the leaf writing none (at
//     NextNumIn, D1's parse already runs on the base).
// The reach witness, on the Session's executor: before the peer's Logout, a Logout of fixpp's is in
// flight with the state still Active; after it, the session records Disconnected within
// kFloodEndedWithin, which is under the competing bound (kLogoutTimeout from the writer's start,
// the give-up's connection bound and close()'s grace alike), with a call of the flood in flight
// when the Logout was written. The peer then reads to the end of its connection.
//
// CONDITIONS this scene depends on, checked by reading (capi_106_give_up_test.cpp states the
// rig's): a write parks once the peer's window is full; the session reads inbound frames while a
// write is parked; kFloodParkedFor is under kFloodKeepalive, so the last keepalive is at most
// kFloodKeepalive old when the peer goes quiet.
//
// Who releases the flood's call. A send path may let it complete while the peer still does not
// read (a platform's send-buffer growth); what waits behind it then takes the write gate, and
// whether the peer reads that depends on whether the completion comes before the connection's
// close. So the cell releases it, for both writers. The call it follows is the flood's call in
// flight when the peer writes its Logout (the tracked call): for close it is the parked one
// (checked); for give_up it may be a later call, since the parked one may complete during the
// wait for the give-up (ruling R54 (1), claim-ok: a ruling id). Once the session has recorded
// Disconnected the tracked call has still not completed (checked); the peer then reads until that
// call is no longer in flight, before the competing timer's earliest expiry (checked). What the
// peer reads then (EdgeHeld, of the tracked call):
//   - A route whose ending closes the connection has failed the call first (failed): the peer
//     reads no Logout, and whether it reads the call's own frame depends on the platform's send
//     path.
//   - close, on a route that leaves the close to close(): the peer reads the tracked call's frame
//     (read) and then close's phase-1 Logout, written after the ending (run_logout_phase1's exit
//     for an ending recorded during its store call), with only Heartbeats between
//     (logouts_follow_parked); fixpp_session_close must return before its grace (checked).
//   - give_up, on a route that leaves the close to the give-up's ending write limit: the peer
//     reads the tracked call's frame (read), no Logout, and every number the session assigned
//     (numbered_unread). This holds while the give-up is decided
//     with the liveness loop's own emit parked behind the flood (run_connection_bound_'s give-up
//     row): the give-up's Logout is then written by the loop's write half once that emit returns,
//     after the ending, and inbound_logout_leaf_'s entry test (the give-up's kind tests the state
//     alone) writes none. A give-up Logout already waiting at the write gate would be written after
//     the release, and the peer would read it.
// Whether the tracked call completes (read) or fails at the close (failed) depends on the
// platform's send path, not on the route alone, so every InFlight cell accepts either
// (ruling R56, claim-ok: a ruling id). What each outcome pins:
//   - read: numbered_unread is 0, so a frame numbered and then lost to the close (a Logout written
//     and discarded) fails the cell.
//   - failed: what the writer queued behind the failed call is numbered and never sent, on the
//     base too, so numbered_unread is not pinned. The cell rests on the Logouts the peer read, the
//     C returns, and, under either outcome, the check that the peer read the frame of every flood
//     call that returned OK (ok_unread).
// The competing timer (close()'s grace; the give-up's ending write limit) runs kLogoutTimeout from
// its start. Its earliest expiry is taken kLogoutTimeout after an instant proven to precede that
// start: for close, BlockedClose::started_at(), since close() arms its grace before
// run_logout_phase1 takes the Logout owner, so a probe that read no Logout in flight may follow
// the arm; for give_up, the dispatch of the last probe that read no Logout in flight, since
// decide_give_up_ takes the owner and enters its ending write with no suspension between. Past
// that instant the timer may have closed the connection, so the rig reaching the release there is
// a setup failure, not a reading.
constexpr std::uint32_t kFloodHeartBtInt = 1;
constexpr std::chrono::milliseconds kFloodThreshold{1200};  // 1.2 x HeartBtInt (B-105-5)
constexpr int kFloodReceiveBuffer = 4096;
constexpr std::chrono::milliseconds kFloodKeepalive{400};
constexpr std::chrono::milliseconds kFloodParkedFor{300};
// How long the cell waits for a call of the flood to park; capi_106_give_up_test.cpp's kParkBudget.
constexpr std::chrono::milliseconds kFloodParkBudget{20000};
// The give-up comes at most 3T after the last keepalive.
constexpr std::chrono::milliseconds kFloodGiveUpBudget = 3 * kFloodThreshold + kStepBudget;
// Half the competing bound: an ending this soon after the peer's Logout is not the bound's.
constexpr std::chrono::milliseconds kFloodEndedWithin = kLogoutTimeout / 2;

enum class EdgeWriter : std::uint8_t { give_up, close };

// Writes the peer's keepalive Heartbeats until one call of the flood has been in flight for
// kFloodParkedFor; that call's index, or nullopt when the flood ends, a write fails or no call
// parks within kFloodParkBudget.
std::optional<std::uint64_t> edge_park(PeerLine& line, SendFlood const& flood) {
    auto const until = steady::now() + kFloodParkBudget;
    auto keepalive_at = steady::now() - kFloodKeepalive;
    for (;;) {
        auto const now = steady::now();
        if (flood.done() || now >= until) return std::nullopt;
        if (auto const call = flood.in_flight(); call && now - call->started >= kFloodParkedFor) {
            return call->call;
        }
        if (now - keepalive_at >= kFloodKeepalive) {
            if (!line.write(line.wire.heartbeat(line.next_seq++))) return std::nullopt;
            keepalive_at = now;
        }
        std::this_thread::sleep_for(kSlice);
    }
}

// One reading of the Session on its executor: a Logout of fixpp's in flight, the state, and the
// Disconnected entries of its history. The state is shared with the spawned read, so a read that
// outlives kStepBudget writes into storage the caller no longer reads, and the caller copies it
// only once the read has returned.
struct EdgeProbe {
    bool read = false;
    bool logout_in_flight = false;
    bool active = false;
    std::size_t disconnected = 0;
};

EdgeProbe edge_probe(CSession& s) {
    auto const st = std::make_shared<EdgeProbe>();
    bool const read = edge_on_strand(s, [st](fixpp::session::Session& q) {
        st->logout_in_flight = fixpp::session::session_test_access::logout_in_flight(q);
        st->active = q.state() == fixpp::session::fsm_state::Active;
        auto const h = q.fsm_visit_history();
        st->disconnected = static_cast<std::size_t>(
            std::count(h.begin(), h.end(), fixpp::session::fsm_state::Disconnected));
    });
    if (!read) return EdgeProbe{};
    EdgeProbe out = *st;
    out.read = true;
    return out;
}

// Probes until pred holds or until; the last probe, and whether pred held. unmet_at, when given,
// receives the instant just before the dispatch of the last probe that read the Session with pred
// not holding; it is left unset when no probe did.
template <class Pred>
std::pair<EdgeProbe, bool> edge_probe_until(CSession& s, time_point until, Pred pred,
                                            std::optional<time_point>* unmet_at = nullptr) {
    EdgeProbe p;
    while (steady::now() < until) {
        auto const dispatched_at = steady::now();
        p = edge_probe(s);
        if (p.read && pred(p)) return {p, true};
        if (p.read && unmet_at != nullptr) *unmet_at = dispatched_at;
        std::this_thread::sleep_for(kSlice);
    }
    return {p, false};
}

EdgeRun edge_in_flight(EdgeFrame kind, EdgeWriter writer) {
    Dictionary dict;
    PeerLine line{Wire{"INI-107", "ACC-107"}, kFloodReceiveBuffer};
    CEngine engine{dict, {line.spec(kFloodHeartBtInt)}};
    BlockedClose close;
    EdgeRun out;
    if (!engine.start()) {
        out.setup = "the engine did not start";
        return out;
    }
    CSession& s = engine.session(0);
    if (!answer_logon(s, line, kFloodHeartBtInt)) {
        out.setup = "the session did not establish";
        return out;
    }
    if (!edge_lower_cap(s)) {
        out.setup = "the inbound entry cap could not be lowered";
        return out;
    }
    {
        SendFlood flood{s, line};
        out.held_call = edge_park(line, flood);
        if (!out.held_call) {
            out.setup =
                "no call of the flood parked; calls returned " + std::to_string(flood.calls());
            return out;
        }
        if (writer == EdgeWriter::close) close.start(s);
        auto const budget = writer == EdgeWriter::give_up ? kFloodGiveUpBudget : kStepBudget;
        std::optional<time_point> undecided_at;
        auto const [before, in_flight] = edge_probe_until(
            s, steady::now() + budget,
            [](EdgeProbe const& p) {
                return p.logout_in_flight || !p.active || p.disconnected != 0;
            },
            &undecided_at);
        if (!in_flight || !before.logout_in_flight || !before.active || before.disconnected != 0) {
            out.setup = "no Logout of fixpp's was in flight in Active before the peer's Logout";
            return out;
        }
        // The competing timer's earliest expiry (the InFlight comment).
        if (writer == EdgeWriter::give_up && !undecided_at) {
            out.setup = "no probe read the Session before the give-up's decision";
            return out;
        }
        auto const timer_earliest =
            (writer == EdgeWriter::close ? close.started_at() : *undecided_at) + kLogoutTimeout;
        std::uint32_t const seq =
            writer == EdgeWriter::give_up ? line.next_seq + 3U : line.next_seq - 1U;
        auto const mark = line.seen.size();
        // Both read before the write: a route whose ending closes the connection can fail the
        // flood's call before the statement after the write runs.
        auto const parked = flood.in_flight();
        bool const flood_done = flood.done();
        auto const written_at = steady::now();
        if (!line.write(edge_logout(line.wire, seq, kind))) {
            out.setup = "the peer could not write its Logout";
            return out;
        }
        if (!parked || flood_done) {
            out.setup = "the flood's call was not in flight when the peer wrote its Logout";
            return out;
        }
        if (writer == EdgeWriter::close && parked->call != *out.held_call) {
            out.setup =
                "the flood's call in flight when the peer wrote its Logout was not the parked one";
            return out;
        }
        out.tracked_call = parked->call;
        std::uint64_t const tracked = out.tracked_call;
        auto const [after, ended] =
            edge_probe_until(s, written_at + kFloodEndedWithin,
                             [](EdgeProbe const& p) { return p.disconnected != 0; });
        if (!ended) {
            out.setup =
                "the session did not record Disconnected within kFloodEndedWithin of the "
                "peer's Logout";
            return out;
        }
        (void)after;
        // The premise at the ending: the tracked call has not completed, so what waits behind it
        // is still waiting. A later call in flight shows it completed before the ending.
        auto const tracked_not_completed = [&] {
            auto const until = std::min(steady::now() + kStepBudget, timer_earliest);
            for (;;) {
                if (auto const c = flood.in_flight()) return c->call == tracked;
                if (flood.done()) return flood.last_call() == tracked;
                if (steady::now() >= until) return false;
                std::this_thread::sleep_for(kSlice);
            }
        };
        if (!tracked_not_completed()) {
            out.setup = "the tracked call completed before the session recorded Disconnected";
            return out;
        }
        if (steady::now() >= timer_earliest) {
            out.setup = "the rig reached the release after the competing timer's earliest expiry";
            return out;
        }
        // The release: the peer reads until the tracked call is no longer in flight, before the
        // competing timer's earliest expiry, so the call completes and what waits behind it takes
        // the write gate before that timer's close. On a route whose ending closed the connection
        // the call has failed already, and the peer reads nothing here.
        auto held_in_flight = [&] {
            auto const c = flood.in_flight();
            return c && c->call == tracked;
        };
        while (held_in_flight() && steady::now() < timer_earliest) {
            (void)line.read_next(std::min(timer_earliest, steady::now() + kSlice));
        }
        if (held_in_flight()) {
            out.setup =
                "the tracked call was still in flight at the competing timer's earliest expiry";
            return out;
        }
        if (!flood.wait_done(steady::now() + kEdgeReadBound)) {
            out.setup = "the flood did not end after the session's ending";
            return out;
        }
        out.last_call = flood.last_call();
        edge_read_to_end(line, steady::now() + kEdgeReadBound, mark, out);
        // Each Logout the peer read follows the tracked call's frame, with only Heartbeats between.
        std::string const held_id = "F106-" + std::to_string(tracked);
        bool const held_read =
            std::any_of(line.seen.begin() + static_cast<std::ptrdiff_t>(mark), line.seen.end(),
                        [&](Seen const& f) { return field(f.frame, 11) == held_id; });
        if (out.last_call == tracked && flood.rc() != FIXPP_ERR_OK) {
            out.held = EdgeHeld::failed;
        } else if (held_read) {
            out.held = EdgeHeld::read;
        } else {
            out.held = EdgeHeld::unseen;
        }
        auto const next_outbound = std::make_shared<std::int64_t>(0);
        if (!edge_on_strand(s, [next_outbound](fixpp::session::Session& q) {
                *next_outbound = static_cast<std::int64_t>(
                    fixpp::session::session_test_access::seqnum_mgr(q).peek_outbound());
            })) {
            out.setup = "the session's next outbound number could not be read";
            return out;
        }
        std::int64_t highest_read = 0;
        for (auto const& f : line.seen) {
            std::string const v = field(f.frame, 34);
            std::int64_t n = 0;
            if (std::from_chars(v.data(), v.data() + v.size(), n).ec == std::errc{}) {
                highest_read = std::max(highest_read, n);
            }
        }
        out.numbered_unread = *next_outbound - 1 - highest_read;
        // The flood's calls before last_call returned OK; each one's frame the peer read, wherever
        // in line.seen. The failed call's own frame is not looked for (EdgeHeld's failed).
        std::set<std::string> read_ids;
        for (auto const& f : line.seen) read_ids.insert(field(f.frame, 11));
        out.ok_calls = out.last_call;
        for (std::uint64_t n = 0; n < out.last_call; ++n) {
            if (!read_ids.contains("F106-" + std::to_string(n))) {
                if (!out.first_ok_unread) out.first_ok_unread = n;
                ++out.ok_unread;
            }
        }
        out.logouts_follow_parked = true;
        for (std::size_t i = mark; i < line.seen.size(); ++i) {
            if (!is_type(line.seen[i].frame, "5")) continue;
            std::size_t j = i;
            while (j > 0 && is_type(line.seen[j - 1].frame, "0")) --j;
            if (j == 0 || field(line.seen[j - 1].frame, 11) != held_id) {
                out.logouts_follow_parked = false;
            }
        }
    }
    out.reach = edge_reach(s, EdgePin::closed);
    if (writer == EdgeWriter::close) {
        auto const close_until = steady::now() + kEdgeReadBound;
        while (!close.done() && steady::now() < close_until) std::this_thread::sleep_for(kSlice);
        if (!close.done()) {
            out.setup = "fixpp_session_close did not return";
            return out;
        }
        if (close.returned_at() - close.started_at() >= kLogoutTimeout) {
            out.setup = "fixpp_session_close returned at its grace, not at its Logout's end";
            return out;
        }
        out.returns = edge_returns(s, close.rc());
    } else {
        out.returns = edge_returns(s);
    }
    return out;
}

// Arm D (row D4; ruling R34 (6), claim-ok: a ruling id): the peer's Logout at NextNumIn with
// PossDupFlag(43)=Y and an OrigSendingTime(122) later than its SendingTime(52). Stage 1 refuses the
// frame before any parse of it, so its Reject (371=122, 373=10) and the session's Logout are
// written whichever filler the frame carries. The route's change is the sequence_numbers_reset
// event (and the reset under reset_on_logout, which no C setter reaches); the C ABI has no event
// surface, so a C caller can read only the returns below. first_reject is the first Reject the peer
// read after its Logout: the route's witness.
std::string edge_utc_sending_time_after(std::chrono::seconds ahead) {
    std::array<char, 32> buf{};
    auto r = fixpp::core::utc_time_to_fix_string(std::chrono::system_clock::now() + ahead,
                                                 fixpp::core::fix_time_precision::millis,
                                                 std::span<char>{buf});
    if (!r) {
        ADD_FAILURE() << "utc_time_to_fix_string failed";
        return {};
    }
    return std::string{r->data(), r->size()};
}

EdgeRun edge_arm_d(EdgeFrame kind, std::string& first_reject) {
    EdgeScene scene;
    EdgeRun out;
    out.setup = scene.open_active();
    if (!out.setup.empty()) return out;
    auto const mark = scene.line.seen.size();
    std::string const late = edge_utc_sending_time_after(std::chrono::hours{1});
    if (!scene.line.write(
            frame44("35=5\x01" + scene.line.wire.header(scene.line.next_seq++) +
                    fix_fields({{43, "Y"}, {122, late}}) +
                    (kind == EdgeFrame::unparseable ? edge_filler() : std::string{})))) {
        out.setup = "the peer could not write its Logout";
        return out;
    }
    edge_read_to_end(scene.line, steady::now() + kEdgeReadBound, mark, out);
    for (std::size_t i = mark; i < scene.line.seen.size(); ++i) {
        if (is_type(scene.line.seen[i].frame, "3")) {
            first_reject = scene.line.seen[i].frame;
            break;
        }
    }
    out.reach = edge_reach(scene.session(), EdgePin::closed);
    out.returns = edge_returns(scene.session());
    return out;
}

// The pinned base reading of one route: what a C caller and its peer read on the base.
struct EdgeBase {
    std::size_t logouts_after;
    std::string_view first_logout_text;
    std::size_t rejects_after;
    std::size_t resend_requests_after;
    bool eof;
    bool open;
    fixpp_error_t established_before_rc;
    bool established_before;
    fixpp_error_t send_before_rc;
    fixpp_error_t close_rc;
    fixpp_error_t send_rc;
    fixpp_error_t established_rc;
    bool established;
    fixpp_error_t garbled_rc;
    std::uint64_t garbled;
};

void edge_expect(EdgeRun const& r, EdgeBase const& base, std::string_view site) {
    std::cout << "[ EDGE107  ] " << site << ": " << edge_describe(r) << '\n';
    ASSERT_EQ(r.setup, "") << site << ": setup";
    EXPECT_TRUE(r.reach.read) << site << ": the reach witness could not read the Session";
    EXPECT_GE(r.reach.disconnected, 1U) << site << ": the route did not end the session";
    EXPECT_EQ(r.logouts_after, base.logouts_after) << site << ": Logouts the peer read";
    if (r.held_call) {
        // An InFlight scene: the ending was recorded while fixpp's Logout was in flight, and each
        // Logout the peer read is the one that was held behind the tracked call.
        EXPECT_EQ(r.reach.logout_sent, 0U) << site << ": LogoutSent entries";
        EXPECT_TRUE(r.logouts_follow_parked)
            << site << ": a Logout the peer read does not follow the tracked call's frame";
        EXPECT_TRUE(r.held == EdgeHeld::read || r.held == EdgeHeld::failed)
            << site << ": what became of the tracked call: " << edge_held_name(r.held);
        if (r.held == EdgeHeld::read) {
            EXPECT_EQ(r.numbered_unread, 0)
                << site << ": numbers the session assigned that the peer did not read";
        }
        EXPECT_EQ(r.ok_unread, 0U)
            << site << ": flood calls that returned OK whose frame the peer did not read";
    }
    EXPECT_EQ(r.first_logout_text, base.first_logout_text)
        << site << ": the first Logout's Text(58)";
    EXPECT_EQ(r.rejects_after, base.rejects_after) << site << ": Rejects the peer read";
    EXPECT_EQ(r.resend_requests_after, base.resend_requests_after)
        << site << ": ResendRequests the peer read";
    EXPECT_EQ(r.eof, base.eof) << site << ": the peer's connection ended by end-of-stream";
    EXPECT_EQ(r.reach.open, base.open) << site << ": the reach witness's Session::is_open()";
    EXPECT_EQ(r.returns.established_before_rc, base.established_before_rc)
        << site << ": fixpp_session_is_established's return before the close";
    EXPECT_EQ(r.returns.established_before, base.established_before)
        << site << ": fixpp_session_is_established before the close";
    EXPECT_EQ(r.returns.send_before_rc, base.send_before_rc)
        << site << ": fixpp_session_send before the close";
    EXPECT_EQ(r.returns.close_rc, base.close_rc) << site << ": fixpp_session_close";
    EXPECT_EQ(r.returns.send_rc, base.send_rc) << site << ": fixpp_session_send";
    EXPECT_EQ(r.returns.established_rc, base.established_rc)
        << site << ": fixpp_session_is_established's return";
    EXPECT_EQ(r.returns.established, base.established) << site << ": fixpp_session_is_established";
    EXPECT_EQ(r.returns.garbled_rc, base.garbled_rc)
        << site << ": fixpp_session_garbled_frame_count";
    EXPECT_EQ(r.returns.garbled, base.garbled) << site << ": the garbled-frame count (a control)";
}

// The values each scene reads on the base (tasks.md T029), pinned, so that a different value at
// the head (T146) fails its cell. A route's parseable twin pins the same values as the route.
constexpr EdgeBase kInSequenceBase{.logouts_after = 1,
                                   .first_logout_text = "",
                                   .rejects_after = 0,
                                   .resend_requests_after = 0,
                                   .eof = true,
                                   .open = false,
                                   .established_before_rc = FIXPP_ERR_OK,
                                   .established_before = false,
                                   .send_before_rc = FIXPP_ERR_SESSION_INVALID_STATE,
                                   .close_rc = FIXPP_ERR_OK,
                                   .send_rc = FIXPP_ERR_INVALID_HANDLE,
                                   .established_rc = FIXPP_ERR_INVALID_HANDLE,
                                   .established = false,
                                   .garbled_rc = FIXPP_ERR_OK,
                                   .garbled = 0};
constexpr EdgeBase kUnarmedBase{
    .logouts_after = 1,
    .first_logout_text = "MsgSeqNum too low, expecting 3 but received 2",
    .rejects_after = 0,
    .resend_requests_after = 0,
    .eof = true,
    .open = false,
    .established_before_rc = FIXPP_ERR_OK,
    .established_before = false,
    .send_before_rc = FIXPP_ERR_SESSION_INVALID_STATE,
    .close_rc = FIXPP_ERR_OK,
    .send_rc = FIXPP_ERR_INVALID_HANDLE,
    .established_rc = FIXPP_ERR_INVALID_HANDLE,
    .established = false,
    .garbled_rc = FIXPP_ERR_OK,
    .garbled = 0};
constexpr EdgeBase kArmedBase{.logouts_after = 0,
                              .first_logout_text = "",
                              .rejects_after = 0,
                              .resend_requests_after = 0,
                              .eof = true,
                              .open = false,
                              .established_before_rc = FIXPP_ERR_OK,
                              .established_before = false,
                              .send_before_rc = FIXPP_ERR_SESSION_INVALID_STATE,
                              .close_rc = FIXPP_ERR_OK,
                              .send_rc = FIXPP_ERR_INVALID_HANDLE,
                              .established_rc = FIXPP_ERR_INVALID_HANDLE,
                              .established = false,
                              .garbled_rc = FIXPP_ERR_OK,
                              .garbled = 0};
// fixpp_session_close returned before the reads, so the handle is already invalid for them, and
// the readings before the close are not taken (-1).
constexpr EdgeBase kLogoutSentBase{.logouts_after = 0,
                                   .first_logout_text = "",
                                   .rejects_after = 0,
                                   .resend_requests_after = 0,
                                   .eof = true,
                                   .open = false,
                                   .established_before_rc = -1,
                                   .established_before = false,
                                   .send_before_rc = -1,
                                   .close_rc = FIXPP_ERR_OK,
                                   .send_rc = FIXPP_ERR_INVALID_HANDLE,
                                   .established_rc = FIXPP_ERR_INVALID_HANDLE,
                                   .established = false,
                                   .garbled_rc = FIXPP_ERR_INVALID_HANDLE,
                                   .garbled = 0};
constexpr EdgeBase kLogonSentBase{.logouts_after = 0,
                                  .first_logout_text = "",
                                  .rejects_after = 0,
                                  .resend_requests_after = 0,
                                  .eof = true,
                                  .open = false,
                                  .established_before_rc = FIXPP_ERR_OK,
                                  .established_before = false,
                                  .send_before_rc = FIXPP_ERR_SESSION_INVALID_STATE,
                                  .close_rc = FIXPP_ERR_THREAD_SESSION_LIFECYCLE,
                                  .send_rc = FIXPP_ERR_INVALID_HANDLE,
                                  .established_rc = FIXPP_ERR_INVALID_HANDLE,
                                  .established = false,
                                  .garbled_rc = FIXPP_ERR_OK,
                                  .garbled = 0};
constexpr EdgeBase kMarkBase{.logouts_after = 1,
                             .first_logout_text = "",
                             .rejects_after = 0,
                             .resend_requests_after = 1,
                             .eof = true,
                             .open = false,
                             .established_before_rc = FIXPP_ERR_OK,
                             .established_before = false,
                             .send_before_rc = FIXPP_ERR_SESSION_INVALID_STATE,
                             .close_rc = FIXPP_ERR_OK,
                             .send_rc = FIXPP_ERR_INVALID_HANDLE,
                             .established_rc = FIXPP_ERR_INVALID_HANDLE,
                             .established = false,
                             .garbled_rc = FIXPP_ERR_OK,
                             .garbled = 0};
// 107 (B126, fixpp#719), ruling R35 (1) (claim-ok: a ruling id; tasks T111): on the mark route a
// too-high Logout whose fromAdmin parse fails clears the mark and closes the session at its
// receipt, so the peer reads neither fixpp's ResendRequest nor a Logout. The C returns are
// kMarkBase's (the comparison of ruling R4, claim-ok: a ruling id).
constexpr EdgeBase kMarkUnparseableBase{.logouts_after = 0,
                                        .first_logout_text = "",
                                        .rejects_after = 0,
                                        .resend_requests_after = 0,
                                        .eof = true,
                                        .open = false,
                                        .established_before_rc = FIXPP_ERR_OK,
                                        .established_before = false,
                                        .send_before_rc = FIXPP_ERR_SESSION_INVALID_STATE,
                                        .close_rc = FIXPP_ERR_OK,
                                        .send_rc = FIXPP_ERR_INVALID_HANDLE,
                                        .established_rc = FIXPP_ERR_INVALID_HANDLE,
                                        .established = false,
                                        .garbled_rc = FIXPP_ERR_OK,
                                        .garbled = 0};
constexpr EdgeBase kDeadlineBase{
    .logouts_after = 1,
    .first_logout_text = "ResendRequest unanswered, expecting MsgSeqNum 2",
    .rejects_after = 0,
    .resend_requests_after = 0,
    .eof = true,
    .open = false,
    .established_before_rc = FIXPP_ERR_OK,
    .established_before = false,
    .send_before_rc = FIXPP_ERR_SESSION_INVALID_STATE,
    .close_rc = FIXPP_ERR_OK,
    .send_rc = FIXPP_ERR_INVALID_HANDLE,
    .established_rc = FIXPP_ERR_INVALID_HANDLE,
    .established = false,
    .garbled_rc = FIXPP_ERR_OK,
    .garbled = 0};

// Row D14 (ii), the give-up's Logout in flight: the C caller's reads are made after the ending.
constexpr EdgeBase kInFlightGiveUpBase{.logouts_after = 0,
                                       .first_logout_text = "",
                                       .rejects_after = 0,
                                       .resend_requests_after = 0,
                                       .eof = true,
                                       .open = false,
                                       .established_before_rc = FIXPP_ERR_OK,
                                       .established_before = false,
                                       .send_before_rc = FIXPP_ERR_SESSION_INVALID_STATE,
                                       .close_rc = FIXPP_ERR_OK,
                                       .send_rc = FIXPP_ERR_INVALID_HANDLE,
                                       .established_rc = FIXPP_ERR_INVALID_HANDLE,
                                       .established = false,
                                       .garbled_rc = FIXPP_ERR_OK,
                                       .garbled = 0};
// Row D15, fixpp_session_close's Logout in flight: the scene's close returned before the reads, as
// on LogoutSent's route, so the readings before the close are not taken (-1).
constexpr EdgeBase kInFlightCloseBase{.logouts_after = 0,
                                      .first_logout_text = "",
                                      .rejects_after = 0,
                                      .resend_requests_after = 0,
                                      .eof = true,
                                      .open = false,
                                      .established_before_rc = -1,
                                      .established_before = false,
                                      .send_before_rc = -1,
                                      .close_rc = FIXPP_ERR_OK,
                                      .send_rc = FIXPP_ERR_INVALID_HANDLE,
                                      .established_rc = FIXPP_ERR_INVALID_HANDLE,
                                      .established = false,
                                      .garbled_rc = FIXPP_ERR_INVALID_HANDLE,
                                      .garbled = 0};
// Row D15's parseable control: D5's route leaves the connection's close to close(), so once the
// cell has released the parked call (the InFlight comment), close's phase-1 Logout is written after
// the ending and the peer reads it, with no Text(58). The C returns are the unparseable twin's.
constexpr EdgeBase kInFlightCloseParseableBase{.logouts_after = 1,
                                               .first_logout_text = "",
                                               .rejects_after = 0,
                                               .resend_requests_after = 0,
                                               .eof = true,
                                               .open = false,
                                               .established_before_rc = -1,
                                               .established_before = false,
                                               .send_before_rc = -1,
                                               .close_rc = FIXPP_ERR_OK,
                                               .send_rc = FIXPP_ERR_INVALID_HANDLE,
                                               .established_rc = FIXPP_ERR_INVALID_HANDLE,
                                               .established = false,
                                               .garbled_rc = FIXPP_ERR_INVALID_HANDLE,
                                               .garbled = 0};
// Row D4, Arm D: stage 1's Reject, then the session's Logout with no Text(58).
constexpr EdgeBase kArmDBase{.logouts_after = 1,
                             .first_logout_text = "",
                             .rejects_after = 1,
                             .resend_requests_after = 0,
                             .eof = true,
                             .open = false,
                             .established_before_rc = FIXPP_ERR_OK,
                             .established_before = false,
                             .send_before_rc = FIXPP_ERR_SESSION_INVALID_STATE,
                             .close_rc = FIXPP_ERR_OK,
                             .send_rc = FIXPP_ERR_INVALID_HANDLE,
                             .established_rc = FIXPP_ERR_INVALID_HANDLE,
                             .established = false,
                             .garbled_rc = FIXPP_ERR_OK,
                             .garbled = 0};

void edge_expect_arm_d_reject(std::string const& first_reject, std::string_view site) {
    EXPECT_TRUE(first_reject.find("\x01"
                                  "371=122\x01") != std::string::npos &&
                first_reject.find("\x01"
                                  "373=10\x01") != std::string::npos)
        << site << ": the first Reject is not stage 1's (371=122, 373=10): " << first_reject;
}

// The reach witness's known positive: the same cap and filler on an in-sequence Heartbeat, whose
// fromAdmin parse runs on the base, end the session by the late-parse close; the parseable twin
// stays established. It shows the instrument (cap, filler, witness) reports a parse failure.
TEST(Capi107Edge, Witness_InSequenceUnparseableHeartbeat_LateParseCloses) {
    auto const r = edge_heartbeat_witness(EdgeFrame::unparseable);
    std::cout << "[ EDGE107  ] WitnessHeartbeat/unparseable: " << edge_describe(r) << '\n';
    ASSERT_EQ(r.setup, "") << "setup";
    EXPECT_TRUE(r.eof) << "the late-parse close did not end the peer's connection";
    EXPECT_TRUE(r.reach.read) << "the reach witness could not read the Session";
    EXPECT_FALSE(r.reach.open) << "the Session is open after the Heartbeat that fails its parse";
    EXPECT_EQ(r.reach.disconnected, 1U) << "Disconnected entries";
    EXPECT_FALSE(r.returns.established_before) << "fixpp_session_is_established before the close";
}
TEST(Capi107Edge, Witness_InSequenceParseableHeartbeat_StaysEstablished) {
    auto const r = edge_heartbeat_witness(EdgeFrame::parseable);
    std::cout << "[ EDGE107  ] WitnessHeartbeat/parseable: " << edge_describe(r) << '\n';
    ASSERT_EQ(r.setup, "") << "setup";
    EXPECT_FALSE(r.eof) << "the parseable Heartbeat ended the peer's connection";
    EXPECT_TRUE(r.reach.read) << "the reach witness could not read the Session";
    EXPECT_TRUE(r.reach.open) << "the Session is not open after a parseable Heartbeat";
    EXPECT_EQ(r.reach.disconnected, 0U) << "Disconnected entries";
    EXPECT_EQ(r.returns.established_before_rc, FIXPP_ERR_OK)
        << "fixpp_session_is_established's return before the close";
    EXPECT_TRUE(r.returns.established_before) << "fixpp_session_is_established before the close";
    EXPECT_EQ(r.returns.send_before_rc, FIXPP_ERR_OK) << "fixpp_session_send before the close";
}

// Row D1, which parses its Logout on the base: the unparseable Logout's late-parse close and the
// parseable Logout's ending read the same through the C ABI.
TEST(Capi107Edge, InSequence_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_unarmed(EdgeFrame::unparseable, 0), kInSequenceBase, "InSequence/unparseable");
}
TEST(Capi107Edge, InSequence_ParseableLogout_Control) {
    edge_expect(edge_unarmed(EdgeFrame::parseable, 0), kInSequenceBase, "InSequence/parseable");
}
TEST(Capi107Edge, Unarmed_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_unarmed(EdgeFrame::unparseable, 2), kUnarmedBase, "Unarmed/unparseable");
}
TEST(Capi107Edge, Unarmed_ParseableLogout_Control) {
    edge_expect(edge_unarmed(EdgeFrame::parseable, 2), kUnarmedBase, "Unarmed/parseable");
}
TEST(Capi107Edge, ArmedBelow_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_armed(EdgeFrame::unparseable, EdgeSide::below), kArmedBase,
                "ArmedBelow/unparseable");
}
TEST(Capi107Edge, ArmedBelow_ParseableLogout_Control) {
    edge_expect(edge_armed(EdgeFrame::parseable, EdgeSide::below), kArmedBase,
                "ArmedBelow/parseable");
}
TEST(Capi107Edge, ArmedAbove_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_armed(EdgeFrame::unparseable, EdgeSide::above), kArmedBase,
                "ArmedAbove/unparseable");
}
TEST(Capi107Edge, ArmedAbove_ParseableLogout_Control) {
    edge_expect(edge_armed(EdgeFrame::parseable, EdgeSide::above), kArmedBase,
                "ArmedAbove/parseable");
}
TEST(Capi107Edge, LogoutSent_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_logout_sent(EdgeFrame::unparseable), kLogoutSentBase,
                "LogoutSent/unparseable");
}
TEST(Capi107Edge, LogoutSent_ParseableLogout_Control) {
    edge_expect(edge_logout_sent(EdgeFrame::parseable), kLogoutSentBase, "LogoutSent/parseable");
}
TEST(Capi107Edge, LogonSent_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_logon_sent(EdgeFrame::unparseable), kLogonSentBase, "LogonSent/unparseable");
}
TEST(Capi107Edge, LogonSent_ParseableLogout_Control) {
    edge_expect(edge_logon_sent(EdgeFrame::parseable), kLogonSentBase, "LogonSent/parseable");
}
TEST(Capi107Edge, Mark_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_mark(EdgeFrame::unparseable), kMarkUnparseableBase, "Mark/unparseable");
}
TEST(Capi107Edge, Mark_ParseableLogout_Control) {
    edge_expect(edge_mark(EdgeFrame::parseable), kMarkBase, "Mark/parseable");
}
TEST(Capi107Edge, DeadlineBelow_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_deadline(EdgeFrame::unparseable, EdgeSide::below), kDeadlineBase,
                "DeadlineBelow/unparseable");
}
TEST(Capi107Edge, DeadlineBelow_ParseableLogout_Control) {
    edge_expect(edge_deadline(EdgeFrame::parseable, EdgeSide::below), kDeadlineBase,
                "DeadlineBelow/parseable");
}
TEST(Capi107Edge, DeadlineAbove_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_deadline(EdgeFrame::unparseable, EdgeSide::above), kDeadlineBase,
                "DeadlineAbove/unparseable");
}
TEST(Capi107Edge, DeadlineAbove_ParseableLogout_Control) {
    edge_expect(edge_deadline(EdgeFrame::parseable, EdgeSide::above), kDeadlineBase,
                "DeadlineAbove/parseable");
}

TEST(Capi107Edge, InFlightGiveUp_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_in_flight(EdgeFrame::unparseable, EdgeWriter::give_up), kInFlightGiveUpBase,
                "InFlightGiveUp/unparseable");
}
TEST(Capi107Edge, InFlightGiveUp_ParseableLogout_Control) {
    edge_expect(edge_in_flight(EdgeFrame::parseable, EdgeWriter::give_up), kInFlightGiveUpBase,
                "InFlightGiveUp/parseable");
}
TEST(Capi107Edge, InFlightClose_UnparseableLogout_LaterCallsAsBase) {
    edge_expect(edge_in_flight(EdgeFrame::unparseable, EdgeWriter::close), kInFlightCloseBase,
                "InFlightClose/unparseable");
}
TEST(Capi107Edge, InFlightClose_ParseableLogout_Control) {
    edge_expect(edge_in_flight(EdgeFrame::parseable, EdgeWriter::close),
                kInFlightCloseParseableBase, "InFlightClose/parseable");
}

TEST(Capi107Edge, ArmD_UnparseableLogout_LaterCallsAsBase) {
    std::string first_reject;
    edge_expect(edge_arm_d(EdgeFrame::unparseable, first_reject), kArmDBase, "ArmD/unparseable");
    edge_expect_arm_d_reject(first_reject, "ArmD/unparseable");
}
TEST(Capi107Edge, ArmD_ParseableLogout_Control) {
    std::string first_reject;
    edge_expect(edge_arm_d(EdgeFrame::parseable, first_reject), kArmDBase, "ArmD/parseable");
    edge_expect_arm_d_reject(first_reject, "ArmD/parseable");
}

}  // namespace
