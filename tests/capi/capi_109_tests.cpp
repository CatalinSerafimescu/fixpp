// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/capi/capi_109_tests.cpp — 109-active-refusal-endings (contract C-8.2 and C-9; spec FR-015,
// FR-018): what a C caller and its peer see of the feature.
//
// In every cell a C-ABI initiator on a real-time clock faces a raw TCP peer
// (recovery_liveness_capi_support.hpp, on inbound_frame_dispositions_capi_support.hpp's engine).
// The cells read fixpp_session_is_established, the results of fixpp_session_send and
// fixpp_session_close, the messages the receive callback was invoked for, and the frames the peer
// reads. An application message the peer sends last is each cell's positive control: its delivery
// means every frame before it was decided. The close cell also reads the Session behind the handle,
// through the engine's internal registry, for its precondition only.
//
// Competing timers: the heartbeat interval of a cell that needs no liveness traffic outlasts the
// cell, and the ending wait's bound (kLogoutTimeout) is named where a cell ends before it.

#include <gtest/gtest.h>

#include <asio/awaitable.hpp>
#include <asio/co_spawn.hpp>
#include <asio/use_future.hpp>
#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "capi_internal.hpp"
#include "fix/c_api/session.h"
#include "fixpp/session/session.hpp"
#include "recovery_liveness_capi_support.hpp"
#include "support/session_test_access.hpp"

using namespace fixpp::capi_test::rl;

namespace {

namespace ifd = fixpp::capi_test::ifd;
using Received = std::vector<std::string>;

constexpr std::uint32_t kQuietHeartBtInt = 30;
// SessionConfig's default logout_disconnect_timeout_ms, which the C ABI has no setter for.
constexpr std::chrono::milliseconds kLogoutTimeout{2000};

// One session against its raw peer. The session's CompIDs are the engine rig's.
struct Scene {
    PeerLine line;
    ifd::CInitiator engine;
    CSession session;  // the same handle, for the support header's observers

    explicit Scene(std::function<void(fixpp_session_config_t*)> const& configure = {},
                   std::uint32_t heartbeat_s = kQuietHeartBtInt)
        : line{Wire{ifd::kEngineCompId, ifd::kPeerCompId}},
          engine{line.sock.port(), heartbeat_s, configure},
          heartbeat_s_{heartbeat_s} {
        session.handle = engine.session;
    }
    // A peer whose receive buffer is small, so that a write can park.
    explicit Scene(int receive_buffer_bytes)
        : line{Wire{ifd::kEngineCompId, ifd::kPeerCompId}, receive_buffer_bytes},
          engine{line.sock.port(), kQuietHeartBtInt},
          heartbeat_s_{kQuietHeartBtInt} {
        session.handle = engine.session;
    }

