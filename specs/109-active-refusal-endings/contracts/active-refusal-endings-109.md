# Contract: 109 — what a peer, an application, an operator and a caller observe

"N" is NextNumIn when the frame arrives. "The wait" is 105's: the peer's Logout, bounded by `logout_disconnect_timeout_ms`. Order: the spec's Precedence table. X-1 to X-9 are the spec's "Exceptions that apply throughout" and qualify every clause here. Cells are proposed names in ctest `session_109_tests` unless noted; "both" means with and without a validator.

## C-1. Endings (FR-001, FR-002, FR-006, FR-008, FR-009, FR-012)

| # | Frame in Active | Text(58) | Then | Cell |
|---|---|---|---|---|
| C-1.1 | 34 absent, not a Logout | Received message without MsgSeqNum | the wait | `Refusal109.SeqNumAbsent_LogoutWithText` (both; a Reset-mode SequenceReset and a Logon among the types) |
| C-1.2 | 34 zero, 43 not Y, not a Logout | MsgSeqNum too low, expecting N but received 0 | the wait | `Refusal109.SeqNumZero_TooLowLogout` (both; sequence validation on and off) |
| C-1.2b | the same, past the resend gap deadline | ResendRequest unanswered, expecting MsgSeqNum N | the wait | `Refusal109.SeqNumZero_AtGapDeadline` (FIXT.1.1, `session_status_on_too_low_logout` on, two runs with a gap open: before the deadline C-1.2's Logout with 1409=9; past it this one, without 1409) |
| C-1.2a | 34 zero, 43=Y | none, or stage 1's Reject when 122 is absent, empty or not a time | stays Active; ignored or redelivered, N kept; a 122 later than 52, or an expired gap, ends the session as for any possible duplicate | `Refusal109.SeqNumZero_PossDup` (122 valid and absent; redelivery and sequence validation on and off) |
| C-1.3 | a Logout, 34 absent / zero / unreadable | C-1.1's / C-1.2's / MsgSeqNum is empty or not a number | the close, no wait | `Refusal109.LogoutUnusableSeqNum_OneReply` |
| C-1.4 | a second Logon, 43 not Y | Logon received while logged on | the wait | `Refusal109.SecondLogon_SameLogoutAtAnyNumber` (N, above, below; with and without an Application; during a resend; with sequence validation off) |
| C-1.5 | the same with 141=Y | Resetting sequence numbers while logged on is not supported | the wait | `Refusal109.SecondLogonReset_NotSupported` |
| C-1.6 | a faulted Logon, a 34 from 1 to 4294967295 read first | C-1.4's | the wait | `Refusal109.FaultedLogon_LogoutWithText` (malformed tag; Length/Data) |
| C-1.6a | a faulted Logon, no such number read first | none: disregarded (092) | stays Active, N kept | `Refusal109.FaultedLogon_UnusableNumber_Disregarded` (35=A throughout; before the fault 34 is empty, `X`, `0` or `4294967296`, or the fault comes before any 34; nothing is written, and a valid message at N is then processed) |

For every row but C-1.2a and C-1.6a: one Logout, N kept live and stored, no reset on the frame's account. The refused frame reaches no callback; `toAdmin` sees the Logout, once; `onLogout` runs once, when the session leaves Active, as today. SessionStatus(1409)=9 goes with the Text "MsgSeqNum too low, ...", so with C-1.2 and with C-1.3 for 34 zero, where the option asks for it; no other Text here carries 1409. With a too-high mark pending the Logout is the reply to it, with no wait, and what the mark is owed runs once the Logout has a number (X-1; `Refusal109.EndingClaimsMark`). A Logout under X-7 is not written and the session still ends.

A `Session` whose `open()` was refused for want of a clock still takes frames (fixpp#762). A refusal ending then writes nothing, and the process survives it. Cell `Refusal109.RefusedOpen_NoClock_EndingsDoNotCrash` (34 absent; a Logout with `34=X`; each in its own child process).

No ending above and no Reject of C-2 adds a session event or a log record, a Logout of C-1.3 included: the too-low Logout, the silent endings and 108's Rejects leave none today (read in `send_ending_logout_`, `inbound_logout_leaf_`, `end_session_silently_` and `emit_session_reject_`). The records of existing steps stay: a claimed mark's reset that fails, and a Reject over the outbound ceiling. `Parity107.MsgSeqNumInvalid_SameReadingOnEveryRoute` reads the event for C-1.3.

## C-2. An unreadable 34 (FR-003, FR-004, FR-005)

- **C-2.1.** Reject for reason 4 when empty, 6 otherwise (`X`, `-5`, `+5`, `1.0`), naming tag 34, 45=0, shaped as 108's C-1 shapes every session Reject (X-6). With the stock dictionaries: from FIX.4.2 on 45, 371=34, 372, 373 and Text "Tag specified without a value" or "Incorrect data format for value"; on FIX.4.0 and FIX.4.1 45 and that Text followed by " (34)". Active; not processed: neither `fromAdmin` nor `fromApp` sees the frame, whatever its type; `toAdmin` sees the Reject, once. Both. Cell `Refusal109.SeqNumUnreadable_Reject` (FIX.4.1, FIX.4.4 and FIXT.1.1 among the sessions).
- **C-2.2.** With the switch true and C-3 allowing it, one is added to NextNumIn (X-3) before the Reject is written. Cell `Refusal109.Unreadable_AdvancePersistedBeforeReject`.
- **C-2.3.** The same when another check's Reject answers the frame: an empty other field, an absent 49, a stale 52, a wrong 56. Cell `Refusal109.Unreadable_OtherChecksReject_SameAdvance`.
- **C-2.4.** Never for 35=4, 35=A or a Logout. Cell `Refusal109.Unreadable_NeverAdvances`.
- **C-2.5.** With the switch false N is kept in every case, and with sequence validation on and no gap recorded, the next message opens one. Cell `Refusal109.SwitchOff_KeepsNumber`.
- **C-2.6.** At steps 5a to 5c and 10a-ii, past the resend gap deadline, a frame that will advance is Rejected; one that will not draws that deadline's Logout. Both judge the same 34 where the frame has two. Cells `Refusal109.Unreadable_AtGapDeadline`, `Refusal109.TwoSeqNums_DeadlineAndConsumeAgree` (a validating session, past the deadline, 43 not Y; the frame's 35 repeats with another value, so that the refusal names the first 34; `X` then N: the deadline's Logout; N then `X`: the Reject, 45=N, N + 1). Past the deadline these answers stay: a header fault's, a wrong BeginString's, a missing 34's, a stale 52's, a wrong 49's or 56's, a second Logon's (C-10) and that of a Logout whose unusable 34 is what refuses it; such a Logout without a 49 draws the deadline's Logout, with no wait. Cell `Refusal109.PastTheGapDeadline_OtherAnswersStay`.
- **C-2.7.** A failed persist: Disconnected, no Reject, `store_io_failure` or `store_cancelled`. N at 4294967295: Disconnected, nothing written, `store_seqnum_overflow` (success from the CompID check). When the persist returns, the Reject is withheld if the session has recorded Disconnected or fixpp's own Logout is in flight; a `close()` that has only begun does not withhold it. Cells `Refusal109.Unreadable_PersistFails`, `Refusal109.Unreadable_AtMaximum`, `Refusal109.Unreadable_HeldPersist_CloseBegins` (two runs, N + 1 in both: the persist held, `close(terminal)` begun, the persist released inside `onLogout`, as test_108's TerminalClose window does: no Reject; the persist held, `close(graceful)` begun and held in its flush, the persist released: the Reject, and after the flush `close()`'s one Logout).
- **C-2.8.** While fixpp's own Logout is on the wire: no Reject; for steps 5a to 6 and 10a-ii the advance stands, and a wrong CompID is absorbed with N kept (X-4). Cell `Refusal109.Unreadable_OwnLogoutOnWire`.
- **C-2.9.** An advance that passes a pending too-high Logout's number releases its acknowledgement. Cell `Refusal109.Unreadable_WakesMark`.
- **C-2.10.** In LogonReceived an unreadable 34 draws C-2.1's Reject with N kept; 34 absent, zero with 43=Y and overflowing, a faulted Logon and a second Logon are answered as on the base. Cell `Refusal109.LogonReceived_OnlyTheUnreadableReject`.

## C-3. When it advances (FR-017)

Suite `Refusal109AdvanceTable`. Every cell runs on a persistent store and reads the live and the stored number, equal at its start:

| Cell | Situation | N |
|---|---|---|
| `NoResend_Live` | no higher number seen, 43 not Y | +1 |
| `NoResend_PossDup` | the same, 43=Y; and a copy nobody asked for, after a finished resend and before the next new message | kept |
| `Resend_Live` | a gap open (by an ordinary number, and by an overflowing 34), 43 not Y; the resent N is then processed | kept |
| `Resend_PossDup` | a gap open, 43=Y | +1 |
| `ResentTail_TwoUnreadable_NothingLost` | research D3's trace: 15 reaches `fromApp` once, one ResendRequest in all | as traced |
| `TailLive_Kept` | NextNumIn at the frame that opened the gap, a live unreadable frame, then the resent one processed | kept |
| `LogonAbove789` | the Logon tolerated under 789 (both roles), a live unreadable frame before the peer's resend | kept |
| `LogonAbove789_ValidationOff_Advances` | the same with sequence validation off | +1 |
| `ValidationOff_PossDup_Kept` | the same Logon, sequence validation off, then an unreadable 43=Y frame, then live 1 | kept at 1; live 1 is processed |
| `UnaskedResetAck_AboveOne_Kept` | an unasked 141=Y acknowledgement at 34=5, then a live unreadable frame | kept at 1 |
| `GarbledThenUnreadable_VanishedLost` | N garbled so that the arm itself disregards it (its third field is not 35), then a live unreadable frame: the disclosed loss; with the switch false, both are asked for | +1; kept |
| `SwitchOff_ValidationOff_NothingAsked` | the switch and sequence validation off, a live unreadable frame at 2, then live 3 | kept at 2; 3 reaches `fromApp`, and no ResendRequest is written |
| `FirstAfterResend_Advances` | live 13 opens the gap at 10, the resend finishes, live 14 unreadable | +1; live 15 is in sequence |
| `SecondGap_ResentAdvances` | the same resend finished, live 14 processed, live 16 opens a gap, resent 15 unreadable | +1; resent 16 is processed |
| `SequenceReset_ThenNew_Advances` | live 16 opens the gap at 10, a Reset-mode SequenceReset to 20, live 20 unreadable | +1; live 21 is in sequence |
| `KeptWithoutANumber_Counts` | N is 2: live 3 opens the gap, live 4 unreadable and kept, resent 2 and 3, resent 4 unreadable; again with live 2 carrying `34=0` and no 56, then resent 2 unreadable | +1 each time: 5, and 3 |
| `KeptWithoutANumber_ValidationOff_Advances` | the Logon of `LogonAbove789`, sequence validation off, live 1 carrying `34=0` and no 56, then a live unreadable frame | kept at 1, then +1; live 2 is then processed |
| `NextConnection_StartsClear` | a gap left open, an unreadable live frame kept and the place lost; a reconnect whose Logon resets both numbers, so N is 2; live 2 unreadable, live 4 opens a gap, resent 3 unreadable | +1 each time; resent 4 is processed |

Where fixpp has lost count, the number is kept (traces: research D3). In `GarbledInOverlap_Kept`, `NewAfterKeptNew_Kept`, `FirstAfterKeptLive_AskedFor` and `LogonAbove789_ThenRequest_Kept` NextNumIn ends the same with the defect in, so each MUST assert that the messages its result names reach `fromApp`, once each:

| Cell | Situation | Result |
|---|---|---|
| `UnreadableGapFill_ThenTwoUnreadable_Kept` | T-1; L-5 | the deadline's Logout names 10; 1. Good 11 is never passed |
| `OverlappingResends_KeptNotLost` | T-2, its GapFill with and without 43=Y | it names 12; good 17 is never passed |
| `OverlapPastHighest_KeptNotLost` | T-3 | it names 18; good 19 is never passed |
| `GarbledInOverlap_Kept` | L-1; again with resent 1 faulted before its 43 was read, and consumed | 4 reaches `fromApp`; N is 5 |
| `NewAfterKeptNew_Kept` | L-2 | 4 reaches `fromApp`; N is 5 |
| `FirstAfterKeptLive_AskedFor` | live 16 opens the gap at 10, live 17 unreadable and kept, 10 to 17 resent; live 18 unreadable; live 19 | 18 is kept, 19 draws a ResendRequest from 18; resent 18 and 19 reach `fromApp` |
| `RejectedAboveN_ThenUnreadable_Kept` | L-3; again with live 2 faulted after its 34; again with live 2 carrying `34=0` and no 56 | N stays 1; the next readable message draws a ResendRequest from 1 |
| `RejectedResent_ThenUnreadable_Kept` | L-4; again with 2 faulted after its 34 and before its 43 | the deadline's Logout names 1 |
| `CountedUnreadable_RestoresNoCount` | live 2 opens the gap at 1, live 3 garbled, resent 1 and 2, live 4 unreadable (counted as 3: the disclosed loss), live 5 opens a gap, resent 3 and 4 unreadable | the Logout names 4; good 5 is never passed |
| `TwoSeqNums_CountedAsUnreadable` | the previous cell on a validating session, live 4 carrying `34=X`, then `34=4`, and a second 35 with another value; its Reject names 35 and has 45=0 | the same |
| `ResentOpensGap_Kept` | nothing missing, a readable 43=Y frame at N + 2, then an unreadable 43=Y one | kept |
| `SequenceReset_RestoresNoCount` | live 16 opens the gap at 10, a Reset-mode SequenceReset to 20, live 21 opens a gap, resent 20 unreadable | kept at 20 |
| `LogonAbove789_ThenRequest_Kept` | a Logon at 2 tolerated under 789 with N = 1, live 3 draws a ResendRequest, the proactive resend is processed; the asked-for one repeats 1, unreadable | kept at 3; good 3 then reaches `fromApp` |
| `ResetBeforeTheAnswer_Kept` | N is 1: live 2, a Reset-mode SequenceReset to 3, live 3, live 4 garbled, live 5, resent 1 unreadable | kept at 4 |
| `LostPlace_OutlivesTheNextNew` | N is 1: live 2, resent 1, live 3, resent 2, live 4, resent 2 to 4, live 5, live 6 garbled, live 7, resent 3 unreadable | kept at 6 |
| `ResentOpensGap_NewKept` | N is 1: a readable 43=Y frame at 3, then a new unreadable 4 | kept at 1 |
| `EndingFrame_StillCounts` | N is 1: a second Logon at 2 draws its Logout, then a live unreadable 3 during the wait | kept at 1, live and stored |
| `WrongBeginString_StillMissing` | N is 2: a live frame with a wrong BeginString and 34=4 (NextNumIn becomes 3), then a live unreadable 5 during the wait | kept at 3, live and stored |
| `WrongBeginString_DuringAResend` | N is 1: live 2 opens the gap, live 3 has a wrong BeginString (NextNumIn becomes 2), then resent 1 unreadable during the wait | kept at 2, live and stored |
| `HighestAtMaximum_DoesNotWrap` | N is 2: live 4294967295 opens the gap, live 3 unreadable, resent 2 unreadable, resent 3; again with resent 2 and 3 and live 4 processed, live 5 garbled, live 6 unreadable | resent 3 reaches `fromApp`, N is 4; kept at 5 |
| `OverflowDuringAGap_HighestKept` | N is 1: live 5 opens the gap, a live overflowing 34 (counted as 2), resent 1 and 2, live 7 unreadable, resent 3 | kept at 3; resent 3 reaches `fromApp` |
| `ReadableAboveAfterKeptNew_StillKept` | N is 1: live 2 opens the gap, live 3 unreadable, live 4, resent 1 to 4, live 5 unreadable, live 6 | kept at 5; 6 draws a ResendRequest from 5 |
| `LostPlace_OutlivesEveryRow` | N is 1 and resent 3 opens the gap; then, one in each run, live 2 faulted after its 34, resent 2 out of sequence, live 2 with a wrong BeginString (NextNumIn becomes 2); then a resent unreadable frame | kept at 1, 1 and 2 |

## C-4. Above 32 bits (FR-007; S3c-R5)

- **C-4.1.** With sequence validation on, 34=4294967296 draws a ResendRequest from N; the session stays Active; message N closes the gap. With it off the frame is handled as any other above N (X-2). Cell `Refusal109.SeqNumOverflow_TooHigh_GapCloses`.
- **C-4.2.** On a Logout: 103's too-high Logout, acknowledged when NextNumIn passes N + 1 or at its bound, or at once where 103 does so today (a timeout of 0, no clock, a Logout of fixpp's own in flight, a close or stop begun). Cell `Refusal109.SeqNumOverflow_Logout`, four runs: no gap; a gap open (still pending until N + 1 is passed or the bound); sequence validation off, 43=Y and a valid 122 (the reply and `fromAdmin`); an earlier, vetoed mark pending and the gap deadline past (one Logout, no second `fromAdmin`, and the owed Reject with the earlier Logout's number in 45; `logout_disconnect_timeout_ms` is set longer than the gap deadline). A vetoing `fromAdmin`'s Reject quotes N + 1 in 45 where this Logout set the mark, else 0; an owed Reject quotes the number of the mark it answers.
- **C-4.3.** On a Logout that ends an open wait: today's ending, no `fromAdmin`, no reset. Cell `Refusal109.SeqNumOverflow_EndsWait_Unchanged`.

## C-5. A second Logon with 43=Y (FR-010)

Above N while the session's resend flag (`is_awaiting_resend()`, not FR-017's wider reading) is clear it opens a gap, before stage 1 (sequence validation on). Otherwise 108's stage-1 Rejects apply first; then at N it is consumed and stored, and off N it is ignored, with `redeliver_poss_dup` on too, unless the gap deadline has passed (X-5). Past that deadline a frame stage 1 would Reject for its 122 or 52 draws the deadline's Logout instead, at N too; a 122 later than 52 keeps stage 1's ending. No callback on any route. Cell `Refusal109.PossDupLogon_SequenceOnly`. The cell runs above N with 122 absent, both with the flag set (stage 1's Reject) and with it cleared in the tail of a resend (a ResendRequest and no Reject).

