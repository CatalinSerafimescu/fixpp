# Feature Specification: A peer's Logout below NextNumIn — the reset and the callback that every other received Logout gets

**Feature Branch**: `107-too-low-peer-logout`

**Created**: 2026-11-27

**Status**: Draft

**Input**: User description: "B126 / fixpp#719 (lane S3a, owner 2026-11-27). A peer's Logout (35=5) whose MsgSeqNum is below NextNumIn currently gets fixpp's 'MsgSeqNum too low' Text and no ResetOnLogout reset (105 already disconnects at once). All three QuickFIX engines skip the too-low check for a Logout: a plain reply Logout, the ResetOnLogout reset, then the disconnect. Match QuickFIX's observable behaviour after reading the FIX Session Layer's too-low rule (official FIX documents take priority)."

## Context & Problem

The batch is S3a in `phases/phase-4/issue-batches.md` (parent repo), B126, filed by 105 T143b. Every premise below was re-derived on `origin/main` `b93b8a28` (106 merged) and against the official FIX documents. The owner's priority rule for this lane (2026-11-27): **the official FIX documents decide; QuickFIX C++/J/Go are secondary evidence of observable practice.**

### What the official FIX documents say

- **FIX Session Layer (November 2020, with errata), §4.8.1 "Ordered message processing" (PDF p. 33–34):** "The FIX session should be terminated if the incoming message MsgSeqNum(34) is less than NextNumIn and PossDupFlag(43) is not set to 'Y', except if the message is the SequenceReset(35=4) with the GapFillFlag(123) set to 'N' (Sequence Reset). A Logout(35=5) message should be sent with the Text(58) field set to indicate that the value in MsgSeqNum(34) is less than NextNumIn when PossDupFlag(43) is not set to 'Y' and SessionStatus(1409) set to 9 (received MsgSeqNum(34) is too low.), followed by terminating the transport layer connection." The only named exception is a non-gap-fill SequenceReset; **a Logout is not excepted.**
- **FIX Session Test Cases (June 2020), scenario 2(c)** "MsgSeqNum(34) lower than expected without PossDupFlag(43) set to Y. Exception: SequenceReset(35=4)": send a Logout with the Text "MsgSeqNum too low, expecting X but received Y", optionally wait for the Logout response ("likely will have inaccurate MsgSeqNum(34)") or 2 seconds, then disconnect. Again no exception for a Logout.
- **§4.10 state table, precedence 15 "Receive Logout(35=5) message"** (PDF p. 43; a reading, re-derived in the local FIX-SL copy that research.md's "The documents" names): names only the too-HIGH case (send a ResendRequest); it does not carve the too-low case out of §4.8.1.
- **ResetOnLogout is not a FIX concept.** The documents define no sequence reset on a Logout exchange; it is an engine configuration (fixpp's `reset_on_logout`, QuickFIX's `ResetOnLogout`). The documents are silent on whether such a configured reset applies when the session ends on a too-low Logout.
- **The documents say nothing about application callbacks** (fixpp's `fromAdmin`, QuickFIX's `fromAdmin`).

### What QuickFIX C++, QuickFIX/J and QuickFIX/Go do

Read from the local checkouts (`reference-engines/`: quickfix-cpp v1.16.0 `2ce8a60`, quickfixj QFJ_RELEASE_3_0_2 `6334e2d2`, quickfixgo v0.9.12 `eff945dd`):

| Observable for a peer Logout below NextNumIn, no 43=Y, after Active | QuickFIX C++ (`Session::nextLogout`) | QuickFIX/J (`Session.nextLogout`) | QuickFIX/Go (`inSession.handleLogout`) | fixpp at `b93b8a28` |
|---|---|---|---|---|
| Sequence check | skipped (`verify(logout, false, false)`) | skipped (`verify(logout, false, false)`) | skipped (`verifySelect(msg, false, false, true)`) | applied: too low |
| Reply | plain reply Logout, no Text | plain reply Logout, no Text | plain reply Logout, no Text | the too-low Logout, with Text "MsgSeqNum too low, expecting N but received M" |
| SessionStatus(1409)=9 | not sent | not sent | not sent | not sent |
| `fromAdmin` | called (verify's `fromCallback`) | called | called | not called |
| NextNumIn | advanced | advanced only when it equals the expected number (QFJ-750) | not advanced | not advanced |
| ResetOnLogout reset | yes | yes | yes | **no** |
| Connection | closed after the reply | closed | closed | closed right after the write, no wait (105) |

fixpp's 105 B&L "Departures from QuickFIX" table already records the reply, callback and reset differences on this row.

### What fixpp does today, and where it is inconsistent with itself

- **Active, no ending wait armed** (`on_inbound_active_out_of_sequence_`, Arm B): the too-low Logout with Text, `ending_kind::reply` so no wait, Disconnected and onLogout, then the close. No `fromAdmin`, no advance, **no `reset_on_logout` reset** (Arm B creates no receipt owner, so the reset point never runs; 104 RR-2 removed the teardown reset for `reset_on_logout`). Pinned by `LogoutWait105.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitEofAtOnce` (store stays at the old numbers although its cell sets `reset_on_logout`), its Direct twin, `Capi105Wait.PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce` and `Qfj750_LogoutTooLowSeqnumStillDisconnects`.
- **Active with an ending wait armed** (`on_inbound_ending_response_`): a Logout at ANY MsgSeqNum, too low included, ends the wait and **does reset** under `reset_on_logout` (`TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets`), but off NextNumIn it reaches **no `fromAdmin`**, where QuickFIX C++, QuickFIX/J and QuickFIX/Go call it for a Logout that answers their own (research OR-7, folded into 107 by ruling R5).
- **Active at the gap deadline, a too-HIGH peer Logout** (the deadline site at the head of `on_inbound_active_out_of_sequence_`): the deadline's Logout, no wait, and **no reset** under the knob, where the same too-high Logout before the deadline resets at its acknowledgement (B-103-7, B-104-1) and the three engines reset it (research OR-6, folded into 107 by ruling R5).
- **LogoutSent** (`on_inbound_logout_sent_`): MsgSeqNum is not read; any Logout confirms and **resets** under the knob.
- **LogonSent** (arm S of B-104-1): a Logout **resets** under the knob without reading MsgSeqNum.
- **B-104-1** states "under `reset_on_logout`, a received Logout resets at its reset point" and lists those points; the too-low Logout in Active is the one received Logout after Active that never reaches one.

So the reset gap is the defect: the same peer Logout, at the same number, resets or not depending only on whether fixpp happened to have an ending wait open or the gap deadline had passed, and reaches `fromAdmin` or not on the same accident. The reply itself is what the FIX documents prescribe.

### Scope after ruling R7 (2026-11-27)

The defect is a class, not one route: **a received peer Logout that ends the session** gets the `reset_on_logout`
reset on some routes and not others, and `fromAdmin` on some routes and not others. Ruling R7 makes 107's scope that
class, enumerated once in research.md ("The closed enumeration of received-Logout routes"), with an exception only
where a FIX document or correctness requires one, each recorded in B&L with its reason. Beyond the routes above, the
class includes LogoutSent (the confirmation of fixpp's `close(graceful)`, no `fromAdmin` today), LogonSent (a Logout
refusing fixpp's Logon, no `fromAdmin` today), the too-high Logout on every route (no `fromAdmin` today, 103 Risk R8,
lifted by R7), the ending that claims a pending too-high mark (no reset today), the PossDup Logout at the gap deadline
and the Logout after a late-OrigSendingTime Reject (no reset today). Ruling R8 adds: after fixpp's own Logout, a
rejecting `fromAdmin` draws no Reject (FIX 4.4 Vol. 2, p. 25).

## Normative References

Pages are the local PDFs' (research.md, "The documents", which names each file and, for FIX 4.4, its edition); each was re-derived from their extracted text.
- FIX Session Layer with Errata, November 2020: §4.5.3 (missing sequence number, p. 27), §4.6 (Logout, p. 29),
  §4.8.1 (ordered message processing, pp. 33–34), §4.8.7 (PossDup, p. 39), §4.8.8 Table 3 (p. 39), §4.10 precedence 15
  (p. 43), §9.4 (Reject, p. 65).
- FIX Session Test Cases, June 2020: scenarios 2(c) (pp. 8–9), 2(e), 2(f) and 2(g) (p. 9), 13(b) (p. 14).
- FIX 4.4 with Errata 20030618: Volume 1, the SeqNum datatype (p. 14); Volume 2, Logout (p. 25) and test cases 2(f)
  and 2(g) (p. 40).

## Decision basis (owner rule, 2026-11-27: the FIX documents first)

- **The reply stays the FIX §4.8.1 / Test Case 2(c) too-low Logout with its Text.** QuickFIX's plain reply departs from the documents, so fixpp does not copy it; the 105 Departures row stays, re-worded to give this reason. (B126's original default, "match QuickFIX", predates the owner's priority rule.)
- **The `reset_on_logout` reset applies** to the too-low peer Logout: the documents are silent, all three engines reset, and every other received-Logout route in fixpp already resets.
- **Owner rule (2026-11-27):** where the documents do not settle a point and QuickFIX's behaviour has no obvious downside, fixpp takes QuickFIX's (QuickFIX C++ is the drop-in target); correctness comes first; every deviation from QuickFIX is recorded in B&L. Applied here: the `fromAdmin` delivery (FR-004). The reply (FR-001) is a deviation the documents require, recorded as such.

## Clarifications

### Session 2026-11-27

- Q: Should the application's fromAdmin see the too-low peer Logout? → A: Yes (owner, option B). The FIX documents are silent; QuickFIX C++/J/Go call fromAdmin for it. The session still ends whatever fromAdmin does (FR-004).
- Q: Should the too-low Logout carry SessionStatus(1409)=9 on FIXT.1.1 sessions in this feature? → A: No; leave it out and file a follow-up issue (owner, option B) (FR-005).
- Derived from the owner rule, no question asked (/speckit-clarify, 2026-11-27): a rejecting or throwing fromAdmin suppresses the reset but never the termination (FR-004): §4.8.1 requires the termination, and both QuickFIX and fixpp's in-sequence Logout path skip the reset after a veto.
- Owner general rule, same day (recorded as the decision basis): "if the official documentation does not settle something, and there are no obvious downsides/conflicts/discrepancies/bugs, we'll pick QuickFIX behavior if available (we are aiming that fixpp to be a drop-in replacement for QuickFIX C++, but corectness comes first - and we should record deviances from it in B&L)".

### Session 2026-11-27 (plan rulings)

Orchestrator rulings under the owner's delegation, recorded in the parent repository's `decisions/speckit/107-too-low-peer-logout-owner-rulings.md`; each is flagged for the owner's review at merge.

- Q: Does `fromAdmin` run before or after the too-low Logout is written? → A: After, as on fixpp's in-sequence Logout path; a departure from all three QuickFIX engines, recorded in B&L, because with QuickFIX's order a send started inside `fromAdmin` would go out ahead of the ending Logout (ruling R1, research decision D2, OR-1).
- Q: What does a rejecting or throwing `fromAdmin` draw? → A: A reject draws the in-sequence path's best-effort Reject, written after the too-low Logout; no reset; the session still ends (FIX-SL §4.8.1). A throw ends the session with `app_callback_threw`, no Reject and no reset (ruling R2, research decision D3, OR-2).
- Q: Is the route a receipt arm, and do the gap deadline and AwaitingResend follow the same rule? → A: Yes, as planned: a receipt arm in B-104-1's sense, and the gap-deadline and AwaitingResend routes apply the same rule (ruling R3, research decisions D4 and D5, OR-3 and OR-4).
- Q: Does 107 bump the C ABI? → A: No, on one condition: implementation runs quickstart §1's check of the C-reachable validation-off parse-failure edge (plan U-3); if a later `fixpp_session_close` or `fixpp_session_send` then returns differently, the change becomes C-ABI 1.20 BREAKING-behaviour (ruling R4, research decision D6, OR-5).
- Q: Are a too-high peer Logout at the gap deadline (no reset today) and a too-low peer Logout while fixpp's own ending wait is armed (no `fromAdmin` today) follow-ups, or fixed in 107? → A: Fixed in 107 (FR-008, FR-009; FR-006 amended): the standing rule "enumerate a defect class on its first finding, fix by construction", and the owner rule, since QuickFIX C++ and QuickFIX/J (and QuickFIX/Go, read for the plan amendment) call `fromAdmin` on the armed route and all three engines reset (ruling R5, research decision D5, OR-6 and OR-7). A too-high Logout still reaches no `fromAdmin` (B-103-7, 103 Risk R8). *(Superseded by ruling R7, below.)*
- Q: Do the plan's spec findings SF-1 to SF-4 apply? → A: Yes: SC-001 drops the C ABI (C and Python have no `reset_on_logout` surface; TOML reaches it); US1 scenario 2's "today's behaviour" is the stored numbers only; the sequence-reset event fires with or without the knob (FR-002); the Assumptions say no C-ABI bump, subject to R4 (ruling R6).

### Session 2026-11-27 (plan rulings R7–R8)

Orchestrator rulings under the owner's delegation, recorded in the parent repository's
`decisions/speckit/107-too-low-peer-logout-owner-rulings.md`; each is flagged for the owner's review at merge.

- Q: Is 107 a list of routes or a class? → A: A class: every received peer Logout that ends the session gets the
  `reset_on_logout` reset (under the knob) and `fromAdmin` delivery, on every route, except where the FIX documents or
  correctness say otherwise, each exception recorded in B&L with its reason (ruling R7; FR-010). The routes are
  enumerated once in research.md, and a later finding is checked against that table, not added to scope.
- Q: Does a too-high peer Logout reach `fromAdmin`? → A: Yes, on every route: R7 lifts 103 Risk R8, whose only premise
  ("no out-of-sequence frame reaches `fromAdmin`") FR-004 removed, and QuickFIX calls `fromAdmin` for every Logout
  it processes (FR-008, FR-013). The premise is bounded: QuickFIX/Go calls none in LogonSent, and with a data
  dictionary all three engines Reject a Logout without MsgSeqNum(34) before `fromAdmin` (research rows A2 and C6). Where it runs on the 103 mark route, where the frame is in hand only at receipt, is plan U-7.
  *(Settled by ruling R9: at receipt.)*
- Q: Which routes does FR-006 still freeze? → A: Only the routes that do not end on a received Logout (the
  enumeration's "outside the class" rows) and the exception rows (FR-006, FR-012).
- Q: Which exceptions does R7 leave? → A: Keyed on the frame class, each with a document or correctness reason
  (research decision D9): a PossDup Logout below NextNumIn reaches no `fromAdmin` (FIX-SL §4.8.7) and one that stage 1 refuses
  reaches none (FIX-SL §9.4), both still reset where the session ends on them; a Logout whose MsgSeqNum(34) is missing,
  unparseable or 0 gets neither (FIX-SL §4.5.3; FIX 4.4 Vol. 1, p. 14, a SeqNum "must be positive"), which withdraws
  the armed route's reset for it; a refused identity, an
  unreadable frame and an acceptor's first frame get neither (FR-012).
- Q: On a route where fixpp's own Logout is already on the wire, what does a rejecting `fromAdmin` draw? → A: No Reject:
  FIX 4.4 Vol. 2 (p. 25), "After sending the Logout message, the logout initiator should not send any messages unless
  requested to do so by the logout acceptor via a ResendRequest"; no reset; the session ends. Where fixpp's Logout is
  the response, R2 stands (ruling R8; FR-011).

### Session 2026-11-27 (plan ruling R9)

Orchestrator ruling under the owner's delegation, recorded in the parent repository's
`decisions/speckit/107-too-low-peer-logout-owner-rulings.md`; flagged for the owner's review at merge. It closes the
points the closed enumeration left open (plan, "Unsettled").

- Q: Are the plan's parity decisions P-1 to P-3 and interpretations I-1, I-2 accepted? → A: Yes. A Logout with
  MsgSeqNum(34) 0 or missing gets no reset on the armed route either (FIX 4.4 Vol. 1: a positive value); a PossDup
  Logout below NextNumIn reaches no `fromAdmin` on any route (FIX-SL §4.8.7); a refused PossDup Logout that ends the
  session resets, per the class (QuickFIX/J does not; QuickFIX C++, the drop-in target, does); R8 applies wherever
  fixpp's own Logout is already on the wire (LogoutSent, a give-up's or `close(graceful)`'s Logout in flight); LogonSent's
  Logout branch runs with `reset_on_logout` off too, so `fromAdmin` is delivered (FR-010, FR-011, FR-012).
- Q: On the 103 mark route, when does `fromAdmin` run? → A: When the frame arrives, as QuickFIX does: the session is
  still Active, so R1's reason (a send overtaking the ending Logout) does not apply (plan U-7; FR-013).
- Q: What does a rejecting or throwing `fromAdmin` draw in LogonSent? → A: A reject writes no Reject and makes no reset,
  because the session never became Active; a throw ends the session with `app_callback_threw` (plan U-9; FR-015).
- Q: Is a Logout swallowed during the liveness give-up's write in the class? → A: No: it does not end the session, the
  give-up does. B&L records it as a limitation (plan U-10; FR-006, FR-007).
- Q: With sequence validation off and no wait armed, does an out-of-sequence peer Logout end the session? → A: Yes,
  per the class: today it leaves the session Active; QuickFIX ends it, and ignoring a peer's Logout is a correctness
  defect (plan U-11; FR-014).
- Q: Does FIX-SL §4.8.7's first sentence take a PossDup Logout at NextNumIn out of the class? → A: No; the literal
  reading is rejected. A PossDup Logout at or above NextNumIn is processed normally: Test Case 2(e) says "If already
  received then ignore the message, otherwise accept and process the message" (FIX-TC p. 9; 2(e) is stated for a
  MsgSeqNum(34) lower than expected, and U-12 reads its "otherwise" for a number not yet received) (plan U-12; no
  change).
- Q: How does the ending that claims a pending too-high mark make its reset? → A: Left to the plan's design (plan U-8,
  research decision D11; FR-013).

### Session 2026-11-28 (plan ruling R11)

Orchestrator ruling under the owner's delegation, recorded in the parent repository's
`decisions/speckit/107-too-low-peer-logout-owner-rulings.md`; flagged for the owner's review at merge. It settles
research's section "T135", the point ruling R10 left open.

- Q: With sequence validation off, a PossDup Logout above NextNumIn whose OrigSendingTime(122) is missing, unparseable
  or later than SendingTime(52): does stage 1's check run first? → A: Yes (option (A)). A missing or unparseable 122
  draws a Reject (373=1) and the session stays Active, outside the class (row D7). A 122 later than 52 draws a Reject
  (373=10), then the Logout, then row D4's handling: the reset under the knob and no `fromAdmin`. FIX-TC 2(g) and FIX
  4.4 Vol. 2 (p. 40) require the Reject for a PossDup message without 122, with no MsgSeqNum(34) condition; turning
  validation off removes the sequence check, not the header check. QuickFIX/J agrees; QuickFIX C++ and QuickFIX/Go
  process the frame, a departure recorded by widening research decision D7's row-D4 Departures row (FR-006, FR-012,
  FR-014).

