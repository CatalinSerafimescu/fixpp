// SPDX-License-Identifier: AGPL-3.0-or-later
// src/dictionary/dictionary_internal.hpp
//
// Private to `src/dictionary/`. Defines `detail::dict_metadata_handle` — the
// heap-pinned metadata block holding every PMR-allocated table the public
// `Dictionary` accessors look into. Allocated by `XmlLoader::load*` via
// `std::allocate_shared` over `std::pmr::polymorphic_allocator` so the
// control-block deallocator returns memory to the originating `mr` per
// `[2c §4.3]` C-R2-P1-1.
//
// Not exposed from `include/fixpp/dict/`; included only by
// `src/dictionary/dictionary.cpp` and `src/dictionary/xml_loader.cpp`.
//
// 100-wire-group-read-integrity (research D2 "Per-occurrence records"): the
// delimiter capture also records each occurrence's direct members, and the handle
// holds them beside the delimiter pool, together with the loaders' header and
// trailer section-group records.

#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <fixpp/dict/component_ref.hpp>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/error.hpp>
#include <fixpp/dict/field_ref.hpp>
#include <fixpp/dict/group_ref.hpp>
#include <fixpp/dict/version_profile.hpp>
#include <limits>
#include <map>
#include <memory_resource>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace fixpp::dict::detail {

// Whether a size or a count fits the 32-bit offsets, counts and ids of the handle's tables
// (.specify/650-676-677-loader-guards.md §2.6). Both loaders ask it of the name pool, which
// holds every component's name and so bounds the QuickFIX-XML component ids too; the Orchestra
// loader also asks it of the codes, whose texts can be empty.
[[nodiscard]] constexpr bool fits_u32(std::size_t n) noexcept {
    return n <= std::numeric_limits<std::uint32_t>::max();
}

// Bytewise (locale-independent) `unsigned char` comparator over `string_view`
// per research.md D-6 / Gate A round 1 P2.4. Shared by xml_loader.cpp (build
// ordering) and dictionary.cpp (name lookups) — the two TUs that include this
// private header — so the sort key is byte-identical across build and query.
[[nodiscard]] inline int bytewise_compare(std::string_view a, std::string_view b) noexcept {
    auto const n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i) {
        auto const lhs = static_cast<unsigned char>(a[i]);
        auto const rhs = static_cast<unsigned char>(b[i]);
        if (lhs != rhs) {
            return lhs < rhs ? -1 : 1;
        }
    }
    if (a.size() == b.size()) {
        return 0;
    }
    return a.size() < b.size() ? -1 : 1;
}

// Whole-string decimal parses, shared by both loaders and by the overlay merge
// (overlay_merge.cpp), so the merge reads an attribute as the loader that builds
// the spliced document reads it. Each requires the whole span to be consumed.

// A non-negative int (the QuickFIX-XML `<fix>` version attributes). Writes `out`
// before its sign test, so `out` is meaningful only when this returns true.
[[nodiscard]] inline bool parse_nonneg_int(std::string_view s, int& out) noexcept {
    auto const r = std::from_chars(s.data(), s.data() + s.size(), out);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size() && out >= 0;
}

// An Orchestra id that is a FIX tag (a `fixr:field` id, and a `fixr:fieldRef`,
// `fixr:numInGroup` or `lengthId` reference), 0..65535. Non-throwing, for the
// tolerant "skip on a miss" reads; `out` is written only when this returns true.
// A component or group id is a surrogate key and takes `try_parse_orch_ref_id`.
[[nodiscard]] inline bool try_parse_uint16(std::string_view s, std::uint16_t& out) noexcept {
    int val = 0;
    auto const r = std::from_chars(s.data(), s.data() + s.size(), val);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size() || val < 0 || val > 65535) {
        return false;
    }
    out = static_cast<std::uint16_t>(val);
    return true;
}

// 102-dict-width-multichar-type D1b: an Orchestra surrogate id, the document-local
// key of a `fixr:component` or `fixr:group` and of a `fixr:componentRef` or
// `fixr:groupRef` (not a FIX tag). A distinct type, so a surrogate key does not
// convert to an integer implicitly: a container or holder of another width does
// not accept it. It becomes text only through `std::to_underlying`.
enum class orch_ref_id : std::uint32_t {};

// The repository schema's `fixr:id_t` upper bound (`maxInclusive`).
inline constexpr std::int64_t kOrchRefIdMax = 2147483647;

// An Orchestra surrogate id, 0..kOrchRefIdMax: the lexical rule of
// `try_parse_uint16` (the whole string read by `std::from_chars` as a signed
// integer, the value non-negative) with the schema's upper bound. The schema's `positiveInteger`
// excludes 0; 0 is admitted, as the 16-bit parse admitted it. Non-throwing; `out` is written only
// when this returns true.
[[nodiscard]] inline bool try_parse_orch_ref_id(std::string_view s, orch_ref_id& out) noexcept {
    std::int64_t val = 0;
    auto const r = std::from_chars(s.data(), s.data() + s.size(), val);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size() || val < 0 || val > kOrchRefIdMax) {
        return false;
    }
    out = orch_ref_id{static_cast<std::uint32_t>(val)};
    return true;
}

// A QuickFIX-XML `<field number>`, 1..65535 (fixpp#457: zero is the "absent"
// answer of several accessors, so it is not a valid tag).
[[nodiscard]] inline std::optional<std::uint16_t> parse_field_number(std::string_view s) noexcept {
    int v = 0;
    auto const r = std::from_chars(s.data(), s.data() + s.size(), v);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size() || v <= 0 || v > 65535) {
        return std::nullopt;
    }
    return static_cast<std::uint16_t>(v);
}

// (offset, length) into the metadata-handle's name string pool. Indices are
// stable for the handle's lifetime because the pool is reserved to its final
// size before any string_view is bound (see xml_loader.cpp build sequence).
struct NameSlice {
    std::uint32_t offset{0};
    std::uint32_t length{0};
};

// Per-MsgType run inside the flat `fields_` array.
struct MsgFieldsRun {
    std::uint32_t start{0};
    std::uint32_t count{0};
};

// 100: one record's run in a flat pool (a delimiter record's members, a section
// record's members): appends `items` to `pool` and its extent to `runs`, which stays
// parallel to the records it describes.
template <class T, class Items>
void push_run(std::pmr::vector<MsgFieldsRun>& runs, std::pmr::vector<T>& pool, Items const& items) {
    runs.push_back(MsgFieldsRun{.start = static_cast<std::uint32_t>(pool.size()),
                                .count = static_cast<std::uint32_t>(items.size())});
    pool.insert(pool.end(), items.begin(), items.end());
}

// 102-dict-width-multichar-type D7 (spec FR-008): a run of `count` entries from
// `start` lies inside a table of `size` entries. The test subtracts instead of adding, so a start
// and a count whose 32-bit sum wraps cannot pass it. Every run reader tests a record
// with this (or sums in `std::size_t`, as `run_at` below) before it builds a range.
[[nodiscard]] constexpr bool run_fits(std::uint32_t start, std::uint32_t count,
                                      std::size_t size) noexcept {
    return start <= size && count <= size - start;
}

// 100: the run at `index` of `runs`, read from `pool`; empty when `index` has no run or
// the run reaches past the pool's end (the guard the per-message run readers in
// dictionary.cpp apply).
template <class T>
[[nodiscard]] std::span<T const> run_at(std::pmr::vector<MsgFieldsRun> const& runs,
                                        std::pmr::vector<T> const& pool,
                                        std::size_t index) noexcept {
    if (index >= runs.size()) {
        return {};
    }
    auto const run = runs[index];
    if (std::size_t{run.start} + run.count > pool.size()) {
        return {};
    }
    return {pool.data() + run.start, run.count};
}

// Sorts `tags` ascending and drops its repeats.
inline void sort_unique(std::vector<std::uint16_t>& tags) {
    std::ranges::sort(tags);
    // `unique`'s subrange iterates `tags` itself, so both iterators are into one container.
    // cppcheck-suppress mismatchingContainerExpression
    tags.erase(std::ranges::unique(tags).begin(), tags.end());
}

// Lookup helper: a name (slice into the pool) bound to a payload index.
struct NamedIndex {
    // cppcheck-suppress unusedStructMember  // read via lambda in dictionary.cpp component_impl
    // (cppcheck lambda-member-access limitation)
    NameSlice name{};
    std::uint32_t index{0};
};

// 074-orchestra-native-reader (FR-002): per-tag run into the flat enum-value
// store. Sorted by `tag` ascending; binary-searched by `enum_values_impl`.
struct EnumRun {
    std::uint16_t tag{0};
    std::uint32_t start{0};
    std::uint32_t count{0};
};

