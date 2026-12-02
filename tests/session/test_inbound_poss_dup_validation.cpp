// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_inbound_poss_dup_validation.cpp
//
// 105-transport-liveness (the R-2 wait, contract C-2) supersedes, for every Logout on C-2's
// "Which Logouts" list, the "Logout, then Disconnected at once" ending this file pinned: the
// session stays Active until the peer's Logout or the bound (logout_disconnect_timeout_ms from
// the Logout's write start), and ends there; the cells read it through
// tests/support/r2_wait_reading.hpp.
//
// 021-inbound-possdup-origsendingtime T007 — Stage-1 Arm-C/D/E validation tests.
//
// Cases from feature 021 (the full set is the TEST_F blocks below):
//   1. ArmC_MissingOrigSendingTime     — 43=Y, missing 122 → Reject 371=122/373=1, Active
//   2. ArmD_OrigSendingTimeAfter52     — 43=Y, 122 > 52 strict → Reject 373=10 + Logout + Disc.
//   3. Boundary_122Equals52Accepted    — 122 == 52 → not Arm D; session survives (INV-4)
//   4. ArmE_SeqResetExempt             — 35=4 + 43=Y, no 122 → NOT rejected (Arm E)
//   5. AtExpected_ArmC_ConsumesSeqnum (AS4) — 34==expected, 43=Y, no 122 → Arm C + seqnum
//      consumed (fixpp#423; 5b: same for an unparseable 122)
//   6. AtExpected_ArmD (AS5)           — 34==expected, 43=Y, 122 > 52 → Arm D
//   7. TooHigh_EngineParity_Pin        — too-high seq, 43=Y, no 122 → ResendRequest(35=2), Active
//
// TDD: this file is written RED-first (T007); T008 impl makes it GREEN.
// Shared fixture + frame builders live in support/possdup_test_support.hpp.
//
// Anchors: data-model.md §1 Stage 1 rows 0–4; INV-3/INV-4;
//          contracts/session-possdup.md C1/C3; research.md D4/D5/D6; tasks.md T007.

#include <gtest/gtest.h>

#include "support/close_before_destroy.hpp"
#include "support/possdup_test_support.hpp"
#include "support/r2_wait_reading.hpp"
#include "support/session_test_access.hpp"

namespace fixpp::session::test {
namespace {

using fixpp::session::test_support::extract_field;

// ── Fixture (adds reject/resend inspection on top of the shared base) ──────────

class PossDupValidationTest : public PossDupTestBase {
protected:
    [[nodiscard]] bool any_reject() const { return any_msg_type("3"); }
    [[nodiscard]] bool any_resend_request() const { return any_msg_type("2"); }

    // Find the LAST Reject frame and return its 371/373 values.
    struct RejectFields {
        std::string ref_tag_id;  // 371
        std::string reason;      // 373
    };
    [[nodiscard]] RejectFields find_last_reject() const {
        RejectFields r;
        for (const auto& f : captured_frames) {
            if (extract_field(f, 35) == "3") {
                r.ref_tag_id = std::string(extract_field(f, 371).value_or(""));
                r.reason = std::string(extract_field(f, 373).value_or(""));
            }
        }
        return r;
    }
};

// ── Test 1: Arm C — 43=Y, missing 122 → Reject 371=122/373=1, session Active ──
//
// data-model.md §1 row 2; contracts C1 row 5; research D4.
// Any seqnum (here too-low seq=1 after Logon advanced to next_expected=2).
// Session must stay Active; seqnum NOT advanced.

TEST_F(PossDupValidationTest, ArmC_MissingOrigSendingTime) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    // 43=Y, no 122 — Arm C: missing OrigSendingTime.
    // seq=1 (too-low). Stage-1 must fire before Stage-2.
    auto frame = make_frame("D", /*seq=*/1, "TW", "ISLD", "43=Y\x01");
    feed(sess, frame);

    // Session must stay Active (Arm C is survive-not-disconnect).
    EXPECT_EQ(sess.state(), fixpp::session::fsm_state::Active)
        << "Arm C: session must stay Active after missing-122 reject";

    // A Reject(35=3) must be emitted.
    ASSERT_TRUE(any_reject()) << "Arm C: a Reject(35=3) must be emitted";

