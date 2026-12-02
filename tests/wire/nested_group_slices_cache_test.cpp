// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/wire/nested_group_slices_cache_test.cpp — 062 coverage witnesses
// (/speckit-verify follow-up) for OffsetTable::nested_group_slices()'s
// branches not hit by
// group_slice_trailing_soh_test.cpp (T008) or fuzz_wire_nested_slice.cpp:
//
//  - NullSliceDataReturnsEmptySpan: the `slice_data == nullptr` guard
//    (nested_group_slices' own early return).
//  - DifferentSliceContinuesThenSameSliceReusesSubTable: the flat cache
//    loop's `row.slice_data != slice_data` -> continue, and the
//    same-slice/different-no_tag sub-table REUSE branch (`!found_slice`) — one
//    outer occurrence containing TWO DISTINCT nested groups (single-entry
//    each, per the 062/063 scoping note — a multi-entry nested group is
//    blocked by a separate defect and out of scope here).
//  - BuildNestedSubviewAllocFailureDegradesToEmpty /
//    CacheRowPushFailure_FailsTheReadOnBuild_ServesUncachedOnReuse: the two
//    defensive bad_alloc degrade paths (build_nested_subview's own catch, and
//    nested_group_slices' cache-row push_back catches), driven via a call-counted
//    `failing_pmr_resource` (Nth-allocate-call injection) rather than a
//    tight arena — nested_group_slices()'s `resource()` is fixed to the
//    ROOT table's own arena, so a byte-budget arena cannot isolate a single
//    allocation site without also perturbing the root table's own build.
//
// Uses the same PUBLIC-API-only construction style as
// group_slice_trailing_soh_test.cpp (T008), driving OffsetTable directly
// (dict-aware ctor) rather than through Parser/MessageView.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <fixpp/core/error.hpp>
#include <fixpp/wire/offset_table.hpp>
#include <fixpp/wire/parser.hpp>  // fixpp::wire::get
#include <memory_resource>
#include <new>
#include <string>
#include <string_view>
#include <vector>

#include "support/dict_hooks_test_access.hpp"  // fixpp#426: half-threaded dict_hooks bundles
#include "support/failing_pmr_resource.hpp"
#include "support/frame_view_factory.hpp"
#include "support/mock_dict_table.hpp"
#include "support/wire_test_hooks.hpp"  // offset_table_test_access (100)

namespace {

using fixpp::wire::OffsetTable;

std::vector<std::byte> make_raw_frame(std::string const& body) {
    std::string nine = "9=" + std::to_string(body.size()) + "\x01";
    std::string full = "8=FIX.4.4\x01" + nine + body + "10=000\x01";
    std::vector<std::byte> out(full.size());
    std::memcpy(out.data(), full.data(), full.size());
    return out;
}

// Trivial group-member predicate for the null-slice test, which needs no
// real dictionary membership semantics (nested_group_slices returns before
// touching the dict at all on the null-slice path).
bool always_group_member(void const*, fixpp::wire::group_context const&, std::uint16_t,
                         std::uint16_t) noexcept {
    return true;
}
// 100: the registration stub that agrees with `always_group_member`.
fixpp::wire::dict_hooks::group_resolution always_registered(void const*,
                                                            fixpp::wire::group_context const&,
                                                            std::uint16_t) noexcept {
    // Names no definition: the walk asks the member stub.
    return {.registered = true, .definition_known = false, .delimiter = 0, .members = {}};
}

// 063 T008: the new context arg — carried but unused in Phase 2.
fixpp::wire::group_context const kTestCtx{.msg_type = "D"};

}  // namespace

// ─────────────────────────────────────────────────────────────────
// 1) Null-slice guard (`slice_data == nullptr` early return)
// ─────────────────────────────────────────────────────────────────