// Field-name → tag entry (sorted by name bytewise).
struct FieldNameEntry {
    // cppcheck-suppress unusedStructMember  // read via lambda in dictionary.cpp field_by_name_impl
    // (cppcheck lambda-member-access limitation)
    NameSlice name{};
    std::uint16_t tag{0};
};

// 083 T025 — Entity 2, the feature's ONE new persistent structure
// (data-model.md Entity 2; contracts/group_ctx_delims.md C-2.1/C-2.2/C-2.3).
// One record = one group context and the delimiter its own declaration gives
// it, replacing the global first-seen `GroupDef.first_field_tag` as the
// SOURCE OF TRUTH for delimiter resolution.
//
// `msg_type` is deliberately NOT a member: records live in a per-message run
// (`per_msg_group_ctx_delim_offsets_`, parallel to `messages_`), so the message
// scoping IS the run and there is no second copy of the msg_type to keep in sync.
struct GroupCtxDelim {
    // Ancestor count tags, OUTERMOST FIRST, EXCLUDING this group's own
    // `no_tag` (C-1.3 / Entity 1's invariant). Same convention as
    // `table_view::group_ctx_` and the test oracle's `GroupContextKey`, so the
    // three cannot disagree about what a context is.
    std::array<std::uint16_t, kMaxGroupContextDepth> parent_path{};
    std::uint16_t no_tag{0};
    // Never 0 for a STORED record: recording 0 is the FR-006 fail-closed
    // condition, not a storable state (data-model.md Entity 2, validation
    // rules).
    std::uint16_t delimiter{0};
    std::uint8_t depth{0};
};

// C-2.2 ("keyed IDENTICALLY to `make_group_ctx_key`") made structural rather
// than asserted: ONE function builds the key, at the loaders' capture sites and
// the section sink, so the depth clamp cannot drift between them. The clamp mirrors
// `make_group_ctx_key`'s `std::min(parent_path.size(), kMaxGroupContextDepth)`
// (include/fixpp/dict/table_view.hpp's `make_group_ctx_key`) — a path deeper than K=16 clamps
// rather than growing unbounded.
[[nodiscard]] inline GroupCtxDelim make_group_ctx_delim(std::span<std::uint16_t const> parent_path,
                                                        std::uint16_t no_tag,
                                                        std::uint16_t delimiter) noexcept {
    GroupCtxDelim rec;
    rec.no_tag = no_tag;
    rec.delimiter = delimiter;
    rec.depth =
        static_cast<std::uint8_t>(std::min<std::size_t>(parent_path.size(), kMaxGroupContextDepth));
    for (std::uint8_t i = 0; i < rec.depth; ++i) {
        rec.parent_path[i] = parent_path[i];
    }
    return rec;
}

// Ordering within a message's run: by `no_tag`, then by the path, so a reader
// can binary-search the run on `no_tag` or on the whole key. Also the dedup key
// at the emission site.
[[nodiscard]] inline bool group_ctx_delim_less(GroupCtxDelim const& a,
                                               GroupCtxDelim const& b) noexcept {
    if (a.no_tag != b.no_tag) {
        return a.no_tag < b.no_tag;
    }
    if (a.depth != b.depth) {
        return a.depth < b.depth;
    }
    for (std::uint8_t i = 0; i < a.depth; ++i) {
        if (a.parent_path[i] != b.parent_path[i]) {
            return a.parent_path[i] < b.parent_path[i];
        }
    }
    return false;
}

// 083 T026/T027 — the loaders' shared per-message capture state for Entity 2
// (research.md D-1 "first-emission capture"; contracts/group_ctx_delims.md
// C-1.1/C-1.2/C-1.3). Defined here rather than in either loader so the XML and
// Orchestra walks cannot drift apart: FR-005 / C-1.5 records that a one-loader
// fix is a half-restructure.
//
// `path` and `pending` are pushed and popped TOGETHER around each nested-group
// recursion and are parallel: `path.back()` is the innermost open group's own
// count tag, `pending.back()` is that group's delimiter slot — 0 until the
// FIRST FieldRef emitted at its level sets it. Because component members
// expand inline at the enclosing level and a nested group's count tag is
// pushed at the OUTER level before descent, "first emitted at this level" is
// already document order: FR-003 and FR-004 fall out and NO second traversal
// is written. Adding one would recreate the drift that caused the defect.
//
// A NULL `DelimCapture*` is the C-1.1 gate: the component-cache and
// group-cache expansions are not message-scoped, so they must contribute
// NOTHING. A null pointer says that structurally — a discard vector would
// still manufacture records keyed to no message.
// One captured record PLUS the UNCLAMPED chain it was built from. The record's
// own `parent_path` is already clamped to `kMaxGroupContextDepth`, which is
// exactly what makes the extra copy necessary: past K the clamp is lossy, so two
// genuinely different contexts can produce byte-identical keys and the key alone
// can no longer tell a benign duplicate from a collision. `full_path` is what
// distinguishes them, and it is loader-local — nothing in `GroupCtxDelim`,
// `group_ctx_key`, the store, or any query path changes.
struct CapturedDelim {
    GroupCtxDelim rec;
    // D-7 (fixpp#763, .specify/650-676-677-loader-guards.md §4): the outermost enclosing occurrence
    // whose delimiter is a direct member of this one, found by `close_group`: its count tag and
    // that delimiter. Both 0 when there is none; no field has tag 0.
    std::uint16_t collision_no_tag = 0;
    std::uint16_t collision_delimiter = 0;
    std::vector<std::uint16_t> full_path;  // ancestors, outermost first, UNCLAMPED
    // 100: the direct members of the same occurrence (`capture_member_emission`), a
    // run of `DelimCapture::member_pool`, so the capture that survives
    // `flush_group_ctx_delims`' key de-duplication carries one occurrence's delimiter
    // and members.
    MsgFieldsRun members;
    // W2 D-665-1: the same occurrence's group-relative required direct members
    // (`capture_required_member`), sorted and unique, a run of
    // `DelimCapture::required_pool`.
    MsgFieldsRun required;
};

struct DelimCapture {
    std::vector<std::uint16_t> path;     // ancestors, outermost first
    std::vector<std::uint16_t> pending;  // parallel to `path`; 0 = not yet captured
    // 100: the tags emitted so far at each open group's own level, one buffer per depth;
    // the first `open_levels` are open, parallel to `path` and `pending`. A closed
    // level's buffer stays for the next group opened at that depth, so a message's
    // occurrences reuse its storage rather than each allocating its own
    // (`open_member_level` / `close_member_level`).
    std::vector<std::vector<std::uint16_t>> members;
    std::size_t open_levels = 0;
    // 100: every closed occurrence's members, one run per `CapturedDelim`.
    std::vector<std::uint16_t> member_pool;
    // W2 D-665-1: the required twins of `members` and `member_pool`, opened and closed
    // with them.
    std::vector<std::vector<std::uint16_t>> required;
    std::vector<std::uint16_t> required_pool;
    std::vector<CapturedDelim> out;  // this message's records
    // W2 D-666-2 (fixpp#666, R-W2-10): every tag the expansion emits at the message's root
    // level (header, body and trailer; a group's own count tag included), repeats kept.
    // `flush_group_ctx_delims` writes it to the handle, sorted and unique.
    std::vector<std::uint16_t> root;
};

// The FIRST emission at the currently-open group's level wins. Called at every
// site that pushes a FieldRef, so `no-op unless a group is open and its slot is
// still empty` is the whole rule. Deliberately NOT an unconditional assignment:
// an `=` here would record the LAST member instead of the first, invert the
// delimiter, and still compile and pass every test that does not pin order —
// the same hazard the census oracle's `try_emplace` guards against.
inline void capture_first_emission(DelimCapture* cap, std::uint16_t tag) noexcept {
    if (cap != nullptr && !cap->pending.empty() && cap->pending.back() == 0) {
        cap->pending.back() = tag;
    }
}

// 100 (research D2 "Arm-1 records"): every emission at the currently-open group's
// level is a direct member of that occurrence, a nested group's own count tag
// included (it is emitted at the outer level, before the descent). Called beside
// `capture_first_emission` at the same sites, so it runs before `append_run`
// de-duplicates the message's run; a tag the run later drops as a duplicate is still
// a member here. A repeat is kept: the table's record stores drop it. W2 D-666-2 (R-W2-10): with no
// group open, the emission is at the message's root and goes to `root`.
inline void capture_member_emission(DelimCapture* cap, std::uint16_t tag) {
    if (cap == nullptr) {
        return;
    }
    if (cap->open_levels == 0) {
        cap->root.push_back(tag);
        return;
    }
    cap->members[cap->open_levels - 1].push_back(tag);
}

