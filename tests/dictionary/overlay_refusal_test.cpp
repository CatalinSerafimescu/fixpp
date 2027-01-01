// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/dictionary/overlay_refusal_test.cpp — W-3 of 098-dialect-overlay, both
// columns (contracts/witnesses.md "W-3 Refusals"; research R-4, R-5).
//
// The kinds of refusal are the closed list `kCells` below, one entry per kind with a
// cell per format: a row (the test names that witness it) or N/A with its reason.
// `CellTable.HoldsEveryKindForEveryFormat` asserts every cell is one of those and
// every named row exists.
//
// Every refusal row loads through research R-5's read seam, catches the refusal as a
// `std::exception`, and asserts its exact dynamic type (`typeid` equality) and that
// its message names the rule, key, cap, table or counter origin. Rows that load
// assert counter = step 6's prediction.
//
// The file also holds W-9's status-mapping rows (`OverlayStatusMappingW9`), which are
// not a refusal kind and have no cell.

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/error.hpp>
#include <fixpp/dict/orchestra_loader.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <memory_resource>
#include <pugixml.hpp>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <typeinfo>
#include <utility>
#include <vector>

#include "overlay_test_support.hpp"
#include "reused_tag_census.hpp"
#include "support/base_limit_docs_650.hpp"
#include "support/dictionary_test_access.hpp"
#include "support/overlay_side_table_docs_102.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace docs = fixpp::test650;
namespace ot = overlay_test;
namespace ov = fixpp::dict::detail::overlay;
// The document builders the side-table rows share with the C-ABI cells (102 tasks T013).
using namespace fixpp::test102::side;  // NOLINT(google-build-using-namespace)
using fixpp::dict::Dictionary;
using fixpp::dict::group_delimiter_collision_error;
using fixpp::dict::orchestra_parse_error;
using fixpp::dict::OrchestraLoader;
using fixpp::dict::overlay_conflict_error;
using fixpp::dict::overlay_limit_error;
using fixpp::dict::xml_parse_error;
using fixpp::dict::XmlLoader;

std::pmr::memory_resource* mr() { return std::pmr::new_delete_resource(); }

// The general small base of the W-3 rows: NewOrderSingle reaches NoPartyIDs(453)
// through component Parties, ExecutionReport through Outer → Parties (a two-level
// chain); Instrument roots the doubling bomb.
std::string base_doc(std::string_view extra_messages = {}, std::string_view extra_components = {},
                     std::string_view extra_fields = {}, std::string_view d_extra = {}) {
    return std::string{kOpen} +
           " <header>\n"
           "  <field name='BeginString' required='Y' />\n"
           "  <field name='BodyLength' required='Y' />\n"
           "  <field name='MsgType' required='Y' />\n"
           " </header>\n"
           " <trailer>\n"
           "  <field name='CheckSum' required='Y' />\n"
           " </trailer>\n"
           " <messages>\n"
           "  <message name='Heartbeat' msgtype='0' msgcat='admin'>\n"
           "   <field name='TestReqID' required='N' />\n"
           "  </message>\n"
           "  <message name='NewOrderSingle' msgtype='D' msgcat='app'>\n"
           "   <field name='ClOrdID' required='Y' />\n"
           "   <field name='Account' required='N' />\n"
           "   <component name='Parties' required='N' />\n"
           "   <component name='Instrument' required='Y' />\n"
           "   <field name='Side' required='Y' />\n"
           "   <group name='NoAllocs' required='N'>\n"
           "    <field name='AllocAccount' required='N' />\n"
           "   </group>\n"
           "   <field name='Text' required='N' />\n" +
           std::string{d_extra} +
           "  </message>\n"
           "  <message name='ExecutionReport' msgtype='8' msgcat='app'>\n"
           "   <field name='OrderID' required='Y' />\n"
           "   <component name='Outer' required='N' />\n"
           "  </message>\n" +
           std::string{extra_messages} +
           " </messages>\n"
           " <components>\n"
           "  <component name='Instrument'>\n"
           "   <field name='Symbol' required='Y' />\n"
           "   <field name='SecurityID' required='N' />\n"
           "  </component>\n"
           "  <component name='Parties'>\n"
           "   <group name='NoPartyIDs' required='N'>\n"
           "    <field name='PartyID' required='N' />\n"
           "   </group>\n"
           "  </component>\n"
           "  <component name='Outer'>\n"
           "   <component name='Parties' required='N' />\n"
           "  </component>\n" +
           std::string{extra_components} +
           " </components>\n"
           " <fields>\n" +
           field_def(1, "Account", "STRING") + field_def(8, "BeginString", "STRING") +
           field_def(9, "BodyLength", "LENGTH") + field_def(10, "CheckSum", "STRING") +
           field_def(11, "ClOrdID", "STRING") + field_def(35, "MsgType", "STRING") +
           field_def(37, "OrderID", "STRING") + field_def(48, "SecurityID", "STRING") +
           "  <field number='54' name='Side' type='CHAR'>\n"
           "   <value enum='1' description='BUY' />\n"
           "   <value enum='2' description='SELL' />\n"
           "  </field>\n" +
           field_def(55, "Symbol", "STRING") + field_def(58, "Text", "STRING") +
           field_def(78, "NoAllocs", "NUMINGROUP") + field_def(79, "AllocAccount", "STRING") +
           field_def(112, "TestReqID", "STRING") + field_def(448, "PartyID", "STRING") +
           field_def(453, "NoPartyIDs", "NUMINGROUP") + std::string{extra_fields} +
           " </fields>\n"
           "</fix>\n";
}

ov::xml_overlay_probe probe(std::string_view base, std::string_view overlay) {
    return ov::probe_xml_overlay_from_string(base, overlay, mr());
}

// Exact type and every named part of the message.
template <class E>
void expect_refused(ov::xml_overlay_probe const& p, std::initializer_list<std::string_view> parts,
                    std::string const& row) {
    ot::refusal const r = ot::refusal_of(p);
    ASSERT_TRUE(r.refused) << row << ": expected a refusal; " << ot::describe(p);
    EXPECT_EQ(r.type, typeid(E).name()) << row << ": " << ot::describe(p);
    for (std::string_view const part : parts) {
        EXPECT_NE(r.what.find(part), std::string::npos)
            << row << ": the message must name '" << part << "': " << r.what;
    }
}

void expect_origin(ov::xml_overlay_probe const& p, ov::refusal_origin want,
                   std::string const& row) {
    EXPECT_EQ(p.origin, want) << row << ": origin " << ot::origin_name(p.origin) << ", expected "
                              << ot::origin_name(want) << "; " << ot::describe(p);
}

// A conflict, a cycle or a loader refusal: exact type, message parts, and no limit
// origin recorded by the seam.
template <class E>
void expect_refused_no_origin(ov::xml_overlay_probe const& p,
                              std::initializer_list<std::string_view> parts,
                              std::string const& row) {
    expect_refused<E>(p, parts, row);
    expect_origin(p, ov::refusal_origin::none, row);
}

// ── R-4 conflicts ────────────────────────────────────────────────────────────

TEST(OverlayRefusalW3Xml, IdentifyingAttributeChangedFieldType) {
    auto const p = probe(
        base_doc(), overlay_doc(" <fields>\n" + field_def(11, "ClOrdID", "INT") + " </fields>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "number=\"11\"", "type=\"INT\""}, "field type");
}

TEST(OverlayRefusalW3Xml, IdentifyingAttributeChangedFieldName) {
    auto const p = probe(
        base_doc(),
        overlay_doc(" <fields>\n" + field_def(11, "ClientOrderID", "STRING") + " </fields>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "number=\"11\"", "name=\"ClientOrderID\""},
        "field name");
}

TEST(OverlayRefusalW3Xml, IdentifyingAttributeChangedMessageName) {
    auto const p = probe(base_doc(), overlay_doc(" <messages>\n"
                                                 "  <message name='Order' msgtype='D' "
                                                 "msgcat='app' />\n"
                                                 " </messages>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "msgtype=\"D\"", "name=\"Order\""}, "message name");
}

TEST(OverlayRefusalW3Xml, FieldNameAlreadyUsedByAnotherNumber) {
    auto const p =
        probe(base_doc(),
              overlay_doc(" <fields>\n" + field_def(9001, "ClOrdID", "STRING") + " </fields>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"field name already used by another number", "9001", "ClOrdID"}, "name reuse");
}

TEST(OverlayRefusalW3Xml, RequiredRelaxed) {
    auto const p = probe(base_doc(), overlay_doc(" <messages>\n"
                                                 "  <message name='NewOrderSingle' "
                                                 "msgtype='D' msgcat='app'>\n"
                                                 "   <field name='ClOrdID' required='N' />\n"
                                                 "  </message>\n"
                                                 " </messages>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"required relaxed", "name=\"ClOrdID\"", "msgtype=\"D\""}, "required relaxed");
}

TEST(OverlayRefusalW3Xml, RedescribedEnumValue) {
    auto const p = probe(base_doc(), overlay_doc(" <fields>\n"
                                                 "  <field number='54' name='Side' type='CHAR'>\n"
                                                 "   <value enum='1' description='PURCHASE' />\n"
                                                 "  </field>\n"
                                                 " </fields>\n"));
    expect_refused<overlay_conflict_error>(p, {"redescribed enum value", "enum=\"1\"", "field 54"},
                                           "redescribed value");
}

void presence_row(std::string_view value) {
    auto const p = probe(base_doc(), overlay_doc(" <messages>\n"
                                                 "  <message name='NewOrderSingle' "
                                                 "msgtype='D' msgcat='app'>\n"
                                                 "   <field name='Account' required='" +
                                                 std::string{value} +
                                                 "' />\n"
                                                 "  </message>\n"
                                                 " </messages>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"invalid required value", "name=\"Account\"", "required=\"" + std::string{value}},
        "required=" + std::string{value});
}

TEST(OverlayRefusalW3Xml, PresenceVocabularyLowercaseY) { presence_row("y"); }
TEST(OverlayRefusalW3Xml, PresenceVocabularyFalse) { presence_row("false"); }

TEST(OverlayRefusalW3Xml, DuplicateWithinTheOverlay) {
    auto const p =
        probe(base_doc(), overlay_doc(" <fields>\n" + field_def(9001, "VenueA", "STRING") +
                                      field_def(9001, "VenueA", "STRING") + " </fields>\n"));
    expect_refused<overlay_conflict_error>(p, {"duplicate within the overlay", "number=\"9001\""},
                                           "duplicate in overlay");
}

TEST(OverlayRefusalW3Xml, TwoRootContainersOfOneName) {
    auto const p = probe(base_doc(), overlay_doc(" <fields>\n </fields>\n <fields>\n </fields>\n"));
    expect_refused<overlay_conflict_error>(p, {"two root containers", "<fields>"},
                                           "two root containers");
}

TEST(OverlayRefusalW3Xml, VersionMismatch) {
    auto const p = probe(base_doc(),
                         "<fix type='FIX' major='4' minor='2' servicepack='0'>\n"
                         "</fix>\n");
    expect_refused<overlay_conflict_error>(p, {"version mismatch", "minor=\"2\""},
                                           "version mismatch");
}

TEST(OverlayRefusalW3Xml, OverlayOfTheOtherFormat) {
    auto const p = probe(base_doc(),
                         "<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/"
                         "repository' version='FIX.Latest_EP303'>\n"
                         "</fixr:repository>\n");
    expect_refused<overlay_conflict_error>(p, {"<fixr:repository>", "is not <fix>"},
                                           "other format");
}

TEST(OverlayRefusalW3Xml, RootChildOutsideTheList) {
    auto const p = probe(base_doc(), overlay_doc(" <datatypes>\n </datatypes>\n"));
    expect_refused<overlay_conflict_error>(p, {"root child <datatypes>", "is not allowed"},
                                           "root child");
}

// ── one tag twice at one level ───────────────────────────────────────────────

TEST(OverlayRefusalW3Xml, ChildRedeclaredThatTheParentReachesThroughAComponent) {
    auto const p = probe(base_doc(), overlay_doc(" <messages>\n"
                                                 "  <message name='NewOrderSingle' "
                                                 "msgtype='D' msgcat='app'>\n"
                                                 "   <group name='NoPartyIDs' required='N'>\n"
                                                 "    <field name='PartyID' required='N' />\n"
                                                 "   </group>\n"
                                                 "  </message>\n"
                                                 " </messages>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 453", "msgtype=\"D\""}, "redeclared direct");
}

TEST(OverlayRefusalW3Xml, ChildRedeclaredThroughATwoLevelComponentChain) {
    auto const p = probe(base_doc(), overlay_doc(" <messages>\n"
                                                 "  <message name='ExecutionReport' "
                                                 "msgtype='8' msgcat='app'>\n"
                                                 "   <field name='NoPartyIDs' required='N' />\n"
                                                 "  </message>\n"
                                                 " </messages>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 453", "msgtype=\"8\""}, "two-level chain");
}

TEST(OverlayRefusalW3Xml, NewComponentReferenceReachingADeclaredTag) {
    auto const p = probe(base_doc(), overlay_doc(" <messages>\n"
                                                 "  <message name='NewOrderSingle' "
                                                 "msgtype='D' msgcat='app'>\n"
                                                 "   <component name='VenueBlock' "
                                                 "required='N' />\n"
                                                 "  </message>\n"
                                                 " </messages>\n"
                                                 " <components>\n"
                                                 "  <component name='VenueBlock'>\n"
                                                 "   <field name='ClOrdID' required='N' />\n"
                                                 "  </component>\n"
                                                 " </components>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 11", "msgtype=\"D\""}, "new component ref");
}

TEST(OverlayRefusalW3Xml, HeaderAdditionWhoseTagAMessageBodyHas) {
    auto const p = probe(base_doc(), overlay_doc(" <header>\n"
                                                 "  <field name='Text' required='N' />\n"
                                                 " </header>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 58", "msgtype=\"D\""}, "header addition");
}

// Upward closure (research R-3's rule): NewOrderSingle declares Text(58) directly and
// inlines Instrument; the overlay adds Text to Instrument, so Text occurs twice in
// NewOrderSingle's level although NewOrderSingle itself is not extended.
TEST(OverlayRefusalW3Xml, AdditionToAnInlinedComponentReachingATagTheParentDeclares) {
    auto const p = probe(base_doc(), overlay_doc(" <components>\n"
                                                 "  <component name='Instrument'>\n"
                                                 "   <field name='Text' required='N' />\n"
                                                 "  </component>\n"
                                                 " </components>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 58", "msgtype=\"D\""}, "upward closure");
}

// Step 7's level sets: a new component `Wide` holding Symbol(55) and `n` new fields,
// inlined by all three messages. NewOrderSingle then reaches Symbol through
// Instrument and Wide, and through Inst2 when the base has it. These rows pin the
// coalesced counts the check reads, not the check's complexity.
constexpr std::string_view kInst2 =
    "  <component name='Inst2'>\n"
    "   <field name='Symbol' required='N' />\n"
    "  </component>\n";

std::string wide_overlay(int n) {
    std::string fields;
    std::string refs = "   <field name='Symbol' required='N' />\n";
    for (int i = 0; i < n; ++i) {
        std::string const name = "Wide" + std::to_string(i);
        fields += field_def(9000 + i, name, "STRING");
        refs += "   <field name='" + name + "' required='N' />\n";
    }
    std::string messages;
    for (auto const& [name, type, cat] :
         {std::tuple{"Heartbeat", "0", "admin"}, std::tuple{"NewOrderSingle", "D", "app"},
          std::tuple{"ExecutionReport", "8", "app"}}) {
        messages += std::string{"  <message name='"} + name + "' msgtype='" + type + "' msgcat='" +
                    cat +
                    "'>\n"
                    "   <component name='Wide' required='N' />\n"
                    "  </message>\n";
    }
    return overlay_doc(" <messages>\n" + messages + " </messages>\n <components>\n" +
                       "  <component name='Wide'>\n" + refs + "  </component>\n" +
                       " </components>\n <fields>\n" + fields + " </fields>\n");
}

TEST(OverlayRefusalW3Xml, ATagReachedThreeTimesWhereTheBaseHasItTwiceLoads) {
    auto const p = probe(base_doc({}, kInst2, {}, "   <component name='Inst2' required='N' />\n"),
                         wide_overlay(300));
    ot::expect_loaded_at_prediction(p, "three times, base twice");
}

TEST(OverlayRefusalW3Xml, ATagAWideComponentAddsToAMessageLevelIsRefused) {
    auto const p = probe(base_doc(), wide_overlay(300));
    expect_refused<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 55", "msgtype=\"D\""}, "wide component");
}

// ── repeated base keys ───────────────────────────────────────────────────────

constexpr std::string_view kSecondD =
    "  <message name='NewOrderSingle' msgtype='D' msgcat='app'>\n"
    "   <field name='ClOrdID' required='Y' />\n"
    "  </message>\n";

TEST(OverlayRefusalW3Xml, RepeatedBaseMsgTypeNamesBothOccurrences) {
    auto const p = probe(base_doc(kSecondD), overlay_doc(" <messages>\n"
                                                         "  <message name='NewOrderSingle' "
                                                         "msgtype='D' msgcat='app' />\n"
                                                         " </messages>\n"));
    expect_refused<overlay_conflict_error>(
        p,
        {"repeated base key", "msgtype=\"D\"", "(occurrence 2 of <message>",
         "(occurrence 4 of <message>"},
        "repeated msgtype");
}

TEST(OverlayRefusalW3Xml, RepeatedBaseFieldNameNamesBothOccurrences) {
    std::string const extra =
        field_def(9500, "VenueDup", "STRING") + field_def(9501, "VenueDup", "STRING");
    auto const p =
        probe(base_doc({}, {}, extra),
              overlay_doc(" <fields>\n" + field_def(9001, "VenueDup", "STRING") + " </fields>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"repeated base key", "number=\"9500\"", "number=\"9501\""}, "repeated field name");
}

TEST(OverlayRefusalW3Xml, RepeatedBaseDirectChildNamesBothOccurrences) {
    auto const p = probe(base_doc({}, {}, {}, "   <field name='Text' required='N' />\n"),
                         overlay_doc(" <messages>\n"
                                     "  <message name='NewOrderSingle' msgtype='D' "
                                     "msgcat='app'>\n"
                                     "   <field name='Text' required='Y' />\n"
                                     "  </message>\n"
                                     " </messages>\n"));
    expect_refused<overlay_conflict_error>(
        p,
        {"repeated base key", "<field name=\"Text\"> (occurrence 4 of <field>",
         "<field name=\"Text\"> (occurrence 5 of <field>"},
        "repeated direct child");
}

std::string base_with_repeated_enum() {
    std::string b = base_doc();
    std::string const anchor = "   <value enum='2' description='SELL' />\n";
    b.insert(b.find(anchor) + anchor.size(), "   <value enum='1' description='BUY' />\n");
    return b;
}

TEST(OverlayRefusalW3Xml, RepeatedBaseEnumValueNamesBothOccurrences) {
    auto const p = probe(base_with_repeated_enum(),
                         overlay_doc(" <fields>\n"
                                     "  <field number='54' name='Side' type='CHAR'>\n"
                                     "   <value enum='1' description='BUY' />\n"
                                     "  </field>\n"
                                     " </fields>\n"));
    expect_refused<overlay_conflict_error>(
        p,
        {"repeated base key", "<value enum=\"1\"> (occurrence 1 of <value>",
         "<value enum=\"1\"> (occurrence 3 of <value>"},
        "repeated enum value");
}

// Controls: each repeated-key base loads with an empty overlay.
TEST(OverlayRefusalW3Xml, RepeatedKeyBasesLoadWithAnEmptyOverlay) {
    std::string const empty = overlay_doc({});
    for (std::string const& b :
         {base_doc(kSecondD),
          base_doc({}, {},
                   field_def(9500, "VenueDup", "STRING") + field_def(9501, "VenueDup", "STRING")),
          base_doc({}, {}, {}, "   <field name='Text' required='N' />\n"),
          base_with_repeated_enum()}) {
        ot::expect_loaded_at_prediction(probe(b, empty), "repeated-key control");
    }
}

// The loader itself refuses these keys repeated, so their cells are N/A; established
// by running the base loader alone.
TEST(OverlayRefusalW3Xml, LoaderRefusesARepeatedFieldNumber) {
    std::string const b = base_doc({}, {}, field_def(11, "ClOrdID2", "STRING"));
    try {
        static_cast<void>(XmlLoader{}.load_from_string(b, mr()));
        ADD_FAILURE() << "the base loader admitted a repeated field number";
    } catch (std::exception const& e) {
        EXPECT_EQ(typeid(e), typeid(xml_parse_error));
        EXPECT_NE(std::string_view{e.what()}.find("duplicate <field number=\"11\">"),
                  std::string_view::npos)
            << e.what();
    }
}

TEST(OverlayRefusalW3Xml, LoaderRefusesARepeatedComponentName) {
    std::string const b = base_doc({}, "  <component name='Outer'>\n  </component>\n");
    try {
        static_cast<void>(XmlLoader{}.load_from_string(b, mr()));
        ADD_FAILURE() << "the base loader admitted a repeated component name";
    } catch (std::exception const& e) {
        EXPECT_EQ(typeid(e), typeid(xml_parse_error));
        EXPECT_NE(std::string_view{e.what()}.find("duplicate <component name=\"Outer\">"),
                  std::string_view::npos)
            << e.what();
    }
}

// ── the Length+Data relation (step 8a) ───────────────────────────────────────
// Each row's base is a minimal dictionary built for its cell; "earlier" and "later"
// are `detect_length_pairs`'s visit order (fields, header, trailer, messages,
// components, groups). BaseLen(7010) LENGTH, BaseData(7011) DATA, VenueData(9100) a
// new DATA, VenueLen(9101) a new LENGTH.

struct ld_base {
    std::string messages;
    std::string components;
    std::string fields;  // after the common ones; the last must not be a LENGTH unless intended
};

std::string ld_doc(ld_base const& b) {
    return std::string{kOpen} +
           " <header>\n"
           "  <field name='BeginString' required='Y' />\n"
           "  <field name='MsgType' required='Y' />\n"
           " </header>\n"
           " <messages>\n" +
           b.messages + " </messages>\n <components>\n" + b.components +
           " </components>\n <fields>\n" + field_def(8, "BeginString", "STRING") +
           field_def(11, "ClOrdID", "STRING") + field_def(35, "MsgType", "STRING") +
           field_def(58, "Text", "STRING") + b.fields + " </fields>\n</fix>\n";
}

std::string kNewData() { return field_def(9100, "VenueData", "DATA"); }
std::string kNewLen() { return field_def(9101, "VenueLen", "LENGTH"); }
std::string kVenueComp() {
    return " <components>\n  <component name='VenueComp'>\n   <field name='VenueTag' required='N' "
           "/>\n  </component>\n </components>\n";
}
std::string kVenueTag() { return field_def(9102, "VenueTag", "STRING"); }

std::string msg_d(std::string_view body) {
    return "  <message name='NewOrderSingle' msgtype='D' msgcat='app'>\n"
           "   <field name='ClOrdID' required='Y' />\n" +
           std::string{body} + "  </message>\n";
}

