# Research: 108 — Inbound refusal reasons

**Base**: fixpp `43b56978` (107 merged), where the source was read; the spec at `1790fd76` (clarified). Nothing below was
built or run: every "today" statement is **read, not run**, and the plan's RED cells are the measurement. No line
numbers: every site is named by its function, and every enumeration by the recipe that re-derives it.

Inputs: [spec.md](spec.md) (its Clarifications, three sessions of 2026-12-01), the parent repository's
`decisions/speckit/108-inbound-refusal-reasons-owner-rulings.md` (owner answers, S-R1 to S-R13), and the findings
`research/findings/s3-q2-q3-reject-fromadmin-empty-value-2026-11-27.md`,
`research/findings/s3-rederive-738-734-684-727-refusal-class-2026-12-01.md` and
`research/findings/w2-b96-scope-and-b106-overlap-2026-12-01.md` (parent repository).

## Findings that shape the decisions

- **F-1. Every session Reject goes through one of two builders, both reached from `Session`.**
  `Session::build_inbound_reject_` (every inbound-fed Reject: `emit_session_reject_`'s two overloads,
  `inbound_reject_leaf_`, `inbound_reject_best_effort_leaf_`) and one direct `build_reject` call in
  `apply_inbound_sequence_reset` (row 20). Both end in `build_reject_with_text` (`src/session/admin_messages.cpp`),
  which writes 371 when the tag is non-zero, 372 when the MsgType is non-empty and 373 always, on every BeginString.
  Re-derive: `git grep -nE 'build_inbound_reject_\(|build_reject(_with_text)?\(' -- src/session`.
- **F-2. The implicit 3.** The two-argument `emit_session_reject_` and `inbound_reject_best_effort_leaf_` pass 373=3
  with no 371 and no 58; `wire_error_to_session_reject_reason`'s default returns 3 (a comment calls it "other";
  SL §11.11 defines 3 as UndefinedTag). The callers are the class rows 17, 19, 23, 25 and 26 (recipe: F-1's,
  plus `git grep -nE 'emit_session_reject_\(|inbound_reject_best_effort_leaf_\(' -- src/session`).
- **F-3. The veto's error is already in hand.** `parse_and_dispatch_` returns the application's `core::error`
  through `invoke_callback_safe`, which turns a throw into `app_callback_threw`. `on_inbound_active_from_admin_failed_`
  reads `cb_r.error()` only to separate the throw. An application that returns `app_callback_threw` itself is
  read as a throw today, and stays so.
- **F-4. The header scan walks every field of every inbound frame.** `scan_frame_header`
  (`src/session/scan_frame_header.hpp`) runs in `on_inbound_active_` (and the cold arms) before any guard, on every
  session, validating or not; it reads every field to its end (it stops only at a fault) and keeps a value view for
  the header tags it names. It is the only walk over every field that runs before Guard (2), Guard (3) and the
  sequence checks (FR-012's order). `SessionConfig::validate_inbound_messages` defaults to false, so a session
  without a validator is the default.
- **F-5. A Length/Data pair with empty halves does not fault.** `length_data_carry::read_value` arms a count from the
  Length's leading digits (an empty Length counts 0) and faults only when the count does not land on the SOH that
  ends the Data. `95=<SOH>96=<SOH>` and `95=0<SOH>96=<SOH>` are read without a fault; `95=<SOH>96=abc<SOH>` faults
  (row 2). Spec D-7 follows from this.
- **F-6. The validator's per-field order** (`dictionary_driven_validator::check_fields`): membership (101 D2's step
  1a), then the enumeration (`table_view::enum_valid`), then the type (`check_field_type`). Every type-arm failure
  and every enumeration failure is `wire_field_value_out_of_range` (5); only decimal precision loss is
  `wire_field_value_truncated` (6). String, Boolean and Data pass `check_field_type` unconditionally, so an empty
  value of those types passes. QuickFIX C++'s `DataDictionary::iterate` checks, per field, has-value, then format,
  then value, then the tag's validity and its membership (spec D-8).
- **F-7. The validate gate and Guard (3) exempt 35=3 and 35=5**; Guard (2) exempts nothing; Guard (3) also needs
  `effective_clock_`. Order in `on_inbound_active_` today: garble test, fault disposition, liveness refresh, validate
  gate, Guard (2) (BeginString, then CompID), 105's ending-response test, Guard (3), the Reset-mode SequenceReset
  bypass, Guard (4).
- **F-8. The inbound Reject returns before the `fromAdmin` block**; the GapFill (sequence validation on) goes to
  `on_inbound_active_gap_fill_`, which dispatches `fromAdmin` only on its validation-off branch.
