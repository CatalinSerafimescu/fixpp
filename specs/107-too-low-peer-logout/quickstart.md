# Quickstart: validating 107

Commands run from the library root of the tree that owns the feature (the main checkout for 107). Build trees per the
parent's build-placement rules; one build or ctest at a time.

## 1. Censuses (before the first code change)

Each is a recipe; record its output in tasks.md, not here.
- **The Logout sites that may see a 35=5 frame:** `git grep -n 'send_ending_logout_(' -- src` and
  `git grep -n 'resend_gap_deadline_(' -- src`; for each, the MsgType and PossDupFlag the frame can have there (research F-6).
- **The armed route's branch (ruling R5, OR-7):** `git grep -n 'on_inbound_ending_response_' -- src`; confirm its
  off-NextNumIn branch is the only place an armed wait's peer Logout off NextNumIn is handled.
- **The cells that pin today's behaviour of a too-low peer Logout:**
  `git grep -n -E 'BelowNextNumIn|TooLow.*Logout|Logout.*TooLow|Qfj750' -- tests bindings`; and, for ruling R5's routes,
  `git grep -n -E 'AtGapDeadline|EndsWait|expect_response|expect_gap_deadline_logout_no_wait' -- tests bindings`; for every hit, read which frame
  is too low (its MsgType) and whether it asserts the store, `from_admin_logouts`, the event or `onLogout`. The table in
  research decision D8 is the floor, not the census.
- **Comments that state the old behaviour:** `git grep -n -E 'fromAdmin is not called|no receipt reset|no reset' -- src/session tests/session`,
  each read for whether it describes this route (they are superseded, research "Supersession").
- **The knob-off arm's admin delivery cell:** `git grep -n -E 'KnobOff|validate_sequence_numbers = false' -- tests/session`;
  find one that feeds an out-of-sequence admin frame with the knob off, else add the control cell of research decision D8.
- **No C reach:** `git grep -n reset_on_logout -- include/fix src/capi bindings` must print nothing, and `CapiApplication`
  in `src/capi/capi_internal.hpp` must not override `fromAdmin`. If either changes, research decision D6 is reopened.
