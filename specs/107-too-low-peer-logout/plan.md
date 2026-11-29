# Implementation Plan: A peer's Logout below NextNumIn — the reset and the callback that every other received Logout gets

**Branch**: `107-too-low-peer-logout` | **Date**: 2026-11-27 | **Spec**: [spec.md](spec.md)

**Input**: Feature specification from `/specs/107-too-low-peer-logout/spec.md`, with its Clarifications of 2026-11-27 (owner:
`fromAdmin` sees the too-low peer Logout; no SessionStatus(1409), follow-up fixpp#734; the owner's priority rule; derived:
a vetoed `fromAdmin` suppresses the reset, never the termination). **Base**: `origin/main` `b93b8a28`, where the source
was read. Decisions and the orchestrator-ruling candidates OR-1 to OR-7 (ruled 2026-11-27: R1 to R5, below; R6 applied the
spec findings; R7 and R8 define the class and the Reject after fixpp's own Logout, with research's closed enumeration of
received-Logout routes and decisions D9, D10; R9 confirms the plan's parity decisions and interpretations and settles
U-7 and U-9 to U-12, with decision D11; R10 confirms I-3 and settles U-13 and U-14; R11 settles research's section
"T135") are in [research.md](research.md), the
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
   *(Superseded by ruling R7: it reaches `fromAdmin` once, after the deadline's Logout and the event; FR-008 as
   amended, item 8.)*
5a. **The armed wait (D5, OR-7; FR-009):** with fixpp's own ending wait armed, a too-low Logout (no 43=Y, validation on)
   reaches `fromAdmin` on `on_inbound_ending_response_`'s off-NextNumIn branch, between the event and Disconnected; no
   reply (fixpp's Logout is already on the wire). *(Widened by ruling R7: off NextNumIn at any number, any
   PossDupFlag(43) but a PossDup Logout below NextNumIn, validation on or off; FR-009, item 8.)*
