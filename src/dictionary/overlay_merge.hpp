// SPDX-License-Identifier: AGPL-3.0-or-later
// src/dictionary/overlay_merge.hpp
//
// 098-dialect-overlay, internal to `src/dictionary/` (and the dictionary tests,
// whose include path already has this directory). Both formats' overlay merge:
// research R-5's guard stage (steps 1 to 7), R-3's splice (step 8) and the
// Length+Data relation check (step 8a), for a QuickFIX-XML base
// (`xml_overlay_merge`) and for an Orchestra base (`orchestra_overlay_merge`).
// Each loader's TU owns its build (step 9) and the build's counters; `xml_loader.cpp`
// owns R-5's read seam channel, declared at the end of this file. Also the check of a
// plain `load`'s own document (`check_xml_base_graph`, `check_orchestra_base_graph`;
// .specify/650-676-677-loader-guards.md §2), which shares the walk.
//
// Order of the guard stage (research R-5): byte cap, parse, DOCTYPE, element depth, root,
// entry and reference caps, the merged-graph walk (cycles; the base's own budget, then the
// overlay's; the base's own expansion depth, then the merged one), conflicts;
// 102-dict-width-multichar-type D2 removed the walk's side-table fit.
// Every step is iterative. No step before the walk follows a reference, and the
// walk runs before the conflict checks, the splice and the build (FR-010).

#pragma once

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/loader_policy.hpp>
#include <functional>
#include <map>
#include <memory>
#include <memory_resource>
#include <optional>
#include <pugixml.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace fixpp::dict::detail::overlay {

// ── Caps (research R-5 step 1, 4 and 5). Fixed; no configuration knob. Each
// admits its value and refuses its value + 1.
inline constexpr std::size_t kMaxOverlayBytes = std::size_t{4} * 1024U * 1024U;  // 2c §4.4.2
inline constexpr std::size_t kMaxDepth = 32;            // 2c §4.4.2; the root is level 1
inline constexpr std::size_t kMaxNewFields = 1024;      // 2c §4.4.2
inline constexpr std::size_t kMaxNewComponents = 64;    // 2c §4.4.2
inline constexpr std::size_t kMaxNewMessages = 64;      // 2c §4.4.2
inline constexpr std::size_t kMaxNewEnumValues = 4096;  // research R-5, a chosen value
inline constexpr std::size_t kMaxReferences = 8192;     // research R-5, a chosen value
// Orchestra only. Groups: research R-5, the components cap (a group is a shared
// definition by id, as a component is). Code sets: research R-5, a chosen value.
inline constexpr std::size_t kMaxNewGroups = 64;
inline constexpr std::size_t kMaxNewCodeSets = 256;

// The expansion budget (research R-5, "The expansion budget"): run step 6's count
// over every vendored base with an empty overlay, take the largest total, and set
// the budget to the next power of two at or above twice it. W-3's budget recipe
// row recomputes that recipe through the read seam and asserts this constant
// equals its result.
inline constexpr std::uint64_t kExpansionBudget = std::uint64_t{1} << 20U;

// ── The base graph's own limits (.specify/650-676-677-loader-guards.md, which
// amends 098's "the base path is not hardened"). Fixed; no configuration knob. Each
// admits its value and refuses its value + 1. Both are recomputed from the vendored
// bases by the recipe row in tests/dictionary/test_650_base_loader_guards.cpp:
//   budget: bit_ceil(2 * (largest total + kExpansionBudget));
//   depth:  bit_ceil(deepest expansion + 1 + 2 * (kMaxNewComponents - 1) + (kMaxDepth - 4)).
inline constexpr std::uint64_t kBaseExpansionBudget = std::uint64_t{1} << 22U;
inline constexpr std::uint32_t kMaxExpansionDepth = 256;

// Step 2: the overlay's parse flags. The base is parsed with `load`'s flags, which keep no
// DOCTYPE node, so only an overlay's DOCTYPE is refused.
inline constexpr unsigned kOverlayParseFlags = pugi::parse_default | pugi::parse_doctype;

enum class source_format : std::uint8_t { quickfix_xml, orchestra };

// Step 2's status mapping, shared by both parses of one overlay call: a failed
// parse throws `xml_oom_error` for `status_out_of_memory` and the format's parse
// error (`xml_parse_error`, or `orchestra_parse_error`) for any other failure.
// Returns normally when the parse succeeded.
void throw_on_parse_failure(pugi::xml_parse_result const& result, source_format format);

// Step 1, the string form: refuses a size above the byte cap.
void check_overlay_size(std::size_t size);

