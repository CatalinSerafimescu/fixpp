// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/dictionary/test_650_base_loader_guards.cpp — fixpp#650, the limits of the base
// dictionary's own graph (.specify/650-676-677-loader-guards.md §2.1, §2.2, §2.5, §5).
//
// The `BaseGraph650*` cells call `check_xml_base_graph` and `check_orchestra_base_graph`
// (src/dictionary/overlay_merge.hpp) directly. Those walk each definition once and expand
// nothing. The `BaseLoad650*` cells go through the loaders' `load_from_string`, except those that
// call a width test or a refusal directly, because no document of a usable size reaches it.
//
// ⚠️ Without the guards some `BaseLoad650*` documents exhaust memory or overflow the stack.
// On a tree or a mutant that lacks one, never run this binary unfiltered: run one cell at a
// time, under `ulimit -v`.

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory_resource>
#include <pugixml.hpp>
#include <string>
#include <string_view>
#include <typeinfo>
#include <vector>

#include "dictionary_internal.hpp"
#include "fixpp/dict/dictionary.hpp"
#include "fixpp/dict/error.hpp"
#include "fixpp/dict/orchestra_loader.hpp"
#include "fixpp/dict/xml_loader.hpp"
#include "overlay_merge.hpp"
#include "reused_tag_census.hpp"
#include "support/base_limit_docs_650.hpp"
#include "support/dict_width_fixtures_102.hpp"

