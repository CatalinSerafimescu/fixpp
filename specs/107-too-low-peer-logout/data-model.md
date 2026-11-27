# Data model: 107 — A peer's Logout below NextNumIn: the reset and the callback

No new type, field, configuration key or error code. The entities are states and orders of existing members. Each is
re-derived from symbols at `b93b8a28` (research.md, "Findings"); no line numbers.

## E-1. The too-low peer Logout (research D1)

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

## E-1b. The too-high peer Logout at the gap deadline (ruling R5, OR-6; research D5)

MsgType(35) 5; refused by `check_inbound` as too high (`session_seqnum_too_high`); PossDupFlag(43) not `Y`; sequence
validation on; meeting the deadline at the head of `on_inbound_active_out_of_sequence_` (E-4). It takes E-3 with the
deadline's Logout; *(amended by ruling R7, which lifts 103 Risk R8:)* with step 4, `fromAdmin`. Before the deadline it keeps 103's mark or immediate
acknowledgement, unchanged.

## E-2. The receipt (research D4 step 1; F-2)

The existing receipt marker `logout_seen_` (`receipt_marker::none`, `pending`, `reached`), written by
`pending_receipt_owner` (sets `pending` under `reset_on_logout` at construction; `release_pending_receipt_()` at
destruction) and by `enter_receipt_reset_point_` (`pending` → `reached`). The route constructs one owner at its entry,
after the ending-in-progress test, as `on_inbound_active_logout_` and `on_inbound_ending_response_` do.

| Marker | When, on this route | Reader |
|---|---|---|
| `none` | knob off, or before the route's entry | `close()` does not wait |
| `pending` | knob on, from the entry to the reset point or the route's exit | `close()` waits for it (B-104-2) |
| `reached` | the reset point entered | `wire_closed_by_reset_`'s rule: nothing more is transmitted on the connection (104 RR-6) |

## E-3. The steps and their order (research D2 to D4)

The route's steps, each with what ends it early. "Return" is the arm's return; the connection closes at the frame's
exit in every case (105, `release_connection_end_`).

