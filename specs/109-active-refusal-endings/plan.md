# Implementation Plan: Active-state refusal endings

**Branch**: `109-active-refusal-endings` | **Date**: 2026-12-31 | **Spec**: [spec.md](spec.md)

**Input**: the specification with rulings S3c-R1 to S3c-R23. **Base**: `origin/main` `7ad9389b`, where the source was read; nothing was built or run. Decisions D1 to D11: [research.md](research.md). Entities: [data-model.md](data-model.md). Observable rules: [the contract](contracts/active-refusal-endings-109.md). Validation: [quickstart.md](quickstart.md). Issues: fixpp#752, #753, #754, #781.

## Summary

1. **One sub-arm for the new endings** (D1): a missing or zero 34, a Logout with an unusable 34, a second Logon, a faulted second Logon. It picks a Text and calls `send_ending_logout_`.
2. **One absorb** (D1, D6): `send_ending_logout_` tests whether fixpp's own Logout is on the wire. That fixes `close()`'s phase 1 for the new endings and for the too-low, late-OrigSendingTime and gap-deadline ones.
3. **An unreadable 34 is one more refusal of the validate gate's slow path** (D2): a Reject for reason 4 or 6, with or without a validator, shaped as 108 shapes it.
4. **The switch** (D4, D10): one function gives the number a Reject consumes; the consume and the gap deadline both use it.
5. **When the default advances** (D3; FR-017): one predicate over three members (the highest number received, what became of the last new message, a lost place in a resend), and one function that writes them as each frame ends.
6. **An overflowing 34** (D7) is ordered as NextNumIn + 1, so its gap can close.
7. **A second Logon never reaches `fromApp`** (D1, D8). **An unknown TestReqID does nothing** (D9), and the "earlier id" window is removed.
8. **C-ABI 1.23**, BREAKING, with the switch's setter and Python name (D10; FR-018).

## Technical Context

**Language/Version**: C++23 (Clang local and CI, GCC release, MSVC Tier 2). **Dependencies**: no new one. **Storage**: `MessageStore` through the existing persist path; no format change.

**Testing**: a new `session_109_tests` bucket (`add_session_105_bucket`, labels `session;109`), re-pinned and re-targeted cells (quickstart §3, §4), C-ABI and Python cells, the header-scan fuzz harness. Targeted runs per lane plus one full `ctest` on `linux-clang-debug`.

**Performance goals**: no regression beyond §VIII.2's +5 % on `scan_frame_header_bench` and `on_inbound_frame_bench`. **Needs the owner's window first.**

