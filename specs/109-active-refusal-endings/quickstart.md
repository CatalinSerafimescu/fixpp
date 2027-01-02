# Quickstart: validating 109

Run from the main checkout on `109-active-refusal-endings`. One build or `ctest` at a time. `$B` is the merge base in a scratch copy on `fixppbuild`. Each enumeration is a recipe: run it, do not trust a remembered list, and prove it can find its known positive first.

## 1. Censuses (before the first code change, again at the head)

In this table `\|` is Markdown's escape: type a plain `|`.

| # | Recipe | Read for | Known positive |
|---|---|---|---|
| C-1 | `git grep -nE 'send_ending_logout_\(\|end_session_silently_\(' -- src` | each caller, against data-model E-4 and E-5 | the identity arm |
| C-2 | `git grep -nE 'msg_seq_num\)' -- src/session/session.cpp` | a frame past Guard (4) that can overflow | `acknowledge_peer_logout_`'s read through `hdr->` |
| C-3 | `git grep -n 'consume_rejected_seqnum_(' -- src/session/session.cpp` | a frame whose 34 can be unreadable | `on_inbound_active_validate_failed_` |
| C-4 | `git grep -nE 'heartbeat\(0\|logout\(0\)\|(raw\|message\|frame\|msg\|pf)\([^;]*"[0-9A-Za-z]", 0\|34=0\|[Mm]sg_?[Ss]eq_?[Nn]um_?([Zz]ero\|[Ii]nvalid)\|kInvalidSeqs' -- tests` | an unusable 34 used as a stimulus | the `raw("0", 0` of `test_105_connection_close.cpp`, and the `heartbeat(0)` of `LogoutWait105.Absorbed_MsgSeqNumZero_ThenAppMessageAndPeerLogout` |
| C-5 | `git grep -nE '(Mismatch\|Other\|Unknown).*TestReqId\|TestReqId.*(Mismatch\|Other\|Unknown)\|earlier' -- tests` | a 112 never sent | `HeartbeatKnobOff105.UnknownTestReqId_NeitherAnswersNorEnds` |
| C-6 | `git grep -nE 'DupLogon\|FaultyLogon\|\.input = "Logon' -- tests` | a second Logon in Active | `Refusal108.Row24a_DupLogonWithApplication_LogoutNotDelivered`, and the `Logon 1137=9` row of `test_099_active_refusals.cpp` |
| C-7 | `git grep -nE 'hold_store_of\|hold_when' -- tests/session` | a non-Logout ending fed while another Logout is in flight | `Lo2` (its `arm_d` row) |

A grep cannot see every way to build a frame. The backstop is the full `ctest` of §6 with the code in place: each failure is read and named in tasks.

## 2. RED on the base

Every cell of contract C-1 to C-7 runs on `$B` and fails there for the reason its row gives. **Controls, green on both:** C-1.6a, C-2.1 for empty and `X` with a validator, C-4.3, C-7.3, C-7.4 but for the second Logon, C-7.5 for a zero 34 and a too-low frame, C-2.10 but for the unreadable 34, and `Refusal109AdvanceTable.NoResend_PossDup` and `Resend_Live` on their number alone, and the kept cells of C-3 on theirs (a validating session keeps it today). On a validating session C-2.4 and C-2.5 already hold for an empty or non-digit 34, so their RED is the session without a validator and `-5`. The switch does not exist on `$B`: cells reach it as 108's 1409 cells reach theirs, through the TOML key or a dependent `requires`.

## 3. Re-pinned cells

The spec's Test delta lists them. The expectation is edited in the commit before the code that moves it. `Lo2` for `ArmD`, `GapDeadline` and `TooLowFrame` takes the reading of its `SendingTimeFatal` row; its Arm D row still expects the Reject 10.

## 4. Re-targeted cells and their mutants

Each must be green on `$B` with the new stimulus **before** any code change, so that the change of stimulus is judged alone. Each mutant is applied in a scratch copy and must turn its cells RED.

