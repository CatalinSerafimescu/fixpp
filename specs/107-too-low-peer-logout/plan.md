# Implementation Plan: A peer's Logout below NextNumIn — the reset and the callback that every other received Logout gets

**Branch**: `107-too-low-peer-logout` | **Date**: 2026-11-27 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/107-too-low-peer-logout/spec.md`, with its Clarifications of 2026-11-27 (owner:
`fromAdmin` sees the too-low peer Logout; no SessionStatus(1409), follow-up fixpp#734; the owner's priority rule; derived:
a vetoed `fromAdmin` suppresses the reset, never the termination). **Base**: `origin/main` `b93b8a28`, where the source
was read. Decisions D1 to D8 and the orchestrator-ruling candidates OR-1 to OR-7 (ruled 2026-11-27: R1 to R5, below; R6 applied the
spec findings) are in [research.md](research.md), the
state and order in [data-model.md](data-model.md), the observable rules in
[contracts/too-low-peer-logout-107.md](contracts/too-low-peer-logout-107.md) (C-1 to C-9), and validation in
[quickstart.md](quickstart.md).

## Summary

B126 (fixpp#719), lane S3a. Today a peer Logout below NextNumIn, with no ending wait armed, gets FIX-SL §4.8.1's too-low
Logout and the close, but no `reset_on_logout` reset and no `fromAdmin`; the same Logout with a wait armed does reset, but
reaches no `fromAdmin`; and a too-high peer Logout at the gap deadline does not reset. Ruling R5 brings the armed-wait and the
deadline cases into 107 (OR-6, OR-7).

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
   A too-high peer Logout there (no 43=Y) takes the same steps without `fromAdmin` (ruling R5, OR-6; FR-008).
5a. **The armed wait (D5, OR-7; FR-009):** with fixpp's own ending wait armed, a too-low Logout (no 43=Y, validation on)
   reaches `fromAdmin` on `on_inbound_ending_response_`'s off-NextNumIn branch, between the event and Disconnected; no
   reply (fixpp's Logout is already on the wire).
6. **Surfaces (D6, OR-5, ruling R4):** no C-ABI change (C cannot set `reset_on_logout` and has the default `fromAdmin`),
   on the condition of quickstart §1's mandatory check (U-3); no C++ public change; TOML's existing key reaches the reset.
7. **B&L (D7):** B-104-1, B-103-10, B-105-2, B-537-2 and the 105 Departures rows amended; a 107 section with its
   Departures table; no limitation from OR-6 or OR-7 (fixed, ruling R5).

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
`on_inbound_active_out_of_sequence_`, the off-NextNumIn branch of `on_inbound_ending_response_`, one new private sub-arm), `include/fixpp/session/session.hpp` (its declaration);
tests; B&L.

No NEEDS CLARIFICATION remains: research.md resolves each point, the orchestrator ruled on the points with a real choice
(R1 to R6), and the points that ruling R5's widening newly exposed are listed under "Unsettled" (U-4 to U-6).

## Constitution Check

*GATE: before Phase 0 research, and again after the Phase 1 design.*

### Pre-research (against the spec)

| Article | Requirement | Status |
|---|---|---|
| XVI §3 | `/clarify` before `/plan` (session FSM, error semantics) | PASS: the 2026-11-27 session in spec.md |
| XVI §4, XVII §1 | `/analyze`; Gate A triggers: the session FSM and the recovery contract (a reset point, a callback on an ending route) | Gate A REQUIRED; `/analyze` after `/tasks` |
| Appendix A, XI §7, XII §9 | the four controls for a Session FSM trigger (recovery semantics): `/clarify`, `/analyze`, Gate A, user `/plan` sign-off | `/clarify`: PASS (spec.md Clarifications). `/analyze`: owed after `/tasks`. Gate A: owed. User `/plan` sign-off: SATISFIED by the owner's pre-approval under the 2026-11-27 delegation ("Yes, please run 107 end-to-end"; plan sign-off pre-approved, read with the 106 precedent), recorded in the parent repository's `decisions/speckit/107-too-low-peer-logout-owner-rulings.md` |
| X §6, §7 | ABI-affecting controls; a breaking C-ABI change declared | NOT TRIGGERED for the C ABI: no C-observable change (D6), subject to ruling R4's mandatory check (U-3). Gate A still reviews D6's reading |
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
├── data-model.md        # E-1–E-7 (E-1b included)
├── quickstart.md        # censuses, RED runs, mutants, scope
├── contracts/
│   └── too-low-peer-logout-107.md   # C-1–C-9
├── checklists/requirements.md
└── tasks.md             # /speckit-tasks (not created here)
```