### Session 2026-11-28 (orchestrator rulings R13, R14)

Orchestrator rulings under the owner's delegation, recorded in the parent repository's
`decisions/speckit/107-too-low-peer-logout-owner-rulings.md`; flagged for the owner's review at merge. R13 settles the
step 9 checklist audit's blocker (`checklists/state-machine.md` CHK006); R14 records the audit's other decisions.

- Q: In LogoutSent and LogonSent, where the Logout arms read neither MsgSeqNum(34) nor PossDupFlag(43) today (104
  DQ-14), do the frame classes of FR-012 hold? → A: Yes, for the class's two observables only. Those arms classify the
  frame by 34 and 43: a Logout whose 34 is missing, unparseable or 0 gets no reset and no `fromAdmin` (P-1, FR-012); a
  43=Y Logout below NextNumIn gets no `fromAdmin` (P-2) and the reset under the knob. Whether the frame ends
  LogoutSent's wait or LogonSent's arm does not change: 104 DQ-14's ending stands. There is no exception to FR-012: one
  condition has one observable ending, and the documents P-1 and P-2 rest on do not depend on the state (FIX 4.4 Vol. 1,
  p. 14; FIX-SL §4.8.7). QuickFIX C++ classifies neither field for a Logout in any state, which extends P-2's recorded
  departure to these states (ruling R13).
