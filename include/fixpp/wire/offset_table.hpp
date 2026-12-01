#pragma once
// SPDX-License-Identifier: AGPL-3.0-or-later
// include/fixpp/wire/offset_table.hpp
// [2b §4.4] OffsetTable + entry. Authority: .specify/2b-wire.md v0.2; shape
// oracle contracts/offset_table.hpp. Eager entry[] in document order +
// open-address overlay for O(1)-by-tag first-occurrence find;
// lazy group sub-index on first group(no_tag). All storage from the captured
// per-message memory_resource. DoS caps: wire_offset_table_full (>4096 occ, or
// an overlay build over its per-build probe budget, 100 research D1),
// wire_tag_out_of_range, wire_group_too_large — bounded memory, no
// unbounded growth ([2b §1.2]).
// 100-wire-group-read-integrity: the group read results carry a
// `group_read_status` and an `is_group` flag (research D3, D5), superseding
// 073's `alloc_failed` field of `nested_slices_result` and `group_slices_result`.

#include <array>
#include <cstddef>
#include <cstdint>
#include <fixpp/core/error.hpp>
#include <memory_resource>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

#include "dict_hooks.hpp"  // fixpp::wire::dict_hooks (fixpp#426)
#include "framer.hpp"
#include "view.hpp"  // group_slice (mr-backed group instance slices)

namespace fixpp::session::detail {
struct parse_capacity;  // src/session/parse_capacity.hpp (093), a friend below
}  // namespace fixpp::session::detail

namespace fixpp::wire {

inline constexpr std::size_t default_max_offset_entries = 4096;  // occ space
inline constexpr std::size_t default_max_group_entries_per_instance = 4096;

// 063 T004/T006: the context-scoped membership key (msg_type + bounded
// parent-no_tag path) — full definition lives in group_view.hpp (data-model.md
// §"GroupMembership"/§"entry_context"). Forward-declared here: the typedef and
// method signatures below only need `group_context const&` (reference
// parameter — complete type not required for a declaration), and completing it
// here would require including group_view.hpp, which itself includes THIS
// header — a cycle the file's one-directional include edge (see
// group_view.hpp's own 062 T002 include-edge note) must not acquire. OffsetTable stores the
// constituent fields raw (never a `group_context` member by value) for the same reason; the .cpp
// includes group_view.hpp for the complete type where it is actually constructed/consumed.
struct group_context;

// 100 (data-model `group_read_status`, research D5): why a group read did not
// complete. A read ends at its first failure, so it carries exactly one status.
//   ok             — the read completed (a group with its instances, a group with
//                    zero instances, a not-a-group answer, or an absent tag);
//   alloc_failed   — a `bad_alloc` was caught while reading;
//   limit_exceeded — a group wire limit stopped the read.
enum class group_read_status : std::uint8_t { ok, alloc_failed, limit_exceeded };

// 073 T002: status-bearing return of both `nested_group_slices` overloads
// (data-model.md §"nested_slices_result"; contracts/nested_slices_result.md).
// `status == group_read_status::alloc_failed` reports a sub-view allocation that
// failed via any of THREE origins (research.md §D2, extended per
// feedback_status_origin_must_cover_all_alloc_catch_sites): (a) the
// sub-OffsetTable shell allocation failed (`build_nested_subview` -> nullptr),
// (b) the sub-table built non-null but its own `group_slices_status()` caught
// `bad_alloc` during slice materialization, or (c) the sub-table built
// non-null but its OWN internal `build()` degraded on bad_alloc
// (`status_ = out_of_memory`, OffsetTable::build()'s catch(bad_alloc) arm) — a noexcept ctor
// degrade that never returns nullptr, so `nested_group_slices` must check
// `table->build_status()` explicitly at both resolution exits (mode (c) is
// otherwise silently indistinguishable from a legitimately absent/count-0
// group, since a degraded table's `group()` call returns without throwing).
// Trivially copyable (span + status + flag) — zero-alloc wire-read discipline
// preserved.
// 100: `status` replaces 073's `bool alloc_failed` (`alloc_failed == true` is
// `status == group_read_status::alloc_failed`); `is_group` reports whether the
// read established the tag as a group (data-model `nested_slices_result`). Mode (c)
// also reports a sub-build that failed with `wire_offset_table_full`, as
// `limit_exceeded` (research D7); a cache row that did not fit is a mode-(a)
// failure (research D10); and a failure is reported only for a tag present in the
// instance slice and registered in the call's context, otherwise the read answers
// `ok` and not a group (research D11).
struct nested_slices_result {
    std::span<group_slice const> slices;
    group_read_status status = group_read_status::ok;
    bool is_group = false;
};
static_assert(std::is_trivially_copyable_v<nested_slices_result>);

// 073 T002: status-bearing form of `OffsetTable::group_slices`, returned by
// `group_slices_status` (research.md §D2 mode (b), FR-002 originate-at-failure).
// The public `group_slices(no_tag)` stays a span-returning one-line wrapper that
// drops `status` and `is_group`, so a reader that must tell a failed, an empty and
// a not-a-group read apart calls `group_slices_status` (100, research D3). The
// wrapper's callers: `command grep -rnE '\.group_slices\(' include src tools`.
// 100: `status` and `is_group` as in `nested_slices_result` above
// (data-model `group_slices_result`).
struct group_slices_result {
    std::span<group_slice const> slices;
    group_read_status status = group_read_status::ok;
    bool is_group = false;
};
static_assert(std::is_trivially_copyable_v<group_slices_result>);

class OffsetTable {
public:
    // fixpp#426: the loose (opaque_dict, group_member_fn, group_delim_fn)
    // triple that used to live here is now `wire::dict_hooks`, so a table can
    // no longer be handed a membership oracle from one dictionary and a
    // delimiter oracle from another (brain/components/wire.md, "the DELIMITER
    // oracle (#384)" — the mismatched-pairing sibling that closes).

