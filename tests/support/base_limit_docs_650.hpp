#pragma once
// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/support/base_limit_docs_650.hpp — TEST-ONLY dictionaries at and past the limits of a
// base dictionary (.specify/650-676-677-loader-guards.md §5), shared by the cells of the
// loaders, the overlay, the C ABI and TOML. QuickFIX XML, except `shared_codeset`.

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
// 2047 * (1 + 2047) + 1 + extra + 2047 (Big on its own). Every field has a name of its own.
inline std::string budget_xml(std::uint32_t extra) {
    std::string big;
    std::string body;
    std::string fields;
    for (std::uint32_t i = 0; i < 2047; ++i) {
        std::string const name = "B" + std::to_string(i);
        big += w::x_fref(name);
        fields += w::x_field_def(10000 + i, name, "STRING");
        body += w::x_cref("Big");
    }
    for (std::uint32_t i = 0; i < 1 + extra; ++i) {
        std::string const name = "M" + std::to_string(i);
        body += w::x_fref(name);
        fields += w::x_field_def(20000 + i, name, "STRING");
    }
    return xml_doc(x_msg(body), w::x_comp("Big", big), fields);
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

// `links` + 1 components, each but the first holding the one before twice. The first holds
// `first_body`, so an empty one makes a chain that emits nothing.
inline std::string doubling_xml(std::string const& name, int links, std::string_view first_body) {
    std::string out = w::x_comp(name + "0", first_body);
    for (int i = 1; i <= links; ++i) {
        std::string const prev = w::x_cref(name + std::to_string(i - 1));
        out += w::x_comp(name + std::to_string(i), prev + prev);
    }
    return out;
}

// Orchestra: every tag a field can have, each using one code set of `codes`. The fields have no
// name, so the code set's texts are all the text the document interns, once per field.
inline std::string shared_codeset(std::string const& codes) {
    std::string fields;
    for (std::uint32_t tag = 1; tag <= 65535; ++tag) {
        fields += "<fixr:field id='" + std::to_string(tag) + "' type='Shared'/>";
    }
    return std::string{w::kOrchOpen} + "<fixr:codeSets><fixr:codeSet name='Shared' type='String'>" +
           codes + "</fixr:codeSet></fixr:codeSets>\n<fixr:fields>" + fields +
           "</fixr:fields>\n<fixr:messages/>\n" + std::string{w::kOrchClose};
}

}  // namespace fixpp::test650