- Q: Are the audit's design additions and C-9.6's reading accepted? → A: Contract C-9.6 (an ending that claims a mark
  emits no sequence-reset event, rows D11a to D11d) is confirmed as the closed enumeration's reading, for Gate A to
  check. Three additions are accepted into the plan for Gate A to review: phase 1 woken on every ending of LogoutSent's
  arm (data-model E-9; tasks T074, T079), the owed reset run before the consuming ending closes the connection (E-13),
  and Arm D's ending opening a `pending_receipt_owner` (E-2; tasks T093). The pre-existing silent ending on a BeginString
  or CompID mismatch in Active is filed as fixpp#738 (ruling R14).

### Session 2026-11-28 (Gate A round 1)

Orchestrator rulings R16 and R17 under the owner's delegation, recorded in the parent repository's
`decisions/speckit/107-too-low-peer-logout-owner-rulings.md`; flagged for the owner's review at merge. The other points
are the round-1 rewrite's (plan, "Gate A").

- Q: A too-high Logout's mark whose `fromAdmin` rejected at receipt is claimed later by the peer's resent Logout at
  NextNumIn (row D11e): is there a reset, and how many Rejects? → A: The claim reads the mark's rejection, so no reset
  follows (FR-013), and the session still ends. The resent Logout's own `fromAdmin` delivery stands (ruling R10's
  `…_OneAckFromAdminTwice`). At most one Reject is written per MsgSeqNum: if that delivery also rejects and a Reject
  for the same number was already written, no second Reject is written. Row D11e changes, with its own RED cell and
  mutant (ruling R16; FR-013; tasks T106, T122a).
- Q: With a `close()` running concurrently, does the peer read EOF only after the owed or receipt reset? → A: No.
  `close()` closes the transport before it waits for the liveness loop, the bound and 104's reset wait, so the peer may
  read EOF before the reset completes; `close()` returns after it. That is the base's order under B-104-2, and the
  bundle states it instead of promising the reset precedes EOF; nothing changes in behaviour (ruling R17; contract
  C-2.1, data-model INV-107-5 and E-13).
- Q: Is "stage-1-refused" a reading of the frame's OrigSendingTime(122), or an event of stage 1? → A: An event of stage
  1, on a route that runs it (data-model E-8). LogoutSent and LogonSent run no stage 1, so there a 43=Y Logout at or
  above NextNumIn is a readable Logout whatever its 122 (ruling R15(1)); FR-012, US4 scenario 4 and INV-107-6 point at
  E-8, and tasks T075c pins the asymmetry in both states.

### Session 2026-11-28 (Gate A round 2)

Orchestrator rulings R18 and R19 under the owner's delegation, recorded in the parent repository's
`decisions/speckit/107-too-low-peer-logout-owner-rulings.md`; flagged for the owner's review at merge. The other points
are the round-2 rewrite's (plan, "Gate A").

- Q: Does 107 claim zero allocation for the received-Logout endings, whose receipt sub-arm and reset unit are new
  coroutine frames on some routes? → A: No. The posture is that of 544's owner rulings R-6 and R-7 (`B-544-1`,
  `L-497-1`): Article XV §1's per-message zero is a conditional steady-state zero on the gated paths, and ungated
  once-per-connection work is disclosed with no zero claimed. 107 adds `L-497-1` condition (7) for the received-Logout
  ending routes. The plan finds the frames by recipe, and a witness measures rows D1, D5 and D11a on the 544
  run-thread rig through the reset unit (ruling R18; plan, Constitution Check; tasks T157a, T163c).
