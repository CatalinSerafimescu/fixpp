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

### D3. When the default advances (FR-017; S3c-R6, S3c-R8, S3c-R15 to S3c-R18)

**Decision: the model report's "in-step+table".** S3c-R6's table, with "a resend is outstanding" read as *NextNumIn has not passed the highest number received above it on this connection*, and two cases that keep the number because fixpp has lost count. Three members: `highest_inbound_above_`, `last_new_message_` (consumed; not consumed; not consumed, with an unreadable one kept since the last consumed one) and `resend_position_lost_`. One function, run as each Active frame ends, writes all three (data-model E-7).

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

**Why it holds.** New messages arrive in number order. If the last one was consumed, everything an earlier answer still had to bring is behind NextNumIn, so the next gap starts one fresh answer. In one answer whose every frame was consumed, the next resent frame is NextNumIn. Either step fails only when a message vanished directly before the unreadable one.

**Evidence.** The parent repository's `research/findings/s3c-109-advance-rule-model-2026-12-31.md`: an exhaustive simulation of the rule against every order of events within its bounds, with the script. "in-step+table" lost nothing undisclosed there; every simpler rule that keeps S3c-R6's table did. E-7 as written was checked the same way, with SequenceReset-Resets, faulted frames and GapFills without 43 added; that changed one line (S3c-R18). The traces, each a cell of contract C-3:

| Trace | Frames, in short (N is NextNumIn at the start) | Lost by an earlier version |
|---|---|---|
| T-1 (N-4 of the review) | N=10; resent GapFill 10 unreadable, 11 good, 12 and 13 unreadable | 11: highest number alone |
| T-2 (P1-1) | N=10, live 16; resent GapFill 10 to 12; live 17 opens a second gap; 12 unreadable in both answers | 17: highest number alone |
| T-3 | N=10, live 16, unreadable live 17 and 18; live 19 sent inside the replay; 17 and 18 unreadable again | 19: that plus the review's two conditions |
| L-1 | N=1, live 2, live 3 garbled; resent 1 and 2; live 4 opens a second gap; first answer's 3 good, second answer's 3 unreadable | 4: S3c-R12's rule |
| L-2 | N=1, live 2, live 3 garbled, live 4 unreadable; resent 1 to 3; live 5 unreadable, then resent 4 | 4: S3c-R12's rule |
| L-3 | N=1, live 2 Rejected for another field, live 3 unreadable | 1: S3c-R12's rule |
| L-4 | N=1, live 3; resent 1 garbled, 2 Rejected for another field, 3 unreadable | 1: S3c-R12's rule |
| L-5 | N=1, live 2 and 3; resent GapFill 1, then 2 and 3, all unreadable | 2: S3c-R12's rule |

**Why the lost place lasts for the connection.** The second answer can still be arriving after NextNumIn passes the highest number. It errs towards keeping: a peer that ignores 789 (`L-027-1`) sets it at the first gap after a Logon above NextNumIn. The gap deadline then ends the session with a Logout that names NextNumIn; with HeartBtInt 0 nothing does.

**Why the raise by one stays.** The third value alone prevents the losses. Without the raise, an unreadable live message behind the gap is kept again when its resent copy is unreadable too, and the session ends at the deadline.

**What it still does not catch, and where it does not recover.** The gap deadline acts only when a frame arrives that does not advance, with a gap recorded, sequence validation on and a heartbeat interval set.
- A message that vanished without a readable number (garbled, or disregarded under 092) directly before an unreadable one in the same stream: the advance uses the vanished number, and fixpp never asks for it. Not possible with the switch off and sequence validation on.
- A message refused above NextNumIn whose own resent copy is unreadable: it is Rejected with 45=0 and passed over. Every rule that advances on a resent message has this.
- Two assumptions about the peer (S3c-R16, S3c-R17; the report's section "The engines and the answer's end", by reading). *An answer ends at the last message sent before it began*: true of QuickFIX C++, QuickFIX/J, QuickFIX/Go and fixpp. *A 43=Y message received while a resend is outstanding belongs to that answer*: not so for a new message on which the application set 43=Y (QuickFIX/J, QuickFIX/Go, fixpp's `allow_pos_dup`), nor for a possible duplicate nobody asked for, which SL §4.8.4 allows. Unreadable, such a message is taken for the next resent one. Where either fails, each unreadable 43=Y message can pass over one message without notice. No rule that advances on 43=Y can tell the two apart.
- One stray high number, such as 34=4000000000, reads as a resend outstanding until the next connection, so every live unreadable frame is kept. The safe direction; the recorded gap end has the same problem today.
- A peer that resends without 43=Y: its unreadable resent message is kept until the gap deadline ends the session, as with the setting `false`.
- An unreadable GapFill never advances (S3c-R4), so its gap ends at the deadline, as `L-092-2` says of a faulty one.
- With sequence validation off no resend is ever outstanding, so only 43 decides: a 43=Y frame is kept.
- After any ending that keeps NextNumIn the peer's next Logon can be refused (fixpp#785).

**Rejected.** `is_awaiting_resend()` alone (the first trace). "in-step", two bools without the number: it keeps the first unreadable new message after every resend and ends more sessions. The rules built on the second ResendRequest, on exactly one request, or on never counting a resent message: each loses messages in the model, or ends far more sessions. Moving the flag's end to S (it drives the gap deadline and the too-high branch: 537's behaviour, out of scope). Treating a garble as "something is missing" (the frame may as well have been a duplicate). A write at each route instead of one at the end: a frame can leave the arm in many places, and L-3 to L-5 are what a forgotten one costs.

