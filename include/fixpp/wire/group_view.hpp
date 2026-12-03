#pragma once
// SPDX-License-Identifier: AGPL-3.0-or-later
// include/fixpp/wire/group_view.hpp
// [2b §4.7] group_view<GroupT> : View. iter() and operator[] MUST enumerate
// identical entries/order incl. nested groups (seam #8). GroupT is generated
// by 2c (e.g. NewOrderSingle::leg) and is constructible from a sub-frame
// (byte span + generation token); the wire layer never decodes fields.
// Authority: .specify/2b-wire.md v0.2; shape oracle contracts/group_view.hpp.
// 100-wire-group-read-integrity: a view carries the read's `group_read_status`
// and gains `read_failed()` (research D5, data-model `group_view<GroupT>`),
// superseding 004's `contracts/group_view.hpp` shape of a bool-only view.

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <string_view>
#include <type_traits>

// 062 T002 / fixpp#426: entry_context needs `dict_hooks` (reached through
// offset_table.hpp) + OffsetTable* (pointer-only). offset_table.hpp has no
// back-edge to this header, so this include is a plain one-directional edge —
// not a cycle.
#include "offset_table.hpp"
#include "view.hpp"

namespace fixpp::wire {

// [2b §4.7] 063 T004: the context-scoped membership key — `(msg_type,
// bounded parent-no_tag-path)` — Gate A Round-1/-2 Option A (data-model.md
// §"GroupMembership", plan.md Complexity Tracking). `no_tag` itself is NOT
// part of this struct: it is the separate argument every group_member_fn_t
// call already carries, so the key a predicate answers is
// `(group_context, no_tag) -> members`. Defined HERE (not offset_table.hpp)
// per 063 data-model.md/tasks.md T004; offset_table.hpp only forward-declares
// this type (a plain one-directional edge, group_view.hpp -> offset_table.hpp,
// stays intact — OffsetTable stores the constituent fields raw, never a
// `group_context` by value, to avoid a header cycle back into this file).
//
// Trivially copyable, fixed-size (K=16 mirrors codegen's kMaxGroupDepth,
// emit_messages.cpp's `kMaxGroupDepth`) — no allocation, by-value ride-along in
// entry_context (FR-004).
struct group_context {
    std::string_view
        msg_type;  // On the PARSE path: aliases the MESSAGE WIRE BUFFER
                   // (specs/063-nested-group-parse-correctness/data-model.md's `msg_type` entry)
                   // — NOT dictionary scratch; outlives every nested entry (one-parse, ROOT-owned
                   // lifetime, same as entry_context::span). fixpp#215 item 3 — on the C-ABI
                   // COMMIT path (src/capi/message_write.cpp) there is no wire buffer yet, so it
                   // aliases the outbound accumulator's own msg_type storage
                   // instead. The CONTRACT is unchanged and is what both provenances
                   // satisfy: the referent is owned by the root of the walk and
                   // outlives every nested descent below it. Never point this at a
                   // temporary or at per-instance scratch.
    std::array<std::uint16_t, 16> parent_path{};  // bounded parent-no_tag chain
    std::uint8_t depth = 0;                       // valid prefix length of parent_path

