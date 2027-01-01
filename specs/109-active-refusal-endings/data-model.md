# Data model: 109 — Active-state refusal endings

Names marked "proposed" are the implementer's to confirm; behaviour is not. Reasons: [research.md](research.md). What is observed: [the contract](contracts/active-refusal-endings-109.md). Steps not listed here are 108's E-1, unchanged.

## E-1. The Active arm's order

The spec's Precedence table is the order. Where each new step sits in `on_inbound_active_`:

| Step | Placed | Test | Goes to |
|---|---|---|---|
| 2 | in the fault branch, before `dispose_unparseable_` | Active, `fault_ref_msg_type` is A, `parse_seqnum(fault_ref_seq_num)` not 0 | E-4, `second_logon` |
| 4b | after the BeginString test | not `msg_seq_num_present`, MsgType not 5 | E-4, `seqnum_absent` |
| 8b | after the ending-response test | MsgType A, 43 not Y | E-4, `second_logon_reset` when 141 is Y, else `second_logon` |
| 10a | Guard (4), when `parse_seqnum` returned 0 | E-2's class | below |

At step 10a, in this order: a Logout with a 34 that is absent, unreadable or zero → E-4 `logout_unusable`; unreadable → the validate gate's slow path, 373 = 4 or 6, 371 = 34; zero with 43 not Y → E-4 `seqnum_zero`; zero with 43=Y → on, as 0; overflowing → on, as E-3's number.

LogonReceived shares one thing: an unreadable 34 on a frame other than a Logout is Rejected there too (steps 5a to 5c, 10a-ii), and NextNumIn is kept. Everything else is answered as before this feature, by the same step. So, of the frames that reach Guard (4), one whose 34 is absent, zero (whatever its 43) or overflowing, and a Logout with an unusable 34, end the session silently; a faulted Logon keeps 092's row; a second Logon takes today's dispatch. E-7's guard writes nothing there. The number is kept because a superseded Logon arm never reaches `note_logon_place_`.

## E-2. The class of an unusable 34

`classify_unusable_seqnum(std::string_view)` (proposed), called only when `parse_seqnum` gave 0: `unreadable_empty`, `unreadable_format` (any non-digit byte), `zero` (digits, value 0), `overflow` (digits, value above 4294967295). Absent is `FrameHeader::msg_seq_num_present` false; the scan tests the first 34 with its local `seen_34`, as before 109, and sets the bit beside it (S3c-R47). **Invariant:** the bit is set exactly when `fault_ref_seq_num` has been written; the fuzz harness checks it.

## E-3. `inbound_seqnum_(hdr)`

