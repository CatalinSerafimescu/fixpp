// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/capi/test_w2_dict_load_capi.cpp — W2 (.specify/665-736-group-context.md §8, §11.2; ruling
// R-W2-36 (1)): the C-ABI 1.20 BREAKING paragraphs of include/fix/c_api/dict.h, witnessed at the C
// surface. Each cell writes one QuickFIX XML document to a scratch directory and calls both loads:
// fixpp_dict_load_from_xml, and fixpp_dict_load_from_xml_with_overlay with a version-only overlay.
//
// Both calls map every refusal to one code, so a code alone cannot say which check refused. Each
// refusal cell therefore also loads the same bytes with XmlLoader and asserts the check's own text,
// and has a near-miss twin, one member changed, that both calls load. The near-miss twins also show
// that the version-only overlay is accepted, so a refusal through that overlay is the base's. The
// last refusal cells give the overlay call a base that loads and an overlay that brings the fault.
//
// Every successful load's handle is destroyed with fixpp_dict_destroy, and *out_dict starts at a
// non-null sentinel so a NULL read back was written by the call.

#include <gtest/gtest.h>

#include <exception>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory_resource>
#include <string>
#include <string_view>

#include "fix/c_api/dict.h"
#include "fix/c_api/error.h"
#include "fixpp/dict/xml_loader.hpp"
#include "support/temp_dir.hpp"

namespace {

// A non-null value no load returns.
fixpp_dict_t* sentinel() {
    static int storage = 0;
    return reinterpret_cast<fixpp_dict_t*>(&storage);
}

// The documents of one cell, written to a scratch directory removed on destruction.
class scratch {
public:
    scratch() : dir_(fixpp::test_support::unique_temp_dir("capi_w2")) {}
    ~scratch() { (void)fixpp::test_support::try_remove_temp_dir(dir_); }
    scratch(scratch const&) = delete;
    scratch& operator=(scratch const&) = delete;
    scratch(scratch&&) = delete;
    scratch& operator=(scratch&&) = delete;