    // The Reject must carry 371=122 (RefTagID pointing to OrigSendingTime).
    auto rj = find_last_reject();
    EXPECT_EQ(rj.ref_tag_id, "122")
        << "Arm C: Reject must carry 371=122 (RefTagID=OrigSendingTime)";

    // The Reject must carry 373=1 (RequiredTagMissing).
    EXPECT_EQ(rj.reason, "1") << "Arm C: Reject must carry 373=1 (RequiredTagMissing)";

    // No Logout emitted (Arm C is survive, not disconnect).
    EXPECT_FALSE(any_logout()) << "Arm C: must NOT emit a Logout";

    // Expected inbound seqnum must NOT advance (contracts C1: verify-returns-false, QFJ:1843).
    EXPECT_EQ(fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe(),
              static_cast<fixpp::session::seqnum_t>(2))
        << "Arm C: expected inbound seqnum must not advance";
}

// ── Test 2: Arm D — 43=Y, 122 > 52 strict → Reject 373=10 + Logout + Disconnected ──
//
// data-model.md §1 row 3; contracts C1 row 6; research D5.
// 52 = "20240101-00:00:00.000" (hardcoded in make_frame).
// 122 = "20240101-00:00:01.000" (1 second later = strictly after).

TEST_F(PossDupValidationTest, ArmD_OrigSendingTimeAfter52) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    // 43=Y, 122 > 52 strict — Arm D.
    // seq=1 (too-low). Stage-1 fires before Stage-2.
    auto frame = make_frame("D", /*seq=*/1, "TW", "ISLD",
                            "43=Y\x01"
                            "122=20240101-00:00:01.000\x01");  // 122 > 52
    feed(sess, frame);

    // 105-transport-liveness (R-2, contract C-2) supersedes the Disconnected at the Logout: the
    // session stays Active through the wait and ends at its bound.
    fixpp::test_support::expect_r2_wait(
        fixpp::test_support::read_r2_wait(
            sess, *clock, std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms},
            [this] {
                for (int i = 0; i < 16; ++i) {
                    ioc.restart();
                    ioc.poll();
                }
            }),
        "Arm D");

    // A Reject(35=3) must be emitted.
    ASSERT_TRUE(any_reject()) << "Arm D: a Reject(35=3) must be emitted";

    // Reject must carry 371=122 (research D5: QFJ uses OrigSendingTime.FIELD).
    auto rj = find_last_reject();
    EXPECT_EQ(rj.ref_tag_id, "122") << "Arm D: Reject must carry 371=122";

    // Reject must carry 373=10 (SendingTimeAccuracyProblem).
    EXPECT_EQ(rj.reason, "10") << "Arm D: Reject must carry 373=10 (SendingTimeAccuracyProblem)";

    // A Logout(35=5) must also be emitted.
    EXPECT_TRUE(any_logout()) << "Arm D: must emit a Logout(35=5) before disconnecting";
}

// ── Test 3: Boundary — 122 == 52 → NOT Arm D (INV-4) ─────────────────────────
//
// data-model.md INV-4: strict > only; equality is accepted.
// 52 == 122 == "20240101-00:00:00.000". Session must stay Active, no Reject, no Logout.

TEST_F(PossDupValidationTest, Boundary_122Equals52Accepted) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    // 43=Y, 122 == 52 exactly — should be accepted (Stage-1 row 4 "else" fallthrough).
    // seq=1 (too-low). Arm A admin path handles it after Stage-1.
    // Use msg_type=3 (admin) so Arm A ignores it silently.
    auto frame = make_frame("3", /*seq=*/1, "TW", "ISLD",
                            "43=Y\x01"
                            "122=20240101-00:00:00.000\x01"  // 122 == 52
                            "45=1\x01"
                            "373=0\x01");
    feed(sess, frame);

    // Session must stay Active (122==52 is not Arm D).
    EXPECT_EQ(sess.state(), fixpp::session::fsm_state::Active)
        << "INV-4: 122==52 boundary must not trigger Arm D; session stays Active";

    // No Reject emitted for the 122==52 case (Stage-1 passes, Arm A admin silently ignores).
    // No Logout either.
    EXPECT_FALSE(any_logout()) << "INV-4: 122==52 must NOT emit Logout";

    // The only captures are the outbound Logon; no Reject after Logon.
    EXPECT_FALSE(any_reject()) << "INV-4: 122==52 must NOT emit Reject(35=3)";
}

