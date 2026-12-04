# tests/wire/CMakeLists.txt — 004-wire-codec test suite.
# 068-test-binary-grouping: isolation-safe wire tests are grouped into
# whole-binary add_test executables (bucketed by shared link-deps).
# test_body_builder.cpp (in-TU global operator new/
# operator new[] allocation counter) stays standalone. Dispositions in
# specs/068-test-binary-grouping/dispositions.md.
find_package(GTest CONFIG REQUIRED)

# Shared corpus dir for the seam #2 conformance driver (T009).
set(WIRE_CONFORMANCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/conformance")

# helper: add a wire_ test executable linking fixpp::wire + GTest
function(add_wire_test name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE
    fixpp_wire
    GTest::gtest
    GTest::gtest_main
  )
  target_include_directories(${name} PRIVATE
    "${CMAKE_SOURCE_DIR}/tests"
  )
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES
    ENVIRONMENT "FIXPP_WIRE_CONFORMANCE_DIR=${WIRE_CONFORMANCE_DIR}")
endfunction()

# ── Grouped bucket: pure/stateless wire tests (28 .cpp → 1 binary) ───────────
# Includes the former standalone R6 smoke (wire_smoke_test.cpp — no ENV
# reference, so the homogeneous FIXPP_WIRE_CONFORMANCE_DIR ENV is a harmless
# no-op for it) and the seam #2 conformance driver + fork-based EXPECT_DEATH
# lifetime traps (view_test.cpp / lifetime_trap_test.cpp — groupable, D3) +
# three_arena_pinning_test.cpp (local pmr counting_resource, no global new).
add_wire_test(wire_pure_tests
  wire_smoke_test.cpp                                                  # R6
  view_test.cpp                                                        # T010
  conformance/conformance_test.cpp                                     # T009
  framer_partial_read_test.cpp                                         # T038
  checksum_bodylength_corruption_test.cpp                              # T039
  parser_index_test.cpp                                                # T012
  parser_iter_test.cpp                                                 # T013
  offset_table_test.cpp                                                # T014
  lifetime_trap_test.cpp                                               # T015
  unknown_fields_test.cpp                                              # T017
  three_arena_pinning_test.cpp                                         # T018
  noexcept_trap_test.cpp                                               # T020
  round_trip_property_test.cpp                                        # T033
  validator_domain_test.cpp                                           # T043
  validator_per_version_test.cpp                                      # T044
  writer_error_path_test.cpp                                          # T055
  framer_error_path_test.cpp                                          # T055
  parser_error_path_test.cpp                                          # T055
  validator_type_check_test.cpp                                       # T055
  offset_table_error_path_test.cpp                                    # T056 cov
  accessor_smoke_test.cpp                                             # T055-R2
  tag_scan_test.cpp                                                   # T004 (040)
  hostile_input_hardening_test.cpp                                    # wire-hostile-input-review
  length_data_expansion_test.cpp                                      # fixpp#426
  offset_table_overflow_test.cpp                                      # T008/T012 (040)
  parser_overflow_test.cpp                                            # T009/T012 (040)
  group_slice_trailing_soh_test.cpp                                   # T008 (062)
  nested_group_slices_cache_test.cpp                                  # /speckit-verify cov (062)
  nested_group_extent_test.cpp                                        # T019/T020/T022 (063)
  nested_group_slices_failloud_test.cpp                               # T001 (073)
  framer_resync_test.cpp                                              # T015 (093)
  type_shape_pins_test.cpp                                            # W1 (fixpp#559, #707, #688)
)
# nested_group_slices_failloud_test.cpp (T001) reaches the
# offset_table_test_access friend seam through tests/support/wire_test_hooks.hpp.
# 079 T006/T007/T010/T011: validator_type_check_test.cpp needs the real
# vendored dictionaries (FIX44/FIX50SP2/FIX42) for the required-presence-
# scope real-frame accept/reject regressions (fixpp#201).
target_compile_definitions(wire_pure_tests PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
# 085 T002 (FR-001b single-traversal source-inspection pin): repo src root so
# the pin can read src/wire/offset_table.cpp verbatim. Mirrors
# tests/dictionary/CMakeLists.txt's `dictionary_load_any_tests` FIXPP_SRC_DIR pin (080 T015).
target_compile_definitions(wire_pure_tests PRIVATE
  "FIXPP_SRC_DIR=\"${CMAKE_SOURCE_DIR}/src\"")
# 079 T024: label the bucket `wire` so `ctest -L wire` selects the US1/US2
# real-frame regressions living in validator_type_check_test.cpp (matches the
# wire_dict_tests "075;wire" + required_scope_two_tier_test "079;wire" pattern;
# quickstart.md §2/§6 select this bucket by label, Article VII §8).
set_tests_properties(wire_pure_tests PROPERTIES LABELS "079;wire")
# 093-inbound-frame-dispositions: label 093 (expected-ctest-093.txt). APPEND, after the
# last LABELS setter for this entry, so the existing labels survive.
set_property(TEST wire_pure_tests APPEND PROPERTY LABELS 093)
# 100-wire-group-read-integrity: label 100 (tasks.md T003). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST wire_pure_tests APPEND PROPERTY LABELS 100)

# ── Standalone: 061-slim body-builder alloc gate (FR-002) ────────────────────
# in-TU global ::operator new / ::operator new[] allocation counter (D3).
add_wire_test(wire_body_builder_test test_body_builder.cpp)            # 061-slim T005/T006
# 091-data-field-bytes: label so the feature selector `ctest -L '^091$'` reaches it.
set_tests_properties(wire_body_builder_test PROPERTIES LABELS "091")

# ── Grouped bucket: codegen-gated wire tests (3 .cpp → 1 binary) ─────────────
# Each needs the build-tree generated fixpp/v<XX>/Messages.hpp or Reify.hpp;
# fixpp_codegen_generate is defined in tests/codegen, add_subdirectory'd
# before tests/wire. Target creation stays unconditional (matches the
# pre-068 per-.cpp behavior); only the codegen include dir / fixpp_dictionary
# link / add_dependencies are gated, so the built set is unchanged (FR-007).
add_wire_test(wire_codegen_tests
  repeating_group_equivalence_test.cpp                                 # T016 (062 T010)
  cutover_2b_gated_test.cpp                                            # T019 (T059)
  toplevel_read_regression_test.cpp                                    # 062 T022
  group_view_failloud_test.cpp                                         # T008 (073)
)
if(TARGET fixpp_codegen_generate)
  add_dependencies(wire_codegen_tests fixpp_codegen_generate)
  target_include_directories(wire_codegen_tests PRIVATE
    "${CMAKE_BINARY_DIR}/_codegen/include")
  target_link_libraries(wire_codegen_tests PRIVATE fixpp_dictionary)
endif()

# ── Grouped bucket: dictionary-linked wire tests (2 .cpp → 1 binary) ─────────
# 041-validation-gate-wiring T009/T009a (compile-witness, production
# table_view, no mock + Float parse-error remap witness) + 066-dict-backed-
# inbound-parse T003 (MessageView::membership_copy() identity/outlives
# witness). Both link fixpp_dictionary for live XmlLoader::load_from_string
# — not registered under the pure wire bucket to avoid pulling dict deps
# into wire-only suites (pre-existing rationale, preserved). Neither
# references FIXPP_DICT_DATA_DIR (inline XML via load_from_string); the
# compile-def is unioned onto the bucket as a harmless no-op (pre-existing
# on the first member, not removed).
add_executable(wire_dict_tests
  validator_production_table_view_test.cpp
  validator_nested_membership_test.cpp
  message_view_membership_copy_test.cpp
  message_view_shared_membership_test.cpp                             # T-7/T-8 (fixpp#495)
  validator_enum_domain_test.cpp                                      # T022/T022a/T023 (075)
  validator_enum_multivalue_test.cpp                                  # T027 (075)
  fixt_header_validate_test.cpp                                       # T003/T004 (081)
  delimiter_divergence_wire_test.cpp                                  # T009 (083)
  consume_group_nested_delim_test.cpp                                 # T010 (083)
  typed_read_split_agreement_test.cpp                                 # T011 (083)
  length_data_pairs_drift_test.cpp                                    # fixpp#426 (D-1)
  dict_hooks_custom_pair_test.cpp                                     # fixpp#426 (D-2)
  field_iterator_fault_test.cpp                                       # 092 T055/T057 (FR-012)
  test_099_validator_envelope.cpp                                     # 099 T026 (W-3, unit half)
  test_101_validator_reasons.cpp                                      # 101 T008 (W101-6, 7, 14)
  test_100_group_read_status.cpp                                      # 100 T015
  test_100_typed_reads.cpp                                            # 100 T016/T017
  test_108_validator_value_checks.cpp                                 # 108 T008
  unknown_fields_dict_test.cpp                                        # W1 (fixpp#688, R-W1-3)
  test_w2_validator_group_registration.cpp)                           # W2 (fixpp#666, D-666-1)
target_link_libraries(wire_dict_tests PRIVATE
  fixpp_wire
  fixpp_dictionary
  GTest::gtest
  GTest::gtest_main)
target_include_directories(wire_dict_tests PRIVATE
  "${CMAKE_SOURCE_DIR}/tests")
target_compile_definitions(wire_dict_tests PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
# 100-wire-group-read-integrity (tasks T016): test_100_typed_reads.cpp reads groups through the
# generated FIX 4.4 accessors, as wire_codegen_tests' members do.
if(TARGET fixpp_codegen_generate)
  add_dependencies(wire_dict_tests fixpp_codegen_generate)
  target_include_directories(wire_dict_tests PRIVATE "${CMAKE_BINARY_DIR}/_codegen/include")
endif()
# fixpp#426: typed_read_split_agreement_test.cpp's half-threaded dict_hooks
# probes build their bundles through tests/support/dict_hooks_test_access.hpp.
# Several entries over the one binary (cmake/FixppGtestParts.cmake), because under windows-msvc-asan
# the W2 agreement sweeps together take most of what one entry may (the TIMEOUT comment below). Each
# PART is whole cells; every other case is the `wire_dict_tests` entry.
fixpp_add_gtest_parts(wire_dict_tests wire_dict_entries
  PART "w2_sweep_route=W2ValidatorGroupRegistration.Item5_AgreementSweep_RouteForms"
       "w2_sweep_plain_enveloped=W2ValidatorGroupRegistration.Item5_AgreementSweep_PlainForm:W2ValidatorGroupRegistration.Item5_AgreementSweep_Enveloped")
# 075 (tasks.md Test-binary discipline note): sets LABELS on the buckets it
# joins/adds. wire_dict_tests is a grouped add_test binary — one label set
# covers the whole executable, not per-.cpp; the 3 pre-existing members ride
# along (name-selectable via `-R wire_dict_tests` as before, now ALSO
# `ctest -L 075` / `-L wire` selectable).
# 083 joins this bucket with T009/T010/T011 (delimiter_divergence_wire,
# consume_group_nested_delim, typed_read_split_agreement) — its three
# load-bearing wire witnesses. Adding `083` so `ctest -L 083` actually reaches
# them: 081 shipped with this exact hole (its #203 accept witnesses sat in this
# same bucket, unreachable by the feature selector, and only the unfiltered
# debug leg ran them).
set_tests_properties(${wire_dict_entries} PROPERTIES LABELS "075;083;wire;091")
# 092-garbled-frame-reject: label 092 (expected-ctest-092.txt). APPEND, after the
# last LABELS setter for this entry, so the existing labels survive.
set_property(TEST ${wire_dict_entries} APPEND PROPERTY LABELS 092)
# 099-fixt-appl-version-validation: label 099 (tasks.md T003). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST ${wire_dict_entries} APPEND PROPERTY LABELS 099)
# 100-wire-group-read-integrity: label 100 (tasks.md T003). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST ${wire_dict_entries} APPEND PROPERTY LABELS 100)
# 101-inbound-reject-fidelity: label 101 (tasks.md T019). APPEND, after the last LABELS setter for
# this entry, so the existing labels survive.
set_property(TEST ${wire_dict_entries} APPEND PROPERTY LABELS 101)
# 108-inbound-refusal-reasons: label 108 (tasks.md T008). APPEND, after the last LABELS setter for
# this entry, so the existing labels survive.
set_property(TEST ${wire_dict_entries} APPEND PROPERTY LABELS 108)
# 083 T021 (W-10a leg 4, contracts/typed_read_splitter.md): a BACKSTOP, never
# the discriminator. Leg 4's depth-capped chain fixture drives
# consume_group_extent's outer loop with an attacker-shaped declared count; an
# un-mirrored `if (overflow) return k;` burns iterations rather than returning.
# The leg is decided by a group_member_fn_ invocation-count equality — this
# bound only limits the blast radius of an unanticipated non-termination, per
# the standing lesson that a hung test with no per-test bound burns the job.
#
# The bound must be sized for the SLOWEST preset that runs this bucket, not for
# a plain build. This was first set to 120 on the reasoning "the whole bucket
# runs in well under a second" — true on linux-clang-debug, but the tier1 matrix
# also runs it unfiltered under the sanitizers, where it is ~150x slower.
# Measured under linux-clang-tsan: **147.2 s wall, all 77 tests passing** — so
# 120 turned a green bucket RED on the tsan leg (caught by /speckit-verify Step
# 3; it would otherwise have been a CI red on the PR). The cost is not 083's:
# 081's Fix50Family/FixtHeaderValidateTest is 120.0 s of that 147.2 s, and 083's
# three added files account for well under 30 s.
#
# TSan is not the slowest preset for this bucket: Tier 2's windows-msvc-asan
# runs it slower still, so that is the preset to size against. To re-derive,
# read the wall time of each wire_dict_tests* entry from that leg's ctest
# output in the latest Tier 2 run. An entry past about 60 % of this value is
# split by another PART above (R-W2-65), never by a larger value.
# Keep this value equal to the ctest `--timeout` wedge guard in
# .github/workflows/tier2.yml, and below the timeout-minutes of every
# job that runs this bucket, so a non-termination is still bounded short of
# the job timeout — which is the whole point of having the property.
set_tests_properties(${wire_dict_entries} PROPERTIES TIMEOUT 1800)

# ── Standalone: 075 T007 QuickFIX enum-golden manifest gate ─────────────────
# Isolation-sensitive per [const §VII.8] (a data-driven exact-hash gate) —
# stays standalone rather than joining a grouped bucket. LABELS "075;golden;
# manifest" so it is ctest -L selectable. Links NO QuickFIX and NEVER touches
# reference-engines/: it only hashes checked-in files (dictionaries/*.xml,
# tools/quickfix_enum_golden/main.cpp) and re-parses the checked-in
# golden.csv, so it builds and runs identically whether or not
# reference-engines/ is present on the machine.
find_package(OpenSSL 3.0 REQUIRED)
add_executable(enum_golden_manifest_test enum_golden_manifest_test.cpp)
target_link_libraries(enum_golden_manifest_test PRIVATE
  OpenSSL::Crypto
  GTest::gtest
  GTest::gtest_main
)
target_compile_definitions(enum_golden_manifest_test PRIVATE
  "FIXPP_GOLDEN_CSV_PATH=\"${CMAKE_SOURCE_DIR}/tools/quickfix_enum_golden/golden.csv\""
  "FIXPP_GOLDEN_MAIN_CPP_PATH=\"${CMAKE_SOURCE_DIR}/tools/quickfix_enum_golden/main.cpp\""
  "FIXPP_GOLDEN_DICT_FIX44_PATH=\"${CMAKE_SOURCE_DIR}/dictionaries/FIX44.xml\""
  "FIXPP_GOLDEN_DICT_FIX41_PATH=\"${CMAKE_SOURCE_DIR}/dictionaries/FIX41.xml\""
  "FIXPP_GOLDEN_DICT_FIX42_PATH=\"${CMAKE_SOURCE_DIR}/dictionaries/FIX42.xml\""
)
add_test(NAME enum_golden_manifest_test COMMAND enum_golden_manifest_test)
set_tests_properties(enum_golden_manifest_test PROPERTIES LABELS "075;golden;manifest")

# ── Standalone: fixpp#412 QuickFIX required-set golden generator-source pin ──
# The required-set sibling of enum_golden_manifest_test's
# GeneratorSourceHashMatches: SHA-1 of tools/quickfix_required_golden/main.cpp
# against the generator_source_hash row of golden.csv AND golden_groups.csv.
# Same isolation rationale and label set as the enum gate above; links NO
# QuickFIX and never touches reference-engines/.
add_executable(required_golden_manifest_test required_golden_manifest_test.cpp)
target_link_libraries(required_golden_manifest_test PRIVATE
  OpenSSL::Crypto
  GTest::gtest
  GTest::gtest_main
)
target_compile_definitions(required_golden_manifest_test PRIVATE
  "FIXPP_REQUIRED_GOLDEN_CSV=\"${CMAKE_SOURCE_DIR}/tools/quickfix_required_golden/golden.csv\""
  "FIXPP_REQUIRED_GOLDEN_GROUPS_CSV=\"${CMAKE_SOURCE_DIR}/tools/quickfix_required_golden/golden_groups.csv\""
  "FIXPP_REQUIRED_GOLDEN_MAIN_CPP=\"${CMAKE_SOURCE_DIR}/tools/quickfix_required_golden/main.cpp\""
)
add_test(NAME required_golden_manifest_test COMMAND required_golden_manifest_test)
set_tests_properties(required_golden_manifest_test PROPERTIES LABELS "079;golden;manifest")

# ── Standalone: 075 T031 QuickFIX enum-golden PARITY gate (SC-009) ──────────
# Isolation-sensitive per [const §VII.8] (a data-driven exact gate consuming
# the checked-in golden + manifest) — stays standalone rather than joining
# wire_dict_tests. LABELS "075;golden;parity". Links NO QuickFIX: it drives
# fixpp's OWN production validate() (real dictionaries -> as_table_view() ->
# dictionary_driven_validator) over the row data recorded in
# tools/quickfix_enum_golden/golden.csv, so it builds and runs identically
# whether or not reference-engines/ is present (same posture as
# enum_golden_manifest_test).
add_executable(enum_golden_parity_test enum_golden_parity_test.cpp)
target_link_libraries(enum_golden_parity_test PRIVATE
  fixpp_wire
  fixpp_dictionary
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(enum_golden_parity_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests")
target_compile_definitions(enum_golden_parity_test PRIVATE
  "FIXPP_GOLDEN_CSV_PATH=\"${CMAKE_SOURCE_DIR}/tools/quickfix_enum_golden/golden.csv\""
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME enum_golden_parity_test COMMAND enum_golden_parity_test)
set_tests_properties(enum_golden_parity_test PROPERTIES LABELS "075;golden;parity")

# ── Standalone: 079-required-presence-scope T019 QuickFIX required-set
# PARITY gate (Contract 2) ───────────────────────────────────────────────
# Isolation-sensitive per [const §VII.8] (a data-driven exact-set gate
# consuming the checked-in golden). Links NO QuickFIX: it re-derives the
# independent oracle (tests/dictionary/required_scope_oracle.hpp, shared with
# the T015-T017 census — single-oracle guarantee) directly from the vendored
# dictionaries/*.xml and compares it against the checked-in
# tools/quickfix_required_golden/golden.csv (produced by T018 against a REAL,
# locally built QuickFIX v1.16.0), so it builds and runs identically whether
# or not reference-engines/ is present (same posture as
# enum_golden_parity_test above).
find_package(pugixml CONFIG REQUIRED)
add_executable(required_scope_parity_test required_scope_parity_test.cpp)
target_link_libraries(required_scope_parity_test PRIVATE
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(required_scope_parity_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests/dictionary")
target_compile_definitions(required_scope_parity_test PRIVATE
  "FIXPP_REQUIRED_GOLDEN_CSV=\"${CMAKE_SOURCE_DIR}/tools/quickfix_required_golden/golden.csv\""
  # 081-strict-validation-residuals T020: per-group parity golden (SEPARATE
  # file from golden.csv -- see tools/quickfix_required_golden/main.cpp's
  # T020 header-comment banner).
  "FIXPP_REQUIRED_GOLDEN_GROUPS_CSV=\"${CMAKE_SOURCE_DIR}/tools/quickfix_required_golden/golden_groups.csv\""
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME required_scope_parity COMMAND required_scope_parity_test)
set_tests_properties(required_scope_parity PROPERTIES LABELS "079;golden;parity;census")

# ── Standalone: 076-fix-latest-typed-codegen T009(b) — vlatest reify
# round-trip (universal reify/read-back leg only; see the .cpp file header
# for the T009(a) Builders.hpp compile-cost escalation). Needs the
# build-tree generated fixpp/vlatest/Reify.hpp (fixpp_codegen_generate,
# defined in tests/codegen, add_subdirectory'd before tests/wire — same
# guard as wire_codegen_tests above). Dict-free (Parser<Index>{} default
# ctor — no fixpp_dictionary link needed); kept standalone rather than
# joining wire_codegen_tests so `ctest -L vlatest_roundtrip` selects only
# this TU, not the other 4 codegen-gated files' unrelated dictionary deps.
# gate-b/r1 P1: also gated on FIXPP_CODEGEN_FIX_LATEST — with the tier OFF,
# cmake/Codegen.cmake removes _codegen/include/fixpp/vlatest/ entirely, so
# this target must not exist or the OFF build fails to compile
# (FR-003/B-1 "build succeeds when OFF").
if(TARGET fixpp_codegen_generate AND FIXPP_CODEGEN_FIX_LATEST)
  add_executable(wire_vlatest_reify_roundtrip_test vlatest_reify_roundtrip_test.cpp)
  add_dependencies(wire_vlatest_reify_roundtrip_test fixpp_codegen_generate)
  target_link_libraries(wire_vlatest_reify_roundtrip_test PRIVATE
    fixpp_wire
    GTest::gtest
    GTest::gtest_main
  )
  target_include_directories(wire_vlatest_reify_roundtrip_test PRIVATE
    "${CMAKE_SOURCE_DIR}/tests"
    "${CMAKE_BINARY_DIR}/_codegen/include"
  )
  # ⚠️ PER-TARGET, PER-WARNING CARVE-OUT (#439) — NOT an exemption from -Werror.
  #
  # At -O3 GCC 13 reports `-Wnonnull` ("argument 1 null where non-null expected")
  # for the __builtin_memmove inside std::vector<std::byte, pmr-alloc>'s
  # _M_assign_aux. Argument 1 is the DESTINATION — the vector's own freshly
  # allocated buffer — and the whole `inlined from` chain lies inside libstdc++
  # with no line of this repo named. It is an instantiation artifact of this one
  # TU -- a sweep of every hand-written TU in the compile database reproduced it
  # here and nowhere else.
  #
  # It was NOT dismissed on shape. The one attributable hypothesis — that the
  # copied span could be empty, so reify.cpp's `bytes_.assign(sb.begin(),
  # sb.end())` passes a null source — was TESTED by guarding that call with
  # `if (!sb.empty())` and re-compiling: the diagnostic is UNCHANGED. So the
  # source span is not what GCC is complaining about, and the guard was reverted
  # rather than left in as a fix that fixes nothing.
  #
  # -Wno-error= and not -Wno-: the warning stays VISIBLE in the build log, so a
  # future GCC that starts attributing it to real code is not silenced here.
  #
  # Re-derive: replay this TU's own compile command from
  # build/linux-gcc-release/compile_commands.json, dropping -o/-MD/-MF, and
  # grep the stderr for -Wnonnull. If it is gone, delete this block.
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(wire_vlatest_reify_roundtrip_test PRIVATE -Wno-error=nonnull)
  endif()
  add_test(NAME wire_vlatest_reify_roundtrip_test COMMAND wire_vlatest_reify_roundtrip_test)
  set_tests_properties(wire_vlatest_reify_roundtrip_test PROPERTIES LABELS "076;vlatest_roundtrip")
endif()

# ── Standalone: 075 T044 legacy CHAR->String (pre-FIX.4.2) witness ──────────
# Drives fixpp's OWN production path (real FIX40.xml/FIX41.xml/FIX42.xml/
# FIX44.xml -> XmlLoader -> as_table_view() -> dictionary_driven_validator)
# rather than joining wire_dict_tests, mirroring enum_golden_parity_test's
# posture (isolation-simple, no shared bucket state to reason about).
add_executable(validator_legacy_char_type_test validator_legacy_char_type_test.cpp)
target_link_libraries(validator_legacy_char_type_test PRIVATE
  fixpp_wire
  fixpp_dictionary
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(validator_legacy_char_type_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests")
target_compile_definitions(validator_legacy_char_type_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME validator_legacy_char_type_test COMMAND validator_legacy_char_type_test)
set_tests_properties(validator_legacy_char_type_test PROPERTIES LABELS "075;wire;dictionary")

# ── Standalone: 079-required-presence-scope T013 [US3] — two-tier
# verdict-agreement (Contract 3). Header-only-includes the generated
# v44/v50sp2/vlatest message headers (FIXPP_VALIDATORS_HEADER_ONLY_<Msg>) to
# read fixpp::wire::writer_traits<...>::required_checks directly, so it
# links NO fixpp::validators::* lib — mirroring validator_legacy_char_type_
# test's isolation-simple posture. Needs the build-tree generated
# fixpp/{v44,v50sp2}/messages/*.hpp (fixpp_codegen_generate, defined in
# tests/codegen, add_subdirectory'd before tests/wire — same guard as
# wire_codegen_tests above) UNCONDITIONALLY, and ADDITIONALLY
# fixpp/vlatest/messages/PositionReport.hpp when FIXPP_CODEGEN_FIX_LATEST is
# ON. Gate B r1 F4: the v44/v50sp2 legs are NOT vlatest-gated (v44/v50sp2
# generated headers exist whenever fixpp_codegen_generate does), so the
# earlier `AND FIXPP_CODEGEN_FIX_LATEST` on the WHOLE target silently
# dropped the v44 end-to-end two-tier check and the v50sp2 derivation check
# too when the option was OFF — register the target whenever
# fixpp_codegen_generate exists; the TU itself #ifdef-guards ONLY the
# vlatest include + TEST on the FIXPP_TEST_HAS_VLATEST macro defined below
# (mirrors wire_vlatest_reify_roundtrip_test's guard for the vlatest-only
# case above — with the tier OFF, cmake/Codegen.cmake removes
# _codegen/include/fixpp/vlatest/ entirely, so the TU must not #include it).
if(TARGET fixpp_codegen_generate)
  add_executable(required_scope_two_tier_test required_scope_two_tier_test.cpp)
  add_dependencies(required_scope_two_tier_test fixpp_codegen_generate)
  target_link_libraries(required_scope_two_tier_test PRIVATE
    fixpp_wire
    fixpp_dictionary
    GTest::gtest
    GTest::gtest_main
  )
  target_include_directories(required_scope_two_tier_test PRIVATE
    "${CMAKE_SOURCE_DIR}/tests"
    "${CMAKE_BINARY_DIR}/_codegen/include"
  )
  target_compile_definitions(required_scope_two_tier_test PRIVATE
    "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
    "FIXPP_ORCHESTRA_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries/orchestra\"")
  if(FIXPP_CODEGEN_FIX_LATEST)
    target_compile_definitions(required_scope_two_tier_test PRIVATE FIXPP_TEST_HAS_VLATEST)
  endif()
  add_test(NAME required_scope_two_tier_test COMMAND required_scope_two_tier_test)
  set_tests_properties(required_scope_two_tier_test PROPERTIES LABELS "079;wire;two-tier")
endif()

# ── 100-wire-group-read-integrity: wire_seed_hook_tests (plan Structure Decision) ──
# Standalone, isolation-sensitive under [const §VII.8]: every member cell sets the
# process-global overlay seed through set_overlay_seed_for_testing, so no grouped binary
# gains that process-global state (orchestrator ruling, second /speckit-analyze
# remediation). Each cell restores the prior seed through probe_cluster_100.hpp's guard.
# Members span three layers (wire, the C ABI, a live Session), so the entry carries the
# properties and compile definitions each member's former host sets for it:
# add_wire_test's FIXPP_WIRE_CONFORMANCE_DIR, add_threading_test's TSan suppressions
# (tests/session/CMakeLists.txt), and the data directories and FIXPP_TEST_HOOKS of
# wire_pure_tests and capi_pure_tests. To re-derive, read the set_tests_properties,
# set_property and target_compile_definitions calls of wire_pure_tests, capi_pure_tests
# and session_unparseable_frame_disposition. Every new seed setter belongs here: compare
# `grep -rln set_overlay_seed_for_testing tests` with the same grep at `git merge-base origin/main HEAD`.
add_executable(wire_seed_hook_tests
  test_100_probe_budget.cpp                                           # T008 (100)
  ${CMAKE_SOURCE_DIR}/tests/session/test_100_probe_budget_session.cpp  # T018 (100)
  ${CMAKE_SOURCE_DIR}/tests/capi/test_100_seed_hook_capi.cpp          # T012 D7 (ii) (100)
  test_100_seed_hook_status.cpp                                       # T039 D7 (ii) (100)
  test_100_seed_hook_typed.cpp                                        # T040 D7 (ii) (100)
)
target_link_libraries(wire_seed_hook_tests PRIVATE
  fixpp_capi
  fixpp_session
  fixpp_wire
  fixpp_dictionary
  fixpp_mock_clock
  GTest::gtest
  GTest::gtest_main)
target_include_directories(wire_seed_hook_tests PRIVATE
  "${CMAKE_SOURCE_DIR}/tests"
  "${CMAKE_SOURCE_DIR}/tests/capi"
  "${CMAKE_SOURCE_DIR}/tests/session"
  "${CMAKE_SOURCE_DIR}/src/capi"
  "${CMAKE_SOURCE_DIR}/src")
target_compile_definitions(wire_seed_hook_tests PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
  "FIXPP_ORCHESTRA_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries/orchestra\""
  "FIXPP_SRC_DIR=\"${CMAKE_SOURCE_DIR}/src\""
  FIXPP_TEST_HOOKS)
add_test(NAME wire_seed_hook_tests COMMAND wire_seed_hook_tests)
# TIMEOUT: the session member makes this a live-session entry; it is sized by the rule
# session_unparseable_frame_disposition's CMake comment gives (time the entry on every
# sanitizer lane /speckit-verify runs and on MSVC, size from the slowest), and until a CI
# reading exists it is at least twice the slowest local sanitizer reading (tasks T018).
set_tests_properties(wire_seed_hook_tests PROPERTIES
  LABELS "100;wire;capi;session"
  ENVIRONMENT "FIXPP_WIRE_CONFORMANCE_DIR=${WIRE_CONFORMANCE_DIR};TSAN_OPTIONS=halt_on_error=1 suppressions=${CMAKE_SOURCE_DIR}/tools/tsan/asio.supp"
  TIMEOUT 300)

# W2 (.specify/665-736-group-context.md §2.6, the `w2` label): label w2 on each entry of this file
# whose sources W2 edits (re-derive: `git diff --name-only origin/main..HEAD -- tests`, mapped
# through compile_commands.json to targets and `ctest --show-only=json-v1` to entries). Select
# with `-L '^w2$'`. APPEND, at the end of the file, so it follows every LABELS setter for these
# entries.
set_property(TEST wire_pure_tests APPEND PROPERTY LABELS w2)
set_property(TEST ${wire_dict_entries} APPEND PROPERTY LABELS w2)
set_property(TEST wire_seed_hook_tests APPEND PROPERTY LABELS w2)
