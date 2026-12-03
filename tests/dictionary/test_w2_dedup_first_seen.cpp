// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/dictionary/test_w2_dedup_first_seen.cpp — W2 D-685-1 (fixpp#685; design note
// .specify/665-736-group-context.md §3.5 items 1 and 2): a tag a message declares more than once
// keeps the attributes of its FIRST occurrence in expansion order (header, body, trailer; document
// order, components inline) in Dictionary::field_ref, on every standard library.
//
// Item 1, the sweep: for each loader, a generated document declares one tag at top level and
// inside one or two groups, each occurrence with a distinct (rule, group_no_tag,
// component_index), in every declaration order, under several paddings of unrelated fields and
// several placements of the occurrences among them. The expected attributes are the first
// occurrence the generator itself emitted. An unstable sort can keep the first by chance, so a
// lane where every shape passes before D-685-1 records the cell as a pin, not a RED (§3.5).
//
// Item 2, the shipped cell: on FIX50.xml, each message in which LegOptionRatio or LegPrice occurs
// more than once with different innermost enclosing components must report the first
// occurrence's component. The oracle walks the XML with pugixml, independently of the loader:
// a componentRef sets the innermost component and a group keeps it, as the loader's expansion
// does; the component's index comes from Dictionary::component(name).
//
// Item 1's helper cell: detail::dedupe_message_fields over a long run of a few tags, the RED a
// lane gets when the sweep happens to keep every first occurrence (§3.5 item 1); its mutant
// replaces the helper's stable sort by std::ranges::sort.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/field_ref.hpp>
#include <fixpp/dict/orchestra_loader.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <map>
#include <memory_resource>
#include <optional>
#include <pugixml.hpp>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "dictionary_internal.hpp"

namespace {

using fixpp::dict::Dictionary;
using fixpp::dict::field_presence;
using fixpp::dict::FieldRef;

// ── Item 1: the generated sweep ────────────────────────────────────────────────────

// The three occurrences of the swept tag. T: top level, optional. G: a member of NoG(600),
// required. H: a member of NoH(601), optional, inside the component CompH. Every pair differs
// in at least one attribute field_ref reports.
enum class occ : std::uint8_t { top, in_g, in_h };

char occ_letter(occ o) {
    switch (o) {
        case occ::top:
            return 'T';
        case occ::in_g:
            return 'G';
        case occ::in_h:
            return 'H';
    }
    return '?';
}

// Where the occurrences sit among the padding fields.
enum class placement : std::uint8_t { front, spread, back };

char const* placement_name(placement p) {
    switch (p) {
        case placement::front:
            return "front";
        case placement::spread:
            return "spread";
        case placement::back:
            return "back";
    }
    return "?";
}

// The swept tag's number relative to the padding tags (2000 + 2i): below, between, above.
enum class rank : std::uint8_t { low, mid, high };

char const* rank_name(rank r) {
    switch (r) {
        case rank::low:
            return "low";
        case rank::mid:
            return "mid";
        case rank::high:
            return "high";
    }
    return "?";
}

constexpr std::uint16_t kNoG = 600;
constexpr std::uint16_t kNoH = 601;
constexpr std::uint16_t kG1 = 610;
constexpr std::uint16_t kH1 = 611;
constexpr std::uint16_t kPadBase = 2000;

std::uint16_t swept_tag(rank r, std::size_t padding) {
    switch (r) {
        case rank::low:
            return 1001;
        case rank::mid:
            return static_cast<std::uint16_t>(kPadBase + 2U * (padding / 2U) + 1U);
        case rank::high:
            return 9001;
    }
    return 0;
}

struct shape {
    std::vector<occ> order;
    std::size_t padding = 0;
    placement where = placement::front;
    rank tag_rank = rank::low;