// Step 1, the path form: reads at most cap + 1 bytes and refuses when the last of
// them exists. Never asks the file system for a size. A path that cannot be opened
// or read throws the format's parse error.
[[nodiscard]] std::string read_overlay_file(std::filesystem::path const& path,
                                            source_format format);

// Steps 3 and 4 (format-independent).
void check_no_doctype(pugi::xml_document const& overlay);
void check_depth(pugi::xml_document const& overlay);

// What step 6's walk measures of a document's expansion. `total` is the build's step
// count. `sections` is the steps of the QuickFIX-XML header plus trailer, each expanded
// once, whether or not a message reaches them; it is 0 for Orchestra, where both are
// components and so inside `total`. `depth` is the deepest chain of definitions, each
// root counted as level 1, the header and trailer included.
struct graph_figures {
    std::uint64_t total = 0;
    std::uint64_t sections = 0;
    std::uint32_t depth = 0;
};

// The base check of each format: walks the document's own graph, with no overlay, and
// returns its figures. Throws the format's parse error (`xml_parse_error`,
// `orchestra_parse_error`) for a component reference cycle, then for more than
// `kBaseExpansionBudget` steps in `total` or in `sections`, then for a depth over
// `kMaxExpansionDepth`. Iterative; expands nothing.
[[nodiscard]] graph_figures check_xml_base_graph(pugi::xml_document const& base);
[[nodiscard]] graph_figures check_orchestra_base_graph(pugi::xml_document const& base);

// The limits a build's own counters hold; every load is armed. `load` uses the defaults.
// An overlay load passes the guard stage's arm value as `steps` and sets `overlay`, which
// makes a refusal `overlay_limit_error` instead of the format's parse error.
struct build_limits {
    std::uint64_t steps = kBaseExpansionBudget;
    std::uint32_t depth = kMaxExpansionDepth;
    bool overlay = false;
};

// The counts a build holds to its `build_limits`: the child nodes `expand_field_list` has
// met, the levels it is at, and the levels the QuickFIX-XML section walk is at.
enum class build_count : std::uint8_t { steps, depth, section_depth };

// Refuses a build that passed a limit, with the type `limits.overlay` and `format` select. A
// function of its own to keep the text's temporaries out of the recursions' stack frames.
[[noreturn]] void refuse_build(build_count count, build_limits const& limits, source_format format);

// Refuses, with the format's parse error, a name pool of `bytes` bytes when that passes what
// the handle's 32-bit offsets can address. Both loaders call it before they reserve the pool.
void check_pool_width(std::size_t bytes, source_format format);

// Which of the guard stage's limit checks, or the build's counter, refused a load.
enum class refusal_origin : std::uint8_t { none, budget, depth, counter };

// The guard stage's step totals. `arm_limit` is the value the build's step counter
// is armed with: the smaller of the merged total and the base's total plus the
// budget (research R-5, the step counter).
struct guard_outcome {
    std::uint64_t base_total = 0;
    std::uint64_t merged_total = 0;
    std::uint64_t arm_limit = 0;
};

// Written by the overlay load as it goes, so the read seam can report where a
// refusal came from. A local of each call.
struct overlay_trace {
    refusal_origin origin = refusal_origin::none;
    std::optional<guard_outcome> guards;
    std::uint64_t counter = 0;  // the build's step counter, once the build ran
};

// The Length+Data pair relation of a document (research R-3). QuickFIX XML:
// `forward` is `LoaderState::detect_length_pairs`'s Length → Data map with its
// first-writer rule, and `reverse` its inverse with every Length kept. Orchestra:
// `forward` maps each Length a Data field's `lengthId` names to that Data (the
// first met, where two name it), `reverse` maps each such Data to its Length, and
// `collisions` holds every Length that two or more Data fields name, with all of
// them. `declared_tags` is every field number the document declares, sorted.
struct length_pair_relation {
    std::map<std::uint16_t, std::uint16_t> forward;
    std::map<std::uint16_t, std::vector<std::uint16_t>> reverse;
    std::map<std::uint16_t, std::vector<std::uint16_t>> collisions;
    std::vector<std::uint16_t> declared_tags;
};

// Defined in xml_loader.cpp: runs the loader's own version and `<fields>` parse
// on `doc` and then the pair detection `LoaderState` itself uses, so this and the
// loader's pairing cannot drift. Throws whatever those loader steps throw.
[[nodiscard]] length_pair_relation xml_length_pair_relation(pugi::xml_document const& doc);

// How orchestra_loader.cpp's pair resolution treats a Length that two Data fields
// name: `refuse` throws the loader's own `orchestra_parse_error`, as `load` does;
// `record` records it in `collisions`. Every other refusal is the loader's, in
// either mode.
enum class collision_mode : std::uint8_t { refuse, record };