// W2 D-665-1 (fixpp#665): a direct member that is required relative to the
// currently-open group: its own required= / presence, ANDed with each component
// reference's since that group's boundary and with the group reference's own (each
// loader's `group_scope_component_required`, 081 D-3). A nested group's own count tag is
// a member of the OUTER level, so the call for it precedes the descent.
inline void capture_required_member(DelimCapture* cap, std::uint16_t tag) {
    if (cap == nullptr || cap->open_levels == 0) {
        return;
    }
    cap->required[cap->open_levels - 1].push_back(tag);
}

// 100: opens the member level of a group the loader descends into, beside the push
// of its count tag onto `path`. W2 D-665-1: its required level with it.
inline void open_member_level(DelimCapture& cap) {
    if (cap.members.size() == cap.open_levels) {
        cap.members.emplace_back();
        cap.required.emplace_back();
    }
    cap.members[cap.open_levels].clear();
    cap.required[cap.open_levels].clear();
    ++cap.open_levels;
}

// The runs `close_member_level` returns: one occurrence's members (emission order,
// repeats kept) and its required members (sorted, unique).
struct ClosedMemberLevel {
    MsgFieldsRun members;
    MsgFieldsRun required;
};

// 100: closes the innermost member level, beside the pop of `path`: appends its
// members to `member_pool` and returns their run. W2 D-665-1: appends its required
// members, sorted and unique, to `required_pool` and returns that run too.
inline ClosedMemberLevel close_member_level(DelimCapture& cap) {
    --cap.open_levels;
    auto const& level = cap.members[cap.open_levels];
    MsgFieldsRun const members{.start = static_cast<std::uint32_t>(cap.member_pool.size()),
                               .count = static_cast<std::uint32_t>(level.size())};
    cap.member_pool.insert(cap.member_pool.end(), level.begin(), level.end());
    auto& req = cap.required[cap.open_levels];
    sort_unique(req);
    MsgFieldsRun const required{.start = static_cast<std::uint32_t>(cap.required_pool.size()),
                                .count = static_cast<std::uint32_t>(req.size())};
    cap.required_pool.insert(cap.required_pool.end(), req.begin(), req.end());
    return {.members = members, .required = required};
}

// W2 (R-W2-43): closes the innermost open group, `no_tag`, once a loader has expanded its
// interior: its member level and its capture frame (`path`, `pending`) are popped, and the
// occurrence is pushed to `out` with the parent path that remains, unless it emitted no first
// member. Returns its delimiter, 0 in that case: never a stored record (C-1.4), and each loader
// refuses or skips the group under its own policy (083 FR-006 / FR-006a) and exception type
// (FR-006c).
//
// W2 D-686-1 (fixpp#686) and D-7 (fixpp#763): an enclosing occurrence's delimiter among the direct
// members is a collision the flat instance splitter cannot separate; the occurrence's own delimiter
// is one of its members, so one test covers it and any other. The enclosing occurrences are the
// ones still open, and `pending` holds the delimiter of each: an open group has emitted at least
// the count tag of the group nested in it, before the descent. The path is unclamped, so the test
// holds past `kMaxGroupContextDepth`. The collision is only noted here; `flush_group_ctx_delims`
// reports it, after the clashes that take precedence.
[[nodiscard]] inline std::uint16_t close_group(DelimCapture& cap, std::uint16_t no_tag) {
    std::uint16_t const captured = cap.pending.back();
    ClosedMemberLevel const runs = close_member_level(cap);
    cap.pending.pop_back();
    cap.path.pop_back();
    if (captured != 0) {
        auto const members = std::span<std::uint16_t const>{cap.member_pool}.subspan(
            runs.members.start, runs.members.count);
        // Outermost first.
        auto const hit = std::ranges::find_if(cap.pending, [&](std::uint16_t delimiter) {
            return std::ranges::find(members, delimiter) != members.end();
        });
        bool const collides = hit != cap.pending.end();
        cap.out.push_back(CapturedDelim{
            .rec = make_group_ctx_delim(cap.path, no_tag, captured),
            .collision_no_tag = collides
                                    ? cap.path[static_cast<std::size_t>(hit - cap.pending.begin())]
                                    : std::uint16_t{0},
            .collision_delimiter = collides ? *hit : std::uint16_t{0},
            .full_path = cap.path,
            .members = runs.members,
            .required = runs.required});
    }
    return captured;
}

// 083 T041 — the FR-023 / C-3.4 completeness invariant, shared by both loaders
// (C-1.5: a one-loader fix is a half-restructure).
//
// W2 D-665-1 (fixpp#665, R-W2-7; .specify/665-736-group-context.md §2.4): a
// cross-check of a message's expansion against its captures. Every count tag the
// message's de-duplicated run marks as a group with members must own at least one
// Entity-2 record in that message, at any path. `as_table_view()` registers the
// capture records themselves, so the sweep builds no key: a key built from the
// de-duplicated run's `group_no_tag` chain can name a path no capture holds, or be
// truncated or cyclic, when one count tag's surviving `FieldRef` comes from another
// occurrence. A capture's path is its expansion's stack, which cannot cycle. Returns
// the offending `no_tag` on the first violation, or 0 if the message is complete.
//
// Gate B r1 F1 (fixpp#261 PR review, 2026-08-13) — the predicate below is
// STRUCTURAL (a set of group tags), not `fr.type`. History: 082 made
// `as_table_view()` decide group-ness structurally (`group_first_field(t) !=
// 0`, in `Dictionary::as_table_view()`) while this sweep still tested
// `fr.type == NumInGroup`, so on FIX 4.0/4.1/4.2 — whose `<group>` count
// fields are legacy `INT`-typed — `as_table_view()` registered 4/7/18
// contexts this sweep never examined. Closed by widening both
// `find_context_without_delim_record()` and `find_incomplete_group_context()`
// to take a caller-supplied, sorted `std::span<std::uint16_t const>` of
// structural group tags, and testing SET MEMBERSHIP instead of `fr.type`.
//
// The set is `{tag : group_index_by_no_tag_.contains(tag) AND
// groups_[idx].first_field_tag != 0}`, built by each loader from its OWN
// build-time `groups_` / `group_index_by_no_tag_` — NOT from
// `dict_metadata_handle::groups_` / `group_first_field_impl()` (the
// handle-side table), which is not filled until `LoaderState::finalize()`'s /
// `OrchestraLoaderState::finalize()`'s "Emit groups" block. That re-point was tried and reverted:
// at sweep time the handle-side table is EMPTY, so every tag reads "not a group", the sweep reports
// no violation, and FR-023 silently stops enforcing — three `LoaderDisposition` tests went RED on
// that change. The loader-side `groups_` table, by contrast, IS final at sweep time: both loaders
// finish their first-seen `first_field_tag` projection immediately before calling this sweep
// (xml_loader.cpp's 083 T028/T029 projection loop, orchestra_loader.cpp's 083 T030 projection
// loop), so there was never an ordering problem to solve — only the wrong table being read.
//
// The `first_field_tag != 0` filter leaves out a group no message's capture
// reached (a group declared but reachable from no message). Such a group has no
// member in any message's run either, so the C-3.4a leg below excludes it as well.
//
// A count tag is a candidate iff, on this message's deduped field run, it is a
// structural group tag AND at least one `FieldRef` has `group_no_tag == no_tag` —
// C-3.4a's `!members.empty()` leg, which is what keeps a message that merely
// REUSES a group tag as a plain scalar from reading as a violation.
//
// Enforced at `finalize()` and deliberately NOT at `as_table_view()`, which is
// contractually non-throwing (established by 072, L-063-4) and must stay so.
// `as_table_view()` registers a context key only from a capture record, so it has
// no lookup that could miss; this sweep cross-checks the expansion (B-384-2).
[[nodiscard]] inline std::uint16_t find_context_without_delim_record(
    std::span<FieldRef const> fields, std::span<GroupCtxDelim const> delims,
    // Gate B r1 F1: sorted, unique structural group tags — see the doc
    // comment above for the exact set definition and why it is loader-side.
    std::span<std::uint16_t const> structural_group_tags) noexcept {
    // Every tag that is some group's container — the C-3.4a "has members" test.
    // A hash set and a `lower_bound` per candidate, rather than nested scans.
    std::unordered_set<std::uint16_t> has_members;
    for (auto const& fr : fields) {
        if (fr.group_no_tag != 0) {
            has_members.insert(fr.group_no_tag);
        }
    }
    for (auto const& fr : fields) {
        if (!std::ranges::binary_search(structural_group_tags, fr.tag)) {
            continue;
        }
        if (!has_members.contains(fr.tag)) {
            continue;  // C-3.4a: scalar reuse contributes no context
        }
        // PRECONDITION: `delims` is sorted by `group_ctx_delim_less`, whose first
        // key is `no_tag`. Both call sites (each loader's `finalize()`) sort the
        // per-message records with exactly that comparator immediately before
        // flushing them into the pool this span is a contiguous run of. Stated
        // rather than assumed, because a scan tolerated an unsorted span and this
        // does not — an unsorted span would yield a spurious "no record" and a
        // false load-time rejection.
        auto const it = std::ranges::lower_bound(delims, fr.tag, {}, &GroupCtxDelim::no_tag);
        if (it == delims.end() || it->no_tag != fr.tag) {
            return fr.tag;  // no record for this count tag at any path in this message
        }
    }
    return 0;
}

