// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/wire/offset_table_test.cpp — T014 (US1).
// OffsetTable: entry sizeof==12/alignof==4 invariant, document-order entries,
// O(1) first-occurrence find, and the bounded DoS caps
// (wire_offset_table_full at >4096 occ, wire_tag_out_of_range,
// wire_invalid_field_format; wire_group_too_large is defense-in-depth —
// unreachable through the 4096-capped build, asserted as such). Authored
// red; GREEN against T022/T023.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fixpp/core/error.hpp>
#include <fixpp/wire/offset_table.hpp>
#include <fixpp/wire/parser.hpp>
#include <fstream>
#include <iterator>
#include <memory_resource>
#include <string>
#include <string_view>
#include <vector>

#include "support/context_group_delim_fn.hpp"
#include "support/context_group_member_fn.hpp"
#include "support/context_group_registered_fn.hpp"
#include "support/dict_hooks_test_access.hpp"
#include "support/expired_parser_parse.hpp"
#include "support/frame_view_factory.hpp"
#include "support/mock_dict_table.hpp"
#include "support/wire_test_hooks.hpp"

namespace {

using fixpp::core::error;
using fixpp::wire::access_mode;
using fixpp::wire::dict_hooks;
using fixpp::wire::dict_hooks_test_access;
using fixpp::wire::OffsetTable;

// Co-located shape invariant ([2b §4.4]) — the cutover-load-bearing layout.
static_assert(sizeof(OffsetTable::entry) == 12);
static_assert(alignof(OffsetTable::entry) == 4);

// A structurally-framed buffer whose body is exactly `body` (no checksum
// correctness needed — OffsetTable scans bytes, it does not verify the
// trailer; the factory only needs the 9= and <SOH>10= structural markers).
std::vector<std::byte> make_raw_frame(std::string const& body) {
    std::string nine = "9=" + std::to_string(body.size()) + "\x01";
    std::string full = "8=FIX.4.4\x01" + nine + body + "10=000\x01";
    std::vector<std::byte> out(full.size());
    std::memcpy(out.data(), full.data(), full.size());
    return out;
}

TEST(WireOffsetTable, DocumentOrderAndFirstOccurrence) {
    auto buf = make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "448=A\x01"
        "448=B\x01"
        "448=C\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable t{*fv, &arena};
    ASSERT_TRUE(t.build_status().has_value());

    // entries() preserves on-wire document order, repeats included (the
    // table spans the whole frame, envelope 8/9/10 included). Assert the
    // three 448 occurrences are contiguous and in document order, and that
    // the values land in order.
    auto ents = t.entries();
    std::vector<std::size_t> idx448;
    for (std::size_t i = 0; i < ents.size(); ++i) {
        if (ents[i].tag == 448U) {
            idx448.push_back(i);
        }
    }
    ASSERT_EQ(idx448.size(), 3U);
    EXPECT_EQ(idx448[1], idx448[0] + 1);
    EXPECT_EQ(idx448[2], idx448[1] + 1);
    auto val_at = [&](std::size_t i) {
        return std::string_view{reinterpret_cast<char const*>(buf.data()) + ents[i].offset,
                                ents[i].length};
    };
    EXPECT_EQ(val_at(idx448[0]), "A");
    EXPECT_EQ(val_at(idx448[1]), "B");
    EXPECT_EQ(val_at(idx448[2]), "C");

    // find() returns the FIRST occurrence (O(1) overlay probe).
    auto first = t.find(448);
    ASSERT_TRUE(first.has_value());
    std::string_view v{reinterpret_cast<char const*>(buf.data()) + first->offset, first->length};
    EXPECT_EQ(v, "A");

    auto missing = t.find(9999);
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error(), error::wire_required_field_missing);
}

TEST(WireOffsetTable, DoSCapOffsetTableFull) {
    std::string body;
    for (int i = 0; i < 4097; ++i) {
        body += "1=x\x01";
    }
    auto buf = make_raw_frame(body);
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable t{*fv, &arena};
    auto s = t.build_status();
    ASSERT_FALSE(s.has_value());
    EXPECT_EQ(s.error(), error::wire_offset_table_full);
    EXPECT_EQ(t.size(), 0U) << "the table is left empty on a cap breach";
}

// W2 D-736-1 (`.specify/665-736-group-context.md` §1.4, §1.5 item 8): a table whose build failed
// is a table with no entries, so it caches no no-slices row; its answer is computed as before, on
// the first read and on the repeat.
TEST(WireOffsetTable, FailedBuildAnswersGroupSlicesStatusWithoutCachingARow) {
    std::string body;
    for (int i = 0; i < 4097; ++i) {
        body += "1=x\x01";
    }
    auto buf = make_raw_frame(body);
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable t{*fv, &arena};
    ASSERT_FALSE(t.build_status().has_value());
    ASSERT_EQ(t.build_status().error(), error::wire_offset_table_full);
    ASSERT_EQ(t.size(), 0U);

    for (int read = 0; read < 2; ++read) {
        auto const r = t.group_slices_status(453);
        EXPECT_TRUE(r.slices.empty()) << "read " << read;
        EXPECT_EQ(r.status, fixpp::wire::group_read_status::ok) << "read " << read;
        EXPECT_FALSE(r.is_group) << "read " << read;
        EXPECT_EQ(fixpp::wire::offset_table_test_access::group_index_size(t), 0U)
            << "read " << read << ": a row cached on a table with no entries";
    }
}

