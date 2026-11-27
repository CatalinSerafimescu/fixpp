# Contract: 107 — what a peer, an operator and a caller observe

Scope: a peer Logout (35=5) received after Active with MsgSeqNum(34) below NextNumIn, PossDupFlag(43) not `Y`, sequence
validation on, and no ending wait of fixpp's armed (data-model E-1). "The route" below means that frame's handling. Ruling
R5 (2026-11-27) adds neighbours, stated in C-9: the too-high Logout at the gap deadline (E-1b) and E-1's frame with
fixpp's own ending wait armed (E-7).
QuickFIX readings: C++ `v1.16.0`, QuickFIX/J `QFJ_RELEASE_3_0_2`, QuickFIX/Go `v0.9.12` (research.md, "The engines").

## C-1. The wire is unchanged (FR-001, SC-003)

- C-1.1 Exactly one Logout is written for the frame, with Text(58) "MsgSeqNum too low, expecting N but received M" (N
  the NextNumIn the frame was checked against, M its MsgSeqNum as parsed); no Text-less reply Logout. While a resend is
  outstanding and its deadline has passed, the one Logout is the deadline's, with its Text(58) (B-537-2).
- C-1.2 No wait follows; the connection closes after that write, at the frame's exit (B-105-2's exception).
- C-1.3 No SessionStatus(1409) (FR-005; fixpp#734).
- C-1.4 A rejecting `fromAdmin` adds one Reject after the Logout (C-3.2); nothing else is written after the Logout.
- C-1.5 A Logout that does not fit its buffer is not written; the session still ends and C-2 still holds.

## C-2. The numbers (FR-002, FR-003, SC-001, SC-002)

- C-2.1 With `reset_on_logout` set, the stored and in-memory numbers are reset to their initial values before the peer
  reads the end of the connection, unless `fromAdmin` rejected or threw, the frame's late parse failed, or the Logout's
  `toAdmin` threw or its number could not be assigned. A Logout that does not fit, or whose store or write failed, still
  resets (B-104-1's reply endings).
- C-2.2 Without the knob the numbers are those after the Logout's number was consumed: NextNumIn unchanged, NextNumOut
  one past the Logout (and past the Reject of C-3.2, when written).
- C-2.3 NextNumIn is never advanced by the frame.
- C-2.4 The same frame gives the same stored numbers, and the same `fromAdmin` count, whether or not an ending wait was
  armed or the gap deadline had passed (SC-002, ruling R5).
- C-2.5 A `close()` begun between the frame's receipt and its reset point waits for the reset, bounded as B-104-2 states.

## C-3. The callbacks (FR-004)

- C-3.1 `fromAdmin` is called once with the frame, after the Logout's write and while the session is still established,
  with or without the knob. A send made from inside it is refused with `session_invalid_state_for_send`.
- C-3.2 `fromAdmin` returns an error: one Reject (35=3), RefSeqNum(45) M, after the Logout; no reset; the session ends.
- C-3.3 `fromAdmin` throws: the session ends with `app_callback_threw` (a direct caller of `on_inbound_frame` reads it); no
  Reject, no reset.
- C-3.4 `onLogout` fires once, after `fromAdmin`, and sees the numbers from before the reset.
- C-3.5 The `sequence_numbers_reset{by_peer_request = false}` event is emitted once, after the Logout and before
  `fromAdmin`, with or without the knob, as on every other acknowledged peer Logout (B-104-1).

## C-4. Unchanged routes (FR-006, SC-004)

- C-4.1 A Logout with PossDupFlag(43)=Y: the PossDup stage's dispositions.
- C-4.2 `validate_sequence_numbers` off: `fromAdmin`, the session stays established.
- C-4.3 An ending wait armed: the wait ends, the reset under the knob; `fromAdmin` only at NextNumIn and for E-1's frame
  (C-9.2); a frame above NextNumIn, with 43=Y or with validation off draws none, as today.
- C-4.4 LogoutSent and LogonSent: as B-104-1.
- C-4.5 A too-high Logout before the gap deadline (103's mark or acknowledgement); a PossDup Logout at the gap deadline; a
  Logout failing the SendingTime, CompID or validate checks.

## C-5. Surfaces (D6)

- C-5.1 C ABI: unchanged, 1.19. A C session cannot set `reset_on_logout` and has the default `fromAdmin`, so C-2.1 and
  C-3 do not reach it; C-1 holds for it unchanged.
- C-5.2 C++: no public change. TOML: `reset_on_logout` (existing) reaches C-2.1. Python: unchanged.

## C-6. Errors and records

No new error code and no new log record. The reset unit's failure records are the existing ones (104 RT-4).

## C-7. Against QuickFIX

| Observable | fixpp 107 | QuickFIX C++ | QuickFIX/J | QuickFIX/Go |
|---|---|---|---|---|
| Sequence check on the Logout | applied: too low ends the session (FIX-SL §4.8.1) | skipped | skipped | skipped |
| Reply | the too-low Logout with Text (FIX-SL §4.8.1, FIX-TC 2(c)) | plain Logout | plain Logout | plain Logout |
| SessionStatus(1409)=9 | not sent (FR-005, fixpp#734) | not sent | not sent | not sent |
| `fromAdmin` | called, after the reply's write | called, before the reply | called, before the reply | called, before the reply |
| `fromAdmin` rejects | a Reject after the Logout; the session ends; no reset | a Reject; the session stays logged on; no reply, no reset (`RejectLogon`: a Logout with its text, a disconnect) | a Reject; stays logged on; no reply, no reset (`RejectLogon`: a Logout, a disconnect) | a Reject; stays in session; NextNumIn advanced; no reply, no reset |
| `fromAdmin` throws | the session ends (`app_callback_threw`); no reset | propagates out of `Session::next`; no reply, no reset | rethrown by default (QFJ-572 option: Reject 373=99) | not applicable |
| NextNumIn | not advanced | advanced | advanced only when in sequence (QFJ-750) | not advanced |
| ResetOnLogout | reset | reset | reset | reset |
| Connection | closed after the write, no wait | closed | closed | closed |
| A too-high Logout at the gap deadline (C-9.1) | the deadline's Logout with its Text; reset under the knob; no `fromAdmin` (103 Risk R8) | no gap deadline; plain reply, `fromAdmin` before it, reset | the same | the same |
| E-1's frame with the engine's own Logout already sent (C-9.2) | `fromAdmin` after fixpp's Logout; no reply; reset under the knob | `fromAdmin` (`verify` before the `sentLogout` test); no reply; reset | the same (`isLogoutSent`) | the same (`logoutState` delegates to `inSession`) |

Notes on the rows:
- The reply and the termination after a rejecting `fromAdmin` are the FIX documents' (owner rule, step 1).
- `fromAdmin`'s position is research D2's choice (OR-1): QuickFIX's order would let a send from `fromAdmin` precede the
  ending Logout, and would make a throwing `fromAdmin` write after the throw.

## C-8. Disclosed

- C-8.1 *(withdrawn by ruling R5: the armed route's `fromAdmin` is C-9.2.)*
- C-8.2 *(withdrawn by ruling R5: the too-high Logout at the gap deadline resets, C-9.1.)*
- C-8.3 A too-high peer Logout reaches no `fromAdmin` on any route (B-103-7, 103 Risk R8), where all three engines call
  it (plan U-5).
- C-8.4 A PossDup Logout at the gap deadline, the Arm-D Logout after an OrigSendingTime Reject, and a too-high Logout whose
  mark another ending claims end the session with no reset (FR-006; 105 contract C-2.8; plan U-4).

## C-9. The routes ruling R5 adds (FR-008, FR-009)

- C-9.1 A peer Logout above NextNumIn, no 43=Y, validation on, meeting the gap deadline: the deadline's Logout (its
  Text(58), no Reject, no wait, the close after the write), the sequence-reset event with or without the knob,
  Disconnected with `onLogout` on the pre-reset numbers, and under `reset_on_logout` the reset before the peer reads EOF;
  NextNumIn not advanced; no `fromAdmin`. Its reply endings are C-2.1's.
- C-9.2 With fixpp's own ending wait armed after Active, E-1's frame (its MsgSeqNum(34) parses, is not 0, and is below
  NextNumIn): the wait ends, no reply is written, the event,
  `fromAdmin` once (after fixpp's own Logout, which is already on the wire), Disconnected, and under the knob the reset;
  NextNumIn not advanced. A rejecting `fromAdmin`: the armed in-sequence route's Reject disposition, no reset. A throw:
  `app_callback_threw`, no reset. A late parse failure: the close, no reset.
- C-9.3 The C ABI: C-9.1 is unobservable beyond C-1 (no `reset_on_logout` setter, the default `fromAdmin`); C-9.2 adds a
  parse, so ruling R4's check covers the armed route too (plan U-3).