TEST(NestedGroupSlicesCache, NullSliceDataReturnsEmptySpan) {
    auto buf = make_raw_frame(
        "35=D\x01"
        "34=1\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable root{*fv, &arena};  // dict-free ctor: the null guard never
                                    // reaches dict-aware code.
    int dict_token = 0;
    auto slices = root.nested_group_slices(
                          nullptr, 0, /*nested_no_tag=*/802,
                          fixpp::wire::dict_hooks_test_access::make(
                              &dict_token, /*classify=*/nullptr, &always_group_member,
                              /*group_delim=*/nullptr, /*length_pair=*/nullptr, &always_registered),
                          fv->token(), kTestCtx)
                      .slices;
    EXPECT_TRUE(slices.empty());
}

// ─────────────────────────────────────────────────────────────────
// 2) + 3) Flat-cache-loop `continue` (different slice) and sub-table REUSE
// (same slice, different no_tag) — the cache loop's `continue` and `!found_slice` branches.
// ─────────────────────────────────────────────────────────────────

TEST(NestedGroupSlicesCache, DifferentSliceContinuesThenSameSliceReusesSubTable) {
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 802)
        .add_valid("D", 523)
        .add_valid("D", 900)
        .add_valid("D", 901)
        .set_group_first(453, 448)
        .add_group_member(453, 802)
        .add_group_member(453, 523)
        .add_group_member(453, 900)
        .add_group_member(453, 901)
        .set_group_first(802, 523)
        .set_group_first(900, 901);
    fixpp::dict::table_view const dict = std::move(dictb).build();

    // Outer group 453 (delimiter 448), TWO occurrences: the first contains
    // TWO distinct single-entry nested groups (802/523 and 900/901); the
    // second contains only 802/523. Neither nested group repeats an entry
    // within an occurrence (single-entry-per-occurrence, per the 062/063
    // scoping note — a multi-entry nested group is a separate, deferred
    // defect).
    auto buf = make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=2\x01"
        "448=PA\x01"
        "802=1\x01"
        "523=Q\x01"
        "900=1\x01"
        "901=R\x01"
        "448=PB\x01"
        "802=1\x01"
        "523=S\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable root{*fv, &arena, fixpp::wire::dict_hooks::for_table_view(dict)};

    auto outer = root.group_slices(453);
    ASSERT_EQ(outer.size(), 2U);
    auto const sliceA = outer[0];
    auto const sliceB = outer[1];
    ASSERT_NE(sliceA.data, sliceB.data);

    // (sliceA, 802): first request — builds + caches a sub-table over
    // sliceA. Cache is empty, so the loop body never executes at all yet.
    auto a802 = root.nested_group_slices(sliceA.data, sliceA.len, /*nested_no_tag=*/802,
                                         fixpp::wire::dict_hooks::for_table_view(dict), fv->token(),
                                         kTestCtx)
                    .slices;
    ASSERT_EQ(a802.size(), 1U);
    auto a523 = fixpp::wire::get({a802[0].data, a802[0].len}, /*tag=*/523, fv->token());
    ASSERT_TRUE(a523.has_value());
    EXPECT_EQ(a523->as_string(), "Q");

    // (sliceB, 802): the ONE existing cache row is keyed on sliceA, a
    // DIFFERENT slice_data pointer than sliceB — the loop's
    // `row.slice_data != slice_data` guard fires `continue`
    // (the cache loop's `continue`) before falling through to build a fresh
    // sub-table for sliceB.
    auto b802 = root.nested_group_slices(sliceB.data, sliceB.len, /*nested_no_tag=*/802,
                                         fixpp::wire::dict_hooks::for_table_view(dict), fv->token(),
                                         kTestCtx)
                    .slices;
    ASSERT_EQ(b802.size(), 1U);
    auto b523 = fixpp::wire::get({b802[0].data, b802[0].len}, /*tag=*/523, fv->token());
    ASSERT_TRUE(b523.has_value());
    EXPECT_EQ(b523->as_string(), "S");

    // (sliceA, 900): SAME slice_data as the first row, a DIFFERENT
    // nested_no_tag. The loop encounters the sliceA row first (same slice,
    // no_tag mismatch) and takes the "remember this slice's sub-table"
    // branch (`!found_slice`), then the sliceB row (different
    // slice -> continue) — reusing sliceA's already-built sub-table
    // WITHOUT rebuilding, and resolving 900/901 correctly from it (the one
    // sub-OffsetTable over sliceA indexes every nested group in that
    // slice).
    auto a900 = root.nested_group_slices(sliceA.data, sliceA.len, /*nested_no_tag=*/900,
                                         fixpp::wire::dict_hooks::for_table_view(dict), fv->token(),
                                         kTestCtx)
                    .slices;
    ASSERT_EQ(a900.size(), 1U);
    auto a901 = fixpp::wire::get({a900[0].data, a900[0].len}, /*tag=*/901, fv->token());
    ASSERT_TRUE(a901.has_value());
    EXPECT_EQ(a901->as_string(), "R");
}

// ─────────────────────────────────────────────────────────────────
// 4) + 5) Defensive bad_alloc degrade paths — build_nested_subview's own
// object allocation (its own bad_alloc catch) and the cache-row push_back (its own catch).
//
// nested_group_slices()'s allocator is fixed to `resource()` (the ROOT
// table's own arena), so these are driven via a call-counted
// `failing_pmr_resource` (Nth-allocate-call injection, 1-indexed) rather
// than a byte-budget arena: a byte budget can't isolate a single downstream
// allocation site without also risking perturbing the root table's own
// (unrelated) build.
// ─────────────────────────────────────────────────────────────────

namespace {

// Shared single-nested-group fixture for the OOM tests below.
fixpp::dict::table_view make_oom_dict() {
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 802)
        .add_valid("D", 523)
        .set_group_first(453, 448)
        .add_group_member(453, 802)
        .add_group_member(453, 523)
        .set_group_first(802, 523);
    return std::move(dictb).build();
}

std::vector<std::byte> make_oom_frame() {
    return make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=1\x01"
        "448=PA\x01"
        "802=1\x01"
        "523=Q\x01");
}

}  // namespace