TEST(WireOffsetTable, DoSCapTagOutOfRange) {
    auto buf = make_raw_frame("70000=x\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable t{*fv, &arena};
    auto s = t.build_status();
    ASSERT_FALSE(s.has_value());
    EXPECT_EQ(s.error(), error::wire_tag_out_of_range);
}

TEST(WireOffsetTable, InvalidFieldFormatRejected) {
    auto buf = make_raw_frame("nofieldsep\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable t{*fv, &arena};
    auto s = t.build_status();
    ASSERT_FALSE(s.has_value());
    EXPECT_EQ(s.error(), error::wire_invalid_field_format);
}

TEST(WireOffsetTable, GroupBoundedUnderDefaultCap) {
    // A well-formed group: 453=count, then 448/447 instances. The default
    // 4096-entry cap allows normal groups; group() returns a bounded range.
    //
    // 220: DICT-AWARE construction. This cell used the dict-free ctor until
    // #220 made group() a dictionary-only operation; the assertions below are
    // about the extent walk, which was never the dict-free branch's to answer.
    // The extent is now EXACT (4 = 448/447/448/447) rather than merely
    // "> 0 and <= cap" — the trailing 10= checksum entry is excluded by
    // membership, which is the property #220 turned on for every caller that
    // can be told what a member is.
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 447)
        .set_group_first(453, 448)
        .add_group_member(453, 447);
    fixpp::dict::table_view const dict = std::move(dictb).build();

    auto buf = make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=2\x01"
        "448=PA\x01"
        "447=D\x01"
        "448=PB\x01"
        "447=D\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    auto mv = fixpp::wire::test::parse_with_expired_parser(dict, *fv, &arena);
    ASSERT_TRUE(mv.has_value());
    auto const& t = mv->offsets();

    auto g = t.group(453);
    ASSERT_TRUE(g.has_value());
    EXPECT_EQ(g->no_tag(), 453U);
    EXPECT_EQ(g->entry_count(), 4U)
        << "two instances of 448/447; the trailing 10= checksum is NOT a member";
    EXPECT_LE(g->entry_count(), fixpp::wire::default_max_group_entries_per_instance);

    // no_tag absent from the frame entirely -> count_idx == entries_.size().
    auto none = t.group(9999);
    ASSERT_FALSE(none.has_value());
    EXPECT_EQ(none.error(), error::wire_required_field_missing);
}

TEST(WireOffsetTable, DoSCapPerInstanceAllowsAggregateOverCap) {
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 447)
        .set_group_first(453, 448)
        .add_group_member(453, 447);
    fixpp::dict::table_view const dict = std::move(dictb).build();

    auto buf = make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=2\x01"
        "448=PA\x01"
        "447=D\x01"
        "448=PB\x01"
        "447=D\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable::Config tight_cfg{.max_offset_entries = 4096, .max_group_entries_per_instance = 3};
    auto mv = fixpp::wire::test::parse_with_expired_parser(dict, *fv, &arena, tight_cfg);
    ASSERT_TRUE(mv.has_value());

    auto const& table = mv->offsets();
    auto g = table.group(453);
    ASSERT_TRUE(g.has_value()) << "each instance is under the cap even though the aggregate is 4";
    EXPECT_EQ(g->entry_count(), 4U);
}

TEST(WireOffsetTable, DoSCapPerInstanceRejectsOversizedSingleInstance) {
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 447)
        .add_valid("D", 452)
        .add_valid("D", 802)
        .set_group_first(453, 448)
        .add_group_member(453, 447)
        .add_group_member(453, 452)
        .add_group_member(453, 802);
    fixpp::dict::table_view const dict = std::move(dictb).build();

    auto buf = make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=1\x01"
        "448=PA\x01"
        "447=D\x01"
        "452=1\x01"
        "802=1\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable::Config tight_cfg{.max_offset_entries = 4096, .max_group_entries_per_instance = 3};
    auto mv = fixpp::wire::test::parse_with_expired_parser(dict, *fv, &arena, tight_cfg);
    ASSERT_TRUE(mv.has_value());

    auto g = mv->offsets().group(453);
    ASSERT_FALSE(g.has_value());
    EXPECT_EQ(g.error(), error::wire_group_too_large);
}

// 220 — DICT-FREE CONSTRUCTION DECLINES.
//
// These cells replace 085's DictFreeDoSCapPerInstance{RejectsOversizedInstance,
// AllowsWhenCapRaised}, which bracketed a per-instance cap that no longer
// exists on this path: OffsetTable::group() is a dictionary-only operation, so
// a dict-free table reports every group ABSENT instead of deriving an extent
// from the wire.
//
// Why the cap was not repaired in place. The dict-free rule bounded the extent
// at rest-of-message, so the LAST instance absorbed every trailing top-level
// field. That over-extent did not stop at the cap — group_slices_status()
// derives its slice boundary from group()'s extent, so it reached the typed
// group_view<GroupT> too. Capping it more carefully would have left the wrong
// extent standing; and there is no sound wire-only boundary rule to put in its
// place, [2b §4.7] defining the boundary as the dictionary's
// first-field-of-group rule per [FIX50SP2 §3]. Both reference engines decline
// for the same reason (QuickFIX C++ Message::setGroup returns when
// DataDictionary::getGroup fails; QuickFIX/J guards every parseGroup call site
// on a non-null dictionary).
//
// The frame is the one 085's cells used, kept deliberately: 453=1 with a
// four-member instance (448/447/452/802) plus the trailing 10= checksum that
// the old rest-of-message rule miscounted as a fifth member.
std::vector<std::byte> group_with_trailing_field_frame() {
    return make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=1\x01"
        "448=PA\x01"
        "447=D\x01"
        "452=1\x01"
        "802=1\x01");
}

// Membership for the frame above: 453 is a real group, delimiter 448.
fixpp::dict::table_view group_with_trailing_field_dict() {
    fixpp::dict::table_view_builder b;
    b.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 447)
        .add_valid("D", 452)
        .add_valid("D", 802)
        .set_group_first(453, 448)
        .add_group_member(453, 447)
        .add_group_member(453, 452)
        .add_group_member(453, 802);
    return std::move(b).build();
}

// PATH: opaque_dict_ == nullptr, DEFAULT Config.
TEST(WireOffsetTable, DictFreeGroupDeclinesUnderDefaultConfig) {
    auto buf = group_with_trailing_field_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable t{*fv, &arena};
    ASSERT_TRUE(t.build_status().has_value())
        << "the table itself builds fine — declining is about group(), not the scan";
    // ANTI-VACUITY, and it has to name the tag: group() returns
    // wire_required_field_missing from TWO sites — the dict-free guard, and
    // `count_idx == entries_.size()` when no_tag is simply not in the frame.
    // `t.size() > 0` cannot separate them; `find(453)` can.
    ASSERT_TRUE(t.find(453).has_value())
        << "anti-vacuity: 453 must BE in the table, or the absent result below could come from "
           "the tag-not-found return rather than from the dict-free guard under test";

    auto g = t.group(453);
    ASSERT_FALSE(g.has_value());
    EXPECT_EQ(g.error(), error::wire_required_field_missing)
        << "dict-free: no membership oracle, so nothing can be established as a group";
}

// PATH: opaque_dict_ == nullptr, TIGHTENED Config — the exact configuration
// #220 named as turning the over-count into a false rejection
// (max_group_entries_per_instance < max_offset_entries - 1). It cannot reject
// any more, because nothing is measured: the answer is the same absent result
// as under the default Config, which is what makes the false positive
// unreachable rather than merely less likely.
TEST(WireOffsetTable, DictFreeGroupDeclinesUnderTightenedConfig) {
    auto buf = group_with_trailing_field_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable::Config tight_cfg{.max_offset_entries = 4096, .max_group_entries_per_instance = 3};
    OffsetTable t{*fv, &arena, tight_cfg};
    ASSERT_TRUE(t.build_status().has_value());
    ASSERT_TRUE(t.find(453).has_value())
        << "anti-vacuity: see DictFreeGroupDeclinesUnderDefaultConfig";

    auto g = t.group(453);
    ASSERT_FALSE(g.has_value());
    EXPECT_EQ(g.error(), error::wire_required_field_missing)
        << "must be the ABSENT result, not wire_group_too_large — a tightened cap can no "
           "longer produce a spurious rejection because no cap is applied on this path";
    EXPECT_NE(g.error(), error::wire_group_too_large);
}