namespace {

namespace docs = fixpp::test650;
namespace ov = fixpp::dict::detail::overlay;
using fixpp::dict::orchestra_parse_error;
using fixpp::dict::xml_parse_error;
// The element builders of both formats.
using namespace fixpp::test102::width;  // NOLINT(google-build-using-namespace)

// ── Documents ────────────────────────────────────────────────────────────────

// The parts of a document that differ between cells, each the inner text of its container.
// `header` and `trailer` are whole elements and QuickFIX XML only; `groups` is Orchestra only.
struct parts {
    std::string header;
    std::string trailer;
    std::string messages;
    std::string components;
    std::string groups;
    std::string fields;
};

std::string xml_doc(parts const& p) {
    return std::string{kXmlOpen} + p.header + p.trailer + "<messages>" + p.messages +
           "</messages>\n<components>" + p.components + "</components>\n<fields>" + p.fields +
           "</fields>\n</fix>\n";
}

std::string orch_doc(parts const& p) {
    return std::string{kOrchOpen} + "<fixr:fields>" + p.fields +
           "</fixr:fields>\n<fixr:components>" + p.components +
           "</fixr:components>\n<fixr:groups>" + p.groups + "</fixr:groups>\n<fixr:messages>" +
           p.messages + "</fixr:messages>\n" + std::string{kOrchClose};
}

// ── The checks, over a document's text ───────────────────────────────────────

using check_fn = ov::graph_figures (*)(pugi::xml_document const&);

ov::graph_figures run(check_fn check, std::string const& text) {
    pugi::xml_document doc;
    EXPECT_TRUE(doc.load_buffer(text.data(), text.size())) << "the cell's document is malformed";
    return check(doc);
}

void expect_figures(ov::graph_figures const& f, std::uint64_t total, std::uint64_t sections,
                    std::uint32_t depth, std::string_view row) {
    EXPECT_EQ(f.total, total) << row;
    EXPECT_EQ(f.sections, sections) << row;
    EXPECT_EQ(f.depth, depth) << row;
}

// The exact dynamic type and the whole message.
template <class E>
void expect_refused(check_fn check, std::string const& text, std::string_view what,
                    std::string_view row) {
    try {
        ov::graph_figures const f = run(check, text);
        ADD_FAILURE() << row << ": accepted, total " << f.total << ", sections " << f.sections
                      << ", depth " << f.depth;
    } catch (std::exception const& e) {
        EXPECT_STREQ(typeid(e).name(), typeid(E).name()) << row << ": " << e.what();
        EXPECT_EQ(std::string_view{e.what()}, what) << row;
    }
}

// ── The vendored bases ───────────────────────────────────────────────────────

constexpr std::string_view kOrchestraFile = "OrchestraFIXLatest.xml";

struct vendored {
    std::string_view file;
    std::uint64_t total;
    std::uint64_t sections;
    std::uint32_t depth;
};

// Expected figures. Re-derive them outside this library, by a plain recursion over each file:
// a definition costs one step per child element, plus the cost of what the child names or
// holds; its depth is 1 plus its deepest such child's. `total` sums header, message and trailer
// for each message (Orchestra: the message's structure), then every component, then the
// first group met of each NumInGroup tag, with messages in msgType order. `sections` is the
// QuickFIX-XML header plus trailer, once.
constexpr vendored kVendored[] = {
    {.file = "FIX40.xml", .total = 946, .sections = 21, .depth = 2},
    {.file = "FIX41.xml", .total = 1329, .sections = 25, .depth = 3},
    {.file = "FIX42.xml", .total = 3071, .sections = 30, .depth = 3},
    {.file = "FIX43.xml", .total = 7249, .sections = 34, .depth = 5},
    {.file = "FIX44.xml", .total = 21895, .sections = 33, .depth = 10},
    {.file = "FIX50.xml", .total = 25528, .sections = 0, .depth = 10},
    {.file = "FIX50SP1.xml", .total = 32158, .sections = 0, .depth = 10},
    {.file = "FIX50SP2.xml", .total = 496099, .sections = 0, .depth = 18},
    {.file = "FIXT11.xml", .total = 352, .sections = 36, .depth = 2},
    {.file = kOrchestraFile, .total = 450119, .sections = 0, .depth = 11},
};

std::string vendored_text(std::string_view file) {
    std::filesystem::path const dir =
        file == kOrchestraFile ? FIXPP_ORCHESTRA_DATA_DIR : FIXPP_DICT_DATA_DIR;
    std::ifstream in(dir / std::string{file}, std::ios::binary);
    EXPECT_TRUE(in.good()) << "cannot open " << file;
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

ov::graph_figures vendored_figures(std::string_view file) {
    return run(file == kOrchestraFile ? ov::check_orchestra_base_graph : ov::check_xml_base_graph,
               vendored_text(file));
}

TEST(BaseGraph650Vendored, TheTableHoldsEveryRuntimeBase) {
    EXPECT_EQ(std::size(kVendored), fixpp_test_support::kRuntimeDicts.size() + 1);
    for (std::string_view const name : fixpp_test_support::kRuntimeDicts) {
        EXPECT_NE(std::ranges::find(kVendored, name, &vendored::file), std::end(kVendored)) << name;
    }
}

TEST(BaseGraph650Vendored, FiguresEqualTheRecursionOverEachFile) {
    for (vendored const& v : kVendored) {
        expect_figures(vendored_figures(v.file), v.total, v.sections, v.depth, v.file);
    }
}

// The build's own counter, read through 098's seam with an overlay that adds nothing.
TEST(BaseGraph650Vendored, TotalEqualsTheBuildsStepCounter) {
    for (vendored const& v : kVendored) {
        std::string const base = vendored_text(v.file);
        pugi::xml_document doc;
        ASSERT_TRUE(doc.load_buffer(base.data(), base.size())) << v.file;
        pugi::xml_node const root = doc.document_element();
        auto const attr = [&](char const* name) {
            return " " + std::string{name} + "='" + root.attribute(name).as_string("") + "'";
        };
        auto* const mr = std::pmr::new_delete_resource();
        auto const p =
            v.file == kOrchestraFile
                ? ov::probe_orchestra_overlay_from_string(
                      base,
                      "<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/"
                      "repository'" +
                          attr("version") + "/>",
                      mr)
                : ov::probe_xml_overlay_from_string(base,
                                                    "<fix" + attr("type") + attr("major") +
                                                        attr("minor") + attr("servicepack") + "/>",
                                                    mr);
        EXPECT_TRUE(p.dictionary.has_value()) << v.file;
        EXPECT_EQ(vendored_figures(v.file).total, p.counter) << v.file;
    }
}

// The recipe of both constants. Rounding up to a power of two hides an error in the figures,
// so this row says nothing about them: the two cells above do.
TEST(BaseGraph650Vendored, BothConstantsEqualTheirRecipes) {
    std::uint64_t largest = 0;
    std::uint32_t deepest = 0;
    for (vendored const& v : kVendored) {
        ov::graph_figures const f = vendored_figures(v.file);
        largest = std::max(largest, f.total);
        deepest = std::max(deepest, f.depth);
    }
    EXPECT_EQ(ov::kBaseExpansionBudget, std::bit_ceil(2 * (largest + ov::kExpansionBudget)));
    EXPECT_EQ(std::size_t{ov::kMaxExpansionDepth},
              std::bit_ceil(deepest + 1 + 2 * (ov::kMaxNewComponents - 1) + (ov::kMaxDepth - 4)));
}

// ── The budget ───────────────────────────────────────────────────────────────

// `docs::budget_xml` for Orchestra: component Big holds `kBig` fields, and one message refers to
// it many times and adds fields of its own, so the total is
//   refs * (1 + kBig) + message fields + kBig (Big on its own),
// plus the one field each of components 1024 and 1025. `extra` more message fields are
// `extra` more steps.
constexpr std::uint32_t kBig = 2047;
constexpr std::uint32_t kBigField = 10000;
constexpr std::uint32_t kMessageField = 20000;

std::string budget_orch(std::uint32_t extra) {
    parts p;
    std::string big;
    for (std::uint32_t i = 0; i < kBig; ++i) {
        big += o_fref(kBigField + i);
        p.fields += o_field_def(kBigField + i, "B" + std::to_string(i), "String");
    }
    p.fields += o_field_def(8, "BeginString", "String") + o_field_def(10, "CheckSum", "String");
    p.components = o_comp(1024, "StandardHeader", o_fref(8)) +
                   o_comp(1025, "StandardTrailer", o_fref(10)) + o_comp(2000, "Big", big);
    std::string body;
    for (std::uint32_t i = 0; i < 2046; ++i) {
        body += o_cref(2000);
    }
    for (std::uint32_t i = 0; i < 2047 + extra; ++i) {
        body += o_fref(kMessageField + i);
        p.fields += o_field_def(kMessageField + i, "M" + std::to_string(i), "String");
    }
    p.messages = o_msg(1, "NewOrderSingle", "D", body);
    return orch_doc(p);
}

TEST(BaseGraph650Budget, ATotalEqualToTheBudgetIsAccepted) {
    static_assert(ov::kBaseExpansionBudget == 4194304);
    expect_figures(run(ov::check_xml_base_graph, docs::budget_xml(0)), 4194304, 0, 2, "XML");
    expect_figures(run(ov::check_orchestra_base_graph, budget_orch(0)), 4194304, 0, 2, "Orchestra");
}

TEST(BaseGraph650Budget, OneStepMoreIsRefused) {
    expect_refused<xml_parse_error>(
        ov::check_xml_base_graph, docs::budget_xml(1),
        "dict::xml_parse_error: the base dictionary expands to 4194305 steps, more than the base "
        "expansion budget of 4194304",
        "XML");
    expect_refused<orchestra_parse_error>(
        ov::check_orchestra_base_graph, budget_orch(1),
        "dict::orchestra_parse_error: the base dictionary expands to 4194305 steps, more than the "
        "base expansion budget of 4194304",
        "Orchestra");
}

// ── The depth ────────────────────────────────────────────────────────────────

// A chain of `levels` components that no message refers to, each holding one field and the
// next. Declared head first, the walk meets each link through its parent; declared head last,
// every link is already finished when its parent is walked.
enum class declared : std::uint8_t { head_first, head_last };

template <class Link>
std::string chain(std::uint32_t levels, declared order, Link link) {
    std::string out;
    for (std::uint32_t i = 0; i < levels; ++i) {
        out += link(order == declared::head_first ? i : levels - 1 - i);
    }
    return out;
}

std::string chain_xml(std::uint32_t levels, declared order) {
    parts p;
    p.fields = x_field_def(58, "Text", "STRING");
    p.components = chain(levels, order, [&](std::uint32_t i) {
        return x_comp("C" + std::to_string(i),
                      x_fref("Text") +
                          (i + 1 < levels ? x_cref("C" + std::to_string(i + 1)) : std::string{}));
    });
    return xml_doc(p);
}

std::string chain_orch(std::uint32_t levels, declared order) {
    parts p;
    p.fields = o_field_def(58, "Text", "String");
    p.components = chain(levels, order, [&](std::uint32_t i) {
        return o_comp(2000 + i, "C" + std::to_string(i),
                      o_fref(58) + (i + 1 < levels ? o_cref(2001 + i) : std::string{}));
    });
    return orch_doc(p);
}

TEST(BaseGraph650Depth, AChainAtTheCapIsAcceptedInEitherOrder) {
    static_assert(ov::kMaxExpansionDepth == 256);
    for (declared const order : {declared::head_first, declared::head_last}) {
        std::string const row = order == declared::head_first ? "head first" : "head last";
        EXPECT_EQ(run(ov::check_xml_base_graph, chain_xml(256, order)).depth, 256U)
            << "XML, " << row;
        EXPECT_EQ(run(ov::check_orchestra_base_graph, chain_orch(256, order)).depth, 256U)
            << "Orchestra, " << row;
    }
}

TEST(BaseGraph650Depth, OneLevelMoreIsRefusedInEitherOrder) {
    for (declared const order : {declared::head_first, declared::head_last}) {
        std::string const row = order == declared::head_first ? "head first" : "head last";
        expect_refused<xml_parse_error>(
            ov::check_xml_base_graph, chain_xml(257, order),
            "dict::xml_parse_error: the base dictionary expands 257 levels deep, more than the "
            "expansion depth cap of 256",
            "XML, " + row);
        expect_refused<orchestra_parse_error>(
            ov::check_orchestra_base_graph, chain_orch(257, order),
            "dict::orchestra_parse_error: the base dictionary expands 257 levels deep, more than "
            "the expansion depth cap of 256",
            "Orchestra, " + row);
    }
}

// ── The header and trailer ───────────────────────────────────────────────────

std::string const& section_fields() {
    static std::string const s =
        x_field_def(1, "F1", "STRING") + x_field_def(2, "F2", "STRING") +
        x_field_def(3, "F3", "STRING") + x_field_def(101, "NoA", "NUMINGROUP") +
        x_field_def(102, "NoB", "NUMINGROUP") + x_field_def(103, "NoC", "NUMINGROUP");
    return s;
}

// The header is the longer and the deeper section: header → NoA → component Big.
parts header_heavy() {
    parts p;
    p.header = "<header>" + x_fref("F1") + x_group("NoA", x_fref("F2") + x_cref("Big")) +
               x_fref("F3") + "</header>\n";
    p.trailer = "<trailer>" + x_fref("F2") + "</trailer>\n";
    p.components = x_comp("Big", x_fref("F1") + x_fref("F3"));
    p.fields = section_fields();
    return p;
}

// With no message the main walk visits the components alone. The sections still have their own
// step figure, and their depth counts.
TEST(BaseGraph650Sections, WithNoMessageTheyAreMeasuredOutsideTheTotal) {
    expect_figures(run(ov::check_xml_base_graph, xml_doc(header_heavy())), 2, 8, 3,
                   "header heavier");

    parts p;
    p.header = "<header>" + x_fref("F1") + x_fref("F2") + x_fref("F3") + "</header>\n";
    p.trailer =
        "<trailer>" + x_group("NoA", x_group("NoB", x_group("NoC", x_fref("F1")))) + "</trailer>\n";
    p.fields = section_fields();
    expect_figures(run(ov::check_xml_base_graph, xml_doc(p)), 0, 7, 4, "trailer deeper");
}

// A message charges both sections, and the group the header holds, to the total as well.
TEST(BaseGraph650Sections, WithAMessageTheyAreInTheTotalToo) {
    parts p = header_heavy();
    p.messages = docs::x_msg(x_fref("F1"));
    expect_figures(run(ov::check_xml_base_graph, xml_doc(p)), 15, 8, 3, "one message");
}

// Orchestra's header and trailer are components, so the total holds them with no message.
TEST(BaseGraph650Sections, OrchestraHasNoneApart) {
    parts p;
    p.fields = o_field_def(1, "F1", "String") + o_field_def(2, "F2", "String") +
               o_field_def(101, "NoA", "NumInGroup");
    p.components = o_comp(1024, "StandardHeader", o_fref(1) + o_gref(3000)) +
                   o_comp(2000, "Big", o_fref(1) + o_fref(2));
    p.groups = o_group(3000, "GrpA", 101, o_fref(2) + o_cref(2000));
    expect_figures(run(ov::check_orchestra_base_graph, orch_doc(p)), 14, 0, 3, "Orchestra");
}

// Component E0 is empty and each E(n) refers to E(n-1) twice; the header refers to the last
// one twice, then holds `header_tail`, and the trailer refers to it once. The components alone
// stay under the budget.
parts heavy_sections(std::string_view header_tail = {}) {
    parts p;
    p.components = docs::doubling_xml("E", 20, {});
    p.fields = section_fields();
    p.header =
        "<header>" + x_cref("E20") + x_cref("E20") + std::string{header_tail} + "</header>\n";
    p.trailer = "<trailer>" + x_cref("E20") + "</trailer>\n";
    return p;
}

TEST(BaseGraph650Sections, TheirStepsAreHeldToTheBudget) {
    parts p = heavy_sections();
    std::string const with_sections = xml_doc(p);
    p.header.clear();
    p.trailer.clear();
    EXPECT_LT(run(ov::check_xml_base_graph, xml_doc(p)).total, ov::kBaseExpansionBudget);
    expect_refused<xml_parse_error>(
        ov::check_xml_base_graph, with_sections,
        "dict::xml_parse_error: the base dictionary expands to 6291453 steps, more than the base "
        "expansion budget of 4194304",
        "sections over the budget");
}

TEST(BaseGraph650Sections, TheirDepthIsHeldToTheCap) {
    auto const nested = [](int groups) {
        parts p;
        std::string body = x_fref("F1");
        for (int i = 0; i < groups; ++i) {
            body = x_group("NoA", body);
        }
        p.header = "<header>" + body + "</header>\n";
        p.fields = section_fields();
        return xml_doc(p);
    };
    expect_figures(run(ov::check_xml_base_graph, nested(255)), 0, 256, 256, "at the cap");
    expect_refused<xml_parse_error>(
        ov::check_xml_base_graph, nested(256),
        "dict::xml_parse_error: the base dictionary expands 257 levels deep, more than the "
        "expansion depth cap of 256",
        "one level more");
}

// ── The cycle ────────────────────────────────────────────────────────────────

TEST(BaseGraph650Cycle, IsRefusedAndNamed) {
    parts x;
    x.components = x_comp("LoopA", x_cref("LoopB")) + x_comp("LoopB", x_cref("LoopA"));
    expect_refused<xml_parse_error>(
        ov::check_xml_base_graph, xml_doc(x),
        "dict::xml_parse_error: component reference cycle: component LoopA -> component LoopB -> "
        "component LoopA",
        "XML components");

    // component → group → component, the group reached through its definition.
    parts o;
    o.fields = o_field_def(101, "NoA", "NumInGroup");
    o.components = o_comp(2000, "Loop", o_gref(3000));
    o.groups = o_group(3000, "GrpA", 101, o_cref(2000));
    expect_refused<orchestra_parse_error>(
        ov::check_orchestra_base_graph, orch_doc(o),
        "dict::orchestra_parse_error: component reference cycle: component 2000 Loop -> group 3000 "
        "GrpA -> component 2000 Loop",
        "Orchestra group and component");
}

// ══ The loaders ══════════════════════════════════════════════════════════════

using load_fn = void (*)(std::string const&);

void load_xml(std::string const& text) {
    (void)fixpp::dict::XmlLoader{}.load_from_string(text, std::pmr::new_delete_resource());
}

void load_orch(std::string const& text) {
    (void)fixpp::dict::OrchestraLoader{}.load_from_string(text, std::pmr::new_delete_resource());
}

// Empty when the load is refused with exactly this type and message; otherwise what it did.
template <class E>
std::string load_mismatch(load_fn load, std::string const& text, std::string_view what) {
    try {
        load(text);
    } catch (std::exception const& e) {
        if (typeid(e) == typeid(E) && what == e.what()) {
            return {};
        }
        return std::string{"refused as "} + typeid(e).name() + ": " + e.what();
    }
    return "loaded";
}

template <class E>
void expect_load_refused(load_fn load, std::string const& text, std::string_view what,
                         std::string_view row) {
    EXPECT_EQ(load_mismatch<E>(load, text, what), "") << row << ", expected: " << what;
}

// For a document that ends the process when a guard is missing: the load runs in a child, which
// exits 0 only on the expected refusal. `std::exit`, so that the child writes its coverage
// profile.
template <class E>
[[noreturn]] void load_and_exit(load_fn load, std::string const& text, std::string_view what) {
    std::string const m = load_mismatch<E>(load, text, what);
    std::fputs(m.c_str(), stderr);
    std::exit(m.empty() ? 0 : 1);  // NOLINT(concurrency-mt-unsafe): the child has one thread
}

template <class E>
void expect_load_refused_in_child(load_fn load, std::string const& text, std::string_view what,
                                  std::string_view row) {
    EXPECT_EXIT(load_and_exit<E>(load, text, what), testing::ExitedWithCode(0), "")
        << row << ", expected: " << what;
}

void expect_loads(load_fn load, std::string const& text, std::string_view row) {
    try {
        load(text);
    } catch (std::exception const& e) {
        ADD_FAILURE() << row << ": refused: " << e.what();
    }
}

// ── The cycle ────────────────────────────────────────────────────────────────

TEST(BaseLoad650Cycle, AComponentThatRefersToItself) {
    parts x;
    x.fields = x_field_def(1, "F1", "STRING");
    x.components = x_comp("Loop", x_fref("F1") + x_cref("Loop"));
    x.messages = docs::x_msg(x_cref("Loop"));
    expect_load_refused_in_child<xml_parse_error>(
        load_xml, xml_doc(x),
        "dict::xml_parse_error: component reference cycle: component Loop -> component Loop",
        "XML");

    parts o;
    o.fields = o_field_def(1, "F1", "String");
    o.components = o_comp(2000, "Loop", o_fref(1) + o_cref(2000));
    o.messages = o_msg(1, "NewOrderSingle", "D", o_cref(2000));
    expect_load_refused_in_child<orchestra_parse_error>(
        load_orch, orch_doc(o),
        "dict::orchestra_parse_error: component reference cycle: component 2000 Loop -> component "
        "2000 Loop",
        "Orchestra");
}

TEST(BaseLoad650Cycle, TwoComponentsNoMessageReaches) {
    parts x;
    x.fields = x_field_def(1, "F1", "STRING");
    x.components = x_comp("LoopA", x_cref("LoopB")) + x_comp("LoopB", x_cref("LoopA"));
    x.messages = docs::x_msg(x_fref("F1"));
    expect_load_refused_in_child<xml_parse_error>(
        load_xml, xml_doc(x),
        "dict::xml_parse_error: component reference cycle: component LoopA -> component LoopB -> "
        "component LoopA",
        "XML");

    parts o;
    o.fields = o_field_def(1, "F1", "String");
    o.components = o_comp(2000, "LoopA", o_cref(2001)) + o_comp(2001, "LoopB", o_cref(2000));
    o.messages = o_msg(1, "NewOrderSingle", "D", o_fref(1));
    expect_load_refused_in_child<orchestra_parse_error>(
        load_orch, orch_doc(o),
        "dict::orchestra_parse_error: component reference cycle: component 2000 LoopA -> component "
        "2001 LoopB -> component 2000 LoopA",
        "Orchestra");
}

TEST(BaseLoad650Cycle, AnOrchestraGroup) {
    parts itself;
    itself.fields = o_field_def(1, "F1", "String") + o_field_def(101, "NoA", "NumInGroup");
    itself.messages = o_msg(1, "NewOrderSingle", "D", o_gref(3000));
    parts through = itself;

    itself.groups = o_group(3000, "GrpA", 101, o_fref(1) + o_gref(3000));
    expect_load_refused_in_child<orchestra_parse_error>(
        load_orch, orch_doc(itself),
        "dict::orchestra_parse_error: component reference cycle: group 3000 GrpA -> group 3000 "
        "GrpA",
        "group to itself");

    through.groups = o_group(3000, "GrpA", 101, o_fref(1) + o_cref(2000));
    through.components = o_comp(2000, "Inner", o_gref(3000));
    expect_load_refused_in_child<orchestra_parse_error>(
        load_orch, orch_doc(through),
        "dict::orchestra_parse_error: component reference cycle: group 3000 GrpA -> component 2000 "
        "Inner -> group 3000 GrpA",
        "group to component to group");
}

// ── The budget ───────────────────────────────────────────────────────────────

// Component D0 holds a declared field and each D(n) refers to D(n-1) twice. With one message
// that refers to D(links) alone, the total is 9 * 2^links - 2 * links - 6: D(n) costs
// 3 * 2^n - 2, each D is also a root of its own, and the message adds its reference.
std::string doubling_xml(int links) { return docs::doubling_xml("D", links, x_fref("F1")); }

constexpr std::uint32_t kDoublingId = 5000;

std::string doubling_orch(std::uint32_t links) {
    std::string out = o_comp(kDoublingId, "D0", o_fref(1));
    for (std::uint32_t n = 1; n <= links; ++n) {
        out += o_comp(kDoublingId + n, "D" + std::to_string(n),
                      o_cref(kDoublingId + n - 1) + o_cref(kDoublingId + n - 1));
    }
    return out;
}

// One cell per format, since each exhausts memory without the guard.
TEST(BaseLoad650Budget, AnXmlDoublingChain) {
    parts x;
    x.fields = x_field_def(1, "F1", "STRING");
    x.components = doubling_xml(40);
    x.messages = docs::x_msg(x_cref("D40"));
    expect_load_refused_in_child<xml_parse_error>(
        load_xml, xml_doc(x),
        "dict::xml_parse_error: the base dictionary expands to 9895604649898 steps, more than the "
        "base expansion budget of 4194304",
        "XML");
}

TEST(BaseLoad650Budget, AnOrchestraDoublingChain) {
    parts o;
    o.fields = o_field_def(1, "F1", "String");
    o.components = doubling_orch(40);
    o.messages = o_msg(1, "NewOrderSingle", "D", o_cref(kDoublingId + 40));
    expect_load_refused_in_child<orchestra_parse_error>(
        load_orch, orch_doc(o),
        "dict::orchestra_parse_error: the base dictionary expands to 9895604649898 steps, more "
        "than the base expansion budget of 4194304",
        "Orchestra");
}

// Really built, so each loader's own step counter meets its limit exactly.
TEST(BaseLoad650Budget, ATotalEqualToTheBudgetLoads) {
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer) || \
    __has_feature(undefined_behavior_sanitizer)
    GTEST_SKIP() << "a build of the whole budget runs in the plain lanes only";
#endif
#endif
    expect_loads(load_xml, docs::budget_xml(0), "XML");
    expect_loads(load_orch, budget_orch(0), "Orchestra");
}

TEST(BaseLoad650Budget, OneStepMore) {
    expect_load_refused<xml_parse_error>(
        load_xml, docs::budget_xml(1),
        "dict::xml_parse_error: the base dictionary expands to 4194305 steps, more than the base "
        "expansion budget of 4194304",
        "XML");
    expect_load_refused<orchestra_parse_error>(
        load_orch, budget_orch(1),
        "dict::orchestra_parse_error: the base dictionary expands to 4194305 steps, more than the "
        "base expansion budget of 4194304",
        "Orchestra");
}

// ── The depth ────────────────────────────────────────────────────────────────

// `levels` groups nested in one another, each with a count tag of its own, the innermost
// holding a field. The definition that holds the nest is one level more.
constexpr std::uint32_t kNestTag = 6000;
constexpr std::uint32_t kNestId = 3000;

std::string nest_xml(std::uint32_t levels) {
    std::string body = x_fref("F1");
    for (std::uint32_t i = levels; i-- > 0;) {
        body = x_group("NoNest" + std::to_string(i), body);
    }
    return body;
}

std::string nest_xml_fields(std::uint32_t levels) {
    std::string out;
    for (std::uint32_t i = 0; i < levels; ++i) {
        out += x_field_def(kNestTag + i, "NoNest" + std::to_string(i), "NUMINGROUP");
    }
    return out;
}

// Adds the nest's groups and fields to `p`; `kNestId` is its outermost group.
void add_nest_orch(parts& p, std::uint32_t levels) {
    for (std::uint32_t i = 0; i < levels; ++i) {
        p.fields += o_field_def(kNestTag + i, "NoNest" + std::to_string(i), "NumInGroup");
        p.groups += o_group(kNestId + i, "Nest" + std::to_string(i), kNestTag + i,
                            i + 1 < levels ? o_gref(kNestId + i + 1) : o_fref(1));
    }
}

std::string nest_message_orch(std::uint32_t levels) {
    parts p;
    p.fields = o_field_def(1, "F1", "String");
    add_nest_orch(p, levels);
    p.messages = o_msg(1, "NewOrderSingle", "D", o_gref(kNestId));
    return orch_doc(p);
}

constexpr std::string_view kXmlDepth257 =
    "dict::xml_parse_error: the base dictionary expands 257 levels deep, more than the expansion "
    "depth cap of 256";
constexpr std::string_view kOrchDepth257 =
    "dict::orchestra_parse_error: the base dictionary expands 257 levels deep, more than the "
    "expansion depth cap of 256";

TEST(BaseLoad650Depth, AGroupNestAtTheCapLoads) {
    expect_loads(load_xml, docs::nest_xml(255), "XML");
    expect_loads(load_orch, nest_message_orch(255), "Orchestra");
}

TEST(BaseLoad650Depth, AGroupNestOneLevelDeeper) {
    expect_load_refused<xml_parse_error>(load_xml, docs::nest_xml(256), kXmlDepth257, "XML");
    expect_load_refused<orchestra_parse_error>(load_orch, nest_message_orch(256), kOrchDepth257,
                                               "Orchestra");
}

TEST(BaseLoad650Depth, AComponentChainAtTheCapLoads) {
    for (declared const order : {declared::head_first, declared::head_last}) {
        expect_loads(load_xml, chain_xml(256, order), "XML");
        expect_loads(load_orch, chain_orch(256, order), "Orchestra");
    }
}

TEST(BaseLoad650Depth, AComponentChainOneLevelDeeper) {
    for (declared const order : {declared::head_first, declared::head_last}) {
        std::string const row = order == declared::head_first ? "head first" : "head last";
        expect_load_refused<xml_parse_error>(load_xml, chain_xml(257, order), kXmlDepth257,
                                             "XML, " + row);
        expect_load_refused<orchestra_parse_error>(load_orch, chain_orch(257, order), kOrchDepth257,
                                                   "Orchestra, " + row);
    }
}

// ── The header and trailer, in a document with no message ────────────────────

TEST(BaseLoad650Sections, AVeryDeepHeader) {
    constexpr int kLevels = 30000;
    constexpr std::string_view kNames[] = {"NoA", "NoB", "NoC"};
    parts p;
    p.fields = section_fields();
    p.header = "<header>";
    for (int i = 0; i < kLevels; ++i) {
        p.header += "<group name='" + std::string{kNames[i % 3]} + "' required='N'>";
    }
    p.header += x_fref("F1");
    for (int i = 0; i < kLevels; ++i) {
        p.header += "</group>";
    }
    p.header += "</header>\n";
    expect_load_refused_in_child<xml_parse_error>(
        load_xml, xml_doc(p),
        "dict::xml_parse_error: the base dictionary expands 30001 levels deep, more than the "
        "expansion depth cap of 256",
        "XML");
}

TEST(BaseLoad650Sections, ANestAtTheCapInEachLoads) {
    parts p;
    p.fields = x_field_def(1, "F1", "STRING") + nest_xml_fields(255);
    p.header = "<header>" + nest_xml(255) + "</header>\n";
    p.trailer = "<trailer>" + nest_xml(255) + "</trailer>\n";
    expect_loads(load_xml, xml_doc(p), "XML");
}

TEST(BaseLoad650Sections, TheirStepsOverTheBudget) {
    expect_load_refused<xml_parse_error>(
        load_xml, xml_doc(heavy_sections()),
        "dict::xml_parse_error: the base dictionary expands to 6291453 steps, more than the base "
        "expansion budget of 4194304",
        "XML");
}

// ── The 32-bit widths (.specify/650-676-677-loader-guards.md §2.6) ────────────

// The handle's memory is a small buffer with nothing behind it, so a pool of the size this
// document asks for cannot be had from it.
void load_orch_bounded(std::string const& text) {
    std::vector<std::byte> buffer(std::size_t{1024} * 1024);
    std::pmr::monotonic_buffer_resource mr{buffer.data(), buffer.size(),
                                           std::pmr::null_memory_resource()};
    (void)fixpp::dict::OrchestraLoader{}.load_from_string(text, &mr);
}

TEST(BaseLoad650Widths, ANamePoolPast32Bits) {
    expect_loads(load_orch_bounded, chain_orch(2, declared::head_first), "a small document fits");
    expect_load_refused<orchestra_parse_error>(
        load_orch_bounded,
        docs::shared_codeset("<fixr:code value='" + std::string(65538, 'v') + "'/>"),
        "dict::orchestra_parse_error: the dictionary's names and code texts need 4295032830 bytes, "
        "more than a 32-bit offset can address",
        "one code text, shared by every field");
}

// The codes have no text, so only their number passes 32 bits.
//
// ⚠️ Without the count, this document needs more memory than any machine that runs it: run the
// cell alone, under `ulimit -v`.
TEST(BaseLoad650Widths, ACodeCountPast32Bits) {
    std::string codes;
    for (int i = 0; i < 65538; ++i) {
        codes += "<fixr:code/>";
    }
    expect_load_refused<orchestra_parse_error>(load_orch_bounded, docs::shared_codeset(codes),
                                               "dict::orchestra_parse_error: the code sets expand "
                                               "to 4295032830 codes over the fields that "
                                               "use them, more than a 32-bit index can address",
                                               "codes with no text, shared by every field");
}

TEST(BaseLoad650Widths, TheTestAdmitsTheLastValueThatFits) {
    using fixpp::dict::detail::fits_u32;
    EXPECT_TRUE(fits_u32(0));
    EXPECT_TRUE(fits_u32(4294967295));
    EXPECT_FALSE(fits_u32(4294967296));
}

// The pool test itself, in both formats: a document that reaches it in QuickFIX XML needs more
// than 4 GiB of distinct names. The exact type, since one of the two derives from the other.
TEST(BaseLoad650Widths, APoolOneByteTooWideIsRefusedInEachFormat) {
    using ov::source_format;
    EXPECT_NO_THROW(ov::check_pool_width(4294967295, source_format::quickfix_xml));
    EXPECT_NO_THROW(ov::check_pool_width(4294967295, source_format::orchestra));

    auto const refused_as = [](source_format format) {
        try {
            ov::check_pool_width(4294967296, format);
        } catch (std::exception const& e) {
            return std::string{typeid(e).name()} + ": " + e.what();
        }
        return std::string{"accepted"};
    };
    EXPECT_EQ(refused_as(source_format::quickfix_xml),
              std::string{typeid(xml_parse_error).name()} +
                  ": dict::xml_parse_error: the dictionary's names and code texts need 4294967296 "
                  "bytes, more than a 32-bit offset can address");
    EXPECT_EQ(refused_as(source_format::orchestra),
              std::string{typeid(orchestra_parse_error).name()} +
                  ": dict::orchestra_parse_error: the dictionary's names and code texts need "
                  "4294967296 bytes, more than a 32-bit offset can address");
}

// The refusal of the build's own counters, which no document reaches while the walk before the
// build is right. Both limits differ from the defaults and from each other, so no text can carry
// the other's number. With an overlay the format selects nothing.
TEST(BaseLoad650Counters, ARefusedBuildNamesItsCountItsLimitAndWhoIsAtFault) {
    using ov::build_count;
    using ov::source_format;
    constexpr std::uint64_t kSteps = 1234567;
    constexpr std::uint32_t kDepth = 321;
    static_assert(kSteps != ov::kBaseExpansionBudget && kDepth != ov::kMaxExpansionDepth);

    // The exact dynamic type and the whole text; empty when nothing is thrown.
    auto const refused_as = [&](build_count count, bool overlay, source_format format) {
        std::string outcome;
        try {
            ov::refuse_build(count, {.steps = kSteps, .depth = kDepth, .overlay = overlay}, format);
        } catch (std::exception const& e) {
            outcome = std::string{typeid(e).name()} + ": " + e.what();
        }
        return outcome;
    };
    std::string const xml = std::string{typeid(xml_parse_error).name()} + ": ";
    std::string const orch = std::string{typeid(orchestra_parse_error).name()} + ": ";
    std::string const over = std::string{typeid(fixpp::dict::overlay_limit_error).name()} + ": ";

    EXPECT_EQ(refused_as(build_count::steps, false, source_format::quickfix_xml),
              xml +
                  "dict::xml_parse_error: expansion step count passed its limit of 1234567 during "
                  "the build (internal model drift)");
    EXPECT_EQ(refused_as(build_count::steps, false, source_format::orchestra),
              orch +
                  "dict::orchestra_parse_error: expansion step count passed its limit of 1234567 "
                  "during the build (internal model drift)");
    EXPECT_EQ(refused_as(build_count::depth, false, source_format::quickfix_xml),
              xml +
                  "dict::xml_parse_error: expansion depth passed its cap of 321 during the build "
                  "(internal model drift)");
    EXPECT_EQ(refused_as(build_count::depth, false, source_format::orchestra),
              orch +
                  "dict::orchestra_parse_error: expansion depth passed its cap of 321 during the "
                  "build (internal model drift)");
    EXPECT_EQ(
        refused_as(build_count::section_depth, false, source_format::quickfix_xml),
        xml +
            "dict::xml_parse_error: section walk depth passed its cap of 321 during the build "
            "(internal model drift)");
    EXPECT_EQ(refused_as(build_count::section_depth, false, source_format::orchestra),
              orch +
                  "dict::orchestra_parse_error: section walk depth passed its cap of 321 during "
                  "the build (internal model drift)");

    for (source_format const format : {source_format::quickfix_xml, source_format::orchestra}) {
        EXPECT_EQ(refused_as(build_count::steps, true, format),
                  over +
                      "dict::overlay_limit_error: expansion step count exceeded the pre-walk "
                      "prediction (internal model drift)");
        EXPECT_EQ(refused_as(build_count::depth, true, format),
                  over +
                      "dict::overlay_limit_error: expansion depth passed its cap of 321 during "
                      "the build (internal model drift)");
        EXPECT_EQ(refused_as(build_count::section_depth, true, format),
                  over +
                      "dict::overlay_limit_error: section walk depth passed its cap of 321 "
                      "during the build (internal model drift)");
    }
}

// ── The order of the refusals ────────────────────────────────────────────────

// The message reaches the cycle, and the components also hold a doubling chain over the
// budget and a chain over the depth cap.
TEST(BaseLoad650Order, ACycleBeforeTheBudgetAndTheDepth) {
    auto const chain_x = [](std::uint32_t i) {
        return x_comp("C" + std::to_string(i),
                      i < 256 ? x_cref("C" + std::to_string(i + 1)) : x_fref("F1"));
    };
    parts x;
    x.fields = x_field_def(1, "F1", "STRING");
    x.components = x_comp("Loop", x_cref("Loop")) + doubling_xml(20) +
                   chain(257, declared::head_first, chain_x);
    x.messages = docs::x_msg(x_cref("Loop"));
    expect_load_refused_in_child<xml_parse_error>(
        load_xml, xml_doc(x),
        "dict::xml_parse_error: component reference cycle: component Loop -> component Loop",
        "XML");

    auto const chain_o = [](std::uint32_t i) {
        return o_comp(4000 + i, "C" + std::to_string(i), i < 256 ? o_cref(4001 + i) : o_fref(1));
    };
    parts o;
    o.fields = o_field_def(1, "F1", "String");
    o.components = o_comp(2000, "Loop", o_cref(2000)) + doubling_orch(20) +
                   chain(257, declared::head_first, chain_o);
    o.messages = o_msg(1, "NewOrderSingle", "D", o_cref(2000));
    expect_load_refused_in_child<orchestra_parse_error>(
        load_orch, orch_doc(o),
        "dict::orchestra_parse_error: component reference cycle: component 2000 Loop -> component "
        "2000 Loop",
        "Orchestra");
}

// A doubling chain over the budget and a group nest over the depth cap, in one message.
TEST(BaseLoad650Order, TheBudgetBeforeTheDepthInAMessage) {
    parts x;
    x.fields = x_field_def(1, "F1", "STRING") + nest_xml_fields(256);
    x.components = doubling_xml(19);
    x.messages = docs::x_msg(x_cref("D19") + nest_xml(256));
    expect_load_refused<xml_parse_error>(
        load_xml, xml_doc(x),
        "dict::xml_parse_error: the base dictionary expands to 4751701 steps, more than the base "
        "expansion budget of 4194304",
        "XML");

    parts o;
    o.fields = o_field_def(1, "F1", "String");
    add_nest_orch(o, 256);
    o.components = doubling_orch(19);
    o.messages = o_msg(1, "NewOrderSingle", "D", o_cref(kDoublingId + 19) + o_gref(kNestId));
    expect_load_refused<orchestra_parse_error>(
        load_orch, orch_doc(o),
        "dict::orchestra_parse_error: the base dictionary expands to 4784853 steps, more than the "
        "base expansion budget of 4194304",
        "Orchestra");
}

// The same two in the header of a document with no message.
TEST(BaseLoad650Order, TheBudgetBeforeTheDepthInTheHeader) {
    parts p = heavy_sections(nest_xml(256));
    p.fields += nest_xml_fields(256);
    expect_load_refused<xml_parse_error>(
        load_xml, xml_doc(p),
        "dict::xml_parse_error: the base dictionary expands to 6291710 steps, more than the base "
        "expansion budget of 4194304",
        "XML");
}

// ── What the base check leaves as it was ─────────────────────────────────────

// The check runs after `parse_document`, so that step's own refusals come first.
TEST(BaseLoad650Controls, AMissingMessagesBlockIsReportedBeforeACycle) {
    auto const without = [](std::string text, std::string_view piece) {
        std::size_t const at = text.find(piece);
        EXPECT_NE(at, std::string::npos) << piece;
        return text.erase(at, piece.size());
    };
    parts x;
    x.fields = x_field_def(1, "F1", "STRING");
    x.components = x_comp("Loop", x_cref("Loop"));
    expect_load_refused<xml_parse_error>(
        load_xml, without(xml_doc(x), "<messages></messages>\n"),
        "dict::xml_parse_error: missing <messages> block under <fix>", "XML");

    parts o;
    o.fields = o_field_def(1, "F1", "String");
    o.components = o_comp(2000, "Loop", o_cref(2000));
    expect_load_refused<orchestra_parse_error>(
        load_orch, without(orch_doc(o), "<fixr:messages></fixr:messages>\n"),
        "dict::orchestra_parse_error: missing <fixr:messages> block", "Orchestra");
}

// 098's DOCTYPE and element-depth refusals are the overlay's, not the base's. In Orchestra,
// whose definitions refer to one another by id, the deep elements are annotations.
TEST(BaseLoad650Controls, ADoctypeAndDeepElementsLoad) {
    constexpr std::uint32_t kLevels = ov::kMaxDepth + 8;
    expect_loads(load_xml, "<!DOCTYPE fix>\n" + docs::nest_xml(kLevels), "XML");

    std::string deep;
    for (std::uint32_t i = 0; i < kLevels; ++i) {
        deep = "<fixr:annotation>" + deep + "</fixr:annotation>";
    }
    parts o;
    o.fields = o_field_def(1, "F1", "String");
    o.components = o_comp(2000, "Annotated", o_fref(1) + deep);
    o.messages = o_msg(1, "NewOrderSingle", "D", o_cref(2000));
    expect_loads(load_orch, "<!DOCTYPE repository>\n" + orch_doc(o), "Orchestra");
}

// A group is expanded only where a message or a component refers to it, so one that nothing
// reaches does no harm, though it refers to itself.
TEST(BaseLoad650Controls, AnOrchestraGroupNothingReachesMayReachItself) {
    parts o;
    o.fields = o_field_def(1, "F1", "String") + o_field_def(101, "NoA", "NumInGroup");
    o.groups = o_group(3000, "Unused", 101, o_fref(1) + o_gref(3000));
    o.messages = o_msg(1, "NewOrderSingle", "D", o_fref(1));
    expect_loads(load_orch, orch_doc(o), "Orchestra");
}

}  // namespace