- Q: The receipt sub-arm claims a pending too-high mark at its entry (Arm B, the gap deadline, the knob-off and PossDup
  arms). Does its claim read the mark's veto, and does a too-high Logout that meets the gap deadline while the mark is
  pending reach `fromAdmin`? → A: Every site that claims the mark reads the veto (as scoped by ruling R20: where the veto
  can change an outcome): a vetoed mark gets no reset at the
  sub-arm's reset point, and its Reject (RefSeqNum(45) = the mark's MsgSeqNum) is written after the sub-arm's Logout
  (I-3). No received frame reaches `fromAdmin` twice: the mark's receipt already delivered the too-high Logout (row
  D10), so where rows D8b and D12 match one frame, row D12's rule governs the delivery and the frame takes row D8b's
  ending (the deadline's Logout, the event, Disconnected, the reset under the knob unless vetoed) with no `fromAdmin`
  (ruling R19; FR-006, FR-008, FR-013; data-model E-13; tasks T106a, T122b).

### Session 2026-11-28 (R26–R28)

Orchestrator rulings R26 to R28 under the owner's delegation, recorded in the parent repository's
`decisions/speckit/107-too-low-peer-logout-owner-rulings.md`; flagged for the owner's review at merge. R27 supersedes
the exit-keyed parts of rulings R23 (1), R24 (1), R25 and R26.

- Q: Where is a vetoed claim's owed Reject recorded? → A: In the same strand-only `Session` field as the owed reset
  (`none`, `reset` or `reject`), read there by every writer of that Reject, whichever Logout acknowledged the claim
  (ruling R26; data-model E-13).
- Q: When is a claim's reset, or a vetoed mark's Reject, owed? → A: Only once the claiming Logout gets its MsgSeqNum,
  at one assignment point per writer. One that got its number resets, or draws the Reject, whatever happens to it
  after; one that never gets it makes neither, the replay gate's refusal and a build failure included (ruling R27;
  FR-013; contract C-9.12; tasks T105, T106b to T106d).
- Q: What happens to an outcome keyed to a Logout still in flight? → A: A claim landing after that Logout has its
  number is actionable at once. Otherwise the outcome stays pending until that Logout's writer assigns or fails before
  assigning, and no other ending discards it meanwhile. When `close(graceful)`'s grace ends its wait first, a reset that
  becomes due at the later assignment is still made, and the Reject is not written, since the transport is gone
  (ruling R28; FR-013, SC-001, SC-002; tasks T106b, T106d).

## User Scenarios & Testing *(mandatory)*

### User Story 1 - A session configured to reset on Logout resets when the peer's Logout is too low (Priority: P1)

An operator runs a session with `reset_on_logout` on (a daily-reset counterparty). The peer, out of step, sends its Logout with a MsgSeqNum below fixpp's NextNumIn. Today fixpp ends the session but keeps the old numbers, so the next day's Logon goes out at the old number and the counterparty, which reset, refuses it or answers with a gap — an operator intervention every time it happens. After this feature the session resets exactly as it does for any other received Logout.

**Why this priority**: it is the observable defect of #719 and the only part where fixpp is inconsistent with itself.

**Independent Test**: an Engine and a direct-Session cell, `reset_on_logout` on, establish, peer Logout with MsgSeqNum below NextNumIn: the store reads the reset numbers after the session ends; the same cell with the knob off keeps the old numbers.

**Acceptance Scenarios**:

1. **Given** an Active session with `reset_on_logout` on and NextNumIn = N, **When** the peer sends a Logout with MsgSeqNum M < N and no PossDupFlag, **Then** fixpp writes the too-low Logout (Text "MsgSeqNum too low, expecting N but received M"), the session records Disconnected once, the stored numbers are reset to their initial values, the sequence-reset event is emitted as for other received-Logout resets, and the connection closes right after the write (no wait).
2. **Given** the same session with `reset_on_logout` off, **When** the same Logout arrives, **Then** everything above holds except that the stored numbers are unchanged (today's numbers; `fromAdmin` and the sequence-reset event now fire with the knob off too, ruling R6).
3. **Given** `reset_on_logout` on and fixpp's own ending wait already armed, **When** the peer's too-low Logout arrives, **Then** the wait ends and the numbers reset as today, and `fromAdmin` now sees the Logout once, after fixpp's own Logout is on the wire (FR-009).

---

### User Story 2 - The reply stays what the FIX documents prescribe (Priority: P2)

A counterparty conformance tester runs FIX Test Case 2(c) with a Logout as the too-low message. fixpp answers with the too-low Logout and its Text and disconnects, as §4.8.1 and the test case expect; nothing in this feature changes that.

**Why this priority**: it is the decision the owner's priority rule settles, and the reason the feature does not copy QuickFIX's reply.

**Independent Test**: the existing 105 T143b cells keep their reply, Text and close-at-once assertions; only their reset assertion changes under the knob.

**Acceptance Scenarios**:

1. **Given** an Active session, **When** a too-low peer Logout arrives, **Then** exactly one Logout is written, carrying the too-low Text, and no plain (Text-less) reply Logout is written.

---

### User Story 3 - One rule for a peer Logout that ends the session, wherever it arrives (Priority: P1)

The same operator's counterparty sometimes sends its Logout above NextNumIn while fixpp is waiting for a resend, and the gap deadline passes; at other times it sends a too-low Logout just after fixpp has sent a Logout of its own. Today the first keeps the old numbers under `reset_on_logout` (the same too-high Logout before the deadline resets), and the second never reaches the application's `fromAdmin` (the same too-low Logout with no wait armed does, after this feature). After this feature both follow the same rule as every other received Logout (ruling R5).

**Why this priority**: it is the same defect class as Story 1, found while planning it; leaving it open keeps the "same Logout, different handling" behaviour #719 is about.

**Independent Test**: the gap-deadline cells of 105 T143c and the armed-wait cells of 105 T042, re-pinned: the store, `fromAdmin` and the event read at EOF.

**Acceptance Scenarios**:

1. **Given** an Active session with `reset_on_logout` on and a resend outstanding past its deadline, **When** the peer sends a Logout above NextNumIn without PossDupFlag(43)=Y, **Then** fixpp writes the deadline's Logout (its Text(58) unchanged), emits the sequence-reset event, records Disconnected once (`onLogout` with the pre-reset numbers), resets the stored numbers, and closes the connection after the write; `fromAdmin` is called once, after the deadline's Logout and before Disconnected (ruling R7).
2. **Given** the same session past the deadline, **When** the peer's Logout is below NextNumIn without 43=Y, **Then** the deadline's Logout is written and Story 1's steps follow: the event, `fromAdmin` once, Disconnected, the reset.
3. **Given** `reset_on_logout` on and fixpp's own ending wait armed, **When** the peer's Logout arrives above NextNumIn, **Then** the wait ends, `fromAdmin` sees the Logout once (ruling R7), and the numbers reset.
4. **Given** fixpp's own ending wait armed, **When** the peer's too-low Logout arrives and `fromAdmin` rejects it, **Then** the session still ends, there is no reset, and no Reject is written, on this route and on the armed in-sequence route alike (ruling R8, FR-011).

---

### User Story 4 - Every received Logout that ends the session follows one rule (Priority: P1)

The operator's sessions end in every way FIX allows: the peer confirms fixpp's own `close(graceful)`, refuses
fixpp's Logon with a Logout, logs out above NextNumIn and waits for its resend, or logs out while fixpp is itself
ending. Today some of these reset and reach `fromAdmin` and others do not. After this feature each one resets under
the knob and reaches `fromAdmin` once, unless a FIX document or correctness gives a reason not to, and B&L states the
reason (ruling R7).

**Why this priority**: it is the class #719 belongs to; a route left out keeps "the same Logout, different handling".

**Independent Test**: the parity cells of research decision D8, one per frame class, each driving every route of that class a
rig can reach and reading the stored numbers, the `fromAdmin` count and the Reject count at EOF.

**Acceptance Scenarios**:

1. **Given** fixpp has sent the Logout of its `close(graceful)` (LogoutSent) and `reset_on_logout` is on, **When** the
   peer's Logout arrives, **Then** `fromAdmin` sees it once, Disconnected follows, then the reset; a rejecting
   `fromAdmin` draws no Reject and no reset.
2. **Given** an initiator in LogonSent, **When** the peer's Logout refuses its Logon, **Then** `fromAdmin` sees it once
   whether or not `reset_on_logout` is set, no Logout is written, and the numbers reset only under the knob; on an mTLS
   session whose identity is not authorised, nothing is delivered and nothing resets, with either knob.
3. **Given** a too-high peer Logout acknowledged at once, or at its 103 bound, or by another ending of fixpp's that
   claims its pending mark (the gap deadline, `close(graceful)`, the liveness give-up), **When** the session ends,
   **Then** `fromAdmin` has seen the Logout once and the numbers are reset under the knob, on a claim only once the
   claiming Logout gets its MsgSeqNum *(rulings R27, R28)*: a claiming Logout that never gets its number makes no reset
   and draws no Reject for a vetoed mark; an outcome keyed to a claiming Logout whose writer has not yet resolved stays
   pending until that writer assigns or fails, and a reset that becomes due after `close(graceful)`'s grace has ended
   its wait is still made, its Reject not written once the transport is gone (FR-013; contract C-9.12; tasks T105, T106b
   to T106d); a `close(terminal)`, an
   `Engine::stop()` or the transport's end while the mark is pending keeps the numbers. *(Ruling R9:)* on the 103 mark
   route `fromAdmin` sees the Logout when it arrives, before fixpp's ResendRequest; when it rejects, nothing is reset at
   the acknowledgement or the claim.
4. **Given** the frame is a PossDup Logout below NextNumIn, **When** the session ends on it, **Then** the numbers reset
   under the knob and `fromAdmin` is not called, on every route, LogoutSent and LogonSent included (ruling R13).
   **Given** a PossDup Logout that stage 1 refuses, on a route that runs stage 1 (data-model E-8: the class is an event
   of stage 1, not a reading of the frame's OrigSendingTime(122)), **When** the session ends on it, **Then** the same.
   In LogoutSent and LogonSent, which run no stage 1, a PossDup Logout at or above NextNumIn is a readable Logout
   whatever its 122: `fromAdmin` sees it once and the numbers reset under the knob (ruling R15(1)).
5. **Given** the frame's MsgSeqNum(34) is missing, unparseable or 0, **When** it arrives, with or without fixpp's
   ending wait armed, or in LogoutSent or LogonSent (ruling R13), **Then** the session ends with no `fromAdmin` and no
   reset.
6. **Given** an Active session with `validate_sequence_numbers` off and no ending wait armed, **When** the peer's Logout
   arrives off NextNumIn without PossDupFlag(43)=Y, **Then** fixpp writes a plain reply Logout, `fromAdmin` sees the
   Logout once, the session ends, NextNumIn is not advanced, and the numbers reset under the knob (ruling R9, FR-014).
7. **Given** an initiator in LogonSent, **When** the peer's Logout refuses its Logon and `fromAdmin` rejects it, **Then**
   no Reject is written, nothing is reset, and the session ends (ruling R9, FR-015).

### Edge Cases

- **PossDupFlag(43)=Y on the too-low Logout**: §4.8.1's rule applies only without 43=Y. Before the gap deadline such a Logout follows the PossDup stage (ignored when 122 is valid, a Reject when 122 is missing or unparseable: the session does not end, unchanged). Where the session ends on it (Reject + Logout when 122 > 52, the gap deadline, fixpp's armed wait) it resets under the knob and reaches no `fromAdmin` (ruling R7, research decision D9).
- **`validate_sequence_numbers` off**: *(changed by ruling R9, U-11)* with no wait armed, an out-of-sequence Logout without 43=Y now ends the session, as the class requires: a plain reply Logout, `fromAdmin` after it, no advance, the reset under the knob (FR-014). *(Ruling R10, U-14:)* a PossDup Logout with validation off that stage 1 passes ends the session the same way when it is above NextNumIn, and stays ignored below it (FIX-SL §4.8.7); *(ruling R11)* stage 1 still runs first for one above NextNumIn: with OrigSendingTime(122) missing or unparseable it draws a Reject (373=1) and the session stays Active (row D7, outside the class); with 122 later than SendingTime(52) it draws a Reject (373=10), then the Logout, and ends the session with row D4's handling (the reset under the knob, no `fromAdmin`). With fixpp's ending wait armed it ends the wait and, after this feature, reaches `fromAdmin` (ruling R7).
- **The gap deadline has expired when the too-low Logout arrives**: the deadline's Logout is written instead (105 T143c). The reset under the knob and the `fromAdmin` delivery must follow the same rule as Story 1 whichever Logout is written.
- **The gap deadline has expired when a too-HIGH Logout arrives** (no 43=Y): the deadline's Logout, then `fromAdmin` and the reset under the knob (FR-008, ruling R7, Story 3).
- **fixpp's own ending wait is armed** (`on_inbound_ending_response_`): at NextNumIn the in-sequence route, except that a rejecting `fromAdmin` writes no Reject (ruling R8); off NextNumIn `fromAdmin` is added at any number, validation on or off, except for a PossDup Logout below NextNumIn (FR-009, ruling R7); a Logout whose MsgSeqNum(34) is missing, unparseable or 0 ends the wait with no `fromAdmin` and, after this feature, no reset and no sequence-reset event (FR-012; data-model E-7).
- **LogoutSent and LogonSent, a Logout whose MsgSeqNum(34) is missing, unparseable or 0, or a PossDup Logout below NextNumIn** *(ruling R13)*: the frame still ends LogoutSent's wait (`close()` is woken) and LogonSent's arm, as today (104 DQ-14). The first gets no `fromAdmin` and no reset; the second, with any OrigSendingTime(122), gets the reset under the knob and no `fromAdmin`. Neither arm runs stage 1, so a PossDup Logout at or above NextNumIn there is processed as a readable Logout whatever its 122 (FR-012; data-model E-8, E-9).
- **A too-low Logout while AwaitingResend**: same path as Active (Arm B); covered by Story 1.
- **mTLS / identity refusal**: the identity gates run before the sequence check (106 D1); a refused identity never reaches this path. Unchanged.
- **The frame's Logout does not fit the 256-byte Logout buffer** (very long CompIDs; the too-low Logout, the deadline's Logout or the plain reply): the session still ends; the frame's own receipt reset must not depend on the write having succeeded (contract C-1.5, C-2.1). A claim's owed reset or Reject follows FR-013 instead: a Logout that does not fit never gets its MsgSeqNum, so it makes neither (rulings R27, R28).
- **onLogout ordering**: onLogout must see the numbers before the reset, as on every other received-Logout reset (B-104-1).
- **A peer Logout while fixpp's liveness give-up Logout is being written**: at NextNumIn or above it, the routes above apply (no Reject on a rejecting `fromAdmin`, ruling R8); otherwise the conditions of limitation L-107-1 apply, stated once and quoted in contract C-8.5, research decision D7 and tasks T157: with sequence validation on, a peer Logout that arrives while the liveness give-up's Logout is being written, and that the give-up's ending absorbs (below NextNumIn without PossDupFlag(43)=Y, or any Logout at the gap deadline), gets no `fromAdmin` and no reset, while a Logout at or above NextNumIn at the same moment gets both. With sequence validation off no Logout is absorbed: the knob-off arm has no W-8 absorption and no resend is ever outstanding, so such a Logout takes row E1's route (data-model E-12 step 0). The absorbed Logout is outside the class (plan U-10, ruling R9): the give-up's ending owns the end (105 C-2 W-8).
- **A store failure during the reset unit**: handled as on the other received-Logout reset points (104's reset unit: logged, not retried, 104 contract RT-4; a persistent store that refused keeps its pre-reset numbers until the next reset, L-104-2); no new failure mode.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: When a peer Logout arrives after Active with MsgSeqNum below NextNumIn, no PossDupFlag(43)=Y, sequence validation on, and no ending wait armed, fixpp MUST keep writing the too-low Logout with the Text "MsgSeqNum too low, expecting N but received M" (N the NextNumIn the frame was checked against, M its MsgSeqNum(34) as parsed, as contract C-1.1 defines them; FIX Session Layer §4.8.1, Test Case 2(c)), MUST NOT write a Text-less reply Logout in its place, and MUST close the connection right after that write with no Logout wait (B-105-2's exception, unchanged).
- **FR-002**: That too-low peer Logout MUST emit the same sequence-reset event (`sequence_numbers_reset{by_peer_request = false}`) that B-104-1's other received-Logout points emit, with or without `reset_on_logout`, as B-104-1 states those points do (ruling R6). Under `reset_on_logout` only, it MUST reset the session's stored sequence numbers at a reset point equivalent to B-104-1's other received-Logout reset points, after Disconnected is recorded and onLogout has seen the pre-reset numbers. Without `reset_on_logout`, the stored numbers MUST stay unchanged.
- **FR-003**: NextNumIn MUST NOT be advanced by the too-low Logout itself (§4.8.1: the message is not processed); under `reset_on_logout` the reset of FR-002 sets it.
- **FR-004** *(Reject amended by ruling R8, FR-011)*: fixpp MUST deliver the too-low peer Logout to `fromAdmin` (as QuickFIX C++, J and Go do; the FIX documents are silent on callbacks). Whatever `fromAdmin` does (returns, rejects, throws), the session MUST still end as FR-001 states (§4.8.1 requires the termination; QuickFIX C++, where a throwing `fromAdmin` skips the disconnect, is not followed there). When `fromAdmin` rejects or throws, FR-002's reset MUST NOT run, as on fixpp's in-sequence Logout path (`from_admin_rejected` suppresses the reset) and in QuickFIX, where processing stops before the reset. `fromAdmin` runs after the too-low Logout is written (ruling R1); a rejecting `fromAdmin` draws the in-sequence path's best-effort Reject after that Logout, and a throwing one ends the session with `app_callback_threw`, no Reject (ruling R2); B&L records each difference from QuickFIX. This is an exception to B-103-10's "a too-low frame reaches no callback" for this one message, and B-103-10 MUST say so.
- **FR-005**: The too-low Logout MUST NOT gain SessionStatus(1409) in this feature. §4.8.1's "should … SessionStatus(1409) set to 9" for FIXT sessions is recorded as a follow-up issue, fixpp#734 (every too-low Logout fixpp sends, not only this one) and in B&L as a departure from the document.
- **FR-006** *(amended by ruling R5; narrowed by ruling R7; disclosures added by rulings R10 and R11)*: The routes on which the received Logout does not end the session (research's enumeration, "outside the class": a Logout the validate gate Rejects, a PossDup Logout ignored or Rejected before the gap deadline, *(ruling R11)* a PossDup Logout above NextNumIn with sequence validation off whose OrigSendingTime(122) is missing or unparseable (stage 1's Reject, 373=1; row D7), a PossDup Logout below NextNumIn with sequence validation off (ignored; row E2-lower, ruling R10), a second too-high Logout while a mark is pending (before the gap deadline; at it the frame takes row D8b's ending with no `fromAdmin`, ruling R19, FR-008), any Logout drained while the 103 bound acknowledges, a Logout absorbed during the liveness give-up's write (limitation L-107-1, ruling R9), a pending mark ended by `close(terminal)`, `Engine::stop()` or the transport (its numbers; its `fromAdmin` runs at receipt, FR-013), *(ruling R10, U-13)* a pending mark ended by another frame's silent ending (a BeginString or CompID failure, the MsgSeqNum-0 ending, an internal refusal of another frame's number: it keeps its numbers, owes no reset, and its `fromAdmin` ran at receipt), and a Logout after fixpp's pre-Active refusal) MUST keep today's observable behaviour, and so MUST the frame classes to which FR-012 gives neither the reset nor `fromAdmin`, on every route where they change in no other way; the plan MUST cite the cell that pins each. On the two mark endings above (`close(terminal)`, `Engine::stop()` or the transport, row D11f; another frame's silent ending, U-13) the one permitted change is FR-013's `fromAdmin` at receipt, which runs before the session's end is known; their numbers are today's. The exception rows that change are FR-012's (the armed route's MsgSeqNum(34) missing, unparseable or 0: no reset and no sequence-reset event, row C6; the PossDup and stage-1-refused Logouts at their endings) and FR-010's (row A4, LogonSent with the mTLS identity refused: the gate's event, `session_event_compid_authorization_failed`, with the knob off too, ruling R9, plan I-2).
- **FR-007**: The B&L file MUST record the change: amend B-104-1 to list the too-low peer Logout's reset point and the too-high Logout's at the gap deadline, amend B-103-10's T143b amendment and B-105-2's exception text if they state "no reset", amend B-105-2's "the peer's Logout ends the wait at any MsgSeqNum(34)" for FR-009's `fromAdmin`, amend B-537-2's "when the frame at the deadline is the peer's own Logout, no wait follows" for the receipt that now follows it (the event, Disconnected, the reset under the knob, and `fromAdmin` unless the frame is a PossDup one below NextNumIn or one stage 1 refuses; research decision D7), and re-word the 105 "Departures from QuickFIX" row so the reply's departure cites §4.8.1 and the reset is no longer a departure. *(Amended by rulings R7, R8:)* B-104-1's reset points become "every received Logout that ends the session, except …" (FR-012's classes, each with its reason); B-103-7's "the too-high Logout reaches no `fromAdmin`" and its Risk-R8 departure are retired; 104's DQ-12, DQ-12a and DQ-14 rows are amended; a 107 section states the class (B-107-1) and its Departures table (research decision D7). *(Amended by ruling R9:)* the 107
  section adds limitation L-107-1 (a Logout absorbed during the liveness give-up's write) and a surfaces line (the C++
  `Session` layout change); B-103-7's "fixpp does not" call `fromAdmin` at receipt is retired. #719 is the closing issue. *(Amended by ruling R18:)*
  `L-497-1` gains condition (7): no zero is claimed for the received-Logout ending routes.