| Cells | New stimulus | Mutant |
|---|---|---|
| `CallbackSend.OnLogoutAfterUnsentEndingLogoutStartsClose_*` | 34 zero with a peer CompID long enough that the ending Logout does not fit. Read the traces first: the leaf enters the ending write, so the bound's coroutine starts | `send_ending_logout_` does not record Disconnected when no wait was armed |
| the `_LiveWrite` cells of that row | the same; they also read one close of the transport, since a direct Session has no read pump to take the latch first (S3c-R30) | `close()` does not clear the owed connection end, and `release_connection_end_` without its lifecycle test. The mutant needs both halves |
| `ConnectionClose105.OnLogoutCallsClose_OneClose` | the same | the first row's |
| `ConnectionClose105Direct.DirectInitiator_EndingThenDriveReconnect_Reconnects` | the same, with `logout_disconnect_timeout_ms` 0, so that no bound is spawned; it also asserts that the transport is still open right before the later send | the refused send does not release the connection end |
| a NoApplication silent close, new beside the cell that now reads a Logout | the same, no Application | the first row's |
| `ConnectionClose105.EngineStopRacesEndingClose_OneClose` | the same | the first row's: the stop never begins |
| `TlsClose105.PumpSilentEnding_PeerReceivesCloseNotify` | a Heartbeat at 5 with NextNumOut set to 4294967295 through `seqnum_manager_test_access`, as `ConnectionClose105.PumpSilentEnding_ReplyLeafAssignFails_PeerSeesEofAtOnce` | `record_state_transition_` does not call `owe_connection_end_()` on the edge into Disconnected |
| `CallbackGuard.OnLogoutEnteredInsideToAppDies` (`FedFrame::msg_seq_num_zero` renamed for what it now is) | the same application frame at NextNumIn, with NextNumIn set to 4294967295 before the send whose `toApp` feeds it; read in a build with assertions | the lifecycle guard's assertion removed at `record_state_transition_`'s `onLogout` site |
| `ConnectionClose105.InsideClose_EndingDuringItsLogoutStore_NoSecondClose` | the peer's Logout with 34 zero | the latch's lifecycle term deleted (the cell's own guard); and FR-013's Logout exception deleted |
| `TooHighLogout107.SilentEndingWhilePending_NoOwedResetLater` | an in-sequence Heartbeat with NextNumIn set to 4294967295 through `seqnum_manager_test_access`. The store is not touched, so its expected numbers stand | the overflow ending runs the received-Logout reset when a mark is pending |
| `…SilentEndingWhilePending_{Unvetoed,Vetoed}_ReconnectInPlace_…` | the same | a claim that moved no mark reports the old mark's veto (vetoed arm) |

**Deleted, with the reason in the commit:** the three `LogoutWait105.Absorbed_TestReqIdMismatch…` cells. Nothing is left to absorb; the windows of `Refusal109Order` cover absorption by frames that still end a session. The "earlier id" seam checks go with their helpers, and the fuzz harness's whole 105 arm: reference, counter and `atexit` report.

**Re-run under their 108 mutants:** the thirteen test_108 rows with an unknown 112 as second fault. A row that stays green under its mutant takes another second fault that keeps what it reads: at NextNumIn, where the row reads "consumed", PossDup with a 122 later than its 52 (row E6a's shape), or the row is removed as that shape's duplicate; off NextNumIn, a too-low frame. Not a Logon, which is never consumed. In window B3 a too-low frame is absorbed as well, so there the row stays as it is where the same pair outside that window exists and its 108 mutant turns it RED; a row with no such twin gets one (S3c-R29).

**Superseded by M-3:** 108's M-42 (third arm) and M-44 (the wrong-BeginString instance) were killed by the Disconnected that `send_ending_logout_` recorded while `close()`'s Logout was being written. E-5 absorbs there, so both now survive; T013 records it.

## 5. Mutants of the new code

| # | Mutant | Must turn RED |
|---|---|---|
| M-1 | step 4b after the validate gate | `SeqNumAbsent_LogoutWithText`, validating |
| M-2 | step 8b after Guard (4) | `SecondLogon_SameLogoutAtAnyNumber` |
| M-3 | the absorb back to `ending_in_progress_()` | `Refusal109CloseLogoutInFlight.*` but its two `PeerLogoutUnusable_*` cells and `EndingFrame_BeforePhase1_NoLogout`, `Lo2` |
| M-4 | the absorb without its Logout exception | `PeerLogoutUnusable_EndsClose` |
| M-5 | a zero 34 sent through the out-of-sequence arm | `SeqNumZero_TooLowLogout`, validation off |
| M-6 | `rejected_seqnum_` not used by the gap deadline | `Unreadable_AtGapDeadline` |
| M-7 | the advance after the Reject | `Unreadable_AdvancePersistedBeforeReject` |
| M-8 | FR-017's predicate always true | `Resend_Live`, `NoResend_PossDup` |
| M-9 | "a resend outstanding" read from `is_awaiting_resend()` | `ResentTail_TwoUnreadable_NothingLost`, `TailLive_Kept`, `LogonAbove789` |
| M-10 | `begin_connection_` leaves one of E-7's members, each in turn | `NextConnection_StartsClear` |
| M-11 | an overflowing 34 as 4294967295 | `SeqNumOverflow_TooHigh_GapCloses` |
| M-12 | the switch ignored; the C setter a no-op | `SwitchOff_KeepsNumber`; `Capi109.Switch_BothSettings` |
| M-13a | step 8b without its 43 test | `PossDupLogon_SequenceOnly`, at N |
| M-13b | the possible-duplicate branch without 35=A | `PossDupLogon_SequenceOnly`, below N with redelivery |
| M-14a | the acceptor's `note_logon_place_` call removed | `LogonAbove789`, acceptor |
| M-14b | the initiator's call removed | `LogonAbove789`, initiator |
| M-14c | `note_logon_place_` does not write `last_new_message_` | `LogonAbove789_ThenRequest_Kept` |
| M-15 | an unknown 112 clears the pending TestRequest | `Refusal109UnknownTestReqId.*` |
| M-16 | step 2's test for a faulted Logon removed | `FaultedLogon_LogoutWithText` |
| M-17 | step 10a-iii without its 43 test only | `SeqNumZero_PossDup` |
| M-18 | the deadline judges the last 34 where the refusal names the first | `TwoSeqNums_DeadlineAndConsumeAgree` |
| M-19 | the sequence-validation test out of E-7's predicate | `LogonAbove789_ValidationOff_Advances` |
| M-20 | the initiator's call skipped for an unasked 141=Y acknowledgement | `UnaskedResetAck_AboveOne_Kept` |
| M-21 | W-3 writes nothing | `UnreadableGapFill_ThenTwoUnreadable_Kept`, `RejectedResent_ThenUnreadable_Kept` |
| M-22 | W-2 loses the place only for a resent frame | `OverlappingResends_KeptNotLost`, `GarbledInOverlap_Kept` |
| M-23 | W-2 judged after its own write, so that every gap loses the place | `ResentTail_TwoUnreadable_NothingLost` |
| M-24 | W-5 does not raise the highest number | `OverlapPastHighest_KeptNotLost` (names 17) |
| M-25 | W-5 writes `not_consumed` | `NewAfterKeptNew_Kept`, `FirstAfterKeptLive_AskedFor` |
| M-26 | W-2 does not raise the highest number; W-2 does not write `last_new_message_` | `Resend_Live`; `OverlappingResends_KeptNotLost` |
| M-27 | W-2 loses the place only when `last_new_message_` was not `consumed` | `ResentOpensGap_Kept` |
| M-28 | W-6 does not raise the highest number | `ResentTail_TwoUnreadable_NothingLost`, `RejectedAboveN_ThenUnreadable_Kept` |
| M-29 | W-4 never writes `consumed`; W-4 writes it for an unreadable frame too | `SecondGap_ResentAdvances`; `CountedUnreadable_RestoresNoCount` |
| M-30 | the guard writes nothing for a frame Rejected before Guard (4) | `RejectedAboveN_ThenUnreadable_Kept`, `RejectedResent_ThenUnreadable_Kept` |
| M-31 | a SequenceReset without 43=Y is new | `OverlappingResends_KeptNotLost` without 43=Y, `SequenceReset_RestoresNoCount` |
| M-32 | W-1 dropped, so that a faulted frame is new; W-1 writes nothing; W-1 does not write `resend_position_lost_` | `GarbledInOverlap_Kept` and `RejectedAboveN_ThenUnreadable_Kept`, their faulted runs; `RejectedResent_ThenUnreadable_Kept`, faulted run (2) |
| M-33 | the guard reads `hdr`'s 34 where the refusal names another | `TwoSeqNums_CountedAsUnreadable` |
| M-34 | a new unreadable message advances only when `last_new_message_` is `consumed` | `FirstAfterResend_Advances`, `SequenceReset_ThenNew_Advances` |
| M-35 | W-3 without its Reset-mode test | `ResetBeforeTheAnswer_Kept` (5) |
| M-36 | `resend_position_lost_` cleared when a new message is consumed | `LostPlace_OutlivesTheNextNew` (7) |
| M-37 | W-2 raises the highest number only for a new frame | `ResentOpensGap_NewKept` (2) |
| M-38 | the leaf's refused claim stops a reply too | `PeerLogoutUnusable_BeforePhase1_OneReply` |
| M-39 | the new classification without its Active test, once per class | `LogonReceived_OnlyTheUnreadableReject`. Three arms (a Logout with an unusable 34, 34=0 without 43=Y, a faulted Logon) are equivalent alone, since the Logout leaf writes in Active only, and are RED together with that mask removed (S3c-R36) |
| M-40 | the unreadable Reject only in Active | `LogonReceived_OnlyTheUnreadableReject` |
| M-41 | the guard writes nothing for a frame that starts an ending | `EndingFrame_StillCounts` (2) |
| M-42a to M-42c | one of D7's three sub-arm reads left as `parse_seqnum`, each in turn | the matching run of `SeqNumOverflow_Logout` |
| M-43 | W-0 without its "disregarded" test | `GarbledThenUnreadable_VanishedLost` |
| M-44 | a Rejected zero read as the number 0 | `RejectedAboveN_ThenUnreadable_Kept`, zero run (2) |
| M-45 | `moved` without its BeginString test | `WrongBeginString_StillMissing` (4) |
| M-46 | a frame refused for its BeginString does not set `resend_position_lost_` | `WrongBeginString_DuringAResend` (3) |
| M-47 | step 2's test for a faulted Logon without its number test | `FaultedLogon_UnusableNumber_Disregarded` |
| M-48 | the slow path's read after the persist removed; that read widened to `closing_or_stopped_()` | `Unreadable_HeldPersist_CloseBegins`, terminal run; graceful run |
| M-49 | E-4 without its deadline call | `SeqNumZero_AtGapDeadline`, second run |
| M-50 | the leaf writes an ending Logout that fixpp starts although `claim_ending_` refused it | `EndingFrame_BeforePhase1_NoLogout` |
| M-51 | W-5's raise without its cap | `HighestAtMaximum_DoesNotWrap` (run 1: 2 where 3 is due; run 2: 6 where 5 is due) |
| M-52 | the highest number assigned, not raised | `OverflowDuringAGap_HighestKept` (4 where 3 is due) |
| M-53 | `last_new_message_` assigned `not_consumed`, not raised to it | `ReadableAboveAfterKeptNew_StillKept` (6 where 5 is due) |
| M-54 | `resend_position_lost_` overwritten with `missed`: in W-1, in W-3, in the BeginString row, each in turn | `LostPlace_OutlivesEveryRow`, runs 1, 2 and 3 (2, 2 and 3 where 1, 1 and 2 are due) |
| M-55 | with sequence validation off the predicate is always true; or reads the members for 43=Y | `ValidationOff_PossDup_Kept` (2 where 1 is due), both arms |
| M-56 | Guard (4) opens a gap with sequence validation off; the switch ignored | `SwitchOff_ValidationOff_NothingAsked` (a ResendRequest from 2; 3 where 2 is due) |
| M-57 | the refusal ending's stamp without its null test | `RefusedOpen_NoClock_EndingsDoNotCrash`, both runs (the child ends by a signal) |
| M-58 | the identity arm's three reads of "fixpp's own Logout is on the wire" removed (one alone is not enough: the later ones absorb the frame too); LogoutSent takes only a Logout with the right CompIDs; with sequence validation off a 43=Y Logout below NextNumIn ends the session | `PeerLogout_RefusedOrIgnored_CloseWaits`, in turn: the runs with a wrong BeginString, 49 or 56, at the frame; the runs with a wrong or missing 49 or 56, in LogoutSent; 43=Y below NextNumIn with sequence validation off |
| M-59 | the early return of `inbound_place_note`'s destructor: without its `moved` test; without `!missed`; without `!opened`; and `judge_by_fault_ref()` ignored | in turn: `RejectedAboveN_ThenUnreadable_Kept`, `EndingFrame_StillCounts` and `WrongBeginString_StillMissing`; `SecondGap_ResentAdvances`; **none, see below**; `TwoSeqNums_CountedAsUnreadable` |
| M-60 | W-5 without its raise by one; without its raise to NextNumIn | `KeptWithoutANumber_Counts`, in turn: run 1 (4 where 5 is due); run 2 (2 where 3 is due) |
| M-61 | `on_inbound_active_validate_failed_` makes no deadline call for a Logon; the deadline's "will not advance" test without its Logon exclusion | the two `SecondLogon_*_PastTheGapDeadline` rows, `NoWindow`: both for the first; the one without a 49 for the second |
| M-62 | the deadline is called for every refusal ending; by the SendingTime arm and the identity arm first; by `dispose_unparseable_` first; `validate_failed` makes no deadline call for a Logout | `PastTheGapDeadline_OtherAnswersStay`, in turn: 34 absent and the Logout with 34=X; a wrong BeginString and the two refused rows; the header fault; the Logout without a 49 |
| M-63 | `validate_failed` answers the pending TestRequest when it withholds a Reject | `Refusal109Order.ArmedWait` and `.ClosePhase1`, row `SeqNumUnreadable_PendingTestReqId` |
| M-64 | step 8b lets a Logon above NextNumIn pass once a close has begun; lets any Logon pass then; the second, and the exit of a Logon at NextNumIn (`on_inbound_active_`, after the ResendRequest step) is taken out too | `Refusal109Order.ClosePhase1`, in turn: row `SecondLogon_AboveNextNumIn` (a ResendRequest at the frame); row `SecondLogon_AtNextNumIn` (NextNumIn); the same row (NextNumIn and `fromApp`) |
| M-65 | `unreadable_can_be_expected_` tests `last_new_message_` with sequence validation off too | `KeptWithoutANumber_ValidationOff_Advances` (1 where 2 is due) |
| M-66 | step 8b only with sequence validation on | `SecondLogon_SameLogoutAtAnyNumber` and `SecondLogonReset_NotSupported`, the scene with sequence validation off |

**M-59 without `!opened` stays green.** No frame both moves NextNumIn and opens a gap in an Active session. Only the too-high arm opens one (`grep -n 'enter_awaiting_resend(' src/session/session.cpp`), and it consumes nothing. The test stays because E-7 asks W-2 before W-4.

Leaving out W-6's write to `last_new_message_` has no mutant: the model found no loss without it, and it is kept so that the member means what its name says. Nor has W-0's test that the session is Active (once it is not, nothing reads the members before `begin_connection_` clears them), nor `note_logon_place_`'s own test (without it the first gap could lose the place, which only keeps more numbers).

**M-14a, M-14b and M-20** remove the same write on different routes, and the model has one receiver, so only the real cells tell them apart. Each cell drives its own Logon arm: `LogonAbove789` runs once as acceptor and once as initiator, 789 on, no 141; `UnaskedResetAck_AboveOne_Kept` is an initiator with 789 off. M-14a must turn only the acceptor run RED; M-14b the initiator run and the unasked cell; M-20 only the unasked cell.

## 6. Test scope

- **Targeted, per lane**: `ctest -L 109`, `-L 108`, `-L 107`, `-L 105` in debug; the binaries of §3 and §4; the `capi` and `config` binaries. Sanitizers: the 109 bucket and the touched binaries only; TSan repeats the `CloseLogoutInFlight` cells 50 times by binary.
- **Fuzz**: `fuzz_session_recovery_admin_parse`, 10 minutes under `linux-clang-asan`, with seeds for each class of 34 and the 105 arm gone.
- **MSVC**, before the first labelled push: the touched targets with `-k 0`, under the sandbox lock.
- **One full `ctest`** on `linux-clang-debug`, last. Every buildless Tier 1 step and the whole pytest suite, the wheel's import test included.

## 7. Benchmarks — **needs the owner's window first**

`scan_frame_header_bench` and `on_inbound_frame_bench`, `linux-clang-release`, base against head, A-B-A-B on one machine, at equal-length paths. Do not start either, not even as a trial, before the owner has given a window. A slowdown over +5 % goes to the owner.

## 8. Close-out checks

`tools/check_capi_freeze.sh`, `tools/check_capi_reentrancy.sh`, the symbol golden, `tools/check_line_citations.py --range origin/main..HEAD`, `check-comment-claims.py` on added comments. `git grep -nE 'test_request_id_floor_|is_earlier_test_req_id' ` finds nothing outside `specs/` and the historical record in `brain/failure-classes.md`.
