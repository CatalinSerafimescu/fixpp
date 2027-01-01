# fixpp#665, #666, #667, #668, #685, #686, #736 — group context after 100: one definition per key, the validator's bare fallback, nested caps and cache keys, the first-seen survivor, the delimiter guard, and the shared empty view (lane W2 = B96)

> **Status: Gate A converged (round 7, 2026-12-01: P1=0, P2=0, P3=1, applied); implemented (P0 to P7, P9 to P15);
> PR #768, Gate B rounds 1 and 2 applied (R-W2-57, R-W2-59), round 3 converged (R-W2-61).** P8, the merge of `origin/main`, is done before the PR if `origin/main` has moved. Rounds 6 and 7 are the scoped Codex reviews of v0.7 and of v0.8; "## Gate A" records both. The paragraphs
> below are each version's own status, kept as it was written.
> **v0.8 — scoped review fixes (R-W2-22..24).** v0.8 (2026-12-01) applies the
> scoped Codex review of the v0.7 delta (parent
> `research/reviews/codex_665_666_667_668_685_686_736_6_group_context_review.md`, P1=3) under R-W2-22, R-W2-23 and
> R-W2-24; "### v0.8 delta" below lists every section v0.8 changes, so the scoped re-review can read the delta alone.
> **v0.7 — /analyze fixes (R-W2-20) + R-W2-21 delta.** v0.7 (2026-12-01)
> applies the issue-mode `/analyze` on v0.6 (parent
> `research/reviews/analyze_665_666_667_668_685_686_736_group_context.md`) under R-W2-20 and R-W2-21; "### v0.7 delta"
> below lists every section v0.7 changes, so the scoped review R-W2-21 asks for can read the delta alone.
> **v0.6 — Gate A CONVERGED (loop 2 round 2, 2026-12-01: Codex P1=0 P2=0 P3=0; Opus post-judging P1=0 P2=0 P3=7, P3s applied). Loop 1 exhausted at round 3 (owner chose hand-edit + one targeted round). Owner-delegated sign-off (2026-12-01, parent decisions/speckit/pr-w2-665-736-group-context-owner-rulings.md).** Issue-mode design note. Branch
> `wire-665-736-group-context`, cut from `origin/main` at `43b56978`. Nothing was implemented at v0.6.
> Loop 2 round 2 (Gate A round 5) applied 2026-12-01: Codex P1=0 P2=0 P3=0; Opus post-judging P1=0 P2=0 P3=7;
> v0.6 applies the seven P3s (N-1..N-7: step 2b's over-reach witness and the cell for its place, the enveloped
> instantiation timed and `kEnvelope` kept off `consume_group`, step 2b's reach recipe and `B-666-1`'s read split, one
> step-1b body, item 9.1's member-order precondition, the C-ABI writer's recipe) and folds R-W2-17..19 into §13.1 as
> ruled. Reviews: parent
> `research/reviews/codex_665_666_667_668_685_686_736_5_group_context_review.md` and
> `research/reviews/opus_665_666_667_668_685_686_736_5_group_context_triage.md`. "## Gate A", round 5, holds the record.
> v0.5 (Gate A round 4, the owner-approved targeted round). Round 4 applied 2026-12-01: Codex P1=0 P2=1 P3=1; Opus post-judging P1=0 P2=1 P3=2; rewrite addresses root
> causes 1 (on a FIXT route, the group walk's answer for a tag Step 1 admits through the session dictionary: R-W2-16
> option (b) applied as D-666-2's step 2b, the base verdict at every level of that group, with a pinned witness, §5.4,
> §5.5 item 10, plus §0 C15, recipe 6's envelope line and an enveloped run of §5.5 item 5's sweep) and 2 (§2.1's
> member-order result restated as the condition the new census axis `ORDER_SAMEKEY` measures, §A). Three rulings,
> R-W2-17..19, proposed and applied as recommended (§13.3), since ruled (§13.1). Reviews: parent
> `research/reviews/codex_665_666_667_668_685_686_736_4_group_context_review.md` and
> `research/reviews/opus_665_666_667_668_685_686_736_4_group_context_triage.md`.
> v0.4 (Gate A round 3 exhausted; owner-approved hand edit). Round 3, 2026-12-01:
> Codex P1=0 P2=1 P3=2; Opus post-judging P1=0 P2=1 P3=6; the owner chose a hand edit and one targeted round (Gate A
> Step F). v0.4 specifies D-665-2's canonical definition as a comparison form only (every store keeps today's order,
> §2.5), chooses D-668-1's null-row scan rule (§7.3), applies the round-3 P3s and records R-W2-13..15 in §13.1
> ("## Gate A", round 3). Reviews: parent
> `research/reviews/codex_665_666_667_668_685_686_736_3_group_context_review.md` and
> `research/reviews/opus_665_666_667_668_685_686_736_3_group_context_triage.md`.
> Round 2 applied 2026-12-01: Codex P1=0 P2=3 P3=0;
> Opus post-judging P1=0 P2=4 P3=3; rewrite addresses root causes 2 (D-666-2 modelled on one table form: every
> form and state the validator is built with is now an input, §5.4–§5.5, and the FIXT NoHops registration is kept,
> R-W2-13) and 1 (a decision's every surface gets a witness with a known positive, §12's surface table: the
> section-ancestor cell, the build/copy and Orchestra load timings, the alloc gate on the new probes), and makes the
> census seeds durable (§A.2). Reviews: parent
> `research/reviews/codex_665_666_667_668_685_686_736_2_group_context_review.md` and
> `research/reviews/opus_665_666_667_668_685_686_736_2_group_context_triage.md`.
> Round 1 applied 2026-12-01: Codex P1=3 P2=5 P3=0;
> Opus post-judging P1=1 P2=13 P3=11; rewrite addresses root causes 1 (the rulings folded as decisions), 2 (the
> class re-derived by the readers of each store), 3 (every instrument given a known positive aimed at the half it
> watches) and 4 (the three-way nested cache-row rule). Reviews: parent
> `research/reviews/codex_665_666_667_668_685_686_736_1_group_context_review.md` and
> `research/reviews/opus_665_666_667_668_685_686_736_1_group_context_triage.md`. "## Gate A" holds the record.
>
> **Rulings this note applies** (owner, 2026-11-27, standing): the official FIX documents decide first; then
> QuickFIX's behaviour where copying it has no downside, with QuickFIX C++ as the drop-in target; correctness
> before everything else; every deviation from QuickFIX is recorded in the B&L. Owner rule: enumerate a defect
> CLASS on its first finding and fix it by construction (§0). The owner delegated W2 end to end on 2026-12-01
> (parent `decisions/speckit/pr-w2-665-736-group-context-owner-rulings.md`). The orchestrator's rulings R-W2-1..6
> on v0.1's Q-1..Q-6, R-W2-7..12 (round 1's proposals), R-W2-13..15 (round 2's), R-W2-16 (the targeted round 4's)
> R-W2-17..19 (v0.5's proposals), R-W2-20..21 (the `/analyze` on v0.6) and R-W2-22..24 (v0.7's open point and the scoped
> review of v0.7), each recorded as accepted, are applied below
> as decisions; §13.1 maps each to its decision, §13.2 keeps the options weighed for R-W2-13..16, and §13.3 those weighed for R-W2-17..19.
>
> *Read* means read from source at `43b56978`; *run* names a command a reader can repeat. The census
> scripts and every seed are inlined in §A (or cited at a tracked path) so Gate A and Gate B can re-run them; their results are a Python model of the loaders'
> expansion, not the loaders themselves (§A.0 states what the model mirrors and what it does not). Claims about
> code name a function, member or file, never a line number. Re-derive any enumeration with the command next to
> it. The scope pass this note starts from (parent `research/findings/w2-b96-scope-and-b106-overlap-2026-12-01.md`)
> is treated as leads; §14 lists where this note contradicts it.

### v0.8 delta

Every section v0.8 changes, so the scoped re-review can read the delta alone. Passages that add a mechanism name "v0.8"
or the ruling in place; `git diff` of this file against v0.7 shows every changed line. Source of the premise (read in
`fixpp-parallel`): `SectionWalk::enter` keys `visited_` by `(definition, path)`; both `collect_section_groups`'
component branches skip a definition `enter` refuses; both `expand_field_list`s recurse on every component reference.

**R-W2-24 (Codex P1 3) and R-W2-22 (v0.7's open point, Codex P1 1): one mechanism, the component replay.**
- **Status header and rulings paragraph.**
- **v0.7 delta:** its *open* bullet now says v0.8 disposes of the point.
- **Decisions table, D-665-2 row:** the replay sentence.
- **§0:** new row C16 (the section walk's `(definition, path)` dedup at a component reference) and recipe 8.
- **§2.1** "Reach": the new axis `665S_COMPACC`.
- **§2.5:**
  - the R-W2-21 bullet's sub-bullets on `enter`'s three-way result, the call sites and "XML cannot fire" now name the
    replay;
  - the required-plumbing bullet's component sub-bullet: the first walk at `scope = true`, ANDed afterwards;
  - v0.7's "Open" sub-bullet is replaced by a new bullet, *a component met again at one path: the replay*.
- **§2.6:**
  - new items 6d (R-W2-24: two RED cells, one per loader, and the Orchestra empty arm) and 6e (R-W2-22: one
    optional-first RED cell per loader, and one required-first pin per loader);
  - item 8 has two new arms: the replay deleted, and the replay overwriting instead of OR-ing.
- **§8 `B-665-2`:** the replay's effect.
- **§10:** the codegen-layout row; the controls paragraph (the scoped re-review).
- **§11.1:** P0's precondition; P6 is split into P6a (D-665-2 with R-W2-21) and P6b (the replay), so that 6d and 6e
  have a base on which they are RED; P7 now reuses P6a's result type.
- **§12 item 12:** two new surface rows.
- **§13.1:** the heading; the R-W2-21 row's pointer to the component point; new rows R-W2-22 and R-W2-24.
- **§A:**
  - heading;
  - §A.0: the `665S_COMPREF` definition, the v0.7 "Not mirrored" sentence (deleted), and a new "New in v0.8";
  - §A.1: the v0.8 paragraph; both scripts' `swalk` (the replay; `can_req` removed) and `AXES` (`665S_COMPACC`);
  - §A.2: a table row and three seeds, `seed_665s_compacc.xml`, `seed_orch_665s_compacc.xml` and
    `seed_orch_665s_compacc_empty.xml`;
  - §A.3: the commands, the v0.8 run, the new column, and the "What the zeros support" sentence.

**R-W2-23 (Codex P1 2): analyze B2 applied.**
- **v0.7 delta:** its "Not applied" paragraph is removed.
- **§11.1:** the opening paragraph defers to the ledger; P0 records it; §5.5 item 5's main sweep moves from P9's RED
  list to P10a's, since it also predicts the root steps and so passes only from P10a's fix.
- **New §11.2, the cell ledger:** each cell's class (RED / pin / control / new-API) and its exact base; "the base" in a
  cell's text means its ledger base.
- **§12 item 1:** rewritten to defer to the ledger.
- **§12 item 11:** the known positives of `WireGroupResolveZeroAlloc` and the `alloc_guard_validate_gate` frames,
  which the ledger's pin rows name.
- **§13.1:** new row R-W2-23.

### v0.7 delta

Every section v0.7 changes, so a scoped review can read the delta alone. Passages that add a mechanism or replace a
wording name "v0.7" or the analyzer's finding id in place; `git diff` of this file against v0.6 shows every changed line.

**R-W2-21 (analyze C1, option (b)): a new loader mechanism, the scope of the scoped Codex Gate A review.**
- **D-665-2 row** (Decisions table): one group definition reached again at a section key by a reference whose
  required scope gives a different required set is refused at that reference.
- **§2.5** has three new bullets:
  - *the section walks' required plumbing* (analyze C3): a `scope` parameter in both lambdas, the group interior
    seeded true, and `greq ? intrinsic : ∅` at record time;
  - *a section key reached twice by one group definition*: `SectionWalk` keeps the first reference's `greq` and an
    intrinsic-set flag per `(def, path)`, and `enter` gets a three-way result; the call sites in both loaders; the
    check, the false-positive arm, why XML cannot fire;
  - the same dedup at a component reference inside a section group (`665S_COMPREF`), left open in v0.7 and disposed
    of in v0.8 (R-W2-22, R-W2-24).
- **§2.1** "Reach": the two new axes; the dedup.
- **§2.6:**
  - item 5's parenthesis;
  - item 6's required-only twin is now two definitions;
  - new item 6b, the RED cell: Orchestra, both orders, every tag declared. The XML RED twin the brief asked for cannot be built (§2.5),
    so XML gets a control instead;
  - new item 6c, the controls: the Orchestra empty-intrinsic control, and the XML control;
  - item 8 has four arms: the reference-check deletion and the raw-`presence` mutant are new.
- **§8 `B-665-2`:** detected at the reference.
- **§10:** the codegen-layout row, and the controls paragraph (the scoped review).
- **§12 item 12:** three new surface rows.
- **§13.1:** the R-W2-21 row.
- **§A:**
  - heading;
  - §A.0 "New in v0.7";
  - §A.1: the `swalk` of both scripts (the dedup, the intrinsic seeding, `can_req`) and the two axes;
  - §A.2: five seeds, `seed_orch_req_ref.xml`, `seed_orch_req_ref_ctl.xml`, `seed_orch_665s_req.xml`,
    `seed_665s_compref.xml` and `seed_orch_665s_compref.xml`, and three table rows;
  - §A.3: the commands, the v0.7 run, the two columns. Results are zero or non-zero only.

**R-W2-20 (wording and specification fixes; no new mechanism):**
- **Status header and rulings paragraph.**
- **D1:** §8 has a new "Per-declaration BREAKING marks" bullet (`dict.h`'s two load declarations, `message.h`,
  `session.h`, the PR description); also §8's C-ABI bullet and §10's ABI row.
- **B1:** §12 item 4 has a new "How every run above is made" block: the +5 % band and min-per-tree, A tree = commit 1,
  path padding, preset, repetitions, pinning, A-A with `.text`, CI paired rows read from the job output, re-run after
  the last merge, and over-band rows to the PR thread. The Orchestra-load bullet no longer copies into a base tree.
- **C2:** §4.4 "Section occurrences": the ancestor check runs in `flush`, over unclamped paths.
- **C3:** §2.5, listed above (shared with R-W2-21).
- **C4:** §1.5 has a new "Registration, specified" block: the `fixpp_codegen_generate` block; an exactly-one-test
  pass expression plus a sanitizer fail expression; `--gtest_fail_if_no_test_selected` is not available.
- **C5:** §5.5 header, the fixture rule.
- **C6:** §2.4: the widened `group_parent_path` recipe, `GroupParentPathEdges` deleted, and the `table_view.hpp`
  comment. §9's pattern list and its known positives.
- **C7:** §2.6 header (`w2` on every edited entry, selector `-L '^w2$'`) and §12 item 2.
- **E1:** §12 item 7: the MSVC list completed and derived from `compile_commands.json`.
- **E2:** new §12 item 13, the fuzz smoke.
- **E3:** §11 rewritten: the peer named 108, and the new §11.1 with phases P0–P12, adjusted for R-W2-21 in P0's
  preconditions and in P6.
- **F1:** §7.3: `fixpp::wire::detail::same_group_context`, and the test helper's real location.
- **LOWs applied now:**
  - C8: names for §2.6 items 9.3, 9.4, 9.6 and §12 item 11's cells;
  - E4: §6.3 item 5;
  - E5: §3.5 item 1 adds libc++;
  - E6: §12 item 2;
  - F2: §8, `L-100-1`'s bullet rather than `B-100-4`, disposed of with `L-100-1`;
  - F3: fixpp#748, #749, #750 cited in §5.3, §5.4 and `B-666-1`;
  - F4: §6.2, §8, §11: "1.21 (S-R16)" and the name 108.
- **§13.1:** the R-W2-20 row, the heading, and R-W2-12's row now points to §11.1 P0.

The Gate A history sections are records and are not edited.

**Decisions.**

| Id | Issue | Decision |
|---|---|---|
| D-736-1 | #736 | No `const` member of `OffsetTable` writes a table that has no entries. The guard sits in each writer: `set_group_context`, the caching tail of `group_slices_status`, and `nested_group_slices` (after its null-slice return, its INV-G6 liveness check and its cache scan, and before both of its cache writes; R-W2-43 (h), R-W2-44 (4)). So both public routes to the shared `kEmpty` view (`group<>()` and `offsets().…`) are covered by one rule, and `MessageView::first_unknown_` already follows it (W1 D-688-2). No per-handle empty view. |
| D-665-1 | #665 (L-100-1 bullets 1, 2), #685's membership effect | `Dictionary::build_table_view` registers each context-keyed group (`group_ctx_`) from the loaders' per-occurrence capture records (the occurrence's own path, delimiter, direct members and group-relative required members), never from the tag-de-duplicated message run. The FR-023 sweep stops deriving context paths from that run (§2.4; R-W2-7). |
| D-665-2 | #665 (N5-1, the section-key bullet); R-W2-2 | One canonical group definition, `{delimiter, sorted-unique direct members, sorted-unique required members}`, built by one shared helper from both capture paths (each loader's message expansion and its section walk). It is a COMPARISON form, never a storage form: a key two occurrences reach with different canonical definitions is refused at load, in `flush_group_ctx_delims` for message keys and in `SectionGroupSink` for section keys, shared by both loaders, each comparing sorted-unique copies; every store keeps today's order (§2.5). At a section key, one group definition that the section walk's visited dedup reaches again by a reference whose required scope gives a different required set is refused at that reference, without walking the definition twice, as the same clash kind (R-W2-21, §2.5). A component the section walk meets again at one path is replayed: its cached direct-level projection is appended to the CURRENT group's member list with the current reference's required scope, so two distinct group definitions sharing a count tag and path each hold the component's members (R-W2-24), and one group referencing a component twice records the union of the references' required bits, as the message expansion does (R-W2-22; §2.5, v0.8). `group_record` gains the required set (R-W2-2), so `add_occurrence_group`, `add_section_group` and `group_ctx_` hold, at a key, the same delimiter and equal member and required sets. A deviation from QuickFIX, recorded in the B&L. |
| D-685-1 | #685 | Both loaders' per-message de-duplication keeps the first occurrence in expansion order (header, body, trailer; document order): `std::ranges::stable_sort` in one shared helper. No refusal of repeated tags. |
| D-686-1 | #686; R-W2-3, R-W2-4 | The delimiter guard checks every per-occurrence record against every ANCESTOR occurrence on its unclamped path (each message capture against the captures its `full_path` names; each section record against its enclosing section records), in a helper both loaders share. The 072 first-seen block in both `finalize`s is deleted (R-W2-4). Ancestor width rather than parent only is R-W2-8. A hand-built `table_view` stays the caller's responsibility (R-W2-3; L-063-4's FR-005a residual). |
| D-666-1 | #666 | The validator's Step-3 walk asks the read's own resolver, `table_view::wire_group_resolve`, for registration, delimiter, members and (R-W2-2) required members, at every level and in both nested probes, except inside D-666-2's two base-verdict walks (steps 1b and 2b), which keep the base's three-argument context-overload probes over W2's stores (R-W2-17, R-W2-18). `wire_group_resolve` gains a pre-filter by construction: a third private bitset, "has a record key", set by both record methods (`add_occurrence_group`, `add_section_group`); the resolver answers "not registered" at once when none of `group_bit`, `ctx_key_bit` and that bit is set (R-W2-9), and the validator asks the same three bits through `count_tag_anywhere` before it calls the resolver (R-W2-41 (1)). A registered answer with an empty definition consumes the count field only, as the read does (§5.3). |
| D-666-2 | #666; R-W2-1 | At the root, a tag the resolver does not register, whose any-of-three bits is set (a count tag somewhere in the dictionary), is a plain field when the message declares it as a scalar at its root, and otherwise `wire_unexpected_tag` with RefTagID = that tag. "Declared at its root" is a per-message root-scalar store captured from the expansion's level 0 (R-W2-10), never the de-duplicated run, held as a set of depth-0 `group_ctx_key`s probed allocation-free through `make_ctx_query` (R-W2-15). Two steps keep today's verdict, by one construction, the base-verdict step: the base gate (the three-argument `group_first_field(mt, {}, t)`, its bare fallback included) decides group or plain field, and a group is walked with the base's probes at every level of that group (R-W2-17). They are a FIXT framing count tag (`is_fixt_framing_tag` and `group_bit`) the resolver does not register (step 1b, R-W2-13; its body R-W2-18), and, on a FIXT route, a tag Step 1 admitted through the envelope (the session dictionary's header) that the resolver does not register at the root (step 2b, R-W2-16; before the root-scalar step, R-W2-19). A hand-built table that fills no root-scalar store fails closed (R-W2-14). Inside an instance a non-member ends the instance, as today (§5.4 states which ending each frame reaches). |
| D-667-1 | #667 | A nested sub-table is built under the root's `Config`: `nested_group_slices` (always a member of the root) passes `cfg_` to `build_nested_subview`. |
| D-668-1 | #668 | A `nested_cache_` row serves a call by what its sub-table holds: a null row serves only its exact `(slice, bundle, no_tag)` key; a non-null row whose build failed serves every `no_tag` and every context on its `(slice, bundle)`; a healthy row serves only a call whose `ctx` equals the sub-table's stored context, on both the exact-hit and the same-slice-reuse branches. On the reuse branch the candidate is the first `(slice, bundle)` row the context rule does not pass over, a null row included, and a null candidate makes the call build (today's first-row rule). No member is added (§7.3; R-W2-11). |

---

## 0. The defect class, enumerated first

All seven issues are one class: **a per-occurrence group fact is answered from a per-tag store** — a store
that keeps one record per count tag (or per tag) and so cannot hold two occurrences apart — or **a shared
object is written as if it were per-occurrence state**. Each member of the class, how this note disposes of it,
and the recipe that re-derives the member list:

| # | Per-tag (or shared) store answering a per-occurrence question | Issue | Disposition |
|---|---|---|---|
| C1 | `build_table_view`'s `group_ctx_` member sets, required sets and parent paths, derived from `message_fields(mt)` after `append_run`'s per-tag de-dup (one `FieldRef`, so one `group_no_tag`, per tag) and from the per-message `(no_tag, tag)` required union | #665 bullets 1, 2; #685 | D-665-1 |
| C2 | `flush_group_ctx_delims`' key-only de-dup (`group_ctx_delim_less` leaves the delimiter, members and required set out; the adjacent check compares `full_path` only) | #665 N5-1 | D-665-2 |
| C3 | `SectionGroupSink::record`' first-wins per section key, with no required set | #665 section bullet | D-665-2 |
| C4 | `append_run`' unstable sort: which `FieldRef` of a repeated tag survives | #685 | D-685-1 |
| C5 | the 072 guard's first-seen `groups_`: `parent_group_no_tag` from the tag's first encounter in expansion order, `first_field_tag` from the first record in pool order (two different "firsts", §4.1) | #686 | D-686-1 (the block is deleted, R-W2-4) |
| C6 | the validator's bare-store fallback (`table_view::group_first_field(msg, path, no)` and its two siblings fall back to the first-seen bare store on a context miss) | #666 | D-666-1, D-666-2 |
| C7 | `nested_cache_`' key without `ctx` | #668 | D-668-1 |
| C8 | the nested sub-table's `Config`: the default, not the root's | #667 | D-667-1 |
| C9 | the shared `kEmpty` view written through `mutable` members | #736 | D-736-1 |
| C10 | the FR-023 completeness sweep (`find_context_without_delim_record`, called through `find_incomplete_group_context`): context paths walked over the de-duplicated run's `group_no_tag` chain | #665 (Opus N-1) | D-665-1, narrowed (§2.4; R-W2-7) |
| C11 | "is this count tag a scalar at the root of this message?": no store answers it today; the de-duplicated run's `group_no_tag == 0` would be C1 again | #666 (R-W2-1) | D-666-2 (root-scalar store from the expansion; R-W2-10) |
| C12 | the read's flat splitter (`group_slices_status`' `is_boundary` over the group's whole nesting-aware extent) against every ANCESTOR's delimiter, where the 072 guard checked only the parent's | #686 (Opus N-3) | D-686-1 at ancestor width (R-W2-8) |
| C13 | codegen's readers of the survivor's `group_no_tag`: `collect_top_fields` (top-level = `group_no_tag == 0`) and `emit_messages.cpp`'s version-wide member map `gmm` (members bucketed by `group_no_tag`) | #685 (Opus N-7) | Residual, custom-only: D-685-1 makes the place deterministic (the first occurrence's); §A.3's 685 `group` axis is zero on every shipped dictionary; recorded in `B-685-1` |
| C14 | the route-table form's NoHops (`build_table_view`'s `route_table` block): a framing count tag registered in the BARE store only (`set_group_first(kNoHops, …)`, no context key), which the base validator reaches at every message root through the context overloads' bare fallback, and which D-666-1 would stop registering wherever `ctx_key_bit(627)` is set (Opus r2 N-1) | #666 | D-666-2's framing step (§5.4; R-W2-13): today's verdict kept, no store moved |
| C15 | the validator's group walk on a FIXT route: `validate_group_level` reads the application table alone, while Step 1 admits a session-header tag through the envelope (`check_fields<true>`; the envelope set by `Session::bind_fixt_routes_`), so a session-header group or scalar the application table knows only as a count tag elsewhere would reach D-666-2's step 4 (Codex r4 1, Opus r4 N-1) | #666 | D-666-2's step 2b (§5.4; R-W2-16): the base verdict kept at every level of that group; the session dictionary as the authority for header groups (QuickFIX's parse) filed as a lead, not done in W2 |
| C16 | the section walks' visited dedup at a COMPONENT reference (`SectionWalk::enter`'s `visited_`, keyed by `(definition, path)`; both `collect_section_groups`' component branches skip a refused definition): the key holds no accumulator, so a component met again at one path, by another group definition sharing the count tag (R-W2-24) or twice inside one group (R-W2-22), adds nothing to the current member list, while both `expand_field_list`s expand every reference | #665 (scoped review of v0.7, Codex P1 3; v0.7's open point) | D-665-2's component replay (§2.5; R-W2-22, R-W2-24) |
| — | the C-ABI writer's bare count-tag reads (`Dictionary::group_first_field(tag)` in `is_group_collision`, `fixpp_msg_group_begin` and `fixpp_entry_group_begin`; recipe 7) | — (Opus r5 N-7) | Not in the class: "is this a count tag anywhere" is a genuinely per-tag fact at those gates; the writer's grammar walk is already exact through `group_first_field_exact` (`validate_group_grammar`, 215), and `B-215-1` (live B&L) records that check. **This disposes of the bare reads only (Gate B round 1, O-1; R-W2-57).** `group_first_field_exact` is exact, and its store is what D-665-1 moves, so `fixpp_msg_commit` and `fixpp_entry_set_data` move with it: §8's `B-665-1` states the effect, and recipe 9 enumerates the readers |
| — | `group_index_` (the per-tag row cache at the top of `group_slices_status`), keyed without context while the split depends on the stored context | — (Opus N-8) | Not in the class, by `set_group_context`'s contract ("safe to call repeatedly with the SAME value within one parse", FR-005); `offsets().set_group_context` is public, so the condition is stated in `B-668-1` |

**The recipe re-derives the class by READERS, not by the stores the issues named** (root cause 2 of round 1).
Each command's every hit is dispositioned in the table above (in the class, or a genuinely per-tag fact such as
`length_pair_data_tag` or a field type):
1. Readers of the survivor's attributes: `git grep -n -E '\bgroup_no_tag\b|parent_group_no_tag' -- src tools include`.
   Known positives: `collect_top_fields`, `find_context_without_delim_record`, the 072 block in both `finalize`s,
   and `build_table_view`'s "063 Defect-A" loop.
2. Per-tag stores: `git grep -n -E 'ranges::(sort|unique)|first-seen|group_index_by_no_tag_|keys_\.insert|group_first_field\(no_tag\)|group_member_tags\(no_tag\)|group_required_members\(no_tag\)' -- src/dictionary include/fixpp/dict/table_view.hpp include/fixpp/wire/validator.hpp`.
3. Caches keyed without context: `git grep -n -E 'group_index_|nested_cache_' -- include/fixpp/wire src/wire`.
4. Consumers of a flat delimiter split: `git grep -n 'is_boundary' -- src/wire include/fixpp/wire`.
5. Writes through `const`: `git grep -n 'mutable ' -- include/fixpp/wire/offset_table.hpp include/fixpp/wire/parser.hpp` (§1.1).
6. Writers of a bare-only group registration, and the table forms a validator or a read is built with:
   `git grep -n -E 'set_group_first\(' -- src` (known positive: the `route_table` block's `kNoHops`) and
   `git grep -n -E 'as_table_view\(|shared_dictionary_view\(|dictionary_driven_validator' -- src` (known positives:
   `session.cpp`'s `as_table_view()`, `fixt_route_set.cpp`'s two `fixt_framing` forms), and the second table a
   validator call consults: `git grep -n -E 'envelope' -- include/fixpp/wire/validator.hpp src/session` (known
   positives: the `check_fields<true>` call in `dictionary_driven_validator::validate`, and the `.envelope =`
   initializer in `Session::bind_fixt_routes_`; Opus r4 N-1). §5.4 dispositions each form and the envelope.
7. The C-ABI writer's reads of the bare count-tag store (Opus r5 N-7): `git grep -n -E -- '->group_first_field\(' src/capi`.
   Recipe 2 cannot see them: its pattern names `no_tag`, and its paths stop at the dictionary and the validator.
   Known positives: `is_group_collision`, `fixpp_msg_group_begin` and `fixpp_entry_group_begin`; the 083 T052
   comment in `validate_group_grammar` that forbids the bare call is a hit too, dispositioned as a comment, not a reader.
8. Visited sets in the loaders' walks (v0.8): `git grep -n -E 'visited_|walked' -- src/dictionary`. Known positives:
   `SectionWalk`'s `visited_` (C16 at a component reference), and `collect_header_tags`' `walked` in both loaders and
   `walked_groups` in the Orchestra one. Disposition: `collect_header_tags` is not in the class (it writes one
   sorted-unique tag set, so a skipped definition's tags are already in it from the first visit); `SectionWalk` at a
   GROUP reference is not in the class for membership (the count tag is added before `enter`, and the record is per
   key, from the same definition), and R-W2-21 covers its required scope (§2.5). `overlay_merge.cpp`'s
   `visit_definition` is not in the class (a revisit returns the first walk's memoized step count, so it loses
   nothing). A hit that is neither one of these nor a comment is a new member to disposition.
9. Readers of the stores the decisions move (R-W2-57; a store's readers, whichever layer they live in):
   `git grep -n -E '(group_ctx_|occurrence_records_|section_records_|root_scalars_)\.(find|contains)' -- include/fixpp/dict/table_view.hpp`,
   then `git grep` the callers of each enclosing accessor over `src`, `include`, `bindings` and `tools/codegen`, up to a
   C entry point or a public C++ one. Known positives: `validate_group_grammar` and `fixpp_entry_set_data`
   (`src/capi/message_write.cpp`), both through `group_first_field_exact`. The hash stores are not all of it (R-W2-59):
   the "has a context key" bit moves with `group_ctx_`, and arm 3 reads it. `git grep -n 'ctx_key_bit(' --
   include/fixpp/dict/table_view.hpp`; known positives: `group_registered` and `wire_group_resolve`.
10. Keys whose content the decisions move (R-W2-59; recipe 9's companion, for the CONDITION a declaration states).
   Derive them from the deleted code, not from the issues' shapes: `git show 43b56978:src/dictionary/dictionary.cpp`,
   the "063 Defect-A" loop of `build_table_view`. It built a group's entry from the de-duplicated run's `FieldRef`s
   whose `group_no_tag` is the count tag, at the path the surviving count-tag `FieldRef`s spell, and built none when no
   member was left. Its required members were the count tag's pairs over the whole message
   (`msg_group_required_pairs_impl`): compare the loaders' `capture_required_member` sites with the base's
   `group_required_pairs_out` sites. So an entry moved wherever an occurrence's capture differs from that, which takes a tag the message
   declares at more than one place: `B-665-1`'s shared-tag condition. Known positives: the two sibling groups of
   `CapiGroupDelimiterCtx.W2CommitAcceptsAGroupWhoseOnlyMemberIsDeclaredElsewhereToo` (a member, each count tag declared
   once) and the two parents of `…W2CommitAcceptsAGroupUnderEachOfItsTwoParents` (a count tag).

A run of a command that misses one of its named known positives is not this recipe.

**Not in the class, and left alone:** the bare store itself. `Validator::group_first_field(no_tag)` is a pure
virtual of `Validator` and answers context-free; adding a context-taking overload to `Validator` would grow a
pluggable interface held to `[const §XIV.2]`'s small-surface rule, which is out of W2's scope. The arm-1 occurrence
records 100 added are already per occurrence; after D-665-1 they duplicate `group_ctx_` at message keys, and they
are kept with the redundancy recorded and pinned (R-W2-6; §2.6 item 9).

---

## 1. fixpp#736 — the shared empty view is written by `const` calls

### 1.1 The premise at `43b56978` (read)

- `owning_message_handle::view()` (`src/dictionary/reify.cpp`) returns one function-local
  `static wire::MessageView<Index> const kEmpty{}` when `pimpl_` is null or the view cache is unseated.
  `owning_message_handle` (`include/fixpp/dict/reify.hpp`) has no default constructor and holds only
  `impl* pimpl_`, so the reachable null handle is a moved-from one. Every such handle, on every thread, gets
  the same object.
- `kEmpty`'s table is a default-constructed `OffsetTable`: no entries, `status_` ok, `hooks_`
  = `dict_hooks::none()`, and its `group_index_` / `nested_cache_` vectors on the default resource
  (`OffsetTable() = default`; the header comment names "the 2b cutover's dict::reify kEmpty sentinel").
- **The class census.** `git grep -n 'mutable ' -- include/fixpp/wire/offset_table.hpp include/fixpp/wire/parser.hpp`
  lists the `mutable` members a `const` call can write. At `43b56978` they are
  `OffsetTable::group_ctx_msg_type_`, `group_ctx_parent_path_`, `group_ctx_depth_`, `group_index_`,
  `nested_cache_`, and `MessageView::first_unknown_`. Each one's writers, and whether a public route reaches
  them on `kEmpty`:

| Member | Writer | Public route on a null handle | Reached today |
|---|---|---|---|
| `group_ctx_*` | `OffsetTable::set_group_context` (public) | `h.view().group<N,G>()` (writes the root context first); `h.view().offsets().set_group_context(c)` | yes, both |
| `group_index_` | `group_slices_status`' final `push_back` of a no-slices row | `group<>()`; `offsets().group_slices(t)` / `group_slices_status(t)` | yes: `can_establish_groups()` is false on `none()`, `group_resolved` declines with `err_required_field_missing` (not `wire_group_too_large`), so control reaches the tail push. A heap-backed vector pushed from two threads is a reallocation race, not only a scalar race. Rows persist for the process. |
| `nested_cache_` | `nested_group_slices` (both overloads; the 4-argument one forwards) | `offsets().nested_group_slices(p, n, t, ctx)` with a caller-supplied non-null `p` | yes: it pushes a row and placement-builds a sub-table on the default resource. Not reached through `group<>()` (no slices exist). **The scope pass said "not reached"; that holds only for the `group<>()` route.** |
| `first_unknown_` | `MessageView::unknown_fields()` | `view().unknown_fields()` | no: W1 stores only inside `if (!ents.empty())` (D-688-2), pinned by `ReifySharedEmptyViewConcurrency.TwoThreadsCallUnknownFieldsOnTheSharedEmptyView`. |

- The documented contract (one `MessageView` is read by one thread at a time, `[2b §6.6]`, B-688-1's
  threading bullet) does not cover this: neither caller shares a view knowingly.
- The repo rule on sanitizer findings applies: this is a defect until a TSan run disproves it. It is read, not
  run; the RED cells in §1.5 are its first run.

### 1.2 FIX documents and QuickFIX

The FIX documents define no engine API. QuickFIX has no shared empty message: a `FIX::Message` is a value,
and a default one is per object. So "no `const` read writes shared state" is the QuickFIX observable; there is
nothing to deviate from.

### 1.3 Options

| | Option | Outcome |
|---|---|---|
| **A** | **Writer-side guards: no `const` member writes a table with no entries** (D-736-1). | **Chosen.** One rule at the writers covers every route, `group<>()` and `offsets().…` alike, and it is the rule W1 already applied to `first_unknown_`. No layout change. |
| B | A per-handle empty view. | Rejected. The handle is one pointer; a per-handle view means a `MessageView` member (a large layout change to a public type) or an allocation in the `noexcept` move. It also breaks W1's cell (e)'s precondition (`&ha.view() == &hb.view()`), and it fixes only null handles: any future shared empty view would need the same again. |
| C | Guards in `MessageView::group<>()` only (the issue's direction (a) as written). | Rejected: `offsets()` is public and reaches all three writers without `group<>()`. |
| D | `static thread_local` `kEmpty`. | Rejected. It removes the race but not the writes: rows still accumulate per thread, the returned reference dies with its thread, and a reference handed to another thread dangles at that thread's exit. |

### 1.4 D-736-1 — the shape

- **`OffsetTable::set_group_context`** returns without writing when `entries_.empty()`. A table with no
  entries answers no group read from its stored context (read): `group_resolved` returns at `!status_`, at the
  `can_establish_groups()` decline, or at its step 2 (the count-entry scan finds nothing in an empty table),
  each before step 3 reads `stored_group_context()`. The observable change is `group_context_for` /
  `stored_group_context` on an empty table, which now returns the default context instead of the last
  one written. Its callers (`git grep -n 'group_context_for(' -- include src tests`) read it from tables
  with entries.
- **`OffsetTable::group_slices_status`**: the tail that caches a no-slices answer pushes its row only when
  `!entries_.empty()`. The answer is computed exactly as today, so it cannot change; only the caching is
  skipped, and a repeat recomputes it allocation-free (100 research D10 already serves an uncached answer when
  its row does not fit). The cache scan at the top then reads a vector that is never written.
- **`OffsetTable::nested_group_slices`** (the 6-argument overload; the 4-argument one forwards): on a root
  with no entries it returns `{.slices = {}, .status = ok, .is_group = false}` after its `slice_data == nullptr`
  return, after the zero-length INV-G6 liveness check (so a stale token handed to an empty root still traps in
  debug) and after the cache scan, ahead of both `nested_cache_` writes (R-W2-43 (h), R-W2-44 (4): off the warm-hit
  path; an empty root's cache never gains a row, so the scan serves it nothing). A table
  with no entries has handed out no instance slice, so any slice passed to it belongs to another table: that
  is outside the overload's documented precondition (a slice of this root's own instance), and the decline
  is the answer a tag the read cannot establish as a group gets. No in-tree caller reaches it: the C getter and
  the generated accessors pass slices of the root they call (`git grep -n 'nested_group_slices(' -- include src tools`).
- **The `kEmpty` comment** in `reify.cpp` gains the invariant and names D-736-1, as the project rule asks of
  a superseded decision.
- **A failed build is also an empty table.** `OffsetTable::build` leaves the table empty on a cap breach or
  `bad_alloc`. Such a table is per-message, not shared, and D-736-1 changes for it only what the three bullets
  say: no stored context, no cached no-slices row, a declined nested call. §7.3 states how D-668-1 treats a
  failed sub-table so that the two decisions do not interact.

### 1.5 Tests (RED first)

A new standalone binary, `tests/dictionary/reify_empty_view_group_concurrency_test.cpp`, target
`dictionary_reify_empty_view_group_concurrency_test`, defined in `tests/dictionary/CMakeLists.txt` OUTSIDE
`FIXPP_REIFY_STANDALONE` (genuine concurrency, a TSan target: `[const §VII.8]` keeps it out of a bucket). That
list's `foreach` registers a whole-binary entry (`add_test(NAME dictionary_${target} COMMAND dictionary_${target})`,
label `dictionary`), which would run every T and S cell in one process: the shape the next sentence forbids. **One cell per process**: the shared view is process-wide, and a write made by an earlier cell (or a
main-thread call before the threads start) would happen-before the threads and hide the race, which is W1 cell
(e)'s discipline. So each cell is its own ctest entry, `add_test(NAME dictionary_reify_empty_view_group_concurrency_test_<cell> COMMAND dictionary_reify_empty_view_group_concurrency_test --gtest_filter=<Suite>.<Cell>)`,
each labelled `dictionary;tsan;736` (the `736` label is the selector, never `-R`). A CMake check
that every `TEST` in the file has an entry is not added; the recipe `grep -c '^TEST' <file>` against
`ctest -N -L 736` is run at implementation and at Gate B.

**Registration, specified (v0.7; analyze C4).**
- **The block.** The binary uses a generated FIX 4.4 group type and `Reify.hpp`, so it is defined inside
  `tests/dictionary/CMakeLists.txt`' `if(TARGET fixpp_codegen_generate)` block, beside (not in) the
  `FIXPP_REIFY_STANDALONE` list, with that list's settings written out: `add_dependencies(… fixpp_codegen_generate)`,
  `${_REIFY_CODEGEN_INC}` and `${CMAKE_SOURCE_DIR}/tests` as include directories, and
  `FIXPP_DICT_DATA_DIR` as a compile definition (read: the list's `foreach`).
- **Each entry asserts that exactly one test ran.** A `--gtest_filter` that matches nothing runs zero tests and exits
  0, and `grep -c '^TEST'` against `ctest -N -L 736` counts entries, not executions, so that recipe alone reports clean
  by construction. Each entry therefore sets `PASS_REGULAR_EXPRESSION "\\[  PASSED  \\] 1 test\\."`. A pass expression
  makes ctest ignore the exit code, and a TSan report without `halt_on_error` still lets gtest print that line, so
  each entry also sets `FAIL_REGULAR_EXPRESSION "FAILED|ThreadSanitizer|AddressSanitizer|runtime error:"` (the
  belt `cmake/Helpers.cmake`' fuzz-replay entries use for UBSan). GoogleTest's `--gtest_fail_if_no_test_selected` is
  not available: the vendored GTest 1.17.0 has `fail_if_no_test_linked` and no `fail_if_no_test_selected` (re-derive:
  `strings <conan gtest package>/lib/libgtest.a | grep -E 'fail_if_no_test|recreate_environments'`; the
  `recreate_environments` hit is the known positive that the instrument reads the flag table). Precedent for one
  binary with several filtered entries: `capi_send_recv_test` in `tests/capi/CMakeLists.txt`.
- **Known positives:** an entry given a misspelled filter is RED (no `1 test.` line), run once at implementation and
  recorded; T1–T4 on the base TSan lane are RED through the fail expression. The `grep -c '^TEST'` recipe stays, for
  "every cell has an entry".

Set-up shared by the threaded cells: reify two handles from one parsed FIX 4.4 frame (as W1's cell does), move
each into a keeper, and give each thread its own moved-from husk; assert only the addresses
(`&ha.view() == &hb.view()`) on the main thread.

1. **T1 `GroupReadOnTwoNullHandles`**: each thread loops `husk.view().group<453, G>()` with a generated FIX 4.4
   group entry type. RED on the TSan lane (`set_group_context` and the `group_index_` push).
2. **T2 `GroupSlicesStatusOnDisjointTags`**: thread A calls `husk.view().offsets().group_slices_status(t)`
   for one tag range, thread B for a disjoint one, so every call pushes a row. RED on the TSan lane.
3. **T3 `SetGroupContextThroughOffsets`**: each thread calls `offsets().set_group_context(c)` with its own
   context. RED on the TSan lane.
4. **T4 `NestedGroupSlicesThroughOffsets`**: each thread calls `offsets().nested_group_slices` with a
   non-null slice of its own keeper's frame. RED on the TSan lane.
5. **Deterministic witnesses, every lane** (TSan-only REDs are green everywhere else). Each is single-threaded,
   in its own process entry, and observes the write through the OTHER null handle, which is the defect's root:
   - **S1**: `ha.view().offsets().set_group_context(c)` with a depth-1 path, then
     `hb.view().offsets().group_context_for(t)` has depth 1 (`[t]`), not 2. RED on the base.
   - **S2**: `ha.view().offsets().group_slices_status(t)`, then the shared table's `group_index_` is empty,
     read through a new `offset_table_test_access::group_index_size(OffsetTable const&)` beside the existing
     `resolve` / `seed_of` seams in `tests/support/wire_test_hooks.hpp`. RED on the base.
   - **S3**: the same for `nested_cache_` after a nested call, through `offset_table_test_access::resolve`
     (it already scans `nested_cache_`). RED on the base.
6. **Control (exists, unchanged):** W1's `ReifySharedEmptyViewConcurrency.TwoThreadsCallUnknownFieldsOnTheSharedEmptyView`
   (`dictionary_reify_shared_empty_view_concurrency_test`, one cell, labels `dictionary;tsan`) pins that the
   first-unknown index adds no writer. D-736-1 does not touch `unknown_fields()`; the control must stay green on
   the TSan lane before and after. Its precondition (one shared view) stays true under D-736-1, which is one
   reason Option B is rejected.
7. **Mutation (Gate B evidence):** delete each guard in turn and re-run its T and S cells; each must go RED
   (the T cell on TSan, the S cell on every lane). A guard whose deletion leaves its cells green is not pinned.
8. **The failed-build twin** (every lane, a bucket cell in `wire_pure_tests`' `offset_table_test.cpp`): a
   table whose build failed on its entry cap answers `group_slices_status(t)` as before (not a group, ok) on the
   first and a repeat read, and `group_index_size` stays 0. This pins that the guard changes caching, not
   answers.

---

## 2. fixpp#665 — one count tag with two definitions at one context key (L-100-1)

### 2.1 The premise at `43b56978` (read)

- **Where `group_ctx_` comes from.** `Dictionary::build_table_view` (`src/dictionary/dictionary.cpp`), the
  "063 Defect-A: context-scoped, per-message" loop: it reads `all_fields = message_fields(mt)`, the run
  `append_run` already de-duplicated to one `FieldRef` per tag. It builds `immediate_parent[G] = fr.group_no_tag`
  from the surviving count-tag `FieldRef`, the members of `G` as every survivor whose `group_no_tag == G`,
  the path by `detail::group_parent_path` over that map, the delimiter by `group_ctx_delimiter_impl` (the
  capture pool), and the required members from `msg_group_required_pairs_impl` (a per-message
  `(no_tag, tag)` list, a union over occurrences). Its comment calls `group_no_tag` "a pre-dedup context that
  survives finalize()": after `append_run` it is the survivor's, so that sentence is false whenever a tag
  occurs twice in one message.
- **Consequences** (L-100-1's bullets, each re-read):
  - *Bullet 1* — a count tag `N` reached under two parents in one message: `N`'s surviving `FieldRef` names
    one parent, so the other parent's member set lacks `N` and that parent's instance ends at `N`.
  - *Bullet 2* — one count tag at two paths with different definitions: one `group_ctx_` key (the survivor's
    path) whose members are the union of both definitions. The other path has an exact arm-1 record (100).
  - *Bullet 3, N5-1* — one count tag in the body and the trailer at the root: the same key twice.
    `flush_group_ctx_delims` (`src/dictionary/dictionary_internal.hpp`) sorts the captures with
    `std::ranges::sort` on `group_ctx_delim_less` (no_tag, depth, path: no delimiter, no members), flags a
    clash only when adjacent equal keys differ in `full_path`, and keeps one capture with `std::ranges::unique`.
    Equal `full_path`s pass as "benign", so the survivor's delimiter and members are whichever the unstable sort
    kept. `LoaderState::finalize`' comment ("both walks read the same declaration, so the duplicates agree by
    construction") is false for this shape.
  - *Bullet 4* — the validator's bare fallback at these keys: #666 (§5).
  - *"Not fixed, and not pre-existing"* — one count tag with two definitions at one section key:
    `SectionGroupSink::record` keeps the first (`keys_.insert(key).second`). Every XML message expands
    `<header>` and `<trailer>`, so in an XML dictionary with a message this shape is also a message key (bullet 3's
    flush); a section-only collision needs a dictionary with no message, two header components at one level, or
    an Orchestra repository whose messages omit `componentRef` 1024/1025 (the section walk reads both
    components regardless: `OrchestraLoaderState`' section walk).
- **Reach (run, §A.2–A.3, census v3).** Over the ten shipped dictionaries the census reports no message key
  reached twice with different definitions, whether in delimiter or members (`665SAMEKEY`) or in the required set
  alone (`REQ_SAMEKEY`); no count tag reached at two parent paths in one message, with any definitions
  (`MULTIPATH_ANY`); and no section key with two definitions, required-only ones included (`665S`, `665S_REQ`; XML
  header/trailer, and FIX Latest's 1024/1025 walk), and, since v0.7, no section key one group definition reaches by
  two references with different derived required sets (`665S_REQREF`, Orchestra) and no component referenced twice
  inside one section group with different required scopes (`665S_COMPREF`), and, since v0.8, no component met again at
  one section path by a second group definition (`665S_COMPACC`). Each axis reported non-zero on its seed in the same
  run. The required-only axes model the loaders' group-relative predicate (§A.0), which v0.1's census omitted
  (Codex C-5). One group referenced at one key with two `presence` values is the shape that makes a required-only
  difference Orchestra-specific; at a section key the loaders' visited dedup walks it once, so v0.7's census models
  the dedup and counts that shape on its own axis (`665S_REQREF`; R-W2-21, analyze C1).
- **What that does and does not imply.** D-665-1 and D-665-2 leave every pre-W2 store of every shipped
  `table_view` unchanged, and each record's pre-W2 projection (delimiter, member set) too. **Member ORDER is a
  condition, not a result (Codex r4 2).** A record keeps the selected capture's members in emission order
  (`add_record`'s `push_unique`), and at a message key two captures reach, `flush_group_ctx_delims` keeps one:
  today by an unstable `std::ranges::sort` on a key that leaves the members out, after D-665-2 by `stable_sort` (the
  first). So a record's member order is unchanged wherever no message key is reached by two captures with equal
  canonical definitions and different member sequences after `push_unique`'s de-duplication. Census axis
  `ORDER_SAMEKEY` counts those keys (§A.0; seeds `seed_order.xml`, `seed_orch_order.xml`), and §A.3 records its run.
  Where such a key exists, today's survivor depends on the standard library, so §2.6 item 9.1's literal would differ
  across lanes before W2 changes anything. The dump cannot tell which keys those are (it reads the built table, which
  holds only each key's survivor), so `ORDER_SAMEKEY` = 0 on every shipped dictionary is a precondition of item 9.1's
  literal, not a case the dump handles (Opus r5 N-6). Section keys
  are outside the condition: the sink keeps the first record per key today and after D-665-2 (§2.5). The first
  literal decides the shipped case: a move after commit 1 is a finding (§2.6 item 9.2). The table is not
  byte-identical: R-W2-2 gives each record a required set, and D-666-1 / D-666-2 add two stores. §2.6 item 9 names
  the instrument for each half.

### 2.2 FIX documents and QuickFIX

- FIX defines a repeating group per message (and the standard header/trailer) by its NumInGroup field and its
  first field; it does not forbid a custom message from reusing a NumInGroup tag at two places with different
  contents.
- **QuickFIX C++** keeps every occurrence apart: `DataDictionary` holds `_header_` and `_trailer_` as their own
  message entries, and each group occurrence gets its own nested `DataDictionary` keyed by `(msgType, field)`
  (`DataDictionary::addXMLGroup`, `getGroup`). Read in `reference-engines/quickfix-cpp/src/C++/DataDictionary.cpp`.
  So QuickFIX loads N5-1 and reads the trailer's `NoT` with the trailer's definition (the trailer is parsed
  after the body).
- D-665-1 is QuickFIX's per-occurrence model on fixpp's key. D-665-2 is a deviation: fixpp's read context is
  `(msg_type, parent_path)` and carries no section, so one key cannot answer for two definitions. Refusing
  is correctness first; reading one of them would mis-split the other. Recorded in the B&L (§8).

### 2.3 Options

| | Option | Outcome |
|---|---|---|
| **A** | **D-665-1 + D-665-2**: `group_ctx_` from the per-occurrence captures; refuse only a key two occurrences define differently. | **Chosen.** Bullets 1 and 2 load as QuickFIX loads them and read exactly; only the unrepresentable same-key shape is refused. #685's survivor stops deciding membership (§3). |
| B | Refuse every message in which a count tag (or a member tag) occurs at two occurrences with different definitions. | Rejected: refuses dictionaries QuickFIX loads and reads correctly, where a per-occurrence key can hold both. |
| C | A section discriminator in the read context, `group_ctx_` per (section, occurrence). | Rejected for W2: the wire read has no section boundary to key on (the body/trailer boundary is a position, and the trailer group can only follow the body), every context consumer would change, and 100 rejected widening the key type. Kept as the alternative if the owner later wants N5-1 to load. |
| D | Only fix the flush (D-665-2), leave `group_ctx_` from the de-duplicated run. | Rejected: bullets 1 and 2 and #685's membership effect stay. |

### 2.4 D-665-1 — the shape

- The capture state (`detail::DelimCapture`) already records, per group occurrence, its unclamped
  `full_path`, its clamped key, its delimiter and its direct members (100's `open_member_level` /
  `close_member_level`), in both loaders' `expand_field_list`. It gains each direct member's
  group-relative required bit, by the predicate that fed `group_required_pairs_out` at the base
  (`req && group_scope_component_required && enclosing_group_no_tag != 0`, where the scope resets to the group
  reference's own `required=` / `presence` at the group boundary and ANDs each `componentRef`'s inside it, 081 D-3).
  A nested group's own count tag is a direct member of the outer occurrence and carries the outer scope's bit, as
  `group_required_pairs_out` gave it at the base. *(R-W2-43 (a):* after D-665-1 nothing read that per-message
  `(no_tag, tag)` channel; its accessor, pool, offsets and both loaders' out-parameter are deleted.*)*
- `flush_group_ctx_delims` flushes the required run beside the member run (a third run parallel to
  `group_ctx_delim_pool_` in `dict_metadata_handle`; loader-private, `src/` only). The member run keeps emission
  order, as today (the delimiter is the first emission at the group's level). The required run is stored sorted-unique,
  the order the base's per-message `(no_tag, tag)` required pool had (both loaders' `finalize` sort and de-duplicate
  it before it is flushed), so `group_ctx_`'s required order does not move. Neither run is re-ordered to D-665-2's
  canonical form, which is a comparison form only (§2.5).
- `build_table_view`' "063 Defect-A" loop is replaced by one pass over `for_each_group_ctx_record(mt, …)`:
  `set_group_first_ctx(mt, path, no_tag, rec.delimiter)`, then `add_group_member_ctx` for the record's other direct
  members in ascending tag order (the order today's loop gives `group_ctx_`: the delimiter, then the tag-sorted run),
  and `add_group_required_member_ctx` for each required one in the run's order; the same pass calls
  `add_occurrence_group` with the record as captured (members in emission order). So arm 1 and `group_ctx_` hold, at
  a key, the same delimiter and equal member and required sets (R-W2-6), each in today's order. `immediate_parent` and the
  `group_parent_path` walk leave this function, the cyclic-path branch with them (a capture's path is its
  expansion's stack, which cannot cycle).
- **The FR-023 sweep (C10; R-W2-7).** `find_context_without_delim_record` builds `immediate_parent` from the
  de-duplicated run's `group_no_tag`, walks `group_parent_path` over it, and probes the delimiter pool for that
  key. After D-665-1 the table registers the capture keys instead, so the sweep checks keys the table no longer
  registers, and where a survivor chain mixes occurrences it refuses a dictionary D-665-1 registers correctly
  (Opus N-1: `M` reaches `P` at the root with no nested group, and `Q{…, P{X, N{Z}}}`; with the root `P` as
  `P`'s survivor, `N`'s sweep path is `[P]`, which no capture holds, so the load throws). **Decision:** the sweep
  keeps its cross-check of expansion against capture and loses its path walk: for each message, every count tag
  the run marks as a group with members (C-3.4a's `has_members` leg, unchanged) must own at least one capture
  record in that message, at any path. That cannot refuse a per-occurrence shape, and the existing FR-023 seam
  (`maybe_drop_first_group_ctx_delim_run_for_testing`, which drops a message's whole run) should still turn its
  cells RED: a reading, which the implementation confirms first by running those cells against the narrowed sweep. `group_parent_path` then has no caller in `src` and is removed with its doc comment. **Every reference to it
  (analyze C6):** re-derive with `git grep -n group_parent_path -- include src tests tools` (a `src`-only grep misses
  the two below). `LoaderDisposition.GroupParentPathEdges` (`tests/dictionary/loader_disposition_test.cpp`, fixpp#264's
  unit cell of the function's edges) is deleted with the function: the hazard it pins, a truncated or cyclic
  parent-chain key, has no builder left, and its reason moves into the narrowed sweep's doc comment beside
  `CyclicAncestor…`'s (below). `make_ctx_query`'s rationale comment in `include/fixpp/dict/table_view.hpp`, which names
  `detail::group_parent_path` as an unclamped chain builder "one step away", is rewritten to the condition it guards
  (a clamped key and a raw ancestor chain share one span type, so nothing at a call site tells them apart), naming no
  function W2 deletes. A hit the recipe finds that is not dispositioned here is a finding.
- **The sweep's direct cells (Opus r3 N-2).** Besides the seam, unit cells call the sweep on hand-built handles.
  Re-derive them: `git grep -n -p -E 'find_incomplete_group_context|find_context_without_delim_record' -- tests`
  (`-p` prints each hit's enclosing `TEST(…)` line), and disposition every hit in the verify record by one condition:
  a cell asserting a violation whose count tag owns no capture record in its message keeps its RED under the narrowed
  check and stays; any other cell asserting a violation is rewritten or deleted with its reason; a cell asserting no
  violation stays while it stays green. `LoaderDisposition.CyclicAncestorRelationIsAViolationNotATruncatedKey`
  (`tests/dictionary/loader_disposition_test.cpp`) is deleted with `group_parent_path`: its count tag owns a capture
  record, so the narrowed check reports nothing, and the hazard it guards, a truncated parent-chain key built by
  `group_parent_path`, has no walk left to build one. Its reason moves into the narrowed sweep's doc comment as a
  condition: the sweep builds no key from the de-duplicated run's parent relation, and a capture's path is its
  expansion's stack, which cannot cycle. The cyclic branch's "restored deliberately" comment goes with the branch
  (§9's recipe lists it). The run-reader cells in `tests/dictionary/test_102_run_readers.cpp` reach the sweep too and
  are dispositioned by the same condition.
- The bare store loop above it and the section loop below it are unchanged except that each `group_record` gains
  its required set (D-665-2).
- `as_table_view()` stays non-throwing: nothing new can fail there.

### 2.5 D-665-2 — the shape

- **One canonical definition.** `{delimiter, sorted-unique direct members, sorted-unique required members}`,
  built by one helper in `dictionary_internal.hpp` that both capture paths call. Members are compared as sets,
  not sequences (Opus N-12): the read and the validator test membership, not order, and a capture keeps repeats in
  emission order (`capture_member_emission`: "A repeat is kept").
- **A comparison form, not a storage form (Opus r3 N-1).** No store holds the canonical form; each keeps today's
  order:
  - the record stores (`occurrence_records_`, `section_records_`): the capture's members in emission order,
    delimiter first, repeats dropped by `add_record`'s `push_unique`, which keeps order;
  - `group_ctx_`: the delimiter first, then the other direct members in ascending tag order (§2.4);
  - required members: ascending, the order the base's per-message required pool had (§2.4).

  The clash checks build sorted-unique copies with the shared helper and compare those. Two reasons the stores are
  not sorted: `canonical_dump` joins each store's members in stored order, so a sorted store would move R-W2-12's
  first literal at the commit it exists to witness (§2.6 item 9); and `SectionGroupSink::record` takes a section
  record's delimiter from `members.front()`, so a sorted member vector there would make every section record's
  delimiter its lowest-tag member (the defect `build_table_view`'s delimiter comment records for FIX44 453).
- **Message keys: `flush_group_ctx_delims`.** The sort becomes `std::ranges::stable_sort` (so the kept capture is
  the first in expansion order even where it does not matter), and the adjacent check flags a clash when equal
  keys differ in `full_path` (today's clamp clash) **or** in the canonical definition (new). Its return grows from
  the offending `no_tag` to `{kind, no_tag, …}` so each loader keeps throwing its own type with a message naming
  the kind (FR-006c's rule): `xml_parse_error` / `orchestra_parse_error`, as the clamp clash does. `finalize`'
  "agree by construction" comment is rewritten to the condition.
- **Section keys: `SectionGroupSink`.** `record` takes the members as walked (emission order, so the delimiter
  stays the first emission at the group's level, never the front of a re-ordered vector) and the required set, and
  builds canonical copies of the kept and the new record only when the key is already held (R-W2-43 (d)). On an existing key with
  a different canonical definition it records a clash, and `flush` reports it the same way. Header-before-trailer
  first-wins stays for equal definitions.
- **The section walks' required plumbing is new (v0.7; analyze C3).** Neither walk carries a required scope today
  (read: both `collect_section_groups` lambdas take `(self, node, level)`). W2 adds one parameter, `bool scope`, to both
  lambdas, one plumbing change that also carries R-W2-21's check below. *(R-W2-43 (b):* every call passed `true`, so the
  parameter is gone and a bit is `own`; the component and group protocols are `SectionWalk::component` and
  `SectionWalk::group`, which both loaders call with a walk callback, in the order below. Read `scope` here as
  `true`.*)*
  - a field, or a nested group's count tag, emitted at an open group's level gets the bit `own && scope`, where `own`
    is its `required="Y"` / `presence="required"` (for a count tag, the group reference's own value);
  - a component reference walks its definition with `scope && own(reference)` (v0.8: the first walk runs at
    `scope = true` and ANDs `scope && own(reference)` into the appended range afterwards, the same bits, so the range
    can be cached for the replay below);
  - at each group boundary the walk of the group's interior starts at `scope = true`, not at the reference's value, so
    the members' bits form the definition's *intrinsic* required set; the record's required set is computed at record
    time as `greq ? intrinsic : ∅`, where `greq` is the group reference's own `required=` / `presence`;
  - the section's own level (`level == nullptr`) carries no bits.

  That is the loaders' predicate (`req && group_scope_component_required`, the scope reset to `greq` at the boundary and
  ANDed with each `componentRef` inside it, 081 D-3; read in both `expand_field_list`s): ANDing `greq` once at the
  boundary or into every member gives the same bit. The split exists so the walk holds the intrinsic set, which the
  check below needs.
- **A section key reached twice by one group definition (v0.7; R-W2-21, analyze C1).** `SectionWalk::enter` answers
  `false` both for a definition on the current walk (a cycle) and for one already visited at this `path` (the dedup,
  `visited_.emplace(def, path)`). So a `fixr:group` that 1024 references with `presence="required"` and 1025 references
  without, both at path `[]`, is walked once, at the first reference; the second never reaches `record`, and the sink's
  comparison cannot see its required set. R-W2-21: the clash is detected at the reference, without walking the
  definition twice.
  - `SectionWalk` keeps, per visited group `(def, path)`, the first reference's `greq` and whether the definition's
    intrinsic required set is non-empty; since R-W2-43 (d) that flag is the entry itself (`group_refs_` holds one only
    for a non-empty intrinsic set). It is written when that first walk records. No later reference at the same
    `path` can come earlier: a reference inside the definition's own walk is at a longer `path`, and is on the current
    walk anyway.
  - `enter`'s two `false` answers are told apart (a three-way result: entered, on the current walk, visited). Only
    "visited" at a group reference runs the check; never "on the current walk". "Visited" at a component reference
    runs the replay below (v0.8), never the check.
  - **Call sites, in both loaders' section walks.** The XML `<group>` branch of `LoaderState::collect_section_groups`
    passes the group node's own `required=` to the group form of `enter`; the `fixr:groupRef` branch of
    `OrchestraLoaderState::collect_section_groups` passes the reference's `presence` (both through
    `SectionWalk::group`, R-W2-43 (b), which records the group itself). The component branches use the three-way result for the
    replay (v0.8) and never run the check; the Orchestra walk's 1024 / 1025 root entries use the plain form.
  - **The check:** the later reference's `greq` differs from the stored one AND the stored intrinsic set is non-empty.
    Then the two references give different required sets at one key (`∅` and the intrinsic set), and the walk records
    a definition clash in the sink at that key (`path`, the count tag), the clash kind `record` records for two
    definitions; `flush` reports it the same way, so each loader throws its own type naming the kind (FR-006c's rule).
    One reporting path.
  - A different `greq` over an empty intrinsic set gives `∅` twice: equal definitions, which load (the false-positive
    arm). Comparing the raw `presence` values instead would refuse them; §2.6 item 6c's control pins that.
  - **XML: the check cannot fire, by construction.** The XML boundary scope is the `<group>` element's own `required=`
    (read: `LoaderState::expand_field_list` resets `group_scope_component_required` to `greq`, read from the `<group>`
    node), and an XML group definition is that node, so one definition carries one `greq`. XML reaches one `<group>`
    node twice at one path only through a `<component>` referenced twice there, which the component's replay answers
    without entering the group again (v0.8), and a component reference's `required=` is discarded at the group boundary. Two distinct `<group>`
    nodes with one count tag at one key are two definitions, which `record`'s comparison catches (`seed_665s_req.xml`).
    The check sits in the shared `SectionWalk` and runs in both walks; XML's cell is a control (§2.6 item 6c).
- **A component met again at one path: the replay (v0.8; R-W2-24, R-W2-22).**
  - **The premise (read).** `SectionWalk::enter` keys `visited_` by `(definition, path)` alone, and both
    `collect_section_groups`' component branches skip a definition `enter` refuses. A group's interior is walked at
    the parent path plus its count tag, so two distinct group definitions sharing a count tag at one parent path share
    that key for every component they reference. The first walk emits the component's tags into the first group's
    member list; the second group's walk skips the component, so its member list lacks those tags, or is empty, and
    `record` drops an empty record. One group referencing a component twice at one path keeps the first reference's
    bits for that component's members. Both `expand_field_list`s recurse on every component reference with no visited
    set, so every message capture holds every member and the union of the references' required pairs.
  - **What observes it, and when.** At `43b56978` nothing does: the sink keeps the first record per key and the first
    walk is complete. Once D-665-2's sink comparison and the `scope` plumbing exist (P6a), it is a false clash when the
    two definitions are equal (the second record is truncated), a missed clash when the second record is empty, and a
    section required set that lacks members the capture of the same header group has (XML: every message expands the
    header).
  - *(Superseded in part 2026-12-31 by `.specify/650-676-677-loader-guards.md` §4, fix 1 (fixpp#650): the projection is cached per
    definition, not per `(definition, path)`, and none is stored at a section's own level. The rest of this bullet holds.)*
  - **The mechanism, in the shared `SectionWalk`, called from both loaders' component branches.** `SectionWalk` caches,
    per visited component `(definition, path)`, that definition's direct-level projection: the `(tag, intrinsic bit)`
    sequence its first walk appended to the level (its fields, the count tags of groups inside it, and the projections
    of components inside it, walked or replayed). On the first walk the branch records the level's size, walks the
    definition with `scope = true`, copies the appended range into the cache, and then ANDs the reference's scope
    (`scope && own(reference)`) into each bit of that range. At a later reference that `enter` answers "visited", the
    branch appends the cached projection to the CURRENT level, each bit ANDed with that reference's scope, and walks
    nothing. It always replays: no branch asks whether the level is the one the first walk wrote (the census's
    accumulator test only chooses the axis a replay counts on, §A.0). "On the current walk" stays a skip, which ends a
    cycle; a projection is cached only once its walk has completed.
  - **R-W2-24.** Each group definition's member list holds the component's tags in emission order, as the message
    capture does. Equal definitions compare equal and load. A definition that differs is refused by the sink's
    comparison, including one whose only member is the component (the empty arm). A replay that is the first emission
    at a level is the record's delimiter, as in the message expansion.
  - **R-W2-22.** A tag's required bit at record time is the OR over its emissions at that level, so one group
    referencing a component optional-first then required, or the reverse, records the union, as both
    `expand_field_list`s' per-emission `(no_tag, tag)` pairs give. The record-time rule `greq ? intrinsic : ∅` is
    unchanged: the intrinsic set is the tags with any set bit.
  - **What the replay does not do.** It re-makes no nested record: a group inside the component has the same key (the
    path plus its count tag), recorded by the first walk. It does not touch R-W2-21's check: a group reference inside
    a replayed component is the same reference node, with the same `greq`, and a replay enters no group. `level` is
    null only at a section's own level (path `[]`) and non-null at every longer path, so one cache entry never mixes
    the two; at path `[]` a replay appends nothing.
  - **Reach.** Census `665S_COMPREF` (the union adds a required bit) and `665S_COMPACC` (a replay into a second group
    definition's list) count the shapes; both are zero on every shipped dictionary (§A.3), so the replay changes no
    shipped section record.
- **The record stores.** `group_record` gains `required` (R-W2-2), filled by `add_occurrence_group` (from the
  capture) and `add_section_group` (from the sink), and `wire_group_resolution` / `wire_group_def` gain a
  `required` span returned from the same selected record as the delimiter and members. Three sites, one
  definition compared as sets: the arm-1 record, the `group_ctx_` entry and the section record at one key cannot
  disagree on required members (Opus C-2's third site).
- **The false-positive arm is the load-bearing one** (brain `components/dictionary.md`, "Group context keys";
  failure class 7): a group reached twice at one key with the same canonical definition (one component used in the
  header and the body; one component used twice in a body at the same level; two occurrences whose members differ
  only in order or repeats) must still load, in both loaders.
- **Branches no fixture reaches (R-W2-31 item 3).** Each is kept for the condition it names. No cell can reach it, so
  none is counted as covered, and a coverage run reports each as unexecuted:
  - *(Superseded in part 2026-12-31 by `.specify/650-676-677-loader-guards.md` §4, fix 1 (fixpp#650): the projection is keyed by the
    definition. The branch stays unreachable for the same reason.)*
    `SectionWalk::replay` finding no cached projection for a visited component `(def, path)` (P6b): the projection is
    cached when the walk that entered the component at that path returns, and "visited" at that path is answered
    only after that return. The lookup's end check stays as the map's guard;
  - `SectionWalk::component` answered "on the current walk" (P6b's `case`, in both loaders until R-W2-43 (b); before P6b it shared the
    `continue` with "visited"): a definition on the current walk is a component cycle, and each loader's `finalize`
    expands every declared component and group definition with `expand_field_list`, which has no cycle guard
    (fixpp#650), before `collect_section_groups` runs, so a load with such a cycle ends before the walk. It becomes
    reachable from a loader once that expansion refuses or skips a cycle. Re-derive: the order of the
    `expand_field_list` loops and the `collect_section_groups` call in each `finalize`. `SectionWalk::enter`'s own
    cell (`RegistrationRecords100.SectionWalk_Enter_RefusesOnPathAndVisited`) reaches the answer directly.

  Gone since R-W2-43: the `scope` parameter's `false` value (b); `describe_group_ctx_clash`'s post-switch return,
  folded into `throw_group_ctx_clash` (d). Reachable since R-W2-43 (d): `enter_group` finding no `group_refs_` entry
  for a visited group, which now means an empty intrinsic set; §2.6 item 6c.1 witnesses it.

### 2.6 Tests (RED first)

In `tests/dictionary/loader_disposition_test.cpp` (`dictionary_pure_tests`, labels include `dictionary;100`).
**The `w2` label (v0.7; analyze C7):** W2 appends `w2` to EVERY ctest entry whose sources W2 edits, not only this one,
re-derived from the diff (`git diff --name-only origin/main..HEAD -- tests` mapped to entries as in §12 item 2), each
appended after the entry's last LABELS setter in its own CMake file, the end-of-file APPEND pattern 103 used in
`tests/dictionary/CMakeLists.txt`. The selector is `-L '^w2$'` (`-L` is a regular expression, so a bare `w2` would also
match any later label containing it). Known positive: `ctest -N -L '^w2$'` lists `wire_dict_tests`, `capi_pure_tests` and
the alloc-gate entries as well as `dictionary_pure_tests`; a run listing one entry is not this recipe.

1. **RED, bullet 2 (shape C):** a custom XML whose message `M` reaches `NoB` under `NoA` with `{X610}` and
   under `NoZ` with `{Y620}` (the `seed_div.xml` header shape moved into the body). Assert
   `tv.group_member_tags("M", {NoA}, NoB) == {X610}` and `({NoZ}, NoB) == {Y620}`, and the same through
   `group_first_field`. RED on the base whichever capture survives: one key holds the union and the other
   misses `group_ctx_`. Orchestra twin.
2. **RED, bullet 1:** `M` reaches `NoN` (same definition) under `P1` and under `P2`. Assert `NoN` is a
   member of both `P1`'s and `P2`'s `group_ctx_` set, and a parsed `M` frame reads `P2`'s instance through
   its nested `NoN`. RED on the base for exactly one parent, whichever survives. Orchestra twin.
3. **RED, the FR-023 sweep (C10, Opus N-1):** the shape in §2.4 (`P` at the root with no nested group, and
   `Q{…, P{X, N{Z}}}`), in both declaration orders (root `P` first; nested `P` first), both loaders: it loads,
   and `N` reads under `[Q, P]`. The base result is recorded per lane and per order (the survivor, and so which
   order is RED on the base, depends on the standard library until D-685-1). An order that is green on every lane
   on the base is kept as a labelled regression pin, not counted as a RED.
4. **RED, N5-1:** the `seed_div.xml` body/trailer `NoT` shape: `EXPECT_THROW(…, xml_parse_error)`; the
   message names `NoT` and the message type. Loads on the base. Orchestra twin (`orchestra_parse_error`).
5. **RED, required-only (Codex C-2/C-5):** the same key reached twice with equal delimiter and members and
   different required sets: XML `NoT` in the body (`T2` optional) and the trailer (`T2` required) (census seed
   `seed_req_samekey.xml`); Orchestra: one group referenced twice at the message root, once directly with
   `presence="required"` and once through a body component without, with 1024 and 1025 not referencing it, so only
   the message check sees the key twice (the census seed `seed_orch_req.xml` also clashes at its section reference,
   R-W2-21, and is not this cell's fixture). Refused. Loads on the base.
6. **RED, section key (the sink's comparison):** an Orchestra repository whose components 1024 and 1025 both `groupRef`
   one numInGroup with different first members, and no message referencing either: refused. Its required-only twin is
   two group definitions with one numInGroup and equal members, one member required in one definition only, 1024
   referencing one and 1025 the other, both `presence="required"` (`seed_orch_665s_req.xml`'s shape; v0.7: one
   definition referenced twice is item 6b's shape, which the sink never sees): refused too. Both load on the base. No
   message expands the sections, so only the section check can turn these RED (the isolation Opus N-6 asks for). (The
   XML twin needs a message-free dictionary; included if the XML loader accepts one: the cell's first job is to check.)
6b. **RED, one definition referenced twice at a section key (v0.7; R-W2-21):** an Orchestra repository whose 1024
   references one group `presence="required"` and whose 1025 references the same group without, the group holding a
   member that is `presence="required"` in its own right, and whose messages reference neither 1024, 1025 nor the group
   (`seed_orch_req_ref.xml`'s shape, inlined in the cell by §5.5's fixture rule, with every tag declared in
   `<fixr:fields>`: the census seeds declare none, and both section walks skip a tag their field maps lack
   (`fields_by_tag_`, `by_name_`), so a verbatim seed would drop the group and 6c would load for the wrong reason).
   Refused with the definition-clash kind
   (`orchestra_parse_error` naming it), in both orders (the required reference first, and the optional one first).
   Loads on the base (the dedup skips the second reference; the cell's first job is to confirm it). Only the
   reference-time check can turn it RED: no message capture holds the key, and the sink receives one record.
6c. **Controls for 6b (v0.7; the false-positive arm), each must load:**
   1. Orchestra: 6b's shape with no member required in its own right (`seed_orch_req_ref_ctl.xml`, tags declared as in
      6b): the two references differ in `presence` and give `∅` twice. Its known positive is item 8's raw-`presence`
      arm, which turns it RED only if the fixture reaches the check.
   2. XML (6b's XML twin cannot be built, §2.5): one `<component>` holding `<group name="NoT" required="Y">` with a
      member `required="Y"`, referenced from `<header>` with `required="Y"` and from `<trailer>` with `required="N"`:
      one definition, one `greq`, one required set. It pins that a component reference's `required=` does not enter
      the comparison.
6d. **RED, a component met again by a second group definition at one section key (v0.8; R-W2-24).** Each fixture
   is the census seed's shape inlined with every tag declared (§5.5's fixture rule); each asserts through
   `table_view_test_access`.
   1. XML (`seed_665s_compacc.xml`): `<header>` and `<trailer>` each hold `<group name="NoT">{T0, <component C>}`,
      `C` = `{T1}`, and a message `M`. It loads, and the section record at `([], NoT)` has delimiter `T0` and members
      `{T0, T1}`. On P6a it is refused (the trailer's record is `[T0]`).
   2. Orchestra (`seed_orch_665s_compacc.xml`): 1024 references group 5 and 1025 group 6, both numInGroup 603 =
      `{610, componentRef 9}`, component 9 = `{611}`, and no message references 1024, 1025 or either group. It loads,
      and the section record at `([], 603)` has members `{610, 611}`. On P6a it is refused.
   3. Orchestra, the empty arm (`seed_orch_665s_compacc_empty.xml`): group 6 is `{componentRef 9}` only. It is
      refused with the definition-clash kind (`orchestra_parse_error` naming it). On P6a it loads: the second record
      is empty and `record` drops it. The XML twin (the scoped re-review's P3): a dictionary with `<messages/>`,
      `<header>` `NoT = {T0, <component C>}` and `<trailer>` `NoT = {<component C>}`. The XML loader accepts a
      message-free dictionary (item 6's XML twin), so no message capture holds the key and only the sink's comparison
      can refuse it. Refused with the definition-clash kind (`xml_parse_error` naming it); on P6a it loads.
6e. **RED and pin, a component referenced twice inside one section group (v0.8; R-W2-22).**
   1. XML (`seed_665s_compref.xml`, which declares its tags): a header group `NoT` (`required="Y"`) referencing
      component `C` `required="N"` first, then `required="Y"`, `C` = `{T1 required="Y"}`. The section record at
      `([], NoT)` has required set `{T1}`, equal to the required set of the same header group's message capture
      (`occurrence_records_` at `(M, [], NoT)`). On P6a it is `∅`. RED.
   2. Orchestra (`seed_orch_665s_compref.xml`, tags declared): the required set at `([], 603)` is `{611}`. RED.
   3. The reverse order, one pin per loader: the same fixtures with the two references swapped (required first). The
      required set is `{T1}` / `{611}`, already on P6a, so it is a pin; item 8's overwrite arm is its known positive.
7. **Controls (false-positive arm), both loaders:** a group reached twice at one key with the same canonical
   definition loads; so do two occurrences whose members differ only in order or repeats (Opus N-12); all ten
   shipped dictionaries load (the existing `LoaderDisposition` all-dictionaries cell).
8. **Per-half mutation arms (Gate B evidence, Opus N-6; v0.7 adds the third half and the raw-`presence` arm):**
   delete D-665-2's message check and re-run: cells 4 and 5 go RED (load) and 6 and 6b stay green; delete the sink's
   comparison: 6 goes RED and 4, 5 and 6b stay green; delete R-W2-21's reference-time check: 6b goes RED (loads, both
   orders) and 4, 5 and 6 stay green; make the check compare the references' raw `presence` (drop the intrinsic-set
   test): 6c.1 goes RED (refused) and 6b stays green. v0.8 adds two arms. Delete the replay (a "visited" component
   reference skipped again): 6d.1–6d.3, 6e.1 and 6e.2 go RED; 6e.3, 4, 5, 6 and 6b stay green. Make the replay
   overwrite the bits of tags already in the level instead of OR-ing them (the last emission wins): 6e.3 goes RED and
   6e.1, 6e.2 stay green. A half whose deletion leaves its own cell green is not pinned.
   **Anchors since R-W2-43** (all in `src/dictionary/dictionary_internal.hpp`): the sink's comparison is the
   `make_canonical_group_def(…) != make_canonical_group_def(…)` test in `SectionGroupSink::record`; the reference check
   is the `it->second != greq` test in `SectionWalk::enter_group`; the raw-`presence` arm emplaces the `group_refs_`
   entry whatever the intrinsic set; the replay is `SectionWalk::replay`. Two further arms: `and_scope` called with
   `true`, and `replay` pushing `e.required` alone, each turns
   `LoaderDisposition.W2SectionComponentTwiceBothOptionalRequiredSetEmpty*` RED.
9. **The shipped stores, seen by an instrument that can see them (Opus N-2; R-W2-12).**
   `W17NoArgument.CanonicalDumpHash` (`tests/dictionary/test_099_fixt_framing_table_view.cpp`,
   `dictionary_099_tests`) hashes `canonical_dump` of every shipped dictionary's `table_view` against a literal.
   `canonical_dump` does not emit `ctx_key_bits_`, `occurrence_records_`, `section_records_` or `defined_tags_`
   (read: the function's body, against `tests/support/table_view_test_access.hpp`, which exposes all four), so it
   cannot see the stores W2 changes. The plan:
   1. W2's first commit, before any library change, extends `canonical_dump` with those four stores, each record
      as its pre-W2 projection (delimiter, members in stored order everywhere), and re-derives the literal on the
      unchanged library. The literal's move is then the dump's, not W2's. **Precondition (§2.1; Opus r5 N-6):**
      `ORDER_SAMEKEY` = 0 on every shipped dictionary (§A's census, seeds first), re-run whenever a vendored
      dictionary changes; a non-zero run blocks the literal until that key is dispositioned. `canonical_dump` reads
      only the built `table_view`, which holds each key's survivor, so it cannot itself tell which keys the axis
      reports.
   2. Every later W2 commit keeps that literal green: a move is a finding, not a regeneration. The second dump's
      literals (item 3) were re-derived once, by R-W2-43 (g), which removes `root_scalars` entries and nothing else.
   3. The W2-only data (each record's required set, the record-key bitset, the root-scalar store) is emitted by a
      second dump function with its own literal, established once the stores exist. Names (v0.7; analyze C8):
      `canonical_dump_w2` beside `canonical_dump` in `tests/dictionary/test_099_fixt_framing_table_view.cpp`, and the
      cell `W17NoArgument.CanonicalDumpW2Hash`, a `TEST_P` over the same dictionaries as `CanonicalDumpHash`
      (`dictionary_099_tests`). Since R-W2-43 (g) the `root_scalars` section of every shipped dump is empty, so this
      literal no longer sees the store being filled; §5.5 items 1 and 9 do.
   4. A separate cell, `W17NoArgument.OccurrenceAndContextRecordsAgreeAsSets` (same file and entry; v0.7 name), asserts, at every message key of every shipped dictionary, that `occurrence_records_[k]` and
      `group_ctx_[k]` have the same delimiter and equal member and required SETS: R-W2-6's redundancy as an
      invariant. A set comparison, because the two stores keep different member orders (§2.5).
   5. Known positives, run at implementation and recorded at Gate B: a mutant that drops one member in the new
      registration loop moves the first literal; a mutant that drops one required member in ONE store's fill only
      (the `add_group_required_member_ctx` loop, not `add_occurrence_group`) turns item 4's cell RED. A mutant in the
      shared capture changes both sides alike and cannot.
   6. **Section delimiters (Opus r3 N-1).** A cell, `LoaderDisposition.W2SectionDelimiterIsDeclarationFirst`
      (`tests/dictionary/loader_disposition_test.cpp`, `dictionary_pure_tests`; v0.7 name), asserts, through `table_view_test_access`, that a section
      record's delimiter is its group's declaration-first member, on a custom header group whose declaration-first
      member is not its lowest tag, in both loaders (XML: a `<header>` group; Orchestra: a `groupRef` in component
      1024). A custom fixture, so the shape exists whatever the shipped header groups declare. Known positive: a
      mutant that sorts the member vector before `SectionGroupSink::record` (or takes the delimiter from a sorted
      copy's front) turns it RED.
10. **The validator half** of bullet 4 is §5's cells.
11. **The FR-023 sweep's direct cells** (§2.4, Opus r3 N-2): every hit of §2.4's recipe dispositioned in the verify
    record; `CyclicAncestorRelationIsAViolationNotATruncatedKey` deleted with `group_parent_path`.

---

## 3. fixpp#685 — the per-message de-dup's survivor is unspecified

### 3.1 The premise at `43b56978` (read; run)

- `LoaderState::finalize`' `append_run` (`src/dictionary/xml_loader.cpp`) comments "Stable sort by tag …
  dedupe by tag (first-seen wins)" and calls `std::ranges::sort` then `std::ranges::unique`.
  `OrchestraLoaderState::finalize`' `append_run` is the same shape. `std::sort` leaves the order of
  equal keys unspecified, so the survivor is the standard library's choice: deterministic per library and
  input, possibly different across libstdc++, libc++ and MSVC STL, and movable by adding unrelated fields.
- Each occurrence's `FieldRef` carries its own `rule` (the occurrence's own `required` /
  `presence`), `group_no_tag` (innermost enclosing group) and `component_index` (innermost enclosing
  component + 1); `expand_field_list` in both loaders.
- **Readers of the survivor:** `Dictionary::field_ref`, `Dictionary::message_fields`, `build_table_view`
  (valid set, Length+Data pairs, and today `group_ctx_` — §2.1), and codegen
  (`tools/codegen/fixpp-codegen/ir.cpp` reads `dict.message_fields` / `dict.field_ref`;
  `emit_fields.cpp` writes every `FieldRef` member, `component_index` included, into `Fields.hpp`;
  `collect_top_fields` and `emit_messages.cpp`'s `gmm` place a field by its `group_no_tag`, §0 C13).
  Re-derive: `git grep -n -E 'message_fields\(|field_ref\(' -- src tools include`.
- **Reach (run, §A.2–A.3) — this contradicts the batch line ("latent, custom") and the scope pass ("not
  verified").** Shipped `dictionaries/FIX50.xml` reaches the condition: in the legs messages, `LegOptionRatio`
  and `LegPrice` occur twice inside `NoLegs` with the same rule and group but different components
  (`InstrumentLeg` and `LegOrdGrp`), so `field_ref(msg, tag).component_index` is STL-dependent there. The
  runs are far longer than any library's insertion-sort cutoff (§A.2 prints the longest run per dictionary). No
  shipped dictionary has a repeated tag differing in `rule` or `group_no_tag`; each axis reports non-zero
  on its seed.
- **What that reaches:** FIX 5.0 (base) is not a codegen target (`required_scope_census_test.cpp`'s `has_ir`
  column; `CMakeLists.txt`' version list is v42, v44, v50sp2, vt11, plus vlatest), so no generated header
  differs. The runtime `Dictionary::field_ref` / `message_fields` of a loaded `FIX50.xml` does, on
  `component_index` only; `git grep -n component_index -- src include` finds no runtime reader other than
  the loaders. `table_view` carries no component index, so the canonical-dump hash cannot see it.
- L-077-2 states the Orchestra half ("Verified empirically impossible today … the invariant is unguarded"); the
  XML half was never recorded.

### 3.2 FIX documents and QuickFIX

- FIX allows a field in more than one place of a message (a top-level field and a group member, two groups).
- QuickFIX keeps each place's own definition (message-level fields, and a nested `DataDictionary` per group),
  so it has no survivor and loads every such dictionary. fixpp's one-`FieldRef`-per-tag model is its own
  (`[2c §4.1]`); making its survivor deterministic changes no QuickFIX-visible behaviour, and refusing would
  refuse what QuickFIX loads.

### 3.3 Options

| | Option | Outcome |
|---|---|---|
| **A** | **First-seen in expansion order: `std::ranges::stable_sort` in one helper both loaders call** (D-685-1). | **Chosen.** What the comment always said; the same on every library; loads what QuickFIX loads. After D-665-1 the survivor no longer decides group membership, so what is left is `field_ref`'s attributes. |
| B | Fail closed on duplicates that conflict in `rule` or `group_no_tag`. | Rejected: refuses dictionaries QuickFIX loads, and including `component_index` would refuse shipped FIX 5.0. |
| C | Keep every occurrence (a multi-valued `field_ref`). | Rejected for W2: an API and layout change to `Dictionary` and `[2c §4.1]`'s one-row-per-tag contract. |

### 3.4 D-685-1 — the shape

- `detail::dedupe_message_fields(std::vector<FieldRef>&)` in `dictionary_internal.hpp`: `std::ranges::stable_sort`
  by tag, then `std::ranges::unique` by tag (`unique` keeps the first of each run). Both `append_run`s call it,
  so the two loaders cannot drift again.
- The cost is load-time only (`stable_sort` may allocate a buffer of the run's size and falls back to an
  in-place merge when it cannot). `xml_loader_bench` is a `paired` row (§12 item 4).
- L-077-2's "unguarded invariant" becomes a stated rule: the first occurrence's `rule`, `group_no_tag` and
  `component_index` win. Codegen required-ness on the codegen'd versions does not move: the census finds no
  `rule` conflict on any shipped dictionary.

### 3.5 Tests (RED first)

A new file `tests/dictionary/test_w2_dedup_first_seen.cpp` in `dictionary_pure_tests` (pure, single-threaded):

1. **The sweep cell.** For each loader (XML, Orchestra), each declaration order of a tag declared once at top
   level (optional) and once or more inside groups (required), several paddings above every library's
   insertion-sort cutoff and several positions of the duplicate: assert `field_ref(msg, tag)` equals the first
   occurrence in expansion order (rule, group_no_tag, component_index). **Its RED is not guaranteed on any one
   lane** — an unspecified order can coincide with the first — so the cell's first job is a base run per lane
   (clang/libstdc++, gcc/libstdc++, clang/libc++ on `linux-clang-libc++` (v0.7; analyze E5: tier 3 runs the
   `linux-clang-libc++*` lanes, whose `std::sort` differs), and MSVC at its `-k 0` build), recorded at Gate B with which shapes were
   RED. R-W2-29: the sweep keeps every shape it runs, because the shapes RED on the base differ by lane and
   trimming to one lane's set drops shapes RED only on another; each lane's RED set is in the verify record. Until it
   runs, the RED is a reading. **If no shape is RED on the base on any Linux lane**
   (Opus N-13), the cell stays as a regression pin labelled green-on-base in the verify record, the MSVC base run
   is its second chance at a RED, and the RED moves to the helper: a direct cell on
   `detail::dedupe_message_fields` over a run long enough for introsort (many equal-tag `FieldRef`s with distinct
   payloads), asserting the first survives, with a Gate B mutation arm that replaces the helper's
   `stable_sort` by `std::ranges::sort` and must turn it RED on the lane that records it. A green-on-base pin is
   not reported as a RED.
2. **The shipped cell.** On `FIX50.xml`, for each legs message the census lists, `field_ref(msg, LegOptionRatio)` /
   `LegPrice` carry the component index of the first occurrence in expansion order. The oracle is computed in
   the cell from the XML (the first occurrence's enclosing component, then `Dictionary::component(name)`), not
   written as a number. Its base status per lane is recorded the same way.
3. **Tests that read `component_index` today** (re-derive: `git grep -n -E 'component_index|LegOptionRatio|LegPrice' -- tests`):
   no test pins a FIX50 `field_ref` or `message_fields` value. The readers are the 098 comparator
   (`tests/dictionary/dictionary_equivalence.hpp`, `dictionary_equivalence_test.cpp`, and the overlay
   equivalence support), which compares two dictionaries built by the same loader code, so a deterministic
   survivor keeps both sides equal; `tests/codegen/validator_shape_test.cpp` pins `component_index` 0 for a
   field outside any component, which D-685-1 cannot move. All stay green unchanged; a red one is a finding.
4. The census itself is not a test: it is §A, re-run at Gate B.

---

## 4. fixpp#686 — the delimiter guard checks only the first-seen context (L-063-4 leg 1)

### 4.1 The premise at `43b56978` (read; run)

- The guard (`LoaderState::finalize`, "Load-time delimiter guard (072 …)"; `OrchestraLoaderState::finalize`
  has the same block) walks `groups_`, one `GroupDef` per count tag, and throws
  `group_delimiter_collision_error` when `g.first_field_tag == parent.first_field_tag`. Its two inputs come from
  two different "firsts" (Opus C-6):
  - `g.parent_group_no_tag` is set at the tag's FIRST ENCOUNTER in expansion order (`expand_field_list`, "Record
    the GroupRef (deduplicated by no_tag — first-seen wins)");
  - `g.first_field_tag` is projected from `h.group_ctx_delim_pool_` in POOL order (the 083 T028/T029 and T030
    projection loops): messages in `messages_` order, and within a message the records `flush_group_ctx_delims`
    sorted by `group_ctx_delim_less` (no_tag, depth, path).
  So the guard can compare a parent from one occurrence with a child delimiter from another, and refuse a dictionary
  in which no co-occurring pair collides: message `M` reaches `P{X1, N{Z}}` first and `Q{W, N{X1}}` later, with
  `Q < P` numerically; `N`'s pool-first record is the one under `Q` (delimiter `X1`), its first-encounter parent is
  `P` (delimiter `X1`), and the load throws. That is a spurious refusal of a loadable dictionary, failure class 7's
  shape. v0.1's census axis `686firstseen` took both inputs from the first encounter, so it could not see this
  shape (run: `686firstseen_old` is zero on the seed above while `686pool`, the loader's model, is non-zero).
- The splitter is `OffsetTable::group_slices_status`' flat `is_boundary`
  (`k == group_end || (k > first && entries_[k].tag == delim)`) over the root's flat `entries_` in
  `[first, group_end)`. `consume_group_extent` makes that extent nesting-aware, so it contains every descendant
  entry, and the flat split therefore breaks at ANY descendant whose tag equals the group's delimiter, not only a
  child's (Opus N-3). Wire trace, `P{X1, N{Y, M{X1}}}` and `P=1|X1=a|N=1|Y=b|M=1|X1=c`: the validator's
  `consume_group` recurses `P → N → M`, consumes `X1=c` as `M`'s delimiter and counts one `P` instance; the read's
  flat split of `P` breaks at `X1=c` and returns two. A silent mis-split the validator accepts.
- So: a count tag `N` whose first-seen context is safe, nested in another message under `Q` whose delimiter equals
  `N`'s there, loads, and `Q`'s instances are mis-split; a grandparent collision loads and mis-splits the
  grandparent; and the guard can fire on a pair that never co-occurs. A hand-built `table_view` reaches the same
  splitter with no loader (072 FR-005a; R-W2-3).
- **Reach (run, §A.2–A.3, census v3):** no occurrence in any shipped dictionary has a delimiter equal to its
  immediate parent's or to a further ancestor's, in a message expansion (`686any`, `686anc`) or in a section walk
  (`686sec`, `686sec_anc`, both scripts; v0.2 cited a parent-only Orchestra axis for this, which could not see a
  section ancestor: Codex r2 1), and the 072 guard as the loader runs it fires on none (`686pool`). Each axis
  reported non-zero on its seed in the same run; `seed_orch_686sec_anc.xml` is non-zero on `686sec_anc` and zero on
  `686sec`, so the ancestor axis is seen apart from the parent one. Two structural facts agree with those zeros and
  do not rest on the model: every XML message expands `<header>` and `<trailer>` (`LoaderState::finalize`), so in
  an XML dictionary with a message every section group is also a message capture and `686anc` already walks its
  chain; and in FIX Latest, a section ancestor chain needs at least two section keys, which `w2_orch_census_v3.py`
  prints as `section_keys` on every run (Opus r2 read one). So the widened guard refuses no shipped
  dictionary, and deleting the 072 block lifts no shipped refusal.

### 4.2 FIX documents and QuickFIX

A nested group whose first field equals an enclosing group's first field has no unique flat parse (083's two
synthetic dialects, `tests/wire/typed_read_split_agreement_test.cpp`); QuickFIX parses such a frame by its nested
`DataDictionary` and has no load guard. Refusing at load is fixpp's existing (072) deviation, recorded in
L-063-4. W2 applies it to every occurrence and every ancestor, which is the same deviation at full width; the
ancestor width is a further step from QuickFIX and gets its own line in `B-686-1`.

### 4.3 Options

| | Option | Outcome |
|---|---|---|
| **A** | **The guard over every per-occurrence record against every ancestor occurrence** (D-686-1). | **Chosen.** Every pair the flat splitter can confuse is checked, in both loaders and every overlay (an overlay merges into the document that `build_handle_from_doc` loads, so it reaches `finalize`: read in both loaders' `load_with_overlay` paths). |
| A′ | The same, immediate parent only (v0.1). | Rejected (R-W2-8): it leaves the grandparent mis-split of §4.1 loading, and v0.1's own control (a grandparent-equal delimiter "loads") would have pinned the defect. |
| B | A nesting-aware splitter. | Rejected (083's measurement, L-063-4): it breaks the 485-context shape where the outer delimiter is a nested count tag. |
| C | Also check a hand-built `table_view` at `table_view_builder`'s build. | Rejected (R-W2-3): the build is non-throwing and a hand-built table is caller-validated by contract; FR-005a stays in L-063-4. |

### 4.4 D-686-1 — the shape (R-W2-4 applied)

- *(Superseded 2026-12-31 by `.specify/650-676-677-loader-guards.md` §3 and §4, fix 2 (fixpp#763, fixpp#650), for the message side: the
  ancestors are tested when the group closes, in `close_group`, against the delimiters of the groups still open, and every direct
  member is tested, not only the delimiter. `flush_group_ctx_delims` reports the result at the same point as before.)*
- **Message occurrences:** in `flush_group_ctx_delims`, before the de-dup, each capture with a non-empty
  `full_path` is checked against the capture of each ancestor occurrence its `full_path` names (for ancestor
  `full_path[i]`: the capture with that `no_tag` and path `full_path[0..i)`, in the same message): an equal
  delimiter is a collision. The unclamped `full_path` is used, so the check holds past `kMaxGroupContextDepth`.
- *(Superseded in part 2027-01-01 by `.specify/650-676-677-loader-guards.md` §3 (fixpp#763, fixpp#650): every direct
  member is tested, not only the delimiter, and `flush` looks no ancestor up. The chains are ordered, so it keeps the
  enclosing records of the current chain on a stack. Every ancestor is still tested, on the unclamped path.)*
- **Section occurrences:** `SectionGroupSink` checks each nested section record against each enclosing section
  record on its unclamped path the same way: every ancestor, not the parent alone (§4.5 item 3b is the cell only the
  ancestor loop can turn RED). **Where the check runs (v0.7; analyze C2):** both walks call `w.sink.record(w.path, …)`
  after the recursion, so a nested record reaches the sink before its ancestors, and the sink stores only the clamped
  key. So `record` also keeps each record's unclamped `(path, no_tag)` and delimiter (a sink-private map, built at
  load), and the ancestor check runs in `flush`, once every record is in: for a record with unclamped path `p`, the
  ancestor at depth `i` is the record at unclamped `(p[0..i), p[i])`. The map is keyed by the unclamped pair, so the
  lookup does not depend on which record first-wins kept at a clamped key; first-wins for the stored records is
  unchanged.
- The result kind joins D-665-2's `{kind, …}`; both loaders throw `group_delimiter_collision_error::make(no_tag,
  delimiter, ancestor)`, as their 072 blocks do today.
- **The 072 first-seen block is deleted** in both `finalize`s (R-W2-4). Every pair it could rightly refuse
  co-occurs and is checked above; what it adds is only the spurious case. Its comment and the pool-projection
  comment that says the guard reads `first_field_tag` ("WRITE ORDER IS LOAD-BEARING") are rewritten to the
  projection's remaining reader (the bare `group_first_field(no_tag)` store).
- *(Superseded by `.specify/650-676-677-loader-guards.md` (fixpp#650): the message-side lookup is gone since 2026-12-31
  (§4, fix 2) and the sink's since 2027-01-01 (§3), each with its `!= end` check. The next bullet is history.)*
- **Branches no fixture reaches (P7), each a condition:** the message-side ancestor lookup finding no capture, and the
  sink's finding no record at a chain prefix. An enclosing occurrence emits the nested group's count tag at its own
  level, so it has a first emission (a message capture) or a non-empty member list (a section record) whenever a
  nested occurrence is recorded under it. The `!= end` checks stay as the lookups' guards. Re-derive: the
  `capture_first_emission` / `capture_member_emission` calls beside each nested group's count-tag push in both
  `expand_field_list`s, and `SectionWalk::add` before each nested group's walk in both `collect_section_groups`.
- *(Superseded 2026-12-31 by `.specify/650-676-677-loader-guards.md` §3 (fixpp#763, `B-763-1`): now refused at load.)*
- **Not covered, recorded (Opus N-3 item 3):** a non-delimiter descendant MEMBER equal to an ancestor's delimiter
  also breaks the flat split. It stays L-062-3's census-only residual and is named in `B-686-1`, so the row is not
  read as "every collision is guarded".

### 4.5 Tests (RED first)

In `tests/dictionary/loader_disposition_test.cpp`:

1. **RED, parent:** message `A`: group `P{P1, N{X1}}`; message `B`: group `Q{X1, N{X1}}` (census seed
   `seed_686.xml`). `EXPECT_THROW(…, group_delimiter_collision_error)`. **Its first job is to confirm the base
   loads it** (`686pool` is zero on the seed); if the base refuses, the premise is wrong and the cell is
   re-designed. Orchestra twin.
2. **RED, ancestor:** `P{X1, N{Y, M{X1}}}` (`seed_686anc.xml`; the Orchestra twin is a repository holding only
   the shape of `seed_orch_686.xml`'s message `A`). Refused. Loads on the base.
3. **RED, section, isolated (Opus N-6):** an Orchestra repository whose messages reference neither 1024 nor 1025,
   with a header section group `P{X1, N{X1}}`. No message capture holds the pair, so only the section check can
   turn it RED. Refused. Loads on the base (read: the 072 block walks `groups_`, which `collect_section_groups` does not
   write; the cell's first job is to confirm it). **XML twin (added in P7, the isolation of item 3b's R-W2-32 twin):** a dictionary with
   `<messages/>` whose header holds `P{X1, N{X1}}`. Refused. Loads on the base.
3b. **RED, section ancestor, isolated (Codex r2 1):** an Orchestra repository whose messages reference neither 1024
   nor 1025, with a header section group `P{X1, N{Y, M{X1}}}` (`seed_orch_686sec_anc.xml`, verbatim in §A.2): `M`'s
   delimiter equals its grandparent's and not its parent's, and no message capture holds the chain, so only the sink's
   ancestor iteration can turn it RED. Refused. Loads on the base (the 072 block walks `groups_`, which the section
   walk does not write; the cell's first job is to confirm it). **XML twin (R-W2-32):** a dictionary with
   `<messages/>` whose header holds the same chain. The XML loader accepts a message-free dictionary (§2.6 item 6's
   and item 6d.3's XML twins load one to the section walk), so no message capture holds the chain and only the sink's
   ancestor iteration can turn it RED. Refused. Loads on the base. `seed_686sec.xml` (which has a message) stays
   census-only.
4. **RED, the R-W2-4 deletion witness (Codex C-6, Opus C-6):** the §4.1 pool-order shape (`seed_686pool.xml`;
   the Orchestra twin is a repository holding only the shape of `seed_orch_686.xml`'s message `M`). Each cell is its
   own dictionary: the census seeds combine shapes and stay census-only. It must throw on the base and load after the fix, both loaders.
   `N` has two definitions at two paths here, so the cell also exercises D-665-1. If it does not throw on the
   base, the model of §4.1 is wrong and the cell is re-designed, not kept.
5. **Controls (false-positive arm):** a nested delimiter equal to a SIBLING's delimiter loads (a sibling's
   entries lie outside the other sibling's extent); all ten shipped dictionaries load. v0.1's grandparent control
   is dropped: it pinned the defect (Opus N-3).
6. **Per-half mutation arms (Gate B evidence, Opus N-6, Codex r2 1):** delete the message-side check: cells 1 and 2
   fail (they load) and cells 3 and 3b still pass; delete the section-side check: cells 3 and 3b fail and cells 1 and 2
   still pass; reduce the sink's loop to the immediate parent only: cell 3b fails and cell 3 still passes; reduce the
   message-side loop to the immediate parent only: cell 2 fails and cell 1 still passes; restore the 072 block: cell 4
   fails. A half whose deletion leaves its own cell passing is not pinned.
7. **Hand-built:** `TypedReadSplitAgreement.OutOfScopeWireProbesUnchanged` and the 072 census cells
   (`reused_tag_census_test.cpp`'s `NestedGroupDelimiterCensus`) stay green unchanged.

---

## 5. fixpp#666 — the validator falls back to the bare store on a context miss

### 5.1 The premise at `43b56978` (read)

- `dictionary_driven_validator` (`include/fixpp/wire/validator.hpp`), Step 3:
  `validate_group_level` treats an entry as a group when
  `dict_.group_first_field(msg_type, parent_path, tag) != 0`; `consume_group` takes its delimiter from the same
  call, its members from `group_member_tags(msg_type, parent_path, no_tag)`, its required members from
  `group_required_members(msg_type, parent_path, no_tag)`, and both nested probes
  (`delim_opens_nested_group` and the member loop's query-before-push) from `group_first_field(…, child_path, …)`.
  Re-derive the sites: `git grep -n -E 'dict_\.group_(first_field|member_tags|required_members)\(' -- include/fixpp/wire/validator.hpp`.
- Each of those `table_view` overloads answers `group_ctx_` and, on a miss, the bare first-seen store
  (`include/fixpp/dict/table_view.hpp`, the DUAL-STORE INVARIANT note). They do not read the arm-1 occurrence
  records or the section records that 100 added for the read.
- The read asks `table_view::wire_group_resolve` (through `dict_hooks::for_table_view`' registration
  resolver): `registered` from `group_ctx_`, then the occurrence record, then the section record, then the
  bare-only arm; the definition from the same walk.
- **So the two disagree** where the read does not register a count tag that the bare store knows: a scalar
  reuse (the reused tag holding `n > 0`, `kScalarReuseXml`'s `V2`), an arm-1 or section key whose
  definition differs from the bare one, and **a count tag appearing at a level where it is not registered —
  which shipped dictionaries reach**: FIX 4.4 `D` with `802=2|523=x` at the root, outside any `453` (read).
  Today the bare fallback walks 802 as a group and rejects on the count; the read answers "not a group"
  (B-100-3). **The scope pass put #666's reach at custom dictionaries and hand-built tables; it is wider.**

- **What a record without a bit returns.** The record stores do not set `group_bit` or `ctx_key_bit` (the comment
  above `add_occurrence_group`: "Neither sets `group_bit` or the 'has a context key' bitset"), and
  `group_registered`'s comment says the record stores are probed without the pre-filter "so a record cannot be
  hidden by it". `wire_group_resolve` probes them whenever `!registered || !def`, so today it builds a query and
  makes two hash probes for every tag it is asked about, group or not (Opus N-4); its `!has_group_bit` branch
  returns `registered` with an empty definition, for a record whose count tag has no `group_bit`.
- **Order of the steps (read, `dictionary_driven_validator::validate`):** Step 1 (`check_fields` over
  `valid_tags_for(msg_type)`, message-wide) rejects a tag the message does not declare anywhere before Step 3
  runs, so Step 3 sees only tags the message declares at some level.

### 5.2 FIX documents and QuickFIX

- QuickFIX validates a group through the same `getGroup(msgType, field)` definition its parser used, per
  occurrence, so its validator and parser cannot disagree.
- A field outside the message level it is defined at is not a field of that level: QuickFIX's
  `checkIsInMessage` throws `TagNotDefinedForMessage` when `!isMsgField(msgType, tag)` (read in
  `reference-engines/quickfix-cpp/src/C++/DataDictionary.h`), SessionRejectReason 2. A NumInGroup tag outside its
  group is one such field. A scalar reuse declared at that level is an ordinary field and passes. When a
  non-member follows a group instance, QuickFIX's parser ends the group there and the field is read at the
  enclosing level.
- **What fixpp still accepts and QuickFIX rejects (Opus N-11, pre-existing, not W2's).** A NON-count scalar at a
  level that does not declare it (for example `523=x` at the root of a FIX 4.4 `D`) still passes: Step 1's valid
  set is message-wide, and a non-member ends an instance without a reject. R-W2-1 changes only count tags.
  Recorded in `B-666-1` as a residual.

### 5.3 D-666-1 — the shape

- **The resolver, with a pre-filter by construction (R-W2-9).** `table_view` gains a third private bitset, "has
  a record key", set for the record's `no_tag` by both record methods, `add_occurrence_group` and
  `add_section_group` (their shared `add_record` is a static over the store, so the bit is set by the callers). `wire_group_resolve` returns `{.registered = false}` before building its query when none
  of `group_bit`, `ctx_key_bit` and that bit is set. The answer cannot change: with all three clear,
  `group_ctx_` is not probed today, no record key carries this `no_tag`, and arm 3 answers
  `!ctx_key_bit && group_bit` = false. A public `noexcept` accessor answers the same three-bit OR for the
  validator ("a count tag somewhere in this dictionary", D-666-2's predicate). The same three bits
  serve the read (the resolver's pre-filter), the validator's two probes (the accessor, asked before the resolver:
  R-W2-41 (1)) and the wrong-level predicate. The condition is written twice, in the resolver and in the accessor; a
  change to one is a change to both.
- `validate_group_level` gates on `dict_.wire_group_resolve(msg_type, parent_path, tag).registered`, after the
  three-bit accessor (`dict_.count_tag_anywhere(tag)`) has admitted the tag (R-W2-41 (1)).
- **The accessor comes first at both resolver probes (R-W2-41 (1)).** `validate_group_level` and the resolver walk's
  nested probe (`opens_group<resolver>`) ask `count_tag_anywhere(tag)` and call `wire_group_resolve` only when it is
  true. No verdict moves: the accessor's condition is the resolver's own pre-filter (the same three bits), and neither
  depends on `msg_type` or the path, so a false accessor is a "not registered" resolver answer at every key. The
  resolver keeps its pre-filter: the read calls it without the accessor, and so does `consume_group`, which resolves
  the definition itself. A registered group's three bits are therefore tested again inside the resolver.
- `consume_group` takes `delimiter`, `members` and `required` from the same resolution, resolved once per call;
  both nested probes (`delim_opens_nested_group` and the member loop's query-before-push) ask
  `count_tag_anywhere(t)`, then `wire_group_resolve(…, child_path, t).registered`. The three context overloads
  (`group_first_field`, `group_member_tags`, `group_required_members` with a path) keep validator callers only inside
  D-666-2's base-verdict walks (§5.4 steps 1b and 2b; R-W2-17, R-W2-18) and lose every other;
  whether they keep other callers is re-derived at implementation
  (`git grep -n -E 'group_(first_field|member_tags|required_members)\(' -- include src tools tests`), and an
  accessor left with none is reported, not deleted, in this lane.
- **A registered answer with an empty definition** (only `wire_group_resolve`'s `!has_group_bit` branch returns
  one) is consumed as the read's `group_resolved` consumes it: its step 5 answers "present, zero instances", so the
  validator consumes the count field only, whatever the count, and the scanner continues at the next entry. A
  mechanical port would not: `consume_group` parses the count and, for a non-zero count, requires the next entry's
  tag to equal `delim_tag`, which is 0 here, and returns `wire_required_field_missing` with RefTagID 0. So the new
  `consume_group` path tests "registered with an empty definition" before its count parse and returns past the count
  field. Agreement with the read is D-666-1's invariant.
- **A registered answer with members and no delimiter (R-W2-57; Gate B round 1, O-2).** The degenerate definitions
  are a state space, not one branch: {members empty, members present} × {delimiter 0, delimiter present}. The
  empty-members half is the bullet above, whatever the delimiter. Members with delimiter 0 is what the public
  builder holds after `add_group_member` or `add_group_member_ctx` with no first field (`B-384-2`): by
  context the `group_ctx_` hit answers it with a first field of 0, bare the resolver's arm 3 answers it from the bare
  store. `consume_group` then consumes the count field only: with no delimiter there is no
  instance rule to check, and that is the base's verdict (the base gate `group_first_field(mt, path, no)` answers 0, a
  plain field, at the root and at both nested probes). **Here the validator does not split as the read does:** the
  read keeps the membership-validated wire delimiter and answers the instances
  (`WireOffsetTable.GroupSlicesKeepsWireDelimiterWhenDelimStoreAnswersZero`). Taking that wire tag in the validator
  too (the alternative weighed) would add count refusals the base never made on such a table. No loaded dictionary is in
  this state: `detail::close_group` stores no capture with delimiter 0. The base walk (§5.4 steps 1b and 2b) starts
  only on a non-zero base gate and is unchanged. §5.5 item 6b.
- **Who reaches that branch (read; settled, Codex r2 3).** A key with a record and no `group_bit`:
  - the public builder, directly: `add_occurrence_group` / `add_section_group` with no `set_group_first` for that
    `no_tag` (§5.5 item 6's table);
  - a loader, when a count tag is reached only by the section walk: `build_table_view`'s bare loop iterates
    `message_fields(mt)`, so such a tag gets a section record (`for_each_section_group_record`) and no `group_bit`.
    An Orchestra repository whose messages omit 1024/1025 is that shape (§2.6 item 6, §4.5 items 3, 3b). Step 1
    admits the tag at a message root only when the message declares it there (as a scalar), so the loader-built
    twin is a message that declares the section's count tag as a root `fieldRef`; whether Step 1 admits it is the
    twin cell's first assertion (§5.5 item 6).
  That the read answers "present, zero instances" for a count tag a message declares as a root scalar is a read-side
  answer W2 does not change; it is filed against the read as fixpp#748 (v0.7; analyze F3).
- **The cost, as the code runs (Opus N-4; R-W2-41).** A tag with none of the three bits: three bit tests and no call
  to the resolver (today's gate
  tests one, `group_bit`, inside the context overload). R-W2-41 (1)'s reason: as P9 to P10b built it, the
  scanner called the resolver, whose pre-filter tests the three bits, and then tested them again through the
  accessor, for every top-level field. A registered count tag: one `group_ctx_` probe per resolution, the scanner's and then `consume_group`'s.
  A count tag the level does not register: the two record probes, then D-666-2's root-scalar probe at the root.
  On a valid frame a nested count tag is consumed inside its group and never reaches the root scanner, so the last
  case is malformed or scalar-reuse traffic. `validate_group_bench` (`BM_ValidateGroup_NoGroup`,
  `_FirstSeenContext`, `_DivergentContext`) measures exactly this gate, and `validator_bench` is the `paired` row
  (§12 item 4).
- **The read's resolver is the same function (Opus r3 N-3).** `dict_hooks::for_table_view`'s group-resolution
  lambda (`include/fixpp/wire/parser.hpp`) calls `table_view::wire_group_resolve`, so the pre-filter and the
  `required` span change the read's per-group cost too, in either direction. `typed_read_group_bench`'s
  `BM_TypedReadGroup_Flat2`, `_ModeC2` and `_ModeC8` time it (§12 item 4).

### 5.4 D-666-2 — the wrong-level ending (R-W2-1 applied)

- **The root-scalar store (R-W2-10).** `detail::DelimCapture` gains a level-0 buffer: `capture_member_emission`,
  which returns at `open_levels == 0` today, appends a level-0 emission there instead. Every tag the expansion emits
  at the message's root (header, body and trailer levels, a group's own count tag included) is in it.
  `flush_group_ctx_delims` flushes the buffer, sorted-unique and unfiltered, as a per-message run beside the
  delimiter pool: whether a tag is a count tag somewhere is known only after the last message is expanded.
  `build_table_view` copies the run into a new `table_view` store of `(msg_type, tag)` keys through a new
  `table_view_builder` method, after the bare, context and record loops have set their bits, keeping only tags
  whose three-bit OR is set (a size filter only: the store is probed only after that test passes) and that own no
  delimiter record at depth 0 in the message (R-W2-43 (g): such a tag is a root group, a `group_ctx_` key the resolver
  answers at step 1, so step 3 never reads its entry; `is_root_scalar` answers false for it). Its source is the
  expansion, never `message_fields(mt)` filtered on `group_no_tag == 0` (that is C1's survivor again: for a tag
  declared at the root and in a group, `append_run`'s survivor would decide).
- **The store's shape and probe (R-W2-15, Opus r2 N-4).** A `std::unordered_set<group_ctx_key, group_ctx_hash,
  group_ctx_equal>` whose keys have depth 0 (`msg_type`, an empty path, the tag as `no_tag`), probed with
  `find(make_ctx_query(mt, {}, t))`: the transparent hash and equality `group_ctx_` already uses, so a probe builds
  no owned key and allocates nothing (`[const §VIII.5]`, `[const §XV.1]`). A non-transparent key such as
  `std::pair<std::string, std::uint16_t>` would allocate per probe for a message type longer than the string's small
  buffer, inside `validate()`. §12 item 11 extends the zero-allocation gate to this probe.
- **A hand-built table (R-W2-14).** A table that never fills the root-scalar store answers "not a root scalar" for
  every tag (fail closed). A `table_view_builder` user whose table registers a count tag only by context
  (`set_group_first_ctx` / `add_group_member_ctx`) and meets it at a root where it is not registered therefore gets
  `wire_unexpected_tag` where the base accepted it as a plain field (the context overload missed, the bare store had
  nothing, so the base gate answered 0). That is R-W2-1's verdict applied to a table that states no root scalar;
  `table_view_builder`'s new root-scalar method is the way to declare one. Recorded in `B-665-3`.
- **The root scanner's order**, for an entry `t` of `validate_group_level` at the root context (the code tests step 2
  first, before step 1, R-W2-41 (1): a tag with none of the three bits can meet neither step 1, by the resolver's
  pre-filter, nor step 1b, which needs `group_bit`, so the two orders take every tag to the same step):
  1. `wire_group_resolve(mt, {}, t).registered` → `consume_group` (a group).
  1b. else `is_fixt_framing_tag(t) && group_bit(t)` → the base-verdict step (step 2b's *The step* and *The base
     walk* below: the base gate, then the base walk; R-W2-13, its body R-W2-18; the framing step below).
  2. else none of the three bits → a plain field, as today.
  2b. else, in the walk with an envelope only, `t` passes Step 1's envelope predicate → the base-verdict step
     (R-W2-16; the envelope bullet below).
  3. else `t` is a root scalar of `mt` → a plain field (scalar reuse; read parity, QuickFIX parity).
  4. else → `wire_unexpected_tag`, RefTagID = `t`; the session reply carries the reason
     `wire_error_to_session_reject_reason` maps it to (QuickFIX's `TagNotDefinedForMessage`; B106 edits that map,
     so this note names the function, not its number).
- **Inside an instance** (`consume_group`'s member loop for group `G` at path `p`): a member `t` that the
  resolver registers at `p + G` is a nested group; a member it does not register is a plain member (nested
  scalar reuse; today the bare fallback walks it as a group); a non-member ends the instance, unchanged. Which
  ending a stray count tag then reaches depends on the count, read in `consume_group`:
  - the declared count is already met → `consume_group` returns at the stray tag, and the enclosing level
    examines it: an enclosing group's member loop takes it as that group's member if it is one, and the root
    scanner applies the steps above if no enclosing level declares it;
  - the declared count is not met → the instance loop stops at the stray tag and the count check fails:
    `wire_required_field_missing`, RefTagID = `G`'s delimiter, unchanged.
  So R-W2-1's refusal is reached wherever the stray tag is not declared at any enclosing level and the counts
  before it are consistent; an inconsistent count reports first, as it does today.
- **The framing step (step 1b; R-W2-13, Opus r2 N-1).** On a route-table form (`as_table_view(fixt_framing[, pairs])`)
  whose dictionary's header does not declare NoHops, `build_table_view`'s `route_table` block registers 627 in the
  BARE store only (`set_group_first(kNoHops, 628)` and two members), and Step 1 admits the framing tags (`grep -n 'tag = ' src/dictionary/fixt_framing_table.hpp`) at any message
  through `is_fixt_framing_tag`, not through `valid_tags_for(mt)`. The resolver registers 627 at a message root only by its
  arm 3, `!ctx_key_bit(627) && group_bit(627)`. As soon as any message of that dictionary reaches 627 (a custom
  FIX 5.x dictionary or overlay that adds `HopGrp` to one message), `ctx_key_bit(627)` is set, arm 3 fails for every
  other message, and without step 1b D-666-2 would answer `wire_unexpected_tag` (ref 627) to a FIXT.1.1 standard-header
  hop group the base validates as a group. The plain `as_table_view()` of a v50/v50sp1/v50sp2 dictionary carries the
  framing surface too (the `which_session_version()` switch), so a custom dictionary of that shape reaches the same
  state through the bare loop's own 627 entry. Step 1b keys on the framing predicate, so it fires for no other count
  tag; the framing count tags are enumerated by `grep -n NUMINGROUP src/dictionary/fixt_framing_table.hpp`.
  - *Why the validator and not the stores.* On a FIXT session the read uses the same route table: `session.cpp`
    builds its `Parser` and `session_hooks` from `route.entry.owner`, which `fixt_route_set::add` makes an aliasing
    pointer onto the validator's table. Writing context keys for 627 in the `route_table` block would move the read,
    set `ctx_key_bit(627)` (turning arm 3 off at every non-root path) on every shipped route table whose header does not
    declare NoHops (re-derive: `grep -c NoHops` over each shipped XML's `<header>` element, with the version switch in
    `build_table_view`),
    and move stores R-W2-12 treats as a finding. Step 1b moves no store and no read answer.
  - *QuickFIX.* `Message::isHeaderField` names `FIELD::NoHops` as a header field, and QuickFIX parses it as a header
    group with the session (transport) dictionary, in every message. Step 1b is parity: no B&L deviation.
  - *Shipped reach.* Zero: `HOPS_CTX` (§A) is zero on every shipped dictionary and non-zero on `seed_hops.xml`. On a
    shipped table where arm 3 already registers 627, step 1 answers first and step 1b is not reached.
  - *Residual, pre-existing, not changed:* in the custom shape the read does not register 627 at that root (arm 3
    fails on the base too), so the validator walks a hop group the read does not split. Filed as a read-side lead,
    fixpp#749 (v0.7), and named in `B-666-1`.
  - *One construction (R-W2-18).* Step 1b's body is step 2b's base-verdict step, so both steps that keep today's
    verdict keep it by one construction, at every level. R-W2-13's first body (the bare definition at the root, W2's
    resolver below it) is superseded; §13.3 records where the two differ.
- **The envelope step (step 2b; R-W2-16, Codex r4 1, Opus r4 root cause 1).** On a FIXT route the validator runs
  with the session dictionary's table as `envelope` (`Session::bind_fixt_routes_` gives every route entry but the
  session dictionary's that table; the inbound path passes `route.entry.envelope`). Step 1 (`check_fields<true>`)
  admits a tag when `envelope->is_header_tag(t) && !dict::is_route_answered_header_tag(t)`, without
  `valid_tags_for(mt)`; the group walk reads the application table alone. Without step 2b, a session-header tag that
  the application table registers as a count tag only elsewhere reaches step 4 at the root. Two shapes, both custom:
  a session-header group `h` (the base walks it with the application's bare definition: the three-argument
  `group_first_field(mt, {}, h)` misses the context store and falls back to the bare store), and a session-header
  scalar `s` the application table uses as a nested count tag (the base walks it as a group too, and
  `consume_group`'s `parse_bounded_u32` reads a non-numeric value or `0` as count 0, so the base accepts those and
  reports the count for a non-zero number). Without step 2b both would become `wire_unexpected_tag`.
  - *The step.* The predicate is Step 1's, factored into one helper that `check_fields<true>` and step 2b both call,
    so the two cannot drift. The base-verdict step asks the base gate, the three-argument `group_first_field(mt, {},
    t)` (the context overload with its bare fallback; W2 keeps it on `table_view`): non-zero → the base walk;
    zero → a plain field. Not `group_bit(t)`: the context setters set that bit too, so on a table that registers
    `t` only by context the bit is set while the base gate answers 0 and the base takes a plain field.
  - *The base walk (R-W2-17; §13.3).* `consume_group` in a second mode that reads the group's
    definition and every nested probe from the three-argument context overloads (`group_first_field`,
    `group_member_tags`, `group_required_members` with `(mt, path, no)`): the base's probes, over W2's stores, at
    every level of that group. W2's resolver walk would differ inside the instance: at `(mt, [h], k)` a
    nested count tag `k` that the application table reaches by context elsewhere (`ctx_key_bit(k)`, so arm 3 is
    off) is not registered, and `k` would be taken as a plain member where the base walks it as a group.
  - *Scope.* Root only, as for step 1b: inside an instance the member-loop rule above is unchanged, and a session-header
    tag that is not a member of the enclosing group ends the instance and reaches the root scanner. A tag the
    resolver registers at the root is answered by step 1 on every route. "W2 changes no verdict on a FIXT route", as
    the rulings record words R-W2-16, holds for the tags this step covers; D-666-1 / D-666-2 still change application
    verdicts on a FIXT route as on any other (`B-666-1`).
  - *Cost (`[const §VIII.5]`).* `validate_group_level` takes `kEnvelope` as the template parameter `check_fields`
    already takes, so the walk with no envelope holds no envelope code (099's property). `consume_group` does not:
    step 2b is root-only, so `consume_group` takes only its walk mode, the resolver walk or the base walk (two
    instantiations, not four; Opus r5 N-3). Step 2b runs only after the resolver has missed at the root and a bit is
    set, which valid traffic outside this shape never reaches, and the base walk adds no runtime branch in the
    resolver walk. That is an expectation, not a measurement, so the enveloped instantiation is timed: §12 item 4's
    `BM_Session_OnInboundFrame_Fixt_Validated` row.
  - *QuickFIX.* QuickFIX parses header groups with the session dictionary (`Message.cpp`: `isHeaderField(field,
    pSessionDataDictionary)` and `setGroup("_header_", …, *pSessionDataDictionary)`). The base reads the
    application table's bare definition instead, and walks a session-header scalar as a group where the application
    table knows it as a count tag. Both are pre-existing, kept by R-W2-16, recorded in `B-666-1`, and filed as one
    labelled lead, fixpp#750 (R-W2-16's option (a), the session dictionary as the authority for header groups and
    scalars).
  - *Shipped reach (Opus r5 N-4).* Step 2b fires only for a tag in two sets at once: the component-expanded tag set
    of a session dictionary's `<header>` (fields, group count tags and group members), and the count tags
    (`NUMINGROUP` / `NumInGroup` fields) of an application dictionary a FIXT session routes with it. Step 2b is
    custom-only wherever that intersection, minus the framing count tags (`grep -n NUMINGROUP
    src/dictionary/fixt_framing_table.hpp`, which step 1 or step 1b answers first), is empty for every shipped pair.
    Re-derive at Gate B: intersect `FIXT11.xml`'s expanded header with the `NUMINGROUP` fields of `FIX50.xml`,
    `FIX50SP1.xml` and `FIX50SP2.xml` and the `NumInGroup` fields of `OrchestraFIXLatest.xml`. Known positive: §5.5
    item 10's fixture pair, where the recipe reports `h`, `k` and `s` (`k` a count tag inside the session header,
    `s` a header scalar the application copy types as a count tag). Counting the header's `<group` elements against
    the framing table cannot see the scalar shape. §5.5 item 10 is step 2b's witness.
- **Every table form and state the validator is built with (root cause 2 of round 2).** Re-derive the forms with
  §0 recipe 6. What D-666-2's steps answer at the root, per input:

  | Input | Root answer for a count tag `t` | Witness |
  |---|---|---|
  | `as_table_view()` (non-FIXT session; `shared_dictionary_view` of a snapshot) | steps 1–4; step 1b too where the version gives the table a framing surface (v50, v50sp1, v50sp2) | §5.5 items 4, 5, 8 |
  | `as_table_view(fixt_framing)` / `(fixt_framing, pairs)` (the route set) | steps 1–4, and step 1b for a framing count tag | §5.5 items 5, 8 |
  | a record key without `group_bit` (builder; section-only loader tag) | step 1, empty definition: the count field only | §5.5 item 6 |
  | a hand-built group with members and no delimiter, bare or by context (`B-384-2`) | step 1, then the count field only (R-W2-57), at the root and at both nested probes; the read splits on the wire's own first member | §5.5 item 6b |
  | a hand-built table with context-only keys and no root-scalar store | step 4 at an unregistered root (fail closed) | §5.5 item 9 |
  | `validate(…, envelope)`: every FIXT route-set entry but the session dictionary's carries that dictionary's table as its envelope (`Session::bind_fixt_routes_`; Opus r3 N-4, Codex r4 1) | Step 1 admits a tag the envelope's header declares and the route does not answer (`dict::is_route_answered_header_tag`), without `valid_tags_for(mt)`. The group walk runs steps 1, 1b and 2 on the application table, then step 2b: a tag the envelope admitted gets the base gate's answer and the base walk (R-W2-16, the envelope bullet above), before steps 3 and 4 | §5.5 item 10 (custom FIXT pair; a pin, with two mutants); §5.5 item 5's enveloped arm (shipped routes: a regression pin for step 2b's removal, which cannot turn it RED because 627 is answered by step 1 or 1b, and the witness of step 2b's over-reach, with its widened-predicate mutant; Opus r5 N-1) |

  Inside an instance every form answers as the member-loop bullet above says: the framing step, the envelope step and
  the root-scalar store are root-only (the base walk below a step-2b group is that group's own walk).

### 5.5 Tests (RED first)

A new file `tests/wire/test_w2_validator_group_registration.cpp` in `wire_dict_tests` (it needs real dictionaries).
**Fixtures (v0.7; analyze C5), for every new W2 cell in any file:** a custom dictionary is either a string literal
inlined in the cell's file, or built with `tests/support/divergent_dicts_100.hpp`'s builders (`fixpp::test100::div`:
`xml_dict`, `orch_dict` and their element helpers, and research D9's divergent dictionaries (A), (B), (C)), which any
test target with `${CMAKE_SOURCE_DIR}/tests` on its include path can include (`wire_dict_tests` has it). No new
`tests/support/` header is added. `kScalarReuseXml` is a file-local constant of
`tests/dictionary/loader_disposition_test.cpp`, so item 1 restates `V2`'s shape inline; item 3 uses the header's
divergent dictionaries, not the `Divergent100` cells' file (`tests/capi/test_100_section_divergent.cpp`). A census seed
(§A.2: inlined in this note, or `seed_div.xml` in the parent repository) is copied into its cell as a literal: a
library test reads neither. The copy declares every tag it uses (`<fields>` / `<fixr:fields>`), which the census
seeds may omit: the loaders refuse or skip an undeclared tag.

1. **RED, root scalar reuse:** `kScalarReuseXml`'s `V2` with `600=2` validated strictly: the message passes
   (600 is a root scalar of `V2`), as the read answers (`group_slices_status(600).is_group == false`). RED on the
   base (`wire_required_field_missing`).
2. **RED, nested scalar reuse:** a custom XML whose group `H` declares count tag `G` as a plain member (census seed
   `seed_lvl.xml`'s message `B`), with `G=2` inside an `H` instance: passes. RED on the base. Orchestra twin
   (`seed_orch_lvl.xml`). *(P15, R-W2-55 (5):)* both cells also read `G` inside that instance through
   `nested_group_slices` and compare the verdict with the read, as fixpp#666 asks: the read answers not a group.
3. **RED, a definition that differs from the bare one** (re-designed at P9, R-W2-34 (1)): a frame valid under a record's
   definition, where `group_ctx_` holds no key for the count tag at that level and the record does, is accepted, and
   the read splits it the same way. After D-665-1 every capture's key is in `group_ctx_`, so on the base (P5's
   D-665-1 in) the base validator's context overloads already answer 100's `Divergent100` (A) at its declared message,
   and a loader builds no record-only key at a declared message whose frame Step 1 admits. The RED cells therefore use
   two hand-built tables (`table_view_builder`): one whose occurrence record holds the key (C)'s condition of
   `test_100_section_divergent.cpp`, and its section-record twin
   (`W2ValidatorGroupRegistration.Item3_OccurrenceRecordDefinition_AcceptedAsTheReadSplitsIt`,
   `Item3_SectionRecordDefinition_AcceptedAsTheReadSplitsIt`). The shape as first written, (A) at its declared message
   restated with the framing fields, is kept as two controls (`Item3_Control_DivergentAHeaderGroupAtDeclaredMessageXml`,
   `…Orchestra`). §11.2 classes each.
4. **The endings, FIX 4.4 `D`, one cell each, each pinning error, RefTagID and the reason through
   `wire_error_to_session_reject_reason` (Codex C-8, Opus C-1):**
   - `802=2|523=x` at the root (802 is `NoPartySubIDs`, registered only under 453): `wire_unexpected_tag`, ref 802.
     Base: `wire_required_field_missing`, ref 523.
   - `453=1|448=a|457=1|458=x` (457 `NoUnderlyingSecurityAltID`, registered only inside `NoUnderlyings`, not a 453 member):
     the 453 instance ends at 457 with its count met, 457 reaches the root: `wire_unexpected_tag`, ref 457. Base:
     accepted (the root gate's bare fallback walks 457 as a group and its count is met), so this is a RED.
   - `453=2|448=a|457=1|458=x`: the count is not met: `wire_required_field_missing`, ref 448, on the base and after.
   - a registered root group (`453=1|448=a`) and a registered nested group (`453=1|448=a|802=1|523=x`): accepted
     on the base and after.
5. **The agreement sweep (asserts, observed through `validate()`):** after D-666-1 the validator calls the read's
   resolver itself, so comparing "the validator's decision" with that resolver would be a tautology. The cell
   observes the validator's verdict instead. For every shipped dictionary, every message, and every count tag the
   message declares, at every level of that message (the root, and each registered group's instance), it builds the
   smallest frame that places the tag there with a count of 1 and one instance, and runs `validate()`. It asserts
   the verdict D-666-2's order predicts for that (level, tag): registered → validated as a group; a root scalar or a
   plain member → a plain field; otherwise at the root → `wire_unexpected_tag` with RefTagID = the tag. The
   prediction is computed from the loaded table's resolver, bits and root-scalar store; the verdict comes from the
   validator's walk, which is what changes. **Known positive:** the cell is RED on the base at FIX 4.4 `D` /
   `NoPartySubIDs` at the root (the base walks it as a group through the bare fallback). §A's `LVL_*` axes model the
   same population from the XML; numbers live in the verify record, not here.
   **Every table form (Opus r2 N-1, root cause 2):** the sweep runs over each form §0 recipe 6 lists, not only
   `as_table_view()`: `as_table_view(fixt_framing)` and `as_table_view(fixt_framing, header_length_pairs(<FIXT11>))`
   for every shipped dictionary whose `which_session_version()` gives it a framing surface, and the population at the
   root adds every framing count tag Step 1 admits (`is_fixt_framing_tag` and `group_bit`), which "the count tags the
   message declares" does not contain. A form the sweep was not run over is named in the verify record.
   **Enveloped (Opus r4 N-1):** the sweep runs once more over the route-set forms of every shipped application
   dictionary that a FIXT session routes, with the shipped `FIXT11.xml` table as the envelope (`validate(…,
   &fixt_table)`), and the root population adds every tag the envelope admits (Step 1's predicate) that the route
   table types as a count tag. On the shipped dictionaries that adds only 627, which step 1 or 1b answers first, so
   deleting step 2b cannot turn this arm RED: for step 2b's removal it is a labelled regression pin (§12 item 1), and
   item 10 is the witness. **It is the witness of step 2b's over-reach (Opus r5 N-1):** every FIX 5.0*
   root-unexpected tag of the population must answer `wire_unexpected_tag` under the envelope (RED on the base there, as
   the main sweep's known positive is, so only the arm's 627 half is the green-on-base pin). Its Gate B
   mutant widens step 2b's predicate to `true` on the enveloped walk and must turn the arm RED at such a tag (the
   base walk observed where `wire_unexpected_tag` is expected). The arm computes its prediction from
   `envelope->is_header_tag(t)` and `dict::is_route_answered_header_tag(t)` directly, never through the helper that
   step 2b and `check_fields<true>` share, so a fault in that helper cannot also be the oracle.
6. **The empty-definition branch, read and validator (R-W2-9; Codex r2 3).** A table built through
   `table_view_builder`'s record methods only (a record key whose `no_tag` has neither `group_bit` nor `ctx_key_bit`,
   the count tag and the following field added as valid tags of the message):
   - the resolver answers `registered` with an empty definition; a mutant that drops the record-key bit's set turns
     this RED (the pre-filter's known positive);
   - `validate()` on `<no_tag>=1|<following root field>` and on `<no_tag>=0|<following root field>`: accepted, and
     the read (`group_slices_status(no_tag)` on the same table) answers "present, zero instances", so the two agree.
     **A pin, green on the base** (the base gate's `group_first_field(mt, path, tag)` returns 0 without `group_bit`,
     so the base treats the tag as a plain field), labelled as such in the verify record and never counted as a RED.
     Its Gate B mutant removes the empty-definition early return from the new `consume_group` path and must go RED
     (`wire_required_field_missing`, RefTagID 0);
   - **the loader twin:** an Orchestra repository whose component 1024 `groupRef`s numInGroup 603, no message
     references 1024 or 1025, and message `M` declares 603 as a root `fieldRef`. The cell's first assertion is that
     Step 1 admits 603 at `M`'s root; if it does, the same `validate()` / read pair is asserted on the loaded table;
     if it does not, the twin is recorded as unreachable from this loader and dropped.
   **6b. Members and no delimiter (R-W2-57).** Tables built through `table_view_builder` with 453's members and no
   first field, bare and by context, at the root and under a normal group: `validate()` accepts a two-instance 453, and
   in the same cell the read answers two instances. Green at `43b56978`, RED at 42e6c02c (`wire_required_field_missing`,
   RefTagID 0). The nested cell also asserts that the enclosing group's own count is still checked. Control: the same
   members with a first field still refuse a wrong first tag. A record with a delimiter and no member, under a set
   `group_bit`, pins the other half of the condition. Mutants: the early return deleted; either term dropped.
   100's comparison cells in `tests/dictionary/test_100_registration_records.cpp`, which compare
   `wire_group_resolve` with `group_registered` / `wire_group_first_field` / `wire_group_member_tags` at every key
   of every shipped dictionary, stay green unchanged.
7. **Cells that pin today's verdict and must move (Opus r2 N-3).** The enumerator is a run, not a grep: run every
   validator-bearing bucket (`wire_pure_tests`, `wire_dict_tests`, `wire_seed_hook_tests`, the `tests/session` and
   `tests/conformance` entries that validate inbound frames; re-derive with
   `git grep -l -E 'dictionary_driven_validator|validate_inbound_messages' -- tests` mapped to ctest entries) on the
   candidate and disposition every changed verdict, in both directions: a base REJECT that now passes, and a base
   ACCEPT that now answers `wire_unexpected_tag` (item 4's `453=1|448=a|457=1|458=x` is the second shape, so a grep for
   `wire_required_field_missing` cannot find it). Hand-built-table cells whose table registers a count tag only by
   context and meets it at an unregistered root (item 9's shape) are in the second direction. The grep
   `git grep -n -E 'wire_required_field_missing|RequiredFieldMissing|wire_unexpected_tag' -- tests/wire tests/session tests/conformance`
   is a lead for where to look, not the list. **Known positive:** the run reports item 4's `457` cell as changed
   against the base verdict.
8. **The FIXT NoHops pin (R-W2-13, Opus r2 N-1).** A copy of `FIX50SP2.xml` in which one message (`A`) references
   `HopGrp`; the validator built from `as_table_view(fixt_framing)`, and from the plain `as_table_view()`, validates
   another message (`B`) carrying `627=1|628=x` at its root: accepted, with the hop group consumed as a group (a
   `627=2|628=x` frame reports the count, `wire_required_field_missing`, ref 628, as at `43b56978`). Green at
   `43b56978`, so a pin against it (R-W2-35 (1)); RED on P10b's ledger base, which has no step 1b: the pin's known
   positive, never counted as a RED. Its Gate B mutant removes step 1b and must go RED (`wire_unexpected_tag`, ref 627). The cell first
   asserts its premise on the loaded table: `ctx_key_bit(627)` set and `wire_group_resolve(B, {}, 627).registered`
   false; a premise that does not hold means the fixture is not the shape, and the cell is re-designed. **Controls,
   unchanged:** 099's `W17Overload.NoHopsMetadata_ExactlyOnFilesWhoseHeaderDoesNotDeclareIt` and
   `W5PerShape.MalformedNoHops*` stay green. They are not witnesses of step 1b: they use shipped dictionaries, where
   arm 3 registers 627, so a deleted step 1b leaves them green; this item is the witness.
9. **The hand-built fail-closed default (R-W2-14, Opus r2 N-3).** A `table_view_builder` table that registers count
   tag `G` only under `(M, [P])` by context, declares `G` valid for `M`, and fills no root-scalar store: `G=1|…` at
   `M`'s root answers `wire_unexpected_tag`, ref `G` (RED on the base, which accepted it as a plain field); the same
   table with `G` added through the builder's root-scalar method accepts it.
10. **The FIXT envelope pin (R-W2-16; Codex r4 1, Opus r4 root cause 1).** Fixture: a copy of `FIXT11.xml` whose
    `<header>` declares a non-framing group `NoH` (count tag `h`, delimiter `h1`, and a nested group `NoK` with
    count tag `k` and delimiter `k1`) and a scalar `s`; a copy of `FIX50SP2.xml` in which one message `X` nests the
    same `NoH` inside one of its groups and uses `s` as the count tag of a nested group. The validator is built from
    the application copy's route form (`as_table_view(fixt_framing, …)`) and called as
    `validate(view, mr, &ref, &session_table)`, as `tests/wire/test_099_validator_envelope.cpp` calls it, on frames
    of another application message `Y` that declares none of `h`, `k`, `s`, with the tags in the header position, and
    of a message `Y2` of the application copy that declares `s` as a scalar at its root (frame (vi); Opus r5 N-2).
    - **Premise asserts** (a premise that does not hold means the fixture is not the shape; re-design it):
      `session_table.is_header_tag` is true for `h`, `h1`, `k`, `k1` and `s`, and none is route-answered, so Step 1
      admits every tag of every frame (frame (iii)'s count error, with ref `k1`, is the observation that the frames
      reach the group walk: a Step-1 refusal answers `wire_unexpected_tag`); on the application
      table `wire_group_resolve(Y, {}, h)` and `(Y, {}, s)` are not registered, `ctx_key_bit` is set for `h`, `k`
      and `s` (through `table_view_test_access`), and the base gate `group_first_field(Y, {}, h)` and `(Y, {}, s)`
      is non-zero; at the nested level, `wire_group_resolve(Y, {h}, k)` is not registered while
      `group_first_field(Y, {h}, k)` is non-zero; for `Y2`, `(Y2, s)` is in the root-scalar store (so step 3 would
      take `s` as a plain field), `wire_group_resolve(Y2, {}, s)` is not registered and `group_first_field(Y2, {}, s)`
      is non-zero.
    - **Frames, each with the verdict `43b56978` gives, there and after P10b's fix** (a pin against `43b56978`,
      R-W2-35 (1), §12 item 1; RED on P10b's ledger base, as item 8):
      (i) `h=1|h1=a`: accepted; (ii) `h=1|h1=a|k=1|k1=b`: accepted; (iii) `h=1|h1=a|k=2|k1=b`:
      `wire_required_field_missing`, ref `k1` (the nested count, read by the base walk); (iv) `s` with a non-numeric
      value, and `s=0`: accepted; (v) `s=2`: `wire_required_field_missing`, ref the application's bare delimiter
      for `s` (the pre-existing defect `B-666-1` records, pinned so that W2 does not move it unnoticed); (vi) on `Y2`, `s=2`:
      `wire_required_field_missing`, ref the same delimiter (the base walk: step 2b answers before step 3, R-W2-19),
      not acceptance.
    - **Gate B mutants:** step 2b deleted (the step, not its condition) turns frames (i)–(v) RED
      (`wire_unexpected_tag`, ref `h` or `s`) and (vi) RED (accepted: step 3 takes `s` as a root scalar); steps 2b
      and 3 swapped turn (vi) RED (accepted) and leave (i)–(v) green, since `Y` declares none of the three; step 2b's
      predicate widened to `true` leaves this item green (every tag here passes the real predicate), so §5.5 item 5's
      enveloped arm is that mutant's witness; switching the base walk's nested probes to the resolver turns (iii) RED (accepted, `k` taken as
      a plain member). A gate on `group_bit(t)` in place of the base gate differs only on a table that registers
      `t` by context alone, which no loader builds while `build_table_view`'s bare loop registers every count tag a
      message run carries and its context loop registers only such tags (re-derive: read the two loops); it has no cell (R-W2-3: hand-built tables are the caller's).

---

## 6. fixpp#667 — a nested sub-table is built with the default caps (L-100-3)

### 6.1 The premise at `43b56978` (read)

- `OffsetTable::build_nested_subview` (a private static, `src/wire/offset_table.cpp`) constructs
  `OffsetTable(fv, mr, hooks)`: the default `Config`. `nested_group_slices` passes it no `Config`.
- `nested_group_slices` is always called on the root (the cache is root-owned, reached via
  `entry_context::parent_cache_owner`), so its `cfg_` is the root's at every depth.
- A session parses with `Config{.max_offset_entries = inbound_entry_cap_}` (`src/session/session.cpp`); a raised
  root cap with an instance larger than the default entry cap fails the nested sub-build
  (`wire_offset_table_full` → `limit_exceeded` → `FIXPP_ERR_WIRE_LIMIT_EXCEEDED`).
- `include/fix/c_api/message.h`'s group-getter table, row 2 and the paragraph after it, documents both:
  "nested: the sub-table's wire_offset_table_full, its entry cap or its index probe budget", and "a nested
  sub-table is built with the default entry cap, which equals the per-instance cap".

### 6.2 D-667-1 — the shape, and what it changes

- `build_nested_subview` takes `Config cfg`; `nested_group_slices` passes `cfg_`.
- *(R-W2-26: the "by construction" bullet that stood here is deleted. A sub-table tokenises its instance slice
  itself, so it need not index a subset of the root's entries: a Data value the root read whole can split into
  more entries there.)*
- **This is a C-ABI result change in both directions** (`[const §X.7]`; R-W2-26): a nested read that the default
  `Config` admitted and the root's caps do not now returns `FIXPP_ERR_WIRE_LIMIT_EXCEEDED` where it returned
  `FIXPP_ERR_OK`, and one that exceeded the default caps within the root's (the D7i shapes) now returns
  `FIXPP_ERR_OK` with the instances where it returned `FIXPP_ERR_WIRE_LIMIT_EXCEEDED`. `message.h`'s row 2 and its
  "defensive" paragraph are amended and marked with W2's one C-ABI minor, the next one after `origin/main`'s (1.20 at P11, R-W2-33; v0.8 said 1.21 under S-R16 in the 108 rulings, which
  assumes 108 merges first; R-W2-5: whichever of 108 and W2 merges second takes the next number, so re-read
  `include/fix/c_api/version.h` after merging `origin/main`), BREAKING by §X.7's definition: a caller that read
  the nested getter's `OK` under tighter root caps now gets `WIRE_LIMIT_EXCEEDED`. The amended text states the
  CONDITION ("a nested sub-table is built under the root's `Config`"), not a result such as "the entry-cap leg is
  unreachable" (Opus N-14).
- DoS: the root's caps already bound the whole frame; inheriting them adds no work the root's build did not
  already admit.

### 6.3 Tests — cells that exist and flip

Re-derive the pinned cells: `git grep -n -E 'D7ii?_' -- tests`. Every `D7i_` hit (the nested entry-cap leg) flips;
every `D7ii_` hit (the probe-budget leg) is a control. A run that lists no `D7ii_` cell under `tests/capi` is not
this recipe: the C-ABI control is what keeps `message.h` row 2's remaining leg pinned (Opus N-10).

1. **RED by flipping:** each D7i cell's assertion becomes the successful nested read (OK, the instance count
   the frame carries, the nested members readable), and its name says so
   (`…_NestedReadInheritsRootCaps_Ok`). Each flipped cell is RED on the base. The comment that names FR-011
   and research D7 (i) is rewritten to name D-667-1.
2. **Controls that must stay `limit_exceeded`:** every `D7ii_` cell of the recipe, the C-ABI one
   (`SeedHookCapi100.D7ii_NestedSubBuildOverProbeBudget_WireLimitExceededTwice`) included. Re-check at
   implementation that their roots do not rely on the default `Config`.
3. **Coverage (§IX.1):** `resolve_nested_result`' `wire_offset_table_full → limit_exceeded` arm stays covered
   by the D7ii cells. The entry-cap breach inside `OffsetTable::build` stays covered by root-level cells. No arm
   becomes uncovered by D-667-1 alone; the verify record states it after the coverage run.
4. **Contracts that pin today's behaviour:** 100's FR-011 ("At a nested level it is the sub-table's
   wire_offset_table_full (research D7)") and research D7 (i); 100's data-model and quickstart where they cite
   construction (i). Re-derive: `git grep -n -E 'D7 ?\(i\)|default .?Config|default entry cap' -- specs/100-wire-group-read-integrity include src tests`.
   `specs/100-…` is frozen: its records are flagged in brain `components/wire.md` (§9), not edited.
5. **Mutant and bench (v0.7; analyze E4):** the Gate B mutant passes the default `Config` to `build_nested_subview`
   again; every flipped D7i cell must go RED. No bench: D-667-1 changes an out-of-line parameter and no hot path.

---

## 7. fixpp#668 — the nested cache is keyed without `ctx` (L-100-2)

### 7.1 The premise at `43b56978` (read)

- `OffsetTable::nested_group_slices`' single pass over `nested_cache_` matches rows on
  `(slice_data, hooks_key, nested_no_tag)` for an exact hit, and on `(slice_data, hooks_key)` for the reuse of an
  earlier row's sub-table. A sub-table's stored context is seeded once, in `build_nested_subview`
  (`table->set_group_context(ctx)`). On a warm hit the call's `ctx` is used only by
  `resolve_nested_result`' failure branch (registration in the call's `ctx`), so a second context reads the
  first context's split.
- In-tree callers pass, for a slice, the context of the cursor or view whose instance it is:
  `git grep -n 'nested_group_slices(' -- include src tools` lists the emitter's literal
  (`tools/codegen/fixpp-codegen/emit_messages.cpp`, `ctx_.group_ctx`), the C getter
  (`src/capi/message_read.cpp`, the parent cursor's `group_ctx`) and the 4-argument forwarder. The overload
  is public, so an outside caller can break the condition.

### 7.2 Options

| | Option | Outcome |
|---|---|---|
| **A** | **Match a row only when its sub-table's `stored_group_context()` equals the call's `ctx`** (D-668-1). | **Chosen.** No member is added, so `nested_cache_row` and `offset_table_test_access::nested_cache_row_size` do not move. |
| B | `ctx` in the row key. | Rejected: the row grows by a `group_context` (a `string_view` and a fixed path array), every 100 D10 room-stepping cell that sizes arenas by `nested_cache_row_size` moves, and the information is already in the sub-table. |

### 7.3 D-668-1 — the shape, and its interaction with D-736-1

- Equality is `msg_type` by content, `depth`, and the first `depth` path elements: one helper,
  `fixpp::wire::detail::same_group_context`, beside `group_context`. *(R-W2-41 (4):)* it takes the stored side as
  fields (`msg_type`, the path array, `depth`) and the call's `ctx`, so `nested_group_slices` compares the sub-table's
  stored fields without copying a `group_context` out of it. It compares `depth`, then the path, then `msg_type`: the
  sizes first, then the bytes, which are skipped when both views have one address. The predicate is a conjunction, so
  its order decides nothing, and one address with one size is equal content. **Namespace (v0.7; analyze F1):** a test
  helper of that name (signature `(a, b)`, the library helper's own before R-W2-41) exists in `tests/support/copy_site_fixtures.hpp` (`fixpp::test_support`), brought
  in by `using` in `tests/capi/message_write_test.cpp` and called qualified in `tests/dictionary/reify_dispatch_test.cpp`.
  A library function in `fixpp::wire` would be found by argument-dependent lookup for `wire::group_context` arguments and
  make the unqualified call ambiguous; ADL searches `fixpp::wire` only, not its `detail`, so the library helper lives
  in `detail`. The test helper stays.
- **Today's reuse contract, read in `OffsetTable::nested_group_slices` (6-argument):** an exact
  `(slice, bundle, no_tag)` row returns `resolve_nested_result(row.table, …)` whatever the row holds; a different
  `no_tag` takes `table = row.table` from the FIRST `(slice, bundle)` row, so a null first row makes the call
  rebuild while a non-null row whose build failed is reused for every `no_tag`. v0.1's "a null or failed row
  matches on `(slice, bundle, no_tag)` as today" was false for the reuse branch (Codex C-4).
- **D-668-1, three-way by what the row holds (R-W2-11):**
  - **a null row** (`table == nullptr`: the push succeeded and the build or its placement failed) serves its exact
    `(slice, bundle, no_tag)` key, whatever the context. **The scan rule (Codex r3 1):** on the reuse branch the
    candidate is the first `(slice, bundle)` row the context rule below does not pass over, a null row included,
    and a null candidate makes the call build: a null row is a barrier, as today's first-row rule makes it
    (`nested_group_slices`' comment: "a stale null costs one rebuild"). Rejected: skipping null rows so a later
    context-equal healthy row serves, which would change whether a sub-table is placed after a null row on a resource
    that recovers, for no verdict;
  - **a non-null row whose build failed** (`!table->build_status()`) serves every `no_tag` and every context on
    its `(slice, bundle)`, on both branches: the failure is a property of indexing that slice, not of the tag or
    context asked about;
  - **a healthy row** serves a call only when `same_group_context` of the sub-table's stored context and `ctx`, on both the
    exact-hit and the reuse branch; otherwise the scan continues, and a miss builds a sub-table for this context and
    pushes its row.
- **Why the failed row must ignore the context.** D-736-1 stops `set_group_context` writing an empty table, so a
  failed sub-table keeps the default context and could never equal a caller's. Under a context-checked rule, each
  new `no_tag` or context on that slice would place a fresh `OffsetTable` in the per-message arena and breach its
  cap again. On a session's bounded parse buffer that can turn a `limit_exceeded` answer into `alloc_failed` for
  later reads. A failed row's answer is `resolve_nested_result`' mode (a) or (c), which reads the build status
  and the call's own `ctx`, never the stored one, so serving it to every context is exact. That also keeps 100
  research D10's "a repeat fails the same way" and the D7ii cells' "the nested read cached its sub-table" set-up.

### 7.4 Tests (RED first)

In `tests/wire/nested_group_slices_cache_test.cpp` (`wire_pure_tests`):

1. **RED:** one slice, one bundle (a table built through `table_view_builder` that registers the nested count tag
   under `(M1, [P])` and not under `(M2, [P])`), the six-argument overload called with the `M1` context and
   then the `M2` one: the second answers not a group. RED on the base.
2. **Reuse branch RED:** the same, with the second call on another `no_tag` of the same slice.
3. **The failed-row witness (Codex C-4; as built under R-W2-27):** a non-null sub-table whose build failed on its entry
   cap, then a read with a second `no_tag` and a second context on the same slice: the same failure, and no second
   placement (`offset_table_test_access::resolve` returns the same sub-table; the resource sees no
   `OffsetTable`-sized request, and every request is a multiple of the cache row size, since the reuse branch pushes a
   row). The sub-build fails through the Data-split construction: D7 (i)'s stops failing once D-667-1 is in.
   Under a context-checked rule for failed rows it would rebuild, so this cell is what pins the third branch.
4. **Controls:** the same context twice builds once (`offset_table_test_access::resolve` returns the same
   sub-table); a null row is served to its exact key and not reused for another `no_tag` (today's behaviour).
4b. **The scan rule (Codex r3 1):** on a test resource that refuses the first `sizeof(OffsetTable)` allocation and
   serves every later one, call A (`no_tag` a) leaves a null row (the cell's first assertion reads that row through
   `offset_table_test_access`); call B (`no_tag` b, context X) builds a healthy row; call C (`no_tag` c, context X)
   builds again: one more `OffsetTable` placement, and `offset_table_test_access::resolve` returns a sub-table other
   than B's. A mutant that skips null rows when choosing the reuse candidate serves C from B's row and turns the cell
   RED. Green on the base: a labelled pin (§12 item 1).
4c. **The byte-compare shortcut (R-W2-41), pins:** one context whose `msg_type` is equal text at two addresses: the
   second read is served by the first read's sub-table on the exact hit and on the reuse branch (no
   `OffsetTable`-sized request, the same sub-table and, on the exact hit, no second row). And two contexts whose
   `msg_type` views start at one address with different lengths: each is answered in its own context. Mutants: the
   address and length compared instead of the content (the first cell); the byte compare skipped on the address alone
   (the second).
5. The existing `NestedGroupSlicesCache.*` cells and 100's D10 room-stepping cells stay green unchanged.

---

## 8. B&L delta (the live `spec/behaviors-and-limitations.md`)

- **Closed → `behaviors-and-limitations-closed.md`:**
  - `L-100-1` — bullets 1 and 2 by D-665-1 (bullet 1's nested shape also needs the FR-023 narrowing, §2.4), bullet 3
    (N5-1) and the section-key bullet refused by D-665-2, bullet 4 by D-666-1 / D-666-2. Closed only if every bullet
    is disposed of at Gate B; a bullet left open keeps the row live, narrowed to it. *(P11 moved the row to the closed
    file before Gate B, with each bullet's disposition; a bullet Gate B finds open moves it back, narrowed.)*
  - `L-100-2` by D-668-1; `L-100-3` by D-667-1; `L-077-2` by D-685-1 (its XML half recorded in the closing line).
- **Amended:** `L-063-4` — leg 1's load-path residual (072 FR-005b, "a collision only in a non-first-seen context
  … is unguarded") is closed by D-686-1, now at ancestor width; the hand-built `table_view` residual (FR-005a) stays
  (R-W2-3; fixpp#763), so the row stays live, narrowed, with an "Amended (W2)" line.
- **Amended:** `B-688-1`'s threading bullet: "A null reify handle's shared empty view is never written by
  `unknown_fields()`" becomes "… is never written by any `const` member (D-736-1)".
- **Amended:** `B-100-1` / `B-100-5` where they state the nested entry-cap ending (D-667-1). v0.7 (analyze F2): the
  sentence that the validator keeps the bare fallback at these keys is a bullet of `L-100-1`, not of `B-100-4` as v0.6
  said (re-derive: `grep -n 'keeps the bare fallback' spec/behaviors-and-limitations.md`). It is disposed of with
  `L-100-1`'s bullet 4 under "Closed" above; only if that row stays live is it amended in place, to "after W2 the
  validator keeps the bare fallback only inside the base-verdict walks of §5.4 steps 1b and 2b".
- **New:**
  - `B-736-1` — a null (moved-from) reify handle's view is safe to read from any number of threads; no
    `const` member writes a table with no entries. A nested read through an empty root declines.
  - `B-665-1` — group membership is per occurrence, required members included (QuickFIX parity). **BREAKING by
    `[const §X.7]` (R-W2-57, R-W2-59).** **The shared-tag condition** (custom dictionaries only): one message declares a
    tag, a count tag or any other, at more than one place: at its root (header, body or trailer) and in a group, in two
    groups, or in two occurrences of one group. The table before 1.20 gave that tag to one of the places, so a group's
    context entry could be missing, lack members the message declares at another place too, or hold another occurrence's
    members. The effects, each with its declaration's C-ABI 1.20 paragraph, are `B-665-1`'s (1) to (5): both group
    getters (the split; a count tag with no entry in any message), `fixpp_msg_commit`, `fixpp_entry_set_data` and a
    validating session. §0 recipe 10 derives the condition.
  - `B-665-2` — **deviation from QuickFIX, BREAKING (a load that succeeded now fails):** a dictionary that defines
    one count tag differently at one key, in delimiter, member set or required set (body and trailer at the root;
    header and trailer in Orchestra; one Orchestra group referenced at one key with two `presence` values that give two
    required sets, at a section key detected at the reference, R-W2-21), is refused at load, with the kind named. A
    component the section walk meets again at one path contributes its members and the union of its references'
    required bits, as the message expansion does, so two equal section definitions sharing a component load
    (R-W2-22, R-W2-24).
  - `B-665-3` — **C++ source change:** `dict::group_record` gains `required`; `table_view`'s
    `wire_group_resolution` gains a `required` span; `table_view` gains the record-key bitset and the root-scalar
    store, and `table_view_builder` a method to fill the latter. A C++ consumer that compiles against
    `include/fixpp/dict/table_view.hpp` must be rebuilt (the `B-100-6` / `B-688-1` form). No C-ABI type changes:
    `<fix/c_api.h>` exposes no `table_view` type. **New API:** a public `noexcept` `table_view` accessor answering the
    three-bit OR ("a count tag somewhere in this table", D-666-1). **Behaviour change for builder users (R-W2-14):**
    a hand-built table that fills no root-scalar store answers "not a root scalar" for every tag, so a count tag it
    registers only by context and that a frame carries at a root where it is not registered is refused with
    `wire_unexpected_tag` where it used to pass as a plain field; declaring it through the builder's root-scalar
    method restores the plain-field verdict. A table built through only the record methods, with no `group_bit` for
    the tag, validates its count field as the read reads it (present, zero instances).
  - `B-685-1` — a tag repeated in one message keeps its first occurrence's attributes, on every standard
    library; on shipped `FIX50.xml` this fixes the legs messages' `component_index`. Residual (§0 C13; fixpp#764): codegen
    places a tag declared at two levels of one custom message once, at its first occurrence's level
    (`collect_top_fields`, `gmm`).
  - `B-686-1` — **BREAKING for custom dictionaries (a load that succeeded now fails, and one that failed now
    loads):** the delimiter guard covers every occurrence against every ancestor, so a grandparent collision is
    refused too (a further deviation from QuickFIX, which has no load guard); a dictionary only the old first-seen
    guard refused (parent and child delimiter from different occurrences) now loads. Residual (fixpp#763): a non-delimiter
    descendant member equal to an ancestor's delimiter still mis-splits (L-062-3's census-only residual).
  - `B-666-1` — **BREAKING (verdicts on shipped dictionaries):** the validator decides group-ness as the read does.
    At the root, a count tag a message declares only at another level is rejected with `wire_unexpected_tag`,
    RefTagID = that tag (QuickFIX's `TagNotDefinedForMessage`), where the bare fallback used to walk it as a group;
    a count tag declared as a root scalar, or as a plain member of the enclosing group, is a plain field. A stray
    count tag after an instance whose count is not met still reports the count. Only count tags change: a non-count
    scalar at a level that does not declare it still passes (residual, pre-existing; QuickFIX rejects it). **FIXT:**
    the standard header's hop group (627, a framing tag) is validated as a group at every message root as before, also
    on a custom FIX 5.x dictionary in which one message references `HopGrp` (QuickFIX parity: NoHops is a header
    field there). Residual, pre-existing: in that custom shape the read does not register 627 at the other messages'
    roots, so the validator walks a hop group the read does not split (a read-side lead, fixpp#749, not changed by W2).
    **FIXT envelope (R-W2-16):** on a FIXT route, a tag Step 1 admits through the session dictionary's header and
    the application table does not register at the root keeps its base verdict, at every level of its group (§5.4
    step 2b). Residual, pre-existing, unchanged: that verdict reads the application table's bare definition, where
    QuickFIX parses header groups with the session dictionary, and a session-header scalar the application table
    knows as a count tag is walked as a group (a non-numeric or zero value passes; a non-zero number reports the
    count). The read does not split such a group either (the application table's resolver does not register it at
    that root): pre-existing and unchanged, under the same lead (Opus r5 N-4). Such a tag keeps the base verdict even
    where the application message declares it as a root scalar, where R-W2-1 makes it a plain field on other routes
    (R-W2-19). Custom-only. The session dictionary as the
    authority is filed as a labelled lead, fixpp#750 (R-W2-16's option (a)).
  - `B-667-1` — **BREAKING by `[const §X.7]`:** nested reads run under the root's caps, in both directions
    (R-W2-26): a nested read the root's caps do not admit answers `limit_exceeded`, and one that exceeded only the
    default caps now reads its instances.
  - `B-668-1` — the six-argument `nested_group_slices` answers each context by its own registration; a sub-table
    whose build failed answers every context with its failure, without a rebuild. Condition stated for the per-tag
    `group_index_` row cache: it stays keyed without context, which is exact only while `set_group_context` is
    called with one value per parse (its FR-005 contract); `offsets().set_group_context` is public.
- **C-ABI (R-W2-5, one minor for W2, Opus N-5):** the `version.h` entry lists every C-ABI-observable result
  change, each marked BREAKING where it narrows: D-667-1 (`message.h` group-getter row 2); D-666-1 / D-666-2 (a C
  session with `fixpp_session_config_set_validate_inbound_messages` on sends a different Reject, with RefTagID and
  the reason `wire_error_to_session_reject_reason` maps `wire_unexpected_tag` to; amended in `session.h`'s
  validation clause, as `version.h`'s earlier session-validation entries are declared: re-read with
  `grep -n -i 'validat' include/fix/c_api/version.h`); D-665-2 and D-686-1 (`fixpp_dict_load_from_xml`
  / `_with_overlay` refuse a custom dictionary they loaded); R-W2-4 and the FR-023 narrowing (a dictionary they
  refused now loads). No envelope-route line: R-W2-16 keeps the verdict of every tag step 2b covers (§5.4).
  The minor is the next one after `origin/main`'s: 1.20 while 108 has not merged (R-W2-33; v0.8 said 1.21 under
  S-R16, which assumed 108 merges first); re-read `version.h` after merging `origin/main` (P8). *(P11:)* the entry and
  `message.h`'s paragraph also name D-665-1's read change (a count tag a declared message reaches under two parents,
  or at two paths with different definitions, is split at each occurrence's own definition), which the C group
  getters observe on custom dictionaries; this list did not name it. *(Gate B round 2, R-W2-59: that condition was the
  issue's shapes. `B-665-1`'s shared-tag condition replaces it, in `version.h`, `message.h` and `session.h`.)*
- **Per-declaration BREAKING marks (v0.7; analyze D1, `[const §X.7]`):** each affected declaration's own doc comment
  carries the mark, not only `version.h`:
  - `include/fix/c_api/message.h`: the group-getter row 2 paragraph (D-667-1, §6.2); the getters' rows 1, 3 and 5,
    `fixpp_msg_commit` and `fixpp_entry_set_data` (D-665-1; R-W2-57, R-W2-59);
  - `include/fix/c_api/session.h`: the validation clause (D-666-1 / D-666-2; D-665-1, R-W2-59);
  - `include/fix/c_api/dict.h`: `fixpp_dict_load_from_xml` and `fixpp_dict_load_from_xml_with_overlay` each gain a
    `BREAKING (C-ABI 1.20, [const §X.7]; W2)` paragraph (the minor as above), in the form of their existing 1.8 / 1.9 / 1.16 paragraphs,
    naming the new refusals (D-665-2's definition clash, R-W2-21's included; D-686-1's ancestor delimiter collision)
    and the loads that used to fail (R-W2-4's deleted first-seen guard; the FR-023 narrowing).

  The PR description carries the same BREAKING lines. Re-derive the declarations a W2 result reaches:
  `grep -n -E 'BREAKING|^FIXPP_API_EXPORT' include/fix/c_api/dict.h include/fix/c_api/message.h include/fix/c_api/session.h`.

---

## 9. Documents to amend or flag

Each list comes from a recipe, re-run at implementation; every hit is dispositioned.

- **Code and test comments that state what the code does not do** (amended in the PR):
  `git grep -n -E 'agree by construction|first-seen wins|Stable sort by tag|pre-dedup context|ignored on a warm hit|keyed without|default (entry cap|OffsetTable::Config|Config)|kEmpty|WRITE ORDER IS LOAD-BEARING|FR-023 / C-3.4|Neither sets|validator keeps|fall to on a context miss|restored deliberately|FIRST-wins|group_parent_path' -- src include tests tools`
  (`group_parent_path` added in v0.7, analyze C6).
  Known positives (a run that misses one is not this recipe): `append_run`'s "Stable sort" comment (becomes
  true), `finalize`' "agree by construction", `build_table_view`' "pre-dedup context that survives
  finalize()", `nested_group_slices`' doc comment in `offset_table.hpp` ("ctx is ignored on a warm hit"),
  `message.h`'s "default entry cap" paragraph, `reify.cpp`'s `kEmpty` comment, both projection loops' "WRITE ORDER IS
  LOAD-BEARING" (the guard they name is deleted), `find_context_without_delim_record`'s doc comment (narrowed,
  §2.4), the record stores' "Neither sets `group_bit`" (a third bit now exists) and `wire_group_member_tags`'
  "the validator keeps `group_member_tags` above" (D-666-1; rewritten to name the base-verdict walks that still
  call it, R-W2-17), and the `route_table` block's comment in
  `build_table_view` ("… fall to on a context miss": after D-666-1 the validator reaches that bare definition through
  step 1b, §5.4), the FR-023 sweep's cyclic branch ("restored deliberately", deleted with the branch, §2.4), and
  `nested_group_slices`' "FIRST-wins" comment in `offset_table.cpp` (after D-668-1 the candidate is the first row
  the context rule does not pass over, §7.3), and `make_ctx_query`'s rationale comment in `table_view.hpp`, which
  names `detail::group_parent_path` (§2.4, v0.7). Every rewritten comment states a condition, not a
  result (§12 item 10 runs the checker).
- **brain `components/dictionary.md`:** "Group context keys" — the ⚠️ paragraph on the unstable sort and the
  cyclic relation gets "⚠️ Superseded by W2 (D-685-1, D-665-1)"; the "refuse only a measured COLLISION" decision
  gains D-665-2's definition clash; "Not fixed: custom dictionaries that define one count tag differently at one
  key" gets W2's disposition. Its components list is re-read before the edit, as the project rule asks.
- **brain `components/wire.md`:** the 100 section's D11 "Condition" and "Leads filed, not fixed" line get W2's
  dispositions; "Superseded records, flagged in place" gains 100's FR-011 / research D7 (i) records and 063's
  "GroupMembership Option A" (data-model) as superseded by D-665-1 / D-667-1, frozen and not edited.
- **`.specify/2b-wire.md`:** §4.7 / §6.6 where they describe the nested sub-table's caps and the shared empty
  view: an "as built since W2" line, in place, as 100 and W1 did.
- **specs flagged, not edited** (re-derive: `git grep -n -E 'FR-005b|first-seen|GroupMembership|D7 ?\(i\)|bare fallback' -- specs/072-nested-group-hardening specs/063-nested-group-parse-correctness specs/100-wire-group-read-integrity`).

---

## 10. Gate A triggers and layout

| Appendix A trigger | Touched | By |
|---|---|---|
| Threading / concurrency | **yes** | D-736-1 (a shared object's writes removed) |
| Wire format / parser | **yes** | offset-table semantics: D-667-1, D-668-1, D-736-1; validator change: D-666-1, D-666-2 |
| Codegen layout (dictionary loader) | **yes** | D-665-1, D-665-2 (with R-W2-21's change to the shared `SectionWalk`, v0.7, and the component replay, R-W2-22 and R-W2-24, v0.8), D-685-1, D-686-1 (loader output and refusals; no generated header is expected to change, §12 item 5) |
| ABI surface / error semantics | **yes**: C-ABI documented results, and a C++ public-header layout change | C-ABI: D-667-1 (`message.h` row 2), D-666-1 / D-666-2 (session Reject verdicts), D-665-2 and D-686-1 (new load refusals), R-W2-4 and the FR-023 narrowing (loads that used to fail), D-665-1's per-occurrence split (added at P11) and its effect on the two C writers (added at Gate B round 1, R-W2-57) and on the getters' TYPE_MISMATCH row and a validating session's verdicts (round 2, R-W2-59), all under one minor, the next after `origin/main`'s (1.20 at P11; §8, R-W2-5, R-W2-33), each marked BREAKING in its own declaration's docs: `message.h` (the CA-010 table, `fixpp_msg_commit`, `fixpp_entry_set_data`), `session.h`, and `dict.h`'s two load declarations (§8; v0.7, analyze D1); no symbol, constant or error code is added. C++: `group_record`, `table_view`, `table_view_builder` (`B-665-3`), including `table_view::group_store_bit` and `table_view_builder::count_tag_anywhere` (R-W2-35 (3)); `dictionary_driven_validator`'s public `consume_group` and `validate_group_level` keep their pre-W2 signatures as forwarders (R-W2-35 (2)) |
| a new `.specify/` document | **yes** | this note |

All four Appendix A controls apply: Codex Gate A on this note; `/clarify` by hand (the rulings record holds
R-W2-1..24); `/analyze` by the spec-analyzer over the converged note (run on v0.6; its findings applied in v0.7
under R-W2-20 and R-W2-21); the owner's `/plan` sign-off is the 2026-12-01 delegation. R-W2-21 changes a loader
mechanism under the codegen-layout trigger, so the v0.7 delta gets one scoped Codex Gate A review before
implementation (R-W1-6 precedent). That review (P1=3) is applied in v0.8 under R-W2-22..24, and the v0.8 delta gets a
scoped Codex re-review before implementation (round 7: converged).

**Layout and ABI** (R-W2-2 applied: the change is unconditional).
- No decision adds a member to `OffsetTable`, `MessageView`, `owning_message_handle`, `nested_cache_row` or
  `group_span`. D-667-1 changes a private static's parameters (out of line).
- D-665-1 adds runs to `dict_metadata_handle` (the required run, and D-666-2's root-scalar run; `src/`, private), and
  R-W2-43 (a) removes its per-message required-pairs pool and offsets.
- `include/fixpp/dict/table_view.hpp` (installed): `group_record` gains `std::vector<std::uint16_t> required`, held by
  value in `occurrence_records_` and `section_records_`; `wire_group_resolution` and `wire_group_def` gain a
  `required` span; `table_view` gains the record-key bitset and the root-scalar store (an `std::unordered_set` of depth-0
  `group_ctx_key`s, R-W2-15) and the public three-bit accessor; `table_view_builder` gains the root-scalar method.
  *(P11, R-W2-35 (3):)* two further public accessors the implementation needed: `table_view::group_store_bit` (the bare
  and context stores' bit, step 1b's condition, P10b) and `table_view_builder::count_tag_anywhere` (a read-back of the bits set so
  far, which `build_table_view` filters the root-scalar run with, P10a).
  One layout change, recorded once in `B-665-3`.
- **The ABI check, as a procedure (Codex C-7).** Build `linux-clang-debug` (DWARF) at the base and at the
  candidate, and run `abidiff` over the two builds of each library that compiles `table_view.hpp` into an exported
  entity, the C shared library included. Expected: the C++ layout change of `group_record` / `table_view` is
  reported, and `fixpp_capi_shared`'s exported C surface reports no change (`<fix/c_api.h>` exposes no
  `table_view` type). `abidiff` is known to fail on debug-info-less archives (`.github/workflows/abi-golden.yml`'s
  note): where it cannot read a build, the verify record says so and uses, in order: a DWARF-readable shared build of the
  library, or `clang -Xclang -fdump-record-layouts` of `table_view`, `group_record`, `wire_group_resolution` and `wire_group_def` in
  both trees, diffed. Failing both, the verify record says "ABI comparison unavailable" and keeps `sizeof` and the
  footprint figures as partial evidence only, never as an abidiff substitute. `offsetof` is not a fallback (Codex r3
  2, corrected by Opus): `table_view_test_access` is a friend and can name the private members, but `table_view`
  holds library containers, is not guaranteed standard-layout, and `offsetof` on it is only conditionally supported
  (`-Winvalid-offsetof`); `sizeof` alone cannot show a reorder.
- Re-derive the size pins before and after: `git grep -n -E 'sizeof\((wire::|dict::)?(OffsetTable|MessageView|owning_message_handle|nested_cache_row|group_span|group_record|group_ctx_entry|table_view|FieldRef)' -- include src tests bench`,
  then a full `-k 0` build (the memory rule: size pins live in tests too). `bench/dictionary/table_view_footprint_bench`'s
  `sizeof(table_view)` reading moves by design and is reported, with the total record count and the added
  required-vector bytes over the shipped dictionaries, in the verify record.

---

## 11. Ordering with 108 (lane S3's batch B106), and the phases

v0.7 (analyze F4) calls the peer lane by one name, **108** (lane S3, batch B106), in the sections it edits.

- 108 edits `include/fixpp/wire/validator.hpp` (`check_field_type`, `validate_field`, `check_fields`),
  `include/fixpp/dict/table_view.hpp` (`enum_valid`), `reject_reason_map.hpp`, `core/error.hpp`,
  `wire/errors.hpp` and `src/capi/error.cpp`. v0.8 expected it to merge first; R-W2-33 reversed that: W2 does not wait
  for it and merges first, and 108 then merges `origin/main` and re-runs its cells. W2 edits `validator.hpp`'s Step-3
  walk (`validate_group_level`, `consume_group`) and `table_view.hpp`'s group records, resolver and the two new
  stores. Different functions; a textual merge is expected to be clean.
- **One shared function (R-W2-16).** Step 2b factors Step 1's envelope predicate out of `check_fields`, which 108
  edits, into one helper both call. That is W2's only edit inside a 108 function; a textual conflict there keeps
  108's body and the helper call.
- **W2 cells that can move when 108 lands:** §5.5 item 4 (the endings: their reason goes through
  `wire_error_to_session_reject_reason`, which 108 edits); any cell pinning a reject on a group member's type or
  enum (108 changes those endings). §5.5 items 1–3 assert acceptance and should not move.
- **C-ABI version (R-W2-5, S-R16, R-W2-33):** one minor for W2. v0.8 planned 1.21, assuming 108 merges first at 1.20;
  R-W2-33 lets W2 go first, and P11 took 1.20, the next one after `origin/main`'s 1.19. Whichever of 108
  and W2 merges second takes the next number, so `include/fix/c_api/version.h` is re-read after every
  `git merge origin/main`.
- **If 108 has not merged** when P9 is ready, W2 does not wait (R-W2-33; v0.8 said P9–P10b wait for it): P9 to P11 ran,
  and P8 is the last step before the PR, done only if `origin/main` has moved.

### 11.1 Phases P0–P12 (v0.7: the analyzer's list, R-W2-20, adjusted for R-W2-21; replaces v0.6's plan)

Each phase is at most about a day. Its RED cells come first, each run on its base as §11.2's ledger defines it and
recorded before the fix (§12 item 1; v0.8, R-W2-23).

- **P0, the base commit (R-W2-12; B1).** Precondition: the scoped Codex re-review of the v0.8 delta has converged.
  - Copy §11.2's ledger into the verify record (R-W2-23). Each later phase fills in its cells' base SHAs and readings,
    and the `43b56978` readings of the cross-decision cells are taken here.
  - Re-run §A's census, seeds first; `ORDER_SAMEKEY` = 0 on every shipped dictionary is the dump literal's
    precondition.
  - Extend `canonical_dump`, re-derive the literal, and confirm it on the unchanged library (§2.6 item 9.1).
  - Add the bench cases: `typed_read_group_bench`'s nested cases, `BM_TableView_LoadFixLatest` and
    `_BuildFixLatest`. This commit is the bench A tree (§12 item 4).
  - Add the test seam `offset_table_test_access::group_index_size` (§1.5). No shared fixture header (§5.5's
    fixture rule).
  - Book the MSVC sandbox's `.sandbox-lock` for P4's base run and P12.
- **P1, D-736-1.** RED: §1.5 T1–T4 on TSan (per-cell entries, each asserting exactly one test ran), S1–S3, item 8.
  Fix: the three guards and the `kEmpty` comment. Gate B evidence: item 7's mutants. W1's cell stays green.
- **P2, D-667-1.** RED: flip the four D7i cells (§6.3). Fix: pass `cfg_`. The D7ii controls stay green. Amend
  `message.h`'s row-2 text without a version number yet. Mutant: §6.3 item 5.
- **P3, D-668-1** (after P1). RED: §7.4 items 1 and 2; pins 3 and 4b. Fix: the three-way rule and
  `fixpp::wire::detail::same_group_context` (§7.3). The skip-null mutant.
- **P4, D-685-1.** Commit §3.5 items 1–2 alone first; base runs on clang/libstdc++, gcc/libstdc++, clang/libc++ and
  MSVC at that commit. Then `dedupe_message_fields` and the two `append_run` calls, the helper cell, and the
  `std::ranges::sort` mutant.
- **P5, D-665-1.** RED: §2.6 items 1–3. Fix: the registration loop from the captures, the FR-023 narrowing, removal
  of `group_parent_path` with the `GroupParentPathEdges` and `CyclicAncestor…` dispositions and the `table_view.hpp`
  comment (§2.4), and the disposition of every hit of §2.4's recipes. The first dump literal stays green. Mutant 9.5
  (its registration half).
- **P6a, D-665-2 with R-W2-21.** RED: §2.6 items 4, 5, 6 and 6b; controls 7 and 6c. Fix: `group_record.required`,
  `stable_sort`, the `{kind, …}` result, the sink's canonical comparison; the section walks' `scope` parameter
  (§2.5, one plumbing change, analyze C3) and R-W2-21's reference-time check in `SectionWalk` (`enter`'s three-way
  result; the per-`(def, path)` first `greq` and intrinsic-set flag). A component reference "visited" still skips
  here. Cells 9.4 and 9.6; item 8's first four mutation arms; §10's abidiff procedure.
- **P6b, the component replay (R-W2-24, R-W2-22; v0.8).** Its own commits after P6a's fix, because 6d and 6e are RED
  only once the sink compares (§2.5). RED, on P6b's cell commit (P6a's fix plus the cells, the parent of P6b's fix):
  §2.6 items 6d.1–6d.3, 6e.1 and 6e.2; pins 6e.3. Fix:
  the projection cache and the replay in `SectionWalk`, and both loaders' component branches. Item 8's replay-deletion
  and overwrite arms.
- **P7, D-686-1** (reuses P6a's result type). RED: §4.5 items 1, 2, 3, 3b, and 4 (which must throw on the base). Fix:
  the message-side ancestor checks; the sink's ancestor checks in `flush` over unclamped paths (§4.4); delete both
  072 blocks. Item 6's mutants.
- **P8, sync with 108.** When 108 merges: `git merge origin/main`; re-run 108's cells (`validator_enum_domain_test.cpp`,
  `validator_type_check_test.cpp`, 103's tag-7 cell) and every W2 cell so far; re-read `version.h`; `codegraph sync`.
- **P9, D-666-1.** RED: §5.5 items 1–3. Fix: the record-key bitset, the three-bit accessor,
  the `required` span, the resolver gate and nested probes, the empty-definition early return. Item 6's pins and
  their mutants; §12 item 11's resolver and accessor alloc cells with a 32-character `msg_type`.
- **P10a, D-666-2's root steps.** RED: §5.5 items 4 and 9, and item 5's main sweep (v0.8: it also predicts the root
  steps, so it passes only from this phase's fix). Fix: the level-0 capture and flush run, the `table_view`
  store and builder method, steps 3 and 4. The root-scalar alloc cell and the `alloc_guard_validate_gate` frames.
- **P10b, D-666-2's FIXT steps.** Pins: §5.5 items 8 and 10, and item 5's enveloped arm. Fix: steps 1b and 2b, the
  base-walk mode, the shared envelope-predicate helper (108's `check_fields`, above). Their mutants; the second dump
  literal (§2.6 item 9.3); item 7's run-based enumerator over every validator-bearing entry.
- **P11, contracts and docs.** C-ABI: the next minor after `origin/main`'s (1.20 at P11, R-W2-33): the `version.h` entry and the MINOR define (re-read first). The BREAKING
  marks in `message.h`, `session.h` and `dict.h` (§8). The B&L delta with fixpp#748–#750 and the `L-100-1`
  amendment (§8); the brain pages; `.specify/2b-wire.md`. §9's recipe; `check-comment-claims.py`.
- **P12, verification (§12).** Targeted ctest on clang-debug and gcc-release, then one full ctest. TSan with
  `-L 736` plus W1's cell; targeted ASan and UBSan; coverage. MSVC `-k 0` with §12 item 7's list. The hand A-B-A-B
  runs and CI's paired rows against +5 % (§12 item 4), after the last `git merge origin/main`. Fuzz smoke (§12
  item 13), the census re-run, abidiff, pytest, buildless Tier 1. Then `/simplify` and `/speckit-verify`.

- **P13 to P15, added by the rulings:** P13 is `/simplify` (R-W2-43, R-W2-44); P14a to P14c are the benches and the
  final-head lanes (R-W2-42, R-W2-45 to R-W2-54); P15 is the completeness audit's list (R-W2-55).

### 11.2 The cell ledger (v0.8; R-W2-23, analyze B2)

**Definitions.**
- **A cell's base** is the parent of the commit that carries its fix. Each phase commits its RED cells first and its fix
  second, so that parent is the phase's cell commit, except where the ledger names another. The ledger names
  the commit ("P5's fix"); the verify record's "RED first" table gives each SHA (P0).
- **A cross-decision cell** is one whose base reading depends on another decision's commit. It also gets a reading at
  `43b56978`, recorded beside the base reading.
- **Classes:**
  - **RED:** fails on its base and passes from its fix on. A RED that passes on its base is re-designed, not moved to
    another class.
  - **pin:** passes on its base and after. It is listed with the Gate B mutant that turns it RED, and is never counted
    as a RED.
  - **control:** passes on its base and after, with no mutant owed (an existing cell or a false-positive arm). A
    control that fails is a finding.
  - **new-API:** uses an API its base lacks. Failing to compile on the base is not a RED. Once it compiles it is
    held as a pin by its named mutant.
- Controls and pins stay green at every commit from their base on. A cell not in this ledger is not counted as a RED or a
  pin. A cell added during implementation is added here, with its class and its base, before it runs.
- **"The base" in a cell's text (§1.5–§7.4, §12 item 11)** means that cell's ledger base. A reading the text gives for
  `43b56978` is the cross-decision reading.

| Cell | Class | Base: the parent of | `43b56978` reading (cross-decision cells) |
|---|---|---|---|
| §1.5 T1–T4 (TSan lane) | RED | P1's fix | — |
| §1.5 S1–S3 | RED | P1's fix | — |
| §1.5 item 6 (W1's cell) | control | P1's fix | — |
| §1.5 item 8 (the failed-build twin) | RED (P1's list) | P1's fix | — |
| §2.6 items 1, 2 (each loader) | RED | P5's fix | — |
| §2.6 item 3 (each loader, each order) | RED per lane and order; an order that passes on every lane is a pin (its own text) | P5's fix (D-685-1, P4, already in) | per lane and order: the survivor depends on the standard library there |
| §2.6 items 4, 5, 6 (with its required-only twin), 6b (both orders) | RED | P6a's fix | — |
| §2.6 item 6c.1, 6c.2 | control (6c.1 held by item 8's raw-`presence` arm) | P6a's fix | — |
| §2.6 items 6d.1, 6d.2 | RED (refused on the base) | P6b's fix | loads: the sink keeps the first record |
| §2.6 item 6d.3 | RED (loads on the base) | P6b's fix | loads |
| §2.6 item 6d.3's XML message-free twin (the scoped re-review's P3) | RED (loads on the base) | P6b's fix | loads |
| §2.6 items 6e.1, 6e.2 | RED | P6b's fix | new-API: a section record has no required set |
| §2.6 item 6e.3 (each loader) | pin (item 8's overwrite arm) | P6b's fix | new-API |
| §2.6 item 7 | control | P6a's fix | — |
| §2.6 item 9.1 (`CanonicalDumpHash`'s re-derived literal) | pin (item 9.5's registration mutant) | established at P0, on the unchanged library | — |
| §2.6 items 9.3 (`CanonicalDumpW2Hash`), 9.4 (`OccurrenceAndContextRecordsAgreeAsSets`) | new-API (9.4 held by item 9.5's one-store mutant) | P10b's fix (9.3); P6a's fix (9.4) | — |
| §2.6 item 9.6 (`W2SectionDelimiterIsDeclarationFirst`) | pin (its sorting mutant) | P6a's fix | — |
| §3.5 item 1 (the sweep cell) | RED on a lane where it fails on the base; otherwise a pin (its own text) | D-685-1's fix: the cell commit P4 makes first | — |
| §3.5 item 1's helper cell (`dedupe_message_fields`) | new-API (the `std::ranges::sort` mutant) | D-685-1's fix | — |
| §3.5 item 2 (the shipped cell) | RED per lane, as item 1 | D-685-1's fix | — |
| §3.5 item 3 | control | D-685-1's fix | — |
| §4.5 items 1, 2, 3, 3b | RED | P7's fix | — |
| §4.5 item 3b's XML message-free twin (R-W2-32) and item 3's (added in P7, the same isolation) | RED (load on the base) | P7's fix | — |
| §4.5 item 4 (each loader) | RED (throws on the base) | P7's fix | throws (it also exercises D-665-1, P5) |
| §4.5 items 5, 7 | control | P7's fix | — |
| §5.5 items 1, 2 (XML and its Orchestra twin), 3 (as re-designed at P9, the next row) | RED | P9's fix | — |
| §5.5 item 2's read half (P15, R-W2-55 (5)): `Item2_NestedScalarReuse_PassesXml` and `…Orchestra` ask the read for the count tag inside the instance and compare it with the verdict | pin (the mutant whose read-side resolver hook, `dict_hooks::for_table_view`, answers from the bare store on a context miss; the validator asks the table itself, so the verdict half does not move) | none: added after P9's fix; read on the commit that adds it | — |
| §5.5 item 3, re-designed at P9 (`W2ValidatorGroupRegistration.Item3_OccurrenceRecordDefinition_AcceptedAsTheReadSplitsIt`, `Item3_SectionRecordDefinition_AcceptedAsTheReadSplitsIt`: hand-built tables whose record holds the key `group_ctx_` does not) | RED | P9's fix | — |
| §5.5 item 3 as first written (`Item3_Control_DivergentAHeaderGroupAtDeclaredMessageXml`, `…Orchestra`: research D9's (A) at its declared message; P5's D-665-1 registers M's key in `group_ctx_`, which the base reads first) | control | P9's fix | — |
| §5.5 item 4's 802-at-root and `457` cells | RED | P10a's fix (108 had not merged, R-W2-33) | the verdicts its text names as the base's (before 108) |
| §5.5 item 4's count-not-met and registered-group cells | control | P10a's fix | the same verdicts |
| §5.5 item 4's skeleton (`Item4_Control_FIX44DSkeletonValidates`: D's required fields alone, the frame every item-4 cell extends; added at P10a) | control | P10a's fix | passes |
| §5.5 item 5's main sweep and every-form runs | RED (FIX 4.4 `D` / 802) | P10a's fix (D-666-1, P9, already in: it predicts both decisions' verdicts) | RED at FIX 4.4 `D` / 802 |
| §5.5 item 5's enveloped arm, FIX 5.0* half | RED | P10a's fix | — |
| §5.5 item 5's enveloped arm, 627 half | pin (for step 2b's removal; item 10 is the witness) | P10b's fix | — |
| §5.5 item 5's dictionary-list check (`Item5_SweepCoversEveryShippedDictionary`: the sweep's list equals the `.xml` files under `FIXPP_DICT_DATA_DIR`, walked recursively; added after P10b's fix) | pin (the mutant that drops one row from the list) | none: added after P10b's fix; read on the commit that adds it | — |
| §5.5 item 6's 100 comparison cells (`test_100_registration_records.cpp`) | control | P9's fix | — |
| §5.5 item 6, the resolver's empty definition | pin (the record-key-bit mutant) | P9's fix | — |
| P9's `W2ValidatorGroupRegistration.DelimiterProbe_UnregisteredCountTagOpensTheInstanceAsAPlainField` (D-666-1's delimiter-position nested probe) | pin (the mutant that restores the context-overload probe at the delimiter position) | none: added after P9's fix; read on the commit that adds it | — |
| P9's `W2ValidatorGroupRegistration.RequiredFromOccurrenceRecord_MissingMemberNamed`, `RequiredFromSectionRecord_MissingMemberNamed` (R-W2-2's `required` span from each record store) | pin (each: the mutant that drops `.required` on that store's branch of `wire_group_resolve`) | none: added after P9's fix; read on the commit that adds them | — |
| §5.5 item 6, `validate()` and the read, and the loader twin | pin (the early-return mutant); the twin is dropped if unreachable (its own text) | P9's fix | — |
| §5.5 item 8 | pin against `43b56978` (R-W2-35 (1); the step-1b mutant). RED on P10b's base, which is P10a's commit without steps 1b and 2b: that reading is the pin's known positive, never counted as a RED | P10b's fix | the same verdicts as after P10b's fix |
| §5.5 item 8's `W17Overload.NoHopsMetadata_ExactlyOnFilesWhoseHeaderDoesNotDeclareIt` and `W5PerShape.MalformedNoHops*` | control | P10b's fix | — |
| §5.5 item 9, the fail-closed half | RED | P10a's fix | — |
| §5.5 item 9, the root-scalar-method half | new-API | P10a's fix | — |
| §5.5 item 10 | pin against `43b56978` (R-W2-35 (1); its three mutants). RED on P10b's base, as item 8 | P10b's fix | the same verdicts as after P10b's fix |
| §6.3 item 1 (the flipped `D7i_` cells) | RED | P2's fix | — |
| §6.3 item 2 (`D7ii_` cells) | control | P2's fix | — |
| R-W2-28's five re-targeted D7 cells (`GroupGetters100.US2_5_NestedPresentScalarD7_TypeMismatch`; `GroupReadStatus100.D11_NestedAbsentD7_NotFailed`, `_NestedPresentScalarD7_NotFailed`, `T039_D11_Control_NestedAbsentD7_OkNotAGroup`, `_NestedPresentScalarD7_OkNotAGroup`) | pin (the mutant that drops `resolve_nested_result`'s not-registered-or-absent return) | none: re-targeted at the start of P4, no fix; read on the commit that re-targets them | — |
| R-W2-30 item 1's relabelled `Divergent100.C_Xml_RootGroupAtTheRootDefinition`, `C_Orchestra_RootGroupAtTheRootDefinition` | pin (the mutant that skips depth-0 records in `build_table_view`'s registration loop) | none: relabelled at the start of P6a, no fix; read on the commit that relabels them | — |
| R-W2-30 item 1's `Divergent100.C_HandBuilt_RootGroupAtItsOccurrenceRecord` (a hand-built table keeps (C)'s condition) | pin (the mutant that drops `wire_group_resolve`'s per-occurrence probe) | none: added at the start of P6a; read on the commit that adds it | — |
| R-W2-31 item 1's re-targeted `Divergent100.B_Orchestra_TrailerGroupAtTheTrailerDefinition` (message `L`, with no 1025, holds the body definition; `M` reaches only the trailer's) | pin (the mutant that drops `wire_group_resolve`'s section-record probe) | none: re-targeted after P6a's fix; read on the commit that re-targets it | — |
| R-W2-31 item 1's re-targeted `RegistrationRecords100.Sweep_DivergentB_Orchestra` (the same fixture) | pin (the same section-record-probe mutant) | none: re-targeted after P6a's fix; read on the commit that re-targets it | — |
| R-W2-31 item 1's `Divergent100.B_Xml_BodyAndTrailerDefinitionsRefused`, `RegistrationRecords100.DivergentB_Xml_Refused` (the XML (B) fixture, which every XML message expands with the trailer, as refusal pins; were `B_Xml_TrailerGroupAtTheTrailerDefinition`, `Sweep_DivergentB_Xml`) | pin (item 8's arm that deletes D-665-2's message check) | none: relabelled after P6a's fix; read on the commit that relabels them | — |
| R-W2-31 item 1's re-targeted `RegistrationRecords100.SectionWalkXml_SameKeyInHeaderAndTrailer_HeaderWins` (one canonical definition in two emission orders; the stored members keep the header's) | pin (the mutant that makes `SectionGroupSink::record` keep the later record at a key with an equal definition) | none: re-targeted after P6a's fix; read on the commit that re-targets it | — |
| R-W2-31 item 2's A: `LoaderDisposition.W2SectionRequiredSetEmptyUnderOptionalReference` (+`Orchestra`): a section group referenced `required="N"` / without `presence`, a member required in its own right; the section record's required set is `∅`, equal to the message capture's | pin (the mutant that records the intrinsic set whatever `greq` is) | none: added after P6a's fix; read on the commit that adds them | — |
| R-W2-31 item 2's B: `LoaderDisposition.W2SectionGroupTwiceEqualPresenceLoadsOrchestra`: one group referenced from 1024 and 1025 with equal presence and a member required in its own right loads, with that member in the section record's required set | pin (the mutant that drops `enter_group`'s `greq` comparison) | none: added after P6a's fix; read on the commit that adds it | — |
| §7.4 items 1, 2 | RED | P3's fix | — |
| §7.4 items 3, 4b | pin (3: a context-checked failed-row rule; 4b: the skip-null mutant) | P3's fix | — |
| §7.4 items 4, 5 | control | P3's fix | — |
| §12 item 11's `WireGroupResolveZeroAlloc` | pin (`wire_group_resolve` is 100's; item 11's resolver mutant) | P9's fix | — |
| §12 item 11's `CountTagAnywhereZeroAlloc`, `RootScalarProbeZeroAlloc` | new-API (item 11's mutant) | P9's fix (the accessor); P10a's fix (the probe) | — |
| `alloc_guard_validate_gate`'s new frames | pin (item 11's root-scalar probe mutant) | P10a's fix | — |
| R-W2-35 (2)'s `W2ValidatorGroupRegistration.Forwarder_ConsumeGroup_PreW2SignatureWalksTheResolverDefinition` (the public `consume_group` with the pre-W2 signature, on item 3's hand-built occurrence record) | new-API (the mutant that forwards to the base walk) | the forwarders' commit (its base lacks the overload: a compile failure there is not a RED) | — |
| R-W2-35 (2)'s `W2ValidatorGroupRegistration.Forwarder_ValidateGroupLevel_PreW2SignatureRunsTheRootScanner` (the public `validate_group_level` with the pre-W2 signature: the count not met on the same record reports its delimiter; a context-only count tag at an unregistered root is refused, step 4) | new-API (the mutant whose forwarder returns `end` without walking) | the forwarders' commit (as the row above) | — |
| P11's C-ABI pin `CapiVersion.CApiVersionIsExactly_1_20_0` and `CapiVersion.CompositeMacroValue`'s literal (re-pinned from 1.19.0; the minor is the next one after origin/main's, R-W2-33) | RED | P11's version commit | — |
| R-W2-33 (2)'s wording: the message needles of the eight §4.5 delimiter-collision cells (`LoaderDisposition.W2DelimiterCollisionWith*`, `W2SectionDelimiterCollisionWith*`) re-pinned to "an enclosing group N's delimiter" and the closing clause naming every enclosing group | RED | P11's wording commit | — |
| R-W2-36 (1)'s `W2DictLoadCapi.DefinitionClashRefusedByBothLoads`, `EnclosingDelimiterCollisionRefusedByBothLoads` (`tests/capi/test_w2_dict_load_capi.cpp`, `capi_pure_tests`: one XML document through `fixpp_dict_load_from_xml` and `fixpp_dict_load_from_xml_with_overlay` with a version-only overlay, and through `XmlLoader` for the check's own text) | pin (the definition clash: item 8's message-half deletion arm; the collision: §4.5 item 6's message-side deletion arm) | none: added after P11; read on the commit that adds them | each call loads it (`FIXPP_ERR_OK`) |
| R-W2-36 (1)'s `W2DictLoadCapi.FirstSeenCheckOnlyShapeLoadsByBothLoads` (§4.5 item 4's pool-order shape), `CompletenessCheckOnlyShapeLoadsByBothLoads` (§2.6 item 3's root-`P`-first order) | pin (the 43b56978 reading is the known positive) | none: added after P11; read on the commit that adds them | each call refuses it |
| R-W2-36 (1)'s near-miss twins `W2DictLoadCapi.DefinitionClashNearMissLoadsByBothLoads`, `EnclosingDelimiterNearMissLoadsByBothLoads` (one member changed so the check has nothing to refuse; they also show the version-only overlay is accepted) | control | none: added after P11; read on the commit that adds them | loads |
| R-W2-36 (1)'s `W2SessionCapi.ValidatingSessionRejects802AtTheRoot` (`tests/capi/capi_w2_validator_live_test.cpp`, a standalone entry: a validating FIX 4.4 C session; `802=1|523=x` at D's root Rejected with 371=802, 372=D, 373=2 and 45 = the frame's seq, not delivered; a plain D before it and a D whose 802 sits under 453 after it delivered) | pin (the mutant that answers "pass" for a count tag at a root that does not register it, step 4) | none: added after P11; read on the commit that adds it | no Reject; the 802 frame is delivered (callback ids C2, C3) |
| R-W2-36 (2)'s `LoaderDisposition.W2SectionDefinitionClashTwoHeaderComponentsNoMessageXml`, `…Orchestra`, `W2SectionDefinitionClashClampedPathsNoMessageXml`, `…Orchestra` (L-100-1's two section-key shapes; no message expands a section, so only `SectionGroupSink::record`'s clash test can refuse them) | pin (item 8's section-half deletion arm: `SectionGroupSink::record` skips `record_clash`) | none: added after P11; read on the commit that adds them | — |
| R-W2-36 (2)'s controls `LoaderDisposition.W2SectionTwoHeaderComponentsEqualDefinitionLoads*`, `W2SectionClampedPathsEqualDefinitionLoads*`, `W2SectionPathsAboveTheClampKeepTwoRecords*` (equal definitions at the clamped key load; the same two paths one level shallower are two keys) | control | none: added after P11; read on the commit that adds them | — |
| P12b's coverage cell `NestedGroupSlicesCache.W2D668_ExactHitAtAnotherParentPath_AnswersThatPath` (§7.4 item 1's shape with a context that differs only in its parent path, and one only in its depth) | pin (two mutants of `same_group_context`: the path comparison dropped, the depth comparison dropped) | none: added in P12b; read on the commit that adds it | — |
| R-W2-41's `NestedGroupSlicesCache.W2D668_EqualMsgTypeInOtherStorage_ServedFromTheCachedSubTable` (one context whose `msg_type` is equal text at two addresses: the exact hit and the reuse branch serve one sub-table) | pin (the mutant that compares the `msg_type` address and length only) | reduction (4)'s commit | — |
| R-W2-41's `NestedGroupSlicesCache.W2D668_MsgTypeAtOneAddressWithAnotherLength_AnswersThatContext` (two `msg_type` views at one address, different lengths) | pin (the mutant that skips the byte compare on the address alone) | reduction (4)'s commit | — |
| P12b's coverage cells `W2ValidatorGroupRegistration.Step1b_BaseGateAnswersZero_PlainField`, `Step1b_FramingTagInNoGroupStore_FailsClosed` (§5.4 step 1b on hand-built tables, each with and without an envelope) | pin (the first: the mutant that refuses where the base gate answers 0; the second: the mutant that drops `group_store_bit` from step 1b) | none: added in P12b; read on the commit that adds them | — |
| P12b's coverage cells `LoaderDisposition.W2DelimiterOnlyClashAtAMessageKey` (XML), `W2SectionDelimiterOnlyClashOrchestra` (equal member and required sets, different first members) | pin (the mutant that drops the delimiter from `canonical_group_def`'s comparison) | none: added in P12b; read on the commit that adds them | — |
| P12b's coverage cell `LoaderDisposition.W2SectionTwoClashesNameTheFirstOrchestra` | pin (the mutant that makes `SectionGroupSink::record_clash` keep the last clash) | none: added in P12b; read on the commit that adds it | — |
| P13's `W2ValidatorGroupRegistration.Item1_RootScalarStore_OmitsTheMessagesOwnRootGroups` (R-W2-43 (g), R-W2-44 (3): `is_root_scalar` at a message's own root group, at a root scalar, and at a root scalar the same message nests as a group) | RED | (g)'s commit | — |
| P13's `W17/W17Overload.NoRootScalarIsARegisteredRootGroup/*` (the census: every shipped dictionary and `as_table_view` form, through `wire_group_resolve`) | RED | (g)'s commit | — |
| P13's `W17Overload.RootScalarCensusReportsARegisteredRootGroup` (the census on a hand-built table with one such entry) | control | none: read on (g)'s commit | — |
| `W17NoArgument.CanonicalDumpW2Hash`'s literals, re-derived by (g) | RED (each old literal, on (g)'s fix) | (g)'s commit | — |
| P13's `LoaderDisposition.W2SectionComponentTwiceBothOptionalRequiredSetEmpty`, `…Orchestra` (6e's fixtures, both references optional) | pin (`and_scope` called with `true`; `replay` without the AND) | none: added in P13; read on the commit that adds them | — |
| `RunReaders102.MsgGroupRequiredPairsOverrunIsEmpty` | deleted with its accessor (R-W2-43 (a)); `MsgGroupCtxDelimsOverrunIsEmpty` keeps its run-reader assertion (R-W2-43 (e)) | — | — |
| Gate B round 1's §5.5 item 6b: `W2ValidatorGroupRegistration.MembersWithoutADelimiter_AtTheRoot_CountFieldOnly`, `MembersWithoutADelimiter_Nested_CountFieldOnly` (R-W2-57; each bare and by context) | RED | 42e6c02c; the round's RC#2 fix | accepted |
| Gate B round 1's `W2ValidatorGroupRegistration.Item6_DelimiterWithoutMembersConsumesTheCountFieldOnly` (a record with a delimiter and no member, under a set `group_bit`) | pin (the mutant that drops the `members.empty()` term) | none: read on 42e6c02c | `wire_required_field_missing`, the bare definition's delimiter |
| Gate B round 1's `W2ValidatorGroupRegistration.MembersWithADelimiter_WrongFirstTagRefused` | control | none: read on 42e6c02c | the same verdicts |
| Gate B round 1's `CapiGroupDelimiterCtx.W2CommitAcceptsAGroupUnderEachOfItsTwoParents`, `W2EntrySetDataRefusesADataDelimiterUnderEachOfItsTwoParents` (R-W2-57, O-1) | pin (the mutant that skips the context setters for a count tag's second capture) | none: added after P6a's fix; read on 42e6c02c | RED at one parent each: the commit `FIXPP_ERR_TYPE_MISMATCH`, the Data setter `FIXPP_ERR_OK` |
| Gate B round 1's `CapiGroupDelimiterCtx.W2CommitRefusesAWrongFirstFieldUnderEachOfItsTwoParents` | control | none: read on 42e6c02c | refused |
| Gate B round 1's `W2DictLoadCapi.DefinitionClashTheOverlayIntroducesIsRefused`, `EnclosingDelimiterCollisionTheOverlayIntroducesIsRefused` (Codex 2's overlay half: a base that loads and an overlay that brings the fault; the refusal text is asserted, since 098's conflict check maps to the same code) | pin (the first: item 8's message-half deletion arm; the second: the deleted message-side ancestor check) | none: read on 42e6c02c | each loads |
| Gate B round 1's near-miss twins `W2DictLoadCapi.OverlayAddingAScalarBesideTheTwoDefinitionsLoads`, `EnclosingDelimiterNearMissTheOverlayAddsLoads` | control | none: read on 42e6c02c | loads |
| Gate B round 2's `CapiGroupDelimiterCtx.W2CommitAcceptsAGroupWhoseOnlyMemberIsDeclaredElsewhereToo` (siblings under NoP; the header and a root group; a root group and the body's root after it), `W2EntrySetDataRefusesADataDelimiterTwoSiblingsShare` (R-W2-59, O-6) | pin (the mutant that builds the context keys from the de-duplicated run's `group_no_tag`) | none: added after P6a's fix; read on 43b56978's library | RED at one group of a pair: the commit `FIXPP_ERR_TYPE_MISMATCH`, the Data setter `FIXPP_ERR_OK` |
| Gate B round 2's `GroupGetters100.W2SiblingsShareAMember_FlatBothWhole`, `…_NestedBothWhole`, `W2RootAndGroupShareAMember_FlatBothWhole` | pin (the same mutant) | none: as above | RED at one group of a pair: one instance read for two |
| Gate B round 2's `GroupGetters100.W2SiblingsShareTheirOnlyMember_UndeclaredPlace_TypeMismatch` (another message's root, the declaring message's root, a plain member of a group) | pin (the same mutant) | none: as above | RED at one of the two siblings: a cursor, and `group_registered` true |
| Gate B round 2's `W2ValidatorGroupRegistration.SharedMember_EachGroupAtItsOwnDefinition`, `W2SessionCapi.ValidatingSessionReadsEachGroupAtItsOwnDefinition` (its N, M arms) | pin (the same mutant) | none: as above | RED at one group of a pair: `wire_required_field_missing`; not delivered |
| Gate B round 2's `GroupGetters100.W2TwoOccurrences_NestedAtItsOwnDefinition`, `W2ValidatorGroupRegistration.TwoOccurrences_TheOtherOccurrencesMemberEndsTheInstance`, and the live cell's P, Q, XP, XQ arms (two definitions of one count tag under two parents) and LU, LV, XLU, XLV arms (two required sets) | pin (the mutant that gives each key the union of its count tag's occurrences, members or required members) | none: as above | RED: the other occurrence's member kept in the instance and the frame accepted; under the second parent the nested group lost (`FIXPP_ERR_TAG_NOT_FOUND`) |
| Gate B round 2's near misses: `CapiGroupDelimiterCtx.W2CommitRefusesAWrongFirstFieldInAGroupThatSharesItsOnlyMember`, `W2CommitAcceptsSiblingsWithDistinctMembers`, `GroupGetters100.W2Control_SiblingsWithDistinctMembers_FlatBothWhole` | control | none: as above | the same answers |

Not cells, so not in the ledger: §2.6 items 8 and 9.5, §1.5 item 7, §4.5 item 6 and every other mutation arm (Gate B
evidence run on the fixed tree); §5.5 item 7 (a run that enumerates changed verdicts); §2.6 item 11 and §3.5 item 4
(dispositions and the census).

---

## 12. Verification plan

1. **RED first, per issue (v0.8; R-W2-23):** each cell in §1.5, §2.6, §3.5, §4.5, §5.5, §6.3, §7.4 and item 11 below
   is run on its base as §11.2's ledger defines it, and its reading (lane, binary, cell) is recorded before the fix,
   with the `43b56978` reading beside it for a cross-decision cell. A RED that passes on its base is re-designed. A pin
   is recorded with the Gate B mutant that turns it RED, and is never counted as a RED. A control stays green. A
   new-API cell's compile failure on its base is not a RED.
2. **Targeted ctest (Linux, clang debug, then gcc release of the touched targets):** the entries that hold the
   touched sources — `dictionary_pure_tests`, `dictionary_099_tests`, `dictionary_100_tests`,
   `wire_pure_tests`, `wire_dict_tests`, `wire_seed_hook_tests`, `capi_pure_tests`, the new
   `dictionary_reify_empty_view_group_concurrency_test_*` entries and W1's
   `dictionary_reify_shared_empty_view_concurrency_test`. Re-derive the set from the diff (`git diff --name-only origin/main..HEAD -- tests`
   mapped through `compile_commands.json` and `ctest --show-only=json-v1`, the recipe in
   `tests/dictionary/CMakeLists.txt`' 103 note). Select by label (`-L w2`, `-L 736`, plus the buckets'
   labels), never `-R`; the W2 selector is `-L '^w2$'` (§2.6 header, v0.7). Since P15 (R-W2-55 (6)) the label
   equals the entries this recipe derives from the diff; the final-head lanes before it added the five unlabelled
   dictionary entries by an anchored `-R`. Then one full `ctest` on `linux-clang-debug`
   (owner, the delegation's test scope), and the whole pytest suite and every buildless Tier-1 step before the first
   labelled push (memory rule). **The session, conformance, interop and config entries §5.5 item 7 must run**
   (`W5PerShape.MalformedNoHops*` in `tests/session/test_099_establishment.cpp` among them; v0.7, analyze E6) are run
   by that full `ctest`, which is item 7's run; the targeted list above does not hold them.
3. **Sanitizers, targeted only:** `linux-clang-tsan` with `-L 736` and W1's cell; ASan and UBSan on the touched
   buckets above. Not `-L session` or a full sanitizer run.
4. **Benchmarks (`[const §VIII.2]`, `[const §VIII.3]`; Codex C-3, Opus N-4, N-9).** Each changed hot path has a
   bench that exercises it, measured base vs candidate as a paired same-runner A-B-A-B run:
   - D-666-1 / D-666-2 (the validator's gate and resolver): `bench/wire/validator_bench` (`paired` in
     `bench/ci-suite.txt`) and `bench/wire/validate_group_bench` (listed `no`; its `BM_ValidateGroup_NoGroup`,
     `_FirstSeenContext` and `_DivergentContext` cases measure exactly the gate), the latter run by hand.
   - D-666-2's step 2b (the enveloped `validate_group_level` instantiation; Opus r5 N-3): `validator_bench` never
     calls the four-argument `validate` (re-derive: `git grep -n -E 'validate\(' -- bench/wire/validator_bench.cpp`),
     so it does not time that instantiation. `bench/session/on_inbound_frame_bench`'s
     `BM_Session_OnInboundFrame_Fixt_Validated` does: a FIXT.1.1 session, FIXT11 as the session's dictionary and
     FIX50SP2 as the engine's, so its application frames are validated with the envelope. Its binary is `no` in
     `ci-suite.txt`, so it is measured A-B-A-B by hand and its manifest row is unchanged. Its reach check is the
     row's own `SkipWithError`: it fires unless every NewOrderSingle reached `fromApp` with nothing sent, which
     FIXT11 alone cannot deliver (only route selection can; read the file's 099 comment).
   - D-666-1 / R-W2-2 (the read's `wire_group_resolve`, through `dict_hooks::for_table_view`; Opus r3 N-3):
     `bench/wire/typed_read_group_bench`'s existing `BM_TypedReadGroup_Flat2`, `_ModeC2` and `_ModeC8` (the binary is
     `no` in `ci-suite.txt`), measured A-B-A-B by hand against the base with the nested cases below; the manifest row
     is unchanged.
   - D-668-1 (the warm branches of `nested_group_slices`): no bench reaches them today (`typed_read_group_bench`'s
     cases read top-level groups). W2 adds nested cases to `bench/wire/typed_read_group_bench`, through the public
     six-argument overload so they build on the base too: same context exact hit, same context slice reuse, and a
     cold build, each with a counter showing the timed loop hit or reused the cache. Measured by hand; the
     binary's `ci-suite.txt` row is unchanged (its paired status is not this note's decision, and is irreversible,
     `[const §VIII.2a]`).
   - D-685-1, D-665-2, D-686-1 (load time, XML): `bench/dictionary/xml_loader_bench` (`paired`).
   - D-685-1, D-665-2, D-686-1 (load time, Orchestra; Codex r2 2): no bench times an Orchestra load today
     (`git grep -n -i orchestra -- bench` finds only `table_view_footprint_bench`'s `Iterations(1)` defined-tag
     count, not a timing row). W2 adds two timed cases to `bench/dictionary/table_view_footprint_bench.cpp`:
     `BM_TableView_LoadFixLatest` (`fixpp::dict::load_any` of `orchestra/OrchestraFIXLatest.xml`, as the
     defined-tag case loads it) and `BM_TableView_BuildFixLatest` (its `as_table_view()`). The binary is already `no`
     in `ci-suite.txt` and already loads that file, so no binary and no manifest row is added or changed (paired
     status is not this note's decision, `[const §VIII.2a]`). The two functions use only API the base has; they land in
     commit 1, the A tree (v0.7), and are measured A-B-A-B by hand with the rows below.
   - D-665-1, D-665-2 (R-W2-2), D-666-1 and D-666-2 (`as_table_view()`'s build and every by-value copy; Codex r2 2):
     `bench/dictionary/table_view_footprint_bench`'s timed rows `BM_TableView_BuildFix50SP2`, `_BuildFix44`,
     `_BuildFix42`, `_CopyFix50SP2` and `_CopyFix44` (the binary is `no` in `ci-suite.txt`), measured A-B-A-B by hand
     against the base. Both directions are possible: D-665-1 removes the "063 Defect-A" loop's per-message map and
     vectors, while R-W2-2's required vectors, the record-key bitset and the root-scalar store add work and bytes. The
     footprint report (`sizeof`, bytes) stays separate memory evidence, not a timing comparison.
   - D-736-1 (the branch in `set_group_context`): `bench/wire/parser_bench` (`paired`).

   **How every run above is made (v0.7; R-W2-20 adopts R-W1-5's B1 wording as W2's, analyze B1):**
   - **Band:** `[const §VIII.2]`'s +5 %, judged on the minimum per tree (min-per-tree) of each row.
   - **A tree = W2's commit 1 (P0, §11.1).** The new bench cases land in commit 1, whose library is byte-identical
     to the merge-base, so the A tree is commit 1 and nothing is copied into a base tree. The A tree is a temporary worktree on `/mnt/wsl/fixppbuild`, at a
     path padded to the candidate root's length (a different-length path shifts code layout), removed after the run.
   - **Build and run:** preset `linux-clang-release` configured with `-DFIXPP_BUILD_BENCH=ON` in both trees; each
     binary with `--benchmark_repetitions=10`, pinned to one fixed core with `taskset -c`, the same core for both
     trees; A-B-A-B. An A-A round runs first and its spread is recorded; the A-A pair's `.text` sections are compared
     (`objcopy --only-section=.text`, then `cmp`), as W1 §1.4 does.
   - **CI's paired rows** (`validator_bench`, `parser_bench`, `xml_loader_bench`) are read from the job output against
     +5 %; a green sentinel is not compliance.
   - **When:** every hand A-B-A-B run and every CI reading is repeated after the last `git merge origin/main` (P8 moves
     the A side when 108 lands). After a merge the A tree is commit 1 merged with the same `origin/main` (a temporary
     merge in the A worktree, never pushed), so A and B differ only by W2's library change.
   - **An over-band row** is posted in the PR thread with its figures and a recommendation, and the owner's
     ratification there is a merge condition (R-W1-4's route). Nothing is accepted in advance.
5. **Codegen:** the golden tests (v42, v44, v50sp2, vt11, vlatest) must stay green unchanged; the census finds no
   `rule`/`group_no_tag` conflict and no `component_index` conflict on a codegen'd dictionary. A golden that moves
   is a finding, not a regeneration.
6. **Coverage (`[const §IX.1]`):** touched modules `wire` and `dictionary`; every uncovered new or newly reachable
   line gets a recorded assessment, including the narrowed FR-023 sweep (§2.4) and the nested entry-cap arm after
   D-667-1 (§6.3). The validator's empty-definition branch (§5.3), step 1b and step 2b with its base walk (§5.4) have cells of
   their own (§5.5 items 6, 8, 10), so an uncovered line there is a finding, not an assessment.
7. **MSVC `-k 0` (the one sandbox, under `.sandbox-lock`):** the libraries `fixpp_dictionary`
   (`src/dictionary/CMakeLists.txt`), `fixpp_wire` (`src/wire/CMakeLists.txt`), `fixpp_capi_objects`,
   `fixpp_capi` and `fixpp_capi_shared` (`src/capi/CMakeLists.txt`), the generator `fixpp-codegen`
   (`tools/codegen/fixpp-codegen/CMakeLists.txt`), and the test targets `dictionary_pure_tests`,
   `dictionary_099_tests`, `dictionary_100_tests`, `wire_pure_tests`, `wire_dict_tests`, `wire_seed_hook_tests`,
   `capi_pure_tests`, `dictionary_reify_empty_view_group_concurrency_test`,
   `dictionary_reify_shared_empty_view_concurrency_test`, and the D-685-1 sweep's MSVC base run (§3.5). **Added in
   v0.7 (analyze E1):** `fixpp_session` (`src/session/CMakeLists.txt`; `session.cpp` and `fixt_route_set.cpp` include
   `validator.hpp`, the only production instantiation of the enveloped `validate_group_level` and of
   `consume_group`'s base-walk mode); the session test targets whose cells §5.5 item 7 edits (re-derived from the
   diff); `dictionary_group_context_lookup_alloc_gate_test` and `test_validate_gate_alloc_guard` (item 11's cells);
   and the two edited bench binaries, `typed_read_group_bench` and `table_view_footprint_bench`, in the same `-k 0` run
   configured with `-DFIXPP_BUILD_BENCH=ON` (it defaults to OFF; compiled, not timed). `table_view.hpp` is public and
   widely included, so the list is built from `compile_commands.json` over the diff (every target with a translation
   unit that includes a touched header), and the names above are its floor. Re-derive
   from the diff as in item 2; the target names above are read from the CMake files at `43b56978`
   (`git grep -n -E 'add_library\(fixpp|add_executable\(' -- src tools tests`).
   **Amended by R-W2-39:** (i) the bench clause above is false as written: on MSVC a configure with
   `-DFIXPP_BUILD_BENCH=ON` fails at generate while `FIXPP_TRANSPORT_OPENSSL_CRYPTO_LIB`,
   `FIXPP_TRANSPORT_OPENSSL_SSL_LIB` and `FIXPP_TRANSPORT_ZLIB_LIB` are NOTFOUND (the B105 / fixpp#693 shape). The two
   bench binaries are compiled under one configure that gives the three variables a placeholder; a test target that
   links them then fails to link, so the tree is reconfigured with `FIXPP_BUILD_BENCH=OFF` and the three variables
   unset before the test targets are built. (ii) The local run builds the floor above, every target with a changed
   `tests/` source, three session targets (`session_099_establishment_tests`, `session_099_routing_tests`,
   `session_101_tests`) and the two benches. The remaining targets that include a touched public header are not built
   locally; the CI MSVC jobs build them, and the verify record and the PR body say so. (iii)
   `alloc_guard_validate_gate` and `dictionary_100_record_store_oom_test` skip their cells under MSVC debug: both entries
   are recorded as unmeasured there.
8. **Census re-run at Gate B:** §A's v3 scripts over the ten shipped dictionaries and the seeds, extracted from this
   note (§A.2's extraction recipe), seeds first in the same invocation; every seed must report non-zero on its axis
   (§A.2's table) before a zero is believed.
9. **`codegraph sync` in `fixpp-parallel`** after each code-changing step.
10. **Comment claims (Opus N-14):** `.claude/scripts/check-comment-claims.py --root <tree> --base origin/main` over
    the diff (parent repository's script), and a read of every rewritten comment §9 lists: the checker is lexical
    and cannot see a claim inside a runtime string.
11. **Zero allocation on the validator's new probes (`[const §VIII.5]`; Opus r2 N-4).** D-666-1 moves the validator
    from the context overloads to `wire_group_resolve`, the three-bit accessor and the root-scalar probe (outside
    the base-verdict walks of §5.4 steps 1b and 2b, which keep today's probes); the existing
    gate, `GroupContextLookupAllocGate.RepeatedLookupsZeroAlloc` (`tests/dictionary/group_context_lookup_alloc_gate_test.cpp`),
    exercises only `group_member_tags`. W2 adds cells to that file, each looping under its global-new counter:
    `wire_group_resolve` on a registered key, a record-only key and an unregistered key; the three-bit accessor; and
    the root-scalar probe, all on a hand-built table (the target links `fixpp_dictionary` only). Names (v0.7; analyze
    C8): `GroupContextLookupAllocGate.WireGroupResolveZeroAlloc` (the three keys), `.CountTagAnywhereZeroAlloc` (the
    three-bit accessor) and `.RootScalarProbeZeroAlloc`. The whole-path half,
    `validate()` over §5.5 item 4's frames after a parse, goes into `tests/alloc_guard/test_validate_gate_alloc_guard.cpp`
    (ctest `alloc_guard_validate_gate`), which already measures parse plus `validate()` under its interceptor.
    **Known positive:** the probe cells use a message type longer than any standard library's small-string buffer (a
    32-character `msg_type` on the hand-built table), and a mutant root-scalar probe that builds an owned
    `group_ctx_key` (so an owned `std::string`) per call turns them RED. A message type such as `"D"` fits the small
    buffer, so the same mutant would allocate nothing there and the cell could not show it. The same mutant applied to
    `wire_group_resolve`'s query (an owned `group_ctx_key` built per call) is `WireGroupResolveZeroAlloc`'s known
    positive, and the root-scalar probe mutant run through `validate()` is the `alloc_guard_validate_gate` frames' (v0.8;
    R-W2-23's ledger).
12. **Every surface each decision changes, with its witness (root cause 1 of round 2).** A decision is verified
    only where a witness observes each surface it changes, and each witness has a known positive. An empty cell is a
    finding before implementation starts.

    | Decision | Surface it changes | Witness | That witness's known positive |
    |---|---|---|---|
    | D-665-1 | `group_ctx_` from the captures, XML and Orchestra | §2.6 items 1–3; first dump literal (§2.6 item 9.1) | a mutant dropping one member in the registration loop moves the literal |
    | D-665-1 | the FR-023 sweep | §2.6 item 3 and the existing seam cells | the seam drops a message's run and the narrowed sweep refuses it |
    | D-665-1 | the FR-023 sweep's direct cells | §2.6 item 11's disposition of §2.4's recipe | a recipe run on the base with no hit whose function line is `TEST(LoaderDisposition, CyclicAncestorRelationIsAViolationNotATruncatedKey)` is not this recipe |
    | D-665-1 / D-665-2 | each store's member order (records: emission; `group_ctx_`: delimiter, then ascending tag) | first dump literal (§2.6 item 9.1) | each half its own mutant, each moving the literal: one sorts a record's members before `add_record`; one feeds `group_ctx_` the record's emission order instead of ascending tag order |
    | D-665-2 | which capture survives at a message key (`stable_sort`), hence a record's member order where captures differ only in order (Codex r4 2) | census `ORDER_SAMEKEY` (§A); first dump literal (§2.6 item 9.1) | `seed_order.xml`, `seed_orch_order.xml` |
    | D-665-2 | each section record's delimiter | §2.6 item 9.6 | its sorting mutant |
    | D-665-1 / D-665-2 | `as_table_view()` build and copy time | `BM_TableView_Build*` (with `_BuildFixLatest`) / `_Copy*`, A-B-A-B (item 4) | each row calls `as_table_view()` or copies its result (read the row bodies) |
    | D-665-2 | message-key clash (`flush_group_ctx_delims`) | §2.6 items 4, 5 | §2.6 item 8's message-half deletion |
    | D-665-2 | section-key clash (`SectionGroupSink`) | §2.6 item 6 | §2.6 item 8's section-half deletion |
    | D-665-2 (R-W2-21, v0.7) | one group definition reached twice at a section key, refused at the reference | §2.6 item 6b (both orders); census `665S_REQREF` | §2.6 item 8's reference-check deletion; `seed_orch_req.xml`, `seed_orch_req_ref.xml` |
    | D-665-2 (R-W2-21, v0.7) | the reference check compares derived required sets, not raw `presence` | §2.6 item 6c (Orchestra and XML controls); `seed_orch_req_ref_ctl.xml` reads zero | §2.6 item 8's raw-`presence` arm turns 6c.1 RED |
    | D-665-2 (R-W2-24, v0.8) | a section group's members where a component is met again at the same path by a second group definition (the replay) | §2.6 items 6d.1–6d.3; census `665S_COMPACC` | §2.6 item 8's replay-deletion arm; `seed_665s_compacc.xml`, `seed_orch_665s_compacc.xml`, `seed_orch_665s_compacc_empty.xml` |
    | D-665-2 (R-W2-22, v0.8) | a section record's required set where one group references a component twice (the union) | §2.6 item 6e (6e.1, 6e.2 RED; 6e.3 pins); census `665S_COMPREF` | §2.6 item 8's replay-deletion arm (6e.1, 6e.2) and overwrite arm (6e.3); `seed_665s_compref.xml`, `seed_orch_665s_compref.xml` |
    | D-665-2 (v0.7, C3) | the section walks' required bits (`scope` plumbing; `SectionWalk::component` and `::group` since R-W2-43 (b)) | §2.6 items 6 (required-only twin) and 6b; census `665S_REQ` | `seed_665s_req.xml`, `seed_orch_665s_req.xml` |
    | D-665-2 (R-W2-2) | required sets at three sites | §2.6 item 9.4; second dump literal (9.3) | §2.6 item 9.5's one-store mutant |
    | D-685-1 | XML and Orchestra `append_run` survivor | §3.5 items 1, 2 (each loader) | §3.5 item 1's helper cell and its `std::ranges::sort` mutant |
    | D-685-1 / D-665-2 / D-686-1 | XML load time | `xml_loader_bench` (`paired`) | the row loads shipped XML through `XmlLoader` |
    | D-685-1 / D-665-2 / D-686-1 | Orchestra load time | `BM_TableView_LoadFixLatest` (item 4) | it loads `OrchestraFIXLatest.xml` through `load_any` |
    | D-686-1 | message-side parent / ancestor | §4.5 items 1, 2; census `686any`, `686anc` | §4.5 item 6's message-side arms; `seed_686fs.xml`, `seed_686anc.xml` |
    | D-686-1 | section-side parent / ancestor | §4.5 items 3, 3b; census `686sec`, `686sec_anc` | §4.5 item 6's sink arms; `seed_686sec.xml`, `seed_orch_665s.xml`, `seed_orch_686sec_anc.xml` |
    | D-686-1 (R-W2-4) | the deleted 072 block | §4.5 item 4; census `686pool` | restoring the block; `seed_686pool.xml` |
    | D-666-1 | the validator's gate and nested probes (verdicts) | §5.5 items 1–5 | §5.5 item 5's base RED at FIX 4.4 `D` / 802 |
    | D-666-1 | the empty-definition branch | §5.5 item 6 | its early-return mutant |
    | D-666-1 (R-W2-57) | the no-delimiter half of the same branch | §5.5 item 6b | the mutants that drop either term of its condition |
    | D-666-1 | allocation on the new probes | item 11's cells | item 11's two mutants |
    | D-666-1 / D-666-2 | validation time | `validator_bench` (`paired`), `validate_group_bench` by hand | the `_NoGroup` / `_FirstSeenContext` / `_DivergentContext` cases call the gate |
    | D-666-2 (R-W2-16) | validation time with an envelope (the enveloped `validate_group_level`) | `BM_Session_OnInboundFrame_Fixt_Validated`, A-B-A-B by hand (item 4) | its `SkipWithError` unless every NewOrderSingle reached `fromApp` on the FIXT route |
    | D-666-1 / R-W2-2 | the read's `wire_group_resolve` (through `for_table_view`) | `BM_TypedReadGroup_Flat2`, `_ModeC2`, `_ModeC8`, A-B-A-B by hand (item 4) | each row's warm-up checks the expected slice count and skips with an error otherwise, so the timed loop runs the resolver |
    | D-666-2 | the root-scalar store | §5.5 items 1, 2 and 9; the R-W2-43 (g) census (a shipped dictionary's store is empty, so the second dump literal cannot see the fill) | §5.5 item 1's base RED |
    | D-666-2 (R-W2-13) | the route-table and v50 framing forms | §5.5 item 5 over every form; §5.5 item 8; census `HOPS_CTX` | item 8's step-1b mutant; `seed_hops.xml` |
    | D-666-2 (R-W2-14) | hand-built tables with context-only keys | §5.5 item 9 | its base RED |
    | D-666-2 (R-W2-16, R-W2-17, R-W2-19) | `validate(…, envelope)` on a FIXT route: step 2b, the base gate, the base walk and step 2b's place before step 3 | §5.5 item 10; §5.5 item 5's enveloped arm (a pin for step 2b's removal; the witness of its over-reach) | item 10's mutants: step 2b deleted turns every frame RED; nested probes through the resolver turn frame (iii) RED; steps 2b and 3 swapped turn frame (vi) RED. Item 5's: step 2b's predicate widened to `true` turns the enveloped arm RED at a FIX 5.0* root-unexpected tag |

    D-736-1, D-667-1 and D-668-1 change one surface each, and §1.5, §6.3 and §7.4 already pair each cell with its
    mutation or flip (D-668-1's null-row scan rule: §7.4 item 4b and its skip-null mutant).
13. **Fuzz smoke (`[const §VII.7]`; v0.7, analyze E2).** W2 touches parser-adjacent modules (the validator walk, the
    nested slice cache, both loaders), so `/speckit-verify` runs the at-least-10-minute corpus run on the harnesses
    that reach the touched code: `fuzz_wire_validator` (its enveloped route included), `fuzz_wire_nested_slice`,
    `fuzz_wire_parser`, `fuzz_dict_xml_loader`, `fuzz_orchestra_loader` and `fuzz_dict_overlay` (re-derive:
    `grep -n -o -E 'add_executable\(fuzz_[a-z_]+' tests/fuzz/CMakeLists.txt`). W2 adds corpus seeds for the new
    refusal shapes (§2.6 items 4–6b; §4.5 items 1–3b) and for the 802-at-root ending (§5.5 item 4). The 457
    seed is dropped (R-W2-38): the harness's FIX 4.2 test dictionary cannot build that frame. No new
    harness: no new parser surface lacks one.

---

## 13. Rulings

### 13.1 Applied (orchestrator, 2026-12-01: R-W2-1..6 on v0.1's Q-1..Q-6; R-W2-7..12 on v0.2's proposals; R-W2-13..15 on v0.3's; R-W2-16 on round 4's finding; R-W2-17..19 on v0.5's; R-W2-20..21 on the `/analyze` of v0.6; R-W2-22..24 on v0.7's open point and the scoped review of v0.7; R-W2-25..29 on implementation escalations from P0, P2 and P4; R-W2-30..54, 2026-12-02, on escalations from P5 to P12d, the benches, `/simplify`, the test scope, P14a, P14b and P14b's report; R-W2-55 to R-W2-61, 2026-12-03, on P14c, the verify run, the completeness audit, P15 and Gate B rounds 1 to 3; R-W2-45, R-W2-48 and R-W2-50 are the owner's)

| Ruling | Raised in | Applied as |
|---|---|---|
| R-W2-1 — option (c): a count tag met where its context does not register it is a plain field when that level declares it as a scalar, otherwise `wire_unexpected_tag` | Q-1 | D-666-2 (§5.4); `B-666-1` |
| R-W2-2 — `group_record` gains a required set; abidiff runs; the public-header change is recorded | Q-2 | D-665-2's definition at three sites, compared in canonical form (§2.5); §10's ABI procedure; `B-665-3` |
| R-W2-3 — hand-built `table_view`s are not guarded; FR-005a stays in L-063-4 | Q-3 | §4.3 option C; §8's L-063-4 amendment |
| R-W2-4 — the first-seen 072 guard is deleted, with a cell showing a dictionary it alone refused now loads | Q-4 | D-686-1 (§4.4); §4.5 item 4 |
| R-W2-5 — one C-ABI minor for W2, BREAKING-behaviour; the second of 108 and W2 to merge takes the next number | Q-5 | §6.2, §8's C-ABI list, §11 |
| R-W2-6 — the arm-1 occurrence store stays; its redundancy with `group_ctx_` is recorded | Q-6 | §2.4; §2.6 item 9.4 pins it as an invariant |
| R-W2-7 — the FR-023 sweep narrowed to "each count tag has at least one capture record in its message" | v0.2 §13.2 (Opus r1 N-1) | §0 C10, §2.4, §2.6 item 3 |
| R-W2-8 — D-686-1 at every ancestor | v0.2 §13.2 (Opus r1 N-3) | D-686-1, §4.4; §4.5 items 2, 3b, 6; `B-686-1` |
| R-W2-9 — a private "has a record key" bitset inside `wire_group_resolve`; R-W2-41 (1) adds that the validator's two probes ask `count_tag_anywhere`, the same three bits, before the resolver | v0.2 §13.2 (Opus r1 N-4) | D-666-1, §5.3, §5.4's root-scanner order; §5.5 item 6 |
| R-W2-10 — the root-scalar record keyed `(msg_type, tag)`, captured at level 0 | v0.2 §13.2 (Codex r1 C-1) | D-666-2, §5.4 (its shape: R-W2-15) |
| R-W2-11 — the three-case rule for cached nested sub-tables (null / failed / healthy) | v0.2 §13.2 (Codex r1 C-4) | D-668-1, §7.3; §7.4 item 3 |
| R-W2-12 — the canonical-dump extension lands as W2's first commit | v0.2 §13.2 (Opus r1 N-2) | §2.6 item 9; §11.1 P0 |
| R-W2-13 — option (a): validator step 1b walks a framing count tag the resolver does not register with the bare definition (its body superseded by R-W2-18) | v0.3 §13.2 (Opus r2 N-1) | D-666-2 step 1b (§5.4); §5.5 items 5, 8; `B-666-1` |
| R-W2-14 — option (a): a hand-built table with no root-scalar store fails closed | v0.3 §13.2 (Opus r2 N-3) | D-666-2 (§5.4); §5.5 item 9; `B-665-3` |
| R-W2-15 — option (a): the root-scalar store is a set of depth-0 `group_ctx_key`s probed through `make_ctx_query` | v0.3 §13.2 (Opus r2 N-4) | D-666-2 (§5.4); §10; §12 item 11 |
| R-W2-16 — option (b), the R-W2-13 precedent: a tag Step 1 admits through the session dictionary that the application table does not register at the root gets the base verdict; pinned cell and a mutant; option (a) filed as a labelled issue | targeted round 4 (Codex r4 1, Opus r4 root cause 1) | D-666-2 step 2b (§5.4); §0 C15 and recipe 6; §5.5 items 5 (enveloped arm) and 10; `B-666-1`; §11; §12 |
| R-W2-17 — option (i): step 2b's base walk, `consume_group` in a second mode reading the three-argument context overloads at every level of the group | v0.5 §13.3 | D-666-1, D-666-2 (§5.4 step 2b); §5.5 item 10 frame (iii) and its nested-probe mutant |
| R-W2-18 — option (i): step 1b enters the same base-verdict step (the base gate, then the base walk) | v0.5 §13.3 | D-666-2 step 1b (§5.4); §5.5 item 8 |
| R-W2-19 — option (i): step 2b before the root-scalar step | v0.5 §13.3 | D-666-2 (§5.4's root-scanner order); §5.5 item 10 frame (vi) and its swap mutant; `B-666-1` |
| R-W2-20 — the note amended before implementation for D1, B1, C2–C7, E1–E3 and F1 (R-W1-5 precedent); R-W1-5's B1 bench wording adopted as W2's; the analyzer's phase list replaces §11's plan; the LOWs at implementation (v0.7 applies C8, E4–E6 and F2–F4 now, where cheap) | issue-mode `/analyze` on v0.6 | "### v0.7 delta" (every changed section listed there) |
| R-W2-21 — analyze C1, option (b): a group definition referenced at one section key with two required scopes is detected at reference time, without walking it twice, and refused as a D-665-2 clash; the census models the visited dedup; the v0.7 delta gets one scoped Codex Gate A review (R-W1-6 precedent) | `/analyze` C1, Escalation 2 | D-665-2 row; §2.1; §2.5 (the section walks' scope plumbing and the reference-time check; XML cannot fire); §2.6 items 5, 6, 6b, 6c, 8; §8 `B-665-2`; §10; §11.1 P6a; §12 item 12; §A |
| R-W2-22 — a component referenced twice inside one section group at one path: the section record takes the UNION of the references' required bits, as the message expansion does, at the revisit point, without re-walking; census `665S_COMPREF`; a RED cell | v0.7's open point (§2.5); scoped review of v0.7, Codex P1 1 | the replay's OR rule (§2.5, v0.8); §0 C16; §2.6 items 6e and 8's overwrite arm; `B-665-2`; §11.1 P6b; §12 item 12; §A `665S_COMPREF` |
| R-W2-23 — analyze B2: each cell's base is the parent of the commit carrying its fix, with a `43b56978` reading for cross-decision cells; a ledger classing each cell RED / pin / control / new-API, applied in P0; the v0.7 bench parameters ratified | scoped review of v0.7, Codex P1 2 | §11.2 (the ledger); §11.1 P0 and its opening paragraph; §12 item 1; v0.7's "Not applied" paragraph removed; the bench half was already in §12 item 4 |
| R-W2-24 — a visited component reference replays the component's cached direct-level projection (tags and intrinsic required bits) into the CURRENT accumulator with the current reference scope; census axis and seeds; RED cells per loader; reverse-order pin; deletion mutant | scoped review of v0.7, Codex P1 3 | D-665-2 row; §0 C16 and recipe 8; §2.1; §2.5 (the replay); §2.6 items 6d, 6e.3 and 8's two new arms; `B-665-2`; §10; §11.1 P6b; §12 item 12; §A `665S_COMPACC` and three seeds |
| R-W2-25 — §2.6 item 9.1 as written is false against source (the framing and extra-pairs forms mark extra tags defined); the four stores join `canonical_dump`, the literals are re-derived on the unchanged library, and the two `W17Overload` whole-store cells assert the `defined_tags` set equations directly | P0 escalation | §2.6 item 9.1; P0b's test-only commit (the bench A tree stays commit 1) |
| R-W2-26 — D-667-1 kept: a nested sub-table is built under the root's `Config`; a nested read can now answer `FIXPP_ERR_WIRE_LIMIT_EXCEEDED` where the base answered OK, and the reverse, both recorded as BREAKING-behaviour under C-ABI 1.21; §6.2's "by construction" bullet deleted; the Data-split probe shape filed as its own issue | P2 escalation 1 | §6.2; `message.h` row 2 and the B&L at P11 |
| R-W2-27 — the `message.h` "defensive" paragraph's removal and §7.4 item 3's adjustments (the Data-split construction; every request a multiple of the row size) accepted | P2 escalations 2 and 4 | §6.2; §7.4 item 3 |
| R-W2-28 — the five D7-built cells that passed without testing their named condition re-targeted to a construction that still exercises it; their failure strings and the `d7_nested` helper comment corrected | P2 escalation 3 | §11.2's R-W2-28 row; the start of P4 |
| R-W2-29 — §3.5 item 1's sweep keeps all its shapes; §13.1 gains R-W2-25..29; R-W2-26's §6.2 deletion applied; `offset_table.cpp`'s nested-build comment states the condition; `w2` appended to `capi_pure_tests` and `wire_dict_tests`; §11.2's R-W2-28 row accepted | P4 escalations | §3.5 item 1; §6.2; §13.1; `tests/capi` and `tests/wire` CMake files; the start of P5 |
| R-W2-30 — `Divergent100` (C) relabelled as pins; `group_ctx_delimiter_impl` deleted; the FR-023 message states the new condition | P5 escalations | the (C) cells; §6.2; the loaders' finalize; P6a |
| R-W2-31 — the (B) cells re-targeted or pinned; cells for two unwitnessed checks; unreachable branches recorded; P7 branches on the clash kind | P6a escalations | §2.5's unreachable list; §2.6; §11.2; `throw_group_ctx_clash` |
| R-W2-32 — the XML (B) renames; §4.5 item 3b's XML twin; the `43b56978` substitution | P6b escalations | §4.5 item 3b; `B-665-2`; P7 |
| R-W2-33 — the W3 header-expansion re-target; "an enclosing group" wording; W2 does not wait for 108 | P7 escalations | §4.5; `B-686-1`; P11; P8 last |
| R-W2-34 — §5.5 item 3 on hand-built record-only keys; the fail-open window allowed on the unpushed branch only | P9 escalations | §5.5 item 3; P10a, P10b |
| R-W2-35 — items 8 and 10 as pins; public forwarders with the pre-W2 signatures; two accessors listed | P10 escalations | `consume_group` / `validate_group_level` forwarders; §10; `B-665-3` |
| R-W2-36 — the C-ABI BREAKING clauses witnessed at the C surface; `L-100-1`'s section-key shapes get cells | P11 escalations | `tests/capi`; §11.2; `L-100-1` |
| R-W2-37 — the missing `w2` labels; the stale code-generator bootstrap filed as an issue | P12a | the CMake label appends; §12 |
| R-W2-38 — the cyclic-reference overflow is fixpp#650's; the fuzz campaign recorded as not clean for it | P12b | §12 item 13; the verify record |
| R-W2-39 — the MSVC leg accepted at the targets built; the MSVC bench clause amended; the sizes kept as a recipe | P12b, P12c | §12 item 7; `B-665-3` |
| R-W2-40 — no over-band bench row is approved; one cost-attribution pass first | P12c benches | §12 item 4; the PR thread |
| R-W2-41 — reductions (1) and (4) implemented; (2) and (3) only if counts require them | cost attribution | §5.3, §5.4, §7.3; §11.2 |
| R-W2-42 — (2) and (3) not done; the lanes owed on the final head | P12d | §12; the quiet-window run after P8 |
| R-W2-43 — the `/simplify` triage: items (a) to (k) accepted | `/simplify` | P13: D-736-1, §1.4, §2.4 to §2.6, §5.4, §10, §11.2; `B-384-2`, `B-665-3`, `B-666-1`, `B-685-1` |
| R-W2-44 — P13's clarifications of R-W2-43 | P13 escalation | (g)'s RED cell and census; the forwarder's root-context-only rule; (h)'s guard ahead of both cache writes |
| R-W2-45 — the owner's test scope: one full `ctest` per lane, on `linux-clang-debug`, on the final head; every other lane targeted (the feature's label plus the binaries the diff touches) | owner | §12 items 2, 3, 6, 7: P14b's lanes; pytest, buildless Tier 1, the paired benches and abidiff are kept |
| R-W2-46 — P13 accepted; the order of what is left: the bench trees, the quiet-window run, R-W2-42's lanes; the four binaries without a ctest entry run whole beside the full `ctest` | P13 report | P14a; P14b |
| R-W2-47 — the bench state of §12 item 4 after P14a: `validator_bench` has no row over the band; `BM_TypedReadGroup_Flat2` is over; `BM_TableView_CopyFix50SP2` is not settled and is treated as over; `BM_TableView_CopyFix44` is treated the same way. All three go to the owner | P14a benches | §12 item 4 (an over-band row); the PR thread; supersedes R-W2-40's list of rows; itself superseded by R-W2-49 and R-W2-50 |
| R-W2-48 — the three rows of R-W2-47 are run again in a window the owner keeps steady, under a rule written before the start, with no repeat after it | owner | P14a's final bench run |
| R-W2-49 — the final bench run, the reading of record: `BM_TypedReadGroup_Flat2` and `BM_TableView_CopyFix50SP2` are over the band, `BM_TableView_CopyFix44` is not, no row is unsettled; replaces R-W2-47's "not settled" | P14a, final bench run | §12 item 4; the PR thread |
| R-W2-50 — the owner ratifies those two rows over the +5 % band on R-W2-49's reading at 758ec9f1; a later `src/` or `include/` change on either path measures its row again, and the ratification does not carry to a worse figure | owner | §12 item 4's merge condition: written into the PR thread when the PR opens |
| R-W2-51 — `tools/capi_freeze.sha256` refreshed for the four C headers C-ABI 1.20 changes; the uncovered added lines of `SectionWalk` accepted as unreachable behind fixpp#650 | P14b-F1 | `tools/capi_freeze.sha256`; §12 item 6; the PR body names the edit |
| R-W2-52 — the live records that cite the renamed C-ABI version cell name the 1.20 one; `CA-004` gains its W2 clause; `brain/components/c-api.md`'s 1.20 section gains its gate files | P14b-F2 | `B-103-1`, `B-105-7`, `B-106-6`; `CA-004`; the brain page |
| R-W2-53 — the two `clang-format` hunks in `tests/dictionary/test_100_registration_records.cpp` applied as one formatting-only commit; `dictionary_100_tests` rebuilt on clang-debug and run whole; the full `ctest` at a97791c6 stays the reading of record | P14b-F3 | that test file; the PR body names the commits after a97791c6 and what was re-run |
| R-W2-54 — P14b accepted; the rename credit in `B-103-1`, `B-105-7` and `B-106-6` stays on `B-666-1`, which names `CapiVersion.CApiVersionIsExactly_1_20_0` as a witness; then MSVC on the touched targets | P14b report | `B-666-1`; P14c |
| R-W2-55 — P14c accepted; #763 to #767 filed; the verify run; **P15 before the PR**: the stale FR-023 comments, the owed mutant arms, the generated headers at the head, the required-vector bytes, item 2's cells compared with the read, the `w2` label on five more dictionary entries, the records (G-3, G-5, G-7, G-13), and the static tools on the changed `src/` TUs with a seeded known positive each; no QuickFIX counterparty cell, disclosed in the PR body | the verify run; the completeness audit | P15; §5.5 item 2; §11.2; §12 item 2; `B-685-1`, `B-686-1`, `L-063-4`, `L-062-3`; `CA-011`, `D-011`, `W-014`; the verify record |
| R-W2-56 — P15 accepted; `wire_dict_tests`, the one binary whose source changed after its lanes, is built and run whole on linux-gcc-release, ASan, UBSan and MSVC debug before the push; no TIMEOUT property on the concurrency entries | P15 report | the verify record; no note section |
| R-W2-57 — Gate B round 1 on PR #768: O-1 (the C writers move with D-665-1 and nothing declares it) is a P2 that may not be waived (`[const §X.7]`); O-2 takes shape A (a registered definition with no delimiter: the count field only, the base's verdict); Codex 1 and Codex 2's Orchestra half waived; the overlay half of Codex 2, O-3, O-4 and O-5 fixed; step 2b's reach recipe re-run for Orchestra FIX Latest; the validator's bench rows re-timed in a quiet window, the ratified rows not on this path | Gate B round 1 | §0 (the writer row, recipe 9); §5.3; §5.4's table; §5.5 item 6b; §8 `B-665-1`, `B-665-3`; §10; §11.2; `B-215-1`, `B-666-1`; `CA-004`, `CA-009`, `CA-010`, `D-007` |
| R-W2-58 — Gate B round 1's fixes accepted at d625777a; the re-time of `validator_bench`, `validate_group_bench` and `on_inbound_frame_bench` did not start (no quiet window) and stays owed before the merge (merge condition MC-1); `version.h`'s writers bullet goes to the past tense | GB1 report | `version.h`; the PR body |
| R-W2-59 — Gate B round 2: O-6 (the 1.20 text states the issue's shapes instead of the condition the store change moves) is a P2 that may not be waived, fixed by one mechanism sentence used everywhere and by cells with base REDs, with no `src/` change; Codex 1 rejected (a null pointer plus 0 is defined in C++); Codex 2 is MC-1; Codex 3, Codex 4 and O-7 ride with the round; O-8 is the PR body | Gate B round 2 | §0 recipes 9 and 10; §8; §10; §11.2; §14 item 4; `B-665-1`, `B-215-1`; `CA-009`, `CA-010`, `W-014`; `version.h`, `message.h`, `session.h`; `table_view.hpp`'s DUAL-STORE note |
| R-W2-60 — Gate B round 2's fixes accepted at 7b363cde; "trailer" in the condition rests on a probe against the base, with a cell only if another fixer round runs; the required-member half's one witness (the live C session cell) is accepted; `B-665-3`'s `group_store_bit` sentence is false and is corrected | GB2 report | `B-665-3`; §10 |
| R-W2-61 — Gate B round 3 converged (P1 = 0, no unwaived P2); O-9 (effect (5)'s examples deleted, the rule kept), O-10, O-11 and `B-665-3` with §10's twin go into one pre-push docs commit, read by the orchestrator, with no further review round; the paired re-time (MC-1) runs after it | Gate B round 3 | `version.h`, `session.h`; `B-665-1`, `B-665-3`; §0 recipe 10; §10 |

### 13.2 Options weighed for R-W2-13..16 (R-W2-13..15 proposed in v0.3, R-W2-16 in round 4's judge; recorded 2026-12-01 as recommended)

- **R-W2-13 (Opus r2 N-1): the FIXT NoHops registration under D-666-2.** (a) A root-scanner step 1b: a tag the
  resolver does not register, with `is_fixt_framing_tag(t) && group_bit(t)`, is walked as a group with the bare
  definition (§5.4; the body applied v0.3–v0.5, superseded by R-W2-18, §13.3); (b) make `wire_group_resolve` register a framing count tag at the root by the same predicate, so
  the read changes too; (c) write `set_group_first_ctx(mt, {}, 627, 628)` and members at every message root in the
  `route_table` block; (d) accept the Reject and record it in `B-666-1`. **Recommendation: (a).** It keeps the base
  verdict exactly (the base's context overloads answer the bare definition on this miss), matches QuickFIX (NoHops is a
  header field parsed as a header group, `Message::isHeaderField`), fires for framing count tags only, and moves no
  store and no read answer. (b) changes the read and breaks 100's comparison invariant between `wire_group_resolve`
  and `group_registered` at every key, for a custom-only shape: the read's half is filed as a lead instead. (c) fires
  on every shipped route table whose header does not declare NoHops (§5.4's recipe), writes new `group_ctx_` keys there (a move R-W2-12 calls a
  finding), sets `ctx_key_bit(627)` and so turns arm 3 off for 627 at every non-root path, and moves the read on FIXT
  sessions, which parse with the same table (`route.entry.owner`). (d) is a regression against the FIXT.1.1 standard
  header for every custom FIX 5.x dictionary that references `HopGrp`, and a deviation from QuickFIX with no
  correctness gain.
- **R-W2-14 (Opus r2 N-3): a hand-built table's root-scalar default.** (a) Fail closed: a table that fills no
  root-scalar store answers "not a root scalar", so a context-only count tag at an unregistered root is refused
  (§5.4); (b) fail open: an empty store answers "a root scalar" for every tag, which restores the base's plain-field
  verdict for builder users. **Recommendation: (a)**, recorded in `B-665-3` with the new accessor. It is R-W2-1's
  verdict on the only information such a table states, it is R-W2-3's "a hand-built table is the caller's
  responsibility", and the builder's root-scalar method gives the caller the way to state a scalar. (b) makes an
  empty store mean the opposite of a filled one, so a table built by `as_table_view()` for a dictionary whose
  messages declare no root-level count tag would accept every misplaced count tag: the #666 defect again, by
  construction.
- **R-W2-15 (Opus r2 N-4): the root-scalar store's shape.** (a) `std::unordered_set<group_ctx_key, group_ctx_hash,
  group_ctx_equal>` with depth-0 keys, probed by `make_ctx_query(mt, {}, t)`; (b) a per-message sorted span of tags
  searched by `std::ranges::binary_search`, beside a per-message index. **Recommendation: (a)**: it reuses the
  transparent hash and equality that keep `group_ctx_` allocation-free, needs no second per-message index, and is
  probed only on malformed or scalar-reuse traffic (§5.3's cost). §12 item 11 is its allocation witness.
- **R-W2-16 (Codex r4 1, Opus r4 root cause 1): a session-header tag on a FIXT route.** (a) The session dictionary as
  the authority at the root: a tag Step 1 admitted through the envelope resolves against the envelope's
  `wire_group_resolve` (its section-record arm answers for any message type) and is walked with the envelope's
  definition, `consume_group` taking the authority table as a parameter; QuickFIX parity. (b) The base verdict for
  such a tag (§5.4 step 2b). (c) Accept the refusal, pin it, and name it in `version.h`'s W2 entry. **Ruled (b)**:
  it keeps today's verdict on both shapes and adds a step, not a parameterised walk Gate A has not reviewed; the
  authority gap it leaves is pre-existing, not W2's, and is filed as (a). (c) refuses valid traffic for no gain.

### 13.3 Options weighed for R-W2-17..19 (proposed in v0.5; recorded 2026-12-01 as recommended)

Each is a design choice the round-4 fix forces that R-W2-16 does not settle, weighed by the standing rules
(FIX documents first; QuickFIX C++ where copying it has no downside; correctness first; deviations to the B&L; the
class fixed by construction), and ruled as recommended (the rulings record, 2026-12-01; §13.1).

- **R-W2-17: how step 2b walks a group below its root.** (i) The base walk: `consume_group` in a second mode whose
  definition and nested probes come from the three-argument context overloads (the base's probes, over W2's stores),
  at every level of that group (§5.4); (ii) W2's resolver walk below the root, with the difference recorded.
  **Ruled (i).** R-W2-16's ruling is "the base verdict"; under (ii) a nested count tag that the
  application table reaches by context elsewhere becomes a plain member inside a step-2b group, so a frame the base
  rejects for its nested count (§5.5 item 10, frame (iii)) would pass. (i) keeps the verdict by construction, costs a
  second instantiation and no branch on the resolver walk, and has a mutant that shows it (item 10). The FIX
  documents do not address a custom session-header group; QuickFIX's answer is option (a) of R-W2-16, filed.
- **R-W2-18: step 1b enters the same base-verdict step.** (i) Step 1b's entry predicate (`is_fixt_framing_tag(t) &&
  group_bit(t)`) unchanged, its body replaced by step 2b's: the base gate, then the base walk; (ii) step 1b as
  R-W2-13 applied it (the bare definition at the root, W2's resolver below it). **Ruled (i).** R-W2-13's
  stated intent is today's verdict exactly; (ii) departs from it on a table where `group_bit(627)` is set while the
  bare store has no entry (the base gate answers 0, a plain field; (ii) walks with delimiter 0 and reports the count),
  and below the root wherever a member of the bare NoHops definition is a count tag the application table reaches by
  context. Neither is reached by a shipped table (NoHops's members are not count tags: `grep -n NUMINGROUP
  src/dictionary/fixt_framing_table.hpp`), so on shipped tables (i) and (ii) answer alike and §5.5 item 8's cell and
  mutant stand unchanged; (i) makes the two verdict-keeping steps one construction.
- **R-W2-19: step 2b's place, before the root-scalar step.** (i) Step 2b before step 3, as applied: a tag the
  envelope admits gets the base verdict even where the application message declares it as a root scalar; (ii) step 3
  first, so such a tag is a plain field, R-W2-1's answer on every other route. **Ruled (i)**, because
  R-W2-16 rules the base verdict for every tag Step 1 admits through the envelope and the resolver does not register
  at the root, and a root scalar is not registered. The cost is that R-W2-1's scalar-reuse fix (§5.5 item 1) is
  withheld for that one shape on a FIXT route: a tag that is a session-header tag, a root scalar of the application
  message, and a count tag elsewhere in the application table, all three in custom dictionaries. Recorded in
  `B-666-1`. (ii) would have kept R-W2-1's correctness over R-W2-16's literal scope there, moving step 2b
  below step 3. Under the ruled (i), §5.5 item 10's frame (vi) and its swap mutant pin the order (Opus r5 N-2).

## 14. Where this note contradicts the scope pass

1. **#685 is reachable on a shipped dictionary** (`FIX50.xml`, the `component_index` axis; §3.1). The scope pass
   left reach unverified; the batch line says "latent, custom".
2. **#736 has a third writer:** `offsets().nested_group_slices` with a caller-supplied slice pushes into
   `nested_cache_` and builds a sub-table on the default resource (§1.1). The scope pass said `nested_cache_` is
   not reached.
3. **#666 changes verdicts on shipped dictionaries** (a count tag at an unregistered level; §5.1). The scope pass
   put its reach at custom dictionaries and hand-built tables.
4. **#665's fix also fixes #685's membership effect**, because `group_ctx_` members come from the de-duplicated
   run (§2.1); the scope pass listed them as separate surfaces. *(Gate B round 2, O-6: §8 and the headers did not carry
   this. They do now, as `B-665-1`'s shared-tag condition.)*
5. **#667 changes a documented C-ABI result** (`message.h` row 2), so the ABI trigger applies (§6.2); the scope
   pass listed the wire triggers only.
6. **#736's W1 control already exists** (`ReifySharedEmptyViewConcurrency.*`); the scope pass proposed a new one.
7. **The D7i cells are in more than one file**, and a C-ABI D7ii control exists too (§6.3; re-derive with
   `git grep -n -E 'D7ii?_' -- tests`).

---

## Gate A

Each round's applied findings and disagreements are recorded here, newest first.

### Round 7 (2026-12-01; the scoped Codex re-review of the v0.8 delta: CONVERGED)

- Codex P1=0 P2=0 P3=1. It confirms round 6's three P1s closed. A scoped review by R-W2-22..24; no Opus triage was made
  for it. Review: parent `research/reviews/codex_665_666_667_668_685_686_736_7_group_context_review.md`. P0 started after
  it.

| Finding | Where it is applied |
|---|---|
| P3: §2.6 item 6d.3's XML empty arm was described as impossible to isolate; a dictionary with `<messages/>` and no message isolates it | §2.6 item 6d.3's XML message-free twin and its §11.2 row; the same premise in §4.5 items 3 and 3b at P7 (R-W2-32) |

### Round 6 (2026-12-01; the scoped Codex review of the v0.7 delta: BLOCK)

- Codex P1=3 P2=0 P3=0. No Opus triage was made for it; the orchestrator ruled on each finding. Review: parent
  `research/reviews/codex_665_666_667_668_685_686_736_6_group_context_review.md`. Status v0.8.

| Finding | Ruling | Where v0.8 applies it |
|---|---|---|
| P1 1: R-W2-22 left open in the note though ruled | R-W2-22 | §2.5's component replay; §2.6 item 6e and item 8's overwrite arm; §11.1 P6b |
| P1 2: R-W2-23 (analyze B2) contradicted, not applied | R-W2-23 | §11.2, the cell ledger; §12 items 1 and 11 |
| P1 3: the section walk's `(definition, path)` dedup drops a component's members when a second group definition meets it at one path | R-W2-24 | §0 C16 and recipe 8; §2.5's replay; §2.6 item 6d; §A's `665S_COMPACC` axis and seeds |

"### v0.8 delta" lists every section the three rulings changed.

### Round 5 (2026-12-01; loop instance 2, round 2: CONVERGED)

- Round 5 applied 2026-12-01: Codex P1=0 P2=0 P3=0; Opus post-judging P1=0 P2=0 P3=7. Gate A converged on design (neither reviewer has a P1 or a P2); v0.6 applies the seven P3s and the mechanical fold, with no round 6 (the judge's closing recommendation). Owner-delegated sign-off, 2026-12-01 (parent `decisions/speckit/pr-w2-665-736-group-context-owner-rulings.md`). Reviews: parent `research/reviews/codex_665_666_667_668_685_686_736_5_group_context_review.md` and `research/reviews/opus_665_666_667_668_685_686_736_5_group_context_triage.md`. Status v0.6.

| Finding (post-judging severity) | Root cause (Opus r5) | Where v0.6 applies it |
|---|---|---|
| N-1 (P3) step 2b's over-reach has no named mutant; "deleting step 2b's predicate" reads as the opposite mutant | 1 | §5.5 item 5's enveloped arm (the over-reach witness, its widened-predicate mutant, a prediction computed without the shared helper); §5.5 item 10's mutants ("step 2b deleted"); §5.4 table row; §12 surface row |
| N-2 (P3) R-W2-19's order has no cell | 1 | §5.5 item 10 (message `Y2`, its premise, frame (vi), the swap mutant); §12 surface row; §13.3 R-W2-19 |
| N-3 (P3) the enveloped instantiation not timed; `kEnvelope` on `consume_group` | 3 | §5.4 step 2b's cost (`kEnvelope` on `validate_group_level` only); §12 item 4 (`BM_Session_OnInboundFrame_Fixt_Validated`, by hand) and its surface row |
| N-4 (P3) step 2b's reach recipe blind to the scalar shape; `B-666-1` omits the read split | 3 | §5.4 step 2b's shipped reach (the tag-set intersection; known positive item 10's fixture); `B-666-1`'s envelope paragraph |
| N-5 (P3) step 1b's body stated twice | 2 | §5.4 step 1b (one body) and its R-W2-18 bullet; the D-666-2 row; §13.1's R-W2-13 row and §13.2 (the superseded body named) |
| N-6 (P3) item 9.1's order-insensitive clause cannot be computed by the dump | — | §2.1; §2.6 item 9.1 (stored order everywhere; `ORDER_SAMEKEY` = 0 a precondition) |
| N-7 (P3) §0's recipes miss the C-ABI writer's bare count-tag reads | — | §0 recipe 7 and its class-table row (not in the class; `B-215-1`) |
| Mechanical, not counted: R-W2-17..19 still "requested" | 2 | status header; the rulings paragraph; D-666-1 and D-666-2 rows; §5.4 steps 1b and 2b; `B-666-1`; §10; §13.1 heading and rows; §13.3 heading, intro and rulings |

### Round 5 — disagreements

- None. Codex reported no findings and the judge confirmed it. Every P3 is applied in its fix shape, except that N-5's superseded R-W2-13 body is named where it was replaced (§5.4's R-W2-18 bullet, §13.1, §13.2) rather than moved: §13.2 already holds R-W2-13's options.

### Round 4 (2026-12-01; owner-approved targeted round, loop instance 2)

- Round 4 applied 2026-12-01: Codex P1=0 P2=1 P3=1; Opus post-judging P1=0 P2=1 P3=2; rewrite addresses root causes 1 (on a FIXT route, Step 3's answer for a tag Step 1 admits through the envelope; R-W2-16 option (b)) and 2 (a result stated where only a condition is supported: §2.1's member order). Reviews: parent `research/reviews/codex_665_666_667_668_685_686_736_4_group_context_review.md` and `research/reviews/opus_665_666_667_668_685_686_736_4_group_context_triage.md`. Status v0.5.

| Finding (post-judging severity) | Root cause (Opus r4) | Where v0.5 applies it |
|---|---|---|
| Codex 1 (P2) the FIXT-envelope verdict change unwitnessed, both shapes (session-header group; session-header scalar) | 1 | D-666-2 row; §5.4 step 2b, the envelope bullet and table row; §5.5 item 10 (premise asserts, five frames, two mutants); `B-666-1` (the residual rewritten to "unchanged, pre-existing, lead"); §8 C-ABI (no envelope line); §11 (the shared predicate helper); §12 items 1, 6 and the surface row that read "none"; §13.1 R-W2-16; §13.3 R-W2-17..19 |
| Codex 2 (P3) the census cannot support "member order included" | 2 | §2.1 restated as the condition; census axis `ORDER_SAMEKEY` in both scripts with seeds `seed_order.xml` and `seed_orch_order.xml` (§A.0–A.3); §2.6 item 9.1 (order-insensitive at such keys); §12 surface row |
| N-1 (P3) the envelope not a table form in §0 | 1 | §0 C15 and recipe 6's envelope line (known positives named); §5.5 item 5's enveloped arm |

Also applied in passing: the §5.4 note that R-W2-16's "W2 changes no verdict on a FIXT route" holds for the tags step
2b covers, not for D-666-1 / D-666-2's application verdicts on a FIXT route (the rulings record's wording is broader
than the ruling's subject); §10's `/clarify` line names R-W2-16.

### Round 4 — disagreements

- None marked Disagree by Opus. **Codex 1's counter-proposal is not applied:** it asked for the session dictionary
  as the authority for header groups (resolution and consumption through the envelope's `wire_group_resolve`). The
  owner's delegate ruled R-W2-16 option (b) instead (Opus's recommendation): (b) keeps today's verdict and adds a
  step, while (a) is a parameterised walk Gate A has not reviewed and fixes a gap W2 did not introduce. (a) is filed
  as a labelled lead and named in `B-666-1`. The divergent-definition case Codex asked for would pin (a)'s
  behaviour, so it is not a W2 cell; item 10 pins (b)'s.
- **Codex 2's alternative** ("weaken §2.1 to an implementation expectation decided by the first literal") is
  applied together with the census axis Opus asked for: §2.1 states the condition and names the axis, and the first
  literal decides the shipped case.

### Round 3 (2026-12-01)

- 2026-12-01: round 3 exhausted (Codex P1=0 P2=1 P3=2; Opus P1=0 P2=1 P3=6); owner chose hand-edit + one targeted round; v0.4 applies: N-1 (canonical definition as a comparison form; stores in today's order; item 9.4 a set comparison; section-delimiter cell 9.6), N-2 (the sweep's direct cells dispositioned; `CyclicAncestorRelationIsAViolationNotATruncatedKey` deleted with `group_parent_path`), N-3 (`BM_TypedReadGroup_Flat2` / `_ModeC2` / `_ModeC8` in the A-B-A-B), N-4 (the envelope row in §5.4; `B-666-1` residual), Codex 1 (the null-row scan rule; §7.4 item 4b), Codex 2 (the ABI fallback without `offsetof`), Codex 3 (the extraction recipe's guard and the `seed_div.xml` check), R-W2-13..15 into §13.1, status v0.4.

| Finding (post-judging severity) | Root cause (Opus r3) | Where v0.4 applies it |
|---|---|---|
| N-1 (P2) the canonical definition specified as a storage form | 1 | D-665-2 row; §2.1; §2.4 (runs and the registration pass keep today's order); §2.5 (comparison form; the sink's delimiter source); §2.6 items 9.1, 9.4, 9.6; §12 surface table |
| N-2 (P3) the FR-023 narrowing turns a direct cell RED | 2 | §2.4 (direct cells, the condition kept); §2.6 item 11; §9's recipe; §12 surface table |
| N-3 (P3) the read's resolver not timed | 2 | §5.3; §12 item 4 and surface table |
| N-4 (P3) `validate()`'s envelope not tabled | 2 | §5.4's table; `B-666-1`; §12 surface table |
| Codex 1 (P3) the null-row scan rule unstated | — | D-668-1 row; §7.3; §7.4 item 4b; §9's recipe (`FIRST-wins`); §12 items 1 and 12 |
| Codex 2 (P3) the `offsetof` fallback | — | §10 |
| Codex 3 (P3) the extraction recipe's guard | — | §A.2 |

Also applied in passing: R-W2-13..15 moved from proposals to §13.1, and the references to "§13.2's proposals"
updated. The two leads the rulings record says are owed as labelled issues (the section-only root-scalar read; the
custom-HopGrp read at other roots) are cited by number once filed (the rulings record holds them as owed).

### Round 3 — disagreements

- **Codex 1's severity, P2 → P3 (Opus).** The two readings differ only on a caller-supplied memory resource that
  recovers after a failed placement; no verdict, C-ABI result or shipped behaviour depends on the choice. v0.4 still
  chooses (the barrier, today's rule) and adds the three-call cell Codex asked for.
- **Codex 2's premise, corrected (Opus).** The private members are nameable through `table_view_test_access`; what
  blocks `offsetof` is that `table_view` is not guaranteed standard-layout. The conclusion (no `offsetof`
  fallback) is applied.

### Round 2 (2026-12-01)

Round 2 applied 2026-12-01: Codex P1=0 P2=3 P3=0; Opus post-judging P1=0 P2=4 P3=3; rewrite addresses root causes
2 (D-666-1/D-666-2 modelled on the loader-built `as_table_view()` only: the route-table form, record-only keys and
hand-built context-only tables were not inputs) and 1 (a decision changes several surfaces and the plan named a
witness for the primary one only), plus N-2 (seeds only in a session scratchpad). Reviews: parent
`research/reviews/codex_665_666_667_668_685_686_736_2_group_context_review.md` and
`research/reviews/opus_665_666_667_668_685_686_736_2_group_context_triage.md`.

| Finding (post-judging severity) | Root cause | Where v0.3 applies it |
|---|---|---|
| Codex 1 (P2) section census cannot see a section ancestor | 1 | §A v3 (`686sec`, `686sec_anc` in both scripts, seeds `seed_686sec.xml`, `seed_orch_686sec_anc.xml`); §4.1 reach rewritten on them and on Opus's two structural facts; §4.4; §4.5 items 3b and 6 (sink parent-only arm, and the message-side twin) |
| Codex 2 (P2) Orchestra load and `table_view` build/copy not timed | 1 | §12 item 4 (A-B-A-B of `BM_TableView_Build*` / `_Copy*`; a transplanted Orchestra load case; manifest rows unchanged) |
| Codex 3 (P2) empty-definition branch has no validator witness | 2 | §5.3 (the count-only path, and who reaches the branch, settled by source); §5.5 item 6 (`validate()` pin, its mutant, the Orchestra twin with its Step-1 premise) |
| N-1 (P2) FIXT route-table NoHops rejected by D-666-2 | 2 | §0 C14 and recipe 6; D-666-2 step 1b (§5.4); the table-forms table (§5.4); §5.5 items 5 (every form) and 8; `B-666-1`; census `HOPS_CTX`; R-W2-13 |
| N-2 (P3) v0.1 seeds not durable | — | §A.2: every seed verbatim (`seed_div.xml` cited at its tracked path), the extraction recipe, and the per-axis seed table |
| N-3 (P3) verdict enumerator finds one direction only; B-665-3 gaps | 2 | §5.5 item 7 (a run over the buckets, both directions); §5.5 item 9; `B-665-3` (accessor, builder default); R-W2-14 |
| N-4 (P3) root-scalar store unspecified; no alloc gate on the new probes | 1 | §5.4 (store shape); §10; §12 item 11 (cells and SSO-proof known positives); R-W2-15 |

Also fixed in passing:
- **An instrument gap round 1 closed on paper (the repo's most recurring defect class).** Building §A.2's per-axis
  seed table showed that `REQ_MULTIPATH` (both scripts) and the XML script's `665S_REQ` had no seed that reports
  non-zero, although round 1's C-5 row claims seeds for them and v0.2 said every axis reported non-zero on its seed:
  their shipped zeros were unproven. v0.3 adds `seed_req_multipath.xml`, `seed_665s_req.xml` and
  `seed_orch_req_multipath.xml` (each non-zero on those axes), and the shipped zeros held on the re-run.
- D-666-2's decision row named §5.3 for the endings, which live in §5.4; D-666-1 said the record-key bit is set by
  `add_record`, which is a static over the store (the callers set it).

### Round 2 — disagreements

Opus marked no Codex finding "Disagree" in round 2. Two points are recorded where v0.3 does not follow Codex's
text as written:

- **Codex 1's impact ("D-686-1 could newly reject an XML or Orchestra dictionary … without that change having been
  enumerated") is corrected, not applied (Opus).** The shipped conclusion was true; what was wrong was its
  instrument. Every XML message expands `<header>` / `<trailer>`, so XML section groups are message captures that
  `686anc` already walked, and an Orchestra section ancestor chain needs at least two section keys. v0.3 re-runs
  the claim on the new axes (all zero on the shipped files, non-zero on their seeds) and keeps "refuses no shipped
  dictionary".
- **Codex 1's "section-only parent and grandparent positive seeds for each loader" with an isolated RED each is
  applied for Orchestra only.** An XML section group cannot be isolated from the message expansion (every message
  expands the header), so an XML section-only cell would also be refused by the message-side check and could not pin
  the sink. `seed_686sec.xml` is a census seed for the XML section axes, not a test fixture.

### Round 1 (2026-12-01)

Round 1 applied 2026-12-01: Codex P1=3 P2=5 P3=0; Opus post-judging P1=1 P2=13 P3=11; rewrite addresses root causes
1 (v0.1 predated R-W2-1..6), 2 (the class enumerated from stores, not readers), 3 (instruments named without
checking what they can see) and 4 (D-736-1 changes what a failed sub-table's stored context reads, and D-668-1 keyed
reuse on it). Reviews: parent `research/reviews/codex_665_666_667_668_685_686_736_1_group_context_review.md` and
`research/reviews/opus_665_666_667_668_685_686_736_1_group_context_triage.md`.

| Finding (post-judging severity) | Where v0.2 applies it |
|---|---|
| C-1 (P1) root resolver for R-W2-1 | D-666-2, §5.4 (store, order, endings); §5.5 item 4; R-W2-10 |
| C-2 (P2) required members at section keys | D-665-2, §2.5 (canonical definition, three sites); §2.6 items 5, 6 |
| C-3 (P2) no benchmark for D-668-1 | §12 item 4 (nested cases in `typed_read_group_bench`, measured by hand) |
| C-4 (P2) null vs failed cache rows | D-668-1, §7.3; §7.4 item 3; R-W2-11 |
| C-5 (P2) census blind to required sets | §A v2 (`REQ_SAMEKEY`, `REQ_MULTIPATH`, `665S_REQ` with seeds); §2.1 |
| C-6 (P2) R-W2-4 deletion witness | §4.1 (two "firsts"), §4.5 item 4; §A `686pool` |
| C-7 (P2) ABI plan conditional | §10 (unconditional; abidiff procedure with its fallback); `B-665-3` |
| C-8 (P2) verdict changes not enumerated | §5.5 items 4, 5; §A `LVL_*` axes |
| N-1 (P2) FR-023 sweep refuses D-665-1 shapes | §0 C10, §2.4, §2.6 item 3; R-W2-7 |
| N-2 (P2) canonical dump cannot see the changed stores | §2.6 item 9; §2.1; R-W2-12 |
| N-3 (P2) ancestor mis-split; grandparent control pinned the defect | §0 C12, §4.1, D-686-1 at ancestor width, §4.5 items 2, 5; §A `686anc`; R-W2-8 |
| N-4 (P2) two unfiltered probes per root entry | D-666-1, §5.3 (third bitset, cost); §5.5 item 6; R-W2-9 |
| N-5 (P2) C-ABI accounting lists only D-667-1 | §8 C-ABI list; §10 |
| N-6 (P2) section REDs not isolated | §2.6 items 6, 8; §4.5 items 3, 6 |
| N-7 (P3) codegen readers of the survivor | §0 C13 and recipe 1; §3.1; `B-685-1` |
| N-8 (P3) `group_index_` not dispositioned | §0 last row; `B-668-1` |
| N-9 (P3) benches named by row, not by path | §12 item 4 |
| N-10 (P3) C-ABI D7ii control omitted | §6.3 recipe and item 2 |
| N-11 (P3) wrong-level scalars still accepted | §5.2; `B-666-1` |
| N-12 (P3) member comparison unspecified | §2.5 (sorted-unique sets); §2.6 item 7 |
| N-13 (P3) D-685-1 sweep with no RED on the base | §3.5 item 1's fallback; §12 item 1 |
| N-14 (P3) comment-claims checker | §12 item 10; §6.2 (`message.h` states the condition); §9 |
| N-15 (P3) D-736-1 nested guard placement | D-736-1, §1.4 |
| N-16 (P3) whole-binary ctest entry | §1.5 |
| N-17 (P3) `[const §XIV.2]` read as "frozen" | §0 "Not in the class" |

### Round 1 — disagreements

- **Codex C-3's counter-proposal to promote `typed_read_group_bench` to `paired` is not applied** (Opus: Disagree).
  Paired status is irreversible (`[const §VIII.2a]`) and is a bench-gate decision, not a design-note one; and the
  binary's existing cases read top-level groups, so promoting it would not measure the nested warm hit. v0.2 adds
  nested cases to it and measures them by hand (§12 item 4).
- **Severity, not substance:** Codex C-2 and C-3 were judged P2, not P1 (Opus). C-2: D-665-2's decision row already
  named the required set and the predicate exists (081 D-3), so the gap was a body hole. C-3: the added work per
  warm hit is small beside the scan that already runs; the gap was the missing benchmark. Both fixes are applied
  in full.
- **Codex C-1's "nested levels project direct members from the enclosing group record"** is already what
  `consume_group`'s member loop does (Opus); v0.2 adds no nested store and applies the resolver only at the root
  (§5.4).

---

## A. Census (v3 plus `ORDER_SAMEKEY`; v0.7 models the section walk's visited dedup and adds two axes; v0.8 models the component replay and adds one axis; run 2026-12-01; Python 3, `python3 -I`, over the files at `43b56978`)

### A.0 What the model mirrors, and what it does not

- **Mirrors** (read in `LoaderState::finalize` / `expand_field_list` and the Orchestra twins): messages sorted
  bytewise by MsgType; per message, `<header>`, then the body, then `<trailer>` (Orchestra: the message's
  `<fixr:structure>`, where 1024/1025 are ordinary `componentRef`s); components expanded inline; a group's
  count tag emitted at the outer level before its members; a group's delimiter = the first member emitted at
  its level (a nested count tag included); `rule` = the occurrence's own `required`/`presence`;
  `group_no_tag` = innermost enclosing group; component = innermost enclosing component (carried through groups).
  **New in v2:** the group-relative required predicate (a direct member is required iff its own `required="Y"` /
  `presence="required"` and every `componentRef` between the group boundary and it is required, the scope reset to
  the group reference's own value at each boundary, 081 D-3); the pool order the 072 guard's projection reads
  (messages in order, then per message `(no_tag, depth, path)`, one record per key, by tag number from `<fields>`);
  the occurrence chain (each occurrence's ancestors); the section walk with required sets. **New in v3:** the
  section walk's occurrence chain in both scripts (each section occurrence's enclosing section occurrences), and
  whether a message reaches NoHops while `<header>` does not declare it.
- **Does not mirror:** overlays, the step counter, `unresolved_group_policy`, enum and type parsing. Names, not tag
  numbers, identify XML fields (names are unique in a QuickFIX XML; numbers are used only for the pool order). A
  cycle guard skips a component already on the stack, as the loaders' walks do. The `LVL_*` axes approximate the
  loaded `table_view` (registered = an occurrence at that path; count tag = any occurrence's count tag, or a section
  record's); §5.5 item 5's C++ recipe is the authority on the loaded table.
- **Axes.** `685` repeated tags whose (rule, group, component) differ; `665SAMEKEY` one key, two (delimiter, member
  set) definitions; `665MULTI` / `MULTIPATH_ANY` one count tag at two parent paths (different definitions / any);
  `REQ_SAMEKEY` one key, equal delimiter and members, two required sets; `REQ_MULTIPATH` two paths, different
  required sets; `665S` / `665S_REQ` the same over section keys; `686any` an occurrence whose delimiter equals its
  parent occurrence's; `686anc` the same against a further ancestor (it walks past the parent whether or not the
  parent matched, so one occurrence can count on both); `686sec` / `686sec_anc` (both scripts; v2 had a parent-only,
  key-based `686sec` in the Orchestra script) the same two cases over the section walk's occurrence chain, except that
  the section loop stops at the nearest match, so `686sec_anc` counts an occurrence whose delimiter equals a further
  ancestor's and NOT its parent's; `686pool` the 072 guard as the loader runs it (parent at first encounter, delimiter by pool
  order); `686firstseen_old` (XML) v0.1's model of it, kept to show what it missed; `LVL_ROOT_UNEXPECTED` a count tag
  the message declares, not at its root (D-666-2 step 4); `LVL_ROOT_SCALAR` a count tag the message declares as a
  root scalar and not as a root group (step 3); `LVL_NESTED_SCALAR` a count tag that is a plain member of an
  occurrence and not registered under it; `HOPS_CTX` (XML) a message reaching NoHops (tag 627 by `<fields>`) in a
  dictionary whose `<header>` does not name it, R-W2-13's trigger. `HOPS_CTX` reads the names directly under
  `<header>`, at any depth but without expanding a `<component>` the header references, unlike the loader's
  `header_tags_`; a header that declares NoHops only through a component is therefore counted as not declaring it,
  which fails toward non-zero, the safe direction for a zero claim. **`ORDER_SAMEKEY`** (both scripts; new in v0.5,
  Codex r4 2): one message key reached by two captures whose canonical definitions are equal (delimiter, member set,
  required set) and whose member sequences differ after keep-first de-duplication, the projection `add_record`'s
  `push_unique` stores (`tuple(dict.fromkeys(mem))`). A difference in repeats alone is not counted, because
  `push_unique` erases it. Message keys only: the section sink keeps the first record per key before and after W2.
- **New in v0.7 (R-W2-21; analyze C1).** v3's section walk did not model `SectionWalk`'s visited dedup, so
  `seed_orch_req.xml`'s `665S_REQ` was a model-only positive: the loaders walk its group once. Both scripts' `swalk`
  now mirror it: a component or group definition is walked once per `(definition, path)` across header and trailer
  (Orchestra: 1024 and 1025 are entered at path `()` too), a group's count tag is still emitted at the outer level
  before the dedup test (as `SectionWalk::add` precedes `enter`), and one on the current walk is skipped. A group's
  interior is walked with its scope seeded true and its record's required set is `greq ? intrinsic : ∅` (§2.5; the
  same sets as v3's reset, by construction). Two axes are appended last, so every other column keeps its place:
  `665S_REQREF` (Orchestra only; the XML column is `—` because the check cannot fire there, §2.5): a groupRef the
  dedup skips whose `greq` differs from the walked reference's while the definition's intrinsic required set is
  non-empty, R-W2-21's refusal; `665S_COMPREF` (both scripts; redefined in v0.8, below).
- **New in v0.8 (R-W2-22, R-W2-24).** Both scripts' `swalk` model the component replay (§2.5): a component's first walk
  at a path runs at scope true, its appended `(tag, bit)` range is cached and then ANDed with the reference's scope; a
  later reference at that path appends the cached range, each bit ANDed with its own scope, to the CURRENT level.
  Groups keep v0.7's dedup. A replay counts on one axis, chosen by whether the level is the one the first walk wrote
  (the loader asks no such question; it always replays): `665S_COMPREF`, a replay into that same level that adds a
  required bit the level lacks (R-W2-22's union); `665S_COMPACC` (appended last), a replay into another level, a second
  group definition at the same path (R-W2-24). A replay inside a component whose own first walk is still running sees
  that walk's bits before its reference's scope is ANDed in, so `665S_COMPREF` can count a union an optional outer
  reference later cancels: that fails toward non-zero, the safe direction for a zero claim.

### A.1 The scripts

v3 is v2 plus the section walk's occurrence chain (`686sec`, `686sec_anc` in both scripts; the Orchestra script's
key-based parent-only `686sec` is replaced) and `HOPS_CTX` (XML). Every other axis is computed as in v2. v0.5 adds
one axis to both scripts, `ORDER_SAMEKEY` (§A.0), appended last in `AXES` so every other column keeps its place;
the file names stay `_v3` so the extraction recipe, §12 item 8 and §A.3 keep naming them. Re-running the v0.4 scripts
and these over the same files gives the same count on every other axis (check: run both, compare the `==` lines).
v0.7 changes only `swalk` in both scripts (the dedup, the intrinsic seeding, `can_req`) and appends `665S_COMPREF`
(both) and `665S_REQREF` (Orchestra) to `AXES`; the names stay `_v3`. Run v0.6's scripts and these over the same
inputs and compare the `==` lines: the only difference is `seed_orch_req.xml`'s `665S_REQ` (§A.3). v0.8 changes only
`swalk`'s component branch in both scripts (the replay, §A.0; `can_req` is removed, since nothing reads it) and appends
`665S_COMPACC` to `AXES` in both; the names stay `_v3`. Run v0.7's scripts and these over the same inputs and compare
the `==` lines with the new column removed: the only differences are the three `compacc` seeds' `665S` (§A.3).

`w2_census_v3.py` (QuickFIX XML):

```python
#!/usr/bin/env python3
# W2 census v3 (read-only, run with python3 -I). Mirrors the XML loader's per-message
# expansion (LoaderState::expand_field_list): messages sorted bytewise by msgtype;
# header, then body, then trailer; components inline; a <group> emits its count tag at
# the OUTER level before descending. Each group occurrence records its parent path,
# delimiter (first emission at its level), direct members (every emission at its level,
# a nested count tag included) and its group-relative required set: a direct member is
# required iff its own required="Y" AND every componentRef between the group boundary
# and the member is required="Y"; the scope resets to the group's own required= at
# each group boundary (081 D-3). Fields are identified by name; tag numbers come from
# <fields> (used only for the pool order the 072 guard's projection reads).
# Axes (per dictionary): see AXES below. Results are a model of the loader, not the loader.
import sys, xml.etree.ElementTree as ET
from collections import defaultdict

AXES = ['685', '665SAMEKEY', '665MULTI', 'MULTIPATH_ANY', 'REQ_SAMEKEY', 'REQ_MULTIPATH',
        '665S', '665S_REQ', '686any', '686anc', '686sec', '686sec_anc', '686pool', '686firstseen_old',
        'LVL_ROOT_UNEXPECTED', 'LVL_ROOT_SCALAR', 'LVL_NESTED_SCALAR', 'HOPS_CTX', 'ORDER_SAMEKEY',
        '665S_COMPREF', '665S_COMPACC']

def run(path):
    root = ET.parse(path).getroot()
    cnode = root.find('components')
    comps = {c.get('name'): c for c in (cnode if cnode is not None else [])}
    fnode = root.find('fields')
    num = {f.get('name'): int(f.get('number')) for f in (fnode if fnode is not None else []) if f.get('number')}
    key = lambda n: (num.get(n, 1 << 20), n)
    hdr, trl = root.find('header'), root.find('trailer')
    msgs = sorted(root.find('messages'), key=lambda m: m.get('msgtype').encode())
    res = {a: [] for a in AXES}
    res['maxrun'] = 0
    first_parent = {}     # no_tag -> parent no_tag at first encounter (GroupDef.parent_group_no_tag)
    first_members = {}    # no_tag -> members of the first-encountered occurrence (bare group_fields)
    pool = []             # (msg index, sort key, no_tag, delimiter) in the loader's pool order
    old_first = {}        # v0.1's model: (parent, delimiter) both from the first encounter
    per_msg = []
    for mi, m in enumerate(msgs):
        occ, groups = [], []   # groups: dict(id, parent, path, g, d, mem, req)
        root_emits = []
        def walk(node, gpath, gid, comp, stack, level, scope_req):
            for ch in node:
                if ch.tag == 'field':
                    n, r = ch.get('name'), ch.get('required', 'N') == 'Y'
                    occ.append((n, 'Y' if r else 'N', gpath[-1] if gpath else None, comp))
                    if level is not None: level.append((n, r and scope_req))
                    else: root_emits.append(n)
                elif ch.tag == 'component':
                    n = ch.get('name')
                    if n in stack or n not in comps: continue
                    creq = ch.get('required', 'N') == 'Y'
                    walk(comps[n], gpath, gid, n, stack | {n}, level, scope_req and creq)
                elif ch.tag == 'group':
                    g, greq = ch.get('name'), ch.get('required', 'N') == 'Y'
                    occ.append((g, 'Y' if greq else 'N', gpath[-1] if gpath else None, comp))
                    if level is not None: level.append((g, greq and scope_req))
                    else: root_emits.append(g)
                    first_parent.setdefault(g, gpath[-1] if gpath else None)
                    mem = []
                    me = len(groups)
                    groups.append(None)
                    walk(ch, gpath + [g], me, comp, stack, mem, greq)
                    if mem:
                        groups[me] = dict(id=me, parent=gid, path=tuple(gpath), g=g, d=mem[0][0],
                                          mem=tuple(t for t, _ in mem),
                                          req=frozenset(t for t, rq in mem if rq))
                        first_members.setdefault(g, frozenset(t for t, _ in mem))
                        old_first.setdefault(g, (gpath[-1] if gpath else None, mem[0][0]))
        for sec in (hdr, m, trl):
            if sec is not None: walk(sec, [], None, None, frozenset(), None, True)
        groups = [x for x in groups if x is not None]
        mt = m.get('msgtype')
        res['maxrun'] = max(res['maxrun'], len(occ))
        # 685
        by = defaultdict(list)
        for o in occ: by[o[0]].append(o[1:])
        for n, os in by.items():
            if len(os) > 1 and len(set(os)) > 1:
                axes = [a for a, i in (('rule', 0), ('group', 1), ('comp', 2)) if len({o[i] for o in os}) > 1]
                res['685'].append((mt, n, '+'.join(axes)))
        # 665 / REQ (members compared as sets: N-12); ORDER on add_record's push_unique projection
        gb = defaultdict(list)
        for x in groups: gb[x['g']].append(x)
        for g, os in gb.items():
            paths, seqs = defaultdict(set), defaultdict(set)
            for x in os:
                paths[x['path']].add((x['d'], frozenset(x['mem']), x['req']))
                seqs[x['path']].add(tuple(dict.fromkeys(x['mem'])))
            if len(paths) > 1:
                res['MULTIPATH_ANY'].append((mt, g))
                if len({(d, mm) for v in paths.values() for (d, mm, _) in v}) > 1:
                    res['665MULTI'].append((mt, g))
                if len({rq for v in paths.values() for (_, _, rq) in v}) > 1:
                    res['REQ_MULTIPATH'].append((mt, g))
            for p, defs in paths.items():
                if len({(d, mm) for (d, mm, _) in defs}) > 1:
                    res['665SAMEKEY'].append((mt, g, p))
                elif len(defs) > 1:
                    res['REQ_SAMEKEY'].append((mt, g, p))
                elif len(seqs[p]) > 1:
                    res['ORDER_SAMEKEY'].append((mt, g, p))
        # 686 per occurrence chain
        byid = {x['id']: x for x in groups}
        for x in groups:
            par = byid.get(x['parent'])
            if par is not None and par['d'] == x['d']:
                res['686any'].append((mt, x['g'], x['path'], x['d']))
            anc = byid.get(par['parent']) if par is not None else None
            while anc is not None:
                if anc['d'] == x['d']:
                    res['686anc'].append((mt, x['g'], x['path'], x['d'], anc['g']))
                    break
                anc = byid.get(anc['parent'])
        # pool order: per message, sorted by (no_tag, depth, path), one record per key
        seen = set()
        for x in sorted(groups, key=lambda x: (key(x['g']), len(x['path']), [key(p) for p in x['path']])):
            k = (x['g'], x['path'])
            if k in seen: continue
            seen.add(k)
            pool.append((x['g'], x['d']))
        # levels (R-W2-1 populations)
        per_msg.append((mt, groups, set(root_emits), {t for (t, *_ ) in occ}))
    # 686pool: the 072 guard as the loader runs it
    ff = {}
    for g, d in pool: ff.setdefault(g, d)
    for g, par in first_parent.items():
        if par is not None and g in ff and par in ff and ff[g] == ff[par]:
            res['686pool'].append((g, par, ff[g]))
    for g, (par, d) in old_first.items():
        if par is not None and old_first.get(par, (None, None))[1] == d:
            res['686firstseen_old'].append((g, par, d))
    count_tags = set(ff)
    for mt, groups, r0, valid in per_msg:
        root_reg = {x['g'] for x in groups if x['path'] == ()}
        for t in sorted(valid & count_tags):
            if t in root_reg: continue
            res['LVL_ROOT_SCALAR' if t in r0 else 'LVL_ROOT_UNEXPECTED'].append((mt, t))
        child = {(x['path'], x['g']) for x in groups}
        for x in groups:
            cp = x['path'] + (x['g'],)
            for t in set(x['mem']) & count_tags:
                if (cp, t) not in child:
                    res['LVL_NESTED_SCALAR'].append((mt, x['g'], t))
    # HOPS_CTX (N-1's trigger): NoHops (627) reached by a message while <header> does not declare it
    hdr_names = {e.get('name') for e in (hdr.iter() if hdr is not None else [])}
    hdr_hops = any(num.get(n) == 627 for n in hdr_names)
    if not hdr_hops:
        for mt, groups, _, _ in per_msg:
            if any(num.get(x['g']) == 627 for x in groups): res['HOPS_CTX'].append(mt)
    # section walk: header then trailer, every depth, one record per (path, no_tag);
    # 686sec / 686sec_anc compare each section occurrence's delimiter with its enclosing
    # occurrences' (ancs: their member lists, outermost first), as D-686-1's sink will.
    # v0.7 (R-W2-21): SectionWalk's visited dedup is modelled. A component or group definition
    # is walked once per (definition, path), across header and trailer; one on the current walk
    # is skipped (stack). A group's interior is walked with its scope seeded true (each member's
    # intrinsic bit), and its record's required set is greq ? intrinsic : empty, the loaders'
    # predicate. v0.8 (R-W2-22, R-W2-24): a component reference the dedup meets again at a
    # path REPLAYS the projection its first walk emitted at the direct level (tag, intrinsic
    # bit), each bit ANDed with this reference's scope, into the CURRENT level; the first walk
    # runs at scope true and ANDs its own reference's scope in afterwards. 665S_COMPREF: a
    # replay into the level the first walk emitted into that adds a required bit the level
    # lacks (the union R-W2-22 rules). 665S_COMPACC: a replay into another level (another
    # group definition at the same path, R-W2-24). R-W2-21's group-reference check
    # (665S_REQREF) is Orchestra-only: an XML group's greq is its own node's (note §2.5).
    sec = defaultdict(set)
    visited = {}
    def swalk(node, gpath, stack, level, scope_req, ancs=()):
        for ch in node:
            if ch.tag == 'field':
                if level is not None: level.append((ch.get('name'), ch.get('required', 'N') == 'Y' and scope_req))
            elif ch.tag == 'component':
                n = ch.get('name')
                if n in stack or n not in comps: continue
                s = scope_req and ch.get('required', 'N') == 'Y'
                k = ('c', n, tuple(gpath))
                if k in visited:
                    acc, proj = visited[k]
                    if level is not None and proj:
                        if acc is not level: res['665S_COMPACC'].append((tuple(gpath), n))
                        elif {t for t, b in proj if b and s} - {t for t, b in level if b}:
                            res['665S_COMPREF'].append((tuple(gpath), n))
                        level.extend((t, b and s) for t, b in proj)
                    continue
                at = len(level) if level is not None else 0
                visited[k] = (level, ())
                swalk(comps[n], gpath, stack | {n}, level, True, ancs)
                if level is not None:
                    proj = tuple(level[at:]); visited[k] = (level, proj)
                    level[at:] = [(t, b and s) for t, b in proj]
            elif ch.tag == 'group':
                g, greq = ch.get('name'), ch.get('required', 'N') == 'Y'
                if level is not None: level.append((g, greq and scope_req))
                k = ('g', id(ch), tuple(gpath))
                if k in visited: continue
                visited[k] = greq
                mem = []
                swalk(ch, gpath + [g], stack, mem, True, ancs + (mem,))
                if mem:
                    rq = frozenset(t for t, r in mem if r) if greq else frozenset()
                    sec[(tuple(gpath), g)].add((mem[0][0], frozenset(t for t, _ in mem), rq))
                    for j, am in enumerate(reversed(ancs)):
                        if am and am[0][0] == mem[0][0]:
                            res['686sec' if j == 0 else '686sec_anc'].append((tuple(gpath), g, mem[0][0])); break
    for s in (hdr, trl):
        if s is not None: swalk(s, [], frozenset(), None, True)
    for k, v in sec.items():
        if len({(d, mm) for (d, mm, _) in v}) > 1: res['665S'].append(k)
        elif len(v) > 1: res['665S_REQ'].append(k)
    return res

for p in sys.argv[1:]:
    r = run(p)
    print(f"== {p}: maxrun={r['maxrun']} " + ' '.join(f"{a}={len(r[a])}" for a in AXES))
    for a in AXES:
        for h in r[a][:2]: print('   ', a, h)
```

`w2_orch_census_v3.py` (Orchestra):

```python
#!/usr/bin/env python3
# W2 Orchestra census v3 (read-only, python3 -I): the same axes as w2_census_v3.py over a
# FIX Orchestra repository (OrchestraLoaderState::expand_field_list). One expansion per
# message's <fixr:structure> (header/trailer are componentRefs 1024/1025 inside it);
# groupRef emits its numInGroup at the OUTER level first. Required: presence="required";
# a componentRef's presence ANDs into the scope; the scope resets to the groupRef's own
# presence at each group boundary (081 D-3), so one group referenced twice can carry two
# required sets. Tags are numeric ids.
import sys, xml.etree.ElementTree as ET
from collections import defaultdict
NS = '{http://fixprotocol.io/2020/orchestra/repository}'
AXES = ['685', '665SAMEKEY', '665MULTI', 'MULTIPATH_ANY', 'REQ_SAMEKEY', 'REQ_MULTIPATH',
        '665S', '665S_REQ', '686any', '686anc', '686sec', '686sec_anc', '686pool',
        'LVL_ROOT_UNEXPECTED', 'LVL_ROOT_SCALAR', 'LVL_NESTED_SCALAR', 'ORDER_SAMEKEY',
        '665S_REQREF', '665S_COMPREF', '665S_COMPACC']
def isreq(n): return n.get('presence', '') == 'required'
def run(path):
    root = ET.parse(path).getroot()
    comps = {c.get('id'): c for c in root.iter(NS + 'component')}
    gdefs = {g.get('id'): g for g in root.iter(NS + 'group')}
    res = {a: [] for a in AXES}; res['maxrun'] = 0; res['msgs'] = 0
    first_parent, first_members, pool, per_msg = {}, {}, [], []
    msgs = sorted(root.iter(NS + 'message'), key=lambda m: (m.get('msgType') or '').encode())
    for m in msgs:
        st = m.find(NS + 'structure')
        if st is None: continue
        res['msgs'] += 1
        occ, groups, root_emits = [], [], []
        def walk(node, gpath, gid, comp, stack, level, scope):
            for ch in node:
                if ch.tag == NS + 'fieldRef':
                    t, r = int(ch.get('id')), isreq(ch)
                    occ.append((t, r, gpath[-1] if gpath else None, comp))
                    if level is not None: level.append((t, r and scope))
                    else: root_emits.append(t)
                elif ch.tag == NS + 'componentRef':
                    i = ch.get('id')
                    if i in stack or i not in comps: continue
                    walk(comps[i], gpath, gid, i, stack | {i}, level, scope and isreq(ch))
                elif ch.tag == NS + 'groupRef':
                    i = ch.get('id')
                    if i in stack or i not in gdefs: continue
                    g = gdefs[i]; t = int(g.find(NS + 'numInGroup').get('id')); greq = isreq(ch)
                    occ.append((t, greq, gpath[-1] if gpath else None, comp))
                    if level is not None: level.append((t, greq and scope))
                    else: root_emits.append(t)
                    first_parent.setdefault(t, gpath[-1] if gpath else None)
                    mem = []; me = len(groups); groups.append(None)
                    walk(g, gpath + [t], me, comp, stack | {i}, mem, greq)
                    if mem:
                        groups[me] = dict(id=me, parent=gid, path=tuple(gpath), g=t, d=mem[0][0],
                                          mem=tuple(x for x, _ in mem), req=frozenset(x for x, r in mem if r))
                        first_members.setdefault(t, frozenset(x for x, _ in mem))
        walk(st, [], None, None, frozenset(), None, True)
        groups = [x for x in groups if x is not None]
        mt = m.get('msgType')
        res['maxrun'] = max(res['maxrun'], len(occ))
        by = defaultdict(list)
        for o in occ: by[o[0]].append(o[1:])
        for n, os in by.items():
            if len(os) > 1 and len(set(os)) > 1:
                axes = [a for a, i in (('rule', 0), ('group', 1), ('comp', 2)) if len({o[i] for o in os}) > 1]
                res['685'].append((mt, n, '+'.join(axes)))
        gb = defaultdict(list)
        for x in groups: gb[x['g']].append(x)
        for g, os in gb.items():
            paths, seqs = defaultdict(set), defaultdict(set)
            for x in os:
                paths[x['path']].add((x['d'], frozenset(x['mem']), x['req']))
                seqs[x['path']].add(tuple(dict.fromkeys(x['mem'])))  # add_record's push_unique projection
            if len(paths) > 1:
                res['MULTIPATH_ANY'].append((mt, g))
                if len({(d, mm) for v in paths.values() for (d, mm, _) in v}) > 1: res['665MULTI'].append((mt, g))
                if len({rq for v in paths.values() for (_, _, rq) in v}) > 1: res['REQ_MULTIPATH'].append((mt, g))
            for p, defs in paths.items():
                if len({(d, mm) for (d, mm, _) in defs}) > 1: res['665SAMEKEY'].append((mt, g, p))
                elif len(defs) > 1: res['REQ_SAMEKEY'].append((mt, g, p))
                elif len(seqs[p]) > 1: res['ORDER_SAMEKEY'].append((mt, g, p))
        byid = {x['id']: x for x in groups}
        for x in groups:
            par = byid.get(x['parent'])
            if par is not None and par['d'] == x['d']: res['686any'].append((mt, x['g'], x['path'], x['d']))
            anc = byid.get(par['parent']) if par is not None else None
            while anc is not None:
                if anc['d'] == x['d']:
                    res['686anc'].append((mt, x['g'], x['path'], x['d'], anc['g'])); break
                anc = byid.get(anc['parent'])
        seen = set()
        for x in sorted(groups, key=lambda x: (x['g'], len(x['path']), list(x['path']))):
            k = (x['g'], x['path'])
            if k in seen: continue
            seen.add(k); pool.append((x['g'], x['d']))
        per_msg.append((mt, groups, set(root_emits), {o[0] for o in occ}))
    ff = {}
    for g, d in pool: ff.setdefault(g, d)
    for g, par in first_parent.items():
        if par is not None and g in ff and par in ff and ff[g] == ff[par]:
            res['686pool'].append((g, par, ff[g]))
    count_tags = set(ff)
    # v0.7 (R-W2-21): SectionWalk's visited dedup is modelled, as in w2_census_v3.py (1024 and
    # 1025 are entered at path () too). 665S_REQREF: a groupRef the dedup skips whose greq differs
    # from the walked reference's while the definition's intrinsic required set is non-empty, so
    # the two references give different required sets at one section key (the check R-W2-21
    # adds). v0.8: the component replay, 665S_COMPREF and 665S_COMPACC as in the XML script.
    sec = defaultdict(set)
    visited = {}
    def swalk(node, gpath, stack, level, scope, ancs=()):
        for ch in node:
            if ch.tag == NS + 'fieldRef':
                if level is not None: level.append((int(ch.get('id')), isreq(ch) and scope))
            elif ch.tag == NS + 'componentRef':
                i = ch.get('id')
                if i in stack or i not in comps: continue
                s = scope and isreq(ch)
                k = ('c', i, tuple(gpath))
                if k in visited:
                    acc, proj = visited[k]
                    if level is not None and proj:
                        if acc is not level: res['665S_COMPACC'].append((tuple(gpath), i))
                        elif {t for t, b in proj if b and s} - {t for t, b in level if b}:
                            res['665S_COMPREF'].append((tuple(gpath), i))
                        level.extend((t, b and s) for t, b in proj)
                    continue
                at = len(level) if level is not None else 0
                visited[k] = (level, ())
                swalk(comps[i], gpath, stack | {i}, level, True, ancs)
                if level is not None:
                    proj = tuple(level[at:]); visited[k] = (level, proj)
                    level[at:] = [(t, b and s) for t, b in proj]
            elif ch.tag == NS + 'groupRef':
                i = ch.get('id')
                if i in stack or i not in gdefs: continue
                g = gdefs[i]; t = int(g.find(NS + 'numInGroup').get('id')); greq = isreq(ch)
                if level is not None: level.append((t, greq and scope))
                k = ('g', i, tuple(gpath))
                if k in visited:
                    fg, fne = visited[k]
                    if fg != greq and fne: res['665S_REQREF'].append((tuple(gpath), t))
                    continue
                visited[k] = (greq, False)
                mem = []
                swalk(g, gpath + [t], stack | {i}, mem, True, ancs + (mem,))
                visited[k] = (greq, any(r for _, r in mem))
                if mem:
                    rq = frozenset(x for x, r in mem if r) if greq else frozenset()
                    sec[(tuple(gpath), t)].add((mem[0][0], frozenset(x for x, _ in mem), rq))
                    for j, am in enumerate(reversed(ancs)):
                        if am and am[0][0] == mem[0][0]:
                            res['686sec' if j == 0 else '686sec_anc'].append((tuple(gpath), t, mem[0][0])); break
    for cid in ('1024', '1025'):
        if cid in comps and ('c', cid, ()) not in visited:
            visited[('c', cid, ())] = (None, ())
            swalk(comps[cid], [], frozenset({cid}), None, True)
    count_tags |= {t for (_, t) in sec}
    for mt, groups, r0, valid in per_msg:
        root_reg = {x['g'] for x in groups if x['path'] == ()}
        for t in sorted(valid & count_tags):
            if t in root_reg: continue
            res['LVL_ROOT_SCALAR' if t in r0 else 'LVL_ROOT_UNEXPECTED'].append((mt, t))
        child = {(x['path'], x['g']) for x in groups}
        for x in groups:
            cp = x['path'] + (x['g'],)
            for t in set(x['mem']) & count_tags:
                if (cp, t) not in child: res['LVL_NESTED_SCALAR'].append((mt, x['g'], t))
    for k, v in sec.items():
        if len({(d, mm) for (d, mm, _) in v}) > 1: res['665S'].append(k)
        elif len(v) > 1: res['665S_REQ'].append(k)
    res['section_keys'] = len(sec)
    return res
for p in sys.argv[1:]:
    r = run(p)
    print(f"== {p}: msgs={r['msgs']} maxrun={r['maxrun']} section_keys={r['section_keys']} " + ' '.join(f"{a}={len(r[a])}" for a in AXES))
    for a in AXES:
        for h in r[a][:2]: print('   ', a, h)
```

### A.2 Seeds (each axis's known positive)

Every seed is below, verbatim, except `seed_div.xml`, which is tracked in the parent repository at
`research/reviews/scripts_100_gate_a/seed_div.xml` (body/trailer `NoT`, header `NoB` under `NoA` and `NoZ`). v0.2
inlined only its own seeds and described v0.1's, which then lived only in a session scratchpad (Opus r2 N-2).

**Extraction recipe** (run from the tree's root; writes both scripts and every inlined seed of this note into
`<dir>`, checks that the set it wrote is the one §A.2's table names, and checks that the tracked `seed_div.xml` is
at `<P>`, the parent repository's `research/reviews/scripts_100_gate_a`):

```sh
python3 -I - .specify/665-736-group-context.md <dir> <P> <<'EOF'
import pathlib, re, sys
t = pathlib.Path(sys.argv[1]).read_text()
out = pathlib.Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
got = set()
for name, body in re.findall(r'^`([\w.]+\.(?:py|xml))`[^\n]*:\n\n`{3}(?:python|xml)\n(.*?)`{3}', t, re.M | re.S):
    (out / name).write_text(body); got.add(name); print(name)
a2 = re.search(r'^### A\.2 .*?^### A\.3 ', t, re.M | re.S).group(0)
table = a2[a2.index('\n| Axis |'):]
table = table[:table.index('\n\n')]
want = (set(re.findall(r'`(seed_\w+\.xml)`', table)) - {'seed_div.xml'}) | {'w2_census_v3.py', 'w2_orch_census_v3.py'}
if got != want:
    sys.exit(f'not this recipe: missing {sorted(want - got)}, unlisted {sorted(got - want)}')
if not (pathlib.Path(sys.argv[3]) / 'seed_div.xml').is_file():
    sys.exit('not this recipe: <P>/seed_div.xml is missing')
EOF
```

The recipe exits non-zero when the set it wrote differs from the table's seeds minus `seed_div.xml` plus the two
scripts, or when `<P>/seed_div.xml` is missing (Codex r3 3). Known positive: the same run over a copy of this note with one seed block deleted exits non-zero.

**Which seed is which axis's known positive.** A zero on a shipped dictionary is believed only if the seeds named for
that axis report non-zero in the same invocation. Building this table for v0.3 found two v2 axes with no positive
seed at all (`REQ_MULTIPATH` in both scripts, `665S_REQ` in the XML script): their v2 zeros were unproven. v3 adds a
seed for each.

| Axis | XML seed(s) | Orchestra seed(s) |
|---|---|---|
| `685` | `seed_685.xml` | `seed_orch_685.xml` |
| `665SAMEKEY` | `seed_665s.xml`, `seed_div.xml` | `seed_orch_665.xml` |
| `665MULTI` | `seed_div.xml`, `seed_686pool.xml` | `seed_orch_665.xml`, `seed_orch_686.xml` |
| `MULTIPATH_ANY` | `seed_div.xml`, `seed_req_multipath.xml` | `seed_orch_665.xml`, `seed_orch_req_multipath.xml` |
| `REQ_SAMEKEY` | `seed_req_samekey.xml`, `seed_665s_req.xml` | `seed_orch_req.xml` |
| `REQ_MULTIPATH` | `seed_req_multipath.xml` | `seed_orch_req_multipath.xml` |
| `665S` | `seed_665s.xml` | `seed_orch_665s.xml` |
| `665S_REQ` | `seed_665s_req.xml` | `seed_orch_665s_req.xml` (v0.7: `seed_orch_req.xml` reports zero here once the dedup is modelled, the dedup model's known positive, §A.3) |
| `686any` | `seed_686.xml`, `seed_686fs.xml` | `seed_orch_685.xml` |
| `686anc` | `seed_686anc.xml` | `seed_orch_686.xml` |
| `686sec` | `seed_686sec.xml` | `seed_orch_665s.xml` |
| `686sec_anc` | `seed_686sec.xml` | `seed_orch_686sec_anc.xml` (zero on `686sec`: the ancestor half alone) |
| `686pool` | `seed_686fs.xml`, `seed_686pool.xml` (where `686firstseen_old` stays zero) | `seed_orch_686.xml` |
| `686firstseen_old` | `seed_686fs.xml` | — |
| `LVL_ROOT_UNEXPECTED` | `seed_686.xml`, `seed_div.xml` | `seed_orch_686.xml` |
| `LVL_ROOT_SCALAR`, `LVL_NESTED_SCALAR` | `seed_lvl.xml` | `seed_orch_lvl.xml` |
| `HOPS_CTX` | `seed_hops.xml` | — |
| `ORDER_SAMEKEY` | `seed_order.xml` | `seed_orch_order.xml` |
| `665S_REQREF` (v0.7) | — (cannot fire in XML, §2.5) | `seed_orch_req.xml`, `seed_orch_req_ref.xml` (`seed_orch_req_ref_ctl.xml` reports zero: the derived sets are equal) |
| `665S_COMPREF` (v0.7) | `seed_665s_compref.xml` | `seed_orch_665s_compref.xml` |
| `665S_COMPACC` (v0.8) | `seed_665s_compacc.xml` | `seed_orch_665s_compacc.xml`, `seed_orch_665s_compacc_empty.xml` |

Seeds carried from v0.1, verbatim:

`seed_665s.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/><group name="NoT" required="N"><field name="T610" required="N"/></group></header>
<messages><message name="M" msgtype="M" msgcat="app"><field name="F1" required="N"/></message></messages>
<trailer><group name="NoT" required="N"><field name="T620" required="N"/></group><field name="CheckSum" required="Y"/></trailer><components/><fields/></fix>
```

`seed_685.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/></header>
<messages><message name="M" msgtype="M" msgcat="app"><field name="P0" required="N"/><field name="P1" required="N"/><field name="P2" required="N"/><field name="P3" required="N"/><field name="P4" required="N"/><field name="P5" required="N"/><field name="P6" required="N"/><field name="P7" required="N"/><field name="P8" required="N"/><field name="P9" required="N"/><field name="P10" required="N"/><field name="P11" required="N"/><field name="P12" required="N"/><field name="P13" required="N"/><field name="P14" required="N"/><field name="P15" required="N"/><field name="P16" required="N"/><field name="P17" required="N"/><field name="P18" required="N"/><field name="P19" required="N"/><field name="P20" required="N"/><field name="P21" required="N"/><field name="P22" required="N"/><field name="P23" required="N"/><field name="P24" required="N"/><field name="P25" required="N"/><field name="P26" required="N"/><field name="P27" required="N"/><field name="P28" required="N"/><field name="P29" required="N"/><field name="P30" required="N"/><field name="P31" required="N"/><field name="P32" required="N"/><field name="P33" required="N"/><field name="P34" required="N"/><field name="P35" required="N"/><field name="P36" required="N"/><field name="P37" required="N"/><field name="P38" required="N"/><field name="P39" required="N"/>
<field name="Acct" required="N"/><group name="NoG" required="N"><field name="G1" required="N"/><field name="Acct" required="Y"/></group></message></messages>
<trailer><field name="CheckSum" required="Y"/></trailer><components/><fields/></fix>
```

`seed_686.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/></header>
<messages>
<message name="A" msgtype="A" msgcat="app"><group name="NoP" required="N"><field name="P1" required="N"/><group name="NoN" required="N"><field name="X1" required="N"/></group></group></message>
<message name="B" msgtype="B" msgcat="app"><group name="NoQ" required="N"><field name="X1" required="N"/><group name="NoN" required="N"><field name="X1" required="N"/></group></group></message>
</messages><trailer><field name="CheckSum" required="Y"/></trailer><components/><fields/></fix>
```

`seed_686fs.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/></header>
<messages><message name="A" msgtype="A" msgcat="app"><group name="NoP" required="N"><field name="X1" required="N"/><group name="NoN" required="N"><field name="X1" required="N"/></group></group></message></messages>
<trailer><field name="CheckSum" required="Y"/></trailer><components/><fields/></fix>
```

`seed_orch_665.xml`:

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/><fixr:groupRef id='6'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='5'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/></fixr:group><fixr:group id='6'><fixr:numInGroup id='603'/><fixr:fieldRef id='620'/></fixr:group>
<fixr:group id='7'><fixr:numInGroup id='605'/><fixr:fieldRef id='606'/><fixr:groupRef id='5'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:componentRef id='1024'/><fixr:groupRef id='5'/><fixr:groupRef id='7'/><fixr:componentRef id='1025'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

`seed_orch_665s.xml`:

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/><fixr:groupRef id='5'/><fixr:groupRef id='7'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/><fixr:groupRef id='6'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='5'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/></fixr:group><fixr:group id='6'><fixr:numInGroup id='603'/><fixr:fieldRef id='620'/></fixr:group>
<fixr:group id='7'><fixr:numInGroup id='605'/><fixr:fieldRef id='606'/><fixr:groupRef id='8'/></fixr:group><fixr:group id='8'><fixr:numInGroup id='607'/><fixr:fieldRef id='606'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:fieldRef id='35'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

`seed_orch_685.xml`:

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8' presence='required'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10' presence='required'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='1'><fixr:numInGroup id='601'/><fixr:fieldRef id='602'/><fixr:fieldRef id='1' presence='required'/></fixr:group>
<fixr:group id='2'><fixr:numInGroup id='603'/><fixr:fieldRef id='604'/></fixr:group><fixr:group id='3'><fixr:numInGroup id='605'/><fixr:fieldRef id='606'/><fixr:groupRef id='2'/></fixr:group><fixr:group id='4'><fixr:numInGroup id='607'/><fixr:fieldRef id='604'/><fixr:groupRef id='2'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:componentRef id='1024'/><fixr:fieldRef id='700'/><fixr:fieldRef id='701'/><fixr:fieldRef id='702'/><fixr:fieldRef id='703'/><fixr:fieldRef id='704'/><fixr:fieldRef id='705'/><fixr:fieldRef id='706'/><fixr:fieldRef id='707'/><fixr:fieldRef id='708'/><fixr:fieldRef id='709'/><fixr:fieldRef id='710'/><fixr:fieldRef id='711'/><fixr:fieldRef id='712'/><fixr:fieldRef id='713'/><fixr:fieldRef id='714'/><fixr:fieldRef id='715'/><fixr:fieldRef id='716'/><fixr:fieldRef id='717'/><fixr:fieldRef id='718'/><fixr:fieldRef id='719'/><fixr:fieldRef id='720'/><fixr:fieldRef id='721'/><fixr:fieldRef id='722'/><fixr:fieldRef id='723'/><fixr:fieldRef id='724'/><fixr:fieldRef id='725'/><fixr:fieldRef id='726'/><fixr:fieldRef id='727'/><fixr:fieldRef id='728'/><fixr:fieldRef id='729'/><fixr:fieldRef id='730'/><fixr:fieldRef id='731'/><fixr:fieldRef id='732'/><fixr:fieldRef id='733'/><fixr:fieldRef id='734'/><fixr:fieldRef id='735'/><fixr:fieldRef id='736'/><fixr:fieldRef id='737'/><fixr:fieldRef id='738'/><fixr:fieldRef id='739'/><fixr:fieldRef id='1'/><fixr:groupRef id='1'/><fixr:groupRef id='3'/><fixr:groupRef id='4'/><fixr:componentRef id='1025'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

Seeds new in v2, verbatim:

`seed_req_samekey.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/></header>
<messages><message name="M" msgtype="M" msgcat="app"><group name="NoT" required="Y"><field name="T1" required="Y"/><field name="T2" required="N"/></group></message></messages>
<trailer><group name="NoT" required="Y"><field name="T1" required="Y"/><field name="T2" required="Y"/></group><field name="CheckSum" required="Y"/></trailer>
<components/><fields><field number="8" name="BeginString" type="STRING"/><field number="10" name="CheckSum" type="STRING"/><field number="600" name="NoT" type="NUMINGROUP"/><field number="610" name="T1" type="STRING"/><field number="620" name="T2" type="STRING"/></fields></fix>
```

`seed_686anc.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/></header>
<messages><message name="A" msgtype="A" msgcat="app"><group name="NoP" required="N"><field name="X1" required="N"/><group name="NoN" required="N"><field name="Y" required="N"/><group name="NoM" required="N"><field name="X1" required="N"/></group></group></group></message></messages>
<trailer><field name="CheckSum" required="Y"/></trailer><components/>
<fields><field number="8" name="BeginString" type="STRING"/><field number="10" name="CheckSum" type="STRING"/><field number="601" name="NoP" type="NUMINGROUP"/><field number="602" name="NoN" type="NUMINGROUP"/><field number="603" name="NoM" type="NUMINGROUP"/><field number="610" name="X1" type="STRING"/><field number="611" name="Y" type="STRING"/></fields></fix>
```

`seed_686pool.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/></header>
<messages><message name="M" msgtype="M" msgcat="app"><group name="NoP" required="N"><field name="X1" required="N"/><group name="NoN" required="N"><field name="Z" required="N"/></group></group><group name="NoQ" required="N"><field name="W" required="N"/><group name="NoN" required="N"><field name="X1" required="N"/></group></group></message></messages>
<trailer><field name="CheckSum" required="Y"/></trailer><components/>
<fields><field number="8" name="BeginString" type="STRING"/><field number="10" name="CheckSum" type="STRING"/><field number="605" name="NoP" type="NUMINGROUP"/><field number="603" name="NoQ" type="NUMINGROUP"/><field number="604" name="NoN" type="NUMINGROUP"/><field number="610" name="X1" type="STRING"/><field number="611" name="Z" type="STRING"/><field number="612" name="W" type="STRING"/></fields></fix>
```

`seed_lvl.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/></header>
<messages><message name="A" msgtype="A" msgcat="app"><group name="NoG" required="N"><field name="G1" required="N"/></group></message>
<message name="B" msgtype="B" msgcat="app"><field name="NoG" required="N"/><group name="NoH" required="N"><field name="H1" required="N"/><field name="NoG" required="N"/></group></message></messages>
<trailer><field name="CheckSum" required="Y"/></trailer><components/>
<fields><field number="8" name="BeginString" type="STRING"/><field number="10" name="CheckSum" type="STRING"/><field number="600" name="NoG" type="NUMINGROUP"/><field number="601" name="NoH" type="NUMINGROUP"/><field number="610" name="G1" type="STRING"/><field number="611" name="H1" type="STRING"/></fields></fix>
```

`seed_orch_req.xml`:

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/><fixr:groupRef id='5' presence='required'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/><fixr:groupRef id='5'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='5'><fixr:numInGroup id='603'/><fixr:fieldRef id='610' presence='required'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:groupRef id='5' presence='required'/><fixr:componentRef id='1025'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

`seed_orch_686.xml`:

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/></fixr:component></fixr:components>
<fixr:groups>
<fixr:group id='1'><fixr:numInGroup id='601'/><fixr:fieldRef id='610'/><fixr:groupRef id='2'/></fixr:group>
<fixr:group id='2'><fixr:numInGroup id='602'/><fixr:fieldRef id='611'/><fixr:groupRef id='3'/></fixr:group>
<fixr:group id='3'><fixr:numInGroup id='606'/><fixr:fieldRef id='610'/></fixr:group>
<fixr:group id='4'><fixr:numInGroup id='605'/><fixr:fieldRef id='610'/><fixr:groupRef id='6'/></fixr:group>
<fixr:group id='5'><fixr:numInGroup id='603'/><fixr:fieldRef id='612'/><fixr:groupRef id='7'/></fixr:group>
<fixr:group id='6'><fixr:numInGroup id='604'/><fixr:fieldRef id='611'/></fixr:group>
<fixr:group id='7'><fixr:numInGroup id='604'/><fixr:fieldRef id='610'/></fixr:group>
</fixr:groups>
<fixr:messages><fixr:message msgType='A' name='A'><fixr:structure><fixr:componentRef id='1024'/><fixr:groupRef id='1'/><fixr:componentRef id='1025'/></fixr:structure></fixr:message>
<fixr:message msgType='M' name='M'><fixr:structure><fixr:componentRef id='1024'/><fixr:groupRef id='4'/><fixr:groupRef id='5'/><fixr:componentRef id='1025'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

`seed_orch_lvl.xml`:

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='1'><fixr:numInGroup id='600'/><fixr:fieldRef id='610'/></fixr:group><fixr:group id='2'><fixr:numInGroup id='601'/><fixr:fieldRef id='611'/><fixr:fieldRef id='600'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='A' name='A'><fixr:structure><fixr:componentRef id='1024'/><fixr:groupRef id='1'/><fixr:componentRef id='1025'/></fixr:structure></fixr:message>
<fixr:message msgType='B' name='B'><fixr:structure><fixr:componentRef id='1024'/><fixr:fieldRef id='600'/><fixr:groupRef id='2'/><fixr:componentRef id='1025'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

Seeds new in v3, verbatim:

`seed_686sec.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/><group name="NoP" required="N"><field name="X1" required="N"/><group name="NoN" required="N"><field name="Y" required="N"/><group name="NoM" required="N"><field name="X1" required="N"/></group></group></group><group name="NoR" required="N"><field name="X2" required="N"/><group name="NoS" required="N"><field name="X2" required="N"/></group></group></header>
<messages><message name="M" msgtype="M" msgcat="app"><field name="F1" required="N"/></message></messages>
<trailer><field name="CheckSum" required="Y"/></trailer><components/>
<fields><field number="8" name="BeginString" type="STRING"/><field number="10" name="CheckSum" type="STRING"/><field number="601" name="NoP" type="NUMINGROUP"/><field number="602" name="NoN" type="NUMINGROUP"/><field number="603" name="NoM" type="NUMINGROUP"/><field number="604" name="NoR" type="NUMINGROUP"/><field number="605" name="NoS" type="NUMINGROUP"/><field number="610" name="X1" type="STRING"/><field number="611" name="Y" type="STRING"/><field number="612" name="F1" type="STRING"/><field number="613" name="X2" type="STRING"/></fields></fix>
```

`seed_orch_686sec_anc.xml`:

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/><fixr:groupRef id='1'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='1'><fixr:numInGroup id='601'/><fixr:fieldRef id='610'/><fixr:groupRef id='2'/></fixr:group><fixr:group id='2'><fixr:numInGroup id='602'/><fixr:fieldRef id='611'/><fixr:groupRef id='3'/></fixr:group><fixr:group id='3'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:fieldRef id='35'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

`seed_hops.xml`:

```xml
<fix major="5" minor="0" servicepack="2"><header/>
<messages><message name="A" msgtype="A" msgcat="app"><component name="HopGrp" required="N"/><field name="F1" required="N"/></message><message name="B" msgtype="B" msgcat="app"><field name="F1" required="N"/></message></messages>
<trailer/><components><component name="HopGrp"><group name="NoHops" required="N"><field name="HopCompID" required="N"/><field name="HopSendingTime" required="N"/></group></component></components>
<fields><field number="627" name="NoHops" type="NUMINGROUP"/><field number="628" name="HopCompID" type="STRING"/><field number="629" name="HopSendingTime" type="UTCTIMESTAMP"/><field number="612" name="F1" type="STRING"/></fields></fix>
```

`seed_req_multipath.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/></header>
<messages><message name="M" msgtype="M" msgcat="app"><group name="NoA" required="N"><field name="A1" required="N"/><group name="NoT" required="Y"><field name="T1" required="Y"/><field name="T2" required="N"/></group></group><group name="NoB" required="N"><field name="B1" required="N"/><group name="NoT" required="Y"><field name="T1" required="N"/><field name="T2" required="N"/></group></group></message></messages>
<trailer><field name="CheckSum" required="Y"/></trailer><components/>
<fields><field number="8" name="BeginString" type="STRING"/><field number="10" name="CheckSum" type="STRING"/><field number="601" name="NoA" type="NUMINGROUP"/><field number="602" name="NoB" type="NUMINGROUP"/><field number="603" name="NoT" type="NUMINGROUP"/><field number="610" name="T1" type="STRING"/><field number="611" name="T2" type="STRING"/><field number="612" name="A1" type="STRING"/><field number="613" name="B1" type="STRING"/></fields></fix>
```

`seed_665s_req.xml`:

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/><group name="NoT" required="Y"><field name="T1" required="Y"/><field name="T2" required="N"/></group></header>
<messages><message name="M" msgtype="M" msgcat="app"><field name="F1" required="N"/></message></messages>
<trailer><group name="NoT" required="Y"><field name="T1" required="Y"/><field name="T2" required="Y"/></group><field name="CheckSum" required="Y"/></trailer><components/>
<fields><field number="8" name="BeginString" type="STRING"/><field number="10" name="CheckSum" type="STRING"/><field number="600" name="NoT" type="NUMINGROUP"/><field number="610" name="T1" type="STRING"/><field number="620" name="T2" type="STRING"/><field number="612" name="F1" type="STRING"/></fields></fix>
```

`seed_orch_req_multipath.xml`:

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='1'><fixr:numInGroup id='601'/><fixr:fieldRef id='610'/><fixr:groupRef id='3' presence='required'/></fixr:group><fixr:group id='2'><fixr:numInGroup id='602'/><fixr:fieldRef id='611'/><fixr:groupRef id='3'/></fixr:group><fixr:group id='3'><fixr:numInGroup id='603'/><fixr:fieldRef id='612' presence='required'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:componentRef id='1024'/><fixr:groupRef id='1'/><fixr:groupRef id='2'/><fixr:componentRef id='1025'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

Seeds new in v0.5, verbatim (`ORDER_SAMEKEY`; Codex r4 2):

`seed_order.xml` (one key, `NoT` at `M`'s root in the body and the trailer, equal canonical definitions, members in two orders):

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/></header>
<messages><message name="M" msgtype="M" msgcat="app"><group name="NoT" required="N"><field name="D1" required="N"/><field name="A1" required="N"/><field name="B1" required="N"/></group></message></messages>
<trailer><group name="NoT" required="N"><field name="D1" required="N"/><field name="B1" required="N"/><field name="A1" required="N"/></group><field name="CheckSum" required="Y"/></trailer><components/><fields/></fix>
```

`seed_orch_order.xml` (two groups with one numInGroup and the same members in two orders, both referenced at `M`'s root):

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='1'><fixr:numInGroup id='601'/><fixr:fieldRef id='610'/><fixr:fieldRef id='611'/><fixr:fieldRef id='612'/></fixr:group><fixr:group id='2'><fixr:numInGroup id='601'/><fixr:fieldRef id='610'/><fixr:fieldRef id='612'/><fixr:fieldRef id='611'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:componentRef id='1024'/><fixr:groupRef id='1'/><fixr:groupRef id='2'/><fixr:componentRef id='1025'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

Seeds new in v0.7, verbatim (R-W2-21; the section walk's visited dedup):

`seed_orch_req_ref.xml` (one group referenced from 1024 with `presence="required"` and from 1025 without, at one section key; no message references either; `610` is required in its own right, so the two references give different required sets):

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/><fixr:groupRef id='5' presence='required'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/><fixr:groupRef id='5'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='5'><fixr:numInGroup id='603'/><fixr:fieldRef id='610' presence='required'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:fieldRef id='35'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

`seed_orch_req_ref_ctl.xml` (the same with no member required in its own right: both references give the empty required set; `665S_REQREF` must report zero on it, where a raw-`presence` comparison would count it):

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/><fixr:groupRef id='5' presence='required'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/><fixr:groupRef id='5'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='5'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:fieldRef id='35'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

`seed_orch_665s_req.xml` (two group definitions with one numInGroup and equal members, `610` required in one only, referenced from 1024 and 1025, both `presence="required"`: `665S_REQ`'s Orchestra positive once the dedup is modelled):

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/><fixr:groupRef id='5' presence='required'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/><fixr:groupRef id='6' presence='required'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='5'><fixr:numInGroup id='603'/><fixr:fieldRef id='610' presence='required'/></fixr:group><fixr:group id='6'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:fieldRef id='35'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

`seed_665s_compref.xml` (a header group referencing one component twice, `required="N"` then `required="Y"`, whose field is required in its own right):

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/><group name="NoT" required="Y"><field name="T0" required="N"/><component name="C" required="N"/><component name="C" required="Y"/></group></header>
<messages><message name="M" msgtype="M" msgcat="app"><field name="F1" required="N"/></message></messages>
<trailer><field name="CheckSum" required="Y"/></trailer><components><component name="C"><field name="T1" required="Y"/></component></components>
<fields><field number="8" name="BeginString" type="STRING"/><field number="10" name="CheckSum" type="STRING"/><field number="600" name="NoT" type="NUMINGROUP"/><field number="609" name="T0" type="STRING"/><field number="610" name="T1" type="STRING"/><field number="612" name="F1" type="STRING"/></fields></fix>
```

`seed_orch_665s_compref.xml` (the Orchestra shape of the same: a group in 1024 referencing component 9 twice, without and then with `presence="required"`):

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/><fixr:groupRef id='5' presence='required'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/></fixr:component><fixr:component id='9'><fixr:fieldRef id='611' presence='required'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='5'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/><fixr:componentRef id='9'/><fixr:componentRef id='9' presence='required'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:fieldRef id='35'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

`seed_665s_compacc.xml` (v0.8: a header group and a trailer group, two definitions of `NoT` at one path with equal members, each referencing component `C`; v0.7's scripts count `665S` on it, the truncated second record, and v0.8's count `665S_COMPACC` and zero `665S`):

```xml
<fix major="4" minor="4"><header><field name="BeginString" required="Y"/><group name="NoT" required="N"><field name="T0" required="N"/><component name="C" required="N"/></group></header>
<messages><message name="M" msgtype="M" msgcat="app"><field name="F1" required="N"/></message></messages>
<trailer><group name="NoT" required="N"><field name="T0" required="N"/><component name="C" required="N"/></group><field name="CheckSum" required="Y"/></trailer><components><component name="C"><field name="T1" required="N"/></component></components>
<fields><field number="8" name="BeginString" type="STRING"/><field number="10" name="CheckSum" type="STRING"/><field number="600" name="NoT" type="NUMINGROUP"/><field number="609" name="T0" type="STRING"/><field number="610" name="T1" type="STRING"/><field number="612" name="F1" type="STRING"/></fields></fix>
```

`seed_orch_665s_compacc.xml` (v0.8: the Orchestra shape of the same, groups 5 and 6 with one numInGroup referenced from 1024 and 1025, each referencing component 9):

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/><fixr:groupRef id='5'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/><fixr:groupRef id='6'/></fixr:component><fixr:component id='9'><fixr:fieldRef id='611'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='5'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/><fixr:componentRef id='9'/></fixr:group><fixr:group id='6'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/><fixr:componentRef id='9'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:fieldRef id='35'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

`seed_orch_665s_compacc_empty.xml` (v0.8: the empty arm, group 6 holding only the component reference; v0.7's scripts count no `665S` on it, the second record being empty, and v0.8's count `665S_COMPACC` and `665S`):

```xml
<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository'>
<fixr:components><fixr:component id='1024'><fixr:fieldRef id='8'/><fixr:groupRef id='5'/></fixr:component><fixr:component id='1025'><fixr:fieldRef id='10'/><fixr:groupRef id='6'/></fixr:component><fixr:component id='9'><fixr:fieldRef id='611'/></fixr:component></fixr:components>
<fixr:groups><fixr:group id='5'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/><fixr:componentRef id='9'/></fixr:group><fixr:group id='6'><fixr:numInGroup id='603'/><fixr:componentRef id='9'/></fixr:group></fixr:groups>
<fixr:messages><fixr:message msgType='M' name='M'><fixr:structure><fixr:fieldRef id='35'/></fixr:structure></fixr:message></fixr:messages>
</fixr:repository>
```

### A.3 Results on the shipped dictionaries

Run, seeds first in the same invocation, from the directory the extraction recipe wrote (`<P>` = the parent
repository's `research/reviews/scripts_100_gate_a`); each seed reported non-zero on every axis §A.2's table names it
for, and `seed_orch_686sec_anc.xml` reported zero on `686sec`. **v0.7 run (2026-12-01, the v0.7 scripts and seeds
extracted from this note by §A.2's recipe, which exited 0):** each seed again reported non-zero on every axis the
table names it for; `seed_orch_req_ref_ctl.xml` reported zero on `665S_REQREF`; `seed_orch_req.xml` reported zero on
`665S_REQ` where v0.6's scripts, run in the same session over the same inputs, reported non-zero (the dedup model's
known positive), and the two script versions' `==` lines differed nowhere else. **v0.8 run (2026-12-01, the v0.8
scripts and seeds extracted from this note by §A.2's recipe, which exited 0 and wrote files identical to the ones run
while drafting v0.8; the commands below):** each seed again reported non-zero on every axis the table names it for
(`seed_orch_req.xml`'s `665S_REQ` excepted, as in v0.7); `seed_orch_req_ref_ctl.xml` reported zero on
`665S_REQREF` and `seed_orch_686sec_anc.xml` zero on `686sec`; every shipped dictionary reported zero on
`665S_COMPREF` and `665S_COMPACC`, and the zero / non-zero pattern of the table on every other axis. v0.7's scripts,
run in the same session over the same inputs, differed from v0.8's `==` lines (the new column removed) only in
`665S` on the three `compacc` seeds: non-zero on `seed_665s_compacc.xml` and `seed_orch_665s_compacc.xml` (the
truncated second record) and zero on `seed_orch_665s_compacc_empty.xml` (the dropped empty record), where v0.8's
read zero, zero and non-zero: the replay model's known positive.

```
python3 -I w2_census_v3.py <P>/seed_div.xml seed_665s.xml seed_665s_req.xml seed_685.xml seed_686.xml seed_686fs.xml \
  seed_686anc.xml seed_686pool.xml seed_686sec.xml seed_lvl.xml seed_req_samekey.xml seed_req_multipath.xml seed_hops.xml \
  seed_order.xml seed_665s_compref.xml seed_665s_compacc.xml \
  <tree>/dictionaries/FIX4*.xml <tree>/dictionaries/FIX5*.xml <tree>/dictionaries/FIXT11.xml
python3 -I w2_orch_census_v3.py seed_orch_665.xml seed_orch_665s.xml seed_orch_685.xml seed_orch_686.xml \
  seed_orch_686sec_anc.xml seed_orch_lvl.xml seed_orch_req.xml seed_orch_req_multipath.xml seed_orch_order.xml \
  seed_orch_req_ref.xml seed_orch_req_ref_ctl.xml seed_orch_665s_req.xml seed_orch_665s_compref.xml \
  seed_orch_665s_compacc.xml seed_orch_665s_compacc_empty.xml \
  <tree>/dictionaries/orchestra/OrchestraFIXLatest.xml
```

| Dictionary | 685 | 665SAMEKEY, 665MULTI, MULTIPATH_ANY | REQ_SAMEKEY, REQ_MULTIPATH | 665S, 665S_REQ | 686any, 686anc, 686sec, 686sec_anc, 686pool | LVL_ROOT_UNEXPECTED | LVL_ROOT_SCALAR, LVL_NESTED_SCALAR | HOPS_CTX | ORDER_SAMEKEY | 665S_REQREF (v0.7) | 665S_COMPREF (v0.7; v0.8 definition) | 665S_COMPACC (v0.8) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| FIX40 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | — (Orchestra axis) | 0 | 0 |
| FIX41, FIX42, FIX43, FIX44 | 0 | 0 | 0 | 0 | 0 | **non-zero** (FIX 4.4 `D`'s `NoPartySubIDs` among them) | 0 | 0 | 0 | — | 0 | 0 |
| FIX50 | **non-zero, `comp` axis only** (`LegOptionRatio`, `LegPrice` in `NoLegs`) | 0 | 0 | 0 | 0 | **non-zero** | 0 | 0 | 0 | — | 0 | 0 |
| FIX50SP1, FIX50SP2 | 0 | 0 | 0 | 0 | 0 | **non-zero** | 0 | 0 | 0 | — | 0 | 0 |
| FIXT11 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | — | 0 | 0 |
| OrchestraFIXLatest | 0 | 0 | 0 | 0 (its section walk reaches section keys: `section_keys` is non-zero) | 0 | **non-zero** | 0 | — (XML axis) | 0 | 0 | 0 | 0 |

What the zeros support: D-665-1/2 move no pre-W2 store of a shipped table, and the zero `ORDER_SAMEKEY` is the
condition under which no record's member order moves either (§2.1); the widened guard, at message and
section width, and the deleted 072 block change no shipped load (§4.1); scalar reuse is custom-only (§5.5 items 1,
2); step 1b's custom shape is reached by no shipped dictionary (§5.4). What the non-zero `LVL_ROOT_UNEXPECTED`
supports: R-W2-1's verdict change reaches shipped dictionaries (`B-666-1`). The zero `665S_REQREF` (v0.7) supports
that R-W2-21's check refuses no shipped dictionary, and the zero `665S_COMPREF` and `665S_COMPACC` (v0.8) that the
component replay changes no shipped section record. Counts are not recorded here; re-run,
seeds first, before believing any zero above.

