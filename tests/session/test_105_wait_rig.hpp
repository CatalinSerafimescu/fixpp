// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_105_wait_rig.hpp — the plaintext Engine rig of
// tests/session/test_105_logout_wait.cpp (105 tasks.md T042 onwards), its routes to fixpp's R-2
// ending Logout and their readings, shared with the 107-too-low-peer-logout cells (107 tasks.md
// T031, which lifted them here from that file).
//
// The rig's oracle, its competing timeouts and its routes are described in the file comment of
// tests/session/test_105_logout_wait.cpp. No ASSERT_* runs between a rig's start() and its stop():
// the helpers below record inside that window and assert after stop().
#pragma once

#include <gtest/gtest.h>

#include <array>
#include <asio/co_spawn.hpp>
#include <asio/error.hpp>
#include <asio/io_context.hpp>
#include <asio/use_future.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fixpp/session/admin_messages.hpp>
#include <fixpp/session/application.hpp>
#include <fixpp/session/direction.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/session/session_event.hpp>
#include <functional>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "session/plain_engine_rig.hpp"
#include "session/test_105_direct_rig.hpp"
#include "session/test_105_support.hpp"
#include "support/memory_store_test_access.hpp"
#include "support/seqnum_manager_test_access.hpp"
#include "support/session_executor_of.hpp"
#include "support/session_test_access.hpp"

namespace fixpp::test_support::t105 {

using fixpp::session::fsm_state;
using fixpp::session::seqnum_t;
using fixpp::session::session_role;
using fixpp::session::session_test_access;
using fixpp::session::SessionConfig;
namespace pr = fixpp::test_support::plain_rig;

// The wall time an "at once" reading waits with the mock clock still. It bounds the cell's
// failure, not the close.
inline constexpr std::chrono::milliseconds kWallCap{1500};

// A SendingTime(52) far outside the session's MaxLatency of the mock clock's now.
inline constexpr std::string_view kStaleSendingTime = "20230101-00:00:00.000";
// An OrigSendingTime(122) later than any SendingTime(52) a cell stamps on the mock clock, whose
// UTC side stays within its first hour.
inline constexpr std::string_view kLateOrigSendingTime = "20240101-01:00:00.000";
// An OrigSendingTime(122) earlier than any SendingTime(52) a cell stamps: a valid one.
inline constexpr std::string_view kEarlyOrigSendingTime = "20231231-23:00:00.000";

// Counts the lifecycle callbacks and the inbound Logouts and application messages delivered.
class WaitApp final : public fixpp::session::Application {
public:
    int logons = 0;
    int logouts = 0;
    int from_admin_logouts = 0;
    int from_app = 0;

    void onLogon(const fixpp::session::SessionId& /*id*/) override { ++logons; }
    void onLogout(const fixpp::session::SessionId& /*id*/) override { ++logouts; }
    std::function<void(std::string_view)> to_admin_hook;
    void toAdmin(const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
                 const fixpp::session::SessionId& /*id*/) override {
        if (to_admin_hook) to_admin_hook(msg.msg_type());
    }
    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        if (msg.msg_type() == "5") ++from_admin_logouts;
        return {};
    }
    fixpp::core::expected_t<void> fromApp(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& /*msg*/,
        const fixpp::session::SessionId& /*id*/) override {
        ++from_app;
        return {};
    }
};

// The store's next numbers (inbound, outbound), read synchronously from the MemoryStore under a
// GateStore: a MemoryStore call completes without suspending, so a private io_context runs it.
[[nodiscard]] inline std::pair<seqnum_t, seqnum_t> store_numbers(t105::gate_store_state& st) {
    asio::io_context tmp;
    auto in = asio::co_spawn(
        tmp, st.inner->next_seqnum(fixpp::session::direction_t::inbound, false), asio::use_future);
    auto out = asio::co_spawn(
        tmp, st.inner->next_seqnum(fixpp::session::direction_t::outbound, false), asio::use_future);
    tmp.run();
    auto const i = in.get();
    auto const o = out.get();
    return {i ? *i : 0U, o ? *o : 0U};
}

// One plaintext Engine session over a GateStore, reset_on_logout set.
struct WaitCell {
    std::shared_ptr<WaitApp> app = std::make_shared<WaitApp>();
    pr::Rig rig{app};
    std::shared_ptr<t105::gate_store_state> st = std::make_shared<t105::gate_store_state>();

