# tests/capi/CMakeLists.txt
find_package(GTest CONFIG REQUIRED)

# T015 (US2, SC-004) — occupancy-gate negative test: clean tree passes, a
# redefined/collided published slot makes tools/check_capi_occupancy.sh fail
# deterministically.
add_test(NAME capi_occupancy_negative
  COMMAND bash "${CMAKE_SOURCE_DIR}/tools/test_capi_occupancy_negative.sh")

# T005 (US1, SC-001) — pure-C compile+link smoke: header C-cleanliness gate.
# enable_language(C) must be invoked before add_executable with C sources.
enable_language(C)
add_executable(capi_version_smoke_c capi_version_smoke.c)
target_link_libraries(capi_version_smoke_c PRIVATE fixpp_capi)
# fixpp_capi (static) drags C++ runtime; the C linker driver cannot resolve those
# symbols — set LINKER_LANGUAGE CXX so CMake picks the C++ driver for linking.
set_target_properties(capi_version_smoke_c PROPERTIES LINKER_LANGUAGE CXX)
add_test(NAME capi_version_smoke_c COMMAND capi_version_smoke_c)

# T016 (US3, SC-003) — pure-C handle-catalogue compile+link smoke: the umbrella
# is C-clean and the 5 opaque handle typedefs + null/invalid codes are usable
# from C. LINKER_LANGUAGE CXX because fixpp_capi (static) drags the C++ runtime.
add_executable(capi_handles_compile_test handles_compile_test.c)
target_link_libraries(capi_handles_compile_test PRIVATE fixpp_capi)
set_target_properties(capi_handles_compile_test PROPERTIES LINKER_LANGUAGE CXX)
add_test(NAME capi_handles_compile COMMAND capi_handles_compile_test)

# #268 — the out-of-range acceptance test for fixpp_session_config_set_reset_seqnum_policy.
# ⚠️ IT IS IN C ON PURPOSE, and that is the fix rather than a packaging choice.
# Passing an out-of-range enum by value from C++ is a load of an invalid enum
# value — undefined behaviour in the CALLER, which UBSan reported on every run
# while the lane was recoverable and could not fail. Measured with clang-22 on one
# source compiled twice, `-x c` vs `-x c++`, nothing else changed: 0 reports as C,
# 2 as C++. So the language removes the UB instead of suppressing the diagnostic.
# Full reasoning at the top of the TU. LINKER_LANGUAGE CXX for the same reason as
# its two siblings above.
add_executable(capi_reset_seqnum_policy_range_test reset_seqnum_policy_range_test.c)
target_link_libraries(capi_reset_seqnum_policy_range_test PRIVATE fixpp_capi)
set_target_properties(capi_reset_seqnum_policy_range_test PROPERTIES LINKER_LANGUAGE CXX)
add_test(NAME capi_reset_seqnum_policy_range COMMAND capi_reset_seqnum_policy_range_test)

# T021 (US4, SC-005) — reentrancy-gate positive/negative test: the real surface
# passes; a 0-class or 2-class symbol makes tools/check_capi_reentrancy.sh fail.
add_test(NAME capi_reentrancy_negative
  COMMAND bash "${CMAKE_SOURCE_DIR}/tools/test_capi_reentrancy_negative.sh")

# ── 050 Feature B (and 051 T022) internal-seam include set ──────────────────
# lifecycle_test (T015/T016) + send_recv_test (T028/T029/T030) reach the engine-
# internal handles (capi_internal.hpp under src/capi) through the documented
# test-only seams (L-050-1 dict + L-050-5 transport endpoint) and use the
# session test support (minimal_dictionary.hpp under tests/support). thunk_split
# (T024) additionally arms the SC-006 send-throw seam via the FIXPP_TEST_HOOKS-
# gated set_send_throw_hook(). All link fixpp_capi (session/transport/tls/wire/dict).
# Defined BEFORE any target that references it (error_block_test T022 + Feature-B
# targets below both use this variable).
set(FIXPP_CAPI_FEATURE_B_INCLUDES
  "${CMAKE_CURRENT_SOURCE_DIR}"          # capi_loopback_support.hpp
  "${CMAKE_SOURCE_DIR}/src/capi"         # capi_internal.hpp + the public src tree
  "${CMAKE_SOURCE_DIR}/tests"            # support/minimal_dictionary.hpp
  # 083 T049: the W-11a seam (as_table_view_call_count) lives in the INTERNAL
  # dictionary header, mirroring the fixpp_capi::detail live-state-counter
  # precedent. This is the first tests/capi -> src/dictionary include.
  # tools/check_layers.py has no opinion here: it scans src/** and bindings/**
  # only (its main() glob patterns), never tests/.
  "${CMAKE_SOURCE_DIR}/src/dictionary"   # dictionary_internal.hpp (083 T049)
)