// PATH: opaque_dict_ != nullptr but group_member_fn_ == nullptr — the
// half-threaded construction the `||` in the entry guard also covers. Without
// the predicate there is no oracle, so this is dict-FREE in every sense that
// matters to group().
TEST(WireOffsetTable, DictFreeGroupDeclinesWhenMembershipFnMissing) {
    auto buf = group_with_trailing_field_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    auto const dict = group_with_trailing_field_dict();

    std::pmr::monotonic_buffer_resource arena;
    // 384 / fixpp#426: the delimiter oracle is spelled out too, now that it
    // has no default. It is deliberately null here — the point of this cell
    // is a table with no MEMBERSHIP oracle, which group() declines before any
    // delimiter is resolved, so a threaded delimiter callback would never be
    // called. dict_hooks_test_access::make builds the half-threaded bundle
    // production code cannot spell (dict_hooks::for_table_view fills every
    // field together).
    OffsetTable t{*fv, &arena,
                  dict_hooks_test_access::make(&dict, /*classify=*/nullptr,
                                               /*group_member=*/nullptr, /*group_delim=*/nullptr,
                                               /*length_pair=*/nullptr,
                                               &fixpp_test_support::context_group_registered_fn)};
    ASSERT_TRUE(t.build_status().has_value());
    ASSERT_TRUE(t.find(453).has_value())
        << "anti-vacuity: see DictFreeGroupDeclinesUnderDefaultConfig";

    auto g = t.group(453);
    ASSERT_FALSE(g.has_value());
    EXPECT_EQ(g.error(), error::wire_required_field_missing)
        << "a non-null dict with no membership predicate is still no oracle";
}

// The OBSERVABLE a caller actually sees on the dict-free path: group_slices()
// yields an empty span, which src/capi/message_read.cpp maps to
// FIXPP_ERR_TYPE_MISMATCH — the documented E-2 / CA-010-read result, and the
// same thing the dict-aware path produces for a scalar tag.
TEST(WireOffsetTable, DictFreeGroupSlicesAreEmpty) {
    auto buf = group_with_trailing_field_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    OffsetTable t{*fv, &arena};
    ASSERT_TRUE(t.build_status().has_value());

    ASSERT_TRUE(t.find(453).has_value())
        << "anti-vacuity: an empty span is also what an ABSENT tag yields, so 453 must be present "
           "for the assertion below to be about the dict-free decline at all";

    EXPECT_TRUE(t.group_slices(453).empty())
        << "no group => no slices; the C-ABI thunk reports TYPE_MISMATCH from exactly this";
}

// #220 REGRESSION — the defect's own repro, on the path that CAN answer it.
//
// Same frame, and a cap of 4 sitting between the two measures: the old
// rest-of-message rule measured the single instance as 5 (448/447/452/802 plus
// the trailing 10= checksum) and rejected; membership measures the 4 real
// members and accepts. Both arms are asserted, so this cell cannot pass by
// the cap being inert — cap 3 still rejects the same frame through the same
// call, which is what proves the cap is live rather than removed.
TEST(WireOffsetTable, TrailingFieldNotCountedIntoLastInstance) {
    auto buf = group_with_trailing_field_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    auto const dict = group_with_trailing_field_dict();

    // ARM 1 — cap 4: the old measure (5) breached, the membership measure (4)
    // does not. This is the false rejection #220 reported.
    {
        std::pmr::monotonic_buffer_resource arena;
        OffsetTable::Config cfg{.max_offset_entries = 4096, .max_group_entries_per_instance = 4};
        auto mv = fixpp::wire::test::parse_with_expired_parser(dict, *fv, &arena, cfg);
        ASSERT_TRUE(mv.has_value());

        auto g = mv->offsets().group(453);
        ASSERT_TRUE(g.has_value())
            << "a one-instance group of four members must not breach a cap of four";
        EXPECT_EQ(g->entry_count(), 4U)
            << "448/447/452/802 — the trailing 10= checksum is NOT a member (was 5 under "
               "L-085-1/#220's rest-of-message extent)";
    }

    // ARM 2 — cap 3: the SAME frame through the SAME call must still be
    // rejected. Without this, arm 1 would also pass against a deleted cap.
    {
        std::pmr::monotonic_buffer_resource arena;
        OffsetTable::Config cfg{.max_offset_entries = 4096, .max_group_entries_per_instance = 3};
        auto mv = fixpp::wire::test::parse_with_expired_parser(dict, *fv, &arena, cfg);
        ASSERT_TRUE(mv.has_value());

        auto g = mv->offsets().group(453);
        ASSERT_FALSE(g.has_value()) << "four members DO breach a cap of three — cap still live";
        EXPECT_EQ(g.error(), error::wire_group_too_large);
    }
}

// RC#2: group slice must begin at the delimiter field's "tag=" prefix, NOT
// at its value.  A real 2c GroupT parses "tag=value<SOH>..." as a sub-frame;
// the leading "NNN=" must be present.
TEST(WireOffsetTable, GroupSliceStartsAtTagEquals) {
    // Group 453, delimiter 448.  The first instance is "448=PA<SOH>447=D<SOH>".
    auto buf = make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=2\x01"
        "448=PA\x01"
        "447=D\x01"
        "448=PB\x01"
        "447=D\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    // 220: DICT-AWARE construction — group_slices() derives its boundary from
    // group(), which is now a dictionary-only operation. The property under
    // test (a slice starts at "tag=", not at the value) is unchanged by that.
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 447)
        .set_group_first(453, 448)
        .add_group_member(453, 447);
    fixpp::dict::table_view const dict = std::move(dictb).build();

    std::pmr::monotonic_buffer_resource arena;
    auto mv = fixpp::wire::test::parse_with_expired_parser(dict, *fv, &arena);
    ASSERT_TRUE(mv.has_value());
    auto const& t = mv->offsets();

    auto slices = t.group_slices(453);
    ASSERT_EQ(slices.size(), 2U);

    // The first slice must start with "448=" (the delimiter tag=).
    auto const& s0 = slices[0];
    ASSERT_GE(s0.len, 4U) << "slice must be long enough to contain '448='";
    std::string_view sv0{reinterpret_cast<char const*>(s0.data), s0.len};
    EXPECT_EQ(sv0.substr(0, 4), "448=")
        << "group slice must start at the delimiter tag=, not its value; got: " << sv0;

    auto const& s1 = slices[1];
    ASSERT_GE(s1.len, 4U);
    std::string_view sv1{reinterpret_cast<char const*>(s1.data), s1.len};
    EXPECT_EQ(sv1.substr(0, 4), "448=") << "second slice must start at '448='; got: " << sv1;
}

