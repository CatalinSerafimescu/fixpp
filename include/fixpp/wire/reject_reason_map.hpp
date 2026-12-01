// SPDX-License-Identifier: AGPL-3.0-or-later
//
// include/fixpp/wire/reject_reason_map.hpp
//
// 041-validation-gate-wiring T011 — constexpr wire_* → SessionRejectReason(373)
// mapping (data-model E-4 / R-3). Called from the Session validate gate
// (on_inbound_frame) to map the error returned by
// dictionary_driven_validator::validate() to the FIX SessionRejectReason value
// for the Reject(35=3, 373=…) frame.
//
// 075-live-wire-enum-validation makes table_view::enum_valid() live (dictionary
// -driven, no longer a stub): wire_field_value_out_of_range(40) is now raised
// by BOTH the type arm (not type-conformant) and the enum arm (value outside
// the dictionary-declared code set), both mapping to reason 5 below.
//
// Anchors: specs/041-validation-gate-wiring/data-model.md E-4;
//          research.md R-3; [FIX50SP2 §2.1] (SessionRejectReason taxonomy).
//
// Mapping (faithful to what validate() actually emits):
//   wire_header_out_of_order(39)   → 14  (tag out of required order)
//   wire_unexpected_tag(42)        →  2  (tag not defined for msg type: the
//                                         table defines the tag, the message
//                                         does not carry it)
//   wire_invalid_msg_type          → 11  (invalid MsgType: the table does not
//                                         define the MsgType; 101 FR-001)
//   wire_undefined_tag             →  0  (invalid tag number: a well-formed tag
//                                         the table does not define; 101 FR-002)
//   wire_required_field_missing(38)→  1  (required tag missing; also group-
//                                         structure failures, Phase-1 — the
//                                         validator surfaces group errors as
//                                         wire_required_field_missing)
//   wire_field_value_out_of_range(40)→ 5 (value not type-conformant — type
//                                         arm — OR value outside the
//                                         dictionary-declared enum domain —
//                                         enum arm, live since 075)
//   wire_field_value_truncated(41) →  6  (Float/decimal precision-loss ONLY;
//                                         fired only on decimal_precision_loss
//                                         remap, NOT a generic bad-format)
//   wire_invalid_tag_number(132)   →  0  (invalid tag number — the field walk
//                                         met a malformed tag, never a
//                                         well-formed one; 092 FR-012)
//   wire_length_data_mismatch(133) →  5  (value is incorrect — a Data value
//                                         its Length field miscounts; 092
//                                         FR-012)
//   wire_field_value_empty(137)    →  4  (tag specified without a value; 108
//                                         FR-001)
//   wire_invalid_field_format      →  6  (incorrect data format for value; 108
//                                         FR-002)
//
// Default arm: 108 (B65/B106) D2 supersedes 041's default of 3. SessionRejectReason 3 is
// "Undefined tag", never a catch-all, so any error the map does not name returns 99 (Other):
// a fromAdmin veto's error among them (108 FR-005, FR-006).
//
// Header-only, no new transitive includes (plain <cstdint>).
// [const §XV.9]: no std::mutex or std::shared_mutex.
#pragma once

#include <cstdint>
#include <fixpp/core/error.hpp>  // core::error enum

namespace fixpp::wire {

/// Map a core::error wire_* slot from dictionary_driven_validator::validate()
/// to the corresponding FIX SessionRejectReason(373) integer value.
///
/// Returns the SessionRejectReason each case below names, or 99 (Other) for any
/// error not named here.
///
/// [[nodiscard]]: callers always use the result.
[[nodiscard]] constexpr int wire_error_to_session_reject_reason(fixpp::core::error e) noexcept {
    using fixpp::core::error;
    switch (e) {
        case error::wire_required_field_missing:
            // Reason 1: required tag missing (and group-structure failures in
            // Phase-1 — the validator surfaces group errors as
            // wire_required_field_missing; no distinct group reason).
            return 1;
        case error::wire_unexpected_tag:
            // Reason 2: tag not defined for this message type.
            return 2;
        case error::wire_field_value_out_of_range:
            // Reason 5: value is incorrect — not type-conformant (type arm)
            // OR outside the dictionary-declared enum domain (enum arm, live
            // since 075-live-wire-enum-validation).
            return 5;
        case error::wire_field_value_truncated:
            // Reason 6: incorrect data format (Float/decimal precision-loss
            // ONLY — only decimal_precision_loss remaps to this slot).
            return 6;
        case error::wire_header_out_of_order:
            // Reason 14: tag out of required order.
            return 14;
        case error::wire_invalid_tag_number:
            // Reason 0: invalid tag number — the validator's field walk met a
            // malformed tag (092 FR-012). No RefTagID is reported. A well-formed
            // tag the dictionary does not define is wire_undefined_tag's case.
            return 0;
        case error::wire_undefined_tag:
            // Reason 0: invalid tag number — a well-formed tag the validating
            // table does not define (101 FR-002). RefTagID is the tag.
            return 0;
        case error::wire_invalid_msg_type:
            // Reason 11: invalid MsgType — the validating table does not define
            // the frame's MsgType (101 FR-001). No RefTagID is reported.
            return 11;
        case error::wire_length_data_mismatch:
            // Reason 5: value is incorrect — a Data value its Length field
            // miscounts (092 FR-012). RefTagID is the Length tag.
            return 5;
        case error::wire_field_value_empty:
            // Reason 4: tag specified without a value (108 FR-001). RefTagID is
            // the tag.
            return 4;
        case error::wire_invalid_field_format:
            // Reason 6: incorrect data format for value (108 FR-002).
            return 6;
        default:
            // Reason 99 (Other): any error not named above, a fromAdmin veto's
            // error among them (108 FR-005, FR-006).
            return 99;
    }
}

}  // namespace fixpp::wire
