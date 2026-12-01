# fixpp#665, #666, #667, #668, #685, #686, #736 — group context after 100: one definition per key, the validator's bare fallback, nested caps and cache keys, the first-seen survivor, the delimiter guard, and the shared empty view (lane W2 = B96)

> **Status: v0.1 — draft for Gate A.** Issue-mode design note. Branch `wire-665-736-group-context`, cut from
> `origin/main` at `43b56978`. Nothing is implemented. No Gate A round has run.
>
> **Rulings this note applies** (owner, 2026-11-27, standing): the official FIX documents decide first; then
> QuickFIX's behaviour where copying it has no downside, with QuickFIX C++ as the drop-in target; correctness
> before everything else; every deviation from QuickFIX is recorded in the B&L. Owner rule: enumerate a defect
> CLASS on its first finding and fix it by construction (§0). The owner delegated W2 end to end on 2026-12-01
> (parent `decisions/speckit/pr-w2-665-736-group-context-owner-rulings.md`). Open decisions are not taken to the
> owner: each is a Q-n in §13 with a recommendation, and the orchestrator rules on it under that delegation.
>
> *Read* means read from source at `43b56978`; *run* names a command a reader can repeat. The census
> scripts are inlined in §A so Gate A can re-run them; their results are a Python model of the loaders'
> expansion, not the loaders themselves (§A.0 states what the model mirrors and what it does not). Claims about
> code name a function, member or file, never a line number. Re-derive any enumeration with the command next to
> it. The scope pass this note starts from (parent `research/findings/w2-b96-scope-and-b106-overlap-2026-12-01.md`)
> is treated as leads; §14 lists where this note contradicts it.

**Decisions.**

| Id | Issue | Decision |
|---|---|---|
| D-736-1 | #736 | No `const` member of `OffsetTable` writes a table that has no entries. The guard sits in each writer: `set_group_context`, the caching tail of `group_slices_status`, and `nested_group_slices`. So both public routes to the shared `kEmpty` view (`group<>()` and `offsets().…`) are covered by one rule, and `MessageView::first_unknown_` already follows it (W1 D-688-2). No per-handle empty view. |
| D-665-1 | #665 (L-100-1 bullets 1, 2), #685's membership effect | `Dictionary::build_table_view` registers each context-keyed group (`group_ctx_`) from the loaders' per-occurrence capture records (the occurrence's own path, delimiter, direct members and group-relative required members), never from the tag-de-duplicated message run. |
| D-665-2 | #665 (N5-1, the section-key bullet) | A key that two occurrences reach with different definitions (delimiter, direct-member set or required set) is refused at load: in `flush_group_ctx_delims` for message keys and in `SectionGroupSink::record` for section keys, shared by both loaders. A deviation from QuickFIX, recorded in the B&L. |
| D-685-1 | #685 | Both loaders' per-message de-duplication keeps the first occurrence in expansion order (header, body, trailer; document order): `std::ranges::stable_sort` in one shared helper. No refusal of repeated tags. |
| D-686-1 | #686 | The 072 nested-vs-parent delimiter guard runs over every per-occurrence record (each message capture with its full path, and each section record), not over the first-seen `GroupDef` per count tag. Shared by both loaders. A hand-built `table_view` stays the caller's responsibility (L-063-4 leg 1, narrowed). |
| D-666-1 | #666 | The validator's Step-3 group walk asks the read's own resolver, `table_view::wire_group_resolve`: its `registered` gates group detection, and its delimiter and members drive `consume_group` and both nested probes. What the validator does with a count tag that is not registered at the level it appears is Q-1. |
| D-667-1 | #667 | A nested sub-table is built under the root's `Config`: `nested_group_slices` (always a member of the root) passes `cfg_` to `build_nested_subview`. |
| D-668-1 | #668 | A `nested_cache_` row serves a call only when its sub-table's stored context equals the call's `ctx`, on both the exact-hit and the same-slice-reuse branches. No member is added. A row whose sub-table is null or failed its build matches on `(slice, bundle, no_tag)` as today, because its answer never reads the stored context (§7.3). |

---

## 0. The defect class, enumerated first

All seven issues are one class: **a per-occurrence group fact is answered from a per-tag store** — a store
that keeps one record per count tag (or per tag) and so cannot hold two occurrences apart — or **a shared
object is written as if it were per-occurrence state**. Each member of the class, how this note disposes of it,
and the recipe that re-derives the member list:

| # | Per-tag (or shared) store answering a per-occurrence question | Issue | Disposition |
|---|---|---|---|
| C1 | `build_table_view`'s `group_ctx_` member sets and parent paths, derived from `message_fields(mt)` after `append_run`'s per-tag de-dup (one `FieldRef`, so one `group_no_tag`, per tag) | #665 bullets 1, 2; #685 | D-665-1 |
| C2 | `flush_group_ctx_delims`' key-only de-dup (`group_ctx_delim_less` leaves the delimiter and members out; the adjacent check compares `full_path` only) | #665 N5-1 | D-665-2 |
| C3 | `SectionGroupSink::record`' first-wins per section key | #665 section bullet | D-665-2 |
| C4 | `append_run`' unstable sort: which `FieldRef` of a repeated tag survives | #685 | D-685-1 |
| C5 | the 072 guard's first-seen `groups_` (one `GroupDef` per count tag) | #686 | D-686-1 |
| C6 | the validator's bare-store fallback (`table_view::group_first_field(msg, path, no)` and its siblings fall back to the first-seen bare store on a context miss) | #666 | D-666-1 |
| C7 | `nested_cache_`' key without `ctx` | #668 | D-668-1 |
| C8 | the nested sub-table's `Config`: the default, not the root's | #667 | D-667-1 |
| C9 | the shared `kEmpty` view written through `mutable` members | #736 | D-736-1 |

Re-derive C1–C6's sources (each must list the stores named above; a run that misses one is not this recipe):
`git grep -n -E 'ranges::(sort|unique)|first-seen|group_index_by_no_tag_|keys_\.insert|group_first_field\(no_tag\)|group_member_tags\(no_tag\)|group_required_members\(no_tag\)' -- src/dictionary include/fixpp/dict/table_view.hpp include/fixpp/wire/validator.hpp`,
then disposition every hit as a per-occurrence answer (in the class) or a genuinely per-tag fact (not in it:
e.g. `length_pair_data_tag`, field type). C7–C9's sources: `git grep -n 'mutable ' -- include/fixpp/wire/offset_table.hpp include/fixpp/wire/parser.hpp` (§1.1).

