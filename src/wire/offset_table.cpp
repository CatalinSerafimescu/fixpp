// SPDX-License-Identifier: AGPL-3.0-or-later
// src/wire/offset_table.cpp — [2b §6.2] OffsetTable eager build + open-address
// overlay + lazy group sub-index. All storage from the captured
// per-message memory_resource; DoS caps enforced with bounded memory.
// 100-wire-group-read-integrity: group reads report a `group_read_status` and
// `is_group` (research D3, D5), superseding 073's `alloc_failed` result field;
// the overlay build's probe bound is a per-build budget whose excess fails the
// build (research D1), superseding the per-insert cap that left a tag un-indexed.

#include <algorithm>
#include <atomic>
#include <chrono>  // noexcept seed fallback entropy (W-P3-2)
#include <cstddef>
#include <cstdint>
#include <fixpp/core/error.hpp>
#include <fixpp/wire/errors.hpp>  // wire::err_* / fail<T> (module error vocab)
#include <fixpp/wire/framer.hpp>
#include <fixpp/wire/group_view.hpp>         // group_context complete type (063 T006/T008)
#include <fixpp/wire/length_data_carry.hpp>  // presence scan's Length+Data split (100, D11)
#include <fixpp/wire/length_data_pairs.hpp>  // standard Length+Data pairs (fixpp#426)
#include <fixpp/wire/offset_table.hpp>
#include <fixpp/wire/tag_scan.hpp>  // accumulate_tag_digit (SC-004 / 040-inbound-tag-overflow)
#include <fixpp/wire/view.hpp>      // group_slice
#include <memory_resource>
#include <new>
#include <random>  // per-process overlay seed (W-P3-2)
#include <span>

namespace fixpp::wire {

namespace {

constexpr std::byte SOH{0x01};
constexpr std::byte EQ{static_cast<std::byte>('=')};

// Given the byte offset of the value (val_start, the byte AFTER '='),
// walk backward past the '=' and the tag digits to find the byte index of
// the first tag digit (i.e., the start of the full "tag=value" field).
// Returns val_start if the buffer layout is somehow invalid (defense).
constexpr std::uint32_t field_start_from_val(std::byte const* frame_base,
                                             std::uint32_t val_start) noexcept {
    if (val_start == 0U) {
        return 0U;  // pathological: no room for '='
    }
    // val_start - 1 is the '=' byte.  Walk backward past tag digits.
    std::uint32_t p = val_start - 1U;  // points at '='
    while (p > 0U) {
        auto c = static_cast<unsigned char>(frame_base[p - 1U]);
        if (c < '0' || c > '9') {
            break;  // the byte before is NOT a digit — p-1 is the field start
        }
        --p;
    }
    // p now points at the first tag digit (or 0 if the tag starts at offset 0)
    // but we need to handle the case where p==val_start-1 (no digits walked):
    // that means val_start-1 IS already the '=' which makes no sense for a
    // valid tag=value field; just return as-is (paranoia guard).
    return p;
}

// FNV-1a-ish mix for a 16-bit tag — cheap, good enough for the overlay. The
// per-process `seed` is XORed into the FNV basis so the slot for a tag is
// unpredictable across processes, defeating the crafted-collision false-absent
// (W-P3-2). One XOR on constants the optimizer already folds — no hot-path cost.
constexpr std::uint32_t mix(std::uint16_t tag, std::uint32_t seed) noexcept {
    std::uint32_t h = 2166136261U ^ seed;
    h = (h ^ (tag & 0xFFU)) * 16777619U;
    h = (h ^ ((static_cast<std::uint32_t>(tag) >> 8U) & 0xFFU)) * 16777619U;
    return h;
}

// Compute the per-process overlay seed once. noexcept-safe: build() (and all
// four ctors) are noexcept, so a throwing std::random_device must NOT escape and
// std::terminate — fall back to a coarse entropy mix (steady_clock XOR an ASLR'd
// address, splitmix-finalised). Either way the result is unpredictable to a
// remote peer, which is all W-P3-2 needs (the reject-oracle is far too weak for
// seed recovery at 16-bit tags / whole authenticated frames per probe).
std::uint32_t compute_process_seed() noexcept {
    try {
        std::random_device rd;
        return static_cast<std::uint32_t>(rd());
    } catch (...) {
        auto ticks =
            static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
        static int anchor = 0;
        std::uint64_t x =
            ticks ^ static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(&anchor));
        x ^= x >> 30U;
        x *= 0xbf58476d1ce4e5b9ULL;
        x ^= x >> 27U;
        x *= 0x94d049bb133111ebULL;
        x ^= x >> 31U;
        return static_cast<std::uint32_t>(x);
    }
}

// Process-wide seed storage (magic static init once). Read into each table's
// seed_ at build() so find()'s hot path never touches the guard variable.
// Atomic so the TEST/FUZZ-ONLY set_overlay_seed_for_testing() hook can never
// race a concurrent build()'s read (Gate B PR #166 round-1 Finding 2c).
std::atomic<std::uint32_t>& overlay_seed_storage() noexcept {
    static std::atomic<std::uint32_t> seed{compute_process_seed()};
    return seed;
}

}  // namespace

namespace detail {
void set_overlay_seed_for_testing(std::uint32_t seed) noexcept {
    overlay_seed_storage().store(seed, std::memory_order_relaxed);
}
}  // namespace detail

std::size_t OffsetTable::overlay_cap_for(std::size_t n) noexcept {
    std::size_t want = ((n * 5U) / 4U) + 1U;  // 1.25 * n
    std::size_t cap = 8U;
    while (cap < want) {
        cap <<= 1U;
    }
    return cap;
}

OffsetTable::OffsetTable(frame_view const& frame, std::pmr::memory_resource* mr) noexcept
    :
#ifndef NDEBUG
      gen_{frame.token()},
#endif
      cfg_{},

      entries_(mr),
      overlay_(mr),
      group_index_(mr),
      nested_cache_(mr) {
    build(frame);
}

OffsetTable::OffsetTable(frame_view const& frame, std::pmr::memory_resource* mr,
                         dict_hooks hooks) noexcept
    :
#ifndef NDEBUG
      gen_{frame.token()},
#endif
      cfg_{},
      hooks_{hooks},
      entries_(mr),
      overlay_(mr),
      group_index_(mr),
      nested_cache_(mr) {
    build(frame);
}

OffsetTable::OffsetTable(frame_view const& frame, std::pmr::memory_resource* mr,
                         Config cfg) noexcept
    :
#ifndef NDEBUG
      gen_{frame.token()},
#endif
      cfg_{cfg},

      entries_(mr),
      overlay_(mr),
      group_index_(mr),
      nested_cache_(mr) {
    build(frame);
}

OffsetTable::OffsetTable(frame_view const& frame, std::pmr::memory_resource* mr, Config cfg,
                         dict_hooks hooks) noexcept
    : OffsetTable(frame, mr, cfg, hooks, 0) {}

OffsetTable::OffsetTable(frame_view const& frame, std::pmr::memory_resource* mr, Config cfg,
                         dict_hooks hooks, std::size_t reserve_entries) noexcept
    :
#ifndef NDEBUG
      gen_{frame.token()},
#endif
      cfg_{cfg},
      hooks_{hooks},
      entries_(mr),
      overlay_(mr),
      group_index_(mr),
      nested_cache_(mr) {
    build(frame, reserve_entries);
}

