---
description: "Task list for 108-inbound-refusal-reasons"
---

# Tasks: Inbound refusal reasons — every Active-state refusal answers with the reason FIX names, and an inbound Reject reaches the application

**Input**: the Gate-A-converged bundle `specs/108-inbound-refusal-reasons/` (head `0e569f6d`, "Gate A converged (loop 2
round 3)"): spec.md (US1 to US7, FR-001 to FR-026, SC-001 to SC-010, the class table, defaults D-1 to D-23, Out of scope
follow-ups F-1 to F-10), plan.md (Summary, Constitution Check, Project Structure, "B&L and brain", "## Gate A"), research.md (research findings F-1 to
F-18, D1 to D19, Supersession, Risks R1 to R7), data-model.md (E-1 to E-16), contracts/inbound-refusal-reasons-108.md
(C-1 to C-8, C-9's class table with its cells and kinds, C-9a's precedence grid and pair table) and quickstart.md
(§1 censuses, §2 RED on the base, §3 cells by step, §4 mutants M-1 to M-56, §5 scope, §6 benches, §7 close-out).
Binding rulings: PARENT `research/G19-fix-fpml-iso20022/decisions/speckit/108-inbound-refusal-reasons-owner-rulings.md`,
S-R1 to S-R44, under the owner's end-to-end delegation of 2026-12-01 (S-R36: `/tasks`'s proposed cells; S-R37: the
`/speckit-analyze` remediation, which split Phases 4, 5, 8 and 12 into sub-phases and kept every task ID, adding
suffixed IDs; S-R38: Phases 4 and 5 split cells-then-code; S-R39 to S-R43: the checklist audit; S-R44: the third
`/speckit-analyze`'s fixes). **Base**: `43b56978` (107 merged), where the bundle
was read.

**Tests are mandatory (TDD, Article VII §3, §4).** Inside every story phase the order is: RED cells (written first,
read on the base), then the re-pins of existing cells that assert an IN row's old answer (committed before the code that
moves them), then the implementation, then the GREEN reading. Every class-table IN row and every C-9a pair whose answer
moves gets its RED-first cell task before its implementation task, in the same phase. Phases 4 and 5 are split
cells-then-code (S-R38): Phases 4a and 5a hold the RED-first cells, the re-pins and their RED readings, committed RED;
Phases 4b and 5b hold the code and the GREEN readings. Mutants run in Phase 17 and
Phase 18, one task per mutant, against the head where every story is GREEN.

## Format: `[ID] [P?] [Story] Description`

`[P]` marks a task that touches a different file from every other open task of its phase and depends on no incomplete
task; appending your own section of the evidence file does not count as a shared file. `[US1]` to `[US7]` are spec.md's
user stories and appear in story phases only:
- **US1** (P1) the peer reads the reason FIX names: Phases 3, 4a, 4b, 5a and 5b;
- **US2** (P1) the inbound Reject reaches the application: Phase 6;
- **US3** (P1) the wrong identity is answered: Phases 8a, 8b, 9 and 10;
- **US4** (P2) recovery and PossDup frames get the same scrutiny: Phases 7 and 11;
- **US5** (P3) SessionStatus(1409): Phase 14;
- **US6** (P3) no Session without a clock: Phase 15;
- **US7** (P3) #727: Phase 13 (its RED reading is in Phase 1).

