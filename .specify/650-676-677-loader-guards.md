# fixpp#650, #676, #677, #763 — load-time guards for the base dictionary: cycle, expansion budget, expansion depth, 32-bit widths, ancestor-delimiter members (lane W3, PR 1)

> **Status: v1.2. Gate A approved 2026-12-31 on v1.0 (three rounds; the last finding closed by a direct edit the owner approved, no round 4).
> v1.2 replaces §4's inferred figures with the measured ones and its two named fixes with two smaller ones (W3-R12); no decision, limit, order, exception type or text changes.** v1.1 applies the issue-mode `/analyze` report (W3-R5, text E6 corrected by W3-R8): names, texts, cells and records only, and one public static factory that D-7
> already implied. No decision, limit, order or exception type changes, so no new Gate A round was run. Issue-mode design note, branch
> `dict-650-676-677-loader-guards`, cut from `origin/main` at `7ad9389b`. Code is cited by name, as the line-citation gate (#310) requires;
> every claim was read at that commit.
> *Read* = read in source. *Ran* = executed, with the evidence named. *Inferred* = my conclusion, not executed.
> No build, test or benchmark was run for v1.0 and v1.1. v1.2's figures are from the early M rows (parent `decisions/speckit/650-676-677-loader-guards-evidence.md`, "M rows, early").
>
> Owner rulings applied: 2026-11-02 on #650 (parent `research/reviews/ruling_B86_base_loader_guards.md`), 2026-12-31 on #763 (yes, refuse at load),
> and the orchestrator's W3-R2 to W3-R12 (parent `decisions/speckit/pr-w3-dictionary-guards-owner-rulings.md`).

## 1. Scope and the settled ruling

| Issue | Defect at 7ad9389b | Closed by |
|---|---|---|
| #650 | a plain base load has no cycle, budget or depth guard | D-1 to D-5 |
| #676 | a name pool past 2^32 bytes gives wrong names, silently | D-6 |
| #677 | an XML base of 2^32 components gives wrong ids, silently | D-6 (argument in §2.6) |
| #763 shape 2 | a nested member equal to an ancestor's delimiter splits instances | D-7 (§3) |
| #751, #763 shape 1 | recorded as limitations, no code | §6 |

**The claim is limited to runtime loading.** Filed and out of scope:

- #782: an Orchestra code set is copied for every field that uses it, in the loader and in `as_table_view`.
- #783: the pre-walk and the build may order duplicate MsgTypes differently. `load` is unaffected (D-3 arms at the cap).
- #784: two codegen collectors descend into a group whose name does not resolve.

**Settled, not reopened:** refuse a component cycle; an absolute budget of 2^22 steps; a depth cap of 256 frames; the refusal order
cycle, budget, depth; the format's own parse error on the base path; fixed constants, no knob; no separate byte, element-depth or entry
caps; no DOCTYPE refusal; the overlay path gains the same base check; #763 shape 2 is refused at load.

**Corrections to the ruling's supporting text** (they change the design, not the ruling):

1. **`expand_field_list` is not the only recursion.** Feature 100 added a second one: the `walk` lambda of
   `collect_section_groups` in both loaders. `detail::SectionWalk::enter_definition` ends its cycles but bounds no depth, and the walk never touches `steps_`. → D-4 (XML), D-3 (Orchestra).
2. **098's pre-walk skips the header and trailer when there is no message.** It visits them inside the message loop only
   (`xml_overlay_merge::impl::walk`). An empty `<messages/>` loads (`collect_messages` refuses only a missing element; W2's `*_no_message` cells rely on
   it), and the section walk then expands a header no guard has seen, on `load` and on the overlay path. → D-5.
3. **"At most 16 bytes per step" is no longer the memory bound** (§4), and the change is BREAKING although no C code changes (§7).

The constants re-derive unchanged (ran: Python model over the ten vendored files): largest step total 496,099, deepest chain 18,
098's own longest chain 155 frames (from the body of `chain_overlay` in `overlay_refusal_test.cpp`).

## 2. Decisions

| Id | Decision |
|---|---|
| D-1 | One base check per format (`check_xml_base_graph`, `check_orchestra_base_graph`), sharing 098's walk; `load` calls it between `parse_document` and `finalize`; the overlay `guard` applies the same refusals to the base walk it already runs |
| D-2 | The walk memoizes a depth beside the step count |
| D-3 | The build's counters are always armed, and throw the exception type of the path that armed them |
| D-4 | The XML section walk carries its own depth counter |
| D-5 | Header plus trailer get their own step and depth figures, for the base and for the merged view |
| D-6 | One 32-bit width test for the name pool and the code count, before the pool is reserved |
| D-7 | In a message, the header or the trailer, a nested group that holds an enclosing group's delimiter as any direct member is refused; each kept section record holds its canonical form, built once |

### 2.1 D-1: where the check runs

- **Factoring.** `walk(bool merged)` becomes a function of the base root and an optional overlay view; without one it reads only `base_root` already (read).
  `graph_walk` and `visit_definition` stay shared. New in `overlay_merge.hpp`: one base check per format, which
  returns its figures, so tests can read them, and throws the format's parse error.
  Names, all in `fixpp::dict::detail::overlay` (`overlay_merge.hpp`), the constants beside 098's caps:

  - `kBaseExpansionBudget` (`std::uint64_t`, 2^22) and `kMaxExpansionDepth` (`std::uint32_t`, 256);
  - `struct graph_figures { std::uint64_t total; std::uint64_t sections; std::uint32_t depth; };`, where `depth` includes the sections;
  - `graph_figures check_xml_base_graph(pugi::xml_document const&)` and `graph_figures check_orchestra_base_graph(pugi::xml_document const&)`;
  - `struct build_limits { std::uint64_t steps = kBaseExpansionBudget; std::uint32_t depth = kMaxExpansionDepth; bool overlay = false; };`.

  The defaults are `load`'s values, so `LoaderState{mr}` and `OrchestraLoaderState{mr}` (the root checks and `pair_relation_of`) need no change.
  `build_handle_from_doc` takes a `build_limits` where it took the optional. It runs the base check between `parse_document` and `finalize` only when
  `limits.overlay` is false. The overlay path sets `steps` and `overlay` and keeps the default depth.
- **On `load`:** after `parse_document`, before `finalize`. Every refusal `parse_document` makes today keeps its precedence, and
  nothing is expanded before the check.
- **On the overlay path:** inside `guard`'s step 6, on the two walks it already runs, merged and base. *Sections* is D-5's figure. Order:

| Test | Throws | C code (`_with_overlay`) |
|---|---|---|
| 1. cycle in the merged graph (as today) | format's parse error | 200 |
| 2. `max(base.total, base.sections)` over the absolute budget (new) | format's parse error | 200 |
| 3. `merged.total - base.total` (as today) or `merged.sections - base.sections` (new) over `kExpansionBudget` | `overlay_limit_error` | 201 |
| 4. base depth, sections included, over the cap (new) | format's parse error | 200 |
| 5. merged depth, sections included, over the cap (new) | `overlay_limit_error` | 201 |

- `load` applies tests 1, 2 and 4. The order is the ruled one, and a base at fault is always reported before the overlay within each limit.
- `refusal_origin` gains `depth`, for test 5. Test 3 keeps `budget`. Subtractions saturate, as today.
  Tests 1, 2 and 4 leave the origin `none`, as the cycle does today; R13, R14, R23, R24 and O4 assert it.
- **`group_tag` is remembered per group definition.** The Orchestra walk rescans a group's children for every reference to it (`first_child_named`
  never stops early), which is quadratic in the file, and D-1 brings that walk to every plain load. No cell pins it: a time assertion would be flaky. Review checks it.