- **The C-reachable edge of research decision D6 (MANDATORY, ruling R4; its outcome decides C-ABI 1.20):** on a C session with
  inbound validation off, feed a too-low Logout that frames
  but fails the dictionary parse (the `UnparseableFrameDisposition.LateSite_*` filler), then call `fixpp_session_close` and
  `fixpp_session_send` and read `fixpp_session_is_established`; compare against the same scene on `b93b8a28` (the reference: no route parses the frame there), with a twin fed a
  parseable Logout as a control that must read the same on the base. "Returns differently" is a different return of
  `fixpp_session_close` or `fixpp_session_send`, or a different `fixpp_session_is_established` reading;
  `fixpp_session_garbled_frame_count` is read beside them as a control (research decision D6). Run it twice: with no ending wait armed, and with the session's own ending wait armed (R5
  adds a parse on that branch, OR-7). *(Widened by ruling R7:)* run it also on LogoutSent (a C session's
  `fixpp_session_close`, the peer's confirming Logout the one that fails the parse) and on LogonSent (a C initiator
  whose Logon the peer refuses with such a Logout), where `fromAdmin`'s parse is new. *(Widened by ruling R9, U-7:)*
  run it also on the 103 mark route (a C session with `logout_disconnect_timeout_ms` above 0 and a clock, the peer's
  too-high Logout the one that fails the parse at receipt). *(Widened by the step 9 audit:)* run it also at the gap
  deadline (rows D8a and D8b: a resend outstanding past its deadline, the peer's too-low and too-high Logout), on the
  immediate acknowledgement of a too-high Logout (row D9: `logout_disconnect_timeout_ms` 0), and with a Logout of
  fixpp's in flight (row D14 (ii): the give-up's; row D15: `fixpp_session_close`'s). *(Gate A round 1, N-3:)* each head
  arm first shows its route was reached and its parse failed (tasks T029's reach witness); an arm that cannot is "not
  reached", never "equal". Equal results on every reached arm keep OR-5 (no bump); a difference makes 107 C-ABI 1.20
  BREAKING-behaviour for that edge, with its `version.h` entry.
- **The closed enumeration's recipe (ruling R7):** `git grep -n '"5"' -- src include`,
  `git grep -n claim_peer_logout_none_ -- src include` and `git grep -n 'enter_ending_write_(' -- src`; map every hit to
  a row of research's enumeration. A hit no row covers is a missed row, reported (research Risk R7), not a scope change.
- **The class's cells:** `git grep -n -E 'LogonSentLogout_|Answered_|NotConnectedLogout|TooHighLogout_|ClaimedBy|H_LogoutResentInSequence|MsgSeqNumZero|PossDupLogout|from_admin_count\("5"\)|from_admin_logouts' -- tests`;
  for every hit, read its row in the enumeration and whether it asserts the store, a `fromAdmin` count, a Reject after
  a Logout, or the mTLS gate's event; research decision D8's class table is the floor.
- **Callback-order cells (ruling R7, row A7):** `git grep -n -E 'CloseExpect|order = \{' -- tests/session`; each cell
  whose `close(graceful)` the peer answers in LogoutSent gains a `fromAdmin` entry after `onLogout`, which fires at
  fixpp's own Active→LogoutSent edge (data-model E-9).
- **Reject-after-Logout cells (ruling R8):** `git grep -n -E 'fromAdmin_rejects|on_logout_from_admin::reject|logout_from_admin' -- tests`;
  for each, read whether fixpp's own Logout was the response (the Reject stays) or the initiator's (the Reject goes).
- **Ruling R9's cells:** `git grep -n -E 'from_admin_count|from_admin_types|from_admin_logouts' -- tests/session/test_103_* tests/session/test_104_*`;
  every cell that sets a too-high Logout's mark and reads a `fromAdmin` count changes by one for the receipt (U-7), and
  research decision D8's re-pins are the floor. For U-11: `git grep -n -E 'validate_sequence_numbers *= *false' -- tests`, and
  for each hit whether it feeds a readable Logout off NextNumIn.
- **No C reach for U-11:** `git grep -n -i validate_sequence -- include/fix src/capi bindings` must print nothing; run
  `git grep -n reset_on_logon -- include/fix/c_api` first, which must print its setter, so the search can report a hit.
- **The size pins (ruling R9: the `Session` layout change):** `git grep -n -E 'sizeof\((fixpp::session::)?Session\b|static_assert\(sizeof' -- include src tests`;
  each pin that covers `Session` or the mark is re-read after the change, and a full `-k 0` build runs before the first
  labelled push.
- **The owed claim reset's consumers (U-8):** `git grep -n 'logout_in_flight_ = true' -- src/session`; every site that
  sets the Logout owner is an ending whose tail must consume or clear the owed reset (research decision D11), or a D11d reset
  is dropped silently; each is mapped to its consumer in tasks.md.
- **U-13's silent endings:** `git grep -n -E 'end_session_silently_\(|record_state_transition_\(fsm_state::Disconnected\)' -- src/session/session.cpp`;
  each site that can run while a mark is pending is a route of plan U-13 (ruled by R10: outside the class, no reset,
  nothing owed), recorded in tasks.md.
- **Prove the census can see a hit:** run the cells grep against `b93b8a28` and confirm it reports
  `LogoutWait105.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitEofAtOnce`.

## 2. RED on the base

Every new cell of research decision D8 is first built and run against `b93b8a28`'s `src/` (the cell file alone added), and its
failing assertion recorded: the store reading for the knob-on cells, `from_admin_logouts` and the event for every cell,
the Reject for the reject cell. A new cell that passes on the base is not a witness: either it is a control (say so) or
its rig does not reach the route.

## 3. Cells, by step

1. The re-pinned 105 cells (research decision D8's table): edited to the new expectations, RED on the base.
2. `session_107_tests`: the new cells, ctest label as the 105 binaries' (re-derive from `tests/session/CMakeLists.txt`).
3. The controls of research decision D8, unmodified.
4. *(Ruling R7:)* the class re-pins and new cells of research decision D8, one cell per enumeration row that changes, and the
   parity cells of SC-002, one per frame class of research decision D9. Each re-pin RED on the base first.
5. *(Ruling R9:)* research decision D8's R9 cells: the mark's receipt (D10, D12), the claim sites with their vetoed twins
   (D11a to D11d, D11f), LogonSent's throw and late parse failure, and the validation-off Logout (E1 and, since ruling R10,
   E2-upper, with E2-lower's control); the two U-7 re-pins edited first, RED on the base.
6. *(Ruling R13:)* the frame classes in LogoutSent and LogonSent (tasks T075a, T075b): the 34 = 0 cells with the knob on
   RED on the base (today's reset), the rest [guard] cells GREEN on the base and RED under M44.
7. *(Gate A round 1:)* ruling R15(1)'s pins in LogoutSent and LogonSent (tasks T075c, RED on the base on `fromAdmin`);
   row F1's LogonReceived cell on the 104 rig (tasks T040); ruling R16's two row-D11e cells (tasks T106). *(Gate A round 2:)* ruling R19's
   sub-arm claim cells (tasks T106a). *(Gate A round 3:)* ruling R20's pairs (tasks T107a): `close(terminal)`,
   `Engine::stop()`, and a silent ending followed by an in-place reconnect, each with an unvetoed and a vetoed mark.
   *(Analyze re-run 4:)* row D8a's vetoed cell with a mark (tasks T106a) and row D11b's escalation cells (tasks T106b).
   *(Gate A loop instance 2, round 1:)* ruling R23's leaf-error pair (tasks T106c), RED on the base on fA. Ruling R24's
   phase-1 pair and vetoed twin (tasks T106d), RED on the base on fA. *(Round 2:)* ruling R25's vetoed twins at D11b
   and D11c (tasks T106d), RED on the base on fA, and `ClaimedByGracefulClose_Resets` pinned as unanswered (tasks T105).
   *(Round 3:)* ruling R26's reading-(ii) twin, the give-up's `toAdmin` throwing while close waits (tasks T106d), RED on
   the base on fA, and `ClaimedByGracefulClose_Resets`'s close grace sized for its real-time witness (tasks T105).
   *(Ruling R27:)* every cell of tasks T105 and T106 to T106d names where its Logout got, or did not get, its number;
   reading (i)'s unvetoed cell now reads no reset, and tasks T106b adds the replay-gate refusal and force-close cells
   and tasks T106c a conditional build-failure cell, each RED on the base on fA only. *(Ruling R28:)* tasks T106b adds
   the late-assignment cell (row D11a's Logout numbered after close's grace ended the wait; the give-up's case is a
   reading, since close's root cancellation ends that leaf's lock wait), RED on the base on fA and R.
   Every RED or
   guard cell states all five observables and ev (tasks, "The O5 pass").

## 4. Mutants (in a scratch copy, never in the PR's worktree)

| Mutant | Cell that must go RED |
|---|---|
| M1: delete the route's reset point | `KnobOn_ResetsAtTheReceipt`, `ArmedAndUnarmed_SameNumbers` |
| M2: delete the route's `fromAdmin` call | `KnobOn_*`, `KnobOff_*`, `FromAdmin*` |
| M3: reset despite a reject (drop the rejected guard) | `FromAdminRejects_RejectAfterTheLogout_NoReset` |
| M4: record Disconnected before `fromAdmin` (route through `send_ending_logout_` unchanged) | `Order_LogoutThenFromAdminThenOnLogoutThenReset` |
| M5: call `fromAdmin` before the Logout's leaf | `SendFromFromAdmin_Refused`, `Order_*` |
| M6: no receipt owner at the entry | `CloseDuringTheReceipt_WaitsForTheReset` (and the Debug assertion) |
| M7: widen the predicate (drop the PossDupFlag or the too-low term) | the FR-006 controls of research decision D8 |
| M8: drop the event | `KnobOn_*`, `KnobOff_*` |
| M9: the deadline site keeps `send_ending_logout_` for the frame | `AtTheGapDeadline_DeadlineLogoutThenReset` |
| M10: reset on a `toAdmin` throw or failed assign (ignore the leaf's error) | `ReplyEndings_ToAdminThrow`, `ReplyEndings_AssignFailure` |
| M11: delete the armed branch's `fromAdmin` call (OR-7) | `LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets`, `Armed_TooLow_*`, `ArmedAndUnarmed_SameNumbers` |
| M12 *(re-aimed by ruling R7, which gives a too-high Logout `fromAdmin`)*: drop the PossDup-below-NextNumIn exclusion at the deadline site | `Deadline107.PossDupBelow_ResetsNoFromAdmin` |
| M13: the deadline site keeps `send_ending_logout_` for a too-high Logout (OR-6) | `LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce`, `AboveAtTheGapDeadline_*` |
| M14: drop the 43=Y term on the armed branch | `LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait` |
| M15: reset on the armed branch despite a reject | `Armed107.TooLow_FromAdminRejects_NoReject_NoReset` (renamed by ruling R8 from `TooLowPeerLogout107.Armed_TooLow_FromAdminRejects_NoReset`) |
| M16: route the deadline site's PossDup Logout to the sub-arm (drop its 43=Y term) | `LogoutWait105.PeerPossDupLogoutNoOrigSendingTimeAtGapDeadline_DeadlineLogoutNoWait` |
| M17: drop the armed branch's "MsgSeqNum(34) not 0" term | `LogoutWait105Direct.PeerLogoutMsgSeqNumZero_DuringWait_EndsWaitNoAdvance` |
| M18 *(R7)*: drop `fromAdmin` from LogoutSent | `LogoutSent107.FromAdminOnce_ThenDisconnected_ThenReset`, the A7 parity cell |
| M19 *(R7)*: run arm S's branch only under `reset_on_logout` (today's gate) | `LogonSent107.KnobOff_FromAdminOnce_NoReset`, `ResetOnLogout104.LogonSentLogout_RolOff_MtlsUnauthorised_Unchanged` (re-pinned) |
| M20 *(R7)*: drop `fromAdmin` from the too-high Logout's immediate acknowledgement | `TooHighLogout107.ImmediateAck_FromAdminAfterReply` |
| M21 *(R7)*: drop the reset at a claim of a pending mark (each claim site in turn) | `TooHighLogout107.ClaimedByLaterEnding_Resets`, `TooHighLogout107.ClaimedByGracefulClose_Resets`, `TooHighLogout107.ClaimedByGiveUp_Resets`; at close(graceful)'s site also `TooHighLogout107.ClaimedByGracefulClose_InTheGiveUpWindow_ResetAfterTheGiveUpsLogout` *(proposed)* (reading (i)'s unvetoed cell resets nothing since R27; M51 arm (e) kills it) |
| M22 *(R7)*: reset at a terminal close, an engine stop or the transport's end while a mark is pending | at `close(terminal)`, which the transport's end reaches through the read pump's `close(terminal)`: `ResetOnLogout104.TooHighLogout_ClaimedByClose_NoReset`, `TooHighLogout107.TerminalCloseWhilePending_NoOwedResetLater`, `TooHighLogout107.TerminalCloseWhilePending_Unvetoed_NothingWritten_ThenInSequenceLogoutResets` and `TooHighLogout107.TerminalCloseWhilePending_Vetoed_NothingWritten_ThenInSequenceLogoutResets`; at `note_engine_stop_`: `TooHighLogout107.EngineStopWhilePending_Unvetoed_NothingWritten` and `TooHighLogout107.EngineStopWhilePending_Vetoed_NothingWritten` (R reset) *(ruling R38 (4); tasks T116)* |
| M23 *(R7, P-1)*: keep the armed route's reset for a MsgSeqNum(34) of 0 | `Armed107.MsgSeqNumZero_KnobOn_NoReset_NoEvent` |
| M24 *(R7, P-3)*: give the Arm-D Logout `fromAdmin`, or drop its reset | `ArmD107.KnobOn_RejectLogoutThenReset_NoFromAdmin`, `ArmD107.AboveNextNumIn_ResendOutstanding_RejectLogoutReset_NoFromAdmin` *(proposed)* |
| M25 *(R8)*: write the best-effort Reject on the armed in-sequence route | `Armed107.AtNextNumIn_FromAdminRejects_NoReject_NoReset` |
| M26 *(R8)*: write the Reject in LogoutSent | `LogoutSent107.FromAdminRejects_NoReject_NoReset` |
| M27 *(R8)*: key the Reject suppression on the armed wait only (not the give-up's or close's Logout in flight) | `GiveUp107.InSequenceLogout_FromAdminRejects_NoReject`, `CloseInFlight107.InSequenceLogout_FromAdminRejects_NoReject`, `CloseInFlight107.TooLowLogout_FromAdminRejects_NoReject`, `TooHighLogout107.ImmediateAck_LogoutInFlight_FromAdminRejects_NoReject`, `TooLowPeerLogout107.LogonReceived_PhaseOneInFlight_TooLowLogout_FromAdminRejects_NoReject` *(ruling R38 (4))* |
| M28 *(R8)*: suppress the Reject where fixpp's Logout is the response | `TooLowPeerLogout107.FromAdminRejects_RejectAfterTheLogout_NoReset`, `TooHighLogout107.ImmediateAck_FromAdminRejects_RejectAfterReply_NoReset` |
| M29 *(R9, U-7)*: call the mark route's `fromAdmin` before the mark is set | `TooHighLogout107.Mark_SendFromFromAdmin_Refused` |
| M30 *(R9, U-7)*: spawn the bound before `fromAdmin` | `TooHighLogout107.Mark_FromAdminThrows_AppCallbackThrew_NothingWritten` |
| M31 *(R9, U-7)*: call `fromAdmin` outside the mark-setting branch | `TooHighLogout107.SecondWhilePending_NoSecondFromAdmin` |
| M32 *(R9, U-7)*: call `fromAdmin` again at the bound's acknowledgement | `TooHighLogoutState103.H_LogoutResentInSequence_OneAckFromAdminTwice` (re-pinned), `TooHighLogout107.Mark_FromAdminAtReceipt_BeforeResendRequest` |
| M33 *(R9, U-8; ruling R23 (2), superseding R22's re-aim)*: keep the owed reset across the transport reinstall | none, by construction: every flag-setting ending reaches a consumer that acts on an actionable record and clears one that is not, before the reinstall (data-model E-13's keying, ruling R27), so the reinstall's clear is defensive; tasks T022's owed-reset table is the witness (D11d's hand-off first), and a path it finds unconsumed gets a cell (tasks T121) |
| M34 *(R9, U-8, I-3)*: ignore the mark's veto at a claim (each site in turn) | the `TooHighLogout107.Claimed*_Vetoed_*` and `BoundClaimRefused_Vetoed_*` cells whose claiming Logout gets its number (*(R27; accepted by ruling R28 (5))* not those where none does, such as T106b's reading (i) and the `…_ToAdminThrows_…` twins: there the record is cleared unacted and the veto cannot change the outcome), `TooHighLogout107.Mark_FromAdminRejects_RejectAfterAck_NoReset` |
| M35 *(R9, U-8)*: no receipt marker at `send_ending_logout_`'s owed reset | `TooHighLogout107.ClaimedByLaterEnding_CloseWaitsForTheOwedReset` (a debug-abort witness, R37 (2)); *(R37 (4))* `TooHighLogout107.ClaimedByLaterEnding_CloseEscalatedDuringItsFlush_WriterUnnumbered_AssignedLater_Resets` and `TooHighLogout107.ClaimedByLaterEnding_CloseEscalatedInItsPollJoin_WriterUnnumbered_AssignedLater_Resets`, with the late-assignment cell (tasks T123) |
| M36 *(R9, U-11)*: keep the knob-off arm's delivery for a Logout (the session stays) | `ValidationOff107.OutOfSequenceLogout_KnobOn_EndsAndResets`, `ValidationOff107.OutOfSequenceLogout_KnobOff_EndsNumbersKept` |
| M37 *(R9, U-11)*: advance NextNumIn on the validation-off Logout, or write the too-low Text | `ValidationOff107.OutOfSequenceLogout_KnobOn_EndsAndResets` |
| M38 *(R9, U-11; re-aimed by ruling R10)*: route a PossDup Logout **below** NextNumIn with validation off to the sub-arm | `ValidationOff107.PossDupLogoutBelow_Ignored_StaysActive` (renamed from `ValidationOff107.PossDupLogout_Ignored_StaysActive` by R10's split) |
| M39 *(R9, U-9)*: write a Reject in LogonSent | `LogonSent107.FromAdminRejects_NoReject_NoReset` |
| M40 *(US2's reply)*: the sub-arm writes `acknowledge_peer_logout_`'s plain reply in place of the too-low Logout | `TooLowPeerLogout107.Reply_OneTooLowLogoutNoPlainReplyNo1409` *(proposed)*, the re-pinned 105 T143b cells, `Capi105Wait.PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce` |
| M41 *(R10, U-14)*: keep the PossDup arm's ignore for a Logout above NextNumIn with validation off | `ValidationOff107.PossDupLogoutAbove_EndsAndResets` *(proposed)* |
| M42 *(R10, U-13; ruling R23 (3))*: keep the owed claim reset across another frame's silent ending | a cell scened on a set flag (an acknowledging claim, a silent ending that tasks T023 finds can run before its consumer, an in-place reconnect, a connection-2 consumer of the flag), else none by construction (tasks T124); `TooHighLogout107.SilentEndingWhilePending_NoOwedResetLater` *(proposed)* sets no flag and is not its cell |
| M43 *(R11)*: route a stage-1-refused 43=Y Logout above NextNumIn with validation off to the sub-arm, in two arms: (a) stage 1 moved after the PossDup arm; (b) stage 1 bypassed for every 35=5 frame | `ValidationOff107.PossDupLogoutAbove_NoOrigSendingTime_RejectStaysActive` and `ValidationOff107.PossDupLogoutAbove_LateOrigSendingTime_RejectLogoutReset_NoFromAdmin` under each arm; under arm (b) also `Outside107.PossDupLogoutAtNextNumIn_NoOrigSendingTime_RejectConsumedStaysActive` *(proposed)* and `Outside107.PossDupLogoutBelow_NoOrigSendingTime_RejectStaysActive` *(proposed)* and `Outside107.PossDupLogoutAbove_ResendOutstanding_NoOrigSendingTime_RejectStaysActive` *(proposed)*, at least: arm (b) reaches stage 1's other Logout cells too |
| M44 *(R13)*: skip the frame classification in the Logout arms of LogoutSent and LogonSent, in two arms: (a) LogoutSent; (b) LogonSent's arm S | arm (a): `LogoutSent107.MsgSeqNumZero_WaitEnds_NoFromAdmin_NoReset` *(proposed)*, `LogoutSent107.PossDupBelowNextNumIn_WaitEnds_NoFromAdmin_Reset` *(proposed)*; arm (b): `LogonSent107.KnobOn_MsgSeqNumZero_NoFromAdmin_NoReset`, `LogonSent107.KnobOff_MsgSeqNumZero_NoFromAdmin_NoReset`, `LogonSent107.KnobOn_PossDupBelowNextNumIn_NoFromAdmin_Reset`, `LogonSent107.KnobOff_PossDupBelowNextNumIn_NoFromAdmin_NoReset` (all *(proposed)*) |
| M45 *(R15(1))*: the cold arms read OrigSendingTime(122) and treat a 43=Y Logout at or above NextNumIn with a missing, unparseable or late 122 as stage-1-refused (no `fromAdmin`), in two arms: (a) LogoutSent; (b) LogonSent's arm S | arm (a): `LogoutSent107.PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_Reset`; arm (b): `LogonSent107.KnobOn_PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_Reset`, `LogonSent107.KnobOff_PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_NoReset` (all *(proposed)*) |
| M46 *(row F1)*: the sub-arm admits Active only, so a too-low Logout in LogonReceived keeps `send_ending_logout_` | `TooLowPeerLogout107.LogonReceived_TooLowLogout_FromAdminOnce_Resets` *(proposed)* |
| M47 *(R16, row D11e)*, two arms: (a) the in-sequence Logout's claim ignores the mark's veto; (b) the cap of one Reject per MsgSeqNum removed | arm (a): `TooHighLogout107.ClaimedByInSequenceLogout_Vetoed_SecondDeliveryAccepts_OneRejectNoReset`; arm (b): `TooHighLogout107.ClaimedByInSequenceLogout_Vetoed_SecondDeliveryRejects_OneRejectNoReset` (both *(proposed)*) |
| M48 *(row F1's event; Gate A round 2, F-2)*: the sub-arm emits the event outside Active | `TooLowPeerLogout107.LogonReceived_TooLowLogout_FromAdminOnce_Resets` *(proposed)* (ev 1) |
| M49 *(R19)*, two arms: (a) the receipt sub-arm's claim ignores the mark's veto; (b) the sub-arm delivers `fromAdmin` to a too-high Logout at the gap deadline while a mark is pending | arm (a): `TooHighLogout107.ClaimedByTooLowLogout_Vetoed_RejectAfterItsLogout_NoReset`, `TooHighLogout107.AtTheGapDeadline_ClaimsPendingMark_Vetoed_RejectAfterTheDeadlineLogout_NoReset` and `TooHighLogout107.AtTheGapDeadline_TooLowLogout_ClaimsPendingMark_Vetoed_RejectAfterTheDeadlineLogout_NoReset` (R reset, Rj 0); arm (b): `TooHighLogout107.AtTheGapDeadline_ClaimsPendingMark_NoSecondFromAdmin_Resets` (fA 2) (all *(proposed)*) |
| M50 *(R20)*, two arms: (a) the claims at `close(terminal)` and in `note_engine_stop_` read the veto and write its Reject; (b) `claim_peer_logout_none_` reports the veto without having moved a pending mark | arm (a): `TooHighLogout107.TerminalCloseWhilePending_Vetoed_NothingWritten_ThenInSequenceLogoutResets` and `TooHighLogout107.EngineStopWhilePending_Vetoed_NothingWritten` (Rj 1); arm (b): `TooHighLogout107.SilentEndingWhilePending_Vetoed_ReconnectInPlace_InSequenceLogoutResets` (connection 2: R kept, Rj 1) (all *(proposed)*) |
| M51 *(R23; arms (c) and (d) R24; arm (d)'s widenings R25 and R26; every arm re-keyed, arm (e) replaced and arm (f) added by R27; arm (g) R28)*: (a) `inbound_logout_leaf_` makes the record actionable before its assignment point (before `toAdmin`); (b) `send_ending_logout_`'s leaf-error exit leaves the record set (*(R27)* retired, no cell by construction: the head already leaves the not-actionable record to the next consumer; tasks T122d); (c) `run_logout_phase1` makes the record actionable before its assignment point (before `toAdmin`); (d) a vetoed claim writes its Reject at the writer's error exit, keyed on its own claim's veto and not on an actionable `reject` (`send_ending_logout_`'s leaf-error exit, `close(graceful)`'s body after phase 1's `toAdmin` throw, *(R26)* `close(graceful)`'s body after its poll-join on a give-up's Logout whose `toAdmin` threw, the give-up's tail after its leaf's error); (e) *(R27)* a consumer acts on a record that never became actionable (`close(graceful)`'s body, the give-up's tail, `send_ending_logout_`'s tail); (f) *(R25's arm (e))* `close(graceful)`'s body skips the owed reset on any phase-1 error; (g) *(R28 (3); widened by R30 (1))* `close(graceful)`'s body clears an in-flight record before its writer resolves: its poll-join's grace arm won with the writer still short of its assignment, or no poll-join at phase 1's owner-test return after `closing` | arm (a): `TooHighLogout107.ClaimedByLaterEnding_ToAdminThrows_NoReset_CloseAfterNoReset` (R reset at `close()`'s return) and `TooHighLogout107.ClaimedByGiveUp_ToAdminThrows_NoReset_CloseAfterNoReset` (R reset after the loop's exit), and tasks T106d's `TooHighLogout107.BoundClaimRefused_GiveUpInFlight_ToAdminThrows_NoReset` and `…_AssignFails_NoReset` (R reset after the loop's exit) and `…_Vetoed_ToAdminThrows_NoReject_NoReset` (Rj 1); arm (c): `TooHighLogout107.ClaimedByGracefulClose_ToAdminThrows_NoReset` and `TooHighLogout107.ClaimedByGracefulClose_AssignFails_NoReset` (R reset at `close()`'s return); arm (d): `TooHighLogout107.ClaimedByLaterEnding_Vetoed_ToAdminThrows_NoReject_NoReset`, `TooHighLogout107.ClaimedByGracefulClose_Vetoed_ToAdminThrows_NoReject_NoReset`, `TooHighLogout107.ClaimedByGiveUp_Vetoed_ToAdminThrows_NoReject_NoReset_CloseAfterNoReset` and *(R26)* `TooHighLogout107.ClaimedByGracefulClose_InTheGiveUpWindow_Vetoed_GiveUpToAdminThrows_NoReject_NoReset` (Rj 1); arm (e), site by site as tasks T122d lists them: at close's body `TooHighLogout107.ClaimedByGracefulClose_EscalatedDuringItsFlush_NothingWritten_NoReset`, `TooHighLogout107.ClaimedByGracefulClose_HeldAtTheReplayGate_GraceRunsOut_NoReset`, `TooHighLogout107.ClaimedByGracefulClose_ToAdminThrows_NoReset`, `TooHighLogout107.ClaimedByGracefulClose_AssignFails_NoReset` and `TooHighLogout107.ClaimedByLaterEnding_ToAdminThrows_NoReset_CloseAfterNoReset` (R reset at `close()`'s return); at the give-up's tail, the consumer tasks T022 places on every exit of the give-up's write half, `TooHighLogout107.ClaimedByGiveUp_ToAdminThrows_NoReset_CloseAfterNoReset`, `TooHighLogout107.BoundClaimRefused_GiveUpInFlight_ToAdminThrows_NoReset` and `…_AssignFails_NoReset` (R reset after the loop's exit), and *(R28 (3))* `TooHighLogout107.ClaimedByGracefulClose_InTheGiveUpWindow_GraceRunsOut_NoReset` (R reset at `close()`'s return); at `send_ending_logout_`'s tail `TooHighLogout107.ClaimedByLaterEnding_LogoutDoesNotFit_NoReset` (R reset at the ending; conditional, tasks T106c: if it is a reading, this arm site is uncelled); arm (f): `TooHighLogout107.ClaimedByGracefulClose_Resets`, unanswered with phase 1's deadline ending the wait (R kept; *(R26)* a kill only with the cell's real-time witness met); arm (g): `TooHighLogout107.ClaimedByLaterEnding_CloseGraceEndsTheWait_AssignedLater_Resets` on row D11a (R unchanged at `close()`'s return, or `close()` not returning within the pump's budget; tasks T106b); *(R37 (4))* `TooHighLogout107.ClaimedByLaterEnding_CloseEscalatedDuringItsFlush_WriterUnnumbered_AssignedLater_Resets` and `TooHighLogout107.ClaimedByLaterEnding_CloseEscalatedInItsPollJoin_WriterUnnumbered_AssignedLater_Resets`; *(R30 (1))* and tasks T106b's phase-1 owner-test cell `TooHighLogout107.ClaimedByGracefulClose_PeerLogoutTakesTheOwnerInTheGateWait_PollJoined`; the give-up's writer has no arm (g) cell, since close's root cancellation ends its leaf's lock wait (tasks T022); if the D11a cell is a reading, arm (g) is uncelled (all *(proposed)* but arm (f)'s) |
| M52 *(R34 (1); ruling R35 (3))*: the D8b clause of `on_inbound_active_out_of_sequence_` regains `&& hdr.poss_dup_flag != "Y"`, so a PossDup Logout above NextNumIn with a valid OrigSendingTime(122) at the gap deadline misses the sub-arm | `Deadline107.PossDupAbove_ValidOrigSendingTime_FromAdminResets` (tasks T094a) |

Before believing a mutant's GREEN, check the binary is fresh (`strings` on a literal the mutant changed, or a rebuilt
timestamp).

## 5. Test scope, sanitizers and the one full run

Owner scope (as 106): targeted runs by label or binary on each lane, plus ONE full `ctest` on `linux-clang-debug`.
- Targeted: `session_107_tests`, `session_105_tests`, `session_105_seam_tests`, `session_104_tests`, `session_103_tests`,
  `session_537_gap_deadline`, `capi_recovery_liveness`, `interop_thorny_recovery_us2_tests`,
  `session_inbound_poss_dup_tolerance`, `session_unparseable_frame_disposition`; since ruling R9
  `session_validation_compat_toggles` and `session_099_routing_tests` (the entry that compiles
  `test_099_dispatch_sites.cpp`); and the entries that hold research decision D8's other controls:
  `session_admin_emit_toadmin_coverage`, `session_563_564_callback_send`, `application_lifecycle_019` (binary
  `application_lifecycle_019_test`) and `capi_inbound_frame_dispositions` (binary
  `capi_inbound_frame_dispositions_test`, which compiles the `CapiC7Witness` cells of
  `tests/capi/inbound_frame_dispositions_c7_witness_test.cpp`); `session_101_tests` (the row-B2 control
  `OneMsgType101.W101_32_NonFixt_5ThenD_Reject14_NotLoggedOut`); and the allocation reading's own entry (tasks T163a,
  `alloc_guard_107_receipt` *(proposed)*; the binary is built on Linux only and its count is compiled out under ASan,
  TSan and MSan, so it reads on the Linux lanes without those sanitizers); in a Linux Release tree, the per-message regression
  guard (tasks T163b): `alloc_guard_aligned_new_positive_control_mallocnesia` first, then
  `alloc_guard_544_wa_active_heartbeat_mallocnesia` and `alloc_guard_544_wb_active_app_message_mallocnesia`; and in the
  same tree ruling R18's route witness (tasks T163c): its tail-planted known positive first, then its D1, D5 and D11a
  cells *(proposed names)*.
  Re-derive each name from the CMake files at tasks time;
  plus every entry whose test sources the branch touches.
- ASan, UBSan, TSan: the same targeted binaries.
- The whole pytest suite (the C ABI binding is unchanged; this proves it).
- MSVC: the new test target and the touched ones built with `-k 0` before the first labelled push.

## 6. Benchmarks

None owed: the route is an ending path, run once per connection at most, not the send or parse hot path (plan,
Constitution Check, VIII).

## 7. Close-out checks

- `python3 tools/check_line_citations.py --range origin/main..HEAD` clean.
- `.claude/scripts/check-comment-claims.py --root <tree> --base origin/main` (parent repository's script) on the added
  comments.
- The B&L delta of research decision D7 applied to the LIVE file; `B&L delta` recorded for Gate B.
- `closingIssuesReferences` on the PR lists fixpp#719 only.
