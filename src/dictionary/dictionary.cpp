// SPDX-License-Identifier: AGPL-3.0-or-later
// src/dictionary/dictionary.cpp
//
// `fixpp::dict::Dictionary` accessor bodies + `detail::dict_metadata_handle`
// lookup implementations. Every public accessor is `const` and `noexcept` per
// `[2c §4.3]` / AC-D8. The heap-pinned metadata-handle is allocated by
// `XmlLoader::load*` via `std::allocate_shared` over
// `std::pmr::polymorphic_allocator` so the control-block deallocator routes
// memory back to the originating `mr` (`[2c §4.3]` / C-R2-P1-1).
//
// 100-wire-group-read-integrity (research D2): `as_table_view()` also fills the
// table's per-occurrence store from the delimiter records and copies the handle's
// section-group records; neither creates a `group_ctx_` key.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <fixpp/dict/dictionary.hpp>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "dictionary_internal.hpp"
#include "fixpp/dict/component_ref.hpp"
#include "fixpp/dict/field_ref.hpp"
#include "fixpp/dict/group_ref.hpp"
#include "fixpp/dict/version_profile.hpp"
#include "fixt_framing_table.hpp"  // 081 Concern A: kFixtFramingTable (D-2)

namespace fixpp::dict {

// `detail::bytewise_compare` (the locale-independent name sort key shared with
// xml_loader.cpp) lives in dictionary_internal.hpp per research.md D-6.

// ============================================================================
// detail::dict_metadata_handle — sorted-array lookup helpers
// ============================================================================

namespace detail {

namespace {

// Shared message-row binary search for the two per-MsgType run lookups below.
// Returns SIZE_MAX when `msg_type` is absent (keeps the hot path allocation-
// and exception-free; the callers map the sentinel to an empty run).
[[nodiscard]] std::size_t find_msg_index(std::pmr::vector<MessageEntry> const& messages,
                                         std::string_view msg_type) noexcept {
    auto const it = std::ranges::lower_bound(
        messages, msg_type, {}, [](MessageEntry const& m) noexcept { return m.msg_type; });
    if (it == messages.end() || it->msg_type != msg_type) {
        return SIZE_MAX;
    }
    return static_cast<std::size_t>(it - messages.begin());
}

}  // namespace

MsgFieldsRun dict_metadata_handle::find_msg_fields(std::string_view msg_type) const noexcept {
    auto const idx = find_msg_index(messages_, msg_type);
    return idx == SIZE_MAX ? MsgFieldsRun{} : per_msg_field_offsets_[idx];
}

MsgFieldsRun dict_metadata_handle::find_msg_required(std::string_view msg_type) const noexcept {
    auto const idx = find_msg_index(messages_, msg_type);
    return idx == SIZE_MAX ? MsgFieldsRun{} : per_msg_required_offsets_[idx];
}

FieldRef dict_metadata_handle::field_ref_impl(std::string_view msg_type,
                                              std::uint16_t tag) const noexcept {
    auto const run = find_msg_fields(msg_type);
    if (run.count == 0 || !run_fits(run.start, run.count, fields_.size())) {
        return FieldRef{};
    }
    const auto* const begin = fields_.data() + run.start;
    const auto* const end = begin + run.count;
    const auto* const it = std::lower_bound(
        begin, end, tag, [](FieldRef const& a, std::uint16_t t) noexcept { return a.tag < t; });
    if (it == end || it->tag != tag) {
        return FieldRef{};
    }
    return *it;
}

std::span<std::uint16_t const> dict_metadata_handle::required_fields_impl(
    std::string_view msg_type) const noexcept {
    auto const run = find_msg_required(msg_type);
    if (run.count == 0 || !run_fits(run.start, run.count, required_fields_pool_.size())) {
        return {};
    }
    return std::span<std::uint16_t const>{required_fields_pool_.data() + run.start, run.count};
}

std::uint16_t dict_metadata_handle::group_first_field_impl(std::uint16_t no_tag) const noexcept {
    auto const it = std::ranges::lower_bound(groups_, no_tag, {},
                                             [](GroupRef const& g) noexcept { return g.no_tag; });
    if (it == groups_.end() || it->no_tag != no_tag) {
        return 0;
    }
    return it->first_field_tag;
}

std::uint16_t dict_metadata_handle::length_pair_data_tag_impl(
    std::uint16_t length_tag) const noexcept {
    // Walk the global fields table (one row per (MsgType, tag); we only need
    // the first hit because length_pair_data_tag is a per-tag property not a
    // per-(MsgType,tag) property in v1.0).
    for (auto const& f : fields_) {
        // cppcheck-suppress useStlAlgorithm  // raw loop chosen for early-exit + readability
        if (f.tag == length_tag && f.length_pair_data_tag != 0) {
            return f.length_pair_data_tag;
        }
    }
    return 0;
}

std::optional<std::uint16_t> dict_metadata_handle::field_by_name_impl(
    std::string_view name) const noexcept {
    // NOLINTNEXTLINE(modernize-use-ranges)
    auto const it = std::lower_bound(field_by_name_.begin(), field_by_name_.end(), name,
                                     [this](FieldNameEntry const& e, std::string_view n) noexcept {
                                         return bytewise_compare(name_at(e.name), n) < 0;
                                     });
    if (it == field_by_name_.end() || name_at(it->name) != name) {
        return std::nullopt;
    }
    return it->tag;
}

std::optional<ComponentRef> dict_metadata_handle::component_impl(
    std::string_view name) const noexcept {
    // NOLINTNEXTLINE(modernize-use-ranges) — asymmetric comparator.
    auto const it = std::lower_bound(components_by_name_.begin(), components_by_name_.end(), name,
                                     [this](NamedIndex const& e, std::string_view n) noexcept {
                                         return bytewise_compare(name_at(e.name), n) < 0;
                                     });
    if (it == components_by_name_.end() || name_at(it->name) != name) {
        return std::nullopt;
    }
    return components_[it->index];
}

std::optional<GroupRef> dict_metadata_handle::group_impl(std::uint16_t no_tag) const noexcept {
    auto const it = std::ranges::lower_bound(groups_, no_tag, {},
                                             [](GroupRef const& g) noexcept { return g.no_tag; });
    if (it == groups_.end() || it->no_tag != no_tag) {
        return std::nullopt;
    }
    return *it;
}

std::span<FieldRef const> dict_metadata_handle::component_fields_impl(
    std::uint32_t component_id) const noexcept {
    if (component_id >= components_.size()) {
        return {};
    }
    auto const& cr = components_[component_id];
    if (cr.field_count == 0 ||
        !run_fits(cr.first_field_index, cr.field_count, component_fields_.size())) {
        return {};
    }
    return std::span<FieldRef const>{component_fields_.data() + cr.first_field_index,
                                     cr.field_count};
}

std::span<FieldRef const> dict_metadata_handle::group_fields_impl(
    std::uint16_t no_tag) const noexcept {
    auto const it = std::ranges::lower_bound(groups_, no_tag, {},
                                             [](GroupRef const& g) noexcept { return g.no_tag; });
    if (it == groups_.end() || it->no_tag != no_tag) {
        return {};
    }
    auto const& gr = *it;
    if (gr.field_count == 0 ||
        !run_fits(gr.first_field_index, gr.field_count, group_fields_.size())) {
        return {};
    }
    return std::span<FieldRef const>{group_fields_.data() + gr.first_field_index, gr.field_count};
}

// Gate B r1 F1 (fixpp#201): `group_required_offsets_[i]` is parallel to
// `groups_[i]` (same finalize() loop populates both in lockstep) — locate the
// index via the SAME `no_tag` lower_bound as `group_fields_impl` above, then
// index the parallel run table.
std::span<std::uint16_t const> dict_metadata_handle::group_required_members_impl(
    std::uint16_t no_tag) const noexcept {
    auto const it = std::ranges::lower_bound(groups_, no_tag, {},
                                             [](GroupRef const& g) noexcept { return g.no_tag; });
    if (it == groups_.end() || it->no_tag != no_tag) {
        return {};
    }
    auto const idx = static_cast<std::size_t>(it - groups_.begin());
    if (idx >= group_required_offsets_.size()) {
        return {};
    }
    auto const run = group_required_offsets_[idx];
    if (run.count == 0 || !run_fits(run.start, run.count, group_required_pool_.size())) {
        return {};
    }
    return std::span<std::uint16_t const>{group_required_pool_.data() + run.start, run.count};
}

// Gate B r1 F1 (fixpp#201): reuses `find_msg_index`'s message-row lookup (SAME
// index as `per_msg_field_offsets_`) but indexes the parallel
// `per_msg_group_required_offsets_`/`msg_group_required_pool_` pair store.
std::span<std::pair<std::uint16_t, std::uint16_t> const>
dict_metadata_handle::msg_group_required_pairs_impl(std::string_view msg_type) const noexcept {
    auto const idx = find_msg_index(messages_, msg_type);
    if (idx == SIZE_MAX || idx >= per_msg_group_required_offsets_.size()) {
        return {};
    }
    auto const run = per_msg_group_required_offsets_[idx];
    if (run.count == 0 || !run_fits(run.start, run.count, msg_group_required_pool_.size())) {
        return {};
    }
    return std::span<std::pair<std::uint16_t, std::uint16_t> const>{
        msg_group_required_pool_.data() + run.start, run.count};
}

// 083 T025 (Entity 2). Same run-lookup shape as msg_group_required_pairs_impl
// above — the message scoping IS the run.
MsgFieldsRun dict_metadata_handle::msg_group_ctx_delim_run(
    std::string_view msg_type) const noexcept {
    auto const idx = find_msg_index(messages_, msg_type);
    if (idx == SIZE_MAX || idx >= per_msg_group_ctx_delim_offsets_.size()) {
        return {};
    }
    auto const run = per_msg_group_ctx_delim_offsets_[idx];
    if (run.count == 0 || !run_fits(run.start, run.count, group_ctx_delim_pool_.size())) {
        return {};
    }
    return run;
}

// W2 D-666-2 (fixpp#666). Same run-lookup shape as msg_group_ctx_delim_run above.
std::span<std::uint16_t const> dict_metadata_handle::msg_root_tags_impl(
    std::string_view msg_type) const noexcept {
    auto const idx = find_msg_index(messages_, msg_type);
    if (idx == SIZE_MAX || idx >= per_msg_root_tag_offsets_.size()) {
        return {};
    }
    auto const run = per_msg_root_tag_offsets_[idx];
    if (run.count == 0 || !run_fits(run.start, run.count, root_tag_pool_.size())) {
        return {};
    }
    return std::span<std::uint16_t const>{root_tag_pool_.data() + run.start, run.count};
}

std::span<GroupCtxDelim const> dict_metadata_handle::msg_group_ctx_delims_impl(
    std::string_view msg_type) const noexcept {
    auto const run = msg_group_ctx_delim_run(msg_type);
    if (run.count == 0) {
        return {};
    }
    return std::span<GroupCtxDelim const>{group_ctx_delim_pool_.data() + run.start, run.count};
}

// 074-orchestra-native-reader (FR-002): enum {value, description} pairs for a
// codeset-backed field, keyed by tag. Binary-search the per-tag runs (sorted by
// tag) → a span into the flat enum_values_ store. Empty for tags with no
// codeset and for dictionaries that populate no enum store (all XmlLoader ones).
std::span<EnumValueRef const> dict_metadata_handle::enum_values_impl(
    std::uint16_t tag) const noexcept {
    auto const it = std::ranges::lower_bound(enum_runs_, tag, {},
                                             [](EnumRun const& r) noexcept { return r.tag; });
    if (it == enum_runs_.end() || it->tag != tag) {
        return {};
    }
    auto const& run = *it;
    if (run.count == 0 || !run_fits(run.start, run.count, enum_values_.size())) {
        return {};
    }
    return std::span<EnumValueRef const>{enum_values_.data() + run.start, run.count};
}

// 003-dictionary-codegen (RC#5 — F1 IR data path). Build-time codegen-
// enumeration; not on any runtime hot path.
std::span<FieldRef const> dict_metadata_handle::message_fields_impl(
    std::string_view msg_type) const noexcept {
    MsgFieldsRun const run = find_msg_fields(msg_type);
    if (run.count == 0 || !run_fits(run.start, run.count, fields_.size())) {
        return {};
    }
    return std::span<FieldRef const>{fields_.data() + run.start, run.count};
}

std::string_view dict_metadata_handle::field_name_impl(std::uint16_t tag) const noexcept {
    // field_by_name_ is sorted by name (not tag); a linear scan is fine —
    // this runs once per tag at codegen time, never on a runtime path.
    for (auto const& e : field_by_name_) {
        if (e.tag == tag) {
            return name_at(e.name);
        }
    }
    return {};
}

}  // namespace detail

// ============================================================================
// Dictionary — public accessor bodies (every method const + noexcept)
// ============================================================================

Dictionary::Dictionary(detail::dict_metadata_handle_ptr handle) noexcept
    : handle_(std::move(handle)) {}

Dictionary::~Dictionary() = default;

session_version Dictionary::which_session_version() const noexcept {
    return handle_ ? handle_->version_impl() : session_version::Unknown;
}

FieldRef Dictionary::field_ref(std::string_view msg_type, std::uint16_t tag) const noexcept {
    return handle_ ? handle_->field_ref_impl(msg_type, tag) : FieldRef{};
}

std::span<std::uint16_t const> Dictionary::required_fields(
    std::string_view msg_type) const noexcept {
    return handle_ ? handle_->required_fields_impl(msg_type) : std::span<std::uint16_t const>{};
}

bool Dictionary::field_valid_for(std::string_view msg_type, std::uint16_t tag) const noexcept {
    return field_ref(msg_type, tag).rule != field_presence::NotDeclared;
}

std::uint16_t Dictionary::group_first_field(std::uint16_t no_tag) const noexcept {
    return handle_ ? handle_->group_first_field_impl(no_tag) : 0;
}

std::uint16_t Dictionary::length_pair_data_tag(std::uint16_t length_tag) const noexcept {
    return handle_ ? handle_->length_pair_data_tag_impl(length_tag) : 0;
}

std::optional<FieldRef> Dictionary::field(std::string_view msg_type,
                                          std::uint16_t tag) const noexcept {
    auto const fr = field_ref(msg_type, tag);
    if (fr.rule == field_presence::NotDeclared) {
        return std::nullopt;
    }
    return fr;
}

std::optional<std::uint16_t> Dictionary::field_by_name(std::string_view name) const noexcept {
    return handle_ ? handle_->field_by_name_impl(name) : std::nullopt;
}

std::optional<ComponentRef> Dictionary::component(std::string_view name) const noexcept {
    return handle_ ? handle_->component_impl(name) : std::nullopt;
}

std::optional<GroupRef> Dictionary::group(std::uint16_t no_tag) const noexcept {
    return handle_ ? handle_->group_impl(no_tag) : std::nullopt;
}

std::span<MessageEntry const> Dictionary::messages() const noexcept {
    return handle_ ? handle_->messages_impl() : std::span<MessageEntry const>{};
}

std::span<FieldRef const> Dictionary::component_fields(std::string_view name) const noexcept {
    if (!handle_) {
        return {};
    }
    auto const cr = handle_->component_impl(name);
    if (!cr) {
        return {};
    }
    return handle_->component_fields_impl(cr->component_id);
}

std::span<FieldRef const> Dictionary::group_fields(std::uint16_t no_tag) const noexcept {
    return handle_ ? handle_->group_fields_impl(no_tag) : std::span<FieldRef const>{};
}

// 003-dictionary-codegen (RC#5 — F1 IR data path; additive, source-compatible
// read accessors — [arch §9.3] stable-from-v1.0, [const §X.4]-style).
std::span<FieldRef const> Dictionary::message_fields(std::string_view msg_type) const noexcept {
    return handle_ ? handle_->message_fields_impl(msg_type) : std::span<FieldRef const>{};
}

std::string_view Dictionary::field_name(std::uint16_t tag) const noexcept {
    return handle_ ? handle_->field_name_impl(tag) : std::string_view{};
}

// 074-orchestra-native-reader (FR-002): additive read-only codeset enum surface.
std::span<EnumValueRef const> Dictionary::enum_values(std::uint16_t tag) const noexcept {
    return handle_ ? handle_->enum_values_impl(tag) : std::span<EnumValueRef const>{};
}

// 041-validation-gate-wiring T008: build a `dict::table_view` from this
// Dictionary.
//
// Algorithm:
//  1. For every message, populate valid-tag set + required-tag list.
//  2. For every group (via messages), populate group_first + group_members.
//  3. Build global tag→field_type map by walking ALL message_fields() runs
//     across all messages (a tag's field_data_type is invariant across
//     msg_types in FIX — R-1a confirms union-across-messages is correct).
//
// [const §XV.1]: called once at session/validator setup; must not be called
// on the per-message hot path.
namespace detail {
// 083 T049 (W-11a) test seam — see dictionary_internal.hpp.
//
// ATOMIC, corrected at /simplify: this was a plain `std::uint64_t`, justified
// by "the witness opens one session on one thread". That reasoning covers the
// TEST but not the PRODUCTION reachability — the increment is unconditional
// and `as_table_view()` is called from `fixpp_session_open`
// (src/capi/session.cpp) and from `Session::open()`, so two threads opening
// sessions concurrently on one engine race on it. Nothing gated the increment
// to test builds, unlike this same feature's sibling seam
// (`reserve_bound_access_for_testing`, offset_table.hpp — since DELETED by
// #389 along with the estimator it read) which WAS behind FIXPP_TEST_HOOKS.
// Gating was not available here: the counter lives in the
// library, so a gated definition would not link against a test TU that
// defines the macro.
//
// `relaxed` is sufficient and is not a hot-path cost: the seam counts
// SESSION-OPEN calls, not per-message work — `[const §XV.1]` is what keeps
// `as_table_view()` off the per-message path in the first place, and W-11a is
// the witness that it stays there.
namespace {
// A mutable process-wide counter is the POINT of this seam; it is file-local
// (anonymous namespace), atomic, and read only by the W-11a witness.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
std::atomic<std::uint64_t> g_as_table_view_calls{0};
}  // namespace
void bump_as_table_view_call_count() noexcept {
    g_as_table_view_calls.fetch_add(1, std::memory_order_relaxed);
}
std::uint64_t as_table_view_call_count() noexcept {
    return g_as_table_view_calls.load(std::memory_order_relaxed);
}
void reset_as_table_view_call_count() noexcept {
    g_as_table_view_calls.store(0, std::memory_order_relaxed);
}

// Gate B r1 F1 (fixpp#216 P1-1) test seam — see dictionary_internal.hpp.
namespace {
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
std::atomic<bool> g_force_incomplete_group_context{false};
}  // namespace
void set_force_incomplete_group_context_for_testing(bool enable) noexcept {
    g_force_incomplete_group_context.store(enable, std::memory_order_relaxed);
}
void maybe_drop_first_group_ctx_delim_run_for_testing(dict_metadata_handle& h) noexcept {
    if (!g_force_incomplete_group_context.load(std::memory_order_relaxed)) {
        return;
    }
    if (!h.per_msg_group_ctx_delim_offsets_.empty()) {
        h.per_msg_group_ctx_delim_offsets_[0].count = 0;
    }
}
}  // namespace detail

table_view Dictionary::as_table_view() const { return build_table_view(/*route_table=*/false, {}); }

table_view Dictionary::as_table_view(fixt_framing_t /*form*/) const {
    return build_table_view(/*route_table=*/true, {});
}

table_view Dictionary::as_table_view(fixt_framing_t /*form*/,
                                     std::span<const core::detail::length_data_pair> extra) const {
    return build_table_view(/*route_table=*/true, extra);
}

table_view Dictionary::build_table_view(
    bool route_table, std::span<const core::detail::length_data_pair> extra) const {
    detail::bump_as_table_view_call_count();  // 083 T049 test seam (W-11a)
    if (!handle_) {
        return {};  // null handle (moved-from Dictionary) → empty table_view
    }

    // fixpp#456: population goes through the builder; `tv` no longer exists as a
    // mutable local.
    table_view_builder b;

    // 101-inbound-reject-fidelity (research D1, FR-002): the defined-tag store, from the
    // dictionary's field definitions (`field_by_name_`, every QuickFIX-XML `<field number=…>`
    // under `<fields>` or every Orchestra `<fixr:field id=…>`, after any 098 overlay merge),
    // never from the per-message runs, which say which message reaches a field. Every
    // as_table_view form comes through here.
    for (auto const& f : handle_->field_by_name_) {
        b.add_defined_tag(f.tag);
    }

    auto const msgs = messages();

    for (auto const& msg_entry : msgs) {
        auto const mt = msg_entry.msg_type;

        // ── required-fields list ─────────────────────────────────────────
        auto const req_span = required_fields(mt);
        for (auto const tag : req_span) {
            b.add_required_tag(mt, tag);
        }

        // ── valid-tag set (all fields for this msg_type) ─────────────────
        auto const all_fields = message_fields(mt);
        for (auto const& fr : all_fields) {
            if (fr.rule != field_presence::NotDeclared) {
                b.add_valid_tag(mt, fr.tag);
            }
            // fixpp#426: a tag's Length+Data pairing is dictionary-wide, not
            // per-msg_type (mirrors Dictionary::length_pair_data_tag_impl,
            // fixpp#427) — set_length_pair_data_tag no-ops on a zero tag, so
            // re-registering the same pair from every message that declares
            // it is idempotent.
            b.set_length_pair_data_tag(fr.tag, fr.length_pair_data_tag);
        }

        // ── group structure (legacy bare-no_tag store — PRE-063 UNCHANGED) ──
        // Dual-store amendment #1 (orchestrator-approved, commit 0caafd23):
        // as_table_view() populates BOTH this legacy bare store AND the
        // context-scoped store below. The bare store is REQUIRED — the frozen
        // `Validator::group_first_field(no_tag)` pure-virtual ([const §XIV.2]
        // 5-virtual cap) is production-wired here and must answer from a
        // context-free store; see the DUAL-STORE INVARIANT on table_view.hpp's
        // context accessors. This loop is byte-identical to pre-063 `main`; it
        // feeds only the bare fallback that context-aware call sites use on a
        // context-miss (which degrades to exactly `main`'s pre-063 resolution,
        // not worse — L-063-3), never overriding the CONTEXT store that the
        // parser lambda / validator query first.
        for (auto const& fr : all_fields) {
            std::uint16_t const legacy_no_tag = fr.tag;
            std::uint16_t const legacy_first = group_first_field(legacy_no_tag);
            if (legacy_first == 0) {
                continue;
            }
            b.set_group_first(legacy_no_tag, legacy_first);
            for (auto const& gfr : group_fields(legacy_no_tag)) {
                b.add_group_member(legacy_no_tag, gfr.tag);
            }
            // Gate B r1 F1 (fixpp#201): the DIRECT required-member set is now
            // sourced from the GROUP-RELATIVE store (own_req gated by a
            // component-AND accumulator reset at this group's own boundary —
            // NOT the blind `gfr.rule==Required && gfr.group_no_tag==
            // legacy_no_tag` filter, which over-included a member required
            // only inside an OPTIONAL component nested within the group; see
            // `dict_metadata_handle::group_required_members_impl`).
            for (auto const req_tag : handle_->group_required_members_impl(legacy_no_tag)) {
                b.add_group_required_member(legacy_no_tag, req_tag);
            }
        }

        // ── group structure (W2 D-665-1, fixpp#665: context-scoped, per occurrence) ──
        // One pass over THIS message's delimiter records (Entity 2): each is one group
        // occurrence the loader's expansion reached, keyed by its own path, with its own
        // delimiter, direct members and group-relative required members. `group_ctx_` gets
        // a key per record, so a count tag reached under two parents, or with two
        // definitions at two paths, is registered at each with that occurrence's members.
        // The de-duplicated run (`all_fields`) keeps one `FieldRef` per tag, so its
        // `group_no_tag` cannot say which occurrence a member belongs to, and nothing here
        // reads it. Nor the bare no_tag-keyed accessors: a NumInGroup tag reused with
        // different membership across contexts (FIX44 295 in MassQuote) would resolve to
        // the variant seen first (063 Defect A).
        //
        // `group_ctx_` order: the delimiter, then the other direct members in ascending tag
        // order, then the required members in the run's order (sorted). The delimiter is
        // the group's DECLARATION-first member (083 C-3.1), never the lowest-tag member.
        //
        // 100 (research D2 arm 1, "Arm-1 records"): the same pass fills the per-occurrence
        // store with the record as captured (members in emission order) and its required
        // members (W2 D-665-2), so the two stores hold, at each key, the same delimiter and
        // equal member and required sets (R-W2-6).
        handle_->for_each_group_ctx_record(
            mt, [&](auto const& rec, std::span<std::uint16_t const> members,
                    std::span<std::uint16_t const> required) {
                std::span<std::uint16_t const> const path{rec.parent_path.data(), rec.depth};
                b.set_group_first_ctx(mt, path, rec.no_tag, rec.delimiter);
                std::vector<std::uint16_t> ascending(members.begin(), members.end());
                std::ranges::sort(ascending);
                for (auto const member_tag : ascending) {
                    b.add_group_member_ctx(mt, path, rec.no_tag, member_tag);
                }
                for (auto const req_tag : required) {  // fixpp#201
                    b.add_group_required_member_ctx(mt, path, rec.no_tag, req_tag);
                }
                b.add_occurrence_group(
                    mt, path, rec.no_tag,
                    group_record{
                        .delimiter = rec.delimiter,
                        .members = std::vector<std::uint16_t>(members.begin(), members.end()),
                        .required = std::vector<std::uint16_t>(required.begin(), required.end())});
            });
    }

    // ── 100 (research D2 arm 2, "Section records"): the dictionary's header and
    // trailer groups at every depth, copied from the handle (filled at the loaders'
    // finalize). MsgType-free.
    handle_->for_each_section_group_record([&](auto const& rec,
                                               std::span<std::uint16_t const> members,
                                               std::span<std::uint16_t const> required) {
        b.add_section_group(
            std::span<std::uint16_t const>{rec.parent_path.data(), rec.depth}, rec.no_tag,
            group_record{.delimiter = rec.delimiter,
                         .members = std::vector<std::uint16_t>(members.begin(), members.end()),
                         .required = std::vector<std::uint16_t>(required.begin(), required.end())});
    });

    // ── global tag→field_type map (+ T016 multi-value bit) ─────────────────
    // Walk every FieldRef across all message field runs; the first
    // non-NotDeclared occurrence of a tag wins (type is invariant in FIX).
    // T016: a store-only tag (populated below, never seen by this loop)
    // defaults to `multi_value = false` — `enum_domain`'s default member
    // init (table_view.hpp) — since `set_multi_value` is only ever called
    // from inside this loop, on tags this dictionary's message expansion
    // actually reaches.
    for (auto const& msg_entry : msgs) {
        auto const all_fields = message_fields(msg_entry.msg_type);
        for (auto const& fr : all_fields) {
            if (fr.rule == field_presence::NotDeclared) {
                continue;
            }
            // Only record if not already mapped (first-seen wins; invariant).
            b.set_field_type(fr.tag, field_type_from_data_type(fr.type));
            if (fr.type == field_data_type::MultiCharValue ||
                fr.type == field_data_type::MultiStringValue) {
                b.set_multi_value(fr.tag, true);
            }
        }
    }

    // ── enum-domain table (T015 — STORE-DRIVEN, not message_fields()-driven)
    // Iterate the dictionary's OWN enum store (`enum_runs_` / `enum_values_`
    // on the metadata handle — populated by XmlLoader/OrchestraLoader) so
    // EVERY enum-backed tag gets a domain, including tags unreachable from
    // message expansion (e.g. MsgType(35), EncryptMethod(98),
    // MsgDirection(385), ApplVerID(1128), SessionStatus(1409) — 35 such tags
    // across FIX50/SP1/SP2, the FIXT split). A message_fields()-only
    // projection would leave those 35 with NO domain, and
    // `table_view::validate_field()`'s first statement is `enum_valid()`
    // with NO `field_valid_for` precheck — silently
    // ACCEPTING out-of-domain values through a frozen public API, an FR-003
    // (normative MUST) violation. This is the C3-1 fix.
    //
    // Built once here, never per message ([const §XV.1], [const §VIII.5]).
    // `add_enum` copies the code bytes; see `enum_domain` (table_view.hpp) for
    // why the table must own them rather than alias `handle_->name_pool_`.
    for (auto const& run : handle_->enum_runs_) {
        for (auto const& ev : enum_values(run.tag)) {
            b.add_enum(run.tag, ev.value);
        }
    }

    // ── 098-dialect-overlay (FR-022, data-model §A.3): the declared header
    // store, copied from the handle (filled at the loaders' finalize) into
    // `header_bits_`. Built once here, never per message ([const §XV.1]).
    for (auto const tag : handle_->header_tags_) {
        b.add_header_tag(tag);
    }

    // ── 081 Concern A (D-1/D-2, T009): validator-private FIXT.1.1 framing
    // surface — v50/v50sp1/v50sp2 (empty `<header/>`), and v40 to v44 on a route
    // table only (099-fixt-appl-version-validation, data-model E-3). vt11 and
    // FIX Latest declare those tags themselves, so they get none.
    // Baked constant, census-pinned to dictionaries/FIXT11.xml
    // (fixt_framing_table.hpp). Does NOT touch valid_/required_/types_ above
    // (D-1 load-bearing invariant: field_valid_for/valid_tags_for/field_type_of
    // stay byte-identical whether strict validation is on or off).
    switch (which_session_version()) {
        case session_version::v40:
        case session_version::v41:
        case session_version::v42:
        case session_version::v43:
        case session_version::v44:
            if (!route_table) {
                break;
            }
            [[fallthrough]];
        case session_version::v50:
        case session_version::v50sp1:
        case session_version::v50sp2:
            for (auto const& entry : detail::kFixtFramingTable) {
                b.add_fixt_framing_tag(entry.tag, entry.type);
            }
            break;
        default:
            break;  // all other versions: framing surface stays empty
    }

    if (route_table) {
        // 099-fixt-appl-version-validation (data-model E-3, FR-007): the framing surface carries
        // tags, and the validator's group step asks the routed table for structure. So a table
        // whose own header does not declare NoHops registers its metadata in the bare store, which
        // group_first_field, group_member_tags and group_required_members fall to on a context
        // miss. None of its members is required.
        constexpr std::uint16_t kNoHops = 627;
        if (!std::ranges::binary_search(handle_->header_tags_, kNoHops)) {
            b.set_group_first(kNoHops, 628);
            b.add_group_member(kNoHops, 629);
            b.add_group_member(kNoHops, 630);
        }
        // Last, so that a pair here displaces one of the dictionary's own that shares a tag.
        for (auto const& pair : extra) {
            b.set_length_pair_data_tag(pair.length_tag, pair.data_tag);
        }
    }

    // ── W2 D-666-2 (fixpp#666, R-W2-10, R-W2-15): the root-scalar store. Each message's root-level
    // tags as its expansion emitted them (`msg_root_tags_impl`), never `message_fields(mt)`
    // filtered on `group_no_tag == 0`: that run keeps one FieldRef per tag, so for a tag declared
    // both at the root and in a group the survivor would decide. After every population step
    // above has set its group bits, so the filter sees each tag's final answer; the filter keeps
    // only count tags somewhere in this table, the only tags the validator asks the store about.
    for (auto const& msg_entry : msgs) {
        for (auto const tag : handle_->msg_root_tags_impl(msg_entry.msg_type)) {
            if (b.count_tag_anywhere(tag)) {
                b.add_root_scalar(msg_entry.msg_type, tag);
            }
        }
    }

    return std::move(b).build();
}

std::vector<core::detail::length_data_pair> header_length_pairs(const Dictionary& d) {
    std::vector<core::detail::length_data_pair> out;
    if (!d.handle_) {
        return out;
    }
    auto const& header = d.handle_->header_tags_;
    for (auto const& f : d.handle_->fields_) {
        std::uint16_t const length = f.tag;
        std::uint16_t const data = f.length_pair_data_tag;
        if (data == 0 || core::detail::is_standard_pair_tag(length) ||
            core::detail::is_standard_pair_tag(data)) {
            continue;
        }
        if (!std::ranges::binary_search(header, length) &&
            !std::ranges::binary_search(header, data)) {
            continue;
        }
        auto const at =
            std::ranges::lower_bound(out, length, {}, &core::detail::length_data_pair::length_tag);
        if (at == out.end() || at->length_tag != length) {
            out.insert(at, core::detail::length_data_pair{.length_tag = length, .data_tag = data});
        }
    }
    return out;
}

namespace {

// One bit per tag, built at compile time, because the peek asks once per header field per inbound
// frame. W-21 pins the answers against an independent walk of the XML.
constexpr std::size_t kFixtHeaderBitsPerWord = 64;
constexpr std::uint16_t kOnBehalfOfSendingTime = 370;
constexpr std::size_t kFixtStandardHeaderTagBound = [] {
    std::uint16_t max_tag = kOnBehalfOfSendingTime;
    for (auto const& entry : detail::kFixtFramingTable) {
        max_tag = std::max(max_tag, entry.tag);
    }
    return static_cast<std::size_t>(max_tag) + 1;
}();
constexpr auto kFixtStandardHeaderBits = [] {
    std::array<std::uint64_t,
               (kFixtStandardHeaderTagBound + kFixtHeaderBitsPerWord - 1) / kFixtHeaderBitsPerWord>
        bits{};
    auto const bit = [](std::uint16_t tag) {
        return std::uint64_t{1} << (tag % kFixtHeaderBitsPerWord);
    };
    for (auto const& entry : detail::kFixtFramingTable) {
        bits[entry.tag / kFixtHeaderBitsPerWord] |= bit(entry.tag);
    }
    bits[kOnBehalfOfSendingTime / kFixtHeaderBitsPerWord] |= bit(kOnBehalfOfSendingTime);
    // The framing table's three trailer tags: CheckSum, Signature, SignatureLength.
    for (std::uint16_t const trailer : {std::uint16_t{10}, std::uint16_t{89}, std::uint16_t{93}}) {
        bits[trailer / kFixtHeaderBitsPerWord] &= ~bit(trailer);
    }
    return bits;
}();

}  // namespace

bool is_fixt_standard_header_tag(std::uint16_t tag) noexcept {
    return tag < kFixtStandardHeaderTagBound &&
           ((kFixtStandardHeaderBits[tag / kFixtHeaderBitsPerWord] >>
             (tag % kFixtHeaderBitsPerWord)) &
            1U) != 0;
}

}  // namespace fixpp::dict