### D4. The advance itself (FR-005)

**Decision.** One function, `rejected_seqnum_(raw_34, hdr)`, returns the number a Reject of this frame consumes: the parsed number; or NextNumIn for an unreadable 34 that may advance; else 0. The validate gate's slow path, SendingTime, the CompID arm and `resend_gap_deadline_` all use it. The deadline takes the raw 34 as a parameter, by default the last one; the slow path hands it the 34 its refusal names (the first, where it names the third field) and uses the same one for the consume and for 45. `consume_rejected_seqnum_` is unchanged. RefSeqNum(45) keeps the parsed number, 0.

**What follows, unchanged from an in-sequence Reject:**
- The advance is persisted before the Reject is written. A failed persist ends the session with no Reject and the store's error. It adds one to the store's own number, so it neither causes nor repairs a difference left by a SequenceReset jump (`L-029-1`).
- `note_inbound_advance_` closes a gap whose end it passes, restarts the gap deadline otherwise, and wakes a pending too-high Logout's bound when it passes that Logout's number.
- At 4294967295 `check_inbound` refuses, the session ends silently and the call returns `store_seqnum_overflow`; the CompID arm returns success, as 108 has it.
- 35=4 and 35=A never advance: `consume_rejected_seqnum_`'s own rule.

**Why.** Two callers that decided separately could let the deadline end a session on a frame that advances, or Reject one that does not. **Rejected.** Setting NextNumIn directly (skips the gap and mark effects); a flag parameter on `consume_rejected_seqnum_` (every caller must then compute it).

### D5. Telling the classes apart, and the scan's cost (FR-001, FR-003)

**Decision.** `FrameHeader::msg_seq_num_present` is set beside the scan's local `seen_34` (F-7). *(Amended, S3c-R47: it replaced the local at first; testing the member in its place costs instructions on every frame.)* Step 4b reads it. `classify_unusable_seqnum(raw)` runs only when `parse_seqnum` returned 0. `parse_seqnum` is unchanged: it also reads other tags.

**Cost.** In the scan, one store to the header beside the local's, for a frame that carries a 34. The member takes tail padding beside 108's four presence bits, read from the member order; the scan bench confirms it. In the Active arm: one byte test (4b), one MsgType comparison (8b) and E-7's scope guard (two values recorded, then a few comparisons and at most three plain writes) per frame. The guard lives in `on_inbound_active_`'s coroutine frame, which grows by its size; 544's allocation gate must stay green. Everything else is behind `parse_seqnum` returning 0.

**Rejected.** Testing the view's `data()` for null (true today by construction, and silent if the scan ever gives an empty view an address). A class enum filled in by the scan (work on every frame for a rare case).

### D6. `close()` phase 1 (FR-013; S3c-R3)

**Decision.** D1's helper change only.

**Effect on the `close()` contract.** A non-Logout frame that would have ended the session at that point no longer does, so phase 1 goes on to LogoutSent and waits. `close()` then returns at the peer's Logout or when `logout_disconnect_timeout_ms` runs out, where it returned at once; the teardown after that exchange is as today. Its return code is unchanged (F-6), in C too. A frame past the gap deadline is dropped there: `resend_gap_deadline_` still reports the ending made.

**What the change also reaches.** (1) The bound's acknowledgement of a too-high Logout. A frame that arrives while it is written is drained before the scan, as today, so none reaches the helper. Only an Arm D ending that was already past that test, and resumes from its held Reject, does; it is absorbed, and the acknowledgement's ending governs. (2) The liveness give-up's Logout with `logout_disconnect_timeout_ms` 0, where no ending phase is entered: a frame other than a Logout is absorbed, and the give-up records Disconnected after its write.