    [[nodiscard]] SessionConfig cfg(session_role role) {
        auto c = rig.cfg(role);
        c.reset_on_logout = true;
        c.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        return c;
    }
    // Active, the session's Logon handling ended (t105::run_until_logon_handled), and the
    // session's Logon (the acceptor's reply) read by the peer.
    [[nodiscard]] bool start_active(SessionConfig c) {
        bool const loop_on = t105::liveness_on(c);
        return rig.start(std::move(c)) && rig.to_active() &&
               t105::run_until_logon_handled(rig, loop_on) && rig.run_until([this] {
                   return !pr::frames_of_type(rig.peer.received, "A").empty();
               });
    }
    [[nodiscard]] std::string wire_since(std::size_t mark) const {
        return rig.peer.received.substr(std::min(mark, rig.peer.received.size()));
    }
    [[nodiscard]] std::size_t count_since(std::size_t mark, std::string_view type) const {
        return pr::frames_of_type(wire_since(mark), type).size();
    }
    [[nodiscard]] seqnum_t next_in() const {
        auto const s = rig.session();
        return s ? session_test_access::seqnum_mgr(*s).next_inbound_unsafe() : 0U;
    }
    // The inbound advances persisted since the call mark: next_seqnum(inbound, true) calls.
    [[nodiscard]] std::size_t inbound_persists_since(std::size_t call_mark) const {
        std::size_t n = 0;
        for (std::size_t i = call_mark; i < st->calls.size(); ++i) {
            if (st->calls[i] == t105::store_call::increment_inbound) ++n;
        }
        return n;
    }
    // The "at once" reading: the peer's read ends within the wall cap with the mock clock still,
    // in EOF; the store is read at the first pass that sees the read ended.
    [[nodiscard]] bool eof_at_once(const char* site,
                                   std::optional<std::pair<seqnum_t, seqnum_t>>* at_eof = nullptr) {
        bool const ended = t105::pump_until_peer_read_ends(
            rig.ioc,
            [&] {
                if (rig.peer.read_ended && at_eof != nullptr && !at_eof->has_value()) {
                    *at_eof = store_numbers(*st);
                }
                return rig.peer.read_ended;
            },
            kWallCap, site);
        return ended && t105::ended_in_eof(rig.peer, site);
    }
    // Steps the mock clock by step, then the bounded drive.
    void advance(std::chrono::nanoseconds step) {
        (void)t105::advance_and_drive(*rig.clock, rig.ioc, step, 256);
    }
    // The peer's read is still open after a bounded drive with the clock still.
    [[nodiscard]] bool still_open() {
        (void)t105::drive_bounded(rig.ioc, 256);
        rig.settle(std::chrono::milliseconds{20});
        return !rig.peer.read_ended;
    }
};

// ── The routes to an R-2 ending Logout after Active ──────────────────────────────────────

enum class route : std::uint8_t { too_low, gap_deadline, sending_time_reject, orig_sending_time };

[[nodiscard]] inline const char* route_name(route r) {
    switch (r) {
        case route::too_low:
            return "too-low";
        case route::gap_deadline:
            return "gap-deadline";
        case route::sending_time_reject:
            return "SendingTime-Reject";
        case route::orig_sending_time:
            return "OrigSendingTime-Reject";
    }
    return "?";
}

// The HeartBtInt of a route's cells: the gap-deadline route steps the mock clock to twice it.
[[nodiscard]] inline std::chrono::seconds heartbt_of(route r) {
    return r == route::gap_deadline ? std::chrono::seconds{10} : std::chrono::seconds{30};
}

[[nodiscard]] inline SessionConfig route_cfg(WaitCell& c, session_role role, route r) {
    auto cfg = c.cfg(role);
    cfg.heartbeat_interval = heartbt_of(r);
    cfg.test_request_threshold = std::chrono::milliseconds{heartbt_of(r)};
    return cfg;
}

// What the route left: the session's ending Logout on the wire, the mark before it, and the
// number the peer's next in-sequence frame would carry from its own point of view.
struct Ending {
    bool logout_on_wire = false;
    bool active_at_logout = false;  // the positive control: established after the Logout
    std::size_t mark = 0;           // the peer's wire mark before the stimulus that drew it
    seqnum_t peer_next = 0;         // the peer's next number by the route (contract C-2.2)
    std::string why;                // the setup miss, when logout_on_wire is false
};

