---
description: "Task list for 107-too-low-peer-logout"
---

# Tasks: A peer's Logout below NextNumIn — the reset and the callback that every other received Logout gets

**Input**: the bundle `specs/107-too-low-peer-logout/` at `47cf929b` ("107: apply ruling R9"): spec.md (US1 to US4,
FR-001 to FR-015, SC-001 to SC-004, Clarifications), plan.md (Summary items 1 to 10, Constitution Check, Project
Structure, Complexity Tracking, the orchestrator rulings, Unsettled, "Deferred to tasks.md"), research.md (F-1 to F-8, the
**closed enumeration** of received-Logout routes A1 to F1, D1 to D11, Supersession, Risks R1 to R10), data-model.md
(E-1 to E-13), contracts/too-low-peer-logout-107.md (C-1 to C-9) and quickstart.md (sections 1 to 7). Binding rulings:
PARENT `research/G19-fix-fpml-iso20022/decisions/speckit/107-too-low-peer-logout-owner-rulings.md`, R1 to R29 and the
owner's scope answer of 2026-11-28 ("107 - 1": the WHOLE class of R7 stays in 107; nothing is cut back to #719's core and
no scope follow-up is filed).

**Ruling R10 postdates the bundle as read at `47cf929b`,** which listed I-3, U-13 and U-14 as open. This file follows
R10 where it settles them, and T001 applied R10 to the bundle before `/speckit-analyze` and Gate A:
- **I-3 confirmed**: on every mark route a vetoed mark's Reject is written after the Logout that acknowledges or claims
  the mark (research decision D11; the cells of T102 and T106 stand).
- **U-13 outside the class**, like D11f: a pending mark ended by another frame's silent ending keeps its numbers, owes
  no reset, and its `fromAdmin` already ran at receipt (T107, T112, M42 at T124).
- **U-14 included**: with sequence validation off, a PossDup Logout above NextNumIn ends the session as E1 does; the half
  below NextNumIn stays ignored (FIX-SL §4.8.7). Enumeration row E2 therefore splits into **E2-upper** (changes: T134,
  T138, M41 at T143) and **E2-lower** (control: T133, M38 re-aimed at T142).

**Ruling R11 (2026-11-28) postdates the bundle head `ca19a5e6`** and settles T135 as research's section "T135" option
(A). T001a applied it, with the first `/speckit-analyze` report's findings, to the bundle and this file. With sequence
validation off, stage 1 keeps running first. So a 43=Y Logout above NextNumIn whose 122 is missing or unparseable takes
row D7's disposition (a Reject with 373=1, the session stays Active; T134's guard), and one whose 122 is later than 52
takes row D4's (a Reject with 373=10, the Logout, the reset under the knob, no `fromAdmin`; T134's RED cell, T093's
Arm D ending, M43 at T143a). Research decision D7's row-D4 Departures row is widened (T156); no B&L row is added.

**Rulings R13 and R14 (2026-11-28) postdate the checklist audit `454c7136`**, and T001b applied them. R13 (the audit's
blocker, `checklists/state-machine.md` CHK006): the Logout arms of LogoutSent and LogonSent classify the frame by
MsgSeqNum(34) and PossDupFlag(43) for the reset and `fromAdmin` only; whether the frame ends the wait or the arm does
not change (104 DQ-14). New tasks in Phase 6: T075a and T075b (cells), T080a (implementation) and T085a (M44). R14
confirms contract C-9.6's reading of the claiming endings' event, accepts the audit's three design additions for Gate A
(data-model E-9 with T074 and T079, E-13, E-2 with T093), keeps R4's InFlight cells, and files the pre-existing
BeginString or CompID silent ending as fixpp#738 (batch B106).