    // Caller-tunable DoS caps (FR-015 / [2b §1.2] "configurable").
    // Defaults match the module-level inline constexpr above.
    struct Config {
        std::size_t max_offset_entries = default_max_offset_entries;
        std::size_t max_group_entries_per_instance = default_max_group_entries_per_instance;
    };

    struct entry {
        // Members ordered offset/length first so the struct packs to exactly
        // 12 bytes with alignof 4 (the [2b §4.4] invariant). The shape-oracle
        // extract lists them tag-first; member order in an extract is
        // non-binding — the named set + sizeof==12/alignof==4 are.
        std::uint32_t offset;            // value offset into the frame
        std::uint32_t length;            // value length (after '=', pre-SOH)
        std::uint16_t tag;               // 0..65535 ([2b §1.2])
        std::uint16_t group_index_link;  // 0 = top-level
    };
    static_assert(sizeof(entry) == 12);
    static_assert(alignof(entry) == 4);

    // A default-constructed table is empty and reports every field absent
    // (status_ = ok, no entries/overlay -> find() = wire_required_field_
    // missing). Required so a default MessageView<Index>{} is well-formed —
    // the 2b cutover's dict::reify kEmpty sentinel + the seam #18
    // flyweight_shape_test default-construct it (T028).
    OffsetTable() = default;

    // 389: COPY IS DELETED, and the deletion is the INSTRUMENT as much as the
    // fix. `group_index_` rows hold RAW `group_slice const*` into THIS table's
    // arena, so an implicit copy would alias the SOURCE's arena and dangle when
    // it dies -- a lifetime coupling the pre-389 `std::pmr::vector` member did
    // not have (it carried its own buffer). No in-tree caller copies an
    // OffsetTable (`fixpp_msg_clone` rebuilds over its own frame), and deleting
    // the copy is what MEASURES that rather than asserting it: any future copy
    // site is now a compile error instead of a silent dangling read.
    // Move stays available and is explicitly defaulted, since declaring the
    // copy operations would otherwise suppress the implicit moves.
    OffsetTable(OffsetTable const&) = delete;
    OffsetTable& operator=(OffsetTable const&) = delete;
    OffsetTable(OffsetTable&&) noexcept = default;
    OffsetTable& operator=(OffsetTable&&) noexcept = default;

    // Eagerly scans the frame's tag=value<SOH> stream into mr-backed
    // storage. On a DoS-cap breach the table is left empty and the breach
    // is reported by find()/build_status(). Likewise, if `mr` throws
    // bad_alloc mid-build it degrades the SAME way (empty table, status_ =
    // out_of_memory) — a noexcept ctor must not let bad_alloc escape and
    // std::terminate (004 T059 / Codex adversarial review).
    // The Config overload threads FR-015 / [2b §1.2] caller-tunable caps.
    OffsetTable(frame_view const& frame [[clang::lifetimebound]],
                std::pmr::memory_resource* mr [[clang::lifetimebound]]) noexcept;

    // 384 (C-8.4 row 1) / fixpp#426: `hooks` has NO default. It used to be
    // three separate parameters, the last of which (`group_delim_fn`) had no
    // default itself so a caller building a table carrying a dictionary AND a
    // membership predicate could not omit the delimiter oracle — the
    // half-threaded shape whose splitter behaviour C-8.4 row 1 justified for a
    // case (`opaque_dict == nullptr`) that #220 made unreachable. Passing an
    // explicit `dict_hooks::none()` is still supported and still takes the
    // wire-derived split; what is gone is doing it by omission. See C-8.4 and
    // `group_slices_status()`.
    OffsetTable(frame_view const& frame [[clang::lifetimebound]],
                std::pmr::memory_resource* mr [[clang::lifetimebound]], dict_hooks hooks) noexcept;