std::string extend_d(std::string_view body, std::string_view more = {}) {
    return " <messages>\n  <message name='NewOrderSingle' msgtype='D' msgcat='app'>\n" +
           std::string{body} + "  </message>\n </messages>\n" + std::string{more};
}

std::string extend_c(std::string_view body, std::string_view more = {}) {
    return " <components>\n  <component name='C'>\n" + std::string{body} +
           "  </component>\n </components>\n" + std::string{more};
}

void expect_relation_unchanged(std::string const& base, ov::xml_overlay_probe const& p,
                               std::string const& row) {
    ot::expect_loaded_at_prediction(p, row);
    ASSERT_TRUE(p.dictionary.has_value());
    Dictionary const b = XmlLoader{}.load_from_string(base, mr());
    auto const tb = b.as_table_view();
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
    auto const tm = p.dictionary->as_table_view();
    pugi::xml_document doc;
    ASSERT_TRUE(doc.load_buffer(base.data(), base.size()));
    ov::length_pair_relation const rel = ov::xml_length_pair_relation(doc);
    for (std::uint16_t const t : rel.declared_tags) {
        // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
        EXPECT_EQ(b.length_pair_data_tag(t), p.dictionary->length_pair_data_tag(t))
            << row << ": Dictionary::length_pair_data_tag(" << t << ")";
        EXPECT_EQ(tb.length_pair_data_tag(t), tm.length_pair_data_tag(t))
            << row << ": table_view::length_pair_data_tag(" << t << ")";
        EXPECT_EQ(tb.data_pair_length_tag(t), tm.data_pair_length_tag(t))
            << row << ": table_view::data_pair_length_tag(" << t << ")";
    }
}

void expect_pair_refused(ov::xml_overlay_probe const& p, std::string_view tag,
                         std::string const& row) {
    expect_refused<overlay_conflict_error>(p, {"Length+Data pair relation of base tag", tag}, row);
}

// <fields>: the base's last field is an unpaired LENGTH; a new DATA appended to
// <fields> pairs with it.
TEST(OverlayRefusalW3XmlLengthData, FieldsNewDataAfterAnUnpairedBaseLength) {
    std::string const base = ld_doc({.messages = msg_d(fref("BaseLen")),
                                     .components = {},
                                     .fields = field_def(7010, "BaseLen", "LENGTH")});
    auto const p = probe(base, overlay_doc(" <fields>\n" + kNewData() + " </fields>\n"));
    expect_pair_refused(p, "7010", "fields / unpaired");
}

// <fields>: the base pairs BaseLen in a message (later); a new DATA appended right
// after BaseLen, last in <fields>, takes it first and the base pair is lost.
TEST(OverlayRefusalW3XmlLengthData, FieldsNewDataTakesALengthTheBasePairsLater) {
    std::string const base = ld_doc(
        {.messages = msg_d(fref("BaseLen") + fref("BaseData")),
         .components = {},
         .fields = field_def(7011, "BaseData", "DATA") + field_def(7010, "BaseLen", "LENGTH")});
    auto const p = probe(base, overlay_doc(" <fields>\n" + kNewData() + " </fields>\n"));
    expect_pair_refused(p, "7010", "fields / paired later");
}

// strict container (component C)
TEST(OverlayRefusalW3XmlLengthData, ComponentNewDataAfterAnUnpairedBaseLength) {
    std::string const base = ld_doc(
        {.messages = msg_d("   <component name='C' />\n"),
         .components = "  <component name='C'>\n" + fref("BaseLen") + "  </component>\n",
         .fields = field_def(7010, "BaseLen", "LENGTH") + field_def(7020, "Tail", "STRING")});
    auto const p = probe(base, overlay_doc(extend_c(fref("VenueData"),
                                                    " <fields>\n" + kNewData() + " </fields>\n")));
    expect_pair_refused(p, "7010", "component / unpaired");
}

TEST(OverlayRefusalW3XmlLengthData, ComponentNewDataAfterALengthTheBasePairsEarlierLoads) {
    std::string const base =
        ld_doc({.messages = msg_d("   <component name='C' />\n"),
                .components = "  <component name='C'>\n" + fref("BaseLen") + "  </component>\n",
                .fields = field_def(7010, "BaseLen", "LENGTH") +
                          field_def(7011, "BaseData", "DATA") + field_def(7020, "Tail", "STRING")});
    auto const p = probe(base, overlay_doc(extend_c(fref("VenueData"),
                                                    " <fields>\n" + kNewData() + " </fields>\n")));
    expect_relation_unchanged(base, p, "component / paired earlier");
}

TEST(OverlayRefusalW3XmlLengthData, ComponentNewDataTakesALengthTheBasePairsLater) {
    std::string const base = ld_doc(
        {.messages = msg_d("   <component name='C' />\n"
                           "   <group name='NoBase' required='N'>\n" +
                           fref("BaseLen") + fref("BaseData") + "   </group>\n"),
         .components = "  <component name='C'>\n" + fref("BaseLen") + "  </component>\n",
         .fields = field_def(7010, "BaseLen", "LENGTH") + field_def(7020, "Tail", "STRING") +
                   field_def(7011, "BaseData", "DATA") + field_def(7100, "NoBase", "NUMINGROUP")});
    auto const p = probe(base, overlay_doc(extend_c(fref("VenueData"),
                                                    " <fields>\n" + kNewData() + " </fields>\n")));
    expect_pair_refused(p, "7010", "component / paired later");
}

TEST(OverlayRefusalW3XmlLengthData, ComponentNewLengthBeforeABaseData) {
    std::string const base =
        ld_doc({.messages = msg_d("   <component name='C' />\n"),
                .components = "  <component name='C'>\n" + fref("Text") + "  </component>\n",
                .fields = field_def(7011, "BaseData", "DATA") + field_def(7020, "Tail", "STRING")});
    auto const p = probe(base, overlay_doc(extend_c(fref("VenueLen") + fref("BaseData"),
                                                    " <fields>\n" + kNewLen() + " </fields>\n")));
    expect_pair_refused(p, "7011", "component / new Length");
}

// non-strict container (message), a group between
std::string kNoBaseGroup() {
    return "   <group name='NoBase' required='N'>\n" + fref("BaseTag") + "   </group>\n";
}
std::string kNoBaseFields() {
    return field_def(7100, "NoBase", "NUMINGROUP") + field_def(7101, "BaseTag", "STRING");
}

TEST(OverlayRefusalW3XmlLengthData, MessageGroupBetweenNewDataAfterAnUnpairedBaseLength) {
    std::string const base =
        ld_doc({.messages = msg_d(fref("BaseLen") + kNoBaseGroup()),
                .components = {},
                .fields = field_def(7010, "BaseLen", "LENGTH") + kNoBaseFields()});
    auto const p = probe(base, overlay_doc(extend_d(fref("VenueData"),
                                                    " <fields>\n" + kNewData() + " </fields>\n")));
    expect_pair_refused(p, "7010", "message, group between / unpaired");
}

TEST(OverlayRefusalW3XmlLengthData, MessageGroupBetweenNewDataAfterALengthPairedEarlierLoads) {
    std::string const base =
        ld_doc({.messages = msg_d(fref("BaseLen") + kNoBaseGroup()),
                .components = {},
                .fields = field_def(7010, "BaseLen", "LENGTH") +
                          field_def(7011, "BaseData", "DATA") + kNoBaseFields()});
    auto const p = probe(base, overlay_doc(extend_d(fref("VenueData"),
                                                    " <fields>\n" + kNewData() + " </fields>\n")));
    expect_relation_unchanged(base, p, "message, group between / paired earlier");
}

std::string kLaterPair() {
    return "  <message name='ExecutionReport' msgtype='8' msgcat='app'>\n"
           "   <component name='C2' />\n"
           "  </message>\n";
}
std::string kLaterPairComp() {
    return "  <component name='C2'>\n" + fref("BaseLen") + fref("BaseData") + "  </component>\n";
}

TEST(OverlayRefusalW3XmlLengthData, MessageGroupBetweenNewDataTakesALengthPairedLater) {
    std::string const base =
        ld_doc({.messages = msg_d(fref("BaseLen") + kNoBaseGroup()) + kLaterPair(),
                .components = kLaterPairComp(),
                .fields = field_def(7010, "BaseLen", "LENGTH") + field_def(7020, "Tail", "STRING") +
                          field_def(7011, "BaseData", "DATA") + kNoBaseFields()});
    auto const p = probe(base, overlay_doc(extend_d(fref("VenueData"),
                                                    " <fields>\n" + kNewData() + " </fields>\n")));
    expect_pair_refused(p, "7010", "message, group between / paired later");
}

// An append-only overlay can put a group between a new Length and a base Data only
// by appending the group as well; its NumInGroup is a base field.
TEST(OverlayRefusalW3XmlLengthData, MessageGroupBetweenNewLengthBeforeABaseData) {
    std::string const base =
        ld_doc({.messages = msg_d(fref("Text")),
                .components = {},
                .fields = field_def(7011, "BaseData", "DATA") + kNoBaseFields()});
    auto const p =
        probe(base, overlay_doc(extend_d(fref("VenueLen") + kNoBaseGroup() + fref("BaseData"),
                                         " <fields>\n" + kNewLen() + " </fields>\n")));
    expect_pair_refused(p, "7011", "message, group between / new Length");
}

// non-strict container (message), an overlay component between
TEST(OverlayRefusalW3XmlLengthData, MessageComponentBetweenNewDataAfterAnUnpairedBaseLength) {
    std::string const base = ld_doc(
        {.messages = msg_d(fref("BaseLen")),
         .components = {},
         .fields = field_def(7010, "BaseLen", "LENGTH") + field_def(7020, "Tail", "STRING")});
    auto const p =
        probe(base, overlay_doc(extend_d(
                        "   <component name='VenueComp' />\n" + fref("VenueData"),
                        kVenueComp() + " <fields>\n" + kNewData() + kVenueTag() + " </fields>\n")));
    expect_pair_refused(p, "7010", "message, component between / unpaired");
}

TEST(OverlayRefusalW3XmlLengthData, MessageComponentBetweenNewDataAfterALengthPairedEarlierLoads) {
    std::string const base =
        ld_doc({.messages = msg_d(fref("BaseLen")),
                .components = {},
                .fields = field_def(7010, "BaseLen", "LENGTH") +
                          field_def(7011, "BaseData", "DATA") + field_def(7020, "Tail", "STRING")});
    auto const p =
        probe(base, overlay_doc(extend_d(
                        "   <component name='VenueComp' />\n" + fref("VenueData"),
                        kVenueComp() + " <fields>\n" + kNewData() + kVenueTag() + " </fields>\n")));
    expect_relation_unchanged(base, p, "message, component between / paired earlier");
}

TEST(OverlayRefusalW3XmlLengthData, MessageComponentBetweenNewDataTakesALengthPairedLater) {
    std::string const base = ld_doc(
        {.messages = msg_d(fref("BaseLen")) + kLaterPair(),
         .components = kLaterPairComp(),
         .fields = field_def(7010, "BaseLen", "LENGTH") + field_def(7020, "Tail", "STRING") +
                   field_def(7011, "BaseData", "DATA") + field_def(7021, "Tail2", "STRING")});
    auto const p =
        probe(base, overlay_doc(extend_d(
                        "   <component name='VenueComp' />\n" + fref("VenueData"),
                        kVenueComp() + " <fields>\n" + kNewData() + kVenueTag() + " </fields>\n")));
    expect_pair_refused(p, "7010", "message, component between / paired later");
}

TEST(OverlayRefusalW3XmlLengthData, MessageComponentBetweenNewLengthBeforeABaseData) {
    std::string const base =
        ld_doc({.messages = msg_d(fref("Text")),
                .components = {},
                .fields = field_def(7011, "BaseData", "DATA") + field_def(7020, "Tail", "STRING")});
    auto const p =
        probe(base, overlay_doc(extend_d(
                        fref("VenueLen") + "   <component name='VenueComp' />\n" + fref("BaseData"),
                        kVenueComp() + " <fields>\n" + kNewLen() + kVenueTag() + " </fields>\n")));
    expect_pair_refused(p, "7011", "message, component between / new Length");
}

// ── R-4 and R-3 kinds at their other sites ───────────────────────────────────
// The rows above reach each kind at one site; these reach the kind's other sites.

TEST(OverlayRefusalW3Xml, DuplicateChildUnderAMatchedDefinition) {
    auto const p = probe(base_doc(), overlay_doc(extend_d(fref("Account") + fref("Account"))));
    expect_refused_no_origin<overlay_conflict_error>(
        p, {"duplicate within the overlay", "<field name=\"Account\">", "<message msgtype=\"D\">"},
        "duplicate child");
}

TEST(OverlayRefusalW3Xml, DuplicateValueUnderAMatchedField) {
    auto const p = probe(base_doc(), overlay_doc(" <fields>\n"
                                                 "  <field number='54' name='Side' type='CHAR'>\n"
                                                 "   <value enum='Z' description='VENUE_CROSS' />\n"
                                                 "   <value enum='Z' description='VENUE_CROSS' />\n"
                                                 "  </field>\n"
                                                 " </fields>\n"));
    expect_refused_no_origin<overlay_conflict_error>(
        p,
        {"duplicate within the overlay", "<value enum=\"Z\">",
         R"(<field number="54" name="Side">)"},
        "duplicate value");
}

TEST(OverlayRefusalW3Xml, TwoNewFieldsWithOneName) {
    auto const p =
        probe(base_doc(), overlay_doc(" <fields>\n" + field_def(9001, "VenueX", "STRING") +
                                      field_def(9002, "VenueX", "STRING") + " </fields>\n"));
    expect_refused_no_origin<overlay_conflict_error>(
        p, {"two new fields with one name", "name \"VenueX\" twice"}, "two new fields, one name");
}

// `open` is the overlay's root start tag; `shown` is how the message renders the
// attribute that differs.
void version_row(std::string_view open, std::string_view shown, std::string const& row) {
    auto const p = probe(base_doc(), std::string{open} + "</fix>\n");
    expect_refused_no_origin<overlay_conflict_error>(p, {"version mismatch", shown}, row);
}

TEST(OverlayRefusalW3Xml, VersionMismatchOnTypeMajorOrServicepack) {
    version_row("<fix type='FIXT' major='4' minor='4' servicepack='0'>\n", "type=\"FIXT\"", "type");
    version_row("<fix type='FIX' major='5' minor='4' servicepack='0'>\n", "major=\"5\"", "major");
    version_row("<fix type='FIX' major='4' minor='4' servicepack='1'>\n", "servicepack=\"1\"",
                "servicepack");
}

TEST(OverlayRefusalW3Xml, VersionMismatchOnAnAbsentEmptyOrMalformedNumber) {
    version_row("<fix type='FIX' minor='4' servicepack='0'>\n", "major=\"\"", "absent major");
    version_row("<fix type='FIX' major='4' minor='' servicepack='0'>\n", "minor=\"\"",
                "empty minor");
    version_row("<fix type='FIX' major='4x' minor='4' servicepack='0'>\n", "major=\"4x\"",
                "trailing junk");
    version_row("<fix type='FIX' major='-4' minor='4' servicepack='0'>\n", "major=\"-4\"",
                "negative major");
    version_row("<fix type='FIX' major='4x' servicepack='0'>\n", "minor=\"\"",
                "malformed major, absent minor");
}

// Control: `servicepack` is optional and reads as 0, the base's value.
TEST(OverlayRefusalW3Xml, AnOverlayWithoutServicepackLoads) {
    ot::expect_loaded_at_prediction(
        probe(base_doc(), "<fix type='FIX' major='4' minor='4'>\n</fix>\n"), "no servicepack");
}

// A component no message inlines, reaching Symbol(55) through Instrument: only its
// own level changes when the overlay extends it.
constexpr std::string_view kLonely =
    "  <component name='Lonely'>\n"
    "   <component name='Instrument' required='N' />\n"
    "  </component>\n";

TEST(OverlayRefusalW3Xml, TagTwiceAtAComponentLevel) {
    auto const p = probe(base_doc({}, kLonely),
                         overlay_doc(" <components>\n  <component name='Lonely'>\n" +
                                     fref("Symbol") + "  </component>\n </components>\n"));
    expect_refused_no_origin<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 55", "<component name=\"Lonely\">"},
        "component level");
}

// The matched group NoAllocs gains a new component that reaches AllocAccount(79),
// which the group declares; NewOrderSingle's own level is unchanged.
TEST(OverlayRefusalW3Xml, TagTwiceAtAGroupLevel) {
    auto const p =
        probe(base_doc(),
              overlay_doc(extend_d("   <group name='NoAllocs' required='N'>\n"
                                   "    <component name='VenueAllocComp' required='N' />\n"
                                   "   </group>\n",
                                   " <components>\n  <component name='VenueAllocComp'>\n" +
                                       fref("AllocAccount") + "  </component>\n </components>\n")));
    expect_refused_no_origin<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 79", "<group name=\"NoAllocs\">"}, "group level");
}

// TestReqID(112) twice at NewOrderSingle's level, which in the base lacks it and
// holds larger tags.
TEST(OverlayRefusalW3Xml, TagTwiceWhereTheBaseLevelLacksTheTag) {
    auto const p = probe(
        base_doc(), overlay_doc(extend_d(
                        fref("TestReqID") + "   <component name='VenueTRComp' required='N' />\n",
                        " <components>\n  <component name='VenueTRComp'>\n" + fref("TestReqID") +
                            "  </component>\n </components>\n")));
    expect_refused_no_origin<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 112", "msgtype=\"D\""},
        "tag absent from the base level");
}

// The base has a <trailer>: the overlay's trailer merges into it, and every message
// is checked.
TEST(OverlayRefusalW3Xml, TrailerAdditionWhoseTagAMessageBodyHas) {
    auto const p = probe(base_doc(), overlay_doc(" <trailer>\n"
                                                 "  <field name='Text' required='N' />\n"
                                                 " </trailer>\n"));
    expect_refused_no_origin<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 58", "msgtype=\"D\""}, "trailer addition");
}

// A base whose <messages> is empty and whose header holds a group: the merged walk
// visits the header group, the base walk does not.
std::string header_group_base() {
    return std::string{kOpen} +
           " <header>\n"
           "  <field name='BeginString' required='Y' />\n"
           "  <group name='NoHops' required='N'>\n"
           "   <field name='HopCompID' required='N' />\n"
           "  </group>\n"
           " </header>\n"
           " <messages>\n"
           " </messages>\n"
           " <fields>\n" +
           field_def(8, "BeginString", "STRING") + field_def(11, "ClOrdID", "STRING") +
           field_def(627, "NoHops", "NUMINGROUP") + field_def(628, "HopCompID", "STRING") +
           " </fields>\n</fix>\n";
}

TEST(OverlayRefusalW3Xml, TagTwiceInAHeaderGroupTheBaseNeverWalks) {
    auto const p = probe(header_group_base(),
                         overlay_doc(" <header>\n"
                                     "  <group name='NoHops' required='N'>\n"
                                     "   <component name='VenueHopComp' required='N' />\n"
                                     "  </group>\n"
                                     " </header>\n"
                                     " <messages>\n"
                                     "  <message name='NewOrderSingle' msgtype='D' msgcat='app'>\n"
                                     "   <field name='ClOrdID' required='Y' />\n"
                                     "  </message>\n"
                                     " </messages>\n"
                                     " <components>\n"
                                     "  <component name='VenueHopComp'>\n"
                                     "   <field name='HopCompID' required='N' />\n"
                                     "  </component>\n"
                                     " </components>\n"));
    expect_refused_no_origin<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 628", "<group name=\"NoHops\">"}, "header group");
}

// ── loader pins at the merge's other sites ───────────────────────────────────

// An unparsable `number` gives the field no match key, so it is appended as new; the
// loader then refuses the spliced document.
TEST(OverlayRefusalW3XmlPins, UnparsableFieldNumberIsTheLoadersError) {
    for (std::string const number : {"abc", "0"}) {
        std::string const def =
            "  <field number='" + number + "' name='VenueBad' type='STRING' />\n";
        std::string const want = "<field number=\"" + number + "\"> non-numeric or out-of-range";
        auto const p = probe(base_doc(), overlay_doc(" <fields>\n" + def + " </fields>\n"));
        expect_refused_no_origin<xml_parse_error>(p, {want}, "number=" + number);
    }
}

TEST(OverlayRefusalW3XmlPins, UnknownComponentReferenceIsTheLoadersError) {
    auto const p =
        probe(base_doc(), overlay_doc(extend_d("   <component name='Nope' required='N' />\n")));
    expect_refused_no_origin<xml_parse_error>(
        p, {"<component name=\"Nope\"> not defined in <components> block"}, "unknown component");
}

TEST(OverlayRefusalW3XmlPins, UnknownGroupReferenceIsTheLoadersError) {
    auto const p =
        probe(base_doc(), overlay_doc(extend_d("   <group name='NoNope' required='N'>\n" +
                                               fref("Account") + "   </group>\n")));
    expect_refused_no_origin<xml_parse_error>(
        p, {"<group name=\"NoNope\"> has no matching <field> declaration"}, "unknown group");
}

// ── R-5 guards: caps (each cap + 1 refused, each cap admitted) ───────────────

std::string padded_overlay(std::size_t total) {
    std::string const head{kOpen};
    std::string const tail = "</fix>\n";
    std::string s = head;
    s.append(total - head.size() - tail.size(), ' ');
    s += tail;
    return s;
}

TEST(OverlayRefusalW3XmlCaps, ByteCapPlusOneStringForm) {
    auto const p = probe(base_doc(), padded_overlay(ov::kMaxOverlayBytes + 1));
    expect_refused<overlay_limit_error>(p, {"byte cap", std::to_string(ov::kMaxOverlayBytes)},
                                        "bytes cap+1 (string)");
}

TEST(OverlayRefusalW3XmlCaps, ByteCapPlusOnePathForm) {
    ot::temp_file const b{base_doc()};
    ot::temp_file const o{padded_overlay(ov::kMaxOverlayBytes + 1)};
    auto const p = ov::probe_xml_overlay(b.path(), o.path(), mr());
    expect_refused<overlay_limit_error>(p, {"byte cap", std::to_string(ov::kMaxOverlayBytes)},
                                        "bytes cap+1 (path)");
}

TEST(OverlayRefusalW3XmlCaps, ByteCapAtCapLoadsThroughBothForms) {
    std::string const overlay = padded_overlay(ov::kMaxOverlayBytes);
    ASSERT_EQ(overlay.size(), ov::kMaxOverlayBytes);
    ot::expect_loaded_at_prediction(probe(base_doc(), overlay), "bytes at cap (string)");
    ot::temp_file const b{base_doc()};
    ot::temp_file const o{overlay};
    ot::expect_loaded_at_prediction(ov::probe_xml_overlay(b.path(), o.path(), mr()),
                                    "bytes at cap (path)");
}

