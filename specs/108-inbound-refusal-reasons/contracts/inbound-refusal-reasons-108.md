# Contract: 108 — what a peer, an application, an operator and a caller observe

Every clause names the FR it serves; the cells that witness it are in C-9. "N" is NextNumIn when the frame arrives;
"at the expected number" means the frame's MsgSeqNum(34) equals N. "Consumed" means NextNumIn becomes N + 1 and is
persisted (`consume_rejected_seqnum_`, fixpp#423; not for 35=A or 35=4). Decisions D1–D19 are
[research.md](../research.md)'s; entities E-1–E-15 are [data-model.md](../data-model.md)'s.

## C-1. The Reject's shape (FR-005, FR-006, FR-007; S-R10; D1)

C-1.1. Every session Reject fixpp writes carries RefSeqNum(45). The judging table is the one the receiving session's
validate gate uses for MsgType 3: on FIXT the transport route's, else the session dictionary's; a table that does
not define MsgType 3 keeps today's shape (371, 372, 373). Otherwise the Reject carries RefTagID(371) only when it
names a tag and that table declares 371 on MsgType 3; RefMsgType(372) only when the rejected frame's MsgType is
non-empty and the dictionary declares 372 on MsgType 3; SessionRejectReason(373) only when the dictionary declares
373 on MsgType 3 and its enumeration defines the reason.

C-1.2. Text(58): the site's text where the site has one; else the reason's QuickFIX literal; else, where 373 was
dropped and the reason has no literal, "Other" (reason 99, spec D-10). Where 371 was dropped and the Reject names a
tag, the Text is "<text> (<tag>)".

C-1.3. On the stock dictionaries: FIX.4.0 and FIX.4.1 — 45 and 58 only; FIX.4.2 — 373 for reasons 0 to 11, none
above (13, 14, 99 travel in Text); FIX.4.3 — 373 for 0 to 17, 99 in Text; FIX.4.4 and FIXT.1.1 — every reason fixpp
writes.

C-1.4. No Reject carries 373=3 unless a site names 3 (UndefinedTag); after this feature none does (SC-005).

C-1.5. The establishment Rejects (rows 30, 32–34, 38) take the same shape (disclosed; their routing is unchanged).

C-1.6. The shaped Reject is written by a session-internal encoder (research D1). The public `build_reject` and
`build_reject_with_text` keep their output byte for byte for every input (373 still written on every call).

## C-2. Value checks (FR-001 to FR-004; S-R6, S-R11; D-7, D-8; D5, D6)

C-2.1. **Validating session.** Each field, in wire order, is tested for: has-value (empty → 373=4, 371 = the tag,
Text "Tag specified without a value"), format (for Int, SeqNum, NumInGroup, Length, DayOfMonth, Char, Float and its
decimal kinds, Boolean: not conformant → 373=6, Text "Incorrect data format for value"), enumeration (outside → 373=5),
membership (not in the message → 2, undefined → 0). The first field with a fault decides. Consumed at the expected
number; the frame is not delivered.

C-2.2. **Session without a validator** (the default), Active and LogonReceived: a frame carrying a field with an
empty value, other than 8, 9, 10 and 34, draws C-2.1's 373=4 Reject naming the first such field in wire order (an
empty MsgType(35) included: 371=35 and no 372, S-R17),
consumed at the expected number, not processed (no `fromAdmin`, no `fromApp`, no admin action). Format and
enumeration are not checked (only the empty value changes). A Logout (35=5) is exempt (S-R4).

C-2.3. **Order** (FR-012): the garble and fault tests, BeginString (C-4.1), C-2.1/C-2.2, SendingTime (Guard (3)),
CompID (C-4.2), 105's ending-response test, the sequence checks. A frame with several faults draws the first.

C-2.4. **Edges.** An empty value in 8, 9 or 10: the framer's, never 4. An empty MsgType(35) as the third field is not garbled
(S-R17): a validating session answers Reject 373=11, no 371 (TC 2(q), as today); a session without a validator answers
C-2.2's Reject 4 with 371=35, consumed at the expected number. A Length/Data pair the
header scan faults on: 092's 373=5, 371 = the Length (row 2); a pair read without a fault: 4 like any field (D-7).
An empty MsgSeqNum on a validating session: 4, 371=34, 45=0, nothing consumed (disclosed); without a validator: row
8's silent ending (F-1). Decimal precision loss: 6, as today.

