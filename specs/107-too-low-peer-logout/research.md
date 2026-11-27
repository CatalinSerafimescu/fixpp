# Research: 107 — A peer's Logout below NextNumIn: the reset and the callback

**Base**: `origin/main` `b93b8a28`, where every reading below was made; the branch adds spec commits only. Readings name
symbols, not lines: re-derive each with `codegraph_explore` (`projectPath` = this tree) or `git grep -n '<symbol>'`.
The spec's Clarifications bind every decision here. Decisions are D1 to D8. Points the documents and the engines leave
open are recorded as **orchestrator-ruling candidates** OR-1 to OR-7: the orchestrator confirms or overturns each; none
is an owner ruling. **Status (2026-11-27):** the orchestrator ruled on every candidate under the owner's delegation (the parent
repository's `decisions/speckit/107-too-low-peer-logout-owner-rulings.md`): OR-1 confirmed as ruling R1, OR-2 as R2,
OR-3 and OR-4 as R3, OR-5 as R4 (conditional on quickstart §1's check); R5 overturns OR-6's and OR-7's "keep and file a
follow-up" candidates and folds both into 107 (D5); R6 applies the plan's spec findings to spec.md.

**Sources, in the owner's order (2026-11-27):**
1. The official FIX documents: FIX Session Layer, November 2020 with errata (FIX-SL), and FIX Session Layer Test Cases,
   June 2020 (FIX-TC), read from text extracted from the local PDFs.
2. Where they do not settle a point and QuickFIX's behaviour has no obvious downside: QuickFIX, C++ first (the drop-in
   target). Local checkouts under `reference-engines/` in the parent repository: quickfix-cpp `v1.16.0` (`2ce8a60`),
   quickfixj `QFJ_RELEASE_3_0_2` (`6334e2d2`), quickfixgo `v0.9.12` (`eff945dd`). Re-derive each with
   `git describe --tags --always` and `git rev-parse --short HEAD` in the checkout.
3. Correctness first; every deviation from QuickFIX goes to B&L (D7).

## Findings that shape the decisions

- **F-1. Arm B records Disconnected inside its helper.** `Session::on_inbound_active_out_of_sequence_`'s Arm B
  (`chk_error == session_seqnum_too_low`) builds the too-low Text and calls `send_ending_logout_`. That helper makes the
  kind `ending_kind::reply` for a 35=5 frame (105 T143c), claims a pending too-high mark, awaits `inbound_logout_leaf_`,
  and, since a reply arms no wait, calls `record_disconnected_unless_already_()` right after the leaf. `onLogout`
  therefore fires inside the helper: any step added after it returns runs after Disconnected and after `onLogout`.
- **F-2. Arm B opens no receipt.** It constructs no `pending_receipt_owner`, so `logout_seen_` stays `none` and no reset
  point is entered. `enter_receipt_reset_point_` asserts (Debug) that a pump frame finds its marker not `none`, and
  `close()` waits only for a receipt whose marker is `pending` (B-104-2). A reset point added to the route needs the
  owner at its entry.
