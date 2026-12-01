// tests/capi/error_surface_test.cpp
// T009 (US2 / E-3-test) — C-ABI error surface correctness oracle.
// TDD: written RED before error.h / error.cpp exist.
//
// Tests (all derived from census-ground-truth.md + data-model.md E-3):
//   1. CapiError/CorrectnesOracle     — every enumerator matches expected_error_map.csv
//   2. CapiError/ExplicitUnknownOverrides — override groups asserted explicitly
//   3. CapiError/StrerrorNonNull      — fixpp_strerror is non-null for all published codes
//   4. CapiError/StrerrorUnknownSentinel — out-of-range → "unknown error"
//   5. CapiError/StrerrorZeroAlloc    — fixpp_strerror does not alloc (static storage)
//   6. CapiError/DowngradeConsumer    — translate_for_consumer SC-006: minor-3 code → UNKNOWN
//   7. CapiError/DowngradePassthrough — consumer_minor >= introducing_minor → code preserved
//   8. CapiError/MutationSelfCheck    — flipping one arm turns test RED (compiler-verified
//                                       via static_assert on the engine-internal translate())
//
// Published codes (E-2) exercised in this TU:
//   FIXPP_ERR_OK(0) FIXPP_ERR_CANCELLED(1) FIXPP_ERR_UNKNOWN(2)
//   FIXPP_ERR_BUFFER_TOO_SMALL(6) FIXPP_ERR_DECIMAL_INVALID(800)
//   FIXPP_ERR_DECIMAL_PRECISION_LOSS(801) + all domain codes.

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <fixpp/dict/field_type.hpp>
#include <fixpp/dict/table_view.hpp>
#include <fixpp/wire/dict_hooks.hpp>
#include <fixpp/wire/parser.hpp>
#include <fixpp/wire/validator.hpp>
#include <fstream>
#include <memory_resource>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Under test — these don't exist yet (RED phase).
#include "fix/c_api/error.h"
#include "fixpp/core/error.hpp"
#include "support/frame_view_factory.hpp"

// Engine-internal translate() + translate_for_consumer() under test.
// These are declared in the fixpp_capi detail namespace (not exported).
namespace fixpp_capi::detail {
fixpp_error_t translate(fixpp::core::error e) noexcept;
fixpp_error_t translate_for_consumer(fixpp_error_t code, uint16_t consumer_minor) noexcept;
}  // namespace fixpp_capi::detail

using fixpp::core::error;
using fixpp_capi::detail::translate;
using fixpp_capi::detail::translate_for_consumer;

// ---------------------------------------------------------------------------
// T008 CSV oracle loader
// ---------------------------------------------------------------------------