// A new message whose body nests groups so that the deepest element sits at `depth`
// (the root is level 1).
std::string nested_overlay(std::size_t depth) {
    std::size_t const groups = depth - 4;  // fix, messages, message, ..., the innermost field
    std::string body = " <messages>\n  <message name='VenueDeep' msgtype='U9' msgcat='app'>\n";
    for (std::size_t i = 0; i < groups; ++i) {
        body += "<group name='NoDeep" + std::to_string(i) + "' required='N'>\n";
    }
    body += "<field name='VenueTag' required='N' />\n";
    for (std::size_t i = 0; i < groups; ++i) {
        body += "</group>\n";
    }
    body += "  </message>\n </messages>\n <fields>\n";
    for (std::size_t i = 0; i < groups; ++i) {
        body += field_def(20000 + static_cast<int>(i), "NoDeep" + std::to_string(i), "NUMINGROUP");
    }
    body += field_def(9102, "VenueTag", "STRING") + " </fields>\n";
    return overlay_doc(body);
}

TEST(OverlayRefusalW3XmlCaps, DepthCapPlusOne) {
    auto const p = probe(base_doc(), nested_overlay(ov::kMaxDepth + 1));
    expect_refused<overlay_limit_error>(p, {"depth cap", std::to_string(ov::kMaxDepth)},
                                        "depth cap+1");
}

TEST(OverlayRefusalW3XmlCaps, DepthAtCapLoads) {
    ot::expect_loaded_at_prediction(probe(base_doc(), nested_overlay(ov::kMaxDepth)),
                                    "depth at cap");
}

std::string new_fields_overlay(std::size_t n) {
    std::string body = " <fields>\n";
    for (std::size_t i = 0; i < n; ++i) {
        body += field_def(20000 + static_cast<int>(i), "VenueF" + std::to_string(i), "STRING");
    }
    return overlay_doc(body + " </fields>\n");
}

std::string new_components_overlay(std::size_t n) {
    std::string body = " <components>\n";
    for (std::size_t i = 0; i < n; ++i) {
        body += "  <component name='VenueC" + std::to_string(i) + "'>\n  </component>\n";
    }
    return overlay_doc(body + " </components>\n");
}

std::string new_messages_overlay(std::size_t n) {
    std::string body = " <messages>\n";
    for (std::size_t i = 0; i < n; ++i) {
        body += "  <message name='VenueM" + std::to_string(i) + "' msgtype='U" +
                std::to_string(100 + i) + "' msgcat='app'>\n  </message>\n";
    }
    return overlay_doc(body + " </messages>\n");
}

std::string new_values_overlay(std::size_t n) {
    std::string body = " <fields>\n  <field number='20000' name='VenueEnum' type='STRING'>\n";
    for (std::size_t i = 0; i < n; ++i) {
        body += "   <value enum='V" + std::to_string(i) + "' description='D" + std::to_string(i) +
                "' />\n";
    }
    return overlay_doc(body + "  </field>\n </fields>\n");
}

TEST(OverlayRefusalW3XmlCaps, NewFieldCapPlusOne) {
    expect_refused<overlay_limit_error>(
        probe(base_doc(), new_fields_overlay(ov::kMaxNewFields + 1)),
        {"new field definitions cap", "1024"}, "fields cap+1");
}
TEST(OverlayRefusalW3XmlCaps, NewFieldAtCapLoads) {
    ot::expect_loaded_at_prediction(probe(base_doc(), new_fields_overlay(ov::kMaxNewFields)),
                                    "fields at cap");
}
// A base with no <header> and no <fields>: the overlay's <fields> is a container the
// base lacks, and its fields count toward the new field cap.
std::string fieldless_base() { return std::string{kOpen} + " <messages>\n </messages>\n</fix>\n"; }

TEST(OverlayRefusalW3XmlCaps, NewFieldCapPlusOneInACreatedFields) {
    expect_refused_no_origin<overlay_limit_error>(
        probe(fieldless_base(), new_fields_overlay(ov::kMaxNewFields + 1)),
        {"new field definitions cap", "1024"}, "created <fields> cap+1");
}
TEST(OverlayRefusalW3XmlCaps, NewComponentCapPlusOne) {
    expect_refused<overlay_limit_error>(
        probe(base_doc(), new_components_overlay(ov::kMaxNewComponents + 1)),
        {"new component definitions cap", "64"}, "components cap+1");
}
TEST(OverlayRefusalW3XmlCaps, NewComponentAtCapLoads) {
    ot::expect_loaded_at_prediction(
        probe(base_doc(), new_components_overlay(ov::kMaxNewComponents)), "components at cap");
}
TEST(OverlayRefusalW3XmlCaps, NewMessageCapPlusOne) {
    expect_refused<overlay_limit_error>(
        probe(base_doc(), new_messages_overlay(ov::kMaxNewMessages + 1)),
        {"new message definitions cap", "64"}, "messages cap+1");
}
TEST(OverlayRefusalW3XmlCaps, NewMessageAtCapLoads) {
    ot::expect_loaded_at_prediction(probe(base_doc(), new_messages_overlay(ov::kMaxNewMessages)),
                                    "messages at cap");
}
TEST(OverlayRefusalW3XmlCaps, EnumValueCapPlusOne) {
    expect_refused<overlay_limit_error>(
        probe(base_doc(), new_values_overlay(ov::kMaxNewEnumValues + 1)),
        {"added enum values cap", "4096"}, "enum values cap+1");
}
TEST(OverlayRefusalW3XmlCaps, EnumValueAtCapLoads) {
    ot::expect_loaded_at_prediction(probe(base_doc(), new_values_overlay(ov::kMaxNewEnumValues)),
                                    "enum values at cap");
}

// `appended` reference elements spread over new messages (each referencing distinct
// new fields), plus `merged` identical redeclarations or promotions of references
// NewOrderSingle already has.
std::string references_overlay(std::size_t appended, std::size_t merged) {
    // Enough per message that the appended-only cap + 1 row stays within the
    // new-message cap.
    constexpr std::size_t kPerMessage = 130;
    static constexpr std::string_view kMergeable[] = {
        "   <field name='ClOrdID' required='Y' />\n", "   <field name='Account' required='Y' />\n",
        "   <field name='Side' required='Y' />\n", "   <field name='Text' required='N' />\n",
        "   <component name='Instrument' required='Y' />\n"};
    EXPECT_LE(merged, std::size(kMergeable));
    std::string body = " <messages>\n  <message name='NewOrderSingle' msgtype='D' msgcat='app'>\n";
    for (std::size_t i = 0; i < merged; ++i) {
        body += kMergeable[i];
    }
    body += "  </message>\n";
    for (std::size_t m = 0; appended > m * kPerMessage; ++m) {
        body += "  <message name='VenueM" + std::to_string(m) + "' msgtype='U" +
                std::to_string(100 + m) + "' msgcat='app'>\n";
        for (std::size_t i = m * kPerMessage; i < std::min(appended, (m + 1) * kPerMessage); ++i) {
            body += fref("VenueF" + std::to_string(i % kPerMessage));
        }
        body += "  </message>\n";
    }
    body += " </messages>\n <fields>\n";
    for (std::size_t i = 0; i < kPerMessage; ++i) {
        body += field_def(20000 + static_cast<int>(i), "VenueF" + std::to_string(i), "STRING");
    }
    return overlay_doc(body + " </fields>\n");
}

TEST(OverlayRefusalW3XmlCaps, ReferenceCapPlusOne) {
    expect_refused<overlay_limit_error>(
        probe(base_doc(), references_overlay(ov::kMaxReferences + 1, 0)),
        {"reference elements cap", "8192"}, "references cap+1");
}
TEST(OverlayRefusalW3XmlCaps, ReferenceAtCapLoads) {
    ot::expect_loaded_at_prediction(probe(base_doc(), references_overlay(ov::kMaxReferences, 0)),
                                    "references at cap");
}

// (cap − k) appended plus (k + 1) merged in place reaches cap + 1 only if the
// merged-in-place references count.
constexpr std::size_t kMergedK = 3;
TEST(OverlayRefusalW3XmlCaps, MergedInPlaceReferencesCountTowardsTheCap) {
    expect_refused<overlay_limit_error>(
        probe(base_doc(), references_overlay(ov::kMaxReferences - kMergedK, kMergedK + 1)),
        {"reference elements cap", "8192"}, "merged-in-place cap+1");
}
TEST(OverlayRefusalW3XmlCaps, MergedInPlaceMixAtTheCapLoads) {
    ot::expect_loaded_at_prediction(
        probe(base_doc(), references_overlay(ov::kMaxReferences - kMergedK, kMergedK)),
        "merged-in-place at cap");
}

TEST(OverlayRefusalW3XmlCaps, Doctype) {
    auto const p = probe(base_doc(), "<!DOCTYPE fix [<!ENTITY x 'y'>]>\n" + overlay_doc({}));
    expect_refused<overlay_limit_error>(p, {"DOCTYPE"}, "doctype");
}

// ── R-5 guards: the merged-graph walk ────────────────────────────────────────

std::string kCycleOverlay() {
    return " <components>\n"
           "  <component name='Instrument'>\n"
           "   <component name='VenueLoop' required='N' />\n"
           "  </component>\n"
           "  <component name='VenueLoop'>\n"
           "   <component name='Instrument' required='N' />\n"
           "  </component>\n"
           " </components>\n";
}

TEST(OverlayRefusalW3XmlWalk, CycleClosingThroughABaseComponent) {
    auto const p = probe(base_doc(), overlay_doc(kCycleOverlay()));
    expect_refused<xml_parse_error>(
        p, {"component reference cycle", "component Instrument", "component VenueLoop"}, "cycle");
}

// Two cycles: the first in walk order closes under ExecutionReport (through Outer),
// the second under NewOrderSingle. The message names the first only.
TEST(OverlayRefusalW3XmlWalk, TwoCyclesNameTheFirstInWalkOrder) {
    auto const p = probe(base_doc(), overlay_doc(" <components>\n"
                                                 "  <component name='Parties'>\n"
                                                 "   <component name='VenueRing' required='N' />\n"
                                                 "  </component>\n"
                                                 "  <component name='VenueRing'>\n"
                                                 "   <component name='Parties' required='N' />\n"
                                                 "  </component>\n"
                                                 "  <component name='Instrument'>\n"
                                                 "   <component name='VenueLoop' required='N' />\n"
                                                 "  </component>\n"
                                                 "  <component name='VenueLoop'>\n"
                                                 "   <component name='Instrument' required='N' />\n"
                                                 "  </component>\n"
                                                 " </components>\n"));
    expect_refused_no_origin<xml_parse_error>(
        p,
        {"component reference cycle",
         "component Parties -> component VenueRing -> component Parties"},
        "two cycles");
    EXPECT_EQ(ot::refusal_of(p).what.find("VenueLoop"), std::string::npos)
        << "two cycles: the message must not name the second cycle: " << ot::refusal_of(p).what;
}

// The loader's own refusals after the splice: characterization pins.
TEST(OverlayRefusalW3XmlPins, BaseWithoutMessagesIsTheLoadersError) {
    std::string const base = std::string{kOpen} + " <fields>\n" +
                             field_def(8, "BeginString", "STRING") + " </fields>\n</fix>\n";
    expect_refused_no_origin<xml_parse_error>(
        probe(base, overlay_doc({})), {"missing <messages> block under <fix>"}, "no <messages>");
}

TEST(OverlayRefusalW3XmlPins, BaseWithoutFieldsIsTheLoadersError) {
    expect_refused_no_origin<xml_parse_error>(probe(fieldless_base(), overlay_doc({})),
                                              {"missing <fields> block under <fix>"},
                                              "no <fields>");
}

TEST(OverlayRefusalW3XmlPins, UnknownReferenceIsTheLoadersError) {
    auto const p = probe(base_doc(), overlay_doc(extend_d(fref("Nope"))));
    expect_refused<xml_parse_error>(p, {"<field name=\"Nope\"> not declared"}, "unknown ref");
}

TEST(OverlayRefusalW3XmlPins, UnknownFieldTypeIsTheLoadersError) {
    auto const p =
        probe(base_doc(),
              overlay_doc(" <fields>\n" + field_def(9001, "VenueX", "BOGUS") + " </fields>\n"));
    expect_refused<xml_parse_error>(p, {"<field type=\"BOGUS\">"}, "unknown type");
}

TEST(OverlayRefusalW3XmlPins, GroupDelimiterCollisionTheMergeCreates) {
    auto const p =
        probe(base_doc(),
              overlay_doc(extend_d("   <group name='NoAllocs' required='N'>\n"
                                   "    <group name='NoVenueNested' required='N'>\n"
                                   "     <field name='AllocAccount' required='N' />\n"
                                   "    </group>\n"
                                   "   </group>\n",
                                   " <fields>\n" + field_def(9200, "NoVenueNested", "NUMINGROUP") +
                                       " </fields>\n")));
    expect_refused<group_delimiter_collision_error>(p, {"nested group 9200"}, "delim collision");
}

// The doubling bomb (A-001): C_n = { component C_{n-1}; group NoG_n { field F_n;
// component C_{n-1} } }, C_0 = the base's Instrument, as many levels as the new
// component cap allows.
std::string doubling_overlay() {
    std::string comps = " <components>\n";
    std::string fields = " <fields>\n";
    for (std::size_t n = 1; n < ov::kMaxNewComponents; ++n) {
        std::string const prev = n == 1 ? "Instrument" : "VenueC" + std::to_string(n - 1);
        comps += "  <component name='VenueC";
        comps += std::to_string(n);
        comps += "'>\n   <component name='";
        comps += prev;
        comps += "' required='N' />\n   <group name='NoVenueG";
        comps += std::to_string(n);
        comps += "' required='N'>\n    <field name='VenueF";
        comps += std::to_string(n);
        comps += "' required='N' />\n    <component name='";
        comps += prev;
        comps += "' required='N' />\n   </group>\n  </component>\n";
        fields +=
            field_def(20000 + static_cast<int>(n), "NoVenueG" + std::to_string(n), "NUMINGROUP");
        fields += field_def(21000 + static_cast<int>(n), "VenueF" + std::to_string(n), "STRING");
    }
    return overlay_doc(comps + " </components>\n" + fields + " </fields>\n");
}

// Two empty-bodied chains, each level referencing both chains' previous level.
std::string empty_chains_overlay() {
    std::string comps =
        " <components>\n  <component name='VenueA0'>\n  </component>\n"
        "  <component name='VenueB0'>\n  </component>\n";
    for (std::size_t n = 1; 2 * (n + 1) <= ov::kMaxNewComponents; ++n) {
        for (char const c : {'A', 'B'}) {
            comps += std::string{"  <component name='Venue"} + c + std::to_string(n) +
                     "'>\n"
                     "   <component name='VenueA" +
                     std::to_string(n - 1) +
                     "' required='N' />\n"
                     "   <component name='VenueB" +
                     std::to_string(n - 1) +
                     "' required='N' />\n"
                     "  </component>\n";
        }
    }
    return overlay_doc(comps + " </components>\n");
}

TEST(OverlayRefusalW3XmlWalk, DoublingBombRefusedByTheBudget) {
    auto const p = probe(base_doc(), doubling_overlay());
    expect_refused<overlay_limit_error>(p, {"expansion budget"}, "doubling");
    expect_origin(p, ov::refusal_origin::budget, "doubling");
}

TEST(OverlayRefusalW3XmlWalk, TwoEmptyChainsRefusedByTheBudget) {
    auto const p = probe(base_doc(), empty_chains_overlay());
    expect_refused<overlay_limit_error>(p, {"expansion budget"}, "empty chains");
    expect_origin(p, ov::refusal_origin::budget, "empty chains");
}

// Header expansion: a base with an empty <messages>, an overlay whose
// header holds nested groups that each reference one large component. The
// declared header store then holds BeginString, both NumInGroup tags and every
// field of the component (the visited-set walk, research R-7). The nested group
// comes first in NoVenueH1, so NoVenueH1's delimiter is NoVenueH2's count tag, not
// the component's first field that NoVenueH2 starts with: a nested group whose
// delimiter equals an enclosing group's is refused at load (W2 D-686-1).
TEST(OverlayRefusalW3XmlWalk, HeaderExpansionLoadsAtThePrediction) {
    std::string const base = std::string{kOpen} +
                             " <header>\n  <field name='BeginString' required='Y' />\n"
                             " </header>\n <messages>\n </messages>\n <fields>\n" +
                             field_def(8, "BeginString", "STRING") + " </fields>\n</fix>\n";
    std::string big = "  <component name='VenueBig'>\n";
    std::string fields = " <fields>\n";
    for (int i = 0; i < 256; ++i) {
        big += fref("VenueBigF" + std::to_string(i));
        fields += field_def(20000 + i, "VenueBigF" + std::to_string(i), "STRING");
    }
    big += "  </component>\n";
    fields += field_def(21001, "NoVenueH1", "NUMINGROUP") +
              field_def(21002, "NoVenueH2", "NUMINGROUP") + " </fields>\n";
    std::string const overlay = overlay_doc(
        " <header>\n"
        "  <group name='NoVenueH1' required='N'>\n"
        "   <group name='NoVenueH2' required='N'>\n"
        "    <component name='VenueBig' required='N' />\n"
        "   </group>\n"
        "   <component name='VenueBig' required='N' />\n"
        "  </group>\n"
        " </header>\n <components>\n" +
        big + " </components>\n" + fields);
    auto const p = probe(base, overlay);
    ot::expect_loaded_at_prediction(p, "header expansion");
    ASSERT_TRUE(p.dictionary.has_value());
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
    auto const* h = fixpp::dict::dictionary_test_access::handle(*p.dictionary);
    ASSERT_NE(h, nullptr);
    std::vector<std::uint16_t> expected{8, 21001, 21002};
    for (int i = 0; i < 256; ++i) {
        expected.push_back(static_cast<std::uint16_t>(20000 + i));
    }
    std::ranges::sort(expected);
    std::vector<std::uint16_t> const got(h->header_tags_.begin(), h->header_tags_.end());
    EXPECT_EQ(got, expected) << "header expansion: the declared header store";
}

// ── side tables past the 16-bit width (098 N-3; its fit retired by 102 D2) ───

// 102-dict-width-multichar-type (tasks T013): the rows whose start or count passes 65535 load,
// and the definition past it returns its own members.

// The tags of a FieldRef run, in order.
std::vector<std::uint16_t> run_tags_102(std::span<fixpp::dict::FieldRef const> run) {
    std::vector<std::uint16_t> out;
    out.reserve(run.size());
    for (auto const& fr : run) {
        out.push_back(fr.tag);
    }
    return out;
}

// `count` consecutive tags from `first`.
std::vector<std::uint16_t> numbered_tags_102(int first, int count) {
    std::vector<std::uint16_t> out;
    out.reserve(static_cast<std::size_t>(std::max(count, 0)));
    for (int i = 0; i < count; ++i) {
        out.push_back(static_cast<std::uint16_t>(first + i));
    }
    return out;
}

// Every base group NoSG_i (NumInGroup tag 10000 + i) returns its own member SGF_i
// (11000 + i); returns the number that do not and describes the first.
std::size_t base_groups_wrong_102(Dictionary const& d, std::string& first) {
    std::size_t wrong = 0;
    for (int i = 0; i < kGroups; ++i) {
        auto const no_tag = static_cast<std::uint16_t>(10000 + i);
        auto const got = run_tags_102(d.group_fields(no_tag));
        if (got != std::vector<std::uint16_t>{static_cast<std::uint16_t>(11000 + i)}) {
            if (wrong == 0) {
                first = "group " + std::to_string(no_tag) + ": " + std::to_string(got.size()) +
                        " members, the first " +
                        (got.empty() ? std::string{"-"} : std::to_string(got.front()));
            }
            ++wrong;
        }
    }
    return wrong;
}

TEST(OverlayRefusalW3XmlSideTable, ALaterBaseStartPastTheWrapLoadsWithItsOwnMembers) {
    // E0 and E1 each stay within a count of 65535; Late's start, and VenueBig's after it,
    // pass it.
    auto const p = probe(side_table_base(), side_overlay(grow_e0_e1(xml_start_push_each())));
    ot::expect_loaded_at_prediction(p, "components start");
    ASSERT_TRUE(p.dictionary.has_value()) << ot::describe(p);
    // NOLINTBEGIN(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
    EXPECT_EQ(run_tags_102(p.dictionary->component_fields("Late")), std::vector<std::uint16_t>{8});
    EXPECT_EQ(run_tags_102(p.dictionary->component_fields("VenueBig")),
              numbered_tags_102(20000, kBigFields));
    // NOLINTEND(bugprone-unchecked-optional-access)
}

TEST(OverlayRefusalW3XmlSideTable, ANewComponentWhoseCountPassesTheWrapLoadsWithItsOwnMembers) {
    int const n = xml_new_count_n();
    auto const p = probe(side_table_base(), side_overlay("  <component name='VenueHuge'>\n" +
                                                         big_groups(0, n) + "  </component>\n"));
    ot::expect_loaded_at_prediction(p, "component count");
    ASSERT_TRUE(p.dictionary.has_value()) << ot::describe(p);
    // VenueHuge expands each NoSG_i, its count tag then VenueBig's fields.
    std::vector<std::uint16_t> expected;
    for (int i = 0; i < n; ++i) {
        expected.push_back(static_cast<std::uint16_t>(10000 + i));
        auto const big = numbered_tags_102(20000, kBigFields);
        expected.insert(expected.end(), big.begin(), big.end());
    }
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
    auto const got = run_tags_102(p.dictionary->component_fields("VenueHuge"));
    EXPECT_EQ(got.size(), expected.size());
    EXPECT_TRUE(got == expected) << "VenueHuge's members are not its own";
}

TEST(OverlayRefusalW3XmlSideTable,
     ALowTaggedGroupPushingBaseGroupsPastTheWrapLoadsWithTheirOwnMembers) {
    auto const p = probe(side_table_base(), low_group_overlay(xml_low_group_n()));
    ot::expect_loaded_at_prediction(p, "groups start");
    ASSERT_TRUE(p.dictionary.has_value()) << ot::describe(p);
    std::string first;
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
    EXPECT_EQ(base_groups_wrong_102(*p.dictionary, first), 0U) << "first: " << first;
}

// Contract §6 (g): the low-tagged-group row's definitions declared in the base itself, loaded
// with no overlay. No overlay arm ever refused such a base.
std::string xml_low_group_base_only(int n) {
    std::string doc = side_table_base();
    std::string const bc = big_component_and_fields(field_def(5, "NoVenueLow", "NUMINGROUP"));
    std::size_t const cut = bc.find("@@FIELDS@@");
    std::string const component = bc.substr(0, cut);
    std::string fields = bc.substr(cut + std::string_view{"@@FIELDS@@"}.size());
    std::string_view const open = " <fields>\n";
    std::string_view const close = " </fields>\n";
    fields = fields.substr(open.size(), fields.size() - open.size() - close.size());
    std::string const message =
        "  <message name='VenueLowMsg' msgtype='Z9' msgcat='app'>\n"
        "   <group name='NoVenueLow' required='N'>\n" +
        big_groups(0, n) + "   </group>\n  </message>\n";
    doc.insert(doc.find(" </messages>\n"), message);
    doc.insert(doc.find(" </components>\n"), component);
    doc.insert(doc.find(" </fields>\n"), fields);
    return doc;
}

