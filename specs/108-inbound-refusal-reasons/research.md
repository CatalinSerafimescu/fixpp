# Research: 108 — Inbound refusal reasons

**Base**: fixpp `43b56978` (107 merged), where the source was read; the spec at `1790fd76` (clarified). Nothing below was
built or run: every "today" statement is **read, not run**, and the plan's RED cells are the measurement. No line
numbers: every site is named by its function, and every enumeration by the recipe that re-derives it.

Inputs: [spec.md](spec.md) (its Clarifications, three sessions of 2026-12-01), the parent repository's
`decisions/speckit/108-inbound-refusal-reasons-owner-rulings.md` (owner answers, S-R1 to S-R44: S-R29 to S-R32 ruled at Gate A round 2, S-R31 applied after it, S-R33 at round 3, S-R34 after its scoped edit, S-R35 at round 5, S-R36 on `/tasks`'s proposals, S-R37 on `/speckit-analyze`'s findings, S-R38 on the re-analyze's D1, S-R39 to S-R43 on the checklist audit, S-R44 on the third `/speckit-analyze`'s findings), and the findings
`research/findings/s3-q2-q3-reject-fromadmin-empty-value-2026-11-27.md`,
`research/findings/s3-rederive-738-734-684-727-refusal-class-2026-12-01.md` and
`research/findings/w2-b96-scope-and-b106-overlap-2026-12-01.md` (parent repository).

## Findings that shape the decisions

Outside this file these are cited as "research finding F-n"; a bare F-n is a follow-up in spec.md's "Out of scope".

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
- **F-13. `fromAdmin`'s parse is the inbound parse buffer** (`parse_and_dispatch_`, 093), the one the Heartbeat and
  TestRequest dispatch already use on the per-message path (544's windows witness them).
- **F-14. On a FIXT session the session dictionary may not define the admin messages.** `open()` sets
  `inbound_tv_` (and the session route) from `cfg_.dictionary`, which on FIXT may be an application dictionary
  (`FIX50SP2.xml` defines no Reject); `bind_fixt_routes_` then points `transport_route_` at the registry's transport
  dictionary when `cfg_.dictionary` does not define the FIXT admin messages, and `select_route_` judges every admin
  frame (35=3 included) on `transport_route_`. So the table a validating FIXT peer judges a Reject by is the
  transport route's, not `inbound_tv_`.
- **F-15. An empty MsgType is not garbled today.** `scan_frame_header` sets `msg_type_is_third` from the tag alone and
  the framer tests no 35 value, so `35=<SOH>` as the third field passes the garble test: a validating session answers
  it through the validator (11), a session without one dispatches it by an empty MsgType. Spec D-13, as amended by
  S-R17, settles it: not garbled; 11 when validating (kept), 4 with 371=35 without a validator (FR-004).
- **F-16. The scan cannot tell an absent 52 or 122 from an empty one.** `FrameHeader` holds `sending_time` and
  `orig_sending_time` as bare views with no presence member, which is why Arm C reads an empty 122 as absent today;
  `begin_seqno_present` (103) and `next_expected_present` (027) are the scan's existing answer to the same question.
  Re-derive: read `FrameHeader` in `src/session/scan_frame_header.hpp` for a `_present` member per view.
- **F-17. Nothing records which ending armed a wait.** `ending_wait_state` (`session.hpp`) keeps the phase, kind,
  entry state, cut and deadline; `own_logout_on_the_wire_()` and step 8's response test read only the phase and the
  entry state. S-R26's end test (S-R31: with its own identity check) needs a flag of its own (data-model E-6).
- **F-18. The logger keeps 15 bytes of an inline string, silently, and at most `k_max_args` arguments**
  (`ArgValue::from_inline` and `Record` in `include/fixpp/log/record.hpp`). A peer's Text is commonly longer.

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
- RefSeqNum(45): set whenever the rejected frame carries a non-empty MsgSeqNum, on every BeginString. fixpp writes
  45=0 for an empty 34 (as the base does), because FIX44 declares RefSeqNum required on the Reject message: a
  pre-existing departure from C++, kept and listed in spec.md's departures (S-R44).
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
2. Text(58) (S-R48): composed only where step 1 drops a field the site gave, that is where the table does not
   declare 371 on MsgType 3 (below FIX.4.2) or where step 1 drops 373 for its enumeration. There: the site's text when
   it has one (the validate gate's, `dispose_unparseable_`'s, `refuse_active_frame_`'s, the ResendRequest's); else
   the reason's QuickFIX literal (`session_reject_reason_text`, which gains the `Values.h` literal of every reason C++'s
   `generateReject` gives one and it lacked: 9 "CompID problem", 10 "SendingTime accuracy problem" and 16 "Incorrect
   NumInGroup count for repeating group", S-R49; `Values.h`'s texts for 3, 7 and 8, which `generateReject` does not
   write, stay out, so the output below FIX.4.2 matches C++'s); else "Other" for 99 (SL §11.11's name; spec D-10). When 371 was
   dropped and the Reject has a tag, Text becomes "<text> (<tag>)", as C++'s `populateRejectReason` writes. Elsewhere
   (every field kept, or a table that does not define MsgType 3) the Text is the site's as today, and a site with no
   text writes no 58.
3. 45 always, as today.

On the stock dictionaries this is C++'s choice of 371, 372 and 373 on FIX.4.0, FIX.4.1, FIX.4.2, FIX.4.4 and
FIXT.1.1 for every reason fixpp writes, and departs only for 99 on FIX.4.3 (C++ writes 373=99; fixpp writes Text
"Other"), which is the case SC-010 requires. The Text departs where nothing is dropped (S-R48): C++ writes the
reason's literal on every Reject whose reason has one, fixpp keeps the site's Text there, so a site with no text
writes no 58; recorded, follow-up F-10. Two narrow residual differences, both kept and recorded: C++ writes no 371 when the reason has no
literal (fixpp keeps 371 where the table declares it), and C++ writes 371 for reason 0 with field 0 (fixpp never
writes 371=0).

