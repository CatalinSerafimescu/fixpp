# Research: 109 — Active-state refusal endings

**Base**: fixpp `7ad9389b`, read in source; nothing was built or run. Sites are named by function, enumerations by the recipe that re-derives them. Inputs: [spec.md](spec.md); in the parent repository, `decisions/speckit/109-active-refusal-endings-owner-rulings.md` and `research/findings/s3c-752-753-754-2026-12-31.md`.

## Findings that shape the decisions

- **F-1. The resend flag clears before the resend ends.** `on_inbound_active_too_high_` calls `enter_awaiting_resend(N, S - 1)` for a gap opened by frame S, and `close_filled_resend_gap_` clears it once NextNumIn passes S - 1. The ResendRequest runs to 0, so the peer resends S and everything after it too. Those frames arrive with 43=Y, at NextNumIn, with `is_awaiting_resend()` false.
- **F-2. A Logon above NextNumIn sets no flag.** With `enable_next_expected_msg_seq_num` both Logon arms tolerate it and wait for the peer's own resend. Without it, such a Logon ends the session silently, and so does every later one until the numbers are reset (fixpp#785).
- **F-3. Every Reject before Guard (4) takes its number from `parse_seqnum` and hands it to `consume_rejected_seqnum_`**, which advances only at NextNumIn, never for 35=4 or 35=A. `parse_seqnum` gives 0 for an absent, unreadable, zero or overflowing 34 alike, so none advances today. `resend_gap_deadline_` repeats the same test to decide "this frame will not advance".
- **F-4. Several sub-arms after Guard (4) parse 34 again**, and would read an overflowing one as 0. Recipe: `git grep -nE 'msg_seq_num\)' -- src/session/session.cpp`, each hit read for a frame that passed Guard (4). Known positive: the too-high Logout's call in `on_inbound_active_out_of_sequence_`.
- **F-5. `send_ending_logout_` absorbs on `ending_in_progress_()` only**, which `close()`'s phase 1 does not set. `inbound_logout_leaf_` then writes nothing, because the Logout owner is held, and the helper records Disconnected.
- **F-6. `close()` discards phase 1's result**, and joins it against `logout_disconnect_timeout_ms`. So its return code cannot depend on whether the peer answered.
- **F-7. The scan already keeps a local "a 34 was seen" flag** (`seen_34`), for the first-34 record.
- **F-8. The step 5b and 5c refusals share the validate gate's slow path** (`on_inbound_active_validate_failed_`): the gap deadline, the consume, 108's read of fixpp's own Logout, then the Reject.

## Decisions

### D1. One sub-arm for the new endings; one place that absorbs

**Decision.** One new slow kind, `refusal_ending`, carries an enumerator (data-model E-4) to one new sub-arm, which picks the Text and calls `send_ending_logout_`. It serves steps 2 (a faulted Logon, tested in the Active arm just before `dispose_unparseable_`), 4b, 8b, 10a-i and 10a-iii. The `own_logout_on_the_wire_()` read goes into `send_ending_logout_` and nowhere else: it absorbs when `ending_in_progress_()` holds, as today, or when the frame is not a Logout and fixpp's own Logout is on the wire.

**Why.** No new arm suspends before that call, so a read at its entry would only repeat the helper's. In the helper it also covers the too-low, late-OrigSendingTime and gap-deadline endings (S3c-R3). A Logout is excepted because `close()` waits for it.

**Rejected.** A read at each arm, as 108's identity arm has (that arm needs its own, since it advances and Rejects first; the others would each be one more place to forget). `on_inbound_active_out_of_sequence_` for a zero 34: with sequence validation off, its Heartbeat and delivery branches run before the too-low ending. Handling the faulted Logon inside `dispose_unparseable_`: the disposer stays the LogonReceived answer.

### D2. An unreadable 34 is one more refusal of the validate gate's slow path

**Decision.** Guard (4) sends it to `on_inbound_active_validate_failed_` with 373 = 4 or 6 and 371 = 34, as steps 5b and 5c do.

**Why.** F-8: the deadline, the persist before the Reject, and the withheld Reject are already right there. **Rejected.** A new arm (a second copy of that order).

### D3. When the default advances (FR-017; S3c-R6, S3c-R8, S3c-R11)

**Decision.** S3c-R6's table, with "a resend is outstanding" read as *NextNumIn has not passed the highest number received above it on this connection*. A 43=Y frame advances only while fixpp also knows its place in the resend. Two members: `highest_inbound_above_` and `resend_position_lost_` (data-model E-7 has the writers).