**Constraints**: one new sub-arm, awaited through the split macros, on a refusal path (544's ungated class); no new lock or detached coroutine, and no heap allocation on the path of an accepted frame. No line numbers or counts in comments.

**Scale**: about 30 existing cells move; the tests are the larger half.

No NEEDS CLARIFICATION remains. Rulings S3c-R8 and S3c-R9 accept D1 to D11; S3c-R10 the Gate A round 1 corrections; S3c-R15 the advance rule after the model check; S3c-R19 to S3c-R22 the round 2 corrections ("Gate A" below).

## Constitution Check

| Article | Requirement | Before research | After design |
|---|---|---|---|
| XVI §3 | clarify before plan | PASS: spec, Session 2026-12-31 | — |
| XVI §4, XVII §1, Appendix A | Gate A; analyze | Gate A: three rounds, closed by the owner (S3c-R23; below): session FSM, ABI surface, header-scan parser | `/speckit-analyze` is T001; plan sign-off delegated by the owner (rulings record) |
| VI §4, §5 | coverage index before rows land | FIX-TV §6.2.2 and FIX44-V2's missing-34 rule are owed, and §4.5.3's index title is corrected | a task before the B&L rows |
| VII §3, §7 | TDD; fuzz for parser code | — | RED cells first (quickstart §2); the presence bit's invariant joins `fuzz_session_recovery_admin_parse` |
| VII §8 | select tests by label | — | the exit checks of Phases 3 to 9 select the feature buckets by label; a binary without a label of its own (`session_563_564_callback_send`, the toggles, the `config`, `capi` and `error` buckets) is selected by name, recorded here as the exception |
| VIII §2, §5 | +5 %; no allocation before `fromApp` | — | D5, D11; the per-frame work is one byte test, one comparison and E-7's scope guard, which allocates nothing |
| IX §1, §2 | coverage; sanitizers | — | every branch has a contract cell; targeted ASan, UBSan, TSan |
| X §1, §4, §7 | versioned C contract | — | one additive symbol; BREAKING declared; freeze and golden updated |
| XI | strand confinement | — | inline awaits only; every new member is touched on the strand |
| XV | banned patterns | — | none |
| XVI §6 | the orchestrator does not implement | docs only | docs only |

No violation.

## Project Structure

```text
src/session/scan_frame_header.hpp          # msg_seq_num_present, set beside the local flag (D5)
src/session/session.cpp                    # on_inbound_active_ (2, 4b, 8b, 10a), the refusal-ending sub-arm,
                                           # send_ending_logout_, rejected_seqnum_ and its four callers,
                                           # out_of_sequence_, too_low_logout_, too_high_, unsupported_,
                                           # the TestReqID routine, E-7's scope guard, the two Logon arms' entry to Active,
                                           # resend_gap_deadline_'s raw 34, begin_connection_
src/session/read_first_frame_bounded.hpp   # the window helpers go (D9)
include/fixpp/session/session.hpp          # declarations, E-7's three members, the slow kind
include/fixpp/session/session_config.hpp   # the switch
include/fixpp/core/error.hpp               # session_testreqid_mismatch's description
src/config/scalar_mappers.cpp, src/config/toml_config_loader.cpp
src/capi/config.cpp, include/fix/c_api/session.h, include/fix/c_api/version.h
tools/capi_freeze.sha256, tests/abi/golden/fixpp_capi_symbols.txt
bindings/python/fixpp.i                    # the setters' row of the GIL table; no wrapping rule
bindings/python/tests/wheel/test_import_surface.py
tests/session/test_109_active_refusal_endings.cpp, tests/session/CMakeLists.txt
tests/capi/ (config_builders_test.cpp, version_test.cpp, a live 109 test)
tests/config/ (the TOML key; test_quickfix_parity_table.cpp)
tests/fuzz/fuzz_session_recovery_admin_parse.cpp and seeds
spec/behaviors-and-limitations.md, spec/feature-catalogue.md, spec/coverage-index.md
.specify/api-contract.md, .specify/2i-capi.md, brain/components/ (session, session-liveness-and-reconnect,
                                           graceful-logout, inbound-message-path, c-api, config, python-api)
```

## Order of work

| Step | Content | Why here |
|---|---|---|
| 1 | The RED cells and the re-targeted cells (quickstart §2, §4) | the re-targeted ones must be green on the base first |
| 2 | The presence bit and the class function | pure; its own tests |
| 3 | `send_ending_logout_`'s absorb, with the `Lo2` and Arm D cells | every later ending relies on it |
| 4 | The refusal-ending sub-arm: 4b, 10a's Logout and zero; then 8b, step 2 and FR-010 | #752's endings, #754, #781 |
| 5 | The unreadable Reject, `rejected_seqnum_`, the switch in C++ and TOML | #752 |
| 6 | FR-017: E-7's three members, the predicate, the scope guard and the Logon writer, with suite `Refusal109AdvanceTable` and its mutants; `Resend_Live`'s overflowing run lands with step 7 | builds on step 5's `rejected_seqnum_`; one commit, since each part alone loses a message |
| 7 | The overflowing 34 | step 6's guard uses its helper for W-2's number |
| 8 | The TestReqID rule and the removals | #753; independent |
| 9 | FR-018: the C setter, golden, Python, their cells | needs step 5's option; its own commit |
| 10 | The version entry, clauses, freeze hashes, B&L, catalogue, coverage, brain | last, so that a lane W merge moves only this step |

## C ABI and Python

- The setter copies `fixpp_session_config_set_reset_on_logon`. Its doc block carries exactly one reentrancy class, "single-thread" (`tools/check_capi_reentrancy.sh`).
- `version.h` gains the 1.23 entry; `CapiVersion.CApiVersionIsExactly_1_22_0` is renamed, and `CompositeMacroValue` pins the minor too. The freeze manifest changes for `session.h` and `version.h`.
- Python needs no wrapper code: `fixpp.i` includes `session.h` and strips the prefix. The exact-set import test must list the name.

## Complexity Tracking

| Addition | Why | Simpler form, and why not |
|---|---|---|
| `highest_inbound_above_` | FR-017 needs to know whether a resend is still arriving | `is_awaiting_resend()`: loses a message (research D3) |
| `resend_position_lost_` | an unreadable resent frame may be counted only while its place is known | none: loses a message (research D3, T-1 to T-3) |
| `last_new_message_`, three values | it tells whether an earlier resend can still be arriving | two members only: L-1 to L-5 lose a message. Two bools without the number ("in-step"): changes S3c-R6's table after every resend |
| the scope guard | one writer for every way out of the arm | a write at each route: L-3 to L-5 are what a forgotten one costs |
| `inbound_seqnum_` | several arms read the number again | passing it through each sub-arm: more signatures, same rule |

## Gate A

| Round | Date | Codex | Opus, after judging | Roots addressed | Reviews (parent repository) |
|---|---|---|---|---|---|
| 1 (rewrite 1 of 2) | 2026-12-31 | P1=8 P2=10 P3=2 | P1=2 P2=9 P3=14 | A to E (S3c-R10, S3c-R11; the rule since replaced, S3c-R15 and S3c-R18) | `research/reviews/codex_109-active-refusal-endings_gate_a_review.md`, `research/reviews/opus_109-active-refusal-endings_gate_a_adversarial_review.md` |
| 2 (rewrite 2 of 2, complete) | 2026-12-31 | P1=1 P2=5 P3=5 | P1=0 P2=6 P3=10 | Fixes A to D (S3c-R19 to S3c-R22) | `research/reviews/codex_109-active-refusal-endings_gate_a_2_review.md`, `research/reviews/opus_109-active-refusal-endings_gate_a_2_adversarial_review.md` |
| 3 | 2026-12-31 | P1=0 P2=3 P3=6 | P1=0 P2=2 P3=8 | edits E1 to E28 (S3c-R23) | `research/reviews/codex_109-active-refusal-endings_gate_a_3_review.md`, `research/reviews/opus_109-active-refusal-endings_gate_a_3_adversarial_review.md` |

The owner closed Gate A with "A": the round 3 text is applied as a direct edit, with no round 4.

**Round 1: where the adversarial review disagrees with Codex, and the bundle follows it:**

| Codex | Not taken, because |
|---|---|
| P1-1: suppress the second ResendRequest | the live message that opened the second gap is not in the first answer, so nothing would ask for it |
| P1-2: persist the absolute number | it changes the `MessageStore` interface; on a persistent store an advance moves both numbers alike (X-3) |
| P1-3, P1-6, P1-7: design faults | today's behaviour, chosen by 105, 107 and 108; the statements were too broad (X-1, X-4, X-6) |
| P1-4: a recovery rule of its own for overflow | new machinery for a case of low reach; with validation off a number is not what authorizes delivery (X-2) |
| P1-8: exempt a resent Logon from the gap deadline | a stalled gap would have a frame type that can never end it (X-5) |
| P2-1: clear the highest number at a Logon reset | after a reset acknowledged at M the peer's next number is M+1, so the gap is real |
| P2-2: traffic without a deadline | the first readable message above a stuck NextNumIn opens a gap and starts the deadline |
| P2-7: M-2 is weak | after Guard (4) the cell fails at every number |
| P2-8: the acknowledgement woken before the persist ends | today's order for every Rejected message |
| P2-9: a C cell for the recovery tail | the C++ cells cover the rule, and the C cell the switch |

**Round 1: supplied texts changed after a check against the source:**

1. **Root A's two conditions**, and this rewrite's addition to them (S3c-R12), are replaced: see "After round 1".
2. **"A second request after a completed first answer also sets the bit"** no longer applies: the bit is set when the last new message was not consumed.
3. **X-5** said "for every frame type". Steps 4b, 8b and 9 and PossDup stage 1's late-OrigSendingTime ending come before the deadline, so it names them.
4. **Root D's replacement for a 108 row**: a too-low frame is not consumed either, so it suits only the rows off NextNumIn. At NextNumIn the row takes a late OrigSendingTime (quickstart §4).
5. **"789 on at both sides"** is kept as the operator's rule (`L-027-1`). The code admits a Logon above NextNumIn on fixpp's own setting alone; without the peer's, the gap waits for the next message.

**After round 1: the advance rule was model-checked and replaced (S3c-R15, owner).** Three losses had been found by hand in one rule, so it was enumerated (`research/findings/s3c-109-advance-rule-model-2026-12-31.md` in the parent repository). The check found five more (L-1 to L-5 in research D3) and none, within its bounds, in the rule now in E-7. E-7 was then implemented from its text alone and checked again (the same file, section "The rule as written in the bundle"): it matches the approved rule, and one line changed (W-3, a Reset-mode SequenceReset; S3c-R18). With it the search found no undisclosed loss within its bounds. Still not modelled: an overflowing 34, a failed persist, frames absorbed while fixpp's own Logout is on the wire, LogonReceived.

**Round 2: what changed.** Fix A: X-2, X-3 and X-7 corrected, X-9 added. Fix B: LogonReceived Rejects an unreadable 34 and keeps the number (S3c-R20; the owner is told at merge), and E-7 counts a frame refused for its BeginString as not moved (S3c-R21). The model's check of that text found one more line, the lost place after such a refusal (S3c-R22; the same file, "The BeginString line"), and no undisclosed loss with it. Fix C: wording. Fix D: cells that did not reach what they name.

**Round 2: not applied, as the adversarial review judges:**

| Proposed by Codex | Not taken, because |
|---|---|
| a cell for W-6's write to `last_new_message_` | the model found no loss without it |
| a cell for a Rejected Logout without 34 | the same test ("no number") as the zero run |
| a cell for a vetoed GapFill | the guard compares NextNumIn before and after; nothing can go wrong without a special case |
| a cell for the saturating raise | not taken then. Gate B round 1 added it (M-51): a wrap can also advance a number the rule keeps |
| cells at NextNumIn 4294967295 and 4294967294 | the overflow ending is 092's, already tested; D7 says what stage 1 does first |
| a second trace (789) for the resend flag | it drives the same branch |
| an unwinding test in the guard | harmless: the handler records Disconnected, and the members are cleared (E-7) |
| P1-1 as a blocker | the code is right and FR-006 decides it; X-7 and C-7.5 were wrong |

**Round 2: supplied text changed after a check against the source.** `moved` says "did not fail the BeginString check" where the review has "passed" it: a frame with a header fault leaves the arm before that check, so it never passed it, and W-1 would treat a consumed one as not consumed.
