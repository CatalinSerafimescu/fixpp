// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_validate_gate_inbound.cpp
//
// 041-validation-gate-wiring T012 — inbound validation gate witnesses, one per
// violation class → mapped SessionRejectReason.
//
// Contract C-2: given a session with validate_inbound_messages==true, in an
// inbound-processing state (Active for most cells, NotConnected for Logon cell):
//
//  W1: MsgType(35) not the third field   → disregarded as garbled, no Reject
//      (093-inbound-frame-dispositions FR-004 superseded this row's Reject(373=14))
//  W2: undefined-tag message             → Reject(35=3, 373=2)
//  W3: required-field-missing message    → Reject(35=3, 373=1)
//  W4: type-nonconformant (Int field with non-numeric value) → Reject(35=3, 373=6)
//      (108 D5 supersedes this row's 373=5)
//  W5: Float/decimal precision-loss      → Reject(35=3, 373=6)
//  W6: conformant message               → dispatched (no Reject emitted)
//  W7: an in-sequence reject consumes its seqnum; W7b: out of sequence, Logon and
//      SequenceReset do not → fixpp#423 (supersedes C-3's "not advanced")
//  AFrameFedFromFromAdminDies (fixpp#564): the gate's parse begun inside a
//      callback of the session aborts on a build with asserts
//
// 075 T020a (FR-006 RefTagID delivery): W2/W3/W4 additionally assert
// RefTagID(371) on the emitted Reject frame, proving the offending tag
// reaches the WIRE (not just validate()'s ref_tag_out return value — see
// tests/wire/validator_enum_domain_test.cpp for the validator-level pin).
//
// NOTE (T009a; 108 D5 and spec D-18 supersede its reason 5): the Float
// garbage-value (e.g. "abc") test is reason=6 — decimal_invalid_input remaps to
// wire_invalid_field_format. A decimal_overflow (valid syntax outside decimal_t's
// range) remaps to wire_field_value_out_of_range, reason=5.
//
// TDD RED: These tests must fail (WRONG reason or no reject) BEFORE T014 wires
// the validate gate in on_inbound_frame. Once T014 is complete, they turn GREEN.
//
// Anchors: spec.md FR-003/FR-004; contracts/validation-gate.md C-2/C-3;
//          data-model E-4; tasks.md T012.

#include <gmock/gmock-matchers.h>
#include <gtest/gtest.h>

#include <array>
#include <asio/co_spawn.hpp>
#include <asio/detached.hpp>
#include <asio/io_context.hpp>
#include <asio/use_future.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fixpp/core/engine_config.hpp>
#include <fixpp/core/error.hpp>
#include <fixpp/core/test/mock_clock.hpp>
#include <fixpp/session/application.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <fixpp/wire/parser.hpp>
#include <functional>
#include <future>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "support/close_before_destroy.hpp"
#include "support/minimal_security_profile.hpp"
#include "support/pump_until_ready.hpp"
#include "support/transport_double.hpp"
#include "support/validation_test_dictionary.hpp"

// ── #289: bounded pumps ──────────────────────────────────────────────────────
//
// Where a site in this file is migrated it uses `run_window_then_ready` plus a
// miss-branch drain (tests/support/pump_until_ready.hpp). The window is PRESERVED:
// the hazard #289 names is the UNCONDITIONAL `get()`, not the fixed window.
//
// Rationale and the teardown-shape rule live at the primitive, not duplicated here
// (#324).

using namespace std::chrono_literals;