## C-6. A 112 never sent (FR-011)

With a TestRequest pending the session stays Active and the TestRequest stays pending, on four routes: in sequence (consumed and stored, `fromAdmin` once), opening a gap (its ResendRequest goes out), during a resend, out of sequence with validation off. On the last three it reaches no `fromAdmin`, as today. The give-up is unchanged and names the pending id. Cells `Refusal109UnknownTestReqId.*`.

## C-7. While fixpp's own Logout is on the wire (FR-013)

- **C-7.1.** In `close()`'s phase 1, a non-Logout frame of C-1, a too-low frame, a late-OrigSendingTime frame or one past the gap deadline writes no Logout and ends nothing. `close()` writes one Logout, then returns at the peer's Logout or its timeout. Cells `Refusal109CloseLogoutInFlight.*`; `Lo2` in ctest for test_103.
- **C-7.2.** `close()`'s return code does not change; it can return later than before. Its Logout exchange is bounded by `logout_disconnect_timeout_ms`; the teardown after it is as today.
- **C-7.3.** A Logout with an unusable 34 in phase 1 ends the session at once, with nothing more written. Cell `Refusal109CloseLogoutInFlight.PeerLogoutUnusable_EndsClose`. While the liveness give-up's Logout is being written it is absorbed, or, with `logout_disconnect_timeout_ms` 0, ends the session at the frame; nothing more is written, both as today (C-10's give-up window).
- **C-7.4.** During an armed wait the same frames are absorbed, as today, except a second Logon, which is absorbed where it was delivered or drew a ResendRequest.
- **C-7.5.** After `close()` has begun and before its Logout: a frame other than a Logout that would draw an ending ends the session with no Logout written, as a too-low frame does today. A Reject is still written there (C-2.7). A Logout with an unusable 34 draws its one reply, and `close()` then writes none. Cell `Refusal109CloseLogoutInFlight.PeerLogoutUnusable_BeforePhase1_OneReply` (`close()` held in its flush): one Logout, one outbound number, N kept, no `fromAdmin`, no reset. Cell for the first sentence: `Refusal109CloseLogoutInFlight.EndingFrame_BeforePhase1_NoLogout` (the same hold; 34 zero and a too-low frame): Disconnected at the frame, no Logout written, N kept.
- **C-7.6.** Which of the peer's Logouts end `close()`. In LogoutSent, any Logout the session can read. In phase 1, every one but: one it cannot read; a wrong BeginString, 49 or 56 (absorbed); and, unless the gap deadline answers it, an absent 49 or 56, a validating session's refusal, 43=Y below N with a 122 that stage 1 accepts, and 43=Y that stage 1 refuses for an absent, empty or malformed 122 or 52. Sequence validation on and off. Cell `Refusal109CloseLogoutInFlight.PeerLogout_RefusedOrIgnored_CloseWaits`.