// ── Test 4: Arm E — 35=4 (SequenceReset) + 43=Y, no 122 → NOT rejected ────────
//
// data-model.md §1 row 0 / INV-3; research D6; contracts C3.
// A SequenceReset bearing PossDup is exempt from the 122 check — routes to
// the existing reset/gap-fill path. Assert no 371=122/373=1 Reject is emitted.

TEST_F(PossDupValidationTest, ArmE_SeqResetExempt) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    // Build a Reset-mode SequenceReset (35=4) with 43=Y and no 122.
    // Set NewSeqNo(36)=3 to advance the seqnum without gap-fill complications.
    auto frame = make_frame("4", /*seq=*/1, "TW", "ISLD",
                            "43=Y\x01"
                            "36=3\x01");  // NewSeqNo=3, no GapFillFlag → Reset mode
    feed(sess, frame);

    // No Reject with 371=122/373=1 must be emitted (Arm E exempt).
    bool arm_c_reject = false;
    for (auto& f : captured_frames) {
        if (extract_field(f, 35) == "3") {
            auto ref_tag = extract_field(f, 371);
            auto reason = extract_field(f, 373);
            if (ref_tag == "122" && reason == "1") {
                arm_c_reject = true;
            }
        }
    }
    EXPECT_FALSE(arm_c_reject)
        << "INV-3 / Arm E: SequenceReset(35=4) with 43=Y must NOT trigger the 371=122/373=1 reject";

    // No Logout either (SequenceReset is handled by existing reset/gap-fill path).
    EXPECT_FALSE(any_logout()) << "Arm E: SequenceReset(35=4) must not emit Logout";
}

// ── Test 5: At-expected AS4 — 34==expected, 43=Y, no 122 → Arm C + seqnum consumed ──
//
// contracts C1 row 5; data-model D2b. Stage-1 validation is seqnum-independent: fires
// at-expected too. Erratum fixpp#423 (owner ruling 2026-09-14) inverts this test's old
// "NO advance" pin: FIX Session Test Cases 2020 case 2g — "Send Reject ... 2. Increment
// NextNumIn." — and QFJ's generateReject increments at the expected seqnum.

TEST_F(PossDupValidationTest, AtExpected_ArmC_ConsumesSeqnum) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    // After Logon(seq=1), next_expected = 2. Feed seq=2 with 43=Y, no 122.
    const auto expected_before =
        fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe();
    ASSERT_EQ(expected_before, static_cast<fixpp::session::seqnum_t>(2));

    auto frame = make_frame("D", /*seq=*/2, "TW", "ISLD", "43=Y\x01");
    feed(sess, frame);

    // Session must stay Active (Arm C survives).
    EXPECT_EQ(sess.state(), fixpp::session::fsm_state::Active)
        << "AS4: at-expected Arm C must stay Active";

    // Reject(35=3) emitted with 371=122/373=1.
    ASSERT_TRUE(any_reject()) << "AS4: at-expected Arm C must emit Reject(35=3)";
    auto rj = find_last_reject();
    EXPECT_EQ(rj.ref_tag_id, "122") << "AS4: Reject must carry 371=122";
    EXPECT_EQ(rj.reason, "1") << "AS4: Reject must carry 373=1";

    // CRITICAL: the rejected message consumes its seqnum (fixpp#423).
    const auto expected_after =
        fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe();
    EXPECT_EQ(expected_after, expected_before + 1U)
        << "AS4: expected inbound seqnum must advance by one when Arm C fires at-expected "
        << "(was " << expected_before << ", got " << expected_after << ")";
}

// ── Test 5b: at-expected, 122 present but unparseable → Reject 6, consumed, Active ──
//
// 108 FR-017 supersedes 021 RC#1 (which answered 1); fixpp#423 consumes it as Arm C is consumed.

