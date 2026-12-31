# Contract: 109 — what a peer, an application, an operator and a caller observe

"N" is NextNumIn when the frame arrives. "The wait" is 105's: the peer's Logout, bounded by `logout_disconnect_timeout_ms`. Order: the spec's Precedence table. Cells are proposed names in ctest `session_109_tests` unless noted; "both" means with and without a validator.

## C-1. Endings (FR-001, FR-002, FR-006, FR-008, FR-009, FR-012)

| # | Frame in Active | Text(58) | Then | Cell |
|---|---|---|---|---|
| C-1.1 | 34 absent, not a Logout | Received message without MsgSeqNum | the wait | `Refusal109.SeqNumAbsent_LogoutWithText` (both; a Reset-mode SequenceReset and a Logon among the types) |
| C-1.2 | 34 zero, 43 not Y, not a Logout | MsgSeqNum too low, expecting N but received 0 | the wait | `Refusal109.SeqNumZero_TooLowLogout` (both; sequence validation on and off) |
| C-1.3 | a Logout, 34 absent / zero / unreadable | C-1.1's / C-1.2's / MsgSeqNum is empty or not a number | the close, no wait | `Refusal109.LogoutUnusableSeqNum_OneReply` |
| C-1.4 | a second Logon, 43 not Y | Logon received while logged on | the wait | `Refusal109.SecondLogon_SameLogoutAtAnyNumber` (N, above, below; with and without an Application; during a resend) |
| C-1.5 | the same with 141=Y | Resetting sequence numbers while logged on is not supported | the wait | `Refusal109.SecondLogonReset_NotSupported` |
| C-1.6 | a faulted Logon, a usable 34 read first | C-1.4's | the wait | `Refusal109.FaultedLogon_LogoutWithText` (malformed tag; Length/Data) |

For every row: one Logout, N kept live and stored, no callback, no reset on the frame's account, `onLogout` once. A reset or Reject owed to an earlier too-high Logout still runs (`Refusal109.EndingClaimsMark`). A Logout that does not fit is not sent and the session still ends.

## C-2. An unreadable 34 (FR-003, FR-004, FR-005)

- **C-2.1.** Reject 373=4 when empty, 6 otherwise (`X`, `-5`, `+5`, `1.0`), 371=34, 45=0, 372; Active; not processed. Both. Cell `Refusal109.SeqNumUnreadable_Reject`.
- **C-2.2.** With the switch true and C-3 allowing it, NextNumIn is N + 1, stored before the Reject is written. Cell `Refusal109.Unreadable_AdvancePersistedBeforeReject`.
- **C-2.3.** The same when another check's Reject answers the frame: an empty other field, an absent 49, a stale 52, a wrong 56. Cell `Refusal109.Unreadable_OtherChecksReject_SameAdvance`.
- **C-2.4.** Never for 35=4, 35=A or a Logout. Cell `Refusal109.Unreadable_NeverAdvances`.
- **C-2.5.** With the switch false N is kept in every case, and the next message opens a gap. Cell `Refusal109.SwitchOff_KeepsNumber`.
- **C-2.6.** Past the resend gap deadline a frame that will advance is Rejected; one that will not draws that deadline's Logout. Cell `Refusal109.Unreadable_AtGapDeadline`.
- **C-2.7.** A failed persist: Disconnected, no Reject. N at 4294967295: Disconnected, nothing written, `store_seqnum_overflow`. Cells `Refusal109.Unreadable_PersistFails`, `Refusal109.Unreadable_AtMaximum`.
- **C-2.8.** While fixpp's own Logout is on the wire: no Reject; the advance stands. Cell `Refusal109.Unreadable_OwnLogoutOnWire`.
- **C-2.9.** An advance that passes a pending too-high Logout's number releases its acknowledgement. Cell `Refusal109.Unreadable_WakesMark`.

## C-3. When it advances (FR-017; S3c-R6, S3c-R8)

Suite `Refusal109AdvanceTable`, every cell reading the live and the stored number:

| Cell | Situation | N |
|---|---|---|
| `NoResend_Live` | no higher number seen, 43 not Y | +1 |
| `NoResend_PossDup` | the same, 43=Y | kept |
| `Resend_Live` | a gap open, 43 not Y; the resent N is then processed | kept |
| `Resend_PossDup` | a gap open, 43=Y | +1 |
| `ResentTail_TwoUnreadable_NothingLost` | research D3's trace: 15 reaches `fromApp` once, one ResendRequest in all | as traced |
| `TailLive_Kept` | NextNumIn at the frame that opened the gap, a live unreadable frame, then the resent one processed | kept |
| `LogonAbove789` | the Logon tolerated under 789, a live unreadable frame before the peer's resend | kept |
| `GarbledThenUnreadable_VanishedLost` | N garbled, then a live unreadable frame: the disclosed loss; with the switch false, both are asked for | +1; kept |
| `NextConnection_StartsClear` | a gap left open, a reconnect whose Logon resets both numbers, then a live unreadable frame at N | +1 |