| # | Step | On its failure or refusal |
|---|---|---|
| 0 | ending in progress (W-8) | absorbed, as today: nothing written, no receipt, no callback |
| 1 | receipt owner constructed; the pending too-high mark claimed (`claim_peer_logout_none_`) | — |
| 2 | the Logout through `inbound_logout_leaf_`, kind `ending_kind::reply`: the too-low Text, or the deadline's (E-4) | `toAdmin` throws: Disconnected, return `app_callback_threw`, no reset. The number cannot be assigned: Disconnected, return the error, no reset. Does not fit, store failure, write failure: no frame or a frame not sent; go on |
| 3 | `session_event_sequence_numbers_reset{by_peer_request = false}`, in Active, with or without the knob | — |
| 4 | `fromAdmin` through `parse_and_dispatch_`, when an Application is installed and the frame's class gets it (E-8; since ruling R7 E-1b's frame too) | late parse failure: release the receipt, `close_on_late_parse_failure_`, no reset. Throw: Disconnected, return `app_callback_threw`, no reset. Reject: mark rejected, `inbound_reject_best_effort_leaf_` (RefSeqNum(45) = the frame's 34) unless E-11 applies (no Reject), go on |
| 5 | no inbound persist (NextNumIn not advanced) | — |
| 6 | `record_disconnected_unless_already_()`: `onLogout` once, pre-reset numbers | — |
| 7 | unless rejected, under the knob: cancellation state reset, `enter_receipt_reset_point_`, `run_receipt_reset_unit_`, cancellation state restored | the unit's failure is logged, not retried (104 RT-4) |
| 8 | return success | — |

**Invariants.**
- INV-107-1: `onLogout` follows `fromAdmin` and precedes the reset (steps 4, 6, 7).
- INV-107-2: the too-low Logout's owner is set before `fromAdmin` runs, so a send from `fromAdmin` is refused (B-103-14).
  *(Ruling R7:)* on every route where fixpp writes a Logout for the frame, except the 103 mark route (E-10), where
  plan U-7 decides whether `fromAdmin` runs at receipt (B-103-7's refusal of sends while the mark is pending then
  holds instead).
- INV-107-3: NextNumIn is never advanced on the route; the only number change is the reset unit's.
- INV-107-4: at most one Logout is written for the frame (the leaf's owner test), and at most one Reject (step 4).
- INV-107-5: the peer reads EOF only after step 7 has run or been skipped (the close is released at the frame's exit).
- INV-107-6 *(rewritten by ruling R7)*: on every route of research's closed enumeration that ends on the received
  Logout, `fromAdmin` is called exactly when E-8's frame-class table says so, whatever the route; in particular never
  for a PossDup Logout below NextNumIn, one stage 1 refuses, or one whose MsgSeqNum(34) is missing, unparseable or 0.
- INV-107-8 (ruling R7): the reset is made exactly when E-8's table says so and `fromAdmin` neither rejected nor threw.
- INV-107-9 (ruling R8): no Reject is written after a Logout of fixpp's own that is not a response (E-11).
- INV-107-7: the armed branch (E-7) writes no Logout; fixpp's own Logout was written before the wait was armed.

## E-4. The gap deadline on this route (research D5)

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
| `validate_sequence_numbers` | C++, TOML | off, no wait armed: the frame takes the knob-off arm, not this route (outside the class); off, wait armed: E-7 with `fromAdmin` (ruling R7) |
| `logout_disconnect_timeout_ms` | C++, TOML, C | limits step 2's write (105 D-e); no wait follows (kind reply) |

## E-6. Surfaces (research D6)

| Surface | Change |
|---|---|
| C ABI | none: version stays 1.19 |
| C++ public API, layout | none; one private member function of `Session` |
| TOML | none |
| Python | none |
| Log records | none new; the reset unit's existing failure records |

## E-7. The armed route's off-NextNumIn branch (ruling R5, OR-7; research D5)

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
no `fromAdmin`, no reset (research D9 P-1).

## E-8. The frame classes of the class (ruling R7; research D9)

Which frames get the reset and `fromAdmin` on a route that ends on them. Keyed on the frame, never on the route, so a
route reads its row here; research's closed enumeration names the routes of each class.

| Frame class | Reset (under the knob, after Disconnected) | `fromAdmin` |
|---|---|---|
| a readable Logout, identity admitted, MsgSeqNum(34) valid, not PossDup below NextNumIn, not refused by stage 1 | yes, unless `fromAdmin` rejected or threw | yes, once |
| PossDupFlag(43)=Y below NextNumIn | yes | no |
| PossDupFlag(43)=Y refused by stage 1 (OrigSendingTime(122) missing, unparseable or later than SendingTime(52)) | yes | no |
| MsgSeqNum(34) missing, unparseable or 0 | no | no |
| an identity the session refuses; an unreadable frame; an acceptor's first frame | no | no |

## E-9. LogoutSent and LogonSent (ruling R7; research D9, rows A2, A3, A7)

| # | LogoutSent (`on_inbound_logout_sent_`) | LogonSent, arm S (`on_inbound_logon_sent_`) |
|---|---|---|
| 1 | the receipt owner (today's) | the branch runs whatever `reset_on_logout` (today: only with it); the receipt owner |
| 2 | — | the mTLS gate (`logon_identity_admitted_`): refused → Disconnected, the gate's event, return (no `fromAdmin`, no reset) |
| 3 | **new:** `fromAdmin` through `parse_and_dispatch_`, with E-3 step 4's endings; a reject writes no Reject (E-11) | **new:** the same; a reject writes no Reject (plan U-9) |
| 4 | Disconnected (today's) | Disconnected (today's) |
| 5 | unless rejected, under the knob: the reset point (today's) | the same (today's, now skipped after a reject) |
| 6 | phase 1 woken (today's) | — |

Neither writes a Logout or emits the event; neither reads MsgSeqNum(34) (104 DQ-14, unchanged).

## E-10. The too-high Logout and its mark (ruling R7; research D9, rows D9 to D11)

- Acknowledged at once (`acknowledge_peer_logout_`, frame in hand): the reply (none when a Logout is in flight), the
  event, **`fromAdmin`** with E-3 step 4's endings, Disconnected, the reset unless rejected or thrown.
- The 103 mark: `fromAdmin` at the point plan U-7 settles; its reject or throw is carried to the acknowledgement as
  "no reset".
- Claimed by an ending of fixpp's (a later frame's `send_ending_logout_`, `close(graceful)`, the liveness give-up, the
  bound's refused claim): that ending's Disconnected, then under the knob the reset (plan U-8 for the mechanism).
- Ended by `close(terminal)`, `Engine::stop()` or the transport while pending: no reset (outside the class).

## E-11. No Reject after fixpp's own Logout (ruling R8; research D10)

The predicate: fixpp is the logout initiator, its own Logout on the wire or being written: an ending wait armed after
Active, LogoutSent, the liveness give-up's Logout in flight, `close(graceful)`'s Logout in flight. Under it a rejecting
`fromAdmin` writes no Reject; the receipt is marked rejected (no reset) and the session ends. Otherwise (fixpp's Logout
is the response to the frame) the best-effort Reject after that Logout stays (ruling R2).