## C-3. Admin vetoes and the inbound Reject (FR-005, FR-008, FR-009, FR-014, FR-015; S-R1, S-R3, S-R4; D2–D4, D9)

C-3.1. A Reject answering a `fromAdmin` veto carries `wire_error_to_session_reject_reason(error)` (99 for an error
the map does not name), no 371, and C-1.2's Text. It applies to the veto of 0, 1, 2, 3, the Reset-mode
SequenceReset, the GapFill, the Logout vetoes and 107's owed-claim Rejects (the reason of the veto that set the
mark). Which Rejects are written and when stays 107's.

C-3.2. An in-sequence inbound Reject (35=3) in Active that passes its checks: one log record (45, 371, 372, 373, 58)
written before `fromAdmin`, then `fromAdmin` once, consumed, nothing written, the session Active. A veto: a Reject with 45 = the inbound
Reject's MsgSeqNum, 372=3, C-3.1's reason; still consumed; the session Active. A throw: terminal close
(`app_callback_threw`). No Application, or LogonReceived: the record and the advance only.

C-3.3. An inbound Reject is validated (validating sessions), SendingTime-checked (Guard (3)) and CompID-checked
(C-4.2); one that fails is answered by that check and does not reach `fromAdmin`. A Logout keeps its SendingTime and
validation exemptions (F-5).