**Where it lives.** The shaping step runs in `Session::build_inbound_reject_` (before the build, so the over-ceiling
retry without 372 keeps working on the shaped fields) and at `apply_inbound_sequence_reset`'s direct `build_reject`
call, which is routed through the same step. **The encoder is session-internal** (Gate A round 1, Codex #1):
`build_reject_with_text` writes 373 on every call and renders a negative reason as 0 (read its "373=SessionRejectReason"
block), so no argument to it can omit 373. A new encoder, proposed `detail::build_shaped_reject`, declared in an
internal header under `src/session/` and defined in `src/session/admin_messages.cpp`, takes explicit presence for
371, 372, 373 and 58 and writes the same field order otherwise. `build_reject` and `build_reject_with_text` stay
"dumb" (their header contract) and keep their output byte for byte; a cell pins that (contract C-9,
`Refusal108.PublicBuildRejectWithText_ByteIdentical`). The composed Text needs a bounded stack buffer in the shaping step,
sized from the longest literal plus a rendered tag; a text that does not fit is cut at the buffer, never allocated.

**Reach beyond the class (disclosed).** The establishment Rejects (rows 30, 32–34, 38: the validate-first gate,
the Logon SendingTime Reject, the 1137 refusal, LogonSent's) share the builder, so their shape changes on FIX.4.0
to FIX.4.3 although S-R7 leaves their routing out of scope. Their pinning cells are re-pinned by the same recipe
(quickstart §1).

**Alternatives.** (a) A static table keyed on BeginString (C++'s rule as written): rejected, because it reproduces
the FIX.4.3 99 exposure and ignores a custom session dictionary. (b) Map 99 to a defined neighbour on FIX.4.3:
rejected, because it states a reason the application did not give. (c) Change `build_reject_with_text`'s public
symbol or output: rejected (public builder contract; F-1); the internal encoder above is the route.

## D2 — The veto's reason, RefTagID and Text (S-R1; FR-005, FR-006)

**Decision.** Every Reject that answers a `fromAdmin` veto carries
`wire_error_to_session_reject_reason(cb_r.error())`; the map's default arm returns 99, not 3. **No RefTagID**: an
`expected_t` error carries no tag (C++'s exception does; recorded departure, spec B&L delta). **Text**: per D1 step 2
(S-R48: none where 373 is written, the veto site having no text; the reason's literal, or "Other" for 99, where 373 is
dropped). The map gains the arms this feature's slots need (D5) and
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
default arm, `emit_session_reject_`'s preamble) are corrected; each names this feature. Re-derive the sites at the head,
from a script file (tasks.md Execution rules): a pattern file holding
`reason *= *3|returns 3|SessionRejectReason *= *3|373=3|SessionRejectReason 3|unsupported message type|\(other`,
then `git grep -nEi -f <that file> -- include/fixpp/wire/reject_reason_map.hpp src/session`, each hit read. Known
positives: `reject_reason_map.hpp`'s default-arm comment ("returns 3 (other, invalid tag)") and
`on_inbound_active_unsupported_`'s "SessionRejectReason 3 = unsupported message type"; a run that misses either is
broken.

## D4 — The reason travels with 107's mark (FR-005; rows 25, 26)

**Decision.** `peer_logout_mark` gains the veto's reason beside `vetoed`; the owed claim record's `reject` outcome
carries it next to `ref`. Every claim site that writes the owed Reject passes the stored reason (F-9's recipe).
107's routing (R2, R8, R19, R27, R28) is untouched: only the 373 moves. The `Session` layout changes (private
members), recorded in B&L as 107 recorded its own.

## D5 — The validator: has-value, format, enumeration (FR-001 to FR-003; S-R11; D-7, D-8)

**Decision.**
- `check_fields` (both instantiations, and the envelope branch) tests each field in the order: has-value, format
  (`check_field_type`), enumeration (`enum_valid`), membership (101 D2's step 1a, moved last; D-8). The walk is still
  wire order; the first field with any fault decides. So a tag the dictionary does not define gets 4 when its value is
  empty (has-value first, as C++'s `iterate`) and 0 otherwise (`ValueChecks108.UndefinedEmpty_Reason4`, M-5).
- **Has-value**: an empty value of any type returns a new `core::error` slot **`wire_field_value_empty`** → 373=4,
  RefTagID = the tag. The framing tags 8, 9 and 10 cannot be empty here (the framer refuses the frame); 35 empty is
  the MsgType check's (`wire_invalid_msg_type`, 11), as today, which runs before the walk (S-R17). `validate_field` (the single-field virtual) takes the
  same order.
- **Format** (S-R11): Int (and SeqNum, NumInGroup), Length (and DayOfMonth), Char, Float (and its decimal kinds) as
  today but returning **`wire_invalid_field_format`** (the existing slot, → 6) instead of
  `wire_field_value_out_of_range`; Boolean gains a syntax check (exactly `Y` or `N`). Float:
  `decimal_invalid_input` → `wire_invalid_field_format` (6); `decimal_overflow`, a syntactically valid value outside
  the range fixpp represents, → `wire_field_value_out_of_range` (5, TC 14e; spec D-18); precision loss keeps
  `wire_field_value_truncated` (6). String, Data and the String-folded types: no syntax check (F-6). The syntax each checked type is
  tested for is `check_field_type`'s arm for it, read at `43b56978`: 108 changes the error that arm returns, not its
  syntax, except Boolean's new test.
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

**Decision.** `scan_frame_header` records, in `FrameHeader`, whether it read a 52 and whether it read a 122
(`sending_time_present`, `orig_sending_time_present`, set in the branch that already stores each view; F-16; D11), whether
it read a 49 and whether it read a 56 (`sender_comp_id_present`, `target_comp_id_present`, set the same way, no comparison
added; read by E-1 step 5c, FR-026, S-R33), and
the tag of the **first field in wire order whose value
is empty**, excluding 8, 9, 10 and 34 (FR-004: 34 is row 8's; 8, 9 and 10 stay the framer's). An empty 35 is recorded like any
field (S-R17, F-15): on a session without a validator it draws 4 with 371=35; on a validating session the scan's
member is not read, and the MsgType check answers 11. It costs one comparison per field in a loop that already slices every value, and one `std::uint16_t` member.
`on_inbound_active_` consults it **only when no validator runs** (`!(cfg_.validate_inbound_messages &&
session_route_.validator)`), after the BeginString check (FR-012), and not for 35=5 (S-R4): it builds an
`InboundValidation` with `validate_outcome::reject`, reason 4 and the tag, and takes the existing
`validate_failed` slow path, so the gap-deadline test, `consume_rejected_seqnum_` (the frame's number at the
expected one, persisted) and the Reject are the validate gate's. On a validating session the validator's walk decides
(D5), which keeps C++'s per-field order for a frame with several faults.

**Cost (§VIII.2).** Two per-message paths change, so the bench set is derived, not chosen: run
`grep -nE 'valid|scan_frame|on_inbound' bench/ci-suite.txt` and read each row's tier-2 column. Known positive:
`bench/wire/validator_bench`, `paired` (D5's `check_fields` changes run on every validating session's message, so
the CI paired gate times it whatever this plan says); S-R15's merge-condition benches, `bin/scan_frame_header_bench`
and `bin/on_inbound_frame_bench`, are known positives too, both tier-2 `no`, so the local paired run is their only
timing evidence; for a `no` row CI checks execution and schema only, so the local
run is its evidence. `bench/wire/validate_group_bench` is one of the rows found and runs in 108's paired run: it calls
`validator.validate()`, which reaches `check_fields`, and §VIII.2's budget is measured against 108's own merge-base
(S-R37). Every row the recipe finds is run locally A-B-A-B, min-per-tree, on one machine before the first labelled push
(quickstart §6), so an over-band `paired` row is seen before CI times it. `ci-suite.txt` is not changed (no new bench
binary; promotion to `paired` is §2a's irreversible step and needs §6a's evidence). Budget: +5 %; a breach needs
§VIII.2's recorded approval.

**Every caller pays it (Gate A round 2, N-6).** The new work is inside `scan_frame_header`, so every caller runs it,
not only the Active arm: the cold arms, `on_inbound_logout_sent_`, `on_inbound_not_connected_`, the resend replay's
stored-frame classification and `store_then_emit`'s Logon test (re-derive: `git grep -n 'scan_frame_header(' -- src`).
Each pays the function's own delta once per call, so `scan_frame_header_bench`, which times the function, bounds every
caller's per-call delta; only E-1 steps 5b and 5c and stage 1 read the new members. No `bench/ci-suite.txt` row times the
replay path itself (the recipe above finds none), so its evidence is the scan bench's delta times its per-frame calls.

**Fuzz (§VII.7).** `scan_frame_header` is reached by `tests/fuzz/fuzz_session_recovery_admin_parse.cpp` (re-derive:
`git grep -l scan_frame_header -- tests/fuzz`); its corpus gains frames with empty values in and out of the excluded
tags, and the harness asserts the new member names an empty field whenever it is set, and that each presence bit is set exactly when
the frame carries that tag before any fault. The validator's harness (`tests/fuzz/fuzz_wire_validator.cpp`) gains two
invariants: a `wire_field_value_empty` result names a field whose value is empty, and a `wire_invalid_field_format`
result names one whose value is not. Each invariant of both harnesses has a seeded violation that must fire.

**Appendix A.** Wire format / parser: triggered (the scan and the validator).

**Alternatives.** (a) A second walk in `on_inbound_active_` on non-validating sessions only: rejected — a full extra
walk on the default path, against one compare in a walk that already runs. (b) Detect in the offset-table build or
`parse_and_dispatch_`: rejected — it runs after the sequence checks (FR-012) and only on frames that reach a callback,
and it is W2's file. (c) The framer: rejected — session-agnostic, shared with every consumer.

**Overlap with W2.** None textual: `scan_frame_header.hpp` is in no W2 file list (W2 note §11; findings §2).

## D7 — The guard order (FR-012; S-R8; D-5)

**Decision.** `on_inbound_active_`'s order becomes: the garble test (unchanged: an empty third-field MsgType is not
garbled, S-R17), the fault disposition (rows 1–2), the liveness
refresh, the identity wait's end (S-R26, S-R31; D8 step 6), **BeginString** (FR-010), **the empty value and the validate gate** (FR-001/FR-004; 35=3 now validated,
35=5 still exempt), **an absent CompID** (FR-026, S-R33; data-model E-16: 49 or 56 not on the frame, Reject 1, every
session and MsgType), **SendingTime** (Guard (3): 35=3 checked; no clock condition, FR-020), **CompID** (FR-011; a present value that differs),
105's ending-response test, the Reset-mode bypass, the sequence checks. Guard (2) is split in two: BeginString moves
ahead of the validate gate (C++ raises UnsupportedVersion before validation), CompID moves behind Guard (3) (C++'s
`verify` checks `isGoodTime` before `isCorrectCompID`). The ending-response test stays behind both identity checks
(it is for a Logout "past the identity checks", 105 C-2 W-1); a Logout is exempt from Guard (3), so its position
relative to Guard (3) is unobservable.

## D8 — The identity answers (FR-010, FR-011, FR-013; S-R8; D-2, D-3)

**Decision.** A new private sub-arm, proposed name `on_inbound_active_identity_refused_`, with the failure kind
(BeginString, SenderCompID, TargetCompID) and the received value; it replaces the two `end_session_silently_` calls
of Guard (2) in Active.
1. **Stand-down test (S-R18, S-R28).** At entry, after the arm's own persist, and as the last statement before its
   Reject leaf's call and before `send_ending_logout_`, the arm reads `own_logout_on_the_wire_()` (an ending wait armed
   from Active, LogoutSent, or the Logout owner held: `close()`'s phase-1 Logout takes the owner without entering an
   ending write, so the narrower `ending_in_progress_()` that `end_session_silently_` and `send_ending_logout_`'s entry
   test does not see it; re-derive the owner's writers with `git grep -n 'logout_in_flight_ = true' -- src/session`).
   No read follows a leaf's `assign_outbound`: nothing between the last read and that call yields the strand, so a
   Reject is numbered before any Logout begun later, and its store and write precede that Logout's (data-model E-15).
   Holding at entry: the frame is absorbed, NextNumIn kept, nothing written, the wait (if any) goes on (FR-013).
   Holding later: the arm writes nothing further; what it already consumed stays consumed.
   **The claim (spec D-14).** Then, synchronously, before the first suspension, the arm claims a pending too-high mark
   (`claim_peer_logout_none_`, `record_owed_claim_`), so the advance below cannot wake 103's bound into acknowledging
   between the arm's suspensions; the owed outcome rides with the identity Logout, or, if the arm stands down, with the
   Logout in flight (107 R27/R28's hand-off). With the claim, under `reset_on_logout` and an unvetoed moved claim, the
   arm takes the pending receipt owner (`pending_receipt_owner`), which `send_ending_logout_` takes only for a claim of
   its own, so a `close()` begun during the arm's suspensions waits for the reset (B-104-2) [narrowed by S-R56: not a terminal `close()` begun before the identity Logout has its MsgSeqNum, which writes nothing further and owes nothing; contract C-4.3]. On any exit before its
   Logout (a stand-down, an overflow), the arm releases the receipt and drops the owed record
   (`drop_owed_claim_unless_in_flight_`, as `end_session_silently_` does): a bare `record_state_transition_` would leave
   the record set.
2. **BeginString**: NextNumIn advanced by one whatever the frame's MsgSeqNum (C++'s unconditional increment), through
   the manager's in-sequence path at the expected number (`check_inbound(next_inbound_unsafe())`, then
   `note_inbound_advance_` and `persist_inbound_advance_`), so overflow keeps 092 FR-019's silent ending (Disconnected, with step 1's receipt released and owed record
   dropped); then
   `send_ending_logout_` with Text "Incorrect BeginString: received <received>, expected <session's>" (QuickFIX/J's
   form, which names both; C++'s literal names neither). No Reject.
3. **CompID**: `consume_rejected_seqnum_` (the expected number only, and never for 35=4 or 35=A: S-R27); the Reject with 373=9, 371 = 49 or 56 (49 when
   both mismatch, D-3), 372, Text "CompID problem" (QuickFIX's literal); then `send_ending_logout_` with Text
   "Incorrect <SenderCompID|TargetCompID>: received <value>".
4. `send_ending_logout_` is 107's ending entry. It gains a parameter carrying the arm's claim (proposed: the
   `mark_claim` and the receipt owner, moved in), used in place of its own `claim_peer_logout_none_` when given, so its
   receipt and owed-outcome logic run on the arm's claim; the owed outcome recorded at step 1 is acted on once the Logout has its MsgSeqNum (its reset, its owed Reject with D4's
   reason, after the Logout as 107 R27/R28 route it; spec D-16). It picks the Logout's kind from the frame: for a 35=5
   frame the reply kind, which arms no wait, and the disconnect follows (S-R19; B-105-2's exception); otherwise R-2,
   which arms the ending wait (B-105-2's bound) with the wait's identity flag set (F-17; the parameter carries it); if the Logout cannot be
   built (a Text over the site's buffer: the framer bounds a BeginString's length, nothing bounds a peer's CompID) or written, the session still ends
   Disconnected (its existing contract).
5. **LogonReceived** keeps the silent ending: FR-010 and FR-011 are Active rows, and `inbound_logout_leaf_` writes
   nothing outside Active.
6. **The identity wait's end (S-R26, S-R31; spec D-21).** A new step of `on_inbound_active_`, after the fault
   disposition and the liveness refresh and ahead of the BeginString check (data-model E-1 step 3a): while the wait is
   armed with the identity flag, a 35=5 frame ends it, whatever its MsgSeqNum. The step checks the frame's identity
   itself, with the checks the session runs (BeginString always; CompIDs only with `check_comp_id` on). Identity
   correct: the frame is processed exactly as LogoutSent's confirming Logout is (S-R31; 107 R7 and R13): the shape is
   `on_inbound_logout_sent_`'s 35=5 branch (the receipt, `classify_received_logout`'s frame class, `fromAdmin` by
   class, Disconnected, the reset point under `reset_on_logout` unless vetoed or withheld by the class, NextNumIn not
   advanced, no SendingTime or 122 check), with `resolve_ending_wait_` in place of that branch's phase-1 wake. It is
   not `on_inbound_ending_response_`, whose in-sequence route advances NextNumIn. Identity wrong: `resolve_ending_wait_`,
   then Disconnected, with no `fromAdmin`, no reset, nothing written and NextNumIn kept (the shape of
   `on_inbound_ending_response_`'s 34-missing branch, 107 R9). The step must precede steps 4 and 7, which would
   otherwise absorb a wrong-identity reply (S-R18) and let the wait run to its bound; and it is keyed on the flag so
   107's other waits keep step 8 and W-8 (S-R32: not widened in 108).

## D9 — The inbound Reject and the GapFill reach `fromAdmin` (FR-008, FR-009, FR-014; S-R3, S-R4; D-9)

**Decision.**
- **Reject (35=3)**: the early return in `on_inbound_active_` is removed. The frame, past every check, is parsed once
  through `parse_and_dispatch_` over the inbound parse buffer on every path (spec D-19; the scan carries none of the
  record's fields, F-4), and the parse's callback first writes one log record (D-9) through the session's logger with
  `FIXPP_SLOG`, its format string registered in `src/log/format_registry.cpp`: 45, 371, 373 and Text's length as
  numbers, 372 and Text's first 15 bytes through `ArgValue::from_inline` (F-18; spec D-20), within `k_max_args`. The
  record comes **before** `fromAdmin`, so an accepted, a vetoed and an undelivered Reject (no Application,
  LogonReceived, where the callback writes only the record) are all logged. A parse that fails writes the record with
  the fields absent, then closes the session (the late-parse close, `close_on_late_parse_failure_`, 093 contract C-3 I-4) only where `fromAdmin` was owed (data-model E-7 step 3). The
  Reject returns at its persist and never reaches `fromApp`. In Active with an Application, the same callback then
  returns `fromAdmin`'s answer (so 35=3 leaves the generic `fromAdmin` block of E-1 step 14, which is not run a second
  time); then `persist_inbound_advance_`. A veto goes to `on_inbound_active_from_admin_failed_` (D2's reason, 45 = the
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
empty as absent today; absent and empty are now read from `orig_sending_time_present` and the view, F-16, never from
`first_empty_tag`, which an earlier empty field on a PossDup Logout would hide); the branch where 122 parses and 52 does not answers 1, 4 or 6 with 371=52 through the same
consume-then-Reject steps as RC#1; the frame is not processed and the session stays Active; for a Logout, no reply
Logout, no `fromAdmin`, no reset. The comment "only 35=3/5 reach here since Guard-3 kills malformed-52" is corrected.

## D12 — SessionStatus(1409)=9 (FR-018, FR-019; S-R5)

**Decision.**
- **Option**: `SessionConfig` gains a `bool`, proposed `session_status_on_too_low_logout`, default false; effective
  only when `cfg_.begin_string == "FIXT.1.1"`.
- **Surfaces**: C++ `SessionConfig` and the TOML session scalar of the same name (`src/config/scalar_mappers.cpp`, the
  known-key list in `src/config/toml_config_loader.cpp`). **No C setter and no Python**: the 1.19 precedent for
  `write_timeout_ms` (C++ and TOML only; a C session runs with the option off). Disclosed in the C-ABI 1.21 entry and
  in B&L. The QuickFIX parity table cell (`tests/config/test_quickfix_parity_table.cpp`) records "no QuickFIX key".
- **Sites**: every too-low Logout fixpp writes — Arm B's (`on_inbound_active_out_of_sequence_` through
  `send_ending_logout_`), the gap-deadline and AwaitingResend routes that write it, 107's receipt sub-arm's reply
  (`on_inbound_active_too_low_logout_`), and the too-low Logon Logout of B-104-6 (the NotConnected and LogonSent arms).
  A too-low Logout is defined by its Text: one that `write_too_low_text` builds. Re-derive the sites as a caller
  census (quickstart C-6): `git grep -n 'write_too_low_text(' -- src/session`, then for each hit's enclosing function
  its callers (`git grep -n '<function>(' -- src/session`), and each Logout write the text reaches
  (`refuse_logon_with_logout_`, `send_ending_logout_`, `on_inbound_active_too_low_logout_`'s step 2). Known positive:
  107's reply, which receives the text as `on_inbound_active_too_low_logout_`'s parameter from
  `on_inbound_active_out_of_sequence_`, so a census that greps the phrase alone misses it. The resend gap deadline's
  Logout ("ResendRequest unanswered") is not a too-low Logout and carries no 1409.
- **Builder**: `build_logout` gains a trailing defaulted SessionStatus parameter (0 = absent), so the public
  C++ function stays source-compatible; its mangled symbol changes, and `SessionConfig` grows by one member, so a
  pre-release C++ consumer rebuilds (disclosed in B&L; §X.7's compatibility rules cover the C ABI only); `inbound_logout_leaf_` and the other too-low writers pass it.
- **Fit**: `1409=9<SOH>` is a fixed addition; tasks compute whether the too-low Logout's largest Text plus 1409 can
  overflow its site's buffer at the CompID lengths the config admits, and B&L discloses it if so (the spec's edge
  case); a build that fails keeps today's "not sent, the session still ends".
- **FIXT11.xml**: 1409 gains 9 and 10 (SL §11.12); generated code and goldens are regenerated, never hand-edited.
  Re-derive what moves: regenerate, then `git status --porcelain` over the generated and golden trees,
  `git grep -lE 'SessionStatus|1409' -- tests/codegen`, and, for the count and enum pins that live outside the
  codegen trees, `git grep -nE 'FIXT11|fixt11' -- tests python bindings tools ci .github cmake`, each hit read for a count,
  a hash, a frozen copy or an enumeration pin, and `git grep -lE 'dictionary_sha1' -- tools` (goldens keyed on the file's
  hash; S-R66 (5)). Known positives: `tests/dictionary/xml_enum_codeset_test.cpp`'s FIXT11 row (its code total moves) and
  `tests/session/test_099_msg_type_default.cpp`'s `W25Dictionary` cell; a recipe that does not find it is broken. `ctest -L dictionary` joins the targeted set.
- **Vendoring record (Gate A round 1, N-6).** `dictionaries/README.md` states FIXT11.xml's exceptions to its upstream
  copy and re-applies them in its Refresh recipe; 1409's values 9 and 10 are a second exception beside 099's
  MsgTypeGrp, so the README gains the exception's text and its step in the Refresh recipe (099 FR-032's precedent),
  or the next pinned refresh drops them silently.

## D13 — #745: `Session::open()` refuses a null clock (FR-020)

**Decision.** A test behind the null-dictionary refusal and the resolution of a non-FIXT session's `inbound_tv_`
(S-R71 (2)), before any observable mutation: `cfg_.clock_override ? … : engine_.clock` null → `clock_not_set`; the open comment's "`Engine::open`" is corrected to `Engine::start()` /
`validate_engine_config`. Guard (3)'s clock condition and the "a session may run without a clock" comment of the
liveness writer go; the other `effective_clock_ ?` fallbacks stay, and their comments stop claiming that an open
session may have no clock. They are unreachable after a **successful** `open()` only: a refused one leaves
`effective_clock_` null, and a frame can still reach that session (fixpp#762), so they are not dead code, and
`inbound_sending_time_ok_` answers false with no clock (S-R71). **Blast radius**: cells that open a Session
with no clock are found by running the touched binaries with the refusal in place (a grep cannot see a
default-constructed `EngineConfig`; SC-007), each given a clock and, where Guard (3) now runs, a fresh 52. C: no
reach (`fixpp_engine_start` refuses a null clock, B-050-1).

## D14 — #727 (FR-021; S-R9)

**Decision.** User Story 7's cell runs first on the base, in `tests/session/test_106_identity_first.cpp`, with a
per-cell outbound seed replacing the `kOut` `static_assert`. If it reproduces (no frame, Disconnected), the
acceptor's validate-first refusal branch in `on_inbound_not_connected_` takes the Reject's number from the store; the
initiator twin is the control. If it is refuted, no production change, and #727 closes with the cell as evidence.

**How it takes it (S-R64; supersedes this decision's first letter, a call of `ensure_hydrated_`).** Before the Reject, on
a persistent store (the only gate; S-R66 (2)), the branch reads the store's next outbound number alone and sets it in the
manager (`SeqnumManager::set_next_outbound`). The manager's NextNumIn and `hydrated_` are unchanged. After the awaits it
re-checks `logon_arm_superseded_`.
- **Why not `ensure_hydrated_`**: it latches `hydrated_`, and a Reject that keeps the session in its arm is followed by
  another Logon on the same Session, which must still decide for itself whether to take the store's NextNumIn (029
  C2.4); with the latch, a corrected Logon that reaches Active on the base is refused.
- **Why not hydrate at the minimum and restore the latch**: under a forced re-read it would overwrite a hydrated session's
  NextNumIn, and it saves and restores a latch.
- **Authority**: fixpp's own outbound numbering. A Reject fixpp sends must take the store's next outbound number, or it
  goes out at a wrong one. No QuickFIX C++ precedent applies (S-R67 (1), correcting S-R64 (2)): C++ never sends a
  validate-first Reject on a Logon, because `Session::generateReject` (`Session.cpp`) throws "Tried to send a reject while
  not logged on" before `sendRaw` while `receivedLogon()` is false. T145a records that answer.
- **`refresh_on_logon`**: the number is re-read at each connection, because another process may have moved a shared store's
  number in between. The read runs at every validate-first Reject, with or without the knob.
- **Why the gate tests neither `hydrated_` nor the knob (S-R66 (2))**, as the arm's own `ensure_hydrated_` call does: no
  cell can witness either half here. Condition: `hydrated_` is written by `ensure_hydrated_` alone, whose success in this
  arm leads out of NotConnected, and no transition writes NotConnected (re-derive:
  `git grep -nE 'hydrated_ = |fsm_state_ = |record_state_transition_\(' -- src/session include/fixpp/session`, each hit
  read). While that holds, `hydrated_` is false at every validate-first Reject.
- **A failed read** ends the arm Disconnected with the store's error, unless the arm was superseded, as
  `ensure_hydrated_` does (029 C2.3).

## D15 — C ABI and Python (107 R4's precedent; §X.7)

**Decision: C-ABI 1.21, BREAKING, behaviour only.** No symbol, signature, type, constant or `fixpp_error_t` code
changes (D5's slot maps to an existing code). §X.7 counts "a call it could already make … return a result other than
the one documented", and the 1.10–1.12 and 1.17–1.19 entries count the session observers
(`fixpp_session_is_established`, `fixpp_session_close`, `fixpp_session_send` and the two callback registrations).
This feature changes what they observe:
- on a C session (no validator by default; a C caller turns validation on with
  `fixpp_session_config_set_validate_inbound_messages`), a frame with an empty value is Rejected and never reaches the receive
  callback, where it was delivered;
- a BeginString or CompID mismatch arms the ending wait with a Logout, so `fixpp_session_is_established` reads true
  during the wait where the session ended at once;
- a validating C session's 373 values move (4, 6), and its inbound Rejects are SendingTime-checked and validated. (S-R83
  (2): D10's unsupported-MsgType answer needs a session with no Application, which no C engine has.)
107 R4's test ("bump only if a C function returns differently") is met by the first two. The 1.21 entry in
`include/fix/c_api/version.h`, clauses on the observers in `include/fix/c_api/session.h`, the freeze manifest
`tools/capi_freeze.sha256`, and `FIXPP_C_ABI_VERSION_MINOR`. **W2** took 1.20, and 108, which
merged it, takes 1.21 (S-R82; this decision first planned 108 at 1.20 and W2 next).
**Python**: SWIG over the C ABI; no new symbol, so `fixpp.i` is unchanged; §X.7 requires in-repository consumers to be
updated, which here means re-running the Python suite (behaviour only).

## D16 — Allocation and the per-message path (§VIII.5, XV §1)

- The inbound Reject's and GapFill's `fromAdmin` run per message, driven by the peer, so 544's
  once-per-connection exemption (R-6) does not cover them; so does the inbound Reject's record-only parse on a session
  with no Application (spec D-19). They use `parse_and_dispatch_` over the parse buffer (F-13), the path 544's Heartbeat
  window already witnesses. Witness: three new Release mallocnesia windows on the 544 run-thread rig: one for an
  in-sequence inbound Reject in Active with an accepting `fromAdmin` (record included), one for the same frame on a
  session with no Application (the record-only parse), and one for an in-sequence GapFill (123=Y) with sequence
  validation on and an accepting `fromAdmin`, beside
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

[superseded by S-R82: 108 merged W2 and takes C-ABI 1.21; the conflicts met are in the evidence file, "W2 merge"]

**Verdict: no textual conflict expected; W2 rebases over 108.** What W2 must rebase over: 108's `check_fields` /
`check_field_type` / `validate_field` hunks beside its Step-3 edits; the reason map's new arms; the 1.20 version
entry and freeze manifest (W2 takes 1.21); and the behaviour change that group-member fields with an empty or
malformed value now draw 4 or 6, so any W2 cell pinning a reject reason on a group member is re-pinned after the
merge (W2 note §11 item 3 already plans the re-run).

## D18 — Test design (FR-022, SC-001 to SC-010)

Every IN row has at least one RED-first witness cell (RED on the base, GREEN on the branch, RED again under its
mutant); every CONFORMS and OUT row has one pinning cell, existing or new, that passes unmodified. Each C-9 cell is
labelled with its kind and its base reading (Gate A round 1, Codex #5): **RED-first** (fails on the base for the
row's reason), **pin** (passes on the base and must keep passing unmodified) or **control** (passes on the base;
its teeth come from a named mutant or a paired RED-first cell). Only RED-first cells must fail on the base. The table is the contract's
[C-9](contracts/inbound-refusal-reasons-108.md#c-9-the-class-table-with-its-cells); the new files are
`tests/session/test_108_inbound_refusal_reasons.cpp` (Session cells, the 105 rig shape, `session_108_tests`, labels
`session;108`) and `tests/wire/test_108_validator_value_checks.cpp` (validator cells, in the existing wire validator
target). Cells that pin today's behaviour and must move are found by recipe (quickstart §1), never by list.

## D19 — B&L and the brain

See the plan's "B&L and brain" section; every row named there exists in the live `spec/behaviors-and-limitations.md`
(checked by grepping each id in the live file only).

## The authority each informed default rests on (Gate A round 1, root cause 1)

A default is only as good as the clause it was read against. Each entry quotes the clause or the function body that
decides it, read in the local PDFs (`pdftotext -layout`, page = the PDF's page footer) or in the reference engines'
checkouts the spec cites. Re-read the source before relying on a line here.
- **D-13 / S-R17 (an empty MsgType).** SL §4.5.2 (p. 26) lists the garbled conditions; its MsgType bullet reads
  "MsgType(35) is not the third tag in a message" (position only; no value condition), and p. 27 adds "The receiving
  FIX session processor must disregard the garbled message and not increment NextNumIn" and warns of "the possible
  infinite retransmission loop". TC 2(q) (p. 10): "MsgType(35) value received is not valid … Send Reject(35=3) message
  with SessionRejectReason(373) set to 11 (Invalid MsgType) … Increment NextNumIn." TC 14d (p. 15): "field identifier
  (tag number) specified but no value … SessionRejectReason(373) set to 4". QuickFIX C++ `DataDictionary::validate`
  (`src/C++/DataDictionary.cpp`): `if (pAppDD != 0 && pAppDD->m_hasVersion) { pAppDD->checkMsgType(msgType);
  pAppDD->checkHasRequired(…); }` runs before `pSessionDD->iterate(…)` and `pAppDD->iterate(message, msgType)`; with
  no dictionary version, only `iterate`'s `checkHasValue(field)` judges the empty 35.
- **D-8 and D-17 (the validator's order).** C++ `DataDictionary::iterate`, per field: `checkHasValue(field)`; then,
  `if (m_hasVersion)`, `checkValidFormat(field)` and `checkValue(field)`; then `checkValidTagNumber(field)` and, for
  a body field, `checkIsInMessage(field, msgType)`. `validate` calls `iterate` on the header, then the trailer, then
  the body, after `checkMsgType` and `checkHasRequired`. D-8 adopts the per-field order; D-17 records the rest.
- **D-18 (a decimal that overflows).** TC 14e (p. 15): "incorrect value (out of range or not part of valid list of
  enumerated values) … 5"; 14f: "a value in an incorrect data format (syntax) … 6". fixpp's validator today folds every
  decimal parse error into 5 (`check_field_type`'s Float arm, its "T009a" remap) and only precision loss into 6.
- **D-7 (Length/Data).** `length_data_carry::read_value` (`include/fixpp/wire/length_data_carry.hpp`, the carry the header scan uses): read for
  where it faults (F-5); TV §4.3.2 (p. 9): "All fields present in an encoded message must have a value." Read, not
  run; the first cell pins the scan's reading (quickstart §2.3).
- **D-9 (the record has no rate gate).** The owner's S-R3: "An inbound Reject is logged." SL §4.5.4 (p. 27), "Rejected
  messages must be logged", governs the Rejects fixpp writes, not one it receives. The inbound Reject is sequenced and
  consumes NextNumIn, unlike a garbled frame (SL §4.5.2's "should log each encountered garbled message").
- **D-21 / S-R26 (the identity wait's end).** TC 2(i) (p. 9): "(Optional) Wait for Logout(35=5) message response
  (Note: likely will have incorrect BeginString(8)) or wait LogoutAckThreshold seconds"; TC 2(k) (p. 10): "(Note: likely
  will have incorrect SenderCompID(49) or TargetCompID(56))". LogoutSent's merged rule, unchanged:
  `on_inbound_logout_sent_`'s 107 R13 comment, "no CompID, SendingTime or OrigSendingTime(122) check is made (104
  DQ-14)". S-R31 (refining S-R26): a correctly identified reply is processed as that branch processes a confirming
  Logout, because not processing it would drop `fromAdmin` and the reset for a received peer Logout that ends the
  session (107 R7); the TC notes govern only the wrong-identity reply, which ends the wait unprocessed.
- **S-R27 (35=4 and 35=A not consumed).** C++ `Session::generateReject`: NextNumIn is incremented only when the frame
  is at the expected number and is neither a Logon nor a SequenceReset ("The engines", above); fixpp's
  `consume_rejected_seqnum_` opens with the same exclusion.
- **D-10 (99 on FIX.4.3).** `dictionaries/FIX43.xml`'s field 373 enumeration (recipe in "The documents") and C++
  `Session::generateReject`'s version test (above, "The engines").
- **D-11 (stage 1's 1 / 4 / 6).** TC 2(g) (p. 9) for an absent 122, TC 14d for an empty value, TC 14f for a malformed
  one; C++'s catch list (above) maps RequiredTagMissing to 1, NoTagValue to 4, IncorrectDataFormat to 6.
- **D-12 (35=A with no Application).** SL §11.11's 99 (Other) and FR-006's ban on 3; TC 2(r) names a BusinessMessageReject
  only for an application MsgType, and 35=A is a session message.
- **D-14 to D-16 (the identity arm's order, S-R18's placement, the owed-claim Reject).** No FIX clause orders an engine's
  internal steps; FIX 4.4 Vol. 2, Logout (p. 25) is the "nothing after the first Logout" rule S-R18 applies, and 107's
  R27/R28 route the owed outcome. The deciding source is fixpp's own: `send_ending_logout_` (entry test, claim, kind,
  owed-outcome tail) and `note_inbound_advance_` (wakes the bound once NextNumIn passes a pending mark).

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
- `on_inbound_active_`'s "T056 (US5) guard-precedence ordering" comment, whose order lists the CompID/BeginString gate
  before SendingTime: superseded by D7's order (S-R8, FR-012).
- 107's plan row D14 (iii), "the 105 W-8 absorb cells on the R-2 wait" as pins, for
  `LogoutWait105.Absorbed_SecondSendingTimeReject_ThenAppMessageAndPeerLogout` only: FR-025 and spec D-23 withhold the second
  refusal's Reject 10 (S-R59 (1)); `B-108-1` names it.
- Guard (3)'s comment "No-reject-loop guard: Reject(35=3) and Logout(35=5) are exempt per I-5": 35=5 only (FR-009).
- Each superseding code comment names "108" and the decision id here; no `.specify/` design note is superseded.

## Risks

- **R1 — the scan's cost on the default path** (D6): mitigated by the paired run; a breach over +5 % needs §VIII.2's
  recorded approval, or a cheaper detection (e.g. testing only the slice length already computed).
- **R2 — Reject shape on old BeginStrings reaches establishment rows** (D1): disclosed; re-pinned by recipe, keyed on the judging table rather than the BeginString (S-R47).
- **R3 — #745's blast radius** is measured, not listed: the suite run with the refusal in place is the census
  (SC-007).
- **R4 — the identity Logout's Text with very long CompIDs** may not fit; the session still ends (FR-013); disclosed.
- **R5 — a Reject-of-Reject exchange between two vetoing applications**: non-amplifying (one Reject per inbound
  frame) and unbounded while both applications veto every Reject, as between two QuickFIX engines (spec edge case);
  each exchange costs a sequence number and a store slot per side. Disclosed in B&L; `Refusal108.Tc7_InboundRejectVetoed_RejectOfReject` asserts exactly
  one Reject written for the one vetoed inbound Reject (contract C-3.6). A chain cap would be a new owner decision (plan "## Gate A", disagreements).
- **R6 — W2 lands first after all**: then 108 rebases over W2 instead, and takes 1.21. [It happened: S-R82.]
- **R7 — a GapFill with an empty field stalls recovery** (S-R27): it is Rejected and not consumed, so its gap stays
  open and the peer's resend reproduces it; while a resend is outstanding the resend gap deadline
  (`resend_gap_deadline_`, whose first test reads a 35=4 as not advancing) ends the session with its Logout. With none
  outstanding (sequence validation on), the peer's next frame above NextNumIn draws fixpp's ResendRequest from
  NextNumIn (data-model E-1 10b4), which asks for the gap again; with sequence validation off, contract C-9a pair KG. Disclosed in
  B-108-1; QuickFIX C++ behaves the same.
