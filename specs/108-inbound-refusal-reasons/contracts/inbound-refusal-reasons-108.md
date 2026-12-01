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
Text "Tag specified without a value"; an undefined tag with an empty value included, spec D-8), format (for Int, SeqNum, NumInGroup, Length, DayOfMonth, Char, Float and its
decimal kinds, Boolean: not conformant → 373=6, Text "Incorrect data format for value"), enumeration (outside → 373=5),
membership (not in the message → 2, undefined → 0). The first field with a fault decides. Consumed (this contract's
sense: not for 35=4 or 35=A, S-R27); the frame is not delivered.

C-2.2. **Session without a validator** (the default), Active and LogonReceived: a frame carrying a field with an
empty value, other than 8, 9, 10 and 34, draws C-2.1's 373=4 Reject naming the first such field in wire order (an
empty MsgType(35) included: 371=35 and no 372, S-R17),
consumed (not for 35=4 or 35=A, S-R27), not processed (no `fromAdmin`, no `fromApp`, no admin action). Format and
enumeration are not checked (only the empty value changes). A Logout (35=5) is exempt (S-R4).

C-2.3. **Order** (FR-012): the garble and fault tests, the identity wait's end (C-4.3; S-R26, S-R31), BeginString (C-4.1), C-2.1/C-2.2, SendingTime (Guard (3)),
CompID (C-4.2), 105's ending-response test, the sequence checks. A frame with several faults draws the first.

C-2.4. **Edges.** An empty value in 8, 9 or 10: the framer's, never 4. An empty MsgType(35) as the third field is not garbled
(S-R17): a validating session answers Reject 373=11, no 371 (TC 2(q), as today); a session without a validator answers
C-2.2's Reject 4 with 371=35, consumed at the expected number. A Length/Data pair the
header scan faults on: 092's 373=5, 371 = the Length (row 2); a pair read without a fault: 4 like any field (D-7).
An empty MsgSeqNum on a validating session: 4, 371=34, 45=0, nothing consumed (disclosed); without a validator: row
8's silent ending (F-1) when 34 is the frame's only empty field, and C-2.2's Reject 4 with 45=0, nothing consumed, when
another field is empty too (C-9a pair E4). Decimal precision loss: 6, as today.

## C-3. Admin vetoes and the inbound Reject (FR-005, FR-008, FR-009, FR-014, FR-015; S-R1, S-R3, S-R4; D2–D4, D9)

C-3.1. A Reject answering a `fromAdmin` veto carries `wire_error_to_session_reject_reason(error)` (99 for an error
the map does not name), no 371, and C-1.2's Text. It applies to the veto of 0, 1, 2, 3, the Reset-mode
SequenceReset, the GapFill, the Logout vetoes and 107's owed-claim Rejects (the reason of the veto that set the
mark). Which Rejects are written and when stays 107's.

