# Specification Quality Checklist: Inbound refusal reasons (108, lane S3)

**Purpose**: Validate specification completeness and quality before proceeding to planning
**Created**: 2026-12-01
**Feature**: [spec.md](../spec.md)

## Content Quality

- [x] No implementation details (languages, frameworks, APIs) — see Notes: the Context section and the class table name session functions as re-derive evidence (repo convention, as in 105–107); FR-005, FR-006 and FR-020 name a mechanism only where a ruling or issue names it (S-R1's map, S-R2's by-construction rule, #745's `Session::open()`)
- [x] Focused on user value and business needs
- [x] Written for non-technical stakeholders (to the extent a FIX session-layer feature allows)
- [x] All mandatory sections completed

## Requirement Completeness

- [x] No [NEEDS CLARIFICATION] markers remain — FR-002 and FR-005 resolved by S-R11 and S-R10 (spec Clarifications, the spec-phase rulings session)
- [x] Requirements are testable and unambiguous
- [x] Success criteria are measurable
- [x] Success criteria are technology-agnostic (no implementation details) — SC-005 and SC-009 give re-derivation recipes, which name code
- [x] All acceptance scenarios are defined
- [x] Edge cases are identified
- [x] Scope is clearly bounded — the class table (rows 1a, 1b, 13a, 13b, 24a/24b added at Gate A round 1; 6a and 13c at round 3), S-R7, Out of scope F-1 to F-8, and the contract's precedence grid (C-9a, Gate A round 2, regenerated at round 3 from the data model's branch-level E-1)
- [x] Dependencies and assumptions identified — W2/B106 order, C ABI and Python, Appendix A, #745's blast radius, the informed defaults under Assumptions (D-1 and D-2 accepted by S-R13 and S-R12)

## Feature Readiness

- [x] All functional requirements have clear acceptance criteria
- [x] User scenarios cover primary flows
- [x] Feature meets measurable outcomes defined in Success Criteria — SC-002's 14f scope follows S-R11, SC-010's BeginStrings follow S-R10
- [x] No implementation details leak into specification (FRs/SCs) — beyond the ruling-named mechanisms above

## Notes

- Every "today" cell of the class table is read, not run, at `43b56978`; the plan's RED cells are the measurement.
- The owner rulings and S-R1 to S-R37 are encoded, not reopened (S-R36: `/tasks`'s proposed cells and M-15's second arm; S-R37: the `/speckit-analyze` remediation); the remaining informed defaults under Assumptions are flagged for review at merge; D-19 to D-21 were ruled as S-R29 to S-R32 (S-R31 refining S-R26 against the proposed literal reading).
- `/speckit-clarify` applied S-R10 to S-R13 (2026-12-01); the plan followed (`plan.md`, research, data model, contract, quickstart).
- Gate A round 1 (2026-12-01) applied S-R17 to S-R19 and added defaults D-14 to D-18, ruled as S-R20 to S-R25 (accepted as recommended).
- Gate A round 2 (2026-12-01) applied S-R26 to S-R28, regenerated the contract's precedence grid (C-9a) by recipe, and added defaults D-19 to D-21 (ruled as S-R29 to S-R32; S-R31 applied before round 3 as a ruling application); see the plan's "## Gate A".
- Gate A round 3 (2026-12-01) exhausted the rewrite cap (P1=0); the owner chose a hand edit and one targeted round. The scoped edit applied S-R33 (FR-026, row 6a, default D-22, ruled as S-R34), re-derived E-1 from every sub-arm branch and regenerated C-9a from it, added row 13c and follow-up F-8, and applied round 3's P3 hygiene; see the plan's "## Gate A". The targeted Gate A round was then run as round 4 (line below); round 5 verifies its application.
- Gate A round 4 (2026-12-01; the owner-approved targeted round, loop instance 2) split E-1's leaves and C-9a's rows one per outcome, added the pairs that split found (E5m, E6a, E9m, E9n, K1m, K1n, K2n, KS, KG, E12m, RKn, W3; instances in E5a, E6, E8b, E9a, K1, E12, R3, S2, W1, W2), stated step 3a's precedence over FR-026, and recorded S-R34's cost in B&L; see the plan's "## Gate A".
- Gate A round 5 (2026-12-01; loop instance 2, its last rewrite) rewrote C-9a's dimension (b) per window, read from the writers of the Logout owner (a wait armed from Active, the liveness give-up's Logout write, `close()`'s phase-1 Logout). It regenerated the W pairs from that recipe (W1 to W14, rows of `Refusal108.Precedence_OwnLogoutOnWire` with a mutant per branch), relabelled `Refusal108CloseLogoutInFlight.Identity_CloseLogoutInFlight_Absorbed` RED-first, added default D-23 (ruled as S-R35) and fixed the checklist's chronology; see the plan's "## Gate A".