The number a frame past Guard (4) is ordered by: the parsed number; for an overflowing 34, NextNumIn + 1, or NextNumIn when that is 4294967295; 0 for zero. Used at Guard (4), and in `on_inbound_active_out_of_sequence_` (the too-high Logout's number, and the sequence-validation-off Logout test) and `on_inbound_active_too_low_logout_` (the claimed-mark test). Not used by `on_inbound_ending_response_`, the identity wait's end or LogoutSent (S3c-R5). RefSeqNum(45) keeps the parsed number, except on a mark's Reject (research D7).

## E-4. The refusal ending

`refusal_ending` (proposed): `seqnum_absent`, `seqnum_zero`, `logout_unusable`, `second_logon`, `second_logon_reset`. Sub-arm `on_inbound_active_refusal_ending_` (proposed):

`on_inbound_active_refusal_ending_` is awaited through the split macros, like every sub-arm, so a pending cancellation is not seen earlier than today.

1. `seqnum_zero` only: `resend_gap_deadline_`; when it fired, return its result.
2. The Text, composed in this frame (contract C-1's table). A zero 34 uses `write_too_low_text`, so 1409 follows it.
3. `send_ending_logout_`. The frame's MsgType decides reply or wait there, as for every ending.

No suspension before step 1 or 3, no advance, no callback, no claim of its own.

## E-5. `send_ending_logout_`'s absorb

Absorbs when `ending_in_progress_()`, or when MsgType is not 5 and `own_logout_on_the_wire_()`. The exit is today's (an `identity` claim handed in is dropped). Nothing else in the helper changes. For a non-Logout frame "another writer holds the Logout" can no longer reach the leaf; the test stays for a Logout.

## E-6. The number a Reject consumes

`rejected_seqnum_(raw_34, hdr)` (proposed), const, no suspension:

| 34 | Returns |
|---|---|
| a number other than 0 | it |
| unreadable, not a Logout, the switch true, the session Active, and E-7 | NextNumIn |
| anything else | 0 |

Callers: `on_inbound_active_validate_failed_`, `on_inbound_active_sending_time_reject_`, `on_inbound_active_identity_refused_` (its CompID branch), and `resend_gap_deadline_`'s "will not advance" test. `resend_gap_deadline_` takes an optional `raw_34`, by default `hdr.msg_seq_num`; `on_inbound_active_validate_failed_` passes the 34 its refusal names, and uses the same view for the consume and for 45. Each calls it after its last suspension before the consume; `check_inbound` tests the number again under its lock.

## E-7. When an unreadable frame can be the expected one (FR-017; S3c-R15, S3c-R18, S3c-R21, S3c-R22)

Three members of `Session` (proposed names), touched on the strand:

| Member | Values | Start |
|---|---|---|
| `highest_inbound_above_` | a `seqnum_t` | 0 |
| `last_new_message_` | `consumed`; `not_consumed`; `unreadable_kept` (not consumed, and an unreadable one was kept since the last consumed one) | `consumed` |
| `resend_position_lost_` | bool | false |

**This is the one statement of the rule; every other file refers to it.** `N` is NextNumIn, `highest`, `last_new` and `lost` the three members. `last_new` is ordered `consumed` < `not_consumed` < `unreadable_kept`.

```text
begin_connection_:
    highest = 0;  last_new = consumed;  lost = false

note_logon_place_(n):                       # n: the Logon's 34; after every reset and commit,
    if n >= N:                              # right before the arm records Active
        highest = n;  last_new = not_consumed

unreadable_can_be_expected_(f):             # const; asked only for a frame E-6 lets advance:
    if not validate_sequence_numbers:       # 34 unreadable, the switch on, not 35=5, 35=4 or 35=A
        return f.43 != Y
    if f.43 == Y:
        return N <= highest and not lost
    return N > highest and last_new != unreadable_kept

frame_start(f):
    n0 = N;  gap0 = is_awaiting_resend()

frame_end(f):                               # whatever sub-arm ran
    q      = f's number, n0 + 1 when it overflows (E-3), none when absent, unreadable or zero
    moved  = N != n0 and f did not fail the BeginString check   # that refusal adds 1 whatever f's 34 is
    opened = is_awaiting_resend() and not gap0
    resent = f.43 == Y or f.35 == 4
    missed = last_new != consumed           # read before any write below

    # disregarded: garbled, or a header fault with no usable 34 before it (092)
    if the session is not Active, or f was disregarded:                     # W-0
        return
    if f failed the BeginString check:                                      # then the row below as well
        lost = lost or missed
    if f has a header fault and no 43=Y was read before it:                 # W-1: new or resent
        if not moved:
            lost     = lost or missed
            highest  = max(highest, q)
            last_new = max(last_new, not_consumed)
    else if opened:                                                         # W-2
        lost    = lost or missed or resent
        highest = max(highest, q)
        if not resent:
            last_new = max(last_new, not_consumed)
    else if resent:                                                         # W-3
        if not moved or f is a Reset-mode SequenceReset (35=4, 123 not Y):
            lost = lost or missed
    else if moved:                                                          # W-4
        if q is not none:
            last_new = consumed
    else if q is none:                                                      # W-5
        highest  = min(highest + 1, 4294967295) if N <= highest else N
        last_new = unreadable_kept
    else:                                                                   # W-6
        highest  = max(highest, q)
        last_new = max(last_new, not_consumed)
```

**Against the model script** (`receive_step` with `hyb`): `highest` is `hi`, `last_new` is `out` (0, 1, 2), `lost` is `lost`. The script's rule `E-7-bslost` is this pseudo-code; its mode letter `b` adds the frame with a wrong BeginString. Two differences from `hyb`: a resent frame that opens a gap raises `highest` here and not there, which only keeps more; and a Reset-mode SequenceReset, which `hyb` does not have. The script also sets `hi` to 0 once `N` has passed it; that changes no decision, because `highest` is read only against `N`. `hyb` clears it when `out` is 0 as well, which can differ only for a peer that does not number its new messages in order; there this version keeps more.

**Where it lives.** `frame_start` and `frame_end` are a scope guard (proposed: `inbound_place_note`) in `on_inbound_active_`, in the manner of `inbound_depth_holder`, built right after `scan_frame_header`. The predicate therefore reads what the frames before this one left. The guard uses the 34 and the MsgType that decided the frame: `hdr`'s, or those its refusal names, which the slow path hands to it (E-6; 092's fault references for a faulted frame). Its 43 is always `hdr`'s, the last one read, before a fault included, as stage 1 reads it. The arm tells the guard that a frame failed the BeginString check. The guard keeps a reference to the arm's `hdr`, which is declared before it and not written after the scan, and a mark that the refusal names the frame by 092's fault references; never a reference to the refusal. It reads `hdr`, whose views point into the frame, at `frame_end`. A frame that moved NextNumIn and opened no gap while `last_new` is `consumed` ends there first: no row writes for it. When an exception unwinds the arm it may still write; the handler then records Disconnected and `begin_connection_` clears the members, so nothing reads it. The guard is declared after the `inbound_depth_holder`, so it is destroyed before the depth is lowered; a reconnect waits for that depth to reach 0, so the guard never writes into the next connection. `note_logon_place_` (proposed) is called by `on_inbound_not_connected_` and `on_inbound_logon_sent_`: one test for a Logon in sequence (nothing to write), one tolerated under 789 in either role, and an unasked 141=Y acknowledgement above 1.

**Every route in Active:**

| Route | New | Resent |
|---|---|---|
| processed at NextNumIn, a `fromApp` or `fromAdmin` veto included | W-4 | W-3, moved: nothing |
| Rejected at steps 5a to 5c, at stage 1 or by 092's rows, at NextNumIn | W-4 (092: W-1, moved: nothing) | nothing |
| the same off NextNumIn; a Logon or a GapFill at any number (S3c-R4) | W-6 (092: W-1) | W-3, not moved |
| unreadable, counted | W-4, unchanged | nothing |
| unreadable, kept; or Rejected at steps 5a to 5c with 34 zero, or on a Logout or Logon whose 34 is unusable | W-5 | W-3, not moved |
| above NextNumIn, no gap open: any type; a ResendRequest is answered first, a Logout may leave a mark; an overflowing 34 | W-2 | W-2, a second Logon with 43=Y included |
| above NextNumIn, a gap open: ignored, or a ResendRequest or a Logout handled | W-6 | W-3, not moved |
| below NextNumIn, zero included | the session ends | ignored or redelivered: W-3, not moved |
| a GapFill at NextNumIn, applied or vetoed | — | nothing |
| a Reset-mode SequenceReset, whether it moves NextNumIn or not | — | W-3: the place is lost if the last new message was not consumed |
| a second Logon with 43=Y at NextNumIn; below it | — | nothing; W-3, not moved |
| 34 absent, a second Logon without 43=Y, a wrong BeginString or CompID, a stale 52, the peer's Logout processed, the gap deadline | written as the pseudo-code says, a wrong BeginString as not moved and with the place lost if the last new message was not consumed: an unreadable frame during the wait that follows still reads it | the same |
| a failed persist; NextNumIn at 4294967295 | W-0 | W-0 |
| absorbed while fixpp's own Logout is on the wire | as its row above | the same |

With sequence validation off a frame whose number is not 0 and is off NextNumIn opens no gap and does not end the session for its number: W-6, or W-3 not moved, and nothing reads the members then; 34 zero without 43=Y still draws its Logout (step 10a-iii) and is W-5. Every other way out that leaves the session not Active (a callback that throws, a late parse failure) is W-0.

**Decided here.** Each follows the rule's own argument, on the side that keeps the number. The model has since confirmed 1 to 3 and 8 (the report's section "The rule as written in the bundle"); 4 to 7 are not modelled:
1. *A SequenceReset counts as resent, in both modes and without 43=Y.* A GapFill without 43=Y is still part of an answer; read as a new message it would hide an overlap (T-2). A Reset-mode one that arrives while the last new message is not consumed also loses the place, even when it moves NextNumIn (S3c-R18): it jumps over the numbers fixpp asked for, and the peer can still answer that request. The trace: N=1, live 2 opens the gap, a Reset to 3, live 3 consumed, live 4 garbled, live 5 opens a gap; then the old answer's 1, unreadable, would use up 4, and 4 would be lost.
2. *Faulted frames whose 43 was not read* (W-1): written as both kinds.
3. *A resent frame that opens a gap* (W-2) raises the highest number as well, as Guard (4) does in today's design.
4. *An overflowing 34* counts as E-3's number; *a too-high ResendRequest, Logout or 43=Y Logon* is an ordinary row.
5. *A vetoed GapFill* counts as consumed: NextNumIn is then behind the peer's number, never ahead.
6. *A Rejected frame with 34 absent or zero* is treated as unreadable (W-5): its number says nothing about its place.
7. *A failed ResendRequest write* ends the session or leaves the gap recorded; W-2 reads the record.
8. *A frame refused for its BeginString* adds one to NextNumIn whatever its number is. So it is not "moved" (S3c-R21), and it loses the place while an answer is still to come (S3c-R22). The trace: N=1, live 2 opens the gap, live 3 has a wrong BeginString and N becomes 2; then resent 1, unreadable during the wait, would use up 2, and good 2 would be lost.