void OffsetTable::build(frame_view const& frame, std::size_t reserve_entries) noexcept {
    // A noexcept build must NOT let a throwing `mr` (bad_alloc) escape — that
    // would std::terminate (004 T059 / Codex adversarial review: the reify
    // lazy view() rebuild made first-field-access an OOM kill-switch). On
    // allocation failure we degrade EXACTLY like the DoS-cap path below:
    // empty table, status_ = out_of_memory, find()/get<>() → field-absent.
    try {
        // 093 (data-model E-3): the up-front reserve, clamped to the entry cap, since
        // the table never holds more. Inside the try, so a reserve the resource cannot
        // serve takes the bad_alloc arm below.
        if (reserve_entries != 0U) {
            entries_.reserve(std::min(reserve_entries, cfg_.max_offset_entries));
        }
        auto buf = frame.bytes();
        frame_base_ = buf.data();
        seed_ = overlay_seed_storage().load(std::memory_order_relaxed);  // snapshot (W-P3-2)
        std::size_t i = 0;
        std::size_t const n = buf.size();

        // Length+Data carry: when the previous field was a Length tag, the
        // current (Data) field is read by fixed byte count rather than SOH
        // delimiter so embedded SOH inside Data values is handled correctly.
        std::uint16_t pending_data_tag = 0;
        std::uint32_t pending_data_len = 0;

        while (i < n) {
            std::size_t const tag_start = i;
            std::uint32_t tag = 0;
            while (i < n && buf[i] != EQ && buf[i] != SOH) {
                auto c = static_cast<unsigned char>(buf[i]);
                if (c < '0' || c > '9') {
                    status_ = err_invalid_field_format();
                    entries_.clear();
                    return;
                }
                if (!fixpp::wire::accumulate_tag_digit(tag, c)) {
                    status_ = err_tag_out_of_range();
                    entries_.clear();
                    return;
                }
                ++i;
            }
            if (i >= n || buf[i] != EQ || i == tag_start) {
                status_ = err_invalid_field_format();
                entries_.clear();
                return;
            }
            ++i;  // step over '='
            std::size_t const val_start = i;
            std::size_t val_len = 0;

            // Capture and CONSUME the Length→Data carry up-front: it applies
            // ONLY to the field immediately following its Length tag. Clearing
            // it here means a non-adjacent later field can never inherit a stale
            // count (W-P2-1b) — the else arm below re-arms it only for a Length
            // tag's true successor.
            std::uint16_t const carry_tag = pending_data_tag;
            std::uint32_t const carry_len = pending_data_len;
            pending_data_tag = 0;
            pending_data_len = 0;

            // Length+Data: if the previous field was a Length tag naming THIS
            // Data tag, read it by fixed byte count instead of scanning for SOH.
            if (carry_tag != 0 && static_cast<std::uint16_t>(tag) == carry_tag) {
                // Bound via SUBTRACTION (val_start <= n always) so
                // val_start + carry_len can never wrap size_t on ANY width — the
                // latent 32-bit heap-OOB escalation (W-P2-1a). carry_len is
                // already saturated to the frame size by accumulate_bounded.
                if (carry_len > n - val_start) {
                    // Declared length runs past the frame end: malformed.
                    status_ = err_invalid_field_format();
                    entries_.clear();
                    return;
                }
                std::size_t const end = val_start + carry_len;  // <= n, no wrap
                // FIX requires the byte after a counted Data value to be SOH.
                // This whole-frame scanner always sees a trailing
                // `10=NNN<SOH>` checksum field after the body (Framer-validated
                // before build()), so a legitimate counted value can never
                // reach exactly `n` — `end == n` swallows the checksum tail and
                // is just as malformed as a non-SOH end byte (Gate B PR #166
                // Finding 1 / B-004-6). Index accepts ONLY `end < n &&
                // buf[end] == SOH`; reject otherwise rather than blindly skip
                // and desync into the next field (W-P2-1a).
                if (end >= n || buf[end] != SOH) {
                    status_ = err_invalid_field_format();
                    entries_.clear();
                    return;
                }
                val_len = carry_len;
                i = end + 1U;  // end < n verified above; step over the SOH
            } else {
                while (i < n && buf[i] != SOH) {
                    ++i;
                }
                val_len = i - val_start;
                if (i < n) {
                    ++i;  // step over SOH
                }
                // If this was a Length tag, record the expected data length for
                // the immediately-following Data tag. The length is bounded to
                // the frame size: a lying over-large length saturates to n (=>
                // the subtraction bound above rejects it) rather than wrapping
                // uint32 (W-P2-1c / P3-1).
                if (std::uint16_t const dt =
                        hooks_.data_tag_for_length(static_cast<std::uint16_t>(tag));
                    dt != 0) {
                    std::uint32_t dlen = 0;
                    // cppcheck-suppress-begin knownConditionTrueFalse  -- false only where size_t
                    // is 64-bit
                    auto const cap =
                        static_cast<std::uint32_t>(n > 0xFFFFFFFFULL ? 0xFFFFFFFFULL : n);
                    // cppcheck-suppress-end knownConditionTrueFalse
                    for (std::size_t k = val_start; k < val_start + val_len; ++k) {
                        auto const c = static_cast<unsigned char>(buf[k]);
                        if (c < '0' || c > '9') {
                            break;
                        }
                        (void)fixpp::wire::accumulate_bounded(dlen, c, cap);
                    }
                    pending_data_tag = dt;
                    pending_data_len = dlen;
                }
            }

            if (entries_.size() >= cfg_.max_offset_entries) {
                status_ = err_offset_table_full();
                entries_.clear();
                return;
            }
            // 100 (T071): constructed in place, so each member is stored once, into
            // the slot. Copying in a temporary instead lets the narrow stores of
            // `tag` and `group_index_link` be reread as one wider load, which
            // cannot store-forward.
            entries_.emplace_back(static_cast<std::uint32_t>(val_start),
                                  static_cast<std::uint32_t>(val_len),
                                  static_cast<std::uint16_t>(tag), std::uint16_t{0});
        }

        // Build the open-address overlay over first occurrences.
        std::size_t const cap = overlay_cap_for(entries_.size());
        overlay_.assign(cap, 0U);
        auto const mask = static_cast<std::uint32_t>(cap - 1U);
        // DoS bound: a frame whose distinct tags hash-collide under mix() could
        // make each insert probe O(occ), i.e. O(occ^2) total within the
        // wire_offset_table_full cap.
        // 100 (research D1): the probes of the whole insert loop are counted
        // against one per-build budget of `kMaxBuildProbe` per occurrence, so the
        // build stays O(occ). A probe is one step past an occupied slot
        // (inspecting the home slot costs none), and an occurrence whose tag is
        // already indexed walks to that tag's slot, so its steps count too. The
        // build fails at the step that takes the running total over the budget,
        // as every other build-failure arm does (wire_offset_table_full, empty
        // table), so a table that built indexes every distinct tag's first
        // occurrence.
        constexpr std::size_t kMaxBuildProbe = 128;
        std::size_t const probe_budget = kMaxBuildProbe * entries_.size();
        std::size_t probes = 0;
        for (std::size_t e = 0; e < entries_.size(); ++e) {
            std::uint16_t const tag = entries_[e].tag;
            std::uint32_t slot = mix(tag, seed_) & mask;
            bool already_indexed = false;
            while (overlay_[slot] != 0U) {
                if (entries_[overlay_[slot] - 1U].tag == tag) {
                    already_indexed = true;  // keep FIRST occurrence
                    break;
                }
                slot = (slot + 1U) & mask;
                if (++probes > probe_budget) {
                    status_ = err_offset_table_full();
                    entries_.clear();
                    overlay_.clear();
                    return;
                }
            }
            if (!already_indexed) {
                overlay_[slot] = static_cast<std::uint32_t>(e) + 1U;
            }
        }
    } catch (std::bad_alloc const&) {
        entries_.clear();
        overlay_.clear();
        status_ = fail(core::error::out_of_memory);
    }
}