TEST(WireOffsetTable, GroupExtentExcludesTrailingTopLevelFields) {
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 55)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 447)
        .set_group_first(453, 448)
        .add_group_member(453, 447);
    fixpp::dict::table_view const dict = std::move(dictb).build();

    auto buf = make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=1\x01"
        "448=PA\x01"
        "447=D\x01"
        "55=AAPL\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    auto mv = fixpp::wire::test::parse_with_expired_parser(dict, *fv, &arena);
    ASSERT_TRUE(mv.has_value());

    auto const& t = mv->offsets();
    auto g = t.group(453);
    ASSERT_TRUE(g.has_value());
    EXPECT_EQ(g->entry_count(), 2U)
        << "single-instance group extent must exclude the trailing 55=AAPL field";

    // group_slices: the lone instance must not include 55=AAPL.
    auto slices = t.group_slices(453);
    ASSERT_EQ(slices.size(), 1U) << "one group instance expected";
    std::string_view sv0{reinterpret_cast<char const*>(slices[0].data), slices[0].len};
    EXPECT_EQ(sv0.substr(0, 4), "448=") << "slice[0] must start at '448='; got: " << sv0;
    EXPECT_EQ(sv0.find("55="), std::string_view::npos)
        << "slice[0] must NOT include trailing 55=AAPL; content: " << sv0;
}

// Reading a SECOND top-level group tag must not relocate the slices an earlier
// tag's span already points into. The discriminator is POINTER STABILITY: the
// parse arena is a monotonic_buffer_resource, which never frees, so a stale span
// stays READABLE and a contents check passes under both the broken and the
// correct shape. Comparing a held span's `.data()` against a re-fetch is what
// actually separates them — not ASan, and not the slice values.
//
// ⚠️ 389 CHANGED WHAT THIS CELL WITNESSES, and the reason is worth keeping.
// It was written (PR #181 arena_fit follow-up) to witness the `group_slices_`
// RESERVE invariant: one shared vector, reserved once to
// `group_slices_reserve_bound()`, which "must cover the SUM of both groups'
// instances". Its mutation was "shrink the reserve to 2 and the B-read
// reallocates".
//
// That invariant was FALSE on the shipped path for two features, and THIS CELL
// COULD NOT SEE IT — its two groups both split on the wire delimiter, so the
// declared-count bound was adequate here and the cell stayed green while the
// divergent-delimiter case exceeded the bound. A witness is only as strong as
// the fixture it runs on, and this one was chosen before the delimiter could
// diverge (083). The case that DOES exhibit it is
// `TypedReadSplitAgreement.MaterializingADivergentGroupDoesNotMoveAnotherGroupsSlices`,
// which is RED against the pre-#389 tree.
//
// The cell is KEPT because the property it asserts is still the one that
// matters — it is now satisfied structurally (each `no_tag` owns an exact-sized
// array, so nothing can relocate another group's slices) rather than by a
// reserve that had to be big enough. There is no reserve left to shrink, so the
// old mutation is gone; the mutation that makes this RED is putting both groups
// back into one shared growable vector.
TEST(WireOffsetTable, TwoTopLevelGroupsSpanStableAcrossReads) {
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 447)
        .add_valid("D", 555)
        .add_valid("D", 600)
        .add_valid("D", 624)
        .set_group_first(453, 448)
        .add_group_member(453, 447)
        .set_group_first(555, 600)
        .add_group_member(555, 624);
    fixpp::dict::table_view const dict = std::move(dictb).build();

    // Two top-level groups: NoPartyIDs(453)=2 then NoLegs(555)=3.
    auto buf = make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=2\x01"
        "448=PA\x01"
        "447=D\x01"
        "448=PB\x01"
        "447=D\x01"
        "555=3\x01"
        "600=L0\x01"
        "624=1\x01"
        "600=L1\x01"
        "624=1\x01"
        "600=L2\x01"
        "624=1\x01");
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    auto mv = fixpp::wire::test::parse_with_expired_parser(dict, *fv, &arena);
    ASSERT_TRUE(mv.has_value());
    auto const& t = mv->offsets();

    // Read group A and HOLD its span. Since #389, a.data() points into A's OWN
    // exact-sized arena array; before #389 it pointed into a shared growable
    // vector, which is what made this cell necessary.
    auto a = t.group_slices(453);
    ASSERT_EQ(a.size(), 2U);
    auto const* const a_backing_before = a.data();

    // Read group B (a different tag). Pre-#389 this appended 3 more instances
    // to the SHARED vector against a reserve bound of declared(453)+
    // declared(555)=5; since #389 it allocates its own array and cannot touch
    // A's.
    auto b = t.group_slices(555);
    ASSERT_EQ(b.size(), 3U);

    // Re-fetch group A from the cache and compare pointers.
    //
    // ⚠️ WHAT THIS ASSERTION DOES AND DOES NOT CATCH. It discriminates the
    // shape that shipped, whose cache-hit path RECOMPUTED the span from the
    // current base — so a reallocation moved it. It does NOT discriminate a
    // shared-vector variant that stores the already-resolved pointer at push
    // time: that compares EQUAL after a reallocation, into freed memory.
    // Order-independence of arena consumption is the assertion that catches
    // both; it lives with the #389 witness in
    // tests/wire/typed_read_split_agreement_test.cpp.
    auto a2 = t.group_slices(453);
    ASSERT_EQ(a2.size(), 2U);
    EXPECT_EQ(a2.data(), a_backing_before)
        << "reading a second top-level group must not relocate the first group's slices — "
           "since #389 each group owns its array, so no read can move another's";

    // Content sanity: A's slices still read correctly (data pointers are into the
    // stable frame regardless).
    std::string_view const a0{reinterpret_cast<char const*>(a2[0].data), a2[0].len};
    EXPECT_EQ(a0.substr(0, 4), "448=");
}