    [[nodiscard]] std::string write(std::string_view name, std::string_view text) const {
        auto const p = dir_ / std::string{name};
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        EXPECT_TRUE(out.good()) << "cannot write " << p;
        return p.string();
    }

private:
    std::filesystem::path dir_;
};

// Asserts the handle is non-null exactly on FIXPP_ERR_OK, and destroys it.
void check_and_destroy(fixpp_error_t code, fixpp_dict_t* out) {
    if (code == FIXPP_ERR_OK) {
        EXPECT_NE(out, nullptr);
        EXPECT_NE(out, sentinel());
        fixpp_dict_destroy(out);
    } else {
        EXPECT_EQ(out, nullptr) << "a failure must leave *out_dict NULL";
    }
}

// The code fixpp_dict_load_from_xml returns for doc.
fixpp_error_t load_code(std::string_view doc) {
    scratch const s;
    std::string const p = s.write("dict.xml", doc);
    fixpp_dict_t* out = sentinel();
    fixpp_error_t const code = fixpp_dict_load_from_xml(p.c_str(), &out);
    check_and_destroy(code, out);
    return code;
}

// An empty QuickFIX XML overlay in the base's version.
constexpr std::string_view kVersionOnlyOverlay =
    "<fix type='FIX' major='4' minor='4' servicepack='0'>\n</fix>\n";

// The code fixpp_dict_load_from_xml_with_overlay returns for doc with overlay, by default the
// version-only one.
fixpp_error_t overlay_code(std::string_view doc, std::string_view overlay = kVersionOnlyOverlay) {
    scratch const s;
    std::string const b = s.write("base.xml", doc);
    std::string const o = s.write("overlay.xml", overlay);
    fixpp_dict_t* out = sentinel();
    fixpp_error_t const code = fixpp_dict_load_from_xml_with_overlay(b.c_str(), o.c_str(), &out);
    check_and_destroy(code, out);
    return code;
}

// The text XmlLoader refuses doc with, or the empty string when it loads.
std::string cpp_refusal(std::string_view doc) {
    try {
        auto const d =
            fixpp::dict::XmlLoader{}.load_from_string(doc, std::pmr::new_delete_resource());
        (void)d;
    } catch (std::exception const& e) {
        return e.what();
    }
    return {};
}

// The text XmlLoader refuses doc with overlay with, or the empty string when it loads.
std::string cpp_overlay_refusal(std::string_view doc, std::string_view overlay) {
    try {
        auto const d = fixpp::dict::XmlLoader{}.load_with_overlay_from_string(
            doc, overlay, std::pmr::new_delete_resource());
        (void)d;
    } catch (std::exception const& e) {
        return e.what();
    }
    return {};
}

// An overlay of the two dictionaries' version whose only content is `messages`.
std::string messages_overlay(std::string_view messages) {
    return "<fix type='FIX' major='4' minor='4' servicepack='0'><messages>" +
           std::string{messages} + "</messages></fix>";
}

// NoT(600) in M's body {T610} and in the trailer {trailer_member}: one key, M's root.
std::string body_and_trailer_xml(std::string_view trailer_member) {
    return std::string{
               R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
               R"(<field number='8' name='BeginString' type='STRING'/>)"
               R"(<field number='10' name='CheckSum' type='STRING'/>)"
               R"(<field number='35' name='MsgType' type='STRING'/>)"
               R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
               R"(<field number='610' name='T610' type='STRING'/>)"
               R"(<field number='620' name='T620' type='STRING'/>)"
               R"(<field number='612' name='F1' type='STRING'/></fields>)"
               R"(<header><field name='BeginString' required='Y'/></header>)"
               R"(<messages><message name='MMsg' msgtype='M' msgcat='app'>)"
               R"(<field name='F1' required='N'/>)"
               R"(<group name='NoT' required='N'><field name='T610' required='N'/></group>)"
               R"(</message></messages><trailer><group name='NoT' required='N'><field name=')"} +
           std::string{trailer_member} +
           R"(' required='N'/></group><field name='CheckSum' required='Y'/></trailer>)"
           R"(<components/></fix>)";
}

// The fields of the delimiter shapes: NoQ(603), NoN(604), NoP(605), NoM(606); X1(610), Y(611),
// W(612), Z(614).
constexpr std::string_view kDelimFields =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='603' name='NoQ' type='NUMINGROUP'/>)"
    R"(<field number='604' name='NoN' type='NUMINGROUP'/>)"
    R"(<field number='605' name='NoP' type='NUMINGROUP'/>)"
    R"(<field number='606' name='NoM' type='NUMINGROUP'/>)"
    R"(<field number='610' name='X1' type='STRING'/>)"
    R"(<field number='611' name='Y' type='STRING'/>)"
    R"(<field number='612' name='W' type='STRING'/>)"
    R"(<field number='614' name='Z' type='STRING'/></fields>)";

// M holds NoP{X1, NoN{Y, NoM{innermost}}}: NoM's delimiter equals its grandparent's when
// innermost is X1.
std::string grandparent_xml(std::string_view innermost) {
    return std::string{kDelimFields} +
           R"(<messages><message name='MsgM' msgtype='M' msgcat='app'>)"
           R"(<field name='MsgType' required='N'/><group name='NoP' required='N'>)"
           R"(<field name='X1' required='N'/><group name='NoN' required='N'>)"
           R"(<field name='Y' required='N'/><group name='NoM' required='N'><field name=')" +
           std::string{innermost} +
           R"(' required='N'/></group></group></group></message></messages></fix>)";
}

// §4.5 item 4's pool-order shape: M holds NoP{X1, NoN{Z}} then NoQ{W, NoN{X1}}. No enclosing
// group shares a delimiter with a group it encloses; NoN's delimiter under NoQ equals NoP's, in
// another occurrence.
std::string pool_order_xml() {
    return std::string{kDelimFields} +
           R"(<messages><message name='MsgM' msgtype='M' msgcat='app'>)"
           R"(<field name='MsgType' required='N'/><group name='NoP' required='N'>)"
           R"(<field name='X1' required='N'/><group name='NoN' required='N'>)"
           R"(<field name='Z' required='N'/></group></group><group name='NoQ' required='N'>)"
           R"(<field name='W' required='N'/><group name='NoN' required='N'>)"
           R"(<field name='X1' required='N'/></group></group></message></messages></fix>)";
}

