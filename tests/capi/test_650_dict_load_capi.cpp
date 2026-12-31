// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/capi/test_650_dict_load_capi.cpp — fixpp#650, #676 and #763 at the C surface: the C-ABI
// 1.22 BREAKING paragraphs of include/fix/c_api/dict.h (.specify/650-676-677-loader-guards.md §5,
// rows R16, S1 and S2).
//
// Each call maps every refusal of a dictionary to one code, so a code alone cannot say which check
// refused. Each refusal cell therefore also loads the same files in C++ and asserts the check's
// own text, and has a control the same calls load.
//
// ⚠️ Without the guards the cycle cell overflows the stack: on such a tree run one cell at a time.

#include <gtest/gtest.h>

#include <exception>
#include <filesystem>
#include <fixpp/dict/load_any.hpp>
#include <fstream>
#include <ios>
#include <memory_resource>
#include <string>
#include <string_view>

#include "fix/c_api/dict.h"
#include "fix/c_api/error.h"
#include "support/base_limit_docs_650.hpp"
#include "support/temp_dir.hpp"

namespace {

namespace docs = fixpp::test650;
namespace w = fixpp::test102::width;

// A non-null value no load returns.
fixpp_dict_t* sentinel() {
    static int storage = 0;
    return reinterpret_cast<fixpp_dict_t*>(&storage);
}

// One base and one overlay, written to a scratch directory removed on destruction.
class files {
public:
    files(std::string_view base_text, std::string_view overlay_text)
        : dir_(fixpp::test_support::unique_temp_dir("capi_650")),
          base_(write("base.xml", base_text)),
          overlay_(write("overlay.xml", overlay_text)) {}
    ~files() { (void)fixpp::test_support::try_remove_temp_dir(dir_); }
    files(files const&) = delete;
    files& operator=(files const&) = delete;
    files(files&&) = delete;
    files& operator=(files&&) = delete;

    // The code of fixpp_dict_load_from_xml on the base.
    [[nodiscard]] fixpp_error_t plain() const {
        fixpp_dict_t* out = sentinel();
        return finish(fixpp_dict_load_from_xml(base_.c_str(), &out), out);
    }
    // The code of fixpp_dict_load_from_xml_with_overlay on both.
    [[nodiscard]] fixpp_error_t with_overlay() const {
        fixpp_dict_t* out = sentinel();
        return finish(fixpp_dict_load_from_xml_with_overlay(base_.c_str(), overlay_.c_str(), &out),
                      out);
    }
    // The text the C++ load behind each call refuses with, or the empty string.
    [[nodiscard]] std::string cpp_plain() const {
        return refusal(
            [&] { (void)fixpp::dict::load_any(base_, std::pmr::new_delete_resource()); });
    }
    [[nodiscard]] std::string cpp_with_overlay() const {
        return refusal([&] {
            (void)fixpp::dict::load_any_with_overlay(base_, overlay_,
                                                     std::pmr::new_delete_resource());
        });
    }

private:
    [[nodiscard]] std::string write(std::string_view name, std::string_view text) const {
        auto const p = dir_ / std::string{name};
        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        EXPECT_TRUE(out.good()) << "cannot write " << p;
        return p.string();
    }
    // Asserts the handle is non-null exactly on FIXPP_ERR_OK, and destroys it.
    static fixpp_error_t finish(fixpp_error_t code, fixpp_dict_t* out) {
        if (code == FIXPP_ERR_OK) {
            EXPECT_NE(out, nullptr);
            EXPECT_NE(out, sentinel());
            fixpp_dict_destroy(out);
        } else {
            EXPECT_EQ(out, nullptr) << "a failure must leave *out_dict NULL";
        }
        return code;
    }
    template <class Load>
    static std::string refusal(Load const& load) {
        try {
            load();
        } catch (std::exception const& e) {
            return e.what();
        }
        return {};
    }

    std::filesystem::path dir_;
    std::string base_;
    std::string overlay_;
};

constexpr std::string_view kXmlVersionOnly =
    "<fix type='FIX' major='4' minor='4' servicepack='0'>\n</fix>\n";

// Both calls refuse `base`, the second with an overlay that adds nothing: 10 and 200.
void expect_base_refused(std::string_view base, std::string_view overlay, std::string_view text) {
    files const f(base, overlay);
    EXPECT_EQ(f.cpp_plain(), text);
    EXPECT_EQ(f.plain(), FIXPP_ERR_CAPI_CONFIG_INVALID);
    EXPECT_EQ(f.cpp_with_overlay(), text);
    EXPECT_EQ(f.with_overlay(), FIXPP_ERR_DICT_CONFIG);
}

void expect_both_load(std::string_view base, std::string_view overlay) {
    files const f(base, overlay);
    EXPECT_EQ(f.cpp_plain(), "");
    EXPECT_EQ(f.plain(), FIXPP_ERR_OK);
    EXPECT_EQ(f.cpp_with_overlay(), "");
    EXPECT_EQ(f.with_overlay(), FIXPP_ERR_OK);
}

}  // namespace

// ── R16: the limits of a base dictionary ─────────────────────────────────────

TEST(DictLoadCapi650, AComponentCycle) {
    expect_base_refused(docs::cycle_xml(), kXmlVersionOnly,
                        "dict::xml_parse_error: component reference cycle: component Loop -> "
                        "component Loop");
}