### Source Code (repository root)

```text
include/fixpp/session/session.hpp      # declaration of the new private sub-arm (proposed name on_inbound_active_too_low_logout_)
src/session/session.cpp                # Arm B and the deadline site route E-1's frame to the sub-arm; the sub-arm (data-model E-3)
tests/session/test_107_too_low_peer_logout.cpp   # TooLowPeerLogout107, TooLowPeerLogout107Direct (research D8)
tests/session/test_105_logout_wait.cpp # the re-pinned T143b, T143c and T042 cells and their helpers (research D8's table)
tests/session/CMakeLists.txt           # session_107_tests
spec/behaviors-and-limitations.md      # research D7
```

**Structure Decision**: one new sub-arm in `Session` beside `on_inbound_active_logout_`, called from the two sites of
E-1. `send_ending_logout_` is unchanged for every other caller.

## Complexity Tracking

| Addition | Why needed | Simpler alternative rejected because |
|---|---|---|
| A new sub-arm rather than a flag on `send_ending_logout_` | `fromAdmin`, the event and the reset point sit between the leaf and Disconnected (research F-1, D4) | a flag in the shared helper puts receipt state into the helper every ending site calls, and keying it on the reply kind over-reaches (research D1) |

## Orchestrator rulings (2026-11-27, under the owner's delegation; the parent repository's `decisions/speckit/107-too-low-peer-logout-owner-rulings.md`)

- **OR-1 → R1, confirmed.** `fromAdmin` after the too-low Logout's write (fixpp's in-sequence order), departing from all
  three engines; recorded in B&L. Research D2.
- **OR-2 → R2, confirmed.** A rejecting `fromAdmin` draws the in-sequence path's best-effort Reject, after the Logout; no
  reset; the session still ends. A throw: `app_callback_threw`, no Reject, no reset. Research D3.
- **OR-3 and OR-4 → R3, confirmed.** The route is a receipt arm; the gap-deadline and AwaitingResend routes apply the same
  rule. Research D4, D5.
- **OR-5 → R4, confirmed on one condition.** No C-ABI bump; quickstart §1's check of the C-reachable validation-off
  parse-failure edge (U-3) is a mandatory task, and a different later `fixpp_session_close` or `fixpp_session_send` return
  makes the change C-ABI 1.20 BREAKING-behaviour. Research D6.
- **OR-6 → R5, overturned: fixed in 107.** A too-high peer Logout (no 43=Y, validation on) at the gap deadline takes the
  receipt route after the deadline's Logout: the event, Disconnected, the reset under the knob; no `fromAdmin` (103 Risk
  R8, B-103-7). Spec FR-008. Research D5.
- **OR-7 → R5, overturned: fixed in 107.** With fixpp's own ending wait armed, E-1's frame (below NextNumIn, no 43=Y,
  validation on) reaches `fromAdmin` on `on_inbound_ending_response_`'s off-NextNumIn branch, between the event and
  Disconnected, with the armed in-sequence route's reject, throw and late-parse endings. Spec FR-009. Research D5.
- **SF-1 to SF-4 → R6, applied** to spec.md (SC-001, US1 scenario 2, FR-002, Assumptions).

## Unsettled

