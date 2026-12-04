// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/wire/test_w2_validator_group_registration.cpp — W2 (fixpp#666, D-666-1): the validator's
// Step-3 group walk asks the read's resolver, `table_view::wire_group_resolve`, for registration
// and the definition at every level (design note .specify/665-736-group-context.md §5.3, §5.5
// items 1, 2, 3 and 6; the cell ledger §11.2 classes each cell and names its base). D-666-2, the
// wrong-level ending (§5.4): §5.5 items 4, 5 and 9.
//
// Each cell builds a custom table (an inline builder call, or
// tests/support/divergent_dicts_100.hpp's dictionary text), parses one frame with that table and
// validates it with a validator holding the same table. A cell that also names the read asks
// `OffsetTable::group_slices_status` on the parsed view, so the validator's verdict and the read's
// answer come from one frame.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fixpp/core/error.hpp>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/load_any.hpp>
#include <fixpp/dict/orchestra_loader.hpp>
#include <fixpp/dict/table_view.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <fixpp/wire/offset_table.hpp>
#include <fixpp/wire/parser.hpp>
#include <fixpp/wire/reject_reason_map.hpp>
#include <fixpp/wire/validator.hpp>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <memory>
#include <memory_resource>
#include <optional>
#include <ostream>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/divergent_dicts_100.hpp"
#include "support/frame_view_factory.hpp"
#include "support/table_view_test_access.hpp"

