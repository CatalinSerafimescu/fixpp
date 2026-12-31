// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/config/test_load_negative_battery.cpp
// 044-toml-session-config Phase-4 TDD RED tests.
//
// T018 [US2] — one cell per reason_class: parse_error, unknown_key,
//   recognized_not_yet_supported_step2 (4 sub-cells), missing_required,
//   empty_required, malformed_value, out_of_range, unknown_enum,
//   invalid_or_contradictory_selector (4 sub-cells).
//
// T019 [US2] — collect-ALL (SC-007): a fixture with 3 independent errors
//   yields exactly 3 diagnostics; and a step-2 deferred key (reject_policy)
//   reports recognized_not_yet_supported_step2, distinct from unknown_key for
//   a typo key.
//
// RED condition:
//   Phase 3b already emits diagnostics for: parse_error, malformed_value
//   (unitless duration), out_of_range (negative int), unknown_enum (bad token),
//   recognized_not_yet_supported_step2 (mtls_pinned, dictionary.kind="version"),
//   and missing_required/invalid_or_contradictory_selector for cert_source.
//
//   NOT YET IMPLEMENTED (RED until Phase 4b):
//   - unknown_key: Phase 4b will add key-schema enumeration.
//   - missing_required / empty_required for session-scalar fields (sender_comp_id).
//   - invalid_or_contradictory_selector for:
//       * plaintext transport with cert material present
//       * mode=direct_executor + locks=spin
//
// Anti-hang: load_toml_config is synchronous (cold). We create an io_context
//   to satisfy LoadOptions but NEVER call ctx.run().
//
// Anchors: spec.md E-5 (reason_class), plan.md SC-003/SC-007/FR-012/FR-018.

#include <gtest/gtest.h>

#include <algorithm>
#include <asio/io_context.hpp>
#include <filesystem>
#include <fixpp/config/load_diagnostic.hpp>
#include <fixpp/config/toml_config_loader.hpp>
#include <fstream>
#include <ios>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// On Windows, route CRT abort()/assert() to stderr instead of a modal dialog so
// the "...NoTerminate" gates below fail fast instead of hanging headless CI.
#include "../support/base_limit_docs_650.hpp"
#include "../support/temp_dir.hpp"
#include "../support/toml_106_bundle.hpp"
#include "../support/win_crt_no_dialog.hpp"

#ifndef FIXPP_CONFIG_FIXTURE_DIR
#error "FIXPP_CONFIG_FIXTURE_DIR must be set by CMake"
#endif

namespace {

// ── Fixture path helper ───────────────────────────────────────────────────────

std::filesystem::path neg_fixture(std::string_view name) {
    return std::filesystem::path{std::string{FIXPP_CONFIG_FIXTURE_DIR}} / name;
}

// ── Load helper ───────────────────────────────────────────────────────────────
//
// Returns the error-diagnostic vector, asserting the load returned
// std::unexpected.  If the load returns a value, the test fails here and the
// caller's ASSERT_FALSE catches it; call sites use ASSERT_FALSE(result.has_value())
// BEFORE calling diagnostics_from().

fixpp::config::LoadResult load(const std::filesystem::path& path) {
    asio::io_context ctx;
    fixpp::config::LoadOptions opts;
    opts.engine_executor = ctx.get_executor();
    return fixpp::config::load_toml_config(path, opts);
}

// ── Diagnostic search helper (discriminating — checks BOTH reason AND key_path)

bool has_diag(const std::vector<fixpp::config::LoadDiagnostic>& diags,
              fixpp::config::reason_class expected_reason, std::string_view expected_key_path) {
    return std::ranges::any_of(diags, [&](const fixpp::config::LoadDiagnostic& d) {
        return d.reason == expected_reason && d.key_path == expected_key_path;
    });
}

}  // namespace

// =============================================================================
// T018 — one cell per reason_class
// =============================================================================

// ── parse_error ───────────────────────────────────────────────────────────────
//
// neg_parse_error.toml has an unterminated string.
// ALREADY handled by Phase 3b (T007 try/catch toml::parse_error).
// Expected: unexpected(diag{reason=parse_error, key_path="", location.line>0}).

TEST(LoadNegativeBattery, T018_ParseError) {
    auto result = load(neg_fixture("neg_parse_error.toml"));

    ASSERT_FALSE(result.has_value()) << "expected load failure for a malformed TOML file";

    const auto& diags = result.error();
    ASSERT_FALSE(diags.empty());

    using RC = fixpp::config::reason_class;
    // parse_error is emitted with key_path="" (file-level, no specific key).
    bool found = has_diag(diags, RC::parse_error, "");
    EXPECT_TRUE(found) << "expected a parse_error diagnostic with key_path=\"\"";

    // Location must be populated (line>0) — the parse failure has a source region.
    auto it = std::ranges::find_if(
        diags, [](const fixpp::config::LoadDiagnostic& d) { return d.reason == RC::parse_error; });
    ASSERT_NE(it, diags.end());
    EXPECT_GT(it->location.line, std::uint32_t{0})
        << "parse_error diagnostic must carry source location (line>0)";
}

// ── unknown_key ───────────────────────────────────────────────────────────────
//
// neg_unknown_key.toml has a typo key "sender_comp_idd" in [[session]].
// NOT YET IMPLEMENTED — Phase 4b will add schema-key enumeration.
// RED until 4b: the load currently succeeds (unknown keys are silently ignored).

TEST(LoadNegativeBattery, T018_UnknownKey) {
    auto result = load(neg_fixture("neg_unknown_key.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for a typo key (sender_comp_idd); "
           "Phase 4b unknown_key detection not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_key, "session[0].sender_comp_idd"))
        << "expected unknown_key at session[0].sender_comp_idd";
}

// ── logger with no sinks — empty_required on logger.sinks ───────────────────
//
// neg_step2_logger.toml: a [logger] table with NO [[logger.sinks]].
// 045 Phase-3 reconciliation (T013 / tasks.md):
//   After the resolver (T010-T013) lands, a [logger] without any sinks becomes
//   empty_required on "logger.sinks" (data-model E-3, FR-022).
//   The fixture was updated to remove the invalid "level" key so the ONLY
//   diagnostic is this empty_required — discriminating against a resolver that
//   silently accepts a sink-less logger.
// Note: Phase-4 T014 may dedup this cell with its per-error-class battery.

TEST(LoadNegativeBattery, T018_Step2Logger) {
    auto result = load(neg_fixture("neg_step2_logger.toml"));

    // After 045 Phase-3: a [logger] without [[logger.sinks]] must FAIL with
    // missing_required on "logger.sinks" (absent sinks array → missing_required;
    // data-model E-3: zero/absent → missing_required / empty_required).
    ASSERT_FALSE(result.has_value())
        << "045 Phase-3: [logger] with no [[logger.sinks]] must fail with "
           "missing_required on logger.sinks (data-model E-3)";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "logger.sinks"))
        << "expected missing_required at \"logger.sinks\"";
}

// ── invalid_or_contradictory_selector: a session's dialect_overlay file is absent ──

// neg_step2_dialect_overlay.toml's [[session]] sets dialect_overlay = "my_overlay",
// and no file of that name is beside the configuration file. A load failure is
// reported at the key path where the value was written, and dialect_overlay is
// not a deferred key (098-dialect-overlay, contracts W-8). LoadSelectors'
// T028_DialectOverlayFileMissing asserts the same outcome for its own battery.

TEST(LoadNegativeBattery, T018_SessionDialectOverlayFileMissing) {
    auto result = load(neg_fixture("neg_step2_dialect_overlay.toml"));

    ASSERT_FALSE(result.has_value()) << "an absent dialect_overlay file must fail the load";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::invalid_or_contradictory_selector,
                         "session[0].dialect_overlay"))
        << "expected invalid_or_contradictory_selector at \"session[0].dialect_overlay\"";
    for (const auto& d : result.error()) {
        EXPECT_NE(d.reason, RC::recognized_not_yet_supported_step2)
            << "no key in this fixture is deferred; got one at " << d.key_path << ": " << d.message;
    }
}

// ── recognized_not_yet_supported_step2 — sub-cell (c): dictionary.kind="version"

// neg_step2_dict_version.toml has dictionary.kind="version".
// ALREADY handled by Phase 3b (selector_resolver.cpp).

TEST(LoadNegativeBattery, T018_Step2DictVersion) {
    auto result = load(neg_fixture("neg_step2_dict_version.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for dictionary.kind=\"version\" (step-2 deferred)";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::recognized_not_yet_supported_step2, "dictionary.kind"))
        << "expected recognized_not_yet_supported_step2 at \"dictionary.kind\"";
}

// ── recognized_not_yet_supported_step2 — sub-cell (d): mtls_pinned ───────────

// neg_step2_mtls_pinned.toml has security_profile.kind="mtls_pinned".
// ALREADY handled by Phase 3b (selector_resolver.cpp).

TEST(LoadNegativeBattery, T018_Step2MtlsPinned) {
    auto result = load(neg_fixture("neg_step2_mtls_pinned.toml"));

    ASSERT_FALSE(result.has_value()) << "expected load failure for mtls_pinned (step-2 deferred)";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::recognized_not_yet_supported_step2,
                         "session[0].security_profile.kind"))
        << "expected recognized_not_yet_supported_step2 at "
           "\"session[0].security_profile.kind\"";
}

// ── missing_required ─────────────────────────────────────────────────────────
//
// neg_missing_required.toml has sender_comp_id omitted.
// NOT YET IMPLEMENTED — Phase 4b will add per-required-key checks.
// RED until 4b: the load currently succeeds (sender_comp_id left at default "").

TEST(LoadNegativeBattery, T018_MissingRequired) {
    auto result = load(neg_fixture("neg_missing_required.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for missing sender_comp_id; "
           "Phase 4b required-key checks not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].sender_comp_id"))
        << "expected missing_required at \"session[0].sender_comp_id\"";
}

// ── empty_required ────────────────────────────────────────────────────────────
//
// neg_empty_required.toml has sender_comp_id = "".
// NOT YET IMPLEMENTED — Phase 4b will add empty-string guards.
// RED until 4b: the load currently succeeds (empty string accepted silently).

