---
type: Component Decision Map
title: C ABI — the legal isolation boundary, why the GA-freeze baseline is 1.5.0, and what the ABI gate does NOT check
description: The C ABI is the licence seam, not a convenience wrapper. Its GA-freeze baseline is 1.5.0 for a reason (the first stable version is the 1.0.0 of the first public release), and its CI gate checks symbols, not layout.
status: stable
refs:
  - include/fix/c_api.h
  - include/fix/c_api/version.h
  - include/fix/c_api/dict.h
  - include/fix/c_api/handles.h
  - include/fix/c_api/session.h
  - src/capi/fixpp_capi.map
  - src/capi/message_write.cpp
  - src/capi/config.cpp
  - include/fix/c_api/message.h
  - src/capi/message_read.cpp
  - src/capi/error.cpp
  - .specify/2i-capi.md
  - .specify/447-458-452-capi-refusals.md
  - .specify/536-537-538-recovery-liveness.md
  - .specify/495-493-486-dict-reify-copy.md
  - .specify/665-736-group-context.md
  - specs/090-capi-refusals/contracts/msg-clone.md
  - specs/090-capi-refusals/data-model.md
  - specs/090-capi-refusals/quickstart.md
  - specs/090-capi-refusals/spec.md
  - specs/090-capi-refusals/tasks.md
  - specs/092-garbled-frame-reject/spec.md
  - specs/092-garbled-frame-reject/research.md
  - specs/092-garbled-frame-reject/plan.md
  - specs/093-inbound-frame-dispositions/plan.md
  - specs/093-inbound-frame-dispositions/contracts/inbound-frame-dispositions.md
  - specs/099-fixt-appl-version-validation/contracts/surface.md
  - specs/099-fixt-appl-version-validation/data-model.md
  - specs/099-fixt-appl-version-validation/research.md
  - specs/100-wire-group-read-integrity/contracts/capi-group-getters.md
  - specs/100-wire-group-read-integrity/research.md
  - specs/106-logon-guards-write-bounds/research.md
  - specs/106-logon-guards-write-bounds/contracts/logon-guards-write-bounds-106.md
  - specs/108-inbound-refusal-reasons/research.md
  - specs/108-inbound-refusal-reasons/contracts/inbound-refusal-reasons-108.md
  - specs/109-active-refusal-endings/research.md
  - specs/109-active-refusal-endings/contracts/active-refusal-endings-109.md
  - spec/behaviors-and-limitations.md
  - tests/capi/recovery_liveness_capi_witness_test.cpp
  - tools/check_layers.py
  - .github/workflows/abi-golden.yml
refs_external:
  - research/G19-fix-fpml-iso20022/decisions/2i-capi.md
  - research/G19-fix-fpml-iso20022/decisions/speckit/090-capi-refusals-gatea.md
  - research/G19-fix-fpml-iso20022/decisions/speckit/090-capi-refusals-implement-log.md
  - research/G19-fix-fpml-iso20022/decisions/speckit/090-capi-refusals-verify.md
  - research/G19-fix-fpml-iso20022/decisions/speckit/091-data-field-bytes-gatea.md
  - research/G19-fix-fpml-iso20022/decisions/speckit/092-garbled-frame-reject-gatea.md
  - research/G19-fix-fpml-iso20022/decisions/speckit/092-garbled-frame-reject-evidence.md
  - research/G19-fix-fpml-iso20022/decisions/speckit/093-inbound-frame-dispositions-gatea.md
  - research/G19-fix-fpml-iso20022/decisions/speckit/093-inbound-frame-dispositions-evidence.md
  - research/G19-fix-fpml-iso20022/decisions/speckit/099-fixt-appl-version-validation-gatea.md
  - research/G19-fix-fpml-iso20022/decisions/speckit/100-wire-group-read-integrity-gatea.md
codegraph_entry: [fixpp_engine_t, fixpp_session_t, fixpp_msg_t, fixpp_strerror]
constitution: ["§V.1", "§IV.2", "§X.1", "§X.4"]
---

# C ABI

> ## ⚠️ The CODE is authoritative. This page is not.
>
> It records **why** the C surface has the shape it has, and one thing its CI gate does **not** prove.
> The function list, the version numbers and the handle catalogue all live in the headers.

## It is the licence boundary before it is anything else

`[const §V.1]` / `[const §IV.2]`: the C ABI is **the unique linkage seam between the AGPL engine and a
non-AGPL consumer**. That is why it exists — not to be friendlier than C++.

Everything else follows from it, and this is the part to internalise before changing anything here:

- **`src/capi/fixpp_capi.map`** exports exactly `fixpp_*` and makes everything else `local:`. The
  boundary is enforced by the linker, not by convention.
- **Handles are opaque** — `typedef struct fixpp_engine fixpp_engine_t;` and friends are *incomplete
  types*. No consumer can see a layout, so no consumer can depend on one.
- **`tools/check_layers.py`** enforces that the Python bindings and the C examples may include
  **`capi` only** — never the C++ umbrella. A binding that reaches past the seam would defeat it.

## ⭐ Why the GA-freeze baseline is `1.5.0` and not `1.0.0`

This looks like a mistake and is not. **Do not "fix" it.**

The forward-compat error downgrade (see [`errors.md`](./errors.md)) is keyed on the ABI **MINOR**: a
code introduced at a later minor than the consumer published is downgraded to `UNKNOWN`. At the
`0 → 1` GA freeze the MINOR was **preserved at 5**, not reset to 0, because resetting it would place
the current version *below* the introducing-minor of codes that were already published — so a
conforming consumer would see **already-shipped codes downgraded to `UNKNOWN`**. An incoherent
baseline.

