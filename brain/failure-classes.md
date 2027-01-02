---
type: Render Recipe
title: Recurring failure classes — what goes wrong here, and the check that catches each
description: A taxonomy, not a checklist. Each carries the condition that triggers it and the procedure that refutes it; the instances live outside this repo.
status: stable
refs:
  - tools/check_brain.py
  - tools/check_failure_class_scans.py
  - tools/check_line_citations.py
  - tools/check_dropin_blocks.py
codegraph_entry: []
---

# Recurring failure classes

**This page is a taxonomy, not a list.** These classes have produced most of the defects found in this
project — including several found *in the documents and tools built to prevent them*. Each entry gives
the **trigger** (when you are at risk) and the **procedure** (what refutes it). No counts, no instances.

> ⚠️ **The instances are deliberately NOT here.** They live in a private corpus of ~330 recorded
> defects and are queried at the moment of a trigger, not read up front. Copying a subset into this
> repo would create a second list that drifts from the first — which is class 4 below.

**Scan blocks.** Where a class's scanning heuristic is mechanical, the class carries it as a fenced `scan`
block: the pathspecs, the added-line patterns, and a known positive and a known negative.
`tools/check_failure_class_scans.py` runs every block over a diff's added lines; run its `--self-test`
first, and read the block format in its docstring. A hit is a lead to read at its site. No hit means no
block matched an added line, never that the class is absent: most classes have no mechanical form.

---

### 1. An instrument fails toward CLEAN

**The single most recurring class.** A check reports "no findings" because it *could not have reported
anything else* — a broken glob, a truncated corpus, a matcher that never matches, a shimmed tool that
prints `0` for a whole syntax.

- **Trigger:** you are about to believe a zero, an empty result, or a green.
- **Procedure:** **prove it can report non-zero first.** Run it against a case you know is positive —
  the unfixed tree, a seeded match, a deliberate mutant. Distrust a *uniform* result especially.
- ⚠️ **A proven PATTERN is not a proven TRAVERSAL.** A matcher demonstrated non-zero on a seeded case
  says nothing about whether the walk reached the corpus — a recursive grep does not descend a
  symlinked root, and a directory never entered is indistinguishable in the output from one that held
  no match. Assert how many files the sweep actually examined, and check whether any root is a link.
- ⚠️ **A self-test written from the implementation certifies the implementation**, bug included. Build
  fixtures from the real artefact, verbatim.
- ⚠️ **A CHECK THAT READS ITS EXPECTATION FROM THE THING IT CHECKS CANNOT FAIL.** The runtime form
  of the entry above, and it survives review because it looks like good hygiene — no duplication, one
  source of truth. If the expected value is built from the producer's own constant, a mutation moves
  **both sides together** and the comparison is inert. It recurs at successively wider scope on the
  same assertion: first the identifier, then the per-site clause, then the shared prefix constant —
  each fix removing one import and leaving the next.
  - **Trigger:** you are writing an expectation, and reaching for a symbol the subject also uses.
  - **Procedure:** spell the expectation out independently and accept the duplication — it *is* the
    mechanism. Then prove it: mutate the shared constant and require RED. A pin that imports
    anything from its subject must be assumed inert until a mutant says otherwise.
- ⚠️ **A POSITIVE CONTROL PROVES THE COMMAND RAN; IT DOES NOT PROVE THE CORPUS HOLDS THE ANSWER.**
  A zero can be done correctly: a different pattern, positive on the same corpus. It can still be
  wrong if the property is not decided in that corpus. 090's design note concluded "libstdc++
  hardening is off everywhere" from a grep of `cmake/`, `CMakeLists.txt` and `CMakePresets.json`,
  with `FIXPP_WERROR` as its control. But `_GLIBCXX_ASSERTIONS` is a **library default**, on when
  not optimising. No pattern over the project's build files could ever have reported it. A hard
  out-of-range subscript aborted in the debug preset, which was the first sign.
  - **Trigger:** you are concluding that a toolchain or library property is off because no project
    flag sets it.
  - **Procedure:** ask the compiler, not the build files. Preprocess with the real toolchain and
    flags, test the macro, and do it once per optimisation level the presets use.
  - ⭐ **Check what survives before rewriting the conclusion.** In 090 the premise was wrong and the
    decision was not: the defect was a stale but *in-range* index, which no bounds assertion sees at
    any level.
- ⚠️ **PRESENT IS NOT ACTIVE — a witness can prove a mechanism was LOADED and say nothing about
  whether it TOOK EFFECT.** When an instrument works by interposition, injection or overriding
  (LD_PRELOAD, a monkey-patch, a subclass, a mock registered in a container, an interceptor
  installed by a constructor), the natural proof is "did the thing get installed?" — and that proof
  is satisfied in configurations where installation succeeds and OVERRIDING DOES NOT.
  - **Trigger:** your evidence of instrumentation is existence — a file the injector wrote, a
    symbol present in the binary, a constructor that ran, a plugin that imported.
  - **Procedure:** require evidence written by the OVERRIDE ITSELF on the path under test, not by
    the mechanism's arrival. Ask what outranks you: a strong symbol beats a weak one, a sanitizer's
    allocator beats an LD_PRELOAD interposer, an earlier entry in a preload list beats a later one,
    an alternative allocator linked into the binary beats both.
  - ⚠️ **The scan that guards this is usually scoped too narrowly.** A repo checking that no *test*
    redefines the overridden symbol does not see a definition in *production* sources, which is the
    same link closure. Derive the scope from what the LINKER sees, not from where such code is
    expected to live.
  - **Where it lands when true:** the gate reports clean because nothing was ever measured, which is
    class 1 by a different door — and the positive control is the only arm that can tell, because
    it is the only one whose expected result is a FAILURE.