TEST_F(PossDupValidationTest, AtExpected_UnparseableOrigSendingTime_ConsumesSeqnum) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);
    ASSERT_EQ(fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe(),
              static_cast<fixpp::session::seqnum_t>(2));

    auto frame = make_frame("D", /*seq=*/2, "TW", "ISLD",
                            "43=Y\x01"
                            "122=not-a-time\x01");
    feed(sess, frame);

    EXPECT_EQ(sess.state(), fixpp::session::fsm_state::Active)
        << "an unparseable 122 must stay Active";
    ASSERT_TRUE(any_reject()) << "an unparseable 122 must emit Reject(35=3)";
    auto rj = find_last_reject();
    EXPECT_EQ(rj.ref_tag_id, "122") << "an unusable 122: Reject must carry 371=122";
    EXPECT_EQ(rj.reason, "6") << "108 FR-017: an unparseable 122 draws 373=6";
    EXPECT_EQ(fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe(),
              static_cast<fixpp::session::seqnum_t>(3))
        << "unparseable 122: the at-expected rejected message must consume its seqnum (fixpp#423)";
}

// ── Test 6: At-expected AS5 — 34==expected, 43=Y, 122 > 52 → Arm D ──────────
//
// contracts C1 row 6 + C3 at-expected pin; data-model D2b.
// Stage-1 Arm D also fires at-expected.

TEST_F(PossDupValidationTest, AtExpected_ArmD) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    // Feed seq=2 (at-expected) with 43=Y and 122 > 52.
    auto frame = make_frame("D", /*seq=*/2, "TW", "ISLD",
                            "43=Y\x01"
                            "122=20240101-00:00:01.000\x01");  // 122 > 52
    feed(sess, frame);

    // 105-transport-liveness (R-2, contract C-2) supersedes the Disconnected at the Logout: the
    // session stays Active through the wait and ends at its bound.
    fixpp::test_support::expect_r2_wait(
        fixpp::test_support::read_r2_wait(
            sess, *clock, std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms},
            [this] {
                for (int i = 0; i < 16; ++i) {
                    ioc.restart();
                    ioc.poll();
                }
            }),
        "AS5: at-expected Arm D");

    // Reject with 371=122/373=10.
    ASSERT_TRUE(any_reject()) << "AS5: at-expected Arm D must emit Reject(35=3)";
    auto rj = find_last_reject();
    EXPECT_EQ(rj.ref_tag_id, "122") << "AS5: Reject must carry 371=122";
    EXPECT_EQ(rj.reason, "10") << "AS5: Reject must carry 373=10";

    // Logout emitted before disconnect.
    EXPECT_TRUE(any_logout()) << "AS5: Arm D must emit Logout before disconnecting";

    // fixpp#423: consumed even though the session disconnects (Test Cases 2020 case 2f),
    // so a reconnect does not ResendRequest the rejected message.
    EXPECT_EQ(fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe(),
              static_cast<fixpp::session::seqnum_t>(3))
        << "AS5: the at-expected rejected message must consume its seqnum (fixpp#423)";
}

// ── Test 7: Too-high engine-parity pin ─────────────────────────────────────────
//
// User decision 2026-06-04: Stage-1 runs AFTER the too-high arm.
// A too-high 43=Y missing 122 must STILL emit ResendRequest(35=2) (not Reject/Logout).
// This pins that Stage-1 does NOT preempt the forward-gap ResendRequest path.
// contracts implicit; brief explicit user-decision anchor.

TEST_F(PossDupValidationTest, TooHigh_EngineParity_Pin) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    // After Logon(seq=1), next_expected=2. Feed seq=10 (too-high) with 43=Y, no 122.
    // The too-high arm must fire (ResendRequest), NOT Stage-1 Arm C (no Reject 371=122).
    auto frame = make_frame("D", /*seq=*/10, "TW", "ISLD", "43=Y\x01");
    feed(sess, frame);

    // A ResendRequest(35=2) must be emitted.
    EXPECT_TRUE(any_resend_request()) << "Engine-parity: too-high 43=Y missing 122 must emit "
                                         "ResendRequest(35=2), not Arm C reject";

    // Session must stay Active (too-high arm keeps Active per FR-009).
    EXPECT_EQ(sess.state(), fixpp::session::fsm_state::Active)
        << "Engine-parity: session must stay Active after too-high (forward-gap ResendRequest)";

    // No Arm C reject must be emitted (Stage-1 does not preempt the too-high arm).
    bool arm_c_reject = false;
    for (auto& f : captured_frames) {
        if (extract_field(f, 35) == "3") {
            auto ref_tag = extract_field(f, 371);
            auto reason = extract_field(f, 373);
            if (ref_tag == "122" && reason == "1") {
                arm_c_reject = true;
            }
        }
    }
    EXPECT_FALSE(arm_c_reject)
        << "Engine-parity: Stage-1 Arm C must NOT fire before the too-high ResendRequest arm";
}