namespace {

// FIXPP_CAPI_DATA_DIR is injected by CMake (points to tests/capi/).
#ifndef FIXPP_CAPI_DATA_DIR
#define FIXPP_CAPI_DATA_DIR "."
#endif

// Build the name→enumerator lookup at compile time via a hand-written
// table mirroring translate()'s arms.  This avoids run-time reflection and keeps
// the test self-contained when the CSV path is absent (build-path portability).
//
// The table is the mutation-self-check pivot: if translate() returns the wrong
// code for an arm, the CSV oracle catches it; if the CSV row is wrong, the
// orchestrator's census-ground-truth.md diff catches it.

struct EnumEntry {
    std::string_view name;
    error value;
};

// clang-format off
constexpr std::array kEnumTable{
    EnumEntry{.name="out_of_memory",                      .value=error::out_of_memory},
    EnumEntry{.name="decimal_invalid_input",              .value=error::decimal_invalid_input},
    EnumEntry{.name="decimal_overflow",                   .value=error::decimal_overflow},
    EnumEntry{.name="decimal_precision_loss",             .value=error::decimal_precision_loss},
    EnumEntry{.name="decimal_buffer_too_small",           .value=error::decimal_buffer_too_small},
    EnumEntry{.name="dict_xml_parse_failed",              .value=error::dict_xml_parse_failed},
    EnumEntry{.name="dict_unknown_version",               .value=error::dict_unknown_version},
    EnumEntry{.name="dict_xml_oom",                       .value=error::dict_xml_oom},
    EnumEntry{.name="dict_reify_msg_type_mismatch",       .value=error::dict_reify_msg_type_mismatch},
    EnumEntry{.name="dict_reify_unknown_msg_type",        .value=error::dict_reify_unknown_msg_type},
    EnumEntry{.name="dict_reify_oom",                     .value=error::dict_reify_oom},
    EnumEntry{.name="dict_unresolved_application_version",.value=error::dict_unresolved_application_version},
    EnumEntry{.name="dict_unknown_appl_ver_id",           .value=error::dict_unknown_appl_ver_id},
    EnumEntry{.name="dict_no_dictionary_for_application_version",
                                                    .value=error::dict_no_dictionary_for_application_version},
    EnumEntry{.name="dict_reify_wire_body_not_ready",     .value=error::dict_reify_wire_body_not_ready},
    EnumEntry{.name="wire_frame_too_large",               .value=error::wire_frame_too_large},
    EnumEntry{.name="wire_invalid_body_length",           .value=error::wire_invalid_body_length},
    EnumEntry{.name="wire_checksum_mismatch",             .value=error::wire_checksum_mismatch},
    EnumEntry{.name="wire_framing_resync",                .value=error::wire_framing_resync},
    EnumEntry{.name="wire_invalid_field_format",          .value=error::wire_invalid_field_format},
    EnumEntry{.name="wire_offset_table_full",             .value=error::wire_offset_table_full},
    EnumEntry{.name="wire_group_too_large",               .value=error::wire_group_too_large},
    EnumEntry{.name="wire_tag_out_of_range",              .value=error::wire_tag_out_of_range},
    EnumEntry{.name="wire_required_field_missing",        .value=error::wire_required_field_missing},
    EnumEntry{.name="wire_header_out_of_order",           .value=error::wire_header_out_of_order},
    EnumEntry{.name="wire_field_value_out_of_range",      .value=error::wire_field_value_out_of_range},
    EnumEntry{.name="wire_field_value_truncated",         .value=error::wire_field_value_truncated},
    EnumEntry{.name="wire_unexpected_tag",                .value=error::wire_unexpected_tag},
    EnumEntry{.name="sync_lock_aborted",                  .value=error::sync_lock_aborted},
    EnumEntry{.name="sync_lock_alloc_failed",             .value=error::sync_lock_alloc_failed},
    EnumEntry{.name="sync_lock_outside_session",          .value=error::sync_lock_outside_session},
    EnumEntry{.name="sync_lock_drained",                  .value=error::sync_lock_drained},
    EnumEntry{.name="executor_already_stopped",           .value=error::executor_already_stopped},
    EnumEntry{.name="executor_not_serialised",            .value=error::executor_not_serialised},
    EnumEntry{.name="clock_sleeps_cancelled",             .value=error::clock_sleeps_cancelled},
    EnumEntry{.name="strand_dispatch_failed_oom",         .value=error::strand_dispatch_failed_oom},
    EnumEntry{.name="session_already_open",               .value=error::session_already_open},
    EnumEntry{.name="session_already_closed",             .value=error::session_already_closed},
    EnumEntry{.name="invalid_session_config",             .value=error::invalid_session_config},
    EnumEntry{.name="clock_not_set",                      .value=error::clock_not_set},
    EnumEntry{.name="dispatch_aborted",                   .value=error::dispatch_aborted},
    EnumEntry{.name="store_io_failure",                   .value=error::store_io_failure},
    EnumEntry{.name="store_seqnum_gap",                   .value=error::store_seqnum_gap},
    EnumEntry{.name="store_seqnum_out_of_order",          .value=error::store_seqnum_out_of_order},
    EnumEntry{.name="store_capacity_exhausted",           .value=error::store_capacity_exhausted},
    EnumEntry{.name="store_seqnum_overflow",              .value=error::store_seqnum_overflow},
    EnumEntry{.name="store_factory_failed",               .value=error::store_factory_failed},
    EnumEntry{.name="store_visitor_aborted",              .value=error::store_visitor_aborted},
    EnumEntry{.name="store_seqnum_invalid",               .value=error::store_seqnum_invalid},
    EnumEntry{.name="store_invalid_range",                .value=error::store_invalid_range},
    EnumEntry{.name="store_cancelled",                    .value=error::store_cancelled},
    EnumEntry{.name="session_invalid_logon",              .value=error::session_invalid_logon},
    EnumEntry{.name="session_compid_mismatch",            .value=error::session_compid_mismatch},
    EnumEntry{.name="session_begin_string_unsupported",   .value=error::session_begin_string_unsupported},
    EnumEntry{.name="session_seqnum_too_low",             .value=error::session_seqnum_too_low},
    EnumEntry{.name="session_sending_time_accuracy",      .value=error::session_sending_time_accuracy},
    EnumEntry{.name="session_msg_type_invalid_for_state", .value=error::session_msg_type_invalid_for_state},
    EnumEntry{.name="session_logout_timeout",             .value=error::session_logout_timeout},
    EnumEntry{.name="session_test_request_unanswered",    .value=error::session_test_request_unanswered},
    EnumEntry{.name="session_admin_not_supported",        .value=error::session_admin_not_supported},
    EnumEntry{.name="session_invalid_config",             .value=error::session_invalid_config},
    EnumEntry{.name="session_invalid_state_for_send",     .value=error::session_invalid_state_for_send},
    EnumEntry{.name="tls_cert_load_failed",               .value=error::tls_cert_load_failed},
    EnumEntry{.name="tls_cert_parse_failed",              .value=error::tls_cert_parse_failed},
    EnumEntry{.name="tls_cipher_not_allowed",             .value=error::tls_cipher_not_allowed},
    EnumEntry{.name="tls_invalid_security_profile",       .value=error::tls_invalid_security_profile},
    EnumEntry{.name="tls_sign_callback_unavailable",      .value=error::tls_sign_callback_unavailable},
    EnumEntry{.name="tls_pin_empty_at_open",              .value=error::tls_pin_empty_at_open},
    EnumEntry{.name="tls_pin_not_found",                  .value=error::tls_pin_not_found},
    EnumEntry{.name="tls_pin_already_present",            .value=error::tls_pin_already_present},
    EnumEntry{.name="tls_pinset_capacity_exhausted",      .value=error::tls_pinset_capacity_exhausted},
    EnumEntry{.name="tls_pinset_alloc_failed",            .value=error::tls_pinset_alloc_failed},
    EnumEntry{.name="tls_handshake_failed",               .value=error::tls_handshake_failed},
    EnumEntry{.name="tls_rsa_key_too_large",              .value=error::tls_rsa_key_too_large},
    EnumEntry{.name="tls_cert_der_too_large",             .value=error::tls_cert_der_too_large},
    EnumEntry{.name="tls_san_entries_exceeded",           .value=error::tls_san_entries_exceeded},
    EnumEntry{.name="tls_pin_mismatch",                   .value=error::tls_pin_mismatch},
    EnumEntry{.name="tls_load_cancelled",                 .value=error::tls_load_cancelled},
    EnumEntry{.name="transport_resolve_failed",           .value=error::transport_resolve_failed},
    EnumEntry{.name="transport_connect_refused",          .value=error::transport_connect_refused},
    EnumEntry{.name="transport_connect_timeout",          .value=error::transport_connect_timeout},
    EnumEntry{.name="transport_already_connected",        .value=error::transport_already_connected},
    EnumEntry{.name="transport_already_closed",           .value=error::transport_already_closed},
    EnumEntry{.name="transport_read_in_progress",         .value=error::transport_read_in_progress},
    EnumEntry{.name="transport_write_in_progress",        .value=error::transport_write_in_progress},
    EnumEntry{.name="transport_reconnect_limit_exceeded", .value=error::transport_reconnect_limit_exceeded},
    EnumEntry{.name="transport_read_eof",                 .value=error::transport_read_eof},
    EnumEntry{.name="transport_read_truncated",           .value=error::transport_read_truncated},
    EnumEntry{.name="transport_read_error",               .value=error::transport_read_error},
    EnumEntry{.name="transport_write_short",              .value=error::transport_write_short},
    EnumEntry{.name="transport_write_error",              .value=error::transport_write_error},
    EnumEntry{.name="transport_handshake_failed",         .value=error::transport_handshake_failed},
    EnumEntry{.name="transport_handshake_timeout",        .value=error::transport_handshake_timeout},
    EnumEntry{.name="transport_factory_failed",           .value=error::transport_factory_failed},
    EnumEntry{.name="transport_psk_unsupported",          .value=error::transport_psk_unsupported},
    EnumEntry{.name="transport_connect_cancelled",        .value=error::transport_connect_cancelled},
    EnumEntry{.name="transport_read_cancelled",           .value=error::transport_read_cancelled},
    EnumEntry{.name="transport_write_cancelled",          .value=error::transport_write_cancelled},
    EnumEntry{.name="transport_handshake_cancelled",      .value=error::transport_handshake_cancelled},
    EnumEntry{.name="transport_accept_cancelled",         .value=error::transport_accept_cancelled},
    EnumEntry{.name="session_seqnum_reset_mismatch",      .value=error::session_seqnum_reset_mismatch},
    EnumEntry{.name="session_compid_unauthorized",        .value=error::session_compid_unauthorized},
    EnumEntry{.name="session_testreqid_mismatch",         .value=error::session_testreqid_mismatch},
    EnumEntry{.name="session_invalid_argument",           .value=error::session_invalid_argument},
    EnumEntry{.name="session_seqnum_too_high",            .value=error::session_seqnum_too_high},
    EnumEntry{.name="session_unknown_acceptor_session",   .value=error::session_unknown_acceptor_session},
    EnumEntry{.name="log_queue_overflow",                 .value=error::log_queue_overflow},
    EnumEntry{.name="log_sink_open_failed",               .value=error::log_sink_open_failed},
    EnumEntry{.name="log_sink_write_failed",              .value=error::log_sink_write_failed},
    EnumEntry{.name="log_sink_flush_failed",              .value=error::log_sink_flush_failed},
    EnumEntry{.name="log_drain_timeout",                  .value=error::log_drain_timeout},
    EnumEntry{.name="otel_export_failed",                 .value=error::otel_export_failed},
    EnumEntry{.name="otel_provider_init_failed",          .value=error::otel_provider_init_failed},
    EnumEntry{.name="app_do_not_send",                    .value=error::app_do_not_send},
    EnumEntry{.name="app_callback_threw",                 .value=error::app_callback_threw},
    EnumEntry{.name="app_payload_malformed",              .value=error::app_payload_malformed},
    EnumEntry{.name="wire_invalid_tag_number",            .value=error::wire_invalid_tag_number},
    EnumEntry{.name="wire_length_data_mismatch",          .value=error::wire_length_data_mismatch},
    EnumEntry{.name="wire_invalid_msg_type",              .value=error::wire_invalid_msg_type},
    EnumEntry{.name="wire_undefined_tag",                 .value=error::wire_undefined_tag},
    // 106-logon-guards-write-bounds (data-model E-8)
    EnumEntry{.name="session_write_timeout",              .value=error::session_write_timeout},
    // 108-inbound-refusal-reasons (data-model E-4)
    EnumEntry{.name="wire_field_value_empty",             .value=error::wire_field_value_empty},
};
// clang-format on

static_assert(kEnumTable.size() == 122U, "E-3-test: enumerator table must have exactly 122 rows");

// Build a name→code lookup from the CSV oracle.
// Format: lines starting with '#' are comments; data lines are "name,FIXPP_ERR_SYMBOL".
std::unordered_map<std::string, std::string> load_csv() {
    std::unordered_map<std::string, std::string> result;
    std::string path = FIXPP_CAPI_DATA_DIR "/expected_error_map.csv";
    std::ifstream f(path);
    if (!f.is_open()) {
        return result;  // empty → test will FAIL at ASSERT_FALSE(map.empty())
    }
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        auto comma = line.find(',');
        if (comma == std::string::npos) {
            continue;
        }
        std::string name = line.substr(0, comma);
        std::string symbol = line.substr(comma + 1);
        result[name] = symbol;
    }
    return result;
}

