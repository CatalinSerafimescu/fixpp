#pragma once
// SPDX-License-Identifier: AGPL-3.0-or-later
// include/fixpp/wire/validator.hpp
// [2b §4.6]/[2b §6.5] Validator interface + the dictionary_driven_validator
// default. Shape oracle: specs/004-wire-codec/contracts/validator.hpp.
// Authority: .specify/2b-wire.md v0.2.
//
// EXACTLY 5 pure-virtual ([const §XIV.2] cap satisfied directly). The default
// dictionary_driven_validator holds a fixpp::dict::table_view BY VALUE — there
// is NO virtual wire/->dict/ runtime edge (SC-007): the validator calls the
// value type's *non-virtual* members.
//
// table_view-seam note (041-validation-gate-wiring, 2026-06-16): T009 promotes
// fixpp::dict::table_view from test-mock-only to a production header
// (include/fixpp/dict/table_view.hpp). The forward-declaration seam is CLOSED;
// this header now includes the complete production types directly. Test TUs
// that previously included the mock BEFORE this header for the single-
// definition-rule are updated: the mock is no longer the sole definition.
// dictionary_driven_validator remains HEADER-ONLY; all 5 overrides are inline
// below and are instantiated wherever a complete table_view exists (now in
// both production TUs via Dictionary::as_table_view() and test TUs).
//
// 101-inbound-reject-fidelity D2 supersedes the step order below Step 0: see validate()'s
// algorithm list.
//
// 099-fixt-appl-version-validation (data-model E-4, FR-008): dictionary_driven_validator gains a
// non-virtual validate() taking the session dictionary's table as an envelope, and table(). Neither
// is on `Validator`, and the class's layout does not move.
//
// §XV.9 guard: table_view.hpp and field_type.hpp have deliberately minimal
// include graphs (no mutex, no heavy asio) — see their file headers.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fixpp/core/decimal_alias.hpp>    // fixpp::decimal_t
#include <fixpp/core/decimal_helpers.hpp>  // core::detail::trap_throw (C1)
#include <fixpp/core/error.hpp>
#include <fixpp/dict/version_profile.hpp>  // is_route_answered_header_tag (099)
#include <memory_resource>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include "parser.hpp"    // MessageView<Mode>, access_mode
#include "tag_scan.hpp"  // accumulate_bounded (W-P3-1 declared_count bound)

// T009 (041-validation-gate-wiring): complete-type includes replacing the
// forward-declaration seam. §XV.9 guard confirmed: table_view.hpp and
// field_type.hpp include only cstdint/span/string_view/unordered_map/vector
// + field_ref.hpp — no mutex, no shared_mutex, no asio heavy headers.
#include <fixpp/dict/field_type.hpp>
#include <fixpp/dict/table_view.hpp>

namespace fixpp::wire {

// Record the offending tag for FR-006's RefTagID(371), when the caller asked
// for it. A null `out` is the "don't care" sentinel, so every failure site can
// report unconditionally without repeating the guard.
inline void set_ref_tag(std::uint16_t* out, std::uint16_t tag) noexcept {
    if (out != nullptr) {
        *out = tag;
    }
}

// 092 (data-model E-5, FR-012): the error for a field walk whose iterator
// reports a fault (never `none` here). A malformed tag has no tag to report, so
// RefTagID stays untouched; a Length/Data mismatch reports the Length tag.
template <class FieldIterator>
[[nodiscard]] core::expected_t<void> field_fault_error(FieldIterator const& it,
                                                       std::uint16_t* ref_tag_out) noexcept {
    if (it.fault() == field_fault::length_data_mismatch) {
        set_ref_tag(ref_tag_out, it.fault_length_tag());
        return core::expected_t<void>{std::unexpect, core::error::wire_length_data_mismatch};
    }
    return core::expected_t<void>{std::unexpect, core::error::wire_invalid_tag_number};
}

// [2b §4.6] runtime-virtual validation plugin. EXACTLY 5 pure-virtual.
class Validator {
public:
    Validator() noexcept = default;
    Validator(Validator const&) = default;
    Validator(Validator&&) noexcept = default;
    Validator& operator=(Validator const&) = default;
    Validator& operator=(Validator&&) noexcept = default;
    virtual ~Validator() noexcept = default;

    // Unconditional validate over every dictionary-known field present in
    // `msg` (NOT per-accessor). Working set is drawn from `scratch_mr`.
    //
    // `ref_tag_out` (075 T020a, FR-006 RefTagID delivery): REQUIRED parameter
    // (not defaulted — a default on a virtual is statically bound per-call-
    // site, not inherited, so a default here would silently NOT apply through
    // a base-class call; [[feedback_noexcept_boundary_user_callback_terminate]]-
    // class trap, same "virtual defaults are a trap" family). Pass `nullptr`
    // when the caller does not need per-tag provenance. On failure, an
    // implementation SHOULD write the offending tag to `*ref_tag_out` (when
    // non-null) IF AND ONLY IF a specific tag is genuinely known at the
    // failure site; otherwise it MUST leave `*ref_tag_out` untouched (never
    // invent a tag). On success, `*ref_tag_out` is left untouched.
    [[nodiscard]] virtual core::expected_t<void> validate(
        MessageView<access_mode::Index> const& msg, std::pmr::memory_resource* scratch_mr,
        std::uint16_t* ref_tag_out) const noexcept = 0;

    [[nodiscard]] virtual core::expected_t<void> validate_field(
        std::uint16_t tag, std::span<const std::byte> value) const noexcept = 0;

    [[nodiscard]] virtual std::span<std::uint16_t const> required_fields(
        std::string_view msg_type) const noexcept = 0;