- ⚠️ **A REFUSAL IS ONLY AS WIDE AS THE ESCAPE IT CATCHES — and the escapes that matter exit
  SUCCESSFULLY.** A guard written to turn an unusable input into a named error is itself an
  instrument, so ask what reaches the interpreter *past* it. In Python the sharp edge is that
  `except Exception` does not cover `SystemExit` or `KeyboardInterrupt` (both `BaseException`), so a
  loaded module that calls `sys.exit(0)` does not raise past the guard — **it terminates the whole
  process with status 0**, and every downstream step reads that as success with empty output.
  - **Trigger:** you are guarding a plugin load, an `exec_module`, a config eval, a subprocess
    wrapper — anywhere foreign code runs inside your process and you wrote `except Exception`.
  - **Procedure:** enumerate the escape deliberately (`except (Exception, SystemExit)` catches the
    threat without swallowing an operator's ^C), and **write the arm that exits zero** — a fixture
    whose body is `sys.exit(0)`, asserted to produce the named refusal. A syntax-error fixture does
    not cover this: it tests a different branch and is the arm people write.
  - **And state the bound you did not close.** `os._exit()` is uncatchable by anything; when that is
    the residue, the surviving defence belongs one level out (a caller asserting the output is
    non-empty), named at both ends rather than assumed.
- ⚠️ **A THRESHOLD THAT FLAKES IS USUALLY ALSO BLIND, AND THE FLAKE IS THE HALF YOU NOTICE.** A
  wall-clock band derived as a *ratio to some other timeout* rather than measured against the
  behaviour rejects by machine load — the visible symptom, which gets an issue filed. Ask the other
  question: **what defect would this assertion let through?** #394's `EXPECT_LT(elapsed, 100ms)` on
  *"cancellation must be PROMPT, not merely eventual"* stayed **green** under a cancellation that
  resolved only after 50 extra scheduler dispatches — 0 ms of wall clock, the exact class it names —
  while going red at 357 ms on an instrumented lane with no defect at all. **Procedure:** find the
  load-invariant quantity and assert on that. Instrumentation slows each handler; it does not add
  handlers, so a count of `io_context` turns held at 2/1 across 27 runs spanning debug, TSan, idle
  and 4× oversubscription. ⚠️ Fixing only the false-RED leaves an assertion that still cannot fail,
  and makes it look repaired.
- ⚠️ **A BOUND THAT IS LEXICALLY OUTSIDE THE THING IT BOUNDS MAY BE INSIDE IT AT RUNTIME.** A bounded
  driver around a blocking call bounds nothing if the blocking call ends up executing *on the driving
  thread*, inside a handler that driver dispatched: the driver never gets another turn, and the bound
  it looks like it has is never re-tested. Reading the source suggests a bound; only running the
  wedge shows there is none. **Procedure:** inject a defect the wait cannot recover from and time it.
  If it hangs, the outer bound was decoration.
- ⚠️ **A RESIDUAL BUCKET GOING TO ZERO IS NOT THE CLASS GOING TO ZERO.** When a sweep classifies on
  axes that do not encode the mechanism you fixed, the sites it puts in "your" bucket are the ones
  that happened to land there. Say which bucket moved, not which shape is done — and check whether
  the sweep can even *see* the shape (a `.get()` on a range-for variable over a container of futures
  is not a receiver most sweeps can trace to its spawn).
  **Closed for this instrument in #289 batch 20, and the fix is the general lesson: give the sweep
  an axis for the MECHANISM.** `ci/pump-get-sweep.sh` gained a call-site-scope axis (is the `.get()`
  inside an `awaitable`-returning function or lambda?) and container tracking. Teaching it the
  receiver shape moved a whole population of previously-invisible sites into the candidate list,
  among them the coroutine-side wedge shape, in a file batch 19 never opened. Current figures:
  `bash ci/pump-get-sweep.sh --disposition`.
  ⚠️ **The scope discriminator must be STRUCTURAL — the return type — not keyword presence.** "The
  enclosing scope contains a `co_await`" is satisfied by a TEST body that merely *spawns* a
  coroutine, so it marks the caller-side `.get()` after that lambda's closing brace as coroutine-side
  and reports nearly the whole corpus. Both readings pass a hand-check; only a control that puts one
  `.get()` inside the lambda and one immediately after it separates them.
- ⚠️ **A NEW AXIS WHOSE HEADLINE IS A ZERO NEEDS A KNOWN-NON-ZERO CORPUS, AND THE OLD TREE IS ONE.**
  Batch 20's axis is meant to report **zero** coroutine-side candidates, and a zero is exactly what a
  broken traversal or a wrong root also produces; its synthetic controls prove only that the axis
  *can* say CORO. `ci/red-arms/batch20-coroutine-axis.sh`
  runs the **current** instrument against `tests/` at the pre-batch-19 commit — where the same sites
  were unguarded — and requires non-zero. Same instrument, older corpus: a git object is immutable,
  so the pin is a fixed corpus rather than a claim that rots. Extract only the corpus; checking out
  the whole old tree would run the OLD instrument and pass by construction.
- ⚠️ **A GREEN SUITE IS EVIDENCE ABOUT THE EXECUTABLE YOU RAN, NOT ABOUT THE DIRECTORY IT IS NAMED
  AFTER.** One source directory routinely fans out into several test binaries, and the one whose name
  reads like the directory is rarely all of it. Reporting "`<dir>_tests` N/N" then reads as coverage
  of the change's blast radius when it is coverage of a *subset chosen by a build file you did not
  open* — and the cells outside it can be exactly the ones the change breaks, because nothing about
  the failure distinguishes "not run" from "passed". **Derive the target list from the build system**
  (`ninja -t targets`, the `add_executable` set) rather than from the directory name, and say which
  binaries a green covers. In this repo one directory's cells sit in ten separate executables.
- ⚠️ **A control set thorough about ONE of an instrument's configurations proves nothing about the
  others.** If the instrument is parameterised — two closing markers, two directories, two presets,
  two file classes — then "the controls pass" is a claim about whichever parameter the controls
  happened to use. Enumerate the configurations the *real run* uses and require a control per
  configuration; a suite that is exhaustive within one of them still reports PROVEN while another is
  broken.
- ⚠️ **A CORRECT INSTRUMENT WATCHING A CONDITION NOTHING CAN VIOLATE FAILS TOWARD CLEAN JUST THE
  SAME**, and it arrives from the opposite direction — not a broken check, a sound one whose subject
  cannot go wrong. #289 batch 18 built exactly the barrier its own design argument called for (expose
  `mock_clock`'s parked-waiter count, since `advance()` already computes the woken set) and had to
  remove it: at BOTH sites it was written for, a mutation that should have made it fire left the cell
  GREEN, because the mock clock is monotonic and those cells assert on total elapsed time rather than
  on a per-advance wake. **The argument was sound; the measurement killed it.** So the trigger is not
  "does this check look right" but *"show me the mutation that makes it RED"* — and if there is no
  such mutation in the tree, the check is an assertion that cannot fail and does not ship.
- ⚠️ **A ROUND-TRIP THAT SEEDS EVERY FIELD OF A CATEGORY WITH THE SAME VALUE CANNOT SEE A SWAP WITHIN
  THAT CATEGORY.** A builder that writes member A under member B's tag, and B under A's, puts the same
  bytes at both tags, so both value assertions pass. The suite still catches swaps across categories
  and between strings seeded by name, so its recorded mutants go RED and the blind half never shows.
  - **Trigger:** a cell sets two or more fields to one literal (`'1'`, `"10.5"`, `true`), and its
    record claims the suite detects a swapped tag.
  - **Procedure:** seed every field of a cell with a value distinct on the wire, across categories
    (a decimal derived from its own tag, a char from the field's enum domain not yet used in the
    cell). Make the generator refuse a cell with a duplicate, and prove the refusal fires by forcing
    the old scheme. Then prove the claim with a same-category swap mutant: RED against the new cells,
    GREEN against the old ones.
  - **Instance (PR #690, Gate B round 1, F2 and F3).** The v42 builder round-trip seeded every char
    `'1'` and every decimal `"10.5"`, and its recorded swap mutant used two strings. A 44↔53 swap in
    the compiled `Advertisement` builder and a 13↔21 swap in `NewOrderSingle` went RED only after the
    reseeding. The 077 BL/BO/BR cells had the decimal half; the rest of the 077 suites is fixpp#692.
- ⚠️ **AN INSTRUMENT WHOSE RESIDUAL RISES WHEN YOU FIX A SITE IS MISCOUNTING, AND THE DIRECTION IS THE
  TELL.** `ci/pump-get-sweep.sh` matched `using R = decltype(fut.get());` as a `.get()` call — an
  UNEVALUATED operand — and that idiom is part of the settled value-helper recipe, so every migrated
  value helper ADDED a row to the residual it was reducing. Nothing in the count looked wrong; only
  the sign of the change did. **Before believing a residual, migrate one site and check the number
  moved the way you expect.**
- ⚠️ **Controls anchored to REAL artefacts assert a contingent fact about today's tree; controls built
  from SYNTHETIC fixtures assert a property of the instrument.** Prefer synthetic. A real-file anchor
  fails when the tree legitimately changes, and a later reader cannot distinguish a rotted anchor from
  a broken instrument.
- ⚠️ **WHEN THE INSTRUMENT IS A PREDICATE OVER A GRAMMAR, ENUMERATE THE PRODUCTION — NOT THE EXAMPLES
  YOU CAN THINK OF.** A fix's own controls are written by whoever held the wrong model, so they
  inherit its blind spot, and brainstorming cases samples exactly the model that was wrong. Reading
  the production is the only step that does not. #289 batch 17: a lexer read every `'` as opening a
  character literal, so a C++14 digit separator (`10'000`) started a literal that ran to the next
  apostrophe and blanked every intervening line, code included. The fix shipped with controls for
  `10'000`, `0x1F'FF` and `u8'0'` — and a reviewer immediately produced `.1'0`, which the grammar
  admits (`fractional-constant: digit-sequence_opt . digit-sequence`) and which the fix still ate.
  The examples were the wrong instrument for choosing examples.
- ⚠️ **A FORMATTER CHANGES WHAT A SOURCE-READING INSTRUMENT SEES WITHOUT CHANGING WHAT THE PROGRAM
  DOES, so run those gates AFTER formatting.** C++ concatenates adjacent string literals and
  `clang-format` splits one that crosses the column limit; a gate harvesting "the last string literal
  in the call" then reads only the tail. #289 batch 17's label-uniqueness gate was GREEN before
  `clang-format` and reported a nonexistent duplicate after it — and the same defect has a
  fails-toward-clean sign: two sites carrying the SAME label, one split and one not, harvest as `tail`
  and `full` and read as DISTINCT. The runtime value never moved; only the instrument's view of it did.
- ⚠️ **A FIX for a false-clean is itself an instrument change, and routinely introduces the NEXT
  false-clean.** Measured: one detector took three rounds, each remedy creating the next hole —
  anchoring on one physical line, then swallowing a region whose parens were unbalanced *inside a
  string literal*, then leaking guard state across functions because the previous fix narrowed a
  window instead of removing the assumption. **Re-run every earlier control after each fix, and add
  the new mode as a control before believing the fix.** A remedy that only closes the reported case
  is class 2 wearing an instrument's clothes.
- ⚠️ **A CLASSIFIER'S FALLBACK IS A CLAIM, AND A FALLBACK SET TO THE COMMON CASE FAILS TOWARD THE
  EASY ANSWER.** This is the no-result path wearing a value: the search does not return "empty", it
  returns *the answer most rows have*, so a row the instrument could not classify is indistinguishable
  in the output from one it classified correctly. Measured in `classify-289.py`: the walk that finds a
  census site's enclosing function returned `("TEST", "<none>")` on exhaustion, and TEST-body is
  exactly the shape whose migration recipe is the simplest — so three rows inside an
  `extern "C" int LLVMFuzzerTestOneInput` harness that links no gtest were offered for a migration
  whose miss branch is `ADD_FAILURE()`. **Two independent causes** put them there (a signature regex
  that `extern "C"` defeats, and a lookahead the function sits beyond), and neither was visible,
  because a correct row and a fallback row printed identically. Give the unresolved case its **own**
  value, outside every recipe bucket, so a consumer filtering on the recipes drops it instead of
  migrating it — and add a control that fails if the fallback is reverted, since a control asserting
  the common case would have passed the whole time it was wrong.

- ⚠️ **AN ORACLE'S ERROR ROUTED INTO THE "NOT APPLICABLE" BRANCH IS THE SAME FALLBACK, AND IN A GATE
  IT FAILS OPEN.** The classifier's-fallback form above, applied to a trust decision. In fixpp#490's
  first fix, `git rev-parse` failing was read as "not a git tree", and that branch keeps the old,
  permissive behaviour. So the stale pin the patch exists to refuse resolved at rc 0 again. The
  realistic trigger needed no caller action: git refuses a repository it considers of *dubious
  ownership*. **Procedure:** enumerate the oracle's outcomes (answer / legitimately absent / could not
  tell) and give *could not tell* its own branch, which refuses. Prove "absent" positively, e.g. that
  no `.git` exists at or above the root. Then force the failure (`GIT_TEST_ASSUME_DIFFERENT_OWNER=1`,
  a nonexistent `GIT_DIR`) and require the refusal. (PR #496, Gate B round 1.)

- ⚠️ **A SHELL PIPELINE CAN TURN A SUCCESSFUL MATCH INTO A FAILURE, AND IT DOES SO ONLY ON LARGE
  INPUTS.** Under `set -o pipefail`, `printf '%s' "$out" | grep -q PATTERN` exits **141** when the
  pattern MATCHES: `grep -q` stops at the first hit and closes the pipe, `printf` takes SIGPIPE, and
  pipefail propagates it. Measured in `ci/pump-red-arm.sh`, where the `else` branch reads *"NO
  REPORT — the miss branch did not announce itself"*: three correctly-migrated sites were reported
  SILENT. **It is size-dependent**, so it had shipped a batch earlier and passed every time — with
  little output `printf` finishes before `grep` exits. A fixture-sized self-test cannot see it.
  Use a herestring (`grep -q PATTERN <<<"$out"`). ⚠️ **The tell is a contradiction, not an error**:
  the matcher says "not found" while the surrounding diagnostic prints the very text it wanted —
  chase that rather than re-reading the pattern.

  ```scan
  name: 01-pipefail-grep-quiet
  paths: *.sh *.bash .github
  match: \|\s*(command\s+)?[ef]?grep\b[^|;&]*\s(-[A-Za-z]*q[A-Za-z]*|--quiet|--silent)\b
  seed: ci/seed.sh
  positive: if printf '%s' "$out" | grep -q 'NO REPORT'; then
  positive: printf '%s' "$out" | command grep -Eq 'a|b' && ok=1
  negative: if grep -q 'NO REPORT' <<<"$out"; then
  negative: printf '%s' "$out" | grep -c 'NO REPORT'
  note: A lead: the exit is 141 only under set -o pipefail (GitHub run: steps use it by default) and only when the producer is still writing; read the script for pipefail, then use a herestring.
  ```

- ⚠️ **Ask what the instrument does when it finds NOTHING — and require that to be an error.** An
  extractor that runs to EOF, a query that returns empty, a matcher that never fires: if the
  no-result path exits 0 and yields a value, the value is wrong and confident. **Fail closed**, then
  mutate the tool to confirm the closed path is reachable.

- ⚠️ **A CLASSIFICATION REACHED BY FALLBACK IS NOT A MEASUREMENT, EVEN WHEN IT IS RIGHT.**
  `ci/pump-get-sweep.sh`'s container path never parsed the spawn executor: `_PUSH_SPAWN` captured
  only the container name, so `base` was the tail of the push statement (`use_future));`). That name
  is in no executor set, so every container row fell through to `THREAD-IN-FILE` or `CALLER-ONLY` by
  one boolean — for a whole batch, on a corpus where those answers happened to be correct. It never
  failed toward clean **only because both fallbacks are the escalating ones**; the same defect on a
  `thread_pool`-filled container is a *positive dismissal*. **The tell is not a wrong output, it is
  an output that does not depend on the input** — mutate the extractor and check that some row moves.
  ⚠️ And when the fix converts escalations into positive dismissals (7 rows, `THREAD-IN-FILE` →
  `THREADED`), read every one by hand: correcting an instrument in the *safe* direction is still a
  change in the *unsafe* direction for the rows it reclassifies. (#289 batch 21.)

- ⚠️ **A phrase grep over comments cannot see a phrase that WRAPS.** In fixpp#495's Gate B, round 2's
  check for a stale claim (`git grep -n -i 'heap pimpl' -- include src` must be empty) was already
  empty on the UNFIXED tree. The phrase in `reify.cpp` was split `heap` / `// pimpl` across two
  comment lines, so round 1's sweep, which used the same grep, had missed it too. **Procedure:** before
  searching, join each line wrap with its comment leader (`//`, `#`, `*`, `>`) into a single space,
  then match `word[\s-]+word`. Prove the search finds the known site on the unfixed tree first.

- ⚠️ **A PIN ON A CI GATE STEP'S GUARD, KEYS AND SENTINEL IS SATISFIED BY A STEP THAT DOES NOTHING.**
  A workflow pin that checks the step's name, its `id`, its `if:` guard, its key set and the body of
  the sentinel that reads its outcome looks complete, because it covers everything that decides
  *whether* the step runs and *how* its result is read. It does not cover *what the step runs*.
  Replace the step's `run:` with `true` and every pinned field is unchanged: the step succeeds having
  scanned nothing, the sentinel reads that success, and the gate is green over no measurement.
  - **Trigger:** you are pinning a CI step that is itself a gate (a census, a lint, a scan), or
    reviewing such a pin, and the pinned fields are all identity and wiring.
  - **Procedure:** pin the step's exact `run:` string as well, and give the pin a mutant that
    replaces the command with `true` and must go RED. A mutant that edits the guard or the keys
    does not exercise this: it is the arm that changes what the pin already watches.
  - **Instance (fixpp#530, PR #539, Gate B round 4).** The ODR census step in `tier1.yml` was pinned
    on its name, id, guard and keys, and the pin stayed green with `run: "true"`. The pin in
    `ci/test-tier1-python-policy.sh` now compares the exact `run:` string, and its mutant M115
    replaces the census command with `true` and must be refused.
  - **Sibling.** Class 17: the no-op step is an alias that shares every proxy the pin compares. Class 6:
    a `continue-on-error` step and a skipped one are the same green without a measurement.

- ⚠️ **A WITNESS FOR A PUMP STEP THAT ORDERS TWO REAL-TIME EVENTS FAILS IN BOTH DIRECTIONS UNDER LOAD.**
  The cell puts the event that completes the awaited call and the event under test on timers a
  fraction of a window apart. A descheduled slice or a late window reorders them. The cell then fails
  on a correct tree under load, and also lets the deletion mutant pass. A repeat run on an idle
  machine shows neither, because the timers keep their order there.
  - **Trigger:** you are writing a cell that proves a pump step ran (a window run once more, a drain,
    a re-take), and the work it watches is posted by a timer or a sleeping thread.
  - **Procedure:** make the step under test the only thing that can dispatch the witnessed work. Use
    a counting test double whose first `ready` answer posts the witness, with no timers. State how
    many not-ready answers come first as a condition, with the recipe that re-derives it from the
    helper's calls, never as a number. Prove it under CPU contention: the deletion mutant, a witness
    that is never posted, and a double that is ready from its first call must each be RED, and the
    clean tree GREEN. A fake that a timer still makes ready closes only the vacuous-pass half.
  - **Instance (fixpp#602, PR #648, Gate B rounds 1–2).**
    `PumpWindowMiss.RecoveredWaitRunsTheWindowOnceMore` first used two real-time timers. A fake future
    made ready by a timer closed only the half where the mutant passed. A counting fake future with no
    timers closed both.

**The same class, in a benchmark: a timing row that never runs the code it is cited for.**
- A flat paired delta reads as "no cost". It is only evidence if the timed loop reaches the changed path.
- The 090 case (PR #494, Gate B): the existing reify row passed a view with no MsgType, so `reify()` returned before the factory it was cited for.
- **Procedure:**
  - Prove the bench reaches the path: a mutant that slows or deletes the path must move the number, or trace one iteration.
  - Size small moved work with an attribution bench that times it alone. A small cost inside a large, noisy call is below resolution, not absent.

**The same class, in the shell that runs the instrument: a list that zsh never splits.**
- zsh does not word-split an unquoted `$var`. A file list or a flag string held in one variable reaches the command as ONE argument, so a loop runs once over a name no file has, or the compiler gets one unknown option. The instrument then examines nothing and can print a clean result.
- The B14 case (PR #558, fixpp#481), twice: a flag-order probe got `-Wno-x -Wall` as a single argument and "passed" on `unknown warning option`; a clang-tidy re-run over a `$files` list reported **0 findings**, the pre-existing ones included. Both were caught only because the zero was implausible.
- **Trigger:** a command line in a zsh session (this repo's shell) expands a variable that holds more than one word.
- **Procedure:**
  - Expand explicitly: `${=var}` for a space-separated string, `${(f)var}` for a newline-separated list, or an array.
  - Then prove the expansion: the run must report a finding you know is there (a pre-existing finding, or a seeded one), or must print the count of items it actually processed.

**The same class, in a status witness: a `done` row witnessed by its precondition, not its property.**
- A witness for a value claim that only checks the field is present passes when the value is wrong. A witness for a completeness or identity claim that uses headline samples, a per-class tag set, or an oracle read through the code's own loader passes when an entry is dropped, swapped or misnamed. The row reads `done` and its witness cannot fail on the claim it is cited for.
- The 094 case (PR #620, Gate B rounds 2–5): four rows had this shape. TC-012 checked that tag 97 was present, not that it was `Y`; TC-014 did the same for 141; D-003 sampled headline messages; D-008's census compared tag sets read through the codegen loader. Each earlier review had marked the row OK without reading the assertion.
- **Trigger:** you are flipping a catalogue row to `done`, or reviewing a flip, and the witness is a test that already exists.
- **Procedure:**
  - Read the assertion, not the test name. For a value claim, assert the value. For a completeness claim, compare against an independent walk of the source.
  - RED-prove the witness with a mutant that keeps the precondition and breaks the property: `97=N`, two tags swapped, the loader dropping one field.
- **Sibling.** Test-shape item (g) in the parent's `.claude/agents/phase-implementer.md` is the implementer-facing copy.

**The same class, in a static analyzer: a translation unit the tool gave up on, reported as clean.**
- cppcheck can stop analysing a whole TU when its parser cannot build an AST for one construct. The run then reports no finding for that file and does not fail. The abort shows up only as an `internalAstError` line, which a filtered or `--quiet` run may not print.
- The 096 case (PR #638, verify): a braced-init vector of C++20 designated initializers, written inline as the expected value of a gtest `EXPECT_EQ`, made cppcheck abort the vlatest witness TU. Both 2.13 and 2.22 abort on it. Seeded controls placed before and after that line were not reported. The first control run was also void: it was seeded in a header and ran without `--library=googletest`.
- **Trigger:** a static analyzer reports a TU clean, especially a test TU dense with macros and C++20 initializers.
- **Procedure:**
  - Run the analyzer per TU through a one-entry compile database, with seeded controls in the TU itself (one before the suspect construct, one after). Both must be reported before the zero counts.
  - If they are not reported, hoist the braced-init value out of the macro into a named `const` local, then re-run the controls.

### 2. A fix that replaces a wrong claim with a NEW claim reproduces the defect

Rounds of review converge only when a claim is **deleted**, not refreshed. A corrected claim is still a
claim, and it rots on the same schedule as the one it replaced.

- **Trigger:** you are about to fix a wrong statement by writing a truer statement.
- **Procedure:** ask whether the statement is needed at all. Prefer **the condition plus the command
  that re-derives it** over any value. A deletion cannot manufacture the next round's finding.

### 3. A document may record a PROCEDURE; it may not record a RESULT

Counts, byte offsets, "N sites", pasted output — all go stale, and **silently**, because nothing
re-runs a document. What follows from *structure* cannot rot; what follows from a *caller* can.

- **Trigger:** you are about to write a number, a list, or a measurement into a document.
- **Procedure:** keep the condition and the recipe; delete the answer. If the number is load-bearing,
  say so and name the command that regenerates it.
- **Provenance is a result too.** "Unedited", "kept green", "no test is rewritten by this change" are claims about a diff that is still growing, and any later commit in the same PR can falsify them.
  - In PR #494's Gate B, a round's own comment fix made its "UNEDITED" note false.
  - Write the condition a reader can re-check, such as "exercised by `<cell>`", never the history.

### 4. A copy propagates a claim that is false at the new site

A doc that quotes governing text — a constitution article, a sibling's contract — goes false the moment
the source is amended, and **nothing links the two**. A "verbatim because normative" quote reads as
*more* authoritative and is checked *less* often.

- **Trigger:** you are about to reproduce text, a type, or a rule that something else owns.
- **Procedure:** link, don't copy. If you must copy, name the source and the date, and expect it to rot.
- **Scanning heuristic:** grep for `verbatim`, `normative`, `quoted`.

  ```scan
  name: 04-copy-words
  paths: . :(exclude)brain/failure-classes.md
  match: (?i)\b(verbatim|normative|quoted)\b
  exclude: (?i)^(?!.*\b(verbatim|quoted)\b)(?!.*\bnormative(?!\s+references\b|\?)).*\bnormative(\s+references\b|\?)
  seed: spec/seed.md
  positive: The rule below is quoted verbatim from the design doc.
  positive: ## Normative References (the first entry is quoted verbatim from the design doc)
  positive: | Normative? | the normative order is restated here |
  negative: The rule below links to the design doc that owns it.
  negative: ## Normative References
  negative: | Section | Title | Normative? | Catalogue IDs | Gap note |
  note: This page is excluded because its own scan blocks carry the words as known positives; read an edit to this page by hand.
  note: The exclude drops a line only when every match on it is the Spec-Kit template's "Normative References" section title or its "Normative?" column: those name a section and a column, they copy nothing. A line that also carries another of the words is still reported.
  ```

- ⚠️ **WHEN A RULE IS NARROWED, A SWEEP FOR ITS WORDING FINDS THE SITES THAT STATE IT, NOT THE SITES
  THAT CITE OR REGISTER IT.** The amendment lands where the rule is owned (a header comment, a
  ruling), and the fix then searches for the rule's phrasing to correct the copies. A copy that
  restates the rule is found. A surface that names the rule only by its identifier is not: a B&L
  row's witness list, a coverage-index row's witness column, a catalogue row, a brain component
  page's register of the documents that describe the component. Each goes on presenting the
  unconditional rule, or the witnesses of its unconditional half only, and no grep for the old
  wording or the new one can reach it.
  - **Trigger:** a change narrows, qualifies or adds an exception to a rule that other documents
    already cite: a ruling, a B&L row, a contract sentence.
  - **Procedure:** derive the surface set from the rule's identifiers, its witnesses and its
    registers, not from its wording. Grep every identifier it carries (the ruling, its B&L row, the
    decision that narrows it) across `spec/`, `brain/` and `.specify/`. For each hit read the witness
    and register columns as well as the prose, and require the exception's own witness to be named
    wherever the rule's witnesses are listed. Keep that grep in the design record as its derivation
    recipe, so the next narrowing reaches the same set by construction. ⚠️ One ruling number can
    name different rulings in different notes; read which one each hit means before flagging it.
  - **Instance (PR #609, B28, Gate B rounds 1–2).** D-OUT-7 (ruling R-21) narrowed B41's R-6: a
    `store()` call that a cancellation ended may return earlier. The header and `B-538-3` carried the
    narrowed form, but the note's §6.4 document set came from a grep for the 059/D7 disposition,
    which reaches no surface that states R-6. Round 1 (`research/reviews/opus_pr609_1_triage.md`,
    RC-1) found `B-563-4`, catalogue `APP-002`, the coverage-index row and the R-6 bullet of
    [components/session](./components/session.md) still unconditional, and its fix searched by the
    order phrase. Round 2 (`research/reviews/opus_pr609_2_triage.md`, RC-C) found what that phrase
    could not reach: no witness list named the cell that witnesses the exception
    (`LockGrantPin.EmittedWhileQueuedAtTheLock_ReturnsStoreCancelled`), and no brain page registered
    `.specify/2e-msgstore.md` Appendix Z2 §1, which states the same rule.
  - **Sibling.** Class 20's guard-scope form: derive a set from the artifact that defines it, not
    from the cited case. Class 13 is the inverse key: a census keyed on a name misses a copy under a
    different name, where this sweep, keyed on wording, misses a citer that carries only the name.
- ⚠️ **WHEN A CHANGE MOVES WHAT A STORE HOLDS, A DECLARATION WRITTEN FROM ITS READERS OR FROM THE
  ISSUE'S EXAMPLES MISSES THE KEYS WHOSE CONTENT MOVED.** A change edits how a store, table or cache is
  filled: which keys exist, or which definition a key resolves to. Its declared effects (B&L rows, C-ABI
  clauses, the version entry) are written from the readers the change touched, or from the shapes the
  issue reported. But every entry point that reads a moved key moves with it, a writer that reads the
  store to check a write included, and which answers change is set by the condition under which the
  content moved. That condition is in the code the change deletes or replaces. A list of readers or of
  reported shapes is a sample of it, and the effects outside the sample stay undeclared.
  - **Trigger:** a change edits how a store, table or cache is populated, and its records declare the
    effects per reader or per reported case, with no condition stated.
  - **Procedure:**
    - Diff the store's population before and after (which keys, which values), read from the code the
      change deletes or replaces.
    - Write one mechanism sentence from that diff: the condition under which a key's content moved. Use
      it at every surface that declares the effect.
    - Check every public entry point that reads the store against that sentence, the writers included.
      Give each changed answer a cell that is RED on the base. A predicted RED that does not appear
      narrows the sentence to what was measured.
  - **Scanning heuristic:** in a change's declared effects, look for a list of functions or of example
    inputs with no condition; then look for an entry point that reads the same store and is not on the
    list.
  - **Instance (W2, PR #768, Gate B O-1 then O-6, rulings R-W2-57 and R-W2-59).** D-665-1 fills the
    group context store from per-occurrence captures. Round 1 (O-1) found that the C writers
    `fixpp_msg_commit` and `fixpp_entry_set_data` move with it and nothing declared it; the fix listed
    readers and the issue's shapes. Round 2 (O-6) found that text still named shapes instead of the
    condition: five effects stayed undeclared, two of them calls that had succeeded and now fail. Closed
    by one mechanism sentence, the shared-tag condition of `B-665-1` and `version.h`'s 1.20 entry,
    after cells for it were RED on the base. See [components/wire](./components/wire.md).
  - **Sibling.** The narrowing form above derives the surface set from a rule's identifiers; this form
    derives the condition itself, before any surface set exists. Class 10 (ask the question once per
    effect) and class 20's guard-scope form (derive a set from the artifact that defines it).
- ⚠️ **ONE SENTENCE ABOUT WHAT TWO FUNCTIONS DID BEFORE A CHANGE IS TRUE OF ONE AND FALSE OF THE OTHER.**
  The change gives two functions the same new behaviour, so its summary puts them in one sentence and
  gives them one past as well. The past is copied from the function the author read. Rewording the
  sentence keeps the shared subject, so the next round finds the other function's half false again.
  - **Trigger:** a version entry, a B&L row or a PR body says what calls did before a change, and its
    subject is more than one function ("the two loads", "both setters").
  - **Procedure:** describe each function separately, where it is declared, from its own code at the base
    commit. Never put two in one sentence. In a summary, state only what is refused or returned now, and
    leave the past to those descriptions.
  - **Instance (PR #788, Gate B rounds 1 to 3).** The C-ABI 1.22 entry said of both dictionary loads that
    a definition that reaches itself overflowed the stack. The overlay load already refused one. The fix
    deleted the shared past from `version.h`; `dict.h` keeps it, one paragraph per call.
  - **Sibling.** The two forms above lose a surface or an effect; this one has every surface, and a
    subject too wide for its predicate.
- ⚠️ **A PUBLIC SENTENCE CHECKED ONLY AGAINST THE CASE IT WAS WRITTEN FOR IS FALSE IN ANOTHER THE CODE
  TELLS APART.** The author has one setting, state or message type in mind, and the sentence reads as a
  rule for all of them. Each text that restates it carries the same gap to another reader, and a fix that
  checks one more combination leaves the next one standing.
  - **Trigger:** you are writing or correcting a sentence that tells a user what the code does: a B&L row,
    a public header comment, a version entry, a PR body.
  - **Procedure:**
    - Before writing, list the cases the code tells apart, from its own conditions: settings, roles,
      states, message types, PossDupFlag(43)=Y or not. Check the sentence against each. Where one fails,
      narrow the sentence or delete the promise.
    - State the rule once, in one place. Every other text points to it instead of restating it.
  - **Instance (109, PR #789, Gate B rounds 2 to 4).** Sentences about an unusable MsgSeqNum(34) failed
    first in combinations of frames, then under settings, dictionaries and phases nobody had listed, then
    for another type of frame. The head of the B&L's section 109 now states once what comes first; its
    rows and the header comments point there.
  - **Sibling.** The form above is a subject too wide across functions; this one is too wide across the
    cases of one behaviour. Class 10 is the same gap in an assessment.

### 5. A correction can carry the same bias as the claim it corrects

Finding one real error licenses neighbouring "corrections" that were never checked. **A fossil list
that over-reports is not the safe direction** — it spends the reader's trust, and it can point at a
"fix" that breaks a working invariant.

- **Trigger:** you just found one error and are writing up several.
- **Procedure:** re-derive **each** neighbouring claim independently against source. Check the
  *qualifier*, not just the number.

### 6. The reviewed artifact may not be the shippable one

A green run on an older commit, a doc amended in a different tree, a self-reported cost that cannot see
delegated work, a gate that skipped rather than passed.

- **Trigger:** you are about to accept evidence produced somewhere other than where the change lives.
- **Procedure:** check the SHA, the tree, and the *scope* of what ran. `continue-on-error` makes an
  `exit 1` inert; a path-skipped required check never reports at all.

### 7. Removing a spurious gate unmasks whatever the gate was holding back

A rejection you have *correctly* proven wrong is still a rejection. Deleting it is right, and it also
lets input reach code behind it that has never run on that input — code whose own correctness was never
tested there, because nothing ever got that far.

- **Trigger:** you are about to make something loadable, reachable, or acceptable that previously was
  not — fixing a false rejection, widening a filter, relaxing a guard proven over-strict.
- **Procedure:** ask what sits BEHIND the gate that has never seen this input, and test *that*, not
  only the gate. Diff acceptance in both directions: enumerate what the old code rejected and the new
  code accepts, then check each one is handled correctly downstream.
- ⚠️ **The unmasked defect usually has the OPPOSITE polarity.** The gate failed closed, so what it hid
  fails open — a rejection becomes a silently wrong answer rather than a louder rejection. Verifying
  "the thing I fixed now works" cannot see it; only the acceptance diff can.

### 8. Consolidating N copies dissolves the population an audit asserts over

Deduplication is usually unambiguous progress: one definition instead of six, one place to fix a bug.
What it also does — silently — is empty out any instrument whose job was to compare the copies. That
instrument does not report "my population is gone"; it reports whatever its extractor does on inputs
it was never designed for, and the reading of that output is usually "clean" or "broken", neither of
which is "this check no longer has anything to check".

- **Trigger:** you are hoisting a constant, extracting a shared helper, or collapsing duplicated
  blocks — and somewhere there is a consistency check, a byte-identity audit, a "these must agree"
  test, or a lint keyed to the duplication.
- **Procedure:** run that check BEFORE and AFTER. Then make the after-state *coherent* rather than
  merely quiet. The choices are to retire the check with its reason recorded, or to re-aim it at what
  the consolidation now makes true.
- ⚠️ **A SELECTOR THAT WAS EXACT BECOMES A PROXY.** This is the specific mechanism, and it is easy to
  miss because the selector's text does not change: a population picked by "the file mentions `X`" is
  identical to "the file DEFINES `X`" exactly while every mention sits beside its definition.
  Consolidation breaks that equivalence in one step — every former definer still *uses* the name — so
  the selector keeps matching and starts meaning something else.
- ⚠️ **An empty population is only evidence if the instrument is shown able to report a non-empty
  one.** Retire the population, keep a synthetic positive control that constructs the thing the
  selector looks for and requires it to be found. Otherwise "empty" and "broken" print identically —
  which is class 1 reached by a different road.

- ⚠️ **A HARNESS THAT RELOCATES THE THING UNDER TEST BREAKS WHEN THAT THING GAINS AN IMPORT.** The
  consolidated helper is resolved at runtime relative to the script, so a harness that copies or
  mutates the script into a temp directory now dies with a module-resolution error — which its own
  assertion reports as "the scanner failed", i.e. the right verdict for the wrong reason. Run the
  harness after the consolidation, and make the sandbox carry the module.

**Reference instance:** #289 batch 10. `kWindowMissSentinel` was copy-defined in three test files and
`audit-copy-span.sh` asserted byte-identity over the span containing it. Hoisting the constant into
`tests/support/pump_until_ready.hpp` left all three files still *mentioning* the name, so the
bare-token selector still selected them while the span they were selected for no longer existed —
three `EXTRACTOR FAILED` lines. The fix was to make the selector match the definition, not the token;
the FULL population is now empty by construction, and the control that builds a synthetic definer each
run is what makes that emptiness readable.

---

### 9. A correctness fix leaves the OLD rule standing on the path that lacked the information

The usual shape of a boundary fix is: thread in the thing the rule needed — a dictionary, a real
parent context, an actual bound — and compute the answer properly. That fix lands on the branch that
now has the information. The branch that never will keeps the old rule, and keeps it *silently*,
because nothing about it looks unfinished: it still compiles, its tests still pass, and within a
release or two somebody writes a waiver explaining why it is acceptable. At that point the leftover
has acquired the appearance of design, and the next reader — including the next reader who is
looking straight at it — will treat it as a deliberate degradation rather than as the fragment it is.

- **Trigger:** you are fixing a rule by supplying the information it was missing, and some branch
  (no dictionary, no context, no oracle) will not receive it.
- **Procedure:** decide what that branch *answers*, and write the answer down as a contract. The
  honest options are three: **decline** — return the same "not applicable" the informed path returns
  when it cannot establish the thing; **keep the old rule** with its wrongness named in the
  signature's own documentation; or **make the un-informed construction unspellable by omission** —
  strip the defaulted parameter, so the branch is entered only by a call site that wrote the null on
  purpose. Do not leave it as a fallback. A fallback is a decision nobody has made yet, and it will
  be read as one that was.
- ⚠️ **THE THIRD OPTION ALSO HANDS YOU THE INSTRUMENT.** Removing the default turns every
  half-threaded site into a **compile error**, so the population is enumerated by the compiler
  instead of by a source sweep — which is what converts *"no production caller takes this path"*
  from a claim into a measurement. It costs a source-compatibility break and nothing at runtime.
- ⚠️ **AND IT IS ONLY HALF A CURE UNLESS YOU CHECK THE ANSWER SPACE.** Stripping the default removes
  the un-informed spelling *by omission*; it does not remove the branch if the supplied callback can
  still ANSWER "absent". fixpp#384's delimiter oracle returns `0` for "not a group", and the splitter
  keeps the wire value on `0` — so a zero-returning callback reaches the leftover with no caller
  writing a null, and a *"we thread it everywhere"* claim is falsifiable by a stub. **Strip the
  default AND check that the callback's answer space carries no value equivalent to absence** —
  otherwise you have moved the un-informed spelling rather than removed it. The same test kills the
  obvious "just decline when the callback is null" fix, for the same reason.
- ⚠️ **THE STRUCTURAL CURE FOR A DISJUNCTION IS TO STOP HAVING ONE.** Where the guard reads
  `a == nullptr || b == nullptr` because two things must be supplied together, the change that
  removes the class is to bundle them into one value with a both-or-neither invariant, so there is
  one predicate and no disjunct that can lose its subject. It is a wider blast radius than a
  single-issue fix usually takes; record it as considered when you defer it, or the next reader
  will read the narrower fix as the whole answer.
- ⚠️ **A JUSTIFICATION GOES STALE BY LOSING ITS SUBJECT, NOT BY DRIFTING.** Where the branch is
  guarded by a **disjunction**, check what each disjunct is actually argued for. A later fix can
  delete one disjunct and leave the other running on a sentence written about the deleted one — and
  unlike a line-number citation, that sentence still reads as current, because nothing about it has
  changed. This is how fixpp#384 arose out of fixpp#220's own fix. **When you delete a disjunct,
  re-read what justified the guard, not just what the guard did.**
- ⚠️ **A WAIVER'S PREMISE IS A FACT ABOUT THE CALL GRAPH, NOT ABOUT THE CODE.** "No production caller
  takes this path" is the standard justification, and it is exactly the kind of claim that decays
  without touching the file it justifies. One default constructor, one convenience overload, one
  caller who did not know to pass the dictionary, and the waived path is the shipping path — with
  the waiver still sitting there reading as current. When you rely on such a premise, name the
  constructor or call site that would falsify it, so the next reader can re-check it in one grep
  instead of re-deriving the call graph.
- ⚠️ **THE REPORTED SYMPTOM IS USUALLY THE SMALLER HALF.** A leftover rule produces a wrong *value*,
  and the bug report names whichever consumer noticed. Enumerate every consumer of that value before
  scoping the fix. Fixing the reported consumer while the wrong value still flows to the others is
  the outcome this class is really about, and it closes the issue while the defect stands.

**Reference instance:** fixpp#220. `OffsetTable::group()` bounded a repeating group by rest-of-message
when no dictionary was threaded. That rule was the surviving fragment of a heuristic whose
end-of-message fallback had been removed from the dict-aware path as a P1 two gate-rounds into PR #68;
it stayed where membership was unavailable, and was later documented as a scoped `[2b §4.7]`
deviation, waived on "no production wire caller uses the dict-free construction path". That premise
had already been false once — `Session::parse_and_dispatch_` built its `Parser` with the
dictionary-free default constructor, so every inbound-dispatched message took the waived path until
066 — and `Parser<Mode>::Parser() = default` is public API besides. The filed symptom was a cap false
positive; the same over-extent also fed `group_slices_status()` and so the typed `group_view<GroupT>`,
which is the half nobody had reported. Resolved by declining rather than by a better guess: with no
dictionary the boundary is undefined per `[FIX50SP2 §3]`, which is also why both reference engines
form no group at all without one.

**Second instance, produced BY the first: fixpp#384.** `group()`'s decline is guarded by
`opaque_dict_ == nullptr || group_member_fn_ == nullptr`. The instance splitter one function over —
`group_slices_status()` — has the sibling guard `opaque_dict_ == nullptr || group_delim_fn_ ==
nullptr`, and 083's contract justified its wire-derived fallback by arguing the **first** disjunct
only. #220 deleted that disjunct; the sentence stayed, over the disjunct it was never about, and read
as a deliberate design for one release. Two things distinguish this instance from its parent and are
why it is recorded rather than folded in: the leftover was **not wrong in the same way** — the wire
delimiter is membership-validated before use, so it is always a member of the right group, where
#220's extent had no oracle at all — and the fix was the **third** option above rather than a
decline. ⚠️ **The first reason recorded for that choice was wrong, and its wrongness is the more
useful half.** It said declining was *"measured RED"* against
`TypedReadSplitAgreement.OutOfScopeWireProbesUnchanged`, which builds the half-threaded table on
purpose as its pre-083 baseline. True, but that witness passes `nullptr` only as a *spelling* — a
zero-returning oracle yields the same delimiter and the same slices, so a one-line fixture change
removes the cost entirely. **A cost a one-line fixture change removes is not a design constraint**, and citing it as
one is this class's own error committed inside this class's own fix. The reason that survives is the
answer-space bullet above: declining on a null callback does not remove the branch, because a
callback answering 0 still reaches it. See [`components/wire`](./components/wire.md) and
`spec/behaviors-and-limitations.md` B-384-1 / B-384-2 / L-384-1.

---

### 10. An ASSESSMENT scoped to one of a change's effects certifies a site the OTHER effect breaks

**Trigger.** A contract, review clause, or spec obligation says *"feature F changes X, so its effect
on site S must be assessed."* You run the assessment honestly, it comes back clean, and it is
recorded as a verdict on S.

**Why it fails.** The assessment is scoped to X. If F also changes **Y**, and S depends on Y, the
clean result on X says nothing — but it *reads* as a clearance for S, and it is filed as one. The
site is now certified by a measurement that never looked at what broke it, which is worse than
having no assessment at all: the next reader sees a discharged obligation and stops.

**Instance (fixpp#389, found two features later).** 083's C-8.0a obliged an assessment of whether the
feature's changed **member sets** perturbed `group_slices_reserve_bound()`. They did not. Correct,
recorded, and useless — because the same feature also changed the **split loop's delimiter**
(C-8.2), and the estimator's bound was an inference from a differently-delimited loop. The recorded
verdict generalised to *"the under-reserve failure mode is impossible by construction"* while the
mode was live on the shipped path, exhibited by 083's own witness.

**Procedure.**
- **Enumerate what the change touches, then ask the assessment question once PER effect.** "We
  assessed S" is not a claim; "we assessed S against effect X" is. Write the scope into the verdict
  sentence — a scoped sentence cannot be over-read later.
- ⚠️ **When retracting, retract the SENTENCE, not the leg.** #389's Leg 1 body was scoped
  (*"unreachable through a member-set change"*) and stays TRUE; only the unscoped verdict above it
  was false. Condemning the whole leg would have destroyed a correct argument and taught the wrong
  lesson — and over-broad correction is class 5's own trap.
- **A satisfied obligation is the most dangerous kind of stale record**, because it is filed under
  "done". When a site's justification depends on an invariant, name the INVARIANT in the clause, not
  the assessment that happened to hold that day.

**Instance (fixpp#495, caught before the PR by the per-effect bench).** The design note assessed
`MessageView`'s new owner pointer against the effect it was added for: Index-mode views reaching the
reify and clone copy sites. It concluded that no size pin moves. But the member sat on the class
TEMPLATE, so every `access_mode` paid for it, including `Iter`, whose views never reach a copy site.
`BM_Parser_Iter_20tag` went +6.7…+8.5% in 5 of 5 A-B pairs (+8 B per view, plus one store per
parse). The fix (`06eada45`) makes the member Index-only
(`[[no_unique_address]] std::conditional_t<Mode == Index, T, empty>`) and guards its stores with
`if constexpr`. **Procedure:** a member added to a class template is an effect on EVERY
instantiation. Assess, and bench, each mode's row, not only the mode the change targets.

⚠️ **A C-ABI EFFECT WITNESSED ONLY THROUGH THE C++ API IS UNWITNESSED.** The same class, in the
completeness audit. A spec clause or a `CA-*` catalogue row declares an effect **at the C-ABI**; a
C++ test witnesses the same effect on `Session`/`Engine` directly, and the audit records the row as
witnessed. But a C++ test never runs the C thunk, the handle layer or the callback marshalling, which
are exactly what the C-ABI clause adds. The audit asked *"does a test exist for this row/ID?"* and
filed the answer as a verdict on a claim with two surfaces, only one of which the test touched. The
usual defence, *"the effect happens Session-side, before the thunk, so the C++ cell covers it"*, is
the scoped assessment read as a clearance: it argues about where the effect is decided, not about
whether the C path delivers it.

- **Instance (091 FR-020; PR #510, Gate B round 1, RC-1).** FR-020 declared a refused
  malformed-count Logon on the C-ABI observers; only C++ cells witnessed it. A task note had called a
  C-ABI Logon uninjectable, which a raw-TCP peer disproved. Fixed by `CapiLogonMalformedCount.*` in
  `tests/capi/length_data_logon_refusal_test.cpp`.
- **Instance (092 CA-007; PR #519, Gate B GB-519-03).** CA-007's claim column stated the new
  established-session dispositions at `fixpp_session_register_callback`; its only C-ABI witnesses
  were the Logon-refusal cells. The completeness audit passed because it checked that CA-007 had been
  rewritten, not what its test column exercised. Fixed by `CapiEstablishedMalformedFrame.*` in the
  same file; the clauses still without a C-ABI witness are disclosed as `L-092-12`.
- **Procedure:**
  - Witness a C-ABI clause with a `tests/capi/` cell driven through the C entry points, and give it a
    **positive control**: a well-formed message afterwards reaches `cb`, so "nothing arrived"
    cannot pass for "refused".
  - At the completeness audit, read each rewritten row's **claim column against its test column,
    clause by clause**, and name the surface each test runs on. The 092 verify record's
    *Completeness* section §(iii) carries the recipe.
  - Disclose any clause left without a witness on its own surface as an `L-*` row, and point the
    row's test column at it.
- **Not class 12.** Class 12's label is true at every site and only too coarse. Here the audit's
  verdict was false for the C-ABI clause, so the cure is to ask the question per clause (this class),
  not to split a label.

⚠️ **A SYMBOL IN AN INSTALLED, NON-`detail` HEADER IS PUBLIC C++ API, WHATEVER ITS CONTRACT TIER OR
CALLER COUNT.** The same class, at a removal. The removal is assessed against its runtime effects: no
caller in `src/`, no C-ABI symbol, no binding, nothing released. Each comes back clean, and the verdict
is filed as "no public API change", which is a claim about a different effect: the header is installed,
so a consumer's call stops compiling. "Dead internal helper" is not a classification.
`.specify/architecture.md` §9.1 makes every header under `include/fixpp/` public unless it lives under
`<module>/detail/`, and `.specify/api-contract.md` defines Internal as `detail` only, so a symbol in no
tier is public and uncontracted, not internal.

- **Trigger:** a change removes or changes a symbol in an installed header, and the record calls the
  symbol internal, dead or unused.
- **Procedure:** classify by where the symbol lives (installed? under `detail`?), not by its tier or
  its callers. Removing or changing such a symbol is an Article XVII §1 trigger. Disclose it in a
  BREAKING (public C++) B&L row that states what a consumer sees, the replacement, and the C-ABI and
  version effect, as B-098-4 and B-652-1 do. A Gate A waiver then rests on its own ground, such as an
  owner ruling made with the exposure in front of it, never on "no trigger".
- **Instance (PR #690, fixpp#652, Gate B round 1, F1).** `fixpp::session::redact_tag554`, an inline
  function in `include/fixpp/session/logon_credentials.hpp` with no caller, was removed and recorded as
  "a dead internal helper" touching no Article XVII §1 trigger. The owner ruling it implemented had
  named the installed-header exposure. Fixed in the records and by B-652-1.

⚠️ **A LIMIT ON A COST IS CLEARED BY THE WORST CASES SOMEBODY BUILT, AND THEY MISS A PART OF THE CODE THAT
USES IT.** The same class, in a measurement. A limit caps a quantity (steps, depth, entries), inputs at
the limit are timed, and the result is recorded as the cost of an input at the limit. But each part of
the code that works through that quantity has its own cost per unit, and an input that is worst for one
part can leave another idle.

- **Trigger:** a limit is justified, or a statement about cost is made, from measured worst-case inputs.
- **Procedure:** list every part of the code whose work grows with the limited quantity, from the source.
  Build one worst case for each and show that it reaches that part. A part without one is unmeasured, and
  the record says so.
- **Instance (PR #788, Gate B round 2, N-4).** The measured header reached the limits with groups that
  hold empty components, which cost steps and give the section sink no chains. `SectionGroupSink::flush`
  looked up every ancestor of every chain, and a header inside both limits whose innermost group reaches
  many small groups spent its time there. The fix keeps the enclosing groups on a stack. See [components/dictionary](./components/dictionary.md).

**Sibling.** Where class 9 is a justification that lost its SUBJECT, this is a justification that
kept its subject and lost its SCOPE. Both are recorded on the same site pair (`#384`, `#389`) because
083 produced one of each, in the same function, from the same one-line delimiter change.

### 11. An inherited obligation can rest on a false premise, and discharging it faithfully hides that

A handover, a spec, or a previous batch hands you *"check X per file"*. Doing it is the honest
reading of the instruction. But a per-item obligation is a **claim about why the check is needed**,
and that claim can be wrong — in which case every faithful reading reaches the right verdict for the
wrong reason, and the wrong reason survives into the next handover.

- **Trigger:** an obligation whose cost scales with a population, especially one inherited rather
  than derived. *"Confirm that per file rather than inheriting this paragraph."*
- **Procedure:** before discharging it, ask what makes the check necessary, and try to **measure the
  premise once** instead of applying it N times. Where the premise turns out to hold, you have lost
  little; where it does not, you have replaced N judgements with a structural argument **and** found
  the conditions under which it fails — which is the part nobody was looking for.
- **Instance.** #289 batch 20 handed over ~27 container `.get()` sites with the condition
  *"exhaustion implies completion only while every suspension point of the awaited coroutine is an
  async op on that context."* False: `asio::co_spawn` holds `outstanding_work.tracked` on the SPAWN
  executor for the frame's lifetime, so a live frame is work **whatever it is parked on**. The 27
  readings collapse to a few lexical clauses — and clause 2 (a `run()` on an already-stopped context
  dispatches nothing) is a hazard the per-file instruction never mentioned and nobody had swept for.
  `tests/sync/test_co_spawn_work_guard_contract.cpp` is what measures it; record
  `decisions/speckit/pr-batch21-the-work-guard-and-the-condition-that-was-false.md`.
- ⚠️ **The corollary, and it is the usable half: the reason a survey is expensive is sometimes that
  its premise is wrong.** N readings that each conclude "safe" are N chances to conclude it for the
  wrong reason. Batch 20's own first pass over these sites did exactly that.

**Sibling.** Class 3 says a document may not record a RESULT. This says an obligation may not be
inherited as a PREMISE — same failure viewed from the instruction side rather than the record side.

---

### 12. One label can carry two arguments, and only one of them may be checked

A classifier emits a value that reads as settled. The value is *correct* at every site. But the
sentence defining it is satisfied by two different situations, which are safe for two different
reasons — and only one of those reasons has ever been checked. Nothing fails, nothing **can** fail,
and every reader who meets the label takes away the reason that does not apply.

This is not class 1: the instrument is not failing toward clean, it is reporting truthfully. The
defect is that its vocabulary is coarser than its subject.

- **Trigger:** a classifier value whose definition contains an *or* you cannot see — most often a
  positional or lexical predicate (*"appears above"*, *"is present in the file"*) standing in for a
  semantic one (*"happens before"*, *"drives this"*). Ask: **for each site with this label, which
  argument makes it safe? Is it the same argument?**
- **Procedure:** do not widen the check. **Split the value**, so the rows resting on the unchecked
  argument count themselves, and report the split. A count you can see is a reading you can order;
  a count folded into a green word is one nobody will ever ask about. Keep the union stable so the
  earlier trend is still comparable.
- **Instance.** #289's `EXHAUSTED` meant *"a run-to-exhaustion naming the spawn context appears above
  the get"*. Satisfied by a **caller-side** run (dismissed by the `co_spawn` work guard, measured in
  batch 21) and by a run that is **not a bare caller-side statement** (dismissed by the self-driving
  argument, whose clauses nothing checked). Batch 22 split off `EXHAUSTED-NOT-CALLER-SIDE`: **all 35
  `THREADED` rows are the second kind, none the first.** Four batches had read them as dominated for
  a reason that did not apply.
- ⚠️ **THE SPLIT'S OWN DISCRIMINATOR IS WHERE THIS CLASS RECURS.** The first one asked *"does this
  statement name a thread type"* — a predicate over what a statement MENTIONS, standing in for one
  about where the code RUNS. It survived two hostile rounds, each checking whether the list of
  spellings was complete, while it was still dismissing two live rows. Structure answered it: a
  caller-side run is one at brace depth 0. Do not iterate on the vocabulary of a predicate that is
  the wrong KIND of predicate. Record
  `decisions/speckit/pr-batch22-the-self-driving-clauses-and-the-annotation-that-hid-two-arguments.md`.
- ⚠️ **A correct check that escalates almost its whole population is not a check.** The same batch
  extended a clause check to those rows; it was right in every particular and escalated **34 of 36**,
  because the corpus retires the context on a bail-out branch the site never reaches. It was
  reverted, with the measurement recorded at the check, because an instrument nobody can act on
  teaches its readers to skip the fraction that mattered too.

**Sibling.** Class 1 is an instrument that *cannot* report the bad answer. This is an instrument that
reports a **true** answer which two different populations both satisfy — the failure is in the
vocabulary, not the mechanism, so no amount of proving the check can fire will surface it.

### 13. An instrument keyed on an IDENTIFIER is blind to duplication of what it names

A census, ratchet or audit enumerates its population by naming things — a helper, a symbol, a
definition site. Copy the thing, and the copy is not in the population. The instrument then reports
the original as **retired** while an instance of it is still live, and it does so truthfully: the
name it was watching really is gone.

- **Trigger:** any population defined by *where a thing is defined* or *what it is called*, over a
  corpus where copying is normal — test helpers above all, where a distinct translation unit is a
  standing, legitimate reason to duplicate rather than share.
- **Procedure:** enumerate by **shape**, not by name, at least once — the body, the signature, the
  idiom. Where that is impractical, treat every *"copied rather than shared"* comment as a census
  entry in its own right, because it is the only record that the copy exists.
- **Instance.** #289's sibling-helper census lists helper #5 by its definition site — the `run_until`
  helper in `engine_firstframe_test.cpp`, *"caller-supplied budget / 50 ms slice, in-loop restart"*.
  That file collapsed onto the shared seam and now defines no `run_until` at all, so the row read as
  migrated — while `first_frame_stop_test.cpp` still carried a copy of it, whose own comment said it
  had been *"copied rather than shared"* from exactly that file. ⚠️ The census cites that helper BY
  LINE NUMBER, and the line had itself rotted — which is how the number reached this page on the
  first draft, and why it is not repeated here (#310). The copy outlived both its
  original and the census entry that would have counted it. Record
  `decisions/speckit/pr-batch22-the-self-driving-clauses-and-the-annotation-that-hid-two-arguments.md` §10.
- ⚠️ **THE COMMENT THAT RECORDS A COPY IS ALSO THE FIRST THING TO ROT**, because it cites the source
  it was copied from and nothing updates it when that source changes. Here it made two claims about
  the origin file and that file supported **neither**. Delete the copy and both claims go with it —
  do not rewrite them into a fresh claim (class 2).
- **Scanning heuristic:** grep for `copied rather than shared`, `duplicates`, `same pattern as`,
  `mirrors`. Each is a census entry nobody registered.

  ```scan
  name: 13-copy-census-words
  paths: . :(exclude)brain/failure-classes.md
  match: (?i)(copied rather than shared|\bduplicates\b|same pattern as|\bmirrors\b)
  seed: src/seed.cpp
  positive: // copied rather than shared: the same pattern as the sender's loop
  positive: // this helper mirrors the acceptor path
  negative: // shared with the sender's loop through send_one()
  note: This page is excluded because its own scan blocks carry the words as known positives.
  ```

⚠️ **WHERE THE ITEMS HAVE NO IDENTIFIER, ENCOUNTER ORDER BECOMES THE KEY, AND IT SHIFTS.** The same
class in a differential census. Two snapshots of one corpus (before and after a macro, a commit, a
flag) each hold N unnamed items, and the instrument pairs them by position: first with first, second
with second. Insert, drop or reorder one item in one snapshot and every later pair matches two
*different* definitions. Those can compare equal, so the divergence the census exists to find is
reported clean; or they differ for a reason that has nothing to do with the change. Nothing in the
output tells a shifted pairing from a true one.

- **Trigger:** a comparison between two states whose items are matched by ordinal, or by a key that
  several items in one scope can share: anonymous records, unnamed enumerations, local classes in
  inline functions whose heads begin the same way.
- **Procedure:**
  - Key each item by an identity that cannot shift: a declared name, the typedef or first declarator
    that names an unnamed type, the qualified enclosing scope.
  - Where a key still holds two or more definitions, **refuse** (fail closed) and name the key. Do not
    pair them. A pairing among same-key items is encounter order again, under a different name.
  - Seed each colliding shape as an arm: two items under one key, with the divergence in the second,
    and require the refusal.
- **Instance (fixpp#530, PR #539, Gate B rounds 2–3).** `ci/odr-hooks-census.py` paired anonymous
  records by encounter order. Naming them by their declarator or alias covered the named ones, and
  review then found the same pairing in unnamed enumerations, then in local classes of inline functions that share a
  head prefix. The census's docstring states which keys it now refuses and the case it still pairs
  by order; read the scope there, not here.
- **Not class 17.** Class 17 is a key that ADMITS an alias. Here the key is the position, and a
  different definition takes it by moving, not by sharing a name.

**Sibling.** Class 8 is the same seam from the other side: *consolidating* N copies dissolves the
population an audit asserts over. This is *creating* one, invisibly. Both say the population is a
moving object that the instrument's key does not track.

---

### 14. A forbidden-list check catches only the spellings someone anticipated

Asserting the **absence** of bad content is unbounded by construction: the next wording is not on the
list. The failure is quiet and it compounds — each review round respells the claim, the list is
widened to match, and the widening reads as progress. A reviewer acting adversarially will produce a
phrase no list contained, and every live predicate reports PASS.

- **Trigger:** you are enumerating forbidden words, phrases or patterns to police free text.
- **Procedure:** invert it — assert the **complete permitted output**, normalising only the genuinely
  nondeterministic fields (timings, ids, paths). A pin has nothing left to respell, and it turns a
  reword from a silent pass into a loud, deliberate update. Pin **every** branch: the one no arm
  checks is the one that regresses. Where a list must survive, treat it as the weaker half, say so,
  and mutation-test that half specifically.
- **Relation to class 2:** class 2 says a corrected claim is still a claim. This is its enforcement
  twin — a check that enumerates wrong answers inherits the same treadmill as the claim it guards.
- **Form: a stale-restatement sweep keyed on the NEW wording (102).** A sweep for records a change has
  falsified is a search for content that should now be absent, so it inherits this class: keyed on the
  change's own vocabulary, it can only find the sites that already agree. Key it on the OLD claim — its
  wording, its rationale, its issue number, the prior function names — cover `spec/`, `docs/` and
  `brain/`, and show it hits a known stale site before trusting a zero (class 1). 102's Gate B found the
  same root cause on two axes in rounds 1 and 2 (MultiCharValue → `char` in the codegen docs page; the
  shared id-parse rationale in comments). Owner-approved 2026-11-14; the implementer's anti-pattern
  library carries the same rule.

### 15. A seam that outlives the window it observes leaks into whatever runs next

Process-global instrumentation — an installed probe, a counter, a gauge — is sound only while its
install window brackets **all** the work it counts. Uninstall mid-flight and a pair is stranded: an
entry is counted while its exit fires against a null hook, leaving a phantom that every later
consumer reads as real. The signature is an arm that **passes alone and fails in the suite**, or one
that only fails under a shuffled order.

- **Trigger:** you are installing or removing a process-global hook, or reasoning about when one is
  safe to remove.
- **Procedure:** bracket the seam by a **barrier**, not by hope. Two specific traps:
  - the entry hook's pointer may be **captured by value at submit time**, so it stays callable after
    the uninstall — uninstalling is not a barrier, and resetting a counter is not synchronisation;
  - a **bounded drain is an observer, not a barrier**. It returns when its budget expires, with work
    still outstanding. Only a join is a barrier.
  Prefer a **structural** guarantee over a timing one: declare the guard so that reverse destruction
  runs the joining object first. A structural ordering needs no mutation to license it, which matters
  because the timing version may be unreproducible with the forcing seams available.
- **Scanning heuristic:** grep for `install_`/`uninstall_` pairs not wrapped in a guard, and for a
  guard declared *after* the pool or context whose work it observes.

  ```scan
  name: 15-install-calls
  paths: tests bench
  match: \b(un)?install_\w*\s*\(
  strip: cxx
  seed: tests/seed_test.cpp
  positive:         fixpp::session::install_store_offload_probe(entry);
  negative:     fixpp::session::store_offload_probe probe{};
  note: A lead for the first half only: read whether each install sits in a guard declared outside the pool or context whose work it observes. The guard-after-the-pool half is not mechanical.
  ```

### 16. A disabled gate rots everything written to satisfy it, and the two gaps hide each other

A suppression, exemption or annotation written for a gate that is **off** is never exercised as a
claim. It decays with no symptom, because the only thing that would have contradicted it is the gate.
The dead gate and the dead opt-out are therefore the *same* blind spot, each concealing the other.
Turning the gate on does not merely surface the findings it was always meant to catch — it surfaces
every opt-out that quietly stopped working while nobody was looking.

**Reference instance: fixpp#439.** The gcc presets set `FIXPP_WERROR=OFF` from the first presets
commit. Fifteen deprecated-API uses across nine files were suppressed with

```c
#if defined(__clang__) || defined(__GNUC__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
```

The **guard names `__GNUC__`**, so it claims to cover GCC. The **pragma is `#pragma clang
diagnostic`**, which GCC does not honour — and does not warn about, so there is no diagnostic about
the missing diagnostic. The suppression was inert on GCC for its entire life, and nothing noticed
because the one lane that could have noticed had `-Werror` off. The guard recorded an INTENT; the
pragma is the MECHANISM; only the mechanism executes. (The same flip also found a second, larger
rot in the same direction: `[[clang::lifetimebound]]`, which GCC reports under `-Wattributes` — a
DEFAULT-ON warning, so `-Wall` was never what stood between the tree and the gate. 92767 distinct
sites **as measured at #439**; the figure is a record of that measurement, not a property of the
tree — it is dominated by generated headers and moves with every regeneration.)

**Three instances, one flip, three different mechanisms — which is the point.** The same gate flip
also found `-Wno-macro-redefined` applied to every non-MSVC compiler in `tests/log/CMakeLists.txt`,
with a comment saying it was there *"so FIXPP_WERROR does not turn the expected redefinition into an
error"*. That is a **clang** spelling. GCC does not recognise it and accepts it silently — an unknown
`-Wno-*` is only ever reported when some other diagnostic fires — so the target could not build once
`-Werror` arrived. GCC itself printed the diagnosis (*"unrecognized command-line option
'-Wno-macro-redefined' may have been intended to silence earlier diagnostics"*), which nothing had
ever been in a position to read. So the class is not "someone wrote the wrong pragma": the rot
appeared in a **pragma**, in a **preprocessor guard**, and in a **build-system flag**, because the
common cause is the disabled gate, not the mechanism.

⚠️ **Prefer removing the CAUSE to suppressing the diagnostic, because a suppression is what rots.**
The redefinition fix is `-U` then `-D` rather than a second `-D` plus a silencer: then no
redefinition happens on any compiler and there is nothing to keep working. Where you do suppress,
verify the SUPPRESSED PROPERTY still holds — here, that the macro is still `3` afterwards and not
merely undefined, which a check for "the error went away" would have missed.

- **Trigger:** you are about to ENABLE a gate that has been off — a lane's `-Werror`, a sanitizer, a
  lint, a coverage floor — or you are writing an opt-out for a gate that is off on some platform.
- **Procedure:** budget for the rot rather than meeting it as a surprise. MEASURE before flipping:
  replay the lane's own compile/run commands with the gate on and enumerate what fails, instead of
  flipping and reading the CI log. Compile to `/dev/null`, not `-fsyntax-only` — a front-end-only run
  cannot see the optimiser-emitted diagnostics, which are exactly the compiler-specific ones a
  disabled lane accumulates. Then check each surviving opt-out **two-sided**: prove the suppressed
  site is silent AND that an unsuppressed sibling still fires, on *every* compiler the guard names.
- ⚠️ **Enabling the gate also invalidates the lane's compiler cache**, because the gate is a flag and
  a flag moves every command line. Check what asserts a cache HIT FLOOR before flipping: a floor will
  fire correctly on the deliberate re-seed and read as a failure of the change.
- **Sibling:** class 3 says a document may not record a RESULT. This is its executable form — a
  PREPROCESSOR CONDITION can record an intent it does not implement, and unlike a comment it looks
  like code that someone checked.

---

### 17. Trust keyed on a textual proxy admits whatever shares the proxy

A check decides "this is the thing I trust" by comparing a **derived or textual stand-in** — a
basename for a path, a path string for the directory it names, a name for an identity. Anything that
shares the stand-in without being the thing passes the check.

- **Trigger:** a trust, ownership or identity decision compares a value you *computed from* the
  thing (a suffix, a basename, a normalised string, a name), or treats "the text matches" as "it
  exists".
- **Procedure:** compare the full, normalised value, and state what the normalisation does and does
  not canonicalise. Where the decision needs the thing to be real, test that it is real (`-d`, a
  lookup), not that its name is right. Then write the alias explicitly as a test case — a different
  thing that shares the proxy — and require it to be refused.
- **Instance (PR #496, fixpp#490, Gate B rounds 2 and 3).** The pin was trusted when its basename
  equalled the branch, so `elsewhere/091-own` was trusted on `091-own`, and a legacy `specs/feature/x`
  on branch `x`. That was fixed to full-path identity, and the next round found the second layer:
  a foreign pin *naming* `specs/<branch>` was trusted though that directory did not exist, so a
  bundle-less branch resolved and `setup-plan.sh` would have created it. Each layer passed every arm
  written for the previous one; only a case built as an alias exposed it.
- ⚠️ **A name is still a proxy after the fix.** A recorded branch name identifies a branch by NAME, so a
  branch re-created under that name inherits the trust. That residue is disclosed, not closed —
  close it only if the name can be reused without deliberate intent.

**Sibling.** Class 13 is an instrument keyed on an identifier that misses a *copy*. This is a gate
keyed on an identifier that admits an *alias*. Same key, opposite direction.

---

### 18. A failure report on the failure path can itself fail, and take the run down with it

Code that runs only when something has already gone wrong is the least exercised code in the tree.
When the report is made from a context that cannot propagate an exception, a report that throws does
not add a second failure to the first. It replaces both with `std::terminate`, and that loses the
first diagnosis as well. In a test, the usual case is a destructor: it is implicitly `noexcept`.
`ADD_FAILURE()` throws under `--gtest_throw_on_failure`, and so can any handler a teardown pump or
drain dispatches.

- **Trigger:** you are adding a report, pump, drain or other call that can dispatch handlers inside a
  destructor, a `noexcept` function or a cleanup path. Also: a review prescribes one there.
- **Procedure:**
  - Put the release and the pump in an inner `try` that records only *that* it threw.
  - Then run the fallback release and the drain.
  - Then make **one** report, after the drain, with all of this inside an outer `catch (...)`.
  - Label the report by the path that actually ran. A pump throw that the drain then recovered is not
    a drain failure.
  - House shape: `~InteropEngineFixture`.
  - Grade it with three arms, one per catch and one control:
    - a run under `--gtest_throw_on_failure` must abort on the cell's own failure, not in the destructor;
    - a throwing handler posted before the pump must be reported, not terminate;
    - a known UAF positive control proves the arms can see a teardown fault.
- **Instance (fixpp#526, PR #532, Gate B rounds 2–4).** Round 2 added a bare report to a test
  destructor. Round 3 made it throw-safe but labelled the caught-pump-throw path as a drain failure.
  Round 4 caught that. Both defects were triage prescriptions applied verbatim. That is class 2's
  shape: the replacement was itself a claim.

---

### 19. A commit marker published after the next fallible step reports a crossed boundary as "nothing happened"

A multi-step operation crosses one irreversible step: a rename over the live file, a send, a store
write a peer can observe. When a later step fails, the recovery path must choose between *undo,
nothing changed* and *poison, the world moved*, and it chooses by reading a marker the operation sets
once it has crossed. If that marker is set only after a LATER fallible step (a directory fsync, a
flush, a reopen), a failure in between takes the "nothing changed" branch. The object then keeps
operating on state the irreversible step already replaced, and acknowledges work it will lose. The
happy path cannot see the gap, and a restart check can pass over it, because the lost writes never
reach the live name.

- **Trigger:** you are writing or reviewing a recovery branch that reads a flag (`committed`,
  `sent`, `rename_done`) to decide which side of a point of no return a failure fell on; or a
  platform call that both performs the step and makes it durable.
- **Procedure:**
  - Publish the marker IMMEDIATELY after the irreversible step succeeds, before any further fallible
    call, so every later failure poisons.
  - Where the platform splits "done" from "durable", return a tri-state (not done / done but not
    durable / done and durable), not a bool. `return ok && flushed` sends a flush failure down the
    pre-commit branch and recreates the hole.
  - Witness with one fault seam per fallible call after the irreversible step. For each, assert the
    operation reports failure AND that every later operation fails closed until reopen; those
    in-process clauses are the discriminators. Mutant: move the marker back after the fallible
    block, and require RED.
- ⚠️ **The opposite ordering is the same class.** An observable flag set BEFORE a fallible step that
  can still reject (`is_open()`, a done-sentinel armed ahead of a teardown that can raise) makes a
  failed operation look complete, and a retry is refused or no-ops. In both directions, place each flag at the
  step whose outcome it names, not at a neighbour that is convenient.
- **Instance (093, PR #554, Gate B round 1, RC-1 and RC-2).** `reset_store_to` in
  `src/session/file_store.cpp` published `rename_done` only after the parent-directory fsync, and on
  Windows a failed `FlushFileBuffers` after the rename was ignored. Both were pre-existing on `main`
  and reached through 093's new `reset_to`; fixpp#548 describes the POSIX hole. The decision, the
  rejected one-liner and the witnesses are on
  [components/message-store-quiescence](./components/message-store-quiescence.md).
- **Sibling.** Class 1's oracle-error form: an outcome the classifier was not built to place lands in
  the permissive branch, and the cure is to give it its own value. There the classifier is a gate;
  here it is a production recovery path, and the misplacement comes from an ordering, not an error.

### 20. A defect class fixed one site per review round does not converge

A review cites one site of a class (an unchecked `now + timeout`) and the fix patches that site. The
next round, reading the fixed code, finds a neighbour: the `deadline - now` beside it, then the fix's
own inexact branch. Each finding is honest and each fix is right for its line, yet the loop does not
end, because the review samples the class one member at a time and the fix is scoped to the sample.
Per-site patches also spread the invariant across every site, so each member needs its own argument,
and nobody can tell the last member from the next-to-last.

- **Trigger:** a finding names an expression SHAPE (arithmetic on a type with a range, a lifetime, a
  conversion, an ordering) rather than one logic error; or a round finds a sibling of a site the
  previous round fixed.
- **Procedure:**
  - On the FIRST finding of the class, before writing the fix, enumerate every expression of that
    class the change adds or alters, mechanically: diff the change against its base over `src` and
    `include`, grep for the class's operators and types, and follow each value to its sinks as well
    as its sources. Lay it out as site / safe? / why, and keep the recipe rather than the table
    (class 3).
  - Fix by construction: route every row through one helper with a stated, tested contract, such as
    "exact when representable, else saturate; total". Test the helper on both edges of every
    boundary against a reference oracle (a wider-precision computation over a sweep), and prove the
    oracle reports a mismatch on the previous implementation.
  - Use a mutant per site, plus a mutant of the helper's check order.
  - Pre-existing members outside the change's scope go to ONE follow-up issue that names every row,
    not one issue each.
- **Instance (093, PR #554, Gate B rounds 2–4).** Deadline arithmetic under an arbitrary `Clock`.
  Round 2 routed the cited `now + timeout` sums through a saturating `deadline_after`. Round 3 found
  the acceptor's `deadline - now` subtraction and inexact saturation in that helper; its triage
  enumerated every time expression the PR adds, and the round's fix routed them through an exact
  `deadline_after` and a total `duration_until`. Round 4 converged, checked against a 128-bit reference shown to report
  round 2's helper. The older sites went to fixpp#555. The decision and the rejected `Clock` range
  precondition are on [components/inbound-message-path](./components/inbound-message-path.md).
- ⚠️ **The same class in a guard's SCOPE, not in arithmetic.** A check that protects a SET of names
  is fixed for the member a review cited, and the other members stay unprotected while the gate
  reports clean over them.
  - **Trigger:** a guard, refusal or assertion covers a set (hooked symbols, exported names,
    registered handlers), and the finding or the fix names one member of it.
  - **Procedure:** derive the set from the artifact that DEFINES it, not from the cited case or a
    hand-written list, and keep the derivation as a recipe. Then pin the guard to the set with a test
    that every member the artifact defines has its own cell, so the table and the definitions cannot
    drift apart.
  - **Instance (fixpp#497, PR #557, Gate B rounds 3–4).** Round 3 made mallocnesia's constructor
    refuse a process where another allocator serves `malloc`. It checked `malloc` only, so the other
    hooked names could still be served elsewhere and the gate passed vacuously for them. Round 4
    checked every name the interceptor defines; the constructor's comment in
    `tools/mallocnesia/mallocnesia.c` gives the re-derivation (`nm -D --defined-only` on the built
    library, minus the guard markers), and `ci/test-check-alloc.sh`'s T14 reads the defined names the
    same way and fails on any name with no front/behind cell. The decision is on
    [components/test](./components/test.md).
  - **Sibling.** Class 1's *present is not active* bullet: a scan scoped to where code is expected to
    live, not to what the linker sees. That is the same scope error made by an instrument; this one is
    made by a fix.
- **Sibling.** Class 14 is the same treadmill on a check: a forbidden list widened one spelling per
  round, ended by pinning the whole output. Here the list is of patched sites, ended by one helper.
  Class 9's *the reported symptom is usually the smaller half* asks the same enumeration question of
  one wrong value's consumers.

### 21. A fix that adds state to an instrument multiplies its edge cases

A test instrument (an LD_PRELOAD interposer, a counting hook, a seam) gets a fix that adds lazy or
one-time state: a resolved function table, a "resolving" flag, a bootstrap buffer, an init-once latch.
Each piece then needs its own rules for re-entrancy, threads, `fork` and allocation during
initialisation, each rule needs a test seam, and the branches no seam can reach stay unexecuted. The
next review finds defects in the new state, and its natural prescription is more machinery to
synchronise it, which needs its own seams in turn.

- **Trigger:** a fix to an instrument introduces state the instrument did not have, or a review
  prescribes synchronising such state (a once-table, a thread-local marker, fork handling).
- **Procedure:**
  - Before synchronising the state, ask whether it needs to exist. Look for a shape in which nothing
    is resolved or initialised at run time.
  - Name the condition the stateless shape rests on and pin it, so a platform where it fails is
    refused rather than silently mismeasured.
  - Record the rejected stateful design as a rejected alternative where the next fixer will read it.
  - Witness the stateless shape with a differential oracle against the un-instrumented behaviour
    (same calls, same results, `errno` included), alongside the instrument's own positive controls.
- **Instance (fixpp#497, PR #557, Gate B round 2, FQ-A).** Round 1 replaced mallocnesia's
  constructor-time resolution with lazy `dlsym` resolution, because a foreign constructor can make
  the first hooked call. Round 2 found races, a fork hazard, unchecked arithmetic in the bootstrap
  buffer and branches no test could reach, and its review proposed more machinery. The fix forwards
  to glibc's exported `__libc_*` allocator instead, so nothing is resolved at run time; a configure
  probe keeps the gates off a non-glibc libc. The decision and the rejected stateful alternatives are
  on [components/test](./components/test.md).
- **Sibling.** Class 15: a process-global seam whose install window does not bracket the work it
  counts. A foreign constructor's first call is that window's opening edge. Class 15's cure is a
  structural barrier; this one removes the state the barrier would protect.

### 22. A dependency's convenience overload discards a failure result its caller must see

A third-party API reports failure on its primitive calls through a return value: a `bool`, a null
handle, a status. Its convenience overload composes those calls and drops the result. Code that uses
the overload gets a silent partial success: an object exists but is half-built, and the call path
reports success. Nothing throws and nothing is logged, so the happy path and every test that never
fails an allocation read clean.

- **Trigger:** you call a library mutator or constructor in its convenience form (a named append, a
  set-and-return-node, a fluent builder) where the library's primitive form returns `bool` or null on
  allocation or validation failure; or you review code that does.
- **Procedure:**
  - Read the overload's source in the vendored or installed dependency, not its documentation, to
    see whether it propagates the primitive's result.
  - Route every mutation through one checked helper that calls the primitive form and fails closed
    (throw, or return the error).
  - Witness the helper with allocator or fault injection at the dependency's own allocation hook;
    code reading is not a witness. Add a mutant that restores the convenience overload, and require
    RED.
  - Enumerate every call site of the overload in the change once (class 20), not one per review
    round.
- **Instance (098-dialect-overlay, PR #656, Gate B round 1, RC-1).** pugixml's named
  `append_child(name)` and `append_attribute(name)` call `set_name` and ignore its result, so a failed
  name allocation left a live, nameless node or attribute in the base document, which both loaders,
  looking definitions up by name, skip; the overlay splice reported success. The splice now mutates
  only through the checked helpers `append_element`, `append_named_attribute` and `set_attribute` in
  `src/dictionary/overlay_merge.cpp`, which throw `std::bad_alloc` (the entry point maps it to
  `xml_oom_error`). The witness is `tests/dictionary/overlay_pugi_oom_test.cpp` (ctest
  `dictionary_overlay_pugi_oom_test`), which fails pugixml allocations through
  `pugi::set_memory_management_functions`. The overlay's decisions are in the 098 section of
  [components/dictionary](./components/dictionary.md).
- **Sibling.** Class 1 (an instrument fails toward CLEAN): the same silent clean result, but here
  the thing reporting success is a production call, not a check. Class 19's ⚠️ form: a flag or
  observable placed at a step other than the one whose outcome it names, so a failed operation
  looks complete. Here the convenience overload is that misplacement, built into the dependency.

### 23. A reference published for a window must be withdrawn on every exit of the window, unwinding included

A coroutine publishes a callback or pointer into longer-lived state (a member of the object that
owns it) so that other paths can reach it while it waits, and that callback captures one of the
coroutine's frame locals by reference (`[&local]`). The normal exits clear it explicitly. An
exception exit (a store's `operation_aborted`, a test seam, an allocation failure) skips the clear,
and the owner is left holding a reference into a destroyed frame; the next path that calls it uses
freed memory. The obvious repair, an RAII clearer that runs on every exit, is wrong in its own way
when the frame can outlive its owner: on a late normal exit the clearer writes into a destroyed
object.

- **Trigger:** you write or review a coroutine, above all a detached one, that stores a lambda,
  pointer or handle capturing its own locals into a member that outlives a suspension; or a frame
  whose lifetime is not bounded by the object it publishes into.
- **Procedure:**
  - List every exit of the publish window: each `co_return`, each early exit, and each await that
    can throw. An exception exit counts as an exit.
  - Withdraw the reference on each normal exit explicitly, and add a frame-local backstop for the
    unwinding exits. If the frame may outlive the owner, the backstop acts only while unwinding: it
    records `std::uncaught_exceptions()` at construction and clears only when the count has risen,
    and the explicit clears disarm it.
  - Declare the backstop after the local the reference points at, so reverse destruction withdraws
    the reference before the referent is destroyed.
  - End the exception path fail-closed in its handler: the state the window guarded goes to its
    terminal value, never left as if the window were still open.
  - Witness it with a cell that throws inside the publish window, after the publish, and asserts the
    reference is withdrawn and the closed ending; add the twin that throws before the publish. A
    mutant that deletes the backstop must turn the first cell RED.
- **Scanning heuristic:** grep for a member assigned a lambda with a by-reference capture inside an
  `asio::awaitable` function, and check each exit of that function for the matching reset.

  ```scan
  name: 23-member-lambda-by-reference
  paths: src include
  match: \b\w+_\s*=\s*\[[^\]]*&
  strip: cxx
  seed: src/seed.cpp
  positive:         peer_logout_wake_ = [&woken] { woken.cancel(); };
  positive:         close_grace_wake_ = [=, &close_grace] { close_grace.cancel(); };
  negative:         auto wake = [&woken] { woken.cancel(); };
  negative:         peer_logout_wake_ = [self] { self->cancel(); };
  note: A lead: whether the function is an asio::awaitable and whether every exit, unwinding included, resets the member is read at the site.
  ```

- **Instance (103-resend-logon-reset-fidelity, PR #698, Gate B round 1).** The too-high Logout bound,
  `Session::run_peer_logout_bound_` in `src/session/session.cpp`, publishes `peer_logout_wake_ =
  [&woken] { woken.cancel(); }`. Its exception path left the wake pointing at a destroyed timer, and
  its frame can outlive the Session because the bound holds only a join counter. The fix is the
  frame-local `wake_clearer`, gated on `std::uncaught_exceptions()` and declared after `woken`, with
  a handler that ends the session closed. The witnesses are
  `TooHighLogoutState103.BoundThrowsAfterItsPublish_NoWakeMarkNoneDisconnected` and
  `BoundThrowsBeforeItsPublish_MarkNoneDisconnected` in `tests/session/test_103_too_high_logout_state.cpp`.
  The bound's decisions are in the 103 section of [components/session](./components/session.md).
- **Sibling.** Class 15 (a seam that outlives the window it observes): the same window-bracketing
  rule for process-global instrumentation, closed by structure rather than by timing. Class 19 (a
  commit marker published after the next fallible step): a publication whose placement relative to
  a fallible step decides what a failure looks like.

### 24. A passkey that is trivially copyable restricts nothing

An access restriction is expressed as a key type: an empty class whose default constructor is
private and whose friend is the one caller allowed to act, so a function taking the key by value
can be called only by that friend. If the key is trivially copyable, `std::bit_cast` makes one from
bytes, which is well-defined C++, and anyone can call the function. The restriction the key's
comment and the records describe is then false.
- A user-provided private default constructor does not help.
- A deleted copy and move is still accepted by clang's `bit_cast`.
- **A second forgeable case:** a key is also forgeable when it is an implicit-lifetime type *and* a
  non-friend can copy it. Implicit object creation (`std::start_lifetime_as`, for example) yields an
  lvalue, which a by-value parameter then copies.
- **The library's own forwarding is a variant of the same hole.** `std::expected`'s in-place
  constructor, or `std::make_shared`, copies a key with a private copy constructor inside the
  standard library, where the friendship does not reach, so the friend's own code stops compiling or
  is tempted to reopen the copy. Build the prvalue in the friend's scope and move it into the result.

- **Trigger:** you write or review a tag or key type whose only purpose is to limit who can call a
  function, or a record that claims "only `X` can …" on the strength of one.
- **Procedure:**
  - Give the key a user-provided private copy constructor (`key(key const&) noexcept {}`), and pass
    the key by value.
  - Pin it with `static_assert`s:
    - the key is not trivially copyable;
    - it is not copy-constructible outside its friend;
    - it is not `bit_cast`-able, checked through a templated concept with a known-positive type
      (an `int`), so that the check can fail.
  - Prove the asserts can fire: put the unfixed header first on the include path and require them
    to fail. Build on MSVC as well as gcc and clang.
  - In the records, state the key's conditions. Never list "the only other routes": a list of
    escape routes is a claim, and every entry in it can be wrong.
- **Scan by trait, not by name** (the W1 design note `.specify/688-707-559-wire-headroom-token.md`
  §2.2). A passkey is a class whose only purpose is to be named as a parameter and whose constructor
  only a friend may call; a hit is a candidate only if its class is empty (no non-static data member)
  and has no member function but its constructors. The recipe is the union of two lists, then a
  compile:
  1. `git grep -n -E 'friend ' -- include`: every friend declaration, of a class or of a function. A
     `friend (class|struct)` grep misses a key whose only friend is a function.
  2. `git grep -n -E '(_key|_token|_tag|passkey)\b[^;(]*\{' -- include | grep -E 'struct|class'`:
     the name scan, for a key that befriends nothing.
  3. One TU that includes each candidate's header and evaluates `std::is_trivially_copyable_v`, a
     `bit_castable` concept and `__builtin_is_implicit_lifetime` on each.
  - **Self-check:** lists 1 and 2 together must name every type the census dispositions, its own
    findings included. A recipe that misses one of its own findings reports clean because it cannot
    report anything else.

  ```scan
  name: 24-friend
  paths: include
  match: \bfriend\s
  strip: cxx
  seed: include/seed.hpp
  positive:     friend class Session;
  positive:     friend expected_t<void> make_snapshot(table const&);
  positive:     friend std::shared_ptr<const dictionary_snapshot> fixpp::dict::make_dictionary_snapshot(
  negative:     class friendly_name;
  note: List 1 over the added lines. A hit is a candidate passkey only if its class meets the trait above; step 3 (the compile) is not mechanical here.
  ```

  ```scan
  name: 24-key-name
  paths: include
  match: ^(?=.*\b(struct|class)\b).*(_key|_token|_tag|passkey)\b[^;(]*\{
  strip: cxx
  seed: include/seed.hpp
  positive:     struct freeze_key {
  positive: class group_writer_token final {
  positive: class snapshot_key {
  negative:     struct freeze_key;
  negative:     struct freezer {
  negative:     auto k = make_key(freeze_key{});
  note: List 2 over the added lines.
  ```

- **Instance (104-sequence-reset-fidelity, PR #706, Gate B rounds 1 and 2).**
  - `SeqnumManager::freeze_key` in `include/fixpp/session/seqnum_manager.hpp` was empty and
    trivially copyable, so the claim that only `Session` can freeze the numbers was false. The fix
    is `57cf067a`.
  - Round 2 found that both escape routes round 1's records had enumerated were wrong. They were
    fixed by deleting the list (`c6755592`).
  - The sibling `group_writer_token` in `include/fixpp/wire/writer.hpp` had the same shape:
    fixpp#707, the instance below.
- **Instance (lane W1, PR #739, squash `38f392f2`; fixpp#707).**
  - `wire::group_writer_token` (`include/fixpp/wire/writer.hpp`) was trivially copyable, so
    `std::bit_cast` could make one outside `Writer` (D-707-1). Its copy constructor is now
    user-provided and private; `std::in_place` would copy the token inside the standard library, so
    `Writer::open_group` builds the `group_writer` in its own scope and moves it into the result (the
    forwarding variant above).
  - The trait census found `dict::detail::snapshot_key` (`include/fixpp/dict/dictionary_snapshot.hpp`)
    in the same shape (D-707-2). Its only friend is a function, `make_dictionary_snapshot`, so the
    name-and-`friend class` scan this class used to give could not list it.
  - `snapshot_key` is passed through `std::make_shared`, which would copy it outside the friend:
    the same forwarding variant, closed the same way.
  - The pins: `group_writer_token`'s in `tests/wire/type_shape_pins_test.cpp`, against a same-shape
    replica; `snapshot_key`'s in `tests/dictionary/dictionary_snapshot_test.cpp`; each with the
    implicit-lifetime conjunction where the compiler offers the trait.
- **Sibling.** Class 17 (trust keyed on a textual proxy): a check that admits whatever shares the
  proxy. Here the proxy is the key's type, and its bytes are the forgery.

### 25. A platform header's macro rewrites an identifier only on the platform that defines it

`<windows.h>` defines `near`, `far`, `min`, `max`, `small`, `ERROR`, `IN` and `OUT` as macros (`near` and
`far` as nothing), and asio and gtest include it on MSVC even when the file does not. An identifier with one of those
spellings is rewritten before the compiler sees it there, and only there: `auto near = f();` reaches MSVC as
`auto = f();`, and `std::max(a, b)` breaks without `NOMINMAX`. Clang and gcc on Linux define none of them, so every
Linux lane is green.

- **Trigger:** a new identifier, tests included, in code an MSVC lane compiles, whose spelling a platform header
  defines as a macro (`near`, `far`, `min`, `max`, `small`, `ERROR`, `IN`, `OUT`).
- **Procedure:**
  - Give it a descriptive name (`close_to_deadline`, not `near`); call the standard function as
    `(std::max)(a, b)`.
  - Build the touched targets on MSVC before the first labelled push.
  - A Linux-only green is no evidence for this class.
- **Scanning heuristic:** over the added lines,
  `git diff -U0 origin/main...HEAD -- src include tests bench | grep -E '^\+' | grep -wE 'near|far|small|ERROR|IN|OUT'`,
  and `grep -E '^\+.*[^(]std::(min|max)\('` over the same diff. Prove it first on a seeded line (`+    auto near = f();`
  is reported, `nearest` and `(std::max)(a, b)` are not). `-w` also reports the words inside hyphenated strings and
  comments (`SENT-IN-WAIT`); read each hit. The `std::min`/`std::max` half matters only where the build does not define
  `NOMINMAX`; re-derive with `git grep -n NOMINMAX -- CMakeLists.txt cmake`.

  ```scan
  name: 25-windows-h-macro-names
  paths: *.c *.cc *.cpp *.cxx *.h *.hh *.hpp *.hxx *.inl *.ipp *.tpp *.cpp.in *.hpp.in
  match: \b(near|far|small|ERROR|IN|OUT)\b
  strip: cxx
  seed: tests/seed_test.cpp
  positive:     auto near = f();
  positive:     seqnum_t const far = g.n + rg::kGapWidth + 1;
  positive:         std::vector<std::byte> small(size);
  negative:     auto nearest = f();
  negative:     EXPECT_EQ(send_order(h, "OUT"), FIXPP_ERR_OK);
  negative: // How far the system clock may move against the steady clock
  note: Every C and C++ file, not a named directory set. Comments and string literals are stripped because the preprocessor does not expand a macro inside them, so C++ that a generator emits from a string literal is not scanned here.
  ```

  ```scan
  name: 25-minmax-installed-headers
  paths: include
  match: \b(min|max)\s*\(
  strip: cxx
  seed: include/seed.hpp
  positive:     return std::max(a, b);
  positive:     auto m = std::numeric_limits<int>::max();
  negative:     return (std::max)(a, b);
  negative:     auto m = (std::numeric_limits<int>::max)();
  negative:     int maximum(int a);
  note: The build defines NOMINMAX for its own targets only (re-derive: git grep -n NOMINMAX -- CMakeLists.txt cmake). A consumer that compiles an installed header on MSVC without it gets the macro, so this half reads include/ only.
  ```

- **Sibling.** Class 1 (an instrument that cannot report): a lane that does not compile the platform's headers cannot
  report this class.

### 26. A close that is orderly on one platform resets the connection on another

On Linux, `close()` on a TCP socket sends FIN, and the peer reads everything written before it. On Windows, closing a
socket that still has an operation pending (a parked read, as a pump keeps one) aborts the connection with an RST, and
the peer's stack discards every byte it had not yet read. The final Logout, written just before the close, is lost
there and only there, so every Linux lane is green.

- **Trigger:** a transport's close path, or any ending that writes a last frame and then closes, on a socket that may
  have a read or a write pending.
- **Procedure:**
  - Shut down the send side before the close (`shutdown(shutdown_send)`, then `close()`, both results ignored), so the
    peer reads every completed write and then EOF.
  - Two conditions still reset, as TCP does: inbound bytes this side never read, and SO_LINGER enabled with zero seconds.
    State them where the close is documented rather than claiming the close is always orderly.
  - Witness it on Windows: a cell that writes a frame, closes with a read pending, and asserts the peer reads the frame.
    A Linux-only green is no evidence for this class.
- **Scanning heuristic:** `git grep -nE 'socket_?\.close\(' -- src` and check that each plaintext close with a possibly
  pending operation is preceded by a send-side shutdown.

  ```scan
  name: 26-socket-close
  paths: src
  match: socket_?\.close\(
  strip: cxx
  seed: src/seed.cpp
  positive:     socket_.close(ec);
  positive:         socket_.close(close_ec);
  negative:     socket_.shutdown(asio::ip::tcp::socket::shutdown_send, ec);
  note: Over the added lines only: a close the diff does not touch, on a path the diff changes, is read from the prose heuristic above.
  ```

- **Instance (105-transport-liveness, T141a).** `asio_plain_transport::close()` in `src/transport/asio_plain_transport.cpp`
  (`B-105-9`), measured with a Winsock probe. See [components/transport](./components/transport.md).
- **Sibling.** Class 25 (a platform header's macro): another defect only the platform that has it can report.

### 27. A member keyed to one connection, not reset or seeded on every path that starts a connection, leaks into the next connection

A Session that reconnects keeps its members across connections. A member that one connection's exchange sets (a pending
TestRequest ID, a peer-Logout mark, a liveness anchor) and that the next connection reads before anything resets or seeds
it makes the new connection behave as if the old peer's exchange were still open. It sends no probe, accepts the old
connection's answer, or gives up naming an ID it never sent. Single-connection tests cannot see it.

- **Trigger:** you add or review a member that one connection sets, on a type that can run more than one connection.
- **Procedure:**
  - Reset or seed it on every path that starts a connection, before its first consumer on that connection, in the same
    commit that adds the member. `Session::begin_connection_()` is the default place: the connection-start paths call
    it. A reset placed elsewhere sits on every such path and says why at the site, as
    `Session::install_reconnected_transport()` does for the peer-Logout mark. A member seeded where its consumer starts
    (the liveness anchor `last_inbound_steady_`, seeded from the Logon acknowledgement that enters Active) needs no reset
    at the connection's start.
  - Witness it with a reconnect cell: connection 1 leaves the state set, connection 2 asserts the fresh behaviour. Add a
    mutant that deletes the reset and turns the cell RED.
  - Say who can reach it. Here only a direct initiator that reconnects one Session can; an Engine-managed initiator gets
    one connection per Session.
- **Scanning heuristic:** list the members the diff adds to the Session (`git diff origin/main...HEAD -- include/fixpp/session/session.hpp`).
  For each, find its first consumer on a new connection, and check that every connection-start path resets or seeds it
  before that consumer: `git grep -n 'begin_connection_()' -- src/session/session.cpp` lists the paths through the
  helper, and a reset outside it is read at its site.

  ```scan
  name: 27-session-members
  paths: include/fixpp/session/session.hpp
  match: ^\s*(?!return\b|using\b|friend\b|co_return\b)[A-Za-z_][\w:<>,\s*&()]*[\s*&>]\w+_\s*(\{[^;]*\}|=[^;]*)?;
  strip: cxx
  seed: include/fixpp/session/session.hpp
  positive:     std::optional<std::string> pending_test_req_id_{};
  positive:     bool peer_logout_seen_ = false;
  positive:     std::function<void()> peer_logout_wake_;
  positive:     std::uint32_t test_request_id_floor_ = 0;
  negative:     void begin_connection_();
  negative:     std::function<void()> make_wake_();
  negative:         return pending_test_req_id_;
  negative:         ending_claim_ = who;
  note: The first step only: each hit is a member to follow to its first consumer on a new connection, by hand.
  ```

- **Instance (105-transport-liveness, PR #720 Gate B round 1, RC#1).** `pending_test_req_id_`, reset in
  `begin_connection_()` with `test_request_id_floor_` (that second member is gone since 109, with the window of sent ids it
  served; it stays here and in the scan's examples as history); the witnesses are the `TestReqId105Direct` reconnect cells. See
  [components/session-liveness-and-reconnect](./components/session-liveness-and-reconnect.md).
- **Sibling.** Class 15 (a seam that outlives the window it observes) and class 23 (a reference withdrawn on every exit
  of its window): the same rule, that state must end with its window, for a connection rather than an install or a frame.

### 28. The first asio timer or I/O object on an io_context starts its reactor, and changes what every poll costs

An asio io_context creates its reactor (on Linux, epoll with a timerfd) when the first service that needs one is
constructed: the first socket, or the first timer, armed or not (`deadline_timer_service`'s constructor calls
`scheduler_.init_task()`). From then on every `poll()` or `run_one()` also runs the reactor, an `epoll_wait` with a zero
timeout when polling. Every production io_context has one, because every connection is a socket. A bench or test
io_context with no socket (a mock clock, a scripted transport) has none until a change adds a timer to the path it
drives. Then the head arm pays a reactor pass per poll that the base arm never paid, and the delta reads as the change's
cost when the rig caused it. A delta can also be the code's own with the reactor in both arms: a timer the change parks
at the head of the reactor's timer queue means a timer armed after it, expiring later, no longer re-arms the timerfd,
and the head reads faster than the base. The strace tells the two apart.

- **Trigger:** a bench or test delta, of either sign, on a path where the change adds the first asio timer or I/O
  object, or on an io_context that has no socket.
- **Procedure:**
  - Before attributing the delta, check the reactor in both arms: `strace -f -c` the same bench binary built in each
    arm and compare the `epoll_wait` and `timerfd_settime` calls. An arm with no `epoll_wait` has no reactor, and that
    delta is the rig. With `epoll_wait` in both arms, a `timerfd_settime` difference that remains is the change's own
    timer queue, and belongs to the code.
  - Give the rig the reactor production has, in both arms: an unarmed `asio::steady_timer` constructed on the
    io_context is enough. Put it in the bench source and overlay that same source on the base, so both arms run one
    source. Record it as a measurement ruling.
  - Re-read the strace after the fix: `epoll_wait` should now match between the arms.
- **Scanning heuristic:** for each io_context a bench or test constructs, check whether anything on it creates a
  socket or a timer before the timed region: `git grep -nE 'io_context|steady_timer|ip::tcp::socket' -- bench`. One
  with neither is reactor-less, and a timer added to the code it drives changes its cost.

  ```scan
  name: 28-bench-io-objects
  paths: bench
  match: \b(io_context|steady_timer|ip::tcp::socket)\b
  strip: cxx
  seed: bench/seed_bench.cpp
  positive:     asio::io_context ioc;
  negative:     auto t0 = clock::now();
  ```

  ```scan
  name: 28-new-timer-in-code
  paths: src include
  match: \b(steady_timer|system_timer|deadline_timer|basic_waitable_timer)\b
  strip: cxx
  seed: src/seed.cpp
  positive:     asio::steady_timer bound{exec_};
  negative:     auto deadline = clock_->now() + bound;
  note: The trigger side: a timer the diff adds to code a bench drives. Each hit sends you to the benches that drive that code, to check their io_context has a reactor in both arms.
  ```

- **Instance (106-logon-guards-write-bounds, T164, ruling R19).** The connection bound's `asio::steady_timer` in the
  Session started the reactor in the head arm only; `session_send_bench` and `on_inbound_frame_bench` now construct an
  unarmed timer on their io_context. The code's own timer-queue effect is `engine_send_bench`'s read-pump case. See
  [components/session](./components/session.md).
- **Sibling.** Class 10 (an assessment scoped to one of a change's effects): here the effect outside the assessment is
  on the rig, not on the code.

### 29. A new "one ending wins" arbitration makes its loser skip what the base did, not only what the arbitration owns

When a change adds an arbitration between paths that used to act on their own (a claim, a flag, a compare-and-swap:
the first one wins), the loser's refused branch usually returns early. That return skips everything after the test,
not only what the arbitration exists to decide. 106's ending claim was meant to give each ending one reason record and
one `Disconnected` entry. Its refused branch in the Logout leaf also skipped the reply to the peer's Logout that the
base writes while `close()` or `Engine::stop()` is ending the session, so a protocol reply the base sends was gone
in exactly the races the new tests did not drive.

- **Trigger:** you add or review a first-one-wins claim between paths that each had side effects on the base.
- **Procedure:**
  - Write down what the arbitration owns, and make the loser skip exactly that. In 106 a lost claim skips the loser's
    own reason record and its `Disconnected` entry. It never skips a reply the base sends to the peer, or a close the
    base performs. A Logout fixpp starts on its own still writes nothing on a refused claim: the split is by what the
    write is, not by its MsgType.
  - Check the converse: the loser writes no record only when the holder writes, or will write, its own. A holder that
    records nothing (`close()`, `Engine::stop()`, a reconnect drain) would otherwise leave the ending with no reason
    record at all (R22).
  - Enumerate the claim sites mechanically and tabulate, for each, what losing skips against what the base did at that
    site. Each row is clean, owned by the arbitration, or a decision recorded with the ruling that made it.
  - Run the base's suites for the crossings unchanged, for each race arm, and diff the replies and closes the base
    makes in each. A base suite that turns RED and is not in the feature's re-pin list is this defect until a ruling
    says otherwise. Add a mutant that re-adds the over-broad return and turns the base crossing cells RED.
- **Scanning heuristic:** `git grep -n "claim_ending\|ending_claim_ =\|ending_claim::" -- src include`, then read each
  site's refused branch for a write or a close that the base performs.

  ```scan
  name: 29-ending-claim
  paths: src include
  match: claim_ending|\bending_claim_\s*=|\bending_claim::
  strip: cxx
  seed: src/seed.cpp
  positive:         !claim_ending_(ending_claim::ending_logout) ||
  negative:         record_state_transition_(fsm_state::Disconnected);
  note: Over the added lines only; each hit is read for what its refused branch skips that the base performed.
  ```

- **Instance (106-logon-guards-write-bounds, T169, rulings R21 and R22).** `inbound_logout_leaf_` returns without writing
  on a refused claim only for a Logout fixpp starts; the reply to the peer's Logout is written whatever the claim's
  outcome (`B-103-15`, the `Crossing103` cells). The establishment deadline in `run_read_pump` records its event and
  record when the claim is refused only because a recordless ending holds it (the `Od29` cells). Both base suites went
  RED under the first claim and were in no re-pin list. See [components/session](./components/session.md).
- **Sibling.** Class 10 (an assessment scoped to one of a change's effects certifies a site the other effect breaks)
  and class 20 (enumerate every site mechanically, then fix by construction).

### 30. A rig that reads a store it did not write reads an empty store, and an empty store reads as a reset

An empty session store holds the numbers a fresh session starts with, which are the numbers a reset leaves. If a cell
builds its configuration or its store on one rig and reads the numbers from another, it reads an empty store. Every
"the reset was made" assertion then passes, whether or not the code reset anything. The arm that would expose this is
the one whose expected reading differs from the empty store: knob off, or no reset owed.

- **Trigger:** a cell asserts a reset (NextNumIn and NextNumOut back to 1, or an empty store), or compares stored numbers
  across routes.
- **Procedure:**
  - Prove the store the cell reads is the one the session writes. Before the frame under test, read a value only that
    session could have written there, such as the Logon's advance.
  - Pair every reset assertion with an arm whose expected reading is not the empty store (the knob off, or a frame class
    with no reset), and make that arm read the same store.
  - Show the pair can fail by building the config on a second rig: the knob-off arm must go RED.
- **Scanning heuristic:** in a cell that constructs more than one rig, or a factory and a store separately, find where
  the reads happen and check they use the store the session was given.
- **Instance (107-too-low-peer-logout, Phase 11, ruling R40 (7)).** The parity cells' first draft built the config on a
  second rig. Every knob-on arm passed with no reset made, and the knob-off arm exposed it. See
  [components/session](./components/session.md).
- **Sibling.** Class 1 (an instrument fails toward clean): this is that class with the fake clean being a reset.

### 31. A mutant named by its site is not its sibling's mutant at the same site

Two mutants can edit the same function in different ways. One deletes a whole branch; the other narrows the condition
that leads into it. A ruling written about one, from a measurement of the other, settles neither. If the deletion
turns a cell RED, the narrower edit is not killed. If the narrower edit survives, the branch is not dead. Reasoning
"the site is unreachable, so the mutant is equivalent" fails when the measurement behind it came from a different edit.

- **Trigger:** a finding, ruling or review proposes that code is dead, or that a mutant is equivalent, and cites a run.
- **Procedure:**
  - Name the exact edit, and its arm file, that the measurement used. Re-run that arm on a fresh mutant build before
    the ruling.
  - Compare the edit with the mutant table. A whole-branch deletion is the shape of a different, usually already
    recorded, mutant. Say which.
  - When a deletion goes RED, the cell that went RED kills the deletion. Record it there, and leave the narrower mutant's
    record alone until its own arm has run.
- **Scanning heuristic:** for a ruling that says "dead", "unreachable" or "equivalent", find the arm file behind it and
  diff it against the mutant it names.
- **Instance (107-too-low-peer-logout, rulings R42 (3), R44, R45 (1)).** `/simplify` S-2 removed close(graceful)'s
  Reject branch as dead. The removal turned a D11b cell RED, and R44 then credited that cell to M51 (d). The removal was
  M34's shape; M51 (d)'s own arm still passed. See
  [components/session](./components/session.md).
- **Sibling.** Class 10 (an assessment scoped to one of a change's effects).

### 32. A census scoped to a named set, or matched by a keyword, reports clean on what it never examined

A census that runs over "the targeted set" of test binaries, or that finds its cases by a word in their names, can only
report on what it reaches. A test that pins the old behaviour in a binary outside the set, or under an id that does not
contain the keyword, is never examined. The census reads clean, and the old pin surfaces only in a full run.

- **Trigger:** a census or sweep that claims "no other test pins the old behaviour".
- **Procedure:**
  - Scope the census to every test binary, or to every file under `tests/`, not to a named set. Say how many files or
    binaries it examined.
  - Find cases by what they do, not by their name. Derive the inputs that build the frame under study from the factory
    that builds them, then search for those inputs.
  - Seed a known positive outside the named set, and check that the census finds it.
  - Keep the one full ctest: it is the backstop for exactly this miss.
- **Scanning heuristic:** in a census recipe, look for a fixed list of binaries or labels, or a keyword grep over test
  names. Each is a scope the census cannot see past.
- **Instance (107-too-low-peer-logout, T169 and ruling R49 (2)).** The census covered T028's set. The one full ctest
  found pre-107 `adm=0` pins in `session_099_establishment_tests`, which was outside that set, including an input
  whose id never names its MsgType. See [components/session](./components/session.md).
- **Sibling.** Class 1's "a proven PATTERN is not a proven TRAVERSAL".

### 33. A name check against merged lists cannot catch a name credited to the wrong place

A check that tests "this cell name exists" against the merged `--gtest_list_tests` output of every binary passes a cell
that a record credits to the wrong ctest. A check that reads only the line carrying a row's ID misses an edit in that
row's later paragraph. Both answer a weaker question than the one the record asks: "is this cell in that ctest", or
"does this row say that anywhere".

- **Trigger:** a record (coverage index, B&L, a task) pairs a cell with a ctest, or a check decides a row's content by
  its ID line.
- **Procedure:**
  - Pair each cited name with the binary of the ctest the record names: resolve ctest to binary through the build
    tree's `CTestTestfile.cmake`, and list that binary alone.
  - Read the whole row, every line up to the next row's ID, before deciding what it says.
  - Seed one mis-credit, a real cell under the wrong ctest, and check that the pairing flags it.
- **Scanning heuristic:** in a check script, look for a union of test lists, or a grep for an ID that prints a single line.
- **Instance (107-too-low-peer-logout, ruling R51, Gate B G-8).** The coverage index credited a 105-seam cell to
  `session_107_tests`. T181's B-537-2 check read only its ID line and missed the amendment in its second paragraph.
  See [components/session](./components/session.md).
- **Sibling.** Class 32 (a census that reports on what it reaches); class 1.

## How to query the instances

The corpus is private and machine-local. From the parent repo:

```bash
research/G19-fix-fpml-iso20022/tools/lessons.py instrument zero clean
research/G19-fix-fpml-iso20022/tools/lessons.py citation line shift
```

⭐ **It is a LOOKUP, not a gate.** Nothing returned means *"no recorded lesson matched those words"* —
never *"there is no defect here"*. The corpus holds only what has already bitten someone.

⚠️ **There is deliberately no "antipattern checking" agent.** An agent that answers *"no antipattern
applies"* is a new instrument that fails toward clean — class 1, applied to the thing meant to police
class 1 — and nothing could tell whether it looked.
