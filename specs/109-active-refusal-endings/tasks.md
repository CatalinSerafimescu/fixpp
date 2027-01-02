---
description: "Task list for 109-active-refusal-endings"
---

# Tasks: Active-state refusal endings

**Input**: `specs/109-active-refusal-endings/` (spec, plan, research, data-model, contract, quickstart), Gate A closed at `3c1e582f`. Rulings: PARENT `decisions/speckit/109-active-refusal-endings-owner-rulings.md`, S3c-R1 to S3c-R25. **Base**: `7ad9389b`. Phases follow plan.md's "Order of work"; plan step 1's cells are written in the phase whose code they judge, so Phase 1 holds only the setup and the censuses; plan step 4 is split in two and a verification phase is added.

A task gives the file, the condition and the recipe; what a cell asserts is in the contract row it names, what a mutant does is in quickstart §5. The bundle is not edited by an implementer: a defect found in it goes to the orchestrator, and the task stops.

**Stories**: US1 an unusable MsgSeqNum gets an answer · US2 the switch and when it advances · US3 a second Logon · US4 the unknown TestReqID · US5 `close()` is not cut short. `[P]`: another file than every open task of the phase, and no dependency on one. **(orchestrator)**: not for an implementer.

## Rules for every phase

- **Trees.** `$T` = the main checkout, on `109-active-refusal-endings`. `$B` = `/mnt/wsl/fixppbuild/fixpp-109-base`, detached at `git -C $T merge-base HEAD origin/main`: base readings only. `$M` = `/mnt/wsl/fixppbuild/fixpp-109-mutants`: mutants only. Never switch a branch in `$T`, never stash, amend or `commit -a`; stage named paths; `.specify/feature.json` stays uncommitted. Build trees other than `$T`'s incremental `build/linux-clang-debug` live on `fixppbuild`.
- **Load.** One build or ctest at a time, `-j5` and `-j3` at most: another lane builds in `fixpp-parallel`. A long build runs detached with one waiter on its marker. **No benchmark, not even a trial, without the owner's window.**
- **Order inside a phase.** Cells and re-pins first, committed; base reading; code; green reading; mutants; whole binaries. A re-pin is committed before the code that moves it.
- **RED** is a failing assertion for the reason the task names, in `$B` with the test files overlaid after a successful reconfigure. A compile error, crash, hang or a run of 0 tests is not RED. A cell expected RED that is green on the base stops the task. A cell that needs the switch reaches it as quickstart §2 says.
- **A mutant** is applied in `$M` at the phase's head and rebuilt (check the binary is fresh). It counts when the cells quickstart §5 names fail by an assertion and the unmutated run passes. A surviving mutant stops the phase.
- **Exit check.** `ctest --test-dir $T/build/linux-clang-debug --no-tests=error -R '<regex>'` with the regex each phase gives, over whole binaries, unfiltered. Readings go to PARENT `decisions/speckit/109-active-refusal-endings-evidence.md`: command, commit, counts, failing assertion. In Phases 3 to 9 also `ctest --test-dir $T/build/linux-clang-debug --no-tests=error -L '^(104|105|106|107|108|109)$'`, which adds, among others, the seam binaries and `session_104_tests`. Build every binary the labels select first: an unbuilt one fails as "Not Run".
- **Cells** are in `tests/session/test_109_active_refusal_endings.cpp` (ctest `session_109_tests`) unless a task names another file. "Order rows" are cells of `Refusal109Order`, with C-10's window dimension.
- **Not to be edited in any phase**: `parse_seqnum`, `consume_rejected_seqnum_`, `is_admin_msgtype`, `inbound_logout_leaf_` and `claim_ending_` (outside a mutant), store formats, dictionaries, and the cells the spec lists under "Must stay green". No line numbers or counts in comments.
- **When `origin/main` moves**: the orchestrator merges it at once, `$B` is re-created at the new merge base, and the census of T003 is repeated.

## Phase 1: Setup and censuses (plan step 1)

- [X] T001 **(orchestrator)** `/speckit-analyze`, `/speckit-checklist` and its audit on `specs/109-active-refusal-endings/`; blocks T004 onward.
  Done: S3c-R25 (analyze), S3c-R26 (checklists and their audit).