    [[nodiscard]] virtual bool field_valid_for(std::string_view msg_type,
                                               std::uint16_t tag) const noexcept = 0;

    [[nodiscard]] virtual std::uint16_t group_first_field(std::uint16_t no_tag) const noexcept = 0;
};

// [const §XIV.2] cap = 5. The five pure-virtual above are the only pure
// virtuals; asserted structurally by tests/wire/validator_domain_test.cpp.
static_assert(std::is_abstract_v<Validator>, "[const §XIV.2] cap = 5");

// [2b §6.5] full per-version default. Holds dict::table_view BY VALUE; the
// per-version behaviour is data-driven by the held table_view (v42/v44/
// v50sp2/vt11). final ⇒ no further virtual extension.
//
// HEADER-ONLY (see table_view-seam note at top): the ctor + all 5 overrides
// are defined inline so the class is materialised only where a complete
// table_view exists (test TUs). Bodies land in T046 (Phase C).
class dictionary_driven_validator final : public Validator {
public:
    // fixpp#486 (`.specify/495-493-486-dict-reify-copy.md` §5): the exception
    // specification follows `table_view`'s own move. Where that move can allocate
    // (MSVC), an allocation failure in the member move propagates as bad_alloc to
    // the caller instead of terminating inside a `noexcept` body. `table_view`'s
    // own move specification stays inferred (its ⛔ note); only this constructor
    // changes. Pinned two-sided by tests/wire/validator_domain_test.cpp.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    explicit dictionary_driven_validator(fixpp::dict::table_view dict) noexcept(
        std::is_nothrow_move_constructible_v<fixpp::dict::table_view>)
        : dict_{std::move(dict)} {}

    // [2b §6.5] Unconditional validation over every field present in `msg`.
    // Algorithm (per spec):
    //   0. Header order (the first field after 8 and 9 is 35), then the
    //      MsgType: one the table does not define → wire_invalid_msg_type
    //      (101 D2), no RefTagID.
    //   1. Iterate each field via begin/end; for each, in this order (108 D5
    //      supersedes 101 D2's membership-first walk), the first fault deciding:
    //      a. Empty value     → wire_field_value_empty
    //      b. Type structural → wire_invalid_field_format, or for a Float
    //                           wire_field_value_truncated (precision loss) and
    //                           wire_field_value_out_of_range (decimal_overflow)
    //      c. Enum violation  → wire_field_value_out_of_range
    //      d. Tag outside the message → wire_unexpected_tag when the table
    //         defines it, wire_undefined_tag when it does not (101 D2)
    //   2. Required-fields scan: framing tags 8/9/10 treated as implicitly
    //      satisfied; remaining required tags probed via msg.get().
    //      Missing → wire_required_field_missing (38).
    // Zero-heap working set: O(1) stack only — required presence is probed via
    // the OffsetTable (msg.get(), O(log n)), so no seen[] bitmap is allocated;
    // scratch_mr is threaded only to the Float/decimal parse path. Well within
    // the ≤ ~600 B [2b §6.5] working-set bound (no new/delete on any path).
    [[nodiscard]] core::expected_t<void> validate(
        MessageView<access_mode::Index> const& msg, std::pmr::memory_resource* scratch_mr,
        std::uint16_t* ref_tag_out) const noexcept override {
        return validate(msg, scratch_mr, ref_tag_out, nullptr);
    }