namespace fixpp::session::test {
namespace {

// ── Frame builder helpers ──────────────────────────────────────────────────────

// Build a minimal SOH-delimited FIX frame with correct BodyLength(9) + CheckSum(10).
std::vector<std::byte> make_raw_frame(std::string_view begin_string, std::string_view msg_type,
                                      std::uint32_t seq, std::string_view sender,
                                      std::string_view target, std::string extra_body = {}) {
    // Build body first (everything after the 8= header), excluding 8=, 9=.
    std::string body;
    body += "35=" + std::string(msg_type) + "\x01";
    body += "34=" + std::to_string(seq) + "\x01";
    body += "49=" + std::string(sender) + "\x01";
    body += "52=20240101-00:00:00.000\x01";
    body += "56=" + std::string(target) + "\x01";
    if (!extra_body.empty()) {
        body += extra_body;
    }

    std::string hdr;
    hdr += "8=" + std::string(begin_string) + "\x01";
    hdr += "9=" + std::to_string(body.size()) + "\x01";

    std::string full = hdr + body;
    unsigned int cs = 0;
    for (unsigned char c : full) {
        cs += c;
    }
    cs &= 0xFFU;
    char csbuf[4];
    snprintf(csbuf, sizeof(csbuf), "%03u", cs);
    full += "10=" + std::string(csbuf) + "\x01";

    std::vector<std::byte> frame;
    for (char c : full) {
        frame.push_back(static_cast<std::byte>(c));
    }
    return frame;
}

// Build a Logon(35=A) frame (for reaching Active state).
std::vector<std::byte> make_logon_frame(std::string_view begin_string = "FIX.4.2",
                                        std::uint32_t seq = 1, std::string_view sender = "TW",
                                        std::string_view target = "ISLD", int heartbt = 30) {
    std::string extra;
    extra += "98=0\x01";
    extra += "108=" + std::to_string(heartbt) + "\x01";
    return make_raw_frame(begin_string, "A", seq, sender, target, extra);
}

// Build a Heartbeat(35=0) frame — well-formed per the test dictionary.
std::vector<std::byte> make_heartbeat_frame(std::uint32_t seq = 2) {
    return make_raw_frame("FIX.4.2", "0", seq, "TW", "ISLD");
}

// Build a NewOrderSingle(35=D) frame — base well-formed.
std::vector<std::byte> make_nos_frame(std::uint32_t seq = 2, std::string extra_body = {}) {
    std::string body;
    body += "11=ORD001\x01";                 // ClOrdID required
    body += "54=1\x01";                      // Side required (1 char = valid CHAR)
    body += "60=20240101-00:00:00.000\x01";  // TransactTime required
    if (!extra_body.empty()) {
        body += extra_body;
    }
    return make_raw_frame("FIX.4.2", "D", seq, "TW", "ISLD", body);
}

// Extract a field value from a SOH-delimited FIX frame by tag number.
std::string extract_field(std::span<const std::byte> frame, std::uint32_t tag_wanted) {
    std::string wire(reinterpret_cast<const char*>(frame.data()), frame.size());
    std::string needle = std::to_string(tag_wanted) + "=";
    auto pos = wire.find(needle);
    if (pos == std::string::npos) {
        return {};
    }
    pos += needle.size();
    auto end = wire.find('\x01', pos);
    if (end == std::string::npos) {
        return {};
    }
    return wire.substr(pos, end - pos);
}

// ── Validation gate fixture ────────────────────────────────────────────────────

// An Application whose fromAdmin calls a hook with the inbound admin frame's
// MsgType(35). Every other callback keeps Application's default.
class FromAdminHookApp final : public Application {
public:
    std::function<void(std::string_view)> on_from_admin;

    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& mv,
        const SessionId& /*id*/) override {
        if (on_from_admin) {
            const auto mt = mv.get(35);
            on_from_admin(mt ? mt->as_string() : std::string_view{});
        }
        return {};
    }
};

struct ValidateGateFixture {
    asio::io_context ioc;
    std::shared_ptr<fixpp::core::mock_clock> clock;
    fixpp::core::EngineConfig engine;
    TransportDouble transport;
    // Null unless a cell calls attach_application(): the session then runs with no
    // Application, as every cell written before that method does.
    std::shared_ptr<FromAdminHookApp> app;

    ValidateGateFixture() {
        using namespace std::chrono;
        auto utc = system_clock::time_point{} + seconds{1704067200};
        auto stp = fixpp::core::steady_time_point{} + seconds{0};
        clock = std::make_shared<fixpp::core::mock_clock>(utc, stp, ioc.get_executor());
        engine.clock = clock;
        engine.executor = ioc.get_executor();
    }

    // Attaches an Application to the engine config the sessions of this fixture
    // read. Call it before open().
    void attach_application() {
        app = std::make_shared<FromAdminHookApp>();
        engine.application = app;
    }

    // Build a SessionConfig with validate_inbound_messages=true and the richer dict.
    SessionConfig make_cfg_with_validation() {
        SessionConfig cfg;
        cfg.sender_comp_id = "ISLD";
        cfg.target_comp_id = "TW";
        cfg.begin_string = "FIX.4.2";
        cfg.heartbeat_interval = 30s;
        cfg.security_profile = fixpp::test_support::make_minimal_security_profile();
        cfg.dictionary = fixpp::test_support::make_validation_test_dictionary();
        cfg.executor_override = ioc.get_executor();
        cfg.transport_send = [this](std::span<const std::byte> frame) {
            transport.capture_outbound(frame);
        };
        cfg.reset_seqnum_policy_field = reset_seqnum_policy::bilateral_lenient;
        cfg.validate_inbound_messages = true;
        return cfg;
    }

