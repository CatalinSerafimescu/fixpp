# Feature Specification: Active-state refusal endings — an unusable MsgSeqNum, a second Logon and an unknown TestReqID get the answer FIX gives, not a silent end

**Feature Branch**: `109-active-refusal-endings`

**Created**: 2026-12-31

**Status**: Draft

**Input**: Lane S3c: fixpp#752, #753, #754 (owner, 2026-12-31: ahead of S3b) and #781 (owner, same day: in this lane). The owner's answers and the orchestrator's rulings S3c-R1 to S3c-R3 are in the parent repository's `decisions/speckit/109-active-refusal-endings-owner-rulings.md`; this spec encodes them and does not reopen them. Rulings S3c-R4 to S3c-R23 settle what the first draft, Gate A and the model check left open; the owner approved S3c-R6 and S3c-R15 (FR-017) and S3c-R7 (FR-018) on 2026-12-31.

## Context & Problem

Four kinds of inbound frame reach an Active session today and get either a silent end or the wrong answer. A counterparty then sees a dropped connection with no reason, or its Logon is handed to the application as a business message.

Every "today" statement was read in source at fixpp `7ad9389b` and not run. Evidence (parent repository): `research/findings/s3c-752-753-754-2026-12-31.md` (sources, engines, per-route tables). This spec names functions, not line numbers.

**Four words for MsgSeqNum(34)**, used throughout:

| Word | Meaning |
|---|---|
| absent | the frame carries no 34 |
| unreadable | 34 is present and is empty, or holds any byte that is not a digit (a sign included) |
| zero | every byte is a digit and the value is 0 |
| overflowing | every byte is a digit and the value is above 4294967295 |

"Unusable" is absent, unreadable or zero. Leading zeros stay accepted.

### What the official FIX documents say

- **34 missing** (SL §4.5.3, p. 27): "a Logout(35=5) message should be sent, terminating the FIX connection with the Text(58) field describing the missing field". FIX 4.4 Vol. 2, p. 30, agrees.
- **34 empty or malformed** (TC 14d and 14f, p. 15, Mandatory): a Reject with 373=4 or 373=6, and "Increment NextNumIn". SL §4.5.4 (p. 27) says the same of any rejected message.
- **34 below NextNumIn** (SL §4.8.1, p. 33; TC 2(c), p. 8): a Logout, "MsgSeqNum too low, expecting X but received Y". Above it (TC 2(b)): a ResendRequest. A SeqNum is digits only and positive (TV §6.2.2, p. 15).
- **Ending with an error** (SL §4.6.4, pp. 32–33): "In general, a Logout(35=5) message should always be sent prior to shutting down a connection", with a descriptive Text(58).
- **A Logon asking for a reset the peer does not support** (SL §4.4.2, p. 25): "a Logout(35=5) with Text(58) indicating that resetting the sequence number is not supported and then terminate the transport layer connection". A second Logon without 141=Y on a live connection is not named.
- **A session message with 43=Y** (SL §4.8.7, p. 39): "should perform sequence number processing (increment NextNumIn) only".
- **A Heartbeat with another TestReqID** (SL §4.5.5, p. 28): not a valid response. Nothing says to end the session at that Heartbeat; the state matrix (SL §4.10, row 14) says to process inbound messages while waiting.

### What QuickFIX does

Read at C++ v1.16.0, J 3.0.2 and Go v0.9.12; not run.

| Frame | C++ | J | Go |
|---|---|---|---|
| 34 absent | with a dictionary: no frame, number kept, stays up (35=4 and 35=A draw a Reject without 45); without: silent disconnect, but a Logout, a ResendRequest and a Reset-mode SequenceReset are processed | Logout "Received message without MsgSeqNum", disconnect | Reject 1, +1 |
| 34 unreadable | with a dictionary, and an empty one without it too: no frame, number kept, stays up (an empty one on 35=4 or 35=A draws Reject 4); a non-digit one without a dictionary: silent disconnect, but a Logout and a Reset-mode SequenceReset are processed | no Reject | not a number: Reject 6, +1 |
| 34 zero | the too-low Logout, disconnect; a Logout, a ResendRequest and a Reset-mode SequenceReset are processed | the same Logout | the same Logout, then waits |
| second Logon, no 141=Y | silent disconnect, number kept, at any number | the same | an acceptor answers with a Logon |
| second Logon, 141=Y | resets, answers with a Logon | resets | resets, and an acceptor answers |
| Heartbeat, unknown 112 | not compared | not compared | not compared |

### What fixpp does today, and what it must do

Each row is the frame with no other fault, and rows 2, 3 and 5 are not a second Logon or a Reset-mode SequenceReset. The Precedence section governs every combination.