    // 099-fixt-appl-version-validation (data-model E-4, FR-008): the same walk, with the session
    // dictionary's table as `envelope` on a route whose table is another one. Step 1 asks first,
    // for each field, whether the envelope's header declares the tag and the route does not answer
    // it (dict::is_route_answered_header_tag). If so the tag passes membership and its enum and
    // type are checked against the envelope, whatever the routed table declares for it, wherever in
    // the frame it appears. A null envelope is the walk the virtual runs: the branch that chooses
    // is outside the field loop, so that walk pays nothing per field. Passed per call and not held,
    // since one validator serves many sessions; `scratch_mr` and `ref_tag_out` are the caller's, so
    // a validator shared across strands writes nothing of its own.
    [[nodiscard]] core::expected_t<void> validate(
        MessageView<access_mode::Index> const& msg, std::pmr::memory_resource* scratch_mr,
        std::uint16_t* ref_tag_out, fixpp::dict::table_view const* envelope) const noexcept {
        std::string_view const msg_type = msg.msg_type();
        // fixpp#426 (design §3): walk with THIS validator's own dict_hooks,
        // not `msg`'s — `msg` may be dict-free even when `dict_` is not (or
        // vice versa), and the field walk must split Length+Data pairs by
        // the SAME dictionary every other Step below reads through.
        auto const hooks = dict_hooks::for_table_view(dict_);
        using iter_t = MessageView<access_mode::Index>::field_iterator;

        // 092 T062a (FR-012, owner ruling on a failed-build view): a failed
        // build leaves msg_type() empty, so the MsgType check below would refuse
        // the frame before a walk met the fault. When the build
        // failed, walk to the end or the first fault and report the fault the
        // same way E-5 does. A build that failed for another reason (out of
        // memory, the offset-table cap) leaves a walk with no fault, and then
        // validate falls through unchanged. A successful build costs only the
        // build_status() branch.
        if (!msg.offsets().build_status().has_value()) {
            iter_t scan{msg.bytes(), 0, &hooks};
            iter_t const scan_end{msg.bytes(), msg.bytes().size(), &hooks};
            while (!(scan == scan_end) && scan.fault() == field_fault::none) {
                ++scan;
            }
            if (scan.fault() != field_fault::none) {
                return field_fault_error(scan, ref_tag_out);
            }
        }

        // ── Step 0: header-order check ([2b §6.5.1], W-002) ─────────────
        // FIX standard-header order: 8(BeginString), 9(BodyLength), 35(MsgType)
        // must appear as the first three fields in document order. Tags 8 and 9
        // are already verified positionally by the Framer; here we check that
        // the first non-framing entry in the offset table is tag 35.
        {
            constexpr std::uint16_t kBeginStringH = 8;
            constexpr std::uint16_t kBodyLengthH = 9;
            constexpr std::uint16_t kCheckSumH = 10;
            constexpr std::uint16_t kMsgType = 35;
            auto const ents = msg.offsets().entries();
            // Find the first entry that is not a framing tag.
            for (auto const& e : ents) {
                if (e.tag == kBeginStringH || e.tag == kBodyLengthH || e.tag == kCheckSumH) {
                    continue;  // skip framing — they are order-guaranteed by Framer
                }
                // First non-framing field must be MsgType (35).
                if (e.tag != kMsgType) {
                    return core::expected_t<void>{std::unexpect,
                                                  core::error::wire_header_out_of_order};
                }
                break;
            }
        }

        // ── The MsgType check (101 D2: the algorithm list above) ─────────
        // The view is fetched once and Step 1 reuses it, so a validated
        // message pays one valid_.find(msg_type).
        auto const valid_tags = dict_.valid_tags_for(msg_type);
        if (!valid_tags.found()) {
            return core::expected_t<void>{std::unexpect, core::error::wire_invalid_msg_type};
        }

        // ── Step 1: iterate every present field ──────────────────────────
        // Hoist (perf): `field_valid_for(msg_type, tag)` would re-hash the
        // loop-invariant msg_type per field, so the walk below tests membership
        // in the view fetched above instead.
        iter_t const begin{msg.bytes(), 0, &hooks};
        iter_t const end{msg.bytes(), msg.bytes().size(), &hooks};
        auto const fields =
            envelope == nullptr
                ? check_fields<false>(begin, end, valid_tags, scratch_mr, ref_tag_out, nullptr)
                : check_fields<true>(begin, end, valid_tags, scratch_mr, ref_tag_out, envelope);
        if (!fields) {
            return fields;
        }

        // ── Step 2: required-fields scan ─────────────────────────────────
        // Tags 8/9/10 are guaranteed present by the framer; skip them.
        constexpr std::uint16_t kBeginString = 8;
        constexpr std::uint16_t kBodyLength = 9;
        constexpr std::uint16_t kCheckSum = 10;

        auto const req = dict_.required_fields(msg_type);
        for (auto const req_tag : req) {
            if (req_tag == kBeginString || req_tag == kBodyLength || req_tag == kCheckSum) {
                continue;  // framing-guaranteed — always present
            }
            if (!msg.get(req_tag).has_value()) {
                set_ref_tag(ref_tag_out, req_tag);
                return core::expected_t<void>{std::unexpect,
                                              core::error::wire_required_field_missing};
            }
        }

        // ── Step 3: repeating-group structure check (/clarify Q2) ────────
        // For each group declared in the dictionary (identified by the count
        // field no_tag and its first-delimiter delim_tag), verify:
        //   (a) the declared count matches the actual first-delimiter occurrences
        //   (b) the first field after the count field is the delimiter (not a
        //       different field injected before the first instance)
        // Walk the offset table entries in document order.
        //
        // 072 FR-010 (L-063-3): nesting-aware, query-before-push recursive group
        // validation. The pre-072 walk was FLAT — it iterated every entry and
        // queried each group at the ROOT context (`{msg_type, path=[]}`), so a
        // genuinely NESTED reused group missed the context store and degraded to
        // the bare-`no_tag` (first-seen) resolution, and its hand-rolled
        // `seen_in_instance` boundary heuristic had no notion of nesting depth
        // (could not span a multi-entry nested group). `validate_group_level`
        // (the level scanner) + `consume_group` (the single-occurrence consumer,
        // Gate B r2 split) below resolve each candidate group under its REAL
        // parent path first, then push the group's own no_tag only to recurse
        // into a nested child — so typed read and strict validation now agree
        // on depth-≥2 membership.
        auto const ents = msg.offsets().entries();
        group_context const root_ctx{.msg_type = msg_type};  // depth 0, empty parent path
        auto const grp = envelope == nullptr
                             ? validate_group_level<false>(ents, root_ctx, msg.bytes().data(), 0,
                                                           ents.size(), ref_tag_out, nullptr)
                             : validate_group_level<true>(ents, root_ctx, msg.bytes().data(), 0,
                                                          ents.size(), ref_tag_out, envelope);
        if (!grp) {
            return core::expected_t<void>{std::unexpect, grp.error()};
        }

        return {};
    }

    // W2 R-W2-35 (2): the pre-W2 public signatures, kept as forwarders so a caller that names them
    // through this installed header still compiles. `consume_group` consumes one group occurrence
    // with the resolver walk (D-666-1); `validate_group_level` scans the message's root level with
    // no envelope. Both run the walks `validate()` runs, documented on the private templates below.
    // `validate_group_level` is for a ROOT context only (R-W2-44 (3)): its wrong-level steps ask
    // root questions whatever `ctx.parent_path` says, so with a nested context it can refuse
    // (`wire_unexpected_tag`) a count tag that is a plain member at that level.
    [[nodiscard]] core::expected_t<std::size_t> consume_group(
        std::span<OffsetTable::entry const> ents, group_context const& ctx,
        std::byte const* frame_base, std::size_t pos, std::size_t end,
        std::uint16_t* ref_tag_out) const noexcept {
        return consume_group<group_walk::resolver>(ents, ctx, frame_base, pos, end, ref_tag_out);
    }