    // Established, with the peer's Logon at 1: the next number either side expects is 2.
    [[nodiscard]] bool establish() {
        return engine.start() && answer_logon(session, line, heartbeat_s_).has_value();
    }
    [[nodiscard]] bool received(Received const& want) {
        auto const until = steady::now() + kStepBudget;
        while (engine.rec.received_snapshot() != want && steady::now() < until) {
            std::this_thread::sleep_for(kSlice);
        }
        return engine.rec.received_snapshot() == want;
    }
    // The next frame the session sends, or "" within the step budget.
    [[nodiscard]] std::string next_frame() {
        auto const f = line.read_next(steady::now() + kStepBudget);
        return f ? f->frame : std::string{};
    }

private:
    std::uint32_t heartbeat_s_;
};

// A frame from the peer whose MsgSeqNum(34) is the text given.
std::string frame_at(Scene const& s, std::string_view msg_type, std::string const& seq,
                     std::string const& fields) {
    return frame44("35=" + std::string{msg_type} + "\x01" +
                   fix_fields({{34, seq},
                               {49, s.line.wire.peer_comp_id},
                               {52, utc_now_sending_time()},
                               {56, s.line.wire.engine_comp_id}}) +
                   fields);
}

std::string type_of(std::string const& frame) { return field(frame, 35); }

// The Reject of an unreadable 34.
void expect_reject(std::string const& frame, std::string_view reason) {
    ASSERT_EQ(type_of(frame), "3") << printable(frame);
    EXPECT_EQ(field(frame, 45), "0");
    EXPECT_EQ(field(frame, 371), "34");
    EXPECT_EQ(field(frame, 373), reason);
}

// A Logout of fixpp's is being written while the session is still Active, read on its executor.
// False, too, when there is no Session or the read did not return within kStepBudget.
bool logout_in_flight_while_active(CSession const& s) {
    auto const* h = reinterpret_cast<fixpp_session const*>(s.handle);
    if (h->engine == nullptr || h->engine->state_ == nullptr ||
        !h->engine->state_->engine_.has_value()) {
        return false;
    }
    auto const p = h->engine->state_->engine_->lookup(h->id);
    if (!p) return false;
    auto fut = asio::co_spawn(
        p->executor().underlying(),
        [weak = std::weak_ptr<fixpp::session::Session>{p}]() -> asio::awaitable<bool> {
            auto const q = weak.lock();
            co_return q != nullptr&& fixpp::session::session_test_access::logout_in_flight(*q) &&
                q->state() == fixpp::session::fsm_state::Active;
        },
        asio::use_future);
    return fut.wait_for(kStepBudget) == std::future_status::ready && fut.get();
}

}  // namespace

// C-8.2. The setter over a live session. An order with an unreadable 34 stands where the peer's
// number 2 belongs, and the next order is at 3. With true, as with no call, 2 was used up and the
// order at 3 is delivered; with false 2 is still expected, so the order at 3 draws a ResendRequest
// from 2 and is not delivered until 2 is filled.
TEST(Capi109, Switch_BothSettings) {
    enum class Setting : std::uint8_t { not_called, advance, keep };
    for (auto const setting : {Setting::not_called, Setting::advance, Setting::keep}) {
        SCOPED_TRACE(setting == Setting::not_called ? "no call"
                     : setting == Setting::advance  ? "true"
                                                    : "false");
        Scene s{[setting](fixpp_session_config_t* sc) {
            if (setting == Setting::not_called) return;
            EXPECT_EQ(fixpp_session_config_set_advance_on_unreadable_seqnum(
                          sc, setting == Setting::advance),
                      FIXPP_ERR_OK);
        }};
        ASSERT_TRUE(s.establish()) << "setup";
        EXPECT_TRUE(s.line.write(frame_at(s, "D", "X", order_fields("UNREADABLE"))));
        expect_reject(s.next_frame(), "6");
        EXPECT_TRUE(s.line.write(s.line.wire.order(3, "C3")));
        if (setting == Setting::keep) {
            auto const rr = s.next_frame();
            EXPECT_EQ(type_of(rr), "2") << printable(rr);
            EXPECT_EQ(field(rr, 7), "2");
            EXPECT_TRUE(s.line.write(s.line.wire.gap_fill(2, 4)));
            EXPECT_TRUE(s.line.write(s.line.wire.order(4, "C4")));
            EXPECT_TRUE(s.received({"C4"}));
        } else {
            EXPECT_TRUE(s.received({"C3"})) << "the number was kept";
        }
        EXPECT_TRUE(s.session.established());
    }
}