**Why not the existing flag.** By F-1 the resent tail falls in the "no resend, 43=Y" cell. Traced on the source, with N = 10, live 13 opening the gap, and 14 and 16 unreadable each time they are sent:

| Step | Flag reading | This reading |
|---|---|---|
| live 13 to 17 arrive | gap 1 opens, its end recorded as 12 | the highest number is 17 |
| resent 10 to 13 | flag clears at 13; NextNumIn 14 | NextNumIn 14 |
| resent 14 (bad) | kept | advances to 15 |
| resent 15 (good) | above 14: gap 2, a second ResendRequest from 14 | processed; 16 |
| resent 16 (bad) | flag set: advances to 15; gap 2 closes | advances to 17 |
| resent 17 (good) | above 15: gap 3, a third request from 15 | processed; 18 |
| second resend: 14 (bad) | advances to 16 | none was asked for |
| second resend: 15 (good) | below 16, 43=Y: **ignored, lost without notice** | |

One bad frame in the tail costs the flag reading an extra ResendRequest and loses nothing. Two, from a peer with one repeated defect, lose a good message. F-2's resend has the same shape. The reading chosen also covers a live message sent between two resent ones.

**Why the place must be known (Gate A round 1, Root A).** With one answer in flight, frames arrive in number order, so the true number of an unreadable resent frame is NextNumIn or higher. It is higher only if an earlier resent frame did not advance NextNumIn. Three traces lose a good message when the highest number alone decides; all need one repeated defect, not two faults:

