# Feature Specification: A peer's Logout below NextNumIn — the reset and the callback that every other received Logout gets

**Feature Branch**: `107-too-low-peer-logout`

**Created**: 2026-11-27

**Status**: Draft

**Input**: User description: "B126 / fixpp#719 (lane S3a, owner 2026-11-27). A peer's Logout (35=5) whose MsgSeqNum is below NextNumIn currently gets fixpp's 'MsgSeqNum too low' Text and no ResetOnLogout reset (105 already disconnects at once). All three QuickFIX engines skip the too-low check for a Logout: a plain reply Logout, the ResetOnLogout reset, then the disconnect. Match QuickFIX's observable behaviour after reading the FIX Session Layer's too-low rule (official FIX documents take priority)."

## Context & Problem

The batch is S3a in `phases/phase-4/issue-batches.md` (parent repo), B126, filed by 105 (T143b). Every premise below was re-derived on `origin/main` `b93b8a28` (106 merged) and against the official FIX documents. The owner's priority rule for this lane (2026-11-27): **the official FIX documents decide; QuickFIX C++/J/Go are secondary evidence of observable practice.**

### What the official FIX documents say

- **FIX Session Layer (November 2020, with errata), §4.8.1 "Ordered message processing" (PDF p. 33–34):** "The FIX session should be terminated if the incoming message MsgSeqNum(34) is less than NextNumIn and PossDupFlag(43) is not set to 'Y', except if the message is the SequenceReset(35=4) with the GapFillFlag(123) set to 'N' (Sequence Reset). A Logout(35=5) message should be sent with the Text(58) field set to indicate that the value in MsgSeqNum(34) is less than NextNumIn when PossDupFlag(43) is not set to 'Y' and SessionStatus(1409) set to 9 (received MsgSeqNum(34) is too low.), followed by terminating the transport layer connection." The only named exception is a non-gap-fill SequenceReset; **a Logout is not excepted.**
- **FIX Session Test Cases (June 2020), scenario 2(c)** "MsgSeqNum(34) lower than expected without PossDupFlag(43) set to Y. Exception: SequenceReset(35=4)": send a Logout with the Text "MsgSeqNum too low, expecting X but received Y", optionally wait for the Logout response ("likely will have inaccurate MsgSeqNum(34)") or 2 seconds, then disconnect. Again no exception for a Logout.
- **§4.10 state table, precedence 15 "Receive Logout(35=5) message":** names only the too-HIGH case (send a ResendRequest); it does not carve the too-low case out of §4.8.1.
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

- Q: Does `fromAdmin` run before or after the too-low Logout is written? → A: After, as on fixpp's in-sequence Logout path; a departure from all three QuickFIX engines, recorded in B&L, because with QuickFIX's order a send started inside `fromAdmin` would go out ahead of the ending Logout (ruling R1, research D2, OR-1).
- Q: What does a rejecting or throwing `fromAdmin` draw? → A: A reject draws the in-sequence path's best-effort Reject, written after the too-low Logout; no reset; the session still ends (FIX-SL §4.8.1). A throw ends the session with `app_callback_threw`, no Reject and no reset (ruling R2, research D3, OR-2).
- Q: Is the route a receipt arm, and do the gap deadline and AwaitingResend follow the same rule? → A: Yes, as planned: a receipt arm in B-104-1's sense, and the gap-deadline and AwaitingResend routes apply the same rule (ruling R3, research D4 and D5, OR-3 and OR-4).
- Q: Does 107 bump the C ABI? → A: No, on one condition: implementation runs quickstart §1's check of the C-reachable validation-off parse-failure edge (plan U-3); if a later `fixpp_session_close` or `fixpp_session_send` then returns differently, the change becomes C-ABI 1.20 BREAKING-behaviour (ruling R4, research D6, OR-5).
- Q: Are a too-high peer Logout at the gap deadline (no reset today) and a too-low peer Logout while fixpp's own ending wait is armed (no `fromAdmin` today) follow-ups, or fixed in 107? → A: Fixed in 107 (FR-008, FR-009; FR-006 amended): the standing rule "enumerate a defect class on its first finding, fix by construction", and the owner rule, since QuickFIX C++ and QuickFIX/J (and QuickFIX/Go, read for the plan amendment) call `fromAdmin` on the armed route and all three engines reset (ruling R5, research D5, OR-6 and OR-7). A too-high Logout still reaches no `fromAdmin` (B-103-7, 103 Risk R8).
- Q: Do the plan's spec findings SF-1 to SF-4 apply? → A: Yes: SC-001 drops the C ABI (C and Python have no `reset_on_logout` surface; TOML reaches it); US1 scenario 2's "today's behaviour" is the stored numbers only; the sequence-reset event fires with or without the knob (FR-002); the Assumptions say no C-ABI bump, subject to R4 (ruling R6).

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