    // Returns a NEW context with `no_tag` appended to the parent path — used
    // when minting the entry_context for a group's own occurrences (the
    // entry's "own" context = its container path + its own no_tag), so a
    // later nested descent from that entry seeds the correct sub-table
    // context (plan.md Context-propagation mechanism). Silently clamps at
    // K=16 (depth stays put, no_tag dropped) rather than overflow the fixed
    // array; the fail-closed K=16 overflow disposition (err_group_too_large)
    // is a US2 (063 T022) concern, not this plumbing seam.
    [[nodiscard]] constexpr group_context pushed(std::uint16_t no_tag) const noexcept {
        group_context out = *this;
        if (out.depth < parent_path.size()) {
            out.parent_path[out.depth] = no_tag;
            ++out.depth;
        }
        return out;
    }
};

static_assert(std::is_trivially_copyable_v<group_context>,
              "group_context must be trivially copyable (FR-004 zero-alloc-by-value context)");

namespace detail {

// W2 D-668-1 (fixpp#668): whether the context whose fields are `msg_type`, `parent_path` and
// `depth` names the same key as `ctx`: equal `depth`, equal first `depth` path elements and
// `msg_type` equal by content. The first side is fields, not a `group_context`, so that
// `OffsetTable` compares the context it stores without copying it (R-W2-41). The byte compare runs
// last, and not at all when both `msg_type` views have one address and one length. In `detail`,
// not `fixpp::wire`: argument-dependent lookup for `group_context` arguments searches
// `fixpp::wire` only, so an unqualified call to a same-named helper elsewhere (a test-support
// one, for example) is not made ambiguous by this one.
[[nodiscard]] constexpr bool same_group_context(std::string_view msg_type,
                                                std::array<std::uint16_t, 16> const& parent_path,
                                                std::uint8_t depth,
                                                group_context const& ctx) noexcept {
    if (depth != ctx.depth) {
        return false;
    }
    for (std::size_t i = 0; i < depth && i < parent_path.size(); ++i) {
        if (parent_path[i] != ctx.parent_path[i]) {
            return false;
        }
    }
    return msg_type.size() == ctx.msg_type.size() &&
           (msg_type.data() == ctx.msg_type.data() || msg_type == ctx.msg_type);
}

}  // namespace detail

// [2b §4.7] entry_context (062 T002): a by-value repeating-group entry
// (generated `G_<no_tag>`) built from `{span}` alone structurally cannot
// carry out its own read contract — no handle to the parent cache, no
// stable occurrence identity, no token to mint views. entry_context threads
// everything the entry needs, all borrowed/copied from the parent
// OffsetTable/MessageView: trivially copyable, no allocation (data-model.md
// §"entry read context `entry_context`", RC2/N1/N2).
struct entry_context {
    std::span<const std::byte> span;          // this entry's own slice bytes
    std::pmr::memory_resource* mr = nullptr;  // parent per-message PMR arena
    // fixpp#426 (design §3): the dictionary bundle this entry's own group
    // reads through — membership, delimiter and Length+Data pairing, all from
    // the SAME dictionary. Replaces the separate `opaque_dict` +
    // `group_member_fn` this struct used to carry (see
    // brain/components/wire.md, "the DELIMITER oracle (#384)").
    dict_hooks hooks{};
    detail::generation_token gen{};  // [2b §6.4] REQUIRED (N1) — never a default {} token
    OffsetTable const* parent_cache_owner =
        nullptr;  // root OffsetTable owning the single flat nested-view cache (RC2); const — only
                  // ever calls the const nested_group_slices()
    std::byte const* outer_occurrence_id =
        nullptr;  // this entry slice's globally-unique data-pointer identity
    // 063 T005: the context-scoped membership key (msg_type + bounded parent
    // path) this entry's OWN group occurs under. Live (US1): set when the
    // entry is minted (parser.hpp seeds it as the container path PUSHED with
    // the group's no_tag) and threaded into nested_group_slices() on a nested
    // descent, which seeds the sub-table's stored context — so the membership
    // predicate resolves via this exact context (Defect A fixed), no longer
    // the bare-no_tag global. See the `group_context` type above.
    group_context group_ctx{};
};

// FR-004 zero-alloc-by-value entry: entry_context (and therefore every
// generated G_<no_tag> that stores one) must stay trivially copyable.
static_assert(std::is_trivially_copyable_v<entry_context>,
              "entry_context must be trivially copyable (FR-004 zero-alloc-by-value entry)");

template <class GroupT>
class group_view : public View {
public:
    constexpr group_view() noexcept = default;

    // instances: a span of (byte-offset,length) sub-frame slices, one per
    // repeating-group occurrence, in document order. Owned by the
    // OffsetTable's per-message arena; group_view only borrows it.
    using slice = group_slice;

    // Back-compat seam (062 T007): threads `gen` into a base entry_context so
    // any future dict-free caller of this ctor still gets a real generation
    // token on every minted entry (mr/opaque_dict/group_member_fn/
    // parent_cache_owner stay null — no production caller uses this path;
    // MessageView::group<>() uses the entry_context ctor below).
    // 073 T009: trailing `alloc_failed` (defaulted false); `true` is
    // `group_read_status::alloc_failed`. The codegen-emitted nested accessor
    // passes the result's `status` to the status constructor below (100).
    group_view(std::span<slice const> instances, detail::generation_token gen,
               bool alloc_failed = false) noexcept
        : group_view(instances, gen,
                     alloc_failed ? group_read_status::alloc_failed : group_read_status::ok) {}