// C-9, fixpp_session_register_callback, _register_send_callback, _is_established and _send. A
// second Logon is not delivered: the peer reads a Logout naming it, and until the peer answers the
// session reads established and refuses a send, which the send callback does not see. The peer's
// Logout then ends it, well before the wait's bound.
TEST(Capi109, SecondLogon_LogoutNotDelivered) {
    Scene s;
    ASSERT_TRUE(s.establish()) << "setup";
    EXPECT_TRUE(s.line.write(s.line.wire.order(2, "C2")));
    ASSERT_TRUE(s.received({"C2"})) << "setup: the callback";
    auto const sent = s.engine.rec.to_app.load();
    ASSERT_EQ(s.engine.send_order("SENT"), FIXPP_ERR_OK) << "setup";
    ASSERT_EQ(type_of(s.next_frame()), "D") << "setup";
    ASSERT_EQ(s.engine.rec.to_app.load(), sent + 1) << "setup: the send callback";
    EXPECT_TRUE(s.line.write(frame_at(s, "A", "3", fix_fields({{98, "0"}, {108, "30"}}))));
    auto const logout = s.next_frame();
    EXPECT_EQ(type_of(logout), "5") << printable(logout);
    EXPECT_EQ(field(logout, 58), "Logon received while logged on");
    EXPECT_TRUE(s.session.established()) << "during the wait for the peer's Logout";
    EXPECT_EQ(s.engine.send_order("REFUSED"), FIXPP_ERR_SESSION_INVALID_STATE);
    EXPECT_EQ(s.engine.rec.to_app.load(), sent + 1) << "the send callback had the refused send";
    EXPECT_TRUE(s.line.write(s.line.wire.logout(4)));
    auto const ending = watch_ending(s.session, s.line, kLogoutTimeout / 2);
    EXPECT_TRUE(ending.not_established) << "the peer's Logout did not end the session";
    EXPECT_EQ(ending.connection, ConnectionEnd::end_of_stream) << name_of(ending.connection);
    EXPECT_EQ(s.engine.rec.received_snapshot(), Received{"C2"}) << "the Logon was delivered";
}

// C-9, fixpp_session_is_established and _config_set_validate_inbound_messages. An unreadable 34 is
// Rejected and its number used up, with and without validation: the session stays established, and
// the next order is delivered, so no ResendRequest was owed.
TEST(Capi109, UnreadableSeqNum_RejectStaysUp) {
    struct Row {
        std::string_view seq;
        std::string_view reason;
    };
    for (bool const validate : {false, true}) {
        for (Row const& r : {Row{"", "4"}, Row{"X", "6"}}) {
            SCOPED_TRACE("34=" + std::string{r.seq} + (validate ? ", validating" : ""));
            Scene s{[validate](fixpp_session_config_t* sc) {
                EXPECT_EQ(fixpp_session_config_set_validate_inbound_messages(sc, validate),
                          FIXPP_ERR_OK);
            }};
            ASSERT_TRUE(s.establish()) << "setup";
            EXPECT_TRUE(
                s.line.write(frame_at(s, "0", std::string{r.seq}, fix_fields({{112, "UNASKED"}}))));
            expect_reject(s.next_frame(), r.reason);
            EXPECT_TRUE(
                s.line.write(frame_at(s, "D", "3", order_fields("C3") + fix_fields({{38, "1"}}))));
            EXPECT_TRUE(s.received({"C3"})) << "the number was kept";
            EXPECT_TRUE(s.session.established());
        }
    }
}

// C-9, fixpp_session_is_established (C-4.1). A number above the largest MsgSeqNum is one above the
// number expected: the session asks for 2, stays established, and message 2 closes the gap.
TEST(Capi109, OverflowSeqNum_StaysUp) {
    Scene s;
    ASSERT_TRUE(s.establish()) << "setup";
    EXPECT_TRUE(s.line.write(frame_at(s, "D", "4294967296", order_fields("OVER"))));
    auto const rr = s.next_frame();
    EXPECT_EQ(type_of(rr), "2") << printable(rr);
    EXPECT_EQ(field(rr, 7), "2");
    EXPECT_TRUE(s.session.established());
    EXPECT_TRUE(s.line.write(s.line.wire.order(2, "C2")));
    EXPECT_TRUE(s.line.write(s.line.wire.order(3, "C3")));
    EXPECT_TRUE(s.received({"C2", "C3"}));
    EXPECT_TRUE(s.session.established());
}

