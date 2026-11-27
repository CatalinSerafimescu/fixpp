# Implementation Plan: A peer's Logout below NextNumIn — the reset and the callback that every other received Logout gets

**Branch**: `107-too-low-peer-logout` | **Date**: 2026-11-27 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/107-too-low-peer-logout/spec.md`, with its Clarifications of 2026-11-27 (owner:
`fromAdmin` sees the too-low peer Logout; no SessionStatus(1409), follow-up fixpp#734; the owner's priority rule; derived:
a vetoed `fromAdmin` suppresses the reset, never the termination). **Base**: `origin/main` `b93b8a28`, where the source
was read. Decisions D1 to D8 and the orchestrator-ruling candidates OR-1 to OR-7 are in [research.md](research.md), the
state and order in [data-model.md](data-model.md), the observable rules in
[contracts/too-low-peer-logout-107.md](contracts/too-low-peer-logout-107.md) (C-1 to C-8), and validation in
[quickstart.md](quickstart.md).

## Summary

B126 (fixpp#719), lane S3a. Today a peer Logout below NextNumIn, with no ending wait armed, gets FIX-SL §4.8.1's too-low
Logout and the close, but no `reset_on_logout` reset and no `fromAdmin`; the same Logout with a wait armed does reset.

1. **The reply stays the documents' (FR-001).** The too-low Logout with its Text(58), no wait, close after the write.
2. **A receipt route for that frame (D1, D4).** In `on_inbound_active_out_of_sequence_`, a 35=5 frame refused as too low,
   without 43=Y, with sequence validation on, leaves `send_ending_logout_` for a new sub-arm that is a receipt arm in
   B-104-1's sense: the receipt owner at entry; the Logout (kind reply); the sequence-reset event, with or without the
   knob; `fromAdmin`; no persist; Disconnected (`onLogout` with the pre-reset numbers); the reset point under the knob
   unless `fromAdmin` rejected; the close at the frame's exit.
3. **`fromAdmin` after the write (D2, OR-1).** fixpp's in-sequence order, a departure from all three engines, chosen
   because QuickFIX's order lets a send from `fromAdmin` precede the ending Logout and makes a throwing `fromAdmin` write
   after the throw.
4. **A rejecting `fromAdmin` (D3, OR-2):** a best-effort Reject after the Logout, no reset, the session ends. A throw ends
   it with `app_callback_threw`, no reset.
5. **The gap deadline (D5, OR-4):** past it the deadline's Logout is written instead, and the same receipt steps follow.
6. **Surfaces (D6, OR-5):** no C-ABI change (C cannot set `reset_on_logout` and has the default `fromAdmin`); no C++
   public change; TOML's existing key reaches the reset.
7. **B&L (D7):** B-104-1, B-103-10, the 105 Departures row amended; a 107 section with its Departures table; two
   limitations (OR-6, OR-7).

## Technical Context

**Language/Version**: C++23 (Clang 22 local and CI; GCC release sanity; MSVC Tier 2).

**Primary Dependencies**: standalone Asio (coroutines), GoogleTest. No new dependency.

**Storage**: `MessageStore` (memory and file), through the existing receipt reset unit (`run_receipt_reset_unit_`).

**Testing**: GoogleTest cells on the 105 Engine rig (`WaitCell`) and direct rig, the 104 receipt rigs for the store and
reply endings, the C ABI's `Capi105Wait` scene unchanged. **Scope (owner, as 106):** targeted runs by label or binary on
each lane, plus ONE full `ctest` on `linux-clang-debug` (quickstart §5).

**Target Platform**: Linux (Tier 1), Windows MSVC (Tier 2: the new test target built with `-k 0` before the first
labelled push).

**Project Type**: library (fixpp session layer).

**Performance Goals**: none new; the route runs at most once per connection, at its end.

**Constraints**:
- No allocation between the frame's parse and `fromAdmin` beyond the in-sequence path's (`parse_and_dispatch_` over the
  session's inbound parse buffer).
- No new coroutine, mutex or `replay_gate` use; the reset point is the existing one-strand-turn sequence.
- No new local held across an await that outlives the frame (the Text buffer lives in the arm's frame, as today).

**Scale/Scope**: `src/session/session.cpp` (Arm B, the deadline's site at the head of
`on_inbound_active_out_of_sequence_`, one new private sub-arm), `include/fixpp/session/session.hpp` (its declaration);
tests; B&L.

No NEEDS CLARIFICATION remains: research.md resolves each point, and the points with a real choice are listed under
"Unsettled" for the orchestrator.

## Constitution Check

*GATE: before Phase 0 research, and again after the Phase 1 design.*

### Pre-research (against the spec)

| Article | Requirement | Status |
|---|---|---|
| XVI §3 | `/clarify` before `/plan` (session FSM, error semantics) | PASS: the 2026-11-27 session in spec.md |
| XVI §4, XVII §1 | `/analyze`; Gate A triggers: the session FSM and the recovery contract (a reset point, a callback on an ending route) | Gate A REQUIRED; `/analyze` after `/tasks` |
| Appendix A, XI §7, XII §9 | the four controls for a Session FSM trigger (recovery semantics): `/clarify`, `/analyze`, Gate A, user `/plan` sign-off | `/clarify`: PASS (spec.md Clarifications). `/analyze`: owed after `/tasks`. Gate A: owed. User `/plan` sign-off: SATISFIED by the owner's pre-approval under the 2026-11-27 delegation ("Yes, please run 107 end-to-end"; plan sign-off pre-approved, read with the 106 precedent), recorded in the parent repository's `decisions/speckit/107-too-low-peer-logout-owner-rulings.md` |
| X §6, §7 | ABI-affecting controls; a breaking C-ABI change declared | NOT TRIGGERED for the C ABI: no C-observable change (D6). Gate A still reviews D6's reading |
| IV | the C++ library is primary; no new C symbol | PASS |
| XVI §6 | the orchestrator does not implement | this bundle is docs only |

### Post-design (against research, data-model and the contract)

| Article | Clause | Design's answer |
|---|---|---|
| VI | FIX coverage | FIX-SL §4.8.1 and FIX-TC 2(c) keep their reply (C-1); no coverage-index row changes state |
| VII §3, §4 | TDD; no code without a test | every new behaviour has a cell RED on `b93b8a28` (research D8, quickstart §2); the re-pinned 105 cells are edited before the code |
| VII §5 | the conformance corpus | unchanged reply for 2(c); the corpus runs as for any PR |
| VII §7 | fuzzing for parser-touching code | not triggered: no parser change; the frame is parsed by the existing `parse_and_dispatch_` |
| VIII §2, §3 | +5 % budget; a benchmark with a perf change | not a perf change: an ending route, at most once per connection, off the send and parse hot paths; no bench owed |
| VIII §5, XV §1 | zero allocation between parse and `fromApp` on the hot path | the new `fromAdmin` call is the in-sequence Logout path's, over the inbound parse buffer and stack arenas; nothing new allocates |
| IX §1 | diff coverage 95/85, no uncovered error path | each early ending of data-model E-3 has a cell (research D8: reply endings, reject, throw, late parse failure, close during the receipt) |
| IX §2 | ASan, UBSan, TSan | targeted runs of the touched binaries (quickstart §5) |
| X §1, §4, §7 | the versioned C contract; append-only codes; BREAKING declared | no C symbol, no code, no C-observable behaviour: `version.h` untouched (D6, OR-5) |
| XI §1–4 | coroutines, cancellation, strand | the reset point reuses the in-sequence path's cancellation reset and restore around `run_receipt_reset_unit_`; strand-confined; no new mutex |
| XIII §2 | async logging | no new record |
| XIV §2 | pluggable interfaces | no interface change; `Application::fromAdmin` already covers MsgType 5 |
| XV §9, §15 | no `std::mutex` in coroutines; no application-message drop | none added; a send from `fromAdmin` is refused with `session_invalid_state_for_send`, as B-103-14 already does in the Logout window, not dropped |
| XVII §2, §8 | Gate B; `/speckit-verify` after `/implement` | planned |
| XIX §5 | API pages regenerate | no public header changes |

No violation. Complexity Tracking records the one structural addition.

## Project Structure

### Documentation (this feature)

```text
specs/107-too-low-peer-logout/
├── spec.md
├── plan.md              # this file
├── research.md          # F-1–F-8, D1–D8, OR-1–OR-7, supersession, risks
├── data-model.md        # E-1–E-6
├── quickstart.md        # censuses, RED runs, mutants, scope
├── contracts/
│   └── too-low-peer-logout-107.md   # C-1–C-8
├── checklists/requirements.md
└── tasks.md             # /speckit-tasks (not created here)
```

### Source Code (repository root)

```text
include/fixpp/session/session.hpp      # declaration of the new private sub-arm (proposed name on_inbound_active_too_low_logout_)
src/session/session.cpp                # Arm B and the deadline site route E-1's frame to the sub-arm; the sub-arm (data-model E-3)
tests/session/test_107_too_low_peer_logout.cpp   # TooLowPeerLogout107, TooLowPeerLogout107Direct (research D8)
tests/session/test_105_logout_wait.cpp # the re-pinned T143b and T143c cells (research D8's table)
tests/session/CMakeLists.txt           # session_107_tests
spec/behaviors-and-limitations.md      # research D7
```

**Structure Decision**: one new sub-arm in `Session` beside `on_inbound_active_logout_`, called from the two sites of
E-1. `send_ending_logout_` is unchanged for every other caller.

## Complexity Tracking

| Addition | Why needed | Simpler alternative rejected because |
|---|---|---|
| A new sub-arm rather than a flag on `send_ending_logout_` | `fromAdmin`, the event and the reset point sit between the leaf and Disconnected (research F-1, D4) | a flag in the shared helper puts receipt state into the helper every ending site calls, and keying it on the reply kind over-reaches (research D1) |

## Orchestrator-ruling candidates (research.md; the orchestrator confirms or overturns each)

- **OR-1 (brief b).** `fromAdmin` after the too-low Logout's write (fixpp's in-sequence order), departing from all three
  engines. Research D2.
- **OR-2 (brief a).** A rejecting `fromAdmin` draws the in-sequence path's best-effort Reject, after the Logout; no reset;
  the session still ends. A throw: `app_callback_threw`, no Reject, no reset. Research D3.
- **OR-3 (brief c).** The route is a receipt arm: owner at entry; event with or without the knob; Disconnected then the
  reset point; B-104-1's reply-ending taxonomy. Research D4.
- **OR-4 (brief d).** At the gap deadline the deadline's Logout, then the same receipt steps; AwaitingResend before the
  deadline is Arm B's route. Research D5.
- **OR-5 (brief e).** No C-ABI change, no version bump; Python and TOML unaffected (TOML reaches the reset through its
  existing key). Research D6.
- **OR-6.** A too-high peer Logout at the gap deadline keeps today's no-reset ending; disclosed; a follow-up issue.
  Research D5.
- **OR-7.** The armed-wait route keeps calling no `fromAdmin` for a Logout off NextNumIn (FR-006); disclosed; a follow-up
  issue. Research D5's last paragraph.

## Unsettled (a real choice with a downside, left to the orchestrator)

- **U-1, OR-1's order.** The documents are silent and QuickFIX C++ calls `fromAdmin` before its reply. The plan takes the
  opposite order for two concrete downsides of QuickFIX's (a send from `fromAdmin` would precede the ending Logout; a
  throwing `fromAdmin` would need a write after the throw). The cost is a drop-in difference an application porting from
  QuickFIX C++ can observe: in `fromAdmin` the reply is already on the wire, and a Reject follows the Logout.
- **U-2, OR-6 and OR-7.** Both leave the "same Logout, different handling" class partly open (the defect class #719 is
  about): a too-high Logout at the deadline does not reset, and the armed route calls no `fromAdmin`. Closing them in 107
  contradicts FR-006 and widens the spec's predicate, so the plan discloses them and asks for follow-up issues; the
  orchestrator may instead widen 107's scope.

- **U-3, OR-5's one C-reachable edge.** A too-low Logout that fails `fromAdmin`'s parse on a C session with inbound
  validation off now ends by a terminal `close()` after the Logout (research D6). The C reads checked at plan time are
  unchanged; what a later C call returns on that session is a quickstart §1 check. A difference makes 107 a C-ABI 1.20
  BREAKING change for that edge.

## Spec findings (for the orchestrator to apply to spec.md; this bundle does not edit it)

- **SF-1.** SC-001 lists "C ABI" among the routes on which the next session starts from the initial numbers, and the
  Assumptions say `reset_on_logout` "already exists on every surface". Neither holds: no C setter writes it and Python wraps
  the C ABI (research F-7). Suggested: SC-001's routes are Engine initiator, Engine acceptor, direct Session and TOML; the C
  ABI is SC-003's (wire unchanged).
- **SF-2.** US1 scenario 2 says "everything above holds except that the stored numbers are unchanged (today's behaviour)".
  With the knob off the frame now also reaches `fromAdmin` and emits the sequence-reset event (research D4), so "today's
  behaviour" holds for the numbers only.
- **SF-3.** FR-002's "emitting the same sequence-reset event those points emit" sits under "Under `reset_on_logout`"; the
  event fires with or without the knob (B-104-1), and the plan reads it so.
- **SF-4.** The C-ABI Assumption ("a C-ABI MINOR bump ... if the reset is classed as BREAKING behaviour") is settled by D6:
  no bump.

## Deferred to tasks.md

- The census of quickstart §1, each hit dispositioned (re-pinned, unchanged control, or not this route).
- The knob-off arm's control cell, if the census finds none.
- `DirectRig`'s knob setting, which decides whether the direct T143b cell gains a reset assertion.
- Filing the two follow-up issues of OR-6 and OR-7 (labelled), once the orchestrator confirms them, and naming them in the
  B&L limitation rows.
