#pragma once
// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/support/wire_test_hooks.hpp — TEST/FUZZ-ONLY wire-layer test hooks.
//
// Gate B PR #166 round-1 Finding 2b: `detail::set_overlay_seed_for_testing`'s
// DECLARATION previously lived in the INSTALLED public header
// `include/fixpp/wire/offset_table.hpp`, exposing a test-only override hook
// on the shipped public surface. The DEFINITION stays in
// `src/wire/offset_table.cpp` (external linkage unchanged; the symbol still
// ships in libfixpp) — only the declaration moves here, into a non-installed
// test-support header, so production consumers never see it.

#include <cstddef>
#include <cstdint>
#include <fixpp/wire/offset_table.hpp>

namespace fixpp::wire::detail {

// TEST/FUZZ-ONLY: override the per-process overlay hash seed that mix() folds
// in (W-P3-2). Lets the collision witness craft a deterministic 128-collision
// set and the wire fuzzer stay reproducible WITHOUT compiling the library
// with a fuzz-only macro (which would fuzz a different binary). MUST be
// called before constructing the OffsetTable(s) under test. Never called on
// the production path; the seed is otherwise randomised once per process.
void set_overlay_seed_for_testing(std::uint32_t seed) noexcept;

}  // namespace fixpp::wire::detail

namespace fixpp::wire {

// 073 T001: TEST-ONLY nested_cache_ introspection (declared as an
// unconditional friend of OffsetTable in offset_table.hpp; see that header for
// the rationale). Given a ROOT table,
// resolves the sub-table already cached for
// `(slice_data, hooks.opaque_dict(), nested_no_tag)` in
// `nested_cache_`, or `nullptr` if no matching row exists (never requested,
// OR the row's build itself failed — research.md §D2 mode (a)). Does NOT
// trigger a build: the caller must already have invoked
// `nested_group_slices(slice_data, ..., nested_no_tag, ...)` once so the row
// exists. Production code must not call it.
// W2 D-668-1 (fixpp#668): one key can hold a row per context, since a healthy row
// serves only its own sub-table's context; this returns the key's FIRST row,
// whatever that sub-table's context.
struct offset_table_test_access {
    // fixpp#426 (Gate B r11 T-1): `hooks` is REQUIRED and has NO default. The
    // cache key is `(slice_data, hooks.opaque_dict(), nested_no_tag)`, and this
    // seam used to compare only the first and last — so with two bundles over
    // one slice it could hand back the OTHER dictionary's sub-table. No caller
    // could hit it yet (each built a single bundle), but an introspection seam
    // that cannot tell the two apart is blind to the very distinction the
    // production key exists to make.
    //
    // ⚠️ Deliberately not defaulted to the root's own `hooks_`: that would need
    // no caller churn and would silently MISS any row cached through the 6-arg
    // overload with a foreign bundle — trading one blindness for a subtler one.
    // A required parameter also turns every call site into a COMPILE ERROR,
    // which is how this file's own 389 note says to find the whole population.
    [[nodiscard]] static OffsetTable const* resolve(OffsetTable const& root,
                                                    std::byte const* slice_data,
                                                    dict_hooks const& hooks,
                                                    std::uint16_t nested_no_tag) noexcept {
        for (auto const& row : root.nested_cache_) {
            if (row.slice_data == slice_data && row.hooks_key == hooks.opaque_dict() &&
                row.nested_no_tag == nested_no_tag) {
                return row.table;
            }
        }
        return nullptr;
    }

    // 100 (tasks T007 (b)): the overlay seed a built table snapshotted at build(). The process
    // seed has no getter, so `probe_cluster_100.hpp`'s seed guard builds a small table and reads
    // its seed here to learn the seed in force before a cell replaces it.
    [[nodiscard]] static std::uint32_t seed_of(OffsetTable const& table) noexcept {
        return table.seed_;
    }

    // 100 (tasks T012, T015): the sizes of the two cache rows, so an arena-stepping cell can
    // name which allocation of a group read failed (a `group_index_` row, a `nested_cache_`
    // row) without restating the private structs' layout.
    static constexpr std::size_t group_span_size = sizeof(OffsetTable::group_span);
    static constexpr std::size_t nested_cache_row_size = sizeof(OffsetTable::nested_cache_row);

    // W2 (fixpp#736; .specify/665-736-group-context.md §1.5): the number of `group_index_` rows
    // a table holds, so a cell can tell whether a `const` read cached a row on a table.
    [[nodiscard]] static std::size_t group_index_size(OffsetTable const& table) noexcept {
        return table.group_index_.size();
    }

    // W2 (fixpp#668; .specify/665-736-group-context.md §7.4): the number of `nested_cache_` rows
    // a root holds. `resolve` answers nullptr both for a row whose sub-table is null and for no
    // row, so a cell tells them apart by this count.
    [[nodiscard]] static std::size_t nested_cache_size(OffsetTable const& root) noexcept {
        return root.nested_cache_.size();
    }
};
// 389: `reserve_bound_access_for_testing` was DELETED here along with
// `OffsetTable::group_slices_reserve_bound()` itself. There is no reservation
// estimate left to read — each group allocates exactly its own slice count.
//
// Deleting this hook is PART of the instrument for the change, the same trick
// #384 used with the constructor defaults: every test that read the estimator
// becomes a COMPILE ERROR rather than something a grep has to find. It named
// three — W-10 probe 3, the hostile-input clamp cell, and an anti-vacuity guard
// on the bad_alloc degrade.
//
// ⚠️ AND IT WAS NOT THE WHOLE POPULATION, which is the more useful half.
// `WireOffsetTable.TwoTopLevelGroupsSpanStableAcrossReads` also depended on the
// estimator — its entire rationale and its named mutation were the reserve —
// but it never READ the hook, only the shared-vector SHAPE. A compile error
// cannot find a dependency on a shape. It was found by grep, and an earlier
// version of this comment claimed the compiler "named exactly three" while a
// fourth stood a directory away.
//
// The rule that generalises: removing a symbol enumerates the sites that NAME
// it, never the sites that depend on the STRUCTURE it was part of. Use both,
// and do not let the compiler's precision imply completeness. See B&L B-389-1.

}  // namespace fixpp::wire