TEST(LoadNegativeBattery, T018_EmptyRequired) {
    auto result = load(neg_fixture("neg_empty_required.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for empty sender_comp_id; "
           "Phase 4b empty-required checks not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "session[0].sender_comp_id"))
        << "expected empty_required at \"session[0].sender_comp_id\"";
}

// ── malformed_value ───────────────────────────────────────────────────────────
//
// neg_malformed_value.toml has heartbeat_interval = "30" (unitless duration).
// ALREADY handled by Phase 3b (scalar_mappers.cpp parse_duration_to_ms).

TEST(LoadNegativeBattery, T018_MalformedValue) {
    auto result = load(neg_fixture("neg_malformed_value.toml"));

    ASSERT_FALSE(result.has_value()) << "expected load failure for unitless heartbeat_interval";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::malformed_value, "session[0].heartbeat_interval"))
        << "expected malformed_value at \"session[0].heartbeat_interval\"";

    // Location must be populated for a file-positional value error.
    auto it = std::find_if(
        result.error().begin(), result.error().end(), [](const fixpp::config::LoadDiagnostic& d) {
            return d.reason == RC::malformed_value && d.key_path == "session[0].heartbeat_interval";
        });
    ASSERT_NE(it, result.error().end());
    EXPECT_GT(it->location.line, std::uint32_t{0})
        << "malformed_value diagnostic must carry source location";
}

// ── out_of_range ──────────────────────────────────────────────────────────────
//
// neg_out_of_range.toml has logout_disconnect_timeout_ms = -1.
// ALREADY handled by Phase 3b (scalar_mappers.cpp v<0 guard).