## C-4. Above 32 bits (FR-007; S3c-R5)

- **C-4.1.** 34=4294967296 draws a ResendRequest from N; the session stays Active; message N closes the gap. Cell `Refusal109.SeqNumOverflow_TooHigh_GapCloses`.
- **C-4.2.** On a Logout: 103's too-high Logout, acknowledged when NextNumIn passes N + 1 or at its bound. Cell `Refusal109.SeqNumOverflow_Logout`. A vetoing `fromAdmin`'s Reject quotes N + 1 in 45.
- **C-4.3.** On a Logout that ends an open wait: today's ending, no `fromAdmin`, no reset. Cell `Refusal109.SeqNumOverflow_EndsWait_Unchanged`.

## C-5. A second Logon with 43=Y (FR-010)

At N it is consumed and stored; below it is ignored, with `redeliver_poss_dup` on too; above it opens a gap. No callback on any route. 108's stage-1 Rejects still apply. Cell `Refusal109.PossDupLogon_SequenceOnly`.

## C-6. A 112 never sent (FR-011)

With a TestRequest pending the session stays Active and the TestRequest stays pending, on four routes: in sequence (consumed and stored, `fromAdmin` once), opening a gap (its ResendRequest goes out), during a resend, out of sequence with validation off. The give-up is unchanged and names the pending id. Cells `Refusal109UnknownTestReqId.*`.

## C-7. While fixpp's own Logout is on the wire (FR-013)

- **C-7.1.** In `close()`'s phase 1, a non-Logout frame of C-1, a too-low frame, a late-OrigSendingTime frame or one past the gap deadline writes no Logout and ends nothing. `close()` writes one Logout, then returns at the peer's Logout or its timeout. Cells `Refusal109CloseLogoutInFlight.*`; `Lo2` in ctest for test_103.
- **C-7.2.** `close()`'s return code does not change; it can return later than before, never later than its timeout.
- **C-7.3.** A Logout with an unusable 34 in phase 1 ends the session at once, with nothing more written. Cell `Refusal109CloseLogoutInFlight.PeerLogoutUnusable_EndsClose`.
- **C-7.4.** During an armed wait the same frames are absorbed, as today, except a second Logon, which is absorbed where it was delivered or drew a ResendRequest.
- **C-7.5.** After `close()` has begun and before its Logout: the frame ends the session with nothing written, as a too-low frame does today.

## C-8. The switch (FR-004, FR-018)

- **C-8.1.** C++ and TOML; default true; a session reads it from its own configuration. Cell `Refusal109.Switch_TomlKey`.
- **C-8.2 (S3c-R7).** `fixpp_error_t fixpp_session_config_set_advance_on_unreadable_seqnum(fixpp_session_config_t* cfg, bool advance)`: `FIXPP_ERR_OK`, or `FIXPP_ERR_NULL_HANDLE` for a null `cfg`; single-thread. Cells `CapiConfigBuilders.*`, and `Capi109.Switch_BothSettings` over a live session.
- **C-8.3.** Python `session_config_set_advance_on_unreadable_seqnum`. The exact-set import test names it, and one round trip drives it.

## C-9. C ABI 1.22 (FR-015)

BREAKING. One added symbol (C-8.2); no existing symbol, signature, type or code changes. Clauses in `session.h`:

| Function | What moves |
|---|---|
| `fixpp_session_register_callback` | a second Logon is no longer delivered |
| `fixpp_session_is_established` | true during the wait of C-1.1, C-1.2 and C-1.4 to C-1.6; stays true after an unreadable or overflowing 34 and an unknown 112 |
| `fixpp_session_send`, `fixpp_session_register_send_callback` | refused during those waits |
| `fixpp_session_close` | C-7.1 and C-7.2 |
| `fixpp_session_config_set_validate_inbound_messages` | an empty or malformed 34 now advances by default |

Sentences of 1.12, 1.18 and 1.21 that become false are amended in place with the version that changed them, in `version.h` and at each repeat in `session.h` (recipe: `git grep -nE 'TestReqID|keeps its silent ending|faulty Logon' -- include/fix/c_api`). Cells `Capi109.*`: the second Logon (callback not invoked, the peer reads the Logout), an unreadable 34, an unknown 112, a close with a late frame.

## C-10. Precedence

One suite, `Refusal109Order`, with a cell for each row of the spec's "Pairs whose answer moves" and each sentence of "Pairs that do not move", both where the answer can differ, plus a window dimension (none; an armed wait; `close()`'s phase 1) for every row whose last column differs.