// Step 8a: refuses with `overlay_conflict_error` when a pair touching a field
// number the base declares is gained, lost or given a second partner.
void check_pair_relation(length_pair_relation const& base, length_pair_relation const& spliced);

// The QuickFIX-XML merge of one overlay into one base document: the classifier
// that steps 5, 6, 7 and 8 share, the guard routine and the splice.
class xml_overlay_merge {
public:
    // Both documents must outlive this object. `base` is changed only by `splice`.
    xml_overlay_merge(pugi::xml_document& base, pugi::xml_document const& overlay);
    ~xml_overlay_merge();
    xml_overlay_merge(xml_overlay_merge const&) = delete;
    xml_overlay_merge& operator=(xml_overlay_merge const&) = delete;
    xml_overlay_merge(xml_overlay_merge&&) = delete;
    xml_overlay_merge& operator=(xml_overlay_merge&&) = delete;

    // The guard routine each overlay entry point calls before the splice: research
    // R-5's steps from the DOCTYPE check through the conflict checks, in R-5's order.
    // Writes the step totals into `trace`, and the origin before a refusal of the overlay's
    // budget or depth. A base at fault is refused with `load`'s error and no origin.
    // Returns the step counter's arm value.
    [[nodiscard]] std::uint64_t guard(overlay_trace& trace);

    // Step 8 (research R-3). Call only after `guard` returned.
    void splice();

private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

// The Orchestra merge of one overlay into one base document, with the same shape
// and the same order of steps as `xml_overlay_merge`, by research R-3's Orchestra
// table.
class orchestra_overlay_merge {
public:
    // Both documents must outlive this object. `base` is changed only by `splice`.
    orchestra_overlay_merge(pugi::xml_document& base, pugi::xml_document const& overlay);
    ~orchestra_overlay_merge();
    orchestra_overlay_merge(orchestra_overlay_merge const&) = delete;
    orchestra_overlay_merge& operator=(orchestra_overlay_merge const&) = delete;
    orchestra_overlay_merge(orchestra_overlay_merge&&) = delete;
    orchestra_overlay_merge& operator=(orchestra_overlay_merge&&) = delete;

    // As `xml_overlay_merge::guard`; a cycle throws `orchestra_parse_error`.
    [[nodiscard]] std::uint64_t guard(overlay_trace& trace);

    // Step 8 (research R-3). Call only after `guard` returned.
    void splice();

private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

// ── R-5's read seam (tests only). Calls a loader's `load_with_overlay[_from_string]`
// itself and also returns the counter's final value, step 6's predicted total and
// the origin of a refusal, which those members report through a thread-local
// channel only the seam sets. A refusal is returned in `error`, never thrown.
struct xml_overlay_probe {
    std::optional<Dictionary> dictionary;
    std::exception_ptr error;
    refusal_origin origin = refusal_origin::none;
    std::optional<guard_outcome> guards;  // set once step 6 has run
    std::uint64_t counter = 0;
};

[[nodiscard]] xml_overlay_probe probe_xml_overlay_from_string(
    std::string_view base_xml, std::string_view overlay_xml, std::pmr::memory_resource* mr,
    unresolved_group_policy policy = unresolved_group_policy::fail_closed);

[[nodiscard]] xml_overlay_probe probe_xml_overlay(
    std::filesystem::path const& base, std::filesystem::path const& overlay,
    std::pmr::memory_resource* mr,
    unresolved_group_policy policy = unresolved_group_policy::fail_closed);

// Defined in orchestra_loader.cpp: the same seam over `OrchestraLoader`.
[[nodiscard]] xml_overlay_probe probe_orchestra_overlay_from_string(
    std::string_view base_xml, std::string_view overlay_xml, std::pmr::memory_resource* mr,
    unresolved_group_policy policy = unresolved_group_policy::fail_closed);

[[nodiscard]] xml_overlay_probe probe_orchestra_overlay(
    std::filesystem::path const& base, std::filesystem::path const& overlay,
    std::pmr::memory_resource* mr,
    unresolved_group_policy policy = unresolved_group_policy::fail_closed);

// The seam's channel (defined in xml_loader.cpp). An overlay entry point writes
// its trace to the probe's trace while `probe_with` runs it on this thread, and to
// `local` otherwise. `probe_with` runs `load` inside the probe's scope and
// collects the result, the refusal and the trace.
[[nodiscard]] overlay_trace& trace_for_call(overlay_trace& local) noexcept;
[[nodiscard]] xml_overlay_probe probe_with(std::function<Dictionary()> const& load);

}  // namespace fixpp::dict::detail::overlay
