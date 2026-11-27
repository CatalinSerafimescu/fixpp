# Research: 107 — A peer's Logout below NextNumIn: the reset and the callback

**Base**: `origin/main` `b93b8a28`, where every reading below was made; the branch adds spec commits only. Readings name
symbols, not lines: re-derive each with `codegraph_explore` (`projectPath` = this tree) or `git grep -n '<symbol>'`.
The spec's Clarifications bind every decision here. Decisions are D1 to D8. Points the documents and the engines leave
open are recorded as **orchestrator-ruling candidates** OR-1 to OR-7: the orchestrator confirms or overturns each; none
is an owner ruling.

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
  EOF and `from_admin_logouts` 0 off NextNumIn).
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

## D1 — Which frames take the new route (FR-001, FR-006)

**Decision.** The route is taken by a frame that is all of: MsgType(35) 5; refused by `check_inbound` as too low
(`chk_error == session_seqnum_too_low`); PossDupFlag(43) not `Y`; `validate_sequence_numbers` on; and reaching
`on_inbound_active_out_of_sequence_` at either of the two places there that write a Logout for it: the gap deadline at
its head (D5) and Arm B. Nothing else changes route:
- a PossDup Logout (43=Y): the PossDup stage, unchanged (FR-006);
- `validate_sequence_numbers` off: the knob-off arm, which already calls `fromAdmin` for an admin frame and stays Active
  (FR-006; re-derive in that arm's `is_admin_msgtype` dispatch);
- a Logout the validate gate refuses (`on_inbound_active_validate_failed_`): a Reject and Active, as B-103-10's "Not
  covered" states;
- an ending wait armed: `on_inbound_ending_response_`, unchanged (FR-006, F-4);
- LogoutSent (`on_inbound_logout_sent_`) and LogonSent (B-104-1's LogonSent point): unchanged;
- a too-high Logout: 103's mark or, at the deadline, the deadline's Logout, unchanged (OR-6);
- a SendingTime or CompID failure: those guards run before `check_inbound` and keep their disposition, as in QuickFIX,
  whose `verify` returns before `fromCallback` there (no `fromAdmin`, no reset).
- While AwaitingResend with the deadline not reached, the frame reaches Arm B as in Active (spec edge case): the same
  route.

**Rationale.** Spec FR-001's predicate and FR-006's list of routes that keep today's behaviour. Keying the change on
`kind == ending_kind::reply` inside `send_ending_logout_` instead would also reset after the OrigSendingTime Reject's
Logout and after the too-high and PossDup Logouts at the deadline (F-6), which FR-006 freezes and where QuickFIX calls no
`fromAdmin` for the first.

**Alternatives.** The class-wide key (every peer Logout that draws a reply-kind ending): rejected for that over-reach. A
predicate in `resend_gap_deadline_` alone: misses Arm B.

## D2 — `fromAdmin` runs after the too-low Logout is written (FR-004; brief point b)

**Decision (OR-1).** The order is the in-sequence path's (F-3): the too-low Logout first, then the event, then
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

**Alternatives.** QuickFIX's order: rejected for the two downsides above; it stays the open alternative in the plan's
"Unsettled" list, since the choice is real. `fromAdmin` first with sends deferred while it runs: a new mechanism for one
route; not taken.

## D3 — A rejecting or throwing `fromAdmin` (FR-004; brief point a)

**Decision (OR-2).**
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

**Decision (OR-3).** The route is a receipt arm in B-104-1's sense:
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

**Decision (OR-4).** While a resend is outstanding:
- **Before the deadline** the frame reaches Arm B: D4's route with the too-low Text.
- **At or past the deadline** the head of `on_inbound_active_out_of_sequence_` writes the deadline's Logout (its Text(58)
  and no Reject, unchanged, B-537-2), and D4's steps 1 and 3 to 8 apply to it as to the too-low Logout: the same
  receipt, event, `fromAdmin`, Disconnected and reset point. Which Logout is written depends on the deadline; nothing
  else does.
- **The deadline's other callers** (the PossDup stage-1 arms, the validate gate's Reject site) see frames D1 excludes
  (43=Y, or refused by the validate gate), so they are unchanged.

**Rationale.** Spec edge case: "The reset under the knob and the `fromAdmin` delivery must follow the same rule as Story
1 whichever Logout is written." QuickFIX has no gap deadline; its `nextLogout` resets whatever the number.

