// SPDX-License-Identifier: AGPL-3.0-or-later
// include/fixpp/dict/orchestra_loader.hpp
//
// `fixpp::dict::OrchestraLoader` — native reader for the official FIX
// Orchestra machine-readable standard (`fixr:repository` schema, FIX Latest
// EP303). Sibling to `XmlLoader` (QuickFIX-XML); source-compatible surface
// per `specs/074-orchestra-native-reader/contracts/orchestra_loader.md` so
// callers/tests consume it identically. Stateless.
//
// Per contracts/orchestra_loader.md / research.md D-1 / D-15: pugixml is
// consumed only from `src/dictionary/orchestra_loader.cpp` and is NOT
// transitively visible from this public header.

#pragma once

#include <filesystem>
#include <fixpp/dict/dictionary.hpp>
// NOLINTNEXTLINE(misc-include-cleaner)
#include <fixpp/dict/error.hpp>
#include <fixpp/dict/loader_policy.hpp>  // re-exported: load*() throws dict::orchestra_parse_error etc.
#include <memory_resource>
#include <string_view>

namespace fixpp::dict {

// Native reader for the official FIX Orchestra machine-readable standard
// (fixr:repository schema). Sibling to XmlLoader (QuickFIX-XML). Stateless.
class OrchestraLoader {
public:
    OrchestraLoader() noexcept = default;

    // Parse an OrchestraFIXLatest.xml file into an internal Dictionary.
    // Precondition: mr != nullptr (asserted).
    // Throws: orchestra_parse_error (malformed/unknown-datatype/wrong-root/
    //         dangling-ref; a count tag defined differently at one key, W2
    //         D-665-2), unknown_version_error (root version= not FIX
    //         Latest), group_delimiter_collision_error (in a message, the
    //         header or the trailer, a nested group holds an enclosing group's
    //         delimiter as any direct member, W2 D-686-1, B-763-1),
    //         orchestra_parse_error before anything is expanded for a
    //         reference cycle that a message or a component reaches, an
    //         expansion over the base expansion budget or deeper than the
    //         depth cap, and names, code texts or a code count that pass 32
    //         bits (B-650-1; no separate cap on the file's size, element depth
    //         or entries), xml_oom_error (PMR bad_alloc, via
    //         trap_throw_or_throw), and -- 083 T038/FR-006c -- a further
    //         orchestra_parse_error when a group's delimiter cannot be
    //         resolved from its own declaration under the fail-closed
    //         default (FR-006). The type is the DERIVED one, deliberately:
    //         tests/fuzz/fuzz_orchestra_loader.cpp catches
    //         orchestra_parse_error, so a base xml_parse_error thrown here
    //         would escape to its terminal rethrow and crash the fuzzer on
    //         every input carrying an unresolvable group.
    //
    // 083 FR-006a / C-6.4 / C-6.6: `policy` is the SAME option with the SAME
    // semantics as XmlLoader's, defaulted to fail-closed, so existing callers
    // compile unchanged.
    [[nodiscard]] Dictionary load(
        std::filesystem::path const& path, std::pmr::memory_resource* mr,
        unresolved_group_policy policy = unresolved_group_policy::fail_closed);

    [[nodiscard]] Dictionary load_from_string(
        std::string_view xml, std::pmr::memory_resource* mr,
        unresolved_group_policy policy = unresolved_group_policy::fail_closed);

    // 098-dialect-overlay (contracts/surface.md, research R-1..R-6): the same two
    // members as `XmlLoader::load_with_overlay` / `load_with_overlay_from_string`,
    // for an Orchestra base and a `fixr:repository` overlay. Base and overlay
    // schema errors, a cycle included, throw orchestra_parse_error (a subclass of
    // xml_parse_error), as `load` does. A Length a new Data's lengthId would give a
    // second partner is overlay_conflict_error, not the loader's "already paired"
    // orchestra_parse_error (research R-3). A path that cannot be opened or read
    // throws orchestra_parse_error, as `load` does. Neither overlay error derives
    // from orchestra_parse_error, so `catch (orchestra_parse_error const&)` misses
    // an overlay conflict or limit; catch xml_parse_error to catch all three
    // (B-098-1). Also throws unknown_version_error (base), overlay_limit_error and
    // xml_oom_error as `XmlLoader::load_with_overlay` documents. Preconditions as
    // `load`: `mr != nullptr`. Thread safety as `load`.
    [[nodiscard]] Dictionary load_with_overlay(
        std::filesystem::path const& base, std::filesystem::path const& overlay,
        std::pmr::memory_resource* mr,
        unresolved_group_policy policy = unresolved_group_policy::fail_closed);
    [[nodiscard]] Dictionary load_with_overlay_from_string(
        std::string_view base_xml, std::string_view overlay_xml, std::pmr::memory_resource* mr,
        unresolved_group_policy policy = unresolved_group_policy::fail_closed);
};

}  // namespace fixpp::dict
