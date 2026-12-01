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

- [ ] No [NEEDS CLARIFICATION] markers remain — two remain: FR-002 (which datatypes get a syntax check) and FR-005 (what a Reject carries on a BeginString whose dictionary does not define a field or value fixpp writes: 99 on FIX.4.2/4.3, 13/14 on FIX.4.2, 371–373 on FIX.4.0/4.1; FR-009 makes it peer-visible between two validating fixpp sessions)
- [x] Requirements are testable and unambiguous — except the two marked points
- [x] Success criteria are measurable
- [x] Success criteria are technology-agnostic (no implementation details) — SC-005 and SC-009 give re-derivation recipes, which name code
- [x] All acceptance scenarios are defined
- [x] Edge cases are identified
- [x] Scope is clearly bounded — the class table, S-R7, Out of scope F-1 to F-6
- [x] Dependencies and assumptions identified — W2/B106 order, C ABI and Python, Appendix A, #745's blast radius, informed defaults D-1 to D-6

## Feature Readiness

- [x] All functional requirements have clear acceptance criteria — FR-002 and FR-005 pending their markers
- [x] User scenarios cover primary flows
- [ ] Feature meets measurable outcomes defined in Success Criteria — SC-002's 14f scope and SC-010 depend on the two markers
- [x] No implementation details leak into specification (FRs/SCs) — beyond the ruling-named mechanisms above

## Notes

- Every "today" cell of the class table is read, not run, at `43b56978`; the plan's RED cells are the measurement.
- The owner rulings and S-R1 to S-R9 are encoded, not reopened; D-1 to D-6 are this spec's informed defaults under the owner rule, flagged for review at merge.
- Run `/speckit-clarify` on the two markers (Appendix A applies, so `/clarify` is mandatory anyway).
