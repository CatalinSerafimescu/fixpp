// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_107_too_low_peer_logout.cpp — 107-too-low-peer-logout's Session cells
// (ctest session_107_tests, labels session;107). Registered by tasks.md T008 as a compiling stub;
// each cell task appends its cells here.
//
// CONDITION this file keeps, checked by reading: it names no production symbol 107 adds outside a
// cell whose task says so, so the file compiles on the base for its RED readings.

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "session/resend_gap_scene.hpp"
#include "session/test_107_support.hpp"
#include "support/seqnum_manager_test_access.hpp"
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

}  // namespace
