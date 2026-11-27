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
Arm B. On the armed route (E-7) the same terms are tested without the last one. Every other route of a Logout is
unchanged (research D1's list).

## E-1b. The too-high peer Logout at the gap deadline (ruling R5, OR-6; research D5)

MsgType(35) 5; refused by `check_inbound` as too high (`session_seqnum_too_high`); PossDupFlag(43) not `Y`; sequence
validation on; meeting the deadline at the head of `on_inbound_active_out_of_sequence_` (E-4). It takes E-3 with the
deadline's Logout and without step 4 (no `fromAdmin`, 103 Risk R8). Before the deadline it keeps 103's mark or immediate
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
| 4 | `fromAdmin` through `parse_and_dispatch_`, when an Application is installed and the frame is E-1's (skipped for E-1b's) | late parse failure: release the receipt, `close_on_late_parse_failure_`, no reset. Throw: Disconnected, return `app_callback_threw`, no reset. Reject: mark rejected, `inbound_reject_best_effort_leaf_` (RefSeqNum(45) = the frame's 34), go on |
| 5 | no inbound persist (NextNumIn not advanced) | — |
| 6 | `record_disconnected_unless_already_()`: `onLogout` once, pre-reset numbers | — |
| 7 | unless rejected, under the knob: cancellation state reset, `enter_receipt_reset_point_`, `run_receipt_reset_unit_`, cancellation state restored | the unit's failure is logged, not retried (104 RT-4) |
| 8 | return success | — |

**Invariants.**
- INV-107-1: `onLogout` follows `fromAdmin` and precedes the reset (steps 4, 6, 7).
- INV-107-2: the too-low Logout's owner is set before `fromAdmin` runs, so a send from `fromAdmin` is refused (B-103-14).
- INV-107-3: NextNumIn is never advanced on the route; the only number change is the reset unit's.
- INV-107-4: at most one Logout is written for the frame (the leaf's owner test), and at most one Reject (step 4).
- INV-107-5: the peer reads EOF only after step 7 has run or been skipped (the close is released at the frame's exit).
- INV-107-6: on Arm B, the deadline site and the armed branch of E-7, `fromAdmin` is called for a peer Logout off
  NextNumIn exactly when it meets E-1's terms (MsgSeqNum(34) parsed, not 0, below NextNumIn; no 43=Y; validation on);
  never for a too-high one (ruling R5, 103 Risk R8), nor for one whose MsgSeqNum(34) is missing, unparseable or 0.
- INV-107-7: the armed branch (E-7) writes no Logout; fixpp's own Logout was written before the wait was armed.

## E-4. The gap deadline on this route (research D5)

At the head of `on_inbound_active_out_of_sequence_` the deadline (`resend_gap_deadline_`'s conditions 1 to 3: the frame
does not advance NextNumIn, a resend is outstanding, the clock is at or past the deadline; no wait armed) decides which
Logout step 2 writes: past it, the deadline's Logout with Text(58) "ResendRequest unanswered, expecting MsgSeqNum " and
NextNumIn; before it, the too-low Logout at Arm B. Steps 0, 1 and 3 to 8 are the same. A frame outside E-1's and E-1b's
predicates meeting the deadline keeps `send_ending_logout_`'s handling (the PossDup Logouts, FR-006); E-1b's frame takes E-3
without step 4 (FR-008).

## E-5. Configuration

| Knob | Surface | Effect here |
|---|---|---|
| `reset_on_logout` | C++ `SessionConfig`, TOML (no C setter, research F-7) | step 7 runs |
| `validate_sequence_numbers` | C++, TOML | off: the frame takes the knob-off arm, not this route |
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
| 4 | **new:** `fromAdmin` through `parse_and_dispatch_`, only for a frame meeting E-1's terms other than "no ending wait armed": its MsgSeqNum(34) parses, is not 0 and is below NextNumIn; no 43=Y; validation on | late parse failure: release the receipt, `close_on_late_parse_failure_`, no reset. Throw: Disconnected, return `app_callback_threw`, no reset. Reject: mark rejected, `inbound_reject_best_effort_leaf_` as `on_inbound_active_logout_` does on the armed in-sequence route, go on |
| 5 | no persist, NextNumIn not advanced (today's) | — |
| 6 | Disconnected (today's) | — |
| 7 | unless rejected, under the knob: the reset point (today's) | the unit's failure is logged, not retried |

A frame above NextNumIn, with 43=Y, with sequence validation off, or with a MsgSeqNum(34) that is missing, unparseable or 0
(which reaches this branch, since the response test runs ahead of `on_inbound_active_`'s MsgSeqNum-0 ending, and
`parse_seqnum` reads it as 0) skips step 4, as today.