core::expected_t<OffsetTable::entry> OffsetTable::find(std::uint16_t tag) const noexcept {
    check_alive();
    if (!status_) {
        return fail<entry>(status_.error());
    }
    if (overlay_.empty()) {
        return err_required_field_missing<entry>();
    }
    auto const mask = static_cast<std::uint32_t>(overlay_.size() - 1U);
    std::uint32_t slot = mix(tag, seed_) & mask;
    std::size_t probes = 0;
    while (overlay_[slot] != 0U) {
        entry const& en = entries_[overlay_[slot] - 1U];
        if (en.tag == tag) {
            return en;
        }
        slot = (slot + 1U) & mask;
        if (++probes > overlay_.size()) {
            break;
        }
    }
    return err_required_field_missing<entry>();
}

void OffsetTable::check_alive() const noexcept {
#ifndef NDEBUG
    (void)frame_view_slice_access::make(frame_base_, 0, gen_).bytes();
#endif
}

// 063 T006: set/read the stored group_context (msg_type + bounded
// parent-no_tag path) — see offset_table.hpp for the ownership/seeding
// contract. Copies the constituent fields (never the `group_context` type
// itself, which offset_table.hpp only forward-declares).
void OffsetTable::set_group_context(group_context const& ctx) const noexcept {
    // W2 D-736-1 (fixpp#736): a table with no entries stores no context. No group read on such a
    // table reaches the stored context (group_resolved returns first), and the shared empty view
    // dict::reify hands every null handle is such a table, so a `const` call must not write it.
    if (entries_.empty()) {
        return;
    }
    group_ctx_msg_type_ = ctx.msg_type;
    group_ctx_parent_path_ = ctx.parent_path;
    group_ctx_depth_ = ctx.depth;
}

group_context OffsetTable::stored_group_context() const noexcept {
    return group_context{.msg_type = group_ctx_msg_type_,
                         .parent_path = group_ctx_parent_path_,
                         .depth = group_ctx_depth_};
}

// 065 T003: public seed accessor for a C-ABI group cursor's OWN context
// (this table's stored context, pushed with `no_tag`) — see offset_table.hpp
// for the full contract. Out-of-line: `group_context` is only forward-declared
// in the header, so `.pushed()` needs the complete type (available here via
// group_view.hpp).
group_context OffsetTable::group_context_for(std::uint16_t no_tag) const noexcept {
    return stored_group_context().pushed(no_tag);
}

// 063 Defect B (T021): parse a NumInGroup count field's DECLARED value from
// the frame bytes via the shared saturating scanner (parse_bounded_u32,
// tag_scan.hpp). Non-digit bytes stop accumulation; the actual instance scan
// is separately bounded by entries_.size(), so a malformed/lying count can
// never over-consume.
static std::uint32_t parse_declared_count(std::byte const* base,
                                          OffsetTable::entry const& e) noexcept {
    return parse_bounded_u32(std::span<std::byte const>{base + e.offset, e.length});
}

// 100 (T071 fix): the public form asks the membership callback at every level's
// own tests, as it always did (a default `group_resolution` names no definition).
std::size_t OffsetTable::consume_group_extent(std::size_t count_idx, group_context const& ctx,
                                              std::uint8_t depth, bool& overflow) const noexcept {
    return consume_group_extent(count_idx, ctx, dict_hooks::group_resolution{}, depth, overflow);
}

bool OffsetTable::is_group_member(dict_hooks::group_resolution const& def, group_context const& ctx,
                                  std::uint16_t no_tag, std::uint16_t tag) const noexcept {
    if (def.definition_known) {
        return std::ranges::find(def.members, tag) != def.members.end();
    }
    return hooks_.group_member_fn()(hooks_.opaque_dict(), ctx, no_tag, tag);
}

std::size_t OffsetTable::consume_group_extent(std::size_t count_idx, group_context const& ctx,
                                              dict_hooks::group_resolution const& def,
                                              std::uint8_t depth, bool& overflow) const noexcept {
    if (depth >= kMaxGroupDepth) {
        overflow = true;  // T022: nesting deeper than K=16 -> err_group_too_large
        return count_idx;
    }
    std::size_t const first = count_idx + 1U;
    if (first >= entries_.size()) {
        return first;  // count field is last entry -> empty group
    }
    if (hooks_.opaque_dict() == nullptr || hooks_.group_member_fn() == nullptr) {
        return first;  // dict-free callers have no membership to walk
    }
    std::uint16_t const group_no_tag = entries_[count_idx].tag;
    std::uint16_t const delim = entries_[first].tag;
    // Confirm this count field really heads a group in-context (its delimiter
    // is a member); otherwise it is a plain scalar -> zero extent.
    if (!is_group_member(def, ctx, group_no_tag, delim)) {
        return first;
    }
    std::uint32_t const declared = parse_declared_count(frame_base_, entries_[count_idx]);
    if (declared == 0U) {
        return first;  // zero-count consumes no extent (B-004-7)
    }
    // Context under which THIS group's nested members are registered
    // (its container path + its own no_tag).
    group_context const child = ctx.pushed(group_no_tag);
    // fixpp#215 item 5: the "query before you advance" rule, stated ONCE.
    //
    // The walk below reaches a tag at two structurally different positions —
    // the instance-opening delimiter, and an ordinary member inside an instance
    // — and at BOTH it must ask the same question before stepping over it: is
    // this tag itself a nested group's count tag in the CHILD context? The test
    // is "the immediately-following entry is a member of the group this tag
    // would open". If yes, consume that nested group's FULL extent; if no,
    // advance one entry.
    //
    // Getting this wrong at either position produces the same Defect-B failure:
    // a bare `++k` past a nested count field leaves the walk inside the nested
    // group's instances, so the nested group's repeated delimiter is mistaken
    // for an outer-instance boundary and the outer extent truncates.
    //
    // Two degenerate cases fall through to the plain `at + 1U`, deliberately:
    // a tag that is the LAST entry (the `at + 1U < entries_.size()` bound), and
    // a nested group declaring 0 instances (which returns `at + 1` from the
    // zero-count arm above). Both behave exactly as they did before.
    //
    // The two call sites previously carried this logic inline, once each, with
    // the overflow check written only in the descent branch. Checking it after
    // BOTH branches is equivalent: `overflow` is false on entry (every setter
    // returns immediately) and the non-descent branch cannot set it.
    //
    // 100 (T071 fix): whether a tag opens a nested group is still asked of the
    // membership callback, which a tag that is no group's count tag answers without a
    // store lookup. A nested group it confirms is resolved once, and that level's own
    // tests read the definition (when the resolver names one).
    auto consume_one = [&](std::size_t at) noexcept -> std::size_t {
        if (at + 1U < entries_.size() &&
            hooks_.group_member_fn()(hooks_.opaque_dict(), child, entries_[at].tag,
                                     entries_[at + 1U].tag)) {
            dict_hooks::group_resolution const nested =
                hooks_.group_resolve_fn() != nullptr
                    ? hooks_.group_resolve_fn()(hooks_.opaque_dict(), child, entries_[at].tag)
                    : dict_hooks::group_resolution{};
            return consume_group_extent(at, child, nested, static_cast<std::uint8_t>(depth + 1U),
                                        overflow);
        }
        return at + 1U;  // ordinary tag — no nested descent
    };
    std::size_t k = first;
    std::uint32_t inst = 0;
    // Consume exactly `declared` instances (Approach A), each delimited by
    // `delim`; the scan is also hard-bounded by entries_.size() so a lying
    // declared count can never run off the end (fail-closed). Declared-vs-
    // actual mismatch flagging is the validator's job (plan.md).
    while (k < entries_.size() && inst < declared && entries_[k].tag == delim) {
        std::size_t const inst_start = k;
        // 083 C-8.0c: position 1 — the instance-opening delimiter.
        k = consume_one(k);
        if (overflow) {
            return k;  // at the cap, RETURN rather than burn `declared` no-op
                       // iterations (C-8.0c.3)
        }
        while (k < entries_.size() && entries_[k].tag != delim) {
            // Membership is checked against the OUTER group here (position 2 is
            // inside an instance): a non-member ends this instance, and the
            // group. Only once the tag is known to belong does `consume_one`
            // decide whether it also OPENS a nested group.
            if (!is_group_member(def, ctx, group_no_tag, entries_[k].tag)) {
                break;
            }
            // 083 C-8.0c: position 2 — an ordinary member inside an instance.
            k = consume_one(k);
            if (overflow) {
                return k;
            }
        }
        if ((k - inst_start) > cfg_.max_group_entries_per_instance) {
            overflow = true;  // T022: per-level entry cap breach
            return k;
        }
        ++inst;
    }
    return k;
}