TEST(NestedGroupSlicesCache, BuildNestedSubviewAllocFailureDegradesToEmpty) {
    auto dict = make_oom_dict();
    auto buf = make_oom_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    // Baseline: the exact number of PMR allocate() calls needed to build the
    // root OffsetTable and obtain the outer occurrence slice, with no
    // injected failure (fail_on_call_n == 0 means "never fail").
    std::size_t baseline_calls = 0;
    {
        // Back the injector with a monotonic arena (bulk-frees on destruction,
        // mirroring the production per-message arena) — NOT new_delete: a
        // successfully-built nested sub-OffsetTable is placement-new'd and held
        // as a raw pointer in nested_cache_ (never destructed by design), so a
        // matched-free upstream would leak it under ASan; the arena reclaims it.
        std::pmr::monotonic_buffer_resource backing;
        fixpp::test_support::failing_pmr_resource mr{&backing, 0};
        OffsetTable root{*fv, &mr, fixpp::wire::dict_hooks::for_table_view(dict)};
        auto outer = root.group_slices(453);
        ASSERT_EQ(outer.size(), 1U);
        baseline_calls = mr.allocate_calls();
        ASSERT_GT(baseline_calls, 0U);
    }

    // 100 (research D10): a nested read that builds pushes its cache row first,
    // so the row is the nested sequence's FIRST allocate() call (the row vector
    // starts empty) and build_nested_subview's own top-level object allocation
    // (`mr->allocate(sizeof(OffsetTable), ...)`) the SECOND — failing exactly there
    // exercises build_nested_subview's catch and must degrade to an empty span,
    // never crash/UB.
    std::pmr::monotonic_buffer_resource backing;  // bulk-frees (see baseline note above)
    fixpp::test_support::failing_pmr_resource mr{&backing, baseline_calls + 2};
    OffsetTable root{*fv, &mr, fixpp::wire::dict_hooks::for_table_view(dict)};
    auto outer = root.group_slices(453);
    ASSERT_EQ(outer.size(), 1U);
    auto inner = root.nested_group_slices(outer[0].data, outer[0].len, /*nested_no_tag=*/802,
                                          fixpp::wire::dict_hooks::for_table_view(dict),
                                          fv->token(), kTestCtx)
                     .slices;
    // The read makes exactly the row push and the refused shell request, so a refusal that
    // lands on the row push (one request fewer) or inside the sub-build (more) fails here.
    EXPECT_EQ(mr.allocate_calls(), baseline_calls + 2)
        << "the nested read's requests: the cache row's push, then the refused sub-table shell";
    EXPECT_TRUE(inner.empty())
        << "build_nested_subview's object allocation failing must "
           "degrade to an empty span (build_nested_subview's bad_alloc catch)";
    // The refused request is the shell: the pushed row then holds no sub-table. A refusal
    // inside the sub-build would leave a built table whose own build failed in that row.
    EXPECT_EQ(fixpp::wire::offset_table_test_access::resolve(
                  root, outer[0].data, fixpp::wire::dict_hooks::for_table_view(dict), 802),
              nullptr)
        << "the injected failure did not hit build_nested_subview's shell allocation";
}

// 100 (FR-007, research D10): the nested cache row's push. Before 100 a failed
// push after the build served the built table uncached, so the repeat rebuilt
// over an arena the first build had consumed. Now a read that builds pushes its
// row first: a failed push fails the read (802 is present in the instance and
// registered) and builds nothing. A read that reuses an earlier row's sub-table
// for the same slice and bundle still serves its answer uncached when its own row
// does not fit, and the repeat finds the same earlier row and table.
// The injection refuses one request and serves the next, which is not a
// monotonic arena's exhaustion, so each repeat here completes (FR-007's
// condition).
TEST(NestedGroupSlicesCache, CacheRowPushFailure_FailsTheReadOnBuild_ServesUncachedOnReuse) {
    auto dict = make_oom_dict();
    auto buf = make_oom_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);

    // Baselines: the allocate() calls for the root table and its outer read, and
    // those of a nested 802 read on top, with no injected failure.
    std::size_t baseline_calls = 0;
    std::size_t after_802_calls = 0;
    {
        std::pmr::monotonic_buffer_resource backing;  // bulk-frees (see note above)
        fixpp::test_support::failing_pmr_resource mr{&backing, 0};
        OffsetTable root{*fv, &mr, hooks};
        auto outer = root.group_slices(453);
        ASSERT_EQ(outer.size(), 1U);
        baseline_calls = mr.allocate_calls();
        auto const r = root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks,
                                                fv->token(), kTestCtx);
        ASSERT_EQ(r.slices.size(), 1U);
        after_802_calls = mr.allocate_calls();
        ASSERT_GT(after_802_calls, baseline_calls + 1U) << "setup: a row and a sub-table";
    }

    // Build path: the first nested allocation is the row; refusing it fails the
    // read before any sub-table is requested.
    {
        std::pmr::monotonic_buffer_resource backing;
        fixpp::test_support::failing_pmr_resource mr{&backing, baseline_calls + 1};
        OffsetTable root{*fv, &mr, hooks};
        auto outer = root.group_slices(453);
        ASSERT_EQ(outer.size(), 1U);
        auto const first = root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks,
                                                    fv->token(), kTestCtx);
        EXPECT_EQ(first.status, fixpp::wire::group_read_status::alloc_failed)
            << "FR-007: a nested read whose cache row does not fit fails";
        EXPECT_TRUE(first.slices.empty());
        EXPECT_FALSE(first.is_group);
        EXPECT_EQ(mr.allocate_calls(), baseline_calls + 1U)
            << "the failed read requested nothing after its row: no sub-table was built";
        auto const repeat = root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks,
                                                     fv->token(), kTestCtx);
        ASSERT_EQ(repeat.status, fixpp::wire::group_read_status::ok);
        ASSERT_EQ(repeat.slices.size(), 1U);
        auto delim =
            fixpp::wire::get({repeat.slices[0].data, repeat.slices[0].len}, 523, fv->token());
        ASSERT_TRUE(delim.has_value());
        EXPECT_EQ(delim->as_string(), "Q");
    }

    // Reuse path: a second no_tag over the same slice and bundle reuses the 802
    // read's sub-table; its own row is the next allocation, and refusing it serves
    // the answer uncached (448 is a member, not a group).
    {
        std::pmr::monotonic_buffer_resource backing;
        fixpp::test_support::failing_pmr_resource mr{&backing, after_802_calls + 1};
        OffsetTable root{*fv, &mr, hooks};
        auto outer = root.group_slices(453);
        ASSERT_EQ(outer.size(), 1U);
        auto const r802 = root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks,
                                                   fv->token(), kTestCtx);
        ASSERT_EQ(r802.slices.size(), 1U);
        ASSERT_EQ(mr.allocate_calls(), after_802_calls);
        auto const first = root.nested_group_slices(outer[0].data, outer[0].len, 448, hooks,
                                                    fv->token(), kTestCtx);
        EXPECT_EQ(first.status, fixpp::wire::group_read_status::ok)
            << "a reused sub-table's answer is served when the call's own row does not fit";
        EXPECT_FALSE(first.is_group);
        auto const calls_after_first = mr.allocate_calls();
        auto const repeat = root.nested_group_slices(outer[0].data, outer[0].len, 448, hooks,
                                                     fv->token(), kTestCtx);
        EXPECT_EQ(repeat.status, fixpp::wire::group_read_status::ok);
        EXPECT_FALSE(repeat.is_group);
        EXPECT_GT(mr.allocate_calls(), calls_after_first)
            << "the repeat pushed the row the first read could not cache";
    }
}