// Drives c, Active, along r until the session's ending Logout is on the wire.
inline Ending drive_route(WaitCell& c, route r) {
    Ending e;
    auto& rig = c.rig;
    switch (r) {
        case route::too_low: {
            rig.peer.send(rig.heartbeat(2));
            if (!rig.run_until([&] { return c.next_in() == 3U; })) {
                e.why = "the Heartbeat at 2 did not advance NextNumIn";
                return e;
            }
            e.mark = rig.peer.received.size();
            rig.peer.send(rig.heartbeat(2));
            e.peer_next = 2;  // the peer is behind: its next frames are below NextNumIn
            break;
        }
        case route::sending_time_reject: {
            e.mark = rig.peer.received.size();
            rig.peer.send(pr::message(rig.begin_string, "0", 2, "TW", "ISLD", kStaleSendingTime));
            e.peer_next = 3;  // the Reject consumed 2
            break;
        }
        case route::orig_sending_time: {
            e.mark = rig.peer.received.size();
            rig.peer.send(rig.msg("0", 2,
                                  "43=Y\x01"
                                  "122=" +
                                      std::string{kLateOrigSendingTime} + "\x01"));
            e.peer_next = 3;  // the Reject consumed 2
            break;
        }
        case route::gap_deadline: {
            auto const mark = rig.peer.received.size();
            rig.peer.send(rig.heartbeat(5));
            if (!rig.run_until([&] { return c.count_since(mark, "2") == 1U; })) {
                e.why = "the Heartbeat at 5 drew no ResendRequest";
                return e;
            }
            // Frames above NextNumIn keep the peer alive and are ignored before the deadline.
            seqnum_t seq = 6;
            auto const step = heartbt_of(r) / 2;
            for (int i = 0; i < 3; ++i) {
                c.advance(step);
                // deliver() waits for the peer's write and settles, so the frame is read
                // before the clock moves again.
                if (!rig.deliver(rig.heartbeat(seq++))) {
                    e.why = "a peer write before the deadline did not complete";
                    return e;
                }
            }
            c.advance(step);  // the deadline: twice HeartBtInt from the ResendRequest
            e.mark = rig.peer.received.size();
            rig.peer.send(rig.heartbeat(seq++));
            e.peer_next = seq;  // the peer is ahead: its next frames are above NextNumIn
            break;
        }
    }
    e.logout_on_wire =
        rig.run_until([&] { return c.count_since(e.mark, "5") == 1U; }, std::chrono::seconds{3});
    if (!e.logout_on_wire) {
        e.why = std::string{"no ending Logout on the "} + route_name(r) +
                " route; the peer read: " + c.wire_since(e.mark);
        return e;
    }
    (void)t105::drive_bounded(rig.ioc, 256);
    e.active_at_logout = rig.state() == fsm_state::Active;
    return e;
}

// The sequence_numbers_reset{by_peer_request = false} events in the session's ring.
[[nodiscard]] inline std::size_t peer_logout_reset_events_of(fixpp::session::Session const& s) {
    std::size_t n = 0;
    for (auto const& ev : s.recent_events()) {
        if (auto const* r =
                std::get_if<fixpp::session::session_event_sequence_numbers_reset>(&ev)) {
            n += static_cast<std::size_t>(!r->by_peer_request);
        }
    }
    return n;
}

struct ResponseReading {
    Ending e;
    bool eof = false;
    std::optional<std::pair<seqnum_t, seqnum_t>> store_at_eof;
    std::size_t persists_after_logout = 0;
    std::optional<std::size_t> events_after_logout;  // the reset events since the peer's Logout
    std::size_t rejects_after_logout = 0;
    std::size_t logouts_written_after = 0;
    int from_admin_logouts = 0;
    int logouts = 0;
    int logouts_at_wait = -1;
};

inline ResponseReading run_response(session_role role, route r, std::string_view extra = {},
                                    std::optional<seqnum_t> peer_seq = std::nullopt) {
    WaitCell c;
    ResponseReading out;
    bool const up = c.start_active(route_cfg(c, role, r));
    if (up) out.e = drive_route(c, r);
    if (!up) out.e.why = "setup: the session did not reach Active";
    if (out.e.logout_on_wire && out.e.active_at_logout) {
        out.logouts_at_wait = c.app->logouts;
        auto const wire_mark = c.rig.peer.received.size();
        auto const call_mark = c.st->calls.size();
        auto const s = c.rig.session();
        std::size_t const events_before = s ? peer_logout_reset_events_of(*s) : 0U;
        c.rig.peer.send(c.rig.msg("5", peer_seq.value_or(out.e.peer_next), extra));
        out.eof = c.eof_at_once(route_name(r), &out.store_at_eof);
        out.persists_after_logout = c.inbound_persists_since(call_mark);
        if (s) out.events_after_logout = peer_logout_reset_events_of(*s) - events_before;
        out.rejects_after_logout = c.count_since(wire_mark, "3");
        out.logouts_written_after = c.count_since(wire_mark, "5");
    }
    c.rig.stop();
    out.from_admin_logouts = c.app->from_admin_logouts;
    out.logouts = c.app->logouts;
    return out;
}