C-3.2. An in-sequence inbound Reject (35=3) in Active that passes its checks: one log record written before
`fromAdmin` (45, 371, 372 and 373 where present; Text(58)'s first 15 bytes and its length, spec D-9, D-20), then
`fromAdmin` once, never `fromApp`, consumed, nothing written, the session Active. The record's fields are read by the
one parse of the frame on every path (data-model E-7); a parse that fails writes the record with those fields absent. A veto: a Reject with 45 = the inbound
Reject's MsgSeqNum, 372=3, C-3.1's reason; still consumed; the session Active. A throw: terminal close
(`app_callback_threw`). A late parse failure with an Application in Active: the record, then 092 C-6's close. No
Application, or LogonReceived: the record and the advance only, whether the parse succeeds or not (spec D-19).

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

C-3.7. **No Reject after fixpp's own Logout** (FR-025; S-R18, S-R28; data-model E-15). No Reject or
BusinessMessageReject that an IN row of this feature writes is assigned an outbound number once fixpp's own Logout
has its owner taken (`logout_in_flight_`), its ending wait armed from Active, or the session is in LogoutSent
(`own_logout_on_the_wire_()`). Each site reads the predicate as the last statement before its Reject leaf's call; a
Reject numbered before a Logout begun later reaches the wire before that Logout (the stores keep number order), which
is the order FIX 4.4 Vol. 2 p. 25 asks for. The refusal's other effects stand
(the frame is not processed; a number consumed at the expected number stays consumed). 107's owed-claim Rejects keep
107's routing; row 3's two-MsgType Rejects, which share the validate gate's path, are suppressed too; the CONFORMS
rows 2, 20 and 22 are unchanged (follow-up F-7).

## C-4. Identity (FR-010, FR-011, FR-013; S-R8; D-2, D-3; D8)

C-4.1. **BeginString** differs from the session's, in Active: a Logout whose Text names the received and the
expected BeginString, no Reject, NextNumIn advanced by one whatever the frame's MsgSeqNum and MsgType (persisted; not
`consume_rejected_seqnum_`'s rule, so 35=4 and 35=A advance too), then the
ending wait (B-105-2's bound), then the disconnect. For a frame that is itself a Logout, fixpp's Logout is its reply
Logout: no wait, the disconnect at once (S-R19). The frame is not processed: a Logout among them (no `fromAdmin`, no
reset; a departure from C++ and J, recorded).

C-4.2. **CompID** mismatch, Active, `check_comp_id` on, any MsgType (35=3 and 35=5 included): Reject 373=9, 371 = 49
(or 56; 49 when both), 372, Text "CompID problem", consumed (not for 35=4 or 35=A, S-R27); then a Logout whose Text names
the field and the received value; the wait; the disconnect. For a 35=5 frame the Logout is the reply Logout, with no
wait (S-R19; a departure from QuickFIX C++, which waits after a wrong-CompID Logout, recorded). The frame is not
processed. `check_comp_id` off: as
today.

C-4.3. Both Logouts are endings of fixpp's in 107's sense. The identity arm claims a pending too-high mark at its
entry, before its first suspension (spec D-14, S-R20), so 103's bound cannot acknowledge between the arm's advance and
its writes; under `reset_on_logout` the arm holds the pending receipt from that claim, so a `close()` begun meanwhile
waits for the reset (B-104-2); the identity Logout carries the claim's owed outcome (its reset under the knob unless
vetoed, its owed Reject with the stored reason, after the Logout as 107 routes it; spec D-16, S-R22) once it has its
MsgSeqNum. While fixpp's own Logout is on the wire or about to be (C-3.7's predicate, `close()`'s phase-1 Logout
included), a frame failing an identity check is absorbed: NextNumIn kept, no Reject, no Logout, the wait goes on. The
arm reads the predicate at its entry, after each of its own suspensions (the persist of its advance), and as the last
statement before its Reject leaf's call and before `send_ending_logout_`; once it holds, the arm writes nothing
further (C-3.7: no Reject is numbered after the Logout owner is taken). **The identity Logout's wait** (S-R26) ends at
the first peer Logout (35=5) that arrives, whatever its MsgSeqNum, or at its bound (B-105-2); then the disconnect. The
end test checks the peer Logout's identity itself, ahead of C-4.1 and C-4.2, with the checks the session runs
(BeginString always; CompIDs only with `check_comp_id` on) (S-R31):
- identity correct: processed exactly as LogoutSent's confirming Logout is (`on_inbound_logout_sent_`; 107 R7 and
  R13): the frame class from MsgSeqNum(34) and PossDupFlag(43) only (34 missing, unparseable or 0: no `fromAdmin`, no
  reset; 43=Y below NextNumIn: the reset, no `fromAdmin`; otherwise `fromAdmin` once and the reset), `fromAdmin`
  before Disconnected, the `reset_on_logout` reset unless `fromAdmin` vetoes it (a veto writes no Reject), NextNumIn
  not advanced, no SendingTime or OrigSendingTime(122) check;
- identity wrong: not processed: no `fromAdmin`, no reset, nothing written, NextNumIn kept. TC 2(i) and 2(k) note that
  the peer's reply "likely will have incorrect" BeginString or CompIDs.

107's other waits armed from Active and
LogoutSent keep their rules (S-R32; LogoutSent: `on_inbound_logout_sent_`, no identity check, 104 DQ-14 and 107 R13). A Logout
that cannot be built or written: the session still ends Disconnected.

C-4.4. LogonReceived keeps today's silent ending (FR-010 and FR-011 are Active rows).

## C-5. Unsupported MsgType (FR-007; D10)

C-5.1. Active, no Application, an application MsgType: undefined in the judging dictionary → Reject 373=11, no 371;
defined → BusinessMessageReject 35=j, 45, 372, 380=3 on FIX.4.2 and above (FIXT.1.1 included); below FIX.4.2 a
Reject with Text "Unsupported message type" (C-1). Consumed, persisted, as today.

C-5.2. 35=A in Active with no Application (row 24b, IN): a session Reject with reason 99 (spec D-12) in C-1's shape:
373=99 on FIX.4.4 and FIXT.1.1; on FIX.4.2 and FIX.4.3 no 373 and Text "Other". With an Application (row 24a, OUT):
delivered to `fromApp`, as today (F-3).

## C-6. PossDup stage 1 (FR-016, FR-017; spec D-11; D11)

C-6.1. OrigSendingTime(122): absent → 1; empty → 4; present but unparseable → 6 (was 1); 371=122. "Absent" and
"empty" are read from the field's presence bit and its value (data-model E-3), never from `first_empty_tag`, so an
earlier unrelated empty field does not hide them.
C-6.2. 122 parses and SendingTime(52) does not: absent → 1, empty → 4, unparseable or out of range → 6; 371=52.
Consumed (not for 35=A; 35=4 never reaches stage 1); the frame is not processed; for a Logout no reply, no `fromAdmin`, no reset; the
session stays Active.
C-6.3. 122 later than 52: Reject 10, then the Logout (as today, CONFORMS).

