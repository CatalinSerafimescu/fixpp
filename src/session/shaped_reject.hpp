#pragma once
// SPDX-License-Identifier: AGPL-3.0-or-later
// src/session/shaped_reject.hpp — the session-internal Reject(35=3) encoder
// (108-inbound-refusal-reasons, research D1 "Where it lives", data-model E-2 and E-14).
// Private: not installed.
//
// The public build_reject and build_reject_with_text write SessionRejectReason(373) on every
// call, so they cannot write the shape contract C-1 asks for on a table that does not declare
// 373, or whose 373 enumeration does not define the reason. This encoder takes each optional
// field's presence from its caller (Session's shaping step) and otherwise writes the public
// builder's fields in the public builder's order; with every field present it writes the same
// bytes as build_reject_with_text.

#include <cstddef>
#include <fixpp/core/error.hpp>
#include <fixpp/session/seqnum.hpp>
#include <span>
#include <string_view>

namespace fixpp::session::detail {

// The fields of one Reject, as the shaping step decided them. RefTagID(371) is written when
// ref_tag_id > 0, RefMsgType(372) when ref_msg_type is not empty, SessionRejectReason(373) when
// with_reason (a negative reason renders as 0, as build_reject_with_text renders it), Text(58)
// when text is not empty. RefSeqNum(45) is always written.
struct shaped_reject_fields {
    int ref_tag_id = 0;
    std::string_view ref_msg_type;
    bool with_reason = true;
    int reason = 0;
    std::string_view text;
};

[[nodiscard]] fixpp::core::expected_t<std::span<std::byte>> build_shaped_reject(
    std::span<std::byte> out, seqnum_t seq, std::string_view sender_comp_id,
    std::string_view target_comp_id, seqnum_t ref_seq_num, shaped_reject_fields const& f,
    std::string_view begin_string, std::string_view sending_time) noexcept;

}  // namespace fixpp::session::detail
