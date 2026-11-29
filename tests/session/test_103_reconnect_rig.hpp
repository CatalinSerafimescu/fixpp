// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_103_reconnect_rig.hpp — the in-place reconnect rig of
// tests/session/test_103_resend_state_reconnect.cpp (103-resend-logon-reset-fidelity, fixpp#578):
// the recording application, the mock transport's frame split and Rig (a resend_gap Scene given a
// MockReconnectFactory, so Session::drive_reconnect() connects and logs on again with no socket),
// shared with the 107-too-low-peer-logout cells (107 tasks.md T107a, which lifted them here from
// that file, as T031 lifted the 104 rigs).
#pragma once

#include <gtest/gtest.h>

#include <asio/co_spawn.hpp>
#include <asio/use_future.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "session/test_103_support.hpp"
#include "support/session_executor_of.hpp"
#include "support/session_test_access.hpp"

namespace fixpp::test_support::t103_reconnect {

namespace rg = fixpp::test_support::resend_gap;
namespace t103 = fixpp::test_support::t103;
using fixpp::session::fsm_state;
using fixpp::session::seqnum_t;

// An application that records, for each onLogout, the state the session is in when it runs.
// record_state_transition_ sets the new state before it calls onLogout, so the reading names
// the edge that fired it.
class ReconnectApp final : public rg::GapApp {
public:
    fixpp::session::Session* session = nullptr;
    std::vector<fsm_state> logout_states;
    // The callback depth each onLogout ran at.
    std::vector<std::uint32_t> logout_depths;
    // Run inside onLogout, after the readings.
    std::function<void()> on_logout;
    // Run inside fromApp and toApp, after the base's readings.
    std::function<void()> on_from_app;
    std::function<void()> on_to_app;
    // fromAdmin's calls for a Logout(35=5); when set, reject_logout decides, inside each such call,
    // whether it rejects (app_do_not_send). Every other administrative message is accepted.
    int from_admin_logouts = 0;
    int logout_rejections = 0;
    std::function<bool()> reject_logout;

    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        if (msg.msg_type() != "5") return {};
        ++from_admin_logouts;
        if (reject_logout && reject_logout()) {
            ++logout_rejections;
            return std::unexpected(fixpp::core::error::app_do_not_send);
        }
        return {};
    }

    fixpp::core::expected_t<void> fromApp(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& id) override {
        auto r = rg::GapApp::fromApp(msg, id);
        if (on_from_app) on_from_app();
        return r;
    }
    fixpp::core::expected_t<void> toApp(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& /*msg*/,
        const fixpp::session::SessionId& /*id*/) override {
        if (on_to_app) on_to_app();
        return {};
    }

    void onLogout(const fixpp::session::SessionId& /*id*/) override {
        logout_states.push_back(session != nullptr ? session->state() : fsm_state::NotConnected);
        logout_depths.push_back(session != nullptr
                                    ? fixpp::session::session_test_access::callback_depth(*session)
                                    : 0U);
        if (on_logout) on_logout();
    }
};

// The frames of one byte stream the mock transport saw, split by each frame's BodyLength(9):
// `8=<v><SOH>9=<n><SOH>`, n body bytes, then `10=ddd<SOH>`. A stream that does not parse ends
// the split; the cell then misses the frame it looks for and fails by its own assertion.
[[nodiscard]] inline std::vector<std::string> split_frames(std::vector<std::byte> const& bytes) {
    std::string const s(reinterpret_cast<char const*>(bytes.data()), bytes.size());
    std::vector<std::string> out;
    std::size_t at = 0;
    while (at < s.size()) {
        auto const nine = s.find(
            "\x01"
            "9=",
            at);
        if (nine == std::string::npos) break;
        auto const len_end = s.find('\x01', nine + 3);
        if (len_end == std::string::npos) break;
        std::size_t body = 0;
        for (std::size_t i = nine + 3; i < len_end; ++i) {
            if (s[i] < '0' || s[i] > '9') return out;
            body = body * 10 + static_cast<std::size_t>(s[i] - '0');
        }
        std::size_t const trailer = len_end + 1 + body;
        constexpr std::size_t kTrailer = 7;  // "10=ddd<SOH>"
        if (trailer + kTrailer > s.size()) break;
        out.push_back(s.substr(at, trailer + kTrailer - at));
        at = trailer + kTrailer;
    }
    return out;
}

// HeartBtInt of every arm (Scene's), and the Logout timeout T of arm E.
inline constexpr std::uint32_t kLogoutTimeoutMs = 2000;

class Rig {
public:
    std::shared_ptr<ReconnectApp> app = std::make_shared<ReconnectApp>();
    std::shared_ptr<fixpp::test_support::MockReconnectFactory> factory =
        std::make_shared<fixpp::test_support::MockReconnectFactory>();
    rg::Scene s;
    std::size_t reconnect_mark = 0;

    // Scene's initiator (lenient, HeartBtInt 30 s, mock clock) with reset_on_logon and the
    // reconnect factory. The Scene's first session is replaced before it opens, so the cell's
    // session is built from the edited config.
    explicit Rig(fixpp::session::reset_seqnum_policy const policy =
                     fixpp::session::reset_seqnum_policy::bilateral_lenient,
                 bool const reset_on_logon = true, bool const recording_store = false)
        : s{rg::Options{.app = app, .recording_store = recording_store}} {
        s.cfg.reset_seqnum_policy_field = policy;
        s.cfg.reset_on_logon = reset_on_logon;
        s.cfg.transport_factory_override = factory;
        s.cfg.reconnect_endpoint = fixpp::transport::Endpoint{"127.0.0.1", 19099};
        s.cfg.logout_disconnect_timeout_ms = kLogoutTimeoutMs;
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        app->session = s.session.get();
    }

