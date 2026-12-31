# Quickstart: validating 109

Run from the main checkout on `109-active-refusal-endings`. One build or `ctest` at a time. `$B` is the merge base in a scratch copy on `fixppbuild`. Each enumeration is a recipe: run it, do not trust a remembered list, and prove it can find its known positive first.

## 1. Censuses (before the first code change, again at the head)

In this table `\|` is Markdown's escape: type a plain `|`.

| # | Recipe | Read for | Known positive |
|---|---|---|---|
| C-1 | `git grep -nE 'send_ending_logout_\(\|end_session_silently_\(' -- src` | each caller, against data-model E-4 and E-5 | the identity arm |
| C-2 | `git grep -n 'parse_seqnum(hdr.msg_seq_num)' -- src/session/session.cpp` | a frame past Guard (4) that can overflow | the too-high Logout's call in `on_inbound_active_out_of_sequence_` |
| C-3 | `git grep -n 'consume_rejected_seqnum_(' -- src/session/session.cpp` | a frame whose 34 can be unreadable | `on_inbound_active_validate_failed_` |
| C-4 | `git grep -nE 'heartbeat\(0\|34=0\|MsgSeqNumZero' -- tests` | 34 zero used as a stimulus | `ConnectionClose105.OnLogoutCallsClose_OneClose` |
| C-5 | `git grep -nE 'TestReqId.*(Mismatch\|Other\|Unknown)\|earlier' -- tests` | a 112 never sent | `HeartbeatKnobOff105.MismatchedTestReqId_EndsAndCloses` |
| C-6 | `git grep -nE 'DupLogon\|FaultyLogon' -- tests` | a second Logon in Active | `Refusal108.Row24a_DupLogonWithApplication_DeliveredToFromApp` |
| C-7 | `git grep -nE 'hold_store_of\|hold_when' -- tests/session` | a non-Logout ending fed while another Logout is in flight | `Lo2` (its `arm_d` row) |

A grep cannot see every way to build a frame. The backstop is the full `ctest` of §5 with the code in place: each failure is read and named in tasks.

## 2. RED on the base

Every cell of contract C-1 to C-7 runs on `$B` and fails there for the reason its row gives. **Controls, green on both:** C-4.3, C-7.3, C-7.4 but for the second Logon, C-7.5 for a zero 34 and a too-low frame, and `Refusal109AdvanceTable.NoResend_PossDup` and `Resend_Live` on their number alone (a validating session keeps it today). On a validating session C-2.4 and C-2.5 already hold for an empty or non-digit 34, so their RED is the session without a validator and `-5`. The switch does not exist on `$B`: cells reach it as 108's 1409 cells reach theirs, through the TOML key or a dependent `requires`.

## 3. Re-pinned cells

The spec's Test delta lists them. The expectation is edited in the commit before the code that moves it. `Lo2` for `ArmD`, `GapDeadline` and `TooLowFrame` takes the reading of its `SendingTimeFatal` row; its Arm D row still expects the Reject 10.

## 4. Re-targeted cells and their mutants

Each must be green on `$B` with the new stimulus **before** any code change, so that the change of stimulus is judged alone. Each mutant is applied in a scratch copy and must turn its cells RED.