class dict_metadata_handle {
public:
    explicit dict_metadata_handle(std::pmr::memory_resource* mr) noexcept
        : mr_(mr),
          name_pool_(mr),
          fields_(mr),
          per_msg_field_offsets_(mr),
          required_fields_pool_(mr),
          per_msg_required_offsets_(mr),
          components_(mr),
          components_by_name_(mr),
          component_fields_(mr),
          groups_(mr),
          group_fields_(mr),
          group_required_pool_(mr),
          group_required_offsets_(mr),
          group_ctx_delim_pool_(mr),
          per_msg_group_ctx_delim_offsets_(mr),
          root_tag_pool_(mr),
          per_msg_root_tag_offsets_(mr),
          group_ctx_member_runs_(mr),
          group_ctx_member_pool_(mr),
          group_ctx_required_runs_(mr),
          group_ctx_required_pool_(mr),
          section_group_pool_(mr),
          section_group_member_runs_(mr),
          section_group_member_pool_(mr),
          section_group_required_runs_(mr),
          section_group_required_pool_(mr),
          enum_values_(mr),
          enum_runs_(mr),
          messages_(mr),
          field_by_name_(mr),
          header_tags_(mr) {}

    // Resolve a NameSlice against the (now-stable) name_pool_ data pointer.
    [[nodiscard]] std::string_view name_at(NameSlice ns) const noexcept {
        if (ns.length == 0) {
            return std::string_view{};
        }
        return std::string_view{name_pool_.data() + ns.offset, ns.length};
    }

    // Per-MsgType field-array lookup. Returns the run; `count == 0` if the
    // MsgType is not in the dictionary.
    [[nodiscard]] MsgFieldsRun find_msg_fields(std::string_view msg_type) const noexcept;

    // Per-MsgType required-fields run.
    [[nodiscard]] MsgFieldsRun find_msg_required(std::string_view msg_type) const noexcept;

    // cppcheck-suppress unusedFunction  // public-ish accessor for the originating PMR; kept for
    // future copy/share ops
    [[nodiscard]] std::pmr::memory_resource* mr() const noexcept { return mr_; }

    // ---- Public-API-shaped accessors used by Dictionary methods ----

    [[nodiscard]] FieldRef field_ref_impl(std::string_view msg_type,
                                          std::uint16_t tag) const noexcept;

    [[nodiscard]] std::span<std::uint16_t const> required_fields_impl(
        std::string_view msg_type) const noexcept;

    [[nodiscard]] std::uint16_t group_first_field_impl(std::uint16_t no_tag) const noexcept;

    [[nodiscard]] std::uint16_t length_pair_data_tag_impl(std::uint16_t length_tag) const noexcept;

    [[nodiscard]] std::optional<std::uint16_t> field_by_name_impl(
        std::string_view name) const noexcept;

    [[nodiscard]] std::optional<ComponentRef> component_impl(std::string_view name) const noexcept;

    [[nodiscard]] std::optional<GroupRef> group_impl(std::uint16_t no_tag) const noexcept;

    // Returns the flat FieldRef run for a component (by component_id).
    // Returns empty span if component_id is out of range or field_count == 0.
    [[nodiscard]] std::span<FieldRef const> component_fields_impl(
        std::uint32_t component_id) const noexcept;

    // Returns the flat FieldRef run for a group (by no_tag).
    // Returns empty span if the group has no fields recorded.
    [[nodiscard]] std::span<FieldRef const> group_fields_impl(std::uint16_t no_tag) const noexcept;

    // Gate B r1 F1 (fixpp#201): the GROUP-RELATIVE (bare/global, first-seen)
    // direct required-member set for a group — `own_req` gated by a
    // component-AND accumulator RESET at this group's own boundary (NOT the
    // message-root accumulator that feeds `required_fields_impl`). Consumed
    // by `Dictionary::as_table_view()`'s legacy bare-store loop in place of
    // the old blind `gfr.rule==Required && gfr.group_no_tag==no_tag` filter.
    [[nodiscard]] std::span<std::uint16_t const> group_required_members_impl(
        std::uint16_t no_tag) const noexcept;

    // W2 D-666-2 (fixpp#666, R-W2-10): every tag `msg_type`'s expansion emits at its root level,
    // sorted and unique; empty for a message the handle does not hold.
    [[nodiscard]] std::span<std::uint16_t const> msg_root_tags_impl(
        std::string_view msg_type) const noexcept;

    // 083 T025 (Entity 2), 100: the run of `group_ctx_delim_pool_` holding every
    // per-context delimiter record `msg_type`'s own expansion produced, sorted by
    // `group_ctx_delim_less`; `count == 0` for a message with none, or one the handle
    // does not hold, or a run that overruns the pool.
    [[nodiscard]] MsgFieldsRun msg_group_ctx_delim_run(std::string_view msg_type) const noexcept;

    // 100: calls `fn(record, members, required)` for each delimiter record of `msg_type`,
    // in pool order, with that record's direct members (`group_ctx_member_runs_` is
    // parallel to `group_ctx_delim_pool_`) and, W2 D-665-1, its required direct members
    // (`group_ctx_required_runs_`, parallel too).
    template <class Fn>
    void for_each_group_ctx_record(std::string_view msg_type, Fn const& fn) const {
        auto const run = msg_group_ctx_delim_run(msg_type);
        for (std::size_t i = run.start; i < std::size_t{run.start} + run.count; ++i) {
            fn(group_ctx_delim_pool_[i], run_at(group_ctx_member_runs_, group_ctx_member_pool_, i),
               run_at(group_ctx_required_runs_, group_ctx_required_pool_, i));
        }
    }

    // 100: calls `fn(record, members, required)` for each section record, in pool order
    // (W2 D-665-2: `required` from `section_group_required_runs_`, parallel too).
    template <class Fn>
    void for_each_section_group_record(Fn const& fn) const {
        for (std::size_t i = 0; i < section_group_pool_.size(); ++i) {
            fn(section_group_pool_[i],
               run_at(section_group_member_runs_, section_group_member_pool_, i),
               run_at(section_group_required_runs_, section_group_required_pool_, i));
        }
    }

    // 100: appends one section record. The caller (`collect_section_groups`) passes
    // each key once. W2 D-665-2: with its required members.
    void add_section_group_record(GroupCtxDelim const& key_and_delimiter,
                                  std::span<std::uint16_t const> members,
                                  std::span<std::uint16_t const> required) {
        section_group_pool_.push_back(key_and_delimiter);
        push_run(section_group_member_runs_, section_group_member_pool_, members);
        push_run(section_group_required_runs_, section_group_required_pool_, required);
    }

    // 074 (FR-002): enum {value, description} pairs for `tag`; empty span if the
    // tag has no codeset entry. Binary-searches `enum_runs_` (sorted by tag).
    [[nodiscard]] std::span<EnumValueRef const> enum_values_impl(std::uint16_t tag) const noexcept;

    [[nodiscard]] std::span<MessageEntry const> messages_impl() const noexcept {
        return std::span<MessageEntry const>{messages_};
    }

    // 003-dictionary-codegen (RC#5 — F1 IR data path): the codegen tool needs
    // the FULL per-message field run (required + optional) and tag→FIX-field-
    // name, neither of which the runtime-MVS lookup surface exposed. Build-
    // time codegen-enumeration only; not on any runtime hot path.
    [[nodiscard]] std::span<FieldRef const> message_fields_impl(
        std::string_view msg_type) const noexcept;
    [[nodiscard]] std::string_view field_name_impl(std::uint16_t tag) const noexcept;

    [[nodiscard]] session_version version_impl() const noexcept { return version_; }

    // ---- Build-time state (populated by XmlLoader) ----

    std::pmr::memory_resource* mr_;

    // Name string pool. Appended-to during build. Reserved to its final
    // capacity before any `std::string_view` is bound into it (xml_loader.cpp
    // builds an exact byte budget in a first pass over the DOM).
    std::pmr::vector<char> name_pool_;