## C-8. The switch (FR-004, FR-018)

- **C-8.1.** C++ and TOML; default true. A session copies its configuration when it is created and reads the switch from that copy, so a later change to the caller's `SessionConfig` does not reach it. The TOML key behaves as `session_status_on_too_low_logout` and the other bool scalars do (read in `map_scalars`, `merge_defaults` and `recognize_keys`): absent, the default; in `[default]`, inherited by every session that has no key of its own; a value that is not a boolean is ignored with no diagnostic and leaves the default, also where `[default]` holds a boolean; a misspelt key is refused as unknown. Cell `Refusal109.Switch_TomlKey` (absent, set, inherited, not a boolean).
- **C-8.2 (S3c-R7).** `fixpp_error_t fixpp_session_config_set_advance_on_unreadable_seqnum(fixpp_session_config_t* cfg, bool advance)`: `FIXPP_ERR_OK`, or `FIXPP_ERR_NULL_HANDLE` for a null `cfg`; single-thread. As its siblings it writes the builder only: it takes effect for a session opened from that builder afterwards. `fixpp_session_open` copies the configuration and consumes the builder on success (a refused open leaves it usable), so no call changes a session that exists. Its text gives the usual case and names B-109-2 for the rule; it does not reuse the 1.12 clause's "a resend is outstanding", which ends earlier. Cells `CapiConfigBuilders.*`, and `Capi109.Switch_BothSettings` over a live session.
- **C-8.3.** Python `session_config_set_advance_on_unreadable_seqnum`. The exact-set import test names it, and one round trip drives it.