- **Rejected: run the base check before the overlay's own checks**, beside `check_root_and_version`. It would change which error a
  bad overlay on a bad base reports, and it needs a second base walk.
- **Rejected: call it inside `finalize` on both paths.** The overlay path has already checked the merged graph, and the spliced
  document would blame the base for the overlay's depth.
- **Rejected: counters only, no pre-walk.** A cycle would read as "budget" or "depth" depending on its shape (ruling, option B).

### 2.2 D-2: depth

`visit_definition`'s frame gains `depth`, starting at 1; a finished or already memoized child contributes its depth + 1; a back
edge stays a leaf. The value is the number of `expand_field_list` frames for that root. A reference the walk cannot resolve is a
leaf, and the build throws on that same reference before recursing (read: the "not defined in" and "no matching" throws of
both `expand_field_list`s).

**Rejected: an element-depth cap.** It does not bound a component chain. **Rejected: an iterative `expand_field_list`.** It rewrites
the most delicate function in both loaders for a bound no real dictionary approaches.

### 2.3 D-3: the counters as backstop

- `std::optional<std::uint64_t> step_limit` becomes a small `build_limits { steps, depth, overlay }`, always present. `load` passes the
  two constants. The overlay path passes 098's arm value and the depth constant.
- `expand_field_list` also counts its own frames, and refuses past the depth limit at entry.
- **Type.** Today the counter throws `overlay_limit_error` on either path ("internal model drift", top of both `expand_field_list` loops). That
  type does not derive from `orchestra_parse_error` (`include/fixpp/dict/error.hpp`), and `fuzz_orchestra_loader` rethrows it as a crash.
  So: the format's parse error when `overlay` is false, `overlay_limit_error` when it is true.
- On `load` the step counter is armed at the cap, not at the prediction. A wrong prediction then cannot refuse a base the
  ruling admits.

### 2.4 D-4: the XML section walk, bounded in its own right

- The `walk` lambda of the XML `collect_section_groups` counts its levels and refuses past the same constant, with the same type rule as D-3.
- A level means the same thing in both recursions: one per definition entered, the root included. So a header within the cap for
  `expand_field_list` is within it here (inferred: `SectionWalk` only ever skips definitions, never adds one).
- **Why it is not redundant.** With no message this is the only recursion that enters the header. If the pre-walk or D-5 drifts,
  nothing else stops it.
- **Orchestra needs none.** `finalize` expands components 1024 and 1025 standalone, under D-3's depth counter, before the section walk starts from the same two
  definitions. A counter there could never fire.
- **Rejected: a depth test inside `SectionWalk`.** That class is format-neutral and returns clashes instead of throwing, so it would need a
  fourth clash kind for a condition that is not a clash.
- **On the overlay path it is a drift guard only.** Tests 4 and 5 refuse first, with the right type. A counter that fired there would report
  `refusal_origin::counter`, which `fuzz_dict_overlay` treats as a defect.
- It gets no step counter. It walks each definition once per path and replays the rest, so it **emits** at most one expansion of header plus trailer, which
  D-5 bounds on both paths. Its time follows that bound only if a record is not processed again for every repeat; §3 sees to that.

### 2.5 D-5: header and trailer, measured for both views

- XML `walk` always computes a second pair of figures in a **separate** `graph_walk`: `sections` = header steps + trailer steps, and the deeper of the two
  depths. `guard` calls `walk` for both views, so both are available there; the base checks use the base's.
- **`total`, `arm_limit` and "counter equals prediction" do not change.** The separate walk leaves `visit_order`, `children` and `first_seen_groups`
  alone. Adding the header to those would refuse overlays accepted today, or charge steps the build never takes.
- **The gap this closes (read; found by Gate A).** Without the merged figure, an overlay on a message-free base can append header groups that each
  reference one large base component. `merged.total - base.total` is 0, and the section walk expands the component once per group, with no limit.

**Why the section walk is then bounded.** Its definition visits and its emissions are at most `merged.sections`.

| Case | Bound on `merged.sections` |
|---|---|
| no message in either view | tests 2 and 3 on `sections`: 2^22 + 2^20 |
| the overlay adds the first message | the same, on `sections`. `total` now also charges the merged header, as today, so an overlay on a base header of more than 2^20 steps is normally refused there. It is not always: the header can displace a larger first-seen group and lower that group's standalone charge. The bound on `sections` does not depend on this |
| messages in both views | it is also inside `merged.total`, which the same tests bound by the same sum |
| Orchestra | needs nothing, `sections` stays 0: components 1024 and 1025 are walked and expanded standalone, so both are always inside `total` and its depth |

- A cycle needs no section test. It can only close through a component, and every component is walked in the main walk.
- **Rejected: a step counter in the section walk.** It does not see replayed emissions, reports whichever limit it meets first, and on the overlay path blames the
  overlay for the base.
- **Rejected: refuse an empty `<messages/>`.** Committed cells pin that it loads.

### 2.6 D-6: 32-bit widths

**The test.** One `constexpr` helper, `detail::fits_u32(std::size_t)` in `dictionary_internal.hpp`: does a `size_t` fit 32 bits. In `finalize`, before `name_pool_.reserve`, both loaders
apply it to `pool_estimate` and throw the format's parse error on either path. The sum itself cannot overflow 64 bits: it is at most 65,535 times the text
already in memory.

*(Updated 2027-01-01, Gate B round 1: the pool test and its throw are one function, `overlay::check_pool_width`, which both loaders call, so its refusal is tested in both formats without a 4 GiB document.)*

The estimate sums exactly the strings interned later: MsgTypes, message names, component names, field names, code values and code
descriptions (read, both loaders: the estimate loops of `finalize` against every `intern_name_in_pool(` call). An `assert` at the end of `finalize`,
that the pool's size equals the estimate, keeps that true on every debug load. Refusing on the estimate avoids reserving more than 4 GiB first.

**Why this closes #677: XML (settled by reading).**

- `components_` has one writer, `collect_components`. It refuses an empty name and a repeated one.
- Every component's name is in the estimate and is interned once, in `finalize`'s "Emit components" loop. `h.components_` has one writer, that same loop.
- So the component count is at most the pool's size in bytes. A pool that fits 32 bits means at most 2^32 − 1 components: the largest
  zero-based id is 2^32 − 2 and the largest one-based id is 2^32 − 1. Neither wraps.
- `next_id` may already have wrapped inside `collect_components`, but the test runs before any index is used to expand, and no
  `Dictionary` is returned.
- An overlay adds components by splicing elements, and the spliced document goes through the same `collect_components`.

**Orchestra: the pool argument does not hold, and is not needed.** A component name may be empty (`collect_components` does not test it), so names
do not bound the count. Ids do: each is parsed to 0..2147483647 (`kOrchRefIdMax`, `try_parse_orch_ref_id`) and
`collect_components`, the one writer, refuses a repeat. At most 2^31 components exist, so index + 1 fits.

**The class, enumerated: one more member, in Orchestra only.** `EnumRun::start` narrows the running code count (`OrchestraLoaderState::finalize`).

