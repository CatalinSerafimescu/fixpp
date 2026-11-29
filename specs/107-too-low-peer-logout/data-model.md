# Data model: 107 — A peer's Logout below NextNumIn: the reset and the callback

No new public type, public field, configuration key, or error code. Two private session fields are added: the mark veto and owed claim reset. The entities are states and orders of members. Each is
re-derived from symbols at `b93b8a28` (research.md, "Findings"); no line numbers.

## E-1. The too-low peer Logout (research decision D1)

The predicate, read on the frame and the session in `on_inbound_active_out_of_sequence_`:

| Term | Source |
|---|---|
| MsgType(35) is 5 | `hdr.msg_type`, the frame's first 35 (the response test's reading, 105 T143c) |
| refused as too low | `chk_error == fixpp::core::error::session_seqnum_too_low` from `check_inbound` |
| PossDupFlag(43) is not `Y` | `hdr.poss_dup_flag` |
| sequence validation on | `cfg_.validate_sequence_numbers` |
| no ending wait armed | implied: an armed wait routes a 35=5 frame to `on_inbound_ending_response_` before `check_inbound` |

It is tested at both places in that function that write a Logout for the frame: the gap deadline at its head (E-4) and
Arm B. On the armed route (E-7) the same terms are tested without the last one. *(Amended by ruling R7:)* every other route of a
Logout is a row of research's closed enumeration, with the frame-class rule of E-8.

## E-1b. The too-high peer Logout at the gap deadline (ruling R5, OR-6; research decision D5)

