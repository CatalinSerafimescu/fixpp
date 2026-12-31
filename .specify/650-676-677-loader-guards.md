# fixpp#650, #676, #677 — load-time guards for the base dictionary: cycle, expansion budget, expansion depth, 32-bit widths (lane W3, PR 1)

> **Status: v0.1, draft for Gate A. Nothing is implemented.** Issue-mode design note, branch
> `dict-650-676-677-loader-guards`, cut from `origin/main` at `7ad9389b`. Code is cited by name, as the line-citation gate (#310) requires;
> every claim was read at that commit.
> *Read* = read in source. *Ran* = executed, with the evidence named. *Inferred* = my conclusion, not executed.
> No build, test or benchmark was run for this note.
>
> Owner ruling applied: 2026-11-02 (#650 comment; parent `research/reviews/ruling_B86_base_loader_guards.md`).
> Scope pass: parent `research/findings/w3-b86-b99-scope-2026-12-31.md`. §4 below corrects its memory estimate.
> **§3 (fixpp#763, shape 2) is conditional on the owner's answer.** It can be deleted whole; nothing else depends on it.

## 1. Scope and the settled ruling

| Issue | Defect at 7ad9389b | Closed by |
|---|---|---|
| #650 | a plain base load has no cycle, budget or depth guard | D-1 to D-5 |
| #676 | a name pool past 2^32 bytes gives wrong names, silently | D-6 |
| #677 | an XML base of 2^32 components gives wrong ids, silently | D-6 (argument in §2.6) |
| #763 shape 2 | a nested member equal to an ancestor's delimiter splits instances | §3, conditional |
| #751, #763 shape 1 | recorded as limitations, no code | §6 |

**Settled, not reopened:** refuse a component cycle; an absolute budget of 2^22 steps; a depth cap of 256 frames; the refusal order
cycle, budget, depth; the format's own parse error on the base path; fixed constants, no knob; no byte, element-depth or entry
caps; no DOCTYPE refusal; the overlay path gains the same base check.

**Corrections to the ruling's supporting text** (they change the design, not the ruling):

1. **`expand_field_list` is not the only recursion.** Feature 100 added a second one: the `walk` lambda of
   `collect_section_groups` in both loaders. `detail::SectionWalk::enter_definition` ends its cycles but bounds no depth, and the walk never touches `steps_`. → D-4.
2. **098's pre-walk skips the header and trailer when there is no message.** It visits them inside the message loop only
   (`xml_overlay_merge::impl::walk`). An empty `<messages/>` loads (`collect_messages` refuses only a missing element; W2's `*_no_message` cells rely on
   it), and the section walk then recurses into a header no guard has seen. → D-5.
3. **"At most 16 bytes per step" is no longer the memory bound.** → §4.
4. **The C-ABI codes do not change, but the change is BREAKING**: `[const §X.7]` counts "a call that used to succeed and now
   fails". → §7.

The constants re-derive unchanged (ran: Python model over the ten vendored files): largest step total 496,099, deepest chain 18,
098's own longest chain 155 frames (from the body of `chain_overlay` in `overlay_refusal_test.cpp`).

## 2. Decisions

| Id | Decision |
|---|---|
| D-1 | One `check_base_graph` per format, sharing 098's walk; `load` calls it between `parse_document` and `finalize`; the overlay `guard` applies the same refusals to the base walk it already runs |
| D-2 | The walk memoizes a depth beside the step count |
| D-3 | The build's counters are always armed, and throw the exception type of the path that armed them |
| D-4 | The section walk carries its own depth counter |
| D-5 | With no message, header and trailer are walked separately, for the checks only |
| D-6 | One 32-bit width test for the name pool and the code count, before the pool is reserved |

### 2.1 D-1: where the check runs

- **Factoring.** `walk(bool merged)` becomes a function of the base root and an optional overlay view. With no overlay it reads only
  `base_root` already (read, both `walk` functions). `graph_walk` and `visit_definition` stay
  shared. New, in `overlay_merge.hpp`: `graph_figures check_base_graph(pugi::xml_document const&)` per format. It returns the
  figures so tests can read them, and throws the format's parse error.
- **On `load`:** after `parse_document`, before `finalize`. Every refusal `parse_document` makes today keeps its precedence, and
  nothing is expanded before the check.
- **On the overlay path:** inside `guard`'s step 6, on the base walk both `guard`s already run (`m.walk(/*merged=*/false)`). No second base walk. Order:

| Test | Throws | C code (`_with_overlay`) |
|---|---|---|
| 1. cycle in the merged graph (as today) | format's parse error | 200 |
| 2. base over the absolute budget (new) | format's parse error | 200 |
| 3. overlay adds more than `kExpansionBudget` (as today) | `overlay_limit_error` | 201 |
| 4. base over the depth cap (new) | format's parse error | 200 |
| 5. merged graph over the depth cap (new) | `overlay_limit_error` | 201 |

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

### 2.4 D-4: the section walk, bounded in its own right

- The `walk` lambda of each `collect_section_groups` counts its levels and refuses past the same constant, with the same type rule as D-3.
- A level means the same thing in both recursions: one per definition entered, the root included. So a header within the cap for
  `expand_field_list` is within it here (inferred: `SectionWalk` only ever skips definitions, never adds one).
- **Why it is not redundant.** With no message this is the only recursion that enters the header. If the pre-walk or D-5 drifts,
  nothing else stops it.
- **Rejected: a depth test inside `SectionWalk`.** That class is format-neutral and returns clashes instead of throwing, so it would need a
  fourth clash kind for a condition that is not a clash.
- Its *work* gets no counter of its own. It walks each definition once per path, so its work is at most one expansion of
  header plus trailer, which D-5 puts under the budget.

### 2.5 D-5: header and trailer with no message

- When the message list is empty (XML only), a **separate** `graph_walk` visits header and trailer. The budget test then uses
  `max(total, header steps + trailer steps)`, and the depth test includes both. With at least one message, both are already inside `total`.
- **It must not touch the existing walk's records.** `total` has to stay equal to the build counter, because the build does not
  expand the header in this case. `check_conflicts` iterates `visit_order` and `children`, so adding the
  header there would make an overlay load refuse documents it accepts today.
- **Orchestra needs nothing.** Its header and trailer are components 1024 and 1025, and every component is expanded standalone
  (`finalize`, "Emit components") and walked (`orchestra_overlay_merge::impl::walk`).
- **Rejected: refuse an empty `<messages/>`.** Committed cells pin that it loads.

### 2.6 D-6: 32-bit widths

**The test.** One `constexpr` helper in `dictionary_internal.hpp`: does `used + add` still fit in 32 bits, computed without overflow. Two
call sites per loader, both throwing the format's parse error on either path:

1. in `finalize`, on `pool_estimate`, **before** `name_pool_.reserve`;
2. in `intern_name_in_pool`, so the bound holds even if a later change interns
   something the estimate omits.

Call 1 is the one that fires. The estimate sums exactly the strings interned later: MsgTypes, message names, component names, field
names, code values and code descriptions (read, both loaders: the estimate loops of
`finalize` against every `intern_name_in_pool(` call). Refusing there
avoids reserving more than 4 GiB first.

**Why this closes #677: XML (settled by reading).**

- `components_` has one writer, `collect_components`. It refuses an empty name and a repeated one.
- Every component's name is in the estimate and is interned once, in `finalize`'s "Emit components" loop. `h.components_` has one writer, that same loop.
- So the component count is at most the pool's size in bytes. A pool that fits 32 bits means at most 2^32 − 1 components: the largest
  zero-based id is 2^32 − 2 and the largest one-based id is 2^32 − 1. Neither wraps.
- `next_id` may already have wrapped inside `collect_components`, but call 1 runs before any index is used to expand, and no
  `Dictionary` is returned.
- An overlay adds components by splicing elements, and the spliced document goes through the same `collect_components`.

**Orchestra: the pool argument does not hold, and is not needed.** A component name may be empty (`collect_components` does not test it), so names
do not bound the count. Ids do: each is parsed to 0..2147483647 (`kOrchRefIdMax`, `try_parse_orch_ref_id`) and
`collect_components`, the one writer, refuses a repeat. At most 2^31 components exist, so index + 1 fits.

**The class, enumerated: one more member, in Orchestra only.** `EnumRun::start` narrows the running code count (`OrchestraLoaderState::finalize`).

- A code set is expanded once **per field that uses it** (the `pending_enum_runs` loop), and a code with an empty value and an empty name is accepted
  (`collect_codesets`). Such codes add no bytes to the pool, so 65,535 fields sharing one large code set can pass 2^32 codes from a file of a few MB.
- *Decision:* add the code count to the loop that builds `pool_estimate`, and refuse past 32 bits in call 1. One addition.
- XML cannot reach it (inferred): values are distinct per field (`seen_codes` in `parse_global_fields`), so 2^32 codes over 65,535 fields need more than
  2^32 bytes of text.
- This is a width test, not an entry cap. Below 2^32 the same fan-out can still use tens of GB. That is outside the ruling: file it as a lead (§8).

**Rejected: widen the offsets to 64 bits.** `ComponentRef` is pinned at 20 bytes (`ref_shape_test.cpp`), and no real dictionary benefits.

## 3. CONDITIONAL — fixpp#763 shape 2: refuse at load (waits for the owner's Q3)

*Delete this section, its rows in §5 and its lines in §6 if the answer is no.*

- **Defect (read).** `group_slices_status` starts an instance at every occurrence of the group's delimiter in its extent, nested or not
  (its `is_boundary`). W2's check compares a nested group's *delimiter* with its ancestors' (`flush_group_ctx_delims`, `SectionGroupSink::flush`).
  A nested **ordinary member** equal to an ancestor's delimiter loads and splits wrongly.
- **D-7.** Widen both checks from "delimiter" to "any direct member". A group's delimiter is one of its members, so one test covers both.
  - Message side: the capture already carries its members (`CapturedDelim::members`).
  - Section side: `chains_` stores a delimiter per chain. It stores the index of the kept record instead, whose
    delimiter and members are the same definition once `flush` has excluded a clash.
- **Error.** `group_delimiter_collision_error`, as for the delimiter case, with text naming the group, the member and the enclosing group. When the
  member is the delimiter, today's text is kept.
- **Not refused:** an outer group whose own delimiter is a nested group's count tag. The nested group does not hold its own
  count tag as a member. Zero vendored files have the refused shape (ran; the model reports a seeded one in each format).
- **It reverses 072's FR-004**, which kept this shape unenforced (`specs/072-nested-group-hardening/spec.md`), and it departs from QuickFIX, which loads it.
- **Rejected: a nesting-aware splitter.** 083 showed it breaks groups whose delimiter is a nested count tag, and that the shape has no
  unique parse (`specs/083-group-delimiter-resolution/contracts/typed_read_splitter.md`, amendment of 2026-08-02).
- **Rejected: fail the read when slices exceed the declared count.** It adds hot-path work and changes answers for non-conforming frames under
  shipped dictionaries.

## 4. Memory and time at the budget

**The scope pass said about 1 GiB. That was too low.** Derived from the structures, for a 64-bit build. All of it is inferred until §5's M rows run.

| Structure | Lifetime | Bytes | Ceiling at 2^22 steps, 256 frames |
|---|---|---|---|
| `FieldRef` runs | handle | 16 per step | 64 MiB |
| `CapturedDelim` | one message | 80 per group occurrence, plus its `full_path` block of up to 254 tags (508 bytes and allocator overhead) | about 2.4 GiB, up to 0.5 GiB more while the vector grows |
| `SectionWalk::projections_` | section walk | 4 per emission, **once per enclosing component** | 4 GiB crude; the worst shape I could construct reaches about 1.6 GB |

- The first two are live together. The third is live after them. So the peak is about **3 GiB**, for an input built to reach it. Any step
  can be an occurrence and paths can sit near the cap, so the ceiling is close to reachable.
- FIX50SP2 is nowhere near this: its chains are at most 18 frames.
- These are ordinary heap allocations, not the caller's `memory_resource`. A bounded `mr` does not limit them.
- **Time.** `flush_group_ctx_delims` looks up every ancestor of every occurrence by binary search. At both caps that is on the order of
  10^9 searches: minutes, not seconds.

**Does a cap follow? No.** The memory is finite and the input is one the host chose, which is what the ruling asked for. The constants stay
as ruled. A fourth guard on path bytes would be a new refusal for a case no real dictionary has.

**Condition and fallback.** If a Release load at the budget takes more than 60 s or 4 GiB, reduce the cost, not the constants:

1. run the key de-duplication before the ancestor loop. After the clash scan every capture at one key has the same chain and
   definition (its own comment: "any match answers for the key"), so the first answers for all;
2. store a link to the enclosing occurrence instead of a copied `full_path`.

If both are done and the limits are still exceeded, the budget goes back to the owner as a question. The 60 s and 4 GiB are my proposal, for Gate A to confirm.

## 5. Test plan

**Rules.** RED cells are committed before the fix. Crash cells run in a child process, so the base reading is an exit status. Every refusal
cell asserts the exception type **and** a fragment naming its cause, never just "it threw". Both formats unless noted.

| Id | Input | Before | After |
|---|---|---|---|
| R1 | component references itself; reached from a message | exit 139 (ran, W2 `P12b.md`) | parse error naming the cycle |
| R2 | two-component cycle no message reaches | crash | same |
| R3 | Orchestra group → itself; group → component → group | exit 139 for the first (ran) | same |
| R4 | doubling chain, each component referencing the next twice, about 40 links | memory exhaustion; run the base arm under a memory limit | parse error naming the budget |
| R5 | control: a base whose total equals the budget | loads | loads |
| R6 | a base one step over the budget | loads | parse error naming the budget |
| R7 | inline or referenced group nest at depth 256, **distinct** count tags | loads | loads |
| R8 | the same at 257 | loads | parse error naming the depth |
| R9 | component chain at 256 / 257 | loads / loads | loads / refused |
| R10 | XML, `<messages/>`, header group nest several hundred thousand deep | crash in the section walk (inferred) | parse error naming the depth |
| R11 | XML, `<messages/>`, header and trailer whose expansion exceeds the budget while the components' own does not | loads | parse error naming the budget |
| R12 | overlay on a message-free XML base, adding to `<header>` a tag the header already holds | loads (inferred) | loads (guards D-5's isolation) |
| R13 | overlay: small overlay on R4's base | memory exhaustion | base's parse error; C 200 |
| R14 | overlay: small overlay on R8's base | loads | base's parse error; C 200 |
| R15 | overlay that threads new components through 28-deep nests past the cap | about 1,800 frames, loads or crashes (inferred) | `overlay_limit_error`, origin depth; C 201 |
| R16 | `fixpp_dict_load_from_xml` on R1, R6, R8 | crash / 0 / 0 | 10 |
| R17 | TOML `[dictionary] path` to R6 | loads | its existing diagnostic |
| R18 | the width helper at the limit, one past it, and with operands whose sum overflows `size_t` | new API | fits / no / no |
| R19 | `pool_estimate` equals the final pool size on every vendored base | holds (inferred) | holds; this is what lets call 1 stand for call 2 |
| C1 (§3) | NoA {D, NoB {X, D}} in a message; the same in the header; a grandparent variant | loads; `600=1|601=a|602=1|603=x|601=b` reads two slices | `group_delimiter_collision_error` naming the member |
| C2 (§3) | outer delimiter is a nested count tag; siblings sharing a member | loads | loads |

- **Why "distinct count tags" in R7 to R9:** W2 refuses a nest that reuses them, for another reason (the clamp and ancestor checks of `flush_group_ctx_delims`).
- **#676 and #677 get no end-to-end cell.** It would need over 4 GiB of names. R18 and R19 plus the §2.6 argument are the witness.
- **Recipe row.** Recompute both constants from the vendored bases and 098's caps, as `ConstantEqualsTheRecipeOverTheVendoredBases` does.

**Mutants** (each on one guard; the named cell must go RED):

| Mutant | Cell |
|---|---|
| pre-walk skipped on `load` | R1, R4, R8 must still refuse through the counters, with the counter's text; the cells that name the cycle go RED |
| pre-walk skipped, step counter disarmed | R6 |
| pre-walk skipped, `expand_field_list`'s depth counter removed | R8 |
| D-5's visit removed | R10 must still refuse, through D-4 |
| D-5's visit and D-4's counter both removed | R10 crashes |
| D-5's visit merged into the main walk | R12 |
| counter throws `overlay_limit_error` on `load` | R8, Orchestra |

**Stack fit at 256 (must pass before the constant is final).** Two shapes, because the recursions are different: a component and group chain through a
message (`expand_field_list`), and the same nest in the header with no message (section walk, several native frames per level).

- **On MSVC the ordinary suite cannot witness this.** The top `CMakeLists.txt` (`/STACK:8388608`) links every test executable with an 8 MiB stack, and that also sets the
  default for `std::thread`. The row must create its own thread with an explicit 1 MiB reserve. The same row runs on Linux with an explicit 1 MiB thread.
- Lanes: Linux clang-debug and ASan (default stack for ASan), MSVC debug and release.
- One data point (ran, W2 `P12b.md`): clang-debug passed 4,700 `expand_field_list` frames before overflowing, so a frame is under 2 KB there if the
  stack was the default 8 MiB. That says nothing about MSVC debug or the section walk.
- **Condition:** both shapes complete on 1 MiB. **Fallback:** move the error-text construction out of line to shrink the frames. If they still do not fit, the depth
  cap goes back to the owner; it cannot drop below 098's own 155-frame chain.

**M rows (Release, needs the owner's window first).** Peak RSS and wall time for a load at the budget, in three shapes: flat, deep paths in one message, and the
nested component chain in the header. Read against §4's condition.

**Fuzz.** The owed clean 10-minute `fuzz_orchestra_loader` run (R-W2-38), plus `fuzz_dict_xml_loader` for the same time. Add W2's four crash inputs and small forms of
R4, R8, R10 as seeds. An input near the budget can pass libFuzzer's default memory limit without a defect. If that ends the run, read it
against §4's condition before changing the limit.

**Fixture census.** Run every test that loads a custom dictionary and replay both corpora. A fixture newly refused is re-targeted or becomes a refusal pin.
None is expected for §2 (098's 155-frame row is the deepest known). For §3 the answer is not known by reading.

## 6. Records to change

- **B&L, new row B-650-1 (BREAKING, behaviour only):** what is refused, on which path, with which type and code; how each constant is derived, not its value; the
  departure from QuickFIX (all three engines crash on a cycle, and accept a very large finite base).
- **L-098-3**: move to the closed file.
- **L-102-1**: move to the closed file. (a) by the budget: one step emits at most one entry in any run, and the armed limit is far below 2^32. (b) and (c)
  by D-6. Name the Orchestra code-count member D-6 also closes.
- **B-098-1**: the sentence "`load` … unchanged"; the new depth refusal; the base refusals on the overlay path.
- **#751:** in **B-667-1** replace "is the unconfirmed lead fixpp#751" with a new limitation **L-751-1**: *"When a group's first field is a Data field and the
  Length that counts it is the last field of the instance before, the root reads the value by its count, but a read of that one instance does not: it ends the value at the
  first SOH. Entry field reads and nested group reads are both affected. FIX requires a Data field to follow its Length directly, so no conforming group
  definition has this shape. Witness: `GroupGetters100.Row3_NestedSubBuildMalformed_TypeMismatch`."*
- **#763 shape 1:** in **L-063-4** replace "open issue fixpp#763" with: *"by decision (R-W2-3): the caller that builds a `table_view` by hand is responsible for
  its delimiters."*
- **§3, if kept:** **L-062-3** and **B-686-1**: the residual is closed; mark the widened refusal BREAKING. **If dropped:** both rows keep the
  residual, and #763 closes as a limitation.
- **098's written promise:** FR-011 (`specs/098-dialect-overlay/spec.md`) and research R-5 ("unchanged by construction", "The base path is not hardened") get a dated "superseded by fixpp#650" note, not a rewrite.
- **Source comments:** both loader states' constructor comments ("never armed there"); `overlay_merge.cpp`'s note after `visit_definition` (102 D2); `overlay_merge.hpp`'s
  file header and `kOverlayParseFlags` comment; the Throws lists of `load` and `load_with_overlay` in `xml_loader.hpp` and `orchestra_loader.hpp`. Per the project rule they state conditions and recipes, never measured values.
- **C headers:** a BREAKING clause on both load declarations in `dict.h` and a `version.h` entry.
- **brain:** `components/dictionary.md` ("Open from 098", "Open from 102"); `components/wire.md` (D-667-1's bullet).

## 7. Controls and benchmarks

- **Appendix A applies** ("Codegen layout: dictionary loader"; C-ABI behaviour): Gate A, `/clarify` (§8), `/analyze`, plan sign-off. No waiver is proposed.
- **C ABI: BREAKING, behaviour only.** No symbol, type or code changes. The current minor is 21 (`FIXPP_C_ABI_VERSION_MINOR`). Lane S plans 1.22; whichever merges second takes
  the next number and re-freezes the headers.
- **Public C++:** no signature or layout change. §2 adds no type. §3 widens one exception's meaning.
- **Hot path: none.** Everything here runs at load. No parser, validator or session file is touched.
- **Benchmarks (needs the owner's window first; `[const §VIII.2]`, +5 %):** `xml_loader_bench` (paired in CI) and `BM_TableView_LoadFixLatest`. `load` gains one walk of
  the document, so a slowdown is expected and its size is unknown. **Fallback if over +5 %:** on the plain load, release each definition's child records
  once it is finished. Only the overlay's conflict checks read them later. If still over, the paired figure goes to the owner for ratification.

## 8. Open questions

1. **Owner, pending: §3.** Refuse a nested member equal to an ancestor's delimiter at load?
2. **Gate A: §4's limits.** Are 60 s and 4 GiB the right point at which to reduce the cost?

**Lead to file, not a question:** an Orchestra file of a few MB can make the loader copy one large code set for every field that uses it, using tens of GB below D-6's
limit (read, D-6's `pending_enum_runs` loop; size inferred). The budget does not see it, because it counts references. The operator picks the file.