    // Open session and drive to Active (initiator path: open → LogonSent → feed Logon ack →
    // Active).
    void open_to_active(Session& sess) {
        transport.reset();
        auto fut = asio::co_spawn(ioc, sess.open(), asio::use_future);
        if (!fixpp::test_support::run_window_then_ready(ioc, fut, 200ms)) {
            fixpp::test_support::cancel_and_drain_or_report(
                ioc, *clock, "ValidateGateFixture::open_to_active/open");
            ADD_FAILURE() << fixpp::test_support::kWindowMiss
                          << "ValidateGateFixture::open_to_active/open";
            return;
        }
        ASSERT_TRUE(fut.get().has_value()) << "open() failed";

        // Now in LogonSent. Feed a valid peer Logon to reach Active.
        auto logon = make_logon_frame("FIX.4.2", 1, "TW", "ISLD", 30);
        transport.reset();
        auto fut2 = asio::co_spawn(ioc, sess.on_inbound_frame(logon), asio::use_future);
        if (!fixpp::test_support::run_window_then_ready(ioc, fut2, 200ms)) {
            fixpp::test_support::cancel_and_drain_or_report(
                ioc, *clock, "ValidateGateFixture::open_to_active/logon");
            ADD_FAILURE() << fixpp::test_support::kWindowMiss
                          << "ValidateGateFixture::open_to_active/logon";
            return;
        }
        ASSERT_TRUE(fut2.get().has_value());
        ASSERT_EQ(sess.state(), fsm_state::Active);
    }

    // Feed a frame to the session, running the io_context for up to 200ms.
    void feed(Session& sess, std::span<const std::byte> frame) {
        transport.reset();
        auto fut = asio::co_spawn(ioc, sess.on_inbound_frame(frame), asio::use_future);
        if (!fixpp::test_support::run_window_then_ready(ioc, fut, 200ms)) {
            fixpp::test_support::cancel_and_drain_or_report(ioc, *clock,
                                                            "ValidateGateFixture::feed");
            ADD_FAILURE() << fixpp::test_support::kWindowMiss << "ValidateGateFixture::feed";
            return;
        }
        (void)fut.get();
    }

    // Check if any emitted frame is a Reject (35=3) with the given reason (373=N).
    [[nodiscard]] bool has_reject_with_reason(int reason) const {
        for (auto const& frame : transport.sent_frames()) {
            if (extract_field(frame, 35) == "3") {
                auto r373 = extract_field(frame, 373);
                if (!r373.empty() && std::stoi(r373) == reason) {
                    return true;
                }
            }
        }
        return false;
    }