    OffsetTable(frame_view const& frame [[clang::lifetimebound]],
                std::pmr::memory_resource* mr [[clang::lifetimebound]], Config cfg) noexcept;

    // 384 / fixpp#426: same no-default rule as the sibling ctor above.
    OffsetTable(frame_view const& frame [[clang::lifetimebound]],
                std::pmr::memory_resource* mr [[clang::lifetimebound]], Config cfg,
                dict_hooks hooks) noexcept;

    // 093-inbound-frame-dispositions (data-model E-3): as above, and the entries are
    // reserved once, up front, for `reserve_entries` fields (at most
    // cfg.max_offset_entries) instead of growing. A per-call hint: the table does not
    // store it, so a clone or reify that re-parses from config() reserves nothing. A
    // reserve the resource cannot serve degrades like any other allocation failure in
    // the build (build_status() = out_of_memory).
    OffsetTable(frame_view const& frame [[clang::lifetimebound]],
                std::pmr::memory_resource* mr [[clang::lifetimebound]], Config cfg,
                dict_hooks hooks, std::size_t reserve_entries) noexcept;

    // Non-RED build status (ok, or the wire_* cap/format error hit).
    [[nodiscard]] core::expected_t<void> build_status() const noexcept { return status_; }

    // fixpp#493 (`.specify/495-493-486-dict-reify-copy.md` §4): the caps this table
    // was built under. Every re-parse of a copy (clone, reify) passes its source's
    // `config()` so the copy keeps both a raised and a lowered cap.
    [[nodiscard]] Config config() const noexcept { return cfg_; }

    [[nodiscard]] core::expected_t<entry> find(
        std::uint16_t tag) const noexcept;  // first occurrence, O(1)

    [[nodiscard]] std::span<entry const> entries() const noexcept [[clang::lifetimebound]] {
        return {entries_.data(), entries_.size()};
    }
    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }

    // Lazily-built group sub-index spanning entries owned by the first
    // occurrence of `no_tag` (the count field).
    //
    // Dict-AWARE construction (Parser{dict} path — all production callers):
    //   Group extent is bounded by real dictionary membership: the group ends
    //   at the first entry whose tag the dict says is not a group member.
    //   This is the [2b §4.7]-conformant path (dictionary's first-field-of-
    //   group rule; cap = default_max_group_entries_per_instance).
    //
    // Dict-FREE construction (OffsetTable(frame, mr) / OffsetTable(frame, mr,
    //   Config), or any construction with a null group-membership predicate):
    //   group() DECLINES. It returns wire_required_field_missing for every
    //   no_tag — the same absent result the dict-aware path returns for a tag
    //   the dictionary does not know to be a group — so group_slices() yields
    //   an empty span and the C-ABI reports TYPE_MISMATCH (E-2 / CA-010-read).
    //   A repeating group is not a wire-recognisable structure: [2b §4.7]
    //   defines its boundary as the dictionary's first-field-of-group rule per
    //   [FIX50SP2 §3], so without a dictionary the boundary is UNDEFINED, not
    //   merely unavailable. Callers that need groups must construct through a
    //   dictionary (Parser{dict}).
    //
    //   This REPLACED a rest-of-message degradation (group_end =
    //   entries_.size()) that was carried as a [2b §4.7] deviation (D-I',
    //   .specify/decisions/004-wire-codec-completeness.md). That deviation is
    //   RETIRED, not re-waived: declining is conformant, because §4.7 says
    //   nothing about a path with no dictionary to consult. See fixpp#220 —
    //   the degradation absorbed trailing top-level fields into the last
    //   instance, which reached group_slices() and the typed group_view<GroupT>
    //   as a wrong extent, and let a tightened Config reject a valid frame.
    class group_index {
    public:
        group_index() = default;
        group_index(std::uint16_t no_tag, std::size_t first, std::size_t count) noexcept
            : no_tag_{no_tag}, first_{first}, count_{count} {}
        [[nodiscard]] std::uint16_t no_tag() const noexcept { return no_tag_; }
        [[nodiscard]] std::size_t first_entry() const noexcept { return first_; }
        [[nodiscard]] std::size_t entry_count() const noexcept { return count_; }

    private:
        std::uint16_t no_tag_ = 0;
        std::size_t first_ = 0;
        std::size_t count_ = 0;
    };

    [[nodiscard]] core::expected_t<group_index> group(std::uint16_t no_tag) const noexcept;  // lazy