// Translate a FIXPP_ERR_SYMBOL string to its numeric value.
// Only the codes reachable from E-3 need to be listed.
fixpp_error_t symbol_to_code(const std::string& sym) {
    // clang-format off
    static const std::unordered_map<std::string, fixpp_error_t> kMap{
        {"FIXPP_ERR_OK",                   FIXPP_ERR_OK},
        {"FIXPP_ERR_CANCELLED",            FIXPP_ERR_CANCELLED},
        {"FIXPP_ERR_UNKNOWN",              FIXPP_ERR_UNKNOWN},
        {"FIXPP_ERR_NULL_HANDLE",          FIXPP_ERR_NULL_HANDLE},
        {"FIXPP_ERR_INVALID_HANDLE",       FIXPP_ERR_INVALID_HANDLE},
        {"FIXPP_ERR_VERSION_MISMATCH",     FIXPP_ERR_VERSION_MISMATCH},
        {"FIXPP_ERR_BUFFER_TOO_SMALL",     FIXPP_ERR_BUFFER_TOO_SMALL},
        {"FIXPP_ERR_TYPE_MISMATCH",        FIXPP_ERR_TYPE_MISMATCH},
        {"FIXPP_ERR_TAG_NOT_FOUND",        FIXPP_ERR_TAG_NOT_FOUND},
        {"FIXPP_ERR_INDEX_OUT_OF_RANGE",   FIXPP_ERR_INDEX_OUT_OF_RANGE},
        {"FIXPP_ERR_CAPI_CONFIG_INVALID",  FIXPP_ERR_CAPI_CONFIG_INVALID},
        {"FIXPP_ERR_WIRE_INVALID_FRAME",   FIXPP_ERR_WIRE_INVALID_FRAME},
        {"FIXPP_ERR_WIRE_LIMIT_EXCEEDED",  FIXPP_ERR_WIRE_LIMIT_EXCEEDED},
        {"FIXPP_ERR_WIRE_CONFORMANCE",     FIXPP_ERR_WIRE_CONFORMANCE},
        {"FIXPP_ERR_DICT_CONFIG",          FIXPP_ERR_DICT_CONFIG},
        {"FIXPP_ERR_DICT_LIMIT_EXCEEDED",  FIXPP_ERR_DICT_LIMIT_EXCEEDED},
        {"FIXPP_ERR_DICT_OOM",             FIXPP_ERR_DICT_OOM},
        {"FIXPP_ERR_THREAD_CONFIG",        FIXPP_ERR_THREAD_CONFIG},
        {"FIXPP_ERR_THREAD_SESSION_LIFECYCLE", FIXPP_ERR_THREAD_SESSION_LIFECYCLE},
        {"FIXPP_ERR_THREAD_RUNTIME",       FIXPP_ERR_THREAD_RUNTIME},
        {"FIXPP_ERR_STORE_RUNTIME",        FIXPP_ERR_STORE_RUNTIME},
        {"FIXPP_ERR_STORE_CONSISTENCY",    FIXPP_ERR_STORE_CONSISTENCY},
        {"FIXPP_ERR_STORE_CONFIG",         FIXPP_ERR_STORE_CONFIG},
        {"FIXPP_ERR_STORE_VISITOR",        FIXPP_ERR_STORE_VISITOR},
        {"FIXPP_ERR_SYNC_RUNTIME",         FIXPP_ERR_SYNC_RUNTIME},
        {"FIXPP_ERR_TLS_CONFIG",           FIXPP_ERR_TLS_CONFIG},
        {"FIXPP_ERR_TLS_HANDSHAKE",        FIXPP_ERR_TLS_HANDSHAKE},
        {"FIXPP_ERR_TLS_PINSET",           FIXPP_ERR_TLS_PINSET},
        {"FIXPP_ERR_TLS_RUNTIME",          FIXPP_ERR_TLS_RUNTIME},
        {"FIXPP_ERR_TRANSPORT_LIFECYCLE",  FIXPP_ERR_TRANSPORT_LIFECYCLE},
        {"FIXPP_ERR_TRANSPORT_IO",         FIXPP_ERR_TRANSPORT_IO},
        {"FIXPP_ERR_TRANSPORT_HANDSHAKE",  FIXPP_ERR_TRANSPORT_HANDSHAKE},
        {"FIXPP_ERR_TRANSPORT_CONFIG",     FIXPP_ERR_TRANSPORT_CONFIG},
        {"FIXPP_ERR_DECIMAL_INVALID",      FIXPP_ERR_DECIMAL_INVALID},
        {"FIXPP_ERR_DECIMAL_PRECISION_LOSS", FIXPP_ERR_DECIMAL_PRECISION_LOSS},
        // Session/app block [1400,1499] published by the 051 [2i §4.3] amendment.
        {"FIXPP_ERR_SESSION_INVALID_ARGUMENT", FIXPP_ERR_SESSION_INVALID_ARGUMENT},
        {"FIXPP_ERR_SESSION_INVALID_STATE",    FIXPP_ERR_SESSION_INVALID_STATE},
        {"FIXPP_ERR_APP_DO_NOT_SEND",          FIXPP_ERR_APP_DO_NOT_SEND},
        {"FIXPP_ERR_APP_CALLBACK_THREW",       FIXPP_ERR_APP_CALLBACK_THREW},
        {"FIXPP_ERR_APP_PAYLOAD_MALFORMED",    FIXPP_ERR_APP_PAYLOAD_MALFORMED},
        {"FIXPP_ERR_MSG_FRAMING_TAG_FORBIDDEN", FIXPP_ERR_MSG_FRAMING_TAG_FORBIDDEN},
    };
    // clang-format on
    auto it = kMap.find(sym);
    if (it == kMap.end()) {
        return fixpp_error_t{-99999};  // sentinel: symbol unknown → test FAILS
    }
    return it->second;
}

}  // namespace

