# Implementation Plan: Inbound refusal reasons — every Active-state refusal answers with the reason FIX names, and an inbound Reject reaches the application

**Branch**: `108-inbound-refusal-reasons` | **Date**: 2026-12-01 | **Spec**: [spec.md](spec.md)

**Input**: the feature specification `specs/108-inbound-refusal-reasons/spec.md` with its Clarifications (three
sessions of 2026-12-01: the owner's answers, rulings S-R1 to S-R9, and the spec-phase rulings S-R10 to S-R13 with this
spec's own defaults; then the Gate A sessions: rulings S-R17 to S-R35, S-R29 to S-R32 being round 2's (S-R31 applied after round 2), S-R33 round 3's, S-R34 its scoped edit's and S-R35 round 5's; then S-R36 on `/tasks`'s proposals and S-R37 on `/speckit-analyze`'s findings, S-R38 on the re-analyze's D1, S-R39 to S-R43 on the checklist audit and S-R44 on the third `/speckit-analyze`'s findings, applied to this bundle). **Base**: `origin/main` `43b56978` (107 merged), where the source was read. Decisions D1–D19 and
the findings F-1–F-18 are in [research.md](research.md), the entities and their order in
[data-model.md](data-model.md), the observable rules (C-1 to C-9, with the class table and its cells) in
[contracts/inbound-refusal-reasons-108.md](contracts/inbound-refusal-reasons-108.md), and validation in
[quickstart.md](quickstart.md). Lane S3 = B65 + B106 + #745: fixpp#612, #684, #694, #727, #734, #738, #745.

## Summary

Today the answer to a refused inbound frame depends on the arm that refuses it. This feature makes the Active-state
refusal class answer with the reason FIX names, by construction, and delivers the peer's Reject to the application.

1. **The Reject's shape (D1, S-R10).** One shaping step, judged against the table the receiving session validates
   MsgType 3 by (on FIXT the transport route's, F-14), decides 371, 372, 373
   and 58 for every session Reject: C++'s output on every stock BeginString except reason 99 on FIX.4.3 (C++ writes
   it; fixpp moves it to Text, spec D-10). It sits in `build_inbound_reject_` and at `apply_inbound_sequence_reset`'s
   direct build, and writes through a session-internal encoder with presence bits for 371, 372, 373 and 58
   (`build_reject_with_text` always writes 373); the public builders are unchanged, byte for byte.
2. **No implicit 3 (D3, S-R2).** The reasonless `emit_session_reject_` overload goes; `inbound_reject_best_effort_leaf_`
   takes a reason; the map's default is 99.
3. **The veto's reason (D2, D4, S-R1).** A `fromAdmin` veto's `core::error` is mapped by
   `wire_error_to_session_reject_reason`; no RefTagID; the reason travels with 107's mark to its claim.
4. **Value checks (D5, D6; S-R6, S-R11; D-7, D-8).** The validator tests each field for has-value (4), format (6),
   enumeration (5), then membership; Boolean gains a syntax check. A session without a validator answers an empty
   value with 4, detected by the header scan (`scan_frame_header` records the first empty field, and whether a 52 and
   a 122 are present, for stage 1, and whether a 49 and a 56 are, for FR-026), the only walk that runs before every guard: a parse-path change with a paired
   bench. An undefined tag with an empty value gets 4 (has-value first).
5. **Order and identity (D7, D8; S-R8).** BeginString moves ahead of the validate gate; CompID behind SendingTime. A
   BeginString mismatch draws a Logout naming it, an unconditional NextNumIn + 1, the ending wait; a CompID mismatch
   (a present value that differs) Reject 9 with 371, then a Logout; an absent 49 or 56 draws Reject 1 on every session,
   ahead of SendingTime, and the session stays up (FR-026, S-R33). Both are 107 endings; the arm claims a pending mark at entry (spec D-14). On a
   35=5 frame the Logout is the reply kind, with no wait (S-R19). The identity Logout's wait ends at the first peer
   Logout (S-R26; a new step ahead of the BeginString check): one whose identity is correct is processed as LogoutSent's
   confirming Logout is (`fromAdmin`, the `reset_on_logout` reset), one whose identity is wrong is not (S-R31). No 108 arm's Reject
   is assigned an outbound number once fixpp's own Logout is on the wire or about to be (`own_logout_on_the_wire_()`,
   S-R18, S-R28; FR-025). A SequenceReset or Logon a 108 check Rejects is not consumed (S-R27).
6. **The inbound Reject and the GapFill reach `fromAdmin` (D9; S-R3, S-R4).** A Reject is validated and
   SendingTime/CompID-checked, delivered once, logged (one parse on every path; Text as its first 15 bytes and its
   length); a veto draws a Reject of the Reject. A GapFill's veto leaves
   NewSeqNo unapplied.