TEST(OverlayRefusalW3XmlSideTable, BaseGroupsPastTheWrapWithNoOverlayKeepTheirOwnMembers) {
    Dictionary const d =
        XmlLoader{}.load_from_string(xml_low_group_base_only(xml_low_group_n()), mr());
    std::string first;
    EXPECT_EQ(base_groups_wrong_102(d, first), 0U) << "first: " << first;
}

// ── guard order (N-1) ────────────────────────────────────────────────────────

TEST(OverlayRefusalW3XmlOrder, CycleIsReportedBeforeARedeclareConflict) {
    // The cycle closes through Instrument, and NewOrderSingle redeclares Symbol, which
    // it reaches through Instrument.
    auto const p = probe(base_doc(), overlay_doc(extend_d(fref("Symbol")) + kCycleOverlay()));
    expect_refused<xml_parse_error>(p, {"component reference cycle"}, "order: cycle");
}

TEST(OverlayRefusalW3XmlOrder, VersionMismatchIsReportedBeforeTheMessageCap) {
    std::string overlay = new_messages_overlay(ov::kMaxNewMessages + 1);
    overlay.replace(0, kOpen.size(), "<fix type='FIX' major='4' minor='2' servicepack='0'>\n");
    expect_refused<overlay_conflict_error>(probe(base_doc(), overlay), {"version mismatch"},
                                           "order: version");
}

// ── the budget recipe and the longest chain ──────────────────────────────────

// Step 6's total over every vendored base with an empty overlay, the QuickFIX-XML
// files of `kRuntimeDicts` and the Orchestra file; the budget is the next power of
// two at or above twice the largest (research R-5).
TEST(OverlayRefusalW3Budget, ConstantEqualsTheRecipeOverTheVendoredBases) {
    std::uint64_t largest = 0;
    for (std::string_view const name : fixpp_test_support::kRuntimeDicts) {
        std::filesystem::path const base = ot::dict_dir() / std::string{name};
        std::string const text = ot::read_file(base);
        pugi::xml_document d;
        ASSERT_TRUE(d.load_buffer(text.data(), text.size()));
        pugi::xml_node const r = d.child("fix");
        ot::temp_file const empty{
            std::string{"<fix type='"} + r.attribute("type").as_string("FIX") + "' major='" +
            r.attribute("major").as_string("") + "' minor='" + r.attribute("minor").as_string("") +
            "' servicepack='" + r.attribute("servicepack").as_string("0") + "'/>\n"};
        auto const p = ov::probe_xml_overlay(base, empty.path(), mr());
        ASSERT_TRUE(p.guards.has_value()) << name << ": " << ot::describe(p);
        // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
        std::cout << "[098 budget recipe] " << name << " step-6 total " << p.guards->merged_total
                  << '\n';
        // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
        largest = std::max(largest, p.guards->merged_total);
    }
    {
        std::filesystem::path const base = ot::dict_dir() / "orchestra" / "OrchestraFIXLatest.xml";
        std::string const text = ot::read_file(base);
        pugi::xml_document d;
        ASSERT_TRUE(d.load_buffer(text.data(), text.size()));
        ot::temp_file const empty{
            std::string{"<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/"
                        "repository' version='"} +
            d.child("fixr:repository").attribute("version").as_string("") + "'/>\n"};
        auto const p = ov::probe_orchestra_overlay(base, empty.path(), mr());
        ASSERT_TRUE(p.guards.has_value()) << "OrchestraFIXLatest.xml: " << ot::describe(p);
        // NOLINTBEGIN(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
        std::cout << "[098 budget recipe] OrchestraFIXLatest.xml step-6 total "
                  << p.guards->merged_total << '\n';
        // NOLINTEND(bugprone-unchecked-optional-access)
        // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
        largest = std::max(largest, p.guards->merged_total);
    }
    std::uint64_t const recipe = std::bit_ceil(2 * largest);
    std::cout << "[098 budget recipe] largest " << largest << ", recipe " << recipe << ", constant "
              << ov::kExpansionBudget << '\n';
    EXPECT_EQ(ov::kExpansionBudget, recipe);
}

// A long chain on the small base: new components linked one to the next through one new
// group each, the depth cap's nesting spent in the first. Its length is chosen through the
// seam's prediction, as the longest of this shape the caps and the budget admit. A chain that
// also runs through the base's own components can be deeper; `kMaxExpansionDepth` bounds it.
std::string chain_overlay(std::size_t links) {
    std::string comps = " <components>\n";
    std::string fields = " <fields>\n";
    std::size_t const nest = ov::kMaxDepth - 4;  // fix, components, component, ..., field
    comps += "  <component name='VenueK0'>\n";
    for (std::size_t i = 0; i < nest; ++i) {
        comps += "<group name='NoVenueN" + std::to_string(i) + "' required='N'>\n";
        fields +=
            field_def(22000 + static_cast<int>(i), "NoVenueN" + std::to_string(i), "NUMINGROUP");
    }
    comps += "<field name='VenueTag' required='N' />\n";
    for (std::size_t i = 0; i < nest; ++i) {
        comps += "</group>\n";
    }
    comps += "  </component>\n";
    for (std::size_t k = 1; k < links; ++k) {
        comps += "  <component name='VenueK" + std::to_string(k) +
                 "'>\n"
                 "   <group name='NoVenueK" +
                 std::to_string(k) +
                 "' required='N'>\n"
                 "    <component name='VenueK" +
                 std::to_string(k - 1) +
                 "' required='N' />\n"
                 "   </group>\n  </component>\n";
        fields +=
            field_def(23000 + static_cast<int>(k), "NoVenueK" + std::to_string(k), "NUMINGROUP");
    }
    fields += field_def(9102, "VenueTag", "STRING");
    return overlay_doc(comps + " </components>\n" + fields + " </fields>\n");
}

TEST(OverlayRefusalW3XmlBudget, LongestChainLoadsAtThePrediction) {
    std::size_t links = ov::kMaxNewComponents;
    for (; links > 1; --links) {
        auto const p = probe(base_doc(), chain_overlay(links));
        if (p.guards && p.guards->merged_total - p.guards->base_total <= ov::kExpansionBudget) {
            break;
        }
    }
    std::cout << "[098 longest chain] links " << links << '\n';
    ot::expect_loaded_at_prediction(probe(base_doc(), chain_overlay(links)), "longest chain");
}

// ══ The Orchestra column (tasks T041) ═════════════════════════════════════════
// The same kinds in Orchestra form, through `OrchestraLoader`'s seam. An Orchestra
// schema error is asserted as `orchestra_parse_error` by `typeid` equality, so a
// row expecting it fails on a plain `xml_parse_error` or an overlay error.

// The `{}` initializers let a designated initializer omit a member without
// -Wmissing-designated-field-initializers, so they are not redundant here.
// NOLINTBEGIN(readability-redundant-member-init)
struct orch_extra {
    std::string messages{};
    std::string components{};
    std::string fields{};
    std::string d_extra{};  // appended to NewOrderSingle's structure, before the trailer
    std::string groups{};
    std::string side_codes{};  // appended to SideCodeSet
};
// NOLINTEND(readability-redundant-member-init)

// The general small Orchestra base of the W-3 rows, the shape of `base_doc`:
// NewOrderSingle reaches NoPartyIDs(453) through component Parties(2001),
// ExecutionReport through Outer(2002) → Parties (a two-level chain); Instrument(1003)
// roots the doubling bomb. The header and trailer are components 1024 and 1025.
std::string orch_base_doc(orch_extra const& x = {}) {
    return std::string{kOrchOpen} +
           " <fixr:codeSets>\n"
           "  <fixr:codeSet id='54' name='SideCodeSet' type='char'>\n"
           "   <fixr:code id='54001' name='Buy' value='1' />\n"
           "   <fixr:code id='54002' name='Sell' value='2' />\n" +
           x.side_codes +
           "  </fixr:codeSet>\n"
           " </fixr:codeSets>\n"
           " <fixr:fields>\n" +
           ofield(1, "Account", "String") + ofield(8, "BeginString", "String") +
           ofield(9, "BodyLength", "Length") + ofield(10, "CheckSum", "String") +
           ofield(11, "ClOrdID", "String") + ofield(35, "MsgType", "String") +
           ofield(37, "OrderID", "String") + ofield(48, "SecurityID", "String") +
           ofield(54, "Side", "SideCodeSet") + ofield(55, "Symbol", "String") +
           ofield(58, "Text", "String") + ofield(78, "NoAllocs", "NumInGroup") +
           ofield(79, "AllocAccount", "String") + ofield(112, "TestReqID", "String") +
           ofield(448, "PartyID", "String") + ofield(453, "NoPartyIDs", "NumInGroup") + x.fields +
           " </fixr:fields>\n"
           " <fixr:components>\n" +
           ocomp(1024, "StandardHeader",
                 oref("fieldRef", 8, "required") + oref("fieldRef", 9, "required") +
                     oref("fieldRef", 35, "required")) +
           ocomp(1025, "StandardTrailer", oref("fieldRef", 10, "required")) +
           ocomp(1003, "Instrument", oref("fieldRef", 55, "required") + oref("fieldRef", 48)) +
           ocomp(2001, "Parties", oref("groupRef", 1012)) +
           ocomp(2002, "Outer", oref("componentRef", 2001)) + x.components +
           " </fixr:components>\n"
           " <fixr:groups>\n" +
           ogroup(1012, "PartyGroup", 453, oref("fieldRef", 448)) +
           ogroup(2010, "Allocs", 78, oref("fieldRef", 79)) + x.groups +
           " </fixr:groups>\n"
           " <fixr:messages>\n" +
           omsg(1, "Heartbeat", "0",
                oref("componentRef", 1024, "required") + oref("fieldRef", 112) +
                    oref("componentRef", 1025, "required")) +
           omsg(14, "NewOrderSingle", "D",
                oref("componentRef", 1024, "required") + oref("fieldRef", 11, "required") +
                    oref("fieldRef", 1) + oref("componentRef", 2001) +
                    oref("componentRef", 1003, "required") + oref("fieldRef", 54, "required") +
                    oref("groupRef", 2010) + oref("fieldRef", 58) + x.d_extra +
                    oref("componentRef", 1025, "required")) +
           omsg(9, "ExecutionReport", "8",
                oref("componentRef", 1024, "required") + oref("fieldRef", 37, "required") +
                    oref("componentRef", 2002) + oref("componentRef", 1025, "required")) +
           x.messages +
           " </fixr:messages>\n"
           "</fixr:repository>\n";
}

ov::xml_overlay_probe oprobe(std::string_view base, std::string_view overlay) {
    return ov::probe_orchestra_overlay_from_string(base, overlay, mr());
}

// The overlay's <fixr:messages> extending NewOrderSingle's structure, then `more`.
std::string extend_od(std::string_view body, std::string_view more = {}) {
    return " <fixr:messages>\n" + omsg(14, "NewOrderSingle", "D", body) + " </fixr:messages>\n" +
           std::string{more};
}

// ── R-4 conflicts (Orchestra) ────────────────────────────────────────────────

TEST(OverlayRefusalW3Orch, IdentifyingAttributeChangedFieldType) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(ofields(ofield(11, "ClOrdID", "int"))));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "<fixr:field id=\"11\"", "type=\"int\""},
        "field type");
}

TEST(OverlayRefusalW3Orch, IdentifyingAttributeChangedFieldName) {
    auto const p =
        oprobe(orch_base_doc(), orch_overlay(ofields(ofield(11, "ClientOrderID", "String"))));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "<fixr:field id=\"11\"", "name=\"ClientOrderID\""},
        "field name");
}

TEST(OverlayRefusalW3Orch, IdentifyingAttributeChangedFieldLengthId) {
    auto const p = oprobe(orch_base_doc(),
                          orch_overlay(ofields(ofield(58, "Text", "String", " lengthId='9'"))));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "<fixr:field id=\"58\"", "lengthId=\"9\""},
        "field lengthId");
}

TEST(OverlayRefusalW3Orch, IdentifyingAttributeChangedMessageId) {
    auto const p = oprobe(orch_base_doc(),
                          orch_overlay(" <fixr:messages>\n" + omsg(99, "NewOrderSingle", "D", "") +
                                       " </fixr:messages>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "msgType=\"D\"", "id=\"99\""}, "message id");
}

TEST(OverlayRefusalW3Orch, IdentifyingAttributeChangedMessageName) {
    auto const p = oprobe(
        orch_base_doc(),
        orch_overlay(" <fixr:messages>\n" + omsg(14, "Order", "D", "") + " </fixr:messages>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "msgType=\"D\"", "name=\"Order\""}, "message name");
}

TEST(OverlayRefusalW3Orch, IdentifyingAttributeChangedCodeSetType) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(" <fixr:codeSets>\n"
                                                        "  <fixr:codeSet id='54' "
                                                        "name='SideCodeSet' type='String'>\n"
                                                        "  </fixr:codeSet>\n"
                                                        " </fixr:codeSets>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "name=\"SideCodeSet\"", "type=\"String\""},
        "code-set type");
}

TEST(OverlayRefusalW3Orch, IdentifyingAttributeChangedComponentName) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(ocomps(ocomp(1003, "Instrument2", ""))));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "id=\"1003\"", "name=\"Instrument2\""},
        "component name");
}

TEST(OverlayRefusalW3Orch, IdentifyingAttributeChangedGroupName) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(ogroups(ogroup(2010, "Allocs2", 78, ""))));
    expect_refused<overlay_conflict_error>(
        p, {"identifying attribute changed", "id=\"2010\"", "name=\"Allocs2\""}, "group name");
}

TEST(OverlayRefusalW3Orch, FieldNameAlreadyUsedByAnotherNumber) {
    auto const p =
        oprobe(orch_base_doc(), orch_overlay(ofields(ofield(9001, "ClOrdID", "String"))));
    expect_refused<overlay_conflict_error>(
        p, {"field name already used by another number", "9001", "ClOrdID"}, "name reuse");
}

// N-6: the code set is matched by its name, so a new id under an existing name is
// refused.
TEST(OverlayRefusalW3Orch, CodeSetWithANewIdAndAnExistingName) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(" <fixr:codeSets>\n"
                                                        "  <fixr:codeSet id='9054' "
                                                        "name='SideCodeSet' type='char'>\n"
                                                        "  </fixr:codeSet>\n"
                                                        " </fixr:codeSets>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"code-set name already used by another id", "name=\"SideCodeSet\"", "\"9054\""}, "N-6");
}

TEST(OverlayRefusalW3Orch, RequiredRelaxed) {
    auto const p =
        oprobe(orch_base_doc(), orch_overlay(extend_od(oref("fieldRef", 11, "optional"))));
    expect_refused<overlay_conflict_error>(
        p, {"required relaxed", "<fixr:fieldRef id=\"11\">", "msgType=\"D\""}, "required relaxed");
}

TEST(OverlayRefusalW3Orch, RedescribedCode) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(" <fixr:codeSets>\n"
                                                        "  <fixr:codeSet id='54' "
                                                        "name='SideCodeSet' type='char'>\n"
                                                        "   <fixr:code id='54001' "
                                                        "name='Purchase' value='1' />\n"
                                                        "  </fixr:codeSet>\n"
                                                        " </fixr:codeSets>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"redescribed code", "value=\"1\"", "SideCodeSet", "name=\"Purchase\""},
        "redescribed code");
}

TEST(OverlayRefusalW3Orch, PresenceVocabularyRequire) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(extend_od(oref("fieldRef", 1, "require"))));
    expect_refused<overlay_conflict_error>(
        p, {"invalid presence value", "<fixr:fieldRef id=\"1\">", "presence=\"require\""},
        "presence=require");
}

TEST(OverlayRefusalW3Orch, DuplicateWithinTheOverlay) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(ofields(ofield(9001, "VenueA", "String") +
                                                                ofield(9001, "VenueA", "String"))));
    expect_refused<overlay_conflict_error>(
        p, {"duplicate within the overlay", "<fixr:field id=\"9001\""}, "duplicate in overlay");
}

TEST(OverlayRefusalW3Orch, TwoRootContainersOfOneName) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(ofields("") + ofields("")));
    expect_refused<overlay_conflict_error>(p, {"two root containers", "<fixr:fields>"},
                                           "two root containers");
}

TEST(OverlayRefusalW3Orch, VersionMismatch) {
    auto const p = oprobe(orch_base_doc(),
                          "<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/"
                          "repository' version='FIX.Latest_EP999'>\n</fixr:repository>\n");
    expect_refused<overlay_conflict_error>(p, {"version mismatch", "FIX.Latest_EP999"},
                                           "version mismatch");
}

TEST(OverlayRefusalW3Orch, OverlayOfTheOtherFormat) {
    auto const p = oprobe(orch_base_doc(), overlay_doc({}));
    expect_refused<overlay_conflict_error>(p, {"<fix>", "is not <fixr:repository>"},
                                           "other format");
}

TEST(OverlayRefusalW3Orch, RootChildOutsideTheList) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(" <fixr:datatypes>\n </fixr:datatypes>\n"));
    expect_refused<overlay_conflict_error>(p, {"root child <fixr:datatypes>", "is not allowed"},
                                           "root child");
}

// N-9: a matched group's fixr:numInGroup must carry the base's id; a new group has
// exactly one.
TEST(OverlayRefusalW3Orch, MatchedGroupWhoseNumInGroupDiffers) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(ogroups(ogroup(2010, "Allocs", 79, ""))));
    expect_refused<overlay_conflict_error>(
        p, {"group numInGroup differs", "<fixr:group id=\"2010\"", "id=\"79\"", "id=\"78\""},
        "numInGroup differs");
}

TEST(OverlayRefusalW3Orch, NewGroupWithoutANumInGroup) {
    auto const p =
        oprobe(orch_base_doc(), orch_overlay(ogroups("  <fixr:group id='2099' name='VenueG'>\n" +
                                                     oref("fieldRef", 79) + "  </fixr:group>\n")));
    expect_refused<overlay_conflict_error>(
        p, {"new group without exactly one numInGroup", "<fixr:group id=\"2099\"", "has 0"},
        "new group, none");
}

TEST(OverlayRefusalW3Orch, NewGroupWithTwoNumInGroups) {
    auto const p = oprobe(
        orch_base_doc(),
        orch_overlay(ogroups(ogroup(2099, "VenueG", 78, "    <fixr:numInGroup id='453' />\n"))));
    expect_refused<overlay_conflict_error>(
        p, {"new group without exactly one numInGroup", "<fixr:group id=\"2099\"", "has 2"},
        "new group, two");
}

// ── one tag twice at one level (Orchestra) ───────────────────────────────────

TEST(OverlayRefusalW3Orch, ChildRedeclaredThatTheParentReachesThroughAComponent) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(extend_od(oref("groupRef", 1012))));
    expect_refused<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 453", "msgType=\"D\""}, "redeclared direct");
}

TEST(OverlayRefusalW3Orch, ChildRedeclaredThroughATwoLevelComponentChain) {
    auto const p = oprobe(
        orch_base_doc(),
        orch_overlay(" <fixr:messages>\n" + omsg(9, "ExecutionReport", "8", oref("fieldRef", 453)) +
                     " </fixr:messages>\n"));
    expect_refused<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 453", "msgType=\"8\""}, "two-level chain");
}

TEST(OverlayRefusalW3Orch, NewComponentReferenceReachingADeclaredTag) {
    auto const p =
        oprobe(orch_base_doc(),
               orch_overlay(extend_od(oref("componentRef", 2003),
                                      ocomps(ocomp(2003, "VenueBlock", oref("fieldRef", 11))))));
    expect_refused<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 11", "msgType=\"D\""}, "new component ref");
}

// Upward closure: NewOrderSingle declares Text(58) directly and inlines Instrument;
// the overlay adds Text to Instrument.
TEST(OverlayRefusalW3Orch, AdditionToAnInlinedComponentReachingATagTheParentDeclares) {
    auto const p = oprobe(orch_base_doc(),
                          orch_overlay(ocomps(ocomp(1003, "Instrument", oref("fieldRef", 58)))));
    expect_refused<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 58", "msgType=\"D\""}, "upward closure");
}

// ── repeated base keys (Orchestra) ───────────────────────────────────────────

std::string kOrchSecondD() {
    return omsg(99, "NewOrderSingle", "D", oref("fieldRef", 11, "required"));
}
std::string kOrchDupNames() {
    return ofield(9500, "VenueDup", "String") + ofield(9501, "VenueDup", "String");
}
std::string kOrchDupChild() { return oref("fieldRef", 58); }
std::string kOrchDupCode() { return "   <fixr:code id='54009' name='Buy' value='1' />\n"; }

TEST(OverlayRefusalW3Orch, RepeatedBaseMsgTypeNamesBothOccurrences) {
    auto const p = oprobe(orch_base_doc({.messages = kOrchSecondD()}),
                          orch_overlay(" <fixr:messages>\n" + omsg(14, "NewOrderSingle", "D", "") +
                                       " </fixr:messages>\n"));
    expect_refused<overlay_conflict_error>(
        p,
        {"repeated base key", "msgType=\"D\"", "(occurrence 2 of <fixr:message>",
         "(occurrence 4 of <fixr:message>"},
        "repeated msgType");
}

// The loader admits two fields of one name (it keys fields by id), so a new field of
// that name is a lookup that hits a repeated base key.
TEST(OverlayRefusalW3Orch, RepeatedBaseFieldNameNamesBothOccurrences) {
    auto const p = oprobe(orch_base_doc({.fields = kOrchDupNames()}),
                          orch_overlay(ofields(ofield(9001, "VenueDup", "String"))));
    expect_refused<overlay_conflict_error>(
        p, {"repeated base key", "<fixr:field id=\"9500\"", "<fixr:field id=\"9501\""},
        "repeated field name");
}

TEST(OverlayRefusalW3Orch, RepeatedBaseDirectChildNamesBothOccurrences) {
    auto const p = oprobe(orch_base_doc({.d_extra = kOrchDupChild()}),
                          orch_overlay(extend_od(oref("fieldRef", 58, "required"))));
    expect_refused<overlay_conflict_error>(
        p,
        {"repeated base key", "<fixr:fieldRef id=\"58\"> (occurrence 4 of <fixr:fieldRef>",
         "<fixr:fieldRef id=\"58\"> (occurrence 5 of <fixr:fieldRef>"},
        "repeated direct child");
}

TEST(OverlayRefusalW3Orch, RepeatedBaseCodeValueNamesBothOccurrences) {
    auto const p = oprobe(orch_base_doc({.side_codes = kOrchDupCode()}),
                          orch_overlay(" <fixr:codeSets>\n"
                                       "  <fixr:codeSet id='54' name='SideCodeSet' type='char'>\n"
                                       "   <fixr:code id='54001' name='Buy' value='1' />\n"
                                       "  </fixr:codeSet>\n"
                                       " </fixr:codeSets>\n"));
    expect_refused<overlay_conflict_error>(
        p,
        {"repeated base key", "<fixr:code value=\"1\"> (occurrence 1 of <fixr:code>",
         "<fixr:code value=\"1\"> (occurrence 3 of <fixr:code>"},
        "repeated code value");
}

