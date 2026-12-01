// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/dictionary/reify_empty_view_group_concurrency_test.cpp
//
// W2 D-736-1 (`.specify/665-736-group-context.md` §1.4, §1.5; fixpp#736): every null reify handle
// returns one shared, function-local empty MessageView from owning_message_handle::view(), on every
// thread. No `const` call may write that view's offset table: `set_group_context`, the no-slices
// row `group_slices_status` caches, and the row and sub-table `nested_group_slices` caches are each
// skipped on a table with no entries.
//
// The T cells give each of two threads its own null handle and call one writer route in a loop on
// the shared view. Pass: TSan reports nothing (on a lane without TSan they pass either way). The S
// cells are single-threaded and observe the write through the OTHER null handle, so they fail on
// every lane when a writer is restored.
//
// One cell per process: the shared view is process-wide, and a write made by an earlier cell (or by
// the main thread before the threads start) would happen-before the threads and hide the race. Each
// cell is its own ctest entry (tests/dictionary/CMakeLists.txt), required to run exactly one test.
// Every cell has an entry: compare `grep -c '^TEST' <this file>` with `ctest -N -L 736`.
//
// Standalone (`[const §VII.8]`): genuine concurrency, a TSan target.

#include <gtest/gtest.h>

#include <atomic>
#include <barrier>
#include <cstddef>
#include <cstdint>
#include <fixpp/dict/reify.hpp>
#include <fixpp/dict/version_profile.hpp>
#include <fixpp/v44/Messages.hpp>
#include <fixpp/wire/dict_hooks.hpp>
#include <fixpp/wire/group_view.hpp>
#include <fixpp/wire/message_view_contract.hpp>
#include <fixpp/wire/offset_table.hpp>
#include <fixpp/wire/parser.hpp>
#include <functional>
#include <memory_resource>
#include <optional>
#include <span>
#include <thread>
#include <utility>
#include <vector>

#include "support/frame_view_factory.hpp"
#include "support/reify_test_frame.hpp"
#include "support/wire_test_hooks.hpp"

namespace {

using fixpp::dict::application_version;
using fixpp::dict::owning_message_handle;
using fixpp::dict::session_version;
using fixpp::dict::version_profile;
using fixpp::wire::access_mode;
using fixpp::wire::dict_hooks;
using fixpp::wire::group_context;
using fixpp::wire::group_read_status;
using fixpp::wire::offset_table_test_access;

constexpr version_profile kProfileV44{.session = session_version::v44,
                                      .default_appl = application_version::v44,
                                      .has_per_message_override = false,
                                      ._reserved = 0};
constexpr int kIterations = 2000;
constexpr std::uint16_t kNoPartyIds = 453;

// Two reified handles from one parsed FIX 4.4 frame, each moved into a keeper, so each leaves a
// null husk behind. Only addresses are read here, never a group route.
class ReifyEmptyViewGroupConcurrency : public ::testing::Test {
protected:
    void SetUp() override {
        auto const fv = fixpp::wire::test::make_frame_view(frame_);
        ASSERT_TRUE(fv.has_value());
        fixpp::wire::Parser<access_mode::Index> parser{};
        auto src = parser.parse(*fv, &parse_arena_);
        ASSERT_TRUE(src.has_value());
        auto ra = fixpp::dict::reify(*src, kProfileV44, &mr_);
        auto rb = fixpp::dict::reify(*src, kProfileV44, &mr_);
        ASSERT_TRUE(ra.has_value() && rb.has_value());
        husk_a_.emplace(std::move(*ra));
        husk_b_.emplace(std::move(*rb));
        keep_a_.emplace(std::move(*husk_a_));
        keep_b_.emplace(std::move(*husk_b_));
        ASSERT_EQ(&husk_a_->view(), &husk_b_->view())
            << "precondition: both null handles return one shared view";
        ASSERT_NE(&husk_a_->view(), &keep_a_->view());
    }

    // A slice of a keeper's own frame whose next byte is that frame's final SOH: every byte but
    // the last.
    static std::span<std::byte const> slice_of(owning_message_handle const& keeper) {
        auto const bytes = keeper.view().bytes();
        return bytes.first(bytes.size() - 1U);
    }