    // 063 Defect B (T021): nesting-aware extent walk. Consumes the FULL byte
    // extent (all declared instances) of the group whose NumInGroup count
    // field sits at entries_ index `count_idx`, under membership context
    // `ctx` (the context in which THIS group's membership is registered).
    // Recurses into nested group counts (a member tag that itself heads a
    // group in-context) so a multi-entry nested group's repeated delimiter is
    // NOT mistaken for an outer-instance boundary (the pre-063 flat
    // `seen_in_instance` truncation bug). Approach A: reads each nested
    // group's DECLARED count and consumes exactly that many instances,
    // fail-closed (bounded by entries_.size(); declared-vs-actual mismatch is
    // the validator's job per plan.md). Alloc-free (stack-only index
    // recursion). On depth > kMaxGroupDepth or a per-level entry-cap breach,
    // sets `overflow = true` (caller returns err_group_too_large, T022).
    // Returns the entries_ index one-past the group's last field.
    [[nodiscard]] std::size_t consume_group_extent(std::size_t count_idx, group_context const& ctx,
                                                   std::uint8_t depth,
                                                   bool& overflow) const noexcept;

    // 063 T006: sets this table's stored context (msg_type + bounded
    // parent-no_tag path), read by group()'s membership predicate calls. The
    // ROOT table is seeded with `{msg_type, path=[]}` at `MessageView`
    // construction time (parser.hpp), before any group_slices() call this
    // parse; `MessageView::group<>()` re-applies the same root context
    // (idempotent) before its typed read. A NESTED sub-table is seeded once
    // by `build_nested_subview` at construction. Mutable/const like the
    // table's other lazily-set state (group_index_/nested_cache_) — safe to
    // call repeatedly with the SAME value within one parse (context is
    // constant per parse, FR-005).
    void set_group_context(group_context const& ctx) const noexcept;

    // 065 T003: public seed accessor for a C-ABI group cursor's OWN context
    // (its container path + its own no_tag) — `stored_group_context().pushed(
    // no_tag)` (the `stored_group_context()` private helper, out-of-line def next to it in
    // offset_table.cpp — `group_context` is only forward-declared above, so
    // an inline `.pushed()` body would not compile). Used by
    // `fixpp_msg_get_group` to seed the top-level cursor's `group_ctx`
    // (research Decision 2; data-model.md §Invariant).
    [[nodiscard]] group_context group_context_for(std::uint16_t no_tag) const noexcept;

    // Repeating-group instance slices for `no_tag`, in document order,
    // materialized once into this table's per-message mr arena (append-only,
    // reserved once → no reallocation), then cached per no_tag. The returned
    // span is valid for the message lifetime and is NOT clobbered by another
    // group's access — replaces the prior static thread_local
    // (zero-alloc-after-build, no cross-view aliasing). Empty span if the
    // group is absent or the table is RED.
    [[nodiscard]] std::span<group_slice const> group_slices(std::uint16_t no_tag) const noexcept
        [[clang::lifetimebound]];

    // 073 T002/T003: status-bearing form of group_slices() above
    // (data-model.md §"Internal group_slices_result"; research.md §D2 mode
    // (b), FR-002); see `group_slices_result` for who reads it. Sets
    // `status = group_read_status::alloc_failed` when the cache row or the slice
    // array does not fit, `limit_exceeded` when `group()` stops at a group wire
    // limit (100, research D5, D10), and `ok` on a warm cache hit or a completed
    // (possibly count-0) read. The public `group_slices()` above is unchanged and is a one-line
    // wrapper: `return group_slices_status(no_tag).slices;`.
    [[nodiscard]] group_slices_result group_slices_status(std::uint16_t no_tag) const noexcept
        [[clang::lifetimebound]];

    // [D5 deviation] Cross-layer getter: returns the memory_resource backing this
    // table's arena (the per-message PMR resource captured at construction time).
    // Used by the capi layer (fixpp_msg_get_group / fixpp_group_get_nested_group)
    // to allocate group cursor shells from the same dispatch-window arena as the
    // group_slices they reference, satisfying FR-002 / SC-003 (zero-global-heap
    // read path) — cursor reclaimed wholesale when the arena resets or destructs.
    [[nodiscard]] std::pmr::memory_resource* resource() const noexcept {
        return entries_.get_allocator().resource();
    }