    // The peer's Logon acknowledgement, with ResetSeqNumFlag(141)=Y when `reset`.
    [[nodiscard]] std::vector<std::byte> ack(seqnum_t const seq, bool const reset) const {
        std::string extra =
            "98=0\x01"
            "108=" +
            std::to_string(rg::kHeartBtInt.count()) + "\x01";
        if (reset) extra += "141=Y\x01";
        return s.frame("A", seq, extra);
    }

    // open(), then the peer's 141=Y acknowledgement at 34=1: Active, NextNumIn 2.
    [[nodiscard]] bool open_to_active() {
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                  s.session->open(), asio::use_future);
        if (!t103::pump_or_fail(
                s.ioc, [&] { return rg::Scene::ready(fut); }, fixpp::test_support::kPumpBudget,
                "t103_578/open") ||
            !fut.get().has_value()) {
            return false;
        }
        s.drain();
        (void)s.feed(ack(1, true));
        return s.state() == fsm_state::Active;
    }

    // Two in-sequence orders (NextNumIn 4), then an order at N+10: one ResendRequest from N, a
    // resend outstanding. NextNumIn is moved off 2 first so the old range's BeginSeqNo differs
    // from the one the new connection asks for.
    [[nodiscard]] bool open_gap() {
        (void)s.feed(s.order(s.next_in()));
        (void)s.feed(s.order(s.next_in()));
        seqnum_t const n = s.next_in();
        std::size_t const before = s.sent.size();
        (void)s.feed(s.order(n + 10));
        auto const rr = s.of_type("2", before);
        return rr.size() == 1U && rg::field(rr.front(), 7) == std::to_string(n) &&
               s.resend_outstanding() && s.state() == fsm_state::Active;
    }

    // A too-low NewOrderSingle without PossDupFlag(43): Arm B's Logout ends the session.
    // 105-transport-liveness (R-2, contract C-2) supersedes its Disconnected at the Logout: the
    // session stays Active through the wait, and the peer's Logout (W-1, numbered below
    // NextNumIn as a peer on the too-low route numbers it) ends it, with no clock motion.
    void too_low_order() {
        (void)s.feed(s.order(1));
        EXPECT_EQ(s.state(), fsm_state::Active)
            << "the session did not stay Active through Arm B's wait (R-2)";
        (void)s.feed(s.logout(1));
    }

    // drive_reconnect(): the factory's mock transport is installed and the new Logon written
    // on it. Takes the reconnect mark first.
    [[nodiscard]] fixpp::core::expected_t<void> reconnect() {
        reconnect_mark = s.sent.size();
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                  s.session->drive_reconnect(), asio::use_future);
        if (!t103::pump_or_fail(
                s.ioc, [&] { return rg::Scene::ready(fut); }, fixpp::test_support::kPumpBudget,
                "t103_578/drive_reconnect")) {
            return std::unexpected(fixpp::test_support::kWindowMissSentinel);
        }
        auto r = fut.get();
        s.drain();
        return r;
    }

    // The frames the new connection's mock transport saw; none before an install.
    [[nodiscard]] std::vector<std::string> new_transport_frames() const {
        return factory->last_transport != nullptr
                   ? split_frames(factory->last_transport->outbound_bytes_seen())
                   : std::vector<std::string>{};
    }
    // MsgType/MsgSeqNum of each frame, for a failure message.
    [[nodiscard]] static std::string frames_text(std::vector<std::string> const& frames) {
        std::string out;
        for (auto const& f : frames) {
            auto const d = t103::decode(f);
            out += (out.empty() ? "" : " | ") + ("35=" + d.msg_type.value_or("?")) +
                   "/34=" + d.seq.value_or("?");
        }
        return out.empty() ? std::string{"nothing"} : out;
    }
    // drive_reconnect() spawned, not pumped: for a cell that holds a store call meanwhile.
    [[nodiscard]] std::future<fixpp::core::expected_t<void>> spawn_reconnect() {
        reconnect_mark = s.sent.size();
        return asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                              s.session->drive_reconnect(), asio::use_future);
    }

    // Every frame written after the reconnect mark: the callback's, then the new transport's.
    [[nodiscard]] std::vector<std::string> after_mark() const {
        std::vector<std::string> out(s.sent.begin() + static_cast<std::ptrdiff_t>(reconnect_mark),
                                     s.sent.end());
        if (factory->last_transport != nullptr) {
            for (auto& f : split_frames(factory->last_transport->outbound_bytes_seen())) {
                out.push_back(std::move(f));
            }
        }
        return out;
    }

    // "35=<t>/34=<n>/7=<b>/58=<text>" of each frame after the mark, for a failure message.
    [[nodiscard]] std::string after_mark_text() const {
        std::string out;
        for (auto const& f : after_mark()) {
            auto const d = t103::decode(f);
            out += (out.empty() ? "" : " | ") + ("35=" + d.msg_type.value_or("?")) +
                   "/34=" + d.seq.value_or("?");
            if (d.begin_seq_no) out += "/7=" + *d.begin_seq_no;
            if (d.text) out += "/58=" + *d.text;
        }
        return out.empty() ? std::string{"nothing"} : out;
    }

    // The frames of MsgType `type` written after the mark.
    [[nodiscard]] std::vector<t103::frame_fields> after_mark_of(std::string_view const type) const {
        std::vector<t103::frame_fields> out;
        for (auto const& f : after_mark()) {
            auto d = t103::decode(f);
            if (d.msg_type == type) out.push_back(std::move(d));
        }
        return out;
    }
};

}  // namespace fixpp::test_support::t103_reconnect
