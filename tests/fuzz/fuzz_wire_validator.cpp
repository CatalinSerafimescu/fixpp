// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/fuzz/fuzz_wire_validator.cpp
//
// T026 — Seam #11 extension — libFuzzer harness for dictionary_driven_validator.
//
// 041-validation-gate-wiring ends the feature-004 "US4 PAUSED" deferral.
// Feeds arbitrary bytes → frame factory → Parser<Index>::parse → on a
// successfully parsed MessageView, runs dictionary_driven_validator::validate().
//
// Invariants asserted by this harness:
//   - No crash/OOB (ASan catches any out-of-bounds read/write).
//   - No UB (UBSan catches signed overflow, misalignment, null deref, etc.).
//   - No exception escapes the noexcept validate() boundary (libFuzzer would
//     catch any std::terminate() call).
//   - Every rejection returned by validate() is a defined wire_* error slot —
//     never a raw decimal_* error. This directly witnesses the T009a remap:
//     hostile Float-field bytes must emerge as a wire_* slot, not
//     decimal_invalid_input or decimal_overflow (108 D5: wire_invalid_field_format
//     for a syntax fault, wire_field_value_out_of_range for an overflow).
//
// The dictionary_driven_validator is constructed ONCE at static scope from a
// real Dictionary-backed table_view (T008 / Dictionary::as_table_view()), so
// no allocation occurs on the per-input hot path. The per-input parse arena
// and validate scratch MR are stack-allocated (mirror of fuzz_wire_parser).
//
// Campaign note (T026 / 041): A full ≥10-min Tier-1 ASan+UBSan campaign is
// the CI responsibility. The in-PR campaign used -max_total_time=60 under
// -fsanitize=fuzzer,address,undefined; zero crashes/violations found.
//
// 092-garbled-frame-reject (specs/092-garbled-frame-reject/tasks.md T067; research.md
// R-7 "Fuzz"; data-model.md E-4): before the frame factory runs, every input is also
// walked whole by MessageView<Index>::field_iterator and built by OffsetTable::build
// under the same hooks: the validation dictionary's, a dictionary declaring a
// dictionary-only Length+Data pair, and dict_hooks::none(). Both directions trap:
// an encoding failure of the build with fault() == none, and a successful build
// with fault() != none. Only a resource-failure build status is skipped, and those
// are counted (fuzz_092_support.hpp).
//
// 092 T062a ([const §VII.7]; validator.hpp's pre-scan of a failed-build view): a
// parse() failure never reaches validate(), so for every input the frame factory
// accepts, a MessageView<Index> is also constructed directly under each of the
// three hook sets, and every view whose build failed is handed to validate(). A
// walk of that view under the validator's own hooks decides the expected answer:
// a malformed_tag fault must give wire_invalid_tag_number with RefTagID untouched,
// a length_data_mismatch fault must give wire_length_data_mismatch with RefTagID
// set to fault_length_tag(), and no fault (the build failed on a resource status,
// or on a fault the validator's hooks do not see) must give neither of those two
// codes. A faulted walk that validate() reports conformant traps as well.
//
// 099-fixt-appl-version-validation (contracts/witnesses.md W-24): every parsed input is also
// validated with an envelope, a routed table with FIXT11's as S's. A process that validated none
// exits non-zero.
//
// 108-inbound-refusal-reasons (tasks.md T207; research D5, D6; [const §VII.7]): both validations'
// answers are compared with a walk of the same view under the validator's own hooks. A
// wire_field_value_empty names the walk's first empty field; a wire_invalid_field_format names a
// field with a value, ahead of any empty one; a conformant answer leaves no empty field. The seeds
// are `seed_108_*`. Its counters are checked at exit, and a zero fails the process.

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fixpp/core/error.hpp>
#include <fixpp/wire/dict_hooks.hpp>
#include <fixpp/wire/framer.hpp>
#include <fixpp/wire/offset_table.hpp>
#include <fixpp/wire/parser.hpp>
#include <fixpp/wire/tag_scan.hpp>
#include <fixpp/wire/validator.hpp>
#include <iostream>
#include <memory_resource>
#include <span>