**The class member left out (OR-6).** A **too-high** peer Logout at the deadline gets the deadline's Logout, no
`fromAdmin` and no reset (`LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` pins it with
`reset_on_logout` set). The three engines would reset it (no sequence check on a Logout), and fixpp's armed-wait route
resets a Logout at any number. It is outside the spec's predicate (a Logout *below* NextNumIn), and B-104-1 lists "a
too-high Logout left unacknowledged" among the no-reset endings. Candidate: keep it, disclose it as a limitation, and file
a follow-up issue. The PossDup Logout at the deadline stays by FR-006.

**The armed-wait route's `fromAdmin` (OR-7).** With fixpp's own ending wait armed, a peer Logout off NextNumIn ends the
wait in `on_inbound_ending_response_` and resets under the knob, but calls no `fromAdmin` (F-4). After 107 the same
too-low Logout therefore reaches `fromAdmin` when no wait is armed and does not when one is. SC-002 asks for parity of the
stored numbers only, which holds; FR-006 freezes the armed route. QuickFIX C++ and QuickFIX/J call `fromAdmin` there too: their
`nextLogout` goes through `verify` whether or not their own Logout was sent (QuickFIX/Go's logout state was not read for
this plan). Candidate: keep the armed route as it is (FR-006), disclose the
difference as a limitation, and file a follow-up issue that brings `fromAdmin` to the armed route.

## D6 — Surfaces (brief point e)

**Decision (OR-5).**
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
  check, and a difference there turns OR-5 into a 1.20 BREAKING entry for this edge.
- **C++ API and ABI:** no public signature or type changes; one private member function in `Session` (no layout change).
  `Application::fromAdmin`'s contract comment already covers "inbound admin message (MsgType 0/1/2/3/4/5)".
- **TOML:** no new key; `reset_on_logout` already loads, so a TOML-configured session reaches the reset.
- **Python:** unaffected (it wraps the C ABI).

**Spec consequence.** SC-001 lists "C ABI" among the routes that reset, and the spec's Assumptions say `reset_on_logout`
"already exists on every surface". Both are false for C and Python (F-7). The C route can only witness SC-003 (the wire
unchanged), with the existing cell passing unmodified (D8).

**Alternatives.** A 1.20 bump by precedent: rejected; a version entry with no C-observable change misleads a consumer that
reads the history. Adding `fixpp_session_config_set_reset_on_logout` so C reaches the reset: a new symbol, outside the
spec's scope ("no new function or field").

## D7 — B&L delta (the LIVE `spec/behaviors-and-limitations.md`; brief point g)

Wording direction; conditions, not counts; no line numbers. Each amended row carries an "*(Amended …, 107:)*" marker
naming what it said, as 103 to 106 do.
- **B-104-1.** Add the too-low peer Logout to the reset-point list: "a Logout below NextNumIn without PossDupFlag(43)=Y,
  after Active, after the too-low Logout, or after the gap deadline's Logout when that frame meets the deadline". Add its
  early endings to the no-reset list in the row's own terms (a `fromAdmin` throw or reject, a late parse failure, a
  too-low Logout whose `toAdmin` throws or whose number cannot be assigned). State that this route emits the event too.
- **B-103-10.** "there is no `fromAdmin`, no `fromApp` and no event" gains the exception: when the frame is the peer's own
  Logout, `fromAdmin` is called after the Logout's write, the sequence-reset event is emitted, and under
  `reset_on_logout` the numbers reset (B-104-1); a rejecting `fromAdmin` draws a Reject and no reset. Its T143b amendment
  (no wait) stays.