// ── Test 8: present-but-unparseable 122 → Reject 6, survive (108 FR-017, superseding RC#1) ──
//
// A non-empty but malformed 122 draws Reject 6 naming 122, never a fall-through as "validated":
// the session stays Active and, off NextNumIn, nothing is consumed (108 data-model E-8).

TEST_F(PossDupValidationTest, ArmC_MalformedOrigSendingTime) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    const auto expected_before =
        fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe();
    ASSERT_EQ(expected_before, static_cast<fixpp::session::seqnum_t>(2));

    // 43=Y, 122 present but malformed: refused (not fall-through-as-valid).
    // seq=1 (too-low). Stage-1 fires before Stage-2.
    auto frame = make_frame("D", /*seq=*/1, "TW", "ISLD",
                            "43=Y\x01"
                            "122=GARBAGE\x01");  // non-empty, unparseable
    feed(sess, frame);

    // Session must stay Active.
    EXPECT_EQ(sess.state(), fixpp::session::fsm_state::Active)
        << "a malformed 122 is refused and the session stays Active";

    // A Reject(35=3) must be emitted.
    ASSERT_TRUE(any_reject()) << "a malformed 122 must emit Reject(35=3)";

    // Reject must carry 371=122 (OrigSendingTime is the offending field).
    auto rj = find_last_reject();
    EXPECT_EQ(rj.ref_tag_id, "122") << "an unusable 122: Reject must carry 371=122";

    // Reject must carry 373=6 (108 FR-017 supersedes 021 RC#1's 373=1; 108 data-model E-8).
    EXPECT_EQ(rj.reason, "6") << "108 FR-017: an unparseable 122 draws 373=6";

    // No Logout (Arm C: survive, not disconnect).
    EXPECT_FALSE(any_logout()) << "a malformed 122 must NOT emit Logout";

    // Seqnum must NOT advance.
    const auto expected_after =
        fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe();
    EXPECT_EQ(expected_after, expected_before)
        << "seqnum must NOT advance below NextNumIn (was " << expected_before << ", got "
        << expected_after << ")";
}

// ── Test 9: RC#3 — stale 52 possdup killed by Guard-3 MaxLatency before Stage-1 ──
//
// gate-b/r1 RC#3 ordering pin: Guard-3 SendingTime(52) MaxLatency precedes Stage-1
// possdup (matches QFJ isGoodTime@1821 before validatePossDup@1843).
// A too-low 43=Y + valid 122 + stale 52 → Guard-3 fires (Reject 371=52/373=10 + Logout
// + Disconnect), NOT Arm A.
// spec/behaviors-and-limitations.md B-021-2.

