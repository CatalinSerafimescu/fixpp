# Contract: 107 — what a peer, an operator and a caller observe

Scope: a peer Logout (35=5) received after Active with MsgSeqNum(34) below NextNumIn, PossDupFlag(43) not `Y`, sequence
validation on, and no ending wait of fixpp's armed (data-model E-1). "The route" below means that frame's handling. Ruling
R5 (2026-11-27) adds neighbours, stated in C-9: the too-high Logout at the gap deadline (E-1b) and E-1's frame with
fixpp's own ending wait armed (E-7).
Rulings R7 and R8 (2026-11-27) make the scope the class "a received peer Logout that ends the session", every route of
research's closed enumeration (C-9.4 to C-9.10), and remove the Reject after fixpp's own Logout (C-9.8).
Ruling R9 (2026-11-27) settles the mark route's `fromAdmin` (at receipt), the take-over's reset, LogonSent's reject and
the validation-off Logout (C-9.5, C-9.6, C-9.11 to C-9.13). Ruling R10 confirms plan I-3 (C-9.12) and settles U-13
(C-4.4) and U-14 (C-4.2, C-9.11). Ruling R11 settles the PossDup Logout above NextNumIn with validation off that
stage 1 refuses (C-4.1, C-7, C-9.7). Ruling R13 holds the frame classes in LogoutSent and LogonSent (C-9.4, C-9.5,
C-9.7); ruling R14 confirms C-9.6's reading of the claiming endings' event. Ruling R15(1) accepts the cold arms'
OrigSendingTime(122) asymmetry (C-9.7). *(Gate A round 1:)* ruling R16 settles a vetoed mark claimed by the peer's
in-sequence Logout (C-9.12, row D11e); ruling R17 states `close()`'s EOF order against the reset (C-2.1).
*(Gate A round 2:)* ruling R19 extends C-9.12's veto to the receipt sub-arm's claim and gives a too-high Logout at the
gap deadline while a mark is pending no `fromAdmin` (C-9.6, C-9.12).
*(Gate A round 3:)* ruling R20 scopes that veto read (C-9.12): the claims at `close(terminal)` and in `Engine::stop()`
read no veto, and the outcome is the same either way; a vetoed mark ended by a terminal close, a stop, the transport's
end or a silent ending never gets its Reject; and no veto carries into a later connection.
*(Gate A loop instance 2:)* ruling R23 clears the owed reset without running it on a claiming ending's exit that writes no
Logout because its `toAdmin` threw or its number could not be assigned (C-9.12); ruling R24 confirms that for
`close(graceful)`'s phase-1 exits and writes no Reject for a vetoed mark whose claiming Logout fails in its writer (C-9.12);
ruling R25 narrows both to the writer's `toAdmin`-throw and failed-assign returns, so every other end of `close(graceful)`'s
phase 1, an unanswered Logout first, keeps the reset (C-9.12).
*(Gate A loop instance 2, round 3:)* ruling R26 keys that no-Reject rule on the session, as the reset is, so it holds
whichever Logout acknowledged the claim, the give-up's Logout that a `close(graceful)` waits for included (C-9.12).
*(After Gate A loop instance 2:)* ruling R27 keys the owed reset and the owed Reject on the claiming Logout's MsgSeqNum
assignment instead of on its writer's exits: a Logout that got its number resets or draws its Reject, and one that never
got it does neither, the replay gate's refusal and a build failure included (C-9.12).
*(Ruling R28:)* a reset or Reject owed for a Logout in flight waits for that Logout's writer to assign or fail; when a
`close(graceful)`'s grace ends its wait first, a reset that becomes due at the writer's later assignment is still made,
and the Reject is not written (C-9.12).
QuickFIX readings: C++ `v1.16.0`, QuickFIX/J `QFJ_RELEASE_3_0_2`, QuickFIX/Go `v0.9.12` (research.md, "The engines").
Every "today" below was read at `origin/main` `b93b8a28` (research.md, "Base"); a moved merge-base re-runs tasks.md's
base-equivalence recipe ("Execution rules").