// Controls: each repeated-key base loads with an empty overlay.
TEST(OverlayRefusalW3Orch, RepeatedKeyBasesLoadWithAnEmptyOverlay) {
    std::string const empty = orch_overlay({});
    for (std::string const& b :
         {orch_base_doc({.messages = kOrchSecondD()}), orch_base_doc({.fields = kOrchDupNames()}),
          orch_base_doc({.d_extra = kOrchDupChild()}),
          orch_base_doc({.side_codes = kOrchDupCode()})}) {
        ot::expect_loaded_at_prediction(oprobe(b, empty), "Orchestra repeated-key control");
    }
}

// The loader itself refuses these keys repeated, so their cells are N/A; established
// by running `OrchestraLoader` alone.
void expect_orch_loader_refuses(std::string const& base, std::string_view what,
                                std::string const& row) {
    try {
        static_cast<void>(OrchestraLoader{}.load_from_string(base, mr()));
        ADD_FAILURE() << row << ": the base loader admitted it";
    } catch (std::exception const& e) {
        EXPECT_EQ(typeid(e), typeid(orchestra_parse_error)) << row << ": " << e.what();
        EXPECT_NE(std::string_view{e.what()}.find(what), std::string_view::npos)
            << row << ": " << e.what();
    }
}

TEST(OverlayRefusalW3Orch, LoaderRefusesARepeatedFieldId) {
    expect_orch_loader_refuses(orch_base_doc({.fields = ofield(11, "ClOrdID2", "String")}),
                               "duplicate <fixr:field id=\"11\">", "repeated field id");
}

TEST(OverlayRefusalW3Orch, LoaderRefusesARepeatedComponentId) {
    expect_orch_loader_refuses(orch_base_doc({.components = ocomp(1003, "Instrument2", "")}),
                               "duplicate <fixr:component id=\"1003\">", "repeated component id");
}

TEST(OverlayRefusalW3Orch, LoaderRefusesARepeatedGroupId) {
    expect_orch_loader_refuses(orch_base_doc({.groups = ogroup(2010, "Allocs2", 78, "")}),
                               "duplicate <fixr:group id=\"2010\">", "repeated group id");
}

TEST(OverlayRefusalW3Orch, LoaderRefusesARepeatedCodeSetName) {
    std::string b = orch_base_doc();
    std::string const anchor = " </fixr:codeSets>\n";
    b.insert(b.find(anchor),
             "  <fixr:codeSet id='9054' name='SideCodeSet' type='char'>\n  </fixr:codeSet>\n");
    expect_orch_loader_refuses(b, "duplicate <fixr:codeSet name=\"SideCodeSet\">",
                               "repeated code-set name");
}

// ── the Length+Data relation, lengthId (step 8a) ─────────────────────────────

TEST(OverlayRefusalW3OrchLengthData, NewDataNamingAnUnpairedBaseLength) {
    std::string const base = orch_base_doc(
        {.fields = ofield(7010, "BaseLen", "Length"), .d_extra = oref("fieldRef", 7010)});
    auto const p =
        oprobe(base, orch_overlay(ofields(ofield(9100, "VenueData", "data", " lengthId='7010'"))));
    expect_refused<overlay_conflict_error>(p, {"Length+Data pair relation of base tag", "7010"},
                                           "lengthId / unpaired");
}

// A second Data naming a paired base Length: the overlay's conflict, not the loader's
// "already paired" orchestra_parse_error (research R-3).
TEST(OverlayRefusalW3OrchLengthData, NewDataNamingAPairedBaseLength) {
    std::string const base =
        orch_base_doc({.fields = ofield(7010, "BaseLen", "Length") +
                                 ofield(7011, "BaseData", "data", " lengthId='7010'"),
                       .d_extra = oref("fieldRef", 7010) + oref("fieldRef", 7011)});
    auto const p =
        oprobe(base, orch_overlay(ofields(ofield(9100, "VenueData", "data", " lengthId='7010'"))));
    expect_refused<overlay_conflict_error>(
        p, {"Length+Data pair relation of base tag", "7010", "given a second partner"},
        "lengthId / paired");
}

// A Length that two new Data fields name, no base tag among the three: step 8a
// passes it, and the loader's own pairing refuses it.
TEST(OverlayRefusalW3OrchLengthData, TwoNewDataNamingANewLengthIsTheLoadersError) {
    auto const p =
        oprobe(orch_base_doc(),
               orch_overlay(ofields(ofield(9101, "VenueLen", "Length") +
                                    ofield(9100, "VenueData", "data", " lengthId='9101'") +
                                    ofield(9102, "VenueData2", "data", " lengthId='9101'"))));
    expect_refused_no_origin<orchestra_parse_error>(
        p, {"lengthId=\"9101\"", "names a Length field already paired with another field"},
        "lengthId / two new Data, new Length");
}

// A paired base Length named by two new Data fields: the collision list holds all
// three Data tags.
TEST(OverlayRefusalW3OrchLengthData, TwoNewDataNamingAPairedBaseLength) {
    std::string const base =
        orch_base_doc({.fields = ofield(7010, "BaseLen", "Length") +
                                 ofield(7011, "BaseData", "data", " lengthId='7010'"),
                       .d_extra = oref("fieldRef", 7010) + oref("fieldRef", 7011)});
    auto const p =
        oprobe(base, orch_overlay(ofields(ofield(9100, "VenueData", "data", " lengthId='7010'") +
                                          ofield(9102, "VenueData2", "data", " lengthId='7010'"))));
    expect_refused_no_origin<overlay_conflict_error>(
        p,
        {"Length+Data pair relation of base tag 7010",
         "is named by the lengthId of Data fields [7011,9100,9102]"},
        "lengthId / paired, two new Data");
}

// ── R-4 and R-3 kinds at their other sites (Orchestra) ───────────────────────

TEST(OverlayRefusalW3Orch, DuplicateReferenceUnderAMatchedStructure) {
    auto const p =
        oprobe(orch_base_doc(), orch_overlay(extend_od(oref("fieldRef", 1) + oref("fieldRef", 1))));
    expect_refused_no_origin<overlay_conflict_error>(
        p,
        {"duplicate within the overlay", "<fixr:fieldRef id=\"1\">",
         "under the overlay's <fixr:structure>"},
        "duplicate ref, structure");
}

TEST(OverlayRefusalW3Orch, DuplicateReferenceUnderAMatchedComponent) {
    auto const p = oprobe(orch_base_doc(),
                          orch_overlay(ocomps(ocomp(1003, "Instrument",
                                                    oref("fieldRef", 48) + oref("fieldRef", 48)))));
    expect_refused_no_origin<overlay_conflict_error>(
        p,
        {"duplicate within the overlay", "<fixr:fieldRef id=\"48\">",
         R"(<fixr:component id="1003" name="Instrument">)"},
        "duplicate ref, component");
}

TEST(OverlayRefusalW3Orch, DuplicateCodeUnderAMatchedCodeSet) {
    auto const p = oprobe(orch_base_doc(),
                          orch_overlay(" <fixr:codeSets>\n"
                                       "  <fixr:codeSet id='54' name='SideCodeSet' type='char'>\n"
                                       "   <fixr:code id='54003' name='VenueCross' value='Z' />\n"
                                       "   <fixr:code id='54003' name='VenueCross' value='Z' />\n"
                                       "  </fixr:codeSet>\n"
                                       " </fixr:codeSets>\n"));
    expect_refused_no_origin<overlay_conflict_error>(
        p,
        {"duplicate within the overlay", "<fixr:code value=\"Z\">",
         "<fixr:codeSet name=\"SideCodeSet\">"},
        "duplicate code");
}

TEST(OverlayRefusalW3Orch, TwoStructuresInAMatchedMessage) {
    auto const p = oprobe(
        orch_base_doc(), orch_overlay(" <fixr:messages>\n"
                                      "  <fixr:message id='14' name='NewOrderSingle' msgType='D'>\n"
                                      "   <fixr:structure>\n"
                                      "   </fixr:structure>\n"
                                      "   <fixr:structure>\n"
                                      "   </fixr:structure>\n"
                                      "  </fixr:message>\n"
                                      " </fixr:messages>\n"));
    expect_refused_no_origin<overlay_conflict_error>(
        p,
        {"duplicate within the overlay", "<fixr:structure> appears twice",
         "<fixr:message msgType=\"D\">"},
        "two structures");
}

TEST(OverlayRefusalW3Orch, TwoNewFieldsWithOneName) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(ofields(ofield(9001, "VenueX", "String") +
                                                                ofield(9002, "VenueX", "String"))));
    expect_refused_no_origin<overlay_conflict_error>(
        p, {"two new fields with one name", "name \"VenueX\" twice"}, "two new fields, one name");
}

// N-9: a matched group whose overlay copy omits its fixr:numInGroup.
TEST(OverlayRefusalW3Orch, MatchedGroupWithoutANumInGroup) {
    auto const p =
        oprobe(orch_base_doc(), orch_overlay(ogroups("  <fixr:group id='2010' name='Allocs'>\n" +
                                                     oref("fieldRef", 1) + "  </fixr:group>\n")));
    expect_refused_no_origin<overlay_conflict_error>(
        p,
        {"group numInGroup differs", R"(<fixr:group id="2010" name="Allocs">)",
         "carries no <fixr:numInGroup>", "id=\"78\""},
        "numInGroup omitted");
}

// The relax refusal under a component names that component.
TEST(OverlayRefusalW3Orch, RequiredRelaxedUnderAComponent) {
    auto const p =
        oprobe(orch_base_doc(),
               orch_overlay(ocomps(ocomp(1003, "Instrument", oref("fieldRef", 55, "optional")))));
    expect_refused_no_origin<overlay_conflict_error>(
        p,
        {"required relaxed", "<fixr:fieldRef id=\"55\">",
         R"(under <fixr:component id="1003" name="Instrument">)"},
        "required relaxed, component");
}

// A component no message references, reaching Symbol(55) through Instrument.
TEST(OverlayRefusalW3Orch, TagTwiceAtAComponentLevel) {
    auto const p =
        oprobe(orch_base_doc({.components = ocomp(2050, "Lonely", oref("componentRef", 1003))}),
               orch_overlay(ocomps(ocomp(2050, "Lonely", oref("fieldRef", 55)))));
    expect_refused_no_origin<overlay_conflict_error>(
        p,
        {"tag occurs twice at one level", "tag 55", R"(<fixr:component id="2050" name="Lonely">)"},
        "component level");
}

// The matched group Allocs gains a new component that reaches AllocAccount(79).
TEST(OverlayRefusalW3Orch, TagTwiceAtAGroupLevel) {
    auto const p =
        oprobe(orch_base_doc(),
               orch_overlay(ocomps(ocomp(2060, "VenueAllocComp", oref("fieldRef", 79))) +
                            ogroups(ogroup(2010, "Allocs", 78, oref("componentRef", 2060)))));
    expect_refused_no_origin<overlay_conflict_error>(
        p, {"tag occurs twice at one level", "tag 79", R"(<fixr:group id="2010" name="Allocs">)"},
        "group level");
}

// A cycle through a group: a new component whose group refers back to it.
TEST(OverlayRefusalW3OrchWalk, CycleThroughAGroup) {
    auto const p =
        oprobe(orch_base_doc(),
               orch_overlay(ofields(ofield(9300, "NoVenueRing", "NumInGroup")) +
                            ocomps(ocomp(2070, "VenueC1", oref("groupRef", 2071))) +
                            ogroups(ogroup(2071, "VenueG1", 9300, oref("componentRef", 2070)))));
    expect_refused_no_origin<orchestra_parse_error>(
        p,
        {"component reference cycle",
         "component 2070 VenueC1 -> group 2071 VenueG1 -> component 2070 VenueC1"},
        "cycle through a group");
}

// ── loader pins at the merge's other sites (Orchestra) ───────────────────────

// A base without fixr:fields and an overlay that does not supply one: the loader's
// own refusal.
TEST(OverlayRefusalW3OrchPins, BaseWithoutFieldsIsTheLoadersError) {
    std::string const base =
        std::string{kOrchOpen} + " <fixr:messages>\n </fixr:messages>\n" + "</fixr:repository>\n";
    expect_refused_no_origin<orchestra_parse_error>(
        oprobe(base, orch_overlay({})), {"missing <fixr:fields> block"}, "no fixr:fields");
}

// An unparsable id gives the definition no match key, so it is appended as new; the
// loader then refuses the spliced document.
TEST(OverlayRefusalW3OrchPins, UnparsableDefinitionIdIsTheLoadersError) {
    auto const field =
        oprobe(orch_base_doc(), orch_overlay(ofields("  <fixr:field id='x' name='VenueBad' "
                                                     "type='String' />\n")));
    expect_refused_no_origin<orchestra_parse_error>(
        field, {"missing/invalid <fixr:field> id attribute"}, "field id='x'");
    auto const comp =
        oprobe(orch_base_doc(), orch_overlay(ocomps("  <fixr:component id='x' name='VenueBad'>\n"
                                                    "  </fixr:component>\n")));
    expect_refused_no_origin<orchestra_parse_error>(
        comp, {"missing/invalid <fixr:component> id attribute"}, "component id='x'");
    auto const group =
        oprobe(orch_base_doc(),
               orch_overlay(ogroups("  <fixr:group id='x' name='VenueBad'>\n"
                                    "    <fixr:numInGroup id='78' />\n  </fixr:group>\n")));
    expect_refused_no_origin<orchestra_parse_error>(
        group, {"missing/invalid <fixr:group> id attribute"}, "group id='x'");
}

TEST(OverlayRefusalW3OrchPins, UnknownComponentAndGroupReferencesAreTheLoadersError) {
    expect_refused_no_origin<orchestra_parse_error>(
        oprobe(orch_base_doc(), orch_overlay(extend_od(oref("componentRef", 9999)))),
        {"<fixr:componentRef id=\"9999\"> not defined in <fixr:components>"}, "unknown component");
    expect_refused_no_origin<orchestra_parse_error>(
        oprobe(orch_base_doc(), orch_overlay(extend_od(oref("groupRef", 9999)))),
        {"<fixr:groupRef id=\"9999\"> not defined in <fixr:groups>"}, "unknown group");
    expect_refused_no_origin<orchestra_parse_error>(
        oprobe(orch_base_doc(), orch_overlay(extend_od("    <fixr:fieldRef id='x' />\n"))),
        {"missing/invalid <fixr:fieldRef> id attribute"}, "fieldRef id='x'");
    expect_refused_no_origin<orchestra_parse_error>(
        oprobe(orch_base_doc(), orch_overlay(extend_od("    <fixr:componentRef id='x' />\n"))),
        {"missing/invalid <fixr:componentRef> id attribute"}, "componentRef id='x'");
    expect_refused_no_origin<orchestra_parse_error>(
        oprobe(orch_base_doc(), orch_overlay(extend_od("    <fixr:groupRef id='x' />\n"))),
        {"missing/invalid <fixr:groupRef> id attribute"}, "groupRef id='x'");
}

// A referenced new group whose fixr:numInGroup id does not parse: the walk gives it
// no tag and does not follow it; the loader refuses it.
TEST(OverlayRefusalW3OrchPins, NewGroupWithAnUnparsableNumInGroupIdIsTheLoadersError) {
    auto const p =
        oprobe(orch_base_doc(),
               orch_overlay(extend_od(oref("groupRef", 2099),
                                      ogroups("  <fixr:group id='2099' name='VenueG'>\n"
                                              "    <fixr:numInGroup id='x' />\n" +
                                              oref("fieldRef", 79) + "  </fixr:group>\n"))));
    expect_refused_no_origin<orchestra_parse_error>(
        p, {"missing/invalid <fixr:numInGroup> id attribute"}, "numInGroup id='x'");
}

// A new group whose fixr:numInGroup names an undeclared field: the walk gives it no
// tag and does not follow it; the loader refuses it.
TEST(OverlayRefusalW3OrchPins, NewGroupWithAnUndeclaredNumInGroupIsTheLoadersError) {
    auto const p = oprobe(
        orch_base_doc(),
        orch_overlay(extend_od(oref("groupRef", 2099),
                               ogroups(ogroup(2099, "VenueG", 9399, oref("fieldRef", 79))))));
    expect_refused_no_origin<orchestra_parse_error>(
        p, {"<fixr:numInGroup id=\"9399\"> not declared in <fixr:fields>"},
        "undeclared numInGroup");
}

// A referenced new group with no fixr:numInGroup: the walk gives it no tag, and step
// 7 refuses it.
TEST(OverlayRefusalW3Orch, ReferencedNewGroupWithoutANumInGroup) {
    auto const p =
        oprobe(orch_base_doc(),
               orch_overlay(extend_od(oref("groupRef", 2099),
                                      ogroups("  <fixr:group id='2099' name='VenueG'>\n" +
                                              oref("fieldRef", 79) + "  </fixr:group>\n"))));
    expect_refused_no_origin<overlay_conflict_error>(
        p, {"new group without exactly one numInGroup", "<fixr:group id=\"2099\"", "has 0"},
        "referenced new group, none");
}

// ── R-5 guards: caps (Orchestra) ─────────────────────────────────────────────

std::string orch_padded_overlay(std::size_t total) {
    std::string const head{kOrchOpen};
    std::string const tail = "</fixr:repository>\n";
    std::string s = head;
    s.append(total - head.size() - tail.size(), ' ');
    s += tail;
    return s;
}

TEST(OverlayRefusalW3OrchCaps, ByteCapPlusOneStringForm) {
    auto const p = oprobe(orch_base_doc(), orch_padded_overlay(ov::kMaxOverlayBytes + 1));
    expect_refused<overlay_limit_error>(p, {"byte cap", std::to_string(ov::kMaxOverlayBytes)},
                                        "bytes cap+1 (string)");
}

TEST(OverlayRefusalW3OrchCaps, ByteCapPlusOnePathForm) {
    ot::temp_file const b{orch_base_doc()};
    ot::temp_file const o{orch_padded_overlay(ov::kMaxOverlayBytes + 1)};
    auto const p = ov::probe_orchestra_overlay(b.path(), o.path(), mr());
    expect_refused<overlay_limit_error>(p, {"byte cap", std::to_string(ov::kMaxOverlayBytes)},
                                        "bytes cap+1 (path)");
}

TEST(OverlayRefusalW3OrchCaps, ByteCapAtCapLoadsThroughBothForms) {
    std::string const overlay = orch_padded_overlay(ov::kMaxOverlayBytes);
    ASSERT_EQ(overlay.size(), ov::kMaxOverlayBytes);
    ot::expect_loaded_at_prediction(oprobe(orch_base_doc(), overlay), "bytes at cap (string)");
    ot::temp_file const b{orch_base_doc()};
    ot::temp_file const o{overlay};
    ot::expect_loaded_at_prediction(ov::probe_orchestra_overlay(b.path(), o.path(), mr()),
                                    "bytes at cap (path)");
}

// A new component whose fixr:annotation nests fixr:documentation elements so that the
// deepest element sits at `depth` (the root is level 1); the splice drops them.
std::string orch_nested_overlay(std::size_t depth) {
    std::size_t const nest = depth - 3;  // repository, components, component, ...
    std::string body = " <fixr:components>\n  <fixr:component id='2099' name='VenueDeep'>\n";
    for (std::size_t i = 0; i < nest; ++i) {
        body += i == 0 ? "<fixr:annotation>\n" : "<fixr:documentation>\n";
    }
    for (std::size_t i = nest; i-- > 0;) {
        body += i == 0 ? "</fixr:annotation>\n" : "</fixr:documentation>\n";
    }
    body += "  </fixr:component>\n </fixr:components>\n";
    return orch_overlay(body);
}

TEST(OverlayRefusalW3OrchCaps, DepthCapPlusOne) {
    auto const p = oprobe(orch_base_doc(), orch_nested_overlay(ov::kMaxDepth + 1));
    expect_refused<overlay_limit_error>(p, {"depth cap", std::to_string(ov::kMaxDepth)},
                                        "depth cap+1");
}

TEST(OverlayRefusalW3OrchCaps, DepthAtCapLoads) {
    ot::expect_loaded_at_prediction(oprobe(orch_base_doc(), orch_nested_overlay(ov::kMaxDepth)),
                                    "depth at cap");
}

std::string orch_new_fields_overlay(std::size_t n) {
    std::string body;
    for (std::size_t i = 0; i < n; ++i) {
        body += ofield(20000 + static_cast<int>(i), "VenueF" + std::to_string(i), "String");
    }
    return orch_overlay(ofields(body));
}

std::string orch_new_components_overlay(std::size_t n) {
    std::string body;
    for (std::size_t i = 0; i < n; ++i) {
        body += ocomp(3000 + static_cast<int>(i), "VenueC" + std::to_string(i), "");
    }
    return orch_overlay(ocomps(body));
}

std::string orch_new_messages_overlay(std::size_t n) {
    std::string body;
    for (std::size_t i = 0; i < n; ++i) {
        body += omsg(9000 + static_cast<int>(i), "VenueM" + std::to_string(i),
                     "U" + std::to_string(100 + i), "");
    }
    return orch_overlay(" <fixr:messages>\n" + body + " </fixr:messages>\n");
}

std::string orch_new_groups_overlay(std::size_t n) {
    std::string body;
    for (std::size_t i = 0; i < n; ++i) {
        body += ogroup(4000 + static_cast<int>(i), "VenueG" + std::to_string(i), 453, "");
    }
    return orch_overlay(ogroups(body));
}

std::string orch_new_codesets_overlay(std::size_t n) {
    std::string body = " <fixr:codeSets>\n";
    for (std::size_t i = 0; i < n; ++i) {
        body += "  <fixr:codeSet id='" + std::to_string(5000 + i) + "' name='VenueCS" +
                std::to_string(i) + "' type='String'>\n  </fixr:codeSet>\n";
    }
    return orch_overlay(body + " </fixr:codeSets>\n");
}

std::string orch_new_codes_overlay(std::size_t n) {
    std::string body =
        " <fixr:codeSets>\n  <fixr:codeSet id='5000' name='VenueEnumCS' type='String'>\n";
    for (std::size_t i = 0; i < n; ++i) {
        body += "   <fixr:code id='" + std::to_string(500000 + i) + "' name='D" +
                std::to_string(i) + "' value='V" + std::to_string(i) + "' />\n";
    }
    return orch_overlay(body + "  </fixr:codeSet>\n </fixr:codeSets>\n");
}