## E-8. State across the new endings

| | NextNumIn | Outbound number | Pending too-high mark | FSM |
|---|---|---|---|---|
| E-4 ending, written, no mark | kept | +1 | none | Active, the wait; Disconnected at once for a Logout, or where X-9 arms no wait (a timeout of 0, no clock) |
| E-4 ending, written, a mark pending (X-1) | kept, unless the owed reset runs | +1, the owed Reject after it, or the owed reset | claimed; its owed outcome runs | Disconnected at once |
| E-4 ending, not written (X-7, X-9) | kept | kept, or +1 when it was numbered and then not transmitted (X-9) | claimed; what it is owed runs only once the Logout has a number | Disconnected |
| E-4 ending, absorbed | kept | kept | untouched | unchanged |
| Unreadable Reject, advancing | +1, persisted first | +1 | its bound is woken if passed | Active |
| Unreadable Reject, kept | kept | +1 | untouched | Active |
| Unreadable, the Reject withheld (C-2.7, C-2.8) or not fitting (X-6) | as one of the two rows above; kept at step 7 (X-4) | kept | as that row | unchanged |
| Unreadable, the Reject not numbered, its `toAdmin` throwing, or its store or write failing (X-6) | as one of those two rows | kept when not numbered, else +1 | as that row | Disconnected |
| Unreadable, persist fails | live +1, stored kept | kept | untouched | Disconnected, `store_io_failure` or `store_cancelled` |
| Unreadable, NextNumIn at its maximum | kept | kept | untouched | Disconnected, `store_seqnum_overflow`; success from step 7 |

At steps 6 and 7 108's Logout follows the Reject, and past the gap deadline that deadline's Logout is written in its place (C-2.6): for the outbound number, the mark and the FSM each is an ending as in the first three rows.

"+1" is one added to the live number and, on a persistent store, one to the stored number (X-3).

## E-9. Removed

`test_request_id_floor_`, `test_req_id_class`, `classify_test_req_id_`, `detail::is_earlier_test_req_id`, `detail::test_req_id_in_window`; the 35=A branch of `on_inbound_active_unsupported_`; the 105 arm of the recovery fuzz harness.

## E-10. Configuration

| Surface | Name | Type, default |
|---|---|---|
| C++ | `SessionConfig::advance_on_unreadable_seqnum` | bool, true |
| TOML, session scalar | `advance_on_unreadable_seqnum` | boolean, true |
| C (FR-018) | `fixpp_session_config_set_advance_on_unreadable_seqnum(cfg, bool)` | not called: true |
| Python (FR-018) | `session_config_set_advance_on_unreadable_seqnum` | as C |