- [X] T002 Create `$B` and `$M`, configure `linux-clang-debug` in each, and open the evidence file.
- [X] T003 [P] Run the censuses C-1 to C-7 of `quickstart.md` §1, each on its known positive first. Record every hit with the phase that takes it, and every ctest binary that holds one; those binaries join the exit check of that phase. Add `git grep -nE 'sizeof\(.*(Session|FrameHeader)' -- src include tests bench` for size pins.
- [X] T004 `tests/session/CMakeLists.txt`, `tests/session/test_109_active_refusal_endings.cpp`: the bucket `session_109_tests`, labels `session;109`, as `session_108_tests` is declared (config_toml, `/bigobj` on MSVC), with the rig and one self-check of the rig: a valid frame is processed and stored. The rig: `resend_gap::Scene` (`tests/session/resend_gap_scene.hpp`) over the GateStore of `tests/session/test_105_support.hpp`, and a frame builder that takes 34 as text or leaves it out. 108's `WindowScene`, `GateScene` and `pframe` are local to its file: copy what is needed, do not move them. GateStore has no flush, so the cells that hold `close()` in its flush (C-2.7's graceful run, C-7.5) use `HookedStore` (`tests/support/hooked_store.hpp`: `flush_until`, and `on_inbound_persist_call` for the held persist). Then C-11: `ValidFrames_SameBytes`, a control, green on `$B` and at every exit check.
- [X] T005 On `$B`: every cell the spec's Test delta names exists and passes, the "Must stay green" ones included. A missing name goes to the orchestrator.

**Exit check**: `^session_109_tests$` green; the census is recorded.

## Phase 2: Foundational — the presence bit and the class of a 34 (plan step 2; D5; data-model E-2)

- [X] T006 Cells for E-2 (suite `SeqNumClass109`, *proposed*): the bit for a 34 that is absent, empty, `X`, repeated, and read before a fault; the class for empty, `X`, `-5`, `+5`, `1.0`, `0`, `00`, and the numbers around 4294967295. They name new symbols, so the base cannot be read; their teeth are T009's.
- [X] T007 `src/session/scan_frame_header.hpp`: `msg_seq_num_present` replaces the local `seen_34` (S3c-R47 brings the local back, beside it); `classify_unusable_seqnum`: "`unreadable_empty`, `unreadable_format` (any non-digit byte), `zero` (digits, value 0), `overflow` (digits, value above 4294967295)". No caller yet.
- [X] T008 `tests/fuzz/fuzz_session_recovery_admin_parse.cpp`: the invariant "the bit is set exactly when `fault_ref_seq_num` has been written"; build it under `linux-clang-asan` and run the present corpus once.
- [X] T009 In `$M`: the bit set for a non-empty 34 only; overflow classed as unreadable. Each must fail a cell of T006.

**Exit check**: `^(session_109_tests|session_pure_tests|session_scan_frame_header_overflow)$`.

## Phase 3: User Story 5 — `close()`'s Logout is not cut short (plan step 3; FR-013; D1, D6; E-5)

**Independent test**: hold `close(graceful)`'s Logout in its store call, feed the frame, release; one Logout, and `close()` ends on the peer's Logout or its bound.

- [X] T010 [US5] C-7.1 and C-7.2: suite `Refusal109CloseLogoutInFlight`, one cell for each ending that exists today (too-low, late OrigSendingTime, past the gap deadline). RED on the base: Disconnected at the frame, `close()` returns without the peer's Logout.
- [X] T011 [US5] Re-pin `Lo2` for `ArmD`, `GapDeadline` and `TooLowFrame`, both roles, in `tests/session/test_103_too_high_logout_state.cpp`, and the Arm D half of `Refusal108.OwnLogoutOnWire_Stage1ConformsControls` in `tests/session/test_108_inbound_refusal_reasons.cpp` (readings: quickstart §3).
- [X] T012 [US5] `src/session/session.cpp`, `include/fixpp/session/session.hpp`: `send_ending_logout_` absorbs as E-5 says, and the comment at its declaration says so. Nothing else in the helper changes.
- [X] T013 [US5] Mutant M-3. Then re-run two of 108's mutants (`specs/108-inbound-refusal-reasons/quickstart.md` §4): M-42's third arm, and M-44 on `Refusal108CloseLogoutInFlight.Identity_CloseLogoutInFlight_Absorbed/PostPersistBeginString`. Both are expected to survive now (quickstart §4); record them as superseded by M-3. Any other arm of the two that survives stops the phase. Re-run too, under their 108 mutants and with T053's treatment, the `kWRows` of window B3 whose second fault this phase absorbs: `EmptyValueTooLow`, `AbsentCompIdCheckOff_TooLow`, `InboundRejectStale52TooLow`, `InboundRejectStale52GapDeadline_OutOfSequence` and `InboundRejectStale52GapDeadline_PossDupStage1` (S3c-R27).

**Exit check**: `^(session_(103|105|106|107|108|109)_tests)$`.

## Phase 4: User Story 1 — a missing or zero 34, and a Logout with an unusable one (plan step 4, first half; FR-001, FR-002, FR-006, FR-012; E-1, E-4)

**Independent test**: each form on an Active session, with and without a validator; the wire, the state and both numbers.