    // Per-message field runs concatenated; per-msg run pointed to by
    // `per_msg_field_offsets_[msg_index]`.
    std::pmr::vector<FieldRef> fields_;

    // Parallel to `messages_`. `per_msg_field_offsets_[i]` is the run for the
    // i-th message in `messages_`.
    std::pmr::vector<MsgFieldsRun> per_msg_field_offsets_;

    // Per-message required-fields tag list (flat, with runs).
    std::pmr::vector<std::uint16_t> required_fields_pool_;
    std::pmr::vector<MsgFieldsRun> per_msg_required_offsets_;

    // Components (sorted by component_id == declaration order).
    std::pmr::vector<ComponentRef> components_;
    // Component-name → index lookup (sorted bytewise by name).
    std::pmr::vector<NamedIndex> components_by_name_;
    // Flat FieldRef table for per-component field runs.
    // ComponentRef::first_field_index / field_count index into this vector.
    std::pmr::vector<FieldRef> component_fields_;

    // Groups (sorted by `no_tag` ascending).
    std::pmr::vector<GroupRef> groups_;
    // Flat FieldRef table for per-group field runs.
    // GroupRef::first_field_index / field_count index into this vector.
    std::pmr::vector<FieldRef> group_fields_;

    // Gate B r1 F1 (fixpp#201): bare/global group-relative required-member
    // store. `group_required_offsets_[i]` is the run for `groups_[i]` (SAME
    // index — populated in lockstep in the same finalize() loop that builds
    // `groups_`/`group_fields_`, so no separate sort/lookup key is needed).
    std::pmr::vector<std::uint16_t> group_required_pool_;
    std::pmr::vector<MsgFieldsRun> group_required_offsets_;

    // 083 T025 (Entity 2 — C-2.1/C-2.3): per-message per-context delimiter
    // records. `per_msg_group_ctx_delim_offsets_[i]` is the run for the i-th
    // message in `messages_` (SAME index as `per_msg_field_offsets_`).
    // PMR-allocated on the caller's `memory_resource` alongside the handle's
    // other tables; written ONCE during load and never mutated afterwards.
    // C-2.1's "no mutation path exposed" holds at the surface that matters:
    // this handle is private to `src/dictionary/` (see the file header), and
    // the public `Dictionary` exposes only const accessors over it — there is
    // no setter anywhere in `include/fixpp/dict/`.
    std::pmr::vector<GroupCtxDelim> group_ctx_delim_pool_;
    std::pmr::vector<MsgFieldsRun> per_msg_group_ctx_delim_offsets_;

    // W2 D-666-2 (fixpp#666, R-W2-10): each message's root-level tags (`DelimCapture::root`,
    // sorted and unique), one run per message, pushed beside `per_msg_group_ctx_delim_offsets_`
    // by `flush_group_ctx_delims`. Read by `Dictionary::as_table_view()`, which keeps the count
    // tags among them as the table's root-scalar store.
    std::pmr::vector<std::uint16_t> root_tag_pool_;
    std::pmr::vector<MsgFieldsRun> per_msg_root_tag_offsets_;

    // 100 (research D2 "Arm-1 records"): one member run per delimiter record, parallel
    // to `group_ctx_delim_pool_`, into `group_ctx_member_pool_`. Written by
    // `flush_group_ctx_delims`; read by `Dictionary::as_table_view()`.
    std::pmr::vector<MsgFieldsRun> group_ctx_member_runs_;
    std::pmr::vector<std::uint16_t> group_ctx_member_pool_;

    // W2 D-665-1 (fixpp#665): one required-member run per delimiter record, parallel to
    // `group_ctx_delim_pool_`, into `group_ctx_required_pool_`, each sorted and unique.
    // Written by `flush_group_ctx_delims`; read by `Dictionary::as_table_view()`.
    std::pmr::vector<MsgFieldsRun> group_ctx_required_runs_;
    std::pmr::vector<std::uint16_t> group_ctx_required_pool_;

    // 100 (research D2 "Section records"): the header and trailer section-group
    // records the loaders' section walks fill, at every depth: each record's key
    // (`parent_path`, `no_tag`) and delimiter, its members in a parallel run into
    // `section_group_member_pool_`. Copied into `table_view` by `as_table_view()`.
    std::pmr::vector<GroupCtxDelim> section_group_pool_;
    std::pmr::vector<MsgFieldsRun> section_group_member_runs_;
    std::pmr::vector<std::uint16_t> section_group_member_pool_;
    // W2 D-665-2 (fixpp#665): each section record's required members, sorted and unique, in
    // a run parallel to `section_group_pool_`.
    std::pmr::vector<MsgFieldsRun> section_group_required_runs_;
    std::pmr::vector<std::uint16_t> section_group_required_pool_;

    // 074 (FR-002): flat enum-value store (value+description string_views into
    // the FROZEN name_pool_ — bound in finalize() after the pool is stable) and
    // the per-tag runs index (sorted by tag). Empty for XmlLoader dictionaries.
    std::pmr::vector<EnumValueRef> enum_values_;
    std::pmr::vector<EnumRun> enum_runs_;

    // Messages (sorted bytewise by `msg_type`).
    std::pmr::vector<MessageEntry> messages_;

    // Field-name → tag (sorted by name bytewise).
    std::pmr::vector<FieldNameEntry> field_by_name_;

    // 098-dialect-overlay (FR-022, data-model §A.3, research R-7): the header tags the
    // dictionary declares, sorted and de-duplicated. Filled at finalize by each
    // loader's visited-set walk from its header (QuickFIX XML `<header>`, Orchestra
    // component 1024): fields, component members, NumInGroup tags and group members,
    // each definition walked once. A set walk, not an `expand_field_list` call, so
    // the overlay path's step counter does not charge it. `Dictionary::as_table_view`
    // copies it into `table_view::header_bits_`. Empty when the header is.
    std::pmr::vector<std::uint16_t> header_tags_;

    session_version version_{session_version::Unknown};
};

// 083 T049 (W-11a) — TEST SEAM. Counts entries into
// `Dictionary::as_table_view()`, so the C-ABI witness can assert the view is
// built ONCE per opened session and ZERO times per message (C-9.2a / D-13;
// `dict->as_table_view()` inside the commit path is barred by [const §XV.1]).
//
// Declared in this INTERNAL header, deliberately — not in the public
// `include/fixpp/dict/dictionary.hpp` — mirroring the `fixpp_capi::detail`
// live-state-counter precedent (capi_internal.hpp's `liveness_` member). No
// installed public surface is touched. `tests/capi/` already includes internal
// headers directly.
void bump_as_table_view_call_count() noexcept;
[[nodiscard]] std::uint64_t as_table_view_call_count() noexcept;
void reset_as_table_view_call_count() noexcept;

// Gate B r1 F1 (fixpp#216 P1-1) — TEST SEAM. The FR-023 / C-3.4 completeness
// throws in both loaders' finalize() (xml_loader.cpp, orchestra_loader.cpp)
// hold on every shipped dictionary (C-7.3's zero-population measurement), so
// no witness reaches them by loading an ordinary dialect. When enabled,
// `maybe_drop_first_group_ctx_delim_run_for_testing` truncates the FIRST
// message's per-context delimiter run to zero records, called immediately
// before the completeness check both loaders run (after Entity 2's own
// projection loop, which reads the pool, not the offsets, so nothing else
// observes the truncation). `find_incomplete_group_context` then GENUINELY
// misses at the `lower_bound` above (not a synthetic stand-in) and returns a
// REAL offending `(message, tag)` pair, so the throw fires for the actual
// reason it exists to catch. RAII-reset by the test.
//
#ifdef FIXPP_TEST_HOOKS
// Gate B r2: declaration gated to the repo's house pattern (capi_internal.hpp's
// FIXPP_TEST_HOOKS-gated seams, file_store.cpp's flush-ran witness counter). The DEFINITION stays
// unconditional in dictionary.cpp — that is what lets a test TU defining this macro link against
// the library, which is compiled WITHOUT it. Gating the declaration is what makes a production
// caller unable to NAME it.
void set_force_incomplete_group_context_for_testing(bool enable) noexcept;
#endif  // FIXPP_TEST_HOOKS

// Consulted unconditionally by BOTH loaders' finalize() and therefore NOT gated — it is inert
// (one relaxed atomic load) unless the gated setter above has been called. Same shape as
// engine.cpp's unconditional `test_hook_pre_publish_` consult, which production can never set.
void maybe_drop_first_group_ctx_delim_run_for_testing(dict_metadata_handle& h) noexcept;

