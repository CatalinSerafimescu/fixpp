# Research: 109 — Active-state refusal endings

**Base**: fixpp `7ad9389b`, read in source; nothing was built or run. Sites are named by function, enumerations by the recipe that re-derives them. Inputs: [spec.md](spec.md); in the parent repository, `decisions/speckit/109-active-refusal-endings-owner-rulings.md` and `research/findings/s3c-752-753-754-2026-12-31.md`.

## Findings that shape the decisions

- **F-1. The resend flag clears before the resend ends.** `on_inbound_active_too_high_` calls `enter_awaiting_resend(N, S - 1)` for a gap opened by frame S, and `close_filled_resend_gap_` clears it once NextNumIn passes S - 1. The ResendRequest runs to 0, so the peer resends S and everything after it too. Those frames arrive with 43=Y, at NextNumIn, with `is_awaiting_resend()` false.
- **F-2. A Logon above NextNumIn sets no flag.** With `enable_next_expected_msg_seq_num` both Logon arms tolerate it and wait for the peer's own resend. Without it, such a Logon ends the session.
- **F-3. Every Reject before Guard (4) takes its number from `parse_seqnum` and hands it to `consume_rejected_seqnum_`**, which advances only at NextNumIn, never for 35=4 or 35=A. `parse_seqnum` gives 0 for an absent, unreadable, zero or overflowing 34 alike, so none advances today. `resend_gap_deadline_` repeats the same test to decide "this frame will not advance".
- **F-4. Several sub-arms after Guard (4) parse 34 again**, and would read an overflowing one as 0. Recipe: `git grep -n 'parse_seqnum(hdr.msg_seq_num)' -- src/session/session.cpp`, each hit read for a frame that passed Guard (4). Known positive: the too-high Logout's call in `on_inbound_active_out_of_sequence_`.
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

### D3. When the default advances (FR-017; S3c-R6, S3c-R8)

**Decision.** S3c-R6's table, with "a resend is outstanding" read as *NextNumIn has not passed the highest number received above it on this connection*. One member, `highest_inbound_above_`, is raised at Guard (4) for every frame above NextNumIn with sequence validation on, and in the two Logon arms' 789 tolerance; `begin_connection_` clears it.

**Why one predicate.** It is the simplest form: the table is one comparison of two booleans.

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

**What it still does not catch.** Each needs two independent faults, or a peer that breaks FIX; none loops within a connection without a bound except where HeartBtInt is 0:
- A message that vanished without a readable number (garbled, or disregarded under 092) just before an unreadable live one: the advance uses the vanished number, and fixpp never asks for it. Two faults in a row; not possible with the switch off.
- The same between two resent messages.
- A peer that resends without 43=Y: its unreadable resent message is kept until the gap deadline ends the session, and again on the next connection. This is the setting `false`'s behaviour.
- An unreadable GapFill never advances (S3c-R4), so its gap also ends at the deadline, as `L-092-2` says of a faulty one.
- With sequence validation off no number is recorded, so only 43 decides.

**Rejected.** `is_awaiting_resend()` alone (the trace). Moving the flag's end to S (it drives the gap deadline and the too-high branch: 537's behaviour, out of scope). Recording numbers from frames an earlier check Rejects (no ResendRequest is sent for them, so a 43=Y frame would wrongly count as asked for). Treating a garble as "something is missing" (it would close the first residual; the frame may as well have been a duplicate, and it needs a second condition on every advance).

### D4. The advance itself (FR-005)

**Decision.** One function, `rejected_seqnum_(raw_34, hdr)`, returns the number a Reject of this frame consumes: the parsed number; or NextNumIn for an unreadable 34 that may advance; else 0. The validate gate's slow path, SendingTime, the CompID arm and `resend_gap_deadline_` all use it. `consume_rejected_seqnum_` is unchanged. RefSeqNum(45) keeps the parsed number, 0.

**What follows, unchanged from an in-sequence Reject:**
- The advance is persisted before the Reject is written. A failed persist ends the session with no Reject.
- `note_inbound_advance_` closes a gap whose end it passes, restarts the gap deadline otherwise, and wakes a pending too-high Logout's bound when it passes that Logout's number.
- At 4294967295 `check_inbound` refuses, the session ends silently and the call returns `store_seqnum_overflow`.
- 35=4 and 35=A never advance: `consume_rejected_seqnum_`'s own rule.