TEST(WireOffsetTable, GroupExtentSupportsMoreThanThirtyTwoDistinctMembers) {
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 9000)
        .add_valid("D", 9999)
        .set_group_first(9000, 9001);
    for (std::uint16_t tag = 9001; tag <= 9033; ++tag) {
        dictb.add_valid("D", tag);
        if (tag != 9001) {
            dictb.add_group_member(9000, tag);
        }
    }
    fixpp::dict::table_view const dict = std::move(dictb).build();

    std::string body =
        "35=D\x01"
        "34=1\x01"
        "9000=2\x01";
    for (std::uint16_t tag = 9001; tag <= 9033; ++tag) {
        body += std::to_string(tag) + "=X\x01";
    }
    body +=
        "9001=Y\x01"
        "9999=TAIL\x01";
    auto buf = make_raw_frame(body);
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    std::pmr::monotonic_buffer_resource arena;
    auto mv = fixpp::wire::test::parse_with_expired_parser(dict, *fv, &arena);
    ASSERT_TRUE(mv.has_value());

    auto g = mv->offsets().group(9000);
    ASSERT_TRUE(g.has_value());
    EXPECT_EQ(g->entry_count(), 34U);

    auto slices = mv->offsets().group_slices(9000);
    ASSERT_EQ(slices.size(), 2U);
    std::string_view first_instance{reinterpret_cast<char const*>(slices[0].data), slices[0].len};
    std::string_view second_instance{reinterpret_cast<char const*>(slices[1].data), slices[1].len};
    EXPECT_NE(first_instance.find("9033="), std::string_view::npos);
    EXPECT_EQ(second_instance.find("9999="), std::string_view::npos);
}

