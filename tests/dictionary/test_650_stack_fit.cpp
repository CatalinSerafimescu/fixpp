// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/dictionary/test_650_stack_fit.cpp — fixpp#650, the stack a load needs at the depth cap
// (.specify/650-676-677-loader-guards.md §5, "Stack fit at 256").
//
// `kMaxExpansionDepth` bounds the two recursions of a load: `expand_field_list`, and the walk of
// the header and trailer. Every document here is exactly at the cap, and each load must complete
// on a 1 MiB stack, the default of a Windows thread. The message shape reaches the first
// recursion; the header shape, with no message, reaches the second. Each shape is built from
// components, from groups, and from the two in turn, since a level's frames differ by kind.
//
// An overflow ends the process, so this file is an executable of its own. Each row prints the
// stack it used, flushed, so that the last line before a crash is the last row that fitted. To see
// the row fail, run it with `kStackBytes` at 64 KiB: it must crash.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <fixpp/dict/orchestra_loader.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <iostream>
#include <memory_resource>
#include <pugixml.hpp>
#include <string>
#include <string_view>
#include <thread>

#include "overlay_merge.hpp"
#include "support/bounded_stack_thread.hpp"
#include "support/dict_width_fixtures_102.hpp"

// Instrumented frames are not the shipped ones. ASan still runs the loads, on the default stack.
#if defined(__SANITIZE_ADDRESS__)
#define FIXPP_650_ASAN 1
#elif defined(__SANITIZE_THREAD__) || defined(FIXPP_650_INSTRUMENTED_BUILD)
#define FIXPP_650_SKIP 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define FIXPP_650_ASAN 1
#elif __has_feature(thread_sanitizer) || __has_feature(undefined_behavior_sanitizer)
#define FIXPP_650_SKIP 1
#endif
#endif

namespace {

using namespace fixpp::test102::width;  // NOLINT(google-build-using-namespace)

#if defined(FIXPP_650_ASAN)
constexpr bool kDefaultStack = true;
#else
constexpr bool kDefaultStack = false;
#endif
#if defined(FIXPP_650_SKIP)
constexpr bool kSkip = true;
#else
constexpr bool kSkip = false;
#endif

constexpr std::size_t kStackBytes = std::size_t{1024} * 1024;

// The levels below the root, which is the message or the header itself.
constexpr std::uint32_t kLevels = fixpp::dict::detail::overlay::kMaxExpansionDepth - 1;

enum class links : std::uint8_t { components, groups, in_turn };
enum class shape : std::uint8_t { message, header };

char const* name_of(links k) {
    switch (k) {
        case links::components:
            return "components";
        case links::groups:
            return "groups";
        case links::in_turn:
            return "in turn";
    }
    return "?";
}

bool is_group(links k, std::uint32_t level) {
    return k == links::groups || (k == links::in_turn && level % 2 == 1);
}

constexpr std::uint32_t kCountTag = 6000;
constexpr std::uint32_t kDefinitionId = 3000;

// A chain of `kLevels` definitions, each holding the next and the last a field. Every group has
// a count tag of its own.
std::string xml_document(shape s, links k) {
    std::string fields = x_field_def(1, "F1", "STRING");
    std::string components;
    std::string next = x_fref("F1");
    for (std::uint32_t i = kLevels; i-- > 0;) {
        std::string const n = std::to_string(i);
        if (is_group(k, i)) {
            fields += x_field_def(kCountTag + i, "NoLink" + n, "NUMINGROUP");
            next = x_group("NoLink" + n, next);
        } else {
            components += x_comp("Link" + n, next);
            next = x_cref("Link" + n);
        }
    }
    std::string const header = s == shape::header ? "<header>" + next + "</header>" : "";
    std::string const message =
        s == shape::message ? "<message name='M' msgtype='D' msgcat='app'>" + next + "</message>"
                            : "";
    return std::string{kXmlOpen} + header + "<messages>" + message + "</messages><components>" +
           components + "</components><fields>" + fields + "</fields></fix>\n";
}

// In Orchestra the header is component 1024.
std::string orch_document(shape s, links k) {
    std::string fields = o_field_def(1, "F1", "String");
    std::string components;
    std::string groups;
    std::string next = o_fref(1);
    for (std::uint32_t i = kLevels; i-- > 0;) {
        std::string const name = "Link" + std::to_string(i);
        if (is_group(k, i)) {
            fields += o_field_def(kCountTag + i, "No" + name, "NumInGroup");
            groups += o_group(kDefinitionId + i, name, kCountTag + i, next);
            next = o_gref(kDefinitionId + i);
        } else {
            components += o_comp(kDefinitionId + i, name, next);
            next = o_cref(kDefinitionId + i);
        }
    }
    if (s == shape::header) {
        components += o_comp(1024, "StandardHeader", next);
    }
    return std::string{kOrchOpen} + "<fixr:fields>" + fields + "</fixr:fields><fixr:components>" +
           components + "</fixr:components><fixr:groups>" + groups +
           "</fixr:groups><fixr:messages>" +
           (s == shape::message ? o_msg(1, "NewOrderSingle", "D", next) : std::string{}) +
           "</fixr:messages>" + std::string{kOrchClose};
}

void load_xml(std::string const& text) {
    (void)fixpp::dict::XmlLoader{}.load_from_string(text, std::pmr::new_delete_resource());
}

void load_orch(std::string const& text) {
    (void)fixpp::dict::OrchestraLoader{}.load_from_string(text, std::pmr::new_delete_resource());
}

void expect_loads_at_the_cap(shape s) {
    if (kSkip) {
        GTEST_SKIP() << "instrumented frames are not the shipped ones";
    }
    struct format {
        char const* name;
        std::string (*document)(shape, links);
        void (*load)(std::string const&);
        fixpp::dict::detail::overlay::graph_figures (*figures)(pugi::xml_document const&);
    };
    constexpr format kFormats[] = {
        {.name = "XML",
         .document = xml_document,
         .load = load_xml,
         .figures = fixpp::dict::detail::overlay::check_xml_base_graph},
        {.name = "Orchestra",
         .document = orch_document,
         .load = load_orch,
         .figures = fixpp::dict::detail::overlay::check_orchestra_base_graph},
    };
    for (format const& f : kFormats) {
        for (links const k : {links::components, links::groups, links::in_turn}) {
            std::string const row = std::string{f.name} + ", " + name_of(k);
            std::string const text = f.document(s, k);
            pugi::xml_document doc;
            ASSERT_TRUE(doc.load_buffer(text.data(), text.size())) << row;
            EXPECT_EQ(f.figures(doc).depth, kLevels + 1) << row;
            if (kDefaultStack) {
                std::thread{[&] { EXPECT_NO_THROW(f.load(text)) << row; }}.join();
                continue;
            }
            std::size_t used = 0;
            EXPECT_NO_THROW(
                used = fixpp::test_support::run_with_stack(kStackBytes, [&] { f.load(text); }))
                << row;
            EXPECT_GT(used, 0U) << row << ": the instrument read nothing";
            std::cout << "[650 stack] " << (s == shape::message ? "message" : "header") << ", "
                      << row << ": " << used << " of " << kStackBytes << " bytes" << std::endl;
        }
    }
}

TEST(StackFit650, AMessageAtTheDepthCap) { expect_loads_at_the_cap(shape::message); }

TEST(StackFit650, AHeaderAtTheDepthCapWithNoMessage) { expect_loads_at_the_cap(shape::header); }

}  // namespace