- **U-1, OR-1's order.** Settled by ruling R1.
- **U-2, OR-6 and OR-7.** Settled by ruling R5 (fixed in 107).
- **U-3, OR-5's C-reachable edge (ruling R4: a mandatory task).** A too-low Logout that fails `fromAdmin`'s parse on a C
  session with inbound validation off now ends by a terminal `close()` after the Logout (research D6). R5 makes the same
  edge reachable on the armed route (a new parse there); the check covers both. The C reads checked at plan time are
  unchanged; what a later C call returns on that session is quickstart §1's check, and a difference makes 107 a C-ABI 1.20
  BREAKING change for that edge.
- **U-4 (new, after R5): received Logouts that still end the session with no reset.** These cases remain, R5 names none
  of them, and FR-006 freezes the PossDup ones:
  - the PossDup Logout at the gap deadline (`LogoutWait105.PeerPossDupLogoutNoOrigSendingTimeAtGapDeadline_DeadlineLogoutNoWait`);
  - the Arm-D Logout after the OrigSendingTime Reject (`LogoutWait105.PeerPossDupLogoutLateOrigSendingTime_*`);
  - a too-high Logout whose 103 mark another ending claims (105 contract C-2.8, disclosed in B-105-2).

  Meanwhile the armed route resets a PossDup Logout below NextNumIn (`LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait`).
  This is the same "same Logout, different handling" class. The orchestrator either keeps these cases out of 107, as B&L
  limitations with a follow-up issue, or widens again.
- **U-5 (new, after R5): the too-high Logout's `fromAdmin`.** 103 Risk R8 gives no too-high Logout a `fromAdmin`. Its
  reason was "fixpp hands no out-of-sequence frame to `fromAdmin`" (103 research), and FR-004 breaks that principle for a
  too-low Logout. QuickFIX C++, J and Go call `fromAdmin` for every Logout. 107 keeps R8 on Arm B, the deadline site and the
  armed branch, which makes the rule "below NextNumIn: yes, above: no". The open choice: lift R8 for the too-high Logout, at least where the frame is
  still in hand (the deadline, the immediate acknowledgement, the armed route), or keep it as a recorded departure. The 103
  bound's later acknowledgement no longer holds the frame. A related `fromAdmin` gap R5 did not decide: with
  `validate_sequence_numbers` off, the unarmed knob-off arm delivers an out-of-sequence admin frame to `fromAdmin` (a
  Logout included) and stays Active, while the armed branch keeps today's no-`fromAdmin` ending for it (FR-009 requires
  validation on, FR-006 freezes the knob-off route).
- **U-6 (new, after R5): the armed route's reject.** No cell pins what `on_inbound_active_logout_` writes when
  `fromAdmin` rejects a Logout that ended fixpp's own wait. FR-009 makes the new armed route take that disposition by
  construction, and tasks add a control cell for both. FIX 4.4 Volume 2 (the logout initiator "should not send any
  messages", quoted in B-103-14) bears on whether a Reject should follow fixpp's own Logout at all. If the orchestrator
  rules that it should not, both armed routes change together.

## Spec findings (applied to spec.md by ruling R6)

- **SF-1.** SC-001's routes: Engine initiator, Engine acceptor, direct Session and TOML; the C ABI is SC-003's (research F-7).
- **SF-2.** US1 scenario 2: with the knob off the frame now also reaches `fromAdmin` and emits the event; "today's
  behaviour" holds for the stored numbers only.
- **SF-3.** FR-002: the event fires with or without the knob (B-104-1); only the reset is under the knob.
- **SF-4.** Assumptions: no C-ABI bump, subject to R4.

## Deferred to tasks.md

- The census of quickstart §1, each hit dispositioned (re-pinned, unchanged control, or not this route).
- The knob-off arm's control cell, if the census finds none.
- `DirectRig`'s knob setting, which decides whether the direct T143b cell gains a reset assertion.
- Quickstart §1's C-reachable edge check (ruling R4), on the unarmed and the armed route, recorded with its outcome; a
  difference reopens D6 and makes the change C-ABI 1.20 BREAKING-behaviour.
- The re-pins of research D8's table (the T143b, T143c and T042 cells and their helpers), each RED on the base first.