// Read a TU for source inspection, NORMALISING CRLF -> LF.
//
// The read is binary (no CRT text-mode translation), and the windows-msvc
// runners check out with core.autocrlf=true, so on Windows this file arrives
// with "\r\n" line endings. The FR-001b pin below finds a function's end by the
// "\n}\n" that closes it, so without this normalisation it finds no function
// body on Windows. A pin that cannot distinguish "the block moved" from "the
// file is unreadable to my matcher" is no pin at all. Normalising here (rather
// than pinning src/wire/offset_table.cpp to -text in .gitattributes) keeps line
// endings a non-contract for a live source file: what FR-001b pins is which
// function holds which statement, and "\r" is incidental to it.
std::string slurp(std::filesystem::path const& p) {
    std::ifstream in(p, std::ios::binary);
    std::string s{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    std::erase(s, '\r');
    return s;
}

// 220 — RE-KEYED from 085's T006 FR-001b structural pin.
//
// 085 pinned WHERE the flat per-instance cap loop lived: 4-space
// (function-body) before its relocation, 8-space (dict-free else-body) after.
// #220 deleted that loop with the branch it lived in — OffsetTable::group() is
// now a dictionary-only operation and has no second arm — so the pin's old
// assertion ("exactly 1 occurrence at 8-space") pins a block that must no
// longer exist. It is re-keyed rather than retired, because the property it
// really guards is still live: 085's flat instance-walk block must not
// reappear in group().
//
// ⚠️ WHAT THIS PIN DOES *NOT* DO — stated, rather than left to be discovered.
// It matches two EXACT statements inside group()'s body, at any indentation. A
// flat wire-derived walk reintroduced with a different variable name or an
// inverted `if (boundary)` shape would pass it. That is not a gap to close by
// adding needles: each new needle is another coverage claim for the next rewrite to falsify,
// which is exactly how 085's own version of this pin came to assert something
// untrue. Treat it as a tripwire for the SPECIFIC block 085 moved and #220
// deleted; re-derive by reading group() if you need the general property.
//
// Still a source-inspection assertion, for 085's original reason: behaviour
// cannot see it. The dictionary path's cap is enforced by
// consume_group_extent's nesting-aware comparison, so a re-introduced flat
// re-walk would be redundant-not-wrong there and every behavioural test would
// stay green. Only reading the source can tell.
//
// Keyed on content, not indentation (100-wire-group-read-integrity T067): each
// function's body is cut from the TU between its definition's signature and
// the "\n}\n" that closes it, and the needles are counted inside that body.
// "group()'s body" below is the body of `group_resolved()`, which `group()`
// forwards to (100-wire-group-read-integrity T071 fix), so that is the signature
// the matcher cuts.
//
// ANTI-VACUITY. Anything that stops the matcher seeing the TU the way it
// expects — CRLF, a rename, a truncated read — drives the counts to 0, and
// EVERY group() assertion is "expect 0", so an unreadable TU would satisfy all
// of them vacuously. So the pin first asserts that group()'s body was found
// (it calls consume_group_extent), and then the SIBLING walk that must still
// exist: group_slices_status()'s own instance splitter (L-063-4 leg 1,
// deliberately still flat and out of #220's scope) declares `inst_start` and
// defines the POSITIVE `is_boundary` lambda inside its body. Asserting those
// FIRST proves the matcher can see this TU and can report a non-zero count,
// before any zero below is believed.
// ⚠️ 389: a re-anchored needle must be re-stated in the prose that JUSTIFIES
// it, not only where it is used.
TEST(WireOffsetTable, FR001_NoFlatInstanceWalkInGroup) {
    std::filesystem::path const src{FIXPP_SRC_DIR};
    std::string const tu = slurp(src / "wire" / "offset_table.cpp");
    ASSERT_FALSE(tu.empty());

    auto count_occurrences = [](std::string const& haystack, std::string const& needle) {
        std::size_t n = 0;
        for (std::size_t pos = haystack.find(needle); pos != std::string::npos;
             pos = haystack.find(needle, pos + 1)) {
            ++n;
        }
        return n;
    };
    // The body of the definition whose signature is `signature`: from the
    // signature to the "\n}\n" that closes it (a function's closing brace is the
    // only "}" at column 0 inside it). Empty when the TU holds no such definition.
    auto body_of = [&tu](std::string const& signature) -> std::string {
        std::size_t const at = tu.find(signature);
        if (at == std::string::npos) {
            return {};
        }
        std::size_t const end = tu.find("\n}\n", at);
        return end == std::string::npos ? std::string{} : tu.substr(at, end - at);
    };

    std::string const group_body = body_of(
        "core::expected_t<OffsetTable::group_index> OffsetTable::group_resolved(\n"
        "    std::uint16_t no_tag, dict_hooks::group_resolution& def) const noexcept {\n");
    std::string const sibling_body = body_of(
        "group_slices_result OffsetTable::group_slices_status(std::uint16_t no_tag) const "
        "noexcept {\n");

    // ── Non-vacuity witnesses: group()'s body was found, and the sibling
    //    splitter in group_slices_status is readable inside its own body. ──
    ASSERT_NE(group_body.find("consume_group_extent("), std::string::npos)
        << "group()'s body was not found (or no longer calls consume_group_extent) — every "
           "'expect 0' below would pass vacuously. Fix the matcher before trusting the zeros.";
    std::size_t const sibling_inst_start =
        count_occurrences(sibling_body, "std::size_t inst_start = first;\n");
    // 389: this needle was `if (boundary) {`. The splitter now computes the
    // boundary ONCE, in an `is_boundary` lambda shared by its count pass and its
    // fill pass, so that spelling is gone AND the call site occurs TWICE.
    // Anchored on the lambda's single DEFINITION instead, which is both unique
    // and the thing the witness actually cares about: that this TU is readable
    // and its splitter still resolves instance boundaries.
    std::size_t const sibling_boundary_defn =
        count_occurrences(sibling_body, "auto const is_boundary = [&](std::size_t k) noexcept {\n");

    ASSERT_EQ(sibling_inst_start, 1U)
        << "group_slices_status's sibling instance walk was not found in its body (found "
        << sibling_inst_start
        << ") — the matcher cannot see this TU, so every 'expect 0' below would pass "
           "vacuously. Fix the matcher (or this needle) before trusting the zeros.";
    ASSERT_EQ(sibling_boundary_defn, 1U)
        << "group_slices_status's boundary predicate definition was not found in its body "
           "(found "
        << sibling_boundary_defn << ") — same vacuity risk as above.";

    // ── The assertions proper: 085's flat cap block is not in group()'s body,
    //    at any indentation. See the scope caveat in the header. ──
    std::size_t const inst_start_in_group =
        count_occurrences(group_body, "std::size_t inst_start = first;\n");
    std::size_t const boundary_guard_in_group = count_occurrences(group_body, "if (!boundary) {\n");

    EXPECT_EQ(inst_start_in_group, 0U)
        << "inst_start occurrences in group(): " << inst_start_in_group
        << " — a flat instance walk is back in group()'s body; group() must derive its extent "
           "only from consume_group_extent";
    EXPECT_EQ(boundary_guard_in_group, 0U)
        << "'if (!boundary) {' occurrences in group(): " << boundary_guard_in_group
        << " — the flat early-continue guard is back in group()";
}

// ════════════════════════════════════════════════════════════════════════════
// 384 (C-8.4 row 2): the splitter KEEPS the wire-derived delimiter when a
// threaded delimiter oracle answers 0.
//
// C-8.4 row 2 said of the dictionary-present case: "There is no wire fallback.
// A zero return means `no_tag` is not a group at all ... which the caller
// already handles as absent." Both halves are wrong about this code. The
// splitter's guard is `if (d != 0) { delim = d; }`, so a zero answer leaves
// `delim` at `entries_[first].tag`; and we only reach the splitter after
// group()'s membership check has ALREADY established that `no_tag` is a group
// with members in this context, so "absent" is not what a zero means here.
//
// The shape is a dictionary that registers a group's MEMBERS without its
// first-field record (`add_group_member` with no `set_group_first`), which
// sets `group_bit` — so membership answers yes — while `group_first_` has no
// row, so `group_first_field` answers 0. A loaded dictionary cannot be in this
// state — but NOT for the reason this comment gave until #389.
//
// ⚠️ The withdrawn carrier, kept because its shape is the point: *"as_table_view()
// calls `set_group_first_ctx` before registering members, and a context with no
// Entity-2 record is rejected by the FR-023 / C-3.4 sweep."* The first half
// cannot carry anything — `set_group_first_ctx` calls `add_group_member_ctx`
// ITSELF (`dict/table_view.hpp`), so ordering can never separate the two — and
// `as_table_view()` writes whatever the lookup returns, INCLUDING 0, with no
// guard. The second half was elsewhere dismissed as "not load-bearing", which
// is backwards: it is one of the two braces.
//
// The reason that holds is two facts, not one: (1) no loader ever STORES a record
// with delimiter 0 (`detail::close_group` captures an occurrence only on
// `captured != 0`); and (2) since W2 D-665-1 `as_table_view()` registers a context
// key only from a capture record, writing that record's delimiter. (The lookup and
// the FR-023 brace the withdrawn carrier names are the pre-W2 shape.)
//
// The hand-built table_view surface can reach it, which is why this cell exists
// at all. See B&L B-384-2, which carries every wrong version of this on purpose.
// ⚠️ This site is itself the lesson: the correction reached B&L, the splitter's
// own source comment and the 083 contract, and MISSED this one, because those
// are where the reasoning is RE-DERIVED and this is where it was RESTATED. Fix
// such a claim by searching for the CLAIM:
//   git grep -n 'set_group_first_ctx\|capture_first_emission' -- spec specs brain src include tests
// ════════════════════════════════════════════════════════════════════════════

// Two instances of group 453, each opening on 448 — so a correct split yields
// two slices and a delimiter mix-up yields one or four.
std::vector<std::byte> two_instance_group_frame() {
    return make_raw_frame(
        "35=D\x01"
        "34=1\x01"
        "453=2\x01"
        "448=PA\x01"
        "447=D\x01"
        "448=PB\x01"
        "447=E\x01");
}

std::string slice_text(fixpp::wire::group_slice const& gs) {
    return std::string{reinterpret_cast<char const*>(gs.data), gs.len};
}

// A DELIBERATELY WRONG oracle: it names 447 (a real member, but the second
// field of each instance) as the delimiter. Used only by the control arm, to
// show the threaded answer is what the splitter uses when it is non-zero — so
// the zero-answer arm below is about the ZERO and not about the callback being
// ignored outright.
std::uint16_t wrong_group_delim(void const*, fixpp::wire::group_context const&,
                                std::uint16_t) noexcept {
    return 447;
}

TEST(WireOffsetTable, GroupSlicesKeepsWireDelimiterWhenDelimStoreAnswersZero) {
    auto buf = two_instance_group_frame();
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());

    // Members registered; NO first-field record for 453.
    fixpp::dict::table_view_builder dictb;
    dictb.add_valid("D", 35)
        .add_valid("D", 34)
        .add_valid("D", 453)
        .add_valid("D", 448)
        .add_valid("D", 447)
        .add_group_member(453, 448)
        .add_group_member(453, 447);
    fixpp::dict::table_view const dict = std::move(dictb).build();

    // ── Fixture preconditions, asserted rather than assumed ─────────────────
    // Asserted through the ORACLE THE ARM ACTUALLY CALLS, not through the bare
    // one-arg accessor: `context_group_delim_fn` goes to the three-arg
    // context-keyed overload, and the two agree here only because a hand-built
    // table populates no context store. Pinning the bare one would be pinning a
    // different function than the arm exercises.
    ASSERT_EQ(fixpp_test_support::context_group_delim_fn(&dict, fixpp::wire::group_context{},
                                                         std::uint16_t{453}),
              0U)
        << "fixture: add_group_member must NOT register a first-field record, or this cell is "
           "about the ordinary dictionary-sourced path and not about the zero answer";
    ASSERT_FALSE(dict.group_member_tags(std::uint16_t{453}).empty())
        << "fixture: membership must be non-empty, or group() declines before the splitter runs "
           "and the split below would be empty for an unrelated reason";

    auto* const member_fn = &fixpp_test_support::context_group_member_fn;

    // ── CONTROL ARM: the threaded oracle IS consulted and DOES win ──────────
    // With a non-zero (and deliberately wrong) answer of 447, the split moves:
    // each instance now opens at 447, so the division changes. Without this
    // arm, the zero-answer arm below would also pass on a build that ignored
    // `group_delim_fn_` entirely.
    {
        std::pmr::monotonic_buffer_resource arena;
        OffsetTable t{
            *fv, &arena,
            dict_hooks_test_access::make(&dict, /*classify=*/nullptr, member_fn, &wrong_group_delim,
                                         /*length_pair=*/nullptr,
                                         &fixpp_test_support::context_group_registered_fn)};
        ASSERT_TRUE(t.build_status().has_value());
        auto const slices = t.group_slices(453);
        // The EXACT split, not `!= 2`. `EXPECT_NE(size, 2)` also holds at 0 and
        // 1 — i.e. it would pass on a splitter that had degenerated to a single
        // slice for some unrelated reason, which is the opposite of what this
        // arm is for. Naming the three instances pins that the oracle's answer
        // (447) is what drew the boundaries.
        ASSERT_EQ(slices.size(), 3U)
            << "control: with the oracle answering 447, each instance must open at 447 — three "
               "slices, not the wire-derived two. A different count means this cell cannot tell a "
               "consulted oracle from an ignored one";
        EXPECT_EQ(slice_text(slices[0]), "448=PA");
        EXPECT_EQ(slice_text(slices[1]), std::string("447=D\x01"
                                                     "448=PB"));
        EXPECT_EQ(slice_text(slices[2]), "447=E");
    }

    // ── THE ARM: a zero answer leaves the wire-derived delimiter in place ───
    {
        std::pmr::monotonic_buffer_resource arena;
        OffsetTable t{
            *fv, &arena,
            dict_hooks_test_access::make(
                &dict, /*classify=*/nullptr, member_fn, &fixpp_test_support::context_group_delim_fn,
                /*length_pair=*/nullptr, &fixpp_test_support::context_group_registered_fn)};
        ASSERT_TRUE(t.build_status().has_value());
        auto const slices = t.group_slices(453);
        EXPECT_EQ(slices.size(), 2U)
            << "with the store answering 0, the splitter must keep the membership-validated wire "
               "delimiter (448) and yield the two instances the frame carries — NOT decline, and "
               "NOT split on 0";
    }

    // ── And that is the SAME answer the explicitly-null construction gives ──
    // The two spellings produce the same delimiter and the same slices (the
    // callback is still invoked in the zero-answering arm, so they differ in
    // side effects, not in the split), which is exactly why
    // context_group_delim_fn.hpp warns against a zero-returning stub being
    // offered as "threaded".
    {
        std::pmr::monotonic_buffer_resource arena;
        OffsetTable t{
            *fv, &arena,
            dict_hooks_test_access::make(&dict, /*classify=*/nullptr, member_fn,
                                         /*group_delim=*/nullptr,
                                         /*length_pair=*/nullptr,
                                         &fixpp_test_support::context_group_registered_fn)};
        ASSERT_TRUE(t.build_status().has_value());
        EXPECT_EQ(t.group_slices(453).size(), 2U)
            << "an explicit null oracle and a zero-answering one must agree — the equivalence "
               "C-8.4 row 2 denied";
    }
}