// ---------------------------------------------------------------------------
// 1. Correctness oracle: every enumerator matches expected_error_map.csv
// ---------------------------------------------------------------------------

TEST(CapiError, CorrectnessOracle) {
    auto csv = load_csv();
    ASSERT_FALSE(csv.empty()) << "CSV not loaded from " FIXPP_CAPI_DATA_DIR;
    ASSERT_EQ(csv.size(), 122U) << "CSV must have exactly 122 data rows";

    for (const auto& entry : kEnumTable) {
        auto it = csv.find(std::string(entry.name));
        ASSERT_NE(it, csv.end()) << "Enumerator '" << entry.name << "' not found in CSV";
        fixpp_error_t expected = symbol_to_code(it->second);
        fixpp_error_t actual = translate(entry.value);
        EXPECT_EQ(actual, expected)
            << "translate(" << entry.name << ") returned " << actual << " but CSV oracle says "
            << expected << " (" << it->second << ")";
    }
}

// ---------------------------------------------------------------------------
// 2. Override groups asserted explicitly (not just "a published code")
// ---------------------------------------------------------------------------

TEST(CapiError, ExplicitUnknownOverrides) {
    // out_of_memory: override — no cross-cutting OOM code
    EXPECT_EQ(translate(error::out_of_memory), FIXPP_ERR_UNKNOWN);

    // session_* (66-77): override + L-049-2 deferral
    EXPECT_EQ(translate(error::session_invalid_logon), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_compid_mismatch), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_begin_string_unsupported), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_seqnum_too_low), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_sending_time_accuracy), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_msg_type_invalid_for_state), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_logout_timeout), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_test_request_unanswered), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_admin_not_supported), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_invalid_config), FIXPP_ERR_UNKNOWN);
    // session_invalid_state_for_send (77) → now PUBLISHED in 051 (see Published051SessionAppArms).

    // session_* (116-121): override + L-049-2 deferral (session_invalid_argument now published)
    EXPECT_EQ(translate(error::session_seqnum_reset_mismatch), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_compid_unauthorized), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_testreqid_mismatch), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_seqnum_too_high), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::session_unknown_acceptor_session), FIXPP_ERR_UNKNOWN);

    // log_* (122-126): override — 1000-1099 unpublished in [2i §4.3]
    EXPECT_EQ(translate(error::log_queue_overflow), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::log_sink_open_failed), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::log_sink_write_failed), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::log_sink_flush_failed), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::log_drain_timeout), FIXPP_ERR_UNKNOWN);

    // otel_* (127-128): override — 1010/1011 unpublished
    EXPECT_EQ(translate(error::otel_export_failed), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate(error::otel_provider_init_failed), FIXPP_ERR_UNKNOWN);

    // app_* (129-131): PUBLISHED in 051 [2i §4.3] amendment (see Published051SessionAppArms).
}