    // [2b §4.7] 062 T006: single flat nested-subview cache, owned ONLY by
    // the ROOT OffsetTable (reached via entry_context.parent_cache_owner,
    // threaded UNCHANGED at every descent depth — nested sub-tables own no
    // cache of their own; data-model.md §"Nested sub-view cache", RC2/RC5,
    // INV-G3). Keyed by `(slice_data, hooks.opaque_dict(), nested_no_tag)` —
    // the BUNDLE identity is part of the key (fixpp#426, Gate B r9 R-1: without
    // it a warm hit served the FIRST caller's dictionary, silently) — where
    // `slice_data` is
    // the outer entry slice's globally-unique `data` pointer
    // (`outer_occurrence_id`), collision-free at every nesting depth because
    // every occurrence's slice is carved in place from the one parent frame
    // buffer. Build-once / fetch-cached, as the D-668-1 rule below lets a row
    // serve a call: on a first request for a given
    // `(slice_data, bundle, nested_no_tag)` key, builds a dict-aware sub-OffsetTable
    // over the slice via `build_nested_subview` (T005, RC1 — slice-scoped
    // `len+1`, the whole-frame `build()` guard and `group_slice.len` stay
    // UNCHANGED) and caches it in THIS table's own per-message arena; a
    // second distinct `nested_no_tag` over the SAME `slice_data` AND the SAME
    // bundle reuses the already-built sub-table when that rule lets its row
    // serve the call (one sub-OffsetTable indexes
    // every entry in the slice, so no rebuild is needed); a caller supplying a
    // DIFFERENT bundle over the same slice gets its own build, because the
    // split itself can differ — strictly fewer builds than
    // INV-G3's "at most one per key" bound while every call on a slice carries
    // one context. Repeat requests for the same KEY and context allocate zero
    // (the returned span is served from the sub-table's own already-cached
    // `group_slices()`). Empty span if the group is
    // absent, the slice is null, or the sub-build failed (degrade, never
    // throw/UB — mirrors `group_slices()`'s own degradation contract).
    // 063 T008: `ctx` is the calling entry's OWN context (its container path
    // + its own no_tag, e.g. {msg_type,[296],1} for a QuoteSet entry) — it is
    // seeded VERBATIM as the new/reused sub-table's stored context (no
    // further push here: the sub-table answers `group(nested_no_tag)`, whose
    // key is `(ctx, nested_no_tag)` — `nested_no_tag` is a separate argument,
    // not part of the stored path). W2 D-668-1 (fixpp#668): a cached row
    // serves a call by what it holds. A null row serves its exact
    // `(slice_data, bundle, nested_no_tag)` key in every context, and as the
    // first row for its slice and bundle it is the reuse candidate, so the
    // call builds. A row whose sub-table's build failed serves every
    // `nested_no_tag` and every `ctx` on its slice and bundle. A healthy row
    // serves a call only when `ctx` equals its sub-table's stored context
    // (`detail::same_group_context`); otherwise the call builds a sub-table
    // seeded with its own `ctx` and caches it in a row of its own.
    // fixpp#426: `hooks` replaces the separate (opaque_dict, group_member_fn)
    // pair this overload used to take. The prior shape let a caller pass a
    // membership oracle from one dictionary while this table's OWN
    // `group_delim_fn_` (a different dictionary's delimiter oracle) resolved
    // the split — the mismatched-pairing sibling
    // brain/components/wire.md records under "the DELIMITER oracle (#384)".
    // This overload no longer reads `group_delim_fn_` from `this` at all.
    [[nodiscard]] nested_slices_result nested_group_slices(
        std::byte const* slice_data [[clang::lifetimebound]], std::size_t slice_len,
        std::uint16_t nested_no_tag, dict_hooks hooks, detail::generation_token gen,
        group_context const& ctx) const noexcept [[clang::lifetimebound]];

    // 065 T004: convenience overload forwarding to the `nested_group_slices`
    // overload above using THIS table's own `hooks_` and a build-mode-safe
    // token (`token_for_nested_cache()`
    // `:private below` — `gen_` exists only `#ifndef NDEBUG`, so forwarding it
    // directly would not compile in release). The algorithm + cache
    // keying stay UNTOUCHED (FR-005). Out-of-line in offset_table.cpp (needs
    // the complete `group_context` type, only forward-declared here — same
    // rule as `group_context_for()` above). Used by the C-ABI nested read
    // (research Decision 4; data-model.md §Reused).
    [[nodiscard]] nested_slices_result nested_group_slices(std::byte const* slice_data
                                                           [[clang::lifetimebound]],
                                                           std::size_t slice_len,
                                                           std::uint16_t nested_no_tag,
                                                           group_context const& ctx) const noexcept
        [[clang::lifetimebound]];

private:
    [[nodiscard]] static std::size_t overlay_cap_for(std::size_t n) noexcept;
    // Shared build impl (every ctor); `reserve_entries` is 0 except through the
    // reserving ctor (093, data-model E-3).
    void build(frame_view const& frame, std::size_t reserve_entries = 0) noexcept;
    void check_alive() const noexcept;