C-3.4. GapFill (123=Y) at the expected number, sequence validation on: `fromAdmin` once before NewSeqNo(36) is
applied. Accepted: as today. Vetoed: C-3.1's Reject with 372=4; NewSeqNo not applied; NextNumIn = the GapFill's
MsgSeqNum + 1, persisted (a departure from C++, which leaves it at the GapFill's number; recorded); the resend state
unchanged; the session Active.

C-3.5. A vetoed Reset-mode SequenceReset: the reset not applied, NextNumIn not consumed (as today), C-3.1's reason.

C-3.6. At most one Reject answers any inbound frame; fixpp never answers its own write. Two engines whose applications
both veto every inbound Reject exchange one Reject per frame with no bound but an external one (non-amplifying;
QuickFIX does the same); disclosed.

C-3.7. **No Reject after fixpp's own Logout** (FR-025; S-R18; data-model E-15). While fixpp's own Logout is on the
wire or about to be (an ending wait armed from Active, LogoutSent, or a Logout of fixpp's being written, `close()`'s
included), no IN row of this feature writes a Reject or a BusinessMessageReject; the refusal's other effects stand
(the frame is not processed; a number consumed at the expected number stays consumed). 107's owed-claim Rejects keep
107's routing; row 3's two-MsgType Rejects, which share the validate gate's path, are suppressed too; the CONFORMS
rows 2, 20 and 22 are unchanged (follow-up F-7).

## C-4. Identity (FR-010, FR-011, FR-013; S-R8; D-2, D-3; D8)

C-4.1. **BeginString** differs from the session's, in Active: a Logout whose Text names the received and the
expected BeginString, no Reject, NextNumIn advanced by one whatever the frame's MsgSeqNum (persisted), then the
ending wait (B-105-2's bound), then the disconnect. For a frame that is itself a Logout, fixpp's Logout is its reply
Logout: no wait, the disconnect at once (S-R19). The frame is not processed: a Logout among them (no `fromAdmin`, no
reset; a departure from C++ and J, recorded).

C-4.2. **CompID** mismatch, Active, `check_comp_id` on, any MsgType (35=3 and 35=5 included): Reject 373=9, 371 = 49
(or 56; 49 when both), 372, Text "CompID problem", consumed at the expected number; then a Logout whose Text names
the field and the received value; the wait; the disconnect. For a 35=5 frame the Logout is the reply Logout, with no
wait (S-R19; a departure from QuickFIX C++, which waits after a wrong-CompID Logout, recorded). The frame is not
processed. `check_comp_id` off: as
today.

C-4.3. Both Logouts are endings of fixpp's in 107's sense. The identity arm claims a pending too-high mark at its
entry, before its first suspension (spec D-14), so 103's bound cannot acknowledge between the arm's advance and its
writes; under `reset_on_logout` the arm holds the pending receipt from that claim, so a `close()` begun meanwhile
waits for the reset (B-104-2); the identity Logout carries the claim's owed outcome (its reset under the knob unless vetoed, its owed Reject
with the stored reason, after the Logout as 107 routes it; spec D-16) once it has its MsgSeqNum. While fixpp's own
Logout is on the wire or about to be (C-3.7's predicate, `close()`'s phase-1 Logout included), a frame failing an
identity check is absorbed: NextNumIn kept, no Reject, no Logout, the wait goes on. The arm re-reads the predicate
after every suspension, before its Reject and before its Logout, and writes nothing further once it holds. The wait
ends at a peer Logout that passes the identity checks, or at the bound. A Logout that cannot be built or written: the
session still ends Disconnected.

C-4.4. LogonReceived keeps today's silent ending (FR-010 and FR-011 are Active rows).

## C-5. Unsupported MsgType (FR-007; D10)

C-5.1. Active, no Application, an application MsgType: undefined in the judging dictionary → Reject 373=11, no 371;
defined → BusinessMessageReject 35=j, 45, 372, 380=3 on FIX.4.2 and above (FIXT.1.1 included); below FIX.4.2 a
Reject with Text "Unsupported message type" (C-1). Consumed, persisted, as today.

C-5.2. 35=A in Active with no Application (row 24b, IN): a session Reject with reason 99 (spec D-12) in C-1's shape:
373=99 on FIX.4.4 and FIXT.1.1; on FIX.4.2 and FIX.4.3 no 373 and Text "Other". With an Application (row 24a, OUT):
delivered to `fromApp`, as today (F-3).

## C-6. PossDup stage 1 (FR-016, FR-017; spec D-11; D11)

C-6.1. OrigSendingTime(122): absent → 1; empty → 4; present but unparseable → 6 (was 1); 371=122.
C-6.2. 122 parses and SendingTime(52) does not: absent → 1, empty → 4, unparseable or out of range → 6; 371=52.
Consumed at the expected number; the frame is not processed; for a Logout no reply, no `fromAdmin`, no reset; the
session stays Active.
C-6.3. 122 later than 52: Reject 10, then the Logout (as today, CONFORMS).

## C-7. SessionStatus(1409) (FR-018, FR-019; S-R5; D12)

C-7.1. Off (the default): every Logout is byte-identical to today's.
C-7.2. On, FIXT.1.1: every too-low Logout fixpp writes carries 1409=9 next to its Text: Arm B's, the gap-deadline
and AwaitingResend routes', 107's reply, and B-104-6's too-low Logon Logout. 1409=10 is never sent.
C-7.3. On, any other BeginString: no 1409.
C-7.4. Surfaces: C++ `SessionConfig` and the TOML session key; no C setter and no Python (a C session runs with it
off).
C-7.5. `dictionaries/FIXT11.xml` defines 1409 values 9 and 10; an inbound 1409=9 or 10 passes a validating FIXT
session's enumeration.

## C-8. Open, C ABI, records (FR-020, FR-021, FR-023; D13–D15)

C-8.1. `Session::open()` with no effective clock returns `clock_not_set` before any observable change; a later
`open()` on the same handle, once configured, may succeed.
C-8.2. C-ABI 1.20, BREAKING, behaviour only: the observers `fixpp_session_is_established`, `fixpp_session_close`,
`fixpp_session_send`, `fixpp_session_register_callback` and `fixpp_session_register_send_callback` each gain a 1.20
clause; no symbol, signature, type, constant or `fixpp_error_t` is added.
C-8.3. #727: the acceptor's validate-first Reject is numbered from the store's next outbound number, if the RED cell
reproduces (else no change).
C-8.4. The inbound Reject's record goes through the session logger at every occurrence (D-9), its format string
registered.

## C-9. The class table with its cells

New cells live in `tests/session/test_108_inbound_refusal_reasons.cpp` (suite prefix `Refusal108`) or
`tests/wire/test_108_validator_value_checks.cpp` (suite `ValueChecks108`). Every cell carries its **kind** and its
**base reading** at `43b56978` (read, not run; quickstart §2 runs them):
- **RED-first**: fails on the base for its row's reason; GREEN on the branch; RED again under its mutant (quickstart §4).
- **pin**: passes on the base and must keep passing with assertions unmodified (FR-022), existing or new.
- **control**: passes on the base; its teeth are the named mutant, not the base.
The cells that pin today's behaviour of an IN row and must move are found by quickstart §1's recipes.

| # | Disposition | Cell | Kind (base reading) |
|---|---|---|---|
| 1 | CONFORMS | `CapiC7Witness.Row2_A35NotThirdFrameInActiveIsDisregarded` (`tests/capi/inbound_frame_dispositions_c7_witness_test.cpp`) | pin |
| 1a | CONFORMS (invariant) | none: a session whose `open()` refused never reaches Active | — |
| 1b | CONFORMS | `TooHighLogoutState103.Acking_InSequenceFrameDrained_NextNumInUnchanged` (`tests/session/test_103_too_high_logout_state.cpp`) | pin |
| 2 | CONFORMS | `CapiEstablishedMalformedFrame.D5_MismatchAfter34_RejectedAndConsumed` (`tests/capi/length_data_logon_refusal_test.cpp`) and `tests/session/unparseable_frame_disposition_test.cpp`'s Active Reject cells; new `Refusal108.Row2_PairFaultKeepsReason5` (D-7's faulting shape) | pin (base: 5, 371 = the Length) |
| 3 | CONFORMS | the 101 two-MsgType cells (`tests/session/test_101_one_msg_type.cpp`) | pin |
| 4 (OUT half: 35=5) | OUT | new `Refusal108.Validating_LogoutWithEmptyOrUndefinedField_ProcessedAsLogout` (FR-009, F-5) | pin (base: processed as a Logout) |
| 7 (OUT half: 35=5) | OUT | new `Refusal108.LogoutStaleSendingTime_ProcessedNoReject10` (FR-009, F-5) | pin (base: processed, no Reject 10) |
| 4 / 4b (empty 35, S-R17) | IN (non-validating) | `Refusal108.EmptyMsgType_Validating_Reason11` | pin (base: Reject 11, no 371) |
| | | `Refusal108.EmptyMsgType_NonValidating_Reason4_371Is35` | RED-first (base: dispatched by an empty MsgType, no Reject 4) |
| 4 | IN | `ValueChecks108.EmptyValue_EveryType_Reason4`, `ValueChecks108.BadFormat_Reason6`, `ValueChecks108.Boolean43X_FormatBeforeEnum_Reason6` | RED-first (base: 5, or accepted for the String-like types) |
| | | `ValueChecks108.OrderPerField_FirstFaultDecides` (a defined-elsewhere tag with a bad value) | RED-first (base: membership first, 2) |
| | | `ValueChecks108.DecimalOverflow_Reason5` (D-18) | control (base: 5 through the "T009a" remap; teeth M-21) |
| | | `Refusal108.Tc14_Validating` (TEST_P over FIX.4.2, FIX.4.4, FIXT.1.1: 14d, 14e, 14f with 45, 371, 372, 373, 58 and NextNumIn) | RED-first for 14d and 14f; the 14e sub-case is a pin (base: 5) |
| 4b | IN | `Refusal108.Tc14d_NonValidating` (TEST_P over the three versions), `Refusal108.Row4b_FirstEmptyInWireOrder` | RED-first (base: accepted and processed) |
| | | `Refusal108.Row4b_LogoutExempt` | control (base: processed as a Logout; teeth M-22) |
| 5 | IN | `Refusal108.Tc2i_BeginStringMismatch_LogoutWaitDisconnect`, `Refusal108.Order_BeginStringBeforeValidation` | RED-first (base: silent Disconnected; the order cell's base: the validate gate's Reject) |
| | | `Refusal108.Tc2i_WrongBeginStringLogout_ReplyNoWait_NotProcessed` (S-R19: the reply Logout, the disconnect with no wait; spurious-hit arm M-27) | RED-first (base: silent Disconnected) |
| 6 | IN | `Refusal108.Tc2k_CompIdMismatch_Reject9With371_Logout`, `Refusal108.Tc2k_BothWrong_371Is49`, `Refusal108.IdentityLogout_ClaimsPendingMark` (FR-013) | RED-first (base: silent Disconnected) |
| | | `Refusal108.Tc2k_Logout_Reject9_ReplyNoWait_NotProcessed` (S-R19; spurious-hit arm M-27) | RED-first (base: silent Disconnected) |
| | | `Refusal108.Identity_AdvanceWakesBound_Reject9ThenOneLogout` (a pending too-high mark whose number the identity advance passes, with a store whose persist suspends: one Reject 9, one Logout, the bound acknowledges nothing; D-14) | RED-first (base: silent Disconnected) |
| | | `Refusal108.Identity_ClaimHoldsReceipt_CloseWaitsForReset` (`reset_on_logout` on, an unvetoed pending mark, a CompID failure, `close()` begun during the arm's suspension: `close()` waits for the reset) | RED-first (base: silent Disconnected, no reset) |
| | | `Refusal108.IdentityFailureDuringWait_Absorbed` (an armed wait), `Refusal108.Identity_CloseLogoutInFlight_Absorbed`, `Refusal108.Identity_GiveUpLogoutInFlight_Absorbed` (one cell per writer of the Logout owner: `git grep -n 'logout_in_flight_ = true' -- src/session`) | control (base: nothing written, through `end_session_silently_`; teeth M-11 and M-23) |
| 7 | IN | `Refusal108.InboundReject_SendingTimeChecked`, `Refusal108.Order_SendingTimeBeforeCompId` | RED-first (base: 35=3 exempt; CompID first and silent) |
| 8 | OUT | `ConnectionClose105.PumpSilentEnding_MsgSeqNumZero_PeerSeesEofAtOnce` (`tests/session/test_105_connection_close.cpp`) | pin |
| 9 | CONFORMS | `PossDupValidationTest.ArmC_MissingOrigSendingTime` (`tests/session/test_inbound_poss_dup_validation.cpp`) | pin |
| 10 | IN | `Refusal108.PossDup_Malformed122_Reason6` | RED-first (base: 1) |
| | | `Refusal108.PossDup_Empty122_Reason4` (E-8's empty 122 on a PossDup Logout, which stage 1 answers) | RED-first (base: 1, empty read as absent) |
| 11 | CONFORMS | `PossDupValidationTest.ArmD_OrigSendingTimeAfter52` | pin |
| 12 | IN | `Refusal108.PossDupLogout_Unparseable52_Reject6_StaysActive`, `Refusal108.PossDupLogout_Empty52_Reject4`, `Refusal108.PossDupLogout_Absent52_Reason1` | RED-first (base: falls through, processed as a Logout) |
| 13 | CONFORMS (reply) | `CapiC7Witness.Row6_TooLowHeartbeatWithoutPossDup_EndsTheSessionWithTheTooLowLogout` and the 107 too-low cells (`tests/session/test_107_too_low_peer_logout.cpp`) | pin |
| 13 | IN (1409) | `Refusal108.SessionStatus1409_OnFixt_TooLowLogouts` (every C-7.2 site), `Refusal108.SessionStatus1409_TomlKey` | RED-first (base: no option, no 1409; the key unknown) |
| | | `Refusal108.SessionStatus1409_Off_ByteIdentical` | pin (base: no 1409; teeth M-14 second arm) |
| | | `Refusal108.SessionStatus1409_Fix44_Absent` | control (base: no 1409; teeth M-14 first arm) |
| 13a | CONFORMS | `ResendStateReconnect103.Control_FreshSession_TooHighFrameDrawsTheSameResendRequest` (`tests/session/test_103_resend_state_reconnect.cpp`) | pin |
| 13b | CONFORMS | `Capi537Witness.SecondTooHighFrame_IsIgnored` (`tests/capi/recovery_liveness_capi_witness_test.cpp`) | pin |
| 14 | CONFORMS | `CapiC7Witness.Row6_TooLowPossDupTrafficKeepsTheSessionUp` | pin |
| 15 | CONFORMS | `Capi537Witness.Control_SequenceNumberOverflow_EndsTheSessionAndClosesTheConnection` | pin |
| 16 | OUT | `ConnectionClose105.PumpSilentEnding_TestReqIdMismatch_PeerSeesEofAtOnce` | pin |
| 17 | IN | `Refusal108.AdminVeto_ReasonFromError` (TestRequest vetoed with `wire_field_value_out_of_range` → 5, no Heartbeat), `Refusal108.AdminVeto_UnmappedError_Reason99`, `Refusal108.RejectShape_ByBeginString` (C-1.3 on FIX.4.0 to FIXT.1.1) | RED-first (base: 373=3; 371/372/373 on every BeginString) |
| | | `Refusal108.PublicBuildRejectWithText_ByteIdentical` (C-1.6) | pin (base: today's bytes; teeth M-26) |
| 18 | IN | `Refusal108.Tc7_InboundReject_FromAdminOnce_Logged`, `Refusal108.Tc7_InboundRejectVetoed_RejectOfReject`, `Refusal108.InboundReject_EmptyRefusedBeforeFromAdmin` | RED-first (base: no `fromAdmin`, no record, 35=3 exempt from the gate) |
| 19 | IN | `Refusal108.SequenceResetVeto_DerivedReason_NotApplied` | RED-first (base: 373=3) |
| 20 | CONFORMS | `InboundSequenceResetTest.NewSeqNoBelowExpectedRejects` (`tests/session/test_inbound_sequence_reset.cpp`) | pin |
| 21 | IN | `Refusal108.GapFill_FromAdminOnce`, `Refusal108.GapFillVeto_NewSeqNoNotApplied` | RED-first (base: no `fromAdmin`) |
| 22 | CONFORMS | `ResendAnswerStoreFailure.Guard_BeginSeqNoAbsent_RejectRequiredTagMissing_ConsumedAndPersisted` (`tests/session/test_538_resend_answer_store_failure.cpp`) | pin |
| 23 | IN | `Refusal108.Unsupported_Undefined_Reason11`, `Refusal108.Unsupported_Defined_Bmr380Is3`, `Refusal108.Unsupported_Fix41_TextReject` | RED-first (base: 373=3) |
| 24a | OUT | the cell `git grep -n DupLogon -- tests` finds with an Application registered; if none, new `Refusal108.Row24a_DupLogonWithApplication_DeliveredToFromApp` | pin (base: delivered to `fromApp`) |
| 24b | IN | `Refusal108.DupLogonNoApplication_Reason99` (373=99 on FIX.4.4; Text "Other", no 373, on FIX.4.2 and FIX.4.3) | RED-first (base: 373=3) |
| | | `FsmMatrixWitness.Active_InboundDupLogon_SessionReject_StaysActive` (`tests/session/fsm_matrix_witness_test.cpp`; counts one Reject and stays Active) | pin |
| 25 | IN (reason) | `Refusal108.LogoutVeto_RejectCarriesReason` | RED-first (base: 373=3) |
| 26 | IN (reason) | `Refusal108.MarkVeto_OwedRejectCarriesReason` (a too-high Logout vetoed with a named error, claimed later) | RED-first (base: 373=3) |
| 27 | CONFORMS | `TooLowPeerLogout107.LateParseFailure_NoReset` (`tests/session/unparseable_frame_disposition_test.cpp`) and `Capi107Edge.Witness_InSequenceUnparseableHeartbeat_LateParseCloses` (`tests/capi/recovery_liveness_capi_witness_test.cpp`) | pin |
| 28 | CONFORMS | `ApplicationBusinessReject.FromAppReject_EmitsBusinessMessageReject_NotSessionReject` (`tests/session/test_application_business_reject.cpp`) | pin |
| 30 | IN (conditional) | `IdentityFirst106.ValidateFirst_Acceptor_NumbersFromStore_727` (`tests/session/test_106_identity_first.cpp`) | RED-first if #727 reproduces; GREEN on the base refutes it (S-R9) |
| | | its initiator twin | control (base: numbered from the store) |
| #745 | IN | `Refusal108.Open_NullClock_ClockNotSet` | RED-first (base: open succeeds) |
| | | `Refusal108.Open_ClockOverrideOnly_Succeeds` | control (base: succeeds; teeth M-15's second arm) |
| FIXT11 1409 | IN | `Refusal108.InboundLogon1409Is9_ValidatingFixt_Accepted` | RED-first (base: Reject 5) |
| S-R18 (FR-025) | IN | `Refusal108.OwnLogoutOnWire_NoReject` (TEST_P over E-15's sites: an empty value validating and not, row 3's two-MsgType frame, a stale 52 on a Heartbeat, the admin veto of a TestRequest, an inbound Reject's veto and its SendingTime failure, the GapFill veto, the Reset-mode veto, the unsupported MsgType's 11 and BusinessMessageReject, stage 1's 6; each in an ending wait armed from Active and with `close()`'s Logout in flight) | RED-first for the sub-cases whose site writes a Reject on the base (the validate gate, the admin and Reset-mode vetoes, the unsupported arm, stage 1); control for those the base never reaches (an inbound Reject, a GapFill `fromAdmin`; teeth M-25) |
| SC-010 | — | `Refusal108.FixppPair_NoRejectOfOwnReject` (TEST_P over FIX.4.0 to FIXT.1.1: two validating fixpp sessions exchange every Reject kind this feature writes, and the cell calls the receiving route's validator directly on each written Reject; the FIXT.1.1 case also runs with FIX50SP2 as the session dictionary and FIXT11 as the transport) | RED-first (base: a FIX.4.0 Reject carries 371, 372 and 373, which FIX.4.0's table does not declare on MsgType 3) |

## C-9a. The precedence matrix (FR-022; Gate A round 1)

A check this feature adds or moves can refuse a frame before a later arm sees it. Each pair that changes an observable
behaviour has a cell (all RED-first; base reading in the "Today" column, read, not run) and, where a shipped behaviour
moves, a B&L amendment. Re-derive the pairs: for each check of FR-012's order that 108 adds or moves, every later step of
data-model E-1 that a frame carrying that fault could otherwise reach.

| Earlier check | Later arm | Frame | Today | After | Cell | B&L |
|---|---|---|---|---|---|---|
| empty value (FR-001, FR-004) | Guard (3), row 7 | in sequence, empty 52 | Reject 10, Logout, end | Reject 4, consumed, Active | `Refusal108.Precedence_Empty52_Reason4_StaysActive` (validating and not) | `B-009-3`, `L-038-1` |
| empty value | too low, row 13 | below NextNumIn, no 43=Y, an empty field | the too-low Logout, end | Reject 4, not consumed, Active | `Refusal108.Precedence_TooLowEmptyField_Reject4_StaysActive` | `B-103-10`'s carve-out |
| empty value | too-low PossDup, row 14 | below NextNumIn, 43=Y, an empty field | ignored | Reject 4, not consumed | `Refusal108.Precedence_TooLowPossDupEmptyField_Reject4` | B-108-1 (the order) |
| empty value | too high, row 13a | above NextNumIn, an empty field | ResendRequest | Reject 4, not consumed, no ResendRequest | `Refusal108.Precedence_TooHighEmptyField_Reject4_NoResendRequest` | B-108-1 |
| empty value | the Heartbeat arm (`classify_test_req_id_`) | Heartbeat with an empty 112 | processed as answering the pending TestRequest (an empty 112 classifies as an answer) | Reject 4, consumed, Active; the pending TestRequest stays pending | `Refusal108.Precedence_HeartbeatEmpty112_Reject4` | B-108-1 |
| BeginString (moved ahead) | the validate gate, row 4 | wrong 8 and an undefined tag | the validate gate's Reject | the BeginString Logout | `Refusal108.Order_BeginStringBeforeValidation` (row 5) | `B-028-1` |
| SendingTime (CompID moved behind) | CompID, row 6 | bad 52 and a wrong 56 | silent ending | Reject 10, Logout | `Refusal108.Order_SendingTimeBeforeCompId` (row 7) | `B-028-1` |
| the 35=3 checks (FR-009) | the inbound Reject's `fromAdmin`, row 18 | a Reject with an empty 373 | no `fromAdmin`, nothing written | Reject 4 | `Refusal108.InboundReject_EmptyRefusedBeforeFromAdmin` (row 18) | `B-041-1` |

"Today" for the empty-value rows is a session without a validator's, and a validating session's for a field whose
empty value the validator accepts today (String and the types folded into it); a validating session already refuses
the other empty values at the gate, ahead of the same arms.
