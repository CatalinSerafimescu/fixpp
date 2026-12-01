# Contract: 108 — what a peer, an application, an operator and a caller observe

Every clause names the FR it serves; the cells that witness it are in C-9. "N" is NextNumIn when the frame arrives;
"at the expected number" means the frame's MsgSeqNum(34) equals N. "Consumed" means NextNumIn becomes N + 1 and is
persisted (`consume_rejected_seqnum_`, fixpp#423; not for 35=A or 35=4). Decisions D1–D18 are
[research.md](../research.md)'s; entities E-1–E-9 are [data-model.md](../data-model.md)'s.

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

## C-2. Value checks (FR-001 to FR-004; S-R6, S-R11; D-7, D-8; D5, D6)

C-2.1. **Validating session.** Each field, in wire order, is tested for: has-value (empty → 373=4, 371 = the tag,
Text "Tag specified without a value"), format (for Int, SeqNum, NumInGroup, Length, DayOfMonth, Char, Float and its
decimal kinds, Boolean: not conformant → 373=6, Text "Incorrect data format for value"), enumeration (outside → 373=5),
membership (not in the message → 2, undefined → 0). The first field with a fault decides. Consumed at the expected
number; the frame is not delivered.

C-2.2. **Session without a validator** (the default), Active and LogonReceived: a frame carrying a field with an
empty value, other than 8, 9, 10, 35 and 34, draws C-2.1's 373=4 Reject naming the first such field in wire order,
consumed at the expected number, not processed (no `fromAdmin`, no `fromApp`, no admin action). Format and
enumeration are not checked (only the empty value changes). A Logout (35=5) is exempt (S-R4).

C-2.3. **Order** (FR-012): the garble and fault tests, BeginString (C-4.1), C-2.1/C-2.2, SendingTime (Guard (3)),
CompID (C-4.2), 105's ending-response test, the sequence checks. A frame with several faults draws the first.

C-2.4. **Edges.** An empty value in 8, 9 or 10: the framer's, never 4. An empty MsgType(35) as the third field, in
Active: disregarded as garbled (counted, evented, logged; no Reject; NextNumIn kept; spec D-13). A Length/Data pair the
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

C-3.6. At most one Reject answers any inbound frame; fixpp never answers its own write.

## C-4. Identity (FR-010, FR-011, FR-013; S-R8; D-2, D-3; D8)

C-4.1. **BeginString** differs from the session's, in Active: a Logout whose Text names the received and the
expected BeginString, no Reject, NextNumIn advanced by one whatever the frame's MsgSeqNum (persisted), then the
ending wait (B-105-2's bound), then the disconnect. The frame is not processed: a Logout among them (no `fromAdmin`,
no reset; a departure from C++ and J, recorded).

C-4.2. **CompID** mismatch, Active, `check_comp_id` on, any MsgType (35=3 and 35=5 included): Reject 373=9, 371 = 49
(or 56; 49 when both), 372, Text "CompID problem", consumed at the expected number; then a Logout whose Text names
the field and the received value; the wait; the disconnect. The frame is not processed. `check_comp_id` off: as
today.

C-4.3. Both Logouts are endings of fixpp's in 107's sense: each claims a pending too-high mark (its reset under the
knob unless vetoed, its owed Reject with the stored reason) once it has its MsgSeqNum. While any Logout of fixpp's is
on the wire, a frame failing an identity check is absorbed (no Reject, no Logout, the wait goes on). The wait ends at
a peer Logout that passes the identity checks, or at the bound. A Logout that cannot be built or written: the session
still ends Disconnected.

C-4.4. LogonReceived keeps today's silent ending (FR-010 and FR-011 are Active rows).

## C-5. Unsupported MsgType (FR-007; D10)

C-5.1. Active, no Application, an application MsgType: undefined in the judging dictionary → Reject 373=11, no 371;
defined → BusinessMessageReject 35=j, 45, 372, 380=3 on FIX.4.2 and above (FIXT.1.1 included); below FIX.4.2 a
Reject with Text "Unsupported message type" (C-1). Consumed, persisted, as today.

C-5.2. 35=A in Active with no Application (row 24, OUT): still a session Reject, its reason named 99 (spec D-12),
C-1's shape.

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

"RED-first" cells are new, in `tests/session/test_108_inbound_refusal_reasons.cpp` (suite prefix `Refusal108`) or
`tests/wire/test_108_validator_value_checks.cpp` (suite `ValueChecks108`), each RED on `43b56978`. "Pin" cells exist
and must pass with assertions unmodified, or are new where none pins the row. The cells that pin today's behaviour of
an IN row and must move are found by quickstart §1's recipes.

| # | Disposition | Cell |
|---|---|---|
| 1 | CONFORMS | pin: `CapiC7Witness.Row2_A35NotThirdFrameInActiveIsDisregarded` (`tests/capi/inbound_frame_dispositions_c7_witness_test.cpp`) |
| 2 | CONFORMS | pin: `CapiEstablishedMalformedFrame.D5_MismatchAfter34_RejectedAndConsumed` (`tests/capi/length_data_logon_refusal_test.cpp`) and `tests/session/unparseable_frame_disposition_test.cpp`'s Active Reject cells; new pin `Refusal108.Row2_PairFaultKeepsReason5` (D-7's faulting shape) |
| 3 | CONFORMS | pin: the 101 two-MsgType cells (`tests/session/test_101_one_msg_type.cpp`) |
| 4 (OUT half: 35=5) | OUT | new pin: `Refusal108.Validating_LogoutWithEmptyOrUndefinedField_ProcessedAsLogout` (FR-009, F-5) |
| 7 (OUT half: 35=5) | OUT | new pin: `Refusal108.LogoutStaleSendingTime_ProcessedNoReject10` (FR-009, F-5) |
| 1 (D-13) | IN | RED-first: `Refusal108.EmptyMsgType_Garbled_NoReject` (validating and not) |
| 4 | IN | RED-first: `ValueChecks108.EmptyValue_EveryType_Reason4`, `ValueChecks108.BadFormat_Reason6`, `ValueChecks108.Boolean43X_FormatBeforeEnum_Reason6`, `ValueChecks108.OrderPerField_FirstFaultDecides` (wire); `Refusal108.Tc14_Validating` (TEST_P over FIX.4.2, FIX.4.4, FIXT.1.1: 14d, 14e, 14f with 45, 371, 372, 373, 58 and NextNumIn) |
| 4b | IN | RED-first: `Refusal108.Tc14d_NonValidating` (TEST_P over the three versions), `Refusal108.Row4b_FirstEmptyInWireOrder`, `Refusal108.Row4b_LogoutExempt` |
| 5 | IN | RED-first: `Refusal108.Tc2i_BeginStringMismatch_LogoutWaitDisconnect`, `Refusal108.Tc2i_WrongBeginStringLogout_NotProcessed`, `Refusal108.Order_BeginStringBeforeValidation` |
| 6 | IN | RED-first: `Refusal108.Tc2k_CompIdMismatch_Reject9With371_Logout`, `Refusal108.Tc2k_BothWrong_371Is49`, `Refusal108.Tc2k_Logout_RejectedNotProcessed`, `Refusal108.IdentityFailureDuringWait_Absorbed` (FR-013), `Refusal108.IdentityLogout_ClaimsPendingMark` (FR-013) |
| 7 | IN | RED-first: `Refusal108.InboundReject_SendingTimeChecked`, `Refusal108.Order_SendingTimeBeforeCompId` |
| 8 | OUT | pin: `ConnectionClose105.PumpSilentEnding_MsgSeqNumZero_PeerSeesEofAtOnce` (`tests/session/test_105_connection_close.cpp`) |
| 9 | CONFORMS | pin: `PossDupValidationTest.ArmC_MissingOrigSendingTime` (`tests/session/test_inbound_poss_dup_validation.cpp`) |
| 10 | IN | RED-first: `Refusal108.PossDup_Malformed122_Reason6` |
| 11 | CONFORMS | pin: `PossDupValidationTest.ArmD_OrigSendingTimeAfter52` |
| 12 | IN | RED-first: `Refusal108.PossDupLogout_Unparseable52_Reject6_StaysActive`, `Refusal108.PossDupLogout_Empty52_Reject4` |
| 13 | CONFORMS (reply); IN (1409) | pin: `CapiC7Witness.Row6_TooLowHeartbeatWithoutPossDup_EndsTheSessionWithTheTooLowLogout` and the 107 too-low cells (`tests/session/test_107_too_low_peer_logout.cpp`); RED-first: `Refusal108.SessionStatus1409_OnFixt_TooLowLogouts` (every C-7.2 site), `Refusal108.SessionStatus1409_Off_ByteIdentical`, `Refusal108.SessionStatus1409_Fix44_Absent`, `Refusal108.SessionStatus1409_TomlKey` |
| 14 | CONFORMS | pin: `CapiC7Witness.Row6_TooLowPossDupTrafficKeepsTheSessionUp` |
| 15 | CONFORMS | pin: `Capi537Witness.Control_SequenceNumberOverflow_EndsTheSessionAndClosesTheConnection` (`tests/capi/recovery_liveness_capi_witness_test.cpp`) |
| 16 | OUT | pin: `ConnectionClose105.PumpSilentEnding_TestReqIdMismatch_PeerSeesEofAtOnce` |
| 17 | IN | RED-first: `Refusal108.AdminVeto_ReasonFromError` (TestRequest vetoed with `wire_field_value_out_of_range` → 5, no Heartbeat), `Refusal108.AdminVeto_UnmappedError_Reason99`, `Refusal108.RejectShape_ByBeginString` (C-1.3 on FIX.4.0 to FIXT.1.1) |
| 18 | IN | RED-first: `Refusal108.Tc7_InboundReject_FromAdminOnce_Logged`, `Refusal108.Tc7_InboundRejectVetoed_RejectOfReject`, `Refusal108.InboundReject_EmptyRefusedBeforeFromAdmin` |
| 19 | IN | RED-first: `Refusal108.SequenceResetVeto_DerivedReason_NotApplied` |
| 20 | CONFORMS | pin: `InboundSequenceResetTest.NewSeqNoBelowExpectedRejects` (`tests/session/test_inbound_sequence_reset.cpp`) |
| 21 | IN | RED-first: `Refusal108.GapFill_FromAdminOnce`, `Refusal108.GapFillVeto_NewSeqNoNotApplied` |
| 22 | CONFORMS | pin: `ResendAnswerStoreFailure.Guard_BeginSeqNoAbsent_RejectRequiredTagMissing_ConsumedAndPersisted` (`tests/session/test_538_resend_answer_store_failure.cpp`) |
| 23 | IN | RED-first: `Refusal108.Unsupported_Undefined_Reason11`, `Refusal108.Unsupported_Defined_Bmr380Is3`, `Refusal108.Unsupported_Fix41_TextReject` |
| 24 | OUT | pin: `FsmMatrixWitness.Active_InboundDupLogon_SessionReject_StaysActive` (`tests/session/fsm_matrix_witness_test.cpp`; it counts one Reject and stays Active — its reason moves from 3 to 99 by spec D-12, its assertions do not) |
| 25 | IN (reason) | RED-first: `Refusal108.LogoutVeto_RejectCarriesReason` |
| 26 | IN (reason) | RED-first: `Refusal108.MarkVeto_OwedRejectCarriesReason` (a too-high Logout vetoed with a named error, claimed later) |
| 27 | CONFORMS | pin: `TooLowPeerLogout107.LateParseFailure_NoReset` (`tests/session/unparseable_frame_disposition_test.cpp`) and `Capi107Edge.Witness_InSequenceUnparseableHeartbeat_LateParseCloses` (`tests/capi/recovery_liveness_capi_witness_test.cpp`) |
| 28 | CONFORMS | pin: `ApplicationBusinessReject.FromAppReject_EmitsBusinessMessageReject_NotSessionReject` (`tests/session/test_application_business_reject.cpp`) |
| 30 | IN (conditional) | RED-first: `IdentityFirst106.ValidateFirst_Acceptor_NumbersFromStore_727` with its initiator control (`tests/session/test_106_identity_first.cpp`) |
| #745 | IN | RED-first: `Refusal108.Open_NullClock_ClockNotSet`, `Refusal108.Open_ClockOverrideOnly_Succeeds` |
| FIXT11 1409 | IN | RED-first: `Refusal108.InboundLogon1409Is9_ValidatingFixt_Accepted` |
| SC-010 | — | `Refusal108.FixppPair_NoRejectOfOwnReject` (TEST_P over FIX.4.0 to FIXT.1.1: two validating fixpp sessions exchange every Reject kind this feature writes; the FIXT.1.1 case also runs with FIX50SP2 as the session dictionary and FIXT11 as the transport) |