    [[nodiscard]] core::expected_t<std::size_t> validate_group_level(
        std::span<OffsetTable::entry const> ents, group_context const& ctx,
        std::byte const* frame_base, std::size_t begin, std::size_t end,
        std::uint16_t* ref_tag_out) const noexcept {
        return validate_group_level<false>(ents, ctx, frame_base, begin, end, ref_tag_out, nullptr);
    }

private:
    // W2 D-666-2 (§5.4): the two walks `consume_group` runs: the resolver walk (D-666-1) and the
    // base walk the base-verdict step starts (R-W2-17).
    enum class group_walk : std::uint8_t { resolver, base };

    // 072 FR-010 (L-063-3), Gate B r2 fix: consumes EXACTLY ONE group occurrence
    // — the group whose count field sits at `ents[pos]` — validating its
    // declared instances and recursing into nested children via `consume_group`
    // itself (one nested-group call per nested occurrence, never a level scan),
    // and returns the entry index one-PAST this group's last instance. `ctx` is
    // the group's PARENT context (query-before-push: resolved under `ctx`
    // first; `ctx.pushed(no_tag)` is formed only to recurse into a nested
    // child, mirroring `consume_group_extent` / the typed accessor's
    // `group_ctx.pushed(no_tag)`). Pre-fix, this "consume ONE nested group"
    // job was done by `validate_group_level` itself, which was ALSO a level
    // scanner (`while (i < end)` over the whole remaining range), so a
    // recursive "consume this nested group" call kept scanning past its own
    // group's extent into sibling fields / later parent instances (Gate B r2
    // P2: a multi-instance parent containing a nested group, e.g. 296=2 each
    // with its own nested 295, had the first instance's 295-recursion swallow
    // BOTH instances and return i=end, under-counting 296's actual_count against
    // declared_count=2 -> false-reject). Recursion depth is bounded by the
    // group_context K=16 clamp (nested descent stops past depth 16, the same
    // level beyond which membership context cannot be represented), so stack
    // use is O(min(depth,16)) with no heap.
    // `ref_tag_out` (075 T020a): non-owning, threaded through from validate();
    // may be nullptr. Set to `delim_tag` at the two wire_required_field_missing
    // returns below — the known-missing tag is the group's own delimiter field
    // (either its first instance never opened, or a declared instance never
    // materialised).
    // W2 D-666-1 (fixpp#666, .specify/665-736-group-context.md §5.3): the group's
    // delimiter, members and required members come from ONE
    // `table_view::wire_group_resolve` call under `ctx`, the resolver the read asks,
    // and both nested probes below ask the same resolver under the child path, so
    // the validator registers and defines a group wherever the read does.
    // W2 D-666-2 (§5.4, R-W2-17): `kWalk == group_walk::base` is the base walk the root
    // scanner's base-verdict step starts: the definition and both nested probes come from the
    // three-argument context overloads (`group_first_field`, `group_member_tags`,
    // `group_required_members`), at every level of that group.
    template <group_walk kWalk>
    [[nodiscard]] core::expected_t<std::size_t> consume_group(
        std::span<OffsetTable::entry const> ents, group_context const& ctx,
        std::byte const* frame_base, std::size_t pos, std::size_t end,
        std::uint16_t* ref_tag_out) const noexcept {
        std::span<std::uint16_t const> const parent_path{ctx.parent_path.data(), ctx.depth};
        std::uint16_t const no_tag = ents[pos].tag;
        auto const def = group_definition<kWalk>(ctx.msg_type, parent_path, no_tag);
        // A registered answer that names no members is consumed as the read consumes
        // it: OffsetTable::group_resolved's step 5 finds no member after the count and
        // answers "present, zero instances", whatever the count. One that names members
        // and no delimiter (a hand-built table that registers members and no first
        // field, B-384-2) gives no instance rule to check, so it keeps the pre-W2
        // verdict, a plain count field (R-W2-57), where the read splits on the wire's
        // own first member. In both, only the count field is consumed, before the count
        // is parsed. The base walk keeps the base's reading of its definition.
        if constexpr (kWalk == group_walk::resolver) {
            if (def.members.empty() || def.delimiter == 0) {
                return pos + 1;
            }
        }
        std::uint16_t const delim_tag = def.delimiter;
        // Saturate at UINT32_MAX (W-P3-1) so an over-declared count cannot
        // wrap down to the real instance count and spuriously pass.
        std::span<std::byte const> const count_bytes{frame_base + ents[pos].offset,
                                                     ents[pos].length};
        std::uint32_t const declared_count = fixpp::wire::parse_bounded_u32(count_bytes);
        std::size_t i = pos + 1;  // past the count field
        if (declared_count == 0) {
            return i;  // zero-count group: nothing to verify, nothing consumed
        }
        // First instance must open with the delimiter.
        if (i >= end || ents[i].tag != delim_tag) {
            set_ref_tag(ref_tag_out, delim_tag);
            return core::expected_t<std::size_t>{std::unexpect,
                                                 core::error::wire_required_field_missing};
        }
        auto const member_tags = def.members;
        auto const is_member = [&](std::uint16_t tag) noexcept {
            return std::ranges::any_of(member_tags,
                                       [tag](std::uint16_t const m) { return m == tag; });
        };
        // Child context = this level + this group's own no_tag, used ONLY to
        // recurse into nested children. `pushed` clamps at K=16 (child.depth
        // == ctx.depth means the cap was hit -> stop descending).
        group_context const child = ctx.pushed(no_tag);
        bool const can_descend = child.depth > ctx.depth;
        std::span<std::uint16_t const> const child_path{child.parent_path.data(), child.depth};

        // fixpp#201 (T004, dynamic-width): every DIRECT `required='Y'` member
        // of this group must appear in EVERY instance (QuickFIX
        // checkHasRequired, per-instance). `required_out` no longer leaks
        // these to the message-level scan (Step 2); they are enforced here
        // instead. Presence is tracked in a fixed-capacity multi-word bitset
        // (`kReqMaskWords` * 64 bits) — generous headroom over the
        // census-measured real max of 0-3 direct required members per group
        // (data-model.md "Group-instance membership check state", FR-004) —
        // stack-only, no allocation. Fail-CLOSED (Article XV) above capacity:
        // a group this wide is REJECTED outright rather than silently
        // skipping the check, replacing the prior <= 64 fail-open skip.
        auto const req_members = def.required;
        static constexpr std::size_t kReqMaskWords = 4;  // 256-bit headroom
        static constexpr std::size_t kReqMaskCapacity = kReqMaskWords * 64;
        if (req_members.size() > kReqMaskCapacity) {
            set_ref_tag(ref_tag_out, delim_tag);
            return core::expected_t<std::size_t>{std::unexpect,
                                                 core::error::wire_required_field_missing};
        }
        bool const check_required = !req_members.empty();
        using req_mask_t = std::array<std::uint64_t, kReqMaskWords>;
        auto const req_bit_index = [&](std::uint16_t tag) noexcept -> std::size_t {
            for (std::size_t k = 0; k < req_members.size(); ++k) {
                if (req_members[k] == tag) {
                    return k;
                }
            }
            return req_members.size();  // sentinel: not a required member
        };
        auto const mark_bit = [](req_mask_t& mask, std::size_t k) noexcept {
            mask[k / 64] |= (std::uint64_t{1} << (k % 64));
        };
        req_mask_t full_mask{};
        {
            std::size_t const n = req_members.size();
            for (std::size_t w = 0; w < n / 64; ++w) {
                full_mask[w] = ~std::uint64_t{0};
            }
            if (std::size_t const rem = n % 64; rem != 0) {
                full_mask[n / 64] = (std::uint64_t{1} << rem) - 1;
            }
        }

        // The delimiter's bit index is invariant across every instance of this
        // group — resolve it once (079 T021 simplify: was re-scanned per
        // instance). `req_members.size()` is the "not a required member" sentinel.
        std::size_t const delim_k = check_required ? req_bit_index(delim_tag) : req_members.size();

        // 083 /simplify: HOISTED out of the per-instance loop below. The probe's
        // key — `ctx.msg_type`, `child_path`, `delim_tag` — is fixed for this
        // whole `consume_group` call, so re-running it per instance repeated a
        // string_view + path-span hash for an answer that cannot change. Same
        // class of redundancy as the one fixed in `validate_group_grammar`
        // (src/capi/message_write.cpp), and the same one the `delim_k` hoist
        // immediately above already avoids for the required-member index — this
        // new probe simply had not been given the same treatment, which is the
        // half-restructure shape: one symmetric site fixed, its twin missed.
        bool const delim_opens_nested_group =
            can_descend && opens_group<kWalk>(ctx.msg_type, child_path, delim_tag);

        std::uint32_t actual_count = 0;
        while (i < end && ents[i].tag == delim_tag) {
            req_mask_t seen_mask{};
            if (check_required && delim_k < req_members.size()) {
                mark_bit(seen_mask, delim_k);
            }
            // Query-before-consume (C-4.1/C-4.2): is the instance-opening
            // delimiter itself a nested group's count tag in child context?
            // Same shape as the post-delimiter descent in the member loop
            // below, applied at the delimiter position instead of a later
            // member position — a symmetry repair, no new mechanism.
            // `can_descend` is the existing K=16 depth guard (C-4.3):
            // unchanged, no new recursion limit; at the cap this falls to
            // the `else ++i` branch (non-recursive), so termination of
            // THIS while loop does not depend on the recursive call ever
            // returning `i` unchanged. `seen_mask`/`delim_k` above marks
            // the delimiter's own required-bit against THIS group's
            // `req_members` before any descent (C-5.2); the nested call
            // builds an independent mask from the nested group's own
            // `req_members`, so the two never interact.
            if (delim_opens_nested_group) {
                auto const nested =
                    consume_group<kWalk>(ents, child, frame_base, i, end, ref_tag_out);
                if (!nested) {
                    return nested;  // propagate the nested failure slot
                }
                i = *nested;  // advance past the consumed nested group
            } else {
                ++i;  // ordinary delimiter, no nested descent
            }
            while (i < end && ents[i].tag != delim_tag) {
                std::uint16_t const t = ents[i].tag;
                if (!is_member(t)) {
                    break;  // end of this group's extent
                }
                if (check_required) {
                    // mark before any nested descent
                    if (auto const k = req_bit_index(t); k < req_members.size()) {
                        mark_bit(seen_mask, k);
                    }
                }
                // Query-before-push: is `t` itself a nested group under the
                // pushed child path? (depth-bounded by K=16.)
                if (can_descend && opens_group<kWalk>(ctx.msg_type, child_path, t)) {
                    // Consume EXACTLY this ONE nested-group occurrence (never a
                    // level scan) so the return index lands one-past ITS
                    // extent, not the whole remaining range.
                    auto const nested =
                        consume_group<kWalk>(ents, child, frame_base, i, end, ref_tag_out);
                    if (!nested) {
                        return nested;  // propagate the nested failure slot
                    }
                    i = *nested;  // advance past the consumed nested group
                } else {
                    ++i;  // ordinary scalar member (or depth cap reached)
                }
            }
            // fixpp#201: reject an instance missing a required member.
            if (check_required && seen_mask != full_mask) {
                for (std::size_t k = 0; k < req_members.size(); ++k) {
                    if ((seen_mask[k / 64] & (std::uint64_t{1} << (k % 64))) == 0) {
                        set_ref_tag(ref_tag_out, req_members[k]);
                        break;
                    }
                }
                return core::expected_t<std::size_t>{std::unexpect,
                                                     core::error::wire_required_field_missing};
            }
            ++actual_count;
        }
        if (actual_count != declared_count) {
            set_ref_tag(ref_tag_out, delim_tag);
            return core::expected_t<std::size_t>{std::unexpect,
                                                 core::error::wire_required_field_missing};
        }
        return i;  // one-past this group's last instance
    }