// ── 083 /simplify (C-1.5): the last two loader-symmetric blocks, shared ──────
//
// C-1.5's rule is that a one-loader fix is a half-restructure, which is why
// `make_group_ctx_delim`, `group_ctx_delim_less`, `capture_first_emission` and
// `find_context_without_delim_record` already live here. Two more blocks were
// left inline in BOTH `xml_loader.cpp` and `orchestra_loader.cpp` — one of them
// byte-identical, the other differing only in which exception type is thrown —
// with the Orchestra copy's own comment reading "same sort, same key-dedup and
// same run shape as xml_loader.cpp". Documenting a duplication is not the same
// as not having one; both are lifted here so the two walks cannot drift.

// W2 D-665-2 (fixpp#665; .specify/665-736-group-context.md §2.5): a group definition's
// comparison form, {delimiter, sorted-unique direct members, sorted-unique required members}.
// Members are compared as sets: the read and the validator test membership, not order, and a
// capture keeps repeats in emission order. No store of the dictionary holds this form; each keeps
// its own order, and the clash checks build these copies to compare. `SectionGroupSink` keeps one
// per record for as long as it lives (.specify/650-676-677-loader-guards.md §3).
struct canonical_group_def {
    std::uint16_t delimiter = 0;
    std::vector<std::uint16_t> members;
    std::vector<std::uint16_t> required;
    friend bool operator==(canonical_group_def const&, canonical_group_def const&) = default;
};

[[nodiscard]] inline canonical_group_def make_canonical_group_def(
    std::uint16_t delimiter, std::span<std::uint16_t const> members,
    std::span<std::uint16_t const> required) {
    canonical_group_def def{.delimiter = delimiter,
                            .members = {members.begin(), members.end()},
                            .required = {required.begin(), required.end()}};
    sort_unique(def.members);
    sort_unique(def.required);
    return def;
}

// W2 D-665-2: why a load refuses a group context key. `clamp`: two contexts whose unclamped
// ancestor chains differ collapse to one key past `kMaxGroupContextDepth` (#264). `definition`:
// two occurrences reach one key with different canonical definitions. Each loader throws its own
// type (FR-006c) through `throw_group_ctx_clash`. W2 D-686-1 (fixpp#686):
// `ancestor_delimiter`: a direct member of an occurrence, its own delimiter included, equals the
// delimiter of an enclosing occurrence on its unclamped path, which the flat instance splitter
// cannot tell apart (any direct member: fixpp#763 D-7,
// .specify/650-676-677-loader-guards.md §3); both loaders throw `group_delimiter_collision_error`
// for it (`throw_group_ctx_clash`).
enum class group_ctx_clash_kind : std::uint8_t { clamp, definition, ancestor_delimiter };

struct group_ctx_clash {
    group_ctx_clash_kind kind = group_ctx_clash_kind::definition;
    std::uint16_t no_tag = 0;
    // `ancestor_delimiter` only: the enclosing occurrence's delimiter and count tag, and whether
    // the nested occurrence holds that delimiter as a member other than its own delimiter.
    std::uint16_t delimiter = 0;
    std::uint16_t ancestor_no_tag = 0;
    bool ordinary_member = false;
};

// W2 D-686-1 (R-W2-31 item 4): throws the load refusal for `clash`. The ancestor kind is the
// delimiter collision the 072 guard reported, thrown as `group_delimiter_collision_error` by both
// loaders; every other kind is the loader's own `ParseError` (FR-006c), its text `prefix` then the
// kind's. `msg_type` names the message of a message key; empty for a section key (the header or
// trailer walk). One helper so the two loaders' throw sites cannot branch apart.
template <class ParseError>
[[noreturn]] void throw_group_ctx_clash(group_ctx_clash const& clash, std::string_view prefix,
                                        std::string_view msg_type) {
    if (clash.kind == group_ctx_clash_kind::ancestor_delimiter) {
        throw clash.ordinary_member ? group_delimiter_collision_error::make_member(
                                          clash.no_tag, clash.delimiter, clash.ancestor_no_tag)
                                    : group_delimiter_collision_error::make(
                                          clash.no_tag, clash.delimiter, clash.ancestor_no_tag);
    }
    std::string const tag = std::to_string(clash.no_tag);
    if (clash.kind == group_ctx_clash_kind::clamp) {
        throw ParseError(
            std::string{prefix} + "two distinct group contexts for NumInGroup tag " + tag +
            " in message '" + std::string{msg_type} +
            "' have ancestor chains longer than kMaxGroupContextDepth that collapse to the "
            "same context key, so they cannot be stored separately");
    }
    throw ParseError(
        std::string{prefix} + "NumInGroup tag " + tag + " has two different group definitions " +
        (msg_type.empty() ? std::string{"at one header or trailer context key"}
                          : "at one context key in message '" + std::string{msg_type} + "'") +
        " (definition clash): their delimiters, member sets or required sets differ");
}

// Flush ONE message's captured delimiter records into the handle's pool:
// sort → reject clamp collisions and definition clashes → reject ancestor delimiter
// collisions (W2 D-686-1) → dedup by key → append → record the run.
//
// Deduping by key keeps the first capture in expansion order (the sort is stable). It drops
// nothing only while every capture at one key holds one canonical definition (a group reached
// through a component used in both the header and the body is the usual case); W2 D-665-2
// (fixpp#665) refuses a key whose captures differ in it, so the kept capture answers for all.
//
// #264 review: that dedup is SAFE ONLY WHILE THE KEY IS LOSSLESS. Up to
// `kMaxGroupContextDepth` it is: a record's clamped `parent_path` IS its full
// chain, so equal keys imply equal chains and the two captures really are the
// same context. Past K the clamp drops the innermost ancestors, so two DISTINCT
// contexts — say a group reached under two different level-K+1 parents — produce
// byte-identical keys, and this dedup would silently DISCARD the second. The
// store cannot represent them separately (`group_ctx_key::parent_path` is a
// fixed K-element array), so the surviving record would answer for both and a
// message nested under the dropped parent would resolve the WRONG delimiter.
//
// Fixing that in the store is out of reach here; refusing the input is not. A
// collision is reported as a violation, which is strictly better than answering
// wrongly and is the same disposition FR-023 already takes. Returns the clash
// (its kind and `no_tag`), or `nullopt` when the message flushed cleanly — it returns
// rather than throws so each loader keeps its OWN exception type (FR-006c),
// exactly as `find_incomplete_group_context` does.
[[nodiscard]] inline std::optional<group_ctx_clash> flush_group_ctx_delims(dict_metadata_handle& h,
                                                                           DelimCapture& cap) {
    auto const same_key = [](CapturedDelim const& a, CapturedDelim const& b) noexcept {
        return !group_ctx_delim_less(a.rec, b.rec) && !group_ctx_delim_less(b.rec, a.rec);
    };
    auto const canonical = [&cap](CapturedDelim const& c) {
        return make_canonical_group_def(c.rec.delimiter,
                                        std::span<std::uint16_t const>{cap.member_pool}.subspan(
                                            c.members.start, c.members.count),
                                        std::span<std::uint16_t const>{cap.required_pool}.subspan(
                                            c.required.start, c.required.count));
    };
    std::ranges::stable_sort(cap.out, [](CapturedDelim const& a, CapturedDelim const& b) noexcept {
        return group_ctx_delim_less(a.rec, b.rec);
    });
    // Equal keys are adjacent after the sort. Within a run of them, if any two
    // chains (or canonical definitions) differ then some ADJACENT pair differs —
    // equality is transitive — so the pairwise scan is complete, not a sampling.
    for (std::size_t i = 1; i < cap.out.size(); ++i) {
        if (!same_key(cap.out[i - 1], cap.out[i])) {
            continue;
        }
        if (cap.out[i - 1].full_path != cap.out[i].full_path) {
            return group_ctx_clash{.kind = group_ctx_clash_kind::clamp,
                                   .no_tag = cap.out[i].rec.no_tag};
        }
        if (canonical(cap.out[i - 1]) != canonical(cap.out[i])) {
            return group_ctx_clash{.kind = group_ctx_clash_kind::definition,
                                   .no_tag = cap.out[i].rec.no_tag};
        }
    }
    // W2 D-686-1 (fixpp#686) and D-7 (fixpp#763): the first capture, in key order, that
    // `close_group` found holding an enclosing occurrence's delimiter. After the scan above, the
    // captures at one key share one chain and one definition, so any of them answers for the key.
    if (auto const c = std::ranges::find_if(
            cap.out, [](CapturedDelim const& d) { return d.collision_delimiter != 0; });
        c != cap.out.end()) {
        return group_ctx_clash{.kind = group_ctx_clash_kind::ancestor_delimiter,
                               .no_tag = c->rec.no_tag,
                               .delimiter = c->collision_delimiter,
                               .ancestor_no_tag = c->collision_no_tag,
                               .ordinary_member = c->collision_delimiter != c->rec.delimiter};
    }
    auto const last = std::ranges::unique(cap.out, same_key).begin();
    cap.out.erase(last, cap.out.end());
    MsgFieldsRun const run{.start = static_cast<std::uint32_t>(h.group_ctx_delim_pool_.size()),
                           .count = static_cast<std::uint32_t>(cap.out.size())};
    for (auto const& captured : cap.out) {
        h.group_ctx_delim_pool_.push_back(captured.rec);
        // 100: the same occurrence's members, in a run parallel to the pool.
        push_run(h.group_ctx_member_runs_, h.group_ctx_member_pool_,
                 std::span<std::uint16_t const>{cap.member_pool}.subspan(captured.members.start,
                                                                         captured.members.count));
        // W2 D-665-1: and its required members, in a third parallel run.
        push_run(h.group_ctx_required_runs_, h.group_ctx_required_pool_,
                 std::span<std::uint16_t const>{cap.required_pool}.subspan(
                     captured.required.start, captured.required.count));
    }
    h.per_msg_group_ctx_delim_offsets_.push_back(run);
    // W2 D-666-2 (R-W2-10): the message's root-level tags, sorted and unique, unfiltered: whether a
    // tag is a count tag somewhere is known only after the last message is expanded.
    sort_unique(cap.root);
    push_run(h.per_msg_root_tag_offsets_, h.root_tag_pool_, cap.root);
    return std::nullopt;
}