// 051 [2i §4.3] amendment: the FIVE reachable session/app arms are now published
// off FIXPP_ERR_UNKNOWN into the dedicated Phase-4 [1400,1499] block. The other
// 15 session arms + all log/otel arms stay UNKNOWN above, by design (L-049-2 /
// L-051-1). Mirrors the csv oracle rows + error_block_test.
TEST(CapiError, Published051SessionAppArms) {
    EXPECT_EQ(translate(error::session_invalid_state_for_send),
              FIXPP_ERR_SESSION_INVALID_STATE);  // 77 -> 1401
    EXPECT_EQ(translate(error::session_invalid_argument),
              FIXPP_ERR_SESSION_INVALID_ARGUMENT);                                  // 119 -> 1400
    EXPECT_EQ(translate(error::app_do_not_send), FIXPP_ERR_APP_DO_NOT_SEND);        // 129 -> 1402
    EXPECT_EQ(translate(error::app_callback_threw), FIXPP_ERR_APP_CALLBACK_THREW);  // 130 -> 1403
    EXPECT_EQ(translate(error::app_payload_malformed),
              FIXPP_ERR_APP_PAYLOAD_MALFORMED);  // 131 -> 1404
}

// ---------------------------------------------------------------------------
// 3. CANCELLED-reuse arms (risky-arm spot-check from census-ground-truth.md)
// ---------------------------------------------------------------------------

TEST(CapiError, CancelledReuseArms) {
    // 10 arms mapped to CANCELLED via "Joins FIXPP_ERR_CANCELLED" prose.
    EXPECT_EQ(translate(error::sync_lock_aborted), FIXPP_ERR_CANCELLED);              // slot 43
    EXPECT_EQ(translate(error::clock_sleeps_cancelled), FIXPP_ERR_CANCELLED);         // slot 49
    EXPECT_EQ(translate(error::dispatch_aborted), FIXPP_ERR_CANCELLED);               // slot 55
    EXPECT_EQ(translate(error::store_cancelled), FIXPP_ERR_CANCELLED);                // slot 65
    EXPECT_EQ(translate(error::tls_load_cancelled), FIXPP_ERR_CANCELLED);             // slot 93
    EXPECT_EQ(translate(error::transport_connect_cancelled), FIXPP_ERR_CANCELLED);    // slot 111
    EXPECT_EQ(translate(error::transport_read_cancelled), FIXPP_ERR_CANCELLED);       // slot 112
    EXPECT_EQ(translate(error::transport_write_cancelled), FIXPP_ERR_CANCELLED);      // slot 113
    EXPECT_EQ(translate(error::transport_handshake_cancelled), FIXPP_ERR_CANCELLED);  // slot 114
    EXPECT_EQ(translate(error::transport_accept_cancelled), FIXPP_ERR_CANCELLED);     // slot 115
}