**Left as it is.** Between `close()`'s start and phase 1 taking the owner, `claim_ending_` refuses the endings fixpp starts, so a frame other than a Logout that would draw an ending ends the session with no Logout written; the reply to a peer's Logout is still written (X-7; spec Edge Cases). **Rejected.** Widening the absorb to `closing_or_stopped_()`: S3c-R3 names phase 1, and a frame absorbed before any Logout exists would leave nothing to end the session if the close is terminal.

### D7. An overflowing 34 (FR-007; S3c-R5)

**Decision.** After Guard (4) it stands for NextNumIn + 1, the smallest number above. The recorded gap end is then NextNumIn, which one message closes; if the peer's next number overflows too, a new gap opens. The three sub-arm sites that compare or record the number (F-4) take it from the same helper, `inbound_seqnum_(hdr)`. At NextNumIn 4294967295 the helper returns that number, so the session ends by the existing overflow rule (Disconnected, `store_seqnum_overflow` returned), unless PossDup stage 1 Rejects the frame first.

For a Logout, 103's mark records NextNumIn + 1. It is acknowledged when NextNumIn passes that, or at its bound. A vetoing `fromAdmin`'s Reject quotes NextNumIn + 1 in 45 where this Logout set the mark, a number the peer did not send, and 0 where the Logout was acknowledged at once or at the gap deadline: disclosed, no code. At NextNumIn 4294967294 the mark can end only at its bound.

With sequence validation off nothing is recorded and the frame is handled as any other above NextNumIn is.

**Rejected.** A recovery rule of its own for overflow (new machinery for a case of low reach). 4294967295 as the gap end: no in-sequence traffic closes it, every later gap is hidden, and FR-017 would keep every live unreadable frame. Widening `seqnum_t`: store format and ABI.

### D8. A second Logon with 43=Y (FR-010)

**Decision.** Step 8b lets it pass. Above NextNumIn while the session's resend flag (`is_awaiting_resend()`, not FR-017's wider reading) is clear it opens a gap before stage 1, and off NextNumIn past an expired gap the deadline ends the session on it, as on every frame that does not advance. Neither is exempted: a stalled gap must not have a frame type that can never end it. In sequence it is persisted and returns before the `fromApp` dispatch; in `on_inbound_active_out_of_sequence_` the possible-duplicate branch ignores it as it ignores a session message. The 35=A branch of `on_inbound_active_unsupported_` becomes unreachable and goes. `is_admin_msgtype` is not changed: it would send the Logon to `fromAdmin`.

### D9. The unknown TestReqID (FR-011)

**Decision.** A 112 that is present and not the pending one does nothing. `answer_pending_test_request_` returns nothing, its three callers lose their early return, and `is_earlier_test_req_id`, `test_req_id_in_window`, `test_request_id_floor_` and `test_req_id_class` are removed. The error slot `session_testreqid_mismatch` stays (slots are append-only) with its description corrected.

The 105 arm of `fuzz_session_recovery_admin_parse.cpp` goes whole: the reference, the counter and the `atexit` report, which fails a run whose counter reads 0.

**Rejected.** Keeping the window helpers with one shared outcome (code that decides nothing).

### D10. The switch's surfaces (FR-004, FR-018; S3c-R1, S3c-R7)

**Decision.** `SessionConfig::advance_on_unreadable_seqnum{true}` beside `session_status_on_too_low_logout`; the TOML scalar in `scalar_mappers.cpp` and `toml_config_loader.cpp`'s key list; `test_quickfix_parity_table.cpp`'s "no QuickFIX key" list. The C setter `fixpp_session_config_set_advance_on_unreadable_seqnum(cfg, bool)` copies `fixpp_session_config_set_reset_on_logon`: a null handle is refused, nothing else can fail. SWIG wraps it as `session_config_set_advance_on_unreadable_seqnum` with no new rule.

**The siblings** (S3c-R1's question): `validate_inbound_messages` and `reset_on_logon` have a C setter; `check_comp_id`, `validate_sequence_numbers`, `redeliver_poss_dup` and `session_status_on_too_low_logout` have none. The nearest have none, so S3c-R7 departs from that pattern, on its own ground: a default that changes C sessions with no way back.

**Version.** 1.23 (lane W took 1.22), BREAKING, with one added symbol. **Rejected.** An environment variable or an engine-wide setting (no precedent).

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
