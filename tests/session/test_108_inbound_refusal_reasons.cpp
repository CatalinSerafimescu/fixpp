// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_108_inbound_refusal_reasons.cpp — 108-inbound-refusal-reasons' Session cells
// (ctest session_108_tests, labels session;108; suite prefix Refusal108). Registered by tasks.md
// T007 as a compiling stub; each cell task appends its cells here.
//
// CONDITION this file keeps, checked by reading: a cell that names a production symbol 108 adds
// says so in its task, and every other cell compiles on the base for its RED reading.

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fixpp/core/error.hpp>
#include <fixpp/session/application.hpp>
#include <fixpp/session/direction.hpp>
#include <fixpp/session/seqnum.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "session/resend_gap_scene.hpp"
#include "support/recording_store.hpp"
#include "support/session_test_access.hpp"

namespace {

namespace rg = fixpp::test_support::resend_gap;
using fixpp::session::fsm_state;
using fixpp::session::seqnum_t;
using fixpp::session::session_test_access;

// Counts fromAdmin calls by MsgType and accepts every one.
class FromAdminCounter final : public rg::GapApp {
public:
    std::vector<std::string> from_admin_types;
    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        from_admin_types.emplace_back(msg.msg_type());
        return {};
    }
    [[nodiscard]] int from_admin_count(std::string_view msg_type) const {
        int n = 0;
        for (auto const& t : from_admin_types) n += static_cast<int>(t == msg_type);
        return n;
    }
};

// session_test_access::peer_logout_phase's `pending`.
constexpr int kMarkPending = 1;

}  // namespace

// ── tasks.md T011: the helpers' leaf pins contract C-9a "Leaf pins" owes (S-R45) ─────────────
//
// [pin] Leaf 10b3c (data-model E-1): a too-high Logout while 103's mark is already pending, no
// resend outstanding. on_inbound_active_too_high_logout_ sets no mark and calls no fromAdmin, so
// the frame goes on to 10b4: AwaitingResend and fixpp's ResendRequest from NextNumIn. The mark
// is reached with a first too-high Logout at N + 3; a GapFill at N to N + 2 then fills the gap
// below the mark's number, which ends the resend and leaves the mark pending; the second
// too-high Logout comes at N + 6.
TEST(Refusal108, Leaf10b3c_TooHighLogoutMarkPending_ResendRequestNoMark) {
    constexpr std::uint32_t kBoundMs = 2000;
    auto app = std::make_shared<FromAdminCounter>();
    rg::Scene s{rg::Options{.app = app, .logout_timeout_ms = kBoundMs}};
    ASSERT_TRUE(s.open_to_active());
    seqnum_t const n = s.next_in();

    (void)s.feed(s.logout(n + 3));
    ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), kMarkPending)
        << "setup: no pending mark";
    ASSERT_EQ(session_test_access::peer_logout_bound_count(*s.session), 1) << "setup: no bound";
    ASSERT_EQ(app->from_admin_count("5"), 1) << "setup: the first Logout's fromAdmin";
    (void)s.feed(s.gap_fill(n, n + 2, /*poss_dup=*/false));
    ASSERT_EQ(s.next_in(), n + 2) << "setup: the GapFill did not move NextNumIn below the mark";
    ASSERT_FALSE(s.resend_outstanding()) << "setup: the GapFill did not end the resend";
    ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), kMarkPending)
        << "setup: the mark was claimed below its number";

    auto const mark = s.sent.size();
    auto const r = s.feed(s.logout(n + 6));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(app->from_admin_count("5"), 1) << "fromAdmin for the Logout met with a mark pending";
    EXPECT_EQ(session_test_access::peer_logout_bound_count(*s.session), 1)
        << "a second bound started";
    EXPECT_EQ(session_test_access::peer_logout_phase(*s.session), kMarkPending)
        << "the pending mark changed";
    auto const rr = s.of_type("2", mark);
    ASSERT_EQ(rr.size(), 1U) << "the frame drew " << s.written(mark);
    EXPECT_EQ(rg::field(rr.front(), 7), std::to_string(n + 2)) << "the ResendRequest's BeginSeqNo";
    EXPECT_EQ(s.sent.size() - mark, 1U) << "the frame drew " << s.written(mark);
    EXPECT_TRUE(s.resend_outstanding()) << "AwaitingResend not entered";
    EXPECT_EQ(s.next_in(), n + 2) << "NextNumIn moved";
    EXPECT_EQ(s.state(), fsm_state::Active);

    // The bound still runs; it ends at its own deadline, so the Session is not destroyed with it.
    s.pass(std::chrono::milliseconds{kBoundMs});
    EXPECT_EQ(session_test_access::peer_logout_bound_count(*s.session), 0);
}

// [pin] Leaf 11ar (data-model E-1): an in-sequence GapFill whose NewSeqNo(36) is below NextNumIn
// after the +1, sequence validation on, no Application. The +1 is persisted, then
// apply_inbound_sequence_reset writes Reject 373=5 naming 36 (class row 20) and NewSeqNo is not
// applied. The store reports itself persistent, so the advance reaches it as next_seqnum(inbound,
// increment).
TEST(Refusal108, Leaf11ar_GapFillNewSeqNoBelow_Reject5) {
    rg::Scene s{rg::Options{.recording_store = true, .recording_store_persistent = true}};
    s.engine.application = nullptr;
    s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    ASSERT_TRUE(s.open_to_active());
    seqnum_t const n = s.next_in();
    s.log->arm();
    auto const at = s.log->mark();

    auto const mark = s.sent.size();
    auto const r = s.feed(s.gap_fill(n, n, /*poss_dup=*/false));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    auto const rejects = s.of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the GapFill drew " << s.written(mark);
    EXPECT_EQ(s.sent.size() - mark, 1U) << "the GapFill drew " << s.written(mark);
    auto const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << "RefSeqNum(45)";
    EXPECT_EQ(rg::field(rj, 371), "36") << "RefTagID(371)";
    EXPECT_EQ(rg::field(rj, 372), "4") << "RefMsgType(372)";
    EXPECT_EQ(rg::field(rj, 373), "5") << "SessionRejectReason(373)";
    EXPECT_EQ(s.next_in(), n + 1) << "NewSeqNo applied, or the +1 not taken";
    EXPECT_EQ(s.state(), fsm_state::Active);

    using fixpp::test_support::StoreCall;
    using fixpp::test_support::store_op;
    auto const* const persist = s.log->first_after(at, [](StoreCall const& c) {
        return c.op == store_op::next_seqnum && c.dir == fixpp::session::direction_t::inbound &&
               c.increment;
    });
    ASSERT_NE(persist, nullptr) << "the +1 was not persisted";
    EXPECT_TRUE(persist->returned() && !persist->error.has_value()) << "the persist failed";
    auto const* const reject_store = s.log->first_after(at, [](StoreCall const& c) {
        return c.op == store_op::store && c.dir == fixpp::session::direction_t::outbound;
    });
    ASSERT_NE(reject_store, nullptr) << "the Reject was not stored";
    EXPECT_LT(persist->called_at, reject_store->called_at)
        << "the +1 must be persisted before the Reject";
}