MsgType(35) 5; refused by `check_inbound` as too high (`session_seqnum_too_high`); PossDupFlag(43) not `Y`; sequence
validation on; meeting the deadline at the head of `on_inbound_active_out_of_sequence_` (E-4). It takes E-3 with the
deadline's Logout; *(amended by ruling R7, which lifts 103 Risk R8:)* with step 4, `fromAdmin`, *(ruling R19)* except while a too-high mark
is pending (E-3 step 4; E-13's sub-arm row). Before the deadline it keeps 103's mark or immediate
acknowledgement, unchanged.

## E-2. The receipt (research decision D4 step 1; F-2)

The existing receipt marker `logout_seen_` (`receipt_marker::none`, `pending`, `reached`), written by
`pending_receipt_owner` (sets `pending` under `reset_on_logout` at construction; `release_pending_receipt_()` at
destruction) and by `enter_receipt_reset_point_` (`pending` → `reached`). The route constructs one owner at its entry,
after the ending-in-progress test, as `on_inbound_active_logout_` and `on_inbound_ending_response_` do. *(Step 9
audit; accepted by ruling R14 for Gate A:)* the same holds for every reset point 107 adds in an inbound pump frame: the sub-arm (Arm B, the deadline
site, the knob-off and PossDup arms), Arm D's ending (research row D4; tasks T093) and `send_ending_logout_`'s owed
reset (E-13) each open the receipt with a `pending_receipt_owner` at their entry, so `close()` waits for them
(B-104-2) and `enter_receipt_reset_point_`'s Debug assertion holds. `close(graceful)` runs its owed reset with no
marker (E-13).

| Marker | When, on this route | Reader |
|---|---|---|
| `none` | knob off, or before the route's entry | `close()` does not wait |
| `pending` | knob on, from the entry to the reset point or the route's exit | `close()` waits for it (B-104-2) |
| `reached` | the reset point entered | `wire_closed_by_reset_`'s rule: nothing more is transmitted on the connection (104 RR-6) |

## E-3. The steps and their order (research decisions D2 to D4)

The route's steps, each with what ends it early. "Return" is the arm's return; the connection closes at the frame's
exit in every case (105, `release_connection_end_`).

| # | Step | On its failure or refusal |
|---|---|---|
| 0 | ending in progress (W-8) | absorbed, as today: nothing written, no receipt, no callback |
| 1 | receipt owner constructed; the pending too-high mark claimed (`claim_peer_logout_none_`), *(ruling R19)* its veto read (E-13's sub-arm row); no owed reset is set; *(ruling R26)* a vetoed claim records `reject` in E-13's field | — |
| 2 | the Logout through `inbound_logout_leaf_`, kind `ending_kind::reply`: the too-low Text, or the deadline's (E-4), or *(ruling R9)* the plain reply for E-12's frame; the leaf writes in Active only (row F1). *(Ruling R19:)* after the leaf returns, a vetoed claimed mark's Reject, `inbound_reject_best_effort_leaf_` with RefSeqNum(45) = S, *(rulings R26, R27)* written only when E-13's field holds an actionable `reject`, that is, only once the leaf assigned this Logout's number | `toAdmin` throws: Disconnected, return `app_callback_threw`, no reset. The number cannot be assigned: Disconnected, return the error, no reset. Does not fit, store failure, write failure: no frame or a frame not sent; go on. *(Ruling R27.)* On every exit before the leaf's assignment point the claimed mark's `reject` is not actionable: no Reject for the mark |
| 3 | `session_event_sequence_numbers_reset{by_peer_request = false}`, in Active, with or without the knob | — |
| 4 | `fromAdmin` through `parse_and_dispatch_`, when an Application is installed and the frame's class gets it (E-8; since ruling R7 E-1b's frame too), *(ruling R19)* and not for a too-high frame while a too-high mark is pending (row D8b with a mark: row D12's rule) | late parse failure: release the receipt, `close_on_late_parse_failure_`, no reset. Throw: Disconnected, return `app_callback_threw`, no reset. Reject: mark rejected, `inbound_reject_best_effort_leaf_` (RefSeqNum(45) = the frame's 34) unless E-11 applies (no Reject), go on |
| 5 | no inbound persist (NextNumIn not advanced) | — |
| 6 | `record_disconnected_unless_already_()`: `onLogout` once, pre-reset numbers | — |
| 7 | unless rejected, or *(ruling R19)* the claimed mark vetoed, under the knob: cancellation state reset, `enter_receipt_reset_point_`, `run_receipt_reset_unit_`, cancellation state restored (tasks T033's statement macro) | the unit's failure is logged, not retried (104 RT-4) |
| 8 | return success | — |

"`fromAdmin` runs after the Logout is written" (ruling R1) means after step 2's leaf has returned, whatever its
outcome (written, not fitting, a store or write failure), and on the routes where the leaf writes none because fixpp's
own Logout is in flight (research rows D14 (i, ii), D15, E1 and E2-upper in flight) after that leaf's return too. A late
parse failure at step 4 is a terminal `close()` (092 contract C-6), not the route's Disconnected: `onLogout` fires at
that close's Active→!Active edge on the Active routes, has already fired in LogoutSent (E-9) and does not fire in
LogonSent; the event of step 3 has been emitted and stands.

**Invariants.**
- INV-107-1: `onLogout` follows `fromAdmin` and precedes the reset (steps 4, 6, 7), on every route that leaves Active
  at the frame's ending. On the 103 mark route `fromAdmin` runs at receipt and `onLogout` at the acknowledgement's or
  the claim's Disconnected, so other frames can be processed between them (E-10). In LogoutSent `onLogout` fired at
  fixpp's own Active→LogoutSent edge, before the peer's Logout arrived, so it precedes `fromAdmin` there (E-9); in
  LogonSent it does not fire.
- INV-107-2: the too-low Logout's owner is set before `fromAdmin` runs, so a send from `fromAdmin` is refused (B-103-14).
  *(Ruling R7:)* on every route where fixpp writes a Logout for the frame, except the 103 mark route (E-10).
  *(Ruling R9, U-7:)* there `fromAdmin` runs at receipt, after the mark is set, so B-103-7's refusal of a send while the
  mark is pending holds instead. In LogoutSent and LogonSent, where neither is set, the state refuses the send
  (`Session::send` refuses outside Active with `session_invalid_state_for_send`); so on every route a send from
  `fromAdmin` is refused.
- INV-107-3: NextNumIn is never advanced on the route; the only number change is the reset unit's.
- INV-107-4: at most one Logout is written for the frame (the leaf's owner test), and at most one Reject (step 4).
  *(Ruling R16:)* at most one Reject per MsgSeqNum across the mark's veto and a later delivery of the same number
  (row D11e, E-13).
- INV-107-5 *(stated per ruling R17)*: with no `close()` or `Engine::stop()` begun, the peer reads EOF only after step 7
  has run or been skipped (the close is released at the frame's exit). A `close()` begun while the frame's receipt is
  `pending` closes the transport before it waits for the liveness loop, the bound and 104's reset wait, so the peer may
  read EOF before the reset completes; `close()` returns only after it (B-104-2's semantics, unchanged by 107).
- INV-107-6 *(rewritten by ruling R7)*: on every route of research's closed enumeration that ends on the received
  Logout, `fromAdmin` is called exactly when E-8's frame-class table says so, whatever the route; in particular never
  for a PossDup Logout below NextNumIn, one stage 1 refuses (on a route that runs stage 1, as E-8 defines the class),
  or one whose MsgSeqNum(34) is missing, unparseable or 0. *(Ruling R13:)* LogoutSent and LogonSent included (E-9);
  there is no exception to this invariant. Neither runs stage 1, so there a 43=Y Logout at or above NextNumIn is E-8's
  first row whatever its OrigSendingTime(122): `fromAdmin` once (ruling R15(1)).
- INV-107-8 (ruling R7): the reset is made exactly when E-8's table says so and `fromAdmin` neither rejected nor threw.
- INV-107-9 (ruling R8): no Reject is written after a Logout of fixpp's own that is not a response (E-11).
- INV-107-7: the armed branch (E-7) writes no Logout; fixpp's own Logout was written before the wait was armed.

## E-4. The gap deadline on this route (research decision D5)

At the head of `on_inbound_active_out_of_sequence_` the deadline (`resend_gap_deadline_`'s conditions 1 to 3: the frame
does not advance NextNumIn, a resend is outstanding, the clock is at or past the deadline; no wait armed) decides which
Logout step 2 writes: past it, the deadline's Logout with Text(58) "ResendRequest unanswered, expecting MsgSeqNum " and
NextNumIn; before it, the too-low Logout at Arm B. Steps 0, 1 and 3 to 8 are the same. *(Amended by ruling R7:)* a PossDup Logout
meeting the deadline takes E-3 too, without step 4 (E-8: the reset, no `fromAdmin`); E-1b's frame takes E-3 with step 4
(FR-008, as amended).

## E-5. Configuration

| Knob | Surface | Effect here |
|---|---|---|
| `reset_on_logout` | C++ `SessionConfig`, TOML (no C setter, research F-7) | step 7 runs |
| `validate_sequence_numbers` | C++, TOML (no C setter) | off, no wait armed: *(ruling R9, U-11)* a Logout without 43=Y takes E-3 with the plain reply (E-12); *(ruling R10, U-14)* a PossDup one that stage 1 passed takes E-12 above NextNumIn and stays ignored below it; *(ruling R11)* one that stage 1 refuses keeps stage 1's disposition (research rows D4 and D7); off, wait armed: E-7 with `fromAdmin` (ruling R7) |
| `logout_disconnect_timeout_ms` | C++, TOML, C | limits step 2's write (105 D-e); no wait follows (kind reply) |

## E-6. Surfaces (research decision D6)

| Surface | Change |
|---|---|
| C ABI | none in symbols; the version stays 1.19 or becomes 1.20 BREAKING-behaviour by ruling R4's two branches (tasks T146; contract C-5.1) |
| C++ public API, layout | no public change; *(ruling R9)* `Session`'s layout changes: the too-high mark gains the veto and `Session` the owed claim reset, *(ruling R26)* one field that holds an owed reset or an owed Reject (E-10, E-13), with the private member functions of research decision D11 |
| TOML | none |
| Python | none |
| Log records | none new; the reset unit's existing failure records |

## E-7. The armed route's off-NextNumIn branch (ruling R5, OR-7; research decision D5)

`on_inbound_ending_response_`, reached when fixpp's own ending wait armed after Active is open and a 35=5 frame passes the
identity checks; at NextNumIn it hands off to `on_inbound_active_logout_` (unchanged). Off NextNumIn:

| # | Step | On its failure or refusal |
|---|---|---|
| 1 | receipt owner constructed (today's) | — |
| 2 | the wait resolved (`resolve_ending_wait_`, today's) | — |
| 3 | the event, with or without the knob (today's) | — |
| 4 | **new:** `fromAdmin` through `parse_and_dispatch_`, for a frame whose MsgSeqNum(34) parses and is not 0, at any number off NextNumIn, validation on or off, except a PossDup one below NextNumIn (ruling R7; E-8) | late parse failure: release the receipt, `close_on_late_parse_failure_`, no reset. Throw: Disconnected, return `app_callback_threw`, no reset. Reject: mark rejected, **no Reject** (ruling R8, E-11; `on_inbound_active_logout_`'s armed in-sequence route alike), go on |
| 5 | no persist, NextNumIn not advanced (today's) | — |
| 6 | Disconnected (today's) | — |
| 7 | unless rejected, under the knob: the reset point (today's) | the unit's failure is logged, not retried |

*(Amended by ruling R7:)* a PossDup frame below NextNumIn skips step 4 and keeps step 7. A frame whose MsgSeqNum(34) is
missing, unparseable or 0 (which reaches this branch, since the response test runs ahead of `on_inbound_active_`'s
MsgSeqNum-0 ending, and `parse_seqnum` reads it as 0) skips steps 3, 4 and 7: the wait ends, Disconnected, no event,
no `fromAdmin`, no reset (research decision D9 P-1).

## E-8. The frame classes of the class (ruling R7; research decision D9)

Which frames get the reset and `fromAdmin` on a route that ends on them. Keyed on the frame, never on the route, so a
route reads its row here; research's closed enumeration names the routes of each class.

| Frame class | Reset (under the knob, after Disconnected) | `fromAdmin` |
|---|---|---|
| a readable Logout, identity admitted, MsgSeqNum(34) valid, not PossDup below NextNumIn, not refused by stage 1 | yes, unless `fromAdmin` rejected or threw | yes, once |
| PossDupFlag(43)=Y below NextNumIn (any 122 on the armed route and, by ruling R13, in LogoutSent and LogonSent; a valid 122 at the deadline) | yes | no |
| PossDupFlag(43)=Y refused by stage 1, on a route that runs stage 1 (rows D4 and D8c, and ruling R11's validation-off half of D4): an event of stage 1 (OrigSendingTime(122) missing, unparseable or later than SendingTime(52)), not a reading of the frame's 122 | yes | no |
| MsgSeqNum(34) missing, unparseable or 0 | no | no |
| an identity the session refuses; an unreadable frame; an acceptor's first frame | no | no |

"Readable" in the first row means none of the unreadable class's faults: no header fault, no late parse failure of the
frame, no internal refusal of its number (research decision D9). The classes are exclusive and cover every 35=5 frame
on a route that ends on it. A frame that fits two takes the class the dispatch order of research's enumeration reaches
first: an identity refusal or an unreadable header precedes the rest; MsgSeqNum(34) missing, unparseable or 0 precedes
both PossDup classes (the MsgSeqNum-0 ending and the armed route's response test run before stage 1, rows D3 and C6);
and where stage 1 runs on the route (rows D4 and D8c) its refusal precedes "43=Y below NextNumIn", while the armed
route (row C5) and the deadline's valid-122 frame (row D8d) are "43=Y below NextNumIn". *(Ruling R13:)* in LogoutSent
and LogonSent the order is LogonSent's mTLS gate and the unreadable header first, then MsgSeqNum(34) missing,
unparseable or 0, then "43=Y below NextNumIn" (E-9 step 2a). Neither arm runs stage 1 or reads OrigSendingTime(122)
(104 DQ-14), so the stage-1-refused class does not arise there, and a 43=Y Logout at or above NextNumIn takes the first
row whatever its 122; on an Active route where stage 1 runs the same bytes can be stage-1-refused (no `fromAdmin`).
That asymmetry follows from R13's two fields; ruling R15(1) accepts it, and T156 discloses it in B&L (B-107-1).

## E-9. LogoutSent and LogonSent (rulings R7, R13; research decision D9, rows A2, A3, A7)

| # | LogoutSent (`on_inbound_logout_sent_`) | LogonSent, arm S (`on_inbound_logon_sent_`) |
|---|---|---|
| 1 | the receipt owner (today's) | the branch runs whatever `reset_on_logout` (today: only with it); the receipt owner |
| 2 | — | the mTLS gate (`logon_identity_admitted_`): refused → Disconnected, the gate's event, return (no `fromAdmin`, no reset) |
| 2a | **new (ruling R13):** the frame class (E-8) by MsgSeqNum(34) and PossDupFlag(43): 34 missing, unparseable or 0 → skip steps 3 and 5 (no `fromAdmin`, no reset); 43=Y below NextNumIn, any 122 → skip step 3 (no `fromAdmin`), keep step 5 | **new (ruling R13):** the same, after step 2 |
| 3 | **new:** `fromAdmin` through `parse_and_dispatch_`, with E-3 step 4's endings; a reject writes no Reject (E-11) | **new:** the same; a reject writes no Reject and makes no reset (plan U-9, ruling R9: the session never became Active); a throw: `app_callback_threw`, no reset |
| 4 | Disconnected (today's) | Disconnected (today's) |
| 5 | unless rejected, under the knob: the reset point (today's) | the same (today's, now skipped after a reject) |
| 6 | phase 1 woken (today's) | — |

Neither writes a Logout or emits the event. *(Ruling R13; superseding "neither reads MsgSeqNum(34)", 104 DQ-14:)*
what changes is that the reset and `fromAdmin` follow the frame class (step 2a): each arm reads MsgSeqNum(34) and
PossDupFlag(43) for those two observables only, as every route of the class does (FR-012, INV-107-6; ruling R9's P-1 and
P-2). What does not change is the ending: whatever its 34 and 43, the frame ends LogoutSent's wait (steps 4 and 6) and
LogonSent's arm (step 4) as 104 DQ-14's disposition gives it; NextNumIn is not advanced; no CompID, SendingTime or
OrigSendingTime check is added. Ruling R9's P-3 case does not arise here, since neither arm runs stage 1.

The callback order in LogoutSent: `toAdmin` for fixpp's own Logout, then `onLogout` at fixpp's Active→LogoutSent edge
(`run_logout_phase1` records LogoutSent after that Logout is sent, and `onLogout` fires on any Active→!Active edge),
then, when the peer's Logout arrives, `fromAdmin`, Disconnected and the reset. In LogonSent the session never logged on,
so Disconnected fires no `onLogout`. Phase 1 is woken on every ending of LogoutSent's arm, a reject, a throw and a late
parse failure included, and the frame classes of step 2a too, so `close()` does not wait out its grace once the peer's
Logout has arrived (step 9 audit; accepted by ruling R14 for Gate A).

## E-10. The too-high Logout and its mark (ruling R7; research decision D9, rows D9 to D11)

- Acknowledged at once (`acknowledge_peer_logout_`, frame in hand): the reply (none when a Logout is in flight), the
  event, **`fromAdmin`** with E-3 step 4's endings, Disconnected, the reset unless rejected or thrown.
- The 103 mark *(ruling R9, U-7; research decision D11)*: in `on_inbound_active_too_high_logout_`'s mark-setting branch only,
  the order is: the mark set; `fromAdmin`; the bound spawned; back in the caller, fixpp's ResendRequest (route (a)) or
  none (route (b)).

  | `fromAdmin` | The mark | Written | Later |
  |---|---|---|---|
  | accepts | pending, no veto | as today | the acknowledgement or claim resets under the knob; *(rulings R27, R28)* a claim only once its claiming Logout has its MsgSeqNum (E-13) |
  | rejects | pending, **veto** set | as today | no reset at the acknowledgement or claim; the best-effort Reject (RefSeqNum(45) = S) after the acknowledging or claiming Logout, by R2: the peer's Logout came first on every mark route (plan I-3, confirmed by ruling R10); *(rulings R27, R28)* after a claiming Logout only once it has its MsgSeqNum, and not once the transport is gone (E-13) |
  | throws | cleared before the spawn; no bound | nothing (no ResendRequest, no Logout) | Disconnected; `app_callback_threw` returned |
  | late parse failure | cleared | nothing | `close_on_late_parse_failure_` |

  A second too-high Logout while the mark is set reaches no `fromAdmin`, at the gap deadline too, where it takes row D8b's
  ending (ruling R19; E-13's sub-arm row). The bound's acknowledgement calls none (it has
  no frame); it reads the veto.
- Claimed by an ending of fixpp's (a later frame's `send_ending_logout_`, `close(graceful)`, the liveness give-up, the
  bound's refused claim): that ending's Disconnected, then under the knob, unless vetoed, the reset (E-13), *(rulings
  R27, R28)* only once the claiming Logout has its MsgSeqNum.
- *(Ruling R16, row D11e)* Claimed by the peer's resent Logout at NextNumIn (`on_inbound_active_logout_`'s claim): the
  claim reads the veto, so a vetoed mark gets no reset and the session ends; that Logout's own `fromAdmin` delivery
  stands; at most one Reject per MsgSeqNum (E-13).
- *(Ruling R19)* Claimed by the receipt sub-arm (E-3 step 1), one site for its four callers: Arm B (rows D5, F1), the gap
  deadline (D8a, D8b), the knob-off arm (E1) and the PossDup arm (E2-upper): the claim reads the veto, so a vetoed
  mark gets no reset at the sub-arm's reset point, its Reject after the sub-arm's Logout *(rulings R26, R27: once that
  Logout has its MsgSeqNum)*; the frame's own `fromAdmin`
  runs unless it is a too-high frame at the gap deadline (E-13).
- Ended by `close(terminal)`, `Engine::stop()` or the transport while pending: no reset, nothing owed (outside the class;
  `fromAdmin` ran at receipt).

## E-11. No Reject after fixpp's own Logout (ruling R8; research decision D10)

The predicate: fixpp is the logout initiator, its own Logout on the wire or being written when the peer's Logout
arrives: an ending wait armed after Active, LogoutSent, the liveness give-up's Logout in flight, `close(graceful)`'s
Logout in flight, or any other ending Logout of fixpp's in flight when a too-high Logout is acknowledged at once (row
D9). "Logout initiator" is the side whose Logout came first. On the 103 mark routes (rows D10, D11a to D11d) the mark is
set only while no Logout of fixpp's is in flight and no close or stop has begun, so the peer is the initiator and
fixpp's later acknowledging or claiming Logout, `close(graceful)`'s included, is the response (plan I-3, ruling R10).
FIX 4.4 Vol. 2's sentence (p. 25) binds only the initiator; when fixpp's Logout is the response, fixpp is the logout
acceptor, which it does not bind. Under it a rejecting
`fromAdmin` writes no Reject; the receipt is marked rejected (no reset) and the session ends. Otherwise (fixpp's Logout
is the response to the frame) the best-effort Reject after that Logout stays (ruling R2).

## E-12. The validation-off Logout (ruling R9, U-11; ruling R10, U-14; research decision D11)

The predicate: MsgType(35) 5; `check_inbound` refused it (off NextNumIn); PossDupFlag(43) not `Y`, or *(ruling
R10, U-14)* `Y` with the number above NextNumIn and stage 1 passed; `validate_sequence_numbers` off; no ending wait
armed. Read in the knob-off arm of `on_inbound_active_out_of_sequence_`, and for the 43=Y frame in the PossDup arm
that precedes it; each hands such a frame to E-3 instead of delivering or ignoring it and staying Active.

| E-3 step | For this frame |
|---|---|
| 0 | not applied: the knob-off arm has no W-8 absorption today; during the give-up's write the frame takes this route with the leaf writing none (as enumeration D14 (i), (ii)); *(ruling R39 (1))* pinned by `GiveUp107.ValidationOff_LogoutNotAbsorbed_FromAdminOnce_Resets` (`session_107_tests`, both roles; one arm per validation-off caller) |
| 1 | as E-3 |
| 2 | the plain reply Logout (no Text), kind reply; none written while fixpp's own Logout is in flight |
| 3 | the event, as E-3 |
| 4 | `fromAdmin`, as E-3; a reject draws the best-effort Reject after the reply, unless E-11 applies |
| 5 | no persist: NextNumIn not advanced (028 S4) |
| 6 to 8 | as E-3 |

A PossDup Logout below NextNumIn with validation off keeps the PossDup arm's ignore (E2-lower; FIX-SL §4.8.7). Stage 1
runs before both arms, so a 43=Y Logout it refuses never reaches E-12. *(Ruling R11, research's section "T135":)*
above NextNumIn, with OrigSendingTime(122) missing or unparseable it draws Reject(373=1) and the session stays Active
(research row D7, outside the class); with 122 later than SendingTime(52) it draws Reject(373=10), then the Logout,
then research row D4's handling (E-8's stage-1-refused class: the reset under the knob, no `fromAdmin`). Every other
frame keeps the knob-off arm's deliver-without-advance.

## E-13. The owed claim reset (ruling R9, plan U-8; research decision D11), by consumer (Gate A rounds 1 to 3; rulings R16, R17, R19, R20; Gate A loop instance 2, rulings R23 to R26; ruling R27, which keys the owed outcome on the claiming Logout's number assignment; ruling R28, which keys its consumption on the writer's resolution)

| Field | Where | Written by | Read by |
|---|---|---|---|
| the veto | the too-high mark (`Session::peer_logout_mark`, a struct nested in `Session` in `include/fixpp/session/session.hpp`, so `Session`'s size pins cover it) | the receipt's rejecting `fromAdmin` (E-10); cleared only by the setter's whole-struct assignment when the next mark is set (a claim, the transport reinstall and the exception exits write only the phase; ruling R20, tasks T112) | every consumer below that acknowledges or claims the mark where the veto can change an outcome (ruling R20); a `not read` row states why it cannot |
| the owed reset *(ruling R26: the owed claim field, `none`, `reset` or `reject`)* | `Session`, session strand only; the field takes the owed-reset flag's place, so it adds no member beyond the one this section adds | a claim that moved a pending mark (`claim_peer_logout_none_`'s report, ruling R20): `reset` when the mark is unvetoed and the knob is on, `reject` when it is vetoed (knob on or off), `none` when it is unvetoed and the knob is off. The setting claims: `send_ending_logout_`, `close(graceful)`, the liveness give-up, the bound's refused claim (for the Logout in flight), and, for `reject` only, the receipt sub-arm (its unvetoed claim records nothing: its reset point is its own, E-3 step 7) | the claiming or in-flight ending's consumer, after its Disconnected, which acts on it only when it is actionable; *(ruling R27)* it becomes actionable when the claiming Logout gets its MsgSeqNum at its writer's assignment point (below), and a consumer that finds it not actionable sets it to `none` with no reset and no Reject |

One row per consumer of the mark's veto or of the owed reset. The claim sites are re-derived with
`git grep -n claim_peer_logout_none_ -- src include` (tasks T016, T022); a site no row names is a missed consumer,
reported (research Risk R7). *(Ruling R19; Gate A round 2, root cause 2.)* Run on the base, the recipe cannot see a
claim site 107 adds, so the rows are derived from the design too: every step of research decisions D4, D5 and D11 and
of E-3 that claims the pending mark is a row (the receipt sub-arm's below). The recipe re-runs at the head after the
implementation phases (tasks T113a at `H5`, T145 at `H8`), every hit mapped to a row; a hit no row names stops the
phase. "Reject" is the vetoed mark's best-effort Reject, RefSeqNum(45) = S, the too-high Logout's
MsgSeqNum; at most one Reject is written per MsgSeqNum (ruling R16, INV-107-4). *(Ruling R20.)* A `not read` row is a
claim site at which the veto cannot change an outcome, and it says so in the words "the same outcome for a vetoed and
an unvetoed mark": no write, no Logout reset and no Reject. A `reset_on_disconnect` teardown reset reads no mark, so it runs alike for both
and is not a Logout reset. The census (tasks T113a, T145) refuses a `not read` row that lacks those words.
*(Ruling R20; tasks T112.)* A claim reads a veto only after moving a pending mark: `claim_peer_logout_none_` reports
the veto only when it moved one, because the veto outlives the phase (the veto's row above). So the in-sequence claim
of row D11e, like every claim below, reads a veto only after moving a pending mark. The census has a second recipe for
the mark's writes, `git grep -n -E 'peer_logout_\.[a-z_]+ *= |peer_logout_ *= ' -- src include` (tasks T113a, T145;
widened by ruling R22 so that it also sees a direct write to the veto member), every hit mapped to a row of this section. Its known positive is the setter's whole-struct assignment in
`on_inbound_active_too_high_logout_`, which maps to the veto's row of the field table: it is the only write that clears
the veto. A phase write maps to the consumer row of the site that makes it; a hit no row names stops the phase.
*(Ruling R27, superseding the exit-keyed rule of rulings R23 (1), R24 (1), R25 and R26.)* **The keying.** An
acknowledging claim records the owed outcome, and the record becomes actionable when the claiming Logout gets its
MsgSeqNum: at its writer's assignment point when the claim was recorded first, and at the claim itself when that Logout
already had its number. The claiming Logout is the one that acknowledges the claim: the claimer's own or, where the
claimer writes none because another Logout holds the owner (`logout_in_flight_`), that Logout *(confirmed by ruling R28 (4))* (row D11d's hand-off,
the D11b row's reading (ii), a give-up whose decision found the owner taken, a leaf that returns at its owner test).
How a claim learns that the Logout in flight already has its number is tasks T112's, inside this section's field (no
`Session` member beyond it), and tasks T022 checks it at every owner site; *(ruling R28 (1))* the reading is confirmed:
such a claim is actionable at once, and T022 still checks that it needs no `Session` member beyond this field. Only the claiming Logout's writer makes a record actionable: a later
assignment of another Logout never does, and no assignment restores a record a consumer has cleared.
**The assignment points.** Each writer of a claiming Logout has one: the success of its
`seqnum_mgr_.assign_outbound()` await for that Logout.
- `inbound_logout_leaf_`: that await, after `fire_to_admin_` and before `store_then_emit`. The leaf writes the
  claiming Logouts of rows D11a (`send_ending_logout_`, kind `reply` or `r2`) and D11c (the give-up's `r1`,
  whose owner `decide_give_up_` takes at the decision), the receipt sub-arm's (`reply`), and row D11d's Logout in
  flight when that Logout is a leaf's.
- `run_logout_phase1`: that await, after `fire_to_admin_` and before `store_then_emit`, for row D11b and for row
  D11d's Logout in flight when it is phase 1's. On the cut route Disconnected is recorded before the await and the
  Logout still gets its number, so the cut route is past the point.
- No other writer writes a claiming Logout. The other `build_logout(` sites (`refuse_logon_with_logout_`,
  `inbound_logon_sent_logout_leaf_` and the Logon arm's NextExpectedMsgSeqNum(789) ending) run outside Active, where
  no mark can be pending (the mark's only setter runs in Active). Re-derived with
  `git grep -n 'build_logout(' -- src/session`, and the owner sites with
  `git grep -n 'logout_in_flight_ = true' -- src/session` (tasks T022); each hit is mapped to a writer above or to that
  reason, and a hit that fits neither stops the phase.
**What follows.** A claiming Logout that got its number resets, or is followed by the vetoed mark's Reject, whatever
happens to it after: a store or write failure, an unanswered wait (`session_logout_timeout`) or the cut route (ruling
R27's precedents; E-3 step 2, C-2.1). The exception is a numbered Logout whose reset is not reached before
`close()`'s reset wait expires (B-104-2's bound, `logon_timeout_ms`). It reaches the claim class only through row
D11a's pump-frame consumer: a Logout held in its store call past that bound. Close's close-out then sets the receipt marker `reached`, so the tail's
`enter_receipt_reset_point_` runs no unit. This is B-104-1's disclosed "a receipt `close()` could not wait for"
(tasks T152, research decision D7). *(Gate A loop instance 3 round 1, N-4: a reading under ruling R27, which aligns
the bundle with B-104-2's shipped bound.)* One that never got its number resets nothing and draws no Reject: the `toAdmin`
throw, the failed assignment, the replay gate's refusal, the build failure and a timer that wins before the assignment and the writer never assigns
(ruling R27's precedents; FR-004, E-3 step 2, research F-5). Any other exit is placed by the same test: tasks T022 reads
each writer's `co_return`s at the head and records which side of the point each one is on. *(Ruling R27's departure
from ruling R25.)* The replay gate's refusal and phase 1's build failure now reset nothing. So does an ending at which
no claiming Logout got a number because no writer reached the point: the D11b row's reading (i), and, on its reading
(ii), a grace that runs out before the give-up's leaf assigns, where that leaf then never assigns. *(Ruling R28 (2).)*
These two are departures too, listed with R27's (tasks T156's departure row). A pump-frame writer that assigns after
the grace resets (the consumption rule below). The give-up's leaf cannot: close's root cancellation ends its lock
wait (tasks T022), so reading (ii)'s force-close is always the second departure. No caller reads a writer's result for the reset or the
Reject. The unanswered Logout is D11b's own observable route, past the point: a peer that answers takes research row A7
in LogoutSent, which resets by itself, and when close's real-time grace wins after the assignment, phase 1's result is
never read. Tasks T105 pins `ClaimedByGracefulClose_Resets` on that return with phase 1's deadline ending the wait. A
consumer clears a record it finds not actionable, *(ruling R28 (3))* once its writer has resolved, so no flag-setting path reaches `install_reconnected_transport` with
the flag set; tasks T022 re-checks that condition at implementation, D11d's hand-off first. Cells: tasks T105, T106b,
T106c and T106d; mutant M51 (tasks T122d).
*(Ruling R28 (3).)* **When a record is consumed.** A record keyed to a Logout in flight is consumed only once that
Logout's writer has resolved: it assigned the number, or it failed before assigning (a `toAdmin` throw, a failed
assign, a leaf that finds the session no longer Active and writes none). The writer's own completion path consumes
it (`send_ending_logout_`'s tail, the give-up's tail, the in-flight ending at D11d), or the consumer that joins it
(close's body after a poll-join that the writer's Disconnected ended). No other consumer, close's body included,
clears it while that writer is unresolved. The rule bites on close's poll-join route, where close writes no Logout.
That covers the D11b row's reading (ii), a give-up whose own claim recorded the outcome before close committed
`closing`, and *(Gate A loop instance 3 round 1, N-1)* row D11a's `send_ending_logout_` leaf in flight when close
commits. When close's grace ends the wait before the writer resolves, close's body leaves the record. Which writer
can still assign after the grace is tasks T022's column, "what ends a writer's wait before its number". The
give-up's leaf cannot: close's root cancellation ends its lock wait, so it resolves by its failed-assign return or
never reaches the point. A pump-frame leaf can: the emit does not reach it, and 104's reset wait holds `close()`
while its frame's receipt is `pending`. Phase 1, close's own
writer, has resolved before close's body reads the field, since the `||` join with the grace timer completes only
once its cancelled arm has (tasks T022 confirms it at the head). When the grace ends the wait first, the force-close
has closed the transport: a reset that becomes due when the writer later assigns is still made, by that writer's
completion path, since a reset needs no transport; the vetoed mark's Reject is not written, since no transport is
left. That Reject case is a reading, no cell (tasks T106b gives the reason). How close's body tells an unresolved
writer, from what close already holds or inside this field (no `Session` member beyond it), is tasks T112's, and
tasks T022 checks every consumer against the rule. Cells: tasks T106b (`…_InTheGiveUpWindow_GraceRunsOut_NoReset`,
whose give-up leaves its write half before its leaf, by one of the two exits tasks T106b names, and the
late-assignment cell on row D11a); mutant M51 arm (g) (tasks T122d).
*(Ruling R26; Gate A loop instance 2 round 3, N-1.)* **One field for both owed kinds.** A vetoed mark owes its Reject
and never the reset, and an unvetoed mark under the knob owes the reset and never the Reject, so the two kinds exclude
each other. One claim moves a given mark, and the claiming ending leaves Active, so the field holds at most one record.
One three-valued field therefore holds both, in the member that held the owed-reset flag (no layout beyond it), and
every clear in this section sets it to `none`, so no exit can clear one kind and leave the other. Elsewhere in this
bundle "the flag" names this field, "set" means not `none`, and "the owed reset" is its `reset` value.
**The consumer.** Each ending consumer (`send_ending_logout_`'s tail, close's body, the give-up's tail, and the
in-flight ending at D11d) reads the field and sets it to `none` after its own Disconnected, with no suspension between
the read and the clear, then acts on what it read: for `reset`, the shared reset-point sequence (tasks T033); for
`reject`, the best-effort Reject (RefSeqNum(45) = S). *(Ruling R27.)* It acts only on an actionable record; one that is
not actionable is cleared with no reset and no Reject. It acts on what the field holds whoever recorded it, as D11d's
hand-off requires, so a record is acted on once, by the first consumer to reach it that *(ruling R28 (3))* may consume it (the rule
above); on reading (ii) below that is close's body or the give-up's tail once the give-up's leaf has resolved, and
the give-up's tail while it has not (tasks T022's owed-reset table records which). The receipt sub-arm consults the field
only after its own claim moved the mark: it reads it after its leaf returns (E-3 step 2), and writes the Reject only for
an actionable `reject`.
**The Reject's gate.** *(Ruling R24 (2), re-keyed by ruling R27.)* A vetoed claim's Reject follows a written Logout
(plan I-3), so it is written only for an actionable `reject`: a claiming Logout that never got its number draws none,
and where its writer returned an error the session ends with it, as ruling R2 has for a throw. *(Ruling R26.)* The gate
is the field, so it holds whichever writer acknowledged the claim: phase 1's own Logout, the give-up's Logout that
close's poll-join waits for (the D11b row's reading (ii)), or the Logout in flight at D11d. No writer's result and no
out-parameter is read for it: the `run_logout_phase1` out-parameter that R25's text gave close's body is dropped, since
nothing else needed it, and so is the give-up's read of its leaf's result. Where close's body reaches its consumer with
no writer having run (reading (i): phase 1 never started and no poll-join ran), the record never became actionable, so
close's body sets a `reset` or a `reject` to `none` with no reset and no Reject (ruling R27). Cells:
tasks T106d (the vetoed twins at D11a, D11b and D11c, and *(ruling R26)* reading (ii)'s twin, the give-up's `toAdmin`
throwing while close waits); row D11d's cells are on the give-up's Logout in flight, through the seqnum lock holder (tasks T106d).

| Consumer | Veto | Reset | Reject | EOF order |
|---|---|---|---|---|
| `send_ending_logout_`'s claim (a later frame's ending, row D11a) | read | owed under the knob unless vetoed; run after its Disconnected through the shared reset-point sequence; the frame holds the receipt `pending` from the claim to its reset point (E-2); *(ruling R27)* actionable at `inbound_logout_leaf_`'s assignment point; `send_ending_logout_` returns the leaf's error (a `toAdmin` throw, a failed assign) at once, before its consumer, and any exit before the point (those two, a Logout that does not fit, a leaf that writes none with no Logout in flight) leaves a record that is not actionable, which the next consumer clears with no reset; where the leaf writes none because another Logout holds the owner, the record is that Logout's (the keying above); *(ruling R28 (3); Gate A loop instance 3 round 1, N-1)* with a `close(graceful)` whose grace ended its poll-join on this Logout, a leaf still waiting for its assignment can assign during 104's reset wait, which the emit does not end, and the tail then makes the reset (tasks T106b's late-assignment cell) | vetoed: after its Logout, written by the consumer that reads an actionable `reject` *(rulings R26, R27)*; *(rulings R24 (2), R27)* none when its Logout never got its number | the close is released at the frame's exit, after the reset; a concurrent `close()`: the last row |
| `close()`'s claim at the commit of `closing`, graceful (row D11b) | read | owed under the knob unless vetoed; run in close's body with no marker, after close's Disconnected (phase 1's, or close's own `record_state_transition_(fsm_state::Disconnected)`) and before `root_cancel_.emit`, so before `close_async`; *(ruling R27)* actionable at `run_logout_phase1`'s assignment point or, on reading (ii) below, at the give-up's leaf's; a Logout past that point resets, the unanswered Logout (`session_logout_timeout`) among them, and one that never got its number does not (the replay gate's refusal, a build failure, the grace timer winning before the assignment and the writer never assigning, a `toAdmin` throw, a failed assign; reading (i), at which no writer runs) | vetoed: after close's Logout; *(rulings R24 (2), R27)* none when close's claiming Logout never got its number, phase 1's or, on reading (ii), the give-up's: read from the field, never from phase 1's result or an out-parameter. *(Gate A round 3, N-1; ruling R27)* The row is keyed on the mode at the commit of `closing`, so a close escalated after it still records the owed outcome, which is acted on only if a claiming Logout got its number. Where close writes no Logout of its own, the Reject follows the Logout in flight, or none is written: (i) a terminal `close()` that joins while the flush hooks run sets `close_escalated_`, so phase 1 never starts; close's own `record_state_transition_(fsm_state::Disconnected)` records Disconnected and nothing is written, so no Reject and, *(ruling R27)* since no Logout got a number, no reset (as R20's terminal close; close's body sets the field to `none` unacted, rulings R26 and R27); (ii) the liveness give-up takes `logout_in_flight_` at its decision and claims the mark only later, in `run_liveness_loop_body_` under its shared hold, after a suspension (the replay-gate wait, or a decision the connection bound made while an emit was suspended); a `close(graceful)` committed in that window takes phase 1's poll-join on `logout_in_flight_` and writes no Logout; the give-up's leaf writes the Logout in flight, and its Disconnected ends the poll-join (close records none of its own); *(ruling R27)* the record becomes actionable at that leaf's assignment point; the reset and the Reject run after that Disconnected, the Reject following the give-up's Logout as row D11d's does, by whichever consumer reads the field first, close's body or the give-up's tail, so once *(ruling R26)*; the give-up's claim then finds the mark `none` and records nothing, so there is no second Reject; *(ruling R27)* a give-up leaf whose Logout never gets its number (its `toAdmin` throws or its assign fails) leaves the record not actionable, so no Reject and no reset follow; if the grace runs out before that leaf's assignment point, *(ruling R28 (3))* close's body leaves the record to its unresolved writer: a leaf that then finds the session no longer Active writes nothing, and the give-up's tail clears the record, so no reset and no Reject (the force-close reading); *(Gate A loop instance 3 round 1, N-1)* a leaf already waiting in its assignment when the grace ran out never assigns either: close's root cancellation ends that wait and the leaf takes its failed-assign return (tasks T022), so no reset and no Reject follow (ruling R28 (2)'s departure); if it runs out after, the reset runs and the force-close can leave the best-effort Reject unwritten. Cells: tasks T106b, one pair per reading, the force-close reading's unvetoed cell (*(ruling R28 (3))* the late-assignment cell is on row D11a, since the give-up's leaf cannot assign after the grace); reading (ii)'s twin with the give-up's `toAdmin` throwing in tasks T106d (ruling R26) | the reset precedes the transport close |
| `close()`'s claim, terminal (row D11f) | not read *(ruling R20)*: the same outcome for a vetoed and an unvetoed mark: no write, no Logout reset, no Reject (a terminal close skips phase 1 and writes no FIX message) | cleared, no owed reset | none | as today |
| the liveness give-up's claim in `run_liveness_loop_body_` (row D11c) | read | owed under the knob unless vetoed; run in the liveness coroutine after the give-up's Disconnected, before its close; *(ruling R27)* actionable at the give-up leaf's assignment point; an exit before it (a `toAdmin` throw, a failed assign, a leaf that writes none with no Logout in flight) leaves it not actionable, and the give-up's tail clears it with no reset; where the decision found the owner taken, the record is the Logout in flight's (the keying above); *(ruling R26)* the give-up reads no leaf result: the Reject's gate is the field too | vetoed: after the give-up's Logout; *(rulings R24 (2), R27)* none when that Logout never got its number | the reset precedes the give-up's close; a concurrent `close()` or `stop()`: the last row |
| the bound's refused claim (row D11d) | read | handed to the Logout in flight, whose ending runs it after its Disconnected; *(ruling R27)* actionable at that Logout's writer's assignment point, or at the claim when that Logout already has its number (the keying above; tasks T022 checks this hand-off first); one that never gets its number resets nothing; those exits are celled on the give-up's Logout in flight, through the seqnum lock holder (tasks T106d) | vetoed: after the Logout in flight; *(rulings R24 (2), R27)* none when that Logout never gets its number | that ending's; a concurrent `close()` or `stop()`: the last row |
| the bound's acknowledgement (row D10; not a claim) | read | at the acknowledgement's reset point unless vetoed (E-10) | vetoed: after the bound's Logout | the bound's; a concurrent `close()` or `stop()`: the last row |
| *(ruling R16)* `on_inbound_active_logout_`'s claim in Active (the peer's resent Logout at NextNumIn, row D11e) | read, only after moving a pending mark *(ruling R20; tasks T112)*: a claim that finds no mark pending, as on a connection after an in-place reconnect, reads no veto | the arm's own reset point (row D1's), suppressed when the mark is vetoed; no owed reset is set | vetoed: one Reject after fixpp's confirming Logout; the resent Logout's own `fromAdmin` delivery stands, and if it rejects too no second Reject is written for the same MsgSeqNum | row D1's: released at the frame's exit, after the reset point; a concurrent `close()`: the last row |
| *(ruling R19)* the receipt sub-arm's claim at its entry (E-3 step 1), one site for its four callers: Arm B (rows D5, F1), the gap deadline (D8a, D8b), the knob-off arm (E1) and the PossDup arm (E2-upper) | read | the sub-arm's own reset point (E-3 step 7), suppressed when the mark is vetoed; no owed reset is set | vetoed: one Reject (RefSeqNum(45) = S) after the sub-arm's Logout, before the event (E-3 step 2); *(rulings R26, R27)* the claim records `reject` in the field, and the sub-arm writes the Reject only if it reads an actionable `reject` after its leaf returns, that is, once its Logout got its number at the leaf's assignment point (on the leaf's two error returns step 2 returns at once; after an exit before the point that returns success with no Logout in flight, such as a Logout that does not fit, no Reject is written and the record is cleared; *(ruling R28 (3); Gate A loop instance 3 round 1, N-5)* where the leaf returns at its owner test because another Logout is in flight, the record is that Logout's (the keying above) and the sub-arm leaves it; tasks T022 records whether that return is reachable with a pending mark); a rejecting `fromAdmin` of the frame itself writes its own Reject (RefSeqNum(45) = M) at step 4, at most one per MsgSeqNum; a too-high frame at the gap deadline while the mark is pending reaches no `fromAdmin` (row D12's rule), so only the veto's Reject | the frame's: released at the frame's exit, after the reset point; a concurrent `close()`: the last row |
| `note_engine_stop_`'s claim (`Engine::stop()`, row D11f) | not read *(ruling R20)*: the same outcome for a vetoed and an unvetoed mark: no write, no Logout reset, no Reject (`Engine::stop()` writes no FIX message, and after its step 1 `closing_or_stopped_()` keeps the woken bound from acknowledging) | cleared, no owed reset | none | as today |
| the transport reinstall, an exception exit that clears the mark, another frame's silent ending (plan U-13, ruling R10) | not read *(ruling R20)*: the same outcome for a vetoed and an unvetoed mark: no write, no Logout reset, no Reject (none of these endings writes a Logout that acknowledges the mark; U-13) | cleared, no owed reset | none | as today |
| *(ruling R17)* a `close()` or `Engine::stop()` begun while an owed or receipt reset is outstanding: an inbound pump frame's (receipt `pending`), the give-up's or the bound's | — | unchanged: the reset runs once | unchanged | `close()` returns after the reset (the joins of the liveness loop and the bound, then 104's reset wait); it closes the transport (`root_cancel_.emit`, then `close_async`) before those joins, so the peer may read EOF before the reset completes (B-104-2's semantics, unchanged by 107) |

Where the sub-arm's row reaches a caller on which no mark can be pending (the too-high arm, the mark's only setter,
runs in Active with sequence validation on, so rows E1, E2-upper and F1 may claim none), tasks T113a records the
reading at the head; such a caller has no cell, by construction, and the reading goes to the orchestrator.

Invariant INV-107-10: no owed reset or *(ruling R26)* owed Reject, and *(ruling R20)* no veto, outlives the connection whose mark it came from (104
RR-2). *(Ruling R23, re-keyed by ruling R27.)* The owed outcome's half holds by construction: every flag-setting ending
reaches a consumer, which acts on an actionable record and clears one that is not (the keying above) *(ruling R28 (3))* once its writer has resolved, a writer's own completion path consuming it before `close()` returns where close's grace ended the wait first, or a clearing
site of the consumer table, so none reaches the transport reinstall; and only the claiming Logout's writer makes a
record actionable, so no later assignment can make a stale record act. Tasks T022's owed-reset table re-checks it, and
tasks T106b to T106d pin the exits before the assignment point. Tasks T107's cells, a reconnect after `close(terminal)` (connection 2 on a
new `Session` over the first's store state, since the install refuses once closing) and after a silent ending, read the
numbers on both connections; neither sets the flag. The veto is measured by tasks T107a's pairs, the in-place reconnect after a silent
ending under M50 arm (b) (tasks T122c).
With no concurrent `close()` or `stop()`, the consuming ending runs the owed reset before it closes the connection, so
the peer reads EOF after the reset ran or was skipped (INV-107-5's rule): `close(graceful)` in its body before
`root_cancel_.emit`, the give-up before its close (step 9 audit; accepted by ruling R14 for Gate A). With one, the
last row of the table holds (ruling R17): no cell reads "R at EOF" across a concurrent `close()`; it reads R at
`close()`'s return (tasks, O5).