> The rule is stated in `version.h` and it generalises: **MINOR may reset only where no conforming
> consumer can hold an older minor** — at a BREAKING major, or at the first public release
> (`[const §X.7]`, constitution v2.0). At `2.0.0` the introducing-minor table is rebased and a 1.x
> consumer is already refused by the major check; at the first release no consumer predates it. In
> both cases the reset costs nothing. At a *non-breaking* freeze it would silently break the downgrade
> frame.

The versioning contract is `[const §X.7]`: until the first public release a break bumps MINOR and is
declared **BREAKING**; at that release the version resets to `1.0.0`; after it, any break requires a
MAJOR. (`[const §X.1]` is the review requirement.)
⚠️ This is the **C-ABI surface** version, which moves independently of the C++ library version.

## C-ABI 1.6: the first breaking change before the first release (#428)

`fixpp_msg_set_string`, `fixpp_entry_set_string`, `fixpp_msg_commit` and
`fixpp_msg_create_outbound` refuse call sequences that used to succeed. That makes it a
BREAKING change, shipped as MINOR 1.6 under constitution Article X §7 (v2.0).

What was rejected:
- **A MINOR "conformance fix" ruling.** Every refused call produced malformed FIX, but the
  owner ruled on 2026-09-15 that a call that used to succeed and now fails is breaking.
- **Pair logic in `fixpp_msg_set_bytes`.** It stays type-agnostic; commit refuses what it can
  mis-build.
- **A pair setter that moves entries.** Open group builders hold indices into those vectors.

Decided in Gate B, after the first pass over this page:
- **A derived Length half that is a framing tag is refused (H-1).** The Data setters derive the
  Length tag from the pair table. A dictionary pairs any LENGTH field with the DATA field declared
  after it, so it can pair BeginString(8). The setters refuse that with
  `FIXPP_ERR_MSG_FRAMING_TAG_FORBIDDEN`, the code the direct setters already return for a framing tag,
  rather than write a second `8=`.
- **The "a Data field cannot delimit a group" rule uses the group's exact context (G-3).** A group tag
  reused in another MsgType, or under another parent, can open with a different field, so the
  dictionary-wide first-seen delimiter refused pairs that are well-formed in that context. When the
  context has no entry, the setter defers to commit, which fails closed. Rejected: guessing from the
  first-seen delimiter.

## C-ABI 1.7: three refusals, declared BREAKING (090, fixpp#447 / #458 / #452)

Design authority: `.specify/447-458-452-capi-refusals.md`. ⚠️ **Its Gate A did NOT converge** — the
feature carries `gate-a-waived`; read the gate record before treating a decision below as reviewed.
What each refusal is, per symbol, is in `include/fix/c_api/message.h` / `session.h` and the B&L rows
`B-447-1`, `B-458-1`, `B-452-1`. What follows is the half the headers do not state.

