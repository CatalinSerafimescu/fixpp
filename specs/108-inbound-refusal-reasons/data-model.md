# Data model: 108 — Inbound refusal reasons

Entities, their fields and the order of steps. Research decisions D1–D19 ([research.md](research.md)) give the
reasons; the contract ([contracts/inbound-refusal-reasons-108.md](contracts/inbound-refusal-reasons-108.md)) gives what
is observed. Names marked "proposed" are the implementer's to confirm; behaviour is not.

## E-1. The Active arm's order (FR-012; D7)

`Session::on_inbound_active_` (Active and LogonReceived). Ahead of the state test, unchanged: `fixt_routes_unbound_()`
(class row 1a, invariant) and the 103 acknowledgement drain (row 1b) return with the frame disregarded. After the route
and `scan_frame_header`:

| Step | Test | Answer (slow kind / sub-arm) | Change |
|---|---|---|---|
| 1 | third field not 35 | garble record, return | — (an empty 35 is not garbled, S-R17) |
| 2 | header-scan fault | `dispose_unparseable_` | — |
| 3 | liveness refresh | — | its no-clock comment corrected (FR-020) |
| 4 | **BeginString** ≠ the session's | Active: `identity_refused` (E-6); LogonReceived: silent ending | moved ahead of step 5; was silent |
| 5a | **validating**: `refuse_active_frame_`, then `validate_inbound_` unless 35=5 | `validate_failed` | 35=3 no longer skipped; the validator's order is E-4's |
| 5b | **not validating**: `hdr.first_empty_tag` ≠ 0 and 35 ≠ 5 | `validate_failed` with reason 4 and that tag (E-3; 35 included, S-R17) | new |
| 6 | **SendingTime** (Guard (3)), unless 35=5 | `sending_time_reject` | 35=3 checked; the clock condition removed |
| 7 | **CompID** (`check_comp_id`) | Active: `identity_refused`; LogonReceived: silent ending | moved behind step 6; was silent |
| 8 | 105's ending-response test (armed wait, 35=5) | `ending_response` | — |
| 9 | Reset-mode SequenceReset | `sequence_reset` | — |
| 10 | Guard (4): MsgSeqNum 0 / too high / stage 1 / `check_inbound` | as today; stage 1 per E-8 | — |
| 11 | GapFill | `gap_fill` (E-7) | `fromAdmin` added |
| 12 | Logout | `logout` | — |
| 13 | **Reject** (35=3): the log record (E-7) | falls through to step 14 | early return removed; record new |
| 14 | Active: `fromAdmin` for admin types (0, 1, 2, 3) | veto → `from_admin_failed` (E-5) | 3 now dispatched |
| 15 | 35=3: the persist | return | — |
| 16 | Heartbeat, TestRequest, ResendRequest, unsupported (E-9), `fromApp` | as today | unsupported's answer per E-9 |

A step-4 or step-7 failure while `own_logout_on_the_wire_()` holds is absorbed (W-8; S-R18), NextNumIn kept; that
predicate is wider than the `ending_in_progress_()` that `end_session_silently_` tests today (E-14). Every Reject an IN
row writes from steps 5 to 16 is subject to the same predicate (E-15).

## E-2. The Reject's shape (FR-005; D1)

**Inputs**: the judging table — on a FIXT session the transport route's owner (`transport_route_`), else
`inbound_tv_` (research F-14); when it does not define MsgType 3, today's shape is kept — and the site's `ref_tag_id`, `ref_msg_type`, `reason` and `text`.
**Output**: the fields handed to a session-internal encoder (proposed `detail::build_shaped_reject`, research D1)
that takes explicit presence for 371, 372, 373 and 58. Not `build_reject_with_text`: it writes 373 on every call (E-14).