- **F-9. A pending too-high mark and the owed claim record carry a veto flag, not a reason**
  (`peer_logout_mark::vetoed`, the owed record's `reject` outcome with its `ref`; `session.hpp`). The Rejects
  they owe are written by `inbound_reject_best_effort_leaf_` at the claim sites (recipe: `git grep -n
  'inbound_reject_best_effort_leaf_(' -- src/session`, each read for its `owed` or `mark` operand).
- **F-10. `Session::open()` validates before any observable mutation** (a second open, the executor, the threading
  mode, the backpressure value, a null dictionary), then binds the executor and resolves `effective_clock_` without
  testing it; its comment names "`Engine::open`", which does not exist (the gate is `validate_engine_config`, called
  by `Engine::start()`).
- **F-11. The C ABI reaches none of the veto rows.** `CapiApplication` (`src/capi/capi_internal.hpp`) overrides
  neither `fromAdmin` nor any path that returns a veto, and no C function exposes the validator
  (`git grep -nE 'validat' -- include/fix/c_api/*.h` names only the session setter). The Python binding is SWIG over the
  C ABI (`bindings/python/fixpp.i`).
- **F-12. The framer accepts `8=FIXT.1.1` on any session**: `supported_begin_strings` (`include/fixpp/wire/framer.hpp`)
  lists every BeginString fixpp speaks, and the framer is session-agnostic; the BeginString mismatch is Guard (2)'s.
  So SC-004's FIXT.1.1-against-FIX.4.4 cell reaches Guard (2), not the garble path (read, not run: the cell's first
  assertion is that the frame is not counted as garbled).
- **F-14. On a FIXT session the session dictionary may not define the admin messages.** `open()` sets
  `inbound_tv_` (and the session route) from `cfg_.dictionary`, which on FIXT may be an application dictionary
  (`FIX50SP2.xml` defines no Reject); `bind_fixt_routes_` then points `transport_route_` at the registry's transport
  dictionary when `cfg_.dictionary` does not define the FIXT admin messages, and `select_route_` judges every admin
  frame (35=3 included) on `transport_route_`. So the table a validating FIXT peer judges a Reject by is the
  transport route's, not `inbound_tv_`.
- **F-15. An empty MsgType is not garbled today.** `scan_frame_header` sets `msg_type_is_third` from the tag alone and
  the framer tests no 35 value, so `35=<SOH>` as the third field passes the garble test: a validating session answers
  it through the validator (11), a session without one dispatches it by an empty MsgType. Spec D-13 settles it.
- **F-13. `fromAdmin`'s parse is the inbound parse buffer** (`parse_and_dispatch_`, 093), the one the Heartbeat and
  TestRequest dispatch already use on the per-message path (544's windows witness them).

## The documents (what each changed row answers to)

The spec's "What the official FIX documents say" is the authority table; this research adds only what the plan
needed and the spec did not quote.
- **The Reject message by version.** FIX.4.0 and FIX.4.1's Reject carries RefSeqNum(45) and Text(58) only; FIX.4.2
  adds RefTagID(371), RefMsgType(372) and SessionRejectReason(373) with values 0 to 11; FIX.4.3 extends 373 to 0–17;
  FIX.4.4 to 0–17 and 99; FIXT.1.1 to 0–18 and 99. Re-derive from each `dictionaries/FIX4*.xml` and
  `dictionaries/FIXT11.xml`: the `<message name='Reject'` element's fields and field 373's `enum` values. QuickFIX
  C++'s `spec/*.xml` carry the same sets (same recipe, under `reference-engines/quickfix-cpp/spec`).
- **SessionStatus(1409)** in fixpp's `FIXT11.xml` enumerates 0–8; `FIX50SP2.xml` 0–10 (same recipe on field 1409).

## The engines: QuickFIX C++'s Reject (S-R10's input)

Read in `reference-engines/quickfix-cpp/src/C++/Session.cpp` at the checkout the spec cites:
`Session::generateReject(const Message&, int err, int field)`, `Session::generateReject(const Message&, const
std::string&)` and the two `populateRejectReason` overloads.
- RefSeqNum(45): set whenever the rejected frame carries a non-empty MsgSeqNum, on every BeginString.
- **BeginString ≥ FIX.4.2** (a string comparison, so FIXT.1.1 counts as above): RefMsgType(372) when non-empty;
  SessionRejectReason(373) when the BeginString is above FIX.4.2, or is FIX.4.2 and the reason is at most 11
  (`SessionRejectReason_INVALID_MSGTYPE`). **No other value test**: on FIX.4.3 C++ writes any reason.
- **The reason's text**: a `switch` gives a literal (`Values.h`'s `SessionRejectReason_*_TEXT`) for 0, 1, 2, 4, 5, 6,
  9, 10, 11, 13, 14 and 16 and none otherwise (3, 99 and the rest). With a literal and a field (or reason 0),
  `populateRejectReason(reject, field, text)`: on a Reject at FIX.4.2 or above, 371 = the field and Text = the
  literal; below FIX.4.2, Text = "<literal> (<field>)" and no 371. With a literal and no field: Text = the literal.
  With no literal: neither 371 nor 58.