    [[nodiscard]] bool has_any_reject() const {
        for (auto const& frame : transport.sent_frames()) {
            if (extract_field(frame, 35) == "3") {
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] bool has_msg_type(std::string_view msg_type) const {
        for (auto const& frame : transport.sent_frames()) {
            if (extract_field(frame, 35) == msg_type) {
                return true;
            }
        }
        return false;
    }

    // 075 T020a (FR-006): returns the RefTagID(371) of the first Reject(35=3)
    // frame with the given SessionRejectReason(373), or -1 when no matching
    // reject frame carries a 371 (either no matching reject, or 371 omitted).
    [[nodiscard]] int reject_ref_tag_id(int reason) const {
        for (auto const& frame : transport.sent_frames()) {
            if (extract_field(frame, 35) == "3") {
                auto r373 = extract_field(frame, 373);
                if (!r373.empty() && std::stoi(r373) == reason) {
                    auto r371 = extract_field(frame, 371);
                    if (r371.empty()) {
                        return -1;
                    }
                    return std::stoi(r371);
                }
            }
        }
        return -1;
    }
};

// ── W1: MsgType(35) not the third field → disregarded, no Reject ────────────
//
// 093-inbound-frame-dispositions (FR-004; contract C-2 step 1) superseded this
// cell's Reject(373=14) pin. A frame whose third field is not 35 is garbled (FIX-SL
// §4.5.2 criterion 3, FIX-TC 2020 2t) in both validation modes: the session's arm
// disregards it before the validate gate runs, so the validator's Step 0 is no longer
// reached from the session. NextNumIn is not incremented: a conformant Heartbeat at
// the next number afterwards is too high and draws a ResendRequest.
//
// Build a frame manually where the body has 49= before 35= (swapping the field order).
TEST(ValidateGateInbound, HeaderOutOfOrder_DisregardedUnderValidation) {
    ValidateGateFixture fix;
    auto cfg = fix.make_cfg_with_validation();
    Session sess{fix.engine, cfg};
    fixpp::test_support::close_before_destroy const closer{sess, fix.ioc};
    fix.open_to_active(sess);

    // Build a frame where 35 appears after 49 (header out of order).
    // Normal body: 35=...\x01 34=...\x01 49=...\x01 52=...\x01 56=...\x01
    // Out-of-order: 49= first, then 35=
    // Build raw frame manually (bypassing make_raw_frame's ordering).
    std::string body;
    body += "49=TW\x01";  // sender before MsgType — out of order
    body += "35=0\x01";   // MsgType after sender
    body += "34=2\x01";
    body += "52=20240101-00:00:00.000\x01";
    body += "56=ISLD\x01";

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
    std::vector<std::byte> frame;
    for (char c : full) frame.push_back(static_cast<std::byte>(c));

    fix.feed(sess, frame);

    EXPECT_FALSE(fix.has_any_reject()) << "W1: the out-of-order frame draws no Reject";
    EXPECT_EQ(sess.state(), fsm_state::Active) << "W1: the session stays Active";
    EXPECT_EQ(sess.garbled_frame_count(), 1U) << "W1: it is counted as one garbled frame";

    fix.feed(sess, make_heartbeat_frame(3));
    EXPECT_TRUE(fix.has_msg_type("2"))
        << "W1: NextNumIn was not incremented, so Heartbeat(34=3) is a gap (ResendRequest)";
    EXPECT_FALSE(fix.has_any_reject()) << "W1: the conformant Heartbeat draws no Reject";
}

// ── W2: undefined tag for msg type → reason=2 ────────────────────────────────
//
// Feed a Heartbeat(35=0) with an extra tag 44 (Price) which is not defined for
// Heartbeat in the test dictionary → wire_unexpected_tag → reason=2.
TEST(ValidateGateInbound, UnexpectedTag_Reason2) {
    ValidateGateFixture fix;
    auto cfg = fix.make_cfg_with_validation();
    Session sess{fix.engine, cfg};
    fixpp::test_support::close_before_destroy const closer{sess, fix.ioc};
    fix.open_to_active(sess);

    // Heartbeat with an extra field 44 (Price) that is not defined for msg type "0".
    auto frame = make_raw_frame("FIX.4.2", "0", 2, "TW", "ISLD",
                                "44=99.99\x01");  // Price not in Heartbeat

    fix.feed(sess, frame);

    EXPECT_TRUE(fix.has_reject_with_reason(2)) << "W2: undefined-tag must produce Reject(373=2)";
    // 075 T020a (FR-006): the outbound Reject must carry RefTagID(371)=44 —
    // proves the tag reaches the WIRE, not just validate()'s return value.
    EXPECT_EQ(fix.reject_ref_tag_id(2), 44)
        << "W2: Reject(373=2) must carry RefTagID(371)=44 (the undefined Price tag)";
}

// ── W3: required-field-missing → reason=1 ────────────────────────────────────
//
// Feed a NewOrderSingle(35=D) without the required ClOrdID(11) field.
// The validator's Step 2 finds ClOrdID in required_fields("D") but not in the
// message → wire_required_field_missing → reason=1.
TEST(ValidateGateInbound, RequiredFieldMissing_Reason1) {
    ValidateGateFixture fix;
    auto cfg = fix.make_cfg_with_validation();
    Session sess{fix.engine, cfg};
    fixpp::test_support::close_before_destroy const closer{sess, fix.ioc};
    fix.open_to_active(sess);

    // NOS without ClOrdID(11) — all other required fields present.
    std::string body;
    // Deliberately omit 11=ClOrdID
    body += "54=1\x01";                      // Side required
    body += "60=20240101-00:00:00.000\x01";  // TransactTime required
    auto frame = make_raw_frame("FIX.4.2", "D", 2, "TW", "ISLD", body);

    fix.feed(sess, frame);

    EXPECT_TRUE(fix.has_reject_with_reason(1))
        << "W3: required-field-missing must produce Reject(373=1)";
    // 075 T020a (FR-006): RefTagID(371)=11 — the missing ClOrdID tag.
    EXPECT_EQ(fix.reject_ref_tag_id(1), 11)
        << "W3: Reject(373=1) must carry RefTagID(371)=11 (the missing ClOrdID tag)";
}

// ── W4: type-nonconformant (Int field with non-numeric chars) → reason=6 ─────
//
// Feed a NewOrderSingle(35=D) with OrderQty(38)="abc" (non-numeric for INT field).
// The validator's type arm returns wire_invalid_field_format → reason=6 (108 D5
// supersedes this cell's wire_field_value_out_of_range → 5).
TEST(ValidateGateInbound, TypeNonconformant_Int_Reason6) {
    ValidateGateFixture fix;
    auto cfg = fix.make_cfg_with_validation();
    Session sess{fix.engine, cfg};
    fixpp::test_support::close_before_destroy const closer{sess, fix.ioc};
    fix.open_to_active(sess);

    // NOS with OrderQty(38)="abc" — not a valid INT.
    auto frame = make_nos_frame(2, "38=abc\x01");

    fix.feed(sess, frame);

    EXPECT_TRUE(fix.has_reject_with_reason(6))
        << "W4: type-nonconformant Int must produce Reject(373=6)";
    // 075 T020a (FR-006): RefTagID(371)=38 — the malformed OrderQty tag.
    EXPECT_EQ(fix.reject_ref_tag_id(6), 38)
        << "W4: Reject(373=6) must carry RefTagID(371)=38 (the malformed OrderQty tag)";
}

// ── W5: Float garbage value → reason=6 (via the decimal_invalid_input remap)
//
// Feed a NewOrderSingle(35=D) with Price(44)="abc" — a garbage Float value.
// decimal_t::parse returns decimal_invalid_input → remap → wire_invalid_field_format
// → reason=6 (108 D5 and spec D-18 supersede T009a's reason 5 for this input).
TEST(ValidateGateInbound, FloatGarbageValue_Reason6) {
    ValidateGateFixture fix;
    auto cfg = fix.make_cfg_with_validation();
    Session sess{fix.engine, cfg};
    fixpp::test_support::close_before_destroy const closer{sess, fix.ioc};
    fix.open_to_active(sess);

    // NOS with Price(44)="abc" — not a valid Float.
    auto frame = make_nos_frame(2, "44=abc\x01");

    fix.feed(sess, frame);

    EXPECT_TRUE(fix.has_reject_with_reason(6))
        << "W5: Float garbage must produce Reject(373=6), a format fault";
    // 108 D5: RefTagID(371)=44 — the malformed Price tag.
    EXPECT_EQ(fix.reject_ref_tag_id(6), 44)
        << "W5: Reject(373=6) must carry RefTagID(371)=44 (the malformed Price tag)";
}

// NOTE: W5b (Float decimal-precision-loss → reason=6) is deliberately OMITTED.
// The reason=6 / wire_field_value_truncated arm in validator.hpp check_field_type
// requires decimal_t::parse to return decimal_precision_loss. The current
// pod_decimal implementation (from_chars with mantissa+exponent int64) does NOT
// return decimal_precision_loss on parse — it succeeds for any representable
// mantissa. decimal_precision_loss is only produced by cross-traits conversions
// (decimal<T>::from<U>() when T≠U and the value loses precision in transit).
// The wire_field_value_truncated re-map path in check_field_type is therefore
// dead code with the current FIXPP_DECIMAL_T=pod_decimal configuration.
// This is a forward-looking guard for alternate decimal trait types. When a
// fixed-precision decimal type is introduced (FR-005 / 2c work), this test
// should be re-enabled. Waived per [const §IX.1] basis (unreachable arm).
// [041-validation-gate-wiring T012; T009a; data-model E-4]

// ── W6: conformant message → no Reject, dispatched ───────────────────────────
//
// A well-formed Heartbeat(35=0) with all required fields present and no extra
// fields passes validation and is dispatched normally.
TEST(ValidateGateInbound, ConformantMessage_NoReject) {
    ValidateGateFixture fix;
    auto cfg = fix.make_cfg_with_validation();
    Session sess{fix.engine, cfg};
    fixpp::test_support::close_before_destroy const closer{sess, fix.ioc};
    fix.open_to_active(sess);

    // Well-formed Heartbeat — no extra fields, no violations.
    auto frame = make_heartbeat_frame(2);
    fix.feed(sess, frame);

    EXPECT_FALSE(fix.has_any_reject()) << "W6: conformant message must NOT produce a Reject";
}

// ── W7: an in-sequence validate reject consumes its seqnum (fixpp#423) ───────
//
// Erratum fixpp#423 (owner ruling 2026-09-14) supersedes 041 C-3's "seqnum NOT
// advanced": FIX-SL 2020 §4.5.4, "Rejected messages must be logged and NextNumIn
// incremented by 1". Feed a dict-invalid Heartbeat at the expected seq=2, then a
// conformant Heartbeat at seq=3. Had seq=2 not been consumed, seq=3 would be too
// high and draw a ResendRequest(35=2), the stall #423 measured live.
//
// ⚠️ The follow-up frame must be at seq=3, not seq=2: once seq=2 is consumed a
// Heartbeat at seq=2 is too low and draws the too-low Logout (103, FR-018), which emits no
// Reject either.
TEST(ValidateGateInbound, InSequenceReject_ConsumesSeqnum) {
    ValidateGateFixture fix;
    auto cfg = fix.make_cfg_with_validation();
    Session sess{fix.engine, cfg};
    fixpp::test_support::close_before_destroy const closer{sess, fix.ioc};
    fix.open_to_active(sess);

    auto bad_frame = make_raw_frame("FIX.4.2", "0", 2, "TW", "ISLD",
                                    "44=99.99\x01");  // Price not valid for Heartbeat
    fix.feed(sess, bad_frame);
    ASSERT_TRUE(fix.has_reject_with_reason(2)) << "W7 setup: expected Reject(373=2) on bad frame";

    auto good_frame = make_heartbeat_frame(3);
    fix.feed(sess, good_frame);

    EXPECT_FALSE(fix.has_msg_type("2"))
        << "W7: seq=3 after an in-sequence validate-reject at seq=2 must be in sequence, "
           "not a gap (fixpp#423)";
    EXPECT_FALSE(fix.has_any_reject()) << "W7: the conformant seq=3 must be accepted";
    EXPECT_EQ(sess.state(), fsm_state::Active) << "W7: session should remain Active";
}

// ── W7b: a validate reject that is NOT consumed (fixpp#423) ──────────────────
//
// Three cases keep the expected seqnum at 2: a rejected frame at another seqnum (5),
// and a rejected Logon or SequenceReset at the expected one (both QuickFIX engines'
// generateReject exclude those two types). A conformant Heartbeat at seq=3 afterwards
// is then too high and must draw a ResendRequest(35=2); a wrongly consumed seq=2
// would make it in sequence and silent.
TEST(ValidateGateInbound, RejectNotConsumed_OutOfSequenceLogonSequenceReset) {
    struct Case {
        const char* name;
        const char* msg_type;
        std::uint32_t seq;
        const char* body;
    };
    const std::array<Case, 3> cases{{
        {"out of sequence", "0", 5, "44=99.99\x01"},
        {"Logon", "A", 2,
         "98=0\x01"
         "108=30\x01"
         "9999=X\x01"},
        {"SequenceReset", "4", 2,
         "36=9\x01"
         "9999=X\x01"},
    }};
    for (const Case& c : cases) {
        SCOPED_TRACE(c.name);
        ValidateGateFixture fix;
        auto cfg = fix.make_cfg_with_validation();
        Session sess{fix.engine, cfg};
        fixpp::test_support::close_before_destroy const closer{sess, fix.ioc};
        fix.open_to_active(sess);

        auto bad_frame = make_raw_frame("FIX.4.2", c.msg_type, c.seq, "TW", "ISLD", c.body);
        fix.feed(sess, bad_frame);
        EXPECT_TRUE(fix.has_any_reject()) << "W7b setup: the frame must be validate-rejected";

        auto probe = make_heartbeat_frame(3);
        fix.feed(sess, probe);
        EXPECT_TRUE(fix.has_msg_type("2"))
            << "W7b: the rejected frame must not consume seq=2, so seq=3 is a gap";
    }
}

// ── W8: arena-bypass — high-field-count frame with a violation NOT silently dispatched
//
// Regression witness for the FIX-1 bypass (simplify-triage round):
// The validate gate used kAdminParseArena (8192 bytes) while the dispatch path
// used a 16384-byte stack arena. The OffsetTable parser allocates PMR-backed
// pmr::vector<entry> (12 bytes/entry) from the arena with geometric reallocation.
// 093-inbound-frame-dispositions (data-model E-2) supersedes both stack arenas: the
// gate and dispatch parse over the session's parse buffer B(L), with the entries
// reserved up front. The arithmetic below is FIX-1's record of the 8 KiB failure, which
// the RED mutation at the end of this block reproduces.
//
// Arena exhaustion mechanics (sizeof(entry)==12; 2× growth from initial cap=1):
//   Cumulative monotonic usage before the cap-256→512 step:
//     Σ cap_i × 12  for cap_i in {1,2,4,8,16,32,64,128,256} = 511×12 = 6132 bytes
//   8 KiB arena: 8192 − 6132 = 2060 bytes remaining; cap-512 needs 6144 → FAILS.
//     parse() returns unexpected; validation silently skipped → bypass.
//   16 KiB arena: 16384 − 6132 = 10252 bytes remaining; cap-512 needs 6144 → OK.
//     parse succeeds; validate fires → Reject(373=0) ✓.
//
// Field count choice (N = 400 undefined tags):
//   Total entries = 10 header/required + 400 undefined = 410 → cap-512 needed.
//   N = 400 gives comfortable margin (> 256 required to trigger the boundary)
//   while the PMR usage with 2× growth (6132 + 6144 = 12276 bytes peak) stays
//   well within 16384.  Any N in [257, 502] triggers the same exhaustion on 8 KiB
//   and fits in 16 KiB; 400 is chosen for robust margin above the 256-entry knee.
//
// Threshold-independent discrimination (part b):
//   After the validate-Reject (which consumed seq=2, W7-proven), feed a conformant
//   Heartbeat at the next seqnum=3.  A conformant message must be dispatched without
//   Reject, proving: (1) the parse buffer is sufficient for the validate path even
//   on conformant messages, (2) the Reject was triggered by the undefined tags, not
//   by some universal large-message policy.  This assertion passes regardless of
//   the exact PMR exhaustion threshold.
//
// RED on kAdminParseArena gate: arena exhausts at ~257 fields → parse() returns
//   unexpected → validation SKIPPED → no Reject.
// On the session's parse buffer: parse succeeds → validate fires → Reject(373=0)
//   for the first undefined tag; then conformant NOS at seq=2 dispatched, no Reject.
//
// RED-discrimination confirmation (required by brief):
//   To confirm RED: temporarily give validate_inbound_() a kAdminParseArena (8192)
//   stack arena in place of the parse buffer and rebuild → W8 FAILS (no Reject).
//   Restore the parse buffer → GREEN.
TEST(ValidateGateInbound, ManyFieldsBypassArena_Rejected_NotBypassed) {
    ValidateGateFixture fix;
    auto cfg = fix.make_cfg_with_validation();
    Session sess{fix.engine, cfg};
    fixpp::test_support::close_before_destroy const closer{sess, fix.ioc};
    fix.open_to_active(sess);

    // ── (a) Feed violation frame: 280 undefined tags → must produce Reject(373=0) ──
    // The cell needs the tags undefined by the session dictionary (101 FR-002 supersedes this
    // cell's 373=2); re-derive with the field-definition grep over dictionaries/*.xml.
    //
    // Total entries: 7 header fields (8,9,35,49,56,34,52) + 3 required body fields
    // (11,54,60) + 280 undefined (9000-9279) = 290.  Needs cap-512 (next power of 2
    // above 256 that fits 290).
    //
    // The count must land in the window: high enough to EXHAUST the 8 KiB
    // kAdminParseArena (so the RED mutation in the header comment fails), and within
    // parse_capacity::entry_cap_for(L) so the inbound parse fits.
    std::string body;
    body += "11=ORD001\x01";
    body += "54=1\x01";
    body += "60=20240101-00:00:00.000\x01";
    for (int t = 9000; t < 9280; ++t) {
        body += std::to_string(t) + "=X\x01";  // 280 undefined tags
    }
    auto violation_frame = make_raw_frame("FIX.4.2", "D", 2, "TW", "ISLD", body);

    fix.feed(sess, violation_frame);

    // On kAdminParseArena gate: arena exhausts at ~257 fields → parse() returns
    //   unexpected → validation SKIPPED → no Reject  [RED].
    // On the session's parse buffer: parse succeeds → validate fires →
    //   first undefined tag (9000) detected → Reject(373=0)  [GREEN].
    EXPECT_TRUE(fix.has_reject_with_reason(0))
        << "W8a: high-field-count frame with undefined tags must be Rejected (373=0), "
           "not silently bypassed due to parse-arena exhaustion in the validate gate";

    // ── (b) Threshold-independent discrimination: conformant Heartbeat at same seqnum ──
    //
    // The in-sequence validate-Reject consumed seq=2 (fixpp#423 / W7).  Feed a
    // conformant Heartbeat(35=0) at the next seq=3 to prove: (i) the session remains
    // Active, (ii) the conformant message is dispatched without a Reject, and (iii)
    // the shared parse buffer is sufficient for conformant messages.  A Heartbeat
    // is used (not NOS) because it is an admin message that routes through fromAdmin —
    // no Application is registered in this fixture, so a NOS would produce a Reject
    // (reason=3) for a different reason (no fromApp handler), masking the arena result.
    // This assertion is threshold-independent: it passes whether the fix was via 8 KiB
    // or 16 KiB arena, because it only requires that a small conformant frame routes
    // through the arena without exhaustion and gets dispatched.
    fix.transport.reset();
    auto conformant_frame = make_heartbeat_frame(3);  // seq=3, admin message, no Application needed
    fix.feed(sess, conformant_frame);

    // A frame out of sequence draws no Reject either (one too high a ResendRequest, one too
    // low the too-low Logout), so first pin that seq=3 was in sequence.
    EXPECT_FALSE(fix.has_msg_type("2")) << "W8b: seq=3 must be in sequence (no ResendRequest)";

    EXPECT_FALSE(fix.has_any_reject())
        << "W8b: conformant Heartbeat at the same seqnum must be dispatched without Reject "
           "(proves the validate gate does not spuriously reject conformant messages, "
           "threshold-independent)";
    EXPECT_EQ(sess.state(), fsm_state::Active)
        << "W8b: session must remain Active after a conformant dispatch";
}

// ── fixpp#564: the gate's parse begun inside a callback of the session ───────
//
// validate_inbound_ parses over the session's inbound parse buffer, as the dispatch
// sites do, so a frame fed from inside a callback must not reach it
// (`.specify/563-564-callback-send.md` §2.2). fromAdmin for a conformant Heartbeat
// feeds a Heartbeat that carries a tag the dictionary does not define for it, as W2
// does, by a co_spawn that begins inline. The gate runs before the sequence check,
// so the fed frame's number does not matter; and the gate rejects the frame, so its
// arm never reaches the dispatch site's parse. Builds with asserts only.
#ifndef NDEBUG
// A piece of ONE string literal of the parse-site assertion's text, spelled out here
// and not taken from session.cpp: an expectation read from its subject cannot fail.
constexpr const char* kParseSiteText = "inbound parse begun inside a callback";
constexpr const char* kFeedBeginsLine = "[ B41 ] fromAdmin feeds a frame";
constexpr const char* kFeedReturnedLine = "[ B41 ] fromAdmin's feed returned";

// Exit codes: 2 = setup failed; 3 = fromAdmin never fed the frame; 0 = the feed
// returned without an abort.
[[noreturn]] void feed_an_undefined_tag_heartbeat_from_from_admin() {
    ValidateGateFixture fix;
    fix.attach_application();
    auto cfg = fix.make_cfg_with_validation();
    Session sess{fix.engine, cfg};
    fix.open_to_active(sess);
    // std::exit reports this death-test child's verdict as its exit code. printf stays:
    // std::println needs <print>, which libstdc++ 13 does not ship.
    // NOLINTBEGIN(concurrency-mt-unsafe,modernize-use-std-print)
    if (sess.state() != fsm_state::Active) std::exit(2);
    const auto fed_frame = make_raw_frame("FIX.4.2", "0", 3, "TW", "ISLD",
                                          "44=99.99\x01");  // Price not in Heartbeat
    bool fed = false;
    fix.app->on_from_admin = [&](std::string_view msg_type) {
        if (fed || msg_type != "0") return;
        fed = true;
        std::fprintf(stderr, "%s\n", kFeedBeginsLine);
        std::fflush(stderr);
        asio::co_spawn(fix.ioc, sess.on_inbound_frame(fed_frame), asio::detached);
        std::fprintf(stderr, "%s\n", kFeedReturnedLine);
        std::fflush(stderr);
    };
    fix.feed(sess, make_heartbeat_frame(2));
    std::exit(fed ? 0 : 3);
    // NOLINTEND(concurrency-mt-unsafe,modernize-use-std-print)
}
#endif

TEST(ValidateGateInbound, AFrameFedFromFromAdminDies) {
#ifdef NDEBUG
    GTEST_SKIP() << "the parse-site assertion is compiled out under NDEBUG";
#else
    // The abort came after fromAdmin began the feed and before the feed returned.
    EXPECT_DEATH(feed_an_undefined_tag_heartbeat_from_from_admin(),
                 ::testing::AllOf(::testing::HasSubstr(kFeedBeginsLine),
                                  ::testing::HasSubstr(kParseSiteText),
                                  ::testing::Not(::testing::HasSubstr(kFeedReturnedLine))));
#endif
}

}  // namespace
}  // namespace fixpp::session::test