    // 072 FR-010 (L-063-3), Gate B r2 fix: LEVEL SCANNER. Validates every group
    // appearing in entries [begin,end) at the nesting level given by
    // `parent_path` (which EXCLUDES each candidate group's own no_tag), by
    // delegating each occurrence found to `consume_group` (which returns the
    // index one-past that ONE occurrence). This is the entry point from
    // `validate()` for the whole message (ctx = root, [0, ents.size())); it is
    // never called recursively to "consume a nested group" — that is
    // `consume_group`'s job — so there is no double-duty and no over-run.
    // W2 D-666-2 (fixpp#666, .specify/665-736-group-context.md §5.4): as the root scanner it also
    // ends a count tag at the wrong level, in the order the note's steps give for a tag the
    // resolver does not register at the root:
    //   2. a count tag nowhere in the table: a plain field;
    //   1b. a FIXT framing tag the group stores hold (R-W2-13): the base-verdict step;
    //   2b. on the walk with an envelope, a tag Step 1 admitted through the envelope (R-W2-16;
    //       the same `envelope_admits` test): the base-verdict step;
    //   3. a tag the message declares at its root (the root-scalar store): a plain field;
    //   4. any other: `wire_unexpected_tag` naming it (R-W2-1).
    // Step 2 is tested first, before the resolver (R-W2-41): `count_tag_anywhere` is the condition
    // of `wire_group_resolve`'s own pre-filter, so a tag step 2 takes is one the resolver answers
    // "not registered" for, at every key, and a step-1b tag has its group bit, so step 2 never
    // takes one. Every other tag meets the steps in the order above.
    // The base-verdict step (R-W2-18) asks the base gate, the three-argument
    // `group_first_field` with its bare fallback: non-zero walks the group with the base walk
    // (R-W2-17), zero is a plain field. Inside an instance `consume_group`'s member loop keeps its
    // own rule, so these steps apply only here. `kEnvelope` selects the walk at compile time, as
    // it does for `check_fields`.
    template <bool kEnvelope>
    [[nodiscard]] core::expected_t<std::size_t> validate_group_level(
        std::span<OffsetTable::entry const> ents, group_context const& ctx,
        std::byte const* frame_base, std::size_t begin, std::size_t end, std::uint16_t* ref_tag_out,
        fixpp::dict::table_view const* envelope) const noexcept {
        std::span<std::uint16_t const> const parent_path{ctx.parent_path.data(), ctx.depth};
        std::size_t i = begin;
        while (i < end) {
            std::uint16_t const tag = ents[i].tag;
            if (!dict_.count_tag_anywhere(tag)) {
                ++i;
                continue;  // step 2
            }
            if (dict_.wire_group_resolve(ctx.msg_type, parent_path, tag).registered) {
                auto const consumed =
                    consume_group<group_walk::resolver>(ents, ctx, frame_base, i, end, ref_tag_out);
                if (!consumed) {
                    return consumed;
                }
                i = *consumed;
                continue;
            }
            bool base_step = dict_.is_fixt_framing_tag(tag) && dict_.group_store_bit(tag);  // 1b
            if constexpr (kEnvelope) {
                base_step = base_step || envelope_admits(*envelope, tag);  // 2b
            }
            if (base_step) {
                if (dict_.group_first_field(ctx.msg_type, parent_path, tag) == 0) {
                    ++i;
                    continue;  // the base gate answers 0: a plain field
                }
                auto const consumed =
                    consume_group<group_walk::base>(ents, ctx, frame_base, i, end, ref_tag_out);
                if (!consumed) {
                    return consumed;
                }
                i = *consumed;
                continue;
            }
            if (dict_.is_root_scalar(ctx.msg_type, tag)) {
                ++i;
                continue;  // step 3
            }
            set_ref_tag(ref_tag_out, tag);  // step 4
            return core::expected_t<std::size_t>{std::unexpect, core::error::wire_unexpected_tag};
        }
        return i;
    }

public:
    // Single-field check, no msg_type context: has-value, format, then enumeration, as
    // check_fields' orders 1 to 3 (108 D5).
    [[nodiscard]] core::expected_t<void> validate_field(
        std::uint16_t tag, std::span<const std::byte> value) const noexcept override {
        return check_value(dict_, tag, value, nullptr);
    }

