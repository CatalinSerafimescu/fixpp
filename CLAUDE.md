<!-- SPECKIT START -->

**START HERE:** the routing index is [`brain/index.md`](./brain/index.md) — it maps a question to the surface that answers it, and states the boundary against the graph index (structure) in one table. `brain/components/<component>.md` lists EVERY document describing a component, including superseded ones flagged in place.

**This file is a THIN POINTER — do not paste per-feature history here.** The authoritative records:
- **Merged-feature changelog (newest first) and the non-feature merge log:** [`CLAUDE-history.md`](./CLAUDE-history.md).
- **Per-feature status + evidence:** `spec/feature-catalogue.md` + `spec/coverage-index.md`.
- **Per-feature Gate A/B convergence + sign-off:** parent `research/G19-fix-fpml-iso20022/phases/phase-4/<module>/<feature>.md` (+ `phases/phase-4.md` dashboard, `phases/phase-4/cross-module-decisions.md`).
- **Behaviours & limitations (operator-facing):** `spec/behaviors-and-limitations.md` (B-* / L-* rows).
- **Cross-session state + lessons:** project memory `project_*` / `feedback_*` (index `MEMORY.md`; older close-outs `MEMORY-archive.md`).

**Last merged FEATURE: `108-inbound-refusal-reasons`** (PR #776, squash `cbbcfd42`, 2026-12-04) — B65 + B106, with #745; closes fixpp#612, #684, #694, #727, #734, #738 and #745. Every Reject names the reason FIX gives (373=4, 6, 5, 11, or 99 where nothing more specific applies), and a session without a validator Rejects an empty value (B-108-1). A wrong BeginString or CompID draws a Logout naming the value (a wrong CompID first draws Reject 9); an absent 49 or 56 draws Reject 1 and the session stays up. The peer's Reject reaches `fromAdmin` once and is logged (B-108-2). SessionStatus(1409)=9 on a too-low Logout is opt-in, FIXT.1.1 only (B-108-3). `Session::open()` refuses a null clock. C-ABI **1.21**, BREAKING, behaviour only (B-108-4); C++ layout and two public C++ values change. Full entry: [`CLAUDE-history.md`](./CLAUDE-history.md); records `decisions/speckit/108-inbound-refusal-reasons-*` in the parent repo.

**Last non-feature merge: lane W2** (PR #768, squash `7c65aa29`, 2026-12-03, issue mode) — B96; closes fixpp#665, #666, #667, #668, #685, #686 and #736. Group membership is per occurrence (B-665-1). A custom dictionary that defines one count tag differently at one key, or whose nested group's delimiter equals an enclosing group's, is refused at load (B-665-2, B-686-1). The validator decides group-ness as the read does (B-666-1), and a nested read runs under the root's caps (B-667-1). C-ABI **1.20**, BREAKING, behaviour only; a C++ consumer of `table_view.hpp` rebuilds (B-665-3). Entry: [`CLAUDE-history.md`](./CLAUDE-history.md), Non-feature merges; records `decisions/speckit/pr768-665-666-667-668-685-686-736-group-context-gateb.md` and its siblings in the parent repo.

**Earlier features:** [`CLAUDE-history.md`](./CLAUDE-history.md), newest first. Shipped behaviour: `spec/behaviors-and-limitations.md`.

**Decision records:** in the main checkout and `fixpp-parallel`, `.specify/decisions/` is a symlink that resolves to the parent repo's tracked `research/G19-fix-fpml-iso20022/decisions/speckit/`. A newly created worktree gets a plain gitignored directory instead: re-create the symlink there, or its records stay on that machine. The symlink needs its own `.gitignore` entry, because git treats a symlink as a file and `decisions/` matches directories only.

**Open issues:** derive with `gh issue list --state open`. Placement: the parent repo's `research/G19-fix-fpml-iso20022/phases/phase-4/issue-batches.md`.

C-ABI version: `include/fix/c_api/version.h` (`FIXPP_C_ABI_VERSION_MAJOR/MINOR`). Pre-release breaking changes bump MINOR; the version resets to `1.0.0` at the first public release (constitution §X.7). Per-tier delivery status: `spec/feature-catalogue.md`.


**CI procedure (per [[project_ci_run_tier_labels]]):** branch protection REQUIRES `tier{1,2,3}-required` + `Gate A`/`Gate B` labels; all three tiers run on `pull_request`, gated on `(gate-a-done ∧ gate-b-done)`. Turn a PR green by satisfying both gates via `/gate-a` + `/gate-b` — the gate-label event co-fires all three matrices in pull_request context. Known exception: stale duplicate `tierN-required` check-runs (`[FAILURE,…,SUCCESS]`) can wedge the merge box at latest-green → merge `--admin` (PRs #177, #182; `required_approving_review_count` is 0). `push:main` re-runs all three post-merge (badge + gate).
- Apply gate labels in one API call. Each label call fires its own `pull_request` wave, concurrency cancels the others, and `tier*-required` can be left on a cancelled run that reads as BLOCKED.
- GitHub links a PR as closing an issue whenever a closing keyword precedes it, even inside a negation ("does NOT close #N"), in the PR body or in a commit message. Check `closingIssuesReferences` before merging.

**Live deferred work:** session-recovery catalogue row 400 (010 F4 ResendRequest/SequenceReset Reject→Process — largely shipped via 013 + S-023; residual = v1.0 traceability confirm) · live-interop golden-capture + C-103 chunked-resend → G4 ([[project_release_interop_quickfix_fix8]]).
<!-- SPECKIT END -->