| Trace | Frames | Highest number alone | With the lost-place bit |
|---|---|---|---|
| T-1, one answer (the review's N-4) | N=10, highest 17; resent GapFill 10 to 11 unreadable (kept, S3c-R4); good 11 ignored above N; 12 and 13 unreadable | N reaches 12; good 11 is below it and never asked for | set at good 11; 12 and 13 kept; the deadline's Logout names 10 |
| T-2, two answers (P1-1) | N=10, live 16; resent GapFill 10 to 12 clears the flag (fixpp#786); live 17 opens a second gap; both answers carry 12 unreadable | the second 12 counts as 17; good 17 is ignored | set at live 17; 12 kept; the Logout names 12 |
| T-3, two answers past the highest number (found in this rewrite) | N=10, live 16, then live 17 and 18 unreadable; resent 10 to 16, 17 unreadable (N=17, above the highest: kept); live 19 sent inside the replay opens a second gap; both answers carry 17 and 18 unreadable | N reaches 20; good 19 is ignored | **not set** by the review's two conditions, since 17 is above 16 at the second gap |

T-3 is why an unreadable live frame, met while a resend is outstanding, raises the highest number by one: its number is above it. The highest is then 18, 17 advances as part of the known resend, live 19 finds N=18 not past 18 and sets the bit, and 18 is kept. It also saves the extra request for a tail of unreadable live messages from a peer that does not interleave. T-2 and T-3 need a peer that sends live messages inside its answer; none of QuickFIX C++, QuickFIX/Go or fixpp does, and QuickFIX/J appears able to (the review's reading, not run).

**The rules compared:**

| Rule for an unreadable 43=Y frame | Loses silently | Cost |
|---|---|---|
| advance while a resend is outstanding | T-1, T-2, T-3 and the residual below | one member |
| suppress the second ResendRequest | T-1; and the live message that would have asked | changes 537 |
| always keep | the residual | every message unreadable on resend ends the session, on each connection |
| advance only after an accepted resent frame | T-2 | one member |
| **advance, but keep once the place is lost** | the residual only | the first rule plus one bool |

**Why the bit lasts for the connection.** The second answer can still be arriving after NextNumIn passes the highest number, so a value worked out again at the next gap could read "no overlap" too early. It errs towards keeping: a peer that ignores 789 (`L-027-1`), or a first answer that stops short of the highest number, sets it too. The gap deadline then ends the session with a Logout that names NextNumIn; with HeartBtInt 0 nothing does.

**What it still does not catch, and where it does not recover.** The gap deadline acts only when a frame arrives that does not advance, with sequence validation on and a heartbeat interval set.
- A message that vanished without a readable number (garbled, or disregarded under 092) just before an unreadable live one: the advance uses the vanished number, and fixpp never asks for it. Two faults in a row; not possible with the switch off and sequence validation on.
- The same between two resent messages, when the unreadable frame follows the vanished one with no readable resent frame between them.
- One stray high number, such as 34=4000000000, reads as a resend outstanding until the next connection, so every live unreadable frame is kept. The safe direction; the recorded gap end has the same problem today.
- A peer that resends without 43=Y: its unreadable resent message is kept until the gap deadline ends the session, as with the setting `false`.
- An unreadable GapFill never advances (S3c-R4), so its gap ends at the deadline, as `L-092-2` says of a faulty one.
- With sequence validation off no resend is ever outstanding, so only 43 decides: a 43=Y frame is kept.
- After any ending that keeps NextNumIn the peer's next Logon can be refused (fixpp#785).

**Rejected.** `is_awaiting_resend()` alone (the trace). Moving the flag's end to S (it drives the gap deadline and the too-high branch: 537's behaviour, out of scope). Recording numbers from frames an earlier check Rejects (no ResendRequest is sent for them, so a 43=Y frame would wrongly count as asked for). Treating a garble as "something is missing" (it would close the first residual; the frame may as well have been a duplicate, and it needs a second condition on every advance).

### D4. The advance itself (FR-005)

**Decision.** One function, `rejected_seqnum_(raw_34, hdr)`, returns the number a Reject of this frame consumes: the parsed number; or NextNumIn for an unreadable 34 that may advance; else 0. The validate gate's slow path, SendingTime, the CompID arm and `resend_gap_deadline_` all use it. The deadline takes the raw 34 as a parameter, by default the last one; the slow path hands it the 34 its refusal names (the first, where it names the third field) and uses the same one for the consume and for 45. `consume_rejected_seqnum_` is unchanged. RefSeqNum(45) keeps the parsed number, 0.

**What follows, unchanged from an in-sequence Reject:**
- The advance is persisted before the Reject is written. A failed persist ends the session with no Reject and the store's error. It adds one to the store's own number, so it neither causes nor repairs a difference left by a SequenceReset jump (`L-029-1`).
- `note_inbound_advance_` closes a gap whose end it passes, restarts the gap deadline otherwise, and wakes a pending too-high Logout's bound when it passes that Logout's number.
- At 4294967295 `check_inbound` refuses, the session ends silently and the call returns `store_seqnum_overflow`; the CompID arm returns success, as 108 has it.
- 35=4 and 35=A never advance: `consume_rejected_seqnum_`'s own rule.

**Why.** Two callers that decided separately could let the deadline end a session on a frame that advances, or Reject one that does not. **Rejected.** Setting NextNumIn directly (skips the gap and mark effects); a flag parameter on `consume_rejected_seqnum_` (every caller must then compute it).

### D5. Telling the classes apart, and the scan's cost (FR-001, FR-003)

**Decision.** `FrameHeader::msg_seq_num_present` replaces the scan's local `seen_34` (F-7). Step 4b reads it. `classify_unusable_seqnum(raw)` runs only when `parse_seqnum` returned 0. `parse_seqnum` is unchanged: it also reads other tags.

**Cost.** In the scan, one store moves from a local to the header, for frames that carry a 34. The member takes tail padding beside 108's four presence bits, read from the member order; the scan bench confirms it. In the Active arm: one byte test (4b) and one MsgType comparison (8b) per frame. Everything else is behind `parse_seqnum` returning 0.

**Rejected.** Testing the view's `data()` for null (true today by construction, and silent if the scan ever gives an empty view an address). A class enum filled in by the scan (work on every frame for a rare case).

### D6. `close()` phase 1 (FR-013; S3c-R3)

**Decision.** D1's helper change only.

**Effect on the `close()` contract.** A non-Logout frame that would have ended the session at that point no longer does, so phase 1 goes on to LogoutSent and waits. `close()` then returns at the peer's Logout or when `logout_disconnect_timeout_ms` runs out, where it returned at once; the teardown after that exchange is as today. Its return code is unchanged (F-6), in C too. A frame past the gap deadline is dropped there: `resend_gap_deadline_` still reports the ending made.

**What the change also reaches.** A too-high Logout's acknowledgement being written holds the same owner, so a too-low frame then is absorbed too, and the acknowledgement's own ending governs.

**Left as it is.** Between `close()`'s start and phase 1 taking the owner, `claim_ending_` refuses other endings, so such a frame ends the session with nothing written (spec Edge Cases). **Rejected.** Widening the absorb to `closing_or_stopped_()`: S3c-R3 names phase 1, and a frame absorbed before any Logout exists would leave nothing to end the session if the close is terminal.

### D7. An overflowing 34 (FR-007; S3c-R5)

**Decision.** After Guard (4) it stands for NextNumIn + 1, the smallest number above. The recorded gap end is then NextNumIn, which one message closes; if the peer's next number overflows too, a new gap opens. The three sub-arm sites that compare or record the number (F-4) take it from the same helper, `inbound_seqnum_(hdr)`. At NextNumIn 4294967295 the helper returns that number, so the session ends by the existing overflow rule.

For a Logout, 103's mark records NextNumIn + 1. It is acknowledged when NextNumIn passes that, or at its bound. A vetoing `fromAdmin`'s Reject quotes NextNumIn + 1 in 45 where a mark was set, a number the peer did not send, and 0 where the Logout was acknowledged at once or at the gap deadline: disclosed, no code. At NextNumIn 4294967294 the mark can end only at its bound.

With sequence validation off nothing is recorded and the frame is handled as any other above NextNumIn is.

**Rejected.** A recovery rule of its own for overflow (new machinery for a case of low reach). 4294967295 as the gap end: no in-sequence traffic closes it, every later gap is hidden, and FR-017 would keep every live unreadable frame. Widening `seqnum_t`: store format and ABI.

### D8. A second Logon with 43=Y (FR-010)

**Decision.** Step 8b lets it pass. Above NextNumIn with no resend outstanding it opens a gap before stage 1, and off NextNumIn past an expired gap the deadline ends the session on it, as on every frame that does not advance. Neither is exempted: a stalled gap must not have a frame type that can never end it. In sequence it is persisted and returns before the `fromApp` dispatch; in `on_inbound_active_out_of_sequence_` the possible-duplicate branch ignores it as it ignores a session message. The 35=A branch of `on_inbound_active_unsupported_` becomes unreachable and goes. `is_admin_msgtype` is not changed: it would send the Logon to `fromAdmin`.

### D9. The unknown TestReqID (FR-011)

**Decision.** A 112 that is present and not the pending one does nothing. `answer_pending_test_request_` returns nothing, its three callers lose their early return, and `is_earlier_test_req_id`, `test_req_id_in_window`, `test_request_id_floor_` and `test_req_id_class` are removed. The error slot `session_testreqid_mismatch` stays (slots are append-only) with its description corrected.

The 105 arm of `fuzz_session_recovery_admin_parse.cpp` goes whole: the reference, the counter and the `atexit` report, which fails a run whose counter reads 0.

**Rejected.** Keeping the window helpers with one shared outcome (code that decides nothing).

### D10. The switch's surfaces (FR-004, FR-018; S3c-R1, S3c-R7)

**Decision.** `SessionConfig::advance_on_unreadable_seqnum{true}` beside `session_status_on_too_low_logout`; the TOML scalar in `scalar_mappers.cpp` and `toml_config_loader.cpp`'s key list; `test_quickfix_parity_table.cpp`'s "no QuickFIX key" list. The C setter `fixpp_session_config_set_advance_on_unreadable_seqnum(cfg, bool)` copies `fixpp_session_config_set_reset_on_logon`: a null handle is refused, nothing else can fail. SWIG wraps it as `session_config_set_advance_on_unreadable_seqnum` with no new rule.

**The siblings** (S3c-R1's question): `validate_inbound_messages` and `reset_on_logon` have a C setter; `check_comp_id`, `validate_sequence_numbers`, `redeliver_poss_dup` and `session_status_on_too_low_logout` have none. The nearest have none, so S3c-R7 departs from that pattern, on its own ground: a default that changes C sessions with no way back.

**Version.** 1.22, BREAKING, with one added symbol; the next number if lane W merges first. **Rejected.** An environment variable or an engine-wide setting (no precedent).

### D11. Benchmarks

**Decision.** `scan_frame_header_bench` and `on_inbound_frame_bench`, paired A-B-A-B against the merge base (108's S-R15 pair). Both are tier-2 `no` rows of `bench/ci-suite.txt`, so the local run is the only evidence. **Needs the owner's window first.**

## Risks

| Risk | Answer |
|---|---|
| A re-targeted cell passes without testing its property | every one has a named mutant (quickstart §4) |
| `close()` callers that relied on the early return now wait | bounded by the same timeout; disclosed in B-109-4 and the C clause |
| A peer that sends overflowing numbers repeatedly draws one ResendRequest per closed gap | each needs an in-sequence message first; a stalled gap ends at the deadline |
| A kept number locks the next logon out | fixpp#785; said in the operator text, B-109-1 to B-109-3 |
| Lane W takes 1.22 | version text and freeze hashes are the last commit before the PR |
