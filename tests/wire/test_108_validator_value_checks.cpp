// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/wire/test_108_validator_value_checks.cpp — 108-inbound-refusal-reasons' validator cells
// (suite ValueChecks108, in wire_dict_tests, which carries label 108). Registered by tasks.md T008
// as a compiling stub; each cell task appends its cells here.
//
// CONDITION this file keeps, checked by reading: a cell that names a production symbol 108 adds
// says so in its task, and every other cell compiles on the base for its RED reading.

#include <gtest/gtest.h>

#include <fixpp/core/error.hpp>
#include <fixpp/wire/reject_reason_map.hpp>

// [RED-first] tasks.md T022 (contract C-9 row 17; FR-006): the reason map names an
// incorrect format 6, and an error it does not name 99, never 3. wire_field_value_truncated is
// still 6 (C-2.4's precision-loss edge, which the validator cannot reach with the configured
// decimal type, so the map is its witness).
TEST(ValueChecks108, ReasonMap_FormatIs6_Default99) {
    using fixpp::core::error;
    using fixpp::wire::wire_error_to_session_reject_reason;
    EXPECT_EQ(wire_error_to_session_reject_reason(error::wire_invalid_field_format), 6);
    EXPECT_EQ(wire_error_to_session_reject_reason(error::wire_field_value_truncated), 6);
    // Errors the map does not name: a store fault and an application's own veto.
    EXPECT_EQ(wire_error_to_session_reject_reason(error::store_io_failure), 99);
    EXPECT_EQ(wire_error_to_session_reject_reason(error::app_do_not_send), 99);
    // The slot tasks.md T026 adds (data-model E-4): an empty value is 4.
    EXPECT_EQ(wire_error_to_session_reject_reason(error::wire_field_value_empty), 4);
}