    // 100 (T071 fix, one lookup per read): `group()`, which also writes the
    // registration resolver's answer for `(stored context, no_tag)` to `def`, so
    // `group_slices_status()` takes its delimiter from the same lookup. `def` is left
    // as given when the read declines before resolving.
    [[nodiscard]] core::expected_t<group_index> group_resolved(
        std::uint16_t no_tag, dict_hooks::group_resolution& def) const noexcept;
    // `consume_group_extent` with `def`, the definition of the group at `count_idx`
    // in `ctx`: its same-context membership tests read `def.members` when
    // `def.definition_known`, else ask the membership callback.
    [[nodiscard]] std::size_t consume_group_extent(std::size_t count_idx, group_context const& ctx,
                                                   dict_hooks::group_resolution const& def,
                                                   std::uint8_t depth,
                                                   bool& overflow) const noexcept;
    // Whether `tag` is a member of group `no_tag` in `ctx`, from `def` when it is
    // known, else from the membership callback.
    [[nodiscard]] bool is_group_member(dict_hooks::group_resolution const& def,
                                       group_context const& ctx, std::uint16_t no_tag,
                                       std::uint16_t tag) const noexcept;

    // 062 T005: dict-aware sub-view-over-slice builder. Placement-constructs
    // a sub-OffsetTable into `mr` (an arena-owned pointer; never freed
    // individually — reclaimed wholesale with the arena, same lifetime
    // contract as `group_index_`) over the slice-scoped `{data, len+1}`
    // bytes via the dict-aware ctor (`opaque_dict`/`group_member_fn`
    // threaded — MANDATORY, INV-G7; the dict-free fallback is never taken on
    // this path). RC1: the terminal SOH at `data+len` is provably already
    // present in the parent frame buffer (the slice is interior to a
    // well-formed, checksum-terminated frame in which every field is
    // SOH-terminated), so widening THIS build's input span by one byte lets
    // a counted Length+Data last field pass the UNCHANGED whole-frame
    // `build()` guard (its Length+Data carry-tag check) without relaxing it and
    // without widening the shared `group_slice.len`. Returns nullptr on
    // allocation failure (degrade, never throw).
    // 063 T008: `ctx` seeds the new sub-table's stored context (via
    // set_group_context) immediately after construction — see
    // nested_group_slices()'s doc comment above for what `ctx` means.
    // fixpp#426: `hooks` replaces the separate (opaque_dict, group_member_fn,
    // group_delim_fn) triple.
    // W2 D-667-1 (fixpp#667): `cfg` is the root's own `Config`; a sub-table is
    // built under the caps the root it indexes a slice of was built under.
    [[nodiscard]] static OffsetTable* build_nested_subview(std::byte const* data, std::size_t len,
                                                           std::pmr::memory_resource* mr,
                                                           Config cfg, dict_hooks hooks,
                                                           detail::generation_token gen,
                                                           group_context const& ctx) noexcept;

    // 063 T006: builds an actual `group_context` value from the raw fields
    // below (needs the complete type — defined in offset_table.cpp, which
    // includes group_view.hpp).
    [[nodiscard]] group_context stored_group_context() const noexcept;

    // 389: `group_slices_reserve_bound()` used to live here. It is DELETED, not
    // corrected — see the `group_span` comment below. PR #181's constraint that
    // motivated it (the loose `entries_.size()` reserve over-allocated ~3x and
    // exhausted the 16 KiB null-upstream arena on MSVC release) is now met more
    // tightly than any estimate could: each group allocates EXACTLY its own
    // slice count, strictly less than the old reservation whenever `declared`
    // exceeded the actual instance count. It is NOT <= the old reservation for
    // every input -- where the old bound was too small (the #389 defect), exact
    // allocation is necessarily larger than it; see B&L B-389-1.
    //
    // ⚠️ The exactness depends on the COUNT PASS in `group_slices_status()`,
    // which is load-bearing rather than an optimization: pushing into an
    // UNRESERVED vector backed by a monotonic arena strands every superseded
    // buffer, because such a resource never reuses one. That is the #181
    // exhaustion mode, re-entered. The magnitude is a RESULT and deliberately
    // not written here — it depends on the STL's vector growth factor (2x on
    // libstdc++, 1.5x on the MSVC release build #181 is actually about), so any
    // number would be platform-specific and would rot. To re-derive it,
    // replace the exact `allocate()` below with repeated `push_back` into an
    // unreserved vector -- i.e. delete the count pass -- and measure with
    // tests/support/pmr_allocation_tracking_resource.hpp against
    // `ArenaFit.NearCapHeadroomProbe`.

    static constexpr std::uint8_t kMaxGroupDepth =
        16;  // mirror emit_messages.cpp's `kMaxGroupDepth`

    std::byte const* frame_base_ = nullptr;  // for group_slice (ptr,len)
#ifndef NDEBUG
    detail::generation_token gen_{};
#endif