TEST_F(PossDupValidationTest, StaleSendingTime_PossDup_KilledByMaxLatency) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    // Mock clock is set to 2024-01-01T00:00:00 UTC (fixture SetUp: utc = 1704067200).
    // Default MaxLatency threshold = 120 s. Use a 52 that is 300 s (5 min) in the past
    // relative to the mock clock: 2023-12-31T23:55:00 = well outside the 120 s window.
    // 122 is present and valid (equal to 52 → not Arm D by itself).
    auto frame =
        make_frame("D", /*seq=*/1, "TW", "ISLD",
                   "43=Y\x01"
                   "52=20231231-23:55:00.000\x01"     // 300 s stale — overrides make_frame's 52
                   "122=20231231-23:55:00.000\x01");  // 122 == stale 52 (not Arm D)
    // Note: make_frame injects 52 BEFORE extra_fields so extra 52= overrides if the parser
    // takes the last occurrence; if the parser takes the first, the stale 52 won't override.
    // Use make_frame with a body that has the stale 52 as the ONLY 52 field instead.
    // Re-build the frame manually to ensure the 52 field is stale.
    (void)frame;  // discard the make_frame attempt above; build manually below.

    {
        std::string body;
        body += "35=D\x01";
        body += "34=1\x01";
        body += "49=TW\x01";
        // Stale SendingTime: 300 s before the mock clock's 2024-01-01T00:00:00.
        body += "52=20231231-23:55:00.000\x01";
        body += "56=ISLD\x01";
        body += "43=Y\x01";
        // 122 == stale 52: present and parseable, so Stage-1 row 3 (122 > 52) does NOT fire.
        body += "122=20231231-23:55:00.000\x01";

        std::string hdr;
        hdr += "8=FIX.4.2\x01";
        hdr += "9=" + std::to_string(body.size()) + "\x01";

        std::string full = hdr + body;
        unsigned int cs = 0;
        for (unsigned char c : full) cs += c;
        cs &= 0xFFU;
        char csbuf[4];
        snprintf(csbuf, sizeof(csbuf), "%03u", cs);
        full += "10=" + std::string(csbuf) + "\x01";

        std::vector<std::byte> stale_frame;
        stale_frame.reserve(full.size());
        for (char c : full) stale_frame.push_back(static_cast<std::byte>(c));
        feed(sess, stale_frame);
    }

    // 105-transport-liveness (R-2, contract C-2) supersedes the Disconnected at the Logout: the
    // session stays Active through the wait and ends at its bound.
    fixpp::test_support::expect_r2_wait(
        fixpp::test_support::read_r2_wait(
            sess, *clock, std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms},
            [this] {
                for (int i = 0; i < 16; ++i) {
                    ioc.restart();
                    ioc.poll();
                }
            }),
        "RC#3: stale-52 possdup killed by Guard-3, not tolerated by Arm A");

    // A Reject(35=3) must be emitted by Guard-3 with 371=52/373=10.
    ASSERT_TRUE(any_reject()) << "RC#3: Guard-3 must emit Reject(35=3)";
    auto rj = find_last_reject();
    EXPECT_EQ(rj.ref_tag_id, "52") << "RC#3: Guard-3 Reject must carry 371=52 (SendingTime)";
    EXPECT_EQ(rj.reason, "10")
        << "RC#3: Guard-3 Reject must carry 373=10 (SendingTimeAccuracyProblem)";

    // A Logout must be emitted (Guard-3 is fatal).
    EXPECT_TRUE(any_logout()) << "RC#3: Guard-3 must emit Logout before disconnecting";
}

// ── Test 10: FQ-2 — at-expected VALID 43=Y, 122==52 → processed once + advances ──
//
// 021 spec.md's Edge Cases: "43=Y with MsgSeqNum == expected is processed once
// normally (it is not below expected; tolerance/ignore does not apply) and not
// double-applied."
// Stage-1 validation passes (122==52, not > 52 → not Arm C/D). Stage-2 tolerance
// does NOT apply (seq==expected, not too-low). The message falls through to normal
// dispatch: one fromApp delivery and expected inbound advances N→N+1.
//
// Coverage pin: this is the only test that asserts the *accept-and-advance* outcome
// for an at-expected valid possdup. If the implementation were to double-apply or
// silently drop this path, every other test would remain green.
//
// Expected to pass on current HEAD (no RED phase — behavior already exists; this
// test pins the positive branch against regression per triage FQ-2).

TEST_F(PossDupValidationTest, AtExpected_Valid_ProcessedOnce_Advances) {
    auto app = std::make_shared<CountingApplication>();
    engine.application = app;

    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    // After Logon(seq=1), next_expected = 2. Feed seq=2 (at-expected) with
    // 43=Y and 122==52 (valid: not missing, not strictly after 52 → Stage-1 passes).
    const auto expected_before =
        fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe();
    ASSERT_EQ(expected_before, static_cast<fixpp::session::seqnum_t>(2));

    // 122 == 52 == "20240101-00:00:00.000" (make_frame's fixed timestamp).
    auto frame = make_frame("D", /*seq=*/2, "TW", "ISLD",
                            "43=Y\x01"
                            "122=20240101-00:00:00.000\x01");
    feed(sess, frame);

    // Session must stay Active (valid at-expected possdup is processed normally).
    EXPECT_EQ(sess.state(), fixpp::session::fsm_state::Active)
        << "FQ-2: valid at-expected possdup must leave session Active";

    // Exactly one fromApp delivery (processed once, not double-applied).
    EXPECT_EQ(app->from_app_calls, 1)
        << "FQ-2: valid at-expected possdup must deliver to fromApp exactly once";

    // Expected inbound seqnum must advance N→N+1 (this is NOT a too-low frame).
    const auto expected_after =
        fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe();
    EXPECT_EQ(expected_after, static_cast<fixpp::session::seqnum_t>(3))
        << "FQ-2: expected inbound seqnum must advance 2→3 after valid at-expected possdup "
        << "(was " << expected_before << ", got " << expected_after << ")";

    // No Reject and no Logout (valid possdup at-expected is not an error).
    EXPECT_FALSE(any_reject()) << "FQ-2: valid at-expected possdup must NOT emit a Reject";
    EXPECT_FALSE(any_logout()) << "FQ-2: valid at-expected possdup must NOT emit a Logout";
}

