# Implementation Plan: Active-state refusal endings

**Branch**: `109-active-refusal-endings` | **Date**: 2026-12-31 | **Spec**: [spec.md](spec.md)

**Input**: the specification with rulings S3c-R1 to S3c-R7. **Base**: `origin/main` `7ad9389b`, where the source was read; nothing was built or run. Decisions D1 to D11: [research.md](research.md). Entities: [data-model.md](data-model.md). Observable rules: [the contract](contracts/active-refusal-endings-109.md). Validation: [quickstart.md](quickstart.md). Issues: fixpp#752, #753, #754, #781.

## Summary

1. **One sub-arm for the new endings** (D1): a missing or zero 34, a Logout with an unusable 34, a second Logon, a faulted second Logon. It picks a Text and calls `send_ending_logout_`.
2. **One absorb** (D1, D6): `send_ending_logout_` tests whether fixpp's own Logout is on the wire. That fixes `close()`'s phase 1 for the new endings and for the too-low, late-OrigSendingTime and gap-deadline ones.
3. **An unreadable 34 is one more refusal of the validate gate's slow path** (D2): Reject 4 or 6, on every session.
4. **The switch** (D4, D10): one function gives the number a Reject consumes; the consume and the gap deadline both use it.
5. **When the default advances** (D3; FR-017, *pending the owner*): one predicate and one member.
6. **An overflowing 34** (D7) is ordered as NextNumIn + 1, so its gap can close.
7. **A second Logon never reaches `fromApp`** (D1, D8). **An unknown TestReqID does nothing** (D9), and the "earlier id" window is removed.
8. **C-ABI 1.22**, BREAKING, with the switch's setter and Python name (D10; FR-018, *pending the owner*).

## Technical Context

**Language/Version**: C++23 (Clang local and CI, GCC release, MSVC Tier 2). **Dependencies**: no new one. **Storage**: `MessageStore` through the existing persist path; no format change.

**Testing**: a new `session_109_tests` bucket (`add_session_105_bucket`, labels `session;109`), re-pinned and re-targeted cells (quickstart §3, §4), C-ABI and Python cells, the header-scan fuzz harness. Targeted runs per lane plus one full `ctest` on `linux-clang-debug`.

**Performance goals**: no regression beyond §VIII.2's +5 % on `scan_frame_header_bench` and `on_inbound_frame_bench`. **Needs the owner's window first.**

**Constraints**: no new coroutine, lock or heap allocation on the inbound path; the endings and Rejects fall under 544's ungated refusal class. No line numbers or counts in comments.

**Scale**: about 30 existing cells move; the tests are the larger half.

No NEEDS CLARIFICATION remains. FR-017 and FR-018 are planned as proposed and wait for the owner.

## Constitution Check

| Article | Requirement | Before research | After design |
|---|---|---|---|
| XVI §3 | clarify before plan | PASS: spec, Session 2026-12-31 | — |
| XVI §4, XVII §1, Appendix A | Gate A; analyze | owed: session FSM, ABI surface, header-scan parser | owed; plan sign-off delegated by the owner (rulings record) |
| VI §4, §5 | coverage index before rows land | FIX-TV §6.2.2 and FIX44-V2's missing-34 rule are owed | a task before the B&L rows |
| VII §3, §7 | TDD; fuzz for parser code | — | RED cells first (quickstart §2); the presence bit's invariant joins `fuzz_session_recovery_admin_parse` |
| VIII §2, §5 | +5 %; no allocation before `fromApp` | — | D5, D11; the per-frame work is one byte test and one comparison |
| IX §1, §2 | coverage; sanitizers | — | every branch has a contract cell; targeted ASan, UBSan, TSan |
| X §1, §4, §7 | versioned C contract | — | one additive symbol; BREAKING declared; freeze and golden updated |
| XI | strand confinement | — | inline awaits only; every new member is touched on the strand |
| XV | banned patterns | — | none |
| XVI §6 | the orchestrator does not implement | docs only | docs only |

No violation.

## Project Structure

```text
src/session/scan_frame_header.hpp          # msg_seq_num_present replaces the local flag (D5)
src/session/session.cpp                    # on_inbound_active_ (2, 4b, 8b, 10a), the refusal-ending sub-arm,
                                           # send_ending_logout_, rejected_seqnum_ and its four callers,
                                           # out_of_sequence_, too_low_logout_, too_high_, unsupported_,
                                           # the TestReqID routine, the two 789 branches, begin_connection_
src/session/read_first_frame_bounded.hpp   # the window helpers go (D9)
include/fixpp/session/session.hpp          # declarations, highest_inbound_above_, the slow kind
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
| 6 | **FR-017 alone**: the predicate, the member, suite `Refusal109AdvanceTable` | one commit, removable |
| 7 | The overflowing 34 | needs step 6's member for one writer |
| 8 | The TestReqID rule and the removals | #753; independent |
| 9 | **FR-018 alone**: the C setter, golden, Python, their cells | one commit, removable |
| 10 | The version entry, clauses, freeze hashes, B&L, catalogue, coverage, brain | last, so that a lane W merge moves only this step |

If the owner refuses S3c-R6, step 6 is dropped, and spec FR-017, contract C-3, C-2.6's condition and data-model E-7 go with it. If S3c-R7 is refused, step 9, FR-018 and C-8.2, C-8.3 go, and step 10 says "behaviour only".

## C ABI and Python

- The setter copies `fixpp_session_config_set_reset_on_logon`. Its doc block carries exactly one reentrancy class, "single-thread" (`tools/check_capi_reentrancy.sh`).
- `version.h` gains the 1.22 entry; `CapiVersion.CApiVersionIsExactly_1_21_0` is renamed. The freeze manifest changes for `session.h` and `version.h`.
- Python needs no wrapper code: `fixpp.i` includes `session.h` and strips the prefix. The exact-set import test must list the name.

## Complexity Tracking

| Addition | Why | Simpler form, and why not |
|---|---|---|
| `highest_inbound_above_` | FR-017 needs to know whether a resend is still arriving | `is_awaiting_resend()`: loses a message (research D3) |
| `inbound_seqnum_` | several arms read the number again | passing it through each sub-arm: more signatures, same rule |