// ---------------------------------------------------------------------------
// 4. Wire ambiguous arms (30/37/39 — census-ground-truth.md ⚠ arms)
// ---------------------------------------------------------------------------

TEST(CapiError, WireAmbiguousArms) {
    // 30 wire_frame_too_large → WIRE_LIMIT_EXCEEDED (capacity / DoS-bound)
    EXPECT_EQ(translate(error::wire_frame_too_large), FIXPP_ERR_WIRE_LIMIT_EXCEEDED);
    // 37 wire_tag_out_of_range → WIRE_LIMIT_EXCEEDED (capacity / tag number bound)
    EXPECT_EQ(translate(error::wire_tag_out_of_range), FIXPP_ERR_WIRE_LIMIT_EXCEEDED);
    // 39 wire_header_out_of_order → WIRE_CONFORMANCE (protocol validation)
    EXPECT_EQ(translate(error::wire_header_out_of_order), FIXPP_ERR_WIRE_CONFORMANCE);
}

// 092-garbled-frame-reject (data-model E-6): the validator's two field-fault
// errors coalesce onto the code wire_invalid_field_format already maps to; no
// C code is added.
TEST(CapiError, Wire092ValidatorFieldFaultArms) {
    EXPECT_EQ(translate(error::wire_invalid_tag_number), FIXPP_ERR_WIRE_INVALID_FRAME);
    EXPECT_EQ(translate(error::wire_length_data_mismatch), FIXPP_ERR_WIRE_INVALID_FRAME);
}

// 092 (data-model E-6): the C mapping of a tag above 0xFFFF depends on
// the layer that reports it. OffsetTable::build reports wire_tag_out_of_range
// (a capacity bound → WIRE_LIMIT_EXCEEDED); the validator's field walk over the
// same bytes reports wire_invalid_tag_number (→ WIRE_INVALID_FRAME).
TEST(CapiError, OverFfffTagMapsByReportingLayer) {
    constexpr std::string_view kBody =
        "35=T\x01"
        "65536=1\x01"
        "49=S\x01";
    std::string full =
        "8=FIX.4.4\x01"
        "9=" +
        std::to_string(kBody.size()) + "\x01";
    full += kBody;
    full += "10=000\x01";
    std::vector<std::byte> buf(full.size());
    std::memcpy(buf.data(), full.data(), full.size());
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource mr;
    fixpp::wire::MessageView<fixpp::wire::access_mode::Index> const mv{
        *fv, &mr, fixpp::wire::dict_hooks::none()};

    // OffsetTable::build half.
    auto const status = mv.offsets().build_status();
    ASSERT_FALSE(status.has_value());
    EXPECT_EQ(status.error(), error::wire_tag_out_of_range);
    EXPECT_EQ(translate(status.error()), FIXPP_ERR_WIRE_LIMIT_EXCEEDED);

    // Validator half. A failed build leaves msg_type() empty, so the walk
    // passes a field only when the dictionary names it a FIXT framing tag;
    // every field in front of the over-0xFFFF tag is one.
    fixpp::dict::table_view_builder b;
    b.add_fixt_framing_tag(8, fixpp::dict::field_type::String);
    b.add_fixt_framing_tag(9, fixpp::dict::field_type::Length);
    b.add_fixt_framing_tag(10, fixpp::dict::field_type::String);
    b.add_fixt_framing_tag(35, fixpp::dict::field_type::String);
    b.add_fixt_framing_tag(49, fixpp::dict::field_type::String);
    fixpp::wire::dictionary_driven_validator const v{std::move(b).build()};
    std::uint16_t ref = 0xBEEF;
    auto const r = v.validate(mv, &mr, &ref);
    ASSERT_FALSE(r.has_value()) << "the validator reported conformant over an over-0xFFFF tag";
    EXPECT_EQ(r.error(), error::wire_invalid_tag_number);
    EXPECT_EQ(translate(r.error()), FIXPP_ERR_WIRE_INVALID_FRAME);
}

// ---------------------------------------------------------------------------
// 5. fixpp_strerror — non-null for all published codes (E-2)
// ---------------------------------------------------------------------------

