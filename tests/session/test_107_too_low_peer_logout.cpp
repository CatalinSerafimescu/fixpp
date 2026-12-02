// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_107_too_low_peer_logout.cpp — 107-too-low-peer-logout's Session cells
// (ctest session_107_tests, labels session;107). Registered by tasks.md T008 as a compiling stub;
// each cell task appends its cells here.
//
// CONDITION this file keeps, checked by reading: it names no production symbol 107 adds outside a
// cell whose task says so, so the file compiles on the base for its RED readings.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <asio/co_spawn.hpp>
#include <asio/detached.hpp>
#include <asio/redirect_error.hpp>
#include <asio/steady_timer.hpp>
#include <asio/use_awaitable.hpp>
#include <asio/use_future.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fixpp/config/toml_config_loader.hpp>
#include <fixpp/core/error.hpp>
#include <fixpp/log/format_registry.hpp>
#include <fixpp/log/logger.hpp>
#include <fixpp/session/admin_messages.hpp>
#include <fixpp/session/direction.hpp>
#include <fixpp/session/memory_store.hpp>
#include <fixpp/session/seqnum.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/wire/offset_table.hpp>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// session/plain_engine_rig.hpp first: test_104_rigs.hpp reads the macro it defines.
#include "session/plain_engine_rig.hpp"
#include "session/resend_gap_scene.hpp"
#include "session/test_103_reconnect_rig.hpp"
#include "session/test_104_rigs.hpp"
#include "session/test_104_support.hpp"
#include "session/test_105_direct_rig.hpp"
#include "session/test_105_support.hpp"
#include "session/test_105_wait_rig.hpp"
#include "session/test_106_support.hpp"
#include "session/test_107_support.hpp"
#include "support/hooked_store.hpp"
#include "support/log_capture.hpp"
#include "support/memory_store_test_access.hpp"
#include "support/seqnum_manager_test_access.hpp"
#include "support/session_executor_of.hpp"
#include "support/session_test_access.hpp"

namespace {

using namespace std::chrono_literals;
using fixpp::session::fsm_state;
using fixpp::session::seqnum_t;
using fixpp::session::session_test_access;
namespace rgs = fixpp::test_support::resend_gap;
namespace t107 = fixpp::test_support::t107;

// ── Row B2a (ruling R30 (5), claim-ok: a ruling id): a validate-refused Logout at the deadline
//
// [control] Outside the class: the session is ended by the gap deadline, not by the received
// Logout. On a validating session with a resend outstanding, the peer's Logout carries two
// MsgTypes, the first 35=5, so refuse_active_frame_ refuses it (the validator exempts MsgType 5,
// that refusal does not). Before the gap's deadline the frame draws the gate's Reject naming
// RefTagID(371) = 35, and the session stays Active: the route witness, the same frame shape the
// deadline then meets. At the deadline, on_inbound_active_validate_failed_ calls the deadline
// first, which ends the session through send_ending_logout_ with the frame's MsgType 5, so the
// ending is a reply's: the deadline's Logout with its Text(58), no wait, no Reject. With
// reset_on_logout set the cell pins what the deadline's ending does not do: no fromAdmin, no
// sequence_numbers_reset event, and the numbers kept.
//
// The deadline is the resend_gap Scene's (twice HeartBtInt from the ResendRequest, on the mock
// clock); the peer's frames before it come inside every HeartBtInt, so the liveness loop writes
// nothing.

// A Logout at seq whose header carries a second MsgType(35).
[[nodiscard]] std::vector<std::byte> two_msg_type_logout(rgs::Scene const& s, std::uint32_t seq) {
    return s.frame("5", seq, "35=0\x01");
}

TEST(Outside107, B2a_ValidateRefusedLogoutAtTheGapDeadline_DeadlineEndingNoFromAdminNoReset) {
    auto app = std::make_shared<t107::App107>();
    rgs::Scene s{rgs::Options{.validate = true, .app = app}};
    s.cfg.reset_on_logout = true;
    s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    rgs::Gap const g = rgs::open_gap(s);
    ASSERT_NE(g.n, 0U) << "setup: no gap";

    // Before the deadline: E + 15 s, 30 s, 45 s and 60 s - 1 ms.
    std::uint32_t seq = g.n + rgs::kGapWidth;
    std::chrono::nanoseconds const steps[] = {15s, 15s, 15s, rgs::kGapBound - 45s - 1ms};
    for (auto const step : steps) {
        s.pass(step);
        auto const mark = s.sent.size();
        auto const r = s.feed(two_msg_type_logout(s, ++seq));
        ASSERT_TRUE(r.has_value()) << "before the deadline: on_inbound_frame returned an error";
        auto const rejects = s.of_type("3", mark);
        ASSERT_EQ(rejects.size(), 1U) << "before the deadline the frame drew " << s.written(mark);
        EXPECT_EQ(rgs::field(rejects.front(), 371), "35") << "the gate's Reject's RefTagID(371)";
        ASSERT_EQ(s.count("5", mark), 0U) << "a Logout before the deadline: " << s.written(mark);
        ASSERT_EQ(s.state(), fsm_state::Active) << "the session left Active before the deadline";
    }

    auto& m = session_test_access::seqnum_mgr(*s.session);
    seqnum_t const next_in = m.next_inbound_unsafe();
    seqnum_t const next_out = m.next_outbound_unsafe();
    auto const events = t107::mark_reset_events(*s.session);
    int const from_admin_before = app->from_admin_count("5");
    int const logouts_before = app->logouts;

    s.pass(1ms);
    auto const mark = s.sent.size();
    auto const r = s.feed(two_msg_type_logout(s, ++seq));
    EXPECT_TRUE(r.has_value()) << "at the deadline: on_inbound_frame returned an error";
    auto const logouts = s.of_type("5", mark);
    ASSERT_EQ(logouts.size(), 1U) << "at the deadline the frame drew " << s.written(mark);
    EXPECT_EQ(rgs::field(logouts.front(), 58),
              "ResendRequest unanswered, expecting MsgSeqNum " + std::to_string(g.n))
        << "the deadline's Logout's Text(58)";
    EXPECT_EQ(s.count("3", mark), 0U) << "a Reject at the deadline: " << s.written(mark);
    EXPECT_EQ(s.state(), fsm_state::Disconnected) << "a wait after a reply's ending";
    EXPECT_EQ(app->logouts - logouts_before, 1) << "onLogout at the deadline's ending";
    EXPECT_EQ(app->from_admin_count("5") - from_admin_before, 0)
        << "fromAdmin for the refused Logout";
    EXPECT_EQ(t107::reset_events_since(*s.session, events), std::optional<std::size_t>{0})
        << "a sequence_numbers_reset event";
    EXPECT_EQ(m.next_inbound_unsafe(), next_in) << "NextNumIn moved: a reset, or an advance";
    EXPECT_EQ(m.next_outbound_unsafe(), next_out + 1U)
        << "the outbound number is not one past the deadline's Logout: a reset";
}

// The instrument's known positive for the cell above: on the same Scene and options, the peer's
// in-sequence Logout (row D1) gets fromAdmin, the sequence_numbers_reset event and the reset, so
// the cell's three "no" readings can each read otherwise.
TEST(Outside107, B2a_KnownPositive_InSequenceLogout_FromAdminEventAndReset) {
    auto app = std::make_shared<t107::App107>();
    rgs::Scene s{rgs::Options{.validate = true, .app = app}};
    s.cfg.reset_on_logout = true;
    s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    ASSERT_TRUE(s.open_to_active()) << "setup: the session did not reach Active";
    auto& m = session_test_access::seqnum_mgr(*s.session);
    ASSERT_GT(m.next_inbound_unsafe(), 1U)
        << "setup: NextNumIn already 1, so a reset reads as none";
    ASSERT_GT(m.next_outbound_unsafe(), 1U) << "setup: the outbound number already 1";
    auto const events = t107::mark_reset_events(*s.session);
    auto const mark = s.sent.size();
    auto const r = s.feed(s.logout(m.next_inbound_unsafe()));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(s.count("5", mark), 1U) << "the reply Logout: " << s.written(mark);
    EXPECT_EQ(s.state(), fsm_state::Disconnected);
    EXPECT_EQ(app->from_admin_count("5"), 1) << "fromAdmin for the peer's Logout";
    EXPECT_EQ(t107::reset_events_since(*s.session, events), std::optional<std::size_t>{1})
        << "the sequence_numbers_reset event";
    EXPECT_EQ(m.next_inbound_unsafe(), 1U) << "NextNumIn after the reset";
    EXPECT_EQ(m.next_outbound_unsafe(), 1U) << "the outbound number after the reset";
}

// ════════════════════════════════════════════════════════════════════════════════════════
// User Story 1 (tasks.md T036 to T040): the peer's Logout below NextNumIn, no 43=Y, sequence
// validation on, no ending wait armed, in Active or AwaitingResend before the gap deadline.
//
// Every scene but AwaitingResend's and the LogonReceived one brings NextNumIn to 5 with the
// peer's Heartbeats at 2, 3 and 4, then the peer sends its Logout at 3. The session has written
// its Logon only, so NextNumOut is 2 before the Logout and 3 after it: the two numbers differ,
// so a swap of R's halves cannot pass. R is {NextNumOut, NextNumIn}. Each expectation is spelled
// out in the cell.
// ════════════════════════════════════════════════════════════════════════════════════════

namespace pr = fixpp::test_support::plain_rig;
namespace t104 = fixpp::test_support::t104;
namespace t105 = fixpp::test_support::t105;
namespace t106 = fixpp::test_support::t106;
using fixpp::session::close_mode;
using fixpp::session::session_role;
using fixpp::session::SessionConfig;

constexpr std::array<session_role, 2> kRoles{session_role::initiator, session_role::acceptor};

[[nodiscard]] std::string_view role_name(session_role r) {
    return r == session_role::initiator ? "initiator" : "acceptor";
}

// The too-low Text(58) at NextNumIn 5 for a frame at 3, and at NextNumIn 2 for a frame at 1.
constexpr std::string_view kTooLow53 = "MsgSeqNum too low, expecting 5 but received 3";
constexpr std::string_view kTooLow21 = "MsgSeqNum too low, expecting 2 but received 1";

// The direct rigs' waits for a held store call: below HookedStore's kHoldBound, so the hold
// is still in place when the wait ends.
constexpr auto kHoldWindow =
    std::chrono::duration_cast<std::chrono::milliseconds>(fixpp::test_support::kHoldBound) / 4;

[[nodiscard]] t107::StoreReading out_in(std::optional<t104::Numbers104> const& n) {
    if (!n) return std::nullopt;
    return std::pair<seqnum_t, seqnum_t>{n->out, n->in};
}

// Every whole frame in wire, in order.
[[nodiscard]] std::vector<std::string> all_frames(std::string_view wire) {
    std::vector<std::string> out;
    std::size_t pos = 0;
    while (true) {
        auto const start = wire.find("8=FIX", pos);
        if (start == std::string_view::npos) break;
        auto const cs = wire.find(
            "\x01"
            "10=",
            start);
        if (cs == std::string_view::npos) break;
        auto const end = wire.find('\x01', cs + 4);
        if (end == std::string_view::npos) break;
        out.emplace_back(wire.substr(start, end + 1 - start));
        pos = end + 1;
    }
    return out;
}

[[nodiscard]] std::string frame_text(std::span<const std::byte> b) {
    return std::string{reinterpret_cast<const char*>(b.data()), b.size()};
}

// 108 (contract C-3.1; data-model E-5): SessionRejectReason(373) of each Reject in `frames`, each
// followed by ';'. Every rejecting fromAdmin in this file returns app_do_not_send, which the
// reason map does not name, so a vetoed mark's owed Reject reads "99;".
[[nodiscard]] std::string reject_reasons(std::vector<std::string> const& frames) {
    std::string out;
    for (auto const& f : frames) {
        if (t107::field(f, 35) == "3") out += t107::field(f, 373) + ";";
    }
    return out;
}

// The O5 readings W and Rj from the frames the session wrote after a mark.
void read_w_rj(std::vector<std::string> const& frames, t107::O5& got) {
    auto const p = t107::read_peer(frames, false);
    got.W = t107::written_of(p);
    got.text = p.logout_text;
    got.Rj = p.rejects;
    got.rj_ref = p.reject_ref_seq;
}

// The frames in `frames` other than fixpp's own Logout in flight, the 35=5 numbered `own_seq`,
// so W reads only what the frame's leaf wrote.
[[nodiscard]] std::vector<std::string> without_own_logout(std::vector<std::string> const& frames,
                                                          seqnum_t own_seq) {
    std::vector<std::string> out;
    for (auto const& f : frames) {
        if (t107::field(f, 35) == "5" && t107::field(f, 34) == std::to_string(own_seq)) continue;
        out.push_back(f);
    }
    return out;
}

// ── The Engine scene: plain_rig over loopback, a GateStore, App107 ─────────────────────────

struct Engine107 {
    std::shared_ptr<t107::App107> app = std::make_shared<t107::App107>();
    pr::Rig rig{app};
    std::shared_ptr<t105::gate_store_state> st = std::make_shared<t105::gate_store_state>();
    std::shared_ptr<fixpp::session::Session> sess;
    std::size_t mark = 0;  // the peer's wire mark before the Logout

    [[nodiscard]] SessionConfig cfg(session_role role, bool knob) {
        auto c = rig.cfg(role);
        c.reset_on_logout = knob;
        c.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        return c;
    }
    // The store's numbers as {NextNumOut, NextNumIn}, read synchronously (t105::store_numbers).
    [[nodiscard]] t107::StoreReading store() const {
        auto const p = t105::store_numbers(*st);  // {inbound, outbound}
        return std::pair<seqnum_t, seqnum_t>{p.second, p.first};
    }
    [[nodiscard]] seqnum_t next_in() const {
        return sess ? session_test_access::seqnum_mgr(*sess).next_inbound_unsafe() : 0U;
    }
    // Active, the Logon handled and read by the peer, then the readers installed.
    [[nodiscard]] bool start_active(SessionConfig c) {
        bool const loop_on = t105::liveness_on(c);
        if (!(rig.start(std::move(c)) && rig.to_active() &&
              t105::run_until_logon_handled(rig, loop_on) && rig.run_until([this] {
                  return !pr::frames_of_type(rig.peer.received, "A").empty();
              }))) {
            return false;
        }
        sess = rig.session();
        if (!sess) return false;
        app->read_store = [this] { return store(); };
        app->read_state = [this] { return sess->state(); };
        app->read_events = [this] { return t107::reset_events(*sess); };
        return true;
    }
    // start_active, then the peer's Heartbeats at 2, 3 and 4: NextNumIn 5.
    [[nodiscard]] bool start_at_five(SessionConfig c) {
        if (!start_active(std::move(c))) return false;
        for (std::uint32_t q = 2; q <= 4; ++q) rig.peer.send(rig.heartbeat(q));
        return rig.run_until([this] { return next_in() == 5U; });
    }
    // The peer's read ends in EOF within t105::kWallCap with the mock clock still; the store is
    // read at the first pass that sees the read ended.
    [[nodiscard]] bool peer_eof_at_once(const char* site, t107::StoreReading* at_eof) {
        bool const ended = t105::pump_until_peer_read_ends(
            rig.ioc,
            [&] {
                if (rig.peer.read_ended && at_eof != nullptr && !at_eof->has_value()) {
                    *at_eof = store();
                }
                return rig.peer.read_ended;
            },
            t105::kWallCap, site);
        return ended && t105::ended_in_eof(rig.peer, site);
    }
    [[nodiscard]] std::string wire_since(std::size_t m) const {
        return rig.peer.received.substr(std::min(m, rig.peer.received.size()));
    }
};

// What an Engine scene read for the peer's Logout.
struct EngineRun {
    bool setup = false;
    std::string why;
    t107::O5 got;
    int rejections_returned = 0;
    std::string wire;                        // what the peer read after the mark
    std::vector<t107::CallbackEntry> after;  // the callbacks after the mark
    seqnum_t in_before = 0;                  // the manager's NextNumIn before the Logout
    t107::StoreReading store_before;         // the scene's store before the Logout
};

// Engine107 with the knob and fromAdmin's answer; arm, when set, runs before the Logout at 3 is
// sent.
[[nodiscard]] EngineRun run_engine_too_low(session_role role, bool knob, t107::logout_answer answer,
                                           std::function<void(Engine107&)> const& arm = {}) {
    Engine107 c;
    EngineRun o;
    c.app->on_logout = answer;
    o.setup = c.start_at_five(c.cfg(role, knob));
    if (!o.setup) {
        o.why = "setup: Active with NextNumIn 5";
        c.rig.stop();
        return o;
    }
    if (arm) arm(c);
    c.mark = c.rig.peer.received.size();
    std::size_t const cb_mark = c.app->order.size();
    int const fa_before = c.app->from_admin_count("5");
    int const lo_before = c.app->logouts;
    auto const ev = t107::mark_reset_events(*c.sess);
    o.in_before = c.next_in();
    o.store_before = c.store();
    c.rig.peer.send(c.rig.msg("5", 3));
    bool const eof = c.peer_eof_at_once("TooLowPeerLogout107", &o.got.R);
    o.got.ev = t107::reset_events_since(*c.sess, ev);
    o.wire = c.wire_since(c.mark);
    o.after.assign(c.app->order.begin() + static_cast<std::ptrdiff_t>(cb_mark), c.app->order.end());
    c.rig.stop();
    o.got.fA = c.app->from_admin_count("5") - fa_before;
    o.got.on_logout = c.app->logouts - lo_before;
    o.got.end = eof ? t107::ending::eof_at_once : t107::ending::stays_active;
    o.rejections_returned = c.app->logout_rejections_returned;
    read_w_rj(all_frames(o.wire), o.got);
    return o;
}

// ── T036: the knob pairs (row D5; FR-002, FR-003; SC-001) ──────────────────────────────────

TEST(TooLowPeerLogout107, KnobOn_ResetsAtTheReceipt) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_engine_too_low(role, true, t107::logout_answer::accept);
        ASSERT_TRUE(o.setup) << o.why;
        t107::expect_o5(o.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kTooLow53},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "KnobOn");
        // onLogout on the pre-reset numbers: one past the Logout, and NextNumIn not advanced.
        bool saw_on_logout = false;
        for (auto const& e : o.after) {
            if (e.which != "onLogout") continue;
            saw_on_logout = true;
            EXPECT_EQ(e.store, (t107::StoreReading{{3U, 5U}})) << "the store's numbers in onLogout";
        }
        EXPECT_TRUE(saw_on_logout) << "no onLogout after the Logout";
    }
}

TEST(TooLowPeerLogout107, KnobOff_KeepsTheNumbers) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_engine_too_low(role, false, t107::logout_answer::accept);
        ASSERT_TRUE(o.setup) << o.why;
        // C-2.2: NextNumIn unchanged, NextNumOut one past the Logout.
        t107::expect_o5(o.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 5U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kTooLow53},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "KnobOff");
    }
}

// The store's numbers behind a GateStore as {NextNumOut, NextNumIn} (t105::store_numbers reads
// {inbound, outbound}). A GateStore reports itself persistent, so the session persists its inbound
// advances into it.
[[nodiscard]] t107::StoreReading gate_out_in(t105::gate_store_state& st) {
    auto const p = t105::store_numbers(st);
    return std::pair<seqnum_t, seqnum_t>{p.second, p.first};
}

// The direct Session forms: DirectRig with a GateStore and the knob set by its tweak. "EOF at
// once" reads here as the transport closed with the frame's handling. The roles' NextNumOut
// before the Logout differ in this rig; to re-read it, print the MsgTypes of d.bw->recorded.
void direct_knob(session_role role, bool knob) {
    SCOPED_TRACE(role_name(role));
    auto const st = std::make_shared<t105::gate_store_state>();
    t105::DirectRig d{role, [knob, st](SessionConfig& c) {
                          c.reset_on_logout = knob;
                          c.store_factory = std::make_shared<t105::GateStoreFactory>(st);
                      }};
    ASSERT_TRUE(d.to_active()) << "setup";
    for (std::uint32_t q = 2; q <= 4; ++q) (void)d.s.feed(d.s.heartbeat(q));
    ASSERT_EQ(d.s.next_in(), 5U) << "setup: NextNumIn";
    std::size_t const rec_mark = d.bw->recorded.size();
    int const fa_before = d.app->from_admin_logouts;
    int const lo_before = d.app->logouts;
    auto const ev = t107::mark_reset_events(*d.s.session);
    auto const r = d.s.feed(d.s.frame("5", 3));
    d.s.drain();
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    t107::O5 got;
    got.ev = t107::reset_events_since(*d.s.session, ev);
    got.R = gate_out_in(*st);
    std::vector<std::string> frames;
    for (std::size_t i = rec_mark; i < d.bw->recorded.size(); ++i) {
        if (d.bw->recorded[i].completed) frames.push_back(frame_text(d.bw->recorded[i].bytes));
    }
    read_w_rj(frames, got);
    got.fA = d.app->from_admin_logouts - fa_before;
    got.on_logout = d.app->logouts - lo_before;
    got.end = d.closed() && d.s.state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                                   : t107::ending::stays_active;
    seqnum_t const out_after_logout = role == session_role::initiator ? 4U : 3U;
    t107::expect_o5(got,
                    t107::O5{.R = knob ? std::pair<seqnum_t, seqnum_t>{1U, 1U}
                                       : std::pair<seqnum_t, seqnum_t>{out_after_logout, 5U},
                             .fA = 1,
                             .W = t107::written::text,
                             .text = std::string{kTooLow53},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 1},
                    knob ? "Direct KnobOn" : "Direct KnobOff");
    (void)d.run(d.s.session->close(close_mode::terminal), "close");
}

TEST(TooLowPeerLogout107Direct, KnobOn_Resets) {
    for (auto const role : kRoles) direct_knob(role, true);
}
TEST(TooLowPeerLogout107Direct, KnobOff_KeepsTheNumbers) {
    for (auto const role : kRoles) direct_knob(role, false);
}

// ── T037: the order and the send refusal (D2; C-3.1, C-3.4, C-3.5) ─────────────────────────

// Direct: a resend_gap Scene with a GateStore and App107, whose transport callback records each
// frame as the session hands it over, so the reading inside fromAdmin sees the Logout once the
// leaf has returned (data-model E-3, step 4). "EOF at once" reads here as Disconnected with the
// frame's handling returning success.
TEST(TooLowPeerLogout107, Order_LogoutThenFromAdminThenOnLogoutThenReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto app = std::make_shared<t107::App107>();
        auto const st = std::make_shared<t105::gate_store_state>();
        rgs::Scene s{rgs::Options{.role = role, .app = app}};
        s.cfg.reset_on_logout = true;
        s.cfg.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        ASSERT_TRUE(s.open_to_active()) << "setup: Active";
        for (std::uint32_t q = 2; q <= 4; ++q) (void)s.feed(s.heartbeat(q));
        ASSERT_EQ(s.next_in(), 5U) << "setup: NextNumIn";
        auto const mark = s.sent.size();
        app->read_store = [st] { return gate_out_in(*st); };
        app->read_state = [&s] { return s.session->state(); };
        app->read_events = [&s] { return t107::reset_events(*s.session); };
        app->own_logout_on_wire = [&s, mark] { return s.count("5", mark) != 0U; };
        std::size_t const cb_mark = app->order.size();
        int const lo_before = app->logouts;
        auto const ev = t107::mark_reset_events(*s.session);
        auto const r = s.feed(s.logout(3));
        t107::O5 got;
        got.ev = t107::reset_events_since(*s.session, ev);
        got.R = gate_out_in(*st);
        read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
        got.fA = app->from_admin_count("5");
        got.on_logout = app->logouts - lo_before;
        got.end = r.has_value() && s.state() == fsm_state::Disconnected
                      ? t107::ending::eof_at_once
                      : t107::ending::stays_active;
        std::vector<t107::CallbackEntry> const after(
            app->order.begin() + static_cast<std::ptrdiff_t>(cb_mark), app->order.end());
        std::vector<std::string> names;
        for (auto const& e : after) names.push_back(e.which);
        std::vector<std::string> const want_names{"fromAdmin 5", "onLogout"};
        EXPECT_EQ(names, want_names) << "the callbacks after the peer's Logout";
        if (names == want_names) {
            auto const& fa = after[0];
            EXPECT_TRUE(fa.own_logout_on_wire) << "fromAdmin ran before the too-low Logout's write";
            EXPECT_EQ(fa.state, std::optional<fsm_state>{fsm_state::Active})
                << "the state inside fromAdmin";
            EXPECT_EQ(fa.events, std::optional<std::size_t>{ev.count + 1U})
                << "the reset event was not emitted once before fromAdmin";
            EXPECT_EQ(fa.store, (t107::StoreReading{{3U, 5U}})) << "the store inside fromAdmin";
            EXPECT_EQ(after[1].store, (t107::StoreReading{{3U, 5U}}))
                << "the store inside onLogout: the reset ran before it";
        }
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kTooLow53},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "Order");
    }
}

struct SendOutcome {
    bool done = false;
    bool threw = false;
    std::optional<fixpp::core::error> err;
};

TEST(TooLowPeerLogout107, SendFromFromAdmin_Refused) {
    static constexpr std::string_view kPayload =
        "35=D\x01"
        "11=107-SEND\x01"
        "55=AAA\x01";
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const outcome = std::make_shared<SendOutcome>();
        auto const payload = std::make_shared<std::vector<std::byte>>(pr::to_bytes(kPayload));
        bool attempted = false;
        auto const o =
            run_engine_too_low(role, true, t107::logout_answer::accept, [&](Engine107& c) {
                c.app->inside_logout_from_admin = [&attempted, &c, outcome, payload] {
                    attempted = true;
                    asio::co_spawn(
                        c.sess->executor().underlying(), c.sess->send(*payload),
                        [outcome, payload](std::exception_ptr ep, fixpp::core::expected_t<void> r) {
                            outcome->done = true;
                            outcome->threw = static_cast<bool>(ep);
                            if (!ep && !r) outcome->err = r.error();
                        });
                };
            });
        ASSERT_TRUE(o.setup) << o.why;
        EXPECT_TRUE(attempted) << "fromAdmin was not called, so no send was made from it";
        EXPECT_TRUE(outcome->done) << "the send from fromAdmin did not complete";
        EXPECT_FALSE(outcome->threw);
        EXPECT_EQ(
            outcome->err,
            std::optional<fixpp::core::error>{fixpp::core::error::session_invalid_state_for_send})
            << "the send from fromAdmin was not refused";
        EXPECT_TRUE(pr::frames_of_type(o.wire, "D").empty())
            << "an application frame reached the wire: " << o.wire;
        t107::expect_o5(o.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kTooLow53},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "SendFromFromAdmin");
    }
}

// ── T038: fromAdmin's endings (D3; C-3.2, C-3.3; data-model E-3) ──────────────────────────

TEST(TooLowPeerLogout107, FromAdminRejects_RejectAfterTheLogout_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_engine_too_low(role, true, t107::logout_answer::reject);
        ASSERT_TRUE(o.setup) << o.why;
        EXPECT_EQ(o.rejections_returned, 1) << "fromAdmin did not return its rejection";
        // NextNumOut one past the Logout and the Reject; NextNumIn unchanged; no reset.
        t107::expect_o5(o.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{4U, 5U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kTooLow53},
                                 .Rj = 1,
                                 .rj_ref = "3",
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "FromAdminRejects");
        auto const lo = o.wire.find(
            "\x01"
            "35=5\x01");
        auto const rj = o.wire.find(
            "\x01"
            "35=3\x01");
        EXPECT_TRUE(lo != std::string::npos && rj != std::string::npos && lo < rj)
            << "the Reject is not after the Logout: " << o.wire;
    }
}

// Direct: a resend_gap Scene with a GateStore and App107, so on_inbound_frame's result is read.
TEST(TooLowPeerLogout107, FromAdminThrows_AppCallbackThrew_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto app = std::make_shared<t107::App107>();
        app->on_logout = t107::logout_answer::throw_;
        auto const st = std::make_shared<t105::gate_store_state>();
        rgs::Scene s{rgs::Options{.role = role, .app = app}};
        s.cfg.reset_on_logout = true;
        s.cfg.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        ASSERT_TRUE(s.open_to_active()) << "setup: Active";
        for (std::uint32_t q = 2; q <= 4; ++q) (void)s.feed(s.heartbeat(q));
        ASSERT_EQ(s.next_in(), 5U) << "setup: NextNumIn";
        auto const mark = s.sent.size();
        int const lo_before = app->logouts;
        auto const ev = t107::mark_reset_events(*s.session);
        auto const r = s.feed(s.logout(3));
        t107::O5 got;
        got.ev = t107::reset_events_since(*s.session, ev);
        got.R = gate_out_in(*st);
        read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
        got.fA = app->from_admin_count("5");
        got.on_logout = app->logouts - lo_before;
        got.end = !r.has_value() && r.error() == fixpp::core::error::app_callback_threw &&
                          s.state() == fsm_state::Disconnected
                      ? t107::ending::app_callback_threw
                      : t107::ending::stays_active;
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 5U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kTooLow53},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::app_callback_threw,
                                 .on_logout = 1,
                                 .ev = 1},
                        "FromAdminThrows");
    }
}

// ── T039: the reply endings, in the helper shape of ResetOnLogout104.ReplyEndings_* ─────────
// (research F-5; C-1.5, C-2.1). On the direct Rol104 rig "EOF at once" reads as Disconnected
// with the frame's handling returning, and R as the HookedStore's numbers read after the frame.

enum class reply_end : std::uint8_t {
    to_admin_throw,
    assign_failure,
    store_failure,
    write_failure,
    does_not_fit
};

// The least TargetCompID length whose too-low Logout with Text(58) `text` (NextNumIn 5, a frame
// at 3, numbered 3) does not fit inbound_logout_leaf_'s buffer while the Logon does; 0 when none
// does (B5's measurement in test_103_too_low_logout.cpp, over a large buffer).
[[nodiscard]] std::size_t overflowing_length(std::string_view text, std::string const& st) {
    constexpr std::size_t kLeafBuffer = 256;
    for (std::size_t len = 1; len < kLeafBuffer; ++len) {
        std::string const t(len, 'P');
        std::array<std::byte, 4096> big{};
        auto const lo = fixpp::session::build_logout(big, 3, "ISLD", t, text, "FIX.4.2", st);
        if (lo && lo->size() > kLeafBuffer) {
            std::array<std::byte, 4096> big2{};
            auto const lg = fixpp::session::build_logon(
                big2, 1, "ISLD", t, "FIX.4.2", static_cast<int>(rgs::kHeartBtInt.count()), st);
            return lg && lg->size() <= kLeafBuffer ? len : 0U;
        }
    }
    return 0U;
}

void reply_ending_107(session_role const role, reply_end const end) {
    SCOPED_TRACE(role_name(role));
    bool const resets = end == reply_end::store_failure || end == reply_end::write_failure ||
                        end == reply_end::does_not_fit;
    t104::Rol104 r{t104::Opts104{.role = role,
                                 .store = end == reply_end::store_failure
                                              ? t104::store_kind::refusing
                                              : t104::store_kind::hooked}};
    auto& s = r.s;
    std::string peer = "TW";
    if (end == reply_end::does_not_fit) {
        std::size_t const len = overflowing_length(kTooLow53, s.sending_time());
        ASSERT_NE(len, 0U) << "setup: no TargetCompID length fits the Logon and not the Logout";
        peer = std::string(len, 'P');
        s.cfg.target_comp_id = peer;
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        r.app->session = s.session.get();
    }
    auto from_peer = [&](std::string_view type, std::uint32_t seq, std::string_view extra = {}) {
        return rgs::Scene::raw(type, seq, peer, s.sending_time(), extra);
    };
    {
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                  s.session->open(), asio::use_future);
        ASSERT_TRUE(s.pump_until([&] { return rgs::Scene::ready(fut); })) << "setup: open()";
        ASSERT_TRUE(fut.get().has_value()) << "setup: open() failed";
    }
    (void)s.feed(from_peer("A", 1,
                           "98=0\x01"
                           "108=" +
                               std::to_string(rgs::kHeartBtInt.count()) + "\x01"));
    ASSERT_EQ(s.state(), fsm_state::Active) << "setup: Active";
    for (std::uint32_t q = 2; q <= 4; ++q) (void)s.feed(from_peer("0", q));
    ASSERT_EQ(s.next_in(), 5U) << "setup: NextNumIn";
    auto const mark = s.sent.size();
    switch (end) {
        case reply_end::to_admin_throw:
            r.app->throw_on_logout_to_admin = true;
            break;
        case reply_end::assign_failure:
            fixpp::session::seqnum_manager_test_access::set_counters(
                session_test_access::seqnum_mgr(*s.session), 5U, fixpp::session::seqnum_max);
            break;
        case reply_end::store_failure:
            r.ctl.refuse_next_store = t104::refuse_mode::io_failure;
            break;
        case reply_end::write_failure:
            r.ctl.throw_next_write = true;
            break;
        case reply_end::does_not_fit:
            break;
    }
    auto const ev = t107::mark_reset_events(*s.session);
    int const fa_before = r.app->from_admin_count("5");
    int const lo_before = r.app->on_logout_calls;
    auto const res = s.feed(from_peer("5", 3));
    t107::O5 got;
    got.ev = t107::reset_events_since(*s.session, ev);
    got.fA = r.app->from_admin_count("5") - fa_before;
    got.on_logout = r.app->on_logout_calls - lo_before;
    read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
    bool const disconnected = s.state() == fsm_state::Disconnected;
    if (end == reply_end::to_admin_throw) {
        EXPECT_FALSE(res.has_value()) << "the toAdmin throw's error was not returned";
        if (!res) {
            EXPECT_EQ(res.error(), fixpp::core::error::app_callback_threw);
        }
        got.end = disconnected ? t107::ending::app_callback_threw : t107::ending::stays_active;
    } else if (end == reply_end::assign_failure) {
        EXPECT_FALSE(res.has_value()) << "the assign error was not returned";
        got.end = disconnected ? t107::ending::eof_at_once : t107::ending::stays_active;
    } else {
        EXPECT_TRUE(res.has_value()) << "the frame's handling returned an error";
        got.end = disconnected && res.has_value() ? t107::ending::eof_at_once
                                                  : t107::ending::stays_active;
    }
    if (end == reply_end::store_failure) {
        EXPECT_EQ(r.ctl.refuse_next_store, t104::refuse_mode::none)
            << "the Logout's store was not refused";
    }
    if (end == reply_end::write_failure) {
        EXPECT_FALSE(r.ctl.throw_next_write) << "the Logout's write was not attempted";
    }
    // The reset point's unit, read before any close(): reset_to(1, 1) once, or no reset call.
    EXPECT_EQ(r.reset_tos().size(), resets ? 1U : 0U) << "reset_to calls at the frame";
    EXPECT_EQ(r.log().reset_calls, 0) << "a reset() call";
    got.R = out_in(r.store_numbers(end == reply_end::store_failure ? t104::store_kind::refusing
                                                                   : t104::store_kind::hooked));
    // Reset: {1, 1}. No reset: the Logout was never numbered, so the store's NextNumOut is the
    // one after the Logon; the assign failure's manager holds seqnum_max, which the store never
    // saw.
    t107::O5 const want{
        .R = resets ? std::pair<seqnum_t, seqnum_t>{1U, 1U} : std::pair<seqnum_t, seqnum_t>{2U, 5U},
        .fA = resets ? 1 : 0,
        .W = t107::written::none,
        .text = {},
        .Rj = 0,
        .rj_ref = {},
        .end = end == reply_end::to_admin_throw ? t107::ending::app_callback_threw
                                                : t107::ending::eof_at_once,
        .on_logout = 1,
        .ev = resets ? 1U : 0U};
    t107::expect_o5(got, want, "ReplyEndings");
    r.spawn_close(close_mode::terminal);
    EXPECT_TRUE(r.close_returned_within(t104::kReleaseBudget)) << "close() did not return";
}

TEST(TooLowPeerLogout107, ReplyEndings_ToAdminThrow) {
    for (auto const role : kRoles) reply_ending_107(role, reply_end::to_admin_throw);
}
TEST(TooLowPeerLogout107, ReplyEndings_AssignFailure) {
    for (auto const role : kRoles) reply_ending_107(role, reply_end::assign_failure);
}
TEST(TooLowPeerLogout107, ReplyEndings_StoreFailure) {
    for (auto const role : kRoles) reply_ending_107(role, reply_end::store_failure);
}
TEST(TooLowPeerLogout107, ReplyEndings_WriteFailure) {
    for (auto const role : kRoles) reply_ending_107(role, reply_end::write_failure);
}
TEST(TooLowPeerLogout107, ReplyEndings_DoesNotFit) {
    for (auto const role : kRoles) reply_ending_107(role, reply_end::does_not_fit);
}

// ── T040 ───────────────────────────────────────────────────────────────────────────────────

// Row D5 in AwaitingResend: the peer's Heartbeat at 5 opens a gap from 2 (fixpp's
// ResendRequest), then its Logout at 1, before the gap's deadline (the mock clock still).
TEST(TooLowPeerLogout107, AwaitingResendBeforeTheDeadline_Resets) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        Engine107 c;
        bool const up = c.start_active(c.cfg(role, true));
        bool outstanding = false;
        if (up) {
            auto const m = c.rig.peer.received.size();
            c.rig.peer.send(c.rig.heartbeat(5));
            bool const gap = c.rig.run_until(
                [&] { return pr::frames_of_type(c.wire_since(m), "2").size() == 1U; });
            outstanding =
                gap && session_test_access::resend_outstanding(*c.sess) && c.next_in() == 2U;
        }
        t107::O5 got;
        bool eof = false;
        int lo_before = 0;
        int fa_before = 0;
        std::string wire;
        if (outstanding) {
            c.mark = c.rig.peer.received.size();
            lo_before = c.app->logouts;
            fa_before = c.app->from_admin_count("5");
            auto const ev = t107::mark_reset_events(*c.sess);
            c.rig.peer.send(c.rig.msg("5", 1));
            eof = c.peer_eof_at_once("AwaitingResend", &got.R);
            got.ev = t107::reset_events_since(*c.sess, ev);
            wire = c.wire_since(c.mark);
        }
        c.rig.stop();
        ASSERT_TRUE(up) << "setup: Active";
        ASSERT_TRUE(outstanding) << "setup: no resend outstanding at NextNumIn 2";
        got.fA = c.app->from_admin_count("5") - fa_before;
        got.on_logout = c.app->logouts - lo_before;
        got.end = eof ? t107::ending::eof_at_once : t107::ending::stays_active;
        read_w_rj(all_frames(wire), got);
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kTooLow21},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "AwaitingResend");
    }
}

// C-2.5; B-104-2: the receipt's reset unit is held in its reset_to (HookedStore's
// on_reset hold, released by the cell); a close() begun during the hold returns only after the
// unit. R is read at close()'s return (data-model E-13, its last row).
TEST(TooLowPeerLogout107, CloseDuringTheReceipt_WaitsForTheReset) {
    bool reset_held = false;  // declared before the rig: the store's hook writes it
    t104::Rol104 r{session_role::initiator};
    r.factory->hooks.on_reset = [&reset_held] { reset_held = true; };
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    for (std::uint32_t q = 2; q <= 4; ++q) (void)s.feed(s.heartbeat(q));
    ASSERT_EQ(s.next_in(), 5U) << "setup: NextNumIn";
    auto const mark = s.sent.size();
    auto const ev = t107::mark_reset_events(*s.session);
    auto frame_fut = s.feed_spawn(s.logout(3));
    bool const held = s.pump_until([&] { return reset_held; }, kHoldWindow);
    r.spawn_close(close_mode::terminal);
    bool const close_before_release = s.pump_until([&] { return r.close_run.done; }, kHoldWindow);
    r.ctl.released = true;
    bool const close_returned = r.close_returned_within(t104::kReleaseBudget);
    auto const at_return = out_in(r.store_numbers(t104::store_kind::hooked));
    (void)s.pump_until([&] { return rgs::Scene::ready(frame_fut); }, t104::kReleaseBudget);

    EXPECT_TRUE(held) << "no reset unit was held at the receipt";
    EXPECT_FALSE(close_before_release) << "close() returned during the receipt's held unit";
    EXPECT_TRUE(close_returned) << "close() did not return after the release";
    EXPECT_FALSE(r.log().hold_timed_out) << "the hold ended by its bound, not its release";
    bool finished_before_return = false;
    for (auto const& w : r.close_run.writes_at_return) {
        finished_before_return = finished_before_return || w.op == "reset_to 1 1";
    }
    EXPECT_TRUE(finished_before_return) << "the reset_to had not finished when close() returned";
    EXPECT_EQ(r.reset_tos().size(), 1U) << "the reset was not made once";
    t107::O5 got;
    got.R = at_return;
    got.ev = t107::reset_events_since(*s.session, ev);
    got.fA = r.app->from_admin_count("5");
    got.on_logout = r.app->on_logout_calls;
    read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
    got.end = close_returned && !close_before_release ? t107::ending::close_after_wait
                                                      : t107::ending::stays_active;
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 1,
                             .W = t107::written::text,
                             .text = std::string{kTooLow53},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 1},
                    "CloseDuringTheReceipt");
}

// SC-001's TOML route (D6): the SessionConfig the Engine runs is load_toml_config's output for a
// document with reset_on_logout = true, completed only with what the loader leaves to the host
// (the executor) and the rig's plumbing (the dictionary pointer, the initial transport_send;
// plain_rig's start sets the endpoint), as EstablishmentTimeoutQ16's TOML cell does, and with a
// GateStore in place of the document's memory store, so the store's numbers can be read.
TEST(TooLowPeerLogout107, Toml_ResetOnLogout_Resets) {
    auto const path =
        std::filesystem::temp_directory_path() /
        ("fixpp_107_reset_on_logout_" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".toml");
    {
        std::ofstream out{path};
        out << "[clock]\nkind = \"system\"\n"
               "[store]\nkind = \"memory\"\n"
               "[dictionary]\nkind = \"path\"\npath = \"" FIXPP_DICT_DATA_DIR
               "/FIX42.xml\"\n"
               "[[session]]\n"
               "sender_comp_id = \"ISLD\"\n"
               "target_comp_id = \"TW\"\n"
               "begin_string = \"FIX.4.2\"\n"
               "role = \"initiator\"\n"
               "heartbeat_interval = \"30s\"\n"
               "reset_seqnum_policy = \"bilateral_lenient\"\n"
               "reset_on_logout = true\n"
               "[session.transport]\nkind = \"plaintext\"\nhost = \"127.0.0.1\"\nport = 1\n"
               "[session.security_profile]\nkind = \"insecure_plain_tcp\"\n";
    }
    auto app = std::make_shared<t107::App107>();
    pr::Rig rig{app};
    fixpp::config::LoadOptions opts;
    opts.engine_executor = rig.ioc.get_executor();
    auto loaded = fixpp::config::load_toml_config(path, opts);
    std::error_code rm_ec;
    std::filesystem::remove(path, rm_ec);
    std::string diagnostics;
    if (!loaded) {
        for (auto const& d : loaded.error()) {
            diagnostics += " [" + d.key_path + ": " + d.message + "]";
        }
    }
    ASSERT_TRUE(loaded.has_value()) << "the TOML document did not load:" << diagnostics;
    ASSERT_EQ(loaded->sessions.size(), 1U);
    ASSERT_EQ(loaded->engine.dictionaries.size(), 1U);
    SessionConfig cfg = loaded->sessions[0].config;
    EXPECT_TRUE(cfg.reset_on_logout) << "the loader did not set reset_on_logout";
    cfg.executor_override = rig.ioc.get_executor();
    cfg.dictionary = loaded->engine.dictionaries.front();
    cfg.transport_send = [](std::span<const std::byte>) {};
    auto const st = std::make_shared<t105::gate_store_state>();
    cfg.store_factory = std::make_shared<t105::GateStoreFactory>(st);

    bool const up = rig.start(std::move(cfg)) && rig.to_active();
    auto const sess = rig.session();
    bool at_five = false;
    t107::O5 got;
    bool eof = false;
    std::string wire;
    if (up && sess) {
        for (std::uint32_t q = 2; q <= 4; ++q) rig.peer.send(rig.heartbeat(q));
        at_five = rig.run_until(
            [&] { return session_test_access::seqnum_mgr(*sess).next_inbound_unsafe() == 5U; });
    }
    if (at_five) {
        auto const mark = rig.peer.received.size();
        auto const ev = t107::mark_reset_events(*sess);
        rig.peer.send(rig.msg("5", 3));
        eof = t105::pump_until_peer_read_ends(
                  rig.ioc, [&] { return rig.peer.read_ended; }, t105::kWallCap, "Toml") &&
              t105::ended_in_eof(rig.peer, "Toml");
        got.ev = t107::reset_events_since(*sess, ev);
        got.R = gate_out_in(*st);
        wire = rig.peer.received.substr(mark);
    }
    rig.stop();
    ASSERT_TRUE(up && sess) << "setup: the TOML-loaded initiator did not reach Active";
    ASSERT_TRUE(at_five) << "setup: NextNumIn 5";
    got.fA = app->from_admin_count("5");
    got.on_logout = app->logouts;
    got.end = eof ? t107::ending::eof_at_once : t107::ending::stays_active;
    read_w_rj(all_frames(wire), got);
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 1,
                             .W = t107::written::text,
                             .text = std::string{kTooLow53},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 1},
                    "Toml");
}

// Row F1: the setup of
// ResetOnLogout104.LogonReceivedLogoutWhileClosing_ResetOnceByTheArm, the acceptor's Logon arm
// superseded with the state LogonReceived and close(graceful) held in its flush; then the peer's
// Logout at 1, below NextNumIn 2, without 43=Y. inbound_logout_leaf_ writes in Active only, the
// event is emitted in Active only, and onLogout fires only on an edge out of Active. R is read at
// close()'s return (data-model E-13, its last row). Two windows: the frame arrives with close()
// held in its flush, before phase 1; or, with phase_one_in_flight, after the flush is released with
// close()'s phase-1 Logout held in its store call and the state still LogonReceived (row D15's
// window). W is what the frame drew, read when its handling returned; in the second window
// close()'s own Logout completes after the release and is not the frame's.
void logon_received_too_low(bool const phase_one_in_flight, bool const rejects = false,
                            std::optional<t107::O5>* out = nullptr) {
    SCOPED_TRACE(
        std::string{phase_one_in_flight ? "phase 1's Logout in flight" : "close() in its flush"} +
        (rejects ? ", fromAdmin rejects" : ""));
    bool flush_released = false;  // declared before the session: the flush hook reads it
    t104::Rol104 r{session_role::acceptor};
    if (rejects) r.app->logout_from_admin = t104::AdminCountingApp104::on_logout_from_admin::reject;
    r.factory->hooks.flush_until = [&flush_released] { return flush_released; };
    auto& s = r.s;
    struct release_on_exit {
        bool* f;
        ~release_on_exit() { *f = true; }
    } const release_flush{&flush_released};
    auto open_fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                   s.session->open(), asio::use_future);
    ASSERT_TRUE(s.pump_until([&] { return rgs::Scene::ready(open_fut); }))
        << "setup: open() did not return";
    ASSERT_TRUE(open_fut.get().has_value()) << "setup: open() failed";
    r.ctl.hold_next_store = true;
    auto logon_fut = s.feed_spawn(s.logon(1));
    ASSERT_TRUE(s.pump_until([&] { return !r.log().store_events.empty(); }, kHoldWindow))
        << "setup: the reply Logon's store was not held";
    ASSERT_EQ(s.state(), fsm_state::LogonReceived) << "setup: not in LogonReceived";
    r.spawn_close(close_mode::graceful);
    ASSERT_TRUE(s.pump_until([&] { return r.log().flushes_begun == 1; }, kHoldWindow))
        << "setup: close(graceful) did not reach its flush";
    r.ctl.released = true;
    ASSERT_TRUE(s.pump_until([&] { return rgs::Scene::ready(logon_fut); }, kHoldWindow))
        << "setup: the Logon arm did not return";
    ASSERT_EQ(s.state(), fsm_state::LogonReceived)
        << "setup: the Logon arm's superseded exit left " << rgs::state_name(s.state());
    ASSERT_EQ(s.next_in(), 2U) << "setup: NextNumIn";
    // close()'s phase-1 Logout takes the manager's NextNumOut, read before the flush is released.
    seqnum_t const own_seq = session_test_access::seqnum_mgr(*s.session).next_outbound_unsafe();
    if (phase_one_in_flight) {
        auto const stores_before = r.log().store_events.size();
        r.ctl.released = false;
        r.ctl.hold_next_store = true;
        flush_released = true;
        ASSERT_TRUE(
            s.pump_until([&] { return r.log().store_events.size() > stores_before; }, kHoldWindow))
            << "setup: close()'s phase-1 Logout was not held in its store call";
        ASSERT_EQ(s.state(), fsm_state::LogonReceived)
            << "setup: phase 1's Logout in flight left " << rgs::state_name(s.state());
        ASSERT_TRUE(session_test_access::logout_in_flight(*s.session))
            << "setup: no Logout of the session's in flight";
    }
    auto const mark = s.sent.size();
    auto const ev = t107::mark_reset_events(*s.session);
    int const fa_before = r.app->from_admin_count("5");
    auto lo_fut = s.feed_spawn(s.logout(1));
    bool const frame_returned =
        s.pump_until([&] { return rgs::Scene::ready(lo_fut); }, kHoldWindow);
    t107::O5 got;
    read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
    bool const close_before_release = r.close_run.done;
    flush_released = true;
    r.ctl.released = true;
    bool const close_returned = r.close_returned_within(t104::kReleaseBudget);
    auto const at_return = out_in(r.store_numbers(t104::store_kind::hooked));

    EXPECT_TRUE(frame_returned) << "the Logout's frame did not return";
    EXPECT_FALSE(close_before_release) << "close() returned while it was held";
    EXPECT_TRUE(close_returned) << "close() did not return after the release";
    bool finished_before_return = false;
    for (auto const& w : r.close_run.writes_at_return) {
        finished_before_return = finished_before_return || w.op == "reset_to 1 1";
    }
    EXPECT_EQ(finished_before_return, !rejects)
        << "a reset_to(1, 1) had finished when close() returned: " << finished_before_return;
    got.R = at_return;
    got.ev = t107::reset_events_since(*s.session, ev);
    got.fA = r.app->from_admin_count("5") - fa_before;
    got.on_logout = r.app->on_logout_calls;
    got.end = s.state() == fsm_state::Disconnected && close_returned
                  ? t107::ending::close_after_wait
                  : t107::ending::stays_active;
    if (rejects) {
        // A Reject the frame drew may follow the release, so W and Rj are read again at close()'s
        // return, without close()'s own Logout.
        read_w_rj(without_own_logout(
                      {s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, own_seq),
                  got);
    }
    // Rejected, no reset: NextNumOut one past close()'s Logout; the store's NextNumIn, which the
    // superseded Logon arm did not advance.
    t107::StoreReading const kept{{own_seq + 1U, 1U}};
    if (out != nullptr) *out = got;
    t107::expect_o5(got,
                    t107::O5{.R = rejects ? kept : t107::StoreReading{{1U, 1U}},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::close_after_wait,
                             .on_logout = 0,
                             .ev = 0},
                    "LogonReceived");
}

TEST(TooLowPeerLogout107, LogonReceived_TooLowLogout_FromAdminOnce_Resets) {
    logon_received_too_low(false);
    logon_received_too_low(true);
}
// Row F1's second window with a rejecting fromAdmin (ruling R31 (6), claim-ok: a ruling id; tasks
// T128a): close(graceful)'s phase-1 Logout in flight with the state LogonReceived, so no Reject
// (ruling R8, claim-ok: a ruling id). fromAdmin refuses every 35=5 and the peer's Logout is the
// scene's only inbound one, so its one call returned the rejection.
TEST(TooLowPeerLogout107, LogonReceived_PhaseOneInFlight_TooLowLogout_FromAdminRejects_NoReject) {
    logon_received_too_low(true, true);
}
// ── T056 (US2; FR-001, FR-005; contract C-1) [guard: M40] ─────────────────────────────────────
//
// The reply the frame draws stays what the FIX documents prescribe: over both roles, both knobs,
// and the two states of row D5 (Active at NextNumIn 5, AwaitingResend before the gap's deadline),
// the frames fixpp writes after the peer's Logout hold exactly one Logout, carrying the too-low
// Text(58); no Logout without Text(58); no frame carrying SessionStatus(1409) (FR-005,
// fixpp#734); no Reject. Every Logout written is read, not only the first.

// The AwaitingResend scene of AwaitingResendBeforeTheDeadline_Resets with the knob as given: the
// frames the peer read after its Logout at 1, read once its read ended.
struct ReplyWire {
    bool setup = false;
    std::string why;
    bool eof = false;
    std::string wire;
};

[[nodiscard]] ReplyWire awaiting_resend_reply(session_role role, bool knob) {
    Engine107 c;
    ReplyWire o;
    bool const up = c.start_active(c.cfg(role, knob));
    if (up) {
        auto const m = c.rig.peer.received.size();
        c.rig.peer.send(c.rig.heartbeat(5));
        bool const gap =
            c.rig.run_until([&] { return pr::frames_of_type(c.wire_since(m), "2").size() == 1U; });
        o.setup = gap && session_test_access::resend_outstanding(*c.sess) && c.next_in() == 2U;
    }
    if (o.setup) {
        c.mark = c.rig.peer.received.size();
        c.rig.peer.send(c.rig.msg("5", 1));
        o.eof = c.peer_eof_at_once("Reply AwaitingResend", nullptr);
        o.wire = c.wire_since(c.mark);
    } else {
        o.why = up ? "setup: no resend outstanding at NextNumIn 2" : "setup: Active";
    }
    c.rig.stop();
    return o;
}

// The reply's reading over the frames in wire, each compared with the cell's own literals.
void expect_one_too_low_logout(std::string const& wire, std::string_view text, const char* site) {
    std::size_t logouts = 0;
    std::size_t without_text = 0;
    std::size_t rejects = 0;
    std::size_t with_1409 = 0;
    std::vector<std::string> texts;
    for (auto const& f : all_frames(wire)) {
        std::string const type = t107::field(f, 35);
        if (type == "5") {
            ++logouts;
            if (t107::has_tag(f, 58)) {
                texts.push_back(t107::field(f, 58));
            } else {
                ++without_text;
            }
        } else if (type == "3") {
            ++rejects;
        }
        if (t107::has_tag(f, 1409)) ++with_1409;
    }
    EXPECT_EQ(logouts, 1U) << site << ": the Logouts written after the peer's Logout: " << wire;
    EXPECT_EQ(without_text, 0U) << site << ": a Logout without Text(58) was written: " << wire;
    EXPECT_EQ(texts, (std::vector<std::string>{std::string{text}}))
        << site << ": the Logouts' Text(58)";
    EXPECT_EQ(with_1409, 0U) << site << ": a frame carrying SessionStatus(1409): " << wire;
    EXPECT_EQ(rejects, 0U) << site << ": a Reject was written: " << wire;
}

TEST(TooLowPeerLogout107, Reply_OneTooLowLogoutNoPlainReplyNo1409) {
    // The 1409 reading's positive control: has_tag finds the tag at a field boundary and not
    // inside a longer tag number, so its "none" can read otherwise.
    EXPECT_TRUE(
        t107::has_tag("8=FIX.4.2\x01"
                      "35=5\x01"
                      "1409=0\x01",
                      1409));
    EXPECT_FALSE(
        t107::has_tag("8=FIX.4.2\x01"
                      "35=5\x01"
                      "11409=0\x01",
                      1409));
    for (auto const role : kRoles) {
        for (bool const knob : {true, false}) {
            SCOPED_TRACE(std::string{role_name(role)} + (knob ? ", knob on" : ", knob off"));
            auto const active = run_engine_too_low(role, knob, t107::logout_answer::accept);
            ASSERT_TRUE(active.setup) << active.why;
            EXPECT_EQ(t107::ending_name(active.got.end),
                      t107::ending_name(t107::ending::eof_at_once))
                << "Active: the peer's read did not end in EOF at once";
            expect_one_too_low_logout(active.wire, kTooLow53, "Active");
            auto const resend = awaiting_resend_reply(role, knob);
            ASSERT_TRUE(resend.setup) << resend.why;
            EXPECT_TRUE(resend.eof) << "AwaitingResend: the peer's read did not end in EOF at once";
            expect_one_too_low_logout(resend.wire, kTooLow21, "AwaitingResend");
        }
    }
}

// ════════════════════════════════════════════════════════════════════════════════════════
// User Story 3 (tasks.md T060, T062): one rule at the gap deadline and with fixpp's own ending
// wait armed (data-model E-1b, E-4, E-7; contract C-9.1, C-9.2).
//
// The gap-deadline route is t105::run_logout_at_gap_deadline's on Engine107: HeartBtInt 10 s,
// the peer's Heartbeat at 5 opens a gap from 2 (fixpp's ResendRequest), three Heartbeats above
// NextNumIn at half-HeartBtInt steps keep the peer alive, and one more step reaches the deadline
// (twice HeartBtInt from the ResendRequest). NextNumIn is 2 there. The armed routes are
// t105::drive_route's: the session's R-2 ending Logout is on the wire and its wait is armed (read
// through session_test_access::ending_wait_phase before the peer's Logout, the cell's positive
// control), then the peer's Logout.
// ════════════════════════════════════════════════════════════════════════════════════════

constexpr std::chrono::seconds kGapHeartBtInt{10};
// The deadline's Text(58) at NextNumIn 2, spelled out here.
constexpr std::string_view kDeadlineText2 = "ResendRequest unanswered, expecting MsgSeqNum 2";

[[nodiscard]] SessionConfig gap_cfg(Engine107& c, session_role role, bool knob) {
    auto cfg = c.cfg(role, knob);
    cfg.heartbeat_interval = kGapHeartBtInt;
    cfg.test_request_threshold = std::chrono::milliseconds{kGapHeartBtInt};
    return cfg;
}

// The frames fixpp wrote to the peer over the connection, each closed by its CheckSum(10): the
// next outbound number is one past them when no reset was made.
[[nodiscard]] seqnum_t frames_written(Engine107 const& c) {
    return static_cast<seqnum_t>(all_frames(c.rig.peer.received).size());
}

// Engine107, Active with gap_cfg, brought to the gap's deadline with the clock at it. Returns the
// peer's next number above NextNumIn, or 0 when the route missed.
[[nodiscard]] seqnum_t to_gap_deadline(Engine107& c) {
    auto const m = c.rig.peer.received.size();
    c.rig.peer.send(c.rig.heartbeat(5));
    if (!c.rig.run_until([&] { return pr::frames_of_type(c.wire_since(m), "2").size() == 1U; })) {
        return 0U;
    }
    seqnum_t seq = 6;
    for (int i = 0; i < 3; ++i) {
        // Staging (ci/mock-clock-staging-sweep.sh): KIND A, the gap deadline is read from the
        // clock by the next inbound frame's handler, with no waiter; a liveness sleep the
        // advance may wake is not the oracle.
        (void)t105::advance_and_drive(*c.rig.clock, c.rig.ioc, kGapHeartBtInt / 2, 256);
        if (!c.rig.deliver(c.rig.heartbeat(seq++))) return 0U;
    }
    // Staging (ci/mock-clock-staging-sweep.sh): KIND A, as the loop's advance above: the frame
    // after it reads the gap deadline from the clock.
    (void)t105::advance_and_drive(*c.rig.clock, c.rig.ioc, kGapHeartBtInt / 2, 256);
    return seq;
}

// What an Engine107 scene read for the peer's Logout sent now: the O5 readings, the callbacks
// after it, the wire after it, and the frames written over the connection at EOF.
struct StimulusRun {
    EngineRun run;
    seqnum_t frames_at_eof = 0;
};

[[nodiscard]] StimulusRun send_and_read(Engine107& c, std::string const& frame, const char* site) {
    StimulusRun o;
    o.run.setup = true;
    c.mark = c.rig.peer.received.size();
    std::size_t const cb_mark = c.app->order.size();
    int const fa_before = c.app->from_admin_count("5");
    int const lo_before = c.app->logouts;
    auto const ev = t107::mark_reset_events(*c.sess);
    o.run.in_before = c.next_in();
    o.run.store_before = c.store();
    c.rig.peer.send(frame);
    bool const eof = c.peer_eof_at_once(site, &o.run.got.R);
    o.run.got.ev = t107::reset_events_since(*c.sess, ev);
    o.run.wire = c.wire_since(c.mark);
    o.frames_at_eof = frames_written(c);
    o.run.after.assign(c.app->order.begin() + static_cast<std::ptrdiff_t>(cb_mark),
                       c.app->order.end());
    c.rig.stop();
    o.run.got.fA = c.app->from_admin_count("5") - fa_before;
    o.run.got.on_logout = c.app->logouts - lo_before;
    o.run.got.end = eof ? t107::ending::eof_at_once : t107::ending::stays_active;
    o.run.rejections_returned = c.app->logout_rejections_returned;
    read_w_rj(all_frames(o.run.wire), o.run.got);
    return o;
}

// The peer's Logout at the gap's deadline, which the callback builds from the peer's next number
// above NextNumIn.
[[nodiscard]] StimulusRun run_at_gap_deadline(
    session_role role, bool knob, t107::logout_answer answer,
    std::function<std::string(Engine107&, seqnum_t)> const& logout) {
    Engine107 c;
    c.app->on_logout = answer;
    seqnum_t seq = 0;
    if (c.start_active(gap_cfg(c, role, knob))) seq = to_gap_deadline(c);
    if (seq == 0U || !pr::frames_of_type(c.rig.peer.received, "5").empty()) {
        StimulusRun o;
        o.run.why = "setup: Active, the gap, then its deadline with no Logout written";
        c.rig.stop();
        return o;
    }
    return send_and_read(c, logout(c, seq), "AtTheGapDeadline");
}

[[nodiscard]] std::string logout_below(Engine107& c, seqnum_t /*seq*/) { return c.rig.msg("5", 1); }
[[nodiscard]] std::string logout_above(Engine107& c, seqnum_t seq) { return c.rig.msg("5", seq); }

// ── T060: the gap deadline (rows D8a, D8b; FR-008; C-9.1) ──────────────────────────────────

TEST(TooLowPeerLogout107, AtTheGapDeadline_DeadlineLogoutThenReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_at_gap_deadline(role, true, t107::logout_answer::accept, logout_below);
        ASSERT_TRUE(o.run.setup) << o.run.why;
        t107::expect_o5(o.run.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kDeadlineText2},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "AtTheGapDeadline");
    }
}

TEST(TooLowPeerLogout107, AboveAtTheGapDeadline_KnobOff_NumbersKept_EventOnce) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_at_gap_deadline(role, false, t107::logout_answer::accept, logout_above);
        ASSERT_TRUE(o.run.setup) << o.run.why;
        // NextNumIn 2 kept; NextNumOut one past every frame written, the deadline's Logout last.
        t107::expect_o5(o.run.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{o.frames_at_eof + 1U, 2U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kDeadlineText2},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "AboveAtTheGapDeadline KnobOff");
    }
}

TEST(TooLowPeerLogout107, AboveAtTheGapDeadline_OnLogoutBeforeReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_at_gap_deadline(role, true, t107::logout_answer::accept, logout_above);
        ASSERT_TRUE(o.run.setup) << o.run.why;
        t107::expect_o5(o.run.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kDeadlineText2},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "AboveAtTheGapDeadline OnLogout");
        // Inside onLogout: NextNumIn 2 and NextNumOut one past every frame written, the
        // deadline's Logout last (none is written after onLogout).
        bool saw_on_logout = false;
        for (auto const& e : o.run.after) {
            if (e.which != "onLogout") continue;
            saw_on_logout = true;
            EXPECT_EQ(e.store, (t107::StoreReading{{o.frames_at_eof + 1U, 2U}}))
                << "the store's numbers in onLogout";
        }
        EXPECT_TRUE(saw_on_logout) << "no onLogout after the peer's Logout";
    }
}

TEST(TooLowPeerLogout107,
     AboveAtTheGapDeadline_FromAdminRejects_RejectAfterTheDeadlineLogout_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        seqnum_t peer_seq = 0;
        auto const o = run_at_gap_deadline(role, true, t107::logout_answer::reject,
                                           [&peer_seq](Engine107& c, seqnum_t seq) {
                                               peer_seq = seq;
                                               return c.rig.msg("5", seq);
                                           });
        ASSERT_TRUE(o.run.setup) << o.run.why;
        EXPECT_EQ(o.run.rejections_returned, 1) << "fromAdmin did not return its rejection";
        // No reset: NextNumIn 2, NextNumOut one past every frame written, the Reject last.
        t107::expect_o5(o.run.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{o.frames_at_eof + 1U, 2U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kDeadlineText2},
                                 .Rj = 1,
                                 .rj_ref = std::to_string(peer_seq),
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "AboveAtTheGapDeadline FromAdminRejects");
        auto const lo = o.run.wire.find(
            "\x01"
            "35=5\x01");
        auto const rj = o.run.wire.find(
            "\x01"
            "35=3\x01");
        EXPECT_TRUE(lo != std::string::npos && rj != std::string::npos && lo < rj)
            << "the Reject is not after the deadline's Logout: " << o.run.wire;
    }
}

// Direct: DirectRig with a GateStore and the knob, its gap opened by a NewOrderSingle at
// NextNumIn + rgs::kGapWidth and its deadline reached on the Scene's mock clock (twice the
// Scene's HeartBtInt from the ResendRequest), the peer's Heartbeats above NextNumIn coming inside
// every HeartBtInt. "Closed at once" reads as the transport closed with the frame's handling
// returning success and the state Disconnected.
TEST(TooLowPeerLogout107Direct, AboveAtTheGapDeadline_Resets) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const st = std::make_shared<t105::gate_store_state>();
        t105::DirectRig d{role, [st](SessionConfig& c) {
                              c.reset_on_logout = true;
                              c.store_factory = std::make_shared<t105::GateStoreFactory>(st);
                          }};
        ASSERT_TRUE(d.to_active()) << "setup";
        seqnum_t const n = d.s.next_in();
        ASSERT_EQ(n, 2U) << "setup: NextNumIn";
        std::size_t const rec_rr = d.bw->recorded.size();
        (void)d.s.feed(d.s.order(n + rgs::kGapWidth));
        std::size_t rr = 0;
        for (std::size_t i = rec_rr; i < d.bw->recorded.size(); ++i) {
            if (d.bw->recorded[i].completed &&
                fixpp::test_support::extract_tag(d.bw->recorded[i].bytes, 35) == "2") {
                ++rr;
            }
        }
        ASSERT_EQ(rr, 1U) << "setup: no ResendRequest for the gap";
        ASSERT_TRUE(d.s.resend_outstanding()) << "setup: no resend outstanding";
        std::uint32_t seq = n + rgs::kGapWidth;
        std::chrono::nanoseconds const steps[] = {15s, 15s, 15s, rgs::kGapBound - 45s - 1ms};
        for (auto const step : steps) {
            d.pass(step);
            (void)d.s.feed(d.s.heartbeat(++seq));
            ASSERT_EQ(d.s.state(), fsm_state::Active) << "setup: the session left Active";
        }
        d.pass(1ms);
        std::size_t const rec_mark = d.bw->recorded.size();
        int const fa_before = d.app->from_admin_logouts;
        int const lo_before = d.app->logouts;
        auto const ev = t107::mark_reset_events(*d.s.session);
        auto const r = d.s.feed(d.s.frame("5", ++seq));
        d.s.drain();
        EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
        t107::O5 got;
        got.ev = t107::reset_events_since(*d.s.session, ev);
        got.R = gate_out_in(*st);
        std::vector<std::string> frames;
        for (std::size_t i = rec_mark; i < d.bw->recorded.size(); ++i) {
            if (d.bw->recorded[i].completed) frames.push_back(frame_text(d.bw->recorded[i].bytes));
        }
        read_w_rj(frames, got);
        got.fA = d.app->from_admin_logouts - fa_before;
        got.on_logout = d.app->logouts - lo_before;
        got.end = r.has_value() && d.closed() && d.s.state() == fsm_state::Disconnected
                      ? t107::ending::eof_at_once
                      : t107::ending::stays_active;
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kDeadlineText2},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "Direct AboveAtTheGapDeadline");
        (void)d.run(d.s.session->close(close_mode::terminal), "close");
    }
}

// ── T062: the armed wait (rows C1, C3, C4, C7; FR-009, FR-011; C-9.2, C-9.8) ──────────────

enum class armed_route : std::uint8_t { too_low, sending_time_reject, gap_deadline };

using ending_phase = session_test_access::ending_phase;

// Drives Engine107, Active, along r until the session's R-2 ending Logout is on the wire with
// its wait armed and the session Active. Returns the peer's next number by the route (contract
// C-2.2), or 0 with the reason in why when the route missed.
[[nodiscard]] seqnum_t to_armed_wait(Engine107& c, armed_route r, std::string& why) {
    std::size_t mark = 0;
    seqnum_t peer_next = 0;
    switch (r) {
        case armed_route::too_low:
            c.rig.peer.send(c.rig.heartbeat(2));
            if (!c.rig.run_until([&] { return c.next_in() == 3U; })) {
                why = "setup: the Heartbeat at 2 did not advance NextNumIn";
                return 0U;
            }
            mark = c.rig.peer.received.size();
            c.rig.peer.send(c.rig.heartbeat(2));
            peer_next = 2;  // the peer is behind: its next frames are below NextNumIn
            break;
        case armed_route::sending_time_reject:
            mark = c.rig.peer.received.size();
            c.rig.peer.send(
                pr::message(c.rig.begin_string, "0", 2, "TW", "ISLD", t105::kStaleSendingTime));
            peer_next = 3;  // the Reject consumed 2
            break;
        case armed_route::gap_deadline: {
            seqnum_t const seq = to_gap_deadline(c);
            if (seq == 0U) {
                why = "setup: the gap or its deadline";
                return 0U;
            }
            mark = c.rig.peer.received.size();
            c.rig.peer.send(c.rig.heartbeat(seq));
            peer_next = seq + 1U;  // the peer is ahead: its next frames are above NextNumIn
            break;
        }
    }
    if (!c.rig.run_until([&] { return pr::frames_of_type(c.wire_since(mark), "5").size() == 1U; },
                         std::chrono::seconds{3})) {
        why = "setup: no ending Logout; the peer read: " + c.wire_since(mark);
        return 0U;
    }
    (void)t105::drive_bounded(c.rig.ioc, 256);
    if (c.rig.state() != fsm_state::Active ||
        session_test_access::ending_wait_phase(*c.sess) != ending_phase::armed) {
        why = "setup: the session's ending Logout armed no wait";
        return 0U;
    }
    return peer_next;
}

// The armed route r on Engine107 with the knob on, then the peer's Logout, which the callback
// builds from the route's peer number.
[[nodiscard]] StimulusRun run_armed(session_role role, armed_route r, t107::logout_answer answer,
                                    std::function<std::string(Engine107&, seqnum_t)> const& logout,
                                    bool validate = true,
                                    std::function<void(Engine107&)> const& arm = {}) {
    Engine107 c;
    c.app->on_logout = answer;
    auto cfg = r == armed_route::gap_deadline ? gap_cfg(c, role, true) : c.cfg(role, true);
    if (r != armed_route::gap_deadline) {
        cfg.heartbeat_interval = std::chrono::seconds{30};
        cfg.test_request_threshold = std::chrono::milliseconds{std::chrono::seconds{30}};
    }
    cfg.validate_sequence_numbers = validate;
    std::string why = "setup: Active";
    seqnum_t peer_next = 0;
    if (c.start_active(std::move(cfg))) peer_next = to_armed_wait(c, r, why);
    if (peer_next == 0U) {
        StimulusRun o;
        o.run.why = why;
        c.rig.stop();
        return o;
    }
    if (arm) arm(c);
    return send_and_read(c, logout(c, peer_next), "Armed");
}

[[nodiscard]] std::string logout_at(Engine107& c, seqnum_t seq) { return c.rig.msg("5", seq); }

// The armed reading every cell below shares, R aside: no Logout written for the peer's, no
// Reject, EOF at once, onLogout and the event once, fromAdmin once.
[[nodiscard]] t107::O5 armed_reading(t107::StoreReading R) {
    return t107::O5{.R = R,
                    .fA = 1,
                    .W = t107::written::none,
                    .text = {},
                    .Rj = 0,
                    .rj_ref = {},
                    .end = t107::ending::eof_at_once,
                    .on_logout = 1,
                    .ev = 1};
}

TEST(TooLowPeerLogout107, Armed_TooLow_FromAdminAfterOwnLogout) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o =
            run_armed(role, armed_route::too_low, t107::logout_answer::accept, logout_at, true,
                      [](Engine107& c) {
                          c.app->own_logout_on_wire = [&c] {
                              return !pr::frames_of_type(c.rig.peer.received, "5").empty();
                          };
                      });
        ASSERT_TRUE(o.run.setup) << o.run.why;
        t107::expect_o5(o.run.got, armed_reading(t107::StoreReading{{1U, 1U}}), "Armed TooLow");
        std::vector<std::string> const want_names{"fromAdmin 5", "onLogout"};
        std::vector<std::string> names;
        for (auto const& e : o.run.after) names.push_back(e.which);
        EXPECT_EQ(names, want_names) << "the callbacks after the peer's Logout";
        if (names == want_names) {
            auto const& fa = o.run.after[0];
            EXPECT_TRUE(fa.own_logout_on_wire) << "fixpp's own Logout was not on the wire";
            // The Logon at 1 and the too-low Logout at 2; NextNumIn 3 after the Heartbeat at 2.
            EXPECT_EQ(fa.store, (t107::StoreReading{{3U, 3U}})) << "the store inside fromAdmin";
            EXPECT_EQ(o.run.after[1].store, (t107::StoreReading{{3U, 3U}}))
                << "the store inside onLogout: the reset ran before it";
        }
    }
}

TEST(Armed107, TooLow_FromAdminRejects_NoReject_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o =
            run_armed(role, armed_route::too_low, t107::logout_answer::reject, logout_at);
        ASSERT_TRUE(o.run.setup) << o.run.why;
        EXPECT_EQ(o.run.rejections_returned, 1) << "fromAdmin did not return its rejection";
        // No reset: the Logon at 1 and the too-low Logout at 2; NextNumIn 3.
        t107::expect_o5(o.run.got, armed_reading(t107::StoreReading{{3U, 3U}}),
                        "Armed TooLow FromAdminRejects");
    }
}

TEST(Armed107, AtNextNumIn_FromAdminRejects_NoReject_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_armed(role, armed_route::sending_time_reject,
                                 t107::logout_answer::reject, logout_at);
        ASSERT_TRUE(o.run.setup) << o.run.why;
        EXPECT_EQ(o.run.rejections_returned, 1) << "fromAdmin did not return its rejection";
        // No reset: the Logon at 1, the SendingTime Reject at 2 and the ending Logout at 3, so
        // NextNumOut 4; NextNumIn 3 after the Reject consumed 2, advanced by one by the peer's
        // Logout at 3.
        t107::expect_o5(o.run.got, armed_reading(t107::StoreReading{{4U, 4U}}),
                        "Armed AtNextNumIn FromAdminRejects");
    }
}

TEST(Armed107, Above_FromAdminOnce) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o =
            run_armed(role, armed_route::gap_deadline, t107::logout_answer::accept, logout_at);
        ASSERT_TRUE(o.run.setup) << o.run.why;
        t107::expect_o5(o.run.got, armed_reading(t107::StoreReading{{1U, 1U}}), "Armed Above");
    }
}

// Validation off: the SendingTime Reject's route arms the wait; then the peer's Logout below
// NextNumIn without 43=Y, above it without 43=Y, and above it with 43=Y and a valid
// OrigSendingTime(122).
TEST(Armed107, ValidationOff_FromAdminOnce) {
    struct Variant {
        const char* name;
        std::function<std::string(Engine107&, seqnum_t)> logout;
    };
    std::vector<Variant> const variants{
        {"below, no 43", [](Engine107& c, seqnum_t /*seq*/) { return c.rig.msg("5", 1); }},
        {"above, no 43", [](Engine107& c, seqnum_t seq) { return c.rig.msg("5", seq + 7U); }},
        {"above, 43=Y", [](Engine107& c, seqnum_t seq) {
             return c.rig.msg("5", seq + 7U,
                              "43=Y\x01"
                              "122=" +
                                  std::string{t105::kEarlyOrigSendingTime} + "\x01");
         }}};
    for (auto const role : kRoles) {
        for (auto const& v : variants) {
            SCOPED_TRACE(std::string{role_name(role)} + ", " + v.name);
            auto const o = run_armed(role, armed_route::sending_time_reject,
                                     t107::logout_answer::accept, v.logout, false);
            ASSERT_TRUE(o.run.setup) << o.run.why;
            t107::expect_o5(o.run.got, armed_reading(t107::StoreReading{{1U, 1U}}),
                            "Armed ValidationOff");
        }
    }
}

// Direct: a resend_gap Scene with a GateStore and App107 throwing, so on_inbound_frame's result
// is read. The too-low route arms the wait: the peer's Heartbeat at 2 twice.
TEST(TooLowPeerLogout107, Armed_TooLow_FromAdminThrows_AppCallbackThrew_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto app = std::make_shared<t107::App107>();
        app->on_logout = t107::logout_answer::throw_;
        auto const st = std::make_shared<t105::gate_store_state>();
        rgs::Scene s{rgs::Options{.role = role, .app = app}};
        s.cfg.reset_on_logout = true;
        s.cfg.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        ASSERT_TRUE(s.open_to_active()) << "setup: Active";
        (void)s.feed(s.heartbeat(2));
        ASSERT_EQ(s.next_in(), 3U) << "setup: NextNumIn";
        auto const route_mark = s.sent.size();
        (void)s.feed(s.heartbeat(2));
        ASSERT_EQ(s.count("5", route_mark), 1U)
            << "setup: the too-low Logout: " << s.written(route_mark);
        ASSERT_EQ(session_test_access::ending_wait_phase(*s.session), ending_phase::armed)
            << "setup: no wait armed";
        auto const mark = s.sent.size();
        int const lo_before = app->logouts;
        auto const ev = t107::mark_reset_events(*s.session);
        auto const r = s.feed(s.logout(2));
        t107::O5 got;
        got.ev = t107::reset_events_since(*s.session, ev);
        got.R = gate_out_in(*st);
        read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
        got.fA = app->from_admin_count("5");
        got.on_logout = app->logouts - lo_before;
        got.end = !r.has_value() && r.error() == fixpp::core::error::app_callback_threw &&
                          s.state() == fsm_state::Disconnected
                      ? t107::ending::app_callback_threw
                      : t107::ending::stays_active;
        // No reset: the Logon at 1 and the too-low Logout at 2; NextNumIn 3.
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 3U},
                                 .fA = 1,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::app_callback_threw,
                                 .on_logout = 1,
                                 .ev = 1},
                        "Armed FromAdminThrows");
    }
}

// SC-002's pair (C-2.4): one too-low Logout, with and without the wait armed, gives the same
// stored numbers and the same fromAdmin count at EOF; each half is also read against the values
// spelled out here.
TEST(TooLowPeerLogout107, ArmedAndUnarmed_SameNumbers) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const unarmed = run_engine_too_low(role, true, t107::logout_answer::accept);
        auto const armed =
            run_armed(role, armed_route::too_low, t107::logout_answer::accept, logout_at);
        ASSERT_TRUE(unarmed.setup) << unarmed.why;
        ASSERT_TRUE(armed.run.setup) << armed.run.why;
        EXPECT_EQ(armed.run.got.R, unarmed.got.R)
            << "R differs between the armed and unarmed routes";
        EXPECT_EQ(armed.run.got.fA, unarmed.got.fA)
            << "fA differs between the armed and unarmed routes";
        t107::expect_o5(unarmed.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kTooLow53},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "Unarmed");
        t107::expect_o5(armed.run.got, armed_reading(t107::StoreReading{{1U, 1U}}), "Armed");
    }
}
// ════════════════════════════════════════════════════════════════════════════════════════
// User Story 4 (part a), tasks.md T074 to T075c: the peer's Logout in LogoutSent (fixpp's
// close(graceful) awaiting it; data-model E-9, row A7) and in LogonSent (refusing fixpp's Logon;
// rows A2, A3), on the direct Rol104 rig with App107 as the engine's Application.
//
// LogoutSent: Active, the peer's Heartbeats at 2, 3 and 4 (NextNumIn 5), then close(graceful),
// whose Logout is numbered 2, so R before the peer's Logout is {3, 5}; a reset reads {1, 1}.
// onLogout fires once, at fixpp's own Active→LogoutSent edge, before the peer's Logout.
// "Phase 1 woken" is read on the wrapped logout_wait_wake (only the LogoutSent arm calls it) and
// as close() returning within a quarter of logout_disconnect_timeout_ms with the mock clock
// still: close_grace, the real-time timer that also ends phase 1, is armed for the whole of it.
//
// LogonSent: an initiator whose store is hydrated to NextNumIn 5 before open(), so its Logon is
// numbered 1 and R before the peer's Logout is {2, 5}; the session never logged on, so no
// onLogout. The session is not mTLS, so the identity is admitted (row A4 is T076's).
//
// End reads eof_at_once for the arm's own ending: Disconnected with the frame's handling
// returning success (and, in LogoutSent, phase 1 woken and close() returned); app_callback_threw
// for a throwing fromAdmin's. Neither arm writes a Logout or emits the sequence_numbers_reset
// event (data-model E-9), so every cell reads W none and ev 0.

constexpr std::uint32_t kColdGraceMs = 20000;
constexpr auto kColdWait = std::chrono::milliseconds{kColdGraceMs} / 4;

// A Logout from the peer, stamped now, whose MsgSeqNum(34) field holds seq_field, or is absent
// when seq_field is empty, with extra after the header fields.
[[nodiscard]] std::vector<std::byte> cold_logout(rgs::Scene const& s, std::string_view seq_field,
                                                 std::string_view extra = {}) {
    std::string body = "35=5\x01";
    if (!seq_field.empty()) body += "34=" + std::string{seq_field} + "\x01";
    body +=
        "49=TW\x01"
        "52=" +
        s.sending_time() +
        "\x01"
        "56=ISLD\x01";
    body += std::string{extra};
    std::string full =
        "8=FIX.4.2\x01"
        "9=" +
        std::to_string(body.size()) + "\x01" + body;
    unsigned int cs = 0;
    for (unsigned char const ch : full) cs += ch;
    std::array<char, 8> csbuf{};
    std::snprintf(csbuf.data(), csbuf.size(), "%03u", cs & 0xFFU);
    full += "10=" + std::string(csbuf.data()) + "\x01";
    std::vector<std::byte> out;
    out.reserve(full.size());
    for (char const ch : full) out.push_back(static_cast<std::byte>(ch));
    return out;
}

using ColdFrame = std::function<std::vector<std::byte>(rgs::Scene const&)>;

// MsgSeqNum(34) 0, absent and not numeric: the class that gets neither fromAdmin nor the reset
// (data-model E-8).
struct InvalidSeq {
    std::string_view name;
    std::string_view field;
};
constexpr std::array<InvalidSeq, 3> kInvalidSeqs{{
    {"34=0", "0"},
    {"34 missing", ""},
    {"34 unparseable", "abc"},
}};

// OrigSendingTime(122) on a 43=Y Logout at or above NextNumIn: missing, unparseable and later
// than SendingTime(52). Neither cold arm reads it (ruling R15(1), claim-ok: a ruling id).
enum class orig_time : std::uint8_t { missing, unparseable, later_than_52 };
constexpr std::array<orig_time, 3> kBadOrigTimes{orig_time::missing, orig_time::unparseable,
                                                 orig_time::later_than_52};
[[nodiscard]] std::string_view orig_time_name(orig_time t) {
    switch (t) {
        case orig_time::missing:
            return "122 missing";
        case orig_time::unparseable:
            return "122 unparseable";
        case orig_time::later_than_52:
            return "122 later than 52";
    }
    return "?";
}
[[nodiscard]] ColdFrame poss_dup_bad_122(std::uint32_t seq, orig_time t) {
    return [seq, t](rgs::Scene const& s) {
        std::string extra = "43=Y\x01";
        if (t == orig_time::unparseable) extra += "122=NOT-A-TIME\x01";
        if (t == orig_time::later_than_52) {
            extra += "122=" + s.sending_time(std::chrono::seconds{60}) + "\x01";
        }
        return cold_logout(s, std::to_string(seq), extra);
    };
}
[[nodiscard]] ColdFrame plain_logout(std::uint32_t seq) {
    return [seq](rgs::Scene const& s) { return cold_logout(s, std::to_string(seq)); };
}
[[nodiscard]] ColdFrame poss_dup_logout(std::uint32_t seq) {
    return [seq](rgs::Scene const& s) { return cold_logout(s, std::to_string(seq), "43=Y\x01"); };
}
[[nodiscard]] ColdFrame invalid_seq_logout(std::string_view field) {
    return [field](rgs::Scene const& s) { return cold_logout(s, field); };
}

// The Rol104 rig with App107 installed in its Scene's engine, so the cells read the callback
// order and the state at each callback. The wake counter is declared before the rig, so the
// wrapper the session holds cannot outlive it.
struct Cold107 {
    int woken = 0;
    std::shared_ptr<t107::App107> app = std::make_shared<t107::App107>();
    t104::Rol104 r;

    Cold107(session_role role, bool knob, t107::logout_answer answer,
            std::shared_ptr<fixpp::session::MemoryStore> inner = nullptr)
        : r{t104::Opts104{
              .role = role, .reset_on_logout = knob, .logout_timeout_ms = kColdGraceMs}} {
        if (inner) r.factory->log->inner = std::move(inner);
        app->on_logout = answer;
        app->read_state = [this] { return r.s.session->state(); };
        r.s.engine.application = app;
        r.s.session = std::make_unique<fixpp::session::Session>(r.s.engine, r.s.cfg);
        r.app->session = r.s.session.get();
    }
    Cold107(Cold107 const&) = delete;
    Cold107& operator=(Cold107 const&) = delete;

    [[nodiscard]] t107::StoreReading store() {
        return out_in(r.store_numbers(t104::store_kind::hooked));
    }
};

// What one cold-arm cell read for the peer's Logout.
struct ColdRun {
    bool setup = false;
    std::string why;
    t107::O5 got;
    t107::StoreReading R_before;
    std::optional<fixpp::core::expected_t<void>> res;  // on_inbound_frame's result
    int woken = 0;                                     // calls of the wrapped wake (LogoutSent)
    bool close_returned = false;                       // LogoutSent only
    int on_logout_before = 0;                          // onLogout calls before the frame
    int rejections_returned = 0;
    std::vector<t107::CallbackEntry> after;  // the callbacks after the mark
    std::size_t reset_tos = 0;
    std::optional<fsm_state> state_at_reset;
    seqnum_t next_in_after = 0;
    std::size_t inbound_persists_before = 0;  // "in+1" writes before the mark (the known positive)
    std::size_t inbound_persists = 0;         // "in+1" writes after the mark
    std::optional<fsm_state> state_after;     // the state once the frame was handled
    bool authz_failed = false;                // the mTLS gate's event (LogonSent)
};

[[nodiscard]] std::size_t in_plus_one(t104::StoreLog const& log, std::size_t from, std::size_t to) {
    std::size_t n = 0;
    for (std::size_t i = from; i < to && i < log.writes.size(); ++i) {
        n += static_cast<std::size_t>(log.writes[i].op == "in+1");
    }
    return n;
}

// Feeds the frame and reads the cell's observables; the caller has set up the arm.
void feed_cold(Cold107& c, ColdFrame const& frame, ColdRun& o) {
    auto& s = c.r.s;
    o.R_before = c.store();
    o.on_logout_before = c.app->logouts;
    std::size_t const mark = s.sent.size();
    std::size_t const cb_mark = c.app->order.size();
    std::size_t const write_mark = c.r.log().writes.size();
    int const fa_before = c.app->from_admin_count("5");
    auto const ev = t107::mark_reset_events(*s.session);
    o.res = s.feed(frame(s));
    o.got.ev = t107::reset_events_since(*s.session, ev);
    o.got.fA = c.app->from_admin_count("5") - fa_before;
    o.rejections_returned = c.app->logout_rejections_returned;
    o.after.assign(c.app->order.begin() + static_cast<std::ptrdiff_t>(cb_mark), c.app->order.end());
    read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, o.got);
    auto const resets = c.r.reset_tos();
    o.reset_tos = resets.size();
    if (!resets.empty() && resets.front().reading) o.state_at_reset = resets.front().reading->state;
    o.next_in_after = s.next_in();
    o.inbound_persists_before = in_plus_one(c.r.log(), 0, write_mark);
    o.inbound_persists = in_plus_one(c.r.log(), write_mark, c.r.log().writes.size());
}

// The End reading from the frame's result and the state (and in LogoutSent the wake and close()).
[[nodiscard]] t107::ending cold_end(ColdRun const& o, fsm_state state, bool logout_sent) {
    if (state != fsm_state::Disconnected || !o.res) return t107::ending::stays_active;
    if (!o.res->has_value()) {
        return o.res->error() == fixpp::core::error::app_callback_threw
                   ? t107::ending::app_callback_threw
                   : t107::ending::stays_active;
    }
    if (logout_sent && !(o.woken == 1 && o.close_returned)) return t107::ending::stays_active;
    return t107::ending::eof_at_once;
}

// LogoutSent: Active at NextNumIn 5, close(graceful), its Logout sent and phase 1 waiting, then
// the peer's Logout.
[[nodiscard]] ColdRun run_logout_sent(session_role role, bool knob, t107::logout_answer answer,
                                      ColdFrame const& frame) {
    Cold107 c{role, knob, answer};
    ColdRun o;
    auto& s = c.r.s;
    if (!s.open_to_active()) {
        o.why = "setup: Active";
        return o;
    }
    for (std::uint32_t q = 2; q <= 4; ++q) (void)s.feed(s.heartbeat(q));
    if (s.next_in() != 5U) {
        o.why = "setup: NextNumIn 5";
        return o;
    }
    std::size_t const close_mark = s.sent.size();
    c.r.spawn_close(close_mode::graceful);
    auto const phase1_waits = [&] {
        return s.state() == fsm_state::LogoutSent && s.count("5", close_mark) == 1U &&
               static_cast<bool>(session_test_access::logout_wait_wake(*s.session));
    };
    bool const waiting = s.pump_until(phase1_waits, kColdWait);
    if (!waiting) {
        o.why = "setup: phase 1's Logout was not sent, or its wait not armed";
        (void)c.r.close_returned_within(t104::kReleaseBudget);
        return o;
    }
    auto& wake = session_test_access::logout_wait_wake(*s.session);
    wake = [orig = wake, w = &c.woken] {
        ++*w;
        orig();
    };
    feed_cold(c, frame, o);
    o.close_returned = s.pump_until([&] { return c.r.close_run.done; }, kColdWait);
    o.woken = c.woken;
    o.got.on_logout = c.app->logouts;
    o.state_after = s.state();
    o.got.end = cold_end(o, s.state(), true);
    o.got.R = c.store();
    o.setup = true;
    if (!o.close_returned) (void)c.r.close_returned_within(t104::kReleaseBudget);
    return o;
}

// The inbound store hydrated to NextNumIn n before open().
[[nodiscard]] std::shared_ptr<fixpp::session::MemoryStore> hydrated_inbound(seqnum_t n) {
    auto st = std::make_shared<fixpp::session::MemoryStore>(
        fixpp::session::MemoryStore::Config{.policy = fixpp::session::capacity_policy::unbounded});
    fixpp::session::memory_store_test_access::set_counter(*st, fixpp::session::direction_t::inbound,
                                                          n);
    return st;
}

// LogonSent: an initiator hydrated to NextNumIn 5, open() (its Logon sent), then the peer's
// Logout.
// shape, when set, runs before open() (a config change that rebuilds the session).
[[nodiscard]] ColdRun run_logon_sent(bool knob, t107::logout_answer answer, ColdFrame const& frame,
                                     std::function<void(Cold107&)> const& shape = {}) {
    Cold107 c{session_role::initiator, knob, answer, hydrated_inbound(5U)};
    ColdRun o;
    auto& s = c.r.s;
    if (shape) shape(c);
    auto open_fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                   s.session->open(), asio::use_future);
    if (!s.pump_until([&] { return rgs::Scene::ready(open_fut); }) || !open_fut.get().has_value()) {
        o.why = "setup: open()";
        return o;
    }
    if (s.state() != fsm_state::LogonSent || s.next_in() != 5U) {
        o.why = "setup: LogonSent at NextNumIn 5";
        return o;
    }
    feed_cold(c, frame, o);
    o.got.on_logout = c.app->logouts;
    o.state_after = s.state();
    o.authz_failed = t104::compid_authorization_failed(*s.session);
    o.got.end = cold_end(o, s.state(), false);
    o.got.R = c.store();
    o.setup = true;
    return o;
}

[[nodiscard]] t107::StoreReading numbers(seqnum_t out, seqnum_t in) {
    return std::pair<seqnum_t, seqnum_t>{out, in};
}

// The readings every LogoutSent cell takes beside its O5: phase 1 woken once and close()
// returned, onLogout fired before the peer's Logout, and no inbound persist for it.
void expect_logout_sent_ending(ColdRun const& o) {
    EXPECT_EQ(o.woken, 1) << "End: phase 1's wait was not woken once by the arm";
    EXPECT_TRUE(o.close_returned) << "End: close() did not return with the mock clock still";
    EXPECT_EQ(o.on_logout_before, 1)
        << "onLogout did not fire once at fixpp's own Active to LogoutSent edge";
    EXPECT_EQ(o.R_before, numbers(3U, 5U)) << "setup: R before the peer's Logout";
    EXPECT_GT(o.inbound_persists_before, 0U)
        << "setup: no in+1 write before the mark, so the next reading cannot see one";
    EXPECT_EQ(o.inbound_persists, 0U) << "NextNumIn advanced: an in+1 write for the peer's Logout";
}

void expect_logon_sent_ending(ColdRun const& o) {
    EXPECT_EQ(o.R_before, numbers(2U, 5U)) << "setup: R before the peer's Logout";
    EXPECT_EQ(o.inbound_persists, 0U) << "NextNumIn advanced: an in+1 write for the peer's Logout";
}

// ── T074: LogoutSent, the peer's Logout confirming close(graceful) (row A7; C-9.4) ────────

TEST(LogoutSent107, FromAdminOnce_ThenDisconnected_ThenReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_logout_sent(role, true, t107::logout_answer::accept, plain_logout(5));
        ASSERT_TRUE(o.setup) << o.why;
        expect_logout_sent_ending(o);
        EXPECT_EQ(o.after.size(), 1U) << "the callbacks after the peer's Logout";
        if (!o.after.empty()) {
            EXPECT_EQ(o.after.front().which, "fromAdmin 5");
            EXPECT_EQ(o.after.front().state, std::optional<fsm_state>{fsm_state::LogoutSent})
                << "fromAdmin did not run before Disconnected";
        }
        EXPECT_EQ(o.reset_tos, 1U) << "reset_to calls";
        EXPECT_EQ(o.state_at_reset, std::optional<fsm_state>{fsm_state::Disconnected})
            << "the reset did not follow Disconnected";
        t107::expect_o5(o.got,
                        t107::O5{.R = numbers(1U, 1U),
                                 .fA = 1,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 0},
                        "LogoutSent accept");
    }
}

TEST(LogoutSent107, FromAdminRejects_NoReject_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_logout_sent(role, true, t107::logout_answer::reject, plain_logout(5));
        ASSERT_TRUE(o.setup) << o.why;
        expect_logout_sent_ending(o);
        EXPECT_EQ(o.rejections_returned, 1) << "fromAdmin did not return its rejection";
        EXPECT_EQ(o.reset_tos, 0U) << "reset_to calls";
        EXPECT_EQ(o.next_in_after, 5U) << "NextNumIn moved";
        t107::expect_o5(o.got,
                        t107::O5{.R = numbers(3U, 5U),
                                 .fA = 1,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 0},
                        "LogoutSent reject");
    }
}

TEST(LogoutSent107, FromAdminThrows_AppCallbackThrew_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_logout_sent(role, true, t107::logout_answer::throw_, plain_logout(5));
        ASSERT_TRUE(o.setup) << o.why;
        expect_logout_sent_ending(o);
        EXPECT_EQ(o.reset_tos, 0U) << "reset_to calls";
        EXPECT_EQ(o.next_in_after, 5U) << "NextNumIn moved";
        t107::expect_o5(o.got,
                        t107::O5{.R = numbers(3U, 5U),
                                 .fA = 1,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::app_callback_threw,
                                 .on_logout = 1,
                                 .ev = 0},
                        "LogoutSent throw");
    }
}

// ── T075: LogonSent, the peer's Logout refusing fixpp's Logon (rows A2, A3; C-9.5) ────────

void expect_logon_sent_accept(bool knob) {
    auto const o = run_logon_sent(knob, t107::logout_answer::accept, plain_logout(5));
    ASSERT_TRUE(o.setup) << o.why;
    expect_logon_sent_ending(o);
    EXPECT_EQ(o.after.size(), 1U) << "the callbacks after the peer's Logout";
    if (!o.after.empty()) {
        EXPECT_EQ(o.after.front().which, "fromAdmin 5");
        EXPECT_EQ(o.after.front().state, std::optional<fsm_state>{fsm_state::LogonSent})
            << "fromAdmin did not run before Disconnected";
    }
    EXPECT_EQ(o.reset_tos, knob ? 1U : 0U) << "reset_to calls";
    if (knob) {
        EXPECT_EQ(o.state_at_reset, std::optional<fsm_state>{fsm_state::Disconnected})
            << "the reset did not follow Disconnected";
    } else {
        EXPECT_EQ(o.next_in_after, 5U) << "NextNumIn moved";
    }
    t107::expect_o5(o.got,
                    t107::O5{.R = knob ? numbers(1U, 1U) : numbers(2U, 5U),
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 0,
                             .ev = 0},
                    knob ? "LogonSent knob on" : "LogonSent knob off");
}

TEST(LogonSent107, KnobOn_FromAdminOnce_ThenReset) { expect_logon_sent_accept(true); }

TEST(LogonSent107, KnobOff_FromAdminOnce_NoReset) { expect_logon_sent_accept(false); }

TEST(LogonSent107, FromAdminRejects_NoReject_NoReset) {
    auto const o = run_logon_sent(true, t107::logout_answer::reject, plain_logout(5));
    ASSERT_TRUE(o.setup) << o.why;
    expect_logon_sent_ending(o);
    EXPECT_EQ(o.rejections_returned, 1) << "fromAdmin did not return its rejection";
    EXPECT_EQ(o.reset_tos, 0U) << "reset_to calls";
    EXPECT_EQ(o.next_in_after, 5U) << "NextNumIn moved";
    t107::expect_o5(o.got,
                    t107::O5{.R = numbers(2U, 5U),
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 0,
                             .ev = 0},
                    "LogonSent reject");
}

TEST(LogonSent107, FromAdminThrows_AppCallbackThrew_NoReset) {
    auto const o = run_logon_sent(true, t107::logout_answer::throw_, plain_logout(5));
    ASSERT_TRUE(o.setup) << o.why;
    expect_logon_sent_ending(o);
    EXPECT_EQ(o.reset_tos, 0U) << "reset_to calls";
    EXPECT_EQ(o.next_in_after, 5U) << "NextNumIn moved";
    t107::expect_o5(o.got,
                    t107::O5{.R = numbers(2U, 5U),
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::app_callback_threw,
                             .on_logout = 0,
                             .ev = 0},
                    "LogonSent throw");
}

// ── T075a: the frame classes in LogoutSent (row A7; C-9.4, C-9.7; ruling R13, claim-ok: a
// ruling id). Knob on. The frame ends the wait whatever its class. ──────────────────────

TEST(LogoutSent107, MsgSeqNumZero_WaitEnds_NoFromAdmin_NoReset) {
    for (auto const role : kRoles) {
        for (auto const& v : kInvalidSeqs) {
            SCOPED_TRACE(std::string{role_name(role)} + "/" + std::string{v.name});
            auto const o = run_logout_sent(role, true, t107::logout_answer::accept,
                                           invalid_seq_logout(v.field));
            ASSERT_TRUE(o.setup) << o.why;
            expect_logout_sent_ending(o);
            EXPECT_EQ(o.reset_tos, 0U) << "reset_to calls";
            EXPECT_EQ(o.next_in_after, 5U) << "NextNumIn moved";
            t107::expect_o5(o.got,
                            t107::O5{.R = numbers(3U, 5U),
                                     .fA = 0,
                                     .W = t107::written::none,
                                     .text = {},
                                     .Rj = 0,
                                     .rj_ref = {},
                                     .end = t107::ending::eof_at_once,
                                     .on_logout = 1,
                                     .ev = 0},
                            v.name);
        }
    }
}

// [guard: M44] 43=Y at 3, below NextNumIn 5, no OrigSendingTime(122): stage 1 does not run in
// LogoutSent, so the class is "43=Y below NextNumIn" (data-model E-8).
TEST(LogoutSent107, PossDupBelowNextNumIn_WaitEnds_NoFromAdmin_Reset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_logout_sent(role, true, t107::logout_answer::accept, poss_dup_logout(3));
        ASSERT_TRUE(o.setup) << o.why;
        expect_logout_sent_ending(o);
        EXPECT_EQ(o.reset_tos, 1U) << "reset_to calls";
        t107::expect_o5(o.got,
                        t107::O5{.R = numbers(1U, 1U),
                                 .fA = 0,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 0},
                        "LogoutSent 43=Y below");
    }
}

// ── T075b: the frame classes in LogonSent (rows A2, A3; C-9.5, C-9.7; ruling R13, claim-ok: a
// ruling id). ───────────────────────────────────────────────────────────────────────────

void expect_logon_sent_class(bool knob, ColdFrame const& frame, bool resets,
                             std::string_view site) {
    auto const o = run_logon_sent(knob, t107::logout_answer::accept, frame);
    ASSERT_TRUE(o.setup) << o.why;
    expect_logon_sent_ending(o);
    EXPECT_EQ(o.reset_tos, resets ? 1U : 0U) << "reset_to calls";
    if (!resets) {
        EXPECT_EQ(o.next_in_after, 5U) << "NextNumIn moved";
    }
    t107::expect_o5(o.got,
                    t107::O5{.R = resets ? numbers(1U, 1U) : numbers(2U, 5U),
                             .fA = 0,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 0,
                             .ev = 0},
                    site);
}

TEST(LogonSent107, KnobOn_MsgSeqNumZero_NoFromAdmin_NoReset) {
    for (auto const& v : kInvalidSeqs) {
        SCOPED_TRACE(v.name);
        expect_logon_sent_class(true, invalid_seq_logout(v.field), false, v.name);
    }
}

// [guard: M44]
TEST(LogonSent107, KnobOff_MsgSeqNumZero_NoFromAdmin_NoReset) {
    for (auto const& v : kInvalidSeqs) {
        SCOPED_TRACE(v.name);
        expect_logon_sent_class(false, invalid_seq_logout(v.field), false, v.name);
    }
}

// [guard: M44] 43=Y at 2, below the hydrated NextNumIn 5 (with a fresh store "below NextNumIn"
// could only be 34 = 0, the other class).
TEST(LogonSent107, KnobOn_PossDupBelowNextNumIn_NoFromAdmin_Reset) {
    expect_logon_sent_class(true, poss_dup_logout(2), true, "LogonSent knob on, 43=Y below");
}

// [guard: M44]
TEST(LogonSent107, KnobOff_PossDupBelowNextNumIn_NoFromAdmin_NoReset) {
    expect_logon_sent_class(false, poss_dup_logout(2), false, "LogonSent knob off, 43=Y below");
}

// ── T075c: ruling R15(1)'s asymmetry (claim-ok: a ruling id; rows A2, A3, A7; C-9.4, C-9.5,
// C-9.7): neither cold arm runs stage 1, so a 43=Y Logout at or above NextNumIn is a readable
// Logout whatever its OrigSendingTime(122). The frame is at 5, NextNumIn. ─────────────────

TEST(LogoutSent107, PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_Reset) {
    for (auto const role : kRoles) {
        for (auto const t : kBadOrigTimes) {
            for (bool const knob : {true, false}) {
                SCOPED_TRACE(std::string{role_name(role)} + "/" + std::string{orig_time_name(t)} +
                             (knob ? "/knob on" : "/knob off"));
                auto const o = run_logout_sent(role, knob, t107::logout_answer::accept,
                                               poss_dup_bad_122(5, t));
                ASSERT_TRUE(o.setup) << o.why;
                expect_logout_sent_ending(o);
                EXPECT_EQ(o.reset_tos, knob ? 1U : 0U) << "reset_to calls";
                if (!knob) {
                    EXPECT_EQ(o.next_in_after, 5U) << "NextNumIn moved";
                }
                t107::expect_o5(o.got,
                                t107::O5{.R = knob ? numbers(1U, 1U) : numbers(3U, 5U),
                                         .fA = 1,
                                         .W = t107::written::none,
                                         .text = {},
                                         .Rj = 0,
                                         .rj_ref = {},
                                         .end = t107::ending::eof_at_once,
                                         .on_logout = 1,
                                         .ev = 0},
                                orig_time_name(t));
            }
        }
    }
}

void expect_logon_sent_bad_122(bool knob) {
    for (auto const t : kBadOrigTimes) {
        SCOPED_TRACE(orig_time_name(t));
        auto const o = run_logon_sent(knob, t107::logout_answer::accept, poss_dup_bad_122(5, t));
        ASSERT_TRUE(o.setup) << o.why;
        expect_logon_sent_ending(o);
        EXPECT_EQ(o.reset_tos, knob ? 1U : 0U) << "reset_to calls";
        if (!knob) {
            EXPECT_EQ(o.next_in_after, 5U) << "NextNumIn moved";
        }
        t107::expect_o5(o.got,
                        t107::O5{.R = knob ? numbers(1U, 1U) : numbers(2U, 5U),
                                 .fA = 1,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 0,
                                 .ev = 0},
                        orig_time_name(t));
    }
}

TEST(LogonSent107, KnobOn_PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_Reset) {
    expect_logon_sent_bad_122(true);
}

TEST(LogonSent107, KnobOff_PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_NoReset) {
    expect_logon_sent_bad_122(false);
}

// ════════════════════════════════════════════════════════════════════════════════════════
// User Story 4 (part b), tasks.md T087, T089, T091a, on Engine107: the frame classes of data-model
// E-8 and contract C-9.7 (ruling R7, P-1 to P-3, claim-ok: ruling ids).
//
// The Arm-D Logout (row D4): PossDupFlag(43)=Y with an OrigSendingTime(122) later than its
// SendingTime(52), which stage 1 refuses with a Reject (371=122, 373=10) and a Logout. The
// PossDup Logout at the gap deadline (row D8d): 43=Y with a valid 122 below NextNumIn. The rows
// outside the class (A6, D2, D6, D7) end nothing: each reads fA 0, ev 0 and no reset.
// ════════════════════════════════════════════════════════════════════════════════════════

[[nodiscard]] std::string poss_dup_late_122() {
    return "43=Y\x01"
           "122=" +
           std::string{t105::kLateOrigSendingTime} + "\x01";
}
[[nodiscard]] std::string poss_dup_valid_122() {
    return "43=Y\x01"
           "122=" +
           std::string{t105::kEarlyOrigSendingTime} + "\x01";
}

// 122 on a 43=Y Logout that stage 1 refuses: missing (373=1, Arm C), unparseable (373=6: 108 FR-017
// supersedes 021 RC#1's 1; 108 data-model E-8).
struct Refused122 {
    std::string_view name;
    std::string_view extra;
    std::string_view reason;
};
constexpr std::array<Refused122, 2> kRefused122s{{
    {"122 missing", "43=Y\x01", "1"},
    {"122 unparseable",
     "43=Y\x01"
     "122=NOT-A-TIME\x01",
     "6"},
}};

// The MsgType(35) of each frame in wire, in order, each followed by ';'; and the first Reject.
struct WireTypes {
    std::string types;
    std::string reject;
};
[[nodiscard]] WireTypes wire_types(std::string_view wire) {
    WireTypes w;
    for (auto const& f : all_frames(wire)) {
        std::string const type = t107::field(f, 35);
        w.types += type + ";";
        if (type == "3" && w.reject.empty()) w.reject = f;
    }
    return w;
}

// Engine107, Active, with its gap opened: the peer's Heartbeat at 5 draws fixpp's ResendRequest
// for 2 onwards, so NextNumIn is 2 and a resend is outstanding; the clock does not move, so the
// gap's deadline is not met.
[[nodiscard]] bool open_gap_at_two(Engine107& c) {
    auto const m = c.rig.peer.received.size();
    c.rig.peer.send(c.rig.heartbeat(5));
    return c.rig.run_until([&] { return pr::frames_of_type(c.wire_since(m), "2").size() == 1U; }) &&
           c.next_in() == 2U && session_test_access::resend_outstanding(*c.sess);
}

// The Arm-D reading every cell below shares: the Reject (371=122, 373=10) naming seq, then the
// plain Logout; the event before onLogout, which reads the pre-reset numbers; then the reset;
// no fromAdmin; EOF at once.
void expect_arm_d(StimulusRun const& o, seqnum_t seq, std::size_t events_at_mark,
                  t107::StoreReading at_on_logout, std::string_view site) {
    t107::expect_o5(o.run.got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 0,
                             .W = t107::written::plain,
                             .text = {},
                             .Rj = 1,
                             .rj_ref = std::to_string(seq),
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 1},
                    site);
    auto const w = wire_types(o.run.wire);
    EXPECT_EQ(w.types, "3;5;") << site << ": the Reject, then the Logout";
    EXPECT_EQ(t107::field(w.reject, 371), "122") << site << ": the Reject's RefTagID(371)";
    EXPECT_EQ(t107::field(w.reject, 373), "10")
        << site << ": the Reject's SessionRejectReason(373)";
    std::vector<std::string> names;
    for (auto const& e : o.run.after) names.push_back(e.which);
    EXPECT_EQ(names, (std::vector<std::string>{"onLogout"}))
        << site << ": the callbacks after the peer's Logout";
    if (names.size() == 1U) {
        EXPECT_EQ(o.run.after[0].store, at_on_logout)
            << site << ": the store inside onLogout: the reset ran before it, or a number moved";
        EXPECT_EQ(o.run.after[0].events, std::optional<std::size_t>{events_at_mark + 1U})
            << site << ": the sequence_numbers_reset event did not precede onLogout";
    }
}

// ── T087: the Arm-D Logout (row D4; P-3) ──────────────────────────────────────────────────

// At NextNumIn 5 the Reject consumes 5; below it, at 3, nothing is consumed. The Logon at 1, the
// Reject at 2 and the Logout at 3 bring NextNumOut to 4 inside onLogout.
TEST(ArmD107, KnobOn_RejectLogoutThenReset_NoFromAdmin) {
    struct Variant {
        std::string_view name;
        seqnum_t seq;
        t107::StoreReading at_on_logout;
    };
    std::array<Variant, 2> const variants{{
        {"at NextNumIn", 5U, t107::StoreReading{{4U, 6U}}},
        {"below NextNumIn", 3U, t107::StoreReading{{4U, 5U}}},
    }};
    for (auto const role : kRoles) {
        for (auto const& v : variants) {
            SCOPED_TRACE(std::string{role_name(role)} + ", " + std::string{v.name});
            Engine107 c;
            bool const up = c.start_at_five(c.cfg(role, true));
            if (!up) c.rig.stop();
            ASSERT_TRUE(up) << "setup: Active with NextNumIn 5";
            std::size_t const events_at_mark = t107::reset_events(*c.sess);
            auto const o = send_and_read(c, c.rig.msg("5", v.seq, poss_dup_late_122()), "ArmD107");
            expect_arm_d(o, v.seq, events_at_mark, v.at_on_logout, "ArmD107");
        }
    }
}

// Validation on, a resend outstanding before its deadline: the too-high arm is skipped, so stage
// 1 refuses the frame above NextNumIn and Arm D ends the session. NextNumIn 2; the Logon at 1,
// the ResendRequest at 2, the Reject at 3 and the Logout at 4 bring NextNumOut to 5 inside
// onLogout.
TEST(ArmD107, AboveNextNumIn_ResendOutstanding_RejectLogoutReset_NoFromAdmin) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        Engine107 c;
        bool const up = c.start_active(gap_cfg(c, role, true)) && open_gap_at_two(c);
        if (!up) c.rig.stop();
        ASSERT_TRUE(up) << "setup: Active, then the gap with a resend outstanding";
        std::size_t const events_at_mark = t107::reset_events(*c.sess);
        auto const o = send_and_read(c, c.rig.msg("5", 6, poss_dup_late_122()), "ArmD107Above");
        expect_arm_d(o, 6U, events_at_mark, t107::StoreReading{{5U, 2U}}, "ArmD107 above");
    }
}

// ── T089: the PossDup Logout below NextNumIn at the gap deadline (row D8d; P-2) ─────────────

TEST(Deadline107, PossDupBelow_ResetsNoFromAdmin) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_at_gap_deadline(
            role, true, t107::logout_answer::accept,
            [](Engine107& c, seqnum_t /*seq*/) { return c.rig.msg("5", 1, poss_dup_valid_122()); });
        ASSERT_TRUE(o.run.setup) << o.run.why;
        t107::expect_o5(o.run.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 0,
                                 .W = t107::written::text,
                                 .text = std::string{kDeadlineText2},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "Deadline PossDupBelow");
        std::vector<std::string> names;
        for (auto const& e : o.run.after) names.push_back(e.which);
        EXPECT_EQ(names, (std::vector<std::string>{"onLogout"}))
            << "the callbacks after the peer's Logout";
    }
}

// ── T094a: the PossDup Logout above NextNumIn at the gap deadline (row D8b's 43=Y half) ──────
// (ruling R34 (1), claim-ok: a ruling id)

// A PossDupFlag(43)=Y Logout whose OrigSendingTime(122) stage 1 validates reaches the deadline
// as row D8b's frame: data-model E-8 row 1 gives it fromAdmin.
TEST(Deadline107, PossDupAbove_ValidOrigSendingTime_FromAdminResets) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const o = run_at_gap_deadline(
            role, true, t107::logout_answer::accept,
            [](Engine107& c, seqnum_t seq) { return c.rig.msg("5", seq, poss_dup_valid_122()); });
        ASSERT_TRUE(o.run.setup) << o.run.why;
        t107::expect_o5(o.run.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kDeadlineText2},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "Deadline PossDupAbove");
        std::vector<std::string> names;
        for (auto const& e : o.run.after) names.push_back(e.which);
        EXPECT_EQ(names, (std::vector<std::string>{"fromAdmin 5", "onLogout"}))
            << "the callbacks after the peer's Logout";
    }
}

// ── T091a: rows outside the class (FR-006) ───────────────────────────────────────────────

// What an Engine107 scene read for a peer Logout after which the session stays Active, read once
// done() holds: the Reject on the wire, or the advance a sentinel frame sent after it makes
// (frames are handled in order, so the Logout has been handled by then).
struct StaysRun {
    bool setup = false;
    std::string why;
    t107::O5 got;
    seqnum_t next_in = 0;
    std::string reject;  // the first Reject after the mark
};

[[nodiscard]] StaysRun send_and_read_stays(
    Engine107& c, std::string const& frame, std::string const& sentinel,
    std::function<bool(Engine107&, std::size_t)> const& done) {
    StaysRun o;
    auto const mark = c.rig.peer.received.size();
    int const fa_before = c.app->from_admin_count("5");
    int const lo_before = c.app->logouts;
    auto const ev = t107::mark_reset_events(*c.sess);
    c.rig.peer.send(frame);
    if (!sentinel.empty()) c.rig.peer.send(sentinel);
    o.setup = c.rig.run_until([&] { return done(c, mark); });
    if (!o.setup)
        o.why = "the frame's positive signal did not arrive; the peer read: " + c.wire_since(mark);
    (void)t105::drive_bounded(c.rig.ioc, 256);
    c.rig.settle(std::chrono::milliseconds{20});
    o.got.ev = t107::reset_events_since(*c.sess, ev);
    o.got.R = c.store();
    o.next_in = c.next_in();
    bool const active = c.rig.state() == fsm_state::Active && !c.rig.peer.read_ended;
    auto const wire = c.wire_since(mark);
    // Read before the rig's stop, whose close ends the session and fires onLogout.
    o.got.fA = c.app->from_admin_count("5") - fa_before;
    o.got.on_logout = c.app->logouts - lo_before;
    c.rig.stop();
    o.got.end = active ? t107::ending::stays_active : t107::ending::eof_at_once;
    // The sentinel's own frames, if any, are not the Logout's: a Heartbeat is not counted.
    read_w_rj(all_frames(wire), o.got);
    o.reject = wire_types(wire).reject;
    return o;
}

[[nodiscard]] bool reject_on_wire(Engine107& c, std::size_t mark) {
    return pr::frames_of_type(c.wire_since(mark), "3").size() == 1U;
}

// The stage-1 Reject for a refused 122 (371=122, 373=reason) naming seq, the session Active.
void expect_refused_122(StaysRun const& o, std::string_view reason, seqnum_t seq,
                        t107::StoreReading R, seqnum_t next_in, std::string_view site) {
    EXPECT_TRUE(o.setup) << site << ": " << o.why;
    t107::expect_o5(o.got,
                    t107::O5{.R = R,
                             .fA = 0,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 1,
                             .rj_ref = std::to_string(seq),
                             .end = t107::ending::stays_active,
                             .on_logout = 0,
                             .ev = 0},
                    site);
    EXPECT_EQ(t107::field(o.reject, 371), "122") << site << ": the Reject's RefTagID(371)";
    EXPECT_EQ(t107::field(o.reject, 373), reason)
        << site << ": the Reject's SessionRejectReason(373)";
    EXPECT_EQ(o.next_in, next_in) << site << ": NextNumIn";
}

// [control] Row A6: an acceptor whose store holds NextNumIn 5 refuses the peer's Logon at 1
// with a Logout and arms its wait before Active (B-104-6); the peer's Logout ends that wait.
// The session never became Active: no fromAdmin, no event, no reset, no onLogout. The refusal
// Logout at 1 brings NextNumOut to 2; NextNumIn stays 5.
TEST(Outside107, PreActiveWait_PeerLogout_NoFromAdmin) {
    Engine107 c;
    fixpp::session::memory_store_test_access::set_counter(*c.st->inner,
                                                          fixpp::session::direction_t::inbound, 5);
    bool const up = c.rig.start(c.cfg(session_role::acceptor, true)) && c.rig.connect_peer();
    std::size_t mark = 0;
    bool refused = false;
    if (up) {
        mark = c.rig.peer.received.size();
        c.rig.peer.send(c.rig.logon(1));
        refused = c.rig.run_until(
            [&] { return pr::frames_of_type(c.wire_since(mark), "5").size() == 1U; },
            std::chrono::seconds{3});
    }
    c.sess = c.rig.session();
    bool open_after = false;
    t107::StoreReading before;
    t107::O5 got;
    std::string wire;
    if (refused && c.sess) {
        (void)t105::drive_bounded(c.rig.ioc, 256);
        c.rig.settle(std::chrono::milliseconds{20});
        open_after = !c.rig.peer.read_ended && c.rig.state() == fsm_state::Disconnected;
        before = c.store();
        int const fa_before = c.app->from_admin_count("5");
        int const lo_before = c.app->logouts;
        auto const ev = t107::mark_reset_events(*c.sess);
        auto const m2 = c.rig.peer.received.size();
        c.rig.peer.send(c.rig.msg("5", 2));
        bool const eof = c.peer_eof_at_once("Outside107PreActiveWait", &got.R);
        got.ev = t107::reset_events_since(*c.sess, ev);
        wire = c.wire_since(m2);
        got.fA = c.app->from_admin_count("5") - fa_before;
        got.on_logout = c.app->logouts - lo_before;
        got.end = eof ? t107::ending::eof_at_once : t107::ending::stays_active;
    }
    c.rig.stop();
    read_w_rj(all_frames(wire), got);
    EXPECT_TRUE(refused) << "setup: no too-low Logon refusal";
    EXPECT_TRUE(open_after) << "setup: the refusal did not arm its wait before Active";
    EXPECT_EQ(before, (t107::StoreReading{{2U, 5U}})) << "setup: the store before the Logout";
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{2U, 5U},
                             .fA = 0,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 0,
                             .ev = 0},
                    "Outside107 A6");
}

// [guard: M43] Row D2: 43=Y at NextNumIn 5 with 122 missing, or unparseable: stage 1's Reject
// consumes 5 (NextNumIn 6), the session stays Active. The Logon at 1 and the Reject at 2 bring
// NextNumOut to 3.
TEST(Outside107, PossDupLogoutAtNextNumIn_NoOrigSendingTime_RejectConsumedStaysActive) {
    for (auto const role : kRoles) {
        for (auto const& v : kRefused122s) {
            SCOPED_TRACE(std::string{role_name(role)} + ", " + std::string{v.name});
            Engine107 c;
            bool const up = c.start_at_five(c.cfg(role, true));
            if (!up) c.rig.stop();
            ASSERT_TRUE(up) << "setup: Active with NextNumIn 5";
            auto const o = send_and_read_stays(c, c.rig.msg("5", 5, v.extra), {}, reject_on_wire);
            expect_refused_122(o, v.reason, 5U, t107::StoreReading{{3U, 6U}}, 6U, "Outside107 D2");
        }
    }
}

// [control] Row D6: 43=Y below NextNumIn, at 3, with a valid 122: ignored, nothing written. The
// Heartbeat at 5 sent after it is the sentinel: NextNumIn 6 once both are handled; NextNumOut
// stays 2.
TEST(Outside107, PossDupLogoutBelow_ValidOrigSendingTime_IgnoredStaysActive) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        Engine107 c;
        bool const up = c.start_at_five(c.cfg(role, true));
        if (!up) c.rig.stop();
        ASSERT_TRUE(up) << "setup: Active with NextNumIn 5";
        auto const o = send_and_read_stays(
            c, c.rig.msg("5", 3, poss_dup_valid_122()), c.rig.heartbeat(5),
            [](Engine107& e, std::size_t /*mark*/) { return e.next_in() == 6U; });
        EXPECT_TRUE(o.setup) << o.why;
        t107::expect_o5(o.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{2U, 6U},
                                 .fA = 0,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::stays_active,
                                 .on_logout = 0,
                                 .ev = 0},
                        "Outside107 D6");
    }
}

// [guard: M43] Row D7, validation on: 43=Y below NextNumIn, at 3, with 122 missing, or
// unparseable: stage 1's Reject consumes nothing (NextNumIn 5), the session stays Active.
TEST(Outside107, PossDupLogoutBelow_NoOrigSendingTime_RejectStaysActive) {
    for (auto const role : kRoles) {
        for (auto const& v : kRefused122s) {
            SCOPED_TRACE(std::string{role_name(role)} + ", " + std::string{v.name});
            Engine107 c;
            bool const up = c.start_at_five(c.cfg(role, true));
            if (!up) c.rig.stop();
            ASSERT_TRUE(up) << "setup: Active with NextNumIn 5";
            auto const o = send_and_read_stays(c, c.rig.msg("5", 3, v.extra), {}, reject_on_wire);
            expect_refused_122(o, v.reason, 3U, t107::StoreReading{{3U, 5U}}, 5U,
                               "Outside107 D7 below");
        }
    }
}

// [guard: M43] Row D7's half above NextNumIn with validation on and a resend outstanding before
// its deadline (the too-high arm is skipped): 43=Y at 6 with 122 missing, or unparseable: stage
// 1's Reject consumes nothing (NextNumIn 2), the session stays Active. The Logon at 1, the
// ResendRequest at 2 and the Reject at 3 bring NextNumOut to 4.
TEST(Outside107, PossDupLogoutAbove_ResendOutstanding_NoOrigSendingTime_RejectStaysActive) {
    for (auto const role : kRoles) {
        for (auto const& v : kRefused122s) {
            SCOPED_TRACE(std::string{role_name(role)} + ", " + std::string{v.name});
            Engine107 c;
            bool const up = c.start_active(gap_cfg(c, role, true)) && open_gap_at_two(c);
            if (!up) c.rig.stop();
            ASSERT_TRUE(up) << "setup: Active, then the gap with a resend outstanding";
            auto const o = send_and_read_stays(c, c.rig.msg("5", 6, v.extra), {}, reject_on_wire);
            expect_refused_122(o, v.reason, 6U, t107::StoreReading{{4U, 2U}}, 2U,
                               "Outside107 D7 above");
        }
    }
}

// ════════════════════════════════════════════════════════════════════════════════════════
// Phase 8 (US4 part c): the too-high Logout (rows D9, D10, D12, D13 and D11f; tasks.md T101 to
// T108a; research decision D11; data-model E-10). Direct: a resend_gap Scene with a GateStore,
// App107 and the knob, whose transport callback records each frame as the session hands it over.
// "EOF" reads as Disconnected with the frame's handling returning success, as in the Order cell.
// The peer's too-high Logout is at S = NextNumIn + 3. R is {NextNumOut, NextNumIn}; the session's
// Logon (both roles) is numbered 1, so NextNumOut is 2 before the first frame of the cell.
// ════════════════════════════════════════════════════════════════════════════════════════

// The bound T on the mark route (logout_disconnect_timeout_ms), and 0 for the immediate
// acknowledgement (row D9's first trigger).
constexpr std::uint32_t kMarkT = 2000;
constexpr std::uint32_t kImmediateT = 0;

struct High107 {
    std::shared_ptr<t107::App107> app = std::make_shared<t107::App107>();
    std::shared_ptr<t105::gate_store_state> st = std::make_shared<t105::gate_store_state>();
    rgs::Scene s;
    std::size_t mark = 0;
    std::size_t cb_mark = 0;
    int lo_before = 0;
    t107::ResetEventMark ev;

    High107(session_role role, std::uint32_t t_ms, bool knob = true, bool with_clock = true)
        : s{rgs::Options{
              .role = role, .with_clock = with_clock, .app = app, .logout_timeout_ms = t_ms}} {
        s.cfg.reset_on_logout = knob;
        s.cfg.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    }
    // Active at NextNumIn 2, the readers installed, then the cell's marks taken.
    [[nodiscard]] bool start() {
        if (!s.open_to_active() || s.next_in() != 2U) return false;
        app->read_store = [this] { return gate_out_in(*st); };
        app->read_state = [this] { return s.session->state(); };
        app->read_events = [this] { return t107::reset_events(*s.session); };
        take_marks();
        app->own_logout_on_wire = [this] { return s.count("5", mark) != 0U; };
        return true;
    }
    void take_marks() {
        mark = s.sent.size();
        cb_mark = app->order.size();
        lo_before = app->logouts;
        ev = t107::mark_reset_events(*s.session);
    }
    [[nodiscard]] int phase() const { return session_test_access::peer_logout_phase(*s.session); }
    [[nodiscard]] int bound_count() const {
        return session_test_access::peer_logout_bound_count(*s.session);
    }
    // The O5 readings since the marks; end_ok says whether the cell's ending held.
    [[nodiscard]] t107::O5 read(t107::ending end_if_ok, bool end_ok) {
        t107::O5 got;
        got.ev = t107::reset_events_since(*s.session, ev);
        got.R = gate_out_in(*st);
        read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
        got.fA = app->from_admin_count("5");
        got.on_logout = app->logouts - lo_before;
        got.end = end_ok ? end_if_ok : t107::ending::stays_active;
        return got;
    }
    [[nodiscard]] std::vector<std::string> callbacks_since_mark() const {
        std::vector<std::string> names;
        for (auto i = cb_mark; i < app->order.size(); ++i) names.push_back(app->order[i].which);
        return names;
    }
    // The MsgType(35) of each frame written since the mark, each followed by ';'.
    [[nodiscard]] std::string types_since_mark() const {
        std::string out;
        for (auto i = mark; i < s.sent.size(); ++i) out += t107::field(s.sent[i], 35) + ";";
        return out;
    }
};

// ── T101: the immediate acknowledgement (row D9; the reply, the event, then fromAdmin) ────────

TEST(TooHighLogout107, ImmediateAck_FromAdminAfterReply) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kImmediateT};
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        auto const r = h.s.feed(h.s.logout(5));
        auto const got = h.read(t107::ending::eof_at_once,
                                r.has_value() && h.s.state() == fsm_state::Disconnected);
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::plain,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "ImmediateAck");
        EXPECT_EQ(h.types_since_mark(), "5;") << "the reply alone, with no ResendRequest";
        std::vector<std::string> const want{"fromAdmin 5", "onLogout"};
        EXPECT_EQ(h.callbacks_since_mark(), want) << "the callbacks after the peer's Logout";
        if (h.callbacks_since_mark() == want) {
            auto const& fa = h.app->order[h.cb_mark];
            EXPECT_TRUE(fa.own_logout_on_wire) << "fromAdmin ran before the reply's write";
            EXPECT_EQ(fa.events, std::optional<std::size_t>{h.ev.count + 1U})
                << "the event did not precede fromAdmin";
            EXPECT_EQ(fa.state, std::optional<fsm_state>{fsm_state::Active})
                << "Disconnected preceded fromAdmin";
            EXPECT_EQ(fa.store, (t107::StoreReading{{3U, 2U}})) << "the store inside fromAdmin";
        }
    }
}

// fromAdmin rejects: the Reject (RefSeqNum(45) = S) after the reply; no reset. The reply at 2
// and the Reject at 3 bring NextNumOut to 4.
TEST(TooHighLogout107, ImmediateAck_FromAdminRejects_RejectAfterReply_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kImmediateT};
        h.app->on_logout = t107::logout_answer::reject;
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        auto const r = h.s.feed(h.s.logout(5));
        auto const got = h.read(t107::ending::eof_at_once,
                                r.has_value() && h.s.state() == fsm_state::Disconnected);
        EXPECT_EQ(h.app->logout_rejections_returned, 1) << "fromAdmin did not return its rejection";
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{4U, 2U},
                                 .fA = 1,
                                 .W = t107::written::plain,
                                 .text = {},
                                 .Rj = 1,
                                 .rj_ref = "5",
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "ImmediateAck FromAdminRejects");
        EXPECT_EQ(h.types_since_mark(), "5;3;") << "the reply, then the Reject";
    }
}

// fromAdmin throws: Disconnected and app_callback_threw after the reply, with no reset and no
// Reject (data-model E-3 step 4's endings, which acknowledge_peer_logout_ applies). The reply at
// 2 brings NextNumOut to 3.
TEST(TooHighLogout107, ImmediateAck_FromAdminThrows_AppCallbackThrew_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kImmediateT};
        h.app->on_logout = t107::logout_answer::throw_;
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        auto const r = h.s.feed(h.s.logout(5));
        bool const threw = !r.has_value() && r.error() == fixpp::core::error::app_callback_threw &&
                           h.s.state() == fsm_state::Disconnected;
        auto const got = h.read(t107::ending::app_callback_threw, threw);
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 2U},
                                 .fA = 1,
                                 .W = t107::written::plain,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::app_callback_threw,
                                 .on_logout = 1,
                                 .ev = 1},
                        "ImmediateAck FromAdminThrows");
        EXPECT_EQ(h.types_since_mark(), "5;") << "the reply alone";
    }
}

// fromAdmin rejects and the Reject's toAdmin throws: the leaf's throw arm (036 ARM-1:
// Disconnected and app_callback_threw, nothing transmitted) is what the acknowledgement returns.
TEST(TooHighLogout107, ImmediateAck_FromAdminRejects_RejectToAdminThrows_AppCallbackThrew) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kImmediateT};
        h.app->on_logout = t107::logout_answer::reject;
        h.app->throw_on_reject_to_admin = true;
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        auto const r = h.s.feed(h.s.logout(5));
        EXPECT_FALSE(r.has_value()) << "the frame's handling returned success";
        if (!r.has_value()) {
            EXPECT_EQ(r.error(), fixpp::core::error::app_callback_threw);
        }
        EXPECT_EQ(h.s.state(), fsm_state::Disconnected);
        EXPECT_EQ(h.app->logout_rejections_returned, 1) << "fromAdmin did not return its rejection";
        EXPECT_EQ(h.app->from_admin_count("5"), 1);
        EXPECT_EQ(h.types_since_mark(), "5;") << "the reply alone; the Reject is not transmitted";
    }
}

// ── T102: the mark (row D10; U-7; data-model E-10's table) ──────────────────────────────

// What fromAdmin saw for the too-high Logout: the mark's phase and whether fixpp's
// ResendRequest was on the wire.
struct InsideFromAdmin {
    bool ran = false;
    int phase = -1;
    std::size_t resend_requests = 0;
};

// The acknowledgement by one of the bound's two events, and which one: NextNumIn passing S by
// the peer's GapFill with the mock clock not moved, or T on the mock clock with nothing filled.
enum class ack_by : std::uint8_t { next_num_in_passes_s, bound_t };

// out, when set, receives the cell's reading (the parity cells read it, T144).
void mark_from_admin_at_receipt(session_role role, ack_by by,
                                std::optional<t107::O5>* out = nullptr) {
    SCOPED_TRACE(std::string{role_name(role)} +
                 (by == ack_by::next_num_in_passes_s ? ", NextNumIn passes S" : ", T"));
    High107 h{role, kMarkT};
    ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
    InsideFromAdmin in;
    h.app->inside_logout_from_admin = [&h, &in] {
        in.ran = true;
        in.phase = h.phase();
        in.resend_requests = h.s.count("2", h.mark);
    };
    auto const t0 = h.s.mock->steady_now();
    auto const r = h.s.feed(h.s.logout(5));
    EXPECT_TRUE(r.has_value()) << "the too-high Logout's handling returned an error";
    EXPECT_TRUE(in.ran) << "fromAdmin was not called at the too-high Logout's receipt";
    EXPECT_EQ(in.phase, 1) << "the mark was not pending inside fromAdmin";
    EXPECT_EQ(in.resend_requests, 0U) << "fixpp's ResendRequest preceded fromAdmin";
    EXPECT_EQ(h.types_since_mark(), "2;") << "the receipt: fixpp's ResendRequest alone";
    EXPECT_EQ(h.app->from_admin_count("5"), 1) << "fromAdmin at the receipt";
    EXPECT_EQ(t107::reset_events_since(*h.s.session, h.ev), std::optional<std::size_t>{0U})
        << "the event at the receipt";
    EXPECT_EQ(h.s.state(), fsm_state::Active) << "the session left Active at the receipt";
    std::size_t const ack_mark = h.s.sent.size();
    if (by == ack_by::next_num_in_passes_s) {
        (void)h.s.feed(h.s.gap_fill(2, 6));
        EXPECT_EQ(h.s.mock->steady_now(), t0) << "the mock clock moved";
    } else {
        h.s.pass(std::chrono::milliseconds{kMarkT} - 1ms);
        EXPECT_EQ(h.s.count("5", ack_mark), 0U)
            << "an acknowledgement before T: " << h.s.written(ack_mark);
        h.s.pass(1ms);
    }
    EXPECT_EQ(h.s.count("5", ack_mark), 1U)
        << "the named event did not acknowledge: " << h.s.written(ack_mark);
    auto const got = h.read(t107::ending::eof_at_once, h.s.state() == fsm_state::Disconnected);
    if (out != nullptr) *out = got;
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 1,
                             .W = t107::written::plain,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 1},
                    "Mark FromAdminAtReceipt");
}

TEST(TooHighLogout107, Mark_FromAdminAtReceipt_BeforeResendRequest) {
    for (auto const role : kRoles) {
        mark_from_admin_at_receipt(role, ack_by::next_num_in_passes_s);
        mark_from_admin_at_receipt(role, ack_by::bound_t);
    }
}

TEST(TooHighLogout107, Mark_SendFromFromAdmin_Refused) {
    static constexpr std::string_view kPayload =
        "35=D\x01"
        "11=107-MARK-SEND\x01"
        "55=AAA\x01";
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT};
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        auto const outcome = std::make_shared<SendOutcome>();
        auto const payload = std::make_shared<std::vector<std::byte>>(pr::to_bytes(kPayload));
        bool attempted = false;
        int phase_inside = -1;
        h.app->inside_logout_from_admin = [&attempted, &phase_inside, &h, outcome, payload] {
            attempted = true;
            // The send below runs after fromAdmin returns, so the mark's phase is read here too:
            // the refusal rests on the mark being set before fromAdmin is called.
            phase_inside = h.phase();
            asio::co_spawn(
                h.s.session->executor().underlying(), h.s.session->send(*payload),
                [outcome, payload](std::exception_ptr ep, fixpp::core::expected_t<void> r) {
                    outcome->done = true;
                    outcome->threw = static_cast<bool>(ep);
                    if (!ep && !r) outcome->err = r.error();
                });
        };
        (void)h.s.feed(h.s.logout(5));
        h.s.drain();
        EXPECT_TRUE(attempted) << "fromAdmin was not called, so no send was made from it";
        EXPECT_EQ(phase_inside, 1) << "the mark was not pending when fromAdmin was called";
        EXPECT_TRUE(outcome->done) << "the send from fromAdmin did not complete";
        EXPECT_FALSE(outcome->threw);
        EXPECT_EQ(
            outcome->err,
            std::optional<fixpp::core::error>{fixpp::core::error::session_invalid_state_for_send})
            << "the send from fromAdmin was not refused";
        h.s.pass(std::chrono::milliseconds{kMarkT});
        EXPECT_EQ(h.s.count("D", h.mark), 0U) << "an application frame reached the wire";
        auto const got = h.read(t107::ending::eof_at_once, h.s.state() == fsm_state::Disconnected);
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::plain,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "Mark SendFromFromAdmin");
    }
}

// I-3: the mark carries the veto; at T the bound's plain Logout, then the Reject naming S; no
// reset. The ResendRequest at 2, the Logout at 3 and the Reject at 4 bring NextNumOut to 5.
TEST(TooHighLogout107, Mark_FromAdminRejects_RejectAfterAck_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT};
        h.app->on_logout = t107::logout_answer::reject;
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        (void)h.s.feed(h.s.logout(5));
        EXPECT_EQ(h.app->logout_rejections_returned, 1) << "fromAdmin did not return its rejection";
        EXPECT_EQ(h.s.state(), fsm_state::Active) << "the rejection ended the session at receipt";
        h.s.pass(std::chrono::milliseconds{kMarkT});
        auto const got = h.read(t107::ending::eof_at_once, h.s.state() == fsm_state::Disconnected);
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{5U, 2U},
                                 .fA = 1,
                                 .W = t107::written::plain,
                                 .text = {},
                                 .Rj = 1,
                                 .rj_ref = "5",
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "Mark FromAdminRejects");
        EXPECT_EQ(reject_reasons(h.s.of_type("3", h.mark)), "99;")
            << "the bound's Reject's SessionRejectReason(373)";
        EXPECT_EQ(h.types_since_mark(), "2;5;3;")
            << "the ResendRequest, the bound's Logout, then the Reject";
    }
}

// A throwing fromAdmin: app_callback_threw, the mark cleared before any spawn, nothing written;
// T passing afterwards writes nothing either.
TEST(TooHighLogout107, Mark_FromAdminThrows_AppCallbackThrew_NothingWritten) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT};
        h.app->on_logout = t107::logout_answer::throw_;
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        // A bound spawned before the throw exits at its first test once the mark is cleared, so
        // the join counter is read inside fromAdmin, before the throw.
        int bounds_inside = -1;
        h.app->inside_logout_from_admin = [&h, &bounds_inside] { bounds_inside = h.bound_count(); };
        auto const r = h.s.feed(h.s.logout(5));
        bool const threw = !r.has_value() && r.error() == fixpp::core::error::app_callback_threw;
        EXPECT_EQ(bounds_inside, 0) << "the bound was spawned before fromAdmin was called";
        EXPECT_EQ(h.phase(), 0) << "the mark was left set";
        EXPECT_EQ(h.bound_count(), 0) << "a bound was spawned";
        h.s.pass(std::chrono::milliseconds{kMarkT});
        auto const got = h.read(t107::ending::app_callback_threw,
                                threw && h.s.state() == fsm_state::Disconnected);
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{2U, 2U},
                                 .fA = 1,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::app_callback_threw,
                                 .on_logout = 1,
                                 .ev = 0},
                        "Mark FromAdminThrows");
        EXPECT_EQ(h.types_since_mark(), "") << "a frame was written";
    }
}

// ── T103: a second too-high Logout while the mark is pending (row D12) ─────────────────────

TEST(TooHighLogout107, SecondWhilePending_NoSecondFromAdmin) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT};
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        (void)h.s.feed(h.s.logout(5));
        EXPECT_EQ(h.app->from_admin_count("5"), 1) << "fromAdmin at the first receipt";
        std::size_t const second_mark = h.s.sent.size();
        (void)h.s.feed(h.s.logout(7));
        EXPECT_EQ(h.app->from_admin_count("5"), 1) << "fromAdmin for the second too-high Logout";
        EXPECT_EQ(
            h.s.count("5", second_mark) + h.s.count("2", second_mark) + h.s.count("3", second_mark),
            0U)
            << "a frame for the second Logout: " << h.s.written(second_mark);
        h.s.pass(std::chrono::milliseconds{kMarkT});
        auto const got = h.read(t107::ending::eof_at_once, h.s.state() == fsm_state::Disconnected);
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::plain,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 1},
                        "SecondWhilePending");
    }
}

// ── T107: row D11f, a terminal close while pending (outside the class) ────────────────────

// [guard] close(terminal) while the mark is pending, then connection 2 on a new Session built
// from the same SessionConfig over the same gate_store_state: the numbers are kept on both
// connections, and nothing is owed to connection 2.
TEST(TooHighLogout107, TerminalCloseWhilePending_NoOwedResetLater) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT};
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        (void)h.s.feed(h.s.logout(5));
        ASSERT_EQ(h.phase(), 1) << "setup: no pending mark";
        std::size_t const close_mark = h.s.sent.size();
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*h.s.session, h.s.ioc),
                                  h.s.session->close(close_mode::terminal), asio::use_future);
        ASSERT_TRUE(h.s.pump_until([&] { return rgs::Scene::ready(fut); }))
            << "close() did not return";
        h.s.drain();
        // The ResendRequest at 2 brought NextNumOut to 3; NextNumIn 2 kept.
        auto const got = h.read(t107::ending::eof_at_once, h.s.state() == fsm_state::Disconnected);
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 2U},
                                 .fA = 1,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 0},
                        "TerminalCloseWhilePending, connection 1");
        EXPECT_EQ(h.s.count("5", close_mark) + h.s.count("3", close_mark), 0U)
            << "the terminal close wrote a frame: " << h.s.written(close_mark);
        // Connection 2: a new Session over the same store state, past the first's T.
        h.s.session = std::make_unique<fixpp::session::Session>(h.s.engine, h.s.cfg);
        auto open = asio::co_spawn(fixpp::test_support::session_executor_of(*h.s.session, h.s.ioc),
                                   h.s.session->open(), asio::use_future);
        ASSERT_TRUE(h.s.pump_until([&] { return rgs::Scene::ready(open); }))
            << "open() did not return";
        ASSERT_TRUE(open.get().has_value()) << "connection 2's open() failed";
        h.s.drain();
        std::size_t const c2_mark = h.s.sent.size();
        (void)h.s.feed(h.s.logon(2));
        ASSERT_EQ(h.s.state(), fsm_state::Active) << "connection 2 did not reach Active";
        h.s.pass(std::chrono::milliseconds{kMarkT} + 1s);
        EXPECT_EQ(h.s.count("5", c2_mark) + h.s.count("3", c2_mark), 0U)
            << "connection 2 wrote a Logout or a Reject: " << h.s.written(c2_mark);
        EXPECT_EQ(h.s.next_in(), 3U) << "connection 2's NextNumIn: the kept 2, then its Logon";
        EXPECT_EQ(gate_out_in(*h.st), (t107::StoreReading{{4U, 3U}}))
            << "connection 2's store: the numbers kept, then its own Logon";
        EXPECT_EQ(h.app->from_admin_count("5"), 1)
            << "a fromAdmin for the old mark on connection 2";
    }
}

// ── T108a: a Logout drained while the bound acknowledges (row D13; outside the class) ──────

// [control] The setup of TooHighLogoutState103.Acking_InSequenceFrameDrained_NextNumInUnchanged
// with a Logout at NextNumIn in the Heartbeat's place: the bound's acknowledgement held in its
// store, the Logout drained; NextNumIn unchanged; no fromAdmin for it; one Logout, the bound's.
TEST(TooHighLogout107, LogoutWhileTheBoundAcks_Drained_NoSecondFromAdmin) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        auto const app = std::make_shared<t107::App107>();
        rgs::Scene s{rgs::Options{
            .role = role, .app = app, .logout_timeout_ms = kMarkT, .recording_store = true}};
        ASSERT_TRUE(s.open_to_active()) << "setup: Active";
        s.log->arm();
        seqnum_t const n = s.next_in();
        (void)s.feed(s.logout(n + 3));
        ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), 1)
            << "setup: no pending mark";
        seqnum_t const ack_seq = session_test_access::seqnum_mgr(*s.session).peek_outbound();
        s.log->hold_in = [ack_seq](fixpp::test_support::StoreCall const& c) {
            return c.op == fixpp::test_support::store_op::store &&
                   c.dir == fixpp::session::direction_t::outbound && c.first == ack_seq;
        };
        auto const mark = s.sent.size();
        int const fa_before = app->from_admin_count("5");
        // KIND F: the advance reaches the bound; a lost one fails the next ASSERT_TRUE, whose
        // pump is bounded.
        s.mock->advance(std::chrono::milliseconds{kMarkT});
        ASSERT_TRUE(s.pump_until([&] { return s.log->holding(); }))
            << "setup: the acknowledgement's store was not held";
        ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), 2)
            << "setup: the bound did not claim the mark";
        auto frame_fut = s.feed_spawn(s.logout(n));
        EXPECT_TRUE(s.pump_until([&] { return rgs::Scene::ready(frame_fut); },
                                 std::chrono::milliseconds{kMarkT} / 8))
            << "the Logout was not drained while the bound acknowledges";
        EXPECT_EQ(s.next_in(), n) << "the Logout advanced NextNumIn while the bound acknowledges";
        EXPECT_EQ(app->from_admin_count("5"), fa_before) << "fromAdmin for the drained Logout";
        s.log->release_hold();
        EXPECT_TRUE(s.pump_until(
            [&] { return session_test_access::peer_logout_bound_count(*s.session) == 0; },
            std::chrono::milliseconds{kMarkT} / 4));
        EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
        EXPECT_EQ(app->from_admin_count("5"), fa_before) << "fromAdmin after the acknowledgement";
    }
}
// ════════════════════════════════════════════════════════════════════════════════════════
// Phase 8 (US4 part c), the claims of a pending mark (rows D11a to D11e, D5, D8a, D8b with a mark,
// D11f and U-13; tasks.md T105 to T107a; research decision D11; data-model E-10, E-13). The mark
// is the peer's too-high Logout at S = 5 with NextNumIn 2, so fixpp's ResendRequest (route (a)) is
// on the wire before the claim. "The mark's fromAdmin rejects" keys the rejection on the mark: the
// delivery made while the mark is pending rejects, every other delivery follows the cell's choice.
// ════════════════════════════════════════════════════════════════════════════════════════

// The mark on a High107 Scene: the too-high Logout at 5, pending, with its ResendRequest written.
[[nodiscard]] bool set_mark(High107& h) {
    (void)h.s.feed(h.s.logout(5));
    return h.phase() == 1 && h.s.count("2", h.mark) == 1U && h.s.state() == fsm_state::Active;
}

// fromAdmin for 35=5 rejects the delivery made while the mark is pending; every other delivery
// answers `later`.
void reject_while_pending(High107& h, t107::logout_answer later = t107::logout_answer::accept) {
    h.app->inside_logout_from_admin = [&h, later] {
        h.app->on_logout = h.phase() == 1 ? t107::logout_answer::reject : later;
    };
}

// RefSeqNum(45) of every Reject written since `from`, in order, each followed by ';'.
[[nodiscard]] std::string reject_refs_since(rgs::Scene const& s, std::size_t from) {
    std::string out;
    for (auto const& f : s.of_type("3", from)) out += t107::field(f, 45) + ";";
    return out;
}

// The too-low Text(58) for a frame at 1 with NextNumIn 2 is kTooLow21; the gap deadline's at
// NextNumIn 2 is kDeadlineText2.

// ── T105 / T106: row D11a, a later frame's ending claims the mark (Arm B on a too-low order) ──

void claimed_by_later_ending(session_role role, bool vetoed,
                             std::optional<t107::O5>* out = nullptr) {
    SCOPED_TRACE(std::string{role_name(role)} + (vetoed ? ", vetoed" : ""));
    High107 h{role, kMarkT};
    if (vetoed) h.app->on_logout = t107::logout_answer::reject;
    ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
    ASSERT_TRUE(set_mark(h)) << "setup: no pending mark with its ResendRequest";
    auto const r = h.s.feed(h.s.order(1));
    auto const got =
        h.read(t107::ending::eof_at_once, r.has_value() && h.s.state() == fsm_state::Disconnected);
    EXPECT_EQ(h.phase(), 0) << "the ending did not claim the mark";
    if (out != nullptr) *out = got;
    if (!vetoed) {
        // The ResendRequest at 2 and the ending's Logout at 3, then the reset.
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kTooLow21},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 0},
                        "ClaimedByLaterEnding");
        EXPECT_EQ(h.types_since_mark(), "2;5;") << "the ResendRequest, then the ending's Logout";
    } else {
        // The ResendRequest at 2, the ending's Logout at 3 and the Reject at 4; no reset.
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{5U, 2U},
                                 .fA = 1,
                                 .W = t107::written::text,
                                 .text = std::string{kTooLow21},
                                 .Rj = 1,
                                 .rj_ref = "5",
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 0},
                        "ClaimedByLaterEnding Vetoed");
        EXPECT_EQ(reject_reasons(h.s.of_type("3", h.mark)), "99;")
            << "the owed Reject's SessionRejectReason(373)";
        EXPECT_EQ(h.types_since_mark(), "2;5;3;")
            << "the ResendRequest, the Logout, then the Reject";
        EXPECT_EQ(h.app->logout_rejections_returned, 1) << "the mark's fromAdmin did not reject";
    }
}

TEST(TooHighLogout107, ClaimedByLaterEnding_Resets) {
    for (auto const role : kRoles) claimed_by_later_ending(role, false);
}
TEST(TooHighLogout107, ClaimedByLaterEnding_Vetoed_RejectAfterItsLogout_NoReset) {
    for (auto const role : kRoles) claimed_by_later_ending(role, true);
}

// B-104-2: the ending's Logout is held in its store call (Rol104's hold_next_store), so the
// claim's reset point is not reached when close(terminal) begins; close() returns only after the
// reset, with one reset. R is read at close()'s return (ruling R17, claim-ok: a ruling id).
TEST(TooHighLogout107, ClaimedByLaterEnding_CloseWaitsForTheOwedReset) {
    t104::Rol104 r{session_role::initiator};
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    auto const mark = s.sent.size();
    auto const ev = t107::mark_reset_events(*s.session);
    (void)s.feed(s.logout(5));
    ASSERT_EQ(r.phase(), 1) << "setup: no pending mark";
    r.ctl.hold_next_store = true;
    auto frame_fut = s.feed_spawn(s.order(1));
    bool const held = s.pump_until([&] { return !r.ctl.hold_next_store; }, kHoldWindow);
    r.spawn_close(close_mode::terminal);
    bool const close_before_release = s.pump_until([&] { return r.close_run.done; }, kHoldWindow);
    r.ctl.released = true;
    bool const close_returned = r.close_returned_within(t104::kReleaseBudget);
    auto const at_return = out_in(r.store_numbers(t104::store_kind::hooked));
    (void)s.pump_until([&] { return rgs::Scene::ready(frame_fut); }, t104::kReleaseBudget);

    EXPECT_TRUE(held) << "the ending's Logout was not held in its store call";
    EXPECT_FALSE(close_before_release) << "close() returned while the ending's Logout was held";
    EXPECT_TRUE(close_returned) << "close() did not return after the release";
    EXPECT_FALSE(r.log().hold_timed_out) << "the hold ended by its bound, not its release";
    EXPECT_EQ(r.reset_tos().size(), 1U) << "the reset was not made once";
    t107::O5 got;
    got.R = at_return;
    got.ev = t107::reset_events_since(*s.session, ev);
    got.fA = r.app->from_admin_count("5");
    got.on_logout = r.app->on_logout_calls;
    read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
    got.end = close_returned && !close_before_release ? t107::ending::close_after_wait
                                                      : t107::ending::stays_active;
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 1,
                             .W = t107::written::text,
                             .text = std::string{kTooLow21},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 0},
                    "ClaimedByLaterEnding CloseWaitsForTheOwedReset");
}

// ── T105 / T106: row D11b, close(graceful) claims the mark ───────────────────────────────

// The close grace and the mark's bound T of the D11b cells (tasks.md T105; ruling R26, claim-ok: a
// ruling id): the one
// mock-clock advance after the mark's receipt is this + 1 ms, which must stay below HeartBtInt
// (Opts104's default, rg::kHeartBtInt), the earlier of the session's next liveness deadlines on the
// same clock. A larger value needs Opts104::heartbeat raised with it.
constexpr std::uint32_t kWitnessGraceMs = 10000;
static_assert(std::chrono::milliseconds{kWitnessGraceMs} + std::chrono::milliseconds{1} <
                  std::chrono::milliseconds{rgs::kHeartBtInt},
              "the D11b witness grace + 1 ms reaches HeartBtInt");

// The unanswered case: phase 1's deadline, on the session's mock clock, ends the wait, so
// run_logout_phase1 returns session_logout_timeout to close's body (the result M51 arm (f) keys
// on). The witness: close() returned within the grace in real time, so phase 1's arm, not the
// grace timer's, ended the race.
void claimed_by_graceful_close(session_role role, bool vetoed,
                               std::optional<t107::O5>* out = nullptr) {
    SCOPED_TRACE(std::string{role_name(role)} + (vetoed ? ", vetoed" : ""));
    t104::Rol104 r{
        t104::Opts104{.role = role, .logout_timeout_ms = kWitnessGraceMs, .with_clock = true}};
    if (vetoed) r.app->logout_from_admin = t104::AdminCountingApp104::on_logout_from_admin::reject;
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    auto const mark = s.sent.size();
    auto const ev = t107::mark_reset_events(*s.session);
    (void)s.feed(s.logout(5));
    ASSERT_EQ(r.phase(), 1) << "setup: no pending mark";
    auto const started = std::chrono::steady_clock::now();
    r.spawn_close(close_mode::graceful);
    bool const staged = s.pump_until([&] { return s.state() == fsm_state::LogoutSent; });
    EXPECT_TRUE(staged) << "setup: close's Logout did not reach LogoutSent";
    EXPECT_EQ(r.phase(), 0) << "close() did not claim the mark";
    s.mock->advance(std::chrono::milliseconds{kWitnessGraceMs} + std::chrono::milliseconds{1});
    bool const returned = s.pump_until([&] { return r.close_run.done; },
                                       std::chrono::milliseconds{kWitnessGraceMs} * 2);
    auto const elapsed = std::chrono::steady_clock::now() - started;
    EXPECT_TRUE(returned) << "close() did not return";
    EXPECT_LT(elapsed, std::chrono::milliseconds{kWitnessGraceMs})
        << "the witness: close() returned on the grace timer, not on phase 1's deadline";
    t107::O5 got;
    got.R = out_in(r.store_numbers(t104::store_kind::hooked));
    got.ev = t107::reset_events_since(*s.session, ev);
    got.fA = r.app->from_admin_count("5");
    got.on_logout = r.app->on_logout_calls;
    read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
    got.end = returned ? t107::ending::close_after_wait : t107::ending::stays_active;
    if (out != nullptr) *out = got;
    // The ResendRequest at 2 and close's Logout at 3; vetoed, the Reject at 4.
    t107::expect_o5(got,
                    t107::O5{.R = vetoed ? std::pair<seqnum_t, seqnum_t>{5U, 2U}
                                         : std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 1,
                             .W = t107::written::plain,
                             .text = {},
                             .Rj = vetoed ? 1U : 0U,
                             .rj_ref = vetoed ? "5" : "",
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 0},
                    vetoed ? "ClaimedByGracefulClose Vetoed" : "ClaimedByGracefulClose");
    EXPECT_EQ(reject_reasons({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}),
              vetoed ? "99;" : "")
        << "the owed Reject's SessionRejectReason(373)";
}

TEST(TooHighLogout107, ClaimedByGracefulClose_Resets) {
    for (auto const role : kRoles) claimed_by_graceful_close(role, false);
}
TEST(TooHighLogout107, ClaimedByGracefulClose_Vetoed_RejectAfterItsLogout_NoReset) {
    for (auto const role : kRoles) claimed_by_graceful_close(role, true);
}

// Row D11b with a store whose reset_to throws (107, Gate B r2 N-1, claim-ok: a finding id;
// fixpp#708, 104 contract RT-4): close's consumer runs the claim's owed reset unit, which logs
// RT-4's thrown-reset record and rethrows. close() must still run to its end and publish its
// result, so a later close() returns. Each pump budget is the sum of close()'s two waits that
// compete with its return: the grace (logout_disconnect_timeout_ms) and the reset wait's bound
// (logon_timeout_ms). The record's format and rendering are spelled out here, not taken from the
// session.
constexpr char kReceiptResetThrewFormat107[] =
    "received Logout's sequence reset threw, not retried: part={}";

TEST(TooHighLogout107, ClaimedByGracefulClose_ThrowingResetTo_Logged_CloseCompletes) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        // Declared before the rig: the logger serves the session, and the second close's frame
        // writes these slots, so both outlive whatever the rig's teardown resumes.
        fixpp::test_support::LogCapture log;
        struct SecondClose {
            bool done = false;
            std::optional<fixpp::core::expected_t<void>> result;
        } second;
        t104::Rol104 r{t104::Opts104{.role = role,
                                     .store = t104::store_kind::throwing_reset_to,
                                     .logout_timeout_ms = kWitnessGraceMs,
                                     .with_clock = true,
                                     .logger = log.logger}};
        auto& s = r.s;
        ASSERT_TRUE(s.open_to_active()) << "setup: Active";
        (void)s.feed(s.logout(5));
        ASSERT_EQ(r.phase(), 1) << "setup: no pending mark";
        auto const budget = std::chrono::milliseconds{s.cfg.logout_disconnect_timeout_ms} +
                            std::chrono::milliseconds{s.cfg.logon_timeout_ms};
        r.spawn_close(close_mode::graceful);
        bool const staged = s.pump_until([&] { return s.state() == fsm_state::LogoutSent; });
        bool const claimed = r.phase() == 0;
        // Phase 1's deadline on the mock clock: the peer stays silent, so phase 1 returns and
        // close's consumer runs the owed reset of the Logout it numbered.
        s.mock->advance(std::chrono::milliseconds{kWitnessGraceMs} + std::chrono::milliseconds{1});
        bool const first_returned = s.pump_until([&] { return r.close_run.done; }, budget);
        asio::co_spawn(
            fixpp::test_support::session_executor_of(*s.session, s.ioc),
            [&s, &second]() -> asio::awaitable<void> {
                second.result = co_await s.session->close(close_mode::terminal);
                second.done = true;
            },
            asio::detached);
        bool const second_returned = s.pump_until([&] { return second.done; }, budget);

        EXPECT_TRUE(staged) << "setup: close's Logout did not reach LogoutSent";
        EXPECT_TRUE(claimed) << "close() did not claim the mark";
        EXPECT_EQ(r.ctl.reset_to_throws, 1) << "the owed reset unit's reset_to did not throw once";
        EXPECT_FALSE(session_test_access::reset_unit_in_flight(*s.session))
            << "reset_unit_in_flight_ is set after the unit's reset_to threw";
        EXPECT_TRUE(first_returned) << "the first close() did not return";
        EXPECT_TRUE(r.close_run.result.has_value() && r.close_run.result->has_value())
            << "the first close() returned no value";
        EXPECT_TRUE(second_returned) << "the second close(terminal) did not return";
        EXPECT_TRUE(second.result.has_value() && !second.result->has_value() &&
                    second.result->error() == fixpp::core::error::session_already_closed)
            << "the second close(terminal) did not return session_already_closed";
        EXPECT_EQ(s.state(), fsm_state::Disconnected);
        EXPECT_FALSE(r.close_reset_wait_expired()) << "close_reset_wait_expired was emitted";
        auto const threw = log.records_of(FIXPP_FORMAT_ID(kReceiptResetThrewFormat107));
        EXPECT_EQ(threw.size(), 1U) << "RT-4's thrown receipt reset records";
        if (!threw.empty()) {
            EXPECT_EQ(fixpp::log::detail::format_record(threw.front()),
                      "received Logout's sequence reset threw, not retried: part=store")
                << "the record's rendering";
        }
    }
}

// ── T105 / T106: rows D11c and D11d on t106::GiveUpRig with a GateStore ───────────────────

// A GiveUpRig with the knob, a GateStore over `st`, and the mark's bound T at `logout_ms`.
[[nodiscard]] std::unique_ptr<t106::GiveUpRig> give_up_rig(
    session_role role, std::shared_ptr<t105::gate_store_state> const& st, std::uint32_t logout_ms) {
    return std::make_unique<t106::GiveUpRig>(
        role, t106::GiveUpParams{.logout_ms = logout_ms}, [st](SessionConfig& c) {
            c.reset_on_logout = true;
            c.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        });
}

// The mark's bound T on the give-up cells: after G (L + 2T or L + 3T with GiveUpParams' 10 s
// threshold), so the bound has not acknowledged by G.
constexpr std::uint32_t kGiveUpMarkT = 40000;

// Row D11c: the TestRequest written at L + T, unanswered, the give-up at G. The give-up's claim
// moves the mark; its leaf writes the Logout, its tail resets.
void claimed_by_give_up(session_role role, bool vetoed, std::optional<t107::O5>* out = nullptr) {
    SCOPED_TRACE(std::string{role_name(role)} + (vetoed ? ", vetoed" : ""));
    auto const st = std::make_shared<t105::gate_store_state>();
    auto const rp = give_up_rig(role, st, kGiveUpMarkT);
    auto& r = *rp;
    if (vetoed) r.d.app->refuse_admin_type = "5";
    ASSERT_TRUE(r.d.to_active()) << "setup";
    auto const mark = r.d.bw->recorded.size();
    auto const ev = t107::mark_reset_events(r.session());
    int const lo_before = r.d.app->logouts;
    (void)r.d.s.feed(r.d.s.logout(5));
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 1) << "setup: no pending mark";
    auto const l = r.last_inbound();
    r.at(l + r.threshold());
    ASSERT_EQ(r.completed_since("1", mark), 1U) << "setup: no TestRequest at L + T";
    auto const g = t106::give_up_instant_written(l, r.threshold(), l + r.threshold());
    r.at(g);
    EXPECT_EQ(r.records(), 1U) << "no give-up record at G";
    EXPECT_EQ(session_test_access::peer_logout_phase(r.session()), 0)
        << "the give-up did not claim the mark";
    auto const frames = r.completed_frames(mark);
    t107::O5 got;
    got.R = gate_out_in(*st);
    got.ev = t107::reset_events_since(r.session(), ev);
    got.fA = r.d.app->from_admin_logouts;
    got.on_logout = r.d.app->logouts - lo_before;
    read_w_rj(frames, got);
    got.end = r.d.s.state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                       : t107::ending::stays_active;
    std::string const text = std::string{t106::kGiveUpTextPrefix} + r.completed_field("1", 112);
    if (out != nullptr) *out = got;
    // Vetoed, no reset: NextNumOut is one past the last frame written.
    auto const out_unchanged = r.last_written_seq() + 1U;
    t107::expect_o5(got,
                    t107::O5{.R = vetoed ? std::pair<seqnum_t, seqnum_t>{out_unchanged, 2U}
                                         : std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 1,
                             .W = t107::written::text,
                             .text = text,
                             .Rj = vetoed ? 1U : 0U,
                             .rj_ref = vetoed ? "5" : "",
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 0},
                    vetoed ? "ClaimedByGiveUp Vetoed" : "ClaimedByGiveUp");
    EXPECT_EQ(reject_reasons(frames), vetoed ? "99;" : "")
        << "the owed Reject's SessionRejectReason(373)";
    if (vetoed) {
        std::vector<std::string> types;
        for (auto const& f : frames) types.push_back(t107::field(f, 35));
        EXPECT_TRUE(types.size() >= 2U && types[types.size() - 2] == "5" && types.back() == "3")
            << "the Reject does not follow the give-up's Logout";
    }
}

TEST(TooHighLogout107, ClaimedByGiveUp_Resets) {
    for (auto const role : kRoles) claimed_by_give_up(role, false);
}
TEST(TooHighLogout107, ClaimedByGiveUp_Vetoed_RejectAfterItsLogout_NoReset) {
    for (auto const role : kRoles) claimed_by_give_up(role, true);
}

// Row D11d: EmitNumber106.GiveUpWhileNumbered_WritesTheLogout's window. The loop's TestRequest
// waits for its number at the held lock; the connection bound decides the give-up at G (owner
// taken); the mark's bound wakes at T, after G, finds the owner held and refuses its claim: the
// hand-off. Released, the give-up's leaf numbers and writes the Logout in flight.
// The cell needs a store on which the give-up's Logout is written after the release; check a store
// change by printing r.completed_types(mark) after the release. This one is an unbounded
// MemoryStore, read through next_seqnum. It is not persistent, so the session persists no inbound
// advance into it: its NextNumIn reads 1 with or without a reset, and its NextNumOut does not
// follow every frame written. The reset reads {1, 1}; "no reset" reads the store as it was before
// the release, with the manager's numbers read beside it.
void bound_claim_refused(session_role role, bool vetoed, std::optional<t107::O5>* out = nullptr) {
    SCOPED_TRACE(std::string{role_name(role)} + (vetoed ? ", vetoed" : ""));
    t106::ManagerHold hold;
    t106::GiveUpRig r{role, t106::GiveUpParams{.logout_ms = kGiveUpMarkT}, [](SessionConfig& c) {
                          c.reset_on_logout = true;
                          c.store_factory = std::make_shared<fixpp::session::MemoryStoreFactory>(
                              fixpp::session::MemoryStore::Config{
                                  .policy = fixpp::session::capacity_policy::unbounded});
                      }};
    t106::HoldRelease const releaser{hold, r.d.s};
    if (vetoed) r.d.app->refuse_admin_type = "5";
    ASSERT_TRUE(r.d.to_active()) << "setup";
    auto const ev = t107::mark_reset_events(r.session());
    int const lo_before = r.d.app->logouts;
    (void)r.d.s.feed(r.d.s.logout(5));
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 1) << "setup: no pending mark";
    auto const t0 = r.now();
    auto const l = r.last_inbound();
    ASSERT_TRUE(t106::take_manager_lock(r, hold)) << "setup: the holder did not take the lock";
    auto const mark = r.d.bw->recorded.size();
    r.at(l + r.threshold());
    ASSERT_TRUE(session_test_access::emit_in_flight(r.session()))
        << "setup: the loop's TestRequest is not in flight at its instant";
    auto const g = t106::give_up_instant_emit_not_returned(l, r.threshold());
    r.at(g);
    ASSERT_EQ(r.records(), 1U) << "setup: no give-up record at G";
    auto const t = t0 + std::chrono::milliseconds{kGiveUpMarkT};
    ASSERT_LT(g, t) << "setup: the mark's bound T is not after G";
    r.at(t);
    // Setup witnesses before the release: the bound's claim refused, the session Active, no
    // Logout started since the hold.
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 0)
        << "setup: the mark's bound did not wake and refuse its claim";
    ASSERT_EQ(r.d.s.state(), fsm_state::Active)
        << "setup: the session left Active before the release";
    ASSERT_EQ(r.started_since("5", mark), 0U) << "setup: a Logout was started during the hold";
    ASSERT_FALSE(r.d.closed()) << "setup: the transport was closed before the release";
    auto const r_before_release = out_in(t104::read_store_numbers(
        session_test_access::store(r.session()), r.d.s, t104::kReleaseBudget));
    hold.release();
    r.d.s.drain();
    {
        std::string types;
        for (auto const& ty : r.completed_types(mark)) types += ty + ";";
        SCOPED_TRACE("completed since the hold: " + types + " state " +
                     std::string{rgs::state_name(r.d.s.state())} +
                     (r.d.closed() ? ", closed" : ", open"));
        EXPECT_EQ(r.completed_since("5", mark), 1U) << "the give-up's Logout was not written";
    }
    EXPECT_TRUE(hold.done) << "the holder did not end";
    auto const frames = r.completed_frames(mark);
    t107::O5 got;
    got.R = out_in(t104::read_store_numbers(session_test_access::store(r.session()), r.d.s,
                                            t104::kReleaseBudget));
    got.ev = t107::reset_events_since(r.session(), ev);
    got.fA = r.d.app->from_admin_logouts;
    got.on_logout = r.d.app->logouts - lo_before;
    read_w_rj(frames, got);
    got.end = r.d.s.state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                       : t107::ending::stays_active;
    EXPECT_TRUE(got.text.starts_with(t106::kGiveUpTextPrefix) &&
                got.text.size() > t106::kGiveUpTextPrefix.size())
        << "the Logout in flight's Text: " << got.text;
    // Vetoed, no reset: the store reads as before the release, and the manager's NextNumOut is
    // one past the last frame written, its NextNumIn 2.
    if (vetoed) {
        auto const m = t104::manager_numbers(r.session());
        EXPECT_EQ(m.out, r.last_written_seq() + 1U) << "the manager's NextNumOut";
        EXPECT_EQ(m.in, 2U) << "the manager's NextNumIn";
    }
    ASSERT_TRUE(r_before_release.has_value()) << "the store could not be read before the release";
    if (out != nullptr) *out = got;
    t107::expect_o5(
        got,
        t107::O5{.R = vetoed ? *r_before_release : std::pair<seqnum_t, seqnum_t>{1U, 1U},
                 .fA = 1,
                 .W = t107::written::text,
                 .text = got.text,
                 .Rj = vetoed ? 1U : 0U,
                 .rj_ref = vetoed ? "5" : "",
                 .end = t107::ending::eof_at_once,
                 .on_logout = 1,
                 .ev = 0},
        vetoed ? "BoundClaimRefused Vetoed" : "BoundClaimRefused");
    EXPECT_EQ(reject_reasons(frames), vetoed ? "99;" : "")
        << "the owed Reject's SessionRejectReason(373)";
}

TEST(TooHighLogout107, BoundClaimRefused_LogoutInFlight_Resets) {
    for (auto const role : kRoles) bound_claim_refused(role, false);
}
TEST(TooHighLogout107, BoundClaimRefused_Vetoed_RejectAfterTheLogoutInFlight_NoReset) {
    for (auto const role : kRoles) bound_claim_refused(role, true);
}

// ── T106: row D11e, the resent Logout at NextNumIn claims the vetoed mark ──────────────
// Ruling R16 (claim-ok: a ruling id).

// The peer's GapFill brings NextNumIn to S, then it resends its Logout at S. fixpp's confirming
// Logout at 3, the one Reject (RefSeqNum(45) = S) at 4; NextNumIn advanced by one, to 6. The
// store's NextNumIn is the durable count of persisted advances (the GapFill's +1 and the Logout's
// +1 from 2; the GapFill's jump is not persisted), so it reads 4.
void claimed_by_in_sequence_vetoed(session_role role, bool second_rejects) {
    SCOPED_TRACE(std::string{role_name(role)} + (second_rejects ? ", both reject" : ""));
    High107 h{role, kMarkT};
    reject_while_pending(
        h, second_rejects ? t107::logout_answer::reject : t107::logout_answer::accept);
    ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
    ASSERT_TRUE(set_mark(h)) << "setup: no pending mark with its ResendRequest";
    (void)h.s.feed(h.s.gap_fill(2, 5));
    ASSERT_EQ(h.s.next_in(), 5U) << "setup: the GapFill did not bring NextNumIn to S";
    ASSERT_EQ(h.phase(), 1) << "setup: the mark is not pending at the resent Logout";
    auto const r = h.s.feed(h.s.logout(5));
    auto const got =
        h.read(t107::ending::eof_at_once, r.has_value() && h.s.state() == fsm_state::Disconnected);
    t107::expect_o5(
        got,
        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{5U, 4U},
                 .fA = 2,
                 .W = t107::written::plain,
                 .text = {},
                 .Rj = 1,
                 .rj_ref = "5",
                 .end = t107::ending::eof_at_once,
                 .on_logout = 1,
                 .ev = 1},
        second_rejects ? "ClaimedByInSequenceLogout BothReject" : "ClaimedByInSequenceLogout");
    EXPECT_EQ(reject_reasons(h.s.of_type("3", h.mark)), "99;")
        << "the claimed mark's Reject's SessionRejectReason(373)";
    EXPECT_EQ(h.types_since_mark(), "2;5;3;") << "the ResendRequest, the Logout, then one Reject";
    EXPECT_EQ(h.s.next_in(), 6U) << "NextNumIn was not advanced by one";
}

TEST(TooHighLogout107, ClaimedByInSequenceLogout_Vetoed_SecondDeliveryAccepts_OneRejectNoReset) {
    for (auto const role : kRoles) claimed_by_in_sequence_vetoed(role, false);
}
TEST(TooHighLogout107, ClaimedByInSequenceLogout_Vetoed_SecondDeliveryRejects_OneRejectNoReset) {
    for (auto const role : kRoles) claimed_by_in_sequence_vetoed(role, true);
}

// ── T106a: the receipt sub-arm claims the mark (data-model E-13's sub-arm row) ──
// Ruling R19 (claim-ok: a ruling id).

enum class sub_arm_veto : std::uint8_t { none, mark_only, both };

// Row D5 with a mark: the too-low Logout at 1 through Arm B.
void claimed_by_too_low(session_role role, sub_arm_veto v) {
    SCOPED_TRACE(std::string{role_name(role)} + ", veto " + std::to_string(static_cast<int>(v)));
    High107 h{role, kMarkT};
    if (v != sub_arm_veto::none) {
        reject_while_pending(
            h, v == sub_arm_veto::both ? t107::logout_answer::reject : t107::logout_answer::accept);
    }
    ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
    ASSERT_TRUE(set_mark(h)) << "setup: no pending mark with its ResendRequest";
    auto const r = h.s.feed(h.s.logout(1));
    auto const got =
        h.read(t107::ending::eof_at_once, r.has_value() && h.s.state() == fsm_state::Disconnected);
    EXPECT_EQ(h.phase(), 0) << "the sub-arm did not claim the mark";
    // The ResendRequest at 2 and the too-low Logout at 3; each Reject then takes the next number.
    seqnum_t const rejects =
        v == sub_arm_veto::none ? 0U : (v == sub_arm_veto::mark_only ? 1U : 2U);
    t107::expect_o5(
        got,
        t107::O5{.R = v == sub_arm_veto::none ? std::pair<seqnum_t, seqnum_t>{1U, 1U}
                                              : std::pair<seqnum_t, seqnum_t>{4U + rejects, 2U},
                 .fA = 2,
                 .W = t107::written::text,
                 .text = std::string{kTooLow21},
                 .Rj = rejects,
                 .rj_ref = v == sub_arm_veto::none ? "" : "5",
                 .end = t107::ending::eof_at_once,
                 .on_logout = 1,
                 .ev = 1},
        "ClaimedByTooLowLogout");
    EXPECT_EQ(reject_reasons(h.s.of_type("3", h.mark)),
              v == sub_arm_veto::none ? "" : (v == sub_arm_veto::mark_only ? "99;" : "99;99;"))
        << "the Rejects' SessionRejectReason(373)";
    if (v == sub_arm_veto::both) {
        EXPECT_EQ(reject_refs_since(h.s, h.mark), "5;1;") << "the Rejects' RefSeqNum(45), in order";
    }
}

TEST(TooHighLogout107, ClaimedByTooLowLogout_Resets) {
    for (auto const role : kRoles) claimed_by_too_low(role, sub_arm_veto::none);
}
TEST(TooHighLogout107, ClaimedByTooLowLogout_Vetoed_RejectAfterItsLogout_NoReset) {
    for (auto const role : kRoles) claimed_by_too_low(role, sub_arm_veto::mark_only);
}
TEST(TooHighLogout107, ClaimedByTooLowLogout_BothReject_TwoRejectsInOrder_NoReset) {
    for (auto const role : kRoles) claimed_by_too_low(role, sub_arm_veto::both);
}

// ── T167 / ruling R45 (3)(a): the best-effort Reject's toAdmin throws (claim-ok: a ruling id) ──
// 036 ARM-1's throw arm of the Reject leaf: Disconnected and app_callback_threw, the Reject not
// transmitted, and the route returns that error at once, so no step after its Reject runs. The
// seam is set after the scene's last frame before the stimulus, so it throws at the Reject under
// test; each cell reads that Reject's toAdmin call. A vetoed mark or a rejecting fromAdmin owes no
// reset, so R is not {1, 1}.

// The frame's handling returned app_callback_threw, the session is Disconnected, and the Reject's
// toAdmin was called once since `rj_to_admin_before`.
void expect_reject_to_admin_threw(High107& h, fixpp::core::expected_t<void> const& r,
                                  int rj_to_admin_before) {
    EXPECT_FALSE(r.has_value()) << "the frame's handling returned success";
    if (!r.has_value()) {
        EXPECT_EQ(r.error(), fixpp::core::error::app_callback_threw);
    }
    EXPECT_EQ(h.s.state(), fsm_state::Disconnected);
    EXPECT_EQ(h.app->to_admin_count("3") - rj_to_admin_before, 1)
        << "the Reject's toAdmin was not called once";
    EXPECT_NE(gate_out_in(*h.st), (t107::StoreReading{{1U, 1U}})) << "a reset";
    EXPECT_EQ(h.app->logouts - h.lo_before, 1) << "onLogout not once";
}

// Row D11a vetoed: send_ending_logout_'s owed Reject, after the ending's Logout.
TEST(TooHighLogout107, ClaimedByLaterEnding_Vetoed_RejectToAdminThrows_AppCallbackThrew) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT};
        h.app->on_logout = t107::logout_answer::reject;
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        ASSERT_TRUE(set_mark(h)) << "setup: no pending mark with its ResendRequest";
        h.app->throw_on_reject_to_admin = true;
        int const rj_to_admin_before = h.app->to_admin_count("3");
        auto const r = h.s.feed(h.s.order(1));
        expect_reject_to_admin_threw(h, r, rj_to_admin_before);
        EXPECT_EQ(h.phase(), 0) << "the ending did not claim the mark";
        EXPECT_EQ(h.app->from_admin_count("5"), 1) << "fromAdmin other than the mark's receipt";
        EXPECT_EQ(h.types_since_mark(), "2;5;")
            << "the ResendRequest and the ending's Logout; the Reject is not transmitted";
    }
}

// Row D5 claiming a vetoed mark: the receipt sub-arm's Reject for the mark, after its Logout and
// before step 3's event and step 4's fromAdmin.
TEST(TooHighLogout107, ClaimedByTooLowLogout_Vetoed_RejectToAdminThrows_AppCallbackThrew) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT};
        reject_while_pending(h);
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        ASSERT_TRUE(set_mark(h)) << "setup: no pending mark with its ResendRequest";
        h.app->throw_on_reject_to_admin = true;
        int const rj_to_admin_before = h.app->to_admin_count("3");
        auto const r = h.s.feed(h.s.logout(1));
        expect_reject_to_admin_threw(h, r, rj_to_admin_before);
        EXPECT_EQ(h.phase(), 0) << "the sub-arm did not claim the mark";
        EXPECT_EQ(h.app->from_admin_count("5"), 1) << "step 4's fromAdmin ran";
        EXPECT_EQ(t107::reset_events_since(*h.s.session, h.ev), 0U) << "step 3's event was emitted";
        EXPECT_EQ(h.types_since_mark(), "2;5;")
            << "the ResendRequest and the too-low Logout; the Reject is not transmitted";
    }
}

// Row D5, fromAdmin rejecting: the receipt sub-arm's Reject (RefSeqNum(45) the frame's), after
// step 3's event and step 4's fromAdmin.
TEST(TooLowPeerLogout107, FromAdminRejects_RejectToAdminThrows_AppCallbackThrew) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT};
        h.app->on_logout = t107::logout_answer::reject;
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        h.app->throw_on_reject_to_admin = true;
        int const rj_to_admin_before = h.app->to_admin_count("3");
        auto const r = h.s.feed(h.s.logout(1));
        expect_reject_to_admin_threw(h, r, rj_to_admin_before);
        EXPECT_EQ(h.app->logout_rejections_returned, 1) << "fromAdmin did not return its rejection";
        EXPECT_EQ(h.app->from_admin_count("5"), 1);
        EXPECT_EQ(t107::reset_events_since(*h.s.session, h.ev), 1U) << "step 3's event";
        EXPECT_EQ(h.types_since_mark(), "5;")
            << "the too-low Logout; the Reject is not transmitted";
    }
}

// Row D11e: the resent Logout at NextNumIn claims the vetoed mark; on_inbound_active_logout_'s
// Reject for the mark, after fixpp's confirming Logout.
TEST(TooHighLogout107, ClaimedByInSequenceLogout_Vetoed_RejectToAdminThrows_AppCallbackThrew) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT};
        reject_while_pending(h);
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        ASSERT_TRUE(set_mark(h)) << "setup: no pending mark with its ResendRequest";
        (void)h.s.feed(h.s.gap_fill(2, 5));
        ASSERT_EQ(h.s.next_in(), 5U) << "setup: the GapFill did not bring NextNumIn to S";
        ASSERT_EQ(h.phase(), 1) << "setup: the mark is not pending at the resent Logout";
        h.app->throw_on_reject_to_admin = true;
        int const rj_to_admin_before = h.app->to_admin_count("3");
        auto const r = h.s.feed(h.s.logout(5));
        expect_reject_to_admin_threw(h, r, rj_to_admin_before);
        EXPECT_EQ(h.app->from_admin_count("5"), 2)
            << "fromAdmin for the mark and the resent Logout";
        EXPECT_EQ(h.types_since_mark(), "2;5;")
            << "the ResendRequest and the confirming Logout; the Reject is not transmitted";
        // 107 ruling R46 (3) (claim-ok: a ruling id): a reading pin, the store's reading taken at
        // the head, not a contract clause. This exit returns before 029 T010's persist of
        // NextNumIn; fixpp#744 asks what the value should be.
        EXPECT_EQ(gate_out_in(*h.st), (t107::StoreReading{{4U, 3U}})) << "D11e's reading pin";
    }
}

// ── T167 / ruling R46 (1): row D9 with no clock (claim-ok: a ruling id) ─────────────────────
// The Session is given no clock (rgs::Options::with_clock false), so no mark is set (data-model
// E-10) and the too-high Logout is acknowledged at once (row D9); fromAdmin rejects. The cell pins
// what 107 adds on this route: the Reject after the reply, its RefSeqNum(45) and
// SessionRejectReason(373), and no reset. SendingTime(52) is not read: a Session with no clock
// writes it with an empty value on every frame, a condition the base has, which fixpp#745 owns.
TEST(TooHighLogout107, ImmediateAck_NoClock_FromAdminRejects_RejectAfterReply_NoReset) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT, true, /*with_clock=*/false};
        h.app->on_logout = t107::logout_answer::reject;
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        auto const r = h.s.feed(h.s.logout(5));
        EXPECT_TRUE(r.has_value()) << "the frame's handling returned an error";
        EXPECT_EQ(h.phase(), 0) << "a mark was set without a clock";
        EXPECT_EQ(h.app->logout_rejections_returned, 1) << "fromAdmin did not return its rejection";
        EXPECT_EQ(h.types_since_mark(), "5;3;") << "the reply, then the Reject";
        auto const rejects = h.s.of_type("3", h.mark);
        EXPECT_EQ(rejects.size(), 1U) << "not one Reject written after the mark";
        if (!rejects.empty()) {
            EXPECT_EQ(t107::field(rejects.front(), 45), "5") << "the Reject's RefSeqNum(45)";
            // 108 D2: the veto's app_do_not_send, which the reason map does not name.
            EXPECT_EQ(t107::field(rejects.front(), 373), "99")
                << "the Reject's SessionRejectReason(373)";
        }
        EXPECT_NE(gate_out_in(*h.st), (t107::StoreReading{{1U, 1U}})) << "a reset";
        EXPECT_EQ(h.s.state(), fsm_state::Disconnected);
    }
}

// Rows D8b and D8a with a mark: the mark set on route (a), its bound T past the gap's deadline
// (rgs::kGapBound after fixpp's ResendRequest), then the peer's second Logout at the deadline.
constexpr std::uint32_t kPastTheDeadlineT = 90000;
static_assert(std::chrono::milliseconds{kPastTheDeadlineT} >
                  std::chrono::milliseconds{rgs::kGapBound},
              "the mark's bound T is not past the gap deadline");

void at_the_gap_deadline_with_a_mark(session_role role, std::uint32_t logout_seq, bool vetoed) {
    SCOPED_TRACE(std::string{role_name(role)} + ", Logout at " + std::to_string(logout_seq) +
                 (vetoed ? ", vetoed" : ""));
    High107 h{role, kPastTheDeadlineT};
    if (vetoed) reject_while_pending(h);
    ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
    ASSERT_TRUE(set_mark(h)) << "setup: no pending mark with its ResendRequest";
    h.s.pass(std::chrono::milliseconds{rgs::kGapBound});
    ASSERT_EQ(h.phase(), 1) << "setup: the mark is not pending at the gap deadline";
    ASSERT_EQ(h.s.state(), fsm_state::Active)
        << "setup: the session left Active before the deadline";
    auto const r = h.s.feed(h.s.logout(logout_seq));
    auto const got =
        h.read(t107::ending::eof_at_once, r.has_value() && h.s.state() == fsm_state::Disconnected);
    bool const too_low = logout_seq < 2U;
    // Vetoed, no reset: NextNumOut is one past the last frame written.
    auto const out_unchanged =
        h.s.sent.empty() ? seqnum_t{0}
                         : static_cast<seqnum_t>(std::stoul(t107::field(h.s.sent.back(), 34)) + 1U);
    t107::expect_o5(got,
                    t107::O5{.R = vetoed ? std::pair<seqnum_t, seqnum_t>{out_unchanged, 2U}
                                         : std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = too_low ? 2 : 1,
                             .W = t107::written::text,
                             .text = std::string{kDeadlineText2},
                             .Rj = vetoed ? 1U : 0U,
                             .rj_ref = vetoed ? "5" : "",
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 1},
                    "AtTheGapDeadline with a mark");
}

TEST(TooHighLogout107, AtTheGapDeadline_ClaimsPendingMark_NoSecondFromAdmin_Resets) {
    for (auto const role : kRoles) at_the_gap_deadline_with_a_mark(role, 7, false);
}
TEST(TooHighLogout107,
     AtTheGapDeadline_ClaimsPendingMark_Vetoed_RejectAfterTheDeadlineLogout_NoReset) {
    for (auto const role : kRoles) at_the_gap_deadline_with_a_mark(role, 7, true);
}
TEST(TooHighLogout107,
     AtTheGapDeadline_TooLowLogout_ClaimsPendingMark_Vetoed_RejectAfterTheDeadlineLogout_NoReset) {
    for (auto const role : kRoles) at_the_gap_deadline_with_a_mark(role, 1, true);
}

// ── T107 / T107a: rows D11f and U-13, endings that owe nothing ──────────────────────────────

// Connection 2 on a new Session over the same SessionConfig and gate_store_state; true at Active.
[[nodiscard]] bool second_connection(High107& h) {
    h.s.session = std::make_unique<fixpp::session::Session>(h.s.engine, h.s.cfg);
    auto open = asio::co_spawn(fixpp::test_support::session_executor_of(*h.s.session, h.s.ioc),
                               h.s.session->open(), asio::use_future);
    if (!h.s.pump_until([&] { return rgs::Scene::ready(open); }) || !open.get().has_value()) {
        return false;
    }
    h.s.drain();
    (void)h.s.feed(h.s.logon(2));
    return h.s.state() == fsm_state::Active;
}

// [guard] U-13: a frame with MsgSeqNum(34) 0 while the mark is pending ends the session silently;
// the numbers are kept, and nothing is owed to connection 2 (a new Session over the same store).
// 108 (B106, #738) FR-011 answers the CompID mismatch this cell used with Reject 9 and a Logout, so
// the stimulus is a silent ending 108 keeps (data-model E-1 step 10a), through the same
// end_session_silently_.
TEST(TooHighLogout107, SilentEndingWhilePending_NoOwedResetLater) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        High107 h{role, kMarkT};
        ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
        ASSERT_TRUE(set_mark(h)) << "setup: no pending mark with its ResendRequest";
        (void)h.s.feed(h.s.heartbeat(0));
        auto const got = h.read(t107::ending::eof_at_once, h.s.state() == fsm_state::Disconnected);
        // The ResendRequest at 2 brought NextNumOut to 3; NextNumIn 2 kept.
        t107::expect_o5(got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 2U},
                                 .fA = 1,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::eof_at_once,
                                 .on_logout = 1,
                                 .ev = 0},
                        "SilentEndingWhilePending, connection 1");
        // Connection 1's Session is closed before connection 2 replaces it, as an Engine closes
        // a session whose connection ended, so its pending mark's bound is joined first.
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*h.s.session, h.s.ioc),
                                  h.s.session->close(close_mode::terminal), asio::use_future);
        ASSERT_TRUE(h.s.pump_until([&] { return rgs::Scene::ready(fut); }))
            << "connection 1's close() did not return";
        EXPECT_EQ(gate_out_in(*h.st), (t107::StoreReading{{3U, 2U}}))
            << "connection 1's numbers after its close";
        ASSERT_TRUE(second_connection(h)) << "connection 2 did not reach Active";
        std::size_t const c2_mark = h.s.sent.size();
        h.s.pass(std::chrono::milliseconds{kMarkT} + 1s);
        EXPECT_EQ(h.s.count("5", c2_mark) + h.s.count("3", c2_mark), 0U)
            << "connection 2 wrote a Logout or a Reject: " << h.s.written(c2_mark);
        EXPECT_EQ(gate_out_in(*h.st), (t107::StoreReading{{4U, 3U}}))
            << "connection 2's store: the numbers kept, then its own Logon";
        EXPECT_EQ(h.app->from_admin_count("5"), 1)
            << "a fromAdmin for the old mark on connection 2";
    }
}

// Ruling R20 (claim-ok: a ruling id): close(terminal) while the mark is pending reads no veto;
// connection 2, a new
// Session over the same store, ends with row D1's in-sequence Logout under the knob.
void terminal_close_then_in_sequence_logout(session_role role, bool vetoed) {
    SCOPED_TRACE(std::string{role_name(role)} + (vetoed ? ", vetoed" : ""));
    High107 h{role, kMarkT};
    if (vetoed) reject_while_pending(h);
    ASSERT_TRUE(h.start()) << "setup: Active at NextNumIn 2";
    ASSERT_TRUE(set_mark(h)) << "setup: no pending mark with its ResendRequest";
    auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*h.s.session, h.s.ioc),
                              h.s.session->close(close_mode::terminal), asio::use_future);
    ASSERT_TRUE(h.s.pump_until([&] { return rgs::Scene::ready(fut); })) << "close() did not return";
    h.s.drain();
    auto const got = h.read(t107::ending::eof_at_once, h.s.state() == fsm_state::Disconnected);
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 2U},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 0},
                    "TerminalCloseWhilePending, connection 1");
    ASSERT_TRUE(second_connection(h)) << "connection 2 did not reach Active";
    h.take_marks();
    int const fa_before = h.app->from_admin_count("5");
    auto const r = h.s.feed(h.s.logout(3));
    auto got2 =
        h.read(t107::ending::eof_at_once, r.has_value() && h.s.state() == fsm_state::Disconnected);
    got2.fA = h.app->from_admin_count("5") - fa_before;
    t107::expect_o5(got2,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 1,
                             .W = t107::written::plain,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 1},
                    "TerminalCloseWhilePending, connection 2");
}

TEST(TooHighLogout107,
     TerminalCloseWhilePending_Unvetoed_NothingWritten_ThenInSequenceLogoutResets) {
    for (auto const role : kRoles) terminal_close_then_in_sequence_logout(role, false);
}
TEST(TooHighLogout107, TerminalCloseWhilePending_Vetoed_NothingWritten_ThenInSequenceLogoutResets) {
    for (auto const role : kRoles) terminal_close_then_in_sequence_logout(role, true);
}

// ════════════════════════════════════════════════════════════════════════════════════════
// Phase 8 slice 3 (US4 part c): a claiming Logout that never gets its MsgSeqNum (tasks.md T106c,
// T106d; data-model E-13's keying, ruling R27, claim-ok: a ruling id) and the endings that read no
// veto (T107a). Each cell names where the claiming Logout's writer stops: before its assignment
// point (a toAdmin throw, a failed assign, a Logout that does not fit), so the claim's record never
// becomes actionable and every consumer clears it with no reset and no Reject.
// ════════════════════════════════════════════════════════════════════════════════════════

// High107 whose peer is `peer`: the session rebuilt with it as TargetCompID, opened, the peer's
// Logon at 1 fed from it, then High107::start()'s readers and marks.
[[nodiscard]] bool start_with_peer(High107& h, std::string const& peer) {
    h.s.cfg.target_comp_id = peer;
    h.s.session = std::make_unique<fixpp::session::Session>(h.s.engine, h.s.cfg);
    auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*h.s.session, h.s.ioc),
                              h.s.session->open(), asio::use_future);
    if (!h.s.pump_until([&] { return rgs::Scene::ready(fut); }) || !fut.get().has_value()) {
        return false;
    }
    (void)h.s.feed(rgs::Scene::raw("A", 1, peer, h.s.sending_time(),
                                   "98=0\x01"
                                   "108=" +
                                       std::to_string(rgs::kHeartBtInt.count()) + "\x01"));
    if (h.s.state() != fsm_state::Active || h.s.next_in() != 2U) return false;
    h.app->read_store = [&h] { return gate_out_in(*h.st); };
    h.app->read_state = [&h] { return h.s.session->state(); };
    h.app->read_events = [&h] { return t107::reset_events(*h.s.session); };
    h.take_marks();
    h.app->own_logout_on_wire = [&h] { return h.s.count("5", h.mark) != 0U; };
    return true;
}

// close(graceful) after an ending that left the session Disconnected: it returns, writes nothing,
// adds no onLogout, and the store reads `want` at its return.
void expect_close_after_adds_nothing(High107& h, t107::StoreReading const& want, const char* site) {
    std::size_t const close_mark = h.s.sent.size();
    int const lo = h.app->logouts;
    auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*h.s.session, h.s.ioc),
                              h.s.session->close(close_mode::graceful), asio::use_future);
    EXPECT_TRUE(h.s.pump_until([&] { return rgs::Scene::ready(fut); }))
        << site << ": close(graceful) did not return";
    h.s.drain();
    EXPECT_EQ(gate_out_in(*h.st), want) << site << ": R at close(graceful)'s return";
    EXPECT_EQ(h.s.written(close_mark), "nothing") << site << ": close(graceful) wrote a frame";
    EXPECT_EQ(h.app->logouts, lo) << site << ": close(graceful) added an onLogout";
}

// ── T106c / T106d: row D11a, the ending's Logout stops before its assignment point ─────────

enum class leaf_stop : std::uint8_t { to_admin_throws, does_not_fit };

// The mark at 5 (fixpp's ResendRequest at 2), then Arm B on a too-low order at 1: the ending
// claims the mark in send_ending_logout_, and its leaf stops before its assignment point. The
// ResendRequest at 2 brought NextNumOut to 3; NextNumIn 2 kept.
void claimed_by_later_ending_unnumbered(session_role role, leaf_stop how, bool vetoed) {
    SCOPED_TRACE(std::string{role_name(role)} +
                 (how == leaf_stop::to_admin_throws ? ", toAdmin throws" : ", does not fit") +
                 (vetoed ? ", vetoed" : ""));
    High107 h{role, kMarkT};
    // The mark's receipt is the scene's only delivery of an inbound Logout to fromAdmin (Arm B
    // on an order makes none), so rejecting every Logout rejects the mark's.
    if (vetoed) h.app->on_logout = t107::logout_answer::reject;
    std::string peer = "TW";
    if (how == leaf_stop::does_not_fit) {
        std::size_t const len = overflowing_length(kTooLow21, h.s.sending_time());
        ASSERT_NE(len, 0U) << "setup: no TargetCompID length fits the Logon and not the Logout";
        peer = std::string(len, 'P');
    }
    ASSERT_TRUE(how == leaf_stop::to_admin_throws ? h.start() : start_with_peer(h, peer))
        << "setup: Active at NextNumIn 2";
    (void)h.s.feed(rgs::Scene::raw("5", 5, peer, h.s.sending_time()));
    ASSERT_TRUE(h.phase() == 1 && h.s.count("2", h.mark) == 1U && h.s.state() == fsm_state::Active)
        << "setup: no pending mark with its ResendRequest: " << h.s.written(h.mark);
    if (how == leaf_stop::to_admin_throws) h.app->throw_on_logout_to_admin = true;
    auto const r =
        h.s.feed(rgs::Scene::raw("D", 1, peer, h.s.sending_time(), rgs::Scene::order_fields(1)));
    bool const returned_as_named =
        how == leaf_stop::to_admin_throws
            ? (!r.has_value() && r.error() == fixpp::core::error::app_callback_threw)
            : r.has_value();
    auto const end = how == leaf_stop::to_admin_throws ? t107::ending::app_callback_threw
                                                       : t107::ending::eof_at_once;
    auto const got = h.read(end, returned_as_named && h.s.state() == fsm_state::Disconnected);
    EXPECT_EQ(h.phase(), 0) << "the ending did not claim the mark";
    if (vetoed) {
        EXPECT_EQ(h.app->logout_rejections_returned, 1) << "the mark's fromAdmin did not reject";
    }
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 2U},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = end,
                             .on_logout = 1,
                             .ev = 0},
                    "ClaimedByLaterEnding, the Logout unnumbered");
    EXPECT_EQ(h.types_since_mark(), "2;") << "the ResendRequest alone";
    expect_close_after_adds_nothing(h, t107::StoreReading{{3U, 2U}}, "the following close");
}

TEST(TooHighLogout107, ClaimedByLaterEnding_ToAdminThrows_NoReset_CloseAfterNoReset) {
    for (auto const role : kRoles) {
        claimed_by_later_ending_unnumbered(role, leaf_stop::to_admin_throws, false);
    }
}
TEST(TooHighLogout107, ClaimedByLaterEnding_LogoutDoesNotFit_NoReset) {
    for (auto const role : kRoles) {
        claimed_by_later_ending_unnumbered(role, leaf_stop::does_not_fit, false);
    }
}
TEST(TooHighLogout107, ClaimedByLaterEnding_Vetoed_ToAdminThrows_NoReject_NoReset) {
    for (auto const role : kRoles) {
        claimed_by_later_ending_unnumbered(role, leaf_stop::to_admin_throws, true);
    }
}

// ── T106d: row D11b, phase 1's Logout stops before its assignment point ──────────────────

enum class phase1_stop : std::uint8_t { to_admin_throws, assign_fails };

// On claimed_by_graceful_close's rig: close(graceful) claims the mark at its commit of closing,
// and phase 1's Logout stops in its writer (its toAdmin throws, or its assign fails at
// seqnum_max), which records Disconnected, so close() returns without waiting for its grace. The
// ResendRequest at 2 brought the store's NextNumOut to 3; NextNumIn 2.
void claimed_by_graceful_close_unnumbered(session_role role, phase1_stop how, bool vetoed) {
    SCOPED_TRACE(std::string{role_name(role)} +
                 (how == phase1_stop::to_admin_throws ? ", toAdmin throws" : ", assign fails") +
                 (vetoed ? ", vetoed" : ""));
    t104::Rol104 r{
        t104::Opts104{.role = role, .logout_timeout_ms = kWitnessGraceMs, .with_clock = true}};
    // The mark's receipt is the scene's only inbound Logout, so its only rejection.
    if (vetoed) r.app->logout_from_admin = t104::AdminCountingApp104::on_logout_from_admin::reject;
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    auto const mark = s.sent.size();
    auto const ev = t107::mark_reset_events(*s.session);
    (void)s.feed(s.logout(5));
    ASSERT_EQ(r.phase(), 1) << "setup: no pending mark";
    ASSERT_EQ(s.count("2", mark), 1U) << "setup: no ResendRequest: " << s.written(mark);
    auto& mgr = session_test_access::seqnum_mgr(*s.session);
    seqnum_t const next_in = mgr.next_inbound_unsafe();
    if (how == phase1_stop::to_admin_throws) {
        r.app->throw_on_logout_to_admin = true;
    } else {
        fixpp::session::seqnum_manager_test_access::set_counters(mgr, next_in,
                                                                 fixpp::session::seqnum_max);
    }
    int const to_admin_before = r.app->to_admin_count("5");
    r.spawn_close(close_mode::graceful);
    // Below the close grace (a real timer), so a close() that returned on the grace is a miss.
    bool const returned = s.pump_until([&] { return r.close_run.done; },
                                       std::chrono::milliseconds{kWitnessGraceMs} / 2);
    EXPECT_TRUE(returned) << "close() did not return before its grace";
    EXPECT_EQ(r.phase(), 0) << "close() did not claim the mark";
    EXPECT_EQ(r.app->to_admin_count("5") - to_admin_before, 1)
        << "phase 1's toAdmin was not called for its Logout";
    t107::O5 got;
    got.R = out_in(r.store_numbers(t104::store_kind::hooked));
    got.ev = t107::reset_events_since(*s.session, ev);
    got.fA = r.app->from_admin_count("5");
    got.on_logout = r.app->on_logout_calls;
    read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
    got.end = returned && s.state() == fsm_state::Disconnected ? t107::ending::close_after_wait
                                                               : t107::ending::stays_active;
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 2U},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 0},
                    "ClaimedByGracefulClose, phase 1's Logout unnumbered");
    if (how == phase1_stop::assign_fails) {
        // The manager is not reset either: it still holds the counters the cell set.
        auto const m = r.manager_numbers();
        EXPECT_EQ(m.out, fixpp::session::seqnum_max) << "the manager's NextNumOut";
        EXPECT_EQ(m.in, next_in) << "the manager's NextNumIn";
    }
    EXPECT_EQ(r.reset_tos().size(), 0U) << "a reset_to call";
}

TEST(TooHighLogout107, ClaimedByGracefulClose_ToAdminThrows_NoReset) {
    for (auto const role : kRoles) {
        claimed_by_graceful_close_unnumbered(role, phase1_stop::to_admin_throws, false);
    }
}
TEST(TooHighLogout107, ClaimedByGracefulClose_AssignFails_NoReset) {
    for (auto const role : kRoles) {
        claimed_by_graceful_close_unnumbered(role, phase1_stop::assign_fails, false);
    }
}
TEST(TooHighLogout107, ClaimedByGracefulClose_Vetoed_ToAdminThrows_NoReject_NoReset) {
    for (auto const role : kRoles) {
        claimed_by_graceful_close_unnumbered(role, phase1_stop::to_admin_throws, true);
    }
}

// ── T106c / T106d: row D11c, the give-up's Logout stops before its assignment point ────────

// A DirectApp toAdmin hook that throws for an outbound Logout(35=5) only, so the ResendRequest,
// the TestRequest and a Reject pass.
void throw_on_logout_to_admin(t106::GiveUpRig& r) {
    r.d.app->to_admin_hook = [](std::string_view m) {
        if (m == "5") throw std::runtime_error("GiveUpRig: toAdmin throws on the Logout");
    };
}

// close(graceful) on a GiveUpRig whose session the give-up ended: it returns, writes nothing
// and adds no onLogout; R (the GateStore) reads `want` at its return.
void expect_give_up_close_after_adds_nothing(t106::GiveUpRig& r, t105::gate_store_state& st,
                                             t107::StoreReading const& want, int lo_after,
                                             const char* site) {
    auto const mark = r.d.bw->recorded.size();
    auto fut = r.spawn(r.session().close(close_mode::graceful));
    EXPECT_TRUE(r.d.s.pump_until([&] { return rgs::Scene::ready(fut); }))
        << site << ": close(graceful) did not return";
    r.d.s.drain();
    EXPECT_EQ(gate_out_in(st), want) << site << ": R at close(graceful)'s return";
    EXPECT_EQ(r.d.bw->recorded.size(), mark) << site << ": close(graceful) started a write";
    EXPECT_EQ(r.d.app->logouts, lo_after) << site << ": close(graceful) added an onLogout";
}

// Row D11c on claimed_by_give_up's rig: the give-up claims the mark at G and its leaf's toAdmin
// throws, so the leaf records Disconnected and returns app_callback_threw; the give-up's tail
// finds the record not actionable. R is read after the liveness loop's exit and again at a
// following close(graceful)'s return.
void claimed_by_give_up_to_admin_throws(session_role role, bool vetoed) {
    SCOPED_TRACE(std::string{role_name(role)} + (vetoed ? ", vetoed" : ""));
    auto const st = std::make_shared<t105::gate_store_state>();
    auto const rp = give_up_rig(role, st, kGiveUpMarkT);
    auto& r = *rp;
    if (vetoed) r.d.app->refuse_admin_type = "5";
    ASSERT_TRUE(r.d.to_active()) << "setup";
    auto const mark = r.d.bw->recorded.size();
    auto const ev = t107::mark_reset_events(r.session());
    int const lo_before = r.d.app->logouts;
    (void)r.d.s.feed(r.d.s.logout(5));
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 1) << "setup: no pending mark";
    throw_on_logout_to_admin(r);
    auto const l = r.last_inbound();
    r.at(l + r.threshold());
    ASSERT_EQ(r.completed_since("1", mark), 1U) << "setup: no TestRequest at L + T";
    auto const g = t106::give_up_instant_written(l, r.threshold(), l + r.threshold());
    int const to_admin_before = r.d.app->to_admin_count("5");
    r.at(g);
    EXPECT_EQ(r.records(), 1U) << "no give-up record at G";
    EXPECT_EQ(session_test_access::peer_logout_phase(r.session()), 0)
        << "the give-up did not claim the mark";
    EXPECT_EQ(r.d.app->to_admin_count("5") - to_admin_before, 1)
        << "the give-up's toAdmin was not called for its Logout";
    EXPECT_EQ(session_test_access::liveness_count(r.session()), 0)
        << "the liveness loop did not exit";
    // No reset: NextNumOut is one past the last frame written, NextNumIn 2.
    auto const out_unchanged = r.last_written_seq() + 1U;
    t107::O5 got;
    got.R = gate_out_in(*st);
    got.ev = t107::reset_events_since(r.session(), ev);
    got.fA = r.d.app->from_admin_logouts;
    got.on_logout = r.d.app->logouts - lo_before;
    read_w_rj(r.completed_frames(mark), got);
    got.end = r.d.s.state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                       : t107::ending::stays_active;
    t107::expect_o5(
        got,
        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{out_unchanged, 2U},
                 .fA = 1,
                 .W = t107::written::none,
                 .text = {},
                 .Rj = 0,
                 .rj_ref = {},
                 .end = t107::ending::eof_at_once,
                 .on_logout = 1,
                 .ev = 0},
        vetoed ? "ClaimedByGiveUp Vetoed ToAdminThrows" : "ClaimedByGiveUp ToAdminThrows");
    EXPECT_EQ(r.started_since("5", mark), 0U) << "a Logout's write was started";
    expect_give_up_close_after_adds_nothing(r, *st, t107::StoreReading{{out_unchanged, 2U}},
                                            r.d.app->logouts, "the following close");
}

TEST(TooHighLogout107, ClaimedByGiveUp_ToAdminThrows_NoReset_CloseAfterNoReset) {
    for (auto const role : kRoles) claimed_by_give_up_to_admin_throws(role, false);
}
TEST(TooHighLogout107, ClaimedByGiveUp_Vetoed_ToAdminThrows_NoReject_NoReset_CloseAfterNoReset) {
    for (auto const role : kRoles) claimed_by_give_up_to_admin_throws(role, true);
}

// ── T106d: row D11d's exits before the assignment point, on the give-up's Logout in flight ───

enum class in_flight_stop : std::uint8_t { to_admin_throws, assign_fails };

// bound_claim_refused's window and scene (an unbounded MemoryStore; the holder of the manager's
// lock): the bound's refused claim hands its outcome to the give-up's Logout in flight, whose leaf
// stops before its assignment point after the release. "No reset" reads the store as it was
// before the release, with the manager's numbers beside it.
void bound_claim_refused_unnumbered(session_role role, in_flight_stop how, bool vetoed) {
    SCOPED_TRACE(std::string{role_name(role)} +
                 (how == in_flight_stop::to_admin_throws ? ", toAdmin throws" : ", assign fails") +
                 (vetoed ? ", vetoed" : ""));
    t106::ManagerHold hold;
    t106::GiveUpRig r{role, t106::GiveUpParams{.logout_ms = kGiveUpMarkT}, [](SessionConfig& c) {
                          c.reset_on_logout = true;
                          c.store_factory = std::make_shared<fixpp::session::MemoryStoreFactory>(
                              fixpp::session::MemoryStore::Config{
                                  .policy = fixpp::session::capacity_policy::unbounded});
                      }};
    t106::HoldRelease const releaser{hold, r.d.s};
    if (vetoed) r.d.app->refuse_admin_type = "5";
    ASSERT_TRUE(r.d.to_active()) << "setup";
    auto const ev = t107::mark_reset_events(r.session());
    int const lo_before = r.d.app->logouts;
    (void)r.d.s.feed(r.d.s.logout(5));
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 1) << "setup: no pending mark";
    if (how == in_flight_stop::to_admin_throws) throw_on_logout_to_admin(r);
    auto const t0 = r.now();
    auto const l = r.last_inbound();
    ASSERT_TRUE(t106::take_manager_lock(r, hold)) << "setup: the holder did not take the lock";
    auto const mark = r.d.bw->recorded.size();
    auto& mgr = session_test_access::seqnum_mgr(r.session());
    seqnum_t const next_in = mgr.next_inbound_unsafe();
    if (how == in_flight_stop::assign_fails) {
        fixpp::session::seqnum_manager_test_access::set_counters(mgr, next_in,
                                                                 fixpp::session::seqnum_max);
    }
    r.at(l + r.threshold());
    ASSERT_TRUE(session_test_access::emit_in_flight(r.session()))
        << "setup: the loop's TestRequest is not in flight at its instant";
    auto const g = t106::give_up_instant_emit_not_returned(l, r.threshold());
    r.at(g);
    ASSERT_EQ(r.records(), 1U) << "setup: no give-up record at G";
    auto const t = t0 + std::chrono::milliseconds{kGiveUpMarkT};
    ASSERT_LT(g, t) << "setup: the mark's bound T is not after G";
    r.at(t);
    // Setup witnesses before the release, each fatal: a cut leaf or a bound that fires after the
    // release also reads no reset.
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 0)
        << "setup: the mark's bound did not wake and refuse its claim";
    ASSERT_EQ(r.d.s.state(), fsm_state::Active)
        << "setup: the session left Active before the release";
    ASSERT_EQ(r.started_since("5", mark), 0U) << "setup: a Logout was started during the hold";
    ASSERT_FALSE(r.d.closed()) << "setup: the transport was closed before the release";
    auto const r_before_release = out_in(t104::read_store_numbers(
        session_test_access::store(r.session()), r.d.s, t104::kReleaseBudget));
    int const to_admin_before = r.d.app->to_admin_count("5");
    hold.release();
    r.d.s.drain();
    // Setup witness after the release: the give-up's leaf reached its toAdmin.
    ASSERT_EQ(r.d.app->to_admin_count("5") - to_admin_before, 1)
        << "setup: toAdmin was not called for an outbound Logout after the release";
    EXPECT_TRUE(hold.done) << "the holder did not end";
    EXPECT_EQ(session_test_access::liveness_count(r.session()), 0)
        << "the liveness loop did not exit";
    t107::O5 got;
    got.R = out_in(t104::read_store_numbers(session_test_access::store(r.session()), r.d.s,
                                            t104::kReleaseBudget));
    got.ev = t107::reset_events_since(r.session(), ev);
    got.fA = r.d.app->from_admin_logouts;
    got.on_logout = r.d.app->logouts - lo_before;
    read_w_rj(r.completed_frames(mark), got);
    got.end = r.d.s.state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                       : t107::ending::stays_active;
    ASSERT_TRUE(r_before_release.has_value()) << "the store could not be read before the release";
    t107::expect_o5(got,
                    t107::O5{.R = r_before_release,
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 0},
                    "BoundClaimRefused, the Logout in flight unnumbered");
    EXPECT_EQ(r.started_since("5", mark), 0U) << "a Logout's write was started";
    {
        // Not reset: a reset would leave the manager at {1, 1}. The loop's TestRequest takes its
        // number after the release, so NextNumOut is not read against the frames written.
        auto const m = t104::manager_numbers(r.session());
        if (how == in_flight_stop::assign_fails) {
            EXPECT_EQ(m.out, fixpp::session::seqnum_max) << "the manager's NextNumOut";
        } else {
            EXPECT_GT(m.out, 1U) << "the manager's NextNumOut";
        }
        EXPECT_EQ(m.in, next_in) << "the manager's NextNumIn";
    }
    // A following close(graceful): it writes nothing and adds no onLogout; R as before.
    auto const close_mark = r.d.bw->recorded.size();
    int const lo_after = r.d.app->logouts;
    auto fut = r.spawn(r.session().close(close_mode::graceful));
    EXPECT_TRUE(r.d.s.pump_until([&] { return rgs::Scene::ready(fut); }))
        << "close(graceful) did not return";
    r.d.s.drain();
    EXPECT_EQ(out_in(t104::read_store_numbers(session_test_access::store(r.session()), r.d.s,
                                              t104::kReleaseBudget)),
              *r_before_release)
        << "R at close(graceful)'s return";
    EXPECT_EQ(r.d.bw->recorded.size(), close_mark) << "close(graceful) started a write";
    EXPECT_EQ(r.d.app->logouts, lo_after) << "close(graceful) added an onLogout";
}

TEST(TooHighLogout107, BoundClaimRefused_GiveUpInFlight_ToAdminThrows_NoReset) {
    for (auto const role : kRoles) {
        bound_claim_refused_unnumbered(role, in_flight_stop::to_admin_throws, false);
    }
}
TEST(TooHighLogout107, BoundClaimRefused_GiveUpInFlight_AssignFails_NoReset) {
    for (auto const role : kRoles) {
        bound_claim_refused_unnumbered(role, in_flight_stop::assign_fails, false);
    }
}
TEST(TooHighLogout107, BoundClaimRefused_GiveUpInFlight_Vetoed_ToAdminThrows_NoReject_NoReset) {
    for (auto const role : kRoles) {
        bound_claim_refused_unnumbered(role, in_flight_stop::to_admin_throws, true);
    }
}

// ── T107a: Engine::stop() while the mark is pending (ruling R20, claim-ok: a ruling id) ─────

// Engine107 (a GateStore; App107), the knob on and reset_on_disconnect off: the too-high Logout
// at 5 sets the mark (fixpp's ResendRequest at 2), then Engine::stop(). The claim in
// note_engine_stop_ reads no veto: nothing is written, the numbers are kept.
void engine_stop_while_pending(session_role role, bool vetoed) {
    SCOPED_TRACE(std::string{role_name(role)} + (vetoed ? ", vetoed" : ""));
    Engine107 c;
    bool const setup = c.start_active(c.cfg(role, true));
    EXPECT_TRUE(setup) << "setup: Active";
    if (!setup) {
        c.rig.stop();
        return;
    }
    if (vetoed) {
        c.app->inside_logout_from_admin = [&c] {
            c.app->on_logout = session_test_access::peer_logout_phase(*c.sess) == 1
                                   ? t107::logout_answer::reject
                                   : t107::logout_answer::accept;
        };
    }
    c.mark = c.rig.peer.received.size();
    int const lo_before = c.app->logouts;
    auto const ev = t107::mark_reset_events(*c.sess);
    c.rig.peer.send(c.rig.msg("5", 5));
    bool const pending = c.rig.run_until([&c] {
        return !pr::frames_of_type(c.wire_since(c.mark), "2").empty() &&
               session_test_access::peer_logout_phase(*c.sess) == 1;
    });
    EXPECT_TRUE(pending) << "setup: no pending mark with its ResendRequest";
    c.rig.stop();
    t107::O5 got;
    got.R = c.store();
    got.ev = t107::reset_events_since(*c.sess, ev);
    got.fA = c.app->from_admin_count("5");
    got.on_logout = c.app->logouts - lo_before;
    read_w_rj(all_frames(c.wire_since(c.mark)), got);
    got.end = c.sess->state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                         : t107::ending::stays_active;
    if (vetoed) {
        EXPECT_EQ(c.app->logout_rejections_returned, 1) << "the mark's fromAdmin did not reject";
    }
    // The ResendRequest at 2 brought NextNumOut to 3; NextNumIn 2 kept.
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 2U},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 0},
                    vetoed ? "EngineStopWhilePending Vetoed" : "EngineStopWhilePending");
}

TEST(TooHighLogout107, EngineStopWhilePending_Unvetoed_NothingWritten) {
    for (auto const role : kRoles) engine_stop_while_pending(role, false);
}
TEST(TooHighLogout107, EngineStopWhilePending_Vetoed_NothingWritten) {
    for (auto const role : kRoles) engine_stop_while_pending(role, true);
}

// ── T107a: a silent ending, then the in-place reconnect (T112's stale veto) ─────────────────

namespace rc103 = fixpp::test_support::t103_reconnect;

// ResendStateReconnect103.ArmD_MarkClearedAcrossAReconnectThroughDisconnected's route on its
// lifted Rig, the knob on and a GateStore: the mark at 5, a frame with MsgSeqNum(34) 0 ends
// connection 1 silently (108 (B106, #738) FR-011 answers the CompID mismatch this cell used with
// Reject 9 and a Logout; data-model E-1 step 10a's ending is kept), then Session::drive_reconnect()
// on the same Session (the install clears the mark's
// phase, not its veto), the peer's 141=Y acknowledgement, and row D1's in-sequence Logout at 2.
// A veto left over from connection 1's mark would read R kept and a Reject naming its S there.
void silent_ending_then_reconnect_in_place(bool vetoed) {
    SCOPED_TRACE(vetoed ? "vetoed" : "unvetoed");
    auto const st = std::make_shared<t105::gate_store_state>();
    rc103::Rig r;
    r.s.cfg.reset_on_logout = true;
    r.s.cfg.store_factory = std::make_shared<t105::GateStoreFactory>(st);
    r.s.session = std::make_unique<fixpp::session::Session>(r.s.engine, r.s.cfg);
    r.app->session = r.s.session.get();
    if (vetoed) {
        r.app->reject_logout = [&r] {
            return session_test_access::peer_logout_phase(*r.s.session) == 1;
        };
    }
    ASSERT_TRUE(r.open_to_active()) << "setup: Active";
    ASSERT_EQ(r.s.next_in(), 2U) << "setup: NextNumIn";
    auto const mark = r.s.sent.size();
    auto const ev1 = t107::mark_reset_events(*r.s.session);
    (void)r.s.feed(r.s.logout(5));
    ASSERT_EQ(session_test_access::peer_logout_phase(*r.s.session), 1) << "setup: no pending mark";
    ASSERT_EQ(r.s.count("2", mark), 1U) << "setup: no ResendRequest: " << r.s.written(mark);
    int const lo1 = static_cast<int>(r.app->logout_states.size());
    (void)r.s.feed(r.s.heartbeat(0));
    // Connection 1: the silent ending; the ResendRequest at 2 brought NextNumOut to 3, NextNumIn 2.
    t107::O5 got1;
    got1.R = gate_out_in(*st);
    got1.ev = t107::reset_events_since(*r.s.session, ev1);
    got1.fA = r.app->from_admin_logouts;
    got1.on_logout = static_cast<int>(r.app->logout_states.size()) - lo1;
    read_w_rj({r.s.sent.begin() + static_cast<std::ptrdiff_t>(mark), r.s.sent.end()}, got1);
    got1.end = r.s.state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                      : t107::ending::stays_active;
    t107::expect_o5(got1,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 2U},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 0},
                    "SilentEndingWhilePending, connection 1");
    if (vetoed) {
        EXPECT_EQ(r.app->logout_rejections, 1) << "the mark's fromAdmin did not reject";
    }
    ASSERT_EQ(r.s.state(), fsm_state::Disconnected) << "setup: connection 1 did not end";
    // Connection 2 on the same Session.
    auto const rc = r.reconnect();
    ASSERT_TRUE(rc.has_value()) << "drive_reconnect returned " << static_cast<int>(rc.error());
    (void)r.s.feed(r.ack(1, true));
    ASSERT_EQ(r.s.state(), fsm_state::Active) << "connection 2: " << r.after_mark_text();
    ASSERT_EQ(r.s.next_in(), 2U) << "connection 2's NextNumIn";
    auto const c2_from = r.after_mark().size();
    auto const ev2 = t107::mark_reset_events(*r.s.session);
    int const fa2 = r.app->from_admin_logouts;
    int const lo2 = static_cast<int>(r.app->logout_states.size());
    auto const res = r.s.feed(r.s.logout(2));
    auto const after = r.after_mark();
    t107::O5 got2;
    got2.R = gate_out_in(*st);
    got2.ev = t107::reset_events_since(*r.s.session, ev2);
    got2.fA = r.app->from_admin_logouts - fa2;
    got2.on_logout = static_cast<int>(r.app->logout_states.size()) - lo2;
    read_w_rj({after.begin() + static_cast<std::ptrdiff_t>(c2_from), after.end()}, got2);
    got2.end = res.has_value() && r.s.state() == fsm_state::Disconnected
                   ? t107::ending::eof_at_once
                   : t107::ending::stays_active;
    // onLogout fires once per Session (record_state_transition_'s onLogout_fired_ guard), and
    // connection 1's ending fired it, so connection 2's ending adds none.
    t107::expect_o5(got2,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 1,
                             .W = t107::written::plain,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 0,
                             .ev = 1},
                    "SilentEndingWhilePending, connection 2");
}

TEST(TooHighLogout107, SilentEndingWhilePending_Unvetoed_ReconnectInPlace_InSequenceLogoutResets) {
    silent_ending_then_reconnect_in_place(false);
}
TEST(TooHighLogout107, SilentEndingWhilePending_Vetoed_ReconnectInPlace_InSequenceLogoutResets) {
    silent_ending_then_reconnect_in_place(true);
}

// ════════════════════════════════════════════════════════════════════════════════════════
// T106b: a pending mark claimed by close(graceful) at its commit of closing, on its escalation
// readings (data-model E-13's D11b row, readings (i) and (ii)), the exits before the assignment
// point, the late assignment (row D11a), close's leave rule on its escalated paths (claim-ok: a
// ruling id, ruling R36 (3)) and phase 1's owner-test return after closing (claim-ok: a ruling
// id, ruling R30 (1)). The knob on throughout.
// ════════════════════════════════════════════════════════════════════════════════════════

// ── Reading (i): a terminal close joins while close(graceful)'s flush hooks run ─────────────

// On Rol104: the mark set, close(graceful) held in its flush (HookedStore's flush_until, until
// flushes_begun is 1), then close(terminal), then the flush released. Phase 1 never starts, so no
// Logout gets a number: close's body clears the record unacted. The ResendRequest at 2 brought
// the store's NextNumOut to 3; NextNumIn 2.
void escalated_during_its_flush(session_role role, bool vetoed) {
    SCOPED_TRACE(std::string{role_name(role)} + (vetoed ? ", vetoed" : ""));
    bool flush_released = false;  // declared before the rig: the flush hook reads it
    t104::Rol104 r{
        t104::Opts104{.role = role, .logout_timeout_ms = kWitnessGraceMs, .with_clock = true}};
    r.factory->hooks.flush_until = [&flush_released] { return flush_released; };
    struct release_on_exit {
        bool* f;
        ~release_on_exit() { *f = true; }
    } const release_flush{&flush_released};
    // The mark's receipt is the scene's only inbound Logout, so its only rejection.
    if (vetoed) r.app->logout_from_admin = t104::AdminCountingApp104::on_logout_from_admin::reject;
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    auto const mark = s.sent.size();
    auto const ev = t107::mark_reset_events(*s.session);
    (void)s.feed(s.logout(5));
    ASSERT_EQ(r.phase(), 1) << "setup: no pending mark";
    ASSERT_EQ(s.count("2", mark), 1U) << "setup: no ResendRequest: " << s.written(mark);
    r.spawn_close(close_mode::graceful);
    ASSERT_TRUE(s.pump_until([&] { return r.log().flushes_begun == 1; }, kHoldWindow))
        << "setup: close(graceful) did not reach its flush";
    EXPECT_EQ(r.phase(), 0) << "close(graceful) did not claim the mark at its commit";
    auto terminal = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                   s.session->close(close_mode::terminal), asio::use_future);
    (void)s.pump_until([&] { return rgs::Scene::ready(terminal); }, kHoldWindow / 4);
    bool const graceful_before_flush = r.close_run.done;
    flush_released = true;
    bool const graceful_returned = r.close_returned_within(t104::kReleaseBudget);
    bool const terminal_returned =
        s.pump_until([&] { return rgs::Scene::ready(terminal); }, t104::kReleaseBudget);
    EXPECT_FALSE(graceful_before_flush) << "close(graceful) returned while its flush was held";
    EXPECT_TRUE(graceful_returned) << "close(graceful) did not return";
    EXPECT_TRUE(terminal_returned) << "close(terminal) did not return";
    EXPECT_FALSE(r.log().flush_hold_timed_out) << "the flush ended by its bound";
    t107::O5 got;
    got.R = out_in(r.store_numbers(t104::store_kind::hooked));
    got.ev = t107::reset_events_since(*s.session, ev);
    got.fA = r.app->from_admin_count("5");
    got.on_logout = r.app->on_logout_calls;
    read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
    got.end = graceful_returned && terminal_returned && s.state() == fsm_state::Disconnected
                  ? t107::ending::close_after_wait
                  : t107::ending::stays_active;
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 2U},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 0},
                    vetoed ? "EscalatedDuringItsFlush Vetoed" : "EscalatedDuringItsFlush");
    EXPECT_EQ(r.reset_tos().size(), 0U) << "a reset_to call";
}

TEST(TooHighLogout107, ClaimedByGracefulClose_EscalatedDuringItsFlush_NothingWritten_NoReset) {
    for (auto const role : kRoles) escalated_during_its_flush(role, false);
}
TEST(TooHighLogout107,
     ClaimedByGracefulClose_EscalatedDuringItsFlush_Vetoed_NothingWritten_NoReset) {
    for (auto const role : kRoles) escalated_during_its_flush(role, true);
}

// ── Reading (ii): close(graceful) in the give-up window (GiveUp106.ResendHeldPending's scene) ──

// The give-up rigs of reading (ii): HeartBtInt and T scaled down from GiveUp106's defaults, so
// the close grace (logout_disconnect_timeout_ms, a real-time timer, and the mark's bound T on the
// mock clock) can exceed the span from the mark's receipt to G = L + 3T + 1 ns while a cell that
// waits the grace out stays short.
constexpr std::chrono::seconds kWindowHeartBtInt{2};
constexpr std::chrono::milliseconds kWindowT{2000};
constexpr std::uint32_t kWindowGraceMs = 8000;
static_assert(std::chrono::milliseconds{kWindowGraceMs} > kWindowT * 3,
              "the mark's bound T does not fall after G");

// One staged give-up window: the TestRequest at T, then at T + 1 s the too-high Logout at 5 (the
// mark, fixpp's ResendRequest) and the peer's ResendRequest at 2, whose GapFill write is held, so
// the walk holds the replay gate. G = L + 3T + 1 ns, L the ResendRequest's instant.
struct GiveUpWindow {
    std::shared_ptr<t105::gate_store_state> st = std::make_shared<t105::gate_store_state>();
    std::unique_ptr<t106::GiveUpRig> rp;
    std::future<fixpp::core::expected_t<void>> rr_fut;
    std::size_t mark = 0;
    t107::ResetEventMark ev;
    int lo_before = 0;
    fixpp::core::steady_time_point g{};
};

[[nodiscard]] bool stage_give_up_window(GiveUpWindow& w, session_role role, bool vetoed,
                                        std::uint32_t grace_ms) {
    auto const st = w.st;
    w.rp = std::make_unique<t106::GiveUpRig>(
        role,
        t106::GiveUpParams{
            .heartbeat = kWindowHeartBtInt, .threshold = kWindowT, .logout_ms = grace_ms},
        [st](SessionConfig& c) {
            c.reset_on_logout = true;
            c.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        });
    auto& r = *w.rp;
    // The mark's receipt is the scene's only inbound Logout, so its only rejection.
    if (vetoed) r.d.app->refuse_admin_type = "5";
    if (!r.d.to_active()) return false;
    auto const t0 = r.now();
    r.at(t0 + r.threshold());
    if (r.d.completed("1") != 1U) {
        ADD_FAILURE() << "setup: no TestRequest at T";
        return false;
    }
    r.at(t0 + r.threshold() + 1s);
    w.mark = r.d.bw->recorded.size();
    w.ev = t107::mark_reset_events(r.session());
    w.lo_before = r.d.app->logouts;
    (void)r.d.s.feed(r.d.s.logout(5));
    if (session_test_access::peer_logout_phase(r.session()) != 1 ||
        r.completed_since("2", w.mark) != 1U) {
        ADD_FAILURE() << "setup: no pending mark with its ResendRequest";
        return false;
    }
    r.d.hold_write_of("4");
    w.rr_fut = r.d.s.feed_spawn(r.d.s.resend_request(2));
    if (!r.d.s.pump_until([&] { return r.d.parked(); })) {
        ADD_FAILURE() << "setup: the GapFill not held";
        return false;
    }
    w.g = t106::give_up_instant_emit_not_returned(r.last_inbound(), r.threshold());
    return true;
}

// The O5 readings of a give-up window cell.
[[nodiscard]] t107::O5 read_give_up_window(GiveUpWindow& w, t107::ending end) {
    auto& r = *w.rp;
    t107::O5 got;
    got.R = gate_out_in(*w.st);
    got.ev = t107::reset_events_since(r.session(), w.ev);
    got.fA = r.d.app->from_admin_logouts;
    got.on_logout = r.d.app->logouts - w.lo_before;
    read_w_rj(r.completed_frames(w.mark), got);
    got.end = end;
    return got;
}

enum class window_end : std::uint8_t { released_in_the_grace, grace_runs_out };

// Reading (ii): at G the give-up is decided and waits for the gate; close(graceful) is then
// called on the session strand, commits closing, claims the mark and poll-joins the give-up's
// Logout in flight. Released inside the grace, the give-up's leaf numbers and writes its Logout
// (the record actionable); held past the grace, close's force-close ends the held write and no
// Logout gets its number.
void close_in_the_give_up_window(session_role role, bool vetoed, window_end how,
                                 bool give_up_to_admin_throws) {
    SCOPED_TRACE(std::string{role_name(role)} + (vetoed ? ", vetoed" : "") +
                 (how == window_end::grace_runs_out ? ", the grace runs out" : "") +
                 (give_up_to_admin_throws ? ", the give-up's toAdmin throws" : ""));
    GiveUpWindow w;
    ASSERT_TRUE(stage_give_up_window(w, role, vetoed, kWindowGraceMs)) << "setup";
    auto& r = *w.rp;
    if (give_up_to_admin_throws) {
        // Armed after the GapFill's hold, so only the give-up's Logout reaches it.
        r.d.app->to_admin_hook = [](std::string_view m) {
            if (m == "5") throw std::runtime_error("GiveUpRig: toAdmin throws on the Logout");
        };
    }
    r.at(w.g - t106::kInstantGuard);
    ASSERT_EQ(r.records(), 0U) << "setup: a give-up record before G";
    r.at(w.g);
    ASSERT_EQ(r.records(), 1U) << "setup: no give-up record at G";
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 1)
        << "setup: the mark is not pending at G (its bound acknowledged, or the give-up claimed)";
    ASSERT_TRUE(session_test_access::logout_in_flight(r.session()))
        << "setup: the give-up's Logout is not in flight at G";
    ASSERT_EQ(r.d.s.state(), fsm_state::Active) << "setup: the session left Active at G";
    auto const started = std::chrono::steady_clock::now();
    auto close_fut = r.spawn(r.session().close(close_mode::graceful));
    ASSERT_TRUE(
        r.d.s.pump_until([&] { return session_test_access::is_closing(r.session()); }, kHoldWindow))
        << "setup: close(graceful) did not commit closing";
    EXPECT_EQ(session_test_access::peer_logout_phase(r.session()), 0)
        << "close(graceful) did not claim the mark at its commit";
    if (how == window_end::released_in_the_grace) r.d.release();
    // Released: the pass path never waits the grace, and a run that does is read on the witness
    // below. Held: close() returns at its grace, so the budget is above it.
    auto const budget = how == window_end::released_in_the_grace
                            ? std::chrono::milliseconds{kWindowGraceMs} / 2
                            : std::chrono::milliseconds{kWindowGraceMs} * 2;
    bool const returned = r.d.s.pump_until([&] { return rgs::Scene::ready(close_fut); }, budget);
    auto const elapsed = std::chrono::steady_clock::now() - started;
    EXPECT_TRUE(returned) << "close() did not return within its budget";
    if (how == window_end::grace_runs_out) {
        EXPECT_GE(elapsed, std::chrono::milliseconds{kWindowGraceMs})
            << "close() returned before its grace ran out";
    }
    std::string const text =
        std::string{t106::kGiveUpTextPrefix} + std::string{r.completed_field("1", 112)};
    bool const numbered = how == window_end::released_in_the_grace && !give_up_to_admin_throws;
    // No reset: NextNumOut one past the largest MsgSeqNum written. NextNumIn: the peer's Logon at
    // 1, and its ResendRequest at 2 once that frame returns, which is after the held GapFill.
    auto const out_unchanged = r.max_written_seq() + 1U;
    t107::StoreReading const kept{
        {out_unchanged, how == window_end::released_in_the_grace ? 3U : 2U}};
    auto const got = read_give_up_window(w, returned && r.d.s.state() == fsm_state::Disconnected
                                                ? t107::ending::close_after_wait
                                                : t107::ending::stays_active);
    t107::expect_o5(got,
                    t107::O5{.R = numbered && !vetoed ? t107::StoreReading{{1U, 1U}} : kept,
                             .fA = 1,
                             .W = numbered ? t107::written::text : t107::written::none,
                             .text = numbered ? text : std::string{},
                             .Rj = numbered && vetoed ? 1U : 0U,
                             .rj_ref = numbered && vetoed ? "5" : "",
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 0},
                    "ClaimedByGracefulClose in the give-up window");
    EXPECT_EQ(r.completed_since("5", w.mark), numbered ? 1U : 0U)
        << "Logouts written: the give-up's once, none of close's";
    if (numbered && vetoed) {
        auto const types = r.completed_types(w.mark);
        EXPECT_TRUE(types.size() >= 2U && types[types.size() - 2] == "5" && types.back() == "3")
            << "the Reject does not follow the give-up's Logout";
    }
}

TEST(TooHighLogout107, ClaimedByGracefulClose_InTheGiveUpWindow_ResetAfterTheGiveUpsLogout) {
    for (auto const role : kRoles) {
        close_in_the_give_up_window(role, false, window_end::released_in_the_grace, false);
    }
}
TEST(TooHighLogout107,
     ClaimedByGracefulClose_InTheGiveUpWindow_Vetoed_RejectAfterTheGiveUpsLogout_NoReset) {
    for (auto const role : kRoles) {
        close_in_the_give_up_window(role, true, window_end::released_in_the_grace, false);
    }
}
TEST(TooHighLogout107,
     ClaimedByGracefulClose_InTheGiveUpWindow_Vetoed_GiveUpToAdminThrows_NoReject_NoReset) {
    for (auto const role : kRoles) {
        close_in_the_give_up_window(role, true, window_end::released_in_the_grace, true);
    }
}
TEST(TooHighLogout107, ClaimedByGracefulClose_InTheGiveUpWindow_GraceRunsOut_NoReset) {
    for (auto const role : kRoles) {
        close_in_the_give_up_window(role, false, window_end::grace_runs_out, false);
    }
}

// ── Phase 1 held at the replay gate, before G ──────────────────────────────────────────────

// The give-up window's staging with no mock-clock advance after the mark's receipt, so neither G
// nor the mark's bound is reached and no give-up is decided: close(graceful) commits closing,
// claims the mark, and phase 1 waits for the replay gate the resend walk holds. The grace (a
// small real-time value: no mock-clock deadline competes) runs out, and phase 1 leaves by the
// gate's refusal before its owner test, toAdmin and its assignment point.
constexpr std::uint32_t kGateGraceMs = 500;

void held_at_the_replay_gate(session_role role) {
    SCOPED_TRACE(role_name(role));
    GiveUpWindow w;
    ASSERT_TRUE(stage_give_up_window(w, role, false, kGateGraceMs)) << "setup";
    auto& r = *w.rp;
    ASSERT_EQ(r.records(), 0U) << "setup: a give-up record";
    auto const started = std::chrono::steady_clock::now();
    auto close_fut = r.spawn(r.session().close(close_mode::graceful));
    ASSERT_TRUE(
        r.d.s.pump_until([&] { return session_test_access::is_closing(r.session()); }, kHoldWindow))
        << "setup: close(graceful) did not commit closing";
    EXPECT_EQ(session_test_access::peer_logout_phase(r.session()), 0)
        << "close(graceful) did not claim the mark at its commit";
    bool const returned = r.d.s.pump_until([&] { return rgs::Scene::ready(close_fut); },
                                           std::chrono::milliseconds{kGateGraceMs} * 8);
    auto const elapsed = std::chrono::steady_clock::now() - started;
    EXPECT_TRUE(returned) << "close() did not return";
    EXPECT_GE(elapsed, std::chrono::milliseconds{kGateGraceMs})
        << "close() returned before its grace ran out";
    EXPECT_EQ(r.d.app->to_admin_count("5"), 0) << "phase 1 reached its toAdmin";
    auto const got = read_give_up_window(w, returned && r.d.s.state() == fsm_state::Disconnected
                                                ? t107::ending::close_after_wait
                                                : t107::ending::stays_active);
    t107::expect_o5(got,
                    // NextNumIn 2: the ResendRequest's frame has not returned (its GapFill held).
                    t107::O5{.R = t107::StoreReading{{r.max_written_seq() + 1U, 2U}},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 0},
                    "ClaimedByGracefulClose HeldAtTheReplayGate");
}

TEST(TooHighLogout107, ClaimedByGracefulClose_HeldAtTheReplayGate_GraceRunsOut_NoReset) {
    for (auto const role : kRoles) held_at_the_replay_gate(role);
}

// ── Row D11a's writer short of its number while close() ends its wait ──────────────────────

// The Arm-D frame: a PossDup NewOrderSingle whose OrigSendingTime(122) is later than its
// SendingTime(52), which stage 1 refuses with a Reject, then the ending's Logout
// (send_ending_logout_, claiming the mark).
[[nodiscard]] std::vector<std::byte> arm_d_order(rgs::Scene const& s, std::uint32_t seq) {
    return s.frame("D", seq, poss_dup_late_122() + rgs::Scene::order_fields(seq));
}

// The late-assignment cell's rig: GiveUpRig, the mark unvetoed, no mock-clock advance after the
// mark's receipt (so G, the mark's bound, the R-2 ending's bound and 104's reset wait cannot
// expire); logout_ms is the real-time close grace.
constexpr std::uint32_t kLateGraceMs = 500;

void close_grace_ends_the_wait_assigned_later(session_role role) {
    SCOPED_TRACE(role_name(role));
    t106::ManagerHold hold;
    auto const st = std::make_shared<t105::gate_store_state>();
    auto const rp = give_up_rig(role, st, kLateGraceMs);
    auto& r = *rp;
    t106::HoldRelease const releaser{hold, r.d.s};
    ASSERT_TRUE(r.d.to_active()) << "setup";
    auto const ev = t107::mark_reset_events(r.session());
    int const lo_before = r.d.app->logouts;
    auto const mark = r.d.bw->recorded.size();
    (void)r.d.s.feed(r.d.s.logout(5));
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 1) << "setup: no pending mark";
    // fA is the receipt's alone, so it is read here as well, ahead of the fatal witnesses below.
    EXPECT_EQ(r.d.app->from_admin_logouts, 1) << "fA at the mark's receipt";
    // 1. The Reject's write held after its toAdmin and its assignment.
    r.hold_write_of("3");
    auto frame_fut = r.d.s.feed_spawn(arm_d_order(r.d.s, 2));
    ASSERT_TRUE(r.d.s.pump_until([&] { return r.d.parked(); }, kHoldWindow))
        << "setup: the Reject's write was not held";
    // 2. The holder of the manager's lock, taken while that write is held.
    ASSERT_TRUE(t106::take_manager_lock(r, hold)) << "setup: the holder did not take the lock";
    // 3. The Reject completes; send_ending_logout_ claims the mark and its leaf parks in
    //    assign_outbound on the holder.
    r.d.release();
    r.d.s.drain();
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 0)
        << "setup: the ending did not claim the mark";
    ASSERT_TRUE(session_test_access::logout_in_flight(r.session()))
        << "setup: the ending's Logout is not in flight";
    ASSERT_EQ(r.started_since("5", mark), 0U) << "setup: the ending's Logout was started";
    ASSERT_FALSE(rgs::Scene::ready(frame_fut)) << "setup: the frame returned";
    // close(graceful): its claim finds none; its poll-join's grace runs out with the leaf still
    // short of its number, so close's body leaves the record; close then waits in 104's reset
    // wait, the frame's receipt pending.
    auto close_fut = r.spawn(r.session().close(close_mode::graceful));
    bool const waiting = r.d.s.pump_until([&] { return r.d.s.state() == fsm_state::Disconnected; },
                                          std::chrono::milliseconds{kLateGraceMs} * 8);
    ASSERT_TRUE(waiting) << "setup: close's grace did not end its poll-join";
    (void)r.d.s.pump_until([&] { return rgs::Scene::ready(close_fut); },
                           std::chrono::milliseconds{kLateGraceMs} / 4);
    // Setup witnesses before the release, each fatal.
    ASSERT_FALSE(fixpp::session::seqnum_manager_test_access::frozen(
        session_test_access::seqnum_mgr(r.session())))
        << "setup: the manager froze before the release";
    ASSERT_TRUE(session_test_access::logout_seen(r.session()) ==
                session_test_access::receipt_marker::pending)
        << "setup: the frame's receipt is not pending";
    ASSERT_FALSE(rgs::Scene::ready(close_fut)) << "setup: close() returned before the release";
    hold.release();
    bool const returned = r.d.s.pump_until([&] { return rgs::Scene::ready(close_fut); },
                                           std::chrono::milliseconds{kLateGraceMs} * 8);
    EXPECT_TRUE(returned) << "close() did not return after the release";
    (void)r.d.s.pump_until([&] { return rgs::Scene::ready(frame_fut); }, kHoldWindow);
    t107::O5 got;
    got.R = gate_out_in(*st);
    got.ev = t107::reset_events_since(r.session(), ev);
    got.fA = r.d.app->from_admin_logouts;
    got.on_logout = r.d.app->logouts - lo_before;
    read_w_rj(r.completed_frames(mark), got);
    got.end = returned && r.d.s.state() == fsm_state::Disconnected ? t107::ending::close_after_wait
                                                                   : t107::ending::stays_active;
    t107::expect_o5(got,
                    t107::O5{.R = t107::StoreReading{{1U, 1U}},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 1,
                             .rj_ref = "2",
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 0},
                    "ClaimedByLaterEnding CloseGraceEndsTheWait AssignedLater");
}

TEST(TooHighLogout107, ClaimedByLaterEnding_CloseGraceEndsTheWait_AssignedLater_Resets) {
    for (auto const role : kRoles) close_grace_ends_the_wait_assigned_later(role);
}

// ── Ruling R36 (3): close's leave rule on its escalated paths (claim-ok: a ruling id) ─────────

// Row D11a's writer short of its number (the late-assignment scene, on Rol104: the Reject's store
// held, then the holder, then the release), and close(graceful) escalated by close(terminal):
// during its flush, so phase 1 and its poll-join never start, or inside its poll-join, which the
// escalation's grace wake ends. Close's body reads the Logout in flight short of its number and
// leaves the record; after the release the leaf assigns and the frame's tail resets, which ends
// 104's reset wait.
enum class escalation : std::uint8_t { during_the_flush, in_the_poll_join };

void escalated_with_the_writer_unnumbered(session_role role, escalation when) {
    SCOPED_TRACE(std::string{role_name(role)} + (when == escalation::during_the_flush
                                                     ? ", during the flush"
                                                     : ", in the poll-join"));
    bool flush_released = false;  // declared before the rig: the flush hook reads it
    t106::ManagerHold hold;
    t104::Rol104 r{
        t104::Opts104{.role = role, .logout_timeout_ms = kWitnessGraceMs, .with_clock = true}};
    if (when == escalation::during_the_flush) {
        r.factory->hooks.flush_until = [&flush_released] { return flush_released; };
    }
    struct release_on_exit {
        bool* f;
        ~release_on_exit() { *f = true; }
    } const release_flush{&flush_released};
    auto& s = r.s;
    t106::HoldRelease const releaser{hold, s};
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    auto const mark = s.sent.size();
    auto const ev = t107::mark_reset_events(*s.session);
    (void)s.feed(s.logout(5));
    ASSERT_EQ(r.phase(), 1) << "setup: no pending mark";
    // fA is the receipt's alone, so it is read here as well, ahead of the fatal witnesses below.
    EXPECT_EQ(r.app->from_admin_count("5"), 1) << "fA at the mark's receipt";
    r.ctl.hold_next_store = true;
    auto frame_fut = s.feed_spawn(arm_d_order(s, 2));
    ASSERT_TRUE(s.pump_until([&] { return !r.ctl.hold_next_store; }, kHoldWindow))
        << "setup: the Reject's store was not held";
    asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                   t106::hold_manager(&session_test_access::seqnum_mgr(*s.session), &hold),
                   asio::detached);
    ASSERT_TRUE(s.pump_until([&] { return hold.acquired; }, kHoldWindow))
        << "setup: the holder did not take the lock";
    r.ctl.released = true;
    ASSERT_TRUE(s.pump_until([&] { return session_test_access::logout_in_flight(*s.session); },
                             kHoldWindow))
        << "setup: the ending's Logout is not in flight";
    ASSERT_EQ(r.phase(), 0) << "setup: the ending did not claim the mark";
    ASSERT_EQ(s.count("5", mark), 0U) << "setup: the ending's Logout was written";
    r.spawn_close(close_mode::graceful);
    if (when == escalation::during_the_flush) {
        ASSERT_TRUE(s.pump_until([&] { return r.log().flushes_begun == 1; }, kHoldWindow))
            << "setup: close(graceful) did not reach its flush";
    } else {
        (void)s.pump_until([&] { return r.close_run.done; }, kHoldWindow / 4);
        ASSERT_FALSE(r.close_run.done) << "setup: close(graceful) returned before its escalation";
        ASSERT_EQ(s.state(), fsm_state::Active) << "setup: close(graceful) is not in its poll-join";
    }
    auto terminal = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                   s.session->close(close_mode::terminal), asio::use_future);
    flush_released = true;
    bool const waiting =
        s.pump_until([&] { return s.state() == fsm_state::Disconnected; }, kHoldWindow);
    ASSERT_TRUE(waiting) << "setup: close(graceful) did not record its Disconnected";
    (void)s.pump_until([&] { return r.close_run.done; }, kHoldWindow / 4);
    // Setup witnesses before the release, each fatal.
    ASSERT_FALSE(fixpp::session::seqnum_manager_test_access::frozen(
        session_test_access::seqnum_mgr(*s.session)))
        << "setup: the manager froze before the release";
    ASSERT_TRUE(session_test_access::logout_seen(*s.session) ==
                session_test_access::receipt_marker::pending)
        << "setup: the frame's receipt is not pending";
    ASSERT_FALSE(r.close_run.done) << "setup: close(graceful) returned before the release";
    hold.release();
    bool const returned = s.pump_until(
        [&] { return r.close_run.done && rgs::Scene::ready(terminal); }, t104::kReleaseBudget);
    EXPECT_TRUE(returned) << "close() did not return after the release";
    (void)s.pump_until([&] { return rgs::Scene::ready(frame_fut); }, kHoldWindow);
    t107::O5 got;
    got.R = out_in(r.store_numbers(t104::store_kind::hooked));
    got.ev = t107::reset_events_since(*s.session, ev);
    got.fA = r.app->from_admin_count("5");
    got.on_logout = r.app->on_logout_calls;
    read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
    got.end = returned && s.state() == fsm_state::Disconnected ? t107::ending::close_after_wait
                                                               : t107::ending::stays_active;
    t107::expect_o5(got,
                    // W plain: Rol104's transport is its config-time sink, which close() does not
                    // close, so the leaf's Logout reaches it after the release.
                    t107::O5{.R = t107::StoreReading{{1U, 1U}},
                             .fA = 1,
                             .W = t107::written::plain,
                             .text = {},
                             .Rj = 1,
                             .rj_ref = "2",
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 0},
                    "ClaimedByLaterEnding, close escalated with the writer unnumbered");
    {
        auto const w = s.written(mark);
        EXPECT_LT(w.find("35=3"), w.find("35=5")) << "the Reject before the Logout: " << w;
    }
    EXPECT_EQ(r.reset_tos().size(), 1U) << "the reset was not made once";
}

TEST(TooHighLogout107,
     ClaimedByLaterEnding_CloseEscalatedDuringItsFlush_WriterUnnumbered_AssignedLater_Resets) {
    for (auto const role : kRoles) {
        escalated_with_the_writer_unnumbered(role, escalation::during_the_flush);
    }
}
TEST(TooHighLogout107,
     ClaimedByLaterEnding_CloseEscalatedInItsPollJoin_WriterUnnumbered_AssignedLater_Resets) {
    for (auto const role : kRoles) {
        escalated_with_the_writer_unnumbered(role, escalation::in_the_poll_join);
    }
}

// ── Ruling R30 (1): phase 1's owner-test return after closing (claim-ok: a ruling id) ─────────

// Two frames delivered back to back from one coroutine, as the read pump delivers a read that
// framed both: nothing runs on the context between the first frame's return and the second's
// start. Declared before the rig, so it outlives the delivery.
struct TwoFrames {
    std::deque<std::vector<std::byte>> bytes;
    bool done = false;
};

void spawn_two_frames(rgs::Scene& s, TwoFrames& d, std::vector<std::byte> a,
                      std::vector<std::byte> b) {
    d.bytes.push_back(std::move(a));
    d.bytes.push_back(std::move(b));
    auto const first = std::span<const std::byte>{d.bytes[0]};
    auto const second = std::span<const std::byte>{d.bytes[1]};
    asio::co_spawn(
        fixpp::test_support::session_executor_of(*s.session, s.ioc),
        [&s, &d, first, second]() -> asio::awaitable<void> {
            (void)co_await s.session->on_inbound_frame(first);
            (void)co_await s.session->on_inbound_frame(second);
            d.done = true;
        },
        asio::detached);
}

// On a GiveUpRig (a GateStore): the mark at 5; the peer's ResendRequest at 2 and its Logout at 3
// framed in one read, the walk's GapFill write held, so the walk holds the replay gate.
// close(graceful) commits closing, claims the mark (D11b) and enters phase 1, which waits on the
// gate. Released, the walk ends and the peer's Logout reaches inbound_logout_leaf_ before phase 1
// resumes: it takes the owner, is numbered, and its write is held. Phase 1 returns at its owner
// test, and close's body poll-joins that writer; released again, the writer resolves (its Logout
// written, then row D1's own reset under the knob) and close's body consumes the record. A close
// that did not wait for the writer would end the held write with its transport's close.
void peer_logout_takes_the_owner_in_the_gate_wait(session_role role, bool vetoed) {
    SCOPED_TRACE(std::string{role_name(role)} + (vetoed ? ", vetoed" : ""));
    TwoFrames two;
    auto const st = std::make_shared<t105::gate_store_state>();
    auto const rp = give_up_rig(role, st, kWindowGraceMs);
    auto& r = *rp;
    ASSERT_TRUE(r.d.to_active()) << "setup";
    auto const mark = r.d.bw->recorded.size();
    auto const ev = t107::mark_reset_events(r.session());
    int const lo_before = r.d.app->logouts;
    // Vetoed: fromAdmin refuses a 35=5 only while the mark's frame is fed, so the mark's
    // fromAdmin at receipt rejects and the peer's later Logout's own fromAdmin accepts.
    if (vetoed) r.d.app->refuse_admin_type = "5";
    (void)r.d.s.feed(r.d.s.logout(5));
    r.d.app->refuse_admin_type.clear();
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 1) << "setup: no pending mark";
    // fA at the receipt, read here as well, ahead of the fatal witnesses below. Vetoed, that
    // call is the one fromAdmin ran with the refusal set, so it returned the rejection.
    EXPECT_EQ(r.d.app->from_admin_logouts, 1) << "fA at the mark's receipt";
    // The writes held, in order: the walk's GapFill, then the peer's Logout's confirming Logout.
    r.d.app->to_admin_hook = [b = r.d.bw.get(), next = 0](std::string_view m) mutable {
        if ((next == 0 && m == "4") || (next == 1 && m == "5")) {
            ++next;
            b->arm_block();
        }
    };
    spawn_two_frames(r.d.s, two, r.d.s.resend_request(2), r.d.s.logout(3));
    ASSERT_TRUE(r.d.s.pump_until([&] { return r.d.parked(); }, kHoldWindow))
        << "setup: the GapFill not held";
    auto close_fut = r.spawn(r.session().close(close_mode::graceful));
    ASSERT_TRUE(
        r.d.s.pump_until([&] { return session_test_access::is_closing(r.session()); }, kHoldWindow))
        << "setup: close(graceful) did not commit closing";
    (void)r.d.s.pump_until([&] { return rgs::Scene::ready(close_fut); }, kHoldWindow / 4);
    ASSERT_FALSE(rgs::Scene::ready(close_fut)) << "setup: close() returned at the gate";
    ASSERT_FALSE(session_test_access::logout_in_flight(r.session()))
        << "setup: a Logout in flight before the walk ended";
    ASSERT_EQ(session_test_access::peer_logout_phase(r.session()), 0)
        << "setup: close(graceful) did not claim the mark";
    r.d.release();
    ASSERT_TRUE(r.d.s.pump_until(
        [&] { return r.d.parked() && session_test_access::logout_in_flight(r.session()); },
        kHoldWindow))
        << "setup: the peer's Logout did not take the owner with its write held";
    (void)r.d.s.pump_until([&] { return rgs::Scene::ready(close_fut); }, kHoldWindow / 4);
    // Setup witness: phase 1 returned at its owner test and close() waits for the writer.
    ASSERT_FALSE(rgs::Scene::ready(close_fut)) << "setup: close() did not wait for the writer";
    ASSERT_EQ(r.completed_since("5", mark), 0U) << "setup: a Logout was written";
    r.d.release();
    bool const returned = r.d.s.pump_until([&] { return rgs::Scene::ready(close_fut); },
                                           std::chrono::milliseconds{kWindowGraceMs} / 2);
    EXPECT_TRUE(returned) << "close() did not return after the writer resolved";
    (void)r.d.s.pump_until([&] { return two.done; }, kHoldWindow);
    t107::O5 got;
    got.R = gate_out_in(*st);
    got.ev = t107::reset_events_since(r.session(), ev);
    got.fA = r.d.app->from_admin_logouts;
    got.on_logout = r.d.app->logouts - lo_before;
    read_w_rj(r.completed_frames(mark), got);
    got.end = returned && r.d.s.state() == fsm_state::Disconnected ? t107::ending::close_after_wait
                                                                   : t107::ending::stays_active;
    auto const types = r.completed_types(mark);
    std::string seq;
    for (auto const& t : types) seq += t + ";";
    SCOPED_TRACE("completed since the mark: " + seq);
    t107::expect_o5(got,
                    t107::O5{.R = t107::StoreReading{{1U, 1U}},
                             .fA = 2,
                             .W = t107::written::plain,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 1},
                    vetoed ? "ClaimedByGracefulClose PeerLogoutTakesTheOwnerInTheGateWait Vetoed"
                           : "ClaimedByGracefulClose PeerLogoutTakesTheOwnerInTheGateWait");
    EXPECT_EQ(seq, "2;4;5;") << "fixpp's ResendRequest, the walk's GapFill, then one Logout";
}

TEST(TooHighLogout107, ClaimedByGracefulClose_PeerLogoutTakesTheOwnerInTheGateWait_PollJoined) {
    for (auto const role : kRoles) peer_logout_takes_the_owner_in_the_gate_wait(role, false);
}
// 107 (B126, fixpp#719), ruling R37 (3) (claim-ok: a ruling id): the vetoed twin. Close's body
// runs after the session read Disconnected, its transport closed, so the veto's Reject is not
// written (ruling R28 (3), claim-ok: a ruling id); the peer's in-sequence Logout, its own
// fromAdmin accepting, keeps row D1's reset. Ruling R38 (3) (claim-ok: a ruling id): an equality
// pin. Under ruling R30 (1) the vetoed and the unvetoed readings are equal, so no edit of the
// veto's handling can change what this cell observes; it pins that observable, no Reject and row
// D1's reset. A direct witness of the veto here would need a 107 production member, which does not
// compile on the base.
TEST(TooHighLogout107,
     ClaimedByGracefulClose_PeerLogoutTakesTheOwnerInTheGateWait_Vetoed_PollJoined_NoReject) {
    for (auto const role : kRoles) peer_logout_takes_the_owner_in_the_gate_wait(role, true);
}

// ── Phase 9 (US4 part d): no Reject after fixpp's own Logout in flight ──────────────────────
//
// Ruling R8 (claim-ok: a ruling id; data-model E-11; rows D14 (i, ii), D15, F1): while the liveness
// give-up's Logout or close(graceful)'s phase-1 Logout is being written, a peer Logout that ends
// the session reaches fromAdmin as on the matching Active route, and a rejecting fromAdmin writes
// no Reject.

enum class peer_logout_at : std::uint8_t { next_num_in, below, above };

[[nodiscard]] std::string_view peer_logout_at_name(peer_logout_at at) {
    switch (at) {
        case peer_logout_at::next_num_in:
            return "at NextNumIn";
        case peer_logout_at::below:
            return "below NextNumIn";
        case peer_logout_at::above:
            return "above NextNumIn";
    }
    return "?";
}

// The peer's Logout's MsgSeqNum for `at`, NextNumIn being `n`.
[[nodiscard]] seqnum_t peer_logout_seq(peer_logout_at at, seqnum_t n) {
    switch (at) {
        case peer_logout_at::next_num_in:
            return n;
        case peer_logout_at::below:
            return n - 1U;
        case peer_logout_at::above:
            return n + 3U;
    }
    return n;
}

// The give-up's Logout's MsgSeqNum, read from its recorded write whether or not the write
// completed: the 35=5 recorded from `from` that carries the give-up's Text.
[[nodiscard]] std::optional<seqnum_t> give_up_logout_seq(t106::GiveUpRig const& r,
                                                         std::size_t from) {
    for (std::size_t i = from; i < r.d.bw->recorded.size(); ++i) {
        auto const& b = r.d.bw->recorded[i].bytes;
        std::string const f{reinterpret_cast<char const*>(b.data()), b.size()};
        if (t107::field(f, 35) == "5" && t107::field(f, 58).starts_with(t106::kGiveUpTextPrefix)) {
            return static_cast<seqnum_t>(std::stoul(t107::field(f, 34)));
        }
    }
    return std::nullopt;
}

// Rows D14 (i) and D14 (ii), on claimed_by_give_up's rig with no mark: the TestRequest at L + T,
// unanswered; at G the give-up's Logout is written with its write held after its toAdmin, so it is
// in flight with the state Active. The peer's Logout then arrives at NextNumIn (D14 (i), row D1's
// route) or above it (D14 (ii), row D9's immediate acknowledgement), and fromAdmin refuses every
// 35=5. That frame is the scene's only inbound Logout, so the one fromAdmin call for a 35=5 is
// the one that returned the rejection. The write is released after the frame has run as far as
// it can while it is held.
void give_up_in_flight_peer_logout_rejected(session_role role, peer_logout_at at) {
    SCOPED_TRACE(std::string{role_name(role)} + ", " + std::string{peer_logout_at_name(at)});
    auto const st = std::make_shared<t105::gate_store_state>();
    auto const rp = give_up_rig(role, st, kGiveUpMarkT);
    auto& r = *rp;
    r.d.app->refuse_admin_type = "5";
    ASSERT_TRUE(r.d.to_active()) << "setup";
    auto const mark = r.d.bw->recorded.size();
    auto const ev = t107::mark_reset_events(r.session());
    int const lo_before = r.d.app->logouts;
    auto const l = r.last_inbound();
    r.at(l + r.threshold());
    ASSERT_EQ(r.completed_since("1", mark), 1U) << "setup: no TestRequest at L + T";
    r.hold_write_of("5");
    r.at(t106::give_up_instant_written(l, r.threshold(), l + r.threshold()));
    ASSERT_EQ(r.records(), 1U) << "setup: no give-up record at G";
    ASSERT_TRUE(r.d.parked()) << "setup: the give-up's Logout's write is not held";
    ASSERT_TRUE(session_test_access::logout_in_flight(r.session()))
        << "setup: the give-up's Logout is not in flight";
    ASSERT_EQ(r.d.s.state(), fsm_state::Active) << "setup: the session left Active at G";
    seqnum_t const n = r.d.s.next_in();
    auto fut = r.d.s.feed_spawn(r.d.s.logout(peer_logout_seq(at, n)));
    (void)r.d.s.pump_until([&] { return rgs::Scene::ready(fut); }, kHoldWindow / 4);
    r.d.release();
    bool const returned = r.d.s.pump_until([&] { return rgs::Scene::ready(fut); }, kHoldWindow);
    EXPECT_TRUE(returned) << "the peer's Logout's frame did not return";
    (void)r.d.s.pump_until([&] { return session_test_access::liveness_count(r.session()) == 0; },
                           kHoldWindow);
    auto const own_seq = give_up_logout_seq(r, mark);
    ASSERT_TRUE(own_seq.has_value()) << "the give-up's Logout was not recorded";
    t107::O5 got;
    got.R = gate_out_in(*st);
    got.ev = t107::reset_events_since(r.session(), ev);
    got.fA = r.d.app->from_admin_logouts;
    got.on_logout = r.d.app->logouts - lo_before;
    read_w_rj(without_own_logout(r.completed_frames(mark), *own_seq), got);
    got.end = r.d.s.state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                       : t107::ending::stays_active;
    // No reset: NextNumOut one past the give-up's Logout; NextNumIn advanced by a frame at
    // NextNumIn (row D1's persist), not by one above it.
    t107::expect_o5(
        got,
        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{*own_seq + 1U,
                                                    at == peer_logout_at::next_num_in ? n + 1U : n},
                 .fA = 1,
                 .W = t107::written::none,
                 .text = {},
                 .Rj = 0,
                 .rj_ref = {},
                 .end = t107::ending::eof_at_once,
                 .on_logout = 1,
                 .ev = 1},
        "the give-up's Logout in flight");
}

TEST(GiveUp107, InSequenceLogout_FromAdminRejects_NoReject) {
    for (auto const role : kRoles) {
        give_up_in_flight_peer_logout_rejected(role, peer_logout_at::next_num_in);
    }
}

// Rows D14 (i) and D14 (ii) with fromAdmin accepting, the rig above (T144's parity rows; out
// receives the reading). From research's enumeration: as rows D1 and D9 after 107 with the leaf
// writing none (fixpp's own Logout is in flight): the event, fromAdmin once, no Reject,
// Disconnected, and the reset under the knob.
void give_up_in_flight_peer_logout_accepted(session_role role, peer_logout_at at,
                                            std::optional<t107::O5>* out = nullptr) {
    SCOPED_TRACE(std::string{role_name(role)} + ", " + std::string{peer_logout_at_name(at)} +
                 ", fromAdmin accepts");
    auto const st = std::make_shared<t105::gate_store_state>();
    auto const rp = give_up_rig(role, st, kGiveUpMarkT);
    auto& r = *rp;
    ASSERT_TRUE(r.d.to_active()) << "setup";
    auto const mark = r.d.bw->recorded.size();
    auto const ev = t107::mark_reset_events(r.session());
    int const fa_before = r.d.app->from_admin_logouts;
    int const lo_before = r.d.app->logouts;
    auto const l = r.last_inbound();
    r.at(l + r.threshold());
    ASSERT_EQ(r.completed_since("1", mark), 1U) << "setup: no TestRequest at L + T";
    r.hold_write_of("5");
    r.at(t106::give_up_instant_written(l, r.threshold(), l + r.threshold()));
    ASSERT_EQ(r.records(), 1U) << "setup: no give-up record at G";
    ASSERT_TRUE(r.d.parked()) << "setup: the give-up's Logout's write is not held";
    ASSERT_TRUE(session_test_access::logout_in_flight(r.session()))
        << "setup: the give-up's Logout is not in flight";
    ASSERT_EQ(r.d.s.state(), fsm_state::Active) << "setup: the session left Active at G";
    seqnum_t const n = r.d.s.next_in();
    auto fut = r.d.s.feed_spawn(r.d.s.logout(peer_logout_seq(at, n)));
    (void)r.d.s.pump_until([&] { return rgs::Scene::ready(fut); }, kHoldWindow / 4);
    r.d.release();
    bool const returned = r.d.s.pump_until([&] { return rgs::Scene::ready(fut); }, kHoldWindow);
    EXPECT_TRUE(returned) << "the peer's Logout's frame did not return";
    (void)r.d.s.pump_until([&] { return session_test_access::liveness_count(r.session()) == 0; },
                           kHoldWindow);
    auto const own_seq = give_up_logout_seq(r, mark);
    ASSERT_TRUE(own_seq.has_value()) << "the give-up's Logout was not recorded";
    t107::O5 got;
    got.R = gate_out_in(*st);
    got.ev = t107::reset_events_since(r.session(), ev);
    got.fA = r.d.app->from_admin_logouts - fa_before;
    got.on_logout = r.d.app->logouts - lo_before;
    read_w_rj(without_own_logout(r.completed_frames(mark), *own_seq), got);
    got.end = r.d.s.state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                       : t107::ending::stays_active;
    if (out != nullptr) *out = got;
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 1},
                    "the give-up's Logout in flight, fromAdmin accepts");
}

// [control] Row D14 (iii) (L-107-1), ruling R38 (1) (claim-ok: a ruling id): the rig above with
// fromAdmin accepting. The peer's Logout below NextNumIn, without 43=Y, arrives while the
// give-up's Logout is held in its write. The give-up decided the ending before the frame, so the
// frame is absorbed (105 W-8): nothing written, no fromAdmin, no event and no reset; the give-up's
// ending then records Disconnected. A frame routed past the absorb would reach the accepting
// fromAdmin and reset under the knob, which is why fromAdmin accepts here.
void give_up_in_flight_too_low_logout_absorbed(session_role role) {
    SCOPED_TRACE(role_name(role));
    auto const st = std::make_shared<t105::gate_store_state>();
    auto const rp = give_up_rig(role, st, kGiveUpMarkT);
    auto& r = *rp;
    ASSERT_TRUE(r.d.to_active()) << "setup";
    auto const mark = r.d.bw->recorded.size();
    auto const ev = t107::mark_reset_events(r.session());
    int const fa_before = r.d.app->from_admin_logouts;
    int const lo_before = r.d.app->logouts;
    auto const l = r.last_inbound();
    r.at(l + r.threshold());
    ASSERT_EQ(r.completed_since("1", mark), 1U) << "setup: no TestRequest at L + T";
    r.hold_write_of("5");
    r.at(t106::give_up_instant_written(l, r.threshold(), l + r.threshold()));
    ASSERT_EQ(r.records(), 1U) << "setup: no give-up record at G";
    ASSERT_TRUE(r.d.parked()) << "setup: the give-up's Logout's write is not held";
    ASSERT_TRUE(session_test_access::logout_in_flight(r.session()))
        << "setup: the give-up's Logout is not in flight";
    ASSERT_EQ(r.d.s.state(), fsm_state::Active) << "setup: the session left Active at G";
    seqnum_t const n = r.d.s.next_in();
    auto fut = r.d.s.feed_spawn(r.d.s.logout(peer_logout_seq(peer_logout_at::below, n)));
    (void)r.d.s.pump_until([&] { return rgs::Scene::ready(fut); }, kHoldWindow / 4);
    r.d.release();
    bool const returned = r.d.s.pump_until([&] { return rgs::Scene::ready(fut); }, kHoldWindow);
    EXPECT_TRUE(returned) << "the peer's Logout's frame did not return";
    (void)r.d.s.pump_until([&] { return session_test_access::liveness_count(r.session()) == 0; },
                           kHoldWindow);
    auto const own_seq = give_up_logout_seq(r, mark);
    ASSERT_TRUE(own_seq.has_value()) << "the give-up's Logout was not recorded";
    t107::O5 got;
    got.R = gate_out_in(*st);
    got.ev = t107::reset_events_since(r.session(), ev);
    got.fA = r.d.app->from_admin_logouts - fa_before;
    got.on_logout = r.d.app->logouts - lo_before;
    read_w_rj(without_own_logout(r.completed_frames(mark), *own_seq), got);
    got.end = r.d.s.state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                       : t107::ending::stays_active;
    // No reset: NextNumOut one past the give-up's Logout; NextNumIn not advanced by the frame.
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{*own_seq + 1U, n},
                             .fA = 0,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 0},
                    "the give-up's Logout in flight, a Logout below NextNumIn");
}

TEST(GiveUp107, TooLowLogout_Absorbed_NoFromAdmin_NoReset) {
    for (auto const role : kRoles) give_up_in_flight_too_low_logout_absorbed(role);
}

// Data-model E-12's step 0, ruling R39 (1) (claim-ok: a ruling id): the rig above with sequence
// validation off. The validation-off callers of the receipt sub-arm skip its W-8 absorb, so the
// peer's Logout held behind the give-up's write takes row D14 (i)'s disposition: the leaf writes
// none (fixpp's own Logout is in flight), the event, fromAdmin once, no Reject, and the reset
// under the knob. Two arms, one per validation-off caller: a Logout below NextNumIn without 43=Y
// (the knob-off arm) and a 43=Y Logout above NextNumIn with a valid 122 (the PossDup arm). An
// absorbed frame reads fromAdmin 0, no event and the give-up's numbers.
[[nodiscard]] std::unique_ptr<t106::GiveUpRig> give_up_rig_validation_off(
    session_role role, std::shared_ptr<t105::gate_store_state> const& st, std::uint32_t logout_ms) {
    return std::make_unique<t106::GiveUpRig>(
        role, t106::GiveUpParams{.logout_ms = logout_ms}, [st](SessionConfig& c) {
            c.reset_on_logout = true;
            c.validate_sequence_numbers = false;
            c.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        });
}

void give_up_in_flight_validation_off_logout(session_role role, bool poss_dup_above) {
    SCOPED_TRACE(std::string{role_name(role)} +
                 (poss_dup_above ? ", 43=Y above NextNumIn" : ", below NextNumIn without 43=Y"));
    auto const st = std::make_shared<t105::gate_store_state>();
    auto const rp = give_up_rig_validation_off(role, st, kGiveUpMarkT);
    auto& r = *rp;
    ASSERT_TRUE(r.d.to_active()) << "setup";
    auto const mark = r.d.bw->recorded.size();
    auto const ev = t107::mark_reset_events(r.session());
    int const fa_before = r.d.app->from_admin_logouts;
    int const lo_before = r.d.app->logouts;
    auto const l = r.last_inbound();
    r.at(l + r.threshold());
    ASSERT_EQ(r.completed_since("1", mark), 1U) << "setup: no TestRequest at L + T";
    r.hold_write_of("5");
    r.at(t106::give_up_instant_written(l, r.threshold(), l + r.threshold()));
    ASSERT_EQ(r.records(), 1U) << "setup: no give-up record at G";
    ASSERT_TRUE(r.d.parked()) << "setup: the give-up's Logout's write is not held";
    ASSERT_TRUE(session_test_access::logout_in_flight(r.session()))
        << "setup: the give-up's Logout is not in flight";
    ASSERT_EQ(r.d.s.state(), fsm_state::Active) << "setup: the session left Active at G";
    seqnum_t const n = r.d.s.next_in();
    auto const frame = poss_dup_above ? r.d.s.frame("5", peer_logout_seq(peer_logout_at::above, n),
                                                    poss_dup_valid_122())
                                      : r.d.s.logout(peer_logout_seq(peer_logout_at::below, n));
    auto fut = r.d.s.feed_spawn(frame);
    (void)r.d.s.pump_until([&] { return rgs::Scene::ready(fut); }, kHoldWindow / 4);
    r.d.release();
    bool const returned = r.d.s.pump_until([&] { return rgs::Scene::ready(fut); }, kHoldWindow);
    EXPECT_TRUE(returned) << "the peer's Logout's frame did not return";
    (void)r.d.s.pump_until([&] { return session_test_access::liveness_count(r.session()) == 0; },
                           kHoldWindow);
    auto const own_seq = give_up_logout_seq(r, mark);
    ASSERT_TRUE(own_seq.has_value()) << "the give-up's Logout was not recorded";
    t107::O5 got;
    got.R = gate_out_in(*st);
    got.ev = t107::reset_events_since(r.session(), ev);
    got.fA = r.d.app->from_admin_logouts - fa_before;
    got.on_logout = r.d.app->logouts - lo_before;
    read_w_rj(without_own_logout(r.completed_frames(mark), *own_seq), got);
    got.end = r.d.s.state() == fsm_state::Disconnected ? t107::ending::eof_at_once
                                                       : t107::ending::stays_active;
    t107::expect_o5(got,
                    t107::O5{.R = std::pair<seqnum_t, seqnum_t>{1U, 1U},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 1},
                    "the give-up's Logout in flight, validation off");
}

TEST(GiveUp107, ValidationOff_LogoutNotAbsorbed_FromAdminOnce_Resets) {
    for (auto const role : kRoles) {
        give_up_in_flight_validation_off_logout(role, false);
        give_up_in_flight_validation_off_logout(role, true);
    }
}

// Row D15 (and row D9 above NextNumIn), on Rol104 in Active: close(graceful) is started with the
// next outbound store held, so its phase-1 Logout, numbered with the manager's NextNumOut read
// before the close, holds in its store call with the state Active. The peer's Logout then arrives
// at, below or above NextNumIn. The store is released after the frame has run as far as it can
// while it is held; R is read at close()'s return.
void close_in_flight_peer_logout(session_role role, peer_logout_at at, bool rejects,
                                 std::optional<t107::O5>* out = nullptr) {
    SCOPED_TRACE(std::string{role_name(role)} + ", " + std::string{peer_logout_at_name(at)} +
                 (rejects ? ", fromAdmin rejects" : ""));
    t104::Rol104 r{role};
    if (rejects) r.app->logout_from_admin = t104::AdminCountingApp104::on_logout_from_admin::reject;
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: the session did not reach Active";
    seqnum_t const n = s.next_in();
    seqnum_t const own_seq = session_test_access::seqnum_mgr(*s.session).next_outbound_unsafe();
    auto const mark = s.sent.size();
    auto const stores_before = r.log().store_events.size();
    r.ctl.hold_next_store = true;
    r.spawn_close(close_mode::graceful);
    ASSERT_TRUE(
        s.pump_until([&] { return r.log().store_events.size() > stores_before; }, kHoldWindow))
        << "setup: close()'s phase-1 Logout was not held in its store call";
    ASSERT_EQ(s.state(), fsm_state::Active)
        << "setup: phase 1's Logout in flight left " << rgs::state_name(s.state());
    ASSERT_TRUE(session_test_access::logout_in_flight(*s.session))
        << "setup: no Logout of the session's in flight";
    auto const ev = t107::mark_reset_events(*s.session);
    int const fa_before = r.app->from_admin_count("5");
    int const lo_before = r.app->on_logout_calls;
    auto lo_fut = s.feed_spawn(s.logout(peer_logout_seq(at, n)));
    (void)s.pump_until([&] { return rgs::Scene::ready(lo_fut); }, kHoldWindow / 4);
    r.ctl.released = true;
    bool const frame_returned =
        s.pump_until([&] { return rgs::Scene::ready(lo_fut); }, kHoldWindow);
    bool const close_returned = r.close_returned_within(t104::kReleaseBudget);
    EXPECT_TRUE(frame_returned) << "the Logout's frame did not return";
    EXPECT_TRUE(close_returned) << "close() did not return after the release";
    t107::O5 got;
    got.R = out_in(r.store_numbers(t104::store_kind::hooked));
    got.ev = t107::reset_events_since(*s.session, ev);
    got.fA = r.app->from_admin_count("5") - fa_before;
    got.on_logout = r.app->on_logout_calls - lo_before;
    read_w_rj(without_own_logout({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()},
                                 own_seq),
              got);
    got.end = s.state() == fsm_state::Disconnected && close_returned
                  ? t107::ending::close_after_wait
                  : t107::ending::stays_active;
    // Rejected, no reset: NextNumOut one past close()'s Logout; NextNumIn advanced only by a frame
    // at NextNumIn (row D1's persist).
    t107::StoreReading const kept{{own_seq + 1U, at == peer_logout_at::next_num_in ? n + 1U : n}};
    if (out != nullptr) *out = got;
    t107::expect_o5(got,
                    t107::O5{.R = rejects ? kept : t107::StoreReading{{1U, 1U}},
                             .fA = 1,
                             .W = t107::written::none,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::close_after_wait,
                             .on_logout = 1,
                             .ev = 1},
                    "close(graceful)'s Logout in flight");
}

TEST(CloseInFlight107, InSequenceLogout_FromAdminRejects_NoReject) {
    for (auto const role : kRoles)
        close_in_flight_peer_logout(role, peer_logout_at::next_num_in, true);
}
TEST(CloseInFlight107, TooLowLogout_FromAdminRejects_NoReject) {
    for (auto const role : kRoles) close_in_flight_peer_logout(role, peer_logout_at::below, true);
}
TEST(CloseInFlight107, TooLowLogout_FromAdminOnce_Resets) {
    for (auto const role : kRoles) close_in_flight_peer_logout(role, peer_logout_at::below, false);
}

// Row D14 (ii) and row D9 above NextNumIn with a Logout of fixpp's in flight: the immediate
// acknowledgement, the give-up's Logout in flight, then close(graceful)'s.
TEST(TooHighLogout107, ImmediateAck_LogoutInFlight_FromAdminRejects_NoReject) {
    for (auto const role : kRoles) {
        give_up_in_flight_peer_logout_rejected(role, peer_logout_at::above);
        close_in_flight_peer_logout(role, peer_logout_at::above, true);
    }
}

// ════════════════════════════════════════════════════════════════════════════════════════
// Phase 10 (US4 part e): sequence validation off (rows E1, E2-upper, E2-lower, and rows D4 and
// D7's validation-off halves; tasks.md T132 to T134; data-model E-12).
// Rulings R9, R10 and R11 (claim-ok: ruling ids).
// ════════════════════════════════════════════════════════════════════════════════════════

// Direct (T132): a resend_gap Scene with validate_sequence_numbers off, a GateStore, App107 and the
// knob, whose transport callback records each frame as the session hands it over, so the reading
// inside fromAdmin sees the reply once the leaf has returned. NextNumIn 5 by the peer's Heartbeats
// at 2, 3 and 4 (with validation off only a frame at NextNumIn advances it). The session's Logon
// is numbered 1, so the reply is numbered 2. "EOF at once" reads as Disconnected with the frame's
// handling returning success, as in the Order cell.
struct ValOff107 {
    std::shared_ptr<t107::App107> app = std::make_shared<t107::App107>();
    std::shared_ptr<t105::gate_store_state> st = std::make_shared<t105::gate_store_state>();
    rgs::Scene s;
    std::size_t mark = 0;
    std::size_t cb_mark = 0;
    int lo_before = 0;
    t107::ResetEventMark ev;
    // The manager's NextNumIn read inside fromAdmin for the Logout.
    std::optional<seqnum_t> next_in_at_from_admin;

    ValOff107(session_role role, bool knob)
        : s{rgs::Options{.role = role, .validate_sequence_numbers = false, .app = app}} {
        s.cfg.reset_on_logout = knob;
        s.cfg.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    }
    // Active at NextNumIn 5, the readers installed, then the cell's marks taken.
    [[nodiscard]] bool start() {
        if (!s.open_to_active()) return false;
        for (std::uint32_t q = 2; q <= 4; ++q) (void)s.feed(s.heartbeat(q));
        if (s.next_in() != 5U) return false;
        app->read_store = [this] { return gate_out_in(*st); };
        app->read_state = [this] { return s.session->state(); };
        app->read_events = [this] { return t107::reset_events(*s.session); };
        mark = s.sent.size();
        cb_mark = app->order.size();
        lo_before = app->logouts;
        ev = t107::mark_reset_events(*s.session);
        app->own_logout_on_wire = [this] { return s.count("5", mark) != 0U; };
        app->inside_logout_from_admin = [this] {
            next_in_at_from_admin =
                session_test_access::seqnum_mgr(*s.session).next_inbound_unsafe();
        };
        return true;
    }
    [[nodiscard]] t107::O5 read(t107::ending end_if_ok, bool end_ok) {
        t107::O5 got;
        got.ev = t107::reset_events_since(*s.session, ev);
        got.R = gate_out_in(*st);
        read_w_rj({s.sent.begin() + static_cast<std::ptrdiff_t>(mark), s.sent.end()}, got);
        got.fA = app->from_admin_count("5");
        got.on_logout = app->logouts - lo_before;
        got.end = end_ok ? end_if_ok : t107::ending::stays_active;
        return got;
    }
    [[nodiscard]] std::vector<std::string> callbacks_since_mark() const {
        std::vector<std::string> names;
        for (auto i = cb_mark; i < app->order.size(); ++i) names.push_back(app->order[i].which);
        return names;
    }
    // The MsgType(35) of each frame written since the mark, each followed by ';'.
    [[nodiscard]] std::string types_since_mark() const {
        std::string out;
        for (auto i = mark; i < s.sent.size(); ++i) out += t107::field(s.sent[i], 35) + ";";
        return out;
    }
};

// The peer's Logout off NextNumIn 5 on the T132 cells: below it at 3, above it at 7.
constexpr std::array<seqnum_t, 2> kValOffSeqs{3U, 7U};

// Row E1: the plain reply, then fromAdmin (the session Active, the event emitted, the store
// {3, 5} and the manager's NextNumIn 5 inside it), onLogout on the same numbers, then the reset
// under the knob. A NextNumIn advanced on the frame shows inside fromAdmin and inside onLogout.
void validation_off_out_of_sequence(session_role role, bool knob, seqnum_t seq) {
    SCOPED_TRACE(std::string{role_name(role)} + ", at " + std::to_string(seq) +
                 (knob ? ", knob on" : ", knob off"));
    ValOff107 v{role, knob};
    ASSERT_TRUE(v.start()) << "setup: Active at NextNumIn 5, validation off";
    auto const r = v.s.feed(v.s.logout(seq));
    auto const got =
        v.read(t107::ending::eof_at_once, r.has_value() && v.s.state() == fsm_state::Disconnected);
    t107::expect_o5(got,
                    t107::O5{.R = knob ? std::pair<seqnum_t, seqnum_t>{1U, 1U}
                                       : std::pair<seqnum_t, seqnum_t>{3U, 5U},
                             .fA = 1,
                             .W = t107::written::plain,
                             .text = {},
                             .Rj = 0,
                             .rj_ref = {},
                             .end = t107::ending::eof_at_once,
                             .on_logout = 1,
                             .ev = 1},
                    "ValidationOff107");
    EXPECT_EQ(v.types_since_mark(), "5;") << "the reply alone";
    std::vector<std::string> const want{"fromAdmin 5", "onLogout"};
    EXPECT_EQ(v.callbacks_since_mark(), want) << "the callbacks after the peer's Logout";
    if (v.callbacks_since_mark() == want) {
        auto const& fa = v.app->order[v.cb_mark];
        EXPECT_TRUE(fa.own_logout_on_wire) << "fromAdmin ran before the reply's write";
        EXPECT_EQ(fa.state, std::optional<fsm_state>{fsm_state::Active})
            << "Disconnected preceded fromAdmin";
        EXPECT_EQ(fa.events, std::optional<std::size_t>{v.ev.count + 1U})
            << "the event did not precede fromAdmin";
        EXPECT_EQ(fa.store, (t107::StoreReading{{3U, 5U}})) << "the store inside fromAdmin";
        EXPECT_EQ(v.app->order[v.cb_mark + 1U].store, (t107::StoreReading{{3U, 5U}}))
            << "the store inside onLogout: the reset ran before it, or NextNumIn moved";
    }
    EXPECT_EQ(v.next_in_at_from_admin, std::optional<seqnum_t>{5U})
        << "the manager's NextNumIn inside fromAdmin";
}

TEST(ValidationOff107, OutOfSequenceLogout_KnobOn_EndsAndResets) {
    for (auto const role : kRoles) {
        for (auto const seq : kValOffSeqs) validation_off_out_of_sequence(role, true, seq);
    }
}
TEST(ValidationOff107, OutOfSequenceLogout_KnobOff_EndsNumbersKept) {
    for (auto const role : kRoles) {
        for (auto const seq : kValOffSeqs) validation_off_out_of_sequence(role, false, seq);
    }
}

// fromAdmin rejects: the Reject (RefSeqNum(45) = the frame's MsgSeqNum) after the reply; no
// reset. The reply at 2 and the Reject at 3 bring NextNumOut to 4.
TEST(ValidationOff107, FromAdminRejects_RejectAfterReply_NoReset) {
    for (auto const role : kRoles) {
        for (auto const seq : kValOffSeqs) {
            SCOPED_TRACE(std::string{role_name(role)} + ", at " + std::to_string(seq));
            ValOff107 v{role, true};
            v.app->on_logout = t107::logout_answer::reject;
            ASSERT_TRUE(v.start()) << "setup: Active at NextNumIn 5, validation off";
            auto const r = v.s.feed(v.s.logout(seq));
            auto const got = v.read(t107::ending::eof_at_once,
                                    r.has_value() && v.s.state() == fsm_state::Disconnected);
            EXPECT_EQ(v.app->logout_rejections_returned, 1)
                << "fromAdmin did not return its rejection";
            t107::expect_o5(got,
                            t107::O5{.R = std::pair<seqnum_t, seqnum_t>{4U, 5U},
                                     .fA = 1,
                                     .W = t107::written::plain,
                                     .text = {},
                                     .Rj = 1,
                                     .rj_ref = std::to_string(seq),
                                     .end = t107::ending::eof_at_once,
                                     .on_logout = 1,
                                     .ev = 1},
                            "ValidationOff107 FromAdminRejects");
            EXPECT_EQ(v.types_since_mark(), "5;3;") << "the reply, then the Reject";
        }
    }
}

// fromAdmin throws: the session records Disconnected and the frame returns app_callback_threw;
// no reset. The reply at 2 brings NextNumOut to 3.
TEST(ValidationOff107, FromAdminThrows_AppCallbackThrew_NoReset) {
    for (auto const role : kRoles) {
        for (auto const seq : kValOffSeqs) {
            SCOPED_TRACE(std::string{role_name(role)} + ", at " + std::to_string(seq));
            ValOff107 v{role, true};
            v.app->on_logout = t107::logout_answer::throw_;
            ASSERT_TRUE(v.start()) << "setup: Active at NextNumIn 5, validation off";
            auto const r = v.s.feed(v.s.logout(seq));
            auto const got =
                v.read(t107::ending::app_callback_threw,
                       !r.has_value() && r.error() == fixpp::core::error::app_callback_threw &&
                           v.s.state() == fsm_state::Disconnected);
            t107::expect_o5(got,
                            t107::O5{.R = std::pair<seqnum_t, seqnum_t>{3U, 5U},
                                     .fA = 1,
                                     .W = t107::written::plain,
                                     .text = {},
                                     .Rj = 0,
                                     .rj_ref = {},
                                     .end = t107::ending::app_callback_threw,
                                     .on_logout = 1,
                                     .ev = 1},
                            "ValidationOff107 FromAdminThrows");
        }
    }
}

// Engine107 with sequence validation off (T133, T134).
[[nodiscard]] SessionConfig validation_off_cfg(Engine107& c, session_role role, bool knob) {
    auto cfg = c.cfg(role, knob);
    cfg.validate_sequence_numbers = false;
    return cfg;
}

// [guard: M38] Row E2-lower (ruling R10, claim-ok: a ruling id): validation off, 43=Y below
// NextNumIn, at 3, with a valid 122: the PossDup arm ignores it, nothing written. The Heartbeat at
// 5 sent after it is the sentinel: NextNumIn 6 once both are handled; NextNumOut stays 2.
TEST(ValidationOff107, PossDupLogoutBelow_Ignored_StaysActive) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        Engine107 c;
        bool const up = c.start_at_five(validation_off_cfg(c, role, true));
        if (!up) c.rig.stop();
        ASSERT_TRUE(up) << "setup: Active with NextNumIn 5, validation off";
        auto const o = send_and_read_stays(
            c, c.rig.msg("5", 3, poss_dup_valid_122()), c.rig.heartbeat(5),
            [](Engine107& e, std::size_t /*mark*/) { return e.next_in() == 6U; });
        EXPECT_TRUE(o.setup) << o.why;
        t107::expect_o5(o.got,
                        t107::O5{.R = std::pair<seqnum_t, seqnum_t>{2U, 6U},
                                 .fA = 0,
                                 .W = t107::written::none,
                                 .text = {},
                                 .Rj = 0,
                                 .rj_ref = {},
                                 .end = t107::ending::stays_active,
                                 .on_logout = 0,
                                 .ev = 0},
                        "ValidationOff107 E2-lower");
    }
}

// Row E2-upper (ruling R10, U-14, claim-ok: a ruling id): validation off, 43=Y above NextNumIn,
// at 7, with a valid 122: stage 1 passes it, and it takes row E1's route: the plain reply,
// fromAdmin, onLogout on the pre-reset numbers, the event, EOF at once, and the reset under the
// knob. The Logon at 1 and the reply at 2 bring NextNumOut to 3 inside onLogout.
TEST(ValidationOff107, PossDupLogoutAbove_EndsAndResets) {
    for (auto const role : kRoles) {
        for (bool const knob : {true, false}) {
            SCOPED_TRACE(std::string{role_name(role)} + (knob ? ", knob on" : ", knob off"));
            Engine107 c;
            bool const up = c.start_at_five(validation_off_cfg(c, role, knob));
            if (!up) c.rig.stop();
            ASSERT_TRUE(up) << "setup: Active with NextNumIn 5, validation off";
            auto const o = send_and_read(c, c.rig.msg("5", 7, poss_dup_valid_122()),
                                         "ValidationOff107PossDupAbove");
            t107::expect_o5(o.run.got,
                            t107::O5{.R = knob ? std::pair<seqnum_t, seqnum_t>{1U, 1U}
                                               : std::pair<seqnum_t, seqnum_t>{3U, 5U},
                                     .fA = 1,
                                     .W = t107::written::plain,
                                     .text = {},
                                     .Rj = 0,
                                     .rj_ref = {},
                                     .end = t107::ending::eof_at_once,
                                     .on_logout = 1,
                                     .ev = 1},
                            "ValidationOff107 E2-upper");
            std::vector<std::string> names;
            for (auto const& e : o.run.after) names.push_back(e.which);
            std::vector<std::string> const want{"fromAdmin 5", "onLogout"};
            EXPECT_EQ(names, want) << "the callbacks after the peer's Logout";
            if (names == want) {
                EXPECT_EQ(o.run.after[1].store, (t107::StoreReading{{3U, 5U}}))
                    << "the store inside onLogout: the reset ran before it, or NextNumIn moved";
            }
        }
    }
}

// [guard: M43] Row D7's validation-off half above NextNumIn (ruling R11, claim-ok: a ruling id):
// 43=Y at 7 with 122 missing, or unparseable: stage 1's Reject consumes nothing (NextNumIn 5), the
// session stays Active. The Logon at 1 and the Reject at 2 bring NextNumOut to 3.
TEST(ValidationOff107, PossDupLogoutAbove_NoOrigSendingTime_RejectStaysActive) {
    for (auto const role : kRoles) {
        for (auto const& v : kRefused122s) {
            SCOPED_TRACE(std::string{role_name(role)} + ", " + std::string{v.name});
            Engine107 c;
            bool const up = c.start_at_five(validation_off_cfg(c, role, true));
            if (!up) c.rig.stop();
            ASSERT_TRUE(up) << "setup: Active with NextNumIn 5, validation off";
            auto const o = send_and_read_stays(c, c.rig.msg("5", 7, v.extra), {}, reject_on_wire);
            expect_refused_122(o, v.reason, 7U, t107::StoreReading{{3U, 5U}}, 5U,
                               "ValidationOff107 D7 above");
        }
    }
}

// Row D4's validation-off half (ruling R11, claim-ok: a ruling id): 43=Y at 7 with 122 later than
// 52: stage 1's Arm D, the Reject (371=122, 373=10), then the plain Logout, the event, onLogout and
// the reset, with no fromAdmin. The Logon at 1, the Reject at 2 and the Logout at 3 bring
// NextNumOut to 4 inside onLogout; NextNumIn stays 5.
TEST(ValidationOff107, PossDupLogoutAbove_LateOrigSendingTime_RejectLogoutReset_NoFromAdmin) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        Engine107 c;
        bool const up = c.start_at_five(validation_off_cfg(c, role, true));
        if (!up) c.rig.stop();
        ASSERT_TRUE(up) << "setup: Active with NextNumIn 5, validation off";
        std::size_t const events_at_mark = t107::reset_events(*c.sess);
        auto const o =
            send_and_read(c, c.rig.msg("5", 7, poss_dup_late_122()), "ValidationOff107ArmD");
        expect_arm_d(o, 7U, events_at_mark, t107::StoreReading{{4U, 5U}}, "ValidationOff107 D4");
    }
}

// ════════════════════════════════════════════════════════════════════════════════════════
// User Story 4 (part f), tasks.md T144 (SC-002; contract C-9.9; research decision D9): one cell
// per frame class of D9's table, over the enumeration rows of that class a rig in this binary
// drives. Each row reads, at its end, R (the store's {NextNumOut, NextNumIn}), the fromAdmin count
// for the Logout and the Rejects written, and a witness that the frame went the row's route (a
// frame dropped for any reason gets no fromAdmin either, so a "no fromAdmin" class needs one).
//
// Each row is asserted against the class's values, then the rows against each other:
// - with the knob on and fromAdmin accepting, a resetting class reads R {1, 1}; every other
//   reading reads NextNumIn as before the frame, plus one where the row consumes the frame's
//   number at NextNumIn (research's enumeration, "adv"): with the knob off NextNumOut moves with
//   what the route writes, so only NextNumIn is compared (spec SC-002, contract C-2.2);
// - the class's fromAdmin count;
// - the Reject count a rejecting fromAdmin draws on that route: one after fixpp's reply, none
//   where fixpp's own Logout was the one in flight (C-9.8) or in LogonSent (U-9, claim-ok: a
//   ruling id: ruling R9);
//   for a class that reaches no fromAdmin, the route's own Reject (stage 1's), a witness.
// The rows research's enumeration names for a class and no driver here reaches are listed, each
// with the cell that pins it alone, in the evidence file's T144 section.

struct PRow {
    std::string row;  // the enumeration row
    bool setup = false;
    std::string why;
    t107::StoreReading R;
    seqnum_t in_before = 0;  // NextNumIn before the frame
    seqnum_t adv = 0;        // the row's own advance: 1 where the frame's number is consumed
    int fA = 0;
    int Rj = 0;
    int want_rj = 0;
    bool route = false;
    std::string route_what;
    // The store read is the one the session writes: it held a NextNumIn above 1 before the frame
    // (a store no session wrote reads as a reset).
    bool store_seen = true;
};

[[nodiscard]] PRow prow_of(std::string row, StimulusRun const& o, seqnum_t adv, int want_rj,
                           bool route, std::string route_what) {
    PRow p;
    p.row = std::move(row);
    p.setup = o.run.setup;
    p.why = o.run.why;
    p.R = o.run.got.R;
    p.in_before = o.run.in_before;
    p.store_seen = o.run.store_before.has_value() && o.run.store_before->second > 1U;
    p.adv = adv;
    p.fA = o.run.got.fA;
    p.Rj = static_cast<int>(o.run.got.Rj);
    p.want_rj = want_rj;
    p.route = route;
    p.route_what = std::move(route_what);
    return p;
}

[[nodiscard]] PRow prow_of(std::string row, ColdRun const& o, seqnum_t adv, int want_rj, bool route,
                           std::string route_what) {
    PRow p;
    p.row = std::move(row);
    p.setup = o.setup;
    p.why = o.why;
    p.R = o.got.R;
    p.in_before = o.R_before ? o.R_before->second : 0U;
    p.store_seen = o.R_before.has_value() && o.R_before->second > 1U;
    p.adv = adv;
    p.fA = o.got.fA;
    p.Rj = static_cast<int>(o.got.Rj);
    p.want_rj = want_rj;
    p.route = route;
    p.route_what = std::move(route_what);
    return p;
}

// The route witness of a row that ends at once on its Logout: EOF at once, with the
// sequence_numbers_reset event where the route emits one.
[[nodiscard]] bool ended_with_event(StimulusRun const& o, int ev) {
    return o.run.got.end == t107::ending::eof_at_once && o.run.got.ev == ev;
}
[[nodiscard]] bool cold_ended(ColdRun const& o) {
    return o.state_after == std::optional<fsm_state>{fsm_state::Disconnected} &&
           o.got.end == t107::ending::eof_at_once && o.got.ev == 0;
}

// The class's values for every row, then the rows' agreement. reset: R {1, 1} (the knob on and a
// resetting class whose fromAdmin did not refuse); otherwise NextNumIn as before the frame plus
// the row's own advance.
void expect_parity(std::vector<PRow> const& rows, bool reset, int fA, std::string_view arm) {
    ASSERT_FALSE(rows.empty()) << arm << ": no row ran";
    auto const kept = [](PRow const& r) -> long long {
        if (!r.R) return -1;
        return static_cast<long long>(r.R->second) - static_cast<long long>(r.in_before) -
               static_cast<long long>(r.adv);
    };
    for (auto const& r : rows) {
        SCOPED_TRACE(std::string{arm} + ", row " + r.row);
        EXPECT_TRUE(r.setup) << "setup: " << r.why;
        if (!r.setup) continue;
        EXPECT_TRUE(r.store_seen) << "setup: the store read is not the session's";
        EXPECT_TRUE(r.route) << "the route witness: " << r.route_what;
        if (reset) {
            EXPECT_EQ(r.R, (t107::StoreReading{{1U, 1U}})) << "R: the reset under the knob";
        } else {
            EXPECT_EQ(kept(r), 0) << "R: NextNumIn " << (r.R ? r.R->second : 0U)
                                  << ", before the frame " << r.in_before << ", the row's advance "
                                  << r.adv;
        }
        EXPECT_EQ(r.fA, fA) << "fA: fromAdmin calls for the Logout";
        EXPECT_EQ(r.Rj, r.want_rj) << "Rj: the Rejects after the frame";
    }
    PRow const* first = nullptr;
    for (auto const& r : rows) {
        if (!r.setup) continue;
        if (first == nullptr) {
            first = &r;
            continue;
        }
        SCOPED_TRACE(std::string{arm} + ", row " + r.row + " against row " + first->row);
        EXPECT_EQ(r.fA, first->fA) << "fA differs between the routes";
        if (reset) {
            EXPECT_EQ(r.R, first->R) << "R differs between the routes";
        } else {
            EXPECT_EQ(kept(r), kept(*first)) << "NextNumIn kept differs between the routes";
        }
    }
}

// Engine107 Active at NextNumIn 5 under cfg, then the peer's frame built by make; the run is
// labelled by site.
// The config is built on the scene's own Engine107, so its store factory is that scene's.
[[nodiscard]] StimulusRun run_engine_at_five(std::function<SessionConfig(Engine107&)> const& cfg,
                                             t107::logout_answer answer,
                                             std::function<std::string(Engine107&)> const& make,
                                             const char* site) {
    Engine107 c;
    c.app->on_logout = answer;
    if (!c.start_at_five(cfg(c))) {
        StimulusRun o;
        o.run.why = "Active with NextNumIn 5";
        c.rig.stop();
        return o;
    }
    return send_and_read(c, make(c), site);
}

[[nodiscard]] SessionConfig parity_cfg(Engine107& c, session_role role, bool knob, bool validate) {
    auto cfg = c.cfg(role, knob);
    cfg.validate_sequence_numbers = validate;
    return cfg;
}

// A Logout on the Engine107 wire whose MsgSeqNum(34) field holds seq_field, or is absent when
// seq_field is empty.
[[nodiscard]] std::string engine_logout_seq_field(Engine107& c, std::string_view seq_field) {
    std::string body = "35=5\x01";
    if (!seq_field.empty()) body += "34=" + std::string{seq_field} + "\x01";
    body +=
        "49=TW\x01"
        "52=" +
        c.rig.sending_time() +
        "\x01"
        "56=ISLD\x01";
    return pr::frame(c.rig.begin_string, body);
}

// ── ReadableLogout (rows A2, A3, A7, C1, C3, C4, C7, D1, D5, D8a, D8b, D9, E1, E2-upper) ──

[[nodiscard]] std::vector<PRow> readable_rows(session_role role, bool knob,
                                              t107::logout_answer answer) {
    bool const rejects = answer == t107::logout_answer::reject;
    std::vector<PRow> rows;
    auto const engine_row = [&](std::string row, bool validate, seqnum_t seq, std::string extra,
                                seqnum_t adv) {
        auto const o = run_engine_at_five(
            [&](Engine107& c) { return parity_cfg(c, role, knob, validate); }, answer,
            [seq, extra](Engine107& c) { return c.rig.msg("5", seq, extra); }, "Parity107Engine");
        rows.push_back(prow_of(std::move(row), o, adv, rejects ? 1 : 0, ended_with_event(o, 1),
                               "EOF at once and the event"));
    };
    {
        auto const er = run_engine_too_low(role, knob, answer);
        StimulusRun o;
        o.run = er;
        rows.push_back(prow_of("D5", o, 0U, rejects ? 1 : 0, ended_with_event(o, 1),
                               "EOF at once and the event"));
    }
    engine_row("D1", true, 5U, {}, 1U);
    engine_row("E1", false, 3U, {}, 0U);
    engine_row("E2-upper", false, 7U, poss_dup_valid_122(), 0U);
    for (auto const& [row, make] :
         std::vector<std::pair<std::string, std::function<std::string(Engine107&, seqnum_t)>>>{
             {"D8a", logout_below}, {"D8b", logout_above}}) {
        auto const o = run_at_gap_deadline(role, knob, answer, make);
        rows.push_back(prow_of(row, o, 0U, rejects ? 1 : 0,
                               ended_with_event(o, 1) && o.run.got.text == kDeadlineText2,
                               "the deadline's Logout, EOF at once and the event"));
    }
    if (knob) {
        // run_armed sets the knob on: the armed rows run in the knob-on arms only.
        struct Armed {
            std::string row;
            armed_route route;
            bool validate;
            seqnum_t adv;
            std::function<std::string(Engine107&, seqnum_t)> make;
        };
        std::vector<Armed> const armed{
            {"C3", armed_route::too_low, true, 0U, logout_at},
            {"C1", armed_route::sending_time_reject, true, 1U, logout_at},
            {"C4", armed_route::gap_deadline, true, 0U, logout_at},
            {"C7", armed_route::sending_time_reject, false, 0U,
             [](Engine107& c, seqnum_t /*seq*/) { return c.rig.msg("5", 1); }},
        };
        for (auto const& a : armed) {
            auto const o = run_armed(role, a.route, answer, a.make, a.validate);
            rows.push_back(prow_of(a.row, o, a.adv, 0,
                                   ended_with_event(o, 1) && o.run.got.W == t107::written::none,
                                   "no Logout for the peer's, EOF at once and the event"));
        }
    }
    {
        High107 h{role, kImmediateT, knob};
        h.app->on_logout = answer;
        PRow p;
        p.row = "D9";
        p.setup = h.start();
        p.why = "Active at NextNumIn 2";
        if (p.setup) {
            p.in_before = h.s.next_in();
            auto const sb = gate_out_in(*h.st);
            p.store_seen = sb.has_value() && sb->second > 1U;
            auto const r = h.s.feed(h.s.logout(5));
            auto const got = h.read(t107::ending::eof_at_once,
                                    r.has_value() && h.s.state() == fsm_state::Disconnected);
            p.R = got.R;
            p.fA = got.fA;
            p.Rj = static_cast<int>(got.Rj);
            p.route = got.end == t107::ending::eof_at_once && got.ev == 1 &&
                      got.W == t107::written::plain;
        }
        p.want_rj = rejects ? 1 : 0;
        p.route_what = "the plain reply, Disconnected and the event";
        rows.push_back(std::move(p));
    }
    if (knob && !rejects) {
        // The rows whose rigs live in their own cells' helpers, read through each helper's out
        // parameter; the knob-on arm with fromAdmin accepting only.
        auto const helper_row = [&](std::string row, std::optional<t107::O5> const& got,
                                    t107::ending end, std::size_t ev, t107::written w,
                                    bool no_on_logout, std::string what) {
            PRow p;
            p.row = std::move(row);
            p.setup = got.has_value();
            p.why = "the helper's setup";
            if (got) {
                p.R = got->R;
                p.fA = got->fA;
                p.Rj = static_cast<int>(got->Rj);
                p.route = got->end == end && got->ev == std::optional<std::size_t>{ev} &&
                          got->W == w && (no_on_logout ? got->on_logout == 0 : got->on_logout == 1);
            }
            p.route_what = std::move(what);
            rows.push_back(std::move(p));
        };
        std::optional<t107::O5> o;
        mark_from_admin_at_receipt(role, ack_by::next_num_in_passes_s, &o);
        helper_row("D10", o, t107::ending::eof_at_once, 1U, t107::written::plain, false,
                   "the bound's plain acknowledgement, EOF, the event");
        o.reset();
        claimed_by_later_ending(role, false, &o);
        helper_row("D11a", o, t107::ending::eof_at_once, 0U, t107::written::text, false,
                   "the later ending's Logout, EOF");
        o.reset();
        claimed_by_graceful_close(role, false, &o);
        helper_row("D11b", o, t107::ending::close_after_wait, 0U, t107::written::plain, false,
                   "close's Logout, close() returned");
        o.reset();
        claimed_by_give_up(role, false, &o);
        helper_row("D11c", o, t107::ending::eof_at_once, 0U, t107::written::text, false,
                   "the give-up's Logout, Disconnected");
        o.reset();
        bound_claim_refused(role, false, &o);
        helper_row("D11d", o, t107::ending::eof_at_once, 0U, t107::written::text, false,
                   "the Logout in flight, Disconnected");
        o.reset();
        give_up_in_flight_peer_logout_accepted(role, peer_logout_at::next_num_in, &o);
        helper_row("D14 (i)", o, t107::ending::eof_at_once, 1U, t107::written::none, false,
                   "nothing written for the peer's Logout, Disconnected, the event");
        o.reset();
        give_up_in_flight_peer_logout_accepted(role, peer_logout_at::above, &o);
        helper_row("D14 (ii)", o, t107::ending::eof_at_once, 1U, t107::written::none, false,
                   "nothing written for the peer's Logout, Disconnected, the event");
        o.reset();
        close_in_flight_peer_logout(role, peer_logout_at::next_num_in, false, &o);
        helper_row("D15 at NextNumIn", o, t107::ending::close_after_wait, 1U, t107::written::none,
                   false, "nothing written for the peer's Logout, close() returned, the event");
        o.reset();
        close_in_flight_peer_logout(role, peer_logout_at::below, false, &o);
        helper_row("D15 below NextNumIn", o, t107::ending::close_after_wait, 1U,
                   t107::written::none, false,
                   "nothing written for the peer's Logout, close() returned, the event");
        if (role == session_role::acceptor) {
            o.reset();
            logon_received_too_low(true, false, &o);
            helper_row("F1", o, t107::ending::close_after_wait, 0U, t107::written::none, true,
                       "LogonReceived: nothing written, no event, no onLogout, close() returned");
        }
    }
    {
        auto const o = run_logout_sent(role, knob, answer, plain_logout(5));
        rows.push_back(prow_of("A7", o, 0U, 0, cold_ended(o) && o.woken == 1,
                               "Disconnected, phase 1 woken, no event"));
    }
    if (role == session_role::initiator) {
        auto const o = run_logon_sent(knob, answer, plain_logout(5));
        rows.push_back(
            prow_of(knob ? "A2" : "A3", o, 0U, 0, cold_ended(o), "Disconnected, no event"));
    }
    return rows;
}

TEST(Parity107, ReadableLogout_SameReadingOnEveryRoute) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        expect_parity(readable_rows(role, true, t107::logout_answer::accept), true, 1,
                      "knob on, fromAdmin accepts");
        expect_parity(readable_rows(role, false, t107::logout_answer::accept), false, 1,
                      "knob off, fromAdmin accepts");
        expect_parity(readable_rows(role, true, t107::logout_answer::reject), false, 1,
                      "knob on, fromAdmin rejects");
    }
}

// ── PossDupBelow (rows C5, D8d; A2, A3 and A7, claim-ok: a ruling id: ruling R13) ──────────

[[nodiscard]] std::vector<PRow> poss_dup_below_rows(session_role role, bool knob) {
    std::vector<PRow> rows;
    auto const accept = t107::logout_answer::accept;
    if (knob) {
        auto const o = run_armed(
            role, armed_route::too_low, accept,
            [](Engine107& c, seqnum_t seq) { return c.rig.msg("5", seq, poss_dup_valid_122()); });
        rows.push_back(prow_of("C5", o, 0U, 0,
                               ended_with_event(o, 1) && o.run.got.W == t107::written::none,
                               "the armed wait ended: EOF at once, the event, nothing written"));
    }
    {
        auto const o = run_at_gap_deadline(role, knob, accept, [](Engine107& c, seqnum_t /*seq*/) {
            return c.rig.msg("5", 1, poss_dup_valid_122());
        });
        rows.push_back(prow_of("D8d", o, 0U, 0,
                               ended_with_event(o, 1) && o.run.got.text == kDeadlineText2,
                               "the deadline's Logout, EOF at once and the event"));
    }
    {
        auto const o = run_logout_sent(role, knob, accept, poss_dup_logout(3));
        rows.push_back(prow_of("A7", o, 0U, 0, cold_ended(o) && o.woken == 1,
                               "Disconnected, phase 1 woken, no event"));
    }
    if (role == session_role::initiator) {
        auto const o = run_logon_sent(knob, accept, poss_dup_logout(3));
        rows.push_back(
            prow_of(knob ? "A2" : "A3", o, 0U, 0, cold_ended(o), "Disconnected, no event"));
    }
    return rows;
}

TEST(Parity107, PossDupBelow_SameReadingOnEveryRoute) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        expect_parity(poss_dup_below_rows(role, true), true, 0, "knob on");
        expect_parity(poss_dup_below_rows(role, false), false, 0, "knob off");
    }
}

// ── Stage1Refused (row D4, its halves above NextNumIn, row D8c) ────────────────────────────

[[nodiscard]] bool arm_d_route(StimulusRun const& o) {
    auto const w = wire_types(o.run.wire);
    return ended_with_event(o, 1) && w.types == "3;5;" && t107::field(w.reject, 371) == "122" &&
           t107::field(w.reject, 373) == "10";
}

[[nodiscard]] std::vector<PRow> stage1_refused_rows(session_role role, bool knob) {
    std::vector<PRow> rows;
    auto const accept = t107::logout_answer::accept;
    auto const arm_d = [&](std::string row, bool validate, seqnum_t seq, seqnum_t adv) {
        auto const o = run_engine_at_five(
            [&](Engine107& c) { return parity_cfg(c, role, knob, validate); }, accept,
            [seq](Engine107& c) { return c.rig.msg("5", seq, poss_dup_late_122()); },
            "Parity107Stage1");
        rows.push_back(prow_of(std::move(row), o, adv, 1, arm_d_route(o),
                               "stage 1's Reject (371=122, 373=10), then the Logout, the event"));
    };
    // The Reject consumes the number at NextNumIn only.
    arm_d("D4 at NextNumIn", true, 5U, 1U);
    arm_d("D4 below NextNumIn", true, 3U, 0U);
    arm_d("D4 above NextNumIn, validation off", false, 7U, 0U);
    {
        Engine107 c;
        c.app->on_logout = accept;
        StimulusRun o;
        if (c.start_active(gap_cfg(c, role, knob)) && open_gap_at_two(c)) {
            o = send_and_read(c, c.rig.msg("5", 6, poss_dup_late_122()), "Parity107Stage1Gap");
        } else {
            o.run.why = "Active, then the gap with a resend outstanding";
            c.rig.stop();
        }
        rows.push_back(prow_of("D4 above NextNumIn, a resend outstanding", o, 0U, 1, arm_d_route(o),
                               "stage 1's Reject (371=122, 373=10), then the Logout, the event"));
    }
    {
        auto const o = run_at_gap_deadline(role, knob, accept, [](Engine107& c, seqnum_t seq) {
            return c.rig.msg("5", seq, "43=Y\x01");
        });
        rows.push_back(prow_of("D8c", o, 0U, 0,
                               ended_with_event(o, 1) && o.run.got.text == kDeadlineText2,
                               "the deadline's Logout, no Reject, EOF at once and the event"));
    }
    return rows;
}

TEST(Parity107, Stage1Refused_SameReadingOnEveryRoute) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        expect_parity(stage1_refused_rows(role, true), true, 0, "knob on");
        expect_parity(stage1_refused_rows(role, false), false, 0, "knob off");
    }
}

// ── MsgSeqNumInvalid (rows C6, D3; A2, A3 and A7, claim-ok: a ruling id: ruling R13) ───────

[[nodiscard]] std::vector<PRow> invalid_seq_rows(session_role role, bool knob,
                                                 std::string_view field) {
    std::vector<PRow> rows;
    auto const accept = t107::logout_answer::accept;
    std::string const f{field};
    if (knob) {
        auto const o = run_armed(
            role, armed_route::too_low, accept,
            [f](Engine107& c, seqnum_t /*seq*/) { return engine_logout_seq_field(c, f); });
        rows.push_back(prow_of("C6", o, 0U, 0,
                               ended_with_event(o, 0) && o.run.got.W == t107::written::none,
                               "the armed wait ended: EOF at once, nothing written, no event"));
    }
    {
        auto const o = run_engine_at_five(
            [&](Engine107& c) { return parity_cfg(c, role, knob, true); }, accept,
            [f](Engine107& c) { return engine_logout_seq_field(c, f); }, "Parity107SeqZero");
        rows.push_back(prow_of("D3", o, 0U, 0,
                               ended_with_event(o, 0) && o.run.got.W == t107::written::none,
                               "the silent ending: EOF at once, nothing written, no event"));
    }
    {
        auto const o = run_logout_sent(role, knob, accept, invalid_seq_logout(f));
        rows.push_back(prow_of("A7", o, 0U, 0, cold_ended(o) && o.woken == 1,
                               "Disconnected, phase 1 woken, no event"));
    }
    if (role == session_role::initiator) {
        auto const o = run_logon_sent(knob, accept, invalid_seq_logout(f));
        rows.push_back(
            prow_of(knob ? "A2" : "A3", o, 0U, 0, cold_ended(o), "Disconnected, no event"));
    }
    return rows;
}

TEST(Parity107, MsgSeqNumInvalid_SameReadingOnEveryRoute) {
    for (auto const role : kRoles) {
        for (auto const& v : kInvalidSeqs) {
            SCOPED_TRACE(std::string{role_name(role)} + ", " + std::string{v.name});
            expect_parity(invalid_seq_rows(role, true, v.field), false, 0, "knob on");
            expect_parity(invalid_seq_rows(role, false, v.field), false, 0, "knob off");
        }
    }
}

// ── IdentityRefused (rows A4, B1) ──────────────────────────────────────────────────────────

[[nodiscard]] std::vector<PRow> identity_refused_rows(session_role role) {
    std::vector<PRow> rows;
    auto const accept = t107::logout_answer::accept;
    struct Wrong {
        std::string row;
        std::string begin_string;
        std::string sender;
    };
    std::vector<Wrong> const wrongs{{"B1, the CompIDs differ", "FIX.4.2", "XX"},
                                    {"B1, the BeginString differs", "FIX.4.4", "TW"}};
    for (auto const& w : wrongs) {
        auto const o = run_engine_at_five(
            [&](Engine107& c) { return parity_cfg(c, role, true, true); }, accept,
            [w](Engine107& c) {
                return pr::message(w.begin_string, "5", 5, w.sender, "ISLD", c.rig.sending_time());
            },
            "Parity107Identity");
        // 108 (B106, #738) FR-010 and FR-011 supersede both rows' silent ending: the identity
        // Logout as the reply to this Logout (no wait), NextNumIn + 1, no reset (data-model E-6);
        // for the CompIDs, Reject 9 first.
        bool const comp_id = w.begin_string == "FIX.4.2";
        rows.push_back(prow_of(w.row, o, 1U, comp_id ? 1 : 0,
                               ended_with_event(o, 0) && o.run.got.W == t107::written::text,
                               comp_id ? "Reject 9, then the identity Logout as the reply: EOF at "
                                         "once, a Logout with Text, no event"
                                       : "the identity Logout as the reply: EOF at once, a Logout "
                                         "with Text, no event"));
    }
    if (role == session_role::initiator) {
        bool refused = false;
        auto const o = run_logon_sent(true, accept, plain_logout(5), [](Cold107& c) {
            auto& s = c.r.s;
            s.cfg.security_profile =
                fixpp::session::SecurityProfile{fixpp::session::SecurityProfile::kind::mtls_ca};
            s.cfg.compid_authorization_policy.add_binding("CN=TW-PROD-01,O=Peer,C=US", {"TW"});
            s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
            c.r.app->session = s.session.get();
        });
        refused = o.state_after == std::optional<fsm_state>{fsm_state::Disconnected} &&
                  o.authz_failed && o.got.ev == 0 && o.got.W == t107::written::none;
        rows.push_back(prow_of("A4", o, 0U, 0, refused,
                               "the gate's event, Disconnected, nothing written, no reset event"));
    }
    return rows;
}

TEST(Parity107, IdentityRefused_SameReadingOnEveryRoute) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        expect_parity(identity_refused_rows(role), false, 0, "knob on");
    }
}

// ── Unreadable (rows A5, B3, C2) ───────────────────────────────────────────────────────────

// A Logout whose header carries a field whose tag is not a number.
[[nodiscard]] ColdFrame faulted_header_logout(std::uint32_t seq) {
    return [seq](rgs::Scene const& s) { return cold_logout(s, std::to_string(seq), "X1=1\x01"); };
}

[[nodiscard]] std::string parity_filler(std::size_t count) {
    std::string out;
    for (std::size_t i = 0; i < count; ++i) out += std::to_string(5000U + i) + "=v\x01";
    return out;
}

[[nodiscard]] std::vector<PRow> unreadable_rows(session_role role) {
    std::vector<PRow> rows;
    auto const accept = t107::logout_answer::accept;
    if (role == session_role::initiator) {
        auto const o = run_logon_sent(true, accept, faulted_header_logout(5));
        rows.push_back(prow_of("A5", o, 0U, 0,
                               o.state_after == std::optional<fsm_state>{fsm_state::Disconnected} &&
                                   o.got.ev == 0 && o.got.W == t107::written::none,
                               "the arm's refusal: Disconnected, nothing written, no event"));
    }
    {
        // Row B3: an in-sequence Logout that frames but fails the dictionary parse, the entry cap
        // lowered as T025's file does (092 contract C-6).
        High107 h{role, kImmediateT, true};
        PRow p;
        p.row = "B3";
        p.setup = h.start();
        p.why = "Active at NextNumIn 2";
        if (p.setup) {
            p.in_before = h.s.next_in();
            auto const sb = gate_out_in(*h.st);
            p.store_seen = sb.has_value() && sb->second > 1U;
            session_test_access::lower_inbound_entry_cap(*h.s.session,
                                                         fixpp::wire::default_max_offset_entries);
            (void)h.s.feed(
                h.s.frame("5", 2, parity_filler(fixpp::wire::default_max_offset_entries + 100U)));
            auto const got = h.read(t107::ending::eof_at_once, true);
            p.R = got.R;
            p.fA = got.fA;
            p.Rj = static_cast<int>(got.Rj);
            p.route = !h.s.session->is_open() && h.s.state() == fsm_state::Disconnected;
        }
        p.route_what = "the late parse failure's close";
        rows.push_back(std::move(p));
    }
    {
        // Row C2: the armed wait, NextNumIn at seqnum_max, a Logout there: check_inbound refuses
        // it (overflow), an internal ending.
        t105::DirectRig d{role, [](SessionConfig& c) { c.reset_on_logout = true; }};
        PRow p;
        p.row = "C2";
        p.setup = d.to_active();
        p.why = "Active";
        if (p.setup) {
            (void)d.s.feed(
                rgs::Scene::raw("0", 2, "TW", d.s.sending_time(std::chrono::seconds{-600})));
            p.setup = d.completed("5") == 1U &&
                      session_test_access::ending_wait_phase(*d.s.session) == ending_phase::armed;
            p.why = "the SendingTime Reject's ending Logout armed no wait";
        }
        if (p.setup) {
            auto& mgr = session_test_access::seqnum_mgr(*d.s.session);
            fixpp::session::seqnum_manager_test_access::set_counters(
                mgr, fixpp::session::seqnum_max, mgr.peek_outbound());
            p.in_before = d.s.next_in();
            int const fa_before = d.app->from_admin_logouts;
            (void)d.s.feed(
                rgs::Scene::raw("5", fixpp::session::seqnum_max, "TW", d.s.sending_time()));
            p.R = std::pair<seqnum_t, seqnum_t>{mgr.peek_outbound(), d.s.next_in()};
            p.fA = d.app->from_admin_logouts - fa_before;
            p.route = d.closed() && d.s.state() == fsm_state::Disconnected;
            (void)d.run(d.s.session->close(close_mode::terminal), "Parity107/C2/close");
        }
        p.route_what = "the internal ending: the session closed at once";
        rows.push_back(std::move(p));
    }
    return rows;
}

TEST(Parity107, Unreadable_SameReadingOnEveryRoute) {
    for (auto const role : kRoles) {
        SCOPED_TRACE(role_name(role));
        expect_parity(unreadable_rows(role), false, 0, "knob on");
    }
}

// ── AcceptorFirstFrame (row A1) ────────────────────────────────────────────────────────────

TEST(Parity107, AcceptorFirstFrame_SameReadingOnEveryRoute) {
    for (bool const knob : {true, false}) {
        SCOPED_TRACE(knob ? "knob on" : "knob off");
        Cold107 c{session_role::acceptor, knob, t107::logout_answer::accept};
        auto& s = c.r.s;
        PRow p;
        p.row = "A1";
        auto open_fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                       s.session->open(), asio::use_future);
        p.setup = s.pump_until([&] { return rgs::Scene::ready(open_fut); }) &&
                  open_fut.get().has_value() && s.state() == fsm_state::NotConnected;
        p.why = "open(), NotConnected";
        if (p.setup) {
            ColdRun o;
            feed_cold(c, plain_logout(2), o);
            p.R = c.store();
            p.in_before = o.R_before ? o.R_before->second : 0U;
            p.fA = o.got.fA;
            p.Rj = static_cast<int>(o.got.Rj);
            p.route = s.state() == fsm_state::Disconnected && o.got.ev == 0 &&
                      o.got.W == t107::written::none && c.app->logouts == 0;
        }
        p.route_what = "no session: Disconnected, nothing written, no event, no onLogout";
        expect_parity({p}, false, 0, "the acceptor's first frame");
    }
}

}  // namespace