**Why.** Two callers that decided separately could let the deadline end a session on a frame that advances, or Reject one that does not. **Rejected.** Setting NextNumIn directly (skips the gap and mark effects); a flag parameter on `consume_rejected_seqnum_` (every caller must then compute it).

### D5. Telling the classes apart, and the scan's cost (FR-001, FR-003)

**Decision.** `FrameHeader::msg_seq_num_present` replaces the scan's local `seen_34` (F-7). Step 4b reads it. `classify_unusable_seqnum(raw)` runs only when `parse_seqnum` returned 0. `parse_seqnum` is unchanged: it also reads other tags.

**Cost.** In the scan, one store moves from a local to the header, for frames that carry a 34. The member takes tail padding beside 108's four presence bits, read from the member order; the scan bench confirms it. In the Active arm: one byte test (4b) and one MsgType comparison (8b) per frame. Everything else is behind `parse_seqnum` returning 0.

**Rejected.** Testing the view's `data()` for null (true today by construction, and silent if the scan ever gives an empty view an address). A class enum filled in by the scan (work on every frame for a rare case).

### D6. `close()` phase 1 (FR-013; S3c-R3)

**Decision.** D1's helper change only.

**Effect on the `close()` contract.** A non-Logout frame that would have ended the session at that point no longer does, so phase 1 goes on to LogoutSent and waits. `close()` then returns at the peer's Logout or when `logout_disconnect_timeout_ms` runs out, where it returned at once. Its return code is unchanged (F-6), in C too. A frame past the gap deadline is dropped there: `resend_gap_deadline_` still reports the ending made.

**What the change also reaches.** A too-high Logout's acknowledgement being written holds the same owner, so a too-low frame then is absorbed too, and the acknowledgement's own ending governs.

**Left as it is.** Between `close()`'s start and phase 1 taking the owner, `claim_ending_` refuses other endings, so such a frame ends the session with nothing written (spec Edge Cases). **Rejected.** Widening the absorb to `closing_or_stopped_()`: S3c-R3 names phase 1, and a frame absorbed before any Logout exists would leave nothing to end the session if the close is terminal.

### D7. An overflowing 34 (FR-007; S3c-R5)

**Decision.** After Guard (4) it stands for NextNumIn + 1, the smallest number above. The recorded gap end is then NextNumIn, which one message closes; if the peer's next number overflows too, a new gap opens. The three sub-arm sites that compare or record the number (F-4) take it from the same helper, `inbound_seqnum_(hdr)`. At NextNumIn 4294967295 the helper returns that number, so the session ends by the existing overflow rule.

For a Logout, 103's mark records NextNumIn + 1. It is acknowledged when NextNumIn passes that, or at its bound. A vetoed mark's Reject then quotes NextNumIn + 1 in 45, a number the peer did not send: disclosed.

**Rejected.** 4294967295 as the gap end: no in-sequence traffic closes it, every later gap is hidden, and FR-017 would keep every live unreadable frame. Widening `seqnum_t`: store format and ABI.

### D8. A second Logon with 43=Y (FR-010)

**Decision.** Step 8b lets it pass. In sequence it is persisted and returns before the `fromApp` dispatch; in `on_inbound_active_out_of_sequence_` the possible-duplicate branch ignores it as it ignores a session message. The 35=A branch of `on_inbound_active_unsupported_` becomes unreachable and goes. `is_admin_msgtype` is not changed: it would send the Logon to `fromAdmin`.

### D9. The unknown TestReqID (FR-011)

**Decision.** A 112 that is present and not the pending one does nothing. `answer_pending_test_request_` returns nothing, its three callers lose their early return, and `is_earlier_test_req_id`, `test_req_id_in_window`, `test_request_id_floor_` and `test_req_id_class` are removed. The error slot `session_testreqid_mismatch` stays (slots are append-only) with its description corrected.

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
| Lane W takes 1.22 | version text and freeze hashes are the last commit before the PR |