    // 065 T004: build-mode-safe token forward for the 4-arg
    // `nested_group_slices` convenience overload — `gen_` above exists only
    // `#ifndef NDEBUG`, so a release TU cannot name it directly.
    [[nodiscard]] detail::generation_token token_for_nested_cache() const noexcept {
#ifndef NDEBUG
        return gen_;
#else
        return {};
#endif
    }

    Config cfg_{};  // caller-tunable caps (FR-015 / [2b §1.2])
    // fixpp#426: replaces the separate opaque_dict_/group_member_fn_/
    // group_delim_fn_ triple — see the class-level `using` aliases above.
    dict_hooks hooks_{};
    // 063 T006: raw storage for the stored group_context (msg_type + bounded
    // parent-no_tag path). Stored as constituent fields, NOT a `group_context`
    // member by value — `group_context` is only forward-declared in this
    // header (see the forward-decl comment above); storing it by value would
    // need the complete type here, which would require including
    // group_view.hpp and cycle back to THIS header. Set via
    // set_group_context() (mutable — same lazy-const-method idiom as
    // group_index_/nested_cache_ below); default-empty on a table that never
    // calls it (dict-free ctors — `hooks_` has no membership oracle, so this
    // state is never read).
    mutable std::string_view group_ctx_msg_type_;
    mutable std::array<std::uint16_t, kMaxGroupDepth> group_ctx_parent_path_{};
    mutable std::uint8_t group_ctx_depth_ = 0;
    std::pmr::vector<entry> entries_;
    // Open-address overlay: slot value = index into entries_ + 1
    // (0 = empty). Holds the FIRST occurrence per tag.
    std::pmr::vector<std::uint32_t> overlay_;
    core::expected_t<void> status_;
    // Per-process overlay hash seed, snapshotted at build() and folded into
    // mix() by both build() and find() so the open-address slot for a tag is
    // unpredictable to a remote attacker — defeats the crafted-collision
    // false-absent (W-P3-2 / HashDoS). Per-TABLE cache (not a find()-hot magic
    // static). 0 on a default-constructed (never-built) table (unused: find()
    // returns absent before hashing when overlay_ is empty).
    std::uint32_t seed_ = 0;
    // Lazy mr-backed group slices, ONE EXACT-SIZED ARRAY PER `no_tag`.
    //
    // 389: this used to be a single shared `group_slices_` vector plus a
    // `{start, count}` index, reserved ONCE to an estimated upper bound so that
    // "no push_back ever reallocates — every span handed out stays valid". That
    // contract was FALSE: the estimator summed the wire's DECLARED counts while
    // the split loop is driven by the DICTIONARY delimiter under no cap, so on a
    // divergent context the pushes exceeded the reserve, the shared vector
    // reallocated, and every span already handed out for an EARLIER `no_tag`
    // dangled.
    //
    // ⭐ The structural point, which is why this is not merely a better bound:
    // the hazard was that N groups shared ONE growable array, so materializing
    // group B could move group A's spans. An estimator and a split loop in two
    // places had to agree FOREVER — and they stopped agreeing the moment 083
    // changed the loop. Per-group storage removes the agreement requirement
    // instead of restating it: the only vector that grows while group G is being
    // split is G's own, no span into it exists yet, and once G is materialized
    // its array is never appended to again. There is nothing left to estimate,
    // which is why `group_slices_reserve_bound()` is gone rather than fixed.
    //
    // The row is a RAW (ptr, count) into the arena, NOT a `std::pmr::vector`.
    // A vector member was the first shape and it was measured wrong: the row
    // went 12 B -> 40 B, because a `std::pmr::vector` member costs three
    // pointers PLUS a `memory_resource*` duplicating the table's own -- 32 B of
    // metadata on this toolchain -- to hold what a raw (ptr, count) holds in 12. That matters
    // because `group_index_` gains a row per DISTINCT no_tag QUERIED — including tags that decline,
    // since the negative result is memoised too — and the C-ABI's `fixpp_msg_get_group` takes a
    // caller-supplied tag, so the row count is driven by CALLER BEHAVIOUR, not by message content.
    // Tripling the row tripled a caller-reachable arena budget; at 16 B it does not.
    //
    // Raw storage is safe here and has precedent in this same class
    // (`nested_cache_row::table` below): `group_slice` is trivially
    // destructible, the buffer is arena-allocated and reclaimed wholesale with
    // the arena, and it is never individually freed. It also makes `group_span`
    // trivially copyable, so `group_index_` reallocation is a memcpy — there is
    // no move-vs-copy question to get wrong, and no `noexcept` property a future
    // member could silently break.
    struct group_span {
        group_slice const* data;  // arena-allocated, exactly `count` entries
        std::uint32_t count;
        std::uint16_t no_tag;
        // 100 (research D3, data-model `group_span`): cached with the row so a
        // repeat read answers as the first did; fits the existing padding.
        bool is_group;
    };
    static_assert(std::is_trivially_copyable_v<group_span>,
                  "group_index_ reallocation must be a memcpy: a non-trivial member would "
                  "reintroduce the move-vs-copy question this shape exists to delete");
    static_assert(sizeof(group_span) <= 16,
                  "group_index_ gains a row per DISTINCT no_tag QUERIED, and the C-ABI lets a "
                  "caller choose the tag — the row size is a caller-reachable arena budget, so "
                  "growing it needs the measurement in B&L B-389-1, not a default");
    mutable std::pmr::vector<group_span> group_index_;