core::expected_t<OffsetTable::group_index> OffsetTable::group(std::uint16_t no_tag) const noexcept {
    dict_hooks::group_resolution def{};
    return group_resolved(no_tag, def);
}

core::expected_t<OffsetTable::group_index> OffsetTable::group_resolved(
    std::uint16_t no_tag, dict_hooks::group_resolution& def) const noexcept {
    check_alive();
    if (!status_) {
        return fail<group_index>(status_.error());
    }
    // DICT-FREE CONSTRUCTION DECLINES (fixpp#220). Without a membership
    // oracle nothing in this frame can be established as a repeating group,
    // so this function does not answer for a dict-free table: it reports the
    // group ABSENT, which is the same answer the dict-aware path below gives
    // for a tag not registered as a group in this table's context (100, step 3).
    // group_slices() then yields an empty span and the C-ABI reports
    // TYPE_MISMATCH -- the documented E-2 / CA-010-read result ("not a
    // spurious group instance", 066 contracts/inbound-parse.md).
    //
    // WHAT THIS REPLACED. This branch used to bound the extent at
    // rest-of-message and cap each wire-delimiter-split instance over it.
    // That rule is the surviving fragment of the pre-`55b13459` heuristic
    // extent walk, whose end-of-message fallback was removed from the
    // dict-aware path as a P1 in that commit and never from this one. Kept
    // here it produced TWO defects from one cause: trailing top-level fields
    // were absorbed into the last instance -- reaching group_slices_status()
    // and so the typed group_view<GroupT>, not merely the cap -- and a
    // caller-tightened max_group_entries_per_instance could reject a
    // conforming frame outright.
    //
    // WHY DECLINING RATHER THAN A BETTER GUESS. There is no sound
    // wire-only rule: [2b 4.7] defines the boundary as the dictionary's
    // first-field-of-group rule per [FIX50SP2 3], so absent a dictionary the
    // boundary is undefined, not merely hard to compute. Both reference
    // engines decline for the same reason -- QuickFIX C++ returns from
    // Message::setGroup when DataDictionary::getGroup fails, forming no
    // Group at all; QuickFIX/J guards every parseGroup call site on a
    // non-null dictionary. Neither derives a group extent from the wire.
    //
    // 100 (research D2): the order below is D2's six steps. Step 1, the decline,
    // also covers a dict-aware bundle with no registration callback, which only the
    // test seam can build.
    if (!hooks_.can_establish_groups()) {
        return err_required_field_missing<group_index>();
    }
    // Step 2: locate the count entry; absent -> absent.
    std::size_t count_idx = entries_.size();
    for (std::size_t e = 0; e < entries_.size(); ++e) {
        if (entries_[e].tag == no_tag) {
            count_idx = e;
            break;
        }
    }
    if (count_idx == entries_.size()) {
        return err_required_field_missing<group_index>();
    }
    // This table's stored membership context (msg_type + bounded parent
    // path). A ROOT table is seeded at `MessageView` construction time
    // (`MessageView::group<>()` re-applies the same value, idempotent);
    // a NESTED sub-table is seeded once by `build_nested_subview`.
    group_context const ctx = stored_group_context();
    // Step 3: registration decides group-ness, before anything reads the value or
    // the next field. Not registered -> not a group, which answers as absent does
    // (`err_required_field_missing`); `group_slices_status().is_group` and `find()`
    // tell the two apart.
    // 100 (T071 fix): one resolver call answers step 3, and its definition (when it
    // names one) answers step 5 and the walk's same-context membership tests.
    def = hooks_.group_resolve_fn()(hooks_.opaque_dict(), ctx, no_tag);
    if (!def.registered) {
        return err_required_field_missing<group_index>();
    }
    // Step 4: a registered count field that is the last entry -> present, zero
    // instances.
    std::size_t const first = count_idx + 1U;
    if (first >= entries_.size()) {
        return group_index{no_tag, first, 0U};
    }
    // Step 5: a registered count whose next field is not a member of its group ->
    // present, zero instances. The value is not read: a declared 0, a value with no
    // leading digit and a lying count all land here or in step 6.
    std::uint16_t const delim = entries_[first].tag;
    if (!is_group_member(def, ctx, no_tag, delim)) {
        return group_index{no_tag, first, 0U};
    }
    // Step 6: the extent walk, unchanged.
    // 063 Defect B: nesting-aware extent. The pre-063 flat
    // `seen_in_instance` heuristic truncated a multi-entry NESTED group at
    // its 2nd entry (its repeated delimiter looked like a new outer
    // instance). consume_group_extent recursively consumes each nested
    // group's full declared extent so the outer slice encloses all of it.
    bool overflow = false;
    std::size_t const group_end = consume_group_extent(count_idx, ctx, def, ctx.depth, overflow);
    if (overflow) {
        return err_group_too_large<group_index>();
    }
    // 085: the flat per-instance cap loop that used to run here
    // unconditionally, after what was then a dict-aware/dict-free if/else,
    // was removed from the dictionary path. Why it could go: consume_group_extent's per-instance
    // cap check (the `max_group_entries_per_instance` comparison) already caps the same
    // nesting-aware instances whose extent its own return, immediately after that check, returns;
    // the flat partition that used to run here merely refined that one, and consume_group_extent
    // returns as soon as its own check breaches — so the flat loop's cap comparison could never be
    // the first to fire on this path.
    //
    // 220: the dict-free arm that loop was relocated INTO is now gone as
    // well — this function declines for a dict-free table at its entry
    // guard above, so there is no second arm and no second cap.
    // `OffsetTable::group()` is a dictionary-only operation.
    //
    // What stands in the flat loop's place (C-1, standing): this
    // function's entire per-instance DoS defence is now
    // consume_group_extent's cap over the instances whose extent it
    // returns. Any future change to that walk (the
    // instance-opening rule at `consume_one`'s position-1 call, the cap
    // check itself, or the delimiter consume_group_extent resolves at
    // its `delim` assignment) MUST re-verify the cap still measures the
    // partition the function's return describes, or re-introduce an
    // independent per-instance cap in this function.
    return group_index{no_tag, first, group_end - first};
}