TEST(OverlayRefusalW3OrchCaps, NewFieldCapPlusOne) {
    expect_refused<overlay_limit_error>(
        oprobe(orch_base_doc(), orch_new_fields_overlay(ov::kMaxNewFields + 1)),
        {"new field definitions cap", "1024"}, "fields cap+1");
}
TEST(OverlayRefusalW3OrchCaps, NewFieldAtCapLoads) {
    ot::expect_loaded_at_prediction(
        oprobe(orch_base_doc(), orch_new_fields_overlay(ov::kMaxNewFields)), "fields at cap");
}
TEST(OverlayRefusalW3OrchCaps, NewComponentCapPlusOne) {
    expect_refused<overlay_limit_error>(
        oprobe(orch_base_doc(), orch_new_components_overlay(ov::kMaxNewComponents + 1)),
        {"new component definitions cap", "64"}, "components cap+1");
}
TEST(OverlayRefusalW3OrchCaps, NewComponentAtCapLoads) {
    ot::expect_loaded_at_prediction(
        oprobe(orch_base_doc(), orch_new_components_overlay(ov::kMaxNewComponents)),
        "components at cap");
}
TEST(OverlayRefusalW3OrchCaps, NewMessageCapPlusOne) {
    expect_refused<overlay_limit_error>(
        oprobe(orch_base_doc(), orch_new_messages_overlay(ov::kMaxNewMessages + 1)),
        {"new message definitions cap", "64"}, "messages cap+1");
}
TEST(OverlayRefusalW3OrchCaps, NewMessageAtCapLoads) {
    ot::expect_loaded_at_prediction(
        oprobe(orch_base_doc(), orch_new_messages_overlay(ov::kMaxNewMessages)), "messages at cap");
}
TEST(OverlayRefusalW3OrchCaps, NewGroupCapPlusOne) {
    expect_refused<overlay_limit_error>(
        oprobe(orch_base_doc(), orch_new_groups_overlay(ov::kMaxNewGroups + 1)),
        {"new group definitions cap", "64"}, "groups cap+1");
}
TEST(OverlayRefusalW3OrchCaps, NewGroupAtCapLoads) {
    ot::expect_loaded_at_prediction(
        oprobe(orch_base_doc(), orch_new_groups_overlay(ov::kMaxNewGroups)), "groups at cap");
}
TEST(OverlayRefusalW3OrchCaps, NewCodeSetCapPlusOne) {
    expect_refused<overlay_limit_error>(
        oprobe(orch_base_doc(), orch_new_codesets_overlay(ov::kMaxNewCodeSets + 1)),
        {"new code set definitions cap", "256"}, "code sets cap+1");
}
TEST(OverlayRefusalW3OrchCaps, NewCodeSetAtCapLoads) {
    ot::expect_loaded_at_prediction(
        oprobe(orch_base_doc(), orch_new_codesets_overlay(ov::kMaxNewCodeSets)),
        "code sets at cap");
}
TEST(OverlayRefusalW3OrchCaps, CodeCapPlusOne) {
    expect_refused<overlay_limit_error>(
        oprobe(orch_base_doc(), orch_new_codes_overlay(ov::kMaxNewEnumValues + 1)),
        {"added codes cap", "4096"}, "codes cap+1");
}
TEST(OverlayRefusalW3OrchCaps, CodeAtCapLoads) {
    ot::expect_loaded_at_prediction(
        oprobe(orch_base_doc(), orch_new_codes_overlay(ov::kMaxNewEnumValues)), "codes at cap");
}

// `appended` reference elements spread over new messages (each referencing distinct
// new fields), plus `merged` identical redeclarations or promotions of references
// NewOrderSingle's structure already has.
std::string orch_references_overlay(std::size_t appended, std::size_t merged) {
    constexpr std::size_t kPerMessage = 130;
    static std::string const kMergeable[] = {oref("fieldRef", 11, "required"),
                                             oref("fieldRef", 1, "required"),
                                             oref("fieldRef", 54, "required"), oref("fieldRef", 58),
                                             oref("componentRef", 1003, "required")};
    EXPECT_LE(merged, std::size(kMergeable));
    std::string d;
    for (std::size_t i = 0; i < merged; ++i) {
        d += kMergeable[i];
    }
    std::string body = " <fixr:messages>\n" + omsg(14, "NewOrderSingle", "D", d);
    for (std::size_t m = 0; appended > m * kPerMessage; ++m) {
        std::string refs;
        for (std::size_t i = m * kPerMessage; i < std::min(appended, (m + 1) * kPerMessage); ++i) {
            refs += oref("fieldRef", 20000 + static_cast<int>(i % kPerMessage));
        }
        body += omsg(9000 + static_cast<int>(m), "VenueM" + std::to_string(m),
                     "U" + std::to_string(100 + m), refs);
    }
    body += " </fixr:messages>\n";
    std::string fields;
    for (std::size_t i = 0; i < kPerMessage; ++i) {
        fields += ofield(20000 + static_cast<int>(i), "VenueF" + std::to_string(i), "String");
    }
    return orch_overlay(body + ofields(fields));
}

TEST(OverlayRefusalW3OrchCaps, ReferenceCapPlusOne) {
    expect_refused<overlay_limit_error>(
        oprobe(orch_base_doc(), orch_references_overlay(ov::kMaxReferences + 1, 0)),
        {"reference elements cap", "8192"}, "references cap+1");
}
TEST(OverlayRefusalW3OrchCaps, ReferenceAtCapLoads) {
    ot::expect_loaded_at_prediction(
        oprobe(orch_base_doc(), orch_references_overlay(ov::kMaxReferences, 0)),
        "references at cap");
}

// (cap − k) appended plus (k + 1) merged in place reaches cap + 1 only if the
// merged-in-place references count.
TEST(OverlayRefusalW3OrchCaps, MergedInPlaceReferencesCountTowardsTheCap) {
    expect_refused<overlay_limit_error>(
        oprobe(orch_base_doc(),
               orch_references_overlay(ov::kMaxReferences - kMergedK, kMergedK + 1)),
        {"reference elements cap", "8192"}, "merged-in-place cap+1");
}
TEST(OverlayRefusalW3OrchCaps, MergedInPlaceMixAtTheCapLoads) {
    ot::expect_loaded_at_prediction(
        oprobe(orch_base_doc(), orch_references_overlay(ov::kMaxReferences - kMergedK, kMergedK)),
        "merged-in-place at cap");
}

TEST(OverlayRefusalW3OrchCaps, Doctype) {
    auto const p = oprobe(orch_base_doc(),
                          "<!DOCTYPE fixr:repository [<!ENTITY x 'y'>]>\n" + orch_overlay({}));
    expect_refused<overlay_limit_error>(p, {"DOCTYPE"}, "doctype");
}

// ── R-5 guards: the merged-graph walk (Orchestra) ────────────────────────────

std::string kOrchCycleOverlay() {
    return ocomps(ocomp(1003, "Instrument", oref("componentRef", 2099)) +
                  ocomp(2099, "VenueLoop", oref("componentRef", 1003)));
}

TEST(OverlayRefusalW3OrchWalk, CycleClosingThroughABaseComponent) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(kOrchCycleOverlay()));
    expect_refused<orchestra_parse_error>(
        p, {"component reference cycle", "component 1003 Instrument", "component 2099 VenueLoop"},
        "cycle");
}

// The loader's own refusals after the splice: characterization pins.
TEST(OverlayRefusalW3OrchPins, UnknownReferenceIsTheLoadersError) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(extend_od(oref("fieldRef", 9999))));
    expect_refused<orchestra_parse_error>(
        p, {"<fixr:fieldRef id=\"9999\"> not declared in <fixr:fields>"}, "unknown ref");
}

TEST(OverlayRefusalW3OrchPins, UnknownFieldTypeIsTheLoadersError) {
    auto const p = oprobe(orch_base_doc(), orch_overlay(ofields(ofield(9001, "VenueX", "Bogus"))));
    expect_refused<orchestra_parse_error>(
        p, {"<fixr:datatype name=\"Bogus\"> outside the Orchestra EP303 vocabulary"},
        "unknown type");
}

TEST(OverlayRefusalW3OrchPins, GroupDelimiterCollisionTheMergeCreates) {
    auto const p =
        oprobe(orch_base_doc(),
               orch_overlay(ofields(ofield(9200, "NoVenueNested", "NumInGroup")) +
                            ogroups(ogroup(2010, "Allocs", 78, oref("groupRef", 2099)) +
                                    ogroup(2099, "VenueNested", 9200, oref("fieldRef", 79)))));
    expect_refused<group_delimiter_collision_error>(p, {"nested group 9200"}, "delim collision");
}

// The doubling bomb (A-001), Orchestra form: C_n = { componentRef C_{n-1}; groupRef
// G_n }, G_n = { numInGroup; fieldRef F_n; componentRef C_{n-1} }, C_0 = the base's
// Instrument, as many levels as the new component and group caps allow.
std::string orch_doubling_overlay() {
    std::string comps;
    std::string groups;
    std::string fields;
    for (int n = 1; std::cmp_less(n, std::min(ov::kMaxNewComponents, ov::kMaxNewGroups)); ++n) {
        int const prev = n == 1 ? 1003 : 3000 + n - 1;
        comps += ocomp(3000 + n, "VenueC" + std::to_string(n),
                       oref("componentRef", prev) + oref("groupRef", 4000 + n));
        groups += ogroup(4000 + n, "VenueG" + std::to_string(n), 20000 + n,
                         oref("fieldRef", 21000 + n) + oref("componentRef", prev));
        fields += ofield(20000 + n, "NoVenueG" + std::to_string(n), "NumInGroup") +
                  ofield(21000 + n, "VenueF" + std::to_string(n), "String");
    }
    return orch_overlay(ofields(fields) + ocomps(comps) + ogroups(groups));
}

// Two empty-bodied chains, each level referencing both chains' previous level.
std::string orch_empty_chains_overlay() {
    std::string comps = ocomp(3000, "VenueA0", "") + ocomp(3500, "VenueB0", "");
    for (int n = 1; 2 * (n + 1) <= static_cast<int>(ov::kMaxNewComponents); ++n) {
        std::string const body =
            oref("componentRef", 3000 + n - 1) + oref("componentRef", 3500 + n - 1);
        comps += ocomp(3000 + n, "VenueA" + std::to_string(n), body) +
                 ocomp(3500 + n, "VenueB" + std::to_string(n), body);
    }
    return orch_overlay(ocomps(comps));
}

TEST(OverlayRefusalW3OrchWalk, DoublingBombRefusedByTheBudget) {
    auto const p = oprobe(orch_base_doc(), orch_doubling_overlay());
    expect_refused<overlay_limit_error>(p, {"expansion budget"}, "Orchestra doubling");
    expect_origin(p, ov::refusal_origin::budget, "Orchestra doubling");
}

TEST(OverlayRefusalW3OrchWalk, TwoEmptyChainsRefusedByTheBudget) {
    auto const p = oprobe(orch_base_doc(), orch_empty_chains_overlay());
    expect_refused<overlay_limit_error>(p, {"expansion budget"}, "Orchestra empty chains");
    expect_origin(p, ov::refusal_origin::budget, "Orchestra empty chains");
}

// ── side tables past the 16-bit width (098 N-3; its fit retired by 102 D2), Orchestra ───
TEST(OverlayRefusalW3OrchSideTable, ALaterBaseStartPastTheWrapLoadsWithItsOwnMembers) {
    // E0 and E1 each stay within a count of 65535; Late's start, and VenueBig's after it,
    // pass it.
    constexpr int n = kOrchHGroups;
    static_assert(1 + (2 * orch_g_entries(n)) <= 65535 && 2 + (3 * orch_g_entries(n)) > 65535);
    auto const p = oprobe(orch_side_table_base(),
                          orch_side_overlay(orch_grow_e0_e1(), orch_start_push_parts()));
    ot::expect_loaded_at_prediction(p, "components start");
    ASSERT_TRUE(p.dictionary.has_value()) << ot::describe(p);
    // NOLINTBEGIN(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
    EXPECT_EQ(run_tags_102(p.dictionary->component_fields("Late")), std::vector<std::uint16_t>{8});
    EXPECT_EQ(run_tags_102(p.dictionary->component_fields("VenueBig")),
              numbered_tags_102(40000, kOrchBigFields));
    // NOLINTEND(bugprone-unchecked-optional-access)
}

TEST(OverlayRefusalW3OrchSideTable, ANewComponentWhoseCountPassesTheWrapLoadsWithItsOwnMembers) {
    constexpr int n = kOrchHGroups;
    static_assert(3 * orch_g_entries(n) > 65535);
    auto const p =
        oprobe(orch_side_table_base(),
               orch_side_overlay(ocomp(3998, "VenueHuge", g_refs(0, 3)), orch_new_count_parts()));
    ot::expect_loaded_at_prediction(p, "component count");
    ASSERT_TRUE(p.dictionary.has_value()) << ot::describe(p);
    // VenueHuge expands each G group (count tag 10100 + k), and in it each H group (count tag
    // 10000 + h) with VenueBig's fields.
    std::vector<std::uint16_t> expected;
    auto const big = numbered_tags_102(40000, kOrchBigFields);
    for (int k = 0; k < 3; ++k) {
        expected.push_back(static_cast<std::uint16_t>(10100 + k));
        for (int h = 0; h < n; ++h) {
            expected.push_back(static_cast<std::uint16_t>(10000 + h));
            expected.insert(expected.end(), big.begin(), big.end());
        }
    }
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
    auto const got = run_tags_102(p.dictionary->component_fields("VenueHuge"));
    EXPECT_EQ(got.size(), expected.size());
    EXPECT_TRUE(got == expected) << "VenueHuge's members are not its own";
}

TEST(OverlayRefusalW3OrchSideTable,
     ALowTaggedGroupPushingBaseGroupsPastTheWrapLoadsWithTheirOwnMembers) {
    // Its own count fits; a later base group's start does not.
    constexpr int count = (2 * orch_g_entries(kOrchHGroups)) + orch_g_entries(kOrchHGroups - 1);
    static_assert(count <= 65535 && count + kGroups > 65535);
    auto const p = oprobe(orch_side_table_base(), orch_low_group_overlay(orch_low_group_sizes()));
    ot::expect_loaded_at_prediction(p, "groups start");
    ASSERT_TRUE(p.dictionary.has_value()) << ot::describe(p);
    std::string first;
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above checks it
    EXPECT_EQ(base_groups_wrong_102(*p.dictionary, first), 0U) << "first: " << first;
}

// Contract §6 (g): the low-tagged-group row's definitions declared in the base itself, loaded
// with no overlay.
std::string orch_low_group_base_only(std::vector<int> const& g_sizes) {
    std::string doc = orch_side_table_base();
    std::string const bc = orch_big_and_fields(ofield(5, "NoVenueLow", "NumInGroup"));
    std::size_t const cut = bc.find("@@FIELDS@@");
    std::string const component = bc.substr(0, cut);
    std::string const fields = bc.substr(cut + std::string_view{"@@FIELDS@@"}.size());
    std::string groups = orch_side_groups({g_sizes});
    std::string_view const open = " <fixr:groups>\n";
    std::string_view const close = " </fixr:groups>\n";
    groups = groups.substr(open.size(), groups.size() - open.size() - close.size());
    groups += ogroup(4999, "VenueLow", 5, g_refs(0, static_cast<int>(g_sizes.size())));
    doc.insert(doc.find(" </fixr:messages>\n"),
               omsg(9999, "VenueLowMsg", "Z9", oref("groupRef", 4999)));
    doc.insert(doc.find(" </fixr:groups>\n"), groups);
    doc.insert(doc.find(" </fixr:components>\n"), component);
    doc.insert(doc.find(" </fixr:fields>\n"), fields);
    return doc;
}

TEST(OverlayRefusalW3OrchSideTable, BaseGroupsPastTheWrapWithNoOverlayKeepTheirOwnMembers) {
    Dictionary const d =
        OrchestraLoader{}.load_from_string(orch_low_group_base_only(orch_low_group_sizes()), mr());
    std::string first;
    EXPECT_EQ(base_groups_wrong_102(d, first), 0U) << "first: " << first;
}

// ── guard order (N-1), Orchestra ─────────────────────────────────────────────

TEST(OverlayRefusalW3OrchOrder, CycleIsReportedBeforeARedeclareConflict) {
    // The cycle closes through Instrument, and NewOrderSingle redeclares Symbol, which
    // it reaches through Instrument.
    auto const p = oprobe(orch_base_doc(),
                          orch_overlay(extend_od(oref("fieldRef", 55)) + kOrchCycleOverlay()));
    expect_refused<orchestra_parse_error>(p, {"component reference cycle"}, "order: cycle");
}

TEST(OverlayRefusalW3OrchOrder, VersionMismatchIsReportedBeforeTheMessageCap) {
    std::string overlay = orch_new_messages_overlay(ov::kMaxNewMessages + 1);
    std::string const v = "version='FIX.Latest_EP303'";
    overlay.replace(overlay.find(v), v.size(), "version='FIX.Latest_EP999'");
    expect_refused<overlay_conflict_error>(oprobe(orch_base_doc(), overlay), {"version mismatch"},
                                           "order: version");
}

// ── the longest chain (Orchestra) ────────────────────────────────────────────

// A long chain on the small base: new components linked one to the next through one new
// group each (VenueK_k = { groupRef VenueGK_k }, VenueGK_k = { numInGroup; componentRef
// VenueK_{k-1} }). Orchestra has no inline nesting, so the element-depth cap bounds no part of
// the chain; `kMaxExpansionDepth` does. Its length is chosen through the seam's prediction, as
// the longest of this shape the caps and the budget admit.
std::string orch_chain_overlay(std::size_t links) {
    std::string comps = ocomp(3000, "VenueK0", oref("fieldRef", 9102));
    std::string groups;
    std::string fields = ofield(9102, "VenueTag", "String");
    for (std::size_t k = 1; k < links; ++k) {
        int const ki = static_cast<int>(k);
        comps += ocomp(3000 + ki, "VenueK" + std::to_string(k), oref("groupRef", 4000 + ki));
        groups += ogroup(4000 + ki, "VenueGK" + std::to_string(k), 23000 + ki,
                         oref("componentRef", 3000 + ki - 1));
        fields += ofield(23000 + ki, "NoVenueK" + std::to_string(k), "NumInGroup");
    }
    return orch_overlay(ofields(fields) + ocomps(comps) + ogroups(groups));
}

TEST(OverlayRefusalW3OrchBudget, LongestChainLoadsAtThePrediction) {
    std::size_t links = std::min(ov::kMaxNewComponents, ov::kMaxNewGroups + 1);
    for (; links > 1; --links) {
        auto const p = oprobe(orch_base_doc(), orch_chain_overlay(links));
        if (p.guards && p.guards->merged_total - p.guards->base_total <= ov::kExpansionBudget) {
            break;
        }
    }
    std::cout << "[098 Orchestra longest chain] links " << links << '\n';
    ot::expect_loaded_at_prediction(oprobe(orch_base_doc(), orch_chain_overlay(links)),
                                    "Orchestra longest chain");
}

// ══ The base's own limits, and the depth (fixpp#650) ══════════════════════════════
// .specify/650-676-677-loader-guards.md §2.1: a base at fault is refused with the error
// `load` gives it, and no limit origin; an overlay that takes a good base past a limit is
// refused as the overlay's. Each refusal row matches the whole message.
//
// ⚠️ On a tree without the base budget test, the two `ABaseOverTheBudget` rows exhaust memory:
// run each alone, under `ulimit -v`.

constexpr std::string_view kOverlayBudget =
    "dict::overlay_limit_error: the overlay adds more expansion steps than the expansion budget "
    "of 1048576";
constexpr std::string_view kOverlayDepth257 =
    "dict::overlay_limit_error: the overlay makes the expansion 257 levels deep, more than the "
    "expansion depth cap of 256";

// `docs::doubling_xml` for Orchestra, its ids from `first_id`.
std::string orch_doubling_components(int first_id, std::string_view name, int links,
                                     std::string_view body) {
    std::string const n{name};
    std::string out = ocomp(first_id, n + "0", body);
    for (int i = 1; i <= links; ++i) {
        std::string const prev = oref("componentRef", first_id + i - 1);
        out += ocomp(first_id + i, n + std::to_string(i), prev + prev);
    }
    return out;
}

std::string comp_ref(std::string_view name) {
    return "   <component name='" + std::string{name} + "' required='N' />\n";
}

// `levels` components, Link0 the head, each holding the next and the last one a field.
std::string link_chain(int levels) {
    std::string out;
    for (int i = 0; i < levels; ++i) {
        out += "  <component name='Link" + std::to_string(i) + "'>\n" +
               (i + 1 < levels ? comp_ref("Link" + std::to_string(i + 1)) : fref("Leaf")) +
               "  </component>\n";
    }
    return out;
}

constexpr int kLinkId = 3000;

std::string orch_link_chain(int levels) {
    std::string out;
    for (int i = 0; i < levels; ++i) {
        out += ocomp(kLinkId + i, "Link" + std::to_string(i),
                     i + 1 < levels ? oref("componentRef", kLinkId + i + 1) : oref("fieldRef", 8));
    }
    return out;
}

// A base whose header, messages and components are the row's; `header` is the element's body.
struct limits_base {
    std::string header;
    std::string messages;
    std::string components;
    std::string trailer;
};

std::string xml_limits_base(limits_base const& b) {
    return std::string{kOpen} + " <header>\n" + fref("BeginString") + b.header +
           " </header>\n <trailer>\n" + b.trailer + " </trailer>\n <messages>\n" + b.messages +
           " </messages>\n <components>\n" + b.components + " </components>\n <fields>\n" +
           field_def(8, "BeginString", "STRING") + field_def(58, "Leaf", "STRING") +
           field_def(700, "NoBase", "NUMINGROUP") + field_def(701, "BaseMember", "STRING") +
           " </fields>\n</fix>\n";
}

std::string orch_limits_base(std::string_view messages, std::string_view components) {
    return std::string{kOrchOpen} + ofields(ofield(8, "BeginString", "String")) +
           ocomps(components) + " <fixr:messages>\n" + std::string{messages} +
           " </fixr:messages>\n</fixr:repository>\n";
}

// `docs::nest_xml` for Orchestra: a message that nests `levels` groups in one another, each with a
// count tag of its own, and is itself one level more.
std::string orch_nest_base(int levels) {
    std::string fields = ofield(8, "BeginString", "String");
    std::string groups;
    for (int i = 0; i < levels; ++i) {
        std::string const n = std::to_string(i);
        fields += ofield(6000 + i, "NoNest" + n, "NumInGroup");
        groups += ogroup(kLinkId + i, "Nest" + n, 6000 + i,
                         i + 1 < levels ? oref("groupRef", kLinkId + i + 1) : oref("fieldRef", 8));
    }
    return std::string{kOrchOpen} + ofields(fields) + ogroups(groups) + " <fixr:messages>\n" +
           omsg(14, "NewOrderSingle", "D", oref("groupRef", kLinkId)) +
           " </fixr:messages>\n</fixr:repository>\n";
}

// A base far over the budget: one message that refers to the last of a doubling chain.
std::string bomb_base(std::string_view more_components = {}) {
    limits_base b;
    b.messages = "  <message name='NewOrderSingle' msgtype='D' msgcat='app'>\n" +
                 comp_ref("Big40") + "  </message>\n";
    b.components = std::string{more_components} + docs::doubling_xml("Big", 40, fref("Leaf"));
    std::string text = xml_limits_base(b);
    // Without its header field and empty trailer the message is the chain alone.
    std::string const sections =
        " <header>\n" + fref("BeginString") + " </header>\n <trailer>\n </trailer>\n";
    return text.erase(text.find(sections), sections.size());
}

std::string orch_bomb_base(std::string_view more_components = {}) {
    return orch_limits_base(omsg(14, "NewOrderSingle", "D", oref("componentRef", 5040)),
                            std::string{more_components} +
                                orch_doubling_components(5000, "Big", 40, oref("fieldRef", 8)));
}

// An overlay that touches nothing the base has.
std::string one_field_overlay() {
    return overlay_doc(" <fields>\n" + field_def(9001, "VenueX", "STRING") + " </fields>\n");
}