| Field | Written when | Value |
|---|---|---|
| 45 | always | the rejected frame's MsgSeqNum (as today) |
| 371 | tag ≠ 0 and the table declares 371 on MsgType 3 | the tag |
| 372 | MsgType non-empty and the table declares 372 on MsgType 3 | the MsgType (the over-ceiling retry without it is kept) |
| 373 | the table declares 373 on MsgType 3 and `enum_valid(373, reason)` | the reason |
| 58 | a site text, a reason literal, or "Other" when 373 was dropped for 99 | as C-1.2; "<text> (<tag>)" when 371 was dropped and a tag exists |

**Where**: a private step of `Session` (proposed `shape_session_reject_`) called by `build_inbound_reject_` and by
`apply_inbound_sequence_reset`'s build site; the composed Text lives in a bounded stack buffer of the caller's frame.

## E-3. `FrameHeader::first_empty_tag` (FR-004; D6)

- **Field** (proposed name): `std::uint16_t first_empty_tag = 0` in `fixpp::session::detail::FrameHeader`
  (`src/session/scan_frame_header.hpp`, an internal header: no public layout).
- **Set** by `scan_frame_header` once, at the first field read without a fault whose value is empty and whose tag is
  none of 8, 9, 10, 34 (35 is recorded: S-R17). A later fault leaves it as set (the fault path runs first in E-1 anyway).
- **Read** only by E-1 step 5b.
- **Invariant**: when set, the frame holds a field with that tag and an empty value, before any later empty field.

## E-4. The validator's per-field order and its errors (FR-001 to FR-003; D5; D-8)

`dictionary_driven_validator::check_fields` (and the envelope branch), per field in wire order:

| Order | Check | Error | 373 |
|---|---|---|---|
| 1 | value empty | `wire_field_value_empty` (new slot) | 4 |
| 2 | format (`check_field_type`): Int, Length, Char, Float, Boolean | `wire_invalid_field_format` (existing slot) | 6 |
| 2 | Float precision loss | `wire_field_value_truncated` | 6 |
| 2 | Float overflow (`decimal_overflow`: valid syntax, outside fixpp's range; spec D-18) | `wire_field_value_out_of_range` | 5 |
| 3 | enumeration (`enum_valid`) | `wire_field_value_out_of_range` | 5 |
| 4 | membership | `wire_unexpected_tag` / `wire_undefined_tag` | 2 / 0 |

The steps before the field walk (the failed-build fault walk, the header-order check, the MsgType check) and after it
(required fields, groups) are unchanged. `validate_field` applies orders 1–3. `wire_error_to_session_reject_reason`:
add `wire_field_value_empty → 4` and `wire_invalid_field_format → 6`; default 99. C mapping
(`src/capi/error.cpp`): `wire_field_value_empty → FIXPP_ERR_WIRE_CONFORMANCE`.

## E-5. The veto's reason (FR-005; D2–D4)

- **Source**: `cb_r.error()` of `parse_and_dispatch_` when it is not `app_callback_threw`.
- **Mapped** by `wire_error_to_session_reject_reason` at the site that writes the Reject.
- **Carried** across 107's mark: `peer_logout_mark` gains `std::uint8_t veto_reason` (proposed; set with `vetoed`);
  the owed record's `reject` outcome gains the same next to `ref`. Every claim site passes it to
  `inbound_reject_best_effort_leaf_`, whose `reason` parameter has no default (D3).
- **Layout**: private `Session` members change (recorded in B&L).

## E-6. The identity refusal (FR-010, FR-011, FR-013; D8)

Sub-arm (proposed `on_inbound_active_identity_refused_`), inputs: the kind (`begin_string`, `sender_comp_id`,
`target_comp_id`; 49 wins when both CompIDs are wrong), the received value, the frame header.

| Step | BeginString | CompID |
|---|---|---|
| 0 | `own_logout_on_the_wire_()` (S-R18) → absorb, NextNumIn kept, return | same |
| 0a | claim a pending too-high mark, synchronously (`claim_peer_logout_none_`, `record_owed_claim_`; spec D-14); an unvetoed moved claim under `reset_on_logout` takes the `pending_receipt_owner` here; any later exit before step 3 releases it and drops the owed record (`drop_owed_claim_unless_in_flight_`) | same |
| 1 | NextNumIn + 1 at the expected number whatever 34 says (`check_inbound` of the expected number, `note_inbound_advance_`, persist); overflow → silent ending (0a's exit rule) | `consume_rejected_seqnum_` (expected number only); its overflow error → 0a's exit rule |
| 1b | re-read `own_logout_on_the_wire_()`: holding → stop, nothing written | same |
| 2 | — | Reject 9, 371 = 49 or 56, 372, Text "CompID problem" (E-2's shape); then re-read as 1b |
| 3 | `send_ending_logout_` given 0a's claim and receipt (it does not re-claim), Text "Incorrect BeginString: received <x>, expected <y>" | `send_ending_logout_`, Text "Incorrect <field>: received <value>" |
| 4 | not 35=5: the R-2 Logout arms the wait (B-105-2), then the disconnect; 35=5: the reply Logout, no wait, the disconnect (S-R19). The owed outcome of step 0a rides with this Logout (107 R27/R28; spec D-16) | same |

The frame is never processed: no `fromAdmin`, no `fromApp`, no reset.

## E-7. The inbound Reject and the GapFill (FR-008, FR-009, FR-014; D9; D-9)

**Inbound Reject**, Active, past E-1 steps 4–10 (so already consumed by `check_inbound`):
1. The record: one `FIXPP_SLOG` at `warn` (proposed text "inbound Reject: RefSeqNum={} RefTagID={} RefMsgType={}
   SessionRejectReason={} Text={}"), numbers by `from_u64` (absent fields as 0 / empty), 372 and 58 by
   `from_inline`; registered in `src/log/format_registry.cpp`; no rate gate (D-9). Written before `fromAdmin`, so every Reject past
   its checks is logged, vetoed or not, delivered or not.
2. `fromAdmin` (Active, Application registered). A late parse failure: close (092 C-6). A throw: terminal close. A
   veto: `on_inbound_active_from_admin_failed_` → persist, then the Reject (45 = this frame's 34, 372=3, E-5's reason).
3. `persist_inbound_advance_`; stay.

**GapFill**, validation on, in `on_inbound_active_gap_fill_` after the +1 persist:
1. `fromAdmin`; parse failure / throw as above.
2. Veto: the Reject (372=4, E-5's reason), return: NewSeqNo not applied, the resend state untouched.
3. Accepted: `apply_inbound_sequence_reset` as today.

## E-8. PossDup stage 1 (FR-016, FR-017; D11; spec D-11)

In `on_inbound_active_poss_dup_`, each refusal consumes at the expected number and writes one Reject:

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
| A (Logon while Active) | — | any | Reject 99 (row 24, OUT; D-12) |

`build_inbound_business_reject_` gains the BusinessRejectReason; the `fromApp` veto passes 0 (D-1).

## E-10. Configuration (FR-018; D12)

| Surface | Key | Default | Note |
|---|---|---|---|
| C++ | `SessionConfig::session_status_on_too_low_logout` (proposed) | false | effective on FIXT.1.1 only |
| TOML | session scalar `session_status_on_too_low_logout` | false | `scalar_mappers.cpp`; the known-key list in `toml_config_loader.cpp` |
| C ABI | none | off | a C session runs with it off (1.19's `write_timeout_ms` precedent) |
| Python | none | off | SWIG over the C ABI |

`build_logout` gains a trailing defaulted SessionStatus (0 = absent).

## E-11. `Session::open()` (FR-020; D13)

Pre-mutation checks, in order: a second open; the executor; direct executor with spin locks; the backpressure value;
a null dictionary; **a null effective clock (`clock_override`, else `EngineConfig::clock`) → `clock_not_set`** (new).
Nothing observable changes before the last check passes.

## E-12. I-5, amended (005's data model is not edited)

005's I-5 "no Reject or Logout is itself rejected" becomes, from 108: a Logout is not Rejected for its SendingTime or
by the dictionary (follow-up F-5); an inbound Reject is Rejected when it fails validation, SendingTime or CompID, or
when `fromAdmin` vetoes it; at most one Reject answers any inbound frame, and fixpp never answers its own write.

## E-13. What changes layout

- `FrameHeader` (internal header): one member (E-3).
- `Session` (public header, private members): the mark's and the owed record's reason (E-5); the composed-Text buffer
  is a local, not a member.
- `SessionConfig` (public): one `bool` (E-10). Re-derive the size pins before and after:
  `git grep -nE 'sizeof\((fixpp::session::)?(SessionConfig|Session|FrameHeader)\)' -- include src tests bench`, then a
  full `-k 0` build.

## E-14. The reused helpers' contracts (Gate A round 1, root cause 2)

What each helper 108 reuses writes, arms or claims, read in source at `43b56978`. A 108 site that needs something a
helper does not do names the variant here instead of assuming it.

| Helper | Inputs → effect | What 108 needs instead, where it differs |
|---|---|---|
| `build_reject_with_text` (`src/session/admin_messages.cpp`) | 45 always; 371 when the tag > 0; 372 when non-empty; **373 always** (a negative reason rendered as 0); 58 when non-empty | 373 omitted by S-R10's shape → the internal encoder (E-2) |
| `consume_rejected_seqnum_` | skips 35=A and 35=4; `check_inbound` at the expected number only; then `note_inbound_advance_` and the persist (a suspension); overflow → Disconnected and the error | used as is; the persist is a suspension the S-R18 re-read follows |
| `note_inbound_advance_` | closes a filled resend gap; **wakes 103's bound** when NextNumIn passes a pending mark's number | the identity arm claims the mark before calling it (E-6 step 0a) |
| `send_ending_logout_` | absorbs at entry on `ending_in_progress_()` (narrower than `own_logout_on_the_wire_()`); **35=5 → the reply kind, no wait**, else R-2 with the wait; claims a pending mark; after its Logout acts on the owed outcome (reset, or the owed Reject through `inbound_reject_best_effort_leaf_`) | the identity arm tests `own_logout_on_the_wire_()` itself first (E-6 step 0); the 35=5 kind is S-R19's answer; it takes the pending receipt owner only for a claim it moved itself, so it gains a parameter carrying the identity arm's claim and receipt (E-6 step 0a) |
| `end_session_silently_` | absorbs on `ending_in_progress_()`; else Disconnected, the owed claim dropped | no longer called by Guard (2) in Active (E-6 replaces it) |
| `inbound_reject_best_effort_leaf_` | writes 373=3, no 371, no 58 | takes a `reason` with no default (research D3) |
| `own_logout_on_the_wire_()` | an ending wait armed from Active, or LogoutSent, or the Logout owner held (`logout_in_flight_`) | S-R18's predicate (E-6, E-15) |

## E-15. S-R18's test sites (FR-025; spec D-15)

Each IN arm reads `own_logout_on_the_wire_()` at its own site, at entry and again after every suspension before its
write, and writes no Reject (nor BusinessMessageReject) while it holds; the arm's other effects stand (the frame is not
processed; a number it consumes at the expected number stays consumed). The sites: the validate gate's slow path
(`on_inbound_active_validate_failed_`: FR-001 to FR-004, FR-009, and row 3's `refuse_active_frame_` refusals, which take
the same path), Guard (3)'s (`on_inbound_active_sending_time_reject_`: Reject 10 for every MsgType it checks, row 7), the veto sites (`on_inbound_active_from_admin_failed_`, the GapFill
veto in `on_inbound_active_gap_fill_`, the Reset-mode veto in `on_inbound_active_sequence_reset_`), the unsupported arm
(`on_inbound_active_unsupported_`, rows 23 and 24b), stage 1 (`on_inbound_active_poss_dup_`, FR-016, FR-017) and the
identity sub-arm (E-6). Not the shared leaves: CONFORMS rows 2, 20 and 22 keep their behaviour (F-7), and 107's
owed-claim Rejects keep 107's routing (spec D-16). Re-derive the sites with the class table's two-pass recipe.