// 100 (research D2 "Section records"): the loaders' header and trailer walks record
// each section group through this sink, which keys a record by the clamped
// `(parent_path, no_tag)` as `make_group_ctx_key` clamps it and keeps the first record
// at a key (header before trailer, declaration order). A record with no member has no
// delimiter and is not stored. Shared by both loaders so the two walks agree on the
// key, the clamp and the first-wins rule. W2 D-665-2 (fixpp#665): a second record at a
// key whose canonical definition differs from the kept one is a definition clash, and so
// is one `SectionWalk` reports for a group reference (R-W2-21); `flush` returns the first
// clash instead of storing, as `flush_group_ctx_delims` does for message keys. W2 D-686-1
// (fixpp#686) and D-7 (fixpp#763): with no clash, `flush` then looks for each enclosing section
// record's delimiter, on the unclamped path, among each record's direct members, and returns the
// first it finds instead of storing.
class SectionGroupSink {
public:
    // `path`: the enclosing section groups' count tags, outermost first, unclamped.
    // `members`: emission order, so the delimiter is the first emission at the group's level.
    // `required`: sorted and unique.
    void record(std::span<std::uint16_t const> path, std::uint16_t no_tag,
                std::vector<std::uint16_t> members, std::span<std::uint16_t const> required) {
        if (members.empty()) {
            return;
        }
        GroupCtxDelim const key = make_group_ctx_delim(path, no_tag, members.front());
        canonical_group_def canonical = make_canonical_group_def(key.delimiter, members, required);
        auto const [it, fresh] = index_.try_emplace(key, out_.size());
        // W2 D-686-1: the record's unclamped chain (`path`, then `no_tag`), for `flush`'s ancestor
        // check, with the kept record that answers for it: a record whose clamped key another
        // record holds still has its own chain, and with no clash the two definitions are equal.
        // The first record at a chain is kept.
        std::vector<std::uint16_t> chain{path.begin(), path.end()};
        chain.push_back(no_tag);
        chains_.emplace(std::move(chain), it->second);
        if (!fresh) {
            if (out_[it->second].canonical != canonical) {
                record_clash(no_tag);
            }
            return;
        }
        out_.push_back(
            {.key = key, .members = std::move(members), .canonical = std::move(canonical)});
    }

    // A definition clash at a section key whose count tag is `no_tag`; the first is kept.
    void record_clash(std::uint16_t no_tag) {
        if (!clash_) {
            clash_ = group_ctx_clash{.kind = group_ctx_clash_kind::definition, .no_tag = no_tag};
        }
    }

    [[nodiscard]] std::optional<group_ctx_clash> flush(dict_metadata_handle& h) const {
        if (clash_) {
            return clash_;
        }
        // W2 D-686-1 (.specify/665-736-group-context.md §4.4): an enclosing record's chain is a
        // proper prefix of the nested one's. `chains_` is in lexicographic order, so the chains
        // between a prefix and a chain it opens all start with that prefix: `open` holds the
        // records that enclose the current chain, outermost first, and nothing is looked up.
        struct open_record {
            std::size_t length;
            std::uint16_t delimiter;
        };
        std::vector<open_record> open;
        std::span<std::uint16_t const> previous;
        for (auto const& [chain, index] : chains_) {
            std::span<std::uint16_t const> const c{chain};
            auto const shared =
                static_cast<std::size_t>(std::ranges::mismatch(previous, c).in1 - previous.begin());
            while (!open.empty() && open.back().length > shared) {
                open.pop_back();
            }
            canonical_group_def const& own = out_[index].canonical;
            auto const hit = std::ranges::find_if(open, [&](open_record const& a) {
                return std::ranges::binary_search(own.members, a.delimiter);
            });
            if (hit != open.end()) {
                return group_ctx_clash{.kind = group_ctx_clash_kind::ancestor_delimiter,
                                       .no_tag = c.back(),
                                       .delimiter = hit->delimiter,
                                       .ancestor_no_tag = c[hit->length - 1],
                                       .ordinary_member = hit->delimiter != own.delimiter};
            }
            open.push_back({.length = c.size(), .delimiter = own.delimiter});
            previous = c;
        }
        for (auto const& r : out_) {
            h.add_section_group_record(r.key, r.members, r.canonical.required);
        }
        return std::nullopt;
    }

private:
    struct key_less {
        [[nodiscard]] bool operator()(GroupCtxDelim const& a,
                                      GroupCtxDelim const& b) const noexcept {
            return group_ctx_delim_less(a, b);
        }
    };
    struct kept_record {
        GroupCtxDelim key;
        std::vector<std::uint16_t> members;  // emission order
        // Built once, when the record is kept: a repeat is compared against it, and `flush`
        // searches its sorted members and stores its required set, so neither copies nor sorts
        // the kept record again.
        canonical_group_def canonical;
    };
    // Orders unclamped chains.
    struct chain_less {
        [[nodiscard]] bool operator()(std::span<std::uint16_t const> a,
                                      std::span<std::uint16_t const> b) const noexcept {
            return std::ranges::lexicographical_compare(a, b);
        }
    };
    std::map<GroupCtxDelim, std::size_t, key_less> index_;
    std::vector<kept_record> out_;
    std::map<std::vector<std::uint16_t>, std::size_t, chain_less> chains_;  // indexes into `out_`
    std::optional<group_ctx_clash> clash_;
};

// W2 D-665-2 (fixpp#665; .specify/665-736-group-context.md §2.5): a tag emitted at a section
// group's level with its required bit relative to the group's interior (the group
// reference's own required= / presence is applied at record time).
struct section_emission {
    std::uint16_t tag = 0;
    bool required = false;
};

// 100 (research D2 "Section records"): the walk state both loaders' section walks share.
// `path` holds the count tags of the section groups enclosing the walk, outermost first,
// unclamped; `sink` receives each group's record. A component or group definition is
// walked once per (definition, enclosing path), and a definition already on the
// current walk is skipped, which ends a cycle. A component met again at a path is replayed
// from its cached projection instead of walked (W2 D-665-2, R-W2-24 and R-W2-22;
// .specify/665-736-group-context.md §2.5; one projection per definition, not per path:
// .specify/650-676-677-loader-guards.md §4). Each loader keeps its format's child dispatch.
class SectionWalk {
public:
    SectionGroupSink sink;
    std::vector<std::uint16_t> path;

    // Enters the definition `def` (a pugixml node's `internal_object()`) and answers true, unless
    // it is on the current walk or was visited at this `path`. The caller calls `leave()` after
    // walking an entered definition. The loaders use this form for a section's own root
    // (Orchestra components 1024 and 1025); a reference goes through `component` or `group`.
    [[nodiscard]] bool enter(void const* def) { return enter_definition(def) == entry::entered; }
    void leave() noexcept { on_path_.pop_back(); }

    // A tag emitted at the open group's level with its required bit. `level` is null at a
    // section's own level, which belongs to no group. A repeat is kept: the table's record
    // stores drop it.
    static void add(std::vector<section_emission>* level, std::uint16_t tag, bool required) {
        if (level != nullptr) {
            level->push_back({.tag = tag, .required = required});
        }
    }