- **`fixpp_msg_remove_tag` refuses while ANY group builder is open** (`src/capi/message_write.cpp`).
  Rejected: **re-indexing the open builders after the erase** (the issue's Option B). It cannot
  repair the case where the erased entry *is* the open group — there is no correct index to
  renumber to — so it would have to refuse there anyway, giving one call two behaviours. Also
  rejected: a narrower guard keyed on the tag or the erase position. It over-refuses less, but its
  outcome depends on accumulator layout the C ABI does not expose. The code is
  `FIXPP_ERR_INVALID_HANDLE` because `fixpp_msg_commit` already answers "a builder is open" with it.
  ⚠️ The guard knowingly refuses two calls that were safe (an absent tag; a tag after every open
  group). The design note's v0.1 claim that no correct program loses anything was false and was
  withdrawn.
- **Every group/instance index dereference reachable from the C ABI is a defined refusal.** This is
  defence in depth after the guard above, and it is **not** a BREAKING change on its own.
- **`fixpp_msg_clone` refuses a failed dict-backed re-parse** instead of returning a silently
  dict-free clone. Rejected: **minting a new error code.** It returns `translate(parsed.error())`,
  whose cost is nothing, where a new enumerator re-baselines the freeze and the ABI history.
  Rejected too: `FIXPP_ERR_DICT_OOM` for the out-of-memory route, whose name scopes it to dictionary
  load. The exception boundary is **nested**: an inner `bad_alloc` gives `FIXPP_ERR_CAPI_CONFIG_INVALID`
  and an outer `catch (...)` gives a fatal log and `abort`. ⭐ **Clone stays a steady-state symbol.**
  `[2i §5.2]`'s construction-time whitelist was **not** amended. The defect was the old blanket
  catch's *width*, not its code.
- **`fixpp_session_config_set_comp_ids` / `_set_begin_string` refuse a byte `< 0x20` or `'='`**
  (`src/capi/config.cpp`). They use the same predicate as `Session::open`; see
  [`session.md`](./session.md) for why it is one function and why it is policy, not grammar.

All three changed a call that used to succeed, so under `[const §X.7]` they are BREAKING, as with
1.6. The C++ track (the reify factory, `Session::open`) moves with them but is not ABI.

⚠️ **Superseded in part (fixpp#495/#493):** `fixpp_msg_clone` of a `Session`-dispatched view (and of
a clone) now SHARES the source's membership table instead of copying it, and re-parses under the
source's `OffsetTable::Config`, so the raised-cap refusal described above no longer occurs for a
source whose own build succeeded (`L-458-2` resolved). See `.specify/495-493-486-dict-reify-copy.md`.
Frozen 090 records that still describe that refusal, flagged here and not edited (frozen `specs/`
are not rewritten): `specs/090-capi-refusals/contracts/msg-clone.md` §4 and `data-model.md` §4.1
(the `wire_offset_table_full` "raised-cap route" row), `quickstart.md` V5, `spec.md` User Story 3's
*Independent Test*, and `tasks.md` US3 / T047 all describe a source parsed at a raised
`max_offset_entries` making a dict-backed `fixpp_msg_clone` return `FIXPP_ERR_WIRE_LIMIT_EXCEEDED`.
Since #493 that clone succeeds under the source's own caps:
`.specify/495-493-486-dict-reify-copy.md` §4 and T-3. The code still comes back for a source whose
own build failed at the default cap (T-6).

## C-ABI 1.8: the dictionary loader stops using the host's default resource (fixpp#495 D-5)

`fixpp_dict_load_from_xml` (`src/capi/dictionary.cpp`) allocates the Dictionary from
`std::pmr::new_delete_resource()`, not the default resource installed at load. Why: a C host may
replace, destroy or never make thread-safe the default resource while a dictionary it loaded is still
alive — held for the process lifetime by a retained session shell, or destroyed on another thread.
BREAKING under `[const §X.7]` because `dict.h` documents the resource and a host with a counting
default resource observes the difference (`B-495-3`). Rejected: leaving it and documenting the hazard;
it was closed together with D-4 (owner ruling R-D). The library version is not bumped (R-F).

## C-ABI 1.9: component/group-only Length+Data pairs, and the Logon refusal (091, fixpp#418)

Why BREAKING: 091's loader fix (FR-017) reaches user-loaded dictionaries. A custom pair declared
adjacently only inside a `<component>` or `<group>` becomes a dictionary pair, so a
`fixpp_msg_commit` that returned `FIXPP_ERR_OK` now returns `FIXPP_ERR_WIRE_CONFORMANCE`. The owner
accepted a breaking MINOR at Gate A round 3. Rejected: a walk that marks only standard-table pairs,
which would leave the loader's answer wrong for the dictionary the user wrote. FR-020 widened the
break: `interpret_logon` now refuses a Logon with a malformed paired count, standard pairs included,
so the calls that depend on the session having logged on change too.

⭐ **The population is derived, not listed by example.** FR-019 runs research.md R-11's *C-ABI 1.9
population recipe* over every export. `specs/091-data-field-bytes/data-model.md` Appendix A classifies
each export as BREAKING, ADDITIVE or UNCHANGED, and its Symbol column must equal
`tests/abi/golden/fixpp_capi_symbols.txt` (the diff recipe is in the appendix). The BREAKING set has
three kinds of carrier:
- **Declaration notes:** `fixpp_dict_load_from_xml` (`dict.h`, the root cause); `fixpp_msg_commit`,
  `fixpp_msg_set_data` and `fixpp_entry_set_data` (`message.h`); `fixpp_session_send`,
  `fixpp_session_register_callback` and `fixpp_session_register_send_callback` (`session.h`). The
  FR-020 handshake observers carry their own clause in `session.h`: `fixpp_session_is_established`,
  `fixpp_session_close`, `fixpp_session_send`, and the two callback registrations.
- **One reader paragraph**, in `message.h`'s accessor preamble, not a marker per reader. It covers the
  inbound readers (`fixpp_msg_get_*`, `fixpp_msg_has_tag`, `fixpp_msg_version`,
  `fixpp_msg_get_msg_type`, `fixpp_msg_field_count`, `fixpp_msg_field_at`, `fixpp_msg_get_group`,
  `fixpp_group_get_field_*`, `fixpp_group_get_nested_group`) over the inbound, clone and toApp views.
- **FR-021, a separate cause (fixpp#506):** `fixpp_msg_commit` now checks a group's count field with
  an empty value, as `body_builder::commit` does, so a group whose count tag is a pair half no longer
  commits when its count digits complete the pair. It carries its own clause on `fixpp_msg_commit` in
  `message.h` and a sentence in `version.h`'s 1.9 history. Every other export is unchanged for it:
  the group-begin calls and setters return what they did, and `fixpp_session_send` never runs the
  commit check.
- **No carrying declaration**, recorded in `version.h`'s 1.9 history: replay gap-fills a stored
  pre-1.9 frame with such a malformed pair, and the session's header and Logon scans read such a Data
  by count.

The widenings (a failure turned into a success) are ADDITIVE and carry no marker; B&L `B-091-4` lists
them with the BREAKING effects. No symbol, signature or error code changed. Re-derive the population
by re-running R-11's recipe at the head you are reading, and read `grep -n '1\.9' include/fix/c_api/*.h`
for what each header now declares.

## C-ABI 1.10: unparseable inbound frames and the inbound seqnum bound (092, fixpp#507)

**Why a bump at all.** Research R-8's round-0 position was "no bump": the receive callback was
already not invoked for such a frame. The owner overruled it at Gate A round 1. A Logon with a
malformed tag, accepted before, is now refused through the same path as 091 FR-020's malformed
count, and that is observable through the session-state calls. So 1.10 is declared BREAKING under
`[const §X.7]`, following 1.9's precedent.

The ruling behind it (revising #423's row 4) and the session-side alternatives are on
[`inbound-message-path`](./inbound-message-path.md). What follows is the half the headers do not
state.

- **The population was derived, not listed.** T020 ran 091's R-11 recipe with 092 as its input.
  Where R-8's own table disagreed with the recipe, the recipe won, because it was read against
  code. It found effects R-8 had missed and one it had backwards. A malformed **tag** before 34 was
  advanced and skipped before 092, not disconnected. Under 092 it is disregarded without an advance,
  and a peer that replays the same bytes ends the session (`L-092-1`). That is BREAKING, not
  additive. A mismatch after the header in a frame whose third field is not 35 was ruled the same
  way after T024.
- **The boundary, as a condition.** An effect is BREAKING when a frame **was accepted and advanced**
  (or a session established or continued) and now ends the session or is refused. Where the frame
  used to disconnect, the change is a widening, recorded in `version.h`'s 1.10 history with no
  marker.
- **Carriers.** `fixpp_session_close` carries only the Logon refusal: for every other effect it
  returns OK either way, through the ever-established latch. `fixpp_session_is_established`,
  `fixpp_session_send` and the two callback registrations carry the rest. That includes a faulty
  SequenceReset during resend recovery, the liveness change, the late-site close and FR-019's
  seqnum_max close.
- **The 1.9 sentence on `fixpp_session_register_callback`** ("dropped as a parse error, silently …
  no Reject") was rewritten inside the 1.10 clause, not deleted. The 1.9 delivered-then-dropped
  record stays; only the outcome changes, to a Reject or a disregard, by row.
- **No error code.** The validator's two new C++ errors coalesce to an existing C code; see
  [`errors`](./errors.md). `error.h` has no list of coalesced errors to update.
- **FR-019, the inbound seqnum bound, rides on 1.10.** An inbound message that would advance
  NextNumIn past its maximum used to wrap it to 0; now the session ends. It is declared on the same
  observers.

**Rejected: C witnesses for every effect.** The BREAKING effects without C cells rely on the C++
session cells, because the C observers read the FSM through the thin `src/capi` layer. Which
effects have C cells is stated in `L-092-12`. 091 declared 1.9 the same way.

Re-derive: `grep -n '1\.10' include/fix/c_api/*.h`, and re-run R-11's recipe at the head you are
reading.

⚠️ **Amended in place by 1.11 (093):** the 1.10 Logon sentence (a malformed-tag Logon "is now
refused") and the 1.10 bullet on a frame the session "cannot parse for dispatch" are false for some
frames since 093, and are amended at every site in `session.h`, marked 1.11. So is 1.9's FR-020
sentence (a malformed Length+Data count), at its five sites and in `version.h`'s 1.9 entry.

⚠️ **Amended in place by 1.12 (fixpp#537):** "a peer that replays the same bytes ends the session"
above described the trace in which the peer's next new message, too high while the resend was
outstanding, ended the session silently. Since 1.12 that message is ignored, and the session ends as
a gap the peer does not fill ends: with a Logout at the deadline for a peer that keeps sending and
answers TestRequests, silently at the grace check for one that answers nothing, and not at all with
HeartBtInt ≤ 0 or for a peer that sends only frames that move nothing (`L-092-1`, `B-537-2`,
`L-537-1`). ⚠️ **Since 1.17 (103) that last case ends too:** every frame that does not advance
NextNumIn is checked against the deadline (`B-537-2`, amended), and `L-537-1` is closed. The 1.10 bullets that ended "the session ends at the peer's next new message that is not
a Heartbeat" are amended at their sites in `session.h`, marked 1.12.

## C-ABI 1.11: how the session frames inbound bytes (093, fixpp#514, #515, #516)

One MINOR bump, declared BREAKING (`[const §X.7]`), plus two additions:
`fixpp_session_config_set_logon_timeout_ms` and `fixpp_session_garbled_frame_count`. The behaviour is
on [`inbound-message-path`](./inbound-message-path.md) and B&L `B-093-14`; what follows is the half
the headers do not state (contract C-7, plan OD-27).

- **The observer set is derived from the 1.10 entry, not listed afresh.** A change that keeps a
  session up that used to end, or ends one that used to stay up, changes the result of each call
  1.10 names. So every BREAKING row is marked on each of them, unless a row writes a
  result-based reason to leave one out. ⚠️ This differs from 1.10's carrier split above, where
  `fixpp_session_close` carried only the Logon refusal.
- **Amend in place, mark with the new MINOR.** Where 093 falsifies a sentence an earlier MINOR put in a
  clause, the sentence is amended where it stands and marked 1.11, not deleted or contradicted in a
  new clause. Contract C-7 named only the 1.10 text; the 1.9 FR-020 sentence was found falsified the
  same way at implementation and amended too.
- **What is not BREAKING.** The 383 range refusal and the zero-timeout refusal in C++ are not C-ABI
  (C cannot set 383, and the C setter refuses zero itself). #523 and #524 follow B-518-1's owner
  ruling that the old outcomes were the defect.
- **No carrier for `open()`'s allocation failure** (OD-27). `Session::open()` runs in the engine's role
  loops, not on `fixpp_session_open`'s path, so a C caller sees only a session never published
  (`L-093-18`). Rejected: a carrier, which would be a C-ABI change outside C-7.
- **C witnesses, clause by clause.** A C-ABI effect witnessed only through C++ is unwitnessed (the
  091/092 lesson). Phase 8 added a C cell for every clause it could reach; the clauses that need a
  state or a configuration C cannot produce are disclosed as `L-093-19`, not claimed. Rejected: a
  test seam to reach them.
- **Python:** the setter is picked up automatically; the getter needs a `uint64_t` OUTPUT typemap and
  a GIL-table row, and the import-surface golden gains both names (OD-27). The `uint64_t` mapping
  differs between LP64 and Windows, so it is witnessed only on the wheel lanes.

Re-derive: `grep -n '1\.11' include/fix/c_api/*.h`.

## C-ABI 1.12: recovery and liveness (fixpp#536, #537, #538)

One MINOR bump, declared BREAKING (`[const §X.7]`), with no symbol, signature or error code added. The
design is `.specify/536-537-538-recovery-liveness.md` §6.2 (D-ABI-1, ruling R-8); the user-facing row
is B&L `B-537-5`. What follows is the half the headers do not state.

- **Why BREAKING.** fixpp#537 changes documented results: the 1.10 bullets said the session ends at
  the peer's next new message, and a second too-high frame is now ignored, with a deadline on the gap.
  The #536 and #538 effects are corrections that no document specified, so taken alone they are
  additive under `[const §X.7]`'s last sentence; they are declared in 1.12 because R-8 declares the
  entry as a whole ("#536 and #538 are declared too, as the precedent did").
- **The observer set is 1.10's, as for 1.11.** `fixpp_session_is_established`, `fixpp_session_close`,
  `fixpp_session_send` and the two callback registrations; each carries its 1.12 clause.
- **A C-ABI witness per effect, not per decision or per table row** (R-8, the note's reading). Each
  witness in `tests/capi/recovery_liveness_capi_witness_test.cpp` has a mutant, the edit that turns it
  RED; the deadline has one witness per exit of the Active arm a C session can reach.
- **Effects with no witness, each with its reason.** The store read failure of `B-538-2` has no reach:
  a C session runs on `MemoryStoreFactory` (`src/capi/config.cpp`), whose reads cannot fail that way.
  The deadline's exit at the validate gate needs a gate a C session cannot turn on, and its exit at a
  Reset-mode SequenceReset that `fromAdmin` rejects needs an application that overrides `fromAdmin`,
  which the C ABI's does not. Their C++ cells stand.
- **The rows for a cancellation inside the session (note §9 and §10) add no clause.** Each is recorded
  in `version.h`'s 1.12 entry as an effect with no carrying declaration: the order of
  `fixpp_session_is_established` against the peer's end of stream during `fixpp_engine_stop` changes,
  which no declaration specifies (a change of output the documentation leaves unspecified); the other
  effects are not reached by a C caller as shipped, because a C session's store lock does not queue
  and `fixpp_session_send` and `fixpp_session_close` spawn with a token that has no cancellation slot.
  The reach was read. The one route that could reach a cancelled store call through C, the graceful
  Logout's store call under the close's race with its grace timer, was run by a step that would have
  sent the design back; it did not fire.
- **The heartbeat interval.** The deadline's sentence begins "with a heartbeat interval set", and an
  interval of 0 turns it off. A session whose interval was never set runs at the session's default
  interval and has the deadline (the cells `GapDeadlineIntervalNeverSet.*` and
  `Capi537Witness.IntervalNeverSet_*`). **Rejected:** a clause on
  `fixpp_session_config_set_heartbeat_seconds` (Codex's round-2 C-3); the note's `## Gate A` gives the
  precedent.
- **No merge-order condition on the number.** Batch B41 had declared a C-ABI change of its own and
  withdrew it, so 1.12 is this batch's alone.
- **Python.** The binding's version constants come from a generated file that an incremental build
  does not regenerate when a header it includes changes (fixpp#600); read the constants from a tree
  whose wrapper was regenerated after the last C-ABI header change.

Re-derive: `grep -n '1\.12' include/fix/c_api/*.h`.

## C-ABI 1.13: a dictionary loaded with a dialect overlay (098)

One MINOR bump, **additive**: one function, `fixpp_dict_load_from_xml_with_overlay(base_path,
overlay_path, &out_dict)` in `include/fix/c_api/dict.h`, over `dict::load_any_with_overlay`. No error
code is minted. The user-facing row is B&L `B-098-6`; what follows is the half the header does not
state.

- **Why its codes differ from its sibling's.** `fixpp_dict_load_from_xml` keeps mapping every failure
  to `FIXPP_ERR_CAPI_CONFIG_INVALID`: spec FR-001 leaves the existing load paths unchanged. The new
  call uses the DICT family because those codes say what failed. All three were already defined, so
  no code is minted; the call is the first producer of `FIXPP_ERR_DICT_LIMIT_EXCEEDED` (research R-6).
  The mapping is one function in R-6's catch order (`dict_overlay_error_code`,
  `src/capi/dictionary.cpp`): limit, then `bad_alloc`, then any other exception.
- **Code only, no detail (owner ruling, 2026-11-01).** The element or cap the C++ `what()` names does
  not cross the ABI. **Rejected for 098:** an error-detail channel; it is the follow-up fixpp#649.
- **Not offered:** `unresolved_group_policy`, the string form and a memory resource (research R-12).
  The handle's ownership is the sibling's; a handle the caller left in `*out_dict` is overwritten, not
  released.
- **Python.** SWIG generates `fixpp.dict_load_from_xml_with_overlay`; its GIL row is `hold`, for
  `dict_load_from_xml`'s reason. All three DICT codes raise `ValidatorError`, told apart by `.code`.
  `fixpp_oo.Dictionary` is not extended.
- **Gate files.** `tools/capi_freeze.sha256` is refreshed for the headers that moved (`dict.h`, `version.h`); the
  occupancy and error-code history files are unchanged because no code is minted. Derive the set of
  gate files with `git grep -l -e 'include/fix/c_api' -- tools .github/workflows ci tests/abi`.

Re-derive: `grep -n '1\.13' include/fix/c_api/*.h`.

## C-ABI 1.14: FIXT from C, and `fixpp_msg_version` becomes the resolved version (099)

One MINOR bump, declared BREAKING (`[const §X.7]`; no public release yet, so MINOR), with three added symbols and added constants, no error code minted. The user-facing rows are B&L `B-099-26` to `B-099-28`; `specs/099-fixt-appl-version-validation/contracts/surface.md` and data-model E-8 hold the contract. What follows is the half the headers do not state.

- **Why BREAKING.** `[2c §5]` and `[2i §4.6]` always specified `{kind, session, application}`, and the shipped symbol returned BeginString and raw 1137, which meant an application message read `appl_ver_id` as null. The owner chose the binding text over the shipped one, with no separate getter (item 6).
- **What is not BREAKING, and why.** The registration refusal is reachable only through the new validation setter, and `fixpp_engine_start`'s new failure and wait need an entry with a default, which C could not set before this. So no other call that succeeded now fails.
- **Only `application` is stored.** `kind` and `session` are read in the getter from 35 and 8, so no session path gains a write. **Rejected:** a mapping call from wire value to constant (`dict.h`'s comment says none is added). `1137=9` is `FIXPP_APPL_VER_FIX50SP2`: wire values and constants do not coincide.
- **A refused config returns from `fixpp_session_open`, as `FIXPP_ERR_THREAD_CONFIG`.** A misleading name, kept because the mapping is frozen; every `invalid_session_config` cause shares it. No finer report is added. Nothing returns this cause from `fixpp_engine_start`: an `open()` failure in the role loops reaches nobody, which is why `Engine::register_session` runs the check at all (research R-2, R-11).
- **`fixpp_engine_create` copies the builder's dictionary list, it does not move it,** because `engine.h` promises the builder is untouched on failure. Only W-20's C arm can tell a copy from a move, since a version-mismatch failure returns before the copy.
- **The token is `thread-safe`.** `[2i §4.6]`'s `FIXPP_THREAD_SAFE` is that class, in the spelling `tools/check_capi_reentrancy.sh` counts. The session writes the byte before the callback, so no reader sees it change; an inbound handle still ends with the callback.
- **A limit found here:** a failed allocation inside `make_strand` during `fixpp_engine_create` is a null dereference inside asio (`L-660-1`, fixpp#660). W-20's sweep passes over that allocation size, and says so.
- ⚠️ **Superseded by 099:** `specs/051-c-abi-message-accessors/contracts/message-read.md` and that bundle's `spec.md`, `plan.md`, `research.md` and checklists, for `fixpp_msg_version`'s layout and its `requires-session-lock` class; frozen and not edited. Re-derive with `git grep -n 'fixpp_msg_version' -- specs/051-c-abi-message-accessors`. `.specify/2i-capi.md` and `.specify/api-contract.md` carry in-place `Updated (099-fixt-appl-version-validation)` notes.
- **Gate files.** Derive them as 098 did, with `git grep -l -e 'include/fix/c_api' -- tools .github/workflows ci tests/abi`.

Re-derive: `grep -n '1\.14' include/fix/c_api/*.h`.

## C-ABI 1.15: the two group getters answer by one ordered table (100, fixpp#647, #644, #541)

One MINOR bump, declared BREAKING (`[const §X.7]`), with no symbol and no error code added. The
user-facing row is B&L `B-100-1`; the contract is
`specs/100-wire-group-read-integrity/contracts/capi-group-getters.md`, whose table `message.h`'s
CA-010 block carries. What follows is the half the headers do not state.

- **One ordered table for both getters** (research D4): argument errors; absent → `TAG_NOT_FOUND`; a
  present, registered tag whose read could not complete → `WIRE_LIMIT_EXCEEDED`; present and not a
  group → `TYPE_MISMATCH`; registered with zero instances → `OK`/0 with a null cursor; n ≥ 1 → a
  cursor. It holds for both because a failed read means a present, registered tag (research D11), so
  the nested getter can test the status before its presence probe.
- **One code for "could not complete"**: `FIXPP_ERR_WIRE_LIMIT_EXCEEDED`, what the nested getter
  already returned and what the wire limits already map to; the cursor shell's `bad_alloc` is caught
  and returns it too, so no exception leaves either getter (`.specify/2i-capi.md` §5.2's 1.15
  amendment narrows the steady-state abort for these two only). **Rejected** (research D4
  "Alternatives"): an out-of-memory style code (the arena is a fixed per-message bound, not process
  memory, and the nested getter's shipped answer would change); separate tables per getter with
  "exhausted and absent nested is `WIRE_LIMIT_EXCEEDED`" (an ending 073 FR-007 forbids, and one that
  depends on residual arena bytes).
- **The session observers' 1.11 clause** ("a frame the session admits always parses for dispatch")
  is amended in place, marked 1.15, for a frame crafted against the index seed; that clause is
  witnessed through the C++ session only (`B-100-1`).
- ⚠️ **Superseded by 100 (`100-wire-group-read-integrity`):** the getter codes in
  `specs/051-c-abi-message-accessors/contracts/message-read.md` and that bundle's `spec.md`,
  `research.md`, `quickstart.md` and `tasks.md`, in
  `specs/065-cabi-nested-group-membership/contracts/cabi-nested-read.md` and that bundle, and in
  `specs/073-nested-read-arena-failloud/contracts/nested_slices_result.md`; frozen and not edited.
  Re-derive with `git grep -l -e 'fixpp_msg_get_group' -e 'fixpp_group_get_nested_group' -- 'specs/0*'`.
  `include/fix/c_api/message.h` is current; `.specify/2i-capi.md` §4.8, §5.2, §5.4 and §6.2 carry
  in-place 1.15 notes, so they are not flagged.
- Retired by 100: `L-093-17` (the cursor shells' missing catch), in the closed B&L file.

Re-derive: `grep -n '1\.15' include/fix/c_api/*.h`.

## C-ABI 1.19: behaviour only (106, fixpp#702, #703, #714, #717)

One MINOR bump, declared BREAKING (`[const §X.7]`), with no symbol, constant, type or error code added. The
user-facing row is B&L `B-106-6`; `specs/106-logon-guards-write-bounds/contracts/logon-guards-write-bounds-106.md`
C-6 holds the contract (research D7). This page does not record 1.16 to 1.18; `version.h`'s history entries do.
What follows is the half the headers do not state.

- **Why BREAKING with no surface change.** `[const §X.7]`'s definition is "sees a call it could already make fail or
  return a result other than the one documented": `fixpp_session_send` blocked at the give-up's close returns
  `FIXPP_ERR_CANCELLED` where it hung; `fixpp_session_is_established` turns false at that ending where it stayed
  true; and the frames a C session's peer receives at a Logon change (a refused Logon keeps NextNumIn).
- **What is not BREAKING, and why: the identity gates and close's return code.** No C setter installs a logon
  validator or adds a CompID binding, so a C acceptor's credentials always admit, and `FIXPP_SECURITY_TLS`'s
  `mtls_ca` policy is empty and refuses every identity on the base as at 106. So no C session reaches a gate that
  refuses a Logon the base let establish, and `fixpp_session_close`'s code is the base's (`/speckit-analyze` finding
  E1, ruled unreachable). The clause holds while
  `git grep -n -e compid_authorization_policy -e set_logon_validator -- src/capi include/fix/c_api` finds nothing; its
  known positive is the same grep over `src/config`. A C setter for either owes a C-ABI cell.
- **`session_write_timeout` maps to `FIXPP_ERR_TRANSPORT_IO`,** through `translate` in `src/capi/error.cpp`, though no
  C session can reach it (no C setter for `write_timeout_ms`). **Rejected** (research D5): `FIXPP_ERR_UNKNOWN`, the
  precedent of slots 73 and 74, because this code is returned by a call, the cut send, where 73 and 74 are carried
  only by a log record; `translate` is a total switch, so the code needs a mapping either way, and that mapping is
  what a C caller would meet should a setter appear.
- **No C setter, no C TOML entry** for `write_timeout_ms` and the two handshake keys (FR-012, FR-013a): a C engine
  builds a default `EngineConfig` (`src/capi/engine.cpp`), so it keeps 1500 ms and 30 000 ms, with the write limit
  off (owner ruling, `[const §IV]`).
- The two callback registrations' clauses are unchanged: 106 changes which admin frames a Logon arm writes and when
  an ending comes, not which application messages are delivered or originated; no C callback carries `onLogout`.

Re-derive: `grep -n '1\.19' include/fix/c_api/*.h`.

## C-ABI 1.20: behaviour only (W2, fixpp#665, #666, #667, #686)

One MINOR bump, declared BREAKING (`[const §X.7]`), with no symbol, constant, type or error code added. The
user-facing rows are B&L `B-665-1`, `B-665-2`, `B-666-1`, `B-667-1` and `B-686-1`; the design is
`.specify/665-736-group-context.md` §8. The minor is the next one after `origin/main`'s: 108 was planned to merge
first at 1.20 and W2 at 1.21, and whichever merges second takes the next number (R-W2-5, R-W2-33), so re-read
`version.h` after every `git merge origin/main`. What follows is the half the headers do not state.

- **Why BREAKING with no surface change.** The two dictionary loads refuse custom dictionaries they loaded (a
  definition clash at one key; a nested delimiter equal to any enclosing group's), a validating session Rejects a
  count tag at a root that does not declare it where it walked it as a group, and the nested group getter can answer
  `FIXPP_ERR_WIRE_LIMIT_EXCEEDED` where it answered `FIXPP_ERR_OK` under the root's caps.
- **The writers move too, with no line of `src/capi` logic changed** (Gate B round 1, O-1; R-W2-57). `fixpp_msg_commit`'s
  grammar check and `fixpp_entry_set_data` ask `table_view::group_first_field_exact`, and D-665-1 gives its store a key per
  occurrence. Where `B-665-1`'s shared-tag condition holds (custom dictionaries only), a group at an occurrence whose
  entry was missing commits where it was refused, and its Data delimiter is refused at the setter where it was accepted.
  The lesson, in two halves: declare a store change for every reader of the store (note §0 recipe 9), not for the layer
  the issue named; and state the condition from the keys whose content moved (recipe 10), not from the issue's shapes
  (Gate B round 2, O-6; R-W2-59: a member two groups share moves an entry with every count tag declared once).
- **Each declaration carries its own mark** (analyze D1): `dict.h`'s two loads, `session.h`'s validation clause,
  `message.h`'s CA-010 block, `fixpp_msg_commit` and `fixpp_entry_set_data`, not only `version.h`.
- **What is not in the C-ABI entry:** the FIXT envelope route keeps every verdict step 2b covers (R-W2-16), and the
  six-argument `nested_group_slices` (D-668-1) and the shared empty view (D-736-1) are C++ surfaces; the C getters
  reach the nested cache through the four-argument overload with the cursor's own context.
- **Gate files.** `tools/capi_freeze.sha256` is refreshed for the headers that moved (`dict.h`, `message.h`,
  `session.h`, `version.h`; R-W2-51); the occupancy and error-code history files are unchanged because no code is
  minted. Any later edit to one of those headers refreshes its line again. `tools/check_capi_freeze.sh` runs in
  `tier1.yml`'s `python-wheel-build` job, not in `check-layers`, so run it by hand on every C header edit.

Re-derive: `grep -n '1\.20' include/fix/c_api/*.h`.

## C-ABI 1.21: behaviour only (108, fixpp#612, #684, #694, #738)

One MINOR bump, declared BREAKING (`[const §X.7]`), with no symbol, constant, type or error code added. The
user-facing row is B&L `B-108-4`; `specs/108-inbound-refusal-reasons/` research D15 and contract C-8.2 hold the
decision. W2 took 1.20 and 108 merged it, so 108's number moved from the planned 1.20 (S-R82). What follows is the half
the headers do not state.

- **Why BREAKING with no surface change.** `[const §X.7]`'s definition is "sees a call it could already make fail or
  return a result other than the one documented". `fixpp_session_is_established` reads true during the wait after an
  identity Logout, where it read false at the frame, and the receive callback of a session without validation no longer
  gets a message with an empty value. 107's test (bump only if a C function returns differently) is met by those two.
- **The clauses are derived from the arms that changed, not from the contract's list of observers** (S-R83 (5), the lesson
  of W2's Gate B above). Reading each changed arm of `session.cpp` for what a C call returns found the validation setter,
  the Logon that no longer establishes, and with it close's lifecycle code; the contract named none of them.
- **What a C session cannot reach.** `CapiApplication` overrides no `fromAdmin` and no `toAdmin`, so no veto and no
  admin frame, a Reject or a Logout the session writes included, is seen by a C callback. Every C engine installs a
  `CapiApplication`, so the no-Application answers (373=11, BusinessMessageReject 380=3, 99 on a 35=A) are C++ only.
  Re-derive: `git grep -nE 'fromAdmin|toAdmin' -- src/capi` (known positive: the same grep for `fromApp`).
- **The new `core::error` slot** `wire_field_value_empty` maps to `FIXPP_ERR_WIRE_CONFORMANCE` through `translate` in
  `src/capi/error.cpp`, though no C function returns it: the validator does, and a session answers it on the wire.
- **No C setter** for `session_status_on_too_low_logout` (C++ and TOML only, the `write_timeout_ms` precedent), so a C
  session runs with it off (research D12).
- **Gate files:** `tools/capi_freeze.sha256` is refreshed for `session.h` and `version.h`; the occupancy and error-code
  history files are unchanged because no code is minted.

Re-derive: `grep -n '1\.21' include/fix/c_api/*.h`.

## C-ABI 1.22: behaviour only (W3, fixpp#650, #676, #677, #763)

One MINOR bump, declared BREAKING (`[const §X.7]`), with no symbol, constant, type or error code added. The user-facing rows are
B&L `B-650-1` and `B-763-1`; the design is `.specify/650-676-677-loader-guards.md`. What follows is the half the headers do not
state.

- **Why BREAKING with no surface change.** The two dictionary loads refuse dictionaries they loaded, and return a code for ones that
  ended the process.
- **The plain load keeps one code for everything it refuses** (`FIXPP_ERR_CAPI_CONFIG_INVALID`); the overlay load tells a base past a
  limit (200) from an overlay that passes one (201), and gives 200 for a cycle, a width and a delimiter, whichever document brings them.
  The order of its tests decides which one a load with both faults returns, and the two base limits sit on different sides of the
  overlay's budget (the note's §2.1 table). A summary that says "the base first" is wrong for depth.
- **Python needs no edit:** the binding reads the minor from the header and maps the codes.
- **Gate files:** `tools/capi_freeze.sha256` is refreshed for `dict.h` and `version.h`; the occupancy and error-code history files are
  unchanged because no code is minted.

Re-derive: `grep -n '1\.22' include/fix/c_api/*.h`.

## C-ABI 1.23: the unreadable-number switch and the answered endings (109, fixpp#752, #753, #754, #781)

One added symbol, `fixpp_session_config_set_advance_on_unreadable_seqnum`; the rest is behaviour, declared BREAKING
(`[const §X.7]`). The user-facing row is B&L `B-109-5`; `specs/109-active-refusal-endings/` research D10 and contract C-8
and C-9 hold the decision. What follows is the half the headers do not state.

- **Why this switch has a C setter and its neighbours have none.** `session_status_on_too_low_logout`,
  `validate_sequence_numbers`, `redeliver_poss_dup` and `check_comp_id` are C++ and TOML only. This one's default changes
  the numbers of sessions that exist, and no C or Python route reaches `SessionConfig` or TOML, so without a setter a C
  session would have no way back (research D10). Not taken: an environment variable or an engine-wide setting.
- **The clauses are repeated, so an amendment is too.** The 1.10 and 1.12 bullets stand in every session call and callback
  that observes them. Re-derive the sentences a change makes false with contract C-9's two recipes, and read each hit.
- **What a C session cannot reach:** the no-Application answers, and a session with sequence validation off or possible
  duplicates redelivered (no C setter).

Re-derive: `grep -n '1\.23' include/fix/c_api/*.h`.

## ⚠️ What the ABI gate actually checks — and what it does not

`abi-golden.yml` runs on every PR and is an **`nm` symbol-set check**: a new or removed exported
`fixpp_*` function fails it. **It does not diff layout or types.**

It was an `abidiff` gate, and the reason it is not any more is worth carrying, because it is this
repo's signature failure mode:

> The release archive is built **without debug info**, so `abidiff` had nothing to compare and *"only
> ever reported the symbol set"* — the same check, dressed as a stronger one. Separately, the pinned
> libabigail asserts and core-dumps on debug-info-less archives. So the gate was replaced by the check
> it had silently degraded into, **honestly labelled**. The `abidiff` suppression/golden/baseline files
> are retained as the hook for the real thing.

⭐ **The consequence to hold onto: a green ABI gate proves the symbol set is unchanged. It does not
prove ABI compatibility.** Changing a struct passed by value, or a parameter's meaning, passes it.
Layout/type diffing is a deliberate, recorded gap — not an oversight, and not something to assume is
covered.

## Re-derive rather than trust this page

```bash
grep -n 'typedef struct' include/fix/c_api/handles.h        # the opaque handle catalogue
sed -n '25,60p' include/fix/c_api/version.h                  # the version contract, in its own words
cat src/capi/fixpp_capi.map                                  # what is actually exported
python3 tools/check_layers.py                                # the layering rule, executable
```

## Related

- [`errors.md`](./errors.md) — the error taxonomy and the MINOR-keyed downgrade this page's version
  decision exists to protect.
- [`plugin-factory-ownership.md`](./plugin-factory-ownership.md) — the C++ config surface behind the
  seam.