| # | Frame in Active | Today | Required | Authority |
|---|---|---|---|---|
| 1 | 34 absent, not a Logout | validating: Reject 1, 45=0, stays up; otherwise a silent end; a Reset-mode SequenceReset is applied | Logout with Text, number kept, the wait | SL §4.5.3 (#752) |
| 2 | 34 unreadable, not a Logout | validating: Reject 4 (empty) or 6 (`X`), number kept, but `-5` passes the validator and ends silently; otherwise a silent end | Reject for reason 4 or 6, with or without a validator (X-6), stays up; NextNumIn follows the switch (FR-017) | TC 14d, 14f; owner Q2 (#752) |
| 3 | 34 zero, not a Logout | silent end | the existing too-low Logout; with 43=Y, the rules of any possible duplicate below NextNumIn | SL §4.8.1, TC 2(c), 2(e) (#752) |
| 4 | a Logout whose 34 is unusable | silent end, no reply | one reply Logout with Text, no wait | SL §4.6.4 (#752) |
| 5 | 34 overflowing | silent end on every session | treated as one above NextNumIn under the session's own settings (X-2): with sequence validation on, a ResendRequest | TC 2(b) (#752) |
| 6 | a Heartbeat with a 112 never sent on this connection, a TestRequest pending | silent end, on four routes | neither answers nor ends | owner Q1 (#753) |
| 7 | a second Logon, 43 not Y | in sequence: `fromApp`, or Reject 99 with no Application; above: ResendRequest; below: the too-low Logout, which is also what a normal reset Logon (34=1, 141=Y) draws | Logout with Text at any number; never `fromApp` | SL §4.6.4; C++ for ending (#754) |
| 8 | a second Logon, 43=Y | `fromApp` in sequence, and below NextNumIn with `redeliver_poss_dup` on | sequence processing only | SL §4.8.7 (#754) |
| 9 | a second Logon the header scan cannot read (malformed tag, Length/Data mismatch) after a 34 from 1 to 4294967295 | silent end (`dispose_unparseable_`, row D-3) | row 7's ending | owner Q6 (#781) |
| 10 | a frame of rows 1, 3, 7 or 9, or any frame that draws an ending through `send_ending_logout_`, while `close()`'s own Logout is being written | the session records Disconnected at the frame and `close()` returns without the peer's Logout | absorbed; `close()`'s own ending governs | S3c-R3 |

### Scope

Active only. LogonReceived gets the Rejects of row 2 (as 108's Rejects apply there) and keeps its silent endings: `inbound_logout_leaf_` writes in Active only, and a peer frame meets that state only while a `close()` or stop is under way (`L-092-8`; fixpp#760).

## Normative References

Each entry is the coverage index's `[DocAbbrev §X] Title`; pages are a trailing note. In the body "SL §x", "TC x" and "TV §x" abbreviate the bracketed forms.

- [FIX-SL §4.4.2] Using ResetSeqNumFlag(141) for 24-hour connectivity (p. 25)
- [FIX-SL §4.5.3] Missing sequence number (p. 27). The index's title adds "gap detection → ResendRequest"; the section is about a message without 34, so the index entry is corrected with this PR's rows.
- [FIX-SL §4.5.4] Rejecting invalid messages (Reject 35=3) (p. 27)
- [FIX-SL §4.5.5] Test Request processing (p. 28)
- [FIX-SL §4.6.4] When to terminate without Logout(35=5) (invalid BeginString/CompID cases) (pp. 32–33)
- [FIX-SL §4.8.1] Ordered message processing (p. 33)
- [FIX-SL §4.8.2] Request retransmission of messages (ResendRequest) (p. 34)
- [FIX-SL §4.8.3] Responding to ResendRequest(35=2) (p. 35)
- [FIX-SL §4.8.4] Possible duplicates (PossDupFlag semantics) (p. 36)
- [FIX-SL §4.8.5] Gap fill process (SequenceReset-GapFill) (p. 37)
- [FIX-SL §4.8.7] Processing inbound possible duplicate messages (p. 39)
- [FIX-SL §4.8.8] Processing gaps for session layer messages (admin msg gap-fill) (p. 39)
- [FIX-SL §4.10] FIX session state matrix (row 14, p. 43)
- [FIX-TC §4 scenario 2] Receive Message Standard Header (2(b), 2(c), 2(e); pp. 8–9)
- [FIX-TC §4 scenario 11] Receive Sequence Reset (Reset) (p. 14)
- [FIX-TC §4 scenario 14] Receive application or session layer message (14b, 14d, 14f; p. 15)
- **Owed to the coverage index before the PR's rows land:** FIX-TV §6.2.2, the SeqNum datatype (p. 15); FIX 4.4 Vol. 2, the missing-MsgSeqNum rule (p. 30), under FIX44-V2.

## Decision basis (owner rule, 2026-11-27)

FIX documents first; where they do not settle a point and there is no obvious downside, QuickFIX's behaviour (C++ first); correctness over both; every departure from QuickFIX recorded in B&L. An earlier fixpp clause is not a reason.

**What this replaces:** the last part of 105's D-d ("Only a 112 fixpp never sent on this connection ends the session"), by owner Q1; 108's S-R14/D-12 (Reject 99 for a second Logon with no Application); 092's row D-3 in Active; 108's "consumes nothing" for an empty 34; 103's LO-2 outcome for a frame that is not a Logout (see Test delta).

## Precedence

For a frame with several faults the first row that matches decides. Step ids are 108's (its data model, E-1); **new** or changed steps are marked. "Kept" is NextNumIn unchanged. The last column applies while fixpp's own Logout is on the wire or being written (`own_logout_on_the_wire_()`: an armed ending wait, `close()`'s phase-1 Logout, the liveness give-up's, an acknowledgement). Two of these never reach step 10a-i: a Logout that meets an armed wait is answered by step 8 at the latest, and a frame that arrives while the bound acknowledges a too-high Logout is dropped before step 1, as today.

| Step | Condition | Answer | NextNumIn | While fixpp's own Logout is on the wire |
|---|---|---|---|---|
| 1 | garbled, or the third field is not 35 | disregarded | kept | the same |
| 2 **changed** | the header scan faulted: a 35=A whose 34 was read before the fault and is a number from 1 to 4294967295 | Logout "Logon received while logged on", the wait (FR-009) | kept | absorbed |
| 2 | any other faulted frame, a Logon included when its 34 before the fault is absent, unreadable, zero or overflowing | 092's row, unchanged; the switch does not apply | 092's | 092's |
| 3a | a Logout, while the identity Logout's wait is open | ends the wait (108) | kept | — |
| 4 | wrong BeginString | 108's Logout | +1 | absorbed |
| 4b **new** | 34 absent, not a Logout | Logout "Received message without MsgSeqNum", the wait (FR-001) | kept | absorbed |
| 5a, 5b, 5c | the validate gate, or the first empty value; an absent 49 or 56 | 108's Reject | as 108; with an unreadable 34, the switch (FR-005, FR-017) | no Reject; the advance stands |
| 6 | SendingTime | 108's Reject, then Logout (X-4) | the same | no Reject, no ending; the advance stands |
| 7 | a wrong CompID | 108's Reject, then Logout (X-4) | the same | absorbed, kept |
| 8 | a Logout, while a wait armed from Active is open | ends the wait, whatever its 34 (105, 107) | as today | — |
| 8b **new** | 35=A, 43 not Y | Logout: 141=Y "Resetting sequence numbers while logged on is not supported", else "Logon received while logged on"; the wait (FR-008) | kept | absorbed |
| 9 | a Reset-mode SequenceReset | 108's steps 9a to 9b, whatever its 34 (TC 11) | 108's | as today |
| 10a-i **new** | a Logout whose 34 is absent, unreadable or zero | one reply Logout, no wait (FR-006) | kept | in `close()`'s: nothing more written, the session ends at the frame; in the give-up's: absorbed, or with a timeout of 0 the session ends at the frame, both as today |
| 10a-ii **new** | 34 unreadable | Reject 4 (empty) or 6, 371=34, 45=0 (FR-003) | the switch (FR-004, FR-005, FR-017) | no Reject; the advance stands |
| 10a-iii **new** | 34 zero, 43 not Y | the too-low Logout, "... but received 0", the wait, whatever `validate_sequence_numbers` (FR-002) | kept | absorbed |
| 10a-iv **new** | 34 zero, 43=Y | goes on to step 10c, then below NextNumIn | kept | as any such frame |
| 10a-v **new** | 34 overflowing | goes on as above NextNumIn (FR-007) | kept | as any such frame |
| 10b onward | the sequence and message-type steps | 108's, with FR-011 for the Heartbeat and FR-010 for a 43=Y Logon | as today | as today |

**Pairs whose answer moves because a new step takes the frame:**

| Frame | Before | Now |
|---|---|---|
| 34 absent and any fault of steps 5a to 7 (not a Logout) | that step's Reject | step 4b's Logout |
| 34 absent on a Reset-mode SequenceReset | applied, or Reject 1 on a validating session | step 4b's Logout: SL §4.5.3 has no exemption, and TC 11 speaks of the number's value |
| a second Logon with 34 absent | silent end, or Reject 1 | step 4b's Logout |
| a second Logon above NextNumIn, also during a resend or past the resend gap deadline | ResendRequest; ignored; the deadline's Logout | step 8b's Logout |
| 34 unreadable, 43=Y, 122 absent or malformed | silent end | step 10a-ii's Reject, naming 34 and not 122 |
| 34 unreadable on a Heartbeat with the pending 112 | silent end | Reject; the TestRequest stays pending |
| 34 unreadable past the resend gap deadline, at steps 5a to 5c and 10a-ii | silent end, or that deadline's Logout | a frame that advances under FR-005 and FR-017 (43=Y, switch true): the Reject; any other: that deadline's Logout, no Reject |
| 34 zero, 43 not Y, with sequence validation off | silent end | the too-low Logout; never delivered |

**Pairs that do not move** (before the resend gap deadline, C-2.6)**:** a second Logon with a field the gate or step 5b refuses still draws that Reject, is not consumed and leaves the session up (C++ validates before it judges the Logon). So on a validating session a second Logon with `34=X` draws Reject 6, where a session without a validator ends with step 8b's Logout. A Logout with an unusable 34 and no 49 or 56 keeps 108's Reject 1. A Reset-mode SequenceReset with an unreadable 34 is Rejected by a validating session's gate when the 34 is empty or not an integer; `-5` passes the gate and goes on to step 9, as any unreadable 34 does without a validator.

### Exceptions that apply throughout

Every statement in this bundle about an ending, a Reject or an advance is subject to these. All of them are today's behaviour, kept, except where they name a step or requirement of this spec.

- **X-1** A claimed too-high mark: the ending is the reply to that earlier Logout, so there is no wait, and its owed reset or Reject runs only once the Logout has a number; the reset does not run once `close()`'s wait for it has expired (`B-104-2`).
- **X-2** With `validate_sequence_numbers` off there is no gap, no ResendRequest and no gap deadline. A frame off NextNumIn, one with an overflowing 34 included, is handled as a readable frame off NextNumIn is today, except where steps 4b, 8b and 10a-i to 10a-iii, FR-010 or FR-011 answer it.
- **X-3** An advance adds one to the live number and, on a persistent store, one to the stored number; other stores do not track it. After an absolute jump (a SequenceReset) or a failed persist the store may be behind the live number (`L-029-1`).
- **X-4** Steps 6 and 7 keep 108's own endings: neither tests the gap deadline, step 7 absorbs before it consumes, and its overflow returns success.
- **X-5** For a frame off NextNumIn that has passed steps 4b, 8b and 9 and PossDup stage 1, the gap deadline comes before the frame's own rule, whatever its type.
- **X-6** A Reject's fields follow 108's dictionary shaping, and a Reject that does not fit is not sent. One that cannot be numbered, whose `toAdmin` throws, or whose store or write fails ends the session, as today.
- **X-7** No Logout is written when it does not fit, `toAdmin` throws or no number can be assigned; nor, for an ending fixpp starts, when a `close()` or stop has begun and has not yet written its own (tested when the ending claims its Logout, before that Logout's `toAdmin`). The reply to the peer's own Logout is still written until `close()` takes the Logout owner; after that nothing more is written (C-7.3).
- **X-8** A frame that would consume NextNumIn at its maximum ends the session.
- **X-9** No wait is armed in the cases 105's contract C-2 lists: a timeout of 0, no clock, a Logout that was not transmitted, a bound that could not be spawned. The session then ends at once. A Logout can take its number and still not be transmitted.

## Clarifications

### Session 2026-12-31

Answered from the owner's answers, the orchestrator's rulings and the decision rule.

- Q: What does "goes up by one" mean when the number cannot be read? → A: NextNumIn itself advances by exactly one, whatever the frame's real number was, and is persisted before the Reject is written, by the path every in-sequence rejected message takes (FR-005). It does so only when the frame can be the expected message (FR-017).
- Q: Does it apply when another check's Reject (an empty field, an absent or wrong CompID, SendingTime) answers a frame whose 34 is also unreadable? → A: Yes. SL §4.5.4 increments for every rejected message, and the same frame must not get two treatments by which fault was named first.
- Q: A frame with 43=Y, or one that arrives during a resend? → A: FR-017's table (S3c-R6, approved by the owner). An unconditional advance loses a message without notice: a live unreadable frame during a resend would move NextNumIn past N, and the resent N, below it and with 43=Y, would be ignored.
- Q: When is "a resend outstanding"? → A: While NextNumIn has not passed the highest number received above it on this connection (S3c-R8, kept by S3c-R15). The session's own resend flag is not enough: it clears when NextNumIn reaches the frame that opened the gap, but fixpp asks for everything from N on, so that frame and all after it are resent later. The plan's research D3 has the trace: read with the flag, two unreadable messages in that tail lose a good one between them.
- Q: What if fixpp can no longer tell which message an unreadable one is? → A: It keeps the number (FR-017; S3c-R15). For resent messages that lasts for the rest of the connection; for new ones, until a new message has been consumed. The rule came out of an exhaustive model check, after three losses had been found by hand in its earlier versions; the check found five more (research D3).
- Q: Does that change the owner's table? → A: In one narrow case, accepted by the owner: after an unreadable new message was kept during a resend, the next unreadable new one is kept too, until a new message is consumed. fixpp asks for it when a later message shows the gap.
- Q: Do a SequenceReset (35=4) and a Logon (35=A) with an unreadable 34 advance? → A: No (S3c-R4): 108's S-R27 stands, as QuickFIX C++.
- Q: A Logout whose 34 overflows? → A: Too high outside a wait (103's bounded recovery and acknowledgement). One that ends an open wait, or arrives in LogoutSent, keeps today's handling: no `fromAdmin`, no reset (S3c-R5).
- Q: Does the switch cover a zero or an overflowing 34, or a frame with a header fault? → A: No. The first two are numbers, below or above NextNumIn; the third is not read far enough (092's rows stand).
- Q: Does the validating session change? → A: Yes (S3c-R2). It keeps NextNumIn today for an empty or non-digit 34; with the default it advances. With the switch false it keeps today's number, and only a signed value such as `-5` changes, from a silent end to Reject 6.
- Q: Where is the switch offered? → A: C++ `SessionConfig`, TOML (S3c-R1), and a C setter with its Python name (S3c-R7, approved by the owner). Its nearest siblings have no C setter, but no C or Python route reaches `SessionConfig` or TOML, and the default changes those sessions.
- Q: A Logout without 34: step 4b or 10a? → A: Step 10a, with the other unusable values. It then still ends an armed wait at step 8, and 108's CompID answers and absorption still apply to it.
- Q: Does a Logout with 34 zero and 43=Y get ignored as a duplicate, or answered? → A: Answered. The ruling covers "a Logout with any unusable 34", and today that frame already ends the session.
- Q: What ends a second Logon with 43=Y and 141=Y? → A: Nothing of its own: 43=Y is read first, and SL §4.8.7 allows sequence processing only. Stage 1 and the gap deadline apply as to any such frame (FR-010).
- Q: A faulted second Logon that carries 43=Y or 141=Y? → A: Step 2's Logout. The owner's Q6 excepts nothing, and no field of a faulted frame but 34 and 35 is relied on.
- Q: Does a peer that keeps sending Heartbeats with a wrong 112 ever get given up? → A: No, while it keeps talking: every readable frame defers the give-up (105's D-c, SL §4.10 row 14, all three engines). Once it falls silent, the give-up runs as today.
- Q: Does S3c-R3's helper cover the late-OrigSendingTime and resend-gap-deadline sites? → A: Yes. Both end through `send_ending_logout_`, so both are fixed here and no issue is needed.
- Q: Is a peer's Logout absorbed during `close()`'s Logout as well? → A: No. It is what `close()` waits for; a Logout with an unusable 34 ends the session there with nothing more written, as today.

## User Scenarios & Testing *(mandatory)*

### User Story 1 - A frame with an unusable MsgSeqNum gets an answer (Priority: P1)

A counterparty's defect produces a frame with no 34, an empty or malformed one, or 0. Its operator needs to see why the session refused it.

**Why this priority**: these are the peer-reachable silent disconnects of #752, on every session kind.

**Independent Test**: feed each form of 34 to an Active session, with and without a validator, and read the wire, the state and both numbers.

**Acceptance Scenarios**:

1. **Given** Active at NextNumIn N, **When** a Heartbeat without 34 arrives, **Then** one Logout with Text "Received message without MsgSeqNum" is written, N is kept, and the session ends at the peer's Logout or at the bound.
2. **Given** the same, **When** 34 is empty, `X` or `-5`, **Then** Reject 4, 6 or 6 with 371=34 and 45=0 is written and the session stays Active.
3. **Given** the same, with sequence validation on or off, **When** 34=0 and 43 is not Y, **Then** the Logout "MsgSeqNum too low, expecting N but received 0" is written and nothing reaches the application.
4. **Given** the same, **When** a Logout arrives with 34 absent, empty, `X` or 0, **Then** one reply Logout is written, the connection closes with no wait, and there is no `fromAdmin` and no reset.
5. **Given** the same with sequence validation on, **When** 34=4294967296, **Then** a ResendRequest from N is written and the session stays Active.

### User Story 2 - The operator chooses what an unreadable number does to NextNumIn (Priority: P1)

**Why this priority**: the owner's ruling on #752; both answers have a cost the operator must be able to weigh.

**Independent Test**: the same unreadable frame under both settings, set in C++, through TOML and through the C setter, reading both the live and the stored NextNumIn.

**Acceptance Scenarios**:

1. **Given** the default and no resend outstanding, **When** the expected message N arrives with an unreadable 34 and N+1 follows, **Then** N+1 is in sequence, no ResendRequest is written, and a restart from a persistent store expects N+2.
2. **Given** `advance_on_unreadable_seqnum = false` and sequence validation on, **When** the same two frames arrive, **Then** the Reject is the same, N is kept, and N+1 draws a ResendRequest from N.
3. **Given** either setting, **When** the unreadable frame is a Logout, **Then** User Story 1's scenario 4 applies and the switch does nothing.
4. **Given** the default and a resend outstanding from N, **When** a live message (43 not Y) arrives unreadable, **Then** it draws its Reject, N is kept, and the resent N is processed. **When** instead the resent N (43=Y) is unreadable, **Then** NextNumIn becomes N+1 and the resend goes on.
5. **Given** the default and no resend outstanding, **When** an unreadable frame with 43=Y arrives, **Then** it draws its Reject and N is kept.
6. **Given** the default and two overlapping resends, or a resend whose first part could not be used, **When** a resent message (43=Y) is unreadable, **Then** N is kept, and if nothing fills the gap the deadline's Logout names N.
7. **Given** the default and a resend that has just finished, **When** the first new message is unreadable, **Then** NextNumIn advances. **When** an unreadable new message was kept during that resend, **Then** this one is kept too, and the next message draws a ResendRequest that asks for it.

### User Story 3 - A second Logon never reaches the application (Priority: P1)

**Why this priority**: today a session message is delivered as a business message (#754), from C and Python too.

**Independent Test**: a second Logon at, above and below NextNumIn, with and without an Application, with 141=Y, with 43=Y, and with a header fault.

**Acceptance Scenarios**:

1. **Given** Active, **When** a Logon arrives at N, N+5 or N-1, **Then** the same Logout, "Logon received while logged on", is written each time, N is kept and `fromApp` is not called.
2. **Given** Active, **When** a Logon with 34=1 and 141=Y arrives, **Then** the Logout's Text says the reset is not supported, and neither number is reset.
3. **Given** Active, **When** a Logon with 43=Y and a valid 122 arrives at N, **Then** N is consumed and nothing else happens; below N it is ignored, with `redeliver_poss_dup` on as well (X-5).
4. **Given** Active, **When** a Logon with a malformed tag after its 34 arrives, **Then** scenario 1's Logout is written.

### User Story 4 - A Heartbeat with an unknown TestReqID does not end the session (Priority: P2)

**Why this priority**: #753 ends a live session where no FIX document and no QuickFIX engine does.

**Independent Test**: with a TestRequest pending, a Heartbeat with a 112 never sent, on each of the four routes: in sequence; above NextNumIn opening a gap; above it during a resend; out of sequence with sequence validation off.

**Acceptance Scenarios**:

1. **Given** a TestRequest pending, **When** such a Heartbeat arrives on any route, **Then** the session stays Active and the TestRequest stays pending; in sequence the number is consumed and persisted, and the gap-opening one also draws its ResendRequest.
2. **Given** scenario 1 and then silence, **When** the give-up falls due, **Then** its Logout names the TestRequest, as today.

### User Story 5 - Closing a session is not cut short by a bad frame (Priority: P2)

**Why this priority**: today a frame that arrives while `close()`'s Logout is being written ends the session at that frame, so the peer's Logout is never awaited.

**Independent Test**: hold `close(graceful)`'s Logout in its store call, feed the frame, release, and read the state and the wire.

**Acceptance Scenarios**:

1. **Given** the hold, **When** a frame without 34, with 34=0, a second Logon, a faulted Logon, a too-low frame, a late-OrigSendingTime frame or a frame past the resend gap deadline arrives, **Then** the session does not end at the frame, exactly one Logout is written, and `close()` completes on the peer's Logout or its own grace.
2. **Given** the hold, **When** the peer's Logout arrives with an unusable 34, **Then** the session ends there and `close()` returns without waiting out its grace.

### Edge Cases

- **A pending too-high Logout mark** (103) when a new ending fires: the ending claims it (X-1) and performs the reset or Reject owed to that *earlier* Logout (107), where today's silent ending dropped it. "No reset" in FR-006 is about the frame itself.
- **NextNumIn at 4294967295**: the default's advance cannot be made; the session ends silently with `store_seqnum_overflow` (success from step 7, X-4), as for any message that would consume that number.
- **34 zero past the resend gap deadline**: that deadline's Logout is the one written, as for any frame below NextNumIn.
- **An advance that cannot be persisted**: Disconnected, no Reject, and the store's error (`store_io_failure`, or `store_cancelled`), as for every rejected message.
- **A gap opened by an overflowing 34** must be able to close. The recorded end of the gap MUST be a number in-sequence traffic can pass; the plan chooses it.
- **Two faults in one unreadable frame**: the Reject names the first the gate or step 5b finds; the advance is the same.
- **A `close()` or `Engine::stop()` that has begun but is not yet writing its Logout** (X-7): `claim_ending_` refuses any other ending's Logout there, so a frame of FR-001, FR-002, FR-008 or FR-009 ends the session with nothing written, as a too-low frame does today. A Logout with an unusable 34 still draws its one reply (FR-006), and `close()` then writes none. S3c-R3 names the Logout phase only; this window is left as it is and disclosed in B-109-4.
- **The next logon after an ending that keeps NextNumIn**: the peer's Logon then carries a higher number, and fixpp refuses it without a word unless 789 is on at both sides (fixpp#785, today's behaviour). See "Choosing the setting".
- **A frame absorbed under FR-013** is not answered later. The peer's Logout or the bound ends the session.

## Requirements *(mandatory)*

### Functional Requirements

**MsgSeqNum**

- **FR-001** *(row 1)*: In Active, a frame other than a Logout that carries no 34 MUST draw one Logout with Text "Received message without MsgSeqNum", on every session, before validation. NextNumIn is kept and the frame is not processed. Absent MUST be told apart from empty.
- **FR-002** *(row 3)*: A frame other than a Logout with 34 zero and 43 not Y that reaches step 10a MUST draw the existing too-low Logout with "received 0", whatever `validate_sequence_numbers` says, and MUST NOT reach a callback. With 43=Y it MUST follow the rules of any possible duplicate below NextNumIn. The Logout carries 1409=9 where `session_status_on_too_low_logout` asks for it.
- **FR-003** *(row 2)*: A frame other than a Logout with an unreadable 34 that no earlier step answers MUST draw a Reject for reason 4 (empty) or 6 (otherwise), naming tag 34, with 45=0, written as 108 shapes every session Reject (X-6), with or without a validator, in Active and LogonReceived. The session stays up and the frame is not processed. In LogonReceived NextNumIn is kept.
- **FR-004** *(owner Q2; S3c-R1)*: `SessionConfig::advance_on_unreadable_seqnum`, a bool, default **true**, and the TOML session scalar of the same name, MUST decide whether a message Rejected with an unreadable 34 advances NextNumIn. Neither the name nor its documentation of what it does mentions QuickFIX; the operator guidance below may name an engine as a peer, never as the meaning of a value.
- **FR-005** *(owner Q2; S3c-R2)*: With the switch true, in Active, any Reject that answers a frame with an unreadable 34 (steps 5a to 7 and 10a-ii) MUST, where FR-017 allows it, advance NextNumIn by exactly one, persisted before the Reject is written, with the same gap-close, progress and pending-mark effects as any in-sequence advance. With it false NextNumIn MUST be kept. Never for a Logout, a SequenceReset or a Logon (S3c-R4). The resend gap deadline, which acts on a frame that will not advance, MUST judge an unreadable frame by the same rule and on the same 34 (steps 5a to 5c and 10a-ii; X-4). While fixpp's own Logout is on the wire the Reject is withheld and the advance stands, for steps 5a to 6 and 10a-ii (108 FR-025; X-4).
- **FR-017** *(S3c-R6 and S3c-R15, owner 2026-12-31)*: FR-005's advance MUST be made only when the unreadable frame can be the expected message:

  | | 43 not Y | 43=Y |
  |---|---|---|
  | no resend outstanding | advance | keep: a duplicate |
  | a resend outstanding | keep: a live message, above the gap | advance: the next resent message |

  A resend is outstanding while NextNumIn has not passed the highest number counted on this connection: one received above it, the Logon's included, or the one a new message kept without a usable number is given (data-model E-7). With sequence validation off none is ever outstanding, and neither case below applies.

  Two cases keep NextNumIn where the table advances; the data model's E-7 states the whole rule exactly. A message is *consumed* when NextNumIn moves for it, except one refused for a wrong BeginString, which is not; an unreadable new message that advances NextNumIn leaves the last new message as it was, consumed or not; a SequenceReset counts as resent, whatever its 43.
  - **New messages:** once an unreadable new message has been kept, every further one is, until a readable new message is consumed.
  - **Resent messages:** once fixpp cannot tell a resent message's place, for the rest of the connection. That is so when a gap opens, a resent message is not consumed (an unreadable GapFill included), a Reset-mode SequenceReset arrives, or a frame is refused for a wrong BeginString, while the last new message was not consumed; and when a resent message itself opens a gap. A Logon above NextNumIn is a new message that was not consumed.
- **FR-006** *(row 4)*: A Logout whose 34 is unusable, reaching step 10a, MUST draw exactly one reply Logout, with no wait, no `fromAdmin` and no reset, NextNumIn kept. Text: absent, as FR-001; zero, as FR-002; unreadable, "MsgSeqNum is empty or not a number". It is not processed because an unusable 34 is no valid number (TV §6.2.2), as 107 already has it; an overflowing one is a valid number above NextNumIn (FR-007).
- **FR-007** *(row 5)*: A frame with an overflowing 34 that reaches step 10a MUST be treated in Active as one above NextNumIn under the session's own settings (X-2), a Logout included. A Logout that ends an open wait (step 8), or arrives in LogoutSent, keeps today's handling (S3c-R5).

**A second Logon**

- **FR-008** *(row 7)*: In Active, a Logon with 43 not Y that reaches step 8b MUST draw one Logout, at any number, with or without an Application: with 141=Y the Text "Resetting sequence numbers while logged on is not supported", otherwise "Logon received while logged on". NextNumIn is kept, the Logon resets no number (`reset_on_logon` included; X-1), and no callback receives it.
- **FR-009** *(row 9)*: In Active, a faulted Logon whose 34 was read before the fault and is a number from 1 to 4294967295 MUST draw the Logout "Logon received while logged on". Any other faulted Logon keeps 092's row (disregarded).
- **FR-010** *(row 8)*: A Logon with 43=Y MUST get sequence processing only: above NextNumIn while the session's resend flag (`is_awaiting_resend()`, not FR-017's wider reading) is clear a gap opens (X-2) before 108's stage 1; otherwise stage 1, then consumed and persisted at NextNumIn, ignored off it. It MUST NOT be delivered on any route, and past stage 1 only the gap deadline can end the session on it (X-5), as on any frame that does not advance.

**The unknown TestReqID**

- **FR-011** *(row 6; owner Q1)*: A Heartbeat whose 112 was never sent on this connection MUST neither answer the pending TestRequest nor end the session, on all four routes, exactly as an earlier TestRequest's id does today. A matching or absent 112 keeps answering. The test that told "earlier" from "never sent" then has no purpose and SHOULD be removed.

**Endings**

- **FR-012**: Every Logout of FR-001, FR-002, FR-008 and FR-009 MUST be an ending of 105's kind: one Logout, then the wait for the peer's Logout bounded by `logout_disconnect_timeout_ms`, then the close (X-1, X-7, X-9). The session reads established during the wait and refuses sends.
- **FR-013** *(S3c-R3)*: While fixpp's own Logout is on the wire or being written, a frame that is not a Logout and would draw an ending through `send_ending_logout_` MUST write no Logout, claim no pending mark and not end the session. This covers the new endings and the existing too-low, late-OrigSendingTime and resend-gap-deadline ones. The late-OrigSendingTime Reject itself is still written (fixpp#758). A frame past that deadline is dropped, as today. A peer's Logout MUST NOT be absorbed during `close()`'s Logout.
- **FR-014**: The order of checks MUST be the Precedence table's.

**Surfaces**

- **FR-015**: The C ABI MUST take the next minor version (1.22, unless lane W merges first), declared BREAKING. No existing symbol, signature or code changes; FR-018 adds one symbol (Dependencies).
- **FR-018** *(S3c-R7, owner 2026-12-31)*: The C ABI MUST offer the switch as `fixpp_session_config_set_advance_on_unreadable_seqnum`, in the form of the existing bool setters, and Python MUST expose it under the wrapper's name for it.
- **FR-016**: `spec/behaviors-and-limitations.md`, the catalogue and the coverage index MUST be updated as "B&L delta" says, and every departure from QuickFIX recorded.

### Choosing the setting (operator guidance, for B&L and the option's documentation)

| | `true` (default) | `false` |
|---|---|---|
| The unreadable frame was the expected message | the session goes on at once; the message is lost unless the peer sends it again under a new number | the next frame above NextNumIn opens a gap, unless one is already open, and fixpp asks for the message again (with sequence validation on). With it off nothing asks for it on this connection: messages above NextNumIn are delivered and leave it where it is |
| It was a duplicate with no resend outstanding, or a live message during a resend | the number is kept; nothing is skipped. After such a live message the next unreadable live one is kept too, and fixpp asks for it when a later message shows the gap | the number is kept |
| The message had arrived before, readable but too early (above a gap), and its resent copy is unreadable | it is Rejected with RefSeqNum(45)=0 and never delivered | the number is kept: the answer to a later request can still bring it |
| Two faults in a row: one message vanishes (garbled, or skipped by the peer) and the next one is unreadable | the vanished message is lost without notice: the unreadable one uses up its number, and fixpp never asks for it | cannot happen with sequence validation on: fixpp asks for both |
| The peer resends the same bad bytes | each draws one more Reject and is passed over | a loop: the gap stays open until a frame that does not advance arrives past the gap deadline and draws its Logout. Unless NextExpectedMsgSeqNum(789) is on at both sides, the peer's next Logon is above NextNumIn and is refused, until the numbers are reset. With HeartBtInt 0 there is no deadline |
| fixpp lost its place in a resend (two resends overlap, part of one could not be used, or a SequenceReset-Reset came during one), and a resent message is unreadable | as `false`, for the rest of the connection | the loop above |
| The peer resends without 43=Y (against FIX) | as `false` | the loop above |
| While a resend is outstanding (FR-017), an unreadable 43=Y message arrives that is not part of the answer: a new message sent with 43=Y (QuickFIX/J `AllowPosDup`, QuickFIX/Go, fixpp `allow_pos_dup`), or a possible duplicate nobody asked for, which FIX allows | it is taken for the next resent message, and one message can be passed over without notice | the number is kept |

The default assumes that an answer to a ResendRequest ends at the last message sent before it began, and that a 43=Y message received while a resend is outstanding (FR-017) belongs to that answer. QuickFIX C++ 1.16.0, QuickFIX/J 3.0.2, QuickFIX/Go 0.9.12 and fixpp keep the first. Where either does not hold, fixpp can pass over one message without notice for each unreadable 43=Y message.

Choose `false`, with `validate_sequence_numbers` on, when a missed message costs more than an interrupted session that may need a manual reset. Turning 789 on at both sides goes with `false` and does not replace it: it helps the next logon after a number was kept, and brings back no message the default passed over.

**Until fixpp#785 is fixed, a session that ends with its number kept may not log on again before a reset, unless 789 is on at both sides.** This holds for `false`, for the gap deadline's Logout, and for the endings of FR-001, FR-002, FR-006, FR-008 and FR-009, as it does today for every ending that keeps NextNumIn. fixpp#785 is planned as the next feature after this one; it is not part of it.

### Key Entities

- **MsgSeqNum class** of a frame: absent, unreadable, zero, overflowing, or a number. Absent needs a presence bit the header scan does not have today.
- **`advance_on_unreadable_seqnum`**: the switch; per session, read from configuration.
- **Ending Logout**: 105's; the new endings add Texts, not a new kind.

## B&L, catalogue and coverage delta

**New rows:** B-109-1 (the four classes of 34 and their answers; the next logon, fixpp#785); B-109-2 (the switch, with the table above. In plain words, what the default can lose: (1) a message refused because it arrived above a gap, whose resent copy is unreadable, is Rejected with 45=0 and never delivered; (2) a message that vanishes directly before an unreadable one is lost without notice; (3) the default assumes that an answer to a ResendRequest ends at the last message sent before it began, and that a 43=Y message received while a resend is outstanding (FR-017) belongs to that answer. The three QuickFIX engines and fixpp keep the first; a peer that does not, an application that sets 43=Y on new messages (QuickFIX/J `AllowPosDup`, QuickFIX/Go, fixpp `allow_pos_dup`, B-022-1), or a possible duplicate nobody asked for (SL §4.8.4 allows it) can make fixpp pass over one message without notice for each unreadable 43=Y message (S3c-R16, S3c-R17). None of the three is possible with the switch off and sequence validation on. It also states when fixpp keeps the number instead, that a lost place lasts for the connection, that a gap nothing fills ends at the deadline's Logout, or not at all with HeartBtInt 0, and that one stray high number, such as `34=4000000000`, makes fixpp keep the number for every live unreadable frame until the next connection); B-109-3 (a second Logon; the next logon, fixpp#785); B-109-4 (absorption while fixpp's own Logout is on the wire: `close()` can then return later than before, bounded by `logout_disconnect_timeout_ms`; and the window before that Logout, X-7); B-109-5 (C ABI, BREAKING, with the setter).

**Amended rows:** B-010-3 (a duplicate Logon: superseded), L-025-2 (a second Logon "goes to the Reject arm"), B-092-2 (D-3 in Active), B-103-10, B-105-1 (its list of endings that send nothing), B-105-2 (which endings wait), B-537-2 (an unreadable frame now advances, or not, by the switch), B-105-4, B-105-5 and B-537-3 (the never-sent 112), B-107-1 (a Logout with a missing, unparseable or 0 number), B-108-1 (an empty 34 "consumes nothing" and "keeps its silent ending"; "No Application" for 35=A; "Not consumed"; and, as a limitation of 108 that stays as it is: the refusal of a wrong BeginString adds one to NextNumIn whatever the frame's own number is, as QuickFIX C++, so on its own it can pass over a missing message), B-108-4, B-423-1; and in the departures tables, 105's "Answering Heartbeat's TestReqID", 107's "MsgSeqNum(34) of 0 or missing", and 108's "A missing, empty, malformed or zero 34", "A Heartbeat with a TestReqID never sent", "A 35=A while Active" and "Format checks without a validator" (34 is now checked).

**Departures to record** (QuickFIX C++; FIX-SL where a row says so; per-engine detail in the findings file):

| Case | fixpp | C++ |
|---|---|---|
| 34 absent | Logout with Text | no frame, or a silent disconnect; without a dictionary a Logout, a ResendRequest and a Reset-mode SequenceReset are processed |
| 34 unreadable | Reject 4 or 6; by default +1 where FR-017 allows it | no Reject for most types, or a silent disconnect; number kept |
| 34 zero | the Logout, then the wait (X-1) | disconnects at once; processes a ResendRequest or Logout with 0 |
| a Logout with an unusable 34 | a reply, not processed, no reset | processes 0 (and, without a dictionary, an absent or a non-digit one) |
| 34 overflowing | a number above 32 bits is ordered as NextNumIn + 1 | accepted as the number it is, up to 64 bits |
| 45 on the Reject of a vetoed overflowing Logout | NextNumIn + 1 where that Logout set the mark, else 0, where SL §4.5.4 asks for the message's | the number received |
| 45 on a Reject of an unreadable 34 | 0: no number can be quoted, where SL §4.5.4 asks for the message's | no such Reject for most types |
| a Rejected message whose number is kept (FR-017; the switch `false`, FR-004; a SequenceReset or a Logon, S3c-R4; LogonReceived, S3c-R20) | kept, where SL §4.5.4 says to increment | kept |
| second Logon | Logout with Text and the wait; no reset under `reset_on_logon` | silent disconnect; an acceptor with ResetOnLogon resets first |
| second Logon, 141=Y | refused with a Logout | resets and answers |
| second Logon, 43=Y | sequence processing only | silent disconnect |
| faulted second Logon | Logout with Text | silent disconnect |
| Heartbeat, unknown 112 | the TestRequest stays pending | any verified message clears it |

B-013-1 and L-029-1 are corrected with fixpp#785, not here.

**Catalogue:** S-003, S-004, S-007 and S-008 gain notes; S-032 stays backlog, with a note that an in-session 141=Y is refused.

## Test delta

**New RED-first cells** are one per acceptance scenario and per moved pair, each run with and without a validator where the answer could differ, plus one through the C ABI (a second Logon with a receive callback: not invoked, and the peer reads the Logout).

These lists come from reading; the plan confirms them by running the suites against the change.

**Cells whose expectation changes:**

- #752: `Refusal108.EmptyMsgSeqNumOnly_NonValidating_Reason4`, `Refusal108.EmptyMsgSeqNum_Validating_Reason4_45Is0` (it now advances), `ConnectionClose105.MsgSeqNumZero_TooLowLogoutThenEofAtTheBound` and its NoApplication sibling (whose silent close is kept in a cell where the Logout does not fit), `Parity107.MsgSeqNumInvalid_SameReadingOnEveryRoute`'s D3 row (one reply, and still no event, `fromAdmin` or reset), `ValidationCompatToggles.Seq_KnobOff_SeqZeroStillFatal` (still ends, now with a Logout).
- #753: the twelve cells of the findings' section 5.1.
- #754: `Refusal108.Row24a_DupLogonWithApplication_LogoutNotDelivered`, `Refusal108.DupLogonNoApplication_LogoutWithText`, `FsmMatrixWitness.Active_InboundDupLogon_LogoutThenWait`, and test_108's `DupLogonNoApplication` site: its TerminalClose instance is removed, since step 8b makes no inbound persist, and its other windows read "absorbed, N kept". Also the rows of `W4ActiveRefusals` (`test_099_active_refusals.cpp`) and `W6ActiveOff` (`test_099_validation_off.cpp`) that deliver a second Logon today (`app=1`). `PumpWindowMiss.FeedMissDrainsWhileCallerTemporaryAlive` (`tests/session/test_next_expected_msgseqnum.cpp`; FR-008) changes its stimulus only, from a second Logon to a Heartbeat at NextNumIn: any frame serves its subject, and a second Logon now opens the ending wait.
- #781: `ConnectionClose105.FaultyLogon_LogoutThenEofAtTheBound` and, in `UnparseableFrameDisposition`, `Anchor_D3_Active_FaultyLogon_LogoutThenWait` and the two `D3_Active_FaultyLogon_*` cells (the LogonReceived one stays).
- S3c-R3: the `Lo2` cells of test_103 for `ArmD`, `GapDeadline` and `TooLowFrame`, both roles, and the Arm D half of `Refusal108.OwnLogoutOnWire_Stage1ConformsControls`. They pin today's Disconnected at the frame, so today's behaviour here is tested, not inferred.

**Cells that would pass without testing anything:** `LogoutWait105.Absorbed_TestReqIdMismatchInSequence_*`, `*KnobOffOutOfSequence_*` and `*TooHighAnswerPending_*` (nothing is left to absorb): replace the stimulus with one that still ends a session, or delete them with a reason. The seam and fuzz checks of the "earlier id" window go with it. The thirteen precedence rows of test_108 whose second fault is a mismatched 112 (four rows `row_e12m`, `row_e5m`, `row_e9m`, `row_k1m`; two `kAbsentRows`; seven `kWRows`) MUST have their mutants re-run: a row that no longer fails under its mutant is re-targeted (quickstart §4).

**Cells that use 34=0 only to reach a silent ending** need another route, and the findings' choice (a faulted Logon) is gone with #781. The new stimulus MUST give what the cell reads: Disconnected at the frame, nothing written, success returned and, where the cell reads it, NextNumIn kept. The plan picks per cell and proves each with a mutant:

| Cells | Route |
|---|---|
| the twelve `CallbackSend.OnLogoutAfterUnsentEndingLogoutStartsClose_*`; `ConnectionClose105.OnLogoutCallsClose_OneClose` and `.EngineStopRacesEndingClose_OneClose`; `ConnectionClose105Direct.DirectInitiator_EndingThenDriveReconnect_Reconnects` | an ending Logout that does not fit its buffer: `inbound_logout_leaf_` then calls no `toAdmin`, assigns no number and returns success. The frame can stay 34=0; the CompIDs get longer, as in `PumpSilentEnding_TooLowLogoutDoesNotFit_PeerSeesEofAtOnce`. The last cell also sets `logout_disconnect_timeout_ms` to 0, so that no bound is spawned |
| `ConnectionClose105.InsideClose_EndingDuringItsLogoutStore_NoSecondClose` | the peer's **Logout** with 34=0, which FR-013 does not absorb |
| `TlsClose105.PumpSilentEnding_PeerReceivesCloseNotify` | a Heartbeat above NextNumIn with NextNumOut at 4294967295: its ResendRequest cannot be numbered, so the session ends with nothing written |
| `CallbackGuard.OnLogoutEnteredInsideToAppDies` | an in-sequence frame with NextNumIn at 4294967295, set through the test seam: Disconnected with no parse and no `toAdmin` |
| `TooHighLogout107.SilentEndingWhilePending_NoOwedResetLater` and `silent_ending_then_reconnect_in_place` | an in-sequence Heartbeat with NextNumIn at 4294967295, set through the test seam: Disconnected at the frame, nothing written, and the pending mark not claimed, which is what these cells need. The feed returns `store_seqnum_overflow`; both cells discard the result. The identity arm and the Logout that does not fit both claim the mark first, so neither serves |

**Must stay green:** `Armed107.MsgSeqNumZero_KnobOn_NoReset_NoEvent`, `LogoutWait105Direct.PeerLogoutMsgSeqNumZero_*`, `LogoutWait105.Absorbed_MsgSeqNumZero_*`, the `Lo2` cells for a peer Logout and for SendingTime, 092's disregard cells with `34=abc` before a fault, and the LogonSent and LogoutSent cells of 107.

## Success Criteria *(mandatory)*

- **SC-001**: For every row of "What fixpp does today, and what it must do", a test reads the required answer on the wire, and the same test fails on the tree before this feature.
- **SC-002**: No frame in rows 1 to 9 ends an Active session without a Logout, except under X-6 to X-9, on a failed persist, or on a late parse failure (`B-092-6`).
- **SC-003**: In Active, no route delivers a second Logon to an application callback, in C++ or C; in LogonReceived one is answered as before this feature (contract C-2.10). Python receives only what the C callback is given, so the C cell covers it.
- **SC-004**: Under both settings of the switch, an advance adds exactly one to the live NextNumIn and, on a persistent store, to the stored one; they are equal after it if they were equal before (X-3).
- **SC-005**: Every pair of the Precedence section has a test, and removing or moving a new step makes at least one fail.
- **SC-006**: A graceful close that meets any frame of FR-013 writes exactly one Logout, and its Logout exchange completes on the peer's Logout or its own grace.
- **SC-007**: Sessions that receive only valid frames write byte-identical output, and the inbound path shows no regression beyond 108's bound. The paired benchmark runs only in a window agreed with the owner beforehand.

## Assumptions

- **Dependencies.** Lane W (W3, loader guards) runs in parallel and shares only the C-ABI version: whichever merges second takes the next number.
- **C ABI and Python.** Observers: `fixpp_session_is_established`, `_close`, `_send`, `_register_callback`, `_register_send_callback`. Sentences that become false: 1.10's "no Reject and no Logout" for a faulty Logon; 1.21's "keeps its silent ending" and "MsgSeqNum(34) excepted" for an empty 34; 1.18's "one the session never sent on this connection ends it"; the TestReqID clauses of 1.12 and 1.18 in `session.h`. Every C engine installs an Application and has no setter for `validate_sequence_numbers` or `redeliver_poss_dup`, so those routes are not reachable from C. Python wraps the C ABI and gains FR-018's name only.
- **Constitution Appendix A triggers:** the session FSM, the ABI surface and the header-scan parser. Gate A and Gate B apply.
- **Informed defaults**, flagged for review: the Texts of FR-006 (unreadable) and FR-008 (no document or C++ wording exists; "Received message without MsgSeqNum" is QuickFIX/J's); 45=0 when no number can be quoted, as a validating session writes today; a faulted Logon gets one Text whatever its 141, which is not read.

### Out of scope

- **#755**: the Logout's exemptions from validation, the empty value and SendingTime. It waits for the decision on #741 and #743.
- **S-032**: accepting an in-session 141=Y.
- **#757, #760**: establishment (a Logon with an unusable 34 before Active) and LogonReceived's silent endings.
- **#785**: a Logon above NextNumIn is refused without a word when 789 is off. Planned next.
- **#786**: a GapFill that fills part of a gap ends the recovery, which is one way two resends come to overlap.
- **#758**: the older writers that still write a Reject while fixpp's own Logout is on the wire, Arm D's Reject among them.
- An absent 112, which keeps answering (owner, 2026-11-20); the liveness give-up's timing.
- The validator's SeqNum type, which accepts a leading `-` and any length: step 10a answers those frames.
- Other session messages with 43=Y at NextNumIn, processed in full where SL §4.8.7 asks for sequence processing only; C++ does the same.