**Independent Test**: the existing T143b cells keep their reply, Text and close-at-once assertions; only their reset assertion changes under the knob.

**Acceptance Scenarios**:

1. **Given** an Active session, **When** a too-low peer Logout arrives, **Then** exactly one Logout is written, carrying the too-low Text, and no plain (Text-less) reply Logout is written.

---

### User Story 3 - One rule for a peer Logout that ends the session, wherever it arrives (Priority: P1)

The same operator's counterparty sometimes sends its Logout above NextNumIn while fixpp is waiting for a resend, and the gap deadline passes; at other times it sends a too-low Logout just after fixpp has sent a Logout of its own. Today the first keeps the old numbers under `reset_on_logout` (the same too-high Logout before the deadline resets), and the second never reaches the application's `fromAdmin` (the same too-low Logout with no wait armed does, after this feature). After this feature both follow the same rule as every other received Logout (ruling R5).

**Why this priority**: it is the same defect class as Story 1, found while planning it; leaving it open keeps the "same Logout, different handling" behaviour #719 is about.

**Independent Test**: the gap-deadline cells of 105 T143c and the armed-wait cells of 105 T042, re-pinned: the store, `fromAdmin` and the event read at EOF.

**Acceptance Scenarios**:

1. **Given** an Active session with `reset_on_logout` on and a resend outstanding past its deadline, **When** the peer sends a Logout above NextNumIn without PossDupFlag(43)=Y, **Then** fixpp writes the deadline's Logout (its Text(58) unchanged), emits the sequence-reset event, records Disconnected once (`onLogout` with the pre-reset numbers), resets the stored numbers, and closes the connection after the write; `fromAdmin` is not called, as for every too-high Logout (B-103-7).
2. **Given** the same session past the deadline, **When** the peer's Logout is below NextNumIn without 43=Y, **Then** the deadline's Logout is written and Story 1's steps follow: the event, `fromAdmin` once, Disconnected, the reset.
3. **Given** `reset_on_logout` on and fixpp's own ending wait armed, **When** the peer's Logout arrives above NextNumIn, **Then** behaviour is unchanged: the wait ends, the numbers reset, no `fromAdmin`.
4. **Given** fixpp's own ending wait armed, **When** the peer's too-low Logout arrives and `fromAdmin` rejects it, **Then** the session still ends, there is no reset, and the rejection is answered as on the armed in-sequence route (FR-009).

### Edge Cases