// 389: `OffsetTable::group_slices_reserve_bound()` was DELETED here.
//
// It summed the DECLARED instance counts of the top-level group count-fields
// (clamped to `entries_.size()`) to reserve the single shared `group_slices_`
// vector once. Its own justification was the defect: *"each contributes >= its
// actual pushes (consume_group_extent caps instances at `declared`)"* — but that
// cap governs the EXTENT WALK, which uses the WIRE delimiter, while the pushes
// happen in `group_slices_status()`'s SPLIT LOOP, which re-splits that extent
// with the DICTIONARY delimiter under no cap. Two delimiters, one cap, and an
// inference across them.
//
// It is gone rather than repaired because repairing it preserves the shape that
// broke: an estimator and a split loop, in two places, that must agree forever.
// 083 changed the loop and left the estimator, and nothing detected it for two
// features. Each group now allocates exactly its own slice count, so there is
// no second place to keep in agreement. See the `group_span` comment in
// offset_table.hpp and B&L B-389-1.

// 073 T003: public span wrapper — UNCHANGED signature, one-line delegation that
// drops the status (see `group_slices_result` in offset_table.hpp for the reader
// that needs it, and the grep that lists this wrapper's callers).
std::span<group_slice const> OffsetTable::group_slices(std::uint16_t no_tag) const noexcept {
    return group_slices_status(no_tag).slices;
}