    [[nodiscard]] std::span<std::uint16_t const> required_fields(
        std::string_view msg_type) const noexcept override {
        return dict_.required_fields(msg_type);
    }

    [[nodiscard]] bool field_valid_for(std::string_view msg_type,
                                       std::uint16_t tag) const noexcept override {
        return dict_.field_valid_for(msg_type, tag);
    }

    [[nodiscard]] std::uint16_t group_first_field(std::uint16_t no_tag) const noexcept override {
        return dict_.group_first_field(no_tag);
    }

    // 099-fixt-appl-version-validation (data-model E-1, E-4): what a route's aliasing owner points
    // at.
    [[nodiscard]] fixpp::dict::table_view const& table() const noexcept [[clang::lifetimebound]] {
        return dict_;
    }

private:
    fixpp::dict::table_view dict_;  // held BY VALUE (SC-007: no virtual edge)

    // A group's definition at `(msg_type, path, no_tag)` as the walk reads it: the resolver's, or
    // the three-argument context overloads' (with their bare fallback).
    template <group_walk kWalk>
    [[nodiscard]] fixpp::dict::table_view::wire_group_resolution group_definition(
        std::string_view msg_type, std::span<std::uint16_t const> path,
        std::uint16_t no_tag) const noexcept {
        if constexpr (kWalk == group_walk::resolver) {
            return dict_.wire_group_resolve(msg_type, path, no_tag);
        } else {
            return {.registered = true,
                    .delimiter = dict_.group_first_field(msg_type, path, no_tag),
                    .members = dict_.group_member_tags(msg_type, path, no_tag),
                    .required = dict_.group_required_members(msg_type, path, no_tag)};
        }
    }