**Gate A round 1 (2026-11-28) and rulings R16, R17** postdate `b67566f0`; the round-1 rewrite applied the Opus
adversarial review's five root causes and rulings R16 and R17 to the bundle and this file (plan "Gate A"). R16 (row
D11e): the peer's resent Logout's claim reads the mark's veto, no reset, at most one Reject per MsgSeqNum. R17: a
concurrent `close()` closes the transport before the reset completes; cells read R at `close()`'s return. New tasks,
lettered so no ID moves: T054a (M46, row F1), T075c (ruling R15(1)'s pins in LogoutSent and LogonSent), T085b (M45),
T122a (M47, row D11e) and T163b (then named Article XV §1's per-message witness; since round 2 the per-message regression
guard). New cells: row F1's in T040, row D11e's in T106.

**Gate A round 2 (2026-11-28) and rulings R18, R19** postdate `4ec01250`; the round-2 rewrite applied the Opus
adversarial review's two root causes and rulings R18 and R19 to the bundle and this file (plan "Gate A"). R18: the
allocation posture is 544's R-6/R-7 (plan, Constitution Check), with an `L-497-1` condition (7) and a route witness.
R19: every site that claims a pending mark reads its veto, the receipt sub-arm's included, and no received frame
reaches `fromAdmin` twice (row D8b with a mark pending takes row D12's rule). New tasks, lettered so no ID moves:
T054b (M48, row F1's event), T106a (R19's cells), T113a (E-13's claim-site census at `H5`), T122b (M49, R19), T157a
(`L-497-1` condition (7)) and T163c (R18's route witness). Amended: T033 (a statement macro, Gate A round 2 N-2), T043
(steps 1 to 3 and 7, its constraints), T064, T112, T145, T163a and T163b.

**Gate A round 3 (2026-11-28) and rulings R20, R21** postdate `c5c30462`; the R20 pass applied the Opus adversarial
review's root cause 1 and its findings N-1 to N-3 to the bundle and this file (plan "Gate A"). R20: R19's veto read
binds the claim sites where the veto can change an outcome; `close(terminal)` and `note_engine_stop_` read none, and
their data-model E-13 rows state "the same outcome for a vetoed and an unvetoed mark". R21: a targeted Gate A re-run
after the pass. New tasks, lettered so no ID moves: T107a (R20's cells) and T122c (M50, R20). Amended: T112 (the veto
reported only for a moved mark), T113a and T145 (R20's acceptance rule), T156 (N-3), T177 and T182.

**`/speckit-analyze` re-run 4 (2026-11-28)** postdates `2c871b8d`; its findings were applied in "107: analyze re-run 4
findings applied". New task, lettered so no ID moves: T106b (data-model E-13's two D11b escalation readings, Gate A round
3 N-1). Amended: T002, T004, T025 (T106b's rigs), T106a (row D8a's vetoed cell with a mark), T107 and T107a (what
carries connection 2 after a close), T113a and T145 (E-13's second census recipe), T115, T122 and T122b (the new
cells' mutants), T156 (the force-close's lost Reject).
**Ruling R22 (2026-11-28)** widens E-13's second census recipe (T113a, T145) and re-aims M33 at T107a's silent-ending
pair (T107, T107a, T121, and the traceability rows D11f and U-13). R23 (2) supersedes the re-aim.
**Ruling R23 (2026-11-28; Gate A loop instance 2 round 1)** clears the owed reset, with no reset, on every exit of a
claiming ending at which its Logout's writer returned an error (narrowed by R25, below; data-model E-13, research decision D11, C-9.12, T112), widens
research decision D7's no-reset list to an ending Logout of any kind, gives M33 no cell by construction (T121; T022
re-checks the condition) and keys M42's fallback on its scene (T107, T124). New tasks, lettered so no ID moves: T106c
(the leaf-error pair) and T122d (M51). Amended: T022, T106a (N-3), T107, T107a, T112, T121, T124 and T177.
**Ruling R24 (2026-11-28; the instance-2 round-1 rewrite)** confirms that R23 (1)'s rule covers `close(graceful)`'s
phase-1 error exits, a `toAdmin` throw and a failed assign, and rules that a vetoed mark whose claiming Logout fails in
its writer draws no Reject (data-model E-13, C-9.12, T112). New task, lettered so no ID moves: T106d (the phase-1 pair
and the vetoed twin of T106c's D11a cell). Amended: T106c, T112, T122d (M51 arms (c) and (d)), T156 (R24 (2)'s case in
the bounded-recovery departure, added by ruling R25) and T177.
**Ruling R25 (2026-11-28; Gate A loop instance 2 round 2, Opus N-1 to N-3)** narrows R23 (1) and R24 (1): the owed
reset is cleared without a reset only at the claiming Logout writer's `toAdmin`-throw and failed-assignment returns, in
`inbound_logout_leaf_` and `run_logout_phase1`, and every other return of `run_logout_phase1` keeps D11b's reset
(data-model E-13, research decision D11, C-9.12, T112). It pins `ClaimedByGracefulClose_Resets` as the unanswered case
with phase 1's deadline ending the wait (T105), adds M51 arm (e) and widens arm (d) (T122d), gives R24 (2) its vetoed
twins at D11b and D11c and records D11d as a reading (T106d), and adds R24 (2)'s case to T156's departure row (its
keying superseded by R27, below). No new task: the new cells are in T106d. Amended: T022, T105, T106c, T106d, T112, T122d, T156 and T177.
**Ruling R26 (2026-11-28; Gate A loop instance 2 round 3, Opus N-1 and N-2)** records a vetoed claim's owed Reject in
the `Session` field that holds the owed reset, set to `none` at the same two writer returns in both writers, and has
every writer of that Reject read it there; the `run_logout_phase1` out-parameter is dropped (data-model E-13, research
decision D11, C-9.12, T112). It adds reading (ii)'s twin with the give-up's `toAdmin` throwing while close waits
(T106d), widens M51 arm (d) to close's waiting route (T122d), has T022 settle whether phase 1's return for a Logout
already in flight is reachable once `closing` is committed, and sizes `ClaimedByGracefulClose_Resets`'s close grace for
its real-time witness, with arm (e) killed only when the witness is met and R fails (T105, T122d). No new task: the new
cell is in T106d. Amended: T022, T105, T106b, T106d, T112, T122d and T177.
**Ruling R27 (2026-11-28; after Gate A loop instance 2)** supersedes the exit-keyed parts of R23 (1), R24 (1), R25 and
R26: the owed outcome (`none`, `reset` or `reject`) becomes actionable when the claiming Logout's writer assigns that
Logout's MsgSeqNum, at one point per writer (data-model E-13), and every consumer clears an outcome that never became
actionable, with no reset and no Reject (data-model E-13, research decisions D7 and D11, C-9.12, T112). The replay gate's
refusal and the build failure now reset nothing, and neither does D11b's reading (i). Every cell of T105 and T106 to
T106d names where its Logout got, or did not get, its number; T106b's reading-(i) unvetoed cell becomes
`…_NothingWritten_NoReset`, and T106b gains the replay-gate refusal and force-close cells, T106c a conditional
build-failure cell. M51's arms are re-keyed: arm (e) becomes a consumer acting on an outcome that never became
actionable, R25's arm (e) is kept as arm (f), and arm (b) is retired in T124's form (T122d). No new task. Amended: T022,
T105, T106 to T106d, T112, T115, T121, T122d, T156 and T177.
**Ruling R28 (2026-11-28; the R27 pass's open points)** confirms that a claim landing after the Logout in flight got
its number is actionable at once (T022 still checks that no `Session` member is needed) and that a record is keyed to
the Logout in flight when the claimer's leaf writes none, accepts quickstart's M34 narrowing (T106b, T122), and lists
two more departures with R27's: D11b's reading (i) and reading (ii)'s force-close whose give-up never assigns reset
nothing (T156). It rules that a record keyed to a Logout in flight is consumed only once that Logout's writer has
resolved, by the writer's own completion path or by the consumer that joins it, never by close's body while the
writer is unresolved; a reset due at a later assignment is still made after close's grace, and the Reject is not
written (data-model E-13, research decisions D7 and D11, C-9.12, T112). T106b gains the late-assignment cell, T122d
M51 arm (g). No new task. Amended: T022, T106b, T112, T122, T122d, T156 and T177.
*(Gate A loop instance 3 round 1, P3 pass.)* T022's owed-reset table records, for each writer of a claiming Logout,
what can end its wait before its number. Close's root cancellation ends the give-up leaf's lock wait, so that leaf
never assigns after the grace (ruling R28 (2)'s departure), and T106b's late-assignment cell moves to row D11a's
pump-frame leaf, which the emit does not reach. T022 also places the give-up's consumer on every exit of its write
half and records the receipt sub-arm's owner-test return. No new task. Amended: T004, T022, T106b, T122d and the
traceability rows D11a and D11c.
**Ruling R30 (2026-11-28; the Phase 1 escalations)** finds phase 1's owner-test return after `closing` reachable, and
has close's body poll-join the writer that took the owner before it consumes the record (T112, a T106b cell, M51 arm
(g)); records T029's Logout arms "equal by construction", T146 comparing the readings before the close; adds research
decision D6's line on the parse failure's reach from C; adds row B2a, outside the class, with a control cell; keeps
row D3's disclosure clause; and places T029's InFlight arms on 106's blocked-write rig, its ImmediateAck arm not
reachable from C. No new task. Amended: T029, T106b, T112, T122d (arm (g) widened; quickstart §4's M51 row too), T146,
and the traceability rows B2a and M51.
Every RED and guard cell is held to the O5 pass below.

Cell and mutant names are the bundle's, verbatim. A name the bundle does not spell out is marked *(proposed)* and may be
renamed at write time; the rename is recorded in the evidence file. Mutants M1 to M51 are quickstart §4's; M40 to M42
(US2's reply, R10's U-14, R10's U-13), M43 (R11), M44 (R13), M45 (R15(1)), M46 (row F1), M47 (R16), M48 (row F1's
event), M49 (R19), M50 (R20) and M51 (R23; arms (c) to (e) R24 and R25; arm (d) widened again by R26; re-keyed, arm (e) replaced and arm (f) added by R27; arm (g) R28, widened by R30 (1)) are *(proposed)*. Where this file and the bundle (as amended by T001)
differ, the bundle wins and the difference goes to the orchestrator.

**Tests**: required (constitution Article VII §3, §4: TDD, no code without a test). In every story phase the cells
come first, as their own tasks, and are read RED on the base (`b93b8a28`) before the mechanism lands. Then the
mechanism, a green run, and one mutant task per behaviour, each of which must go RED.

## Format: `[ID] [P?] [Story] Description`

`[P]` marks a task that touches a different file from every other open task of its phase and depends on no incomplete
task. Appending your own section of the evidence file does not count as a shared file. `[US1]` to `[US4]` appear in
story phases only. US4 is spread over Phases 6 to 11, one per group of enumeration rows. Paths are relative to the
library root (`$T`) unless marked PARENT (`/home/catalin/Work/Programming/Antreprenoriat/`). A task marked
**(orchestrator)** is run or requested by the orchestrator. Every other task belongs to the implementer
(Article XVI §6). The implementer does not edit the bundle, with one exception (orchestrator ruling R12, 2026-11-28):
T017, T126, T103 and T107 write the cell names they find into plan.md's FR-006 pinning table, limited to those rows'
cells (rows D3, D14 (iii), D12, D11f and U-13).

**O5 (the five observables).** Every RED task states, per cell, the values it asserts for:
1. **R**: the store's numbers at EOF, as {NextNumOut, NextNumIn}.
2. **fA**: the `fromAdmin` count for 35=5.
3. **W**: the Logout fixpp writes and its Text(58). "too-low Text" is "MsgSeqNum too low, expecting N but received M";
   "deadline Text" is B-537-2's; "plain" has no Text; "none" means no Logout is written.
4. **Rj**: the Reject count, and RefSeqNum(45) when it is 1.
5. **End**: how the session ends: EOF at once, the close after a wait, `app_callback_threw` (direct rig), the
   late-parse close, or "stays Active". It includes the `onLogout` count and, where the order matters, whether
   `onLogout` saw the pre-reset numbers.

The cell also asserts the `sequence_numbers_reset{by_peer_request = false}` event count (**ev**) wherever research's
enumeration row names it.

**The O5 pass (Gate A round 1, root cause 3).** Every RED or [guard] cell of a changing row states all five values and
ev, in the cell or in its task's preamble line ("Each cell reads …"); a value neither states is a defect of this
file, reported to the orchestrator before the RED reading, never filled at write time. A cell that imports another
cell's values ("O5 as T036's") restates every value that differs in its state: W and `onLogout` outside Active, ev
in LogoutSent and LogonSent. **fA** counts every call of `fromAdmin` for 35=5, a rejecting or throwing one included;
on a reject ending the rig's Application also records that it returned the rejection, so "called and no Reject"
cannot read the same as "never called". *(Ruling R17:)* in a cell with a concurrent `close()` or `Engine::stop()`, R
is read at `close()`'s return, not at EOF (data-model E-13, last row). NextNumIn is stated in words ("NextNumIn unchanged", "NextNumIn advanced by one"); research's
enumeration abbreviates the advance as **adv**, which this file does not use.

## Execution rules (apply to every task)

**Trees**
- `$T` is the main checkout PARENT`/research/G19-fix-fpml-iso20022/library`, on branch `107-too-low-peer-logout`.
- The following three trees are detached worktrees on `/mnt/wsl/fixppbuild`:
  - `$B` = `/mnt/wsl/fixppbuild/fixpp-107-base`, at `git -C $T merge-base HEAD origin/main`. It is used for RED readings and for the R4 base reading only.
  - `$M` = `/mnt/wsl/fixppbuild/fixpp-107-mutants`. It is used for mutants, census scratch edits and seeded known positives only.
  - `$V` = `/mnt/wsl/fixppbuild/fixpp-107-verify`, at the head. T169 creates it for the one full ctest only.
- Never `git checkout` or `git switch` in `$T`. Never `git stash` (it is shared with `fixpp-parallel`, where W1 runs), never `--amend`, never `git commit -a`. Stage named paths only.
- `fixpp-parallel` and the MSVC sandbox are never `$B`, `$M` or `$V`.

**The base**
- "RED on the base" means a reading taken on `$B`. Its `src/`, `include/` and `tests/` must equal `b93b8a28`, where the bundle was read. Check with `git diff --stat b93b8a28 "$(git -C $T merge-base HEAD origin/main)" -- src include tests`, which must print nothing.
- A rebase moves the merge-base. `$B` is then re-created at the new one and the recipe re-run. A non-empty output stops the current phase and goes to the orchestrator.

**Builds**
- One build or ctest process at a time on the machine, under `flock /tmp/fixpp-build.lock`. W1 builds in `fixpp-parallel` at the same time, and the WSL load cap is the total of the two: `-j5` for a build, `-j3` for ctest.
- A long build runs detached (`setsid nohup … ; touch <marker>.done`) with one background waiter on the marker. Never a foreground poll, never `pgrep -f`.
- `$B`, `$M`, `$V` and every sanitizer, release and coverage tree live on `/mnt/wsl/fixppbuild`, with `export CCACHE_DIR=/mnt/wsl/fixppbuild/ccache`.
- `$T`'s `build/linux-clang-debug` is built incrementally only; no full rebuild on E:.
- Read PARENT `/mnt/c/temp/fixpp/.sandbox-lock` before the full ctest and before any MSVC run.

**Test scope** (owner, as for 106; binding)
- Targeted runs only. The targeted set is T028's list:
  - quickstart §5's binaries (since T001 that list also names `session_101_tests` and the allocation reading's entry);
  - the binaries that research decision D8's controls live in, which quickstart §5 also names since T001: `session_admin_emit_toadmin_coverage`, `session_563_564_callback_send`, the ctest `application_lifecycle_019` (binary `application_lifecycle_019_test`), the ctest `capi_inbound_frame_dispositions` (binary `capi_inbound_frame_dispositions_test`, which compiles the `CapiC7Witness` cells of `tests/capi/inbound_frame_dispositions_c7_witness_test.cpp`) and `session_099_routing_tests`;
  - every binary whose test sources the branch touches. Derive these: `git diff --name-only "$(git merge-base HEAD origin/main)" HEAD -- tests` mapped to the ctest entries of each file's CMake target.
- The sanitizer lanes (asan, ubsan, tsan) run the same targeted set. Never `-L session`, never a full suite.
- Exactly **one** full `ctest`, on `linux-clang-debug` in `$V` (T169), as the last test run before the labelled push.
- After a small late fix, only the touched cells re-run. No second full ctest.

**RED on the base**
- Commit the cells in `$T` (commit `C<n>`) and overlay them on `$B` with `git -C "$B" restore --source=C<n> -- <every test file the task names> tests/session/CMakeLists.txt <any lifted header>`.
- Reconfigure. A reading counts only after the reconfigure returned 0.
- Build the named targets only, and run them with `ctest --preset <p> -L 107 --no-tests=error` or with the named binary's `--gtest_filter='*<Suite>.<Cell>*'`. A re-pinned cell in an existing binary is never selected by `-L 107`, so its filter is part of the task.
- A cell must fail by an assertion, for the reason its task states. A compile failure, abort, crash, hang or ctest timeout is not RED. A cell expected RED that reads GREEN stops its task, and the reading goes to the orchestrator.
- Every reading records its test count and skip count. A count of 0 fails the step.
- **[guard: Mn]** marks a cell that keeps a rule the base already keeps: GREEN on the base by design, RED under the named mutant.
- **[control]** marks an existing cell that must pass unmodified, on the base and at the head, or a new cell, GREEN on the base, that pins a rule no 107 mutant targets and must stay GREEN at the head. Every cell that pins a row outside the class is a [guard: Mn] or a [control].
- **Timing.** The gap deadline, the 103 bound at T and `close()`'s grace are driven by the rigs' mock clocks (the 103, 104 and 105 rigs already drive them), never by a wall-clock wait. A cell that cannot use one derives its budget from the competing timeout and adds the arm that forces the spurious hit (the competing event completing first).

**Mutant protocol** (quickstart §4)
1. Take `$M` at commit `H<n>` with a clean status.
2. Apply only the named edit to `$M`'s `src/session/session.cpp`, unless the task names another file.
3. `strings`-check a literal that the mutant changed, or a rebuilt timestamp, so the binary is known fresh.
4. Build, and run the named cells (each in its own binary with its `--gtest_filter`, since `-L 107` never selects a re-pinned cell in an existing binary) plus `-L 107` unfiltered.
5. Record RED per cell.
6. Revert with `git -C "$M" restore . && git -C "$M" clean -fd`.

A cell that stays GREEN under its mutant is reported as vacuous, is not counted, and goes to the orchestrator.

**Comments**
- A comment may record a procedure, never a result: no counts, offsets or pasted output.
- Cite symbols, never line numbers.
- Every comment that supersedes a recorded decision names the new one, as "107 (B126, fixpp#719), ruling R<n>: …" or "107 D<n> supersedes <feature> <decision>: …". Research's Supersession table is the list, and T161 checks it.

**Evidence**
- Census outputs, RED readings, mutant tables and lane runs go to `.specify/decisions/107-too-low-peer-logout-evidence.md`, never into a code comment. Its sections are T007's list.
- That path is a symlink into the parent's tracked `decisions/speckit/`.

**CodeGraph**
- `projectPath` = `$T` only, never `$B` or `$M`.
- Run `codegraph sync` in `$T` after every code-changing phase.
- No CLI lookup subcommands.

**Census recipes**
- Embedded `git grep` patterns with `\(` or `\b` are run from a script file. An RTK or shell rewrite of the escapes makes the command error, and an error is not "no hits".
- Every census first shows its known positive.

---

## Phase 0: Pre-implementation gates (orchestrator; docs only; blocks Phase 1)

- [X] T001 **(orchestrator)** Apply ruling R10 to the bundle in `specs/107-too-low-peer-logout/` (docs only; the
  implementer does not edit the bundle):
  - **spec.md**:
    - FR-006 discloses U-13: a pending mark ended by another frame's silent ending keeps its numbers, owes no reset, and its `fromAdmin` ran at receipt.
    - FR-014 and the Edge Cases drop "plan U-14 is open": a PossDup Logout above NextNumIn with validation off ends the session as E1 does, and the one below stays ignored.
    - FR-013 cites I-3 as confirmed.
  - **plan.md**: "Open for the orchestrator: I-3, U-13 and U-14" and the "Unsettled, new with ruling R9" list become "settled by ruling R10". The "Deferred to tasks.md" item for U-13 and U-14 is closed.
  - **research.md**:
    - Row E2 splits into E2-upper (in the class: the E1 route) and E2-lower (outside it: ignored).
    - D9's class table gains E2-upper and its outside list keeps E2-lower.
    - D7's "pending plan U-14" Departures row and "while that point is open" become final wording, with U-13 added to B-104-1's no-reset list as ruled.
    - D8's control `ValidationOff107.PossDupLogout_Ignored_StaysActive` is re-aimed at the lower half, and a cell for the upper half is added.
    - D11's "until that point is ruled" becomes "as ruled by R10".
  - **data-model.md**: E-12 and E-5's `validate_sequence_numbers` row.
  - **contract**: C-4.2 and C-9.11.
  - **quickstart.md**:
    - §4: M38 re-aimed at the lower half, and M40 to M42 added (US2's reply; U-14's upper half; U-13's owed flag).
    - §5: the targeted set gains the D8 control binaries named in the Execution rules.
  - **Inconsistencies to reconcile**:
    - research decision D8 lists `TooLowPeerLogout107.AboveAtTheGapDeadline_KnobOff_NumbersKept_EventOnce` with "`fromAdmin` 0", which is R5-era. Ruling R7 makes it 1, as the re-pin table already says (T060 uses 1).
    - research decision D8's control `LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait` is called "outside E-1" in its own row but "C5 control" in M14. Both readings agree it stays at `fromAdmin` 0.

  Commit the bundle edit on the branch, without staging any other path.
- [X] T001a **(orchestrator)** Apply ruling R11 and the first `/speckit-analyze` report (R11's propagation list; A1,
  A2, B1 to B3, C1 to C3, E1 to E6, F1 to F12) to the bundle and this file, docs only. New tasks, lettered so no ID
  moves: T091a and T108a (C1's pinning cells), T143a (M43, E2) and T163a (the allocation reading, E5). Commit the
  bundle edit on the branch, without staging any other path.
- [X] T001b **(orchestrator)** Apply rulings R13 and R14 (the step 9 audit's blocker CHK006 and its other decisions) to
  the bundle and this file, docs only. New tasks, lettered so no ID moves: T075a and T075b (the frame classes in
  LogoutSent and LogonSent), T080a (their classification) and T085a (M44). Commit the bundle edit on the branch, without
  staging any other path. Before T004 the orchestrator decides whether T002 re-runs over this edit.
- [X] T002 **(orchestrator)** `/speckit-analyze` (agent `spec-analyzer`) over spec.md, plan.md and this tasks.md
  after T001 and T001a (a re-run: T001a applied the first run's report), and re-run after T001b (ruling R15(7)).
  Re-run 3 at `2cfafbcc`: 0 CRITICAL, 0 HIGH; findings applied in the commit "107: analyze re-run 3 findings applied".
  Re-run 4 after the R20 pass (`2c871b8d`): findings applied in the commit "107: analyze re-run 4 findings applied". The orchestrator triages each CRITICAL and HIGH finding and remediates it in the bundle or in this file.
  Record the report in the evidence file.
- [X] T003 **(orchestrator)** `/speckit-checklist-audit` (`.specify/pipeline.md` step 9; blocks
  implementation) over `specs/107-too-low-peer-logout/checklists/`. A SPEC-FIXED item re-runs T002. GREEN at
  `454c7136` + `21007f20`.
- [X] T004 **(orchestrator)** Gate A on the bundle: `/gate-a 107-too-low-peer-logout` (Article XVII §1. The session
  FSM and the recovery contract trigger it: a reset point and a callback on an ending route). It runs to convergence or
  to its round cap and writes `.specify/decisions/107-too-low-peer-logout-gatea.md`.
  - A bundle change that Gate A makes re-runs T002, and re-reads every task of this file that cites the changed clause.
  - Gate A reviews research decision D6's C-ABI reading (plan Constitution Check, X §6/§7).
  - **No task of Phase 1 onward starts before Gate A has converged.**
  - Loop instance 1 (2026-11-28) ran three rounds (plan "Gate A"). Round 1 was applied in "107: Gate A round 1 applied
    (root causes 1-5, R16, R17)", round 2 in "107: Gate A round 2 applied (R18, R19)". Round 3 hit the rewrite cap, and
    rulings R20 and R21 followed. Under R21 the R20 pass was applied (`56519ea5`, `2c871b8d`), T002's re-run 4 ran over
    it, and its findings were applied in "107: analyze re-run 4 findings applied".
  - Loop instance 2 closed at its rewrite cap (R26), and rulings R27 and R28 followed. **Converged 2026-11-28 at loop
    instance 3, round 1** (the targeted confirmation): Codex P1=1 (spec.md lacked R27/R28; fixed in `6a55b45e`,
    `b9b58cc1`); Opus post-judging P1=0 P2=0 P3=6. The P3 pass is applied in "107: Gate A converged (instance 3);
    P3 pass" (plan "Gate A"). That bundle change re-runs T002, as the first sub-item above requires.
- [X] T005 **(orchestrator)** Record the user's `/plan` sign-off, the fourth control of plan's Constitution Check
  (Appendix A, XI §7, XII §9). It is satisfied by the owner's pre-approval under the 2026-11-27 delegation ("Yes,
  please run 107 end-to-end", read with the 106 precedent). Record it with its date, its words, the bundle head after
  T004, and a pointer to PARENT `research/G19-fix-fpml-iso20022/decisions/speckit/107-too-low-peer-logout-owner-rulings.md`,
  in the evidence file.

---

## Phase 1: Setup and censuses (no production code; quickstart §1)

**Purpose**: the trees, the evidence file, the test registration, and every census the stories assert over. Each census
first shows its known positive. **Blocks every later phase.**

- [X] T006 Check that `git -C $T rev-parse --abbrev-ref HEAD` is `107-too-low-peer-logout` and that the branch's commits
  since `b93b8a28` touch only `specs/107-too-low-peer-logout/`. Run the base-equivalence recipe of the Execution rules
  and record its output. Then:
  1. `df -h /mnt/wsl/fixppbuild`.
  2. Create `$B` and `$M` with `git worktree add --detach`.
  3. Run `codegraph sync` in `$T`, and confirm that `codegraph status --json` names `$T` with a nonzero `fileCount`.
- [X] T007 Create `.specify/decisions/107-too-low-peer-logout-evidence.md` with one section for each of:
  - every census below;
  - the enumeration map (T016);
  - every RED reading (C1 to C10);
  - every mutant task;
  - the R4 check (T029, T146);
  - every lane run of Phase 13.
- [X] T008 `tests/session/CMakeLists.txt`: register ctest `session_107_tests` (labels `session;107`) through
  `add_session_105_bucket`, over `tests/session/test_107_too_low_peer_logout.cpp` (a compiling stub), so that `ctest
  -L 107 --no-tests=error` selects it. The bucket defines `FIXPP_DICT_DATA_DIR` and `FIXPP_TLS_FIXTURE_DIR`.
  - Find every list a new entry or label must join: `git grep -nE 'session_106_tests|add_session_105_bucket' -- ci tools .github tests`. Its known positive is the 106 CMakeLists entries.
  - Read `ci/pump-census.sh` against `ci/expected-pump-sites.txt`: the new file uses readiness-checked pumps only.
  - Read `ci/expected-preset-conditional-tests.txt` and `ci/expected-eligible-tests.txt`. A per-lane count that the entry moves is left to the PR's first CI reading, as 105 and 106 did, and recorded.
  - The stub configures and builds on `$T` and on `$B`.
- [X] T009 Write `tests/session/test_107_support.hpp`. It compiles on `$B` and names no production symbol that 107
  adds. It reuses `t105::DirectRig` (`tests/session/test_105_direct_rig.hpp`), `t105::GateStoreFactory`
  (`tests/session/test_105_support.hpp`) and the rigs that T031 lifts. It adds:
  - an `Application` whose `fromAdmin` mode for 35=5 is settable to accept, reject or throw, and which counts `fromAdmin` per MsgType;
  - an order recorder of `fromAdmin`, `onLogout` and the store reading at each callback, plus whether the session's own Logout is on the wire at `fromAdmin`;
  - a peer-side reader of the frames after the peer's Logout: the Logout and its Text(58), the Reject count with RefSeqNum(45), a ResendRequest, and EOF;
  - a counter of the `sequence_numbers_reset{by_peer_request = false}` event;
  - an O5 matcher that compares one cell's readings with a row's "After 107" column.
- [X] T010 [P] `src/session/session.cpp`: Logout sites (research F-6): `git grep -n 'send_ending_logout_(' -- src` and
  `git grep -n 'resend_gap_deadline_(' -- src`. The known positive is Arm B in `on_inbound_active_out_of_sequence_`.
  For each site, record the MsgType and the PossDupFlag that the frame can have there.
- [X] T011 [P] `src/session/session.cpp`: The armed branch (R5, OR-7): `git grep -n 'on_inbound_ending_response_' -- src`. Confirm that its
  off-NextNumIn branch is the only place where an armed wait's peer Logout off NextNumIn is handled. Also confirm that
  the armed in-sequence route (C1) reaches `on_inbound_active_logout_` after `resolve_ending_wait_`. The known positive
  is `on_inbound_ending_response_`'s definition in `src/session/session.cpp`.
- [X] T012 [P] `tests/` and `bindings/`: Too-low pins (quickstart §1): `git grep -n -E 'BelowNextNumIn|TooLow.*Logout|Logout.*TooLow|Qfj750' -- tests bindings`
  and `git grep -n -E 'AtGapDeadline|EndsWait|expect_response|expect_gap_deadline_logout_no_wait' -- tests bindings`.
  - **Prove the census can see a hit:** run it on `$B` first. It must report `LogoutWait105.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitEofAtOnce`.
  - For every hit, record which frame is too low (its MsgType) and whether the cell asserts the store, `from_admin_logouts`, the event or `onLogout`.
  - Confirm the MsgType of each of B-103-10's cells (research decision D8's last control row). Each frame must not be a Logout.
  - Research decision D8's table is the floor. A pin missing from it gets a re-pin task by orchestrator ruling.
- [X] T013 [P] Old-behaviour comments: `git grep -n -E 'fromAdmin is not called|no receipt reset|no reset|no fromAdmin|runs no fromAdmin|MsgSeqNum is not read' -- src/session tests/session`.
  Read each hit for the route it describes and map it to a Supersession row or "not this route". The known positive is
  `on_inbound_ending_response_`'s comment ("… no persist and no fromAdmin"), a Supersession row.
- [X] T014 [P] Knob-off cells (U-11, U-14): `git grep -n -E 'KnobOff|validate_sequence_numbers *= *false' -- tests`.
  The known positives are `W7Admin.D5_SequenceChecksOff` (`tests/session/test_099_dispatch_sites.cpp`) and
  `ValidationCompatToggles.D5_KnobOff_FaultyLogout_CounterAdvances` (`tests/session/test_validation_compat_toggles.cpp`).
  For each hit, record whether it feeds a readable Logout off NextNumIn, with or without 43=Y. None is expected: the
  bundle says no cell pins E1 or E2 today.
- [X] T015 [P] No C reach (research decision D6; quickstart §1):
  1. Run `git grep -n reset_on_logon -- include/fix/c_api` first. It must print its setter (the known positive).
  2. Then `git grep -n reset_on_logout -- include/fix src/capi bindings` and `git grep -n -i validate_sequence -- include/fix src/capi bindings` must print nothing.
  3. `CapiApplication` in `src/capi/capi_internal.hpp` must not override `fromAdmin`.
  4. No C entry point loads TOML: `git grep -n toml_config_loader -- include/fix src/capi bindings` must print nothing;
     the same pattern over `src` (the known positive) reports the loader's includes.

  A hit reopens research decision D6 and goes to the orchestrator.
- [X] T016 `src/session/` and `include/fixpp/session/`: The closed enumeration's recipe (ruling R7; research Risk R7): `git grep -n '"5"' -- src include`,
  `git grep -n claim_peer_logout_none_ -- src include` and `git grep -n 'enter_ending_write_(' -- src`.
  - Map every hit to one or more rows of research's closed enumeration (every row, A1 to F1, with E2 split by R10), in the evidence file's **enumeration map** (hit, enclosing function, rows).
  - A hit that no row covers is a missed row. Report it to the orchestrator as a defect of the table, not as a scope change.
  - The known positive is the MsgType-5 test of `on_inbound_active_logout_`'s caller.
- [X] T017 [P] `tests/session/`: The class's cells, from a script file (the pattern holds `\(`): `git grep -n -E 'LogonSentLogout_|Answered_|NotConnectedLogout|TooHighLogout_|ClaimedBy|H_LogoutResentInSequence|MsgSeqNumZero|PossDupLogout|from_admin_count\("5"\)|from_admin_logouts' -- tests`.
  For every hit, record its enumeration row and whether it asserts the store, a `fromAdmin` count, a Reject after a
  Logout, or the mTLS gate's event. Research decision D8's class table is the floor. A hit that asserts a `fromAdmin` count on a
  row that changes, and is not in research decision D8, is added to its story's re-pin task by orchestrator ruling.
  Write the names of the MsgSeqNum-0 silent ending's cells (row D3) back into plan.md's FR-006 pinning table, row D3.
  The known positive is `ResetOnLogout104.LogonSentLogout_Resets` (`tests/session/test_104_reset_on_logout.cpp`).
- [X] T018 [P] Callback-order cells (R7, row A7): `git grep -n -E 'CloseExpect|order = \{' -- tests/session`. The known positive is
  `tests/session/test_563_564_callback_send.cpp`. List each cell whose `close(graceful)` is answered by the peer in
  LogoutSent. Such a cell gains a `fromAdmin` entry after `onLogout` (T077): `onLogout` fires at fixpp's own
  Active→LogoutSent edge, before the peer's Logout arrives (data-model E-9). Research decision D8 expects none, in
  `CallbackSend.*StartsClose_Graceful*` and in `ApplicationLifecycle` test 4.
- [X] T019 [P] `tests/`: Reject-after-Logout cells (R8): `git grep -n -E 'fromAdmin_rejects|on_logout_from_admin::reject|logout_from_admin' -- tests`.
  The known positive is `on_logout_from_admin` in `tests/session/test_104_reset_on_logout.cpp`.
  For each, record whether fixpp's own Logout was the response (the Reject stays; a control for T126) or the
  initiator's (the Reject goes; a re-pin in T062, T074 or T125).
- [X] T020 [P] Ruling R9's cells: `git grep -n -E 'from_admin_count|from_admin_types|from_admin_logouts' -- tests/session/test_103_* tests/session/test_104_*`.
  Every cell that sets a too-high Logout's mark and reads a `fromAdmin` count changes by one, for the receipt (U-7).
  The known positive is `TooHighLogoutState103.H_LogoutResentInSequence_OneAckFromAdminOnce`. List them for T104.
- [X] T021 [P] Size pins (R9: the `Session` layout change):
  1. Run the seed `git grep -n -F 'static_assert(sizeof(' -- tests`. It must report `tests/capi/capi_099_fixt_live_test.cpp`.
  2. From a script file, run `git grep -nE 'sizeof\((fixpp::)?(session::)?Session\)|peer_logout_mark' -- include src tests bench bindings`
     (`peer_logout_mark` is nested in `Session`; its hits other than the declaration and its uses in `src/session/` are pins).

  List every hit for T112 and T151. None is expected. The full `-k 0` builds of T168 and T170 are the backstop.
- [X] T022 [P] The owed claim reset's consumers (U-8): `git grep -n 'logout_in_flight_ = true' -- src/session`. Map
  every site that sets the Logout owner to its consumer (an ending whose tail must consume or clear the owed reset) in
  the evidence file's **owed-reset table**. Its seeds are `send_ending_logout_` (via `inbound_logout_leaf_`),
  `run_logout_phase1` (`close(graceful)`) and `run_liveness_loop_body_`'s give-up. A site with no consumer drops a D11d
  reset silently (research Risk R10). *(Ruling R23 (2).)* For each flag-setting site the table also lists every exit of
  its ending, each mapped to a consumer or to a clear with no reset (data-model E-13's keying), and records whether
  any path reaches `install_reconnected_transport` with the flag set; D11d's hand-off to the Logout in flight is checked
  first. A path that does goes to the orchestrator, and M33 is then killed on it (T121). The table is re-run at the head
  with T113a. *(Ruling R27, superseding R25's keying.)* For each writer of a claiming Logout (`inbound_logout_leaf_`,
  `run_logout_phase1`; data-model E-13's census) the table lists every `co_return` and records which side of the
  writer's assignment point it is on (the success of its `seqnum_mgr_.assign_outbound()` await); a record is actionable
  only past it. Each owner site (`git grep -n 'logout_in_flight_ = true' -- src/session`: the leaf, phase 1,
  `decide_give_up_`) also records how a claim that lands while that Logout is in flight learns whether its number is
  already assigned (T112; *(ruling R28 (1))* such a claim is actionable at once, confirmed, and the table checks that
  the design needs no `Session` member beyond E-13's field), and which consumer reads the record. Every other `build_logout(` site is recorded with the
  reason it writes no claiming Logout (outside Active).
  *(Ruling R26; Gate A loop instance 2 round 3, N-1.)* The table's setting sites include the vetoed claims, which record
  `reject` in the same field (data-model E-13), the receipt sub-arm's vetoed claim among them; each of their exits maps
  to a consumer or to a clear to `none`, as for `reset`. For reading (ii) the table records which consumer reads the
  field first, close's body or the give-up's tail, *(ruling R28 (3))* once the give-up's leaf has resolved (while it
  has not, only the give-up's tail may). The table also settles whether `run_logout_phase1`'s return for a
  Logout already in flight (its owner test after the replay-gate wait) can be reached once `close()` has committed
  `closing`. `close()` enters phase 1 only with `logout_in_flight_` clear (its poll-join branch takes the other case),
  and the one suspension between that test and phase 1's owner test is the replay-gate wait, so the question is which
  writer can take the owner during that wait. Read first: `claim_ending_` refuses while `closing_or_stopped_()` holds
  (`include/fixpp/session/session.hpp`), so the give-up's decision and an R-2 ending cannot; `inbound_logout_leaf_`
  writes a `reply` Logout whatever its claim's outcome (its other refusals are the owner test, the Active test and
  `enter_ending_write_`), so the peer's Logout answered during that wait is the first candidate; then every other `logout_in_flight_ = true` site. If no writer can,
  the return is recorded as unreachable after `closing`, with the reason. If one can, close's body
  can reach its consumer before that writer's assignment point and clear a record that would have become actionable
  (ruling R27): the finding goes to the
  orchestrator with the two options, a poll-join at that return as close's own, or a reading in E-13's D11b row.
  *(Ruling R28 (3).)* For each consumer the table also records whether it can read a record whose writer is still
  unresolved, and how it tells (from what it already holds or inside E-13's field; no `Session` member beyond it):
  close's body after its grace ended the poll-join first, then every other consumer. Only the writer's own completion
  path or the consumer that joins it may consume such a record. For each writer the table names the completion path
  that consumes the record on every exit, an exception exit included, and shows that it runs before `close()` returns
  (for the give-up, inside close's liveness join), so INV-107-10 still holds by construction. It confirms that phase 1
  has resolved before close's body reads the field (the `||` join with the grace timer). A consumer found to clear an
  unresolved writer's record, or a writer whose record no path consumes, goes to the orchestrator.
  *(Gate A loop instance 3 round 1, N-1.)* **What ends a writer's wait before its number.** For each writer of a
  claiming Logout the table records what can end its suspension before its assignment point. That decides where
  ruling R28 (3)'s late assignment can happen. Each entry is cited by symbol, with the grep that re-derives it:
  - **The give-up's leaf** (rows D11c, D11b's reading (ii), and D11d when the Logout in flight is the give-up's). It
    runs inside the liveness coroutine. `run_liveness_loop` is spawned bound to `root_cancel_.slot()` (the binders:
    the recipe at `root_cancel_` in `include/fixpp/session/session.hpp`, which finds only the two liveness-loop
    spawns), and `run_liveness_loop_body_` resets its filter to total cancellation. `assign_outbound` takes the
    manager's lock through `async_lock`. That lock (`FIXPP_DETAIL_CO_AWAIT_LOCK`,
    `include/fixpp/core/sync/async_mutex.hpp`) enables total cancellation for the acquisition and installs its cancel
    handler on the inherited slot. In `close()`, nothing suspends between the force-close, close's own Disconnected and
    `root_cancel_.emit(total)`, so the emit ends a lock wait in progress. `assign_outbound` then returns
    `session_already_closed`, and the leaf takes its failed-assign return. The macro's pre-check refuses an
    acquisition begun after the emit. So a give-up leaf that is short of its assignment point when close's grace ends
    the poll-join never assigns. That is ruling R28 (2)'s force-close departure, not a late assignment.
  - **A pump-frame leaf** (`send_ending_logout_`'s, row D11a, and the receipt sub-arm's). An inbound frame is bound to
    no root slot (the same recipe), so the emit does not reach its lock wait. Only the holder's release and `close()`'s
    `seqnum_mgr_.drain()` end that wait. The close-out's freeze wakes no waiter; it makes `assign_outbound` refuse
    once the lock is taken. The drain and the freeze both come after 104's reset wait, which holds `close()` while the frame's receipt is `pending` (data-model E-2). So a leaf whose wait
    outlives close's grace can assign during that wait, and this is where R28 (3)'s late assignment is reachable.
  - **`run_logout_phase1`.** When close's grace timer wins, the `||` join cancels phase 1's arm. The acquisition
    accepts that cancellation, so phase 1 resolves before close's body reads the field (confirmed at the head, as
    above).
  - **The Logout in flight at D11d.** Its entry is that of its writer, above.

  An entry that differs at the head goes to the orchestrator, with the cells that depend on it (T106b's
  late-assignment cell and M51 arm (g), T122d).
  *(N-2.)* **The give-up's consumer.** It sits on every exit of the give-up's write half, not only after its leaf:
  - the post-leaf tail;
  - the early `co_return` taken when the replay gate is still exclusive after its wait, where there is no shared hold
    and no leaf;
  - the block after the body's `catch`. A cancellation recorded on the thread, such as the one that ends
    `replay_gate_.wait_for_wake()`, stays pending (`include/fixpp/session/detail/replay_gate.hpp`'s header), so the
    next `co_await` of an awaitable throws `operation_aborted` into that `catch`.

  The first two exits are inside the body's `try`, so the block after the `catch` sees only the exception exit. The
  table records all three as one consumer that they share, which is the give-up's-tail site of M51 arm (e) (T122d).
  *(N-5.)* **The receipt sub-arm.** It is a consumer too: it reads the field after its leaf returns. Where that leaf
  returned at its owner test because another Logout is in flight, the record is that Logout's (data-model E-13's
  keying), and the sub-arm leaves it. The table records whether that return is reachable with a pending mark. The
  window needs a give-up that has taken the owner but not yet claimed the mark. Throughout that window
  `ending_in_progress_()` holds, because the give-up enters writing at its decision. So with validation on, step 0's
  W-8 absorption takes the Logout before the sub-arm's claim (L-107-1), and with validation off no mark can be
  pending (T113a). Expected: unreachable. A reachable path goes to the orchestrator.
- [X] T023 [P] U-13's silent endings (R10): from a script file,
  `git grep -n -E 'end_session_silently_\(|record_state_transition_\(fsm_state::Disconnected\)' -- src/session/session.cpp`.
  Its known positive is `end_session_silently_`'s definition. Record each site that can run while a mark is pending,
  and whether it can run between an acknowledging claim and that claim's consumer (the owed flag set). Each such site
  clears the flag with no reset (T112; cell T107).
- [X] T024 [P] `DirectRig`'s knob: read `tests/session/test_105_direct_rig.hpp` for `reset_on_logout`. Record
  whether the direct 105 T143b cell (T035) and the direct Arm-D twin (T086) gain a reset assertion (knob set) or whether the
  new direct cells carry it (knob not set). Research decision D8 defers this to tasks.
- [X] T025 [P] Rig locations. `WaitApp`, `WaitCell` and the `ResponseReading`/`PeerLogoutEnding` readings are
  file-local in `tests/session/test_105_logout_wait.cpp`. `Rol104`, `Live104`, `AdminCountingApp104`, the store
  doubles and the `HookedStore` hold are file-local in `tests/session/test_104_reset_on_logout.cpp`.
  `AdminCountingApp` is file-local in `tests/session/test_103_too_high_logout_state.cpp`. The late-parse filler is in
  `tests/session/unparseable_frame_disposition_test.cpp`. Re-derive each by symbol. For each, record one of:
  - **lift**: moved to a header by T031, behaviour-neutral;
  - **place**: the 107 cells that need it are written in the owning file under their 107 suite name, selected by
    `--gtest_filter` in that file's binary.

  Default: lift the 105 and 104 rigs, and place the late-parse cells in the owning file. A placed cell is named in its
  story's RED task with its binary.

  Row F1's rig (Gate A round 1, F-5): `ResetOnLogout104.LogonReceivedLogoutWhileClosing_ResetOnceByTheArm` already
  drives LogonReceived. It holds the reply Logon's store, starts `close(graceful)` and holds it in its flush (before
  phase 1), releases the Logon arm (which returns superseded, still in LogonReceived), then feeds the peer's Logout.
  Record whether that rig is lifted or T040's cell is placed in `tests/session/test_104_reset_on_logout.cpp`, and
  whether the rig can also hold `close(graceful)`'s phase-1 Logout in flight with the state still LogonReceived (T040's
  second arm).

  T106b's rigs: reading (i) uses the same `Rol104` flush hold with a pending mark, so it follows this rig's lift or
  place; reading (ii) uses `t106::GiveUpRig`, already in `tests/session/test_106_support.hpp`.
- [X] T026 [P] B&L census (research decision D7), on the LIVE file before any edit:
  `grep -n -E 'B-104-1|B-103-7|B-103-10|B-103-14|B-103-15|B-105-2|B-537-2|Risk R8|C-2\.8|DQ-12|DQ-14' spec/behaviors-and-limitations.md`.
  Its known positive is B-104-1's line. Rule each hit as amended (T152 to T155), unaffected (with the reason) or
  retired. Then confirm that none of those rows sits in `spec/behaviors-and-limitations-closed.md`: read the live
  file; never grep across the pair. Locate 104's DQ-12, DQ-12a and DQ-14 rows in
  `specs/104-sequence-reset-fidelity/spec.md` (known positive: the DQ-14 row of its Departures table) and 105's
  Departures table in `specs/105-transport-liveness/spec.md` and in the live B&L "## 105" section.
- [X] T027 [P] `src/session/session.cpp` and `tests/session/`: Supersession sources (research "Supersession"): for each row, locate by symbol the code or comment
  that the change touches at HEAD, and list the task that writes its "107 …" comment. T161 checks it again.
- [X] T028 [P] The targeted set: derive the exact ctest names from the CMake files for every binary of the
  Execution rules' Test scope. The known positives are:
  - `session_105_tests`, `session_105_seam_tests`, `session_104_tests` and `session_103_tests`;
  - `session_537_gap_deadline` and `session_inbound_poss_dup_tolerance`;
  - `session_unparseable_frame_disposition` and `session_validation_compat_toggles`;
  - `session_099_routing_tests`;
  - `capi_recovery_liveness` and `interop_thorny_recovery_us2_tests`;
  - `session_admin_emit_toadmin_coverage` and `session_563_564_callback_send`;
  - `application_lifecycle_019` (binary `application_lifecycle_019_test`) and `capi_inbound_frame_dispositions` (the
    binary that compiles `inbound_frame_dispositions_c7_witness_test.cpp`);
  - `session_101_tests` (row B2's control) and the allocation reading's entry, `alloc_guard_107_receipt` *(proposed;
    T163a)*, once it exists;
  - in a Linux Release tree only, the per-message regression guard of T163b: `alloc_guard_aligned_new_positive_control_mallocnesia`,
    `alloc_guard_544_wa_active_heartbeat_mallocnesia` and `alloc_guard_544_wb_active_app_message_mallocnesia`; and
    T163c's route witness (its known positive and its D1, D5 and D11a cells *(proposed names)*), once it exists.

  Record the list as **the targeted set**. Every lane of Phase 13 reads it.
- [X] T029 The R4 base half (ruling R4; quickstart §1; contract C-9.3, C-9.10, C-9.13; plan U-3; MANDATORY).
  - **Cells.** In `tests/capi/recovery_liveness_capi_witness_test.cpp` (ctest `capi_recovery_liveness`), write
    `Capi107Edge.<Route>_UnparseableLogout_LaterCallsAsBase` *(proposed)*.
  - **The session.** A C session with inbound validation off is fed a Logout that frames but fails the dictionary parse
    (the filler of `UnparseableFrameDisposition.LateSite_*`).
  - **The reading.** Each cell then calls `fixpp_session_close` and `fixpp_session_send` and reads
    `fixpp_session_is_established`. Each pins the values that the same scene returns on `$B`, the reference (no route
    parses the frame there); "returns differently" at T146 means a different value of any of the three
    (`fixpp_session_garbled_frame_count` is read beside them as a control; the C ABI has no last-error accessor).
  - **The routes, one cell each.**
    1. `Unarmed`: a too-low Logout, no ending wait.
    2. `Armed`: the session's own ending wait armed (R5), with a too-low and a too-high Logout (rows C3 and C4).
    3. `LogoutSent`: `fixpp_session_close`, then the peer's confirming Logout is the one that fails the parse (R7).
    4. `LogonSent`: a C initiator whose Logon the peer refuses with such a Logout (R7).
    5. `Mark`: `logout_disconnect_timeout_ms` > 0 and a clock, with the peer's too-high Logout failing at receipt (R9, U-7).
    6. `Deadline`: a resend outstanding past its deadline, with a too-low and a too-high Logout (rows D8a and D8b).
    7. `ImmediateAck`: `logout_disconnect_timeout_ms` 0, with the peer's too-high Logout (row D9).
    8. `InFlight`: a Logout of fixpp's in flight, the give-up's (row D14 (ii)) and `fixpp_session_close`'s (row D15).
  - **The reach.** For LogoutSent and LogonSent, which `on_inbound_cold_` handles, record whether a validate gate runs
    before the arm (research decision D6); the cells run with inbound validation off on every route either way.
  - **The control.** A twin of each scene fed a parseable Logout records the base's returns beside it; on `$B` it must
    read the same as the unparseable scene.
  - **The reach witness (Gate A round 1, N-3).** A C scene that misses its route also reads "equal", so each head arm
    first asserts that its route was reached and its parse failed. Use the first that works, recorded per arm: the
    test's `CSession` wrapper reaching the underlying `Session` (its late-parse close or its FSM visit history); else an
    internal-access seam; else a counted log record of the late-parse close read beside
    `fixpp_session_garbled_frame_count`. Show the witness reads non-zero on one arm before believing it. An arm that
    cannot show its reach is recorded "not reached", never "equal".
  - **Recording.** Run the cells on `$B` (commit `C0` overlaid) and record every return value. They are GREEN on the
    base by construction. T146 reads them at the head.
  - *(Ruling R30 (2), (4), (7).)* On every Logout route the ending closes the session whether or not the parse failed,
    so the Logout arms are recorded "equal by construction", with that reason, and not "not reached"; the in-sequence
    Heartbeat pair (`Capi107Edge.Witness_*`) is the instrument's known positive. T146 compares the readings taken
    before the close; those after it are fixed by the handle's invalidation. The ImmediateAck arm is recorded "not
    reachable from the C ABI; no C-visible change possible there" (no C setter for `logout_disconnect_timeout_ms`). The
    InFlight arms run on 106's blocked-write rig (`SendFlood`).
- [X] T030 [P] `src/session/session.cpp`: Hot path (Article VIII §2; plan: "no bench owed"). Record the names of the hot-path functions:
  `Session::send`'s body, `on_inbound_frame`'s and `on_inbound_active_`'s in-sequence path up to the dispatch, and
  `parse_and_dispatch_`. T163 reads the diff against this list.

**Checkpoint**: every census has shown its known positive. The enumeration map covers every hit, or a missed row is
with the orchestrator.

---

## Phase 2: Foundational (blocks every story)

**Purpose**: behaviour-neutral test plumbing and one behaviour-neutral production extraction that the stories share.
Each task is GREEN on the base and at its commit, with the reported test count unchanged.

- [X] T031 Per T025's decisions, lift the file-local rigs into headers, behaviour-neutral:
  - `WaitApp`, `WaitCell` and their readings, from `tests/session/test_105_logout_wait.cpp` to
    `tests/session/test_105_wait_rig.hpp` *(proposed)*;
  - `Rol104`, `Live104`, `AdminCountingApp104`, the store doubles and the `HookedStore` hold, from
    `tests/session/test_104_reset_on_logout.cpp` to `tests/session/test_104_rigs.hpp` *(proposed)*.

  Run `-L 105` and `-L 104` on `$T` and on `$B` (headers overlaid) with the same test counts as before the lift.
  Record the counts.
- [X] T032 Split the two 105 helpers (research decision D8, "Re-pins the class brings"), behaviour-neutral, in
  `tests/session/test_105_logout_wait.cpp` (or its lifted header):
  - `expect_response`: the `fromAdmin` count, the reset and the Reject count become arguments of each caller, where
    today they are tied to `at_next_num_in`;
  - `expect_gap_deadline_logout_no_wait`: the reset and the `fromAdmin` count become arguments.

  Every caller passes today's values, so `-L 105` stays GREEN with the same count on the base. The re-pins in later
  tasks then change only arguments.
- [X] T033 `src/session/session.cpp`: extract `acknowledge_peer_logout_`'s reset-point sequence into one private
  statement macro *(proposed name `FIXPP_RECEIVED_LOGOUT_RESET_POINT`)*, behaviour-neutral (research decision D11:
  "through one statement macro shared with that function so the sites cannot drift"). It takes
  `FIXPP_INBOUND_SPLIT_AWAIT`'s form: statements, not one comma expression, defined beside that macro inside the same
  `NOLINTBEGIN`/`NOLINTEND` bracket, its comment naming "107 (B126, fixpp#719), Gate A round 2, N-2". A macro, not an
  `asio::awaitable` helper, so the shared sequence adds no coroutine frame at any reset point, the shipped D9 and D10
  ones included (plan, Constitution Check; ruling R18). The sequence is: reset the cancellation state,
  `enter_receipt_reset_point_`, `run_receipt_reset_unit_`, then restore. Its only user is `acknowledge_peer_logout_`.
  Run `-L 103`, `-L 104` and `-L 105` GREEN with unchanged counts, and run the plan's frame recipe (Technical
  Context, Constraints) over the diff: it must show no new `asio::awaitable<` declaration. A unit failure is logged,
  not retried (104 RT-4).
- [X] T034 `.specify/decisions/107-too-low-peer-logout-evidence.md`: Commit `H0` (T031 to T033) with the T031 to T033 readings in the evidence file, then run `codegraph sync`.

**Checkpoint**: the shared rigs and helpers are in place; nothing observable has changed.

---

## Phase 3: User Story 1 — a too-low peer Logout gets the reset and `fromAdmin` (Priority: P1) 🎯 MVP (#719; research decisions D1 to D4; contract C-1 to C-3; data-model E-1 to E-3; rows D5, F1)

**Goal**: in Active or AwaitingResend before the gap deadline, a peer Logout below NextNumIn, with no 43=Y, sequence
validation on and no wait armed, follows a receipt route: the too-low Logout with its Text, then the event, then
`fromAdmin` (after the write, R1), then Disconnected, then the reset under the knob unless `fromAdmin` rejected or
threw, then EOF at once (FR-001 to FR-004).

**Independent test**: `ctest --preset linux-clang-debug -L 107 --no-tests=error`, plus `session_105_tests` filtered
to the re-pinned 105 T143b cells.

### RED cells for US1 (write first)

- [X] T035 [US1] `tests/session/test_105_logout_wait.cpp` (`session_105_tests`, both roles; research decision D8
  first table; row D5). Re-pin `LogoutWait105.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitEofAtOnce`:
  - O5 before: R {3, 3}, fA 0.
  - O5 after: R {1, 1}, fA 1, W too-low Text, Rj 0, End EOF at once with `onLogout` 1; NextNumIn 3; ev 1.
  - The 105 T143b banner comment is rewritten to name "107 (B126, fixpp#719)".

  Re-pin `LogoutWait105Direct.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitClosedAtOnce`: fA 0 → 1, with R per T024
  (a reset assertion only if `DirectRig` sets the knob); W too-low Text, Rj 0, End closed at once with `onLogout` 1,
  ev 1.
- [X] T036 [US1] `tests/session/test_107_too_low_peer_logout.cpp`. Row D5 knob pairs (FR-002, FR-003; SC-001):
  - `TooLowPeerLogout107.KnobOn_ResetsAtTheReceipt` (Engine, both roles): R {1, 1}, fA 1, W too-low Text, Rj 0, End
    EOF at once with `onLogout` 1 on the pre-reset numbers, ev 1. RED on the store, fA and ev.
  - `TooLowPeerLogout107.KnobOff_KeepsTheNumbers` (Engine, both roles): R unchanged (C-2.2: NextNumIn unchanged,
    NextNumOut one past the Logout), fA 1, W too-low Text, Rj 0, End EOF at once, ev 1. RED on fA and ev.
  - `TooLowPeerLogout107Direct.KnobOn_Resets` and `TooLowPeerLogout107Direct.KnobOff_KeepsTheNumbers` (direct
    `Session`, both roles): the same O5 values, the state being Active: R {1, 1} and R unchanged (C-2.2), fA 1, W
    too-low Text, Rj 0, End closed at once with `onLogout` 1, ev 1.
- [X] T037 [US1] `tests/session/test_107_too_low_peer_logout.cpp`. The order and the send refusal (D2; C-3.1,
  C-3.4, C-3.5; Risk R2):
  - `TooLowPeerLogout107.Order_LogoutThenFromAdminThenOnLogoutThenReset`: inside `fromAdmin` the too-low Logout is
    on the wire and the state is Active; inside `onLogout` the store holds the old numbers; at EOF they are reset;
    ev 1 before `fromAdmin`. O5 (knob on): R {1, 1}, fA 1, W too-low Text, Rj 0, End EOF at once with `onLogout` 1.
  - `TooLowPeerLogout107.SendFromFromAdmin_Refused`: `Session::send` called in `fromAdmin` returns
    `session_invalid_state_for_send`, and no application frame is on the wire. O5 (knob on): R {1, 1}, fA 1, W too-low
    Text only, Rj 0, End EOF at once with `onLogout` 1, ev 1.

  RED on the base: no `fromAdmin` call.
- [X] T038 [US1] `tests/session/test_107_too_low_peer_logout.cpp`. `fromAdmin`'s endings (D3, R2; C-3.2,
  C-3.3; data-model E-3):
  - `TooLowPeerLogout107.FromAdminRejects_RejectAfterTheLogout_NoReset`: W too-low Text, then Rj 1 with RefSeqNum(45)
    M, then EOF; R unchanged under the knob; fA 1 (the rejection recorded); NextNumIn unchanged; End EOF at once with
    `onLogout` 1; ev 1.
  - `TooLowPeerLogout107.FromAdminThrows_AppCallbackThrew_NoReset` (direct): W too-low Text, Rj 0, End
    `app_callback_threw` and Disconnected with `onLogout` 1, R unchanged, fA 1 (the throwing call), ev 1.
  - `TooLowPeerLogout107.LateParseFailure_NoReset`: a too-low Logout that frames but fails the dictionary parse; End
    the late-parse close, R unchanged, fA 0, W too-low Text (written at step 2, before the parse), Rj 0, ev 1 (E-3:
    step 3's event stands). It is written in the file T025 chose for the late-parse rig, with that binary's filter.
- [X] T039 [US1] `tests/session/test_107_too_low_peer_logout.cpp`. The reply endings, in the helper shape of
  `ResetOnLogout104.ReplyEndings_*` (research F-5; C-1.5, C-2.1):
  - `TooLowPeerLogout107.ReplyEndings_ToAdminThrow` and `ReplyEndings_AssignFailure`: R unchanged (no reset); the
    route returns at step 2 (data-model E-3), so fA 0, ev 0, Rj 0, W none, End Disconnected with `onLogout` 1 and
    `app_callback_threw` or the assign error returned.
  - `ReplyEndings_StoreFailure`, `ReplyEndings_WriteFailure` and `ReplyEndings_DoesNotFit` (long CompIDs, B5's fit
    helper): R {1, 1} (reset); the route goes on after step 2, so fA 1, ev 1, Rj 0, End EOF at once with `onLogout` 1.

  Each also records W (none, or written) and End. RED on the base: the reset-cell readings.
- [X] T040 [US1] `tests/session/test_107_too_low_peer_logout.cpp`:
  - `TooLowPeerLogout107.AwaitingResendBeforeTheDeadline_Resets` (row D5 in AwaitingResend): R {1, 1}, fA 1, W
    too-low Text, Rj 0, End EOF at once with `onLogout` 1, ev 1.
  - `TooLowPeerLogout107.CloseDuringTheReceipt_WaitsForTheReset` (C-2.5; B-104-2; Risk R1): a `close()` begun while
    the receipt's reset unit is held in its store call (the 104 rig's hold) returns after the unit, with the reset made
    once. R {1, 1} read at `close()`'s return (ruling R17: the peer may read EOF first), fA 1, W too-low Text, Rj 0,
    End `close()` returns after the unit, `onLogout` 1, ev 1.
  - `TooLowPeerLogout107.Toml_ResetOnLogout_Resets`: a session loaded from TOML with `reset_on_logout = true` gives
    R {1, 1} (SC-001's TOML route; D6), fA 1, W too-low Text, Rj 0, End EOF at once with `onLogout` 1, ev 1.
  - Row F1 (Gate A round 1, F-5), *(proposed)* `TooLowPeerLogout107.LogonReceived_TooLowLogout_FromAdminOnce_Resets`,
    on T025's LogonReceived rig (`ResetOnLogout104.LogonReceivedLogoutWhileClosing_ResetOnceByTheArm`'s setup) with
    the knob on, the peer's Logout below NextNumIn without 43=Y. Unconditional: no "covered by construction" escape.
    Its oracle per window (research row F1, a reading derived from source):
    - with `close(graceful)` held in its flush, before phase 1: W none (`inbound_logout_leaf_` writes in Active only),
      fA 1, Rj 0, ev 0 (the in-sequence arm emits it in Active only), R {1, 1} read at `close()`'s return (R17), End
      Disconnected with `onLogout` 0 (it fires only on an edge out of Active), `close()` returns after the reset;
    - as a second arm, if T025 found the rig can hold `close(graceful)`'s phase-1 Logout in flight with the state still
      LogonReceived: row D15's oracle (W none, fA 1, R {1, 1}; a rejecting `fromAdmin`: Rj 0, R unchanged, R8). An arm
      the rig cannot drive is recorded with its reason and goes to the orchestrator.

    RED on the base on fA and R (today the frame takes `send_ending_logout_`: no `fromAdmin`, no reset).
- [X] T041 [US1] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Commit the cells (`C1`). Read T035 to T040 on `$B`, with `session_107_tests`, `session_105_tests`
  and the late-parse binary overlaid. Record per cell its RED reason or its guard status, the test count and the skip
  count.

### Implementation for US1

- [X] T042 [US1] `include/fixpp/session/session.hpp`, `src/session/session.cpp`: one private predicate for E-1's
  frame *(proposed name `is_receipt_too_low_logout_`)*. Its terms: MsgType 5; MsgSeqNum(34) parses, is not 0 and is
  below NextNumIn; no PossDupFlag(43)=Y; `validate_sequence_numbers` on (data-model E-1). Arm B, the deadline site
  (T064) and the armed branch (T065) share it (Risk R5).
- [X] T043 [US1] `include/fixpp/session/session.hpp`, `src/session/session.cpp`: the receipt sub-arm
  `on_inbound_active_too_low_logout_` (plan Structure Decision; data-model E-2, E-3; research decision D4), beside
  `on_inbound_active_logout_`. Steps, in order:
  1. Take the receipt owner at entry (E-2), and claim the pending too-high mark (`claim_peer_logout_none_`), with no
     owed reset set. T112 adds the claim's veto read (ruling R19; data-model E-13's sub-arm row).
  2. Write the Logout through `inbound_logout_leaf_`, kind `reply`, with the too-low Text and no wait. The leaf writes
     in Active only: in LogonReceived it returns without a write (row F1).
  3. In Active, emit the event, with or without the knob (E-3 step 3); in LogonReceived emit none (row F1).
  4. Call `fromAdmin` through `parse_and_dispatch_` over the session's inbound parse buffer.
  5. No persist, and NextNumIn not advanced.
  6. Record Disconnected (`onLogout` on the pre-reset numbers).
  7. Under `reset_on_logout`, unless `fromAdmin` rejected or threw (and, from T112, unless the claimed mark is
     vetoed), run T033's reset-point macro.
  8. Close at the frame's exit.

  The endings:
  - a reject writes R2's best-effort Reject after the Logout, with RefSeqNum(45) M, and no reset;
  - a throw returns `app_callback_threw`, with no Reject and no reset;
  - a late parse failure closes, with no reset;
  - a `toAdmin` throw or a failed assign gives no reset;
  - a store failure, a write failure or a frame that does not fit still resets.

  Constraints (plan): the allocation posture is the plan's Constitution Check row (ruling R18), witnessed by T163c; no
  new spawned coroutine (`co_spawn`), mutex or `replay_gate` use; no new local held across an await that outlives the
  frame.
- [X] T044 [US1] `src/session/session.cpp`: in `on_inbound_active_out_of_sequence_`, Arm B hands E-1's frame
  (T042's predicate) to the sub-arm. `send_ending_logout_` is unchanged for every other caller. Comments, per research
  Supersession:
  - 105 T143b's banner and Arm B's comment name "107 (B126, fixpp#719)";
  - 103 research decision D9's "Arm B … ends the session" for a Logout is replaced;
  - B-103-10's "no `fromAdmin` … and no event" for the peer's own Logout.
- [X] T045 [US1] `.specify/decisions/107-too-low-peer-logout-evidence.md`: At the head: `-L 107`, `-L 105`, `-L 104` and `-L 103` unfiltered are GREEN, and so is the
  late-parse binary. Record the counts. Read the diff for any new local declared before a `co_await` that it outlives,
  and record the reading. Commit `H1`, then `codegraph sync`.

### Mutant arms for US1 (in `$M` at `H1`)

- [X] T046 [US1] In `$M`'s `src/session/session.cpp`: M1: delete the sub-arm's reset point. RED: `TooLowPeerLogout107.KnobOn_ResetsAtTheReceipt`, and after
  T062 also `ArmedAndUnarmed_SameNumbers`.
- [X] T047 [US1] In `$M`'s `src/session/session.cpp`: M2: delete the sub-arm's `fromAdmin` call. RED: `KnobOn_*`, `KnobOff_*` and `FromAdmin*`.
- [X] T048 [US1] In `$M`'s `src/session/session.cpp`: M3: reset despite a reject (drop the rejected guard). RED:
  `TooLowPeerLogout107.FromAdminRejects_RejectAfterTheLogout_NoReset`.
- [X] T049 [US1] In `$M`'s `src/session/session.cpp`: M4: record Disconnected before `fromAdmin` (route the frame through `send_ending_logout_` unchanged).
  RED: `TooLowPeerLogout107.Order_LogoutThenFromAdminThenOnLogoutThenReset`.
- [X] T050 [US1] In `$M`'s `src/session/session.cpp`: M5: call `fromAdmin` before the Logout's leaf (QuickFIX's order, against R1). RED:
  `TooLowPeerLogout107.SendFromFromAdmin_Refused` and `Order_*`.
- [X] T051 [US1] In `$M`'s `src/session/session.cpp`: M6: no receipt owner at the entry. RED: `TooLowPeerLogout107.CloseDuringTheReceipt_WaitsForTheReset`
  (and the Debug assertion of `enter_receipt_reset_point_`).
  *(Ruling R32 (1):)* done with both readings. Debug: the assertion of `enter_receipt_reset_point_` aborts (exit 134), M6's
  recorded witness. Release (`$M`'s `linux-clang-release`, the assertion compiled out): GREEN under M6, since `close()`'s
  wait condition `reset_unit_in_flight_` alone keeps it waiting, so M6 is equivalent outside Debug. Both readings are in
  the evidence file (US1's mutant table and its release addendum).
- [X] T052 [US1] In `$M`'s `src/session/session.cpp`: M7: widen the predicate (drop the PossDupFlag term, then the too-low term, as two arms). RED: the
  FR-006 controls of T091 and T136, and `LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait`.
  *(Ruling R31 (5):)* open until T064, T065, T091 and T136 exist; M7 is re-read then.
  *(Ruling R40 (1):)* retired as equivalent by construction. The condition: at every call site of
  `is_receipt_too_low_logout_`, each term the mutant drops is implied by the guard under which that call site is
  reached. Re-derive it: list the call sites with `git grep -n 'is_receipt_too_low_logout_(' -- src`, read each one
  with the guard it is reached under, and check that every dropped term follows from that guard. If a route is found
  where a dropped term is not implied, M7 is reopened with a cell.
- [X] T053 [US1] In `$M`'s `src/session/session.cpp`: M8: drop the event. RED: `KnobOn_*` and `KnobOff_*`.
- [X] T054 [US1] In `$M`'s `src/session/session.cpp`: M10: reset on a `toAdmin` throw or a failed assign (ignore the leaf's error). RED:
  `ReplyEndings_ToAdminThrow` and `ReplyEndings_AssignFailure`.
- [X] T054a [US1] In `$M`'s `src/session/session.cpp`: M46 *(proposed; Gate A round 1, row F1)*: the sub-arm admits
  Active only, so a too-low Logout in LogonReceived keeps `send_ending_logout_`. RED:
  `TooLowPeerLogout107.LogonReceived_TooLowLogout_FromAdminOnce_Resets` (fA 0, R unchanged).
- [X] T054b [US1] In `$M`'s `src/session/session.cpp`: M48 *(proposed; Gate A round 2, F-2)*: the sub-arm emits the
  event outside Active (step 3's state test dropped). RED: `TooLowPeerLogout107.LogonReceived_TooLowLogout_FromAdminOnce_Resets`
  (ev 1).

**Checkpoint**: US1 is GREEN and every US1 mutant is RED. The MVP route is in place.

---

## Phase 4: User Story 2 — the reply stays what the FIX documents prescribe (Priority: P2) (FR-001, FR-005; SC-003; contract C-1)

**Goal**: the too-low Logout keeps its Text(58), no Text-less reply takes its place, no SessionStatus(1409) is added,
and the C route is unchanged.

**Independent test**: T035's re-pinned cells keep their reply assertions. The C and interop controls pass unmodified.

- [X] T055 [US2] `tests/session/test_105_logout_wait.cpp`: read T035's diff. The reply, Text, EOF-at-once,
  NextNumIn and one-`onLogout` assertions are kept, none deleted or weakened (US2 scenario 1). Record the reading.
- [X] T056 [US2] `tests/session/test_107_too_low_peer_logout.cpp`:
  `TooLowPeerLogout107.Reply_OneTooLowLogoutNoPlainReplyNo1409` *(proposed)* [guard: M40]. Over both roles, both knobs
  and AwaitingResend, exactly one Logout is written, carrying the too-low Text; no Text-less Logout; no tag 1409
  (FR-005, fixpp#734); Rj 0. It is GREEN on the base (the reply is unchanged).
- [X] T057 [US2] [control] Unmodified at the head: `Capi105Wait.PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce`
  and `Capi105Wait.PeersLogoutAtTheGapDeadline_DeadlineLogoutThenEofAtOnce` (`capi_recovery_liveness`; SC-003's C
  witness). `ThornyRecoveryFixture.Qfj750_LogoutTooLowSeqnumStillDisconnects` (`interop_thorny_recovery_us2_tests`)
  passes too; re-read its header comment in
  `tests/interop/thorny/recovery/qfj-750-logout-seqnum-mismatch_test.cpp` for a "no reset" or "no callback" claim, and
  amend it if one is found.
- [X] T058 [US2] In `$M`'s `src/session/session.cpp`: M40 *(proposed)*: the sub-arm writes `acknowledge_peer_logout_`'s plain reply in place of the too-low
  Logout. RED: T056, T035's re-pinned cells and `Capi105Wait.PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce`.

**Checkpoint**: the wire is the documents' (C-1). FR-005's departure is recorded by T156.

---

## Phase 5: User Story 3 — one rule at the gap deadline and with fixpp's own wait armed (Priority: P1) (ruling R5, OR-6, OR-7; FR-008, FR-009; contract C-9.1, C-9.2; data-model E-1b, E-4, E-7; rows D8a, D8b, C1, C3, C4, C7)

**Goal**:
- At the gap deadline, a peer Logout without 43=Y, below or above NextNumIn, gets the deadline's Logout (Text kept),
  then the event, `fromAdmin` (R7), Disconnected, and the reset.
- With fixpp's own ending wait armed, a Logout off NextNumIn, with 34 valid and not a PossDup below NextNumIn, reaches
  `fromAdmin` between the event and Disconnected, at any number and with validation on or off.
- A rejecting `fromAdmin` on the armed wait, in-sequence route (C1) included, writes no Reject (R8).

**Independent test**: `-L 107`, plus `session_105_tests` filtered to T059 and T061.

### RED cells for US3 (write first)

- [X] T059 [US3] `tests/session/test_105_logout_wait.cpp` (`session_105_tests`, both roles; research decision D8).
  Re-pins:
  - `LogoutWait105.PeerLogoutBelowNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` (row D8a) gets its own
    expectation: R {1, 1}, fA 1, W deadline Text, Rj 0, End EOF at once, ev 1.
  - `LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` (row D8b): R {1, 1} (was
    {2, written + 1}), fA 1, W deadline Text, Rj 0, End EOF at once with NextNumIn 2 and `onLogout` 1, ev 1.

  Both are RED on R and fA.
- [X] T060 [US3] `tests/session/test_107_too_low_peer_logout.cpp` (rows D8a, D8b; FR-008; C-9.1):
  - `TooLowPeerLogout107.AtTheGapDeadline_DeadlineLogoutThenReset`: O5 as T059's D8a (the same state): R {1, 1}, fA 1,
    W deadline Text, Rj 0, End EOF at once with `onLogout` 1, ev 1.
  - `TooLowPeerLogout107.AboveAtTheGapDeadline_KnobOff_NumbersKept_EventOnce` (Engine, both roles): W deadline Text,
    ev 1, fA 1 (R7; T001 reconciles research decision D8's R5-era 0), R unchanged, Rj 0, End EOF at once with
    `onLogout` 1.
  - `TooLowPeerLogout107Direct.AboveAtTheGapDeadline_Resets`: T059's D8b reading on a direct Session: R {1, 1}, fA 1,
    W deadline Text, Rj 0, End closed at once with `onLogout` 1, ev 1.
  - `TooLowPeerLogout107.AboveAtTheGapDeadline_OnLogoutBeforeReset`: inside `onLogout` the store holds the old
    numbers; O5 as T059's D8b: R {1, 1} at EOF, fA 1, W deadline Text, Rj 0, End EOF at once with `onLogout` 1, ev 1.
  - `TooLowPeerLogout107.AboveAtTheGapDeadline_FromAdminRejects_RejectAfterTheDeadlineLogout_NoReset` *(proposed)*:
    W deadline Text, then Rj 1 (R2: fixpp's Logout is the response), R unchanged, fA 1 (the rejection recorded), End
    EOF at once with `onLogout` 1, ev 1.
- [X] T061 [US3] `tests/session/test_105_logout_wait.cpp` (105 T042 cells; research decision D8). Re-pins, through T032's
  helper arguments:
  - `LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets` (C3): fA 0 → 1; R reset, W none (fixpp's own
    Logout already sent), no persist, EOF and `onLogout` 1 unchanged, Rj 0, ev 1.
  - `LogoutWait105.GapDeadline_PeerLogoutAboveNextNumIn_EndsWaitAndResets` (C4): fA 0 → 1, no longer a control; R
    reset, W none, Rj 0, End the wait ends, EOF and `onLogout` 1, ev 1.
  - `LogoutWait105.SendingTimeReject_PeerLogoutInSequence_EndsWait`, `LogoutWait105.OrigSendingTimeReject_PeerLogoutEndsWait`
    and `LogoutWait105.PeerLogoutPossDupY_AtNextNumIn_EndsWait` (C1): only their helper call changes; fA stays 1.
  - `LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait` (C5): only its helper call changes; fA stays 0. Its
    [control] reading is T091's.

  105 T042's banner "fromAdmin called for the peer's Logout only at NextNumIn" is rewritten.
- [X] T062 [US3] `tests/session/test_107_too_low_peer_logout.cpp` (rows C1, C3, C4, C7; FR-009, FR-011;
  C-9.2, C-9.8):
  - `TooLowPeerLogout107.Armed_TooLow_FromAdminAfterOwnLogout` (C3): inside `fromAdmin` fixpp's own Logout is on the
    wire, no reply follows, and the store holds the old numbers; `onLogout` after it; R reset at EOF. O5: R {1, 1},
    fA 1, W none, Rj 0, End the wait ends, EOF and `onLogout` 1, ev 1.
  - `Armed107.TooLow_FromAdminRejects_NoReject_NoReset` (C3, R8): Rj 0, R unchanged, End: the wait ends, `onLogout` 1;
    fA 1 (the rejection recorded), W none, ev 1.
  - `Armed107.AtNextNumIn_FromAdminRejects_NoReject_NoReset` (C1, R8): Rj 0 (today a best-effort Reject; U-6, no cell
    pins it), R unchanged; fA 1 (the rejection recorded), W none, End the wait ends, `onLogout` 1, ev 1, NextNumIn
    advanced by one.
  - `Armed107.Above_FromAdminOnce` (C4): fA 1, R reset, W none, Rj 0, End the wait ends, `onLogout` 1, ev 1.
  - `Armed107.ValidationOff_FromAdminOnce` (C7): validation off, below without 43=Y and above with any 43; fA 1,
    R reset, W none, Rj 0, End the wait ends, `onLogout` 1, ev 1.
  - `TooLowPeerLogout107.Armed_TooLow_FromAdminThrows_AppCallbackThrew_NoReset` (direct): End `app_callback_threw`,
    R unchanged; fA 1 (the throwing call), W none, Rj 0, ev 1.
  - `TooLowPeerLogout107.Armed_TooLow_LateParseFailure_NoReset`, in T025's late-parse file: End the late-parse close,
    R unchanged, fA 0, W none, Rj 0, ev 1.
  - `TooLowPeerLogout107.ArmedAndUnarmed_SameNumbers` (SC-002's pair; C-2.4): one too-low Logout with and without the
    wait armed gives the same R and the same fA count at EOF; Rj 0 on both, W too-low Text unarmed and none armed, End
    EOF with `onLogout` 1 on both, ev 1 on both.
- [X] T063 [US3] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Commit the cells (`C2`). Read T059 to T062 on `$B` and record each RED reason. The C1 Reject
  cell's RED is "Rj 1".

### Implementation for US3

- [X] T064 [US3] `src/session/session.cpp`: the deadline site at the head of `on_inbound_active_out_of_sequence_`
  (`resend_gap_deadline_`'s caller). Past the deadline, a 35=5 frame without 43=Y, below (D8a) or above (D8b)
  NextNumIn, is handed to the sub-arm, which runs its steps 1 to 8 with the deadline's Logout (its Text, no wait, kind
  reply) as step 2's Logout (data-model E-4), `fromAdmin` after the write (R1, R7). The site writes no Logout of its
  own and claims no mark of its own: the sub-arm's step 1 is the claim (data-model E-13's sub-arm row).
  - The PossDup frames at the deadline (D8c, D8d) are not handled here; they are T094's.
  - `resend_gap_deadline_`'s comment ("… unless the frame at the deadline is itself the peer's Logout (T143c)") names
    the sub-arm.
  - *(Ruling R19.)* The sub-arm's claim of a pending mark here reads its veto, and a too-high frame (D8b) that meets
    the deadline while a too-high mark is pending reaches no `fromAdmin` (row D12's rule: the mark's receipt delivered
    the too-high Logout). Both land with the mark's receipt and veto, in T112; cells T106a, mutant M49 (T122b).
- [X] T065 [US3] `src/session/session.cpp`:
  - In `on_inbound_ending_response_`'s off-NextNumIn branch, call `fromAdmin` (through `parse_and_dispatch_`) between
    the event and Disconnected for C3, C4 and C7. Its endings: a reject writes no Reject (R8) and no reset; a throw
    gives `app_callback_threw` and no reset; a late parse failure gives the close and no reset.
  - C5 keeps no `fromAdmin` (P-2). C6's change is T095's.
  - In `on_inbound_active_logout_` after `resolve_ending_wait_` (C1), a rejecting `fromAdmin` writes no Reject (R8).
  - Both Reject decisions read one private predicate, "fixpp's own Logout is on the wire or being written"
    *(proposed name `own_logout_on_the_wire_`)*. Here it is true on the armed wait only; T128 widens it.

  The comment "Off NextNumIn, acknowledge_peer_logout_'s shape, with no number consumed, no persist and no fromAdmin"
  is superseded for this frame and names "107 (B126, fixpp#719), ruling R5". `on_inbound_active_logout_`'s
  "fromAdmin reject on Logout: emit Reject(35=3) but still disconnect" is narrowed, naming ruling R8.
- [X] T066 [US3] `.specify/decisions/107-too-low-peer-logout-evidence.md`: At the head: `-L 107`, `-L 105` (with `session_105_seam_tests`), `-L 104`, `-L 103` and
  `session_537_gap_deadline` are GREEN. Record the counts. Commit `H2`, then `codegraph sync`.

### Mutant arms for US3 (in `$M` at `H2`)

- [X] T067 [US3] In `$M`'s `src/session/session.cpp`: M9: the deadline site keeps `send_ending_logout_` for a too-low Logout. RED:
  `TooLowPeerLogout107.AtTheGapDeadline_DeadlineLogoutThenReset` and the re-pinned D8a cell.
- [X] T068 [US3] In `$M`'s `src/session/session.cpp`: M13: the deadline site keeps `send_ending_logout_` for a too-high Logout (OR-6). RED:
  `LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` and `AboveAtTheGapDeadline_*`.
- [X] T069 [US3] In `$M`'s `src/session/session.cpp`: M11: delete the armed branch's `fromAdmin` call (OR-7). RED:
  `LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets`, `Armed_TooLow_*` and `ArmedAndUnarmed_SameNumbers`.
- [X] T070 [US3] In `$M`'s `src/session/session.cpp`: M14: drop the 43=Y term on the armed branch. RED: `LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait`.
- [X] T071 [US3] In `$M`'s `src/session/session.cpp`: M15: reset on the armed branch despite a reject. RED: `Armed107.TooLow_FromAdminRejects_NoReject_NoReset`
  (research decision D8 called it `Armed_TooLow_FromAdminRejects_NoReset` before R8 renamed it).
- [X] T072 [US3] In `$M`'s `src/session/session.cpp`: M17: drop the armed branch's "MsgSeqNum(34) not 0" term. RED:
  `LogoutWait105Direct.PeerLogoutMsgSeqNumZero_DuringWait_EndsWaitNoAdvance` (`tests/session/test_105_seams.cpp`,
  `session_105_seam_tests`) [control at the head]. *(Ruling R34 (3).)* Subsumed by M23 (T099): T095 removed the
  redundant term, so M17's site is M23's return, and M23 kills C6 (`Armed107.MsgSeqNumZero_KnobOn_NoReset_NoEvent`).
- [X] T073 [US3] In `$M`'s `src/session/session.cpp`: M25 (R8): write the best-effort Reject on the armed in-sequence route. RED:
  `Armed107.AtNextNumIn_FromAdminRejects_NoReject_NoReset`.

**Checkpoint**: one too-low Logout gives one reading, armed or not, before or past the deadline (C-2.4).

---

## Phase 6: User Story 4 (part a) — LogoutSent and LogonSent (Priority: P1) (ruling R7, I-2, U-9, R13; FR-010, FR-011, FR-012, FR-015; contract C-9.4, C-9.5, C-9.7; data-model E-8, E-9; rows A2, A3, A4, A7)

**Goal**: the peer's Logout confirming fixpp's `close(graceful)`, and the peer's Logout refusing fixpp's Logon, each
reach `fromAdmin` once before Disconnected; the reset is made under the knob. In LogonSent, arm S's branch runs whatever
the knob, with its mTLS gate first. A rejecting `fromAdmin` writes no Reject on either route (R8, U-9). *(Ruling R13:)*
the frame classes hold on both: a MsgSeqNum(34) missing, unparseable or 0 gets neither `fromAdmin` nor the reset, and a
PossDup Logout below NextNumIn gets the reset and no `fromAdmin`; the frame ends the wait or the arm as today.

**Independent test**: `-L 107`, plus `session_104_tests` filtered to T076.

### RED cells (write first)

- [X] T074 [US4] `tests/session/test_107_too_low_peer_logout.cpp` (row A7; C-9.4):
  - `LogoutSent107.FromAdminOnce_ThenDisconnected_ThenReset`: R {1, 1}, fA 1 after `onLogout` (which fired at fixpp's
    own Active→LogoutSent edge, data-model E-9) and before Disconnected, W none, Rj 0, End: phase 1 woken and
    Disconnected. Each ending cell below also reads End "phase 1 woken" (`close()` returns without waiting out its
    grace; step 9 audit, accepted by ruling R14 for Gate A).
  - `LogoutSent107.FromAdminRejects_NoReject_NoReset` (R8): Rj 0, R unchanged, fA 1 (the rejection recorded).
  - `LogoutSent107.FromAdminThrows_AppCallbackThrew_NoReset` (direct): End `app_callback_threw`, R unchanged, fA 1
    (the throwing call), Rj 0.
  - `LogoutSent107.LateParseFailure_Closes_NoReset`, in T025's late-parse file: End the close, R unchanged, fA 0, Rj 0.

  Every cell of this task reads W none and ev 0 (LogoutSent writes no Logout and emits no event, data-model E-9), and
  `onLogout` 1, fired at fixpp's own Active→LogoutSent edge before the peer's Logout.
- [X] T075 [US4] `tests/session/test_107_too_low_peer_logout.cpp` (rows A2, A3; C-9.5):
  - `LogonSent107.KnobOn_FromAdminOnce_ThenReset`: fA 1, R {1, 1}, W none (104 DQ-9 kept), Rj 0, End Disconnected.
  - `LogonSent107.KnobOff_FromAdminOnce_NoReset`: fA 1, R unchanged, Rj 0, End Disconnected. RED: today
    `interpret_logon` refuses the frame as a non-Logon.
  - `LogonSent107.FromAdminRejects_NoReject_NoReset` (U-9): Rj 0, R unchanged, End Disconnected, fA 1 (the rejection
    recorded).
  - `LogonSent107.FromAdminThrows_AppCallbackThrew_NoReset`: End `app_callback_threw`, R unchanged, fA 1 (the
    throwing call), Rj 0.
  - `LogonSent107.LateParseFailure_Closes_NoReset`, in T025's late-parse file: End the close, R unchanged, fA 0, Rj 0.

  Every cell of this task reads W none and ev 0 (data-model E-9) and `onLogout` 0 (the session never logged on).
- [X] T075a [US4] `tests/session/test_107_too_low_peer_logout.cpp` (row A7; C-9.4, C-9.7; ruling R13, the frame
  classes in LogoutSent). Knob on. Each cell also reads End "phase 1 woken" and Disconnected (the frame ends the wait
  whatever its class, 104 DQ-14's ending), W none, Rj 0, ev 0, NextNumIn unchanged:
  - `LogoutSent107.MsgSeqNumZero_WaitEnds_NoFromAdmin_NoReset` *(proposed)*: the peer's Logout with 34 = 0, and as
    arms 34 missing and unparseable (the header scan records no fault for an absent or non-numeric 34, so each reaches
    the arm): fA 0, R unchanged. RED: today the arm resets whatever the 34.
  - [guard: M44] `LogoutSent107.PossDupBelowNextNumIn_WaitEnds_NoFromAdmin_Reset` *(proposed)*: 43=Y, 34 below
    NextNumIn (the rig seeds NextNumIn of at least 2 before `close(graceful)`), 122 omitted (no stage 1 runs here, so
    the class is "43=Y below NextNumIn", not stage-1-refused): fA 0, R {1, 1}, Rj 0. GREEN on the base (no `fromAdmin`
    today); its spurious hit under M44 is fA 1.
- [X] T075b [US4] `tests/session/test_107_too_low_peer_logout.cpp` (rows A2, A3; C-9.5, C-9.7; ruling R13, the frame
  classes in LogonSent; U-9 and I-2 for the rest of the arm). Identity admitted (the mTLS gate runs first and is A4's,
  T076). Each cell reads W none (104 DQ-9 kept), Rj 0, ev 0, End Disconnected with no `onLogout`:
  - `LogonSent107.KnobOn_MsgSeqNumZero_NoFromAdmin_NoReset` *(proposed)*: 34 = 0, and as arms missing and unparseable:
    fA 0, R unchanged. RED: today arm S resets whatever the 34.
  - [guard: M44] `LogonSent107.KnobOff_MsgSeqNumZero_NoFromAdmin_NoReset` *(proposed)*: the same frame, knob off: fA 0,
    R unchanged. GREEN on the base (`interpret_logon` refuses it as a non-Logon); its spurious hit under M44 is fA 1.
  - [guard: M44] `LogonSent107.KnobOn_PossDupBelowNextNumIn_NoFromAdmin_Reset` *(proposed)*: 43=Y, 34 below NextNumIn,
    122 omitted. The store is seeded with NextNumIn of at least 2 before the Logon is sent: with a fresh store "below
    NextNumIn" can only be 34 = 0, which is the other class, and the cell would be vacuous. fA 0, R {1, 1}. GREEN on the
    base; its spurious hit under M44 is fA 1.
  - [guard: M44] `LogonSent107.KnobOff_PossDupBelowNextNumIn_NoFromAdmin_NoReset` *(proposed)*: the same frame, knob
    off: fA 0, R unchanged. Its spurious hit under M44 is fA 1.
- [X] T075c [US4] `tests/session/test_107_too_low_peer_logout.cpp` (rows A2, A3, A7; C-9.4, C-9.5, C-9.7; ruling
  R15(1); Gate A round 1, F-3). The pins of R15(1)'s asymmetry, which T156 cites: neither cold arm runs stage 1, so a
  43=Y Logout at or above NextNumIn there is a readable Logout whatever its OrigSendingTime(122). Each cell feeds 43=Y,
  34 at or above NextNumIn, with three arms for 122: missing, unparseable, and later than SendingTime(52). Each reads
  W none, Rj 0, ev 0, NextNumIn unchanged:
  - `LogoutSent107.PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_Reset` *(proposed)* (A7): knob on: fA 1,
    R {1, 1}, End phase 1 woken and Disconnected, `onLogout` 1 (fixpp's own edge); with a knob-off arm: fA 1, R
    unchanged. RED on the base on fA (no `fromAdmin` in LogoutSent today).
  - `LogonSent107.KnobOn_PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_Reset` *(proposed)* (A2): identity
    admitted; fA 1, R {1, 1}, End Disconnected with `onLogout` 0. RED on the base on fA.
  - `LogonSent107.KnobOff_PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_NoReset` *(proposed)* (A3): fA 1,
    R unchanged, End Disconnected with `onLogout` 0. RED on the base on fA (`interpret_logon` refuses it today).
- [X] T076 [US4] `tests/session/test_104_reset_on_logout.cpp` (`session_104_tests`; rows A3, A4; I-2). Re-pin
  `ResetOnLogout104.LogonSentLogout_RolOff_MtlsUnauthorised_Unchanged`: knob off, refused identity → the gate's event
  1, fA 0, R unchanged, W none, Rj 0, ev 0, End Disconnected with `onLogout` 0. Today there is no gate event. The name is kept, as research decision D8 rules ("despite its name"), with
  a comment naming "107, ruling R9 (I-2)".
- [X] T077 [US4] [control] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Unmodified at the head:
  - `ResetOnLogout104.Answered_ResetAtReceipt` (A7) and `ResetOnLogout104.LogonSentLogout_Resets` (A2), whose
    `fromAdmin` the new cells read;
  - `ResetOnLogout104.LogonSentLogout_MtlsUnauthorised_NoReset` (A4);
  - `ResetOnLogout104.NotConnectedLogout_NoReset` (A1);
  - the callback-order cells T018 listed. A cell that T018 found with a peer-confirmed `close(graceful)` gains a
    `fromAdmin` entry after `onLogout` instead (data-model E-9), RED first.
  - *(Ruling R13:)* confirm that each control above feeds its Logout a valid MsgSeqNum(34) and no PossDupFlag(43)=Y.
    One that does not changes its reading under T080a: it is a re-pin, not a control, and goes to the orchestrator.
- [X] T078 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Commit the cells (`C3`), read T074 to T076 (T075a, T075b and T075c included) on `$B`, and record.

### Implementation

- [X] T079 [US4] `src/session/session.cpp`: `on_inbound_logout_sent_` calls `fromAdmin` once, through
  `parse_and_dispatch_`, before Disconnected. Its endings: a reject writes no Reject (R8, I-1) and no reset; a throw
  gives `app_callback_threw` and no reset; a late parse failure closes with no reset. No CompID or SendingTime check
  is added (104 DQ-14 keeps that half). Phase 1 is woken on every ending of the arm, the reject, the throw and the late
  parse failure included (data-model E-9; step 9 audit, accepted by ruling R14 for Gate A), and every frame class of
  T080a. The comment "no fromAdmin/fromApp dispatch" (104 RU-2, O19, W10) is
  superseded, naming "107, ruling R7".
- [X] T080 [US4] `src/session/session.cpp`: arm S of `on_inbound_logon_sent_` runs its Logout branch whatever
  `reset_on_logout` (A3). Order: the mTLS gate first, then `fromAdmin`, then Disconnected, then the reset under the
  knob unless it rejected or threw. A reject writes no Reject (U-9). The comments "runs no fromAdmin" and "with the
  knob off the branch does not run" are superseded, naming "107, rulings R7 and R9".
- [X] T080a [US4] `src/session/session.cpp` (ruling R13; data-model E-9 step 2a): `on_inbound_logout_sent_`'s Logout
  branch and arm S's Logout branch of `on_inbound_logon_sent_` (after its mTLS gate) classify the frame by MsgSeqNum(34)
  and PossDupFlag(43) before `fromAdmin`, with the predicate the armed route uses (data-model E-7, T065 and T095):
  a 34 missing, unparseable or 0 skips `fromAdmin` and the reset; a 43=Y frame below NextNumIn, with any 122, skips
  `fromAdmin` and keeps the reset under the knob. The ending does not change: Disconnected, and in LogoutSent phase 1
  woken, whatever the class; NextNumIn is not advanced; no CompID, SendingTime or OrigSendingTime check is added (104
  DQ-14). The classification never reads OrigSendingTime(122): a 43=Y frame at or above NextNumIn is a readable Logout
  whatever its 122 (ruling R15(1); T075c). `on_inbound_logout_sent_`'s comment "The frame's MsgSeqNum is not read" is superseded, naming "107 (B126,
  fixpp#719), ruling R13" (research Supersession).
- [X] T081 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: At the head: `-L 107`, `-L 104`, `-L 105`, `session_563_564_callback_send` and the
  `application_lifecycle_019_test` ctest are GREEN. Commit `H3`, then `codegraph sync`.
  *(Ruling R33:)* the gate also runs `session_101_tests`, and its re-pins are GREEN at the head, each by its
  `--gtest_filter`: `UnaskedResetAck104.Mtls_Unauthorised_NoReset` (`session_104_tests`), whose authorised twin counts
  the mTLS gate's event only from a mark taken after its first connection ends (the T013 census row on that twin's
  comment read "not this route": a census miss); `OneMsgType101.W101_27_OneMsgType_Fix44Validating` and
  `OneMsgType101.W101_27_OneMsgType_FixtOff` (`session_101_tests`), re-pinned to fromAdmin=1 for the LogoutSent Logout
  (R7, row A7). The twin is shown RED under a seeded event on its admitted path.

### Mutant arms (in `$M` at `H3`)

- [X] T082 [US4] In `$M`'s `src/session/session.cpp`: M18: drop `fromAdmin` from LogoutSent. RED: `LogoutSent107.FromAdminOnce_ThenDisconnected_ThenReset`
  (and, after T144, the A7 parity cell).
- [X] T083 [US4] In `$M`'s `src/session/session.cpp`: M19: run arm S's branch only under `reset_on_logout`. RED: `LogonSent107.KnobOff_FromAdminOnce_NoReset`
  and the re-pinned `ResetOnLogout104.LogonSentLogout_RolOff_MtlsUnauthorised_Unchanged`.
- [X] T084 [US4] In `$M`'s `src/session/session.cpp`: M26 (R8): write the Reject in LogoutSent. RED: `LogoutSent107.FromAdminRejects_NoReject_NoReset`.
- [X] T085 [US4] In `$M`'s `src/session/session.cpp`: M39 (U-9): write a Reject in LogonSent. RED: `LogonSent107.FromAdminRejects_NoReject_NoReset`.
- [X] T085a [US4] In `$M`'s `src/session/session.cpp`: M44 *(proposed; R13)*: skip the classification of T080a, in two
  arms: (a) in LogoutSent's Logout branch; (b) in arm S's Logout branch. RED under arm (a):
  `LogoutSent107.MsgSeqNumZero_WaitEnds_NoFromAdmin_NoReset` and `LogoutSent107.PossDupBelowNextNumIn_WaitEnds_NoFromAdmin_Reset`
  (fA 1); under arm (b): the four cells of T075b (fA 1; and R reset for `KnobOn_MsgSeqNumZero`). After T144, also the A2,
  A3 and A7 instances of `Parity107.PossDupBelow_*` and `Parity107.MsgSeqNumInvalid_*`. Each MsgSeqNum(34) cell's
  reading is recorded per variant (34 = 0, missing, unparseable); a variant that reads GREEN under M44 is vacuous for
  that variant only, and goes to the orchestrator.
- [X] T085b [US4] In `$M`'s `src/session/session.cpp`: M45 *(proposed; ruling R15(1); Gate A round 1, F-3)*: the
  wrong "fix" US4 scenario 4 used to invite. The cold arms read OrigSendingTime(122) and treat a 43=Y Logout at or
  above NextNumIn whose 122 is missing, unparseable or later than 52 as stage-1-refused (no `fromAdmin`), in two
  arms: (a) LogoutSent's Logout branch; (b) arm S's Logout branch. RED under arm (a):
  `LogoutSent107.PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_Reset`; under arm (b):
  `LogonSent107.KnobOn_PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_Reset` and
  `LogonSent107.KnobOff_PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_NoReset` (fA 0 instead of 1). Each
  122 arm's reading is recorded; one that reads GREEN is vacuous for that arm and goes to the orchestrator.

---

## Phase 7: User Story 4 (part b) — the frame-class exceptions (Priority: P1) (ruling R7, P-1, P-2, P-3; FR-012; contract C-9.7; data-model E-8; rows C5, C6, D3, D4, D8c, D8d)

**Goal**: a PossDup Logout below NextNumIn, and one that stage 1 refuses, reset where the session ends on them and reach
no `fromAdmin`. A Logout whose MsgSeqNum(34) is missing, unparseable or 0 gets neither the reset nor `fromAdmin`, on
every route; the armed route's reset for it is withdrawn.

### RED cells (write first)

- [X] T086 [US4] `tests/session/test_105_logout_wait.cpp` (row D4; P-3). Re-pin
  `LogoutWait105.PeerPossDupLogoutLateOrigSendingTime_RejectThenLogoutNoWaitEofAtOnce`: Rj 1 (371=122, 373=10) then
  W plain Logout, unchanged; R {1, 1} under the knob (was unchanged); fA 0; ev 1; End EOF at once. Also re-pin
  `LogoutWait105Direct.PeerPossDupLogoutLateOrigSendingTime_RejectThenLogoutClosedAtOnce`, with the reset assertion
  per T024 and the Engine cell's other values: Rj 1 then W plain, fA 0, ev 1, End closed at once with `onLogout` 1.
- [X] T087 [US4] `tests/session/test_107_too_low_peer_logout.cpp`:
  - `ArmD107.KnobOn_RejectLogoutThenReset_NoFromAdmin` (row D4, at and below NextNumIn): Rj 1, then the Logout (W
    plain), then ev 1 and R {1, 1}; fA 0; End EOF at once with `onLogout` 1.
  - `ArmD107.AboveNextNumIn_ResendOutstanding_RejectLogoutReset_NoFromAdmin` *(proposed)* (row D4's half above
    NextNumIn with validation on and a resend outstanding, where the too-high arm is skipped): the knob on, a resend
    outstanding before its deadline, 43=Y above NextNumIn, 122 later than 52: Rj 1 (371=122, 373=10), then the Logout
    (W plain), ev 1, R {1, 1}; fA 0; End EOF at once with `onLogout` 1. RED on the base on R and ev, as the cell above.
- [X] T088 [US4] `tests/session/test_105_logout_wait.cpp` (row D8c). Re-pin
  `LogoutWait105.PeerPossDupLogoutNoOrigSendingTimeAtGapDeadline_DeadlineLogoutNoWait`: W deadline Text unchanged;
  R {1, 1}; fA 0; ev 1; Rj 0; End EOF at once with `onLogout` 1. Through T032's split helper, which keeps no reset only for routes outside the class.
  *(Ruling R34 (2); Article IX §1.)* An RC#1 arm in the same cell: 43=Y with an unparseable 122 at the deadline (RC#1's
  deadline call), with the same values. RED on the base on R and ev.
- [X] T089 [US4] `tests/session/test_107_too_low_peer_logout.cpp`: `Deadline107.PossDupBelow_ResetsNoFromAdmin`
  (row D8d, 43=Y with a valid 122 below NextNumIn at the deadline): W deadline Text, R {1, 1}, fA 0, Rj 0, ev 1, End
  EOF at once with `onLogout` 1.
- [X] T090 [US4] `tests/session/test_105_seams.cpp` (`session_105_seam_tests`; row C6; P-1), beside its knob-off
  control: `Armed107.MsgSeqNumZero_KnobOn_NoReset_NoEvent`. The wait is armed, the knob on, 34 = 0 (and as arms:
  missing, unparseable). The wait ends; R unchanged; ev 0; fA 0; W none; Rj 0; End the wait ends, Disconnected with
  `onLogout` 1. RED: today R is reset and ev is 1. The research decision D8
  name is kept; the file is the control's, because its seam rig is there.
- [X] T091 [US4] [control] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Unmodified at the head:
  - `LogoutWait105Direct.PeerLogoutMsgSeqNumZero_DuringWait_EndsWaitNoAdvance` (C6, knob off);
  - `LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait` (C5, fA 0; assertions unmodified; helper call changed by T061);
  - the D3 silent ending's existing cells, which T017 lists from `MsgSeqNumZero` hits outside the armed route.
  - `LogoutWait105Direct.PeerLogoutAtNextNumIn_CheckInboundRefuses_NotDelivered` (`tests/session/test_105_seams.cpp`,
    `session_105_seam_tests`; row C2);
  - `LogoutWait105Acceptor.PreActiveTooLowLogon_PeerLogoutEndsWaitNoReset` (`tests/session/test_105_logout_wait.cpp`,
    `session_105_tests`; row A6: the wait's end and the numbers; it reads no `fromAdmin` count, which T091a adds);
  - `OneMsgType101.W101_32_NonFixt_5ThenD_Reject14_NotLoggedOut` (`tests/session/test_101_one_msg_type.cpp`,
    `session_101_tests`; row B2: a Logout with a second MsgType draws one Reject with 373=14, the number is consumed,
    the session stays Active).
- [X] T091a [US4] `tests/session/test_107_too_low_peer_logout.cpp` (rows A6, D2, D6, D7; outside the class; FR-006,
  "the plan MUST cite the cell that pins each"). Stage 1's and the PossDup arm's existing cells feed other MsgTypes,
  and A6's reads no `fromAdmin`. Each cell feeds a 35=5 frame with validation on, and is GREEN on the base:
  - [control] `Outside107.PreActiveWait_PeerLogout_NoFromAdmin` *(proposed)* (row A6): the setup of
    `LogoutWait105Acceptor.PreActiveTooLowLogon_PeerLogoutEndsWaitNoReset` (fixpp refuses a too-low Logon with a
    Logout and its pre-Active wait is armed), then the peer's Logout: the wait ends; fA 0, ev 0, R unchanged.
  - [guard: M43] `Outside107.PossDupLogoutAtNextNumIn_NoOrigSendingTime_RejectConsumedStaysActive` *(proposed)*
    (row D2): 43=Y at NextNumIn, 122 missing, and as an arm unparseable: Rj 1 (371=122, 373=1), NextNumIn advanced
    by one, W none, fA 0, ev 0, R unchanged, End stays Active.
  - [control] `Outside107.PossDupLogoutBelow_ValidOrigSendingTime_IgnoredStaysActive` *(proposed)* (row D6): 43=Y
    below NextNumIn with a valid 122: ignored; W none, Rj 0, fA 0, ev 0, R unchanged, End stays Active.
  - [guard: M43] `Outside107.PossDupLogoutBelow_NoOrigSendingTime_RejectStaysActive` *(proposed)* (row D7, validation
    on): 43=Y below NextNumIn, 122 missing, and as an arm unparseable: Rj 1 (371=122, 373=1), NextNumIn unchanged, W
    none, fA 0, ev 0, R unchanged, End stays Active. Row D7's validation-off half above NextNumIn is T134's (R11).
  - [guard: M43] `Outside107.PossDupLogoutAbove_ResendOutstanding_NoOrigSendingTime_RejectStaysActive` *(proposed;
    the step 9 audit's half of row D7)*: validation on, a resend outstanding before its deadline, 43=Y above NextNumIn,
    122 missing, and as an arm unparseable: Rj 1 (371=122, 373=1), NextNumIn unchanged, W none, fA 0, ev 0, R
    unchanged, End stays Active.
- [X] T092 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Commit the cells (`C4`), read T086 to T091a on `$B`, and record.

### Implementation

- [X] T093 [US4] `src/session/session.cpp`: `on_inbound_active_poss_dup_`'s Arm D ending. After its Reject and its
  Logout (kind reply, no wait), the ending gains the event, Disconnected, and the reset under the knob through T033's
  helper; no `fromAdmin` (P-3; FIX-SL §9.4). It opens its receipt with a `pending_receipt_owner` at the ending's entry
  (data-model E-2; step 9 audit, accepted by ruling R14 for Gate A), and Arm D's comment names "107 (B126, fixpp#719), ruling R7" (research Supersession). This ending
  also governs ruling R11's validation-off route: with
  `validate_sequence_numbers` off, a 43=Y Logout above NextNumIn whose 122 is later than 52 reaches it, because stage 1
  runs before the PossDup and knob-off arms (row D4's validation-off half; T134's
  `ValidationOff107.PossDupLogoutAbove_LateOrigSendingTime_RejectLogoutReset_NoFromAdmin`).
- [X] T094 [US4] `src/session/session.cpp`: at the deadline site, a 35=5 frame with 43=Y takes the deadline's
  Logout, then the event, Disconnected and the reset, with no `fromAdmin`. This covers 122 missing or unparseable
  (D8c, via stage 1's deadline call before its Reject) and a valid 122 below NextNumIn (D8d, ahead of the PossDup
  ignore).
- [X] T094a [US4] *(Ruling R34 (1); row D8b's 43=Y half; data-model E-8 row 1.)* A PossDupFlag(43)=Y Logout above
  NextNumIn with a valid OrigSendingTime(122), at the gap deadline. Done before Phase 8's head; T145 does not close the
  enumeration without it.
  - RED cell, `tests/session/test_107_too_low_peer_logout.cpp`: `Deadline107.PossDupAbove_ValidOrigSendingTime_FromAdminResets`
    *(proposed)*, on `Deadline107.PossDupBelow_ResetsNoFromAdmin`'s rig: W deadline Text, fA 1 (then `onLogout`), R
    {1, 1}, Rj 0, ev 1, End EOF at once with `onLogout` 1. RED on the base on fA, ev and R.
  - `src/session/session.cpp`: the D8b term at the head of `on_inbound_active_out_of_sequence_` drops its
    `hdr.poss_dup_flag != "Y"` term, so the frame reaches the sub-arm with `fromAdmin`. A 43=Y frame reaches that term
    only with a 122 that stage 1 validated.
  - Mutant M52 *(proposed; R34 (1)'s "next free one": M15 has no arms)*: restore the term. RED: the cell above.
- [X] T095 [US4] `src/session/session.cpp`: on `on_inbound_ending_response_`, a Logout whose 34 is missing,
  unparseable or 0 ends the wait with no event, no `fromAdmin` and no reset (C6; P-1).
- [X] T096 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: At the head: `-L 107`, `-L 105` (with its seam entry), `session_inbound_poss_dup_tolerance`,
  `session_validation_compat_toggles` (R11's validation-off Arm D route), `session_537_gap_deadline` and `-L 103` are
  GREEN. Commit `H4`, then `codegraph sync`.

### Mutant arms (in `$M` at `H4`)

- [X] T097 [US4] In `$M`'s `src/session/session.cpp`: M12: drop the PossDup-below-NextNumIn exclusion at the deadline site (a `fromAdmin` for it). RED:
  `Deadline107.PossDupBelow_ResetsNoFromAdmin`.
- [X] T098 [US4] In `$M`'s `src/session/session.cpp`: M16: route the deadline site's PossDup Logout to the sub-arm (drop its 43=Y term). RED:
  `LogoutWait105.PeerPossDupLogoutNoOrigSendingTimeAtGapDeadline_DeadlineLogoutNoWait` (fA 1 instead of 0).
  *(Ruling R34 (2); Article IX §1.)* Arm (b): the same edit at RC#1's deadline call. RED: that cell's RC#1 arm (fA 1).
- [X] T099 [US4] In `$M`'s `src/session/session.cpp`: M23 (P-1): keep the armed route's reset for a MsgSeqNum(34) of 0. RED:
  `Armed107.MsgSeqNumZero_KnobOn_NoReset_NoEvent`.
- [X] T100 [US4] In `$M`'s `src/session/session.cpp`: M24 (P-3): two arms, giving the Arm-D Logout `fromAdmin`, then dropping its reset. RED:
  `ArmD107.KnobOn_RejectLogoutThenReset_NoFromAdmin` and `ArmD107.AboveNextNumIn_ResendOutstanding_RejectLogoutReset_NoFromAdmin`
  under each arm (Gate A round 1, F-7: the resend-outstanding entrance reaches the same Arm D).

---

## Phase 8: User Story 4 (part c) — the too-high Logout: `fromAdmin` once, the mark, the take-over's owed reset (Priority: P1) (rulings R7, R9 U-7 U-8, R10 I-3 U-13; FR-013; contract C-9.6, C-9.12; data-model E-10, E-13; research decision D11; rows D9, D10, D11a to D11f, D12)

**Goal**:
- A too-high Logout reaches `fromAdmin` once on every route that ends on it (103 Risk R8 lifted): after the reply when
  acknowledged at once (R1), and at receipt on the 103 mark route (U-7), never again later. A second too-high Logout
  while the mark is pending reaches none.
- An ending of fixpp's that claims a pending mark resets under the knob at its Disconnected, unless the mark carries
  `fromAdmin`'s veto. In that case the Reject follows the claiming Logout (I-3) and no reset is made.
  *(Rulings R27, R28.)* Either is owed only once the claiming Logout gets its MsgSeqNum: one that never gets it makes
  neither, and an outcome keyed to an unresolved writer waits for it (data-model E-13; T105, T106b to T106d).
- A terminal close, a stop, a transport end or a silent ending (U-13) owes nothing and keeps the numbers.

### RED cells (write first; `tests/session/test_107_too_low_peer_logout.cpp` unless named)

- [X] T101 [US4] `tests/session/test_107_too_low_peer_logout.cpp`. Row D9 (immediate acknowledgement):
  - `TooHighLogout107.ImmediateAck_FromAdminAfterReply`: W plain, then ev, then fA 1, then D; R {1, 1}; Rj 0; End EOF
    with `onLogout` 1.
  - `TooHighLogout107.ImmediateAck_FromAdminRejects_RejectAfterReply_NoReset`: W plain, then Rj 1, R unchanged; fA 1
    (the rejection recorded), End EOF with `onLogout` 1, ev 1.

  The in-flight arm of row D9 (R8) is written in T125, because it needs both T110 and T128.
- [X] T102 [US4] `tests/session/test_107_too_low_peer_logout.cpp`. Row D10 (the mark; U-7):
  - `TooHighLogout107.Mark_FromAdminAtReceipt_BeforeResendRequest`: inside `fromAdmin` the mark is set and no
    ResendRequest is on the wire; fA 1 over the whole exchange; the acknowledgement's W plain and R {1, 1} later. It
    runs two arms, the bound acknowledging when NextNumIn passes S (the mock clock not advanced to T) and the bound
    expiring at T, and asserts which one acknowledged, so a reading the other event satisfies is caught. Rj 0, ev 1 at
    the acknowledgement (never at receipt, C-9.6), End EOF after the acknowledgement with `onLogout` 1.
  - `TooHighLogout107.Mark_SendFromFromAdmin_Refused`: `session_invalid_state_for_send` (B-103-7); then the
    acknowledgement's O5 as the cell above: fA 1, W plain, R {1, 1}, Rj 0, End EOF with `onLogout` 1, ev 1.
  - `TooHighLogout107.Mark_FromAdminRejects_RejectAfterAck_NoReset` (I-3): the bound's plain Logout, then Rj 1 with
    RefSeqNum(45) = S, and R unchanged; fA 1 (at receipt; the rejection recorded), End EOF with `onLogout` 1, ev 1 at
    the acknowledgement.
  - `TooHighLogout107.Mark_FromAdminThrows_AppCallbackThrew_NothingWritten` (direct): End `app_callback_threw`; no
    ResendRequest, no Logout, no bound: W none, fA 1 (the throwing call), Rj 0, ev 0, R unchanged.
  - `TooHighLogout107.Mark_LateParseFailure_Closes_NoBound`, in T025's late-parse file: End the close, mark cleared;
    W none, fA 0, Rj 0, ev 0, R unchanged.
- [X] T103 [US4] `tests/session/test_107_too_low_peer_logout.cpp`. Row D12: `TooHighLogout107.SecondWhilePending_NoSecondFromAdmin`: a second too-high Logout while the
  mark is pending; fA stays 1; W none for the second frame, Rj 0; the first mark's acknowledgement then gives R
  {1, 1}, ev 1 and End EOF with `onLogout` 1. It is [guard: M31] once T111 lands; on the base it is RED on the first receipt's fA.
  Write its name back into plan.md's FR-006 pinning table, row D12 (ruling R12).
- [X] T104 [US4] Re-pins (rows D10, D11e; U-7; R10 confirms the R9 re-pins):
  - In `tests/session/test_103_too_high_logout_state.cpp` (`session_103_tests`), rename
    `TooHighLogoutState103.H_LogoutResentInSequence_OneAckFromAdminOnce` to
    `TooHighLogoutState103.H_LogoutResentInSequence_OneAckFromAdminTwice`. The `fromAdmin` count for 35=5 becomes 2
    (the too-high one at receipt, then the in-sequence one). The one Logout and the claim are unchanged. Its banner
    ("fromAdmin once, for the resent frame") is rewritten.
  - In `tests/session/test_104_reset_on_logout.cpp` (`session_104_tests`),
    `ResetOnLogout104.ClaimsAPendingBound_OneResetByTheArm_OneDelivery` (helper `claims_pending_one_delivery`) goes
    from fA 1 to 2. The helper's comment ("only the in-sequence Logout's arm hands the frame to fromAdmin") is
    rewritten. The one Logout, the claim and the one `reset_to` are unchanged.
  - Every further cell that T020 listed (a mark set and a `fromAdmin` count read) changes by one, RED first.

  Per the O5 pass, each re-pin states row D1's values beside the changed fA (the mark unvetoed): W one Logout (fixpp's
  confirming), Rj 0, ev 1, End EOF with `onLogout` 1, NextNumIn advanced by one; R as row D1 gives it (the reset under
  the knob), asserted only where the cell already reads the store, since a re-pin adds no store reading.
- [X] T105 [US4] `tests/session/test_107_too_low_peer_logout.cpp`. Rows D11a to D11d (the take-over; U-8). Each cell reads R at the claiming ending's
  Disconnected (after `onLogout`), and the mark's fA (1, at receipt). Each also reads fA 1 over the whole exchange
  (none at the claim), Rj 0, ev 0 (a claiming ending emits none, C-9.6), End the claiming ending's Disconnected with
  `onLogout` 1:
  - `TooHighLogout107.ClaimedByLaterEnding_Resets` (D11a): Arm B on a too-low order; W too-low Text, numbered at `inbound_logout_leaf_`'s
    assignment point (ruling R27); R {1, 1}.
  - `TooHighLogout107.ClaimedByGracefulClose_Resets` (D11b): W close's Logout, numbered at `run_logout_phase1`'s assignment
    point before the unanswered wait (ruling R27); R {1, 1} at close's Disconnected.
    *(Ruling R25.)* The unanswered case, with phase 1's deadline ending the wait, so `run_logout_phase1` returns
    `session_logout_timeout` to close's body, the result M51 arm (f) keys on (R25's arm (e), renamed by R27). On T025's `Rol104` rig (as T106d) with
    `with_clock = true` (the session's clock is the Scene's mock); the peer sends no Logout. *(Ruling R26; Gate A loop
    instance 2 round 3, N-2.)* The close grace is sized for the witness below, not taken from `kBoundT`:
    `logout_timeout_ms = 10000` (a cell-local constant, *(proposed)* `kWitnessGraceMs`), with `Opts104::heartbeat`
    left at `rg::kHeartBtInt` (30 s). Why those values hold:
    (a) the pass path never waits on real time, because phase 1 ends on the mock-clock advance; only a failing run waits
    for the grace, so a grace well above the pass path's span on any lane (close's tail after the race included) cannot
    turn a slow lane into a RED;
    (b) the advance must stay below the session's next liveness deadline on the same mock clock, the earlier of the last
    outbound frame + HeartBtInt and the last inbound frame + `test_request_threshold` (by default 1.2 × HeartBtInt,
    `detail::default_test_request_threshold`), read in `run_liveness_loop_body_`; the cell makes no mock-clock advance
    after the mark's receipt other than the one below, so the condition is grace + 1 ms below HeartBtInt, and 10.001 s is
    below 30 s;
    (c) the same knob is the mark's bound T (the bound's deadline is the mark's receipt + `logout_disconnect_timeout_ms`),
    which is harmless because close claims the mark at its commit of `closing`, before the advance.
    A larger grace keeps (b) only while grace + 1 ms stays below HeartBtInt; past that the cell raises
    `Opts104::heartbeat` (the session's HeartBtInt and the peer Logon's 108) with it. The two timers, read in `close()` and `run_logout_phase1`: close's grace is an `asio::steady_timer` on real
    time, armed for `logout_disconnect_timeout_ms` before phase 1 starts and cancelled only by an escalating terminal
    close; phase 1's deadline is `detail::await_deadline` on `effective_clock_` for the same
    `logout_disconnect_timeout_ms`, and it moves only when the cell advances the mock clock. The cell stages on
    LogoutSent first (an advance made before phase 1's sleep is armed is lost: `LogoutExchangeTest.NeverConfirmedForceDisconnect`'s
    #289 barrier), then advances the mock clock by the grace + 1 ms and pumps until close returns, with its own
    real-time budget above the grace (so a run that the grace ends is read on the witness, not on the budget) and not
    `close_returned_within`, whose miss path advances the mock clock by `logon_timeout_ms`. The
    guarantee is a witness the cell asserts, as an expectation separate from R: the real time from `spawn_close` to close's return, read with
    `std::chrono::steady_clock`, is below `logout_disconnect_timeout_ms`. The grace timer is armed after `spawn_close`
    with that real-time length and nothing in the scene cancels it, so it cannot have completed by then, and phase 1's
    arm won. `run_logout_phase1` records no event for its `session_logout_timeout`, so `recent_events()` cannot witness
    it and the real-time bound is the only witness. A run that misses the witness fails the cell and is never read as the
    grace's route: a lane that misses it raises the grace under (b)'s rule and re-runs the cell, and a lane that still misses it
    after one raise goes to the orchestrator. M51 arm (f)'s kill condition is in T122d.
  - `TooHighLogout107.ClaimedByGiveUp_Resets` (D11c): W the give-up's Logout, numbered at the give-up leaf's
    assignment point; R {1, 1}.
  - `TooHighLogout107.BoundClaimRefused_LogoutInFlight_Resets` (D11d): the reset is handed to the Logout in flight,
    numbered at its writer's assignment point; the record is actionable at that point or, when the claim lands after
    it, at the claim (data-model E-13, ruling R27), and the evidence file records which; W that Logout, once; R {1, 1}.
  - `TooHighLogout107.ClaimedByLaterEnding_CloseWaitsForTheOwedReset` (B-104-2): a `close()` during the owed reset
    returns after it, with one reset; W too-low Text, numbered at the leaf's assignment point; R {1, 1} read at `close()`'s return (ruling R17: the peer may
    read EOF first).

  Today none of these resets (104 DQ-12).
- [X] T106 [US4] `tests/session/test_107_too_low_peer_logout.cpp`. Vetoed twins (D11a to D11d; I-3 confirmed by R10). In each, the mark's `fromAdmin` rejected at
  receipt; W the claiming Logout, numbered at its writer's assignment point as in its T105 twin (ruling R27, so the
  `reject` is actionable), then Rj 1 with RefSeqNum(45) = S, and R unchanged; fA 1 (at receipt; the rejection
  recorded), ev 0, End the claiming ending's Disconnected with `onLogout` 1:
  - `TooHighLogout107.ClaimedByLaterEnding_Vetoed_RejectAfterItsLogout_NoReset`;
  - `TooHighLogout107.ClaimedByGracefulClose_Vetoed_RejectAfterItsLogout_NoReset`;
  - `TooHighLogout107.ClaimedByGiveUp_Vetoed_RejectAfterItsLogout_NoReset`;
  - `TooHighLogout107.BoundClaimRefused_Vetoed_RejectAfterTheLogoutInFlight_NoReset`.

  *(Ruling R16, row D11e; Gate A round 1, N-1.)* Two cells for the mark claimed by the peer's resent Logout at
  NextNumIn, the knob on (row D11e records no owed outcome, so ruling R27 does not key it; fixpp's confirming Logout
  is numbered at `inbound_logout_leaf_`'s assignment point), the mark's `fromAdmin` rejecting at receipt. The test Application keys its rejection on
  the mark, never on the call's order: it rejects the delivery made while the too-high mark is pending (the receipt's,
  at the head; the base makes none), and the resent Logout's delivery, made after the in-sequence arm's claim has set
  the mark to none, follows the cell's own choice below. Each reads W fixpp's confirming Logout, fA 2 (the
  receipt, then the resent Logout's own delivery, R10), R unchanged (the claim reads the veto), Rj 1 with RefSeqNum(45)
  = S after the confirming Logout, NextNumIn advanced by one, End EOF with `onLogout` 1, ev 1 (row D1's):
  - `TooHighLogout107.ClaimedByInSequenceLogout_Vetoed_SecondDeliveryAccepts_OneRejectNoReset` *(proposed)*. RED on
    the base on fA, R and Rj (today: fA 1, the reset made, Rj 0).
  - `TooHighLogout107.ClaimedByInSequenceLogout_Vetoed_SecondDeliveryRejects_OneRejectNoReset` *(proposed)*: the resent
    Logout's `fromAdmin` rejects too; still Rj 1, not 2 (at most one Reject per MsgSeqNum). RED on the base on fA.
- [X] T106a [US4] `tests/session/test_107_too_low_peer_logout.cpp`. *(Ruling R19; Gate A round 2, N-1; data-model E-13's
  sub-arm row.)* The receipt sub-arm's claim of a pending mark, the knob on. The test Application keys its rejection on
  the mark, as in T106 (it rejects the delivery made while the too-high mark is pending), never on the call's order.
  Each cell's ev is the sub-arm's own (E-3 step 3), not C-9.6's claiming-ending reading. *(Ruling R27.)* In every cell
  below the sub-arm's Logout (the too-low or the deadline Text) is numbered at `inbound_logout_leaf_`'s assignment
  point, so a vetoed claim's `reject` is actionable when the sub-arm reads it; an unvetoed claim records nothing. Row D5 with a mark (a mark set
  by a too-high Logout, then a too-low Logout before the gap deadline, through Arm B):
  - `TooHighLogout107.ClaimedByTooLowLogout_Resets` *(proposed)*: W too-low Text, fA 2 (the receipt, then the too-low
    Logout's own delivery), R {1, 1}, Rj 0, ev 1, End EOF at once with `onLogout` 1. RED on the base on fA and R.
  - `TooHighLogout107.ClaimedByTooLowLogout_Vetoed_RejectAfterItsLogout_NoReset` *(proposed)*: the mark's `fromAdmin`
    rejects, the too-low Logout's accepts; W too-low Text, then Rj 1 with RefSeqNum(45) = S, R unchanged, fA 2, ev 1,
    End EOF at once with `onLogout` 1. RED on the base on fA and Rj.
  - `TooHighLogout107.ClaimedByTooLowLogout_BothReject_TwoRejectsInOrder_NoReset` *(proposed)*: both reject; W too-low
    Text, then Rj 2, RefSeqNum(45) = S first and M second (data-model E-3 steps 2 and 4), R unchanged, fA 2, ev 1, End
    EOF at once with `onLogout` 1. RED on the base on fA and Rj.

  Row D8b with a mark (the mark set on route (a), so fixpp's ResendRequest is outstanding; a second too-high Logout
  without 43=Y at or past the gap deadline and before the bound's T, the mock clock placing the deadline before T; a rig
  that cannot is recorded with its reason and goes to the orchestrator):
  - `TooHighLogout107.AtTheGapDeadline_ClaimsPendingMark_NoSecondFromAdmin_Resets` *(proposed)*: W deadline Text, fA 1
    (the receipt only), R {1, 1}, Rj 0, ev 1, End EOF at once with `onLogout` 1. RED on the base on fA and R.
  - `TooHighLogout107.AtTheGapDeadline_ClaimsPendingMark_Vetoed_RejectAfterTheDeadlineLogout_NoReset` *(proposed)*: W
    deadline Text, then Rj 1 with RefSeqNum(45) = S, R unchanged, fA 1, ev 1, End EOF at once with `onLogout` 1. RED on
    the base on fA and Rj.

  Row D8a with a mark *(analyze re-run 4, E1)*, on the D8b rig above: the mark set on route (a), the mock clock
  placing the gap deadline before the bound's T, then a too-low Logout without 43=Y at or past the deadline. The frame
  reaches the sub-arm through the deadline caller, not Arm B, and, unlike D8b's frame, it reaches `fromAdmin` (row D12's
  rule binds a too-high frame only). So the caller and the deadline Text tell it apart from row D5's cells, and fA from
  row D8b's:
  - `TooHighLogout107.AtTheGapDeadline_TooLowLogout_ClaimsPendingMark_Vetoed_RejectAfterTheDeadlineLogout_NoReset`
    *(proposed)*: the mark's `fromAdmin` rejects, the too-low Logout's accepts; W deadline Text, then Rj 1 with
    RefSeqNum(45) = S, R unchanged, fA 2, ev 1, End EOF at once with `onLogout` 1. RED on the base on fA and Rj.

  Rows E1, E2-upper and F1 get a cell only if T113a finds that a mark can be pending when their caller reaches the
  sub-arm; otherwise none, by construction (data-model E-13), recorded for the orchestrator.
- [X] T106b [US4] `tests/session/test_107_too_low_peer_logout.cpp` (reading (i)'s pair where T025 places Rol104's cells).
  *(Analyze re-run 4, E2; orchestrator ruling; data-model E-13's D11b row, readings (i) and (ii); Gate A round 3, N-1.)*
  The two escalation readings of a pending mark claimed by `close(graceful)` at the commit of `closing`, the knob on,
  each with an unvetoed and a vetoed mark. The mark is set before `close(graceful)` commits `closing` (the setter
  refuses once closing). A rig that cannot hold its window is recorded with its reason, the reading goes into E-13's
  D11b row as "reading, no cell", and the orchestrator decides. No production seam is added for these cells.
  Reading (i), a terminal `close()` joining while the flush hooks run, on T025's `Rol104` rig: the mark set by a
  too-high Logout (`r.phase()` pending, as `claims_pending_one_delivery` checks), `close(graceful)` held in its flush
  (`factory->hooks.flush_until`, until `log().flushes_begun` is 1, as
  `ResetOnLogout104.LogonReceivedLogoutWhileClosing_ResetOnceByTheArm` holds it), then `close(terminal)`, then the flush
  released. Phase 1 never starts, so no Logout gets a number (ruling R27). Each cell reads W none from either close, Rj 0 (nothing is written, so a vetoed mark's
  Reject is not either: N-3), fA 1 (the receipt), ev 0, End close's own Disconnected with `onLogout` 1, both
  `close()` calls returned:
  - `TooHighLogout107.ClaimedByGracefulClose_EscalatedDuringItsFlush_NothingWritten_NoReset` *(proposed; renamed from
    `…_NothingWritten_Resets` by ruling R27)*: R unchanged at `close(graceful)`'s return (the row is keyed on the mode
    at the commit of `closing`, so the escalated close records the owed outcome, but no Logout got a number, so close's
    body clears it). RED on the base on fA only (today no claim resets: 104 DQ-12); R is guarded by M51 arm (e)
    (T122d).
  - `TooHighLogout107.ClaimedByGracefulClose_EscalatedDuringItsFlush_Vetoed_NothingWritten_NoReset` *(proposed)*: the
    mark's `fromAdmin` rejects (`AdminCountingApp104`'s Logout reject; the receipt is the only delivery); R unchanged.
    RED on the base on fA.

  Reading (ii), the give-up window, on `t106::GiveUpRig` (`tests/session/test_106_support.hpp`) in
  `GiveUp106.ResendHeldPending`'s scene: the peer's ResendRequest has its GapFill write held (`hold_write_of("4")`), so
  the resend walk holds the replay gate and the give-up, decided at G, waits for the gate in `run_liveness_loop_body_`
  before its claim. The store is a `t105::GateStoreFactory`, set as `GiveUp106.EmitHeldInStore_GivesUpAtG_ClosesAtGPlusB`
  sets it, for the R reading. The mark is set by a too-high Logout before the peer's ResendRequest, with
  `GiveUpParams::logout_ms` above the span from the mark's receipt to G, so the mark's bound has not acknowledged by G.
  After the give-up's record at G, `close(graceful)` is called on the session strand and commits `closing`, which claims
  the mark; then the GapFill write is released inside close's real-time grace (`logout_disconnect_timeout_ms`), so the
  give-up's leaf writes the Logout in flight, numbered at its assignment point after the release, which makes close's
  record actionable (ruling R27), and its Disconnected ends close's poll-join. Each cell reads W the
  give-up's Logout once and no Logout of close's, fA 1 (the receipt), ev 0, End the give-up's Disconnected with
  `onLogout` 1, and at most one reset: the give-up's own claim finds the mark `none` and records nothing, and the one
  record, close's, is acted on once by whichever consumer reads the field first (data-model E-13; ruling R26), so there
  is no second Reject. The twin in which the give-up's `toAdmin` throws while close waits is in T106d (ruling R26).
  - `TooHighLogout107.ClaimedByGracefulClose_InTheGiveUpWindow_ResetAfterTheGiveUpsLogout` *(proposed)*: R {1, 1}
    read at `close()`'s return (R17), Rj 0. RED on the base on fA and R.
  - `TooHighLogout107.ClaimedByGracefulClose_InTheGiveUpWindow_Vetoed_RejectAfterTheGiveUpsLogout_NoReset`
    *(proposed)*: Rj 1 with RefSeqNum(45) = S after the give-up's Logout, R unchanged. RED on the base on fA and Rj.

  If this rig cannot keep the mark pending through G, or cannot commit `close(graceful)` while the gate is held,
  reading (ii) is recorded as "reading, no cell" in E-13's D11b row with that reason. The row then names the seam a
  cell would need: a hold between `decide_give_up_` and the claim in `run_liveness_loop_body_`. *(Ruling R27.)* The force-close
  reading, the grace running out before the give-up's leaf reaches its assignment point, has its unvetoed cell below
  (no reset); its vetoed half has no cell, and T156 discloses that it gets no Reject. *(Ruling R28 (3).)* Close's body
  leaves that record to the give-up, whose consumer takes it once its leaf resolves. *(Gate A loop instance 3 round 1,
  N-1.)* A give-up leaf short of its assignment point when the grace ends never assigns: close's root cancellation
  ends its lock wait (T022's column), so ruling R28 (2)'s departure applies. A late assignment is reachable only on a
  pump-frame writer, row D11a (the late-assignment cell below).

  *(Ruling R27.)* Two cells on this rig and scene for exits before the assignment point, the mark unvetoed. Each reads
  W no Logout of close's and none of the give-up's, R unchanged at `close()`'s return (a Logout that never got its
  number resets nothing), Rj 0, fA 1 (the receipt), ev 0, End close's own Disconnected with `onLogout` 1. Each is RED
  on the base on fA only (today no claim resets: 104 DQ-12), so R is guarded by M51 arm (e) (T122d); under ruling R25
  each would have read R {1, 1}. The GapFill write is held past close's grace; close's force-close then ends the held
  write, as in `GiveUp106.ResendHeldPending`, so the hold is the scene's intent and not the write's state at
  `close()`'s return. Each cell's window is derived from its close grace, `logout_disconnect_timeout_ms`, which is also the mark's bound T on the mock clock:
  - in the first cell no mock-clock advance is made after the mark's receipt, so the bound cannot fire and the grace can
    be a small real-time value, as `ReplayGate588.R588d_AnswerLongerThanTheGrace_NoLogoutAndTheCloseEnds` derives its
    own;
  - in the second the scene advances the mock clock to G, and reading (ii) needs the bound not to have acknowledged by
    then, so the grace is bounded below by the span from the mark's receipt to G (T106b's `logout_ms` rule above); the
    cell waits that grace in real time, and its real-time budget is derived from that value, not from R588d's.
  - `TooHighLogout107.ClaimedByGracefulClose_HeldAtTheReplayGate_GraceRunsOut_NoReset` *(proposed)*: `close(graceful)`
    committed before G with no mock-clock advance after the mark's receipt, so neither G nor the mark's bound is
    reached, no give-up is decided and the owner is free: close enters phase 1, which waits for the replay gate the
    resend walk holds. The grace runs out and phase 1 leaves by the replay gate's refusal, before its owner test,
    `toAdmin` and its assignment point, so its Logout never got its number.
  - `TooHighLogout107.ClaimedByGracefulClose_InTheGiveUpWindow_GraceRunsOut_NoReset` *(proposed)*: reading (ii)'s
    scene, with the GapFill held past close's grace. The give-up's leaf has not reached its assignment point when
    close's body reads the field, so *(ruling R28 (3))* close leaves the record to its unresolved writer. *(Gate A loop
    instance 3 round 1, N-2.)* Close's root cancellation, emitted after its force-close and its Disconnected, ends the
    give-up's `replay_gate_.wait_for_wake()` and stays pending. The give-up then leaves its write half before its
    leaf by one of two exits: by the early `co_return` while the walk still holds the gate, or, once the walk has
    released it, by an `operation_aborted` throw at its next `co_await` into the body's `catch`. Which exit it
    takes depends on whether the walk's held write, which the force-close ends, completes before the give-up resumes,
    so the cell asserts neither. On both exits no Logout gets its number, and the give-up's consumer, which T022 places
    on both, clears the record unacted.
  Their vetoed twins get no cell: close's force-close closes the transport before its body runs, so a Reject written in
  error cannot reach the wire and Rj 0 holds with and without the defect; the evidence file names them as uncelled,
  with that reason. A rig that cannot hold either window records that cell as a reading, with the reason, as above.
  *(Ruling R28 (3); Gate A loop instance 3 round 1, N-1.)* **The late-assignment cell.** It cannot be scened on the
  give-up's writer. That leaf waits for `SeqnumManager`'s lock inside the liveness coroutine, so close's root
  cancellation ends the wait and the leaf takes its failed-assign return (T022's column). That case is recorded as a
  reading, no cell, with that reason, under ruling R28 (2)'s force-close departure (T156).
  The cell is scened on row D11a instead. Its writer is `send_ending_logout_`'s leaf, which runs in the inbound frame,
  and the emit does not reach that frame.
  - **Rig.** `t106::GiveUpRig`, the mark unvetoed. No mock-clock advance is made after the mark's receipt, so none of
    these can expire: G, the mark's bound, the R-2 ending's bound, and 104's reset wait (`logon_timeout_ms`).
    `GiveUpParams::logout_ms` is the real-time close grace.
  - **Caller.** A D11a caller that writes a Reject before its Logout (research row D11a), so that existing seams can
    place the holder: Arm D (a PossDup frame whose OrigSendingTime(122) is later than its SendingTime(52)), or the
    SendingTime Reject's Logout.
  - **Placement.**
    1. `hold_write_of("3")` before the frame is fed. The Reject's write is then held after its `toAdmin` and its
       assignment, so the manager's lock is free.
    2. While that write is held, take the holder: `ManagerHold` and `take_manager_lock` in
       `tests/session/test_106_seams.cpp`, on `seqnum_manager_test_access::mutex`, with no production seam. Both are
       file-local there, so T025's lift-or-place applies.
    3. Release the write with the rig's `release()`. The frame's Reject completes, `send_ending_logout_` claims the
       mark, and its leaf sets the owner, calls `toAdmin` and parks in `assign_outbound` on the holder. Nothing
       suspends between the Reject's return and that wait; T022 confirms this at the head.
  - **Placements ruled out.** A holder taken from a `toAdmin` hook is only spawned, so the leaf's `async_lock` fast
    path takes the lock first, and `async_mutex` has no synchronous `try_lock`. A holder taken before the frame
    blocks the frame at an earlier use of the same lock, before the claim.
  - **Scene.**
    - `close(graceful)` is committed on the session strand. Its claim finds the mark `none`, and it takes the
      poll-join on the leaf's `logout_in_flight_`.
    - The grace runs out with the holder still held. Close's body finds the record's writer unresolved and leaves the
      record.
    - Close records its own Disconnected, closes the transport, emits and joins. It then waits in 104's reset wait,
      since the frame's receipt is `pending` (data-model E-2).
    - Fatal setup witness before the release: `seqnum_manager_test_access::frozen` false,
      `session_test_access::logout_seen` `pending`, and `close()` not returned.
    - The cell then releases the holder. The leaf assigns, and the record becomes actionable. The leaf's Logout is not
      transmitted, since the transport is closed. `send_ending_logout_`'s tail makes the reset, which ends 104's
      wait.
    - The cell pumps with `pump_until`, with a budget derived from the grace, and not with `drain()`, since close's
      wait polls by post. Under a mutant that leaves `close()` waiting, the bounded pump fails the cell.
  - `TooHighLogout107.ClaimedByLaterEnding_CloseGraceEndsTheWait_AssignedLater_Resets` *(proposed)*. Observables:
    - W none: no Logout on the wire, neither close's nor the ending's, which was numbered after the grace.
    - R {1, 1} at `close()`'s return (R17).
    - Rj 1: the frame's own Reject, RefSeqNum(45) the frame's MsgSeqNum. No veto Reject.
    - fA 1 (the receipt), ev 0.
    - End: close's own Disconnected, with `onLogout` 1.

    It is RED on the base on fA and R (today no claim resets: 104 DQ-12). Had close's body cleared the record, as
    ruling R27's text allowed, R would read unchanged. R is guarded by M51 arm (g) (T122d).
  - **Vetoed twin.** It is ruling R28 (3)'s reading, with no cell. The veto's Reject is not written, because no
    transport is left, and one written in error could not reach the wire either. So the observables are the same with
    and without the defect.
  - *(Ruling R36 (3); cell names by ruling R37 (4).)* Close's leave rule on its two wider paths, on the same D11a scene
    on `Rol104` (the Reject's store held, then the holder, then the release), `close(graceful)` escalated by
    `close(terminal)`: during its flush, where phase 1 and its poll-join never start,
    `TooHighLogout107.ClaimedByLaterEnding_CloseEscalatedDuringItsFlush_WriterUnnumbered_AssignedLater_Resets`; inside
    its poll-join, which the escalation's grace wake ends,
    `TooHighLogout107.ClaimedByLaterEnding_CloseEscalatedInItsPollJoin_WriterUnnumbered_AssignedLater_Resets`. Each
    reads R {1, 1} at `close()`'s return, Rj 1 (the frame's own, before the Logout), fA 1, ev 0, End close's own
    Disconnected with `onLogout` 1, and W plain (`Rol104`'s transport is its config-time sink, which `close()` does not
    close). RED on the base on fA, then the fatal setup witness. R is guarded by M51 arm (g) (T122d) and M35 (T123).
  - **Fallback.** The rig may fail to hold the leaf there: the witness fails, another `assign_outbound` waits on the
    holder first, the leaf's wait ends before the release, or close's freeze or the manager's drain comes first. The
    cell is then recorded as a reading with that reason, and M51 arm (g) is recorded as uncelled on both writers, with
    both reasons: the root cancellation for the give-up, and the reason found for D11a. The seam arm (g) would then
    need is a test hold of `send_ending_logout_`'s leaf, between its `toAdmin` and its assignment point, released
    inside close's 104 wait. On the give-up's writer no hold rescues the cell, because the macro's pre-check refuses
    the leaf's acquisition after the emit.
  Two neighbours are readings, no cell. The replay gate's refusal by its wake (the walk ends the session, and phase 1
  finds the state no longer Active, as `ReplayGate588.R588d_GracefulCloseBehindAFailingAnswer_NoLogoutTheCloseEndsAtTheWake`
  reaches it on 103's `HeldWalk` rig) needs a pending mark on that rig, which the implementer checks here: it is a
  scene order on an existing rig, so if the mark can be set there, R24 (1)'s standard asks for the cell. Phase 1's
  build failure needs a seam: its Logout carries no Text, and the session's Logon, built in a buffer of the same size
  with the same header and more fields, fit (re-derive both buffers and both frames at write time); the seam would be a
  builder-failure hook for the Logout, recorded with that reason.
  *(Ruling R30 (1).)* **Phase 1's owner-test return after `closing`.** T022 found it reachable on reading: a resend
  walk holds the replay gate; `close(graceful)` commits `closing`, claims the pending mark (D11b) and enters phase 1,
  which waits on the gate; the walk ends, and the peer's Logout, framed in the same read as its ResendRequest, reaches
  `inbound_logout_leaf_` before phase 1 resumes, takes the owner and suspends in its `assign_outbound` or store call;
  phase 1 then returns at its owner test with that writer unresolved. Close's body poll-joins that writer before it
  consumes the record (ruling R28 (3); T112).
  - **Rig.** 103's `HeldWalk` (the walk's held write) or 104's held store (`Rol104`'s `hold_next_store`), chosen at
    write time; the mark set by a too-high Logout before the peer's ResendRequest, unvetoed, and its vetoed twin if the
    rig keeps the mark pending through the scene.
  - `TooHighLogout107.ClaimedByGracefulClose_PeerLogoutTakesTheOwnerInTheGateWait_PollJoined` *(proposed)*: the
    observables follow data-model E-13's keying (the record keyed to that leaf's Logout, actionable at its assignment
    point) and are derived at write time from the rig's scene; the cell pins that close's body consumes the record
    only after that writer resolved. R is guarded by M51 arm (g) (T122d).
  - *(Ruling R37 (3).)* Its vetoed twin, the mark's `fromAdmin` rejecting at receipt and the peer's Logout's own
    accepting: `TooHighLogout107.ClaimedByGracefulClose_PeerLogoutTakesTheOwnerInTheGateWait_Vetoed_PollJoined_NoReject`.
    Rj 0: close's body runs after the session read Disconnected, its transport closed, so the veto's Reject is lost
    (ruling R28 (3); T156). R {1, 1}, row D1's own reset; fA 2; the types written `2;4;5;`. RED on the base on fA, then
    the fatal setup witness.
  - **Fallback.** A rig that cannot hold the interleaving records the cell as a reading, with the reason, and M51 arm
    (g) is recorded as uncelled on this route, with that reason.
  Under M21 at `close(graceful)`'s site each unvetoed cell that reads R {1, 1} goes RED (T115); under M34 at that site each vetoed cell whose claiming Logout gets its number (reading (ii)'s; reading (i)'s vetoed cell numbers no Logout, so under ruling R27 the veto cannot change its outcome and M34 cannot kill it; accepted by ruling R28 (5))
  goes RED (T122).
- [X] T106c [US4] `tests/session/test_107_too_low_peer_logout.cpp`. *(Ruling R23 (1); Gate A loop instance 2 round 1,
  N-1; data-model E-13's keying, ruling R27.)* A claiming ending whose Logout's `toAdmin` throws, the knob on, the mark
  unvetoed. The test Application throws from `toAdmin` for an outbound 35=5 only, so route (a)'s ResendRequest and the
  TestRequest pass. `inbound_logout_leaf_` calls `toAdmin` before `assign_outbound` and `store_then_emit`, so the
  thrown Logout is neither numbered nor stored: it never reaches the leaf's assignment point, and the record never
  becomes actionable (ruling R27). Each cell reads W none from the ending, R unchanged, Rj 0, fA 1 (the
  receipt), ev 0 (C-9.6), End the leaf's own Disconnected with `onLogout` 1. Each is RED on the base on fA only (today:
  no receipt delivery); R is the same on the base and at the head, so the R reading is guarded by M51 alone (T122d).
  - `TooHighLogout107.ClaimedByLaterEnding_ToAdminThrows_NoReset_CloseAfterNoReset` *(proposed)*: row D11a, the mark
    claimed by `send_ending_logout_` (Arm B on a too-low order, as `ClaimedByLaterEnding_Resets`); the leaf's
    `app_callback_threw` is returned at once, before the consumer, and the record is left not actionable. Then
    `close(graceful)`: its claim finds the mark
    `none` and phase 1 does not start (the state is Disconnected), so its body is the next consumer that could read a
    leaked flag. R unchanged at the ending and at `close()`'s return; `close()` writes nothing and adds no `onLogout`.
    The cell runs on a rig that feeds `on_inbound_frame` directly and sees the frame's `app_callback_threw` (the
    direct rig's End): the Engine's read pump answers an error result with `close(terminal)` (`frame_ends`, then
    `stop_pump`), which commits `closing`, so a later `close(graceful)` joins and never reaches its body.
  - `TooHighLogout107.ClaimedByGiveUp_ToAdminThrows_NoReset_CloseAfterNoReset` *(proposed)*: row D11c, on
    `ClaimedByGiveUp_Resets`'s rig; the give-up claims the mark in `run_liveness_loop_body_` and its leaf's `toAdmin`
    throws, so the leaf records Disconnected and returns `app_callback_threw`. The give-up's own tail is the consumer
    and finds the record not actionable, so R is read after the liveness loop's exit and again at the return of a following `close(graceful)`; both read R
    unchanged. A rig on which a read pump has closed the session by then reads R at that `close(terminal)`'s return
    instead, recorded with that reason.

  *(Ruling R24 (1).)* `close(graceful)`'s own phase-1 `toAdmin` throw and failed assign are pinned by T106d, and so is
  the vetoed twin of the D11c cell above (ruling R25). A failed
  assign at `send_ending_logout_`'s and the give-up's sites has no cell; those exits are bound by the rule (T112) and by
  T022's owed-reset table, and the evidence file names them as uncelled.

  *(Ruling R27.)* The leaf's build failure: `inbound_logout_leaf_` returns success with no `toAdmin` and no assignment
  when the Logout does not fit its buffer, so `send_ending_logout_` reaches its consumer with a record that is not
  actionable:
  - `TooHighLogout107.ClaimedByLaterEnding_LogoutDoesNotFit_NoReset` *(proposed)*: row D11a on
    `ClaimedByLaterEnding_Resets`'s rig, only if a CompID length lets the session's Logon and every other frame of the
    scene fit while the too-low Logout, with its Text, does not (measured at write time with `build_logon` and
    `build_logout` on the rig's config); W none from the ending, R unchanged at the ending and at a following
    `close(graceful)`'s return, Rj 0, fA 1, ev 0, End the ending's Disconnected with `onLogout` 1. RED on the base on fA
    only; R is guarded by M51 arm (e) at `send_ending_logout_`'s tail (T122d). If no length does, the exit is a reading,
    with the seam it would need (a builder-failure hook for the leaf's Logout).
- [X] T106d [US4] `tests/session/test_107_too_low_peer_logout.cpp`. *(Rulings R24, R25 and R26; data-model E-13's keying, ruling R27.)* The
  knob on. Each cell is RED on the base on fA only (today: no receipt delivery); R and Rj are the same on the base and
  at the head, so those readings are guarded by M51 alone (T122d).
  *(R24 (1).)* Row D11b with phase 1's Logout failing in its writer, on T025's `Rol104` rig (as T106b's reading (i)),
  whose `spawn_close(close_mode::graceful)` starts the close, with `AdminCountingApp104`; the mark unvetoed. `run_logout_phase1` calls `toAdmin` before `assign_outbound`
  and `store_then_emit` and records Disconnected on either error, so the Logout is neither written nor stored: neither reaches phase 1's
  assignment point (ruling R27; the failed assign is that point's own failure). Each
  cell reads W none from close, R unchanged at `close()`'s return, Rj 0, fA 1 (the receipt), ev 0 (C-9.6), End phase
  1's Disconnected with `onLogout` 1:
  - `TooHighLogout107.ClaimedByGracefulClose_ToAdminThrows_NoReset` *(proposed)*: `AdminCountingApp104`'s
    `throw_on_logout_to_admin`, set after the mark's receipt and before `close(graceful)`.
  - `TooHighLogout107.ClaimedByGracefulClose_AssignFails_NoReset` *(proposed)*: the seam of 104's `reply_ending`
    AssignFailure arm, `seqnum_manager_test_access::set_counters` with the current NextNumIn and `seqnum_max`, called
    after the mark's receipt (its ResendRequest written) and before `close(graceful)`; R unchanged reads {NextNumIn,
    `seqnum_max`}. close's `toAdmin` runs for the Logout before the assign fails.

  *(R24 (2).)* The vetoed twin of T106c's D11a cell, on its rig and scene, the mark's `fromAdmin` rejecting at
  receipt (keyed on the mark, as in T106):
  - `TooHighLogout107.ClaimedByLaterEnding_Vetoed_ToAdminThrows_NoReject_NoReset` *(proposed)*: W none from the
    ending, Rj 0 (no Reject follows a Logout that never got its number: the leaf's `toAdmin` throw is before its
    assignment point; I-3, ruling R27), R unchanged, fA 1 (the receipt, its rejection recorded), ev 0, End the leaf's
    own Disconnected with `onLogout` 1 and the frame's `app_callback_threw`. Then
    `close(graceful)`, as in T106c's cell: it writes nothing and adds no `onLogout`; Rj 0 and R unchanged at
    `close()`'s return.

  *(Ruling R25; R24 (2)'s vetoed twins at D11b and D11c.)* Each reads W none from the claiming ending, Rj 0 (no Reject
  follows a Logout that never got its number; I-3), R unchanged, fA 1 (the receipt, its rejection recorded), ev 0, End
  the writer's own Disconnected with `onLogout` 1. Each is RED on the base on fA only; Rj is guarded by M51 arm (d) (T122d), and
  R unchanged holds by the veto, as in T106.
  - `TooHighLogout107.ClaimedByGracefulClose_Vetoed_ToAdminThrows_NoReject_NoReset` *(proposed)*: row D11b, on
    `ClaimedByGracefulClose_ToAdminThrows_NoReset`'s rig and scene, with `AdminCountingApp104::logout_from_admin =
    on_logout_from_admin::reject` (the mark's receipt is the scene's only inbound Logout, so its only rejection). Rj 0 and
    R unchanged at `close()`'s return. `throw_on_logout_to_admin` throws for an outbound 35=5 only, so a Reject's
    `toAdmin` does not throw, and an implementation that wrote the veto's Reject after phase 1's throw is read as Rj 1.
  - `TooHighLogout107.ClaimedByGiveUp_Vetoed_ToAdminThrows_NoReject_NoReset_CloseAfterNoReset` *(proposed)*: row D11c,
    on the rig and scene of T106c's `ClaimedByGiveUp_ToAdminThrows_NoReset_CloseAfterNoReset`, its `toAdmin` throwing
    for an outbound 35=5 only, and the mark's `fromAdmin` rejecting at receipt (`t105::DirectApp::refuse_admin_type`
    set to "5"; `t106::GiveUpRig`'s application is a `DirectApp`). Rj 0 and R unchanged after the liveness loop's exit
    and again at the following `close(graceful)`'s return.

  *(Ruling R26; Gate A loop instance 2 round 3, N-1.)* Row D11b's reading (ii) with the give-up's Logout failing in its
  writer while close waits, the mark vetoed, on T106b's reading-(ii) rig and scene (`t106::GiveUpRig` in
  `GiveUp106.ResendHeldPending`'s scene, the GapFill write held, `close(graceful)` committed after the give-up's record
  at G, the GapFill released inside close's grace). The mark's `fromAdmin` rejects at receipt
  (`t105::DirectApp::refuse_admin_type` set to "5"; the receipt is the scene's only inbound Logout), and
  `DirectApp::to_admin_hook` throws for an outbound 35=5 only, so the mark's ResendRequest, the TestRequest, the GapFill
  and a Reject pass through `toAdmin`. Close takes the poll-join; the give-up's leaf throws in `toAdmin`, before its
  assignment point, and records Disconnected, so the record never becomes actionable (data-model E-13, ruling R27) and
  neither close's body nor the give-up's tail writes the Reject:
  - `TooHighLogout107.ClaimedByGracefulClose_InTheGiveUpWindow_Vetoed_GiveUpToAdminThrows_NoReject_NoReset`
    *(proposed)*: W no Logout from either writer, Rj 0 and R unchanged at `close()`'s return, fA 1 (the receipt, its
    rejection recorded), ev 0, End the give-up leaf's Disconnected with `onLogout` 1. RED on the base on fA only; Rj is
    guarded by M51 arm (d) at close's waiting route (T122d), and R unchanged holds by the veto. T106b's fallback
    applies: a rig that cannot hold reading (ii)'s window records this cell as a reading, with T106b's reason and seam.

  The failed-assign exits get no vetoed twin: the veto's Reject would take its number from the same `assign_outbound`,
  which refuses again at `seqnum_max`, so a Reject written in error never reaches the wire and Rj 0 holds with and
  without the defect. The evidence file names them as uncelled, with that reason.

  *(Ruling R25; the R28 follow-up pass.)* Row D11d's exits before the assignment point, on the give-up's Logout in
  flight. A test seam holds `SeqnumManager`'s lock: `seqnum_manager_test_access::mutex`, as `ManagerHold` and
  `take_manager_lock` use it on `t106::GiveUpRig` in `tests/session/test_106_seams.cpp` (`MutexHold104` in
  `tests/session/test_104_unasked_reset_ack.cpp` is the same holder). Both are file-local, so the cell copies the holder
  or moves it to `tests/support`; neither is a production seam. The window is
  `EmitNumber106.GiveUpWhileNumbered_WritesTheLogout`'s: the loop's TestRequest waits for its number at the held lock,
  the connection bound decides the give-up at G (`decide_give_up_` takes the owner), and the give-up's own claim, in its
  write half, has not run. The mark's bound wakes at T (the mark's receipt + `logout_disconnect_timeout_ms`), finds the
  owner held and refuses its claim: the hand-off. `logout_ms` is set so that T falls after G; the R-1 write bound's
  deadline (G + the same knob) is then after T, so nothing cuts the leaf before the release. Scene: the knob on, Active,
  a too-high peer Logout sets the mark (its ResendRequest written before the hold), the cell takes the lock, advances to
  the TestRequest's instant, to G and to T, then releases the hold. Setup witnesses, each fatal, because a cut leaf or a
  bound that fires after the release also reads no reset: before the release, the mark `none`, the session Active, the
  give-up decided and no 35=5 written since the hold; after it, `toAdmin` called for an outbound 35=5. Each cell reads
  W no Logout, Rj 0, R unchanged after the liveness loop's exit and again at a following `close(graceful)`'s return,
  fA 1 (the receipt), ev 0, End the give-up leaf's Disconnected with `onLogout` 1. RED on the base on fA only; R and Rj
  are guarded by M51 alone (T122d):
  - `TooHighLogout107.BoundClaimRefused_GiveUpInFlight_ToAdminThrows_NoReset` *(proposed)*: `DirectApp::to_admin_hook`
    throws for an outbound 35=5 only.
  - `TooHighLogout107.BoundClaimRefused_GiveUpInFlight_AssignFails_NoReset` *(proposed)*:
    `seqnum_manager_test_access::set_counters` with the current NextNumIn and `seqnum_max` while the lock is held. The
    TestRequest's assign fails first, the loop still takes the give-up's write half, and the leaf's assign fails; R
    unchanged reads {NextNumIn, `seqnum_max`}.
  - `TooHighLogout107.BoundClaimRefused_GiveUpInFlight_Vetoed_ToAdminThrows_NoReject_NoReset` *(proposed)*: the first
    cell with the mark's `fromAdmin` rejecting at receipt (`t105::DirectApp::refuse_admin_type` set to "5"); fA 1 with
    its rejection recorded, Rj 0 (no Reject follows a Logout that never got its number; I-3).

  The failed assign gets no vetoed twin here either, for the reason above. In `inbound_logout_leaf_` and
  `run_logout_phase1` nothing suspends between the owner's set (`logout_in_flight_ = true`) and `toAdmin`, so the throw
  cannot follow a hand-off there; the failed assign can, through the same holder, only where that writer reaches its
  assign with the mark still pending. T022 checks whether any caller of either writer does: one that does gets the
  failed-assign cell's twin on that writer's rig, and otherwise that exit is recorded as uncelled with that reason.
  *(Ruling R27.)* A refused claim that lands after the Logout in flight reached its assignment point is actionable at
  once; that is the case T105's `BoundClaimRefused_LogoutInFlight_Resets` reads. The implementer checks this reading at
  the head. A writer found with another suspension before its assignment point goes to the orchestrator, and so does a
  setup witness above that fails at the head (the cells then become a reading, with the failing witness as the reason).
- [X] T107 [US4] `tests/session/test_107_too_low_peer_logout.cpp` and the named files. Row D11f and U-13 (outside the class):
  - [guard] `TooHighLogout107.TerminalCloseWhilePending_NoOwedResetLater` *(ruling R22 (2): no longer M33's cell, since a
    terminal close ends the `Session`; kept because it pins the numbers reading, R kept on both connections)*:
    `close(terminal)` while pending, then
    connection 2 on a new `Session` built from the same `SessionConfig`, whose `store_factory` is a
    `t105::GateStoreFactory` over one `gate_store_state`, so the second store keeps the counters
    (`tests/session/test_105_support.hpp`; the precedent is `LogonCloseDuringSuspension.Q23_*`'s second `Session` over
    the first's FileStore directory). The same `Session` cannot carry it: `install_reconnected_transport` refuses while
    `closing_or_stopped_()`, and 104's `HookedStoreFactory` makes a fresh store at every `make()`;
    R kept on both connections (104 RR-2; Risk R10); fA 1 (at receipt, and none at the end: Gate A round 1, F-8), W
    none, Rj 0, ev 0, End the terminal close with `onLogout` 1.
  - [guard] `TooHighLogout107.SilentEndingWhilePending_NoOwedResetLater` *(proposed; R10, U-13)*: a CompID-mismatch frame
    while pending, then a reconnect; R kept, no owed reset; fA 1 (at receipt, and none at the end: Gate A round 1,
    F-8), W none, Rj 0, ev 0, End the silent ending with `onLogout` 1. *(Ruling R23 (3).)* Its mark is pending and
    never claimed, so the scene sets no owed flag: the cell pins "numbers kept" and is not M42's killing cell (T124).
  - [control] `ResetOnLogout104.TooHighLogout_ClaimedByClose_NoReset` and
    `TooHighLogoutEngine103.G_PeerEofWhilePending_NoLogout` keep R. A `fromAdmin` count that T020 finds in either
    becomes 1 (U-7), RED first.
  - [control] `TooHighLogoutState103.J_WrongCompIdWhilePending_CounterZeroWithNoClockMove` is unchanged (U-13; it
    asserts no store reading and no `fromAdmin` count).

  Write the names of these cells and controls back into plan.md's FR-006 pinning table, rows D11f and U-13 (ruling
  R12).
- [X] T107a [US4] `tests/session/test_107_too_low_peer_logout.cpp`. *(Ruling R20; Gate A round 3, root cause 1;
  data-model E-13's `not read` rows.)* The two claim sites that read no veto, and a silent ending followed by an
  in-place reconnect for T112's stale veto, each driven with an unvetoed and a vetoed mark, `reset_on_logout` on and
  `reset_on_disconnect` off (so no teardown reset enters the reading). The test Application keys its rejection on the
  mark, as in T106 (it rejects the delivery made while the too-high mark is pending). Both cells of a pair read the
  same values for the ending: W none from it (no Logout, no Reject), Rj 0, R kept, fA 1 (the receipt), ev 0, End that
  ending with `onLogout` 1. Each pair is RED on the base on fA (today: no receipt delivery).
  - `TooHighLogout107.TerminalCloseWhilePending_Unvetoed_NothingWritten_ThenInSequenceLogoutResets` *(proposed)* and
    `TooHighLogout107.TerminalCloseWhilePending_Vetoed_NothingWritten_ThenInSequenceLogoutResets` *(proposed)*:
    `close(terminal)` while the mark is pending, then T107's connection 2: a new `Session` over the same
    `t105::GateStoreFactory` state (T107's terminal cell). Connection 2 ends with a row D1 in-sequence
    Logout under the knob, whose `fromAdmin` accepts, and reads W fixpp's confirming Logout, R reset {1, 1}, Rj 0, fA 1
    on connection 2, ev 1, End EOF with `onLogout` 1. After a close the same `Session` cannot carry connection 2
    (`install_reconnected_transport` refuses while `closing_or_stopped_()`), so this leg pins the numbers and row D1's
    reading; the stale veto is caught by the silent-ending pair below.
  - `TooHighLogout107.EngineStopWhilePending_Unvetoed_NothingWritten` *(proposed)* and
    `TooHighLogout107.EngineStopWhilePending_Vetoed_NothingWritten` *(proposed)*: `Engine::stop()` while the mark is
    pending, on the Engine rig of `TooHighLogoutEngine103.G_PeerEofWhilePending_NoLogout`, with no reconnect. A rig
    that cannot drive `Engine::stop()` with a mark pending is recorded with its reason and goes to the orchestrator.
  - `TooHighLogout107.SilentEndingWhilePending_Unvetoed_ReconnectInPlace_InSequenceLogoutResets` *(proposed)* and
    `TooHighLogout107.SilentEndingWhilePending_Vetoed_ReconnectInPlace_InSequenceLogoutResets` *(proposed)*: the
    stale-veto pair (T112), on the in-place reconnect rig of
    `ResendStateReconnect103.ArmD_MarkClearedAcrossAReconnectThroughDisconnected` (a CompID-mismatch frame while the
    mark is pending, then `Session::drive_reconnect()` on the same `Session`, whose install clears only the mark's
    phase). Connection 1 reads as the pairs above; connection 2 ends with a row D1 in-sequence Logout under the knob and
    reads as the terminal pair's connection 2. A veto left over from connection 1's mark would read R kept and Rj 1 with
    RefSeqNum(45) = connection 1's S there.

  Each vetoed cell goes RED under M50 (T122c); its unvetoed twin stays GREEN there, and one that goes RED is a rig
  defect, reported. *(Ruling R23 (2), superseding R22 (2):)* the silent-ending pair is not M33's cell, since its connection 1 sets no owed
  flag (T121). Write the six names back into plan.md's FR-006 pinning table, rows D11f and U-13 (ruling R12).
- [X] T108 [US4] [control] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Re-read by T020 for a `fromAdmin` count, otherwise unmodified:
  `TooHighLogout103.*`, `ResetOnLogout104.TooHighLogout_ResetAtAcknowledgement`, `Crossing103.*` and
  `TooLowLogoutMark103.B7_*`. A count found is re-pinned here, RED first.
- [X] T108a [US4] [control] `tests/session/test_107_too_low_peer_logout.cpp` (row D13; outside the class; FR-006):
  `TooHighLogout107.LogoutWhileTheBoundAcks_Drained_NoSecondFromAdmin` *(proposed)*. The setup of
  `TooHighLogoutState103.Acking_InSequenceFrameDrained_NextNumInUnchanged` (the bound's acknowledgement held in its
  store), which drains a Heartbeat, with a Logout at NextNumIn in its place: the frame is drained; NextNumIn unchanged;
  the `fromAdmin` count unchanged across the drained frame; fixpp writes one Logout; R only as the bound's
  acknowledgement makes it. GREEN on the base.
- [X] T109 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Commit the cells (`C5`). Read T101 to T108a on `$B` (with `session_103_tests` and
  `session_104_tests` overlaid) and record.

### Implementation

- [X] T110 [US4] `src/session/session.cpp`: `on_inbound_active_too_high_logout_` is handed the frame and its route
  (from both callers, route (a) and route (b)).
  - The immediate acknowledgement hands the frame to `acknowledge_peer_logout_`, which calls `fromAdmin` after the
    reply and the event, before Disconnected (R1).
  - A reject writes a Reject after the reply, or none when fixpp's own Logout was the one in flight (R8; T128's
    predicate). A throw gives `app_callback_threw` and no reset.
  - The bound calls `acknowledge_peer_logout_` with no frame and never calls `fromAdmin`.

  The comments at `on_inbound_active_too_high_logout_` (declaration and mark branch) and `acknowledge_peer_logout_`
  name "107 (B126, fixpp#719), ruling R7", and state the frame each caller hands over.
- [X] T111 [US4] `src/session/session.cpp`: the mark-setting branch only (phase `none`), in research decision D11's order:
  1. Set the mark.
  2. Call `fromAdmin` through `parse_and_dispatch_`.
  3. Spawn the bound.
  4. Back in the caller, the ResendRequest on route (a) only.

  The endings:
  - a reject sets the mark's veto, and the route goes on;
  - a throw clears the mark before any spawn, records Disconnected and returns `app_callback_threw`, with nothing
    written;
  - a late parse failure clears the mark and closes.

  At the bound's acknowledgement, a veto means no reset, and R2's Reject (RefSeqNum(45) = S) after the acknowledging
  Logout (I-3).
- [X] T112 [US4] `include/fixpp/session/session.hpp`, `src/session/session.cpp`: the owed claim reset (U-8;
  data-model E-13; research decision D11). This is the `Session` layout change: the mark's veto, and one session-strand
  owed-reset flag, *(ruling R26)* one field, `none`, `reset` or `reject` (data-model E-13).
  - `claim_peer_logout_none_` reports whether it moved a pending mark to `none`, and the mark's veto only when it did
    (a claim that moved no mark reports no veto). *(Ruling R20; Gate A round 3, root cause 1 item 5.)* The reason: the
    mark setter in `on_inbound_active_too_high_logout_` assigns the whole struct
    (`peer_logout_ = peer_logout_mark{.seq …, .phase = pending}`), so the veto is cleared only when the next mark is
    set; a claim that moves the phase to `none` leaves it, and so does the in-place reinstall
    (`install_reconnected_transport` writes only the mark's phase). After a silent ending the same `Session` can
    reconnect in place (`ResendStateReconnect103.ArmD_*`'s route), so a vetoed mark ended there leaves its veto set on
    connection 2, and that connection's
    first claim with no mark (row D11e's, on its in-sequence Logout) would read it: no reset, and a Reject with
    RefSeqNum(45) = the old S, which breaks row D1. (After `close(terminal)` or `Engine::stop()` the install refuses,
    `closing_or_stopped_()`, so those endings carry no veto to a later connection.) The setter keeps the whole-struct
    assignment. Pinned by T107a's silent-ending pair and M50's arm (b) (T122c).
  - The acknowledging claims set the field, *(ruling R27)* not yet actionable: `reset` when the mark is unvetoed under the knob, *(ruling R26)* `reject`
    when it is vetoed, and only after moving a pending mark. The vetoed claim's Reject (R2's) is written after its
    Logout by the consumer that reads `reject`. They are: `send_ending_logout_` (D11a), `close(graceful)` (D11b), the liveness give-up (D11c), and the
    bound's refused claim, which hands the flag to the Logout in flight (D11d).
  - Every consumer in T022's owed-reset table, after its own Disconnected, *(ruling R26)* reads the field and sets it to
    `none` with no suspension between, then, *(ruling R27)* only for an actionable record, runs T033's macro for `reset` or writes the Reject for `reject`. It acts on
    what the field holds whoever recorded it (D11d's hand-off), so a record is acted on once. A
    pump-frame consumer (`send_ending_logout_`) holds the receipt `pending` from the claim to the reset point
    (B-104-2). `close(graceful)` runs its own reset in its body with no marker.
  - The flag is cleared with no reset (*(ruling R26)* the whole field, so a `reject` too, with no Reject) on: `close(terminal)`, `Engine::stop()`, the transport reinstall, the exception
    exits that clear the mark (the bound's handler, the spawn's catch, the receipt's throw), and every U-13 silent
    ending that T023 listed (R10). *(Ruling R36 (2).)* `close(terminal)`, `Engine::stop()` and the silent endings drop
    the record only when no Logout is in flight; with a Logout in flight, ruling R28 (3) and data-model E-13's last row
    (ruling R17: the reset runs once) govern, and that Logout's writer, or the consumer that joins it, takes the record.
    *(Ruling R20.)* The claims at `close(terminal)` and in `note_engine_stop_` read no
    veto: they have the same outcome for a vetoed and an unvetoed mark (no write, no Logout reset, no Reject;
    data-model E-13; cells T107a).
  - *(Ruling R27, superseding the exit-keyed rule of rulings R23 (1), R24 (1), R25 and R26.)* A claim's record becomes
    actionable when the claiming Logout gets its MsgSeqNum: at the success of its writer's `seqnum_mgr_.assign_outbound()`
    await (in `inbound_logout_leaf_` and in `run_logout_phase1`, data-model E-13's assignment points), or at the claim
    when the Logout it hands to already had its number. The writer marks it there and nowhere else, and no caller reads a
    writer's result for it. How a claim learns that the Logout in flight already has its number is settled here, inside
    the field's member (no `Session` member beyond it; T021 re-reads the size pins), and T022 checks it at every owner
    site (*(ruling R28 (1))* such a claim is actionable at once, confirmed); a design that needs another member goes to
    the orchestrator. Every consumer acts on an actionable record and sets one that is not to `none` with no reset and
    no Reject, *(ruling R28 (3))* once its writer has resolved (below). So a Logout that got its number resets after a store or
    write failure, an unanswered wait (`run_logout_phase1`'s `session_logout_timeout`) or the cut route, and one that
    never got its number resets nothing: the `toAdmin` throw, the failed assign, the replay gate's refusal, a build
    failure, a timer that wins before the assignment and the writer never assigns, a leaf that writes none with no Logout in flight, and D11b's
    reading (i), at which no writer runs (FR-004, data-model E-3 step 2, research F-5; R27's departure from R25 for the
    replay gate's refusal and the build failure; *(ruling R28 (2))* departures too for reading (i) and for reading (ii)'s
    force-close whose give-up leaf never assigns). Cells T105's `ClaimedByGracefulClose_Resets`, T106b, T106c and T106d;
    mutant M51 (T122d).
  - *(Ruling R28 (3).)* A record keyed to a Logout in flight is consumed only once that Logout's writer has resolved
    (it assigned, or failed before assigning), by that writer's completion path or by the consumer that joins it; no
    other consumer, close's body included, clears it while the writer is unresolved. When close's grace ends its
    poll-join first, close's body leaves the record; a reset that becomes due when the writer later assigns is made by
    its completion path, with no transport (a reset needs none), and the vetoed mark's Reject is not written. How
    close's body tells an unresolved writer is settled here, from what close already holds or inside the field's
    member (no `Session` member beyond it); T022 checks it. Close captures its poll-join's outcome (the writer resolved,
    or the grace won) before it records its own Disconnected, which clears `logout_in_flight_` (the owner's only clear is
    `record_state_transition_`'s, on the edge into Disconnected), and never reads `logout_in_flight_` after that record. Cells T106b (`…_InTheGiveUpWindow_GraceRunsOut_NoReset`
    and the late-assignment cell); mutant M51 arm (g) (T122d).
  - *(Ruling R30 (1).)* Phase 1's owner-test return after `closing` is reachable (T022's table): a resend walk holds
    the replay gate while phase 1 waits for it, and the peer's Logout, framed in the same read as its ResendRequest, takes the owner in
    `inbound_logout_leaf_` before phase 1 resumes. At that return close's body poll-joins that Logout's writer as its
    own, so close's consumer reads the record only once that writer has resolved (the rule above). Cell T106b's
    R30 (1) cell; mutant M51 arm (g) (T122d).
  - *(Ruling R24, with R25's scope.)* (1) `run_logout_phase1`'s `toAdmin`-throw and failed-assign returns are before its
    assignment point, so they fall under the rule above. (2) A vetoed claim's Reject is written only after a Logout that
    got its number: where none did, no Reject is written, and where the writer returned an error the session ends with
    it (R2's throw rule). *(Ruling R26; Gate A loop instance 2 round 3, N-1; re-keyed by ruling R27.)* The gate is the
    field: a vetoed claim records `reject`, and every writer of that Reject (close's body, the give-up's tail, `send_ending_logout_`, the
    in-flight ending at D11d, the receipt sub-arm) writes it only when it reads an actionable `reject`. So the gate holds whichever
    writer acknowledged the claim, close's poll-join on the give-up's Logout (D11b's reading (ii)) included. No writer's
    result is read for it: R25's `run_logout_phase1` out-parameter is dropped, because nothing else needs it, and the
    give-up's tail keeps discarding its leaf's result. On reading (i) close's body sets a `reset` or a `reject` to
    `none`, unacted (no writer ran, ruling R27). Cells T106d; mutant M51 arms (c) to (e) (T122d).
  - 105 C-2.8's "a claimed pending too-high mark's receipt does not reset" and 104 DQ-12 are named as superseded for
    D11a to D11d.
  - *(Ruling R16, row D11e; data-model E-13's consumer table.)* `on_inbound_active_logout_`'s claim in Active reads the
    mark's veto: a vetoed mark suppresses that arm's own reset point and writes its Reject (RefSeqNum(45) = S) after the
    confirming Logout; the arm's own rejecting `fromAdmin` writes no second Reject for a MsgSeqNum already Rejected
    (at most one Reject per MsgSeqNum). Every consumer row of E-13 is implemented here or named as unchanged.
  - *(Ruling R19; data-model E-13's sub-arm row.)* The receipt sub-arm's claim at its entry (T043 step 1) reads the
    mark's veto: a vetoed mark suppresses the sub-arm's own reset point (step 7) and writes its Reject (RefSeqNum(45) =
    S) after the sub-arm's Logout (step 2), before the event; the claim sets no owed reset. *(Rulings R26, R27.)* A vetoed claim
    records `reject` in the field, actionable once the leaf assigned its Logout's number; the sub-arm writes the Reject
    only when it reads an actionable `reject` after its leaf returns. A too-high frame at the gap
    deadline while a too-high mark is pending skips step 4 (no `fromAdmin`; row D12's rule). At most one Reject per
    MsgSeqNum (INV-107-4).
- [X] T113 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: At the head: `-L 107`, `-L 103`, `-L 104`, `-L 105`, `session_537_gap_deadline` and the 106
  labels `-L 106` (the give-up and the claim) are GREEN. Re-read T021's size pins. Commit `H5`, then `codegraph sync`.
- [X] T113a [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: *(Ruling R19; data-model E-13.)* At `H5`,
  re-run E-13's claim-site recipe, `git grep -n claim_peer_logout_none_ -- src include`. Its known positive is the
  receipt sub-arm's own claim (T043 step 1), a site the base cannot show. Map every hit to an E-13 row in the evidence
  file's owed-reset table; a hit no row names stops the phase and goes to the orchestrator. Also record, by reading the
  mark's setter (`on_inbound_active_too_high_logout_` and its callers) against the knob-off and PossDup arms of
  `on_inbound_active_out_of_sequence_` and the LogonReceived route, whether a too-high mark can be pending when those
  callers reach the sub-arm; a caller where none can be pending gets no T106a cell, by construction, recorded for the
  orchestrator.
  *(Ruling R20.)* A hit mapped to a `Veto = not read` row is accepted only if that row states that its outcome is
  identical for a vetoed and an unvetoed mark, in E-13's words "the same outcome for a vetoed and an unvetoed mark";
  a `not read` row without them is refused and stops the phase. Known positive, run first and recorded: a scratch copy of the evidence file's
  owed-reset table with one `not read` row reduced to a bare `not read` must be refused.
  *(Analyze re-run 4, C1.)* Then E-13's second recipe, for the mark's writes:
  `git grep -n -E 'peer_logout_\.[a-z_]+ *= |peer_logout_ *= ' -- src include`. Map every hit to an E-13 row in the same
  table. Its known positive is the setter's whole-struct assignment in `on_inbound_active_too_high_logout_`, which maps
  to the veto's field row (the one write that clears the veto); it is run first and recorded. A hit no row names stops
  the phase and goes to the orchestrator.

### Mutant arms (in `$M` at `H5`)

- [X] T114 [US4] In `$M`'s `src/session/session.cpp`: M20: drop `fromAdmin` from the immediate acknowledgement. RED:
  `TooHighLogout107.ImmediateAck_FromAdminAfterReply`.
- [X] T115 [US4] In `$M`'s `src/session/session.cpp`: M21: drop the reset at a claim of a pending mark, one claim site per arm. RED:
  `TooHighLogout107.ClaimedByLaterEnding_Resets`, `ClaimedByGracefulClose_Resets`, `ClaimedByGiveUp_Resets` and
  `BoundClaimRefused_LogoutInFlight_Resets`; at `close(graceful)`'s site also T106b's
  `ClaimedByGracefulClose_InTheGiveUpWindow_ResetAfterTheGiveUpsLogout` (reading (i)'s unvetoed cell resets nothing
  since ruling R27, so M21 cannot kill it; M51 arm (e) does).
- [X] T116 [US4] In `$M`'s `src/session/session.cpp`: M22: reset at a terminal close, an engine stop or the transport's end while a mark is pending. RED:
  at `close(terminal)`, which the transport's end reaches through the read pump's `close(terminal)`:
  `ResetOnLogout104.TooHighLogout_ClaimedByClose_NoReset`, `TooHighLogout107.TerminalCloseWhilePending_NoOwedResetLater`,
  `TooHighLogout107.TerminalCloseWhilePending_Unvetoed_NothingWritten_ThenInSequenceLogoutResets` and
  `…_Vetoed_NothingWritten_ThenInSequenceLogoutResets`; at `note_engine_stop_`:
  `TooHighLogout107.EngineStopWhilePending_Unvetoed_NothingWritten` and `…_Vetoed_NothingWritten` (R reset). *(Ruling
  R37 (1).)* `TooHighLogoutEngine103.G_PeerEofWhilePending_NoLogout` is not M22's cell: it reads no store.
- [X] T117 [US4] In `$M`'s `src/session/session.cpp`: M29: call the mark route's `fromAdmin` before the mark is set. RED:
  `TooHighLogout107.Mark_SendFromFromAdmin_Refused`.
- [X] T118 [US4] In `$M`'s `src/session/session.cpp`: M30: spawn the bound before `fromAdmin`. RED:
  `TooHighLogout107.Mark_FromAdminThrows_AppCallbackThrew_NothingWritten`.
- [X] T119 [US4] In `$M`'s `src/session/session.cpp`: M31: call `fromAdmin` outside the mark-setting branch. RED:
  `TooHighLogout107.SecondWhilePending_NoSecondFromAdmin`.
- [X] T120 [US4] In `$M`'s `src/session/session.cpp`: M32: call `fromAdmin` again at the bound's acknowledgement. RED:
  `TooHighLogout107.Mark_FromAdminAtReceipt_BeforeResendRequest`, in all four arms. *(Ruling R35 (2).)*
  `TooHighLogoutState103.H_LogoutResentInSequence_OneAckFromAdminTwice` is not M32's cell: there the peer's resent Logout
  claims the mark, so the bound never acknowledges and M32's extra `fromAdmin` never runs.
- [X] T121 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: M33 *(ruling R23 (2), superseding R22 (2))*: keep
  the owed reset across the transport reinstall. No cell by construction: every flag-setting ending reaches a consumer
  that acts on an actionable record and clears one that is not, before the reinstall (data-model E-13's keying, ruling
  R27; T112), so the reinstall's clear is defensive,
  and T022's owed-reset table is the witness. Recorded as "no cell by construction" with that reason, by orchestrator
  ruling (R23). T107a's silent-ending pair sets no flag on connection 1 and is not M33's cell. If T022 finds a
  flag-setting path that reaches `install_reconnected_transport` unconsumed, M33 is killed on that path: its cell goes
  to the orchestrator.
- [X] T122 [US4] In `$M`'s `src/session/session.cpp`: M34: ignore the mark's veto at a claim, one site per arm. RED: the four `*_Vetoed_*` cells of T106,
  `TooHighLogout107.Mark_FromAdminRejects_RejectAfterAck_NoReset`, and at `close(graceful)`'s site T106b's
  `ClaimedByGracefulClose_InTheGiveUpWindow_Vetoed_RejectAfterTheGiveUpsLogout_NoReset`. *(Ruling R27.)* Not T106b's
  reading-(i) vetoed cell: no Logout gets a number there, so the record is cleared unacted whether or not the veto is
  read, and the outcome is the same with and without the mutant. *(Accepted, ruling R28 (5).)*
- [X] T122a [US4] In `$M`'s `src/session/session.cpp`: M47 *(proposed; ruling R16, row D11e)*, two arms: (a) the
  in-sequence Logout arm's claim ignores the mark's veto (it resets); (b) the cap of one Reject per MsgSeqNum is removed
  (a second Reject for S when the resent Logout's `fromAdmin` also rejects). RED under arm (a):
  `TooHighLogout107.ClaimedByInSequenceLogout_Vetoed_SecondDeliveryAccepts_OneRejectNoReset` (R reset); under arm (b):
  `TooHighLogout107.ClaimedByInSequenceLogout_Vetoed_SecondDeliveryRejects_OneRejectNoReset` (Rj 2).
- [X] T122b [US4] In `$M`'s `src/session/session.cpp`: M49 *(proposed; ruling R19)*, two arms: (a) the receipt sub-arm's
  claim ignores the mark's veto (it resets and writes no veto Reject); (b) the sub-arm delivers `fromAdmin` to a
  too-high frame at the gap deadline while a mark is pending. RED under arm (a):
  `TooHighLogout107.ClaimedByTooLowLogout_Vetoed_RejectAfterItsLogout_NoReset`,
  `TooHighLogout107.AtTheGapDeadline_ClaimsPendingMark_Vetoed_RejectAfterTheDeadlineLogout_NoReset` and
  `TooHighLogout107.AtTheGapDeadline_TooLowLogout_ClaimsPendingMark_Vetoed_RejectAfterTheDeadlineLogout_NoReset` (R
  reset, Rj 0);
  under arm (b): `TooHighLogout107.AtTheGapDeadline_ClaimsPendingMark_NoSecondFromAdmin_Resets` (fA 2).
- [X] T122c [US4] In `$M`'s `src/session/session.cpp` and `include/fixpp/session/session.hpp`: M50 *(proposed; ruling
  R20)*, two arms: (a) the claims at `close(terminal)` and in `note_engine_stop_` read the veto and, when it is set,
  write its Reject as `close(graceful)`'s vetoed claim does (in `close()` before `root_cancel_.emit`; from
  `note_engine_stop_`, a write spawned on the session strand in `Engine::stop()`'s step 1, which the strand runs
  before step 2's transport close); (b) `claim_peer_logout_none_` reports the mark's veto whether or not it moved a
  pending mark (T112's rule dropped). RED under arm (a):
  `TooHighLogout107.TerminalCloseWhilePending_Vetoed_NothingWritten_ThenInSequenceLogoutResets` and
  `TooHighLogout107.EngineStopWhilePending_Vetoed_NothingWritten` (Rj 1 on connection 1); under arm (b):
  `TooHighLogout107.SilentEndingWhilePending_Vetoed_ReconnectInPlace_InSequenceLogoutResets` (connection 2: R kept,
  Rj 1). A stop cell that reads Rj 0 under arm (a), its write lost to step 2's close, is recorded with that cause and
  goes to the orchestrator.
- [X] T122d [US4] In `$M`'s `src/session/session.cpp`: M51 *(proposed; ruling R23; arms (c) and (d) ruling R24; arm (d)'s widenings rulings R25 and R26; every arm re-keyed, arm (e) replaced and arm (f) added by ruling R27; arm (g) ruling R28)*: (a)
  `inbound_logout_leaf_` makes the record actionable before its assignment point (before its `toAdmin` call); (b)
  `send_ending_logout_`'s leaf-error exit leaves the record set; (c) `run_logout_phase1` makes the record actionable
  before its assignment point (before its `toAdmin` call); (d) a vetoed claim writes its Reject keyed on its own claim's
  veto and not on an actionable `reject`: at `send_ending_logout_`'s leaf-error exit, in `close(graceful)`'s body after
  phase 1's `toAdmin` throw, *(ruling R26)* in `close(graceful)`'s body after its poll-join on a give-up's Logout whose
  `toAdmin` threw, and at the give-up's tail after its leaf's error; (e) *(ruling R27)* a consumer acts on a record that
  never became actionable (a reset after a non-assigned exit), one consumer per arm site: `close(graceful)`'s body, the
  give-up's tail and `send_ending_logout_`'s tail; (f) *(R25's arm (e), kept by ruling R27)* `close(graceful)`'s body
  reads phase 1's result and skips the owed reset on any phase-1 error; (g) *(ruling R28 (3); widened by ruling R30 (1))* `close(graceful)`'s body
  clears an in-flight record before its writer resolves: its poll-join's grace arm won with the writer still short of
  its assignment, or no poll-join at phase 1's owner-test return after `closing`. RED under arm (a):
  `TooHighLogout107.ClaimedByLaterEnding_ToAdminThrows_NoReset_CloseAfterNoReset` (R reset at `close()`'s return),
  `TooHighLogout107.ClaimedByGiveUp_ToAdminThrows_NoReset_CloseAfterNoReset` (R reset after the loop's exit), and T106d's
  `BoundClaimRefused_GiveUpInFlight_ToAdminThrows_NoReset` and `…_AssignFails_NoReset` (R reset after the loop's exit)
  and `…_Vetoed_ToAdminThrows_NoReject_NoReset` (Rj 1); under arm (c): `TooHighLogout107.ClaimedByGracefulClose_ToAdminThrows_NoReset` and
  `TooHighLogout107.ClaimedByGracefulClose_AssignFails_NoReset` (R reset at `close()`'s return); under arm (d):
  `TooHighLogout107.ClaimedByLaterEnding_Vetoed_ToAdminThrows_NoReject_NoReset`,
  `TooHighLogout107.ClaimedByGracefulClose_Vetoed_ToAdminThrows_NoReject_NoReset`,
  `TooHighLogout107.ClaimedByGiveUp_Vetoed_ToAdminThrows_NoReject_NoReset_CloseAfterNoReset` and *(ruling R26)*
  `TooHighLogout107.ClaimedByGracefulClose_InTheGiveUpWindow_Vetoed_GiveUpToAdminThrows_NoReject_NoReset` (Rj 1).
  *(Ruling R45 (1)(b).)* Arm (d)'s edit in `close(graceful)`'s body, on the route after its poll-join, changes what
  is written only when close's consumer finds a `reject` record that no number made actionable, with no Logout in
  flight, and the edit's Reject then gets a number from `assign_outbound`. The edit is unobservable on that route while
  every writer close can wait on either takes the record itself on each of its exits, in the turn its leaf returns, or
  can stop short of its number, once close waits on it, only through an `assign_outbound` refusal that every later
  assignment on the connection also meets. Re-derive: the writers with `git grep -n 'logout_in_flight_ = true' --
  src/session`; for each, the code from its owner claim to its `assign_outbound` call (a suspension there) and its
  exits (a take of the record); then `SeqnumManager::assign_outbound`'s refusals and the manager mutex's lock
  refusals, for one that a later assignment does not also meet, with the cancellations that reach a waiting writer's
  frame.
  *(Ruling R46 (2).)* Arm (d) at `close(graceful)`'s body is killed; the route after the poll-join is not pinned (fixpp#744, WV-1). Three legs of the condition above are
  not settled: `Engine::stop()`'s total cancellation reaching a writer's manager-lock wait while close poll-joins that
  writer; the posted `sync_lock_alloc_failed` refusal, which a later lock may not meet; and a `reset_to_one` between a
  writer's overflow refusal and close's consumer. fixpp#744 records them, and the verify record discloses the unpinned route.
  *(Ruling R37 (3).)* On the give-up's
  route the give-up's tail consumes the record first, so the last cell is killed at the give-up's tail only; on ruling
  R30 (1)'s route the Reject is lost with the transport (ruling R28 (3)), as T106b's vetoed twin pins. Under
  arm (e) at `close(graceful)`'s body: T106b's `ClaimedByGracefulClose_EscalatedDuringItsFlush_NothingWritten_NoReset`,
  `ClaimedByGracefulClose_HeldAtTheReplayGate_GraceRunsOut_NoReset`, T106d's `ClaimedByGracefulClose_ToAdminThrows_NoReset`
  and `ClaimedByGracefulClose_AssignFails_NoReset`, and T106c's
  `ClaimedByLaterEnding_ToAdminThrows_NoReset_CloseAfterNoReset` (R reset at `close()`'s return); at the give-up's tail:
  T106c's `ClaimedByGiveUp_ToAdminThrows_NoReset_CloseAfterNoReset` and T106d's
  `BoundClaimRefused_GiveUpInFlight_ToAdminThrows_NoReset` and `…_AssignFails_NoReset` (R reset after the loop's exit), and *(ruling
  R28 (3))* T106b's `ClaimedByGracefulClose_InTheGiveUpWindow_GraceRunsOut_NoReset` (R reset at `close()`'s return). This
  arm site is the give-up's consumer, which T022 places on every exit of the write half: the post-leaf tail, the
  early return and the block after the `catch`. So the last cell's kill does not depend on which of its two exits
  it takes (T106b; Gate A loop instance 3 round 1, N-2). At
  `send_ending_logout_`'s tail: T106c's `ClaimedByLaterEnding_LogoutDoesNotFit_NoReset` (R reset at the ending), and if
  that cell is a reading, this arm site is recorded as uncelled with its reason; under arm (f):
  `TooHighLogout107.ClaimedByGracefulClose_Resets` (R kept at `close()`'s return, where {1, 1} is pinned; T105); under arm (g):
  T106b's `ClaimedByLaterEnding_CloseGraceEndsTheWait_AssignedLater_Resets` on row D11a (R unchanged at `close()`'s
  return, or `close()` not returning within the pump's budget); *(ruling R37 (4))* T106b's ruling R36 (3) pair
  `ClaimedByLaterEnding_CloseEscalatedDuringItsFlush_WriterUnnumbered_AssignedLater_Resets` and
  `…_CloseEscalatedInItsPollJoin_WriterUnnumbered_AssignedLater_Resets` (close's leave rule on its two wider paths);
  *(ruling R30 (1))* and T106b's R30 (1) cell `ClaimedByGracefulClose_PeerLogoutTakesTheOwnerInTheGateWait_PollJoined`,
  phase 1's owner-test return after `closing`, where the mutant's close body consumes the record before the writer that took the
  owner during phase 1's replay-gate wait resolves. *(Gate A loop instance 3 round 1, N-1.)* The give-up's
  writer has no arm (g) cell: close's root cancellation ends its leaf's lock wait, so the leaf never assigns after the
  grace (T022's column).
  `…_InTheGiveUpWindow_GraceRunsOut_NoReset` reads no reset with and without arm (g), so it cannot kill it; if the
  late-assignment cell is a reading, arm (g) is recorded as uncelled with its reason.
  *(Ruling R27.)* Arm (b) is retired in T124's form, "no cell by construction": at the head `send_ending_logout_`
  returns the leaf's error before its consumer and leaves the not-actionable record to the next consumer (data-model
  E-13), so the arm changes nothing; and no later assignment can make that record act, because only the claiming
  Logout's writer makes a record actionable and that writer stopped before its assignment point. Recorded with that
  reason for the orchestrator; a T022 finding that a later writer can make such a record actionable gives arm (b) a
  cell on that path. An arm (d) site at which the mutant's Reject is refused after the writer's Disconnected (Rj 0 under
  the mutant) goes to the orchestrator. *(Ruling R26; Gate A loop instance 2 round 3, N-2.)* Arm (f) counts as killed
  only when `ClaimedByGracefulClose_Resets`'s real-time witness is met and R is the expectation that fails. A run in
  which the witness is missed is neither a kill nor a survival: the cell's grace is raised under T105's rule and the arm
  is re-run. An arm (f) that stays GREEN with the witness met goes to the orchestrator.
- [X] T123 [US4] In `$M`'s `src/session/session.cpp`: M35: no receipt marker at `send_ending_logout_`'s owed reset. RED, on
  `linux-clang-release`: T106b's late-assignment cell
  `TooHighLogout107.ClaimedByLaterEnding_CloseGraceEndsTheWait_AssignedLater_Resets` and ruling R36 (3)'s pair
  `TooHighLogout107.ClaimedByLaterEnding_CloseEscalatedDuringItsFlush_WriterUnnumbered_AssignedLater_Resets` and
  `…_CloseEscalatedInItsPollJoin_WriterUnnumbered_AssignedLater_Resets`. *(Ruling R37 (2).)*
  `TooHighLogout107.ClaimedByLaterEnding_CloseWaitsForTheOwedReset` aborts in debug on the production assertion in
  `enter_receipt_reset_point_`, recorded as a witness, as ruling R32 (1) records M6's; on release it stays GREEN, since
  `close()` waits through its write-gate and manager drains whether or not the receipt is held.
- [X] T124 [US4] In `$M`'s `src/session/session.cpp`: M42 *(proposed; R10, U-13; ruling R23 (3))*: keep the owed flag across a
  silent ending. Only a scene that sets the flag can kill it: an acknowledging claim, then a silent ending that T023
  finds can run before that claim's consumer, then an in-place reconnect and a connection-2 consumer of the flag. If
  T023 finds such a silent ending, the cell is scened on it (named in T107 at write time, RED under M42); if no scene
  sets the flag, the arm is recorded as "no cell by construction" with the reason, by orchestrator ruling.
  `TooHighLogout107.SilentEndingWhilePending_NoOwedResetLater` sets no flag (its mark is pending, never claimed), so it
  is not this arm's cell.

---

## Phase 9: User Story 4 (part d) — no Reject after fixpp's own Logout in flight (Priority: P1) (ruling R8, I-1; FR-011; contract C-9.8; data-model E-11; research decision D10; rows D14 (i, ii), D15)

**Goal**: when fixpp's own Logout is on the wire or being written (the liveness give-up's, or `close(graceful)`'s in
phase 1), a peer Logout that ends the session reaches `fromAdmin` and resets as on the matching Active route. A
rejecting `fromAdmin` writes no Reject there. Where fixpp's Logout is the response, R2's Reject stays.

- [X] T125 [US4] `tests/session/test_107_too_low_peer_logout.cpp` (rows D14 (i), D15):
  Each cell reads W none (the leaf writes none: fixpp's own Logout is in flight), ev 1 (the event of the matching Active
  route, emitted in Active), and End Disconnected with `onLogout` 1:
  - `GiveUp107.InSequenceLogout_FromAdminRejects_NoReject` (D14 (i)): W none (the leaf writes none), Rj 0, R
    unchanged; fA 1, with the rig's record that the application returned the rejection.
  - `CloseInFlight107.InSequenceLogout_FromAdminRejects_NoReject` (D15, at NextNumIn): Rj 0, R unchanged; fA 1, with
    the rejection recorded.
  - `CloseInFlight107.TooLowLogout_FromAdminRejects_NoReject` (D15, below): Rj 0, R unchanged; fA 1, with the rejection
    recorded (Gate A round 1, F-6: on the base no `fromAdmin` runs on this route, so the cell is RED on fA, and after
    the implementation M27 turns it RED on the Reject).
  - `CloseInFlight107.TooLowLogout_FromAdminOnce_Resets` *(proposed)* (D15, below, accepting): the leaf writes none;
    fA 1; R {1, 1}; Rj 0.
  - `TooHighLogout107.ImmediateAck_LogoutInFlight_FromAdminRejects_NoReject` (D14 (ii), D15 above; R8): a too-high
    Logout acknowledged at once while a Logout of fixpp's is in flight (the give-up's, then `close(graceful)`'s, as two
    arms); W none, Rj 0, R unchanged; fA 1, with the rejection recorded (Gate A round 1, F-6: RED on the base on fA,
    since the base's route calls no `fromAdmin`).
- [X] T126 [US4] [control] Unmodified (D1; R2's Reject stays; research decision D8's last re-pin row; T019):
  - in `tests/session/test_104_reset_on_logout.cpp`: `ResetOnLogout104.CloseNotHeldWhenReceiptEndsWithoutUnit_FromAdminThrow`,
    `ResetOnLogout104.ReceiptEndsBeforeResetPoint_NoReset_*` and `ResetOnLogout104.CloseOutThenFromAdminReject_*`;
  - in `session_admin_emit_toadmin_coverage`: `AdminEmitToAdminCoverageTest.Reject_LogoutVeto` and `Reject_LogoutVeto_Throw`;
  - in `tests/session/test_103_too_high_logout_state.cpp`: the LO-5 cells (`Lo5.*`).

  Row D14 (iii) (U-10, L-107-1): the 105 W-8 absorb cells (`Absorb` in `tests/session/test_105_logout_wait.cpp`) are
  unchanged. Write their names back into plan.md's FR-006 pinning table, row D14 (iii).
- [X] T127 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Commit the cells (`C6`), read T125 on `$B`, and record.
- [X] T128 [US4] `src/session/session.cpp`: widen T065's predicate `own_logout_on_the_wire_`. It becomes
  true on the armed wait, in LogoutSent (folding in T079's direct rule), while the give-up's Logout is in flight,
  and while `close(graceful)`'s phase-1 Logout is in flight. The Reject decision of
  `on_inbound_active_logout_`, of the sub-arm, of `acknowledge_peer_logout_` and of the E1 route reads it, so no site
  tests only the armed wait (Risk R8).
- [X] T128a [US4] `tests/session/test_107_too_low_peer_logout.cpp` *(ruling R31 (6))*: row F1's second window with a
  rejecting `fromAdmin`, on T040's LogonReceived rig (`close(graceful)`'s phase-1 Logout in flight, the state
  LogonReceived), the peer's Logout below NextNumIn without 43=Y: W none, fA 1 (the rejection recorded), Rj 0, R
  unchanged (R8), ev 0, `onLogout` 0. Written after T128, whose widened predicate suppresses the Reject there. RED on
  the base on fA (the base's route calls no `fromAdmin`).
- [X] T129 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: At the head: `-L 107`, `-L 104`, `-L 105`, `-L 103` and `session_admin_emit_toadmin_coverage` are
  GREEN. Commit `H6`, then `codegraph sync`.
- [X] T130 [US4] In `$M`'s `src/session/session.cpp`: M27: key the Reject suppression on the armed wait only. RED: `GiveUp107.InSequenceLogout_FromAdminRejects_NoReject`,
  `CloseInFlight107.TooLowLogout_FromAdminRejects_NoReject`, `TooHighLogout107.ImmediateAck_LogoutInFlight_FromAdminRejects_NoReject`
  and T128a's cell *(ruling R32 (3))*; *(ruling R39 (3))* also `CloseInFlight107.InSequenceLogout_FromAdminRejects_NoReject`.
- [X] T131 [US4] In `$M`'s `src/session/session.cpp`: M28: suppress the Reject where fixpp's Logout is the response. RED:
  `TooLowPeerLogout107.FromAdminRejects_RejectAfterTheLogout_NoReset` and
  `TooHighLogout107.ImmediateAck_FromAdminRejects_RejectAfterReply_NoReset`. *(Ruling R38 (2).)* M28's arm (a), row D1's
  site in `on_inbound_active_logout_`, has no 107 cell; T126's controls kill it by their assertions:
  `ResetOnLogout104.ReceiptEndsBeforeResetPoint_NoReset_FromAdminReject`,
  `ResetOnLogout104.CloseOutThenFromAdminReject_RejectRefusedBeforeToAdmin_NoClose` and
  `AdminEmitToAdminCoverageTest.Reject_LogoutVeto`. `BothRolesBothHolds/Lo5.CloseFromFromAdminWhileTheEndingIsHeld_ExactlyOneLogout/*RejectHeld`
  reads its setup witness only, and `AdminEmitToAdminCoverageTest.Reject_LogoutVeto_Throw`'s abort (exit 134) is a
  witness, not a kill, as in R32 (1).

---

## Phase 10: User Story 4 (part e) — sequence validation off (Priority: P1) (rulings R9 U-11, R10 U-14, R11; FR-014; contract C-4.1, C-9.11, C-9.13; data-model E-12; rows E1, E2-upper, E2-lower, and rows D4 and D7's validation-off halves)

**Goal**: with `validate_sequence_numbers` off and no wait armed, an out-of-sequence peer Logout without 43=Y ends the
session as a receipt: one plain reply (no Text), the event, `fromAdmin` after the reply, no advance, Disconnected,
and the reset under the knob (E1). Per R10, a PossDup Logout above NextNumIn takes the same route (E2-upper); one below
stays ignored (E2-lower). Per R11, stage 1 still runs first: above NextNumIn, a missing or unparseable 122 keeps row
D7's Reject and the session, and a 122 later than 52 takes row D4's Arm D ending (T093).

- [X] T132 [US4] `tests/session/test_107_too_low_peer_logout.cpp` (row E1; both roles):
  - `ValidationOff107.OutOfSequenceLogout_KnobOn_EndsAndResets`, below and above NextNumIn: W plain (no Text), ev 1,
    fA 1 after the reply, NextNumIn unchanged, `onLogout` 1 on the pre-reset numbers, R {1, 1}, Rj 0, End EOF.
  - `ValidationOff107.OutOfSequenceLogout_KnobOff_EndsNumbersKept`: the same (W plain, ev 1, fA 1, Rj 0, End EOF with
    `onLogout` 1), with R unchanged.
  - `ValidationOff107.FromAdminRejects_RejectAfterReply_NoReset`: W plain, then Rj 1, R unchanged; fA 1 (the rejection
    recorded), End EOF with `onLogout` 1, ev 1.
  - `ValidationOff107.FromAdminThrows_AppCallbackThrew_NoReset` (direct): W plain, ev 1, fA 1 (the throwing call), Rj
    0, R unchanged, End `app_callback_threw` and Disconnected with `onLogout` 1.
  - `ValidationOff107.LateParseFailure_Closes_NoReset`, in T025's late-parse file: W plain, ev 1, fA 0, Rj 0, R
    unchanged, End the late-parse close.

  RED: today fA 1 and the session stays Active.
- [X] T133 [US4] `tests/session/test_107_too_low_peer_logout.cpp` (row E2-lower; R10):
  `ValidationOff107.PossDupLogoutBelow_Ignored_StaysActive` (renamed from research decision D8's
  `ValidationOff107.PossDupLogout_Ignored_StaysActive` by R10's split): 43=Y with a valid 122, below NextNumIn; W none,
  fA 0, R unchanged, End stays Active. [guard: M38], GREEN on the base.
- [X] T134 [US4] `tests/session/test_107_too_low_peer_logout.cpp` (row E2-upper, R10 U-14; rows D4 and D7's
  validation-off halves, ruling R11):
  - `ValidationOff107.PossDupLogoutAbove_EndsAndResets` *(proposed)*: 43=Y with a valid 122, above NextNumIn; O5 as
    T132's KnobOn (W plain, fA 1, R {1, 1}, Rj 0, ev 1, End EOF with `onLogout` 1), with a knob-off arm (R
    unchanged). RED: today it is ignored and stays Active.
  - [guard: M43] `ValidationOff107.PossDupLogoutAbove_NoOrigSendingTime_RejectStaysActive` (row D7's validation-off
    half): 43=Y above NextNumIn, 122 missing, and as an arm unparseable: Rj 1 (371=122, 373=1), W none, fA 0, R
    unchanged, NextNumIn unchanged, End stays Active. GREEN on the base.
  - `ValidationOff107.PossDupLogoutAbove_LateOrigSendingTime_RejectLogoutReset_NoFromAdmin` (row D4's validation-off
    half): 43=Y above NextNumIn, 122 later than 52: Rj 1 (371=122, 373=10), then the Logout (W plain), ev 1, fA 0, R
    {1, 1} under the knob, End EOF with `onLogout` 1. RED on the base on R and ev, as `ArmD107.KnobOn_RejectLogoutThenReset_NoFromAdmin`.
- [X] T135 [US4] **(read; settled by ruling R11)** `src/session/session.cpp`, read only (rows E2-upper, D4, D7).
  Ruling R11 took research's section "T135" option (A): stage 1 runs before the validation-off PossDup and knob-off
  arms. So a 43=Y Logout above NextNumIn whose 122 is missing or unparseable is row D7's, and one whose 122 is later
  than 52 is row D4's (research decision D9's stage-1-refused class: the reset, no `fromAdmin`); T134 holds both
  cells. The implementer re-reads `Session::on_inbound_active_`'s order on `$B` as the confirmation: with validation
  off the too-high arm is skipped, stage 1 (`on_inbound_active_poss_dup_`) runs for a 43=Y frame other than 35=4, and
  only then `check_inbound` and `on_inbound_active_out_of_sequence_`'s PossDup and knob-off arms. Record the reading in
  the evidence file. A reading that differs from research's section "T135" goes to the orchestrator before T138.
- [X] T136 [US4] [control] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Unmodified: `W7Admin.D5_SequenceChecksOff` (`session_099_routing_tests`) and
  `ValidationCompatToggles.D5_KnobOff_FaultyLogout_CounterAdvances` (`session_validation_compat_toggles`). Neither
  feeds a readable out-of-sequence Logout.
- [X] T137 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Commit the cells (`C7`), read T132 to T134 on `$B`, and record.
- [X] T138 [US4] `src/session/session.cpp`:
  - The knob-off arm of `on_inbound_active_out_of_sequence_` hands a 35=5 frame without 43=Y, at any number off
    NextNumIn, to the sub-arm with `acknowledge_peer_logout_`'s plain reply (no Text), kind reply. Research decision D11's
    steps 1 to 8 follow: no W-8 absorption; the leaf writes none when fixpp's own Logout is in flight (D14, D15); the
    event; `fromAdmin` after the reply (R1); R2's Reject on a reject, or none per T128; no persist (028 S4); then
    Disconnected and the reset under the knob.
  - Per R10, the PossDup arm routes a 43=Y Logout above NextNumIn with validation off the same way; below NextNumIn it
    stays ignored. Stage 1 keeps running first (ruling R11), so only a frame stage 1 passed reaches the PossDup arm;
    T138 neither moves nor bypasses stage 1 (M43, T143a).
  - The knob-off arm's "Stay Active, counter unchanged (no advance)" (028 T009, S4) is superseded for the Logout,
    naming "107 (B126, fixpp#719), ruling R9". The PossDup arm's change names "ruling R10".
- [X] T139 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: At the head: `-L 107`, `session_validation_compat_toggles`, `session_099_routing_tests`,
  `session_inbound_poss_dup_tolerance` and `-L 105` are GREEN. Commit `H7`, then `codegraph sync`.
- [X] T140 [US4] In `$M`'s `src/session/session.cpp`: M36: keep the knob-off arm's delivery for a Logout (the session stays). RED:
  `ValidationOff107.OutOfSequenceLogout_KnobOn_EndsAndResets` and `ValidationOff107.OutOfSequenceLogout_KnobOff_EndsNumbersKept`.
- [X] T141 [US4] In `$M`'s `src/session/session.cpp`: M37: two arms, advancing NextNumIn on the validation-off Logout, then writing the too-low Text. RED:
  `ValidationOff107.OutOfSequenceLogout_KnobOn_EndsAndResets`.
- [X] T142 [US4] In `$M`'s `src/session/session.cpp`: M38 (re-aimed by R10): route a PossDup Logout **below** NextNumIn, validation off, to the sub-arm. RED:
  `ValidationOff107.PossDupLogoutBelow_Ignored_StaysActive`.
- [X] T143 [US4] In `$M`'s `src/session/session.cpp`: M41 *(proposed; R10, U-14)*: keep the PossDup arm's ignore for a Logout above NextNumIn with validation
  off. RED: `ValidationOff107.PossDupLogoutAbove_EndsAndResets`.
- [X] T143a [US4] In `$M`'s `src/session/session.cpp`: M43 *(proposed; R11)*, two arms: (a) stage 1 moved after the
  PossDup arm; (b) stage 1 bypassed for every 35=5 frame. RED under each arm:
  `ValidationOff107.PossDupLogoutAbove_NoOrigSendingTime_RejectStaysActive` and
  `ValidationOff107.PossDupLogoutAbove_LateOrigSendingTime_RejectLogoutReset_NoFromAdmin`. Under arm (b) also
  `Outside107.PossDupLogoutAtNextNumIn_NoOrigSendingTime_RejectConsumedStaysActive` and
  `Outside107.PossDupLogoutBelow_NoOrigSendingTime_RejectStaysActive` and
  `Outside107.PossDupLogoutAbove_ResendOutstanding_NoOrigSendingTime_RejectStaysActive` (T091a). This RED list is a floor: arm (b)
  also reaches stage 1's other Logout cells (T086, T087, T088); record every RED it draws.
  *(Ruling R39 (1), T143a's companion:)* data-model E-12's step 0 ("not applied") is pinned by
  `GiveUp107.ValidationOff_LogoutNotAbsorbed_FromAdminOnce_Resets` (R38 (1)'s rig with validation off, one arm per
  validation-off caller). Mutant E12s: both validation-off callers keep the sub-arm's absorb; RED: that cell, under
  the whole mutant and under each caller's half alone.

---

## Phase 11: User Story 4 (part f) — parity across routes, and the enumeration closed at the head (Priority: P1) (SC-002; contract C-9.9; research decision D9)

- [X] T144 [US4] `tests/session/test_107_too_low_peer_logout.cpp`. Write `Parity107.<FrameClass>_SameReadingOnEveryRoute`,
  one cell per frame class of research decision D9's table, parameterised over that class's enumeration rows that a rig can
  drive. Each reads R, the fA count and the Rj count at EOF, and asserts agreement where the "After 107" column
  agrees: R (with the knob off, NextNumIn only, since NextNumOut moves with what the route writes; spec SC-002), the fA
  count, and the Rj count, which differs only by C-9.8. The instances *(proposed)*:
  - `ReadableLogout` (A2, A3, A7, C1, C3, C4, C7, D1, D5, D8a, D8b, D9, D10, D11a to D11d, D14 (i, ii), D15, E1,
    E2-upper, F1);
  - `PossDupBelow` (C5, D8d; A2, A3 and A7 by ruling R13, from T075a and T075b's setups);
  - `Stage1Refused` (D4, D4's halves above NextNumIn, validation off (ruling R11) or a resend outstanding, D8c). The
    above-NextNumIn instances are keyed on validation off or a resend outstanding: with validation on and no resend
    outstanding the same bytes take the too-high arm and belong to `ReadableLogout` (rows C4, D9, D10);
  - `MsgSeqNumInvalid` (C6, D3; A2, A3 and A7 by ruling R13);
  - `IdentityRefused` (A4, B1);
  - `Unreadable` (A5, B3, C2);
  - `AcceptorFirstFrame` (A1).

  A row that no rig drives is listed in the evidence file with its reason and the cell that covers it alone, which
  asserts the class's R and fA. Each class's cell drives at least two of its rows (a one-row class, its row); a class
  short of that, or an undriven row with no such cell, goes to the orchestrator before `H8`, since SC-002 is then not
  shown for that class. Read on
  `$B` (RED for every class with a changing row; `IdentityRefused`, `Unreadable` and `AcceptorFirstFrame` are [guard]
  and GREEN on the base). Then read at the head (GREEN), and under M1, M2, M11 and M18 (each RED in
  `ReadableLogout`) and under M12, M14, M17, M24 and M44 (the spurious hit: each RED in `PossDupBelow`, `MsgSeqNumInvalid`
  or `Stage1Refused`, whose fA would read 1). Record all readings. Commit `H8`.
- [X] T145 [US4] `.specify/decisions/107-too-low-peer-logout-evidence.md`: Re-run T016's recipe (the closed enumeration's) at `H8`. Every hit maps to a row, and every
  changing row of the map in the "Traceability: enumeration rows → tasks" table below has a GREEN cell at the head
  (`--gtest_list_tests` of the head binaries). A new hit is a missed row, reported (Risk R7). *(Ruling R19:)* re-run
  T113a's claim-site recipe here too, after T138: every `claim_peer_logout_none_` hit maps to a row of data-model E-13,
  and a hit no row names stops the phase. *(Ruling R20:)* with T113a's acceptance rule: a `not read` row counts only if
  it states that its outcome is identical for a vetoed and an unvetoed mark ("the same outcome for a vetoed and an
  unvetoed mark"), and the known positive (a bare `not read` row in a scratch copy, refused) is re-run first.
  *(Analyze re-run 4, C1:)* re-run T113a's second recipe here too,
  `git grep -n -E 'peer_logout_\.[a-z_]+ *= |peer_logout_ *= ' -- src include`, its known positive (the setter's
  whole-struct assignment, mapped to the veto's field row) first; every hit maps to an E-13 row, and a hit no row names
  stops the phase.

**Checkpoint**: the whole class (R7, as scoped by the owner's "107 - 1") is GREEN, and every mutant M1 to M51 has its
RED, or a recorded ruling.

---

## Phase 12: The C ABI (ruling R4), surfaces and records (research decisions D6, D7; contract C-5, C-7, C-8)

- [X] T146 The R4 head half (MANDATORY). Run T029's `Capi107Edge.*` cells, unmodified, at `H8`
  (`capi_recovery_liveness`), on every route T029 names. Each arm first reads T029's reach witness (its route reached
  and its parse failed); an arm without it is recorded "not reached", never "equal", and goes to the orchestrator
  before the first labelled push (Gate A round 1, N-3). *(Ruling R30 (2), (4).)* A Logout arm is "equal by construction" (T029's
  reason), and the readings compared are those before the close. Record every `fixpp_session_close` return, every
  `fixpp_session_send` return and every `fixpp_session_is_established` reading beside the base's.
  - **All equal, every arm reached:** OR-5 stands (no C-ABI change; `version.h` untouched at 1.19), and T147 to T149 are recorded as N/A.
  - **Any difference:** the change is C-ABI **1.20 BREAKING-behaviour** for that edge (ruling R4). The differing
    cell is re-pinned to the head's value with a comment naming "107, ruling R4, C-ABI 1.20". T147 to T149 run, and
    the orchestrator is told before the first labelled push.
  - *(Ruling R34 (6).)* An Arm D row (row D4: a 43=Y Logout whose 122 is later than its 52): a C-reachable event
    change, read and recorded here beside the routes above.
- [X] T147 *(conditional on T146 "any difference")* `include/fix/c_api/version.h`: `FIXPP_C_ABI_VERSION_MINOR`
  20, and a 1.20 history entry marked **BREAKING** (Article X §7). It is behaviour only, with no new symbol, and names
  the edge and the routes T146 found.
- [X] T148 *(conditional on T146)* `include/fix/c_api/session.h` (comments only; never clang-formatted): the
  `BREAKING (C-ABI 1.20, [const §X.7]; 107)` clause on `fixpp_session_close` and/or `fixpp_session_send` and/or
  `fixpp_session_is_established`, whichever T146 found differing, each stating the condition (a Logout that fails the
  dictionary parse on a C session with inbound validation off, on the named route).
- [X] T149 *(conditional on T146)*:
  - Version-pin census: `git grep -nE 'MINOR 19|1\.19' -- include tests bindings tools ci examples` (known positive:
    `CapiVersion.CApiVersionIsExactly_1_19_0`). Classify each hit as "pins the minor" (moved to 1.20) or "history".
  - Re-record `tools/capi_freeze.sha256` (`sha256sum` of the touched headers) and run `tools/check_capi_freeze.sh`.
  - Run `gh release list --exclude-drafts` on the fixpp repo, with a known positive (another repo's listing). An empty
    answer keeps the MINOR bump; a non-empty one stops and goes to the orchestrator.
  - Record all three.
- [X] T150 Re-run T015's no-C-reach recipe at the head, with its seeded positive: a scratch `reset_on_logout` line
  in `$M`'s `include/fix/c_api/session.h` must be reported, then restored. It must print nothing at the head (C-5.1,
  C-9.13).
- [X] T151 `.specify/decisions/107-too-low-peer-logout-evidence.md`: Re-run T021's size-pin census at the head. Every hit that covers `Session` is re-read and updated in
  the same commit as T112 (none is expected). The full `-k 0` builds of T168 and T170 confirm no pin was missed.
- [X] T152 `spec/behaviors-and-limitations.md` (the LIVE file), amended in place: "*(Amended <date>, 107:)*", naming
  what each clause said (research decision D7). **B-104-1**:
  - Its title and first sentence become: every received peer Logout that ends the session resets at its reset point,
    after Disconnected, **except** the frame classes of research decision D9's table that get no reset (MsgSeqNum(34)
    missing, unparseable or 0; a refused identity; an unreadable frame; an acceptor's first frame), each with its
    reason. The PossDup-below and stage-1-refused classes reset; they are B-107-1's `fromAdmin` exceptions only.
  - The no-reset list adds a vetoed mark at its acknowledgement or claim, and keeps the failed reset unit's record (104
    RT-4, L-104-2) for every reset point, the claim consumers' included (research decision D7).
  - The reset-point list gains the too-low Logout (D5), the deadline (D8a to D8d), Arm D (D4) and the claiming ending
    (D11a to D11d).
  - The no-reset list names its early endings for every route. "A too-high Logout left unacknowledged" narrows to
    D11f's endings and U-13's silent endings (as ruled by R10).
  - "A Logout in LogonSent on an mTLS session whose identity is not authorised" holds with either knob.
  - The armed route's reset for a 34 of 0 or missing is withdrawn (P-1), and so is LogoutSent's and LogonSent's
    (ruling R13; rows A2, A7).
  - The event sentence names the routes that emit it.
  - Its "Against QuickFIX" sentence keeps DQ-9, DQ-10, DQ-11 and DQ-13, keeps DQ-14 for the checks only, and retires
    DQ-12 (except D11f) and DQ-12a.
- [X] T153 `spec/behaviors-and-limitations.md`, the same live file:
  - **B-103-7**: "The too-high Logout reaches no `fromAdmin`" and "QuickFIX C++ calls `fromAdmin` at receipt; fixpp
    does not (Risk R8)" are retired. It now reaches `fromAdmin` once (at receipt on the mark route), and a rejecting
    one's veto travels to the acknowledgement, where its Reject follows the acknowledging or claiming Logout (I-3,
    confirmed by R10). The row names 103 Risk R8 as lifted by 107's ruling R7.
  - **B-103-10** gains the exception for the peer's own Logout (the receipt of B-104-1).
  - **B-103-14**: unchanged (D10 cites its FIX 4.4 quotation). Record that.
  - **B-103-15**: untouched for a Logout absorbed by W-8. Record that.
- [X] T154 `spec/behaviors-and-limitations.md`, the same live file:
  - **B-105-2**: "The peer's Logout ends the wait at any MsgSeqNum(34) and draws no reply" gains:
    - it is delivered to `fromAdmin` at any number except a PossDup one below NextNumIn, with validation on or off;
    - a rejecting one writes no Reject (R8) and suppresses the reset, and a throw ends with `app_callback_threw`;
    - a 34 missing, unparseable or 0 ends the wait with no event, no `fromAdmin` and no reset.

    Its disclosure "a claimed pending too-high mark's receipt does not reset (contract C-2.8)" narrows to D11f.
  - **B-537-2** gains the receipt for the peer's own Logout at the deadline.
  - **The "## 105" Departures rows**, three of them, as research decision D7 words them: the too-low Logout's row cites FIX-SL
    §4.8.1 and FIX-TC 2(c), strikes "no reset" and adds "`fromAdmin` after the write"; the reply-to-fixpp's-Logout row;
    and the QuickFIX/Go NextNumIn cell ("not advanced").
  - Mirror each Departures change in `specs/105-transport-liveness/spec.md`'s "Departures from QuickFIX", with an
    "*(Amended <date>, 107:)*" marker.
- [X] T155 `specs/104-sequence-reset-fidelity/spec.md` (104's Departures table): DQ-12 is retired except for
  D11f; DQ-12a is retired; DQ-14 keeps "no CompID or SendingTime check" and drops "or `fromAdmin`", and *(ruling R13)*
  its "resets" gains research decision D9's frame classes: those arms read MsgSeqNum(34) and PossDupFlag(43) for the
  reset and `fromAdmin` only, while the frame still ends the wait or the arm. Each row gets an
  "*(Amended <date>, 107:)*" marker. This edit is charged by the line-citation gate; T174 runs `--shift-audit`.
- [X] T156 `spec/behaviors-and-limitations.md`: a new section `## 107 — a received peer Logout that ends the session
  (<date>)`.
  - **B-107-1** states the class and its frame-class table (research decision D9's, row for row: the same classes,
    dispositions and reasons, with E2-upper per R10, and rows D4 and D7 widened per R11), and research decision D10's
    rule. It states the asymmetry that ruling R15(1) accepts and discloses: LogoutSent and LogonSent run no stage 1
    (104 DQ-14), so there a 43=Y Logout at or above NextNumIn is processed as a Logout whatever its OrigSendingTime(122)
    holds (the reset under the knob, `fromAdmin` once), while in Active stage 1 refuses the same bytes (no
    `fromAdmin`). Its grounds: R15(1); R8, which in LogoutSent already bars the Reject that stage 1 would write (FIX 4.4
    Vol. 2 p. 25); and U-9, since in LogonSent the session never became Active. Its pins are T075c's three cells
    (`LogoutSent107.PossDupAtOrAboveNextNumIn_BadOrigSendingTime_FromAdminOnce_Reset` and its two LogonSent twins). It
    states ruling R16's rule for row D11e (no reset after a vetoed mark's claim; at most one Reject per MsgSeqNum) and
    ruling R17's order (a concurrent `close()` may let the peer read EOF before the reset; `close()` returns after it,
    B-104-2). For application authors it states what `fromAdmin` sees per route (contract C-3.6). It cites the
    cells by name and ctest (`session_107_tests` and the re-pinned binaries).
  - Its **Departures from QuickFIX** table has one row per item of research decision D7's list, in final wording:
    - the too-low reply (FIX-SL §4.8.1, FIX-TC 2(c));
    - a throwing `fromAdmin` ends the session (research decision D7's item);
    - `fromAdmin` after fixpp's Logout (R1);
    - a rejecting `fromAdmin` ends the session, with a Reject only where fixpp's Logout was the response (R2, R8);
    - NextNumIn;
    - no SessionStatus(1409) (FR-005, fixpp#734);
    - no `fromAdmin` for a PossDup Logout below NextNumIn, and none processed before the deadline; the row names
      LogoutSent and LogonSent (ruling R13: QuickFIX C++ classifies neither field for a Logout in any state; in LogonSent
      the departure is from C++ and J only, since QuickFIX/Go calls no `fromAdmin` there);
    - Arm D's reset with no `fromAdmin` (row D4; P-3; QuickFIX/J resets nothing). Widened by ruling R11 to "at or
      below NextNumIn, or above it with validation off or a resend outstanding", and naming the half with 122 missing
      or unparseable above NextNumIn with validation off (row D7: fixpp Rejects with 373=1 and stays Active, where
      QuickFIX C++ and Go process the Logout; QuickFIX/J Rejects as fixpp does). The row carries one sentence on the
      knob: above NextNumIn, with validation on and no resend outstanding, the too-high arm runs before stage 1, so the
      same bytes are processed as a Logout and reach `fromAdmin` (rows C4, D9, D10), while with validation off stage 1
      refuses them; ruling R11 chose the FIX-TC 2(g) reading for the validation-off ordering. No separate row;
    - MsgSeqNum(34) of 0 or missing (P-1), in LogoutSent and LogonSent too (ruling R13);
    - a differing BeginString (its pre-existing silent ending filed as fixpp#738, ruling R14);
    - LogonSent (QuickFIX/Go calls none; DQ-9 kept);
    - the bounded recovery, with `fromAdmin` at receipt and the Reject after the claiming Logout (I-3). *(Gate A round
      3, N-3)* A vetoed mark ended by a terminal close, an engine stop, the transport's end or a silent ending never
      gets its Reject, since those endings write nothing (ruling R20), nor does one claimed by a `close(graceful)`
      escalated before its Logout (data-model E-13's D11b row, reading (i)), nor one whose Reject would follow the
      give-up's Logout in flight (reading (ii)) when close's grace runs out after that Logout got its number and the
      force-close leaves the best-effort Reject unwritten, nor one whose claiming Logout never got its number (ruling
      R24 (2), added by ruling R25 and re-keyed by ruling R27: its `toAdmin` threw, its number could not be assigned,
      the replay gate refused it, its build failed, or a timer won before the assignment and the writer never assigned, close's grace before the
      give-up's Logout on reading (ii) included), nor *(ruling R28 (3))* one whose claiming Logout got its number only
      after close's grace ended the wait, since no transport is left, nor *(ruling R36 (5))* one whose Reject the give-up's
      consumer would write after the give-up leaves through `run_liveness_loop`'s catch, nor *(ruling R37 (3))* one claimed by `close(graceful)` through
      the peer's in-sequence Logout (ruling R30 (1)'s route), since close's body runs after the transport is closed.
      QuickFIX C++ writes that Reject when the Logout
      arrives: `Session::verify` calls `fromCallback` outside its try block (Session.cpp:1032), so the rejecting
      `fromAdmin`'s exception leaves `nextLogout`, and `Session::next`'s `IncorrectTagValue` handler calls
      `generateReject` (Session.cpp:1283; `reference-engines/quickfix-cpp` at `v1.16.0`). *(Ruling R28 (2).)* The
      row also names two endings that reset nothing because no Logout got its number, listed with R27's departures
      (the replay gate's refusal and the build failure): a `close(graceful)` escalated before its Logout (reading (i),
      at which no writer runs), and reading (ii)'s force-close, where close's grace runs out before the give-up's
      Logout gets its number and that Logout never gets one;
    - D11f's and U-13's endings keep the numbers;
    - E1 ends the session (R9);
    - with validation off, a PossDup Logout above NextNumIn ends the session as E1 and one below is ignored (R10; the
      engines process both).
  - The **surfaces line** says: C-ABI unchanged at 1.19 (or 1.20 BREAKING-behaviour, per T146), and C++ BREAKING
    (layout): `Session` (the mark's veto, the owed claim reset), with "Migration: a C++ consumer rebuilds", as B-106-6
    states 106's.
  - The closing issue is fixpp#719.
- [X] T157 `spec/behaviors-and-limitations.md`: limitation **L-107-1** (U-10; research decision D7), conditions only, as spec.md's
  Edge Cases state them: with sequence validation on, a peer Logout that arrives while the liveness give-up's Logout is
  being written, and that the give-up's ending absorbs (below NextNumIn without PossDupFlag(43)=Y, or any Logout at the
  gap deadline), gets no `fromAdmin` and no reset, while a Logout at or above NextNumIn at the same moment gets both.
  With validation off none is absorbed (data-model E-12 step 0). The give-up owns the end (105 C-2 W-8; row D14 (iii)). Its follow-up
  issue is filed by the orchestrator: **(orchestrator)** `gh issue create` on the fixpp repo, labelled from
  `gh label list` at creation. Write the number into the row.
- [X] T157a `spec/behaviors-and-limitations.md`: *(Ruling R18; flagged for the owner's review at merge.)* `L-497-1`
  gains condition (7), conditions only, in the form 106 gave condition (6): *Received-Logout endings* (107). The routes
  on which a received peer Logout ends the session (B-107-1's class) are ungated work, at most once per connection,
  like condition (3)'s Logon chain, Reject and resend (544 R-6/R-7); no zero is claimed for the received-Logout ending
  routes (the receipt sub-arm and the owed-reset unit). The row's amendment marker reads "*(Amended <date>, 107:
  condition (7) was added; ruling R18, flagged for the owner's review at merge.)*". No count and no measured reading
  goes into the row: T163c's readings go to the evidence file.
- [X] T158 `spec/behaviors-and-limitations.md`: Close T026: re-run its grep on the edited live file. Every hit must now be amended, retired, new or
  ruled unaffected. Also confirm that fixpp#734 is open (`gh issue view 734`) and is cited by B-107-1's 1409 row.
- [X] T159 Brain pages, PRE-PUSH, in the PR before CI (the late-docs rule):
  - `brain/components/session.md` gains a 107 section: why the class is defined once (R7), why `fromAdmin` comes after
    fixpp's Logout (R1), why no Reject after fixpp's own Logout (R8), the mark's receipt (U-7), the owed claim reset
    (U-8), and what was rejected (each "Alternatives" of research decisions D1 to D11).
  - Its list of documents flags by name the superseded 103, 104 and 105 decisions of research's Supersession table.
  - Re-read `Application::fromAdmin`'s contract comment in `include/fixpp/session/application.hpp` (research decision D6: no
    change owed; record the reading).
  - If T146 bumped the ABI, `brain/components/c-api.md` records C-ABI 1.20.
  - Cite source, not the page.
- [X] T160 Brain checks: `python3 tools/check_brain.py --self-test`, `gate` and `census`, the steps of
  `.github/workflows/brain-freshness.yml`, then the wrapper PARENT
  `research/G19-fix-fpml-iso20022/tools/brain-external-sweep.sh`. Record its non-zero execution count.
- [X] T161 `.specify/decisions/107-too-low-peer-logout-evidence.md`: Supersession close (T027): at the head, run `git grep -n '107 (' -- src include tests` and
  `git grep -n '107 D' -- src include tests`. Read each hit against research's Supersession table (as amended by T001).
  Every row must be named by a comment at the code it changes, and no comment may carry a result. A comment naming a
  supersession that the table lacks goes to the orchestrator.

---

## Phase 13: Polish, verification and mandatory close-out (quickstart §5 to §7)

**Order**:
1. `/simplify`.
2. The static checks.
3. The targeted sanitizer and release lanes.
4. Coverage.
5. MSVC.
6. The ONE full ctest.
7. gcc-release, the whole pytest suite and every buildless Tier 1 step, re-run last.
8. `/speckit-verify`.
9. Gate B.
10. The labelled push, in the final sign-off order.

One build or ctest at a time throughout.

- [X] T162 **(orchestrator)** `/simplify` over the implementation diff. The orchestrator triages the findings, and the
  implementer applies each accepted one, behaviour-neutral, in one commit per item or group. After any change, re-run
  `-L 107` and the touched labels.
- [X] T163 Bench gate (Article VIII §2, §3; quickstart §6). Read the diff of `src/` against T030's hot-path
  list. If no listed function's in-sequence path changed, record "no bench owed", as the plan states. If one did, a
  paired A-B-A-B `on_inbound_frame_bench` run (105 T138's method, path-length-padded base) is owed, and the
  orchestrator is told before T166.
- [X] T163a Allocation reading (plan Constraints; Article VIII §5, XV §1). The instrument exists:
  `tests/alloc_guard/test_093_pump_active_read_alloc_guard.cpp` (ctest `alloc_guard_093_pump_active_read`), a
  TU-local counter of global operator new over `plain_engine_rig`'s real Active read pump. It replaces operator new
  for the whole binary, so the reading is a standalone binary of its own:
  `tests/alloc_guard/test_107_receipt_alloc_guard.cpp`, registered in `tests/alloc_guard/CMakeLists.txt` beside the
  093 entry and under the same two guards: the CMake `if(CMAKE_SYSTEM_NAME STREQUAL "Linux")` block in
  `tests/alloc_guard/CMakeLists.txt`, and the in-source `FIXPP_SANITIZER_REPLACES_NEW` opt-out (ctest
  `alloc_guard_107_receipt` *(proposed)*). Cells
  `Alloc107Receipt.*` *(proposed)*:
  - first the known positive, in `PumpActiveReadAllocGuard.TheCounterCountsAKnownAllocation`'s pattern;
  - then, after a warm-up frame, the counter armed once the peer has written its Logout to the socket and disarmed
    inside `fromAdmin`,
    for the in-sequence Logout (row D1, the reference) and each new route the rig drives (rows D5, E1, E2-upper; C3
    if the rig arms fixpp's wait). Each new route's count must be no greater than row D1's. Every other route that
    gains `fromAdmin` (A2, A3, A7, D8a, D8b, D9, D10 at receipt) calls the same `parse_and_dispatch_` over the same
    inbound parse buffer; each the rig drives is read too, and each it cannot drive is recorded with its reason.

  Record the counts, each route the rig cannot drive with its reason, and the instrument's blind spots: the count is
  compiled out under ASan, TSan and MSan, the binary is not built on Windows, and asio's coroutine frames come from
  `std::aligned_alloc`, which the counter does not see. A count above row D1's goes to the orchestrator before T166.
  This reading is evidence, not a witness: it cannot see the family the sub-arm's frame comes from (plan, Constitution
  Check; Gate A round 1, F-2), and its window ends inside `fromAdmin`, before E-3 step 7's reset tail and the owed
  resets of D11a to D11d (Gate A round 2, N-4). T163c is the route witness (ruling R18) and T163b the per-message
  regression guard.
- [X] T163b The per-message regression guard (plan, Constitution Check, post-design row VIII §5, XV §1; Gate A round
  1, F-2; ruling R18 keeps it beside T163c). In a Linux Release tree on `/mnt/wsl/fixppbuild` at the head (the mallocnesia interceptor registers under
  Release only, `fixpp_add_release_mallocnesia_test` in `tests/alloc_guard/CMakeLists.txt`), run first the known
  positive `alloc_guard_aligned_new_positive_control_mallocnesia` (it must report its `aligned_alloc`), then
  `alloc_guard_544_wa_active_heartbeat_mallocnesia` and `alloc_guard_544_wb_active_app_message_mallocnesia`, which
  must read zero. Re-derive the three names from the CMake file first; a count of 0 tests fails the step. Record the
  tree, the preset, the commit and each result in the evidence file. A non-zero window goes to the orchestrator before
  T166.
- [X] T163c Ruling R18's route witness (plan, Constitution Check, post-design row VIII §5, XV §1; Gate A round 2, F-1).
  In T163b's Linux Release tree, on the 544 run-thread rig (`tests/support/run_thread_engine_rig.hpp`), whose thread
  stays inside one `io_context::run` (544's condition 3), under the mallocnesia interceptor, which sees
  `aligned_alloc`. New file `tests/alloc_guard/test_107_receipt_windows.cpp` *(proposed)*, suite `B107ReceiptWindows`
  *(proposed)*, registered in `tests/alloc_guard/CMakeLists.txt` as one plain ctest entry in a Linux-only block, labelled
  107 *(ruling R45 (2), below: the interceptor's `name|case|entry` form of `_b35_rig_cells` is not used)*.
  - **Cells**, the knob on: row D1 (the peer's in-sequence Logout, the shipped ending: the control); row D5 (Arm B's
    too-low Logout); row D11a (a pending, unvetoed mark claimed by a too-low non-Logout frame through
    `send_ending_logout_`: the owed-reset consumer; it needs the mark's T > 0 and a clock). A cell the rig cannot drive
    is recorded with its reason and goes to the orchestrator.
  - **Warm-up.** Each window follows, on the same scheduler call, one identical ending on an earlier connection, so the
    recycler holds the route's blocks. A cell the rig cannot run twice in one scheduler call is recorded as cold-only
    and goes to the orchestrator; a cold reading is recorded, never asserted.
  - **Window.** Armed once the peer's frame is written to the socket. Closed after the reset unit returns, at the peer
    reader's EOF completion, which follows the reset with no concurrent `close()` (data-model E-3 step 8,
    INV-107-5), so the window also covers the connection's close, which the D1 control shares. The closing callback
    holds the run thread, spinning on an atomic without allocating, until the launcher has disarmed, so nothing after
    it runs inside the window. `onLogout` fires before the reset (E-3 step 6) and is too early. If the EOF completion
    does not run on the rig's thread, or can precede the unit's return, the step stops: a non-allocating test seam
    after `run_receipt_reset_unit_` is a production change, proposed to the orchestrator and not made here.
  - **Post-conditions**, asserted after the rig stops: fA 1, R {1, 1} read from the store, Disconnected, and the
    closing callback ran once. A window that never reached the reset cannot pass.
  - **Known positive**, run first: an arm that plants an over-limit frame at the window's tail (from the closing
    callback, after the unit and before the disarm), in `B35RunThreadWindows.WA_BL_Arm_OverLimitPlant`'s pattern,
    read under the interceptor by hand with the other cells and not registered with `--expect-violation` *(ruling R45
    (2))*. It proves that the window reaches past the reset tail; a positive planted in `fromAdmin` would not.
  - **Reading.** D1 and D5, D11a all zero: recorded; `L-497-1` condition (7) still claims no zero (R18), and registering
    the cells as zero-asserting gates is an orchestrator ruling. D1 and D5, D11a non-zero with the same attributed
    entries: the disclosed condition (7). D1 zero with D5 or D11a non-zero, or an entry in D5 or D11a that D1 lacks: a
    107 regression, to the orchestrator before T166.
  - *(Ruling R45 (2).)* The cold-only readings are accepted. The rig's acceptor serves one connection per registered
    session, so no window follows a warm-up, and no warm or reconnecting rig is built. The per-route bound is asserted by
    T163a's `alloc_guard_107_receipt` in Release. These cells stay registered because they assert the route's
    post-conditions (fA, R, Disconnected, the EOF completion), which makes them route witnesses; their allocation
    counts are recorded in the evidence file, not asserted. The verify record discloses this as a limit of T163c.

  Re-derive the names from the CMake file first; a count of 0 tests fails the step. Record the tree, the preset, the
  commit, and each reading with its attributed entries, in the evidence file.
- [X] T164 clang-format on the touched files only (never `specs/`, never `include/fix/c_api/*.h`):
  `git diff --name-only --diff-filter=d origin/main...HEAD -- src include tests | grep -E '\.(cpp|hpp|h)$' | grep -vE '^include/fix/c_api/' | xargs clang-format --dry-run --Werror`.
  A file whose `origin/main` copy fails with the same count is checked with `--lines` over this branch's hunks.
- [X] T165 clang-tidy, cppcheck (the local 2.22 first on PATH) and IWYU on the touched `src/` and `include/` files
  (Article IX §4). Each new finding against `$B` is fixed or dispositioned. A seeded control must be reported in every
  TU. A TU that cppcheck abandons is not clean.
- [X] T166 `.specify/decisions/107-too-low-peer-logout-evidence.md`: Targeted sanitizer lanes `linux-clang-asan`, `linux-clang-ubsan` and `linux-clang-tsan` (owner rule; Article
  IX §2), over T028's targeted set only. On TSan, the `TooHighLogout107.Claimed*`, `*CloseWaits*` and
  `CloseDuringTheReceipt_*` cells also run with `--repeat until-fail:50` (the owed reset crosses the strand and
  `close()`). A report is a defect until disproven by a reproduction or a client-path analysis. Record each lane's
  entries, test count and skip count.
- [X] T167 `.specify/decisions/107-too-low-peer-logout-evidence.md`: Coverage of added lines (Article IX §1, diff coverage 95/85, no uncovered error path). Use fresh per-binary
  profraw from every binary of the targeted set. Every uncovered added line or branch is tested, or waived with a
  one-line rationale (for example a defensive owed-flag clear that T023 ruled unreachable).
- [X] T168 **(orchestrator)** windows-msvc-debug in PARENT `/mnt/c/temp/fixpp`.
  1. Take `.sandbox-lock` (PARENT `research/G19-fix-fpml-iso20022/msvc-local-build-procedure.md` Step 0). A lock held
     by someone else (W1 in `fixpp-parallel` shares the one sandbox) means stop and ask the owner. Never break it, and
     never build while a Linux build runs.
  2. Build the library and the touched test targets (`session_107_tests`, `session_105_tests`,
     `session_105_seam_tests`, `session_104_tests`, `session_103_tests`, `capi_recovery_liveness_test`, the late-parse
     binary and every other target of T028's set whose sources changed) with `-k 0`, before the first labelled push.
     The allocation readings' binaries (T163a, T163c) are Linux-only by their CMake blocks and are not built here.
  3. Run them targeted. Check new identifiers against the `<windows.h>` macro class (`near`, `far`, `min`, `max`,
     `small`, `ERROR`, `IN`, `OUT`). msvc-asan runs only if a change needs it.
  4. Release the lock.
- [X] T169 ONE full `ctest --preset linux-clang-debug --no-tests=error -j3` (Article XVII §7), the last test run
  before the labelled push.
  - Run it in `$V`: created with `git worktree add --detach` at the head on `/mnt/wsl/fixppbuild`, with a clean
    status, reconfigured with rc 0, every target built `-j5 -k 0`. Never in `$M`.
  - Read the sandbox lock first.
  - Record the count, every failure and its attribution, and the SHA for the PR body's
    `local build: green on linux-clang-debug @ <sha>` line.
  - A late fix after it re-runs only the touched cells. The SHA of the full ctest stays at that run's head.
  - *(Ruling R49 (3).)* The full ctest ran at `13a604c3`, in `$T` (R48 (1)); the 099 W9 re-pin (`a87dcf36`, R49 (1)) is a late fix after it, re-run on its touched binary only (the evidence, "Lane runs (Phase 13)").
- [X] T170 `.specify/decisions/107-too-low-peer-logout-evidence.md`: `linux-gcc-release` `-Werror` build of the library and the touched targets, `ninja -k 0`, with no error
  and no warning. Then run T028's targeted set on it.
- [X] T171 The WHOLE pytest suite, `python3 -m pytest bindings/python/tests`, with the debug tree's module rebuilt.
  Record the passed and skipped counts. The C ABI binding is unchanged, or at 1.20 per T146. Expected: green; under
  1.20 the binding's version pins are those T149 moved (constitution §X.7: every in-repository consumer is updated in
  the same PR).
- [X] T172 Every buildless Tier 1 step, derived from `.github/workflows/tier1.yml` and run locally. These include
  `ci-script-pins` (all its steps), `check-layers`, `co-spawn-closure-audit` (no new `co_spawn` is expected; record
  the diff's `co_spawn` lines) and `ci/pump-census.sh` against `ci/expected-pump-sites.txt`. Also read the diff's added
  lines for `co_spawn`, `mutex` and `replay_gate` (`git diff origin/main...HEAD -- src include`; plan Constraints: no
  new spawned coroutine, mutex or `replay_gate` use) and record each hit. Each must give rc 0, or
  the failure is attributed.
- [X] T173 Comment-claim lint: PARENT `.claude/scripts/check-comment-claims.py --root PARENT/research/G19-fix-fpml-iso20022/library --base origin/main`.
  Read the added runtime strings and inventories by hand.
- [X] T174 Line-citation gate: `python3 tools/check_line_citations.py --range origin/main..HEAD` and
  `--shift-audit origin/main..HEAD`. The feature's own `specs/` bundle and T155's 104 spec edit are charged.
- [X] T175 B&L checks in the parent. Run each with its self-test or a seeded miss first:
  - PARENT `.claude/scripts/check_bl_citations.py`: every cell that a B&L row cites must exist in the head binaries'
    `--gtest_list_tests`;
  - `.claude/scripts/check_bl_delta.py gate --feature 107-too-low-peer-logout`.

  Record the B&L delta for Gate B.
- [ ] T176 **(orchestrator)** `/speckit-verify 107-too-low-peer-logout` (Article XVII §8). Its plan is targeted
  only, plus the ONE full ctest of T169. It writes `.specify/decisions/107-too-low-peer-logout-verify.md`. As the last
  actions before any labelled push, re-run T164, T173, T174, T172 and T175.
- [ ] T177 **(orchestrator)** The PR body, written before the gate labels and before CI runs (an edited body
  re-queues the matrix). It states:
  - C-ABI unchanged at 1.19 with T146's R4 reading, or C-ABI 1.20 BREAKING with its `version.h` entry;
  - the C++ `Session` layout change;
  - the `local build` line (T169);
  - the Gate A outcome (T004) and, after it, the Gate B outcome;
  - the owner-review flags of rulings R1 to R28 and the owner's scope answer;
  - the closing keyword for fixpp#719 **only**. `closingIssuesReferences` is read back: a keyword fires inside a
    negation, in the body and in commit messages, so #734, #738 and L-107-1's issue must not be closed.

  Then the final sign-off order: body → labels in one API call → wait about 2 minutes → push last.
- [ ] T178 **(orchestrator)** `/gate-b` on the PR. Its preconditions are the verify record non-RED, T182 non-failing
  and the B&L delta recorded (T175). Every fixer round re-runs the touched cells only, then T176's last actions.
- [ ] T179 `/mnt/wsl/fixppbuild/fixpp-107-base`, `/mnt/wsl/fixppbuild/fixpp-107-mutants` and
  `/mnt/wsl/fixppbuild/fixpp-107-verify`: remove `$B`, `$M` and `$V` (`git worktree remove`, then
  `git worktree prune`) once every RED reading, mutant and the full ctest of T169 is recorded. Never `fixpp-parallel`,
  never the MSVC sandbox.
- [ ] T180 **(orchestrator, post-merge)** Close-out per `.specify/close-out.md` §1. It writes a `CLAUDE-history.md`
  entry for `107-too-low-peer-logout` (newest first: B126, the PR and squash SHA, fixpp#719 closed, the B-107 rows,
  L-107-1 and its issue, and the C-ABI line). `CLAUDE.md`'s "Last merged FEATURE" line is replaced to name 107, and
  106's line moves to `CLAUDE-history.md` only. Then the post-merge reset of the main checkout, and the purge of the
  merged branch, locally and on the remote.

### Mandatory close-out tasks (ALWAYS emit — Gate-B preconditions, Article XVII §8)

- [X] T181 **Catalogue close-out**: `spec/feature-catalogue.md` and `spec/coverage-index.md`.
  1. Read `spec/feature-catalogue.md` for every OFFICIAL row whose Feature column names 107, or whose subject is
     fixpp#719 or B126: `grep -nE '107-too-low|#719|B126' spec/feature-catalogue.md`, with a seeded row first.
  2. Then read, by subject, the rows of this feature's normative references: FIX-SL §4.8.1 (too low), §4.8.7 (PossDup),
     §4.6 (Logout), §4.5.3 (a missing MsgSeqNum), §4.8.8 Table 3 (the Logon first; a Logout above NextNumIn) and §9.4
     (Reject); FIX-TC 2(c), 2(e), 2(g) and 13(b); FIX 4.4 Vol. 1's SeqNum datatype; FIX 4.4 Vol. 2's Logout and its test
     cases 2(f) and 2(g) (p. 40). These are spec.md's Normative References.
  3. Flip each feature-owned row to `done`, with the PR, its evidence and its `spec/coverage-index.md` entry, or
     record "none owned" after the check.
  4. A row that this feature amends but does not own gets a dated "107 amends this row" note naming B-107-1 and its
     witnesses (cell names checked against the head binaries' `--gtest_list_tests`); its state does not change.
  - *(Done 2026-11-29, `205ba6d3`.)* None owned (the seeded grep and its known positive are in the evidence,
    "T181"); the rows it amends carry the dated note. Re-derive: the grep of step 1, then the rows of step 2.
- [X] T182 **Feature-completeness audit (MUST be the FINAL task)**: against the final head, check that:
  1. every row of this file is `[X]` or carries a waiver rationale (T180 and T179 recorded as pending where the
     merge has not happened);
  2. the traceability tables hold:
     - every FR and SC maps to a landed cell and a landed implementation (the FR/SC table below, re-read cell by cell
       against `--gtest_list_tests`);
     - every changing enumeration row maps to a GREEN cell (the enumeration table);
     - every mutant M1 to M51 maps to a recorded RED or a named ruling;
     - every item of plan.md "Deferred to tasks.md" maps to its task;
     - every contract clause maps to a landed cell or its named instrument;
  3. every feature-owned OFFICIAL catalogue row is `done`, with its `coverage-index.md` entry (T181).

  Record the verdict, 100 % or fully waived, in `.specify/decisions/107-too-low-peer-logout-completeness.md`, with a
  pointer from the verify record's `## Completeness` section.
  - *(Done 2026-11-29, audited at `2db81512`, the code of `a87dcf36`.)* Fully waived: the open rows are T176 to T180, each
    with its rationale in the record; re-run it after any Gate B fix round that changes a cell, a mechanism or a row.

---

## Traceability: enumeration rows → tasks (research's closed enumeration; E2 split by ruling R10)

| Row | Changes? | Cells (RED or re-pin) | Implementation | Mutants / note |
|---|---|---|---|---|
| A1 | no | control `ResetOnLogout104.NotConnectedLogout_NoReset` (T077); parity `AcceptorFirstFrame` (T144) | — | exception, both halves |
| A2 | yes: + fA; frame classes (R13); R15(1) | T075 (`LogonSent107.KnobOn_*`, reject, throw, late parse), T075b, T075c | T080, T080a | M19, M39, M44, M45 |
| A3 | yes: arm S whatever the knob, + fA; frame classes (R13); R15(1) | T075 (`KnobOff_FromAdminOnce_NoReset`), T076, T075b (knob-off guards), T075c | T080, T080a | M19, M44, M45 |
| A4 | yes: gate event with either knob | T076 | T080 | M19 |
| A5 | no | parity `Unreadable` (T144) | — | exception |
| A6 | no | control `LogoutWait105Acceptor.PreActiveTooLowLogon_PeerLogoutEndsWaitNoReset` (T091); `Outside107.PreActiveWait_PeerLogout_NoFromAdmin` (T091a) | — | outside the class |
| A7 | yes: + fA; no Reject (R8); frame classes (R13); R15(1) | T074, T075a, T075c | T079, T080a | M18, M26, M44, M45 |
| B1 | no | parity `IdentityRefused` (T144) | — | exception; BeginString departure in T156; the silent ending is fixpp#738 (R14) |
| B2 | no | control `OneMsgType101.W101_32_NonFixt_5ThenD_Reject14_NotLoggedOut` (`session_101_tests`; T091) | — | outside the class |
| B2a | no | control `Outside107.B2a_ValidateRefusedLogoutAtTheGapDeadline_DeadlineEndingNoFromAdminNoReset` (`session_107_tests`; ruling R30 (5); written in Phase 2) | — | outside the class (the gap deadline ends the session) |
| B3 | no | parity `Unreadable` | — | exception |
| C1 | yes: no Reject (R8) | T062 (`Armed107.AtNextNumIn_FromAdminRejects_NoReject_NoReset`), T061 | T065, T128 | M25 |
| C2 | no | control `LogoutWait105Direct.PeerLogoutAtNextNumIn_CheckInboundRefuses_NotDelivered` (T091) | — | exception |
| C3 | yes: + fA; no Reject | T061, T062 | T065 | M11, M15 |
| C4 | yes: + fA | T061, T062 (`Armed107.Above_FromAdminOnce`) | T065 | M11 |
| C5 | no (fA 0 kept) | control `LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait` (T061, T091) | — | M14, M7 |
| C6 | yes: reset and event withdrawn | T090 | T095 | M23, M17 |
| C7 | yes: + fA | T062 (`Armed107.ValidationOff_FromAdminOnce`) | T065 | M11 |
| D1 | no | controls T126; T107a's connection-2 reading (a row D1 in-sequence Logout after a vetoed mark's silent ending and in-place reconnect, R20) | (T128 keeps R2 here) | M28, M50 (b) |
| D2 | no | [guard] `Outside107.PossDupLogoutAtNextNumIn_NoOrigSendingTime_RejectConsumedStaysActive` (T091a) | — | outside; M43 arm (b) |
| D3 | no | controls via T017 hits (T091) | — | exception |
| D4 | yes: + ev, D, R; no fA | T086, T087 (with, above NextNumIn and a resend outstanding, `ArmD107.AboveNextNumIn_ResendOutstanding_RejectLogoutReset_NoFromAdmin`); the validation-off half above NextNumIn (R11): T134 (`ValidationOff107.PossDupLogoutAbove_LateOrigSendingTime_RejectLogoutReset_NoFromAdmin`) | T093 | M24, M43 |
| D5 | yes: + ev, fA, D, R; a claimed mark's veto read (R19) | T035, T036, T037, T038, T039, T040; T106a (with a mark) | T042, T043, T044; T112 (R19) | M1–M8, M10, M40, M49 |
| D6 | no | control `Outside107.PossDupLogoutBelow_ValidOrigSendingTime_IgnoredStaysActive` (T091a) | — | outside; departure in T156 |
| D7 | no | validation on: [guard] `Outside107.PossDupLogoutBelow_NoOrigSendingTime_RejectStaysActive` and, above NextNumIn with a resend outstanding, [guard] `Outside107.PossDupLogoutAbove_ResendOutstanding_NoOrigSendingTime_RejectStaysActive` (T091a); validation off, above NextNumIn (R11): [guard] `ValidationOff107.PossDupLogoutAbove_NoOrigSendingTime_RejectStaysActive` (T134), the control of that half | — | outside; M43; departure in T156 (R11) |
| D8a | yes: + ev, fA, D, R; a claimed mark's veto read (R19) | T059, T060; T106a (with a mark, vetoed) | T064; T112 (R19) | M9, M49 |
| D8b | yes: + ev, fA, R; with a mark pending no fA, the veto read (R19) | T059, T060; T106a (with a mark); T094a (43=Y, R34 (1)) | T064; T112 (R19); T094a | M13, M49, M52 |
| D8c | yes: + ev, D, R; no fA | T088 (with RC#1's arm, R34 (2)) | T094 | M16 (arms at Arm C's and RC#1's calls) |
| D8d | yes: + ev, D, R; no fA | T089 | T094 | M12 |
| D9 | yes: + fA; R8 Reject rule | T101, T125 (in-flight arm) | T110, T128 | M20, M27, M28 |
| D10 | yes: + fA at receipt; veto | T102, T104 | T111 | M29, M30, M32, M34 |
| D11a | yes: + R unless vetoed | T105, T106; T106b (R28's late-assignment cell; R36 (3)'s pair, R37 (4)); T106c (R23; R27's build-failure cell, conditional); T106d (R24 (2)) | T112 | M21, M34, M35, M51 |
| D11b | yes: + R unless vetoed | T105 (R25: unanswered, phase 1's deadline; R26: the witness grace), T106; T106b (the escalation readings; R27's replay-gate and force-close cells; R30 (1)'s cell and its vetoed twin, R37 (3) and (4)); T106d (R24 (1); R25's vetoed twin; R26's reading-(ii) twin) | T112 | M21, M34, M51 |
| D11c | yes: + R unless vetoed | T105, T106; T106c (R23); T106d (R25's vetoed twin) | T112 | M21, M34, M51 |
| D11d | yes: + R unless vetoed | T105, T106; T106d (the writer-error exits on the give-up's Logout in flight, through the seqnum lock holder) | T112 | M21, M34, M51 |
| D11e | yes (R16): the claim reads the veto; at most one Reject per MsgSeqNum; fA counts twice | T104 (rename `…_OneAckFromAdminTwice`), T106 (`ClaimedByInSequenceLogout_Vetoed_*`) | T111, T112 | M32, M47 |
| D11f | numbers no; fA at receipt yes; the same outcome vetoed and unvetoed (R20) | T107 (incl. controls); T107a (R20) | T112 (clears; no veto read, R20) | M22, M50 |
| D12 | no (pinned); at the gap deadline D8b's ending with no fA (R19) | T103; T106a (at the deadline) | T111; T112 (R19) | M31, M49 |
| D13 | no | control `TooHighLogout107.LogoutWhileTheBoundAcks_Drained_NoSecondFromAdmin` (T108a) | — | outside the class |
| D14 (i, ii) | yes: no Reject (R8) | T125; for (ii), T128a *(ruling R32 (3))* | T128 | M27 |
| D14 (iii) | no | control 105 `Absorb` cells (T126) | — | L-107-1 (T157) |
| D15 | yes: no Reject; fA and R as Active | T125 | T128 | M27 |
| E1 | yes: the session ends | T132 | T138 | M36, M37 |
| E2-upper | yes (R10, U-14) | T134 (`ValidationOff107.PossDupLogoutAbove_EndsAndResets`); the bytes stage 1 refuses are rows D4 and D7 (R11; T135 settled) | T138 | M41, M43 |
| E2-lower | no | T133 [guard] | — | M38 |
| F1 | yes: + fA, R; no write, no ev, `onLogout` 0 (Gate A round 1) | T040 (`TooLowPeerLogout107.LogonReceived_TooLowLogout_FromAdminOnce_Resets`, on the 104 LogonReceived rig, T025); T128a, the rejecting variant *(ruling R32 (3); RED under M27)* | T043 | M46, M48 |
| U-13 (no row; R10) | numbers no | T107 (`SilentEndingWhilePending_*`, J_ control); T107a (the stale-veto pair, R20) | T112 | M42, M50 |

## Traceability: FR/SC → tasks

| Requirement | Cells | Implementation | Mutants / instrument |
|---|---|---|---|
| FR-001 (the reply kept) | T035, T056 | T043 | M40; controls T057 |
| FR-002 (event; reset under the knob) | T036, T037 | T043, T033 | M1, M8 |
| FR-003 (NextNumIn not advanced) | T036, T035 | T043 | — |
| FR-004 (fromAdmin, its endings) | T037, T038 | T043 | M2, M3, M4, M5 |
| FR-005 (no 1409) | T056 | — | T156, T158 (fixpp#734) |
| FR-006 (routes outside the class unchanged) | T077, T091, T091a, T108a, T126, T136, T133, T134 (R11's D7 half), T107, T108, T057; T106a (D12 at the gap deadline, R19); T107a (R20) | — | M7, M22, M38, M43, M49, M50 |
| FR-007 (B&L) | — | T152, T153, T154, T155, T156, T157, T157a (R18) | T026, T158, T175 |
| FR-008 (too-high at the deadline) | T059, T060; T106a (a mark pending, R19) | T064, T112 | M13, M49 |
| FR-009 (armed wait) | T061, T062, T090 | T065, T095 | M11, M14, M15, M17, M23 |
| FR-010 (the class) | every story phase; T144 | Phases 3 to 10 | T145 |
| FR-011 (no Reject after own Logout) | T062, T074, T125 | T128 | M25, M26, M27, M28 |
| FR-012 (frame-class exceptions) | T086, T087, T088, T089, T090, T075a, T075b (R13), T075c (R15(1)), T144 | T093, T094, T095, T080a | M12, M16, M23, M24, M44, M45 |
| FR-013 (the too-high Logout) | T101, T102, T103, T104, T105, T106 (with R16's D11e cells), T106a (R19), T106b, T106c (R23), T106d (R24, R25), R27's re-keyed cells in T106b to T106d, T107, T107a (R20) | T110, T111, T112, T113a, T145 | M20, M21, M22, M29 to M32, M34, M35, M42, M47, M49 to M51 |
| FR-014 (validation off; R11) | T132, T134, T133 | T138, T093 | M36, M37, M38, M41, M43 |
| FR-015 (LogonSent reject) | T075 | T080 | M39 |
| SC-001 (reset on every knob route) | T036, T040 (TOML), T059 | US1, US3 | M1 |
| SC-002 (parity) | T062 (`ArmedAndUnarmed_SameNumbers`), T144 | Phases 3 to 10 | M1, M2, M11, M18 under T144 |
| SC-003 (wire unchanged; C) | T056, T057 | — | M40; R4 T029, T146 |
| SC-004 (kept behaviours; re-pins) | all [control] tasks; all re-pin tasks | — | T169 |
| Ruling R4 (C-ABI edge) | T029, T146 | T147, T148, T149 (conditional) | T150 |
| Session layout (R9) | T021 | T112 | T151, T168, T170 |
| Plan Constitution Check VIII §5, XV §1 (544 R-6/R-7; ruling R18, Gate A round 2) | T163c (the route witness), T163b (the per-message regression guard), T163a (evidence) | T033 (the macro), T157a (`L-497-1` condition (7)) | T163c's tail-planted known positive; T163b's `alloc_guard_aligned_new_positive_control_mallocnesia`; T163a's known-positive arm |
| Supersession | — | T044, T064, T065, T079, T080, T110, T112, T138 | T027, T161 |

## Traceability: mutants → tasks

| Mutant | Task | Mutant | Task | Mutant | Task |
|---|---|---|---|---|---|
| M1 | T046 | M15 | T071 | M29 | T117 |
| M2 | T047 | M16 | T098 | M30 | T118 |
| M3 | T048 | M17 | T072 | M31 | T119 |
| M4 | T049 | M18 | T082 | M32 | T120 |
| M5 | T050 | M19 | T083 | M33 *(no cell by construction, R23)* | T121 |
| M6 | T051 | M20 | T114 | M34 | T122 |
| M7 | T052 | M21 | T115 | M35 | T123 |
| M8 | T053 | M22 | T116 | M36 | T140 |
| M9 | T067 | M23 | T099 | M37 | T141 |
| M10 | T054 | M24 | T100 | M38 (re-aimed, R10) | T142 |
| M11 | T069 | M25 | T073 | M39 | T085 |
| M12 | T097 | M26 | T084 | M40 *(proposed)* | T058 |
| M13 | T068 | M27 | T130 | M41 *(proposed, R10)* | T143 |
| M14 | T070 | M28 | T131 | M42 *(proposed, R10)* | T124 |
| | | | | M43 *(proposed, R11)* | T143a |
| | | | | M44 *(proposed, R13)* | T085a |
| | | | | M45 *(proposed, R15(1))* | T085b |
| | | | | M46 *(proposed, row F1)* | T054a |
| | | | | M47 *(proposed, R16)* | T122a |
| | | | | M48 *(proposed, row F1's event)* | T054b |
| | | | | M49 *(proposed, R19)* | T122b |
| | | | | M50 *(proposed, R20)* | T122c |
| | | | | M51 *(proposed, R23; arms (a) to (g): (c) and (d) R24, (d) widened by R25 and R26, every arm re-keyed, (e) replaced and (f) added by R27, (g) R28, widened by R30 (1); arm (b) retired, no cell by construction)* | T122d |
| | | | | M52 *(proposed, R34 (1))* | T094a |

## Traceability: plan.md "Deferred to tasks.md" → tasks

| Deferred item | Task |
|---|---|
| quickstart §1's census, each hit dispositioned | T010 to T030; T016's enumeration map |
| ~~the knob-off arm's control cell~~ (withdrawn by R9) | T014 confirms none; E1 cells T132 |
| `DirectRig`'s knob setting | T024 → T035, T086 |
| quickstart §1's C-reachable edge check (R4), unarmed and armed (and R7/R9's routes) | T029, T146, conditional T147 to T149 |
| research decision D8's re-pins (105 T143b, 105 T143c and 105 T042 cells and helpers), each RED first | T032, T035, T059, T061 |
| the class re-pins, new cells and the SC-002 parity cells | Phases 6 to 11; T144 |
| the enumeration's recipe re-run on the tasks base | T016 (base), T145 (head) |
| U-8's mechanism, a cell per claim site with its vetoed twin; U-7's receipt cells | T105, T106, T106b, T102, T111, T112; T107a (R20); T106c (R23); T106d (R24, R25, R26) |
| the size-pin census (Session layout) | T021, T151 |
| U-13 and U-14, once ruled | ruled by R10: U-13 T023, T107, T124; U-14 T134, T143; bundle T001. The stage-1-refused frame, ruled by R11: T134, T135 (the confirming re-read), T143a; bundle T001a |

## Traceability: contract clauses → tasks

| Clause | Cells | Implementation / instrument |
|---|---|---|
| C-1.1 to C-1.3 | T035, T056, T059 | T043, T064 |
| C-1.4 | T038 | T043 |
| C-1.5 | T039 | T043 |
| C-2.1 to C-2.3 | T036, T039 | T043, T033 |
| C-2.4 | T062 (`ArmedAndUnarmed_SameNumbers`) | T065 |
| C-2.5 | T040 (`CloseDuringTheReceipt_*`) | T043 |
| C-3.1 to C-3.5 | T037, T038 | T043 |
| C-3.6 | T037, T062, T074, T075, T102, T040 (row F1; M48) | T043, T065, T079, T080, T111 |
| C-4.1 to C-4.5 | the [control] tasks; C-4.1's R11 half: T134 | — |
| C-5.1, C-5.2 | T015, T150, T029 and T146 (R4's two branches, with the reach witness) | T156 surfaces line; conditional T147 to T149 |
| C-6 (no new code or record) | — | T173, review at T178 |
| C-7 | — | T156 Departures table, T154 |
| C-8.5 | T126 (D14 (iii)) | T157 |
| C-9.1 | T059, T060 | T064 |
| C-9.2 | T061, T062, T090 | T065, T095 |
| C-9.3, C-9.10, C-9.13 | T029, T146 | conditional T147 to T149 |
| C-9.4 | T074, T075a, T075c | T079, T080a |
| C-9.5 | T075, T076, T075b, T075c | T080, T080a |
| C-9.6 | T101, T102, T103, T105, T106a (R19) | T110, T111, T112 |
| C-9.7 | T086, T087, T088, T089, T090, T134 (R11), T075a, T075b (R13), T075c (R15(1)) | T093, T094, T095, T080a |
| C-9.8 | T062, T074, T125 | T128 |
| C-9.9 | T144 | — |
| C-9.11 | T132, T134 | T138 |
| C-9.12 | T106 (with R16's D11e cells), T106a (R19), T106b, T106c (R23), T106d (R24, R25, R26), T102, T107, T107a (R20) | T112, T113a |

## Dependencies and execution order

**Before the stories**
- **Phase 0 (orchestrator)**: T001 → T001a → T002 → T003 → T001b → T002 (re-run) → T004 (loop instance 1: rounds 1 to 3, the rewrite cap at round 3; R20 and R21; the R20 pass; T002 re-run 4 and its remediation; then a fresh loop instance with a targeted round 1) → T005. Gate A converged blocks Phase 1.
- **Phases**: 1 → 2 → 3 (US1) → 4 (US2) → 5 (US3) → 6 to 11 (US4 a to f) → 12 → 13.

**The stories, in order**
- Every story phase edits `src/session/session.cpp`, so they run in order, never in parallel.
- US2 reads US1's sub-arm.
- US3 reuses US1's predicate and sub-arm.
- US4's parts:
  - Part b (the deadline's PossDup frames) follows US3's deadline site.
  - Part c follows US1 (the sub-arm and its claim, data-model E-13's sub-arm row; D11a is `send_ending_logout_`'s
    claim) and T033's macro.
  - Parts c and e read the R8 predicate that US3 introduces (T065). Part d widens it (T128), so the
    in-flight cells of rows D9, D14 and D15 are all part d's (T125).
  - Part e follows part d.
  - Part f (parity) follows every other part.

**Within each phase**
- Cells → RED reading on `$B` → implementation → green run → commit `H<n>` → mutants at `H<n>`.

**Phases 12 and 13**
- Phase 12 follows `H8`.
- T146 decides whether T147 to T149 run.
- In Phase 13, T162 runs first and T169 is the last test run.
- T176 runs after T162 to T175, and T177 before the labels.
- T178 runs after the labels.
- T179 precedes T181, T180 is post-merge, and T181 → T182 run last.

### Parallel opportunities

- Phase 1: the censuses T010 to T028 and T030 are read-only and run in parallel.
- Within a story phase, cells in different files: for example T035 (`test_105_logout_wait.cpp`) beside T036 to T040
  (`test_107_too_low_peer_logout.cpp`), and T076 (`test_104_reset_on_logout.cpp`) beside T074 and T075.
- Phase 12: T147, T148 and T159 touch different files. The B&L tasks share one file and run in order.
- Phase 13: the read-only checks T173, T174, T175 and T163. No two builds ever run at once.

## Implementation strategy

- **MVP = US1** (Phases 1 to 3): fixpp#719's observable defect, the too-low peer Logout's reset and callback. It is a
  checkpoint, not a shippable state: by the owner's "107 - 1", the whole class ships in one PR.
- **Then** US2 (the reply guard), US3 (R5's routes), US4 parts a to f (R7 to R10's class, in enumeration order), the
  surfaces and records, and Polish.
- **Who executes.** A `phase-implementer` agent runs the implementer's tasks, one phase per invocation, each ending at
  its commit (`H0` to `H8`). The orchestrator runs the tasks marked (orchestrator), reviews every RED reading and mutant
  table before the next phase, and holds the MSVC sandbox lock.
- **Before any labelled push**: T176's last actions re-run, then the final sign-off order (body, labels, wait, push
  last).