    // 062 T006: single flat nested-subview cache row — see
    // `nested_group_slices()` above for the ownership/keying contract.
    // `table` is arena-allocated by `build_nested_subview` (T005) and never
    // individually freed (reclaimed with the arena). 100 (research D10): a row is
    // pushed before its sub-table is built and `table` is written after the build,
    // null when the build's shell did not fit.
    struct nested_cache_row {
        std::byte const* slice_data;
        // fixpp#426 (Gate B r9 R-1): the identity of the bundle this row's sub-table
        // was built with — `dict_hooks::opaque_dict()`. Design §3 says BOTH
        // `nested_group_slices` overloads split by THEIR CALLER's hooks; without this
        // in the key, the first caller's dictionary permanently decided the sub-table
        // and a later caller passing another one silently got the earlier split.
        //
        // ⚠️ Sufficient as a discriminator only while `dict_hooks::for_table_view`
        // and `dict_hooks::none()` are the ONLY producers of a bundle (they are — a
        // bundle is otherwise unconstructible outside the class), so the callbacks are
        // a function of the dictionary pointer. `for_table_view` reads
        // `has_nonstandard_pair()`, so ONE table_view can yield two different bundles
        // if a pair is registered on a PUBLISHED view mid-parse; that mutation is what
        // fixpp#456 exists to make impossible. Re-derive this condition, do not trust
        // the sentence: grep for constructions of `dict_hooks` outside `for_table_view`
        // and `none()`.
        void const* hooks_key;
        std::uint16_t nested_no_tag;
        OffsetTable* table;
    };
    mutable std::pmr::vector<nested_cache_row> nested_cache_;

    // 073 T001: TEST-ONLY nested_cache_ introspection seam, forward-declared
    // here for friendship only. The DEFINITION lives in
    // tests/support/wire_test_hooks.hpp (never installed), so no test-only
    // accessor code ships in this public header. The friend is unconditional
    // (fixpp#511): gating it behind a test macro would make a test TU's
    // OffsetTable a different class from the library's, an ODR violation
    // (ill-formed, no diagnostic required). Resolves the sub-table
    // ALREADY built for a (slice_data, bundle, nested_no_tag) key without triggering
    // a build — used by the wire-level primitive witness to pin research.md
    // §D2 mode (a)/(b)/(c) by introspecting the real sub-table rather than a
    // `sizeof(OffsetTable)`-tuned cap band (not portable across toolchains,
    // research.md "Platform-robust mode pinning").
    // 389: a second friend declaration stood here for W-10's TEST-ONLY read of
    // `group_slices_reserve_bound()`. Both the hook and the function are gone.
    //
    // Its rationale is worth one line, because it was CORRECT and still led
    // somewhere wrong: a reservation "is a reservation, not an output", so there
    // was no behavioural proxy for it and the test had to reach in. That is true
    // of any estimate — and it is why an estimate is a poor thing to build a
    // safety property on. The property W-10 actually wanted (materializing one
    // group must not relocate another's slices) IS behavioural, and is now
    // asserted directly through the public API by
    // `TypedReadSplitAgreement.MaterializingADivergentGroupDoesNotMoveAnotherGroupsSlices`,
    // with no friend and no hook.
    friend struct offset_table_test_access;
    // 093-inbound-frame-dispositions (data-model E-2): the session sizes its parse buffer
    // B(L) from overlay_cap_for itself rather than from a copy of its rule, so the budget
    // follows the table if the rule changes. A production friend, unconditional, defined
    // in src/session/parse_capacity.hpp (not installed).
    friend struct ::fixpp::session::detail::parse_capacity;
};

}  // namespace fixpp::wire

// NOTE: the TEST/FUZZ-ONLY `detail::set_overlay_seed_for_testing` DECLARATION
// (W-P3-2) has moved to the non-installed `tests/support/wire_test_hooks.hpp`
// (Gate B PR #166 round-1 Finding 2b) so this installed public header exposes
// no test-only hook. The DEFINITION stays in `src/wire/offset_table.cpp`
// (external linkage unchanged).
