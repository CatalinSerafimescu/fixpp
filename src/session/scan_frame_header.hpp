// SPDX-License-Identifier: AGPL-3.0-or-later
//
// src/session/scan_frame_header.hpp — internal session header.
//
// FrameHeader struct + scan_frame_header inline free function, extracted from
// the session.cpp anonymous namespace to enable direct unit testing (040 US1
// Phase 3 T005).
//
// Previously defined in session.cpp anonymous namespace; moved here as
// `inline` to allow the test translation unit to include and call the function
// without a separate compiled object. session.cpp includes this header
// (replacing the anonymous-namespace definitions). The test includes it via
// the ${CMAKE_SOURCE_DIR}/src include path added to the test target.
//
// Internal header: NOT under include/fixpp/ (not part of the public API).
// Do NOT include from public headers or library consumers.
//
// Anchors: spec.md FR-003/FR-007; research.md D-3; tasks.md T005/T006.
//
// 092-garbled-frame-reject (specs/092-garbled-frame-reject/data-model.md E-1,
// research.md R-1) supersedes 040's skip-and-continue for a malformed tag: the
// scan now stops at the first field it cannot read and records why in the
// fault members below.
//
// 101-inbound-reject-fidelity D4 (FR-004) supersedes 092 data-model E-1 and contract C-3
// I-3 for `msg_type`: it is the frame's FIRST 35, and `msg_type_conflict` records that a
// later 35's value differs from it. Every other member keeps last-wins.
//
// 109-active-refusal-endings (data-model E-2, research D5): `msg_seq_num_present` tells an absent
// 34 from an empty one, and classify_unusable_seqnum names why a 34 is not a number.
#pragma once

#include <cstddef>
#include <cstdint>
#include <fixpp/wire/dict_hooks.hpp>
#include <fixpp/wire/length_data_carry.hpp>  // fixpp#426: counted Data values
#include <fixpp/wire/tag_scan.hpp>  // 040 US1: accumulate_tag_digit shared bounded-tag helper
#include <span>
#include <string_view>

namespace fixpp::session::detail {

// Minimal SOH-delimited field scanner — no heap, no library.
// Reads tag 8 (BeginString), 34 (MsgSeqNum), 35 (MsgType),
// 49 (SenderCompID), 52 (SendingTime), 56 (TargetCompID), 112 (TestReqID)
// plus 013 Phase 3 tags:
//   7 (BeginSeqNo), 16 (EndSeqNo), 36 (NewSeqNo), 43 (PossDupFlag),
//   123 (GapFillFlag), 141 (ResetSeqNumFlag)
// from a raw FIX frame.
// Used by the inbound dispatch path (scenarios 2i/2k/seqnum check + US3 liveness
// + US5 SendingTime MaxLatency check + T017/T026 recovery).
struct FrameHeader {
    std::string_view begin_string;
    std::string_view sender_comp_id;
    std::string_view target_comp_id;
    std::string_view msg_seq_num;   // tag 34 raw string value
    std::string_view msg_type;      // the first tag 35's raw value (T041 US3; 101 D4)
    std::string_view sending_time;  // tag 52 raw string value (T055 US5)
    std::string_view test_req_id;   // tag 112 raw string value (T041 US3)
    // 013 Phase 3 — recovery / reset fields
    std::string_view begin_seqno;             // tag 7 (BeginSeqNo in ResendRequest)
    std::string_view end_seqno;               // tag 16 (EndSeqNo in ResendRequest)
    std::string_view new_seqno;               // tag 36 (NewSeqNo in SequenceReset)
    std::string_view poss_dup_flag;           // tag 43 (PossDupFlag "Y"/"N")
    std::string_view orig_sending_time;       // tag 122 (OrigSendingTime) — 021 PossDup
    std::string_view gap_fill_flag;           // tag 123 (GapFillFlag in SequenceReset)
    std::string_view reset_seqnum_flag;       // tag 141 (ResetSeqNumFlag in Logon)
    std::string_view test_message_indicator;  // tag 464 (TestMessageIndicator) — 070 E5
    std::string_view max_message_size;        // tag 383 (MaxMessageSize) — 070 E5
    std::string_view
        next_expected_msg_seq_num;  // tag 789 value (may be empty if field present-but-empty) — 027
    bool next_expected_present =
        false;  // tag 789 was present in frame (even if value is empty) — 027
    // 103 (research D3; FR-013): set when tag 7 is present; distinguishes an absent BeginSeqNo
    // (Reject 373=1, 371=7) from 7=0 (answered as 7=1).
    bool begin_seqno_present = false;

