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

In LogonReceived steps 2, 4b, 8b and every E-4 answer keep today's behaviour (`end_session_silently_`, or for a second Logon today's dispatch). The unreadable Reject applies there too.

## E-2. The class of an unusable 34

`classify_unusable_seqnum(std::string_view)` (proposed), called only when `parse_seqnum` gave 0: `unreadable_empty`, `unreadable_format` (any non-digit byte), `zero` (digits, value 0), `overflow` (digits, value above 4294967295). Absent is `FrameHeader::msg_seq_num_present` false, which replaces the scan's local `seen_34`. **Invariant:** the bit is set exactly when `fault_ref_seq_num` has been written; the fuzz harness checks it.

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
| unreadable, not a Logout, the switch true, and E-7 | NextNumIn |
| anything else | 0 |

Callers: `on_inbound_active_validate_failed_`, `on_inbound_active_sending_time_reject_`, `on_inbound_active_identity_refused_` (its CompID branch), and `resend_gap_deadline_`'s "will not advance" test. `resend_gap_deadline_` takes an optional `raw_34`, by default `hdr.msg_seq_num`; `on_inbound_active_validate_failed_` passes the 34 its refusal names, and uses the same view for the consume and for 45. Each calls it after its last suspension before the consume; `check_inbound` tests the number again under its lock. The three Reject sites consume through one wrapper, which also makes E-7's "raised by one".

## E-7. `unreadable_can_be_expected_(hdr)` (FR-017)

Let `outstanding` = `cfg_.validate_sequence_numbers && NextNumIn <= highest_inbound_above_`. 43 not Y: `!outstanding`. 43=Y: `outstanding && !resend_position_lost_`. Const; both members (proposed names) are `Session`'s, touched on the strand.

| Event | `highest_inbound_above_` (a `seqnum_t`, 0 at start) | `resend_position_lost_` (a bool, false at start) |
|---|---|---|
| `begin_connection_` | 0 | false |
| Guard (4), sequence validation on, E-3's number above NextNumIn, before the `is_awaiting_resend()` test | raised to it, **after** the bit is judged | set when (i) the frame carries 43=Y, or (ii) it selects `too_high` and NextNumIn <= `highest_inbound_above_` |
| the 789 tolerance of `on_inbound_not_connected_` and `on_inbound_logon_sent_` | raised to the Logon's number | — |
| `on_inbound_logon_sent_`'s unasked 141=Y acknowledgement, 34 above 1 | raised to it | — |
| a Reject of an unreadable frame with 43 not Y, not a Logout, 35=4 or 35=A, while `outstanding`, at the consume | raised by one, not past 4294967295 | — |

Nothing else lowers the first or clears the second within a connection. Taking the bit out leaves the 43=Y line as `outstanding`, this table without its last column, and no other change.

## E-8. State across the new endings

| | NextNumIn | Outbound number | Pending too-high mark | FSM |
|---|---|---|---|---|
| E-4 ending, written, no mark | kept | +1 | none | Active, the wait; Disconnected at once for a Logout |
| E-4 ending, written, a mark pending (X-1) | kept, unless the owed reset runs | +1, the owed Reject after it, or the owed reset | claimed; its owed outcome runs | Disconnected at once |
| E-4 ending, not written (X-7) | kept | kept | claimed; nothing owed runs | Disconnected |
| E-4 ending, absorbed | kept | kept | untouched | unchanged |
| Unreadable Reject, advancing | +1, persisted first | +1 | its bound is woken if passed | Active |
| Unreadable Reject, kept | kept | +1 | untouched | Active |
| Unreadable, persist fails | live +1, stored kept | kept | untouched | Disconnected, `store_io_failure` or `store_cancelled` |
| Unreadable, NextNumIn at its maximum | kept | kept | untouched | Disconnected, `store_seqnum_overflow`; success from step 7 |

"+1" is one added to the live and to the stored number each (X-3).

## E-9. Removed

`test_request_id_floor_`, `test_req_id_class`, `classify_test_req_id_`, `detail::is_earlier_test_req_id`, `detail::test_req_id_in_window`; the 35=A branch of `on_inbound_active_unsupported_`; the 105 arm of the recovery fuzz harness.

## E-10. Configuration

| Surface | Name | Type, default |
|---|---|---|
| C++ | `SessionConfig::advance_on_unreadable_seqnum` | bool, true |
| TOML, session scalar | `advance_on_unreadable_seqnum` | boolean, true |
| C (FR-018) | `fixpp_session_config_set_advance_on_unreadable_seqnum(cfg, bool)` | not called: true |
| Python (FR-018) | `session_config_set_advance_on_unreadable_seqnum` | as C |