- **FR-008** *(ruling R5, OR-6)*: A peer Logout above NextNumIn, without PossDupFlag(43)=Y, with sequence validation on, that meets the gap deadline MUST keep the deadline's Logout (its Text(58), no Reject, no wait, the close after the write) and MUST then be handled as the too-high Logout's acknowledgement is (B-103-7, B-104-1): the sequence-reset event with or without the knob, Disconnected with `onLogout` seeing the pre-reset numbers, and under `reset_on_logout` the reset at a receipt reset point. NextNumIn MUST NOT be advanced. *(Amended by ruling R7:)* `fromAdmin` MUST be called once, after the deadline's Logout and the event and before Disconnected, with FR-004's endings (103 Risk R8 is lifted). *(Amended by ruling R19:)* while a too-high mark is pending, the frame reaches no `fromAdmin` (the mark's receipt delivered the too-high Logout, FR-013), and its claim of the mark reads the veto: a vetoed mark makes no reset, its Reject (RefSeqNum(45) the mark's MsgSeqNum) written after the deadline's Logout, *(rulings R27, R28)* once that Logout gets its MsgSeqNum (FR-013).
- **FR-009** *(ruling R5, OR-7)*: With fixpp's own ending wait armed after Active, a peer Logout whose MsgSeqNum(34) parses, is not 0 and is below NextNumIn, without PossDupFlag(43)=Y, with sequence validation on, MUST be delivered to `fromAdmin` once, after the event and before Disconnected, with FR-004's endings: a reject draws no Reject (ruling R8, FR-011; the armed in-sequence route `on_inbound_active_logout_` changes alike) and suppresses the reset; a throw ends with `app_callback_threw` and no reset; a late parse failure closes, no reset. Everything else on that route MUST stay as today: the wait ends, no reply is written, NextNumIn is not advanced, the reset is made under the knob. *(Widened by ruling R7:)* the same delivery applies off NextNumIn above it, with any PossDupFlag(43), and with sequence validation off; only a PossDup Logout below NextNumIn keeps no `fromAdmin`, and one whose MsgSeqNum(34) is missing, unparseable or 0 gets neither `fromAdmin` nor the reset (FR-012).
- **FR-010** *(ruling R7, the class)*: Every received peer Logout that ends the session MUST get, on every route of
  research's closed enumeration, (i) under `reset_on_logout` the reset at a reset point after Disconnected, with
  `onLogout` seeing the pre-reset numbers (where it fires: in LogoutSent it fired at fixpp's own Active→LogoutSent
  edge, before the peer's Logout arrived; in LogonSent the session never logged on and it fires none; data-model E-9),
  and (ii) one `fromAdmin` delivery, unless `fromAdmin` rejects or throws
  (which suppresses the reset, FR-004) or the route is an exception of FR-012. This covers LogoutSent (the confirmation
  of fixpp's Logout), LogonSent (a Logout refusing fixpp's Logon, with or without the knob: the mTLS gate runs first),
  the armed wait at any number, Arm B, the gap deadline for every frame class, the Arm-D Logout after its Reject, the
  too-high Logout acknowledged at once or at its bound, and the ending of fixpp's that claims a pending too-high mark
  (the gap deadline or another `send_ending_logout_` caller, `close(graceful)`, the liveness give-up, and the 103
  bound's refused claim, which hands the reset to the Logout in flight, row D11d; *(rulings R27, R28)* each subject to
  FR-013's number-assignment condition; tasks T105, T106b to T106d), and *(ruling R9)*
  the out-of-sequence Logout with sequence validation off (FR-014), and *(ruling R10, U-14)* the PossDup one above
  NextNumIn with sequence validation off that stage 1 passed. On routes where fixpp writes a Logout for the
  frame, `fromAdmin` MUST run after that Logout (ruling R1), except on the 103 mark route and the endings that claim
  its mark, where it runs at receipt (FR-013). Every delivery of the class is to `fromAdmin` (MsgType 5 is an admin
  type, `is_admin_msgtype`); no route of the class reaches `fromApp`.
- **FR-011** *(ruling R8)*: When fixpp is the logout initiator, its own Logout on the wire or being written when the
  peer's Logout arrives (the armed wait, LogoutSent, the liveness give-up's Logout in flight, `close(graceful)`'s
  Logout in flight, or any other ending Logout of fixpp's in flight when a too-high Logout is acknowledged at once, row
  D9; data-model E-11 is the one predicate), a rejecting `fromAdmin` MUST write no Reject; the reset MUST NOT run; the session MUST end. Where fixpp's Logout is the response, ruling R2's
  best-effort Reject after it stays.
- **FR-012** *(ruling R7, the exceptions)*: These frame classes MUST get one disposition on every route that ends on
  them, and B&L MUST state each reason, as research decision D9's table gives it: a PossDup Logout below NextNumIn:
  the reset, no `fromAdmin` (FIX-SL §4.8.7, p. 39); a PossDup Logout that stage 1 refuses (OrigSendingTime(122)
  missing, unparseable or later than SendingTime(52)), on a route that runs stage 1, as data-model E-8 defines the
  class: the reset, no `fromAdmin` (FIX-SL §9.4, p. 65); a Logout whose
  MsgSeqNum(34) is missing, unparseable or 0: neither (FIX-SL §4.5.3, p. 27, for a missing one; FIX 4.4 Vol. 1, p. 14,
  "SeqNum: … Value must be positive", for 0 or an unparseable one); a Logout whose identity the session refuses
  (BeginString, CompIDs, mTLS): neither, as today, a correctness exception with no FIX document cited (B-106-1's rule:
  a frame failing the session's identity checks is not this peer's Logout); a Logout that it cannot read (a header
  fault, a late parse failure, an unconsumable number): neither, as today (092 contract C-2 and C-6, 092 FR-019); and an
  acceptor's first frame: neither, as today (FIX-SL §4.8.8 Table 3, p. 39: the Logon must be the first message). A
  frame that fits two classes takes the one data-model E-8's precedence gives. *(Ruling R13:)* LogoutSent and LogonSent
  are routes of this requirement too: their Logout arms classify the frame by MsgSeqNum(34) and PossDupFlag(43) for the
  reset and `fromAdmin` only, and the frame ends the wait or the arm as 104 DQ-14 gives it. FR-012 has no exception.
  A route that runs no stage 1 (the armed wait, LogoutSent, LogonSent) has no stage-1-refused frame: there a 43=Y
  Logout at or above NextNumIn is a readable Logout whatever its 122, with `fromAdmin` once and the reset under the
  knob, while in Active stage 1 refuses the same bytes (ruling R15(1), disclosed in B&L; contract C-9.7).
- **FR-013** *(ruling R7, the too-high Logout; point settled by ruling R9)*: A too-high peer Logout MUST reach
  `fromAdmin` once on every route that ends on it. On the 103 mark route it MUST run at receipt, after the mark is set
  (so a send from inside it is refused, B-103-7) and before fixpp's ResendRequest, and nowhere later; a second too-high
  Logout while the mark is pending MUST NOT reach it. A rejecting `fromAdmin` there MUST suppress the reset at the
  mark's acknowledgement or claim, its Reject written after the Logout that acknowledges or claims the mark (plan I-3, confirmed by ruling R10: the mark is set only while no Logout of fixpp's is in flight and no close or stop has begun, so the peer's Logout came first, fixpp's Logout is the response, and FR-011 does not apply); a throwing one MUST end the session with
  `app_callback_threw`, with nothing written and no bound left; a late parse failure of the frame MUST clear the mark
  and close the session (092 contract C-6), with nothing written, no bound and no reset. The ending that claims a pending mark (FR-010's list)
  MUST make the reset under the knob at its Disconnected, after `onLogout`, unless the mark carries a veto
  *(subject to the number-assignment condition below, rulings R27, R28)*;
  *(ruling R16)* so MUST the peer's resent Logout at NextNumIn that claims the mark (row D11e): a vetoed mark gets no
  reset there, the session still ends, that Logout's own `fromAdmin` delivery stands, and at most one Reject is written
  per MsgSeqNum (no second Reject for the same number when that delivery also rejects); *(ruling R19)* so MUST every other site that claims the mark (as scoped by ruling R20: where the veto can change an outcome), the receipt sub-arm's claim at Arm B, the
  gap deadline and the knob-off and PossDup arms included (a vetoed mark gets no reset at the sub-arm's reset point, its
  Reject written after the sub-arm's Logout), and a too-high Logout that meets the gap deadline while the mark is pending
  MUST NOT reach `fromAdmin` (the mark's receipt delivered it; FR-008); a
  `close(terminal)`, `Engine::stop()`, the transport's end or a transport reinstall MUST NOT, and MUST leave no reset
  owed, and no veto, to a later connection (research decision D11, plan U-8). *(Rulings R27 and R28; contract C-9.12;
  data-model E-13.)* A reset or a vetoed mark's Reject owed by the claim of an ending of fixpp's (FR-010's list), and the
  veto Reject of the receipt sub-arm's claim, are owed only once the claiming Logout gets its MsgSeqNum: at its writer's assignment, or
  at the claim when that Logout already has its number. A claiming Logout that got its number resets, or is followed by
  the Reject, whatever happens to it after, except where `close()`'s reset wait expires first (B-104-2's bound;
  B-104-1's "a receipt `close()` could not wait for"; data-model E-13, "What follows"); one that never gets its number makes neither the reset nor the Reject
  (contract C-9.12 and data-model E-13 place each exit). An outcome keyed to a Logout in flight whose writer is
  unresolved MUST stay pending until that writer assigns or fails before assigning, and no other ending,
  `close(graceful)` included, may discard it meanwhile. When `close(graceful)`'s grace ends its wait first, a reset
  that becomes due at the writer's later assignment MUST still be made, and the Reject MUST NOT be written, since the
  transport is gone (tasks T105, T106b to T106d).
- **FR-014** *(ruling R9, U-11)*: With `validate_sequence_numbers` off and no ending wait armed, a peer Logout off
  NextNumIn without PossDupFlag(43)=Y MUST end the session as a receipt: one plain reply Logout (no Text: the sequence check whose result §4.8.1's Text
  reports is off; research decision D11), the
  sequence-reset event, `fromAdmin` once after the reply, no advance of NextNumIn, Disconnected with `onLogout` seeing
  the pre-reset numbers, and under `reset_on_logout` the reset unless `fromAdmin` rejected or threw; a reject draws
  the best-effort Reject after the reply (none when fixpp's own Logout was in flight, FR-011); a throw ends with
  `app_callback_threw`. *(Ruling R10, U-14:)* a PossDup Logout above NextNumIn that stage 1 passed takes the same route; one below NextNumIn stays ignored (FIX-SL §4.8.7). *(Ruling R11:)* stage 1 runs first: a PossDup Logout above NextNumIn whose OrigSendingTime(122) is missing or unparseable draws a Reject (371=122, 373=1) and the session stays Active (FR-006, row D7); one whose 122 is later than SendingTime(52) draws a Reject (371=122, 373=10), then the Logout, and gets FR-012's stage-1-refused disposition: the reset under the knob, no `fromAdmin` (row D4).
- **FR-015** *(ruling R9, U-9)*: In LogonSent, a rejecting `fromAdmin` on the peer's Logout MUST write no Reject and
  no Logout (104 DQ-9) and make no reset, because the session never became Active (U-9's ground, not R8's: fixpp sent
  no Logout there; the class's "reset unless `fromAdmin` rejected" holds); a throwing one MUST end the session with `app_callback_threw` and no reset; the session ends either way.

### Key Entities

- **The too-low peer Logout**: a Logout received after Active with MsgSeqNum below NextNumIn and no 43=Y.
- **The class (ruling R7)**: a received peer Logout that ends the session, on any route of research's closed enumeration.
- **The `reset_on_logout` reset point**: the point at which a received Logout's configured reset runs (B-104-1), after Disconnected and onLogout.
- **Ends the session** (the class's test, research's "Ends on it" column): a received Logout ends the session when the
  session's end follows from that Logout: fixpp answers or acknowledges it (at once, at the 103 bound, or by an ending
  of fixpp's that claims its mark, which is the acknowledgement, 103 D4.6), it resolves fixpp's own ending wait or
  LogoutSent, it refuses fixpp's Logon in LogonSent, or fixpp refuses it in a way that ends the session (Arm D, the gap
  deadline, the MsgSeqNum-0 ending). It does not when the end was decided before the frame arrived (the give-up's
  absorption, row D14 (iii); fixpp's pre-Active refusal, row A6), when another event ends the session (a terminal close,
  a stop or the transport, row D11f; another frame's silent ending, U-13), or when the session stays Active.
- **Stage 1**: fixpp's PossDup header check (`on_inbound_active_poss_dup_`, 021's Stage 1: Arm C, RC#1 and Arm D):
  for a 43=Y frame other than 35=4, OrigSendingTime(122) must be present, parse, and be no later than SendingTime(52).
  It runs in `on_inbound_active_` after the too-high arm (which is skipped with sequence validation off or while a
  resend is outstanding) and before `check_inbound`; fixpp's armed wait reaches the frame first (research's section "T135").

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: With `reset_on_logout` on, after a too-low peer Logout, or a too-high one at the gap deadline, or (ruling R7) any received Logout that ends the session and whose frame class resets (FR-010, FR-012; *(rulings R27, R28)* for an ending of fixpp's that claims a pending too-high mark, only once its claiming Logout gets its MsgSeqNum, FR-013; tasks T105, T106b to T106d), the next session starts from the initial sequence numbers on every route a peer can drive that can set the knob (Engine initiator, Engine acceptor, direct Session, a TOML-configured session) — zero manual resets needed. The C ABI and Python have no `reset_on_logout` surface (ruling R6); the C route is SC-003's.
- **SC-002** *(widened by ruling R7)*: For every frame class of research decision D9, on every route of the closed enumeration that ends on that frame, the session resets or not depending only on the knob and on `fromAdmin`'s result, and `fromAdmin` is reached or not depending only on the frame class, never on the route (the state, an ending wait, the gap deadline, the 103 mark, another ending's claim): the parity cells read the same stored numbers, the same `fromAdmin` count and, for a rejecting `fromAdmin`, the Reject count FR-011 gives that route. *(Rulings R27, R28.)* This parity holds subject to FR-013's number-assignment condition: on a route where an ending of fixpp's claims a pending too-high mark, the reset and a vetoed mark's Reject also depend on whether the claiming Logout got its MsgSeqNum, and an outcome keyed to an unresolved writer waits for it (tasks T105, T106b to T106d). The reply written, the event and NextNumOut may differ by route, as each row's "After 107" states; with `reset_on_logout` off "the same stored numbers" means the same NextNumIn, since NextNumOut moves with what the route writes (contract C-2.2). *(Ruling R11:)* the stage-1-refused class's membership depends on `validate_sequence_numbers` and on whether a resend is outstanding, for a PossDup(43=Y) Logout above NextNumIn with OrigSendingTime(122) later than SendingTime(52): with validation off, or with validation on and a resend outstanding (the too-high arm is skipped then, so stage 1 runs), it is stage-1-refused (row D4); with validation on and no resend outstanding the same bytes take the too-high arm and are a readable Logout (rows C4, D9, D10), so the parity cells key those instances on validation off or a resend outstanding (tasks T144).
- **SC-003**: For row D5 (the too-low Logout with no ending wait armed), the reply on the wire is unchanged: exactly one Logout carrying the too-low Text, then the close, on the Engine, the direct Session and the C ABI. The other routes' replies are their enumeration rows' (research's closed enumeration).
- **SC-004**: Every behaviour FR-006 keeps is unchanged, shown by its existing cells passing with their assertions unmodified (a control whose helper call changes only through tasks T032's behaviour-neutral helper split keeps its expected values, for example tasks T061's and T091's C5 control); the cells that pinned the old behaviour of a route in the class are re-pinned (research decision D8, both tables).

## Assumptions

- The owner's 2026-11-27 rule (FIX documents first) settles the reply; it is recorded as the decision basis and flagged to the owner at Gate A.
- 105's close-at-once for this Logout (no wait) stays; the documents' optional 2-second wait for a response is optional, and 105 ruled it out for a Logout drawn by the peer's own Logout.
- C-ABI surface: no new function or field and no C-ABI version bump, subject to ruling R4: quickstart §1's check of the C-reachable validation-off parse-failure edge is a mandatory task, and a different return from a later `fixpp_session_close` or `fixpp_session_send` makes the change C-ABI 1.20 BREAKING-behaviour.
- `reset_on_logout` exists on C++ (`SessionConfig`) and TOML only; no C setter writes it, and Python wraps the C ABI (ruling R6). No new knob on any surface.
- No production change outside the session's handling of a received Logout (the inbound arms, the knob-off arm included since ruling R9, the too-high Logout's mark and acknowledgement, and the endings that claim its mark) and its tests. *(Ruling R9:)* the C++ `Session` layout changes (a field of the existing too-high mark and one new private member, research decision D11); no public signature changes.
- Ruling R4's C-reachable check covers every route where 107 adds a parse a C session reaches: the unarmed route (row D5), the gap deadline (rows D8a and D8b), the armed routes (rows C3 and C4), the immediate acknowledgement of a too-high Logout (row D9, `logout_disconnect_timeout_ms` 0), the 103 mark route's receipt (row D10, ruling R9), a Logout of fixpp's in flight (rows D14 (ii) and D15), LogoutSent (a C session's `fixpp_session_close`, answered by the peer) and LogonSent (a C initiator refused with a Logout). The validation-off routes (C7, E1, E2-upper and ruling R11's halves of rows D4 and D7) have no C reach (no C setter writes `validate_sequence_numbers`). The compared observables are `fixpp_session_close`'s and `fixpp_session_send`'s returns, with `fixpp_session_is_established` read beside them (quickstart §1, tasks T029 and T146).