// §2.6 item 3's shape, root P first: P(500) = {X(510)} at M's root, then
// Q(400) = {Qd(410), P{X, N(300){Zz(310)}}}. N has a capture in M, under [Q, P].
std::string sweep_root_p_first_xml() {
    return R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
           R"(<field number='35' name='MsgType' type='STRING'/>)"
           R"(<field number='400' name='Q' type='NUMINGROUP'/>)"
           R"(<field number='410' name='Qd' type='STRING'/>)"
           R"(<field number='500' name='P' type='NUMINGROUP'/>)"
           R"(<field number='510' name='X' type='STRING'/>)"
           R"(<field number='300' name='N' type='NUMINGROUP'/>)"
           R"(<field number='310' name='Zz' type='STRING'/>)"
           R"(</fields><messages><message name='MMsg' msgtype='M' msgcat='app'>)"
           R"(<field name='MsgType' required='N'/>)"
           R"(<group name='P' required='N'><field name='X' required='N'/></group>)"
           R"(<group name='Q' required='N'><field name='Qd' required='N'/>)"
           R"(<group name='P' required='N'><field name='X' required='N'/>)"
           R"(<group name='N' required='N'><field name='Zz' required='N'/></group></group></group>)"
           R"(</message></messages></fix>)";
}

}  // namespace

// dict.h, C-ABI 1.20: a count tag defined differently at one key (M's body and the trailer) is
// refused by both calls.
TEST(W2DictLoadCapi, DefinitionClashRefusedByBothLoads) {
    std::string const doc = body_and_trailer_xml("T620");
    std::string const why = cpp_refusal(doc);
    EXPECT_NE(why.find("NumInGroup tag 600 has two different group definitions at one context key "
                       "in message 'M' (definition clash)"),
              std::string::npos)
        << "XmlLoader: " << why;
    EXPECT_EQ(load_code(doc), FIXPP_ERR_CAPI_CONFIG_INVALID);
    EXPECT_EQ(overlay_code(doc), FIXPP_ERR_DICT_CONFIG);
}

TEST(W2DictLoadCapi, DefinitionClashNearMissLoadsByBothLoads) {
    std::string const doc = body_and_trailer_xml("T610");
    EXPECT_EQ(cpp_refusal(doc), "");
    EXPECT_EQ(load_code(doc), FIXPP_ERR_OK);
    EXPECT_EQ(overlay_code(doc), FIXPP_ERR_OK);
}

// dict.h, C-ABI 1.20: a nested group whose delimiter equals its grandparent's is refused by both
// calls.
TEST(W2DictLoadCapi, EnclosingDelimiterCollisionRefusedByBothLoads) {
    std::string const doc = grandparent_xml("X1");
    std::string const why = cpp_refusal(doc);
    EXPECT_NE(why.find("nested group 606 has delimiter (first_field_tag) 610 equal to an enclosing "
                       "group 605's delimiter"),
              std::string::npos)
        << "XmlLoader: " << why;
    EXPECT_EQ(load_code(doc), FIXPP_ERR_CAPI_CONFIG_INVALID);
    EXPECT_EQ(overlay_code(doc), FIXPP_ERR_DICT_CONFIG);
}

// The overlay half of dict.h's C-ABI 1.20 text ("a custom base or overlay"): the base loads by
// itself and the overlay brings the fault. The text is asserted as well as the code, because the
// overlay's own conflict check (098, "tag occurs twice at one level") maps to the same code.
TEST(W2DictLoadCapi, DefinitionClashTheOverlayIntroducesIsRefused) {
    // M's body and the trailer hold equal NoT definitions; the overlay adds T620 to the body's
    // only.
    std::string const base = body_and_trailer_xml("T610");
    std::string const overlay = messages_overlay(
        "<message name='MMsg' msgtype='M' msgcat='app'><group name='NoT' required='N'>"
        "<field name='T620' required='N'/></group></message>");
    EXPECT_EQ(cpp_refusal(base), "") << "premise: the base loads";
    std::string const why = cpp_overlay_refusal(base, overlay);
    EXPECT_NE(why.find("NumInGroup tag 600 has two different group definitions at one context key "
                       "in message 'M' (definition clash)"),
              std::string::npos)
        << "XmlLoader: " << why;
    EXPECT_EQ(overlay_code(base, overlay), FIXPP_ERR_DICT_CONFIG);
}