// 073 T003: status-bearing form (research.md §D2 mode (b), FR-002
// originate-at-failure).
// 100 (research D5, D10): a group wire limit reports `limit_exceeded` and caches
// nothing; a group with instances pushes its cache row after the count pass and
// before the slice allocation, and pops it when that allocation throws; an answer
// that needs no slices is cached when its row fits and served uncached when it
// does not. So the cache holds only completed reads.
group_slices_result OffsetTable::group_slices_status(std::uint16_t no_tag) const noexcept {
    check_alive();
    // Already materialized for this no_tag — return its own array. 389: this
    // span is now stable for the table's whole lifetime, not merely until the
    // next group is materialized.
    for (auto const& gs : group_index_) {
        if (gs.no_tag == no_tag) {
            return {.slices = {gs.data, gs.count},
                    .status = group_read_status::ok,
                    .is_group = gs.is_group};
        }
    }
    // 389: this group's OWN exact-sized array. Nothing here can move a span
    // handed out for a different `no_tag` — those live in their own arrays.
    //
    // The single `allocate()` below is sized by a COUNT PASS using the same
    // `is_boundary` the fill loop uses, so the allocation is EXACT. That is
    // what keeps PR #181's arena constraint met: growing a vector instead —
    // backed by the fixed null-upstream monotonic arena — strands every
    // superseded buffer, since such a resource never reuses one. The count
    // pass is load-bearing, not an optimization — deleting it re-opens #181.
    // Magnitude deliberately omitted: it is a RESULT parameterized by the
    // STL's growth factor. B&L B-389-1 carries the figure and its platform.
    dict_hooks::group_resolution def{};
    auto gi = group_resolved(no_tag, def);
    // 100 (research D5): `group()` stopped at a group wire limit (the
    // per-instance entry cap or the nesting depth). It allocates nothing, so
    // the failure recurs on a repeat, and no row is pushed (research D10).
    // Any other `group()` error (an absent tag, a tag that is not a group here,
    // a table whose own build failed) answers as not a group; a nested read
    // resolves a failed sub-build from the sub-table's build status (research D7).
    if (!gi && gi.error() == core::error::wire_group_too_large) {
        return {.slices = {}, .status = group_read_status::limit_exceeded};
    }
    // 100 (research D3): the read established `no_tag` as a group (zero
    // instances included). Cached with the row, so a repeat answers the same.
    bool const is_group = gi.has_value();
    if (gi) {
        std::size_t const first = gi->first_entry();
        // group() now returns the bounded extent (excluding trailing
        // top-level fields). Use gi->entry_count() to derive group_end so
        // slices stay within the member-set boundary. ([PR68-09] fix.)
        std::size_t const group_end = first + gi->entry_count();
        if (first < entries_.size() && first < group_end) {
            // Each reappearance of the group's first field (the entry
            // after the count) starts a new occurrence; slice in document
            // order from one delimiter up to (but excluding) the next.
            // The loop is bounded by group_end, NOT entries_.size(), so
            // trailing top-level fields are never included in the last
            // instance slice. ([PR68-09] boundary fix.)
            // 083 T058 (C-8.2 / C-8.4): the boundary delimiter is now
            // resolved from the DICTIONARY, keyed on this table's STORED
            // context — `(msg_type, stored_group_context().parent_path,
            // no_tag)`, the SAME key the validator's descent uses, which is
            // what makes FR-021b's agreement structural rather than
            // coincidental.
            //
            // NOT `group_context_for(no_tag)`: that returns
            // `stored_group_context().pushed(no_tag)` and would
            // query one path element too long, violating Entity 1's
            // "parent_path EXCLUDES no_tag" invariant.
            //
            // 384 RESOLVES C-8.4, whose two rows were BOTH stale here.
            // The archaeology — which row said what, and why each went
            // stale — is in the C-8.4 AMENDMENT dated 2026-09-07 and in
            // brain/components/wire.md; what stays here is the CONDITION
            // this code runs under.
            //
            // This fallback is not justified as CORRECT. The two
            // constructions disagree on a divergent context — pinned by
            // tests/wire/typed_read_split_agreement_test.cpp
            // `OutOfScopeWireProbesUnchanged`, which builds the
            // half-threaded table on purpose as its pre-083 oracle. It is
            // justified as REQUESTED and BOUNDED:
            //   - requested: 384 removed the `= nullptr` default from every
            //     dict-aware OffsetTable/MessageView ctor, so this shape can
            //     no longer be built by omission. ⚠️ Removing the default
            //     does NOT remove the shape — a delimiter callback that
            //     ANSWERS 0 reaches this same fallback without any caller
            //     writing a null (see the guard's own comment). The default
            //     removal narrows the accidental spelling; the answer space
            //     still contains a value equivalent to absence.
            //   - bounded: this `delim` is membership-VALIDATED before use.
            //     group() proceeds only after confirming the
            //     wire's first tag after the count IS a member of this group
            //     in this context, so an arbitrary attacker-chosen tag can
            //     never become the delimiter — unlike #220's extent, which
            //     had no oracle at all. For a message that CONFORMS to FIX's
            //     "every instance opens with the group's first field" rule
            //     the wire tag and the dictionary's answer coincide; they
            //     diverge only where the dictionary's per-context record
            //     disagrees with the order actually on the wire, which is
            //     precisely what the oracle a caller declined to supply
            //     exists to arbitrate.
            //
            // There is deliberately no "or the context did not resolve"
            // branch: the splitter cannot observe that state.
            std::uint16_t delim = entries_[first].tag;
            if (hooks_.opaque_dict() != nullptr && hooks_.group_delim_fn() != nullptr) {
                group_context const ctx = stored_group_context();
                // 384 (C-8.4 row 2): a 0 answer means the store has no
                // delimiter record for `(msg_type, parent_path, no_tag)`. We
                // are already past group()'s membership check, so the
                // dictionary has asserted that this no_tag HAS members in
                // this context; a missing delimiter record alongside a
                // non-empty member set is an INCONSISTENT dictionary, not an
                // absent group. Declining here would drop instances the
                // membership oracle just confirmed are present, so the
                // membership-validated wire tag is kept instead. Reachable
                // through the hand-built table_view surface
                // (`add_group_member` without `set_group_first` — pinned by
                // tests/wire/offset_table_test.cpp
                // `GroupSlicesKeepsWireDelimiterWhenDelimStoreAnswersZero`).
                // A LOADED dictionary cannot reach it, and the reason is
                // TWO loader facts:
                //   (1) neither loader ever STORES a record with delimiter
                //       0 — both guard the push on `captured != 0`
                //       (xml_loader.cpp / orchestra_loader.cpp, 083 T036 /
                //       FR-006 / C-6.1); and
                //   (2) since W2 D-665-1 `as_table_view()` registers a context
                //       key only from a capture record, writing that record's
                //       delimiter (before W2 it did a store lookup and wrote
                //       back whatever it got, including 0, and the FR-023 /
                //       C-3.4 sweep was the brace that kept a registered
                //       context from missing its record).
                // (1)+(2) => the delimiter written is non-zero. ⚠️ An earlier
                // version of this comment said the FR-023 sweep was NOT
                // load-bearing "because it never inspects delimiter" — that
                // is backwards, and it pointed the reader away from the
                // guard that carries the claim. See B&L B-384-2, which keeps
                // both wrong versions on purpose.
                // 100 (T071 fix): the resolver's delimiter, from `group()`'s one
                // lookup, when it names the definition; the delimiter callback answers
                // the same key the same way.
                if (std::uint16_t const d =
                        def.definition_known
                            ? def.delimiter
                            : hooks_.group_delim_fn()(hooks_.opaque_dict(), ctx, no_tag);
                    d != 0) {
                    delim = d;
                }
            }
            // ── PASS 1 (389): count boundaries, reserve EXACTLY ──
            // ONE definition of the boundary, used by BOTH passes. An
            // earlier draft spelled the predicate twice and defended it as
            // "a shared lambda would hide a divergence the way the deleted
            // estimator did". ⚠️ That argument is BACKWARDS, and it is
            // recorded because it nearly re-created the very defect it was
            // invoked against: the estimator failed because two DIFFERENT
            // computations lived in two FUNCTIONS across a feature boundary
            // with nothing forcing agreement — a sum over wire-declared
            // counts on one side, a delimiter-driven boundary scan on the
            // other. One expression in one scope makes divergence
            // structurally IMPOSSIBLE; that is the opposite shape, not the
            // same one.
            auto const is_boundary = [&](std::size_t k) noexcept {
                return (k == group_end) || (k > first && entries_[k].tag == delim);
            };
            //
            //
            // The count is EXACT, not an upper bound: the pushed ranges
            // PARTITION [first, group_end). At every push `inst_start` is
            // the previous boundary's `k`, and boundaries strictly increase,
            // so `inst_start < k` always holds and no push is empty.
            std::size_t n_slices = 0;
            for (std::size_t k = first; k <= group_end; ++k) {
                if (is_boundary(k)) {
                    ++n_slices;
                }
            }
            // 100 (research D10): the row is pushed now, after the count pass
            // and before the slice allocation, so a read that cannot cache its
            // row fails before it consumes the slices' bytes, and every repeat
            // on a monotonic resource fails the same way. The row's span is
            // written once the slices are filled.
            try {
                group_index_.push_back(
                    group_span{.data = nullptr, .count = 0, .no_tag = no_tag, .is_group = true});
            } catch (std::bad_alloc const&) {
                return {.slices = {}, .status = group_read_status::alloc_failed};
            }
            group_slice* slices = nullptr;  // arena buffer, sized by the count pass
            // Exactly `n_slices`, once. Throws `bad_alloc` on arena
            // exhaustion, which the catch around it turns into the 073 /
            // L-065-2 `alloc_failed` degrade after popping the row pushed
            // above, so the failed read caches nothing (100, research D10).
            //
            // ⚠️ The `n_slices == 0` arm is DEFENSIVE AND PROVABLY DEAD, the
            // same shape as the `: 0U` ternary arm below. The enclosing
            // guard establishes `first < group_end`, so the count loop runs
            // at least once, and `is_boundary(group_end)` is UNCONDITIONALLY
            // true — therefore `n_slices >= 1` here, always. Codecov reports
            // this line as a PARTIAL branch for exactly that reason; it is
            // not a coverage gap and MUST NOT be "fixed" by inventing a test
            // for it. The guard is kept so a future change to the boundary
            // rule cannot silently reach `allocate(0, …)`.
            if (n_slices > 0) {
                try {
                    slices = static_cast<group_slice*>(
                        resource()->allocate(n_slices * sizeof(group_slice), alignof(group_slice)));
                } catch (std::bad_alloc const&) {
                    // 073 T003: on a nested sub-table this is the mode-(b)
                    // origin (FR-002) — the sub-table built non-null but its
                    // own slice materialization exhausted the arena.
                    group_index_.pop_back();
                    return {.slices = {}, .status = group_read_status::alloc_failed};
                }
            }

            std::uint32_t n_written = 0;

            // ── PASS 2: fill ──
            std::size_t inst_start = first;
            for (std::size_t k = first; k <= group_end; ++k) {
                if (is_boundary(k)) {
                    // RC#2 fix: slice must begin at the delimiter's "tag="
                    // prefix, NOT at its value. Walk back from val_start to
                    // find the first digit of the tag ([2b §4.7]).
                    std::uint32_t const fs =
                        field_start_from_val(frame_base_, entries_[inst_start].offset);
                    std::byte const* d = frame_base_ + fs;
                    // End = one past the last value byte of the last field
                    // in this instance (which terminates before the trailing
                    // SOH — length is exclusive of SOH by contract).
                    std::uint32_t const end_off = entries_[k - 1U].offset + entries_[k - 1U].length;
                    // The `: 0U` arm is DEFENSIVE AND PROVABLY DEAD, which
                    // is why it shows as the one uncovered line in this
                    // function. `inst_start` is only ever set to a previous
                    // boundary's `k`, and boundaries strictly increase, so
                    // `inst_start < k` at every push ⇒ `entries_[k - 1U]` is
                    // at or after `entries_[inst_start]` ⇒ `end_off > fs`.
                    // Kept rather than removed: it costs nothing, and the
                    // alternative is an unchecked subtraction. Two
                    // independent instruments agree it cannot fire — the
                    // partition argument above, and llvm-cov measuring zero
                    // executions across the wire and C-ABI suites.
                    std::size_t const len =
                        (end_off > fs) ? static_cast<std::size_t>(end_off - fs) : 0U;
                    slices[n_written++] = group_slice{.data = d, .len = len};
                    inst_start = k;
                }
            }
            // The row is trivially copyable, so `group_index_` reallocation
            // memcpys it and the arena buffer it points at never moves.
            group_index_.back().data = slices;
            group_index_.back().count = n_written;
            return {
                .slices = {slices, n_written}, .status = group_read_status::ok, .is_group = true};
        }
    }
    // 100 (research D10): an answer that needs no slices (absent, not a
    // group, zero instances read). Recomputing it allocates nothing and
    // yields the same answer, so a row that does not fit leaves it uncached.
    // W2 D-736-1 (fixpp#736): a table with no entries caches no row either, so
    // a `const` read never writes the shared empty view dict::reify hands
    // every null handle (nor a table whose own build failed).
    if (!entries_.empty()) {
        try {
            group_index_.push_back(
                group_span{.data = nullptr, .count = 0, .no_tag = no_tag, .is_group = is_group});
        } catch (std::bad_alloc const&) {
            // Served uncached: the repeat recomputes the same answer.
        }
    }
    return {.slices = {}, .status = group_read_status::ok, .is_group = is_group};
}