- [X] T014 [US1] Re-target the legacy cells of quickstart §4 that use 34=0 to reach a silent ending: `tests/session/test_563_564_callback_send.cpp`, `tests/session/test_105_connection_close.cpp` (with the new NoApplication silent close), `tests/session/test_105_tls_close.cpp`, `tests/session/test_107_too_low_peer_logout.cpp`; `CallbackGuard.OnLogoutEnteredInsideToAppDies` is in the first file. Each is green on `$B` with its new stimulus, committed before any code of this phase. On the base a 34 zero still ends silently before the new route is reached, so that reading proves only that the cell's own checks hold; its §4 mutant is read in T020, after T019.
- [X] T015 [US1] Re-pin the #752 cells this phase moves: `ConnectionClose105.MsgSeqNumZero_TooLowLogoutThenEofAtTheBound` and its NoApplication sibling; the D3 row of `Parity107.MsgSeqNumInvalid_SameReadingOnEveryRoute` (`test_107_too_low_peer_logout.cpp`); `ValidationCompatToggles.Seq_KnobOff_SeqZeroStillFatal` (`tests/session/test_validation_compat_toggles.cpp`).
- [X] T016 [US1] C-1.1 to C-1.3 with C-1.2a and C-1.2b: `SeqNumAbsent_LogoutWithText`, `SeqNumZero_TooLowLogout`, `SeqNumZero_AtGapDeadline`, `SeqNumZero_PossDup`, `LogoutUnusableSeqNum_OneReply`, `EndingClaimsMark`. RED on the base: a silent end, or Reject 1 for an absent 34 on a validating session. FR-012's wait is read here.
- [X] T017 [US1] C-7.3 and C-7.5: `PeerLogoutUnusable_EndsClose` (control), `PeerLogoutUnusable_BeforePhase1_OneReply` (RED: nothing written), and `EndingFrame_BeforePhase1_NoLogout` (control: 34 zero, and too-low). Add 34 absent and 34 zero as frames to `Refusal109CloseLogoutInFlight` (RED).
- [X] T018 [US1] Order rows, moved: 34 absent with a fault of steps 5a to 7; 34 absent on a Reset-mode SequenceReset; a second Logon with 34 absent; 34 zero with sequence validation off. Not moved: a Logout with an unusable 34 and no 49 or 56. C-10's give-up window (controls), staged as `Refusal108.Identity_GiveUpLogoutInFlight_Absorbed` stages it. Beside it, RED on the base (research D6 (2), S3c-R29): the give-up's Logout held in its store call with `logout_disconnect_timeout_ms` 0, and a too-low frame: absorbed, one Logout, Disconnected after the write; M-3 kills it.
- [X] T019 [US1] `src/session/session.cpp`, `include/fixpp/session/session.hpp`: step 4b, step 10a for a Logout and for zero, and the sub-arm of E-4 with its deadline call, awaited through the split macros. Active only. An unreadable 34 on another type, and an overflowing one, keep today's ending until Phases 6 and 8.
- [X] T020 [US1] Mutants M-1, M-4, M-5, M-17, M-38, M-49, M-50, and the mutant of each row of quickstart §4 for the cells of T014. Re-run too, under their 108 mutants and with T053's treatment, the `kWRows` of window B3 whose second fault this phase absorbs: `EmptyValueMsgSeqNumZero`, `AbsentCompIdCheckOff_MsgSeqNumZero` and `InboundRejectStale52MsgSeqNumZero` (S3c-R27).

**Exit check**: `^(session_(103|105|106|107|108|109)_tests|session_563_564_callback_send|session_validation_compat_toggles|session_544_.*|session_pure_tests|session_unparseable_frame_disposition)$`.

## Phase 5: User Story 3 — a second Logon never reaches the application (plan step 4, second half; FR-008, FR-009, FR-010; D1, D8)

**Independent test**: a second Logon at, above and below NextNumIn, with and without an Application, with 141=Y, with 43=Y, and faulted.