std::string orch_one_field_overlay() {
    return orch_overlay(ofields(ofield(9001, "VenueX", "String")));
}

// An overlay over its own budget on any base, by components that emit nothing.
std::string heavy_overlay() {
    return overlay_doc(" <components>\n" + docs::doubling_xml("Venue", 22, {}) +
                       " </components>\n");
}

std::string orch_heavy_overlay() {
    return orch_overlay(ocomps(orch_doubling_components(9000, "Venue", 22, {})));
}

TEST(OverlayRefusal650Xml, ABaseOverTheBudget) {
    expect_refused_no_origin<xml_parse_error>(
        probe(bomb_base(), one_field_overlay()),
        {"dict::xml_parse_error: the base dictionary expands to 9895604649898 steps, more than "
         "the base expansion budget of 4194304"},
        "base over the budget");
}

TEST(OverlayRefusal650Orch, ABaseOverTheBudget) {
    expect_refused_no_origin<orchestra_parse_error>(
        oprobe(orch_bomb_base(), orch_one_field_overlay()),
        {"dict::orchestra_parse_error: the base dictionary expands to 9895604649898 steps, more "
         "than the base expansion budget of 4194304"},
        "Orchestra base over the budget");
}

TEST(OverlayRefusal650Xml, ABaseOverTheDepthCap) {
    expect_refused_no_origin<xml_parse_error>(
        probe(docs::nest_xml(256), one_field_overlay()),
        {"dict::xml_parse_error: the base dictionary expands 257 levels deep, more than the "
         "expansion depth cap of 256"},
        "base over the depth cap");
}

TEST(OverlayRefusal650Orch, ABaseOverTheDepthCap) {
    expect_refused_no_origin<orchestra_parse_error>(
        oprobe(orch_nest_base(256), orch_one_field_overlay()),
        {"dict::orchestra_parse_error: the base dictionary expands 257 levels deep, more than the "
         "expansion depth cap of 256"},
        "Orchestra base over the depth cap");
}

// The overlay's new component refers to the head of the base's chain; nothing refers to it.
std::string one_level_overlay() {
    return overlay_doc(" <components>\n  <component name='VenueTop'>\n" + comp_ref("Link0") +
                       "  </component>\n </components>\n");
}

std::string orch_one_level_overlay() {
    return orch_overlay(ocomps(ocomp(9000, "VenueTop", oref("componentRef", kLinkId))));
}

TEST(OverlayRefusal650Xml, AnOverlayThatPassesTheDepthCap) {
    auto const p =
        probe(xml_limits_base(
                  {.header = {}, .messages = {}, .components = link_chain(256), .trailer = {}}),
              one_level_overlay());
    expect_refused<overlay_limit_error>(p, {kOverlayDepth257}, "overlay over the depth cap");
    expect_origin(p, ov::refusal_origin::depth, "overlay over the depth cap");
}

TEST(OverlayRefusal650Orch, AnOverlayThatPassesTheDepthCap) {
    auto const p = oprobe(orch_limits_base({}, orch_link_chain(256)), orch_one_level_overlay());
    expect_refused<overlay_limit_error>(p, {kOverlayDepth257}, "Orchestra overlay over the cap");
    expect_origin(p, ov::refusal_origin::depth, "Orchestra overlay over the cap");
}

TEST(OverlayRefusal650Xml, AnOverlayThatReachesTheDepthCapLoads) {
    ot::expect_loaded_at_prediction(
        probe(xml_limits_base(
                  {.header = {}, .messages = {}, .components = link_chain(255), .trailer = {}}),
              one_level_overlay()),
        "overlay at the depth cap");
}

TEST(OverlayRefusal650Orch, AnOverlayThatReachesTheDepthCapLoads) {
    ot::expect_loaded_at_prediction(
        oprobe(orch_limits_base({}, orch_link_chain(255)), orch_one_level_overlay()),
        "Orchestra overlay at the depth cap");
}

// The header and trailer of a document with no message, which only the section walk expands.
// QuickFIX XML only: Orchestra's are components, so its main walk holds them.

// The base's component Wide emits nothing and stays under the overlay's budget; two header
// groups that each refer to it pass that budget.
std::string wide_component() {
    return docs::doubling_xml("Big", 18, {}) + "  <component name='Wide'>\n" + comp_ref("Big18") +
           comp_ref("Big15") + "  </component>\n";
}

TEST(OverlayRefusal650Xml, AnOverlaysHeaderStepsAreHeldToItsBudget) {
    auto const group = [](std::string const& n) {
        return "   <group name='NoVenueH" + n + "' required='N'>\n" + fref("VenueH" + n) +
               comp_ref("Wide") + "   </group>\n";
    };
    auto const p =
        probe(xml_limits_base(
                  {.header = {}, .messages = {}, .components = wide_component(), .trailer = {}}),
              overlay_doc(" <header>\n" + group("1") + group("2") + " </header>\n <fields>\n" +
                          field_def(9101, "NoVenueH1", "NUMINGROUP") +
                          field_def(9102, "NoVenueH2", "NUMINGROUP") +
                          field_def(9201, "VenueH1", "STRING") +
                          field_def(9202, "VenueH2", "STRING") + " </fields>\n"));
    expect_refused<overlay_limit_error>(p, {kOverlayBudget}, "header steps");
    expect_origin(p, ov::refusal_origin::budget, "header steps");
}

// With a message the total counts the header too, but the overlay's small NoBase, met first,
// takes the place of the message's large one there. Only the header's own increase is over.
TEST(OverlayRefusal650Xml, AnOverlaysHeaderStepsAreHeldToItsBudgetWithAMessage) {
    auto const p = probe(
        xml_limits_base({.header = {},
                         .messages = "  <message name='NewOrderSingle' msgtype='D' msgcat='app'>\n"
                                     "   <group name='NoBase' required='N'>\n" +
                                     fref("BaseMember") + comp_ref("Wide") +
                                     "   </group>\n  </message>\n",
                         .components = wide_component(),
                         .trailer = {}}),
        overlay_doc(" <header>\n" + comp_ref("Wide") + comp_ref("Big18") +
                    "   <group name='NoVenueH' required='N'>\n" + fref("VenueH") +
                    "   <group name='NoBase' required='N'>\n" + fref("BaseMember") +
                    "   </group>\n   </group>\n </header>\n <fields>\n" +
                    field_def(9101, "NoVenueH", "NUMINGROUP") +
                    field_def(9201, "VenueH", "STRING") + " </fields>\n"));
    ASSERT_TRUE(p.guards.has_value()) << ot::describe(p);
    EXPECT_LE(p.guards->merged_total, p.guards->base_total + ov::kExpansionBudget);
    expect_refused<overlay_limit_error>(p, {kOverlayBudget}, "header steps with a message");
    expect_origin(p, ov::refusal_origin::budget, "header steps with a message");
}

TEST(OverlayRefusal650Xml, AnOverlaysHeaderDepthIsHeldToTheCap) {
    auto const p =
        probe(xml_limits_base(
                  {.header = {}, .messages = {}, .components = link_chain(256), .trailer = {}}),
              overlay_doc(" <header>\n" + comp_ref("Link0") + " </header>\n"));
    expect_refused<overlay_limit_error>(p, {kOverlayDepth257}, "header depth");
    expect_origin(p, ov::refusal_origin::depth, "header depth");
}

TEST(OverlayRefusal650Xml, ABaseWhoseHeaderAndTrailerAreOverTheBudget) {
    std::string const base = xml_limits_base({.header = comp_ref("Big20") + comp_ref("Big20"),
                                              .messages = {},
                                              .components = docs::doubling_xml("Big", 20, {}),
                                              .trailer = comp_ref("Big20")});
    expect_refused_no_origin<xml_parse_error>(
        probe(base, one_field_overlay()),
        {"dict::xml_parse_error: the base dictionary expands to 6291454 steps, more than the base "
         "expansion budget of 4194304"},
        "base header and trailer over the budget");
}

TEST(OverlayRefusal650Xml, ABaseWhoseHeaderIsOverTheDepthCap) {
    std::string const base = xml_limits_base({.header = comp_ref("Link0"),
                                              .messages = {},
                                              .components = link_chain(256),
                                              .trailer = {}});
    expect_refused_no_origin<xml_parse_error>(
        probe(base, one_field_overlay()),
        {"dict::xml_parse_error: the base dictionary expands 257 levels deep, more than the "
         "expansion depth cap of 256"},
        "base header over the depth cap");
}

// The header's own figures must change neither the main walk's total nor the records the
// conflict checks read, which the next two rows hold.

TEST(OverlayRefusal650Xml, AHeaderGroupTheOverlayExtendsWithARepeatedTagLoads) {
    auto const p = probe(
        xml_limits_base({.header = "   <group name='NoBase' required='N'>\n" + fref("BaseMember") +
                                   "   </group>\n",
                         .messages = {},
                         .components = {},
                         .trailer = {}}),
        overlay_doc(" <header>\n   <group name='NoBase' required='N'>\n" + comp_ref("VenueAgain") +
                    "   </group>\n </header>\n <components>\n  <component name='VenueAgain'>\n" +
                    fref("BaseMember") + "  </component>\n </components>\n"));
    ot::expect_loaded_at_prediction(p, "header group with a repeated tag");
}

TEST(OverlayRefusal650Xml, TheFirstMessageOnALargeHeaderIsChargedTheHeader) {
    auto const p = probe(xml_limits_base({.header = comp_ref("Wide") + comp_ref("Wide"),
                                          .messages = {},
                                          .components = wide_component(),
                                          .trailer = {}}),
                         overlay_doc(" <messages>\n  <message name='VenueFirst' msgtype='U1' "
                                     "msgcat='app'>\n" +
                                     fref("Leaf") + "  </message>\n </messages>\n"));
    expect_refused<overlay_limit_error>(p, {kOverlayBudget}, "first message");
    expect_origin(p, ov::refusal_origin::budget, "first message");
}

// ── the order: cycle, base budget, overlay budget, base depth, merged depth ──────

TEST(OverlayRefusal650Xml, TheOverlaysBudgetIsReportedBeforeTheBasesDepth) {
    auto const p = probe(docs::nest_xml(256), heavy_overlay());
    expect_refused<overlay_limit_error>(p, {kOverlayBudget}, "budget before depth");
    expect_origin(p, ov::refusal_origin::budget, "budget before depth");
}

TEST(OverlayRefusal650Orch, TheOverlaysBudgetIsReportedBeforeTheBasesDepth) {
    auto const p = oprobe(orch_nest_base(256), orch_heavy_overlay());
    expect_refused<overlay_limit_error>(p, {kOverlayBudget}, "Orchestra budget before depth");
    expect_origin(p, ov::refusal_origin::budget, "Orchestra budget before depth");
}

TEST(OverlayRefusal650Xml, TheBasesBudgetIsReportedBeforeTheOverlays) {
    expect_refused_no_origin<xml_parse_error>(
        probe(bomb_base(), heavy_overlay()),
        {"dict::xml_parse_error: the base dictionary expands to 9895604649898 steps, more than "
         "the base expansion budget of 4194304"},
        "base budget before the overlay's");
}

TEST(OverlayRefusal650Orch, TheBasesBudgetIsReportedBeforeTheOverlays) {
    expect_refused_no_origin<orchestra_parse_error>(
        oprobe(orch_bomb_base(), orch_heavy_overlay()),
        {"dict::orchestra_parse_error: the base dictionary expands to 9895604649898 steps, more "
         "than the base expansion budget of 4194304"},
        "Orchestra base budget before the overlay's");
}

TEST(OverlayRefusal650Xml, ACycleIsReportedBeforeTheBasesBudget) {
    expect_refused_no_origin<xml_parse_error>(
        probe(bomb_base("  <component name='Loop'>\n" + comp_ref("Loop") + "  </component>\n"),
              one_field_overlay()),
        {"dict::xml_parse_error: component reference cycle: component Loop -> component Loop"},
        "cycle before budget");
}

TEST(OverlayRefusal650Orch, ACycleIsReportedBeforeTheBasesBudget) {
    expect_refused_no_origin<orchestra_parse_error>(
        oprobe(orch_bomb_base(ocomp(2900, "Loop", oref("componentRef", 2900))),
               orch_one_field_overlay()),
        {"dict::orchestra_parse_error: component reference cycle: component 2900 Loop -> component "
         "2900 Loop"},
        "Orchestra cycle before budget");
}

// ── W-9's status-mapping rows (research R-5 step 2) ──────────────────────────
//
// The one status mapping both parses of an overlay call use (`throw_on_parse_failure`),
// fed a failed parse result directly. A real parse that runs out of memory is the
// standalone `dictionary_overlay_pugi_oom_test`'s, which installs pugixml's allocation
// hook. Each row asserts the exact dynamic type, since `orchestra_parse_error` and both
// overlay errors derive from `xml_parse_error`.

// Runs the mapping on a result carrying `status`; the name of the type it threw.
std::string thrown_type(pugi::xml_parse_status status, ov::source_format format) {
    pugi::xml_parse_result result;
    result.status = status;
    try {
        ov::throw_on_parse_failure(result, format);
    } catch (std::exception const& e) {
        return typeid(e).name();
    }
    return "nothing thrown";
}

TEST(OverlayStatusMappingW9, OutOfMemoryIsXmlOomError) {
    EXPECT_EQ(thrown_type(pugi::status_out_of_memory, ov::source_format::quickfix_xml),
              typeid(fixpp::dict::xml_oom_error).name());
}

TEST(OverlayStatusMappingW9, AnotherFailedStatusIsTheFormatsParseError) {
    EXPECT_EQ(thrown_type(pugi::status_bad_pi, ov::source_format::quickfix_xml),
              typeid(xml_parse_error).name());
    EXPECT_EQ(thrown_type(pugi::status_bad_pi, ov::source_format::orchestra),
              typeid(orchestra_parse_error).name());
}

// A real failed parse of an Orchestra overlay, through the seam.
TEST(OverlayStatusMappingW9, AMalformedOrchestraOverlayIsOrchestraParseError) {
    expect_refused_no_origin<orchestra_parse_error>(oprobe(orch_base_doc(), "<fixr:repository"),
                                                    {"dict::orchestra_parse_error: "},
                                                    "malformed Orchestra overlay");
}

// ── the files of a path-form call (research R-5 step 1) ──────────────────────

// A path in the temporary directory that no file has: unique to this process.
std::filesystem::path absent_path() {
    return std::filesystem::temp_directory_path() /
           ("fixpp_098_absent_" + std::to_string(fixpp::test_support::current_pid()) + ".xml");
}

TEST(OverlayFilesW3, AMissingOrchestraOverlayIsOrchestraParseError) {
    ot::temp_file const b{orch_base_doc()};
    std::filesystem::path const missing = absent_path();
    ASSERT_FALSE(std::filesystem::exists(missing)) << missing;
    std::string const want = "cannot open overlay " + missing.string();
    expect_refused_no_origin<orchestra_parse_error>(
        ov::probe_orchestra_overlay(b.path(), missing, mr()), {want}, "missing Orchestra overlay");
}

// A directory as the overlay path: each format's parse error. Under libstdc++ the
// directory opens and the read fails, so the message is the read failure's.
TEST(OverlayFilesW3, ADirectoryAsTheOverlayIsTheFormatsParseError) {
    ot::temp_file const xb{base_doc()};
    ot::temp_file const ob{orch_base_doc()};
    std::filesystem::path const dir = ot::dict_dir();
    ASSERT_TRUE(std::filesystem::is_directory(dir)) << dir;
#ifdef __GLIBCXX__
    std::string const want = "cannot read overlay " + dir.string();
#else
    std::string const want = "_parse_error: ";
#endif
    expect_refused_no_origin<xml_parse_error>(ov::probe_xml_overlay(xb.path(), dir, mr()), {want},
                                              "directory overlay, QuickFIX XML");
    expect_refused_no_origin<orchestra_parse_error>(
        ov::probe_orchestra_overlay(ob.path(), dir, mr()), {want}, "directory overlay, Orchestra");
}

// The overlay is read first, so a missing base needs a readable overlay.
TEST(OverlayFilesW3, AMissingBaseIsTheFormatsParseError) {
    ot::temp_file const xo{overlay_doc({})};
    ot::temp_file const oo{orch_overlay({})};
    std::filesystem::path const missing = absent_path();
    ASSERT_FALSE(std::filesystem::exists(missing)) << missing;
    std::string const want = "cannot open " + missing.string();
    expect_refused_no_origin<xml_parse_error>(ov::probe_xml_overlay(missing, xo.path(), mr()),
                                              {want}, "missing QuickFIX-XML base");
    expect_refused_no_origin<orchestra_parse_error>(
        ov::probe_orchestra_overlay(missing, oo.path(), mr()), {want}, "missing Orchestra base");
}

// ── the cell table ───────────────────────────────────────────────────────────

enum class cell_state : std::uint8_t { row, not_applicable };

struct cell {
    cell_state state{};
    std::string_view detail;  // row: the test names; N/A: the reason
};

struct kind {
    std::string_view name;
    cell xml{};
    cell orchestra{};
};

constexpr cell row(std::string_view tests) { return {.state = cell_state::row, .detail = tests}; }
constexpr cell na(std::string_view reason) {
    return {.state = cell_state::not_applicable, .detail = reason};
}