// The near miss: the overlay adds T620 to the message, outside both NoT definitions.
TEST(W2DictLoadCapi, OverlayAddingAScalarBesideTheTwoDefinitionsLoads) {
    std::string const base = body_and_trailer_xml("T610");
    std::string const overlay = messages_overlay(
        "<message name='MMsg' msgtype='M' msgcat='app'><field name='T620' "
        "required='N'/></message>");
    EXPECT_EQ(cpp_overlay_refusal(base, overlay), "");
    EXPECT_EQ(overlay_code(base, overlay), FIXPP_ERR_OK);
}

// The overlay adds message U with NoP{X1, NoN{Y, NoM{innermost}}}.
std::string grandparent_overlay(std::string_view innermost) {
    return messages_overlay(
        "<message name='MsgU' msgtype='U' msgcat='app'><group name='NoP' required='N'>"
        "<field name='X1' required='N'/><group name='NoN' required='N'>"
        "<field name='Y' required='N'/><group name='NoM' required='N'><field name='" +
        std::string{innermost} + "' required='N'/></group></group></group></message>");
}
TEST(W2DictLoadCapi, EnclosingDelimiterCollisionTheOverlayIntroducesIsRefused) {
    std::string const base = grandparent_xml("Z");
    std::string const overlay = grandparent_overlay("X1");
    EXPECT_EQ(cpp_refusal(base), "") << "premise: the base loads";
    std::string const why = cpp_overlay_refusal(base, overlay);
    EXPECT_NE(why.find("nested group 606 has delimiter (first_field_tag) 610 equal to an enclosing "
                       "group 605's delimiter"),
              std::string::npos)
        << "XmlLoader: " << why;
    EXPECT_EQ(overlay_code(base, overlay), FIXPP_ERR_DICT_CONFIG);
}
TEST(W2DictLoadCapi, EnclosingDelimiterNearMissTheOverlayAddsLoads) {
    std::string const base = grandparent_xml("Z");
    std::string const overlay = grandparent_overlay("Z");
    EXPECT_EQ(cpp_overlay_refusal(base, overlay), "");
    EXPECT_EQ(overlay_code(base, overlay), FIXPP_ERR_OK);
}

TEST(W2DictLoadCapi, EnclosingDelimiterNearMissLoadsByBothLoads) {
    std::string const doc = grandparent_xml("Z");
    EXPECT_EQ(cpp_refusal(doc), "");
    EXPECT_EQ(load_code(doc), FIXPP_ERR_OK);
    EXPECT_EQ(overlay_code(doc), FIXPP_ERR_OK);
}

// dict.h, C-ABI 1.20: a dictionary only the former first-seen delimiter check refused loads.
TEST(W2DictLoadCapi, FirstSeenCheckOnlyShapeLoadsByBothLoads) {
    std::string const doc = pool_order_xml();
    EXPECT_EQ(cpp_refusal(doc), "");
    EXPECT_EQ(load_code(doc), FIXPP_ERR_OK);
    EXPECT_EQ(overlay_code(doc), FIXPP_ERR_OK);
}

// dict.h, C-ABI 1.20: a dictionary the former completeness check refused, each of whose count tags
// has a capture in its message, loads.
TEST(W2DictLoadCapi, CompletenessCheckOnlyShapeLoadsByBothLoads) {
    std::string const doc = sweep_root_p_first_xml();
    EXPECT_EQ(cpp_refusal(doc), "");
    EXPECT_EQ(load_code(doc), FIXPP_ERR_OK);
    EXPECT_EQ(overlay_code(doc), FIXPP_ERR_OK);
}