| Cells | New stimulus | Mutant |
|---|---|---|
| `CallbackSend.OnLogoutAfterMsgSeqNumZeroStartsClose_*` (renamed for what they now do) | 34 zero with a peer CompID long enough that the ending Logout does not fit. Read the traces first: the leaf enters the ending write, so the bound's coroutine starts | `send_ending_logout_` does not record Disconnected when no wait was armed |
| `ConnectionClose105.OnLogoutCallsClose_OneClose` | the same | `close()` does not clear the owed connection end |
| `ConnectionClose105.EngineStopRacesEndingClose_OneClose` | the same | the first row's: the stop never begins |
| `ConnectionClose105.InsideClose_EndingDuringItsLogoutStore_NoSecondClose` | the peer's Logout with 34 zero | the latch's lifecycle term deleted (the cell's own guard); and FR-013's Logout exception deleted |
| `TooHighLogout107.SilentEndingWhilePending_NoOwedResetLater` | an in-sequence Heartbeat with NextNumIn set to 4294967295 through `seqnum_manager_test_access`. The store is not touched, so its expected numbers stand | the overflow ending runs the received-Logout reset when a mark is pending |
| `…SilentEndingWhilePending_{Unvetoed,Vetoed}_ReconnectInPlace_…` | the same | a claim that moved no mark reports the old mark's veto (vetoed arm) |

**Deleted, with the reason in the commit:** the three `LogoutWait105.Absorbed_TestReqIdMismatch…` cells. Nothing is left to absorb; the windows of `Refusal109Order` cover absorption by frames that still end a session. The "earlier id" seam and fuzz checks go with their helpers.

**Re-run under their 108 mutants:** the thirteen test_108 rows with an unknown 112 as second fault. A row that stays green under its mutant takes a second Logon as its second fault instead.

## 5. Mutants of the new code

| # | Mutant | Must turn RED |
|---|---|---|
| M-1 | step 4b after the validate gate | `SeqNumAbsent_LogoutWithText`, validating |
| M-2 | step 8b after Guard (4) | `SecondLogon_SameLogoutAtAnyNumber` |
| M-3 | the absorb back to `ending_in_progress_()` | `Refusal109CloseLogoutInFlight.*`, `Lo2` |
| M-4 | the absorb without its Logout exception | `PeerLogoutUnusable_EndsClose` |
| M-5 | a zero 34 sent through the out-of-sequence arm | `SeqNumZero_TooLowLogout`, validation off |
| M-6 | `rejected_seqnum_` not used by the gap deadline | `Unreadable_AtGapDeadline` |
| M-7 | the advance after the Reject | `Unreadable_AdvancePersistedBeforeReject` |
| M-8 | FR-017's predicate always true | `Resend_Live`, `NoResend_PossDup` |
| M-9 | FR-017 read from `is_awaiting_resend()` | `ResentTail_TwoUnreadable_NothingLost`, `TailLive_Kept`, `LogonAbove789` |
| M-10 | `begin_connection_` does not clear the member | `NextConnection_StartsClear` |
| M-11 | an overflowing 34 as 4294967295 | `SeqNumOverflow_TooHigh_GapCloses` |
| M-12 | the switch ignored; the C setter a no-op | `SwitchOff_KeepsNumber`; `Capi109.Switch_BothSettings` |
| M-13 | step 8b without its 43 test; the possible-duplicate branch without 35=A | `PossDupLogon_SequenceOnly` |
| M-14 | the two 789 writers of the member removed | `LogonAbove789` |
| M-15 | an unknown 112 clears the pending TestRequest | `Refusal109UnknownTestReqId.*` |
| M-16 | step 2's test for a faulted Logon removed | `FaultedLogon_LogoutWithText` |

## 6. Test scope

- **Targeted, per lane**: `ctest -L 109`, `-L 108`, `-L 107`, `-L 105` in debug; the binaries of §3 and §4; the `capi` and `config` binaries. Sanitizers: the 109 bucket and the touched binaries only; TSan repeats the `CloseLogoutInFlight` cells 50 times by binary.
- **Fuzz**: `fuzz_session_recovery_admin_parse`, 10 minutes under `linux-clang-asan`, with seeds for each class of 34.
- **MSVC**, before the first labelled push: the touched targets with `-k 0`, under the sandbox lock.
- **One full `ctest`** on `linux-clang-debug`, last. Every buildless Tier 1 step and the whole pytest suite, the wheel's import test included.

## 7. Benchmarks — **needs the owner's window first**

`scan_frame_header_bench` and `on_inbound_frame_bench`, `linux-clang-release`, base against head, A-B-A-B on one machine, at equal-length paths. Do not start either, not even as a trial, before the owner has given a window. A slowdown over +5 % goes to the owner.

## 8. Close-out checks

`tools/check_capi_freeze.sh`, `tools/check_capi_reentrancy.sh`, the symbol golden, `tools/check_line_citations.py --range origin/main..HEAD`, `check-comment-claims.py` on added comments. `git grep -nE 'test_request_id_floor_|is_earlier_test_req_id' ` finds nothing outside `specs/`.