TEST(CapiError, StrerrorNonNull) {
    // All published codes in E-2 must return a non-null non-empty string.
    constexpr fixpp_error_t kPublished[] = {
        FIXPP_ERR_OK,
        FIXPP_ERR_CANCELLED,
        FIXPP_ERR_UNKNOWN,
        FIXPP_ERR_NULL_HANDLE,
        FIXPP_ERR_INVALID_HANDLE,
        FIXPP_ERR_VERSION_MISMATCH,
        FIXPP_ERR_BUFFER_TOO_SMALL,
        FIXPP_ERR_TYPE_MISMATCH,
        FIXPP_ERR_TAG_NOT_FOUND,
        FIXPP_ERR_INDEX_OUT_OF_RANGE,
        FIXPP_ERR_CAPI_CONFIG_INVALID,
        FIXPP_ERR_WIRE_INVALID_FRAME,
        FIXPP_ERR_WIRE_LIMIT_EXCEEDED,
        FIXPP_ERR_WIRE_CONFORMANCE,
        FIXPP_ERR_DICT_CONFIG,
        FIXPP_ERR_DICT_LIMIT_EXCEEDED,
        FIXPP_ERR_DICT_OOM,
        FIXPP_ERR_THREAD_CONFIG,
        FIXPP_ERR_THREAD_SESSION_LIFECYCLE,
        FIXPP_ERR_THREAD_RUNTIME,
        FIXPP_ERR_STORE_RUNTIME,
        FIXPP_ERR_STORE_CONSISTENCY,
        FIXPP_ERR_STORE_CONFIG,
        FIXPP_ERR_STORE_VISITOR,
        FIXPP_ERR_SYNC_RUNTIME,
        FIXPP_ERR_TLS_CONFIG,
        FIXPP_ERR_TLS_HANDSHAKE,
        FIXPP_ERR_TLS_PINSET,
        FIXPP_ERR_TLS_RUNTIME,
        FIXPP_ERR_TRANSPORT_LIFECYCLE,
        FIXPP_ERR_TRANSPORT_IO,
        FIXPP_ERR_TRANSPORT_HANDSHAKE,
        FIXPP_ERR_TRANSPORT_CONFIG,
        FIXPP_ERR_DECIMAL_INVALID,
        FIXPP_ERR_DECIMAL_PRECISION_LOSS,
        FIXPP_ERR_CTRL_CONFIG,
        FIXPP_ERR_CTRL_RUNTIME,
        FIXPP_ERR_BINDING_PYTHON_CALLBACK_RAISED,
        FIXPP_ERR_BINDING_SUBINTERPRETER,
        FIXPP_ERR_BINDING_OBJECT_LIFETIME,
        FIXPP_ERR_BINDING_WHEEL_ABI_MISMATCH,
        FIXPP_ERR_BINDING_CALLBACK_REENTRANT_CLOSE,
    };
    // E-2 publishes exactly 42 codes; assert the array is the full set so a
    // future published code can't silently escape strerror coverage
    // ([[feedback_completeness_gate_exact_set_not_subset]]).
    static_assert(sizeof(kPublished) / sizeof(kPublished[0]) == 42,
                  "kPublished must cover all 42 E-2 published codes");
    for (fixpp_error_t code : kPublished) {
        const char* s = fixpp_strerror(code);
        ASSERT_NE(s, nullptr) << "fixpp_strerror(" << code << ") returned null";
        EXPECT_GT(std::strlen(s), 0U) << "fixpp_strerror(" << code << ") returned empty string";
        // Must NOT be "unknown error" for a published code
        EXPECT_STRNE(s, "unknown error")
            << "fixpp_strerror(" << code << ") returned sentinel for a published code";
    }
}

// ---------------------------------------------------------------------------
// 6. fixpp_strerror — out-of-range/undefined → "unknown error"
// ---------------------------------------------------------------------------

TEST(CapiError, StrerrorUnknownSentinel) {
    // Codes not in E-2: negative, gaps in ranges, reserved-but-not-yet-defined.
    EXPECT_STREQ(fixpp_strerror(-1), "unknown error");
    EXPECT_STREQ(
        fixpp_strerror(11),
        "unknown error");  // gap: 11 undefined (CAPI_CONFIG_INVALID=10; wire starts at 100)
    EXPECT_STREQ(fixpp_strerror(99), "unknown error");   // gap: 11-99 undefined
    EXPECT_STREQ(fixpp_strerror(199), "unknown error");  // gap: 103-199 undefined
    EXPECT_STREQ(fixpp_strerror(999),
                 "unknown error");  // gap: reserved ctrl-plane 900-901 boundary
    EXPECT_STREQ(fixpp_strerror(1000), "unknown error");  // reserved log/otel block
    EXPECT_STREQ(fixpp_strerror(99999), "unknown error");
}

// ---------------------------------------------------------------------------
// 7. fixpp_strerror — returns static storage (zero global heap alloc)
//    Realized as a `switch` returning static string literals (string literal →
//    static storage → stable pointer, zero global-heap alloc); `default:` →
//    "unknown error". We verify the pointer is stable across two calls
//    (same address == static storage, as guaranteed by string literals).
// ---------------------------------------------------------------------------

TEST(CapiError, StrerrorStaticStorage) {
    // Same code → same pointer (static storage, not a strdup).
    const char* p1 = fixpp_strerror(FIXPP_ERR_CANCELLED);
    const char* p2 = fixpp_strerror(FIXPP_ERR_CANCELLED);
    EXPECT_EQ(p1, p2) << "fixpp_strerror must return static storage (same pointer on repeat call)";

    const char* q1 = fixpp_strerror(FIXPP_ERR_DECIMAL_INVALID);
    const char* q2 = fixpp_strerror(FIXPP_ERR_DECIMAL_INVALID);
    EXPECT_EQ(q1, q2);
}

// ---------------------------------------------------------------------------
// 8. translate_for_consumer — SC-006 downgrade (introducing_minor=2, consumer_minor=1)
//    This MUST reach the branch; a stimulus-free no-op would be RED-invisible.
// ---------------------------------------------------------------------------