- **F-3. The in-sequence Logout path is the model for every step.** `Session::on_inbound_active_logout_`, in order: the
  receipt owner at entry; a wait armed after Active resolved; in Active, the pending mark claimed, the reply
  (`inbound_logout_leaf_`, kind reply), then the `session_event_sequence_numbers_reset{by_peer_request = false}` event;
  then `fromAdmin` through `parse_and_dispatch_` (a late parse failure releases the receipt and closes; a throw records
  Disconnected and returns `app_callback_threw`; a reject sets `from_admin_rejected` and writes
  `inbound_reject_best_effort_leaf_`'s Reject); then the inbound persist; then `record_disconnected_unless_already_()`;
  then, unless rejected and under `reset_on_logout`, the reset point (cancellation state reset,
  `enter_receipt_reset_point_`, `run_receipt_reset_unit_`). The reply comes before `fromAdmin` there (019 T016's comment,
  "AFTER the FSM acts").
- **F-4. The armed-wait route resets and calls no `fromAdmin`.** `Session::on_inbound_ending_response_` off NextNumIn: the
  receipt owner, the wait resolved, the event, Disconnected, the reset point under the knob; no `fromAdmin` and no reply.
  Pinned by `LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets` (its `expect_response` asserts the reset at
  EOF and `from_admin_logouts` 0 off NextNumIn). Ruling R5 adds `fromAdmin` there for E-1's frame (D5, OR-7).
- **F-5. The reply's own endings on the in-sequence path** (`ResetOnLogout104.ReplyEndings_*`, its `reply_ending` helper):
  a `toAdmin` throw or a failed number assignment returns from the leaf with an error, and no reset is made; a store
  failure or a write failure is discarded by the leaf, and the reset is made. A Logout that does not fit its buffer is
  not built; the leaf returns success and the path goes on.
- **F-6. Who calls `send_ending_logout_` with a frame that may be 35=5.** Re-derive with
  `git grep -n 'send_ending_logout_(' -- src`: Arm B, `resend_gap_deadline_` (the deadline's Logout),
  `on_inbound_active_poss_dup_` (the OrigSendingTime Reject's Logout) and `on_inbound_active_sending_time_reject_`.
  `resend_gap_deadline_` is itself called from the head of `on_inbound_active_out_of_sequence_`, from the PossDup stage-1
  arms (122 absent or unparseable) and from `on_inbound_active_validate_failed_` (re-derive with
  `git grep -n 'resend_gap_deadline_(' -- src`).
- **F-7. The C ABI reaches neither half.** No C setter writes `reset_on_logout`
  (`git grep -n reset_on_logout -- include/fix src/capi` prints nothing; `fixpp_session_config_set_reset_on_logon` is the
  only reset setter), and `CapiApplication` (`src/capi/capi_internal.hpp`) overrides `onLogon`, `onLogout`, `fromApp` and
  `toApp` only, so its `fromAdmin` is the default accept. No C entry point loads TOML (106 F-7). The Python binding wraps
  the C ABI. TOML has the key (`reset_on_logout` in `src/config/scalar_mappers.cpp` and the loader's recognised keys), so a
  TOML-loaded C++ session reaches the reset.
- **F-8. A send from inside `fromAdmin` runs inline.** `Session::send` waits only while `toApp` or `toAdmin` is on the
  stack (brain/components/session.md, the 563/564 rulings, R-1); from `fromAdmin` it runs inline. It is refused with
  `session_invalid_state_for_send` from the Logout owner's set until Disconnected (B-103-14).

## The documents

- **FIX-SL §4.8.1 "Ordered message processing"** (PDF p. 33–34): the session "should be terminated if the incoming
  message MsgSeqNum(34) is less than NextNumIn and PossDupFlag(43) is not set to 'Y', except if the message is the
  SequenceReset(35=4) with the GapFillFlag(123) set to 'N'"; a Logout "should be sent with the Text(58) field set to
  indicate that the value in MsgSeqNum(34) is less than NextNumIn ... and SessionStatus(1409) set to 9 ..., followed by
  terminating the transport layer connection". A Logout is not excepted.
- **FIX-TC §4.5.1, Scenario 2(c)**: the Logout "MsgSeqNum too low, expecting X but received Y", optionally a wait for the
  response "or wait 2 seconds, whichever comes first", then disconnect.
- **FIX-SL §5.4.7** (LFIXT) names its exceptions (a PossDup SequenceReset, a PossDup retransmittable message, a Logon with
  141=Y); a Logout is not one.
- **Silent on** a configured reset on a Logout exchange (an engine knob, not a FIX concept), on application callbacks,
  and on the order between a callback and the reply. The reply is settled by the documents (spec FR-001); the reset, the
  callback and its order are not, and fall to the owner rule's second step.

## The engines

One row per engine, one column per observable, for a peer Logout below NextNumIn, no 43=Y, logged on.

| Engine | Sequence check | `fromAdmin` runs | Reply | NextNumIn | ResetOnLogout reset | Disconnect | `fromAdmin` rejects | `fromAdmin` throws anything else |
|---|---|---|---|---|---|---|---|---|
| QuickFIX C++ (`Session::nextLogout`, `Session::verify`, `Session::next(const Message&, ...)`) | skipped: `verify(logout, false, false)` | inside `verify` (`fromCallback`, after its `try`), **before** the reply | `generateLogout()`, no Text | advanced (`incrNextTargetMsgSeqNum`) | yes (`m_state.reset`) | yes | a field exception leaves `nextLogout` before its reply, reset and disconnect; `next`'s catch writes a Reject (FieldNotFound 373=1, IncorrectDataFormat 373=6, IncorrectTagValue 373=5) and the session stays logged on. `RejectLogon` instead draws a Logout with its text and a disconnect, no Reject | propagates out of `Session::next`, whose catch list has no handler for it: no reply, no reset, no disconnect in the session |
| QuickFIX/J (`Session.nextLogout`, `Session.verify`, `Session.next(Message, boolean)`) | skipped: `verify(logout, false, false)` | inside `verify` (`fromCallback`, after its `try`), **before** the reply | `generateLogout(logout)`, no Text | advanced only when it equals the expected number (QFJ-750) | yes (`resetState`) | yes | `next`'s catch: `handleExceptionAndRejectMessage` writes a Reject for a non-Logon type; no reply, no reset, no disconnect. `RejectLogon`: a Logout (when `isLogoutBeforeDisconnect`) and a disconnect | rethrown by default; with `RejectMessageOnUnhandledException` a Reject 373=99 (QFJ-572) |
| QuickFIX/Go (`inSession.handleLogout`, `session.verifySelect`, `inSession.processReject`) | skipped: `verifySelect(msg, false, false, true)` | inside `verifySelect` (`verifyMsgAgainstAppImpl`, then `fromCallback`), **before** the reply | `sendLogoutInReplyTo`, no Text | not advanced (with ResetOnLogout the reset returns first; without it `checkTargetTooLow` returns before the increment) | yes (`dropAndReset`) | yes (`latentState`) | `processReject`'s default arm: `doReject` and `IncrNextTargetMsgSeqNum`, the session stays in session; no reply, no reset | not applicable (Go reports by return value) |
| fixpp at `b93b8a28` | applied: too low (Arm B) | not called | the too-low Logout with Text (FIX-SL §4.8.1) | not advanced | **no** | yes, after the write (105) | not reached | not reached |

What the three engines share: no too-low check for a Logout, `fromAdmin` before the reply, a plain reply, the reset under
the knob, and a rejecting `fromAdmin` that draws a Reject and keeps the session logged on.

**The routes ruling R5 adds (OR-6, OR-7).** Read from the same checkouts; symbols, not lines.

| Observable | QuickFIX C++ | QuickFIX/J | QuickFIX/Go | fixpp at `b93b8a28` | fixpp after 107 |
|---|---|---|---|---|---|
| A peer Logout above NextNumIn, no 43=Y, a resend outstanding: dispatch | `Session::next` sends every 35=5 to `nextLogout`; `verify(logout, false, false)` checks no number | `Session.next` to `nextLogout`; `verify(logout, false, false)` | `resendState.FixMsgIn` delegates to `inSession.FixMsgIn`, then `handleLogout`; `verifySelect(msg, false, false, true)` | before the deadline the 103 mark or the immediate acknowledgement; at it, the deadline's Logout | unchanged dispatch |
| its `fromAdmin` | called, before the reply | called, before the reply | called, before the reply | no (103 Risk R8) | no (R8 kept; plan U-5) |
| its ResetOnLogout reset | yes (`m_state.reset`) | yes (`resetState`) | yes (`dropAndReset`) | at the acknowledgement yes; **at the deadline no** | yes, at the deadline too |
| A peer Logout after the engine's own Logout: reply | none (`m_state.sentLogout()`) | none (`state.isLogoutSent()`) | none (`logoutState.FixMsgIn` delegates to `inSession.FixMsgIn`; `IsLoggedOn` false) | none | none |
| its `fromAdmin` | called at any number (`verify` before the `sentLogout` test) | called at any number | called at any number (`verifySelect` → `verifyMsgAgainstAppImpl` → `fromCallback`) | at NextNumIn only | at NextNumIn, and below it without 43=Y with validation on |
| its reset | yes | yes | yes | yes | yes, unless `fromAdmin` rejects or throws |

## D1 — Which frames take the new route (FR-001, FR-006)

**Decision.** The route is taken by a frame that is all of: MsgType(35) 5; refused by `check_inbound` as too low
(`chk_error == session_seqnum_too_low`); PossDupFlag(43) not `Y`; `validate_sequence_numbers` on; and reaching
`on_inbound_active_out_of_sequence_` at either of the two places there that write a Logout for it: the gap deadline at
its head (D5) and Arm B. Ruling R5 adds frames to the same receipt route by construction (D5): a too-high Logout
(no 43=Y, validation on) meeting the deadline at that head, which takes the route without `fromAdmin` (OR-6), and E-1's
frame arriving while fixpp's own ending wait is armed, which gains `fromAdmin` on `on_inbound_ending_response_`'s
off-NextNumIn branch (OR-7). Nothing else changes route:
- a PossDup Logout (43=Y): the PossDup stage, unchanged (FR-006);
- `validate_sequence_numbers` off: the knob-off arm, which already calls `fromAdmin` for an admin frame and stays Active
  (FR-006; re-derive in that arm's `is_admin_msgtype` dispatch);
- a Logout the validate gate refuses (`on_inbound_active_validate_failed_`): a Reject and Active, as B-103-10's "Not
  covered" states;
- an ending wait armed: `on_inbound_ending_response_`, unchanged except that E-1's frame (below NextNumIn, no 43=Y,
  validation on) now reaches `fromAdmin` on its off-NextNumIn branch (R5, OR-7; D5);
- LogoutSent (`on_inbound_logout_sent_`) and LogonSent (B-104-1's LogonSent point): unchanged;
- a too-high Logout: 103's mark or acknowledgement before the deadline, unchanged; at the deadline, without 43=Y and with
  validation on, the deadline's Logout and then the same receipt route without `fromAdmin` (R5, OR-6; D5);
- a SendingTime or CompID failure: those guards run before `check_inbound` and keep their disposition, as in QuickFIX,
  whose `verify` returns before `fromCallback` there (no `fromAdmin`, no reset).
- While AwaitingResend with the deadline not reached, the frame reaches Arm B as in Active (spec edge case): the same
  route.

**Rationale.** Spec FR-001's predicate and FR-006's list of routes that keep today's behaviour. Keying the change on
`kind == ending_kind::reply` inside `send_ending_logout_` instead would also reset after the OrigSendingTime Reject's
Logout and after the PossDup Logouts at the deadline (F-6), which FR-006 freezes and where QuickFIX calls no
`fromAdmin` for the first. (The too-high Logout at the deadline, which that key would also catch, is ruling R5's and is
routed by D1's explicit terms, D5.)

**Alternatives.** The class-wide key (every peer Logout that draws a reply-kind ending): rejected for that over-reach. A
predicate in `resend_gap_deadline_` alone: misses Arm B.

## D2 — `fromAdmin` runs after the too-low Logout is written (FR-004; brief point b)

**Decision (OR-1 — confirmed, orchestrator ruling R1, 2026-11-27).** The order is the in-sequence path's (F-3): the too-low Logout first, then the event, then
`fromAdmin`, then Disconnected, then the reset point. **This departs from all three engines**, which call `fromAdmin`
before their reply; B&L records it (D7).

**Rationale: the owner rule's "obvious downside" test, applied to QuickFIX's order.**
1. *A send from inside `fromAdmin` would precede the ending Logout.* It runs inline (F-8), and before the Logout's owner
   is set nothing refuses it, so an application frame would be numbered, stored and written after the peer's too-low
   Logout and before fixpp's. With the reply first the owner is set and B-103-14 refuses the send. The session is ending
   by §4.8.1's "should be terminated", and a frame admitted at that point is one the counterparty may never process.
2. *A throwing `fromAdmin` would have to be followed by a write.* FR-004 requires the too-low Logout whatever `fromAdmin`
   does. With `fromAdmin` first, the throw path would still build, number, store and write a Logout after the
   Application contract's "A thrown exception ⇒ the engine terminal-closes the session" (`application.hpp`). No
   `app_callback_threw` path in `session.cpp` writes anything after the throw (re-derive with
   `git grep -n app_callback_threw -- src/session/session.cpp` and read what follows each).
3. *One order for every received Logout that fixpp answers.* The in-sequence path (019 T016) answers first; the too-low
   Logout is the same peer message.

**What the choice costs.** An application ported from QuickFIX C++ that inspects the Logout in `fromAdmin` sees it after
fixpp's answer is on the wire, as it already does for an in-sequence Logout; a rejecting `fromAdmin`'s Reject follows the
Logout (D3).

**Alternatives.** QuickFIX's order: rejected for the two downsides above; ruling R1 settled the choice. `fromAdmin` first with sends deferred while it runs: a new mechanism for one
route; not taken.

## D3 — A rejecting or throwing `fromAdmin` (FR-004; brief point a)

**Decision (OR-2 — confirmed, orchestrator ruling R2, 2026-11-27).**
- **Reject** (`fromAdmin` returns an error): the in-sequence path's best-effort Reject (`inbound_reject_best_effort_leaf_`,
  RefSeqNum(45) the frame's MsgSeqNum), written after the too-low Logout; no reset; Disconnected; the close at the
  frame's exit, as on every ending of this route. NextNumIn is not advanced (FR-003).
- **Throw**: Disconnected and `app_callback_threw`, as on the in-sequence path; no Reject, no reset. The too-low Logout
  was already written (D2), so the termination FR-004 requires holds by construction.
- **Late parse failure** of the frame in `parse_and_dispatch_`: the receipt released, then `close_on_late_parse_failure_`
  (092 C-6), as on the in-sequence path; no reset.

**Rationale.** All three engines draw a Reject for a rejecting `fromAdmin` on a Logout (the table), and so does fixpp's
in-sequence path, so "a Reject: yes" has no dissent. fixpp departs in what follows it: the engines keep the session logged
on, with no reply and no reset (QuickFIX/Go also advances NextNumIn); fixpp ends it, because FIX-SL §4.8.1 requires the
termination for a too-low message, and spec FR-004 fixes that. QuickFIX C++'s `RejectLogon` has no fixpp analogue
(`fromAdmin` reports by return value, `application.hpp`). A Reject after fixpp's own Logout is the in-sequence path's
shipped order (019 FR-005; B-104-1 lists "a `fromAdmin` throw or reject" among the endings before the reset point), and
it is witnessed on the current tree: `ResetOnLogout104.ReceiptEndsBeforeResetPoint_NoReset_FromAdminReject` asserts one
35=3 written after the in-sequence reply, and no reset. The Reject is best-effort: it is refused when a `close()` has
closed the receipt out first (`ResetOnLogout104.CloseOutThenFromAdminReject_*`), and the new route inherits that.

**Alternatives.** No Reject (the Logout already said why): rejected; the application asked for one, every engine sends
one, and the in-sequence path does. The Reject before the Logout: needs D2's rejected order.

## D4 — The reset point, the event and `onLogout` (FR-002, FR-003; brief point c)

**Decision (OR-3 — confirmed, orchestrator ruling R3, 2026-11-27).** The route is a receipt arm in B-104-1's sense:
1. The receipt opens at the route's entry, after the ending-in-progress test (W-8, which absorbs the frame as today),
   with a `pending_receipt_owner` (F-2), so `close()` waits for it as for every other receipt (B-104-2) and
   `enter_receipt_reset_point_`'s assertion holds. The pending too-high mark is claimed, as `send_ending_logout_` claims it.
2. The too-low Logout (or the deadline's, D5) through `inbound_logout_leaf_` with kind reply: no wait. Its endings follow
   F-5: a `toAdmin` throw or a failed number assignment ends the receipt before the reset point (no reset); a Logout that
   does not fit, a store failure or a write failure does not (the reset is made). That is the spec's "the reset rule must
   not depend on the write having succeeded", read against B-104-1's reply endings.
3. The `session_event_sequence_numbers_reset{by_peer_request = false}` event, with or without the knob, as B-104-1 states
   the Active arm emits it "on every acknowledged peer Logout"; emitted while the state is still Active, as there.
4. `fromAdmin` (D2, D3).
5. No inbound persist: NextNumIn is not advanced (FR-003; under §4.8.1 the message is not processed).
6. Disconnected through `record_disconnected_unless_already_()`, so `onLogout` sees the numbers from before the reset.
7. Unless `fromAdmin` rejected, and under `reset_on_logout`: the reset point as the in-sequence path writes it
   (cancellation state reset, `enter_receipt_reset_point_`, `run_receipt_reset_unit_`, cancellation state restored). A
   failure of the unit is logged and not retried (104 RT-4), as at the other points.
8. The connection closes at the frame's exit (`release_connection_end_`, 105), so the peer reads EOF after the reset, as
   `LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets` pins for the armed route.

**Consequence of F-1.** The route cannot end in `send_ending_logout_`'s own Disconnected, since steps 3 to 7 sit between
the leaf and the Disconnected. The plan names a new sub-arm for it (plan, "Source Code"); `send_ending_logout_` stays the
helper of every other caller.

**Knob off.** Steps 1 to 6 and 8 run; step 7 does not. A knob-off session therefore gains the event and `fromAdmin` for
this frame, where today it has neither: US1 scenario 2's "today's behaviour" holds for the stored numbers only (plan,
spec findings).

**Alternatives.** The event only under the knob: rejected; B-104-1 states it fires "with or without the knob" on the
other acknowledged routes, and FR-002 asks for "the same sequence-reset event those points emit". A reset at teardown
instead of a reset point: superseded by 104 RR-2 (no teardown reset for `reset_on_logout`).

## D5 — The gap deadline and AwaitingResend (spec edge cases; brief point d)

**Decision (OR-4 — confirmed, orchestrator ruling R3, 2026-11-27).** While a resend is outstanding:
- **Before the deadline** the frame reaches Arm B: D4's route with the too-low Text.
- **At or past the deadline** the head of `on_inbound_active_out_of_sequence_` writes the deadline's Logout (its Text(58)
  and no Reject, unchanged, B-537-2), and D4's steps 1 and 3 to 8 apply to it as to the too-low Logout: the same
  receipt, event, `fromAdmin`, Disconnected and reset point. Which Logout is written depends on the deadline; nothing
  else does.
- **The deadline's other callers** (the PossDup stage-1 arms, the validate gate's Reject site) see frames D1 excludes
  (43=Y, or refused by the validate gate), so they are unchanged.

**Rationale.** Spec edge case: "The reset under the knob and the `fromAdmin` delivery must follow the same rule as Story
1 whichever Logout is written." QuickFIX has no gap deadline; its `nextLogout` resets whatever the number.

**The too-high Logout at the deadline (OR-6 — decided in 107 by orchestrator ruling R5, 2026-11-27, overturning the
"keep and file a follow-up" candidate).** Today a **too-high** peer Logout at the deadline gets the deadline's Logout, no
`fromAdmin` and no reset (`LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` pins it
with `reset_on_logout` set), where the same too-high Logout before the deadline resets at its acknowledgement
(`acknowledge_peer_logout_`, B-103-7, B-104-1) and the armed route resets a Logout at any number.

**Decision.** A frame that is MsgType(35) 5, PossDupFlag(43) not `Y`, refused by `check_inbound` as too high, with
sequence validation on, and that meets the deadline at the head of `on_inbound_active_out_of_sequence_`, takes D4's
receipt route with the deadline's Logout (data-model E-4), and without step 4:
1. the receipt owner at entry, the pending too-high mark claimed (as `send_ending_logout_` claims it);
2. the deadline's Logout (its Text(58), no Reject, kind reply, no wait), with F-5's reply endings;
3. the `sequence_numbers_reset{by_peer_request = false}` event, with or without the knob;
4. **no `fromAdmin`**: B-103-7's "the too-high Logout reaches no `fromAdmin`" (103 Risk R8) holds for every too-high
   Logout, at the deadline as before it;
5. no persist, NextNumIn not advanced;
6. Disconnected (`onLogout` with the pre-reset numbers);
7. under `reset_on_logout`, the reset point (cancellation state reset, `enter_receipt_reset_point_`,
   `run_receipt_reset_unit_`, restored);
8. the close at the frame's exit.
This is `acknowledge_peer_logout_`'s shape with the deadline's Logout in place of the plain reply: the deadline's Logout
is the too-high Logout's acknowledgement at the deadline, so B-104-1's "a too-high Logout, at its acknowledgement" covers
it. One sub-arm serves the too-low and the too-high frame, with "call `fromAdmin`" true only for E-1's frame (below
NextNumIn), so the routes cannot drift.

**Engine evidence.** All three engines reset a too-high Logout under ResetOnLogout and call `fromAdmin` for it: QuickFIX
C++ `Session::next` sends every 35=5 to `Session::nextLogout`, whose `verify(logout, false, false)` checks no number,
then `m_state.reset` (`v1.16.0`, `2ce8a60`); QuickFIX/J `Session.nextLogout`, `verify(logout, false, false)`, then
`resetState` (`QFJ_RELEASE_3_0_2`, `6334e2d2`); QuickFIX/Go `resendState.FixMsgIn` delegates to `inSession.FixMsgIn`,
whose `handleLogout` calls `verifySelect(msg, false, false, true)` and then `dropAndReset` (`v0.9.12`, `eff945dd`). The
reset follows them; the missing `fromAdmin` is 103's recorded departure (Risk R8, B-103-7), kept here and reported as an
open point (plan U-5). The PossDup Logout at the deadline stays by FR-006 (plan U-4).

**The armed-wait route's `fromAdmin` (OR-7 — decided in 107 by orchestrator ruling R5, 2026-11-27, overturning the
"keep and file a follow-up" candidate).** With fixpp's own ending wait armed, a peer Logout off NextNumIn ends the wait in
`on_inbound_ending_response_` and resets under the knob, but calls no `fromAdmin` (F-4), so after 107's D4 the same
too-low Logout would reach `fromAdmin` when no wait is armed and not when one is.

**Decision.** On the off-NextNumIn branch of `on_inbound_ending_response_`, a frame that meets E-1's terms other than "no
ending wait armed" (its MsgSeqNum(34) parses, is not 0, and is below `seqnum_mgr_.next_inbound_unsafe()`; PossDupFlag(43)
not `Y`; sequence validation on) is delivered to `fromAdmin`, between the event and Disconnected:
1. the receipt owner (today's), the wait resolved (today's), the event (today's);
2. `fromAdmin` through `parse_and_dispatch_`, with the armed in-sequence route's endings (`on_inbound_active_logout_`
   after its `resolve_ending_wait_`): a late parse failure releases the receipt and closes (`close_on_late_parse_failure_`);
   a throw records Disconnected and returns `app_callback_threw`; a reject marks the receipt rejected and calls
   `inbound_reject_best_effort_leaf_` (RefSeqNum(45) the frame's 34) as that route does;
3. no persist (NextNumIn not advanced, as today and as B-105-2 states);
4. Disconnected; then, unless rejected and under the knob, the reset point (today's).
No reply is written: fixpp's own Logout is the one, already on the wire before the wait was armed, so ruling R1's order
(fixpp's Logout before `fromAdmin`) holds by construction. A Logout above NextNumIn, one with 43=Y, one whose MsgSeqNum(34) is missing,
unparseable or 0, and any Logout with sequence validation off keep today's branch (no `fromAdmin`). The too-high one is
kept by B-103-7 (R8). One with 34 missing or 0 reaches this branch because the response test runs ahead of
`on_inbound_active_`'s MsgSeqNum-0 ending, and `parse_seqnum` reads it as 0, so a bare "below NextNumIn" test would
deliver it, where unarmed it ends the session silently (`LogoutWait105Direct.PeerLogoutMsgSeqNumZero_DuringWait_EndsWaitNoAdvance`
pins the armed reading). The 43=Y and validation-off ones keep their unarmed routes' disposition, which give such a frame no `fromAdmin` either (the PossDup stage ignores an admin 43=Y frame) or are frozen
by FR-006 (the knob-off arm).

**Engine evidence.** All three engines call `fromAdmin` for a Logout that answers their own Logout, at any number:
QuickFIX C++ `Session::nextLogout` runs `verify(logout, false, false)` (whose tail calls `fromCallback`) before it tests
`m_state.sentLogout()` (`2ce8a60`); QuickFIX/J `Session.nextLogout` runs `verify(logout, false, false)` (whose tail
calls `fromCallback`) before `state.isLogoutSent()` (`6334e2d2`); QuickFIX/Go `logoutState.FixMsgIn` delegates to
`inSession.FixMsgIn`, whose `handleLogout` calls `verifySelect(msg, false, false, true)`, which ends in
`verifyMsgAgainstAppImpl` and `fromCallback`, then skips the reply (`IsLoggedOn` false) and resets under ResetOnLogout
(`eff945dd`; this reading replaces "QuickFIX/Go's logout state was not read"). fixpp follows them for E-1's frame; for a
too-high one it keeps R8, as on its other too-high routes.

**What the armed reject draws.** No cell pins what `on_inbound_active_logout_` writes when `fromAdmin` rejects a Logout
that ended an armed wait (re-derive with quickstart §1's census). The new route takes that route's disposition by
construction, and tasks add a control cell for the in-sequence armed reject beside the new one (D8), so both routes are
pinned together (plan U-6).

## D6 — Surfaces (brief point e)

**Decision (OR-5 — confirmed, orchestrator ruling R4, 2026-11-27, conditional: quickstart §1's check of the edge below is
a mandatory task, and its outcome decides 1.20).**
- **C ABI: no change; `version.h` stays at 1.19 and gains no entry.** By F-7 a C session cannot set `reset_on_logout` and
  its `fromAdmin` is the default accept, so neither observable of this feature reaches C; the reply, the close and
  `fixpp_session_is_established` (which follows `onLogout`) are unchanged. Under `[const §X.7]` a breaking change is one
  after which a consumer "sees a call it could already make fail or return a result other than the one documented";
  none does. 105 (1.18) and 106 (1.19) bumped because C observed their changes; that precedent does not apply.
- **The one path a C session can reach, read for what C observes.** After 107 the frame is parsed for `fromAdmin`
  (`parse_and_dispatch_`) where Arm B never parsed it. A too-low Logout that frames but fails that parse (over a parse
  ceiling) now ends through `close_on_late_parse_failure_`, a terminal `close()` (092 C-6's rule for every late inbound
  site), after the too-low Logout was written, where today it ends through Disconnected alone. A C session reaches it
  only with inbound validation off (`fixpp_session_config_set_validate_inbound_messages`): with it on, the validate gate
  parses first and that frame closes there, before `check_inbound`, today and after. What C reads is the same either way:
  the too-low Logout on the wire, the connection closed, `fixpp_session_is_established` false (it follows `onLogout`),
  and `fixpp_session_garbled_frame_count` unchanged (it counts the framer's garbled regions, not late parse failures).
  What this reading has not settled is whether a later C call on that session (`fixpp_session_close`,
  `fixpp_session_send`) returns otherwise after a terminal close than after a Disconnected ending; quickstart §1 has the
  check, and a difference there turns OR-5 into a 1.20 BREAKING entry for this edge (ruling R4). Ruling R5 adds a second
  such parse, on the armed route's off-NextNumIn branch (OR-7), so the same edge is reachable on a C session whose own
  ending wait is armed; the check covers both routes. OR-6 adds no parse (no `fromAdmin` for a too-high Logout).
- **C++ API and ABI:** no public signature or type changes; one private member function in `Session` (no layout change).
  `Application::fromAdmin`'s contract comment already covers "inbound admin message (MsgType 0/1/2/3/4/5)".
- **TOML:** no new key; `reset_on_logout` already loads, so a TOML-configured session reaches the reset.
- **Python:** unaffected (it wraps the C ABI).

**Spec consequence (applied to spec.md by ruling R6).** SC-001 lists "C ABI" among the routes that reset, and the spec's Assumptions say `reset_on_logout`
"already exists on every surface". Both are false for C and Python (F-7). The C route can only witness SC-003 (the wire
unchanged), with the existing cell passing unmodified (D8).

**Alternatives.** A 1.20 bump by precedent: rejected; a version entry with no C-observable change misleads a consumer that
reads the history. Adding `fixpp_session_config_set_reset_on_logout` so C reaches the reset: a new symbol, outside the
spec's scope ("no new function or field").

## D7 — B&L delta (the LIVE `spec/behaviors-and-limitations.md`; brief point g)

Wording direction; conditions, not counts; no line numbers. Each amended row carries an "*(Amended …, 107:)*" marker
naming what it said, as 103 to 106 do.
- **B-104-1.** Add to the reset-point list: "a Logout below NextNumIn without PossDupFlag(43)=Y, after Active, after the
  too-low Logout, or after the gap deadline's Logout when that frame meets the deadline" and "a Logout above NextNumIn
  without 43=Y at the gap deadline, after the deadline's Logout (its acknowledgement there)" (R5, OR-6). Add the early
  endings to the no-reset list in the row's own terms (a `fromAdmin` throw or reject, a late parse failure, a Logout whose
  `toAdmin` throws or whose number cannot be assigned). "a too-high Logout left unacknowledged" stays, now naming the
  case it still covers: a mark another ending claimed (105 contract C-2.8; plan U-4). State that both routes emit the
  event, with or without the knob. The armed route's reset point is unchanged; its no-reset list gains the `fromAdmin`
  reject, throw and late parse failure of D5's OR-7 decision.
- **B-103-10.** "there is no `fromAdmin`, no `fromApp` and no event" gains the exception: when the frame is the peer's own
  Logout, `fromAdmin` is called after the Logout's write, the sequence-reset event is emitted, and under
  `reset_on_logout` the numbers reset (B-104-1); a rejecting `fromAdmin` draws a Reject and no reset. Its T143b amendment
  (no wait) stays.
- **B-105-2.** "The peer's Logout ends the wait at any MsgSeqNum(34) and draws no reply; NextNumIn advances only when it is
  in sequence" gains: "below NextNumIn without 43=Y, with sequence validation on, it is delivered to `fromAdmin`, and a
  reject or throw there ends the receipt with no reset (107)". Its exception sentence (no wait for a Logout drawn by the
  peer's own Logout) does not state "no reset" and stays; the reset at the deadline is B-104-1's and B-537-2's.
- **B-537-2.** "when the frame at the deadline is the peer's own Logout, no wait follows" gains: "without 43=Y, the
  receipt of B-104-1 follows: the event, Disconnected, the reset under the knob, and `fromAdmin` only for a Logout below
  NextNumIn (107)".
- **B-103-7.** "The too-high Logout reaches no `fromAdmin`" stays true; disposition: no change, re-read at
  implementation for a "no reset at the deadline" statement.
- **B-103-15.** Untouched: a too-high Logout that crosses the session's own ending is absorbed at the deadline site by the
  ending-in-progress test (W-8), before the new sub-arm, as today.
- **105's "Departures from QuickFIX" rows.** "The peer's own Logout below NextNumIn, after Active": the reply's departure
  cites FIX-SL §4.8.1 and Test Case 2(c) as its reason; "no reset" is struck (fixpp now resets under the knob, as the
  engines do); the row gains "`fromAdmin` after the Logout's write, where the engines call it before their reply";
  NextNumIn stays "not advanced". "Peer's Logout reply to fixpp's ending Logout, after Active" gains its `fromAdmin`
  reading: fixpp at NextNumIn and below it without 43=Y, the three engines at any number. "NextNumIn for the peer's
  Logout response off NextNumIn": the QuickFIX/Go cell's "not read for this plan" becomes "not advanced"
  (`handleLogout` resets and returns first under ResetOnLogout, else returns at `checkTargetTooLow` or
  `checkTargetTooHigh` before `IncrNextTargetMsgSeqNum`).
- **A new 107 section** with one behaviour row (B-107-1: the routes of D1 to D5, OR-6 and OR-7 included) and its
  Departures table (contract C-7): the reply (FIX-SL §4.8.1), `fromAdmin` after the write (D2), a rejecting `fromAdmin`
  ends the session (D3), NextNumIn (the engines differ among themselves), no SessionStatus(1409) (FR-005, fixpp#734), and
  the too-high Logout at the deadline: the deadline's Logout and no `fromAdmin`, where the engines reply plainly and call it
  (R8).
- **Limitations:** none from OR-6 or OR-7 (fixed in 107, ruling R5). The plan's open points U-4 to U-6, if the
  orchestrator keeps them out of 107, become limitation rows, conditions only, each naming its follow-up issue.
- **Closing issue:** fixpp#719.

## D8 — Test design (FR-001 to FR-009, SC-001 to SC-004; brief point f)

**Cells that pin today's behaviour.** An inventory to re-derive at tasks time with quickstart §1's recipe; at least these:

| Cell (ctest) | Today | After 107 |
|---|---|---|
| `LogoutWait105.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitEofAtOnce` (`session_105_tests`, both roles; WaitCell sets `reset_on_logout`) | store {3, 3} at EOF; `from_admin_logouts` 0 | store {1, 1} at EOF; `from_admin_logouts` 1; reply, Text, EOF at once, NextNumIn 3 and one `onLogout` unchanged; the T143b banner comment rewritten |
| `LogoutWait105Direct.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitClosedAtOnce` | `from_admin_logouts` 0 | 1; a reset assertion only if `DirectRig` sets the knob (re-derive), else the new direct cells carry it |
| `LogoutWait105.PeerLogoutBelowNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` | shares `expect_gap_deadline_logout_no_wait`: no reset, `fromAdmin` 0 | its own expectation: the deadline's Logout and Text unchanged, store {1, 1}, `fromAdmin` 1. The helper is split by ruling R5: it keeps the no-reset expectation for the PossDup cell only (FR-006) |
| `LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` (`session_105_tests`, both roles) | shares `expect_gap_deadline_logout_no_wait`: store {2, written frames + 1} at EOF, `fromAdmin` 0 | store {1, 1} at EOF (FR-008, OR-6); `fromAdmin` 0, the deadline's Logout and Text, no Reject, EOF at once, NextNumIn 2 and one `onLogout` unchanged |
| `LogoutWait105.PeerPossDupLogoutNoOrigSendingTimeAtGapDeadline_DeadlineLogoutNoWait` | the helper's no-reset expectation | unchanged and passing unmodified (FR-006; plan U-4) |
| `LogoutWait105.PeerPossDupLogoutLateOrigSendingTime_RejectThenLogoutNoWaitEofAtOnce`, `LogoutWait105Direct.PeerPossDupLogoutLateOrigSendingTime_RejectThenLogoutClosedAtOnce` | Reject, Logout, no reset, `fromAdmin` 0 | unchanged and passing unmodified (FR-006; plan U-4) |
| `Capi105Wait.PeersLogoutAtTheGapDeadline_DeadlineLogoutThenEofAtOnce` (`capi_recovery_liveness`) | the deadline's Logout, EOF at once | unchanged and passing unmodified (C has no `reset_on_logout`, D6) |
| `Capi105Wait.PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce` (`capi_recovery_liveness`) | one too-low Logout, EOF at once, not established | unchanged and passing unmodified: SC-003's C witness (D6) |
| `ThornyRecoveryFixture.Qfj750_LogoutTooLowSeqnumStillDisconnects` (`interop_thorny_recovery_us2_tests`) | Disconnected | unchanged and passing unmodified (it asserts Disconnected only); its header comment is re-read for a "no reset" or "no callback" claim |
| `expect_response` (helper of the T042 cells) | ties `from_admin_logouts` to `at_next_num_in` (1 at NextNumIn, else 0) | the `fromAdmin` expectation becomes its own argument, so each caller states it |
| `LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets` | armed: reset, `fromAdmin` 0 | `fromAdmin` 1 (FR-009, OR-7); reset, no reply, no persist, EOF and one `onLogout` unchanged; the armed half of SC-002's pair |
| `LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait` | armed, 43=Y below NextNumIn: reset, `fromAdmin` 0, no Reject | only its helper call changes; `fromAdmin` stays 0 (43=Y is outside E-1) |
| `LogoutWait105.GapDeadline_PeerLogoutAboveNextNumIn_EndsWaitAndResets` | armed, above NextNumIn: reset, `fromAdmin` 0 | unchanged and passing unmodified: OR-6's consistency control (a too-high Logout reaches no `fromAdmin`, R8) |
| `LogoutWait105.SendingTimeReject_PeerLogoutInSequence_EndsWait`, `LogoutWait105.OrigSendingTimeReject_PeerLogoutEndsWait`, `LogoutWait105.PeerLogoutPossDupY_AtNextNumIn_EndsWait` | armed, at NextNumIn: `fromAdmin` 1 | only their helper call changes |
| `LogoutWait105Direct.PeerLogoutMsgSeqNumZero_DuringWait_EndsWaitNoAdvance` (`tests/session/test_105_seams.cpp`) | armed, 34=0: the wait ends, NextNumIn kept, `fromAdmin` 0 | unchanged and passing unmodified: the control for FR-009's "not 0" term |
| `LogoutWait105Direct.PeerLogoutAtNextNumIn_CheckInboundRefuses_NotDelivered` (same file) | armed, at NextNumIn = `seqnum_max`: `check_inbound` refuses (overflow), not delivered | unchanged and passing unmodified (not a too-low refusal, so outside E-1) |
| `ResetOnLogout104.TooHighLogout_ResetAtAcknowledgement` (`session_104_tests`) | the 103 acknowledgement resets | unchanged: the shape OR-6's deadline route copies |
| `ResetOnLogout104.TooHighLogout_ClaimedByClose_NoReset` | a claimed too-high mark: no reset | unchanged and passing unmodified (plan U-4) |
| `Capi105Wait.PeersLogout_EndsTheWait_PeerReadsEofAtOnce` (`capi_recovery_liveness`) | a C session's armed route: EOF at once, no frame after the peer's Logout | unchanged and passing unmodified (C's `fromAdmin` is the default accept) |
| B-103-10's cells (`TooLowLogout103.*`, `TooLowLogoutLongCompIds103.B5_*`, `TooLowLogoutMark103.B7_*`, `PossDupToleranceTest.ArmB_TooLow_*`, `UnparseableFrameDisposition.TooLowHeartbeat_*`, `CapiC7Witness.Row6_*`, `CapiC7Witness.TooLowOrder*`) | each too-low frame read at plan time is not a Logout (an order, a Heartbeat, a Reject; B7's too-low frame is an order after a too-high Logout's mark) | unchanged; tasks confirm each frame's MsgType with the recipe |

**New cells, RED first against `b93b8a28`.** File `tests/session/test_107_too_low_peer_logout.cpp`, ctest `session_107_tests`;
names are proposals; the 105 Engine and direct rigs are reused.
- `TooLowPeerLogout107.KnobOn_ResetsAtTheReceipt` (Engine, both roles): one Logout with the too-low Text, EOF at once,
  store {1, 1} at EOF, `onLogout` once with the pre-reset numbers, the event once, `fromAdmin` once. RED: the store,
  `fromAdmin`, the event.
- `TooLowPeerLogout107.KnobOff_KeepsTheNumbers` (Engine, both roles): the same, with the store unchanged. RED: `fromAdmin`,
  the event.
- `TooLowPeerLogout107Direct.KnobOn_Resets` and `TooLowPeerLogout107Direct.KnobOff_KeepsTheNumbers` (direct Session, both
  roles).
- `TooLowPeerLogout107.Order_LogoutThenFromAdminThenOnLogoutThenReset`: inside `fromAdmin` the too-low Logout is on the
  wire and the state is Active; inside `onLogout` the store still holds the old numbers; at EOF they are reset.
- `TooLowPeerLogout107.SendFromFromAdmin_Refused`: `Session::send` called in `fromAdmin` returns
  `session_invalid_state_for_send`, and no application frame is on the wire (D2, reason 1).
- `TooLowPeerLogout107.FromAdminRejects_RejectAfterTheLogout_NoReset`: the Logout, then one Reject with RefSeqNum(45) M,
  then EOF; the store unchanged under the knob; NextNumIn unchanged.
- `TooLowPeerLogout107.FromAdminThrows_AppCallbackThrew_NoReset`: one Logout, no Reject, `app_callback_threw` (direct),
  Disconnected, no reset.
- `TooLowPeerLogout107.LateParseFailure_NoReset`: a too-low Logout that frames but fails the dictionary parse; the session
  closes; no reset (the rig of `UnparseableFrameDisposition.LateSite_Active_Logout_FromAdmin_Closes`).
- `TooLowPeerLogout107.ReplyEndings_*` (F-5, the helper shape of `ResetOnLogout104.ReplyEndings_*`): `ToAdminThrow` and
  `AssignFailure` no reset; `StoreFailure`, `WriteFailure` and `DoesNotFit` (long CompIDs, B5's fit helper) reset.
- `TooLowPeerLogout107.AwaitingResendBeforeTheDeadline_Resets` and `TooLowPeerLogout107.AtTheGapDeadline_DeadlineLogoutThenReset` (D5).
- `TooLowPeerLogout107.ArmedAndUnarmed_SameNumbers` (SC-002): both routes in one cell, the same store reading at EOF.
- `TooLowPeerLogout107.CloseDuringTheReceipt_WaitsForTheReset`: a `close()` begun while the receipt's reset unit is held in
  its store call returns after the unit, and the reset is made once (B-104-2's wait, with the 104 rig's hold).
- `TooLowPeerLogout107.Toml_ResetOnLogout_Resets`: a session loaded from TOML with `reset_on_logout = true` resets (D6's TOML
  reach).
- Ruling R5's routes (D5):
  - `TooLowPeerLogout107.AboveAtTheGapDeadline_KnobOff_NumbersKept_EventOnce` (Engine, both roles): the deadline's Logout,
    the event once, `fromAdmin` 0, the store unchanged. RED: the event.
  - `TooLowPeerLogout107Direct.AboveAtTheGapDeadline_Resets`: the re-pinned Above cell's reading on a direct Session.
  - `TooLowPeerLogout107.AboveAtTheGapDeadline_OnLogoutBeforeReset`: inside `onLogout` the store holds the old numbers.
  - `TooLowPeerLogout107.Armed_TooLow_FromAdminAfterOwnLogout`: inside `fromAdmin` fixpp's own Logout is on the wire, no
    reply follows, and the store holds the old numbers; `onLogout` after it; reset at EOF.
  - `TooLowPeerLogout107.Armed_TooLow_FromAdminRejects_NoReset` with its control
    `TooLowPeerLogout107.ArmedAtNextNumIn_FromAdminRejects_Control` (the armed in-sequence route, which no cell pins
    today): the same Reject disposition on both, no reset, the session ends (plan U-6).
  - `TooLowPeerLogout107.Armed_TooLow_FromAdminThrows_AppCallbackThrew_NoReset` (direct) and
    `TooLowPeerLogout107.Armed_TooLow_LateParseFailure_NoReset`.
  - `TooLowPeerLogout107.Armed_SequenceValidationOff_NoFromAdmin_Control`: the armed branch with validation off keeps
    today's reading (FR-006).
  - `ArmedAndUnarmed_SameNumbers` (above) also reads the same `fromAdmin` count on both routes (SC-002).

**Controls that must pass unmodified (FR-006, SC-004):** the PossDup Logout cells (`LogoutWait105.PeerPossDupLogout*`,
`LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait`); the knob-off arm's admin delivery (re-derive its cell with
quickstart §1's recipe; if none pins a too-low Logout there, a new control cell
`TooLowPeerLogout107.SequenceValidationOff_FromAdminStaysActive`); the armed route above
NextNumIn and with 43=Y (`LogoutWait105.GapDeadline_PeerLogoutAboveNextNumIn_EndsWaitAndResets`,
`LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait`); LogoutSent and LogonSent
(`ResetOnLogout104.Answered_ResetAtReceipt`, `ResetOnLogout104.LogonSentLogout_*`); the PossDup deadline cells; the 103 too-high Logout cells (`TooHighLogout103.*`, `ResetOnLogout104.TooHighLogout_*`,
`Crossing103.*`);
and `LogonTooLow104.ResetOnLogout_NoResetForTooLowLogout` (a too-low Logon, in a Logon arm).

**C ABI.** No RED cell is possible (D6). `Capi105Wait.PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce` passing
unmodified is the C route's evidence for SC-003.

**Mutants:** quickstart §4; each new mechanism is deleted or moved, and a named cell goes RED.

## Supersession (each named in the code comment that changes it)

- 105 T143b's "NextNumIn is not advanced, fromAdmin is not called and no receipt reset is made" (the banner of the T143b
  cells and Arm B's comment): superseded by 107 D2 to D4; the new comment names "107 (B126, fixpp#719)".
- 103 research D9's "Arm B ... ends the session" for a Logout: replaced by D4's route.
- B-103-10's "no `fromAdmin` ... and no event", for the peer's own Logout (D7).
- `on_inbound_ending_response_`'s comment "Off NextNumIn, acknowledge_peer_logout_'s shape, with no number consumed, no
  persist and no fromAdmin": superseded for E-1's frame by 107 D5 (OR-7, ruling R5); the new comment names "107 (B126,
  fixpp#719), ruling R5".
- `resend_gap_deadline_`'s comment ("through send_ending_logout_ ... unless the frame at the deadline is itself the
  peer's Logout (T143c)"): a peer Logout without 43=Y at the deadline leaves `send_ending_logout_` for the receipt sub-arm
  (D5, OR-6 and D4); the comment names the sub-arm.
- 105 T042's banner "fromAdmin called for the peer's Logout only at NextNumIn" (in
  `tests/session/test_105_logout_wait.cpp`): rewritten with the re-pinned cells (D8).

## Risks

- **R1. The receipt and `close()`.** A receipt opened without its owner at entry trips `enter_receipt_reset_point_`'s
  Debug assertion or lets `close()` race the reset. Bound by D4 step 1 and the `CloseDuringTheReceipt_*` cell with its
  mutant.
- **R2. `send_ending_logout_`'s Disconnected.** Reusing it unchanged puts `onLogout` before `fromAdmin` (F-1). Bound by the
  `Order_*` cell.
- **R3. Over-reach to the frozen routes.** Bound by D1's predicate and the FR-006 controls.
- **R4. The deadline's Text.** The deadline's Logout keeps its Text(58); bound by the re-pinned deadline cell.
- **R5. The `fromAdmin` predicate on several sites** (risk, not ruling R5). Arm B, the deadline site and the armed branch
  each test E-1's terms; a site that tests fewer (no 43=Y term, a too-high frame admitted, or a MsgSeqNum(34) of 0 read as
  below NextNumIn) gives `fromAdmin` to a frame that ruling R5 and 103's Risk R8 exclude. Bound by one predicate shared by
  those sites and quickstart §4's M12, M14 and M17.
- **R6. A reset on a frame FR-006 freezes** (risk, not ruling R6). Routing every 35=5 frame at the deadline site to the
  sub-arm would also reset the PossDup Logout there. Bound by D1's 43=Y term and the unchanged PossDup deadline cell.