// What a response reading must show beside the observables every response shares: the inbound
// advances persisted and the fromAdmin calls for the peer's Logout, the store's numbers when the
// peer read EOF, and, when set, the Rejects written after the peer's Logout and the
// sequence_numbers_reset events emitted for it.
struct ResponseExpect {
    std::size_t persists = 0;
    int from_admin_logouts = 0;
    std::optional<std::pair<seqnum_t, seqnum_t>> store_at_eof;
    std::optional<std::size_t> rejects = std::nullopt;
    std::optional<std::size_t> events = std::nullopt;
};

inline void expect_response(ResponseReading const& o, ResponseExpect const& want,
                            const char* site) {
    EXPECT_TRUE(o.e.logout_on_wire) << site << ": " << o.e.why;
    EXPECT_TRUE(o.e.active_at_logout)
        << site << ": the positive control, the session was not established after its Logout";
    EXPECT_EQ(o.logouts_at_wait, 0) << site << ": onLogout fired before the wait ended";
    EXPECT_TRUE(o.eof) << site << ": the peer's read did not end in EOF after its Logout";
    EXPECT_EQ(o.store_at_eof, want.store_at_eof)
        << site << ": the store's numbers when the peer read EOF";
    EXPECT_EQ(o.persists_after_logout, want.persists)
        << site << ": NextNumIn advanced for the peer's Logout";
    EXPECT_EQ(o.from_admin_logouts, want.from_admin_logouts)
        << site << ": fromAdmin for the peer's Logout";
    if (want.rejects) {
        EXPECT_EQ(o.rejects_after_logout, *want.rejects)
            << site << ": the Rejects written for the peer's Logout";
    }
    if (want.events) {
        EXPECT_EQ(o.events_after_logout, want.events)
            << site << ": the sequence_numbers_reset events for the peer's Logout";
    }
    EXPECT_EQ(o.logouts_written_after, 0U) << site << ": a reply Logout was written";
    EXPECT_EQ(o.logouts, 1) << site << ": onLogout";
}

// Opens a gap: a Heartbeat at 5 draws fixpp's ResendRequest for 2 onwards.
inline bool open_gap(WaitCell& c) {
    auto const mark = c.rig.peer.received.size();
    c.rig.peer.send(c.rig.heartbeat(5));
    return c.rig.run_until([&] { return c.count_since(mark, "2") == 1U; });
}

// The frames fixpp wrote to the peer, each closed by its CheckSum(10): the next outbound
// number is one past them when no reset was made.
[[nodiscard]] inline seqnum_t written_frames(WaitCell const& c) {
    seqnum_t n = 0;
    for (std::size_t at = c.rig.peer.received.find("\x01"
                                                   "10=");
         at != std::string::npos; at = c.rig.peer.received.find("\x01"
                                                                "10=",
                                                                at + 1)) {
        ++n;
    }
    return n;
}

struct PeerLogoutEnding {
    bool setup = false;                // the route reached its stimulus
    std::string why;                   // the setup miss
    std::vector<std::string> logouts;  // fixpp's Logouts after the stimulus
    std::vector<std::string> rejects;  // fixpp's Rejects after the stimulus
    bool eof = false;                  // EOF at once with the clock still
    std::optional<fsm_state> state_at_eof;
    seqnum_t next_in_at_eof = 0;
    std::size_t persists = 0;           // inbound advances persisted since the stimulus
    std::optional<std::size_t> events;  // the reset events since the stimulus
    seqnum_t frames_at_eof = 0;
    std::optional<std::pair<seqnum_t, seqnum_t>> store_at_eof;
    int from_admin_logouts = 0;
    int logouts_cb = 0;
};