// ─────────────────────────────────────────────────────────────────
// W2 D-668-1 (fixpp#668; .specify/665-736-group-context.md §7.3, §7.4): which cached row a
// nested read may be served from. A null row serves its exact (slice, bundle, no_tag) key in
// every context and is the reuse candidate when it is the first row for its slice and bundle; a
// row whose sub-table's build failed serves every no_tag and context on its slice and bundle; a
// healthy row serves only a call whose context equals its sub-table's stored context.
// ─────────────────────────────────────────────────────────────────

namespace {

// Forwards to `upstream` and, once armed, records every request; with `refuse_one_shell` set it
// refuses the first armed request the size and alignment of an OffsetTable (a sub-table shell).
class shell_watch_resource final : public std::pmr::memory_resource {
public:
    struct request {
        std::size_t bytes;
        std::size_t align;
    };

    shell_watch_resource(std::pmr::memory_resource* upstream, bool refuse_one_shell) noexcept
        : upstream_{upstream}, refuse_one_shell_{refuse_one_shell} {}

    // Starts the window `requests()` and `shells()` report on; a refusal happens only inside it.
    void arm() {
        armed_ = true;
        requests_.clear();
    }
    [[nodiscard]] std::vector<request> const& requests() const noexcept { return requests_; }
    [[nodiscard]] std::size_t shells() const noexcept {
        std::size_t n = 0;
        for (auto const& r : requests_) {
            n += static_cast<std::size_t>(is_shell(r.bytes, r.align));
        }
        return n;
    }
    [[nodiscard]] bool refused() const noexcept { return refused_; }

private:
    static bool is_shell(std::size_t bytes, std::size_t align) noexcept {
        return bytes == sizeof(OffsetTable) && align == alignof(OffsetTable);
    }
    void* do_allocate(std::size_t bytes, std::size_t align) override {
        if (armed_) {
            requests_.push_back({bytes, align});
            if (refuse_one_shell_ && !refused_ && is_shell(bytes, align)) {
                refused_ = true;
                throw std::bad_alloc{};
            }
        }
        return upstream_->allocate(bytes, align);
    }
    void do_deallocate(void* p, std::size_t bytes, std::size_t align) override {
        upstream_->deallocate(p, bytes, align);
    }
    [[nodiscard]] bool do_is_equal(std::pmr::memory_resource const& other) const noexcept override {
        return this == &other;
    }

    std::pmr::memory_resource* upstream_;
    bool refuse_one_shell_;
    bool armed_ = false;
    bool refused_ = false;
    std::vector<request> requests_;
};

constexpr std::array<std::uint16_t, 1> kPath453{453};

// NoPartyIDs(453) is registered in every context. Its instance carries two nested count tags,
// NoPartySubIDs(802) {523} and 900 {901}, registered only under (msg_type "D", [453]).
fixpp::dict::table_view make_ctx_dict() {
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 802)
        .add_valid("D", 523)
        .add_valid("D", 900)
        .add_valid("D", 901)
        .set_group_first(453, 448)
        .add_group_member(453, 802)
        .add_group_member(453, 523)
        .add_group_member(453, 900)
        .add_group_member(453, 901)
        .set_group_first_ctx("D", kPath453, 802, 523)
        .set_group_first_ctx("D", kPath453, 900, 901);
    return std::move(dictb).build();
}

std::vector<std::byte> make_ctx_frame() {
    return make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=1\x01"
        "448=PA\x01"
        "802=1\x01"
        "523=Q\x01"
        "900=1\x01"
        "901=R\x01");
}

fixpp::wire::group_context const kCtxM1 = fixpp::wire::group_context{.msg_type = "D"}.pushed(453);
fixpp::wire::group_context const kCtxM2 = fixpp::wire::group_context{.msg_type = "E"}.pushed(453);