// One entry per refusal kind of contracts W-3 (each R-4 bullet, the level, repeated-key,
// Length+Data and R-5 kinds), and per kind of .specify/650-676-677-loader-guards.md §2.1 on this
// path.
constexpr kind kCells[] = {
    {.name = "identifying attribute changed",
     .xml = row("OverlayRefusalW3Xml.IdentifyingAttributeChangedFieldType "
                "OverlayRefusalW3Xml.IdentifyingAttributeChangedFieldName "
                "OverlayRefusalW3Xml.IdentifyingAttributeChangedMessageName"),
     .orchestra = row("OverlayRefusalW3Orch.IdentifyingAttributeChangedFieldType "
                      "OverlayRefusalW3Orch.IdentifyingAttributeChangedFieldName "
                      "OverlayRefusalW3Orch.IdentifyingAttributeChangedFieldLengthId "
                      "OverlayRefusalW3Orch.IdentifyingAttributeChangedMessageId "
                      "OverlayRefusalW3Orch.IdentifyingAttributeChangedMessageName "
                      "OverlayRefusalW3Orch.IdentifyingAttributeChangedCodeSetType "
                      "OverlayRefusalW3Orch.IdentifyingAttributeChangedComponentName "
                      "OverlayRefusalW3Orch.IdentifyingAttributeChangedGroupName")},
    {.name = "field name already used by another number",
     .xml = row("OverlayRefusalW3Xml.FieldNameAlreadyUsedByAnotherNumber "
                "OverlayRefusalW3Xml.TwoNewFieldsWithOneName"),
     .orchestra = row("OverlayRefusalW3Orch.FieldNameAlreadyUsedByAnotherNumber "
                      "OverlayRefusalW3Orch.TwoNewFieldsWithOneName")},
    {.name = "code set with a new id and an existing name (N-6)",
     .xml = na("QuickFIX XML has no code sets"),
     .orchestra = row("OverlayRefusalW3Orch.CodeSetWithANewIdAndAnExistingName")},
    {.name = "required relaxed",
     .xml = row("OverlayRefusalW3Xml.RequiredRelaxed"),
     .orchestra = row("OverlayRefusalW3Orch.RequiredRelaxed "
                      "OverlayRefusalW3Orch.RequiredRelaxedUnderAComponent")},
    {.name = "redescribed enum value or code",
     .xml = row("OverlayRefusalW3Xml.RedescribedEnumValue"),
     .orchestra = row("OverlayRefusalW3Orch.RedescribedCode")},
    {.name = "presence vocabulary (A-013)",
     .xml = row("OverlayRefusalW3Xml.PresenceVocabularyLowercaseY "
                "OverlayRefusalW3Xml.PresenceVocabularyFalse"),
     .orchestra = row("OverlayRefusalW3Orch.PresenceVocabularyRequire")},
    {.name = "duplicate within the overlay",
     .xml = row("OverlayRefusalW3Xml.DuplicateWithinTheOverlay "
                "OverlayRefusalW3Xml.DuplicateChildUnderAMatchedDefinition "
                "OverlayRefusalW3Xml.DuplicateValueUnderAMatchedField"),
     .orchestra = row("OverlayRefusalW3Orch.DuplicateWithinTheOverlay "
                      "OverlayRefusalW3Orch.DuplicateReferenceUnderAMatchedStructure "
                      "OverlayRefusalW3Orch.DuplicateReferenceUnderAMatchedComponent "
                      "OverlayRefusalW3Orch.DuplicateCodeUnderAMatchedCodeSet "
                      "OverlayRefusalW3Orch.TwoStructuresInAMatchedMessage")},
    {.name = "two root containers of one name",
     .xml = row("OverlayRefusalW3Xml.TwoRootContainersOfOneName"),
     .orchestra = row("OverlayRefusalW3Orch.TwoRootContainersOfOneName")},
    {.name = "version mismatch",
     .xml = row("OverlayRefusalW3Xml.VersionMismatch "
                "OverlayRefusalW3Xml.VersionMismatchOnTypeMajorOrServicepack "
                "OverlayRefusalW3Xml.VersionMismatchOnAnAbsentEmptyOrMalformedNumber "
                "OverlayRefusalW3Xml.AnOverlayWithoutServicepackLoads"),
     .orchestra = row("OverlayRefusalW3Orch.VersionMismatch")},
    {.name = "overlay of the other format",
     .xml = row("OverlayRefusalW3Xml.OverlayOfTheOtherFormat"),
     .orchestra = row("OverlayRefusalW3Orch.OverlayOfTheOtherFormat")},
    {.name = "root child outside data-model A.1's list",
     .xml = row("OverlayRefusalW3Xml.RootChildOutsideTheList"),
     .orchestra = row("OverlayRefusalW3Orch.RootChildOutsideTheList")},
    {.name = "group numInGroup id differs, or a new group with none or two (N-9)",
     .xml = na("a QuickFIX-XML group's NumInGroup is its name"),
     .orchestra = row("OverlayRefusalW3Orch.MatchedGroupWhoseNumInGroupDiffers "
                      "OverlayRefusalW3Orch.NewGroupWithoutANumInGroup "
                      "OverlayRefusalW3Orch.NewGroupWithTwoNumInGroups "
                      "OverlayRefusalW3Orch.MatchedGroupWithoutANumInGroup "
                      "OverlayRefusalW3Orch.ReferencedNewGroupWithoutANumInGroup")},
    {.name = "child redeclared that the parent reaches through a component",
     .xml = row("OverlayRefusalW3Xml.ChildRedeclaredThatTheParentReachesThroughAComponent "
                "OverlayRefusalW3Xml.TagTwiceAtAComponentLevel"),
     .orchestra = row("OverlayRefusalW3Orch.ChildRedeclaredThatTheParentReachesThroughAComponent "
                      "OverlayRefusalW3Orch.TagTwiceAtAComponentLevel")},
    {.name = "child redeclared through a two-level component chain (N-2)",
     .xml = row("OverlayRefusalW3Xml.ChildRedeclaredThroughATwoLevelComponentChain"),
     .orchestra = row("OverlayRefusalW3Orch.ChildRedeclaredThroughATwoLevelComponentChain")},
    {.name = "new component reference reaching a declared tag (N-7)",
     .xml = row("OverlayRefusalW3Xml.NewComponentReferenceReachingADeclaredTag "
                "OverlayRefusalW3Xml.TagTwiceAtAGroupLevel "
                "OverlayRefusalW3Xml.TagTwiceWhereTheBaseLevelLacksTheTag "
                "OverlayRefusalW3Xml.TagTwiceInAHeaderGroupTheBaseNeverWalks"),
     .orchestra = row("OverlayRefusalW3Orch.NewComponentReferenceReachingADeclaredTag "
                      "OverlayRefusalW3Orch.TagTwiceAtAGroupLevel")},
    {.name = "addition to an inlined component reaching a tag the parent declares (upward closure)",
     .xml = row("OverlayRefusalW3Xml.AdditionToAnInlinedComponentReachingATagTheParentDeclares"),
     .orchestra =
         row("OverlayRefusalW3Orch.AdditionToAnInlinedComponentReachingATagTheParentDeclares")},
    {.name = "header addition whose tag a message body has",
     .xml = row("OverlayRefusalW3Xml.HeaderAdditionWhoseTagAMessageBodyHas "
                "OverlayRefusalW3Xml.TrailerAdditionWhoseTagAMessageBodyHas"),
     .orchestra =
         na("contracts W-3 names it for XML; Orchestra's header is component 1024, extended as "
            "any component")},
    {.name = "repeated base key: MsgType",
     .xml = row("OverlayRefusalW3Xml.RepeatedBaseMsgTypeNamesBothOccurrences "
                "OverlayRefusalW3Xml.RepeatedKeyBasesLoadWithAnEmptyOverlay"),
     .orchestra = row("OverlayRefusalW3Orch.RepeatedBaseMsgTypeNamesBothOccurrences "
                      "OverlayRefusalW3Orch.RepeatedKeyBasesLoadWithAnEmptyOverlay")},
    {.name = "repeated base key: field name",
     .xml = row("OverlayRefusalW3Xml.RepeatedBaseFieldNameNamesBothOccurrences "
                "OverlayRefusalW3Xml.RepeatedKeyBasesLoadWithAnEmptyOverlay"),
     .orchestra = row("OverlayRefusalW3Orch.RepeatedBaseFieldNameNamesBothOccurrences "
                      "OverlayRefusalW3Orch.RepeatedKeyBasesLoadWithAnEmptyOverlay")},
    {.name = "repeated base key: direct child",
     .xml = row("OverlayRefusalW3Xml.RepeatedBaseDirectChildNamesBothOccurrences "
                "OverlayRefusalW3Xml.RepeatedKeyBasesLoadWithAnEmptyOverlay"),
     .orchestra = row("OverlayRefusalW3Orch.RepeatedBaseDirectChildNamesBothOccurrences "
                      "OverlayRefusalW3Orch.RepeatedKeyBasesLoadWithAnEmptyOverlay")},
    {.name = "repeated base key: enum value",
     .xml = row("OverlayRefusalW3Xml.RepeatedBaseEnumValueNamesBothOccurrences "
                "OverlayRefusalW3Xml.RepeatedKeyBasesLoadWithAnEmptyOverlay"),
     .orchestra = row("OverlayRefusalW3Orch.RepeatedBaseCodeValueNamesBothOccurrences "
                      "OverlayRefusalW3Orch.RepeatedKeyBasesLoadWithAnEmptyOverlay")},
    {.name = "repeated base key: field number",
     .xml = na("the loader refuses a repeated field number: OverlayRefusalW3Xml."
               "LoaderRefusesARepeatedFieldNumber"),
     .orchestra = na("Orchestra keys fields by id, not number")},
    {.name = "repeated base key: component name",
     .xml = na("the loader refuses a repeated component name: OverlayRefusalW3Xml."
               "LoaderRefusesARepeatedComponentName"),
     .orchestra = na("Orchestra keys components by id, not name")},
    {.name = "repeated base key: field id",
     .xml = na("QuickFIX XML has no field ids; its fields are keyed by number and name"),
     .orchestra = na("the loader refuses a repeated field id: "
                     "OverlayRefusalW3Orch.LoaderRefusesARepeatedFieldId")},
    {.name = "repeated base key: component id",
     .xml = na("QuickFIX XML has no component ids; its components are keyed by name"),
     .orchestra = na("the loader refuses a repeated component id: "
                     "OverlayRefusalW3Orch.LoaderRefusesARepeatedComponentId")},
    {.name = "repeated base key: group id",
     .xml = na("QuickFIX XML has no group definitions"),
     .orchestra = na("the loader refuses a repeated group id: "
                     "OverlayRefusalW3Orch.LoaderRefusesARepeatedGroupId")},
    {.name = "repeated base key: code-set name",
     .xml = na("QuickFIX XML has no code sets"),
     .orchestra = na("the loader refuses a repeated code-set name: "
                     "OverlayRefusalW3Orch.LoaderRefusesARepeatedCodeSetName")},
    {.name = "Length+Data, <fields>, new Data after an unpaired base Length",
     .xml = row("OverlayRefusalW3XmlLengthData.FieldsNewDataAfterAnUnpairedBaseLength"),
     .orchestra = na("<fields> adjacency: Orchestra has none")},
    {.name = "Length+Data, <fields>, new Data after a base Length paired earlier",
     .xml = na("a Length <fields> pairs is followed by its Data, so it is never last"),
     .orchestra = na("<fields> adjacency: Orchestra has none")},
    {.name = "Length+Data, <fields>, new Data after a base Length paired later",
     .xml = row("OverlayRefusalW3XmlLengthData.FieldsNewDataTakesALengthTheBasePairsLater"),
     .orchestra = na("<fields> adjacency: Orchestra has none")},
    {.name = "Length+Data, <fields>, new Length before a base Data",
     .xml = na("a redeclared base Data is a match, not an append"),
     .orchestra = na("<fields> adjacency: Orchestra has none")},
    {.name = "Length+Data, strict container, new Data after an unpaired base Length",
     .xml = row("OverlayRefusalW3XmlLengthData.ComponentNewDataAfterAnUnpairedBaseLength"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name = "Length+Data, strict container, new Data after a base Length paired earlier",
     .xml =
         row("OverlayRefusalW3XmlLengthData.ComponentNewDataAfterALengthTheBasePairsEarlierLoads"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name = "Length+Data, strict container, new Data after a base Length paired later",
     .xml = row("OverlayRefusalW3XmlLengthData.ComponentNewDataTakesALengthTheBasePairsLater"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name = "Length+Data, strict container, new Length before a base Data",
     .xml = row("OverlayRefusalW3XmlLengthData.ComponentNewLengthBeforeABaseData"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name = "Length+Data, non-strict container with a group between, new Data after an unpaired "
             "base Length",
     .xml =
         row("OverlayRefusalW3XmlLengthData.MessageGroupBetweenNewDataAfterAnUnpairedBaseLength"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name = "Length+Data, non-strict container with a group between, new Data after a base Length "
             "paired earlier",
     .xml = row(
         "OverlayRefusalW3XmlLengthData.MessageGroupBetweenNewDataAfterALengthPairedEarlierLoads"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name = "Length+Data, non-strict container with a group between, new Data after a base Length "
             "paired later",
     .xml = row("OverlayRefusalW3XmlLengthData.MessageGroupBetweenNewDataTakesALengthPairedLater"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name =
         "Length+Data, non-strict container with a group between, new Length before a base Data",
     .xml = row("OverlayRefusalW3XmlLengthData.MessageGroupBetweenNewLengthBeforeABaseData"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name = "Length+Data, non-strict container with an overlay component between, new Data after "
             "an unpaired base Length",
     .xml = row(
         "OverlayRefusalW3XmlLengthData.MessageComponentBetweenNewDataAfterAnUnpairedBaseLength"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name =
         "Length+Data, non-strict container with an overlay component between, new Data after a "
         "base Length paired earlier",
     .xml = row("OverlayRefusalW3XmlLengthData."
                "MessageComponentBetweenNewDataAfterALengthPairedEarlierLoads"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name =
         "Length+Data, non-strict container with an overlay component between, new Data after a "
         "base Length paired later",
     .xml =
         row("OverlayRefusalW3XmlLengthData.MessageComponentBetweenNewDataTakesALengthPairedLater"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name = "Length+Data, non-strict container with an overlay component between, new Length "
             "before a base Data",
     .xml = row("OverlayRefusalW3XmlLengthData.MessageComponentBetweenNewLengthBeforeABaseData"),
     .orchestra = na("container adjacency: Orchestra pairs by lengthId")},
    {.name = "Length+Data, lengthId, new Data naming an unpaired base Length",
     .xml = na("QuickFIX XML has no lengthId"),
     .orchestra = row("OverlayRefusalW3OrchLengthData.NewDataNamingAnUnpairedBaseLength")},
    {.name = "Length+Data, lengthId, new Data naming a paired base Length",
     .xml = na("QuickFIX XML has no lengthId"),
     .orchestra =
         row("OverlayRefusalW3OrchLengthData.NewDataNamingAPairedBaseLength "
             "OverlayRefusalW3OrchLengthData.TwoNewDataNamingAPairedBaseLength "
             "OverlayRefusalW3OrchLengthData.TwoNewDataNamingANewLengthIsTheLoadersError")},
    {.name = "Length+Data, lengthId, new Length before a base Data",
     .xml = na("QuickFIX XML has no lengthId"),
     .orchestra = na("a base Data's lengthId is fixed by research R-3's equal-lengthId rule")},
    {.name = "byte cap",
     .xml = row("OverlayRefusalW3XmlCaps.ByteCapPlusOneStringForm OverlayRefusalW3XmlCaps."
                "ByteCapPlusOnePathForm OverlayRefusalW3XmlCaps.ByteCapAtCapLoadsThroughBothForms"),
     .orchestra = row("OverlayRefusalW3OrchCaps.ByteCapPlusOneStringForm "
                      "OverlayRefusalW3OrchCaps.ByteCapPlusOnePathForm "
                      "OverlayRefusalW3OrchCaps.ByteCapAtCapLoadsThroughBothForms")},
    {.name = "depth cap",
     .xml = row("OverlayRefusalW3XmlCaps.DepthCapPlusOne OverlayRefusalW3XmlCaps.DepthAtCapLoads"),
     .orchestra = row("OverlayRefusalW3OrchCaps.DepthCapPlusOne "
                      "OverlayRefusalW3OrchCaps.DepthAtCapLoads")},
    {.name = "new field cap",
     .xml = row(
         "OverlayRefusalW3XmlCaps.NewFieldCapPlusOne OverlayRefusalW3XmlCaps.NewFieldAtCapLoads "
         "OverlayRefusalW3XmlCaps.NewFieldCapPlusOneInACreatedFields"),
     .orchestra = row("OverlayRefusalW3OrchCaps.NewFieldCapPlusOne "
                      "OverlayRefusalW3OrchCaps.NewFieldAtCapLoads")},
    {.name = "new component cap",
     .xml = row("OverlayRefusalW3XmlCaps.NewComponentCapPlusOne "
                "OverlayRefusalW3XmlCaps.NewComponentAtCapLoads"),
     .orchestra = row("OverlayRefusalW3OrchCaps.NewComponentCapPlusOne "
                      "OverlayRefusalW3OrchCaps.NewComponentAtCapLoads")},
    {.name = "new message cap",
     .xml = row("OverlayRefusalW3XmlCaps.NewMessageCapPlusOne "
                "OverlayRefusalW3XmlCaps.NewMessageAtCapLoads"),
     .orchestra = row("OverlayRefusalW3OrchCaps.NewMessageCapPlusOne "
                      "OverlayRefusalW3OrchCaps.NewMessageAtCapLoads")},
    {.name = "new Orchestra group cap",
     .xml = na("QuickFIX XML has no group definitions"),
     .orchestra = row("OverlayRefusalW3OrchCaps.NewGroupCapPlusOne "
                      "OverlayRefusalW3OrchCaps.NewGroupAtCapLoads")},
    {.name = "new Orchestra code set cap",
     .xml = na("QuickFIX XML has no code sets"),
     .orchestra = row("OverlayRefusalW3OrchCaps.NewCodeSetCapPlusOne "
                      "OverlayRefusalW3OrchCaps.NewCodeSetAtCapLoads")},
    {.name = "enum value cap",
     .xml = row(
         "OverlayRefusalW3XmlCaps.EnumValueCapPlusOne OverlayRefusalW3XmlCaps.EnumValueAtCapLoads"),
     .orchestra = row("OverlayRefusalW3OrchCaps.CodeCapPlusOne "
                      "OverlayRefusalW3OrchCaps.CodeAtCapLoads")},
    {.name = "reference cap",
     .xml = row(
         "OverlayRefusalW3XmlCaps.ReferenceCapPlusOne OverlayRefusalW3XmlCaps.ReferenceAtCapLoads"),
     .orchestra = row("OverlayRefusalW3OrchCaps.ReferenceCapPlusOne "
                      "OverlayRefusalW3OrchCaps.ReferenceAtCapLoads")},
    {.name = "reference cap, merged-in-place references",
     .xml = row("OverlayRefusalW3XmlCaps.MergedInPlaceReferencesCountTowardsTheCap "
                "OverlayRefusalW3XmlCaps.MergedInPlaceMixAtTheCapLoads"),
     .orchestra = row("OverlayRefusalW3OrchCaps.MergedInPlaceReferencesCountTowardsTheCap "
                      "OverlayRefusalW3OrchCaps.MergedInPlaceMixAtTheCapLoads")},
    {.name = "DOCTYPE",
     .xml = row("OverlayRefusalW3XmlCaps.Doctype"),
     .orchestra = row("OverlayRefusalW3OrchCaps.Doctype")},
    {.name = "cycle closing through a base component",
     .xml = row("OverlayRefusalW3XmlWalk.CycleClosingThroughABaseComponent "
                "OverlayRefusalW3XmlWalk.TwoCyclesNameTheFirstInWalkOrder"),
     .orchestra = row("OverlayRefusalW3OrchWalk.CycleClosingThroughABaseComponent "
                      "OverlayRefusalW3OrchWalk.CycleThroughAGroup")},
    {.name = "unknown reference (pin)",
     .xml = row("OverlayRefusalW3XmlPins.UnknownReferenceIsTheLoadersError "
                "OverlayRefusalW3XmlPins.UnknownComponentReferenceIsTheLoadersError "
                "OverlayRefusalW3XmlPins.UnknownGroupReferenceIsTheLoadersError"),
     .orchestra =
         row("OverlayRefusalW3OrchPins.UnknownReferenceIsTheLoadersError "
             "OverlayRefusalW3OrchPins.UnknownComponentAndGroupReferencesAreTheLoadersError "
             "OverlayRefusalW3OrchPins.NewGroupWithAnUndeclaredNumInGroupIsTheLoadersError "
             "OverlayRefusalW3OrchPins.NewGroupWithAnUnparsableNumInGroupIdIsTheLoadersError")},
    {.name = "unknown field type (pin)",
     .xml = row("OverlayRefusalW3XmlPins.UnknownFieldTypeIsTheLoadersError"),
     .orchestra = row("OverlayRefusalW3OrchPins.UnknownFieldTypeIsTheLoadersError")},
    {.name = "group-delimiter collision the merge creates (pin)",
     .xml = row("OverlayRefusalW3XmlPins.GroupDelimiterCollisionTheMergeCreates"),
     .orchestra = row("OverlayRefusalW3OrchPins.GroupDelimiterCollisionTheMergeCreates")},
    {.name = "expansion bomb, doubling",
     .xml = row("OverlayRefusalW3XmlWalk.DoublingBombRefusedByTheBudget"),
     .orchestra = row("OverlayRefusalW3OrchWalk.DoublingBombRefusedByTheBudget")},
    {.name = "expansion bomb, two empty chains",
     .xml = row("OverlayRefusalW3XmlWalk.TwoEmptyChainsRefusedByTheBudget"),
     .orchestra = row("OverlayRefusalW3OrchWalk.TwoEmptyChainsRefusedByTheBudget")},
    {.name = "header expansion",
     .xml = row("OverlayRefusalW3XmlWalk.HeaderExpansionLoadsAtThePrediction"),
     .orchestra = na("Orchestra's header is component 1024, charged standalone")},
    {.name = "side table past 65535 entries loads",
     .xml = row("OverlayRefusalW3XmlSideTable.ALaterBaseStartPastTheWrapLoadsWithItsOwnMembers "
                "OverlayRefusalW3XmlSideTable."
                "ANewComponentWhoseCountPassesTheWrapLoadsWithItsOwnMembers "
                "OverlayRefusalW3XmlSideTable."
                "ALowTaggedGroupPushingBaseGroupsPastTheWrapLoadsWithTheirOwnMembers"),
     .orchestra =
         row("OverlayRefusalW3OrchSideTable.ALaterBaseStartPastTheWrapLoadsWithItsOwnMembers "
             "OverlayRefusalW3OrchSideTable."
             "ANewComponentWhoseCountPassesTheWrapLoadsWithItsOwnMembers "
             "OverlayRefusalW3OrchSideTable."
             "ALowTaggedGroupPushingBaseGroupsPastTheWrapLoadsWithTheirOwnMembers")},
    {.name = "guard order: cycle before redeclare",
     .xml = row("OverlayRefusalW3XmlOrder.CycleIsReportedBeforeARedeclareConflict"),
     .orchestra = row("OverlayRefusalW3OrchOrder.CycleIsReportedBeforeARedeclareConflict")},
    {.name = "guard order: version before the entry cap",
     .xml = row("OverlayRefusalW3XmlOrder.VersionMismatchIsReportedBeforeTheMessageCap"),
     .orchestra = row("OverlayRefusalW3OrchOrder.VersionMismatchIsReportedBeforeTheMessageCap")},
    {.name = "budget recipe",
     .xml = row("OverlayRefusalW3Budget.ConstantEqualsTheRecipeOverTheVendoredBases"),
     .orchestra = row("OverlayRefusalW3Budget.ConstantEqualsTheRecipeOverTheVendoredBases")},
    {.name = "longest chain",
     .xml = row("OverlayRefusalW3XmlBudget.LongestChainLoadsAtThePrediction"),
     .orchestra = row("OverlayRefusalW3OrchBudget.LongestChainLoadsAtThePrediction")},
    {.name = "base over its own budget",
     .xml = row("OverlayRefusal650Xml.ABaseOverTheBudget"),
     .orchestra = row("OverlayRefusal650Orch.ABaseOverTheBudget")},
    {.name = "base over the depth cap",
     .xml = row("OverlayRefusal650Xml.ABaseOverTheDepthCap"),
     .orchestra = row("OverlayRefusal650Orch.ABaseOverTheDepthCap")},
    {.name = "expansion depth the overlay causes",
     .xml = row("OverlayRefusal650Xml.AnOverlayThatPassesTheDepthCap "
                "OverlayRefusal650Xml.AnOverlayThatReachesTheDepthCapLoads"),
     .orchestra = row("OverlayRefusal650Orch.AnOverlayThatPassesTheDepthCap "
                      "OverlayRefusal650Orch.AnOverlayThatReachesTheDepthCapLoads")},
    {.name = "header steps the overlay adds with no message",
     .xml = row("OverlayRefusal650Xml.AnOverlaysHeaderStepsAreHeldToItsBudget"),
     .orchestra = na("Orchestra's header and trailer are components, inside its total and depth")},
    {.name = "header steps the overlay adds with a message",
     .xml = row("OverlayRefusal650Xml.AnOverlaysHeaderStepsAreHeldToItsBudgetWithAMessage"),
     .orchestra = na("Orchestra's header and trailer are components, inside its total and depth")},
    {.name = "header depth the overlay causes with no message",
     .xml = row("OverlayRefusal650Xml.AnOverlaysHeaderDepthIsHeldToTheCap"),
     .orchestra = na("Orchestra's header and trailer are components, inside its total and depth")},
    {.name = "base header and trailer over the budget with no message",
     .xml = row("OverlayRefusal650Xml.ABaseWhoseHeaderAndTrailerAreOverTheBudget"),
     .orchestra = na("Orchestra's header and trailer are components, inside its total and depth")},
    {.name = "base header over the depth cap with no message",
     .xml = row("OverlayRefusal650Xml.ABaseWhoseHeaderIsOverTheDepthCap"),
     .orchestra = na("Orchestra's header and trailer are components, inside its total and depth")},
    {.name = "header measured outside the conflict records",
     .xml = row("OverlayRefusal650Xml.AHeaderGroupTheOverlayExtendsWithARepeatedTagLoads"),
     .orchestra = na("Orchestra's header and trailer are components, inside its total and depth")},
    {.name = "header charged once the overlay adds a message",
     .xml = row("OverlayRefusal650Xml.TheFirstMessageOnALargeHeaderIsChargedTheHeader"),
     .orchestra = na("Orchestra's header and trailer are components, inside its total and depth")},
    {.name = "guard order: overlay budget before the base's depth",
     .xml = row("OverlayRefusal650Xml.TheOverlaysBudgetIsReportedBeforeTheBasesDepth"),
     .orchestra = row("OverlayRefusal650Orch.TheOverlaysBudgetIsReportedBeforeTheBasesDepth")},
    {.name = "guard order: base budget before the overlay's",
     .xml = row("OverlayRefusal650Xml.TheBasesBudgetIsReportedBeforeTheOverlays"),
     .orchestra = row("OverlayRefusal650Orch.TheBasesBudgetIsReportedBeforeTheOverlays")},
    {.name = "guard order: cycle before the base's budget",
     .xml = row("OverlayRefusal650Xml.ACycleIsReportedBeforeTheBasesBudget"),
     .orchestra = row("OverlayRefusal650Orch.ACycleIsReportedBeforeTheBasesBudget")},
};

TEST(CellTable, HoldsEveryKindForEveryFormat) {
    std::set<std::string> registered;
    auto const* unit = ::testing::UnitTest::GetInstance();
    for (int i = 0; i < unit->total_test_suite_count(); ++i) {
        auto const* suite = unit->GetTestSuite(i);
        for (int j = 0; j < suite->total_test_count(); ++j) {
            registered.insert(std::string{suite->name()} + "." + suite->GetTestInfo(j)->name());
        }
    }
    for (kind const& k : kCells) {
        for (auto const& [format, c] :
             {std::pair{"QuickFIX XML", k.xml}, std::pair{"Orchestra", k.orchestra}}) {
            EXPECT_FALSE(c.detail.empty()) << k.name << " / " << format << ": empty cell";
            if (c.state == cell_state::not_applicable) {
                std::cout << "[098 W-3 cell] N/A: " << k.name << " / " << format << ": " << c.detail
                          << '\n';
            } else {
                std::string_view rest = c.detail;
                while (!rest.empty()) {
                    std::size_t const sp = rest.find(' ');
                    std::string const name{rest.substr(0, sp)};
                    EXPECT_TRUE(registered.contains(name))
                        << k.name << " / " << format << ": row '" << name << "' is not a test";
                    rest = sp == std::string_view::npos ? std::string_view{} : rest.substr(sp + 1);
                }
            }
        }
    }
}

}  // namespace