- A code set is expanded once **per field that uses it** (the `pending_enum_runs` loop), and a code with an empty value and an empty name is accepted
  (`collect_codesets`). Such codes add no bytes to the pool, so 65,535 fields sharing one large code set can pass 2^32 codes from a file of a few MB.
- *Decision:* the loop that builds `pool_estimate` also adds up the code count, and the same test refuses it. Each code set's bytes and codes are summed
  **once** and then added per field, or the estimate itself would run billions of iterations.
- XML cannot reach it (inferred): values are distinct per field (`seen_codes` in `parse_global_fields`), so 2^32 codes over 65,535 fields need more than
  2^32 bytes of text.
- This is a width test, not an entry cap. Below 2^32 the same fan-out can still use tens of GB: #782.

**Rejected: widen the offsets to 64 bits.** `ComponentRef` is pinned at 20 bytes (`ref_shape_test.cpp`), and no real dictionary benefits.

### 2.7 Texts

Each follows the format's own prefix ("dict::xml_parse_error: " or "dict::orchestra_parse_error: "), or "dict::overlay_limit_error: " where the overlay is at
fault:

| Refusal | Text after the prefix |
|---|---|
| test 1 | unchanged: "component reference cycle: " and the path |
| test 2 | "the base dictionary expands to N steps, more than the base expansion budget of B" |
| test 3, either figure | unchanged: "the overlay adds more expansion steps than the expansion budget of B" |
| test 4 | "the base dictionary expands D levels deep, more than the expansion depth cap of C" |
| test 5 | "the overlay makes the expansion D levels deep, more than the expansion depth cap of C" |
| step counter, overlay | unchanged (098 R-5 quotes it) |
| step counter, `load` | "expansion step count passed its limit of B during the build (internal model drift)" |
| depth counter, both paths | "expansion depth passed its cap of C during the build (internal model drift)" |
| D-4 | "section walk depth passed its cap of C during the build (internal model drift)" |
| D-6, pool | "the dictionary's names and code texts need N bytes, more than a 32-bit offset can address" |
| D-6, codes | "the code sets expand to N codes over the fields that use them, more than a 32-bit index can address" |

A pre-walk cell matches "the base dictionary expands"; a counter cell matches "internal model drift".

## 3. D-7, fixpp#763 shape 2: refuse at load (owner, 2026-12-31: yes)

- **Defect (read).** `group_slices_status` starts an instance at every occurrence of the group's delimiter in its extent, nested or not
  (its `is_boundary`). W2's check compares a nested group's *delimiter* with its ancestors' (`flush_group_ctx_delims`, `SectionGroupSink::flush`).
  A nested **ordinary member** equal to an ancestor's delimiter loads and splits wrongly.
- **Decision.** Widen both checks from "delimiter" to "any direct member". A group's delimiter is one of its members, so one test covers both.
  - Message side: `close_group` tests the closing occurrence's direct members against `DelimCapture::pending` and keeps what it finds with the capture (§4, fix 2).
    Each occurrence's members are scanned once per open ancestor.
  - Section side: each kept record of `SectionGroupSink` also holds its canonical form (`make_canonical_group_def`), built once when the record is kept. `record`
    compares a repeat against that form, and `chains_` stores the index of the kept record instead of a delimiter. `flush` looks each ancestor's delimiter up in
    the canonical members by binary search. *(Updated 2027-01-01, Gate B round 2: `flush` no longer looks ancestors up. It keeps the enclosing records of the current chain on a stack, since `chains_` is ordered and an enclosing chain is a prefix.)* The members written to the dictionary are still the record's own, in emission order. The form lives only as
    long as the sink, at 4 bytes per kept emission at most (two 16-bit lists), which is small against §4's section rows.
    `record` looks the key up first, then writes `chains_` with the index found or created.
- **Why the form is kept (read).** Today `record` copies and sorts the first record's whole member vector again for every repeat at its key. Inside the budget,
  one group of 10^6 emissions and 100,000 small repeats costs about 10^11 element copies plus the sorting (inferred). Scanning the raw members for every chain
  would add a second product of the same size, because chains that differ only past `kMaxGroupContextDepth` share one record.
- **What is reported.** Within one flush (one message, or the sections) the clash comparisons give the same answers in the same order, so the first
  definition or clamp clash there is unchanged, and it is still tested before any ancestor. Messages are flushed one after another and the sections
  last, so a new refusal in an earlier message can be reported instead of a clash that a later flush reports today.
  Both sides test ancestors **outermost first**, as today, and report the first whose delimiter is a member. A dictionary refused today for a delimiter
  can name another pair only if it also holds the new shape, earlier in that order.