    // The walk's nested probe: does `tag` open a group at `(msg_type, path)`? The resolver walk
    // tests `count_tag_anywhere` first (R-W2-41), the condition of the resolver's own pre-filter.
    template <group_walk kWalk>
    [[nodiscard]] bool opens_group(std::string_view msg_type, std::span<std::uint16_t const> path,
                                   std::uint16_t tag) const noexcept {
        if constexpr (kWalk == group_walk::resolver) {
            return dict_.count_tag_anywhere(tag) &&
                   dict_.wire_group_resolve(msg_type, path, tag).registered;
        } else {
            return dict_.group_first_field(msg_type, path, tag) != 0;
        }
    }

    // Step 1's envelope test (099, data-model E-4), shared by `check_fields<true>` and the root
    // scanner's step 2b (W2 D-666-2, R-W2-16) so the two cannot drift: a header tag the envelope
    // declares, other than the tags the route answers.
    [[nodiscard]] static bool envelope_admits(fixpp::dict::table_view const& envelope,
                                              std::uint16_t tag) noexcept {
        return envelope.is_header_tag(tag) && !fixpp::dict::is_route_answered_header_tag(tag);
    }

    // Step 1. kEnvelope selects the walk at compile time, so that the walk with no envelope holds
    // no envelope code at all.
    template <bool kEnvelope>
    [[nodiscard]] core::expected_t<void> check_fields(
        MessageView<access_mode::Index>::field_iterator it,
        MessageView<access_mode::Index>::field_iterator const& end,
        fixpp::dict::valid_tag_set_view const& valid_tags, std::pmr::memory_resource* scratch_mr,
        std::uint16_t* ref_tag_out, fixpp::dict::table_view const* envelope) const noexcept {
        // 092 (data-model E-5, FR-012): the iterator lives outside the `for`
        // init so its fault record is readable after the loop. The fault is
        // checked at the top of each iteration — before the field checks, so an
        // empty tag yielded as tag 0 is not reported as an unexpected tag — and
        // once after the loop, for a walk that stopped on its fault. Steps 2
        // onward do not run after a fault.
        for (; !(it == end); ++it) {
            if (it.fault() != field_fault::none) {
                return field_fault_error(it, ref_tag_out);
            }
            auto const& fld = *it;

            if constexpr (kEnvelope) {
                if (envelope_admits(*envelope, fld.tag)) {
                    auto const check = check_value(*envelope, fld.tag, fld.value, scratch_mr);
                    if (!check) {
                        set_ref_tag(ref_tag_out, fld.tag);
                        return check;
                    }
                    continue;
                }
            }

            // (a) to (c): has-value, format, enumeration (check_value). 108 D5 (B106) supersedes
            // 101 D2's membership-first walk: a field's value is judged before its membership, as
            // QuickFIX C++'s DataDictionary::iterate does, so a tag the table does not define
            // draws wire_field_value_empty when its value is empty.
            auto const check = check_value(dict_, fld.tag, fld.value, scratch_mr);
            if (!check) {
                set_ref_tag(ref_tag_out, fld.tag);
                return check;
            }

            // (d) Unexpected tag check. 081 Concern A (research.md D-1):
            // `contains(tag)` is checked FIRST — cheap, and true for the
            // overwhelming majority of fields — so the `is_fixt_framing_tag`
            // term only runs on an already-failing lookup, adding no cost to
            // the pre-081 accept path (T023 perf note). A FIXT framing tag
            // (populated by Dictionary::as_table_view()'s forms — dictionary.hpp)
            // passes here instead of being refused.
            // 101 D2 (step 1d of the algorithm list): the walk is flat, so a tag inside a
            // group instance is told apart here too, with no group-specific code.
            if (!valid_tags.contains(fld.tag) && !dict_.is_fixt_framing_tag(fld.tag)) {
                set_ref_tag(ref_tag_out, fld.tag);
                return core::expected_t<void>{std::unexpect, dict_.tag_defined(fld.tag)
                                                                 ? core::error::wire_unexpected_tag
                                                                 : core::error::wire_undefined_tag};
            }
        }
        if (it.fault() != field_fault::none) {
            return field_fault_error(it, ref_tag_out);
        }
        return {};
    }