**Not in the class, and left alone:** the bare store itself (`Validator::group_first_field(no_tag)` is a
frozen pure virtual, `[const §XIV.2]`, and must answer context-free); the arm-1 occurrence records 100
added (already per occurrence; after D-665-1 they duplicate `group_ctx_` at message keys, and are kept, §2.5).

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
  with no entries it returns `{.slices = {}, .status = ok, .is_group = false}` before the cache scan. A table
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
`dictionary_reify_empty_view_group_concurrency_test`, added to `FIXPP_REIFY_STANDALONE` in
`tests/dictionary/CMakeLists.txt` (genuine concurrency, a TSan target: `[const §VII.8]` keeps it out of a
bucket). **One cell per process**: the shared view is process-wide, and a write made by an earlier cell (or a
main-thread call before the threads start) would happen-before the threads and hide the race, which is W1 cell
(e)'s discipline. So each cell is its own ctest entry, `add_test(NAME dictionary_reify_empty_view_group_concurrency_test_<cell> COMMAND dictionary_reify_empty_view_group_concurrency_test --gtest_filter=<Suite>.<Cell>)`,
each labelled `dictionary;tsan;736` (the `736` label is the selector, never `-R`). A CMake check
that every `TEST` in the file has an entry is not added; the recipe `grep -c '^TEST' <file>` against
`ctest -N -L 736` is run at implementation and at Gate B.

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
- **Reach (run, §A.2–A.3).** The census over the ten shipped dictionaries reports no message key reached twice
  with different definitions, no count tag reached at two parent paths in one message (with any definitions),
  and no section key with two definitions (XML header/trailer, and FIX Latest's 1024/1025 walk); each instrument
  reports non-zero on its seed. So D-665-1 and D-665-2
  are expected to leave every shipped `table_view` byte-identical; §2.6 names the instrument that proves it.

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
  group-relative required bit, by the predicate that feeds `group_required_pairs_out` today
  (`req && group_scope_component_required && enclosing_group_no_tag != 0`), so required members are per
  occurrence too.
- `flush_group_ctx_delims` flushes the required run beside the member run (a third run parallel to
  `group_ctx_delim_pool_` in `dict_metadata_handle`; loader-private, `src/` only).
- `build_table_view`' "063 Defect-A" loop is replaced by one pass over `for_each_group_ctx_record(mt, …)`:
  `set_group_first_ctx(mt, path, no_tag, rec.delimiter)`, `add_group_member_ctx` for each direct member,
  `add_group_required_member_ctx` for each required one. `immediate_parent` and the `group_parent_path` walk
  leave this function (the cyclic-path branch with them: a capture's path is its expansion's stack, which cannot
  cycle). The FR-023 completeness sweep (`find_context_without_delim_record`) keeps checking the same
  invariant, now true by construction; whether it stays is left to the implementation's coverage assessment
  (§IX.1), not deleted here.
- The bare store loop above it and the arm-1 / section loops below it are unchanged. After D-665-1 every arm-1
  record at a message key equals that key's `group_ctx_` entry; the arm-1 store stays (it is what
  `group_registered` arm 1 and `wire_group_resolve` already read), and the redundancy is recorded, not removed.
- `as_table_view()` stays non-throwing: nothing new can fail there.

### 2.5 D-665-2 — the shape

- `flush_group_ctx_delims`: the sort becomes `std::ranges::stable_sort` (so the kept capture is the first in
  expansion order even where it does not matter), and the adjacent check flags a clash when equal keys differ in
  `full_path` (today's clamp clash) **or** in delimiter, member set, or required set (new). Its return grows
  from the offending `no_tag` to `{kind, no_tag, …}` so each loader keeps throwing its own type with a
  message naming the kind (FR-006c's rule): `xml_parse_error` / `orchestra_parse_error`, as the clamp clash does.
  `finalize`' "agree by construction" comment is rewritten to the condition.
- `SectionGroupSink::record`: on an existing key with a different definition (delimiter or members) it records a
  clash, and `flush` reports it the same way. Header-before-trailer first-wins stays for equal definitions.
- **The false-positive arm is the load-bearing one** (brain `components/dictionary.md`, "Group context keys";
  failure class 7): a group reached twice at one key with the same definition (one component used in the header
  and the body; one component used twice in a body at the same level) must still load, in both loaders.

### 2.6 Tests (RED first)

In `tests/dictionary/loader_disposition_test.cpp` (`dictionary_pure_tests`, labels include `dictionary;100`;
W2 appends a `w2` label to the entry, after its last LABELS setter, as 097–102 did):

1. **RED, bullet 2 (shape C):** a custom XML whose message `M` reaches `NoB` under `NoA` with `{X610}` and
   under `NoZ` with `{Y620}` (the `seed_div.xml` header shape moved into the body). Assert
   `tv.group_member_tags("M", {NoA}, NoB) == {X610}` and `({NoZ}, NoB) == {Y620}`, and the same through
   `group_first_field`. RED on the base whichever capture survives: one key holds the union and the other
   misses `group_ctx_`. Orchestra twin.
2. **RED, bullet 1:** `M` reaches `NoN` (same definition) under `P1` and under `P2`. Assert `NoN` is a
   member of both `P1`'s and `P2`'s `group_ctx_` set, and a parsed `M` frame reads `P2`'s instance through
   its nested `NoN`. RED on the base for exactly one parent, whichever survives. Orchestra twin.
3. **RED, N5-1:** the `seed_div.xml` body/trailer `NoT` shape: `EXPECT_THROW(…, xml_parse_error)`; the
   message names `NoT` and the message type. Loads on the base. Orchestra twin (`orchestra_parse_error`).
4. **RED, section key:** an Orchestra repository whose components 1024 and 1025 both `groupRef` one numInGroup
   with different first members, and no message referencing either: refused. Loads on the base. (The XML twin
   needs a message-free dictionary; included if the XML loader accepts one — the cell's first job is to check.)
5. **Controls (false-positive arm), both loaders:** a group reached twice at one key with the same definition
   loads; all ten shipped dictionaries load (the existing `LoaderDisposition` all-dictionaries cell).
6. **The shipped table views do not move:** `W17NoArgument.CanonicalDumpHash`
   (`tests/dictionary/test_099_fixt_framing_table_view.cpp`, `dictionary_099_tests`) hashes the canonical dump
   of every shipped dictionary's `table_view`, `group_ctx` included, against a literal. It must stay green
   unchanged. **Its known positive** (run at implementation, recorded at Gate B): a mutant that drops one
   member in the new registration loop turns at least one row RED.
7. **The validator half** of bullet 4 is §5's cells.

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
  `emit_fields.cpp` writes every `FieldRef` member, `component_index` included, into `Fields.hpp`).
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
  in-place merge when it cannot). `xml_loader_bench` is a `paired` row (§12.4).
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
   (clang/libstdc++, gcc/libstdc++, and MSVC at its `-k 0` build), recorded at Gate B with which shapes were
   RED. The sweep's parameters are fixed by that run: the smallest set that is RED on the base on the CI's
   libstdc++ lane. Until it runs, the RED is a reading.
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
  has the same block) walks `groups_`, one `GroupDef` per count tag: `parent_group_no_tag` is the parent
  at the tag's first encounter, and `first_field_tag` is the first-seen projection of the capture pool. It
  throws `group_delimiter_collision_error` when the two first-seen delimiters are equal.
- The splitter is `OffsetTable::group_slices_status`' flat `is_boundary`
  (`k > first && entries_[k].tag == delim`); `consume_group_extent`' extent is nesting-aware and correct.
- So a count tag `N` whose first-seen context is safe, nested in another message under `Q` whose delimiter
  equals `N`'s there, loads, and `Q`'s instances are mis-split. A hand-built `table_view` reaches the same
  splitter with no loader (072 FR-005a).
- **The first-seen guard can also fire on a pair that never co-occurs**: its parent and its child delimiter can
  come from different occurrences. That is a spurious refusal of a loadable dictionary, failure class 7's shape.
