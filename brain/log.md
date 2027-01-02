---
type: Log
title: SecondBrain change log
status: stable
---

# Log

- **2027-01-02 — 109 (PR #789): `failure-classes.md` class 4 gains a form (owner-approved, S3c-R68).** A public sentence about behaviour is checked against every case the code tells apart, and the rule is stated once, with every other text pointing to it. The parent half is in `.claude/agents/phase-implementer.md`. This lands on `main` after the merge, docs only, outside Gate B's reviewed range.
- **2027-01-02 — lane W3, PR 1 (PR #788, squash `bc0fe47a`): `failure-classes.md` classes 4 and 10 gain a form each (owner-approved close-out row 15, W3-R25).** Class 4: what two functions did before a change is described per function, never in one sentence. Class 10: a limit on a cost needs a worst case for every part of the code that uses it. The parent half is in `.claude/agents/phase-implementer.md`. This lands on `main` after the merge, docs only, outside Gate B's reviewed range.
- **2027-01-01 — 109-active-refusal-endings, Phase 11 (tasks.md T060), rides 109's PR.** `components/session.md` gains a 109
  section (one absorbing place, the advance rule and why the resend flag is not it, the rejected rules, and the
  superseded documents flagged in place); `components/inbound-message-path.md` the steps 109 adds to the guard order and
  the scan's presence bit; `components/graceful-logout.md` the absorption during the close's Logout;
  `components/session-liveness-and-reconnect.md` flags 105's TestReqID(112) rule; `components/c-api.md`,
  `components/config.md` and `components/python-api.md` the switch. `failure-classes.md` class 27 marks the member 109
  removes as history.

- **2026-12-31 — lane W3, PR 1 (fixpp#650, #676, #677, #763, #751), rides that PR.** `components/dictionary.md` gains "Limits on a
  dictionary load" (the decisions, the rejected alternatives, the superseded records flagged in place) and marks what 098 and 102
  left open as closed; `components/wire.md`'s D-667-1 bullet points to `L-751-1`; `components/c-api.md` gains a C-ABI 1.22 section.
- **2026-12-04 — 108 (PR #776, squash `cbbcfd42`): `failure-classes.md` gains machine-readable `scan` blocks on classes 1, 4, 13, 15 and 23–29, and `tools/check_failure_class_scans.py` runs them over a diff's added lines (S-R100 (1), S-R101).** No new class. `/speckit-verify`'s Step K, which runs the tool, lives in the parent skill. The blocks and the tool rode PR #776 and Gate B reviewed them; only this log line lands on `main` after the merge.
- **2026-12-04 — lane W2 (PR #768, squash `7c65aa29`): `failure-classes.md` class 4 gains a form (owner-approved close-out row 15).** A change to a store is declared for its readers, not for the keys whose content moved; the cure derives the condition from the deleted code, writes one mechanism sentence, and checks every entry point that reads the store. A form of class 4, beside its narrowing form, because the parent half names that class. The parent half is in `.claude/agents/phase-implementer.md` ("Declaring a moved contract"). This lands on `main` after the merge, docs only, outside Gate B's reviewed range.

- **2026-12-03 — 108, the held half of T148 (S-R82), rides 108's PR.** `components/c-api.md` gains a C-ABI 1.21 section (why
  BREAKING, what a C session cannot reach, the gate files); W2's 1.20 section is merged unchanged.

- **2026-12-03 — 108-inbound-refusal-reasons, Phase 16 (tasks.md T148), rides 108's PR.** `components/session.md` gains a 108
  section (the class, the Reject's shape rule, the identity answers, the rejected alternatives of D1, D6 and D8, and the
  superseded documents flagged in place, the dated 563-564 and 536-537-538 notes among them);
  `components/inbound-message-path.md` the guard order and the scan's empty-value record, and `L-509-1`'s rejected
  alternative marked superseded; `components/wire.md` the per-field order and the format slot; `components/errors.md` the
  new slot under rules 2 and 4; `components/config.md` the 1409 key. `components/quickfix-compat.md` is unchanged: the
  departures table is B&L's, and the session page points to it.

- **2026-11-30 — 107 (PR #746, squash `07346d11`): `failure-classes.md` gains classes 30–33 (owner-approved close-out row 15).** They are a rig that reads a store it did not write (an empty store reads as a reset), a mutant named by its site but not that site's other mutant, a census scoped to a named set or keyword, and a name check against merged lists. The parent half is in `.claude/agents/phase-implementer.md` ("Four instrument forms from 107"). These land on `main` after the merge, docs only, outside Gate B's reviewed range.
- **2026-11-29 — lane W1 (PR #739, squash `38f392f2`), the library half of its close-out: `failure-classes.md` class 24 is
  widened.** Its scan becomes the W1 note's trait recipe (`.specify/688-707-559-wire-headroom-token.md` §2.2: the union of
  the `friend` list and the name scan, then one TU evaluating the traits, with its self-check); its form gains the
  implicit-lifetime clause and the `std::expected` / `std::make_shared` forwarding variant; its instances gain
  `group_writer_token` (D-707-1) and `dict::detail::snapshot_key` (D-707-2). Owner-approved 2026-11-28 ("yes for
  both", W1 R-W1-5 F4); the parent half is in `.claude/agents/phase-implementer.md`. Rides 107's PR.

- **2026-11-27 — 106 close-out, row 15: class 28 narrowed.** Its strace test now reads `epoll_wait` (is there a reactor)
  as the rig's signature, and a `timerfd_settime` difference left with the reactor in both arms as the change's own timer
  queue, as 106's read-pump case shows.

- **2026-11-27 — 106-logon-guards-write-bounds close-out (PR #725), row 15: `failure-classes.md` gains class 28, the
  first asio timer or I/O object on an io_context starts its reactor, and changes what every poll costs (a bench arm with
  no reactor is not comparable; strace both arms), and class 29, a new "one ending wins" arbitration makes its loser
  skip what the base did, not only what the arbitration owns (a lost claim skips the loser's own record, never a base
  reply or close).** Owner-approved 2026-11-27 from the Gate B record's anti-pattern candidates, as new classes;
  rulings R19, R21 and R22 in the 106 spec's Clarifications.

- **2026-11-25 — 105-transport-liveness close-out (PR #720), row 15: `failure-classes.md` gains class 26, a close
  that is orderly on one platform resets the connection on another (Windows RST with a pending read; shut down the send
  side first), and class 27, a member keyed to one connection is reset or seeded on every path that starts a
  connection, before its first consumer there, or leaks into the next connection (`begin_connection_()` is the default
  place; `pending_test_req_id_`).** Owner-approved 2026-11-25 from the
  Gate B record's anti-pattern candidates, as new classes; class 27's rule narrowed at Gate B round 3 to every
  connection-start path rather than the helper alone.

- **2026-11-25 — 105-transport-liveness, T141a and Gate B round 2: `components/transport.md` gains the plain
  transport's close (the send side shut down before the close, `B-105-9`); `components/session-liveness-and-reconnect.md`
  flags its TestReqID(112) invariant in place as superseded by 105 (contract C-5.4, `B-105-5`).**

- **2026-11-24 — 105-transport-liveness, Phase 10 (tasks.md T125, T126): `failure-classes.md` gains class 25, a
  platform header's macro rewrites an identifier only on the platform that defines it** (the `<windows.h>` macro
  identifiers; trigger and procedure, the brain half of the parent's phase-implementer entry). `components/session.md`,
  `components/session-liveness-and-reconnect.md` and `components/engine-accept-path.md` gain 105's decisions and
  supersessions, each citing source.

- **2026-11-20 — 104-sequence-reset-fidelity close-out (PR #706), row 15: `failure-classes.md` gains class 24, a
  passkey that is trivially copyable restricts nothing.** `SeqnumManager::freeze_key` could be forged with
  `std::bit_cast`. The fix is a user-provided private copy constructor, plus `static_assert`s that are proven able to
  fire, and records that state the key's conditions instead of enumerating escape routes. Owner-approved 2026-11-20
  from the Gate B record's anti-pattern candidate, as a new class. #707 is the sibling instance.
- **2026-11-17 — 103-resend-logon-reset-fidelity close-out (PR #698), row 15: `failure-classes.md` gains class 23, a
  reference published for a window must be withdrawn on every exit, unwinding included.** The too-high Logout bound
  published a wake capturing a frame local; its exception exit left it dangling, and an unconditional clearer would
  have written into a destroyed Session. The fix is an unwinding-only clearer declared after the referent, with a
  fail-closed handler and throw-inside-the-window cells. Owner-approved 2026-11-17 from the Gate B record's
  anti-pattern candidate, as a new class.
- **2026-11-17 — 103-resend-logon-reset-fidelity, Gate B round 1: the too-high Logout bound's exception
  exit.** `components/session.md`'s 103 section gains the decision that an exception reaching the bound's
  handler ends it closed (no mark left, `Disconnected`), with a frame-local wake clearer and a
  parameter-owned join hold, and names what was not taken.
- **2026-11-16 — 103-resend-logon-reset-fidelity, `/speckit-verify` (Step 10b): the crossing and the strict
  refusal's superseded ending.** `components/session.md`'s 103 section gains two decisions made after its
  last edit: a too-high Logout while the session is itself ending is acknowledged at once, with no bound
  (FR-021a, `B-103-15`); and a strict refusal superseded by a completed `close()` returns success, by a
  site-local predicate rather than the shared `logon_arm_superseded_` (`B-103-3`). Each names what was not
  taken.
- **2026-11-15 — PR #690 (records pass row 8 + fixpp#652), Gate B close-out: `failure-classes.md` gains two
  forms.** Class 10 gains "a symbol in an installed, non-`detail` header is public C++ API, whatever its contract
  tier or caller count" (F1: a removal filed as "dead internal helper"; B-652-1). Class 1 gains "a round-trip that
  seeds every field of a category with the same value cannot see a swap within that category" (F2/F3: the v42 and
  077 builder round-trips). Owner-approved 2026-11-15 from the Gate B record's anti-pattern candidates.
- **2026-11-14 — 102-dict-width-multichar-type close-out (PR #680), row 15: `failure-classes.md` class 14 gains a form, a stale-restatement sweep keyed on the new wording.** Owner-approved anti-pattern from 102's Gate B (rounds 1 and 2); the same rule is in the parent's `.claude/agents/phase-implementer.md`. Landed on 103's branch so Gate B reviews it.
- **2026-11-11 — 100-wire-group-read-integrity, `/speckit-verify` (Step 10b): decision links only.** `components/c-api.md`, `components/inbound-message-path.md` and `components/session.md` already name 100 in their bodies (each a "Superseded by 100" note); each gains its Gate A record in `refs_external`, as `brain_link_decisions.py --parent <parent root>` proposed. No page states the T071 signature change (B-100-7): a grep of `brain/` for `dict_hooks` passed or held by value finds none, the same grep finding other "by value" lines.
- **2026-11-05 — 099-fixt-appl-version-validation, `/speckit-verify` (Step 10b): a FIXT session reads each message with
  that message's dictionary.** `components/session.md` gains the section with what was decided (two dictionaries chosen
  per frame, one route per table, a shared `fixt_route_set` built in `Engine::start()`), what was rejected, and which
  records 099 supersedes, flagged and not edited; `components/dictionary.md`, `c-api.md`, `config.md` and
  `python-api.md` follow. `config.md` and `python-api.md` cite the 099 Gate A record.

- **2026-11-03 — 098-dialect-overlay close-out (PR #656): `failure-classes.md` gains class 22, a dependency's
  convenience overload that discards a failure result.** pugixml's named mutators drop `set_name`'s result,
  so a failed allocation left a nameless node and the splice reported success; the fix routes all splice
  mutation through checked helpers, proven by pugixml allocator injection. Owner-approved 2026-11-03 from
  the Gate B record's anti-pattern candidate.
- **2026-10-31 — fixpp#602 + #640 (B61), Gate B close-out: `failure-classes.md` class 1 gains the two-timer
  pump-step witness form (PR #648).**
- **2026-10-31 — fixpp#602 + #640 (B61), pre-push: FileStore setup waits are bounded by completion.**
  `components/test.md` gains the section "When the window must stay, a slow FileStore setup must not fail it
  (#602, #640 — B61)": the measured cause (B&L `L-602-1`), the shared `run_window_or_wait_until_ready`
  helper, why only setup waits get a budget, why an early-returning window stays a failure, and what was
  rejected. No earlier document is superseded: the B24 section's "widening the window is rejected" still holds.

- **2026-10-30 — 097-fix-latest-applverid-10, `/speckit-verify` (Step 10b): FIX Latest is ApplVerID 10.**
  `components/dictionary.md` gains the section "FIX Latest is ApplVerID 10 (097)". In place, it flags the
  frozen 074, 076 and 080 records and the `2c-codegen` notes that 097 superseded, and it links 097's Gate A
  record. The facts were checked against source: `application_version::vlatest` ↔ wire `"10"`, its own
  registry slot, and 097's one-way fallback.
- **2026-10-29 — 096-fix-latest-tail-evidence close-out (PR #638): class 1 gains a static-analyzer form.**
  `failure-classes.md` class 1 adds *a translation unit the tool gave up on, reported as clean*: cppcheck
  aborts a whole TU (`internalAstError`) on a braced-init designated-initializer value inside a gtest macro
  and reports nothing for it. The procedure is seeded controls in the TU, before and after the construct,
  and hoisting the value into a named `const`. Owner-approved 2026-10-28 from the Gate B record's
  anti-pattern candidate.
- **2026-10-28 — 096-fix-latest-tail-evidence, pre-push (pipeline step 15a): the tail-row witness
  machinery.** `components/test.md` gains a section on 095/096's offline tail witnesses: the frozen
  walker in `tests/support/tail_rows_witness.hpp` (a byte-exact move, so a new helper goes in a new
  header), the shared tail table and census checks in `tests/support/tail_rows_096.hpp`, why the
  vlatest `OrchestraWalker` is deliberately not the Orchestra loader, the differential's asserted
  known positive, the vlatest `<count>=0` trap, and clang-tidy's header filter excluding
  `tests/support`. `components/dictionary.md` records that the 096 data-model restates the Orchestra
  loader's delimiter rule as a description to verify, not a decision.
- **2026-10-27 — B57 (fixpp#624, #611, #599, #632, #635): the FileStore offload's completion, error
  arms, reset throw, duplicate record and committed end.** `components/message-store-quiescence.md`
  gains: D-624-1, the offload's caller waiting for the job's last touch, with a table flagging the
  documents that still describe the nested `co_spawn` (035's research, data-model, plan and CHK010;
  the 563 note's §2.6; `message_store.hpp`'s `store` comment), none edited, and `B-035-1` amended;
  D-599-1's thrown-failure catch in the FileStore reset section; and pointers to D-632-1 (the index
  keeps the last record of a number) and D-635-1 (a failed write restores the log's committed end).
  The design is `.specify/624-offload-completion-lifetime.md` §3 to §9.
- **2026-10-23 — 094-v1-tier0-bookkeeping close-out (PR #620): class 1 gains a status-witness form.**
  `failure-classes.md` class 1 adds *a `done` row witnessed by its precondition, not its property*:
  a presence check for a value claim, or a sample or same-loader oracle for a completeness claim,
  cannot fail on the property the row claims. Filed under class 1, not 12: the witness cannot report
  the bad answer, where class 12 reports a true answer two populations share. Owner-approved
  2026-10-23 from the Gate B record's anti-pattern candidate.
- **2026-10-20 — B28 (fixpp#536, #537, #538, #598) Gate B (PR #609): class 4 gains a narrowing form.**
  `failure-classes.md` class 4 (a copy propagates a claim that is false at the new site) adds *when a
  rule is narrowed, a sweep for its wording finds the sites that state it, not the sites that cite or
  register it*: derive the surface set from the rule's identifiers, witnesses and registers. Filed
  under class 4, not 9 or 20: the defect is copies that the owner's amendment left false, and the
  form says how to find them; class 20 is the sibling for the per-round sampling. Owner-approved
  from the rounds 1–2 triage records.
- **2026-10-10 — B35 (fixpp#544), pre-push (pipeline step 15a): the hot-path zero allocation.**
  `components/async-mutex.md` gains the Erratum E-6 lineage row (the frameless lock op, the macro as the
  internal route, E-4's scope corrected to the scheduler call, and the failed "removing a frame is only
  headroom" premise, F-2). `components/inbound-message-path.md` gains the zero-allocation invariant with
  W-A/W-B as its gates, the dispatcher/arm split as built (ruling a2), the helper-vs-leaf lifetime classes
  with the rejected v0.4 hoist, and the b3 boundary. `components/session.md` gains the session strand's
  concrete target and fallback, the send slot, flag and fallback leaf, why the existing serialisation could
  not carry one buffer, and the send gate R-10 rejected. `components/transport.md`,
  `components/message-store-quiescence.md` and `components/engine-accept-path.md` note the strand target,
  the `deferred` read, `store()`'s converted lock and `SessionEntry::session_strand`'s new type.
  `components/test.md`'s note on the deleted companions is annotated, not rewritten.
- **2026-10-09 — B14 (fixpp#481) close-out: class 1 gains a shell form.** `failure-classes.md`,
  class 1 (an instrument fails toward CLEAN), adds *a list that zsh never splits*: an unquoted `$var`
  reaches the command as one argument, so the check examines nothing. Owner-approved from PR #558's
  Gate B record; the other two candidates there were not adopted.
- **2026-10-08 — B14 (fixpp#481) Gate B rounds 2-3 (PR #558): `/Zc:__cplusplus`'s dependency side.**
  `components/nfr-and-tooling.md` says that a dependency or public header testing `__cplusplus` can
  define something different under the switch, points at the `cl /EP` recipe in `cmake/Helpers.cmake`
  for seeing what it changes, and records the owner's 2026-10-08 ruling to keep both conformance
  switches. Rejected: a dependency-side safety condition ("same definitions apart from attribute and
  linkage spellings"). The preprocess diff it came from already held an added crc32c overload, so it
  was false as written.
- **2026-10-08 — B14 (fixpp#481) Gate B (PR #558): the #481 section is corrected.**
  `components/nfr-and-tooling.md` loses the claim that the Python wrapper is code this project does
  not author: `fixpp_py` is no longer exempt, and SWIG's runtime gets a `%begin`-scoped suppression
  instead. The MSVC branch's `/permissive-` and `/Zc:__cplusplus` are named as conformance switches,
  each with its condition and recipe, and `/wd5030` gains the condition it rests on. The section
  gains the two ctest build probes that pin the walk's reach and `BEFORE` order, and the NOLINT form
  for the `#elif defined(_MSC_VER)` arm.
- **2026-10-08 — B14 (fixpp#481): the common strict flags reach every first-party target.**
  `components/nfr-and-tooling.md` loses two false claims, that `fixpp_apply_common_flags` had no call
  site and must not be wired because of `-fno-exceptions`. It gains the deferred walk with
  `FIXPP_COMMON_FLAGS_EXEMPT`, why `-fno-exceptions` was dropped, why `/WX` stays in
  `fixpp_maybe_werror`, the MSVC branch's `/wd5030`, `/wd4324` and CRT definitions each with the
  condition it depends on, the MSVC arm beside every deliberate `[[deprecated]]` use, and a lead:
  `_codegen_bootstrap` keeps the `FIXPP_WERROR` of its first configure. `components/test.md` records
  why the Windows alloc-guard markers are not `constexpr` (C4127), why the MSVC-debug skip predicate
  reads a volatile on every platform (C4702 in debug and release), and that a loop leaving on its
  first pass is the same C4702 class.
- **2026-10-08 — fixpp#497 (B15) Gate B (PR #557), one new class and one extension.**
  `failure-classes.md` gains **class 21**, *a fix that adds state to an instrument multiplies its
  edge cases*: before synchronising added state, ask whether it needs to exist, pin the condition the
  stateless shape rests on, and witness it with a differential oracle. Instance: mallocnesia's lazy
  `dlsym` resolution replaced by forwarding to glibc's `__libc_*` (Gate B round 2, FQ-A). Filed as a
  new class, not under class 15 (its sibling), whose trigger is installing or removing a global hook
  rather than state a fix adds; not under class 1's *a fix for a false-clean is itself an instrument
  change*, because round 2's findings were races and UB, not false cleans; not under class 16's
  *prefer removing the cause*, which is about suppressions under a disabled gate; and not under class
  20's fix by construction, which routes sites through one helper rather than deleting state.
  **Class 20** gains a form, *the same class in a guard's scope*: derive the protected set from the
  artifact that defines it and pin every member with a cell. Instance: the constructor's refusal
  checked `malloc` only (Gate B rounds 3–4). Class 1's *present is not active* scope bullet is named
  as its sibling. Both are entries in the implementer's anti-pattern library; the decisions stay on
  `components/test.md`.
- **2026-10-07 — fixpp#497 (B15), the allocation gates' blind spots.** `components/test.md` gains a
  subsection under *Allocation discipline*: why the interceptor hooks every allocating libc entry
  point (an over-aligned `new` and asio's coroutine frames reach libc through `aligned_alloc`); why
  the positive-control set is exact and declared; why the registration guard reads any
  `-fsanitize=` rather than named options; why the sync gate was restructured; why the four
  disabled companions were deleted rather than budgeted (owner split of #544 to B35, 2026-10-07).
  Rejected: a "≥1 control" rule, naming LSan/MSan in the guard, a `MAX_ALLOCS` budget.

- **2026-10-07 — 093 Gate B (PR #554), two owner-approved classes.** `failure-classes.md` gains
  **class 19**, *a commit marker published after the next fallible step reports a crossed boundary as
  "nothing happened"*: publish the marker at the irreversible step, use a tri-state where the
  platform splits done from durable, and witness one fault seam per later fallible call. Instance:
  `rename_done` in `reset_store_to` (Gate B round 1, RC-1 and RC-2). Filed as a new class, not under
  class 1's oracle-error form (its sibling): class 1 is a check or gate reporting clean, and this is a
  production recovery path misrouted by an ordering. Not class 18 either: that is a report throwing
  in a `noexcept` context. It also gains **class 20**, *a defect class fixed one site per review
  round does not converge*: on the first finding, enumerate every member of the class in the change
  mechanically, then route them all through one tested helper. Instance: deadline arithmetic under an
  arbitrary `Clock` (Gate B rounds 2–4, `deadline_after` and `duration_until`). Filed as a new class,
  not under class 13 or 14: those are instruments (a census keyed on names, a forbidden list over
  free text), and this is a fixer scoping its repair to the cited site. Class 14 and class 9's
  *reported symptom* bullet are named as siblings. Both are entries in the implementer's anti-pattern
  library.
- **2026-10-07 — 093 Gate B (PR #554): the FileStore reset's commit boundary and deadline arithmetic
  under an arbitrary `Clock`.** `components/message-store-quiescence.md` records why `rename_done` is
  published at the rename rather than after the directory fsync (fixpp#548 describes the hole), why
  the Windows rename outcome has three states and the one-liner `ok && flushed` was rejected, and why
  open and reset share one wide-path conversion (`store_wide_path`), with the `FileStoreResetTo.Q29_*`
  witnesses. `components/inbound-message-path.md` gains `deadline_after` and `duration_until`: why
  helpers replaced site-by-site fixes, the re-derivation recipe, and the rejected `Clock` range
  precondition, deferred to fixpp#555 as an owner question together with the older sites.
- **2026-10-04 — 093-inbound-frame-dispositions (B22: fixpp#514, #515, #516, #523, #524, #540).**
  `components/inbound-message-path.md` gains the owner's rulings R-1, R-2 and R-4 and the pump-side
  orchestrator decisions with what each rejected (the deadline in the pump and decided at a loop head,
  one limit L, the carry and parse buffer at `open()`, 070's exemption reversed, the first log site),
  three new invariant rows, and flags in place on the 092 passages 093 supersedes (D-8, the pre-Active
  refusal of a third field that is not 35, the late-parse close, `L-004-4`). `components/wire.md`
  gains the Framer's opt-in resync and the parse reserve, with research R-2's and R-3's rejected
  alternatives and the `unknown_fields()` catch (#540). `components/session.md` narrows the
  out-of-order-fields invariant, adds the liveness (R-1) and closing-session (#523) rows, rewrites the
  #518 row for the reset unit, and records the #524 decisions; OD-14's in-place shield is recorded as
  wrong and replaced (OD-25, OD-26), and #538 as reproduced and not fixed. The #518 entry "stop
  mid-unit once `teardown_reset_done_` is set" is flagged superseded. `components/message-store-quiescence.md`
  records that the reset unit's store operation is still awaited but no longer cancellable, so
  `Engine::stop()`'s join waits for it. `components/c-api.md` gains C-ABI 1.11 and flags the amended
  1.9/1.10 sentences. `components/session-liveness-and-reconnect.md` gains the liveness-refresh and
  establishment-deadline rows. Spec drift reported, not edited: contract C-8 L-1's carry overflow (B&L
  `L-093-1` re-derives it), FR-013's "event and log" for an over-L close (OD-24), and tasks.md's Phase 5
  note on the overlay copy. Records: parent repo `decisions/speckit/093-inbound-frame-dispositions-*`.
- **2026-10-03 — fixpp#530 (B25), PR #539 Gate B, two owner-approved forms.** `failure-classes.md`
  class 13 gains *where the items have no identifier, encounter order becomes the key, and it shifts*:
  a differential census that pairs unnamed items by position matches different definitions and
  reports clean, so key by an identity that cannot shift and refuse a key holding two or more
  definitions. Instance: `ci/odr-hooks-census.py` (Gate B rounds 2–3: anonymous records, unnamed
  enumerations, local classes in inline functions). Filed under class 13, not 17: the key is a
  position a definition takes by moving, not a name it shares. Class 1 gains *a pin on a CI gate
  step's guard, keys and sentinel is satisfied by a step that does nothing*: pin the exact `run:`
  string and give the pin a mutant that replaces it with `true`. Instance: M115 in
  `ci/test-tier1-python-policy.sh` (Gate B round 4). Filed under class 1, with class 17 and class 6
  as siblings: the pin is an instrument that could not go RED under a no-op step.
- **2026-10-02 — fixpp#530 (B25), a CI gate for #511.** `components/session.md`'s test-access section
  names where the ODR census runs (`ci/odr-hooks-census.py`, Tier 1 `linux-clang-release`) and the
  homes rejected for it. A definition present under only one macro state is no longer reported. What it
  does not check is `L-530-1`. At Gate B the owner ruled enums and `.inl`/`.ipp` fragments in scope, and
  the page states the scope.
- **2026-10-02 — fixpp#526 + #531 (B24), fixed-window test waits.** `components/test.md` gains a
  subsection under *Bounded pumps*. The "window is preserved" reasons are scoped to the sites where
  they were measured; at 092's `DispositionFixture`, a window was measured to be unnecessary and was
  what failed on the slow lane. It records the measurement recipe, the `pump_until_ready` +
  `drain_ready()` shape, why setup-helper misses are fatal, and the rule to declare the `io_context`
  after everything its coroutine frames reference. Rejected: widening the window or grace, and a
  hybrid local MSVC ASan build as evidence.
  Record: parent repo `decisions/speckit/526-531-fixed-window-pumps-verify.md`.
  After the merge, `failure-classes.md` gained the owner-approved **class 18**: a failure report made
  on the failure path, in a test destructor, must not throw, because a destructor is `noexcept`.
  Record: parent repo `decisions/speckit/pr532-526-531-fixed-window-pumps-gateb.md`.

- **2026-10-01 — fixpp#511 (B21), test access to private state of a public class.**
  `components/session.md`'s section is replaced. The owner's Gate A ruling makes the unconditional
  named friend the one way in: one `*_test_access` struct per class, defined once in `tests/support/`.
  It supersedes the 2026-09-27 entry's "not a friend; reuse a hooked target". A gated class member stays
  wrong; a gated namespace-scope declaration stays fine. Rejected: public getters, hooked library twins,
  and the explicit-instantiation loophole. Record: parent repo `decisions/speckit/511-test-hooks-odr-gatea.md`.
- **2026-09-30 — fixpp#518, PR #522 Gate B round 2.** `components/session.md`'s invariant row adds
  the post-`Active` persist to the guarded suspensions and `onLogon` to the places a close is posted
  from. The rejected list gains a check straight after `onLogon` (it would skip the consumed Logon's
  persist) and a check after the 141=Y reset event (the event and, on the initiator, the CompID
  authorization and FIXT version record ran after `close()` began). Inside a 141=Y reset unit the
  stop is now keyed on `teardown_reset_done_`: the rejected list records both unconditional forms,
  the `reset_on_disconnect` key and an atomic store unit, and the rule line changes to match.
- **2026-09-29 — fixpp#518, PR #522 Gate B round 1.** `components/session.md`'s invariant row lists
  the guarded suspensions, which now include the post-hydrate refusals, the `reset_on_logon` reset and
  the steps inside a 141=Y reset. The rejected list gains a guard after every `co_await` (no window
  where the await cannot yield) and completing an interrupted 141=Y reset (its persist overtook
  `close()`'s teardown reset), and the closing note becomes a rule.
- **2026-09-29 — fixpp#518, a Logon arm that resumes after `close()` began.** `components/session.md`
  gains the invariant row (B-518-1/L-518-1) and the rejected central chokepoints
  (`record_state_transition_`, `store_then_emit`). The per-suspension guard shipped instead.
- **2026-09-29 — fixpp#509 (B20), an out-of-range UTCTimestamp.** `components/inbound-message-path.md`
  gains the decision (refuse at the parse, exact accuracy check) and what was rejected: patching the
  callers, year literals, compiler builtins, and a cold edge path (the owner waived `[const §VIII.2]`).
- **2026-09-29 — 092 Gate B (PR #519), a C-ABI claim witnessed only in C++.** `failure-classes.md`
  class 10 gains an owner-approved form: *a C-ABI effect witnessed only through the C++ API is
  unwitnessed*. A C++ test skips the C thunk, the handle layer and the callback marshalling, and a
  completeness audit that checks a test EXISTS for a row cannot see that. Instances: 091 FR-020
  (PR #510, Gate B round-1 RC-1) and 092 CA-007 (PR #519, GB-519-03). Filed under class 10, not 12:
  the audit's verdict was false for one clause, not a true label that was too coarse. The same form is
  an entry in the implementer's anti-pattern library (`phase-implementer.md`, parent repo).
  `.specify/close-out.md` §2 row 15 now sends an approved anti-pattern to both places.
- **2026-09-27 — 091 (PR #510), test access to private `Session` state.** `components/session.md` gains
  a section on how a test may read private `Session` state. It is not an unconditional friend in the
  public header, and not `FIXPP_TEST_HOOKS` on a new target. The test goes in an already-hooked target,
  proven by a census of the macro-gated headers it reaches. What was rejected, and why, is PR #510's
  Gate B rounds 2–3. The pre-existing repo-wide pattern is fixpp#511.
- **2026-09-23 — B13 (#495 / #493 / #486), a shared reify table, copies that keep their caps.**
  `components/dictionary.md`'s eager-reify section gains the owned route: a reify of a
  `Session`-dispatched view shares the table by reference count and pins the table only, never the
  `Dictionary`; the impl comes from `mr`. What was rejected: a public owned route, a `shared_ptr` by
  value on every view, the owner token inside `dict_hooks`. 215's alias design is flagged
  superseded in part. `components/c-api.md` gains the C-ABI 1.8 loader entry (D-5) and a
  superseded-in-part note on the clone refusal it described. `L-458-2` is resolved. Authority:
  `.specify/495-493-486-dict-reify-copy.md`.
  - **Gate B (PR #502)** adds two owner-approved instances to `failure-classes.md`:
    - class 1: a phrase grep over comments cannot see a phrase that wraps onto the next comment line;
    - class 10: a member added to a class template costs every instantiation (`MessageView<Iter>`).

- **2026-09-22: fixpp#490 Gate B (PR #496).** `failure-classes.md` gains two owner-approved forms:
  - class 1: an oracle's error routed into the "not applicable" branch fails open in a gate;
  - a NEW **class 17** (*trust keyed on a textual proxy admits whatever shares the proxy*): basename
    identity, and path text taken as existence.

  The same forms are entries in the Sonnet implementer's anti-pattern library.

- **2026-09-22: 090 Gate B (PR #494).** `components/dictionary.md`'s eager-reify section gains three things:
  - what eager costs;
  - that the pre-existing reify benchmark returned before the path it was named for;
  - why a layout-only regression past +5% was not "fixed" by forcing alignment.

  `failure-classes.md` gains two owner-approved forms. Class 1 gains the benchmark that never runs the path it is cited for. Class 3 gains provenance ("unedited", "kept green"), a result about a diff that is still growing. The same two are entries in the Sonnet implementer's anti-pattern library. Follow-up fixpp#495 covers the dict-backed reify cost.

  Gate B changed no production code across four rounds. Every finding was a test or benchmark gap, or prose claiming more than the code delivers, and twice a fix wrote the next false claim: a replacement list, and an "unedited" provenance note that its own round falsified.

- **2026-09-22 — 090 (#447 / #458 / #452), three C-ABI refusals and a producer set the code never had.**
  `components/c-api.md` gains a *C-ABI 1.7* section on the three BREAKING refusals and what each
  one rejected: re-indexing open builders, minting a new code for clone, `FIXPP_ERR_DICT_OOM`, and
  amending `[2i §5.2]`'s whitelist. The index-bounds work is defence in depth and is **not**
  BREAKING. `components/dictionary.md` gains the reify factory's switch from lazy to eager, and why
  eager was needed: a `noexcept` reference accessor has nowhere to put a refusal.
  `components/wire.md` gains a pointer to `L-458-1`, a build that under-indexes and still succeeds.
  `components/session.md` gains the configured-byte floor, one predicate on both surfaces, and the
  point that it is **policy, not grammar**. `components/errors.md` gains a flag it should already
  have had. `.specify/2i-capi.md` bound `FIXPP_ERR_CAPI_CONFIG_INVALID` to the construction thunks
  (*"Used only by `guarded_call_construction`"*, *"CI grep enforces"*), and that was false against
  the shipped tree before 090 touched anything. No brain page had flagged it. The bundle routed to
  `2i` for this code without saying the doc was wrong there. 090 condition-stated it and its two
  restatements (`api-contract.md` §7.5, `2m-pybind.md`); fixpp#488 closes on merge.
  ⚠️ **Gate A did not converge (`gate-a-waived`)**, so read the gate record before citing a D-number
  as reviewed. Class 1 gains **a positive control proves the command ran, not that the corpus holds
  the answer**. A grep of the build files, with a correct different-pattern control, "proved"
  libstdc++ hardening off, but `_GLIBCXX_ASSERTIONS` is a library default at `-O0`. ⚠️ Some expected
  corrections had no antecedent here. `is_invalid_cred_byte` and a "lazy" reify view appeared
  nowhere in `brain/` (grepped, with a control), and `components/config.md` covers TOML loading, not
  `SessionConfig`. None of those was edited just to match the expectation.

- **2026-09-14 — #413 / #416 / #417, the lint sweep and a `-Werror` that did nothing.**
  `components/nfr-and-tooling.md` gains *warnings as errors and the lint/format sweep*: why
  `FIXPP_WERROR` is applied by walking the buildsystem instead of by a call list (a call list is how it
  went inert), the per-target WILL_FAIL-probe exemption, the lead that it only promotes the compiler's
  default warnings, and why the format/lint exclusions are policy. `components/test.md` gains the
  discarded-`[[nodiscard]]` rule for tests — MSVC's STL marks `std::expected`/`std::future` nodiscard and
  libstdc++ does not, so Linux green is not MSVC green — and why the Windows alloc-guard markers are null
  function pointers. ⚠️ **Rejected on the record:** `/wd4834` on MSVC test targets and a mechanical
  `(void)` everywhere; the sweep decided each site. Residuals: fixpp#436.

- **2026-09-09 — #408, the harnesses CI compiled and never ran.**
  `components/test.md` gains the fuzz replay set: `tests/fuzz/CMakeLists.txt` registers one
  `fuzz_replay_<name>` ctest **per corpus DIRECTORY**, so eight harnesses with no corpus registered
  nothing, were built anyway by `FIXPP_BUILD_FUZZ=ON`, and reported green having executed **not one
  input**. That is how #405's real hang in `fuzz_message_store` survived. ⚠️ **The issue's own
  enumerated population was already stale in BOTH directions when read** — PR #407 had since seeded
  `message_store`, and `orchestra_loader` had appeared and was never listed — which is the standing
  reason to re-derive a population rather than trust an enumeration, even a careful one written to be
  re-derived. ⭐ **The first draft tested the wrong thing and the review caught it:** it asked
  `IS_DIRECTORY corpus/<name>/`, a **proxy** for the property that matters, and one true for only one
  of the two fuzz suites — `tests/config/fuzz/` names its inputs `crashes/`. Keying the check on what
  `fixpp_add_fuzz_replay()` actually registered removed the coupling to any naming convention, let the
  same check cover both suites, and closed the identical latent gap one directory over. ⚠️ **The
  inline version was silently GREEN for a harness appended BELOW it** — `BUILDSYSTEM_TARGETS` reports
  only what is defined so far — and that was found by a forced arm, not by reading; the fix is
  `cmake_language(DEFER CALL ...)`. ⚠️ **A RED arm that fires on any input proves the BINARY RAN, not
  that the seeds were delivered**, because `-runs=0` also executes libFuzzer's implicit empty input;
  the arms were gated on `size > 0` for that reason. ⚠️ And a reverted **source** is not a rebuilt
  **binary**: a replay went RED on a stale mutant after the mutation had been reverted, which reads
  exactly like a real defect until you notice the fault column matches the injected line.

- **2026-09-09 — #255, the wheel that shipped a C++ install tree and the licence in no artifact.**
  `components/python-api.md` gains the packaging boundary: **the wheel takes the CMake install tree
  VERBATIM**, so its contents are not a curated list but *whatever the root `install()` rules produce*
  minus `wheel.exclude`. That deny-list had only ever excluded `include/**`, so archives, loose
  objects, `lib/cmake/` and a second **unreachable** copy of the dictionaries shipped inside the
  wheel — unreachable because the locator resolves through `importlib.resources` against the
  `_fixpp_data` *package* and `share/` is not one. ⚠️ Every gate was green: the neighbouring CI
  checks all interrogate the **extension module** (tag, `NEEDED`, abi3) and none reads the archive's
  file list. Separately the project's own AGPL `LICENSE` shipped in **no** artifact —
  `CPACK_RESOURCE_FILE_LICENSE` is read by interactive installers, not by the TGZ/DEB/RPM
  generators. #255 itself was CLOSED, not planned: the release-leg wheel it proposed is a second way
  to get the same module with no precedence rule, and #257's payload already serves that consumer.

- ⭐ **A MINIMAL REPRODUCTION THAT OMITS THE PROPERTY UNDER TEST IS A FALSE GREEN** (#255; **class 1**).
  Asked whether the loose `.o` could leave the package, a repro was built in which
  `PRIVATE "$<BUILD_INTERFACE:objs>"` dropped the objects, kept the archive intact and stripped the
  export requirement — three green cells, and the conclusion was reported as verified. It was wrong.
  The object library in the repro had **no dependencies**, while the real `fixpp_capi_objects` links
  the whole engine `PUBLIC` — so that `$<LINK_ONLY:>` edge is *how a C-ABI consumer transitively
  acquires the engine archives*, and removing it yields `undefined reference` for every consumer.
  ⚠️ The tell was available and ignored: the repro had no CONSUMER at all, so nothing in it could
  have failed the way the real thing fails. **A repro earns a conclusion only once it reproduces the
  relationship the conclusion is about** — here, a dependency and someone linking it. The corrected
  harness proves itself by having the *current* arrangement PASS in it.

- ⭐ **A REGEX USED AS A PRE-FILTER DROPS WHAT IT CANNOT PARSE; USED AS A VALIDATOR IT REFUSES**
  (#255; **class 1**, and the fix is one keyword apart from the defect). A licence set shared by two
  witnesses was read with `file(STRINGS ... REGEX "^[A-Za-z0-9_.-]+$")`. A row that fails the regex
  is not reported — it is **silently absent**, so `QUICKFIX LICENSE.txt` (one space) would leave the
  list non-empty and the witness would simply stop asserting that file, staying green. Read every
  non-comment row and **fatal on any that does not match** instead. ⚠️ Two further traps in the same
  ten lines: `file(STRINGS)` **splits a line at a non-ASCII byte**, so an em dash in a *comment*
  yields fragments that parse as members — an early draft read **10 members out of 4** — and the two
  parsers (CMake and Python) held *different* grammars, so each could accept a name the other
  dropped with nothing to say so. Validating rather than filtering also enforces the ASCII rule for
  free, which is why it replaced the convention that was merely written down.

- ⭐ **AN ALLOW-LIST IS ONLY AS TIGHT AS ITS EXEMPTIONS, AND AN EXEMPTION IS A SUBTREE** (#255).
  The wheel witness was rewritten from "probe three known-bad roots" to "assert the permitted
  top-level set" — the right shape, since the leak class is *a new install() rule*, and a check that
  names only what leaked once must be remembered to be extended. But the exemptions were written as
  `top.endswith(".dist-info")` and `top.startswith("_fixpp") and top.endswith(".so")`, and `top` is a
  **root segment**: both therefore exempt an entire subtree beneath any directory *named* that way.
  Codex reproduced `fixpp-0.dist-info/lib/libfixpp_core.a` and `_fixpp_payload.so/lib/libfixpp_core.a`
  passing as clean. ⚠️ Tightening the two exemptions is necessary and **not sufficient**, because the
  next hole is a root nobody predicted again: pair the root allow-list with an assertion keyed on
  **shape rather than location** — no `.a`/`.o`/`.lib`/`Config.cmake` anywhere at any depth — so that
  no root exemption can answer for it.

- **2026-09-08 — #289 batch 22, the annotation that hid two arguments.**
  `failure-classes.md` gains **class 12** (*one label can carry two arguments, and only one of them
  may be checked*). `ci/pump-get-sweep.sh`'s `EXHAUSTED` splits off `EXHAUSTED-NOT-CALLER-SIDE`: a
  caller-side run and one that is not are dismissed by DIFFERENT arguments, and **all 35 `THREADED`
  rows are the second kind**. ⚠️ The discriminator had to be STRUCTURAL — a token test over the
  statement's text survived two hostile rounds while still dismissing two live rows; brace depth is
  what answers it, and it reddened five disclosed limits at once, which promoted them to controls. A SELF-DRIVE axis checks the self-driving
  clauses over `POOL` rows (44 LIVE / 2 escalated); arms 8-9 in
  `tests/sync/test_co_spawn_work_guard_contract.cpp` measure them, each carrying its own dismissal as
  the control half. Also: `since` resets per container push (a live false DISMISSAL, no live
  instance), and per-container executors escalate to `MIXED-EXEC` instead of first-push-wins.
  ⚠️ Two things were built, measured, and REMOVED — arm 10 (its forced defect stayed green: the
  window it claimed to observe is microseconds) and the axis extension to off-thread rows (correct,
  and it escalated 34 of 36). Both removals are recorded where the code would have been. The `.get()`
  residual is now fully dispositioned: 160 rows, one open candidate — the `(void)fut.get()` at the
  end of `run_coro` in `tests/fuzz/fuzz_message_store.cpp`, in a target no lane builds (#213). Record:
  `decisions/speckit/pr-batch22-the-self-driving-clauses-and-the-annotation-that-hid-two-arguments.md`.

- **2026-09-08 — #289 batch 21, the per-file condition that was false.**
  `failure-classes.md` gains **class 11** (*an inherited obligation can rest on a false premise, and
  discharging it faithfully hides that*) and a class-1 bullet (*a classification reached by FALLBACK
  is not a measurement, even when it is right*). Batch 20 handed over ~27 container `.get()` sites
  with a per-file suspension-point obligation; `asio::co_spawn` holds `outstanding_work.tracked` on
  the SPAWN executor for the frame's lifetime, so the obligation collapses to a few lexical clauses,
  and the ones nobody had named — a `run()` on an already-stopped context, a foreign
  completion-token executor — are where the remaining risk lives.
  Arms in `tests/sync/test_co_spawn_work_guard_contract.cpp` establish it; a DRIVE axis in
  `ci/pump-get-sweep.sh`; hazard (a) in `tests/support/pump_until_ready.hpp` corrected by CONDITION
  plus a pointer to the arms, per class 2. Record:
  `decisions/speckit/pr-batch21-the-work-guard-and-the-condition-that-was-false.md`.

- **2026-09-08 — #394, a promptness band that was wrong in both directions.**
  `failure-classes.md` class 1 gains the threshold bullet: a band that flakes is usually also blind,
  and the flake is the half that gets noticed. 088's `EXPECT_LT(elapsed, 100ms)` was **watchdog ÷ 10**
  by its own comment — it went red at 357 ms on a TSan lane with no defect, and stayed **green**
  under a mutation that made cancellation take 50 extra dispatches at 0 ms wall clock. Replaced by a
  bound on `io_context` turns, measured 2/1 across 27 runs and RED at 53/51 against that mutant.
  Record: `decisions/speckit/394-promptness-in-scheduler-turns.md`.

- **2026-09-07 — #289 batch 20, the axis that batch 19's bucket did not have.**
  `components/test.md` and `failure-classes.md` record the answer to the caveat batch 19 filed
  against itself. `ci/pump-get-sweep.sh` gains a third axis — **call-site scope**, `CORO` /
  `CALLER-SIDE` — and tracking for futures held in a container. Together they moved a population of
  previously-invisible sites into the candidate list, among them the coroutine-side wedge shape in a
  file batch 19 never opened; those were migrated. Figures move with the tree AND with the
  instrument, so read them from `bash ci/pump-get-sweep.sh --disposition`, not from here.

  ⚠️ **The discriminator is the RETURN TYPE, not a keyword.** "The enclosing scope contains a
  `co_await`" is satisfied by a TEST body that merely *spawns* a coroutine, so it colours the
  caller-side `.get()` after that lambda's closing brace and reports nearly the whole corpus — a
  survey wearing an axis's clothes. Both readings pass a hand-check; only a control with one `.get()`
  inside the lambda and one immediately after it separates them.

  ⚠️ **A zero is the headline, so the arm is a known-NON-zero corpus.**
  `ci/red-arms/batch20-coroutine-axis.sh` runs the *current* sweep against `tests/` at the
  pre-batch-19 commit and requires **non-zero there, zero here** — a condition, not a count, because
  the historical figure moves whenever the instrument changes. Same instrument, older tree —
  extracting only the corpus is load-bearing, since the old tree would run the old sweep and pass by
  construction. And the sweep's classifier controls now run in tier 1, which they never had.

  ⚠️ **The `/simplify` reuse pass caught the batch about to add a FOURTH brace-walker**, one batch
  after batch 19's headline was "lexer copies 2 → 1". `mock-clock-staging-sweep.sh` already carried
  two near-identical ones. `brace_blocks` / `line_starts` / `line_index_of` now live in
  `ci/cxx_blank.py` with their own controls, and all three callers sit on them — **4 → 1**, proven by
  mutating the shared primitive and watching every caller go red. It was also the efficiency fix: the
  draft walked every character twice (10.4M list appends) and had **doubled** the sweep, 1.02 s →
  2.33 s, in a step just added to tier 1; brace-only `finditer` + `bisect` brings it to 1.63 s with
  output proven identical over 660 files / 768 spans.

- **2026-09-07 — #389: an assessment can be SATISFIED while the code it certifies is broken.**
  `components/wire.md` gains the reserve-estimator section; `failure-classes.md` gains a NEW
  **class 10** (an assessment scoped to one of a change's effects certifies a site the OTHER effect
  breaks) — sibling to class 9, which is the same function's other failure.

  083 changed the repeating-group split loop to use the DICTIONARY delimiter. It left
  `group_slices_reserve_bound()` alone — an estimator that sums the wire's DECLARED counts and
  justified itself by citing the cap in `consume_group_extent`, which walks with the WIRE delimiter.
  Two delimiters, one cap, and an inference across them. The bound could be exceeded, the single
  shared `group_slices_` vector reallocated, and every span already handed out for an earlier
  `no_tag` dangled — including ones the C-ABI stores across calls. Live on the shipped path since
  083, exhibited by 083's own `OutOfScopeWireProbesUnchanged` (bound 2, three pushes).

  ⭐ **The estimator was DELETED rather than repaired.** The hazard was never "the bound is wrong";
  it was that N groups shared ONE growable array, so an estimator and a split loop in two places had
  to agree forever. A better bound restates that obligation. Per-group exact-sized arrays remove it.

  **Three things this turned up that generalise:**

  **(1) C-8.0a was satisfied and the code was still broken.** The clause obliged 083 to assess
  whether its changed MEMBER SETS perturbed the estimator. They did not — the assessment was
  correct, and useless, because the same feature also changed the DELIMITER. *An assessment scoped
  to one of a feature's changes cannot certify a site the feature's OTHER change invalidates.* Its
  recorded verdict — *"the under-reserve failure mode is impossible by construction"* — is retracted;
  ⚠️ but narrowly: the leg's own body is scoped to a member-set change and stays TRUE. The unscoped
  verdict above it generalised past its own argument. **Retract the sentence, not the leg.**

  **(2) The witness that fails is not the obvious one.** Reading through a moved span is UB that
  returns CORRECT BYTES on the shipped path, because the parse arena is a monotonic resource that
  never reuses the abandoned block. A contents assertion is green under both the broken and the
  fixed shape — which is exactly why this survived two features. The discriminator is POINTER
  IDENTITY of the re-fetched cached span. Mutation-proven RED against the pre-fix tree.

  **(3) The delimiter-free bound that looked obvious was rejected ON MEASUREMENT.** Summing extent
  ENTRIES is correct and keeps C-8.0a verbatim — and is ~3x the instance count, the exact ratio
  PR #181 existed to remove (3600 B against the 3744 B that exhausted the MSVC-release arena). The
  cheap-looking option was the one that re-opened a closed defect.

  **(4) I broke rule one inside my own verification.** To prove the index rows could not deep-copy
  the slice buffers I wrote a harness and reported *"0 of 64 relocated"* — a ZERO I never showed the
  harness could report as NON-zero. The review added the control (one member with a `noexcept(false)`
  move): it reports **32/64**, which is what makes the zeros real. ⭐ **A verification harness is an
  instrument and gets the same rule as any other**; writing it yourself is not an exemption, and the
  moment you are proving something cannot happen is exactly when a silent no-op looks like success.

  ⚠️ Also fixed here: the withdrawn B-384-2 carrier that SHIPPED in PR #390 at
  `tests/wire/offset_table_test.cpp` — a FOURTH restatement, missed because the re-derivation recipe
  written to prevent exactly that omitted `tests`, the one directory holding it. **An instrument that
  cannot search where the defect lives fails toward clean.**

  Record: `decisions/speckit/389-two-delimiters-one-cap-and-the-estimator-that-was-deleted.md`.

- **2026-09-07 — #289 batch 19, the `.get()` inside the coroutine.** `components/test.md` gains a
  FOURTH `#289` shape, and it is the one where the standing remedy does not apply: the `.get()` runs
  **on the pumping thread**, inside a handler the driver dispatched, so a bounded outer driver — a
  5 s deadline loop, or `run_to_exhaustion_or_report`, which is already the #289 guard — is itself
  wedged. Measured, not read: `ci/red-arms/batch19-coroutine-side-get.sh` injects a defect no
  yielding can fix and shows the pre-batch shape WEDGE where the guarded shape REPORTS. New
  primitive `yield_window_then_ready`, which PRESERVES the yield window and reports via
  `kWindowMiss` — **reworded to be unit-neutral** rather than duplicated into a fourth literal or
  shipped wrong behind a disclosure. The handover's "a fourth literal costs every driver" estimate
  was never measured — and the reword then **broke a live `EXPECT_NONFATAL_FAILURE` matcher** that
  three successive enumerations could not see, because each was keyed on something other than the
  message text itself. **Enumerate a shared literal's dependants by BOTH fragments, with `grep -rn`
  and not `git grep` (a batch's own new arm scripts are untracked), over the whole tree.** `failure-classes.md` class 1 gains "a bound outside the thing it bounds may be
  inside it at runtime" and "a residual BUCKET is not the CLASS"; class 8 gains the harness that
  broke when the script it relocates gained an import.

  ⚠️ **`ci/mock-clock-staging-sweep.sh`'s escalation bucket was READ, and the reasons are not
  interchangeable.** All 14 rows now name their own KIND at the site (time-stamp · no waiter exists ·
  must fire nothing · stored-anchor rescue · armed and observed · fail-loud · vestigial). The tally
  does not move — a disposition is not a migration — and that is stated up front rather than
  compensated for with a metric that does.

- **2026-09-07 — #384: a rationale can outlive the branch it was written about.** `failure-classes.md`
  class 9 gains a **third** disposition and two warnings; `components/wire.md` gains the delimiter-
  oracle section.

  083's C-8.4 justified `group_slices_status()`'s wire-derived instance delimiter for a guard with
  two disjuncts — `opaque_dict_ == nullptr || group_delim_fn_ == nullptr` — and argued only the
  first (*"pre-083 behaviour is the correct answer for a table with no dictionary"*). **#220 deleted
  that disjunct**, and the sentence stayed, sitting over the disjunct it was never about. Unlike a
  stale line number, it still read as current: nothing about it had changed. **The lesson is that a
  justification goes stale by losing its SUBJECT, not by drifting — so when you delete a disjunct,
  re-read what justified the guard, not just what the guard did.**

  Two findings the fix itself produced, both recorded because they cut against the obvious move:

  **(1) I rejected the obvious fix on a measurement, and the measurement was not the reason.**
  Folding `group_delim_fn_ == nullptr` into #220's decline does turn
  `TypedReadSplitAgreement.OutOfScopeWireProbesUnchanged` RED — it builds the half-threaded table on
  purpose as its pre-083 baseline. But that witness passes `nullptr` only as a **spelling**: a
  zero-returning oracle is behaviourally identical, so a one-line fixture change removes the cost
  and the decline stands. **A cost a one-line fixture change removes is not a design constraint.**
  The reason that survives is structural — declining on a null callback does not remove the branch,
  because a callback ANSWERING 0 still reaches it. Caught by the altitude review, not by me, and it
  is this class's own error committed inside this class's own fix.

  **(2) The row nobody had re-read was ALSO wrong.** C-8.4's *second* row said "there is no wire
  fallback" for the dictionary-present case. The shipped guard is `if (d != 0) { delim = d; }` — a
  zero answer keeps the wire value. Its stated reason ("a zero means not-a-group, which callers
  handle as absent") cannot hold at that point either, because the splitter runs only after
  membership has confirmed the group HAS members. Correcting only the disjunct the issue named would
  have left this one for the next round.

  ⚠️ **The corollary that bites hardest: a zero-returning stub is not a threaded oracle.** It is
  behaviourally identical to `nullptr`, so "every site threads the callback" is falsifiable by a
  stub. `tests/support/context_group_delim_fn.hpp` carries that warning at the point of use.

  **What shipped** is class 9's new third option — make the un-informed construction *unspellable by
  omission*. Removing the `= nullptr` default from all four dict-aware constructors changes no
  runtime behaviour in either direction and turns every half-threaded site into a compile error,
  which is what let the compiler — not a source sweep — enumerate the population: 5 test/fuzz files,
  **zero** sites in `src/` or `include/`. ⚠️ It is deliberately recorded as HALF a cure: stripping a
  default removes the un-informed spelling by omission, not the branch, whenever the callback's
  answer space still carries a value equivalent to absence. Class 9's new bullet states that test;
  the structural cure — one both-or-neither aggregate instead of a two-disjunct guard — is recorded
  as deferred with its blast radius, not silently dropped.

- **2026-09-07 — #289 batch 18, the lost mock-clock advance.** `components/test.md` gains a THIRD
  `#289` shape: a fixed `run_for` STAGING a mock-clock advance. No `.get()` near it, so the census
  never saw it; the terminal half was usually already migrated and correct. If the coroutine has not
  parked when the window returns, the advance lands on a timer that is not yet armed and is LOST —
  unrecoverable, not slow. The migration is an observable condition (`pump_until` on `LogoutSent`),
  never a longer window, and `ci/mock-clock-staging-sweep.sh` is the detector.

  **The entry worth reading is the instrument that was NOT shipped.** The obvious mechanism-level
  barrier — expose `mock_clock`'s parked-waiter count, since `advance()` already computes the woken
  set — is a better idea than a lexical sweep on every axis that can be argued: no lookahead, no
  same-function constraint, a positive observation rather than a proxy. It was built and then
  **removed**, because running it at both sites no FSM state covers showed it could not
  discriminate. One cell passes with its staging window starved to `run_for(0ms)`; the other goes RED
  when starved but RED with the barrier in place too, because starving removed a TERMINAL collection
  window instead. ⚠️ **The mechanism first written for that was wrong and the correction is the
  durable half**: not monotonicity but the ARM SHAPE — `sleep_until` fires immediately for a deadline
  already passed, so an arm from a STORED ANCHOR is rescued while a NOW-RELATIVE arm is lost, which
  is also why no clock-side fix reaches the second case. It would have shipped as an assertion that cannot go RED for
  its own class — `failure-classes.md` class 1, arrived at from the opposite direction: not an
  instrument that reports clean because it is broken, but a *correct* instrument watching a
  condition nothing in the tree can violate. **The argument for it was sound and the measurement
  killed it**; that asymmetry is the reason the removal is recorded rather than the addition.

  Two more, both class 1. `ci/pump-get-sweep.sh` counted `using R = decltype(fut.get());` as a
  `.get()` CALL — an unevaluated operand — and that idiom is part of #316's settled value-helper
  recipe, so **migrating a value helper RAISED the residual**, the one direction an instrument must
  never move. And the new sweep's own controls all passed while it misread the single real
  hand-rolled `pump_until` in the tree, whose `while` condition WRAPS across two lines: fixtures
  written by the same hand as the rule share the rule's blind spot, so the control that catches it
  is copied from the shape that broke it (`ci/mock-clock-staging-sweep.sh`).

  Record: `decisions/speckit/pr-batch18-lost-advance-and-the-instrument-that-could-not-fail.md`.

- **2026-09-07 — #289 batch 17, the unbounded-`run()` class.** `failure-classes.md` class 1 gains two
  bullets, both about instruments that read SOURCE TEXT.

  **(1) A fix's own controls inherit the fix's blind spot.** `ci/cxx_blank.py` read every `'` as
  opening a character literal; `10'000` is a C++14 digit separator, and reading it as an opener
  started a literal that ran to the next apostrophe *anywhere in the file* and blanked every
  intervening line, code included. Measured: one such token hid two labelled seam calls from
  `ci/pump-label-uniqueness.sh`, which then printed *"every site label is unique"* over a tree it
  could not fully read. The fix shipped with controls for `10'000`, `0x1F'FF` and `u8'0'` — the cases
  the author could think of — and the review immediately produced `.1'0`, which the C++ grammar admits
  and the fix still ate. **The examples were chosen by the model that was wrong.** The transferable
  step is to enumerate the grammar production, not to brainstorm harder. ⚠️ Scoped by measurement
  rather than by alarm: running the scanner with both lexers over each tree gives `main` **505 → 505,
  hidden 0** and the branch **666 → 668, hidden 2**. No pre-existing site was ever hidden — the defect
  was latent and this batch was the first change to put a labelled call after a separator in the same
  file. The narrow claim is the true one.

  **(2) A formatter moves what an instrument reads without moving what the program does.**
  `clang-format` splits a string literal that crosses the column limit; C++ concatenates the halves
  back. `ci/pump-label-uniqueness.sh` harvested "the last literal in the call" and so read only the
  tail — GREEN before formatting, a nonexistent duplicate after it. The dangerous sign is reachable
  from the same defect: two sites with the SAME label, one split and one not, harvest as `tail` and
  `full` and read as DISTINCT. Source-reading gates now run after formatting, and the harvest joins
  the trailing RUN of whitespace-separated literals.

  Also recorded, because it is the batch's own justification and it took two attempts to state
  honestly: **a forced-miss arm proves the miss branch RUNS, not that it is REACHABLE.** The seam
  driver forced 158 of 162 sites RED, which says nothing about whether any real edit could reach
  those branches. `ci/red-arms/batch17-genuine-miss.sh` injects the defect a real edit would make
  (delete one `ioc.restart()`) and runs three shapes: base-with-restart PASSES (the attribution
  control), base-without WEDGES at exit 124, guarded-without REPORTS at exit 1. An earlier draft ran
  only the third arm while its header claimed the pair — *"the guard reports"* is not *"the old code
  was worse"*.
- **2026-09-06 — #220, and why a "documented degradation" was neither.** `failure-classes.md` gains
  **class 9: a correctness fix leaves the OLD rule standing on the path that lacked the
  information.** `OffsetTable::group()` bounded a repeating group by rest-of-message whenever no
  dictionary was threaded. Read cold, that looks like a design choice — the public header called it
  a "deliberate, scoped degradation" and `004-wire-codec-completeness.md` carried a `[2b §4.7]`
  waiver for it. `git log` says otherwise: it is the leftover half of a first-instance member-set
  heuristic that PR #68 removed from the dict-aware path **as a P1** at gate round 3, whose commit
  message is explicit — *"no end-of-message fallback, no 32-tag ceiling."* It survived exactly where
  membership was unavailable, and acquired the appearance of design when someone waived it.

  Two things worth carrying beyond the fix. **A waiver's premise is a fact about the call graph.**
  This one read "no production wire caller uses the dict-free construction path — test/utility
  surfaces only", and it had already been false in shipped code: L-063-2's 066 amendment records
  `Session::parse_and_dispatch_` building its `Parser` with the dictionary-free default constructor,
  so every inbound-dispatched message took the waived path for months. `Parser<Mode>::Parser() =
  default` is still public API. **And the reported symptom was the smaller half** — #220 was filed
  as a DoS-cap false positive, but the same over-extent fed `group_slices_status()` and so the typed
  `group_view<GroupT>`; the splitter even carried a comment asserting the opposite
  (*"trailing top-level fields are never included in the last instance slice"*), true only on the
  dictionary path and unconditionally stated, which is plausibly why the second half went unnoticed.

  Resolved by **declining**, not by a better guess: `[2b §4.7]` defines the boundary as the
  dictionary's first-field-of-group rule per `[FIX50SP2 §3]`, so dict-free it is undefined rather
  than hard. Confirmed against both reference engines before choosing — QuickFIX C++ returns from
  `Message::setGroup` when `DataDictionary::getGroup` fails and forms no `Group`; QuickFIX/J guards
  all three `parseGroup` call sites on a non-null dictionary and, run without one, flattens the
  members as ordinary fields. That last one is a MEASUREMENT, not a reading — a harness built against
  `quickfixj-base` 3.0.1 showed one instance parsing clean with `getGroups(453).size == 0` and a
  two-instance frame tripping the duplicate-tag guard, identically for `validate=true` and `false`.
  ⚠️ It is not checkable from this repo: the engines are vendored in the PARENT repo under
  `reference-engines/{quickfix-cpp,quickfixj,fix8}`, so re-derive there, not here. `brain/components/wire.md` gains the boundary and its rejected alternatives, so the next
  "just split on the delimiter" proposal meets the P1 that already killed it.

  **Second lesson, from the review rather than the fix — class 1 gains "a green suite is evidence
  about the EXECUTABLE you ran".** The change broke nine test cells that parsed dict-free and then
  asserted a NON-EMPTY typed group; they had been reading the removed defect as their baseline. Six
  were found by building beyond the wire suite. The last three were found by a reviewer running
  `wire_codegen_tests` — a binary I had never built, while repeatedly reporting "wire_pure_tests
  257/257" as though it covered `tests/wire`. It does not: that directory fans out into **ten**
  executables. One of the three was the conformance witness named by catalogue row **W-007**
  (OFFICIAL, nested repeating groups), so an OFFICIAL row's evidence was red while every suite I had
  run was green. Worth separating the two halves: the *code* fix was found by provenance and settled
  against two reference engines; the *blast radius* was found only by running, and the grep-shaped
  sweep that predicted five of the nine missed a sixth outright — its helper carried none of the
  words the sweep looked for. The durable correction is procedural: derive the target list from
  `ninja -t targets`, never from the directory name, and state which binaries a green covers.

- **2026-09-04 — #289 batch 10, the shared surfaces.** `failure-classes.md` gains **class 8:
  consolidating N copies dissolves the population an audit asserts over.** Hoisting
  `kWindowMissSentinel` out of three test files emptied the byte-identity population
  `audit-copy-span.sh` was built to compare — and the script did not say so; it printed three
  `EXTRACTOR FAILED` lines, which read as a broken instrument rather than as a check with nothing
  left to check. The mechanism worth carrying is narrower than "dedup breaks audits": **a selector
  that was EXACT silently becomes a PROXY.** "Mentions `X`" and "defines `X`" are the same predicate
  only while every mention sits beside its definition, and consolidation ends that in one step, with
  the selector's own text unchanged. Fixed by matching the definition; the population is now empty
  *by construction*, which is only readable because a control builds a synthetic definer each run.

  Also recorded: **the batch's own RED-arm driver would have destroyed the work it verified.** Its
  `restore()` was `git checkout -- <file>`, but the sources a forced-MISS arm rewrites are modified
  in the WORKING TREE — an uncommitted migration is precisely what is under test. Arm 1 would have
  reverted it and arms 2..N would have reported `SILENT` against a tree with no miss branch left,
  which reads as "the migration is broken". Caught by reading, not by a run; no green result would
  have exposed it, because the failure mode *is* the green-looking one.

- **2026-09-04 — #289 batch 9, review rounds.** `components/test.md` gains `ci/pump-get-sweep.sh`
  and, more usefully, the script's own three-round history: every fix for a false-clean introduced
  the next one, which `failure-classes.md` class 1 now carries as a condition. Also recorded there
  because it is a distinct trap: a limitation can be *invisible rather than absent* — that script's
  scope disclosure shipped as literal `\n` escapes on one 613-character line, so the honest caveat
  nobody could read was worth nothing.

- **2026-09-04 — #289 batch 9: the census gains a THIRD blind spot, and it is the one widening
  cannot reach.** `components/test.md` records it: when the pump is indirected through a helper
  (`f.drain();` between the `co_spawn` and the `get()`) there is no `ioc.run_for` for the census to
  anchor on, so no lookahead width finds it. Found by a forced-miss arm that HUNG rather than going
  RED. The durable lesson is about the detector, not the defect: the first one written matched a bare
  `run()` but excluded a preceding `.`, so `f.drain()` was invisible and it reported zero for the very
  file that hung — `failure-classes.md` class 1 already says an instrument fails toward clean, and
  this adds the specific remedy, which is to start the sweep from the `get()` rather than from the
  pump so no unanticipated helper shape can hide. Also recorded: a pin row can sit in DEAD CODE (a
  migrated site in an uncalled fixture helper drops a row and can never fire), so a non-firing arm is
  a question about reachability before it is evidence of a broken arm.

- **2026-09-04 — #289 batch 8.** `components/test.md` gains the bounded-pump section: why the window is
  PRESERVED, the fixture-dependent teardown shape, the census's two blind spots, and — new — that **a
  state assertion after a helper call is not a masking barrier**, because the miss branch's own drain
  completes the coroutine and satisfies the assertion. That falsified a forced-miss arm's predicted
  count in the safe direction; it could as easily go the other way. `failure-classes.md` class 1 gains
  three conditions, all from defects found in this batch's own instruments: a control set thorough
  about one CONFIGURATION proves nothing about the others; synthetic fixtures assert a property of the
  instrument where real-file anchors assert a contingent fact about the tree; and an instrument's
  no-result path must FAIL rather than return a value.

- **2026-08-29 — Created.** Routing index + the first three component decision maps
  (engine accept path, `async_mutex`, `MessageStore` teardown). Scope deliberately narrow: the
  measured deficit was ROUTING and INCOMPLETE DECISION SETS, not retrieval — see
  `decisions/speckit/brain-baseline.md` for the five atomic and two composite blind-agent runs that
  set that scope.

- **2026-09-04 — `dictionary` gains a group-context section; failure classes gain a 7th.**
  Issue #264 (the FR-023 probe and the registration path clamping the ancestor chain at opposite ends)
  produced three decisions worth keeping and, more usefully, **three rejected alternatives** — clamping
  inside the walk, truncating on a cycle, and refusing on depth alone — each rejected on measurement
  rather than taste. Class 7 (*removing a spurious gate unmasks whatever it was holding back*) is added
  with #264 as its reference instance: the false rejection was the only thing keeping unrepresentable
  contexts out of the store, so fixing it correctly is what exposed a silent merge behind it.

- **2026-09-04 (later) — `dictionary` query-side clamp: lead → guarded.** PR #367 added a debug-only
  assertion on the precondition the page had recorded as an unguarded lead, so the page said the tree
  was less protected than it is. Also records what was NOT done and why (a `group_ctx_path` type that
  makes the wrong key unrepresentable — a public-header change, out of scope for the fix), and that
  the collision check's FALSE-POSITIVE arm is the load-bearing one because that check rejects a
  dictionary.


- **2026-09-04 (later still) — the #289 pump gains a RUNTIME forcing seam; failure class 1 gains the
  FALLBACK sub-lesson.** Batch 11 (82 sites / 39 files) could not have been verified under the
  textual driver: that driver rebuilds once per arm, and one arm per site is the method rather than
  overhead, so an 82-site batch is 82 rebuilds. `run_window_then_ready` now takes an optional site
  label and honours `FIXPP_FORCE_WINDOW_MISS`, making forcing a runtime decision — one build, N runs.
  Recorded in `components/test.md` with the two things that make it safe: it is a **weaker** witness
  (so the textual driver is NOT retired), and its silence is ambiguous, so forcing **announces
  itself** and an unannounced run is `NO-SUCH-SITE` rather than a pass.
  ⚠️ **SUPERSEDED IN BATCH 12 (#289):** this entry originally read *"it exercises the primitive's
  forced path, not the site's own miss block"*. That was false when written — forcing always ran the
  caller's miss branch — and the seam has since changed besides. What forcing does and does not
  exercise is stated ONCE, at `run_window_then_ready` in `tests/support/pump_until_ready.hpp`.

  Class 1 gains: **a classifier's fallback is a claim, and a fallback set to the common case fails
  toward the easy answer.** `classify-289.py`'s enclosing-function walk returned `("TEST", "<none>")`
  when it exhausted — TEST-body being the shape with the simplest migration recipe — so three rows in
  a libFuzzer harness that links no gtest were being offered for a migration whose miss branch is
  `ADD_FAILURE()`. A correct row and a fallback row printed identically. This is the no-result path
  wearing a value, and it is why the unresolved case now has its own bucket outside every recipe.

- **2026-09-05 — batch 11's ARM PHASE found three defects in the INSTRUMENTS; the SITE defects were
  caught earlier, by the compiler.** ⚠️ An earlier wording of this entry said the batch found "none
  in the 82 migrated sites", which is false as written and contradicted by its own sibling commit
  (*"SIX REAL DEFECTS, ONE CLASS"*): six sites had a clock expression derived per FILE where C++
  scope is per SITE, and `*clock` bound to `::clock` from `<ctime>`. Those were found at BUILD time
  and fixed before any arm ran. The true statement is narrower and still worth keeping: **once the
  tree compiled, forcing all 82 miss branches found defects only in the drivers.** (1) `ci/pump-red-arm.sh` could report a false `SILENT` — `pipefail` plus
  `grep -q` in a pipeline exits 141 *when the pattern matches*, size-dependently, so it had shipped
  in batch 10 and passed on small arms. Recorded as a new bullet under failure class 1, because the
  tell is a CONTRADICTION (the matcher says "not found" while the diagnostic prints the text) rather
  than an error. (2) A timeout discarded the output, collapsing "reported then wedged" into
  "inconclusive"; the driver now reads the partial output and surfaces the wedge count on the summary
  line. (3) The arm timeout was a round 180 s where the competing quantity is `kQuiesceBudget` x the
  forced count — measured 48 for one label — so it manufactured three false timeouts.

  All three wedges turned out to be the SAME thing and it is worth keeping: forcing a miss wedged the
  run at an **unmigrated** `run_for(); … get()` later in the same test. That is #289's hazard shown
  live, and it is evidence for the remaining migration rather than against the migrated sites.

- ⭐ **A FORCING MECHANISM CANNOT MANUFACTURE THE STATE IT IS MEANT TO PRESERVE. Every claim about
  what forcing exercises is CONDITIONAL on the site's state at entry** (#289 batch 12). Three
  separate claims about `FIXPP_FORCE_WINDOW_MISS` — *it gives the drain something to quiesce*, *the
  drain is what resumes the frame*, *it reproduces a real miss's state* — were each written
  unconditionally, and each was false at the same site for the same reason: a future that was
  ALREADY READY before its window opened has no suspended frame for any forcing mode to preserve.
  The site was known and documented as the batch's exception in a sibling file at the time, so the
  two artifacts disagreed. ⚠️ **The unconditional form was written FIRST all three times**, twice
  by the author and once by the reviewer, which is why this is a class and not an oversight: the
  conditional reads like a hedge on a claim that feels structural, and it is not — it is the claim.

- ⭐ **"I DID NOT FIND X" AND "THERE IS NO X" ARE DIFFERENT CLAIMS, AND THE SECOND NEEDS A COMMAND
  ATTACHED** (#289 batch 12; ⚠️ **a REPEAT of batch 11's own lesson**, where a reviewer's "I did not
  find X" was twice restated as "there is no X" and the X was then found). Three times in batch 12 I
  told a reviewer that a phrase or a claim existed nowhere, without grepping in the same breath, and
  each time it was in the tree — once in the file whose whole subject was that claim. It is adjacent
  to *instruments fail toward clean* but distinct and needs its own name: **there, a tool ran and was
  broken; here no tool ran at all.** An absence is the one claim that cannot be checked by reading,
  because reading is what produced it. Attach the grep or do not make the claim.

- ⭐ **AN INSTRUMENT KEYED ON AN IDENTIFIER IS BLIND TO DUPLICATION OF WHAT IT NAMES** (#289 item D,
  batch 22; **class 13**). #289's sibling-helper census enumerates its population by DEFINITION SITE.
  Helper #5's file collapsed onto the shared seam, so the row read as retired — while a **copy** of
  that helper was still live in `first_frame_stop_test.cpp`, whose own comment said it had been
  *"copied rather than shared"* from precisely that file. The census was not broken and did not fail
  toward clean; the name it watched really was gone. ⚠️ **This is the third payment on one lesson.**
  Batch 21: an inherited obligation rested on a false premise. Batch 22: an item-D scope estimate came
  from a grep for a helper's NAME, and the name had survived a collapse that already happened. The fix
  first written down — *"open the definition before costing the work"* — was **too narrow**. The
  invariant is that **any population keyed on an identifier does not track copies of the thing the
  identifier names**, so enumerate by SHAPE at least once, and treat every *"copied rather than
  shared"* comment as the unregistered census entry it is.

- ⭐ **A GREEN RESULT DID NOT DISCRIMINATE, SO A COMPARISON WAS USED INSTEAD** (#289 item D). Migrating
  that copy onto the shared seam swaps an unguarded poll for a work-guarded pump. The cell's surviving
  assertion is on a *different* flag than the pump's predicate, so a predicate that silently stopped
  flipping would burn the full 5 s cap and **still pass**. Timing was the discriminator: 72/72/72 ms
  after against 70/71/72 ms before. An explicit 50 ms slice cost **exactly one slice** (+50 ms) —
  visible only because the before-figures existed. Take the baseline BEFORE the edit; it cannot be
  reconstructed afterwards.