- [X] T021 [US3] Re-pin #754: `Refusal108.Row24a_DupLogonWithApplication_LogoutNotDelivered`, `Refusal108.DupLogonNoApplication_LogoutWithText` and the `DupLogonNoApplication` site, whose TerminalClose instance goes (`test_108_inbound_refusal_reasons.cpp`); `FsmMatrixWitness.Active_InboundDupLogon_LogoutThenWait` (`tests/session/fsm_matrix_witness_test.cpp`). Read `FixppPair_NoRejectOfOwnReject`'s 99 kind and re-pin it only if it uses a second Logon. In `tests/session/test_099_active_refusals.cpp` (`kActiveRows`) and `tests/session/test_099_validation_off.cpp` (`kActiveOff`), every `Logon …` row that expects `- | stays | c | app=1 adm=0` expects `Logout | wait | k | app=0 adm=0`; the rows and `.l` overrides that expect a Reject stay. Re-pin `SecondTooHighPerType.Logon` (`tests/session/test_537_second_too_high.cpp`): the Logon during a resend draws step 8b's Logout. `PumpWindowMiss.FeedMissDrainsWhileCallerTemporaryAlive` (`tests/session/test_next_expected_msgseqnum.cpp`) takes a Heartbeat at NextNumIn in place of the Logon, which now opens the ending wait (S3c-R32); its expectation stays.
- [X] T022 [US3] Re-pin #781: `ConnectionClose105.FaultyLogon_LogoutThenEofAtTheBound` (`test_105_connection_close.cpp`); `Anchor_D3_Active_FaultyLogon_LogoutThenWait` and the two `D3_Active_FaultyLogon_*` cells (`tests/session/unparseable_frame_disposition_test.cpp`). The LogonReceived one stays. `RowByValidation.Disposition` for D3 (`D3_ValOn`, `D3_ValOff`, same file) runs the Anchor cell's helper and moves with it.
- [X] T023 [US3] C-1.4 to C-1.6a: `SecondLogon_SameLogoutAtAnyNumber`, `SecondLogonReset_NotSupported`, `FaultedLogon_LogoutWithText` (RED: `fromApp`, Reject 99, a ResendRequest, the too-low Logout, or a silent end, by number and kind); `FaultedLogon_UnusableNumber_Disregarded` (control).
- [X] T024 [US3] C-5: `PossDupLogon_SequenceOnly`, its runs above N included. RED at N, and below N with redelivery: `fromApp` is called.
- [X] T025 [US3] Order rows, moved: a second Logon above NextNumIn, during a resend and past the gap deadline, with C-7.4's armed wait as its window. Not moved: a second Logon with a field the gate or step 5b refuses, `34=X` on a validating session included. The same Logon without a validator is moved: a silent end on the base, now step 8b's Logout. Add the second Logon and the faulted Logon as frames to `Refusal109CloseLogoutInFlight`.
- [X] T026 [US3] `src/session/session.cpp`: step 8b, step 2's test ahead of `dispose_unparseable_`, D8's two exits for 43=Y, and the 35=A branch of `on_inbound_active_unsupported_` removed. Correct the comments that state the old rule (`git grep -nE 'dup(licate)?[- ]?Logon|second Logon|D-3' -- src include`).
- [X] T027 [US3] Mutants M-2, M-13a, M-13b, M-16, M-47.

**Exit check**: `^(session_(103|105|106|107|108|109)_tests|session_099_establishment_tests|session_563_564_callback_send|session_validation_compat_toggles|session_544_.*|session_pure_tests|session_unparseable_frame_disposition|msgtype_classifier_019.*|session_537_.*|session_101_tests|session_tc_establishment|session_validate_gate_inbound|session_next_expected_msgseqnum)$`.

## Phase 6: User Stories 1 and 2 — the unreadable Reject, and the switch (plan step 5; FR-003, FR-004, FR-005; D2, D4, D10; E-6)

**Independent test**: the same unreadable frame under both settings, in C++ and through TOML; the Reject, the live and the stored number.

- [X] T028 [US1] Re-pin `Refusal108.EmptyMsgSeqNumOnly_NonValidating_Reason4` and `Refusal108.EmptyMsgSeqNum_Validating_Reason4_45Is0` (`test_108_inbound_refusal_reasons.cpp`).
- [X] T029 [US1] C-2.1, C-2.4 and C-2.10: `SeqNumUnreadable_Reject`, `Unreadable_NeverAdvances`, `LogonReceived_OnlyTheUnreadableReject`. RED without a validator, and for `-5` with one: a silent end. C-2.10's other frames are controls.
- [X] T030 [US2] C-2.2, C-2.3, C-2.5, C-2.7, C-2.8, on a persistent store: `Unreadable_AdvancePersistedBeforeReject`, `Unreadable_OtherChecksReject_SameAdvance`, `SwitchOff_KeepsNumber`, `Unreadable_PersistFails`, `Unreadable_AtMaximum`, `Unreadable_HeldPersist_CloseBegins`, `Unreadable_OwnLogoutOnWire`. RED: N kept, or a silent end.
- [X] T031 [US2] C-2.6: `Unreadable_AtGapDeadline`, `TwoSeqNums_DeadlineAndConsumeAgree`. RED: the frame that will advance draws the deadline's Logout, or a silent end.
- [X] T032 [US1] Order rows, moved: 34 unreadable with 43=Y and a bad 122; on a Heartbeat with the pending 112; past the gap deadline. Not moved: a Reset-mode SequenceReset with an unreadable 34, by validator and by value. Then read the whole suite against the spec's two lists of pairs: every row and sentence has a cell (FR-014, SC-005).
- [X] T033 [US2] C-8.1: `Switch_TomlKey`; the key in `tests/config/fixtures/happy_full.toml` with `tests/config/test_load_happy_path.cpp`, and in the "no QuickFIX key" list of `tests/config/test_quickfix_parity_table.cpp`.
- [X] T034 [US2] `include/fixpp/session/session_config.hpp`, `src/config/scalar_mappers.cpp`, `src/config/toml_config_loader.cpp`: `advance_on_unreadable_seqnum`, "bool, true". FR-004 rules its documentation.
- [X] T035 [US1] `src/session/session.cpp`, `include/fixpp/session/session.hpp`: Guard (4) sends an unreadable 34 to the validate gate's slow path, in Active and LogonReceived; `rejected_seqnum_` with its four callers; `resend_gap_deadline_`'s `raw_34`. E-7's predicate does not exist yet: `unreadable_can_be_expected_` lands as a **stand-in**, 43 not Y when `is_awaiting_resend()` is false, 43=Y when it is true, and 43 not Y with sequence validation off. It loses messages (M-9), so the branch is not pushed between this phase and the next.
- [X] T036 [US2] Mutants M-6, M-7, M-12 (the switch ignored; its C half is T055), M-18, M-40, M-48.