## C-7. SessionStatus(1409) (FR-018, FR-019; S-R5; D12)

C-7.1. Off (the default): every Logout is byte-identical to today's.
C-7.2. On, FIXT.1.1: every too-low Logout fixpp writes carries 1409=9 next to its Text. A too-low Logout is one whose
Text `write_too_low_text` builds ("MsgSeqNum too low, expecting X but received Y"); the sites are whatever writes such a
text reaches (Arm B's Logout, 107's too-low peer-Logout reply, B-104-6's too-low Logon Logout, by whichever route),
found by quickstart C-6's caller census. A Logout with another Text (the resend gap deadline's "ResendRequest
unanswered", for one) carries no 1409. 1409=10 is never sent.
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
C-8.4. The inbound Reject's record goes through the session logger at every occurrence (spec D-9), its format string
registered, its arguments within the record's `k_max_args`: 45, 371, 373 and Text's length as numbers, 372 and Text's
first 15 bytes inline (`ArgValue::from_inline` keeps 15 bytes; the length tells an operator the Text was cut; spec
D-20). Disclosed in B-108-2.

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
| | | `ValueChecks108.UndefinedEmpty_Reason4` (a tag the dictionary does not define, with an empty value; spec D-8) | RED-first (base: membership first, 0; teeth M-5) |
| | | `ValueChecks108.DecimalOverflow_Reason5` (D-18) | control (base: 5 through the "T009a" remap; teeth M-21) |
| | | `Refusal108.Tc14_Validating` (TEST_P over FIX.4.2, FIX.4.4, FIXT.1.1: 14d, 14e, 14f with 45, 371, 372, 373, 58 and NextNumIn) | RED-first for 14d and 14f; the 14e sub-case is a pin (base: 5) |
| 4b | IN | `Refusal108.Tc14d_NonValidating` (TEST_P over the three versions), `Refusal108.Row4b_FirstEmptyInWireOrder` | RED-first (base: accepted and processed) |
| | | `Refusal108.Row4b_LogoutExempt` | control (base: processed as a Logout; teeth M-22) |
| 5 | IN | `Refusal108.Tc2i_BeginStringMismatch_LogoutWaitDisconnect`, `Refusal108.Order_BeginStringBeforeValidation` | RED-first (base: silent Disconnected; the order cell's base: the validate gate's Reject) |
| | | `Refusal108.Tc2i_WrongBeginStringLogout_ReplyNoWait_NotProcessed` (S-R19: the reply Logout, the disconnect with no wait; spurious-hit arm M-27) | RED-first (base: silent Disconnected) |
| 6 | IN | `Refusal108.Tc2k_CompIdMismatch_Reject9With371_Logout`, `Refusal108.Tc2k_BothWrong_371Is49`, `Refusal108.IdentityLogout_ClaimsPendingMark` (FR-013) | RED-first (base: silent Disconnected) |
| | | `Refusal108.Tc2k_Logout_Reject9_ReplyNoWait_NotProcessed` (S-R19; spurious-hit arm M-27) | RED-first (base: silent Disconnected) |
| | | `Refusal108.Tc2k_SequenceResetAndLogon_NotConsumed` (TEST_P over a GapFill, a Reset-mode SequenceReset and a 35=A at N with a wrong 56: Reject 9, the Logout, NextNumIn kept; S-R27) | RED-first (base: silent Disconnected) |
| 5, 6 (the identity wait, S-R26, S-R31) | IN | `Refusal108.IdentityWait_WrongIdentityLogout_EndsUnprocessed` (TEST_P over waits armed by a BeginString and by a CompID failure: after the identity Logout, a peer Logout with the wrong BeginString, with a wrong CompID, each also off NextNumIn and with 34=0; each ends the wait at once, with `fromAdmin` not called, no reset with `reset_on_logout` on, nothing written and NextNumIn kept; its budget is derived from `logout_disconnect_timeout_ms`; teeth M-33, M-37) | RED-first (base: no identity wait; the identity failure ended the session silently) |
| | | `Refusal108.IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent` (TEST_P over waits armed by a BeginString and by a CompID failure, `reset_on_logout` on and off, and the frame classes: a correctly identified peer Logout at NextNumIn ends the wait at once with `fromAdmin` called once and the reset only with `reset_on_logout` on, and NextNumIn not advanced, which step 8's in-sequence route would advance; 34=0: no `fromAdmin`, no reset; 43=Y below NextNumIn: the reset, no `fromAdmin`; a `fromAdmin` veto: no reset, no Reject; teeth M-33, M-36) | RED-first (base: no identity wait; the identity failure ended the session silently, with no `fromAdmin` and no reset) |
| | | `Refusal108.SendingTimeWait_WrongCompIdLogout_Absorbed` (107's wait after Guard (3)'s Logout: a wrong-CompID peer Logout is absorbed and the wait runs to its bound, as today) | pin (base: absorbed through `end_session_silently_`) |
| | | `Refusal108.LogoutSent_WrongCompIdConfirmingLogout_Processed` (LogoutSent: a wrong-CompID Logout confirms `close()`'s Logout, gets `fromAdmin` and the reset under the knob; 104 DQ-14, 107 R13) | pin (base: processed) |
| | | `Refusal108.Identity_AdvanceWakesBound_Reject9ThenOneLogout` (a pending too-high mark whose number the identity advance passes, with a store whose persist suspends: one Reject 9, one Logout, the bound acknowledges nothing; D-14) | RED-first (base: silent Disconnected) |
| | | `Refusal108.Identity_ClaimHoldsReceipt_CloseWaitsForReset` (`reset_on_logout` on, an unvetoed pending mark, a CompID failure, `close()` begun during the arm's suspension: `close()` waits for the reset) | RED-first (base: silent Disconnected, no reset) |
| | | `Refusal108.IdentityFailureDuringWait_Absorbed` (an armed wait), `Refusal108.Identity_CloseLogoutInFlight_Absorbed`, `Refusal108.Identity_GiveUpLogoutInFlight_Absorbed` (one cell per writer of the Logout owner: `git grep -n 'logout_in_flight_ = true' -- src/session`) | control (base: nothing written, through `end_session_silently_`; teeth M-11 and M-23) |
| 7 | IN | `Refusal108.InboundReject_SendingTimeChecked`, `Refusal108.Order_SendingTimeBeforeCompId` | RED-first (base: 35=3 exempt; CompID first and silent) |
| 8 | OUT | `ConnectionClose105.PumpSilentEnding_MsgSeqNumZero_PeerSeesEofAtOnce` (`tests/session/test_105_connection_close.cpp`) | pin |
| 9 | CONFORMS | `PossDupValidationTest.ArmC_MissingOrigSendingTime` (`tests/session/test_inbound_poss_dup_validation.cpp`) | pin |
| 10 | IN | `Refusal108.PossDup_Malformed122_Reason6` | RED-first (base: 1) |
| | | `Refusal108.PossDup_Empty122_Reason4` (E-8's empty 122 on a PossDup Logout, which stage 1 answers) | RED-first (base: 1, empty read as absent) |
| | | `Refusal108.PossDupLogout_EarlierEmptyField_Empty122_Reason4` (a PossDup Logout carrying `58=` before an empty 122, so `first_empty_tag` names 58) | RED-first (base: 1; teeth M-34) |
| 11 | CONFORMS | `PossDupValidationTest.ArmD_OrigSendingTimeAfter52` | pin |
| 12 | IN | `Refusal108.PossDupLogout_Unparseable52_Reject6_StaysActive`, `Refusal108.PossDupLogout_Empty52_Reject4`, `Refusal108.PossDupLogout_Absent52_Reason1`, `Refusal108.PossDupLogout_EarlierEmptyField_Empty52_Reason4` (`58=` before an empty 52) | RED-first (base: falls through, processed as a Logout; the last one's teeth M-34) |
| 13 | CONFORMS (reply) | `CapiC7Witness.Row6_TooLowHeartbeatWithoutPossDup_EndsTheSessionWithTheTooLowLogout` and the 107 too-low cells (`tests/session/test_107_too_low_peer_logout.cpp`) | pin |
| 13 | IN (1409) | `Refusal108.SessionStatus1409_OnFixt_TooLowLogouts` (TEST_P whose rows are quickstart C-6's site manifest: one row per Logout write the caller census reaches), `Refusal108.SessionStatus1409_TomlKey` | RED-first (base: no option, no 1409; the key unknown) |
| | | `Refusal108.SessionStatus1409_Off_ByteIdentical` | pin (base: no 1409; teeth M-14 second arm) |
| | | `Refusal108.SessionStatus1409_Fix44_Absent` | control (base: no 1409; teeth M-14 first arm) |
| 13a | CONFORMS | `ResendStateReconnect103.Control_FreshSession_TooHighFrameDrawsTheSameResendRequest` (`tests/session/test_103_resend_state_reconnect.cpp`) | pin |
| 13b | CONFORMS | `Capi537Witness.SecondTooHighFrame_IsIgnored` (`tests/capi/recovery_liveness_capi_witness_test.cpp`) | pin |
| 14 | CONFORMS | `CapiC7Witness.Row6_TooLowPossDupTrafficKeepsTheSessionUp` | pin |
| 15 | CONFORMS | `Capi537Witness.Control_SequenceNumberOverflow_EndsTheSessionAndClosesTheConnection` | pin |
| 16 | OUT | `ConnectionClose105.PumpSilentEnding_TestReqIdMismatch_PeerSeesEofAtOnce` | pin |
| 17 | IN | `Refusal108.AdminVeto_ReasonFromError` (TestRequest vetoed with `wire_field_value_out_of_range` → 5, no Heartbeat), `Refusal108.AdminVeto_UnmappedError_Reason99`, `Refusal108.RejectShape_ByBeginString` (C-1.3 on FIX.4.0 to FIXT.1.1) | RED-first (base: 373=3; 371/372/373 on every BeginString) |
| | | `Refusal108.PublicBuildRejectWithText_ByteIdentical` (C-1.6) | pin (base: today's bytes; teeth M-26) |
| 18 | IN | `Refusal108.Tc7_InboundReject_FromAdminOnce_Logged`, `Refusal108.Tc7_InboundRejectVetoed_RejectOfReject` (both with an Application whose `fromApp` counts calls, and both assert `fromApp` is not called; teeth M-31), `Refusal108.InboundReject_EmptyRefusedBeforeFromAdmin` (validating and not) | RED-first (base: no `fromAdmin`, no record, 35=3 exempt from the gate) |
| | | `Refusal108.Tc7_InboundReject_LongText_PrefixAndLength` (a Text longer than 15 bytes: the record holds its first 15 bytes and its full length; teeth M-35), `Refusal108.InboundReject_NoApplication_Logged` (TEST_P: Active with no Application, and LogonReceived), `Refusal108.InboundReject_LateParseFailure_RecordFieldsAbsent` (TEST_P: no Application, the record with its fields absent and the session up; an Application in Active, the record then 092 C-6's close; the late-parse-failure rig of `TooLowPeerLogout107.LateParseFailure_NoReset`) | RED-first (base: no record) |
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
| S-R18 (FR-025) | IN | `Refusal108.OwnLogoutOnWire_NoReject` (TEST_P over E-15's sites, each sub-case run in an ending wait armed from Active and with `close()`'s Logout in flight; every sub-case asserts no Reject and no BusinessMessageReject reaches the store or the transport). Sub-cases and their base readings: a validating session's empty Int field (base: Reject 5 written); row 3's two-MsgType frame (base: Reject 13 or 14 written); a stale 52 on a Heartbeat (base: Reject 10 written); the admin veto of a TestRequest (base: Reject 3 written); the Reset-mode veto (base: Reject 3 written); the unsupported MsgType, undefined and defined (base: Reject 3 written); stage 1 on a Heartbeat with 43=Y and a malformed 122 (base: RC#1's Reject 1 written) | RED-first for those sub-cases (base: the Reject is written) |
| | | the same TEST_P's sub-cases whose site the base never reaches: the empty value on a session without a validator (base: no arm, nothing written); an inbound Reject's veto and its SendingTime failure (base: 35=3 exempt, no `fromAdmin`); the GapFill veto (base: no `fromAdmin`) | control (teeth M-25) |
| S-R28 (FR-025) | — | `Refusal108.RejectNumberedBeforeLogout_CloseDuringStore` (a validating session's empty Int field draws a Reject whose store suspends; `close()` begins during that suspension: the Reject's 34 is below the Logout's, and the Reject reaches the transport first) | pin (base: the same order; teeth M-32) |
| SC-010 | — | `Refusal108.FixppPair_NoRejectOfOwnReject` (TEST_P over FIX.4.0 to FIXT.1.1: two validating fixpp sessions exchange every Reject kind this feature writes, and the cell calls the receiving route's validator directly on each written Reject; the FIXT.1.1 case also runs with FIX50SP2 as the session dictionary and FIXT11 as the transport) | RED-first (base: a FIX.4.0 Reject carries 371, 372 and 373, which FIX.4.0's table does not declare on MsgType 3) |

## C-9a. The precedence grid (FR-022; regenerated at Gate A round 2)

A check this feature adds or moves can refuse a frame before a later step sees it. The grid crosses every such check
with every later step of data-model E-1, so a pair with no disposition is visible as an empty cell; an empty cell
fails the gate.

**Recipe** (re-run it whenever E-1 changes; the grid below is its output, not a list kept by hand):
1. **Columns**: every E-1 step whose "Change" cell is not "—" and whose test refuses or diverts a frame the base did
   not refuse or divert there: a new test (3a, 5b), a moved test (4, 7; 6 moves ahead of 7 and 8), or a test whose
   refusal set grows (5a: 35=3 validated, the String-type and Boolean empty values, Boolean syntax; 6: 35=3 checked;
   10c: the 52 leg; 11 and 13: a `fromAdmin` veto). An E-1 step whose change only moves a reason (16d) is not a column:
   it refuses nothing new.
2. **Rows**: every E-1 leaf, in E-1's order, as E-1 numbers it (its MsgType branches 9, 11–16e and its sequence
   branches 10a–10g included).
3. **Cells**: `·` where the row is the column's step or precedes it. Otherwise ask, for a frame the column's check
   refuses: could it reach the row's step on the base (`43b56978`), and what did it draw there?
   - it cannot: `U:<reason>` (legend below);
   - it could, and the base drew the same answer at the same or an earlier point, or the difference cannot be
     observed: `=`;
   - the answer is the column's own IN row (the class table's row answers it there): `O:<row>`, witnessed by that
     row's cells in C-9;
   - the answer moves: a pair id, listed in the pair table with its frame, the base reading, the answer after, its
     NextNumIn, a RED-first witness and its B&L record.
4. **NextNumIn**: the column header row gives the check's rule; each pair restates it for its frame. "C" is
   `consume_rejected_seqnum_`'s rule: consumed at the expected number, and never for 35=4 or 35=A (S-R27, QuickFIX
   C++'s `generateReject` parity); a validate-gate refusal runs `resend_gap_deadline_` first, as today.

**Legend.** `U:L`: one side acts only on a Logout (35=5) and the other exempts it (S-R4) or never sees it.
`U:W`: step 3a ends the identity Logout's wait, so step 8 sees only 107's other waits. `U:M5`: the check refuses only
a 35=5 frame, which never reaches that step. `U:M4`: a 35=4 frame — stage 1 exempts it, and a GapFill returns at
step 11. `U:M3`: the check refuses only a 35=3 frame, which returns at step 15. `U:K`: the two empty-value checks run
on different session kinds. `U:P`: stage 1 runs only for a 43=Y frame, and 10d is the branch without it. `U:G3`:
only a Logout reaches stage 1 with an unusable 52 (Guard (3) refuses it first on every other MsgType, FR-009 and
FR-020), and a Logout leaves at step 12. `O:S-R26`: the identity-wait cells
`Refusal108.IdentityWait_WrongIdentityLogout_EndsUnprocessed` and
`Refusal108.IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent` (the base has no identity wait; S-R31: step 3a
answers every peer Logout during that wait, a correctly identified one processed there as LogoutSent's is, so no
later step sees it). Step 6's clock condition
is not a column cell: after FR-020 no session runs without a clock.

| Later step | 3a S-R26, S-R31 | 4 BeginString | 5a gate | 5b empty | 6 SendingTime | 7 CompID | 10c stage 1 | 11 GapFill veto | 13 Reject veto |
|---|---|---|---|---|---|---|---|---|---|
| *NextNumIn when the check refuses* | kept | +1, every MsgType | C | C | C | C | C | +1 kept (FR-014) | +1 kept (FR-008) |
| 4 BeginString | O:S-R26 | · | · | · | · | · | · | · | · |
| 5a validate gate (validating) | U:L | B1 | · | · | · | · | · | · | · |
| 5b empty value (not validating) | U:L | O:5 | U:K | · | · | · | · | · | · |
| 6 SendingTime | U:L | O:5 | E1 | E1 | · | · | · | · | · |
| 7 CompID | O:S-R26 | O:5 | E2 | E2 | T1 | · | · | · | · |
| 8 107/105 ending response | U:W | O:5 | U:L | U:L | U:L | O:6 | · | · | · |
| 9 Reset-mode SequenceReset | U:M5 | O:5 | E3 | E3 | = | O:6 | · | · | · |
| 10a MsgSeqNum 0 | O:S-R26 | O:5 | E4 | E4 | R1 | O:6 | · | · | · |
| 10b too high, no resend outstanding | O:S-R26 | O:5 | E5 | E5 | R2 | O:6 | · | · | · |
| 10c PossDup stage 1 | O:S-R26 | O:5 | E6 | E6 | R3 | O:6 | · | · | · |
| 10d too low, no 43=Y | O:S-R26 | O:5 | E7 | E7 | R4 | O:6 | U:P | · | · |
| 10e too low, 43=Y | O:S-R26 | O:5 | E8 | E8 | R5 | O:6 | S1 | · | · |
| 10f too high, resend outstanding | O:S-R26 | O:5 | E9 | E9 | R6 | O:6 | S2 | · | · |
| 10g overflow / drained | O:S-R26 | = | E18 | E18 | R8 (35=3); = (others) | = | S3 | · | · |
| 11 GapFill | U:M5 | O:5 | E10 | E10 | = | O:6 | U:M4 | · | · |
| 12 Logout | O:S-R26 | O:5 | U:L | U:L | U:L | O:6 | O:12 | U:M4 | · |
| 13 35=3: E-7's parse (record, then `fromAdmin`) | U:M5 | O:5 | O:18 | O:18 | O:7 | O:6 | U:G3 | U:M4 | · |
| 14 `fromAdmin` (0, 1, 2) | U:M5 | O:5 | E11 | E11 | = | O:6 | U:G3 | U:M4 | U:M3 |
| 15 35=3: persist, return | U:M5 | O:5 | O:18 | O:18 | O:7 | O:6 | U:G3 | U:M4 | O:18 |
| 16a Heartbeat | U:M5 | O:5 | E12 | E12 | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16b TestRequest | U:M5 | O:5 | E11 | E11 | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16c ResendRequest | U:M5 | O:5 | E13 | E13 | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16d no Application: unsupported (app MsgType; 35=A) | U:M5 | O:5 | E14, E15 | E14, E15 | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16e Application: `fromApp` (app MsgType; 35=A) | U:M5 | O:5 | O:4, E16 | O:4b, E16 | = | O:6 | U:G3 | U:M4 | U:M3 |
| 17 persist (LogonReceived: every frame past 15) | U:M5 | O:5; LogonReceived = | E17 | E17 | R7 | O:6; LogonReceived = | U:G3 | U:M4 | U:M3 |

**Pairs.** "Today" is read, not run; quickstart §2 runs every witness on the base. The empty-value witnesses are the
rows of one TEST_P, `Refusal108.Precedence_EmptyValue`, each run on a validating session (with a String-type or
Boolean field) and on a session without a validator; its teeth are M-4 (the non-validating rows), M-29 (the
validating rows) and M-28 (rows E4 to E9). The `Precedence_InboundRejectStale52` rows' teeth are M-30, the
`Precedence_PossDupLogoutUnparseable52` rows' M-16's second arm.

| Pair | Check × step | Frame | Today (read, not run) | After | NextNumIn after | Witness (RED-first) | B&L |
|---|---|---|---|---|---|---|---|
| B1 | 4 × 5a | validating; a wrong 8 and a validation fault | the validate gate's Reject | the BeginString Logout, the wait | +1 | `Refusal108.Order_BeginStringBeforeValidation` (M-8) | `B-028-1` |
| E1 | 5a, 5b × 6 | in sequence; an empty 52, or an empty field (validating: a String-type one, e.g. `58=`) with a stale 52 | Reject 10, Logout, end | Reject 4, Active | consumed | `Refusal108.Precedence_EmptyValue/SendingTime` | `B-009-3`, `L-038-1` |
| E2 | 5a, 5b × 7 | `check_comp_id` on; an empty 49 or 56, or an empty field with a wrong 56 | silent Disconnected | Reject 4, Active; the CompIDs are never judged | consumed | `…/CompId` | `B-028-1`, B-108-1 |
| E3 | 5a, 5b × 9 | Reset-mode SequenceReset with an empty field | `fromAdmin`; the reset applied | Reject 4; no `fromAdmin`; the reset not applied | kept (35=4) | `…/ResetSequenceReset` | B-108-1 |
| E4 | 5a, 5b × 10a | 34=0 and an empty field | silent ending (row 8) | Reject 4 with 45=0, Active | kept (0 is never the expected number) | `…/MsgSeqNumZero` | B-108-1 |
| E5 | 5a, 5b × 10b | above NextNumIn, no resend outstanding, an empty field | ResendRequest | Reject 4, no ResendRequest | kept | `…/TooHigh` | B-108-1 |
| E6 | 5a, 5b × 10c | 43=Y, not 35=5: an empty 122, or another empty field with a usable 122 and 52 | Reject 1 (Arm C reads an empty 122 as absent), or processed | Reject 4, 371 = the first empty field | consumed | `…/PossDupStage1` | B-108-1 |
| E7 | 5a, 5b × 10d | below NextNumIn, no 43=Y, an empty field | the too-low Logout, end | Reject 4, Active | kept | `…/TooLow` | `B-103-10` |
| E8 | 5a, 5b × 10e | below NextNumIn, 43=Y, an empty field | ignored (admin), dropped or redelivered (application) | Reject 4 | kept | `…/TooLowPossDup` | B-108-1 |
| E9 | 5a, 5b × 10f | above NextNumIn with a resend outstanding, an empty field | ignored (fixpp#537) | Reject 4; past the resend gap deadline, that deadline's Logout instead (`resend_gap_deadline_`, as at today's gate) | kept | `…/TooHighResendOutstanding` | B-108-1 |
| E10 | 5a, 5b × 11 | GapFill (123=Y) at N with an empty field | NewSeqNo applied | Reject 4; NewSeqNo not applied; the gap stays open until the peer resends, and with a resend outstanding the resend gap deadline ends the session | kept (35=4, S-R27) | `…/GapFill` | B-108-1 |
| E11 | 5a, 5b × 14, 16b | TestRequest with an empty field (`112=`, or validating `58=`), an Application registered | `fromAdmin`, then the Heartbeat | Reject 4; no `fromAdmin`; no Heartbeat | consumed | `…/TestRequest` | B-108-1 |
| E12 | 5a, 5b × 16a | Heartbeat with an empty 112 while a TestRequest is pending | answers the pending TestRequest (`classify_test_req_id_`) | Reject 4; the TestRequest stays pending | consumed | `…/HeartbeatEmpty112` | B-108-1 |
| E13 | 5a, 5b × 16c | ResendRequest with an empty field (`16=`; validating: a String-type field) | answered | Reject 4; no resend | consumed | `…/ResendRequest` | `B-103-5`, B-108-1 |
| E14 | 5a, 5b × 16d | an application MsgType, no Application, an empty field | Reject 3 (row 23) | Reject 4 | consumed | `…/UnsupportedNoApplication` | B-108-1 |
| E15 | 5a, 5b × 16d | 35=A in Active, no Application, an empty field | Reject 3 (row 24b), consumed | Reject 4 | kept (35=A, S-R27) | `…/LogonNoApplication` | B-108-1 |
| E16 | 5a, 5b × 16e | 35=A in Active, an Application registered, an empty field | delivered to `fromApp` (row 24a) | Reject 4, not delivered | kept (35=A) | `…/LogonWithApplication` | B-108-1 |
| E17 | 5a, 5b × 17 | LogonReceived, an empty field | persisted | Reject 4 | consumed | `…/LogonReceived` | B-108-1 |
| E18 | 5a, 5b × 10g | an empty field at the expected number when NextNumIn cannot advance (overflow) | silent Disconnected; the frame's call returns success (`on_inbound_active_out_of_sequence_`) | Disconnected, nothing written; the call returns `store_seqnum_overflow` (`consume_rejected_seqnum_`, as the validate gate returns today) | unchanged (overflow) | `…/Overflow` | B-108-1 |
| T1 | 6 × 7 | a stale 52 and a wrong 56 | silent ending | Reject 10, Logout, the wait | consumed | `Refusal108.Order_SendingTimeBeforeCompId` (M-9) | `B-028-1` |
| R1 | 6 × 10a | 35=3, 34=0, a stale 52 | silent ending (row 8) | Reject 10 with 45=0, Logout, the wait | kept | `Refusal108.Precedence_InboundRejectStale52/MsgSeqNumZero` | `B-041-1` |
| R2 | 6 × 10b | 35=3 above NextNumIn, a stale 52 | ResendRequest | Reject 10, Logout, the wait | kept | `…/TooHigh` | `B-041-1` |
| R3 | 6 × 10c | 35=3, 43=Y, a parseable 122, an unparseable or stale 52 | stage 1 falls through (L-509-1) or passes; processed | Reject 10, Logout, the wait | consumed | `…/PossDupStage1` | `B-041-1` |
| R4 | 6 × 10d | 35=3 below NextNumIn, a stale 52 | the too-low Logout | Reject 10, then the SendingTime Logout | kept | `…/TooLow` | `B-041-1` |
| R5 | 6 × 10e | 35=3 below NextNumIn, 43=Y, a stale 52 | ignored | Reject 10, Logout, the wait | kept | `…/TooLowPossDup` | `B-041-1` |
| R6 | 6 × 10f | 35=3 above NextNumIn with a resend outstanding, a stale 52 | ignored | Reject 10, Logout, the wait | kept | `…/TooHighResendOutstanding` | `B-041-1` |
| R7 | 6 × 17 | 35=3 in LogonReceived, a stale 52 | persisted | Reject 10, then Disconnected with no Logout (`inbound_logout_leaf_` writes nothing outside Active), as Guard (3) answers any other MsgType in LogonReceived today | consumed | `…/LogonReceived` | `B-041-1` |
| R8 | 6 × 10g | 35=3 at the expected number at overflow, a stale 52 | silent Disconnected; success | Disconnected, nothing written; `store_seqnum_overflow` | unchanged | `Refusal108.Precedence_InboundRejectStale52/Overflow` | B-108-1 |
| S1 | 10c × 10e | 35=5, 43=Y, below NextNumIn, a parseable 122, an unparseable 52 | falls through to the too-low PossDup handling (107's receipt class for a Logout) | Reject 6 (371=52); not processed; Active | kept | `Refusal108.Precedence_PossDupLogoutUnparseable52/TooLow` | `L-509-1` (closed), B-108-1 |
| S2 | 10c × 10f | the same frame above NextNumIn with a resend outstanding | falls through to 103's too-high Logout mark | Reject 6; no mark set | kept | `…/TooHighResendOutstanding` | B-108-1 |
| S3 | 10c × 10g | 35=5, 43=Y at the expected number at overflow, a parseable 122, an unparseable 52 | silent Disconnected; success | Disconnected, nothing written; `store_seqnum_overflow` | unchanged | `Refusal108.Precedence_PossDupLogoutUnparseable52/Overflow` | B-108-1 |