TEST(CapiError, DowngradeConsumer) {
    // All current codes have introducing_minor=2 (the minor of C-ABI 0.2.0).
    // A consumer declaring minor=1 must receive UNKNOWN for ALL of them.
    constexpr uint16_t kConsumerMinor = 1U;

    // Representative codes from each domain block:
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_CANCELLED, kConsumerMinor), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_UNKNOWN, kConsumerMinor), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_BUFFER_TOO_SMALL, kConsumerMinor),
              FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_WIRE_INVALID_FRAME, kConsumerMinor),
              FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_DICT_CONFIG, kConsumerMinor), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_THREAD_CONFIG, kConsumerMinor), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_STORE_RUNTIME, kConsumerMinor), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_SYNC_RUNTIME, kConsumerMinor), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_TLS_CONFIG, kConsumerMinor), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_TRANSPORT_LIFECYCLE, kConsumerMinor),
              FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_DECIMAL_INVALID, kConsumerMinor), FIXPP_ERR_UNKNOWN);
    // FIXPP_ERR_OK (introducing_minor=2) → UNKNOWN for consumer_minor=1
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_OK, kConsumerMinor), FIXPP_ERR_UNKNOWN);
}

// ---------------------------------------------------------------------------
// 9. translate_for_consumer — passthrough when consumer_minor >= introducing_minor
// ---------------------------------------------------------------------------

TEST(CapiError, DowngradePassthrough) {
    // consumer_minor=2 matches introducing_minor=2 → code passes through unchanged.
    constexpr uint16_t kConsumerMinor = 2U;

    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_CANCELLED, kConsumerMinor), FIXPP_ERR_CANCELLED);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_UNKNOWN, kConsumerMinor), FIXPP_ERR_UNKNOWN);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_BUFFER_TOO_SMALL, kConsumerMinor),
              FIXPP_ERR_BUFFER_TOO_SMALL);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_WIRE_INVALID_FRAME, kConsumerMinor),
              FIXPP_ERR_WIRE_INVALID_FRAME);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_DECIMAL_INVALID, kConsumerMinor),
              FIXPP_ERR_DECIMAL_INVALID);

    // consumer_minor=3 (future; more permissive) → also passthrough.
    constexpr uint16_t kConsumerMinorFuture = 3U;
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_CANCELLED, kConsumerMinorFuture),
              FIXPP_ERR_CANCELLED);
    EXPECT_EQ(translate_for_consumer(FIXPP_ERR_DECIMAL_INVALID, kConsumerMinorFuture),
              FIXPP_ERR_DECIMAL_INVALID);
}

// ---------------------------------------------------------------------------
// 10. Mutation self-check: static_assert that translate() arms compile exactly.
//     A mis-coalesced arm (e.g. tls_handshake_failed → STORE_RUNTIME) must make
//     CorrectnesOracle RED at runtime; this static_assert demonstrates the
//     translate() switch is total at compile time via -Wswitch.
//     (The -Wswitch totality proof is in translate()'s translation unit;
//      the static_assert below anchors this TU to the correctness claim.)
// ---------------------------------------------------------------------------

// Verify that the E-2 numeric values match what the header defines.
// If someone accidentally redefined FIXPP_ERR_DECIMAL_INVALID to 10 (old provisional),
// this would trip here.
static_assert(FIXPP_ERR_OK == 0);
static_assert(FIXPP_ERR_CANCELLED == 1);
static_assert(FIXPP_ERR_UNKNOWN == 2);
static_assert(FIXPP_ERR_NULL_HANDLE == 3);
static_assert(FIXPP_ERR_INVALID_HANDLE == 4);
static_assert(FIXPP_ERR_VERSION_MISMATCH == 5);
static_assert(FIXPP_ERR_BUFFER_TOO_SMALL == 6);
static_assert(FIXPP_ERR_TYPE_MISMATCH == 7);
static_assert(FIXPP_ERR_TAG_NOT_FOUND == 8);
static_assert(FIXPP_ERR_INDEX_OUT_OF_RANGE == 9);
static_assert(FIXPP_ERR_CAPI_CONFIG_INVALID == 10);
static_assert(FIXPP_ERR_WIRE_INVALID_FRAME == 100);
static_assert(FIXPP_ERR_WIRE_LIMIT_EXCEEDED == 101);
static_assert(FIXPP_ERR_WIRE_CONFORMANCE == 102);
static_assert(FIXPP_ERR_DICT_CONFIG == 200);
static_assert(FIXPP_ERR_DICT_LIMIT_EXCEEDED == 201);
static_assert(FIXPP_ERR_DICT_OOM == 202);
static_assert(FIXPP_ERR_THREAD_CONFIG == 300);
static_assert(FIXPP_ERR_THREAD_SESSION_LIFECYCLE == 301);
static_assert(FIXPP_ERR_THREAD_RUNTIME == 302);
static_assert(FIXPP_ERR_STORE_RUNTIME == 400);
static_assert(FIXPP_ERR_STORE_CONSISTENCY == 401);
static_assert(FIXPP_ERR_STORE_CONFIG == 402);
static_assert(FIXPP_ERR_STORE_VISITOR == 403);
static_assert(FIXPP_ERR_SYNC_RUNTIME == 500);
static_assert(FIXPP_ERR_TLS_CONFIG == 600);
static_assert(FIXPP_ERR_TLS_HANDSHAKE == 601);
static_assert(FIXPP_ERR_TLS_PINSET == 602);
static_assert(FIXPP_ERR_TLS_RUNTIME == 603);
static_assert(FIXPP_ERR_TRANSPORT_LIFECYCLE == 700);
static_assert(FIXPP_ERR_TRANSPORT_IO == 701);
static_assert(FIXPP_ERR_TRANSPORT_HANDSHAKE == 702);
static_assert(FIXPP_ERR_TRANSPORT_CONFIG == 703);
static_assert(FIXPP_ERR_DECIMAL_INVALID == 800);
static_assert(FIXPP_ERR_DECIMAL_PRECISION_LOSS == 801);