- **PossDupFlag(43)=Y on the too-low Logout**: §4.8.1's rule applies only without 43=Y. Today such a Logout follows the PossDup stage (ignored when 122 is valid, a Reject when 122 is missing or bad, Reject + Logout when 122 > 52). Unchanged by this feature.
- **`validate_sequence_numbers` off**: the too-low Logout reaches the knob-off arm, gets `fromAdmin`, and the session stays Active (re-derive). Unchanged by this feature, listed so the plan states it.
- **The gap deadline has expired when the too-low Logout arrives**: the deadline's Logout is written instead (105 T143c). The reset under the knob and the `fromAdmin` delivery must follow the same rule as Story 1 whichever Logout is written.
- **The gap deadline has expired when a too-HIGH Logout arrives** (no 43=Y): the deadline's Logout, then the reset under the knob, no `fromAdmin` (FR-008, Story 3).
- **fixpp's own ending wait is armed** (`on_inbound_ending_response_`): at NextNumIn the in-sequence route, unchanged; below NextNumIn without 43=Y, with sequence validation on, `fromAdmin` is added (FR-009); above NextNumIn, with 43=Y, or with sequence validation off, unchanged (no `fromAdmin`, the reset under the knob).
- **A too-low Logout while AwaitingResend**: same path as Active (Arm B); covered by Story 1.
- **mTLS / identity refusal**: the identity gates run before the sequence check (106 D1); a refused identity never reaches this path. Unchanged.
- **The too-low Logout does not fit the 256-byte Logout buffer** (very long CompIDs): the session still ends; the reset rule must not depend on the write having succeeded.
- **onLogout ordering**: onLogout must see the numbers before the reset, as on every other received-Logout reset (B-104-1).
- **A store failure during the reset unit**: handled as on the other received-Logout reset points (104's reset unit); no new failure mode.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: When a peer Logout arrives after Active with MsgSeqNum below NextNumIn, no PossDupFlag(43)=Y, sequence validation on, and no ending wait armed, fixpp MUST keep writing the too-low Logout with the Text "MsgSeqNum too low, expecting N but received M" (FIX Session Layer §4.8.1, Test Case 2(c)), MUST NOT write a Text-less reply Logout in its place, and MUST close the connection right after that write with no Logout wait (B-105-2's exception, unchanged).
- **FR-002**: That too-low peer Logout MUST emit the same sequence-reset event (`sequence_numbers_reset{by_peer_request = false}`) that B-104-1's other received-Logout points emit, with or without `reset_on_logout`, as B-104-1 states those points do (ruling R6). Under `reset_on_logout` only, it MUST reset the session's stored sequence numbers at a reset point equivalent to B-104-1's other received-Logout reset points, after Disconnected is recorded and onLogout has seen the pre-reset numbers. Without `reset_on_logout`, the stored numbers MUST stay unchanged.
- **FR-003**: NextNumIn MUST NOT be advanced by the too-low Logout itself (§4.8.1: the message is not processed); under `reset_on_logout` the reset of FR-002 sets it.
- **FR-004**: fixpp MUST deliver the too-low peer Logout to `fromAdmin` (as QuickFIX C++, J and Go do; the FIX documents are silent on callbacks). Whatever `fromAdmin` does (returns, rejects, throws), the session MUST still end as FR-001 states (§4.8.1 requires the termination; QuickFIX C++, where a throwing `fromAdmin` skips the disconnect, is not followed there). When `fromAdmin` rejects or throws, FR-002's reset MUST NOT run, as on fixpp's in-sequence Logout path (`from_admin_rejected` suppresses the reset) and in QuickFIX, where processing stops before the reset. `fromAdmin` runs after the too-low Logout is written (ruling R1); a rejecting `fromAdmin` draws the in-sequence path's best-effort Reject after that Logout, and a throwing one ends the session with `app_callback_threw`, no Reject (ruling R2); B&L records each difference from QuickFIX. This is an exception to B-103-10's "a too-low frame reaches no callback" for this one message, and B-103-10 MUST say so.
- **FR-005**: The too-low Logout MUST NOT gain SessionStatus(1409) in this feature. §4.8.1's "should … SessionStatus(1409) set to 9" for FIXT sessions is recorded as a follow-up issue (every too-low Logout fixpp sends, not only this one) and in B&L as a departure from the document.
- **FR-006** *(amended by ruling R5)*: The PossDupFlag(43)=Y, `validate_sequence_numbers`-off, LogoutSent and LogonSent routes MUST keep today's observable behaviour, and so MUST the armed-wait route except FR-009's change, and the gap deadline's Logout except FR-008's and FR-001's frames (each is listed in Edge Cases); the plan MUST cite the cell that pins each.
- **FR-008** *(ruling R5, OR-6)*: A peer Logout above NextNumIn, without PossDupFlag(43)=Y, with sequence validation on, that meets the gap deadline MUST keep the deadline's Logout (its Text(58), no Reject, no wait, the close after the write) and MUST then be handled as the too-high Logout's acknowledgement is (B-103-7, B-104-1): the sequence-reset event with or without the knob, Disconnected with `onLogout` seeing the pre-reset numbers, and under `reset_on_logout` the reset at a receipt reset point. NextNumIn MUST NOT be advanced, and `fromAdmin` MUST NOT be called (B-103-7's "the too-high Logout reaches no `fromAdmin`", 103 Risk R8, unchanged).
- **FR-009** *(ruling R5, OR-7)*: With fixpp's own ending wait armed after Active, a peer Logout whose MsgSeqNum(34) parses, is not 0 and is below NextNumIn, without PossDupFlag(43)=Y, with sequence validation on, MUST be delivered to `fromAdmin` once, after the event and before Disconnected, with FR-004's endings: a reject draws the best-effort Reject of the armed in-sequence route (`on_inbound_active_logout_`) and suppresses the reset; a throw ends with `app_callback_threw` and no reset; a late parse failure closes, no reset. Everything else on that route MUST stay as today: the wait ends, no reply is written, NextNumIn is not advanced, the reset is made under the knob.
- **FR-007**: The B&L file MUST record the change: amend B-104-1 to list the too-low peer Logout's reset point and the too-high Logout's at the gap deadline, amend B-103-10's T143b amendment and B-105-2's exception text if they state "no reset", amend B-105-2's "the peer's Logout ends the wait at any MsgSeqNum(34)" for FR-009's `fromAdmin`, and re-word the 105 "Departures from QuickFIX" row so the reply's departure cites §4.8.1 and the reset is no longer a departure. #719 is the closing issue.

### Key Entities

- **The too-low peer Logout**: a Logout received after Active with MsgSeqNum below NextNumIn and no 43=Y.
- **The `reset_on_logout` reset point**: the point at which a received Logout's configured reset runs (B-104-1), after Disconnected and onLogout.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: With `reset_on_logout` on, after a too-low peer Logout, or a too-high one at the gap deadline, the next session starts from the initial sequence numbers on every route a peer can drive that can set the knob (Engine initiator, Engine acceptor, direct Session, a TOML-configured session) — zero manual resets needed. The C ABI and Python have no `reset_on_logout` surface (ruling R6); the C route is SC-003's.
- **SC-002**: For a peer Logout without PossDupFlag(43)=Y, with sequence validation on (FR-001's and FR-008's frames), the session resets or not depending only on the knob, and `fromAdmin` is reached or not depending only on whether its MsgSeqNum lies below or above NextNumIn, never on whether fixpp had an ending wait open or the gap deadline had passed: the armed-wait, unarmed and deadline cells read the same stored numbers and the same `fromAdmin` count for the same frame (ruling R5). Frames outside that scope (43=Y, validation off) keep FR-006's routes (plan U-4, U-5).
- **SC-003**: The reply on the wire is unchanged: exactly one Logout carrying the too-low Text, then the close, on every route above.
- **SC-004**: Every behaviour FR-006 keeps is unchanged, shown by its existing cells passing unmodified; the cells that pinned FR-008's and FR-009's old behaviour are re-pinned (research D8).

## Assumptions

- The owner's 2026-11-27 rule (FIX documents first) settles the reply; it is recorded as the decision basis and flagged to the owner at Gate A.
- 105's close-at-once for this Logout (no wait) stays; the documents' optional 2-second wait for a response is optional, and 105 ruled it out for a Logout drawn by the peer's own Logout.
- C-ABI surface: no new function or field and no C-ABI version bump, subject to ruling R4: quickstart §1's check of the C-reachable validation-off parse-failure edge is a mandatory task, and a different return from a later `fixpp_session_close` or `fixpp_session_send` makes the change C-ABI 1.20 BREAKING-behaviour.
- `reset_on_logout` exists on C++ (`SessionConfig`) and TOML only; no C setter writes it, and Python wraps the C ABI (ruling R6). No new knob on any surface.
- No production change outside the session's inbound Logout handling and its tests.