// ── 093-inbound-frame-dispositions: the parse reserve (data-model E-3) ────────
//
// A new Parser::parse overload and a new OffsetTable constructor take a per-call
// `reserve_entries`: the entries vector is reserved once, up front, instead of growing.
// The table does not store it, so a copy re-parsed from config() (what a clone and a
// reify do) reserves nothing, and every pre-existing overload reserves nothing.
//
// The instrument logs every request the parse makes of its resource. During a parse
// (no lazy read) the only requests are the entries vector's, the overlay's and, on
// MSVC debug, a 16-byte container proxy per pmr container. An entries request is a
// whole number of 12-byte entries; an overlay request is 4 bytes times a power of two
// and a proxy is 16 bytes, neither of which is a multiple of 12. So "size % 12 == 0"
// selects exactly the entries requests.

namespace reserve {

struct Request {
    std::size_t bytes;
    std::size_t align;
    bool served;
};

class LoggingResource final : public std::pmr::memory_resource {
public:
    explicit LoggingResource(std::pmr::memory_resource* upstream) noexcept : upstream_{upstream} {}
    std::vector<Request> log;

    [[nodiscard]] std::vector<std::size_t> entries_requests() const {
        std::vector<std::size_t> out;
        for (auto const& r : log) {
            if (r.bytes % sizeof(OffsetTable::entry) == 0U) out.push_back(r.bytes);
        }
        return out;
    }

private:
    void* do_allocate(std::size_t bytes, std::size_t align) override {
        log.push_back({.bytes = bytes, .align = align, .served = false});
        void* p = upstream_->allocate(bytes, align);
        log.back().served = true;
        return p;
    }
    void do_deallocate(void* p, std::size_t bytes, std::size_t align) override {
        upstream_->deallocate(p, bytes, align);
    }
    [[nodiscard]] bool do_is_equal(std::pmr::memory_resource const& o) const noexcept override {
        return this == &o;
    }
    std::pmr::memory_resource* upstream_;
};

// A frame of 35, 34 and `n` × "1=x": n + 5 fields with 8, 9 and 10.
std::vector<std::byte> frame_with(std::size_t n) {
    std::string body =
        "35=D\x01"
        "34=1\x01";
    for (std::size_t i = 0; i < n; ++i) body += "1=x\x01";
    return make_raw_frame(body);
}

constexpr std::size_t kFieldsBeyondFiller = 5;  // 8, 9, 35, 34, 10
constexpr std::size_t kEntry = sizeof(OffsetTable::entry);

}  // namespace reserve

TEST(WireOffsetTableReserve, ParserOverloadReservesTheEntriesOnceUpFront) {
    auto buf = reserve::frame_with(100);
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    std::pmr::monotonic_buffer_resource arena;
    reserve::LoggingResource log{&arena};
    std::size_t const fields = 100 + reserve::kFieldsBeyondFiller;
    std::size_t const want = fields + 7;  // above the field count: nothing regrows

    fixpp::wire::Parser<access_mode::Index> parser{};
    auto mv = parser.parse(*fv, &log, OffsetTable::Config{}, want);
    ASSERT_TRUE(mv.has_value());
    EXPECT_EQ(mv->offsets().size(), fields);
    EXPECT_EQ(log.entries_requests(), std::vector<std::size_t>{want * reserve::kEntry})
        << "one entries allocation, of exactly the reserve";
}