// The gap-deadline route of drive_route, its last frame the peer's Logout that the callback
// builds (given the number the route reaches, the peer's next frame above NextNumIn).
inline PeerLogoutEnding run_logout_at_gap_deadline(
    session_role role, std::function<std::string(WaitCell&, seqnum_t)> const& logout) {
    WaitCell c;
    PeerLogoutEnding o;
    if (!c.start_active(route_cfg(c, role, route::gap_deadline)) || !open_gap(c)) {
        o.why = "setup: Active, then the gap";
        c.rig.stop();
        return o;
    }
    seqnum_t seq = 6;
    bool delivered = true;
    for (int i = 0; i < 3 && delivered; ++i) {
        // Staging (ci/mock-clock-staging-sweep.sh): KIND A, the gap deadline is read from the
        // clock by the next inbound frame's handler, with no waiter; a liveness sleep the
        // advance may wake is not the oracle.
        c.advance(heartbt_of(route::gap_deadline) / 2);
        delivered = c.rig.deliver(c.rig.heartbeat(seq++));
    }
    std::size_t mark = 0;
    if (delivered) {
        // Staging (ci/mock-clock-staging-sweep.sh): KIND A, as the loop's advance above: the
        // frame after it reads the gap deadline from the clock.
        c.advance(heartbt_of(route::gap_deadline) / 2);
        mark = c.rig.peer.received.size();
        o.setup = c.count_since(0, "5") == 0U;
        if (!o.setup) o.why = "setup: a Logout before the stimulus";
    } else {
        o.why = "setup: a peer write before the deadline did not complete";
    }
    if (o.setup) {
        auto const call_mark = c.st->calls.size();
        auto const s = c.rig.session();
        std::size_t const events_before = s ? peer_logout_reset_events_of(*s) : 0U;
        c.rig.peer.send(logout(c, seq));
        o.eof = c.eof_at_once("PeerLogoutAtGapDeadline", &o.store_at_eof);
        o.state_at_eof = c.rig.state();
        o.next_in_at_eof = c.next_in();
        o.persists = c.inbound_persists_since(call_mark);
        if (s) o.events = peer_logout_reset_events_of(*s) - events_before;
        o.frames_at_eof = written_frames(c);
        o.logouts = pr::frames_of_type(c.wire_since(mark), "5");
        o.rejects = pr::frames_of_type(c.wire_since(mark), "3");
    }
    c.rig.stop();
    o.from_admin_logouts = c.app->from_admin_logouts;
    o.logouts_cb = c.app->logouts;
    return o;
}

// The store's numbers at EOF after the gap deadline's Logout: unchanged (NextNumIn 2, the next
// outbound one past the frames written), or reset to 1 and 1.
enum class gap_store : std::uint8_t { unchanged, reset_to_one };

// The gap deadline's Logout at NextNumIn 2, no Reject, no wait; the store's numbers, the
// fromAdmin calls for the peer's Logout and, when set, the reset events, as the caller states.
// NextNumIn not moved by the peer's Logout reads as no inbound persist for it; with the store
// reset by EOF the session's NextNumIn reads 1 there, so the value 2 is read only when the store
// is unchanged.
inline void expect_gap_deadline_logout_no_wait(PeerLogoutEnding const& o, gap_store store,
                                               int from_admin_logouts, const char* site,
                                               std::optional<std::size_t> events = std::nullopt) {
    EXPECT_TRUE(o.setup) << site << ": " << o.why;
    EXPECT_EQ(o.logouts.size(), 1U) << site << ": the deadline's Logout was not written once";
    EXPECT_TRUE(!o.logouts.empty() &&
                o.logouts.front().find("\x01"
                                       "58=ResendRequest unanswered, expecting MsgSeqNum 2\x01") !=
                    std::string::npos)
        << site << ": the Logout's Text(58) is not the deadline's: "
        << (o.logouts.empty() ? std::string{} : o.logouts.front());
    EXPECT_TRUE(o.rejects.empty()) << site << ": a Reject was written at the deadline";
    EXPECT_TRUE(o.eof) << site << ": no EOF at once after the deadline's Logout: a wait was armed";
    EXPECT_EQ(o.state_at_eof, std::optional<fsm_state>{fsm_state::Disconnected}) << site;
    EXPECT_EQ(o.persists, 0U) << site << ": NextNumIn advanced for the peer's Logout";
    if (store == gap_store::unchanged) {
        EXPECT_EQ(o.next_in_at_eof, 2U) << site << ": NextNumIn moved for the peer's Logout";
    }
    auto const want_store = store == gap_store::unchanged
                                ? std::pair<seqnum_t, seqnum_t>{2U, o.frames_at_eof + 1U}
                                : std::pair<seqnum_t, seqnum_t>{1U, 1U};
    EXPECT_EQ(o.store_at_eof, (std::optional<std::pair<seqnum_t, seqnum_t>>{want_store}))
        << site << ": the store's numbers at EOF";
    EXPECT_EQ(o.from_admin_logouts, from_admin_logouts)
        << site << ": fromAdmin for the peer's Logout";
    EXPECT_EQ(o.logouts_cb, 1) << site << ": onLogout";
    if (events) {
        EXPECT_EQ(o.events, events) << site << ": the sequence_numbers_reset events";
    }
}

}  // namespace fixpp::test_support::t105