    // [2b §4.7] 062 T007: `base` carries everything a generated entry needs to
    // read its own fields/nested groups (mr, opaque_dict, group_member_fn,
    // generation token, parent_cache_owner = the root OffsetTable). Per-entry
    // span/outer_occurrence_id are irrelevant on `base` — operator[]/iterator
    // override both from the SAME instance slice below.
    // 073 T009: trailing `alloc_failed` (defaulted false), see above.
    group_view(std::span<slice const> instances, entry_context base,
               bool alloc_failed = false) noexcept
        : group_view(instances, base,
                     alloc_failed ? group_read_status::alloc_failed : group_read_status::ok) {}

    // 100 (research D5): the status forms of the two constructors above. No
    // default argument, so `group_view{inst, ctx}` still selects a `bool`
    // constructor; a scoped enum converts neither to nor from `bool`, so
    // `{inst, ctx, group_read_status::…}` selects one of these and an integer
    // third argument selects a `bool` one.
    group_view(std::span<slice const> instances, detail::generation_token gen,
               group_read_status status) noexcept
        : View{instances.empty() ? nullptr : instances.front().data,
               instances.empty() ? 0 : instances.front().len, gen},
          instances_{instances},
          base_ctx_{.span = {}, .gen = gen},
          status_{status} {}

    group_view(std::span<slice const> instances, entry_context base,
               group_read_status status) noexcept
        : View{instances.empty() ? nullptr : instances.front().data,
               instances.empty() ? 0 : instances.front().len, base.gen},
          instances_{instances},
          base_ctx_{base},
          status_{status} {}

    [[nodiscard]] std::size_t size() const noexcept {
        check_alive();
        return instances_.size();
    }

    // 073 T009: true iff this nested group's sub-view allocation failed
    // (present-but-truncated) — distinct from a legitimately empty group
    // (`size() == 0 && !alloc_failed()`). data-model.md §"Relationship to
    // size()".
    [[nodiscard]] bool alloc_failed() const noexcept {
        return status_ == group_read_status::alloc_failed;
    }

    // 100 (research D5, D10): true iff the read did not complete, for an
    // allocation failure or a group wire limit (`alloc_failed()` reports only the
    // first). Typed readers check this one: a view with `size() == 0 &&
    // !read_failed()` is a completed read of an absent tag, a tag that is not a
    // group here, or a group with zero instances.
    //
    // Condition (FR-007): "a repeat read fails the same way" holds on a monotonic
    // arena, one that returns nothing to its free space before it resets, as the
    // session's parse arena is. A caller-supplied `memory_resource` that reuses
    // freed memory can let a repeat read complete where the first read failed.
    [[nodiscard]] bool read_failed() const noexcept { return status_ != group_read_status::ok; }

    // Both operator[](i) and iterator::operator*() (which delegates to this)
    // derive the per-entry entry_context from the SAME instance slice `i` —
    // identical span + identical outer_occurrence_id (seam #8 / INV-G4).
    [[nodiscard]] GroupT operator[](std::size_t i) const noexcept [[clang::lifetimebound]] {
        check_alive();
        auto const& s = instances_[i];
        entry_context ctx = base_ctx_;
        ctx.span = std::span<const std::byte>{s.data, s.len};
        ctx.outer_occurrence_id = s.data;
        return GroupT{ctx};
    }

    class iterator {
    public:
        iterator(group_view const* gv, std::size_t i) noexcept : gv_{gv}, i_{i} {}
        [[nodiscard]] GroupT operator*() const noexcept { return (*gv_)[i_]; }
        iterator& operator++() noexcept {
            ++i_;
            return *this;
        }
        [[nodiscard]] bool operator==(iterator const& o) const noexcept { return i_ == o.i_; }

    private:
        group_view const* gv_;
        std::size_t i_;
    };

    // .iter() skips any sub-index build — walks the same instance slices
    // operator[] addresses, so the two MUST agree (seam #8).
    [[nodiscard]] iterator iter() const noexcept [[clang::lifetimebound]] {
        return iterator{this, 0};
    }
    [[nodiscard]] iterator begin() const noexcept [[clang::lifetimebound]] {
        return iterator{this, 0};
    }
    [[nodiscard]] iterator end() const noexcept [[clang::lifetimebound]] {
        check_alive();
        return iterator{this, instances_.size()};
    }

private:
    std::span<slice const> instances_;
    entry_context base_ctx_{};
    group_read_status status_ = group_read_status::ok;
};

}  // namespace fixpp::wire
