# Implementation Plan: Inbound refusal reasons — every Active-state refusal answers with the reason FIX names, and an inbound Reject reaches the application

**Branch**: `108-inbound-refusal-reasons` | **Date**: 2026-12-01 | **Spec**: [spec.md](spec.md)

**Input**: the feature specification `specs/108-inbound-refusal-reasons/spec.md` with its Clarifications (three
sessions of 2026-12-01: the owner's answers, rulings S-R1 to S-R9, and the spec-phase rulings S-R10 to S-R13 with this
spec's own defaults). **Base**: `origin/main` `43b56978` (107 merged), where the source was read. Decisions D1–D18 and
the findings F-1–F-13 are in [research.md](research.md), the entities and their order in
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
   direct build; the public builders are unchanged.
2. **No implicit 3 (D3, S-R2).** The reasonless `emit_session_reject_` overload goes; `inbound_reject_best_effort_leaf_`
   takes a reason; the map's default is 99.
3. **The veto's reason (D2, D4, S-R1).** A `fromAdmin` veto's `core::error` is mapped by
   `wire_error_to_session_reject_reason`; no RefTagID; the reason travels with 107's mark to its claim.
4. **Value checks (D5, D6; S-R6, S-R11; D-7, D-8).** The validator tests each field for has-value (4), format (6),
   enumeration (5), then membership; Boolean gains a syntax check. A session without a validator answers an empty
   value with 4, detected by the header scan (`scan_frame_header` records the first empty field), the only walk that
   runs before every guard: a parse-path change with a paired bench.
5. **Order and identity (D7, D8; S-R8).** BeginString moves ahead of the validate gate; CompID behind SendingTime. A
   BeginString mismatch draws a Logout naming it, an unconditional NextNumIn + 1, the ending wait; a CompID mismatch
   Reject 9 with 371, then a Logout. Both are 107 endings.
6. **The inbound Reject and the GapFill reach `fromAdmin` (D9; S-R3, S-R4).** A Reject is validated and
   SendingTime/CompID-checked, delivered once, logged; a veto draws a Reject of the Reject. A GapFill's veto leaves
   NewSeqNo unapplied.
7. **Unsupported MsgType (D10).** 11 when undefined, BusinessMessageReject 380=3 when defined (FIX.4.2 and above).
8. **PossDup stage 1 (D11; #684).** 122 unparseable → 6; 52 unusable with a parseable 122 → 1 / 4 / 6 by its state.
9. **SessionStatus(1409) (D12; S-R5).** An off-by-default FIXT.1.1 option (C++ and TOML) puts 1409=9 on every too-low
   Logout; `FIXT11.xml` gains 1409 values 9 and 10.
10. **#745 (D13).** `Session::open()` refuses a null effective clock with `clock_not_set`.
11. **#727 (D14; S-R9).** The RED cell runs first; reproduced → the acceptor hydrates before its validate-first
    Reject; refuted → closed with the cell.
12. **Surfaces (D15).** C-ABI 1.20, BREAKING, behaviour only (no symbol, no `fixpp_error_t`); Python unchanged in
    surface; W2 takes the next minor.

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

**Performance Goals**: no regression beyond §VIII.2's +5 % on `scan_frame_header_bench` and `on_inbound_frame_bench`
(paired, local; D6). The new per-message work: one comparison per field in the header scan, one branch per frame on
a non-validating session, and the inbound Reject's `fromAdmin` and record.

**Constraints**:
- Allocation: the inbound Reject's and GapFill's `fromAdmin` are per-message and peer-driven; they use the parse
  buffer (F-13), witnessed by a new Release window (D16). The refusal arms are ungated Rejects and endings (544 R-6,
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
silent is an informed default in the spec's Assumptions (D-1 to D-12) or a research decision here.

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
| VI §4, §5 | coverage index before rows land; Normative References | the spec carries Normative References; any new OFFICIAL row gets its coverage-index entry first |
| VII §3, §4 | TDD; no code without a test | every IN row has a RED-first cell on `43b56978` (contract C-9); re-pinned cells edited before the code |
| VII §5 | conformance corpus | TC 2(i), 2(k), 7, 14d–14f witnessed; the corpus runs as for any PR |
| VII §7 | fuzzing for parser-touching code | `scan_frame_header` and the validator are parser-touching: `fuzz_session_recovery_admin_parse`'s corpus gains empty-value frames and an invariant on the new member (D6); the validator's fuzz harness (`tests/fuzz/fuzz_wire_validator.cpp`) gains empty and malformed values |
| VII §8 | grouped tests, ctest labels | the new session cells are a 105-shape bucket selected by `-L 108`; the validator file joins an existing grouped binary |
| VIII §2, §3 | +5 %; a benchmark with a perf change | the scan change is on the per-frame path: paired A-B-A-B of `scan_frame_header_bench` and `on_inbound_frame_bench` in the PR (D6, quickstart §6); both stay `no` in `bench/ci-suite.txt`, so CI does not time them and the local run is the evidence |
| VIII §5, XV §1 | zero allocation between parse and `fromApp`; the per-message zero | the per-message additions are allocation-free (a comparison, a member, a branch); the inbound Reject's `fromAdmin` and record use the parse buffer and the logger's bounded inline argument, witnessed by a new Release window (D16); refusal arms fall under 544 R-6/R-7 with no zero claimed |
| IX §1 | diff coverage 95/85, no uncovered error path | each new branch has a cell (C-9); the build-failure exits of the identity Logout and the shaped Text are cells or assessed in the verify record |
| IX §2 | ASan, UBSan, TSan | targeted runs (quickstart §5) |
| IX §4 | clang-tidy, format, cppcheck, IWYU | as for any PR |
| X §1, §4, §7 | versioned C contract; append-only codes; BREAKING declared | no symbol, signature or code; C-ABI 1.20 BREAKING (behaviour only): `version.h` entry, observers' clauses, freeze manifest, every in-repository consumer re-run (D15) |
| XI §1–§5 | coroutines, cancellation, strand | the new sub-arm and dispatches are strand-confined inline awaits; no mutex; the identity wait is 105's |
| XII | TLS | not touched |
| XIII §2 | async logging | the inbound Reject's record is an `FIXPP_SLOG` through the async logger, format string registered, bounded inline Text (D-9) |
| XIV §2 | pluggable interfaces | `Application::fromAdmin` already covers MsgType 3 and 4; no interface change |
| XV §9, §15 | no `std::mutex` in coroutines; no application-message drop | none added; a frame refused for an empty value is Rejected (answered and consumed), not dropped |
| XVI §6 | orchestrator does not implement | docs only |
| XVII §2, §8 | Gate B; `/speckit-verify` after `/implement` | planned |
| XVIII | roadmap | inside v1.0 scope (session layer, FIX 4.0–FIXT.1.1) |
| XIX §5 | API pages regenerate | public headers change: `SessionConfig` (one member), `build_logout` (a defaulted parameter), `Session`'s private members; the tree tracks no Doxygen configuration (`git ls-files` lists none), so nothing regenerates; the C docs change in `version.h` and `session.h` |
| XX | amendments | none |

No violation. Complexity Tracking records the structural additions.

## Project Structure

### Documentation (this feature)

```text
specs/108-inbound-refusal-reasons/
├── spec.md
├── plan.md              # this file
├── research.md          # F-1–F-13, the C++ Reject rule, D1–D18, supersession, risks
├── data-model.md        # E-1–E-13
├── quickstart.md        # censuses, RED runs, mutants, scope, benches, close-out
├── contracts/
│   └── inbound-refusal-reasons-108.md   # C-1–C-9 (C-9: the class table with its cells)
├── checklists/requirements.md
└── tasks.md             # /speckit-tasks output
```

### Source Code (repository root)

```text
src/session/scan_frame_header.hpp      # FrameHeader::first_empty_tag and its setting (E-3; D6)
src/session/session.cpp                # E-1's order; the identity sub-arm (E-6); the Reject branch and its record (E-7); from_admin_failed_ with the reason (E-5); unsupported_ (E-9); gap_fill_ (E-7); poss_dup_ (E-8); sequence_reset_'s veto; the claim sites (E-5); build_inbound_reject_ and the shaping step (E-2); build_inbound_business_reject_; apply_inbound_sequence_reset; open() (E-11); the too-low Logout writers (E-10); on_inbound_not_connected_ (#727, conditional)
include/fixpp/session/session.hpp      # the sub-arm's declaration; the reason parameters; the mark's and owed record's reason (E-5); the removed overload
include/fixpp/session/session_config.hpp   # the 1409 option (E-10)
include/fixpp/session/admin_messages.hpp   # build_logout's defaulted SessionStatus parameter
src/session/admin_messages.cpp         # build_logout writes 1409 when asked
include/fixpp/wire/validator.hpp       # check_fields' order; has-value; check_field_type's format slot and Boolean; validate_field (E-4)
include/fixpp/wire/reject_reason_map.hpp   # 4 and 6 arms; default 99; header comment corrected
include/fixpp/wire/errors.hpp          # a helper for the new slot, if the validator uses the helpers
include/fixpp/dict/table_view.hpp      # enum_valid's Floor 2, only if D5's read requires
include/fixpp/core/error.hpp           # wire_field_value_empty, its name in the switch
src/capi/error.cpp                     # wire_field_value_empty → FIXPP_ERR_WIRE_CONFORMANCE
src/config/scalar_mappers.cpp          # the TOML key
src/config/toml_config_loader.cpp      # the known-key list
src/log/format_registry.cpp            # the inbound Reject record's format string
dictionaries/FIXT11.xml                # 1409 values 9 and 10
(generated code and codegen goldens)   # regenerated, re-derived by git status after regeneration (research D12)
include/fix/c_api/version.h            # the 1.20 entry; FIXPP_C_ABI_VERSION_MINOR
include/fix/c_api/session.h            # the observers' 1.20 clauses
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
tests/config/test_quickfix_parity_table.cpp          # the 1409 key's parity row
(every cell quickstart §1's recipes find)            # re-pinned before the code
bench/session/                         # no change; the paired run uses the existing benches
spec/behaviors-and-limitations.md      # the B&L delta below (live file only)
spec/behaviors-and-limitations-closed.md   # L-075-1 and L-509-1 move here when closed
spec/feature-catalogue.md, spec/coverage-index.md    # TC-005, TC-010, 2(i), 2(k)
brain/components/*.md                  # below
```

**Structure Decision**: one new private sub-arm in `Session` (the identity refusal), one shaping step for every
session Reject, one member on the internal `FrameHeader`; every other change edits an existing arm in place. The
validator stays one walk with a different per-field order.

## Merge order and the W2 overlap (research D17)

108 merges first. **Verdict: no textual conflict expected.** The two lanes share `include/fixpp/wire/validator.hpp`
(108: `check_fields`, `check_field_type`, `validate_field`; W2: `consume_group`, `validate_group_level`) and,
conditionally on both sides, `include/fixpp/dict/table_view.hpp` (108: `enum_valid`; W2: group accessors). 108 does
not touch `src/wire/offset_table.cpp`, `include/fixpp/wire/parser.hpp` or the dictionary loaders; W2 does not touch
`scan_frame_header.hpp` or `session.cpp`'s arms. **W2 must rebase over**: 108's validator hunks; the reason map's new
arms (W2's §5.4 item 4 reads the map); `version.h`'s 1.20 entry, the observers' clauses and the freeze manifest (W2
takes 1.21); and the behaviour change that a group member with an empty or malformed value draws 4 or 6, so W2's
cells pinning a reason on a group member are re-run after the merge (W2 note §11 item 3). If W2 merges first, 108
rebases instead and takes 1.21.

## C ABI, Python and configuration (research D15, D12)

- **C-ABI 1.20, BREAKING, behaviour only** (107 R4's precedent and §X.7): a C session (non-validating by default)
  stops delivering a frame with an empty value; an identity mismatch now writes a Logout and waits; a validating C
  session's reasons move. No symbol, signature, type, constant or `fixpp_error_t` changes: the new `core::error`
  slot maps to `FIXPP_ERR_WIRE_CONFORMANCE`, and the validator's format result reuses an existing slot that no C
  function returns. Observers with a 1.20 clause: `fixpp_session_is_established`, `fixpp_session_close`,
  `fixpp_session_send`, `fixpp_session_register_callback`, `fixpp_session_register_send_callback`.
- **The veto rows (S-R1)**: no C or Python route (`CapiApplication` has no `fromAdmin`).
- **Python**: no surface change; the suite re-runs (§X.7's in-repository consumers).
- **The 1409 option**: C++ `SessionConfig` and TOML; no C setter, no Python (1.19's `write_timeout_ms` precedent);
  disclosed in the 1.20 entry and B&L.
- **#745**: no C reach (`fixpp_engine_start` already refuses a null clock, B-050-1).

## B&L and brain

Edit the **live** `spec/behaviors-and-limitations.md` only (resolved rows move to the closed file). Every id below
was found in the live file at `43b56978`; tasks re-grep each before editing.
- **Close**: `L-075-1` (no reason 4), `L-509-1` (the PossDup 52 fall-through).
- **Amend**: `B-075-4` (closed for FR-002's types; its `54=` example conditioned on QuickFIX's
  `ValidateFieldsHaveValues`), `B-041-1` (35=5 only), `B-103-5` (an empty `7=` → 4 on every session, FR-001 or FR-004; a non-numeric `7=X` → 6 on a validating session, still answered as 7=1 without one),
  `B-028-1` (a) and `L-028-2` (identity answered), `B-105-1` (the identity Logout's wait), `B-105-2` (the identity
  Logout's wait and W-8 absorption), `B-107-1` (the identity class: answered, still no `fromAdmin` and no reset; the
  departures row for a wrong-BeginString Logout), `B-104-1` (re-read; its identity exception keeps its no-reset
  text), 107's U-13 row, `B-009-3` / `L-038-1` (row 12's 6 against Guard (3)'s 10), `B-041-2` (`Session::open()` too),
  `B-104-6` (the 1409 option), `B-101-4` (the shape follows the session dictionary), `L-497-1` only if D16's window
  shows a residual (else unchanged).
- **New, a 108 section**: B-108-1 (the class: every Active refusal's reason, the shape rule, the order); B-108-2 (the
  inbound Reject: `fromAdmin`, the record, the veto); B-108-3 (the 1409 option and its surfaces); B-108-4 (C-ABI
  1.20); the departures table — 371 on the CompID Reject; a wrong-BeginString Logout not processed; FIXT11's 1409 values
  and the option; the 35=5 exemptions (F-5); row 12's 6 against Guard (3)'s 10; the faulting Length/Data empty value
  (092's 5); no format check without a validator; the unconditional BeginString advance; `fromApp` vetoes as BMR 380=0;
  a Logout with an empty field not Rejected; 99 on FIX.4.3 in Text (D-10); a veto Reject with no 371; the per-field
  order (D-8); a vetoed GapFill consumes its number (C++ does not).
- **I-5** amended by data-model E-12 (005 not edited).
- **Catalogue**: TC-005, TC-010, the 2(i) and 2(k) rows; `spec/coverage-index.md`.
- **Brain** (each read before editing; `brain/components/<component>.md` lists every document claiming the component):
  `brain/components/session.md` (a 108 section: the class, the shape rule, the identity endings, the rejected
  alternatives of D1, D6, D8), `brain/components/inbound-message-path.md` (the guard order and the scan's empty-value
  record), `brain/components/wire.md` (the validator's per-field order and the format slot), `brain/components/errors.md`
  (the new slot under its rules 2 and 4), `brain/components/c-api.md` (a C-ABI 1.20 section),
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
- **The empty MsgType edge case** (spec): an empty 35 is not garbled today (F-15); spec D-13 makes it garbled in
  Active, as the edge case and SL §4.5.2 intended. A validating session's answer changes from 11 to disregarded.
- **FIXT's Reject table** (F-14): the session dictionary may be an application dictionary with no Reject; D1 judges by
  the transport route's table instead.
- **Row 24's no-Application leg** would keep 3 (forbidden by FR-006) or become a BMR under FR-007 (35=A is not an
  application MsgType); spec D-12 names 99.
- **Corrections recorded by S-R13's session**: `Engine::start()`, not `Engine::open`; `Session::open`'s comment.

## Complexity Tracking

| Addition | Why needed | Simpler alternative rejected because |
|---|---|---|
| A shaping step for every session Reject, judged against the table that validates MsgType 3 | S-R10 and SC-010: a validating peer on the same BeginString must accept fixpp's Reject | a static per-BeginString table reproduces C++'s FIX.4.3 99 exposure and ignores custom dictionaries (D1) |
| A member on the header scan | FR-004 must answer before every guard (FR-012); the scan is the only walk that runs there | a second walk doubles the per-frame cost on the default path; the parse or the framer run later or belong to every consumer (D6) |
| A new identity sub-arm | the identity answers need Reject, advance, Logout and wait, in 107's ending sense | inlining it into `on_inbound_active_` grows the per-message frame, the trade 544 §2.2 split on purpose |
| A reason on 107's mark and owed record | the owed Reject is written long after the veto (107 R27) | re-deriving the reason at the claim has no source: the veto's error is gone by then |