    [[nodiscard]] std::string name() const {
        std::string s;
        for (occ const o : order) {
            s += occ_letter(o);
        }
        return s + "/pad" + std::to_string(padding) + "/" + placement_name(where) + "/" +
               rank_name(tag_rank);
    }
};

// One body item: a padding field (its index) or an occurrence.
struct item {
    bool is_pad = false;
    std::size_t pad = 0;
    occ o = occ::top;
};

std::vector<item> body_items(shape const& s) {
    std::vector<item> out;
    std::size_t const m = s.order.size();
    // Padding index before which occurrence k is placed.
    std::vector<std::size_t> at(m, 0);
    for (std::size_t k = 0; k < m; ++k) {
        switch (s.where) {
            case placement::front:
                at[k] = 0;
                break;
            case placement::spread:
                at[k] = (k + 1U) * s.padding / (m + 1U);
                break;
            case placement::back:
                at[k] = s.padding;
                break;
        }
    }
    std::size_t k = 0;
    for (std::size_t i = 0; i <= s.padding; ++i) {
        while (k < m && at[k] == i) {
            out.push_back(item{.is_pad = false, .pad = 0, .o = s.order[k]});
            ++k;
        }
        if (i < s.padding) {
            out.push_back(item{.is_pad = true, .pad = i, .o = occ::top});
        }
    }
    return out;
}

std::string pad_name(std::size_t i) { return "P" + std::to_string(i); }

std::string xml_for(shape const& s) {
    std::uint16_t const x = swept_tag(s.tag_rank, s.padding);
    std::ostringstream os;
    os << "<fix major='4' minor='4'><header><field name='BeginString' required='Y'/></header>"
       << "<messages><message name='M' msgtype='M' msgcat='app'>";
    for (item const& it : body_items(s)) {
        if (it.is_pad) {
            os << "<field name='" << pad_name(it.pad) << "' required='N'/>";
            continue;
        }
        switch (it.o) {
            case occ::top:
                os << "<field name='X' required='N'/>";
                break;
            case occ::in_g:
                os << "<group name='NoG' required='N'><field name='G1' required='N'/>"
                   << "<field name='X' required='Y'/></group>";
                break;
            case occ::in_h:
                os << "<component name='CompH' required='N'/>";
                break;
        }
    }
    os << "</message></messages><trailer><field name='CheckSum' required='Y'/></trailer>"
       << "<components><component name='CompH'><group name='NoH' required='N'>"
       << "<field name='H1' required='N'/><field name='X' required='N'/></group></component>"
       << "</components><fields>"
       << "<field number='8' name='BeginString' type='STRING'/>"
       << "<field number='10' name='CheckSum' type='STRING'/>"
       << "<field number='" << kNoG << "' name='NoG' type='NUMINGROUP'/>"
       << "<field number='" << kNoH << "' name='NoH' type='NUMINGROUP'/>"
       << "<field number='" << kG1 << "' name='G1' type='STRING'/>"
       << "<field number='" << kH1 << "' name='H1' type='STRING'/>"
       << "<field number='" << x << "' name='X' type='STRING'/>";
    for (std::size_t i = 0; i < s.padding; ++i) {
        os << "<field number='" << (kPadBase + 2U * i) << "' name='" << pad_name(i)
           << "' type='STRING'/>";
    }
    os << "</fields></fix>";
    return os.str();
}

// Orchestra ids: component 1024 is the header, 1025 the trailer, 3001 is CompH; groups 1 (NoG)
// and 2 (NoH).
std::string orchestra_for(shape const& s) {
    std::uint16_t const x = swept_tag(s.tag_rank, s.padding);
    std::ostringstream os;
    os << "<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository' "
          "name='FIX.Latest' version='FIX.Latest_EP303'><fixr:fields>"
       << "<fixr:field id='8' name='BeginString' type='String'/>"
       << "<fixr:field id='10' name='CheckSum' type='String'/>"
       << "<fixr:field id='" << kNoG << "' name='NoG' type='NumInGroup'/>"
       << "<fixr:field id='" << kNoH << "' name='NoH' type='NumInGroup'/>"
       << "<fixr:field id='" << kG1 << "' name='G1' type='String'/>"
       << "<fixr:field id='" << kH1 << "' name='H1' type='String'/>"
       << "<fixr:field id='" << x << "' name='X' type='String'/>";
    for (std::size_t i = 0; i < s.padding; ++i) {
        os << "<fixr:field id='" << (kPadBase + 2U * i) << "' name='" << pad_name(i)
           << "' type='String'/>";
    }
    os << "</fixr:fields><fixr:components>"
       << "<fixr:component id='1024' name='StandardHeader'>"
          "<fixr:fieldRef id='8' presence='required'/></fixr:component>"
       << "<fixr:component id='1025' name='StandardTrailer'>"
          "<fixr:fieldRef id='10' presence='required'/></fixr:component>"
       << "<fixr:component id='3001' name='CompH'><fixr:groupRef id='2'/></fixr:component>"
       << "</fixr:components><fixr:groups>"
       << "<fixr:group id='1' name='GrpG'><fixr:numInGroup id='" << kNoG << "'/>"
       << "<fixr:fieldRef id='" << kG1 << "'/><fixr:fieldRef id='" << x
       << "' presence='required'/></fixr:group>"
       << "<fixr:group id='2' name='GrpH'><fixr:numInGroup id='" << kNoH << "'/>"
       << "<fixr:fieldRef id='" << kH1 << "'/><fixr:fieldRef id='" << x << "'/></fixr:group>"
       << "</fixr:groups><fixr:messages><fixr:message id='1' name='M' msgType='M'>"
       << "<fixr:structure><fixr:componentRef id='1024'/>";
    for (item const& it : body_items(s)) {
        if (it.is_pad) {
            os << "<fixr:fieldRef id='" << (kPadBase + 2U * it.pad) << "'/>";
            continue;
        }
        switch (it.o) {
            case occ::top:
                os << "<fixr:fieldRef id='" << x << "'/>";
                break;
            case occ::in_g:
                os << "<fixr:groupRef id='1'/>";
                break;
            case occ::in_h:
                os << "<fixr:componentRef id='3001'/>";
                break;
        }
    }
    os << "<fixr:componentRef id='1025'/></fixr:structure></fixr:message></fixr:messages>"
       << "</fixr:repository>";
    return os.str();
}

// The attributes the occurrence `o` was declared with, spelled from the generator's own
// declarations; CompH's index is read from the loaded dictionary by name.
struct attrs {
    field_presence rule = field_presence::NotDeclared;
    std::uint16_t group_no_tag = 0;
    std::uint32_t component_index = 0;
};

attrs expected_for(occ o, Dictionary const& d) {
    switch (o) {
        case occ::top:
            return {.rule = field_presence::Optional, .group_no_tag = 0, .component_index = 0};
        case occ::in_g:
            return {.rule = field_presence::Required, .group_no_tag = kNoG, .component_index = 0};
        case occ::in_h: {
            auto const c = d.component("CompH");
            return {.rule = field_presence::Optional,
                    .group_no_tag = kNoH,
                    .component_index = c ? c->component_id + 1U : 0U};
        }
    }
    return {};
}

std::vector<shape> all_shapes() {
    std::vector<std::vector<occ>> const orders = {
        {occ::top, occ::in_g},
        {occ::in_g, occ::top},
        {occ::top, occ::in_g, occ::in_h},
        {occ::top, occ::in_h, occ::in_g},
        {occ::in_g, occ::top, occ::in_h},
        {occ::in_g, occ::in_h, occ::top},
        {occ::in_h, occ::top, occ::in_g},
        {occ::in_h, occ::in_g, occ::top},
    };
    // Every padding is above each standard library's insertion-sort threshold for a run.
    std::vector<std::size_t> const paddings = {40, 100, 300};
    std::vector<shape> out;
    for (auto const& o : orders) {
        for (std::size_t const p : paddings) {
            for (placement const w : {placement::front, placement::spread, placement::back}) {
                for (rank const r : {rank::low, rank::mid, rank::high}) {
                    out.push_back(shape{.order = o, .padding = p, .where = w, .tag_rank = r});
                }
            }
        }
    }
    return out;
}

enum class loader : std::uint8_t { xml, orchestra };

// Loads every shape with `which` and checks field_ref(M, X) against the first occurrence. Each
// mismatch is its own failure naming the shape; a shape the loader refuses is a failure too.
void sweep(loader which) {
    std::size_t mismatches = 0;
    std::size_t loaded = 0;
    std::vector<shape> const shapes = all_shapes();
    for (shape const& s : shapes) {
        std::pmr::monotonic_buffer_resource arena;
        std::optional<Dictionary> d;
        try {
            d.emplace(
                which == loader::xml
                    ? fixpp::dict::XmlLoader{}.load_from_string(xml_for(s), &arena)
                    : fixpp::dict::OrchestraLoader{}.load_from_string(orchestra_for(s), &arena));
        } catch (std::exception const& e) {
            ADD_FAILURE() << s.name() << ": the loader refused the shape: " << e.what();
            continue;
        }
        ++loaded;
        std::uint16_t const x = swept_tag(s.tag_rank, s.padding);
        attrs const want = expected_for(s.order.front(), *d);
        if (s.order.front() == occ::in_h) {
            EXPECT_NE(want.component_index, 0U) << s.name() << ": setup: CompH has an index";
        }
        FieldRef const got = d->field_ref("M", x);
        bool const same = got.rule == want.rule && got.group_no_tag == want.group_no_tag &&
                          got.component_index == want.component_index;
        if (!same) {
            ++mismatches;
            ADD_FAILURE() << s.name() << ": field_ref(M, " << x << ") is not the first occurrence ("
                          << occ_letter(s.order.front()) << "): rule " << static_cast<int>(got.rule)
                          << " want " << static_cast<int>(want.rule) << ", group_no_tag "
                          << got.group_no_tag << " want " << want.group_no_tag
                          << ", component_index " << got.component_index << " want "
                          << want.component_index;
        }
    }
    EXPECT_EQ(loaded, shapes.size()) << "every shape loads";
    EXPECT_EQ(mismatches, 0U) << mismatches << " of " << shapes.size()
                              << " shapes kept an occurrence other than the first";
}

TEST(W2DedupFirstSeen, XmlSweep_FieldRefIsTheFirstOccurrence) { sweep(loader::xml); }
TEST(W2DedupFirstSeen, OrchestraSweep_FieldRefIsTheFirstOccurrence) { sweep(loader::orchestra); }

// ── Item 1's helper cell: detail::dedupe_message_fields directly ──────────────────

// A run long enough for every library's introsort, over a few tags in a scrambled order. Each
// entry carries its input position in component_index, so a survivor names which occurrence it
// was; the expected survivor of each tag is that tag's first entry, found by a forward scan.
TEST(W2DedupFirstSeen, Helper_KeepsTheFirstEntryOfEachTag) {
    constexpr std::size_t kEntries = 1000;
    constexpr std::uint32_t kTags = 7;
    std::vector<FieldRef> fields;
    std::uint32_t state = 12345;
    for (std::size_t i = 0; i < kEntries; ++i) {
        state = state * 1103515245U + 12345U;
        FieldRef f{};
        f.tag = static_cast<std::uint16_t>(100U + (state >> 16U) % kTags);
        f.component_index = static_cast<std::uint32_t>(i);
        fields.push_back(f);
    }
    std::map<std::uint16_t, std::uint32_t> first;
    for (FieldRef const& f : fields) {
        first.try_emplace(f.tag, f.component_index);
    }
    ASSERT_EQ(first.size(), kTags) << "setup: every tag occurs";

    fixpp::dict::detail::dedupe_message_fields(fields);

    ASSERT_EQ(fields.size(), first.size()) << "one entry per tag";
    std::size_t k = 0;
    for (auto const& [tag, pos] : first) {
        EXPECT_EQ(fields[k].tag, tag) << "entry " << k << ": sorted by tag";
        EXPECT_EQ(fields[k].component_index, pos) << "tag " << tag << ": the first entry survives";
        ++k;
    }
}

// ── Item 2: shipped FIX50.xml ──────────────────────────────────────────────────────

struct occurrence {
    std::string component;  // innermost enclosing component; empty when none
};

// Appends, in expansion order, each occurrence of a field named in `names` under `node`.
void walk(pugi::xml_node node, std::string const& component,
          std::map<std::string, pugi::xml_node> const& components,
          std::set<std::string> const& names, std::map<std::string, std::vector<occurrence>>& out,
          int depth) {
    ASSERT_LT(depth, 64) << "component recursion";
    for (pugi::xml_node const child : node.children()) {
        std::string_view const kind{child.name()};
        std::string const name = child.attribute("name").as_string("");
        if (kind == "field") {
            if (names.contains(name)) {
                out[name].push_back(occurrence{.component = component});
            }
        } else if (kind == "group") {
            walk(child, component, components, names, out, depth + 1);
        } else if (kind == "component") {
            auto const it = components.find(name);
            ASSERT_NE(it, components.end()) << "component " << name << " is defined";
            walk(it->second, name, components, names, out, depth + 1);
        }
    }
}

TEST(W2DedupFirstSeen, ShippedFix50_LegFieldsKeepTheFirstComponent) {
    std::string const path = std::string{FIXPP_DICT_DATA_DIR} + "/FIX50.xml";
    pugi::xml_document doc;
    ASSERT_TRUE(doc.load_file(path.c_str())) << path;
    pugi::xml_node const fix = doc.child("fix");
    std::map<std::string, pugi::xml_node> components;
    for (pugi::xml_node const c : fix.child("components").children("component")) {
        components.emplace(c.attribute("name").as_string(""), c);
    }
    std::set<std::string> const names = {"LegOptionRatio", "LegPrice"};

    std::pmr::monotonic_buffer_resource arena;
    Dictionary const d = fixpp::dict::XmlLoader{}.load(path, &arena);

    std::size_t checked = 0;
    for (pugi::xml_node const m : fix.child("messages").children("message")) {
        std::string const msg_type = m.attribute("msgtype").as_string("");
        std::map<std::string, std::vector<occurrence>> occ_by_name;
        walk(fix.child("header"), "", components, names, occ_by_name, 0);
        walk(m, "", components, names, occ_by_name, 0);
        walk(fix.child("trailer"), "", components, names, occ_by_name, 0);
        for (auto const& [name, occs] : occ_by_name) {
            std::set<std::string> distinct;
            for (auto const& o : occs) {
                distinct.insert(o.component);
            }
            if (distinct.size() < 2U) {
                continue;  // no occurrence a wrong survivor could be told apart from
            }
            auto const tag = d.field_by_name(name);
            ASSERT_TRUE(tag.has_value()) << name;
            std::string const& first = occs.front().component;
            std::uint32_t want = 0;
            if (!first.empty()) {
                auto const c = d.component(first);
                ASSERT_TRUE(c.has_value()) << first;
                want = c->component_id + 1U;
            }
            ++checked;
            EXPECT_EQ(d.field_ref(msg_type, *tag).component_index, want)
                << "message " << msg_type << ", " << name << ": the first occurrence is in "
                << (first.empty() ? std::string{"no component"} : first);
        }
    }
    EXPECT_GT(checked, 0U) << "setup: FIX50.xml has a message whose leg field occurs in two "
                              "components";
}

}  // namespace
