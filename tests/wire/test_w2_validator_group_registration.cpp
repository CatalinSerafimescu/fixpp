// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/wire/test_w2_validator_group_registration.cpp — W2 (fixpp#666, D-666-1): the validator's
// Step-3 group walk asks the read's resolver, `table_view::wire_group_resolve`, for registration
// and the definition at every level (design note .specify/665-736-group-context.md §5.3, §5.5
// items 1, 2, 3 and 6; the cell ledger §11.2 classes each cell and names its base).
//
// Each cell builds a custom table (an inline builder call, or
// tests/support/divergent_dicts_100.hpp's dictionary text), parses one frame with that table and
// validates it with a validator holding the same table. A cell that also names the read asks
// `OffsetTable::group_slices_status` on the parsed view, so the validator's verdict and the read's
// answer come from one frame.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fixpp/core/error.hpp>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/orchestra_loader.hpp>
#include <fixpp/dict/table_view.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <fixpp/wire/offset_table.hpp>
#include <fixpp/wire/parser.hpp>
#include <fixpp/wire/validator.hpp>
#include <memory_resource>
#include <optional>
#include <ostream>
#include <span>
#include <string>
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
// `read_tag` at the root of the same view (0: no read).
std::pair<Verdict, ReadAnswer> run(dd::table_view const& tv, std::string const& body,
                                   std::uint16_t read_tag = 0) {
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

TEST(W2ValidatorGroupRegistration, Item2_NestedScalarReuse_PassesXml) {
    auto const d = load_xml(div::xml_dict(
        kLvlFields, kXmlFramingHeader, kXmlFramingTrailer,
        div::xmsg("A", div::xgroup("NoG", div::xfield("G1"))) +
            div::xmsg("B", div::xfield("NoG") +
                               div::xgroup("NoH", div::xfield("H1") + div::xfield("NoG")))));
    auto const tv = d.as_table_view();
    EXPECT_EQ(run(tv, kLvlFrame).first, kPass) << "600 is a plain member of NoH in B";
}
TEST(W2ValidatorGroupRegistration, Item2_NestedScalarReuse_PassesOrchestra) {
    auto const d = load_orch(
        div::orch_dict(div::orch_types(kLvlFields), kOrchFramingHeader, kOrchFramingTrailer, "",
                       div::ogroup(2600, 600, div::ofield(610)) +
                           div::ogroup(2601, 601, div::ofield(611) + div::ofield(600)),
                       div::omsg("A", div::ogroupref(2600)) +
                           div::omsg("B", div::ofield(600) + div::ogroupref(2601))));
    auto const tv = d.as_table_view();
    EXPECT_EQ(run(tv, kLvlFrame).first, kPass) << "600 is a plain member of NoH in B";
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
    for (std::uint16_t const t : {8, 9, 10, 35, 58, 601, 603, 640, 641, 642, 643}) {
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
    for (std::uint16_t const t : {8, 9, 10, 35, 58, 630, 631, 632, 633, 634}) {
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
    for (std::uint16_t const t : {8, 9, 10, 35, 58, 603}) {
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
    for (std::uint16_t const t : {8, 9, 10, 35, 600, 601, 611}) {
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
    for (std::uint16_t const t : {8, 9, 10, 35, 58, 601, 603, 640, 641, 642, 643}) {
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
    for (std::uint16_t const t : {8, 9, 10, 35, 58, 630, 631, 632, 633, 634}) {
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

}  // namespace