// The dictionary's own answer for (ctx, no_tag) on a root that has read nothing nested.
struct fresh_answer {
    fixpp::wire::group_read_status status = fixpp::wire::group_read_status::ok;
    bool is_group = false;
};
fresh_answer fresh_nested_read(fixpp::dict::table_view const& dict,
                               std::vector<std::byte> const& buf, std::uint16_t no_tag,
                               fixpp::wire::group_context const& ctx) {
    auto fv = fixpp::wire::test::make_frame_view(buf);
    if (!fv) {
        ADD_FAILURE() << "setup: frame";
        return {};
    }
    std::pmr::monotonic_buffer_resource arena;
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);
    OffsetTable root{*fv, &arena, hooks};
    auto outer = root.group_slices(453);
    if (outer.size() != 1U) {
        ADD_FAILURE() << "setup: one NoPartyIDs instance";
        return {};
    }
    auto const r =
        root.nested_group_slices(outer[0].data, outer[0].len, no_tag, hooks, fv->token(), ctx);
    fresh_answer out;
    out.status = r.status;
    out.is_group = r.is_group;
    return out;
}

}  // namespace

// §7.4 item 1: the exact-hit branch. The M1 read caches a sub-table seeded
// with M1; the same key read in M2, where 802 is not registered, answers "not a group".
TEST(NestedGroupSlicesCache, W2D668_ExactHitInAnotherContext_AnswersThatContext) {
    auto const dict = make_ctx_dict();
    auto const buf = make_ctx_frame();
    {
        auto const m2_alone = fresh_nested_read(dict, buf, 802, kCtxM2);
        ASSERT_EQ(m2_alone.status, fixpp::wire::group_read_status::ok);
        ASSERT_FALSE(m2_alone.is_group) << "setup: the dictionary does not register 802 in M2";
    }
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    std::pmr::monotonic_buffer_resource arena;
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);
    OffsetTable root{*fv, &arena, hooks};
    auto outer = root.group_slices(453);
    ASSERT_EQ(outer.size(), 1U);

    auto const m1 =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), kCtxM1);
    ASSERT_EQ(m1.status, fixpp::wire::group_read_status::ok);
    ASSERT_TRUE(m1.is_group) << "setup: 802 is a group in M1";
    ASSERT_EQ(m1.slices.size(), 1U);
    auto const delim = fixpp::wire::get({m1.slices[0].data, m1.slices[0].len}, 523, fv->token());
    ASSERT_TRUE(delim.has_value());
    EXPECT_EQ(delim->as_string(), "Q");

    auto const m2 =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), kCtxM2);
    EXPECT_EQ(m2.status, fixpp::wire::group_read_status::ok);
    EXPECT_FALSE(m2.is_group) << "D-668-1: the M2 read is answered in M2, not from M1's sub-table";
    EXPECT_TRUE(m2.slices.empty());
}

// §7.4 item 1's other two axes: a context that differs from the cached sub-table's only in its
// parent path (equal `msg_type` and depth), and one that differs only in its depth (its path
// starts with the cached one), each read after the M1 read of the same key.
TEST(NestedGroupSlicesCache, W2D668_ExactHitAtAnotherParentPath_AnswersThatPath) {
    auto const dict = make_ctx_dict();
    auto const buf = make_ctx_frame();
    struct arm {
        char const* what;
        fixpp::wire::group_context ctx;
    };
    for (auto const& [what, ctx] :
         {arm{.what = "another path, equal depth",
              .ctx = fixpp::wire::group_context{.msg_type = "D"}.pushed(454)},
          arm{.what = "a deeper path with the same first element", .ctx = kCtxM1.pushed(454)}}) {
        SCOPED_TRACE(what);
        {
            auto const alone = fresh_nested_read(dict, buf, 802, ctx);
            ASSERT_EQ(alone.status, fixpp::wire::group_read_status::ok);
            ASSERT_FALSE(alone.is_group) << "setup: the dictionary does not register 802 there";
        }
        auto fv = fixpp::wire::test::make_frame_view(buf);
        ASSERT_TRUE(fv.has_value());
        std::pmr::monotonic_buffer_resource arena;
        auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);
        OffsetTable root{*fv, &arena, hooks};
        auto outer = root.group_slices(453);
        ASSERT_EQ(outer.size(), 1U);

        auto const m1 =
            root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), kCtxM1);
        ASSERT_TRUE(m1.is_group) << "setup: 802 is a group in M1";

        auto const other =
            root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), ctx);
        EXPECT_EQ(other.status, fixpp::wire::group_read_status::ok);
        EXPECT_FALSE(other.is_group) << "D-668-1: answered in its own context, not M1's sub-table";
        EXPECT_TRUE(other.slices.empty());
    }
}

