# Data model: 108 — Inbound refusal reasons

Entities, their fields and the order of steps. Research decisions D1–D19 ([research.md](research.md)) give the
reasons; the contract ([contracts/inbound-refusal-reasons-108.md](contracts/inbound-refusal-reasons-108.md)) gives what
is observed. Names marked "proposed" are the implementer's to confirm; behaviour is not.

## E-1. The Active arm's order (FR-012; D7)

`Session::on_inbound_active_` (Active and LogonReceived). Ahead of the state test, unchanged: `fixt_routes_unbound_()`
(class row 1a, invariant) and the 103 acknowledgement drain (row 1b) return with the frame disregarded. After the route
and `scan_frame_header`, the steps in order; a step's id names one leaf, and contract C-9a's grid crosses every check
with every later leaf, so a step added here is a row and possibly a column there.

**How the leaves are derived** (Gate A round 3; re-run it whenever `on_inbound_active_` or a sub-arm changes). List the
sub-arms the Active arm awaits on an inbound frame (`git grep -nE 'Session::on_inbound_active_[a-z_]*\(' --
src/session/session.cpp`, with `resend_gap_deadline_`, which several of them await first). Read `on_inbound_active_`
and each of them in source order, and keep every branch that ends the frame's handling: a `co_return`, a `slow.k =`
assignment, or a call that writes a frame, dispatches to the Application or ends the session. Each such branch is one
leaf, named by the test that reaches it, not by the guard that routed the frame into the sub-arm. A branch whose test
reads a knob (`validate_sequence_numbers`, `redeliver_poss_dup`, `check_comp_id`), the state (Active or LogonReceived),
a pending TestRequest, a registered Application or the MsgType is split by that test, except an Application test of
class (i) below. `own_logout_on_the_wire_()` is
not a leaf: it is a dimension the grid reads for every pair (contract C-9a's recipe, step 5).

**The helpers' branches** (S-R45). A helper that a branch awaits or calls before its own ending is read the same way,
and each ending of the helper is a leaf of that branch, split by what selects it (the frame, the state, a knob). The
helpers: `resend_gap_deadline_` (awaited after step 9a's outcome, and before Arm C's and RC#1's Reject; also at the
validate gate and at the head of `on_inbound_active_out_of_sequence_`), `apply_inbound_sequence_reset` (NewSeqNo above,
below, or absent or equal to NextNumIn), `answer_resend_request_` (BeginSeqNo(7) absent), `on_inbound_active_too_high_logout_`
(the immediate acknowledgement, the mark, or a mark already pending) and `answer_pending_test_request_`. Re-derive the
set from each sub-arm's body: every call to a `Session` member that can write a frame, end the session or return before
the branch's own ending. **Known positive**: leaf 10hc, which
`TooHighLogoutState103.SecondTooHighLogoutWhilePending_IgnoredOneBoundAckPastTheFirstS`
(`tests/session/test_103_too_high_logout_state.cpp`) reaches on the base; the table before S-R45 listed 10ha as "103's
mark" only, and a derivation that does not list 10hc is broken. Negative control: Arm D (10c2) awaits no deadline, so it
has no deadline leaf. Not split, by class (i): a pending mark's claim (`claim_peer_logout_none_` at step 12, and the
claims inside `send_ending_logout_`, the receipt sub-arm and the identity arm), whose owed Reject (class row 26) a
vetoed mark selects. The mark and its veto are an earlier frame's `fromAdmin` result, and the owed Reject is written
once, by whichever claims the mark first or by the bound at its deadline (`acknowledge_peer_logout_` reads the veto): a
refusal that ends the session claims it (the identity arm, FR-013; Guard (3)'s `send_ending_logout_`), and one that
keeps the session up leaves the mark pending for the next claimant or the bound.

**One leaf per outcome** (Gate A round 4). A leaf whose Answer cell names more than one outcome is split into one leaf,
and so one grid row, per outcome. An outcome is an ending of the frame's handling (the session ended or kept, a frame
written or not, the frame delivered or not, NextNumIn moved or not) that the branch selects from the frame (its fields,
as the branch or a helper it calls reads them: `answer_pending_test_request_`'s `answers`, `earlier` and
`mismatch` through `classify_test_req_id_`; stage 1's arms), from the session's state (a pending TestRequest, a resend
outstanding, a registered Application) or from a knob (the three above, and `logout_disconnect_timeout_ms` where it
selects an immediate acknowledgement over the mark). A split leaf keeps its step id with a suffix. Not split, because
every check the grid crosses refuses before it runs, so each of its outcomes is pre-empted at one point with one
after-state: (i) an Application callback's result (accept, veto, throw, late parse failure), and an Application test that
only gates such a callback ahead of an ending the leaf takes either way (steps 9a and 11a: a pair's witness runs with an
Application registered); (ii) a fault inside a helper (a store or transport failure in `answer_resend_request_`, a
leaf's own overflow); (iii) a knob that changes only a side effect of an ending taken either way (`reset_on_logout`, the
1409 option). **Known positive**: a split, not a leaf. `on_inbound_active_too_high_`'s Heartbeat branch gives three
leaves, 10b1a, 10b1e and 10b1m (the TestReqID's class), and `on_inbound_active_out_of_sequence_`'s
deliver-without-advance branch two, 10m1 and 10m2 (an Application, none). Gate A round 3's table listed 10b1 and 10m as
one leaf each, and the grid lost the mismatch's silent ending and the no-Application case; a derivation that does not
list 10b1m and 10m2 is broken.

| Step | Test | Answer (slow kind / sub-arm) | Change |
|---|---|---|---|
| 1 | third field not 35 | garble record, return | — (an empty 35 is not garbled, S-R17) |
| 2 | header-scan fault | `dispose_unparseable_` | — |
| 3 | liveness refresh | — | its no-clock comment corrected (FR-020) |
| 3a | **the identity Logout's wait** is armed (`ending_wait_`'s identity flag, E-6) and 35=5 | the wait ends (`resolve_ending_wait_`), Disconnected. Identity correct (BeginString; CompIDs with `check_comp_id` on): processed as LogoutSent's confirming Logout (E-6: frame class, `fromAdmin`, the reset under the knob; NextNumIn not advanced). Identity wrong: no `fromAdmin`, no reset, nothing written, NextNumIn kept | new (S-R26, S-R31) |
| 4 | **BeginString** ≠ the session's | Active: `identity_refused` (E-6); LogonReceived: silent ending | moved ahead of step 5; was silent |
| 5a | **validating**: `refuse_active_frame_`, then `validate_inbound_` unless 35=5 | `validate_failed` | 35=3 no longer skipped; the validator's order is E-4's (String-type and Boolean empty values, Boolean syntax) |
| 5b | **not validating** (research D6's predicate: inbound validation off, or no validator on the session route; step 5a runs otherwise): `hdr.first_empty_tag` ≠ 0 and 35 ≠ 5 | `validate_failed` with reason 4 and that tag (E-3; 35 included, S-R17) | new |
| 5c | **absent CompID**, every session, any MsgType, `check_comp_id` on or off: `hdr.sender_comp_id_present` or `hdr.target_comp_id_present` unset (E-3) | `validate_failed` with reason 1 and the absent tag, 49 first (E-16) | new (S-R33; spec D-22) |
| 6 | **SendingTime** (Guard (3)), unless 35=5 | `sending_time_reject` | 35=3 checked; the clock condition removed (after a successful `open()` there is a clock; with none, as after a refused `open()`, fixpp#762, the check fails: S-R71); now ahead of steps 7 and 8 |
| 7 | **CompID** (`check_comp_id`): a present 49 or 56 that differs (an absent one is step 5c's) | Active: `identity_refused`; LogonReceived: silent ending | moved behind step 6; was silent |
| 8 | 105's ending-response test (a wait armed from Active, 35=5) | `ending_response` | — (the identity wait never reaches it: step 3a) |
| 9a | Reset-mode SequenceReset, sequence validation on, NewSeqNo above NextNumIn | `sequence_reset`: `fromAdmin` with an Application (a veto draws a Reject, then 9ad's test); else `apply_inbound_sequence_reset` sets NextNumIn to NewSeqNo and ends a resend outstanding | the veto's reason (E-5) |
| 9an | the same, NewSeqNo absent, unparseable or equal to NextNumIn | `fromAdmin` with an Application (a veto as 9a's); nothing applied, nothing written; then 9ad's test | the veto's reason (E-5) |
| 9ar | the same, NewSeqNo below NextNumIn | `fromAdmin` with an Application (a veto as 9a's); else `apply_inbound_sequence_reset`'s Reject 5 with 371=36 (class row 20), not consumed; then 9ad's test | the veto's reason (E-5) |
| 9ad | after 9an, 9ar or a veto's Reject: the resend gap deadline (`resend_gap_deadline_`: a resend outstanding, its bound passed, no wait armed; a 35=4 never takes the helper's return at NextNumIn) | the deadline's Logout ("ResendRequest unanswered") through `send_ending_logout_`, an R-2 ending, after the leaf's own outcome (`fromAdmin` called; row 20's or the veto's Reject written) | — (S-R45) |
| 9b | Reset-mode SequenceReset, sequence validation off | `sequence_reset`: `fromAdmin` with an Application (a veto draws a Reject), the reset not applied, NextNumIn unchanged (028 S6) | the veto's reason (E-5) |
| 10a | Guard (4): MsgSeqNum missing, unparseable or 0 | silent ending (row 8) | — |
| 10b | too high, no resend outstanding, sequence validation on: `too_high`, whose branches are 10b1 to 10b4 | — | — |
| 10b1a | Heartbeat, a TestRequest pending, 112 empty or the pending id (`answers`) | the TestRequest cleared; on to 10b4 | — |
| 10b1e | the same, 112 an earlier TestRequest's id of this connection (`earlier`) | the TestRequest kept pending; on to 10b4 | — |
| 10b1m | the same, any other 112 (`mismatch`) | `end_session_silently_` inside `answer_pending_test_request_`: the session ends silently (unless an ending wait armed from Active is open, `ending_in_progress_()`); no ResendRequest, AwaitingResend not entered | — |
| 10b2 | ResendRequest, BeginSeqNo(7) present | answered (`answer_resend_request_`, not in sequence: nothing consumed), then on to 10b4; a failed answer has recorded Disconnected. Not split: the failure is a fault (the recipe's class (ii)), and steps 5a to 5c refuse before the answer is attempted, so both outcomes are pre-empted alike | — |
| 10b2r | ResendRequest, BeginSeqNo(7) absent (`answer_resend_request_`'s presence test) | Reject 1 with 371=7 (class row 22), nothing consumed; then on to 10b4 | — (S-R45) |
| 10b3a | Logout, the bound usable, no mark pending | `on_inbound_active_too_high_logout_`: 103's mark, then 10b4 | — |
| 10b3b | Logout, with T = 0, no clock, a Logout in flight, or a close or stop begun | acknowledged at once (`acknowledge_peer_logout_`), 10b4 not reached | — |
| 10b3c | Logout, the bound usable, a mark already pending (the gap filled below the mark's number, then a further too-high Logout) | `on_inbound_active_too_high_logout_` sets no mark and calls no `fromAdmin`; on to 10b4 | — (S-R45) |
| 10b4 | every frame that reaches it | AwaitingResend entered, fixpp's ResendRequest from NextNumIn; the frame not processed | — |
| 10c | 43=Y, not 35=4: stage 1 (`on_inbound_active_poss_dup_`, E-8), whose refusing branches on the base are 10c1 and 10c2; a frame it passes goes on to `check_inbound` (in sequence, or 10d to 10q) | — | the 52 leg refuses (a parseable 122 with an absent, empty or unparseable 52, E-8). It is not a leaf: on the base that frame falls through to the leaf its number selects, so the 52 leg is column 10c's growth in contract C-9a (pairs S1 to S5, W10); 122's states per E-8 |
| 10c1 | Arm C: 122 absent, empty or unparseable, the resend gap deadline not due | Reject 1 naming 122 (after 108: 4 for an empty 122, 6 for an unparseable one), consumed; the session up | per E-8 |
| 10c1d | Arm C or RC#1 (122 absent, empty or unparseable), not 35=5, the resend gap deadline due (`resend_gap_deadline_`, awaited first: off NextNumIn or a 35=A, a resend outstanding past its bound, no wait armed) | the deadline's Logout through `send_ending_logout_`, an R-2 ending; nothing consumed, no Reject | — (S-R45) |
| 10c1dr | the same, 35=5 | 107's receipt sub-arm with the deadline's Logout, without `fromAdmin` (107 R7, row D8c): the event, Disconnected, the reset under the knob | — (S-R45) |
| 10c2 | Arm D: 122 and 52 parse, 122 later than 52 | Reject 10 naming 122, then the Logout | — |
| — | `check_inbound` refuses → `out_of_sequence` (`on_inbound_active_out_of_sequence_`), whose branches are 10d to 10q, in its order | — | — |
| 10d | overflow (`store_seqnum_overflow`) | silent Disconnected; the error returned | — |
| 10e1 | the resend gap deadline (`resend_gap_deadline_`: a resend outstanding, its bound passed, no wait armed), any frame not in 10e2 | the deadline's Logout ("ResendRequest unanswered"), an R-2 ending through `send_ending_logout_` | — |
| 10e2 | the same deadline, a Logout of 107's receipt class (sequence validation on: below NextNumIn with or without 43=Y, or above it) | 107's receipt sub-arm with the deadline's Logout; `fromAdmin` except for a 43=Y Logout below NextNumIn | — |
| 10f | Heartbeat above NextNumIn (a resend is outstanding), or with sequence validation off at any number off NextNumIn: no advance, no `fromAdmin`; its branches 10fn to 10fm | — | — |
| 10fn | no TestRequest pending | ignored | — |
| 10fa | a TestRequest pending, `answers` | cleared | — |
| 10fe | a TestRequest pending, `earlier` | kept pending | — |
| 10fm | a TestRequest pending, `mismatch` | the silent ending inside `answer_pending_test_request_` (as 10b1m) | — |
| 10g | ResendRequest above NextNumIn, sequence validation on, BeginSeqNo(7) present | answered (`answer_resend_request_`), no second ResendRequest; a failed answer as 10b2's, not split | — |
| 10gr | the same, BeginSeqNo(7) absent | Reject 1 with 371=7 (class row 22), nothing consumed; no second ResendRequest | — (S-R45) |
| 10ha | Logout above NextNumIn, sequence validation on, the bound usable, no mark pending | 103's mark (`on_inbound_active_too_high_logout_`); no second ResendRequest | — |
| 10hb | the same, with T = 0, no clock, a Logout in flight, or a close or stop begun | acknowledged at once | — |
| 10hc | as 10ha, a mark already pending | ignored: no mark, no `fromAdmin`, nothing written, no advance | — (S-R45) |
| 10i | 43=Y, sequence validation off, a Logout above NextNumIn | 107 R10: the receipt sub-arm with the plain reply, `fromAdmin`, Disconnected, the reset under the knob | — |
| 10j | 43=Y, an admin MsgType (`is_admin_msgtype`: 0, 1, 2, 3, 4, 5) that 10f to 10i did not take | ignored; no advance | — |
| 10k1 | 43=Y, any other MsgType (an application one, or 35=A), `redeliver_poss_dup` on and an Application | redelivered to `fromApp` (a veto dropped; a throw or a late parse failure closes); no advance | — |
| 10k2 | the same, `redeliver_poss_dup` off or no Application | dropped; no advance | — |
| 10l | sequence validation off, a Logout (no 43=Y) | 107 R9: the receipt sub-arm with the plain reply, `fromAdmin`, Disconnected, the reset under the knob | — |
| 10m1 | sequence validation off, any other frame, an Application | 028 S4: `fromAdmin` (an admin MsgType, 35=3 included) or `fromApp`, no advance (a veto dropped; a throw or a late parse failure closes) | — (FR-008's scope: E-7) |
| 10m2 | the same, no Application | nothing written, nothing delivered, no advance | — |
| 10n | sequence validation on, above NextNumIn with a resend outstanding, any frame 10f to 10k did not take | ignored (fixpp#537) | — |
| 10o | below NextNumIn, no 43=Y, a Logout (`is_receipt_too_low_logout_`) | 107's receipt sub-arm with the too-low Logout (Arm B) | — (1409 under the option, E-10) |
| 10p | below NextNumIn, no 43=Y, any other frame | the too-low Logout (Arm B) through `send_ending_logout_`, the R-2 wait | — (1409 under the option, E-10) |
| 10q | any other refusal (the sequence mutex drained by the session's own teardown) | silent Disconnected | — |
| — | in sequence: `note_inbound_advance_` | — | — |
| 11a | GapFill, sequence validation on, NewSeqNo absent, or not below NextNumIn after the +1 | `gap_fill` (E-7): the +1 persisted, then NewSeqNo applied (equal: nothing more) | `fromAdmin` added; a veto refuses NewSeqNo |
| 11ar | the same, NewSeqNo present and below NextNumIn after the +1 | `gap_fill`: the +1 persisted, then `apply_inbound_sequence_reset`'s Reject 5 with 371=36 (class row 20); NewSeqNo not applied | as 11a (S-R45: the leaf) |
| 11b | GapFill, sequence validation off | `gap_fill`: `fromAdmin` with an Application, the +1 persisted, NewSeqNo not applied (028 S7) | — |
| 12 | Logout | `logout` | — |
| 13 | **Reject** (35=3): E-7's single parse — the record, then, in Active with an Application, `fromAdmin` | veto → `from_admin_failed` (E-5); else on to step 15 | early return replaced; record and `fromAdmin` new |
| 14 | Active: `fromAdmin` for admin types 0, 1 and 2 (35=3 had its call at step 13) | veto → `from_admin_failed` (E-5) | — |
| 15 | 35=3: the persist | return (never `fromApp`) | — |
| 16an | Active: Heartbeat, no TestRequest pending | the persist | — |
| 16aa | Active: Heartbeat, a TestRequest pending, `answers` | cleared; the persist | — |
| 16ae | Active: Heartbeat, a TestRequest pending, `earlier` | kept pending; the persist | — |
| 16am | Active: Heartbeat, a TestRequest pending, `mismatch` | the silent ending inside `answer_pending_test_request_`; no persist | — |
| 16b | Active: TestRequest | `test_request` | — |
| 16c | Active: ResendRequest, BeginSeqNo(7) present | `resend_request` | — |
| 16cr | Active: ResendRequest, BeginSeqNo(7) absent | `resend_request`: the advance persisted, then Reject 1 with 371=7 (class row 22) | — (S-R45) |
| 16d | Active, no Application, a MsgType `is_admin_msgtype` excludes (an application MsgType, or 35=A) | `unsupported` (E-9) | the answer per E-9 |
| 16e | Active, an Application, the same MsgTypes | `fromApp` | — |
| 17 | the persist (LogonReceived: every frame past step 15) | return | — |

The resend outstanding that 9ad, 10c1d, 10e, 10f, 10g, 10h and 10n test is entered only by 10b4 (re-derive:
`git grep -n 'enter_awaiting_resend(' -- src/session`), so with sequence validation off no resend is outstanding:
10c1d, 10c1dr and 10e never fire, and an off-NextNumIn frame takes 10d, 10f or 10i to 10m. A step-4 or step-7 failure while `own_logout_on_the_wire_()` holds is absorbed (W-8; S-R18), NextNumIn kept; that
predicate is wider than the `ending_in_progress_()` that `end_session_silently_` tests today (E-14), so during
`close()`'s phase-1 Logout, where only the wider one holds, the base ends the session at the frame and 108 absorbs
(contract C-9a recipe step 5(b), window (b3)). Every Reject an IN
row writes from steps 5 to 16 is subject to the same predicate (E-15), step 5c's included. Step 3a's flag is set only by the identity
arm's Logout (E-6), so 107's other waits armed from Active keep step 8 and the W-8 absorption of a wrong-identity
Logout (S-R26 and S-R31 narrow nothing else; S-R32).

## E-2. The Reject's shape (FR-005; D1)

**Inputs**: the judging table — on a FIXT session the transport route's owner (`transport_route_`), else
`inbound_tv_` (research F-14); when it does not define MsgType 3, today's shape is kept, whatever the BeginString (S-R47) — and the site's `ref_tag_id`, `ref_msg_type`, `reason` and `text`.
**Output**: the fields handed to a session-internal encoder (proposed `detail::build_shaped_reject`, research D1)
that takes explicit presence for 371, 372, 373 and 58. Not `build_reject_with_text`: it writes 373 on every call (E-14);
it is the same encoder with every field it was given (S-R76 (a)).

| Field | Written when | Value |
|---|---|---|
| 45 | always | the rejected frame's MsgSeqNum (as today) |
| 371 | tag ≠ 0 and the table declares 371 on MsgType 3 | the tag |
| 372 | MsgType non-empty and the table declares 372 on MsgType 3 | the MsgType (the over-ceiling retry without it is kept) |
| 373 | the table declares 373 on MsgType 3 and `enum_valid(373, reason)` | the reason |
| 58 | where the table does not declare 371, or 373 was dropped by the enumeration: a site text, else the reason's literal (`session_reject_reason_text`: the `Values.h` literal of every reason C++'s `generateReject` gives one, S-R49), else "Other" for 99; elsewhere the site's text as today, none where the site has none (S-R48; follow-up F-10) | as C-1.2; "<text> (<tag>)" when 371 was dropped and a tag exists |

**Where**: `Session::encode_session_reject_` (S-R76 (b)), the one caller of the file-local step `shape_session_reject` and of
the encoder in `Session`, called by `build_inbound_reject_` and by `apply_inbound_sequence_reset`; the composed Text lives in
a bounded stack buffer of its frame.

## E-3. `FrameHeader`'s new members (FR-004, FR-016, FR-017; D6, D11)

Members of `fixpp::session::detail::FrameHeader` (`src/session/scan_frame_header.hpp`, an internal header: no
public layout), each named "proposed". Every value a new branch reads has its source here (Gate A round 2, root
cause 2): step 5b reads `first_empty_tag`; stage 1 (E-8) reads the 52 and 122 presence bits with the views they guard;
step 5c reads the 49 and 56 presence bits (Gate A round 3, S-R33).

- **`std::uint16_t first_empty_tag = 0`**.
- **Set** by `scan_frame_header` once, at the first field read without a fault whose value is empty and whose tag is
  none of 8, 9, 10, 34 (35 is recorded: S-R17). A later fault leaves it as set (the fault path runs first in E-1 anyway).
- **Read** only by E-1 step 5b.
- **Invariant**: when set, the frame holds a field with that tag and an empty value, before any later empty field.
- **`bool sending_time_present = false`** and **`bool orig_sending_time_present = false`**: set by
  `scan_frame_header` when it reads a 52, or a 122, whatever its value, in the branch that already stores the
  `sending_time` or `orig_sending_time` view (so no comparison is added). Read only by stage 1 (E-8): absent =
  not present; empty = present with an empty view. The precedent is `begin_seqno_present` (103) and
  `next_expected_present` (027), which exist because a `string_view` cannot tell absent from empty.
- **`bool sender_comp_id_present = false`** and **`bool target_comp_id_present = false`**: set by `scan_frame_header`
  in the branches that already store the `sender_comp_id` and `target_comp_id` views (`case 49`, `case 56`), whatever
  the value, so no comparison is added. Read only by E-1 step 5c (E-16): a 35=5 frame, exempt from the empty-value
  checks, can reach step 5c with a present but empty 49 or 56, which is not absent and goes on to step 7.

## E-4. The validator's per-field order and its errors (FR-001 to FR-003; D5; D-8)

`dictionary_driven_validator::check_fields` (and the envelope branch), per field in wire order:

| Order | Check | Error | 373 |
|---|---|---|---|
| 1 | value empty | `wire_field_value_empty` (new slot) | 4 |
| 2 | format (`check_value`'s type arms; Float through `check_float`): Int (SeqNum, NumInGroup), Length (DayOfMonth), Char, Float (its decimal kinds), Boolean | `wire_invalid_field_format` (existing slot) | 6 |
| 2 | Float precision loss | `wire_field_value_truncated` | 6 |
| 2 | Float overflow (`decimal_overflow`: valid syntax, outside fixpp's range; spec D-18) | `wire_field_value_out_of_range` | 5 |
| 3 | enumeration (`enum_valid`) | `wire_field_value_out_of_range` | 5 |
| 4 | membership | `wire_unexpected_tag` / `wire_undefined_tag` | 2 / 0 |

The walk is flat (101 D2: a tag inside a repeating-group instance is checked by the same loop), so a group member gets
the same per-field order and reasons; the group-structure step after the walk (`validate_group_level`,
`consume_group`: counts and delimiters) is unchanged.

An undefined tag with an empty value therefore gets 4, not 0 (has-value runs first, as C++'s `iterate` runs
`checkHasValue` before `checkValidTagNumber`; spec D-8); with a value it keeps 0.

The steps before the field walk (the failed-build fault walk, the header-order check, the MsgType check) and after it
(required fields, groups) are unchanged. `validate_field` applies orders 1–3. `wire_error_to_session_reject_reason`:
add `wire_field_value_empty → 4` and `wire_invalid_field_format → 6`; default 99. C mapping
(`src/capi/error.cpp`): `wire_field_value_empty → FIXPP_ERR_WIRE_CONFORMANCE`.

## E-5. The veto's reason (FR-005; D2–D4)

- **Source**: `cb_r.error()` of `parse_and_dispatch_` when it is not `app_callback_threw`. An Application that returns
  `app_callback_threw` without throwing is answered as a throw (terminal close): the site tests the error value, as
  every `fromAdmin` site does today.
- **Mapped** by `wire_error_to_session_reject_reason` at the site that writes the Reject.
- **Carried** across 107's mark: `peer_logout_mark`'s veto is `std::optional<std::uint8_t> veto`, the reason itself (S-R76 (e)), and so is `mark_claim`'s;
  the owed record's `reject` outcome gains the same next to `ref`. Every claim site passes it to
  `inbound_reject_best_effort_leaf_`, whose `reason` parameter has no default (D3).
- **Layout**: private `Session` members change (recorded in B&L).

## E-6. The identity refusal (FR-010, FR-011, FR-013; D8)

Sub-arm (proposed `on_inbound_active_identity_refused_`), inputs: the kind (`begin_string`, `sender_comp_id`,
`target_comp_id`; 49 wins when both CompIDs are wrong; a CompID kind is a present value, an absent one is E-16's), the received value, the frame header.

| Step | BeginString | CompID |
|---|---|---|
| 0 | `own_logout_on_the_wire_()` (S-R18) → absorb, NextNumIn kept, return | same |
| 0a | claim a pending too-high mark, synchronously (`claim_peer_logout_none_`, `record_owed_claim_`; spec D-14, S-R20); an unvetoed moved claim under `reset_on_logout` takes the `pending_receipt_owner` here; any later exit before step 3 (the exit rule) releases it, drops the owed record (`drop_owed_claim_unless_in_flight_`) and, for an overflow, records Disconnected and returns success, as Guard (2)'s silent ending does today; with no mark pending, nothing is claimed and no receipt is taken | same |
| 1 | NextNumIn + 1 at the expected number whatever 34 says, every MsgType (`check_inbound` of the expected number, `note_inbound_advance_`, persist); overflow → silent ending (0a's exit rule) | `consume_rejected_seqnum_` (at the expected number, never 35=4 or 35=A: S-R27); its overflow error → 0a's exit rule |
| 1b | re-read `own_logout_on_the_wire_()` after the persist (the arm's own suspension): holding → stop, nothing written; with it, S-R56's read, whether the session has recorded Disconnected (a terminal `close()` begun meanwhile): holding → the same stop, the owed record dropped and the receipt released, nothing owed | same |
| 2 | — | as the last statement before the Reject leaf's call, read the predicate (holding → stop); then Reject 9, 371 = 49 or 56, 372, Text "CompID problem" (E-2's shape); then re-read as 1b |
| 3 | as the last statement before it, read the predicate and S-R56's read (holding → stop); then `send_ending_logout_` given 0a's claim as its `identity` argument (S-R76 (f): it does not re-claim, the arm holds the receipt, and the wait it arms carries the identity flag), Text "Incorrect BeginString: received &lt;x&gt;, expected &lt;y&gt;" | the same, Text "Incorrect &lt;field&gt;: received &lt;value&gt;" |
| 4 | not 35=5: the R-2 Logout arms the wait (B-105-2) with `ending_wait_`'s identity flag set (a member of `ending_wait_state`: set where this Logout arms the wait, reset to false by every new ending write, `enter_ending_write_`, and read only while the wait is `armed` after Active, so it needs no clear when the wait leaves `armed`; S-R55 (6)), then the disconnect; 35=5: the reply Logout, no wait, the disconnect (S-R19). The owed outcome of step 0a rides with this Logout (107 R27/R28; spec D-16, S-R22) | same |

The frame is never processed: no `fromAdmin`, no `fromApp`, no reset. "No Reject after the Logout owner is taken"
holds by number assignment (S-R28, E-15): between the read that is the last statement before a leaf's call and that
leaf's `assign_outbound`, nothing yields the strand, so a Reject the arm writes is numbered before any Logout begun
later.

**The identity wait's end (S-R26, S-R31; E-1 step 3a).** While the wait step 4 armed is open, the first peer Logout
(35=5) ends it, whatever its MsgSeqNum. Step 3a checks its identity itself, with the checks the session runs
(BeginString always; CompIDs only with `check_comp_id` on), because steps 4 and 7 would absorb a wrong-identity reply
(step 0) and let the wait run to its bound. It compares the received views of 8, 49 and 56, not step 5c's presence
bits: an absent 49 or 56 reads as an empty view, so with `check_comp_id` on it is a wrong identity, and with it off it
is not judged (Gate A round 4). Step 3a runs before step 5c, so a Logout that ends this wait is decided here, never by
FR-026:
- **identity correct**: processed exactly as `on_inbound_logout_sent_` processes LogoutSent's confirming Logout (107 R7
  and R13): the receipt held (`pending_receipt_owner`); the frame class from MsgSeqNum(34) and PossDupFlag(43) only
  (`classify_received_logout`): 34 missing, unparseable or 0 gets neither `fromAdmin` nor the reset, a 43=Y frame
  below NextNumIn gets the reset and no `fromAdmin`, any other gets `fromAdmin` and the reset; `resolve_ending_wait_`;
  `fromAdmin` before Disconnected; a veto writes no Reject (`own_logout_on_the_wire_()` holds) and withholds the reset;
  a throw returns `app_callback_threw` with no reset; a late parse failure closes the session (the late-parse close, `close_on_late_parse_failure_`, 093 contract C-3 I-4) with no reset;
  then Disconnected and the reset point under `reset_on_logout`. NextNumIn is not advanced, and no SendingTime or
  OrigSendingTime(122) check is made. This is not step 8's `on_inbound_ending_response_`, whose in-sequence route
  advances NextNumIn.
- **identity wrong**: `resolve_ending_wait_`, then Disconnected, with no `fromAdmin`, no reset, nothing written and
  NextNumIn kept (TC 2(i) and 2(k)'s note).

Any other frame failing an identity check during the wait is absorbed (step 0). The wait also ends at its bound.

## E-7. The inbound Reject and the GapFill (FR-008, FR-009, FR-014; D9; D-9, D-19, D-20)

**Inbound Reject**, Active or LogonReceived, at E-1 step 13, past steps 4–10 (so already consumed by `check_inbound`):
1. **One parse, every path** (Gate A round 2, root cause 2: the record's fields need a source). The frame is parsed
   once through `parse_and_dispatch_` over the inbound parse buffer (F-13), with a callback that writes the record and
   then, in Active with an Application registered, returns `fromAdmin`'s answer; otherwise it returns success. This is
   the record's only source of 45, 371, 372, 373 and 58: the scan carries none of them.
2. **The record**: one `FIXPP_SLOG` at `warn` (proposed text "inbound Reject: RefSeqNum={} RefTagID={} RefMsgType={}
   SessionRejectReason={} Text={} TextLength={}"), registered in `src/log/format_registry.cpp`, no rate gate (D-9),
   within the record's `k_max_args`: 45, 371 and 373 by `from_u64` when present and numeric (every byte a digit and the value within 64 bits;
   S-R54), by an empty `from_inline` when absent and by `from_inline` (first 15 bytes) otherwise, a value out of the
   64-bit range included, so an absent field never reads as a received 0 (371=0
   and 373=0 are values a peer can send); Text's length by `from_u64`; 372 and
   Text by `from_inline`, which keeps the first 15 bytes (`include/fixpp/log/record.hpp`); the length is what tells an
   operator the Text was cut (D-20). Written before `fromAdmin`, so every Reject past its checks is logged, vetoed or
   not, delivered or not.
3. **A parse that fails** (`dispatch_outcome::parse_failed`): the site writes the record with every field absent and
   Text's length 0. In Active with an Application, the late-parse close (`close_on_late_parse_failure_`, 093 contract C-3 I-4) follows, as for every admin type that reaches
   `fromAdmin`. With no Application, or in LogonReceived, no callback was owed, so the frame keeps today's handling (the
   persist; the session stays up; D-19).
4. `fromAdmin` (Active, Application registered). A throw: terminal close. A veto: `on_inbound_active_from_admin_failed_`
   → persist, then the Reject (45 = this frame's 34, 372=3, E-5's reason).
5. `persist_inbound_advance_`; return (E-1 step 15): a 35=3 never reaches `fromApp` (cells assert it; M-31).

Scope (Gate A round 3, Opus N-1): the record and the veto's Reject are E-1 step 13's, reached at NextNumIn. With
sequence validation off, an inbound Reject off NextNumIn takes E-1 10m, 028's deliver-without-advance: `fromAdmin` with
no record, and a veto there writes no Reject, as for every admin MsgType on that branch. That path is OUT, follow-up
F-8 (spec, Out of scope).

**GapFill**, validation on, in `on_inbound_active_gap_fill_` after the +1 persist:
1. `fromAdmin`; parse failure / throw as above.
2. Veto: the Reject (372=4, E-5's reason), return: NewSeqNo not applied, the resend state untouched.
3. Accepted: `apply_inbound_sequence_reset` as today.

A GapFill refused before this arm (an empty field, E-1 steps 5a/5b; contract C-9a pair E10) is not consumed (35=4,
S-R27): the gap it answered stays open until the peer resends it, and with a resend outstanding the resend gap deadline
(`resend_gap_deadline_`, whose first test reads a 35=4 as not advancing) ends the session with its Logout.

## E-8. PossDup stage 1 (FR-016, FR-017; D11; spec D-11)

In `on_inbound_active_poss_dup_`, each refusal is consumed (at the expected number; never 35=A, and 35=4 never
reaches stage 1) and writes one Reject. "Absent" is the field's presence bit unset; "empty" is the bit set with an
empty view (E-3); `first_empty_tag` is not read here, because a PossDup Logout (exempt from step 5b) may carry an
earlier, unrelated empty field:

| 122 | 52 | Reject |
|---|---|---|
| absent | — | 1, 371=122 (Arm C, CONFORMS) |
| empty | — | 4, 371=122 (Arm C) |
| unparseable | — | 6, 371=122 (RC#1, was 1) |
| parses | absent | 1, 371=52 |
| parses | empty | 4, 371=52 |
| parses | unparseable or out of range | 6, 371=52 (was: fall through) |
| parses | parses, 122 > 52 | 10, 371=122, then the Logout (Arm D, CONFORMS) |

For a Logout frame: no reply Logout, no `fromAdmin`, no reset; the session stays Active.

## E-9. Unsupported MsgType (FR-007; D10; spec D-12)

| MsgType | Judging table defines it | BeginString | Answer |
|---|---|---|---|
| application | no | any | Reject 11, no 371 |
| application | yes | FIX.4.2 and above | BusinessMessageReject 380=3 |
| application | yes | below FIX.4.2 | Reject, Text "Unsupported message type" |
| A (Logon while Active) | — | any | Reject 99 (row 24b, IN; D-12; with an Application, row 24a, OUT, F-3) |

`build_inbound_business_reject_` gains the BusinessRejectReason; the `fromApp` veto passes 0 (D-1).

## E-10. Configuration (FR-018; D12)

| Surface | Key | Default | Note |
|---|---|---|---|
| C++ | `SessionConfig::session_status_on_too_low_logout` (proposed) | false | effective on FIXT.1.1 only |
| TOML | session scalar `session_status_on_too_low_logout` | false | `scalar_mappers.cpp`; the known-key list in `toml_config_loader.cpp`; a misspelt key is refused as an unknown key (`reason_class::unknown_key`), as every unknown session key is |
| C ABI | none | off | a C session runs with it off (1.19's `write_timeout_ms` precedent) |
| Python | none | off | SWIG over the C ABI |

`build_logout` gains a trailing defaulted SessionStatus (0 = absent).

## E-11. `Session::open()` (FR-020; D13)

Pre-mutation checks, in order: a second open; the executor; direct executor with spin locks; the backpressure value;
a null dictionary; the dictionary snapshot's provenance (a non-FIXT session's `inbound_tv_` is resolved here); **a null effective clock (`clock_override`, else `EngineConfig::clock`) → `clock_not_set`** (new; S-R71 (2)); then the checks that follow.
Nothing observable changes before the last check passes.

## E-12. I-5, amended (005's data model is not edited)

005's I-5 "no Reject or Logout is itself rejected" becomes, from 108: a Logout is not Rejected for its SendingTime or
by the dictionary (follow-up F-5); an inbound Reject is Rejected when it fails validation, SendingTime or CompID, or
when `fromAdmin` vetoes it; at most one Reject answers any inbound frame, and fixpp never answers its own write (a frame fixpp wrote; a peer frame
that copies one is the peer's, answered as any inbound Reject).

## E-13. What changes layout

- `FrameHeader` (internal header): the members E-3 names.
- `Session::ending_wait_state` (public header, private member type): the identity flag (E-6).
- `Session` (public header, private members): the mark's and the owed record's reason (E-5); the composed-Text buffer
  is a local, not a member.
- `SessionConfig` (public): one `bool` (E-10). Re-derive the size pins before and after (quickstart C-5):
  `git grep -nE 'sizeof\((fixpp::session::)?(SessionConfig|Session|FrameHeader|ending_wait_state|peer_logout_mark)\)' -- include src tests bench`,
  and the same for each by-value holder of a type that grows (re-derive the holders with
  `git grep -nE 'SessionConfig [a-z_]+;' -- include src`). Known positive for the grep's form: the same pattern with
  `OffsetTable::Config` finds its test-side pin in `tests/wire/offset_table_test.cpp`; a run that does not find it is
  broken, and a zero for 108's types proves nothing without it. Then a full `-k 0` build (T214's), the instrument of
  record: a pin the grep misses still fails to compile there.

## E-14. The reused helpers' contracts (Gate A round 1, root cause 2)

What each helper 108 reuses writes, arms or claims, read in source at `43b56978`. A 108 site that needs something a
helper does not do names the variant here instead of assuming it.

| Helper | Inputs → effect | What 108 needs instead, where it differs |
|---|---|---|
| `build_reject_with_text` (`src/session/admin_messages.cpp`) | 45 always; 371 when the tag > 0; 372 when non-empty; **373 always** (a negative reason rendered as 0); 58 when non-empty | 373 omitted by S-R10's shape → the internal encoder (E-2) |
| `consume_rejected_seqnum_` | skips 35=A and 35=4 (QuickFIX C++'s `generateReject` does not increment for a Logon or a SequenceReset either); `check_inbound` at the expected number only; then `note_inbound_advance_` and the persist (a suspension); overflow → Disconnected and the error | used as is, the skip kept (S-R27); the persist is a suspension the S-R18 re-read follows |
| `note_inbound_advance_` | closes a filled resend gap; **wakes 103's bound** when NextNumIn passes a pending mark's number | the identity arm claims the mark before calling it (E-6 step 0a) |
| `send_ending_logout_` | absorbs at entry on `ending_in_progress_()` (narrower than `own_logout_on_the_wire_()`); **35=5 → the reply kind, no wait**, else R-2 with the wait; claims a pending mark; after its Logout acts on the owed outcome (reset, or the owed Reject through `inbound_reject_best_effort_leaf_`) | the identity arm tests `own_logout_on_the_wire_()` itself first (E-6 step 0); the 35=5 kind is S-R19's answer; it takes the pending receipt owner only for a claim it moved itself, so it gains a parameter carrying the identity arm's claim and receipt (E-6 step 0a) |
| `end_session_silently_` | absorbs on `ending_in_progress_()`; else Disconnected, the owed claim dropped | no longer called by Guard (2) in Active (E-6 replaces it) |
| `inbound_reject_best_effort_leaf_` | writes 373=3, no 371, no 58 | takes a `reason` with no default (research D3) |
| `own_logout_on_the_wire_()` | an ending wait armed from Active, or LogoutSent, or the Logout owner held (`logout_in_flight_`) | S-R18's predicate (E-6, E-15) |
| `ending_wait_state` | records the wait's phase, kind, entry state, cut and deadline; nothing records which ending armed it | the identity flag (E-6), so step 3a ends only the identity Logout's wait (S-R26, S-R31; S-R32) |
| `on_inbound_logout_sent_`'s 35=5 branch (inline, not a callable helper) | the receipt; `classify_received_logout`'s frame class; `fromAdmin` by class; `record_state_transition_(Disconnected)`; the reset point under `reset_on_logout`; then `end_logout_wait()`, which sets `logout_confirmed_` and wakes `close()`'s phase 1 | step 3a's correct-identity branch (E-6, S-R31) repeats the branch's steps with `resolve_ending_wait_` in place of `end_logout_wait()` (the identity wait is `ending_wait_`, not phase 1's) and `record_disconnected_unless_already_` as `on_inbound_ending_response_` records it; whether the class logic is shared or duplicated is the implementer's choice, its outcome per frame class is not |
| `ArgValue::from_inline` | keeps the first 15 bytes of a string, silently | the record adds Text's length (E-7, D-20) |
| `parse_and_dispatch_` | parses over the inbound buffer and runs the callback; a `parse_failed` outcome does not run it, and each late inbound caller closes on it (the late-parse close, `close_on_late_parse_failure_`, 093 contract C-3 I-4) | the inbound Reject's site closes only when a callback was owed (E-7 step 3) |

## E-15. S-R18's test sites (FR-025; spec D-15; S-R21, S-R28)

**The rule, in number-assignment terms (S-R28).** No Reject (nor BusinessMessageReject) that an IN row writes is
assigned an outbound number once `own_logout_on_the_wire_()` holds (the Logout owner taken, an ending wait armed from
Active, or LogoutSent). Each IN arm reads the predicate at its own site: at entry; after each of the arm's **own**
suspensions (the persist inside `consume_rejected_seqnum_` or the identity advance); and as the last statement before
its Reject leaf's call (107 R8's "read before the leaf" form). Holding at any of those reads, it writes no Reject; the
arm's other effects stand (the frame is not processed; a number it consumed stays consumed). Guard (3)'s site, whose
refusal also ends the session, calls no `send_ending_logout_` once a read holds (spec D-23), so a frame it refuses while
fixpp's own Logout is on the wire does not end the session: in `close()`'s phase 1, where `send_ending_logout_` does not
absorb (it tests `ending_in_progress_()`), the base records Disconnected at the frame. The identity arm's rule is E-6 step 0; the other sites' refusals write a
Reject and end nothing of their own; the resend gap deadline the validate gate's slow path runs first keeps its
ending.

**S-R56: no write after the session has recorded Disconnected.** Each site's reads after its own suspensions and its
read before its leaf's call also test whether the session has recorded Disconnected (`disconnected_recorded_()`, read with the predicate through `writes_withheld_()`, S-R76 (g)): a
terminal `close()` records it with no suspension after its commit of closing, so a site that resumes after one writes
nothing and owes nothing (the owed record dropped, the receipt released). The leaves do not test it: they also serve
writers outside 108 (B51's class) and 107's owed-claim Rejects, which `close(graceful)` and the reply Logout's writer
write after Disconnected by design. One site does not read it (S-R60 (7)): the Reset-mode veto
(`on_inbound_active_sequence_reset_`), where nothing yields the strand between the frame's entry in Active and the
Reject's `assign_outbound` (`fromAdmin` runs synchronously and the arm persists nothing before it), so no cell could reach
it; it reads FR-025's predicate, which can hold at its entry. A suspension added there before the Reject brings the read
back. Re-derive: read `on_inbound_active_` from its entry to its call of the arm, then the arm to its leaf's call, for a
`co_await` that can suspend.

**Why no read follows the leaf's own suspensions.** Between that last read and the leaf's `assign_outbound` nothing
yields the strand: the leaf stamps, peeks and builds synchronously, the split macros' awaits
(`FIXPP_INBOUND_SPLIT_AWAIT`, `FIXPP_INBOUND_SPLIT_ENTRY`) are immediately ready, and `SeqnumManager` never holds its
`async_mutex` across a suspension, so the lock is granted inline on the strand. The Reject is therefore numbered before
any Logout begun later (`run_logout_phase1` takes the owner before its own peek), and the stores refuse `seq != next`,
so the Reject reaches the wire first: the order FIX 4.4 Vol. 2 p. 25 asks for. A read after `assign_outbound` could only
drop a numbered frame, which opens an outbound gap or, through `take_back_outbound`, breaks the Logout's store order
(Gate A round 2, Codex #2, not applied). Re-derive the premise: read each `SeqnumManager` member in
`src/session/seqnum_manager.cpp` for a `co_await` inside its locked section, and the leaves
(`emit_session_reject_`, `inbound_reject_leaf_`, `inbound_reject_best_effort_leaf_`, `inbound_business_reject_leaf_`)
for an await before `assign_outbound`. The cell `Refusal108.RejectNumberedBeforeLogout_CloseDuringStore` measures it.

**The sites**: the validate gate's slow path (`on_inbound_active_validate_failed_`: FR-001 to FR-004, FR-009, FR-026's
absent CompID (E-1 step 5c), and row 3's `refuse_active_frame_` refusals, which take the same path), Guard (3)'s (`on_inbound_active_sending_time_reject_`:
Reject 10 for every MsgType it checks, row 7), the veto sites (`on_inbound_active_from_admin_failed_`, the GapFill veto
in `on_inbound_active_gap_fill_`, the Reset-mode veto in `on_inbound_active_sequence_reset_`), the unsupported arm
(`on_inbound_active_unsupported_`, rows 23 and 24b), stage 1 (`on_inbound_active_poss_dup_`, FR-016, FR-017: its IN rows of E-8, the 52 leg, the unparseable 122 and the
empty 122, read as conditions on the row's tag and reason, (122, 4), (122, 6), (52, 1), (52, 4) and (52, 6) (S-R57 (2):
one refusal block serves every refusing row), not at the function's entry, so Arm C's absent-122 Reject 1, (122, 1),
and Arm D, CONFORMS rows 9 and 11, are not suppressed) and the
identity sub-arm (E-6). Not the shared leaves: CONFORMS rows 2, 20 and 22 keep their behaviour, as rows 9, 11 and 28 do (F-7), and 107's
owed-claim Rejects keep 107's routing (spec D-16, S-R22). Re-derive the sites with the class table's two-pass recipe.

## E-16. The absent CompID (FR-026; S-R33; spec D-22)

**Where**: E-1 step 5c, in `on_inbound_active_` after the validate gate (5a) and the empty-value test (5b) and before
Guard (3), on every session, in Active and LogonReceived, for any MsgType and whatever `check_comp_id`:
`!hdr.sender_comp_id_present` names 49; else `!hdr.target_comp_id_present` names 56. It takes the `validate_failed`
slow path as 5b does: the resend gap deadline first, then `consume_rejected_seqnum_` (not for 35=4 or 35=A), then the
shaped Reject 373=1 with 371 = the tag and Text "Required tag missing", under E-15's predicate. The frame is not
processed; the session stays up. One exception: a Logout that ends the identity Logout's wait is decided by step 3a
(E-6), which runs first and reads the received views, so with `check_comp_id` off a correctly identified Logout
without 49 or 56 is processed there.

**Why it answers as a validating session does (S-R33's re-derivation, read at `43b56978`).** The XML loader expands
the dictionary's `<header>` into every message's required list ahead of the body (`LoaderState::finalize`; re-derive
with `git grep -n 'expand_field_list(header_node_' -- src/dictionary/xml_loader.cpp`, the known positive: a reading
that does not find this call has not answered the question). The Orchestra loader keeps 49 and 56 in that list whatever
the header componentRef's presence (`is_header_trailer_tag` in `src/dictionary/orchestra_loader.cpp`). The stock
dictionaries declare both `required='Y'` in `<header>` (`git grep -nE "name='(Sender|Target)CompID' required='Y'" --
dictionaries`). So `required_fields(msg_type)` holds 49 and 56 for every message, and the validator's required-fields
step (`dictionary_driven_validator`, "Step 2") answers an absent one with `wire_required_field_missing`, which
`wire_error_to_session_reject_reason` maps to 1, naming the tag. That holds whatever `check_comp_id` says, in Active
and LogonReceived, for every MsgType the gate validates (all but 35=5; 35=3 from FR-009). Step 5c gives a session
without a validator the same answer at the same point. It also answers 35=5, which the gate never validates, so both
session kinds answer it alike. With the stock dictionaries the gate answers first on a validating session, so there 5c
is reached by a 35=5 frame, or under a dictionary that does not declare 49 or 56 required.

**Choices beyond S-R33's text** (spec D-22, ruled as S-R34): 35=5 included, with no
processing (C++'s `FieldNotFound` catch answers a Logout with Reject 1 too); `check_comp_id` off included and
LogonReceived included (the gate already answers both, so "alike" needs them); the 49 and 56 presence bits (E-3), so that a
Logout's present but empty 49 or 56 stays step 7's. Departures from C++, recorded: an application MsgType on FIX.4.2
and above gets Reject 1, where C++ answers BusinessMessageReject 380=5; a 35=A keeps the session, where C++
disconnects; a frame that also has a wrong BeginString gets step 4's Logout, where C++ tests presence first; a frame
that also has an empty field gets 4 naming that field (step 5a or 5b runs first, FR-012), where C++ answers 1 (its
presence test precedes `validate`).
