# tests/dictionary/CMakeLists.txt
# 068-test-binary-grouping: isolation-safe dictionary tests are grouped into
# whole-binary add_test executables (bucketed by shared link-deps ∩ the
# "dictionary" label); isolation-sensitive tests stay standalone. Each grouped
# binary carries LABELS "dictionary" so `ctest -L dictionary` selects the
# grouped entries which each run all their cases. Dispositions + `-R`→`-L`
# replacements are recorded in specs/068-test-binary-grouping/dispositions.md.
# Reference precedent: tests/core/CMakeLists.txt.

find_package(GTest CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)

# The self-test copies the directories the gate scans into a temp dir, seeds
# only that copy, and runs the gate on it with `--root`; it never edits the
# source tree, so it needs no RUN_SERIAL and no lock shared with the git-clean
# `fixpp::dict::codegen-build-graph-check`. A copy the gate cannot read makes
# the RED arms pass VACUOUSLY (they expect exit 1, which the G1 liveness
# "scanner broken" failure also gives); the clean arm, run on the same copy,
# is the one that fails in that state.
add_test(NAME dictionary_snapshot_exclusivity_gate
  COMMAND bash "${CMAKE_SOURCE_DIR}/tools/test_dictionary_snapshot_exclusivity_gate.sh"
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

# Path to vendored XML fixtures so tests can locate them regardless of
# build-tree depth (used by load(path, mr) AC-L1 / AC-L2 paths and the
# round-trip / determinism / dictionary_lookup suites).
set(FIXPP_DICT_DATA_DIR "${CMAKE_SOURCE_DIR}/dictionaries")

# ── Grouped bucket: pure/stateless dictionary tests (15 .cpp → 1 binary) ──────
# Label-homogeneous "dictionary". pugixml is unioned in for round_trip and
# reused_tag_census (raw-XML ground-truth scans); harmless for the others.
add_executable(dictionary_pure_tests
  ref_shape_test.cpp
  loader_disposition_test.cpp     # 083 T035/T042: FR-006 / FR-006a / FR-023 dispositions
  xml_loader_test.cpp
  xml_loader_component_group_pairs_test.cpp  # 091 T007: C-2.5a component/group pairing
  xml_loader_enum_test.cpp        # 075 T012/T013: enum-value parse + loader strictness
  xml_enum_codeset_test.cpp       # 075 T028: enum_values() census + exposure witness
  round_trip_test.cpp
  determinism_test.cpp
  negative_paths_test.cpp
  parser_error_test.cpp
  lookup_test.cpp
  version_profile_test.cpp
  field_traits_test.cpp
  version_registry_test.cpp
  table_view_test.cpp
  required_scope_test.cpp          # fixpp#201: message-level required scope (group leak)
  defect_a_group_context_test.cpp
  reused_tag_census_test.cpp
  test_072_delimiter_guard_test.cpp  # 072 US1: load-time nested==parent delimiter guard witness
  oom_injection_test.cpp          # local failing_pmr_resource seam — no global state
  dictionary_snapshot_test.cpp    # fixpp#215 item 1 (Option C): A1-A5 boundary pins + seam 4 alias identity
  test_102_name_offset.cpp         # 102 T010: the name-offset oracle (name pool, src/dictionary)
  test_102_component_identity.cpp  # 102 T011: XML component identity, overlay crossing
  test_102_run_readers.cpp         # 102 T018: run readers, hand-built handle (src/dictionary)
  test_w2_dedup_first_seen.cpp     # W2 D-685-1: the first-seen survivor (design note §3.5)
)
target_link_libraries(dictionary_pure_tests PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(dictionary_pure_tests PRIVATE
  "${CMAKE_SOURCE_DIR}/tests"
  # Gate B r1 F1: loader_disposition_test.cpp includes the private
  # dictionary_internal.hpp directly (detail::find_incomplete_group_context()
  # unit test + the FR-023 test seam), same pattern as
  # dictionary_fixt_header_merge_test below.
  "${CMAKE_SOURCE_DIR}/src/dictionary")
target_compile_definitions(dictionary_pure_tests PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
  # 083 T035 (W-6): loader_disposition_test.cpp loads all TEN shipped
  # dictionaries under the fail-closed default, Orchestra included. Spelled out
  # rather than reusing FIXPP_ORCHESTRA_DATA_DIR, which this file sets further
  # down via a `set(FIXPP_ORCHESTRA_DATA_DIR ...)` and so would expand empty here.
  "FIXPP_ORCHESTRA_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries/orchestra\""
  # Gate B r2 (fixpp#216 P1-A downgraded): loader_disposition_test.cpp calls the
  # FR-023 test seam `detail::set_force_incomplete_group_context_for_testing`,
  # whose namespace-scope declaration in dictionary_internal.hpp is
  # FIXPP_TEST_HOOKS-gated.
  FIXPP_TEST_HOOKS)
add_test(NAME dictionary_pure_tests COMMAND dictionary_pure_tests)
# 083 joins this bucket with loader_disposition_test (T035/T042, the FR-006 /
# FR-006a / FR-023 dispositions) — labelled `083` so the feature selector
# reaches it, same rationale as wire_dict_tests above.
set_tests_properties(dictionary_pure_tests PROPERTIES LABELS "dictionary;075;083;091")
# 097-fix-latest-applverid-10: label 097 (contracts W-10 expected list). APPEND, after the last
# LABELS setter for this entry, so the existing labels survive.
set_property(TEST dictionary_pure_tests APPEND PROPERTY LABELS 097)
# 098-dialect-overlay: label 098 (tasks.md, Expected ctest list). APPEND, after the last
# LABELS setter for this entry, so the existing labels survive. negative_paths_test.cpp,
# which stays in this bucket, holds a 098 coverage cell.
set_property(TEST dictionary_pure_tests APPEND PROPERTY LABELS 098)
# 099-fixt-appl-version-validation: label 099 (tasks.md T003). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive. reused_tag_census_test.cpp and
# xml_enum_codeset_test.cpp, which stay in this bucket, hold expected values 099 updated.
set_property(TEST dictionary_pure_tests APPEND PROPERTY LABELS 099)
# 100-wire-group-read-integrity: label 100 (tasks.md T003). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive. loader_disposition_test.cpp, which
# stays in this bucket, holds cells 100 updated.
set_property(TEST dictionary_pure_tests APPEND PROPERTY LABELS 100)
# 102-dict-width-multichar-type: label 102 (tasks.md T004). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST dictionary_pure_tests APPEND PROPERTY LABELS 102)
# W2 (B96): label w2 (design note §2.6 header). APPEND, after the last LABELS setter for this
# entry, so the existing labels survive.
set_property(TEST dictionary_pure_tests APPEND PROPERTY LABELS w2)

# ── 098-dialect-overlay: the overlay witnesses W-0..W-4 and W-9's status-mapping rows ──
# Pure, single-threaded cells like the bucket above, so grouped (const §VII.8); buckets of
# their own only because their cells are slow under msvc-asan, and one ctest entry must stay
# under CI's per-test timeout. Compiled as they were inside dictionary_pure_tests: the same
# link libraries, include directories and definitions. FIXPP_ORCHESTRA_DATA_DIR is spelled
# out for the reason given in the bucket above.
# 103 (tasks T161): W-2's vendored-bases suite and its empty-overlay suite moved, as whole
# source files, to entries of their own, split by whole TEST/TEST_P suite, never by instance
# or filter. TIMEOUT: each entry's value is at least twice its PROJECTED reading on CI's
# slowest sanitizer lane, and under CI's `--timeout` guard. The projection: the entry's share
# of the Debug run's per-suite durations (gtest's `[       OK ] <Suite>.<Cell> (N ms)` lines,
# summed per suite and per file) applied to the slowest CI reading of the single entry the
# three were, since a passing entry's CI log carries no per-cell lines. Re-check from a CI
# log of each sanitizer lane: `grep -E 'Test +#[0-9]+: dictionary_overlay(_w2|_w2_empty)?_tests '`;
# twice each reading must stay under the guard.
function(add_dictionary_overlay_bucket target timeout)
  add_executable(${target} ${ARGN})
  target_link_libraries(${target} PRIVATE
    fixpp_dictionary
    pugixml::pugixml
    GTest::gtest
    GTest::gtest_main
  )
  target_include_directories(${target} PRIVATE
    "${CMAKE_SOURCE_DIR}/tests"
    # tests/support/dictionary_test_access.hpp includes the private dictionary_internal.hpp.
    "${CMAKE_SOURCE_DIR}/src/dictionary")
  target_compile_definitions(${target} PRIVATE
    "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
    # The hand-written overlay fixtures and references.
    "FIXPP_098_FIXTURE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/fixtures/098\""
    "FIXPP_ORCHESTRA_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries/orchestra\""
    FIXPP_TEST_HOOKS)
  add_test(NAME ${target} COMMAND ${target})
  set_tests_properties(${target} PROPERTIES LABELS "dictionary;098" TIMEOUT ${timeout})
  # 102-dict-width-multichar-type: label 102 (tasks.md T004). APPEND, after the last LABELS
  # setter for this entry, so the existing labels survive.
  set_property(TEST ${target} APPEND PROPERTY LABELS 102)
endfunction()
add_dictionary_overlay_bucket(dictionary_overlay_tests 1000
  dictionary_equivalence_test.cpp  # 098 W-0: the dictionary comparator's self-test
  overlay_equivalence_test.cpp     # 098 W-1/W-4, W-2's at-cap and Orchestra rows
  overlay_refusal_test.cpp         # 098 W-3: the overlay's refusals; W-9's status-mapping rows
  test_102_overlay_ids.cpp         # 102 T014: Orchestra overlay ids past 65535 (read seam)
)
add_dictionary_overlay_bucket(dictionary_overlay_w2_tests 1500
  overlay_equivalence_w2_test.cpp        # 098 W-2: the vendored bases (103 T161)
)
add_dictionary_overlay_bucket(dictionary_overlay_w2_empty_tests 900
  overlay_equivalence_w2_empty_test.cpp  # 098 W-2: the empty overlay on every runtime base
)

# ── 099-fixt-appl-version-validation: W-17 and W-21's dictionary half ─────────
# Pure, single-threaded cells like the bucket above, so grouped (const §VII.8); a bucket of
# their own only because their cells are slow under msvc-asan, and one ctest entry must stay
# under CI's per-test timeout (the owner's ruling, tasks.md's **Binaries**).
# Compiled as they were inside dictionary_pure_tests: the same link libraries, include
# directories and definitions. No TIMEOUT property, so CI's `--timeout 1800` governs; the
# condition is that each entry's run on CI's slowest lane stays under it. Re-derive from a CI
# log: `grep -E 'Test +#[0-9]+: dictionary_(pure|099)_tests[a-z_]* '`.
add_executable(dictionary_099_tests
  test_099_fixt_framing_table_view.cpp  # 099 T006, T024 (W-17)
  test_099_fixt_header_tag_sets.cpp     # 099 T025 (W-21, dictionary half)
)
target_link_libraries(dictionary_099_tests PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(dictionary_099_tests PRIVATE
  "${CMAKE_SOURCE_DIR}/tests"
  "${CMAKE_SOURCE_DIR}/src/dictionary")
target_compile_definitions(dictionary_099_tests PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
  "FIXPP_ORCHESTRA_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries/orchestra\""
  FIXPP_TEST_HOOKS)
# Several entries over the one binary (cmake/FixppGtestParts.cmake): the PART is the W17Overload
# cells that build the most tables; every other case is the `dictionary_099_tests` entry. An entry
# past about 60 % of the guard is split by another PART (R-W2-65).
fixpp_add_gtest_parts(dictionary_099_tests dictionary_099_entries
  PART "overload_tables=W17/W17Overload.ExtraPairsFormDiffersInThePairStoresOnly/*:W17/W17Overload.EveryStoreEqualButTheNamedExceptions/*:W17/W17Overload.EveryFormIsOneWalk/*")
set_tests_properties(${dictionary_099_entries} PROPERTIES LABELS "dictionary;099")

# ── fixpp#675: files split out of dictionary_pure_tests, each in an entry of its own ───────
# Pure, single-threaded cells like the bucket above, so grouped (const §VII.8); out of
# dictionary_pure_tests only because that entry ran past CI's per-test timeout on the slowest
# sanitizer lanes with them in it. Compiled as they were inside
# dictionary_pure_tests: the same link libraries, include directories and definitions.
# TIMEOUT: each entry's value is at least twice its slowest reading on CI's sanitizer lanes and
# under CI's `--timeout` guard. Re-derive from a CI log:
# `grep -E 'Test +#[0-9]+: dictionary_10[01]_tests '`, and for a run that did not finish, the
# sum of gtest's `[       OK ] <Suite>.<Cell> (N ms)` lines per suite.
function(add_dictionary_feature_bucket target label timeout)
  add_executable(${target} ${ARGN})
  target_link_libraries(${target} PRIVATE
    fixpp_dictionary
    fixpp_wire
    pugixml::pugixml
    GTest::gtest
    GTest::gtest_main
  )
  target_include_directories(${target} PRIVATE
    "${CMAKE_SOURCE_DIR}/tests"
    "${CMAKE_SOURCE_DIR}/src/dictionary")
  target_compile_definitions(${target} PRIVATE
    "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
    "FIXPP_ORCHESTRA_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries/orchestra\""
    FIXPP_TEST_HOOKS)
  add_test(NAME ${target} COMMAND ${target})
  set_tests_properties(${target} PROPERTIES LABELS "dictionary;${label}" TIMEOUT ${timeout})
endfunction()
# 100 T028: the registration stores, records, D2 sweep. fixpp_wire: the cells read the stores
# through dict_hooks::for_table_view (parser.hpp).
add_dictionary_feature_bucket(dictionary_100_tests 100 900 test_100_registration_records.cpp)
# 102-dict-width-multichar-type: label 102 (tasks.md T004; T015b and T034a edit
# test_100_registration_records.cpp). APPEND, after the entry's LABELS setter.
set_property(TEST dictionary_100_tests APPEND PROPERTY LABELS 102)
# 101 T029: W101-15, table_view::tag_defined.
add_dictionary_feature_bucket(dictionary_101_tests 101 900 test_101_tag_defined.cpp)
# fixpp#650 (.specify/650-676-677-loader-guards.md §5): the base dictionary's own limits.
add_dictionary_feature_bucket(dictionary_650_tests 650 900 test_650_base_loader_guards.cpp)
# 063 T017: the per-collision membership guards. Labels: the ones dictionary_pure_tests carries,
# so every label selection that reached these cells inside it still does.
add_dictionary_feature_bucket(dictionary_collision_guards_tests "075;083;091;097;098;099;100" 1650
  collision_membership_guards_test.cpp)

# ── Standalone: isolation-sensitive dictionary tests (FR-002) ─────────────────
# Each keeps its own executable + add_test(NAME <target>) so its name, labels,
# and special properties survive. Reasons in dispositions.md.
set(FIXPP_DICT_STANDALONE
  dictionary_pmr_allocation_test                   # in-TU global-new alloc counting
  dictionary_concurrent_readers_test              # genuinely concurrent (std::thread)
  dictionary_group_context_lookup_alloc_gate_test # alloc gate + mallocnesia -R by name
)
foreach(target IN LISTS FIXPP_DICT_STANDALONE)
  string(REGEX REPLACE "^dictionary_" "" src_stem "${target}")
  add_executable(${target} "${src_stem}.cpp")
  target_link_libraries(${target} PRIVATE
    fixpp_dictionary
    GTest::gtest
    GTest::gtest_main
  )
  target_include_directories(${target} PRIVATE
    "${CMAKE_SOURCE_DIR}/tests")
  target_compile_definitions(${target} PRIVATE
    "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\"")
  add_test(NAME ${target} COMMAND ${target})
  set_tests_properties(${target} PROPERTIES LABELS dictionary)
endforeach()

# ── 075-live-wire-enum-validation: table_view::enum_valid unit witnesses ─────
# Standalone (new; needs its own "075" label so `ctest -L 075` selects it
# without widening the "dictionary"-only pure bucket's LABELS). T017/T018/T019.
add_executable(dictionary_table_view_enum_domain_test table_view_enum_domain_test.cpp)
target_link_libraries(dictionary_table_view_enum_domain_test PRIVATE
  fixpp_dictionary
  GTest::gtest
  GTest::gtest_main
)
add_test(NAME dictionary_table_view_enum_domain_test COMMAND dictionary_table_view_enum_domain_test)
set_tests_properties(dictionary_table_view_enum_domain_test PROPERTIES LABELS "075;dictionary")

# ── fixpp#456 seam 1: the compile-time seal witness ─────────────────────────
# An ORDINARY TU, deliberately NOT a WILL_FAIL negative-compile target: such a
# target passes for any compile error at all (design §6 seam 1 gives the reasons,
# and tests/consumer/CMakeLists.txt rule 2 already wrote the argument down). Its
# own "456" label selects it without widening the dictionary-only bucket.
add_executable(dictionary_table_view_seal_compile_test table_view_seal_compile_test.cpp)
target_link_libraries(dictionary_table_view_seal_compile_test PRIVATE
  fixpp_dictionary
  GTest::gtest
  GTest::gtest_main
)
add_test(NAME dictionary_table_view_seal_compile_test
  COMMAND dictionary_table_view_seal_compile_test)
set_tests_properties(dictionary_table_view_seal_compile_test PROPERTIES LABELS "456;dictionary")

# ── fixpp#456 seam 4: builder/as_table_view() differential ───────────────────
# Standalone rather than folded into the pure bucket's table_view_test.cpp: it needs
# its own "456" label — same reason dictionary_table_view_enum_domain_test above is
# standalone for "075" — and it must stay buildable independently of the rest of the
# dictionary test tree.
add_executable(dictionary_table_view_builder_differential_test
  table_view_builder_differential_test.cpp)
target_link_libraries(dictionary_table_view_builder_differential_test PRIVATE
  fixpp_dictionary
  GTest::gtest
  GTest::gtest_main
)
# tests/support/fix44_dictionary.hpp — same pattern as the reify_* bucket below.
target_include_directories(dictionary_table_view_builder_differential_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests")
target_compile_definitions(dictionary_table_view_builder_differential_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\"")
add_test(NAME dictionary_table_view_builder_differential_test
  COMMAND dictionary_table_view_builder_differential_test)
set_tests_properties(dictionary_table_view_builder_differential_test PROPERTIES
  LABELS "456;dictionary")

# ── fixpp#426 Gate B r7 N-3: Length+Data pair state under allocation failure ──
# Standalone, not in the pure bucket: it replaces global operator new to fail one
# allocation at a time ([const §VII.8]'s isolation-sensitive carve-out, the same
# seam as reify_membership_copy_oom_test). Its own "426" label selects it without
# widening the dictionary-only bucket.
add_executable(dictionary_table_view_pair_oom_test table_view_pair_oom_test.cpp)
target_link_libraries(dictionary_table_view_pair_oom_test PRIVATE
  fixpp_dictionary
  GTest::gtest
  GTest::gtest_main
)
add_test(NAME dictionary_table_view_pair_oom_test COMMAND dictionary_table_view_pair_oom_test)
set_tests_properties(dictionary_table_view_pair_oom_test PROPERTIES LABELS "426;dictionary")

# 100-wire-group-read-integrity (T067): the record stores' strong guarantee, one failed
# allocation at a time, through the same TU-local global operator new seam.
add_executable(dictionary_100_record_store_oom_test test_100_record_store_oom.cpp)
target_link_libraries(dictionary_100_record_store_oom_test PRIVATE
  fixpp_dictionary
  GTest::gtest
  GTest::gtest_main
)
add_test(NAME dictionary_100_record_store_oom_test COMMAND dictionary_100_record_store_oom_test)
set_tests_properties(dictionary_100_record_store_oom_test PROPERTIES LABELS "100;dictionary")
# 102-dict-width-multichar-type: label 102 (tasks.md T004). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive. Its source is unchanged: it injects
# allocation failure into the record stores whose writers 102 changes.
set_property(TEST dictionary_100_record_store_oom_test APPEND PROPERTY LABELS 102)

# ── fixpp#650 (.specify/650-676-677-loader-guards.md §5, "Stack fit at 256") ──
# Standalone: a load that overflows its bounded stack ends the process it runs in. The definition makes the cells skip under coverage, and under UBSan, for which GCC has no macro; TSan is read from the compiler.
add_executable(dictionary_650_stack_fit_test test_650_stack_fit.cpp)
target_link_libraries(dictionary_650_stack_fit_test PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(dictionary_650_stack_fit_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests"
  "${CMAKE_SOURCE_DIR}/src/dictionary")
if(FIXPP_ENABLE_COVERAGE OR (FIXPP_ENABLE_UBSAN AND NOT FIXPP_ENABLE_ASAN))
  target_compile_definitions(dictionary_650_stack_fit_test PRIVATE FIXPP_650_INSTRUMENTED_BUILD)
endif()
add_test(NAME dictionary_650_stack_fit_test COMMAND dictionary_650_stack_fit_test)
set_tests_properties(dictionary_650_stack_fit_test PROPERTIES LABELS "650;dictionary")

# ── 098-dialect-overlay: the overlay splice under a failing pugixml allocator ──
# Standalone, not in the pure bucket: it installs pugixml's process-global
# allocation hook ([const §VII.8]'s isolation-sensitive carve-out), from its own
# main(), before any pugixml object exists.
add_executable(dictionary_overlay_pugi_oom_test overlay_pugi_oom_test.cpp)
target_link_libraries(dictionary_overlay_pugi_oom_test PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
)
target_include_directories(dictionary_overlay_pugi_oom_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests"
  "${CMAKE_SOURCE_DIR}/src/dictionary")
target_compile_definitions(dictionary_overlay_pugi_oom_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
  "FIXPP_098_FIXTURE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/fixtures/098\"")
add_test(NAME dictionary_overlay_pugi_oom_test COMMAND dictionary_overlay_pugi_oom_test)
set_tests_properties(dictionary_overlay_pugi_oom_test PROPERTIES LABELS "098;dictionary")

# ── 074-orchestra-native-reader: native Orchestra reader test bucket ─────────
# Grouped whole-binary executable (const §VII.8), LABELS "dictionary;orchestra";
# selected by `ctest -L orchestra`. NO gtest_discover_tests. pugixml is unioned
# in for raw-XML ground-truth scans (T012/T022). FIXPP_ORCHESTRA_DATA_DIR points
# at the vendored OrchestraFIXLatest.xml; FIXPP_DICT_DATA_DIR kept for the
# T024/T022 QuickFIX-XML no-regression + wrong-grammar pins.
set(FIXPP_ORCHESTRA_DATA_DIR "${CMAKE_SOURCE_DIR}/dictionaries/orchestra")

# 082 T006: reused_tag_census_test.cpp's Orchestra-FIX-Latest leg (not in
# kRuntimeDicts, which is QuickFIX-XML-only) needs the Orchestra dir too.
target_compile_definitions(dictionary_pure_tests PRIVATE
  "FIXPP_ORCHESTRA_DATA_DIR=\"${FIXPP_ORCHESTRA_DATA_DIR}\"")

# 074 T021 (FR-007/SC-007) — supply-chain integrity gate: recompute the sha1 of
# the vendored OrchestraFIXLatest.xml at configure time (portable file(SHA1),
# Linux + MSVC) and hard-fail if it drifts from the spike's grade-1 pin. This is
# the "scripted check" arm of T021; the gtest OrchestraProvenance covers the
# UPSTREAM/LICENSE/NOTICE artifacts.
set(FIXPP_ORCHESTRA_XML "${FIXPP_ORCHESTRA_DATA_DIR}/OrchestraFIXLatest.xml")
set(FIXPP_ORCHESTRA_SHA1_PIN "26f60db1c1f52d169d3b6825ac68800abf487fde")
if(NOT EXISTS "${FIXPP_ORCHESTRA_XML}")
  message(FATAL_ERROR "074: vendored Orchestra source missing: ${FIXPP_ORCHESTRA_XML}")
endif()
file(SHA1 "${FIXPP_ORCHESTRA_XML}" _fixpp_orchestra_sha1)
if(NOT _fixpp_orchestra_sha1 STREQUAL "${FIXPP_ORCHESTRA_SHA1_PIN}")
  message(FATAL_ERROR
    "074 supply-chain integrity FAIL: ${FIXPP_ORCHESTRA_XML}\n"
    "  computed sha1 = ${_fixpp_orchestra_sha1}\n"
    "  pinned  sha1 = ${FIXPP_ORCHESTRA_SHA1_PIN}\n"
    "  The vendored file is wrong or tampered — do NOT proceed; re-vendor from the pinned commit.")
endif()

add_executable(dictionary_orchestra_tests
  orchestra_loader_test.cpp
)
target_link_libraries(dictionary_orchestra_tests PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(dictionary_orchestra_tests PRIVATE
  "${CMAKE_SOURCE_DIR}/tests")
target_compile_definitions(dictionary_orchestra_tests PRIVATE
  "FIXPP_ORCHESTRA_DATA_DIR=\"${FIXPP_ORCHESTRA_DATA_DIR}\""
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\"")
add_test(NAME dictionary_orchestra_tests COMMAND dictionary_orchestra_tests)
set_tests_properties(dictionary_orchestra_tests PROPERTIES LABELS "dictionary;orchestra")
# 097-fix-latest-applverid-10: label 097 (contracts W-10 expected list). APPEND, after the last
# LABELS setter for this entry, so the existing labels survive.
set_property(TEST dictionary_orchestra_tests APPEND PROPERTY LABELS 097)
# 102-dict-width-multichar-type: label 102 (tasks.md T004). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST dictionary_orchestra_tests APPEND PROPERTY LABELS 102)

# ── 080-orchestra-runtime-load: dict::load_any shared dispatch helper ───────
# Grouped whole-binary executable (const §VII.8), LABELS "dictionary;orchestra;080";
# selected by `ctest -L 080`. Mirrors the dictionary_orchestra_tests block
# above; reuses the same FIXPP_ORCHESTRA_DATA_DIR / FIXPP_DICT_DATA_DIR vars.
add_executable(dictionary_load_any_tests
  load_any_test.cpp
)
target_link_libraries(dictionary_load_any_tests PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(dictionary_load_any_tests PRIVATE
  "${CMAKE_SOURCE_DIR}/tests")
target_compile_definitions(dictionary_load_any_tests PRIVATE
  "FIXPP_ORCHESTRA_DATA_DIR=\"${FIXPP_ORCHESTRA_DATA_DIR}\""
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
  # 080 T015 (FR-004 single-dispatch source-inspection gate): repo src root so
  # the gate can read the two call-site TUs + the sole sniff TU verbatim.
  "FIXPP_SRC_DIR=\"${CMAKE_SOURCE_DIR}/src\"")
add_test(NAME dictionary_load_any_tests COMMAND dictionary_load_any_tests)
set_tests_properties(dictionary_load_any_tests PROPERTIES LABELS "dictionary;orchestra;080")

# ── 075-live-wire-enum-validation T021: dictionary census gates ──────────────
# STANDALONE (const §VII.8) — an exact-set completeness gate is
# isolation-sensitive. Scans the shipped dictionaries/*.xml directly via
# pugixml (SC-010/SC-011) rather than a hand-maintained expectation list.
# Reuses reused_tag_census.hpp's kRuntimeDicts (the nine) and
# FIXPP_ORCHESTRA_DATA_DIR (set above by the 074 block).
add_executable(dictionary_dict_enum_census_test dict_enum_census_test.cpp)
target_link_libraries(dictionary_dict_enum_census_test PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(dictionary_dict_enum_census_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests")
target_compile_definitions(dictionary_dict_enum_census_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
  "FIXPP_ORCHESTRA_DATA_DIR=\"${FIXPP_ORCHESTRA_DATA_DIR}\"")
add_test(NAME dictionary_dict_enum_census_test COMMAND dictionary_dict_enum_census_test)
set_tests_properties(dictionary_dict_enum_census_test PROPERTIES LABELS "075;dictionary;census")

# ── 098-dialect-overlay W-7 (contracts/witnesses.md): the declared header store per
# vendored dictionary — STANDALONE (const §VII.8), both halves are exact-set
# censuses over the shipped dictionaries. Enumerates them as the 075 block above does
# (kRuntimeDicts + FIXPP_ORCHESTRA_DATA_DIR). `src/session` is on the include path for
# the self-contained `send_header_tags.hpp`, read without linking fixpp_session.
add_executable(dictionary_098_header_census_test header_tags_test.cpp)
target_link_libraries(dictionary_098_header_census_test PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(dictionary_098_header_census_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests"
  "${CMAKE_SOURCE_DIR}/src/session")
target_compile_definitions(dictionary_098_header_census_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
  "FIXPP_ORCHESTRA_DATA_DIR=\"${FIXPP_ORCHESTRA_DATA_DIR}\"")
add_test(NAME dictionary_098_header_census_test COMMAND dictionary_098_header_census_test)
set_tests_properties(dictionary_098_header_census_test PROPERTIES LABELS "dictionary;098;census")
# 102-dict-width-multichar-type: label 102 (tasks.md T004). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST dictionary_098_header_census_test APPEND PROPERTY LABELS 102)

# ── 079-required-presence-scope T015-T017: required-set census (Contract 1 +
# 1a) — STANDALONE (const §VII.8) exact-set completeness gate, selected via
# `-R required_scope_census` (Article VII §8 carve-out). Links the codegen
# tool's ir.cpp directly (mirrors codegen_067_emit_builders_unit_test —
# tests/codegen/CMakeLists.txt) for the IR safety-net leg; host-tool-only, no
# generated-header dependency (fixpp_codegen_generate NOT required).
add_executable(dictionary_required_scope_census_test
  required_scope_census_test.cpp
  "${CMAKE_SOURCE_DIR}/tools/codegen/fixpp-codegen/ir.cpp"
)
target_include_directories(dictionary_required_scope_census_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests"
  "${CMAKE_SOURCE_DIR}/tools/codegen/fixpp-codegen"
)
target_link_libraries(dictionary_required_scope_census_test PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_compile_definitions(dictionary_required_scope_census_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
  "FIXPP_ORCHESTRA_DATA_DIR=\"${FIXPP_ORCHESTRA_DATA_DIR}\"")
add_test(NAME required_scope_census COMMAND dictionary_required_scope_census_test)
set_tests_properties(required_scope_census PROPERTIES LABELS "dictionary;079;census")

# ── 081-strict-validation-residuals T005/T006: FIXT.1.1 framing-table
# non-circular census (Concern A) — STANDALONE (const §VII.8) exact-set
# completeness gate, mirroring required_scope_census_test above. Includes the
# private production header src/dictionary/fixt_framing_table.hpp via an
# explicit target_include_directories seam (same pattern as ir.hpp above).
add_executable(dictionary_fixt_header_merge_test fixt_header_merge_test.cpp)
target_include_directories(dictionary_fixt_header_merge_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests"
  "${CMAKE_SOURCE_DIR}/src/dictionary")
target_link_libraries(dictionary_fixt_header_merge_test PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_compile_definitions(dictionary_fixt_header_merge_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\"")
add_test(NAME fixt_header_merge COMMAND dictionary_fixt_header_merge_test)
set_tests_properties(fixt_header_merge PROPERTIES LABELS "dictionary;081;census")

# ── 083-group-delimiter-resolution T006: all-ten delimiter census (FR-002/
# FR-010/FR-012/FR-013/FR-015) — STANDALONE (const §VII.8) exact-set
# completeness gate, mirroring required_scope_census_test above. Foundational
# RED pin: the assertions express the POST-FIX target (every defect bucket
# zero), so this is expected to FAIL until Phase 3/5's loader fix lands (see
# spec.md's Baseline table: 335 wrong-delimiter / 52 polluted / 30
# unregistered measured on today's tree). Own TIMEOUT — this sweeps a
# comparable corpus to required_scope_census (~35s) plus a second discovery
# discrimination pass per context, so generous headroom.
#
# The bound is sized for the SLOWEST preset that runs it, not for a plain build.
# The original 180 was derived from the ~35s plain-build figure; but the tier1
# matrix runs this bucket unfiltered under the sanitizers, and it measures
# **111.7 s under linux-clang-tsan** — 62% of the way to the cap, i.e. red on
# any CI runner ~1.6x slower than this host. Raised to 600 for the same ~4x
# headroom as wire_dict_tests (tests/wire/CMakeLists.txt), which hit the same
# defect for real on the tsan leg. Still bounds a non-termination to minutes.
add_executable(dictionary_delimiter_census_test delimiter_census_test.cpp)
target_include_directories(dictionary_delimiter_census_test PRIVATE
  "${CMAKE_SOURCE_DIR}/tests")
target_link_libraries(dictionary_delimiter_census_test PRIVATE
  fixpp_dictionary
  pugixml::pugixml
  GTest::gtest
  GTest::gtest_main
)
target_compile_definitions(dictionary_delimiter_census_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
  "FIXPP_ORCHESTRA_DATA_DIR=\"${FIXPP_ORCHESTRA_DATA_DIR}\"")
add_test(NAME delimiter_census COMMAND dictionary_delimiter_census_test)
set_tests_properties(delimiter_census PROPERTIES LABELS "dictionary;083;census" TIMEOUT 600)

# mallocnesia gate for the group-context lookup no-alloc test — re-runs the
# standalone binary under LD_PRELOAD so global malloc/calloc/realloc is
# intercepted (dual gate alongside the in-TU global operator-new counter;
# the interceptor is a build target, so this is registered on every FIXPP_MALLOCNESIA_SUPPORTED configuration — fixpp#448;
# rationale for the gate itself: feedback_tracking_pmr_resource_false_pass).

fixpp_add_mallocnesia_test(
  NAME dictionary_group_context_lookup_alloc_gate_test_mallocnesia
  TARGET dictionary_group_context_lookup_alloc_gate_test
  LABELS "dictionary;alloc_guard;063")

# ── US2 Reify tests ─────────────────────────────────────────────────────────
# These tests include generated <vXX>/Reify.hpp (build-tree only, AC-C4).
# fixpp_codegen_generate is defined in tests/codegen/CMakeLists.txt, which is
# add_subdirectory'd BEFORE tests/dictionary in the top-level CMakeLists.txt.
# The generated include dir is ${CMAKE_BINARY_DIR}/_codegen/include.
if(TARGET fixpp_codegen_generate)
  set(_REIFY_CODEGEN_INC "${CMAKE_BINARY_DIR}/_codegen/include")

  # Grouped reify bucket (4 .cpp → 1 binary), label "dictionary". All four use
  # only local pmr seams / anon-namespace helpers (isolation-safe, D3/D5).
  add_executable(dictionary_reify_tests
    reify_test.cpp
    reify_move_test.cpp
    reify_dispatch_test.cpp
    reify_oom_test.cpp            # local failing/counting pmr — no global new-handler
  )
  add_dependencies(dictionary_reify_tests fixpp_codegen_generate)
  target_link_libraries(dictionary_reify_tests PRIVATE
    fixpp_dictionary
    GTest::gtest
    GTest::gtest_main
  )
  target_include_directories(dictionary_reify_tests PRIVATE
    "${_REIFY_CODEGEN_INC}"
    "${CMAKE_SOURCE_DIR}/tests")
  target_compile_definitions(dictionary_reify_tests PRIVATE
    "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\""
    # 097-fix-latest-applverid-10 (contracts W-9 (c)): the generated header the
    # tier-OFF case reads at run time.
    "FIXPP_097_REIFY_DISPATCH_APPLICATION_HPP=\"${_REIFY_CODEGEN_INC}/fixpp/_dispatch/reify_dispatch_application.hpp\"")
  # 097-fix-latest-applverid-10 (contracts W-9 (c)): with the FIX Latest tier OFF
  # there is no vlatest dispatch arm; this definition selects the OFF-only case and
  # drops the ON-only ones in reify_dispatch_test.cpp.
  if(NOT FIXPP_CODEGEN_FIX_LATEST)
    target_compile_definitions(dictionary_reify_tests PRIVATE FIXPP_097_FIX_LATEST_TIER_OFF)
  endif()
  add_test(NAME dictionary_reify_tests COMMAND dictionary_reify_tests)
  set_tests_properties(dictionary_reify_tests PROPERTIES LABELS dictionary)
  # 097-fix-latest-applverid-10: label 097 (contracts W-10 expected list). APPEND, after the last
  # LABELS setter for this entry, so the existing labels survive.
  set_property(TEST dictionary_reify_tests APPEND PROPERTY LABELS 097)

  # Standalone reify tests (FR-002): a TSan seam + two label-heterogeneous 066
  # witnesses (their distinct label set forbids grouping under the "dictionary"
  # bucket — over-selection guard, D4).
  set(FIXPP_REIFY_STANDALONE
    reify_cross_strand_test           # TSan target (LABELS dictionary;tsan) + threads
    reify_membership_identity_test    # label-heterogeneous 066;dictionary;us1
    reify_membership_copy_oom_test    # global-new alloc counting + 066;dictionary;us1
    reify_shared_table_concurrency_test  # fixpp#495 T-17: threads, TSan target (495;dictionary;tsan)
    reify_shared_empty_view_concurrency_test  # W1 D-688-2 cell (e): threads, TSan target; one cell only
  )
  foreach(target IN LISTS FIXPP_REIFY_STANDALONE)
    add_executable(dictionary_${target} "${target}.cpp")
    add_dependencies(dictionary_${target} fixpp_codegen_generate)
    target_link_libraries(dictionary_${target} PRIVATE
      fixpp_dictionary
      GTest::gtest
      GTest::gtest_main
    )
    target_include_directories(dictionary_${target} PRIVATE
      "${_REIFY_CODEGEN_INC}"
      "${CMAKE_SOURCE_DIR}/tests")
    target_compile_definitions(dictionary_${target} PRIVATE
      "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\"")
    add_test(NAME dictionary_${target} COMMAND dictionary_${target})
    set_tests_properties(dictionary_${target} PROPERTIES LABELS dictionary)
  endforeach()

  # reify_cross_strand_test is a TSan target per [const §IX.2] / AC-R5/AC-T3.
  set_tests_properties(dictionary_reify_cross_strand_test PROPERTIES
    LABELS "dictionary;tsan")

  # fixpp#495 T-17 (`.specify/495-493-486-dict-reify-copy.md` §10): a TSan target.
  set_tests_properties(dictionary_reify_shared_table_concurrency_test PROPERTIES
    LABELS "495;dictionary;tsan")

  # W1 D-688-2 (`.specify/688-707-559-wire-headroom-token.md` §1.4a, cell (e)): a TSan target. Keep
  # it to its one cell, so that its process's first unknown_fields() call on the shared empty view
  # is made inside the cell's two threads.
  set_tests_properties(dictionary_reify_shared_empty_view_concurrency_test PROPERTIES
    LABELS "dictionary;tsan")

  # W2 D-736-1 (`.specify/665-736-group-context.md` §1.5): threads, a TSan target. Defined
  # outside FIXPP_REIFY_STANDALONE, whose foreach would add a whole-binary entry: the cells share
  # one process-wide view, so each runs in its own process, as its own entry. A filter that
  # matches nothing runs zero tests and exits 0, so each entry must print the one-test PASSED
  # line; a pass expression makes ctest ignore the exit code, so the fail expression catches a
  # failed assertion or a sanitizer report.
  add_executable(dictionary_reify_empty_view_group_concurrency_test
    reify_empty_view_group_concurrency_test.cpp)
  add_dependencies(dictionary_reify_empty_view_group_concurrency_test fixpp_codegen_generate)
  target_link_libraries(dictionary_reify_empty_view_group_concurrency_test PRIVATE
    fixpp_dictionary
    GTest::gtest
    GTest::gtest_main
  )
  target_include_directories(dictionary_reify_empty_view_group_concurrency_test PRIVATE
    "${_REIFY_CODEGEN_INC}"
    "${CMAKE_SOURCE_DIR}/tests")
  target_compile_definitions(dictionary_reify_empty_view_group_concurrency_test PRIVATE
    "FIXPP_DICT_DATA_DIR=\"${FIXPP_DICT_DATA_DIR}\"")
  foreach(_cell IN ITEMS
      GroupReadOnTwoNullHandles
      GroupSlicesStatusOnDisjointTags
      SetGroupContextThroughOffsets
      NestedGroupSlicesThroughOffsets
      StoredContextNotSeenThroughTheOtherHandle
      GroupSlicesStatusCachesNoRow
      NestedGroupSlicesCachesNoRow)
    add_test(NAME dictionary_reify_empty_view_group_concurrency_test_${_cell}
      COMMAND dictionary_reify_empty_view_group_concurrency_test
        --gtest_filter=ReifyEmptyViewGroupConcurrency.${_cell})
    set_tests_properties(dictionary_reify_empty_view_group_concurrency_test_${_cell} PROPERTIES
      LABELS "dictionary;tsan;736;w2"
      PASS_REGULAR_EXPRESSION "\\[  PASSED  \\] 1 test\\."
      FAIL_REGULAR_EXPRESSION "FAILED|ThreadSanitizer|AddressSanitizer|runtime error:")
  endforeach()

  # 066-dict-backed-inbound-parse T008: label override so `ctest -L 066`
  # (and the T021/T022 coverage-index / completeness audit) picks these up.
  set_tests_properties(dictionary_reify_membership_identity_test PROPERTIES
    LABELS "066;dictionary;us1")
  set_tests_properties(dictionary_reify_membership_copy_oom_test PROPERTIES
    LABELS "066;dictionary;us1")
else()
  message(STATUS
    "tests/dictionary: fixpp_codegen_generate not available; skipping US2 reify tests")
endif()

# 103-resend-logon-reset-fidelity (tasks.md T167): label 103 on each entry of this file whose
# sources a 103 task edits (re-derive: `git diff --name-only origin/main..HEAD -- tests`, mapped
# through compile_commands.json to targets and `ctest --show-only=json-v1` to entries).
# APPEND, at the end of the file, so it follows every LABELS setter for these entries.
set_property(TEST dictionary_overlay_tests APPEND PROPERTY LABELS 103)
set_property(TEST dictionary_overlay_w2_tests APPEND PROPERTY LABELS 103)
set_property(TEST dictionary_overlay_w2_empty_tests APPEND PROPERTY LABELS 103)

# W2 (.specify/665-736-group-context.md §2.6, the `w2` label): label w2 on each entry of this file
# whose sources W2 edits (re-derive as for 103 above). Select with `-L '^w2$'`. APPEND, at the end
# of the file, so it follows every LABELS setter for these entries.
set_property(TEST ${dictionary_099_entries} APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_100_tests APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_100_record_store_oom_test APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_overlay_tests APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_101_tests APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_orchestra_tests APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_098_header_census_test APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_group_context_lookup_alloc_gate_test APPEND PROPERTY LABELS w2)
# Entries whose sources include a tests/ header W2 edits (reused_tag_census.hpp,
# table_view_test_access.hpp), so a change there is selected by the label too.
set_property(TEST dictionary_collision_guards_tests APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_dict_enum_census_test APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_overlay_pugi_oom_test APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_overlay_w2_tests APPEND PROPERTY LABELS w2)
set_property(TEST dictionary_overlay_w2_empty_tests APPEND PROPERTY LABELS w2)
# The twin exists only where fixpp_add_mallocnesia_test registers it.
if(TEST dictionary_group_context_lookup_alloc_gate_test_mallocnesia)
  set_property(TEST dictionary_group_context_lookup_alloc_gate_test_mallocnesia APPEND PROPERTY LABELS w2)
endif()

# fixpp#650 (.specify/650-676-677-loader-guards.md §5, "Files and targets"): label 650 on each entry
# of this file whose sources, or the tests/ headers they include, the change edits (re-derive as for
# 103 above). APPEND, at the end of the file, so it follows every LABELS setter for these entries.
set_property(TEST dictionary_overlay_tests APPEND PROPERTY LABELS 650)
set_property(TEST dictionary_overlay_w2_tests APPEND PROPERTY LABELS 650)
set_property(TEST dictionary_overlay_w2_empty_tests APPEND PROPERTY LABELS 650)
set_property(TEST dictionary_overlay_pugi_oom_test APPEND PROPERTY LABELS 650)