- **Error.** `group_delimiter_collision_error`. `make` and its text stay as they are, for a member that is the nested group's own delimiter. A new static
  factory `make_member(no_tag, member, ancestor_no_tag)` covers any other member, with the text: "fixpp::dict::group_delimiter_collision_error: nested group N
  holds M, the delimiter of its enclosing group A, as a member; a nested group must not hold an enclosing group's delimiter". `group_ctx_clash` gains `bool
  ordinary_member = false`, set by both checks; `throw_group_ctx_clash` picks the factory from it. The class comment in `error.hpp` is widened.
- **Not refused:** an outer group whose own delimiter is a nested group's count tag (the nested group does not hold its own count tag as a member); and a scalar
  shared by parent and child that is neither's delimiter. Zero vendored files have the refused shape (ran; the model reports a seeded one in each format).
- **It narrows 072's FR-004**, which kept shared scalars unenforced: only a scalar that is an enclosing delimiter is now refused.
  It departs from QuickFIX, which loads the shape.
- **Two committed green tests load the refused shape and are re-targeted** (read), by removing `SharedDelim` from the inner group:
  - `Delimiter072Guard.ConformingDialectLoads` (`kConformingXml`; its old text becomes C1's refusal input, and the file's header comment changes);
  - `NestedGroupDelimiterCensus.NoNestedGroupDelimiterEqualsParentDelimiter` (the `kNamesOnly` twin of its positive control).
  - `Delimiter072Guard.SharedScalarWithDisjointDelimitersLoads` stays green unchanged, as the near-miss control.
- **Rejected: a nesting-aware splitter** (083: it breaks groups whose delimiter is a nested count tag, and the shape has no unique parse); **failing the read when
  slices exceed the declared count** (hot-path work, and it changes answers for non-conforming frames under shipped dictionaries).

## 4. Memory and time at the budget

*Measured* (ran, Release, QuickFIX XML, 2^22 steps, depth 256, before the two fixes below; the evidence file has every row and the method). The bytes per item
are read from the structures. An admitted overlay can add a quarter more steps. Orchestra was not measured.

| Structure | Lifetime, allocator | Bytes | Measured in the shape built to reach it |
|---|---|---|---|
| `FieldRef` runs | the handle, the caller's `memory_resource` | 16 per step | 0.12 GiB peak for the whole load |
| `CapturedDelim` | one message, heap | 80 per group occurrence when measured, 88 since fix 2 below (two 16-bit tags and padding), plus a copied `full_path` of up to 254 tags | 2.36 to 2.46 GiB peak |
| `SectionWalk` projection **values** | section walk, heap | 4 per emission, once per enclosing component **and per path** | **4.19 GB** of a 4.32 GB heap (4.04 GiB peak): 252 header groups that each reach one chain of 254 components. The earlier estimate, 1.6 GB, was low |
| `SectionWalk` **keys**: `visited_` and `projections_` | section walk, heap | two copies of the path per (definition, path), with the tree nodes | **4.24 GB** of path copies in a 4.89 GB heap (4.82 to 4.87 GiB peak): a header chain about 250 deep, then sibling groups that each reach many empty components |

- The largest peak is **4.9 GiB**, for an input built to reach it. The two largest bundled dictionaries load in about 0.1 s and under 0.06 GiB; their chains are at most 18 frames.
- Everything but the handle is ordinary heap, so a bounded `mr` does not limit it.
- **Time.** `flush_group_ctx_delims` looks up every ancestor of every occurrence by binary search, about 10^9 searches at both caps: 68 s and 111 s, of which that lookup is
  89 % and 94 % (sampled). The many-paths header takes 46 to 68 s, about half of it insertions into the two maps.

**Does a cap follow? No.** The ruling asks for a load that is bounded and diagnosed, not fast, and the host chose the input. The constants stay as ruled.

**Triggers for investigation, not limits.** A Release load at the budget over 60 s or 4 GiB is looked into. Five of the seven shapes passed one. v1.1 named two fixes, a link to the enclosing
occurrence instead of a copied `full_path`, and interned section paths. **Neither is built** (W3-R12): the second leaves the projection values, and both are larger than needed. Built instead:

1. **`projections_` is keyed by the definition alone.** A component's projection is its emissions at one level, each with its bit relative to the component's own interior. The enclosing
   path enters it only through `on_walk`, that is through a cycle, and every cycle is refused before `finalize`. The nested groups a component holds are still recorded per path, because
   `visited_` keeps its (definition, path) key. The projection a component has at a section's own level (`level` null) is empty and is **not stored**: that level never replays, and an
   empty entry would answer for the same component inside a group. The stored values are then at most what each component expands to on its own, which `total` counts: 4 bytes per step.
2. **The ancestor test runs when the group closes,** in `close_group`, against `DelimCapture::pending`. That vector is parallel to `path` and holds the delimiter of every open enclosing occurrence. It
   is never 0 there: an ancestor emitted at least the nested group's own count tag before the descent, and no field has tag 0. The outermost ancestor whose delimiter is a direct
   member is kept with the capture (its count tag and that delimiter, or none). `flush_group_ctx_delims` reports it where the lookup reported: after the clamp and definition scan, first
   capture in sorted order. Past that scan, captures at one key share one chain and one definition, so the enclosing occurrence and the capture the lookup found hold the same delimiter. The same
   inputs are refused with the same type and text. `full_path` stays, for the clamp test. The section sink's check (§3) is unchanged by this fix; Gate B round 2 changed how it finds the ancestors.

Whatever time or memory remains for an input built to the limits is accepted if it is under or near the triggers (W3-R12).

*(Updated 2027-01-01, Gate B round 2.)* The shapes above left one out: a header nested 250 deep whose innermost group holds 1,447 groups that each reach 1,446 more. The many-paths
shape's siblings reach empty components, which make no chains. Measured under §4's method, the other lane running: 1,553 s and 3.33 GiB, the time in the sink's ancestor lookup; **49 s** and 3.33 GiB
once `flush` keeps the enclosing records on a stack (§3). One kind stays unmeasured: the limits count steps, and what one step costs grows with the length of the names and the number of
attributes, which nothing limits, by decision. The 3.33 GiB are copies of the paths, in `visited_` and `chains_`. With a required field in the small groups `group_refs_` keeps a third
copy: about 4.5 GiB, derived, not measured.

## 5. Test plan

**Rules.** RED cells are committed before the fix. Crash cells run in a child process and pass only on "refused with
this type and text"; exit 139 is evidence, not the oracle. Every refusal cell asserts the **exact dynamic type** (`typeid`, as 098's rows do: `overlay_limit_error`
derives from `xml_parse_error`) and a fragment naming the cause. Both formats unless noted.

**Never run a binary that holds these cells unfiltered at a commit before its fix.** The base arms of R4, R13, O2 and O4 exhaust memory. Run each alone, on
`linux-clang-debug` (a sanitizer build cannot run under `ulimit -v`): `( ulimit -v 4194304; build/linux-clang-debug/bin/<binary> --gtest_filter=<one cell> )`.
Record the exit code and the last line. The same rule holds for a mutant that disarms the step counter: run R6 only, never R4.
O1's base arm runs under the same limit (W3-R8): its excessive-budget part may expand before the cycle is reached.

Each cell has one class. **RED** (fails on the parent of the commit that carries its fix): R1 to R4, R6, R8, R9 at 257, R10, R11, R13 to R17, R18b, R20, R21,
R23, R24, O1, O2, O4, C1. **Control or pin** (passes on both sides, and names the mutant it kills): R5's build, R7, R9 at 256, R12, R22, O3, C2. **New API**
(does not compile on the base; not a RED reading): R5's figures, R19, the recipe row, the `depth` origin. **Not run on the base:** R18.
S1 and S2 are RED cells; K1 and K2 are controls (W3-R8). R25 was added by Gate B round 1, after its fix: its RED reading is its mutant's. So was C1's cell with a clean sibling, by round 3.

New-API assertions land in the fix commit, never in the RED commit: one of them stops the whole binary from compiling. The `depth` enumerator lands earlier,
with the factoring, where nothing sets it.

The "Before" column is the reading at `7ad9389b`. Once D-3 and D-4 are in, R14, R15, R21 and R24 no longer load: a counter refuses them as
`overlay_limit_error`, origin `counter`. Before the overlay guard's own fix they are RED by type, text or origin, and the evidence records which.

| Id | Input | Before | After |
|---|---|---|---|
| R1 | component references itself; reached from a message | exit 139 (ran, `/mnt/wsl/fixppbuild/evidence/w2/P12b.md`, §4 F-1 (local evidence, not tracked)) | parse error naming the cycle |
| R2 | two-component cycle no message reaches | crash | same |
| R3 | Orchestra group → itself; group → component → group. The group is reachable from a message and has a declared `numInGroup` | exit 139 for the first (ran) | same |
| R4 | doubling chain of about 40 links ending in a **declared field** | memory exhaustion; run the base arm under a memory limit | parse error naming the budget |
| R5 | control: a base whose total equals the budget, read from the base check's figures; one flat dictionary is really built, in a non-sanitizer lane | loads | accepted |
| R6 | a base one step over the budget | loads | parse error naming the budget |
| R7 | inline or referenced group nest at depth 256, **distinct** count tags | loads | loads |
| R8 | the same at 257 | loads | parse error naming the depth |
| R9 | component chain at 256 / 257 | loads / loads | loads / refused |
| R10 | XML, `<messages/>`, header nest tens of thousands of levels deep, **reusing** a few declared count tags | crash in the section walk (inferred) | parse error naming the depth |
| R11 | XML, `<messages/>`; components E0 (empty) and E1 to E20, each holding two references to the one before; the header references E20 twice and the trailer once. The components' own expansion is under the budget, header plus trailer is over it | loads | parse error naming the budget |
| R12 | message-free XML base whose header holds group G {X}; the overlay adds to G a component that emits X | loads (inferred) | loads (D-5 leaves the conflict records alone) |
| R13 | overlay: small overlay on R4's base | memory exhaustion | base's parse error; C 200 |
| R14 | overlay: small overlay on R8's base | loads | base's parse error; C 200 |
| R15 | base chain of exactly 256 frames; overlay adds one component that references its head. Control: 255 → 256 | loads / loads | `overlay_limit_error`, origin depth, C 201 / loads |
| R16 | `fixpp_dict_load_from_xml` on R1, R6, R8, each paired with its C++ cell because the code is 10 for any throw | crash / 0 / 0 | 10 |
| R17 | TOML `[dictionary] path` to R6 | loads | its existing diagnostic |
| R18 | Orchestra: 65,535 fields sharing one set of 65,538 empty codes, the smallest shared set that passes 32 bits | **not run**: needs well over 100 GB | parse error naming the code count |
| R18b | Orchestra: 65,535 fields sharing one code set with a single code whose value is 65,538 bytes; loaded through a small bounded `memory_resource` with a null upstream | `xml_oom_error`, at the pool's `reserve` | `orchestra_parse_error` naming the name pool |
| R19 | the width helper at the limit and one past it | new API | fits / does not |
| R20 | message-free XML base with a component B of about 600,000 steps; the overlay appends two header groups that each reference B | loads (inferred) | `overlay_limit_error`, origin budget, C 201 |
| R21 | message-free XML base with a component chain of exactly 256 frames; the overlay references its head from `<header>` | loads | `overlay_limit_error`, origin depth, C 201 |
| R22 | message-free XML base with a header over 2^20 steps and no group; the overlay adds the first message | refused, budget (inferred) | unchanged |
| R23 | overlay that adds one unrelated field, on R11's base | loads | `xml_parse_error` naming the budget; C 200 |
| R24 | overlay that adds one unrelated field, on a message-free XML base whose **own** header references the head of a component chain of exactly 256 frames | loads | `xml_parse_error` naming the depth; C 200 |
| R25 | XML base whose message holds a large first-seen group; the overlay adds to the header more than its budget, with a smaller definition of that group, so the whole expansion grows by less than the budget | loads (ran, its mutant) | `overlay_limit_error`, origin budget, C 201 |
| O1 | a cycle, with excessive budget and depth elsewhere | crash | reads "cycle" |
| O2 | excessive budget and depth together, in a message and in a message-free header | exhaustion or crash | reads "budget" |
| O3 | base over the depth cap, overlay over its own budget | overlay budget | overlay budget (test 3 before 4) |
| O4 | R4's base, with an overlay over its own budget | overlay budget | base's parse error; C 200 (test 2 before 3) |
| C1 (§3) | NoA {D, NoB {X, D}} in a message (the old `kConformingXml`); the same in the header, **isolated from the message check**: a message-free document in XML, component 1024 referenced by no message in Orchestra; a grandparent-only variant of each | loads. The old `kConformingXml` is the refusal input. The mis-split is recorded once, before the fix, on NoA(600) {D(601), NoB(602) {X(603), D}}: the frame `600=1\|601=a\|602=1\|603=x\|601=b` reads two slices. That reading is evidence, not a committed cell: after the fix the dictionary does not load. | `group_delimiter_collision_error` naming the member |
| C2 (§3) | outer delimiter is a nested count tag; siblings sharing a member | loads | loads |
| C1 (§3) | `D763SectionCollisionAfterACleanSiblingNoMessageXml`: the XML header has no message and a nested group holds the shared parent's delimiter after a clean sibling branch | loads | `group_delimiter_collision_error` naming the member |
| C2 (§3) | `D763SectionMembersOfAFinishedBranchLoadNoMessageXml`: the XML header has no message and a nested group holds both delimiters of the finished sibling branch | loads | loads |
| S1 | `fixpp_dict_load_from_xml` and `fixpp_dict_load_from_xml_with_overlay` (version-only overlay) on C1's message input, each paired with its C++ text | 0 / 0 | 10 / 200 |
| S2 | a base that loads; the overlay adds D to its nested group | 0 | C 200, `group_delimiter_collision_error` |
| K1 (control) | a base with a component cycle and no `<messages>` element | `parse_document`'s "missing <messages>" text (Orchestra: "missing <fixr:messages> block") | unchanged |
| K2 (control) | a base that carries a DOCTYPE and nests elements past `kMaxDepth` | loads | loads |

**Depths are `expand_field_list` frames, the root included** (§2.2). R7 is a message with 255 nested groups, R8 one with 256. R9's chain is referenced by no
message, and is run as two documents, one declaring the head first and one declaring it last, so that both the finished-child and the memoized-child paths carry
the depth. In R15, R21 and R24 nothing else in the base references the chain's head; in R15 the overlay's new component is referenced by nothing.

**R5 and R6.** Construction: component B with 2047 field references; one message with 2047 references to B and one field; no header or trailer. Its total is (2047 + 1) ×
(2047 + 1) = 2^22. R6 adds one more field to the message. In Orchestra, where components 1024 and 1025 add their own steps, take those off the message. Both cells
assert the figure first.
R6's own figure is not returned (the check throws), so R6 matches N in the text.

S2 must match the text: 098's own conflict check gives the same code.

**Files and targets:**

| Cells | File | Target |
|---|---|---|
| R1 to R11, R18, R18b, R19, O1, O2, K1, K2, the recipe row | `tests/dictionary/test_650_base_loader_guards.cpp` (new) | `dictionary_650_tests` (new, by `add_dictionary_feature_bucket`, label `650`) |
| R12 to R15, R20 to R25, O3, O4 | `tests/dictionary/overlay_refusal_test.cpp`, with their `kCells` entries | `dictionary_overlay_tests` |
| C1, C2 | `tests/dictionary/loader_disposition_test.cpp`, beside W2's delimiter cells | `dictionary_pure_tests` |
| R16, S1, S2 | `tests/capi/test_650_dict_load_capi.cpp` (new) | `capi_pure_tests` |
| R17 | `tests/config/test_load_negative_battery.cpp`: `invalid_or_contradictory_selector` at `dictionary.path` | `config_044_tests` |
| the stack-fit row | `tests/dictionary/test_650_stack_fit.cpp` (new) | `dictionary_650_stack_fit_test` (standalone) |

Every entry whose sources this PR edits gets the label `650`, appended at the end of its `CMakeLists.txt`.

A crash cell uses `EXPECT_EXIT` (precedent: `tests/dictionary/test_102_run_readers.cpp`). The child ends with `std::exit`, not `std::_Exit`, so that it writes
its coverage profile.

- **Why "distinct count tags" in R7 to R9:** W2 refuses a nest that reuses them, for another reason (the clamp and ancestor checks of `flush_group_ctx_delims`). R10 may
  reuse them, because the refusal or crash comes first; an undeclared tag would stop the walk.
- **#676 is witnessed in Orchestra (R18b), #677 is not.** The XML call of the same test has no cell: nothing in that format multiplies names, so it would need over
  4 GiB of them. R19, the `assert` and the §2.6 argument stand for it.
- **Recipe row.** `kBaseExpansionBudget` = `bit_ceil(2 × (largest vendored total + kExpansionBudget))`. `kMaxExpansionDepth` = `bit_ceil(deepest vendored chain + 1 + 2 ×
  (kMaxNewComponents − 1) + (kMaxDepth − 4))`. The row recomputes both from `check_xml_base_graph` and `check_orchestra_base_graph` over the ten vendored bases,
  and asserts equality. 098's table of limits and
  their cells gains the new refusals.

**Mutants** (source edits; no test seam is added):

| Mutant | Expected |
|---|---|
| pre-walk skipped on `load` | R1 and R8 read "expansion depth passed", R4 reads "expansion step count passed", all with "internal model drift": the counters still refuse, and each cell's own fragment goes RED |
| pre-walk skipped **and** the step counter disarmed | R6 loads: RED |
| pre-walk skipped **and** `expand_field_list`'s depth counter removed | R8 loads: RED |
| pre-walk skipped **and** the counter throws `overlay_limit_error` on `load` | R8 RED in both formats, by exact type |
| base section figures removed | R10 still refuses through D-4, with the counter's text; R11 loads: RED |
| the same **and** D-4's counter removed | R10 crashes: RED |
| merged section steps removed from test 3; section depth dropped by `walk_xml` for the merged view (test 5) | R20 and R25; R21 |
| header visited in the main walk, before the first-seen-group sum | `OverlayRefusalW3XmlWalk.HeaderExpansionLoadsAtThePrediction` (exists): counter ≠ prediction |
| header visited in the main walk, after that sum | R12 refused |
| code-count addition deleted | R18: not refused as `orchestra_parse_error`. Under `ulimit -v` it ends as `xml_oom_error` (inferred): RED by exact type |
| pool-size test deleted in the Orchestra `finalize` | R18b: `xml_oom_error`, RED by exact type |
| tests 2 and 4 swapped; 3 and 4 swapped; 2 and 3 swapped | O2; O3; O4 |
| D-7's check removed from `SectionGroupSink::flush` only | C1's isolated header cells load: RED |
| In `SectionGroupSink::flush`, replace `while (...) { open.pop_back(); }` with `if (...) { open.clear(); }` | `D763SectionCollisionAfterACleanSiblingNoMessageXml` loads: RED |
| In `SectionGroupSink::flush`, replace the stack's `while` with `if` | `D763SectionMembersOfAFinishedBranchLoadNoMessageXml` is refused: NoM holds 611, NoN's delimiter |
| In `SectionGroupSink::flush`, remove the stack's pop loop | `D763SectionMembersOfAFinishedBranchLoadNoMessageXml` and `W2SiblingDelimitersLoad*` go RED |
| tests 4 and 5 removed from the overlay `guard` | R15 and R21 are still refused by the counters, as `overlay_limit_error` with origin `counter`: the origin assertion goes RED |
| base section steps removed from the overlay's test 2 only | R23 loads: RED |
| section depth dropped by `walk_xml` for the base view (the overlay's test 4) | R24 reads `overlay_limit_error`, C 201: RED by exact type |
| `guard` returns an arm value one lower | every overlay cell that asserts a successful load, in both formats, is refused as `overlay_limit_error` with origin `counter`: RED |
| `visit_definition` adds no depth for an already memoized child | R9 at 257, head declared last: refused by the counter, so its fragment goes RED |
| D-7's check removed from the message side only (`close_group` keeps only what the group's own delimiter hits) | C1's message cells load: RED |
| each check tests the direct parent only | C1's grandparent-only variants load: RED |
| the base check moved before `parse_document` | K1 RED |
| test 1 moved after test 2 | O1 RED |
| `check_depth` called on the base | K2 RED |
| the base parsed with `kOverlayParseFlags`, and `check_no_doctype` called on it | K2 RED |

**Stack fit at 256 (must pass before the constant is final).** Two shapes, because the recursions are different: a component and group chain through a
message (`expand_field_list`), and the same nest in the header with no message (section walk, several native frames per level). Both shapes run in both
formats; in Orchestra the nest hangs from component 1024.

- **On MSVC the ordinary suite cannot witness this.** The top `CMakeLists.txt` (`/STACK:8388608`) links every test executable with an 8 MiB stack, and that also sets the
  default for `std::thread`. The row must create its own thread with an explicit 1 MiB reserve. The same row runs on Linux with an explicit 1 MiB thread.
- Lanes: Linux clang-debug and ASan (default stack for ASan), MSVC debug and release.
- A helper `tests/support/bounded_stack_thread.hpp` (new) runs a callable on a thread with an explicit stack: `pthread_attr_setstacksize` on POSIX,
  `_beginthreadex` with `STACK_SIZE_PARAM_IS_A_RESERVATION` on Windows. The input text and the arena live on the heap. The row is its own executable, so an
  overflow ends one ctest entry. **It asserts on plain builds only:** under ASan it uses the default stack, and under TSan, UBSan and coverage it skips with a
  message, because instrumented frames are not the shipped ones. Its known positive: the same row at a 64 KiB stack must crash (run by hand, recorded).
- **Condition:** both shapes complete on 1 MiB. **Fallback:** move the error-text construction out of line to shrink the frames. If they still do not fit, the depth
  cap goes back to the owner; it cannot drop below 098's own 155-frame chain.

**M rows (Release, needs the owner's window first).** Peak RSS and wall time for a load at the budget, in five shapes: flat, deep paths in one message, the
nested component chain in the header, the many-paths header of §4's last row, and one large header group followed by 100,000 small repeats of it. Stop any shape at
10 minutes and record that. Read against §4's triggers. Run early, on the owner's go (evidence, "M rows, early"), and again after §4's two fixes.
Driver: a scratch program outside the repository that writes one shape, loads it once and exits, run under `/usr/bin/time -v` with `timeout 600`. One shape per
process, so that peak RSS is that shape's own.

**Fuzz.** The owed clean 10-minute `fuzz_orchestra_loader` run (R-W2-38), plus `fuzz_dict_xml_loader` and `fuzz_dict_overlay` for the same time (the last checks
that the counter equals the prediction, which D-5 must preserve).
Copy W2's four inputs from `/mnt/wsl/fixppbuild/evidence/w2/fuzz/p12b/repro/`: `orch_crash.xml`, `orch_comp_self.xml` and `orch_msg_grp_self.xml` into
`tests/fuzz/corpus/orchestra_loader/`, and `xml_comp_self.xml` into `tests/fuzz/corpus/dict_xml_loader/`, each as `seed_650_<name>`. Commit the seeds with the
fix or after it, never before.
Add small forms of R4, R8, R10 as seeds. An input near the budget can pass libFuzzer's default memory limit without a defect. If that ends the run, read it
against §4 before changing the limit.

**Fixture census.** Run every test that loads a custom dictionary and replay both corpora. A fixture newly refused is re-targeted or becomes a refusal pin.
None is expected for §2 (098's 155-frame row is the deepest known). For §3 two are known; a scan of the literal dictionaries under `tests/` (ran, by the Gate A
triage) found no other, but it cannot see one assembled at run time.

## 6. Records to change

- **B&L, new row B-650-1 (BREAKING, behaviour only):** what is refused, on which path, with which type and code; how each constant is derived, not its value; the
  departure from QuickFIX (all three engines crash on a cycle, and accept a very large finite base). It also carries what stays true by ruling: a base has no separate byte, element-depth or entry cap.
- **L-098-3**: move to the closed file.
- **L-102-1**: move to the closed file. (a) by the budget: one step emits at most one entry in any run, the armed limit bounds the build's runs, and D-5 bounds
  the section runs on both paths; both are far below 2^32. (b) and (c) by D-6. Name the Orchestra code-count member D-6 also closes.
- **B-098-1**: the sentence "`load` … unchanged"; the depth refusal; the section budget; the base refusals on the overlay path.
- **#751:** in **B-667-1** replace "is the unconfirmed lead fixpp#751" with a new limitation **L-751-1**: *"When a group's first field is a Data field and the
  Length that counts it is the last field of the instance before, the root reads the value by its count, but a read of that one instance does not: it ends the value at the
  first SOH. Entry field reads and nested group reads are both affected. FIX requires a Data field to follow its Length directly, so no conforming group
  definition has this shape. Witness: `GroupGetters100.Row3_NestedSubBuildMalformed_TypeMismatch`."*
- **#763 shape 1:** in **L-063-4** replace "open issue fixpp#763" with: *"by decision (R-W2-3): the caller that builds a `table_view` by hand is responsible for
  its delimiters."*
- **#763 shape 2:** close **B-686-1**'s residual and only the W2 amendment of **L-062-3**. L-062-3's main text, first-occurrence reads of a shared scalar, stays open. New
  row **B-763-1** (BREAKING): the widened refusal, that it narrows 072's FR-004, and the departure from QuickFIX.
- **098's written promise:** FR-011 (`specs/098-dialect-overlay/spec.md`) and research R-5 ("unchanged by construction", "The base path is not hardened") get a dated "superseded by fixpp#650" note, not a rewrite.
- **Source comments:** both loader states' constructor comments ("never armed there"); `overlay_merge.cpp`'s note after `visit_definition` (102 D2); `overlay_merge.hpp`'s
  file header and `kOverlayParseFlags` comment; the comment on `canonical_group_def` ("No store holds this form"); the Throws lists of `load` and `load_with_overlay` in `xml_loader.hpp` and `orchestra_loader.hpp`. Per the project rule they state conditions and recipes, never measured values. Also:
  - `xml_loader.cpp`, `orchestra_loader.cpp`: "Armed only on that path" at the head of both `expand_field_list` loops; "refuses only when armed" on `steps_`; "the
    overlay path only" on `build_handle_from_doc`.
  - `dictionary_internal.hpp`: `group_ctx_clash_kind`, `group_ctx_clash`, the two D-686-1 comments in `flush_group_ctx_delims`, and the header comment of
    `SectionGroupSink`. Each says "delimiter equals delimiter".
  - `error.hpp`: the cause list of `overlay_limit_error` gains the depth cap.
  - `tests/dictionary/test_100_registration_records.cpp`, above `SectionWalk_Enter_RefusesOnPathAndVisited`: "Both loaders' base load paths crash on a component
    cycle" becomes false.
  - `tests/dictionary/overlay_refusal_test.cpp`, above `chain_overlay` and `orch_chain_overlay`: "the deepest chain the caps and the budget admit".
  - `tests/fuzz/fuzz_orchestra_loader.cpp` and `fuzz_dict_overlay.cpp`: "equals its parent's" at the collision catch.
- **C headers:** a BREAKING clause on both load declarations in `dict.h` and a `version.h` entry.
- **brain:** `components/dictionary.md` ("Open from 098", "Open from 102"); `components/wire.md` (D-667-1's bullet).
- **Also:**
  - `specs/098-dialect-overlay/research.md` R-5, "Recursion depth of the build": the claim "the deepest chain the caps and the budget jointly admit" is wrong, and
    the residual about a chain through a vendored base is closed by test 5 (B86 ruling §7). Dated note.
  - `specs/072-nested-group-hardening/spec.md` FR-004: dated "narrowed by fixpp#763 (B-763-1)" note.
  - `spec/feature-catalogue.md`: D-007, D-011 and CA-011, the rows for the two loaders and the C load, gain the new tests (`[const §VI.6]`).
  - `spec/coverage-index.md`: the 072 block's "Amended W2" paragraph on the delimiter check.
  - `spec/behaviors-and-limitations.md`: W2's section intro lists #751 under "Leads filed, not fixed" and #763 under "Residuals filed". Both close here.
  - `.specify/665-736-group-context.md` (added by W3-R13): dated "superseded by `.specify/650-676-677-loader-guards.md` §4" pointers where it describes
    the per-path projection cache and the message-side ancestor lookup.
  - `brain/components/wire.md`: the D-667-1 bullet calls #751 "the unconfirmed Data-split lead". `brain/components/c-api.md`: a section for the new C-ABI minor.

## 7. Controls and benchmarks

- **Appendix A applies** ("Codegen layout: dictionary loader"; C-ABI behaviour): Gate A, `/clarify` (§8), `/analyze`, plan sign-off. No gate waiver is proposed.
  After the last phase: `/simplify`, then `/speckit-verify`, record `.specify/decisions/650-676-677-loader-guards-verify.md`.
- **C ABI: BREAKING, behaviour only.** No symbol, type or code changes. The current minor is 21 (`FIXPP_C_ABI_VERSION_MINOR`). Lane S plans 1.22; whichever merges second takes
  the next number, resolved against the target branch, and re-freezes the headers.
- **`[const §X.7]` delivery:** BREAKING in the PR description as well as in `dict.h` and the B&L, and the pre-release condition re-checked at merge.
- **Consumers updated in this PR:** `CapiVersion.CApiVersionIsExactly_1_21_0` (now `_1_22_0`) and `CapiVersion.CompositeMacroValue` both pin the minor; the Python binding, examples and interop
  harnesses are checked for the new refusals.
  `origin_name` in `tests/dictionary/overlay_test_support.hpp` gains `depth`; `tools/capi_freeze.sha256` is regenerated; `tests/dictionary`, `tests/capi` and
  `tests/config` `CMakeLists.txt` gain the files and labels of §5.
  The Python binding needs no edit (read: it reads the minor from the header, and its load tests use valid dictionaries).
- **Public C++:** one added static member, `group_delimiter_collision_error::make_member`. No existing signature or layout changes. D-7 widens the exception's meaning.
- **Hot path: none.** Everything here runs at load. No parser, validator or session file is touched.
- **Benchmarks (needs the owner's window first; `[const §VIII.2]`, +5 %):** `xml_loader_bench` (paired in CI) and `BM_TableView_LoadFixLatest`. `load` gains one walk of
  the document, so a slowdown is expected and its size is unknown. **Fallback if over +5 %:** on the plain load, release each definition's child records
  once it is finished. Only the overlay's conflict checks read them later. If still over, the paired figure goes to the owner for ratification.
  Preset `linux-clang-release` with benches on, 10 repetitions, `taskset` on one fixed core, A-B-A-B, min per tree, band +5 %. The A tree is the merge-base with
  `origin/main`, at a path of the same length. CI's `xml_loader_bench` row is read from the job's output against +5 %, not from its green mark. Repeat after the
  last merge of `origin/main`.
- MSVC, once, in P8, with `.sandbox-lock` held: a full `-k 0` build, since `error.hpp` is included almost everywhere. Then run `dictionary_650_tests`,
  `dictionary_650_stack_fit_test`, `dictionary_pure_tests`, `dictionary_overlay_tests`, `dictionary_100_tests`, `dictionary_orchestra_tests`, `capi_pure_tests`
  and `config_044_tests`.
- **Coverage (`[const §IX.1]`).** No load reaches these throws while the pre-walk is right: the two counters on `load`, D-4's, and the depth counter on the
  overlay path. The refusal they share, `overlay::refuse_build`, is tested by calling it: each count, with and without an overlay, by exact type and whole
  text. What stays waived in the verify record as defensive is its call sites in the two loaders, each with its mutant as evidence that it fires.
  Accepted by W3-R6, and by the owner at the merge (W3-R25).
  The pool-width throw is tested in both formats by calling `check_pool_width`. No cell would notice the XML loader's call being deleted: that needs over
  4 GiB of names.

## 8. Open questions

None for the owner. Gate A round 1 settled the 60 s and 4 GiB question: they are triggers for investigation (§4).

## 9. Implementation phases

**Safety (W3-R7).** No cell that can exhaust memory runs without `ulimit -v`, one cell at a time (§5, Rules). One build or test run at a
time, at most `-j5`, while the owner's other project uses the PC. The M rows and all benches wait for the owner's window.

The table is the analyze report's (parent `research/reviews/analyze_650_676_677_loader_guards.md`), with its finding ids replaced by this note's sections.

One build tree at a time: `linux-clang-debug` in every phase, the other lanes only in P3 and P8. RED cells are the first commit of each phase, read by filter only (§5, Rules).

| Phase | RED or new cells first | Change | Targets | Exit check |
|---|---|---|---|---|
| **P0** | none | The analyze report's texts go into this note, recorded as W3-R5. One text differs from the report on purpose: E6, K2's mutants, corrected by W3-R8, because a base is parsed without `parse_doctype` and so has no DOCTYPE node. No file is created empty: a test binary with no cell passes. Each new test file arrives in the phase that writes its first cell | none | note diff read against the report |
| **P1** factoring, no behaviour change | new API: figures over the vendored bases, recipe row | `walk` without an overlay, depth (D-2), section figures (D-5), `group_tag` memo, the two `check_*_base_graph`, not yet called; the `depth` enumerator and its `origin_name` case | `dictionary_650_tests`, `dictionary_overlay_tests`, `dictionary_overlay_w2_tests`, `dictionary_overlay_w2_empty_tests` | all 098 cells green unchanged; counter equals prediction |
| **P2** `load` | R1 to R4, R6, R8 to R11, O1, O2; controls R5, R7, K1, K2 | D-1 on `load`, D-3, D-4, D-5's figures in the base check | the P1 set, `dictionary_pure_tests`, `dictionary_100_tests`, `dictionary_orchestra_tests` | all green; the `load` mutants, the memoized-child one among them |
| **P3** stack fit | the stack row | the bounded-stack helper | `dictionary_650_stack_fit_test`: Linux debug and ASan, then MSVC debug and release under `.sandbox-lock` | both shapes, both formats, 1 MiB. **If it fails, stop:** frames are shrunk, or the cap goes back to the owner |
| **P4** overlay guard | R13 to R15, R20, R21, R23, R24, O4; controls R12, R22, O3 | the five tests, setting the `depth` origin, `kCells` | `dictionary_overlay_tests`, `dictionary_650_tests` | green; the overlay mutants |
| **P5** widths | R18b; new API R19; R18 | D-6, the `assert` | `dictionary_650_tests`, `dictionary_orchestra_tests` | green; two mutants |
| **P6** D-7 | C1; control C2 | both checks, the canonical form, `make_member`; the two fixtures are re-targeted in the fix commit | `dictionary_pure_tests`, `dictionary_100_tests`, `dictionary_overlay_tests`, `wire_dict_tests` | green; three mutants |
| **P7** surfaces and records | R16, R17, S1, S2 | `dict.h`, `version.h`, freeze manifest, B&L, catalogue, brain, comments (§6, §7) | `capi_pure_tests`, `config_044_tests` | green; `tools/check_capi_freeze.sh`; line-citation and comment-claims checks |
| **P8** verification | none | fuzz seeds, `/simplify`, `/speckit-verify` | gcc-release, targeted ASan, UBSan and TSan, coverage, MSVC (§7), fuzz 3 × 10 min, pytest, fixture census | verify record |
| **P9** owner's window | none | none | benches (§7) and M rows (§5) | +5 % or owner ratification; M figures against §4's triggers |

- P1 to P6 are in dependency order. P5 and P6 do not depend on each other.
- The cells written in P7 are RED only against an earlier commit: R16 and R17 against P2's parent, S1 and S2 against P6's. Read them there once.
- The C-ABI minor is taken in P7 and read again after every merge of `origin/main` (lane S plans 1.22).

## Gate A

| Round | Date | Codex | After judging (Opus) | Root causes addressed | Reviews (parent `research/reviews/`) |
|---|---|---|---|---|---|
| 1 | 2026-12-31 | P1=2 P2=8 P3=1 | P1=1 P2=5 P3=11 | RC-1 section work measured on one view only (§2.1, §2.5); RC-2 path copies missing from the memory table (§4, `group_tag`); RC-3 test rows that could not fail (§5); RC-4 D-7's effect on existing tests and text (§3, §6); RC-5 scope and delivery lines (§1, §7) | `codex_650_676_677_1_loader-guards_review.md`, `opus_650_676_677_1_loader-guards_triage.md` |
| 2 | 2026-12-31 | P1=0 P2=3 P3=2 | P1=0 P2=3 P3=4 | RC-1 section records canonicalized once per use (§2.4, §2.5, §3, M rows); RC-2 the pool refusal declared untestable (R18b); RC-3 unpinned branches (C1, O4, three mutants, D-4 in XML only); RC-4 two inexact explanations (§2.5, §4) | `codex_650_676_677_2_loader-guards_review.md`, `opus_650_676_677_2_loader-guards_triage.md` |
| 3 | 2026-12-31 | P1=0 P2=1 P3=2 | P1=0 P2=1 P3=2 | RC-1 two branches of the overlay path had no cell of their own (R11's input, R23, R24, three mutants); RC-2 one sentence too broad (§3, "What is reported") | `codex_650_676_677_3_loader-guards_review.md`, `opus_650_676_677_3_loader-guards_triage.md` |

**Owner's decision, 2026-12-31:** "A. Add the tests and close the design review". The round 3 text is applied as a direct edit, with no round 4.

**Codex remedies not applied, following the triage.** Round 1:

- *A seam to run the build with lowered limits or no pre-walk (its 9).* Mutants are source edits, and each base check returns its figures.
- *Checked accumulation throughout the estimate (6).* The sum cannot overflow 64 bits (§2.6). Its code-count cell is applied.
- *A child protocol with six outcomes (10).* "Refused with this type and text" against anything else is enough.
- *A shared message-order representation (3), and bounding the codegen collectors (4).* Both predate this change: #783, #784.
- *The section test only when the merged view has no message (1).* The figure is always computed, which removes the special case.

Round 2:

- *An exact-boundary control and a displaced-group cell for the first message (its 1).* No limit is crossed and no test changes; R20 covers the condition.
- *The canonical form as a fallback, built only if a measurement fires (3).* It is in the design instead, because D-7 needs it too (§3).
- *A mutant for Orchestra's section depth counter (4).* That counter is gone (§2.4).
- *A diagnostic control with several offending ancestors (5).* Needed only if §4's link fallback is built. (v1.2: §4's fix 2 replaces that fallback, and the control is added with it: `LoaderDisposition.D763TheFirstCaptureInKeyOrderIsReported*`.)

**Disclosed, confirmed in round 2.** With a message present, the section part of test 3 can fire alone in one contrived case (inferred): the overlay introduces a smaller
first-seen definition of a large group, so `total` drops by that group's standalone expansion while the header grows by more than the overlay budget. 098 admits that overlay
today; refusing it is correct, and B-098-1 discloses it.