- **Reach (run, §A.2–A.3):** no occurrence in any shipped dictionary has a nested delimiter equal to its
  immediate parent's; the any-occurrence instrument and the first-seen instrument each report non-zero on a seed.
  The extended guard therefore refuses no shipped dictionary.

### 4.2 FIX documents and QuickFIX

A nested group whose first field equals its parent's first field has no unique parse (083's two synthetic
dialects, `tests/wire/typed_read_split_agreement_test.cpp`); QuickFIX parses such a frame by its nested
`DataDictionary` and has no load guard. Refusing at load is fixpp's existing (072) deviation, recorded in
L-063-4; W2 applies it to every occurrence, which is the same deviation at full width.

### 4.3 Options

| | Option | Outcome |
|---|---|---|
| **A** | **The guard over every per-occurrence pair** (D-686-1). | **Chosen.** Every pair that co-occurs is checked, in both loaders and every overlay (an overlay merges into the document that `build_handle_from_doc` loads, so it reaches `finalize`: read in both loaders' `load_with_overlay` paths). |
| B | A nesting-aware splitter. | Rejected (083's measurement, L-063-4): it breaks the 485-context shape where the outer delimiter is a nested count tag. |
| C | Also check a hand-built `table_view` at `table_view_builder`'s build. | Not chosen in v0.1: Q-3. |

### 4.4 D-686-1 — the shape

- **Message occurrences:** in `flush_group_ctx_delims`, before the de-dup, each capture with a non-empty
  `full_path` is checked against the capture of its immediate parent occurrence (`no_tag == full_path.back()`,
  path `full_path` minus its last element, in the same message): equal delimiters are a collision. The unclamped
  `full_path` is used, so the check holds past `kMaxGroupContextDepth`.
- **Section occurrences:** `SectionGroupSink` checks each nested section record against its parent section record.
- The result kind joins D-665-2's `{kind, …}`; the XML loader throws `group_delimiter_collision_error::make(no_tag, delimiter, parent)`
  as today, and the Orchestra loader throws what its 072 block throws today (the same type).
- **The 072 first-seen block** is subsumed for every co-occurring pair; what it adds is only the spurious case.
  Whether it is deleted is Q-4.

### 4.5 Tests (RED first)

In `tests/dictionary/loader_disposition_test.cpp`:

1. **RED:** message `A`: group `P{P1, N{X1}}`; message `B`: group `Q{X1, N{X1}}` (the census's
   `seed_686.xml`). `EXPECT_THROW(…, group_delimiter_collision_error)`. **Its first job is to confirm the
   base loads it**; if the base already refuses, the premise is wrong and the cell is re-designed. Orchestra twin.
2. **RED, section:** a header group `P{X1, N{X1}}` reached by no first-seen guard pair (built so `N`'s first-seen
   context is a body one). Refused.
3. **Controls (false-positive arm):** a nested delimiter equal to a grandparent's or a sibling's delimiter (not
   the immediate parent's) loads; all ten shipped dictionaries load.
4. **Hand-built:** `TypedReadSplitAgreement.OutOfScopeWireProbesUnchanged` and the 072 census cells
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

### 5.2 FIX documents and QuickFIX

- QuickFIX validates a group through the same `getGroup(msgType, field)` definition its parser used, per
  occurrence, so its validator and parser cannot disagree.
- A NumInGroup tag outside its group is not a field of that message level: QuickFIX's `checkIsInMessage`
  rejects it with `TagNotDefinedForMessage` (SessionRejectReason 2). A scalar reuse declared at that level is an
  ordinary field and passes. (Read in `reference-engines/quickfix-cpp/src/C++/DataDictionary.cpp`; re-check at
  implementation.)

### 5.3 D-666-1 — the shape

- `validate_group_level` gates on `dict_.wire_group_resolve(msg_type, parent_path, tag).registered`.
- `consume_group` takes `delimiter` and `members` from the same resolution, resolved once per call; both
  nested probes ask `wire_group_resolve(…, child_path, t).registered`.
- Required members: after D-665-1 a `group_ctx_` hit is exact per occurrence. A section-record hit has no
  required set today (`group_record` holds delimiter and members). Q-2.
- The cost is a second and third hash probe on a `group_ctx_` miss for a tag whose `group_bit` or
  `ctx_key_bit` is set; group-free traffic still short-circuits on the bit pre-filter.
  `validator_bench` is a `paired` row (§12.4).
- **What the validator does with a count tag that is not registered here** is Q-1. The recommendation there:
  a scalar declared at this level is a plain field (read parity, QuickFIX parity); otherwise
  `wire_unexpected_tag` (QuickFIX's `TagNotDefinedForMessage`). Either way this is a verdict change on shipped
  dictionaries, recorded as BREAKING in the B&L.

### 5.4 Tests (RED first)

A new file `tests/wire/test_w2_validator_group_registration.cpp` in `wire_dict_tests` (it needs real dictionaries):

1. **RED, scalar reuse:** `kScalarReuseXml`'s `V2` with `600=2` validated strictly: the verdict matches the read
   (`group_slices_status(600).is_group == false`, so the field validates as a plain NumInGroup field and the
   message passes). RED on the base (`wire_required_field_missing`).
2. **RED, a definition that differs from the bare one:** 100's `Divergent100` / `test_100_section_divergent.cpp`
   fixtures (a header group whose occurrence definition differs from the bare store's), a frame valid under the
   occurrence's definition: accepted. RED on the base.
3. **The agreement sweep:** for every key of every shipped dictionary (100's D9 sweep's key list,
   `tests/dictionary/test_100_registration_records.cpp`), the validator's group decision equals the read's
   registration. Green on the base for shipped keys except where §5.1's wrong-level case applies; the cell
   reports the keys where they differed on the base.
4. **Q-1's cell**, FIX 4.4 `D` with `802=2|523=x` at the root: today rejected with `wire_required_field_missing`
   (ref tag 523); under the recommendation, `wire_unexpected_tag` (ref tag 802) and SessionRejectReason 2 through
   `wire_error_to_session_reject_reason`. Written after the ruling, and after B106 lands (§11).
5. **Cells that pin today's verdict and must move:** re-derive with
   `git grep -n -E 'wire_required_field_missing|RequiredFieldMissing' -- tests/wire tests/session tests/conformance | grep -i -E 'group|802|count'`
   and disposition each hit at implementation.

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
- **By construction afterwards:** a sub-table indexes a subset of one instance of a root that parsed, so it fits
  the root's entry cap, and its nested instances fit the per-instance cap the root's read of the enclosing
  instance already passed. The nested **entry-cap** leg of row 2 becomes unreachable through the getters and the
  generated accessors; the **probe-budget** leg stays (100 research D7 witness (ii): a crafted cluster inside
  one instance can exceed the sub-table's smaller per-build budget).
- **This is a C-ABI result change** (`[const §X.7]`: a call that returned `FIXPP_ERR_WIRE_LIMIT_EXCEEDED` now returns
  `FIXPP_ERR_OK` with the instances). `message.h`'s row 2 and its "defensive" paragraph are amended and
  marked with the next C-ABI minor (1.19 is current, `include/fix/c_api/version.h`), BREAKING by §X.7's
  definition though no caller can be broken by a read that now succeeds. Q-5 asks whether it bumps on its own
  or rides B106's bump if B106 bumps first.
- DoS: the root's caps already bound the whole frame; inheriting them adds no work the root's build did not
  already admit.

### 6.3 Tests — cells that exist and flip

Re-derive the pinned cells: `git grep -n 'D7i_' -- tests`. At `43b56978` they are in
`tests/capi/test_100_group_getters.cpp` (`capi_pure_tests`, the first read and the repeat),
`tests/wire/test_100_group_read_status.cpp` and `tests/wire/test_100_typed_reads.cpp` (`wire_dict_tests`).

1. **RED by flipping:** each D7i cell's assertion becomes the successful nested read (OK, the instance count
   the frame carries, the nested members readable), and its name says so
   (`…_NestedReadInheritsRootCaps_Ok`). Each flipped cell is RED on the base. The comment that names FR-011
   and research D7 (i) is rewritten to name D-667-1.
2. **Controls that must stay `limit_exceeded`:** `SeedHookStatus100.D7ii_NestedSubBuildOverProbeBudget_LimitExceededTwice`
   and `SeedHookTyped100.D7ii_TypedNestedSubBuildOverProbeBudget_ReadFailedTwice` (`wire_seed_hook_tests`).
   Re-check at implementation that their roots do not rely on the default `Config`.
3. **Coverage (§IX.1):** `resolve_nested_result`' `wire_offset_table_full → limit_exceeded` arm stays covered
   by the D7ii cells. The entry-cap breach inside `OffsetTable::build` stays covered by root-level cells. No arm
   becomes uncovered by D-667-1 alone; the verify record states it after the coverage run.
4. **Contracts that pin today's behaviour:** 100's FR-011 ("At a nested level it is the sub-table's
   wire_offset_table_full (research D7)") and research D7 (i); 100's data-model and quickstart where they cite
   construction (i). Re-derive: `git grep -n -E 'D7 ?\(i\)|default .?Config|default entry cap' -- specs/100-wire-group-read-integrity include src tests`.
   `specs/100-…` is frozen: its records are flagged in brain `components/wire.md` (§9), not edited.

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
| **A** | **Match a row only when its sub-table's `stored_group_context()` equals the call's `ctx`** (D-668-1). | **Chosen.** No member is added, so `nested_cache_row` and `offset_table_test_access::nested_cache_row_size` do not move and abidiff has nothing to report. |
| B | `ctx` in the row key. | Rejected: the row grows by a `group_context` (a `string_view` and a fixed path array), every 100 D10 room-stepping cell that sizes arenas by `nested_cache_row_size` moves, and the information is already in the sub-table. |

### 7.3 D-668-1 — the shape, and its interaction with D-736-1

- Equality is `msg_type` by content, `depth`, and the first `depth` path elements: one helper,
  `same_group_context(a, b)`, beside `group_context`. A test helper of that name exists in
  `tests/capi/message_write_test.cpp`; the library one does not replace it.
- **Exact hit:** a row with the call's `(slice, bundle, no_tag)` serves only if its context matches; otherwise the scan
  continues, and a miss builds a sub-table for this context and pushes its row. **Reuse:** the first row for
  `(slice, bundle)` whose context matches.
- **A row whose sub-table is null or failed its build** (`!table->build_status()`, an empty table, whose stored
  context D-736-1 no longer writes) matches on `(slice, bundle, no_tag)` as today, whatever the context. Its answer
  is `resolve_nested_result`' mode (a) or (c), which reads the build status and the call's own `ctx`, never
  the stored one. That keeps 100 research D10's "a repeat fails the same way" and the D7ii cells' "the nested
  read cached its sub-table" set-up: without this rule a failed sub-table would never match and would be rebuilt
  on every repeat.

### 7.4 Tests (RED first)

In `tests/wire/nested_group_slices_cache_test.cpp` (`wire_pure_tests`):

1. **RED:** one slice, one bundle (a table built through `table_view_builder` that registers the nested count tag
   under `(M1, [P])` and not under `(M2, [P])`), the six-argument overload called with the `M1` context and
   then the `M2` one: the second answers not a group. RED on the base.
2. **Reuse branch RED:** the same, with the second call on another `no_tag` of the same slice.
3. **Controls:** the same context twice builds once (`offset_table_test_access::resolve` returns the same
   sub-table); a failed sub-table's row serves a second context with the same failure (D10), its repeat too.
4. The existing `NestedGroupSlicesCache.*` cells and 100's D10 room-stepping cells stay green unchanged.

---

## 8. B&L delta (the live `spec/behaviors-and-limitations.md`)

- **Closed → `behaviors-and-limitations-closed.md`:**
  - `L-100-1` — bullets 1 and 2 by D-665-1, bullet 3 (N5-1) and the section-key bullet refused by D-665-2,
    bullet 4 by D-666-1. Closed only if every bullet is disposed of at Gate B; a bullet left open keeps the row
    live, narrowed to it.
  - `L-100-2` by D-668-1; `L-100-3` by D-667-1; `L-077-2` by D-685-1 (its XML half recorded in the closing line).
- **Amended:** `L-063-4` — leg 1's load-path residual (072 FR-005b, "a collision only in a non-first-seen context
  … is unguarded") is closed by D-686-1; the hand-built `table_view` residual (FR-005a) stays, so the row stays
  live, narrowed, with an "Amended (W2)" line.
- **Amended:** `B-688-1`'s threading bullet: "A null reify handle's shared empty view is never written by
  `unknown_fields()`" becomes "… is never written by any `const` member (D-736-1)".
- **Amended:** `B-100-1` / `B-100-5` where they state the nested entry-cap ending (D-667-1), and `B-100-4`
  where it says the validator keeps the bare fallback (D-666-1).
- **New:**
  - `B-736-1` — a null (moved-from) reify handle's view is safe to read from any number of threads; no
    `const` member writes a table with no entries. A nested read through an empty root declines.
  - `B-665-1` — group membership is per occurrence: a count tag reached under two parents, or at two paths with
    different definitions, reads each at its own definition (QuickFIX parity).
  - `B-665-2` — **deviation from QuickFIX:** a dictionary that defines one count tag differently at one key
    (body and trailer at the root; header and trailer in Orchestra) is refused at load, with the kind named.
  - `B-685-1` — a tag repeated in one message keeps its first occurrence's attributes, on every standard
    library; on shipped `FIX50.xml` this fixes the legs messages' `component_index`.
  - `B-686-1` — the delimiter guard covers every occurrence; Q-4 decides whether a dictionary the old guard
    refused spuriously now loads.
  - `B-666-1` — **BREAKING (verdicts on shipped dictionaries):** the validator decides group-ness as the read
    does; Q-1's ruling states the wrong-level ending and the reject reason.
  - `B-667-1` — **BREAKING by `[const §X.7]`:** nested reads run under the root's caps; the nested getter's
    entry-cap ending is gone (C-ABI minor per Q-5).
  - `B-668-1` — the six-argument `nested_group_slices` answers each context by its own registration.

---

## 9. Documents to amend or flag

Each list comes from a recipe, re-run at implementation; every hit is dispositioned.

- **Code and test comments that state what the code does not do** (amended in the PR):
  `git grep -n -E 'agree by construction|first-seen wins|Stable sort by tag|pre-dedup context|ignored on a warm hit|keyed without|default (entry cap|OffsetTable::Config|Config)|kEmpty' -- src include tests tools`.
  Known positives (a run that misses one is not this recipe): `append_run`'s "Stable sort" comment (becomes
  true), `finalize`' "agree by construction", `build_table_view`' "pre-dedup context that survives
  finalize()", `nested_group_slices`' doc comment in `offset_table.hpp` ("ctx is ignored on a warm hit"),
  `message.h`'s "default entry cap" paragraph, and `reify.cpp`'s `kEmpty` comment.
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
| Wire format / parser | **yes** | offset-table semantics: D-667-1, D-668-1, D-736-1; validator change: D-666-1 |
| Codegen layout (dictionary loader) | **yes** | D-665-1, D-665-2, D-685-1, D-686-1 (loader output and refusals; no generated header is expected to change, §12.5) |
| ABI surface / error semantics | **yes**, C-ABI documented result | D-667-1 (`message.h` row 2; `[const §X.7]`); no symbol, constant or error code is added |
| a new `.specify/` document | **yes** | this note |

All four Appendix A controls apply: Codex Gate A on this note; `/clarify` by hand (the rulings record holds Q-1
to Q-6's rulings); `/analyze` by the spec-analyzer over the converged note; the owner's `/plan` sign-off is the
2026-12-01 delegation.

**Layout and ABI.**
- No decision adds a member to `OffsetTable`, `MessageView`, `owning_message_handle`, `nested_cache_row` or
  `group_span`. D-667-1 changes a private static's parameters (out of line).
- D-665-1 adds a run to `dict_metadata_handle` (`src/`, private).
- Q-2's option (b) would add a member to `table_view`'s `group_record` (a public header): abidiff and size pins
  then apply.
- Re-derive the size pins before and after: `git grep -n -E 'sizeof\((wire::|dict::)?(OffsetTable|MessageView|owning_message_handle|nested_cache_row|group_span|group_record|group_ctx_entry|table_view|FieldRef)' -- include src tests bench`,
  then a full `-k 0` build (the memory rule: size pins live in tests too).

---

## 11. Ordering with lane S3 (B106)

- B106 edits `include/fixpp/wire/validator.hpp` (`check_field_type`, `validate_field`, `check_fields`),
  `include/fixpp/dict/table_view.hpp` (`enum_valid`), `reject_reason_map.hpp`, `core/error.hpp`,
  `wire/errors.hpp` and `src/capi/error.cpp`, and is expected to merge first. W2 edits `validator.hpp`'s Step-3
  walk (`validate_group_level`, `consume_group`) and, only under Q-2 (b), `table_view.hpp`'s group records.
  Different functions; a textual merge is expected to be clean.
- **Plan:**
  1. W2 lands D-736-1, D-667-1, D-668-1, D-685-1, D-665-1/2 and D-686-1 first; none touches B106's files.
  2. D-666-1 is implemented last.
  3. When B106 merges, `git merge origin/main` into the W2 branch at once (the memory rule for a peer PR that
     lands mid-feature), then re-run B106's cells (`validator_enum_domain_test.cpp`,
     `validator_type_check_test.cpp`, 103's tag-7 cell) and W2's validator cells together.
  4. If B106 has not merged when D-666-1 is ready, D-666-1 waits for it rather than the reverse.
- **W2 cells that can move when B106 lands:** §5.4 item 4 (Q-1's ending: its reject reason goes through
  `wire_error_to_session_reject_reason`, which B106 edits: a reason-4 slot and a re-scoped reason 6); any cell
  pinning a reject on a group member's type or enum (B106 changes those endings). §5.4 items 1–3 assert
  acceptance or agreement and should not move.
- **C-ABI version:** B106 may bump the C-ABI minor (a new `FIXPP_ERR_*`); D-667-1 needs one too (Q-5). Whichever
  merges second takes the next number, re-read from `include/fix/c_api/version.h` after the merge.

---

## 12. Verification plan

1. **RED first, per issue:** each cell in §1.5, §2.6, §3.5, §4.5, §5.4, §6.3 and §7.4 is run on the base and its
   RED recorded (lane, binary, cell) before the fix; a cell that is green on the base is re-designed, not kept.
2. **Targeted ctest (Linux, clang debug, then gcc release of the touched targets):** the entries that hold the
   touched sources — `dictionary_pure_tests`, `dictionary_099_tests`, `dictionary_100_tests`,
   `wire_pure_tests`, `wire_dict_tests`, `wire_seed_hook_tests`, `capi_pure_tests`, the new
   `dictionary_reify_empty_view_group_concurrency_test_*` entries and W1's
   `dictionary_reify_shared_empty_view_concurrency_test`. Re-derive the set from the diff (`git diff --name-only origin/main..HEAD -- tests`
   mapped through `compile_commands.json` and `ctest --show-only=json-v1`, the recipe in
   `tests/dictionary/CMakeLists.txt`' 103 note). Select by label (`-L w2`, `-L 736`, plus the buckets'
   labels), never `-R`. Then one full `ctest` on `linux-clang-debug` (owner, the delegation's test scope), and the
   whole pytest suite and every buildless Tier-1 step before the first labelled push (memory rule).
3. **Sanitizers, targeted only:** `linux-clang-tsan` with `-L 736` and W1's cell; ASan and UBSan on the touched
   buckets above. Not `-L session` or a full sanitizer run.
4. **`[const §VIII.2]`:** `bench/wire/validator_bench` (D-666-1), `bench/dictionary/xml_loader_bench` (D-685-1,
   D-665-2, D-686-1) and `bench/wire/parser_bench` (D-736-1's branch in `set_group_context`) are `paired` rows in
   `bench/ci-suite.txt`. W1's R-W1-4 route applies: measure first; an over-band row is posted in the PR thread with
   its figures and a recommendation, and the owner's ratification there is a merge condition. No band is
   accepted in advance. **`bench/ci-suite.txt`:** W2 adds no bench binary, so it is unchanged; the new test binary
   is not a bench and has no row.
5. **Codegen:** the golden tests (v42, v44, v50sp2, vt11, vlatest) must stay green unchanged; the census finds no
   `rule`/`group_no_tag` conflict and no `component_index` conflict on a codegen'd dictionary. A golden that moves
   is a finding, not a regeneration.
6. **Coverage (`[const §IX.1]`):** touched modules `wire` and `dictionary`; every uncovered new or newly reachable
   line gets a recorded assessment, including the FR-023 sweep's status after D-665-1 (§2.4) and the nested
   entry-cap arm after D-667-1 (§6.3).
7. **MSVC `-k 0` (the one sandbox, under `.sandbox-lock`):** the libraries `fixpp_dictionary`
   (`src/dictionary/CMakeLists.txt`), `fixpp_wire` (`src/wire/CMakeLists.txt`), `fixpp_capi_objects`,
   `fixpp_capi` and `fixpp_capi_shared` (`src/capi/CMakeLists.txt`), the generator `fixpp-codegen`
   (`tools/codegen/fixpp-codegen/CMakeLists.txt`), and the test targets `dictionary_pure_tests`,
   `dictionary_099_tests`, `dictionary_100_tests`, `wire_pure_tests`, `wire_dict_tests`, `wire_seed_hook_tests`,
   `capi_pure_tests`, `dictionary_reify_empty_view_group_concurrency_test`,
   `dictionary_reify_shared_empty_view_concurrency_test`, and the D-685-1 sweep's MSVC base run (§3.5). Re-derive
   from the diff as in item 2; the target names above are read from the CMake files at `43b56978`
   (`git grep -n -E 'add_library\(fixpp|add_executable\(' -- src tools tests`).
8. **Census re-run at Gate B:** §A's scripts over the ten shipped dictionaries and the seeds; every seed must
   report non-zero on its axis before a zero is believed.
9. **`codegraph sync` in `fixpp-parallel`** after each code-changing step.

---

## 13. Open questions (each with a recommendation; the orchestrator rules)

- **Q-1 (D-666-1): a count tag that is not registered at the level where it appears.** Options:
  (a) validate it as a plain field (read parity; accepts `802=2|523=x` at the root of a FIX 4.4 `D`, which
  today is rejected); (b) keep today's bare-store walk for that case (no verdict change; the validator stays
  stricter than the read there); (c) a scalar declared at that level (the scalar-reuse case) is a plain field,
  anything else is `wire_unexpected_tag` (SessionRejectReason 2). **Recommendation: (c)** — it is QuickFIX's
  `TagNotDefinedForMessage`, it agrees with the read on every registered key and on scalar reuse, and it
  rejects what both FIX and QuickFIX reject. "Declared at this level" comes from D-665-1's per-occurrence
  records plus one root-level record per message (the root's direct members), so it is exact, not the flat valid
  set. It changes verdicts on shipped dictionaries for malformed frames (BREAKING row `B-666-1`). Fallback if
  the ruling wants no new reject: (b).
- **Q-2 (D-666-1): required members at a section-record (or arm-1-only) key.** (a) keep
  `group_required_members`' bare fallback there (a residual, recorded); (b) give `group_record` a required set,
  filled from the captures and the section walk, and return it from `wire_group_resolve`. **Recommendation: (b)** —
  it is the same class (C6) and closes it; cost: a public-header struct member (abidiff, §10).
- **Q-3 (D-686-1): guard a hand-built `table_view` too?** **Recommendation: no** — keep 072 FR-005a's residual
  in `L-063-4`: `table_view_builder`'s build is non-throwing, and a hand-built table is caller-validated by
  contract. Revisit if a public loader-free construction path appears.
- **Q-4 (D-686-1): delete the 072 first-seen guard?** **Recommendation: delete it**, with a cell showing the
  dictionary it alone refused (parent and child delimiters from different occurrences) now loads. A spurious
  refusal is class 7's defect, and the per-occurrence guard covers every pair that co-occurs. Keeping it costs a
  known false positive.
- **Q-5 (D-667-1): the C-ABI minor bump.** **Recommendation:** bump once for W2 (the next free minor after B106
  merges), marked BREAKING on `message.h`'s amended row per `[const §X.7]`, in the PR description and in `B-667-1`.
- **Q-6 (D-665-1): keep the arm-1 occurrence store** now that `group_ctx_` holds the same keys?
  **Recommendation: keep** (no deletion of a working store in a bug-fix lane); record the redundancy in brain
  `dictionary.md` and file a follow-up if a measurement shows its cost.

---

## 14. Where this note contradicts the scope pass

1. **#685 is reachable on a shipped dictionary** (`FIX50.xml`, the `component_index` axis; §3.1). The scope pass
   left reach unverified; the batch line says "latent, custom".
2. **#736 has a third writer:** `offsets().nested_group_slices` with a caller-supplied slice pushes into
   `nested_cache_` and builds a sub-table on the default resource (§1.1). The scope pass said `nested_cache_` is
   not reached.
3. **#666 changes verdicts on shipped dictionaries** (a count tag at an unregistered level; §5.1). The scope pass
   put its reach at custom dictionaries and hand-built tables.
4. **#665's fix also fixes #685's membership effect**, because `group_ctx_` members come from the de-duplicated
   run (§2.1); the scope pass listed them as separate surfaces.
5. **#667 changes a documented C-ABI result** (`message.h` row 2), so the ABI trigger applies (§6.2); the scope
   pass listed the wire triggers only.
6. **#736's W1 control already exists** (`ReifySharedEmptyViewConcurrency.*`); the scope pass proposed a new one.
7. **The D7i cells are in three files**, not one (§6.3; re-derive with `git grep -n 'D7i_' -- tests`).

---

## Gate A

No round has run. Each round's applied findings and disagreements are recorded here, newest first.

---

## A. Census (run 2026-12-01; Python 3, `python3 -I`, over the files at `43b56978`)

### A.0 What the model mirrors, and what it does not

- **Mirrors** (read in `LoaderState::finalize` / `expand_field_list` and the Orchestra twins): messages sorted
  bytewise by MsgType; per message, `<header>`, then the body, then `<trailer>` (Orchestra: the message's
  `<fixr:structure>`, where 1024/1025 are ordinary `componentRef`s); components expanded inline; a group's
  count tag emitted at the outer level before its members; a group's delimiter = the first member emitted at
  its level (a nested count tag included); `rule` = the occurrence's own `required`/`presence`;
  `group_no_tag` = innermost enclosing group; component = innermost enclosing component (carried through groups).
- **Does not mirror:** overlays, the step counter, `unresolved_group_policy`, enum and type parsing, the
  required-scope component-AND. Names, not tag numbers, identify XML fields (names are unique in a QuickFIX XML).
  A cycle guard skips a component already on the stack, as the loaders' walks do.

### A.1 The scripts

`w2_census.py` (QuickFIX XML):

```python
#!/usr/bin/env python3
# W2 census (read-only). Mirrors the XML loader's per-message expansion: messages sorted
# bytewise by msgtype; header, then body, then trailer; components inline; a <group>
# emits its count tag at the OUTER level before descending.
# Reports, per dictionary:
#  685: tags reached >=2 times in one message's expansion whose (rule, group_no_tag,
#       component) differ  -> the unstable de-dup survivor can matter.
#  665: one count tag reached >=2 times in one message with different (delimiter, members)
#       split into SAMEKEY (same parent path: the flush keeps one capture) and MULTIPATH
#       (different parent paths: group_ctx_ takes the union of members).
#  665S: section records (header/trailer walk) at one (path,no_tag) with different defs.
#  686: a nested occurrence whose delimiter equals its immediate parent occurrence's
#       delimiter (ANY occurrence) vs the 072 guard's first-seen-only check.
import sys, xml.etree.ElementTree as ET
from collections import defaultdict

def run(path):
    root = ET.parse(path).getroot()
    comps = {c.get('name'): c for c in (root.find('components') if root.find('components') is not None else [])}
    hdr, trl = root.find('header'), root.find('trailer')
    msgs = sorted(root.find('messages'), key=lambda m: m.get('msgtype').encode())
    res = {'685': [], '665SAMEKEY': [], '665MULTI': [], 'MULTIPATH_ANY': [], '686any': [], '686firstseen': [], 'maxrun': 0}
    first_group = {}      # no_tag -> (parent_no_tag, delimiter) first-seen (loader's groups_)
    for m in msgs:
        occ = []          # field occurrences: (name, rule, group, comp)
        groups = []       # (path tuple, no_tag, delimiter, members tuple)
        def walk(node, gpath, comp, stack, level):
            for ch in node:
                if ch.tag == 'field':
                    occ.append((ch.get('name'), ch.get('required', 'N'), gpath[-1] if gpath else None, comp))
                    if level is not None: level.append(ch.get('name'))
                elif ch.tag == 'component':
                    n = ch.get('name')
                    if n in stack or n not in comps: continue
                    walk(comps[n], gpath, n, stack | {n}, level)
                elif ch.tag == 'group':
                    g = ch.get('name')
                    occ.append((g, ch.get('required', 'N'), gpath[-1] if gpath else None, comp))
                    if level is not None: level.append(g)
                    mem = []
                    walk(ch, gpath + [g], comp, stack, mem)
                    if mem:
                        groups.append((tuple(gpath), g, mem[0], tuple(mem)))
                        first_group.setdefault(g, (gpath[-1] if gpath else None, mem[0]))
        for sec in (hdr, m, trl):
            if sec is not None: walk(sec, [], None, frozenset(), None)
        res['maxrun'] = max(res['maxrun'], len(occ))
        by = defaultdict(list)
        for o in occ: by[o[0]].append(o[1:])
        for name, os in by.items():
            if len(os) > 1 and len(set(os)) > 1:
                axes = []
                if len({o[1] for o in os}) > 1: axes.append('group')
                if len({o[0] for o in os}) > 1: axes.append('rule')
                if len({o[2] for o in os}) > 1: axes.append('comp')
                res['685'].append((m.get('msgtype'), name, len(occ), '+'.join(axes), os[:4]))
        gb = defaultdict(list)
        for (p, g, d, mem) in groups: gb[g].append((p, d, frozenset(mem)))
        for g, os in gb.items():
            if len({p for (p, _, _) in os}) > 1:
                res['MULTIPATH_ANY'].append((m.get('msgtype'), g, sorted({p for (p, _, _) in os}, key=str)[:3]))
        for g, os in gb.items():
            defs = {(d, mem) for (_, d, mem) in os}
            if len(defs) < 2: continue
            paths = defaultdict(set)
            for (p, d, mem) in os: paths[p].add((d, mem))
            if any(len(v) > 1 for v in paths.values()):
                res['665SAMEKEY'].append((m.get('msgtype'), g, sorted({p for p in paths}, key=str), sorted({d for (d, _) in defs})))
            if len(paths) > 1:
                res['665MULTI'].append((m.get('msgtype'), g, sorted(paths, key=str)[:3], sorted({d for (d, _) in defs})))
        dmap = {}
        for (p, g, d, mem) in groups: dmap.setdefault((p, g), set()).add(d)
        for (p, g, d, mem) in groups:
            if not p: continue
            parent = dmap.get((p[:-1], p[-1]), set())
            if d in parent:
                res['686any'].append((m.get('msgtype'), g, p, d))
    for g, (par, d) in first_group.items():
        if par is not None and first_group.get(par, (None, None))[1] == d:
            res['686firstseen'].append((g, par, d))
    # 665S: section records, header then trailer, first wins per (path,no_tag)
    sec = defaultdict(set)
    def swalk(node, gpath, stack, level):
        for ch in node:
            if ch.tag == 'field':
                if level is not None: level.append(ch.get('name'))
            elif ch.tag == 'component':
                n = ch.get('name')
                if n in stack or n not in comps: continue
                swalk(comps[n], gpath, stack | {n}, level)
            elif ch.tag == 'group':
                g = ch.get('name')
                if level is not None: level.append(g)
                mem = []
                swalk(ch, gpath + [g], stack, mem)
                if mem: sec[(tuple(gpath), g)].add((mem[0], tuple(mem)))
    for s in (hdr, trl):
        if s is not None: swalk(s, [], frozenset(), None)
    res['665S'] = [(k, sorted(v)) for k, v in sec.items() if len(v) > 1]
    return res

for p in sys.argv[1:]:
    r = run(p)
    print(f"== {p}: maxrun={r['maxrun']} 685={len(r['685'])} 665SAMEKEY={len(r['665SAMEKEY'])} 665MULTI={len(r['665MULTI'])} MULTIPATH_ANY={len(r['MULTIPATH_ANY'])} 665S={len(r['665S'])} 686any={len(r['686any'])} 686firstseen={len(r['686firstseen'])}")
    axes = defaultdict(int)
    for h in r['685']: axes[h[3]] += 1
    if axes: print('   685 by axis:', dict(axes))
    for k in ('685', '665SAMEKEY', '665MULTI', 'MULTIPATH_ANY', '665S', '686any', '686firstseen'):
        for h in r[k][:3]: print('   ', k, h)
```

`w2_orch_census.py` (Orchestra):

```python
#!/usr/bin/env python3
# W2 Orchestra census (read-only): the same four reports as w2_census.py, over a FIX
# Orchestra repository. One expansion per message's <fixr:structure> (header/trailer are
# componentRefs 1024/1025 inside it); groupRef emits its numInGroup at the OUTER level first.
import sys, xml.etree.ElementTree as ET
from collections import defaultdict
NS = '{http://fixprotocol.io/2020/orchestra/repository}'
def run(path):
    root = ET.parse(path).getroot()
    comps = {c.get('id'): c for c in root.iter(NS + 'component')}
    groups = {g.get('id'): g for g in root.iter(NS + 'group')}
    res = {'685': [], '665SAMEKEY': [], '665MULTI': [], 'MULTIPATH_ANY': [], '686any': [], 'maxrun': 0, 'msgs': 0}
    msgs = sorted(root.iter(NS + 'message'), key=lambda m: (m.get('msgType') or '').encode())
    for m in msgs:
        st = m.find(NS + 'structure')
        if st is None: continue
        res['msgs'] += 1
        occ, gl = [], []
        def walk(node, gpath, comp, stack, level):
            for ch in node:
                if ch.tag == NS + 'fieldRef':
                    occ.append((ch.get('id'), ch.get('presence', ''), gpath[-1] if gpath else None, comp))
                    if level is not None: level.append(ch.get('id'))
                elif ch.tag == NS + 'componentRef':
                    i = ch.get('id')
                    if i in stack or i not in comps: continue
                    walk(comps[i], gpath, i, stack | {i}, level)
                elif ch.tag == NS + 'groupRef':
                    i = ch.get('id')
                    if i in stack or i not in groups: continue
                    g = groups[i]; t = g.find(NS + 'numInGroup').get('id')
                    occ.append((t, ch.get('presence', ''), gpath[-1] if gpath else None, comp))
                    if level is not None: level.append(t)
                    mem = []
                    walk(g, gpath + [t], comp, stack | {i}, mem)
                    if mem: gl.append((tuple(gpath), t, mem[0], tuple(mem)))
        walk(st, [], None, frozenset(), None)
        res['maxrun'] = max(res['maxrun'], len(occ))
        by = defaultdict(list)
        for o in occ: by[o[0]].append(o[1:])
        for name, os in by.items():
            if len(os) > 1 and len(set(os)) > 1:
                axes = []
                if len({o[1] for o in os}) > 1: axes.append('group')
                if len({o[0] for o in os}) > 1: axes.append('rule')
                if len({o[2] for o in os}) > 1: axes.append('comp')
                res['685'].append((m.get('msgType'), name, len(occ), '+'.join(axes), os[:4]))
        gb = defaultdict(list)
        for (p, g, d, mem) in gl: gb[g].append((p, d, frozenset(mem)))
        for g, os in gb.items():
            if len({p for (p, _, _) in os}) > 1:
                res['MULTIPATH_ANY'].append((m.get('msgType'), g, sorted({p for (p, _, _) in os}, key=str)[:3]))
        for g, os in gb.items():
            defs = {(d, mem) for (_, d, mem) in os}
            if len(defs) < 2: continue
            paths = defaultdict(set)
            for (p, d, mem) in os: paths[p].add((d, mem))
            if any(len(v) > 1 for v in paths.values()):
                res['665SAMEKEY'].append((m.get('msgType'), g, sorted(paths, key=str)[:3], sorted({d for (d, _) in defs})))
            if len(paths) > 1:
                res['665MULTI'].append((m.get('msgType'), g, sorted(paths, key=str)[:3], sorted({d for (d, _) in defs})))
        dmap = {}
        for (p, g, d, mem) in gl: dmap.setdefault((p, g), set()).add(d)
        for (p, g, d, mem) in gl:
            if p and d in dmap.get((p[:-1], p[-1]), set()):
                res['686any'].append((m.get('msgType'), g, p, d))
    # 665S / 686 on the section walk: components 1024 (header) then 1025 (trailer), every depth;
    # each section key (path, numInGroup) with its (delimiter, members); a key with two definitions
    # is a 665S hit; a nested section record whose delimiter equals its parent section record's is 686sec.
    sec = defaultdict(set)
    def swalk(node, gpath, stack, level):
        for ch in node:
            if ch.tag == NS + 'fieldRef':
                if level is not None: level.append(ch.get('id'))
            elif ch.tag == NS + 'componentRef':
                i = ch.get('id')
                if i in stack or i not in comps: continue
                swalk(comps[i], gpath, stack | {i}, level)
            elif ch.tag == NS + 'groupRef':
                i = ch.get('id')
                if i in stack or i not in groups: continue
                g = groups[i]; t = g.find(NS + 'numInGroup').get('id')
                if level is not None: level.append(t)
                mem = []
                swalk(g, gpath + [t], stack | {i}, mem)
                if mem: sec[(tuple(gpath), t)].add((mem[0], tuple(mem)))
    for cid in ('1024', '1025'):
        if cid in comps: swalk(comps[cid], [], frozenset({cid}), None)
    res['665S'] = [(k, sorted(v)) for k, v in sec.items() if len(v) > 1]
    res['686sec'] = [(k, d) for k, v in sec.items() if k[0] for (d, _) in v
                     if d in {pd for (pd, _) in sec.get((k[0][:-1], k[0][-1]), set())}]
    res['secgroups'] = len(sec)
    return res
for p in sys.argv[1:]:
    r = run(p)
    print(f"== {p}: msgs={r['msgs']} maxrun={r['maxrun']} 685={len(r['685'])} 665SAMEKEY={len(r['665SAMEKEY'])} 665MULTI={len(r['665MULTI'])} MULTIPATH_ANY={len(r['MULTIPATH_ANY'])} 686any={len(r['686any'])} section_keys={r['secgroups']} 665S={len(r['665S'])} 686sec={len(r['686sec'])}")
    axes = defaultdict(int)
    for h in r['685']: axes[h[3]] += 1
    if axes: print('   685 by axis:', dict(axes))
    for k in ('685', '665SAMEKEY', '665MULTI', 'MULTIPATH_ANY', '686any', '665S', '686sec'):
        for h in r[k][:4]: print('   ', k, h)
```

`MULTIPATH_ANY` is every count tag a message reaches at two or more distinct parent paths, whatever their
definitions. The Orchestra script also walks components 1024 and 1025 as the loader's section walk does, and
reports a section key with two definitions (`665S`) and a nested section record whose delimiter equals its
parent section record's (`686sec`). In the XML script `665S` is the same section walk over `<header>` and
`<trailer>`; the XML section groups' nested-delimiter pairs are already in `686any`, because every XML message
expands both sections.

### A.2 Seeds (each axis's known positive)

- `seed_div.xml` (parent `research/reviews/scripts_100_gate_a/`): 665SAMEKEY (body/trailer `NoT`), 665MULTI and
  MULTIPATH_ANY (header `NoB` under `NoA` and `NoZ`), 685 group axis — each non-zero.
- 685 rule axis: a message with `Acct` optional at top level and required in a group, padded with 40 fields — non-zero.
- 665S: `NoT` in `<header>` with `{T610}` and in `<trailer>` with `{T620}` — non-zero (665SAMEKEY too).
- 686any: message `A` `P{P1, N{X1}}`, message `B` `Q{X1, N{X1}}` — 686any non-zero, 686firstseen zero (the
  #686 shape exactly).
- 686firstseen: message `A` `P{X1, N{X1}}` — both non-zero.
- Orchestra: a repository with a top-level optional `fieldRef 1` and the same id required in a group, padded,
  and numInGroup 603 under 605 and 607 with a member equal to 607's delimiter (685, MULTIPATH_ANY, 686any); one
  with numInGroup 603 defined by two groups (`{610}`, `{620}`) at the root and under 605 (665SAMEKEY, 665MULTI);
  and one whose components 1024 and 1025 each `groupRef` numInGroup 603 with different first members, with a
  nested section group 607 under 605 sharing 605's delimiter, and no message referencing either component
  (665S, 686sec) — each non-zero.

### A.3 Results on the shipped dictionaries

`python3 -I w2_census.py <seeds> dictionaries/FIX4*.xml dictionaries/FIX5*.xml dictionaries/FIXT11.xml` and
`python3 -I w2_orch_census.py <seeds> dictionaries/orchestra/OrchestraFIXLatest.xml`, run 2026-12-01 with every
seed first (each reported non-zero on its axis in the same run):

| Dictionary | 685 | 665SAMEKEY | 665MULTI | MULTIPATH_ANY | 665S | 686any | 686firstseen / 686sec |
|---|---|---|---|---|---|---|---|
| FIX40, FIX41, FIX42, FIX43, FIX44 | 0 | 0 | 0 | 0 | 0 | 0 | 686firstseen 0 |
| FIX50 | **non-zero, `comp` axis only** (`LegOptionRatio`, `LegPrice` in `NoLegs`: `InstrumentLeg` vs `LegOrdGrp`) | 0 | 0 | 0 | 0 | 0 | 686firstseen 0 |
| FIX50SP1, FIX50SP2, FIXT11 | 0 | 0 | 0 | 0 | 0 | 0 | 686firstseen 0 |
| OrchestraFIXLatest | 0 | 0 | 0 | 0 | 0 (its section walk reaches section keys: `section_keys` in the output is non-zero) | 0 | 686sec 0 |

The per-file longest run (`maxrun` in the output) is above every standard library's insertion-sort cutoff on every
shipped dictionary; re-read it from the output rather than from this note. Re-run before believing any zero
above, and check every seed's non-zero first.