// 062 T005: dict-aware sub-view-over-slice builder (see offset_table.hpp for
// the ownership/lifetime/RC1 contract). Placement-constructs into `mr`,
// mirroring the established `mr->allocate(size, align)` + placement-new
// arena pattern (`async_mutex::async_lock`'s `mr->allocate` call).
OffsetTable* OffsetTable::build_nested_subview(std::byte const* data, std::size_t len,
                                               std::pmr::memory_resource* mr, Config cfg,
                                               dict_hooks hooks, detail::generation_token gen,
                                               group_context const& ctx) noexcept {
    try {
        // RC1: slice-scoped `len+1` — the terminal SOH is provably already
        // present in the parent frame buffer at `data+len` (the slice is
        // interior to a well-formed, checksum-terminated frame in which
        // every field is SOH-terminated). This widens ONLY this build's
        // input span, not the shared `group_slice.len` — the whole-frame
        // `build()` guard above (`end >= n || buf[end] != SOH`) is untouched
        // and passes because the widened span's last byte IS that SOH.
        frame_view const fv = frame_view_slice_access::make(data, len + 1U, gen);
        void* mem = mr->allocate(sizeof(OffsetTable), alignof(OffsetTable));
        // Dict-aware ctor is MANDATORY on the nested-descent path (INV-G7);
        // never the dict-free fallback. Placement-new into arena (`mr`) memory:
        // the sub-OffsetTable is owned by the per-message arena and freed with
        // it, not heap-owned (gsl::owner not adopted in this codebase).
        // 083 T057 (C-8.1) / fixpp#426: `hooks` carries the delimiter oracle
        // bundled with the SAME dictionary's membership oracle, so this sub-
        // table can no longer resolve one from a different dictionary than
        // the other — see nested_group_slices()'s doc comment.
        // W2 D-667-1 (fixpp#667): the sub-table is built under the root's `cfg`. It
        // tokenises the slice itself, so its entries need not be a subset of the
        // root's (a Data value the root read whole can split here), and a nested
        // read can meet a cap the root's read did not.
        // cppcheck-suppress-begin legacyUninitvar  -- placement new initialises table
        // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
        auto* table = ::new (mem) OffsetTable(fv, mr, cfg, hooks);
        // cppcheck-suppress-end legacyUninitvar
        // 063 T008: seed the new sub-table's stored context VERBATIM (no
        // further push — see nested_group_slices()'s doc comment).
        table->set_group_context(ctx);
        return table;
    } catch (std::bad_alloc const&) {
        return nullptr;  // degrade: caller serves absent rather than throw
    }
}

// 100 (research D11 step 2): whether `tag` occurs anywhere in the instance slice,
// nested instances included, by a field walk that allocates nothing and splits
// Length+Data through `hooks`, as `OffsetTable::build` splits a frame. It walks the
// bytes `build_nested_subview` hands the sub-table's build (`len + 1`, RC1). A field
// the walk cannot read ends it with the tag not found, so it never reports a tag
// the C getter's `field_iterator` scan of the same slice would not reach.
static bool slice_has_tag(std::byte const* data, std::size_t len, std::uint16_t tag,
                          dict_hooks const& hooks) noexcept {
    std::span<std::byte const> const buf{data, len + 1U};
    length_data_carry carry;
    std::size_t i = 0;
    while (i < buf.size()) {
        std::size_t const tag_start = i;
        std::uint32_t t = 0;
        while (i < buf.size() && buf[i] != EQ && buf[i] != SOH) {
            auto const c = static_cast<unsigned char>(buf[i]);
            if (c < '0' || c > '9' || !fixpp::wire::accumulate_tag_digit(t, c)) {
                return false;
            }
            ++i;
        }
        if (i >= buf.size() || buf[i] != EQ || i == tag_start) {
            return false;
        }
        auto const field_tag = static_cast<std::uint16_t>(t);
        if (field_tag == tag) {
            return true;
        }
        auto const value = carry.read_value(buf, i + 1U, field_tag, hooks);
        if (!value) {
            return false;
        }
        i = value->end + 1U;
    }
    return false;
}

// 073 (D2): resolve a built (or failed) nested sub-table pointer to the
// status-bearing result in ONE place, so both exits of nested_group_slices share
// a single definition — the two-exit drift this centralises is exactly the class
// of bug the T004 checklist audit caught (cache-hit vs final exit diverging).
// A read ends at its first failure, in this order:
//   (a) t == nullptr           — the shell allocation failed, or (100, research
//                                D10) the call's cache row did not fit, so no
//                                sub-table was built;
//   (c) build_status() failed  — `out_of_memory` (`OffsetTable::build`'s
//                                `catch (std::bad_alloc const&)`) is
//                                `alloc_failed`; 100 (research D7):
//                                `wire_offset_table_full` (the sub-table's entry
//                                cap or its probe budget) is `limit_exceeded`. A
//                                build that failed for any other reason keeps
//                                073's not-failed scope (FR-007 disjointness): the
//                                sub-table's `group()` answers it as not a group;
//   (b) group_slices_status()  — the sub-table's own read failed
//                                (feedback_status_origin_must_cover_all_alloc_catch_sites).
// 100 (research D11): a failure is kept only for a tag registered in the call's
// `ctx`, asked through the caller's `hooks` (a bundle with no registration
// callback answers not registered, as `OffsetTable::group()`'s step 1 declines),
// and present in the instance slice, in that order; otherwise the read answers
// as for a tag it cannot establish as a group. It never reads the root table's
// own `hooks_`, so the caller's split decides both (fixpp#426).
//
// R-W2-43 (h): the failure half is `nested_failure_result`, out of line, so a healthy answer
// carries neither the slice scan nor its frame.
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(noinline)
#else
[[gnu::noinline, gnu::cold]]
#endif
static nested_slices_result nested_failure_result(
    group_read_status failure, std::byte const* slice_data, std::size_t slice_len,
    std::uint16_t nested_no_tag, dict_hooks const& hooks, group_context const& ctx) noexcept {
    bool const registered =
        hooks.can_establish_groups() &&
        hooks.group_resolve_fn()(hooks.opaque_dict(), ctx, nested_no_tag).registered;
    if (!registered || !slice_has_tag(slice_data, slice_len, nested_no_tag, hooks)) {
        return nested_slices_result{.slices = {}, .status = group_read_status::ok};
    }
    return nested_slices_result{.slices = {}, .status = failure};
}

static nested_slices_result resolve_nested_result(
    OffsetTable const* table, std::byte const* slice_data, std::size_t slice_len,
    std::uint16_t nested_no_tag, dict_hooks const& hooks, group_context const& ctx) noexcept {
    group_read_status failure = group_read_status::ok;
    if (table == nullptr) {
        failure = group_read_status::alloc_failed;                  // mode (a)
    } else if (auto const built = table->build_status(); !built) {  // mode (c)
        if (built.error() == core::error::out_of_memory) {
            failure = group_read_status::alloc_failed;
        } else if (built.error() == core::error::wire_offset_table_full) {
            failure = group_read_status::limit_exceeded;
        }
    }
    if (failure == group_read_status::ok) {
        auto const s = table->group_slices_status(nested_no_tag);  // mode (b)
        if (s.status == group_read_status::ok) {
            // 100 (research D3): without a failure, the sub-table's own answer.
            return nested_slices_result{
                .slices = s.slices, .status = group_read_status::ok, .is_group = s.is_group};
        }
        failure = s.status;
    }
    return nested_failure_result(failure, slice_data, slice_len, nested_no_tag, hooks, ctx);
}

