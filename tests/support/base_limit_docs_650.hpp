#pragma once
// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/support/base_limit_docs_650.hpp — TEST-ONLY QuickFIX XML dictionaries at and past the
// limits of a base dictionary (.specify/650-676-677-loader-guards.md §5), for the cells that
// reach the loaders through the C ABI and TOML. The loaders' own cells build theirs in
// tests/dictionary/test_650_base_loader_guards.cpp.

#include <cstdint>
#include <string>
#include <string_view>

#include "dict_width_fixtures_102.hpp"

namespace fixpp::test650 {

namespace w = fixpp::test102::width;

// A dictionary of `messages`, `components` and `fields`, each the inner text of its container.
inline std::string xml_doc(std::string_view messages, std::string_view components,
                           std::string_view fields) {
    return std::string{w::kXmlOpen} + "<messages>" + std::string{messages} +
           "</messages>\n<components>" + std::string{components} + "</components>\n<fields>" +
           std::string{fields} + "</fields>\n</fix>\n";
}

inline std::string x_msg(std::string_view body) {
    return "<message name='MD' msgtype='D' msgcat='app'>" + std::string{body} + "</message>\n";
}

// Expands to `kBaseExpansionBudget + extra` steps: component Big holds 2047 field references, and
// the message refers to it 2047 times and holds 1 + extra fields, so the total is
// 2047 * (1 + 2047) + 1 + extra + 2047 (Big on its own).
inline std::string budget_xml(std::uint32_t extra) {
    std::string big;
    std::string body;
    for (std::uint32_t i = 0; i < 2047; ++i) {
        big += w::x_fref("F1");
        body += w::x_cref("Big");
    }
    for (std::uint32_t i = 0; i < 1 + extra; ++i) {
        body += w::x_fref("F1");
    }
    return xml_doc(x_msg(body), w::x_comp("Big", big), w::x_field_def(1, "F1", "STRING"));
}

// A message of `groups` groups, each inside the one before and with its own count tag, so the
// expansion is groups + 1 levels deep.
inline std::string nest_xml(std::uint32_t groups) {
    std::string body = w::x_fref("F1");
    std::string fields = w::x_field_def(1, "F1", "STRING");
    for (std::uint32_t i = groups; i-- > 0;) {
        std::string const name = "NoNest" + std::to_string(i);
        body = w::x_group(name, body);
        fields += w::x_field_def(6000 + i, name, "NUMINGROUP");
    }
    return xml_doc(x_msg(body), "", fields);
}

// A component that refers to itself, reached from a message.
inline std::string cycle_xml() {
    return xml_doc(x_msg(w::x_cref("Loop")), w::x_comp("Loop", w::x_fref("F1") + w::x_cref("Loop")),
                   w::x_field_def(1, "F1", "STRING"));
}

}  // namespace fixpp::test650