## C-1. The wire is unchanged (FR-001, SC-003)

*(Scope, Gate A round 1:)* C-1 to C-3.5 are E-1's frame's, row D5 and, at the gap deadline, row D8a (C-1.1's second
sentence); C-2.4 is the cross-route parity clause. Every other route's values are C-3.6's and C-9's, with research's
closed enumeration row for that route.

- C-1.1 Exactly one Logout is written for the frame, with Text(58) "MsgSeqNum too low, expecting N but received M" (N
  the NextNumIn the frame was checked against, M its MsgSeqNum as parsed); no Text-less reply Logout. While a resend is
  outstanding and its deadline has passed, the one Logout is the deadline's, with its Text(58) "ResendRequest
  unanswered, expecting MsgSeqNum " and NextNumIn (B-537-2; data-model E-4).
- C-1.2 No wait follows; the connection closes after that write, at the frame's exit (B-105-2's exception).
- C-1.3 No SessionStatus(1409) (FR-005; fixpp#734).
- C-1.4 A rejecting `fromAdmin` adds one Reject after the Logout (C-3.2); nothing else is written after the Logout.
- C-1.5 A Logout that does not fit its buffer is not written; the session still ends and C-2 still holds.

## C-2. The numbers (FR-002, FR-003, SC-001, SC-002)

- C-2.1 With `reset_on_logout` set, the stored and in-memory numbers are reset to their initial values, unless `fromAdmin` rejected or threw, the frame's late parse failed, the Logout's
  `toAdmin` threw or its number could not be assigned, or a `close()` could not wait for the receipt (B-104-2's bound). A Logout that does not fit, or whose store or write failed, still
  resets (B-104-1's reply endings). The order against the end of the connection *(ruling R17)*: with no `close()` or
  `Engine::stop()` begun, the reset runs before the frame's exit releases the close, so the peer reads EOF after it; a
  `close()` begun before the reset point closes the transport first and returns only after the reset (B-104-2's
  semantics), so the peer may read EOF before the reset completes (data-model E-13, INV-107-5).
- C-2.2 Without the knob the numbers are those after the Logout's number was consumed: NextNumIn unchanged, NextNumOut
  one past the Logout (and past the Reject of C-3.2, when written).
- C-2.3 NextNumIn is never advanced by the frame.
- C-2.4 The same frame gives the same stored numbers, and the same `fromAdmin` count, whether or not an ending wait was
  armed or the gap deadline had passed (SC-002, ruling R5).
- C-2.5 A `close()` begun between the frame's receipt and its reset point waits for the reset, bounded as B-104-2 states;
  107 does not change that bound.

## C-3. The callbacks (FR-004)

- C-3.1 `fromAdmin` is called once with the frame, after the Logout's write and while the session is still established,
  with or without the knob. A send made from inside it is refused with `session_invalid_state_for_send`.
  *(Ruling R31 (1):)* "after the Logout's write" means after the writer's leaf has returned, when the write has been
  issued, not after its bytes reach the peer, as on the in-sequence path (row D1).
- C-3.2 `fromAdmin` returns an error: one Reject (35=3), RefSeqNum(45) M, after the Logout; no reset; the session ends.
  The Reject is the in-sequence path's best-effort one (`inbound_reject_best_effort_leaf_`, unchanged): its
  RefMsgType(372) and SessionRejectReason(373) are that leaf's (re-derive from its `build_inbound_reject_` call); one
  that cannot be built is not sent; once its number is assigned NextNumOut moves past it whether or not its write
  succeeds (a store or write failure is discarded); a `toAdmin` throw on it records Disconnected and returns
  `app_callback_threw`; a `close()` that closed the receipt out first refuses it (research decision D3). The session
  ends in every case. Where no Reject is written (C-9.8, FR-015) NextNumOut does not move for one.
  *(Ruling R8:)* on a route where fixpp's own Logout was not the response (C-9.8), no Reject.
- C-3.3 `fromAdmin` throws: the session ends with `app_callback_threw` (a direct caller of `on_inbound_frame` reads it); no
  Reject, no reset. An Engine user observes the session's end as on every ending that returns `app_callback_threw` at
  the base (the in-sequence Logout's throw, research row D1); the code itself reaches only a direct caller.
- C-3.4 `onLogout` fires once, after `fromAdmin`, and sees the numbers from before the reset: the stored and the
  in-memory numbers, neither changed by the frame; with the knob off there is no reset and they are C-2.2's.
- C-3.5 The `sequence_numbers_reset{by_peer_request = false}` event is emitted once, after the Logout and before
  `fromAdmin`, with or without the knob, as on every other acknowledged peer Logout (B-104-1).

- C-3.6 What `fromAdmin` observes, per route of the class: the pre-reset numbers on every route (the reset runs after
  Disconnected), and the state: Active, established, on every route that leaves Active at the frame's ending (rows D5,
  D8a to D8d, C1 to C7, D9, D10 at receipt, D14, D15, E1, E2-upper); LogoutSent, not established, on row A7; LogonSent,
  not established, on rows A2 and A3; *(Gate A round 1)* LogonReceived on row F1, where no Logout is written for the
  frame and `onLogout` does not fire (it fires only on an edge out of Active). A send from inside it is refused on
  every route (data-model INV-107-2).

## C-4. Unchanged routes (FR-006, SC-004; narrowed by ruling R7)

The routes on which the received Logout does not end the session, and the exception rows (research's closed
enumeration, "outside the class", and spec FR-012), keep today's observables:
- C-4.1 A PossDup Logout ignored or Rejected before the gap deadline (stage 1, the PossDup arm): the session stays.
  *(Widened by ruling R11:)* so does one above NextNumIn with `validate_sequence_numbers` off whose OrigSendingTime(122)
  is missing or unparseable: stage 1's Reject (371=122, 373=1), nothing consumed, no `fromAdmin`, no reset (research
  row D7).
- C-4.2 ~~`validate_sequence_numbers` off, no wait armed, out of sequence: `fromAdmin`, the session stays established.~~
  *(Withdrawn by ruling R9, U-11: a Logout without 43=Y ends the session, C-9.11.)* *(Narrowed by ruling R10, U-14:)* with
  validation off, a PossDup Logout below NextNumIn is ignored and the session stays; one above NextNumIn that stage 1
  passed ends it (C-9.11).
- C-4.3 A Logout the validate gate Rejects; a second too-high Logout while a mark is pending (before the gap deadline; at it,
  C-9.6); any Logout drained while
  the 103 bound acknowledges; a Logout absorbed during the liveness give-up's write (W-8; limitation L-107-1, ruling R9); a Logout after fixpp's
  pre-Active refusal.
- C-4.4 A pending too-high mark ended by `close(terminal)`, `Engine::stop()`, the transport or *(ruling R10, U-13)*
  another frame's silent ending: no reset, and none owed to a later connection; its `fromAdmin` ran at receipt
  (C-9.6, ruling R9).
- C-4.5 The exception rows: a refused identity (BeginString, CompIDs, mTLS), an unreadable frame, an acceptor's first
  frame, a number `check_inbound` cannot consume: no `fromAdmin`, no reset, as today. One observable is new: in
  LogonSent with `reset_on_logout` off, a refused mTLS identity now draws the gate's event
  (`session_event_compid_authorization_failed`), since arm S runs with either knob (row A4; ruling R9, I-2). The C ABI
  exposes no event surface.

## C-5. Surfaces (D6)

- C-5.1 C ABI, ruling R4's two branches, decided by tasks T146: if every arm of R4's check reached its route and every
  later `fixpp_session_close`, `fixpp_session_send` and `fixpp_session_is_established` reading equals the base's,
  the C ABI is unchanged at 1.19; if any reading differs, the change is C-ABI 1.20 BREAKING-behaviour for that edge,
  with its `version.h` entry (tasks T147 to T149). An arm that cannot show its route was reached is recorded "not
  reached", never "equal". A C session cannot set `reset_on_logout` and has the default `fromAdmin`, so C-2.1 does
  not reach it; C-3's parse does (C-9.3, C-9.10, C-9.13). C-1 holds for it unchanged.
- C-5.2 C++: no public change; *(ruling R9)* `Session`'s layout changes (the mark's veto, the owed claim reset). TOML:
  `reset_on_logout` (existing) reaches C-2.1, and `validate_sequence_numbers` (existing) reaches C-9.11. Python: unchanged.

## C-6. Errors and records

No new error code and no new log record. The reset unit's failure records are the existing ones (104 RT-4). The routes
return existing codes only (`app_callback_threw`, `session_invalid_state_for_send` and the Logout leaf's existing
errors), whose C mapping (the C ABI's `translate`) is unchanged. Clearing an owed claim reset on a terminal ending
writes no record: it is not a failure, since nothing is owed to the later connection (data-model INV-107-10).

## C-7. Against QuickFIX

| Observable | fixpp 107 | QuickFIX C++ | QuickFIX/J | QuickFIX/Go |
|---|---|---|---|---|
| Sequence check on the Logout | applied: too low ends the session (FIX-SL §4.8.1) | skipped | skipped | skipped |
| Reply | the too-low Logout with Text (FIX-SL §4.8.1, FIX-TC 2(c)) | plain Logout | plain Logout | plain Logout |
| SessionStatus(1409)=9 | not sent (FR-005, fixpp#734) | not sent | not sent | not sent |
| `fromAdmin` | called, after the reply's write | called, before the reply | called, before the reply | called, before the reply |
| `fromAdmin` rejects | a Reject after the Logout; the session ends; no reset | a Reject; the session stays logged on; no reply, no reset (`RejectLogon`: a Logout with its text, a disconnect) | a Reject; stays logged on; no reply, no reset (`RejectLogon`: a Logout, a disconnect) | a Reject; stays in session; NextNumIn advanced; no reply, no reset |
| `fromAdmin` throws | the session ends (`app_callback_threw`); no reset | propagates out of `Session::next`; no reply, no reset, no disconnect in the session | rethrown by default (QFJ-572 option: Reject 373=99) | not applicable |
| NextNumIn | not advanced | advanced | advanced only when in sequence (QFJ-750) | not advanced |
| ResetOnLogout | reset | reset | reset | reset |
| Connection | closed after the write, no wait | closed | closed | closed |
| A too-high Logout at the gap deadline (C-9.1) | the deadline's Logout with its Text; `fromAdmin` after it (ruling R7); reset under the knob | no gap deadline; plain reply, `fromAdmin` before it, reset | the same | the same |
| E-1's frame with the engine's own Logout already sent (C-9.2) | `fromAdmin` after fixpp's Logout; no reply; reset under the knob | `fromAdmin` (`verify` before the `sentLogout` test); no reply; reset | the same (`isLogoutSent`) | the same (`logoutState` delegates to `inSession`) |
| A rejecting `fromAdmin` after the engine's own Logout (C-9.8) | no Reject; no reset; the session ends (FIX 4.4 Vol. 2, p. 25) | a Reject; stays in its logout state | the same | a Reject (`processReject`) |
| LogoutSent, the confirming Logout (C-9.4) | `fromAdmin`, Disconnected, reset; the frame classes hold (ruling R13: a 34 of 0, missing or unparseable: neither; 43=Y below NextNumIn: reset, no `fromAdmin`) | `fromAdmin`, advance, reset | the same (QFJ-750) | `fromAdmin`, reset |
| LogonSent, a Logout refusing the Logon (C-9.5) | `fromAdmin` with either knob; no reply; reset under the knob; the frame classes hold (ruling R13) | `fromAdmin`, a reply Logout, reset | the same | no `fromAdmin`, no reset (`logonState` refuses a non-Logon) |
| A too-high Logout's 103 mark (C-9.6) | `fromAdmin` at receipt, before fixpp's ResendRequest (ruling R9); the acknowledgement later; reset unless `fromAdmin` rejected; a rejecting one's Reject after the acknowledging or claiming Logout (plan I-3, ruling R10); *(rulings R27, R28)* on a claim, the reset or the Reject only once the claiming Logout gets its MsgSeqNum (C-9.12) | `fromAdmin`, plain reply at once, reset; a rejecting `fromAdmin`: a Reject, stays logged on | the same | the same |
| A pending mark ended by a terminal close, an engine stop or the transport (C-4.4) | no reset; `fromAdmin` at receipt | `fromAdmin`, reset at receipt | the same | the same |
| A PossDup Logout below NextNumIn where the session ends on it, LogoutSent and LogonSent included (C-9.7; ruling R13) | reset; no `fromAdmin` (FIX-SL §4.8.7) | `fromAdmin`, reset | the same (after `validatePossDup`) | `fromAdmin`, reset; in LogonSent no `fromAdmin`, no reset (`logonState` refuses a non-Logon) |
| A PossDup Logout below NextNumIn where the session does not end on it, validation on before the deadline (row D6) or off (row E2-lower) (C-4.1, C-4.2) | ignored; the session stays; no `fromAdmin`, no reset (FIX-SL §4.8.7) | processed (no number check for a Logout): `fromAdmin`, reply, reset, ends | the same (after `validatePossDup`) | the same |
| A PossDup Logout with OrigSendingTime later than SendingTime, wherever stage 1 runs, above NextNumIn with validation off included (C-9.7; ruling R11) | Reject (371=122, 373=10), Logout, reset; no `fromAdmin` (FIX-SL §9.4) | not checked on a Logout: `fromAdmin`, reply, reset | `validatePossDup`: Reject, Logout, no `fromAdmin`, no reset | not checked: `fromAdmin`, reply, reset |
| MsgSeqNum(34) of 0, LogoutSent and LogonSent included (C-9.7; ruling R13) | the session ends; no `fromAdmin`, no reset (FIX 4.4 Vol. 1: a SeqNum must be positive) | 34 not read: `fromAdmin`, reset | `getInt` reads 0: `fromAdmin`, no advance, reset | `fromAdmin`, reset before its number checks; in LogonSent no `fromAdmin`, no reset (`logonState` refuses a non-Logon) |
| MsgSeqNum(34) missing (C-9.7; LogoutSent and LogonSent included, ruling R13) | the session ends; no `fromAdmin`, no reset (FIX-SL §4.5.3) | with a data dictionary: a Reject (required header field), stays logged on | the same (`validateIncomingMessage`) | the same, with its `Validator` |
| BeginString differs (C-4.5) | the session ends silently (pre-existing; fixpp#738, ruling R14) | processed (`UnsupportedVersion` → `nextLogout`) | the same | `checkBeginString` refuses |
| Validation off, an out-of-sequence Logout without 43=Y, no wait (C-9.11) | the session ends: a plain reply, `fromAdmin` after it, NextNumIn not advanced, reset (ruling R9) | no number check on a Logout: `fromAdmin`, plain reply, advanced, reset, ends | the same, advanced only in sequence | the same, not advanced |
| Validation off, a PossDup Logout above NextNumIn that stage 1 passed, no wait (C-9.11) | as the row above (ruling R10, U-14) | as the row above (no 122 check on a Logout) | as the row above, after `validatePossDup` passes | as the row above |
| Validation off, a PossDup Logout above NextNumIn with OrigSendingTime missing or unparseable, no wait (C-4.1) | a Reject (371=122, 373=1); the session stays; no `fromAdmin`, no reset (FIX-TC 2(g); ruling R11) | not checked on a Logout: `fromAdmin`, plain reply, reset, ends | `validatePossDup` with `RequiresOrigSendingTime` (the default): a Reject (373=1), stays logged on | not checked: `fromAdmin`, reply, reset, ends |

Notes on the rows:
- The reply and the termination after a rejecting `fromAdmin` are the FIX documents' (owner rule, step 1).
- `fromAdmin`'s position is research decision D2's choice (OR-1): QuickFIX's order would let a send from `fromAdmin` precede the
  ending Logout, and would make a throwing `fromAdmin` write after the throw.

## C-8. Disclosed

- C-8.1 *(withdrawn by ruling R5: the armed route's `fromAdmin` is C-9.2.)*
- C-8.2 *(withdrawn by ruling R5: the too-high Logout at the gap deadline resets, C-9.1.)*
- C-8.3 *(withdrawn by ruling R7: a too-high Logout reaches `fromAdmin`, C-9.1, C-9.6.)*
- C-8.4 *(withdrawn by ruling R7: those Logouts reset, C-9.6, C-9.7; only C-4.4's endings keep the numbers.)*
- C-8.5 Limitation L-107-1's conditions, as spec.md's Edge Cases state them: with sequence validation on, a peer Logout
  that arrives while the liveness give-up's Logout is being written, and that the give-up's ending absorbs (below
  NextNumIn without PossDupFlag(43)=Y, or any Logout at the gap deadline), gets no `fromAdmin` and no reset, while a
  Logout at or above NextNumIn at the same moment gets both. With validation off none is absorbed (data-model E-12
  step 0). Plan U-10; ruling R9 keeps it outside the class.

## C-9. The routes ruling R5 adds (FR-008, FR-009)

- C-9.1 A peer Logout above NextNumIn, no 43=Y, validation on, meeting the gap deadline: the deadline's Logout (its
  Text(58), no Reject, no wait, the close after the write), the sequence-reset event with or without the knob,
  Disconnected with `onLogout` on the pre-reset numbers, and under `reset_on_logout` the reset (before EOF unless a
  `close()` runs concurrently, C-2.1's order);
  NextNumIn not advanced; *(ruling R7:)* `fromAdmin` once, after the deadline's Logout and the event. Its reply endings
  are C-2.1's, and so is the reset's order against EOF (ruling R17).
- C-9.2 With fixpp's own ending wait armed after Active, E-1's frame (its MsgSeqNum(34) parses, is not 0, and is below
  NextNumIn): the wait ends, no reply is written, the event,
  `fromAdmin` once (after fixpp's own Logout, which is already on the wire), Disconnected, and under the knob the reset;
  NextNumIn not advanced. A rejecting `fromAdmin`: no Reject (ruling R8), no reset. A throw:
  `app_callback_threw`, no reset. A late parse failure: the close, no reset. *(Widened by ruling R7:)* the same for a
  frame above NextNumIn with any 43, and with sequence validation off; a PossDup frame below NextNumIn: the reset, no
  `fromAdmin`; a MsgSeqNum(34) missing, unparseable or 0: the wait ends, no event, no `fromAdmin`, no reset.
- C-9.3 The C ABI: C-9.1's reset is unobservable beyond C-1 (no `reset_on_logout` setter), but since ruling R7 its
  `fromAdmin` parses the frame (the default `fromAdmin` accepts it), so ruling R4's check covers the gap deadline (rows
  D8a and D8b); C-9.2 adds a parse, so it covers the armed route too (plan U-3). Otherwise a C session's armed route
  observes no change: its `fromAdmin` accepts, and `fixpp_session_is_established` turns false at the same Disconnected
  as at the base (it follows `onLogout`, data-model E-7 step 6).
- C-9.4 LogoutSent (fixpp's `close(graceful)` Logout sent): the peer's Logout draws `fromAdmin` once, then Disconnected,
  then under the knob the reset; nothing is written; a rejecting `fromAdmin`: no Reject, no reset; a throw:
  `app_callback_threw`, no reset; a late parse failure: the close, no reset. *(Ruling R13:)* the frame classes hold
  (C-9.7): a Logout whose MsgSeqNum(34) is missing, unparseable or 0 ends the wait with no `fromAdmin` and no reset; a
  PossDup Logout below NextNumIn, with any OrigSendingTime(122), ends the wait with the reset under the knob and no
  `fromAdmin`. Whatever the class, the frame ends the wait and wakes `close()` (104 DQ-14's ending, unchanged).
- C-9.5 LogonSent: a Logout past the arm's guards draws, with or without `reset_on_logout`, the mTLS gate first, then
  `fromAdmin` once, then Disconnected, then under the knob the reset; nothing is written; a rejecting `fromAdmin`: no
  Reject, no reset (plan U-9, ruling R9); a throw: `app_callback_threw`, no reset. A refused identity: the gate's event, no `fromAdmin`, no reset, with either knob. *(Ruling R13:)* after the gate the frame classes hold (C-9.7): a
  MsgSeqNum(34) missing, unparseable or 0: Disconnected, no `fromAdmin`, no reset; a PossDup Logout below NextNumIn, with
  any 122: Disconnected, the reset under the knob, no `fromAdmin`. Whatever the class, the arm ends as today.
- C-9.6 A too-high Logout reaches `fromAdmin` once on every route that ends on it: after the reply when acknowledged at
  once; *(ruling R9, U-7)* on the 103 mark route at receipt, after the mark is set (a send from inside it is refused,
  B-103-7) and before fixpp's ResendRequest, and never again at the acknowledgement or a claim. A second too-high Logout
  while the mark is pending reaches none, at the gap deadline too, where it takes row D8b's ending (ruling R19). The sequence-reset event is emitted once for the frame, at the bound's
  acknowledgement (row D10) or the immediate one (row D9), never at receipt; an ending of fixpp's that claims the mark
  emits none, as at the base (rows D11a to D11d; the closed enumeration's reading, confirmed by ruling R14, Gate A
  checks it). The ending of fixpp's that claims a pending mark (another frame's ending
  Logout, `close(graceful)`, the liveness give-up, the bound's refused claim) resets under the knob at its Disconnected,
  unless that `fromAdmin` rejected, and *(rulings R27, R28)* only once its claiming Logout gets its MsgSeqNum (C-9.12).
- C-9.7 The frame classes (research decision D9; the stage-1-refused class as data-model E-8 defines it, an event on a
  route that runs stage 1): a PossDup Logout below NextNumIn, and one stage 1 refuses (with
  sequence validation off too, above NextNumIn: ruling R11), reset where the session ends on them and reach no
  `fromAdmin`; a Logout whose MsgSeqNum(34) is missing, unparseable or 0 gets neither,
  on every route, LogoutSent and LogonSent included (ruling R13; C-9.4, C-9.5). A route that runs no stage 1 (the armed
  wait, LogoutSent, LogonSent) has no stage-1-refused frame: there a 43=Y Logout at or above NextNumIn is a readable
  Logout whatever its OrigSendingTime(122), with `fromAdmin` once and the reset under the knob, while in Active stage 1
  refuses the same bytes (ruling R15(1); tasks T075c).
- C-9.8 No Reject after fixpp's own Logout: on the armed wait, LogoutSent, the give-up's or close's Logout in flight, a
  rejecting `fromAdmin` writes no Reject (FIX 4.4 Vol. 2, p. 25: "After sending the Logout message, the logout
  initiator should not send any messages unless requested to do so by the logout acceptor via a ResendRequest").
- C-9.9 Parity (SC-002): for one frame class, every route of the enumeration that ends on it gives the same stored
  numbers and the same `fromAdmin` count; the Reject count differs only by C-9.8.
- C-9.10 The C ABI: C-9.4 and C-9.5 add `fromAdmin`'s parse on routes a C session reaches (`fixpp_session_close`
  answered by the peer; a C initiator refused with a Logout); ruling R4's check covers them (plan U-3).
- C-9.11 *(Ruling R9, U-11.)* With `validate_sequence_numbers` off and no ending wait armed, a peer Logout off NextNumIn
  without PossDupFlag(43)=Y: one plain reply Logout (no Text), the sequence-reset event, `fromAdmin` once after the
  reply, NextNumIn not advanced, Disconnected with `onLogout` on the pre-reset numbers, under the knob the reset unless
  `fromAdmin` rejected or threw, and the close at the frame's exit. A rejecting `fromAdmin`: one Reject after the reply
  (none when fixpp's own Logout was in flight, C-9.8), no reset. A throw: `app_callback_threw`, no reset. *(Ruling R10, U-14:)* the
  same for a PossDup Logout above NextNumIn that stage 1 passed; one below NextNumIn is C-4.2's.
- C-9.12 *(Ruling R9, U-7 and U-8.)* The mark route's `fromAdmin`: a reject leaves the mark pending, as today, and
  suppresses the reset wherever the mark is acknowledged or claimed; its Reject (RefSeqNum(45) the too-high Logout's
  MsgSeqNum) follows the Logout that acknowledges or claims the mark: the bound's, a later frame's ending Logout,
  `close(graceful)`'s, the give-up's, the one in flight at the bound's refused claim, or *(ruling R16, row D11e)* fixpp's
  confirming Logout when the peer's resent Logout at NextNumIn claims the mark; the peer's Logout came first on
  all of them, so C-9.8 does not apply (plan I-3, confirmed by ruling R10). *(Ruling R16:)* the peer's in-sequence
  Logout's claim reads the veto too: no reset, and the session ends; that Logout's own `fromAdmin` delivery stands
  (two deliveries in all, R10's `…_OneAckFromAdminTwice`). At most one Reject is written per MsgSeqNum: when that
  delivery also rejects and a Reject for the same number was already written, no second Reject is written. *(Ruling R19:)* the receipt sub-arm's
  claim (one site for its four callers: Arm B (rows D5, F1), the gap deadline (D8a, D8b), the knob-off arm (E1) and the
  PossDup arm (E2-upper)) reads the veto too: no reset at the sub-arm's reset
  point, and the veto's Reject follows the sub-arm's Logout, ahead of any Reject of the frame's own `fromAdmin`. A throw ends the session with
  `app_callback_threw`, with no ResendRequest and no Logout written. No reset owed by a claim survives a
  `close(terminal)`, an `Engine::stop()` or the transport's end into a later connection. *(Rulings R23 to R26, re-keyed by ruling R27:)* a reset
  or a Reject owed by a claim is made only if the claiming Logout got its MsgSeqNum. One that got it resets, or is
  followed by the vetoed mark's Reject, whatever happens to it after (a store or write failure, an unanswered Logout,
  the cut route), except where `close()`'s reset wait expires first (B-104-2's bound; B-104-1's "a receipt `close()`
  could not wait for"; data-model E-13, "What follows"); one that never got it makes no reset and writes no Reject: its `toAdmin` threw, its number could not
  be assigned, the replay gate refused it, its build failed, a timer won before the assignment and the writer never assigned, or, for a
  `close(graceful)` escalated before phase 1 started, no Logout was begun. *(Ruling R28 (3):)* a reset or Reject owed
  for a Logout in flight is settled only once that Logout's writer has assigned its number or failed before assigning,
  by that writer's own completion or by the `close()` that joins it; no other ending, `close(graceful)` included,
  discards it while that writer is unresolved. When `close(graceful)`'s grace ends its wait first, the transport is
  closed: a reset that becomes due when the writer later assigns is still made, and the vetoed mark's Reject is not
  written. This holds whichever Logout acknowledged the
  claim (`close(graceful)`'s own, the liveness give-up's Logout that a `close(graceful)` waits for, a later frame's
  ending Logout, or the one in flight at the bound's refused claim), since the Reject follows a written Logout (plan
  I-3); where the writer returned an error, the session ends with it, as R2 has for a throw. *(Ruling R20:)* the claims at
  `close(terminal)` and in `Engine::stop()` read no veto, and the outcome is the same for a vetoed and an unvetoed mark:
  nothing written, no reset, no Reject. A vetoed mark ended by a terminal close, a stop, the transport's end or a silent
  ending therefore never gets its Reject, since those endings write nothing. No veto carries into a later connection: a
  claim reads the veto only after moving a pending mark (research decision D11).
- C-9.13 The C ABI: C-9.11 is unreachable (no C setter writes `validate_sequence_numbers`), and so are row E2-upper
  (C-9.11) and ruling R11's validation-off halves of rows D4 and D7 (C-4.1, C-9.7); C-9.6's receipt and its immediate
  acknowledgement (rows D10 and D9) add a parse on routes a C session reaches, so ruling R4's check covers them (plan
  U-3).