TEST(WireOffsetTableReserve, OffsetTableOverloadReservesTheEntriesOnceUpFront) {
    auto buf = reserve::frame_with(100);
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    std::pmr::monotonic_buffer_resource arena;
    reserve::LoggingResource log{&arena};
    std::size_t const want = 100 + reserve::kFieldsBeyondFiller;  // exactly the field count

    OffsetTable t{*fv, &log, OffsetTable::Config{}, dict_hooks::none(), want};
    ASSERT_TRUE(t.build_status().has_value());
    EXPECT_EQ(t.size(), want);
    EXPECT_EQ(log.entries_requests(), std::vector<std::size_t>{want * reserve::kEntry});
}

// Every pre-existing overload grows from one entry, as before 093: its first entries
// request is a single entry, and more than one entries request follows.
TEST(WireOffsetTableReserve, EveryExistingOverloadReservesNothing) {
    auto buf = reserve::frame_with(100);
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    auto expect_grows = [](reserve::LoggingResource const& log, const char* overload) {
        auto const e = log.entries_requests();
        ASSERT_GT(e.size(), 1U) << overload << ": the entries grew from a single entry";
        EXPECT_EQ(e.front(), reserve::kEntry) << overload << ": the first entries request";
    };
    fixpp::wire::Parser<access_mode::Index> parser{};
    {
        std::pmr::monotonic_buffer_resource arena;
        reserve::LoggingResource log{&arena};
        auto mv = parser.parse(*fv, &log);
        ASSERT_TRUE(mv.has_value());
        expect_grows(log, "Parser::parse(frame, mr)");
    }
    {
        std::pmr::monotonic_buffer_resource arena;
        reserve::LoggingResource log{&arena};
        auto mv = parser.parse(*fv, &log, OffsetTable::Config{});
        ASSERT_TRUE(mv.has_value());
        expect_grows(log, "Parser::parse(frame, mr, cfg)");
    }
    {
        std::pmr::monotonic_buffer_resource arena;
        reserve::LoggingResource log{&arena};
        OffsetTable t{*fv, &log};
        ASSERT_TRUE(t.build_status().has_value());
        expect_grows(log, "OffsetTable(frame, mr)");
    }
    {
        std::pmr::monotonic_buffer_resource arena;
        reserve::LoggingResource log{&arena};
        OffsetTable t{*fv, &log, dict_hooks::none()};
        ASSERT_TRUE(t.build_status().has_value());
        expect_grows(log, "OffsetTable(frame, mr, hooks)");
    }
    {
        std::pmr::monotonic_buffer_resource arena;
        reserve::LoggingResource log{&arena};
        OffsetTable t{*fv, &log, OffsetTable::Config{}};
        ASSERT_TRUE(t.build_status().has_value());
        expect_grows(log, "OffsetTable(frame, mr, cfg)");
    }
    {
        std::pmr::monotonic_buffer_resource arena;
        reserve::LoggingResource log{&arena};
        OffsetTable t{*fv, &log, OffsetTable::Config{}, dict_hooks::none()};
        ASSERT_TRUE(t.build_status().has_value());
        expect_grows(log, "OffsetTable(frame, mr, cfg, hooks)");
    }
}

// The reserve is not stored: config() carries only the caps, and a copy re-parsed from
// it (the call a clone and a reify make: src/capi/message_write.cpp and
// src/dictionary/reify.cpp parse with `view.offsets().config()`) grows from one entry.
TEST(WireOffsetTableReserve, TheReserveIsNotStoredSoACopyReparsedFromConfigReservesNothing) {
    static_assert(sizeof(OffsetTable::Config) == 2 * sizeof(std::size_t),
                  "Config holds the two caps and nothing else; a reserve field would be copied "
                  "into every clone and reify");
    auto buf = reserve::frame_with(100);
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    OffsetTable::Config const cfg{.max_offset_entries = 1000, .max_group_entries_per_instance = 77};
    fixpp::wire::Parser<access_mode::Index> parser{};

    std::pmr::monotonic_buffer_resource arena;
    auto mv = parser.parse(*fv, &arena, cfg, 500);
    ASSERT_TRUE(mv.has_value());
    auto const copied = mv->offsets().config();
    EXPECT_EQ(copied.max_offset_entries, cfg.max_offset_entries);
    EXPECT_EQ(copied.max_group_entries_per_instance, cfg.max_group_entries_per_instance);

    std::pmr::monotonic_buffer_resource copy_arena;
    reserve::LoggingResource log{&copy_arena};
    auto copy = parser.parse(*fv, &log, copied);
    ASSERT_TRUE(copy.has_value());
    auto const e = log.entries_requests();
    ASSERT_FALSE(e.empty());
    EXPECT_EQ(e.front(), reserve::kEntry) << "the re-parse grows from one entry";
}

// E-3: a reserve above cfg.max_offset_entries reserves at most that many entries.
TEST(WireOffsetTableReserve, AReserveAboveTheEntryCapIsClampedToTheCap) {
    auto buf = reserve::frame_with(10);
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    std::pmr::monotonic_buffer_resource arena;
    reserve::LoggingResource log{&arena};
    OffsetTable::Config const cfg{.max_offset_entries = 50};

    fixpp::wire::Parser<access_mode::Index> parser{};
    auto mv = parser.parse(*fv, &log, cfg, 100000);
    ASSERT_TRUE(mv.has_value());
    EXPECT_EQ(log.entries_requests(), std::vector<std::size_t>{50 * reserve::kEntry});
}

// E-3: a reserve the resource cannot serve takes build's bad_alloc catch to
// out_of_memory; nothing escapes. The resource is a monotonic buffer over a null
// upstream, large enough for whatever the parse draws before the reserve (nothing on
// most lanes; MSVC debug's container proxies, drawn at construction outside build's
// catch) and too small for the reserve. The log shows the one refused request is the
// reserve's; on MSVC debug the view's later container proxies are still served.
TEST(WireOffsetTableReserve, AReserveTheResourceCannotServeReportsOutOfMemory) {
    auto buf = reserve::frame_with(10);
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value());
    constexpr std::size_t kReserve = 1000;
    std::vector<std::byte> block(512);
    static_assert(kReserve * reserve::kEntry > 512);
    std::pmr::monotonic_buffer_resource bounded{block.data(), block.size(),
                                                std::pmr::null_memory_resource()};
    reserve::LoggingResource log{&bounded};

    fixpp::wire::Parser<access_mode::Index> parser{};
    auto mv = parser.parse(*fv, &log, OffsetTable::Config{}, kReserve);
    ASSERT_FALSE(mv.has_value());
    EXPECT_EQ(mv.error(), error::out_of_memory);
    std::vector<std::size_t> refused;
    for (auto const& r : log.log) {
        if (!r.served) refused.push_back(r.bytes);
    }
    EXPECT_EQ(refused, std::vector<std::size_t>{kReserve * reserve::kEntry})
        << "exactly one request was refused, and it is the reserve";
}

}  // namespace