7. **Unsupported MsgType (D10).** 11 when undefined, BusinessMessageReject 380=3 when defined (FIX.4.2 and above).
8. **PossDup stage 1 (D11; #684).** 122 unparseable → 6; 52 unusable with a parseable 122 → 1 / 4 / 6 by its state.
9. **SessionStatus(1409) (D12; S-R5).** An off-by-default FIXT.1.1 option (C++ and TOML) puts 1409=9 on every too-low
   Logout; `FIXT11.xml` gains 1409 values 9 and 10.
10. **#745 (D13).** `Session::open()` refuses a null effective clock with `clock_not_set`.
11. **#727 (D14; S-R9).** The RED cell runs first; reproduced → before its validate-first Reject
    the acceptor reads the store's next outbound number alone and sets it in the manager (S-R64); refuted → closed with
    the cell.
12. **Surfaces (D15).** C-ABI 1.21, BREAKING, behaviour only (no symbol, no `fixpp_error_t`); Python unchanged in
    surface; W2 took 1.20 (S-R82).

## Technical Context

**Language/Version**: C++23 (Clang 22 local and CI; GCC release sanity; MSVC Tier 2).

**Primary Dependencies**: standalone Asio (coroutines), GoogleTest, Google Benchmark, libFuzzer. No new dependency.

**Storage**: `MessageStore` (memory and file) through the existing persist and hydrate paths; no format change.

**Testing**: GoogleTest cells: the new `session_108_tests` bucket (105 bucket shape, labels `session;108`) and a
validator file in `wire_dict_tests`; re-pinned cells found by recipe (quickstart §1); a Release mallocnesia window;
the fuzz corpus. **Scope (owner, as 106 and 107)**: targeted runs by label or binary on each lane, plus ONE full
`ctest` on `linux-clang-debug` (quickstart §5).

**Target Platform**: Linux (Tier 1); Windows MSVC (Tier 2: quickstart §5's targets built with `-k 0` before the first
labelled push).

**Project Type**: library (fixpp session and wire layers).

**Performance Goals**: no regression beyond §VIII.2's +5 % on every bench `grep -nE 'valid|scan_frame|on_inbound'
bench/ci-suite.txt` finds, each row read for its tier-2 column (known positive: `validator_bench`, `paired`: CI times
it; for a `no` row the local paired run is the evidence; S-R15's `scan_frame_header_bench` and `on_inbound_frame_bench` are `no`
rows the recipe must find, known positives too). `validate_group_bench` is among them and is in 108's paired
run: it calls `validator.validate()`, whose `check_fields` D5 changes (S-R37). All run locally A-B-A-B first (D6). The new per-message work: one comparison per field in the header scan, one branch per frame on
a non-validating session, and the inbound Reject's `fromAdmin` and record.

**Constraints**:
- Allocation: the inbound Reject's and GapFill's `fromAdmin`, and the inbound Reject's record-only parse on a session
  with no Application, are per-message and peer-driven; they use the parse buffer (F-13), witnessed by new Release
  windows (D16). The refusal arms are ungated Rejects and endings (544 R-6,
  R-7; `L-497-1`), no zero claimed. The composed Reject Text is a bounded stack buffer, never a heap string.
- No new `co_spawn`, mutex or `replay_gate` use; the identity sub-arm is awaited inline as every inbound sub-arm is;
  the identity Logout reuses `send_ending_logout_` and its wait.
- Claim discipline: no line numbers or counts in comments; procedures, not results; every new comment checked with
  `.claude/scripts/check-comment-claims.py`.

**Scale/Scope**: `src/session/session.cpp` (`on_inbound_active_`'s order; the identity sub-arm; the Reject branch;
`on_inbound_active_from_admin_failed_`; `on_inbound_active_unsupported_`; `on_inbound_active_gap_fill_`;
`on_inbound_active_poss_dup_`; `on_inbound_active_sequence_reset_`'s veto; the claim sites; `build_inbound_reject_`;
`build_inbound_business_reject_`; `apply_inbound_sequence_reset`; `Session::open()`; the too-low Logout writers;
`on_inbound_not_connected_` for #727), `src/session/scan_frame_header.hpp`, `include/fixpp/wire/validator.hpp`,
`include/fixpp/wire/reject_reason_map.hpp`, `include/fixpp/core/error.hpp`, `src/capi/error.cpp`, the session headers,
config, `dictionaries/FIXT11.xml` and generated code, the C-ABI version and docs, tests, B&L, brain.

No NEEDS CLARIFICATION remains: the spec's two markers are resolved (S-R10, S-R11); every point the rulings leave
silent is an informed default in the spec's Assumptions (D-1 to D-23; D-14 to D-18 from Gate A round 1, ruled as
S-R20 to S-R24; D-19 to D-21 from round 2, ruled as S-R29 to S-R32 in "## Gate A"; D-22 from round 3's scoped edit,
ruled as S-R34; D-23 from round 5, ruled as S-R35) or a research decision here.

## Constitution Check

*GATE: before Phase 0 research, and again after the Phase 1 design.*

### Pre-research (against the spec)

| Article | Requirement | Status |
|---|---|---|
| XVI §3 | `/clarify` before `/plan` (session FSM, wire, error semantics) | PASS: three Clarifications sessions of 2026-12-01 in spec.md |
| XVI §4, XVII §1 | `/analyze`; Gate A triggers | Gate A REQUIRED (Appendix A below); `/analyze` owed after `/tasks` |
| Appendix A, X §6, XI §7, XII §9 | the four controls: `/clarify`, `/analyze`, Gate A, user `/plan` sign-off | `/clarify`: PASS. `/analyze`: owed. Gate A: owed. Plan sign-off: SATISFIED by the owner's end-to-end delegation of 2026-12-01 ("Both end-to-end"), recorded in the parent repository's `decisions/speckit/108-inbound-refusal-reasons-owner-rulings.md` |
| XVI §6 | the orchestrator does not implement | this bundle is docs only |

**Appendix A triggers hit** (so Gate A is required):
- **Session FSM** — the identity endings and their wait, the inbound Reject's and GapFill's `fromAdmin`, the guard
  order, recovery (the GapFill veto), stage 1.
- **Wire format / parser** — validator changes (has-value, format, the per-field order), and the session's header
  scan (`scan_frame_header`, S-R6: FR-004's detection lands there).
- **Error semantics** — a new `core::error` slot (`wire_field_value_empty`); the reason map's default; no new
  `fixpp_error_t`.
- **Codegen layout** — `dictionaries/FIXT11.xml`'s 1409 values; generated code and goldens move (S-R5).
- **ABI surface** — not by a symbol or code; the C-ABI minor bumps for behaviour (D15), reviewed at Gate A as 106's
  1.19 was.
- Threading / concurrency, Security: not triggered (no new awaitable discipline, strand or lock; no TLS change).

### Post-design (against research, data-model and the contract)

| Article | Clause | Design's answer |
|---|---|---|
| I §3, §4 | the catalogue; no silent omissions | TC-005 (the #612 narrowing lifts), TC-010 (14d/14e/14f on FIX.4.2, FIX.4.4, FIXT.1.1), the 2(i) and 2(k) rows cite their new cells; `spec/coverage-index.md` follows |
| II | C++23; Clang, GCC, MSVC | no new language feature; MSVC `-k 0` list in quickstart §5 |
| III | CMake, Conan | one new test bucket in `tests/session/CMakeLists.txt`, one file added to `wire_dict_tests`; no dependency |
| IV | C++ primary; C ABI adjacent; Python via SWIG | no new C or Python symbol; the 1409 option is C++ and TOML only (D12) |
| V | licence | no vendored code |
| VI §4, §5 | coverage index before rows land; Normative References | the spec's Normative References list the coverage index's canonical entries; the sections it relies on that the index lacks (FIX-SL §9.6, §11.11, §11.12 and the 1409 note; FIX44-V1's Tag=Value syntax; FIX44-V2's test cases 2i, 2k, 7, 14d–14f; the TagValue Encoding sections, which have no DocAbbrev) are listed as owed and added before the PR's rows land; NOT YET MET until those entries exist and a DocAbbrev for TagValue is ruled ("## Gate A", S-R25) |
| VII §3, §4 | TDD; no code without a test | every IN row has a RED-first cell on `43b56978` (contract C-9); re-pinned cells edited before the code |
| VII §5 | conformance corpus | TC 2(i), 2(k), 7, 14d–14f witnessed; the corpus runs as for any PR |
| VII §7 | fuzzing for parser-touching code | `scan_frame_header` and the validator are parser-touching: `fuzz_session_recovery_admin_parse`'s corpus gains empty-value frames and an invariant on the new member (D6); the validator's fuzz harness (`tests/fuzz/fuzz_wire_validator.cpp`) gains empty and malformed values and two invariants (D6); each harness runs at least 10 minutes under `linux-clang-asan` with `FIXPP_BUILD_FUZZ=ON`, its duration and executions recorded (T207) |
| VII §8 | grouped tests, ctest labels | the new session cells are a 105-shape bucket selected by `-L 108`; the validator file joins an existing grouped binary |
| VIII §2, §3 | +5 %; a benchmark with a perf change | two per-message paths change (the scan, D6, for every caller of `scan_frame_header`, which its own bench bounds; `check_fields`, D5): the bench set is derived from `bench/ci-suite.txt` by research D6's recipe, each row read for its tier-2 column (known positive `validator_bench`, `paired`, timed by CI; a `no` row's evidence is the local run), `validate_group_bench` included (it runs `check_fields`; S-R37); all run locally A-B-A-B before the first labelled push (quickstart §6) |
| VIII §5, XV §1 | zero allocation between parse and `fromApp`; the per-message zero | the per-message additions are allocation-free (a comparison, members, a branch); the inbound Reject's parse, `fromAdmin` and record use the parse buffer and the logger's inline arguments, witnessed by three new Release windows: the inbound Reject with and without an Application, and the GapFill with an accepting `fromAdmin` (D16); refusal arms fall under 544 R-6/R-7 with no zero claimed |
| IX §1 | diff coverage 95/85, no uncovered error path | each new branch has a cell (C-9); the build-failure exits of the identity Logout and the shaped Text are cells or assessed in the verify record |
| IX §2 | ASan, UBSan, TSan | targeted runs (quickstart §5) |
| IX §4 | clang-tidy, format, cppcheck, IWYU | as for any PR |
| X §1, §4, §7 | versioned C contract; append-only codes; BREAKING declared | no symbol, signature or code; C-ABI 1.21 BREAKING (behaviour only): `version.h` entry, observers' clauses, freeze manifest, every in-repository consumer re-run (D15) |
| XI §1–§5 | coroutines, cancellation, strand | the new sub-arm and dispatches are strand-confined inline awaits; no mutex; the identity wait is 105's |
| XII | TLS | not touched |
| XIII §2 | async logging | the inbound Reject's record is an `FIXPP_SLOG` through the async logger, format string registered, within `k_max_args`: Text's first 15 bytes and its length (spec D-9, D-20) |
| XIV §2 | pluggable interfaces | `Application::fromAdmin` already covers MsgType 3 and 4; no interface change |
| XV §9, §15 | no `std::mutex` in coroutines; no application-message drop | none added; a frame refused for an empty value is Rejected (answered and consumed), not dropped |
| XVI §6 | orchestrator does not implement | docs only |
| XVII §2, §8 | Gate B; `/speckit-verify` after `/implement` | planned |
| XVIII | roadmap | inside v1.0 scope (session layer, FIX 4.0–FIXT.1.1) |
| XIX §5 | API pages regenerate | public headers change: `SessionConfig` (one member), `build_logout` (a defaulted parameter), `Session`'s private members; the tree tracks no Doxygen configuration (`git ls-files` lists none), so nothing regenerates; the C docs change in `version.h` and `session.h`. `build_logout`'s mangled symbol and `sizeof(SessionConfig)` change: a pre-release C++ consumer rebuilds, disclosed in B&L (§X.7 covers the C ABI only) |
| XX | amendments | none |

No violation. Complexity Tracking records the structural additions.

## Project Structure

### Documentation (this feature)

```text
specs/108-inbound-refusal-reasons/
├── spec.md
├── plan.md              # this file
├── research.md          # F-1–F-18, the C++ Reject rule, D1–D19, the authority per default, supersession, risks
├── data-model.md        # E-1–E-16
├── quickstart.md        # censuses, RED runs, mutants, scope, benches, close-out
├── contracts/
│   └── inbound-refusal-reasons-108.md   # C-1–C-9 (C-9: the class table with its cells)
├── checklists/requirements.md
└── tasks.md             # /speckit-tasks output
```

### Source Code (repository root)

```text
src/session/scan_frame_header.hpp      # FrameHeader::first_empty_tag, sending_time_present, orig_sending_time_present, sender_comp_id_present, target_comp_id_present and their setting (E-3; D6, D11; E-16)
src/session/session.cpp                # E-1's order; the identity sub-arm (E-6); the Reject branch and its record (E-7); from_admin_failed_ with the reason (E-5); unsupported_ (E-9); gap_fill_ (E-7); poss_dup_ (E-8); sequence_reset_'s veto; the claim sites (E-5); build_inbound_reject_ and the shaping step (E-2); build_inbound_business_reject_; apply_inbound_sequence_reset; open() (E-11); the too-low Logout writers (E-10); on_inbound_not_connected_ (#727, conditional)
include/fixpp/session/session.hpp      # the sub-arm's declaration; the reason parameters; the mark's and owed record's reason (E-5); the removed overload; ending_wait_state's identity flag (E-6)
include/fixpp/session/session_config.hpp   # the 1409 option (E-10)
include/fixpp/session/admin_messages.hpp   # build_logout's defaulted SessionStatus parameter
src/session/admin_messages.cpp         # build_logout writes 1409 when asked; the internal shaped-Reject encoder (research D1)
src/session/<internal header>          # the encoder's declaration (proposed detail::build_shaped_reject; name the implementer's)
include/fixpp/wire/validator.hpp       # check_fields' order; has-value; check_value's format arms (format slot, Boolean) and check_float; validate_field (E-4)
include/fixpp/wire/reject_reason_map.hpp   # 4 and 6 arms; default 99; header comment corrected
include/fixpp/wire/errors.hpp          # a helper for the new slot, if the validator uses the helpers
include/fixpp/dict/table_view.hpp      # enum_valid's Floor 2, only if D5's read requires
include/fixpp/core/error.hpp           # wire_field_value_empty, its name in the switch
src/capi/error.cpp                     # wire_field_value_empty → FIXPP_ERR_WIRE_CONFORMANCE
src/config/scalar_mappers.cpp          # the TOML key
src/config/toml_config_loader.cpp      # the known-key list
src/log/format_registry.cpp            # the inbound Reject record's format string
dictionaries/FIXT11.xml                # 1409 values 9 and 10
dictionaries/README.md                 # FIXT11's second vendoring exception and its Refresh-recipe step (research D12)
tests/dictionary/xml_enum_codeset_test.cpp   # FIXT11's code total (found by research D12's recipe)
(generated code and codegen goldens)   # regenerated, re-derived by git status after regeneration (research D12)
include/fix/c_api/version.h            # the 1.21 entry; FIXPP_C_ABI_VERSION_MINOR
include/fix/c_api/session.h            # the observers' 1.21 clauses
tools/capi_freeze.sha256               # regenerated
tests/session/test_108_inbound_refusal_reasons.cpp   # new: Refusal108 cells (contract C-9)
tests/session/CMakeLists.txt           # session_108_tests (105 bucket shape, "session;108")
tests/wire/test_108_validator_value_checks.cpp       # new: ValueChecks108 cells
tests/wire/CMakeLists.txt              # the file joins wire_dict_tests
tests/session/test_106_identity_first.cpp            # #727's cell and the per-cell outbound seed
tests/alloc_guard/test_544_run_thread_windows.cpp    # the inbound Reject window (D16)
tests/alloc_guard/CMakeLists.txt       # its ctest entry
tests/fuzz/fuzz_session_recovery_admin_parse.cpp     # the new member's invariant (D6)
tests/fuzz/fuzz_wire_validator.cpp     # empty and malformed values (VII §7)
tests/fuzz/corpus/...                  # seeds for both harnesses
tests/capi/expected_error_map.csv, tests/core/test_101_error_completeness.cpp, tests/capi/error_surface_test.cpp   # the new slot
tests/config/test_quickfix_parity_table.cpp          # the 1409 key's entry ("no QuickFIX key")
(every cell quickstart §1's recipes find)            # re-pinned before the code
bench/session/                         # no change; the paired run uses the existing benches
spec/behaviors-and-limitations.md      # the B&L delta below (live file only)
spec/behaviors-and-limitations-closed.md   # L-075-1 and L-509-1 move here when closed
spec/feature-catalogue.md, spec/coverage-index.md    # TC-005, TC-010, 2(i), 2(k)
brain/components/*.md                  # below
```

**Structure Decision**: one new private sub-arm in `Session` (the identity refusal), one shaping step for every
session Reject, the internal `FrameHeader` members data-model E-3 names and one flag on the ending wait; every other change edits an existing arm in place. The
validator stays one walk with a different per-field order.

## Merge order and the W2 overlap (research D17)

[superseded by S-R82: W2 took 1.20, and 108 merges W2 and takes C-ABI 1.21; the conflicts met are in the evidence file,
"W2 merge"]

108 merges first. **Verdict: no textual conflict expected.** The two lanes share `include/fixpp/wire/validator.hpp`
(108: `check_fields`, `check_value`, `check_float`, `validate_field`; W2: `consume_group`, `validate_group_level`) and,
conditionally on both sides, `include/fixpp/dict/table_view.hpp` (108: `enum_valid`; W2: group accessors). 108 does
not touch `src/wire/offset_table.cpp`, `include/fixpp/wire/parser.hpp` or the dictionary loaders; W2 does not touch
`scan_frame_header.hpp` or `session.cpp`'s arms. **W2 must rebase over**: 108's validator hunks; the reason map's new
arms (W2's §5.4 item 4 reads the map); `version.h`'s 1.20 entry, the observers' clauses and the freeze manifest (W2
takes 1.21); and the behaviour change that a group member with an empty or malformed value draws 4 or 6, so W2's
cells pinning a reason on a group member are re-run after the merge (W2 note §11 item 3). If W2 merges first, 108
rebases instead and takes 1.21.

## C ABI, Python and configuration (research D15, D12)

- **C-ABI 1.21, BREAKING, behaviour only** (107 R4's precedent and §X.7): a C session (non-validating by default;
  `fixpp_session_config_set_validate_inbound_messages` turns validation on)
  stops delivering a frame with an empty value; an identity mismatch now writes a Logout and waits; a validating C
  session's reasons move. No symbol, signature, type, constant or `fixpp_error_t` changes: the new `core::error`
  slot maps to `FIXPP_ERR_WIRE_CONFORMANCE`, and the validator's format result reuses an existing slot that no C
  function returns. Observers with a 1.21 clause:
  `fixpp_session_config_set_validate_inbound_messages` (S-R83 (5)), `fixpp_session_is_established`, `fixpp_session_close`,
  `fixpp_session_send`, `fixpp_session_register_callback`, `fixpp_session_register_send_callback`.
- **The veto rows (S-R1)**: no C or Python route (`CapiApplication` has no `fromAdmin`).
- **Python**: no surface change; the suite re-runs (§X.7's in-repository consumers).
- **The 1409 option**: C++ `SessionConfig` and TOML; no C setter, no Python (1.19's `write_timeout_ms` precedent);
  disclosed in the 1.21 entry and B&L.
- **#745**: no C reach (`fixpp_engine_start` already refuses a null clock, B-050-1).

## B&L and brain

Edit the **live** `spec/behaviors-and-limitations.md` only (resolved rows move to the closed file). Every id below
was found in the live file at `43b56978`; tasks re-grep each before editing.
- **Close**: `L-075-1` (no reason 4), `L-509-1` (the PossDup 52 fall-through).
- **Amend**: `B-075-4` (closed for FR-002's types; its `54=` example conditioned on QuickFIX's
  `ValidateFieldsHaveValues`), `B-041-1` (35=5 only), `B-103-5` (an empty `7=` → 4 on every session, FR-001 or FR-004; a non-numeric `7=X` → 6 on a validating session, still answered as 7=1 without one),
  `B-028-1` (a) and `L-028-2` (identity answered; an absent CompID → Reject 1, FR-026), `B-105-1` (the identity Logout's wait), `B-105-2` (the identity
  Logout's wait, which ends at the first peer Logout, S-R26: processed as LogoutSent's confirming Logout is when its
  identity is correct, unprocessed when it is wrong, S-R31; W-8 absorption of other identity failures), `B-107-1` (the identity class: answered, still no `fromAdmin` and no reset; the
  departures row for a wrong-BeginString Logout; a wrong-identity Logout ending the identity Logout's wait joins its
  exceptions, S-R31; and under S-R34, with `B-105-2`, a peer Logout without 49 or 56 draws Reject 1, is not
  processed and no longer ends the session or the wait, which runs to its bound), `B-104-1` (re-read; its identity exception keeps its no-reset
  text), 107's U-13 row, `B-009-3` / `L-038-1` (row 12's 6 against Guard (3)'s 10; an empty 52 on an established session now draws 4 and
  stays Active, and L-038-1's sentence mapping an empty 52 to 10 there is corrected), `B-103-10` (its validate-gate
  carve-out gains FR-004's empty-value Reject), `B-041-2` (`Session::open()` too),
  `B-104-6` (the 1409 option), `B-101-4` (the shape follows the judging table, the one the validate gate uses for MsgType 3,
  on FIXT the transport route's; it reaches the establishment Rejects, whose routing is unchanged, contract C-1.5), `L-497-1` only if D16's window
  shows a residual (else unchanged).
- **New, a 108 section**: B-108-1 (the class: every Active refusal's reason, the shape rule, the order and every
  contract C-9a pair whose answer moves, the round-3 pairs at the sub-arm branches and the round-4 pairs at their
  outcomes, in LogonReceived and while fixpp's own Logout is on the wire included; the absent CompID's Reject 1, S-R33,
  and S-R34's cost (a peer Logout without 49 or 56 no longer ends the session or a wait); the undefined tag with an empty value → 4;
  an empty MsgSeqNum(34) → Reject 4 with RefSeqNum(45)=0, nothing consumed; a repeating-group member with an empty or
  malformed value → 4 or 6 (the walk is flat, data-model E-4); S-R27: a SequenceReset or Logon a
  108 check Rejects is not consumed, so a GapFill with an empty field leaves its gap open, bounded by the resend gap
  deadline while a resend is outstanding); B-108-2 (the inbound Reject: `fromAdmin`, the record with its parse on every
  path and its 15-byte Text with the length, a late parse failure's close only where `fromAdmin` was owed, an absent field told apart from a received 0 (data-model
  E-7), the veto, and F-8's validation-off path with no record); B-108-3 (the 1409 option and its surfaces); B-108-4 (C-ABI
  1.21); the departures table — exactly the rows of the spec's "New departures from QuickFIX" list (spec "B&L and catalogue
  delta"), the one source FR-023 names; the plan keeps no second copy. Disclosures: the Reject-of-Reject exchange is non-amplifying and unbounded
  while both applications veto (as QuickFIX); `build_logout`'s symbol, `sizeof(SessionConfig)` and `Session`'s layout (private
  members) change (pre-release C++ consumers rebuild).
- **I-5** amended by data-model E-12 (005 not edited).
- **Catalogue**: TC-005, TC-010, the 2(i) and 2(k) rows; `spec/coverage-index.md`.
- **Brain** (each read before editing; `brain/components/<component>.md` lists every document claiming the component):
  `brain/components/session.md` (a 108 section: the class, the shape rule, the identity endings, the rejected
  alternatives of D1, D6, D8), `brain/components/inbound-message-path.md` (the guard order and the scan's empty-value
  record), `brain/components/wire.md` (the validator's per-field order and the format slot), `brain/components/errors.md`
  (the new slot under its rules 2 and 4), `brain/components/c-api.md` (a C-ABI 1.21 section),
  `brain/components/config.md` (the 1409 key, C++ and TOML only), `brain/components/quickfix-compat.md` only if the
  departures table needs a pointer, and `brain/log.md` per its convention. Late brain edits go to `main` after merge,
  not to the PR after CI.

## Findings against the rulings (reported, not silently applied)

- **S-R10**: C++ limits 373 by value on FIX.4.2 only; on FIX.4.3 it writes 99, which FIX.4.3 does not define.
  Resolved by D1's dictionary rule and spec D-10 (a departure from C++ for 99 on FIX.4.3).
- **The Length/Data edge case** (spec, before clarify): a pair with empty halves is read without a fault, so "stays
  092's disposition" held only for faulting shapes; spec D-7.
- **FR-014 vs C++**: C++ leaves NextNumIn at a vetoed GapFill's number; the spec keeps N + 1. Recorded as a departure.
- **FR-016 "absent → 6"**: an absent 52 on a PossDup Logout reaches stage 1 (35=5 keeps its exemptions); spec D-11
  answers absent → 1, empty → 4, unparseable → 6, as for 122. FR-016 amended in this commit.
- **The empty MsgType edge case** (spec): an empty 35 is not garbled today (F-15). The plan's first reading (spec
  D-13) made it garbled in Active; Gate A round 1 showed SL §4.5.2's MsgType clause is positional only, and S-R17
  reverted it: 11 kept when validating, 4 with 371=35 without a validator.
- **FIXT's Reject table** (F-14): the session dictionary may be an application dictionary with no Reject; D1 judges by
  the transport route's table instead.
- **Row 24's no-Application leg** would keep 3 (forbidden by FR-006) or become a BMR under FR-007 (35=A is not an
  application MsgType); spec D-12 names 99.
- **Corrections recorded by S-R13's session**: `Engine::start()`, not `Engine::open`; `Session::open`'s comment.

## Complexity Tracking

| Addition | Why needed | Simpler alternative rejected because |
|---|---|---|
| A shaping step for every session Reject, judged against the table that validates MsgType 3 | S-R10 and SC-010: a validating peer on the same BeginString must accept fixpp's Reject | a static per-BeginString table reproduces C++'s FIX.4.3 99 exposure and ignores custom dictionaries (D1) |
| Members on the header scan (the first empty field; 52's and 122's presence) | FR-004 must answer before every guard (FR-012), and stage 1 must tell absent from empty (FR-016, FR-017); the scan is the only walk that runs there | a second walk doubles the per-frame cost on the default path; the parse or the framer run later or belong to every consumer (D6) |
| A session-internal Reject encoder with presence bits | S-R10's shape omits 373 on some BeginStrings, and `build_reject_with_text` writes 373 on every call | changing the public builder changes a public C++ function's output for every caller (research D1 (c)) |
| A new identity sub-arm | the identity answers need Reject, advance, Logout and wait, in 107's ending sense | inlining it into `on_inbound_active_` grows the per-message frame, the trade 544 §2.2 split on purpose |
| A reason on 107's mark and owed record | the owed Reject is written long after the veto (107 R27) | re-deriving the reason at the claim has no source: the veto's error is gone by then |

## Gate A

- Round 1 applied 2026-12-01: Codex P1=2 P2=6 P3=1; Opus post-judging P1=1 P2=10 P3=7; rewrite addresses root causes 1, 2, 3, 4, 5, 6. Reviews: research/reviews/codex_108-inbound-refusal-reasons_gate_a_review.md, research/reviews/opus_108-inbound-refusal-reasons_gate_a_adversarial_review.md (parent repository).
  - Root causes, as the Opus review numbers them: 1 the cited authority re-read for the clause relied on (D-13 reverted by S-R17; research "The authority each informed default rests on"; D-17); 2 reused helpers read for their own contract (the internal Reject encoder; data-model E-14; S-R19's reply Logout; the identity claim's receipt); 3 precedence, not only arms (the two-pass class-table recipe; rows 1a, 1b, 13a, 13b; the row 24 split; FR-022 restated; contract C-9a); 4 every C-9 cell labelled RED-first, pin or control with its base reading (the two E-8 cells; SC-010 calls the validator); 5 S-R18's predicate `own_logout_on_the_wire_()` for every 108 arm, re-read after each suspension (FR-025; data-model E-15; the identity claim at entry, spec D-14); 6 accounting recipes widened (the bench set from `bench/ci-suite.txt`, `validator_bench` paired; FIXT11's pins in `tests/dictionary`; `dictionaries/README.md`'s exception).
  - Rulings S-R17 to S-R19 are in the parent repository's `decisions/speckit/108-inbound-refusal-reasons-owner-rulings.md`.

| Finding | Where it is applied |
|---|---|
| Codex #1 (Opus P2) | research D1 "Where it lives", data-model E-2 and E-14, contract C-1.6, Project Structure, Complexity Tracking, cell `PublicBuildRejectWithText_ByteIdentical` |
| Codex #2 (Opus P1) / S-R17 | spec D-13, FR-001, FR-004, the framing-field edge case, Clarifications; research F-15, D5, D6, D7, supersession (the 093 C-2 row removed); data-model E-1, E-3; contract C-2.2, C-2.4, C-9 (`EmptyMsgType_*`); quickstart C-3, M-19 |
| Codex #3, N-4 | spec class table (rows 1a, 1b, 13a, 13b) and its two-pass recipe, FR-022, the precedence edge case, B&L delta (`B-009-3`, `L-038-1`, `B-103-10`); contract C-9a; quickstart C-2, C-3, M-28 |
| Codex #4 | spec rows 24a / 24b, D-12; contract C-5.2, C-9; quickstart C-3 |
| Codex #5 | contract C-9's kind column; `PossDup_Empty122_Reason4`, `PossDupLogout_Absent52_Reason1`, M-16b, M-16c; SC-010; quickstart §2.2 |
| Codex #6 (Opus P3) | spec edge case and B&L disclosure; contract C-3.6; research R5 |
| Codex #7 (Opus P3) | spec B&L disclosures; research D12 "Builder"; this plan's XIX row and B&L |
| Codex #8 (Opus P3) | spec Normative References; this plan's VI row (NOT YET MET); S-R25 below |
| Codex #9, numbering | ranges normalised: research D1–D19 and F-1–F-15 (F-13 moved into order), spec defaults D-1–D-18, data-model E-1–E-15 |
| N-1 / S-R19 | spec FR-010, FR-011, User Story 3 scenario 3, B&L departures; research D8 step 4; data-model E-6 step 4; contract C-4.1, C-4.2, cells `*_ReplyNoWait_*`, M-27 |
| N-2, N-3 / S-R18 | spec FR-013, FR-025, edge cases, D-14 to D-16, F-7; research D8 step 1; data-model E-1, E-6, E-14, E-15; contract C-3.7, C-4.3, cells `Identity_*`, `OwnLogoutOnWire_NoReject`; M-23 to M-25 |
| N-5 | research D6 "Cost"; this plan's Performance Goals and VIII row; quickstart §5, §6 |
| N-6 | research D12 (recipe widened, vendoring record); Project Structure; quickstart §3, C-3 |
| N-7 | spec D-17 and the B&L departures; research "The authority each informed default rests on" |
| N-8 | spec D-18; research D5; data-model E-4; cell `DecimalOverflow_Reason5`, M-21 |
| N-9 | research "Supersession": the T056 ordering comment and Guard (3)'s no-reject-loop comment |

### Round 1 — disagreements

Where the Opus adversarial review disagrees with Codex, Codex's counter-proposal is not applied as written:
- **Codex #1 (P1 → P2, severity only).** Opus confirms the defect and the fix shape; the fix is applied. Kept P2:
  `Refusal108.RejectShape_ByBeginString`, `Refusal108.FixppPair_NoRejectOfOwnReject` and M-7 would fail on the first
  case that needs 373 omitted, so the defect could not ship silently.
- **Codex #2 (counter-proposal "Reject 4 everywhere" not applied).** S-R17 keeps a validating session's Reject 11
  (TC 2(q); QuickFIX C++ runs `checkMsgType` before `iterate` when it has a dictionary) and gives 4 with 371=35 only
  to a session without a validator.
- **Codex #6 (P2 → P3; the chain cap not applied).** A cap on consecutive Reject-of-Reject exchanges would be a new
  owner decision, and QuickFIX has the same property under owner Q2's chosen behaviour. The wording "loop bound" is
  corrected and the exchange disclosed instead.
- **Codex #7 (P2 → P3; the `build_logout` overload not applied).** The constitution's binary-compatibility rules
  (§X.7, IX §5) cover the C ABI; the C++ symbol and `SessionConfig` layout change is disclosed, not avoided.
- **Codex #8 (P2 → P3, severity only).** Every page cite was verified correct; the canonical rewrite is applied as far
  as the coverage index allows, and the VI row says NOT YET MET rather than PASS (S-R25).

### Round 1 — rulings requested (ruled as S-R20 to S-R25, accepted as recommended; rulings record)

Each follows the owner rule (FIX documents first; QuickFIX C++ where no downside; correctness first; departures to
B&L). Recommendation first.
- **S-R20 (spec D-14; the identity arm and a pending too-high mark).** Recommend: the arm claims the mark at entry,
  synchronously, before its advance, takes the pending receipt owner with an unvetoed claim under `reset_on_logout`,
  and hands claim and receipt to `send_ending_logout_` (which gains a parameter for them) so a `close()` begun meanwhile
  waits for the reset (B-104-2) [narrowed by S-R56: not a terminal `close()` begun before the identity Logout has its MsgSeqNum, which writes nothing further and owes nothing; contract C-4.3]; on an exit before its Logout it releases both. It keeps TC 2(k)'s Reject 9 ahead of the Logout and FR-013's "the identity
  Logout claims the mark", and makes the order deterministic. Alternative: let 103's bound go first and re-test for
  `acking` after every suspension; it drops Reject 9 whenever the bound wins.
- **S-R21 (spec D-15; where S-R18's test sits).** Recommend: in each IN arm's own site (data-model E-15), not in the
  shared Reject leaves, so the CONFORMS rows 2, 20 and 22 keep their behaviour (FR-022) and 107's owed-claim Rejects keep
  107's routing; those CONFORMS writers become follow-up F-7. Row 3 joins S-R18, because `refuse_active_frame_`'s
  refusal shares the validate gate's slow path and a Reject after fixpp's own Logout is what FIX 4.4 Vol. 2 forbids. Alternative: test in the shared leaves, which
  reaches every writer by construction but changes CONFORMS rows and 107's routing inside this feature.
- **S-R22 (spec D-16; the owed-claim Reject after an identity Logout).** Recommend: keep 107 R27/R28 (the owed Reject
  follows the claiming Logout), reading S-R18 as covering the Rejects that answer the current frame; S-R2 moved only
  the reason. Alternative: suppress it under S-R18, which reopens 107's routing.
- **S-R23 (spec D-17; the validator's order beyond the per-field walk).** Recommend: record as a departure (required
  fields after the walk; wire order). Peer-visible only for a frame with two faults; adopting C++'s whole order
  restructures the walk W2 also edits. Alternative: adopt C++'s order (`checkHasRequired` before the walk; header,
  trailer, body).
- **S-R24 (spec D-18; a decimal that overflows).** Recommend: 5 (TC 14e, a value out of range; the syntax is valid).
  Alternative: 6, as every other decimal parse failure.
- **S-R25 (Normative References; constitution VI §4, §5).** Recommend: add a DocAbbrev for the FIX TagValue Encoding
  document (for example `FIX-TV`) to the coverage index's registry with rows for §4.2.5 and §4.3.2, and add the owed
  FIX-SL (§9.6, §11.11, §11.12) and FIX44-V1 / FIX44-V2 entries the spec lists, in the PR before its catalogue rows
  land. Alternative: cite the TagValue sections as informative only, outside VI §5's list.

### Round 2

- Round 2 applied 2026-12-01: Codex P1=2 P2=4 P3=1; Opus post-judging P1=0 P2=6 P3=7; rewrite addresses root causes 1, 2, 3, 4, 5, 6. Reviews: research/reviews/codex_108-inbound-refusal-reasons_gate_a_2_review.md, research/reviews/opus_108-inbound-refusal-reasons_gate_a_2_adversarial_review.md (parent repository).
  - Root causes, as the Opus review numbers them: 1 the precedence matrix enumerated by hand (contract C-9a regenerated as a grid of every check 108 adds or moves × every later E-1 leaf, by a stated recipe, with a NextNumIn rule per check, a disposition per cell and a RED-first witness per moving pair; data-model E-1 split into the leaves the grid crosses; S-R27's consume rule in FR-001, FR-004, FR-011, FR-016, the class table and C-2); 2 a new reader specified without its data (`FrameHeader`'s presence bits for 52 and 122; the inbound Reject record's parse on every path, its parse-failure rule, its 15-byte Text with the length, its no-Application allocation window; `ending_wait_state`'s identity flag for S-R26); 3 inherited rules paraphrased (FR-013 and C-4.3 narrowed to S-R26 with LogoutSent's rule quoted; the TC 2(i)/2(k) notes quoted; D-8's undefined empty tag; D-9 cites S-R3); 4 instruments without a known positive (quickstart C-6 a caller census with a known positive and a site manifest; Tc7 asserts no `fromApp`, M-31; every `OwnLogoutOnWire_NoReject` sub-case labelled by its base reading); 5 record state (S-R20 to S-R28 marked ruled; every range refreshed; the checklist); 6 Codex #2 (FR-025, FR-013, E-15, C-3.7, C-4.3 and research D8 in number-assignment terms; the ordering cell and M-32).
  - Rulings S-R26 to S-R28 are in the parent repository's `decisions/speckit/108-inbound-refusal-reasons-owner-rulings.md`.

| Finding | Where it is applied |
|---|---|
| Codex #1 (Opus P2) / N-2 / root cause 1 | contract C-9a regenerated (recipe, grid, pair table E1–E18, R1–R8, S1–S3, B1, T1); data-model E-1's leaves and step 3a; spec FR-022, SC-001, the precedence edge case, B&L B-108-1; quickstart C-3, M-28 to M-30 |
| Codex #2 (Opus P3, wording) / S-R28 | spec FR-013, FR-025, Clarifications; data-model E-6, E-15; contract C-3.7, C-4.3, cell `RejectNumberedBeforeLogout_CloseDuringStore`; research D8 step 1; quickstart M-32 |
| Codex #3 | data-model E-3, E-8, E-13; research F-16, D6, D11; contract C-6.1, cells `PossDupLogout_EarlierEmptyField_*`; spec FR-016, the Logout empty-field edge case; plan Project Structure; quickstart M-34 |
| Codex #4 | spec D-8, FR-003, Clarifications, B&L B-108-1; data-model E-4; research D5; contract C-2.1, cell `ValueChecks108.UndefinedEmpty_Reason4`; quickstart M-5 |
| Codex #5 (narrowed) | spec FR-008, D-9, D-19, D-20, B&L B-108-2; data-model E-7, E-14; research F-18, D9, D16; contract C-3.2, C-8.4, cells `Tc7_InboundReject_LongText_PrefixAndLength`, `InboundReject_NoApplication_Logged`, `InboundReject_LateParseFailure_RecordFieldsAbsent`; plan Constraints, VIII §5 and XIII rows; quickstart §3, M-35 |
| Codex #6 (Opus P3) | quickstart C-6 (caller census, known positive, manifest); spec FR-018; contract C-7.2 and the 1409 cell's TEST_P; research D12 "Sites" |
| Codex #7 (Opus P3, extended) | spec Input, Decision basis, Normative References, D-14 to D-18; plan Input, "No NEEDS CLARIFICATION", the round 1 requests heading; research inputs; checklist |
| N-1 / S-R26 | spec FR-013, the identity edge case, TC 2(i)/2(k) quotes, D-21, B&L (B-105-2, the departure); data-model E-1 step 3a, E-6, E-14; research F-17, D8 step 6, the authority section; contract C-4.3, cells `IdentityWait_EndsAtAnyPeerLogout_Unprocessed` (superseded by S-R31: `IdentityWait_WrongIdentityLogout_EndsUnprocessed` and `IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent`), `SendingTimeWait_WrongCompIdLogout_Absorbed`, `LogoutSent_WrongCompIdConfirmingLogout_Processed`; quickstart M-33 |
| N-2 / S-R27 | spec FR-001, FR-004, FR-011, FR-016, rows 4b, 6 and 12, edge cases, B-108-1; data-model E-6, E-7, E-8, E-14; research D8 step 3, R7, the authority section; contract C-2.1, C-2.2, C-4.2, C-9a pairs E3, E10, E15, E16, cell `Tc2k_SequenceResetAndLogon_NotConsumed` |
| N-3 | data-model E-1 step 15, E-7 step 5; contract C-3.2, the Tc7 cells; quickstart M-31 |
| N-4 | contract C-9's S-R18 rows (each sub-case with its base reading; stage 1's frame named) |
| N-5 | spec D-9; research's authority entry for D-9 |
| N-6 | research D6 "Every caller pays it"; plan VIII §2, §3 row |

### Round 2 — disagreements

Where the Opus adversarial review disagrees with Codex, Codex's counter-proposal is not applied as written:
- **Codex #1 (P1 → P2, severity; one item declined).** The fix shape is applied by construction (the grid). Its item
  "application delivery" is row 4b itself, already witnessed by `Refusal108Tc14.Tc14d_NonValidating` (the grid's 16e cell
  reads O:4b), so no separate pair is added for it.
- **Codex #2 (P1 → P3; the post-assignment re-check not applied).** S-R28: nothing between a site's last read and the
  leaf's `assign_outbound` yields the strand, so a Reject is numbered before any Logout begun later, and the stores keep
  number order on the wire. Re-checking after `assign_outbound` and dropping the frame would open an outbound gap, or
  through `take_back_outbound` break the Logout's store order. Applied instead: the wording in number-assignment terms,
  the ordering cell, and Codex's proposal as the mutant M-32 that must turn that cell RED.
- **Codex #5 (narrowed).** The delivered path already has its source (the dispatch lambda's parsed view); the fix
  names it and adds the undelivered path, the parse-failure rule and the Text length.
- **Codex #6 (P2 → P3, severity only).** The option is off by default and C-7.2 named its sites; the census is
  rewritten as asked.

### Round 2 — rulings requested (ruled as S-R29 to S-R32; S-R29, S-R30 and S-R32 as recommended, S-R31 against the recommendation; rulings record)

Each follows the owner rule (FIX documents first; QuickFIX C++ where no downside; correctness first; departures to
B&L). Recommendation first.
- **S-R29 (spec D-19; the inbound Reject record's source and a parse failure).** Recommend: one parse of the frame
  through `parse_and_dispatch_` over the inbound parse buffer on every path; with no Application, or in LogonReceived,
  its callback writes only the record. A parse that fails writes the record with its fields absent, and closes the
  session (the late-parse close, `close_on_late_parse_failure_`, 093 contract C-3 I-4) only where `fromAdmin` was owed; a no-Application session keeps today's persist and stays up.
  Alternatives: five more header-scan members (a cost on every frame, not on Rejects only); or the late-parse close on every
  path (a new ending for a frame the session never delivers, with no FIX basis).
- **S-R30 (spec D-20; the record's Text).** Recommend: Text's first 15 bytes and its length (RefMsgType likewise),
  within the record's `k_max_args`, disclosed in B-108-2. Alternative: an owned, bounded copy, which allocates per
  inbound Reject or grows the fixed-size log record for every caller.
- **S-R31 (spec D-21; reading S-R26).** Recommended, NOT adopted: during the identity Logout's wait, no peer Logout is
  processed, a correctly identified one included (no `fromAdmin`, no reset). Alternative: process a correctly identified
  reply through 107's ending-response path, which needs the identity checked first. **Ruled (S-R31, refining S-R26):**
  the end test stays a new step ahead of the BeginString check, keyed on the identity arm's flag on the ending wait, and
  checks the peer Logout's identity itself (BeginString; CompIDs with `check_comp_id` on). A correctly identified peer
  Logout is processed exactly as LogoutSent's confirming Logout is (107 R7's class: `fromAdmin` by its frame class, the
  `reset_on_logout` reset; NextNumIn not advanced, as `on_inbound_logout_sent_` does); a wrong-identity one ends the
  wait unprocessed. Reason: the literal reading drops `fromAdmin` and the reset for a received peer Logout that ends
  the session, reopening 107 R7 without cause.
- **S-R32 (spec D-21; 107's other waits).** Recommend: not in 108. 107's waits armed from Active keep 105's W-8
  absorption of a wrong-identity peer Logout (pinned by `Refusal108.SendingTimeWait_WrongCompIdLogout_Absorbed`), so no
  merged decision (B-105-2's bound) is reopened; the widening stays the owner's to order, outside 108.
  Alternative: key step 3a on every wait armed from Active, which ends those waits earlier and reopens 105.

- 2026-12-01: S-R31 applied before round 3 (ruling application, not a Gate A rewrite).
- 2026-12-01: round 3 exhausted (Codex P1=0 P2=1 P3=1; Opus P1=0 P2=3 P3=3); owner chose hand-edit + one targeted round; scoped edit applied: data-model E-1 re-derived from every branch of each sub-arm, with a recipe and a known positive (10b1 to 10b4, 10d to 10q; LogonReceived and own-Logout-on-the-wire read as grid dimensions); contract C-9a regenerated from it (column 5c; pairs B2, E5a, E5b, E8b, E9a, E9b, K1, K2, R9, RK, S4, S5, T2, W1, W2 and the absent-CompID rule pair A; E5, E7, E8, E9 narrowed; S1's base reading corrected; leaf pins); S-R33 applied (spec FR-026, class row 6a, D-22, FR-011/FR-012/C-2.3/C-4.2/C-4.4/C-4.5, data-model E-3's 49/56 presence bits and E-16, cells `AbsentCompId_*` and `Precedence_AbsentCompId`, M-38 to M-40, B&L); FR-008's knob-off scope as follow-up F-8; class rows 13a, 13b and 14 narrowed and 13c (the resend gap deadline) added with pins; the identity-wait cells relabelled RED-first on their precondition; provenance ranges S-R1 to S-R33; the round-2 table's superseded cell name; the spec's C-ABI and Appendix A sentences aligned with research D5 and S-R16.

### Round 3 — ruling requested (scoped edit; ruled as S-R34, as recommended)

- **S-R34 (spec D-22; the absent CompID beyond S-R33's text).** Recommend: FR-026 on every session, whatever
  `check_comp_id`, in Active and LogonReceived, for every MsgType, 35=5 included (not processed); absence read from two
  presence bits on the header scan. Reason: the loader puts the header's required 49 and 56 in every message's required
  list (data-model E-16), so a validating session's gate already answers 1 in all of those cases but 35=5, and S-R33
  asks the two session kinds to answer alike; for 35=5, C++'s `FieldNotFound` catch answers 1 too. Its cost: a peer Logout without a CompID is no
  longer processed. In sequence it draws Reject 1 and the session stays up, where today (`check_comp_id` off) it ends
  the session; during 105's or 107's wait it no longer ends the wait, which runs to its bound (contract C-9a pair A at
  steps 8 and 12). Alternative: FR-026 in Active with `check_comp_id` on only, the Logout kept on FR-011. It keeps those
  Logouts ending the session, but leaves a default session answering differently from a validating one.

### Round 4 (targeted, loop instance 2)

- Round 4 applied 2026-12-01: Codex P1=0 P2=1 P3=1; Opus post-judging P1=0 P2=1 P3=4; rewrite addresses root causes 1, 2, 3. Reviews: research/reviews/codex_108-inbound-refusal-reasons_gate_a_4_review.md, research/reviews/opus_108-inbound-refusal-reasons_gate_a_4_adversarial_review.md (parent repository).
  - Root causes, as the Opus review numbers them:
    1. The grid had one row per E-1 leaf, and a leaf with several outcomes kept only one. Fixed: data-model E-1's recipe now splits a leaf into one leaf per outcome, naming the selectors and the three classes that do not split. Its known positive is a split (10b1m, 10m2). C-9a's recipe step 2 has one row per outcome.
    2. Step 5c was crossed with later steps but not read against earlier ones. Fixed: cell 5c × 5a is `O:4`, and the empty-value-first departure is recorded. Step 3a's precedence over FR-026 is stated.
    3. Record state and B&L lagged S-R34.
  - The split was re-run over every sub-arm the Active arm awaits, not only the review's list. Besides the review's rows (10b1m, 10fm with validation on and off, 16am, 10m2, 10fn), it found more pre-emptions with no pair:
    - stage 1's Arm D with an empty field (E6a: today Reject 10 and the end, after it Reject 4 and the session up);
    - Arm C's absent or unparseable 122 with an empty field (E6 instances);
    - a 35=3 PossDup frame with a stale 52 at Arm C or D (R3 instances);
    - the knob-off Reset-mode SequenceReset and GapFill (KS, KG; KG's NextNumIn moves from consumed to kept);
    - the knob-off 35=3 with no Application (RKn);
    - the `earlier` TestReqID (instances in E5a, E9a and K1; O:4 at 16ae);
    - the too-high Logout acknowledged at once (an S2 instance);
    - the `mismatch` rows under dimension (b). `end_session_silently_` tests `ending_in_progress_()`, which is narrower than `own_logout_on_the_wire_()`, so while `close()`'s Logout is in flight with no wait armed from Active, today's mismatch ends the session at the frame. That is pair W3. W1's and W2's "today" readings are corrected for the same window: there the base ends the session silently, and it absorbs only with a wait armed from Active.
  - The Opus review widened Codex #1 to the in-sequence Heartbeat (16am) and to 10f with validation off. The widened set is applied.

| Finding | Where it is applied |
|---|---|
| Codex #1 / Opus P2 / root cause 1 | data-model E-1 (one leaf per outcome, classes (i) to (iii), known positive a split; rows 9a/9b, 10b1a/10b1e/10b1m, 10b2's not-split note, 10b3a/10b3b, 10c1/10c2, 10fn to 10fm, 10g, 10ha/10hb, 10k1/10k2, 10m1/10m2, 11a/11b, 16an to 16am); contract C-9a (recipe step 2, the grid's rows, pairs E5m, E6a, E9m, E9n, K1m, K1n, K2n, KS, KG, E12m, RKn, W3, instances in E5a, E6, E8b, E9a, K1, E12, R3, S2, W1, W2; the `mismatch` pairs' dimension (b) note; the leaf pins of 10b1m, 10fm, 16am); spec FR-022, the edge case "A frame an earlier check now refuses", B-108-1, Clarifications; quickstart C-2 known positive, M-28 |
| Codex #2 / Opus P3 / root cause 3 | spec Input and Decision basis (S-R1 to S-R34), D-22 "ruled as S-R34"; plan Input, "No NEEDS CLARIFICATION", Project Structure (`sender_comp_id_present`, `target_comp_id_present`), the round 3 heading; research inputs; data-model E-16; checklist Notes |
| N-1 / root cause 2 | contract C-9a cell 5c × 5a (`O:4 (35=3: O:18)`), C-4.5; spec D-22, the departures list; data-model E-16 |
| N-2 / root cause 2 | spec FR-026, the absent-CompID edge case, Clarifications; data-model E-6 (step 3a reads the received views), E-16; contract C-4.5, the two identity-wait cells (absent-56 instances) |
| N-3 / root cause 3 | spec B&L Amend (`B-105-2`, `B-107-1` under S-R34), B-108-1 (S-R34's cost) |

### Round 4 — disagreements

Where the Opus adversarial review disagrees with Codex, Codex's counter-proposal is not applied as written:
- **Codex #1, 10b2 and 10g answer-failure pairs (declined).** `answer_resend_request_`'s failure branch is a store or transport fault the test injects, not a property of the peer's frame. Steps 5a to 5c refuse before the answer is attempted, so the success and failure outcomes are pre-empted at the same point with the after-state E5b and E9b already assert. A separate cell would detect nothing those do not. Applied instead: E-1's class (ii) (a fault is not split) and one sentence in leaf 10b2 ("both outcomes are pre-empted alike"), which 10g cites.

### Round 4 — rulings requested

None. The per-outcome split follows the existing FR-022 (every pre-emption a pair with a RED-first cell and a B&L record) and needs no new design. Every new pair's after-state is the one step 5a, 5b or 6 (or, for W3, FR-025) already decides, in QuickFIX C++'s order (has-value before `verify`). Step 3a's precedence over FR-026 is a consequence of the order S-R26, S-R31 and S-R34 already fix. The empty-value-first answer for an absent CompID follows FR-012's order (D-17's class of departure).
### Round 5 (targeted, loop instance 2, rewrite 2)

- Round 5 applied 2026-12-01: Codex P1=0 P2=1 P3=1; Opus post-judging P1=0 P2=1 P3=1; rewrite addresses root causes 1, 2. Reviews: research/reviews/codex_108-inbound-refusal-reasons_gate_a_5_review.md, research/reviews/opus_108-inbound-refusal-reasons_gate_a_5_adversarial_review.md (parent repository).
  - Root causes, as the Opus review numbers them:
    1. Recipe step 5(b) still said the base "absorbed the frame at Guard (2) with NextNumIn kept". That is false while only `close()`'s phase-1 Logout holds the owner. Fixed in the generator, not by hand: step 5(b) now derives its windows from the writers of the Logout owner (the grep in the recipe, each hit classified by its enclosing function) and from the wait armed from Active. A table gives each window's predicates. The base's reading at a row follows from the predicate the row's leaf reads. Every W cell was regenerated from it as a row of `Refusal108.Precedence_OwnLogoutOnWire`. That gives W1 to W3 restated per window, and W4 to W14 new. Each row has a timing (i) instance, a timing (ii) instance where the branch consumes at the expected number, and a mutant per branch (M-41a to M-41c, M-42, M-43a to M-43c, M-44). `Identity_CloseLogoutInFlight_Absorbed` is RED-first, with an assertion made before the close's store is released, and its post-persist instance has teeth M-44. The spec's stale "today it is absorbed" sentence, FR-013, the identity edge case, C-4.3, data-model E-1 (10c's 52 leg) and B-108-1 follow.
    2. Record hygiene: the checklist's chronology.
  - **Refinement of the review's fix (not a disagreement).** The review groups "a wait armed from Active, or the give-up's write" as one absorbing window. That holds at the silent-ending and R-2 sites, which read `ending_in_progress_()`. It does not hold for a crossing Logout. Step 8 reads `armed`, and the give-up's write leaves the wait `writing`, so in that window a 35=5 reaches its leaf: row 12, the immediate acknowledgement and 107's validation-off receipt callers process it, and the validation-on receipt callers absorb. Step 5(b) therefore separates the give-up's write from the armed wait, and W9 and W10 carry give-up instances.
  - **The review's mutant shape, adjusted.** In the W3 rig, `close()` holds the owner before the frame arrives, so E-15's entry read already withholds the Reject. A mutant that deletes only the post-consume re-read would leave every such row GREEN. Each branch's mutant therefore has two arms:
    - its whole FR-025 test deleted, against the timing (i) rows;
    - only its post-consume re-read deleted, against a timing (ii) row, where `close()` is begun during the branch's own consume persist (as in `RejectNumberedBeforeLogout_CloseDuringStore`).

    Frames that consume nothing (34=0, or off NextNumIn) have timing (i) only.
  - **A design point the regeneration forced: D-23, ruled as S-R35 (below).** Without a rule, Guard (3)'s site would still call `send_ending_logout_` after withholding its Reject 10, and in `close()`'s window that records Disconnected at the frame.

| Finding | Where it is applied |
|---|---|
| Codex #1 / Opus P2 / root cause 1 | contract C-9a: recipe step 5(b) per window, the legend's `A`, the grid's W cells, pairs W1 to W14, the `mismatch` note, and a new "Dimension (b)'s witnesses" paragraph. Contract C-9: the identity cells split, with the close cell RED-first, and `OwnLogoutOnWire_NoReject` run in each window step 5(b) derives, with the stale-52 ending assertion. Contract C-3.7 and C-4.3. Quickstart M-11, M-23, M-41 to M-44. data-model E-1 (row 10c, and the note on the absorbing predicate), E-15 (D-23). Spec: the Gate A round 5 clarifications; FR-013, FR-025, the identity edge case, the "A frame an earlier check now refuses" tail and its round-5 bullet, B-108-1, D-23 |
| Codex #2 / Opus P3 / root cause 2 | checklist Notes (round 4's "is next" corrected; round 5 line) |

### Round 5 — disagreements

Where the Opus adversarial review disagrees with Codex, Codex's counter-proposal is not applied as written:
- **Codex #1: new E-1 leaves for the unusable-52 outcomes (declined).** E-1's leaves are the base's branches, and a grid cell asks what a frame drew on the base at a leaf (recipe step 3). On the base the 52 leg does not exist: the frame falls through to the leaf its number selects. The 52 leg is therefore column 10c's growth (recipe step 1), and its moves are pairs S1 to S5 and, under dimension (b), W10. Applied instead: E-1 row 10c names the 52 leg as column 10c's refusal (Opus's P3 folded into Codex #1), and W10 covers the unusable-52 PossDup Logout in the windows where the base processes it, without adding leaves. 10e2 is not a W10 row: its move under (b) is S4's alone (the `fromAdmin`).

Noted against the Opus review, from source: its list for column 10c names 10b3b. `on_inbound_active_` routes a frame above NextNumIn with no resend outstanding to the too-high branch (`slow.k = too_high`) before stage 1 runs, so 10b3b precedes step 10c, and the grid's `·` stands. W10 covers 12, 10hb and 10i; pair A (5c) does reach 10b3b, and W9 carries it.

### Round 5 — ruling requested (ruled as S-R35, as recommended)

- **S-R35 (spec D-23): Guard (3)'s site calls no ending while fixpp's own Logout is on the wire.** Once `own_logout_on_the_wire_()` holds at Guard (3)'s site, the site writes no Reject 10 (FR-025), calls no `send_ending_logout_`, and the frame is consumed (FR-001's rule). The ending of fixpp's own Logout governs. **Ruled as S-R35, accepted as recommended.**
  - S-R18 already keys absorption on fixpp's own Logout being on the wire.
  - FIX 4.4 Vol. 2 p. 25 has the logout initiator send nothing more.
  - QuickFIX C++'s `doBadTime` writes a Reject and a Logout and does not disconnect at the frame, so not ending at the frame matches its observable ending.
  - The alternative, which keeps the call, ends the session at the frame during `close()`'s phase 1 but absorbs the same frame under a wait armed from Active. That splits one rule by an internal flag.

  Scope: 108's Guard (3) site only. The CONFORMS rows' R-2 endings keep `ending_in_progress_()` (FR-022, D-15). Peer-visible only during fixpp's own Logout, and disclosed in B-108-1.

- 2026-12-01: Gate A CONVERGED at loop 2 round 3 (Codex P1=0 P2=0 P3=1; Opus P1=0 P2=0 P3=5); P3s applied; owner-delegated sign-off.
