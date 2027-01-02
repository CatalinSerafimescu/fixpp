<!-- SPECKIT START -->

**START HERE:** the routing index is [`brain/index.md`](./brain/index.md) — it maps a question to the surface that answers it, and states the boundary against the graph index (structure) in one table. `brain/components/<component>.md` lists EVERY document describing a component, including superseded ones flagged in place.

**This file is a THIN POINTER — do not paste per-feature history here.** The authoritative records:
- **Merged-feature changelog (newest first) and the non-feature merge log:** [`CLAUDE-history.md`](./CLAUDE-history.md).
- **Per-feature status + evidence:** `spec/feature-catalogue.md` + `spec/coverage-index.md`.
- **Per-feature Gate A/B convergence + sign-off:** parent `research/G19-fix-fpml-iso20022/phases/phase-4/<module>/<feature>.md` (+ `phases/phase-4.md` dashboard, `phases/phase-4/cross-module-decisions.md`).
- **Behaviours & limitations (operator-facing):** `spec/behaviors-and-limitations.md` (B-* / L-* rows).
- **Cross-session state + lessons:** project memory `project_*` / `feedback_*` (index `MEMORY.md`; older close-outs `MEMORY-archive.md`).

**Last merged FEATURE: `109-active-refusal-endings`** (PR #789, squash `2a8efd56`, 2027-01-02) — lane S3c; closes fixpp#752, #753, #754 and #781. In an established session a missing or zero MsgSeqNum(34) draws a Logout with Text and the bounded wait; an unreadable one draws Reject 373=4 or 6, and the session stays up (B-109-1). The new switch `advance_on_unreadable_seqnum`, default `true`, then moves NextNumIn by one where the message can be the expected one (B-109-2). A second Logon draws a Logout and never reaches the application (B-109-3). A Heartbeat with an unknown TestReqID ends nothing, and a bad frame during fixpp's own Logout does not cut the close short (B-109-4). C-ABI **1.23**, BREAKING, one function added (B-109-5); C++ layout changes. Gate B closed at its round cap with two waivers by the owner. Full entry: [`CLAUDE-history.md`](./CLAUDE-history.md); records `decisions/speckit/109-active-refusal-endings-*` in the parent repo.

**Last non-feature merge: lane W3, PR 1** (PR #788, squash `bc0fe47a`, 2027-01-01, issue mode) — B86 + B99; closes fixpp#650, #676, #677, #751 and #763. A dictionary load refuses a component cycle, an expansion past a fixed number of steps or depth, and names, code texts or codes past a 32-bit offset (B-650-1). A nested group that holds an enclosing group's delimiter as any direct member is refused at load (B-763-1). Shipped dictionaries load as before. C-ABI **1.22**, BREAKING, behaviour only. Entry: [`CLAUDE-history.md`](./CLAUDE-history.md), Non-feature merges; records `decisions/speckit/pr788-650-676-677-751-763-loader-guards-gateb.md` and its siblings in the parent repo.

**Earlier features:** [`CLAUDE-history.md`](./CLAUDE-history.md), newest first. Shipped behaviour: `spec/behaviors-and-limitations.md`.

**Decision records:** in the main checkout and `fixpp-parallel`, `.specify/decisions/` is a symlink that resolves to the parent repo's tracked `research/G19-fix-fpml-iso20022/decisions/speckit/`. A newly created worktree gets a plain gitignored directory instead: re-create the symlink there, or its records stay on that machine. The symlink needs its own `.gitignore` entry, because git treats a symlink as a file and `decisions/` matches directories only.

**Open issues:** derive with `gh issue list --state open`. Placement: the parent repo's `research/G19-fix-fpml-iso20022/phases/phase-4/issue-batches.md`.

C-ABI version: `include/fix/c_api/version.h` (`FIXPP_C_ABI_VERSION_MAJOR/MINOR`). Pre-release breaking changes bump MINOR; the version resets to `1.0.0` at the first public release (constitution §X.7). Per-tier delivery status: `spec/feature-catalogue.md`.


**CI procedure (per [[project_ci_run_tier_labels]]):** branch protection REQUIRES `tier{1,2,3}-required` + `Gate A`/`Gate B` labels; all three tiers run on `pull_request`, gated on `(gate-a-done ∧ gate-b-done)`. Turn a PR green by satisfying both gates via `/gate-a` + `/gate-b` — the gate-label event co-fires all three matrices in pull_request context. Known exception: stale duplicate `tierN-required` check-runs (`[FAILURE,…,SUCCESS]`) can wedge the merge box at latest-green → merge `--admin` (PRs #177, #182; `required_approving_review_count` is 0). `push:main` re-runs all three post-merge (badge + gate).
- Apply gate labels in one API call. Each label call fires its own `pull_request` wave, concurrency cancels the others, and `tier*-required` can be left on a cancelled run that reads as BLOCKED.
- GitHub links a PR as closing an issue whenever a closing keyword precedes it, even inside a negation ("does NOT close #N"), in the PR body or in a commit message. Check `closingIssuesReferences` before merging.

**Live deferred work:** session-recovery catalogue row 400 (010 F4 ResendRequest/SequenceReset Reject→Process — largely shipped via 013 + S-023; residual = v1.0 traceability confirm) · live-interop golden-capture + C-103 chunked-resend → G4 ([[project_release_interop_quickfix_fix8]]).
<!-- SPECKIT END -->