**Exit check**: `^(session_(103|105|106|107|108|109)_tests|session_099_establishment_tests|session_563_564_callback_send|session_validation_compat_toggles|session_544_.*|session_pure_tests|session_unparseable_frame_disposition|msgtype_classifier_019.*|session_537_.*|config_04[45]_tests|session_validation_gate_config)$`.

## Phase 7: User Story 2 — when the default advances (plan step 6; FR-017; D3; E-7)

**Independent test**: suite `Refusal109AdvanceTable`, on a persistent store, live and stored number read in every cell. One implementer run; the code is one commit.

- [X] T037 [US2] C-2.9: `Unreadable_WakesMark`.
- [X] T038 [US2] C-3, first table: `NoResend_Live`, `NoResend_PossDup`, `Resend_Live` (its overflowing run is T046's), `Resend_PossDup`, `ResentTail_TwoUnreadable_NothingLost`, `TailLive_Kept`, `LogonAbove789`, `LogonAbove789_ValidationOff_Advances`, `UnaskedResetAck_AboveOne_Kept`, `GarbledThenUnreadable_VanishedLost`, `FirstAfterResend_Advances`, `SecondGap_ResentAdvances`, `SequenceReset_ThenNew_Advances`, `NextConnection_StartsClear`.
- [X] T039 [US2] C-3, second table: `UnreadableGapFill_ThenTwoUnreadable_Kept`, `OverlappingResends_KeptNotLost`, `OverlapPastHighest_KeptNotLost`, `GarbledInOverlap_Kept`, `NewAfterKeptNew_Kept`, `FirstAfterKeptLive_AskedFor`, `RejectedAboveN_ThenUnreadable_Kept`, `RejectedResent_ThenUnreadable_Kept`, `CountedUnreadable_RestoresNoCount`, `TwoSeqNums_CountedAsUnreadable`, `ResentOpensGap_Kept`, `SequenceReset_RestoresNoCount`, `LogonAbove789_ThenRequest_Kept`, `ResetBeforeTheAnswer_Kept`, `LostPlace_OutlivesTheNextNew`, `ResentOpensGap_NewKept`, `EndingFrame_StillCounts`, `WrongBeginString_StillMissing`, `WrongBeginString_DuringAResend`. The four cells the contract names assert delivery.
  *Readings of T037 to T039*: two, on `$B` (quickstart §2 names the controls) and at Phase 6's head. At the second, the cells of M-9 are RED on the stand-in; record which others are, and which are green because it already gives their answer.
- [X] T040 [US2] `src/session/session.cpp`, `include/fixpp/session/session.hpp`: E-7 as its pseudo-code states it: the three members, the predicate in place of the stand-in, the scope guard `inbound_place_note` declared after `inbound_depth_holder`, `note_logon_place_` in both Logon arms, and the clear in `begin_connection_`. The slow path hands the guard the 34 and MsgType its refusal names; the identity arm tells it of a failed BeginString. Plain writes only: no allocation, no suspension.
- [X] T041 [US2] Mutants M-8, M-9, M-10, M-14a, M-14b, M-14c, M-19, M-20 (which run each of M-14a, M-14b and M-20 turns RED: quickstart §5).
- [X] T042 [US2] Mutants M-21 to M-34.
- [X] T043 [US2] Mutants M-35, M-36, M-37, M-41, M-43, M-44, M-45, M-46.

**Exit check**: `^(session_(103|105|106|107|108|109)_tests|session_099_establishment_tests|session_563_564_callback_send|session_validation_compat_toggles|session_544_.*|session_pure_tests|session_unparseable_frame_disposition|msgtype_classifier_019.*|session_537_.*|config_04[45]_tests|session_validation_gate_config|.*alloc_guard.*)$` (the allocation gate included).

## Phase 8: User Story 1 — a 34 above 32 bits (plan step 7; FR-007; D7; E-3)

- [X] T044 [US1] C-4.1 and C-4.3: `SeqNumOverflow_TooHigh_GapCloses` (RED: a silent end), `SeqNumOverflow_EndsWait_Unchanged` (control).
- [X] T045 [US1] C-4.2: `SeqNumOverflow_Logout`, its four runs and the 45 of each veto. RED: a silent end.
- [X] T046 [US2] `Resend_Live`: the run whose gap an overflowing 34 opened.
- [X] T047 [US1] `src/session/session.cpp`: `inbound_seqnum_` at Guard (4), at D7's three sub-arm reads and in `frame_end`. Active only. Repeat census C-2: every other read is recorded as unreachable or unchanged, with the reason.
- [X] T048 [US1] Mutants M-11, M-42a, M-42b, M-42c, and M-39, now that every class of the new classification exists: once per class.

**Exit check**: Phase 7's regex.

## Phase 9: User Story 4 — an unknown TestReqID does nothing (plan step 8; FR-011; D9; E-9)

**Independent test**: a TestRequest pending, a Heartbeat with a 112 never sent, on each of the four routes.

- [X] T049 [US4] C-6: suite `Refusal109UnknownTestReqId`, one cell per route, and the give-up that names the pending id. RED: a silent end.
- [X] T050 [US4] Re-pin the #753 cells of PARENT `research/findings/s3c-752-753-754-2026-12-31.md` section 5.1, row "#753, expectation changes": `tests/session/test_105_heartbeat_knob_off.cpp`, `test_105_connection_close.cpp`, `tests/session/test_537_too_high_heartbeat.cpp`, `tests/session/test_heartbeat_cadence_8cell.cpp`, `tests/capi/recovery_liveness_capi_witness_test.cpp`; and `TestReqId105Direct.UnansweredTr1_ReconnectSendsTr2` (`test_105_heartbeat_knob_off.cpp`), which that row does not list. Rename a cell whose name states the old ending.
- [X] T051 [US4] Delete the three `LogoutWait105.Absorbed_TestReqIdMismatch*` cells (`tests/session/test_105_logout_wait.cpp`) and the "earlier id" seam checks (`tests/session/test_105_seams.cpp`), with the reason in the commit.
- [X] T052 [US4] `src/session/session.cpp`, `include/fixpp/session/session.hpp`, `src/session/read_first_frame_bounded.hpp`: D9 and E-9's removals; `include/fixpp/core/error.hpp`: the description of `session_testreqid_mismatch`, whose slot stays. In the same commit, since it calls the removed helper, the whole 105 arm of `tests/fuzz/fuzz_session_recovery_admin_parse.cpp`: reference, counter and `atexit` report.
- [X] T053 [US4] Mutant M-15. Then re-run the test_108 rows the Test delta lists (a mismatched 112 as second fault) under their 108 mutants (`specs/108-inbound-refusal-reasons/quickstart.md` §4). A row that no longer fails is re-targeted or removed as quickstart §4 says. A row of window B3 whose second fault is absorbed there stays as it is where the same pair outside that window exists and its 108 mutant turns it RED; a row with no such twin gets one (S3c-R29).

**Exit check**: `^(session_(103|105|106|107|108|109)_tests|session_099_establishment_tests|session_563_564_callback_send|session_validation_compat_toggles|session_544_.*|session_pure_tests|session_unparseable_frame_disposition|msgtype_classifier_019.*|session_537_.*|config_04[45]_tests|session_validation_gate_config|.*alloc_guard.*|session_105_seam_tests|capi_recovery_liveness|error_.*_completeness)$`; the fuzz target builds.

## Phase 10: User Story 2 — the switch in C and Python, and the C view of the rest (plan step 9; FR-018)

- [X] T054 [US2] Cells. `tests/capi/config_builders_test.cpp`: the setter, both values and a null handle (C-8.2). A new live test under `tests/capi/` with its entry in `tests/capi/CMakeLists.txt` (ctest `capi_109_tests`, *proposed*): `Capi109.Switch_BothSettings`, and C-9's four: a second Logon (callback not invoked, the peer reads the Logout), an unreadable 34, an unknown 112, a `close` with a late frame. The four are read on `$B`, RED; the setter's cells need the new symbol. `bindings/python/tests/wheel/test_import_surface.py` and one round trip, under the same test name, in `bindings/python/tests/test_roundtrip.py` and in its twin `bindings/python/tests/wheel/test_roundtrip.py` (C-8.3; `ci/assert-wheel-test-parity.py` fails on a one-sided test).
- [X] T055 [US2] `src/capi/config.cpp`, `include/fix/c_api/session.h` (C-8.2's text, reentrancy class "single-thread"), `tests/abi/golden/fixpp_capi_symbols.txt`, the setters' row of the GIL table in `bindings/python/fixpp.i`. Mutant M-12, the C setter a no-op.

**Exit check**: `^(capi_pure_tests|capi_109_tests|capi_recovery_liveness)$`, `tools/check_capi_reentrancy.sh`, `ci/assert-wheel-test-parity.py`, and the three Python files under pytest with the module rebuilt. `tools/check_capi_freeze.sh` stays red until T057.

## Phase 11: Polish, part 1 — records (plan step 10; FR-015, FR-016)

- [X] T056 **(orchestrator)** Merge `origin/main` if it moved, then read `FIXPP_C_ABI_VERSION_MINOR` there: the next free minor is this feature's (1.22, unless lane W took it). Repeat after every later merge.
  Ticked on the record: S3c-R38 (PARENT `decisions/speckit/109-active-refusal-endings-owner-rulings.md`): PR #788 took 1.22, so this feature's is 1.23; `include/fix/c_api/version.h` has both entries.
- [X] T057 `include/fix/c_api/version.h`, `include/fix/c_api/session.h`: the BREAKING entry and the clauses of contract C-9, by its recipe; `tools/capi_freeze.sha256`; both pins of `tests/capi/version_test.cpp`; `.specify/api-contract.md`, `.specify/2i-capi.md`.
- [X] T058 [P] `spec/coverage-index.md`: the entries owed before any row lands (FIX-TV §6.2.2; FIX 4.4 Vol. 2's missing-MsgSeqNum rule) and the corrected title of §4.5.3.
- [X] T059 `spec/behaviors-and-limitations.md`: the spec's "B&L, catalogue and coverage delta": new rows, amended rows with B-108-1's note on the wrong BeginString, the departures, and the operator table. After T058.
- [X] T060 [P] `brain/components/`: session, session-liveness-and-reconnect, graceful-logout, inbound-message-path, c-api, config, python-api; the superseded decisions of the spec's "What this replaces", flagged where they are recorded.
- [X] T061 The close-out checks of quickstart §8, PARENT `.claude/scripts/check_bl_delta.py` and `check_bl_citations.py`. The mutants' names and results are in the evidence file, not in comments. Bring the old names of the renamed cells in `spec.md`, `quickstart.md` and this file to the new ones, and replace the known positives of quickstart §1 that the re-pins removed (C-4's second, both of C-6; S3c-R31).

**Exit check**: T061's scripts, and `^capi_pure_tests$`.

## Phase 12: Polish, part 2 — verification and close-out

- [X] T061a **(orchestrator)** `/simplify` over the implementation diff (constitution XVI §7: before `/speckit-verify`), ahead of every other task of this phase. The orchestrator triages; the implementer applies the in-scope simplifications. Then Phase 9's exit check again, and the mutants of every function that changed.

- [X] T062 [P] `tests/fuzz/corpus/session_recovery_admin_parse/`: one seed for each class of 34, in Active frames and before a fault; then the fuzz run of quickstart §6.
- [X] T063 The lanes of quickstart §6, targeted: ASan, UBSan and TSan over `session_109_tests` and the binaries the branch touched (TSan repeats the `CloseLogoutInFlight` cells as §6 says); `linux-gcc-release` over the same; clang-tidy and cppcheck on the changed sources; coverage of the added lines. Under ASan, read `PumpWindowMiss.FeedMissDrainsWhileCallerTemporaryAlive`'s documented teeth again with its new stimulus: the drain removed from `feed()`'s miss branch gives a heap-use-after-free (S3c-R32).
- [X] T064 **(orchestrator)** MSVC: take `/mnt/c/temp/fixpp/.sandbox-lock`, build the touched targets with `-k 0`, run them, release the lock.
- [X] T065 **(orchestrator) Ask the owner for a window first.** `scan_frame_header_bench` and `on_inbound_frame_bench`, paired as quickstart §7 says. A slowdown over +5 % goes to the owner.
  Done: the final timing is S3c-R56's. Every row is under +5 %, and under the limit S3c-R52 set for 109. Readings: `.specify/decisions/109-active-refusal-endings-evidence.md`, "The place note's early return".
- [X] T066 Every buildless Tier 1 job of `.github/workflows/tier1.yml`, and the whole pytest suite, the wheel's import test included.
  `tools/check_capi_freeze.sh` is green since T057's version entry (C-ABI 1.23). The other jobs passed (the SWIG script run directly, without its step's `pip install`), and so did the in-tree suite and `test_import_surface.py`. Of the wheel's tests, `test_installed_only.py` needs an installed wheel, which only the wheel job builds.
- [X] T067 One full `ctest` on `linux-clang-debug` at the final head, last of the runs, outside an MSVC window. Every existing cell outside the Test delta is green unedited: `git diff --stat <merge base> -- tests` lists only files this list names.
- [X] T068 **(orchestrator)** `/speckit-verify`; remove `$B` and `$M`.
  Done: `.specify/decisions/109-active-refusal-endings-verify.md`, read at `96ed00f2`; the waiver for `session_105_tests` is S3c-R50. `$B` and `$M` stay until Gate B closes, since a fix there may need them; the orchestrator removes them then.
- [X] T069 [P] **Catalogue close-out**: `spec/feature-catalogue.md`: the notes on S-003, S-004, S-007, S-008 and S-032, the feature's own row `done` with its evidence, and the matching `spec/coverage-index.md` entries.
  **Done:** none owned, as for 104 to 108: `grep -nE '109-active|#752|#753|#754|#781'` over `origin/main`'s catalogue finds no row (a seeded row is found), and no row's /specify column names 109. So 109 has no row of its own. The rows it amends carry a dated "109 amends this row" note, their states unchanged: S-003, S-004, S-007, S-008, S-032, TC-002 and TC-010 (the last three backlog) and CA-004 (C-ABI 1.23). Their coverage-index entries carry 109's notes: FIX-SL §4.4.2, §4.5.4, §4.5.5 (S-003 and S-004) and §4.10, and FIX-TC scenarios 2 and 14. S-041 carries the dated note too (Gate B round 4); 109 changed none of its coverage-index entries.
- [X] T070 **Feature-completeness audit (the FINAL task)**: every task is `[X]` or waived with a reason; every FR and SC below maps to a landed test and landed code; the catalogue rows are `done` with their index entries. Verdict in `.specify/decisions/109-active-refusal-endings-completeness.md`.
  Done: COMPLETE at `96ed00f2` (its section "At 96ed00f2"). T065 is the one item left out, by S3c-R45.

**Exit check**: T067's full `ctest` green at the final head, every job of T066 and the pytest suite green, and T070's verdict with nothing open.

After these: the PR, with the notes owed to the owner at merge (S3c-R20), `/gate-b` and `.specify/close-out.md`.

## Dependencies

- Phases run in order, one implementer at a time: `session.cpp` and the 109 test file are in nearly all of them. 1 and 2 block everything; 3 blocks 4 and 5; 4 blocks 5, which uses its sub-arm; 6 blocks 7, and 7 blocks 8; 9 needs only 3; 10 needs 6 and, for its four live cells, 5 and 9; 11 and 12 come last.
- Inside a phase only the `[P]` tasks may run beside another (T003 with T002; T058 and T060 with T057; T062 with T063's builds queued; T069 with T068).
- **First useful increment**: Phases 1 to 5 (US5, US3 and the endings of US1). It is not pushed alone: the feature is one PR.

## Coverage

One owner each; "+" names tasks that add a part.

| Item | Task | Item | Task |
|---|---|---|---|
| FR-001, FR-002, FR-006 | T019 | FR-012 | T016, + T023 |
| FR-003, FR-005 | T035, + T040 | FR-013 | T012 |
| FR-004 | T034 | FR-014 | T032, + T018, T025 |
| FR-007 | T047 | FR-015 | T057 |
| FR-008, FR-009, FR-010 | T026 | FR-016 | T059, + T058, T060, T069 |
| FR-011 | T052 | FR-017 | T040 |
| | | FR-018 | T055 |

| Item | Task |
|---|---|
| SC-001 | T070, from the base readings of T010, T016, T017, T023, T024, T029, T044, T049 |
| SC-002 | T061: census C-1 repeated at the head, each silent ending left in Active matched to X-6 to X-9, a failed persist or `B-092-6` |
| SC-003 | T054 for C, + T023 and T024 for C++; Python wraps the C ABI and has no cell of its own |
| SC-004 | T030, + T038, T039 |
| SC-005 | T032, + T020, T027, T036, T048 |
| SC-006 | T010, + T017, T025 |
| SC-007 | T004 and T067 for the output (C-11's whole frames; existing cells, unedited), + T065 for the cost |

| Contract | Task | Contract | Task |
|---|---|---|---|
| C-1.1 to C-1.3 | T016 | C-4.1, C-4.3 | T044 |
| C-1.4 to C-1.6a | T023 | C-4.2 | T045 |
| C-2.1, C-2.4, C-2.10 | T029 | C-5 | T024 |
| C-2.2, C-2.3, C-2.5, C-2.7, C-2.8 | T030 | C-6 | T049 |
| C-2.6 | T031 | C-7.1, C-7.2 | T010 |
| C-2.9 | T037 | C-7.3, C-7.5 | T017 |
| C-3 | T038, T039, T046 | C-7.4 | T025 |
| C-8.1 | T033 | C-8.2, C-8.3 | T054 |
| C-9 | T057, its cells T054 | C-10 | T018, T025, T032 |
| C-11 | T004 | | |

| Mutants | Task |
|---|---|
| M-3 | T013 |
| M-1, M-4, M-5, M-17, M-38, M-49, M-50 | T020 |
| M-2, M-13a, M-13b, M-16, M-47 | T027 |
| M-6, M-7, M-12 (switch), M-18, M-40, M-48 | T036 |
| M-8 to M-10, M-14a to M-14c, M-19, M-20 | T041 |
| M-21 to M-34 | T042 |
| M-35 to M-37, M-41, M-43 to M-46 | T043 |
| M-11, M-39, M-42a to M-42c | T048 |
| M-15 | T053 |
| M-12 (C setter) | T055 |