- **The text overload** (used for "Unsupported message type" below FIX.4.2): 372 at FIX.4.2 and above, 45, Text.
- **NextNumIn**: incremented when the frame is at the expected number and is neither a Logon nor a SequenceReset
  (fixpp's `consume_rejected_seqnum_` already excludes the same two).
- **The catch list in `Session::next(const Message&, …)`** maps exceptions to reasons (FieldNotFound and
  RequiredTagMissing → 1, NoTagValue → 4, IncorrectTagValue → 5, IncorrectDataFormat → 6, InvalidMessageType → 11,
  UnsupportedMessageType → BusinessMessageReject 380=3 from FIX.4.2, else the text Reject; UnsupportedVersion → a
  Logout "Incorrect BeginString" and an unconditional increment, or `nextLogout` for a Logout).

**Where S-R10's premise does not hold** (reported in spec Clarifications): the ruling expected C++ to write "on
FIX.4.2/4.3 only the reasons those versions define". C++ limits by value on FIX.4.2 only. On FIX.4.3 it writes 99,
which FIX.4.3's enumeration lacks, so a validating FIX.4.3 peer Rejects it (373=5). C++ never meets this because it
never generates 99; fixpp does (S-R1's unmapped veto). Decision D1 closes it.

## D1 — The Reject's shape (S-R10; FR-005, FR-006, FR-007, SC-010)

**Decision.** One session-internal shaping step decides, for every session Reject fixpp writes, which of 371, 372,
373 and 58 it carries. It is judged against **the table the receiving session's validate gate uses for MsgType 3**: on a FIXT session the
transport route's owner (`transport_route_`, F-14), else the session route's owner (`inbound_tv_`, non-null after
`Session::open()`). When that table does not define MsgType 3 at all, the Reject keeps today's shape (371, 372, 373 as
B-101-4 states), because no validating peer on that table could judge it:
1. 371 is written only when the tag is non-zero **and** the table declares RefTagID(371) on MsgType 3;
   372 only when the MsgType is non-empty **and** the table declares 372 on MsgType 3;
   373 only when the table declares 373 on MsgType 3 **and** `enum_valid(373, reason)`.
2. Text(58): the site's text when it has one (unchanged: the validate gate's, `dispose_unparseable_`'s,
   `refuse_active_frame_`'s, the ResendRequest's); else the reason's QuickFIX literal
   (`session_reject_reason_text`) when the Reject carries a reason; else, when 373 was dropped by step 1 and the
   reason has no literal, "Other" for 99 (SL §11.11's name; spec D-10). When 371 was dropped because the table does
   not declare it (below FIX.4.2) and the Reject has a tag, Text becomes "<text> (<tag>)", as C++'s
   `populateRejectReason` writes.
3. 45 always, as today.

On the stock dictionaries this is C++'s output on FIX.4.0, FIX.4.1, FIX.4.2, FIX.4.4 and FIXT.1.1 for every reason
fixpp writes, and departs only for 99 on FIX.4.3 (C++ writes 373=99; fixpp writes Text "Other"), which is the case
SC-010 requires. Two narrow residual differences, both kept and recorded: C++ writes no 371 when the reason has no
literal (fixpp keeps 371 where the table declares it), and C++ writes 371 for reason 0 with field 0 (fixpp never
writes 371=0).

**Where it lives.** In `Session::build_inbound_reject_` (before the build, so the over-ceiling retry without 372
keeps working on the shaped fields) and at `apply_inbound_sequence_reset`'s direct `build_reject` call, which is
routed through the same step. `build_reject` and `build_reject_with_text` stay "dumb" (their header contract): a
public C++ builder's output does not change. The composed Text needs a bounded stack buffer in the shaping step,
sized from the longest literal plus a rendered tag; a text that does not fit is cut at the buffer, never allocated.

**Reach beyond the class (disclosed).** The establishment Rejects (rows 30, 32–34, 38: the validate-first gate,
the Logon SendingTime Reject, the 1137 refusal, LogonSent's) share the builder, so their shape changes on FIX.4.0
to FIX.4.3 although S-R7 leaves their routing out of scope. Their pinning cells are re-pinned by the same recipe
(quickstart §1).

**Alternatives.** (a) A static table keyed on BeginString (C++'s rule as written): rejected, because it reproduces
the FIX.4.3 99 exposure and ignores a custom session dictionary. (b) Map 99 to a defined neighbour on FIX.4.3:
rejected, because it states a reason the application did not give. (c) Change `build_reject_with_text`: rejected
(public builder contract; F-1).

## D2 — The veto's reason, RefTagID and Text (S-R1; FR-005, FR-006)

**Decision.** Every Reject that answers a `fromAdmin` veto carries
`wire_error_to_session_reject_reason(cb_r.error())`; the map's default arm returns 99, not 3. **No RefTagID**: an
`expected_t` error carries no tag (C++'s exception does; recorded departure, spec B&L delta). **Text**: per D1 step 2
(the reason's literal; none for 99 where 373 is written). The map gains the arms this feature's slots need (D5) and
an arm `wire_invalid_field_format → 6`, so an application that vetoes with the error fixpp's own time and field parsers
return (`fix_time`) gets "Incorrect data format", as QuickFIX's IncorrectDataFormat does.

**Surfaces (S-R1's confirmation).** C ABI: no route (F-11; the veto rows stay unreachable from C, as in 107).
Python: no route (SWIG over the C ABI). No public signature changes: `Application::fromAdmin` already returns
`expected_t<void>`.

## D3 — By construction: no builder supplies a reason (S-R2; FR-006, SC-005)

**Decision.** The two-argument `emit_session_reject_` overload is removed (its callers, rows 17 and 23, call the
reasoned overload); `inbound_reject_best_effort_leaf_` gains a `reason` parameter with no default, and so does every
claim site that calls it. A census at the head (quickstart §1, recipe C-1) reads every Reject call site for a named
reason; a mutant that reinstates an implicit 3 must turn a cell RED (quickstart §4, M-2). The comments that call 3
"other" or "unsupported message type" (`on_inbound_active_unsupported_`'s, `reject_reason_map.hpp`'s header and
default arm, `emit_session_reject_`'s preamble) are corrected; each names this feature.

## D4 — The reason travels with 107's mark (FR-005; rows 25, 26)

**Decision.** `peer_logout_mark` gains the veto's reason beside `vetoed`; the owed claim record's `reject` outcome
carries it next to `ref`. Every claim site that writes the owed Reject passes the stored reason (F-9's recipe).
107's routing (R2, R8, R19, R27, R28) is untouched: only the 373 moves. The `Session` layout changes (private
members), recorded in B&L as 107 recorded its own.

## D5 — The validator: has-value, format, enumeration (FR-001 to FR-003; S-R11; D-7, D-8)

**Decision.**
- `check_fields` (both instantiations, and the envelope branch) tests each field in the order: has-value, format
  (`check_field_type`), enumeration (`enum_valid`), membership (101 D2's step 1a, moved last; D-8). The walk is still
  wire order; the first field with any fault decides.
- **Has-value**: an empty value of any type returns a new `core::error` slot **`wire_field_value_empty`** → 373=4,
  RefTagID = the tag. The framing tags 8, 9 and 10 cannot be empty here (the framer refuses the frame); 35 empty is
  the MsgType check's (`wire_invalid_msg_type`, 11), as today. `validate_field` (the single-field virtual) takes the
  same order.
- **Format** (S-R11): Int (and SeqNum, NumInGroup), Length (and DayOfMonth), Char, Float (and its decimal kinds) as
  today but returning **`wire_invalid_field_format`** (the existing slot, → 6) instead of
  `wire_field_value_out_of_range`; Boolean gains a syntax check (exactly `Y` or `N`). Float: every
  `decimal_t::parse` failure other than precision loss → `wire_invalid_field_format`; precision loss keeps
  `wire_field_value_truncated` (6). String, Data and the String-folded types: no syntax check (F-6).
- **Enumeration**: unchanged (`wire_field_value_out_of_range` → 5), now after format, so `43=X` gets 6 (owner Q3).
- `table_view::enum_valid` Floor 2 (the type-structural floor F-6 cites) is read for whether it duplicates a format
  decision that must now come first; any change stays inside `enum_valid` (the W2 overlap note's file).
- **Reason map**: `wire_field_value_empty → 4`, `wire_invalid_field_format → 6`; `wire_field_value_truncated` keeps 6;
  the default → 99 (D2).
- **Text**: `session_reject_reason_text` already carries QuickFIX's literals for 4 and 6; its derivation comment's
  recipe is re-run.

**Why reuse slot `wire_invalid_field_format` for format.** It already means "a field's value has an invalid format"
(`fix_time`, the builders), and the validator never returned it (re-derive: `grep -n wire_invalid_field_format include/fixpp/wire/validator.hpp` finds nothing at the base), so no existing validator caller changes meaning. Its
C mapping (`FIXPP_ERR_WIRE_INVALID_FRAME`) is unreached by validator output (F-11). The empty value has no existing
slot (the outbound builders' empty-value refusal is `wire_field_value_out_of_range`, kept), so one slot is appended,
at the next unused number in the wire domain (re-derive from `include/fixpp/core/error.hpp`'s wire blocks; `tools/abi_history/error_codes_v1.txt` is not touched, because no `fixpp_error_t` is added). It maps to
`FIXPP_ERR_WIRE_CONFORMANCE` in `src/capi/error.cpp` (101's precedent); its pins move:
`tests/capi/expected_error_map.csv`, `tests/core/test_101_error_completeness.cpp`, `tests/capi/error_surface_test.cpp`
and `core::error`'s name switch.

**Alternatives.** A second new slot for format: rejected (the existing slot means it). Membership kept first (101's
order): rejected by D-8 (C++'s order; owner rule).

## D6 — FR-004's detection point: the header scan (S-R6)

**Decision.** `scan_frame_header` records, in `FrameHeader`, the tag of the **first field in wire order whose value
is empty**, excluding 8, 9, 10, 35 and 34 (FR-004: 34 is row 8's; 8, 9 and 10 stay the framer's; an empty 35 is made
garbled by spec D-13, F-15). It costs one comparison per field in a loop that already slices every value, and one `std::uint16_t` member.
`on_inbound_active_` consults it **only when no validator runs** (`!(cfg_.validate_inbound_messages &&
session_route_.validator)`), after the BeginString check (FR-012), and not for 35=5 (S-R4): it builds an
`InboundValidation` with `validate_outcome::reject`, reason 4 and the tag, and takes the existing
`validate_failed` slow path, so the gap-deadline test, `consume_rejected_seqnum_` (the frame's number at the
expected one, persisted) and the Reject are the validate gate's. On a validating session the validator's walk decides
(D5), which keeps C++'s per-field order for a frame with several faults.

**Cost (§VIII.2).** The scan runs on every inbound frame of every session, in every state, so this is a parse-path
change: a paired base-against-candidate run of `scan_frame_header_bench` and `on_inbound_frame_bench`, A-B-A-B
min-per-tree on one machine (quickstart §6). Both rows are `no` in `bench/ci-suite.txt`'s tier-2 column, so CI
checks execution and schema only; the local paired run is the evidence, recorded in the PR. `ci-suite.txt` is not
changed (no new bench binary; promotion to `paired` is §2a's irreversible step and needs §6a's evidence). Budget:
+5 %; a breach needs §VIII.2's recorded approval.

**Fuzz (§VII.7).** `scan_frame_header` is reached by `tests/fuzz/fuzz_session_recovery_admin_parse.cpp` (re-derive:
`git grep -l scan_frame_header -- tests/fuzz`); its corpus gains frames with empty values in and out of the excluded
tags, and the harness asserts the new member names an empty field whenever it is set.

**Appendix A.** Wire format / parser: triggered (the scan and the validator).

**Alternatives.** (a) A second walk in `on_inbound_active_` on non-validating sessions only: rejected — a full extra
walk on the default path, against one compare in a walk that already runs. (b) Detect in the offset-table build or
`parse_and_dispatch_`: rejected — it runs after the sequence checks (FR-012) and only on frames that reach a callback,
and it is W2's file. (c) The framer: rejected — session-agnostic, shared with every consumer.

**Overlap with W2.** None textual: `scan_frame_header.hpp` is in no W2 file list (W2 note §11; findings §2).

## D7 — The guard order (FR-012; S-R8; D-5)

**Decision.** `on_inbound_active_`'s order becomes: the garble test (widened by spec D-13 to an empty third-field
MsgType), the fault disposition (rows 1–2), the liveness
refresh, **BeginString** (FR-010), **the empty value and the validate gate** (FR-001/FR-004; 35=3 now validated,
35=5 still exempt), **SendingTime** (Guard (3): 35=3 checked; no clock condition, FR-020), **CompID** (FR-011),
105's ending-response test, the Reset-mode bypass, the sequence checks. Guard (2) is split in two: BeginString moves
ahead of the validate gate (C++ raises UnsupportedVersion before validation), CompID moves behind Guard (3) (C++'s
`verify` checks `isGoodTime` before `isCorrectCompID`). The ending-response test stays behind both identity checks
(it is for a Logout "past the identity checks", 105 C-2 W-1); a Logout is exempt from Guard (3), so its position
relative to Guard (3) is unobservable.

## D8 — The identity answers (FR-010, FR-011, FR-013; S-R8; D-2, D-3)

**Decision.** A new private sub-arm, proposed name `on_inbound_active_identity_refused_`, with the failure kind
(BeginString, SenderCompID, TargetCompID) and the received value; it replaces the two `end_session_silently_` calls
of Guard (2) in Active.
1. **An ending already in progress** (the condition `end_session_silently_` tests for W-8's absorption, any armed
   wait, or a Logout of fixpp's in flight): the frame is absorbed as today; no Reject, no Logout, the wait goes on
   (FR-013).
2. **BeginString**: NextNumIn advanced by one whatever the frame's MsgSeqNum (C++'s unconditional increment), through
   the manager's in-sequence path at the expected number (`check_inbound(next_inbound_unsafe())`, then
   `note_inbound_advance_` and `persist_inbound_advance_`), so overflow keeps 092 FR-019's silent ending; then
   `send_ending_logout_` with Text "Incorrect BeginString: received <received>, expected <session's>" (QuickFIX/J's
   form, which names both; C++'s literal names neither). No Reject.
3. **CompID**: `consume_rejected_seqnum_` (the expected number only); the Reject with 373=9, 371 = 49 or 56 (49 when
   both mismatch, D-3), 372, Text "CompID problem" (QuickFIX's literal); then `send_ending_logout_` with Text
   "Incorrect <SenderCompID|TargetCompID>: received <value>".
4. `send_ending_logout_` is 107's ending entry: it claims a pending too-high mark (its reset, its owed Reject with
   D4's reason) once the Logout has its MsgSeqNum, and arms the ending wait (B-105-2's bound); if the Logout cannot be
   built (a Text over the site's buffer: the framer bounds a BeginString's length, nothing bounds a peer's CompID) or written, the session still ends
   Disconnected (its existing contract).
5. **LogonReceived** keeps the silent ending: FR-010 and FR-011 are Active rows, and `inbound_logout_leaf_` writes
   nothing outside Active.

## D9 — The inbound Reject and the GapFill reach `fromAdmin` (FR-008, FR-009, FR-014; S-R3, S-R4; D-9)

**Decision.**
- **Reject (35=3)**: the early return in `on_inbound_active_` is removed. The frame, past every check, first gets
  one log record (D-9) through the session's logger with `FIXPP_SLOG`, its format string registered in
  `src/log/format_registry.cpp`, carrying 45, 371, 372 and 373 as numbers and 58 through `ArgValue::from_inline`
  (bounded); the record comes **before** `fromAdmin`, so an accepted, a vetoed and an undelivered Reject (no
  Application, LogonReceived) are all logged. Then the Active `fromAdmin` block (`detail::is_admin_msgtype` includes
  3), then `persist_inbound_advance_`. A veto goes to `on_inbound_active_from_admin_failed_` (D2's reason, 45 = the
  Reject's MsgSeqNum, 372=3).
- **GapFill (validation on)**: in `on_inbound_active_gap_fill_`, after the +1 persist and before
  `apply_inbound_sequence_reset`, `fromAdmin` through `parse_and_dispatch_`; a late parse failure or a throw ends as
  on the validation-off branch; a veto writes D2's Reject (372=4) and returns without applying NewSeqNo(36) or
  touching the resend state.
- **Finding (departure, recorded).** C++ throws the veto out of `verify` before any increment, and its
  `generateReject` does not increment for a SequenceReset, so C++ leaves NextNumIn at the GapFill's number; FR-014
  and User Story 4 scenario 2 keep fixpp's N + 1 (Guard (4) already consumed it, fixpp#423). The B&L departures table
  gains this row.

## D10 — The unsupported MsgType (FR-007; S-R2)

**Decision.** `on_inbound_active_unsupported_` asks the judging table (the route's owner table:
`route.entry.owner`; on FIXT the frame's application route) whether it defines the MsgType
(`valid_tags_for(msg_type).found()`). Not defined: Reject 373=11, no 371. Defined: on a BeginString at or above
FIX.4.2 (FIXT.1.1 included), a BusinessMessageReject 380=3; below, a Reject with Text "Unsupported message type"
(D1's shape). `build_inbound_business_reject_` gains the BusinessRejectReason (the `fromApp` veto passes 0, D-1).

## D11 — PossDup stage 1 (FR-016, FR-017; #684; spec D-11)

**Finding.** After FR-009 and FR-020, a frame reaches stage 1 with an unusable 52 only when Guard (3) exempts it: a
Logout. A Logout is also exempt from the empty-value check (S-R4), so an empty or absent 52 or 122 on a PossDup Logout
reaches stage 1, which the spec did not separate (FR-016 named "absent" with 6). Spec D-11 (added by this plan's
commit) settles it: in stage 1, empty → 4, absent → 1, present but unparseable → 6, for both 122 (Arm C, RC#1) and 52
(Arm D's skipped branch).

**Decision.** In `on_inbound_active_poss_dup_`: RC#1 answers 6 (371=122); Arm C answers 4 for an empty 122 (it reads
empty as absent today); the branch where 122 parses and 52 does not answers 1, 4 or 6 with 371=52 through the same
consume-then-Reject steps as RC#1; the frame is not processed and the session stays Active; for a Logout, no reply
Logout, no `fromAdmin`, no reset. The comment "only 35=3/5 reach here since Guard-3 kills malformed-52" is corrected.

## D12 — SessionStatus(1409)=9 (FR-018, FR-019; S-R5)

**Decision.**
- **Option**: `SessionConfig` gains a `bool`, proposed `session_status_on_too_low_logout`, default false; effective
  only when `cfg_.begin_string == "FIXT.1.1"`.
- **Surfaces**: C++ `SessionConfig` and the TOML session scalar of the same name (`src/config/scalar_mappers.cpp`, the
  known-key list in `src/config/toml_config_loader.cpp`). **No C setter and no Python**: the 1.19 precedent for
  `write_timeout_ms` (C++ and TOML only; a C session runs with the option off). Disclosed in the C-ABI 1.20 entry and
  in B&L. The QuickFIX parity table cell (`tests/config/test_quickfix_parity_table.cpp`) records "no QuickFIX key".
- **Sites**: every too-low Logout fixpp writes — Arm B's (`on_inbound_active_out_of_sequence_` through
  `send_ending_logout_`), the gap-deadline and AwaitingResend routes that write it, 107's receipt sub-arm's reply
  (`on_inbound_active_too_low_logout_`), and the too-low Logon Logout of B-104-6 (the NotConnected and LogonSent arms).
  Re-derive: `git grep -nE 'MsgSeqNum too low' -- src/session`, each hit followed to its Logout write.
- **Builder**: `build_logout` gains a trailing defaulted SessionStatus parameter (0 = absent), so the public
  C++ function stays source-compatible; `inbound_logout_leaf_` and the other too-low writers pass it.
- **Fit**: `1409=9<SOH>` is a fixed addition; tasks compute whether the too-low Logout's largest Text plus 1409 can
  overflow its site's buffer at the CompID lengths the config admits, and B&L discloses it if so (the spec's edge
  case); a build that fails keeps today's "not sent, the session still ends".
- **FIXT11.xml**: 1409 gains 9 and 10 (SL §11.12); generated code and goldens are regenerated, never hand-edited.
  Re-derive what moves: regenerate, then `git status --porcelain` over the generated and golden trees, and
  `git grep -lE 'SessionStatus|1409' -- tests/codegen`.

## D13 — #745: `Session::open()` refuses a null clock (FR-020)

**Decision.** A test beside the null-dictionary refusal (before any mutation): `cfg_.clock_override ? … :
engine_.clock` null → `clock_not_set`; the open comment's "`Engine::open`" is corrected to `Engine::start()` /
`validate_engine_config`. Guard (3)'s clock condition and the "a session may run without a clock" comment of the
liveness writer go; the other `effective_clock_ ?` fallbacks stay (unreachable after open; deleting them is not this
feature's) and their comments stop claiming a reachable no-clock state. **Blast radius**: cells that open a Session
with no clock are found by running the touched binaries with the refusal in place (a grep cannot see a
default-constructed `EngineConfig`; SC-007), each given a clock and, where Guard (3) now runs, a fresh 52. C: no
reach (`fixpp_engine_start` refuses a null clock, B-050-1).

## D14 — #727 (FR-021; S-R9)

**Decision.** User Story 7's cell runs first on the base, in `tests/session/test_106_identity_first.cpp`, with a
per-cell outbound seed replacing the `kOut` `static_assert`. If it reproduces (no frame, Disconnected), the
acceptor's validate-first refusal branch in `on_inbound_not_connected_` hydrates (`ensure_hydrated_`) before its
Reject, so the Reject is numbered from the store; the initiator twin is the control. If it is refuted, no production
change, and #727 closes with the cell as evidence.

## D15 — C ABI and Python (107 R4's precedent; §X.7)

**Decision: C-ABI 1.20, BREAKING, behaviour only.** No symbol, signature, type, constant or `fixpp_error_t` code
changes (D5's slot maps to an existing code). §X.7 counts "a call it could already make … return a result other than
the one documented", and the 1.10–1.12 and 1.17–1.19 entries count the session observers
(`fixpp_session_is_established`, `fixpp_session_close`, `fixpp_session_send` and the two callback registrations).
This feature changes what they observe:
- on a C session (no validator by default), a frame with an empty value is Rejected and never reaches the receive
  callback, where it was delivered;
- a BeginString or CompID mismatch arms the ending wait with a Logout, so `fixpp_session_is_established` reads true
  during the wait where the session ended at once;
- a validating C session's 373 values move (4, 6), its unsupported-MsgType answer moves (11 or BMR 380=3), and its
  inbound Rejects are SendingTime-checked and validated.
107 R4's test ("bump only if a C function returns differently") is met by the first two. The 1.20 entry in
`include/fix/c_api/version.h`, clauses on the observers in `include/fix/c_api/session.h`, the freeze manifest
`tools/capi_freeze.sha256`, and `FIXPP_C_ABI_VERSION_MINOR`. **W2** plans one minor bump too (its note §11): 108
merges first and takes 1.20; W2 re-reads `version.h` after merging `origin/main` and takes the next.
**Python**: SWIG over the C ABI; no new symbol, so `fixpp.i` is unchanged; §X.7 requires in-repository consumers to be
updated, which here means re-running the Python suite (behaviour only).

## D16 — Allocation and the per-message path (§VIII.5, XV §1)

- The inbound Reject's and GapFill's `fromAdmin` run per message, driven by the peer, so 544's
  once-per-connection exemption (R-6) does not cover them. They use `parse_and_dispatch_` over the parse buffer
  (F-13), the path 544's Heartbeat window already witnesses. Witness: a new Release mallocnesia window on the 544
  run-thread rig for an in-sequence inbound Reject in Active with an accepting `fromAdmin` (record included), beside
  `alloc_guard_544_wa_active_heartbeat_mallocnesia` (`tests/alloc_guard/test_544_run_thread_windows.cpp`), with a
  known positive at the window's tail.
- The scan's new member and comparison allocate nothing; the existing windows cover the per-message path.
- The refusal arms (identity Logout, Rejects) are ungated endings or Rejects (544 R-6/R-7, `L-497-1`'s Reject
  condition); no zero is claimed for them.

## D17 — The W2 overlap (findings §3–4; W2 note §11)

| File | 108 edits | W2 edits | Verdict |
|---|---|---|---|
| `include/fixpp/wire/validator.hpp` | `check_fields` (order, has-value), `check_field_type` (format slot, Boolean), `validate_field` | `consume_group`, `validate_group_level` (D-666-1) | different functions; W2 rebases over 108 |
| `include/fixpp/dict/table_view.hpp` | `enum_valid` only if D5's read of Floor 2 requires | group accessors, only under W2's Q-2 (b) | conditional on both sides; different functions |
| `include/fixpp/wire/reject_reason_map.hpp` | new arms, default 99 | W2 §5.4 item 4's reason goes through it | behaviour coupling only |
| `include/fixpp/core/error.hpp`, `src/capi/error.cpp` | one appended slot | none | no overlap |
| `include/fix/c_api/version.h`, `session.h` / `message.h` | 1.20 entry | D-667-1's minor | W2 takes 1.21 |
| `src/wire/offset_table.cpp`, `include/fixpp/wire/parser.hpp`, `src/dictionary/*` | none | W2's | no overlap |
| `src/session/scan_frame_header.hpp`, `src/session/session.cpp` | D6–D14 | none (W2 reads the session's entry cap only) | no overlap |

**Verdict: no textual conflict expected; W2 rebases over 108.** What W2 must rebase over: 108's `check_fields` /
`check_field_type` / `validate_field` hunks beside its Step-3 edits; the reason map's new arms; the 1.20 version
entry and freeze manifest (W2 takes 1.21); and the behaviour change that group-member fields with an empty or
malformed value now draw 4 or 6, so any W2 cell pinning a reject reason on a group member is re-pinned after the
merge (W2 note §11 item 3 already plans the re-run).

## D18 — Test design (FR-022, SC-001 to SC-010)

Every IN row has one RED-first witness cell (RED on the base, GREEN on the branch, RED again under its mutant); every
CONFORMS and OUT row has one pinning cell, existing or new, that passes unmodified. The table is the contract's
[C-9](contracts/inbound-refusal-reasons-108.md#c-9-the-class-table-with-its-cells); the new files are
`tests/session/test_108_inbound_refusal_reasons.cpp` (Session cells, the 105 rig shape, `session_108_tests`, labels
`session;108`) and `tests/wire/test_108_validator_value_checks.cpp` (validator cells, in the existing wire validator
target). Cells that pin today's behaviour and must move are found by recipe (quickstart §1), never by list.

## D19 — B&L and the brain

See the plan's "B&L and brain" section; every row named there exists in the live `spec/behaviors-and-limitations.md`
(checked by grepping each id in the live file only).

## Supersession (each named in the code comment that changes it)

- 041 FR-004 / I-5 "no-reject-loop: 35=3 and 35=5 exempt" → 35=5 only (FR-009); 005's I-5 is amended by a note in
  this feature's data model, not by editing 005.
- 028 S1 / C1 "BeginString/CompID mismatch → silent Disconnected" → FR-010/FR-011.
- 101 D2's membership-first walk → D-8's order; B&L `B-101-4` (371, 372, 373 on every BeginString) → D1.
- 075's "type arm and enum arm both → 5" → D5.
- 021 RC#1 "present-but-unparseable 122 → 1" → 6 (FR-017); the Arm D fall-through comment → D11.
- 019's "reason=3 unsupported message type" → FR-007.
- 103's `answer_resend_request_` comment ("a present 7 that is empty … is answered as 7=1"): an empty 7 is now refused
  before the arm, with 4, on every session (FR-001 validating, FR-004 otherwise); a non-numeric 7 is still answered as
  7=1 without a validator.
- 093 contract C-2 step 1 (the garble test): widened to an empty MsgType in Active (spec D-13).
- Each superseding code comment names "108" and the decision id here; no `.specify/` design note is superseded.

## Risks

- **R1 — the scan's cost on the default path** (D6): mitigated by the paired run; a breach over +5 % needs §VIII.2's
  recorded approval, or a cheaper detection (e.g. testing only the slice length already computed).
- **R2 — Reject shape on old BeginStrings reaches establishment rows** (D1): disclosed; re-pinned by recipe.
- **R3 — #745's blast radius** is measured, not listed: the suite run with the refusal in place is the census
  (SC-007).
- **R4 — the identity Logout's Text with very long CompIDs** may not fit; the session still ends (FR-013); disclosed.
- **R5 — a Reject-of-Reject exchange between two vetoing applications**: bounded to one Reject per inbound frame,
  never amplified (spec edge case); a cell asserts one Reject per frame.
- **R6 — W2 lands first after all**: then 108 rebases over W2 instead, and takes 1.21.