## C-9. C ABI 1.23 (FR-015)

BREAKING. One added symbol (C-8.2); no existing symbol, signature, type or code changes. Clauses in `session.h`:

| Function | What moves |
|---|---|
| `fixpp_session_register_callback` | a second Logon is no longer delivered |
| `fixpp_session_is_established` | true during the wait of C-1.1, C-1.2 and C-1.4 to C-1.6; C-2, C-4 and C-6 say what an unreadable or overflowing 34 and an unknown 112 do |
| `fixpp_session_send`, `fixpp_session_register_send_callback` | refused during those waits |
| `fixpp_session_close` | C-7.1 and C-7.2 |
| `fixpp_session_config_set_validate_inbound_messages` | an empty or malformed 34 now advances by default |

Sentences of 1.10, 1.12, 1.18 and 1.21 that become false are amended in place with the version that changed them, in `version.h` and at each repeat in `session.h` (recipe: `git grep -nE 'TestReqID|keeps its silent ending|MsgSeqNum\(34\) excepted|faulty Logon|no Reject and no Logout' -- include/fix/c_api`). The 1.21 clauses are qualified for a frame that has no MsgSeqNum(34) and is not a Logout, which step 4b takes first: the one on a missing 49 or 56, the one on a 49 or 56 that is present but wrong, those on an empty value, and the one on an inbound Reject's SendingTime check, in `session.h` and `version.h` (recipe: `git grep -nF '1.21' -- include/fix/c_api`, each clause read for such a frame). The one on a Logout with 43=Y and a bad 52 points to the 1.23 clause. Both version pins in `version_test.cpp` move: `CApiVersionIsExactly_*` and `CompositeMacroValue`. Cells `Capi109.*`: the second Logon (callback not invoked, the peer reads the Logout), an unreadable 34, an unknown 112, a close with a late frame.

## C-10. Precedence

One suite, `Refusal109Order`, with a cell for each row of the spec's "Pairs whose answer moves" and each sentence of "Pairs that do not move", both where the answer can differ, plus a window dimension (none; an armed wait; `close()`'s phase 1) for every row whose last column differs. Two rows are past the resend gap deadline, `SecondLogon_SeqNumUnreadable_Validating_PastTheGapDeadline` and `SecondLogon_No49_PastTheGapDeadline`: a second Logon that the gate or step 5c refuses draws that deadline's Logout, at N too. In both windows nothing is written at the frame, no frame reaches `fromApp`, and a pending TestRequest stays pending. A Logout with an unusable 34 also runs while the liveness give-up's Logout is held in its store call, with `logout_disconnect_timeout_ms` set and with it 0 (controls).

## C-11. Only valid frames (SC-007)

Cell `Refusal109.ValidFrames_SameBytes`, a control: on the mock clock, a TestRequest, a Heartbeat that answers fixpp's TestRequest, a message that opens a gap, the resent messages, and a Logout at NextNumIn. Every frame fixpp writes after its Logon equals a literal, whole.