// R-W2-41: `same_group_context` compares `msg_type` by content, so a context whose `msg_type` is
// equal text in other storage is served from the cached sub-table on both branches. The answer
// alone cannot show it (a rebuild under an equal context splits the same way), so the sub-table's
// identity and the shell requests are what is checked.
TEST(NestedGroupSlicesCache, W2D668_EqualMsgTypeInOtherStorage_ServedFromTheCachedSubTable) {
    std::string const first_text{"D"};
    std::string const second_text{"D"};
    ASSERT_NE(static_cast<void const*>(first_text.data()),
              static_cast<void const*>(second_text.data()))
        << "premise: two addresses";
    auto const first = fixpp::wire::group_context{.msg_type = first_text}.pushed(453);
    auto const second = fixpp::wire::group_context{.msg_type = second_text}.pushed(453);
    auto const dict = make_ctx_dict();
    auto const buf = make_ctx_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    std::pmr::monotonic_buffer_resource backing;
    shell_watch_resource mr{&backing, /*refuse_one_shell=*/false};
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);
    OffsetTable root{*fv, &mr, hooks};
    auto outer = root.group_slices(453);
    ASSERT_EQ(outer.size(), 1U);

    auto const built =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), first);
    ASSERT_TRUE(built.is_group) << "setup: 802 is a group in M1";
    auto const* sub =
        fixpp::wire::offset_table_test_access::resolve(root, outer[0].data, hooks, 802);
    ASSERT_NE(sub, nullptr);
    mr.arm();

    auto const exact =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), second);
    EXPECT_TRUE(exact.is_group);
    EXPECT_EQ(exact.slices.data(), built.slices.data())
        << "exact hit: the cached sub-table's answer";
    EXPECT_EQ(mr.shells(), 0U) << "exact hit: no second sub-table";
    EXPECT_EQ(fixpp::wire::offset_table_test_access::nested_cache_size(root), 1U)
        << "exact hit: no second row";

    auto const reuse =
        root.nested_group_slices(outer[0].data, outer[0].len, 900, hooks, fv->token(), second);
    EXPECT_TRUE(reuse.is_group);
    EXPECT_EQ(mr.shells(), 0U) << "reuse branch: no second sub-table";
    EXPECT_EQ(fixpp::wire::offset_table_test_access::resolve(root, outer[0].data, hooks, 900), sub)
        << "reuse branch: the row holds the cached sub-table";
}

// R-W2-41: the byte compare is skipped only when the address AND the length are equal. Two
// `msg_type` views that start at one address and differ in length name two contexts; 802 is
// registered in the shorter one's only.
TEST(NestedGroupSlicesCache, W2D668_MsgTypeAtOneAddressWithAnotherLength_AnswersThatContext) {
    std::string const text{"D8"};
    std::string_view const whole{text};
    auto const first = fixpp::wire::group_context{.msg_type = whole.substr(0, 1)}.pushed(453);
    auto const second = fixpp::wire::group_context{.msg_type = whole}.pushed(453);
    auto const dict = make_ctx_dict();
    auto const buf = make_ctx_frame();
    {
        auto const alone = fresh_nested_read(dict, buf, 802, second);
        ASSERT_EQ(alone.status, fixpp::wire::group_read_status::ok);
        ASSERT_FALSE(alone.is_group) << "setup: the dictionary does not register 802 there";
    }
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    std::pmr::monotonic_buffer_resource arena;
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);
    OffsetTable root{*fv, &arena, hooks};
    auto outer = root.group_slices(453);
    ASSERT_EQ(outer.size(), 1U);

    auto const built =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), first);
    ASSERT_TRUE(built.is_group) << "setup: 802 is a group under the shorter text";

    auto const other =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), second);
    EXPECT_EQ(other.status, fixpp::wire::group_read_status::ok);
    EXPECT_FALSE(other.is_group) << "D-668-1: answered in its own context, not the shorter text's";
    EXPECT_TRUE(other.slices.empty());
}

// §7.4 item 2: the reuse branch. The M1 read of 802 caches a sub-table seeded
// with M1; a read of 900 on the same slice in M2, where 900 is not registered, answers "not a
// group".
TEST(NestedGroupSlicesCache, W2D668_ReuseInAnotherContext_AnswersThatContext) {
    auto const dict = make_ctx_dict();
    auto const buf = make_ctx_frame();
    {
        auto const m2_alone = fresh_nested_read(dict, buf, 900, kCtxM2);
        ASSERT_EQ(m2_alone.status, fixpp::wire::group_read_status::ok);
        ASSERT_FALSE(m2_alone.is_group) << "setup: the dictionary does not register 900 in M2";
        auto const m1_alone = fresh_nested_read(dict, buf, 900, kCtxM1);
        ASSERT_TRUE(m1_alone.is_group) << "setup: the dictionary registers 900 in M1";
    }
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    std::pmr::monotonic_buffer_resource arena;
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);
    OffsetTable root{*fv, &arena, hooks};
    auto outer = root.group_slices(453);
    ASSERT_EQ(outer.size(), 1U);

    auto const m1 =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), kCtxM1);
    ASSERT_TRUE(m1.is_group) << "setup: 802 is a group in M1";

    auto const m2 =
        root.nested_group_slices(outer[0].data, outer[0].len, 900, hooks, fv->token(), kCtxM2);
    EXPECT_EQ(m2.status, fixpp::wire::group_read_status::ok);
    EXPECT_FALSE(m2.is_group) << "D-668-1: the M2 read is answered in M2, not from M1's sub-table";
    EXPECT_TRUE(m2.slices.empty());
}