Phases 12a to 12d (FR-025's windows) label each task with the story of the site it reads at. Paths are relative to the library
root (`$T`) unless marked PARENT (`/home/catalin/Work/Programming/Antreprenoriat/`). A task marked **(orchestrator)** is
run or requested by the orchestrator; every other task belongs to the implementer (Article XVI §6). The implementer does
not edit the bundle; a bundle defect found during a task goes to the orchestrator.

**Cell kinds** (contract C-9): **RED-first** fails on the base for its row's reason, is GREEN at the head, and RED again
under its mutant; **pin** passes on the base and at the head with its assertions unmodified (FR-022); **control** passes
on the base and its teeth are its named mutant. Each cell task below carries its kind and the base reading the contract
gives it. A cell expected RED that reads GREEN on the base stops its task and goes to the orchestrator (it is redesigned,
never kept). Names the contract does not fix are marked *(proposed)*.

**The observables.** Every Reject-asserting cell states, per sub-case, the values it asserts for: the frame written
(Reject, BusinessMessageReject, Logout, nothing) with its 45, 371, 372, 373, 58 (or 380); NextNumIn after the frame and
its persisted value; the callbacks reached (`fromAdmin`, `fromApp` counts); whether the session ends and how (at the
frame, after the wait's bound, at once). Contract C-9's and C-9a's cells name the values; a value neither the contract
nor the task states is a defect of this file, reported to the orchestrator before the RED reading, never filled at write
time.

## Execution rules (apply to every task)

**Trees**
- `$T` is the main checkout PARENT`research/G19-fix-fpml-iso20022/library`, on branch `108-inbound-refusal-reasons`.
- Three detached worktrees on `/mnt/wsl/fixppbuild`:
  - `$B` = `/mnt/wsl/fixppbuild/fixpp-108-base`, at `git -C $T merge-base HEAD origin/main`: RED readings only.
  - `$M` = `/mnt/wsl/fixppbuild/fixpp-108-mutants`: mutants, census scratch edits and seeded known positives only.
  - `$V` = `/mnt/wsl/fixppbuild/fixpp-108-verify`, at the head: the one full ctest only (created by the full-ctest task).
- Never `git checkout` or `git switch` in `$T`. Never `git stash` (shared with `fixpp-parallel`, where W2 runs), never
  `--amend`, never `git commit -a`. Stage named paths only.
- `fixpp-parallel` and the MSVC sandbox are never `$B`, `$M` or `$V`.

**The base**
- "RED on the base" means a reading taken on `$B`, whose `src/`, `include/`, `tests/` and `dictionaries/` must equal
  `43b56978`: `git diff --stat 43b56978 "$(git -C $T merge-base HEAD origin/main)" -- src include tests dictionaries`
  prints nothing.
- A peer PR merged to `origin/main` mid-feature (W2, or any other): the orchestrator merges `origin/main` into the branch
  at once, `$B` is re-created at the new merge-base and the recipe re-run; a non-empty output stops the current phase.
  If W2 merged first, 108 rebases over it and takes C-ABI 1.21 (plan "Merge order", research R6).

**Builds**
- One build or ctest process at a time on the machine, under `flock /tmp/fixpp-build.lock`. W2 builds in
  `fixpp-parallel` at the same time; the WSL load cap is the total of the two: `-j5` for a build, `-j3` for ctest.
- A long build runs detached (`setsid nohup … ; touch <marker>.done`) with one background waiter on the marker. Never a
  foreground poll, never `pgrep -f`.
- `$B`, `$M`, `$V` and every sanitizer, release and coverage tree live on `/mnt/wsl/fixppbuild`, with
  `export CCACHE_DIR=/mnt/wsl/fixppbuild/ccache`. `$T`'s `build/linux-clang-debug` is built incrementally only.
- Read PARENT `/mnt/c/temp/fixpp/.sandbox-lock` before the full ctest and before any MSVC run.

**Test scope** (owner, as for 106 and 107; binding)
- Targeted runs only: `ctest -L 108 --no-tests=error`, the binaries of quickstart §3, the binaries every census of
  Phase 1 names, and every binary whose test sources the branch touches (`git diff --name-only "$(git merge-base HEAD
  origin/main)" HEAD -- tests` mapped to each file's CMake target). The set is recorded by the targeted-set task of
  Phase 1 and extended by each phase that touches a new binary.
- A re-pinned cell in an existing binary is never selected by `-L 108`: its task names the binary and the
  `--gtest_filter='*<Suite>.<Cell>*'`.
- Sanitizer lanes run the same targeted set (quickstart §5). Never `-L session`, never a full suite.
- Exactly **one** full `ctest`, on `linux-clang-debug` in `$V`, the last test run before the labelled push. After a small
  late fix, only the touched cells re-run.

**RED on the base**
- Commit the cells in `$T` (commit `C<n>`) and overlay them on `$B` with `git -C "$B" restore --source=C<n> -- <every test
  file the task names> tests/session/CMakeLists.txt tests/wire/CMakeLists.txt <any lifted test header>`. A cell that needs
  a symbol 108 adds cannot be read on `$B`: its RED reading is the base behaviour observed through an existing seam, or
  the cell is split into a base-observable half; a cell that can do neither goes to the orchestrator.
- Reconfigure; a reading counts only after the reconfigure returned 0. Build the named targets only.
- A cell must fail by an assertion, for the reason its task states. A compile failure, abort, crash, hang or ctest timeout
  is not RED. Every reading records the lane, binary, cell, kind, the failing assertion, the test count and the skip
  count; a count of 0 fails the step.

**Clocks and timing**
- Until Phase 15 lands (#745), Guard (3)'s clock condition is in the code: every new cell gives its session a clock
  (`clock_override` or the Engine's), so Guard (3) runs.
- Waits, bounds and deadlines are driven by the rigs' mock clocks. A cell that cannot use one derives its budget from the
  competing timeout (`logout_disconnect_timeout_ms` for the ending wait) and adds the spurious-hit arm (Phase 18).

**Mutant protocol** (quickstart §4; Phases 17 and 18)
1. Take `$M` at commit `Hm` (the head recorded by Phase 17's first task) with a clean status.
2. Apply only the named edit to the `$M` file the task names (a `src/` or `include/` file; for M-49, `dictionaries/FIXT11.xml`
   and the code regenerated from it).
3. Reconfigure (rc 0) and build; `strings`-check a literal the mutant changed, or a rebuilt timestamp, so the binary is
   known fresh.
4. Run the named cells (each in its binary with its `--gtest_filter`) plus `ctest -L 108` unfiltered.
5. Record RED per cell; a cell that stays GREEN under its mutant is reported vacuous, not counted, and goes to the
   orchestrator.
6. Revert with `git -C "$M" restore . && git -C "$M" clean -fd`.

**Comments**
- A comment may record a procedure, never a result: no counts, offsets or pasted output. Cite symbols, never line numbers.
- Every comment that supersedes a recorded decision names the new one, as "108 (B65/B106) D<n> supersedes <feature>
  <decision>: …" (research "Supersession"). Check added comments with PARENT `.claude/scripts/check-comment-claims.py
  --root <tree> --base origin/main` at the end of every code phase.

**Evidence**
- Census outputs, RED readings, mutant tables, bench and lane runs go to
  `.specify/decisions/108-inbound-refusal-reasons-evidence.md` (a symlink into PARENT's tracked
  `research/G19-fix-fpml-iso20022/decisions/speckit/`), never into a code comment.

**CodeGraph**
- `projectPath` = `$T` only, never `$B` or `$M`. Run `codegraph sync` in `$T` after every code-changing phase. No CLI
  lookup subcommands.

**Census recipes**
- A `git grep` pattern with `\(`, `\b` or `\x01` is run from a script file (an RTK or shell rewrite of the escape makes
  the command error, and an error is not "no hits"). Every census first shows its known positive; a census that does not
  find it is broken and its zero proves nothing.

---

## Phase 0: Pre-implementation gates (orchestrator; docs only; blocks Phase 1)

- [X] T001 **(orchestrator)** Gate A on the bundle (Article XVII §1; Appendix A triggers: session FSM, wire format /
  parser, error semantics, codegen layout, ABI surface). **Converged 2026-12-01 at loop 2 round 3** (Codex P1=0 P2=0
  P3=1; Opus P1=0 P2=0 P3=5; P3s applied), recorded in `.specify/decisions/108-inbound-refusal-reasons-gatea.md` and
  plan.md "## Gate A". A later bundle change re-runs T002 and re-reads every task citing the changed clause.
- [X] T002 **(orchestrator)** `/speckit-analyze` (agent `spec-analyzer`) over spec.md, plan.md and this tasks.md
  (Article XVI §4; plan Constitution Check "`/analyze` owed after `/tasks`"). Triage every CRITICAL and HIGH finding and
  remediate it in the bundle or this file; record the report in the evidence file. First run on `5acc03c1` (PARENT
  `research/G19-fix-fpml-iso20022/research/reviews/analyze_108-inbound-refusal-reasons.md`), remediated per S-R37.
- [X] T003 **(orchestrator)** `/speckit-checklist-audit` (`.specify/pipeline.md` step 9; blocks implementation)
  over `specs/108-inbound-refusal-reasons/checklists/`. A SPEC-FIXED item re-runs T002.
- [X] T004 **(orchestrator)** Record the user's `/plan` sign-off, the fourth control of the Constitution Check
  (Appendix A, X §6, XI §7, XII §9): satisfied by the owner's end-to-end delegation of 2026-12-01 ("Both end-to-end"),
  recorded in PARENT `research/G19-fix-fpml-iso20022/decisions/speckit/108-inbound-refusal-reasons-owner-rulings.md`.
  Record its date, its words, the bundle head after T002 and the pointer in the evidence file. **No task of
  Phase 1 onward starts before T002 and T003 are recorded.**

---

## Phase 1: Setup and censuses (no production code; quickstart §1, §2.1)

**Purpose**: the trees, the evidence file, the test registration, the #727 reading, and every census the later phases
assert over. Each census first shows its known positive. **Blocks every later phase.**

- [X] T005 Check that `git -C $T rev-parse --abbrev-ref HEAD` is `108-inbound-refusal-reasons` and that the
  branch's commits since `43b56978` touch only `specs/108-inbound-refusal-reasons/` (and `.specify/feature.json`). Run
  the base-equivalence recipe and record its output. Then `df -h /mnt/wsl/fixppbuild`; create `$B` and `$M` with
  `git worktree add --detach`; run `codegraph sync` in `$T` and confirm `codegraph status --json` names `$T` with a
  nonzero `fileCount`.
- [X] T006 Create `.specify/decisions/108-inbound-refusal-reasons-evidence.md` with a section for each census of
  this phase, each phase's RED and GREEN readings, the mutant table, the bench and allocation readings, and each lane run
  of Phases 19 and 20.
- [X] T007 [P] `tests/session/CMakeLists.txt`: register ctest `session_108_tests` (labels `session;108`) through
  `add_session_105_bucket`, over `tests/session/test_108_inbound_refusal_reasons.cpp` (a compiling stub), with
  `target_link_libraries(session_108_tests PRIVATE fixpp::config_toml)` (the TOML cell of Phase 14) and MSVC's
  `/bigobj` as `session_107_tests` has. Find every list a new entry or label must join:
  `git grep -nE 'session_107_tests|add_session_105_bucket' -- ci tools .github tests` (known positive: the 107 entries).
  Confirm `ctest -L 108 --no-tests=error` selects it.
- [X] T008 [P] `tests/wire/CMakeLists.txt`: add `tests/wire/test_108_validator_value_checks.cpp` (a compiling
  stub, suite `ValueChecks108`) to `wire_dict_tests` and append label `108` to that test
  (`set_property(TEST wire_dict_tests APPEND PROPERTY LABELS 108)`, as `wire_pure_tests` appends its labels), so
  `ctest -L 108` selects both binaries.
- [X] T009 [P] Census C-1, the Reject call sites (SC-005, FR-006): `git grep -nE
  'emit_session_reject_\(|inbound_reject_leaf_\(|inbound_reject_best_effort_leaf_\(|build_reject(_with_text)?\(|build_inbound_reject_\('
  -- src/session`. Known positive on the base: the two-argument `emit_session_reject_` calls and
  `inbound_reject_best_effort_leaf_`'s literal 3. Record each hit with the 373 it names (or "implicit").
- [X] T010 [P] Census C-2, the refusal arms, two passes (quickstart C-2): (1) the helper census
  (`emit_session_reject_|inbound_reject_leaf_|inbound_reject_best_effort_leaf_|inbound_business_reject_leaf_|end_session_silently_|send_ending_logout_`
  in `src/session/session.cpp`, each kept when reached from `on_inbound_active_`); (2) the control-flow audit over every
  `co_return` and `slow.k =` in `on_inbound_active_` and each `Session::on_inbound_active_*` sub-arm. Known positive:
  the 103 acknowledgement drain (class row 1b), which pass (1) cannot see. Map every arm to its class-table row; an arm
  not in the table goes to the orchestrator, not into scope.
- [X] T011 Data-model E-1's leaves, re-derived by its recipe (one leaf per outcome), and contract C-9a's grid
  regenerated from them by its recipe (steps 1 to 5, dimension (b) per window from
  `git grep -n 'logout_in_flight_ = true' -- src/session`). Known positives: the leaf splits 10b1a/10b1e/10b1m and
  10m1/10m2; the grid's pairs B2, W1, W3 and W10; the write inside `run_logout_phase1`. Record whether the regenerated
  grid equals the contract's; any cell that differs goes to the orchestrator before Phase 2.
  S-R45 (docs pass, re-read before ticking): E-1 now reads the helpers' branches (known positive: leaf 10hc), giving the
  leaves 9an, 9ar, 9ad, 10b2r, 10b3c, 10c1d, 10c1dr, 10gr, 10hc, 11ar and 16cr, and C-9a's grid was regenerated from them
  cell by cell (the moves are new instances of pairs E3, E5b, E9b, E10, E13, R3, S2 and W14, and pair A's cells). Re-run
  the derivation against the amended recipe; read on `$B` the helpers' leaf pins C-9a "Leaf pins" names; write the two
  new pins it names, `Refusal108.Leaf10b3c_TooHighLogoutMarkPending_ResendRequestNoMark` and
  `Refusal108.Leaf11ar_GapFillNewSeqNoBelow_Reject5` (**pin**: GREEN on the base).
- [X] T012 [P] Census C-3, the cells that pin an IN row's old answer, one sub-list per quickstart C-3 bullet,
  each with its known positive shown first:
  - rows 4, 4b (empty and format → 5; empty String accepted), with `tests/wire/conformance/w014_validate.csv`: known
    positives `ValidatorEnumDomain.EmptyValueStringAcceptsViaBypassedEnumCheck` and
    `ValidatorEnumDomain.EmptyValueCharRejectsViaTypeArmNotEnumArm` (renamed at H4a to `ValidatorEnumDomain.EmptyValueStringRejectedAsEmpty_Reason4` and `ValidatorEnumDomain.EmptyValueCharRejectedAsEmpty_Reason4`, S-R52; the old names hold on `$B`);
  - row 4b on ResendRequest (`7=\\x01`): known positive
    `ResendAnswerBeginSeqNo580.SevenEmptyOrNonNumeric_ValidatingRejects_OtherwiseAnsweredAsSevenOne` (renamed at H5a to `ResendAnswerBeginSeqNo580.SevenEmptyRejected_NonNumericValidatingRejects_OtherwiseAnsweredAsSevenOne`, S-R53; the old name holds on `$B`);
  - rows 5, 6 (silent identity ending): known positive `tests/capi/inbound_frame_dispositions_c7_witness_test.cpp`'s
    BeginString-mismatch comment;
  - rows 7, 18 (35=3 exempt; I-5): known positive `CapiC7Witness.Row6_InboundRejectTrafficKeepsTheSessionUp`;
  - rows 17, 19, 23, 25, 26 (373=3): known positive `tests/session/test_admin_emit_toadmin_coverage.cpp`'s 373=3
    discriminator;
  - row 10 (122 malformed → 1): known positive `AdminEmitToAdminCoverageTest.Reject_021RC1_Malformed122`;
  - row 12 (fall-through): known positive `PossDupValidationTest.AdminPossDup_OutOfRangeSendingTime_FallsThrough`;
  - row 21 (GapFill without `fromAdmin`): known positive `tests/session/unparseable_frame_disposition_test.cpp` ("GapFill
    fromAdmin (sequence check off)");
  - row 24's no-Application leg (3 → 99): known positive `FsmMatrixWitness.Active_InboundDupLogon_SessionReject_StaysActive`;
  - the shape on old BeginStrings (D1; establishment rows included): known positive
    `tests/session/conformance/tc_reject_test.cpp` (S-R47: false against source, its `make_cfg` uses
    `make_minimal_dictionary()`, which defines no MsgType 3; T025 re-keys this sub-list on the judging table);
  - an empty MsgType (`35=\\x01`): each hit read for an Active frame on a session without a validator that expected a
    dispatch;
  - the precedence pairs' later steps (C-9a pair table), one sub-list per frame shape (S-R45, re-derived from the base's
    answer; quickstart C-3):
    - an empty value, an empty 52 included (owners T048a for validating sessions, T057 for sessions without a
      validator). The base answers an Active frame whose 52 is empty and whose MsgType is not 3 or 5 with Guard (3)'s
      Reject 10, the Logout and the end, on both session kinds: `Session::inbound_sending_time_ok_` reads an empty 52 as
      absent, and the validator types 52 as String (`field_type_from_data_type`) and tests a required field's presence
      (`OffsetTable::find`), so the gate passes it. Recipe by that answer:
      `git grep -nE '373.{0,6}10|reason.{0,20}== *10\b|SessionRejectReason.{0,12}10\b' -- tests/session tests/capi`, each
      hit read for an Active frame with an empty 52; known positive `SendingTimeIntegration.MissingSendingTimeInActiveRejects`
      (an absent 52 takes the same branch; read and kept, since an absent 52 is not an empty value). Then
      `git grep -nE '52=\\x01|Empty(Sending|52)' -- tests/session tests/capi`; known positive
      `AcceptorLogonSendingTimeTest.Cell5_Empty52_RejectReason10_NoLogout` (a Logon, not an E-1 frame: read, not owned).
      A zero from both proves nothing on its own (a field-list builder can write `52=`); the full ctest is the backstop,
      and a cell found there goes to the orchestrator;
    - a 35=3 with a stale or empty 52 (base: persisted, 35=3 exempt from the gate and Guard (3)): the rows 7, 18
      sub-list's hits read for that shape (owner T066);
    - a PossDup Logout with a parseable 122 and an absent, empty or unparseable 52 (base: stage 1 falls through and the
      Logout is processed): the row 12 sub-list's hits read for that shape (owner T109);
  - FIXT11's 1409 values (`git grep -nE 'FIXT11|fixt11' -- tests python bindings tools ci .github cmake`, each hit read for a
    count, a hash, a frozen copy or an enumeration of the file; S-R66 (5)): known positives
    `tests/dictionary/xml_enum_codeset_test.cpp`'s FIXT11 row, and, outside `tests/dictionary`, `tests/wire` and `tools`,
    `tests/session/test_099_msg_type_default.cpp`'s `W25Dictionary` cell;
  - the C ABI error map: `tests/capi/expected_error_map.csv`, `tests/core/test_101_error_completeness.cpp`,
    `tests/capi/error_surface_test.cpp`;
  - SC-009's recipe: `git grep -nE 'I-5|NoRejectLoop|InboundReject|wire_field_value_out_of_range|FallsThrough' -- tests`.

  Record each hit with the phase whose re-pin task owns it (the re-pin tasks below cite this list). Row 6a's census is
  not a grep: it is Phase 10's run-the-binaries method.
- [X] T013 [P] Census C-5, size pins (quickstart C-5; data-model E-13): `git grep -nE 'sizeof\((fixpp::session::)?(SessionConfig|Session|FrameHeader|ending_wait_state|peer_logout_mark)\)'
  -- include src tests bench`, and the same for each by-value holder (`git grep -nE 'SessionConfig [a-z_]+;' -- include src`).
  First show the known positive: the same pattern with `OffsetTable::Config` finds its pin in
  `tests/wire/offset_table_test.cpp`. A zero for 108's types proves nothing alone; T214's full `-k 0` build is the
  instrument of record. Record each pin; Phases 3, 5a, 8a, 8b and 14 grow a by-value type and re-read this list.
- [X] T014 [P] Census C-6, the too-low Logout sites (FR-018; contract C-7.2): `git grep -n 'write_too_low_text(' --
  src/session`, then each hit's enclosing function's callers, repeated until a caller writes a Logout with the text
  (`refuse_logon_with_logout_`, `send_ending_logout_`, `on_inbound_active_too_low_logout_`'s Logout) or passes it on as a
  parameter. Known positive: 107's too-low peer-Logout reply, reached through `on_inbound_active_too_low_logout_`'s
  `text` parameter from `on_inbound_active_out_of_sequence_`. The list of (builder caller → Logout write) pairs is the
  site manifest Phase 14's TEST_P rows follow.
- [X] T015 [P] The bench set (quickstart §6; research D6; S-R15): `grep -nE 'valid|scan_frame|on_inbound'
  bench/ci-suite.txt`, each row read for its tier-2 column. Known positives: `bench/wire/validator_bench`, `paired`, and
  S-R15's `bin/scan_frame_header_bench` and `bin/on_inbound_frame_bench`, both `no` (their local paired run is their only
  timing evidence).
  Every row it finds is in the set Phase 19's paired run covers, `bench/wire/validate_group_bench` included (it calls
  `validator.validate()`, whose `check_fields` T049 changes; S-R37). Record the set.
- [X] T016 Record the targeted set (Test scope above): quickstart §3's binaries (`session_108_tests`,
  `wire_dict_tests`, `wire_pure_tests`, `session_pure_tests`, `session_inbound_poss_dup_validation`,
  `session_validate_gate_inbound`, `session_106_tests`, `session_107_tests`, `application_business_reject_019_test`,
  `capi_pure_tests`, `capi_inbound_frame_dispositions_test`, `error_101_completeness`, `config_044_tests`, and, S-R57 (1),
  `session_563_564_callback_send` and `capi_group_cursor_shell_exhaustion_test`, and, S-R63 (1),
  `session_cancelled_outbound_store_engine`), the binaries
  of every pin contract C-9 names (each mapped from its file to its ctest entry), and every binary T012 found. Each
  phase that touches a new binary appends it to this record; T211 and T213 diff it against a re-derivation at the head.
- [X] T017 The CONFORMS and OUT pins (FR-022; SC-009): read on `$B`, each in its binary with its filter, every pin
  contract C-9 names that exists on the base, for rows 1, 1b, 2, 3, 8, 9, 11, 13, 13a, 13b, 13c, 14, 15, 16, 20, 22,
  24a, 24b, 27 and 28 and the identity wait's absorption, and C-9a's leaf pins (re-derive the 103 and 107 sets with the `git grep` recipes C-9a "Leaf pins" gives; known
  positive `HeartbeatKnobOff105.MismatchedTestReqId_EndsAndCloses`). Each must pass on the base; one that does not goes to
  the orchestrator. Record the list: T221 re-reads it at the head with assertions unmodified. The new pins (rows 2's
  and 4b's scan edges, 4's and 7's 35=5 halves, 17's public builders, the identity rows' pins) are written and read in
  their own phases' pin tasks; T221 re-reads those too.
  The pins, by row (contract C-9; each in its file's binary):
  - row 1: `CapiC7Witness.Row2_A35NotThirdFrameInActiveIsDisregarded`; row 1b: `TooHighLogoutState103.Acking_InSequenceFrameDrained_NextNumInUnchanged`;
  - row 2: `CapiEstablishedMalformedFrame.D5_MismatchAfter34_RejectedAndConsumed` and `tests/session/unparseable_frame_disposition_test.cpp`'s Active Reject cells; row 3: the 101 two-MsgType cells (`tests/session/test_101_one_msg_type.cpp`);
  - row 8: `ConnectionClose105.PumpSilentEnding_MsgSeqNumZero_PeerSeesEofAtOnce`; row 16: `ConnectionClose105.PumpSilentEnding_TestReqIdMismatch_PeerSeesEofAtOnce`;
  - row 13: `CapiC7Witness.Row6_TooLowHeartbeatWithoutPossDup_EndsTheSessionWithTheTooLowLogout` and the 107 too-low cells;
  - row 13a: `ResendStateReconnect103.Control_FreshSession_TooHighFrameDrawsTheSameResendRequest`, `Capi537Witness.GapOpeningHeartbeat_AnswersTheTestRequest`, `TooHighResendRequest103.Arm1_NoResendOutstanding_AnsweredThenOneResendRequestFromN`;
  - row 13b: `Capi537Witness.SecondTooHighFrame_IsIgnored`, `Capi537Witness.GapHeartbeat_AnswersTheTestRequest`, both instances of `SecondTooHighResendRequestAndLogout`;
  - row 13c: `Capi537Witness.Deadline_TooHighApplicationFrames_Logout`, `GapDeadlineOutOfSequenceSite.FrameAtTheBoundDrawsTheLogoutThenTheWaitEndsAtItsBound`, `LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce`;
  - row 14: `CapiC7Witness.Row6_TooLowPossDupTrafficKeepsTheSessionUp`, `ValidationOff107.PossDupLogoutBelow_Ignored_StaysActive`, `ValidationOff107.PossDupLogoutAbove_EndsAndResets`;
  - row 15: `Capi537Witness.Control_SequenceNumberOverflow_EndsTheSessionAndClosesTheConnection`; row 22: `ResendAnswerStoreFailure.Guard_BeginSeqNoAbsent_RejectRequiredTagMissing_ConsumedAndPersisted`;
  - rows 9 and 11: `PossDupValidationTest.ArmC_MissingOrigSendingTime`, `PossDupValidationTest.ArmD_OrigSendingTimeAfter52` (T106 reads them again); row 20: `InboundSequenceResetTest.NewSeqNoBelowExpectedRejects` (T071); rows 24a, 24b: `FsmMatrixWitness.Active_InboundDupLogon_SessionReject_StaysActive` and the 24a cell `git grep -n DupLogon -- tests` finds with an Application registered (T035); row 28: `ApplicationBusinessReject.FromAppReject_EmitsBusinessMessageReject_NotSessionReject` (T036);
  - the identity wait's absorption (S-R32): `LogoutWait105.Absorbed_CompIdMismatch_ThenAppMessageAndPeerLogout` (T084a keeps it unmodified);
  - row 27: `TooLowPeerLogout107.LateParseFailure_NoReset`, `Capi107Edge.Witness_InSequenceUnparseableHeartbeat_LateParseCloses`;
  - leaf pins: `W7Application.D4_PossDupRedelivery` (10k), `ValidationCompatToggles.Seq_KnobOff_AdminVsAppFanOut` (10m), `HeartbeatKnobOff105.AbsentTestReqId_Answers` (10f's knob-off half), 105's mismatch cells and their `LogoutWait105.Absorbed_TestReqIdMismatch*` cells, the 103 `TooHighLogoutState103` set and the `ValidationOff107` R9 rows.
- [X] T018 [P] `tests/session/test_106_identity_first.cpp` (`session_106_tests`; quickstart §2.1, S-R9;
  FR-021; class row 30). Replace `kOut`'s `static_assert` with a per-cell outbound seed, then write
  `IdentityFirst106.ValidateFirst_Acceptor_NumbersFromStore_727` (User Story 7: store next outbound 8, next inbound 5; a
  first-frame Logon at 5 with an undeclared tag; exactly one frame written, Reject 34=8, 45=5, 371 = the tag; store and
  manager read next outbound 9; state NotConnected) and its initiator twin (control: numbered from the store). Commit;
  read both on `$B` with `--gtest_filter='*IdentityFirst106.ValidateFirst_*_727*'`. **Reproduced** (no frame, or a
  Reject not numbered 8) → Phase 13's fix is in scope. **Refuted** (GREEN) → no production change; Phase 13 records the
  cell's output as #727's closing evidence. Record the verdict; it decides Phase 13's scope. These cells are in
  `session_106_tests` (labels `session;106`), which `ctest -L 108` does not select: they are read by binary and filter
  here and in T126, and in T128's unfiltered run (T016 lists the binary).

**Checkpoint**: every census shows its known positive and is recorded; `ctest -L 108 --no-tests=error` selects both
new binaries; #727's verdict is recorded.

---

## Phase 2: Foundational — the reason-code plumbing and the Reject's shape (blocks every story; FR-005, FR-006 in part, SC-010; research D1; data-model E-2, E-4's error rows, E-14; contract C-1)

**Purpose**: the peer-visible plumbing every later Reject goes through: the new `core::error` slot and its C mapping, the
reason map's arms and default, and the session-internal encoder with its shaping step. **Blocks Phases 3 onward.**

**Independent test**: `ctest -L 108 --no-tests=error`, plus `error_101_completeness` and the capi error binaries, plus
the binaries of the shape re-pins (T025) with their filters.

### RED cells (write first)

- [X] T019 `tests/session/test_108_inbound_refusal_reasons.cpp`. `Refusal108.RejectShape_ByBeginString` (contract
  C-1.1 to C-1.3; class row 17's shape half; TEST_P over FIX.4.0, FIX.4.1, FIX.4.2, FIX.4.3, FIX.4.4, FIXT.1.1 with the
  stock dictionaries). Per BeginString it drives the Reject kinds the base can produce (a validate-gate enumeration
  failure, reason 5 with 371; `refuse_active_frame_`'s 13 or 14) and asserts C-1.3's fields: FIX.4.0 and FIX.4.1 — 45
  and 58 only, Text "<text> (<tag>)" where 371 was dropped; FIX.4.2 — 373 for 0 to 11 only, 13 and 14 in Text; FIX.4.3 —
  373 for 0 to 17; FIX.4.4 and FIXT.1.1 — every field. Phases 3 and 4a add the 99, 11, 4 and 6 instances. **RED-first**
  (base: 371, 372, 373 on every BeginString).
- [X] T020 `tests/session/test_108_inbound_refusal_reasons.cpp`. `Refusal108.FixppPair_NoRejectOfOwnReject` (SC-010;
  TEST_P over FIX.4.0 to FIXT.1.1, and a FIXT.1.1 case with FIX50SP2 as the session dictionary and FIXT11 as the
  transport): two validating fixpp sessions; each Reject one writes is fed to the receiving route's validator (the one
  `validate_inbound_` uses for MsgType 3) directly, and the cell asserts it passes. Its Reject-kind list grows with each
  phase that adds a kind (named in that phase); its final reading is T145. **RED-first** (base: a FIX.4.0
  Reject carries 371, 372 and 373, which FIX.4.0's table does not declare on MsgType 3).
- [X] T021 `tests/session/test_108_inbound_refusal_reasons.cpp`:
  `Refusal108.PublicBuildRejectWithText_ByteIdentical` (C-1.6): `build_reject` and `build_reject_with_text`'s bytes for a
  fixed input set (reason 3, 99, a negative reason, tag 0, empty MsgType, empty Text) equal the base's. **pin** (base:
  today's bytes; teeth M-26).
- [X] T022 [P] `tests/wire/test_108_validator_value_checks.cpp`: `ValueChecks108.ReasonMap_FormatIs6_Default99` (contract C-9 row 17; S-R36):
  `wire_error_to_session_reject_reason(wire_invalid_field_format)` is 6; an error the map does not name is 99, never 3
  (FR-006); `wire_field_value_truncated` is still 6 (C-2.4's precision-loss edge: the validator cannot reach it with the
  configured decimal type, so the map is its witness; that assertion alone holds on the base too). **RED-first** (base: the default is 3; teeth M-3). The `wire_field_value_empty → 4` arm is asserted at the head only
  (the slot does not exist on the base); its other witness is T024.
- [X] T023 Commit the cells (`C1`). Read T019 to T022 on `$B` (`session_108_tests`,
  `wire_dict_tests` with `--gtest_filter='*ValueChecks108.ReasonMap*'`). Record per cell its kind, its RED reason or
  its pin status, and the counts.

### Re-pins (before the code)

- [X] T024 [P] `tests/capi/expected_error_map.csv`, `tests/core/test_101_error_completeness.cpp`,
  `tests/capi/error_surface_test.cpp`: add the `wire_field_value_empty` slot's row (name, and C code
  `FIXPP_ERR_WIRE_CONFORMANCE`) as each file's convention requires (Article X §4: append-only). These rows name a slot
  T026 creates, so they cannot compile before it: T024 is committed together with T026, the one re-pin that lands in
  its implementation's commit, and it has no RED reading (a compile failure is not RED); the evidence records that.
- [X] T025 The cells whose Reject moves under C-1.1 to C-1.3, keyed on the judging table, not on the BeginString
  (S-R47): a session whose table (on FIXT the transport route's) defines MsgType 3 and drops one of 371, 372, 373 for
  the reason the cell asserts, or whose Text C-1.2 composes. On the stock tables: FIX.4.0 and FIX.4.1 every Reject,
  FIX.4.2 reasons above 11, FIX.4.3 reasons above 17 and 99; an inline table that defines MsgType 3 by its own
  declarations. The establishment rows' Reject cells on such tables (rows 30, 32 to 34, 38; C-1.5; research R2)
  are included. Re-pinned to C-1.3's shape, each expected value derived from the contract and the table, never from
  the head's output. A session on `make_minimal_dictionary()` (no MsgType 3; `tc_reject_test`'s `make_cfg` among
  them) keeps 371, 372 and 373 and its Text, and is not re-pinned. Census: the tests that put FIX40 to FIX43 on a
  session (`git grep -nE 'FIX4[0-3]\.xml|fix4[0-3]\(|Kind::fix42|Profile::fix42' -- tests/session tests/capi
  tests/interop`; known positive `tests/session/test_101_support.hpp`'s `Kind::fix42`) and every inline dictionary
  that declares a MsgType 3 message (known positive `tests/config/fixtures/FIX44.xml`), each hit read for a Reject
  assertion that moves. A run of the targeted binaries after T029 is the final check: a cell it finds that the census
  missed is re-pinned the same way and recorded as a census miss. Each re-pin is listed in the evidence with its
  binary and filter.

### Implementation

- [X] T026 `include/fixpp/core/error.hpp`, `src/capi/error.cpp`, `include/fixpp/wire/errors.hpp` (a helper only if
  the validator uses the helpers): the new slot `wire_field_value_empty` with its name in the switch, mapped to
  `FIXPP_ERR_WIRE_CONFORMANCE` (data-model E-4; plan Constitution Check X §4: no new `fixpp_error_t`).
- [X] T027 `include/fixpp/wire/reject_reason_map.hpp`: arms `wire_field_value_empty → 4` and
  `wire_invalid_field_format → 6`; the fail-closed default returns 99 (FR-006, S-R2); the header comment that describes
  3 as "other" or "unsupported message type" is corrected.
- [X] T028 `src/session/admin_messages.cpp` and an internal header under `src/session/` *(proposed
  `detail::build_shaped_reject`; name the implementer's)*: a session-internal Reject encoder taking explicit presence for
  371, 372, 373 and 58, writing the public builder's field order otherwise (research D1 "Where it lives"; data-model
  E-14's first row). `build_reject` and `build_reject_with_text` are not touched.
- [X] T029 `include/fixpp/session/session.hpp`, `src/session/session.cpp`: the shaping step *(proposed
  `shape_session_reject_`)*, data-model E-2: the judging table is `transport_route_`'s owner on FIXT, else `inbound_tv_`; a
  table that does not define MsgType 3 keeps today's shape; 371 only for a non-zero tag the table declares on MsgType 3;
  372 only for a non-empty MsgType the table declares; 373 only where the table declares it and `enum_valid(373,
  reason)`; Text per C-1.2 (S-R48: only where 371 is not declared or 373 was dropped by the enumeration, the site's
  text; else `session_reject_reason_text`, which gains the `Values.h` literal of every
  reason C++'s `generateReject` gives one (9, 10, 16), S-R49; else
  "Other" for a dropped 99; "<text> (<tag>)" where 371 was dropped and a tag exists; elsewhere the site's text as
  today), composed in a bounded stack buffer of the caller's frame, cut at the
  buffer and never allocated. Called by `build_inbound_reject_` before the build (so the over-ceiling retry without 372
  works on the shaped fields) and at `apply_inbound_sequence_reset`'s direct build site. The superseded B-101-4 reading is
  named in the comment ("108 D1 supersedes 101 …").
- [X] T030 At the head: `ctest -L 108`, `error_101_completeness`, the capi error binaries and every re-pinned
  binary of T025 (with filters) are GREEN; T019, T020 (its kinds so far) and T022
  GREEN. Comment-claim check on the added comments. Commit `H2`; `codegraph sync`.

**Checkpoint**: every session Reject goes through the shaping step; the public builders are byte-identical.

---

## Phase 3: User Story 1 — a veto and an unsupported MsgType carry the reason FIX names (Priority: P1) 🎯 MVP (FR-005, FR-006, FR-007, FR-015; SC-005; research D2, D3, D4, D10; data-model E-5, E-9; contract C-3.1, C-3.5, C-5; class rows 17, 19, 23, 24a, 24b, 25, 26, 28)

**Goal**: no Reject carries an implicit 3; a `fromAdmin` veto's Reject carries the reason its error maps to (99 when
unmapped), the reason travels with 107's mark to its claim, and an unsupported MsgType draws 11, BusinessMessageReject
380=3, or the Text Reject below FIX.4.2.

**Independent test**: `ctest -L 108`, plus the binaries of T038 with their filters.

### RED cells (write first)

- [X] T031 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp` (class row 17; User Story 1 scenario 6):
  `Refusal108.AdminVeto_ReasonFromError` (a TestRequest at N vetoed with `wire_field_value_out_of_range`: Reject 45=N,
  372=1, 373=5, no 371, no 58, no Heartbeat, NextNumIn N + 1, Active) and `Refusal108.AdminVeto_UnmappedError_Reason99`
  (373=99 and no 58 on FIX.4.4; on FIX.4.2 and FIX.4.3 no 373 and Text "Other"). S-R48: the veto site writes no Text,
  so 58 appears only where the shaping drops 373. Add the 99 instance to T019 and the
  veto Reject to T020's kinds. **RED-first** (base: 373=3).
- [X] T032 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp` (rows 25, 26): `Refusal108.LogoutVeto_RejectCarriesReason` (a Logout vetoed with
  a named error: the best-effort Reject's 373 is the mapped reason) and `Refusal108.MarkVeto_OwedRejectCarriesReason` (a
  too-high Logout vetoed with a named error, its mark claimed later by another frame's ending: the owed Reject carries
  that reason, after the Logout as 107 R27/R28 route it). **RED-first** (base: 373=3).
- [X] T033 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp` (row 19; FR-015; C-3.5): `Refusal108.SequenceResetVeto_DerivedReason_NotApplied`:
  a Reset-mode SequenceReset vetoed with a named error: the reset not applied, NextNumIn not consumed, the Reject's 373 the
  mapped reason. **RED-first** (base: 373=3).
- [X] T034 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp` (row 23; FR-007; C-5.1; User Story 1 scenario 7): `Refusal108.Unsupported_Undefined_Reason11`
  (no Application; a MsgType the judging dictionary does not define: Reject 373=11, no 371),
  `Refusal108.Unsupported_Defined_Bmr380Is3` (defined, FIX.4.2 and above, FIXT.1.1 included: 35=j, 45, 372, 380=3) and
  `Refusal108.Unsupported_Fix41_TextReject` (below FIX.4.2: a Reject, Text "Unsupported message type", C-1's shape); each
  consumed and persisted. Add 11 and the BusinessMessageReject to T019 and T020. **RED-first** (base:
  373=3).
- [X] T035 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp` (rows 24a, 24b; C-5.2; spec D-12): `Refusal108.DupLogonNoApplication_Reason99` (373=99
  on FIX.4.4; Text "Other", no 373, on FIX.4.2 and FIX.4.3): **RED-first** (base: 373=3). Row 24a: the cell
  `git grep -n DupLogon -- tests` finds with an Application registered, or if none, new
  `Refusal108.Row24a_DupLogonWithApplication_DeliveredToFromApp`: **pin** (base: delivered to `fromApp`). Read
  `FsmMatrixWitness.Active_InboundDupLogon_SessionReject_StaysActive` (`tests/session/fsm_matrix_witness_test.cpp`) as a
  **pin**: it counts one Reject and stays Active, unmodified.
- [X] T036 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Row 28 pin, unmodified: `ApplicationBusinessReject.FromAppReject_EmitsBusinessMessageReject_NotSessionReject`
  (`tests/session/test_application_business_reject.cpp`; the `fromApp` veto keeps BusinessMessageReject 380=0, spec D-1).
- [X] T037 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C2`). Read T031 to T036 on `$B`; record kinds, reasons and counts.

### Re-pins (before the code)

- [X] T038 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The cells T012's "rows 17, 19, 23, 25, 26 (373=3)" and "row 24's no-Application leg"
  sub-lists found (known positive: `tests/session/test_admin_emit_toadmin_coverage.cpp`'s 373=3 discriminator), re-pinned
  to the mapped reason, 11, 380=3 or 99. Each re-pin is listed with its binary and filter.

### Implementation

- [X] T039 [US1] `include/fixpp/session/session.hpp`, `src/session/session.cpp` (research D3; FR-006; SC-005): remove
  the reasonless `emit_session_reject_` overload; `inbound_reject_best_effort_leaf_` takes a `reason` with no default;
  every call site T009 listed names its 373.
- [X] T040 [US1] `include/fixpp/session/session.hpp`, `src/session/session.cpp` (data-model E-5; research D2, D4; C-3.1): `on_inbound_active_from_admin_failed_` writes
  `wire_error_to_session_reject_reason(cb_r.error())` (not for `app_callback_threw`), no 371, C-1.2's Text;
  `peer_logout_mark` gains a veto reason *(proposed `veto_reason`)* set with `vetoed`; the owed record's `reject` outcome
  gains the same beside `ref`; every claim site passes it to `inbound_reject_best_effort_leaf_`. 107's routing (which
  Rejects are written, when) is unchanged. The Reset-mode veto in `on_inbound_active_sequence_reset_` passes the mapped
  reason, and its comment that says the reset is applied is corrected (FR-015). Re-read T013 for the
  `Session` layout.
- [X] T041 [US1] `include/fixpp/session/session.hpp`, `src/session/session.cpp` (data-model E-9; research D10): `on_inbound_active_unsupported_` per E-9's table, judged by
  the session dictionary or, on FIXT, the frame's route; `build_inbound_business_reject_` gains the BusinessRejectReason,
  the `fromApp` veto passing 0; 35=A in Active with no Application draws 99. The comment "reason=3 unsupported message
  type" (019) names "108 D10 supersedes 019 …".
- [X] T042 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108` and every binary of T038 GREEN; T009 re-run at
  the head shows no call site passing 3 and no implicit reason (SC-005). Comment-claim check. Commit `H3`; `codegraph
  sync`.

**Checkpoint**: SC-005 holds at the head; vetoes and unsupported MsgTypes carry their FIX reason (MVP).

---

## Phase 4a: User Story 1 — the validator's and the validating session's cells and re-pins, committed RED (Priority: P1) (B106; FR-001, FR-002, FR-003, FR-012, FR-022; SC-002 validating half; S-R38; research D5; spec D-7, D-8, D-17, D-18; data-model E-4; contract C-2.1, C-2.4; class row 4; C-9a column 5a's E and K pairs)

**Purpose**: every cell Phase 4b's code moves, written and read before that code (S-R38, cells-then-code): the wire
cells, the validating session's cells (TC 14d to 14f, the empty value's precedence pairs, the empty 34) and the re-pins,
wire and session halves. Phase 4a has no implementation task. It ends at `H4a` with its RED-first cells and re-pins
RED: the branch is unpushed, and no labelled push happens between Phase 4a and Phase 4b (S-R38).

**Independent test**: T047's and T047a's readings on `$B`.

### RED cells (write first)

- [X] T043 [P] [US1] `tests/wire/test_108_validator_value_checks.cpp` (`wire_dict_tests`; data-model E-4):
  - `ValueChecks108.EmptyValue_EveryType_Reason4` (an empty value of every datatype the stock dictionaries use, String,
    Boolean and the types folded into String included: 4, 371 = the tag): **RED-first** (base: 5, or accepted for the
    String-like types);
  - `ValueChecks108.BadFormat_Reason6` (Int, SeqNum, NumInGroup, Length, DayOfMonth, Char, Float and its decimal kinds,
    Boolean): **RED-first** (base: 5);
  - `ValueChecks108.Boolean43X_FormatBeforeEnum_Reason6` (owner Q3): **RED-first** (base: 5);
  - `ValueChecks108.OrderPerField_FirstFaultDecides` (a tag defined elsewhere, not in this message, with a bad value: its
    format fault decides): **RED-first** (base: membership first, 2);
  - `ValueChecks108.UndefinedEmpty_Reason4` (spec D-8): **RED-first** (base: membership first, 0);
  - `ValueChecks108.DecimalOverflow_Reason5` (spec D-18): **control** (base: 5 through the "T009a" remap; teeth M-21).
- [X] T047 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C3a`). Read T043 on `$B`
  (`wire_dict_tests` filtered to `*ValueChecks108.*`). Record kinds, reasons, counts.
- [X] T044 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108Tc14.Tc14_Validating` (TEST_P over
  FIX.4.2, FIX.4.4, FIXT.1.1; SC-002; User Story 1 scenarios 1 to 4): 14d (`55=` on a NewOrderSingle at N: 45=N, 372=D,
  371=55, 373=4, Text "Tag specified without a value", NextNumIn N + 1, no `fromApp`, Active), 14e (`54=Z`: 5, as today)
  and 14f (`7=X` on a ResendRequest: 6, 371=7; `43=X`: 6, 371=43), each asserting 45, 371, 372, 373, 58 and NextNumIn.
  **RED-first** for 14d and 14f; the 14e sub-case is a **pin** (base: 5). Add the 4 and 6 instances to T019 and
  T020 (S-R52: T020's 4 and 6 halves from FIX.4.2 up are pins; the base's receiving gate accepts its own 1 or 5 Reject).
- [X] T045 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp`. Create `Refusal108Precedence.Precedence_EmptyValue` (contract C-9a "Pairs"), a TEST_P whose
  parameter is the pair row and the session kind; this task instantiates the **validating** kind (the empty field a
  String-type or Boolean one, e.g. `58=`) for the rows at the in-sequence and admin leaves: E1 (`…/SendingTime`), E2 (`…/CompId`, an Active and a LogonReceived instance), E3 (`…/ResetSequenceReset`, a NewSeqNo above, an equal and a below instance (S-R52: the equal one stands for leaf 9an's "absent or equal", since FIX.4.2 requires 36 on SequenceReset), and `…/ResetSequenceResetGapDeadline`, with an Application that counts `fromAdmin` and a NewSeqNo below NextNumIn, the frame on which the two trees differ), KS (`…/KnobOffResetSequenceReset`), E10 (`…/GapFill`, a NewSeqNo above and a below instance), KG (`…/KnobOffGapFill`), E11 (`…/TestRequest`), E12 (`…/HeartbeatEmpty112`), E12m (`…/HeartbeatMismatchedTestReqId`), E13 (`…/ResendRequest`), E14 (`…/UnsupportedNoApplication`), E15 (`…/LogonNoApplication`), E16 (`…/LogonWithApplication`), E17 (`…/LogonReceived`). Each row sends
  its pair's frame, asserts the pair's "After" and "NextNumIn after" cells, and asserts the "Today" reading does not
  occur. **RED-first** (base: each pair's "Today" cell).
- [X] T046 [US1] Same file, the same TEST_P's validating instances at the sequence leaves (10a to 10p): E4 (`…/MsgSeqNumZero`), E5 (`…/TooHigh`), E5a (`…/TooHighHeartbeatPendingTestRequest`, an `answers` and an `earlier` instance), E5m (`…/TooHighHeartbeatMismatchedTestReqId`), E5b (`…/TooHighResendRequest`), E6 (`…/PossDupStage1`, an empty, an absent and an unparseable 122 instance), E6a (`…/PossDupOrigSendingTimeLater`), E7 (`…/TooLow`), E8 (`…/TooLowPossDup`, `…/TooHighPossDupResendOutstanding`, `…/KnobOffPossDup`), E8b (`…/PossDupApplication`, a `Redeliver`, a `NoRedeliver` and a `NoApplication` instance, S-R52), E9 (`…/TooHighResendOutstanding`), E9a (`…/HeartbeatEmpty112ResendOutstanding`, an `answers` and an `earlier` instance), E9b (`…/TooHighResendRequestResendOutstanding`), E9m (`…/HeartbeatMismatchedTestReqIdResendOutstanding`), E9n (`…/HeartbeatNoPendingResendOutstanding`), K1 (`…/KnobOffHeartbeatEmpty112`, an `answers` and an `earlier` instance), K1m (`…/KnobOffHeartbeatMismatchedTestReqId`), K1n (`…/KnobOffHeartbeatNoPending`), K2 (`…/KnobOffDelivery`), K2n (`…/KnobOffNoApplication`), E18 (`…/Overflow`).
  **RED-first** (base: each pair's "Today" cell), except E18, a **pin** (S-R52: the base already returns
  `store_seqnum_overflow`, Disconnected). The BeginSeqNo(7)-absent instances of E5b, E9b and E13 are not
  validating (C-9a column 5a reads `O:4` at 10b2r, 10gr and 16cr): T055 owns them.
- [X] T046a [US1] `tests/session/test_108_inbound_refusal_reasons.cpp` (contract C-2.4; spec Edge Cases "An empty
  MsgSeqNum"): `Refusal108.EmptyMsgSeqNum_Validating_Reason4_45Is0` (a validating session, a frame with `34=`: Reject
  4, 371=34, 45=0, nothing consumed, NextNumIn and its persisted value unchanged, Active). **RED-first** (base: Reject 5,
  371=34, 45=0, nothing consumed; teeth M-54).
- [X] T047a [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C3b`). Read T044 to T046a on
  `$B` (`session_108_tests` filtered to `*Tc14_Validating*:*Precedence_EmptyValue*Validating*:*EmptyMsgSeqNum_Validating*`,
  the instance names the implementer chose). Record kinds, reasons, counts.

### Re-pins (before the code)

- [X] T048 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The wire half: the cells T012's "rows 4,
  4b" sub-list found on validating sessions in `tests/wire` (known positives
  `ValidatorEnumDomain.EmptyValueStringAcceptsViaBypassedEnumCheck` and
  `ValidatorEnumDomain.EmptyValueCharRejectsViaTypeArmNotEnumArm`, `tests/wire/validator_enum_domain_test.cpp`; (renamed at H4a to `ValidatorEnumDomain.EmptyValueStringRejectedAsEmpty_Reason4` and `ValidatorEnumDomain.EmptyValueCharRejectedAsEmpty_Reason4`, S-R52; the old names hold on `$B`)) and the
  vectors of `tests/wire/conformance/w014_validate.csv` whose expected reason moves. Each re-pin is listed with its
  binary and filter.
- [X] T048a [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The session half, committed before
  T049 because T049 moves it (the re-pins-before-the-code rule): the remaining validating-session hits of T012's "rows 4,
  4b" sub-list, the validating arm of
  `ResendAnswerBeginSeqNo580.SevenEmptyOrNonNumeric_ValidatingRejects_OtherwiseAnsweredAsSevenOne` (renamed at H5a to `ResendAnswerBeginSeqNo580.SevenEmptyRejected_NonNumericValidatingRejects_OtherwiseAnsweredAsSevenOne`, S-R53; the old name holds on `$B`) (`7=` → 4, `7=X` → 6;
  B-103-5), and the validating hits of T012's "an empty value" precedence sub-list (S-R45: the base answers an Active empty 52
  with Guard (3)'s Reject 10 and the Logout on a validating session too, since the gate passes it; such a cell now
  expects Reject 4 and the session up; T012 found none at `13917459`, and the sub-list's backstop is the full ctest). S-R51: also the validate gate's cells on an establishment Logon (NotConnected and LogonSent) that T012 did not list,
  found by running the binaries with T049 applied (`session_099_version_tests`' `W25Endings.Logon`,
  `session_099_establishment_tests`' `W5NotConnected` and `W5LogonSent`): a reason that moves (5 to 4 or 6) and an
  outcome that moves (106's validate-first semantics). Each re-pin is listed with its binary and filter. Commit T048's and
  T048a's re-pins (`H4a`): Phase 4a's head, RED by S-R38 until T049.

---

## Phase 4b: User Story 1 — the validator answers 4, 6, 5 in QuickFIX C++'s per-field order (Priority: P1) (B106; FR-001, FR-002, FR-003; SC-002 validating half; S-R38; research D5; spec D-7, D-8, D-17, D-18; data-model E-4; contract C-2.1, C-2.4; class row 4)

**Goal**: a validating session tests each field, in wire order, for has-value (4), format (6), enumeration (5), then
membership (2 or 0); Boolean gains its Y/N syntax; a decimal overflow is 5; the first faulty field decides. Phase 4b
lands the validator; Phase 4a's cells and re-pins turn GREEN.

**Independent test**: `ctest -L 108`, `wire_dict_tests`, `wire_pure_tests`, plus the binaries of T048 and T048a with
their filters.

### Implementation

- [X] T049 [US1] `include/fixpp/wire/validator.hpp` (and `include/fixpp/dict/table_view.hpp`'s `enum_valid` only if D5's
  read requires; `include/fixpp/wire/errors.hpp` if the helpers are used): `check_fields` (and the envelope branch) per
  field in wire order: has-value (`wire_field_value_empty`), format through `check_value`'s type arms (`check_float` for Float) (`wire_invalid_field_format`;
  Boolean Y or N), Float precision loss `wire_field_value_truncated` (6), `decimal_overflow` to
  `wire_field_value_out_of_range` (5), `decimal_invalid_input` to 6, enumeration (5), then membership (2 or 0); an
  undefined tag with an empty value draws 4. `validate_field` applies orders 1 to 3. The steps before the walk and after it
  (required fields, groups) are unchanged (spec D-17). Keep the hunks inside `check_fields`, `check_value` (with `check_float`) and
  `validate_field` (W2 edits `consume_group` and `validate_group_level`; plan "Merge order"). Comments: "108 D5 supersedes
  101 D2's membership-first walk" and "… supersedes 075's type arm and enum arm both → 5".
- [X] T050 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108`,
  `wire_dict_tests`, `wire_pure_tests` and every binary of T048 and T048a GREEN. Comment-claim check. Commit `H4b`;
  `codegraph sync`.
- [X] T050a [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At `H4b`: T044, T046a and T045 and
  T046's validating instances GREEN, each by T047a's filter. A Phase 4a cell RED at `H4b` goes to the orchestrator.

**Checkpoint**: TC 14d, 14e and 14f hold on validating sessions on FIX.4.2, FIX.4.4 and FIXT.1.1.

---

## Phase 5a: User Story 1 — the cells and re-pins of an empty value on a session without a validator, committed RED (Priority: P1) (B106; FR-004, FR-012, FR-022; SC-002 non-validating half; S-R6, S-R15, S-R17, S-R38; research D6; spec D-7; data-model E-1 step 5b, E-3; contract C-2.2, C-2.4; class rows 2, 4b, 4's 35=5 half; C-9a column 5b's E and K pairs)

**Purpose**: every cell Phase 5b's code moves, written and read before that code (S-R38, cells-then-code): the
non-validating TC 14d, the scan's edges, the empty MsgType, the non-validating instances of
`Refusal108Precedence.Precedence_EmptyValue` and the re-pins. Phase 5a's one code task, T058, adds the scan's members, which no
cell reads before T059. Phase 5a ends at `H5a` with its RED-first cells and re-pins RED: the branch is unpushed, and no
labelled push happens between Phase 5a and Phase 5b (S-R38).

**Independent test**: T056's and T056a's readings on `$B`.

### RED cells (write first)

- [X] T051 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108Tc14.Tc14d_NonValidating` (TEST_P
  over FIX.4.2, FIX.4.4, FIXT.1.1; User Story 1 scenario 5: the same Reject as the validating 14d, the order not
  delivered) and `Refusal108.Row4b_FirstEmptyInWireOrder` (two empty fields: 371 names the first). **RED-first** (base:
  accepted and processed).
- [X] T052 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108.Row4b_LogoutExempt` (a Logout with an empty field on a session
  without a validator is processed as a Logout per 107): **control** (base: processed as a Logout; teeth M-22).
  `Refusal108.Validating_LogoutWithEmptyOrUndefinedField_ProcessedAsLogout` (class row 4's 35=5 half, FR-009, F-5):
  **pin** (base: processed as a Logout; teeth M-18).
- [X] T053 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp` (S-R17; C-2.4): `Refusal108.EmptyMsgType_NonValidating_Reason4_371Is35` (Reject 4,
  371=35, no 372, consumed at the expected number): **RED-first** (base: dispatched by an empty MsgType, no Reject 4).
  `Refusal108.EmptyMsgType_Validating_Reason11`: **pin** (base: Reject 11, no 371).
- [X] T054 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp` (class rows 2 and 4b; spec D-7; quickstart §2.3;
  S-R36): `Refusal108.Row2_PairFaultKeepsReason5` (an empty Length followed by a non-empty Data: 092's 373=5, 371 = the
  Length): **pin** (base: 5). `Refusal108.Scan_EmptyLengthAndEmptyData_ReadWithoutFault` (`95=<SOH>96=<SOH>` on a
  session without a validator; it asserts only what holds on both trees: the scan records no fault, no Reject 5 names
  95, the garbled-frame count does not move): **pin** (base: no fault); it confirms F-5 before D-7's code relies on it.
  `Refusal108.Scan_EmptyLengthAndEmptyData_Reason4` (the same frame: Reject 4, 371=95, consumed, not processed):
  **RED-first** (base: no fault, the frame reaches dispatch; teeth M-4).
- [X] T054a [US1] `tests/session/test_108_inbound_refusal_reasons.cpp` (contract C-2.4; spec Edge Cases):
  `Refusal108.EmptyMsgSeqNumOnly_NonValidating_Row8Ending` (a session without a validator, a frame whose only empty
  field is 34: row 8's silent ending, F-1, no Reject 4): **pin** (base: row 8's ending).
  `Refusal108.EmptyFramingField_NeverReason4` (an empty 8, 9 or 10 on a session without a validator: the framer's
  answer, no Reject 4 written): **pin** (base: garbled, nothing written).
- [X] T056 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C4a`). Read T051 to T054a on
  `$B`; record kinds, reasons, counts.
- [X] T055 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp`: instantiate `Refusal108Precedence.Precedence_EmptyValue`'s **non-validating** kind for every row of
  T045 and T046 (E2's instance with an absent 56 and an empty field is 5b × 5c), and the non-validating-only
  BeginSeqNo(7)-absent instances (S-R45): E5b (`…/TooHighResendRequestBeginSeqNoAbsent`), E9b
  (`…/TooHighResendRequestResendOutstandingBeginSeqNoAbsent`), E13 (`…/ResendRequestBeginSeqNoAbsent`). **RED-first**
  (base: each pair's "Today" cell).
- [X] T056a [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C4b`). Read T055 on `$B`;
  record kinds, reasons, counts.

### Re-pins (before the code)

- [X] T057 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The cells T012 found that move on a
  session without a validator through the scan and the gate: the "rows 4, 4b" sub-list's non-validating hits
  (`tests/capi` included: a C session is non-validating by default); the non-validating empty arm of
  `ResendAnswerBeginSeqNo580.SevenEmptyOrNonNumeric_ValidatingRejects_OtherwiseAnsweredAsSevenOne` (renamed at H5a to `ResendAnswerBeginSeqNo580.SevenEmptyRejected_NonNumericValidatingRejects_OtherwiseAnsweredAsSevenOne`, S-R53; the old name holds on `$B`) (`7=` → 4; `7=X` still
  answered as 7=1, B-103-5); the non-validating hits of T012's "an empty value" precedence sub-list (S-R45: base,
  Reject 10 and the Logout for an empty 52; after, Reject 4; T012 found none at `13917459`); and the "empty MsgType"
  sub-list's hits. S-R53: also the cells T059 moves whose subject is not the empty value, which T012 did not list
  (found by running the binaries with T059 applied). (1) The seven empty-1128 cells on a validation-off session:
  re-pinned to Reject 4 (`R 4/1128 D 45=2`, not delivered) and renamed, since no session delivers an empty 1128 now:
  `W10Unresolved.EmptyValue_AccessorUnknown_HandleAsItsSource` → `W10Unresolved.EmptyValue_Reject4_NotDelivered`
  (`session_099_version_tests`; T, A, L), `W10COfShape.Unresolved_EmptyValue_ValidationOff` →
  `W10COfShape.Unresolved_EmptyValue_ValidationOff_Reject4_NotDelivered` (`capi_pure_tests`; T, A, L) and
  `W6Splits.EmptyApplVerId_AccessorUnknown_ReifyTheProfilesDefault` → `W6Splits.EmptyApplVerId_Reject4_NotDelivered`
  (`session_099_establishment_tests`). Their accessor, `reify` and getter checks move to cells over a view parsed
  directly, both **pins**: `W10DictFree.EmptyValue_AccessorUnknown_ReifyTheProfilesDefault` (`session_099_version_tests`)
  and `W10CDictFree.EmptyValue_ApplicationUnresolved` (`capi_pure_tests`). (2) The nine dense-frame and headroom cells
  (093's parse capacity), whose filler was empty fields: in Active their filler becomes the minimal non-empty
  `<tag>=x<SOH>` (the new worst case there; `msg_of_size`'s dense value, `Pad::dense_nonempty`), each a **pin**:
  `InboundFrameDispositionsQ11.DenseFrameOfExactlyThe{Default,Floor,Ceiling}LimitIsDelivered` and
  `InboundFrameDispositionsQ33.{GroupSlices,UnknownFields}AtHeadroomExhaustion` (`session_inbound_frame_dispositions`),
  `CapiInboundFrameDispositionsQ33.{MsgGetGroup,NestedGroup}AtHeadroomExhaustion` and
  `CapiC7Witness.Row4_ADenseFrameOfL{,InAnAcceptorsActive}IsDelivered` (`capi_inbound_frame_dispositions_test`); the
  empty filler is kept on a path still exempt by `InboundFrameDispositionsQ11.DenseLogoutOfExactlyTheDefaultLimitIsParsed`
  (a Logout of L: every field indexed, nothing spilled, B(L); a **pin**). Each re-pin is listed with its binary and
  filter.
- [X] T057a [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The non-validating side of the
  "precedence pairs' later steps" sub-list, committed before T059 because T059 moves it (the re-pins-before-the-code
  rule). Each re-pin is listed with its binary and filter.

### Implementation (the scan's members only)

- [X] T058 [US1] `src/session/scan_frame_header.hpp` (data-model E-3; research D6): `FrameHeader` members *(proposed
  names as E-3)* `first_empty_tag` (set once, at the first field read without a fault whose value is empty and whose tag
  is none of 8, 9, 10, 34; 35 recorded), `sending_time_present`, `orig_sending_time_present`, `sender_comp_id_present` and
  `target_comp_id_present` (each set in the branch that already stores its view, whatever the value, no comparison
  added). Only E-1 step 5b reads `first_empty_tag`; stage 1 (Phase 11) and step 5c (Phase 10) read the presence bits.
  Re-read T013 for `FrameHeader`.
  Commit T057's and T057a's re-pins and T058 (`H5a`): Phase 5a's head, RED by S-R38 until T059.

---

## Phase 5b: User Story 1 — a session without a validator answers an empty value with 4 (Priority: P1) (B106; FR-004; SC-002 non-validating half; S-R38; research D6; spec D-7; data-model E-1 step 5b; contract C-2.2, C-2.4)

**Goal**: `scan_frame_header` records the first empty-valued field (8, 9, 10 and 34 excepted; 35 recorded) and the
presence of 52, 122, 49 and 56; a session without a validator answers the first empty field with Reject 4, consumed per
rule C, the frame not processed; a Logout is exempt. Phase 5b lands the gate; Phase 5a's cells and re-pins turn GREEN.

**Independent test**: `ctest -L 108`, plus the binaries of T057 and T057a with their filters.

### Implementation

- [X] T059 [US1] `src/session/session.cpp` (data-model E-1 step 5b; FR-004): in `on_inbound_active_`, only when no validator
  runs (`!(cfg_.validate_inbound_messages && session_route_.validator)`), in Active and LogonReceived, not for 35=5: a set
  `first_empty_tag` builds an `InboundValidation` with `validate_outcome::reject`, reason 4 and the tag, and takes the
  existing `validate_failed` slow path (the resend gap deadline first, `consume_rejected_seqnum_`, never for 35=4 or
  35=A, then the shaped Reject). It sits at the validate gate's position; Phase 8a moves the BeginString check ahead of
  both. The comment of `answer_resend_request_` on an empty 7 names "108 FR-001/FR-004 supersedes 103 …" (research
  "Supersession").
- [X] T060 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108` and every
  binary of T057 and T057a GREEN. Comment-claim check (T058's and T059's comments). Commit `H5b`; `codegraph sync`.
- [X] T060a [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At `H5b`: T051 to T054a GREEN and
  every `Refusal108Precedence.Precedence_EmptyValue` instance GREEN. A Phase 5a cell RED at `H5b` goes to the orchestrator.

**Checkpoint**: US1 complete: TC 14 on both session kinds; the empty value's precedence pairs witnessed.

---

## Phase 6: User Story 2 — the peer's Reject reaches `fromAdmin`, is logged, and is checked like any frame (Priority: P1) (B65, #612; FR-008, FR-009; SC-003; owner Q2; S-R3, S-R4, S-R29, S-R30; research D9, D16; spec D-9, D-19, D-20; data-model E-1 steps 5a, 6, 13, 15, E-7, E-12; contract C-3.2, C-3.3, C-3.6, C-8.4; class rows 7, 18; C-9a pairs R1 to R9, RK, RKn)

**Goal**: an inbound Reject in Active is validated (validating sessions) and SendingTime-checked; one that passes is
logged (45, 371, 372, 373, Text's first 15 bytes and its length) by one parse on every path, delivered to `fromAdmin`
once, never to `fromApp`, consumed; a veto draws a Reject of the Reject. With no Application, or in LogonReceived, the
record and the advance only.

**Independent test**: `ctest -L 108`, plus the binaries of T066 with their filters.

### RED cells (write first)

- [X] T061 [US2] `tests/session/test_108_inbound_refusal_reasons.cpp` (class row 18; User Story 2 scenarios 1 to 3):
  `Refusal108.Tc7_InboundReject_FromAdminOnce_Logged` (Reject 35=3 at N with 45=7, 372=D, 371=54, 373=5, 58="bad side":
  the record written before `fromAdmin`, `fromAdmin` once with that message, NextNumIn N + 1 persisted, nothing written,
  Active) and `Refusal108.Tc7_InboundRejectVetoed_RejectOfReject` (a veto with `wire_required_field_missing`: Reject
  45=N, 372=3, 373=1, exactly one Reject written (contract C-3.6), NextNumIn N + 1, Active; the record asserted too). Both register an Application whose `fromApp`
  counts calls and assert it is 0. `Refusal108.InboundReject_EmptyRefusedBeforeFromAdmin` (validating and not: `373=`
  draws Reject 372=3, 371=373, 373=4, NextNumIn N + 1, no `fromAdmin`). Add the Reject-of-Reject to T020's
  kinds. **RED-first** (base: no `fromAdmin`, no record, 35=3 exempt from the gate).
- [X] T062 [US2] `tests/session/test_108_inbound_refusal_reasons.cpp` (S-R29, S-R30; C-8.4): `Refusal108.Tc7_InboundReject_LongText_PrefixAndLength` (a Text
  longer than 15 bytes: the record holds its first 15 bytes and its full length), `Refusal108InboundRejectNoDelivery.InboundReject_NoApplication_Logged`
  (TEST_P: Active with no Application, and LogonReceived: the record and the advance, nothing delivered) and
  `Refusal108InboundRejectLateParse.InboundReject_LateParseFailure_RecordFieldsAbsent` (TEST_P: no Application, the record with its fields
  absent and the session up; an Application in Active, the record then the late-parse close
  (`close_on_late_parse_failure_`, 093 contract C-3 I-4); the rig of
  `TooLowPeerLogout107.LateParseFailure_NoReset`) and `Refusal108InboundRejectRecord.InboundReject_Record_AbsentVsZeroVsNonNumeric` (S-R41; TEST_P on a
  Reject that parses: 371 and 373 absent, the record holds an empty inline string for each; 371=0 and 373=0, the number 0
  for each; 373=X, the inline "X"; contract C-8.4). The record is read through the session logger's test sink. **RED-first**
  (base: no record).
- [X] T063 [US2] `tests/session/test_108_inbound_refusal_reasons.cpp` (class row 7; User Story 2 scenario 4; C-3.3): `Refusal108.InboundReject_SendingTimeChecked`
  (an inbound Reject at N with a SendingTime outside the bound: Reject 373=10, 371=52, then the Logout, as for any other
  MsgType): **RED-first** (base: 35=3 exempt). `Refusal108.LogoutStaleSendingTime_ProcessedNoReject10` (row 7's 35=5
  half, F-5): **pin** (base: processed, no Reject 10; teeth M-18).
- [X] T064 [US2] `tests/session/test_108_inbound_refusal_reasons.cpp`. `Refusal108Stale52.Precedence_InboundRejectStale52` (TEST_P; contract C-9a pairs; teeth M-30; each TEST_P of Phase 6 has its own suite, since `Refusal108` is the `Version`-parameterised fixture, as S-R52's `Refusal108Precedence`),
  one row per pair: R1 (`…/MsgSeqNumZero`), R2 (`…/TooHigh`), R3 (`…/PossDupStage1`, an instance per base reading, the resend gap deadline's at 10c1d among them, S-R45), R4
  (`…/TooLow`), R5 (`…/TooLowPossDup`), R6 (`…/TooHighResendOutstanding`), R7 (`…/LogonReceived`), R8 (`…/Overflow`), R9
  (`…/GapDeadline`), RK (`…/KnobOff`), RKn (`…/KnobOffNoApplication`). Each sends a 35=3 with a stale 52 in its pair's
  shape and asserts the pair's "After" and "NextNumIn after". **RED-first** (base: each pair's "Today" cell), except R8,
  a **pin** (S-R53: its corrected "Today" equals its "After", `store_seqnum_overflow`, Disconnected, as E18).
- [X] T065 [US2] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C5`). Read T061 to T064 on `$B`; record kinds, reasons, counts.

### Re-pins (before the code)

- [X] T066 [US2] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The cells T012's "rows 7, 18" sub-list (known positive
  `CapiC7Witness.Row6_InboundRejectTrafficKeepsTheSessionUp`) and SC-009's recipe found, re-pinned to the inbound Reject
  being logged, delivered and checked; the cells of T012's "a 35=3 with a stale or empty 52" precedence sub-list (S-R45: base, persisted; after, Reject 10
  for a stale 52 and Reject 4 for an empty one). Each re-pin is listed with its binary and filter.

### Implementation

- [X] T067 [US2] `src/session/session.cpp` (E-1 steps 5a and 6; FR-009): the validate gate runs
  `refuse_active_frame_` then `validate_inbound_` for every MsgType but 35=5 (35=3 no longer skipped); Guard (3) checks
  every MsgType but 35=5. Guard (3)'s clock condition stays until Phase 15; its position relative to the CompID check is
  Phase 8a's. Comments: Guard (3)'s "No-reject-loop guard: Reject(35=3) and Logout(35=5) are exempt per I-5" and the gate's
  exemption name "108 FR-009 supersedes 041 FR-004 / I-5: 35=5 only".
- [X] T068 [US2] `src/session/session.cpp`, `include/fixpp/session/session.hpp`, `src/log/format_registry.cpp`
  (data-model E-7 steps 1 to 5; spec D-19, D-20): at E-1 step 13 one parse through `parse_and_dispatch_` over the inbound
  parse buffer, whose callback writes the record (one `FIXPP_SLOG` at `warn`, format string registered, within
  `k_max_args`: 45, 371 and 373 by `from_u64` when present and numeric (every byte a digit, within 64 bits; S-R54), by
  an empty `from_inline` when absent and by `from_inline` (first 15 bytes) otherwise; Text's length by `from_u64`; 372 and Text by `from_inline`) and then, in Active with an Application, returns `fromAdmin`'s answer; else success. A failed parse writes
  the record with every field absent and Text's length 0, and closes the session (the late-parse close,
  `close_on_late_parse_failure_`, 093 contract C-3 I-4) only in Active with an
  Application. A veto goes to `on_inbound_active_from_admin_failed_` (persist, then the Reject: 45 = this frame's 34,
  372=3, the mapped reason); a throw is the terminal close. Step 15: persist and return; a 35=3 never reaches `fromApp`.
  No new `co_spawn`, mutex or `replay_gate` use.
- [X] T069 [US2] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108` and every binary of T066 GREEN. Comment-claim check. Commit
  `H6`; `codegraph sync`.

- [X] T069a [US2] `tests/support/validation_test_dictionary.hpp`, `tests/session/test_validate_gate_logon_arm.cpp`,
  `tests/session/unparseable_frame_disposition_test.cpp`, `tests/session/test_108_inbound_refusal_reasons.cpp` (S-R54 (2);
  Phase 6's close-out; research D1): both XMLs of the validation test dictionary gain MsgType 3, FIX.4.2's Reject
  (RefSeqNum(45) required; RefTagID(371), RefMsgType(372), SessionRejectReason(373) with no enumeration, so D1 keeps 373
  for every reason; Text(58)), so that `ValidateGateLogonArm.Row_F_InboundReject_ValidatedLikeAnyFrame` and
  `UnparseableFrameDisposition.RejectLoop_EachFixppRejectAnswersOnePeerFrame`'s control are judged by a dictionary that
  defines the Reject: the control's well-formed Reject draws nothing, and each cell is re-pinned to what that dictionary
  answers. One new **pin**, `Refusal108.InboundReject_NoMsgType3InDictionary_Reject11`: a validating session whose
  dictionary is the same XML with its MsgType 3 removed answers a well-formed Reject at N with Reject 45=N, 372=3, 373=11,
  NextNumIn N + 1, Active (B&L discloses the unbounded Reject-11 exchange of two such sessions, T146). The census: every
  includer of the header, of `resend_gap_scene.hpp` and of `run_thread_engine_rig.hpp`, mapped through `build.ninja`
  as T066's; each cell the dictionary moves is listed with its binary and filter in the evidence file. Commit `H6b`;
  `codegraph sync`.

**Checkpoint**: US2 complete: TC 7 witnessed; TC-005's #612 narrowing can lift (Phase 16 records it).

---

## Phase 7: User Story 4 (part a) — the GapFill reaches `fromAdmin` (Priority: P2) (FR-014; S-R3; research D9; data-model E-7 "GapFill", E-1 step 11a; contract C-3.4; class rows 20, 21)

**Goal**: an in-sequence GapFill with sequence validation on reaches `fromAdmin` once before NewSeqNo is applied; a veto
draws a Reject (372=4, the mapped reason), NewSeqNo not applied, NextNumIn the GapFill's MsgSeqNum + 1, the resend state
unchanged, Active.

**Independent test**: `ctest -L 108`, plus the binaries of T073 with their filters.

### RED cells (write first)

- [X] T070 [US4] `tests/session/test_108_inbound_refusal_reasons.cpp` (User Story 4 scenarios 1 and 2):
  `Refusal108.GapFill_FromAdminOnce` (accepted: `fromAdmin` once, NextNumIn becomes NewSeqNo, as today) and
  `Refusal108.GapFillVeto_NewSeqNoNotApplied` (Reject 45=N, 372=4, the mapped reason; NextNumIn N + 1 persisted; AwaitingResend
  unchanged; Active). Add the GapFill veto Reject to T020's kinds. **RED-first** (base: no `fromAdmin`).
- [X] T071 [US4] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Row 20 pin, unmodified: `InboundSequenceResetTest.NewSeqNoBelowExpectedRejects`
  (`tests/session/test_inbound_sequence_reset.cpp`).
- [X] T072 [US4] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C6`). Read T070 and T071 on `$B`; record.

### Re-pins (before the code)

- [X] T073 [US4] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The cells T012's "row 21" sub-list found (known positive
  `tests/session/unparseable_frame_disposition_test.cpp`, "GapFill fromAdmin (sequence check off)"), each with its binary
  and filter.

### Implementation

- [X] T074 [US4] `src/session/session.cpp`: in `on_inbound_active_gap_fill_`, after the +1 persist, with sequence
  validation on and an Application registered: `fromAdmin` (parse failure and throw as E-7); a veto writes the Reject
  (372=4, the mapped reason) and returns, NewSeqNo not applied and the resend state untouched; accepted:
  `apply_inbound_sequence_reset` as today. A departure from C++ (which leaves NextNumIn at the vetoed number) is recorded
  by Phase 16.
- [X] T075 [US4] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108` and T073's binaries GREEN. Commit `H7`; `codegraph sync`.

---

## Phase 8a: User Story 3 (part a) — a wrong BeginString is answered, and the guard order is QuickFIX C++'s (Priority: P1) (B106, #738; FR-010, FR-012, FR-013 in part; SC-004; S-R8, S-R19; research D7, D8; data-model E-1 steps 4, 6, 7, E-6 steps 1, 3, 4, E-14; contract C-2.3, C-4.1, C-4.4; class row 5; C-9a pairs B1, B2, T1, T2)

**Goal**: in Active, a wrong BeginString draws a Logout naming it, an unconditional NextNumIn + 1 and the ending wait; on
a 35=5 frame the Logout is the reply, with no wait; the frame is not processed. BeginString is checked ahead of the
validate gate, SendingTime ahead of the CompID. LogonReceived keeps its silent ending. At `H8a` a present wrong CompID
keeps today's silent ending (step 7 is handed to the sub-arm in Phase 8b; S-R37's split).

**Independent test**: `ctest -L 108`, plus the binaries of T084 with their filters.

### RED cells (write first)

- [X] T076 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp` (class row 5; TC 2(i); User Story 3 scenarios
  1, 3, 4): `Refusal108.Tc2i_BeginStringMismatch_LogoutWaitDisconnect` (an Active FIX.4.4 session, a Heartbeat at N with
  `8=FIXT.1.1`: its first assertion is that the garbled-frame count did not move (quickstart §2.4, F-12); then a Logout
  whose Text names the received and the expected BeginString, no Reject, NextNumIn N + 1 persisted, the wait, the
  disconnect); `Refusal108OrderBeginString.Order_BeginStringBeforeValidation` (pair B1: a validating session, a wrong 8 and a validation
  fault the base's gate answers too: the BeginString Logout, not the gate's Reject) and its `/LogonReceived` instance (each TEST_P of Phase 8a has its own suite, as Phase 6's; instances `/Active` and `/LogonReceived`) (pair B2: the silent ending,
  nothing written, NextNumIn kept). **RED-first** (base: silent Disconnected; the order cell's base: the validate gate's
  Reject; B2's base: the gate's Reject, LogonReceived kept).
- [X] T077 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp` (S-R19): `Refusal108.Tc2i_WrongBeginStringLogout_ReplyNoWait_NotProcessed` (a Logout
  with `8=FIXT.1.1`: the BeginString Logout as the reply, NextNumIn advanced, the disconnect before the wait's bound with
  no peer Logout sent, its budget derived from `logout_disconnect_timeout_ms`; no `fromAdmin`, no `reset_on_logout`
  reset). **RED-first** (base: silent Disconnected; spurious-hit arm M-27).
- [X] T080 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp` (pairs T1, T2; User Story 3 scenario 5): `Refusal108OrderSendingTime.Order_SendingTimeBeforeCompId` (a
  stale 52 and a wrong 56, Active: Reject 10 (371=52), the Logout, the wait; consumed) and its `/LogonReceived` instance
  (Reject 10, then Disconnected with no Logout). **RED-first** (base: the silent ending).
- [X] T083 [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C7a`). Read T076, T077 and T080
  on `$B`; record kinds, reasons, counts.

### Re-pins (before the code)

- [X] T084 [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The row 5 cells of T012's "rows 5, 6"
  sub-list (known positive `tests/capi/inbound_frame_dispositions_c7_witness_test.cpp`'s BeginString-mismatch comment),
  re-pinned to the Logout, the wait and the disconnect (a C observer reads `fixpp_session_is_established` true during
  the wait); and every hit of that sub-list, or of the "precedence pairs' later steps" sub-list, whose frame also
  carries a stale or unusable 52 with a wrong CompID (pairs T1, T2's shape, which T085's reorder moves to Reject 10),
  in Active and LogonReceived. Each re-pin is listed with its binary and filter.

### Implementation

- [X] T085 [US3] `src/session/session.cpp` (data-model E-1; research D7; FR-012): in `on_inbound_active_`, the
  BeginString check (step 4) moves ahead of the validate gate and step 5b; Guard (3) (step 6) runs ahead of the CompID
  check (step 7) and 105's ending-response test (step 8); in Active step 4 hands the frame to the identity sub-arm, in
  LogonReceived it keeps the silent ending (C-4.4); step 7 keeps today's silent ending until T085a. The "T056 (US5)
  guard-precedence ordering" comment names "108 D7 supersedes …", and 028 S1/C1's silent-Disconnected comment names
  FR-010.
- [X] T086 [US3] `include/fixpp/session/session.hpp`, `src/session/session.cpp` (data-model E-6 steps 1, 3, 4; E-14):
  the sub-arm *(proposed `on_inbound_active_identity_refused_`)* with its kind `begin_string`: step 1 advances NextNumIn
  at the expected number whatever 34 says, every MsgType, through `check_inbound`, `note_inbound_advance_` and the
  persist; step 3 `send_ending_logout_`, which gains the identity flag, with the Text E-6 gives; step 4 the R-2 Logout
  arming the wait with `ending_wait_state`'s identity flag *(set where the identity Logout arms the wait, reset by every
  new ending write, read only while the wait is armed after Active; S-R55 (6))*, or
  for 35=5 the reply with no wait. Step 0a's claim, the CompID kinds and step 2 are T086a's; the window reads (steps 0,
  1b and the pre-leaf reads) are Phase 9's. Re-read T013 for `Session`.
- [X] T087 [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108`, `-L 105`,
  `-L 107` and T084's binaries GREEN, and the binaries of the row-6 hits of T012's "rows 5, 6" sub-list GREEN, each with
  its filter, unmodified (T084a re-pins them in Phase 8b). Comment-claim check. Commit `H8a`; `codegraph sync`.

### Phase 8a's close-out (S-R55)

- [X] T087b [US3] `tests/session/test_validate_gate_logon_arm.cpp` (S-R55 (1); S-R54 (2)): the frame of
  `ValidateGateLogonArm.Row_F_InboundReject_ValidatedLikeAnyFrame` becomes a valid Reject (RefSeqNum(45) present, no
  Price(44)), which draws nothing: no frame written, NextNumIn advanced, Active; **pin** (base: 35=3 exempt, nothing
  written). The frame it carried (no 45, Price(44)) moves to a new cell,
  `ValidateGateLogonArm.Row_F_InvalidInboundReject_Reject2Naming44` (Reject 45=2, 371=44, 372=3, 373=2, Active);
  **RED-first** (base: nothing written).
- [X] T087c [US3] `tests/session/test_105_connection_close.cpp` (S-R55 (4); 105 contract C-1.a):
  `ConnectionClose105.EngineStopRacesEndingClose_OneClose` re-designed so that it reaches its race: `Engine::stop()` is
  started from `onLogout`, which the ending's Disconnected edge calls inside the frame, so the stop is in flight before
  the pump has taken the ending's latch and closed the connection. The ending is the silent one a MsgSeqNum(34) of 0
  draws (the pump's close: a pump-delivered frame's ending is closed by the pump, never by the session's close frame).
  The cell asserts that the stop began once, that the connection was still open there, that the role loop still had
  the connection published when the stop's body began (`engine_test_access::live_transport_published`), that the stop
  returned and that the peer's read ended in EOF. A regression cell of 105 C-1.a (base and head: GREEN). Its non-vacuity arm: with the
  stimulus T084 replaced (a wrong BeginString, which at the head ends no session at the frame) it reads RED at the
  head. A dedupe mutant that reddens it is recorded in the evidence file, or that none does.
- [X] T087d [US3] `tests/session/test_108_inbound_refusal_reasons.cpp` (S-R55 (7); contract C-4.1; teeth M-10):
  `Refusal108Tc2iAdvance.Tc2i_BeginStringMismatch_AdvancesWhatever34And35` (its own suite, as Phase 8a's TEST_Ps;
  instances `/SequenceResetAtN` (a Reset-mode SequenceReset at N), `/HeartbeatAboveN` (a Heartbeat at N + 5) and
  `/HeartbeatBelowN` (a Heartbeat at N - 1), each with 8=FIXT.1.1 on a FIX.4.4 session: the BeginString Logout alone,
  NextNumIn N + 1, the wait armed (Active)). `consume_rejected_seqnum_`'s rule keeps N for the first, and
  `check_inbound` of the frame's 34 keeps N for the other two. **RED-first** (base: silent Disconnected, NextNumIn kept).
- [X] T087e [US3] `tests/capi/inbound_frame_dispositions_c7_witness_test.cpp` (S-R55 (9); contract C-4.1; T084's C
  observer): `Capi108.InRangeBeginStringMismatch_IdentityLogoutWhileEstablished` (a C-ABI FIX.4.4 initiator in Active;
  the peer writes a NewOrderSingle at 2 with 8=FIXT.1.1 and a row ClOrdID: the peer reads a Logout whose Text is
  "Incorrect BeginString: received FIXT.1.1, expected FIX.4.4", within `logout_disconnect_timeout_ms`;
  `fixpp_session_is_established` reads true after it; the receive callback did not see the row; the peer's read then
  ends in EOF). **RED-first** (base: no Logout; the session ended at the frame).
- [X] T087f [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C7a2`). Read T087b to T087e
  on `$B` (T087c also at the head with its non-vacuity arm, and its mutant arm on `$M`); at the head, each GREEN.
  Comment-claim check. `codegraph sync`.

---

## Phase 8b: User Story 3 (part a, continued) — a present wrong CompID is answered, and the identity arm claims a pending mark (Priority: P1) (B106, #738; FR-011, FR-013 in part; SC-004; S-R8, S-R19, S-R20, S-R22, S-R27; research D8; spec D-14, D-16; data-model E-1 step 7, E-6 steps 0a to 4, E-14; contract C-4.2, C-4.3's last sentence; class row 6)

**Goal**: in Active, a present wrong CompID draws Reject 9 (371 = 49 or 56) then a Logout and the wait; on a 35=5 frame
the Logout is the reply, with no wait; the frame is not processed. The identity arm, for both kinds, claims a pending
too-high mark at its entry and hands the claim and its receipt to the Logout.

**Independent test**: `ctest -L 108`, plus the binaries of T084a with their filters.

### RED cells (write first)

- [X] T078 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp` (class row 6; TC 2(k); User Story 3 scenario 2): `Refusal108.Tc2k_CompIdMismatch_Reject9With371_Logout`
  (`check_comp_id` on, a Heartbeat at N with a wrong 49: Reject 45=N, 371=49, 372, 373=9, Text "CompID problem", NextNumIn
  N + 1, then a Logout whose Text names the field and the received value, the wait, the disconnect),
  `Refusal108.Tc2k_BothWrong_371Is49` and `Refusal108ClaimsMark.IdentityLogout_ClaimsPendingMark` (FR-013: a pending too-high mark is
  claimed by the identity Logout; its owed outcome rides with it, 107 R27/R28; a CompID and a BeginString instance, since
  T086a's step 0a claims for both kinds). Add Reject 9 to T020's kinds.
  **RED-first** (base: silent Disconnected).
- [X] T079 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108.Tc2k_Logout_Reject9_ReplyNoWait_NotProcessed` (a Logout with a wrong CompID:
  Reject 9, the reply Logout, the disconnect with no wait; budget as T077) and
  `Refusal108Tc2kNotConsumed.Tc2k_SequenceResetAndLogon_NotConsumed` (TEST_P over a GapFill, a Reset-mode SequenceReset and a 35=A at N
  with a wrong 56: Reject 9, the Logout, NextNumIn kept; S-R27). **RED-first** (base: silent Disconnected; M-27).
- [X] T081 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp` (spec D-14, S-R20): `Refusal108.Identity_AdvanceWakesBound_Reject9ThenOneLogout` (a
  pending too-high mark whose number the identity advance passes, a store whose persist suspends: one Reject 9, one Logout,
  the bound acknowledges nothing) and `Refusal108.Identity_ClaimHoldsReceipt_CloseWaitsForReset` (`reset_on_logout` on, an
  unvetoed pending mark, a CompID failure, `close()` begun during the arm's suspension: `close()` waits for the reset) [narrowed by S-R56: not a terminal `close()` begun before the identity Logout has its MsgSeqNum, which writes nothing further and owes nothing; contract C-4.3].
  The suspending store is `HoldingStore`'s pattern (`tests/session/test_536_close_and_logout_wait.cpp`). **RED-first**
  (base: silent Disconnected, no reset).
- [X] T082 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp` (C-4.3's last sentence; research R4; S-R55 (10)):
  `Refusal108DoesNotFit.IdentityLogout_DoesNotFit_StillDisconnected`, two instances. CONFIGURED CompIDs long enough that the
  BeginString identity Logout cannot be built while the Logon still fits, and a wrong BeginString: nothing written,
  NextNumIn N + 1 persisted (the arm ran), the session ends Disconnected; **RED-first** (base: silent Disconnected,
  NextNumIn kept). A RECEIVED SenderCompID(49) long enough that the
  CompID identity Logout's Text does not fit: Reject 9 written (it fits), then the Logout's build failure ends the
  session Disconnected, NextNumIn N + 1, the frame not counted as garbled; **RED-first** (base: silent Disconnected,
  nothing written). "(Disconnected, event)" in S-R55 (10) is read as Disconnected: no state-change event type exists.
  It covers the build-failure exit plan IX §1 names. (A CompID kind on long configured CompIDs writes its Reject 9
  through the inbound reply slot, so only the BeginString kind writes nothing.)
  Each TEST_P of Phase 8b has its own suite, as Phase 8a's: `Refusal108ClaimsMark` (instances `/CompId`, `/BeginString`),
  `Refusal108Tc2kNotConsumed` (`/GapFill`, `/SequenceReset`, `/Logon`), `Refusal108DoesNotFit` (`/ConfiguredCompIds`,
  `/ReceivedCompId`).
- [X] T083a [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C7b`). Read T078, T079, T081
  and T082 on `$B`; record kinds, reasons, counts.

### Re-pins (before the code)

- [X] T084a [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The row 6 cells of T012's "rows 5, 6"
  sub-list, re-pinned to Reject 9, the Logout, the wait and the disconnect. Cells that pin an absorption inside a wait
  armed from Active (`LogoutWait105.Absorbed_CompIdMismatch_ThenAppMessageAndPeerLogout`, in T017's list) stay
  unmodified: they are pins. Each re-pin is listed with its binary and filter.

### Implementation

- [X] T085a [US3] `src/session/session.cpp` (data-model E-1 step 7; FR-011): in Active, step 7 hands the frame to the
  identity sub-arm; in LogonReceived it keeps the silent ending (C-4.4). 028 S1/C1's silent-Disconnected comment names
  FR-011 too.
- [X] T086a [US3] `include/fixpp/session/session.hpp`, `src/session/session.cpp` (data-model E-6 steps 0a to 4; E-14):
  the sub-arm's kinds `sender_comp_id` and `target_comp_id` (49 when both); step 0a, for every kind, claims a pending
  too-high mark synchronously (`claim_peer_logout_none_`, `record_owed_claim_`) and takes the pending receipt owner for
  an unvetoed moved claim under `reset_on_logout`; the exit rule releases both (`drop_owed_claim_unless_in_flight_`);
  step 1 for a CompID kind is `consume_rejected_seqnum_`, never 35=4 or 35=A; step 2 (CompID) the shaped Reject 9; step
  3's `send_ending_logout_` gains a parameter carrying the arm's claim and receipt (it does not re-claim), with the Texts
  E-6 gives. Re-read T013 for `Session`.
- [X] T087a [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108`, `-L 105`,
  `-L 107` and T084a's binaries GREEN. Comment-claim check. Commit `H8b`; `codegraph sync`.

---

## Phase 9: User Story 3 (part b) — the identity Logout's wait, and absorption while fixpp's own Logout is on the wire (Priority: P1) (FR-013; S-R18, S-R26, S-R28, S-R31, S-R32; spec D-21; data-model E-1 step 3a, E-6 steps 0, 1b, 2, 3 and "The identity wait's end", E-14; contract C-4.3)

**Goal**: the identity Logout's wait ends at the first peer Logout (processed as LogoutSent's confirming Logout when its
identity is correct, unprocessed when wrong) or at its bound; an identity failure while fixpp's own Logout is on the wire
is absorbed, NextNumIn kept; 107's other waits keep their rules.

**Independent test**: `ctest -L 108`, `-L 105`, `-L 107`.

### RED cells (write first)

- [X] T088 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108IdentityWaitWrong.IdentityWait_WrongIdentityLogout_EndsUnprocessed`
  (TEST_P over waits armed by a BeginString and by a CompID failure; after the identity Logout, a peer Logout with the
  wrong BeginString, with a wrong CompID, and, with `check_comp_id` on, without 56; each also off NextNumIn and with 34=0;
  each ends the wait at once with no `fromAdmin`, no reset under `reset_on_logout`, nothing written, NextNumIn kept; its
  budget derived from `logout_disconnect_timeout_ms`). **RED-first on its precondition** (rows 5 and 6: the identity
  Logout is written; base: the identity failure ended the session silently); a control for step 3a, teeth M-33, M-37.
- [X] T089 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108IdentityWaitCorrect.IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent` (TEST_P over
  the two arming failures, `reset_on_logout` on and off, the frame classes, plus a BeginString-armed wait with
  `check_comp_id` off and a peer Logout without 56: a correctly identified peer Logout at NextNumIn ends the wait at once,
  `fromAdmin` once, the reset only with the knob on, NextNumIn not advanced; 34=0: no `fromAdmin`, no reset; 43=Y below
  NextNumIn: the reset, no `fromAdmin`; a veto: no reset, no Reject). **RED-first on its precondition**; a control for
  step 3a, teeth M-33, M-36.
- [X] T090 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp` (S-R32; 104 DQ-14, 107 R13): `Refusal108.SendingTimeWait_WrongCompIdLogout_Absorbed`
  (107's wait after Guard (3)'s Logout: a wrong-CompID peer Logout is absorbed, the wait runs to its bound) and
  `Refusal108.LogoutSent_WrongCompIdConfirmingLogout_Processed` (LogoutSent: it confirms `close()`'s Logout, `fromAdmin` and
  the reset under the knob). **pin** (base: absorbed; processed).
- [X] T091 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp` (C-4.3; contract C-9a recipe step 5(b)): `Refusal108.IdentityFailureDuringWait_Absorbed` (a
  wait armed from Active) and `Refusal108.Identity_GiveUpLogoutInFlight_Absorbed` (the liveness give-up's Logout write held
  by a store whose persist suspends): each sends its frame at NextNumIn and asserts nothing written and NextNumIn and its
  persisted value unchanged. **control** (base: absorbed through `end_session_silently_`; teeth M-11).
- [X] T092 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108CloseLogoutInFlight.Identity_CloseLogoutInFlight_Absorbed` (TEST_P: a wrong BeginString and a
  wrong 56, each on a Heartbeat at NextNumIn and on a Logout, while `close()`'s phase-1 Logout is held in flight by a store
  whose persist suspends, window (b3); asserted before the store is released: nothing written, NextNumIn kept, no
  Disconnected at the frame, and for the Logout no `fromAdmin` and no reset with `reset_on_logout` on; then the close's
  own ending). **RED-first** (base: Guard (2)'s `end_session_silently_` records Disconnected at the frame; teeth M-23).
  Its post-persist instances (the frame first, its advance's persist suspended, `close()` begun then): wrong 56, no Reject
  9 and no identity Logout, a **control**; wrong BeginString, no identity Logout and no Disconnected at the frame,
  **RED-first** (base: the silent ending at the frame); teeth M-44 for both.
  S-R55 (8): its wrong-BeginString Heartbeat instance in window (b3) is the cell that reaches H8a's interim advance; it
  asserts NextNumIn and its persisted value, and is read RED at `H8b` as well as on `$B`.
  On `$B` both post-persist instances fail at their setup (the base's silent ending makes no persist to hold), and the
  wrong-56 one is RED at `H8b` (Reject 9 written after close()'s Logout): both are **RED-first** (on `$B`, on their
  precondition), teeth M-44; the "control" label above does not hold against source.
  Each TEST_P of Phase 9 has its own suite, as Phase 8a's: `Refusal108IdentityWaitWrong` (instances
  `<Arming>Armed_<Wrong>_<Seq>`), `Refusal108IdentityWaitCorrect` (`<Arming>Armed_<Class>_Knob<On|Off>` and
  `BsArmed_CheckCompIdOff_No56_AtN_KnobOff`), `Refusal108CloseLogoutInFlight` (`BeginStringHeartbeat`, `BeginStringLogout`,
  `CompIdHeartbeat`, `CompIdLogout`, `PostPersistCompId`, `PostPersistBeginString`).
- [X] T093 [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C8`). Read T088 to T092 on `$B`; record kinds, reasons, counts.
- [X] T093a [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Re-pins (before the code). Every cell that
  sends a wrong BeginString or a present wrong CompID while `close()`'s phase-1 Logout is in flight and asserts the
  Disconnected Guard (2) records at the frame (known positive
  `ConnectionClose105.InsideClose_EndingDuringItsLogoutStore_NoSecondClose`, `tests/session/test_105_connection_close.cpp`):
  a cell whose subject is that ending keeps it through a silent ending 108 keeps (a MsgSeqNum(34) of 0, as T084's
  re-targets); a cell whose subject is the identity check is re-pinned to the absorption. Each is listed with its
  binary and filter.

### Implementation

- [X] T094 [US3] `src/session/session.cpp` (data-model E-6 steps 0, 1b, 2, 3; FR-013; S-R28): the identity sub-arm
  reads `own_logout_on_the_wire_()` at its entry (holding: absorb, NextNumIn kept, return), after its persist (step 1b:
  holding, stop with nothing written), as the last statement before the Reject leaf's call (step 2) and before
  `send_ending_logout_` (step 3). No read follows a leaf's `assign_outbound` (data-model E-15 "Why no read follows").
- [X] T095 [US3] `src/session/session.cpp`, `include/fixpp/session/session.hpp` (data-model E-1 step 3a, E-6 "The identity
  wait's end", E-14's `on_inbound_logout_sent_` row): a new step ahead of the BeginString check, keyed on the wait's
  identity flag and 35=5. It checks the received views of 8 (and 49, 56 with `check_comp_id` on). Correct: the receipt
  held, `classify_received_logout`'s frame class, `fromAdmin` by class before Disconnected, `resolve_ending_wait_`,
  `record_disconnected_unless_already_`, the reset point under `reset_on_logout` unless the class withholds it or a veto
  (which writes no Reject); a throw returns `app_callback_threw`; a late parse failure closes (`close_on_late_parse_failure_`, 093 contract C-3 I-4); NextNumIn not
  advanced; no SendingTime or 122 check. Wrong: `resolve_ending_wait_`, Disconnected, nothing else. Whether the class logic
  is shared with `on_inbound_logout_sent_` or duplicated is the implementer's choice; its outcome per class is not.
- [X] T096 [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108`, `-L 105`, `-L 107`, `-L 104` GREEN. Comment-claim check. Commit
  `H9`; `codegraph sync`.

### Phase 9's close-out (S-R56)

- [X] T096a [US3] `tests/session/test_108_inbound_refusal_reasons.cpp` (S-R56 (1); contract C-4.3):
  `Refusal108TerminalCloseInPersist.Identity_TerminalCloseDuringAdvancePersist_WritesNothing` (its own suite, as Phase
  8a's TEST_Ps; `reset_on_logout` on, an unvetoed too-high mark pending, a Heartbeat at N with 49=XX, the identity arm's
  advance persist held). `/TerminalClose`: `close(terminal)` begun during the hold; asserted after the release:
  nothing written, the store's NextNumOut unchanged and its NextNumIn N + 1 (the advance stands), no reset, `close()`
  returned and not before the release; **RED-first** (base: on its precondition, the silent ending makes no persist to
  hold; at `H9`'s code: Reject 9 written after `close()`'s Disconnected). `/NoClose`: the same window with no close,
  Reject 9 then the identity Logout and the claim's reset once; **control** (the arm runs in the window). Teeth M-56.
- [X] T096b [US3] `tests/session/test_105_connection_close.cpp` (S-R56 (3); T087c):
  `ConnectionClose105.EngineStopRacesEndingClose_OneClose`'s precondition is deterministic through `onLogout`: the
  stop's coroutine begins inside it, inside the frame, before the pump can exit and the role loop unpublish (`co_spawn`
  on the io_context's executor dispatches, and `onLogout` runs inside that io_context's run). The cell asserts that it
  began there (`body_inside_hook`) and that `live_transport_published` read there is true, both with ASSERT after the
  rig's stop (an assertion before the engine has stopped aborts in `~Engine`). Read with `--gtest_repeat=50`,
  uncontended and under one busy loop pinned per core; the non-vacuity arm re-read (rc 1, no abort).
- [X] T096c [US3] `include/fixpp/session/session.hpp`, `src/session/session.cpp` (S-R56 (1); data-model E-6 steps 1b
  and 3, E-15): S-R56's read, whether the session has recorded Disconnected (`disconnected_recorded_()`), alongside
  `own_logout_on_the_wire_()` at the identity arm's reads after its own suspensions (step 1b, after the persist; step
  3's, after Reject 9's write and before `send_ending_logout_`); holding, the arm writes nothing further, drops the owed
  record (`drop_owed_claim_unless_in_flight_`) and releases the receipt. Not in a shared leaf: every Reject leaf also
  serves writers outside 108 (B51's class, S-R56) and 107's owed-claim Rejects, which `close()` and the reply Logout's
  writer write after Disconnected by design. The arm's comment on the receipt states S-R56's exception.
- [X] T096d [US3] Phases 12a to 12d (S-R56 (1), "alongside FR-025's own-Logout check"): T121 to T124 also read S-R56's
  predicate at each read they make after the site's own suspension and as the last statement before the site's leaf;
  each sub-case of their TEST_P whose site suspends before its write gains a terminal-close instance (the site's persist
  held, `close(terminal)` begun there: nothing written after the release), RED-first at the code before the read, with
  M-56's arm for that site.
- [X] T096e [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C8b`); read T096a on `$B` and
  at `H9`'s code, and T096b's runs. Commit `H9b` (T096c); at the head `ctest -L 108`, `-L 105`, `-L 107` GREEN. The
  B51 issue gains a comment with a reproduction of the same class on a pre-existing writer, read on `$B`. Comment-claim
  check. `codegraph sync`.

---

## Phase 10: User Story 3 (part c) — an absent CompID draws Reject 1 and the session stays up (Priority: P1) (FR-026; S-R33, S-R34; spec D-22; data-model E-1 step 5c, E-16; contract C-4.5; class row 6a; C-9a pair A)

**Goal**: a frame without 49 or 56, in Active or LogonReceived, on every session, whatever `check_comp_id`, any MsgType
(35=5 included), draws Reject 1 naming the absent tag (49 first), consumed per rule C, not processed, the session up;
both session kinds write the same Reject.

**Independent test**: `ctest -L 108`, plus the binaries of T101 with their filters.

### RED cells (write first)

- [X] T097 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108AbsentCompId.AbsentCompId_Reason1_StaysUp`
  (TEST_P: 49 absent, 56 absent, both; a Heartbeat, a NewOrderSingle, a Logout; `check_comp_id` on and off; with and
  without a validator; Active and LogonReceived. Each asserts Reject 1 with 371 = the absent tag (49 when both), 45, 372,
  NextNumIn per rule C, no `fromAdmin` or `fromApp`, the session up, and that the two session kinds wrote byte-identical
  Rejects, 52 aside). Add Reject 1 to T020's kinds. **RED-first** for the sessions without a validator and for
  35=5 on both kinds (base: `check_comp_id` on, silent Disconnected; off, processed); the validating non-Logout instances
  are **pins** (base: the gate's Reject 1, E-16). Its own suite; instances
  `<No49|No56|No49No56>_<Msg>_<CheckOn|CheckOff>_<Validating|NonValidating>_<Active|LogonReceived>`; a non-validating
  instance also runs its validating twin on the same frame and compares the two Rejects with 52 and 10 taken out.
- [X] T098 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108.AbsentCompId_EmptyCompIdLogout_Reject9` (a Logout with `56=` present
  and empty: row 6's Reject 9 and the reply Logout, not row 6a's 1). **RED-first on its precondition** (row 6's reason;
  base: silent Disconnected); a control for step 5c's presence test, teeth M-39.
- [X] T099 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108PrecedenceAbsentCompId.Precedence_AbsentCompId` (TEST_P, one row per C-9a cell marked `A`, each with
  `check_comp_id` on and off, LogonReceived for row 17; for a 35=5 row a validating instance too; each asserts pair A's
  "After": Reject 1, not processed, the session up; past the resend gap deadline that deadline's Logout; at overflow E18's
  ending). **RED-first** (base: `check_comp_id` on, Guard (2)'s silent ending; off, the row's own answer; teeth M-38,
  M-40), except `GapDeadline`, `PossDupStage1GapDeadline` and `Overflow` with `_CheckOff_NonValidating`, **pins** (S-R57
  (6): the row's own answer equals pair A's "After"). Its own suite, as Phase 8a's TEST_Ps; instances `<Row>_Check<On|Off>_<Validating|NonValidating>`. Row 8 (105's
  and 107's ending response) is not a row here: its frame arrives with fixpp's own Logout on the wire, so its "After" is
  FR-025's, the rows of pairs W8 and W9 (T118).
- [X] T100 [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C9`). Read T097 to T099 on `$B`; record kinds, reasons, counts.

### Re-pins (before the code)

- [X] T101 [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Row 6a's census (quickstart C-3, not a grep): in `$M` at `H9`, apply step 5c, build the touched
  session and capi binaries, run them, and list every cell that fails having sent a frame without 49 or 56. Prove the run
  can report: seed one cell in `$M` that omits 56 on a session without a validator; the run must list it. Revert `$M`.
  In `$T`, re-pin each listed cell (a frame-builder fix where the omission was accidental, or the new answer where it was
  the point), each with its binary and filter.

### Implementation

- [X] T102 [US3] `src/session/session.cpp` (data-model E-1 step 5c, E-16): in `on_inbound_active_` after steps 5a and
  5b and before Guard (3), on every session, in Active and LogonReceived, any MsgType, whatever `check_comp_id`:
  `!hdr.sender_comp_id_present` names 49, else `!hdr.target_comp_id_present` names 56; the `validate_failed` slow path
  with reason 1 and Text "Required tag missing" (the resend gap deadline first, rule C, the shaped Reject). Step 7 now
  judges a present value only. Step 3a still runs first.
- [X] T103 [US3] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108` and T101's binaries GREEN. Comment-claim check. Commit
  `H10`; `codegraph sync`.

**Checkpoint**: US3 complete: TC 2(i), 2(k) and 14b answered; the identity wait and the absorption windows hold.

---

## Phase 11: User Story 4 (part b) — PossDup stage 1 tells absent, empty and unparseable apart (Priority: P2) (B65, #684; FR-016, FR-017; S-R4; spec D-11; research D11; data-model E-3's presence bits, E-8; contract C-6; class rows 9, 10, 11, 12; C-9a pairs S1 to S5)

**Goal**: OrigSendingTime(122): absent → 1, empty → 4, unparseable → 6; with a parseable 122, SendingTime(52): absent →
1, empty → 4, unparseable or out of range → 6; read from the presence bits, never from `first_empty_tag`; consumed; for a
Logout no reply, no `fromAdmin`, no reset, the session Active. Arms C (absent 122) and D (122 later than 52) unchanged.

**Independent test**: `ctest -L 108`, plus `session_inbound_poss_dup_validation` and T109's binaries.

### RED cells (write first)

- [X] T104 [US4] `tests/session/test_108_inbound_refusal_reasons.cpp` (class row 10; User Story 4 scenario 4):
  `Refusal108.PossDup_Malformed122_Reason6` (**RED-first**, base: 1), `Refusal108.PossDup_Empty122_Reason4` (an empty 122
  on a PossDup Logout; **RED-first**, base: 1, empty read as absent) and
  `Refusal108.PossDupLogout_EarlierEmptyField_Empty122_Reason4` (`58=` before an empty 122, so `first_empty_tag` names 58;
  **RED-first**, base: 1; teeth M-34).
- [X] T105 [US4] `tests/session/test_108_inbound_refusal_reasons.cpp` (class row 12; User Story 4 scenario 3): `Refusal108.PossDupLogout_Unparseable52_Reject6_StaysActive`
  (a Logout at N, 43=Y, a valid 122, `52=20261301-99:99:99`: Reject 45=N, 372=5, 371=52, 373=6, NextNumIn N + 1, no
  Logout written, no `fromAdmin`, no reset, Active), `Refusal108.PossDupLogout_Empty52_Reject4`,
  `Refusal108.PossDupLogout_Absent52_Reason1` and `Refusal108.PossDupLogout_EarlierEmptyField_Empty52_Reason4` (teeth M-34).
  Add the 6 Rejects naming 52 and 122 to T020. **RED-first** (base: falls through, processed as a Logout).
- [X] T106 [US4] Pins, unmodified (`tests/session/test_inbound_poss_dup_validation.cpp`): row 9's
  `PossDupValidationTest.ArmC_MissingOrigSendingTime` and row 11's `PossDupValidationTest.ArmD_OrigSendingTimeAfter52`.
- [X] T107 [US4] `tests/session/test_108_inbound_refusal_reasons.cpp` (as T105): `Refusal108PrecedencePossDup52.Precedence_PossDupLogoutUnparseable52` (TEST_P; teeth M-16's
  second arm), one row per pair: S1 (`…/TooLow`, validation on and off), S2 (`…/TooHighResendOutstanding`, a mark, a
  T = 0 and a mark-pending instance, S-R45), S3 (`…/Overflow`), S4 (`…/GapDeadlineAbove`), S5 (`…/KnobOffAbove`); each asserts its pair's "After" and
  "NextNumIn after". **RED-first** (base: each pair's "Today" cell), except S3, a **pin** (S-R53: its corrected
  "Today" equals its "After", `store_seqnum_overflow`, Disconnected, as E18).
- [X] T108 [US4] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C10`). Read T104 to T107 on `$B` (the pins in
  `session_inbound_poss_dup_validation` with their filter); record kinds, reasons, counts.

### Re-pins (before the code)

- [X] T109 [US4] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The cells T012's "row 10" (known positive
  `AdminEmitToAdminCoverageTest.Reject_021RC1_Malformed122`) and "row 12" (known positive
  `PossDupValidationTest.AdminPossDup_OutOfRangeSendingTime_FallsThrough`) sub-lists found, and the cells of T012's "a PossDup Logout with an unusable 52" precedence sub-list (S-R45: base, stage 1 falls through
  and the Logout is processed; after, Reject 1, 4 or 6 naming 52), each re-pinned with its binary and filter.

### Implementation

- [X] T110 [US4] `src/session/session.cpp` (data-model E-8): `on_inbound_active_poss_dup_` per E-8's table, absent and
  empty read from `orig_sending_time_present` / `sending_time_present` with their views; each refusal consumed (never 35=A)
  and one Reject; for a Logout no reply, no `fromAdmin`, no reset, Active. The 52 leg's gap-deadline precedence is Arm C's
  (pair S4). Comments: "108 FR-017 supersedes 021 RC#1" and Arm D's fall-through comment (research "Supersession").
  FR-025's reads in these branches are Phase 12d's.
- [X] T111 [US4] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108`, `session_inbound_poss_dup_validation` and T109's binaries
  GREEN. Comment-claim check. Commit `H11`; `codegraph sync`.

**Checkpoint**: US4 complete; L-509-1 can close (Phase 16).

### Phases 10 and 11's close-out (S-R57, S-R58)

- [X] T111a [US3] `tests/session/test_563_564_callback_send.cpp`, `tests/capi/group_cursor_shell_arena_exhaustion_capi_test.cpp`,
  `tests/capi/inbound_frame_dispositions_capi_support.hpp` (S-R57 (1)): the cells T101's census found outside T016's set. The
  13 of `session_563_564_callback_send` used another BeginString only to reach a silent ending: re-target to MsgSeqNum 0
  (Guard (4)), the 12 `CallbackSend` cells renamed `OnLogoutAfterMsgSeqNumZeroStartsClose_*`. The capi cell's frame is padded
  with empty fields, which FR-004 answers before any parse: its filler is `2=x`, S-R53's form. Both binaries join T016's set;
  every binary that includes the edited support header runs whole; the re-targeted cells are read on `$B`.

---

## Phase 12a: No Reject once fixpp's own Logout is on the wire — the validate gate's slow path (FR-025; S-R18, S-R21, S-R28; spec D-15; data-model E-15; contract C-3.7, C-9a dimension (b) and pairs W1, W3 to W9)

**Goal**: every 108 IN site reads `own_logout_on_the_wire_()` at its entry, after each of its own suspensions, and as the
last statement before its Reject leaf's call; holding, it writes no Reject (nor BusinessMessageReject), its other effects
standing; Guard (3)'s site calls no ending either (D-23). S-R56 (T096d): each read after the site's own suspension, and
the last read before its leaf, also tests whether the session has recorded Disconnected. CONFORMS rows' writers are
unchanged (follow-up F-7). Each task
carries the story of the site it reads at. Phases 12a to 12d take one site each (S-R37's split, by the sites
T121 to T124 read at); each keeps its cells before its fix and ends GREEN at its own `H12a` to `H12d`; T125's
re-derivation is the last task of Phase 12d.

**Independent test**: `ctest -L 108`.

### RED cells (write first)

The windows are C-9a recipe step 5(b)'s: (b1) a wait armed from Active (an R-2 ending's Logout written first); (b2) the
liveness give-up's Logout write held by a store whose persist suspends; (b3) `close()`'s phase-1 Logout held the same way
(`HoldingStore`'s pattern), in Active and, where a sub-case says so, LogonReceived. Re-derive them from
`git grep -n 'logout_in_flight_ = true' -- src/session` first (known positive: the write in `run_logout_phase1`). Every
sub-case asserts no Reject and no BusinessMessageReject reaches the store or the transport while the window's write is
held.

- [X] T112 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108OwnLogoutOnWire.OwnLogoutOnWire_NoReject` (TEST_P
  over E-15's sites × each window; created here, extended by T113, T112a, T113a, T115 and T115a), the validate gate's
  sub-cases: a validating session's empty Int field (base: Reject 5 written); row 3's two-MsgType frame (base: Reject 13
  or 14 written) — **RED-first**; the empty value on a session without a validator (base: no arm) — **control** (teeth
  M-25). `Refusal108.RejectNumberedBeforeLogout_CloseDuringStore` (a validating session's empty Int field draws a Reject
  whose store suspends; `close()` begins during that suspension: the Reject's 34 is below the Logout's and reaches the
  transport first) — **pin** (base: the same order; teeth M-32).
- [X] T114 [US3] `tests/session/test_108_inbound_refusal_reasons.cpp`, the same TEST_P, the US3 sub-case: an absent 56 (step 5c; base: Guard (2)'s silent ending, nothing
  written) — **control** (teeth M-25).
- [X] T116 [US1] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108PrecedenceOwnLogoutOnWire.Precedence_OwnLogoutOnWire` (TEST_P over pair, row, window and timing; contract
  C-9a "Dimension (b)'s witnesses"), the rows at 108's empty-value and gate sites: W1 (`…/EmptyValueWrongCompId`), W3
  (`…/MismatchedTestReqId`), W4 (`…/EmptyValueStaleSendingTime`), W5 (`…/EmptyValueMsgSeqNumZero`), W6
  (`…/EmptyValuePossDupOrigSendingTimeLater`), W7 (`…/EmptyValueTooLow`). Each row asserts, while the window's write is
  held, no Reject or BusinessMessageReject, no Disconnected at the frame, for a Logout no `fromAdmin` and no reset, and
  NextNumIn and its persisted value as its pair says; after the release, the window's own ending. Timing (i) rows:
  **RED-first** (base: the pair's "Today" cell); timing (ii) rows (where the pair names them): **control** (teeth: the
  branch's post-suspension mutant arm, M-41a, M-41b).
- [X] T118 [US3] Same TEST_P, the step 5c rows: W8 (`…/AbsentCompIdCheckOn`) and W9 (`…/AbsentCompIdCheckOff`, one
  row per C-9a cell marked "W: W9" and per window its reading names). Kinds as T116 (teeth M-41c).
- [X] T120 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C11a`). Read T112, T114, T116
  and T118 on `$B`; record each sub-case and row with its window, timing, kind and base reading.

### Implementation (one site per task; not in the shared leaves)

- [X] T121 [US1] `src/session/session.cpp`: `on_inbound_active_validate_failed_` (steps 5a, 5b, 5c and row 3's
  `refuse_active_frame_` refusals) reads the predicate at entry, after `consume_rejected_seqnum_`'s persist, and as the
  last statement before the Reject leaf's call; holding, no Reject, the consume standing, the resend gap deadline's
  ending kept.
- [X] T121a [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108`, `-L 105`,
  `-L 107` GREEN, the sub-cases and rows of T112, T114, T116 and T118 among them. Comment-claim check. Commit `H12a`;
  `codegraph sync`.

---

## Phase 12b: No Reject once fixpp's own Logout is on the wire — Guard (3)'s site (FR-025; S-R18, S-R35; spec D-23; data-model E-15; contract C-3.7, C-9a pairs W2, W11 to W14)

**Goal**: Guard (3)'s site reads the predicate as Phase 12a's site does; holding, it writes no Reject 10 and calls no
ending (D-23). The windows are Phase 12a's.

**Independent test**: `ctest -L 108`.

### RED cells (write first)

- [X] T113 [US2] `tests/session/test_108_inbound_refusal_reasons.cpp`, the same TEST_P, Guard (3)'s sub-cases: a stale
  52 on a Heartbeat (base: Reject 10 written), which also asserts, before the window's store is released, no
  Disconnected at the frame (D-23) and runs in LogonReceived with `close()`'s Logout in flight too (base in (b3): Reject
  10, then `send_ending_logout_` records Disconnected at the frame; teeth M-42) — **RED-first**; an inbound Reject's
  SendingTime failure (base: 35=3 exempt) — **control** (teeth M-25). S-R59 (2): `Stale52_CloseDuringRejectStore`,
  Reject 10 numbered and its store call held, `close(graceful)`'s Logout store call held behind it, both released in
  order: the Reject, then the Logout, and the site's ending not called (base: Disconnected at the frame) — **RED-first**.
- [X] T117 [US2] Same TEST_P, the Guard (3) rows: W2 (`…/StaleSendingTimeWrongCompId`, in (b3) also LogonReceived), W11
  (`…/InboundRejectStale52MsgSeqNumZero`), W12 (`…/InboundRejectStale52PossDupArmD`), W13 (`…/InboundRejectStale52TooLow`),
  W14 (`…/InboundRejectStale52GapDeadline`, a 10e1 and a 10c1d instance, S-R45). Kinds as T116 (teeth M-42).
- [X] T120a [US2] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C11b`). Read T113 and T117 on
  `$B`; record each sub-case and row with its window, timing, kind and base reading.

### Re-pins (before the code)

- [X] T122r [US2] The cells T122 moves (S-R59 (1), S-R60 (1) to (4)), committed before T122's code and read at H12a's:
  - `tests/session/test_105_logout_wait.cpp`, `LogoutWait105.Absorbed_SecondSendingTimeReject_ThenAppMessageAndPeerLogout`
    (both roles): the second refusal writes no Reject (was 1); 107's plan row D14 (iii) is superseded for this cell.
  - `tests/session/test_103_too_high_logout_state.cpp`, `Lo2.Phase1HeldThenAnInboundEnding_ExactlyOneLogoutPhase1s/{Initiator,Acceptor}SendingTimeFatal`:
    no Reject, LogoutSent, `close()` waiting; the peer's confirming Logout ends it, before `close()`'s own grace
    (`logout_disconnect_timeout_ms`) can expire.
  - `tests/session/test_104_reset_on_logout.cpp`, `ResetOnLogout104.InFlightSendingTimeRejectAcrossBound_OneDisconnected_SendingTime_RolOff`:
    the reach pin is the held persist and the Disconnected recorded in the hold; toAdmin saw no Reject. Its RolOn
    sibling, and the step its mutant restores (104's T061-W-st3), are re-targeted to
    `ResetOnLogout104.InFlightSendingTimeEndingLogoutAcrossClose_OneDisconnected_{RolOn,RolOff}` (the ending Logout's store
    call held, `close(terminal)` recording Disconnected there): both old SendingTime arms survive that mutant with T122.

### Implementation

- [X] T122 [US2] `src/session/session.cpp`: `on_inbound_active_sending_time_reject_` (Guard (3), every MsgType it checks) reads the
  predicate the same way; holding, it writes no Reject 10 and calls no `send_ending_logout_`, the frame consumed (spec
  D-23).
- [X] T122a [US2] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108`, `-L 105`,
  `-L 107` GREEN. Comment-claim check. Commit `H12b`; `codegraph sync`.

---

## Phase 12c: No Reject once fixpp's own Logout is on the wire — the veto sites and the unsupported arm (FR-025; S-R18, S-R22; spec D-16; data-model E-15; contract C-3.7)

**Goal**: the veto sites and `on_inbound_active_unsupported_` read the predicate as Phase 12a's site does. The windows
are Phase 12a's.

**Independent test**: `ctest -L 108`.

### RED cells (write first)

- [X] T112a [US1] `tests/session/test_108_inbound_refusal_reasons.cpp`, the same TEST_P, the veto and unsupported
  sub-cases: the admin veto of a TestRequest and the Reset-mode veto (base: Reject 3 written); the unsupported MsgType,
  undefined and defined, and row 24b's 35=A with no Application (S-R60 (7)) (base: Reject 3 written) — **RED-first**.
  The Reset-mode veto has no terminal-close instance: no suspension precedes its Reject.
- [X] T113a [US2] `tests/session/test_108_inbound_refusal_reasons.cpp`, the same TEST_P: an inbound Reject's veto
  (base: 35=3 exempt, no `fromAdmin`) — **control** (teeth M-25).
- [X] T115 [US4] `tests/session/test_108_inbound_refusal_reasons.cpp`, the same TEST_P: the GapFill veto (base: no
  `fromAdmin`) — **control** (teeth M-25).
- [X] T120b [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C11c`). Read T112a, T113a and
  T115 on `$B`; record each sub-case with its window, kind and base reading.

### Re-pins (before the code)

- [X] T123r [US1] `tests/session/test_104_reset_on_logout.cpp` (S-R62 (2)), committed before T123's code:
  `ResetOnLogout104.CloseDuringHeldPersist_Refused_OneDisconnected` (and `…_NoClose`): the arm "Heartbeat, fromAdmin
  rejects" returns success, its veto site withholding the Reject once Disconnected is recorded (S-R56); the new arm
  "ResendRequest, no BeginSeqNo(7)" (class row 20, CONFORMS) is the witness of `emit_session_reject_`'s failed number
  assignment (104's T108-3232).

### Implementation

- [X] T123 [US1] `src/session/session.cpp`: the veto sites — `on_inbound_active_from_admin_failed_` (the inbound Reject's veto
  included), the GapFill veto in `on_inbound_active_gap_fill_`, the Reset-mode veto in `on_inbound_active_sequence_reset_`
  — and `on_inbound_active_unsupported_` (rows 23 and 24b): the same reads; the Reset-mode veto reads
  `own_logout_on_the_wire_()` only (S-R60 (7), E-15). 107's owed-claim Rejects keep 107's routing (spec D-16).
- [X] T123a [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108`, `-L 105`,
  `-L 107` GREEN. Comment-claim check. Commit `H12c`; `codegraph sync`.

---

## Phase 12d: No Reject once fixpp's own Logout is on the wire — stage 1's IN branches (FR-025; S-R18; data-model E-8, E-15; contract C-3.7, C-9a pair W10)

**Goal**: stage 1 reads the predicate for each refusing E-8 row that is IN (an empty or unparseable 122; an absent, empty
or unparseable 52), a condition on the row's tag and reason (S-R57 (2)); Arm C's absent-122 Reject 1 (the condition
(122, 1)) and Arm D (rows 9, 11) are unchanged. The windows are Phase 12a's. T125 closes Phase 12.

**Independent test**: `ctest -L 108`.

### RED cells (write first)

- [X] T115a [US4] `tests/session/test_108_inbound_refusal_reasons.cpp`, the same TEST_P, stage 1's sub-cases: stage 1 on
  a Heartbeat with 43=Y and a malformed 122 (base: RC#1's Reject 1 written); stage 1 on a PossDup Logout at NextNumIn
  with an empty 122, in windows (b2) and (b3) only (base: Arm C's Reject 1, the empty value read as absent; in (b1) step
  8 takes the 35=5 first on both sides, `=`) — **RED-first**. `Refusal108.OwnLogoutOnWire_Stage1ConformsControls`
  (window (b3); each asserts the Reject IS written: a Heartbeat at NextNumIn with 43=Y and an absent 122 draws Arm C's
  Reject 1 (row 9); one with a 122 later than its 52 draws Arm D's Reject 10, then Disconnected at the frame (row 11)) —
  **control** (base: the same; teeth M-45).
- [X] T119 [US4] Same TEST_P, the stage 1 rows: W10 (`…/PossDupLogoutUnusable52`, each 52 state, rows 12, 10hb and
  10i, windows (b2) and (b3); timing (ii) at 12). Kinds as T116 (teeth M-43a to M-43c).
- [X] T120c [US4] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C11d`). Read T115a and T119 on
  `$B`; record each sub-case and row with its window, timing, kind and base reading.

### Implementation

- [X] T124 [US4] `src/session/session.cpp`: `on_inbound_active_poss_dup_` reads the predicate (and S-R56's, T096d) under
  E-8's rows, one condition per refusing row (S-R57 (2): H11 has one refusal block, keyed on the tag and the reason), not
  at the function's entry:
  - (122, 1), an absent 122 (Arm C, row 9): no read, its Reject 1 is written (CONFORMS);
  - (122, 4) and (122, 6), an empty and an unparseable 122; (52, 1), (52, 4) and (52, 6), an absent, empty and unparseable
    52: the read at the block's entry, after its consume and as the last statement before its Reject leaf's call;
  - Arm D (122 later than 52, row 11): no read (CONFORMS).
- [X] T125 [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108`, `-L 105`,
  `-L 107` GREEN. Re-derive E-15's sites with the class table's two-pass recipe (T010's method) and record that each IN
  site reads the predicate. Comment-claim check. Commit `H12d`; `codegraph sync`.

### Phase 12's close-out (S-R57 (1), S-R63 (1))

- [X] T125a [US1] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: From a full build of `$T` at H12d's head, run every test
  executable of the build graph whole and unfiltered, those no ctest entry runs included, one at a time, with its ctest
  entry's arguments (no filter), environment and TIMEOUT; record verdict, counts and exit code per binary. Show first that
  the runner reports a failure (#727's carried cell) and a binary that runs zero tests. Read each failing cell on `$B`.
- [X] T125r [US2] `tests/session/test_cancelled_outbound_store_engine.cpp` (the cells T125a found; class rows 7 and 11; S-R56,
  S-R62 (2)'s precedent): the inbound arm in flight when a send's store call is cancelled used a stale SendingTime(52) as
  its route to a Reject and a Logout, which T122's read now withholds once Disconnected is recorded. Re-target it to a
  PossDup Heartbeat whose 122 is later than its 52 (Arm D: the same consume and leaves, no read), assertions unmodified.
  New cell `SecondFrameInFlight.FileStore_StaleSendingTimeArm_PeerReadsNoReply` — **RED-first** (base: the peer reads the
  Reject at the cancelled number; teeth: M-56 at T122's site). The binary joins T016's set.

---

## Phase 13: User Story 7 — #727, conditional on Phase 1's reading (Priority: P3) (FR-021; SC-008; S-R9; research D14; contract C-8.3; class row 30)

**Goal**: if T018 reproduced, the acceptor's validate-first Reject is numbered from the store's next outbound
number; if it was refuted, no production change and the cell is #727's closing evidence.

- [X] T126 [US7] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Re-read `IdentityFirst106.ValidateFirst_Acceptor_NumbersFromStore_727` and its initiator twin at
  the head (`session_106_tests`, filtered): Phase 2's shape may have moved the Reject's fields on a table that drops them (C-1.5; S-R47),
  so the cell's field assertions follow C-1.3 where they must. Record whether the verdict of T018 still holds.
- [X] T127a [US7] `tests/session/test_106_identity_first.cpp`, `tests/session/test_session_plaintext_roundtrip.cpp` (S-R64 (4); D14):
  `IdentityFirst106.ValidateFirst_Acceptor_NextLogonResets_727` and `…_RefusedLogonResets_727` (a refused Logon, then a
  valid one, one of the two carrying 141=Y at 1; expects Active with the store's and the manager's numbers equal) —
  **RED-first** (base: #727, no frame); their `_OutOne` twins — **control** (the store's next outbound number is 1; teeth:
  `hydrated_` latched for the Refused one, D14's first letter, `ensure_hydrated_`, for the Next one); and `LogonCloseDuringSuspension.AcceptorCloseDuringHydrateBuildsNoValidateFirstReject`
  (close(graceful) posted from the store's outbound read, held until close() has begun; no Reject reaches toAdmin) —
  **RED-first** (base: no read before the Reject, so close() is never posted and the case does not settle).
- [X] T127b [US7] `tests/session/test_106_identity_first.cpp` (S-R64 (2), (3), (4)):
  `IdentityFirst106.ValidateFirst_Acceptor_RefreshOnLogon_SecondConnection_727` (a second connection of the same Session
  whose store's next outbound number moved in between; each Reject takes the store's number) — **RED-first** (base: no
  frame at the second connection); `IdentityFirst106.ValidateFirst_Acceptor_OutboundReadFails_727` (the store's error
  returned, nothing written, no number changed, Disconnected) — **RED-first** (base: the Reject written, NotConnected).
  Commit T127a and T127b (`C11e`); read them on `$B`; record.
- [X] T127 [US7] **Only if reproduced** (S-R64): `src/session/session.cpp`: in `on_inbound_not_connected_`, before the acceptor's
  validate-first Reject, on a persistent store (no other gate; S-R66 (2)), read the
  store's next outbound number alone and set it in the manager; NextNumIn and `hydrated_` unchanged; re-check
  `logon_arm_superseded_` after the awaits; a failed read ends the arm Disconnected with the store's error,
  superseded-aware. The Reject is numbered from the store (34=8, store and manager then 9, NotConnected). **If
  refuted**: no edit; record "refuted, no production change" and the cell's output in the evidence for #727's closing
  comment.
- [X] T128 [US7] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: both #727 cells GREEN (the initiator twin unmodified), T127a's
  and T127b's GREEN; `session_106_tests` and `session_plaintext_roundtrip_test` unfiltered GREEN, then T016's set. In `$M`,
  S-R64 (4)'s mutants, each with its cells: no outbound read; no superseded re-check; `hydrated_` latched (S-R66 (2)
  removes the refresh half's: the gate it edited is gone). Commit `H13` (if code
  changed); `codegraph sync`.

---

## Phase 14: User Story 5 — SessionStatus(1409)=9 on a too-low Logout, opt-in, FIXT.1.1 only (Priority: P3) (#734; FR-018, FR-019; SC-006; S-R5; research D12; data-model E-10; contract C-7; class row 13's 1409 half)

**Goal**: a new session option, off by default, puts 1409=9 next to the Text of every too-low Logout on a FIXT.1.1
session (C++ `SessionConfig` and TOML; no C setter, no Python); off, every Logout is byte-identical; `FIXT11.xml` defines
1409 values 9 and 10.

**Independent test**: `ctest -L 108`, `ctest -L dictionary`, `config_044_tests`, the codegen golden tests, and
T133's binaries.

### RED cells (write first)

- [X] T129 [US5] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108TooLowLogout.SessionStatus1409_OnFixt_TooLowLogouts`
  (TEST_P, suite `Manifest/Refusal108TooLowLogout`, whose rows are T014's site manifest, one row per Logout write the caller census reaches, each row
  naming its entry; the option set through the TOML key so the base reading compiles) and
  `Refusal108.SessionStatus1409_TomlKey` (the key loads into the config). **RED-first** (base: the key unknown, no
  1409).
- [X] T130 [US5] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108TooLowLogout.SessionStatus1409_Off_ByteIdentical` — **pin** (base: no 1409; teeth M-14
  second arm); `Refusal108TooLowLogout.SessionStatus1409_Fix44_Absent` — **control** (base: no 1409; teeth M-14 first arm); both over the
  manifest's rows, in T129's suite; and `Refusal108.SessionStatus1409_OtherLogouts_Absent` (the option on, FIXT.1.1: the resend gap
  deadline's Logout and the reply to a Logout at NextNumIn carry no 1409; C-7.2's last sentence) — **control** (base: no 1409).
  T135 adds `Refusal108.SessionStatus1409_DoesNotFit_StillEnds` (the fit it computes; the spec's edge case) — **RED-first**
  (base: the Logout fits and is written without 1409); committed with T133's pins.
  Every existing too-low-Logout cell (row 13's pins, the 107 cells of `tests/session/test_107_too_low_peer_logout.cpp`) is
  read as a pin with its assertions unmodified (SC-006).
- [X] T131 [US5] `tests/session/test_108_inbound_refusal_reasons.cpp`: `Refusal108.InboundLogon1409Is9_ValidatingFixt_Accepted` (a validating FIXT.1.1 session
  accepts an inbound 1409=9 and 1409=10; C-7.5). **RED-first** (base: Reject 5).
- [X] T132 [US5] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C12`). Read T129 to T131 on `$B`; record kinds, reasons, counts.

### Re-pins (before the code)

- [X] T133 [US5] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: The hits of T012's "FIXT11's 1409 values" sub-list (known positive
  `tests/dictionary/xml_enum_codeset_test.cpp`'s FIXT11 row, whose code total moves), and the new key's entry in
  `tests/config/test_quickfix_parity_table.cpp`'s `kLoaderAccepted044Keys` ("no QuickFIX key"; `kParity` is keyed by
  QuickFIX keys and `CoverageExact` refuses another; S-R66 (5)). Each with its binary and filter.
  Outside T012's recipe as first written, found by running T016's set on the edited file: `tests/session/test_099_msg_type_default.cpp`'s
  `W25Dictionary.VendoredFixt11IsTheFrozenCopyPlusItsTwoExceptions` (`session_099_version_tests`; renamed from
  `…PlusTheGroupAndThreeFields`).

### Implementation

- [X] T134 [US5] `include/fixpp/session/session_config.hpp`, `src/config/scalar_mappers.cpp`,
  `src/config/toml_config_loader.cpp`: the option *(proposed `session_status_on_too_low_logout`)*, default false,
  effective only when `cfg_.begin_string == "FIXT.1.1"`; the TOML session scalar of the same name and its entry in the
  known-key list. Re-read T013 for `SessionConfig`.
- [X] T135 [US5] `include/fixpp/session/admin_messages.hpp`, `src/session/admin_messages.cpp`,
  `src/session/session.cpp`: `build_logout` gains a trailing defaulted SessionStatus (0 = absent) written next to its Text;
  every write in T014's manifest passes 9 when the option is effective (a Logout with another Text, the resend
  gap deadline's included, passes nothing). Compute whether the largest too-low Text plus `1409=9<SOH>` can overflow its
  site's buffer at the CompID lengths the config admits (research D12 "Fit"); record the result for Phase 16's B&L; a build
  that fails keeps today's "not sent, the session still ends".
- [X] T136 [US5] `dictionaries/FIXT11.xml`, `dictionaries/README.md`, the generated code and codegen goldens: 1409 gains
  values 9 (ReceivedMsgSeqNumTooLow) and 10 (ReceivedNextExpectedMsgSeqNumTooHigh); the README records the second
  vendoring exception beside 099's MsgTypeGrp and adds its step to the Refresh recipe. Regenerate (never hand-edit);
  re-derive what moved with `git status --porcelain` over the generated and golden trees and
  `git grep -lE 'SessionStatus|1409' -- tests/codegen`, and, for the goldens keyed on the dictionary's own hash rather than
  its fields (S-R66 (5)), `git grep -lE 'dictionary_sha1' -- tools`, each golden regenerated by its tool on the unedited file
  first (no drift) and then on the edited one; commit the regenerated files; run `codegraph index` in `$T` (codegen
  regeneration).
- [X] T137 [US5] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108`, `ctest -L dictionary`, `config_044_tests`, the codegen golden tests and
  T133's binaries GREEN. Comment-claim check. Commit `H14`.

---

## Phase 15: User Story 6 — `Session::open()` refuses a null clock (Priority: P3) (#745; FR-020; SC-007; research D13; data-model E-1 steps 3 and 6, E-11; contract C-8.1)

**Goal**: `open()` with no effective clock (`clock_override`, else `EngineConfig::clock`) returns `clock_not_set` before
any observable change; then Guard (3) runs on every non-exempt frame with no clock condition.

**Independent test**: `ctest -L 108`, plus every binary T140 lists.

### RED cells (write first)

- [X] T138 [US6] `tests/session/test_108_inbound_refusal_reasons.cpp` (User Story 6): `Refusal108.Open_NullClock_ClockNotSet`
  (returns `clock_not_set`, nothing written, state unchanged, a later `open()` once configured succeeds) — **RED-first**
  (base: open succeeds); `Refusal108.Open_ClockOverrideOnly_Succeeds` — **control** (base: succeeds; teeth M-15's second
  arm).
- [X] T139 [US6] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Commit (`C13`). Read T138 on `$B`; record.

### Re-pins (before the code)

- [X] T140 [US6] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: Census C-4 (#745's blast radius; SC-007; research R3), not a grep: in `$M` at `H14` apply E-11's
  refusal, build the targeted set plus every binary whose sources open a `Session` directly (re-derive:
  `git grep -lE 'Session::open|\.open\(\)' -- tests` mapped to their binaries), run them, and list every cell that fails on
  `clock_not_set`, or whose output carries the census build's marker line (the refusal writes one, so a cell that ignores
  `open()`'s result and still passes is listed too; quickstart C-4). Prove the run can report: a seeded clockless cell
  that ignores `open()`'s result must be listed. Revert `$M`. In `$T` give each listed
  cell a clock and, where Guard (3) now runs, a fresh SendingTime.

### Implementation

- [X] T141 [US6] `src/session/session.cpp`, `include/fixpp/session/session.hpp` (data-model E-11): `Session::open()`'s
  pre-mutation checks gain, after the null dictionary and a non-FIXT session's `inbound_tv_` (S-R71 (2)), a null effective clock → `clock_not_set`. `Session::open`'s comment
  says `Engine::start()` (not `Engine::open`). Then remove Guard (3)'s clock condition (E-1 step 6) and correct the
  liveness refresh's no-clock comment (step 3). S-R71 (1): `inbound_sending_time_ok_` answers false with no clock, and
  `on_inbound_active_sending_time_reject_`, which such a frame then reaches, stamps an empty value.
- [X] T141a [US6] S-R71: the four `Refusal108.RefusedOpen_*_FramesDoNotCrash` cells (contract C-9, #745), and
  `PostureTest.RefusalSurvivesNullClock` re-targeted to a refused `open()` followed by a frame. In `$M`, M-15's third to fifth
  arms RED on them. A refused FIXT session read on `H14`'s tree and on the new one: not worse.
- [X] T142 [US6] `.specify/decisions/108-inbound-refusal-reasons-evidence.md`: At the head: `ctest -L 108` and every binary T140 listed GREEN. Commit `H15`;
  `codegraph sync`.

---

## Phase 16: Surfaces and records — C-ABI 1.21, B&L, the coverage index, the brain, the follow-ups (FR-023, FR-024; S-R7, S-R16, S-R25; research D15, D17, D19; plan "C ABI, Python and configuration", "B&L and brain"; contract C-8.2)

**Purpose**: the C-ABI bump (behaviour only), every record the PR carries, and the follow-up issues, before the Polish
phases read them.

- [X] T143 **(orchestrator)** FR-024: file follow-ups F-1 to F-10 (spec "Out of scope") as fixpp issues, each with
  labels chosen from `gh label list` at creation, each folded into an existing batch of PARENT
  `research/G19-fix-fpml-iso20022/phases/phase-4/issue-batches.md` (owner rule: no new batch ID), placed in that file's
  table and its batch section. F-4 is filed only if the plan's reading that the acceptor's Logon SendingTime Reject
  diverges from C++ is confirmed in source. Record each issue number in the evidence; T146 cites them.
  Ticked on the record: S-R104 (the rulings record, its T143 clause).
- [X] T144 `include/fix/c_api/version.h`, `include/fix/c_api/session.h`, `tools/capi_freeze.sha256` (research D15;
  S-R16; Article X §1, §7): first merge `origin/main` (orchestrator) and re-read `version.h`: if W2 merged first, take the
  next minor. `FIXPP_C_ABI_VERSION_MINOR` = 21 (S-R82; W2 took 1.20); a 1.21 entry, BREAKING, behaviour only, stating: a C session
  (no validator by default) stops delivering a frame with an empty value; an identity mismatch writes a Logout and waits,
  so `fixpp_session_is_established` reads true during the wait; an absent CompID draws Reject 1 and the session stays up;
  a validating C session's 373 values move and its inbound Rejects are checked (S-R83 (2): its unsupported-MsgType answer
  does not, D10's arm needing a session with no Application); the
  1409 option is C++ and TOML only (a C session runs with it off); no symbol, signature, type, constant or `fixpp_error_t`
  is added. A 1.21 clause on each observer: `fixpp_session_config_set_validate_inbound_messages` (S-R83 (5)), `fixpp_session_is_established`, `fixpp_session_close`, `fixpp_session_send`,
  `fixpp_session_register_callback`, `fixpp_session_register_send_callback`. Regenerate the freeze manifest by its
  recipe. Never clang-format `include/fix/c_api/*.h`. Move any in-repository version pin the bump touches (bindings,
  packaging), found by `git grep -nE 'C_ABI_VERSION|1\.19' -- bindings packaging tests` (known positive: `version.h`'s own
  1.19 entry).
- [X] T145 Final reading of `Refusal108.FixppPair_NoRejectOfOwnReject` at the head with every Reject kind the
  phases added (the gate's 4, 5, 6, 1; 9; 10; 11; 13 and 14; the veto's mapped reason and 99; the Reject-of-Reject; the
  GapFill and Reset-mode vetoes; stage 1's 1, 4, 6; the BusinessMessageReject 380=3): GREEN on every BeginString and the
  FIX50SP2-over-FIXT11 case (SC-010). Re-derive the kinds from census C-1 at the head (each Reject call site's reason is
  one kind) and check the list above against it. A kind missing from the cell goes to the orchestrator.
  S-R74 extends the cell (`pair_kinds()`): T145's missing kinds through their real routes, and one kind per frame
  shape (373 after the shaping step, and which of 371, 372 and 58 are present) that no other kind writes. The evidence
  maps each kind to its shape and sub-case.
- [X] T145a **(orchestrator)** QuickFIX C++'s answer per class-table row (spec "What fixpp does today, as one class"):
  for every row whose Authority cell names neither QuickFIX C++ nor a recorded departure, read C++'s answer for the same
  frame in PARENT `reference-engines/quickfix-cpp/src/C++/Session.cpp` at the checkout the spec cites, and record it in
  the evidence file. A row where fixpp differs gains a row of the spec's "New departures from QuickFIX" list before
  T146 writes the B&L table. S-R51: also C++'s answer to an establishment Logon with an empty or malformed value (an
  empty 1137, 1130, 372, 384, 385 or 1410; 384, 1406 or 1410 malformed), whose departure the spec's list records.
  Ticked on the record: S-R104 (the rulings record, its T145a clause).
- [X] T146 `spec/behaviors-and-limitations.md` (the **live** file only) and `spec/behaviors-and-limitations-closed.md`
  (plan "B&L and brain"; spec "B&L and catalogue delta"; FR-023). Re-grep each id in the live file before editing it.
  - **Close** (move to the closed file): `L-075-1`, `L-509-1`.
  - **Amend**: `B-075-4`, `B-041-1`, `B-103-5`, `B-028-1` (a), `L-028-2`, `B-105-1`, `B-105-2`, `B-107-1`, `B-104-1` (re-read
    and confirm), 107's U-13 row, `B-009-3`, `L-038-1`, `B-103-10`, `B-041-2`, `B-104-6`, `B-101-4`; `L-497-1` only if
    Phase 19's allocation windows show a residual. Each amendment's text is the plan's and the spec's.
  - **New, a 108 section**: B-108-1 (the class and every C-9a pair whose answer moves, with its witness), B-108-2 (the
    inbound Reject's record, its parse on every path, the 15-byte Text with its length, the late parse failure's close
    only where `fromAdmin` was owed, the veto), B-108-3 (the 1409 option and its surfaces, and T135's fit
    result if it can overflow), B-108-4 (C-ABI 1.21); the departures table the spec lists ("New departures from QuickFIX", the one source FR-023 names; the plan points to it); the disclosures (the
    Reject-of-Reject exchange non-amplifying and unbounded while both applications veto; two validating sessions whose
    dictionaries define no MsgType 3 answer each other's Rejects with Reject 11 without bound, as QuickFIX C++ does, while
    every stock dictionary defines MsgType 3 (S-R54 (2), witness `Refusal108.InboundReject_NoMsgType3InDictionary_Reject11`);
    `build_logout`'s mangled symbol and `sizeof(SessionConfig)` change, so a pre-release C++ consumer rebuilds).
  - **Carried from Phases 5b to 7** (S-R54 (4); the evidence file's "For Phase 16" notes): `L-509-1`'s live witness
    `AdminPossDup_OutOfRangeSendingTime_FallsThrough` now witnesses Guard (3)'s Reject 10 (its row closes); `B-092-4`'s
    "the exemption still holds for a well-formed frame that fails validation or SendingTime" no longer holds (FR-009), and
    its witness `RejectLoop_EachFixppRejectAnswersOnePeerFrame` reads its control on the dictionary T069a gives; `B-093-6`'s
    densest layout (`1=<SOH>`) is witnessed on a Logout since T059, its Active witnesses carrying `<tag>=x<SOH>`; the
    GapFill veto's NextNumIn (N + 1, where QuickFIX C++ keeps the GapFill's number) is in the departures table.
  - **Carried from Phase 12b** (S-R59 (1), S-R60 (5)): B-108-1 names that a SendingTime refusal while fixpp's own Logout is
    on the wire writes no Reject 10 and ends nothing, superseding 107's plan row D14 (iii) for
    `LogoutWait105.Absorbed_SecondSendingTimeReject_ThenAppMessageAndPeerLogout`; in `close()`'s phase 1 the peer's Logout
    or the grace then ends the session. Each row cites its witness cells (names
    checked against the head binaries' `--gtest_list_tests`) and, where a limitation stays open, its follow-up issue
    (T143).
- [X] T147 `spec/coverage-index.md` (S-R25; constitution VI §4, §5; plan Constitution Check VI row, NOT YET MET): add a
  DocAbbrev for the FIX TagValue Encoding document (`FIX-TV`, S-R25) to the registry with rows for §4.2.5 and §4.3.2,
  and the owed FIX-SL (§9.6, §11.11, §11.12 and the 1409 note), FIX44-V1 (Tag=Value syntax) and FIX44-V2 (test cases 2i,
  2k, 7, 14d to 14f) and FIX-TC §4.1 (Applicability) entries the spec's Normative References list as owed. This lands before the catalogue rows of
  T229; record VI as MET in the evidence.
- [X] T148 `brain/components/session.md`, `brain/components/inbound-message-path.md`, `brain/components/wire.md`,
  `brain/components/errors.md`, `brain/components/c-api.md`, `brain/components/config.md`,
  `brain/components/quickfix-compat.md` (only if the departures table needs a pointer) and `brain/log.md` per its convention
  (plan "B&L and brain"; research D19). Read each component file first: it lists every document claiming the component,
  wrong ones included. Content: session.md — a 108 section (the class, the shape rule, the identity endings, the rejected
  alternatives of D1, D6, D8); inbound-message-path.md — the guard order and the scan's empty-value record; wire.md — the
  validator's per-field order and the format slot; errors.md — the new slot under its rules 2 and 4; c-api.md — a C-ABI
  1.21 section; config.md — the 1409 key, C++ and TOML only. These edits go in the PR before CI; a late brain edit goes
  to `main` after merge.
- [X] T149 Check every row of research "Supersession" against the code: each superseded comment names "108" and the
  decision id (`git grep -n '108' -- src include` read against the list; known positive: the Guard (3) comment
  T067 rewrote). Record each row with the symbol whose comment names it.
- [X] T150 Commit `H16` (records and C-ABI). `codegraph sync`.

---

## Phase 17: Polish part 1 — mutants M-1 to M-22, M-16b to M-16d (quickstart §4; SC-001, SC-005)

**Order**: each task follows the mutant protocol in `$M` at `Hm`. A mutant whose reconfigure or build failed proves
nothing.

- [X] T151 Record `Hm` = the head after Phase 16; reset `$M` to it with a clean status; build `$M`'s targeted set once
  (the baseline every mutant rebuilds incrementally from). Add the mutant table to the evidence. Run the mutants of
  Phases 17 and 18 batched by the file they touch (`include/fixpp/wire/validator.hpp`, `include/fixpp/wire/reject_reason_map.hpp`,
  `src/session/scan_frame_header.hpp`, `src/session/admin_messages.cpp`, `src/config/scalar_mappers.cpp`,
  `src/session/session.cpp`, then `dictionaries/FIXT11.xml` with its regeneration), so consecutive mutants rebuild only that file's dependents from
  the baseline. A batch still applies one mutant at a time: protocol step 6 reverts each before the next. Each mutant
  is an incremental rebuild run serially (one build at a time), so Phases 17 and 18 span days, not one; plan for that
  (S-R37).
- [X] T152 In `$M`'s `src/session/session.cpp`: M-1, restore 35=3's exemption at the validate gate. RED:
  `Refusal108.InboundReject_EmptyRefusedBeforeFromAdmin`.
- [X] T153 `src/session/session.cpp` (and its header): M-2, reinstate an implicit 3 in `inbound_reject_best_effort_leaf_`.
  RED: `Refusal108.LogoutVeto_RejectCarriesReason` (SC-005's mutant).
- [X] T154 `include/fixpp/wire/reject_reason_map.hpp`: M-3, the map's default back to 3. RED:
  `Refusal108.AdminVeto_UnmappedError_Reason99` (and `ValueChecks108.ReasonMap_FormatIs6_Default99`).
- [X] T155 `src/session/scan_frame_header.hpp`: M-4, two arms: drop the scan's empty test → RED `Refusal108Tc14.Tc14d_NonValidating`,
  `Refusal108.Scan_EmptyLengthAndEmptyData_Reason4` and the non-validating instances of `Refusal108Precedence.Precedence_EmptyValue`
  except its `Overflow` pin (S-R79 (1)); `first_empty_tag` set at every empty field (the last one wins) → RED `Refusal108.Row4b_FirstEmptyInWireOrder`.
- [X] T156 `include/fixpp/wire/validator.hpp`: M-5, two arms (S-R78 (4)): has-value alone after membership → RED
  `ValueChecks108.UndefinedEmpty_Reason4`; the whole value check after membership (M-5/2) → RED
  `ValueChecks108.OrderPerField_FirstFaultDecides`, `ValueChecks108.UndefinedEmpty_Reason4`.
- [X] T157 `include/fixpp/wire/validator.hpp`: M-6, two arms: enumeration before format → RED
  `ValueChecks108.Boolean43X_FormatBeforeEnum_Reason6`; `enum_ok` ignored (S-R93, M-6/2) → RED the three
  `ValidatorEnumDomain.*OutOfDomainRejectsReason5` cells.
- [X] T158 `src/session/session.cpp` (the shaping step): M-7, always write 373. RED: `Refusal108.RejectShape_ByBeginString`,
  `Refusal108.FixppPair_NoRejectOfOwnReject`.
- [X] T159 `src/session/session.cpp`: M-8, BeginString back behind the validate gate. RED:
  `Refusal108OrderBeginString.Order_BeginStringBeforeValidation` (both instances).
- [X] T160 `src/session/session.cpp`: M-9, CompID back ahead of SendingTime. RED: `Refusal108OrderSendingTime.Order_SendingTimeBeforeCompId`
  (both instances).
- [X] T161 `src/session/session.cpp`: M-10, no unconditional advance on BeginString (step 1 as
  `consume_rejected_seqnum_` of the frame's 34). RED: `Refusal108Tc2iAdvance.Tc2i_BeginStringMismatch_AdvancesWhatever34And35`
  (each instance; S-R55 (7)); `Refusal108.Tc2i_BeginStringMismatch_LogoutWaitDisconnect`, whose Heartbeat at N advances
  under either rule, is not its witness.
- [X] T162 `src/session/session.cpp`: M-11, E-6 step 0 deleted. RED: `Refusal108.IdentityFailureDuringWait_Absorbed` and
  `Refusal108.Identity_GiveUpLogoutInFlight_Absorbed`, through NextNumIn and its persisted value.
- [X] T163 `src/session/session.cpp`: M-12, two arms: the GapFill applies NewSeqNo despite a veto → RED
  `Refusal108.GapFillVeto_NewSeqNoNotApplied`; the GapFill's `fromAdmin` call removed → RED `Refusal108.GapFill_FromAdminOnce`
  (its `fromAdmin` count).
- [X] T164 `src/session/session.cpp`: M-13, the mark drops its reason (the claim writes 99). RED:
  `Refusal108.MarkVeto_OwedRejectCarriesReason`.
- [X] T165 `src/session/session.cpp` / `src/session/admin_messages.cpp`: M-14, three arms: 1409 on a FIX.4.4 session → RED
  `Refusal108TooLowLogout.SessionStatus1409_Fix44_Absent`; 1409 with the option off → RED `Refusal108TooLowLogout.SessionStatus1409_Off_ByteIdentical`;
  the Text(58) test dropped → RED `Refusal108.SessionStatus1409_OtherLogouts_Absent` (S-R71 (6)).
- [X] T166 `src/session/session.cpp`: M-15, nine arms: delete the null-clock test in `open()` → RED
  `Refusal108.Open_NullClock_ClockNotSet`; the test reads `EngineConfig::clock` only, ignoring `clock_override` (the
  second arm contract C-9 names as `Open_ClockOverrideOnly_Succeeds`'s teeth) → RED `Refusal108.Open_ClockOverrideOnly_Succeeds`;
  S-R71's three, quickstart M-15's third to fifth (first read in Phase 15, T141a); S-R72's four, its sixth to ninth → RED
  `Refusal108.RefusedOpen_NoClock_Logouts_DoNotCrash` (first read after H15).
- [X] T167 `src/session/session.cpp`: M-16, two arms: RC#1 back to 1 → RED `Refusal108.PossDup_Malformed122_Reason6`; Arm D's
  fall-through restored → RED `Refusal108.PossDupLogout_Unparseable52_Reject6_StaysActive` and every row of
  `Refusal108PrecedencePossDup52.Precedence_PossDupLogoutUnparseable52` except its `Overflow` pin (S-R79 (1)).
- [X] T168 `src/session/session.cpp`: M-16b, Arm C reads an empty 122 as absent again. RED: `Refusal108.PossDup_Empty122_Reason4`.
- [X] T169 `src/session/session.cpp`: M-16c, an absent 52 answered 6. RED: `Refusal108.PossDupLogout_Absent52_Reason1`.
- [X] T169a `src/session/session.cpp`: M-16d, stage 1's empty-52 branch removed (an empty 52 joins the unparseable branch,
  6). RED: `Refusal108.PossDupLogout_Empty52_Reject4`.
- [X] T170 `src/session/session.cpp`: M-17, two arms: the inbound Reject's record removed; moved after `fromAdmin`. RED:
  `Refusal108.Tc7_InboundReject_FromAdminOnce_Logged` and, for the first arm only (S-R79 (2)),
  `Refusal108.Tc7_InboundRejectVetoed_RejectOfReject`.
- [X] T171 `src/session/session.cpp`: M-18, the validate gate's and Guard (3)'s 35=5 exemptions removed with 35=3's. RED:
  `Refusal108.Validating_LogoutWithEmptyOrUndefinedField_ProcessedAsLogout`, `Refusal108.LogoutStaleSendingTime_ProcessedNoReject10`.
- [X] T172 `src/session/scan_frame_header.hpp`: M-19, the scan's empty test excludes 35 again. RED:
  `Refusal108.EmptyMsgType_NonValidating_Reason4_371Is35`.
- [X] T173 `src/session/session.cpp`: M-20, the shape judged by `inbound_tv_` on FIXT. RED:
  `Refusal108.RejectShape_Fixt_SessionDictionaryWithItsOwnMsgType3_JudgedByTransport` (S-R79 (3)).
- [X] T174 `include/fixpp/wire/validator.hpp`: M-21, `decimal_overflow` mapped with `decimal_invalid_input` to 6. RED:
  `ValueChecks108.DecimalOverflow_Reason5`.
- [X] T175 `src/session/session.cpp`: M-22, FR-004's 35=5 exemption dropped. RED: `Refusal108.Row4b_LogoutExempt`.

---

## Phase 18: Polish part 2 — mutants M-23 to M-56 and the spurious-hit arms (quickstart §4; SC-001)

- [X] T176 `src/session/session.cpp`: M-23, the identity arm's entry test narrowed to `ending_in_progress_()`. RED:
  `Refusal108CloseLogoutInFlight.Identity_CloseLogoutInFlight_Absorbed` (not the give-up twin or the wait cell, whose teeth are M-11).
- [X] T177 `src/session/session.cpp`: M-24, the identity arm claims the mark after its advance, with a store whose persist
  suspends long enough for the bound to run. RED: `Refusal108.Identity_AdvanceWakesBound_Reject9ThenOneLogout`.
- [X] T178 `src/session/session.cpp`: M-25, E-15's test removed from every site. RED: `Refusal108OwnLogoutOnWire.OwnLogoutOnWire_NoReject`,
  its control sub-cases included.
- [X] T179 `src/session/admin_messages.cpp`: M-26, the public `build_reject_with_text` routed through the shaping step. RED:
  `Refusal108.PublicBuildRejectWithText_ByteIdentical`.
- [X] T180 `src/session/session.cpp`: M-27, a 35=5 identity failure answered with the R-2 kind (a wait). RED:
  `Refusal108.Tc2i_WrongBeginStringLogout_ReplyNoWait_NotProcessed`, `Refusal108.Tc2k_Logout_Reject9_ReplyNoWait_NotProcessed`
  (each asserts the disconnect before the wait's bound with no peer Logout sent).
- [X] T181 `src/session/session.cpp`: M-28, FR-004's test moved behind the sequence checks. RED: the non-validating instances
  of `Refusal108Precedence.Precedence_EmptyValue` at the sequence leaves (E4, E5, E5a, E5m, E5b, E6, E6a, E7, E8, E8b, E9, E9a,
  E9m, E9n, E9b, K1, K1m, K1n, K2, K2n).
- [X] T182 `include/fixpp/wire/validator.hpp`: M-29, the has-value test skipped for String, Boolean and Data fields. RED: the
  validating instances of every `Refusal108Precedence.Precedence_EmptyValue` row except its `Overflow` pin (S-R85 (1)), and
  the String-like instances of `ValueChecks108.EmptyValue_EveryType_Reason4`.
- [X] T183 `src/session/session.cpp`: M-30, Guard (3)'s 35=3 exemption restored. RED: every row of
  `Refusal108Stale52.Precedence_InboundRejectStale52` except its `Overflow` pin (S-R79 (1)) and
  `Refusal108.InboundReject_SendingTimeChecked`.
- [X] T184 `src/session/session.cpp`: M-31, E-1 step 15's return removed (a 35=3 falls through to `fromApp`). RED:
  `Refusal108.Tc7_InboundReject_FromAdminOnce_Logged` (its `fromApp` count; not the vetoed cell, S-R79 (5)).
- [X] T185 `src/session/session.cpp`: M-32, a re-read of `own_logout_on_the_wire_()` after the Reject's number is assigned
  that drops the frame, cut after its store call (S-R79 (6)). RED: `Refusal108.RejectNumberedBeforeLogout_CloseDuringStore`.
- [X] T186 `src/session/session.cpp`: M-33, two arms: E-1 step 3a removed → RED
  `Refusal108IdentityWaitWrong.IdentityWait_WrongIdentityLogout_EndsUnprocessed` (its instances run to the bound) and
  `Refusal108IdentityWaitCorrect.IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent` (NextNumIn advanced by step 8's route), except
  its `Seq0_KnobOn` and `PossDupBelow_KnobOn` instances (the same outcome by that route); step 3a not
  keyed on the identity flag → RED `Refusal108.SendingTimeWait_WrongCompIdLogout_Absorbed`.
- [X] T187 `src/session/session.cpp`: M-34, stage 1 keyed on `first_empty_tag` instead of the presence bits. RED:
  `Refusal108.PossDupLogout_EarlierEmptyField_Empty122_Reason4`, `Refusal108.PossDupLogout_EarlierEmptyField_Empty52_Reason4`.
- [X] T188 `src/session/session.cpp`: M-35, four arms: the record's Text length dropped → RED
  `Refusal108.Tc7_InboundReject_LongText_PrefixAndLength`; the record-only parse removed (no Application) → RED
  `Refusal108InboundRejectNoDelivery.InboundReject_NoApplication_Logged`; a failed parse writes no record → RED both instances of
  `Refusal108InboundRejectLateParse.InboundReject_LateParseFailure_RecordFieldsAbsent`; the late-parse close run on every path → RED that cell's
  no-Application instance (the session must stay up).
- [X] T189 `src/session/session.cpp`: M-36, two arms: step 3a's correct-identity branch processes nothing → RED
  `Refusal108IdentityWaitCorrect.IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent` (its `fromAdmin` count and its reset)
  except its two `Seq0_KnobOn` instances; that branch's reset made whatever the frame class → RED those two.
- [X] T190 `src/session/session.cpp`: M-37, step 3a's identity test removed. RED:
  `Refusal108IdentityWaitWrong.IdentityWait_WrongIdentityLogout_EndsUnprocessed` (its `fromAdmin` count and its reset), except
  its `Seq0` instances (S-R80 (1); teeth M-33's first arm).
- [X] T191 `src/session/session.cpp`: M-38, E-1 step 5c removed. RED: `Refusal108AbsentCompId.AbsentCompId_Reason1_StaysUp` (its
  non-validating and 35=5 instances) and every row of `Refusal108PrecedenceAbsentCompId.Precedence_AbsentCompId` except T099's
  three pins (S-R58 (2)).
- [X] T192 `src/session/session.cpp`: M-39, step 5c keyed on the empty view instead of the presence bits. RED:
  `Refusal108.AbsentCompId_EmptyCompIdLogout_Reject9`.
- [X] T193 `src/session/session.cpp`: M-40, step 5c moved behind Guard (3). RED: `Refusal108PrecedenceAbsentCompId.Precedence_AbsentCompId`'s row
  at step 6.
- [X] T194 `src/session/session.cpp`: M-41a, step 5a's branch at the validate gate's slow path. Arm 1: its FR-025 test
  deleted → RED the timing (i) rows of W1, W3 to W7 of `Refusal108PrecedenceOwnLogoutOnWire.Precedence_OwnLogoutOnWire`. Arm 2: every read after the
  branch's own suspension deleted (the post-consume and the pre-leaf read) → RED its timing (ii) rows. Where the
  implementation shares one read between branches, the shared read's mutant names every branch's rows, and the PR says so.
- [X] T195 `src/session/session.cpp`: M-41b, step 5b's branch, the same two arms over the same pairs' non-validating rows.
- [X] T196 `src/session/session.cpp`: M-41c, step 5c's branch, the same two arms over W8 and W9.
- [X] T197 `src/session/session.cpp`: M-42, Guard (3)'s site, three arms: its FR-025 test deleted → RED the timing (i) rows of
  W2 and W11 to W14; every read after its own suspension deleted → RED the timing (ii) rows of W2 and W12; its ending
  called while the predicate holds (spec D-23 reverted) → RED the (b3) rows of W2 and W11 to W14 and the (b3) instances of
  `Refusal108OwnLogoutOnWire.OwnLogoutOnWire_NoReject`'s stale-52 sub-case.
- [X] T198 `src/session/session.cpp`: M-43a, stage 1's refusal of an absent 52 (the condition (52, 1), S-R57 (2)), two arms:
  its FR-025 reads skipped under that condition → RED the W10 rows with an absent 52; every read after its own suspension
  skipped under it → RED W10's timing (ii) row at 12 with that 52.
- [X] T199 `src/session/session.cpp`: M-43b, the same two arms for an empty 52 (the condition (52, 4)).
- [X] T200 `src/session/session.cpp`: M-43c, the same two arms for an unparseable 52 (the condition (52, 6)).
- [X] T201 `src/session/session.cpp`: M-44, the identity arm's reads after its persist deleted (E-6 step 1b, with step 2's
  pre-leaf read for a CompID and step 3's read before `send_ending_logout_` for a BeginString). RED:
  `Refusal108CloseLogoutInFlight.Identity_CloseLogoutInFlight_Absorbed`'s post-persist instances.
- [X] T202 `src/session/session.cpp`: M-45, stage 1's FR-025 read hoisted to `on_inbound_active_poss_dup_`'s entry. RED:
  `Refusal108.OwnLogoutOnWire_Stage1ConformsControls`.
- [X] T202a `src/session/session.cpp`, `src/config/scalar_mappers.cpp`: M-46 (row 13's 1409 half), two arms: the option
  never reaches the too-low Logout writers → RED every row of `Refusal108TooLowLogout.SessionStatus1409_OnFixt_TooLowLogouts`; the
  TOML scalar's mapper dropped → RED `Refusal108.SessionStatus1409_TomlKey` and the rows of
  `Refusal108TooLowLogout.SessionStatus1409_OnFixt_TooLowLogouts`.
- [X] T202b `src/session/session.cpp`: M-47 (rows 17 and 19), two arms: `on_inbound_active_from_admin_failed_` writes a fixed
  3 → RED `Refusal108.AdminVeto_ReasonFromError`, `Refusal108.Tc7_InboundRejectVetoed_RejectOfReject`; the Reset-mode
  veto passes a fixed 3 → RED `Refusal108.SequenceResetVeto_DerivedReason_NotApplied`.
- [X] T202c `src/session/session.cpp`: M-48 (rows 23 and 24b), `on_inbound_active_unsupported_` back to Reject 373=3 on
  every arm. RED: `Refusal108.Unsupported_Undefined_Reason11`, `Refusal108.Unsupported_Defined_Bmr380Is3`,
  `Refusal108.Unsupported_Fix41_TextReject`, `Refusal108.DupLogonNoApplication_Reason99`.
- [X] T202d `dictionaries/FIXT11.xml` and the code regenerated from it (protocol step 2's dictionary case): M-49, 1409's
  values 9 and 10 removed. RED: `Refusal108.InboundLogon1409Is9_ValidatingFixt_Accepted`. Revert restores the generated
  tree too (`git -C "$M" restore . && git -C "$M" clean -fd` covers it; check `git -C "$M" status --porcelain` is empty).
- [X] T202e `include/fixpp/wire/validator.hpp`: M-50 (row 4), the format check reports `wire_field_value_out_of_range` in
  place of `wire_invalid_field_format`. RED: `ValueChecks108.BadFormat_Reason6`, `Refusal108Tc14.Tc14_Validating`'s 14f
  instances.
- [X] T202f `src/session/session.cpp`: M-51 (row 6), two arms: the identity sub-arm's Reject 9 deleted → RED
  `Refusal108.Tc2k_CompIdMismatch_Reject9With371_Logout`; with both CompIDs wrong, 371 names 56 → RED
  `Refusal108.Tc2k_BothWrong_371Is49`.
- [X] T202g `src/session/session.cpp`: M-52 (FR-013's claim), two arms: the step 0a claim not handed to
  `send_ending_logout_` (no re-claim) → RED both instances of `Refusal108ClaimsMark.IdentityLogout_ClaimsPendingMark`; the pending
  receipt not taken with the claim, only at the reset point (S-R80 (2)) → RED
  `Refusal108TerminalCloseInPersist.Identity_TerminalCloseDuringAdvancePersist_WritesNothing/TerminalClose` and
  `Refusal108.Identity_ClaimHoldsReceipt_CloseWaitsForReset` (its hold of the claim's `reset_to`).
- [X] T202h `src/session/session.cpp`: M-53 (S-R27 on the CompID arm), the CompID arm consumes a 35=4 or a 35=A too. RED:
  `Refusal108Tc2kNotConsumed.Tc2k_SequenceResetAndLogon_NotConsumed` (its NextNumIn).
- [X] T202i `include/fixpp/wire/validator.hpp`: M-54 (row 4), the has-value test deleted for every type. RED:
  `ValueChecks108.EmptyValue_EveryType_Reason4`, `Refusal108Tc14.Tc14_Validating`'s 14d instances,
  `Refusal108.EmptyMsgSeqNum_Validating_Reason4_45Is0`.
- [X] T202j `src/session/session.cpp`: M-55 (S-R41, the record's encoding), an absent 45, 371 or 373 written by
  `from_u64(0)` (the encoding before S-R41). RED: `Refusal108InboundRejectRecord.InboundReject_Record_AbsentVsZeroVsNonNumeric`'s absent instance.
- [X] T202k `src/session/session.cpp`: M-56 (S-R56), S-R56's read removed from the identity arm's reads after its persist
  (`own_logout_on_the_wire_()` kept). RED: `Refusal108TerminalCloseInPersist.Identity_TerminalCloseDuringAdvancePersist_WritesNothing/TerminalClose`;
  one arm per Phase 12 site (T096d), each RED at that site's terminal-close instance. Expected survivor: Guard (3)'s read
  after Reject 10's write (S-R59 (3), quickstart M-56); the Reset-mode veto has no such read (S-R60 (7)).
- [X] T203 The spurious-hit arms (quickstart §4): for every cell that waits on a frame or an ending (the identity
  Logout and its wait's bound: the `Tc2i_*`, `Tc2k_*`, `IdentityWait_*`, `*_ReplyNoWait_*` and
  `Precedence_OwnLogoutOnWire` (b1) cells), delete the mechanism under test in `$M` and assert RED; each bounded wait's
  budget is derived from `logout_disconnect_timeout_ms`, not chosen. Record per cell.
- [X] T204 Close the mutant table: every M-n and arm with its RED cells, or a vacuous result reported to the
  orchestrator. SC-001's per-row revert reading is this table: for every class-table IN row (row 30 aside, SC-008) and
  every C-9a pair whose answer moves, at least one mutant's RED set holds one of that row's witness cells (contract C-9,
  C-9a). A row with none goes to the orchestrator.

---

## Phase 19: Polish part 3 — benchmarks, allocation, fuzz (Article VIII §2, §3, §5; XV §1; VII §7; S-R15; research D6, D16)

- [X] T205 The paired benchmarks (quickstart §6; S-R15, a merge condition): every row T015 found (re-run its recipe at
  the head first; `bench/wire/validate_group_bench` is in the set, S-R37), run base-against-candidate on one machine, A-B-A-B, min-per-tree, both trees built `linux-clang-release`
  at equal-length paths (pad the base path; `cmp` the `.text` sizes), before the first labelled push. Record each
  benchmark's delta for the PR body. A slowdown over +5 % goes to the PR thread for the owner's ratification (R-W1-4 form;
  §VIII.2's recorded approval). Record too the replay path's bound: the scan bench's delta times the scan calls per
  replayed frame (research D6). `bench/ci-suite.txt` is unchanged.
  Ticked on the record: S-R104 (the rulings record, its T205 clause).
- [X] T206 `tests/alloc_guard/test_544_run_thread_windows.cpp`, `tests/alloc_guard/CMakeLists.txt` (research D16; plan
  Constraints): a Release mallocnesia window for an in-sequence inbound Reject in Active with an accepting `fromAdmin` (the
  record included), one for the same frame on a session with no Application (the record-only parse), and one for an
  in-sequence GapFill (123=Y) with sequence validation on and an accepting `fromAdmin`, beside
  `alloc_guard_544_wa_active_heartbeat_mallocnesia` and in its registration's form (a row of the `_b35_rig_cells` list,
  so the registration gives it the `mallocnesia` label and its verdict properties; then label `108` appended under
  `if(TEST …)`, as the 101 and 103 windows append theirs), each with a known positive planted at the window's tail. In a Linux Release tree on `/mnt/wsl/fixppbuild`: run the known positive
  `alloc_guard_aligned_new_positive_control_mallocnesia` first (it must report its `aligned_alloc`), then the existing 544
  windows and the new ones (re-derive the names from the CMake file; a count of 0 tests fails the step). Then the
  population checks: `ci/test-mallocnesia-population.sh` and `python3 tools/check_mallocnesia_population.py --build-dir
  <that tree>` with the `--min-gates` value `.github/workflows/tier1.yml` passes (read it there, not from here). Zero is
  expected; a residual amends `L-497-1` (T146 is re-opened) and goes to the orchestrator. The refusal arms claim no
  zero (544 R-6, R-7).
- [X] T207 `tests/fuzz/fuzz_session_recovery_admin_parse.cpp`, `tests/fuzz/fuzz_wire_validator.cpp` and their corpus
  directories (re-derive the harnesses that reach the scan: `git grep -l scan_frame_header -- tests/fuzz`): the scan
  harness asserts `first_empty_tag` names an empty field whenever it is set and that each presence bit is set exactly when
  the frame carries that tag before any fault; the validator harness asserts that a `wire_field_value_empty` result names
  a field whose value is empty and a `wire_invalid_field_format` result one whose value is not (research D6); both corpora gain frames with empty values in and out of the excluded tags
  and malformed values (Article VII §7). Prove each invariant can fire: a seeded violation in `$M` must crash its harness.
  Run each corpus, then a fuzz run of at least 10 minutes per harness (Article VII §7), under `linux-clang-asan` with
  `FIXPP_BUILD_FUZZ=ON`; record each run's duration and executions.

---

## Phase 20: Polish part 4 — verification and mandatory close-out (quickstart §5, §7)

**Order**:
1. `/simplify`.
2. The static checks.
3. The targeted sanitizer lanes.
4. Coverage.
5. MSVC.
6. The ONE full ctest.
7. gcc-release, the whole pytest suite and every buildless Tier 1 step, re-run last.
8. `/speckit-verify`.
9. The follow-up check, the PR body, Gate B.
10. The labelled push, in the final sign-off order.

One build or ctest at a time throughout.

- [X] T208 **(orchestrator)** `/simplify` over the implementation diff. The orchestrator triages; the implementer
  sub-agent applies the accepted items (Article XVI §6, §7), behaviour-neutral, one commit per item or group; then `-L 108`
  and the touched labels re-run.
  Ticked on the record: S-R104 (the rulings record, its T208 clause).
- [X] T209 clang-format on the changed lines of the touched files only (S-R86 (2); never `specs/`, never `include/fix/c_api/*.h`):
  `git diff --name-only --diff-filter=d origin/main...HEAD -- src include tests | grep -E '\.(cpp|hpp|h)$' | grep -vE '^include/fix/c_api/' | xargs git clang-format --diff origin/main --`
  (rc 0 and no diff printed: clean).
- [X] T210 clang-tidy, cppcheck (the local 2.22 first on PATH) and IWYU on the touched `src/` and `include/` files (Article
  IX §4). Each new finding against `$B` is fixed or dispositioned; a seeded control must be reported in every TU; a TU
  that cppcheck abandons is not clean.
- [X] T211 Targeted sanitizer lanes (quickstart §5; Article IX §2). First re-derive the binary set at the head with the
  Test-scope recipe (Execution rules) and diff it against T016's record; a binary the record lacks is added to it and the
  difference recorded. `linux-clang-asan` and `linux-clang-ubsan` on that set (`session_106_tests`' new cells and every
  re-pinned binary included) and the fuzz corpus runs; `linux-clang-tsan` on the session binaries of that set. On TSan, the `IdentityWait_*`,
  `Identity_*`, `OwnLogoutOnWire_*` and `Precedence_OwnLogoutOnWire` cells are also run by binary,
  `session_108_tests --gtest_filter='<those cells>' --gtest_repeat=50` (not ctest's `--repeat`, which would repeat the
  whole grouped binary), because the identity wait and the GapFill dispatch run on the strand with the liveness loop. No
  `windows-msvc-asan`. A report is a defect until disproven by a reproduction or a client-path analysis. Record each
  lane's entries, test count and skip count.
- [X] T212 Coverage of added lines (Article IX §1, diff coverage 95/85, no uncovered error path), from fresh
  per-binary profraw of the targeted set. Every uncovered added line or branch is tested or waived with a one-line
  rationale; the identity Logout's and the shaped Text's build-failure exits are named (covered by
  `Refusal108DoesNotFit.IdentityLogout_DoesNotFit_StillDisconnected`, or assessed here).
- [X] T213 **(orchestrator)** windows-msvc-debug in PARENT `/mnt/c/temp/fixpp`: take `.sandbox-lock` (PARENT
  `research/G19-fix-fpml-iso20022/msvc-local-build-procedure.md` Step 0; a lock held by someone else, W2 included, means
  stop and ask the owner); build with `-k 0`, before the first labelled push: `fixpp`, `fixpp_capi`, every binary of
  T016's recorded set, re-derived at the head with the Test-scope recipe (Execution rules) and diffed against T016's
  record as T211 does (each re-pin task's binaries included), every bench T015's recipe
  finds at the head (T205's set), and the codegen targets that regenerate from `dictionaries/FIXT11.xml` (re-derive: `git grep -lnE 'FIXT11' -- '*CMakeLists.txt' cmake`). Run the test targets
  targeted. Check new identifiers against the `<windows.h>` macro class (`near`, `far`, `min`, `max`, `small`, `ERROR`,
  `IN`, `OUT`). Release the lock.
- [X] T214 ONE full `ctest --preset linux-clang-debug --no-tests=error -j3` (Article XVII §7), the last test run before
  the labelled push, in `$V` (created with `git worktree add --detach` at the head on `/mnt/wsl/fixppbuild`, reconfigured
  with rc 0, every target built `-j5 -k 0`: this is also C-5's full `-k 0` build after the by-value types grew). Read the
  sandbox lock first. Record the count, every failure and its attribution, and the SHA for the PR body's
  `local build: green on linux-clang-debug @ <sha>` line.
- [X] T215 `linux-gcc-release` `-Werror` build of the library and the touched targets, `ninja -k 0`, no error and no warning;
  then the targeted set on it.
- [X] T216 The WHOLE pytest suite, `python3 -m pytest bindings/python/tests`, with the debug tree's module rebuilt
  (§X.7: in-repository consumers re-run; the 1.21 version pins T144 moved). Record passed and skipped counts.
- [X] T217 Every buildless Tier 1 step, derived from `.github/workflows/tier1.yml` and run locally (`ci-script-pins` all
  its steps, `check-layers`, `co-spawn-closure-audit`, `ci/pump-census.sh` against `ci/expected-pump-sites.txt`). Also read
  the diff's added lines for `co_spawn`, `mutex` and `replay_gate` (plan Constraints: none added) and record each hit.
- [X] T218 Comment-claim lint: PARENT `.claude/scripts/check-comment-claims.py --root PARENT/research/G19-fix-fpml-iso20022/library --base origin/main`;
  read the added runtime strings (the log format string, the Logout Texts) and inventories by hand.
- [X] T219 Line-citation gate: `python3 tools/check_line_citations.py --range origin/main..HEAD` and
  `--shift-audit origin/main..HEAD`. The feature's own `specs/` bundle is charged.
- [X] T220 The censuses at the head: C-1 (SC-005: no call site passes 3), C-6 (every manifest entry has a row of
  `Refusal108TooLowLogout.SessionStatus1409_OnFixt_TooLowLogouts` and every row an entry), E-1's leaves and C-9a's grid regenerated
  (T011's recipe; a cell that moved since the bundle goes to the orchestrator), SC-009's recipe (every hit
  re-pinned or a pin). Each first shows its known positive. For C-9a's grid, T011's scope (rows checked against the
  leaves) is accepted (S-R94 (4)).
- [X] T221 T017's list re-read at the head (`$T`, `linux-clang-debug`), plus every pin task's cells: T021, T035, T036,
  T044 (its 14e sub-case), T052, T053, T054, T054a, T063, T071, T082, T090, T097 (its validating non-Logout instances),
  T106, T112 (`Refusal108.RejectNumberedBeforeLogout_CloseDuringStore`), T130, the absorption pins T084a keeps, and the
  helpers' leaf pins C-9a "Leaf pins" names (S-R45; T011 read them on the base and wrote the two new ones). Every
  pin passes with its assertions unmodified (FR-022; SC-009); `git diff origin/main...HEAD -- <each pin's file>` shows no
  edit to a pin's assertions.
- [X] T222 B&L checks in the parent, each with its self-test or a seeded miss first: PARENT
  `.claude/scripts/check_bl_citations.py` (every B&L id a row or a source comment cites has a definition) and
  `.claude/scripts/check_bl_delta.py gate --feature 108-inbound-refusal-reasons`; the cell names B&L rows cite are checked
  once by hand against the head binaries' `--gtest_list_tests`, the method recorded (S-R94 (5); no new script). Record the
  B&L delta for Gate B.
- [X] T223 **(orchestrator)** `/speckit-verify 108-inbound-refusal-reasons` (Article XVII §8): targeted only, plus the ONE full
  ctest of T214. It writes `.specify/decisions/108-inbound-refusal-reasons-verify.md`. As the last actions before
  any labelled push, re-run T209 (its changed-lines form, S-R86 (2)), T218, T219, T217 and T222.
  Ticked on the record: `108-inbound-refusal-reasons-verify.md` (PARENT `decisions/speckit/`), its verdict and waivers.
- [X] T224 **(orchestrator)** Before merge: every follow-up F-1 to F-10 that T143 filed exists, carries its
  labels, and is placed in PARENT `issue-batches.md` (FR-024); the S3 row of that file names the PR.
  Ticked on the record: S-R104 (its T143 clause) and PARENT `issue-batches.md`'s S3 row, which names PR #776.
- [X] T225 **(orchestrator)** The PR body, written before the gate labels and before CI runs (an edited body re-queues the
  matrix). It states: C-ABI 1.21 BREAKING (behaviour only) with its `version.h` entry; `build_logout`'s symbol and
  `sizeof(SessionConfig)` and `Session`'s layout change; the bench deltas (T205); the `local build` line (T214); the Gate A
  outcome and, after it, the Gate B outcome; the owner-review flags of every S-R in the rulings record (re-derived from the record when the body is written; D-8
  flagged specifically, S-R14);
  #727's verdict; the closing keywords for #612, #684, #694, #734, #738, #745, and #727 (fixed, or refuted by its cell).
  `closingIssuesReferences` is read back: a keyword fires inside a negation, in the body and in commit messages, so no
  follow-up issue and no issue outside that list may be closed. Then the final sign-off order: body → labels in one API
  call → wait about 2 minutes → push last.
  Ticked on the record: PR #776's body, written before the gate labels.
- [X] T226 **(orchestrator)** `/gate-b` on the PR. Its preconditions: the verify record non-RED, T230 non-failing,
  the B&L delta recorded (T222). Every fixer round re-runs the touched cells only, then T223's last
  actions.
  Ticked on the record: `108-inbound-refusal-reasons-gateb.md` (PARENT `decisions/speckit/`).
- [X] T227 `/mnt/wsl/fixppbuild/fixpp-108-base`, `/mnt/wsl/fixppbuild/fixpp-108-mutants`,
  `/mnt/wsl/fixppbuild/fixpp-108-verify`: remove `$B`, `$M` and `$V` (`git worktree remove`, then `git worktree prune`) once
  every RED reading, mutant and the full ctest are recorded. Never `fixpp-parallel`, never the MSVC sandbox.
  Ticked on the record: the orchestrator's cleanup after the merge; re-check with `git -C <tree> worktree list` and `ls /mnt/wsl/fixppbuild`.
- [X] T228 **(orchestrator, post-merge)** Close-out per `.specify/close-out.md` §1: a `CLAUDE-history.md` entry for
  `108-inbound-refusal-reasons` (newest first: B65 + B106, the PR and squash SHA, the issues closed, the B-108 rows, the C-ABI
  line); `CLAUDE.md`'s "Last merged FEATURE" line names 108 and 107's moves to `CLAUDE-history.md` only; late brain edits to
  `main`; PARENT `issue-batches.md`'s S3 row marked done; then the post-merge reset of the main checkout and the purge of
  the merged branch, locally and on the remote; W2 needs no rebase: it merges before 108 (S-R82).
  Ticked on the record: the 108 close-out docs commit on `main` (this tick, `CLAUDE-history.md`, `CLAUDE.md`, `brain/log.md`); PARENT `issue-batches.md`'s S3 row; the reset and the purge, by the orchestrator.

### Mandatory close-out tasks (ALWAYS emit — Gate-B preconditions, Article XVII §8)

- [X] T229 **Catalogue close-out**: `spec/feature-catalogue.md` and `spec/coverage-index.md`.
  1. Read `spec/feature-catalogue.md` for every OFFICIAL row whose Feature column names 108, or whose subject is B65, B106,
     #612, #684, #694, #727, #734, #738 or #745: `grep -nE '108-inbound|B65|B106|#612|#684|#694|#727|#734|#738|#745' spec/feature-catalogue.md`,
     with a seeded row first.
  2. Then the rows of this feature's normative references by subject: TC-005 (the #612 narrowing lifts: "neither
     delivered to fromAdmin nor logged" goes, and "no Reject of a Reject" is restated with the veto), TC-010 (14d and
     14f, 14e kept, witnessed on FIX.4.2, FIX.4.4 and FIXT.1.1; the row's status set by the sub-cases still open, F-6), and
     the TC rows for 2(i) and 2(k), which cite their new cells.
  3. Flip each feature-owned row to `done` with the PR, its evidence and its `spec/coverage-index.md` entry (whose
     prerequisites T147 added), or record "none owned" after the check.
  4. A row this feature amends but does not own gets a dated "108 amends this row" note naming B-108-1 and its witnesses
     (cell names checked against `--gtest_list_tests`); its state does not change.
- [X] T230 **Feature-completeness audit (MUST be the FINAL task)**: against the final head, check that:
  1. every task of this file is `[X]` or carries a waiver rationale (T228 and T227 recorded as
     pending where the merge has not happened);
  2. the traceability tables below hold: every FR and SC maps to a landed cell and a landed implementation (re-read cell by
     cell against `--gtest_list_tests`); every class-table IN row and every moving C-9a pair maps to a GREEN cell that was
     RED on the base; every mutant M-1 to M-56 (with M-16b, M-16c, M-16d and each lettered arm) and the spurious-hit arms
     map to a recorded RED or a named ruling; and, row by row, every class-table IN row (row 30 aside) and every moving
     C-9a pair has at least one mutant whose recorded RED set holds one of its witness cells (re-derived from quickstart
     §4 against contract C-9 and C-9a, not read from T204's table alone); every contract clause maps to a landed cell or its named instrument;
  3. every feature-owned OFFICIAL catalogue row is `done` with its `coverage-index.md` entry (T229).

  Record the verdict, 100 % or fully waived, in `.specify/decisions/108-inbound-refusal-reasons-completeness.md`, with a
  pointer from the verify record's `## Completeness` section. Re-run it after any Gate B fix round that changes a cell, a
  mechanism or a row.

---

## Traceability: FR/SC → tasks

| Requirement | Cells | Implementation / record |
|---|---|---|
| FR-001 | T043, T044, T045, T046, T046a | T026, T027, T049 |
| FR-002 | T043, T044 | T049 |
| FR-003 | T043 | T049 |
| FR-004 | T051, T052, T053, T054, T054a, T055 | T058, T059 |
| FR-005 | T019, T020, T021, T031, T032, T033 | T028, T029, T040 |
| FR-006 | T022, T031 | T027, T039, T009, T042 |
| FR-007 | T034, T035, T036 | T041 |
| FR-008 | T061, T062 | T068 |
| FR-009 | T061, T063, T052 | T067 |
| FR-010 | T076, T077 | T085, T086 |
| FR-011 | T078, T079 | T085a, T086a |
| FR-012 | T076, T080, T045, T055, T099 | T085, T085a, T059, T102 |
| FR-013 | T078, T081, T082, T088, T089, T090, T091, T092 | T086, T086a, T094, T095 |
| FR-014 | T070, T071 | T074 |
| FR-015 | T033 | T040 |
| FR-016 | T105, T107 | T110 |
| FR-017 | T104, T106 | T110 |
| FR-018 | T129, T130 | T014, T134, T135 |
| FR-019 | T131 | T136 |
| FR-020 | T138 | T140, T141 |
| FR-021 | T018, T126, T127a, T127b | T127 |
| FR-022 | T017, T221, T011, T045, T046, T054a, T055, T064, T107, T099, T116, T117, T118, T119 | T220 |
| FR-023 | — | T145a, T146, T147, T148 |
| FR-024 | — | T143, T224 |
| FR-025 | T112, T112a, T113, T113a, T114, T115, T115a, T116, T117, T118, T119 | T094, T121, T122, T123, T124 |
| FR-026 | T097, T098, T099 | T101, T102 |
| SC-001 | every RED task (T023, T037, T047, T047a, T056, T056a, T065, T072, T083, T083a, T093, T100, T108, T120, T120a, T120b, T120c, T132, T139) | T204, T230 |
| SC-002 | T044, T051 | T049, T059 |
| SC-003 | T061 | T068, T229 |
| SC-004 | T076, T078, T080 | T085, T085a, T086, T086a |
| SC-005 | T022 | T009, T042, T153, T220 |
| SC-006 | T130 | T135 |
| SC-007 | T138 | T140, T141 |
| SC-008 | T018, T126, T127a, T127b | T127, T225 |
| SC-009 | T017, T221 | T012, T220 |
| SC-010 | T020 | T145, T158, T173 |

## Traceability: class-table rows → tasks

| Row | Disposition | Tasks |
|---|---|---|
| 1, 1a, 1b, 3, 8, 13, 13a, 13b, 13c, 14, 15, 16, 22, 27 | CONFORMS / OUT | T017, T221 (row 3 also T112) |
| 2 | CONFORMS | T054, T017 |
| 4 | IN | T043, T044, T045, T046, T046a, T049, T202e, T202i |
| 4 / 4b, 35=5 half | OUT | T052, T171 |
| 4b | IN | T051, T053, T054, T054a, T055, T058, T059, T155 |
| 5 | IN | T076, T077, T085, T086, T087d, T087e |
| 6 | IN | T078, T079, T081, T085a, T086a, T202f, T202g, T202h |
| 5, 6 (the identity wait) | IN | T088, T089, T090, T091, T092, T094, T095 |
| 6a | IN | T097, T098, T099, T102 |
| 7 | IN (35=5 half OUT) | T063, T064, T067 |
| 9, 11 | CONFORMS | T106, T115a |
| 10 | IN | T104, T110 |
| 12 | IN | T105, T107, T110 |
| 13 (1409) | IN | T129, T130, T135, T202a |
| 17 | IN | T031, T019, T022, T040, T029, T202b |
| 18 | IN | T061, T062, T068 |
| 19 | IN | T033, T040, T202b |
| 20 | CONFORMS | T071 |
| 21 | IN | T070, T074, T163 |
| 23 | IN | T034, T041, T202c |
| 24a | OUT | T035 |
| 24b | IN | T035, T041, T202c |
| 25 | IN (reason) | T032, T039 |
| 26 | IN (reason) | T032, T040 |
| 28 | CONFORMS | T036 |
| 30 | IN (conditional) | T018, T126, T127a, T127b, T127 |
| #745 | IN | T138, T141, T141a |
| FIXT11 1409 | IN | T131, T136, T202d |
| S-R18 (FR-025) | IN | T112, T112a, T113, T113a, T114, T115, T115a, T121, T122, T123, T124 |
| SC-010 | — | T020, T145 |

## Traceability: C-9a pairs → tasks

| Pairs | Witness TEST_P | Tasks |
|---|---|---|
| B1, B2 | `Refusal108OrderBeginString.Order_BeginStringBeforeValidation` | T076, T085, T159 |
| T1, T2 | `Refusal108OrderSendingTime.Order_SendingTimeBeforeCompId` | T080, T085, T160 |
| E1, E2, E3, KS, E10, KG, E11, E12, E12m, E13, E14, E15, E16, E17 | `Refusal108Precedence.Precedence_EmptyValue` | T045, T055, T049, T059, T182, T155 |
| E4, E5, E5a, E5m, E5b, E6, E6a, E7, E8, E8b, E9, E9a, E9b, E9m, E9n, K1, K1m, K1n, K2, K2n, E18 | `Refusal108Precedence.Precedence_EmptyValue` | T046, T055, T049, T059, T155, T181, T182 |
| R1 to R9, RK, RKn | `Refusal108Stale52.Precedence_InboundRejectStale52` | T064, T067, T183 |
| S1 to S5 | `Refusal108PrecedencePossDup52.Precedence_PossDupLogoutUnparseable52` | T107, T110, T167 |
| A | `Refusal108PrecedenceAbsentCompId.Precedence_AbsentCompId` | T099, T102, T191, T193 |
| W1, W3, W4, W5, W6, W7 | `Refusal108PrecedenceOwnLogoutOnWire.Precedence_OwnLogoutOnWire` | T116, T121, T194, T195 |
| W2, W11, W12, W13, W14 | `Refusal108PrecedenceOwnLogoutOnWire.Precedence_OwnLogoutOnWire` | T117, T122, T197 |
| W8, W9 | `Refusal108PrecedenceOwnLogoutOnWire.Precedence_OwnLogoutOnWire` | T118, T121, T196 |
| W10 | `Refusal108PrecedenceOwnLogoutOnWire.Precedence_OwnLogoutOnWire` | T119, T124, T198, T199, T200 |

## Traceability: mutants → tasks

| Mutant | Task | Mutant | Task | Mutant | Task |
|---|---|---|---|---|---|
| M-1 | T152 | M-16 | T167 | M-31 | T184 |
| M-2 | T153 | M-16b | T168 | M-32 | T185 |
| M-3 | T154 | M-16c | T169 | M-33 | T186 |
| M-4 | T155 | M-17 | T170 | M-34 | T187 |
| M-5 | T156 | M-18 | T171 | M-35 | T188 |
| M-6 | T157 | M-19 | T172 | M-36 | T189 |
| M-7 | T158 | M-20 | T173 | M-37 | T190 |
| M-8 | T159 | M-21 | T174 | M-38 | T191 |
| M-9 | T160 | M-22 | T175 | M-39 | T192 |
| M-10 | T161 | M-23 | T176 | M-40 | T193 |
| M-11 | T162 | M-24 | T177 | M-41a, M-41b, M-41c | T194, T195, T196 |
| M-12 | T163 | M-25 | T178 | M-42 | T197 |
| M-13 | T164 | M-26 | T179 | M-43a, M-43b, M-43c | T198, T199, T200 |
| M-14 | T165 | M-27 | T180 | M-44 | T201 |
| M-15 | T166 | M-28 | T181 | M-45 | T202 |
| M-16d | T169a | M-29 | T182 | M-46 | T202a |
| M-47 | T202b | M-30 | T183 | M-48 | T202c |
| M-49 | T202d | M-50 | T202e | M-51 | T202f |
| M-52 | T202g | M-53 | T202h | M-54 | T202i |
| M-55 | T202j | M-56 | T202k | spurious-hit arms | T203 |

## Traceability: contract clauses → tasks

| Clause | Tasks |
|---|---|
| C-1.1 to C-1.5 | T019, T020, T025, T029 |
| C-1.6 | T021, T028, T179 |
| C-2.1 | T043, T044, T049 |
| C-2.2, C-2.4 | T046a, T051, T053, T054, T054a, T058, T059 |
| C-2.3 | T076, T080, T099, T085 |
| C-3.1, C-3.5 | T031, T032, T033, T040 |
| C-3.2, C-8.4 | T061, T062, T068 |
| C-3.3 | T061, T063, T067 |
| C-3.4 | T070, T074 |
| C-3.6 | T061, T145, T146 |
| C-3.7 | Phases 12a to 12d (T112, T112a, T113, T113a, T114, T115, T115a, T121, T122, T123, T124) |
| C-4.1, C-4.2 | T076, T077, T078, T079, T086, T086a, T087d, T087e |
| C-4.3 | T081, T082, T086a, T088, T089, T090, T091, T092, T094, T095 |
| C-4.4 | T076, T080, T085, T085a |
| C-4.5 | T097, T098, T099, T102 |
| C-5 | T034, T035, T041 |
| C-6 | T104, T105, T107, T110 |
| C-7 | T014, T129, T130, T131, T134, T135, T136 |
| C-8.1 | T138, T141, T141a |
| C-8.2 | T144 |
| C-8.3 | T018, T126, T127a, T127b, T127 |
| C-9, C-9a | T011, T017, T221, T220 and the cell tasks above |

## Dependencies and execution order

- **Phase 0** blocks everything. **Phase 1** blocks every code phase.
- **Phase 2** (the error slot, the map, the shaping step) blocks Phases 3 to 15: every Reject they add goes through it.
- **Phase 3** before Phases 6, 7 and 12c (the veto reason is read by the inbound Reject's and the GapFill's vetoes).
- **Phase 4a** → **Phase 4b** → **Phase 5a** → **Phase 5b** (S-R38, cells-then-code: 4b's code turns 4a's cells GREEN
  and 5b's code turns 5a's; 5a's T055 instantiates the TEST_P 4a's T045 creates; S-R37's split keeps the original Phase 4
  before Phase 5). `H4a` and `H5a` are RED; no labelled push happens between Phase 4a and 4b, or between 5a and 5b.
- **Phase 5b** before Phases 6 (35=3's empty value on a non-validating session), 8a (BeginString moves ahead of step 5b),
  10 and 11 (the presence bits).
- **Phase 6** before Phase 8a (Guard (3) checks 35=3 before the CompID check moves behind it).
- **Phase 8a** → **Phase 8b** → **Phase 9** → **Phase 10** (step 3a precedes step 5c).
- **Phases 12a** → **12b** → **12c** → **12d**, after Phases 3 to 11: they read at every site those phases create; T125
  closes Phase 12.
- **Phase 13** needs only Phase 1's verdict and Phase 2's shape; **Phase 14** needs only Phase 2; both may run any time
  after their dependencies, before Phase 15.
- **Phase 15** after every story phase (it removes Guard (3)'s clock condition); Phase 16's final reading (T145) and Phase
  19's allocation windows come after it, and their sessions have a clock as every cell's does.
- **Phase 16** after Phase 15; **Phases 17 and 18** at `Hm` = the head after Phase 16, batched by file (T151), spanning
  days; **Phase 19** after Phase 16;
  **Phase 20** last, its two mandatory close-out tasks at its end, the completeness audit the final task.

### Parallel opportunities

- Phase 1's censuses marked `[P]` touch only the evidence file's own sections and can run together.
- `[P]` inside a story phase marks a cell task in a file no other open task of the phase touches (the wire file beside the
  session file).
- Phases 13 and 14 have no dependency on Phases 6 to 12d and may be reordered to fill a wait; builds and ctest still run
  one at a time on the machine (Execution rules), so "parallel" means ordering freedom, not concurrent builds.

## Implementation strategy

1. **MVP**: Phases 1 to 3. Every Reject is shaped by the judging table (the validate gate's for MsgType 3) and no Reject carries an implicit 3; vetoes and
   unsupported MsgTypes carry their FIX reason. Checkpoint: SC-005.
2. **US1 complete**: Phases 4a, 4b, 5a and 5b (TC 14 on both session kinds and the empty value's precedence); 4a and 5a
   commit the cells and re-pins RED, 4b and 5b the code that turns them GREEN (S-R38).
3. **US2, US4 (a)**: Phases 6 and 7 (TC 7; the GapFill's `fromAdmin`).
4. **US3**: Phases 8a, 8b, 9 and 10 (TC 2(i), 2(k), 14b; the identity wait).
5. **US4 (b) and FR-025**: Phases 11 and 12a to 12d.
6. **US7, US5, US6**: Phases 13 to 15.
7. **Records, mutants, benches, verification**: Phases 16 to 20.

Each phase and sub-phase ends with a commit `H<n>` (sub-phases: `H4a`, `H4b`, `H5a`, `H5b`, `H8a`, `H8b`, `H12a` to
`H12d`), GREEN at its head except `H4a` and `H5a`, which are RED by S-R38 (cells-then-code; no labelled push before
`H4b` and `H5b`), so each can be handed to one `phase-implementer` invocation.
The lane merges as one PR (S3 = B65 + B106 + #745), after W2 (S-R82).