    // A field's value, by `table`: has-value, format (check_field_type), then enumeration. An empty
    // value of any type is wire_field_value_empty (108 D5). 108 D5 (B106) supersedes 075's order
    // (enumeration, then type, both answering wire_field_value_out_of_range): owner Q3 puts format
    // before enumeration, so PossDupFlag(43)=X is a format fault.
    // A String or Data value has no syntax to check, so only the other types pay
    // the call to check_field_type, whose arms are out of line so that this function can inline
    // into the field walk. To re-derive: look for a check_value symbol in `nm -C` of a Release
    // validator_bench.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    [[nodiscard]] static core::expected_t<void> check_value(
        fixpp::dict::table_view const& table, std::uint16_t tag, std::span<const std::byte> value,
        std::pmr::memory_resource* mr) noexcept {
        using ft = fixpp::dict::field_type;
        if (value.empty()) {
            return core::expected_t<void>{std::unexpect, core::error::wire_field_value_empty};
        }
        // 081 Concern A (research.md D-2 F2): a FIXT framing tag's type
        // resolves from the baked fixt_framing_types_ map FIRST — field_
        // type_of() would otherwise default it to String (never message-
        // attached in a v50/v50sp1/v50sp2 dict, so never set_field_type'd),
        // silently under-constraining a malformed Int-typed header field
        // (34=abc, 1156=abc). No-op for every other tag/version.
        ft const type = table.field_type_of_with_framing(tag);
        if (type != ft::String && type != ft::Data) {
            auto const check = check_field_type(type, value, mr);
            if (!check) {
                return check;
            }
        }
        if (!table.enum_valid(tag, value)) {
            return core::expected_t<void>{std::unexpect,
                                          core::error::wire_field_value_out_of_range};
        }
        return {};
    }

    // The structural type check for a single non-empty field value ([2b §6.5 rule 3]), by its type.
    // A value that does not match its type's syntax is wire_invalid_field_format (108 D5 supersedes
    // 075's wire_field_value_out_of_range here). mr is only used for the Float/decimal parse path.
    // Returns success or a wire_* error; never throws. Out of line: see check_value.
    [[nodiscard]]
#if defined(_MSC_VER) && !defined(__clang__)
    __declspec(noinline)
#else
    [[gnu::noinline]]
#endif
    static core::expected_t<void> check_field_type(fixpp::dict::field_type type,
                                                   std::span<const std::byte> value,
                                                   std::pmr::memory_resource* mr) noexcept {
        using ft = fixpp::dict::field_type;
        switch (type) {
            case ft::Float: {
                // (C1) trap_throw fences the potentially-throwing 2a decode
                // boundary (FR-013, [arch §5.3]). Result is
                // expected<expected<decimal_t, error>, error>; flatten both.
                auto wrapped = core::detail::trap_throw(
                    [value, mr]() { return fixpp::decimal_t::parse(value, mr); });
                if (!wrapped) {
                    // trap_throw outer branch: decimal_t::parse is noexcept, so a
                    // throw → terminate and this branch is dead in practice. If a
                    // future decimal trait ever throws, the raw error escapes here
                    // (bypassing the T009a remap below). That is a pre-existing
                    // constraint: the in-contract (non-throwing) path is the only
                    // live path and guarantees only wire_* slots reach the caller.
                    return core::expected_t<void>{std::unexpect, wrapped.error()};
                }
                if (!(*wrapped)) {
                    auto const inner_err = (*wrapped).error();
                    // Re-map 2a/001's decimal_precision_loss → wire surface slot.
                    if (inner_err == core::error::decimal_precision_loss) {
                        return core::expected_t<void>{std::unexpect,
                                                      core::error::wire_field_value_truncated};
                    }
                    // T009a (041-validation-gate-wiring FR-004 / data-model E-4): a decimal
                    // parse error is not a wire_* slot and must not escape validate(), so every
                    // one is remapped to a wire_* slot. 108 D5 (spec D-18) supersedes T009a's
                    // single remap to wire_field_value_out_of_range: decimal_overflow, a valid
                    // syntax outside the range decimal_t represents, is out of range;
                    // decimal_invalid_input, and any other parse error, is a format fault.
                    if (inner_err == core::error::decimal_overflow) {
                        return core::expected_t<void>{std::unexpect,
                                                      core::error::wire_field_value_out_of_range};
                    }
                    return core::expected_t<void>{std::unexpect,
                                                  core::error::wire_invalid_field_format};
                }
                return {};
            }
            case ft::Int: {
                // An Int field (non-empty, tested by check_value): optional leading '-'; then only
                // ASCII digits [0-9].
                std::size_t start = 0;
                if (static_cast<unsigned char>(value[0]) == '-') {
                    start = 1;
                }
                for (std::size_t idx = start; idx < value.size(); ++idx) {
                    auto const ch = static_cast<unsigned char>(value[idx]);
                    if (ch < '0' || ch > '9') {
                        return core::expected_t<void>{std::unexpect,
                                                      core::error::wire_invalid_field_format};
                    }
                }
                return {};
            }
            case ft::Char: {
                // A Char field must be exactly one byte.
                if (value.size() != 1) {
                    return core::expected_t<void>{std::unexpect,
                                                  core::error::wire_invalid_field_format};
                }
                return {};
            }
            case ft::Boolean: {
                // 108 D5: a Boolean is exactly Y or N.
                if (value.size() != 1 || (static_cast<unsigned char>(value[0]) != 'Y' &&
                                          static_cast<unsigned char>(value[0]) != 'N')) {
                    return core::expected_t<void>{std::unexpect,
                                                  core::error::wire_invalid_field_format};
                }
                return {};
            }
            case ft::Length: {
                // A LENGTH field is a non-negative integer (a byte count):
                // ASCII digits only (non-empty, tested by check_value), no leading '-'
                // (stricter than Int — negative lengths are never valid).
                for (auto const ch_raw : value) {
                    auto const ch = static_cast<unsigned char>(ch_raw);
                    if (ch < '0' || ch > '9') {
                        return core::expected_t<void>{std::unexpect,
                                                      core::error::wire_invalid_field_format};
                    }
                }
                return {};
            }
            case ft::String:
            case ft::Data:
            default:
                // No structural constraint beyond non-degenerate framing (check_value does not
                // call for these).
                return {};
        }
    }
};

}  // namespace fixpp::wire