namespace {

// A group (690) whose delimiter is RawData(96) and whose members include RawDataLength(95), as in
// tests/capi/test_100_group_getters.cpp's Row3_NestedSubBuildMalformed_TypeMismatch: the root
// reads the second instance's 96 whole, by the count the first instance's 95 declares; the
// sub-table built over the second instance alone has no 95 before its 96 and splits the value at
// each SOH, so it holds more entries than the root. 700 {701} and 710 {711} are registered in
// every context and occur in the value.
fixpp::dict::table_view make_data_split_dict() {
    fixpp::dict::table_view_builder b;
    b.add_valid("U", 35).add_valid("U", 690);
    b.set_group_first(690, 96).add_group_member(690, 96).add_group_member(690, 95);
    b.add_group_member(690, 700).add_group_member(690, 710);
    b.set_group_first(700, 701).add_group_member(700, 701);
    b.set_group_first(710, 711).add_group_member(710, 711);
    return std::move(b).build();
}

std::vector<std::byte> make_data_split_frame() {
    std::string value = std::string{"a\x01"} +
                        "700=1\x01"
                        "701=x\x01"
                        "710=1\x01"
                        "711=q\x01";
    for (int i = 0; i < 10; ++i) {
        value += "58=f\x01";
    }
    value += "58=g";
    std::string const body =
        std::string{
            "35=U\x01"
            "690=2\x01"
            "96=x\x01"
            "95="} +
        std::to_string(value.size()) +
        "\x01"
        "96=" +
        value +
        "\x01"
        "58=t\x01";
    return make_raw_frame(body);
}

// The root's entry cap: above the root's own entries, below the sub-table's.
constexpr std::size_t kDataSplitRootCap = 10;

}  // namespace

// §7.4 item 3 (pin; Gate B mutant: a context-checked rule for failed rows): a non-null sub-table
// whose build failed on its entry cap serves a second no_tag in a second context (the reuse
// branch) and its own no_tag in that context (the exact-hit branch) with the same failure, and
// no second sub-table is placed: every request after the first read is the row vector growing.
TEST(NestedGroupSlicesCache, W2D668_FailedRowServesEveryNoTagAndContext_NoSecondPlacement) {
    auto const dict = make_data_split_dict();
    auto const buf = make_data_split_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);
    fixpp::wire::group_context const ctx_u =
        fixpp::wire::group_context{.msg_type = "U"}.pushed(690);
    fixpp::wire::group_context const ctx_v =
        fixpp::wire::group_context{.msg_type = "V"}.pushed(690);

    // Twin: under a raised root cap the same sub-build succeeds, so the cap is what fails it.
    {
        std::pmr::monotonic_buffer_resource arena;
        OffsetTable root{*fv, &arena, OffsetTable::Config{.max_offset_entries = 100}, hooks};
        ASSERT_TRUE(root.build_status().has_value());
        auto outer = root.group_slices(690);
        ASSERT_EQ(outer.size(), 2U);
        auto const r =
            root.nested_group_slices(outer[1].data, outer[1].len, 700, hooks, fv->token(), ctx_u);
        auto const* sub =
            fixpp::wire::offset_table_test_access::resolve(root, outer[1].data, hooks, 700);
        ASSERT_NE(sub, nullptr);
        ASSERT_TRUE(sub->build_status().has_value()) << "setup: a raised cap admits the sub-build";
        EXPECT_TRUE(r.is_group);
    }

    std::pmr::monotonic_buffer_resource backing;
    shell_watch_resource mr{&backing, /*refuse_one_shell=*/false};
    OffsetTable root{*fv, &mr, OffsetTable::Config{.max_offset_entries = kDataSplitRootCap}, hooks};
    ASSERT_TRUE(root.build_status().has_value()) << "setup: the root fits its cap";
    auto outer = root.group_slices(690);
    ASSERT_EQ(outer.size(), 2U);

    auto const first =
        root.nested_group_slices(outer[1].data, outer[1].len, 700, hooks, fv->token(), ctx_u);
    auto const* sub =
        fixpp::wire::offset_table_test_access::resolve(root, outer[1].data, hooks, 700);
    ASSERT_NE(sub, nullptr) << "setup: the sub-table shell was placed";
    ASSERT_FALSE(sub->build_status().has_value());
    ASSERT_EQ(sub->build_status().error(), fixpp::core::error::wire_offset_table_full)
        << "setup: the sub-build failed on the root's entry cap";
    EXPECT_EQ(first.status, fixpp::wire::group_read_status::limit_exceeded);

    mr.arm();
    auto const reuse =
        root.nested_group_slices(outer[1].data, outer[1].len, 710, hooks, fv->token(), ctx_v);
    auto const exact =
        root.nested_group_slices(outer[1].data, outer[1].len, 700, hooks, fv->token(), ctx_v);
    EXPECT_EQ(reuse.status, fixpp::wire::group_read_status::limit_exceeded)
        << "reuse branch, second no_tag and context: the same failure";
    EXPECT_EQ(exact.status, fixpp::wire::group_read_status::limit_exceeded)
        << "exact-hit branch, second context: the same failure";
    EXPECT_EQ(fixpp::wire::offset_table_test_access::resolve(root, outer[1].data, hooks, 710), sub)
        << "the second no_tag is served by the failed sub-table";
    EXPECT_EQ(mr.shells(), 0U) << "no second sub-table shell was requested";
    for (auto const& r : mr.requests()) {
        EXPECT_EQ(r.bytes % fixpp::wire::offset_table_test_access::nested_cache_row_size, 0U)
            << "a request other than the row vector's growth: " << r.bytes << " bytes";
    }
}