    // W2 D-665-2 (R-W2-22, R-W2-24; R-W2-43): a reference to the component `def` at `level`, `own`
    // being the reference's own required= / presence. The first time at a `path`, `walk()` walks
    // the definition into `level`; its projection is then cached with the bits relative to the
    // component's own interior, so BEFORE `own` is ANDed into them. A component visited at this
    // `path` is replayed from that projection; one on the current walk (a cycle) adds nothing.
    template <class Walk>
    void component(void const* def, std::vector<section_emission>* level, bool own,
                   Walk const& walk) {
        switch (enter_definition(def)) {
            case entry::entered: {
                auto const from = level != nullptr ? level->size() : 0;
                walk();
                leave();
                cache_projection(def, level, from);
                and_scope(level, from, own);
                break;
            }
            case entry::visited:
                replay(def, level, own);
                break;
            case entry::on_walk:
                break;
        }
    }

    // W2 D-665-2 (R-W2-21; R-W2-43): a reference to the group definition `def` with count tag
    // `no_tag` at `level`, `greq` being the reference's own required= / presence. The count tag is
    // emitted at `level` before the descent. An entered definition is walked by `walk(members)` one
    // `path` step deeper, into its own level, and recorded at the parent `path`.
    template <class Walk>
    void group(void const* def, std::uint16_t no_tag, bool greq,
               std::vector<section_emission>* level, Walk const& walk) {
        add(level, no_tag, greq);
        if (enter_group(def, no_tag, greq) != entry::entered) {
            return;
        }
        std::vector<section_emission> members;
        path.push_back(no_tag);
        walk(members);
        path.pop_back();
        leave();
        record_group(def, no_tag, greq, members);
    }

private:
    // Why `enter_definition` did or did not enter a definition.
    enum class entry : std::uint8_t { entered, on_walk, visited };

    [[nodiscard]] entry enter_definition(void const* def) {
        if (std::ranges::find(on_path_, def) != on_path_.end()) {
            return entry::on_walk;
        }
        if (!visited_.emplace(def, path).second) {
            return entry::visited;
        }
        on_path_.push_back(def);
        return entry::entered;
    }

    // R-W2-21: a group definition visited at this `path` is not walked again; when the reference
    // that walked it had a different `greq` and the definition's intrinsic required set is
    // non-empty (it has an entry in `group_refs_`), the two references give two required sets at
    // one key, recorded as a definition clash.
    [[nodiscard]] entry enter_group(void const* def, std::uint16_t no_tag, bool greq) {
        auto const e = enter_definition(def);
        if (e == entry::visited) {
            auto const it = group_refs_.find({def, path});
            if (it != group_refs_.end() && it->second != greq) {
                sink.record_clash(no_tag);
            }
        }
        return e;
    }

    // Records the group `def` entered by `enter_group` and walked into `level`, after
    // `path` is popped back to its parent path: the members in emission order, and the
    // required set `greq ? intrinsic : ∅`, where the intrinsic set is the tags with a set bit.
    void record_group(void const* def, std::uint16_t no_tag, bool greq,
                      std::vector<section_emission> const& level) {
        std::vector<std::uint16_t> members;
        std::vector<std::uint16_t> intrinsic;
        members.reserve(level.size());
        for (auto const& e : level) {
            members.push_back(e.tag);
            if (e.required) {
                intrinsic.push_back(e.tag);
            }
        }
        sort_unique(intrinsic);
        if (!intrinsic.empty()) {
            group_refs_.emplace(std::pair{def, path}, greq);
        }
        sink.record(path, no_tag, std::move(members),
                    greq ? std::move(intrinsic) : std::vector<std::uint16_t>{});
    }

    // After the walk of the component `def` appended `level`'s emissions from index `from` on, each
    // bit relative to the component's own interior, caches that range as the component's
    // projection. The first walk caches it for every later path: only `on_path_` could make two
    // walks of one definition emit differently, on a cycle, and both loaders refuse every cycle
    // before their `finalize` (.specify/650-676-677-loader-guards.md §4). `level` is null only at a
    // section's own level, which nothing replays; an empty projection stored there would answer
    // for the same component inside a group, so none is stored.
    void cache_projection(void const* def, std::vector<section_emission> const* level,
                          std::size_t from) {
        if (level == nullptr) {
            return;
        }
        if (auto const [it, fresh] = projections_.try_emplace(def); fresh) {
            it->second.assign(level->begin() + static_cast<std::ptrdiff_t>(from), level->end());
        }
    }

    // A component `def` that `enter_definition` answered "visited" at `path`: appends its cached
    // projection to `level`, each bit ANDed with `own` (the reference's own required= / presence),
    // and walks nothing. A tag's required bit at record time is then the OR over its emissions at
    // the level. The projection is cached when a walk of `def` at a level returns, and "visited" at
    // `path` is answered only after such a return, so the lookup's end check is the map's guard.
    void replay(void const* def, std::vector<section_emission>* level, bool own) const {
        if (level == nullptr) {
            return;
        }
        auto const it = projections_.find(def);
        if (it == projections_.end()) {
            return;
        }
        for (auto const& e : it->second) {
            level->push_back({.tag = e.tag, .required = e.required && own});
        }
    }

    // ANDs `own` into the bits of the emissions at `level` from index `from` on: a component
    // reference's own required= / presence, applied once its definition is walked.
    static void and_scope(std::vector<section_emission>* level, std::size_t from, bool own) {
        if (level == nullptr) {
            return;
        }
        for (auto i = from; i < level->size(); ++i) {
            (*level)[i].required = (*level)[i].required && own;
        }
    }

    std::vector<void const*> on_path_;
    std::set<std::pair<void const*, std::vector<std::uint16_t>>> visited_;
    // Per group definition walked at a path whose intrinsic required set is non-empty: the walking
    // reference's `greq`. A definition with an empty intrinsic set has no entry: every reference to
    // it gives the empty required set, so no two can differ.
    std::map<std::pair<void const*, std::vector<std::uint16_t>>, bool> group_refs_;
    // Per component definition walked at a group's level: the emissions its walk appended there.
    std::map<void const*, std::vector<section_emission>> projections_;
};

// FR-023 / C-3.4 completeness sweep over every message. Returns the FIRST
// violation as `(message index, offending NumInGroup tag)`, or `nullopt` when
// every count tag each message's run marks as a group with members owns a capture
// record in that message (W2 D-665-1, R-W2-7; the per-message check above).
//
// Returns rather than throws so each loader keeps its OWN exception type
// (FR-006c: `xml_parse_error` vs `orchestra_parse_error`, discriminated by
// catch type) — that difference is the one thing that legitimately varies
// between the two, and it stays at the call site.
//
// `structural_group_tags`: sorted, unique group tags, supplied by the caller
// (each loader's own build-time `groups_` table — see the doc comment on
// `find_context_without_delim_record` above).
[[nodiscard]] inline std::optional<std::pair<std::size_t, std::uint16_t>>
find_incomplete_group_context(dict_metadata_handle const& h,
                              std::span<std::uint16_t const> structural_group_tags) {
    for (std::size_t i = 0; i < h.per_msg_field_offsets_.size(); ++i) {
        auto frun = h.per_msg_field_offsets_[i];
        auto drun = (i < h.per_msg_group_ctx_delim_offsets_.size())
                        ? h.per_msg_group_ctx_delim_offsets_[i]
                        : MsgFieldsRun{};
        // 102 D7 (FR-008): a run that overruns its table is read as empty.
        if (!run_fits(frun.start, frun.count, h.fields_.size())) {
            frun = MsgFieldsRun{};
        }
        if (!run_fits(drun.start, drun.count, h.group_ctx_delim_pool_.size())) {
            drun = MsgFieldsRun{};
        }
        auto const offender = find_context_without_delim_record(
            std::span<FieldRef const>{h.fields_.data() + frun.start, frun.count},
            std::span<GroupCtxDelim const>{h.group_ctx_delim_pool_.data() + drun.start, drun.count},
            structural_group_tags);
        if (offender != 0) {
            return std::pair{i, offender};
        }
    }
    return std::nullopt;
}

// W2 D-685-1 (fixpp#685): sorts one message's expanded fields by tag and keeps ONE entry per
// tag, the first in expansion order (header, body, trailer; document order). Both loaders'
// append_run call it, so the survivor of a repeated tag is the same on every standard library;
// std::ranges::sort leaves the order of equal tags unspecified. std::ranges::stable_sort may
// allocate a buffer of the run's size (load time only).
inline void dedupe_message_fields(std::vector<FieldRef>& fields) {
    std::ranges::stable_sort(
        fields, [](FieldRef const& a, FieldRef const& b) noexcept { return a.tag < b.tag; });
    auto const last =
        std::ranges::unique(fields, [](FieldRef const& a, FieldRef const& b) noexcept {
            return a.tag == b.tag;
        }).begin();
    fields.erase(last, fields.end());
}

}  // namespace fixpp::dict::detail