// ── fixpp#509: an OrigSendingTime outside the utc_time_point range ───────────
//
// A 122 whose year is past the int64-nanosecond range is unparseable, so it takes
// the malformed-122 disposition (373=6, 108 data-model E-8), never a comparison against 52 made
// with a wrapped time.

TEST_F(PossDupValidationTest, AtExpected_OutOfRangeOrigSendingTime_ArmC) {
    auto app = std::make_shared<CountingApplication>();
    engine.application = app;

    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);
    ASSERT_EQ(fixpp::session::session_test_access::seqnum_mgr(sess).next_inbound_unsafe(),
              static_cast<fixpp::session::seqnum_t>(2));

    // 122 carries the out-of-range timestamp from the fuzz seed
    // seed_509_sendingtime_year_4048 (there it is the SendingTime).
    auto frame = make_frame("D", /*seq=*/2, "TW", "ISLD",
                            "43=Y\x01"
                            "122=40480202-00:00:00.000\x01");
    feed(sess, frame);

    ASSERT_TRUE(any_reject()) << "out-of-range 122 must emit Reject(35=3)";
    auto rj = find_last_reject();
    EXPECT_EQ(rj.ref_tag_id, "122");
    EXPECT_EQ(rj.reason, "6") << "108 FR-017: out of range reads as unparseable";
    EXPECT_EQ(sess.state(), fixpp::session::fsm_state::Active) << "Arm C survives";
    EXPECT_FALSE(any_logout());
    EXPECT_EQ(app->from_app_calls, 0) << "a rejected possdup must not reach fromApp";
}

// A 52 outside that range is unparseable too. Guard 3 exempts Logout(35=5), so on a Logout,
// when the message reaches Stage-1 in Active, an unparseable 52 next to a parseable 122 draws
// Reject 6 naming 52 (108 D11, FR-016, supersedes the fall-through, L-509-1; witness
// Refusal108.PossDupLogout_Unparseable52_Reject6_StaysActive), never a comparison against a
// wrapped 52. 108 (B65) FR-009 supersedes Guard 3's exemption of Reject(35=3): this PossDup Reject
// below NextNumIn is answered by Guard 3 before Stage-1, with Reject 10 naming 52 and the
// SendingTime Logout (contract C-9a's pair for a too-low PossDup Reject).

TEST_F(PossDupValidationTest, AdminPossDup_OutOfRangeSendingTime_FallsThrough) {
    auto cfg = make_cfg();
    Session sess(engine, cfg);
    fixpp::test_support::close_before_destroy const closer{sess, ioc};
    drive_to_active(sess);

    // Boundary_122Equals52Accepted with only 52 changed, to the fuzz seed
    // seed_509_sendingtime_year_4048's SendingTime. seq=1 (too-low).
    auto frame = make_frame("3", /*seq=*/1, "TW", "ISLD",
                            "43=Y\x01"
                            "122=20240101-00:00:00.000\x01"
                            "45=1\x01"
                            "373=0\x01",
                            /*sending_time=*/"40480202-00:00:00.000");
    feed(sess, frame);

    // Outbound MsgTypes in order, so a failure shows which arm fired.
    std::string sent;
    for (const auto& f : captured_frames) {
        sent += std::string(extract_field(f, 35).value_or("?")) + ' ';
    }
    const auto rj = find_last_reject();
    ASSERT_TRUE(any_reject()) << "Guard 3's Reject 10; sent: " << sent;
    EXPECT_EQ(rj.ref_tag_id, "52") << "sent: " << sent;
    EXPECT_EQ(rj.reason, "10") << "sent: " << sent;
    EXPECT_TRUE(any_logout()) << "the SendingTime Logout; sent: " << sent;
    EXPECT_EQ(sent, "A 3 5 ") << "the Reject, then the Logout";
}

}  // namespace
}  // namespace fixpp::session::test