# ── 068-test-binary-grouping US2: capi_pure_tests grouped bucket (6 .cpp) ────
# No LABELS on any member (unset before AND after — preserves `-L capi`
# selectability exactly, since none of these 6 previously matched it). None
# calls fixpp_engine_start() (no C-ABI Engine worker threads spawned — see
# src/capi/capi_internal.hpp's `std::vector<std::thread> workers_`, the
# genuinely-concurrent discriminator for this module) and none touches global
# allocation state:
#   - capi_smoke_test / version_test / error_surface_test: no engine at all.
#   - config_builders_test: "Pure builder unit tests — no engine, no event
#     loop" (file header) — only uses the dict-handle helpers from
#     capi_loopback_support.hpp, never engine_start/session_open.
#   - thunk_split_test: an IN-PROCESS SIGABRT trap (sigaction/sigsetjmp +
#     siglongjmp), explicitly NOT gtest fork EXPECT_DEATH but scoped/restored
#     per-TEST via ScopedAbortTrap RAII — safe alongside sibling tests in one
#     process (same isolation argument the procedure grants fork-based
#     EXPECT_DEATH). Only constructs an UNSTARTED engine/session.
#   - abi_symbol_golden_test: a read-only `nm`-vs-golden-file + error-enum-
#     boundary completeness check — no global mutable state, no LABEL-scoped
#     `-L` selector to break.
#   - dict_overlay_capi_test (098 W-9 pure rows): dictionary loads, the mapping
#     function, and a session opened on an engine that is never started.
#   - capi_099_msg_version_test (099 W-10's clone cells): a Session on an io_context
#     the test pumps, no engine and no worker thread.
add_executable(capi_pure_tests
  capi_group_delimiter_ctx_test.cpp   # 083 T049/T053: W-11/11a/11b/12/13
  capi_smoke_test.cpp
  version_test.cpp
  error_surface_test.cpp
  config_builders_test.cpp
  thunk_split_test.cpp
  abi_symbol_golden_test.cpp
  dict_overlay_capi_test.cpp          # 098 W-9: the pure rows
  capi_099_msg_version_test.cpp       # 099 T085: W-10's clone cells
  test_100_group_getters.cpp          # 100 T010/T012: the C group getters' table
  test_100_section_divergent.cpp      # 100 T011: section arm, divergent definitions
  test_102_dict_load_capi.cpp         # 102 T021a: the loads' C-ABI result classes
  test_w2_dict_load_capi.cpp          # W2 R-W2-36 (1): dict.h's C-ABI 1.20 paragraphs
  test_650_dict_load_capi.cpp         # fixpp#650, #676, #763: dict.h's C-ABI 1.22 paragraphs
)
target_link_libraries(capi_pure_tests PRIVATE
  fixpp_capi
  fixpp_mock_clock   # 099 W-10: a Session on a mock clock, pumped by the test
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_pure_tests PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
  "${CMAKE_SOURCE_DIR}/src"   # 099 W-10: session/fixt_route_set.hpp, through the session witnesses' rig
)
# 102-dict-width-multichar-type T021a: test_102_dict_load_capi.cpp reads the overlay caps and the
# expansion budget from src/dictionary/overlay_merge.hpp (already on this entry's include path),
# which includes pugixml.hpp. The cell uses only the header's constants, so pugixml's include
# directories are added and nothing is linked.
find_package(pugixml CONFIG REQUIRED)
target_include_directories(capi_pure_tests PRIVATE
  $<TARGET_PROPERTY:pugixml::pugixml,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_definitions(capi_pure_tests PRIVATE
  FIXPP_DICT_DATA_DIR="${CMAKE_SOURCE_DIR}/dictionaries"
  FIXPP_ORCHESTRA_DATA_DIR="${CMAKE_SOURCE_DIR}/dictionaries/orchestra"
  FIXPP_CAPI_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
  # Declares the namespace-scope seams in capi_internal.hpp and dictionary_internal.hpp.
  FIXPP_TEST_HOOKS
  "FIXPP_CAPI_LIB=\"$<TARGET_FILE:fixpp_capi>\""
  "FIXPP_CAPI_GOLDEN=\"${CMAKE_SOURCE_DIR}/tests/abi/golden/fixpp_capi_symbols.txt\""
  # 098-dialect-overlay W-9: the overlay fixtures, which no data-directory
  # definition above reaches.
  "FIXPP_098_FIXTURE_DIR=\"${CMAKE_SOURCE_DIR}/tests/dictionary/fixtures/098\""
)
add_test(NAME capi_pure_tests COMMAND capi_pure_tests)
# 083 T062: this bucket carried NO labels, so `ctest -L capi` — the C-ABI gate
# command every feature's exit gate runs — silently skipped it. It holds
# 083's five C-ABI construction witnesses (W-11/11a/11b/12/13) AND the `nm`
# exported-symbol ABI golden (W-14, the current ABI gate since libabigail was
# retired), so an unlabelled bucket meant the ABI gate was not in the ABI
# label. Labelled `capi` (the bucket-wide selector) + `083` (feature-scoped),
# matching the convention the sibling capi buckets already use.
set_tests_properties(capi_pure_tests PROPERTIES LABELS "capi;083;abi;091")
# 092-garbled-frame-reject: label 092 (expected-ctest-092.txt). APPEND, after the
# last LABELS setter for this entry, so the existing labels survive.
set_property(TEST capi_pure_tests APPEND PROPERTY LABELS 092)
# 093-inbound-frame-dispositions: label 093 (expected-ctest-093.txt). APPEND, after the
# last LABELS setter for this entry, so the existing labels survive.
set_property(TEST capi_pure_tests APPEND PROPERTY LABELS 093)
# 098-dialect-overlay: label 098 (tasks.md, Expected ctest list). APPEND, after the last
# LABELS setter for this entry, so the existing labels survive.
set_property(TEST capi_pure_tests APPEND PROPERTY LABELS 098)
# 099-fixt-appl-version-validation: label 099 (tasks.md T003). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST capi_pure_tests APPEND PROPERTY LABELS 099)
# 100-wire-group-read-integrity: label 100 (tasks.md T003). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST capi_pure_tests APPEND PROPERTY LABELS 100)
# 102-dict-width-multichar-type: label 102 (tasks.md T004). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST capi_pure_tests APPEND PROPERTY LABELS 102)

# T004 (US1, SC-004) — 051 error-block foundational oracle (translate re-point +
# strerror + per-code-minor downgrade).  T022 (US5) appends live end-to-end arms
# over loopback — uses capi_internal.hpp (check_session seam) + the loopback
# support (L-050-1 dict + L-050-5 endpoint).  Include the Feature-B set.
add_executable(capi_error_block_test error_block_test.cpp)
target_link_libraries(capi_error_block_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_error_block_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_error_block COMMAND capi_error_block_test)

# T015/T016 (US1, SC-007) — engine + session lifecycle from C.
add_executable(capi_lifecycle_test lifecycle_test.cpp)
target_link_libraries(capi_lifecycle_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_lifecycle_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_lifecycle COMMAND capi_lifecycle_test)

# T015/T019/T025/T031 (US1/US2/US3) — engine+session lifecycle/op REJECTION arms:
# null-handle guards, register-before-start (FR-004/FR-011), major gate, clock /
# double-start surfacing, eager send validation, never-established close.
add_executable(capi_lifecycle_negative_test lifecycle_negative_test.cpp)
target_link_libraries(capi_lifecycle_negative_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_lifecycle_negative_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_lifecycle_negative COMMAND capi_lifecycle_negative_test)

# T028/T029/T030 (US3, SC-001/SC-008/FR-013a) — headline two-C-ABI-engine
# plaintext round-trip with the drain-thread reply path.
add_executable(capi_send_recv_test send_recv_test.cpp length_data_logon_refusal_test.cpp)
target_link_libraries(capi_send_recv_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_send_recv_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
# Issue #151: the reaped-close tests wait DETERMINISTICALLY for the acceptor to reach
# closed_drained through session_test_access::is_drained (tests/support/), avoiding a
# sleep that races the `closing` window; 091 FR-020's length_data_logon_refusal_test.cpp
# reads the same accessor. FIXPP_TEST_HOOKS declares the namespace-scope
# set_session_ever_established seam (capi_internal.hpp).
target_compile_definitions(capi_send_recv_test PRIVATE FIXPP_TEST_HOOKS)
# Split into separate ctest entries so WILL_FAIL is scoped ONLY to the deliberate
# ASan UAF witness (T029), not to the positive round-trip tests (CA-006/007).
# A binary-wide WILL_FAIL would invert a real ASan failure in the positive tests
# into a pass, silently masking CA-006/007 ASan coverage.
#
# capi_send_recv_positive — all tests EXCEPT the ASan UAF witness and the
#   logon-refusal cells (091 FR-020's CapiLogonMalformedCount.*, which run only in
#   capi_logon_malformed_count, 092's CapiLogonMalformedTag.*, which run only
#   in capi_logon_malformed_tag, and 092's CapiEstablishedMalformedFrame.*, which
#   run only in capi_established_malformed_frame): must PASS normally, including
#   under ASan (no WILL_FAIL).
# capi_send_recv_uaf_negative — ONLY the ASan witness: WILL_FAIL under ASan
#   (the process aborts on the deliberate stack-use-after-return); the test is
#   #if-guarded in the source, so without ASan it does not exist and the
#   negative entry exits 0 (no WILL_FAIL needed outside ASan).
add_test(NAME capi_send_recv_positive
    COMMAND capi_send_recv_test
        --gtest_filter=-CapiSendRecv.InboundHandleUseAfterReturnCaughtUnderAsan:CapiLogonMalformedCount.*:CapiLogonMalformedTag.*:CapiEstablishedMalformedFrame.*)
add_test(NAME capi_send_recv_uaf_negative
    COMMAND capi_send_recv_test
        --gtest_filter=CapiSendRecv.InboundHandleUseAfterReturnCaughtUnderAsan)
add_test(NAME capi_logon_malformed_count
    COMMAND capi_send_recv_test --gtest_filter=CapiLogonMalformedCount.*)
set_tests_properties(capi_logon_malformed_count PROPERTIES LABELS "capi;091")
add_test(NAME capi_logon_malformed_tag
    COMMAND capi_send_recv_test --gtest_filter=CapiLogonMalformedTag.*)
set_tests_properties(capi_logon_malformed_tag PROPERTIES LABELS "capi;092")
add_test(NAME capi_established_malformed_frame
    COMMAND capi_send_recv_test --gtest_filter=CapiEstablishedMalformedFrame.*)
set_tests_properties(capi_established_malformed_frame PROPERTIES LABELS "capi;092")
if(FIXPP_ENABLE_ASAN)
    set_tests_properties(capi_send_recv_uaf_negative PROPERTIES WILL_FAIL TRUE)
endif()

# T034a (US3, FR-013) — §VIII.5 zero-global-alloc gate for the on-strand receive
# trampoline (CapiApplication::fromApp). Runs the synchronous fromApp corpus as a
# plain test (markers no-op); the BINDING gate is the mallocnesia ctest entry below
# (global-malloc interception via LD_PRELOAD — a counting-resource alone false-passes).
add_executable(capi_recv_alloc_guard_test recv_alloc_guard_test.cpp)
target_link_libraries(capi_recv_alloc_guard_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_recv_alloc_guard_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_recv_alloc_guard COMMAND capi_recv_alloc_guard_test)

# gate-b/r1 (Q3+Q4): live send-path negative witnesses + live downgrade witness.
# Q3(a) malformed payload → FIXPP_ERR_UNKNOWN + no transmit.
# Q3(b) seqnum_max overflow → FIXPP_ERR_STORE_RUNTIME + no transmit (seeded through
#       tests/support/session_test_access.hpp + seqnum_manager_test_access.hpp).
# Q4 live consumer_minor downgrade through fixpp_engine_start public thunk.
add_executable(capi_error_live_test error_live_test.cpp)
target_link_libraries(capi_error_live_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_error_live_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_error_live COMMAND capi_error_live_test)
set_tests_properties(capi_error_live PROPERTIES LABELS "capi;050")

# ── 051 Feature C test targets (stubs; bodies land per-story T005/T008/T011/T019) ──
# message_read_test — CA-008/CA-010-read: inbound field + group read accessors
add_executable(capi_message_read_test message_read_test.cpp)
target_link_libraries(capi_message_read_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_message_read_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_message_read COMMAND capi_message_read_test)
set_tests_properties(capi_message_read PROPERTIES LABELS "capi;051")
# 100-wire-group-read-integrity: label 100 (tasks.md T003). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST capi_message_read APPEND PROPERTY LABELS 100)

# fixpp#428 / #426 (design .specify/426-428-length-data-pairs.md §5, §6): the C-ABI
# Length+Data setters and commit-time pair rule, and a two-engine loopback whose
# EncodedText holds SOH through send, receive and clone.
add_executable(capi_length_data_test length_data_setters_test.cpp length_data_send_recv_test.cpp
  length_data_component_pair_test.cpp)  # 091 T008/T009 (FR-019)
target_link_libraries(capi_length_data_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_length_data_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_length_data_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")  # 091 T009: FIX44.xml
add_test(NAME capi_length_data COMMAND capi_length_data_test)
set_tests_properties(capi_length_data PROPERTIES LABELS "capi;426;428;length-data;091")

# message_read_failloud_test — 073 (L-065-2, #184) T006: nested-read
# arena-exhaustion fail-loud witness (RED-first against pristine source).
add_executable(capi_message_read_failloud_test message_read_failloud_test.cpp)
target_link_libraries(capi_message_read_failloud_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_message_read_failloud_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_message_read_failloud COMMAND capi_message_read_failloud_test)
set_tests_properties(capi_message_read_failloud PROPERTIES LABELS "capi;073")
# 100-wire-group-read-integrity: label 100 (tasks.md T003). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST capi_message_read_failloud APPEND PROPERTY LABELS 100)

# message_write_test — CA-009/CA-010-write: outbound construct/populate/commit + group builder
add_executable(capi_message_write_test message_write_test.cpp)
target_link_libraries(capi_message_write_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_message_write_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_message_write_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME capi_message_write COMMAND capi_message_write_test)
set_tests_properties(capi_message_write PROPERTIES LABELS "capi;051")

# 082-structural-group-detection T022 [US1] RED pin (written BEFORE T023 per
# the RED-first ordering rule): K6b cross-path pin — fixpp_msg_group_begin(t)
# (C-ABI write path) vs as_table_view() bare-store registered set, both
# directions, on the REAL FIX42.xml dictionary.
add_executable(capi_082_group_detection_cross_path_test capi_082_group_detection_cross_path_test.cpp)
target_link_libraries(capi_082_group_detection_cross_path_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_082_group_detection_cross_path_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_082_group_detection_cross_path_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME capi_082_group_detection_cross_path COMMAND capi_082_group_detection_cross_path_test)
set_tests_properties(capi_082_group_detection_cross_path PROPERTIES LABELS "capi;082;us1")

# msg_clone_cross_strand_test — CA-009 clone seam ([2i §9] seam #13, SC-006)
add_executable(capi_msg_clone_cross_strand_test msg_clone_cross_strand_test.cpp)
target_link_libraries(capi_msg_clone_cross_strand_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_msg_clone_cross_strand_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_msg_clone_cross_strand COMMAND capi_msg_clone_cross_strand_test)
set_tests_properties(capi_msg_clone_cross_strand PROPERTIES LABELS "capi;051")

# toapp_callback_test — CA-009 toApp send-callback (US6, T019)
# Reaches capi_internal.hpp + capi_loopback_support.hpp (L-050-1/L-050-5 seams)
# and the session test support (minimal_dictionary.hpp) — same include set as the
# Feature-B loopback tests.
add_executable(capi_toapp_callback_test toapp_callback_test.cpp)
target_link_libraries(capi_toapp_callback_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_toapp_callback_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_toapp_callback COMMAND capi_toapp_callback_test)
set_tests_properties(capi_toapp_callback PROPERTIES LABELS "capi;051")

# toapp_alloc_guard_test — T020 / SC-003 third zero-heap path: the on-strand
# toApp trampoline (CapiApplication::toApp) wraps MessageView in a STACK
# fixpp_msg and must not touch the global heap ([const §VIII.5], E-6).
# Runs SYNCHRONOUSLY like recv_alloc_guard_test (marker thread = calling thread).
# Binding gate = the mallocnesia ctest entry below.
add_executable(capi_toapp_alloc_guard_test toapp_alloc_guard_test.cpp)
target_link_libraries(capi_toapp_alloc_guard_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_toapp_alloc_guard_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_toapp_alloc_guard COMMAND capi_toapp_alloc_guard_test)
set_tests_properties(capi_toapp_alloc_guard PROPERTIES LABELS "capi;051;alloc_guard")

# T011 (052 US2 / SC-001) — two-engine TCP loopback round-trip, pure public C-ABI headers.
# Witnesses: set_tcp_endpoint, acceptor_bound_endpoint, set_reset_seqnum_policy,
# E1 dict-handle-destroy-before-open, D-4 bilateral_strict (named explicitly) establishment.
# No capi_loopback_support.hpp / capi_internal.hpp seam.
add_executable(capi_public_roundtrip_test public_roundtrip_test.cpp)
target_link_libraries(capi_public_roundtrip_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_compile_definitions(capi_public_roundtrip_test PRIVATE
  FIXPP_DICT_DIR="${CMAKE_SOURCE_DIR}/dictionaries")
add_test(NAME capi_public_roundtrip COMMAND capi_public_roundtrip_test)
set_tests_properties(capi_public_roundtrip PROPERTIES LABELS "capi;052")

# T018 (052 US3 / CA-053) — field iteration: fixpp_msg_field_count + fixpp_msg_field_at.
# FR-006 wire-order (mutation-discriminating), FR-007 superset on repeating-group frame
# (SC-002), zero-global-heap alloc guard (SC-003 in-process marker), clone cross-thread
# (SC-003 THREAD_SAFE clone witness), error paths (NULL_HANDLE/INVALID_HANDLE/INDEX_OOR).
add_executable(capi_message_field_iteration_test message_field_iteration_test.cpp)
target_link_libraries(capi_message_field_iteration_test PRIVATE fixpp_capi GTest::gtest GTest::gtest_main)
target_include_directories(capi_message_field_iteration_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
add_test(NAME capi_message_field_iteration COMMAND capi_message_field_iteration_test)
set_tests_properties(capi_message_field_iteration PROPERTIES LABELS "capi;052" TIMEOUT 120)

# T003/T009 (052 US1 / SC-004) — dict loader public-API witness: load all bundled XMLs,
# null/missing/malformed-XML negative arms, sequential + concurrent double-destroy (TSan).
# Public headers only — no capi_internal.hpp seam needed.
add_executable(capi_dictionary_load_test dictionary_load_test.cpp)
target_link_libraries(capi_dictionary_load_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_compile_definitions(capi_dictionary_load_test PRIVATE
  FIXPP_DICT_DIR="${CMAKE_SOURCE_DIR}/dictionaries")
add_test(NAME capi_dictionary_load COMMAND capi_dictionary_load_test)
set_tests_properties(capi_dictionary_load PROPERTIES LABELS "capi;052;080")

# fixpp#495 D-5 T-20 (`.specify/495-493-486-dict-reify-copy.md` §10): the C loader
# retains nothing in the host's default resource. Standalone: it installs a
# process-wide default resource. Its positive control loads through the C++
# `dict::load_any` with the host resource, hence `fixpp_dictionary`.
add_executable(capi_dict495_loader_default_resource_test dict495_loader_default_resource_test.cpp)
target_link_libraries(capi_dict495_loader_default_resource_test PRIVATE
  fixpp_capi
  fixpp_dictionary
  GTest::gtest
  GTest::gtest_main
)
target_compile_definitions(capi_dict495_loader_default_resource_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME capi_dict495_loader_default_resource
  COMMAND capi_dict495_loader_default_resource_test)
set_tests_properties(capi_dict495_loader_default_resource PROPERTIES LABELS "495;capi")

fixpp_add_mallocnesia_test(
  NAME capi_recv_alloc_guard_mallocnesia
  TARGET capi_recv_alloc_guard_test
  LABELS "capi;050;alloc_guard"
  DEPENDS "capi_recv_alloc_guard")

# SC-003 dual gate — read path: mallocnesia LD_PRELOAD interception for the
# inbound get_* accessors. The in-process marker test is in message_read_test.cpp
# (ZeroGlobalHeapAllocGuard). A counting-resource alone false-passes
# ([[feedback_tracking_pmr_resource_false_pass]]); this entry is the binding gate.
fixpp_add_mallocnesia_test(
  NAME capi_message_read_mallocnesia
  TARGET capi_message_read_test
  LABELS "capi;051;alloc_guard"
  DEPENDS "capi_message_read")

# SC-003 dual gate — write path: mallocnesia LD_PRELOAD interception for the
# outbound set_*/commit accessors. The in-process marker test is in
# message_write_test.cpp (ZeroGlobalHeapSetCommitGuard).
fixpp_add_mallocnesia_test(
  NAME capi_message_write_mallocnesia
  TARGET capi_message_write_test
  LABELS "capi;051;alloc_guard"
  DEPENDS "capi_message_write")

# SC-003 dual gate — toApp path: mallocnesia LD_PRELOAD interception for the
# on-strand toApp trampoline (CapiApplication::toApp). The in-process marker
# test is in toapp_alloc_guard_test.cpp (TrampolineToAppNoGlobalHeapAlloc).
# Third zero-heap path per SC-003 / T020 ([[feedback_tracking_pmr_resource_false_pass]]).
fixpp_add_mallocnesia_test(
  NAME capi_toapp_alloc_guard_mallocnesia
  TARGET capi_toapp_alloc_guard_test
  LABELS "capi;051;alloc_guard"
  DEPENDS "capi_toapp_alloc_guard")

# SC-003 dual gate — field iteration: mallocnesia LD_PRELOAD interception for
# fixpp_msg_field_count + fixpp_msg_field_at (CA-053 / 052 US3).  These functions
# are pure span lookups over the OffsetTable; the in-process alloc_guard_markers
# test confirms zero-alloc; mallocnesia is the binding gate
# ([[feedback_tracking_pmr_resource_false_pass]]).
fixpp_add_mallocnesia_test(
  NAME capi_message_field_iteration_mallocnesia
  TARGET capi_message_field_iteration_test
  LABELS "capi;052;alloc_guard"
  DEPENDS "capi_message_field_iteration")

# ── 066-dict-backed-inbound-parse T001 — C-ABI engine-loopback scaffold smoke ─
# Compile/smoke check for capi_dict066_loopback_support.hpp (a real
# two-C-ABI-engine plaintext loopback pair configured with the REAL FIX44
# dictionary) + the group-bearing frame builders
# (tests/support/fix44_group_frame_bodies.hpp). NO group-membership/extent
# assertions here (RED-first preservation for T005) — see the file header
# comment.
add_executable(capi_dict066_group_loopback_smoke_test dict066_group_loopback_smoke_test.cpp)
target_link_libraries(capi_dict066_group_loopback_smoke_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_dict066_group_loopback_smoke_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
)
target_compile_definitions(capi_dict066_group_loopback_smoke_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME capi_dict066_group_loopback_smoke COMMAND capi_dict066_group_loopback_smoke_test)
set_tests_properties(capi_dict066_group_loopback_smoke PROPERTIES
  LABELS "066;setup;scaffold;capi")

# ── 066-dict-backed-inbound-parse T005 — RED-first group-membership witness ──
# (C-ABI engine loopback). MUST be observed RED against the current
# dict-free parse (Session::validate_inbound_'s dict-free Parser) — T006 flips the parse site
# later. See the file header comment for the discriminating assertion.
add_executable(capi_dict066_group_membership_red_test dict066_group_membership_red_test.cpp)
target_link_libraries(capi_dict066_group_membership_red_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_dict066_group_membership_red_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
)
target_compile_definitions(capi_dict066_group_membership_red_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME capi_dict066_group_membership_red COMMAND capi_dict066_group_membership_red_test)
set_tests_properties(capi_dict066_group_membership_red PROPERTIES
  LABELS "066;us1;red;capi")

# ── 065-cabi-nested-group-membership T009 — FR-011(b) engine-loopback ───────
# nested-membership witness. Drives the issue-#179 FIX44 ExecutionReport(35=8)
# NoLegs(555) -> NoLegSecurityAltID(604) x2 -> trailing LegQty(687) shape
# through a real two-C-ABI-engine plaintext-TCP loopback (production dispatch
# path), pinning the msg_type/parent-path context threading T008's direct
# as_table_view() witness cannot reach.
add_executable(capi_dict066_nested_membership_red_test dict066_nested_membership_red_test.cpp)
target_link_libraries(capi_dict066_nested_membership_red_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_dict066_nested_membership_red_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
)
target_compile_definitions(capi_dict066_nested_membership_red_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME capi_dict066_nested_membership_red COMMAND capi_dict066_nested_membership_red_test)
set_tests_properties(capi_dict066_nested_membership_red PROPERTIES
  LABELS "065;us1;red;capi" TIMEOUT 60)

# ── 066-dict-backed-inbound-parse T010 — scalar-as-group witness ────────────
# (C-ABI engine loopback). fixpp_msg_get_group(msg, 55, ...) on scalar tag
# Symbol(55) must return FIXPP_ERR_TYPE_MISMATCH, never OK-with-a-spurious-
# instance. GREEN on the current dict-backed parse; RED under the T006
# mutation (Session::validate_inbound_'s Parser reverted to the default dict-free ctor).
add_executable(capi_dict066_scalar_as_group_test dict066_scalar_as_group_test.cpp)
target_link_libraries(capi_dict066_scalar_as_group_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_dict066_scalar_as_group_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
)
target_compile_definitions(capi_dict066_scalar_as_group_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME capi_dict066_scalar_as_group COMMAND capi_dict066_scalar_as_group_test)
set_tests_properties(capi_dict066_scalar_as_group PROPERTIES
  LABELS "066;us2;capi")

# ── 066-dict-backed-inbound-parse T007 — clone-identity witness ──────────────
# RED before the clone-propagation edit (fixpp_msg_clone / capi_internal.hpp
# owned_tv_): a dict-free clone absorbs the trailing tag. GREEN after T007.
add_executable(capi_dict066_clone_identity_test dict066_clone_identity_test.cpp)
target_link_libraries(capi_dict066_clone_identity_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_dict066_clone_identity_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
)
target_compile_definitions(capi_dict066_clone_identity_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME capi_dict066_clone_identity COMMAND capi_dict066_clone_identity_test)
set_tests_properties(capi_dict066_clone_identity PROPERTIES
  LABELS "066;us1;capi")

# fixpp#495 T-13, C twin (`.specify/495-493-486-dict-reify-copy.md` §10): two
# clones from the shipped C-ABI dispatch path share the session's table and
# outlive the engine. Standalone: a live two-engine loopback.
add_executable(capi_dict495_clone_shared_table_test dict495_clone_shared_table_test.cpp)
target_link_libraries(capi_dict495_clone_shared_table_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_dict495_clone_shared_table_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
)
target_compile_definitions(capi_dict495_clone_shared_table_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME capi_dict495_clone_shared_table COMMAND capi_dict495_clone_shared_table_test)
set_tests_properties(capi_dict495_clone_shared_table PROPERTIES
  LABELS "495;capi")

# fixpp#495 T-11 (`.specify/495-493-486-dict-reify-copy.md` §10): a handle and a
# clone pin the snapshot's table, not the Dictionary or its heap load arena.
# Standalone: a second thread; run under ASan and TSan.
add_executable(capi_dict495_pinned_table_lifetime_test dict495_pinned_table_lifetime_test.cpp)
target_link_libraries(capi_dict495_pinned_table_lifetime_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_dict495_pinned_table_lifetime_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
)
target_compile_definitions(capi_dict495_pinned_table_lifetime_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME capi_dict495_pinned_table_lifetime COMMAND capi_dict495_pinned_table_lifetime_test)
set_tests_properties(capi_dict495_pinned_table_lifetime PROPERTIES
  LABELS "495;capi;tsan")

# gate-b/r1 FQ-1 (PR #181 round 1, Finding 1): OOM hardening witness for
# MessageView::membership_copy() (now NOT noexcept) — a bad_alloc during the
# table_view deep-copy must map to FIXPP_ERR_CAPI_CONFIG_INVALID, not
# terminate. In-process (InboundHandle) construction, no live engine needed.
add_executable(capi_dict066_clone_membership_copy_oom_test
  dict066_clone_membership_copy_oom_test.cpp)
target_link_libraries(capi_dict066_clone_membership_copy_oom_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_dict066_clone_membership_copy_oom_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
)
target_compile_definitions(capi_dict066_clone_membership_copy_oom_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
)
add_test(NAME capi_dict066_clone_membership_copy_oom
  COMMAND capi_dict066_clone_membership_copy_oom_test)
set_tests_properties(capi_dict066_clone_membership_copy_oom PROPERTIES
  LABELS "066;us1;capi")

# 093-inbound-frame-dispositions (contract C-7; tasks.md T090, T091, T102): the C-ABI
# surface 093 adds (the logon-timeout setter, the garbled-frame getter), Q-33's C group
# getters at headroom exhaustion, and Q-37's witnesses for C-7 rows 1 to 6. Standalone,
# not a grouped bucket ([const §VII.8]): every cell runs a live engine with its worker
# thread and real-time timers, and one runs a second reader thread for the getter's
# "thread-safe" token. The witness file and the support header name no 093 symbol, so
# they compile against the merge-base tree (T102). FIXPP_DICT_DIR locates FIX44.xml.
add_executable(capi_inbound_frame_dispositions_test
  inbound_frame_dispositions_capi_test.cpp
  inbound_frame_dispositions_c7_witness_test.cpp)
target_link_libraries(capi_inbound_frame_dispositions_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_inbound_frame_dispositions_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_inbound_frame_dispositions_test PRIVATE
  "FIXPP_DICT_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME capi_inbound_frame_dispositions COMMAND capi_inbound_frame_dispositions_test)
# TIMEOUT is explicit and sized as slowest lane x headroom: the live engine and its
# real-time timers make the cost lane-dependent, so keep TIMEOUT at roughly 6x the
# slowest lane. Re-derive by timing
# `ctest --test-dir build/<preset> -R '^capi_inbound_frame_dispositions$'` on every
# lane /speckit-verify runs and on MSVC debug and msvc-asan (re-measure on msvc-asan,
# under the same -j the lane uses), and size from the slowest.
set_tests_properties(capi_inbound_frame_dispositions PROPERTIES LABELS "capi;093" TIMEOUT 1200)
# 100-wire-group-read-integrity: label 100 (tasks.md T003). APPEND, after the last LABELS
# setter for this entry, so the existing labels survive.
set_property(TEST capi_inbound_frame_dispositions APPEND PROPERTY LABELS 100)

# 103-resend-logon-reset-fidelity (tasks T024; contracts/c-abi-1.17.md "Witnesses"): the default
# pair's Logon through the C ABI, against a raw TCP peer (RawAcceptor, from the support header
# above). Standalone ([const §VII.8]): every cell runs a live engine with its worker thread.
# No TIMEOUT property, so CI's `--timeout` wedge guard governs it, as session_103_tests.
add_executable(capi_103_default_policy_test capi_103_default_policy_test.cpp)
target_link_libraries(capi_103_default_policy_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_103_default_policy_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_103_default_policy_test PRIVATE
  "FIXPP_DICT_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME capi_103_default_policy COMMAND capi_103_default_policy_test)
set_tests_properties(capi_103_default_policy PROPERTIES LABELS "capi;103")

# 100-wire-group-read-integrity (tasks T014; SC-002, US2.3, FR-006): fixpp#541's
# reproduction, ported from branch b28-repro. fixpp_msg_get_group and
# fixpp_group_get_nested_group report an exhausted parse arena as
# FIXPP_ERR_WIRE_LIMIT_EXCEEDED, never by an exception leaving the getter. Standalone
# ([const §VII.8]): every cell runs a live engine against a raw TCP peer. The src include
# root is for session/parse_capacity.hpp, which sizes the loop cap from B(L). Re-derive
# TIMEOUT by the rule capi_inbound_frame_dispositions' comment above gives
# (time `ctest -R '^capi_group_cursor_shell_exhaustion$'` on every lane /speckit-verify runs
# and on MSVC debug and msvc-asan, and size from the slowest).
add_executable(capi_group_cursor_shell_exhaustion_test
  group_cursor_shell_arena_exhaustion_capi_test.cpp)
target_link_libraries(capi_group_cursor_shell_exhaustion_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_group_cursor_shell_exhaustion_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
  "${CMAKE_SOURCE_DIR}/src")
target_compile_definitions(capi_group_cursor_shell_exhaustion_test PRIVATE
  "FIXPP_DICT_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME capi_group_cursor_shell_exhaustion
  COMMAND capi_group_cursor_shell_exhaustion_test)
set_tests_properties(capi_group_cursor_shell_exhaustion PROPERTIES
  LABELS "capi;100" TIMEOUT 300)

# 098-dialect-overlay W-9, the live arm: two C-ABI engines, each with its worker
# thread, over loopback; standalone ([const §VII.8]). Each session's dictionary is
# the overlay handle fixpp_dict_load_from_xml_with_overlay returns.
add_executable(capi_098_dict_overlay_live_test dict_overlay_capi_live_test.cpp)
target_link_libraries(capi_098_dict_overlay_live_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_098_dict_overlay_live_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_098_dict_overlay_live_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\""
  "FIXPP_098_FIXTURE_DIR=\"${CMAKE_SOURCE_DIR}/tests/dictionary/fixtures/098\"")
add_test(NAME capi_098_dict_overlay_live_test COMMAND capi_098_dict_overlay_live_test)
# TIMEOUT is explicit and sized by capi_inbound_frame_dispositions' recipe above:
# roughly 6x the slowest lane. Re-derive by timing
# `ctest --test-dir build/<preset> -R '^capi_098_dict_overlay_live_test$'` on every
# lane /speckit-verify runs and on MSVC debug and msvc-asan, and size from the slowest.
set_tests_properties(capi_098_dict_overlay_live_test PROPERTIES LABELS "capi;098" TIMEOUT 120)

# fixpp#536, fixpp#537, fixpp#538 (.specify/536-537-538-recovery-liveness.md §6.2, owner
# ruling R-8): the C-ABI witnesses of the 1.12 clause, one cell per witness of that
# section's table. Standalone, not a grouped bucket ([const §VII.8]): every cell runs a
# live C-ABI engine, which owns a worker thread of its own, on a real-time clock over
# loopback sockets; the cells of fixpp#536 call fixpp_session_close from another thread,
# because the call blocks; and the binary is selected by name
# (`-R '^capi_recovery_liveness$'`) for as long as a witness waits for its mechanism.
# The witness file and its support header name no symbol the 1.12 clause adds, so they
# compile on a tree without the change. FIXPP_DICT_DIR locates FIX44.xml.
add_executable(capi_recovery_liveness_test recovery_liveness_capi_witness_test.cpp)
target_link_libraries(capi_recovery_liveness_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_recovery_liveness_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_recovery_liveness_test PRIVATE
  "FIXPP_DICT_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME capi_recovery_liveness COMMAND capi_recovery_liveness_test)
# TIMEOUT is explicit. The cells wait on real timers, so the binary's duration is the
# sum of its cells' waits and does not shrink on a faster machine; a cell whose
# assertion fails runs to its bound, which is longer than the wait of a cell that
# passes. Re-derive by timing
# `ctest --test-dir build/<preset> -R '^capi_recovery_liveness$'` on every lane
# /speckit-verify runs, and the same entry inside that lane's full `ctest -j4`, with the
# witnesses failing and with them passing; set TIMEOUT to five times the slowest,
# rounded up to the next 100 s, and keep it below the `--timeout` wedge guard of the
# ctest steps in .github/workflows/tier1.yml.
set_tests_properties(capi_recovery_liveness PROPERTIES
  LABELS "capi;536;537;538" TIMEOUT 700)

# 106-logon-guards-write-bounds (contract C-6): the C-ABI witness of the give-up with a write
# blocked. Standalone ([const §VII.8]): it runs a live C-ABI engine on a real-time clock over a
# loopback socket and calls fixpp_session_send from a second thread, because the call blocks.
# TIMEOUT is explicit. Re-derive by timing `ctest --test-dir build/<preset> -R '^capi_106_give_up$'`
# on every lane /speckit-verify runs, with the cell failing (its band missed) and passing; set
# TIMEOUT to five times the slowest, rounded up to the next 10 s.
add_executable(capi_106_give_up_test capi_106_give_up_test.cpp)
target_link_libraries(capi_106_give_up_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_106_give_up_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_106_give_up_test PRIVATE
  "FIXPP_DICT_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME capi_106_give_up COMMAND capi_106_give_up_test)
set_tests_properties(capi_106_give_up PROPERTIES LABELS "capi;106" TIMEOUT 70)

# 109-active-refusal-endings (contract C-8.2, C-9): what a C caller sees of the feature, and the
# setter over a live session. Standalone ([const §VII.8]): a live C-ABI engine on a real-time clock
# over loopback sockets, with fixpp_session_send and fixpp_session_close on threads of their own.
# TIMEOUT is explicit. Re-derive by timing `ctest --test-dir build/<preset> -R '^capi_109_tests$'`
# with the cells failing and passing, and set it to five times the slowest, rounded up to the next
# 100 s.
add_executable(capi_109_tests capi_109_tests.cpp)
target_link_libraries(capi_109_tests PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_109_tests PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_109_tests PRIVATE
  "FIXPP_DICT_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME capi_109_tests COMMAND capi_109_tests)
set_tests_properties(capi_109_tests PROPERTIES LABELS "capi;109" TIMEOUT 300)

# 099-fixt-appl-version-validation W-20 (tasks.md T034), FR-028. Standalone ([const §VII.8]): it
# replaces global operator new with a fail-at-N hook. Here and not in tests/session because its
# C arm joins at tasks.md T108. TIMEOUT is explicit: a sweep is quadratic in the build's
# allocations. Re-derive by timing `ctest --test-dir build/<preset> -R '^capi_099_route_set_oom_test$'`.
add_executable(capi_099_route_set_oom_test capi_099_route_set_oom_test.cpp)
target_link_libraries(capi_099_route_set_oom_test PRIVATE
  fixpp_capi
  fixpp_mock_clock
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_099_route_set_oom_test PRIVATE
  ${FIXPP_CAPI_FEATURE_B_INCLUDES}
  "${CMAKE_SOURCE_DIR}/src"   # session/fixt_route_set.hpp
)
target_compile_definitions(capi_099_route_set_oom_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME capi_099_route_set_oom_test COMMAND capi_099_route_set_oom_test)
set_tests_properties(capi_099_route_set_oom_test PROPERTIES
  LABELS "capi;099" TIMEOUT 300)

# 099-fixt-appl-version-validation W-12 (tasks.md T092). Standalone ([const §VII.8]): threads and a
# socket. TIMEOUT is explicit. Re-derive by timing
# `ctest --test-dir build/<preset> -R '^capi_099_fixt_live_test$'` on every lane.
add_executable(capi_099_fixt_live_test capi_099_fixt_live_test.cpp)
target_link_libraries(capi_099_fixt_live_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_099_fixt_live_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_099_fixt_live_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME capi_099_fixt_live_test COMMAND capi_099_fixt_live_test)
set_tests_properties(capi_099_fixt_live_test PROPERTIES
  LABELS "capi;099" TIMEOUT 300)

# W2 R-W2-36 (1) (.specify/665-736-group-context.md §11.2): session.h's C-ABI 1.20 validation
# paragraph from pure C. Standalone ([const §VII.8]): threads and a socket. TIMEOUT is explicit.
# Re-derive by timing `ctest --test-dir build/<preset> -R '^capi_w2_validator_live_test$'` on every
# lane.
add_executable(capi_w2_validator_live_test capi_w2_validator_live_test.cpp)
target_link_libraries(capi_w2_validator_live_test PRIVATE
  fixpp_capi
  GTest::gtest
  GTest::gtest_main
)
target_include_directories(capi_w2_validator_live_test PRIVATE ${FIXPP_CAPI_FEATURE_B_INCLUDES})
target_compile_definitions(capi_w2_validator_live_test PRIVATE
  "FIXPP_DICT_DATA_DIR=\"${CMAKE_SOURCE_DIR}/dictionaries\"")
add_test(NAME capi_w2_validator_live_test COMMAND capi_w2_validator_live_test)
set_tests_properties(capi_w2_validator_live_test PROPERTIES
  LABELS "capi" TIMEOUT 300)

# 103-resend-logon-reset-fidelity (tasks.md T017): label 103 on each entry of this file whose
# sources a 103 task edits (re-derive from tasks.md's paths; tasks.md T167 re-derives the set).
# APPEND, at the end of the file, so it follows every LABELS setter for these entries.
set_property(TEST capi_version_smoke_c APPEND PROPERTY LABELS 103)
set_property(TEST capi_pure_tests APPEND PROPERTY LABELS 103)
set_property(TEST capi_public_roundtrip APPEND PROPERTY LABELS 103)
set_property(TEST capi_099_route_set_oom_test APPEND PROPERTY LABELS 103)
set_property(TEST capi_099_fixt_live_test APPEND PROPERTY LABELS 103)
set_property(TEST capi_inbound_frame_dispositions APPEND PROPERTY LABELS 103)

# W2 (.specify/665-736-group-context.md §2.6, the `w2` label): label w2 on each entry of this file
# whose sources W2 edits (re-derive: `git diff --name-only origin/main..HEAD -- tests`, mapped
# through compile_commands.json to targets and `ctest --show-only=json-v1` to entries). Select
# with `-L '^w2$'`. APPEND, at the end of the file, so it follows every LABELS setter for these
# entries.
set_property(TEST capi_pure_tests APPEND PROPERTY LABELS w2)
set_property(TEST capi_w2_validator_live_test APPEND PROPERTY LABELS w2)
# 108-inbound-refusal-reasons (contract C-8.2): label 108 for the file's Capi108Live cells.
set_property(TEST capi_w2_validator_live_test APPEND PROPERTY LABELS 108)
# fixpp#650, #676, #677, #763 (.specify/650-676-677-loader-guards.md §5): label 650. APPEND, at the
# end of the file, so it follows every LABELS setter for this entry.
set_property(TEST capi_pure_tests APPEND PROPERTY LABELS 650)