6. **Surfaces (D6, OR-5, ruling R4):** no C-ABI change (C cannot set `reset_on_logout` and has the default `fromAdmin`),
   on the condition of quickstart §1's mandatory check (U-3); no C++ public change; TOML's existing key reaches the reset.
   *(Amended for ruling R9:)* the C++ `Session` layout changes (the mark's veto, the owed claim reset; research decision D11);
   the mark route's new parse joins R4's check; the validation-off route is not C-reachable (no C setter).
7. **B&L (D7):** B-104-1, B-103-7, B-103-10, B-105-2, B-537-2, 104's DQ-12, DQ-12a and DQ-14, and the 105 Departures
   rows amended; a 107 section (B-107-1, the class) with its Departures table and its surfaces line; no limitation from
   R5, R7 or R8; one from R9, L-107-1 (U-10). *(Ruling R18:)* L-497-1 gains condition (7): no zero is claimed for the
   received-Logout endings (tasks T157a).
8. **The class (ruling R7; research's closed enumeration, D9).** Every received peer Logout that ends the session gets
   the reset under the knob and one `fromAdmin`, on every route, with exceptions keyed on the frame class only (a
   PossDup Logout below NextNumIn or one stage 1 refuses: the reset, no `fromAdmin`; MsgSeqNum(34) missing,
   unparseable or 0, a refused identity, an unreadable frame, an acceptor's first frame: neither). New in the class:
   LogoutSent and LogonSent gain `fromAdmin` (LogonSent with either knob); the too-high Logout gains `fromAdmin` on
   every route (103 Risk R8 lifted); the ending that claims a pending too-high mark gains the reset (once its claiming Logout has its MsgSeqNum, item 15); the PossDup and
   Arm-D Logouts at their endings gain the reset; the armed route's reset for a MsgSeqNum(34) of 0 is withdrawn.
   *(Ruling R9:)* the validation-off out-of-sequence Logout (enumeration E1) joins the class and ends the session;
   *(ruling R10, U-14)* so does the validation-off PossDup Logout above NextNumIn that stage 1 passed (E2-upper).
9. **No Reject after fixpp's own Logout (ruling R8, D10).** On the armed wait, LogoutSent, the give-up's and close's
   Logout in flight, a rejecting `fromAdmin` writes no Reject (FIX 4.4 Vol. 2, p. 25); R2 stays where fixpp's Logout
   is the response.
10. **Ruling R9 (research decision D11).** The 103 mark's `fromAdmin` runs at receipt, after the mark is set and before
   fixpp's ResendRequest (U-7); a rejecting one's veto travels with the mark, so the acknowledgement or the claim makes
   no reset, and its Reject follows the Logout that acknowledges or claims the mark (I-3, confirmed by ruling R10). The ending
   that claims a pending mark owes the reset, decided at the claiming site and consumed after its Disconnected (U-8);
   *(rulings R27, R28, item 15)* it is acted on only once the claiming Logout has its MsgSeqNum.
   LogonSent's rejecting `fromAdmin` writes no Reject (U-9). With sequence validation off, an out-of-sequence Logout
   without 43=Y takes the receipt sub-arm with a plain reply and ends the session (U-11). U-10 stays outside the class
   as limitation L-107-1; U-12's literal reading is rejected (no change). *(Ruling R10:)* I-3 confirmed; U-13 outside
   the class as D11f; U-14 included (row E2 splits into E2-upper and E2-lower).
11. **Ruling R11 (research's section "T135").** With sequence validation off, stage 1 still runs before the PossDup and
   knob-off arms. A 43=Y Logout above NextNumIn whose OrigSendingTime(122) is missing or unparseable draws
   Reject(373=1) and the session stays Active (row D7, outside the class); one whose 122 is later than SendingTime(52)
   draws Reject(373=10), then the Logout, then row D4's handling (the reset under the knob, no `fromAdmin`). No code
   beyond the class's: the Arm D ending that row D4 already needs covers it.
12. **Rulings R13 and R14 (the step 9 checklist audit).** R13: the Logout arms of LogoutSent and LogonSent classify the
   frame by MsgSeqNum(34) and PossDupFlag(43) for the reset and `fromAdmin` only (a 34 missing, unparseable or 0:
   neither; 43=Y below NextNumIn: the reset, no `fromAdmin`); the frame still ends the wait or the arm (104 DQ-14);
   no FR-012 exception (data-model E-9 step 2a; tasks T080a). R14: contract C-9.6's reading confirmed; the audit's
   design additions (data-model E-9's phase-1 wake, E-13's reset before the close, E-2's receipt owner at Arm D's
   ending) accepted for Gate A; the pre-existing BeginString or CompID silent ending filed as fixpp#738.
13. **Rulings R18 and R19 (Gate A round 2).** R18: the class's allocation posture is that of 544's owner rulings R-6
   and R-7 (`B-544-1`, `L-497-1`): the received-Logout endings are ungated once-per-connection work with no zero
   claimed (`L-497-1` condition (7), tasks T157a); the frames are found by recipe (Technical Context, Constraints); the
   route witness is tasks T163c, the per-message regression guard tasks T163b. R19: every site that claims a pending
   too-high mark reads its veto (as scoped by ruling R20: where the veto can change an outcome), the receipt sub-arm's
   included (data-model E-13); no received frame reaches
   `fromAdmin` twice, so a too-high Logout that meets the gap deadline while a mark is pending takes row D8b's ending
   with no `fromAdmin` (row D12's rule governs the delivery). Cells tasks T106a, mutant M49 (T122b), the claim-site
   census at the head tasks T113a and T145.
14. **Rulings R23 to R26 (Gate A loop instance 2).** R23: a claiming ending's exit that writes no Logout clears the owed
   reset with no reset; M33 is "no cell by construction" (superseding R22 (2)); M42's fallback is keyed on whether its
   scene sets the flag. R24: that covers `close(graceful)`'s phase-1 error exits, and a vetoed mark whose claiming
   Logout fails in its writer draws no Reject. R25: both narrowed to the writer's `toAdmin`-throw and failed-assign
   returns; `ClaimedByGracefulClose_Resets` pinned as the unanswered case. R26: the owed Reject is recorded in the owed
   reset's strand-only field (`none`, `reset` or `reject`), and that cell gets its real-time witness grace. The
   exit-keyed parts of R23 (1), R24 (1), R25 and R26 are superseded by R27. Data-model E-13; tasks T106b to T106d,
   T112, T122d.
15. **Rulings R27 and R28 (after Gate A loop instance 2).** R27: the owed outcome becomes actionable only when the
   claiming Logout's writer assigns its MsgSeqNum, one point per writer; a Logout that got its number resets or draws
   its Reject, one that never got it does neither (the replay gate's refusal and the build failure depart from R25).
   R28: a claim landing after the Logout in flight has its number is actionable at once (1); reading (i) and reading
   (ii)'s force-close reset nothing and join T156's departure row (2); a record keyed to a Logout in flight is consumed
   only once its writer resolves, and when close's grace ends the wait first a reset due at the later assignment is
   still made and the Reject is not written (3; M51 arm (g)); keying to the in-flight Logout is confirmed (4); the
   quickstart M34 narrowing is accepted (5). Data-model E-13; tasks T022, T106b, T112, T122d, T156.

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
- Allocation: the Constitution Check's post-design row VIII §5, XV §1, in the form of 544's owner rulings R-6 and R-7
  (ruling R18). Its frames are found by this recipe, never listed: every `asio::awaitable` member added, and every new
  `co_await` of one on a route of research's closed enumeration,
  `git diff origin/main...HEAD -- src/session include/fixpp/session | grep -n 'asio::awaitable<\|co_await'`, each hit
  read against the enumeration. The route witness is tasks T163c (rows D1, D5 and D11a on the 544 run-thread rig, each
  window closing after the reset unit returns, with a known positive at the window's tail). The per-message regression
  guard is the existing Release mallocnesia windows `alloc_guard_544_wa_active_heartbeat_mallocnesia` and
  `alloc_guard_544_wb_active_app_message_mallocnesia` (tasks T163b). Tasks T163a's operator-new counter of
  `tests/alloc_guard/test_093_pump_active_read_alloc_guard.cpp` (ctest `alloc_guard_093_pump_active_read`) is
  evidence only. Its blind spots: the count is compiled out under ASan, TSan and MSan, the binary is not built on
  Windows, `std::aligned_alloc` (where asio's coroutine frames come from, the sub-arm's included) is not counted, and
  its window ends inside `fromAdmin`, before the reset tail.
- No new spawned coroutine (`co_spawn`), mutex or `replay_gate` use (the new sub-arm is awaited inline, as every
  inbound sub-arm is); the reset point is the existing one-strand-turn sequence. Checked at the head by tasks T172.
- No new local held across an await that outlives the frame (the Text buffer lives in the arm's frame, as today).

**Scale/Scope**: `src/session/session.cpp` (Arm B, the deadline's site at the head of
`on_inbound_active_out_of_sequence_`, the off-NextNumIn branch of `on_inbound_ending_response_`, one new private sub-arm;
since ruling R7 also `on_inbound_logout_sent_`, arm S of `on_inbound_logon_sent_`, `on_inbound_active_logout_`'s reject,
`on_inbound_active_poss_dup_`'s Arm D, `acknowledge_peer_logout_` and the 103 mark's receipt, and the claim sites of
`claim_peer_logout_none_` that end the session with a Logout of fixpp's; since ruling R9 also the knob-off arm of
`on_inbound_active_out_of_sequence_` and the mark-setting branch of `on_inbound_active_too_high_logout_`; since
ruling R10 the PossDup arm of `on_inbound_active_out_of_sequence_`),
`include/fixpp/session/session.hpp` (its declaration; since R9 the mark's veto and the owed claim reset, a layout
change); tests; B&L.

No NEEDS CLARIFICATION remains at plan level: research.md resolves each point, the orchestrator ruled on the points with a real choice
(R1 to R9), U-4 to U-6 are settled by R7 and R8, U-7 and U-9 to U-12 by R9 (U-11 widens the class by ruling, to
enumeration row E1), and U-8's mechanism is research decision D11. I-3, U-13 and U-14 are settled by ruling R10 (U-14 adds row E2's
upper half to the class). The point R10 left open, a PossDup Logout with validation off that stage 1 refuses
(research's section "T135"), is settled by ruling R11 (below).

## Constitution Check

*GATE: before Phase 0 research, and again after the Phase 1 design.*

### Pre-research (against the spec)

| Article | Requirement | Status |
|---|---|---|
| XVI §3 | `/clarify` before `/plan` (session FSM, error semantics) | PASS: the 2026-11-27 session in spec.md |
| XVI §4, XVII §1 | `/analyze`; Gate A triggers: the session FSM and the recovery contract (a reset point, a callback on an ending route) | Gate A REQUIRED; `/analyze`: done, re-run 4 |
| Appendix A, XI §7, XII §9 | the four controls for a Session FSM trigger (recovery semantics): `/clarify`, `/analyze`, Gate A, user `/plan` sign-off | `/clarify`: PASS (spec.md Clarifications). `/analyze`: done, re-run 4 (its findings applied in "107: analyze re-run 4 findings applied"). Gate A: CONVERGED 2026-11-28 (loop instance 3, round 1; plan "Gate A"). User `/plan` sign-off: SATISFIED by the owner's pre-approval under the 2026-11-27 delegation ("Yes, please run 107 end-to-end"; plan sign-off pre-approved, read with the 106 precedent), recorded in the parent repository's `decisions/speckit/107-too-low-peer-logout-owner-rulings.md` |
| X §6, §7 | ABI-affecting controls; a breaking C-ABI change declared | NOT TRIGGERED for the C ABI: no C-observable change (D6), subject to ruling R4's mandatory check (U-3), which since ruling R7 also covers LogoutSent (a C session's close, answered) and LogonSent (a C initiator refused), where `fromAdmin`'s parse is new, and since ruling R9 the 103 mark's receipt (U-7); since the step 9 audit it names every such route, the gap deadline (D8a, D8b), the immediate acknowledgement (D9) and a Logout of fixpp's in flight (D14 (ii), D15) included (research decision D6). The validation-off route (U-11) has no C setter. The C++ `Session` layout changes (R9, research decision D11), recorded in B&L. Gate A still reviews D6's reading |
| IV | the C++ library is primary; no new C symbol | PASS |
| XVI §6 | the orchestrator does not implement | this bundle is docs only |

### Post-design (against research, data-model and the contract)

| Article | Clause | Design's answer |
|---|---|---|
| VI | FIX coverage | FIX-SL §4.8.1 and FIX-TC 2(c) keep their reply (C-1). No coverage-index row changes state unless tasks T181 finds an OFFICIAL catalogue row this feature owns (its Feature column names 107, or its subject is fixpp#719 or B126): such a row flips to `done` with its entry; a row 107 only amends keeps its state and gains a dated note |
| VII §3, §4 | TDD; no code without a test | every new behaviour has a cell RED on `b93b8a28` (research decision D8, quickstart §2); the re-pinned 105 cells are edited before the code |
| VII §5 | the conformance corpus | unchanged reply for 2(c); the corpus runs as for any PR |
| VII §7 | fuzzing for parser-touching code | not triggered: no parser change. The new routes call the existing `parse_and_dispatch_` over the same inbound parse buffer, with the frame bytes a Logout at NextNumIn already brings to it (only MsgSeqNum(34) differs), so no input reaches the parser that it could not reach at the base; the existing harnesses cover it |
| VIII §2, §3 | +5 % budget; a benchmark with a perf change | not a perf change: an ending route, at most once per connection, off the send and parse hot paths; no bench owed |
| VIII §5, XV §1 | zero allocation between parse and `fromApp`; the in-memory path "MUST stay zero-allocation per message" | **PASS under 544's owner rulings R-6 and R-7** (ruling R18, Gate A round 2; `.specify/544-hot-path-zero-alloc.md` §0 and §5; B&L `B-544-1`, `L-497-1`). VIII §5: its literal endpoint is `fromApp`, which no delivery of the class reaches (FR-010); read broadly, as `B-544-1` reads it, the class falls under R-6's justified deviation as ungated work. XV §1: by R-7, its per-message zero is the conditional steady-state zero of the gated paths, and ungated once-per-connection work (the Logon chain, Reject, resend) is disclosed with no zero claimed (`L-497-1` (3)). The received-Logout endings are such work, at most once per connection: 107 adds `L-497-1` condition (7), no zero claimed for the received-Logout ending routes (the receipt sub-arm and the owed-reset unit; tasks T157a; flagged for the owner's review at merge). Not made frameless: inlining the sub-arm would copy its steps into its four call sites, or grow `on_inbound_active_out_of_sequence_`'s frame, which also runs per message for the PossDup redelivery, the trade 544 §2.2 split on purpose (R18); T033's shared reset-point sequence is a statement macro, so it adds no frame (Gate A round 2, N-2). The frames: by Technical Context's recipe, not by list. Per-frame additions on the per-message path: non-allocating flag and field reads (ruling R13's MsgSeqNum(34) and PossDupFlag(43) reads in the cold arms, the mark's veto, `own_logout_on_the_wire_`). Witnesses: the route, tasks T163c; the per-message regression guard, tasks T163b (its interceptor sees `aligned_alloc`, shown by `alloc_guard_aligned_new_positive_control_mallocnesia`); tasks T163a's operator-new reading is evidence with its blind spots disclosed |
| IX §1 | diff coverage 95/85, no uncovered error path | each early ending of data-model E-3 has a cell (research decision D8: reply endings, reject, throw, late parse failure, close during the receipt) |
| IX §2 | ASan, UBSan, TSan | targeted runs of the touched binaries (quickstart §5) |
| X §1, §4, §7 | the versioned C contract; append-only codes; BREAKING declared | no C symbol and no code; C-observable behaviour by ruling R4's two branches (D6, OR-5; contract C-5.1): `version.h` untouched if tasks T146 finds every reached arm equal, else C-ABI 1.20 BREAKING-behaviour declared (tasks T147 to T149) |
| XI §1–4 | coroutines, cancellation, strand | the reset point reuses the in-sequence path's cancellation reset and restore around `run_receipt_reset_unit_`; strand-confined; no new mutex |
| XIII §2 | async logging | no new record |
| XIV §2 | pluggable interfaces | no interface change; `Application::fromAdmin` already covers MsgType 5 |
| XV §9, §15 | no `std::mutex` in coroutines; no application-message drop | none added; a send from `fromAdmin` is refused with `session_invalid_state_for_send`, as B-103-14 already does in the Logout window, not dropped |
| XVII §2, §8 | Gate B; `/speckit-verify` after `/implement` | planned |
| XIX §5 | API pages regenerate | no public API surface change: the installed header `include/fixpp/session/session.hpp` gains private members and private signature changes only (research decision D11), which no API page documents (the tree tracks no Doxygen configuration: `git ls-files` lists none), so nothing regenerates |

No violation: VIII §5 and XV §1 rest on 544 R-6/R-7's justification, as their row states (ruling R18). Complexity
Tracking records the one structural addition.

## Project Structure

### Documentation (this feature)

```text
specs/107-too-low-peer-logout/
├── spec.md
├── plan.md              # this file
├── research.md          # F-1–F-8, the closed enumeration, D1–D11, OR-1–OR-7, supersession, risks
├── data-model.md        # E-1–E-7 (E-1b included)
├── quickstart.md        # censuses, RED runs, mutants, scope
├── contracts/
│   └── too-low-peer-logout-107.md   # C-1–C-9
├── checklists/requirements.md
└── tasks.md             # /speckit-tasks output
```

### Source Code (repository root)

```text
include/fixpp/session/session.hpp      # declaration of the new private sub-arm (proposed name on_inbound_active_too_low_logout_); the private signatures research decision D11 changes (on_inbound_active_too_high_logout_ is handed the frame and its route, acknowledge_peer_logout_ an optional frame)
src/session/session.cpp                # Arm B and the deadline site route E-1's frame to the sub-arm; the sub-arm (data-model E-3)
tests/session/test_107_too_low_peer_logout.cpp   # TooLowPeerLogout107, TooLowPeerLogout107Direct (research decision D8)
tests/session/test_105_logout_wait.cpp # the re-pinned 105 T143b, 105 T143c and 105 T042 cells and their helpers (research decision D8's table)
tests/session/test_104_reset_on_logout.cpp     # the re-pinned LogonSent knob-off mTLS cell and, by ruling R9, the one-delivery claim cell (research decision D8)
tests/session/test_103_too_high_logout_state.cpp # the in-sequence-after-mark fromAdmin count, re-pinned by ruling R9 (U-7)
tests/session/test_105_seams.cpp       # the armed-route seam cells (tasks T072, T090)
tests/session/unparseable_frame_disposition_test.cpp   # the late-parse-failure cells (tasks T025)
tests/session/test_107_support.hpp     # new: the 107 Application and readings (tasks T009)
tests/session/test_105_wait_rig.hpp    # new: 105's WaitCell rig, lifted (tasks T031)
tests/session/test_104_rigs.hpp        # new: 104's rigs, lifted (tasks T031)
tests/capi/recovery_liveness_capi_witness_test.cpp     # ruling R4's C cells (tasks T029)
tests/interop/thorny/recovery/qfj-750-logout-seqnum-mismatch_test.cpp  # its header comment re-read (tasks T057)
tests/alloc_guard/test_107_receipt_alloc_guard.cpp     # new: the operator-new evidence reading (tasks T163a)
tests/alloc_guard/test_107_receipt_windows.cpp         # new: ruling R18's route witness on the 544 run-thread rig (tasks T163c)
tests/alloc_guard/CMakeLists.txt       # their entries
tests/session/CMakeLists.txt           # session_107_tests
spec/behaviors-and-limitations.md      # research decision D7; L-497-1 condition (7), ruling R18 (tasks T157a)
specs/104-sequence-reset-fidelity/spec.md   # its Departures rows amended (tasks T155)
specs/105-transport-liveness/spec.md   # its Departures mirror (tasks T154)
brain/components/session.md            # the 107 section (tasks T159)
include/fix/c_api/version.h            # conditional on tasks T146 (T147)
include/fix/c_api/session.h            # conditional on tasks T146 (T148)
tools/capi_freeze.sha256               # conditional on tasks T146 (T149)
```

**Structure Decision**: one new sub-arm in `Session` beside `on_inbound_active_logout_`, called from four sites: Arm B
(row D5), the deadline site (row D8a, and row D8b by tasks T064), the knob-off arm of
`on_inbound_active_out_of_sequence_` (row E1, tasks T138) and its PossDup arm (row E2-upper, tasks T138). `send_ending_logout_` is unchanged for every other caller.
The sub-arm claims the pending too-high mark at its entry for all four callers, and the claim reads the mark's veto
(ruling R19; data-model E-13's sub-arm row).

## Complexity Tracking

| Addition | Why needed | Simpler alternative rejected because |
|---|---|---|
| A new sub-arm rather than a flag on `send_ending_logout_` | `fromAdmin`, the event and the reset point sit between the leaf and Disconnected (research F-1, D4) | a flag in the shared helper puts receipt state into the helper every ending site calls, and keying it on the reply kind over-reaches (research decision D1) |

## Orchestrator rulings (2026-11-27, under the owner's delegation; the parent repository's `decisions/speckit/107-too-low-peer-logout-owner-rulings.md`)

- **OR-1 → R1, confirmed.** `fromAdmin` after the too-low Logout's write (fixpp's in-sequence order), departing from all
  three engines; recorded in B&L. Research decision D2.
- **OR-2 → R2, confirmed.** A rejecting `fromAdmin` draws the in-sequence path's best-effort Reject, after the Logout; no
  reset; the session still ends. A throw: `app_callback_threw`, no Reject, no reset. Research decision D3.
- **OR-3 and OR-4 → R3, confirmed.** The route is a receipt arm; the gap-deadline and AwaitingResend routes apply the same
  rule. Research decisions D4, D5.
- **OR-5 → R4, confirmed on one condition.** No C-ABI bump; quickstart §1's check of the C-reachable validation-off
  parse-failure edge (U-3) is a mandatory task, and a different later `fixpp_session_close` or `fixpp_session_send` return
  makes the change C-ABI 1.20 BREAKING-behaviour. Research decision D6.
- **OR-6 → R5, overturned: fixed in 107.** A too-high peer Logout (no 43=Y, validation on) at the gap deadline takes the
  receipt route after the deadline's Logout: the event, Disconnected, the reset under the knob; no `fromAdmin` (103 Risk
  R8, B-103-7). Spec FR-008. Research decision D5. *(Superseded by ruling R7: `fromAdmin` once, 103 Risk R8 lifted; FR-008 as
  amended.)*
- **OR-7 → R5, overturned: fixed in 107.** With fixpp's own ending wait armed, E-1's frame (below NextNumIn, no 43=Y,
  validation on) reaches `fromAdmin` on `on_inbound_ending_response_`'s off-NextNumIn branch, between the event and
  Disconnected, with the armed in-sequence route's reject, throw and late-parse endings. Spec FR-009. Research decision D5.
- **SF-1 to SF-4 → R6, applied** to spec.md (SC-001, US1 scenario 2, FR-002, Assumptions).
- **U-4 and U-5 → R7, the class.** 107's scope is "a received peer Logout that ends the session": the reset and
  `fromAdmin` on every route, exceptions only for a FIX-document or correctness reason, each in B&L. 103 Risk R8 is
  lifted. Research: the closed enumeration, D9. Spec FR-006 (narrowed), FR-010, FR-012, FR-013.
- **U-6 → R8.** After fixpp's own Logout a rejecting `fromAdmin` writes no Reject (FIX 4.4 Vol. 2, p. 25, verified
  in the extracted text and cited in research decision D10); the armed in-sequence route changes with the new one. Spec FR-011.
- **P-1 to P-3, I-1, I-2 → R9, confirmed.** U-7 → R9: at receipt. U-9 → R9: no Reject, no reset; a throw,
  `app_callback_threw`. U-10 → R9: outside the class, a B&L limitation. U-11 → R9: included, the session ends. U-12 →
  R9: the literal reading rejected. U-8 → R9: the plan's design (research decision D11). Spec FR-013 to FR-015.

## Unsettled

- **U-1, OR-1's order.** Settled by ruling R1.
- **U-2, OR-6 and OR-7.** Settled by ruling R5 (fixed in 107).
- **U-3, OR-5's C-reachable edge (ruling R4: a mandatory task).** A too-low Logout that fails `fromAdmin`'s parse on a C
  session with inbound validation off now ends by a terminal `close()` after the Logout (research decision D6). R5 makes the same
  edge reachable on the armed route (a new parse there); the check covers both, and since rulings R7 and R9 every route
  research decision D6 lists (the gap deadline, the immediate acknowledgement, the mark's receipt, a Logout of fixpp's
  in flight, LogoutSent and LogonSent). The C reads checked at plan time are
  unchanged; what a later C call returns on that session is quickstart §1's check, and a difference makes 107 a C-ABI 1.20
  BREAKING change for that edge.
- **U-4, received Logouts that still ended the session with no reset.** Settled by ruling R7: each is a row of
  research's closed enumeration (the PossDup Logout at the deadline, D8c and D8d; the Arm-D Logout, D4; a claimed mark,
  D11a to D11d, *(rulings R27, R28, item 15)* once the claiming Logout has its MsgSeqNum) and resets; the armed PossDup Logout below NextNumIn keeps its reset (C5).
- **U-5, the too-high Logout's `fromAdmin`.** Settled by ruling R7: 103 Risk R8 is lifted, on every route (C4, D8b,
  D9, D10, D11). The validation-off armed route gains `fromAdmin` too (C7). Where it runs on the mark route is U-7 (settled by R9: at
  receipt).
- **U-6, the armed route's reject.** Settled by ruling R8: no Reject on either armed route (research decision D10).

**Parity decisions R7 forces** (research decision D9; each the table's choice; **all three confirmed by ruling R9**):
- **P-1:** a Logout whose MsgSeqNum(34) is missing, unparseable or 0 gets neither the reset nor `fromAdmin` on any
  route; the armed route's reset for it is withdrawn (C6), matching the unarmed silent ending (D3), FIX-SL §4.5.3 (a
  missing 34) and FIX 4.4 Vol. 1, p. 14 (a SeqNum "must be positive").
- **P-2:** a PossDup Logout below NextNumIn reaches no `fromAdmin` on any route (C5, D8d), as 021 row 6 gives it none
  unarmed; it resets where the session ends on it.
- **P-3:** a Logout that stage 1 refuses resets and reaches no `fromAdmin` (D4, D8c); fixpp resets where QuickFIX/J does
  not (QuickFIX C++, the drop-in target, resets).

**Interpretations of the rulings** (I-1 and I-2 confirmed by ruling R9; I-3 confirmed by ruling R10):
- **I-1:** R8 names the armed route; research decision D10 applies its reason (fixpp is the logout initiator) to LogoutSent, the
  liveness give-up's Logout in flight and `close(graceful)`'s Logout in flight (enumeration A7, D9, D14, D15).
- **I-2:** arm S's Logout branch runs whatever `reset_on_logout` (A3), so a knob-off mTLS session whose identity is
  refused now draws the gate's event; `ResetOnLogout104.LogonSentLogout_RolOff_MtlsUnauthorised_Unchanged` is re-pinned
  despite its name.
- **P-1's reason** for 34 = 0 is FIX 4.4 Vol. 1's positive SeqNum and fixpp's MsgSeqNum-0 ending; all three engines
  process such a Logout and reset, a departure recorded.
- **I-3 (new with R9; confirmed by ruling R10):** where a vetoed mark's Reject goes. R9 places the mark route's `fromAdmin` at receipt
  (U-7), and the U-7 candidate it chose carried a reject to the acknowledgement. research decision D11 writes R2's best-effort
  Reject (RefSeqNum(45) the mark's S) after the Logout that acknowledges or claims the mark, on every mark route (D10,
  D11a to D11d), and makes no reset. R8 does not apply there: the mark is set only while no Logout of fixpp's is in
  flight and no close or stop has begun, so the peer's Logout always came first and fixpp's Logout is the response.
  Alternative, not taken: the Reject at receipt, as QuickFIX writes it, with only the veto carried, so nothing follows
  a Logout of fixpp's.

**Settled by ruling R9 (2026-11-27):**
- **U-7, where the 103 mark route's `fromAdmin` runs.** At receipt, as QuickFIX does: the session is still Active, so
  R1's reason does not apply. research decision D11: in the mark-setting branch only, after the mark is set (B-103-7 then refuses
  a send from it) and before the bound's spawn and fixpp's ResendRequest; a throw clears the mark and writes nothing;
  the immediate acknowledgement keeps R1's order. Re-pinned: `TooHighLogoutState103.H_LogoutResentInSequence_OneAckFromAdminOnce`
  (renamed, twice) and `ResetOnLogout104.ClaimsAPendingBound_OneResetByTheArm_OneDelivery` (twice). The second cell the
  brief named, `HookedStoreRecord104.ResetAndResetToRecordedApart`, is the HookedStore record's self-test, with no
  Session and no `fromAdmin`, and is unchanged; research decision D8's table had attributed the one-delivery cell to it.
  Consequence: a mark ended by `close(terminal)`, `Engine::stop()` or the transport (D11f) has delivered `fromAdmin` at
  receipt; it stays outside the class, numbers kept.
- **U-8, the take-over's reset mechanism (designed; research decision D11).** The claiming site decides, not
  `claim_peer_logout_none_` (which `close()` calls for both modes and `Engine::stop()` calls too): the acknowledging
  claims (`send_ending_logout_`, `close(graceful)`, the give-up, the bound's refused claim, which hands it to the Logout
  in flight) set one session-strand owed-reset flag unless the mark carries a veto (*(ruling R26)* one field, which records
  a vetoed claim's owed Reject instead; data-model E-13); the consuming ending runs the shared
  reset-point sequence after its own Disconnected. A pump-frame consumer holds the receipt `pending` so `close()` waits
  for it (B-104-2); `close(graceful)` runs its own with no marker, so it never waits on itself. Terminal endings, the
  stop, the transport reinstall and the exception exits clear the flag with no reset. *(Rulings R27, R28; data-model
  E-13.)* The flag is acted on only once the claiming Logout has its MsgSeqNum, a consumer clears one that never
  became actionable, and one keyed to a Logout in flight waits for that Logout's writer. A cell per claim site, with a
  vetoed twin (research decision D8).
- **U-9, LogonSent's `fromAdmin` endings.** A reject writes no Reject and makes no reset, the session never having
  become Active; a throw ends with `app_callback_threw`, no reset; a late parse failure closes, no reset.
- **U-10, a Logout absorbed during the liveness give-up's write (D14 (iii)).** Outside the class: the give-up, not the
  Logout, ends the session. Limitation L-107-1 in B&L (research decision D7), naming a follow-up issue filed with the B&L edit.
- **U-11, an out-of-sequence Logout with sequence validation off and no wait armed (E1).** Included: the session ends,
  per the class (QuickFIX ends it; ignoring a peer's Logout is a correctness defect). research decision D11: the knob-off arm
  hands the frame (no 43=Y) to the receipt sub-arm with a plain reply; the event, `fromAdmin` after the reply, no
  advance, Disconnected, the reset under the knob unless rejected; R2's Reject on a reject. Not C-reachable.
- **U-12, FIX-SL §4.8.7's first sentence.** The literal reading is rejected: a PossDup Logout at or above NextNumIn is
  processed normally, per FIX-TC 2(e) ("If already received then ignore the message, otherwise accept and process the
  message", p. 9; stated for a MsgSeqNum(34) lower than expected, read here for a number not yet received). No change.

**Settled by ruling R10 (2026-11-27)** (raised with ruling R9; each a finding against the closed enumeration,
reported by its recipe, Risk R7):
- **U-13, a pending mark ended by another frame's silent ending.** `end_session_silently_` (a BeginString or CompID
  failure, the MsgSeqNum-0 ending) or the Disconnected of an internal refusal of another frame, while a too-high
  Logout's mark is pending, ends the session with no Logout and no claim (a late parse failure's close is a
  `close(terminal)`, so D11f's); no enumeration row names it
  (`TooHighLogoutState103.J_WrongCompIdWhilePending_CounterZeroWithNoClockMove` drives one). Ruled: D11f's
  disposition (outside the class: nothing acknowledges the Logout; numbers kept; `fromAdmin` already delivered at
  receipt by U-7; any owed flag cleared), disclosed in spec FR-006.
- **U-14, a PossDup Logout above NextNumIn with sequence validation off (E2's upper half).** With validation off, the
  PossDup arm ignores every 43=Y admin frame out of sequence, ahead of the knob-off arm, so this Logout leaves the
  session Active; with validation on the same frame ends the session through the too-high arm (C4, D9, D10). U-11 and
  U-12 read together would end it too. Ruled: routed as E1 (E2-upper, in the class); the half below NextNumIn stays
  ignored (E2-lower; FIX-SL §4.8.7, P-2). The frame is the one stage 1 passed: stage 1 runs before the PossDup arm, so
  the same Logout with OrigSendingTime(122) missing, unparseable or later than SendingTime(52) is research's section
  "T135", settled by ruling R11 (below).

**Settled by ruling R11 (2026-11-28)** (research's section "T135"; tasks T134, T135, T143a):
- **A PossDup Logout above NextNumIn with sequence validation off that stage 1 refuses.** Option (A): stage 1 keeps
  running first. OrigSendingTime(122) missing or unparseable: Reject(373=1), the session stays Active, outside the
  class (row D7 widens to "or, with validation off, above NextNumIn"). 122 later than SendingTime(52): Reject(373=10),
  then the Logout, then row D4's handling, the reset under the knob and no `fromAdmin` (row D4 widens to "or above it
  with sequence validation off"). Reason: FIX-TC 2(g) and FIX 4.4 Vol. 2 (p. 40) require the Reject with no MsgSeqNum
  condition; validation off removes the sequence check, not the header check. QuickFIX/J agrees; QuickFIX C++ and Go
  process the frame, a departure recorded by widening research decision D7's row-D4 Departures row, which also
  discloses that the same bytes above NextNumIn are processed as a Logout with validation on (the too-high arm runs
  before stage 1; rows C4, D9, D10). No code beyond the class's. Cells: two in T134; mutant M43 (T143a).

**FR-006: the cell that pins each route outside the class and each "neither" frame class** (spec FR-006; tasks
traceability, "enumeration rows → tasks"; a cell marked *(proposed)* is written by the task named):

At plan stage a row that points at a task naming its cells counts as FR-006's citation (orchestrator ruling R12,
2026-11-28, in the parent's rulings record). Rows D3 and D14 (iii) point at T017 and T126, rows D11f and U-13 at T107,
and row D12 at T103; each of those tasks writes the cell names back into its row of this table when it runs, the one
bundle edit the implementer may make (R12; tasks "Execution rules").

| Row | Pinned by |
|---|---|
| A1 | `ResetOnLogout104.NotConnectedLogout_NoReset` (T077); parity `AcceptorFirstFrame` (T144): `Parity107.AcceptorFirstFrame_SameReadingOnEveryRoute` (`session_107_tests`) |
| A5, B3 | parity `Unreadable` (T144): `Parity107.Unreadable_SameReadingOnEveryRoute` (`session_107_tests`; A5 by its header-fault variant in LogonSent); B3 also the late-parse cells of T025's file |
| A6 | `LogoutWait105Acceptor.PreActiveTooLowLogon_PeerLogoutEndsWaitNoReset` (T091: the end and the numbers); `Outside107.PreActiveWait_PeerLogout_NoFromAdmin` *(proposed; T091a: fA 0, ev 0)* |
| B1 | parity `IdentityRefused` (T144): `Parity107.IdentityRefused_SameReadingOnEveryRoute` (`session_107_tests`; the CompIDs and the BeginString) |
| B2 | `OneMsgType101.W101_32_NonFixt_5ThenD_Reject14_NotLoggedOut` (`session_101_tests`; T091) |
| B2a | `Outside107.B2a_ValidateRefusedLogoutAtTheGapDeadline_DeadlineEndingNoFromAdminNoReset` (`session_107_tests`; ruling R30 (5)) |
| C2 | `LogoutWait105Direct.PeerLogoutAtNextNumIn_CheckInboundRefuses_NotDelivered` (T091); parity `Unreadable` (T144): `Parity107.Unreadable_SameReadingOnEveryRoute` |
| D2 | `Outside107.PossDupLogoutAtNextNumIn_NoOrigSendingTime_RejectConsumedStaysActive` *(proposed; T091a)* |
| D3 | the MsgSeqNum-0 silent ending's existing cells that T017 lists (T091): `ConnectionClose105.PumpSilentEnding_MsgSeqNumZero_PeerSeesEofAtOnce` (`session_105_tests`, both roles; a Heartbeat at 34=0) and `ValidationCompatToggles.Seq_KnobOff_SeqZeroStillFatal` (`session_validation_compat_toggles`; an order at 34=0, sequence validation off). Neither feeds a Logout (T017); a Logout at 34=0, missing and unparseable: parity `MsgSeqNumInvalid` (T144), `Parity107.MsgSeqNumInvalid_SameReadingOnEveryRoute` (`session_107_tests`) |
| D6 | `Outside107.PossDupLogoutBelow_ValidOrigSendingTime_IgnoredStaysActive` *(proposed; T091a)* |
| D7 | validation on: `Outside107.PossDupLogoutBelow_NoOrigSendingTime_RejectStaysActive` *(proposed; T091a)*; validation off, above NextNumIn (R11): `ValidationOff107.PossDupLogoutAbove_NoOrigSendingTime_RejectStaysActive` (T134); validation on, above NextNumIn with a resend outstanding: `Outside107.PossDupLogoutAbove_ResendOutstanding_NoOrigSendingTime_RejectStaysActive` *(proposed; T091a)* |
| D11f, U-13 | T107's cells and controls (`TooHighLogout107.TerminalCloseWhilePending_NoOwedResetLater`, `TooHighLogout107.SilentEndingWhilePending_NoOwedResetLater`; T107a's terminal pair `TooHighLogout107.TerminalCloseWhilePending_Unvetoed_NothingWritten_ThenInSequenceLogoutResets`, `TooHighLogout107.TerminalCloseWhilePending_Vetoed_NothingWritten_ThenInSequenceLogoutResets`; controls `ResetOnLogout104.TooHighLogout_ClaimedByClose_NoReset`, `TooHighLogoutEngine103.G_PeerEofWhilePending_NoLogout`, `TooHighLogoutState103.J_WrongCompIdWhilePending_CounterZeroWithNoClockMove`); T107a's `Engine::stop()` pair `TooHighLogout107.EngineStopWhilePending_Unvetoed_NothingWritten`, `TooHighLogout107.EngineStopWhilePending_Vetoed_NothingWritten` and its silent-ending pair with an in-place reconnect `TooHighLogout107.SilentEndingWhilePending_Unvetoed_ReconnectInPlace_InSequenceLogoutResets`, `TooHighLogout107.SilentEndingWhilePending_Vetoed_ReconnectInPlace_InSequenceLogoutResets` (ruling R20) |
| D12 | T103 (`TooHighLogout107.SecondWhilePending_NoSecondFromAdmin`); at the gap deadline the frame is row D8b's with no `fromAdmin` (ruling R19), pinned by T106a |
| D13 | `TooHighLogout107.LogoutWhileTheBoundAcks_Drained_NoSecondFromAdmin` *(proposed; T108a)* |
| D14 (iii) | the liveness give-up's Logout held in its write (ruling R38 (1)): `GiveUp107.TooLowLogout_Absorbed_NoFromAdmin_NoReset` (`session_107_tests`, both roles); the 105 W-8 absorb cells on the R-2 wait (T126), `session_105_tests`, each `/initiator` and `/acceptor`: `BothRoles/LogoutWait105.Absorbed_TooLow_ThenAppMessageAndPeerLogout`, `BothRoles/LogoutWait105.Absorbed_SecondSendingTimeReject_ThenAppMessageAndPeerLogout`, `BothRoles/LogoutWait105.Absorbed_OrigSendingTimeReject_ThenAppMessageAndPeerLogout`, `BothRoles/LogoutWait105.Absorbed_TestReqIdMismatchInSequence_ThenAppMessageAndPeerLogout`, `BothRoles/LogoutWait105.Absorbed_TestReqIdMismatchKnobOffOutOfSequence_ThenAppMessageAndPeerLogout`, `BothRoles/LogoutWait105.Absorbed_TestReqIdMismatchTooHighAnswerPending_ThenAppMessageAndPeerLogout`, `BothRoles/LogoutWait105.Absorbed_CompIdMismatch_ThenAppMessageAndPeerLogout`, `BothRoles/LogoutWait105.Absorbed_MsgSeqNumZero_ThenAppMessageAndPeerLogout`, `BothRoles/LogoutWait105.TooLowRoute_PeerFramesBelowNextNumIn_Absorbed` (re-derive: `session_105_tests --gtest_list_tests --gtest_filter='*Absorb*'`, less `LogoutWait105Direct.EndingBound_*`) |
| E2-lower | `ValidationOff107.PossDupLogoutBelow_Ignored_StaysActive` (T133) |

## Spec findings (applied to spec.md by ruling R6)

- **SF-1.** SC-001's routes: Engine initiator, Engine acceptor, direct Session and TOML; the C ABI is SC-003's (research F-7).
- **SF-2.** US1 scenario 2: with the knob off the frame now also reaches `fromAdmin` and emits the event; "today's
  behaviour" holds for the stored numbers only.
- **SF-3.** FR-002: the event fires with or without the knob (B-104-1); only the reset is under the knob.
- **SF-4.** Assumptions: no C-ABI bump, subject to R4.

## Deferred to tasks.md

- The census of quickstart §1, each hit dispositioned (re-pinned, unchanged control, or not this route).
- ~~The knob-off arm's control cell, if the census finds none.~~ *(Withdrawn by ruling R9, U-11: E1's cells are class
  cells, research decision D8.)*
- `DirectRig`'s knob setting, which decides whether the direct 105 T143b cell gains a reset assertion.
- Quickstart §1's C-reachable edge check (ruling R4), on the unarmed and the armed route, recorded with its outcome; a
  difference reopens D6 and makes the change C-ABI 1.20 BREAKING-behaviour.
- The re-pins of research decision D8's table (the 105 T143b, 105 T143c and 105 T042 cells and their helpers), each RED on the base first.
- The class re-pins and new cells of research decision D8 ("Re-pins the class brings", "New cells for the class"), and the parity
  cells of SC-002, one per frame class of D9.
- The enumeration's recipe (research, "The closed enumeration") re-run on the tasks base: a MsgType-5 test, a mark claim
  or an ending write that no row covers is reported as a missed row.
- U-8's mechanism (research decision D11), a cell per claim site with its vetoed twin; U-7's receipt cells (research decision D8, ruling R9).
- The size-pin census of quickstart §1 for the `Session` layout change (ruling R9).
- ~~U-13 and U-14, once ruled.~~ *(Closed: ruled by R10. Their cells and mutants are in tasks.md: U-13 at T023,
  T107 and T124; U-14 at T133, T134, T142 and T143. The stage-1-refused frame is placed by ruling R11: T134's two
  cells, M43 at T143a; T135's re-read confirms it.)*

## Gate A

- Round 1 applied 2026-11-28: Codex P1=4 P2=4 P3=1; Opus post-judging P1=1 P2=8 P3=5; rewrite addresses root causes 1–5 and rulings R16, R17. Reviews: research/reviews/codex_107-too-low-peer-logout_gate_a_review.md, research/reviews/opus_107-too-low-peer-logout_gate_a_adversarial_review.md.
- Round 2 applied 2026-11-28: Codex P1=1 P2=1 P3=1; Opus post-judging P1=0 P2=2 P3=5; rewrite addresses root causes 1–2 and rulings R18, R19. Reviews: research/reviews/codex_107-too-low-peer-logout_gate_a_2_review.md, research/reviews/opus_107-too-low-peer-logout_gate_a_2_adversarial_review.md.
- Round 3 (loop instance 1) closed 2026-11-28 at the rewrite cap: Codex P1=1 P2=0 P3=0; Opus post-judging P1=0 P2=1 P3=3. R20 settles Codex F-1; R21 takes the targeted re-run. The R20 pass is applied in `56519ea5` ("107: R20 pass (Gate A loop instance 1 residue)") and `2c871b8d` ("107: R20 pass follow-up (stale-veto pair on the in-place reconnect)"); `/speckit-analyze` re-run 4 followed, and its findings are applied in "107: analyze re-run 4 findings applied". Next, a fresh Gate A loop instance, whose round 1 is a targeted Codex and Opus confirmation (R21). Reviews: research/reviews/codex_107-too-low-peer-logout_gate_a_3_review.md, research/reviews/opus_107-too-low-peer-logout_gate_a_3_adversarial_review.md.
- Loop instance 2, round 1 applied 2026-11-28: Codex P1=0 P2=0 P3=2; Opus post-judging P1=0 P2=2 P3=4; rewrite addresses root causes 1–2 and ruling R23. Reviews: research/reviews/codex_107-too-low-peer-logout_gate_a_i2_1_review.md, research/reviews/opus_107-too-low-peer-logout_gate_a_i2_1_adversarial_review.md.
- Loop instance 2, round 2 applied 2026-11-28: Codex P1=0 P2=0 P3=0; Opus post-judging P1=0 P2=1 P3=2; rewrite applies R25 (root causes 1–2). Reviews: research/reviews/codex_107-too-low-peer-logout_gate_a_i2_2_review.md, research/reviews/opus_107-too-low-peer-logout_gate_a_i2_2_adversarial_review.md.
- Loop instance 2 closed 2026-11-28 at its rewrite cap: round 3 Codex P1=0 P2=0 P3=0; Opus post-judging P1=0 P2=1 P3=1; R26 takes a hand-edit and one targeted confirmation (loop instance 3). Reviews: research/reviews/codex_107-too-low-peer-logout_gate_a_i2_3_review.md, research/reviews/opus_107-too-low-peer-logout_gate_a_i2_3_adversarial_review.md.
- R27 re-keying applied 2026-11-28 before loop instance 3 (targeted confirmation).
- Loop instance 3, round 1 2026-11-28: Codex P1=1 (spec.md lacked R27/R28; fixed in 6a55b45e, b9b58cc1); Opus post-judging P1=0 P2=0 P3=6 — CONVERGED. P3 pass applied in "107: Gate A converged (instance 3); P3 pass". Reviews: research/reviews/codex_107-too-low-peer-logout_gate_a_i3_1_review.md, research/reviews/opus_107-too-low-peer-logout_gate_a_i3_1_adversarial_review.md.

### Round 1 — disagreements

The Opus adversarial review judged each Codex finding; where it disagreed, the rewrite applied the Opus fix and not
Codex's. Findings Opus confirmed (F-3, F-5's premise, F-6) and its own (N-1 to N-5) carry no disagreement and are not
listed.
- **F-1 (Codex P1, judged P2; root cause 1).** Not rewritten clause by clause: the contract's header defines E-1's
  frame, C-1 to C-3.5 are correct for row D5, and C-3.6 and C-9 already give every other route's values. Applied: one
  scoping sentence at the head of C-1.
- **F-2 (Codex P1; no P1 stands, a residual P2 applied).** No absolute-zero criterion and no constitutional deviation:
  Article VIII §5 ends at `fromApp`, which no delivery of the class reaches, and Article XV §1 binds the path per
  message, while the class's ending runs at most once per connection, as the 103, 104 and 105 plans read their
  endings. Codex's premise (the routes call `parse_and_dispatch_`, so they are hot) would make 104's shipped
  in-sequence Logout, row D1, non-compliant too. Applied: the Constitution Check row in 104's "PASS by reading" form,
  "nothing new allocates" deleted, the W-A and W-B Release windows named as the per-message witness (tasks T163b), and
  T163a kept as evidence with its blind spot.
- **F-4 (Codex P1, judged P2; root cause 1).** The R4 branches already live where an implementer acts (T146, the
  conditional T147 to T149, T156's surfaces line). Applied: contract C-5.1 as R4's two branches citing T146, with
  "C-2.1 does not reach it; C-3's parse does"; data-model E-6 and this plan's X row follow.
- **F-5 (confirmed P2; Codex's fix shape not taken).** No new seam: a rig already drives LogonReceived
  (`ResetOnLogout104.LogonReceivedLogoutWhileClosing_ResetOnceByTheArm`), so the row stays a changing row with a cell.
  Codex's oracle (T036's KnobOn, the Active one) is wrong there: `inbound_logout_leaf_` writes nothing outside Active
  and `onLogout` fires only on an edge out of Active. Applied: T040's cell unconditional, one oracle per window, mutant
  M46 (tasks T054a), row F1 in contract C-3.6.
- **F-7 (Codex P2, judged P3).** The resend-outstanding Arm D cell runs through the Arm D both M24 arms mutate. Applied:
  the cell named in T100, in quickstart §4's M24 row and in the enumeration traceability.
- **F-8 (Codex P2, judged P3; root cause 3).** Codex's mutant ("drop receipt-time delivery for the D11f/U-13 setup") is
  not written: at receipt the code cannot know that a terminal close or a silent ending will follow, so the delivery is
  route-independent and is already pinned RED-first by `TooHighLogout107.Mark_FromAdminAtReceipt_BeforeResendRequest`
  under M29 and M30. Applied: T107's two cells state fA 1, which catches a second delivery at the end.
- **F-9 (Codex P3; Codex's correction rejected).** The bundle's pages stand: Codex read
  `FIX Session Protocol v4.4 Financial Exchange Specification.pdf`, "Version 4.4 Draft #2, March 25, 2003", where the
  passages are on pp. 23 and 38. The bundle cites `fix-44_VOL-2_w_Errata_20030618.pdf`, where they are on pp. 25 and
  40 (re-derived with `pdftotext -layout`, pages counted by form feeds, matching the printed footers). Applied only the
  residual: research.md "The documents" names the 20030618 Errata edition, its file and the draft.

Not applied in the bundle, being outside it: N-5 (the evidence file's stale T001b item) and the evidence file's "Open
for Gate A" line about F-7. Both are the orchestrator's edits to
`decisions/speckit/107-too-low-peer-logout-evidence.md`. The rewrite re-runs T002 (tasks T004).

### Round 2 — disagreements

The Opus adversarial review judged each Codex finding; where it disagreed, the rewrite applied the Opus fix or the
ruling that settled the point. F-3 (confirmed) and Opus's own N-1 to N-4 carry no disagreement and are not listed.
- **F-1 (Codex P1; no P1 stands, a residual P2 applied per ruling R18).** Codex's redesign (fold the receipt logic into
  an existing frame, obtain HALO, or use session-owned storage, so the route adds no heap-backed frame) is not taken:
  R18 rules the posture 544's R-6/R-7, and inlining would copy the sub-arm's steps into four call sites or grow
  `on_inbound_active_out_of_sequence_`'s frame, which runs per message for the PossDup redelivery (544 §2.2). Codex's
  replacement of T163b is not taken either: T163b stays as the per-message regression guard, and T163c is added as the
  route witness. Codex's cold observations are recorded, not asserted (a cold first ending allocates by construction).
- **F-1, Opus's reading table.** Its zero/zero row ("register both as zero-asserting gates") is not applied as
  written: R18's `L-497-1` condition (7) claims no zero whatever the reading, so a zero/zero reading is recorded in the
  evidence file, and registering zero-asserting gates for it is left to an orchestrator ruling (tasks T163c). T163c also
  reads the case the table leaves out: an attributed entry in D5 or D11a that D1 lacks goes to the orchestrator.
- **F-2 (Codex P2, judged P3).** Codex's amendment of M46 (add ev 0 to its reading) is not taken: under M46 the frame
  keeps `send_ending_logout_`, which emits no event, so ev 0 holds with and without the mutant and kills nothing.
  Applied: T043's steps 2 and 3 in Active only, and M48 (tasks T054b), RED on T040's row-F1 cell (ev 1).
- **F-1's witness window (Opus: a test hook placed after the reset unit).** T163c closes the window at the peer
  reader's EOF completion instead: it needs no production seam, it follows the reset unit (data-model E-3 step 8,
  INV-107-5, no concurrent `close()` in its cells), and the D1 control shares the connection's close that the window
  then also covers. If the EOF completion does not run on the rig's thread or can precede the unit's return, T163c
  stops and a non-allocating seam after `run_receipt_reset_unit_` goes to the orchestrator as a production change.