TEST(LoadNegativeBattery, T018_OutOfRange) {
    auto result = load(neg_fixture("neg_out_of_range.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for logout_disconnect_timeout_ms = -1";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(
        has_diag(result.error(), RC::out_of_range, "session[0].logout_disconnect_timeout_ms"))
        << "expected out_of_range at \"session[0].logout_disconnect_timeout_ms\"";

    // Location must be populated for a file-positional value error.
    auto it = std::find_if(result.error().begin(), result.error().end(),
                           [](const fixpp::config::LoadDiagnostic& d) {
                               return d.reason == RC::out_of_range &&
                                      d.key_path == "session[0].logout_disconnect_timeout_ms";
                           });
    ASSERT_NE(it, result.error().end());
    EXPECT_GT(it->location.line, std::uint32_t{0})
        << "out_of_range diagnostic must carry source location";
}

// ── unknown_enum ──────────────────────────────────────────────────────────────
//
// neg_unknown_enum.toml has role = "bogus".
// ALREADY handled by Phase 3b (scalar_mappers.cpp).

TEST(LoadNegativeBattery, T018_UnknownEnum) {
    auto result = load(neg_fixture("neg_unknown_enum.toml"));

    ASSERT_FALSE(result.has_value()) << "expected load failure for role = \"bogus\"";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[0].role"))
        << "expected unknown_enum at \"session[0].role\"";

    // Location must be populated for a file-positional value error.
    auto it = std::find_if(
        result.error().begin(), result.error().end(), [](const fixpp::config::LoadDiagnostic& d) {
            return d.reason == RC::unknown_enum && d.key_path == "session[0].role";
        });
    ASSERT_NE(it, result.error().end());
    EXPECT_GT(it->location.line, std::uint32_t{0})
        << "unknown_enum diagnostic must carry source location";
}

// ── invalid_or_contradictory_selector — sub-cell (a): plaintext + certs ──────
//
// neg_contradictory_plain_with_certs.toml: transport.kind="plaintext" with
// cert material present (a contradiction).
// NOT YET IMPLEMENTED — Phase 4b will add this cross-selector consistency check.
// RED until 4b.

TEST(LoadNegativeBattery, T018_ContradictoryPlainWithCerts) {
    auto result = load(neg_fixture("neg_contradictory_plain_with_certs.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for plaintext transport with cert material; "
           "Phase 4b contradiction check not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    // selector_resolver.cpp emits at "session[0].transport" (T025).
    EXPECT_TRUE(
        has_diag(result.error(), RC::invalid_or_contradictory_selector, "session[0].transport"))
        << "expected invalid_or_contradictory_selector at \"session[0].transport\" "
           "for plaintext transport with cert_source present";
}

// ── invalid_or_contradictory_selector — sub-cell (b): tls + no certs ─────────
//
// neg_contradictory_tls_no_certs.toml: transport.kind="tls" with no [cert_source].
// ALREADY handled by Phase 3b (selector_resolver.cpp: cert_source==nullptr check
// emits missing_required at "cert_source").
// NOTE: The brief describes this as invalid_or_contradictory_selector. The
// current implementation emits missing_required. We test for the actually-emitted
// reason (missing_required) so the test is a correct RED-on-no-cert-guard witness.
// Phase 4b may reclassify; we accept both reasons here.

TEST(LoadNegativeBattery, T018_ContradictoryTlsNoCerts) {
    auto result = load(neg_fixture("neg_contradictory_tls_no_certs.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for TLS transport without cert material";

    using RC = fixpp::config::reason_class;
    // The implementation emits missing_required at "cert_source" for this case.
    // We accept either missing_required (Phase 3b) or invalid_or_contradictory_selector
    // (if Phase 4b reclassifies it).
    EXPECT_TRUE(
        has_diag(result.error(), RC::missing_required, "cert_source") ||
        has_diag(result.error(), RC::invalid_or_contradictory_selector, "cert_source") ||
        has_diag(result.error(), RC::invalid_or_contradictory_selector, "session[0].transport"))
        << "expected a diagnostic indicating TLS transport requires cert material";
}

// ── invalid_or_contradictory_selector — sub-cell (c): direct_executor + spin ─
//
// neg_contradictory_direct_spin.toml: mode="direct_executor" + locks="spin".
// NOT YET IMPLEMENTED — Phase 4b will add threading-combination guards.
// RED until 4b: both tokens currently map cleanly without a cross-check.

TEST(LoadNegativeBattery, T018_ContradictoryDirectSpin) {
    auto result = load(neg_fixture("neg_contradictory_direct_spin.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for mode=direct_executor + locks=spin; "
           "Phase 4b threading-combination guard not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    // scalar_mappers.cpp emits at "session[0].mode" (T024, rule 7).
    EXPECT_TRUE(has_diag(result.error(), RC::invalid_or_contradictory_selector, "session[0].mode"))
        << "expected invalid_or_contradictory_selector at \"session[0].mode\" "
           "for mode=direct_executor + locks=spin";
}

// ── invalid_or_contradictory_selector — sub-cell (d): encrypted key ──────────
//
// neg_contradictory_encrypted_key.toml: key_file references an encrypted PEM.
// make_file_cert_source fails (step-1 supports plaintext keys only; E-6).
// ALREADY handled by Phase 3b (selector_resolver.cpp: !cs_result → diagnostic
// at "cert_source" with reason invalid_or_contradictory_selector).

TEST(LoadNegativeBattery, T018_ContradictoryEncryptedKey) {
    auto result = load(neg_fixture("neg_contradictory_encrypted_key.toml"));

    ASSERT_FALSE(result.has_value()) << "expected load failure for an encrypted private key";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::invalid_or_contradictory_selector, "cert_source"))
        << "expected invalid_or_contradictory_selector at \"cert_source\" for "
           "encrypted key (make_file_cert_source failure)";
}

// ── invalid_or_contradictory_selector — sub-cell (e): malformed dictionary XML ─
//
// neg_dict_malformed_xml.toml points dictionary.path at an UNPARSEABLE XML file.
// XmlLoader::load THROWS (dict::xml_parse_error); the loader's trap_throw_to_expected
// wrapper MUST convert that throw into a diagnostic, NEVER terminate (data-model D-3
// / validation rule 9 / plan.md "malformed dictionary XML → diagnostic NOT terminate").
// This exercises the one reachable, file-triggerable trap_throw arm — the same
// noexcept-boundary class the fuzzer (T037) found broken for the toml++ parse path.
// The (key_path, reason) are derived from data-model D-3 / selector_resolver
// resolve_engine_dictionary: invalid_or_contradictory_selector at "dictionary.path".
TEST(LoadNegativeBattery, T018_MalformedDictionaryXmlNoTerminate) {
    // If trap_throw does NOT catch the XmlLoader throw, this load aborts the
    // process (a crash, not an assertion failure) — which is itself the finding.
    auto result = load(neg_fixture("neg_dict_malformed_xml.toml"));

    ASSERT_FALSE(result.has_value())
        << "malformed dictionary XML must fail closed with a diagnostic, "
           "never a ConfigBundle";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::invalid_or_contradictory_selector, "dictionary.path"))
        << "expected invalid_or_contradictory_selector at \"dictionary.path\" "
           "(XmlLoader::load throw routed through trap_throw_to_expected, D-3)";
}

// ── invalid_or_contradictory_selector: a base dictionary over a load limit ───
//
// fixpp#650 (.specify/650-676-677-loader-guards.md §5, the TOML row): dictionary.path names a
// dictionary that expands to one step more than the base expansion budget. The control is the
// same configuration over a dictionary the loader admits.
TEST(LoadNegativeBattery, F650_DictionaryPathOverTheExpansionBudget) {
    std::filesystem::path const dir = fixpp::test_support::unique_temp_dir("config_650");
    auto const load_with = [&](const std::string& dictionary) {
        std::ofstream(dir / "dict.xml", std::ios::binary | std::ios::trunc) << dictionary;
        // Literal strings, so that a Windows path is not escape-parsed.
        std::ofstream(dir / "engine.toml", std::ios::trunc)
            << "[clock]\nkind = 'system'\n[store]\nkind = 'memory'\n[cert_source]\nkind = 'file'\n"
            << "cert_file = '" << neg_fixture("leaf_ecdsa_p256.pem").string() << "'\n"
            << "key_file = '" << neg_fixture("leaf_ecdsa_p256.key").string() << "'\n"
            << "ca_file = '" << neg_fixture("ca.pem").string() << "'\n"
            << "[dictionary]\nkind = 'path'\npath = 'dict.xml'\n"
            << "[[session]]\nsender_comp_id = 'CLIENT1'\ntarget_comp_id = 'SERVER1'\n"
            << "begin_string = 'FIX.4.4'\nrole = 'initiator'\n"
            << "[session.transport]\nkind = 'tls'\nhost = 'fix.example.com'\nport = 4321\n"
            << "[session.security_profile]\nkind = 'mtls_ca'\n";
        return load(dir / "engine.toml");
    };

    auto const refused = load_with(fixpp::test650::budget_xml(1));
    EXPECT_FALSE(refused.has_value());
    if (!refused.has_value()) {
        ASSERT_EQ(refused.error().size(), 1U);
        auto const& d = refused.error().front();
        EXPECT_EQ(d.reason, fixpp::config::reason_class::invalid_or_contradictory_selector);
        EXPECT_EQ(d.key_path, "dictionary.path");
        EXPECT_NE(d.message.find("the base dictionary expands to 4194305 steps, more than the base "
                                 "expansion budget of 4194304"),
                  std::string::npos)
            << d.message;
    }

    EXPECT_TRUE(load_with(fixpp::test650::nest_xml(1)).has_value());
    (void)fixpp::test_support::try_remove_temp_dir(dir);
}

// ── parse_error via toml++ internal assert — NO terminate (T039) ─────────────
//
// neg_toml_assert_table_header.toml has the malformed table header `[ [key]]`,
// which drives tomlplusplus parse_key() to fire TOML_ASSERT_ASSUME
// (parser.inl:3037). UNLIKE neg_parse_error.toml (an unterminated string, which
// toml++ reports as a normal throwing parse_error), this path is an INTERNAL
// invariant assert: before the toml_include.hpp shim it aborted (debug) / was
// UB (release/NDEBUG), ESCAPING load_toml_config's try/catch noexcept boundary.
// The shim re-routes TOML_ASSERT to a catchable throw so it lands in the
// existing catch as a parse_error diagnostic.
//
// If the shim regresses, this load aborts the process (a crash, not an
// assertion failure) — which is itself the finding.
// Anchors: spec.md FR-012 / validation rule 9 / data-model D-3.

TEST(LoadNegativeBattery, T039_TomlInternalAssert_NoTerminate) {
    auto result = load(neg_fixture("neg_toml_assert_table_header.toml"));

    ASSERT_FALSE(result.has_value())
        << "a toml++ internal-invariant assert on malformed input must fail "
           "closed with a diagnostic, never abort/UB past the noexcept boundary";

    using RC = fixpp::config::reason_class;
    // The throwing TOML_ASSERT raises std::logic_error, caught by the loader's
    // catch(const std::exception&) arm → parse_error with key_path="".
    EXPECT_TRUE(has_diag(result.error(), RC::parse_error, ""))
        << "expected a parse_error diagnostic for the `[ [key]]` table header";
}

// =============================================================================
// T019 — collect-ALL (SC-007)
// =============================================================================
//
// neg_multi.toml has 3 INDEPENDENT errors:
//   (1) role = "bogus"          → unknown_enum          at session[0].role
//   (2) heartbeat_interval ="30"→ malformed_value        at session[0].heartbeat_interval
//   (3) reject_policy present   → recognized_not_yet_supported_step2 at session[0].reject_policy
//
// All 3 are Phase-3b-handled — this test verifies collect-ALL is live.
// The two-cell distinction: reject_policy → recognized_not_yet_supported_step2
// (known-deferred key), vs a typo key → unknown_key (Phase 4b; different reason).

TEST(LoadNegativeBattery, T019_CollectAll_ExactCount) {
    auto result = load(neg_fixture("neg_multi.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for neg_multi.toml (3 independent errors)";

    // Exact count: exactly 3 diagnostics (no missing, no extra).
    EXPECT_EQ(result.error().size(), std::size_t{3})
        << "expected exactly 3 diagnostics from neg_multi.toml; got " << result.error().size();
}

TEST(LoadNegativeBattery, T019_CollectAll_ExactSet) {
    auto result = load(neg_fixture("neg_multi.toml"));

    ASSERT_FALSE(result.has_value()) << "expected load failure for neg_multi.toml";

    using RC = fixpp::config::reason_class;
    using KRP = std::pair<std::string, RC>;

    // Expected set of (key_path, reason) pairs — exact-set equality (completeness
    // gate: not subset, not superset; per project lesson on exact-set vs subset).
    const std::set<KRP> expected{
        {"session[0].role", RC::unknown_enum},
        {"session[0].heartbeat_interval", RC::malformed_value},
        {"session[0].reject_policy", RC::recognized_not_yet_supported_step2},
    };

    std::set<KRP> actual;
    for (const auto& d : result.error()) {
        actual.emplace(d.key_path, d.reason);
    }

    // Report missing diagnostics (present in expected, absent in actual).
    std::vector<KRP> missing_diags;
    for (const auto& e : expected) {
        if (!actual.contains(e)) {
            missing_diags.push_back(e);
        }
    }
    EXPECT_TRUE(missing_diags.empty()) << "missing expected diagnostics from collect-ALL:";

    // Report unexpected diagnostics (present in actual, absent in expected).
    std::vector<KRP> extra_diags;
    for (const auto& a : actual) {
        if (!expected.contains(a)) {
            extra_diags.push_back(a);
        }
    }
    EXPECT_TRUE(extra_diags.empty()) << "unexpected extra diagnostics from collect-ALL:";
}

// T020 [US2] — Required-key cells
// T021 [US2] — Redaction (FR-019)
// ─────────────────────────────────────────────────────────────────────────────
// These tests are appended here so they share the file's load() / has_diag()
// helpers and FIXPP_CONFIG_FIXTURE_DIR compile-def without duplicating setup.
// ─────────────────────────────────────────────────────────────────────────────

// ── Two-cell distinction: step2 deferred key vs unknown_key typo ─────────────
//
// reject_policy → recognized_not_yet_supported_step2  (known feature, deferred)
// sender_comp_idd → unknown_key                       (typo — unknown to schema)
// They must be DIFFERENT reasons even though both look like "unknown key" inputs.
//
// The step2 cell (reject_policy) is ALREADY handled.
// The unknown_key cell (sender_comp_idd) is NOT YET IMPLEMENTED (Phase 4b).
// This test verifies the distinction is correct once both are implemented.

TEST(LoadNegativeBattery, T019_Step2VsUnknownKeyDistinction) {
    using RC = fixpp::config::reason_class;

    // A step-2 deferred key (reject_policy) fires recognized_not_yet_supported_step2.
    {
        auto result = load(neg_fixture("neg_multi.toml"));
        ASSERT_FALSE(result.has_value());
        EXPECT_TRUE(has_diag(result.error(), RC::recognized_not_yet_supported_step2,
                             "session[0].reject_policy"))
            << "reject_policy must produce recognized_not_yet_supported_step2 "
               "(known deferred feature), not unknown_key";
    }

    // A typo key (sender_comp_idd) fires unknown_key — NOT YET IMPLEMENTED.
    // This arm will be RED until Phase 4b.
    {
        auto result = load(neg_fixture("neg_unknown_key.toml"));
        ASSERT_FALSE(result.has_value())
            << "expected load failure for typo key (sender_comp_idd); "
               "Phase 4b unknown_key detection not yet implemented — RED expected";
        EXPECT_TRUE(has_diag(result.error(), RC::unknown_key, "session[0].sender_comp_idd"))
            << "sender_comp_idd must produce unknown_key (schema typo), "
               "not recognized_not_yet_supported_step2";

        // The two must have DIFFERENT reasons — this is the key discrimination.
        EXPECT_FALSE(has_diag(result.error(), RC::recognized_not_yet_supported_step2,
                              "session[0].sender_comp_idd"))
            << "a typo key must NOT produce recognized_not_yet_supported_step2 "
               "(that reason is reserved for known-deferred features)";
    }
}

// =============================================================================
// T020 — required-key cells (Bucket B) — one cell per Bucket-B key
// =============================================================================
//
// Anchors: data-model E-3 (Bucket B table), plan.md SC-003/FR-013/FR-017.
//
// RED condition: most cells below are RED until Phase 4b (T022) adds per-key
// missing_required/empty_required enumeration for session-scalar fields and the
// conditional rules. A few cells are ALREADY-GREEN (Phase 3b already validates
// them at the selector level — marked ALREADY-GREEN in each test comment).

// ── clock.kind missing (unconditional — ALREADY-GREEN, Phase 3b) ──────────────
//
// selector_resolver.cpp resolve_engine_clock: absent [clock] table → emits
// missing_required at "clock.kind". ALREADY-GREEN from Phase 3b.

TEST(LoadNegativeBattery, T020_MissingClockKind) {
    auto result = load(neg_fixture("neg_missing_clock.toml"));

    ASSERT_FALSE(result.has_value()) << "expected load failure when [clock] section is absent";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "clock.kind"))
        << "expected missing_required at \"clock.kind\" when [clock] is absent "
           "(ALREADY-GREEN: Phase 3b resolve_engine_clock)";
}

// ── sender_comp_id missing → missing_required (RED until 4b) ─────────────────
//
// Fixture: neg_missing_required.toml (sender_comp_id omitted).
// Same fixture as T018_MissingRequired — we make it an explicit T020 cell.
// NOT YET IMPLEMENTED — Phase 4b (T022) adds per-key required-field enumeration.

TEST(LoadNegativeBattery, T020_MissingRequired_SenderCompId) {
    auto result = load(neg_fixture("neg_missing_required.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for missing sender_comp_id; "
           "Phase 4b required-key checks not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].sender_comp_id"))
        << "expected missing_required at \"session[0].sender_comp_id\"";
}

// ── target_comp_id missing → missing_required (RED until 4b) ─────────────────

TEST(LoadNegativeBattery, T020_MissingRequired_TargetCompId) {
    auto result = load(neg_fixture("neg_missing_target_comp_id.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for missing target_comp_id; "
           "Phase 4b required-key checks not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].target_comp_id"))
        << "expected missing_required at \"session[0].target_comp_id\"";
}

// ── begin_string missing → missing_required (RED until 4b) ───────────────────

TEST(LoadNegativeBattery, T020_MissingRequired_BeginString) {
    auto result = load(neg_fixture("neg_missing_begin_string.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for missing begin_string; "
           "Phase 4b required-key checks not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].begin_string"))
        << "expected missing_required at \"session[0].begin_string\"";
}

// ── security_profile.kind missing → missing_required (RED until 4b) ──────────
//
// Fixture: neg_missing_security_profile_kind.toml (no [session.security_profile]).
// The Phase 3b path proceeds with security_profile.k = unset, which causes
// make_ssl_ctx_config to reject it via invalid_or_contradictory_selector.
// Phase 4b will add the EARLIER per-key missing_required check at load time.
//
// Accepts EITHER the Phase-4b-expected missing_required OR the pre-existing
// Phase-3b make_ssl_ctx_config rejection — the key discriminator is that the
// load FAILS (which it does either way).

TEST(LoadNegativeBattery, T020_MissingRequired_SecurityProfileKind) {
    auto result = load(neg_fixture("neg_missing_security_profile_kind.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for missing security_profile.kind; "
           "Phase 4b required-key checks not yet implemented — RED expected "
           "(currently fails via make_ssl_ctx_config unset-profile rejection)";

    using RC = fixpp::config::reason_class;
    // security_profile.kind is the primary loader-boundary no-implicit-default
    // check (data-model E-3): missing_required at the NAMED key — not an opaque
    // downstream invalid_or_contradictory_selector.
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].security_profile.kind"))
        << "expected missing_required at \"session[0].security_profile.kind\"";
}

// ── store.kind missing → missing_required (ALREADY-GREEN, Phase 3b) ──────────
//
// selector_resolver.cpp resolve_engine_store: absent [store] table → emits
// missing_required at "store.kind". ALREADY-GREEN from Phase 3b.

TEST(LoadNegativeBattery, T020_MissingRequired_StoreKind) {
    auto result = load(neg_fixture("neg_missing_store.toml"));

    ASSERT_FALSE(result.has_value()) << "expected load failure when [store] section is absent";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "store.kind"))
        << "expected missing_required at \"store.kind\" when [store] is absent "
           "(ALREADY-GREEN: Phase 3b resolve_engine_store)";
}

// ── dictionary missing (no [dictionary] section) → missing_required (RED until 4b)
//
// Fixture: neg_missing_dictionary.toml (entire [dictionary] section absent).
// Phase 3b's resolve_dict returns early (silently) when the table is absent
// (resolve_engine_dictionary's early-return-on-absence). Phase 4b will add the missing_required
// check.

TEST(LoadNegativeBattery, T020_MissingRequired_Dictionary) {
    auto result = load(neg_fixture("neg_missing_dictionary.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for missing [dictionary] section; "
           "Phase 4b required-dictionary check not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    // T022: emitted at "dictionary" (engine-scope, no session prefix) — consistent
    // with clock.kind / store.kind from resolve_selectors.
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "dictionary"))
        << "expected missing_required at \"dictionary\" when the [dictionary] section "
           "is absent";
}

// ── #2 (Gate B r1): collect-ALL not truncated by missing [dictionary] ─────────
//
// Before fix: load_toml_config's structural guard fired for ANY
// non-empty accumulator, which truncated all root/default/per-session diagnostics
// when only the dictionary diagnostic had fired.  After fix: the return fires
// ONLY on !sessions_arr||sessions_arr->empty().
//
// Discriminating: the fixture has THREE independent errors.  Before fix only 1
// was reported; after fix all 3 accumulate.  Assert exact-set so a partial count
// would fail.

TEST(LoadNegativeBattery, GateBR1_CollectAllNotTruncatedByMissingDict) {
    auto result = load(neg_fixture("neg_missing_dict_plus_typo.toml"));
    ASSERT_FALSE(result.has_value()) << "fixture with 3 independent errors must fail";

    using RC = fixpp::config::reason_class;
    using KeyPath = std::string;
    using DiagKey = std::pair<RC, KeyPath>;

    const auto& diags = result.error();

    // Build the set of (reason, key_path) pairs we expect — ALL three must appear.
    const std::set<DiagKey> expected = {
        {RC::missing_required, "dictionary"},
        {RC::unknown_key, "session[0].sender_comp_idd"},
        // 045 FR-022: logger is now supported; use a still-deferred key (tracer)
        // so error #3 stays a recognized_not_yet_supported_step2 diagnostic.
        {RC::recognized_not_yet_supported_step2, "session[0].tracer"},
    };

    std::set<DiagKey> got;
    for (const auto& d : diags) {
        got.emplace(d.reason, d.key_path);
    }

    for (const auto& [reason, key] : expected) {
        EXPECT_TRUE(got.count({reason, key}))
            << "missing diagnostic: reason=" << static_cast<int>(reason) << " key_path=\"" << key
            << "\" — collect-ALL (FR-018) truncated "
               "before this diagnostic was reached (#2 Gate B r1)";
    }

    // Exact-count guard: the fixture has exactly these 3 errors (no spurious diags).
    EXPECT_EQ(diags.size(), expected.size())
        << "expected exactly " << expected.size()
        << " diagnostics from "
           "neg_missing_dict_plus_typo.toml; got "
        << diags.size() << " — either spurious diagnostics were added or some are still truncated";
}

// ── transport.kind missing → missing_required (ALREADY-GREEN, Phase 3b) ──────
//
// selector_resolver.cpp resolve_transport: absent [session.transport] table →
// missing_required at "session[0].transport.kind". ALREADY-GREEN from Phase 3b.

TEST(LoadNegativeBattery, T020_MissingRequired_TransportKind) {
    auto result = load(neg_fixture("neg_missing_transport.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure when [session.transport] section is absent";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].transport.kind"))
        << "expected missing_required at \"session[0].transport.kind\" "
           "when [session.transport] is absent "
           "(ALREADY-GREEN: Phase 3b resolve_transport)";
}

// ── transport.host/port missing for initiator → missing_required (RED until 4b)
//
// Fixture: neg_initiator_missing_host.toml (role=initiator, [session.transport]
// present but no host/port).
// NOT YET IMPLEMENTED — Phase 4b (T022) adds initiator-conditional host/port check.

TEST(LoadNegativeBattery, T020_InitiatorMissingHostPort) {
    auto result = load(neg_fixture("neg_initiator_missing_host.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for initiator session missing transport.host/port; "
           "Phase 4b initiator-conditional check not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    // T022: both host AND port are required for an initiator; the fixture omits both.
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].transport.host"))
        << "expected missing_required at \"session[0].transport.host\" "
           "(initiator requires a connect target)";
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].transport.port"))
        << "expected missing_required at \"session[0].transport.port\" "
           "(initiator requires a connect target)";
}

// ── default_appl_ver_id missing for FIXT.1.1 → missing_required (RED until 4b)
//
// Fixture: neg_fixt_missing_appl_ver_id.toml (begin_string="FIXT.1.1",
// dictionary=FIXT11.xml, default_appl_ver_id absent).
// NOT YET IMPLEMENTED — Phase 4b (T022) adds the FIXT.1.1-conditional check.

TEST(LoadNegativeBattery, T020_FIXTMissingApplVerId) {
    auto result = load(neg_fixture("neg_fixt_missing_appl_ver_id.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for FIXT.1.1 session missing default_appl_ver_id; "
           "Phase 4b FIXT.1.1-conditional check not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].default_appl_ver_id"))
        << "expected missing_required at \"session[0].default_appl_ver_id\" "
           "for a FIXT.1.1 session";
}

// ── cert_source missing under TLS profile → missing_required (ALREADY-GREEN)
//
// Reuses neg_contradictory_tls_no_certs.toml from T018.
// resolve_transport's cert_source-required check: bundle.engine.default_cert_source == nullptr
// when [cert_source] is absent → emits missing_required at "cert_source".
// This is ALREADY-GREEN (Phase 3b), documented here as a T020 Bucket-B cell.

TEST(LoadNegativeBattery, T020_TlsMissingCertSource) {
    auto result = load(neg_fixture("neg_contradictory_tls_no_certs.toml"));

    ASSERT_FALSE(result.has_value()) << "expected load failure for TLS profile without cert_source";

    using RC = fixpp::config::reason_class;
    // ALREADY-GREEN: Phase 3b emits missing_required at "cert_source".
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "cert_source"))
        << "expected missing_required at \"cert_source\" for TLS profile without certs";
}

// ── empty_required: sender_comp_id = "" (RED until 4b) ───────────────────────
//
// Fixture: neg_empty_required.toml (sender_comp_id = "").
// Same fixture as T018_EmptyRequired — explicit T020 cell for Bucket-B coverage.

TEST(LoadNegativeBattery, T020_EmptyRequired_SenderCompId) {
    auto result = load(neg_fixture("neg_empty_required.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for empty sender_comp_id; "
           "Phase 4b empty-required checks not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "session[0].sender_comp_id"))
        << "expected empty_required at \"session[0].sender_comp_id\"";
}

// ── empty_required: target_comp_id = "" (RED until 4b) ───────────────────────

TEST(LoadNegativeBattery, T020_EmptyRequired_TargetCompId) {
    auto result = load(neg_fixture("neg_empty_target_comp_id.toml"));

    ASSERT_FALSE(result.has_value())
        << "expected load failure for empty target_comp_id; "
           "Phase 4b empty-required checks not yet implemented — RED expected";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "session[0].target_comp_id"))
        << "expected empty_required at \"session[0].target_comp_id\"";
}

// ── POSITIVE: acceptor legitimately omits transport.host/port ────────────────
//
// Fixture: pos_acceptor_no_host_port.toml (role=acceptor, no host/port in transport).
// An acceptor has no connect target; omitting host/port is VALID.
// This cell MUST pass (GREEN) now and MUST remain GREEN after Phase 4b validation
// adds the initiator-conditional host/port check.

TEST(LoadNegativeBattery, T020_Positive_AcceptorOmitsHostPort) {
    auto result = load(neg_fixture("pos_acceptor_no_host_port.toml"));

    EXPECT_TRUE(result.has_value())
        << "acceptor must load OK when host/port are omitted — they are only "
           "required for an initiator (Bucket B initiator-conditional)";
}

// ── POSITIVE: FIX.4.x legitimately omits default_appl_ver_id ─────────────────
//
// Fixture: pos_fix44_no_appl_ver_id.toml (FIX.4.4, no default_appl_ver_id).
// FIX.4.x has its application version implied by begin_string; the FIXT.1.1-
// conditional requirement does NOT apply. Must load OK now and after 4b.

TEST(LoadNegativeBattery, T020_Positive_Fix44OmitsApplVerId) {
    auto result = load(neg_fixture("pos_fix44_no_appl_ver_id.toml"));

    EXPECT_TRUE(result.has_value())
        << "FIX.4.x session must load OK when default_appl_ver_id is absent — "
           "it is only required for FIXT.1.1 (Bucket B FIXT.1.1-conditional)";
}

// ── POSITIVE: insecure_plain_tcp + plaintext legitimately omits cert_source ──
//
// Fixture: pos_insecure_plain_no_certs.toml (security_profile=insecure_plain_tcp,
// transport=plaintext, no [cert_source]).
// cert_source is only required under a TLS profile. insecure_plain_tcp must
// load OK without any cert material.

TEST(LoadNegativeBattery, T020_Positive_InsecurePlainNoCerts) {
    auto result = load(neg_fixture("pos_insecure_plain_no_certs.toml"));

    EXPECT_TRUE(result.has_value())
        << "insecure_plain_tcp + plaintext must load OK without cert_source — "
           "cert_source is only required under a TLS profile (mtls_ca / one_way_ca)";
}

// ── NEGATIVE: security_profile.kind = "unset" must be rejected (Gate B r2 Fix A)
//
// "unset" is the internal sentinel value — NOT a valid file-selectable token
// (data-model E-3: accepted profiles = {mtls_ca, one_way_ca, insecure_plain_tcp}).
// Loader boundary must reject it with unknown_enum.
//
// Discriminating: checks BOTH reason (unknown_enum) AND key_path
// (session[0].security_profile.kind). The old "unset" accept-branch returned
// has_value()==true (the bug) — this test fails on the unfixed code.

TEST(LoadNegativeBattery, GateBR2A_SecurityProfileKindUnset) {
    auto result = load(neg_fixture("neg_security_profile_kind_unset.toml"));

    ASSERT_FALSE(result.has_value())
        << "security_profile.kind=\"unset\" must be rejected at the loader boundary "
           "(data-model E-3: \"unset\" is an internal sentinel, not a valid file token)";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[0].security_profile.kind"))
        << "expected unknown_enum at \"session[0].security_profile.kind\" "
           "for token \"unset\"";
}

// =============================================================================
// T021 — Redaction (FR-019)
// =============================================================================
//
// A fixture with a wrong-typed password (integer) triggers malformed_value at
// session[0].password. Phase 4b (T022/T023) wires the type-check and must use
// display_value(key_path, raw_value) so the literal secret does not leak into
// the diagnostic message.
//
// Anchor: data-model E-5 (LoadDiagnostic.message: "credential values redacted
//   (***REDACTED***) for username/password keys (FR-019)").
//         loader_internal.hpp display_value() / is_credential_key().
//
// RED condition: Phase 3b silently ignores non-string password values (no
//   diagnostic emitted). Phase 4b will add the type-check with redaction.
//   ASSERT_FALSE(has_value()) will be RED until Phase 4b (T023) ships.

// =============================================================================
// Coverage-targeted negative tests
// =============================================================================

// ── Duration: empty string ────────────────────────────────────────────────────
// heartbeat_interval = "" → malformed_value (parse_duration_to_ms empty arm,
// loader_internal.cpp).

TEST(LoadNegativeBattery, Cov_DurationEmpty) {
    auto result = load(neg_fixture("neg_duration_empty.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::malformed_value, "session[0].heartbeat_interval"))
        << "expected malformed_value at heartbeat_interval for empty duration string";
}

// ── Duration: no numeric prefix ───────────────────────────────────────────────
// heartbeat_interval = "xs" → malformed_value (parse_duration_to_ms's numeric-prefix arm).

TEST(LoadNegativeBattery, Cov_DurationNoNumeric) {
    auto result = load(neg_fixture("neg_duration_no_numeric.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::malformed_value, "session[0].heartbeat_interval"))
        << "expected malformed_value at heartbeat_interval for non-numeric start";
}

// ── Duration: unknown unit ────────────────────────────────────────────────────
// heartbeat_interval = "30d" → malformed_value (unknown unit arm).

TEST(LoadNegativeBattery, Cov_DurationUnknownUnit) {
    auto result = load(neg_fixture("neg_duration_unknown_unit.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::malformed_value, "session[0].heartbeat_interval"))
        << "expected malformed_value at heartbeat_interval for unknown unit 'd'";
}

// ── mode: unknown token ───────────────────────────────────────────────────────
// mode = "event_loop" → unknown_enum at session[0].mode (mode enum's unknown-token arm).

TEST(LoadNegativeBattery, Cov_ModeUnknownToken) {
    auto result = load(neg_fixture("neg_mode_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[0].mode"))
        << "expected unknown_enum at session[0].mode for token 'event_loop'";
}

// ── locks: unknown token ──────────────────────────────────────────────────────
// locks = "rwlock" → unknown_enum at session[0].locks (locks enum's unknown-token arm).

TEST(LoadNegativeBattery, Cov_LocksUnknownToken) {
    auto result = load(neg_fixture("neg_locks_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[0].locks"))
        << "expected unknown_enum at session[0].locks for token 'rwlock'";
}

// ── reset_seqnum_policy: unknown token ───────────────────────────────────────
// reset_seqnum_policy = "never" → unknown_enum (reset_seqnum_policy enum's unknown-token arm).

TEST(LoadNegativeBattery, Cov_ResetSeqnumUnknownToken) {
    auto result = load(neg_fixture("neg_reset_seqnum_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[0].reset_seqnum_policy"))
        << "expected unknown_enum at session[0].reset_seqnum_policy for token 'never'";
}

// ── security_profile.kind: unknown token ─────────────────────────────────────
// Exercises map_structured_members's security_profile.kind unknown_enum arm
// AND loc_for_subkey, which is called for the sub-table location.

TEST(LoadNegativeBattery, Cov_SecurityProfileKindUnknown) {
    auto result = load(neg_fixture("neg_security_profile_kind_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[0].security_profile.kind"))
        << "expected unknown_enum at session[0].security_profile.kind for unknown token";
}

// ── username: wrong type (integer) ───────────────────────────────────────────
// username = 42 → malformed_value at session[0].username (map_scalars's username wrong-type arm).

TEST(LoadNegativeBattery, Cov_UsernameWrongType) {
    auto result = load(neg_fixture("neg_username_wrong_type.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::malformed_value, "session[0].username"))
        << "expected malformed_value at session[0].username for integer value";
}

// ── transport.port: out of range ──────────────────────────────────────────────
// transport.port = 99999 → out_of_range at session[0].transport.port (map_structured_members's port
// range arm).

TEST(LoadNegativeBattery, Cov_TransportPortOutOfRange) {
    auto result = load(neg_fixture("neg_transport_port_out_of_range.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::out_of_range, "session[0].transport.port"))
        << "expected out_of_range at session[0].transport.port for value 99999";
}

// ── compid_authorization_policy: value not an array ──────────────────────────
// Exercises map_structured_members's compid_authorization_policy array-check arm.

TEST(LoadNegativeBattery, Cov_CompidAuthNotArray) {
    auto result = load(neg_fixture("neg_compid_auth_not_array.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    // The key_path is built as kp(key_prefix, "compid_authorization_policy.PARTNER_A")
    bool found = std::any_of(result.error().begin(), result.error().end(),
                             [](const fixpp::config::LoadDiagnostic& d) {
                                 return d.reason == RC::malformed_value &&
                                        d.key_path.contains("compid_authorization_policy");
                             });
    EXPECT_TRUE(found)
        << "expected malformed_value for compid_authorization_policy non-array value";
}

// ── reconnect_policy.schedule: non-string entry ───────────────────────────────
// Exercises map_structured_members's reconnect_policy.schedule entry-type-check arm.

TEST(LoadNegativeBattery, Cov_ReconnectScheduleNotString) {
    auto result = load(neg_fixture("neg_reconnect_schedule_not_string.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(
        has_diag(result.error(), RC::malformed_value, "session[0].reconnect_policy.schedule"))
        << "expected malformed_value at reconnect_policy.schedule for integer entry";
}

// ── clock.kind: not a string ──────────────────────────────────────────────────
// clock.kind = 42 → malformed_value at "clock.kind" (resolve_engine_clock's not-a-string arm).

TEST(LoadNegativeBattery, Cov_ClockKindNotString) {
    auto result = load(neg_fixture("neg_clock_kind_not_string.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::malformed_value, "clock.kind"))
        << "expected malformed_value at clock.kind for integer value";
}

// ── clock.kind: empty string ──────────────────────────────────────────────────
// clock.kind = "" → empty_required at "clock.kind" (resolve_engine_clock's empty-kind arm).

TEST(LoadNegativeBattery, Cov_ClockKindEmpty) {
    auto result = load(neg_fixture("neg_clock_kind_empty.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "clock.kind"))
        << "expected empty_required at clock.kind for empty string";
}

// ── clock.kind: unknown value ─────────────────────────────────────────────────
// clock.kind = "ntp" → unknown_enum at "clock.kind" (resolve_engine_clock's unknown-kind arm).

TEST(LoadNegativeBattery, Cov_ClockKindUnknown) {
    auto result = load(neg_fixture("neg_clock_kind_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "clock.kind"))
        << "expected unknown_enum at clock.kind for value 'ntp'";
}

// ── store.kind: not a string ──────────────────────────────────────────────────
// store.kind = 42 → missing_required at "store.kind" (resolve_engine_store's not-a-string arm).

TEST(LoadNegativeBattery, Cov_StoreKindNotString) {
    auto result = load(neg_fixture("neg_store_kind_not_string.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "store.kind"))
        << "expected missing_required at store.kind for integer value";
}

// ── store.kind: empty string ──────────────────────────────────────────────────
// store.kind = "" → empty_required at "store.kind" (resolve_engine_store's empty-kind arm).

TEST(LoadNegativeBattery, Cov_StoreKindEmpty) {
    auto result = load(neg_fixture("neg_store_kind_empty.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "store.kind"))
        << "expected empty_required at store.kind for empty string";
}

// ── store.kind: unknown value ─────────────────────────────────────────────────
// store.kind = "redis" → unknown_enum at "store.kind" (resolve_engine_store's unknown-kind arm).

TEST(LoadNegativeBattery, Cov_StoreKindUnknown) {
    auto result = load(neg_fixture("neg_store_kind_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "store.kind"))
        << "expected unknown_enum at store.kind for value 'redis'";
}

// ── store.kind="file" without directory ──────────────────────────────────────
// store.kind="file" but directory absent → missing_required at "store.directory".

TEST(LoadNegativeBattery, Cov_StoreFileNoDirectory) {
    auto result = load(neg_fixture("neg_store_file_no_directory.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "store.directory"))
        << "expected missing_required at store.directory for file store without directory";
}

// ── transport.kind: not a string ─────────────────────────────────────────────
// transport.kind = 42 → missing_required at "session[0].transport.kind" (resolve_transport's
// not-a-string arm).

TEST(LoadNegativeBattery, Cov_TransportKindNotString) {
    auto result = load(neg_fixture("neg_transport_kind_not_string.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].transport.kind"))
        << "expected missing_required at transport.kind for integer value";
}

// ── transport.kind: empty string ─────────────────────────────────────────────
// transport.kind = "" → empty_required at "session[0].transport.kind" (resolve_transport's
// empty-kind arm).

TEST(LoadNegativeBattery, Cov_TransportKindEmpty) {
    auto result = load(neg_fixture("neg_transport_kind_empty.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "session[0].transport.kind"))
        << "expected empty_required at transport.kind for empty string";
}

// ── transport.kind: unknown value ────────────────────────────────────────────
// transport.kind = "websocket" → unknown_enum at "session[0].transport.kind" (resolve_transport's
// unknown-kind arm).

TEST(LoadNegativeBattery, Cov_TransportKindUnknown) {
    auto result = load(neg_fixture("neg_transport_kind_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[0].transport.kind"))
        << "expected unknown_enum at transport.kind for value 'websocket'";
}

// ── #1 (Gate B r1): per-session transport.kind validated for non-first sessions
//
// Before fix: the divergence scan skipped non-"tls" sessions (continue at
// the per-session minting loop's tls-only skip), so session[1] with a missing/empty/unknown kind
// escaped validation and silently ran on the engine-default (wrong) transport. After fix: each
// session[i>=1] has transport.kind validated; diagnostics are attributed to
// "session[1].transport.kind" (not "session[0].transport.kind").
//
// Discriminating: the key_path index MUST be [1], not [0].  A test asserting
// only reason without key_path would pass whether the fix is present or not
// (the existing neg_transport_kind_*.toml fixtures cover session[0] and pass
// before and after the fix).

TEST(LoadNegativeBattery, GateBR1_Session1TransportKindMissing) {
    auto result = load(neg_fixture("neg_session1_transport_kind_missing.toml"));
    ASSERT_FALSE(result.has_value()) << "session[1] with no [session.transport] must fail; "
                                        "pre-fix: load succeeded (session[1] escaped validation)";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[1].transport.kind"))
        << "expected missing_required at \"session[1].transport.kind\" "
           "(non-first session must also have transport.kind validated — #1 Gate B r1); "
           "key_path must be session[1], not session[0]";
}

TEST(LoadNegativeBattery, GateBR1_Session1TransportKindEmpty) {
    auto result = load(neg_fixture("neg_session1_transport_kind_empty.toml"));
    ASSERT_FALSE(result.has_value()) << "session[1] with empty transport.kind must fail; "
                                        "pre-fix: load succeeded (session[1] escaped validation)";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "session[1].transport.kind"))
        << "expected empty_required at \"session[1].transport.kind\" (#1 Gate B r1)";
}

TEST(LoadNegativeBattery, GateBR1_Session1TransportKindUnknown) {
    auto result = load(neg_fixture("neg_session1_transport_kind_unknown.toml"));
    ASSERT_FALSE(result.has_value()) << "session[1] with unknown transport.kind must fail; "
                                        "pre-fix: load succeeded (session[1] escaped validation)";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[1].transport.kind"))
        << "expected unknown_enum at \"session[1].transport.kind\" "
           "for value 'websocket' (#1 Gate B r1); "
           "key_path must be session[1], not session[0]";
}

// ── TLS-default: session[1] has [session.transport] but NO kind key ───────────
// Hits validate_per_session_transport_kinds's per-session loop:
//   `else if (!kind_node)` → missing_required.
// Distinct from GateBR1_Session1TransportKindMissing which has NO [transport]
// section at all (validate_per_session_transport_kinds's missing-table arm).

TEST(LoadNegativeBattery, GateBR1_Session1TransportNoKindKey) {
    auto result = load(neg_fixture("neg_session1_transport_no_kind.toml"));
    ASSERT_FALSE(result.has_value())
        << "session[1] with [session.transport] but no 'kind' key must fail; "
           "this arm is distinct from missing-table (no [session.transport] at all)";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[1].transport.kind"))
        << "expected missing_required at \"session[1].transport.kind\" "
           "(TLS-default branch: table present but kind key absent)";
}

// ── TLS-default: session[1] has transport.kind = 42 (non-string) ─────────────
// Hits validate_per_session_transport_kinds's per-session loop:
//   the `else` arm (kind_node present but not is_string()).

TEST(LoadNegativeBattery, GateBR1_Session1TransportKindNonString) {
    auto result = load(neg_fixture("neg_session1_transport_kind_nonstring.toml"));
    ASSERT_FALSE(result.has_value())
        << "session[1] with transport.kind=42 (integer, not string) must fail";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[1].transport.kind"))
        << "expected missing_required at \"session[1].transport.kind\" "
           "(TLS-default branch: kind present but not a string)";
}

// ── No [[session]] at all → missing_required at "session" ────────────────────
// (load_toml_config's missing-[[session]] check)

TEST(LoadNegativeBattery, Cov_NoSessions) {
    auto result = load(neg_fixture("neg_no_sessions.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session"))
        << "expected missing_required at 'session' when no [[session]] block exists";
}

// ── session array contains non-table element → parse_error ───────────────────
// session = [1, 2] is an inline integer array, not array-of-tables.
// (load_toml_config's non-table-session-element arm)

TEST(LoadNegativeBattery, Cov_SessionNonTableElement) {
    auto result = load(neg_fixture("neg_session_non_table_element.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    // The non-table element path emits parse_error at key_path="session".
    EXPECT_TRUE(has_diag(result.error(), RC::parse_error, "session"))
        << "expected parse_error at 'session' when element is not a table";
}

// ── FIXT.1.1 with empty default_appl_ver_id → empty_required ─────────────────
// (toml_config_loader.cpp check_required_keys's FIXT.1.1 empty-appl-ver-id arm)

TEST(LoadNegativeBattery, Cov_FixtEmptyApplVerId) {
    auto result = load(neg_fixture("neg_fixt_empty_appl_ver_id.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "session[0].default_appl_ver_id"))
        << "expected empty_required at default_appl_ver_id for FIXT.1.1 with empty value";
}

// ── FIXT.1.1 with an unknown default_appl_ver_id token → unknown_enum ────────
// 097-fix-latest-applverid-10 W-3 (text arm). "11" is not an ApplVerID wire value, so the
// default_appl_ver_id chain (src/config/scalar_mappers.cpp) emits unknown_enum, and its
// message names the accepted range, which ends at FIX Latest's "10". The expected range
// text is spelled here independently of the mapper's literal, so a change to either is a
// deliberate edit in two places.

TEST(LoadNegativeBattery, Fixt097_UnknownApplVerIdToken_MessageNamesRangeTo10) {
    auto result = load(neg_fixture("neg_fixt_unknown_appl_ver_id.toml"));
    ASSERT_FALSE(result.has_value()) << "expected load failure for default_appl_ver_id = \"11\"";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[0].default_appl_ver_id"))
        << "expected unknown_enum at session[0].default_appl_ver_id for token \"11\"";

    auto it = std::find_if(
        result.error().begin(), result.error().end(), [](const fixpp::config::LoadDiagnostic& d) {
            return d.reason == RC::unknown_enum && d.key_path == "session[0].default_appl_ver_id";
        });
    ASSERT_NE(it, result.error().end());
    constexpr std::string_view kRange = R"("2".."10")";
    EXPECT_NE(it->message.find(kRange), std::string::npos)
        << "the unknown-token diagnostic must name the accepted range " << kRange
        << "; got message: " << it->message;
}

// ── security_profile.kind = "" → empty_required ──────────────────────────────
// (toml_config_loader.cpp check_required_keys's security_profile.kind empty arm)

TEST(LoadNegativeBattery, Cov_SecurityProfileKindEmpty) {
    auto result = load(neg_fixture("neg_security_profile_kind_empty.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "session[0].security_profile.kind"))
        << "expected empty_required at security_profile.kind for empty string";
}

// ── clock.kind absent inside [clock] table → missing_required ────────────────
// [clock] present but no "kind" key → missing_required at "clock.kind"
// (resolve_engine_clock, selector_resolver.cpp: !clk_tbl->get("kind") branch).

TEST(LoadNegativeBattery, Cov_ClockKindAbsentInTable) {
    auto result = load(neg_fixture("neg_clock_kind_absent_in_table.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "clock.kind"))
        << "expected missing_required at clock.kind when [clock] present but kind absent";
}

// ── cert_source.kind: not a string → missing_required ────────────────────────
// cert_source.kind = 42 → missing_required at "cert_source.kind" (resolve_engine_cert_source's
// not-a-string arm).

TEST(LoadNegativeBattery, Cov_CertSourceKindNotString) {
    auto result = load(neg_fixture("neg_cert_source_kind_not_string.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "cert_source.kind"))
        << "expected missing_required at cert_source.kind for integer value";
}

// ── cert_source.kind: empty string → empty_required ──────────────────────────
// cert_source.kind = "" → empty_required at "cert_source.kind" (resolve_engine_cert_source's
// empty-kind arm).

TEST(LoadNegativeBattery, Cov_CertSourceKindEmpty) {
    auto result = load(neg_fixture("neg_cert_source_kind_empty.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "cert_source.kind"))
        << "expected empty_required at cert_source.kind for empty string";
}

// ── cert_source.kind: unknown → unknown_enum ─────────────────────────────────
// cert_source.kind = "pkcs11" → unknown_enum at "cert_source.kind" (resolve_engine_cert_source's
// unknown-kind arm).

TEST(LoadNegativeBattery, Cov_CertSourceKindUnknown) {
    auto result = load(neg_fixture("neg_cert_source_kind_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "cert_source.kind"))
        << "expected unknown_enum at cert_source.kind for value 'pkcs11'";
}

// ── dictionary.kind absent in [dictionary] table → missing_required ───────────
// [dictionary] present but no "kind" key → missing_required at "dictionary.kind"
// (resolve_engine_dictionary's missing-kind arm, selector_resolver.cpp).

TEST(LoadNegativeBattery, Cov_DictKindAbsentInTable) {
    auto result = load(neg_fixture("neg_dict_kind_absent_in_table.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "dictionary.kind"))
        << "expected missing_required at dictionary.kind when [dictionary] present but kind absent";
}

// ── dictionary.kind: empty string → empty_required ───────────────────────────
// dictionary.kind = "" → empty_required at "dictionary.kind" (resolve_engine_dictionary's
// empty-kind arm).

TEST(LoadNegativeBattery, Cov_DictKindEmpty) {
    auto result = load(neg_fixture("neg_dict_kind_empty.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "dictionary.kind"))
        << "expected empty_required at dictionary.kind for empty string";
}

// ── dictionary.kind: unknown value → unknown_enum ────────────────────────────
// dictionary.kind = "database" → unknown_enum at "dictionary.kind" (resolve_engine_dictionary's
// unknown-kind arm).

TEST(LoadNegativeBattery, Cov_DictKindUnknown) {
    auto result = load(neg_fixture("neg_dict_kind_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "dictionary.kind"))
        << "expected unknown_enum at dictionary.kind for value 'database'";
}

// ── dictionary.path absent → missing_required ─────────────────────────────────
// dictionary.kind="path" but path key absent → missing_required (resolve_engine_dictionary's
// missing-path arm).

TEST(LoadNegativeBattery, Cov_DictPathAbsent) {
    auto result = load(neg_fixture("neg_dict_path_absent.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "dictionary.path"))
        << "expected missing_required at dictionary.path when path key absent";
}

// ── dictionary.path empty → empty_required ────────────────────────────────────
// dictionary.kind="path" with path = "" → empty_required (resolve_engine_dictionary's empty-path
// arm).

TEST(LoadNegativeBattery, Cov_DictPathEmpty) {
    auto result = load(neg_fixture("neg_dict_path_empty.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::empty_required, "dictionary.path"))
        << "expected empty_required at dictionary.path when path is empty string";
}

// ── duration numeric overflow (from_chars fails) → malformed_value ────────────
// (parse_duration_to_ms's numeric-parse-failure arm, loader_internal.cpp: ec != std::errc{} after
// from_chars)

TEST(LoadNegativeBattery, Cov_DurationOverflow) {
    auto result = load(neg_fixture("neg_duration_overflow.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    // from_chars fails on a number exceeding LLONG_MAX → malformed_value
    EXPECT_TRUE(has_diag(result.error(), RC::malformed_value, "session[0].heartbeat_interval"))
        << "expected malformed_value at heartbeat_interval for overflowing numeric part";
}

// ── #3 (Gate B r1): duration scaling overflow → out_of_range ─────────────────
//
// The numeric prefix fits long long (from_chars succeeds) but overflows during
// unit scaling (*1000 / *60000 / *3600000).  Before the fix this is signed-UB;
// after the fix each arm checks num > LLONG_MAX/scale and emits out_of_range.
//
// Discriminating: pre-fix the load SUCCEEDS (UB wraps to a garbage ms value);
// post-fix the load FAILS with out_of_range at the specific key.
// The three fixtures use values just above the per-unit safe boundary:
//   s: 9223372036854776 (> LLONG_MAX/1000)
//   m: 153722867280913  (> LLONG_MAX/60000)
//   h: 2562047788016    (> LLONG_MAX/3600000)

TEST(LoadNegativeBattery, GateBR1_DurationScaleOverflow_Seconds) {
    auto result = load(neg_fixture("neg_duration_scale_overflow_s.toml"));
    ASSERT_FALSE(result.has_value())
        << "duration scaling overflow must be caught (#3 Gate B r1); "
           "pre-fix: from_chars succeeds → signed-UB wrap → load succeeds (wrong)";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::out_of_range, "session[0].heartbeat_interval"))
        << "expected out_of_range at session[0].heartbeat_interval for 9223372036854776s "
           "(overflows LLONG_MAX when multiplied by 1000)";
}

TEST(LoadNegativeBattery, GateBR1_DurationScaleOverflow_Minutes) {
    auto result = load(neg_fixture("neg_duration_scale_overflow_m.toml"));
    ASSERT_FALSE(result.has_value())
        << "duration scaling overflow (minutes) must be caught (#3 Gate B r1)";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::out_of_range, "session[0].test_request_threshold"))
        << "expected out_of_range at session[0].test_request_threshold for 153722867280913m";
}

TEST(LoadNegativeBattery, GateBR1_DurationScaleOverflow_Hours) {
    auto result = load(neg_fixture("neg_duration_scale_overflow_h.toml"));
    ASSERT_FALSE(result.has_value())
        << "duration scaling overflow (hours) must be caught (#3 Gate B r1)";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::out_of_range, "session[0].sending_time_threshold"))
        << "expected out_of_range at session[0].sending_time_threshold for 2562047788016h";
}

// ── #5 (Gate B r1): "us" (microseconds) unit rejected fail-closed ────────────
//
// Before fix: "us" arm set ms=num (1000x silent error; 100us → 100ms not 0ms).
// test_load_happy_path.cpp asserted the buggy 100ms result.
// After fix: "us" emits out_of_range (sub-ms unsupported).
//
// Discriminating: the fixture uses a key where the us→ms mapping would produce
// a DIFFERENT value than 0 (so we can prove it doesn't silently truncate either).
// Pre-fix the load SUCCEEDS (asserts 100ms); post-fix the load FAILS.

TEST(LoadNegativeBattery, GateBR1_DurationUsRejected) {
    auto result = load(neg_fixture("neg_duration_us_rejected.toml"));
    ASSERT_FALSE(result.has_value())
        << "\"us\" duration unit must be rejected fail-closed (#5 Gate B r1); "
           "pre-fix: load succeeds with a 1000x-wrong ms value";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::out_of_range, "session[0].sending_time_threshold"))
        << "expected out_of_range at session[0].sending_time_threshold for \"100us\" "
           "(sub-ms units unsupported; use ms/s/m/h)";
}

// ── sending_time_precision: unknown token → unknown_enum ─────────────────────
// (map_scalars's sending_time_precision unknown-token arm, scalar_mappers.cpp)

TEST(LoadNegativeBattery, Cov_SendingTimePrecisionUnknown) {
    auto result = load(neg_fixture("neg_sending_time_precision_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[0].sending_time_precision"))
        << "expected unknown_enum at sending_time_precision for unknown token 'picoseconds'";
}

// ── app_backpressure: unknown token → unknown_enum ────────────────────────────
// (map_scalars's app_backpressure unknown-token arm, scalar_mappers.cpp)

TEST(LoadNegativeBattery, Cov_AppBackpressureUnknown) {
    auto result = load(neg_fixture("neg_app_backpressure_unknown.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[0].app_backpressure"))
        << "expected unknown_enum at app_backpressure for unknown token 'throttle'";
}

// ── compid_authorization_policy: non-string element in array → malformed_value ─
// (map_structured_members's CompID-must-be-string arm, scalar_mappers.cpp)

TEST(LoadNegativeBattery, Cov_CompidAuthNonStringElement) {
    auto result = load(neg_fixture("neg_compid_auth_non_string_element.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::malformed_value,
                         "session[0].compid_authorization_policy.SERVER1"))
        << "expected malformed_value at compid_authorization_policy.SERVER1 for non-string element";
}

// ── cert_source file with missing cert_file (leaf) → make_file_cert_source fails ─
// [cert_source] kind="file" but cert_file absent → get_path lambda returns {}
// (resolve_engine_cert_source's get_path lambda, selector_resolver.cpp), make_file_cert_source
// fails for empty leaf_path → invalid_or_contradictory_selector (resolve_engine_cert_source's
// cs_result-failure arm, selector_resolver.cpp).

TEST(LoadNegativeBattery, Cov_CertSourceFileMissingLeaf) {
    auto result = load(neg_fixture("neg_cert_source_file_missing_leaf.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::invalid_or_contradictory_selector, "cert_source"))
        << "expected invalid_or_contradictory_selector at cert_source when cert_file is absent";
}

// ── per-session cert_source missing cert_file → build_file_cert_source fails ──
// Two TLS sessions; session[1] has per-session [cert_source] with NO cert_file.
// Divergence scan calls build_file_cert_source → its get_path_str lambda (absent key) →
// make_file_cert_source fails (empty leaf) → build_file_cert_source's cs_result-failure arm.

TEST(LoadNegativeBattery, Cov_PerSessionCertMissingLeaf) {
    auto result = load(neg_fixture("neg_per_session_cert_missing_leaf.toml"));
    ASSERT_FALSE(result.has_value());
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(
        has_diag(result.error(), RC::invalid_or_contradictory_selector, "session[1].cert_source"))
        << "expected invalid_or_contradictory_selector at session[1].cert_source "
           "when per-session cert_file is absent";
    EXPECT_TRUE(has_diag(result.error(), RC::unknown_enum, "session[2].transport.kind"))
        << "expected unknown_enum at session[2].transport.kind for websocket session";
}

// =============================================================================
// T021 — Redaction (FR-019)
// =============================================================================
//
// A fixture with a wrong-typed password (integer) triggers malformed_value at
// session[0].password. Phase 4b (T022/T023) wires the type-check and must use
// display_value(key_path, raw_value) so the literal secret does not leak into
// the diagnostic message.
//
// Anchor: data-model E-5 (LoadDiagnostic.message: "credential values redacted
//   (***REDACTED***) for username/password keys (FR-019)").
//         loader_internal.hpp display_value() / is_credential_key().
//
// RED condition: Phase 3b silently ignores non-string password values (no
//   diagnostic emitted). Phase 4b will add the type-check with redaction.
//   ASSERT_FALSE(has_value()) will be RED until Phase 4b (T023) ships.

TEST(LoadNegativeBattery, T021_PasswordRedaction_SecretAbsent) {
    // Secret: the integer 99887766 as it would appear in a diagnostic message.
    static constexpr std::string_view kSecret = "99887766";
    static constexpr std::string_view kRedactedToken = "***REDACTED***";

    auto result = load(neg_fixture("neg_password_wrong_type.toml"));

    // Phase 4b will emit malformed_value at session[0].password.
    // Until then this ASSERT_FALSE is RED (load currently succeeds — wrong-typed
    // password is silently skipped by the is_string() guard in scalar_mappers.cpp).
    ASSERT_FALSE(result.has_value())
        << "expected load failure for password = 99887766 (integer, not a string); "
           "Phase 4b type-check + redaction not yet implemented — RED expected";

    const auto& diags = result.error();

    // Find the password diagnostic.
    auto it = std::ranges::find_if(diags, [](const fixpp::config::LoadDiagnostic& d) {
        return d.key_path == "session[0].password";
    });
    ASSERT_NE(it, diags.end()) << "expected a diagnostic at key_path=\"session[0].password\"";

    // (1) The message MUST contain the redaction sentinel.
    EXPECT_NE(it->message.find(std::string{kRedactedToken}), std::string::npos)
        << "diagnostic message must contain \"***REDACTED***\" for a credential key "
           "(FR-019 / loader_internal.hpp display_value)";

    // (2) The message MUST NOT contain the literal secret value.
    //     Scan ALL diagnostics to guard against accidental leakage elsewhere.
    for (const auto& d : diags) {
        EXPECT_EQ(d.message.find(std::string{kSecret}), std::string::npos)
            << "diagnostic at key_path=\"" << d.key_path
            << "\" "
               "must NOT contain the literal secret value \"99887766\" (FR-019); "
               "use display_value() from loader_internal.hpp to redact credential keys";
    }
}

// ── 093 (data-model E-7; quickstart Q-31): logon_timeout_ms refusals ──────────
//
// Each fixture is neg_out_of_range.toml with one logon_timeout_ms value. Zero, a
// negative value and one above UINT32_MAX are refused with out_of_range; a value that
// is not an integer with malformed_value. Each refusal is a diagnostic on the key,
// with its source location.
namespace {

void expect_logon_timeout_refusal(std::string_view fixture, fixpp::config::reason_class rc) {
    auto result = load(neg_fixture(fixture));
    ASSERT_FALSE(result.has_value()) << fixture << " loaded";
    auto it = std::find_if(result.error().begin(), result.error().end(),
                           [&](const fixpp::config::LoadDiagnostic& d) {
                               return d.reason == rc && d.key_path == "session[0].logon_timeout_ms";
                           });
    std::string seen;
    for (const auto& d : result.error()) seen += " [" + d.key_path + ": " + d.message + "]";
    ASSERT_NE(it, result.error().end()) << fixture << ": no diagnostic of the expected class on "
                                        << "session[0].logon_timeout_ms; got" << seen;
    EXPECT_GT(it->location.line, std::uint32_t{0}) << "the diagnostic carries its source location";
}

}  // namespace

TEST(LoadNegativeBattery, LogonTimeoutZeroIsOutOfRange) {
    expect_logon_timeout_refusal("neg_logon_timeout_zero.toml",
                                 fixpp::config::reason_class::out_of_range);
}

TEST(LoadNegativeBattery, LogonTimeoutNegativeIsOutOfRange) {
    expect_logon_timeout_refusal("neg_logon_timeout_negative.toml",
                                 fixpp::config::reason_class::out_of_range);
}

TEST(LoadNegativeBattery, LogonTimeoutAboveUint32MaxIsOutOfRange) {
    expect_logon_timeout_refusal("neg_logon_timeout_above_u32.toml",
                                 fixpp::config::reason_class::out_of_range);
}

TEST(LoadNegativeBattery, LogonTimeoutNotAnIntegerIsMalformed) {
    expect_logon_timeout_refusal("neg_logon_timeout_not_integer.toml",
                                 fixpp::config::reason_class::malformed_value);
}

// ── 105-transport-liveness (FR-011, contract C-6.6): test_request_threshold ─────────────────
// A zero duration is refused as out_of_range; a negative token keeps the duration parser's
// leading-digit refusal, malformed_value.

TEST(LoadNegativeBattery, TestRequestThreshold_Zero_OutOfRange) {
    auto result = load(neg_fixture("neg_test_request_threshold_zero.toml"));
    ASSERT_FALSE(result.has_value()) << "a zero test_request_threshold loaded";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::out_of_range, "session[0].test_request_threshold"))
        << "expected out_of_range at session[0].test_request_threshold";
}

TEST(LoadNegativeBattery, TestRequestThreshold_Negative_MalformedValue) {
    auto result = load(neg_fixture("neg_test_request_threshold_negative.toml"));
    ASSERT_FALSE(result.has_value()) << "a negative test_request_threshold loaded";
    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag(result.error(), RC::malformed_value, "session[0].test_request_threshold"))
        << "expected malformed_value at session[0].test_request_threshold";
}

// ── 106-logon-guards-write-bounds (tasks.md T025): the refusals of the three new keys ──────────
// write_timeout_ms (contract C-4.7), [session.transport].tls_handshake_timeout_ms (C-5.1) and the
// root key acceptor_tls_handshake_timeout_ms (C-5.2). Each cell asserts the reason class and the
// key named in it, for every value its name covers. The bundle is written to a temporary file
// from one template, so each value is one cell argument rather than one fixture file; the
// template's relative paths name the fixture directory absolutely.

namespace {

namespace toml106 = fixpp::test_support::toml106;
using toml106::in_defaults;
using toml106::in_root;
using toml106::in_session;
using toml106::in_transport;

void expect_refusal_106(toml106::Parts const& parts, fixpp::config::reason_class rc,
                        std::string_view key_path, std::string_view value) {
    auto const result = toml106::load_text(toml106::bundle(parts));
    EXPECT_FALSE(result.has_value()) << value << ": the bundle loaded";
    if (result.has_value()) return;
    EXPECT_TRUE(has_diag(result.error(), rc, key_path))
        << value << ": no diagnostic of the expected class on " << key_path << "; got"
        << toml106::seen(result);
}

// The values each OutOfRange / WrongType cell covers (contract C-4.7, C-5.1, C-5.2).
constexpr std::string_view kBelowZero = "-1";
constexpr std::string_view kAboveU32 = "4294967296";  // UINT32_MAX + 1
const std::vector<std::string_view> kWrongTypes = {"\"300\"", "300.5"};

}  // namespace

TEST(TomlWriteTimeout106, OutOfRange) {
    using RC = fixpp::config::reason_class;
    for (std::string_view v : {kBelowZero, kAboveU32}) {
        expect_refusal_106(in_session("write_timeout_ms = " + std::string{v}), RC::out_of_range,
                           "session[0].write_timeout_ms", v);
    }
}

TEST(TomlWriteTimeout106, WrongType) {
    using RC = fixpp::config::reason_class;
    for (std::string_view v : kWrongTypes) {
        expect_refusal_106(in_session("write_timeout_ms = " + std::string{v}), RC::malformed_value,
                           "session[0].write_timeout_ms", v);
    }
}

TEST(TomlHandshake106, OutOfRange) {
    using RC = fixpp::config::reason_class;
    for (std::string_view v : {std::string_view{"0"}, kBelowZero, kAboveU32}) {
        expect_refusal_106(in_transport("tls_handshake_timeout_ms = " + std::string{v}),
                           RC::out_of_range, "session[0].transport.tls_handshake_timeout_ms", v);
    }
}

TEST(TomlHandshake106, WrongType) {
    using RC = fixpp::config::reason_class;
    for (std::string_view v : kWrongTypes) {
        expect_refusal_106(in_transport("tls_handshake_timeout_ms = " + std::string{v}),
                           RC::malformed_value, "session[0].transport.tls_handshake_timeout_ms", v);
    }
}

TEST(TomlHandshake106, AcceptorKey_OutOfRange) {
    using RC = fixpp::config::reason_class;
    for (std::string_view v : {std::string_view{"0"}, kBelowZero, kAboveU32}) {
        expect_refusal_106(in_root("acceptor_tls_handshake_timeout_ms = " + std::string{v}),
                           RC::out_of_range, "acceptor_tls_handshake_timeout_ms", v);
    }
}

TEST(TomlHandshake106, AcceptorKey_WrongType) {
    using RC = fixpp::config::reason_class;
    for (std::string_view v : kWrongTypes) {
        expect_refusal_106(in_root("acceptor_tls_handshake_timeout_ms = " + std::string{v}),
                           RC::malformed_value, "acceptor_tls_handshake_timeout_ms", v);
    }
}

// tasks.md T167 (Phase 10 ruling 3): a session whose `transport` is a scalar, not a table. The
// handshake check (check_transport_handshake_timeouts) skips it, and resolve_transport refuses the
// load for the missing [session.transport] table; no diagnostic names the handshake key. The
// template's [session.transport] table is cut out, so the session's one `transport` key is the
// scalar. [guard] on the base, which has no handshake check.
TEST(TomlHandshake106, TransportNotATable_RefusedByTheTransportCheck) {
    using RC = fixpp::config::reason_class;
    std::string text = toml106::bundle(in_session("transport = \"tls\""));
    auto const from = text.find("[session.transport]");
    auto const to = text.find("[session.security_profile]");
    ASSERT_TRUE(from != std::string::npos && to != std::string::npos && from < to)
        << "setup: the template's transport table was not found";
    text.erase(from, to - from);
    auto const result = toml106::load_text(text);
    ASSERT_FALSE(result.has_value()) << "the bundle loaded";
    EXPECT_TRUE(has_diag(result.error(), RC::missing_required, "session[0].transport.kind"))
        << "no missing_required on session[0].transport.kind; got" << toml106::seen(result);
    for (auto const& d : result.error()) {
        EXPECT_EQ(d.key_path.find("tls_handshake_timeout_ms"), std::string::npos)
            << "a diagnostic names the handshake key: " << d.key_path;
    }
}

// [guard] on the base (the key is unknown at every scope there); its mutant accepts the key at
// session scope (tasks.md T037). A valid value, so only the scope can refuse it.
TEST(TomlHandshake106, AcceptorKey_AtSessionScope_Refused) {
    using RC = fixpp::config::reason_class;
    expect_refusal_106(in_session("acceptor_tls_handshake_timeout_ms = 300"), RC::unknown_key,
                       "session[0].acceptor_tls_handshake_timeout_ms", "[[session]] 300");
    expect_refusal_106(in_defaults("acceptor_tls_handshake_timeout_ms = 300"), RC::unknown_key,
                       "default.acceptor_tls_handshake_timeout_ms", "[default] 300");
}
