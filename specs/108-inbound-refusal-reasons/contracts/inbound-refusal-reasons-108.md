# Contract: 108 — what a peer, an application, an operator and a caller observe

Every clause names the FR it serves; the cells that witness it are in C-9. "N" is NextNumIn when the frame arrives;
"at the expected number" means the frame's MsgSeqNum(34) equals N. "Consumed" means NextNumIn becomes N + 1 and is
persisted (`consume_rejected_seqnum_`, fixpp#423; not for 35=A or 35=4). Decisions D1–D19 are
[research.md](../research.md)'s; entities E-1–E-16 are [data-model.md](../data-model.md)'s.

## C-1. The Reject's shape (FR-005, FR-006, FR-007; S-R10; D1)

C-1.1. Every session Reject fixpp writes carries RefSeqNum(45). The judging table is the one the receiving session's
validate gate uses for MsgType 3: on FIXT the transport route's, else the session dictionary's; a table that does
not define MsgType 3 keeps today's shape (371, 372, 373). Otherwise the Reject carries RefTagID(371) only when it
names a tag and that table declares 371 on MsgType 3; RefMsgType(372) only when the rejected frame's MsgType is
non-empty and the dictionary declares 372 on MsgType 3; SessionRejectReason(373) only when the dictionary declares
373 on MsgType 3 and its enumeration defines the reason. The table decides, not the BeginString (S-R47): a session on
any BeginString whose table does not define MsgType 3 (`make_minimal_dictionary()`'s among them) keeps today's shape,
and an inline table that defines MsgType 3 is judged by its own declarations.

C-1.2. Text(58) (S-R48, S-R49). The shaping step writes a Text of its own only where it drops a field the site gave:
where the table does not declare 371 on MsgType 3 (the old-shape tables: FIX.4.0, FIX.4.1), or where 373 is dropped
because the enumeration does not define the reason. There the Text is the site's text where the site has one; else
the reason's QuickFIX literal (`session_reject_reason_text`, which carries the `Values.h` literal of every reason QuickFIX
C++'s `Session::generateReject` gives one, S-R49); else "Other" for reason 99 (spec D-10); and where 371 was dropped and the Reject
names a tag, "<text> (<tag>)" (no Text where there is no text to suffix). Everywhere else, a table that does not
define MsgType 3 included, the Reject's Text is the site's as today, and a site with no text writes no 58: a
departure from QuickFIX C++, which writes the reason's literal on every Reject that has one (follow-up F-10).

C-1.3. On the stock dictionaries: FIX.4.0 and FIX.4.1 — 45 and 58 only; FIX.4.2 — 373 for reasons 0 to 11, none
above (13, 14, 99 travel in Text); FIX.4.3 — 373 for 0 to 17, 99 in Text; FIX.4.4 and FIXT.1.1 — every reason fixpp
writes. These follow from each stock dictionary's Reject message and field 373's enumeration: re-derive them with
research "The documents"' recipe after any dictionary refresh; `Refusal108.RejectShape_ByBeginString` asserts them.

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

C-2.3. **Order** (FR-012): the garble and fault tests, the identity wait's end (C-4.3; S-R26, S-R31), BeginString (C-4.1), C-2.1/C-2.2, an absent CompID (C-4.5), SendingTime (Guard (3)),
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
mark). Which Rejects are written and when stays 107's. Each Reject a veto draws carries 372 = the vetoed frame's
MsgType. A veto draws no Reject on a Logout that ends the identity Logout's wait (C-4.3), on a Logout while fixpp's own
Logout is on the wire (107 R8, LogoutSent included), or on an admin MsgType, an inbound Reject included, that sequence
validation off delivers off NextNumIn (028's deliver-without-advance; F-8).

C-3.2. An in-sequence inbound Reject (35=3) in Active that passes its checks: one log record written before
`fromAdmin` (45, 371, 372 and 373 where present; Text(58)'s first 15 bytes and its length, spec D-9, D-20), then
`fromAdmin` once, never `fromApp`, consumed, nothing written, the session Active. The record's fields are read by the
one parse of the frame on every path (data-model E-7); a parse that fails writes the record with those fields absent. A veto: a Reject with 45 = the inbound
Reject's MsgSeqNum, 372=3, C-3.1's reason; still consumed; the session Active. A throw: terminal close
(`app_callback_threw`). A late parse failure with an Application in Active: the record, then the late-parse close (`close_on_late_parse_failure_`, 093 contract C-3 I-4). No
Application, or LogonReceived: the record and the advance only, whether the parse succeeds or not (spec D-19).

C-3.3. An inbound Reject is validated (validating sessions), SendingTime-checked (Guard (3)) and CompID-checked
(C-4.2); one that fails is answered by that check and does not reach `fromAdmin`. A Logout keeps its SendingTime and
validation exemptions (F-5).

C-3.4. GapFill (123=Y) at the expected number, sequence validation on: `fromAdmin` once before NewSeqNo(36) is
applied. Accepted: as today. Vetoed: C-3.1's Reject with 372=4; NewSeqNo not applied; NextNumIn = the GapFill's
MsgSeqNum + 1, persisted (a departure from C++, which leaves it at the GapFill's number; recorded); the resend state
unchanged; the session Active.

C-3.5. A vetoed Reset-mode SequenceReset: the reset not applied, NextNumIn not consumed (as today), C-3.1's reason.
Nothing consumed it: a Reset-mode SequenceReset is dispatched ahead of the sequence check (data-model E-1 step 9a),
where a GapFill passes `check_inbound` before its veto (step 11a; C-3.4).

C-3.6. At most one Reject answers any inbound frame (`Refusal108.Tc7_InboundRejectVetoed_RejectOfReject` asserts
exactly one Reject written for the vetoed inbound Reject); fixpp never answers its own write (a frame fixpp wrote; a
peer frame that copies one is the peer's, answered as any inbound Reject). Two engines whose applications
both veto every inbound Reject exchange one Reject per frame with no bound but an external one (non-amplifying;
QuickFIX does the same); disclosed.

C-3.7. **No Reject after fixpp's own Logout** (FR-025; S-R18, S-R28; data-model E-15). No Reject or
BusinessMessageReject that an IN row of this feature writes is assigned an outbound number once fixpp's own Logout
has its owner taken (`logout_in_flight_`), its ending wait armed from Active, or the session is in LogoutSent
(`own_logout_on_the_wire_()`). Each site reads the predicate at its entry, after each of the arm's own suspensions,
and as the last statement before its Reject leaf's call; a
Reject numbered before a Logout begun later reaches the wire before that Logout (the stores keep number order), which
is the order FIX 4.4 Vol. 2 p. 25 asks for. The refusal's other effects stand
(the frame is not processed; a number consumed at the expected number stays consumed). S-R56: each such site also reads, after each of
its own suspensions and as the last statement before its leaf's call, whether the session has recorded Disconnected (a
terminal `close()` begun meanwhile, or any ending); holding, it writes nothing and owes nothing. The Reset-mode veto, which suspends nowhere
before its Reject's number, does not read it (S-R60 (7), E-15). The leaves themselves
do not read it: they also serve writers outside 108 and 107's owed-claim Rejects written after Disconnected by design. Guard (3)'s site, whose refusal also ends
the session (the identity arm's rule is C-4.3), calls no ending while the predicate holds (spec D-23): the frame does not end the
session, and the ending of fixpp's own Logout (its wait, its bound, or `close()`'s) governs. 107's owed-claim Rejects keep
107's routing (they answer a peer Logout received first, so FIX 4.4 Vol. 2 p. 25's bar on the logout initiator does
not reach them: spec D-16); row 3's two-MsgType Rejects, which share the validate gate's path, are suppressed too; the CONFORMS
rows 2, 9, 11, 20, 22 and 28 are unchanged (follow-up F-7); stage 1 reads the predicate under the conditions of its
IN rows (data-model E-8: an empty or unparseable 122; an absent, empty or unparseable 52), not at its function's entry
(S-R57 (2), S-R58 (3)): an absent 122's Reject 1 (Arm C) and Arm D are written whatever it says.

## C-4. Identity (FR-010, FR-011, FR-013; S-R8; D-2, D-3; D8)

C-4.1. **BeginString** differs from the session's, in Active: a Logout whose Text names the received and the
expected BeginString, no Reject, NextNumIn advanced by one whatever the frame's MsgSeqNum and MsgType (persisted; not
`consume_rejected_seqnum_`'s rule, so 35=4 and 35=A advance too), then the
ending wait (B-105-2's bound), then the disconnect. For a frame that is itself a Logout, fixpp's Logout is its reply
Logout: no wait, the disconnect at once (S-R19). The frame is not processed: a Logout among them (no `fromAdmin`, no
reset; a departure from C++ and J, recorded).

C-4.2. **CompID** mismatch (a present 49 or 56 that differs; an absent one is C-4.5's), Active, `check_comp_id` on, any MsgType (35=3 and 35=5 included): Reject 373=9, 371 = 49
(or 56; 49 when both), 372, Text "CompID problem", consumed (not for 35=4 or 35=A, S-R27); then a Logout whose Text names
the field and the received value; the wait; the disconnect. For a 35=5 frame the Logout is the reply Logout, with no
wait (S-R19; a departure from QuickFIX C++, which waits after a wrong-CompID Logout, recorded). The frame is not
processed. `check_comp_id` off: as
today, except that C-4.5 still answers an absent CompID.

C-4.3. Both Logouts are endings of fixpp's in 107's sense. The identity arm claims a pending too-high mark at its
entry, before its first suspension (spec D-14, S-R20), so 103's bound cannot acknowledge between the arm's advance and
its writes; under `reset_on_logout` the arm holds the pending receipt from that claim, so a `close()` begun meanwhile
waits for the reset (B-104-2), except a terminal `close()` begun before the identity Logout has its MsgSeqNum: the session
is then Disconnected when the arm resumes, the arm writes nothing further and owes nothing, and the close waits only for
the arm's exit (S-R56); the identity Logout carries the claim's owed outcome (its reset under the knob unless
vetoed, its owed Reject with the stored reason, after the Logout as 107 routes it; spec D-16, S-R22) once it has its
MsgSeqNum. While fixpp's own Logout is on the wire or about to be (C-3.7's predicate, `close()`'s phase-1 Logout
included), a frame failing an identity check is absorbed: NextNumIn kept, no Reject, no Logout, the wait (or, while only
`close()`'s phase-1 Logout is in flight, the close) goes on. Today `close()`'s window ends the session at the frame there,
because Guard (2)'s `end_session_silently_` tests only `ending_in_progress_()` (C-9a recipe step 5(b), window (b3)). The
arm reads the predicate at its entry, after each of its own suspensions (the persist of its advance), and as the last
statement before its Reject leaf's call and before `send_ending_logout_`; once it holds, the arm writes nothing
further (C-3.7: no Reject is numbered after the Logout owner is taken). At each read after its own suspensions it also reads
whether the session has recorded Disconnected (S-R56: a terminal `close()` begun meanwhile, or any ending); holding, the
same. **The identity Logout's wait** (S-R26) ends at
the first peer Logout (35=5) that arrives, whatever its MsgSeqNum, or at its bound (B-105-2); then the disconnect. The
end test checks the peer Logout's identity itself, ahead of C-4.1 and C-4.2, with the checks the session runs
(BeginString always; CompIDs only with `check_comp_id` on), comparing the received views, so an absent 49 or 56 reads
as empty: a wrong identity with `check_comp_id` on, not judged with it off (data-model E-6) (S-R31):
- identity correct: processed exactly as LogoutSent's confirming Logout is (`on_inbound_logout_sent_`; 107 R7 and
  R13): the frame class from MsgSeqNum(34) and PossDupFlag(43) only (34 missing, unparseable or 0: no `fromAdmin`, no
  reset; 43=Y below NextNumIn: the reset, no `fromAdmin`; otherwise `fromAdmin` once and the reset), `fromAdmin`
  before Disconnected, the `reset_on_logout` reset unless `fromAdmin` vetoes it (a veto writes no Reject), NextNumIn
  not advanced, no SendingTime or OrigSendingTime(122) check; a throw returns `app_callback_threw` and a late parse
  failure closes the session (the late-parse close), each with no reset;
- identity wrong: not processed: no `fromAdmin`, no reset, nothing written, NextNumIn kept. TC 2(i) and 2(k) note that
  the peer's reply "likely will have incorrect" BeginString or CompIDs.

107's other waits armed from Active and
LogoutSent keep their rules (S-R32; LogoutSent: `on_inbound_logout_sent_`, no identity check, 104 DQ-14 and 107 R13). A Logout
that cannot be built or written: the session still ends Disconnected.

C-4.4. **LogonReceived**, per check (this clause is the one statement of it; C-9a recipe step 5, dimension (a)): steps
5a, 5b and 5c apply as in Active (C-2, C-4.5); step 6 writes Reject 10, then Disconnected with no Logout
(`inbound_logout_leaf_` writes nothing outside Active; pairs R7, T2); steps 4 and 7 keep today's silent ending for a
wrong BeginString or a present wrong CompID (FR-010 and FR-011 are Active rows): absorbed while
`ending_in_progress_()` holds, else Disconnected at the frame, so in `close()`'s phase-1 window it ends the session at
the frame; Guard (3)'s refusal there does not (spec D-23; pair W2's LogonReceived instance). Dimension (a)'s known positive is pair B2. The silent ending
departs from SL §4.6.4, which keeps silent termination for the initiator's Logon and otherwise asks for a Logout with
Text, and from QuickFIX C++, which answers as in Active: recorded in the departures table, follow-up F-9.

C-4.5. **An absent CompID** (FR-026; S-R33; TC 14b; data-model E-16): a frame without SenderCompID(49) or without
TargetCompID(56), in Active or LogonReceived, on every session and whatever `check_comp_id`, any MsgType (35=5
included): Reject 373=1, 371 = the absent tag (49 when both are absent), 372, Text "Required tag missing", consumed
(not for 35=4 or 35=A, S-R27), the frame not processed, the session up. It is checked after BeginString, the validate
gate and the empty value, and before SendingTime (C-2.3). A validating session (stock dictionaries) and one without a
validator write the same Reject for the same frame. A present but empty 49 or 56 is not absent: C-2.1 or C-2.2
answers it, and on a Logout, which is exempt from both, C-4.2 does. While fixpp's own Logout is on the wire: no Reject
(C-3.7), the frame consumed and not processed. One exception: a Logout that ends the identity Logout's wait is decided
by step 3a (C-4.3; data-model E-6), which runs first. Departures from QuickFIX C++ (B&L): an application MsgType from
FIX.4.2 gets Reject 1, not BusinessMessageReject 380=5; a 35=A keeps the session; a wrong BeginString is answered first;
an empty field on the same frame is answered first, with 4.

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
`open()` on the same handle, once configured, may succeed. After a refused `open()` (this one or any other) the session has no
clock, and frames fed to it (fixpp#762) do not crash the process and bring no application message to `fromApp` (S-R71); the
state they leave is fixpp#762's.
C-8.2. C-ABI 1.21 (S-R82), BREAKING, behaviour only: the observers `fixpp_session_is_established`, `fixpp_session_close`,
`fixpp_session_send`, `fixpp_session_register_callback` and `fixpp_session_register_send_callback` each gain a 1.21
clause; no symbol, signature, type, constant or `fixpp_error_t` is added. What each observes: `fixpp_session_is_established`
reads true during the identity Logout's wait, where the session had ended; `fixpp_session_send` is refused with
`session_invalid_state_for_send`'s code during that wait (B-105-2), where it met an ended session; `fixpp_session_close`
meets a session in that wait, where it met an ended one; the receive callback no longer gets a frame with an empty
value; the send callback sees the new Rejects and identity Logouts. The freeze manifest `tools/capi_freeze.sha256`
hashes the C headers' bytes, so the 1.21 clauses in `version.h` and `session.h` change it.
C-8.3. #727 (S-R64): the acceptor's validate-first Reject is numbered from the store's next outbound number, if the RED
cell reproduces (else no change). On a persistent store the number is read alone, before the Reject, and at each
connection; NextNumIn and the next Logon's own hydration are unchanged. A failed read writes nothing and ends the arm
Disconnected with the store's error; a close() or stop begun during the read leaves the Reject unwritten.
C-8.4. The inbound Reject's record goes through the session logger at every occurrence (spec D-9), its format string
registered, its arguments within the record's `k_max_args`: 45, 371 and 373 as numbers when present and numeric (every byte a
digit and the value within 64 bits; S-R54), as an empty inline string when absent and as their first 15 bytes inline
otherwise, a value out of the 64-bit range included (so an absent field never reads as a received 0, a value 371 and
373 can carry); Text's length as a number; 372 and Text's
first 15 bytes inline (`ArgValue::from_inline` keeps 15 bytes; the length tells an operator the Text was cut; spec
D-20). Disclosed in B-108-2.

## C-9. The class table with its cells

New cells live in `tests/session/test_108_inbound_refusal_reasons.cpp` (suite prefix `Refusal108`) or
`tests/wire/test_108_validator_value_checks.cpp` (suite `ValueChecks108`). Every cell carries its **kind** and its
**base reading** at `43b56978` (read, not run; quickstart §2 runs them):
- **RED-first**: fails on the base for its row's reason; GREEN on the branch; RED again under its mutant (quickstart §4).
- **pin**: passes on the base and must keep passing with assertions unmodified (FR-022), existing or new.
- **control**: passes on the base; its teeth are the named mutant, not the base.
- A compound label names a kind per part: "RED-first on its precondition; a control for X" makes the precondition's
  assertions RED-first on the base and X's assertions a control whose teeth are the named mutant; "RED-first for some
  instances, pins for the rest" labels each TEST_P instance as the cell's text says.
The cells that pin today's behaviour of an IN row and must move are found by quickstart §1's recipes.

| # | Disposition | Cell | Kind (base reading) |
|---|---|---|---|
| 1 | CONFORMS | `CapiC7Witness.Row2_A35NotThirdFrameInActiveIsDisregarded` (`tests/capi/inbound_frame_dispositions_c7_witness_test.cpp`) | pin |
| 1a | CONFORMS (invariant) | none: a session whose `open()` refused never reaches Active | — |
| 1b | CONFORMS | `TooHighLogoutState103.Acking_InSequenceFrameDrained_NextNumInUnchanged` (`tests/session/test_103_too_high_logout_state.cpp`) | pin |
| 2 | CONFORMS | `CapiEstablishedMalformedFrame.D5_MismatchAfter34_RejectedAndConsumed` (`tests/capi/length_data_logon_refusal_test.cpp`) and `tests/session/unparseable_frame_disposition_test.cpp`'s Active Reject cells; new `Refusal108.Row2_PairFaultKeepsReason5` (D-7's faulting shape) | pin (base: 5, 371 = the Length) |
| | | `Refusal108.Scan_EmptyLengthAndEmptyData_ReadWithoutFault` (`95=<SOH>96=<SOH>`, D-7's non-faulting shape: it asserts only what holds on both trees, that the scan records no fault, no Reject 5 names 95 and the garbled-frame count does not move; quickstart §2.3, S-R36) | pin (base: no fault) |
| 3 | CONFORMS | the 101 two-MsgType cells (`tests/session/test_101_one_msg_type.cpp`) | pin |
| 4 (OUT half: 35=5) | OUT | new `Refusal108.Validating_LogoutWithEmptyOrUndefinedField_ProcessedAsLogout` (FR-009, F-5) | pin (base: processed as a Logout) |
| 7 (OUT half: 35=5) | OUT | new `Refusal108.LogoutStaleSendingTime_ProcessedNoReject10` (FR-009, F-5) | pin (base: processed, no Reject 10) |
| 4 / 4b (empty 35, S-R17) | IN (non-validating) | `Refusal108.EmptyMsgType_Validating_Reason11` | pin (base: Reject 11, no 371) |
| | | `Refusal108.EmptyMsgType_NonValidating_Reason4_371Is35` | RED-first (base: dispatched by an empty MsgType, no Reject 4) |
| 4 | IN | `ValueChecks108.EmptyValue_EveryType_Reason4`, `ValueChecks108.BadFormat_Reason6`, `ValueChecks108.Boolean43X_FormatBeforeEnum_Reason6` | RED-first (base: 5, or accepted for the String-like types) |
| | | `ValueChecks108.OrderPerField_FirstFaultDecides` (a defined-elsewhere tag with a bad value) | RED-first (base: membership first, 2) |
| | | `ValueChecks108.UndefinedEmpty_Reason4` (a tag the dictionary does not define, with an empty value; spec D-8) | RED-first (base: membership first, 0; teeth M-5) |
| | | `ValueChecks108.DecimalOverflow_Reason5` (D-18) | control (base: 5 through the "T009a" remap; teeth M-21) |
| | | `Refusal108.EmptyMsgSeqNum_Validating_Reason4_45Is0` (C-2.4: a validating session's `34=`: Reject 4, 371=34, 45=0, nothing consumed) | RED-first (base: Reject 5, 371=34, 45=0, nothing consumed; teeth M-54) |
| | | `Refusal108Tc14.Tc14_Validating` (TEST_P over FIX.4.2, FIX.4.4, FIXT.1.1: 14d, 14e, 14f with 45, 371, 372, 373, 58 and NextNumIn) | RED-first for 14d and 14f; the 14e sub-case is a pin (base: 5) |
| 4b | IN | `Refusal108Tc14.Tc14d_NonValidating` (TEST_P over the three versions), `Refusal108.Row4b_FirstEmptyInWireOrder` | RED-first (base: accepted and processed) |
| | | `Refusal108.Row4b_LogoutExempt` | control (base: processed as a Logout; teeth M-22) |
| | | `Refusal108.Scan_EmptyLengthAndEmptyData_Reason4` (`95=<SOH>96=<SOH>` on a session without a validator: Reject 4, 371=95, consumed; D-7; S-R36) | RED-first (base: no fault, the frame reaches dispatch; teeth M-4) |
| | | `Refusal108.EmptyMsgSeqNumOnly_NonValidating_Row8Ending` (C-2.4: a frame whose only empty field is 34 on a session without a validator keeps row 8's ending, F-1) | pin (base: row 8's silent ending) |
| | | `Refusal108.EmptyFramingField_NeverReason4` (C-2.4: an empty 8, 9 or 10 is the framer's; no Reject 4 is written) | pin (base: garbled, nothing written) |
| 5 | IN | `Refusal108.Tc2i_BeginStringMismatch_LogoutWaitDisconnect` (its first assertion: the garbled-frame count did not move, quickstart §2.4's precondition), `Refusal108OrderBeginString.Order_BeginStringBeforeValidation` | RED-first (base: silent Disconnected; the order cell's base: the validate gate's Reject) |
| | | `Refusal108.Tc2i_WrongBeginStringLogout_ReplyNoWait_NotProcessed` (S-R19: the reply Logout, the disconnect with no wait; spurious-hit arm M-27) | RED-first (base: silent Disconnected) |
| | | `Refusal108Tc2iAdvance.Tc2i_BeginStringMismatch_AdvancesWhatever34And35` (S-R55 (7): a Reset-mode SequenceReset at N, a Heartbeat at N + 5 and one at N - 1, each with a wrong BeginString: the Logout, NextNumIn N + 1; teeth M-10) | RED-first (base: silent Disconnected, NextNumIn kept) |
| | | `Capi108.InRangeBeginStringMismatch_IdentityLogoutWhileEstablished` (`tests/capi/inbound_frame_dispositions_c7_witness_test.cpp`; S-R55 (9): through the C ABI, the identity Logout with its Text, `fixpp_session_is_established` true after it, the frame not delivered) | RED-first (base: no Logout, the session ended at the frame) |
| 6 | IN | `Refusal108.Tc2k_CompIdMismatch_Reject9With371_Logout`, `Refusal108.Tc2k_BothWrong_371Is49`, `Refusal108ClaimsMark.IdentityLogout_ClaimsPendingMark` (FR-013; a CompID and a BeginString instance, since step 0a claims for both kinds) | RED-first (base: silent Disconnected) |
| | | `Refusal108.Tc2k_Logout_Reject9_ReplyNoWait_NotProcessed` (S-R19; spurious-hit arm M-27) | RED-first (base: silent Disconnected) |
| | | `Refusal108Tc2kNotConsumed.Tc2k_SequenceResetAndLogon_NotConsumed` (TEST_P over a GapFill, a Reset-mode SequenceReset and a 35=A at N with a wrong 56: Reject 9, the Logout, NextNumIn kept; S-R27) | RED-first (base: silent Disconnected) |
| 6a (absent CompID, S-R33) | IN | `Refusal108AbsentCompId.AbsentCompId_Reason1_StaysUp` (TEST_P: 49 absent, 56 absent, both; a Heartbeat, a NewOrderSingle, a Logout; `check_comp_id` on and off; with and without a validator; Active and LogonReceived. Each asserts Reject 1 with 371 = the absent tag (49 when both), 45, 372, NextNumIn per C, no `fromAdmin` or `fromApp`, the session up, and that the two session kinds wrote byte-identical Rejects, 52 aside; teeth M-38) | RED-first for the sessions without a validator and for 35=5 on both kinds (base: `check_comp_id` on, silent Disconnected; off, processed); the validating non-Logout instances are pins (base: the gate's Reject 1, E-16) |
| | | `Refusal108.AbsentCompId_EmptyCompIdLogout_Reject9` (a Logout with `56=` present and empty: row 6's Reject 9 and the reply Logout, not row 6a's 1) | RED-first on its precondition (row 6's reason; base: silent Disconnected); a control for step 5c's presence test, teeth M-39 |
| 5, 6 (the identity wait, S-R26, S-R31) | IN | `Refusal108IdentityWaitWrong.IdentityWait_WrongIdentityLogout_EndsUnprocessed` (TEST_P over waits armed by a BeginString and by a CompID failure: after the identity Logout, a peer Logout with the wrong BeginString, with a wrong CompID, and, with `check_comp_id` on, without 56 (step 3a reads the absent 56 as an empty, wrong view, E-6; FR-026 does not answer it), each also off NextNumIn and with 34=0; each ends the wait at once, with `fromAdmin` not called, no reset with `reset_on_logout` on, nothing written and NextNumIn kept; its budget is derived from `logout_disconnect_timeout_ms`; teeth M-33, M-37) | RED-first on its precondition (rows 5 and 6: the identity Logout is written; base: the identity failure ended the session silently, so every step-3a assertion holds trivially there); a control for step 3a, teeth M-33, M-37 |
| | | `Refusal108IdentityWaitCorrect.IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent` (TEST_P over waits armed by a BeginString and by a CompID failure, `reset_on_logout` on and off, and the frame classes, plus a BeginString-armed wait with `check_comp_id` off and a peer Logout without 56 (correctly identified: step 3a does not judge CompIDs there, and FR-026 does not answer it, E-6): a correctly identified peer Logout at NextNumIn ends the wait at once with `fromAdmin` called once and the reset only with `reset_on_logout` on, and NextNumIn not advanced, which step 8's in-sequence route would advance; 34=0: no `fromAdmin`, no reset; 43=Y below NextNumIn: the reset, no `fromAdmin`; a `fromAdmin` veto: no reset, no Reject; teeth M-33, M-36) | RED-first on its precondition (rows 5 and 6: the identity Logout is written; base: the identity failure ended the session silently, with no `fromAdmin` and no reset); a control for step 3a, teeth M-33, M-36 |
| | | `Refusal108.SendingTimeWait_WrongCompIdLogout_Absorbed` (107's wait after Guard (3)'s Logout: a wrong-CompID peer Logout is absorbed and the wait runs to its bound, as today) | pin (base: absorbed through `end_session_silently_`) |
| | | `Refusal108.LogoutSent_WrongCompIdConfirmingLogout_Processed` (LogoutSent: a wrong-CompID Logout confirms `close()`'s Logout, gets `fromAdmin` and the reset under the knob; 104 DQ-14, 107 R13) | pin (base: processed) |
| | | `LogoutWait105.Absorbed_CompIdMismatch_ThenAppMessageAndPeerLogout` (`tests/session/test_105_logout_wait.cpp`; a wait armed from Active absorbs a CompID mismatch, S-R32) | pin (base: absorbed) |
| | | `Refusal108DoesNotFit.IdentityLogout_DoesNotFit_StillDisconnected` (C-4.3's last sentence; research R4; S-R36, S-R55 (10). Configured CompIDs long enough that the BeginString identity Logout cannot be built: nothing written, NextNumIn N + 1, Disconnected. A received SenderCompID(49) long enough that the CompID identity Logout's Text does not fit: Reject 9 written, NextNumIn N + 1, then Disconnected) | RED-first (base: silent Disconnected, NextNumIn kept, nothing written) |
| | | `Refusal108.Identity_AdvanceWakesBound_Reject9ThenOneLogout` (a pending too-high mark whose number the identity advance passes, with a store whose persist suspends: one Reject 9, one Logout, the bound acknowledges nothing; D-14) | RED-first (base: silent Disconnected) |
| | | `Refusal108.Identity_ClaimHoldsReceipt_CloseWaitsForReset` (`reset_on_logout` on, an unvetoed pending mark, a CompID failure, `close()` begun while the identity Logout's store call is held, then the claim's `reset_to` held: `close()` waits for the reset; teeth M-52's second arm) | RED-first (base: silent Disconnected, no reset) |
| | | `Refusal108TerminalCloseInPersist.Identity_TerminalCloseDuringAdvancePersist_WritesNothing` (S-R56: `reset_on_logout` on, an unvetoed pending mark, a Heartbeat at N with 49=XX, the arm's advance persist held. `/TerminalClose`: `close(terminal)` begun during the hold: after the release nothing written, NextNumOut unchanged, NextNumIn N + 1, no reset, `close()` returned. `/NoClose`: the same window with no close: Reject 9, the identity Logout, the claim's reset) | `/TerminalClose` RED-first (base: on its precondition, no persist to hold; at Phase 9's code, Reject 9 written after `close()`'s Disconnected); `/NoClose` control; teeth M-56 |
| | | `Refusal108.IdentityFailureDuringWait_Absorbed` (a wait armed from Active) and `Refusal108.Identity_GiveUpLogoutInFlight_Absorbed` (the liveness give-up's Logout write held by a store whose persist suspends) | control (base: absorbed, nothing written: `end_session_silently_` returns while `ending_in_progress_()` holds, and it holds in both windows, C-9a recipe step 5(b); teeth M-11). Both send their frame at NextNumIn and assert NextNumIn and its persisted value unchanged: with E-6 step 0 deleted, step 1 advances and persists, step 1b's re-read then stops the arm, and `send_ending_logout_` would absorb anyway, so NextNumIn is M-11's only observable in these windows |
| | | `Refusal108CloseLogoutInFlight.Identity_CloseLogoutInFlight_Absorbed` (TEST_P: a wrong BeginString and a wrong 56, each on a Heartbeat at NextNumIn and on a Logout, while `close()`'s phase-1 Logout is held in flight by a store whose persist suspends, C-9a's window (b3) rig. Asserted before the store is released: nothing written, NextNumIn kept, no Disconnected at the frame, and for the Logout no `fromAdmin` (an Application that counts it) and no reset (`reset_on_logout` on); then the close's own ending. Its post-persist instance: the frame first, at NextNumIn with a wrong 56, its advance's persist suspended, `close()` begun then: no Reject 9 and no identity Logout; and the same with a wrong BeginString: no identity Logout and no Disconnected at the frame, the only observable there, since the Logout leaf writes nothing while the owner is held) | RED-first (base: Guard (2)'s `end_session_silently_` records Disconnected at the frame, because only `close()`'s phase 1 holds the owner and `ending_in_progress_()` is false; teeth M-23); both post-persist instances are RED-first (on the base, on their precondition: its silent ending makes no persist to hold; the wrong-56 one also RED at Phase 8b's code, Reject 9 written after close()'s Logout); teeth M-44 for both. The windows are re-derived by C-9a recipe step 5(b) |
| 7 | IN | `Refusal108.InboundReject_SendingTimeChecked`, `Refusal108OrderSendingTime.Order_SendingTimeBeforeCompId` | RED-first (base: 35=3 exempt; CompID first and silent) |
| 8 | OUT | `ConnectionClose105.PumpSilentEnding_MsgSeqNumZero_PeerSeesEofAtOnce` (`tests/session/test_105_connection_close.cpp`) | pin |
| 9 | CONFORMS | `PossDupValidationTest.ArmC_MissingOrigSendingTime` (`tests/session/test_inbound_poss_dup_validation.cpp`) | pin |
| 10 | IN | `Refusal108.PossDup_Malformed122_Reason6` | RED-first (base: 1) |
| | | `Refusal108.PossDup_Empty122_Reason4` (E-8's empty 122 on a PossDup Logout, which stage 1 answers) | RED-first (base: 1, empty read as absent) |
| | | `Refusal108.PossDupLogout_EarlierEmptyField_Empty122_Reason4` (a PossDup Logout carrying `58=` before an empty 122, so `first_empty_tag` names 58) | RED-first (base: 1; teeth M-34) |
| 11 | CONFORMS | `PossDupValidationTest.ArmD_OrigSendingTimeAfter52` | pin |
| 12 | IN | `Refusal108.PossDupLogout_Unparseable52_Reject6_StaysActive`, `Refusal108.PossDupLogout_Empty52_Reject4`, `Refusal108.PossDupLogout_Absent52_Reason1`, `Refusal108.PossDupLogout_EarlierEmptyField_Empty52_Reason4` (`58=` before an empty 52) | RED-first (base: falls through, processed as a Logout; the last one's teeth M-34) |
| 13 | CONFORMS (reply) | `CapiC7Witness.Row6_TooLowHeartbeatWithoutPossDup_EndsTheSessionWithTheTooLowLogout` and the 107 too-low cells (`tests/session/test_107_too_low_peer_logout.cpp`) | pin |
| 13 | IN (1409) | `Refusal108TooLowLogout.SessionStatus1409_OnFixt_TooLowLogouts` (TEST_P whose rows are quickstart C-6's site manifest: one row per Logout write the caller census reaches), `Refusal108.SessionStatus1409_TomlKey` | RED-first (base: no option, no 1409; the key unknown) |
| | | `Refusal108TooLowLogout.SessionStatus1409_Off_ByteIdentical` | pin (base: no 1409; teeth M-14 second arm) |
| | | `Refusal108TooLowLogout.SessionStatus1409_Fix44_Absent` | control (base: no 1409; teeth M-14 first arm) |
| | | `Refusal108.SessionStatus1409_OtherLogouts_Absent` (C-7.2's last sentence: the resend gap deadline's Logout and the reply at NextNumIn) | control (base: no 1409; teeth M-14 third arm) |
| | | `Refusal108.SessionStatus1409_DoesNotFit_StillEnds` (CompIDs at which the Logout fits its buffer without 1409 only: not sent, the session ends) | RED-first (base: written without 1409) |
| 13a | CONFORMS | `ResendStateReconnect103.Control_FreshSession_TooHighFrameDrawsTheSameResendRequest` (`tests/session/test_103_resend_state_reconnect.cpp`); the branches handled first (data-model E-1 10b1, 10b2): `Capi537Witness.GapOpeningHeartbeat_AnswersTheTestRequest`, `TooHighResendRequest103.Arm1_NoResendOutstanding_AnsweredThenOneResendRequestFromN` (`tests/session/test_103_too_high_resend_request.cpp`) | pin |
| 13b | CONFORMS | `Capi537Witness.SecondTooHighFrame_IsIgnored` (`tests/capi/recovery_liveness_capi_witness_test.cpp`); the branches handled first (E-1 10f, 10g, 10h): `Capi537Witness.GapHeartbeat_AnswersTheTestRequest` and both instances of `SecondTooHighResendRequestAndLogout` (`tests/session/test_537_second_too_high.cpp`) | pin |
| 13c | CONFORMS | `Capi537Witness.Deadline_TooHighApplicationFrames_Logout` and `GapDeadlineOutOfSequenceSite.FrameAtTheBoundDrawsTheLogoutThenTheWaitEndsAtItsBound` (`tests/session/test_537_gap_deadline.cpp`); for 107's receipt class, `LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` (`tests/session/test_105_logout_wait.cpp`) | pin |
| 14 | CONFORMS | `CapiC7Witness.Row6_TooLowPossDupTrafficKeepsTheSessionUp`; with sequence validation off, `ValidationOff107.PossDupLogoutBelow_Ignored_StaysActive` and `ValidationOff107.PossDupLogoutAbove_EndsAndResets` (`tests/session/test_107_too_low_peer_logout.cpp`) | pin |
| 15 | CONFORMS | `Capi537Witness.Control_SequenceNumberOverflow_EndsTheSessionAndClosesTheConnection` | pin |
| 16 | OUT | `ConnectionClose105.PumpSilentEnding_TestReqIdMismatch_PeerSeesEofAtOnce` | pin |
| 17 | IN | `Refusal108.AdminVeto_ReasonFromError` (TestRequest vetoed with `wire_field_value_out_of_range` → 5, no Heartbeat), `Refusal108.AdminVeto_UnmappedError_Reason99`, `Refusal108.RejectShape_ByBeginString` (C-1.3 on FIX.4.0 to FIXT.1.1) | RED-first (base: 373=3; 371/372/373 on every BeginString) |
| | | `Refusal108.PublicBuildRejectWithText_ByteIdentical` (C-1.6) | pin (base: today's bytes; teeth M-26) |
| | | `ValueChecks108.ReasonMap_FormatIs6_Default99` (FR-006: `wire_invalid_field_format` maps to 6; an error the map does not name maps to 99, never 3; `wire_field_value_truncated` still maps to 6, C-2.4's precision-loss edge, whose validator path is unreachable with the configured decimal type, so the map is its witness; the `wire_field_value_empty` → 4 arm asserted at the head only; S-R36) | RED-first (base: the default is 3; teeth M-3) |
| 18 | IN | `Refusal108.Tc7_InboundReject_FromAdminOnce_Logged`, `Refusal108.Tc7_InboundRejectVetoed_RejectOfReject` (both with an Application whose `fromApp` counts calls, and both assert `fromApp` is not called; teeth M-31), `Refusal108.InboundReject_EmptyRefusedBeforeFromAdmin` (validating and not) | RED-first (base: no `fromAdmin`, no record, 35=3 exempt from the gate) |
| | | `Refusal108.Tc7_InboundReject_LongText_PrefixAndLength` (a Text longer than 15 bytes: the record holds its first 15 bytes and its full length; teeth M-35), `Refusal108InboundRejectNoDelivery.InboundReject_NoApplication_Logged` (TEST_P: Active with no Application, and LogonReceived), `Refusal108InboundRejectLateParse.InboundReject_LateParseFailure_RecordFieldsAbsent` (TEST_P: no Application, the record with its fields absent and the session up; an Application in Active, the record then the late-parse close (`close_on_late_parse_failure_`, 093 contract C-3 I-4); the late-parse-failure rig of `TooLowPeerLogout107.LateParseFailure_NoReset`), `Refusal108InboundRejectRecord.InboundReject_Record_AbsentVsZeroVsNonNumeric` (TEST_P on a Reject that parses, C-8.4's encoding: 371 and 373 absent, the record holds an empty inline string for each; 371=0 and 373=0, the number 0 for each; 373=X, the inline "X"; teeth M-55) | RED-first (base: no record) |
| | | `Refusal108.InboundReject_NoMsgType3InDictionary_Reject11` (S-R54 (2): a validating session whose dictionary defines no MsgType 3 answers a well-formed Reject at N with Reject 45=N, 372=3, 373=11, NextNumIn N + 1, Active) | pin of the head's answer (base: 35=3 exempt, nothing written) |
| | | `ValidateGateLogonArm.Row_F_InboundReject_ValidatedLikeAnyFrame` (`tests/session/test_validate_gate_logon_arm.cpp`; S-R55 (1): a valid Reject on the validation test dictionary draws nothing, Active) | pin (base: 35=3 exempt, nothing written) |
| | | `ValidateGateLogonArm.Row_F_InvalidInboundReject_Reject2Naming44` (S-R55 (1): a Reject without RefSeqNum(45) carrying Price(44) draws Reject 45=2, 371=44, 372=3, 373=2, Active) | RED-first (base: nothing written) |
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
| | | `IdentityFirst106.ValidateFirst_Acceptor_NextLogonResets_727` and `…_RefusedLogonResets_727` (a refused Logon leaves the next Logon its own reading of the store's numbers, 029 C2.4) | RED-first (base: #727, no frame) |
| | | their `_OutOne` twins (the store's next outbound number is 1) | control (teeth: `hydrated_` latched by the branch for the Refused one; D14's first letter, `ensure_hydrated_`, for the Next one) |
| | | `IdentityFirst106.ValidateFirst_Acceptor_RefreshOnLogon_SecondConnection_727` | RED-first (base: no frame at the second connection) |
| | | `IdentityFirst106.ValidateFirst_Acceptor_OutboundReadFails_727` | RED-first (base: no read, the Reject written, NotConnected) |
| | | `LogonCloseDuringSuspension.AcceptorCloseDuringHydrateBuildsNoValidateFirstReject` (`tests/session/test_session_plaintext_roundtrip.cpp`) | RED-first (base: no read before the Reject, so close() is never posted) |
| #745 | IN | `Refusal108.Open_NullClock_ClockNotSet` | RED-first (base: open succeeds) |
| | | `Refusal108.Open_ClockOverrideOnly_Succeeds` | control (base: succeeds; teeth M-15's second arm) |
| | | `Refusal108.RefusedOpen_ClockSet_NoApplication_FramesDoNotCrash`, `_ClockSet_WithApplication_`, `_NoClock_NoApplication_`, `_NoClock_WithApplication_` (S-R71: the refusal asserted, then a Logon, an order and a Heartbeat in a child process; it exits cleanly and `fromApp` ran for none) | `_ClockSet_`: pin (base: survives); `_NoClock_`: RED-first (base: open succeeds); teeth M-15's third to fifth arms |
| | | `Refusal108.RefusedOpen_NoClock_Logouts_DoNotCrash` (S-R72: the same, with a Logout above, at and below NextNumIn behind the Logon, each in its own child process) | RED-first (base: open succeeds; teeth M-15's sixth to ninth arms) |
| FIXT11 1409 | IN | `Refusal108.InboundLogon1409Is9_ValidatingFixt_Accepted` | RED-first (base: Reject 5) |
| S-R18 (FR-025) | IN | `Refusal108OwnLogoutOnWire.OwnLogoutOnWire_NoReject` (TEST_P over E-15's sites, each sub-case run in each window C-9a recipe step 5(b) derives: a wait armed from Active, the liveness give-up's Logout write, and `close()`'s phase-1 Logout; every sub-case asserts no Reject and no BusinessMessageReject reaches the store or the transport. The stale-52 sub-case also asserts, before the window's store is released, no Disconnected at the frame (spec D-23: Guard (3)'s site calls no ending while the predicate holds), and runs in LogonReceived with `close()`'s Logout in flight too; base in `close()`'s window: Reject 10, then `send_ending_logout_`, whose leaf writes nothing with the owner held, records Disconnected at the frame; teeth M-42), and as `Stale52_CloseDuringRejectStore` (S-R59 (2): Reject 10 numbered and its store call held, `close(graceful)`'s Logout store call held behind it, released in order: the Reject, then the Logout, no ending at the frame; base: Disconnected at the frame). Sub-cases and their base readings: a validating session's empty Int field (base: Reject 5 written); row 3's two-MsgType frame (base: Reject 13 or 14 written); a stale 52 on a Heartbeat (base: Reject 10 written); the admin veto of a TestRequest (base: Reject 3 written); the Reset-mode veto (base: Reject 3 written); the unsupported MsgType, undefined and defined (base: Reject 3 written); row 24b's 35=A with no Application (S-R60 (7); base: Reject 3 written); stage 1 on a Heartbeat with 43=Y and a malformed 122 (base: RC#1's Reject 1 written); stage 1 on a PossDup Logout at NextNumIn with an empty 122, in windows (b2) and (b3) only (base: Arm C's Reject 1 written, the empty value read as absent; after, E-8's Reject 4 is withheld; in (b1) step 8 takes the 35=5 before stage 1 on the base and after, `=`) | RED-first for those sub-cases (base: the Reject is written) |
| | | the same TEST_P's sub-cases whose site the base never reaches: the empty value on a session without a validator (base: no arm, nothing written); an absent 56 (step 5c; base: Guard (2)'s silent ending, nothing written); an inbound Reject's veto and its SendingTime failure (base: 35=3 exempt, no `fromAdmin`); the GapFill veto (base: no `fromAdmin`) | control (teeth M-25) |
| | | `Refusal108.OwnLogoutOnWire_Stage1ConformsControls` (the same rig, window (b3); each asserts that the Reject IS written: a Heartbeat at NextNumIn with 43=Y and an absent 122 draws Arm C's Reject 1 (row 9); one with a 122 later than its 52 draws Arm D's Reject 10, then Disconnected at the frame (row 11); FR-025's stage-1 reads are conditions on its IN rows (C-3.7), not made at the function's entry; F-7) | control (base: the same; teeth M-45) |
| S-R28 (FR-025) | — | `Refusal108.RejectNumberedBeforeLogout_CloseDuringStore` (a validating session's empty Int field draws a Reject whose store suspends; `close()` begins during that suspension: the Reject's 34 is below the Logout's, and the Reject reaches the transport first) | pin (base: the same order; teeth M-32) |
| SC-010 | — | `Refusal108.FixppPair_NoRejectOfOwnReject` (TEST_P over FIX.4.0 to FIXT.1.1: two validating fixpp sessions exchange every Reject kind this feature writes, and the cell calls the receiving route's validator directly on each written Reject; the FIXT.1.1 case also runs with FIX50SP2 as the session dictionary and FIXT11 as the transport); `Refusal108.RejectShape_Fixt_SessionDictionaryWithItsOwnMsgType3_JudgedByTransport` (S-R79 (3): control, teeth M-20) | RED-first (base: a FIX.4.0 Reject carries 371, 372 and 373, which FIX.4.0's table does not declare on MsgType 3) |

## C-9a. The precedence grid (FR-022; regenerated at Gate A round 2, at round 3 from E-1's branch-level leaves, at round 4 with one row per outcome, at round 5 with dimension (b) read per window, and at Phase 1 cell by cell with the helpers' branches, S-R45)

A check this feature adds or moves can refuse a frame before a later step sees it. The grid crosses every such check
with every later step of data-model E-1, so a pair with no disposition is visible as an empty cell; an empty cell
fails the gate.

**Recipe** (re-run it whenever E-1 changes; the grid below is its output, not a list kept by hand):
1. **Columns**: every E-1 step whose "Change" cell is not "—" and whose test refuses or diverts a frame the base did
   not refuse or divert there: a new test (3a, 5b, 5c), a moved test (4, 7; 6 moves ahead of 7 and 8), or a test whose
   refusal set grows (5a: 35=3 validated, the String-type and Boolean empty values, Boolean syntax; 6: 35=3 checked;
   10c: the 52 leg; 11 and 13: a `fromAdmin` veto). An E-1 step whose change only moves a reason (16d) is not a column:
   it refuses nothing new.
2. **Rows**: every E-1 leaf, in E-1's order, as E-1's derivation recipe gives them: the branches of each sub-arm
   (10b1a to 10b4, 10c1 and 10c2, 10d to 10q) and the MsgType branches (9a to 16e), not the guard that routed a frame
   there, and the endings of the helpers those branches await or call (data-model E-1, "The helpers' branches"; S-R45).
   **One row per outcome**: a leaf whose Answer cell names more than one outcome the frame, the session's state
   or a knob selects is one row per outcome, a called helper's session-ending outcome included
   (`answer_pending_test_request_`'s `mismatch`), and so is the Application-present/absent split. Outcomes selected
   only by an Application callback's result or a fault are not rows (E-1's recipe, classes (i) to (iii)): every column
   refuses before they are reached. Known positives: rows 10b1m and 10m2; and, for the helpers' branches, row 10hc,
   which `TooHighLogoutState103.SecondTooHighLogoutWhilePending_IgnoredOneBoundAckPastTheFirstS` reaches on the base and
   the grid before S-R45 lacked. A grid without them is broken.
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
   C++'s `generateReject` parity); a validate-gate refusal (5a, 5b, 5c) runs `resend_gap_deadline_` first, as today.
5. **Dimensions**: each cell is read again (a) in LogonReceived, where steps 4 and 7 answer with the silent ending
   (C-4.4); (b) in each window in which fixpp's own Logout is on the wire, below; and (c) for column 5c, with
   `check_comp_id` on and off. A cell whose answer, ending, processing or NextNumIn moves under a dimension gets its own
   pair id, written in the cell as "LR: …" or "W: …". Known positive for (a): B2.

   **(b), per window (Gate A round 5).** Derive the windows from the writers of the Logout owner
   (`git grep -n 'logout_in_flight_ = true' -- src/session`; a run that does not report the write inside
   `run_logout_phase1` is broken) and from the wait armed from Active. Classify each hit by its enclosing function:
   - `inbound_logout_leaf_`'s write runs inside a frame's dispatch for every caller but one (its callers: `git grep -n 'inbound_logout_leaf_(' --
     src`; for `acknowledge_peer_logout_`, its own callers: `git grep -n 'acknowledge_peer_logout_(' -- src`), and the pump finishes a frame before it starts the next, so a later frame finds the wait armed from Active
     or the session Disconnected: window (b1). Its R-1 caller writes under the give-up's owner: window (b2).
   - the one caller outside a frame: the 103 bound's acknowledgement (`acknowledge_peer_logout_`, called from
     `run_peer_logout_bound_`) writes the owner from a detached coroutine, but the bound sets the mark to `acking` before
     the call, and class-table row 1b drains every frame while the mark is `acking`, so no E-1 step runs in that window.
   - `decide_give_up_`'s write takes the owner and enters the ending write (`enter_ending_write_`, kind r1), so the
     ending wait is `writing` from Active: window (b2).
   - `run_logout_phase1`'s write (`close()`'s phase 1, from Active or LogonReceived) touches no `ending_wait_`:
     window (b3).
   - LogoutSent opens no window here: after its state read, `on_inbound_active_` hands a LogoutSent frame to
     `on_inbound_cold_`, which calls `on_inbound_logout_sent_`, so no E-1 step runs for it.

   | Window | `ending_in_progress_()` | the wait `armed` | `logout_in_flight_` | `own_logout_on_the_wire_()` |
   |---|---|---|---|---|
   | (b1) a wait armed from Active | true | true | true | true |
   | (b2) the liveness give-up's Logout write | true | false (`writing`) | true | true |
   | (b3) `close()`'s phase-1 Logout | false | false | true | true |

   Re-derive the columns from `ending_in_progress_()` and `own_logout_on_the_wire_()` in
   `include/fixpp/session/session.hpp`. The base's reading at a row follows from the predicate its leaf reads (re-derive
   each from the leaf's source):
   - a silent ending (`end_session_silently_`: Guard (2), Guard (4) and `answer_pending_test_request_`'s `mismatch`;
     `git grep -n 'end_session_silently_(' -- src/session`) reads `ending_in_progress_()`. In (b1) and (b2) it absorbs:
     nothing written, NextNumIn not advanced (at 16am, advanced by `check_inbound` and not persisted, since the
     mismatch returns before the persist). In (b3) it records Disconnected at the frame.
   - an R-2 ending (`send_ending_logout_`, after the site's own Reject if it writes one: Guard (3), Arm D for a frame other
     than 35=5, 10e1's deadline Logout, 10p's too-low Logout) reads `ending_in_progress_()`. It absorbs in (b1) and
     (b2). In (b3) its leaf writes nothing (the owner is held) and arms no wait, so it records Disconnected at the frame.
   - step 8 reads `armed`: in (b1) it takes every 35=5 past step 7; in (b2) and (b3) a 35=5 goes on to its leaf.
   - the too-high Logout's immediate acknowledgement reads `logout_in_flight_` (`on_inbound_active_too_high_logout_`):
     in (b2) and (b3) a frame of 10b3a or 10ha takes 10b3b or 10hb, processed at the frame.
   - `on_inbound_active_logout_` (row 12) reads no window predicate before it processes: `fromAdmin`, Disconnected and
     the reset under the knob, its reply unwritten (the owner is held).
   - 107's receipt sub-arm reads `absorbs && ending_in_progress_()`: its validation-on callers (10e2, 10o) absorb in
     (b2) and process in (b3); its validation-off callers (10i, 10l) pass `absorbs` false and process in both.
   - a Reject the base writes at a row is written in every window (107 R8 reaches only 107's sites), so it does not
     depend on the window.

   After 108, in every window: a 108 site whose E-15 read holds writes no Reject, and Guard (3)'s site calls no ending
   either (spec D-23); the identity arm absorbs (E-6 step 0); a consume the refusal made stands (rule "C").

   A cell gets a "W:" pair where the base's reading at the row depends on the window (one of the leaf kinds above) and,
   in some window, differs from the after-reading in a frame written, the ending at the frame, the processing
   (`fromAdmin`, the reset) or NextNumIn (and its persisted value). A move that is only the column's own Reject withheld
   is FR-025's, witnessed per site and window by `Refusal108OwnLogoutOnWire.OwnLogoutOnWire_NoReject`, and is not a pair. Each W pair
   names its windows; a window where the two readings agree is `=`. Known positives: W1 (every window), W3 ((b3); (b1)
   and (b2) at 16am) and W10 (the 52 leg at row 12, (b2) and (b3)); a regeneration without them is broken.

**Legend.** `U:L`: one side acts only on a Logout (35=5) and the other exempts it (S-R4) or never sees it.
`U:W`: step 3a ends the identity Logout's wait, so step 8 sees only 107's other waits. `U:M5`: the check refuses only
a 35=5 frame, and only another MsgType reaches the row's leaf. `U:M4`: a 35=4 frame: stage 1 exempts it, and a GapFill
returns at step 11. `U:M3`: the check refuses only a 35=3 frame, which returns at step 15. `U:K`: the two empty-value
checks run on different session kinds. `U:P`: stage 1 runs only for a 43=Y frame, and the leaf is a branch without
43=Y (10l, 10m, 10o, 10p). `U:G3`: only a Logout reaches stage 1 with an unusable 52 (Guard (3) refuses it first on
every other MsgType, FR-009 and FR-020), and only another MsgType reaches the row's leaf. `U:D`: a drained sequence
mutex is the session's own teardown (`close()`'s `seqnum_mgr_.drain()`); `check_inbound`, `consume_rejected_seqnum_`
and every Reject leaf's `assign_outbound` take that mutex, so no check this feature adds can number a Reject there, and
the teardown ends the session as before. `A`: pair A, the absent CompID's rule (pair table); under dimension (b) every `A` cell also carries pair W8
(`check_comp_id` on: the base's Guard (2) is a silent ending), and pair W9 (`check_comp_id` off) where the cell names it. `O:S-R26`: the
identity-wait cells `Refusal108IdentityWaitWrong.IdentityWait_WrongIdentityLogout_EndsUnprocessed` and
`Refusal108IdentityWaitCorrect.IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent` (the base has no identity wait; S-R31: step 3a
answers every peer Logout during that wait, a correctly identified one processed there as LogoutSent's is, so no
later step sees it). Step 6's clock condition is not a column cell: after a successful `open()` (FR-020) no session runs without a clock.
In LogonReceived, columns 4 and 7 answer with the silent ending the base gave there, so their LogonReceived reading is
`=` except where a cell names an "LR:" pair. At the rows whose BeginSeqNo(7) is absent (10b2r, 10gr, 16cr) column 5a
reads `O:4`: a validating session's gate refuses an absent 7 on the base (the validator's required-field scan runs
after its field walk; pins `ResendAnswerBeginSeqNo580.SevenAbsent_ValidatingSession_GateRejectEqualsTheArmsReject` and
`ResendAnswerTooHigh577.SevenAbsent_TooHigh_ValidatingSession_RejectOnlyThenGapAtNextFrame`), so the frame never
reaches those leaves there, and after 108 the walk's empty value answers first with 4 (data-model E-4), row 4's move.
Only a session without a validator reaches them (column 5b).

| Later step | 3a S-R26, S-R31 | 4 BeginString | 5a gate | 5b empty | 5c absent CompID | 6 SendingTime | 7 CompID | 10c stage 1 | 11 GapFill veto | 13 Reject veto |
|---|---|---|---|---|---|---|---|---|---|---|
| *NextNumIn when the check refuses* | kept | +1, every MsgType | C | C | C | C | C | C | +1 kept (FR-014) | +1 kept (FR-008) |
| 4 BeginString | O:S-R26 | · | · | · | · | · | · | · | · | · |
| 5a validate gate (validating) | U:L | B1; LR: B2 | · | · | · | · | · | · | · | · |
| 5b empty value (not validating) | U:L | O:5 | U:K | · | · | · | · | · | · | · |
| 5c absent CompID | O:S-R26 | O:5 | O:4 (35=3: O:18) | E2; W: W1 | · | · | · | · | · | · |
| 6 SendingTime | U:L | O:5 | E1; W: W4 | E1; W: W4 | A; W: W9 | · | · | · | · | · |
| 7 CompID | O:S-R26 | O:5 | E2; W: W1 | E2; W: W1 | O:6a; W: W8 | T1; LR: T2; W: W2 | · | · | · | · |
| 8 107/105 ending response | U:W | O:5 | U:L | U:L | A; W: W9 | U:L | O:6 | · | · | · |
| 9a Reset-mode SequenceReset, validation on: NewSeqNo above, applied | U:M5 | O:5 | E3 | E3 | A | = | O:6 | · | · | · |
| 9an Reset-mode SequenceReset, validation on: NewSeqNo absent or equal, nothing applied | U:M5 | O:5 | E3 | E3 | A | = | O:6 | · | · | · |
| 9ar Reset-mode SequenceReset, validation on: NewSeqNo below, Reject 5 (row 20) | U:M5 | O:5 | E3 | E3 | A | = | O:6 | · | · | · |
| 9ad Reset-mode SequenceReset, validation on: the resend gap deadline after 9an, 9ar or a veto | U:M5 | O:5 | E3 | E3 | A | = | O:6 | · | · | · |
| 9b Reset-mode SequenceReset, validation off: not applied | U:M5 | O:5 | KS | KS | A | = | O:6 | · | · | · |
| 10a MsgSeqNum 0 | O:S-R26 | O:5 | E4; W: W5 | E4; W: W5 | A; W: W9 | R1; W: W11 | O:6 | · | · | · |
| 10b1a too high: Heartbeat, TestRequest pending, 112 answers | U:M5 | O:5 | E5a | E5a | A | = | O:6 | · | · | · |
| 10b1e too high: Heartbeat, TestRequest pending, 112 earlier | U:M5 | O:5 | E5a | E5a | A | = | O:6 | · | · | · |
| 10b1m too high: Heartbeat, TestRequest pending, 112 mismatch: silent ending | U:M5 | O:5 | E5m; W: W3 | E5m; W: W3 | A; W: W9 | = | O:6 | · | · | · |
| 10b2 too high: ResendRequest answered (7 present) | U:M5 | O:5 | E5b | E5b | A | = | O:6 | · | · | · |
| 10b2r too high: ResendRequest, BeginSeqNo(7) absent: Reject 1, then 10b4 | U:M5 | O:5 | O:4 | E5b | A | = | O:6 | · | · | · |
| 10b3a too high: Logout, 103's mark (no mark pending) | O:S-R26 | O:5 | U:L | U:L | A | U:L | O:6 | · | · | · |
| 10b3b too high: Logout, acknowledged at once | O:S-R26 | O:5 | U:L | U:L | A; W: W9 | U:L | O:6 | · | · | · |
| 10b3c too high: Logout, a mark already pending: no mark, then 10b4 | O:S-R26 | O:5 | U:L | U:L | A | U:L | O:6 | · | · | · |
| 10b4 too high: ResendRequest written | O:S-R26 | O:5 | E5 | E5 | A | R2 (35=3); = (others) | O:6 | · | · | · |
| 10c1 PossDup stage 1, Arm C (122 absent, empty, unparseable), the deadline not due | O:S-R26 | O:5 | E6 | E6 | A | R3 (35=3); = (others) | O:6 | · | · | · |
| 10c1d PossDup stage 1, Arm C or RC#1, the resend gap deadline due, not 35=5: the deadline's Logout | U:M5 | O:5 | = | = | A | R3 (35=3; W: W14); = (others) | O:6 | · | · | · |
| 10c1dr PossDup stage 1, Arm C or RC#1, the resend gap deadline due, 35=5: 107's receipt | O:S-R26 | O:5 | U:L | U:L | A | U:L | O:6 | · | · | · |
| 10c2 PossDup stage 1, Arm D (122 later than 52) | O:S-R26 | O:5 | E6a; W: W6 | E6a; W: W6 | A; W: W9 | R3 (35=3; W: W12); = (others) | O:6 | · | · | · |
| 10d overflow | O:S-R26 | = | E18 | E18 | A | R8 (35=3); = (others) | = | S3 | · | · |
| 10e1 resend gap deadline: its Logout | U:M5 | O:5 | = | = | A | R9 (35=3; W: W14); = (others) | O:6 | U:G3 | · | · |
| 10e2 resend gap deadline: 107's receipt | O:S-R26 | O:5 | U:L | U:L | A | U:L | O:6 | S4 (above NextNumIn); = (below) | · | · |
| 10fn Heartbeat off NextNumIn, no TestRequest pending: ignored | U:M5 | O:5 | E9n; K1n (validation off) | E9n; K1n | A | = | O:6 | U:G3 | · | · |
| 10fa Heartbeat off NextNumIn, TestRequest pending, 112 answers | U:M5 | O:5 | E9a; K1 (validation off) | E9a; K1 | A | = | O:6 | U:G3 | · | · |
| 10fe Heartbeat off NextNumIn, TestRequest pending, 112 earlier | U:M5 | O:5 | E9a; K1 (validation off) | E9a; K1 | A | = | O:6 | U:G3 | · | · |
| 10fm Heartbeat off NextNumIn, TestRequest pending, 112 mismatch: silent ending | U:M5 | O:5 | E9m; K1m (validation off); W: W3 | E9m; K1m; W: W3 | A; W: W9 | = | O:6 | U:G3 | · | · |
| 10g ResendRequest above, resend outstanding: answered (7 present) | U:M5 | O:5 | E9b | E9b | A | = | O:6 | U:G3 | · | · |
| 10gr ResendRequest above, resend outstanding, BeginSeqNo(7) absent: Reject 1 | U:M5 | O:5 | O:4 | E9b | A | = | O:6 | U:G3 | · | · |
| 10ha Logout above, resend outstanding: 103's mark (no mark pending) | O:S-R26 | O:5 | U:L | U:L | A | U:L | O:6 | S2 | · | · |
| 10hb Logout above, resend outstanding: acknowledged at once | O:S-R26 | O:5 | U:L | U:L | A; W: W9 | U:L | O:6 | S2; W: W10 | · | · |
| 10hc Logout above, resend outstanding, a mark already pending: ignored | O:S-R26 | O:5 | U:L | U:L | A | U:L | O:6 | S2 | · | · |
| 10i 43=Y Logout above, validation off: 107 R10 | O:S-R26 | O:5 | U:L | U:L | A; W: W9 | U:L | O:6 | S5; W: W10 | · | · |
| 10j 43=Y admin: ignored | O:S-R26 | O:5 | E8 | E8 | A | R5 (35=3); = (others) | O:6 | S1 | · | · |
| 10k1 43=Y application: redelivered | U:M5 | O:5 | E8b | E8b | A | = | O:6 | U:G3 | · | · |
| 10k2 43=Y application: dropped (`redeliver_poss_dup` off, or no Application) | U:M5 | O:5 | E8b | E8b | A | = | O:6 | U:G3 | · | · |
| 10l Logout, validation off: 107 R9 | O:S-R26 | O:5 | U:L | U:L | A; W: W9 | U:L | O:6 | U:P | · | · |
| 10m1 validation off, an Application: delivered without advance | U:M5 | O:5 | K2 | K2 | A | RK (35=3); = (others) | O:6 | U:P | · | · |
| 10m2 validation off, no Application: nothing | U:M5 | O:5 | K2n | K2n | A | RKn (35=3); = (others) | O:6 | U:P | · | · |
| 10n too high, resend outstanding: ignored | U:M5 | O:5 | E9 | E9 | A | R6 (35=3); = (others) | O:6 | U:G3 | · | · |
| 10o too low, Logout: 107's receipt | O:S-R26 | O:5 | U:L | U:L | A; W: W9 | U:L | O:6 | U:P | · | · |
| 10p too low: the too-low Logout | U:M5 | O:5 | E7; W: W7 | E7; W: W7 | A; W: W9 | R4 (35=3; W: W13); = (others) | O:6 | U:P | · | · |
| 10q sequence mutex drained | U:D | U:D | U:D | U:D | U:D | U:D | U:D | U:D | · | · |
| 11a GapFill, validation on: NewSeqNo applied, or absent | U:M5 | O:5 | E10 | E10 | A | = | O:6 | U:M4 | · | · |
| 11ar GapFill, validation on: NewSeqNo below, Reject 5 (row 20) | U:M5 | O:5 | E10 | E10 | A | = | O:6 | U:M4 | · | · |
| 11b GapFill, validation off: NewSeqNo not applied | U:M5 | O:5 | KG | KG | A | = | O:6 | U:M4 | · | · |
| 12 Logout | O:S-R26 | O:5 | U:L | U:L | A; W: W9 | U:L | O:6 | O:12; W: W10 | U:M4 | · |
| 13 35=3: E-7's parse (record, then `fromAdmin`) | U:M5 | O:5 | O:18 | O:18 | O:6a | O:7 | O:6 | U:G3 | U:M4 | · |
| 14 `fromAdmin` (0, 1, 2) | U:M5 | O:5 | E11 | E11 | A | = | O:6 | U:G3 | U:M4 | U:M3 |
| 15 35=3: persist, return | U:M5 | O:5 | O:18 | O:18 | O:6a | O:7 | O:6 | U:G3 | U:M4 | O:18 |
| 16an Heartbeat, no TestRequest pending | U:M5 | O:5 | O:4 | O:4b | A | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16aa Heartbeat, TestRequest pending, 112 answers | U:M5 | O:5 | E12 | E12 | A | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16ae Heartbeat, TestRequest pending, 112 earlier | U:M5 | O:5 | O:4 | O:4b | A | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16am Heartbeat, TestRequest pending, 112 mismatch: silent ending | U:M5 | O:5 | E12m; W: W3 | E12m; W: W3 | A; W: W9 | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16b TestRequest | U:M5 | O:5 | E11 | E11 | A | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16c ResendRequest (7 present) | U:M5 | O:5 | E13 | E13 | A | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16cr ResendRequest, BeginSeqNo(7) absent: Reject 1 (row 22) | U:M5 | O:5 | O:4 | E13 | A | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16d no Application: unsupported (app MsgType; 35=A) | U:M5 | O:5 | E14, E15 | E14, E15 | A | = | O:6 | U:G3 | U:M4 | U:M3 |
| 16e Application: `fromApp` (app MsgType; 35=A) | U:M5 | O:5 | O:4, E16 | O:4b, E16 | O:6a (app MsgType); A (35=A) | = | O:6 | U:G3 | U:M4 | U:M3 |
| 17 persist (LogonReceived: every frame past 15) | U:M5 | O:5; LR: = | E17 | E17 | A | R7 | O:6; LR: = | U:G3 | U:M4 | U:M3 |

**Pairs.** "Today" is read, not run; quickstart §2 runs every witness on the base. The empty-value witnesses are the
rows of one TEST_P, `Refusal108Precedence.Precedence_EmptyValue`, each run on a validating session (with a String-type or
Boolean field) and on a session without a validator; its teeth are M-4 (the non-validating rows), M-29 (the
validating rows) and M-28 (the rows at the sequence leaves, 10a to 10p). The `Precedence_InboundRejectStale52` rows'
teeth are M-30, the `Precedence_PossDupLogoutUnparseable52` rows' M-16's second arm, the
`Precedence_OwnLogoutOnWire` rows' M-25 and each branch's own mutant (M-41 to M-43), and the `Precedence_AbsentCompId` rows' M-38 and M-40. B2 and T2 are
LogonReceived instances of the order cells (M-8, M-9). R3's stage-1-pass instance is not a row of its own: the frame
goes on to the leaf its number selects, whose column-6 cell reads it too; R3 keeps it as L-509-1's witness.
The `mismatch` pairs (E5m, E9m, K1m, E12m) under dimension (b): in windows (b1) and (b2) `end_session_silently_`
returns without ending (`ending_in_progress_()`) and after 108 FR-025 withholds the Reject, so neither writes or ends
there and, off NextNumIn, both keep it (`=`, pinned by the `LogoutWait105.Absorbed_TestReqIdMismatch*` cells); at 16am
the base's `check_inbound` advanced NextNumIn and the mismatch returned before the persist, where after 108 the frame is
consumed and persisted (pair W3's (b1) and (b2) rows); in (b3) today's silent ending at the frame becomes no ending at
the frame (pair W3).

**Dimension (b)'s witnesses.** Every W pair is a row of `Refusal108PrecedenceOwnLogoutOnWire.Precedence_OwnLogoutOnWire` (TEST_P over pair, row,
window and timing). Window (b1): a wait armed from Active (an R-2 ending's Logout written first). Window (b2): the
liveness give-up's Logout write held by a store whose persist suspends. Window (b3): `close()`'s phase-1 Logout held the
same way (W3's rig, as in `RejectNumberedBeforeLogout_CloseDuringStore`), in Active, and in LogonReceived where the pair
says so. While the window's write is held (in (b1), which holds no write: after the frame is handled and before the wait's
bound, the budget derived from `logout_disconnect_timeout_ms`), each row asserts, unless its pair's "After" cell says
otherwise:
- no Reject and no BusinessMessageReject reaches the store or the transport;
- no Disconnected at the frame;
- for a Logout, no `fromAdmin` (an Application that counts it) and no reset (`reset_on_logout` on);
- NextNumIn and its persisted value as the pair says.

After the release it asserts the window's own ending. Timing (i): the window is open before the frame arrives. Timing (ii),
for a branch that consumes at the expected number: the frame first, then `close()` begun while the branch's own consume
persist suspends, so only the branch's post-consume read can withhold the Reject. A frame that consumes nothing (34=0, off
NextNumIn) has timing (i) only. A timing (i) row is RED-first on the base for the reason its pair's "Today" cell gives : the base ends the session, processes the frame, writes a
frame or moves NextNumIn while the window's write is still held, which is when the row asserts. A timing (ii) row is a
control whose teeth are its branch's post-suspension mutant (quickstart §4, M-41 to M-44: every read after the branch's own
suspension deleted). In timing (i) the entry read alone withholds the Reject, so a mutant that deletes only a post-consume
re-read leaves those rows GREEN. In timing (ii) the pre-leaf read, which no suspension separates from the post-consume read
(the consume, a synchronous stamp, then the leaf), withholds it alone, so the mutant deletes both.

**Leaf pins.** A leaf that processes the frame rather than refusing it is not a class-table row, so the branch itself
keeps a pin apart from its pairs, passing with its assertions unmodified (FR-022): 10b1 to 10b4 and 10f to 10h, the
pins of class rows 13a and 13b; 10e1 and 10e2, row 13c's; 10i and 10j, row 14's; 10b3's mark, the 103 cells
(`git grep -n 'TEST_P(TooHighLogoutState103' -- tests/session/test_103_too_high_logout_state.cpp`); 10k,
`W7Application.D4_PossDupRedelivery` (`tests/session/test_099_dispatch_sites.cpp`); 10l, the R9 rows of the
`ValidationOff107` cells (`git grep -n 'TEST(ValidationOff107' -- tests/session/test_107_too_low_peer_logout.cpp`); 10m,
`ValidationCompatToggles.Seq_KnobOff_AdminVsAppFanOut` (`tests/session/test_validation_compat_toggles.cpp`) and
`HeartbeatKnobOff105.AbsentTestReqId_Answers` for 10f's knob-off half (`tests/session/test_105_heartbeat_knob_off.cpp`);
10b1m, 10fm and 16am, 105's mismatch cells (`git grep -nE 'TestReqIdMismatch|MismatchedTestReqId' -- tests/session`;
known positive: `HeartbeatKnobOff105.MismatchedTestReqId_EndsAndCloses`, 10fm's knob-off half), whose
`LogoutWait105.Absorbed_TestReqIdMismatch*` cells pin dimension (b)'s absorption.
The helpers' leaves (S-R45; T011 reads them on the base, T221 at the head): 9a, 9an and 9ar,
`InboundSequenceResetTest.ResetModeHardResetsAndBypassesOrdering`, `NewSeqNoEqualExpectedIsNoOp` and
`NewSeqNoBelowExpectedRejects` (`tests/session/test_inbound_sequence_reset.cpp`); 9ad, the `GapDeadlineResetMode` cells
(`git grep -n 'TEST(GapDeadlineResetMode' -- tests/session/test_537_gap_deadline.cpp`; the one whose reset advances is 9a's
control, no Logout); 10c1d, the `GapDeadlinePossDupStage1` cells (same file); 10c1dr,
`LogoutWait105.PeerPossDupLogoutNoOrigSendingTimeAtGapDeadline_DeadlineLogoutNoWait` and the D8c row of
`Parity107.Stage1Refused_SameReadingOnEveryRoute`; 10b2r and 10gr, `ResendAnswerTooHigh577.SevenAbsent_TooHigh_NoResendOutstanding_RejectThenOneResendRequest`
and `ResendAnswerTooHigh577.SevenAbsent_TooHigh_ResendOutstanding_RejectAndNoSecondResendRequest`
(`tests/session/test_538_resend_answer_store_failure.cpp`); 16cr, class row 22's pin; 10hc,
`TooHighLogoutState103.SecondTooHighLogoutWhilePending_IgnoredOneBoundAckPastTheFirstS` (in the 103 set above); the
`O:4` cells at 10b2r, 10gr and 16cr, `ResendAnswerBeginSeqNo580.SevenAbsent_ValidatingSession_GateRejectEqualsTheArmsReject`
and `ResendAnswerTooHigh577.SevenAbsent_TooHigh_ValidatingSession_RejectOnlyThenGapAtNextFrame` (same file as 10b2r's). 10b3c
and 11ar have no cell on the base: new `Refusal108.Leaf10b3c_TooHighLogoutMarkPending_ResendRequestNoMark` (a mark
pending, the gap filled below its number, a further too-high Logout: no second bound, no `fromAdmin`, AwaitingResend
and fixpp's ResendRequest from NextNumIn) and `Refusal108.Leaf11ar_GapFillNewSeqNoBelow_Reject5` (no Application: the
+1 persisted, Reject 5 with 371=36, NewSeqNo not applied), both **pins**, written by T011.

| Pair | Check × step | Frame | Today (read, not run) | After | NextNumIn after | Witness (RED-first) | B&L |
|---|---|---|---|---|---|---|---|
| B1 | 4 × 5a | validating; a wrong 8 and a validation fault, Active | the validate gate's Reject | the BeginString Logout, the wait | +1 | `Refusal108OrderBeginString.Order_BeginStringBeforeValidation/Active` (M-8) | `B-028-1` |
| B2 | 4 × 5a, LogonReceived | the same frame in LogonReceived | the validate gate's Reject; LogonReceived kept | the silent ending (step 4 in LogonReceived), nothing written | kept (today consumed) | `Refusal108OrderBeginString.Order_BeginStringBeforeValidation/LogonReceived` (M-8) | B-108-1 |
| E1 | 5a, 5b × 6 | in sequence; an empty 52, or an empty field (validating: a String-type one, e.g. `58=`) with a stale 52 | Reject 10, Logout, end | Reject 4, Active | consumed | `Refusal108Precedence.Precedence_EmptyValue/SendingTime` | `B-009-3`, `L-038-1` |
| E2 | 5a, 5b × 7; 5b × 5c | `check_comp_id` on; an empty 49 or 56, or an empty field with a wrong or absent 56; Active and LogonReceived | silent Disconnected | Reject 4, the session up; the CompIDs are never judged | consumed | `…/CompId` (an Active and a LogonReceived instance) | `B-028-1`, B-108-1 |
| E3 | 5a, 5b × 9a, 9an, 9ar, 9ad | Reset-mode SequenceReset with an empty field: NewSeqNo above, absent or equal, or below NextNumIn; and, for 9ad, with a resend outstanding past its bound and a NewSeqNo that moves nothing | `fromAdmin`; then the reset applied (9a), nothing (9an), or Reject 5 with 371=36 (9ar, row 20); at 9ad, after that outcome, the resend gap deadline's Logout | Reject 4; no `fromAdmin`; the reset not applied; at 9ad's frame the gate runs the resend gap deadline first: the deadline's Logout, with no Reject and no `fromAdmin` (rule "C") | kept (35=4) | `…/ResetSequenceReset` (a NewSeqNo above, an absent and a below instance) and `…/ResetSequenceResetGapDeadline` (an Application that counts `fromAdmin`, and a NewSeqNo below NextNumIn: the base calls `fromAdmin` and writes Reject 5 before the deadline's Logout; with no Application and a NewSeqNo absent or equal both trees write the deadline's Logout alone, so that frame is no witness) | B-108-1 |
| KS | 5a, 5b × 9b | sequence validation off; a Reset-mode SequenceReset with an empty field, an Application registered | `fromAdmin`; the reset not applied (028 S6), NextNumIn unchanged | Reject 4; no `fromAdmin` | kept (35=4) | `…/KnobOffResetSequenceReset` | B-108-1 |
| E4 | 5a, 5b × 10a | 34=0 and an empty field | silent ending (row 8) | Reject 4 with 45=0, Active | kept (0 is never the expected number) | `…/MsgSeqNumZero` | B-108-1 |
| E5 | 5a, 5b × 10b4 | above NextNumIn, no resend outstanding, an empty field, a MsgType 10b1 to 10b3 do not take | ResendRequest | Reject 4, no ResendRequest | kept | `…/TooHigh` | B-108-1 |
| E5a | 5a, 5b × 10b1a, 10b1e | a Heartbeat above NextNumIn, no resend outstanding, a TestRequest pending, and `112=` (validating: 112 is a String field), or 112 = the pending id or an earlier TestRequest's id of this connection with another empty field (validating: a String-type one) | `answers`: the TestRequest cleared; `earlier`: kept pending; either way then AwaitingResend and a ResendRequest | Reject 4 (371 = the empty field); the TestRequest still pending, so the liveness loop's deadline for it runs on; no ResendRequest, AwaitingResend not entered | kept | `…/TooHighHeartbeatPendingTestRequest` (an `answers` and an `earlier` instance) | B-108-1 |
| E5m | 5a, 5b × 10b1m | a Heartbeat above NextNumIn, no resend outstanding, a TestRequest pending, a non-empty 112 that `classify_test_req_id_` reads as `mismatch`, and another empty field (validating: a String-type one) | the session ends silently (`end_session_silently_` inside `answer_pending_test_request_`); no ResendRequest | Reject 4 (371 = the empty field); the session up; the TestRequest still pending, the liveness loop's deadline running on; no ResendRequest | kept | `…/TooHighHeartbeatMismatchedTestReqId` | B-108-1 |
| E5b | 5a, 5b × 10b2; 5b × 10b2r | a ResendRequest above NextNumIn, no resend outstanding, an empty field (`16=`; validating: a String-type field); and, on a session without a validator, one with BeginSeqNo(7) absent and an empty field (10b2r; column 5a's `O:4` there) | answered (retransmission or GapFill), then fixpp's ResendRequest; at 10b2r, Reject 1 with 371=7, then fixpp's ResendRequest | Reject 4; nothing retransmitted; no ResendRequest | kept | `…/TooHighResendRequest` and, non-validating, `…/TooHighResendRequestBeginSeqNoAbsent` | `B-103-5`, B-108-1 |
| E6 | 5a, 5b × 10c1 | 43=Y, not 35=5: an empty 122; or an absent or unparseable 122 with another empty field; or another empty field with a 122 and a 52 stage 1 passes | Reject 1 naming 122 (Arm C, for an empty, absent or unparseable 122), or processed | Reject 4, 371 = the first empty field | consumed | `…/PossDupStage1` (an empty, an absent and an unparseable 122 instance) | B-108-1 |
| E6a | 5a, 5b × 10c2 | 43=Y, not 35=5: a 122 and a 52 that parse, 52 within the bound, 122 later than 52, and another empty field (validating: a String-type one) | Reject 10 naming 122, the Logout, the end (Arm D) | Reject 4, 371 = the empty field; Active | C | `…/PossDupOrigSendingTimeLater` | B-108-1 |
| E7 | 5a, 5b × 10p | below NextNumIn, no 43=Y, not a Logout, an empty field | the too-low Logout, end | Reject 4, Active | kept | `…/TooLow` | `B-103-10` |
| E8 | 5a, 5b × 10j | 43=Y, an admin MsgType 10f to 10i do not take, an empty field: below NextNumIn; above it with a resend outstanding; or off it with sequence validation off | ignored | Reject 4 | kept | `…/TooLowPossDup`, `…/TooHighPossDupResendOutstanding`, `…/KnobOffPossDup` | B-108-1 |
| E8b | 5a, 5b × 10k1, 10k2 | 43=Y, an application MsgType, off NextNumIn as E8, an empty field: an Application registered with `redeliver_poss_dup` on and off, and no Application | redelivered to `fromApp`, or dropped | Reject 4; not delivered | kept | `…/PossDupApplication` (a `Redeliver`, a `NoRedeliver` and a `NoApplication` instance, S-R52) | B-108-1 |
| E9 | 5a, 5b × 10n | above NextNumIn with a resend outstanding, an empty field, a MsgType 10f to 10k do not take | ignored (fixpp#537) | Reject 4; past the resend gap deadline, that deadline's Logout instead (`resend_gap_deadline_`, as at today's gate) | kept | `…/TooHighResendOutstanding` | B-108-1 |
| E9a | 5a, 5b × 10fa, 10fe | a Heartbeat above NextNumIn with a resend outstanding, a TestRequest pending, and `112=`, or 112 = the pending id or an earlier id with another empty field | `answers`: cleared; `earlier`: kept pending; no advance | Reject 4; the TestRequest still pending | kept | `…/HeartbeatEmpty112ResendOutstanding` (an `answers` and an `earlier` instance) | B-108-1 |
| E9b | 5a, 5b × 10g; 5b × 10gr | a ResendRequest above NextNumIn with a resend outstanding, an empty field; and, on a session without a validator, one with BeginSeqNo(7) absent and an empty field (10gr) | answered; no second ResendRequest; at 10gr, Reject 1 with 371=7, no second ResendRequest | Reject 4; nothing retransmitted | kept | `…/TooHighResendRequestResendOutstanding` and, non-validating, `…/TooHighResendRequestResendOutstandingBeginSeqNoAbsent` | `B-103-5`, B-108-1 |
| E9m | 5a, 5b × 10fm | a Heartbeat above NextNumIn with a resend outstanding, a TestRequest pending, a `mismatch` 112, another empty field | the session ends silently (as E5m) | Reject 4; the session up; the TestRequest still pending | kept | `…/HeartbeatMismatchedTestReqIdResendOutstanding` | B-108-1 |
| E9n | 5a, 5b × 10fn | a Heartbeat above NextNumIn with a resend outstanding, no TestRequest pending, an empty field | ignored; no advance | Reject 4 | kept | `…/HeartbeatNoPendingResendOutstanding` | B-108-1 |
| K1 | 5a, 5b × 10fa, 10fe, validation off | sequence validation off; a Heartbeat off NextNumIn, a TestRequest pending, `112=`, or the pending or an earlier id with another empty field | `answers`: cleared (105's knob-off route); `earlier`: kept pending; no advance | Reject 4; the TestRequest still pending | kept | `…/KnobOffHeartbeatEmpty112` (an `answers` and an `earlier` instance) | B-108-1 |
| K1m | 5a, 5b × 10fm, validation off | sequence validation off; a Heartbeat off NextNumIn, a TestRequest pending, a `mismatch` 112, another empty field | the session ends silently (as E5m) | Reject 4; the session up; the TestRequest still pending | kept | `…/KnobOffHeartbeatMismatchedTestReqId` | B-108-1 |
| K1n | 5a, 5b × 10fn, validation off | sequence validation off; a Heartbeat off NextNumIn, no TestRequest pending, an empty field | ignored; no advance | Reject 4 | kept | `…/KnobOffHeartbeatNoPending` | B-108-1 |
| K2 | 5a, 5b × 10m | sequence validation off; off NextNumIn, no 43=Y, not a Heartbeat or a Logout, an Application registered, an empty field | delivered without advance: `fromAdmin` for an admin MsgType, `fromApp` otherwise | Reject 4; not delivered | kept | `…/KnobOffDelivery` | B-108-1 |
| K2n | 5a, 5b × 10m2 | sequence validation off; off NextNumIn, no 43=Y, not a Heartbeat or a Logout, no Application, an empty field | nothing written, nothing delivered, no advance | Reject 4 | kept | `…/KnobOffNoApplication` | B-108-1 |
| E10 | 5a, 5b × 11a, 11ar | GapFill (123=Y) at N with an empty field: NewSeqNo above N, or below N + 1 (11ar) | NewSeqNo applied; at 11ar, the +1 persisted, then Reject 5 with 371=36 (row 20) | Reject 4; NewSeqNo not applied; the gap stays open until the peer resends, and with a resend outstanding the resend gap deadline ends the session | kept (35=4, S-R27) | `…/GapFill` (an instance per NewSeqNo) | B-108-1 |
| KG | 5a, 5b × 11b | sequence validation off; a GapFill at N with an empty field, an Application registered | `fromAdmin`; the +1 persisted, NewSeqNo not applied (028 S7) | Reject 4; no `fromAdmin`; not consumed | kept (35=4, S-R27; today consumed) | `…/KnobOffGapFill` | B-108-1 |
| E11 | 5a, 5b × 14, 16b | TestRequest with an empty field (`112=`, or validating `58=`), an Application registered | `fromAdmin`, then the Heartbeat | Reject 4; no `fromAdmin`; no Heartbeat | consumed | `…/TestRequest` | B-108-1 |
| E12 | 5a, 5b × 16aa | Heartbeat while a TestRequest is pending, with an empty 112, or with the pending id and another empty field | answers the pending TestRequest (`classify_test_req_id_`) | Reject 4; the TestRequest stays pending | consumed | `…/HeartbeatEmpty112` | B-108-1 |
| E12m | 5a, 5b × 16am | in sequence, a Heartbeat while a TestRequest is pending, a `mismatch` 112, another empty field | the session ends silently (as E5m); no persist | Reject 4; the session up; the TestRequest stays pending | consumed | `…/HeartbeatMismatchedTestReqId` | B-108-1 |
| E13 | 5a, 5b × 16c; 5b × 16cr | ResendRequest with an empty field (`16=`; validating: a String-type field); and, on a session without a validator, one with BeginSeqNo(7) absent and an empty field (16cr) | answered; at 16cr, the advance persisted, then Reject 1 with 371=7 (row 22) | Reject 4, 371 = the empty field; no resend | consumed | `…/ResendRequest` and, non-validating, `…/ResendRequestBeginSeqNoAbsent` | `B-103-5`, B-108-1 |
| E14 | 5a, 5b × 16d | an application MsgType, no Application, an empty field | Reject 3 (row 23) | Reject 4 | consumed | `…/UnsupportedNoApplication` | B-108-1 |
| E15 | 5a, 5b × 16d | 35=A in Active, no Application, an empty field | Reject 3 (row 24b), consumed | Reject 4 | kept (35=A, S-R27) | `…/LogonNoApplication` | B-108-1 |
| E16 | 5a, 5b × 16e | 35=A in Active, an Application registered, an empty field | delivered to `fromApp` (row 24a) | Reject 4, not delivered | kept (35=A) | `…/LogonWithApplication` | B-108-1 |
| E17 | 5a, 5b × 17 | LogonReceived, an empty field | persisted | Reject 4 | consumed | `…/LogonReceived` | B-108-1 |
| E18 | 5a, 5b × 10d | an empty field at the expected number when NextNumIn cannot advance (overflow) | silent Disconnected; the frame's call returns `store_seqnum_overflow` (`on_inbound_active_out_of_sequence_`'s first test, 092 FR-019; S-R52 corrects an earlier "success", so the pair is a pin) | Disconnected, nothing written; the call returns `store_seqnum_overflow` (`consume_rejected_seqnum_`, as the validate gate returns today) | unchanged (overflow) | `…/Overflow` | B-108-1 |
| A | 5c × every cell marked `A` | that row's frame (as its E or R pair, or the leaf's own MsgType) with SenderCompID(49) or TargetCompID(56) absent and no fault before step 5c; a session without a validator, and for 35=5 a validating one too (a validating session's gate already answers the other MsgTypes' absent CompID with the same Reject 1, data-model E-16, so those instances are pins); `check_comp_id` on and off; LogonReceived for row 17 | `check_comp_id` on: Guard (2)'s silent ending (absorbed, NextNumIn kept, while an ending is in progress); off: the row's own answer (at 8, 12, 10b3a, 10b3b, 10e2, 10ha, 10hb, 10i, 10l, 10o and 10c1dr: the Logout processed by that leaf; at 10b3c, no mark and fixpp's ResendRequest; at 10hc, ignored) | Reject 1, 371 = the absent tag (49 first), not processed, the session up; through the validate gate's slow path, so past the resend gap deadline that deadline's Logout instead (no receipt sub-arm), at overflow E18's ending, and while fixpp's own Logout is on the wire no Reject (FR-025), the frame consumed | C (so kept off NextNumIn and for 35=4 and 35=A) | `Refusal108PrecedenceAbsentCompId.Precedence_AbsentCompId` (TEST_P, one row per `A` cell, each with `check_comp_id` on and off; M-38, M-40; three instances are pins, S-R57 (6): `GapDeadline`, `PossDupStage1GapDeadline` and `Overflow` with `_CheckOff_NonValidating`) | B-108-1 (S-R33), `B-028-1`, `L-028-2` |
| T1 | 6 × 7 | a stale 52 and a wrong 56, Active | silent ending | Reject 10, Logout, the wait | consumed | `Refusal108OrderSendingTime.Order_SendingTimeBeforeCompId/Active` (M-9) | `B-028-1` |
| T2 | 6 × 7, LogonReceived | the same frame in LogonReceived | silent ending | Reject 10, then Disconnected with no Logout (as R7) | consumed | `Refusal108OrderSendingTime.Order_SendingTimeBeforeCompId/LogonReceived` (M-9) | `B-028-1`, B-108-1 |
| W1 | 5a, 5b × 7 and 5b × 5c, dimension (b) | `check_comp_id` on; a frame at NextNumIn with an empty field (validating: a String-type one) and a wrong or absent 56; windows (b1), (b2) and (b3) | (b1), (b2): absorbed at Guard (2) (`end_session_silently_` tests `ending_in_progress_()`), nothing written, NextNumIn kept; (b3): Guard (2)'s silent ending, Disconnected at the frame, nothing written | no Reject (FR-025); the frame consumed and not processed; the session not ended | consumed (today kept) | `Refusal108PrecedenceOwnLogoutOnWire.Precedence_OwnLogoutOnWire/EmptyValueWrongCompId` (each window; timing (ii) in (b3); M-41a, M-41b) | B-108-1 |
| W2 | 6 × 7, dimension (b) | `check_comp_id` on; a frame at NextNumIn with a stale 52 and a wrong 56; (b1), (b2), (b3), and (b3) in LogonReceived | as W1's (in LogonReceived, where only (b3) opens, the silent ending at the frame) | FR-025's answer at Guard (3)'s site: no Reject 10 and no ending (spec D-23); the frame consumed and not processed | consumed (today kept) | `…/StaleSendingTimeWrongCompId` (each window; timing (ii) in (b3); M-42) | B-108-1 |
| W3 | 5a, 5b × 10b1m, 10fm, 16am, dimension (b) | a `mismatch` pair's frame (E5m, E9m, K1m, E12m) | (b3): the silent ending at the frame (`end_session_silently_` records Disconnected); (b1), (b2): absorbed, and at 16am NextNumIn advanced by `check_inbound` and not persisted (10b1m and 10fm: `=`) | no Reject (FR-025); the frame not processed and not ending the session; the window's own ending goes on | as the row's pair: kept off NextNumIn; at 16am consumed and persisted | `…/MismatchedTestReqId` ((b3) at each row; (b1) and (b2) at 16am; timing (ii) at 16am; M-41a, M-41b) | B-108-1 |
| W4 | 5a, 5b × 6, dimension (b) | E1's frame: in sequence, an empty 52, or an empty field with a stale 52 | Reject 10; then (b1), (b2): its Logout absorbed; (b3): no Logout (the owner is held) and Disconnected at the frame | no Reject; the frame consumed; the session not ended | consumed | `…/EmptyValueStaleSendingTime` (each window; timing (ii) in (b3); M-41a, M-41b) | B-108-1 |
| W5 | 5a, 5b × 10a, window (b3) | E4's frame: 34=0 and an empty field, no resend outstanding | Disconnected at the frame (Guard (4)'s silent ending); (b1), (b2): absorbed, `=` | nothing written; nothing consumed; the session not ended | kept | `…/EmptyValueMsgSeqNumZero` ((b3), timing (i) only; M-41a, M-41b) | B-108-1 |
| W6 | 5a, 5b × 10c2, dimension (b) | E6a's frame at NextNumIn | Arm D's Reject 10 naming 122; then (b1), (b2): its Logout absorbed; (b3): Disconnected at the frame | no Reject; the frame consumed; the session not ended | consumed | `…/EmptyValuePossDupOrigSendingTimeLater` (each window; timing (ii) in (b3); M-41a, M-41b) | B-108-1 |
| W7 | 5a, 5b × 10p, window (b3) | E7's frame: below NextNumIn, not a Logout, an empty field | no too-low Logout (its leaf writes nothing, the owner is held), Disconnected at the frame; (b1), (b2): absorbed, `=` | nothing written; the session not ended | kept | `…/EmptyValueTooLow` ((b3), timing (i) only; M-41a, M-41b) | B-108-1 |
| W8 | 5c × every `A` cell, `check_comp_id` on, dimension (b) | a frame without 49 or 56, no other fault: a Heartbeat at NextNumIn, a Heartbeat above it, a GapFill at it, a Logout at it | Guard (2)'s silent ending: (b1), (b2): absorbed, nothing written, NextNumIn kept (and in (b1) the Logout does not end the wait); (b3): Disconnected at the frame | no Reject 1 (FR-025); NextNumIn per C; not processed; the session not ended, and in (b1) the wait goes on | C (so the Heartbeat and the Logout at NextNumIn are consumed; today kept) | `…/AbsentCompIdCheckOn` ((b1) and (b2): the Heartbeat and the Logout at NextNumIn, the others being `=`; (b3): every frame; timing (ii) at NextNumIn; M-41c) | B-108-1 (S-R34) |
| W9 | 5c × each cell marked "W: W9", `check_comp_id` off, dimension (b) | the row's frame (as pair A) without 49 or 56 | the row's own reading in the window (recipe step 5(b)): at 6, Reject 10, then (b1), (b2) the Logout absorbed, (b3) Disconnected at the frame; at 10a, 10b1m, 10fm, 16am and 10p, (b3) Disconnected at the frame (16am in (b1), (b2): advanced, not persisted); at 10c2, Arm D's Reject 10 in every window and (b3) Disconnected at the frame; at 8, (b1): step 8's ending response (`fromAdmin`, Disconnected, the reset under the knob); at 12, 10b3b, 10hb, 10i and 10l, (b2) and (b3): processed at the frame (`fromAdmin`, Disconnected, the reset under the knob, the reply unwritten); at 10o, (b3): processed ((b2): absorbed on both sides, `=`). Not 10e2 or 10c1dr: the slow path runs the resend gap deadline first (pair A), and in each window the readings differ only as pair A's do (`=` under (b)) | no Reject 1; not processed (no `fromAdmin`, no reset); the session not ended (at 8 the wait runs to its bound, S-R34) | C | `…/AbsentCompIdCheckOff` (one row per marked cell and per window the reading names; timing (ii) at the rows at NextNumIn; M-41c) | B-108-1 (S-R34) |
| W10 | 10c × 12, 10hb, 10i, windows (b2) and (b3) | 35=5, 43=Y, a parseable 122, and a 52 absent, empty or unparseable: at NextNumIn (12); above it with a resend outstanding (10hb: in these windows 10ha's mark is not set); with sequence validation off, above it (10i). Not 10e2: there (b2) absorbs on both sides and in (b3) the readings differ only by `fromAdmin`, which is S4's move, so 10e2 is `=` under (b) | stage 1 falls through, and the leaf processes the frame: at 12, `on_inbound_active_logout_` (`fromAdmin`, Disconnected, the reset under the knob); at 10hb, acknowledged at once; at 10i, 107 R10's receipt. (b1): step 8 takes the frame on the base and after, `=` | no Reject 1, 4 or 6 (FR-025); not processed (no `fromAdmin`, no reset); the session not ended | consumed at 12; kept elsewhere | `…/PossDupLogoutUnusable52` (each 52 state, row and window; timing (ii) at 12; M-43a to M-43c) | `L-509-1` (closed), B-108-1 |
| W11 | 6 × 10a, window (b3) | R1's frame: 35=3, 34=0, a stale 52 | Disconnected at the frame (Guard (4)'s silent ending); (b1), (b2): absorbed, `=` | no Reject 10 and no ending (D-23); nothing consumed | kept | `…/InboundRejectStale52MsgSeqNumZero` ((b3), timing (i) only; M-42) | B-108-1 |
| W12 | 6 × 10c2, dimension (b) | R3's Arm D frame: 35=3, 43=Y, a parseable stale 52, 122 later than it | Arm D's Reject 10 naming 122; then (b1), (b2): the Logout absorbed; (b3): Disconnected at the frame | no Reject and no ending (D-23); the frame consumed | consumed | `…/InboundRejectStale52PossDupArmD` (each window; timing (ii) in (b3); M-42) | B-108-1 |
| W13 | 6 × 10p, window (b3) | R4's frame | no too-low Logout (the owner is held), Disconnected at the frame; (b1), (b2): absorbed, `=` | no Reject 10 and no ending | kept | `…/InboundRejectStale52TooLow` ((b3), timing (i) only; M-42) | B-108-1 |
| W14 | 6 × 10e1 and 6 × 10c1d, window (b3) | R9's frame, or R3's 10c1d frame | the deadline's Logout unwritten (the owner is held), Disconnected at the frame; (b1): the deadline does not fire while the wait is armed (at 10c1d the frame then takes Arm C, row 10c1's reading); (b2): absorbed, `=` | no Reject 10 and no ending (Guard (3)'s site runs no deadline test) | kept | `…/InboundRejectStale52GapDeadline` (a 10e1 and a 10c1d instance; (b3), timing (i) only; M-42) | B-108-1 |
| R1 | 6 × 10a | 35=3, 34=0, a stale 52 | silent ending (row 8) | Reject 10 with 45=0, Logout, the wait | kept | `Refusal108Stale52.Precedence_InboundRejectStale52/MsgSeqNumZero` | `B-041-1` |
| R2 | 6 × 10b4 | 35=3 above NextNumIn, no resend outstanding, a stale 52 | ResendRequest | Reject 10, Logout, the wait | kept | `…/TooHigh` | `B-041-1` |
| R3 | 6 × 10c1, 10c1d, 10c2, and stage 1's pass | 35=3, 43=Y, an unparseable or stale 52: with a parseable 122 not later than it; with 122 absent or unparseable (and, for 10c1d, off NextNumIn with a resend outstanding past its bound); or with a parseable 122 later than a parseable stale 52 | stage 1 falls through (L-509-1) or passes, processed; Arm C's Reject 1 naming 122, the session up; at 10c1d, the resend gap deadline's Logout, nothing consumed (as R9); Arm D's Reject 10 naming 122 and the Logout | Reject 10 naming 52, Logout, the wait; Guard (3)'s sub-arm runs no deadline test | consumed at NextNumIn; kept off it (10c1d) | `…/PossDupStage1` (an instance per base reading, the deadline's among them) | `B-041-1` |
| R4 | 6 × 10p | 35=3 below NextNumIn, a stale 52 | the too-low Logout | Reject 10, then the SendingTime Logout | kept | `…/TooLow` | `B-041-1` |
| R5 | 6 × 10j | 35=3 off NextNumIn, 43=Y, a stale 52 | ignored | Reject 10, Logout, the wait | kept | `…/TooLowPossDup` | `B-041-1` |
| R6 | 6 × 10n | 35=3 above NextNumIn with a resend outstanding, a stale 52 | ignored | Reject 10, Logout, the wait | kept | `…/TooHighResendOutstanding` | `B-041-1` |
| R7 | 6 × 17 | 35=3 in LogonReceived, a stale 52 | persisted | Reject 10, then Disconnected with no Logout (`inbound_logout_leaf_` writes nothing outside Active), as Guard (3) answers any other MsgType in LogonReceived today | consumed | `…/LogonReceived` | `B-041-1` |
| R8 | 6 × 10d | 35=3 at the expected number at overflow, a stale 52 | silent Disconnected; `store_seqnum_overflow` (as E18; S-R52; so the pair is a pin, S-R53) | Disconnected, nothing written; `store_seqnum_overflow` | unchanged | `Refusal108Stale52.Precedence_InboundRejectStale52/Overflow` | B-108-1 |
| R9 | 6 × 10e1 | 35=3 off NextNumIn with a resend outstanding, past the resend gap deadline, a stale 52 | the deadline's Logout ("ResendRequest unanswered") | Reject 10, then the SendingTime Logout: Guard (3)'s sub-arm runs no deadline test | kept | `…/GapDeadline` | `B-041-1`, B-108-1 |
| RK | 6 × 10m | sequence validation off; 35=3 off NextNumIn, a stale 52, an Application registered | delivered to `fromAdmin` without advance | Reject 10, Logout, the wait; no `fromAdmin` | kept | `…/KnobOff` | `B-041-1`, B-108-1 |
| RKn | 6 × 10m2 | sequence validation off; 35=3 off NextNumIn, a stale 52, no Application | nothing written, nothing delivered, no advance | Reject 10, Logout, the wait | kept | `…/KnobOffNoApplication` | `B-041-1`, B-108-1 |
| S1 | 10c × 10j | 35=5, 43=Y, below NextNumIn (sequence validation on, or off), a parseable 122, an unparseable 52 | ignored (the PossDup arm's admin row; with validation off, 107 R10's row E2-lower) | Reject 6 (371=52); not processed; Active | kept | `Refusal108PrecedencePossDup52.Precedence_PossDupLogoutUnparseable52/TooLow` | `L-509-1` (closed), B-108-1 |
| S2 | 10c × 10ha, 10hb, 10hc | the same frame above NextNumIn with a resend outstanding (10hc: a mark already pending) | falls through to 103's too-high Logout mark, or with T = 0 acknowledged at once (the reply, the end); at 10hc, ignored (no mark, no `fromAdmin`, nothing written) | Reject 6; no mark set, no acknowledgement; Active | kept | `…/TooHighResendOutstanding` (a mark, a T = 0 and a mark-pending instance) | B-108-1 |
| S3 | 10c × 10d | 35=5, 43=Y at the expected number at overflow, a parseable 122, an unparseable 52 | silent Disconnected; `store_seqnum_overflow` (as E18; S-R52; so the pair is a pin, S-R53) | Disconnected, nothing written; `store_seqnum_overflow` | unchanged | `Refusal108PrecedencePossDup52.Precedence_PossDupLogoutUnparseable52/Overflow` | B-108-1 |
| S4 | 10c × 10e2 | 35=5, 43=Y, above NextNumIn with a resend outstanding, past the resend gap deadline, a parseable 122, an unparseable 52 | stage 1 falls through; the deadline hands it to 107's receipt sub-arm with `fromAdmin` (107 R34 (1)) | stage 1's 52 leg runs the deadline first with Arm C's receipt: the receipt sub-arm without `fromAdmin` (107 R7); below NextNumIn both read without `fromAdmin`, so that half is `=` | kept | `…/GapDeadlineAbove` | B-108-1 |
| S5 | 10c × 10i | sequence validation off; 35=5, 43=Y, above NextNumIn, a parseable 122, an unparseable 52 | stage 1 falls through (L-509-1); 107 R10's receipt: the plain reply, `fromAdmin`, Disconnected, the reset under the knob | Reject 6 (371=52); no reply, no `fromAdmin`, no reset; Active | kept | `…/KnobOffAbove` | `L-509-1` (closed), B-108-1 |