// C-9, fixpp_session_is_established. With fixpp's TestRequest unanswered, a Heartbeat whose
// TestReqID(112) it never sent leaves the session established, and the next order is delivered.
TEST(Capi109, UnknownTestReqId_StaysUp) {
    constexpr std::uint32_t kHeartBtInt = 1;
    Scene s{{}, kHeartBtInt};
    ASSERT_TRUE(s.establish()) << "setup";
    auto const tr = s.line.read_until([](std::string const& f) { return is_type(f, "1"); },
                                      steady::now() + kStepBudget);
    ASSERT_TRUE(tr.has_value()) << "setup: no TestRequest";
    EXPECT_TRUE(s.line.write(s.line.wire.heartbeat(2, field(tr->frame, 112) + "-OTHER")));
    EXPECT_TRUE(s.line.write(s.line.wire.order(3, "C3")));
    EXPECT_TRUE(s.received({"C3"})) << "the unknown TestReqID ended the session";
    EXPECT_TRUE(s.session.established());
}

// C-9, fixpp_session_close (C-7.1, C-7.2). fixpp_session_close's Logout waits behind a write the
// peer's full receive window parks (106's rig, SendFlood), so the session is still Active. A late
// frame below the expected number then writes nothing and ends nothing: the order after it is
// delivered. Once the peer reads, it finds one Logout, close's own, and its answer makes close
// return OK before close's timeout.
TEST(Capi109, CloseWithLateFrame_AbsorbedOneLogout) {
    constexpr int kReceiveBuffer = 4096;
    constexpr std::chrono::milliseconds kParkedFor{300};
    constexpr std::chrono::milliseconds kParkBudget{20000};
    Scene s{kReceiveBuffer};
    ASSERT_TRUE(s.establish()) << "setup";
    BlockedClose close;
    {
        SendFlood flood{s.session, s.line};
        auto const poll = [](auto const& pred, std::chrono::milliseconds budget) {
            auto const until = steady::now() + budget;
            while (!pred() && steady::now() < until) std::this_thread::sleep_for(kSlice);
            return pred();
        };
        ASSERT_TRUE(poll(
            [&] {
                auto const call = flood.in_flight();
                return call && steady::now() - call->started >= kParkedFor;
            },
            kParkBudget))
            << "setup: no call of the flood parked";
        close.start(s.session);
        ASSERT_TRUE(poll([&] { return logout_in_flight_while_active(s.session); }, kLogoutTimeout))
            << "setup: close's Logout was not in flight in Active";
        EXPECT_TRUE(s.line.write(s.line.wire.order(1, "LATE")));
        EXPECT_TRUE(s.line.write(s.line.wire.order(2, "C2")));
        EXPECT_TRUE(poll([&] { return s.engine.rec.received_id("C2"); }, kLogoutTimeout / 4))
            << "the late frame ended the session";
        EXPECT_TRUE(s.session.established());
        EXPECT_FALSE(close.done()) << "close returned at the late frame";

        // The peer reads: the parked write completes, then close's Logout.
        std::vector<std::string> logouts;
        auto const until = close.started_at() + kLogoutTimeout;
        while (logouts.empty() && steady::now() < until && !s.line.ended()) {
            auto const f = s.line.read_next(until);
            if (f && is_type(f->frame, "5")) logouts.push_back(f->frame);
        }
        EXPECT_EQ(logouts.size(), 1U) << "no Logout before close's timeout";
        if (!logouts.empty()) {
            EXPECT_EQ(field(logouts.front(), 58), "") << "not close's own";
        }
        EXPECT_TRUE(s.line.write(s.line.wire.logout(3)));
        EXPECT_TRUE(poll([&] { return close.done(); }, kStepBudget)) << "close did not return";
        while (auto const f = s.line.read_next(steady::now() + kStepBudget)) {
            EXPECT_FALSE(is_type(f->frame, "5")) << "a second Logout: " << printable(f->frame);
        }
    }
    ASSERT_TRUE(close.done());
    EXPECT_EQ(close.rc(), FIXPP_ERR_OK);
    EXPECT_LT(ms_between(close.started_at(), close.returned_at()).count(), kLogoutTimeout.count())
        << "close returned at its timeout, not at the peer's Logout";
    EXPECT_EQ(s.engine.rec.received_snapshot(), Received{"C2"});
}