// Production table_view (T009 — complete-type include, not the mock).
// validator.hpp already includes table_view.hpp transitively; listed here for
// clarity.
#include <fixpp/dict/table_view.hpp>
#include <fixpp/dict/xml_loader.hpp>

// Test-only frame factory (friend of frame_view).
#include "support/frame_view_factory.hpp"
// Richer FIX 4.2 validation dictionary (Logon/Heartbeat/NewOrderSingle,
// typed fields incl. INT + FLOAT — exercises all check_value format arms).
#include "support/validation_test_dictionary.hpp"
// 092: the dictionary-only pair fixture and the skip counter.
#include "fuzz_092_support.hpp"

namespace {

// Build the validator ONCE: construct the dictionary, call as_table_view()
// to materialise the owned tables, then build the validator from the view.
// The dictionary shared_ptr may be released after as_table_view() returns
// because table_view owns its data by value (std::vector / unordered_map).
//
// Function-local statics: thread-safe under C++11 (§6.7 of the standard); the
// fuzzer runs single-threaded per worker, and the statics are read-only after
// the first call. The validator holds a copy of this table, so hooks built from
// it (the T062a arm) split fields exactly as the validator's own walk does.
fixpp::dict::table_view const& validation_table_view() {
    static fixpp::dict::table_view const tv =
        fixpp::test_support::make_validation_test_dictionary()->as_table_view();
    return tv;
}

fixpp::wire::dictionary_driven_validator const& get_validator() {
    static const fixpp::wire::dictionary_driven_validator validator{validation_table_view()};
    return validator;
}

// Allowlist of error codes that dictionary_driven_validator::validate() is
// permitted to return. Any other code is a T009a-remap violation: a raw
// decimal_* error escaped the validate() noexcept boundary.
bool is_valid_wire_error(fixpp::core::error e) noexcept {
    using fixpp::core::error;
    switch (e) {
        case error::wire_header_out_of_order:       // reason 14
        case error::wire_unexpected_tag:            // reason 2
        case error::wire_required_field_missing:    // reason 1
        case error::wire_field_value_out_of_range:  // reason 5
        case error::wire_field_value_truncated:     // reason 6
        case error::wire_invalid_tag_number:        // reason 0
        case error::wire_length_data_mismatch:      // reason 5
        case error::wire_invalid_msg_type:          // reason 11
        case error::wire_undefined_tag:             // reason 0
        case error::wire_field_value_empty:         // reason 4 (108 D5)
        case error::wire_invalid_field_format:      // reason 6 (108 D5)
            return true;
        default:
            return false;
    }
}

// 099 W-24: S's table is FIXT11's, and the route's the validation dictionary's, each in the form
// a route set holds.
fixpp::dict::table_view const& envelope_table() {
    static std::pmr::monotonic_buffer_resource mr;
    static fixpp::dict::Dictionary const fixt11 = fixpp::dict::XmlLoader{}.load(
        std::filesystem::path{FIXPP_DICT_DATA_DIR} / "FIXT11.xml", &mr);
    static fixpp::dict::table_view const tv = fixt11.as_table_view(fixpp::dict::fixt_framing);
    return tv;
}

fixpp::wire::dictionary_driven_validator const& routed_validator() {
    static const fixpp::wire::dictionary_driven_validator validator{
        fixpp::test_support::make_validation_test_dictionary()->as_table_view(
            fixpp::dict::fixt_framing)};
    return validator;
}

// W-24's positive control. Registered ahead of the first input, so that no input reaching the arm
// reads zero and fails the run.
std::uint64_t g_validated_with_envelope = 0;

void report_envelope_arm() {
    std::cerr << "[099 fuzz envelope arm] validated with an envelope " << g_validated_with_envelope
              << '\n';
    if (g_validated_with_envelope == 0) {
        std::cerr << "[099 fuzz envelope arm] the counter read zero: the arm was bypassed\n";
        std::_Exit(1);
    }
}

[[maybe_unused]] const int g_envelope_report_registered = std::atexit(report_envelope_arm);

// 108 (research D5; tasks T207): the positive controls, registered as the envelope arm's is.
std::uint64_t g_108_empty_refused = 0;
std::uint64_t g_108_format_refused = 0;

void report_108_arm() {
    std::cerr << "[108 fuzz arm] wire_field_value_empty " << g_108_empty_refused
              << ", wire_invalid_field_format " << g_108_format_refused << '\n';
    if (g_108_empty_refused == 0 || g_108_format_refused == 0) {
        std::cerr << "[108 fuzz arm] a counter read zero\n";
        std::_Exit(1);
    }
}

[[maybe_unused]] const int g_108_report_registered = std::atexit(report_108_arm);

// 108 D5: `r` and `ref` are what `validator` answered for `mv`.
void check_value_verdict(fixpp::wire::dictionary_driven_validator const& validator,
                         fixpp::wire::MessageView<fixpp::wire::access_mode::Index> const& mv,
                         fixpp::core::expected_t<void> const& r, std::uint16_t ref) {
    using fixpp::core::error;
    using iter_t = fixpp::wire::MessageView<fixpp::wire::access_mode::Index>::field_iterator;
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(validator.table());
    iter_t it{mv.bytes(), 0, &hooks};
    iter_t const end{mv.bytes(), mv.bytes().size(), &hooks};
    constexpr std::size_t kNone = static_cast<std::size_t>(-1);
    std::size_t first_empty = kNone;
    std::uint16_t first_empty_tag = 0;
    std::size_t first_ref_with_value = kNone;
    for (std::size_t k = 0; !(it == end) && it.fault() == fixpp::wire::field_fault::none;
         ++it, ++k) {
        auto const& fld = *it;
        if (fld.value.empty()) {
            if (first_empty == kNone) {
                first_empty = k;
                first_empty_tag = fld.tag;
            }
        } else if (fld.tag == ref && first_ref_with_value == kNone) {
            first_ref_with_value = k;
        }
    }
    if (r.has_value()) {
        if (first_empty != kNone) {
            __builtin_trap();  // an empty value in a frame called conformant
        }
        return;
    }
    if (r.error() == error::wire_field_value_empty) {
        if (first_empty == kNone || first_empty_tag != ref) {
            __builtin_trap();  // does not name the first empty field
        }
        ++g_108_empty_refused;
    } else if (r.error() == error::wire_invalid_field_format) {
        if (first_ref_with_value == kNone || first_empty < first_ref_with_value) {
            __builtin_trap();  // names a field with no value, or passed an empty one
        }
        ++g_108_format_refused;
    }
}

// 092 R-7: one (input, hooks) comparison of the iterator's fault record with
// OffsetTable::build.
void check_iterator_fault_agrees_with_build(std::span<const std::byte> buf,
                                            fixpp::wire::dict_hooks const& hooks) {
    using iter_t = fixpp::wire::MessageView<fixpp::wire::access_mode::Index>::field_iterator;
    auto& counts = fixpp::fuzz092::counter("R-7 field_iterator vs OffsetTable::build");
    ++counts.cases;
    std::pmr::monotonic_buffer_resource arena;  // heap upstream: no artificial out_of_memory
    auto const fv = fixpp::wire::frame_view_slice_access::make(buf.data(), buf.size(), {});
    fixpp::wire::OffsetTable const table(fv, &arena, hooks);
    auto const status = table.build_status();
    if (fixpp::fuzz092::is_resource_failure(status)) {
        ++counts.skipped;
        return;
    }
    iter_t it{buf, 0, &hooks};
    iter_t const end{buf, buf.size(), &hooks};
    while (!(it == end)) {
        ++it;
    }
    bool const faulted = it.fault() != fixpp::wire::field_fault::none;
    if (!status.has_value() && !faulted) {
        __builtin_trap();  // an encoding failure the iterator did not report
    }
    if (status.has_value() && faulted) {
        __builtin_trap();  // a spurious fault on a frame the build accepts
    }
}

void check_iterator_fault_agrees_with_build(std::span<const std::byte> buf) {
    static fixpp::dict::table_view const validation_tv =
        fixpp::test_support::make_validation_test_dictionary()->as_table_view();
    static fixpp::wire::dict_hooks const validation_hooks =
        fixpp::wire::dict_hooks::for_table_view(validation_tv);
    static fixpp::wire::dict_hooks const pair_hooks =
        fixpp::wire::dict_hooks::for_table_view(fixpp::fuzz092::pair_dict_table_view());
    check_iterator_fault_agrees_with_build(buf, validation_hooks);
    check_iterator_fault_agrees_with_build(buf, pair_hooks);
    check_iterator_fault_agrees_with_build(buf, fixpp::wire::dict_hooks::none());
}

// 092 T062a: validate() on a view whose build failed, under each build hook set.
void check_failed_build_prescan(fixpp::wire::frame_view const& fv,
                                fixpp::wire::dict_hooks const& build_hooks) {
    using fixpp::core::error;
    using fixpp::wire::access_mode;
    using fixpp::wire::field_fault;
    using iter_t = fixpp::wire::MessageView<access_mode::Index>::field_iterator;
    std::pmr::monotonic_buffer_resource arena;  // heap upstream: no artificial out_of_memory
    fixpp::wire::MessageView<access_mode::Index> const mv{fv, &arena, build_hooks};
    auto const status = mv.offsets().build_status();
    if (status.has_value()) {
        return;
    }
    auto& counts = fixpp::fuzz092::failed_build_prescan_counter();
    ++counts.entered;

    // The walk validate() runs: the view's bytes, under hooks of the validator's table.
    static fixpp::wire::dict_hooks const validator_hooks =
        fixpp::wire::dict_hooks::for_table_view(validation_table_view());
    iter_t it{mv.bytes(), 0, &validator_hooks};
    iter_t const end{mv.bytes(), mv.bytes().size(), &validator_hooks};
    while (!(it == end) && it.fault() == field_fault::none) {
        ++it;
    }

    constexpr std::uint16_t kRefSentinel = 0xBEEF;
    std::uint16_t ref = kRefSentinel;
    auto const r = get_validator().validate(mv, &arena, &ref);

    switch (it.fault()) {
        case field_fault::malformed_tag:
            ++counts.faulted_malformed_tag;
            if (r.has_value() || r.error() != error::wire_invalid_tag_number ||
                ref != kRefSentinel) {
                __builtin_trap();
            }
            break;
        case field_fault::length_data_mismatch:
            ++counts.faulted_length_data;
            if (r.has_value() || r.error() != error::wire_length_data_mismatch ||
                ref != it.fault_length_tag()) {
                __builtin_trap();
            }
            break;
        case field_fault::none:
            ++counts.fell_through;
            if (fixpp::fuzz092::is_resource_failure(status)) {
                ++counts.resource_status;
            }
            if (!r.has_value() && (r.error() == error::wire_invalid_tag_number ||
                                   r.error() == error::wire_length_data_mismatch)) {
                __builtin_trap();
            }
            break;
        default:
            __builtin_trap();  // a fault kind this arm does not know
    }
}

void check_failed_build_prescan(fixpp::wire::frame_view const& fv) {
    static fixpp::wire::dict_hooks const validation_hooks =
        fixpp::wire::dict_hooks::for_table_view(validation_table_view());
    static fixpp::wire::dict_hooks const pair_hooks =
        fixpp::wire::dict_hooks::for_table_view(fixpp::fuzz092::pair_dict_table_view());
    check_failed_build_prescan(fv, validation_hooks);
    check_failed_build_prescan(fv, pair_hooks);
    check_failed_build_prescan(fv, fixpp::wire::dict_hooks::none());
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    using fixpp::wire::access_mode;
    using fixpp::wire::frame_view;
    using fixpp::wire::Parser;

    // Initialise the static validator on the first call (no allocation on
    // subsequent calls).
    auto const& validator = get_validator();

    // Wrap the fuzzer input as a frame_view using the test factory.
    // If the bytes lack "9=" / "10=" structural markers, the factory returns
    // a wire_* error and we skip both parse and validate (still exercises the
    // factory's error paths).
    auto buf = std::span<const std::byte>{reinterpret_cast<const std::byte*>(data), size};

    // 092 R-7 arm, on the raw input: it does not depend on the frame factory.
    check_iterator_fault_agrees_with_build(buf);

    auto fv_or_err = fixpp::wire::test::make_frame_view(buf);

    if (!fv_or_err) {
        return 0;
    }

    frame_view const& fv = *fv_or_err;

    // 092 T062a arm: before parse(), which returns no view when the build fails.
    check_failed_build_prescan(fv);

    // Per-input parse arena (stack-backed; null_memory_resource as upstream
    // so any overflow hard-fails rather than falling back to the heap).
    std::array<std::byte, 256 * 1024> arena_buf{};
    std::pmr::monotonic_buffer_resource parse_arena{arena_buf.data(), arena_buf.size(),
                                                    std::pmr::null_memory_resource()};

    // Parser needs a table_view by const-ref; use an empty one (the real
    // dict feeds the validator, not the parser).
    fixpp::dict::table_view empty_tv{};
    Parser<access_mode::Index> p{empty_tv};

    // parse() is noexcept; any exception → std::terminate → libFuzzer crash report.
    auto parse_result = p.parse(fv, &parse_arena);

    if (!parse_result) {
        // Malformed input: parser returned a wire_* error — correct behaviour.
        return 0;
    }

    auto const& mv = *parse_result;

    // Per-input scratch MR for the validator's Float/decimal parse path.
    // Small stack allocation is sufficient (the decimal parser needs < 512 B).
    std::array<std::byte, 4 * 1024> scratch_buf{};
    std::pmr::monotonic_buffer_resource scratch_mr{scratch_buf.data(), scratch_buf.size(),
                                                   std::pmr::null_memory_resource()};

    // validate() is noexcept. Any exception escape → std::terminate → crash.
    auto validate_result = validator.validate(mv, &scratch_mr, nullptr);

    if (!validate_result) {
        // Invariant: every rejection must be a wire_* slot is_valid_wire_error allows.
        // A raw decimal_* slot here means the T009a remap is broken.
        if (!is_valid_wire_error(validate_result.error())) {
            __builtin_trap();
        }
    }

    // 108 D5: the same input again, for the tag it names.
    std::array<std::byte, 4 * 1024> ref_scratch_buf{};
    std::pmr::monotonic_buffer_resource ref_scratch_mr{
        ref_scratch_buf.data(), ref_scratch_buf.size(), std::pmr::null_memory_resource()};
    std::uint16_t ref = 0;
    auto const ref_result = validator.validate(mv, &ref_scratch_mr, &ref);
    check_value_verdict(validator, mv, ref_result, ref);

    // 099 W-24: the same input, with an envelope. The allowlist is the same.
    std::array<std::byte, 4 * 1024> envelope_scratch_buf{};
    std::pmr::monotonic_buffer_resource envelope_scratch_mr{
        envelope_scratch_buf.data(), envelope_scratch_buf.size(), std::pmr::null_memory_resource()};
    std::uint16_t envelope_ref = 0;
    auto const envelope_result =
        routed_validator().validate(mv, &envelope_scratch_mr, &envelope_ref, &envelope_table());
    ++g_validated_with_envelope;
    if (!envelope_result && !is_valid_wire_error(envelope_result.error())) {
        __builtin_trap();
    }
    check_value_verdict(routed_validator(), mv, envelope_result, envelope_ref);

    return 0;
}
