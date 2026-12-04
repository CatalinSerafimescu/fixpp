# Quickstart: validating 108

Run from the 108 tree (the main checkout, branch `108-inbound-refusal-reasons`). One build or ctest at a time.
Sanitizer lanes are targeted (the feature's label and the touched binaries), never `-L session` or a full run.
Every enumeration below is a recipe; run it at the head, never trust a remembered list.

## 1. Censuses (before the first code change, again at the head)

**C-1, the Reject call sites (SC-005, FR-006).**
`git grep -nE 'emit_session_reject_\(|inbound_reject_leaf_\(|inbound_reject_best_effort_leaf_\(|build_reject(_with_text)?\(|build_inbound_reject_\(|encode_session_reject_\(' -- src/session`
Read each hit: it names its 373 (no default, no 3). Prove the census can see a positive: on the base it shows the
two-argument `emit_session_reject_` calls and `inbound_reject_best_effort_leaf_`'s literal 3.

Every C-3 recipe below names one hit it must find on the base (its known positive); a recipe that does not find it
is broken, and its zero proves nothing.

**C-2, the refusal arms (the class table; spec "re-derive"), two passes.**
(1) The helper census:
`git grep -nE 'emit_session_reject_|inbound_reject_leaf_|inbound_reject_best_effort_leaf_|inbound_business_reject_leaf_|end_session_silently_|send_ending_logout_' -- src/session/session.cpp`,
each hit read in its function and kept when reached from `on_inbound_active_`.
(2) The control-flow audit, because an arm need not call a helper: list the sub-arms with
`git grep -nE 'Session::on_inbound_active_[a-z_]*\(' -- src/session/session.cpp`, then read every `co_return` and every
`slow.k =` in `on_inbound_active_` and in each of them, and keep those that leave a frame unprocessed. Known positive:
the 103 acknowledgement drain in `on_inbound_active_` (class row 1b), which pass (1) cannot see. A new arm found here is
checked against the spec's table, not added to scope. Then derive E-1's leaves at branch granularity, one leaf per
outcome (data-model E-1's recipe; known positive: the splits 10b1a/10b1e/10b1m and 10m1/10m2, which a leaf-level reading
collapses), and from them the precedence pairs (contract C-9a's recipe, one row per outcome).

**C-3, the cells that pin today's behaviour of an IN row and must move.** Each hit is read; a cell that asserts the
old answer is re-pinned in the commit before the code, and named in tasks.
- Rows 4, 4b (empty and format → 5, empty String accepted):
  `git grep -nE 'wire_field_value_out_of_range|EmptyValue|373=5|"373", *"5"|reason.{0,12}5\b' -- tests/wire tests/session tests/capi tests/interop`
  and the conformance vectors `tests/wire/conformance/w014_validate.csv`. Known positives:
  `ValidatorEnumDomain.EmptyValueStringAcceptsViaBypassedEnumCheck` and
  `ValidatorEnumDomain.EmptyValueCharRejectsViaTypeArmNotEnumArm` (`tests/wire/validator_enum_domain_test.cpp`) (renamed at H4a to `ValidatorEnumDomain.EmptyValueStringRejectedAsEmpty_Reason4` and `ValidatorEnumDomain.EmptyValueCharRejectedAsEmpty_Reason4`, S-R52; the old names hold on `$B`).
- Row 4b on ResendRequest (an empty 7 answered as 7=1 without a validator):
  `git grep -nE '7=\\x01' -- tests/session`. Known positive:
  `ResendAnswerBeginSeqNo580.SevenEmptyOrNonNumeric_ValidatingRejects_OtherwiseAnsweredAsSevenOne`
  (`tests/session/test_538_resend_answer_store_failure.cpp`) (renamed at H5a to `ResendAnswerBeginSeqNo580.SevenEmptyRejected_NonNumericValidatingRejects_OtherwiseAnsweredAsSevenOne`, S-R53; the old name holds on `$B`): its empty arm moves to 4 on both sessions.
- Rows 5, 6 (silent identity ending):
  `git grep -nE 'BeginString.{0,30}[Mm]ismatch|CompI[dD].{0,30}[Mm]ismatch|check_comp_id|end_session_silently' -- tests`.
  Known positive: `tests/capi/inbound_frame_dispositions_c7_witness_test.cpp` (its BeginString-mismatch comment).
- Rows 7, 18 (35=3 exempt; no `fromAdmin` for a Reject; I-5):
  `git grep -nE 'I-5|NoRejectLoop|InboundReject|no.{0,6}Reject.{0,6}of.{0,6}a.{0,6}Reject' -- tests`.
  Known positive: `CapiC7Witness.Row6_InboundRejectTrafficKeepsTheSessionUp`.
- Rows 17, 19, 23, 25, 26 (373=3):
  `git grep -nE '373=3|"373", *"3"|reason.{0,20}== *3\b|SessionRejectReason.{0,10}\b3\b' -- tests`.
  Known positive: `tests/session/test_admin_emit_toadmin_coverage.cpp` (its 373=3 discriminator).
- Row 10 (122 malformed → 1): `git grep -nE 'Malformed(Orig|122)|ArmC_Malformed' -- tests`. Known positive:
  `AdminEmitToAdminCoverageTest.Reject_021RC1_Malformed122`.
- Row 12 (fall-through): `git grep -nE 'FallsThrough|Unparseable52|OutOfRangeSendingTime' -- tests`. Known positive:
  `PossDupValidationTest.AdminPossDup_OutOfRangeSendingTime_FallsThrough`.
- Row 21 (GapFill without `fromAdmin`): `git grep -nE 'GapFill.{0,60}fromAdmin|from_admin.{0,40}[Gg]ap' -- tests`.
  Known positive: `tests/session/unparseable_frame_disposition_test.cpp` ("GapFill fromAdmin (sequence check off)").
- Row 24's no-Application leg (row 24b, 373=3 → 99 with no Application): `git grep -nE 'DupLogon|InboundDupLogon' -- tests`.
  Known positive: `FsmMatrixWitness.Active_InboundDupLogon_SessionReject_StaysActive` (it counts the Reject and passes
  unmodified).
- The shape on the tables that drop a field (D1; establishment rows included), keyed on the judging table, not on the
  BeginString (S-R47; tasks T025): the tests that put FIX40 to FIX43 on a session and every inline dictionary that
  declares a MsgType 3 message. Known positive: `tests/session/test_101_support.hpp`'s `Kind::fix42`. A session on
  `make_minimal_dictionary()` (`tc_reject_test`'s configuration) defines no MsgType 3 and keeps today's shape. A run
  of the targeted binaries after the code is the final check.
- An empty MsgType (S-R17: 11 kept when validating; 4 with 371=35 without a validator):
  `git grep -nE '35=\\x01' -- tests/session tests/capi`; each hit read for an Active frame on a session without a
  validator that expected a dispatch.
- The precedence pairs (contract C-9a's pair table): for each pair, the cells that pin its later step (C-9's pin for
  that row, and C-9a's leaf pins) are read for a frame of the pair's shape that asserts the later step's old answer,
  one sub-list per shape, each found by the base's answer for it (S-R45):
  - an empty value, an empty 52 included. The base answers an Active frame with an empty 52, MsgType not 3 or 5, with
    Guard (3)'s Reject 10, the Logout and the end on both session kinds (`Session::inbound_sending_time_ok_` reads an
    empty 52 as absent; the validator types 52 as String and tests a required field's presence, so the gate passes it).
    `git grep -nE '373.{0,6}10|reason.{0,20}== *10\b|SessionRejectReason.{0,12}10\b' -- tests/session tests/capi`, each
    hit read for an Active frame with an empty 52 (known positive `SendingTimeIntegration.MissingSendingTimeInActiveRejects`,
    an absent 52 on the same branch, kept), then `git grep -nE '52=\\x01|Empty(Sending|52)' -- tests/session tests/capi`
    (known positive `AcceptorLogonSendingTimeTest.Cell5_Empty52_RejectReason10_NoLogout`, a Logon, not owned). Their
    zero proves nothing on its own: a field-list builder can write `52=`, and the full ctest is the backstop;
  - a 35=3 with a stale or empty 52 (base: persisted): the rows 7, 18 sub-list above, read for that shape;
  - a PossDup Logout with a parseable 122 and an absent, empty or unparseable 52 (base: stage 1 falls through and the
    Logout is processed): the row 12 sub-list above, read for that shape.
- Row 6a (an absent 49 or 56 → Reject 1, FR-026): not a grep, since a frame builder can omit a field in many ways.
  Run the touched session binaries with step 5c in place (C-4's method) and read every cell that fails having sent a
  frame without 49 or 56. Prove the run can report: seed one cell that omits 56 on a session without a validator; the
  run must list it. The seed is removed before the census's result is recorded.
- FIXT11's 1409 values (research D12): `git grep -nE 'FIXT11|fixt11' -- tests python bindings tools ci .github cmake`, each hit
  read for a count, a hash, a frozen copy or an enumeration pin. Known positives:
  `tests/dictionary/xml_enum_codeset_test.cpp`'s FIXT11 row, `tests/session/test_099_msg_type_default.cpp`'s `W25Dictionary` cell.
- The C ABI error map: `tests/capi/expected_error_map.csv`, `tests/core/test_101_error_completeness.cpp`,
  `tests/capi/error_surface_test.cpp` (one new `core::error` slot).
- SC-009's own recipe (spec): `git grep -nE 'I-5|NoRejectLoop|InboundReject|wire_field_value_out_of_range|FallsThrough' -- tests`.

**C-4, #745's blast radius (SC-007).** Not a grep: build the touched test binaries with E-11's refusal in place and
run them; every cell that fails on `clock_not_set` opened a clockless Session; give it a clock and, where Guard (3)
now runs, a fresh SendingTime. Repeat until clean. A cell that ignores `open()`'s result could still pass, so in the
census build the refusal also writes one marker line to stderr, and every cell whose output carries it is listed
whether it passed or not. Prove the run can report: seed one cell that opens a Session with no clock and ignores
`open()`'s result; the run must list it. Remove the seed and the marker before the result is recorded.

**C-5, size pins.** Data-model E-13's recipe: `git grep -nE 'sizeof\((fixpp::session::)?(SessionConfig|Session|FrameHeader|ending_wait_state|peer_logout_mark)\)' -- include src tests bench`,
and the same for each by-value holder of a type that grows (re-derive: `git grep -nE 'SessionConfig [a-z_]+;' -- include src`).
Known positive for the grep's form: the same pattern with `OffsetTable::Config` finds its pin in
`tests/wire/offset_table_test.cpp`; a run that misses it is broken, and a zero for 108's types proves nothing on its
own. The instrument of record is the full `-k 0` build of T214, where a pin the grep misses fails to compile.

**C-6, too-low Logout sites (FR-018; contract C-7.2).** A caller census, not a phrase grep (the phrase has hits only
where the text is built). (1) `git grep -n 'write_too_low_text(' -- src/session`; (2) for each hit's enclosing
function, its callers (`git grep -n '<function>(' -- src/session`), repeated until a caller writes a Logout with the text
(`refuse_logon_with_logout_`, `send_ending_logout_`, `on_inbound_active_too_low_logout_`'s Logout) or passes it on as a
parameter, which is followed the same way; (3) the list of (builder caller → Logout write) pairs is the site manifest.
Known positive: 107's too-low peer-Logout reply, reached through `on_inbound_active_too_low_logout_`'s `text` parameter
from `on_inbound_active_out_of_sequence_`; a census that does not reach it is broken. Each manifest entry is one row of
`Refusal108TooLowLogout.SessionStatus1409_OnFixt_TooLowLogouts` (a TEST_P), and the row names its entry; at the head, an entry with
no row, or a row with no entry, fails the census.

## 2. RED on the base (`43b56978`)

1. **#727 first** (S-R9): `IdentityFirst106.ValidateFirst_Acceptor_NumbersFromStore_727` and its initiator control in
   `session_106_tests`. Reproduced → FR-021's fix is in scope. Refuted → no production change; #727 closes with the
   cell's output as evidence.
2. Every cell of the contract's C-9 and C-9a is run on the base and checked against its labelled kind. A **RED-first**
   cell must fail for the reason its row names (one that passes on the base is redesigned, never kept). A **pin** must
   pass on the base. A **control** must pass on the base, and its named mutant (§4) must turn it RED; a control whose
   mutant leaves it GREEN is redesigned. Record lane, binary, cell, kind and the failing assertion.
3. The scan's reading of a Length/Data pair (D-7): `Refusal108.Row2_PairFaultKeepsReason5` and the scan cell on
   `95=<SOH>96=<SOH>`, `Refusal108.Scan_EmptyLengthAndEmptyData_ReadWithoutFault` (a pin: no fault on either tree),
   confirm F-5 before D-7's code relies on it; its head half, `Refusal108.Scan_EmptyLengthAndEmptyData_Reason4`, is
   RED-first (base: the frame reaches dispatch).
4. The FIXT.1.1-against-FIX.4.4 frame (F-12): the 2(i) cell's first assertion is that the garbled-frame count did not
   move.

## 3. Cells, by step

| Step | Binary | Run |
|---|---|---|
| Validator (E-4) | `wire_dict_tests`, `wire_pure_tests` | `ctest -L 108` plus `wire_dict_tests` and `wire_pure_tests` |
| Dictionary (FIXT11's 1409) | the `dictionary` label's binaries | `ctest -L dictionary` |
| Session (E-1 to E-9) | `session_108_tests` (new, labels `session;108`, in the 105 bucket shape) | `ctest -L 108 --no-tests=error` |
| Re-pinned | `session_pure_tests`, `session_inbound_poss_dup_validation`, `session_validate_gate_inbound`, `session_106_tests`, `session_107_tests`, `application_business_reject_019_test`, `capi_pure_tests`, `capi_inbound_frame_dispositions_test`, `error_101_completeness`, `config_044_tests`, and every binary C-3 names | by binary |
| Allocation (D16) | `test_544_run_thread_windows` (Release): the accepting-`fromAdmin` window, the no-Application window and the GapFill window | its ctest entries |
| Fuzz (D6, D5) | `fuzz_session_recovery_admin_parse` (the scan) and `fuzz_wire_validator` (the validator) | each corpus run |
| Python | the Python suite (behaviour only) | as the repository runs it |

## 4. Mutants (in a scratch copy, never in the PR's worktree)

Each turns at least one named cell RED; a mutant whose reconfigure or build failed proves nothing. That is detected by
the reconfigure's and the build's exit codes (each must be 0) and by the binary's freshness (built after the mutant's
edit), checked before the run.

**Edit points after S-R76** (by string; each matches once in the named function, or once in the file where no function is
named; `session.cpp` unless said). S-R75 fixes `Hm` after these edits.

| Mutant | String |
|---|---|
| M-7 | `declared.contains(373) &&` in `shape_session_reject` (the step, called by `encode_session_reject_` alone) |
| M-9 | `if (!comp_ids_match_(hdr)) {` in `on_inbound_active_`, moved ahead of `if (hdr.msg_type != "5" && !inbound_sending_time_ok_(hdr)) {` |
| M-13 | `return mark_claim{.moved = true, .veto = peer_logout_.veto};` in `session.hpp`: a set veto becomes 99 |
| M-20 | `shape_session_reject(reject_judging_table_(), ref_tag_id,` in `encode_session_reject_`: `inbound_tv_.get()` |
| M-25 | at each site of E-15: `bool const own_logout_at_entry = own_logout_on_the_wire_();` (stage 1's: `bool const own_logout_at_entry = !arm_c && own_logout_on_the_wire_();`) and `writes_withheld_()`; the Reset-mode veto's `if (!own_logout_on_the_wire_()) {` |
| M-26 | `.with_reason = true,` in `admin_messages.cpp`'s `build_reject_with_text` is the field the shaping step decides |
| M-33 | `if (ending_wait_.phase == ending_wait_state::phase_t::armed && ending_wait_.identity &&` in `on_inbound_active_` (arm 2: its `ending_wait_.identity` term) |
| M-36 | arm 1: `if (!identity_correct) {`; arm 2: `bool resets = frame_class.valid_seq;`, both in `on_inbound_identity_wait_end_` |
| M-37 | `bool const identity_correct = hdr.begin_string == cfg_.begin_string && comp_ids_match_(hdr);` |
| M-41a, M-41b, M-41c | `bool const own_logout_at_entry = own_logout_on_the_wire_();` (arm 1 also the read below it) and `if (own_logout_at_entry || writes_withheld_()) {` in `on_inbound_active_validate_failed_` |
| M-42 | the same two in `on_inbound_active_sending_time_reject_`; its read after Reject 10's write is `if (writes_withheld_()) {` |
| M-43a, M-43b, M-43c, M-45 | `bool const own_logout_at_entry = !arm_c && own_logout_on_the_wire_();` and `if (!arm_c && (own_logout_at_entry || writes_withheld_())) {` in `on_inbound_active_poss_dup_` |
| M-44 | the two `if (writes_withheld_()) {` of `on_inbound_active_identity_refused_`: after the persist (steps 1b and 2), and before `send_ending_logout_` (step 3) |
| M-52 | arm 1: `auto const claim = identity ? *identity : claim_peer_logout_none_();` in `send_ending_logout_`; arm 2: `receipt_owner.emplace(*this);` in `on_inbound_active_identity_refused_` not run, and the same statement run under `identity` before the reset point in `send_ending_logout_` |
| M-56 | `writes_withheld_()` replaced by `own_logout_on_the_wire_()` at the arm's site, one site per arm |

- **M-1** restore 35=3's exemption at the validate gate → `Refusal108.InboundReject_EmptyRefusedBeforeFromAdmin`.
- **M-2** reinstate an implicit 3 in `inbound_reject_best_effort_leaf_` → `Refusal108.LogoutVeto_RejectCarriesReason`.
- **M-3** map default back to 3 → `Refusal108.AdminVeto_UnmappedError_Reason99` and `ValueChecks108.ReasonMap_FormatIs6_Default99`.
- **M-4** two arms: drop the scan's empty test → `Refusal108Tc14.Tc14d_NonValidating`,
  `Refusal108.Scan_EmptyLengthAndEmptyData_Reason4` and the non-validating instances of `Refusal108Precedence.Precedence_EmptyValue`,
  except its `Overflow` pin (S-R79 (1): Disconnected and `store_seqnum_overflow` with or without the mutant);
  `first_empty_tag` set at every empty field (the last one wins) → `Refusal108.Row4b_FirstEmptyInWireOrder`.
- **M-5** two arms (S-R78 (4)): has-value alone after membership → `ValueChecks108.UndefinedEmpty_Reason4`; the whole value
  check after membership (101 D2's order; M-5/2) → `ValueChecks108.OrderPerField_FirstFaultDecides` and
  `ValueChecks108.UndefinedEmpty_Reason4`. The first cell sends no empty value, so the first arm does not reach it.
- **M-6** two arms: enumeration before format (at `check_value` since S-R93: the `enum_ok` fault returned before the type
  switch) → `ValueChecks108.Boolean43X_FormatBeforeEnum_Reason6`; `enum_ok` ignored, an enumeration fault never returned
  (S-R93's condition, M-6/2) → the three `ValidatorEnumDomain.*OutOfDomainRejectsReason5` cells.
- **M-7** shape: always write 373 → `Refusal108.RejectShape_ByBeginString` and `Refusal108.FixppPair_NoRejectOfOwnReject`, on the
  versions whose table lacks 373 or the reason (FIX.4.0 to FIX.4.3); FIX.4.4's and FIXT11's declare both, so those instances
  do not move (S-R78 (4)).
- **M-8** BeginString back behind the validate gate → `Refusal108OrderBeginString.Order_BeginStringBeforeValidation`.
- **M-9** CompID back ahead of SendingTime → `Refusal108OrderSendingTime.Order_SendingTimeBeforeCompId`.
- **M-10** no unconditional advance on BeginString (step 1 as `consume_rejected_seqnum_` of the frame's 34) →
  `Refusal108Tc2iAdvance.Tc2i_BeginStringMismatch_AdvancesWhatever34And35` (S-R55 (7)).
- **M-11** identity failure not absorbed during a wait (E-6 step 0 deleted) → `Refusal108.IdentityFailureDuringWait_Absorbed`
  and `Refusal108.Identity_GiveUpLogoutInFlight_Absorbed`, through their NextNumIn and its persisted value (the frame at
  NextNumIn): with step 0 deleted, step 1 advances and persists, step 1b's re-read stops the arm, and in these windows
  `send_ending_logout_` would absorb anyway, so nothing else moves.
- **M-12** two arms: GapFill applies NewSeqNo despite a veto → `Refusal108.GapFillVeto_NewSeqNoNotApplied`; the GapFill's
  `fromAdmin` call removed → `Refusal108.GapFill_FromAdminOnce` (its `fromAdmin` count).
- **M-13** the mark drops its reason (claim writes 99) → `Refusal108.MarkVeto_OwedRejectCarriesReason`.
- **M-14** 1409 on a FIX.4.4 session → `Refusal108TooLowLogout.SessionStatus1409_Fix44_Absent`; 1409 with the option off →
  `Refusal108TooLowLogout.SessionStatus1409_Off_ByteIdentical`; the Text(58) test dropped →
  `Refusal108.SessionStatus1409_OtherLogouts_Absent` (S-R71 (6)).
- **M-15** nine arms: delete the null-clock test in `open()` → `Refusal108.Open_NullClock_ClockNotSet`; the test reads
  `EngineConfig::clock` only, ignoring `clock_override` → `Refusal108.Open_ClockOverrideOnly_Succeeds` (S-R36);
  `inbound_sending_time_ok_`'s clock term deleted → the four `Refusal108.RefusedOpen_*_FramesDoNotCrash` cells;
  the clock test moved ahead of `inbound_tv_`'s resolution → `Refusal108.RefusedOpen_NoClock_WithApplication_FramesDoNotCrash`;
  the null test of `on_inbound_active_sending_time_reject_`'s stamp deleted → the same four cells (S-R71);
  `on_inbound_active_too_high_logout_`'s null-clock term deleted, and the null tests of three stamps, `acknowledge_peer_logout_`'s,
  the in-sequence Logout's reply (`on_inbound_active_logout_`) and the too-low Logout's (`on_inbound_active_out_of_sequence_`),
  each deleted alone → `Refusal108.RefusedOpen_NoClock_Logouts_DoNotCrash` (S-R72).
- **M-16** RC#1 back to 1 → `Refusal108.PossDup_Malformed122_Reason6`; Arm D's fall-through restored →
  `Refusal108.PossDupLogout_Unparseable52_Reject6_StaysActive` and every row of
  `Refusal108PrecedencePossDup52.Precedence_PossDupLogoutUnparseable52` except its `Overflow` pin (S-R79 (1)).
- **M-17** two arms: the inbound Reject's record removed → `Refusal108.Tc7_InboundReject_FromAdminOnce_Logged` and
  `Refusal108.Tc7_InboundRejectVetoed_RejectOfReject`; moved after `fromAdmin` → the first only (S-R79 (2): it counts the
  records inside `fromAdmin`, the second reads them after the frame).
- **M-18** the validate gate's and Guard (3)'s 35=5 exemptions removed with 35=3's →
  `Refusal108.Validating_LogoutWithEmptyOrUndefinedField_ProcessedAsLogout` and
  `Refusal108.LogoutStaleSendingTime_ProcessedNoReject10`.
- **M-19** the scan's empty test excludes 35 again → `Refusal108.EmptyMsgType_NonValidating_Reason4_371Is35`.
- **M-16b** Arm C reads an empty 122 as absent again → `Refusal108.PossDup_Empty122_Reason4`; **M-16c** an absent 52
  answered 6 → `Refusal108.PossDupLogout_Absent52_Reason1`; **M-16d** stage 1's empty-52 branch removed (an empty 52
  joins the unparseable branch, 6) → `Refusal108.PossDupLogout_Empty52_Reject4`.
- **M-21** `decimal_overflow` mapped with `decimal_invalid_input` to 6 → `ValueChecks108.DecimalOverflow_Reason5`.
- **M-22** FR-004's 35=5 exemption dropped → `Refusal108.Row4b_LogoutExempt`.
- **M-23** the identity arm's entry test narrowed to `ending_in_progress_()` → `Refusal108CloseLogoutInFlight.Identity_CloseLogoutInFlight_Absorbed`
  (not the give-up twin or the wait cell: `ending_in_progress_()` holds in both of their windows, so they stay GREEN
  under M-23; their teeth are M-11).
- **M-24** the identity arm claims the mark after its advance, with a store whose persist suspends long enough for the
  bound to run → `Refusal108.Identity_AdvanceWakesBound_Reject9ThenOneLogout`.
- **M-25** E-15's test removed from every site → `Refusal108OwnLogoutOnWire.OwnLogoutOnWire_NoReject` (its control sub-cases included).
- **M-26** the public `build_reject_with_text` routed through the shaping step → `Refusal108.PublicBuildRejectWithText_ByteIdentical`.
- **M-27** a 35=5 identity failure answered with the R-2 kind (a wait) → `Refusal108.Tc2i_WrongBeginStringLogout_ReplyNoWait_NotProcessed`
  and `Refusal108.Tc2k_Logout_Reject9_ReplyNoWait_NotProcessed`; each asserts the disconnect before the wait's bound
  (`logout_disconnect_timeout_ms`) with no peer Logout sent, its budget derived from that bound.
- **M-28** FR-004's test moved behind the sequence checks → the C-9a rows of `Refusal108Precedence.Precedence_EmptyValue` at the
  sequence leaves (E4, E5, E5a, E5m, E5b, E6, E6a, E7, E8, E8b, E9, E9a, E9m, E9n, E9b, K1, K1m, K1n, K2, K2n; its
non-validating instances).
- **M-29** the validator's has-value test skipped for String, Boolean and Data fields (today's acceptance) → the
  validating instances of every `Refusal108Precedence.Precedence_EmptyValue` row except its `Overflow` pin (S-R85 (1)), and
  the String-like instances of `ValueChecks108.EmptyValue_EveryType_Reason4`.
- **M-30** Guard (3)'s 35=3 exemption restored → every row of `Refusal108Stale52.Precedence_InboundRejectStale52`,
  except its `Overflow` pin (S-R79 (1)), and `Refusal108.InboundReject_SendingTimeChecked`.
- **M-31** E-1 step 15's return removed (a 35=3 falls through to `fromApp`) → `Refusal108.Tc7_InboundReject_FromAdminOnce_Logged`
  (its `fromApp` count). Not the vetoed cell (S-R79 (5)): a veto leaves the step for `on_inbound_active_from_admin_failed_`
  ahead of that return.
- **M-32** Codex round 2's counter-proposal: a re-read of `own_logout_on_the_wire_()` after the Reject's number is
  assigned that drops the frame, cut after its store call in `store_then_emit` (S-R79 (6); the cell's `close()` begins
  during that store call, after a read made straight after `assign_outbound`) →
  `Refusal108.RejectNumberedBeforeLogout_CloseDuringStore` (the Reject is missing, or the Logout's store fails its order check).
- **M-33** E-1 step 3a removed → `Refusal108IdentityWaitWrong.IdentityWait_WrongIdentityLogout_EndsUnprocessed` (its instances run to
  the bound; its budget is derived from `logout_disconnect_timeout_ms`) and
  `Refusal108IdentityWaitCorrect.IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent` (the reply reaches step 8's in-sequence route,
  which advances NextNumIn; `fromAdmin` and the reset alone would not tell the two apart), except its `Seq0_KnobOn` and
  `PossDupBelow_KnobOn` instances (step 8's off-NextNumIn route gives them the same outcome; their teeth are M-36's
  arms); step 3a not keyed on the identity flag → `Refusal108.SendingTimeWait_WrongCompIdLogout_Absorbed` (S-R32).
- **M-34** stage 1 keyed on `first_empty_tag` instead of the presence bits →
  `Refusal108.PossDupLogout_EarlierEmptyField_Empty122_Reason4` and `Refusal108.PossDupLogout_EarlierEmptyField_Empty52_Reason4`.
- **M-35** four arms: the record's Text length dropped → `Refusal108.Tc7_InboundReject_LongText_PrefixAndLength`; the
  record-only parse removed (no Application) → `Refusal108InboundRejectNoDelivery.InboundReject_NoApplication_Logged`; a failed parse writes no
  record → both instances of `Refusal108InboundRejectLateParse.InboundReject_LateParseFailure_RecordFieldsAbsent`; the late-parse close run on
  every path (not only where `fromAdmin` was owed) → that cell's no-Application instance (the session must stay up).
- **M-36** two arms: step 3a's correct-identity branch processes nothing (S-R26's literal reading: `resolve_ending_wait_`
  and Disconnected only) → `Refusal108IdentityWaitCorrect.IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent` (its `fromAdmin`
  count and its reset under `reset_on_logout`) except its two `Seq0_KnobOn` instances, for which that branch processes
  nothing either; its reset made whatever the frame class → those two `Seq0_KnobOn` instances (a reset at MsgSeqNum 0).
- **M-37** step 3a's identity test removed, so every peer Logout during the wait is processed as LogoutSent's →
  `Refusal108IdentityWaitWrong.IdentityWait_WrongIdentityLogout_EndsUnprocessed` (its `fromAdmin` count and its reset under
  `reset_on_logout`), except its `Seq0` instances (S-R80 (1): with MsgSeqNum 0 LogoutSent's processing calls no
  `fromAdmin` and makes no reset; teeth M-33's first arm).
- **M-38** E-1 step 5c removed (an absent CompID read as a mismatch again) → `Refusal108AbsentCompId.AbsentCompId_Reason1_StaysUp`
  (its non-validating and 35=5 instances) and every row of `Refusal108PrecedenceAbsentCompId.Precedence_AbsentCompId`
  except its three pins, `GapDeadline`, `PossDupStage1GapDeadline` and `Overflow` with `_CheckOff_NonValidating` (S-R57 (6),
  S-R58 (2): without 5c the row's own answer equals pair A's "After" there).
- **M-39** step 5c keyed on the empty view instead of the presence bits → `Refusal108.AbsentCompId_EmptyCompIdLogout_Reject9`.
- **M-40** step 5c moved behind Guard (3) → `Refusal108PrecedenceAbsentCompId.Precedence_AbsentCompId`'s row at step 6 (a stale 52 and an
  absent 56: Reject 10 and the Logout instead of Reject 1).
- **M-41a**, **M-41b**, **M-41c** step 5a's, 5b's and 5c's refusals at the validate gate's slow path (one mutant per branch;
  where the implementation shares one read between branches, the shared read's mutant names every branch's rows, and the PR
  says so). Each has two arms. Arm 1: the branch's FR-025 test deleted turns its timing (i) rows of
  `Refusal108PrecedenceOwnLogoutOnWire.Precedence_OwnLogoutOnWire` RED (a Reject 4 or 1 appears): W1, W3 to W7 for 5a and 5b, W8 and W9 for 5c.
  Arm 2: every read after the branch's own suspension deleted (the post-consume read and the pre-leaf read, which no
  suspension separates: the consume, a synchronous stamp, then the leaf) turns its timing (ii) rows RED; deleting only the
  post-consume read leaves the pre-leaf read to withhold the Reject. Arm 2 needs a timing (ii) row: in timing (i) the
  window is open at the frame's entry, so the entry read withholds the Reject whatever the later reads do, and deleting
  only the later reads leaves those rows GREEN.
- **M-42** Guard (3)'s site, three arms:
  - its FR-025 test deleted → the timing (i) rows of W2 and W11 to W14 (a Reject 10 appears);
  - every read after its own suspension deleted (the post-consume read and the pre-leaf read, as M-41's arm 2) → the
    timing (ii) rows of W2 and W12;
  - its ending called while the predicate holds (spec D-23 reverted) → the (b3) rows of W2 and W11 to W14, and the (b3)
    instances of `Refusal108OwnLogoutOnWire.OwnLogoutOnWire_NoReject`'s stale-52 sub-case (Disconnected at the frame).
- **M-43a**, **M-43b**, **M-43c** stage 1's refusal with an absent, an empty and an unparseable 52 (E-8's three rows of a
  parseable 122; S-R57 (2): conditions on the tag and the reason the one refusal block computes, (52, 1), (52, 4) and
  (52, 6), not branches of the source), two arms each, the arm's edit excluding that condition from the reads:
  - its FR-025 test deleted → the W10 rows with that 52 (a Reject 1, 4 or 6 appears);
  - every read after its own suspension deleted (the post-consume read and the pre-leaf read, as M-41's arm 2) → W10's
    timing (ii) row at 12 with that 52.
- **M-44** the identity arm's reads after its persist deleted (data-model E-6 step 1b, with step 2's pre-leaf read for a
  CompID and step 3's read before `send_ending_logout_` for a BeginString; no suspension separates them) →
  `Refusal108CloseLogoutInFlight.Identity_CloseLogoutInFlight_Absorbed`'s post-persist instances (wrong 56: a Reject 9 or the identity Logout
  appears; wrong BeginString: Disconnected at the frame, since the Logout leaf writes nothing while the owner is held).
- **M-45** stage 1's FR-025 read hoisted to `on_inbound_active_poss_dup_`'s entry → `Refusal108.OwnLogoutOnWire_Stage1ConformsControls`
  (Arm C's Reject 1 or Arm D's Reject 10 missing, or no Disconnected at the frame).
- **M-46** (class row 13's 1409 half) two arms: the option never reaches the too-low Logout writers (every write in
  quickstart C-6's manifest passes no SessionStatus) → every row of `Refusal108TooLowLogout.SessionStatus1409_OnFixt_TooLowLogouts`;
  the TOML scalar's mapper dropped (the key unknown again) → `Refusal108.SessionStatus1409_TomlKey` and the rows of
  `Refusal108TooLowLogout.SessionStatus1409_OnFixt_TooLowLogouts` (which set the option through the key).
- **M-47** (rows 17 and 19, the veto's reason) two arms: `on_inbound_active_from_admin_failed_` writes a fixed 3 in place of
  the mapped reason → `Refusal108.AdminVeto_ReasonFromError` and `Refusal108.Tc7_InboundRejectVetoed_RejectOfReject`;
  the Reset-mode veto in `on_inbound_active_sequence_reset_` passes a fixed 3 →
  `Refusal108.SequenceResetVeto_DerivedReason_NotApplied`.
- **M-48** (rows 23 and 24b) `on_inbound_active_unsupported_` back to today's answer, Reject 373=3 on every arm →
  `Refusal108.Unsupported_Undefined_Reason11`, `Refusal108.Unsupported_Defined_Bmr380Is3`,
  `Refusal108.Unsupported_Fix41_TextReject` and `Refusal108.DupLogonNoApplication_Reason99`.
- **M-49** (FIXT11's 1409 values) `dictionaries/FIXT11.xml`'s 1409 values 9 and 10 removed and the generated code
  regenerated (a dictionary edit, not a `src/` edit) → `Refusal108.InboundLogon1409Is9_ValidatingFixt_Accepted`.
- **M-50** (row 4, the format slot) the validator's format check reports the base's `wire_field_value_out_of_range` in
  place of `wire_invalid_field_format` → `ValueChecks108.BadFormat_Reason6` and `Refusal108Tc14.Tc14_Validating`'s 14f
  instances.
- **M-51** (row 6) two arms: the identity sub-arm's step 2 (the Reject 9) deleted →
  `Refusal108.Tc2k_CompIdMismatch_Reject9With371_Logout`; with both CompIDs wrong, 371 names 56 →
  `Refusal108.Tc2k_BothWrong_371Is49`.
- **M-52** (FR-013, the arm's claim) two arms: the claim made at step 0a is not handed to `send_ending_logout_` (the new
  parameter ignored, no re-claim), so the identity Logout carries no owed outcome →
  `Refusal108ClaimsMark.IdentityLogout_ClaimsPendingMark` (both instances); the pending receipt not taken with the claim, only at
  the reset point (S-R80 (2): with no receipt at all the cells die in a Debug assert, and an abort is not a RED reading) →
  `Refusal108TerminalCloseInPersist.Identity_TerminalCloseDuringAdvancePersist_WritesNothing/TerminalClose` and
  `Refusal108.Identity_ClaimHoldsReceipt_CloseWaitsForReset` (its hold of the claim's `reset_to`).
- **M-53** (S-R27 on the CompID arm) the CompID arm consumes a 35=4 or a 35=A too (S-R27's exception bypassed) →
  `Refusal108Tc2kNotConsumed.Tc2k_SequenceResetAndLogon_NotConsumed` (its NextNumIn).
- **M-54** (row 4) the validator's has-value test deleted for every type → `ValueChecks108.EmptyValue_EveryType_Reason4`,
  `Refusal108Tc14.Tc14_Validating`'s 14d instances and `Refusal108.EmptyMsgSeqNum_Validating_Reason4_45Is0`.
- **M-55** (row 18, S-R41's record encoding; contract C-8.4) an absent 45, 371 or 373 written by `from_u64(0)` (the
  encoding before S-R41) → `Refusal108InboundRejectRecord.InboundReject_Record_AbsentVsZeroVsNonNumeric`'s absent instance (an absent field reads as a
  received 0).
- **M-56** (S-R56) S-R56's read removed from the identity arm's reads after its persist (`own_logout_on_the_wire_()` kept)
  → `Refusal108TerminalCloseInPersist.Identity_TerminalCloseDuringAdvancePersist_WritesNothing/TerminalClose` (Reject 9
  written after `close()`'s Disconnected); one arm per Phase 12 site (tasks.md T096d), each RED at that site's
  terminal-close instance. Expected survivor (S-R59 (3)): the `disconnected_recorded_()` half of Guard (3)'s read after
  Reject 10's write. What follows that read writes nothing once Disconnected is recorded: the Logout leaf returns on the
  state, its helper records Disconnected only when it is not recorded, and a claim it records is not actionable without a
  numbered Logout.
- **M-20** the shape judged by `inbound_tv_` on FIXT →
  `Refusal108.RejectShape_Fixt_SessionDictionaryWithItsOwnMsgType3_JudgedByTransport` (S-R79 (3)): a session dictionary with a
  MsgType 3 of its own. FIX50SP2 defines none, so `FixppPair_NoRejectOfOwnReject` does not move.
- **Spurious-hit arm**: for every cell that waits on a frame or an ending (identity Logout, wait bound), delete the
  mechanism under test and assert RED; a bounded wait's budget is derived from the competing timeout
  (logout_disconnect_timeout_ms), not chosen.

## 5. Test scope, sanitizers, MSVC and the one full run

- **Targeted** (owner, as 106 and 107): `ctest -L 108` and the binaries of §3, per lane, plus every binary the
  censuses and the re-pins add; tasks.md's targeted-set task records the set and each phase extends it.
- **Sanitizers, targeted only**: `linux-clang-asan` and `linux-clang-ubsan` on that recorded set and the fuzz
  harnesses' corpus runs; `linux-clang-tsan` on the session binaries of that set (the identity wait and the GapFill
  dispatch run on the strand with the liveness loop), the window and identity cells (`IdentityWait_*`, `Identity_*`,
  `OwnLogoutOnWire_*`, `Precedence_OwnLogoutOnWire`) also run by binary with `--gtest_repeat=50` (not ctest's
  `--repeat`, which repeats the whole grouped binary). No `windows-msvc-asan`: the diff has no MSVC-specific path
  (re-derive at the head: `git diff origin/main...HEAD -- src include` read for `_MSC_VER`, `_WIN32` or `<windows.h>`);
  a hit makes the lane necessary.
- **GCC**: `linux-gcc-release` build of the touched targets.
- **MSVC (Tier 2), `-k 0` before the first labelled push**, in the shared sandbox under its lock: `fixpp`,
  `fixpp_capi`, every binary of the recorded targeted set as the last phase extended it, every bench the §6 recipe
  finds, and the codegen targets that regenerate from `dictionaries/FIXT11.xml` (re-derive:
  `git grep -lnE 'FIXT11' -- '*CMakeLists.txt' cmake`).
  A `<windows.h>` macro name (`near`, `far`, `min`, `max`, `small`, `ERROR`, `IN`, `OUT`) is never used as an identifier.
- **One full `ctest` on `linux-clang-debug`** (§XVII.7), last, after the targeted runs are green.
- **Every buildless Tier-1 step** (source audits, `ci-script-pins`, the line-citation gate with `--range` and
  `--shift-audit`, `check-comment-claims.py` on added comments) and the **whole pytest suite** before a labelled push.

## 6. Benchmarks (§VIII.2; D6)

The set is derived, not listed: `grep -nE 'valid|scan_frame|on_inbound' bench/ci-suite.txt`, each row read for its tier-2
column. Known positive: `bench/wire/validator_bench`, `paired` (CI times it on the labelled push, so its local run must
come first); and S-R15's merge-condition benches, `bin/scan_frame_header_bench` and `bin/on_inbound_frame_bench`, both
tier-2 `no`. For every `no` row (those two and `bench/wire/validate_group_bench` among them) this local run is the only
timing evidence. Every row found is run paired base-against-candidate on one machine, A-B-A-B, min-per-tree, both trees
built `linux-clang-release` at equal-length paths (pad the base path), before the first labelled push.
`bench/wire/validate_group_bench` is among them and runs in 108's paired run: it calls `validator.validate()`, whose
`check_fields` D5 changes, and §VIII.2's budget is measured against 108's own merge-base. Report each benchmark's delta
in the PR body, with the replay path's bound (the scan bench's delta times the scan calls per replayed frame, research
D6). A slowdown over +5 % goes to the PR thread for the owner's ratification (S-R15, R-W1-4 form), which is §VIII.2's
recorded approval by someone other than the author.
`bench/ci-suite.txt` is unchanged (no new bench binary).

## 7. Close-out checks

- The B&L delta (plan "B&L and brain") written in the live `spec/behaviors-and-limitations.md` only; every amended
  id grepped in the live file.
- `include/fix/c_api/version.h`'s 1.21 entry, the observers' 1.21 clauses in `session.h`, `tools/capi_freeze.sha256`
  regenerated, `FIXPP_C_ABI_VERSION_MINOR` = 21 (S-R82: W2 took 1.20).
- FR-024: follow-ups F-1 to F-10 filed as labelled issues, folded into existing batches.
- Catalogue: TC-005, TC-010, the 2(i)/2(k) rows; `spec/coverage-index.md`.
- #727 closed by the PR (fix) or by its refuted cell; #612, #684, #694, #734, #738, #745 by the PR. Check
  `closingIssuesReferences` before merging (a closing keyword fires inside a negation).