    // 092 E-1: the first-fault record and the positional header identification.
    // The members above, but `msg_type`, keep last-wins among the fields read before
    // any fault; `msg_type` keeps the first 35 (101 D4).
    fixpp::wire::field_fault fault = fixpp::wire::field_fault::none;
    // For length_data_mismatch: the tag of the field right before the faulting
    // Data field (the Length that armed the count). Otherwise 0.
    std::uint16_t fault_length_tag = 0;
    // Offset of the faulting field's first byte. Instruments only: never emitted,
    // never logged.
    std::uint32_t fault_offset = 0;
    // The third field is well-formed and its tag is 35.
    bool msg_type_is_third = false;
    // 101 D4: a 35 after the first carries a value that differs from the first's, byte
    // for byte as the scan slices it. Sticky: set by any such later 35.
    bool msg_type_conflict = false;
    // The value of the FIRST well-formed 34, written once, when `msg_seq_num_present` is set. Read
    // by the disposition only when `fault` is set; also written on a fault-free frame.
    std::string_view fault_ref_seq_num;
    // The third field's value when msg_type_is_third, else empty. Read by the
    // disposition only when `fault` is set; also written on a fault-free frame.
    std::string_view fault_ref_msg_type;

    // 108 (B106; data-model E-3): the tag of the first field read without a fault whose value is
    // empty, BeginString(8), BodyLength(9), CheckSum(10) and MsgSeqNum(34) excepted (an empty
    // MsgType(35) counts); 0 when there is none. A later fault leaves it as set. Read only
    // by the inbound arm's empty-value test on a session without a validator (E-1 step 5b).
    std::uint16_t first_empty_tag = 0;
    // 108 (data-model E-3): set when the scan reads a 52, a 122, a 49 or a 56, whatever its value,
    // in the branch that stores its view, so an absent field is told apart from an empty one (as
    // begin_seqno_present). Read by PossDup stage 1 (52, 122) and the absent-CompID test (49, 56).
    bool sending_time_present = false;
    bool orig_sending_time_present = false;
    bool sender_comp_id_present = false;
    bool target_comp_id_present = false;
    // 109 (data-model E-2): the same for a 34. Set exactly when `fault_ref_seq_num` has been
    // written, which tells an absent MsgSeqNum(34) from an empty one.
    bool msg_seq_num_present = false;
};

// 109 (data-model E-2): why the value of a 34 that is present is not a usable MsgSeqNum.
enum class unusable_seqnum : std::uint8_t {
    unreadable_empty,
    unreadable_format,  // any non-digit byte, wherever it stands
    zero,               // digits, value 0
    overflow,           // digits, value above 4294967295
};

// The class of `raw`. Precondition: session.cpp's parse_seqnum gave 0 for it, so digits that are
// not all zeros are a value above 4294967295.
[[nodiscard]] constexpr unusable_seqnum classify_unusable_seqnum(std::string_view raw) noexcept {
    if (raw.empty()) {
        return unusable_seqnum::unreadable_empty;
    }
    bool all_zeros = true;
    for (char const c : raw) {
        if (c < '0' || c > '9') {
            return unusable_seqnum::unreadable_format;
        }
        all_zeros = all_zeros && c == '0';
    }
    return all_zeros ? unusable_seqnum::zero : unusable_seqnum::overflow;
}

// 101-inbound-reject-fidelity D7 (FR-007) retires 092 research R-5's RefMsgType(372) bound:
// the disposition passes `fault_ref_msg_type` verbatim, and the Reject's echo follows the
// rule of every inbound-fed Reject (Session::build_inbound_reject_).

// 092 research R-5: the fixed Text(58) of that Reject, one per field_fault kind.
// Compile-time constants: they carry no offset and no peer bytes.
inline constexpr std::string_view kRejectTextMalformedTag = "Malformed field: invalid tag";
inline constexpr std::string_view kRejectTextLengthDataMismatch =
    "Malformed field: Length does not match its Data field";

// fixpp#426: a Data value counted by its Length is read as one value, so a
// `<SOH>34=` inside EncodedText is not a MsgSeqNum. `hooks` supplies the pairs
// (the session's dictionary, or the standard table alone).
//
// 092 E-1: the scan stops at the first field it cannot read, so every member a
// later field would have set stays empty. A malformed tag (a non-digit byte, a
// tag above 0xFFFF, an empty tag, or no '=' before SOH or the end of the buffer)
// records `malformed_tag`; a count that runs past the frame, reaches its end, or
// is not followed by SOH records `length_data_mismatch` (fixpp#426 design §4).
[[nodiscard]] inline FrameHeader scan_frame_header(
    std::span<const std::byte> frame,
    fixpp::wire::dict_hooks const& hooks = fixpp::wire::dict_hooks::none()) noexcept {
    FrameHeader h;
    const std::byte SOH{0x01};
    const std::byte EQ{static_cast<std::byte>('=')};
    std::size_t i = 0;
    const std::size_t n = frame.size();
    fixpp::wire::length_data_carry carry;
    std::uint16_t prev_tag = 0;  // the previous field's tag: a count's Length
    std::uint32_t field_no = 0;  // 1-based position of the field being read
    bool seen_34 = false;        // fault_ref_seq_num holds the first 34 once set
    bool seen_35 = false;        // msg_type holds the first 35 once set (101 D4)

    // Every return names `h`, so the result is constructed in place on every path.
    const auto record_fault = [&h](fixpp::wire::field_fault kind,
                                   std::size_t field_start) noexcept {
        h.fault = kind;
        h.fault_offset = static_cast<std::uint32_t>(field_start);
    };

    while (i < n) {
        const std::size_t field_start = i;
        ++field_no;
        std::uint32_t tag = 0;
        while (i < n && frame[i] != EQ && frame[i] != SOH) {
            auto c = static_cast<unsigned char>(frame[i]);
            // 040 US1 (FR-002/FR-003/FR-007a): the digit-class clause is FIRST so
            // short-circuit only ever calls accumulate_tag_digit on a '0'..'9' digit (its
            // precondition). A non-digit (e.g. "3a5=") OR an out-of-range tag (>0xFFFF)
            // is a malformed tag, never dispatched under an aliased tag. Do NOT drop the
            // digit-class clause and lean on the helper — the non-digit witness (FR-007a /
            // research.md D-3) guards against exactly that.
            if (c < '0' || c > '9' || !fixpp::wire::accumulate_tag_digit(tag, c)) {
                record_fault(fixpp::wire::field_fault::malformed_tag, field_start);
                return h;
            }
            ++i;
        }
        if (i >= n || frame[i] != EQ || i == field_start) {
            record_fault(fixpp::wire::field_fault::malformed_tag, field_start);
            return h;
        }
        ++i;  // skip '='
        std::size_t vstart = i;
        auto const value = carry.read_value(frame, vstart, static_cast<std::uint16_t>(tag), hooks);
        if (!value) {
            h.fault_length_tag = prev_tag;
            record_fault(fixpp::wire::field_fault::length_data_mismatch, field_start);
            return h;
        }
        i = value->end;
        std::string_view val(reinterpret_cast<const char*>(frame.data() + vstart), i - vstart);
        if (i < n) {
            ++i;
        }  // skip SOH
        prev_tag = static_cast<std::uint16_t>(tag);
        // 108 (data-model E-3): the first empty value; the framing tags and 34 are not recorded.
        if (val.empty() && h.first_empty_tag == 0 && tag != 8 && tag != 9 && tag != 10 &&
            tag != 34) {
            h.first_empty_tag = static_cast<std::uint16_t>(tag);
        }

        switch (tag) {
            case 7:
                h.begin_seqno = val;
                h.begin_seqno_present = true;  // 103 D3
                break;                         // T026 ResendRequest
            case 8:
                h.begin_string = val;
                break;
            case 16:
                h.end_seqno = val;
                break;  // T026 ResendRequest
            case 34:
                h.msg_seq_num = val;
                if (!seen_34) {
                    h.fault_ref_seq_num = val;
                    h.msg_seq_num_present = true;  // 109 E-2
                    seen_34 = true;
                }
                break;
            case 35:
                if (!seen_35) {
                    h.msg_type = val;
                    seen_35 = true;
                } else if (val != h.msg_type) {
                    h.msg_type_conflict = true;
                }
                if (field_no == 3) {
                    h.msg_type_is_third = true;
                    h.fault_ref_msg_type = val;
                }
                break;  // T041 US3
            case 36:
                h.new_seqno = val;
                break;  // T026 SequenceReset
            case 43:
                h.poss_dup_flag = val;
                break;  // T026 PossDupFlag
            case 49:
                h.sender_comp_id = val;
                h.sender_comp_id_present = true;  // 108 E-3
                break;
            case 52:
                h.sending_time = val;
                h.sending_time_present = true;  // 108 E-3
                break;                          // T055 US5 SendingTime
            case 56:
                h.target_comp_id = val;
                h.target_comp_id_present = true;  // 108 E-3
                break;
            case 112:
                h.test_req_id = val;
                break;  // T041 US3
            case 122:
                h.orig_sending_time = val;
                h.orig_sending_time_present = true;  // 108 E-3
                break;                               // 021 PossDup OrigSendingTime
            case 123:
                h.gap_fill_flag = val;
                break;  // T026 SequenceReset GapFillFlag
            case 141:
                h.reset_seqnum_flag = val;
                break;  // T027 ResetSeqNumFlag
            case 383:
                h.max_message_size = val;
                break;  // 070 E5 MaxMessageSize
            case 464:
                h.test_message_indicator = val;
                break;  // 070 E5 TestMessageIndicator
            case 789:
                h.next_expected_msg_seq_num = val;
                h.next_expected_present =
                    true;  // set even when val is empty (D-10 empty-value guard)
                break;     // 027 NextExpectedMsgSeqNum in Logon
            default:
                break;
        }
    }
    return h;
}

}  // namespace fixpp::session::detail