    std::vector<std::byte> frame_ = fixpp::test_support::make_nos_frame();
    std::pmr::monotonic_buffer_resource parse_arena_;
    std::pmr::monotonic_buffer_resource mr_;
    std::optional<owning_message_handle> husk_a_;
    std::optional<owning_message_handle> husk_b_;
    std::optional<owning_message_handle> keep_a_;
    std::optional<owning_message_handle> keep_b_;
};

// Runs `body(index)` on two threads released together, index 0 and 1.
template <class Body>
void run_two_threads(Body body) {
    std::barrier start{2};
    auto worker = [&](int index) {
        start.arrive_and_wait();
        body(index);
    };
    std::thread ta{worker, 0};
    std::thread tb{worker, 1};
    ta.join();
    tb.join();
}

// T1: the typed read writes the root context, then caches a no-slices row.
TEST_F(ReifyEmptyViewGroupConcurrency, GroupReadOnTwoNullHandles) {
    std::atomic<int> failures{0};
    run_two_threads([&](int index) {
        owning_message_handle const& husk = index == 0 ? *husk_a_ : *husk_b_;
        for (int i = 0; i < kIterations; ++i) {
            auto const gv = husk.view().template group<kNoPartyIds, fixpp::v44::groups::G_453>();
            if (gv.size() != 0 || gv.read_failed()) {
                failures.fetch_add(1, std::memory_order_relaxed);
            }
        }
    });
    EXPECT_EQ(failures.load(), 0);
}

// T2: each thread asks for its own disjoint tag range, so every call misses the cache.
TEST_F(ReifyEmptyViewGroupConcurrency, GroupSlicesStatusOnDisjointTags) {
    constexpr std::uint16_t kRange = 500;
    std::atomic<int> failures{0};
    run_two_threads([&](int index) {
        owning_message_handle const& husk = index == 0 ? *husk_a_ : *husk_b_;
        auto const first = static_cast<std::uint16_t>(index == 0 ? 1000 : 3000);
        for (std::uint16_t k = 0; k < kRange; ++k) {
            auto const r =
                husk.view().offsets().group_slices_status(static_cast<std::uint16_t>(first + k));
            if (!r.slices.empty() || r.status != group_read_status::ok || r.is_group) {
                failures.fetch_add(1, std::memory_order_relaxed);
            }
        }
    });
    EXPECT_EQ(failures.load(), 0);
}

// T3: each thread stores its own context through the public offsets() route.
TEST_F(ReifyEmptyViewGroupConcurrency, SetGroupContextThroughOffsets) {
    run_two_threads([&](int index) {
        owning_message_handle const& husk = index == 0 ? *husk_a_ : *husk_b_;
        group_context const ctx =
            group_context{.msg_type = index == 0 ? "A" : "B"}.pushed(index == 0 ? 100 : 200);
        for (int i = 0; i < kIterations; ++i) {
            husk.view().offsets().set_group_context(ctx);
        }
    });
    // Beyond TSan's verdict on the two writers: neither context was stored.
    constexpr std::uint16_t kProbe = 539;
    EXPECT_EQ(husk_a_->view().offsets().group_context_for(kProbe).depth, 1U);
}

// T4: each thread asks for a nested group over a slice of its own keeper's frame.
TEST_F(ReifyEmptyViewGroupConcurrency, NestedGroupSlicesThroughOffsets) {
    std::atomic<int> failures{0};
    run_two_threads([&](int index) {
        owning_message_handle const& husk = index == 0 ? *husk_a_ : *husk_b_;
        auto const slice = slice_of(index == 0 ? *keep_a_ : *keep_b_);
        group_context const ctx{.msg_type = "D"};
        for (int i = 0; i < kIterations; ++i) {
            auto const r = husk.view().offsets().nested_group_slices(slice.data(), slice.size(),
                                                                     kNoPartyIds, ctx);
            if (!r.slices.empty() || r.status != group_read_status::ok || r.is_group) {
                failures.fetch_add(1, std::memory_order_relaxed);
            }
        }
    });
    EXPECT_EQ(failures.load(), 0);
}

// S1: a context stored through one null handle is not the context the other one reads.
TEST_F(ReifyEmptyViewGroupConcurrency, StoredContextNotSeenThroughTheOtherHandle) {
    group_context const ctx = group_context{.msg_type = "D"}.pushed(kNoPartyIds);
    ASSERT_EQ(ctx.depth, 1U);
    husk_a_->view().offsets().set_group_context(ctx);

    constexpr std::uint16_t kProbe = 539;
    group_context const seen = husk_b_->view().offsets().group_context_for(kProbe);
    EXPECT_EQ(seen.depth, 1U) << "the other handle reads the context the first one stored";
    EXPECT_EQ(seen.parent_path[0], kProbe);
    EXPECT_TRUE(seen.msg_type.empty());
}

// S2: a no-slices answer read through one null handle leaves no cached row on the shared table.
TEST_F(ReifyEmptyViewGroupConcurrency, GroupSlicesStatusCachesNoRow) {
    auto const r = husk_a_->view().offsets().group_slices_status(kNoPartyIds);
    EXPECT_TRUE(r.slices.empty());
    EXPECT_EQ(r.status, group_read_status::ok);
    EXPECT_FALSE(r.is_group);
    EXPECT_EQ(offset_table_test_access::group_index_size(husk_b_->view().offsets()), 0U)
        << "a row cached on the shared empty table";
}

// S3: a nested read through one null handle leaves no cached row (and no sub-table) on the shared
// table.
TEST_F(ReifyEmptyViewGroupConcurrency, NestedGroupSlicesCachesNoRow) {
    auto const slice = slice_of(*keep_a_);
    group_context const ctx{.msg_type = "D"};
    auto const r =
        husk_a_->view().offsets().nested_group_slices(slice.data(), slice.size(), kNoPartyIds, ctx);
    EXPECT_TRUE(r.slices.empty());
    EXPECT_EQ(r.status, group_read_status::ok);
    EXPECT_FALSE(r.is_group);
    EXPECT_EQ(offset_table_test_access::resolve(husk_b_->view().offsets(), slice.data(),
                                                dict_hooks::none(), kNoPartyIds),
              nullptr)
        << "a sub-table cached on the shared empty table";
}

}  // namespace