TEST(DictLoadCapi650, OneStepOverTheBudget) {
    expect_base_refused(docs::budget_xml(1), kXmlVersionOnly,
                        "dict::xml_parse_error: the base dictionary expands to 4194305 steps, more "
                        "than the base expansion budget of 4194304");
}

TEST(DictLoadCapi650, OneLevelOverTheDepthCap) {
    expect_base_refused(docs::nest_xml(256), kXmlVersionOnly,
                        "dict::xml_parse_error: the base dictionary expands 257 levels deep, more "
                        "than the expansion depth cap of 256");
}

TEST(DictLoadCapi650, AtTheDepthCapLoads) {
    expect_both_load(docs::nest_xml(255), kXmlVersionOnly);
}

// The base's component chain is at the depth cap, and the overlay adds one component that refers to
// its head.
TEST(DictLoadCapi650, AnOverlayThatPassesTheDepthCap) {
    std::string chain;
    for (int i = 0; i < 256; ++i) {
        chain += w::x_comp("K" + std::to_string(i),
                           i < 255 ? w::x_cref("K" + std::to_string(i + 1)) : w::x_fref("F1"));
    }
    files const f(
        docs::xml_doc(docs::x_msg(w::x_fref("F1")), chain, w::x_field_def(1, "F1", "STRING")),
        "<fix type='FIX' major='4' minor='4' servicepack='0'><components>" +
            w::x_comp("Over", w::x_cref("K0")) + "</components></fix>");
    EXPECT_EQ(f.cpp_plain(), "") << "premise: the base loads";
    EXPECT_EQ(f.plain(), FIXPP_ERR_OK);
    EXPECT_EQ(f.cpp_with_overlay(),
              "dict::overlay_limit_error: the overlay makes the expansion 257 levels deep, more "
              "than the expansion depth cap of 256");
    EXPECT_EQ(f.with_overlay(), FIXPP_ERR_DICT_LIMIT_EXCEEDED);
}

// ── fixpp#676: texts past a 32-bit offset ────────────────────────────────────

// Orchestra: every field shares one code set, so its one text counts once per field.
TEST(DictLoadCapi650, NamesPast32Bits) {
    std::string fields;
    for (std::uint32_t tag = 1; tag <= 65535; ++tag) {
        fields += "<fixr:field id='" + std::to_string(tag) + "' type='Shared'/>";
    }
    expect_base_refused(
        std::string{w::kOrchOpen} + "<fixr:codeSets><fixr:codeSet name='Shared' type='String'>" +
            "<fixr:code value='" + std::string(65538, 'v') +
            "'/></fixr:codeSet></fixr:codeSets>\n<fixr:fields>" + fields +
            "</fixr:fields>\n<fixr:messages/>\n" + std::string{w::kOrchClose},
        std::string{w::kOrchOpen} + std::string{w::kOrchClose},
        "dict::orchestra_parse_error: the dictionary's names and code texts need 4295032830 bytes, "
        "more than a 32-bit offset can address");
}

// ── S1, S2: fixpp#763, an enclosing group's delimiter as any member ──────────

namespace {

// NoP(605){X1(610), NoN(604){Y(611), member}} in message D.
std::string nested_member_xml(std::string_view member) {
    return docs::xml_doc(
        docs::x_msg(w::x_group(
            "NoP", w::x_fref("X1") + w::x_fref("W") +
                       w::x_group("NoN", w::x_fref("Y") + (member.empty() ? std::string{}
                                                                          : w::x_fref(member))))),
        "",
        w::x_field_def(604, "NoN", "NUMINGROUP") + w::x_field_def(605, "NoP", "NUMINGROUP") +
            w::x_field_def(610, "X1", "STRING") + w::x_field_def(611, "Y", "STRING") +
            w::x_field_def(612, "W", "STRING"));
}

// The overlay adds `member` to NoN in message D.
std::string nested_member_overlay(std::string_view member) {
    return "<fix type='FIX' major='4' minor='4' servicepack='0'><messages>" +
           docs::x_msg(w::x_group("NoP", w::x_group("NoN", w::x_fref(member)))) +
           "</messages></fix>";
}

constexpr std::string_view kMemberCollision =
    "fixpp::dict::group_delimiter_collision_error: nested group 604 holds 610, the delimiter of "
    "its enclosing group 605, as a member; a nested group must not hold an enclosing group's "
    "delimiter";

}  // namespace

TEST(DictLoadCapi650, ANestedMemberIsTheEnclosingDelimiter) {
    expect_base_refused(nested_member_xml("X1"), kXmlVersionOnly, kMemberCollision);
}

// The near miss: W is a member of both groups and the delimiter of neither.
TEST(DictLoadCapi650, ANestedMemberSharedWithTheEnclosingGroupLoads) {
    expect_both_load(nested_member_xml("W"), kXmlVersionOnly);
}

// The text is asserted as well as the code, because the overlay's own conflict check (098) maps to
// the same code.
TEST(DictLoadCapi650, AnOverlayAddsTheEnclosingDelimiterToANestedGroup) {
    files const f(nested_member_xml(""), nested_member_overlay("X1"));
    EXPECT_EQ(f.cpp_plain(), "") << "premise: the base loads";
    EXPECT_EQ(f.cpp_with_overlay(), kMemberCollision);
    EXPECT_EQ(f.with_overlay(), FIXPP_ERR_DICT_CONFIG);
}

TEST(DictLoadCapi650, AnOverlayAddsASharedMemberToANestedGroupLoads) {
    expect_both_load(nested_member_xml(""), nested_member_overlay("W"));
}
