// SPDX-License-Identifier: AGPL-3.0-or-later
// include/fixpp/dict/table_view.hpp
//
// `fixpp::dict::table_view` — production value type that `wire::Validator`
// and `wire::dictionary_driven_validator` bind BY VALUE to drive dictionary-
// backed inbound validation.
//
// This type is the Phase-1 realisation of the RC-A blocker identified in
// `specs/041-validation-gate-wiring/research.md §R-1`.
//
// CONTRACT (C-1, 041-validation-gate-wiring/contracts/validation-gate.md):
// The 6-method surface the validator calls:
//
//   bool         field_valid_for(string_view msg_type, uint16_t tag)    const noexcept
//   span<uint16_t const> required_fields(string_view msg_type)          const noexcept
//   uint16_t     group_first_field(uint16_t no_tag)                     const noexcept
//   span<uint16_t const> group_member_tags(uint16_t no_tag)             const noexcept
//   field_type   field_type_of(uint16_t tag)                            const noexcept
//   bool         enum_valid(uint16_t tag, span<const byte> value)       const noexcept
//       → 075: real dictionary-driven enum-domain check (FR-002/FR-003)
//
// STORAGE (E-2, data-model.md):
// Owns its tables using std::vector / std::unordered_map. Constructed ONCE at
// session/validator setup time by `Dictionary::as_table_view()` ([const §XV.1]
// — config-time, not per-message). Its POPULATION SURFACE is sealed as of
// fixpp#456 (`.specify/456-table-view-seal.md`): `table_view`'s
// population members are `private`, and both `operator=` overloads are
// `= delete`. The rule for its friends: population goes through
// `table_view_builder` alone, which holds its own `table_view` by value and
// yields it from `build() &&`; read-only test access goes through one named
// friend, `table_view_test_access` (098-dialect-overlay,
// tests/support/table_view_test_access.hpp, never installed), which is given
// read accessors only. List the friends with
// `grep -n friend include/fixpp/dict/table_view.hpp`.
// ⚠️ This does not make the object unwritable. The `std::uint16_t` elements
// behind `required_fields`, `group_member_tags` and `group_required_members`
// are allocated by the member vectors and are not `const` objects, so
// `const_cast` on a span's pointer and a write through it is defined
// behaviour — on a `const` view as much as a non-`const` one. A non-`const`
// view can additionally be moved from, and an `optional<table_view>`
// re-seated with `emplace` substitutes a different object at the same
// address
// (`B-456-2`); declaring the view `const` closes those two and not the
// first.
//
// INCLUDE-GRAPH CONSTRAINT ([const §XV.9]):
// This header is included (transitively) by `validator.hpp`, which lands on
// the `on_inbound_frame` co_await path. MUST NOT pull std::mutex,
// std::shared_mutex, or heavy asio into the closure. The dependency direction
// is:  dictionary.hpp → table_view.hpp  (never the reverse).
//
// 100-wire-group-read-integrity (research D2): the registration predicate
// `group_registered` and its stores (the "has a context key" bitset, the
// per-occurrence and section-group records), and the wire-side membership and
// delimiter accessors the read path asks. They supersede 063's statement that
// the wire's membership lambda reaches the bare fallback only by a caller bug;
// the validator's accessors (`group_member_tags`, `group_first_field`) are
// unchanged.
// W2 (fixpp#666, D-666-1; .specify/665-736-group-context.md §5.3) supersedes that
// last clause for the validator: its group walk asks `wire_group_resolve`, the
// read's resolver, for registration and the definition at every level. The
// context overloads keep their answers.
//
// Minimal includes only — deliberate:

#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <fixpp/core/length_data_pairs.hpp>  // is_standard_pair_tag (the standard pairs)
#include <fixpp/dict/field_type.hpp>         // field_type (7-value enum)
#include <functional>
#include <limits>
#include <optional>  // group_first_field_exact (fixpp#215 item 2) — header-only, alloc-free
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace fixpp::dict {

// Transparent hash for std::unordered_map<std::string, ...> enabling
// heterogeneous find(std::string_view) without constructing a std::string
// temporary. Both overloads hash via std::hash<std::string_view> so
// stored-string-key hashes remain consistent with string_view lookups.
// Combined with std::equal_to<> (transparent equality), this makes
// .find(string_view) fully allocation-free on the lookup path.
//
// [const §VIII.5 / §XV.1]: the two string-keyed maps (valid_, required_)
// are on the validate-ON hot path (called once per field per inbound message).
// Without this, a MsgType longer than SSO (~15 chars on libstdc++, ~22 on
// libc++) heap-allocates per message AND std::terminate()s on bad_alloc
// inside the noexcept methods.
struct string_hash {
    using is_transparent = void;
    [[nodiscard]] std::size_t operator()(std::string_view sv) const noexcept {
        return std::hash<std::string_view>{}(sv);
    }
    [[nodiscard]] std::size_t operator()(const std::string& s) const noexcept {
        return std::hash<std::string_view>{}(s);
    }
};

// ── 063 Defect-A: context-scoped group-membership key ──────────────────────
// (msg_type, bounded parent-no_tag-path, no_tag) → {group_first, members}.
// data-model.md "GroupMembership" (Option A, Gate A round 1): a reused
// NumInGroup tag (e.g. FIX44 295, MassQuote's QuotEntryGrp vs
// QuotCxlEntriesGrp) resolves to the members it has AS THE MESSAGE USES IT,
// keyed by the FULL parent-no_tag chain (outermost first, no_tag itself
// excluded) + the owning msg_type (msg_type is mandatory: two message types
// can share the identical parent path and differ only by msg_type).
//
// kMaxGroupContextDepth mirrors wire::group_context's K=16
// (offset_table.hpp's `kMaxGroupDepth`) NUMERICALLY only — this dict-layer header must not
// depend on the wire layer (dictionary.hpp -> table_view.hpp is the sole
// allowed edge; [const layer direction], never wire -> dict reversed here).
// A path deeper than K silently clamps (drops depth beyond 16) rather than
// growing unbounded; depth>=16 nesting is out of scope for 063 US1.
inline constexpr std::size_t kMaxGroupContextDepth = 16;

// Owned key, stored in table_view::group_ctx_.
struct group_ctx_key {
    std::string msg_type;
    std::array<std::uint16_t, kMaxGroupContextDepth> parent_path{};
    std::uint8_t depth = 0;
    std::uint16_t no_tag = 0;
};

// Non-owning query form — lets group_ctx_hash/group_ctx_equal drive a
// heterogeneous std::unordered_map::find() with ZERO allocation on the
// lookup path [pin#3-hash / const §VIII.5, §XV.1]: the caller passes a
// string_view + span, never constructing a temporary owned group_ctx_key.
struct group_ctx_query {
    std::string_view msg_type;
    std::span<std::uint16_t const> parent_path;
    std::uint16_t no_tag;
};

[[nodiscard]] inline std::size_t hash_group_ctx(std::string_view msg_type,
                                                std::span<std::uint16_t const> parent_path,
                                                std::uint16_t no_tag) noexcept {
    std::size_t h = std::hash<std::string_view>{}(msg_type);
    for (auto const t : parent_path) {
        h = (h * 1099511628211ULL) ^ t;
    }
    h = (h * 1099511628211ULL) ^ no_tag;
    return h;
}

struct group_ctx_hash {
    using is_transparent = void;
    [[nodiscard]] std::size_t operator()(group_ctx_key const& k) const noexcept {
        return hash_group_ctx(k.msg_type, {k.parent_path.data(), k.depth}, k.no_tag);
    }
    [[nodiscard]] std::size_t operator()(group_ctx_query const& q) const noexcept {
        return hash_group_ctx(q.msg_type, q.parent_path, q.no_tag);
    }
};

struct group_ctx_equal {
    using is_transparent = void;

    [[nodiscard]] static bool eq(std::string_view a_mt, std::span<std::uint16_t const> a_path,
                                 std::uint16_t a_no_tag, std::string_view b_mt,
                                 std::span<std::uint16_t const> b_path,
                                 std::uint16_t b_no_tag) noexcept {
        return a_no_tag == b_no_tag && a_mt == b_mt && std::ranges::equal(a_path, b_path);
    }
    [[nodiscard]] bool operator()(group_ctx_key const& a, group_ctx_key const& b) const noexcept {
        return eq(a.msg_type, {a.parent_path.data(), a.depth}, a.no_tag, b.msg_type,
                  {b.parent_path.data(), b.depth}, b.no_tag);
    }
    [[nodiscard]] bool operator()(group_ctx_key const& a, group_ctx_query const& b) const noexcept {
        return eq(a.msg_type, {a.parent_path.data(), a.depth}, a.no_tag, b.msg_type, b.parent_path,
                  b.no_tag);
    }
    [[nodiscard]] bool operator()(group_ctx_query const& a, group_ctx_key const& b) const noexcept {
        return eq(a.msg_type, a.parent_path, a.no_tag, b.msg_type, {b.parent_path.data(), b.depth},
                  b.no_tag);
    }
};

// fixpp#264 follow-up — the ONE place that states the query-side precondition.
//
// The STORE clamps: `make_group_ctx_key` keeps the first — i.e. OUTERMOST —
// `kMaxGroupContextDepth` entries. The QUERY does not: `group_ctx_query` holds
// the caller's span verbatim, and `group_ctx_equal::eq` compares it with a
// four-iterator `std::equal`, which treats any length difference as a MISS. So
// an over-long path does NOT truncate to the right key — it silently matches
// nothing, and a caller that expected a hit reads the result as "context not
// declared". For `group_first_field` that means falling through to the bare
// global store; for `group_first_field_exact` it means `nullopt`.
//
// No production caller can reach that: every context lookup builds its span as
// `{ctx.parent_path.data(), ctx.depth}` from a `wire::group_context`, whose
// `parent_path` is a fixed `kMaxGroupContextDepth` array and whose `pushed()`
// DROPS the push at capacity rather than growing. The hazard is that "clamped
// key" and "raw ancestor chain" are the same type here — `std::span<std::uint16_t
// const>` — so nothing at a call site distinguishes them.
//
// Debug-only on purpose: these accessors are `noexcept` and sit on the
// validator's per-group path, so this must cost nothing in release. It converts
// a silent wrong answer into a loud one wherever tests and debug builds run.
[[nodiscard]] inline group_ctx_query make_ctx_query(std::string_view msg_type,
                                                    std::span<std::uint16_t const> parent_path,
                                                    std::uint16_t no_tag) noexcept {
    assert(parent_path.size() <= kMaxGroupContextDepth &&
           "group context lookup with an UNCLAMPED ancestor path: the store keys on the "
           "outermost kMaxGroupContextDepth entries, so an over-long span misses every record "
           "rather than matching the clamped one. Clamp before querying.");
    return group_ctx_query{.msg_type = msg_type, .parent_path = parent_path, .no_tag = no_tag};
}

// Per-context group payload: the delimiter tag + the full member-tag list
// (declaration order; spans handed out by table_view alias this storage).
struct group_ctx_entry {
    std::uint16_t group_first = 0;
    std::vector<std::uint16_t> members;
    // fixpp#201: the group's DIRECT `required='Y'` members (excludes nested-
    // group members). The runtime validator checks these PER group instance.
    std::vector<std::uint16_t> required_members;
};

// 100 (research D2 "Per-occurrence records", data-model `table_view registration`):
// one group occurrence's own definition. `delimiter` is the first tag emitted at the
// group's level, components inline; `members` is every tag emitted at that level, a
// nested group's own count tag included and the members of nested groups excluded
// (the shape of `group_ctx_entry`). W2 D-665-2 (fixpp#665, R-W2-2): `required` is the
// occurrence's group-relative required direct members. Built once with the table, never on the
// read path.
struct group_record {
    std::uint16_t delimiter = 0;
    std::vector<std::uint16_t> members;
    std::vector<std::uint16_t> required;
};

// T017/T019 (data-model.md Entity B): enum-domain table entry. OWNS copies of
// the code bytes — does NOT alias the source Dictionary's name_pool_.
// as_table_view() may legally outlive the Dictionary it was built from
// (dictionary.hpp's `as_table_view()` accessor); aliasing would silently turn that into a
// use-after-free no existing test would catch (Complexity row 2).
struct enum_domain {
    std::vector<std::string> codes;  // sorted bytewise ascending, deduped
    bool multi_value{false};         // FR-005: MultiCharValue/MultiStringValue

    // Tier-2 single-char fast path (perf round): when EVERY declared code is
    // exactly one byte (69.7% of all codes across the 10 shipped dicts;
    // 1530 of 1894 enum fields are all-single-char), membership collapses to
    // one bit test in this 256-bit mask instead of a binary search over
    // `codes`. `all_single_char` starts true and is cleared by add_enum the
    // first time a code with size != 1 is inserted; when it is false the mask
    // is unused and `codes` (the byte-exact fallback) drives the check — so
    // mixed/multi-char sets (305 mixed + 59 all-multi fields) stay byte-exact.
    // `codes` is ALWAYS maintained (both representations of the same set) so
    // the fallback and the mutation witnesses are unaffected.
    bool all_single_char{true};
    std::array<std::uint64_t, 4> single_char_mask{};  // bit b set ⟺ 1-byte code b declared
};

[[nodiscard]] inline bool mask_has(std::array<std::uint64_t, 4> const& m,
                                   unsigned char b) noexcept {
    return ((m[static_cast<std::size_t>(b) >> 6U] >> (static_cast<std::size_t>(b) & 63U)) & 1U) !=
           0U;
}

// Gate B r1/r2 (PR #194 FIX 2 / P3) — encapsulates `table_view::valid_tags_for()`'s
// backing container. Returned BY VALUE (a single pointer, trivially copyable)
// so a future flat-vector/perfect-hash swap for `valid_` changes only this
// class's body, never `table_view`'s or `dictionary_driven_validator`'s
// public surface. The default-constructed (empty) view makes `contains()`
// return false for every tag — byte-identical to the pre-encapsulation
// nullptr-check-then-`unordered_set::contains` call site in validator.hpp.
// noexcept + alloc-free: a raw pointer member, no owning state.
//
// The backing pointer is PRIVATE — only `contains()` is public surface; the
// container type never appears outside this class's own definition. Only
// `table_view` (its sole producer, via `valid_tags_for()`) may construct a
// non-empty view.
class valid_tag_set_view {
public:
    valid_tag_set_view() noexcept = default;

    [[nodiscard]] bool contains(std::uint16_t tag) const noexcept {
        return set_ != nullptr && set_->contains(tag);
    }

    // 101-inbound-reject-fidelity (research D2): true when the view refers to a `valid_` entry,
    // i.e. the table defines the MsgType it was taken for (some add_valid(_tag) or
    // add_required(_tag) named it; a group-context, per-tag, header or framing operation does
    // not). The validator answers wire_invalid_msg_type on a view this is false for.
    [[nodiscard]] bool found() const noexcept { return set_ != nullptr; }

private:
    friend class table_view;

    explicit valid_tag_set_view(std::unordered_set<std::uint16_t> const* set) noexcept
        : set_{set} {}

    std::unordered_set<std::uint16_t> const* set_ = nullptr;
};

[[nodiscard]] inline group_ctx_key make_group_ctx_key(std::string_view msg_type,
                                                      std::span<std::uint16_t const> parent_path,
                                                      std::uint16_t no_tag) {
    group_ctx_key key;
    key.msg_type = std::string{msg_type};
    key.no_tag = no_tag;
    key.depth =
        static_cast<std::uint8_t>(std::min<std::size_t>(parent_path.size(), kMaxGroupContextDepth));
    for (std::uint8_t i = 0; i < key.depth; ++i) {
        key.parent_path[i] = parent_path[i];
    }
    return key;
}

// Production value type exposing exactly the 6-method surface bound by
// `wire::dictionary_driven_validator`. Owns its backing storage; spans
// returned by the methods remain valid for the lifetime of this object.
//
// Copy- AND move-CONSTRUCTIBLE, and neither copy- nor move-ASSIGNABLE — see the
// copy/move block below. (This line read "move-only … copying is intentionally
// deleted" until fixpp#215; that was contradicted by the very next declarations
// and had been false since the copy ctor was defaulted. Then it read "Copyable
// AND movable … defaults all four", which fixpp#456 falsified by deleting both
// assignment operators. Copies are load-bearing, not incidental:
// `wire::dictionary_driven_validator` holds its `table_view` BY VALUE — a frozen
// design point, "SC-007: no virtual edge" — so every validating session
// copy-constructs one.)
class table_view {
public:
    table_view() = default;
    ~table_view() = default;

    // Copy and move CONSTRUCTION — both allowed. Copies duplicate the owned tables
    // (used when a single table_view configuration seeds multiple validator
    // instances, and by the mock-compatibility static_assert in
    // validator_domain_test.cpp). Copy may throw on allocation failure.
    //
    // The move CONSTRUCTOR is deliberately NOT spelled `noexcept` (Gate B r7 N-2,
    // carried across from the move-assignment fixpp#456 deleted): declaring it would
    // make the assertion below the class observe that promise instead of proving it
    // — since P1286R2 an explicit exception specification on a defaulted special
    // member simply wins over the implicit one — and a member that later moved
    // throwingly would keep the assertion green while silently making every
    // `build()`, every `optional::emplace` and every by-value validator seat a
    // throwing move. Left to be inferred, the assertion is a proof.
    table_view(table_view const&) = default;
    table_view(table_view&&) = default;

    // fixpp#456: assignment is DELETED, in both forms. A caller who can write
    // `published = other;` has not been sealed — copy-assignment moves the exact
    // `has_nonstandard_pair_` bit the seal exists to freeze (the deleted
    // `DictHooksCustomPair.CopyAssignmentCarriesTheFlagWithThePairs` proved it).
    // The hand-written strong-guarantee copy-assignment that stood here existed
    // ONLY to commit through the nothrow move-assignment; both go together.
    // Re-populate through `table_view_builder` instead; seat an optional with
    // `emplace`, not with assignment.
    table_view& operator=(table_view const&) = delete;
    table_view& operator=(table_view&&) = delete;

    // ── 6-method validator surface (C-1) ────────────────────────────────────

    // True iff `tag` is declared for `msg_type` in the source Dictionary.
    [[nodiscard]] bool field_valid_for(std::string_view msg_type,
                                       std::uint16_t tag) const noexcept {
        auto it = valid_.find(msg_type);
        return it != valid_.end() && it->second.contains(tag);
    }

    // Hot-path hoist (validator perf round): the per-msg_type valid-tag set,
    // fetched ONCE per message so validate()'s per-field loop pays a uint16
    // set-membership test instead of re-hashing the loop-invariant msg_type
    // on every field. An unknown msg_type yields a view whose `found()` is
    // false and whose `contains()` is false for every tag, as field_valid_for
    // is (101 D2: the validator's algorithm list). The view aliases
    // storage owned by this table_view (stable for its lifetime; the map is
    // immutable after construction).
    [[nodiscard]] valid_tag_set_view valid_tags_for(std::string_view msg_type) const noexcept {
        auto const it = valid_.find(msg_type);
        return it == valid_.end() ? valid_tag_set_view{} : valid_tag_set_view{&it->second};
    }

    // Tags that are required for `msg_type`. Empty span if unknown.
    // The span aliases storage owned by this table_view (stable for lifetime).
    [[nodiscard]] std::span<std::uint16_t const> required_fields(
        std::string_view msg_type) const noexcept {
        auto it = required_.find(msg_type);
        if (it == required_.end()) {
            return {};
        }
        return {it->second.data(), it->second.size()};
    }

    // First-delimiter tag for group `no_tag`. Returns 0 if not a group.
    [[nodiscard]] std::uint16_t group_first_field(std::uint16_t no_tag) const noexcept {
        auto it = group_first_.find(no_tag);
        return it == group_first_.end() ? std::uint16_t{0} : it->second;
    }

    // All member tags for group `no_tag`. Empty span if not a group.
    // The span aliases storage owned by this table_view (stable for lifetime).
    [[nodiscard]] std::span<std::uint16_t const> group_member_tags(
        std::uint16_t no_tag) const noexcept {
        auto it = group_members_.find(no_tag);
        if (it == group_members_.end()) {
            return {};
        }
        return {it->second.data(), it->second.size()};
    }

    // fixpp#201: the DIRECT `required='Y'` members of group `no_tag` — the tags
    // the runtime validator must find in EVERY instance of this group. Empty
    // span if the group has none (or is not a group). Bare no_tag store; the
    // context-scoped overload below is preferred by the validator.
    [[nodiscard]] std::span<std::uint16_t const> group_required_members(
        std::uint16_t no_tag) const noexcept {
        auto it = group_required_members_.find(no_tag);
        if (it == group_required_members_.end()) {
            return {};
        }
        return {it->second.data(), it->second.size()};
    }

    // ── 063 Defect-A: context-scoped group accessors ─────────────────────
    // `(msg_type, parent_path, no_tag)` overloads. Tries the context store
    // FIRST; on a MISS falls back to the LEGACY bare-`no_tag` store above.
    // The validator's group walk asks `wire_group_resolve` instead (W2
    // D-666-1, fixpp#666). List these overloads' callers with
    // `git grep -n -E 'group_(first_field|member_tags|required_members)[(]'`
    // over include, src, tools and tests.
    //
    // DUAL-STORE INVARIANT (design amendment #1, orchestrator-approved —
    // commit 0caafd23; tasks.md T013/T015). `Dictionary::as_table_view()`
    // populates BOTH the bare store and `group_ctx_`. The bare store is
    // REQUIRED, not a convenience: `Validator::group_first_field(no_tag)` is
    // a FROZEN pure-virtual (validator.hpp; `[const §XIV.2]` 5-virtual cap,
    // `[2b §4.6]` plugin interface), production-wired from `as_table_view()`
    // (session.cpp), and generic `Validator*` callers hold no parent-path
    // context — so it MUST answer from a context-free bare store. 063's
    // clarify-sanctioned public-surface change was scoped to
    // `group_member_fn_t` only, so widening this virtual was out of scope.
    // The 041-era `table_view` bare-accessor contract (witness:
    // tests/dictionary/table_view_test.cpp — real `as_table_view()`, bare
    // 1-arg calls, e.g. NoContraBrokers=382/NoPartyIDs=453) exercises the
    // same requirement.
    //
    // Consequence on a CONTEXT miss (a genuinely nested reused tag queried
    // with the wrong/root path — e.g. validator.hpp's non-nesting-aware
    // walk, L-063-3): this fallback returns the globally-first-seen variant
    // — exactly `main`'s pre-063 resolution (which had only the single
    // global-first-seen path everywhere), NOT a new failure mode. Defect A
    // stays FIXED wherever a caller supplies the exact context (the parser
    // lambda / `OffsetTable::group()`). Hand-built bare-API test fixtures
    // never populate `group_ctx_`, so they fall straight through to the
    // (unchanged) legacy bare lookup.
    [[nodiscard]] std::uint16_t group_first_field(std::string_view msg_type,
                                                  std::span<std::uint16_t const> parent_path,
                                                  std::uint16_t no_tag) const noexcept {
        // perf pre-filter (exact, not heuristic — see group_bits_ doc): a
        // clear bit proves BOTH stores miss this no_tag, so skip the
        // string+path hash of the context probe AND the bare probe entirely.
        if (!group_bit(no_tag)) {
            return 0;
        }
        auto const it = group_ctx_.find(make_ctx_query(msg_type, parent_path, no_tag));
        if (it != group_ctx_.end()) {
            return it->second.group_first;
        }
        return group_first_field(no_tag);  // legacy bare fallback — see doc above
    }

    // ── fixpp#215 item 2: exact context lookup, MISS reported not masked ────
    // The three-arg `group_first_field` above cannot tell a caller which of two
    // things happened, because both come back as a plain `std::uint16_t`:
    //
    //   0        — no delimiter is resolvable for `no_tag` here. ⚠️ 384: this is
    //              NOT the same as "not a group anywhere", which is what this
    //              line used to say. `add_group_member(no_tag, t)` SETS the
    //              group bit while leaving `group_first_` empty, so a
    //              hand-built table can answer members-YES / delimiter-0 for
    //              the same tag. A consumer that reads 0 as "absent" is wrong
    //              in exactly that state — see
    //              `OffsetTable::group_slices_status()`, which is reached only
    //              AFTER membership has said yes and therefore treats 0 as
    //              "no answer", not as "no group" (B&L B-384-2). A LOADED
    //              dictionary cannot be in that state; the bare API can.
    //   non-zero — EITHER the context store answered, OR the context MISSED and
    //              the legacy bare store answered with the globally-first-seen
    //              variant (the DUAL-STORE INVARIANT note above is the
    //              normative statement of this; note the `L-063-3` cited
    //              there is recorded in spec/behaviors-and-limitations.md as
    //              fully CLOSED — its residuals (a)/(b) were fixed by 072 and
    //              083 — so it describes this fallback historically, and is
    //              not an open row you can look up for current behaviour).
    //
    // That conflation is harmless where the fallback's value is merely a stale
    // tag, which is what 063 designed it for. It is NOT harmless at a
    // STRUCTURAL decision point, where the answer decides control flow rather
    // than decorating it — a wrong non-zero there means "descend into a group"
    // or "accept this builder ordering", not "report a slightly-off tag".
    //
    // This variant separates the three outcomes:
    //
    //   optional{0}  — group bit clear: definitively not a group, in ANY
    //                  context. The bit is exact, not heuristic (see
    //                  `group_bits_`), so this is a real answer, not a miss.
    //   optional{t}  — the context store has a record for
    //                  `(msg_type, parent_path, no_tag)`; `t` is ITS delimiter.
    //   nullopt      — CONTEXT MISS: `no_tag` is a group somewhere, but this
    //                  exact context has no record. NO bare-store fallback is
    //                  applied; the caller decides.
    //
    // REACHABLE through ordinary public C-ABI use on a well-formed,
    // loader-built dictionary — not merely a caller-side context-construction
    // bug (Gate B r1 O2; the retracted reasoning previously here is recorded,
    // not deleted, in .specify/decisions/215-simplify-followups-verify.md).
    // FR-023's completeness invariant guarantees a record for every context
    // `as_table_view()` itself registers, but nothing upstream of THIS
    // accessor confines a caller to those contexts: `fixpp_msg_group_begin`
    // and `fixpp_entry_group_begin` (src/capi/message_write.cpp) gate only on
    // the bare no_tag store, and the entry setters run no `check_dict` at
    // all — so a caller can open a group on a message type, or nest it under
    // a parent path, the dictionary never registers that exact context for.
    // See spec/behaviors-and-limitations.md B-215-1.
    //
    // WHY the three-arg accessor above keeps its fallback rather than being
    // reimplemented on top of this one: hand-built bare-API fixtures (the
    // 041-era `set_group_first(no_tag, first)` surface, e.g.
    // tests/dictionary/table_view_test.cpp) never populate `group_ctx_` at
    // all, so for them EVERY context probe is a miss. `validator.hpp`'s
    // group descent and `offset_table.cpp`'s extent walk are bound to those
    // fixtures and must keep falling through. The commit-path caller
    // (`src/capi/message_write.cpp`) is not: it is reachable only with the
    // session's own loader-built view, and 083 T052 already states it must
    // never resolve a delimiter from the bare global store — so it uses THIS
    // accessor and fails the commit closed on a miss.
    [[nodiscard]] std::optional<std::uint16_t> group_first_field_exact(
        std::string_view msg_type, std::span<std::uint16_t const> parent_path,
        std::uint16_t no_tag) const noexcept {
        if (!group_bit(no_tag)) {
            return std::uint16_t{0};  // exact: not a group in any context
        }
        auto const it = group_ctx_.find(make_ctx_query(msg_type, parent_path, no_tag));
        if (it != group_ctx_.end()) {
            return it->second.group_first;
        }
        return std::nullopt;  // context miss — deliberately NOT masked by the bare store
    }

    [[nodiscard]] std::span<std::uint16_t const> group_member_tags(
        std::string_view msg_type, std::span<std::uint16_t const> parent_path,
        std::uint16_t no_tag) const noexcept {
        if (!group_bit(no_tag)) {  // same exact pre-filter as above
            return {};
        }
        auto const it = group_ctx_.find(make_ctx_query(msg_type, parent_path, no_tag));
        if (it != group_ctx_.end()) {
            return {it->second.members.data(), it->second.members.size()};
        }
        return group_member_tags(no_tag);  // legacy bare fallback — see doc above
    }

    // fixpp#201 context-scoped twin of group_required_members(no_tag), mirroring
    // group_member_tags(msg_type, parent_path, no_tag): context store first,
    // bare fallback on a context miss.
    [[nodiscard]] std::span<std::uint16_t const> group_required_members(
        std::string_view msg_type, std::span<std::uint16_t const> parent_path,
        std::uint16_t no_tag) const noexcept {
        if (!group_bit(no_tag)) {  // same exact pre-filter as the accessors above
            return {};
        }
        auto const it = group_ctx_.find(make_ctx_query(msg_type, parent_path, no_tag));
        if (it != group_ctx_.end()) {
            return {it->second.required_members.data(), it->second.required_members.size()};
        }
        return group_required_members(no_tag);  // legacy bare fallback
    }

    // ── 100 (research D2): the registration predicate ─────────────────────────
    // `(msg_type, parent_path, no_tag)` is registered as a group when any arm holds:
    //   1. context arm: `group_ctx_` or the per-occurrence store has the key;
    //   2. section arm: the section store has `(parent_path, no_tag)`, whatever
    //      the message type;
    //   3. bare-only arm: `no_tag` has no `group_ctx_` key in any context (the
    //      "has a context key" bitset) and its `group_bit` is set.
    // research D2 is the one statement of the arms; this comment restates it so the
    // body can be checked against it. The count's value never decides it. O(1) hash
    // probes, no allocation. `group_ctx_` is probed only under a set `group_bit`,
    // which every `group_ctx_` key sets; the other two stores are probed without
    // that pre-filter, so a record cannot be hidden by it.
    [[nodiscard]] bool group_registered(std::string_view msg_type,
                                        std::span<std::uint16_t const> parent_path,
                                        std::uint16_t no_tag) const noexcept {
        auto const query = make_ctx_query(msg_type, parent_path, no_tag);
        if (group_bit(no_tag) && group_ctx_.contains(query)) {
            return true;
        }
        if (occurrence_records_.contains(query)) {
            return true;
        }
        if (section_records_.contains(make_ctx_query({}, parent_path, no_tag))) {
            return true;
        }
        return !ctx_key_bit(no_tag) && group_bit(no_tag);
    }

    // 100 (research D2 "Lookup order"): the members the wire read splits and walks
    // `no_tag` by in `(msg_type, parent_path)`. After the `group_bit` pre-filter, in
    // order: the exact `group_ctx_` key, the per-occurrence record, the section record
    // (`wire_group_record`), then the bare store. Read by
    // `wire::dict_hooks::for_table_view`'s membership lambda.
    [[nodiscard]] std::span<std::uint16_t const> wire_group_member_tags(
        std::string_view msg_type, std::span<std::uint16_t const> parent_path,
        std::uint16_t no_tag) const noexcept {
        if (!group_bit(no_tag)) {
            return {};
        }
        if (auto const def = wire_group_record(msg_type, parent_path, no_tag)) {
            return def->members;
        }
        return group_member_tags(no_tag);
    }

    // 100 (T071 fix, one lookup per read): what `group_registered`, `wire_group_first_field`
    // and `wire_group_member_tags` answer at one key, from one walk of the stores in
    // their shared order (`group_ctx_`, the per-occurrence record, the section record),
    // each store probed at most once and none after both answers are known; so a
    // `group_ctx_` hit is one probe. Each hit supplies the registration and the
    // definition under the gates those functions apply: the `group_ctx_` hit registers
    // under `group_bit` and defines under `ctx_key_bit`, so the one probe runs when
    // either is set (every key goes through `ctx_entry`, which sets both). The
    // definition falls back to the bare store, and is 0 and empty when `group_bit` is
    // clear; the registration falls back to arm 3. Those functions stay separate
    // implementations, not callers of this walk: the cells in
    // tests/dictionary/test_100_registration_records.cpp compare the walk against them
    // at every key of every shipped dictionary. Read by
    // `wire::dict_hooks::for_table_view`'s registration resolver and, W2 D-666-1
    // (fixpp#666, .specify/665-736-group-context.md §5.3), by
    // `wire::dictionary_driven_validator`'s group walk, so the read and the validator
    // resolve a group by one function. `required` is the definition's required direct
    // members, from the same store as `members` (R-W2-2).
    // Pre-filter (R-W2-9): with none of `group_bit`, `ctx_key_bit` and the "has a
    // record key" bit set, no store can hold the key and arm 3 answers false, so the
    // walk returns "not registered" before it builds a query.
    struct wire_group_resolution {
        bool registered = false;
        std::uint16_t delimiter = 0;
        std::span<std::uint16_t const> members;
        std::span<std::uint16_t const> required;
    };
    [[nodiscard]] wire_group_resolution wire_group_resolve(
        std::string_view msg_type, std::span<std::uint16_t const> parent_path,
        std::uint16_t no_tag) const noexcept {
        bool const has_group_bit = group_bit(no_tag);
        bool const has_ctx_key_bit = ctx_key_bit(no_tag);
        if (!has_group_bit && !has_ctx_key_bit && !record_key_bit(no_tag)) {
            return {};
        }
        auto const query = make_ctx_query(msg_type, parent_path, no_tag);
        bool registered = false;
        std::optional<wire_group_def> def;
        if (has_group_bit || has_ctx_key_bit) {
            if (auto const it = group_ctx_.find(query); it != group_ctx_.end()) {
                registered = has_group_bit;
                if (has_ctx_key_bit) {
                    def = wire_group_def{.delimiter = it->second.group_first,
                                         .members = it->second.members,
                                         .required = it->second.required_members};
                }
            }
        }
        if (!registered || !def) {
            if (auto const it = occurrence_records_.find(query); it != occurrence_records_.end()) {
                registered = true;
                if (!def) {
                    def = wire_group_def{.delimiter = it->second.delimiter,
                                         .members = it->second.members,
                                         .required = it->second.required};
                }
            }
        }
        if (!registered || !def) {
            if (auto const it = section_records_.find(make_ctx_query({}, parent_path, no_tag));
                it != section_records_.end()) {
                registered = true;
                if (!def) {
                    def = wire_group_def{.delimiter = it->second.delimiter,
                                         .members = it->second.members,
                                         .required = it->second.required};
                }
            }
        }
        if (!registered) {
            registered = !has_ctx_key_bit && has_group_bit;
        }
        if (!has_group_bit) {
            return {.registered = registered, .delimiter = 0, .members = {}, .required = {}};
        }
        if (def) {
            return {.registered = registered,
                    .delimiter = def->delimiter,
                    .members = def->members,
                    .required = def->required};
        }
        return {.registered = registered,
                .delimiter = group_first_field(no_tag),
                .members = group_member_tags(no_tag),
                .required = group_required_members(no_tag)};
    }

    // W2 D-666-1 (fixpp#666; R-W2-9): whether `no_tag` is a count tag somewhere in this
    // table, i.e. any of `group_bit`, `ctx_key_bit` and the "has a record key" bit is
    // set: the same three bits `wire_group_resolve`'s pre-filter reads. Three bit tests,
    // no allocation.
    [[nodiscard]] bool count_tag_anywhere(std::uint16_t no_tag) const noexcept {
        return group_bit(no_tag) || ctx_key_bit(no_tag) || record_key_bit(no_tag);
    }

    // W2 D-666-2 (fixpp#666, R-W2-13): the pre-filter bit of the bare and context group stores,
    // which every bare and context group setter sets (`group_first_field`'s first test). The
    // validator's step 1b reads it for a FIXT framing tag. One bit test, no allocation.
    [[nodiscard]] bool group_store_bit(std::uint16_t no_tag) const noexcept {
        return group_bit(no_tag);
    }

    // W2 D-666-2 (fixpp#666, R-W2-10, R-W2-15): whether `msg_type` declares `tag` at its root
    // level (header, body or trailer) as a scalar, as the root-scalar store records it. The
    // validator asks it at the root for a count tag the resolver does not register there: a
    // declared root tag is a plain field, any other is refused. `Dictionary::as_table_view()` fills
    // the store with the count tags among each message's root-level tags, less the message's own
    // root groups (R-W2-43 (g)), for which it answers false; a table that never fills it answers
    // false for every tag (R-W2-14), and `table_view_builder::add_root_scalar` fills it by hand.
    // One transparent hash probe with a depth-0 query, no allocation.
    [[nodiscard]] bool is_root_scalar(std::string_view msg_type, std::uint16_t tag) const noexcept {
        return root_scalars_.contains(make_ctx_query(msg_type, {}, tag));
    }

    // 100: the delimiter twin of `wire_group_member_tags`, by the same lookup order.
    // Read by `wire::dict_hooks::for_table_view`'s delimiter lambda.
    [[nodiscard]] std::uint16_t wire_group_first_field(std::string_view msg_type,
                                                       std::span<std::uint16_t const> parent_path,
                                                       std::uint16_t no_tag) const noexcept {
        if (!group_bit(no_tag)) {
            return 0;
        }
        if (auto const def = wire_group_record(msg_type, parent_path, no_tag)) {
            return def->delimiter;
        }
        return group_first_field(no_tag);
    }

    // fixpp#426 (design §3): the Data tag this dictionary pairs with
    // `length_tag`, or 0 when `length_tag` has no dictionary-declared pair.
    // Dictionary-wide (a tag's Length+Data pairing is a per-tag property, not
    // a per-msg_type one — mirrors `Dictionary::length_pair_data_tag`, the
    // fixpp#427 runtime-handle accessor this table copies from at
    // `Dictionary::as_table_view()`). Read by `wire::dict_hooks::
    // data_tag_for_length`, which applies the standard table first and this
    // one only for a tag neither side of the standard table names.
    [[nodiscard]] std::uint16_t length_pair_data_tag(std::uint16_t length_tag) const noexcept {
        auto const it = length_pair_data_tag_.find(length_tag);
        return it == length_pair_data_tag_.end() ? std::uint16_t{0} : it->second;
    }

    // fixpp#428 (design §3): the inverse — the Length tag this dictionary pairs
    // with `data_tag`, or 0. Read by `wire::dict_hooks::length_tag_for_data`.
    [[nodiscard]] std::uint16_t data_pair_length_tag(std::uint16_t data_tag) const noexcept {
        auto const it = data_pair_length_tag_.find(data_tag);
        return it == data_pair_length_tag_.end() ? std::uint16_t{0} : it->second;
    }

    // True once some registered pair has BOTH tags outside the standard table — the
    // only pairs `wire::dict_hooks` can honour (design §3: the standard table governs
    // any tag it names). It only ever goes true, so a re-pair that drops the last such
    // pair leaves a lookup that answers 0 rather than a wrong answer.
    // `wire::dict_hooks::for_table_view` reads it to decide whether to install the pair
    // callback at all: every shipped dictionary declares standard pairs only, and then
    // no scanner pays a lookup per field.
    [[nodiscard]] bool has_nonstandard_pair() const noexcept { return has_nonstandard_pair_; }

    // 101-inbound-reject-fidelity (research D1, FR-002): true when the table's dictionary
    // defines `tag`. On a dictionary-built table that is a field the dictionary declares (its
    // merged field store, after any overlay), whether or not a message reaches it; on a
    // hand-built one, a tag some population operation named. A binary search over
    // `defined_tags_`, which `table_view_builder::build() &&` writes in ascending order. No
    // allocation. Not cold for every reader: since W1
    // (`.specify/688-707-559-wire-headroom-token.md` D-688-1, R-W1-3) the inbound parser's
    // `unknown_fields()` asks it, through `dict_hooks::for_table_view`, for every non-framing entry
    // it walks, at each construction of the view and each `++`. Re-derive the readers with
    // `git grep -n 'tag_defined(' -- include src`.
    [[nodiscard]] bool tag_defined(std::uint16_t tag) const noexcept {
        return std::ranges::binary_search(defined_tags_, tag);
    }

    // 098-dialect-overlay (FR-022, data-model §A.3): true when the dictionary declares
    // `tag` in its header: the tags data-model §A.3's visited-set walk collects from
    // QuickFIX `<header>` or Orchestra component 1024 (fields, component members,
    // NumInGroup tags and group members). False for every tag when the header is
    // empty (the FIX 5.0 QuickFIX-XML files). Reads `header_bits_` only: a bounds
    // check and one bit test, no allocation. `Session::build_send_frame_` asks it
    // after a miss on the session's fixed header set.
    [[nodiscard]] bool is_header_tag(std::uint16_t tag) const noexcept {
        std::size_t const w = static_cast<std::size_t>(tag) >> 6U;
        if (w >= header_bits_.size()) {
            return false;  // beyond the populated range: not a declared header tag
        }
        return ((header_bits_[w] >> (static_cast<std::size_t>(tag) & 63U)) & 1U) != 0U;
    }

    // ── 081 Concern A: validator-private FIXT.1.1 framing surface ──────────
    // (research.md D-1/D-2, data-model.md E-2). Populated by
    // Dictionary::as_table_view() for v50/v50sp1/v50sp2 (empty `<header/>`), and
    // by its fixt_framing overloads for v40 to v44 as well (099-fixt-appl-version-
    // validation, data-model E-3), from the baked FIXT11.xml-census-pinned constant
    // (src/dictionary/fixt_framing_table.hpp). Read ONLY by the validator's
    // Step-1 gate + type-check arm (validator.hpp) — deliberately NOT the
    // shared `valid_`/`types_` stores, so `field_valid_for`/`valid_tags_for`/
    // `field_type_of` stay byte-identical whether strict validation is on or
    // off (RC#1 / FR-009 / FR-010 load-bearing invariant). Since W1
    // (`.specify/688-707-559-wire-headroom-token.md` R-W1-3) the inbound parser's
    // `unknown_fields()` classifies by `tag_defined`, not through these stores, so that
    // reason narrows to the validator's own accessors; the invariant itself holds because
    // the parser's table is built whatever the validation flag.
    [[nodiscard]] bool is_fixt_framing_tag(std::uint16_t tag) const noexcept {
        return fixt_framing_tags_.contains(tag);
    }

    // Resolves a FIXT framing tag's structural type from the baked framing
    // table FIRST, falling back to field_type_of() for every other tag.
    // Framing tags are never message-attached in a v50/v50sp1/v50sp2
    // dictionary (empty `<header/>`), so they are never `set_field_type`'d —
    // without this, field_type_of() would default them to field_type::String
    // (no structural constraint), silently false-accepting a malformed
    // Int-typed header field (34=abc, 1156=abc — FR-011 / D-2 F2 pin).
    [[nodiscard]] field_type field_type_of_with_framing(std::uint16_t tag) const noexcept {
        auto const it = fixt_framing_types_.find(tag);
        return it != fixt_framing_types_.end() ? it->second : field_type_of(tag);
    }

    // 7-value structural type category for `tag`. Defaults to String for
    // unknown tags (safe: the String arm imposes no structural constraint).
    [[nodiscard]] field_type field_type_of(std::uint16_t tag) const noexcept {
        auto it = types_.find(tag);
        return it == types_.end() ? field_type::String : it->second;
    }

    // T017 [FR-003/FR-004/FR-007/FR-008/FR-009/FR-014]: real enum-domain check.
    // `noexcept`, allocation-free on every path: no std::string materialization
    // of the wire value, no token vector — tokenization walks string_view
    // slices of the caller's buffer (`enum-domain.md` C-3).
    //
    // Two DISTINCT accept-floors — not the same rule, both required:
    [[nodiscard]] bool enum_valid(std::uint16_t tag,
                                  std::span<const std::byte> value) const noexcept {
        // perf pre-filter (exact — see enum_bits_ doc): a clear bit proves
        // enums_ has no entry for `tag`, which is Floor 1's accept arm, so
        // skip the hash probe entirely. Most fields of most messages are not
        // enum-backed; this makes them hash-free.
        if (!enum_bit(tag)) {
            return true;
        }
        auto const it = enums_.find(tag);

        // Floor 1 [FR-003]: tag absent from the enum store, OR its declared
        // code set is empty ⇒ ACCEPT. The anti-reject-everything floor — the
        // sole thing keeping FIXT11 working (its MsgType declares zero
        // <value> children).
        if (it == enums_.end() || it->second.codes.empty()) {
            return true;
        }

        // Floor 2 [FR-008]: an EMPTY field value bypasses the enum check
        // UNCONDITIONALLY — check_field_type decides instead. Distinct from
        // Floor 1: a literal byte-exact compare with no empty guard would
        // find "" absent from every codeset and reject via THIS arm, wrongly
        // flipping empty x String (e.g. ExecInst(18)=) from accept to reject
        // (contracts/enum-domain.md C-1 / DV-2). fixpp has no reason-4 slot,
        // so routing empty through the enum check would manufacture a 5-vs-4
        // divergence rather than achieve parity (FR-008 disposition (a)).
        if (value.empty()) {
            return true;
        }

        std::string_view const sv{reinterpret_cast<char const*>(value.data()), value.size()};
        enum_domain const& domain = it->second;

        if (!domain.multi_value) {
            // Single-value: byte-exact whole-token match. No case folding, no
            // prefix matching (FR-009) — MatchType(574)=A must reject on a
            // codeset declaring A1..A5 but not bare A.
            if (domain.all_single_char) {
                // Tier-2 fast path: every declared code is 1 byte, so any
                // value of length != 1 cannot match (whole-token), and a
                // 1-byte value is a single mask bit test. Byte-exact-identical
                // to code_declared over an all-1-byte sorted set.
                return sv.size() == 1 &&
                       mask_has(domain.single_char_mask, static_cast<unsigned char>(sv[0]));
            }
            return code_declared(domain.codes, sv);
        }

        // Multi-value [FR-004]: tokenize on a single space (T018), requiring
        // EVERY token be declared. An empty token (double/trailing space)
        // is never a declared code, so it rejects.
        std::size_t start = 0;
        while (start <= sv.size()) {
            std::string_view const token = next_token(sv, start);
            bool declared = false;
            if (domain.all_single_char) {
                // Same fast path per token. A multi-char token cannot exist as
                // a declared code in an all-single-char set (guard: size != 1
                // ⇒ reject), and an empty token (size 0) rejects — byte-exact
                // with the fallback's "empty token is never declared".
                declared = token.size() == 1 &&
                           mask_has(domain.single_char_mask, static_cast<unsigned char>(token[0]));
            } else {
                declared = code_declared(domain.codes, token);
            }
            if (!declared) {
                return false;
            }
        }
        return true;
    }

private:
    friend class table_view_builder;

    // 098 (D-009 dialect overlay): test-only read access to the stores below goes
    // through ONE named friend, defined in tests/support/table_view_test_access.hpp
    // (never installed). Give it read accessors only; population stays
    // `table_view_builder`'s. Unconditional on purpose: a member gated behind a test
    // macro would make a test TU's table_view a different class from the library's,
    // an ODR violation (ill-formed, no diagnostic required).
    friend struct table_view_test_access;

    // ── Build-time population surface ────────────────────────────────────────
    // PRIVATE since fixpp#456: every caller reaches these through
    // `table_view_builder` (below), which is the type's only friend that
    // populates it. `Dictionary::as_table_view()` is deliberately NOT a friend — it
    // populates a builder like every other caller. Not part of the
    // validator-facing contract.
    //
    // Seam 2's friendship census is a DECLARATION count, and the pattern that
    // implements it is anchored at `^[[:space:]]*friend[[:space:]]+class` (the
    // recipe lives in the seal witness's header comment). That anchor cannot
    // match a `//`-prefixed line, so prose here — including this sentence — is
    // outside it by construction. Nothing needs to avoid the word.
    //
    // These methods mirror the test mock's builder surface; the builder's
    // forwarders preserve that spelling, so a migrated call site differs only in
    // the receiver's name. Chaining lives on `table_view_builder`, whose
    // forwarders return `table_view_builder&`; nothing chains on this band.

    // 101-inbound-reject-fidelity (research D1): records `tag` in the defined-tag store that
    // tag_defined() reads. Every population operation that names a tag calls this for each tag
    // it names, so a hand-built table defines every tag it was told anything about; an operation
    // that only forwards to another (add_valid, add_required, set_type, set_group_first) is
    // covered by the one it calls. Re-derive the set of callers by listing the private mutators
    // `table_view_builder` forwards to: a mutator added later calls it too. The exception is 100's
    // registration-only record stores (add_occurrence_group, add_section_group), which do not call
    // it, so tag_defined() is unchanged by them (100 FR-009); this rests on every
    // tag they are given being a field the dictionary declares, which the field-list fill marks
    // (TagDefined101's exact-set cells check it on each shipped dictionary).
    // It sets the tag's bit in `defined_bits_`, which `table_view_builder`'s constructor sized
    // before the first population operation, so it cannot throw; the store is written once,
    // from the bits, by `table_view_builder::build() &&`.
    void mark_defined(std::uint16_t tag) noexcept {
        defined_bits_[tag >> 6U] |= std::uint64_t{1} << (tag & 63U);
    }

    // One bit per value of the store's tag type.
    [[nodiscard]] static constexpr std::size_t defined_bit_words() noexcept {
        using tag_t = decltype(defined_tags_)::value_type;
        return (std::size_t{std::numeric_limits<tag_t>::max()} + 1U) / 64U;
    }

    // The seal (101 T067): writes the store from the bits, the defined tags in ascending order
    // at exact size (one allocation of the set bits' count), then releases the bits, so a built
    // view, and each copy of it, holds the sorted vector and no bit words. Load-time only, never
    // on the inbound path. Its one allocation comes before it writes any member, so a failure of
    // that allocation propagates out of `build() &&` with the builder's view unchanged.
    void seal_defined_tags() {
        std::size_t count = 0;
        for (auto const word : defined_bits_) {
            count += static_cast<std::size_t>(std::popcount(word));
        }
        std::vector<std::uint16_t> tags;
        tags.reserve(count);
        for (std::size_t w = 0; w < defined_bits_.size(); ++w) {
            for (auto bits = defined_bits_[w]; bits != 0; bits &= bits - 1U) {
                tags.push_back(static_cast<std::uint16_t>(
                    (w << 6U) | static_cast<std::size_t>(std::countr_zero(bits))));
            }
        }
        defined_tags_ = std::move(tags);
        defined_bits_ = std::vector<std::uint64_t>{};
    }

    void add_valid_tag(std::string_view msg_type, std::uint16_t tag) {
        mark_defined(tag);
        valid_[std::string{msg_type}].insert(tag);
    }

    void add_required_tag(std::string_view msg_type, std::uint16_t tag) {
        mark_defined(tag);
        required_[std::string{msg_type}].push_back(tag);
        valid_[std::string{msg_type}].insert(tag);
    }

    void set_field_type(std::uint16_t tag, field_type ft) {
        mark_defined(tag);
        types_[tag] = ft;
    }

    void add_group_member(std::uint16_t no_tag, std::uint16_t member_tag) {
        mark_defined(no_tag);
        mark_defined(member_tag);
        set_group_bit(no_tag);
        auto& members = group_members_[no_tag];
        for (auto const t : members) {
            if (t == member_tag) return;  // dedup
        }
        members.push_back(member_tag);
    }

    // fixpp#201: register `member_tag` as a DIRECT required member of group
    // `no_tag` (bare store). Does NOT add it to the member set — callers pair
    // this with add_group_member/set_group_first as needed.
    void add_group_required_member(std::uint16_t no_tag, std::uint16_t member_tag) {
        mark_defined(no_tag);
        mark_defined(member_tag);
        set_group_bit(no_tag);
        auto& req = group_required_members_[no_tag];
        for (auto const t : req) {
            if (t == member_tag) return;  // dedup
        }
        req.push_back(member_tag);
    }

    void add_valid(std::string_view msg_type, std::uint16_t tag) { add_valid_tag(msg_type, tag); }

    void add_required(std::string_view msg_type, std::uint16_t tag) {
        add_required_tag(msg_type, tag);
    }

    void set_type(std::uint16_t tag, field_type ft) { set_field_type(tag, ft); }

    // set_group_first: sets the first-delimiter tag AND adds it as a member
    // (mirrors the mock's set_group_first behaviour exactly).
    void set_group_first(std::uint16_t no_tag, std::uint16_t first) {
        set_group_bit(no_tag);
        group_first_[no_tag] = first;
        add_group_member(no_tag, first);
    }

    // Inserts an OWNED COPY of `value`'s bytes into `tag`'s code list (see
    // `enum_domain` above for why the table owns them). Sorted-on-insert and
    // deduped, so enum_valid's binary search is valid regardless of call order.
    void add_enum(std::uint16_t tag, std::string_view value) {
        mark_defined(tag);
        set_enum_bit(tag);
        auto& domain = enums_[tag];
        auto& codes = domain.codes;
        auto const pos = std::ranges::lower_bound(codes, value, code_less);
        if (pos == codes.end() || *pos != value) {
            codes.emplace(pos, value);  // std::string{value} — owned copy
        }
        // Tier-2 single-char mask maintenance (idempotent; safe on dup calls).
        // A 1-byte code sets its bit; ANY code with size != 1 (including the
        // empty string, were it ever inserted) permanently clears the
        // fast-path flag so the byte-exact `codes` fallback drives the check.
        if (value.size() == 1) {
            domain
                .single_char_mask[static_cast<std::size_t>(static_cast<unsigned char>(value[0])) >>
                                  6U] |=
                (std::uint64_t{1}
                 << (static_cast<std::size_t>(static_cast<unsigned char>(value[0])) & 63U));
        } else {
            domain.all_single_char = false;
        }
    }

    // T019 companion [FR-005]: the multi-value bit `add_enum` cannot itself
    // carry — without this, FR-004's tokenizer (T018) has no unit-level
    // witness that does not require a full XML load.
    void set_multi_value(std::uint16_t tag, bool multi = true) {
        mark_defined(tag);
        set_enum_bit(tag);
        enums_[tag].multi_value = multi;
    }

    // ── 063 Defect-A: context-scoped population surface ───────────────────
    // The `_ctx` operations name the ancestors' count tags, the group's own and the member.
    void mark_defined_ctx(std::span<std::uint16_t const> parent_path, std::uint16_t no_tag,
                          std::uint16_t member_tag) {
        for (auto const t : parent_path) {
            mark_defined(t);
        }
        mark_defined(no_tag);
        mark_defined(member_tag);
    }

    // Used EXCLUSIVELY by Dictionary::as_table_view() (dictionary.cpp) — the
    // hardening invariant documented on the context-aware accessors above
    // depends on real dictionaries registering HERE and ONLY here (never via
    // add_group_member/set_group_first).
    void add_group_member_ctx(std::string_view msg_type, std::span<std::uint16_t const> parent_path,
                              std::uint16_t no_tag, std::uint16_t member_tag) {
        mark_defined_ctx(parent_path, no_tag, member_tag);
        push_unique(ctx_entry(msg_type, parent_path, no_tag).members, member_tag);
    }

    // fixpp#201 context-scoped twin of add_group_required_member.
    void add_group_required_member_ctx(std::string_view msg_type,
                                       std::span<std::uint16_t const> parent_path,
                                       std::uint16_t no_tag, std::uint16_t member_tag) {
        mark_defined_ctx(parent_path, no_tag, member_tag);
        push_unique(ctx_entry(msg_type, parent_path, no_tag).required_members, member_tag);
    }

    // Mirrors set_group_first's "sets the delimiter AND adds it as a member"
    // behaviour, context-scoped.
    void set_group_first_ctx(std::string_view msg_type, std::span<std::uint16_t const> parent_path,
                             std::uint16_t no_tag, std::uint16_t first) {
        mark_defined_ctx(parent_path, no_tag, first);
        auto& entry = ctx_entry(msg_type, parent_path, no_tag);
        entry.group_first = first;
        push_unique(entry.members, first);
    }

    // 100 (research D2 "It is backed by"): the `group_ctx_` entry at the key, created
    // when absent, with `no_tag`'s `group_bit` and its "has a context key" bit set. The
    // three `_ctx` setters above reach `group_ctx_` only through it.
    group_ctx_entry& ctx_entry(std::string_view msg_type,
                               std::span<std::uint16_t const> parent_path, std::uint16_t no_tag) {
        set_group_bit(no_tag);
        set_ctx_key_bit(no_tag);
        return group_ctx_[make_group_ctx_key(msg_type, parent_path, no_tag)];
    }

    // Appends `tag` to `tags` unless it is already there (the `_ctx` setters' dedup and
    // the record stores' "without repeats").
    static void push_unique(std::vector<std::uint16_t>& tags, std::uint16_t tag) {
        if (std::ranges::find(tags, tag) == tags.end()) {
            tags.push_back(tag);
        }
    }

    // ── 100 (research D2): the registration-only record stores ─────────────────
    // Neither sets `group_bit` or the "has a context key" bitset, and neither
    // creates a `group_ctx_` key, so the context overloads above answer as before
    // (FR-009). Each sets the "has a record key" bit (W2 D-666-1, R-W2-9) before it
    // stores the record, so `wire_group_resolve`'s pre-filter never hides a stored
    // record; a bit whose record an allocation failure left unstored only costs that
    // pre-filter its skip. A second record at a key already held keeps the first. `members` is
    // stored without repeats, in the order given; the stores are the one place that
    // drops a repeat, so a loader's record may carry them.
    //
    // The per-occurrence store (arm 1 and the record lookup): one key per group
    // occurrence a declared message's expansion reaches, filled by
    // `Dictionary::as_table_view()` from the loaders' delimiter records.
    void add_occurrence_group(std::string_view msg_type, std::span<std::uint16_t const> parent_path,
                              std::uint16_t no_tag, group_record const& record) {
        set_record_key_bit(no_tag);
        add_record(occurrence_records_, make_group_ctx_key(msg_type, parent_path, no_tag), record);
    }

    // The section store (arm 2): a header or trailer group of the dictionary at
    // `(parent_path, no_tag)`, whatever the message type. Its key carries an empty
    // msg_type.
    void add_section_group(std::span<std::uint16_t const> parent_path, std::uint16_t no_tag,
                           group_record const& record) {
        set_record_key_bit(no_tag);
        add_record(section_records_, make_group_ctx_key({}, parent_path, no_tag), record);
    }

    // W2 D-666-2 (R-W2-10): records that `msg_type` declares `tag` at its root. See
    // `is_root_scalar`.
    void add_root_scalar(std::string_view msg_type, std::uint16_t tag) {
        mark_defined(tag);
        root_scalars_.insert(make_group_ctx_key(msg_type, {}, tag));
    }

    // Stores `record` without repeats at `key` unless `store` already holds the key;
    // the members and required members are copied only when the key is new. Strong
    // guarantee: the record is built before it is inserted, so a `std::bad_alloc` leaves
    // `store` as it was (tests/dictionary/test_100_record_store_oom.cpp).
    template <class Store>
    static void add_record(Store& store, group_ctx_key key, group_record const& record) {
        if (store.contains(key)) {
            return;
        }
        group_record stored{.delimiter = record.delimiter, .members = {}, .required = {}};
        for (auto const t : record.members) {
            push_unique(stored.members, t);
        }
        for (auto const t : record.required) {
            push_unique(stored.required, t);
        }
        store.emplace(std::move(key), std::move(stored));
    }

    // 081 Concern A (T009): registers `tag` as a FIXT framing tag with
    // structural type `ft`. Used EXCLUSIVELY by Dictionary::as_table_view()
    // for v50/v50sp1/v50sp2, and by its fixt_framing overloads for v40 to v44 as
    // well, from the baked FIXT11.xml-census-pinned constant. Does NOT touch
    // valid_/required_/types_ (D-1 invariant).
    void add_fixt_framing_tag(std::uint16_t tag, field_type ft) {
        mark_defined(tag);
        fixt_framing_tags_.insert(tag);
        fixt_framing_types_[tag] = ft;
    }

    // 098-dialect-overlay (FR-022): registers `tag` as a header tag the dictionary
    // declares. Used EXCLUSIVELY by Dictionary::as_table_view(), once per tag of the
    // metadata handle's declared header store. Grows `header_bits_` to the word
    // holding `tag`, at config time only.
    void add_header_tag(std::uint16_t tag) {
        mark_defined(tag);
        std::size_t const w = static_cast<std::size_t>(tag) >> 6U;
        if (w >= header_bits_.size()) {
            header_bits_.resize(w + 1, 0);
        }
        header_bits_[w] |= (std::uint64_t{1} << (static_cast<std::size_t>(tag) & 63U));
    }

    // fixpp#426: registers `length_tag`'s dictionary-declared Data partner, and on
    // as_table_view(fixt_framing, extra) each pair of `extra` after them (099, data-model
    // E-3). Used EXCLUSIVELY by Dictionary::as_table_view()'s forms. A zero `data_tag` is a
    // no-op (`length_pair_data_tag` already answers 0 for an unregistered
    // key), so callers need not pre-filter FieldRef::length_pair_data_tag==0.
    void set_length_pair_data_tag(std::uint16_t length_tag, std::uint16_t data_tag) {
        // Zero is the "no pair" answer of BOTH accessors, so it cannot be half of one:
        // storing 0 -> data would read back as a forward pair whose inverse says absent,
        // and the two directions could never agree again (Gate B r8 P-2). A zero
        // data_tag stays a silent no-op, which is what Dictionary::as_table_view()
        // relies on for every field with no declared partner.
        if (length_tag == 0 || data_tag == 0) {
            return;
        }
        // Strong guarantee (Gate B r6 M-2) at O(1) (Gate B r7 N-1): capture what this
        // call would overwrite, insert forward, and insert inverse under a rollback.
        // Only the two insertions can throw, and only when they need a NEW node; the
        // rollback is an erase (noexcept) or an assignment to a key that already
        // exists, whose mapped type is a std::uint16_t — no allocation either way. So
        // a failed allocation leaves both maps exactly as they were, and the "two
        // directions never disagree" invariant (Gate B r1 G-4) holds through it.
        //
        // ⚠️ An earlier revision took the obvious route — copy both maps, mutate the
        // copies, commit with nothrow moves. It is correct and it made
        // `Dictionary::as_table_view()` quadratic in the pair count: measured +26.3 %
        // on FIX42 and +10.4 % on FIX44 against the merge-base. Do not reintroduce it.
        std::uint16_t const displaced_data = length_pair_data_tag(length_tag);
        std::uint16_t const displaced_length = data_pair_length_tag(data_tag);

        length_pair_data_tag_[length_tag] = data_tag;
        try {
            data_pair_length_tag_[data_tag] = length_tag;
        } catch (...) {
            if (displaced_data == 0) {
                length_pair_data_tag_.erase(length_tag);
            } else {
                length_pair_data_tag_[length_tag] = displaced_data;
            }
            throw;
        }

        // Re-pairing either tag drops its old partner, so the two stay inverse. Both
        // erases are noexcept, and they run only once the pair itself has landed.
        if (displaced_data != 0 && displaced_data != data_tag) {
            data_pair_length_tag_.erase(displaced_data);
        }
        if (displaced_length != 0 && displaced_length != length_tag) {
            length_pair_data_tag_.erase(displaced_length);
        }
        mark_defined(length_tag);
        mark_defined(data_tag);
        // Last, so the flag never describes a pair that did not land.
        if (!fixpp::core::detail::is_standard_pair_tag(length_tag) &&
            !fixpp::core::detail::is_standard_pair_tag(data_tag)) {
            has_nonstandard_pair_ = true;
        }
    }

private:
    // O(log C) byte-exact, whole-token lookup over a sorted code list — no
    // case folding, no prefix matching. `token` is a slice of the caller's
    // buffer; no temporary std::string is constructed.
    // Heterogeneous comparator: orders owned codes against a wire-value slice
    // without materializing a std::string (enum_valid is allocation-free).
    // Transparent so std::ranges::lower_bound accepts it in both directions.
    struct code_less_t {
        using is_transparent = void;
        [[nodiscard]] bool operator()(std::string_view a, std::string_view b) const noexcept {
            return a < b;
        }
    };
    static constexpr code_less_t code_less{};

    [[nodiscard]] static bool code_declared(std::vector<std::string> const& codes,
                                            std::string_view token) noexcept {
        auto const lb = std::ranges::lower_bound(codes, token, code_less);
        return lb != codes.end() && std::string_view{*lb} == token;
    }

    // T018 [FR-014]: locate the next single-space-delimited token in `value`
    // starting at `start`, and advance `start` past it. Empty tokens are NOT
    // skipped — a double space or a trailing space yields an empty token
    // (never a declared code, so it rejects). Byte-for-byte QuickFIX
    // (DataDictionary.h:265-275) — required for interop parity, not merely
    // permitted; do not invent a more forgiving tokenizer.
    [[nodiscard]] static std::string_view next_token(std::string_view value,
                                                     std::size_t& start) noexcept {
        auto const space_pos = value.find(' ', start);
        std::string_view const token = (space_pos == std::string_view::npos)
                                           ? value.substr(start)
                                           : value.substr(start, space_pos - start);
        start = (space_pos == std::string_view::npos) ? value.size() + 1 : space_pos + 1;
        return token;
    }

    // Valid-tag set per msg_type (used by field_valid_for).
    // transparent hash+equality: find(string_view) is allocation-free
    // [const §VIII.5 / §XV.1 — on the validate-ON hot path].
    std::unordered_map<std::string, std::unordered_set<std::uint16_t>, string_hash, std::equal_to<>>
        valid_;

    // Required-tag list per msg_type (insertion order preserved; spans stable).
    // transparent hash+equality: find(string_view) is allocation-free
    // [const §VIII.5 / §XV.1 — on the validate-ON hot path].
    std::unordered_map<std::string, std::vector<std::uint16_t>, string_hash, std::equal_to<>>
        required_;

    // Group first-delimiter (no_tag → first member tag).
    std::unordered_map<std::uint16_t, std::uint16_t> group_first_;

    // Group member-tag lists (no_tag → member tags; spans stable).
    std::unordered_map<std::uint16_t, std::vector<std::uint16_t>> group_members_;

    // fixpp#201: DIRECT required-member lists (no_tag → required member tags;
    // spans stable). Bare store paralleling group_members_; the primary store
    // is group_ctx_entry.required_members (context-scoped).
    std::unordered_map<std::uint16_t, std::vector<std::uint16_t>> group_required_members_;

    // perf pre-filter over BOTH group stores (bare + context): bit `no_tag`
    // is set by EVERY population path that can make a group accessor answer
    // non-empty for that no_tag (set_group_first / add_group_member /
    // set_group_first_ctx / add_group_member_ctx — all four, so the filter
    // is exact for ANY population pattern, including context-only test
    // fixtures and the dictionary.cpp members.front() fallback case where
    // the bare loop skips a no_tag the ctx loop registers). A clear bit ⟹
    // both stores miss ⟹ the accessors' current behaviour is already
    // "return 0 / empty span" — the filter only skips the (string+path)
    // hash probes, never changes an answer. 8 KiB, value-init to zero.
    // NOTE for future editors: any NEW population path into group_first_ /
    // group_members_ / group_ctx_ MUST call set_group_bit(no_tag).
    // FOOTPRINT-VARIANT (Task B experiment): config-time-sized vector instead
    // of a fixed 8 KiB array — sized to (max populated no_tag>>6)+1 words, so
    // real dictionaries cost a few hundred bytes per table_view copy, not 8 KiB.
    // Hot-path reads stay alloc-free (bounds-check + index); growth is only in
    // set_group_bit at config time.
    std::vector<std::uint64_t> group_bits_;

    [[nodiscard]] bool group_bit(std::uint16_t no_tag) const noexcept {
        return test_bit(group_bits_, no_tag);
    }
    void set_group_bit(std::uint16_t no_tag) { set_bit(group_bits_, no_tag); }

    // 100: the read and the write of a bit store shaped as `group_bits_` is, sized to
    // the word of the highest set bit. Shared by `group_bits_` and `ctx_key_bits_`.
    [[nodiscard]] static bool test_bit(std::vector<std::uint64_t> const& bits,
                                       std::uint16_t tag) noexcept {
        std::size_t const w = static_cast<std::size_t>(tag) >> 6U;
        if (w >= bits.size()) {
            return false;  // beyond populated range ⟹ bit clear
        }
        return ((bits[w] >> (static_cast<std::size_t>(tag) & 63U)) & 1U) != 0U;
    }
    static void set_bit(std::vector<std::uint64_t>& bits, std::uint16_t tag) {
        std::size_t const w = static_cast<std::size_t>(tag) >> 6U;
        if (w >= bits.size()) {
            bits.resize(w + 1, 0);
        }
        bits[w] |= (std::uint64_t{1} << (static_cast<std::size_t>(tag) & 63U));
    }

    // 100 (research D2 "It is backed by"): bit `no_tag` is set exactly when some
    // `group_ctx_` key holds `no_tag`, by `ctx_entry`, through which every write to
    // `group_ctx_` goes, and nowhere else. Arm 3 of `group_registered` reads it, and
    // `wire_group_record` probes `group_ctx_` only under it (`wire_group_resolve` reads
    // it for both). Sized like `group_bits_`.
    std::vector<std::uint64_t> ctx_key_bits_;

    [[nodiscard]] bool ctx_key_bit(std::uint16_t no_tag) const noexcept {
        return test_bit(ctx_key_bits_, no_tag);
    }
    void set_ctx_key_bit(std::uint16_t no_tag) { set_bit(ctx_key_bits_, no_tag); }

    // W2 D-666-1 (fixpp#666; R-W2-9): bit `no_tag` is set when a per-occurrence or a
    // section record is added for `no_tag`, by `add_occurrence_group` and
    // `add_section_group` and nowhere else. `wire_group_resolve`'s pre-filter and
    // `count_tag_anywhere` read it. Sized like `group_bits_`.
    std::vector<std::uint64_t> record_key_bits_;

    [[nodiscard]] bool record_key_bit(std::uint16_t no_tag) const noexcept {
        return test_bit(record_key_bits_, no_tag);
    }
    void set_record_key_bit(std::uint16_t no_tag) { set_bit(record_key_bits_, no_tag); }

    // 100 (research D2 "Lookup order"): the definition the wire read uses for `no_tag`
    // in `(msg_type, parent_path)` when a record holds one, in order: the exact
    // `group_ctx_` key, the per-occurrence record, the section record. `nullopt` when
    // none does, and the caller then answers from the bare store. `group_ctx_` is
    // probed only under `ctx_key_bit`, which every `group_ctx_` key sets, so the skip
    // never changes an answer. `wire_group_member_tags` and `wire_group_first_field`
    // each project one field of it, after their `group_bit` pre-filter.
    struct wire_group_def {
        std::uint16_t delimiter = 0;
        std::span<std::uint16_t const> members;
        std::span<std::uint16_t const> required;
    };
    [[nodiscard]] std::optional<wire_group_def> wire_group_record(
        std::string_view msg_type, std::span<std::uint16_t const> parent_path,
        std::uint16_t no_tag) const noexcept {
        auto const query = make_ctx_query(msg_type, parent_path, no_tag);
        if (ctx_key_bit(no_tag)) {
            if (auto const it = group_ctx_.find(query); it != group_ctx_.end()) {
                return wire_group_def{.delimiter = it->second.group_first,
                                      .members = it->second.members,
                                      .required = it->second.required_members};
            }
        }
        if (auto const it = occurrence_records_.find(query); it != occurrence_records_.end()) {
            return wire_group_def{.delimiter = it->second.delimiter,
                                  .members = it->second.members,
                                  .required = it->second.required};
        }
        if (auto const it = section_records_.find(make_ctx_query({}, parent_path, no_tag));
            it != section_records_.end()) {
            return wire_group_def{.delimiter = it->second.delimiter,
                                  .members = it->second.members,
                                  .required = it->second.required};
        }
        return std::nullopt;
    }

    // 100 (research D2): the per-occurrence store, (msg_type, parent_path, no_tag) →
    // that occurrence's record, and the section store, ("", parent_path, no_tag) →
    // record. See `add_occurrence_group` / `add_section_group`. Written only while the
    // table is built, read-only afterwards, as `group_ctx_` is.
    std::unordered_map<group_ctx_key, group_record, group_ctx_hash, group_ctx_equal>
        occurrence_records_;
    std::unordered_map<group_ctx_key, group_record, group_ctx_hash, group_ctx_equal>
        section_records_;

    // W2 D-666-2 (R-W2-15): the root-scalar store, `(msg_type, tag)` as a depth-0 key with the tag
    // as `no_tag`, probed through `make_ctx_query` with `group_ctx_`'s transparent hash and
    // equality. Written only while the table is built.
    std::unordered_set<group_ctx_key, group_ctx_hash, group_ctx_equal> root_scalars_;

    // 063 Defect-A context-scoped store: (msg_type, parent_path, no_tag) →
    // {group_first, members}. Populated EXCLUSIVELY by
    // Dictionary::as_table_view() via add_group_member_ctx/set_group_first_ctx
    // — see the hardening-invariant comment on the context-aware accessors
    // above. transparent hash+equality: find(group_ctx_query{...}) is
    // allocation-free on the lookup path [pin#3-hash / const §VIII.5, §XV.1].
    std::unordered_map<group_ctx_key, group_ctx_entry, group_ctx_hash, group_ctx_equal> group_ctx_;

    // Global tag → field_type map (built once from Dictionary).
    std::unordered_map<std::uint16_t, field_type> types_;

    // perf pre-filter over enums_ (same exact-superset pattern as
    // group_bits_ above): bit `tag` is set by BOTH population paths
    // (add_enum / set_multi_value). A clear bit ⟹ enums_.find(tag) misses
    // ⟹ enum_valid's Floor-1 accept — the filter only skips the hash
    // probe, never changes an answer. NOTE for future editors: any NEW
    // population path into enums_ MUST call set_enum_bit(tag).
    std::vector<std::uint64_t> enum_bits_;  // FOOTPRINT-VARIANT: see group_bits_

    [[nodiscard]] bool enum_bit(std::uint16_t tag) const noexcept {
        std::size_t const w = static_cast<std::size_t>(tag) >> 6U;
        if (w >= enum_bits_.size()) {
            return false;  // beyond populated range ⟹ bit clear ⟹ Floor-1 accept
        }
        return ((enum_bits_[w] >> (static_cast<std::size_t>(tag) & 63U)) & 1U) != 0U;
    }
    void set_enum_bit(std::uint16_t tag) {
        std::size_t const w = static_cast<std::size_t>(tag) >> 6U;
        if (w >= enum_bits_.size()) {
            enum_bits_.resize(w + 1, 0);
        }
        enum_bits_[w] |= (std::uint64_t{1} << (static_cast<std::size_t>(tag) & 63U));
    }

    // T017/T019 (data-model.md Entity B): enum-domain table, tag → owned
    // sorted/deduped code list + multi-value bit. Populated by add_enum /
    // set_multi_value (Dictionary::as_table_view()) or directly by tests.
    // Immutable after construction; enum_valid()'s sole backing store.
    std::unordered_map<std::uint16_t, enum_domain> enums_;

    // 081 Concern A (data-model.md E-2): validator-private FIXT.1.1 framing
    // surface — deliberately SEPARATE from valid_/types_ above (D-1 load-
    // bearing invariant: field_valid_for/valid_tags_for/field_type_of stay
    // byte-identical). Populated ONLY by Dictionary::as_table_view() for
    // v50/v50sp1/v50sp2, and by its fixt_framing overloads for v40 to v44 as well,
    // from the baked census-pinned constant
    // (src/dictionary/fixt_framing_table.hpp). Read ONLY by the validator's
    // Step-1 gate (is_fixt_framing_tag) and type-check arm
    // (field_type_of_with_framing).
    std::unordered_set<std::uint16_t> fixt_framing_tags_;
    std::unordered_map<std::uint16_t, field_type> fixt_framing_types_;

    // fixpp#426 (design §3): Length tag -> its dictionary-declared Data
    // partner. Populated ONLY by Dictionary::as_table_view() from
    // FieldRef::length_pair_data_tag (see set_length_pair_data_tag above).
    std::unordered_map<std::uint16_t, std::uint16_t> length_pair_data_tag_;
    // fixpp#428: Data tag -> its Length partner; filled beside the map above.
    std::unordered_map<std::uint16_t, std::uint16_t> data_pair_length_tag_;
    // See has_nonstandard_pair(): set by set_length_pair_data_tag, never cleared.
    bool has_nonstandard_pair_ = false;

    // 098-dialect-overlay (FR-022, data-model §A.3): bit `tag` is set exactly for the
    // tags of the metadata handle's declared header store, by add_header_tag
    // (Dictionary::as_table_view()). The `group_bits_` shape: sized to the word of the
    // highest set tag, so a FIX 5.0 QuickFIX-XML view (empty header) holds no words.
    // is_header_tag() is its only reader.
    std::vector<std::uint64_t> header_bits_;

    // 101-inbound-reject-fidelity (research D1): the defined-tag store tag_defined() reads,
    // written in ascending order by `table_view_builder::build() &&`. A vector of tags rather
    // than a tag-space bitset: it is copied with every validator's table, and a bitset sized to
    // the tag space would cost every copy that much whatever the dictionary declares.
    std::vector<std::uint16_t> defined_tags_;
    // The build-time bits mark_defined sets (101 T067): sized by `table_view_builder`'s
    // constructor to defined_bit_words(), emptied by the seal, so a built view holds none.
    std::vector<std::uint64_t> defined_bits_;
};

// Move CONSTRUCTION is the property that became load-bearing when fixpp#456 deleted
// assignment: it is how `table_view_builder::build() &&` returns, how
// `std::optional<table_view>::emplace` seats a view, and how the by-value validator
// copy is moved into place. The move constructor's exception specification is
// INFERRED from the members (see its declaration), so whether those paths move
// nothrow is a property of every member rather than a promise this class made about
// itself — which is the whole reason the specification is left inferred.
//
// MEASURED on MSVC, and it decided FALSE — so the assertion that stood here is
// REMOVED, per the disposition `.specify/456-table-view-seal.md` §3.2/§7 wrote in
// advance for exactly this outcome. `L-456-2` records what it costs and names the
// members. The Microsoft STL does not declare its `unordered_map`/`unordered_set`
// move constructors `noexcept`, and this class holds such containers; `std::vector`,
// `std::string`, the hash/equal functors and the allocator are all fine, so it is
// the hash containers themselves, not anything this class does to them.
//
// ⛔ Do NOT restore an explicit `noexcept` on the move constructor to make this
// compile again. Since P1286R2 the explicit specification simply WINS over the
// inferred one, so it would not make the move any safer — it would only re-hide
// the fact on every lane. That mask is what `main` shipped, and removing it is how
// this was found.
//
// Re-derive per toolchain — the answer is a property of the STL, not of this file:
//   static_assert(std::is_nothrow_move_constructible_v<
//       std::unordered_map<std::uint16_t, std::uint16_t>>);

// ── fixpp#456: the mutation surface, as a distinct owning type ───────────────
// `table_view`'s mutators are private; this is the only way to reach them.
// It holds a `table_view` BY VALUE — a stack-local scaffold with no reference to
// anything — and `build() &&` moves that view out. No back-pointer, no lifetime
// edge, nothing to dangle.
//
// Shape (design §3.1 S1, §3.3):
//   table_view_builder b;
//   b.add_valid("D", 11);
//   b.set_field_type(11, field_type::String);
//   table_view const tv = std::move(b).build();
//
// ⚠️ `build()` is `&&`-qualified, so a NAMED builder must be spelled
// `std::move(b).build()` and the consumption is visible at the call site. The
// forwarders return `table_view_builder&` — an LVALUE — so a chained prvalue
// (`table_view_builder{}.add_valid(…).build()`) does NOT compile. That friction is
// deliberate; write two statements.
//
// ⚠️ There is deliberately no `table_view const& peek()` (design §5d item 4): the
// reference it returned would point into storage `build() &&` subsequently moves
// from. The three `const` readbacks below are SCALARS — nothing to escape — and
// exist for the witnesses that must assert state mid-build.
//
// `build()` performs NO consistency validation (L-456-1): a builder can still
// produce an internally inconsistent table (a group with members and no first
// field — B-384-2). The seal governs reachability, not consistency.
class table_view_builder {
public:
    // 101 (research D1, T067): sizes the view's defined-tag bits before any population
    // operation, so mark_defined cannot throw inside one.
    table_view_builder() { tv_.defined_bits_.resize(table_view::defined_bit_words()); }

    // ── the forwarders, each returning *this for chaining ───────────────────
    table_view_builder& add_valid_tag(std::string_view msg_type, std::uint16_t tag) {
        tv_.add_valid_tag(msg_type, tag);
        return *this;
    }

    table_view_builder& add_required_tag(std::string_view msg_type, std::uint16_t tag) {
        tv_.add_required_tag(msg_type, tag);
        return *this;
    }

    table_view_builder& set_field_type(std::uint16_t tag, field_type ft) {
        tv_.set_field_type(tag, ft);
        return *this;
    }

    table_view_builder& add_group_member(std::uint16_t no_tag, std::uint16_t member_tag) {
        tv_.add_group_member(no_tag, member_tag);
        return *this;
    }

    table_view_builder& add_group_required_member(std::uint16_t no_tag, std::uint16_t member_tag) {
        tv_.add_group_required_member(no_tag, member_tag);
        return *this;
    }

    table_view_builder& add_valid(std::string_view msg_type, std::uint16_t tag) {
        tv_.add_valid(msg_type, tag);
        return *this;
    }

    table_view_builder& add_required(std::string_view msg_type, std::uint16_t tag) {
        tv_.add_required(msg_type, tag);
        return *this;
    }

    table_view_builder& set_type(std::uint16_t tag, field_type ft) {
        tv_.set_type(tag, ft);
        return *this;
    }

    table_view_builder& set_group_first(std::uint16_t no_tag, std::uint16_t first) {
        tv_.set_group_first(no_tag, first);
        return *this;
    }

    table_view_builder& add_enum(std::uint16_t tag, std::string_view value) {
        tv_.add_enum(tag, value);
        return *this;
    }

    table_view_builder& set_multi_value(std::uint16_t tag, bool multi = true) {
        tv_.set_multi_value(tag, multi);
        return *this;
    }

    table_view_builder& add_group_member_ctx(std::string_view msg_type,
                                             std::span<std::uint16_t const> parent_path,
                                             std::uint16_t no_tag, std::uint16_t member_tag) {
        tv_.add_group_member_ctx(msg_type, parent_path, no_tag, member_tag);
        return *this;
    }

    table_view_builder& add_group_required_member_ctx(std::string_view msg_type,
                                                      std::span<std::uint16_t const> parent_path,
                                                      std::uint16_t no_tag,
                                                      std::uint16_t member_tag) {
        tv_.add_group_required_member_ctx(msg_type, parent_path, no_tag, member_tag);
        return *this;
    }

    table_view_builder& set_group_first_ctx(std::string_view msg_type,
                                            std::span<std::uint16_t const> parent_path,
                                            std::uint16_t no_tag, std::uint16_t first) {
        tv_.set_group_first_ctx(msg_type, parent_path, no_tag, first);
        return *this;
    }

    // 100 (research D2): the two registration-only record stores.
    table_view_builder& add_occurrence_group(std::string_view msg_type,
                                             std::span<std::uint16_t const> parent_path,
                                             std::uint16_t no_tag, group_record const& record) {
        tv_.add_occurrence_group(msg_type, parent_path, no_tag, record);
        return *this;
    }

    table_view_builder& add_section_group(std::span<std::uint16_t const> parent_path,
                                          std::uint16_t no_tag, group_record const& record) {
        tv_.add_section_group(parent_path, no_tag, record);
        return *this;
    }

    // W2 D-666-2 (R-W2-14): declares `tag` a root-level field of `msg_type`, so the validator
    // takes it as a plain field at that root where the table registers no group for it there.
    table_view_builder& add_root_scalar(std::string_view msg_type, std::uint16_t tag) {
        tv_.add_root_scalar(msg_type, tag);
        return *this;
    }

    table_view_builder& add_fixt_framing_tag(std::uint16_t tag, field_type ft) {
        tv_.add_fixt_framing_tag(tag, ft);
        return *this;
    }

    table_view_builder& add_header_tag(std::uint16_t tag) {
        tv_.add_header_tag(tag);
        return *this;
    }

    table_view_builder& set_length_pair_data_tag(std::uint16_t length_tag, std::uint16_t data_tag) {
        tv_.set_length_pair_data_tag(length_tag, data_tag);
        return *this;
    }

    // 101-inbound-reject-fidelity (research D1): the dictionary-built fill's entry point.
    // `Dictionary::build_table_view` names here every field its dictionary declares, so a
    // declared field no message reaches is defined. Names no message, type or role.
    table_view_builder& add_defined_tag(std::uint16_t tag) {
        tv_.mark_defined(tag);
        return *this;
    }

    // ── scalar readbacks, for the witnesses that assert BETWEEN mutations ─────
    // Scalars by design: a reference-returning accessor would alias storage that
    // `build() &&` moves from. See the `peek()` refusal above.
    [[nodiscard]] std::uint16_t length_pair_data_tag(std::uint16_t length_tag) const noexcept {
        return tv_.length_pair_data_tag(length_tag);
    }

    [[nodiscard]] std::uint16_t data_pair_length_tag(std::uint16_t data_tag) const noexcept {
        return tv_.data_pair_length_tag(data_tag);
    }

    [[nodiscard]] bool has_nonstandard_pair() const noexcept { return tv_.has_nonstandard_pair(); }

    // W2 D-666-2: `table_view::count_tag_anywhere` on the table built so far.
    // `Dictionary::as_table_view()` filters the root-scalar store with it.
    [[nodiscard]] bool count_tag_anywhere(std::uint16_t no_tag) const noexcept {
        return tv_.count_tag_anywhere(no_tag);
    }

    // Consumes the builder. The move is a member-to-return move, so NRVO cannot
    // apply; C++17 guaranteed elision then makes the caller's own return free.
    // 101 (research D1): seals the defined-tag store first. A throw from the seal's allocation
    // leaves the builder unchanged. The move after it can throw where
    // `std::is_nothrow_move_constructible_v<table_view>` is false; a builder whose `build()`
    // threw at that step is sealed, with its bits released, and is not to be reused.
    [[nodiscard]] table_view build() && {
        tv_.seal_defined_tags();
        return std::move(tv_);
    }

private:
    table_view tv_;
};

}  // namespace fixpp::dict
