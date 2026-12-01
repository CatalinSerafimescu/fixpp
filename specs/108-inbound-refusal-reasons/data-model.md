# Data model: 108 — Inbound refusal reasons

Entities, their fields and the order of steps. Research decisions D1–D18 ([research.md](research.md)) give the
reasons; the contract ([contracts/inbound-refusal-reasons-108.md](contracts/inbound-refusal-reasons-108.md)) gives what
is observed. Names marked "proposed" are the implementer's to confirm; behaviour is not.

## E-1. The Active arm's order (FR-012; D7)

`Session::on_inbound_active_` (Active and LogonReceived), after the route and `scan_frame_header`:

| Step | Test | Answer (slow kind / sub-arm) | Change |
|---|---|---|---|
| 1 | third field not 35, or 35 empty | garble record, return | the empty 35 is new (spec D-13) |
| 2 | header-scan fault | `dispose_unparseable_` | — |
| 3 | liveness refresh | — | its no-clock comment corrected (FR-020) |
| 4 | **BeginString** ≠ the session's | Active: `identity_refused` (E-6); LogonReceived: silent ending | moved ahead of step 5; was silent |
| 5a | **validating**: `refuse_active_frame_`, then `validate_inbound_` unless 35=5 | `validate_failed` | 35=3 no longer skipped; the validator's order is E-4's |
| 5b | **not validating**: `hdr.first_empty_tag` ≠ 0 and 35 ≠ 5 | `validate_failed` with reason 4 and that tag (E-3) | new |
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

An ending already in progress absorbs a step-4 or step-7 failure (W-8), as `end_session_silently_` does today.

## E-2. The Reject's shape (FR-005; D1)

**Inputs**: the judging table — on a FIXT session the transport route's owner (`transport_route_`), else
`inbound_tv_` (research F-14); when it does not define MsgType 3, today's shape is kept — and the site's `ref_tag_id`, `ref_msg_type`, `reason` and `text`.
**Output**: the fields handed to `build_reject_with_text`.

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
  none of 8, 9, 10, 34, 35. A later fault leaves it as set (the fault path runs first in E-1 anyway).
- **Read** only by E-1 step 5b.
- **Invariant**: when set, the frame holds a field with that tag and an empty value, before any later empty field.

## E-4. The validator's per-field order and its errors (FR-001 to FR-003; D5; D-8)

`dictionary_driven_validator::check_fields` (and the envelope branch), per field in wire order:

| Order | Check | Error | 373 |
|---|---|---|---|
| 1 | value empty | `wire_field_value_empty` (new slot) | 4 |
| 2 | format (`check_field_type`): Int, Length, Char, Float, Boolean | `wire_invalid_field_format` (existing slot) | 6 |
| 2 | Float precision loss | `wire_field_value_truncated` | 6 |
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
| 0 | an ending in progress → absorb, return | same |
| 1 | NextNumIn + 1 at the expected number whatever 34 says (`check_inbound` of the expected number, `note_inbound_advance_`, persist); overflow → silent ending | `consume_rejected_seqnum_` (expected number only) |
| 2 | — | Reject 9, 371 = 49 or 56, 372, Text "CompID problem" (E-2's shape) |
| 3 | `send_ending_logout_`, Text "Incorrect BeginString: received <x>, expected <y>" | `send_ending_logout_`, Text "Incorrect <field>: received <value>" |
| 4 | the wait (B-105-2), the disconnect; the mark claimed at the Logout's number (107) | same |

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