- **B-105-2.** Its exception sentence states the no-wait rule and does not state "no reset". Disposition: no change,
  re-read at implementation (FR-007's "if they state 'no reset'").
- **105's "Departures from QuickFIX" row** "The peer's own Logout below NextNumIn, after Active": the reply's departure
  cites FIX-SL §4.8.1 and Test Case 2(c) as its reason; "no reset" is struck (fixpp now resets under the knob, as the
  engines do); the row gains "`fromAdmin` after the Logout's write, where the engines call it before their reply";
  NextNumIn stays "not advanced".
- **A new 107 section** with one behaviour row (B-107-1: the route of D1 to D5) and its Departures table (contract C-7):
  the reply (FIX-SL §4.8.1), `fromAdmin` after the write (D2), a rejecting `fromAdmin` ends the session (D3), NextNumIn
  (the engines differ among themselves), no SessionStatus(1409) (FR-005, fixpp#734).
- **Limitations, new, conditions only:** the armed-wait route still calls no `fromAdmin` for a Logout off NextNumIn
  (OR-7), and a too-high Logout at the gap deadline does not reset (OR-6), each naming its follow-up issue once filed.
- **Closing issue:** fixpp#719.

## D8 — Test design (FR-001 to FR-007, SC-001 to SC-004; brief point f)

**Cells that pin today's behaviour.** An inventory to re-derive at tasks time with quickstart §1's recipe; at least these:

| Cell (ctest) | Today | After 107 |
|---|---|---|
| `LogoutWait105.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitEofAtOnce` (`session_105_tests`, both roles; WaitCell sets `reset_on_logout`) | store {3, 3} at EOF; `from_admin_logouts` 0 | store {1, 1} at EOF; `from_admin_logouts` 1; reply, Text, EOF at once, NextNumIn 3 and one `onLogout` unchanged; the T143b banner comment rewritten |
| `LogoutWait105Direct.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitClosedAtOnce` | `from_admin_logouts` 0 | 1; a reset assertion only if `DirectRig` sets the knob (re-derive), else the new direct cells carry it |
| `LogoutWait105.PeerLogoutBelowNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` | shares `expect_gap_deadline_logout_no_wait`: no reset, `fromAdmin` 0 | its own expectation: the deadline's Logout and Text unchanged, store {1, 1}, `fromAdmin` 1. The helper keeps the no-reset expectation for the Above and PossDup cells (OR-6, FR-006) |
| `Capi105Wait.PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce` (`capi_recovery_liveness`) | one too-low Logout, EOF at once, not established | unchanged and passing unmodified: SC-003's C witness (D6) |
| `ThornyRecoveryFixture.Qfj750_LogoutTooLowSeqnumStillDisconnects` (`interop_thorny_recovery_us2_tests`) | Disconnected | unchanged and passing unmodified (it asserts Disconnected only); its header comment is re-read for a "no reset" or "no callback" claim |
| `LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets` | armed: reset, `fromAdmin` 0 | unchanged (FR-006); the armed half of SC-002's pair |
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

**Controls that must pass unmodified (FR-006, SC-004):** the PossDup Logout cells (`LogoutWait105.PeerPossDupLogout*`,
`LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait`); the knob-off arm's admin delivery (re-derive its cell with
quickstart §1's recipe; if none pins a too-low Logout there, a new control cell
`TooLowPeerLogout107.SequenceValidationOff_FromAdminStaysActive`); the armed route
(`LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets`); LogoutSent and LogonSent
(`ResetOnLogout104.Answered_ResetAtReceipt`, `ResetOnLogout104.LogonSentLogout_*`); the too-high and PossDup deadline cells;
and `LogonTooLow104.ResetOnLogout_NoResetForTooLowLogout` (a too-low Logon, in a Logon arm).

**C ABI.** No RED cell is possible (D6). `Capi105Wait.PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce` passing
unmodified is the C route's evidence for SC-003.

**Mutants:** quickstart §4; each new mechanism is deleted or moved, and a named cell goes RED.

## Supersession (each named in the code comment that changes it)

- 105 T143b's "NextNumIn is not advanced, fromAdmin is not called and no receipt reset is made" (the banner of the T143b
  cells and Arm B's comment): superseded by 107 D2 to D4; the new comment names "107 (B126, fixpp#719)".
- 103 research D9's "Arm B ... ends the session" for a Logout: replaced by D4's route.
- B-103-10's "no `fromAdmin` ... and no event", for the peer's own Logout (D7).

## Risks

- **R1. The receipt and `close()`.** A receipt opened without its owner at entry trips `enter_receipt_reset_point_`'s
  Debug assertion or lets `close()` race the reset. Bound by D4 step 1 and the `CloseDuringTheReceipt_*` cell with its
  mutant.
- **R2. `send_ending_logout_`'s Disconnected.** Reusing it unchanged puts `onLogout` before `fromAdmin` (F-1). Bound by the
  `Order_*` cell.
- **R3. Over-reach to the frozen routes.** Bound by D1's predicate and the FR-006 controls.
- **R4. The deadline's Text.** The deadline's Logout keeps its Text(58); bound by the re-pinned deadline cell.