// 062 T006: single flat nested-subview cache (see offset_table.hpp for the
// full keying/ownership contract — ROOT-owned, keyed by
// `(slice_data, hooks.opaque_dict(), nested_no_tag)`, dedupes the sub-table
// build across distinct no_tags on the same slice AND the same bundle.
// fixpp#426 (Gate B r9 R-1) added the bundle to the key; a warm hit used to
// serve the first caller's dictionary to every later one).
nested_slices_result OffsetTable::nested_group_slices(std::byte const* slice_data,
                                                      std::size_t slice_len,
                                                      std::uint16_t nested_no_tag, dict_hooks hooks,
                                                      detail::generation_token gen,
                                                      group_context const& ctx) const noexcept {
    if (slice_data == nullptr) {
        return nested_slices_result{.slices = {},
                                    .status = group_read_status::ok};  // absent, not a failure
    }
    // Zero-length, alloc-free liveness check ([2b §6.4] INV-G6): the cache
    // scan below can return on a WARM (slice_data, bundle, nested_no_tag) hit
    // without ever touching `gen` again, so a stale token would otherwise be
    // served silently instead of fault-closing. `.bytes()` -> check_alive()
    // traps in debug on a stale token; no-op in release. Mirrors the mint at
    // build_nested_subview, but with len=0 so it never builds/allocs
    // — must not regress the FR-004b zero-alloc-on-repeat gate.
    (void)frame_view_slice_access::make(slice_data, 0, gen).bytes();
    // fixpp#426 (Gate B r9 R-1): a row matches only when it was built with the
    // SAME bundle this call carries. Both warm branches below serve a cached
    // sub-table, and neither used to look at `hooks` at all — so the first
    // caller's dictionary decided the split for every later caller, silently,
    // which is the mismatched-pairing defect this PR exists to remove and a
    // contradiction of design §3 ("BOTH overloads take dict_hooks from their
    // caller"). The identity is `opaque_dict()`; see the sufficiency condition
    // on `nested_cache_row::hooks_key` in offset_table.hpp — and re-derive it
    // there rather than trusting it here.
    void const* const hooks_key = hooks.opaque_dict();
    // Single pass over the flat cache, over the rows the D-668-1 rule below does
    // not pass over:
    //  - exact (slice, hooks, no_tag) hit → serve that row;
    //  - otherwise remember the FIRST such row for this slice AND bundle so a second
    //    distinct no_tag on the SAME slice reuses its already-built
    //    sub-OffsetTable (one sub-table indexes every nested group in the
    //    slice). FIRST-wins keeps the prior `break`-on-first-same-slice
    //    semantics: a failed build_nested_subview pushes a `table == nullptr`
    //    row, so a slice may hold a null row followed by a non-null one, and
    //    taking the first means a stale null costs one rebuild.
    //    ⚠️ Do NOT restate a build COUNT here. An earlier revision of this
    //    comment claimed the count was "identical" to the pre-cache behaviour;
    //    adding the bundle to the key changed which rows are candidates and
    //    falsified it silently, because nothing re-runs a comment. The
    //    CONDITION (first-wins per (slice, bundle)) is what survives an edit.
    // W2 D-668-1 (fixpp#668): a row is passed over only when its sub-table built
    // healthy and was seeded with a context other than `ctx`. A null row and a row
    // whose build failed stay candidates in every context: the null row serves its
    // exact key and, as the first candidate for its slice, makes the call build; a
    // failed build answers from its build status and the call's own `ctx`
    // (resolve_nested_result), never its stored context, which a table with no
    // entries does not hold (D-736-1), so a context check there would place one
    // more failing sub-table per context.
    OffsetTable* table = nullptr;
    bool found_slice = false;
    for (auto const& row : nested_cache_) {
        if (row.slice_data != slice_data || row.hooks_key != hooks_key) {
            continue;
        }
        if (row.table != nullptr && row.table->build_status().has_value() &&
            !detail::same_group_context(row.table->group_ctx_msg_type_,
                                        row.table->group_ctx_parent_path_,
                                        row.table->group_ctx_depth_, ctx)) {
            continue;
        }
        if (row.nested_no_tag == nested_no_tag) {
            // 073 T004 (D2 cache-hit exit): resolve against `row.table`, NOT
            // the function-scope local `table` — the local is still nullptr
            // for a same-no_tag match (only assigned from `row.table` in the
            // `!found_slice` branch below, which does not run for a matching
            // row). Using the local here would report alloc_failed on
            // every warm cache-hit of a healthy group (FR-006/FR-007
            // violation). Every failure origin is resolved inside
            // resolve_nested_result, the same way at both exits.
            return resolve_nested_result(row.table, slice_data, slice_len, nested_no_tag, hooks,
                                         ctx);
        }
        if (!found_slice) {
            table = row.table;
            found_slice = true;
        }
    }
    // W2 D-736-1 (fixpp#736; R-W2-43 (h), R-W2-44 (4)): a root with no entries has handed
    // out no instance slice, so any slice passed here belongs to another table, outside
    // this overload's precondition. Declined as a tag the read cannot establish as a
    // group, before both writes to the cache below, so nothing is cached or built on the
    // root (the shared empty view dict::reify hands every null handle is one). A row is
    // written only past this test, so such a root's cache has none and the scan above
    // serves it nothing; the test costs a warm hit nothing.
    if (entries_.empty()) [[unlikely]] {
        return nested_slices_result{
            .slices = {}, .status = group_read_status::ok, .is_group = false};
    }
    if (table == nullptr) {
        // 100 (research D10): the row is pushed BEFORE the build, so a call whose
        // row does not fit builds nothing and fails as a null sub-table does
        // (mode (a), through resolve_nested_result); its repeat fails the same
        // way. The built table, or null, is written into the pushed row.
        try {
            nested_cache_.push_back(nested_cache_row{.slice_data = slice_data,
                                                     .hooks_key = hooks_key,
                                                     .nested_no_tag = nested_no_tag,
                                                     .table = nullptr});
        } catch (std::bad_alloc const&) {
            return resolve_nested_result(nullptr, slice_data, slice_len, nested_no_tag, hooks, ctx);
        }
        std::size_t const row = nested_cache_.size() - 1U;
        // 083 T057 (C-8.1) / fixpp#426: `hooks` is the CALLER's bundle,
        // forwarded whole — never mixed with this table's own `hooks_`. A
        // caller passing a dictionary other than this table's own now gets
        // ITS delimiter oracle on the nested split too, closing the
        // mismatched-pairing sibling brain/components/wire.md records
        // ("the DELIMITER oracle (#384)").
        table = build_nested_subview(slice_data, slice_len, resource(), cfg_, hooks, gen, ctx);
        nested_cache_[row].table = table;
    } else {
        // 100 (research D10): this call reuses an earlier row's sub-table for the
        // same slice and bundle. A row that does not fit leaves the answer
        // uncached; the repeat finds the same earlier row and the same table.
        try {
            nested_cache_.push_back(nested_cache_row{.slice_data = slice_data,
                                                     .hooks_key = hooks_key,
                                                     .nested_no_tag = nested_no_tag,
                                                     .table = table});
        } catch (std::bad_alloc const&) {
            // Served uncached.
        }
    }
    // 073 T004 (D2 final exit): resolve against the post-build local `table`
    // (the same resolution as the cache-hit exit, shared via the helper).
    return resolve_nested_result(table, slice_data, slice_len, nested_no_tag, hooks, ctx);
}

// 065 T004: convenience overload — forwards to the overload above using
// THIS table's own `hooks_` and a build-mode-safe token
// (`token_for_nested_cache()`). The algorithm + cache keying stay UNTOUCHED.
// Out-of-line: needs the complete `group_context` type (only forward-declared
// in the header).
nested_slices_result OffsetTable::nested_group_slices(std::byte const* slice_data,
                                                      std::size_t slice_len,
                                                      std::uint16_t nested_no_tag,
                                                      group_context const& ctx) const noexcept {
    return nested_group_slices(slice_data, slice_len, nested_no_tag, hooks_,
                               token_for_nested_cache(), ctx);
}

}  // namespace fixpp::wire