// §7.4 item 4 (control): the same context twice builds once, on both branches.
TEST(NestedGroupSlicesCache, W2D668_SameContext_BuildsOnce) {
    auto const dict = make_ctx_dict();
    auto const buf = make_ctx_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    std::pmr::monotonic_buffer_resource backing;
    shell_watch_resource mr{&backing, /*refuse_one_shell=*/false};
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);
    OffsetTable root{*fv, &mr, hooks};
    auto outer = root.group_slices(453);
    ASSERT_EQ(outer.size(), 1U);
    mr.arm();

    auto const a =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), kCtxM1);
    auto const b =
        root.nested_group_slices(outer[0].data, outer[0].len, 900, hooks, fv->token(), kCtxM1);
    auto const again =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), kCtxM1);
    EXPECT_TRUE(a.is_group);
    EXPECT_TRUE(b.is_group);
    EXPECT_TRUE(again.is_group);
    EXPECT_EQ(mr.shells(), 1U) << "one sub-table for one context";
    auto const* t802 =
        fixpp::wire::offset_table_test_access::resolve(root, outer[0].data, hooks, 802);
    ASSERT_NE(t802, nullptr);
    EXPECT_EQ(fixpp::wire::offset_table_test_access::resolve(root, outer[0].data, hooks, 900),
              t802);
    EXPECT_EQ(fixpp::wire::offset_table_test_access::nested_cache_size(root), 2U)
        << "the repeat of 802 is an exact hit and pushes no row";
}

// §7.4 item 4 (control): a null row serves its exact key, in its own context and another, and is
// not reused for another no_tag, which builds.
TEST(NestedGroupSlicesCache, W2D668_NullRow_ServesItsExactKeyNotAnotherNoTag) {
    auto const dict = make_ctx_dict();
    auto const buf = make_ctx_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    std::pmr::monotonic_buffer_resource backing;
    shell_watch_resource mr{&backing, /*refuse_one_shell=*/true};
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);
    OffsetTable root{*fv, &mr, hooks};
    auto outer = root.group_slices(453);
    ASSERT_EQ(outer.size(), 1U);
    mr.arm();

    auto const a =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), kCtxM1);
    ASSERT_TRUE(mr.refused()) << "setup: the first shell was refused";
    ASSERT_EQ(fixpp::wire::offset_table_test_access::nested_cache_size(root), 1U);
    ASSERT_EQ(fixpp::wire::offset_table_test_access::resolve(root, outer[0].data, hooks, 802),
              nullptr)
        << "setup: the one row holds no sub-table";
    EXPECT_EQ(a.status, fixpp::wire::group_read_status::alloc_failed);

    auto const again =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), kCtxM1);
    auto const other_ctx =
        root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), kCtxM2);
    EXPECT_EQ(again.status, fixpp::wire::group_read_status::alloc_failed);
    EXPECT_FALSE(other_ctx.is_group);
    EXPECT_EQ(mr.shells(), 1U) << "the exact key is served by the null row: no second shell";
    EXPECT_EQ(fixpp::wire::offset_table_test_access::nested_cache_size(root), 1U);

    auto const b =
        root.nested_group_slices(outer[0].data, outer[0].len, 900, hooks, fv->token(), kCtxM1);
    EXPECT_TRUE(b.is_group) << "another no_tag builds its own sub-table";
    EXPECT_EQ(mr.shells(), 2U);
    EXPECT_NE(fixpp::wire::offset_table_test_access::resolve(root, outer[0].data, hooks, 900),
              nullptr);
}

// §7.4 item 4b (pin; Gate B mutant: skip null rows when choosing the reuse candidate): a null row
// first for its slice is the reuse candidate, so a later no_tag in the same context builds again
// rather than reuse a healthy row pushed after the null one.
TEST(NestedGroupSlicesCache, W2D668_NullRowFirst_LaterNoTagBuildsAgain) {
    auto const dict = make_ctx_dict();
    auto const buf = make_ctx_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    std::pmr::monotonic_buffer_resource backing;
    shell_watch_resource mr{&backing, /*refuse_one_shell=*/true};
    auto const hooks = fixpp::wire::dict_hooks::for_table_view(dict);
    OffsetTable root{*fv, &mr, hooks};
    auto outer = root.group_slices(453);
    ASSERT_EQ(outer.size(), 1U);
    mr.arm();

    (void)root.nested_group_slices(outer[0].data, outer[0].len, 802, hooks, fv->token(), kCtxM1);
    ASSERT_EQ(fixpp::wire::offset_table_test_access::nested_cache_size(root), 1U);
    ASSERT_EQ(fixpp::wire::offset_table_test_access::resolve(root, outer[0].data, hooks, 802),
              nullptr)
        << "call A leaves a null row";

    auto const b =
        root.nested_group_slices(outer[0].data, outer[0].len, 900, hooks, fv->token(), kCtxM1);
    ASSERT_TRUE(b.is_group) << "call B builds a healthy sub-table";
    auto const* tb =
        fixpp::wire::offset_table_test_access::resolve(root, outer[0].data, hooks, 900);
    ASSERT_NE(tb, nullptr);
    auto const shells_after_b = mr.shells();

    auto const c =
        root.nested_group_slices(outer[0].data, outer[0].len, 448, hooks, fv->token(), kCtxM1);
    EXPECT_EQ(c.status, fixpp::wire::group_read_status::ok);
    EXPECT_FALSE(c.is_group);
    EXPECT_EQ(mr.shells(), shells_after_b + 1U) << "call C placed one more sub-table";
    auto const* tc =
        fixpp::wire::offset_table_test_access::resolve(root, outer[0].data, hooks, 448);
    EXPECT_NE(tc, nullptr);
    EXPECT_NE(tc, tb) << "call C is not served from call B's sub-table";
}
