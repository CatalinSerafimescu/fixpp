# Feature Specification: Inbound refusal reasons — every Active-state refusal answers with the reason FIX names, and an inbound Reject reaches the application

**Feature Branch**: `108-inbound-refusal-reasons`

**Created**: 2026-12-01

**Status**: Draft

**Input**: User description: "Please start working on next batches from issue-batches.md - I think S3 on main workspace and W2 on fixpp-parallel". Lane S3 = B65 + B106 (+ #745, owner 2026-12-01): fixpp#612, #684, #694, #727, #734, #738, #745. The owner's answers and the orchestrator's rulings S-R1 to S-R9 are in the parent repository's `decisions/speckit/108-inbound-refusal-reasons-owner-rulings.md`; this spec encodes them and does not reopen them.

## Context & Problem

Every premise below was re-derived at fixpp `43b56978` (107 merged) by reading source; nothing was built or run, so every "today" cell is **read, not run**. Evidence (parent repository): `research/findings/s3-q2-q3-reject-fromadmin-empty-value-2026-11-27.md` (Q2, Q3), `research/findings/s3-rederive-738-734-684-727-refusal-class-2026-12-01.md` (the refusal-arm class, rows 1–41) and `research/findings/w2-b96-scope-and-b106-overlap-2026-12-01.md` §3–4 (B106's files against W2's). Line numbers in those files rot; this spec names functions only.

The defect is a class: **when an Active session refuses an inbound frame, what it tells the peer**. Today the answer depends on the arm that happens to refuse it:
- an empty or badly formatted value draws 373=5 (or is accepted), where FIX Test Case 14 asks for 4 or 6;
- every admin-veto Reject and the unsupported-MsgType Reject carry 373=3 (UndefinedTag), whatever the application meant;
- a BeginString or CompID mismatch ends the session with nothing on the wire;
- an inbound Reject (35=3) never reaches `fromAdmin` and is not logged, and is exempt from the SendingTime and dictionary checks;
- a GapFill never reaches `fromAdmin`;
- a PossDup frame whose SendingTime(52) cannot be parsed skips the OrigSendingTime(122) check and is accepted;
- a Session opened with no clock writes `52=` with an empty value on every frame.

### What the official FIX documents say

- **FIX TagValue Encoding v1.0 (June 2020), §4.2.5 "Well-formed field" (p. 8)**: a field is malformed if "the value is empty". **§4.3.2 "Field presence" (p. 9)**: "All fields present in an encoded message must have a value." The datatype table (p. 17) gives String no exemption ("any character except control characters").
- **FIX 4.4 Vol. 1, "FIX 'Tag=Value' SYNTAX" (p. 18)**: "A Reject message is the appropriate response to a tag with no value."
- **FIX Session Test Cases (June 2020), §4.5.13 scenario 14 (Mandatory, pp. 14–15)**: 14d, a tag with no value (e.g. `55=<SOH>`), → Reject 373=4, increment NextNumIn; 14e, a value out of range or outside its enumeration, → 373=5; 14f, a value in an incorrect data format (syntax), → 373=6, increment NextNumIn. FIX 4.4 Vol. 2, test cases 14d–14f (pp. 48–49), the same. Scenario 14 has no carve-out for an engine without a dictionary.
- **FIX Session Layer with Errata (November 2020), §11.11 SessionRejectReasonCodeSet (heading p. 79, table p. 80)**: 3 = UndefinedTag; 4 = TagSpecifiedWithoutAValue; 5 = ValueIsIncorrect; 6 = IncorrectDataFormatForValue; 9 = CompIDProblem; 10 = SendingTimeAccuracyProblem; 11 = InvalidMsgType; 99 = Other.
- **SL §4.5.2 "Garbled message processing" (pp. 26–27)**: the garbled conditions are a closed set on BeginString(8), BodyLength(9), MsgType(35) and CheckSum(10); an empty value elsewhere is malformed, not garbled. An 8= value that is not a defined identifier makes the frame garbled.
- **SL §4.5.4 "Rejecting invalid messages" (p. 27)**: "Rejected messages must be logged and NextNumIn incremented by 1."
- **TC §4.5.6 scenario 7 "Receive Reject message" (Mandatory, p. 12)**: a valid Reject → increment NextNumIn, continue accepting messages. No FIX document forbids answering a Reject with a Reject (searched in SL, TC, FIX 4.4 Vol. 2 and FIXT 1.1; Q2 findings give the pattern).
- **TC scenario 2(i) (p. 9)**: a BeginString(8) mismatch → a Logout "referencing incorrect BeginString(8) value", optionally wait for the peer's Logout, disconnect; no Reject. **2(k) (p. 10)**: a CompID mismatch → Reject with RefTagID(371) identifying the mismatched field and 373=9, increment NextNumIn, a Logout referencing the incorrect value, optional wait, disconnect. **SL §4.6.4 (pp. 32–33)** limits silent termination to the session initiator's Logon; "in all other cases" the Logout carries a descriptive Text(58).
- **TC 2(f) and 2(g) (p. 9)**: 122 later than 52 → Reject 10; 122 missing → Reject 1. **TC 2(o) (p. 10)**: 52 not UTC or not within the threshold → Reject 10, Logout. None exempts a Reject or a Logout.
- **TC 2(q)** an invalid MsgType → Reject 373=11; **TC 2(r)** a valid but unsupported MsgType → BusinessMessageReject.
- **SL §4.8.1 (pp. 33–34)**: the too-low Logout "should" carry SessionStatus(1409)=9. **SL p. 17**: 1409 "may be used by counterparty agreement". **SL §11.12 (pp. 80–81)**: 1409 values 9 (ReceivedMsgSeqNumTooLow) and 10 (ReceivedNextExpectedMsgSeqNumTooHigh).
- The documents define no application callback, so "reach `fromAdmin`" is not a FIX concept.

### What QuickFIX C++, QuickFIX/J and QuickFIX/Go do

Local checkouts in the parent repository's `reference-engines/` (C++ v1.16.0 `2ce8a60`, J QFJ_RELEASE_3_0_2 `6334e2d2`, Go v0.9.12 `eff945dd`); the findings cite each by `file:function`.
- **Empty / format / enum**: all three answer 4 / 6 / 5 on a validating session at their defaults. C++ and J check has-value, then format, then enum (so `43=X` gets 6); Go checks the enum before the format. Without a dictionary, C++ and Go still answer an empty value with 4; J accepts it.
- **Inbound Reject**: all three run SendingTime, CompID and (with a dictionary) validation on a 35=3, then call `fromAdmin`; a reject-style veto draws a Reject of the Reject (RefMsgType 3, the application's reason), NextNumIn + 1 at the expected number, and the session stays up.
- **Admin veto reason**: C++ derives 373 from the exception the application threw (`Session::next`'s catch list: FieldNotFound → 1, IncorrectTagValue → 5, IncorrectDataFormat → 6, …).
- **BeginString mismatch in Active**: C++ sends a Logout "Incorrect BeginString" and increments NextNumIn unconditionally, then waits for the peer's Logout; a frame that is itself a Logout is processed as a Logout. J the same but disconnects at once. Go sends a Logout, does not increment, and answers a Logout with its own Logout.
- **CompID mismatch**: all three send Reject 9 **without** 371 and a Logout; C++ and J check SendingTime before CompID, Go the reverse.
- **Unsupported MsgType**: C++ answers UnsupportedMessageType with a BusinessMessageReject (380=3) from FIX.4.2 up, and below FIX.4.2 with a Reject whose Text is "Unsupported message type"; an undefined MsgType draws 373=11.
- **1409 on a Logout**: none sends it. C++ and J's stock FIXT11 dictionaries enumerate 1409 as 0–8 and Reject an inbound 1409=9 with 373=5 without processing the Logout; Go's has no 1409 and Rejects with 373=0.

### What fixpp does today, as one class

The table is the enumeration S-R7 scopes: every Active (and LogonReceived) inbound refusal arm of `Session::on_inbound_active_` and its sub-arms (findings rows 1–28), the non-validating empty value (row 4b, which today is no arm at all) and the acceptor's validate-first Reject (row 30, fixpp#727). **Re-derive it** by listing every call in `src/session/session.cpp` to `emit_session_reject_`, `inbound_reject_leaf_`, `inbound_reject_best_effort_leaf_`, `inbound_business_reject_leaf_`, `end_session_silently_` and `send_ending_logout_` (`git grep -nE` over those names), reading each hit in its function and keeping those reached from the Active arm. A later finding is checked against this table, not added to scope.

Every "Today" cell is **read, not run**. Disposition: **IN** (the FR that changes it), **CONFORMS** (already what the authority says; kept and pinned) or **OUT** (a named follow-up, S-R7).

| # | Arm (function) | Today (read, not run) | Required | Authority | Disposition |
|---|---|---|---|---|---|
| 1 | Third field not 35 (`on_inbound_active_`'s garble test) | ignored; garble event and log; NextNumIn kept | the same | SL §4.5.2; TC 2(d), 2(m) | CONFORMS |
| 2 | Header scan fault (`dispose_unparseable_`) | no 34: nothing; faulty Logon: silent end; else Reject 0 "malformed tag", or 5 with 371 = the Length tag for a Length/Data mismatch; consumed (not for 35=4) | the same | 092 contract C-2; SL §9.4 | CONFORMS |
| 3 | Two MsgTypes / 1128 refusal (`refuse_active_frame_`) | Reject 13 or 14 (371=35), or 4 or 5 (371=1128), with Text; consumed | the same | 101 (B-101-2); C++ RepeatedTag → 13 | CONFORMS |
| 4 | Dictionary validation (`validate_inbound_` → `on_inbound_active_validate_failed_`) | empty value: 5, or accepted for String, Boolean and the types folded into String; bad format: 5; enum: 5; 35=3 and 35=5 exempt | empty → 4, bad format → 6, enum → 5, in the order has-value, format, enum; 35=3 validated | TC 14d/14e/14f; TV §4.2.5, §4.3.2; owner Q3 ("6"); S-R4 | IN (FR-001–FR-003, FR-009); the 35=5 exemption OUT → follow-up F-5 |
| 4b | Empty value on a session without a validator (no arm) | accepted and processed | Reject 4, 371 = the tag, NextNumIn + 1 at the expected number; the frame is not processed | TC 14d (Mandatory, no carve-out); owner (a); S-R6 | IN (FR-004) |
| 5 | BeginString mismatch, Guard (2) | silent Disconnected; nothing sent; NextNumIn kept | Logout with Text naming the received BeginString, NextNumIn + 1, the ending wait, disconnect; checked before the dictionary | TC 2(i); SL §4.6.4; S-R8 (C++ where silent) | IN (FR-010, FR-012, FR-013) |
| 6 | CompID mismatch, Guard (2), `check_comp_id` on | silent Disconnected; nothing sent; NextNumIn kept | Reject 9 with 371 = the mismatched field, NextNumIn + 1 at the expected number, Logout with Text, the ending wait, disconnect | TC 2(k); S-R8 | IN (FR-011–FR-013) |
| 7 | SendingTime, Guard (3) (`inbound_sending_time_ok_` → `on_inbound_active_sending_time_reject_`) | Reject 10 (371=52), then Logout; exempts 35=3 and 35=5; skipped when the session has no clock | 35=3 checked; never skipped for want of a clock; checked before CompID | TC 2(o); owner (b), (c); S-R4; S-R8 | IN (FR-009, FR-012, FR-020); the 35=5 exemption OUT → follow-up F-5 |
| 8 | MsgSeqNum missing, unparseable or 0, Guard (4) | silent end; NextNumIn kept | — | TC 14b read as applying; engines differ | OUT → follow-up F-1 |
| 9 | PossDup Arm C, 122 absent (`on_inbound_active_poss_dup_`) | Reject 1 (371=122); session survives; consumed | the same | TC 2(g) | CONFORMS |
| 10 | PossDup RC#1, 122 present but unparseable | Reject **1** (371=122) | Reject 6 (371=122) | TC 14f; S-R7 | IN (FR-017) |
| 11 | PossDup Arm D, 122 later than 52 | Reject 10 (371=122), then Logout | the same | TC 2(f) | CONFORMS |
| 12 | Arm D skipped: 122 parses, 52 does not (reached by 35=3 and 35=5, or by any MsgType with no clock) | falls through and is accepted (L-509-1) | Reject 6 (371=52), NextNumIn + 1 at the expected number, the frame not processed, the session stays Active | TC 14f; S-R4 (all three engines answer 6); #745 removes the no-clock leg | IN (FR-016, FR-020) |
| 13 | Too low without PossDup (`on_inbound_active_out_of_sequence_`, Arm B) | Logout "MsgSeqNum too low, expecting X but received Y"; no 1409 | the same; with the new session option on a FIXT.1.1 session, 1409=9 | TC 2(c); SL §4.8.1; S-R5 | CONFORMS (reply); IN for the opt-in 1409 (FR-018) |
| 14 | Too-low PossDup | admin ignored; application dropped or redelivered if configured | the same | TC 2(e) | CONFORMS |
| 15 | Sequence mutex drained, or overflow | silent Disconnected | the same | internal failure, no peer refusal, no FIX rule | CONFORMS |
| 16 | Heartbeat with an unknown TestReqID (`answer_pending_test_request_`) | silent end | — | no FIX rule; C++ and J do not check it | OUT → follow-up F-2 |
| 17 | `fromAdmin` veto of 0, 1, 2 (`on_inbound_active_from_admin_failed_`) | Reject **373=3**, no 371, no 58; a vetoed TestRequest gets no Heartbeat; a vetoed ResendRequest is not answered | Reject with the reason derived from the application's error; the rest unchanged | C++ (reason from the exception); S-R1, S-R2 | IN (FR-005, FR-006) |
| 18 | Inbound Reject 35=3 (the Active arm's Reject branch) | nothing: no `fromAdmin`, no log; NextNumIn advanced and persisted | `fromAdmin` once, a log record; a veto draws a Reject of the Reject | TC 7; owner Q2 ("QuickFIX"); S-R3 | IN (FR-008, FR-009) |
| 19 | SequenceReset (Reset mode) veto (`on_inbound_active_sequence_reset_`) | best-effort Reject 373=3; the reset not applied | Reject with the derived reason; the reset not applied | C++; S-R1, S-R2 | IN (FR-005, FR-015) |
| 20 | SequenceReset with NewSeqNo below expected (`apply_inbound_sequence_reset`) | Reject 5 (371=36), no Text; NextNumIn unchanged | the same | C++ (Reject 5 for NewSeqNo) | CONFORMS |
| 21 | GapFill with sequence validation on | never reaches `fromAdmin` | `fromAdmin` once; a veto draws a Reject and NewSeqNo is not applied | C++ (`nextSequenceReset` → `verify`); S-R3 | IN (FR-014) |
| 22 | ResendRequest without BeginSeqNo (`answer_resend_request_`) | Reject 1 (371=7), Text | the same (an empty 7 is row 4 / 4b) | TC 14b; C++ | CONFORMS |
| 23 | Unsupported MsgType, no Application (`on_inbound_active_unsupported_`) | Reject **373=3**, no 371, no 58 | undefined MsgType → Reject 11; defined → BusinessMessageReject 380=3 from FIX.4.2 up, a Reject with Text "Unsupported message type" below | TC 2(q), 2(r); C++; S-R2 | IN (FR-007) |
| 24 | 35=A while Active | delivered to `fromApp` when an Application is registered, else row 23 | — | not traced in C++ | OUT → follow-up F-3 |
| 25 | In-sequence Logout veto (`on_inbound_active_logout_`) | reply Logout, then best-effort Reject **373=3** unless fixpp's own Logout is on the wire; no reset | 107's routing kept; the Reject carries the derived reason | 107 R2, R8; S-R1, S-R2, S-R7 | IN, reason only (FR-005) |
| 26 | Too-low or too-high Logout veto, and 107's owed-claim Rejects | Logout, then Reject **373=3** (at the claim for a pending mark) | 107's routing kept; the Reject carries the reason of the veto that set it | 107 R2, R8, R19, R27, R28; S-R2 | IN, reason only (FR-005) |
| 27 | Late parse failure, or a throwing `fromAdmin` / `fromApp` | terminal close; nothing sent | the same | 092 contract C-6; the Application contract (`application.hpp`) | CONFORMS |
| 28 | `fromApp` veto (`on_inbound_active_from_app_failed_`) | BusinessMessageReject 380=0 | the same (informed default, Assumptions) | SL §4.5.4 (business-level rejections are the application's); C++ differs, recorded | CONFORMS |
| 30 | NotConnected validate-first Reject (#727) | numbered before the acceptor hydrates its numbers (UNCONFIRMED; with a store that checks order: no frame, Disconnected) | numbered from the store's next outbound number | S-R9 | IN, conditional on the RED cell (FR-021) |

Tally, by row: IN 4, 4b, 5, 6, 7, 10, 12, 17, 18, 19, 21, 23, 25, 26, 30 (conditional), and row 13's opt-in 1409; CONFORMS 1, 2, 3, 9, 11, 13 (reply), 14, 15, 20, 22, 27, 28; OUT 8, 16, 24, and the 35=5 halves of rows 4 and 7. Establishment rows 29 and 31–41 are outside the class (S-R7).

### Scope (S-R7)

In: the rows marked IN above, #745 (a Session with no clock), #734 (1409=9 behind an option) and the FIXT11 dictionary's 1409 values. Out: the establishment rows (104/106 surface), and the follow-ups named in Assumptions → "Out of scope".

## Normative References

Pages are the local PDFs' (the parent repository's `research/` directory; Q2/Q3 findings, "Sources", give the files and how page numbers were derived).
- FIX Session Layer with Errata, November 2020: §4.5.2 (pp. 26–27), §4.5.4 (p. 27), §4.6.4 (pp. 32–33), §4.8.1 (pp. 33–34), §9.4 (p. 65), §9.6 (p. 67), §11.11 (pp. 79–80), §11.12 (pp. 80–81), the SessionStatus note (p. 17).
- FIX Session Test Cases, June 2020: scenarios 2(c), 2(e), 2(f), 2(g), 2(i) (pp. 8–9), 2(k), 2(o) (p. 10), 2(q), 2(r), 7 (§4.5.6, p. 12), 14 (§4.5.13, pp. 14–15).
- FIX TagValue Encoding v1.0, June 2020: §4.2.5 (p. 8), §4.3.2 (p. 9), the datatype table (p. 17).
- FIX 4.4 with Errata 20030618: Vol. 1, "FIX 'Tag=Value' SYNTAX" (p. 18); Vol. 2, Logout (p. 25), test cases 2i and 2k (p. 41), 7 (p. 44), 14d–14f (pp. 48–49).

## Decision basis (owner rule, 2026-11-27)

FIX documents first; where they do not settle a point and there is no obvious downside, QuickFIX's behaviour (QuickFIX C++ is the drop-in target); correctness first; every deviation from QuickFIX recorded in B&L. The rulings record applies it point by point (S-R1 to S-R9); where this spec had to settle a point the rulings leave silent, it applies the same rule and records the choice under Assumptions → "Informed defaults".

## Clarifications

### Session 2026-12-01 (owner)

- Q: Should an inbound Reject reach `fromAdmin`, and what does a veto draw? → A: "QuickFIX": a session Reject (RefMsgType 3, the application's reason), NextNumIn + 1, the session stays up. fixpp's I-5 ("no Reject of a Reject") no longer holds under a veto (FR-008).
- Q: Which 373 for a value that fails both its datatype's syntax and its enumeration (e.g. `43=X`)? → A: "6" (FR-003).
- Q: Scope? → A: "Non-validating empty, Reject-arm checks, #745 into S3": (a) a session without a validator answers an empty value with 4 (FR-004); (b) an inbound Reject is no longer exempt from the SendingTime and CompID checks (FR-009); (c) #745 joins S3 (FR-020).

### Session 2026-12-01 (orchestrator rulings under the owner's delegation; each flagged for the owner's review at merge)

- S-R1: a veto's 373 is derived from the error `fromAdmin` returns, through the existing `wire_error_to_session_reject_reason` map; an error with no mapping gets 99, never 3; no API change; the plan confirms the C ABI and Python routes and decides RefTagID and Text (FR-005).
- S-R2: the Reject builders lose their implicit 373=3; every caller names its reason (FR-006, FR-007).
- S-R3: the inbound Reject and the GapFill (sequence validation on) join the `fromAdmin` dispatch; an inbound Reject is logged (FR-008, FR-014).
- S-R4: owner (b) applies to 35=3 only (SendingTime, CompID, the validate gate); 35=5 keeps its exemptions (follow-up F-5). #684's Logout leg closes at Arm D: a PossDup frame whose 52 cannot be parsed draws Reject 6, 371=52, NextNumIn + 1 (FR-016).
- S-R5: 1409=9 only behind a session option, off by default; `dictionaries/FIXT11.xml` gains 1409 values 9 and 10 (FR-018, FR-019).
- S-R6: the spec states the non-validating empty-value behaviour; the plan picks the detection point (FR-004).
- S-R7: the class boundary and the follow-ups (the class table; Out of scope).
- S-R8: BeginString and CompID mismatch in Active as the documents say, C++ where they are silent; a wrong-BeginString Logout is not processed as a Logout; RED cell on FIXT.1.1 against FIX.4.4 (FR-010–FR-013).
- S-R9: #727 is UNCONFIRMED; its RED cell runs first, and a refuted cell closes the issue (FR-021).

### Session 2026-12-01 (spec-phase rulings S-R10 to S-R13, on this spec's markers and defaults; each flagged for the owner's review at merge)

- Q: What does a session Reject carry on a BeginString whose dictionary does not define a field or a 373 value fixpp writes? → A: S-R10, option (b): QuickFIX C++'s version-dependent shape, and B-101-4 is amended. Read against C++'s `Session::generateReject` and `populateRejectReason`, one premise of the ruling does not hold: C++ limits 373 by value only on FIX.4.2 (reasons up to 11), and on FIX.4.3 it writes any reason, 99 included, which FIX.4.3's enumeration lacks. fixpp therefore takes the shape from the session dictionary's Reject message and 373 enumeration. That is C++'s output on every stock BeginString except 99 on FIX.4.3, where fixpp omits the 373 and C++ writes it (D-10). The exact rule is in the plan's research (FR-005, FR-007, SC-010).
- Q: Which datatypes get a syntax check that draws 373=6? → A: S-R11, option (a): the types the validator already tests (Int and its integer kinds, Length and DayOfMonth, Char, Float and its decimal kinds) plus Boolean. The types folded into String are follow-up F-6, and TC 14f's claim is scoped to match (FR-002, SC-002).
- Q: Does a Logout with wrong CompIDs get Reject 9 and then a Logout? → A: S-R12: yes. D-2 is accepted. S-R4's "35=5 keeps its exemptions" means the SendingTime and validate-gate exemptions only, because Guard (2) exempts no MsgType (FR-009, FR-011).
- Q: Does a `fromApp` veto keep BusinessMessageReject 380=0? → A: S-R13: yes. D-1 is accepted, recorded as a departure from QuickFIX C++ (row 28).
- Corrections recorded with the rulings. The null-clock refusal on the Engine side is `Engine::start()` through `validate_engine_config`; there is no `Engine::open`. 108 corrects #745's text and `Session::open`'s comment (FR-020). The reason map's default returning 3 is FR-006's (S-R2).
- This session's own ambiguity scan settled four more points as informed defaults under the owner rule: D-7 (an empty Length/Data value the header scan does not fault on), D-8 (the validator's per-field order), D-9 (the inbound Reject's log record has no rate gate) and D-10 (the FIX.4.3 Reject with reason 99). See Assumptions.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - The peer reads the reason FIX names for a refused value or veto (Priority: P1)

A counterparty's conformance tester runs FIX Test Case 14 against a fixpp session, and its operations desk reads 373 to triage refusals. Today an empty `Side(54)=` draws 5, `7=X` draws 5, an empty `ExecInst(18)=` is accepted, and every application veto of an admin message reads "UndefinedTag". After this feature each refusal carries the reason FIX names, and a veto carries the reason the application gave.

**Why this priority**: TC 14 is Mandatory, and the reason code is the one peer-visible signal of why a frame was refused.

**Independent Test**: a validating and a non-validating session, each fed one frame per sub-case; read the written Reject's 373, 371, 45, 372 and the stored NextNumIn.

**Acceptance Scenarios**:

1. **Given** an Active validating session with NextNumIn = N, **When** the peer sends a NewOrderSingle at N carrying `55=<SOH>`, **Then** fixpp writes Reject 35=3 with 45=N, 372=D, 371=55, 373=4 and Text "Tag specified without a value", NextNumIn becomes N + 1 and is persisted, `fromApp` is not called, and the session stays Active (TC 14d).
2. **Given** the same session, **When** a ResendRequest at N carries `7=X`, **Then** Reject 373=6, 371=7, NextNumIn N + 1 (TC 14f).
3. **Given** the same session, **When** a frame at N carries `43=X`, **Then** Reject 373=6, 371=43 (owner Q3: format before enumeration).
4. **Given** the same session, **When** a NewOrderSingle at N carries `54=Z`, **Then** Reject 373=5, 371=54, as today (TC 14e).
5. **Given** an Active session **without** a validator, **When** a NewOrderSingle at N carries `55=<SOH>`, **Then** the same Reject as scenario 1, and the order is not delivered (owner (a)).
6. **Given** an Active session whose `fromAdmin` returns `unexpected(wire_field_value_out_of_range)` for a TestRequest at N, **When** it arrives, **Then** fixpp writes Reject 45=N, 372=1, 373=5, writes no Heartbeat, NextNumIn is N + 1, and the session stays Active (S-R1). With an error the map does not name, 373=99; on FIX.4.2 and FIX.4.3, whose 373 enumerations lack 99, the Reject carries no 373 and its Text names the reason (FR-005).
7. **Given** an Active session with no Application, **When** a frame at N carries an application MsgType the session dictionary defines, **Then** fixpp writes BusinessMessageReject 35=j with 45=N, 372 = that MsgType, 380=3 on a FIX.4.2-or-later session; **When** the MsgType is one the dictionary does not define, **Then** Reject 373=11 with no 371.

---

### User Story 2 - The application sees the peer's Reject, and can refuse it (Priority: P1)

An application logs every Reject its counterparty sends, to find which of its own messages was refused and why. Today fixpp swallows the peer's Reject: no callback, no log line. After this feature the Reject reaches `fromAdmin` with its fields and is logged; an application that refuses it gets the Reject QuickFIX sends.

**Why this priority**: it is #612, the TC-005 narrowing, and the owner's Q2 answer.

**Independent Test**: an Active session fed a valid in-sequence Reject; count `fromAdmin` calls and read the fields it saw, the log, NextNumIn and the wire; repeat with a vetoing `fromAdmin`.

**Acceptance Scenarios**:

1. **Given** an Active session with NextNumIn = N, **When** the peer sends Reject 35=3 at N with 45=7, 372=D, 371=54, 373=5, 58="bad side", **Then** `fromAdmin` is called once with that message, a log record names 45, 371, 372, 373 and 58, NextNumIn becomes N + 1 and is persisted, nothing is written, and the session stays Active (TC 7).
2. **Given** the same session and a `fromAdmin` that returns `unexpected(wire_required_field_missing)` for it, **When** the Reject at N arrives, **Then** fixpp writes Reject 45=N, 372=3, 373=1, NextNumIn is N + 1, and the session stays Active (owner Q2; S-R1).
3. **Given** a validating session, **When** the peer's Reject at N carries `373=<SOH>`, **Then** fixpp writes Reject 372=3, 371=373, 373=4, NextNumIn N + 1, and `fromAdmin` is not called (S-R4).
4. **Given** an Active session with a clock, **When** the peer's Reject at N has a SendingTime outside the latency bound, **Then** fixpp writes Reject 373=10, 371=52, then a Logout, as for any other MsgType (TC 2(o); owner (b)).

---

### User Story 3 - A frame from the wrong session identity is answered, not dropped silently (Priority: P1)

A peer misconfigures its BeginString or CompIDs mid-session (a failover to a wrongly configured gateway). Today fixpp drops the connection with nothing on the wire and the peer's operators see an unexplained disconnect. After this feature fixpp says why, as TC 2(i) and 2(k) require.

**Why this priority**: it is #738, a Mandatory test case's observable answer, and silent endings are the hardest refusals to diagnose.

**Independent Test**: an Active FIX.4.4 session fed a frame with `8=FIXT.1.1`; another fed a frame with a wrong SenderCompID; read the wire, NextNumIn and the state.

**Acceptance Scenarios**:

1. **Given** an Active FIX.4.4 session with NextNumIn = N, **When** a Heartbeat at N arrives with `8=FIXT.1.1`, **Then** fixpp writes a Logout whose Text names the incorrect BeginString (FIXT.1.1), writes no Reject, NextNumIn becomes N + 1, it waits for the peer's Logout or the bound, then disconnects (TC 2(i); S-R8).
2. **Given** an Active session with `check_comp_id` on and NextNumIn = N, **When** a Heartbeat at N arrives with a wrong SenderCompID(49), **Then** fixpp writes Reject 45=N, 371=49, 373=9, NextNumIn becomes N + 1, then a Logout with Text naming the incorrect value, waits, then disconnects (TC 2(k)).
3. **Given** the same FIX.4.4 session, **When** a Logout arrives with `8=FIXT.1.1`, **Then** it is answered as scenario 1 and not processed as a Logout: no `fromAdmin`, no `reset_on_logout` reset (S-R8).
4. **Given** a validating session, **When** a frame carries both a wrong BeginString and an undefined tag, **Then** fixpp answers the BeginString (scenario 1), not with a Reject (C++ checks BeginString before validation).
5. **Given** an Active session with a clock and `check_comp_id` on, **When** a frame carries both a SendingTime outside the bound and a wrong TargetCompID(56), **Then** fixpp writes Reject 373=10 (371=52) and the SendingTime Logout, not 373=9 (S-R8: SendingTime before CompID).

---

### User Story 4 - Recovery messages and PossDup frames get the same scrutiny as the rest (Priority: P2)

An application audits gap fills it receives, and a counterparty resends a PossDup Logout with a corrupted SendingTime. Today the GapFill never reaches `fromAdmin`, and the PossDup frame skips its OrigSendingTime check and is accepted.

**Why this priority**: same class, smaller audience than Stories 1–3.

**Independent Test**: a GapFill at NextNumIn with a vetoing `fromAdmin`; a PossDup Logout with a valid 122 and `52=garbage`.

**Acceptance Scenarios**:

1. **Given** an Active session with sequence validation on and NextNumIn = N, **When** a GapFill (35=4, 123=Y) at N with 36=N+5 arrives and `fromAdmin` accepts it, **Then** `fromAdmin` is called once and NextNumIn becomes N + 5, as today.
2. **Given** the same, **When** `fromAdmin` vetoes it, **Then** fixpp writes Reject 45=N, 372=4 with the derived reason, NextNumIn becomes N + 1 (not N + 5), and the session stays Active (C++).
3. **Given** an Active session, **When** a Logout at N arrives with 43=Y, a valid 122 and `52=20261301-99:99:99`, **Then** fixpp writes Reject 45=N, 372=5, 371=52, 373=6, NextNumIn becomes N + 1, writes no Logout, calls no `fromAdmin`, makes no reset, and the session stays Active (S-R4; TC 14f).
4. **Given** an Active session, **When** a frame at N arrives with 43=Y and `122=garbage`, **Then** Reject 371=122, 373=6 (was 1).

---

### User Story 5 - A FIXT counterparty that agreed to SessionStatus gets 1409=9 on a too-low Logout (Priority: P3)

A FIXT.1.1 counterparty asks, by agreement, for SessionStatus(1409)=9 on the too-low Logout that SL §4.8.1 describes. An operator turns on one session option; nobody else sees a change.

**Why this priority**: opt-in, and off by default because stock QuickFIX dictionaries Reject 1409=9 (S-R5).

**Independent Test**: a FIXT.1.1 session with the option on and off, fed a too-low frame; read the Logout. A FIX.4.4 session with the option on.

**Acceptance Scenarios**:

1. **Given** a FIXT.1.1 session with the option on, **When** a frame below NextNumIn without 43=Y arrives in Active, **Then** the too-low Logout carries 1409=9 next to its Text.
2. **Given** the option off (the default), **When** the same frame arrives, **Then** the Logout is byte-identical to today's.
3. **Given** a FIX.4.4 session with the option on, **When** the same frame arrives, **Then** the Logout carries no 1409.

---

### User Story 6 - A Session cannot be opened without a clock (Priority: P3)

An embedder opens a `Session` directly, outside an `Engine`, and forgets the clock. Today every frame it writes carries `52=` with no value, which a strict peer Rejects. After this feature `open()` refuses the configuration, as `Engine::start()` already does.

**Why this priority**: #745; reachable only from C++ direct-Session code.

**Independent Test**: open a Session with neither `EngineConfig::clock` nor `SessionConfig::clock_override` set.

**Acceptance Scenarios**:

1. **Given** a Session whose effective clock resolves to null, **When** `open()` runs, **Then** it returns `clock_not_set`, nothing is written, and the session state is unchanged (it may be opened again once configured).
2. **Given** `clock_override` set and `EngineConfig::clock` null, **When** `open()` runs, **Then** it succeeds, as today.

---

### User Story 7 - The acceptor numbers its validate-first Reject from its stored numbers (Priority: P3)

**Why this priority**: #727 is UNCONFIRMED (S-R9); its value is either a fix or a closed issue.

**Independent Test**: the RED cell of FR-021.

**Acceptance Scenarios**:

1. **Given** an acceptor whose store holds next outbound 8 and next inbound 5, **When** the first frame is a Logon at 5 carrying an undeclared tag, **Then** exactly one frame is written: Reject 34=8, 45=5, 371 = the tag; the store and the manager read next outbound 9; the state is NotConnected — or the cell passes on the base, and #727 is closed with it as evidence.

### Edge Cases

- **`43=X` (Boolean, enumerated Y/N)**: 6, not 5 (owner Q3; C++ and J order). Go answers 5; recorded.
- **Format and enumeration on a non-validating session**: only the empty value changes (owner (a)); `7=X` on a non-validating session is still answered as 7 = 1 (B-103-5), and a non-validating `43=X` is still read as not Y. Disclosed.
- **An empty value in the four framing fields** (8, 9, 35, 10): never a 373=4 Reject. An empty 8, 9 or 10 is the framer's (garbled). An empty MsgType(35) as the third field is not garbled today (the header scan tests the tag only), so in Active it is made garbled (SL §4.5.2's closed set names 35): disregarded, counted, no Reject, NextNumIn kept (D-13).
- **An empty MsgSeqNum (`34=`)**: on a validating session the gate answers it, as it does today with 5: Reject 4, 371=34, RefSeqNum(45)=0 (the gate reads the empty number as 0), nothing consumed; the 45=0 is disclosed. On a session without a validator it stays row 8's ending, with a missing, non-numeric or 0 MsgSeqNum (follow-up F-1), not FR-004's Reject.
- **An empty Length or Data value of a Length/Data pair** (D-7): when the header scan faults on the pair (for example an empty Length followed by a non-empty Data), the frame keeps 092's disposition (row 2: 373=5, 371 = the Length tag), a departure from C++ (which answers 4), recorded. A pair the scan reads without a fault (both halves empty, or an empty Data counted by `95=0`) reaches the field checks and gets 4 like any other empty value.
- **An empty field on a Logout (35=5)**: a 35=5 frame keeps its exemption from validation (S-R4), so neither a validating nor a non-validating session Rejects it for an empty value; it is processed as a Logout per 107. Covered by follow-up F-5.
- **An empty SendingTime(52) or OrigSendingTime(122)**: an empty value, so 373=4 ahead of Guard (3)'s 10 and Arm C's 1, as C++ (whose has-value check runs before `verify`) does. A present but malformed 52 on a non-PossDup frame keeps Guard (3)'s 10 (B-009-3, L-038-1), while row 12's 52 on a PossDup frame that reaches stage 1 gets 6: the asymmetry is recorded in B&L.
- **Reject-of-Reject loop bound**: each Reject fixpp writes answers one inbound frame and consumes its own outbound number; fixpp never writes more than one Reject per inbound frame, and never writes a Reject in answer to its own write. A loop between two engines therefore advances one message per peer frame and needs both applications to veto; it is not amplified. A SendingTime failure on an inbound Reject ends the session (Reject 10 + Logout).
- **A Reject that fails validation**: Rejected with the validation reason (row 4) and not delivered to `fromAdmin`; NextNumIn + 1 at the expected number.
- **A Reject below NextNumIn or above it**: the sequence rules apply first, as to any frame (too low: row 13; too high: ResendRequest); only an in-sequence Reject reaches `fromAdmin`.
- **A throwing `fromAdmin` on an inbound Reject or GapFill**: a terminal close with `app_callback_threw`, as for every admin type (row 27).
- **Null clock**: unreachable after FR-020. The Guard (3) "and a clock is set" condition, the empty-52 stamp fallbacks and the liveness writer's "a session may run without a clock" comment stop describing a reachable state; fixpp#684's no-clock leg and the no-clock rows of #689 and #744 become unreachable.
- **FIXT.1.1 against FIX.4.4**: the BeginString cell uses a defined identifier; an undefined one is garbled (SL §4.5.2). The plan first checks that the strict framer accepts `8=FIXT.1.1` on a FIX.4.4 session; if it does not, the frame is garbled there and the cell moves to a pair the framer passes.
- **Logout with a wrong BeginString** (S-R8): answered with the BeginString Logout, not processed (no `fromAdmin`, no reset); a departure from C++ and J (which process it), recorded.
- **Logout with wrong CompIDs**: answered as any CompID mismatch (Reject 9, then Logout), not processed (Assumptions, informed default D-2).
- **Both CompIDs wrong**: 371 names SenderCompID(49) (informed default D-3).
- **The identity Logout does not fit its buffer** (very long CompIDs or BeginString): the session still ends, Disconnected, as 107's Logout-buffer edge does.
- **A frame failing an identity check while fixpp's own Logout is on the wire** (any ending wait): no Reject and no second Logout (FIX 4.4 Vol. 2 p. 25; 107 R8); it is absorbed (105 W-8) and does not end the wait. A peer that answers fixpp's identity Logout with a Logout carrying the same wrong BeginString or CompIDs therefore leaves the wait to run to its bound before the disconnect (TC 2(i)'s wait is optional); that Logout gets no `fromAdmin` and no reset (B-107-1's identity class). Disclosed.
- **A pending too-high mark when the identity Logout is written**: the identity Logout is an ending of fixpp's, so it claims the mark as 107's other ending Logouts do (FR-013).
- **1409 option on, a too-low Logout that does not fit its buffer**: the session still ends, as it does today when the Logout does not fit; the plan states whether the extra field can make a Logout that fits today stop fitting, and B&L discloses it if so.
- **A PossDup Logout with an unparseable 52** (#684): Rejected (row 12), the session stays Active; outside 107's class (beside 107's row D7). Its gap-deadline precedence is Arm C's.
- **Inbound 1409=9 or 10 on a Logon** on a validating FIXT.1.1 session: accepted after FR-019 (today Rejected with 5 by the enumeration).
- **A Reset-mode SequenceReset or a GapFill that fails validation**: the validation Reject, as today.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001** *(row 4; TC 14d; TV §4.2.5, §4.3.2)*: On a validating session, a field present with an empty value MUST draw Reject 373=4 with 371 = that tag, 372, 45 and Text "Tag specified without a value", consuming NextNumIn when the frame is at the expected number (B-423-1) and not delivering the frame, for every datatype (String, Boolean and every type folded into String included), except the framing fields and a Length/Data pair the header scan faults on (Edge Cases; D-7).
- **FR-002** *(row 4; TC 14f; S-R11)*: On a validating session, a non-empty value that fails its datatype's syntax MUST draw 373=6 with 371 = the tag and Text "Incorrect data format for value". This applies to the types whose syntax fixpp's validator already tests (Int and its integer kinds SeqNum and NumInGroup, Length and DayOfMonth, Char, Float and its decimal kinds) and to Boolean (Y or N). The types folded into String (UTCTimestamp, UTCDateOnly, UTCTimeOnly, LocalMktDate, MonthYear, Currency, Exchange and the like) get no syntax check (follow-up F-6). Decimal precision loss keeps 6.
- **FR-003** *(owner Q3; D-8)*: The validator MUST test each field, in wire order, in the order has-value, format, enumeration, then its membership in the message (QuickFIX C++'s `DataDictionary::iterate` order). A value that fails both its syntax and its enumeration gets 6 (e.g. `43=X`); a syntactically valid value outside its enumeration gets 5, as today (TC 14e).
- **FR-004** *(row 4b; owner (a); S-R6)*: On a session without a validator, in Active and LogonReceived, a frame carrying a field other than MsgSeqNum(34) with an empty value MUST draw FR-001's Reject (373=4, 371 = the first such tag in wire order, NextNumIn + 1 at the expected number) and MUST NOT be processed further (no `fromAdmin`, no `fromApp`, no admin action), with FR-001's exceptions and the 35=5 exemption (Edge Cases). It MUST be answered after the BeginString check and before every other field-specific check of the same frame (SendingTime, CompID, the sequence checks, stage 1), as FR-012 orders them and as C++'s has-value check follows its BeginString check and precedes `verify`. Where the plan detects it is the plan's (S-R6).
- **FR-005** *(rows 17, 19, 21, 25, 26, 18's veto; S-R1; S-R10)*: Every Reject that answers a `fromAdmin` veto MUST carry the 373 that `wire_error_to_session_reject_reason` gives for the error `fromAdmin` returned. An error the map does not name MUST give 99 (Other). 373=3 MUST NOT be sent for a veto. This holds for the admin veto of 0, 1, 2 and 3, the SequenceReset (Reset mode) veto, the GapFill veto, the Logout vetoes and 107's owed-claim Rejects; for those, the reason travels with the pending mark from its receipt to its claim. Which Rejects are written, and when, stays 107's (R2, R8, R19, R27, R28). RefTagID(371) and Text(58) on a veto Reject are the plan's (S-R1). **Every session Reject fixpp writes** (not only a veto's) MUST take QuickFIX C++'s version-dependent shape (S-R10), judged against the session dictionary: 371, 372 and 373 only where its Reject message declares them, and 373 only when its enumeration defines the reason. Where 373 is omitted, Text(58) names the reason. Below FIX.4.2, Text carries the offending tag as "<text> (<tag>)", as C++'s `populateRejectReason` does. The plan's research states the exact rule, and B-101-4 is amended. No public API changes.
- **FR-006** *(S-R2, by construction)*: No Reject builder or helper MUST supply a reason its caller did not name; every call site names its 373. The map's fail-closed default MUST NOT return 3 (it returns FR-005's 99; FR-005's shape rule decides whether 373 is written). Comments that describe 3 as "other" or "unsupported message type" are corrected.
- **FR-007** *(row 23; TC 2(q), 2(r); C++)*: An application MsgType in Active with no Application registered MUST draw: Reject 373=11, no 371, when the judging dictionary (the session's, or on FIXT the frame's route) does not define the MsgType; otherwise BusinessMessageReject 35=j with 45, 372 and 380=3 on a FIX.4.2-or-later BeginString, and below FIX.4.2 a Reject with Text "Unsupported message type" (its other fields per FR-005's shape rule). NextNumIn handling stays today's (consumed, persisted).
- **FR-008** *(row 18; TC 7; owner Q2; S-R3)*: A valid inbound Reject (35=3) at NextNumIn in Active MUST be delivered to `fromAdmin` once, MUST produce a log record carrying its RefSeqNum(45) and, where present, RefTagID(371), RefMsgType(372), SessionRejectReason(373) and Text(58), and MUST advance NextNumIn by one, persisted; the session stays Active and nothing is written. A veto MUST draw a Reject with 45 = the inbound Reject's MsgSeqNum, 372=3 and FR-005's reason; NextNumIn stays advanced; the session stays Active. A throw ends the session as for every admin type.
- **FR-009** *(rows 4, 7, 18; owner (b); S-R4)*: An inbound Reject MUST no longer be exempt from the validate gate (validating sessions) or Guard (3)'s SendingTime check, and MUST be subject to FR-011's CompID answer; one that fails any of them MUST draw that check's answer and MUST NOT reach `fromAdmin`. A Logout (35=5) MUST keep both exemptions (S-R4; follow-up F-5).
- **FR-010** *(row 5; TC 2(i); S-R8)*: In Active, a frame whose BeginString(8) differs from the session's MUST draw a Logout whose Text(58) names the received BeginString, no Reject, an advance of NextNumIn by one whatever the frame's MsgSeqNum (C++), persisted, then the ending wait for the peer's Logout (B-105-2's bound), then the disconnect. The frame MUST NOT be processed, a Logout included (no `fromAdmin`, no reset).
- **FR-011** *(row 6; TC 2(k); S-R8)*: In Active with `check_comp_id` on, a frame whose SenderCompID(49) or TargetCompID(56) does not match MUST draw Reject 373=9 with 371 naming the mismatched field (49 when both mismatch), 45, 372 and a Text, NextNumIn + 1 at the expected number, then a Logout whose Text names the mismatched field and the received value, then the ending wait, then the disconnect. This applies to every MsgType, 35=3 and 35=5 included; the frame is not processed. With `check_comp_id` off, behaviour is today's (B-028-1).
- **FR-012** *(S-R8; C++ order)*: For a frame with several faults the first check in this order MUST decide the answer: the garble and fault tests (rows 1–2), then BeginString (FR-010), then the empty value (FR-001/FR-004) and the validate gate, then SendingTime (Guard (3)), then CompID (FR-011), then 105's ending-response test (a Logout while a wait armed after Active is open), then the sequence checks.
- **FR-013** *(107 FR-010, FR-011, FR-013)*: FR-010's and FR-011's Logout MUST be an ending of fixpp's in 107's sense: it claims a pending too-high mark (its reset under the knob unless the mark is vetoed, its owed Reject) once it gets its MsgSeqNum; while it or any other Logout of fixpp's is on the wire, a frame failing an identity check draws no Reject and no further Logout and is absorbed as 105's W-8 absorbs a further ending today, so it does not end the wait; one rule for every armed wait (107's, LogoutSent's and the identity Logout's): the wait ends at a peer Logout that passes the identity checks, or at its bound (B-105-2), then the disconnect; if the identity Logout cannot be built or written, the session still ends Disconnected.
- **FR-014** *(row 21; S-R3; C++)*: An in-sequence GapFill (35=4, 123=Y) with sequence validation on MUST be delivered to `fromAdmin` once before NewSeqNo(36) is applied. Accepted: today's handling. Vetoed: FR-005's Reject (372=4), NewSeqNo not applied, NextNumIn left at the GapFill's MsgSeqNum + 1 (consumed, persisted), the resend state (AwaitingResend) unchanged, the session Active.
- **FR-015** *(row 19)*: A vetoed Reset-mode SequenceReset MUST keep today's outcome (the reset not applied, NextNumIn not consumed) and carry FR-005's reason; the code comment that says the reset is applied is corrected.
- **FR-016** *(row 12; #684; S-R4; D-11)*: A PossDup frame that reaches stage 1 with a parseable OrigSendingTime(122) and a SendingTime(52) that is unparseable or out of range MUST draw Reject 373=6 with 371=52; an absent 52 draws 373=1 and an empty one 373=4 (D-11). Each consumes NextNumIn at the expected number, and the frame MUST NOT be processed. For a Logout: no reply Logout, no `fromAdmin`, no reset, and the session stays Active. The gap-deadline precedence is Arm C's.
- **FR-017** *(row 10; TC 14f)*: A PossDup frame whose OrigSendingTime(122) is present and not empty but unparseable MUST draw 373=6 with 371=122 in place of today's 1; an absent 122 keeps 1 (TC 2(g)).
- **FR-018** *(row 13; #734; S-R5)*: A new session option, off by default, MUST make every too-low Logout fixpp writes on a FIXT.1.1 session carry SessionStatus(1409)=9: the Active too-low Logout (Arm B, the gap-deadline and AwaitingResend routes that write it), 107's too-low peer-Logout reply, and the too-low Logon Logout of B-104-6. Off: byte-identical to today. A non-FIXT session MUST never carry 1409. 1409=10 is never sent by this feature. Which configuration surfaces carry the option is the plan's (C++ `SessionConfig` and TOML at least).
- **FR-019** *(S-R5)*: `dictionaries/FIXT11.xml`'s field 1409 MUST gain values 9 (ReceivedMsgSeqNumTooLow) and 10 (ReceivedNextExpectedMsgSeqNumTooHigh), as SL §11.12 defines and fixpp's `FIX50SP2.xml` already lists; generated code and goldens follow. A recorded divergence from QuickFIX's FIXT11.
- **FR-020** *(#745)*: `Session::open()` MUST refuse, with `clock_not_set` and before any observable change, a configuration whose effective clock (`clock_override`, else `EngineConfig::clock`) is null, as `Engine::start()` refuses a null `EngineConfig::clock` (B-041-2). After it, no frame fixpp writes carries an empty SendingTime(52), and Guard (3) runs on every non-exempt frame.
- **FR-021** *(row 30; #727; S-R9)*: The plan MUST first run User Story 7's RED cell on `43b56978` (outbound seeded at 8; `kOut`'s `static_assert` in `tests/session/test_106_identity_first.cpp` relaxed by a per-cell seed). If it reproduces: the acceptor's validate-first Reject MUST be numbered from the store's next outbound number (34=8, store and manager then 9, state NotConnected), with an initiator twin as the control. If it is refuted: no production change, and #727 is closed with the cell as evidence.
- **FR-022**: Every row marked CONFORMS or OUT MUST keep today's observable behaviour; the plan cites the cell that pins each, or adds one.
- **FR-023**: The records in "B&L and catalogue delta" below MUST be written in the same PR.
- **FR-024** *(S-R7)*: The follow-ups F-1 to F-6 (Out of scope) MUST be filed as labelled issues folded into existing batches before the PR merges.

### Key Entities

- **Refusal arm**: a point where the Active session decides not to process an inbound frame; its observables are the frame written (Reject, BusinessMessageReject, Logout, nothing), its 373/380/371/372/45/58, NextNumIn and its persistence, the callbacks reached, and whether the session ends.
- **Veto reason**: the `core::error` a `fromAdmin` returns, mapped to a 373 by FR-005; it travels with a pending too-high mark until the mark is claimed.
- **The 1409 option**: a per-session setting, off by default, effective on FIXT.1.1 sessions only.

### B&L and catalogue delta

Edit the **live** `spec/behaviors-and-limitations.md` only (resolved rows move to the closed file).
- **Close**: `L-075-1` (no reason 4; DV-2), `L-509-1` (the PossDup 52 fall-through).
- **Amend**: `B-075-4` — closed for the types FR-002 checks; its empty-value example (`54=` → QuickFIX 6) gains its condition: it holds only with QuickFIX's `ValidateFieldsHaveValues` off (the 075 golden's `checkFieldsHaveValues=false`); at QuickFIX's defaults the answer is 4. `B-041-1` — "the 35=3/35=5 no-reject-loop exemption is preserved" becomes 35=5 only. `B-103-5` — a validating session's `7=` / `7=X` now gets 4 / 6. `B-028-1` (a) and `L-028-2` — the BeginString mismatch and the CompID mismatch are answered (FR-010, FR-011). `B-105-1` — "an invalid BeginString or CompID closes at once" becomes the identity Logout's wait. `B-107-1` — the identity class's handling (answered, still no `fromAdmin` and no reset) and its departures-table row "A Logout whose BeginString differs"; `B-104-1`'s identity exception keeps its no-reset text (re-read and confirm). 107's U-13 row: the identity failures now write a Logout that claims a pending mark; U-13 narrows to the endings that still write nothing. `B-009-3` / `L-038-1` — note row 12's 6 against Guard (3)'s 10. `B-041-2` — `Session::open()` refuses a null clock too. `B-104-6` — "no 1409" gains the option. `B-101-4` — amended (S-R10): the Reject's 371, 372 and 373 follow the session dictionary's Reject message and 373 enumeration (FR-005). `B-105-2` — the identity Logout's wait and its W-8 absorption (FR-013).
- **I-5** (`specs/005-session-establishment-fsm/data-model.md`, amended by a note in this feature's data model, not by editing 005): "no Reject or Logout is itself rejected" becomes: a Logout is not Rejected for its SendingTime or by the dictionary (follow-up F-5); an inbound Reject is Rejected when it fails validation, SendingTime or CompID, or when `fromAdmin` vetoes it; at most one Reject answers any inbound frame.
- **New departures from QuickFIX** (a 108 section's table): 371 on the CompID Reject (TC 2(k); the engines omit it); a Logout with a wrong BeginString is not processed (C++ and J process it); 1409 values 9 and 10 in FIXT11 and the 1409 option, off by default; the 35=5 exemptions kept (S-R4); row 12's 6 vs Guard (3)'s 10; the Length/Data empty value the header scan faults on (092's 5, C++ 4; D-7); reason 99 on FIX.4.3 (no 373, D-10); a veto Reject carries no RefTagID (an `expected_t` error names no tag; C++'s exception does); the validator's per-field order (D-8) follows C++, a change from 101's membership-first walk; a non-validating session checks no format (C++ checks none either without a dictionary; Go and J differ); the BeginString advance is unconditional (Go does not advance); `fromApp` vetoes always draw a BusinessMessageReject 380=0 (C++ derives the reply from the exception type); a Logout with an empty field is not Rejected (C++ answers 4).
- **Catalogue**: TC-005 — the #612 narrowing lifts ("neither delivered to fromAdmin nor logged" goes) and "no Reject of a Reject" is restated with the veto; TC-010 — 14d and 14f (and 14e kept) witnessed on FIX.4.2, FIX.4.4 and FIXT.1.1, with the row's status set by the sub-cases still open; TC rows for 2(i) and 2(k) cite their new cells. `spec/coverage-index.md` follows.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: Every IN row of the class table except row 30 (SC-008) has at least one witness cell that is RED on `43b56978` and GREEN on the feature branch, and each such cell turns RED again when its row's production change is reverted (a mutant run, not a grep).
- **SC-002**: TC 14d, 14e and 14f are witnessed on FIX.4.2, FIX.4.4 and FIXT.1.1 sessions (the versions FIX-TC §4.1 names), 14d on a validating and a non-validating session, each cell asserting the Reject's 45, 371, 372, 373, 58 and NextNumIn; 14f's claim is scoped to FR-002's datatypes (S-R11; the types folded into String are follow-up F-6).
- **SC-003**: TC 7 is witnessed with `fromAdmin` delivery, the log record and NextNumIn + 1; a veto cell asserts the Reject of the Reject; TC-005's catalogue row loses its #612 narrowing.
- **SC-004**: TC 2(i) and 2(k) are witnessed (FIXT.1.1 against FIX.4.4 for 2(i)), each asserting the frames written, their Text, NextNumIn and the disconnect after the wait; the order cells of User Story 3 (scenarios 4 and 5) pass.
- **SC-005**: No session path writes 373=3: a census of every Reject call site (FR-006's recipe: every caller of the builders, each read for a named reason) finds none passing 3, and a mutant that restores an implicit 3 turns a cell RED.
- **SC-006**: With the 1409 option off, every existing too-low-Logout cell passes with its assertions unmodified; with it on, FR-018's Logouts on FIXT.1.1 carry 1409=9 and a FIX.4.4 one does not.
- **SC-007**: `Session::open()` with no effective clock returns `clock_not_set` (cell RED on the base); every cell that opened a clockless Session is given a clock and passes (enumerated by running the suite with the refusal in place, since a grep cannot see a default-constructed `EngineConfig`).
- **SC-008**: Row 30's RED cell is either GREEN after the fix or recorded as refuted with #727 closed (S-R9).
- **SC-009**: Every CONFORMS and OUT row keeps its pinning cells passing with their assertions unmodified (FR-022); the cells that pinned an IN row's old behaviour are re-pinned, each named in the plan (re-derive the old pins with `git grep -nE 'I-5|NoRejectLoop|InboundReject|wire_field_value_out_of_range|FallsThrough' -- tests` and read each hit).
- **SC-010**: Two validating fixpp sessions on the same BeginString exchange every Reject fixpp can write in this feature, and neither Rejects the other's Reject, on FIX.4.0, FIX.4.1, FIX.4.2, FIX.4.3, FIX.4.4 and FIXT.1.1 with the stock dictionaries (S-R10). The cell asserts each written Reject passes the receiving session's validate gate.

## Assumptions

- **Dependencies.** Lane W2 (B96, fixpp-parallel) edits `validator.hpp`'s group walk and possibly `table_view.hpp`'s group accessors; B106 (this feature's validator half) edits other functions of the same files (W2 findings §3–4). B106 merges first and W2's #666 rebases on it; a cell that pins a reason on a group-member field can move under both, and the later PR re-pins it.
- **C ABI and Python.** The C ABI has no `fromAdmin` (`CapiApplication` overrides none, B-107-1), so a C session's veto rows are unreachable, as in 107; the wire changes (reasons, the identity answers, the empty value) are behaviour seen through it. New `core::error` slots for the empty value and the bad format map through `src/capi/error.cpp`; whether that adds a `FIXPP_ERR_*` code or bumps the C ABI is the plan's, by 107 R4's precedent (bump only if a C function returns differently). Python wraps the C ABI. #745 is not C-reachable: `fixpp_engine_start` already refuses a null clock (B-050-1).
- **Appendix A triggers** (constitution Appendix A): Wire format / parser (validator changes; and the parse path if S-R6's detection lands there, which also needs a §VIII.2 paired bench and a re-check of the W2 overlap on `parser.hpp` / the offset table); Session FSM (the identity endings, the GapFill and Reject dispatch, recovery semantics); Error semantics (new `core::error` slots); Codegen layout (FIXT11.xml, goldens move); ABI surface only if the plan adds a C code. Gate A applies, with `/clarify`, `/analyze` and the plan sign-off (delegated, Article X §6 / XII §9).
- **#745's blast radius.** Cells that open a Session without a clock exist (B-041-2 notes test builders relying on the inert guard); the plan enumerates them by running the suite with the refusal in place and gives each a clock, re-stamping 52 where Guard (3) now runs.
- **Informed defaults** (points the rulings leave silent, settled by the owner rule; each flagged for review at merge):
  - **D-1 (row 28)**, accepted by S-R13: a `fromApp` veto keeps BusinessMessageReject 380=0. FIX routes business-level rejections to the application layer (SL §4.5.4), and BMR is that layer's reject. C++ instead derives a session Reject or a BMR from the exception type, which an `expected_t<void>` error does not carry. Recorded as a departure.
  - **D-2 (CompID mismatch on a Logout)**, accepted by S-R12: Guard (2) exempts no MsgType, so S-R4's "35=5 keeps its exemptions" means the SendingTime and validate-gate exemptions only. TC 2(k) has no exemption, and C++ answers a Logout's CompID failure with Reject 9 and a Logout. FR-011 therefore applies to 35=5 too. The frame is not processed, which keeps 107's identity class (no `fromAdmin`, no reset).
  - **D-3**: when both CompIDs mismatch, 371 names SenderCompID(49).
  - **D-4**: resolved by S-R10 (FR-005's shape rule covers the fields of a Reject below FIX.4.2, row 23's included).
  - **D-5 (FR-012's order)**: BeginString before the validate gate is C++'s order (`UnsupportedVersion` is raised before validation); the rulings name only SendingTime-before-CompID.
  - **D-6 (the empty value on a non-validating Logon)**: the establishment arms are outside S-R7's class; their handling of an empty value is unchanged and is in follow-up F-6.
  - **D-7 (the Length/Data exception)**: read against `length_data_carry::read_value`, the header scan faults on a Length/Data pair only when the count does not land on the SOH that ends the Data. An empty Length followed by an empty Data, or an empty Data counted by a Length of 0, is read without a fault. The spec's pair exception therefore narrows to the frames the scan faults on (092's row 2). A pair read without a fault gets FR-001's or FR-004's 4, as C++ answers (TV §4.3.2 has no exception). Read, not run: the plan's first cell pins the scan's reading.
  - **D-8 (the validator's per-field order)**: owner Q3 orders format before enumeration only. For a field with several faults fixpp follows QuickFIX C++'s `DataDictionary::iterate`: has-value, format, enumeration, then membership in the message. A tag the dictionary defines for another message, carrying a bad value, therefore gets 6 or 5 where it got 2. An undefined tag is unchanged, because the table has no type or enumeration for it. Walked in wire order, the first field with any fault decides the reason, as in C++.
  - **D-9 (the inbound Reject's log record)**: every in-sequence inbound Reject that passes its checks gets one record (S-R3: "an inbound Reject is logged"), with no rate gate. Each is a sequenced message that consumes NextNumIn, unlike the garbled frames 105 rate-bounds. The logger's overflow policy bounds the cost, and the peer's Text(58) is carried in the record's bounded inline argument.
  - **D-10 (reason 99 on FIX.4.3)**: FIX.4.3's 373 enumeration ends at 17. A Reject with reason 99 on FIX.4.3 omits the 373, and its Text is "Other" (SL §11.11's name for 99; QuickFIX has no literal for it). C++ writes 373=99, which a validating FIX.4.3 peer Rejects (SC-010). Recorded as a departure.
  - **D-11 (stage 1 on a frame the empty-value check does not judge; plan, 2026-12-01)**: after FR-009 and FR-020, only a Logout reaches PossDup stage 1 with an unusable 52, and a Logout is exempt from the empty-value check (S-R4). So an absent or empty 52 or 122 on a PossDup Logout is stage 1's to answer. For both fields: absent → 1 (TC 2(g); C++'s RequiredTagMissing), empty → 4 (TC 14d), present but unparseable → 6 (TC 14f; FR-017). Before this default, FR-016 gave an absent 52 the answer 6.
  - **D-12 (a Logon while Active with no Application; plan, 2026-12-01)**: row 24 is OUT (F-3), but its no-Application leg goes through row 23's arm, whose 373=3 FR-006 forbids. 35=A is not an application MsgType, so FR-007's BusinessMessageReject does not apply. It keeps a session Reject whose reason is named 99 (Other), with FR-005's shape. Its pinning cell counts the Reject, not the reason, and passes unmodified.
  - **D-13 (an empty MsgType in Active; plan, 2026-12-01)**: read against `scan_frame_header`, an empty 35 as the third field passes the garble test today. A validating session answers it with 11; a session without a validator dispatches it by an empty MsgType. SL §4.5.2's garbled conditions name MsgType(35), and this spec's edge case meant it to stay garbled, so the Active arm's garble test is widened to an empty third-field MsgType. The establishment arms are unchanged (S-R7).
- **Evidence notes.** The rulings record and `issue-batches.md` said `Engine::open` refuses a null clock. The gate is `Engine::start()`, which calls `validate_engine_config`; there is no `Engine::open`. This is recorded as a correction with S-R10 to S-R13, and 108 corrects #745's text and `Session::open`'s comment. The owner's widening (b) and S-R4 spoke of 35=3 being exempt from the CompID check; Guard (2) exempts no MsgType (S-R12).

### Out of scope

- Establishment rows 29 and 31–41 (104/106 surface), except FR-018's too-low Logon Logout under the option.
- **F-1** row 8: a MsgSeqNum missing, unparseable or 0 ends the session silently.
- **F-2** row 16: a Heartbeat with an unknown TestReqID ends the session silently.
- **F-3** row 24: a Logon (35=A) while Active is delivered to `fromApp`.
- **F-4** row 32: the acceptor's Logon SendingTime Reject without a Logout (C++ sends both), filed if the plan confirms it diverges.
- **F-5** the 35=5 exemptions from SendingTime, validation and the empty value (S-R4), with the 1409=9 interop constraint.
- **F-6** the types folded into String, which FR-002 leaves without a syntax check (S-R11), and D-6's empty value on a non-validating Logon.
- Format checks on a non-validating session (only the empty value changes).