namespace {

namespace dd = fixpp::dict;
namespace div = fixpp::test100::div;
using fixpp::core::error;
using fixpp::wire::access_mode;
using fixpp::wire::dictionary_driven_validator;
using fixpp::wire::group_read_status;
using fixpp::wire::Parser;

// A frame's own bytes, its BodyLength and CheckSum computed.
std::vector<std::byte> wire(std::string const& body) {
    std::string const pre =
        "8=FIX.4.4\x01"
        "9=" +
        std::to_string(body.size()) + "\x01" + body;
    unsigned sum = 0;
    for (unsigned char const c : pre) {
        sum += c;
    }
    std::string chk = std::to_string(sum % 256U);
    chk.insert(0, 3 - chk.size(), '0');
    std::string const full = pre + "10=" + chk + "\x01";
    std::vector<std::byte> out(full.size());
    std::memcpy(out.data(), full.data(), full.size());
    return out;
}

struct Verdict {
    bool ok = false;
    std::optional<error> err;
    std::uint16_t ref_tag = 0;
    friend bool operator==(Verdict const&, Verdict const&) = default;
};
std::ostream& operator<<(std::ostream& os, Verdict const& v) {
    os << (v.ok ? "pass" : "reject") << " ref_tag=" << v.ref_tag;
    if (v.err) {
        os << " err=" << static_cast<int>(*v.err);
    }
    return os;
}
constexpr Verdict kPass{.ok = true, .err = std::nullopt, .ref_tag = 0};

// What the read answers for one count tag at the frame's root.
struct ReadAnswer {
    bool parsed = false;
    group_read_status status = group_read_status::ok;
    bool is_group = false;
    std::size_t instances = 0;
};

// Parses `body` with `tv`, validates it with a validator holding `tv`, and asks the read for
// `read_tag` at the root of the same view (0: no read). With `nested`, the read is also asked for
// `nested_tag` inside the first instance of `read_tag`, in that instance's own context.
std::pair<Verdict, ReadAnswer> run(dd::table_view const& tv, std::string const& body,
                                   std::uint16_t read_tag = 0, std::uint16_t nested_tag = 0,
                                   ReadAnswer* nested = nullptr) {
    dictionary_driven_validator const v{tv};
    std::vector<std::byte> const buf = wire(body);
    std::array<std::byte, 16384> stack{};
    std::pmr::monotonic_buffer_resource arena{stack.data(), stack.size(),
                                              std::pmr::null_memory_resource()};
    auto fv = fixpp::wire::test::make_frame_view(buf);
    EXPECT_TRUE(fv.has_value()) << "setup: the frame view";
    Verdict out;
    ReadAnswer read;
    if (!fv.has_value()) {
        return {out, read};
    }
    Parser<access_mode::Index> parser{v.table()};
    auto mv = parser.parse(*fv, &arena);
    EXPECT_TRUE(mv.has_value()) << "setup: the parse";
    if (!mv.has_value()) {
        return {out, read};
    }
    auto const r = v.validate(*mv, &arena, &out.ref_tag);
    out.ok = r.has_value();
    if (!r) {
        out.err = r.error();
    }
    if (read_tag != 0) {
        auto const g = mv->offsets().group_slices_status(read_tag);
        read = ReadAnswer{.parsed = true,
                          .status = g.status,
                          .is_group = g.is_group,
                          .instances = g.slices.size()};
        if (nested != nullptr && !g.slices.empty()) {
            auto const n =
                mv->offsets().nested_group_slices(g.slices[0].data, g.slices[0].len, nested_tag,
                                                  mv->offsets().group_context_for(read_tag));
            *nested = ReadAnswer{.parsed = true,
                                 .status = n.status,
                                 .is_group = n.is_group,
                                 .instances = n.slices.size()};
        }
    }
    return {out, read};
}

// The framing fields (8, 9 in the header, 10 in the trailer), so Step 1 admits a whole frame.
std::string const kXmlFramingHeader = div::xfield("BeginString") + div::xfield("BodyLength");
std::string const kXmlFramingTrailer = div::xfield("CheckSum");
std::string const kOrchFramingHeader = div::ofield(8) + div::ofield(9);
std::string const kOrchFramingTrailer = div::ofield(10);

dd::Dictionary load_xml(std::string const& xml) {
    return dd::XmlLoader{}.load_from_string(xml, std::pmr::get_default_resource());
}
dd::Dictionary load_orch(std::string const& xml) {
    return dd::OrchestraLoader{}.load_from_string(xml, std::pmr::get_default_resource());
}

// ── §5.5 item 1: root scalar reuse ───────────────────────────────────────────────────────────────
// kScalarReuseXml's V2 (tests/dictionary/loader_disposition_test.cpp), restated: V1 declares
// NoGood(600) as a group with FieldA(610); V2 declares 600 as a scalar at its root.
TEST(W2ValidatorGroupRegistration, Item1_RootScalarReuse_PassesAsTheReadAnswers) {
    auto const d =
        load_xml(div::xml_dict({{600, "NoGood", "NUMINGROUP"}, {610, "FieldA", "STRING"}},
                               kXmlFramingHeader, kXmlFramingTrailer,
                               div::xmsg("V1", div::xgroup("NoGood", div::xfield("FieldA"))) +
                                   div::xmsg("V2", div::xfield("NoGood"))));
    auto const tv = d.as_table_view();
    auto const [verdict, read] = run(tv,
                                     "35=V2\x01"
                                     "600=2\x01",
                                     600);
    EXPECT_EQ(verdict, kPass) << "600 is a root scalar of V2";
    ASSERT_TRUE(read.parsed);
    EXPECT_EQ(read.status, group_read_status::ok);
    EXPECT_FALSE(read.is_group) << "the read answers 600 at V2's root as not a group";
}

// R-W2-43 (g), R-W2-44 (3): the loader-built store holds no tag its own message registers as a root
// group, since the validator asks the resolver first. V1 declares 600 as a root group; V2 as a root
// scalar; V3 as a root scalar and as a group nested in 601, whose record is not at the root, so 600
// stays a root scalar of V3 and is a plain field at V3's root.
TEST(W2ValidatorGroupRegistration, Item1_RootScalarStore_OmitsTheMessagesOwnRootGroups) {
    auto const d = load_xml(div::xml_dict(
        {{600, "NoGood", "NUMINGROUP"},
         {601, "NoP", "NUMINGROUP"},
         {610, "FieldA", "STRING"},
         {611, "FieldP", "STRING"}},
        kXmlFramingHeader, kXmlFramingTrailer,
        div::xmsg("V1", div::xgroup("NoGood", div::xfield("FieldA"))) +
            div::xmsg("V2", div::xfield("NoGood")) +
            div::xmsg("V3",
                      div::xfield("NoGood") +
                          div::xgroup("NoP", div::xfield("FieldP") +
                                                 div::xgroup("NoGood", div::xfield("FieldA"))))));
    auto const tv = d.as_table_view();
    ASSERT_TRUE(tv.wire_group_resolve("V1", {}, 600).registered) << "premise: V1's root group";
    EXPECT_FALSE(tv.is_root_scalar("V1", 600)) << "V1's own root group";
    EXPECT_FALSE(tv.is_root_scalar("V3", 601)) << "V3's own root group";
    EXPECT_TRUE(tv.is_root_scalar("V2", 600)) << "a root scalar of V2";
    std::vector<std::uint16_t> const under_601{601};
    ASSERT_TRUE(tv.wire_group_resolve("V3", under_601, 600).registered)
        << "premise: V3 nests the group 600 in 601";
    EXPECT_TRUE(tv.is_root_scalar("V3", 600)) << "a root scalar of V3 beside the nested group";
    EXPECT_EQ(run(tv,
                  "35=V1\x01"
                  "600=1\x01"
                  "610=x\x01")
                  .first,
              kPass)
        << "V1's root group is walked as a group";
    EXPECT_EQ(run(tv,
                  "35=V3\x01"
                  "600=2\x01"
                  "601=1\x01"
                  "611=x\x01"
                  "600=1\x01"
                  "610=x\x01")
                  .first,
              kPass)
        << "600 at V3's root is a plain field; inside 601 it is a group";
}

// ── §5.5 item 2: nested scalar reuse (census seed seed_lvl.xml's message B; its Orchestra twin
// seed_orch_lvl.xml) ─────────────────────────────────────────────────────────────────────────────
// A declares NoG(600) as a group {G1(610)}; B declares 600 as a root scalar and group NoH(601)
// {H1(611), 600 as a plain member}. The frame carries 600=2 inside an NoH instance only.
std::vector<div::xf> const kLvlFields{{600, "NoG", "NUMINGROUP"},
                                      {601, "NoH", "NUMINGROUP"},
                                      {610, "G1", "STRING"},
                                      {611, "H1", "STRING"}};
std::string const kLvlFrame =
    "35=B\x01"
    "601=1\x01"
    "611=x\x01"
    "600=2\x01";

// Both halves of fixpp#666's comparison, from one frame: the validator takes 600 as a plain field
// inside NoH's instance, and the read answers "not a group" for it in the same instance.
void expect_600_plain_in_noh(dd::table_view const& tv) {
    ReadAnswer nested;
    auto const [verdict, outer] = run(tv, kLvlFrame, 601, 600, &nested);
    EXPECT_EQ(verdict, kPass) << "600 is a plain member of NoH in B";
    ASSERT_TRUE(outer.parsed);
    EXPECT_EQ(outer.status, group_read_status::ok);
    EXPECT_TRUE(outer.is_group);
    EXPECT_EQ(outer.instances, 1U);
    ASSERT_TRUE(nested.parsed) << "the read was asked for 600 inside NoH's instance";
    EXPECT_EQ(nested.status, group_read_status::ok);
    EXPECT_FALSE(nested.is_group) << "the read answers 600 as a plain field there";
    EXPECT_EQ(nested.instances, 0U);
    EXPECT_EQ(verdict == kPass, !nested.is_group) << "the validator and the read disagree on 600";
}

TEST(W2ValidatorGroupRegistration, Item2_NestedScalarReuse_PassesXml) {
    auto const d = load_xml(div::xml_dict(
        kLvlFields, kXmlFramingHeader, kXmlFramingTrailer,
        div::xmsg("A", div::xgroup("NoG", div::xfield("G1"))) +
            div::xmsg("B", div::xfield("NoG") +
                               div::xgroup("NoH", div::xfield("H1") + div::xfield("NoG")))));
    expect_600_plain_in_noh(d.as_table_view());
}
TEST(W2ValidatorGroupRegistration, Item2_NestedScalarReuse_PassesOrchestra) {
    auto const d = load_orch(
        div::orch_dict(div::orch_types(kLvlFields), kOrchFramingHeader, kOrchFramingTrailer, "",
                       div::ogroup(2600, 600, div::ofield(610)) +
                           div::ogroup(2601, 601, div::ofield(611) + div::ofield(600)),
                       div::omsg("A", div::ogroupref(2600)) +
                           div::omsg("B", div::ofield(600) + div::ogroupref(2601))));
    expect_600_plain_in_noh(d.as_table_view());
}

// ── §5.5 item 3: a definition that differs from the bare one ─────────────────────────────────────
// The resolver and the base's context lookup differ only where group_ctx_ has no key for the count
// tag at that level and a record does: the context overloads then answer from the bare store. A
// loaded dictionary registers every capture's key in group_ctx_ (W2 D-665-1), so these tables are
// built by hand: (C)'s condition of tests/capi/test_100_section_divergent.cpp for the
// per-occurrence record, and its section-record twin.
dd::table_view hand_built_occurrence_record() {
    std::vector<std::uint16_t> const under_noa{601};
    dd::table_view_builder b;
    for (std::uint16_t const t :
         std::initializer_list<std::uint16_t>{8, 9, 10, 35, 58, 601, 603, 640, 641, 642, 643}) {
        b.add_valid("M", t);
    }
    b.set_group_first(603, 640)
        .add_group_member(603, 641)
        .set_group_first_ctx("M", under_noa, 603, 640)
        .add_group_member_ctx("M", under_noa, 603, 641)
        .add_occurrence_group(
            "M", {}, 603,
            dd::group_record{.delimiter = 642, .members = {642, 643}, .required = {}});
    return std::move(b).build();
}
dd::table_view hand_built_section_record() {
    dd::table_view_builder b;
    for (std::uint16_t const t :
         std::initializer_list<std::uint16_t>{8, 9, 10, 35, 58, 630, 631, 632, 633, 634}) {
        b.add_valid("M", t);
    }
    b.set_group_first(630, 631).add_group_member(630, 632).add_section_group(
        {}, 630, dd::group_record{.delimiter = 633, .members = {633, 634}, .required = {}});
    return std::move(b).build();
}
TEST(W2ValidatorGroupRegistration, Item3_OccurrenceRecordDefinition_AcceptedAsTheReadSplitsIt) {
    auto const tv = hand_built_occurrence_record();
    ASSERT_FALSE(tv.group_first_field_exact("M", {}, 603).has_value())
        << "premise: M has no group_ctx_ key for 603 at the root";
    ASSERT_EQ(tv.group_first_field(603), 640) << "premise: the bare delimiter differs";
    auto const [verdict, read] = run(tv,
                                     "35=M\x01"
                                     "603=2\x01"
                                     "642=a\x01"
                                     "643=b\x01"
                                     "642=c\x01"
                                     "643=d\x01"
                                     "58=t\x01",
                                     603);
    EXPECT_EQ(verdict, kPass) << "a frame valid under the occurrence record's definition";
    ASSERT_TRUE(read.parsed);
    EXPECT_TRUE(read.is_group);
    EXPECT_EQ(read.instances, 2U) << "the read splits 603 by the record's delimiter";
}
TEST(W2ValidatorGroupRegistration, Item3_SectionRecordDefinition_AcceptedAsTheReadSplitsIt) {
    auto const tv = hand_built_section_record();
    ASSERT_FALSE(tv.group_first_field_exact("M", {}, 630).has_value())
        << "premise: M has no group_ctx_ key for 630 at the root";
    ASSERT_EQ(tv.group_first_field(630), 631) << "premise: the bare delimiter differs";
    auto const [verdict, read] = run(tv,
                                     "35=M\x01"
                                     "630=1\x01"
                                     "633=a\x01"
                                     "634=b\x01"
                                     "58=t\x01",
                                     630);
    EXPECT_EQ(verdict, kPass) << "a frame valid under the section record's definition";
    ASSERT_TRUE(read.parsed);
    EXPECT_TRUE(read.is_group);
    EXPECT_EQ(read.instances, 1U) << "the read splits 630 by the section record's delimiter";
}

// §5.5 item 3 as the note first wrote it: research D9's (A)
// (tests/support/divergent_dicts_100.hpp's div_a_xml / div_a_orch, restated with the framing
// fields), NoB(603) nested under header groups NoA {X1, X2} and NoZ {Y1, Y2}, validated at its
// declared message M under the parent the bare store does not hold. Controls (the ledger's class):
// M's capture registers the key, so the base's context lookup already answers it.
std::string div_a_xml_framed() {
    return div::xml_dict(
        div::kDivFields,
        kXmlFramingHeader +
            div::xgroup("NoA", div::xfield("A1") +
                                   div::xgroup("NoB", div::xfield("X1") + div::xfield("X2"))) +
            div::xgroup("NoZ", div::xfield("Z1") +
                                   div::xgroup("NoB", div::xfield("Y1") + div::xfield("Y2"))),
        kXmlFramingTrailer, div::xmsg("M", div::xfield("Text")));
}
std::string div_a_orch_framed() {
    return div::orch_dict(div::orch_types(div::kDivFields),
                          kOrchFramingHeader + div::ogroupref(2601) + div::ogroupref(2606),
                          kOrchFramingTrailer, "",
                          div::ogroup(2601, 601, div::ofield(602) + div::ogroupref(2701)) +
                              div::ogroup(2606, 606, div::ofield(607) + div::ogroupref(2702)) +
                              div::ogroup(2701, 603, div::ofield(610) + div::ofield(611)) +
                              div::ogroup(2702, 603, div::ofield(9120) + div::ofield(9121)),
                          div::omsg("M", div::ofield(58)));
}
void run_div_a_at_m(dd::Dictionary const& d, char const* loader) {
    auto const tv = d.as_table_view();
    std::vector<std::uint16_t> const under_noz{606};
    ASSERT_EQ(tv.group_first_field_exact("M", under_noz, 603), std::optional<std::uint16_t>{9120})
        << loader << ": M's group_ctx_ key for NoB under NoZ";
    ASSERT_NE(tv.group_first_field(603), 9120) << loader << ": the bare delimiter differs";
    EXPECT_EQ(run(tv,
                  "35=M\x01"
                  "606=1\x01"
                  "607=z\x01"
                  "603=2\x01"
                  "9120=a\x01"
                  "9121=b\x01"
                  "9120=c\x01"
                  "9121=d\x01"
                  "58=t\x01")
                  .first,
              kPass)
        << loader << ": NoB under NoZ at its own definition";
}
TEST(W2ValidatorGroupRegistration, Item3_Control_DivergentAHeaderGroupAtDeclaredMessageXml) {
    run_div_a_at_m(load_xml(div_a_xml_framed()), "XML");
}
TEST(W2ValidatorGroupRegistration, Item3_Control_DivergentAHeaderGroupAtDeclaredMessageOrchestra) {
    run_div_a_at_m(load_orch(div_a_orch_framed()), "Orchestra");
}

// ── §5.5 item 6: a registered answer with an empty definition ────────────────────────────────────
// A table built through the record methods only: 603 has a record and neither group_bit nor
// ctx_key_bit, so the resolver registers it and names no definition, and the read answers
// "present, zero instances". The validator agrees: the count field is consumed, whatever the count.
dd::table_view hand_built_record_only() {
    dd::table_view_builder b;
    for (std::uint16_t const t : std::initializer_list<std::uint16_t>{8, 9, 10, 35, 58, 603}) {
        b.add_valid("M", t);
    }
    b.add_occurrence_group("M", {}, 603,
                           dd::group_record{.delimiter = 610, .members = {610}, .required = {}});
    return std::move(b).build();
}
TEST(W2ValidatorGroupRegistration, Item6_ResolverRegistersARecordWithAnEmptyDefinition) {
    auto const tv = hand_built_record_only();
    ASSERT_FALSE(dd::table_view_test_access::group_bit(tv, 603)) << "premise: no group_bit";
    ASSERT_FALSE(dd::table_view_test_access::ctx_key_bit(tv, 603)) << "premise: no ctx_key_bit";
    auto const r = tv.wire_group_resolve("M", {}, 603);
    EXPECT_TRUE(r.registered) << "the record registers 603 at M's root";
    EXPECT_EQ(r.delimiter, 0);
    EXPECT_TRUE(r.members.empty());
}
TEST(W2ValidatorGroupRegistration, Item6_EmptyDefinitionConsumesTheCountFieldOnly) {
    auto const tv = hand_built_record_only();
    for (char const* count : {"1", "0"}) {
        auto const [verdict, read] = run(tv,
                                         std::string{"35=M\x01"
                                                     "603="} +
                                             count +
                                             "\x01"
                                             "58=t\x01",
                                         603);
        EXPECT_EQ(verdict, kPass) << "603=" << count;
        ASSERT_TRUE(read.parsed);
        EXPECT_EQ(read.status, group_read_status::ok) << "603=" << count;
        EXPECT_TRUE(read.is_group) << "603=" << count << ": the read answers present";
        EXPECT_EQ(read.instances, 0U) << "603=" << count << ": with zero instances";
    }
}

// A record that names a delimiter and no member, where 603 has its group_bit: the definition has
// no member, so the read answers "present, zero instances" and the validator consumes the count
// field only, whatever the record's delimiter.
TEST(W2ValidatorGroupRegistration, Item6_DelimiterWithoutMembersConsumesTheCountFieldOnly) {
    dd::table_view_builder b;
    for (std::uint16_t const t : std::initializer_list<std::uint16_t>{8, 9, 10, 35, 603, 642}) {
        b.add_valid("M", t);
    }
    b.set_group_first(603, 640)
        .set_group_first_ctx("Z", {}, 603, 640)
        .add_occurrence_group("M", {}, 603,
                              dd::group_record{.delimiter = 642, .members = {}, .required = {}});
    auto const tv = std::move(b).build();
    auto const def = tv.wire_group_resolve("M", {}, 603);
    ASSERT_TRUE(def.registered);
    ASSERT_EQ(def.delimiter, 642);
    ASSERT_TRUE(def.members.empty());
    auto const [verdict, read] = run(tv,
                                     "35=M\x01"
                                     "603=2\x01"
                                     "642=a\x01",
                                     603);
    EXPECT_EQ(verdict, kPass);
    ASSERT_TRUE(read.parsed);
    EXPECT_TRUE(read.is_group) << "the read answers present";
    EXPECT_EQ(read.instances, 0U) << "with zero instances";
}

// ── A registered definition with members and no delimiter (R-W2-57) ──────────────────────────────
// The public builder reaches it by registering members and no first field (B-384-2), bare or by
// context. With no delimiter there is no instance rule to check, so the validator consumes the
// count field only. The read keeps the membership-validated wire delimiter and splits the
// instances: the two differ in structure here, and agree that the frame is well formed.
struct MemberOnly {
    char const* name;
    bool by_context;
};
constexpr std::array<MemberOnly, 2> kMemberOnly{
    {{.name = "bare", .by_context = false}, {.name = "by context", .by_context = true}}};

// 453's members {448, 447} at `path` of D, with no first field.
void add_member_only_453(dd::table_view_builder& b, MemberOnly form,
                         std::vector<std::uint16_t> const& path) {
    for (std::uint16_t const m : std::initializer_list<std::uint16_t>{448, 447}) {
        if (form.by_context) {
            b.add_group_member_ctx("D", path, 453, m);
        } else {
            b.add_group_member(453, m);
        }
    }
}
dd::table_view_builder d_with_453_fields() {
    dd::table_view_builder b;
    for (std::uint16_t const t :
         std::initializer_list<std::uint16_t>{8, 9, 10, 35, 34, 453, 448, 447, 600, 610}) {
        b.add_valid("D", t);
    }
    return b;
}
std::string const kTwoInstancesOf453 =
    "453=2\x01"
    "448=PA\x01"
    "447=D\x01"
    "448=PB\x01"
    "447=E\x01";

TEST(W2ValidatorGroupRegistration, MembersWithoutADelimiter_AtTheRoot_CountFieldOnly) {
    for (MemberOnly const form : kMemberOnly) {
        SCOPED_TRACE(form.name);
        auto b = d_with_453_fields();
        add_member_only_453(b, form, {});
        auto const tv = std::move(b).build();
        auto const def = tv.wire_group_resolve("D", {}, 453);
        ASSERT_TRUE(def.registered) << "shape: 453 is registered at D's root";
        ASSERT_EQ(def.delimiter, 0) << "shape: with no delimiter";
        ASSERT_FALSE(def.members.empty()) << "shape: and with members";
        auto const [verdict, read] = run(tv,
                                         "35=D\x01"
                                         "34=1\x01" +
                                             kTwoInstancesOf453,
                                         453);
        EXPECT_EQ(verdict, kPass);
        ASSERT_TRUE(read.parsed);
        EXPECT_EQ(read.status, group_read_status::ok);
        EXPECT_TRUE(read.is_group);
        EXPECT_EQ(read.instances, 2U) << "the read splits on the wire delimiter 448";
    }
}

// The nested twin: 600 is a normal group (delimiter 610) whose members hold 453's count tag and
// fields, so the frame stays in 600's instance after 453, and 600's own count is still checked.
TEST(W2ValidatorGroupRegistration, MembersWithoutADelimiter_Nested_CountFieldOnly) {
    std::vector<std::uint16_t> const under_600{600};
    for (MemberOnly const form : kMemberOnly) {
        SCOPED_TRACE(form.name);
        auto b = d_with_453_fields();
        b.set_group_first(600, 610)
            .add_group_member(600, 453)
            .add_group_member(600, 448)
            .add_group_member(600, 447);
        add_member_only_453(b, form, under_600);
        auto const tv = std::move(b).build();
        auto const def = tv.wire_group_resolve("D", under_600, 453);
        ASSERT_TRUE(def.registered) << "shape: 453 is registered under [600]";
        ASSERT_EQ(def.delimiter, 0) << "shape: with no delimiter";
        ASSERT_FALSE(def.members.empty()) << "shape: and with members";
        auto const body = [](char const* count) {
            return std::string{
                       "35=D\x01"
                       "600="} +
                   count +
                   "\x01"
                   "610=x\x01" +
                   kTwoInstancesOf453 + "610=y\x01";
        };
        ReadAnswer nested;
        auto const [verdict, read] = run(tv, body("2"), 600, 453, &nested);
        EXPECT_EQ(verdict, kPass);
        EXPECT_EQ(read.instances, 2U);
        ASSERT_TRUE(nested.parsed);
        EXPECT_TRUE(nested.is_group);
        EXPECT_EQ(nested.instances, 2U) << "the read splits 453 inside 600's first instance";
        EXPECT_EQ(run(tv, body("3")).first,
                  (Verdict{.ok = false, .err = error::wire_required_field_missing, .ref_tag = 610}))
            << "control: 600's own count is checked past the 453 it holds";
    }
}

// Control: the same members with a first field keep the instance rules.
TEST(W2ValidatorGroupRegistration, MembersWithADelimiter_WrongFirstTagRefused) {
    auto b = d_with_453_fields();
    b.set_group_first(453, 448).add_group_member(453, 447);
    auto const tv = std::move(b).build();
    EXPECT_EQ(run(tv,
                  "35=D\x01"
                  "34=1\x01" +
                      kTwoInstancesOf453)
                  .first,
              kPass);
    EXPECT_EQ(run(tv,
                  "35=D\x01"
                  "34=1\x01"
                  "453=1\x01"
                  "447=D\x01"
                  "448=PA\x01")
                  .first,
              (Verdict{.ok = false, .err = error::wire_required_field_missing, .ref_tag = 448}));
}

// ── D-665-1's definitions in the validator (R-W2-59): one tag a message declares at more than one
// place ──────────────────────────────────────────────────────────────────────────────────────────
// Two instances of group `no`, each `first` then `last`.
std::string two_of(int no, int first, int last) {
    std::string const pair = std::to_string(first) + "=a\x01" + std::to_string(last) + "=b\x01";
    return std::to_string(no) + "=2\x01" + pair + pair;
}

// U: NoN(600) {Y, Z} and NoM(601) {W, Z} share Z(613). R: NoRA(620) {RA, H} shares H(50) with the
// header, NoRB(622) {RB, X} shares X(624) with the body's root, which declares X after the group.
// S: NoA(606) and NoB(607) share nothing. Both groups of a pair are asserted, so the cell does not
// depend on which place a per-tag store keeps.
TEST(W2ValidatorGroupRegistration, SharedMember_EachGroupAtItsOwnDefinition) {
    std::string const h = kXmlFramingHeader + div::xfield("H");
    auto const d = load_xml(div::xml_dict(
        {{50, "H", "STRING"},
         {600, "NoN", "NUMINGROUP"},
         {601, "NoM", "NUMINGROUP"},
         {610, "Y", "STRING"},
         {611, "W", "STRING"},
         {613, "Z", "STRING"},
         {606, "NoA", "NUMINGROUP"},
         {615, "AX", "STRING"},
         {616, "AZ", "STRING"},
         {607, "NoB", "NUMINGROUP"},
         {617, "BX", "STRING"},
         {618, "BZ", "STRING"},
         {620, "NoRA", "NUMINGROUP"},
         {621, "RA", "STRING"},
         {622, "NoRB", "NUMINGROUP"},
         {623, "RB", "STRING"},
         {624, "X", "STRING"}},
        h, kXmlFramingTrailer,
        div::xmsg("U", div::xgroup("NoN", div::xfield("Y") + div::xfield("Z")) +
                           div::xgroup("NoM", div::xfield("W") + div::xfield("Z"))) +
            div::xmsg("R", div::xgroup("NoRA", div::xfield("RA") + div::xfield("H")) +
                               div::xgroup("NoRB", div::xfield("RB") + div::xfield("X")) +
                               div::xfield("X")) +
            div::xmsg("S", div::xgroup("NoA", div::xfield("AX") + div::xfield("AZ")) +
                               div::xgroup("NoB", div::xfield("BX") + div::xfield("BZ")))));
    auto const tv = d.as_table_view();
    struct arm {
        char const* msg_type;
        std::uint16_t no;
        int first;
        int last;
    };
    for (arm const& a : {arm{.msg_type = "U", .no = 600, .first = 610, .last = 613},
                         arm{.msg_type = "U", .no = 601, .first = 611, .last = 613},
                         arm{.msg_type = "R", .no = 620, .first = 621, .last = 50},
                         arm{.msg_type = "R", .no = 622, .first = 623, .last = 624},
                         arm{.msg_type = "S", .no = 606, .first = 615, .last = 616},
                         arm{.msg_type = "S", .no = 607, .first = 617, .last = 618}}) {
        auto const [verdict, read] =
            run(tv, std::string{"35="} + a.msg_type + "\x01" + two_of(a.no, a.first, a.last), a.no);
        EXPECT_EQ(verdict, kPass) << "35=" << a.msg_type << ", group " << a.no;
        EXPECT_EQ(read.instances, 2U) << "35=" << a.msg_type << ", group " << a.no;
    }
}

// M declares NoN(600) under two parents: {X, Y} in NoP1(605), {X, Z} in NoP2(608). An instance with
// the other parent's member ends at it, so the count is not met; the read splits it the same way.
TEST(W2ValidatorGroupRegistration, TwoOccurrences_TheOtherOccurrencesMemberEndsTheInstance) {
    auto const d = load_xml(div::xml_dict(
        {{600, "NoN", "NUMINGROUP"},
         {605, "NoP1", "NUMINGROUP"},
         {608, "NoP2", "NUMINGROUP"},
         {610, "X", "STRING"},
         {611, "Y", "STRING"},
         {612, "Z", "STRING"},
         {615, "P1", "STRING"},
         {618, "P2", "STRING"}},
        kXmlFramingHeader, kXmlFramingTrailer,
        div::xmsg(
            "M",
            div::xgroup("NoP1", div::xfield("P1") +
                                    div::xgroup("NoN", div::xfield("X") + div::xfield("Y"))) +
                div::xgroup("NoP2", div::xfield("P2") +
                                        div::xgroup("NoN", div::xfield("X") + div::xfield("Z"))))));
    auto const tv = d.as_table_view();
    struct arm {
        std::uint16_t parent;
        int parent_member;
        int own;
        int other;
    };
    for (arm const& a : {arm{.parent = 605, .parent_member = 615, .own = 611, .other = 612},
                         arm{.parent = 608, .parent_member = 618, .own = 612, .other = 611}}) {
        std::string const head = "35=M\x01" + std::to_string(a.parent) + "=1\x01" +
                                 std::to_string(a.parent_member) + "=p\x01";
        ReadAnswer nested;
        EXPECT_EQ(run(tv, head + two_of(600, 610, a.own), a.parent, 600, &nested).first, kPass)
            << "under " << a.parent << ", its own member";
        EXPECT_EQ(nested.instances, 2U) << "under " << a.parent << ", its own member";
        nested = {};
        EXPECT_EQ(run(tv, head + two_of(600, 610, a.other), a.parent, 600, &nested).first,
                  (Verdict{.ok = false, .err = error::wire_required_field_missing, .ref_tag = 610}))
            << "under " << a.parent << ", the other parent's member";
        EXPECT_EQ(nested.instances, 1U) << "under " << a.parent << ", the other parent's member";
    }
}

// The loader twin: an Orchestra repository whose component 1024 holds group NoB(603) {610}, and
// whose one message M references neither 1024 nor 1025 and declares 603 as a root scalar. The cell
// asserts the shape on the loaded table first (Step 1 admits 603 at M's root; 603 has neither
// group_bit nor ctx_key_bit; the section record exists), then the same validate() / read pair.
TEST(W2ValidatorGroupRegistration, Item6_LoaderTwin_SectionOnlyCountTagDeclaredAsARootScalar) {
    auto const d = load_orch(
        div::orch_dict(div::orch_types({{603, "NoB", "NUMINGROUP"}, {610, "X1", "STRING"}}),
                       div::ogroupref(2603), "", "", div::ogroup(2603, 603, div::ofield(610)),
                       "<fixr:message name='MM' msgType='M'><fixr:structure>" + div::ofield(8) +
                           div::ofield(9) + div::ofield(35) + div::ofield(603) + div::ofield(58) +
                           div::ofield(10) + "</fixr:structure></fixr:message>"));
    auto const tv = d.as_table_view();
    ASSERT_TRUE(tv.valid_tags_for("M").contains(603)) << "shape: Step 1 admits 603 at M's root";
    ASSERT_FALSE(dd::table_view_test_access::group_bit(tv, 603)) << "shape: no group_bit";
    ASSERT_FALSE(dd::table_view_test_access::ctx_key_bit(tv, 603)) << "shape: no ctx_key_bit";
    std::vector<std::uint16_t> const root{};
    ASSERT_TRUE(
        dd::table_view_test_access::section_records(tv).contains(dd::make_ctx_query({}, root, 603)))
        << "shape: the section record at the root";
    for (char const* count : {"1", "0"}) {
        auto const [verdict, read] = run(tv,
                                         std::string{"35=M\x01"
                                                     "603="} +
                                             count +
                                             "\x01"
                                             "58=t\x01",
                                         603);
        EXPECT_EQ(verdict, kPass) << "603=" << count;
        ASSERT_TRUE(read.parsed);
        EXPECT_TRUE(read.is_group) << "603=" << count << ": the read answers present";
        EXPECT_EQ(read.instances, 0U) << "603=" << count << ": with zero instances";
    }
}

// ── D-666-1's other two surfaces: the delimiter-position nested probe, and the required members a
// record holds
// ───────────────────────────────────────────────────────────────────────────────────── Group
// NoP(601) at M opens with 600, a count tag the bare store defines (delimiter 610) and a context
// key at another message registers, so arm 3 does not register 600 under [601] at M. The resolver
// answers 600 at the delimiter position as not a nested group, as the read does.
TEST(W2ValidatorGroupRegistration,
     DelimiterProbe_UnregisteredCountTagOpensTheInstanceAsAPlainField) {
    dd::table_view_builder b;
    for (std::uint16_t const t :
         std::initializer_list<std::uint16_t>{8, 9, 10, 35, 600, 601, 611}) {
        b.add_valid("M", t);
    }
    b.set_group_first(601, 600)
        .add_group_member(601, 611)
        .set_group_first(600, 610)
        .set_group_first_ctx("Z", {}, 600, 610);
    auto const tv = std::move(b).build();
    std::vector<std::uint16_t> const under_nop{601};
    ASSERT_TRUE(tv.wire_group_resolve("M", {}, 601).registered) << "premise: 601 at M's root";
    ASSERT_FALSE(tv.wire_group_resolve("M", under_nop, 600).registered)
        << "premise: 600 is not registered under [601] at M";
    ASSERT_NE(tv.group_first_field("M", under_nop, 600), 0)
        << "premise: the context overload's bare fallback would walk 600 as a group";
    EXPECT_EQ(run(tv,
                  "35=M\x01"
                  "601=1\x01"
                  "600=2\x01"
                  "611=x\x01")
                  .first,
              kPass)
        << "600 opens the NoP instance as its plain delimiter";
}

// A record's required members: the frame omits the one member the record requires, so the
// instance is refused naming that member.
TEST(W2ValidatorGroupRegistration, RequiredFromOccurrenceRecord_MissingMemberNamed) {
    std::vector<std::uint16_t> const under_noa{601};
    dd::table_view_builder b;
    for (std::uint16_t const t :
         std::initializer_list<std::uint16_t>{8, 9, 10, 35, 58, 601, 603, 640, 641, 642, 643}) {
        b.add_valid("M", t);
    }
    b.set_group_first(603, 640)
        .add_group_member(603, 641)
        .set_group_first_ctx("M", under_noa, 603, 640)
        .add_group_member_ctx("M", under_noa, 603, 641)
        .add_occurrence_group(
            "M", {}, 603,
            dd::group_record{.delimiter = 642, .members = {642, 643}, .required = {643}});
    auto const tv = std::move(b).build();
    EXPECT_EQ(run(tv,
                  "35=M\x01"
                  "603=1\x01"
                  "642=a\x01"
                  "58=t\x01")
                  .first,
              (Verdict{.ok = false, .err = error::wire_required_field_missing, .ref_tag = 643}));
}
TEST(W2ValidatorGroupRegistration, RequiredFromSectionRecord_MissingMemberNamed) {
    dd::table_view_builder b;
    for (std::uint16_t const t :
         std::initializer_list<std::uint16_t>{8, 9, 10, 35, 58, 630, 631, 632, 633, 634}) {
        b.add_valid("M", t);
    }
    b.set_group_first(630, 631).add_group_member(630, 632).add_section_group(
        {}, 630, dd::group_record{.delimiter = 633, .members = {633, 634}, .required = {634}});
    auto const tv = std::move(b).build();
    EXPECT_EQ(run(tv,
                  "35=M\x01"
                  "630=1\x01"
                  "633=a\x01"
                  "58=t\x01")
                  .first,
              (Verdict{.ok = false, .err = error::wire_required_field_missing, .ref_tag = 634}));
}

// ── §5.5 items 4, 5 and 9: D-666-2, the wrong-level ending ───────────────────────────────────────
// Shipped dictionaries are read from FIXPP_DICT_DATA_DIR. Frames carry the message's required
// fields, each with a value its type and enum domain accept, so Steps 1 and 2 pass and the verdict
// under test is Step 3's.

std::pmr::memory_resource* shipped_resource() {
    // Never destroyed, so it outlives every cached dictionary.
    static auto* const mr = new std::pmr::monotonic_buffer_resource;
    return mr;
}
dd::Dictionary const& shipped(char const* file) {
    static std::vector<std::pair<std::string, std::unique_ptr<dd::Dictionary const>>> cache;
    for (auto const& [name, d] : cache) {
        if (name == file) {
            return *d;
        }
    }
    cache.emplace_back(file,
                       std::make_unique<dd::Dictionary const>(dd::load_any(
                           std::filesystem::path{FIXPP_DICT_DATA_DIR} / file, shipped_resource())));
    return *cache.back().second;
}

// The shipped dictionaries the sweep loads: every .xml file under FIXPP_DICT_DATA_DIR
// (Item5_SweepCoversEveryShippedDictionary checks the list against the directory).
constexpr std::array<char const*, 10> kShippedFiles{
    "FIX40.xml", "FIX41.xml",    "FIX42.xml",    "FIX43.xml",  "FIX44.xml",
    "FIX50.xml", "FIX50SP1.xml", "FIX50SP2.xml", "FIXT11.xml", "orchestra/OrchestraFIXLatest.xml"};

// A value Step 1 accepts for 'tag' on 'tv': an enumerated field its first declared code ("0" for
// a count tag whose domain holds it); otherwise a count tag anywhere gets 0, so that it opens no
// instance, and any other field a value of its structural type.
std::string value_for(dd::Dictionary const& d, dd::table_view const& tv, std::uint16_t tag) {
    if (auto const codes = d.enum_values(tag); !codes.empty()) {
        if (tv.count_tag_anywhere(tag) &&
            std::ranges::any_of(codes, [](auto const& c) { return c.value == "0"; })) {
            return "0";
        }
        return std::string{codes.front().value};
    }
    if (tv.count_tag_anywhere(tag)) {
        return "0";
    }
    switch (tv.field_type_of_with_framing(tag)) {
        case dd::field_type::Int:
        case dd::field_type::Float:
        case dd::field_type::Length:
            return "1";
        case dd::field_type::Char:
        case dd::field_type::Boolean:
            return "Y";
        default:
            return "x";
    }
}

// The validator's verdict for a whole frame 'fields' (8, 9 and 10 added), parsed and validated
// with 'tv' and, when non-null, 'envelope'.
Verdict validate_fields(dictionary_driven_validator const& v, dd::table_view const* envelope,
                        std::string const& begin_string,
                        std::vector<std::pair<std::uint16_t, std::string>> const& fields) {
    std::string body;
    for (auto const& [t, value] : fields) {
        body += std::to_string(t) + "=" + value + "\x01";
    }
    std::string const pre =
        "8=" + begin_string + "\x01" + "9=" + std::to_string(body.size()) + "\x01" + body;
    unsigned sum = 0;
    for (unsigned char const c : pre) {
        sum += c;
    }
    std::string chk = std::to_string(sum % 256U);
    chk.insert(0, 3 - chk.size(), '0');
    std::string const full = pre + "10=" + chk + "\x01";
    std::vector<std::byte> buf(full.size());
    std::memcpy(buf.data(), full.data(), full.size());

    static std::vector<std::byte> stack(std::size_t{1} << 16U);
    std::pmr::monotonic_buffer_resource arena{stack.data(), stack.size(),
                                              std::pmr::null_memory_resource()};
    Verdict out;
    auto fv = fixpp::wire::test::make_frame_view(buf);
    if (!fv.has_value()) {
        out.err = fv.error();
        return out;
    }
    Parser<access_mode::Index> parser{v.table()};
    auto mv = parser.parse(*fv, &arena);
    if (!mv.has_value()) {
        out.err = mv.error();
        return out;
    }
    auto const r = v.validate(*mv, &arena, &out.ref_tag, envelope);
    out.ok = r.has_value();
    if (!r) {
        out.err = r.error();
    }
    return out;
}

// The message's required fields (8, 9, 10 and 35 excluded: the frame writes them), with 35 first,
// minus 'skip'. A Length field brings its Data field, and a Data field its Length field first.
std::vector<std::pair<std::uint16_t, std::string>> required_skeleton(
    dd::Dictionary const& d, dd::table_view const& tv, std::string_view mt,
    std::vector<std::uint16_t> const& skip = {}) {
    std::vector<std::pair<std::uint16_t, std::string>> out{{35, std::string{mt}}};
    auto const emitted = [&out](std::uint16_t t) {
        return std::ranges::any_of(out, [t](auto const& f) { return f.first == t; });
    };
    for (auto const t : tv.required_fields(mt)) {
        if (t == 8 || t == 9 || t == 10 || t == 35 || std::ranges::find(skip, t) != skip.end() ||
            emitted(t)) {
            continue;
        }
        if (auto const len = tv.data_pair_length_tag(t); len != 0 && !emitted(len)) {
            out.emplace_back(len, "1");
        }
        out.emplace_back(t, value_for(d, tv, t));
        if (auto const data = tv.length_pair_data_tag(t); data != 0 && !emitted(data)) {
            out.back().second = "1";
            out.emplace_back(data, "x");
        }
    }
    return out;
}

std::string begin_string_for(dd::Dictionary const& d, dd::table_view const& tv) {
    if (auto const codes = d.enum_values(8); !codes.empty()) {
        return std::string{codes.front().value};
    }
    (void)tv;
    return "FIX.4.4";
}

// The reason the session reply carries for a verdict (wire_error_to_session_reject_reason).
int reason_of(Verdict const& v) {
    return v.err ? fixpp::wire::wire_error_to_session_reject_reason(*v.err) : -1;
}

// ── §5.5 item 4: the endings, FIX 4.4 D ──────────────────────────────────────────────────────────
// D's required fields first, then the snippet. 802 (NoPartySubIDs) is registered only under 453
// (NoPartyIDs); 457 (NoUnderlyingSecurityAltID) only inside 711 (NoUnderlyings), and is not a 453
// member.
Verdict fix44_d_with(std::vector<std::pair<std::uint16_t, std::string>> const& snippet) {
    auto const& d = shipped("FIX44.xml");
    static dd::table_view const tv = d.as_table_view();
    static dictionary_driven_validator const v{tv};
    auto fields = required_skeleton(d, tv, "D");
    fields.insert(fields.end(), snippet.begin(), snippet.end());
    return validate_fields(v, nullptr, begin_string_for(d, tv), fields);
}

TEST(W2ValidatorGroupRegistration, Item4_Control_FIX44DSkeletonValidates) {
    EXPECT_EQ(fix44_d_with({}), kPass) << "D's required fields alone";
}
TEST(W2ValidatorGroupRegistration, Item4_NoPartySubIDsAtTheRoot_UnexpectedTag802) {
    auto const v = fix44_d_with({{802, "2"}, {523, "x"}});
    EXPECT_EQ(v, (Verdict{.ok = false, .err = error::wire_unexpected_tag, .ref_tag = 802}));
    EXPECT_EQ(reason_of(v), 2);
}
TEST(W2ValidatorGroupRegistration,
     Item4_NoUnderlyingSecurityAltIDAfterACompleteParty_Unexpected457) {
    auto const v = fix44_d_with({{453, "1"}, {448, "a"}, {457, "1"}, {458, "x"}});
    EXPECT_EQ(v, (Verdict{.ok = false, .err = error::wire_unexpected_tag, .ref_tag = 457}));
    EXPECT_EQ(reason_of(v), 2);
}
TEST(W2ValidatorGroupRegistration, Item4_Control_CountNotMetReportsTheDelimiter) {
    auto const v = fix44_d_with({{453, "2"}, {448, "a"}, {457, "1"}, {458, "x"}});
    EXPECT_EQ(v, (Verdict{.ok = false, .err = error::wire_required_field_missing, .ref_tag = 448}));
    EXPECT_EQ(reason_of(v), 1);
}
TEST(W2ValidatorGroupRegistration, Item4_Control_RegisteredRootGroup) {
    EXPECT_EQ(fix44_d_with({{453, "1"}, {448, "a"}}), kPass);
}
TEST(W2ValidatorGroupRegistration, Item4_Control_RegisteredNestedGroup) {
    EXPECT_EQ(fix44_d_with({{453, "1"}, {448, "a"}, {802, "1"}, {523, "x"}}), kPass);
}

// ── §5.5 item 9: a hand-built table that fills no root-scalar store ──────────────────────────────
// 601 is registered only under (M, [600]) by context and is valid for M; at M's root it is neither
// registered nor declared a root scalar, so it is refused.
dd::table_view_builder context_only_count_tag_builder() {
    std::vector<std::uint16_t> const under_600{600};
    dd::table_view_builder b;
    for (std::uint16_t const t :
         std::initializer_list<std::uint16_t>{8, 9, 10, 35, 58, 600, 601, 610, 620}) {
        b.add_valid("M", t);
    }
    b.set_group_first_ctx("M", {}, 600, 610)
        .add_group_member_ctx("M", {}, 600, 601)
        .set_group_first_ctx("M", under_600, 601, 620);
    return b;
}
TEST(W2ValidatorGroupRegistration, Item9_ContextOnlyCountTagAtAnUnregisteredRoot_FailsClosed) {
    auto b = context_only_count_tag_builder();
    auto const tv = std::move(b).build();
    ASSERT_FALSE(tv.wire_group_resolve("M", {}, 601).registered) << "premise: not at M's root";
    ASSERT_TRUE(tv.count_tag_anywhere(601)) << "premise: a count tag somewhere";
    EXPECT_EQ(run(tv,
                  "35=M\x01"
                  "601=1\x01"
                  "620=x\x01"
                  "58=t\x01")
                  .first,
              (Verdict{.ok = false, .err = error::wire_unexpected_tag, .ref_tag = 601}));
}

// The same table with 601 declared a root-level field of M through the builder's root-scalar
// method: a plain field at M's root.
TEST(W2ValidatorGroupRegistration, Item9_RootScalarMethodDeclaresTheTag_Accepted) {
    auto b = context_only_count_tag_builder();
    b.add_root_scalar("M", 601);
    auto const tv = std::move(b).build();
    ASSERT_TRUE(tv.is_root_scalar("M", 601));
    ASSERT_FALSE(tv.is_root_scalar("M", 600)) << "only the declared tag";
    EXPECT_EQ(run(tv,
                  "35=M\x01"
                  "601=1\x01"
                  "620=x\x01"
                  "58=t\x01")
                  .first,
              kPass);
}

// ── §5.5 items 8 and 10: D-666-2's two base-verdict steps (FIXT) ─────────────────────────────────
// Each fixture is a copy of a shipped dictionary's text with elements inserted before a closing
// tag.
std::string shipped_text(char const* file) {
    std::ifstream in{std::filesystem::path{FIXPP_DICT_DATA_DIR} / file, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}
std::string insert_before(std::string text, std::string_view closing, std::string const& what) {
    auto const at = text.find(closing);
    EXPECT_NE(at, std::string::npos) << "fixture: no " << closing;
    if (at != std::string::npos) {
        text.insert(at, what);
    }
    return text;
}
std::string insert_after(std::string text, std::string_view opening, std::string const& what) {
    auto const at = text.find(opening);
    EXPECT_NE(at, std::string::npos) << "fixture: no " << opening;
    if (at != std::string::npos) {
        text.insert(at + opening.size(), what);
    }
    return text;
}

// The verdict of 'snippet' after 35 on 'v', with 'envelope' when non-null.
Verdict fixt_frame(dictionary_driven_validator const& v, dd::table_view const* envelope,
                   std::string_view mt,
                   std::vector<std::pair<std::uint16_t, std::string>> const& snippet) {
    std::vector<std::pair<std::uint16_t, std::string>> fields{{35, std::string{mt}}};
    fields.insert(fields.end(), snippet.begin(), snippet.end());
    fields.emplace_back(58, "t");
    return validate_fields(v, envelope, "FIXT.1.1", fields);
}

// §5.5 item 8: a copy of FIX50SP2.xml (whose fields declare 627-630) in which message ZW2A
// references the hop group (627 NoHops {628, 629, 630}); message ZW2B declares Text only. MsgType's
// domain gains the two message types.
std::string const& item8_xml() {
    static std::string const xml = insert_after(
        insert_before(shipped_text("FIX50SP2.xml"), "</messages>",
                      "<message name='W2HopsA' msgtype='ZW2A' msgcat='app'>"
                      "<group name='NoHops' required='N'><field name='HopCompID' required='N' />"
                      "<field name='HopSendingTime' required='N' />"
                      "<field name='HopRefID' required='N' /></group></message>"
                      "<message name='W2HopsB' msgtype='ZW2B' msgcat='app'>"
                      "<field name='Text' required='N' /></message>"),
        "<field number='35' name='MsgType' type='STRING'>",
        "<value enum='ZW2A' description='W2_HOPS_A' />"
        "<value enum='ZW2B' description='W2_HOPS_B' />");
    return xml;
}
void run_item8(dd::table_view const& tv, char const* form) {
    ASSERT_TRUE(dd::table_view_test_access::ctx_key_bit(tv, 627))
        << form << ": premise: ZW2A's capture gives 627 a context key";
    ASSERT_FALSE(tv.wire_group_resolve("ZW2B", {}, 627).registered)
        << form << ": premise: the resolver does not register 627 at ZW2B's root";
    dictionary_driven_validator const v{tv};
    EXPECT_EQ(fixt_frame(v, nullptr, "ZW2B", {{627, "1"}, {628, "x"}}), kPass)
        << form << ": the hop group consumed as a group";
    EXPECT_EQ(fixt_frame(v, nullptr, "ZW2B", {{627, "2"}, {628, "x"}}),
              (Verdict{.ok = false, .err = error::wire_required_field_missing, .ref_tag = 628}))
        << form << ": the count, read by the group walk";
}
TEST(W2ValidatorGroupRegistration, Item8_FixtNoHopsAtAnUnregisteredRoot_RouteForm) {
    auto const d = dd::XmlLoader{}.load_from_string(item8_xml(), shipped_resource());
    run_item8(d.as_table_view(dd::fixt_framing), "as_table_view(fixt_framing)");
}
TEST(W2ValidatorGroupRegistration, Item8_FixtNoHopsAtAnUnregisteredRoot_PlainForm) {
    auto const d = dd::XmlLoader{}.load_from_string(item8_xml(), shipped_resource());
    run_item8(d.as_table_view(), "as_table_view()");
}

// §5.4 step 1b's base-verdict step where the base gate answers 0, and a framing tag the group
// stores do not hold, on hand-built tables: 627 is a framing tag that M's root does not register.
// Each on the walk with no envelope and on the walk with one that admits no tag.
dd::table_view_builder framing_627_builder() {
    dd::table_view_builder b;
    for (std::uint16_t const t :
         std::initializer_list<std::uint16_t>{8, 9, 10, 35, 58, 600, 610, 627, 628}) {
        b.add_valid("M", t);
    }
    b.add_fixt_framing_tag(627, dd::field_type::String);
    return b;
}
void expect_627_at_root(dd::table_view const& tv, Verdict const& want) {
    ASSERT_TRUE(tv.is_fixt_framing_tag(627));
    ASSERT_FALSE(tv.wire_group_resolve("M", {}, 627).registered) << "premise: not at M's root";
    ASSERT_TRUE(tv.count_tag_anywhere(627)) << "premise: a count tag somewhere";
    ASSERT_FALSE(tv.is_root_scalar("M", 627)) << "premise: not a root scalar";
    ASSERT_EQ(tv.group_first_field("M", {}, 627), 0) << "premise: the base gate answers 0";
    dd::table_view const envelope = dd::table_view_builder{}.build();
    dictionary_driven_validator const v{tv};
    EXPECT_EQ(fixt_frame(v, nullptr, "M", {{627, "1"}}), want) << "no envelope";
    EXPECT_EQ(fixt_frame(v, &envelope, "M", {{627, "1"}}), want) << "an envelope admitting no tag";
}
// 627's only definition is a context one under (M, [600]), so its group bit is set and its bare
// store is empty: a plain field.
TEST(W2ValidatorGroupRegistration, Step1b_BaseGateAnswersZero_PlainField) {
    std::vector<std::uint16_t> const under_600{600};
    auto b = framing_627_builder();
    b.set_group_first_ctx("M", {}, 600, 610).set_group_first_ctx("M", under_600, 627, 628);
    auto const tv = std::move(b).build();
    ASSERT_TRUE(tv.group_store_bit(627)) << "premise: step 1b takes 627";
    expect_627_at_root(tv, kPass);
}
// 627's only definition is an occurrence record under (M, [600]), which sets no group bit: step 1b
// does not take it, and it is refused.
TEST(W2ValidatorGroupRegistration, Step1b_FramingTagInNoGroupStore_FailsClosed) {
    std::vector<std::uint16_t> const under_600{600};
    auto b = framing_627_builder();
    b.add_occurrence_group("M", under_600, 627,
                           dd::group_record{.delimiter = 628, .members = {628}, .required = {}});
    auto const tv = std::move(b).build();
    ASSERT_FALSE(tv.group_store_bit(627)) << "premise: step 1b does not take 627";
    expect_627_at_root(tv, Verdict{.ok = false, .err = error::wire_unexpected_tag, .ref_tag = 627});
}

// §5.5 item 10: a copy of FIXT11.xml whose header declares the group NoH (9001; delimiter H1 9002;
// nested NoK 9003, delimiter K1 9004) and the scalar S9 (9005, a string); a copy of FIX50SP2.xml
// whose message ZW2X nests NoH in its group NoX (9010) and uses 9005 as the count tag of a nested
// group (delimiter S1 9006). ZW2Y declares none of 9001, 9003 and 9005; ZW2Z declares 9005 at its
// root. MsgType's domain gains the three message types.
struct Item10 {
    dd::Dictionary session;
    dd::Dictionary app;
};
Item10 const& item10() {
    static Item10 const fx = [] {
        std::string const noh =
            "<group name='NoH' required='N'><field name='H1' required='N' />"
            "<group name='NoK' required='N'><field name='K1' required='N' /></group></group>";
        std::string const session =
            insert_before(insert_after(shipped_text("FIXT11.xml"), "<header>",
                                       noh + "<field name='S9' required='N' />"),
                          "</fields>",
                          "<field number='9001' name='NoH' type='NUMINGROUP' />"
                          "<field number='9002' name='H1' type='STRING' />"
                          "<field number='9003' name='NoK' type='NUMINGROUP' />"
                          "<field number='9004' name='K1' type='STRING' />"
                          "<field number='9005' name='S9' type='STRING' />");
        std::string const app = insert_after(
            insert_before(
                insert_before(
                    shipped_text("FIX50SP2.xml"), "</messages>",
                    "<message name='W2EnvX' msgtype='ZW2X' msgcat='app'>"
                    "<group name='NoX' required='N'><field name='X1' required='N' />" +
                        noh +
                        "<group name='S9' required='N'><field name='S1' required='N' />"
                        "</group></group></message>"
                        "<message name='W2EnvY' msgtype='ZW2Y' msgcat='app'>"
                        "<field name='Text' required='N' /></message>"
                        "<message name='W2EnvZ' msgtype='ZW2Z' msgcat='app'>"
                        "<field name='S9' required='N' /><field name='Text' required='N' />"
                        "</message>"),
                "</fields>",
                "<field number='9001' name='NoH' type='NUMINGROUP' />"
                "<field number='9002' name='H1' type='STRING' />"
                "<field number='9003' name='NoK' type='NUMINGROUP' />"
                "<field number='9004' name='K1' type='STRING' />"
                "<field number='9005' name='S9' type='NUMINGROUP' />"
                "<field number='9006' name='S1' type='STRING' />"
                "<field number='9010' name='NoX' type='NUMINGROUP' />"
                "<field number='9011' name='X1' type='STRING' />"),
            "<field number='35' name='MsgType' type='STRING'>",
            "<value enum='ZW2X' description='W2_ENV_X' />"
            "<value enum='ZW2Y' description='W2_ENV_Y' />"
            "<value enum='ZW2Z' description='W2_ENV_Z' />");
        return Item10{.session = dd::XmlLoader{}.load_from_string(session, shipped_resource()),
                      .app = dd::XmlLoader{}.load_from_string(app, shipped_resource())};
    }();
    return fx;
}
TEST(W2ValidatorGroupRegistration, Item10_FixtEnvelopeHeaderTagsKeepTheBaseVerdict) {
    auto const& fx = item10();
    auto const session_table = fx.session.as_table_view();
    auto const tv = fx.app.as_table_view(dd::fixt_framing, dd::header_length_pairs(fx.session));
    // Premises.
    for (std::uint16_t const t :
         std::initializer_list<std::uint16_t>{9001, 9002, 9003, 9004, 9005}) {
        ASSERT_TRUE(session_table.is_header_tag(t)) << "premise: the session header declares " << t;
        ASSERT_FALSE(t == 35 || t == 1128 || t == 1129 || t == 1156)
            << "premise: not route-answered";
    }
    std::vector<std::uint16_t> const under_h{9001};
    for (std::uint16_t const t : std::initializer_list<std::uint16_t>{9001, 9003, 9005}) {
        ASSERT_TRUE(dd::table_view_test_access::ctx_key_bit(tv, t)) << "premise: ctx_key_bit " << t;
    }
    ASSERT_FALSE(tv.wire_group_resolve("ZW2Y", {}, 9001).registered);
    ASSERT_FALSE(tv.wire_group_resolve("ZW2Y", {}, 9005).registered);
    ASSERT_NE(tv.group_first_field("ZW2Y", {}, 9001), 0) << "premise: the base gate walks h";
    ASSERT_NE(tv.group_first_field("ZW2Y", {}, 9005), 0) << "premise: the base gate walks s";
    ASSERT_FALSE(tv.wire_group_resolve("ZW2Y", under_h, 9003).registered);
    ASSERT_NE(tv.group_first_field("ZW2Y", under_h, 9003), 0) << "premise: the base walks k";
    ASSERT_FALSE(tv.wire_group_resolve("ZW2Z", {}, 9005).registered);
    ASSERT_NE(tv.group_first_field("ZW2Z", {}, 9005), 0);
    ASSERT_EQ(tv.group_first_field("ZW2Y", {}, 9005), 9006) << "premise: s's bare delimiter";

    dictionary_driven_validator const v{tv};
    auto const missing = [](std::uint16_t ref) {
        return Verdict{.ok = false, .err = error::wire_required_field_missing, .ref_tag = ref};
    };
    EXPECT_EQ(fixt_frame(v, &session_table, "ZW2Y", {{9001, "1"}, {9002, "a"}}), kPass) << "(i)";
    EXPECT_EQ(
        fixt_frame(v, &session_table, "ZW2Y", {{9001, "1"}, {9002, "a"}, {9003, "1"}, {9004, "b"}}),
        kPass)
        << "(ii)";
    EXPECT_EQ(
        fixt_frame(v, &session_table, "ZW2Y", {{9001, "1"}, {9002, "a"}, {9003, "2"}, {9004, "b"}}),
        missing(9004))
        << "(iii): the nested count, read by the base walk";
    EXPECT_EQ(fixt_frame(v, &session_table, "ZW2Y", {{9005, "abc"}}), kPass) << "(iv) non-numeric";
    EXPECT_EQ(fixt_frame(v, &session_table, "ZW2Y", {{9005, "0"}}), kPass) << "(iv) 0";
    EXPECT_EQ(fixt_frame(v, &session_table, "ZW2Y", {{9005, "2"}}), missing(9006)) << "(v)";
    EXPECT_EQ(fixt_frame(v, &session_table, "ZW2Z", {{9005, "2"}}), missing(9006))
        << "(vi): the base walk answers before the root-scalar step";
}

// ── §5.5 item 5: the agreement sweep ─────────────────────────────────────────────────────────────
// For every shipped dictionary, table form and message: every count tag the message declares (and,
// on a form with a framing surface, every framing count tag; under an envelope, every tag the
// envelope admits that the table knows as a count tag) is placed at the root, and every count tag
// a registered group's definition names is placed inside one instance of that group, at every
// level the walk reaches. The verdict D-666-2's order predicts is computed from the table's
// resolver, bits and root-scalar store (and, under an envelope, from the envelope's header test and
// is_route_answered_header_tag, written out here), then the frame is validated:
//   a group: count 1 with one instance passes, count 2 with one instance reports its delimiter;
//   a plain field: count 2 with no instance passes;
//   step 4 (root only): wire_unexpected_tag naming the tag.
namespace sweep {

// The root-scalar probe (R-W2-14: a table that fills no store answers "not a root scalar").
bool root_scalar(dd::table_view const& tv, std::string_view mt, std::uint16_t t) {
    return tv.is_root_scalar(mt, t);
}

enum class walk { resolver, base };
enum class kind { group, plain, unexpected };

struct def {
    std::uint16_t delimiter = 0;
    std::vector<std::uint16_t> members;
    std::vector<std::uint16_t> required;
};

struct prediction {
    kind k = kind::plain;
    walk mode = walk::resolver;  // the walk the group's own levels take
    def d;
    bool step3 = false;  // decided by the root-scalar step
};
prediction plain_field(bool step3 = false) {
    prediction p;
    p.step3 = step3;
    return p;
}
prediction refused() {
    prediction p;
    p.k = kind::unexpected;
    return p;
}

def resolver_def(dd::table_view const& tv, std::string_view mt, std::span<std::uint16_t const> p,
                 std::uint16_t t) {
    auto const r = tv.wire_group_resolve(mt, p, t);
    return {.delimiter = r.delimiter,
            .members = {r.members.begin(), r.members.end()},
            .required = {r.required.begin(), r.required.end()}};
}
def base_def(dd::table_view const& tv, std::string_view mt, std::span<std::uint16_t const> p,
             std::uint16_t t) {
    auto const m = tv.group_member_tags(mt, p, t);
    auto const r = tv.group_required_members(mt, p, t);
    return {.delimiter = tv.group_first_field(mt, p, t),
            .members = {m.begin(), m.end()},
            .required = {r.begin(), r.end()}};
}

// The base-verdict step: the base gate, then the base walk.
prediction base_verdict(dd::table_view const& tv, std::string_view mt,
                        std::span<std::uint16_t const> p, std::uint16_t t) {
    if (tv.group_first_field(mt, p, t) == 0) {
        return plain_field();
    }
    return {.k = kind::group, .mode = walk::base, .d = base_def(tv, mt, p, t)};
}

prediction predict_root(dd::table_view const& tv, dd::table_view const* envelope,
                        std::string_view mt, std::uint16_t t) {
    std::span<std::uint16_t const> const root{};
    if (tv.wire_group_resolve(mt, root, t).registered) {  // step 1
        auto d = resolver_def(tv, mt, root, t);
        if (d.members.empty()) {
            return plain_field();  // consumed as "present, zero instances"
        }
        return {.k = kind::group, .mode = walk::resolver, .d = std::move(d)};
    }
    if (tv.is_fixt_framing_tag(t) && dd::table_view_test_access::group_bit(tv, t)) {  // 1b
        return base_verdict(tv, mt, root, t);
    }
    if (!tv.count_tag_anywhere(t)) {  // step 2
        return plain_field();
    }
    if (envelope != nullptr && envelope->is_header_tag(t) &&
        !(t == 35 || t == 1128 || t == 1129 || t == 1156)) {  // 2b
        return base_verdict(tv, mt, root, t);
    }
    if (root_scalar(tv, mt, t)) {  // step 3
        return plain_field(true);
    }
    return refused();  // step 4
}

prediction predict_member(dd::table_view const& tv, walk mode, std::string_view mt,
                          std::span<std::uint16_t const> child_path, std::uint16_t t) {
    if (mode == walk::base) {
        return base_verdict(tv, mt, child_path, t);
    }
    if (!tv.wire_group_resolve(mt, child_path, t).registered) {
        return plain_field();
    }
    auto d = resolver_def(tv, mt, child_path, t);
    if (d.members.empty()) {
        return plain_field();
    }
    return {.k = kind::group, .mode = walk::resolver, .d = std::move(d)};
}

using field_list = std::vector<std::pair<std::uint16_t, std::string>>;

// Builds a frame and marks one in which the walk would take a field into an instance it was not
// written in: a field written at depth e must not be a member of a group at depth >= e whose
// instance is still open.
class frame_writer {
public:
    frame_writer(dd::Dictionary const& d, dd::table_view const& tv, std::string_view mt)
        : d_{d}, tv_{tv}, mt_{mt} {}

    void scalar(std::uint16_t t, std::string v, std::size_t depth) {
        close_to(t, depth);
        fields_.emplace_back(t, std::move(v));
    }
    // A Length field brings its Data field, a Data field its Length field first.
    void value(std::uint16_t t, std::size_t depth) {
        if (auto const len = tv_.data_pair_length_tag(t); len != 0) {
            scalar(len, "1", depth);
        }
        if (auto const data = tv_.length_pair_data_tag(t); data != 0) {
            scalar(t, "1", depth);
            scalar(data, "x", depth);
            return;
        }
        auto v = value_for(d_, tv_, t);
        if (v != "0" && tv_.count_tag_anywhere(t)) {
            // A count tag whose domain has no 0 (NoSides): one instance per the count, if the
            // level registers it.
            std::span<std::uint16_t const> const path{path_.data(), std::min(depth, path_.size())};
            if (auto const r = tv_.wire_group_resolve(mt_, path, t);
                r.registered && !r.members.empty()) {
                def const gd{.delimiter = r.delimiter,
                             .members = {r.members.begin(), r.members.end()},
                             .required = {r.required.begin(), r.required.end()}};
                if (v != "1") {
                    ambiguous_ = true;  // more than one instance: not written
                }
                open_group(t, std::move(v), gd, 0, depth, false);
                return;
            }
        }
        scalar(t, std::move(v), depth);
    }
    // One instance of the group 't' at 'depth': its count, its delimiter and its required members
    // other than 'inner', which the caller writes next. When 'inner' takes the delimiter's place,
    // the required members wait for finish(), so they follow everything written inside 'inner'.
    void open_group(std::uint16_t t, std::string count, def const& d, std::uint16_t inner,
                    std::size_t depth, bool inner_at_delimiter) {
        scalar(t, std::move(count), depth);
        open_.push_back({.depth = depth, .members = d.members});
        path_.resize(std::min(depth, path_.size()));
        path_.push_back(t);
        std::vector<std::uint16_t> req;
        for (auto const m : d.required) {
            if (m != d.delimiter && m != inner) {
                req.push_back(m);
            }
        }
        if (inner_at_delimiter) {
            deferred_.push_back({.depth = depth + 1, .members = std::move(req)});
            return;
        }
        value(d.delimiter, depth + 1);
        for (auto const m : req) {
            value(m, depth + 1);
        }
    }
    // The deferred required members, innermost group first.
    void finish() {
        while (!deferred_.empty()) {
            auto const level = std::move(deferred_.back());
            deferred_.pop_back();
            for (auto const m : level.members) {
                value(m, level.depth);
            }
        }
    }
    [[nodiscard]] bool ambiguous() const { return ambiguous_; }
    [[nodiscard]] field_list const& fields() const { return fields_; }

private:
    struct level_t {
        std::size_t depth;
        std::vector<std::uint16_t> members;
    };
    void close_to(std::uint16_t t, std::size_t depth) {
        while (!open_.empty() && open_.back().depth >= depth) {
            if (std::ranges::find(open_.back().members, t) != open_.back().members.end()) {
                ambiguous_ = true;
            }
            open_.pop_back();
        }
    }
    dd::Dictionary const& d_;
    dd::table_view const& tv_;
    std::string_view mt_;
    field_list fields_;
    std::vector<level_t> open_;
    std::vector<std::uint16_t> path_;
    std::vector<level_t> deferred_;
    bool ambiguous_ = false;
};

// The message's required fields other than 8, 9, 10, 35 and 'skip', each once (35 is written
// first by the caller).
void write_required(frame_writer& w, dd::table_view const& tv, std::string_view mt,
                    std::vector<std::uint16_t> const& skip) {
    std::set<std::uint16_t> seen{8, 9, 10, 35};
    seen.insert(skip.begin(), skip.end());
    for (auto const t : tv.required_fields(mt)) {
        if (!seen.insert(t).second) {
            continue;
        }
        if (auto const partner = tv.length_pair_data_tag(t); partner != 0) {
            seen.insert(partner);
        }
        if (auto const partner = tv.data_pair_length_tag(t); partner != 0) {
            seen.insert(partner);
        }
        w.value(t, 0);
    }
}

// One enclosing group of the level under test.
struct link {
    std::uint16_t no_tag;
    def d;
};

struct result_counts {
    std::size_t examined = 0;
    std::size_t step3 = 0;
    std::size_t unexpected = 0;
    std::size_t base_walks = 0;
    std::size_t ambiguous = 0;
    std::size_t skeleton_failures = 0;
    std::vector<std::string> mismatches;
};

struct context {
    dd::Dictionary const& d;
    dd::table_view const& tv;
    dictionary_driven_validator const& v;
    dd::table_view const* envelope;
    std::string begin_string;
    std::string label;
    result_counts& counts;
};

// Writes the frame for 't' under 'chain' with count 'count', then validates it.
Verdict write_and_validate(context const& c, std::string_view mt, std::vector<link> const& chain,
                           std::uint16_t t, prediction const& p, std::string const& count,
                           bool& ambiguous) {
    std::vector<std::uint16_t> skip{t};
    if (!chain.empty()) {
        skip.push_back(chain.front().no_tag);
    }
    // The required root fields first; where the walk would take the subject into one of their
    // instances, after the subject instead.
    for (bool const required_first : {true, false}) {
        frame_writer w{c.d, c.tv, mt};
        w.scalar(35, std::string{mt}, 0);
        if (required_first) {
            write_required(w, c.tv, mt, skip);
        }
        for (std::size_t i = 0; i < chain.size(); ++i) {
            std::uint16_t const inner = i + 1 < chain.size() ? chain[i + 1].no_tag : t;
            w.open_group(chain[i].no_tag, "1", chain[i].d, inner, i, chain[i].d.delimiter == inner);
        }
        if (p.k == kind::group) {
            w.open_group(t, count, p.d, 0, chain.size(), false);
        } else {
            w.scalar(t, count, chain.size());
        }
        w.finish();
        if (!required_first) {
            write_required(w, c.tv, mt, skip);
            w.finish();
        }
        if (!w.ambiguous()) {
            ambiguous = false;
            return validate_fields(c.v, c.envelope, c.begin_string, w.fields());
        }
    }
    ambiguous = true;
    return {};
}

std::string describe(context const& c, std::string_view mt, std::vector<link> const& chain,
                     std::uint16_t t) {
    std::string s = c.label + " " + std::string{mt} + " [";
    for (auto const& l : chain) {
        s += std::to_string(l.no_tag) + ".";
    }
    return s + "] " + std::to_string(t);
}

void check(context const& c, std::string_view mt, std::vector<link> const& chain, std::uint16_t t,
           prediction const& p) {
    ++c.counts.examined;
    c.counts.step3 += p.step3 ? 1U : 0U;
    c.counts.unexpected += p.k == kind::unexpected ? 1U : 0U;
    c.counts.base_walks += p.k == kind::group && p.mode == walk::base ? 1U : 0U;
    auto const fail = [&](char const* what, Verdict const& got, Verdict const& want) {
        std::ostringstream os;
        os << describe(c, mt, chain, t) << " " << what << ": got " << got << ", predicted " << want;
        c.counts.mismatches.push_back(os.str());
    };
    bool amb = false;
    switch (p.k) {
        case kind::group: {
            auto const one = write_and_validate(c, mt, chain, t, p, "1", amb);
            if (amb) {
                ++c.counts.ambiguous;
                return;
            }
            if (!(one == kPass)) {
                fail("group, count 1", one, kPass);
            }
            Verdict const want{
                .ok = false, .err = error::wire_required_field_missing, .ref_tag = p.d.delimiter};
            auto const two = write_and_validate(c, mt, chain, t, p, "2", amb);
            if (!(two == want)) {
                fail("group, count 2", two, want);
            }
            break;
        }
        case kind::plain: {
            auto const got = write_and_validate(c, mt, chain, t, p, "2", amb);
            if (amb) {
                ++c.counts.ambiguous;
                return;
            }
            if (!(got == kPass)) {
                fail("plain field", got, kPass);
            }
            break;
        }
        case kind::unexpected: {
            Verdict const want{.ok = false, .err = error::wire_unexpected_tag, .ref_tag = t};
            auto const got = write_and_validate(c, mt, chain, t, p, "1", amb);
            if (amb) {
                ++c.counts.ambiguous;
                return;
            }
            if (!(got == want)) {
                fail("step 4", got, want);
            }
            break;
        }
    }
}

// The members of a group's definition that are count tags somewhere, each checked at the level
// below 'chain', and each group among them walked one level further.
void descend(context const& c, std::string_view mt, std::vector<link>& chain, walk mode) {
    if (chain.size() >= dd::kMaxGroupContextDepth) {
        return;
    }
    std::vector<std::uint16_t> path;
    for (auto const& l : chain) {
        path.push_back(l.no_tag);
    }
    auto const members = chain.back().d.members;
    for (auto const m : members) {
        if (!c.tv.count_tag_anywhere(m) || m == 8 || m == 9 || m == 10 || m == 35) {
            continue;
        }
        auto const p = predict_member(c.tv, mode, mt, path, m);
        check(c, mt, chain, m, p);
        if (p.k == kind::group &&
            std::ranges::none_of(chain, [m](auto const& l) { return l.no_tag == m; })) {
            chain.push_back({.no_tag = m, .d = p.d});
            descend(c, mt, chain, p.mode);
            chain.pop_back();
        }
    }
}

// The root population of 'mt' on 'c'.
std::vector<std::uint16_t> root_population(context const& c, std::string_view mt) {
    std::set<std::uint16_t> tags;
    for (auto const& fr : c.d.message_fields(mt)) {
        if (fr.rule != dd::field_presence::NotDeclared && c.tv.count_tag_anywhere(fr.tag)) {
            tags.insert(fr.tag);
        }
    }
    for (auto const t : dd::table_view_test_access::fixt_framing_tags(c.tv)) {
        if (dd::table_view_test_access::group_bit(c.tv, t)) {
            tags.insert(t);
        }
    }
    if (c.envelope != nullptr) {
        auto const& words = dd::table_view_test_access::header_bits(*c.envelope);
        for (std::size_t w = 0; w < words.size(); ++w) {
            for (std::size_t b = 0; b < 64; ++b) {
                auto const t = static_cast<std::uint16_t>(w * 64 + b);
                if (((words[w] >> b) & 1U) != 0U && c.envelope->is_header_tag(t) &&
                    !(t == 35 || t == 1128 || t == 1129 || t == 1156) &&
                    c.tv.count_tag_anywhere(t)) {
                    tags.insert(t);
                }
            }
        }
    }
    for (auto const t : {8, 9, 10, 35}) {
        tags.erase(static_cast<std::uint16_t>(t));
    }
    return {tags.begin(), tags.end()};
}

void sweep_table(context const& c) {
    for (auto const& msg : c.d.messages()) {
        std::string_view const mt = msg.msg_type;
        // The skeleton alone must validate, or every reading below is about Steps 1 and 2.
        frame_writer w{c.d, c.tv, mt};
        w.scalar(35, std::string{mt}, 0);
        write_required(w, c.tv, mt, {});
        w.finish();
        auto const skeleton = validate_fields(c.v, c.envelope, c.begin_string, w.fields());
        if (w.ambiguous() || !(skeleton == kPass)) {
            ++c.counts.skeleton_failures;
            std::ostringstream os;
            os << c.label << " " << mt << " skeleton: " << skeleton;
            c.counts.mismatches.push_back(os.str());
            continue;
        }
        for (auto const t : root_population(c, mt)) {
            auto const p = predict_root(c.tv, c.envelope, mt, t);
            std::vector<link> chain;
            check(c, mt, chain, t, p);
            if (p.k == kind::group) {
                chain.push_back({.no_tag = t, .d = p.d});
                descend(c, mt, chain, p.mode);
            }
        }
    }
}

// Reports every (dictionary, form) count and the first mismatches; fails on any mismatch, on a
// run that examined nothing, and when the known positive was not examined.
void report(char const* arm, std::vector<std::pair<std::string, result_counts>> const& runs) {
    std::size_t total = 0;
    std::size_t mismatches = 0;
    std::size_t shown = 0;
    for (auto const& [label, r] : runs) {
        std::cout << "[sweep " << arm << "] " << label << ": examined=" << r.examined
                  << " step3=" << r.step3 << " step4=" << r.unexpected
                  << " base_walks=" << r.base_walks << " ambiguous_skipped=" << r.ambiguous
                  << " skeleton_failures=" << r.skeleton_failures
                  << " mismatches=" << r.mismatches.size() << "\n";
        EXPECT_GT(r.examined, 0U) << arm << " " << label << " examined nothing";
        total += r.examined;
        mismatches += r.mismatches.size();
        for (auto const& m : r.mismatches) {
            if (shown++ < 40) {
                std::cout << "[sweep " << arm << "] MISMATCH " << m << "\n";
            }
        }
    }
    std::cout << "[sweep " << arm << "] total examined=" << total << " mismatches=" << mismatches
              << "\n";
    // FIXPP_W2_SWEEP_DUMP=<dir>: every mismatch of the arm, one per line, in <dir>/<arm>.txt.
    if (char const* dir = std::getenv("FIXPP_W2_SWEEP_DUMP")) {
        std::ofstream out{std::filesystem::path{dir} / (std::string{arm} + ".txt")};
        for (auto const& [label, r] : runs) {
            for (auto const& m : r.mismatches) {
                out << m << "\n";
            }
        }
    }
    EXPECT_EQ(mismatches, 0U) << arm << ": see the [sweep] lines";
}

}  // namespace sweep

// The sweep's dictionary list is the directory's .xml files, walked recursively.
TEST(W2ValidatorGroupRegistration, Item5_SweepCoversEveryShippedDictionary) {
    std::set<std::string> on_disk;
    std::filesystem::path const root{FIXPP_DICT_DATA_DIR};
    for (auto const& e : std::filesystem::recursive_directory_iterator(root)) {
        if (e.path().extension() == ".xml") {
            on_disk.insert(std::filesystem::relative(e.path(), root).generic_string());
        }
    }
    std::set<std::string> const listed{kShippedFiles.begin(), kShippedFiles.end()};
    EXPECT_EQ(on_disk, listed);
}

// The plain form of every shipped dictionary. Known positive: the order refuses NoPartySubIDs
// (802) at FIX 4.4 D's root (asserted first).
TEST(W2ValidatorGroupRegistration, Item5_AgreementSweep_PlainForm) {
    auto const& d44 = shipped("FIX44.xml");
    auto const tv44 = d44.as_table_view();
    ASSERT_EQ(sweep::predict_root(tv44, nullptr, "D", 802).k, sweep::kind::unexpected)
        << "known positive: 802 at D's root is predicted refused";
    std::vector<std::pair<std::string, sweep::result_counts>> runs;
    for (auto const* file : kShippedFiles) {
        auto const& d = shipped(file);
        auto const tv = d.as_table_view();
        dictionary_driven_validator const v{tv};
        runs.emplace_back(std::string{file} + " as_table_view()", sweep::result_counts{});
        sweep::sweep_table({.d = d,
                            .tv = tv,
                            .v = v,
                            .envelope = nullptr,
                            .begin_string = begin_string_for(d, tv),
                            .label = runs.back().first,
                            .counts = runs.back().second});
    }
    sweep::report("plain", runs);
}

// The two route forms of every shipped dictionary (§0 recipe 6's other forms).
TEST(W2ValidatorGroupRegistration, Item5_AgreementSweep_RouteForms) {
    auto const pairs = dd::header_length_pairs(shipped("FIXT11.xml"));
    std::vector<std::pair<std::string, sweep::result_counts>> runs;
    for (auto const* file : kShippedFiles) {
        auto const& d = shipped(file);
        for (bool const with_pairs : {false, true}) {
            auto const tv = with_pairs ? d.as_table_view(dd::fixt_framing, pairs)
                                       : d.as_table_view(dd::fixt_framing);
            dictionary_driven_validator const v{tv};
            runs.emplace_back(
                std::string{file} + (with_pairs ? " as_table_view(fixt_framing, pairs)"
                                                : " as_table_view(fixt_framing)"),
                sweep::result_counts{});
            sweep::sweep_table({.d = d,
                                .tv = tv,
                                .v = v,
                                .envelope = nullptr,
                                .begin_string = begin_string_for(d, tv),
                                .label = runs.back().first,
                                .counts = runs.back().second});
        }
    }
    sweep::report("route", runs);
}

// The route form of every shipped application dictionary, validated with the shipped FIXT11 table
// as the envelope, as a FIXT session validates an application frame.
TEST(W2ValidatorGroupRegistration, Item5_AgreementSweep_Enveloped) {
    auto const& fixt = shipped("FIXT11.xml");
    auto const envelope = fixt.as_table_view();
    auto const pairs = dd::header_length_pairs(fixt);
    std::vector<std::pair<std::string, sweep::result_counts>> runs;
    for (auto const* file : kShippedFiles) {
        if (std::string_view{file} == "FIXT11.xml") {
            continue;
        }
        auto const& d = shipped(file);
        auto const tv = d.as_table_view(dd::fixt_framing, pairs);
        dictionary_driven_validator const v{tv};
        runs.emplace_back(std::string{file} + " route form, FIXT11 envelope",
                          sweep::result_counts{});
        sweep::sweep_table({.d = d,
                            .tv = tv,
                            .v = v,
                            .envelope = &envelope,
                            .begin_string = begin_string_for(fixt, envelope),
                            .label = runs.back().first,
                            .counts = runs.back().second});
    }
    sweep::report("enveloped", runs);
}

// ── R-W2-35 (2): the public overloads with the pre-W2 signatures ─────────────────────────────────
// `consume_group` and `validate_group_level` keep their pre-W2 public signatures as forwarders to
// the walks `validate()` runs. Each cell parses one frame with the table and calls the overload
// directly on the parsed entries, at the root context.
template <typename Fn>
void with_entries(dd::table_view const& tv, std::string const& body, Fn&& fn) {
    dictionary_driven_validator const v{tv};
    std::vector<std::byte> const buf = wire(body);
    std::array<std::byte, 16384> stack{};
    std::pmr::monotonic_buffer_resource arena{stack.data(), stack.size(),
                                              std::pmr::null_memory_resource()};
    auto fv = fixpp::wire::test::make_frame_view(buf);
    ASSERT_TRUE(fv.has_value()) << "setup: the frame view";
    Parser<access_mode::Index> parser{v.table()};
    auto mv = parser.parse(*fv, &arena);
    ASSERT_TRUE(mv.has_value()) << "setup: the parse";
    fn(v, mv->offsets().entries(), mv->bytes().data());
}
std::size_t index_of(std::span<fixpp::wire::OffsetTable::entry const> ents, std::uint16_t tag) {
    auto const it = std::ranges::find_if(ents, [tag](auto const& e) { return e.tag == tag; });
    return static_cast<std::size_t>(it - ents.begin());
}

// Item 3's occurrence record defines 603 at M's root with delimiter 642; the bare store (and so
// the base walk's context overloads) says 640. Consuming the occurrence at 603 must end at 58,
// one past the second instance.
TEST(W2ValidatorGroupRegistration,
     Forwarder_ConsumeGroup_PreW2SignatureWalksTheResolverDefinition) {
    auto const tv = hand_built_occurrence_record();
    with_entries(tv,
                 "35=M\x01"
                 "603=2\x01"
                 "642=a\x01"
                 "643=b\x01"
                 "642=c\x01"
                 "643=d\x01"
                 "58=t\x01",
                 [](dictionary_driven_validator const& v, auto ents, std::byte const* base) {
                     fixpp::wire::group_context const root{.msg_type = "M"};
                     std::size_t const pos = index_of(ents, 603);
                     ASSERT_LT(pos, ents.size()) << "setup: 603 is parsed";
                     std::uint16_t ref = 0;
                     auto const r = v.consume_group(ents, root, base, pos, ents.size(), &ref);
                     ASSERT_TRUE(r.has_value())
                         << "the occurrence record's definition consumes both instances; ref_tag="
                         << ref << " err=" << static_cast<int>(r.error());
                     EXPECT_EQ(*r, index_of(ents, 58)) << "one past the second instance";
                     EXPECT_EQ(ref, 0) << "no tag named on success";
                 });
}

// The pre-W2 `validate_group_level` scans a level with no envelope, as `validate()`'s root scan
// does: on the same record a count that is not met names the record's delimiter (642), and on
// item 9's table a context-only count tag at M's root is refused naming it (step 4).
TEST(W2ValidatorGroupRegistration, Forwarder_ValidateGroupLevel_PreW2SignatureRunsTheRootScanner) {
    auto const occ = hand_built_occurrence_record();
    with_entries(occ,
                 "35=M\x01"
                 "603=2\x01"
                 "642=a\x01"
                 "643=b\x01"
                 "58=t\x01",
                 [](dictionary_driven_validator const& v, auto ents, std::byte const* base) {
                     fixpp::wire::group_context const root{.msg_type = "M"};
                     std::uint16_t ref = 0;
                     auto const r = v.validate_group_level(ents, root, base, 0, ents.size(), &ref);
                     ASSERT_FALSE(r.has_value()) << "603=2 with one instance";
                     EXPECT_EQ(r.error(), error::wire_required_field_missing);
                     EXPECT_EQ(ref, 642) << "the record's delimiter, not the bare store's";
                 });
    auto b = context_only_count_tag_builder();
    auto const ctx_only = std::move(b).build();
    with_entries(ctx_only,
                 "35=M\x01"
                 "601=1\x01"
                 "620=x\x01"
                 "58=t\x01",
                 [](dictionary_driven_validator const& v, auto ents, std::byte const* base) {
                     fixpp::wire::group_context const root{.msg_type = "M"};
                     std::uint16_t ref = 0;
                     auto const r = v.validate_group_level(ents, root, base, 0, ents.size(), &ref);
                     ASSERT_FALSE(r.has_value()) << "601 is not registered at M's root";
                     EXPECT_EQ(r.error(), error::wire_unexpected_tag);
                     EXPECT_EQ(ref, 601);
                 });
}

}  // namespace
