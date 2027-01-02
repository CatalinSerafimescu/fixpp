// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/config/test_load_happy_path.cpp
// 044-toml-session-config Phase-3 TDD RED tests.
//
// T011 [P] [US1] — Field-for-field equivalence test: load happy_full.toml and
//   assert each SessionConfig / EngineEstablishment field equals the expected
//   value. Anchors: data-model §E-1–E-3, SC-002.
//
// T012 [P] [US1] — Selector-build test: assert clock=system builds a live
//   system_clock_source bound to the engine executor, and a TLS transport
//   factory is built with the SAME clock instance (D-5/D-6).
//
// RED condition (Phase 3a — no scalar mappers/selector resolvers yet):
//   load_toml_config returns has_value()==true with sessions.size()==1, but
//   each SessionDefinition holds a DEFAULT-CONSTRUCTED SessionConfig (all empty
//   strings / zero / default enums) and EngineEstablishment is all-null.
//   Every field assertion will FAIL on that substrate — the correct RED.
//
// Anti-hang: load_toml_config is synchronous (cold). We create an io_context to
//   satisfy system_clock_source's ctor requirement but NEVER call ctx.run().
//   LoadOptions{ctx.get_executor()} is all that is needed.

#include <gtest/gtest.h>

#include <algorithm>
#include <asio/io_context.hpp>
#include <chrono>
#include <filesystem>
#include <fixpp/config/config_bundle.hpp>
#include <fixpp/config/load_diagnostic.hpp>
#include <fixpp/config/toml_config_loader.hpp>
#include <fixpp/core/system_clock_source.hpp>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/version_profile.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/transport/reconnect_policy.hpp>
#include <fixpp/transport/transport_factory.hpp>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <type_traits>

#ifndef FIXPP_CONFIG_FIXTURE_DIR
#error "FIXPP_CONFIG_FIXTURE_DIR must be set by CMake"
#endif

namespace {

// Path to the happy-path fixture file.
const std::filesystem::path k_fixture{std::string{FIXPP_CONFIG_FIXTURE_DIR} + "/happy_full.toml"};

// ── Load helper ───────────────────────────────────────────────────────────────

fixpp::config::LoadResult load_fixture(std::string_view name) {
    const std::filesystem::path p =
        std::filesystem::path{std::string{FIXPP_CONFIG_FIXTURE_DIR}} / name;
    asio::io_context ctx;
    fixpp::config::LoadOptions opts;
    opts.engine_executor = ctx.get_executor();
    return fixpp::config::load_toml_config(p, opts);
}

// Load from an arbitrary path (used for runtime-generated TOML).
fixpp::config::LoadResult load_path(const std::filesystem::path& p) {
    asio::io_context ctx;
    fixpp::config::LoadOptions opts;
    opts.engine_executor = ctx.get_executor();
    return fixpp::config::load_toml_config(p, opts);
}

// Diagnostic search helper.
bool has_diag_hp(const std::vector<fixpp::config::LoadDiagnostic>& diags,
                 fixpp::config::reason_class expected_reason, std::string_view expected_key_path) {
    return std::ranges::any_of(diags, [&](const fixpp::config::LoadDiagnostic& d) {
        return d.reason == expected_reason && d.key_path == expected_key_path;
    });
}

// 080: write a minimal well-formed engine TOML whose single [dictionary] names
// `dict_path` (as a single-quoted TOML *literal* string so Windows absolute
// paths with backslashes are not escape-parsed). Returns the temp file path;
// caller removes it. Mirrors the Cov_AbsoluteDictPath fixture shape.
std::filesystem::path write_dict_path_toml(const std::filesystem::path& fixture_dir,
                                           std::string_view tmp_name,
                                           const std::filesystem::path& dict_path) {
    const std::filesystem::path tmp = fixture_dir / tmp_name;
    std::ofstream out{tmp};
    out << "[clock]\nkind = \"system\"\n\n"
        << "[store]\nkind = \"memory\"\n\n"
        << "[cert_source]\nkind = \"file\"\n"
        << "cert_file = \"leaf_ecdsa_p256.pem\"\n"
        << "key_file  = \"leaf_ecdsa_p256.key\"\n"
        << "ca_file   = \"ca.pem\"\n\n"
        << "[dictionary]\nkind = \"path\"\n"
        << "path = '" << dict_path.string() << "'\n\n"
        << "[[session]]\n"
        << "sender_comp_id = \"CLIENT1\"\n"
        << "target_comp_id = \"SERVER1\"\n"
        << "begin_string   = \"FIX.4.4\"\n"
        << "role           = \"initiator\"\n\n"
        << "[session.transport]\nkind = \"tls\"\n"
        << "host = \"fix.example.com\"\nport = 4321\n\n"
        << "[session.security_profile]\nkind = \"mtls_ca\"\n";
    return tmp;
}

// Render a LoadResult's diagnostics as "key_path: message\n" lines (empty when
// the load succeeded) — the on-failure detail for an ASSERT_TRUE message.
std::string dump_diags(const fixpp::config::LoadResult& result) {
    std::string s;
    if (!result.has_value()) {
        for (const auto& d : result.error()) s += d.key_path + ": " + d.message + "\n";
    }
    return s;
}

}  // namespace

// ─────────────────────────────────────────────────────────────────────────────
// T011 — field-for-field equivalence
// ─────────────────────────────────────────────────────────────────────────────
//
// Strategy: verify EVERY mapped scalar / structured field from happy_full.toml.
// Values were chosen to DIFFER from SessionConfig defaults wherever legal so
// that an unmapped field left at its default produces a FAILING assertion here
// (non-discriminating-witness guard, per anti-pattern library).
//
// Fields that cannot legally differ from their default in this fixture:
//   mode=per_session_strand  — changing to direct_executor requires
//                              already_serialized_executor=true + a strand,
//                              which is a session-level seam outside config scope
//   locks=mutex              — default; spin is an opt-in performance knob
//   begin_string="FIX.4.4"  — non-FIXT so default_appl_ver_id stays nullopt
//   refresh_on_logon=false   — the fixture sets bilateral_strict (the non-default
//                              since feature 103), under which a refresh is
//                              suppressed (INV-RoL-3); it stays false
//   validate_inbound_messages=false — stays false; enabling it requires
//                              dictionary != nullptr which the loader populates
//                              only in Phase 3c (selector resolver); no conflict.
//
// These are noted inline; the assertions are STILL discriminating because any
// mapper that accidentally set them to a non-default value would fail.

TEST(LoadHappyPath, T011_FieldForFieldEquivalence) {
    // Setup: an io_context to supply the engine executor.
    // We do NOT call ctx.run() — the loader is synchronous/cold (anti-hang rule).
    asio::io_context ctx;
    fixpp::config::LoadOptions opts;
    opts.engine_executor = ctx.get_executor();

    // Load the fixture.
    auto result = fixpp::config::load_toml_config(k_fixture, opts);

    // The parse must succeed — a parse error here is a fixture bug, not a RED.
    ASSERT_TRUE(result.has_value())
        << "load_toml_config failed unexpectedly; fix the fixture before proceeding";

    // Exactly one [[session]] block.
    ASSERT_EQ(result->sessions.size(), std::size_t{1})
        << "expected exactly one session from happy_full.toml";

    const fixpp::session::SessionConfig& cfg = result->sessions[0].config;

    // ── Identity fields ───────────────────────────────────────────────────────
    EXPECT_EQ(cfg.sender_comp_id, "CLIENT1");  // default ""
    EXPECT_EQ(cfg.target_comp_id, "SERVER1");  // default ""
    EXPECT_EQ(cfg.begin_string, "FIX.4.4");    // default ""

    // ── Role ─────────────────────────────────────────────────────────────────
    EXPECT_EQ(cfg.role, fixpp::session::session_role::initiator);

    // ── Threading (defaults — still asserted for completeness) ────────────────
    EXPECT_EQ(cfg.mode, fixpp::session::threading_mode::per_session_strand);
    EXPECT_EQ(cfg.locks, fixpp::session::lock_policy::mutex);

    // ── Credentials ──────────────────────────────────────────────────────────
    EXPECT_TRUE(cfg.username.has_value());
    if (cfg.username.has_value()) {
        EXPECT_EQ(*cfg.username, "user42");
    }

    EXPECT_TRUE(cfg.password.has_value());
    if (cfg.password.has_value()) {
        EXPECT_EQ(*cfg.password, "s3cr3t");
    }

    // ── Timing / thresholds ───────────────────────────────────────────────────
    EXPECT_TRUE(cfg.heartbeat_interval.has_value());
    if (cfg.heartbeat_interval.has_value()) {
        EXPECT_EQ(*cfg.heartbeat_interval, std::chrono::seconds{30});
    }

    EXPECT_TRUE(cfg.test_request_threshold.has_value());
    if (cfg.test_request_threshold.has_value()) {
        EXPECT_EQ(*cfg.test_request_threshold, std::chrono::milliseconds{15000});
    }

    EXPECT_TRUE(cfg.sending_time_threshold.has_value());
    if (cfg.sending_time_threshold.has_value()) {
        EXPECT_EQ(*cfg.sending_time_threshold, std::chrono::milliseconds{5000});
    }

    EXPECT_EQ(cfg.logout_disconnect_timeout_ms, std::uint32_t{5000});  // default 2000
    EXPECT_EQ(cfg.logon_timeout_ms, std::uint32_t{7000});              // default 10000 (093)

    // ── Bool knobs (non-default values) ──────────────────────────────────────
    EXPECT_TRUE(cfg.reset_on_logon);                    // default false
    EXPECT_TRUE(cfg.reset_on_logout);                   // default false
    EXPECT_TRUE(cfg.reset_on_disconnect);               // default false
    EXPECT_FALSE(cfg.refresh_on_logon);                 // false (see above)
    EXPECT_TRUE(cfg.redeliver_poss_dup);                // default false
    EXPECT_TRUE(cfg.allow_pos_dup);                     // default false
    EXPECT_TRUE(cfg.enable_next_expected_msg_seq_num);  // default false
    EXPECT_FALSE(cfg.check_comp_id);                    // default TRUE — inverted
    EXPECT_FALSE(cfg.validate_sequence_numbers);        // default TRUE — inverted
    EXPECT_FALSE(cfg.advance_on_unreadable_seqnum);     // default TRUE — inverted
    EXPECT_FALSE(cfg.validate_inbound_messages);        // false (see above)

    // ── Enum knobs (non-default values) ──────────────────────────────────────
    EXPECT_EQ(cfg.reset_seqnum_policy_field,
              fixpp::session::reset_seqnum_policy::bilateral_strict);  // default lenient (103)

    EXPECT_EQ(cfg.sending_time_precision,
              fixpp::core::fix_time_precision::micros);  // default millis

    EXPECT_EQ(
        cfg.app_backpressure,
        fixpp::session::SessionConfig::backpressure_mode::disconnect_and_recover);  // default block

    // ── Security profile ─────────────────────────────────────────────────────
    EXPECT_EQ(cfg.security_profile.k,
              fixpp::session::SecurityProfile::kind::mtls_ca);  // default unset

    // ── FIXT guard — FIX.4.4 → default_appl_ver_id stays nullopt ────────────
    EXPECT_FALSE(cfg.default_appl_ver_id.has_value());  // not FIXT

    // ── Reconnect endpoint (set via [session.transport]) ─────────────────────
    EXPECT_EQ(cfg.reconnect_endpoint.host, "fix.example.com");    // default ""
    EXPECT_EQ(cfg.reconnect_endpoint.port, std::uint16_t{4321});  // default 0
}

// ─────────────────────────────────────────────────────────────────────────────
// T012 — selector-build witness
// ─────────────────────────────────────────────────────────────────────────────
//
// Asserts:
//   (A) clock=system → EngineEstablishment.clock is non-null and is a live
//       system_clock_source bound to opts.engine_executor.
//   (B) The same clock shared_ptr is embedded inside the TLS transport factory
//       (D-6 shared clock) → use_count() > 1.
//   (C) transport.kind=tls → EngineEstablishment.default_transport_factory is
//       non-null and its kind() == transport_security_kind::tls.
//   (D) store=memory → EngineEstablishment.default_store_factory is non-null.
//   (E) cert_source=file → EngineEstablishment.default_cert_source is non-null.
//   (F) dictionary path → EngineEstablishment.dictionaries has exactly 1 entry.
//
// RED condition: engine slice is all-null in Phase 3a, so (A)/(B)/(C)/(D)/(E)/(F)
// all fail immediately.

TEST(LoadHappyPath, T012_SelectorBuild) {
    asio::io_context ctx;
    fixpp::config::LoadOptions opts;
    opts.engine_executor = ctx.get_executor();

    // SUPPRESS: load uses auto path, no fixpp::config::load_toml_config direct call needed.
    auto result = fixpp::config::load_toml_config(k_fixture, opts);
    ASSERT_TRUE(result.has_value()) << "load_toml_config failed unexpectedly";

    const fixpp::config::EngineEstablishment& engine = result->engine;

    // (A) clock=system → non-null, dynamic type is system_clock_source.
    ASSERT_NE(engine.clock, nullptr) << "expected system_clock_source, got null";
    auto* sys_clock = dynamic_cast<fixpp::core::system_clock_source*>(engine.clock.get());
    EXPECT_NE(sys_clock, nullptr) << "engine.clock is not a system_clock_source";

    // (B) D-6: the SAME shared_ptr instance is embedded inside the TLS factory's
    //   SslCtxConfig::clock — so use_count must be > 1.
    EXPECT_GT(engine.clock.use_count(), 1L)
        << "clock shared_ptr has use_count==1; it is not shared with the TLS "
           "factory (D-6 violation)";

    // (C) transport.kind=tls → factory non-null, kind()==tls.
    ASSERT_NE(engine.default_transport_factory, nullptr)
        << "expected TLS transport factory, got null";
    EXPECT_EQ(engine.default_transport_factory->kind(),
              fixpp::transport::transport_security_kind::tls);

    // (D) store=memory → factory non-null.
    EXPECT_NE(engine.default_store_factory, nullptr) << "expected memory store factory, got null";

    // (E) cert_source=file → source non-null.
    EXPECT_NE(engine.default_cert_source, nullptr) << "expected file cert_source, got null";

    // (F) dictionary path → exactly one dictionary loaded.
    EXPECT_EQ(engine.dictionaries.size(), std::size_t{1})
        << "expected 1 dictionary entry from [dictionary] selector";
    EXPECT_NE(engine.dictionaries[0], nullptr) << "dictionaries[0] is null";
}

// =============================================================================
// Coverage-targeted scalar tests (previously uncovered paths)
// =============================================================================

// ── pos_scalars_extra.toml: bilateral_strict, seconds precision, m/h/us units,
//    direct_executor + already_serialized_executor, compid_authorization_policy,
//    reconnect_policy, acceptor role ──────────────────────────────────────────

TEST(LoadHappyPath, Cov_ScalarsExtra) {
    auto result = load_fixture("pos_scalars_extra.toml");

    ASSERT_TRUE(result.has_value())
        << "pos_scalars_extra.toml must load successfully; diagnostics: " << [&] {
               std::string s;
               if (!result.has_value())
                   for (const auto& d : result.error()) s += d.key_path + ": " + d.message + "\n";
               return s;
           }();

    ASSERT_EQ(result->sessions.size(), std::size_t{1});
    const fixpp::session::SessionConfig& cfg = result->sessions[0].config;

    // role=acceptor (non-default)
    EXPECT_EQ(cfg.role, fixpp::session::session_role::acceptor);

    // mode=direct_executor + already_serialized_executor=true
    EXPECT_EQ(cfg.mode, fixpp::session::threading_mode::direct_executor);
    EXPECT_TRUE(cfg.already_serialized_executor);

    // reset_seqnum_policy=bilateral_strict (map_scalars, scalar_mappers.cpp)
    EXPECT_EQ(cfg.reset_seqnum_policy_field, fixpp::session::reset_seqnum_policy::bilateral_strict);

    // sending_time_precision=seconds (map_scalars, scalar_mappers.cpp)
    EXPECT_EQ(cfg.sending_time_precision, fixpp::core::fix_time_precision::seconds);

    // heartbeat_interval = "2m" → 120s (parse_duration_to_ms's "m" unit arm)
    ASSERT_TRUE(cfg.heartbeat_interval.has_value());
    EXPECT_EQ(*cfg.heartbeat_interval, std::chrono::seconds{120});

    // test_request_threshold = "1h" → 3600000ms (parse_duration_to_ms's "h" unit arm)
    ASSERT_TRUE(cfg.test_request_threshold.has_value());
    EXPECT_EQ(*cfg.test_request_threshold, std::chrono::milliseconds{3600000});

    // sending_time_threshold = "100ms" → 100ms (unit "ms" arm)
    // NOTE: fixture changed from "100us" to "100ms" — "us" is now rejected fail-closed
    // (#5 Gate B r1: sub-ms units unsupported; see neg_duration_us_rejected test).
    ASSERT_TRUE(cfg.sending_time_threshold.has_value());
    EXPECT_EQ(*cfg.sending_time_threshold, std::chrono::milliseconds{100});

    // compid_authorization_policy: PARTNER_A → {SERVER1, SERVER2}, PARTNER_B → {SERVER1}
    // We assert the bindings exist (add_binding adds them; we query via the policy).
    // compid_authorization_policy has no direct query API exposed — assert non-default
    // by checking reconnect_policy is present (both structured members exercised).

    // reconnect_policy: schedule + jitter + max_attempts + session_id_seed
    ASSERT_TRUE(cfg.reconnect_policy.has_value())
        << "reconnect_policy must be populated from [session.reconnect_policy]";
    const auto& rp = *cfg.reconnect_policy;
    // schedule: ["1s", "5s", "30s"] → {1000ms, 5000ms, 30000ms}
    ASSERT_EQ(rp.schedule.size(), std::size_t{3});
    EXPECT_EQ(rp.schedule[0], std::chrono::milliseconds{1000});
    EXPECT_EQ(rp.schedule[1], std::chrono::milliseconds{5000});
    EXPECT_EQ(rp.schedule[2], std::chrono::milliseconds{30000});
    EXPECT_DOUBLE_EQ(rp.jitter, 0.2);
    EXPECT_EQ(rp.max_attempts, std::uint32_t{10});
    EXPECT_EQ(rp.session_id_seed, std::uint64_t{42});
}

// ── pos_scalars_unilateral.toml: unilateral reset_seqnum_policy, nanos precision ─

TEST(LoadHappyPath, Cov_ScalarsUnilateral) {
    auto result = load_fixture("pos_scalars_unilateral.toml");

    ASSERT_TRUE(result.has_value())
        << "pos_scalars_unilateral.toml must load successfully; diagnostics: " << [&] {
               std::string s;
               if (!result.has_value())
                   for (const auto& d : result.error()) s += d.key_path + ": " + d.message + "\n";
               return s;
           }();

    ASSERT_EQ(result->sessions.size(), std::size_t{1});
    const fixpp::session::SessionConfig& cfg = result->sessions[0].config;

    // reset_seqnum_policy=unilateral (map_scalars, scalar_mappers.cpp)
    EXPECT_EQ(cfg.reset_seqnum_policy_field, fixpp::session::reset_seqnum_policy::unilateral);

    // sending_time_precision=nanos (map_scalars, scalar_mappers.cpp)
    EXPECT_EQ(cfg.sending_time_precision, fixpp::core::fix_time_precision::nanos);
}

// ── pos_fixt_appl_ver_ids.toml: one session per pre-097 default_appl_ver_id token ──
// map_scalars (scalar_mappers.cpp) is the full token list; FIX Latest's "10"
// (097-fix-latest-applverid-10) is Fixt097_ApplVerId10_LoadsAsVlatest.

TEST(LoadHappyPath, Cov_FixtApplVerIds) {
    auto result = load_fixture("pos_fixt_appl_ver_ids.toml");

    ASSERT_TRUE(result.has_value())
        << "pos_fixt_appl_ver_ids.toml must load successfully; diagnostics: " << [&] {
               std::string s;
               if (!result.has_value())
                   for (const auto& d : result.error()) s += d.key_path + ": " + d.message + "\n";
               return s;
           }();

    ASSERT_EQ(result->sessions.size(), std::size_t{8})
        << "expected 8 sessions (one per pre-097 ApplVerID token the fixture lists)";

    using av = fixpp::dict::application_version;
    const std::vector<av> expected = {av::v40, av::v41, av::v42,    av::v43,
                                      av::v44, av::v50, av::v50sp1, av::v50sp2};

    // Per-session checks are non-fatal, so one session's failure does not hide the
    // sessions after it (097-fix-latest-applverid-10).
    for (std::size_t i = 0; i < 8; ++i) {
        const auto& cfg = result->sessions[i].config;
        EXPECT_TRUE(cfg.default_appl_ver_id.has_value())
            << "session[" << i << "] must have default_appl_ver_id set";
        if (!cfg.default_appl_ver_id.has_value()) {
            continue;
        }
        EXPECT_EQ(*cfg.default_appl_ver_id, expected[i])
            << "session[" << i << "] default_appl_ver_id mismatch";
    }
}

// ── pos_fixt_appl_ver_id_10.toml: default_appl_ver_id "10" (FIX Latest) ──────
// 097-fix-latest-applverid-10 W-3 (accepted-token arm): the token "10" loads as
// application_version::vlatest, FIX Latest's own application version.

TEST(LoadHappyPath, Fixt097_ApplVerId10_LoadsAsVlatest) {
    auto result = load_fixture("pos_fixt_appl_ver_id_10.toml");

    ASSERT_TRUE(result.has_value())
        << "pos_fixt_appl_ver_id_10.toml must load successfully; diagnostics: "
        << dump_diags(result);

    ASSERT_EQ(result->sessions.size(), std::size_t{1});
    const auto& cfg = result->sessions[0].config;
    ASSERT_TRUE(cfg.default_appl_ver_id.has_value())
        << "session[0] must have default_appl_ver_id set";
    EXPECT_EQ(cfg.default_appl_ver_id, std::optional{fixpp::dict::application_version::vlatest})
        << "default_appl_ver_id \"10\" must load as application_version::vlatest";
}

// 097-fix-latest-applverid-10 (G097-B2-004), contracts W-3 (parity arm): the config token map
// (map_scalars, scalar_mappers.cpp) and the wire map (resolve_application_version) agree on
// every token render_appl_ver_id emits. The token set is derived from render, so an
// application_version added to render and the wire but not to config makes this test fail.
// render never emits "", so the config-vs-wire empty-token difference is out of scope here.
TEST(LoadHappyPath, Fixt097_ConfigAndWireAgreeOnEveryRenderedToken) {
    using av = fixpp::dict::application_version;
    using U = std::underlying_type_t<av>;
    // Only resolve_application_version's non-empty-token branch runs, so the default is unused.
    constexpr fixpp::dict::version_profile kFixt{.session = fixpp::dict::session_version::vt11,
                                                 .default_appl = av::v50sp2,
                                                 .has_per_message_override = true,
                                                 ._reserved = 0};
    const std::filesystem::path dict =
        (std::filesystem::path{std::string{FIXPP_CONFIG_FIXTURE_DIR}} / "FIXT11.xml")
            .lexically_normal();
    std::size_t rendered = 0;
    for (unsigned u = 0; u <= std::numeric_limits<U>::max(); ++u) {
        const auto v = static_cast<av>(static_cast<U>(u));
        const auto tok = fixpp::dict::render_appl_ver_id(v);
        if (!tok.has_value()) {
            continue;
        }
        ++rendered;
        // wire side
        const auto wire = fixpp::dict::resolve_application_version(kFixt, *tok);
        EXPECT_TRUE(wire.has_value() && *wire == v) << "wire map disagrees for token " << *tok;
        // config side
        // Unique per run: presets running at the same time on one host share the temp dir.
        const auto tmp = std::filesystem::temp_directory_path() /
                         ("fixpp_097_parity_" + std::string{*tok} + "_" +
                          std::to_string(std::random_device{}()) + ".toml");
        {
            std::ofstream out{tmp};
            // TOML literal string (single quotes) for the dictionary path, as in
            // Cov_AbsoluteDictPath: a Windows absolute path holds backslashes.
            out << "[clock]\nkind = \"system\"\n\n[store]\nkind = \"memory\"\n\n"
                << "[dictionary]\nkind = \"path\"\npath = '" << dict.string() << "'\n\n"
                << "[[session]]\nsender_comp_id = \"SERVER1\"\ntarget_comp_id = \"CLIENT1\"\n"
                << "begin_string = \"FIXT.1.1\"\nrole = \"acceptor\"\n"
                << "default_appl_ver_id = \"" << *tok << "\"\n\n"
                << "[session.transport]\nkind = \"plaintext\"\n\n"
                << "[session.security_profile]\nkind = \"insecure_plain_tcp\"\n";
        }
        auto result = load_path(tmp);
        std::error_code ec;
        std::filesystem::remove(tmp, ec);
        EXPECT_TRUE(result.has_value())
            << "config rejects token " << *tok << ": " << dump_diags(result);
        if (!result.has_value()) {
            continue;
        }
        EXPECT_EQ(result->sessions.at(0).config.default_appl_ver_id, std::optional{v})
            << "config map disagrees for token " << *tok;
    }
    EXPECT_GT(rendered, std::size_t{0}) << "render emitted no token: the loop checked nothing";
}

// ── pos_multisession_profile_diverges.toml: per-session divergence scan ───────
//    session[0] matches engine default (resolve_transport's match-engine-default continue)
//    session[1] profile diverges but same cert → reuse engine cert (resolve_transport's cert-reuse
//    arm)

TEST(LoadHappyPath, Cov_MultisessionProfileDiverges) {
    auto result = load_fixture("pos_multisession_profile_diverges.toml");

    ASSERT_TRUE(result.has_value())
        << "pos_multisession_profile_diverges.toml must load successfully; diagnostics: " << [&] {
               std::string s;
               if (!result.has_value())
                   for (const auto& d : result.error()) s += d.key_path + ": " + d.message + "\n";
               return s;
           }();

    ASSERT_EQ(result->sessions.size(), std::size_t{2});

    // session[0]: matches engine default (mtls_ca, same certs) → override null
    EXPECT_EQ(result->sessions[0].config.transport_factory_override, nullptr)
        << "session[0] matches the engine default; override must be null";

    // session[1]: profile diverges (one_way_ca vs engine's mtls_ca), same certs
    // → reuse engine cert, build fresh factory → override non-null
    EXPECT_NE(result->sessions[1].config.transport_factory_override, nullptr)
        << "session[1] profile diverges (one_way_ca); override must be non-null";
}

// ── Absolute dictionary path: triggers resolve_path absolute-return arm ────────
//    (resolve_path's absolute-return arm, loader_internal.cpp: if (rel.is_absolute()) return rel;)
//    We generate a TOML file at runtime with an absolute path to FIXT11.xml.

TEST(LoadHappyPath, Cov_AbsoluteDictPath) {
    const std::filesystem::path fixture_dir{std::string{FIXPP_CONFIG_FIXTURE_DIR}};
    const std::filesystem::path abs_dict = (fixture_dir / "FIX44.xml").lexically_normal();

    // Write a temporary TOML that uses the absolute dictionary path.
    const std::filesystem::path tmp = fixture_dir / "_tmp_abs_path_test.toml";
    {
        std::ofstream out{tmp};
        out << "[clock]\nkind = \"system\"\n\n"
            << "[store]\nkind = \"memory\"\n\n"
            << "[cert_source]\nkind = \"file\"\n"
            << "cert_file = \"leaf_ecdsa_p256.pem\"\n"
            << "key_file  = \"leaf_ecdsa_p256.key\"\n"
            << "ca_file   = \"ca.pem\"\n\n"
            << "[dictionary]\nkind = \"path\"\n"
            // TOML *literal* string (single quotes): a Windows absolute path
            // contains backslashes (C:\...\FIX44.xml) that a basic (double-
            // quoted) string would parse as escape sequences ('\a', '\U', ...).
            << "path = '" << abs_dict.string() << "'\n\n"
            << "[[session]]\n"
            << "sender_comp_id = \"CLIENT1\"\n"
            << "target_comp_id = \"SERVER1\"\n"
            << "begin_string   = \"FIX.4.4\"\n"
            << "role           = \"initiator\"\n\n"
            << "[session.transport]\nkind = \"tls\"\n"
            << "host = \"fix.example.com\"\nport = 4321\n\n"
            << "[session.security_profile]\nkind = \"mtls_ca\"\n";
    }

    auto result = load_path(tmp);

    // Clean up temp file before asserting (so failure doesn't leave stale files).
    std::error_code ec;
    std::filesystem::remove(tmp, ec);

    ASSERT_TRUE(result.has_value())
        << "absolute dict path must load successfully; diagnostics: " << [&] {
               std::string s;
               if (!result.has_value())
                   for (const auto& d : result.error()) s += d.key_path + ": " + d.message + "\n";
               return s;
           }();

    EXPECT_EQ(result->engine.dictionaries.size(), std::size_t{1})
        << "expected 1 dictionary entry when path is absolute";
}

// ── 080-orchestra-runtime-load T012: dictionary.path resolves an Orchestra
//    (<fixr:repository>) file via dict::load_any. RED before T014 (the
//    resolver's XmlLoader throws on the Orchestra root -> invalid_or_
//    contradictory_selector diagnostic on dictionary.path -> !has_value()).

TEST(LoadHappyPath, Cov_OrchestraDictPath) {
    const std::filesystem::path fixture_dir{std::string{FIXPP_CONFIG_FIXTURE_DIR}};
    const auto tmp = write_dict_path_toml(fixture_dir, "_tmp_orchestra_path_test.toml",
                                          std::filesystem::path{FIXPP_ORCHESTRA_XML});

    auto result = load_path(tmp);

    std::error_code ec;
    std::filesystem::remove(tmp, ec);

    ASSERT_TRUE(result.has_value())
        << "orchestra dict path must load successfully; diagnostics: " << dump_diags(result);

    ASSERT_EQ(result->engine.dictionaries.size(), std::size_t{1})
        << "expected 1 dictionary entry for the Orchestra dict path";
    EXPECT_EQ(result->engine.dictionaries[0]->which_session_version(),
              fixpp::dict::session_version::vlatest);
    EXPECT_EQ(result->engine.dictionaries[0]->messages().size(), std::size_t{181});
}

// ── 080-orchestra-runtime-load T013: dictionary.path resolution for a
//    classic <fix> dictionary is unchanged post-080 (SC-003/US2-AC2 pin).

TEST(LoadHappyPath, Cov_ClassicDictPathUnchangedPost080) {
    const std::filesystem::path fixture_dir{std::string{FIXPP_CONFIG_FIXTURE_DIR}};
    const std::filesystem::path abs_dict = (fixture_dir / "FIX44.xml").lexically_normal();
    const auto tmp = write_dict_path_toml(fixture_dir, "_tmp_classic_path_test.toml", abs_dict);

    auto result = load_path(tmp);

    std::error_code ec;
    std::filesystem::remove(tmp, ec);

    ASSERT_TRUE(result.has_value())
        << "classic dict path must load successfully; diagnostics: " << dump_diags(result);

    ASSERT_EQ(result->engine.dictionaries.size(), std::size_t{1})
        << "expected 1 dictionary entry for the classic dict path";
    EXPECT_EQ(result->engine.dictionaries[0]->which_session_version(),
              fixpp::dict::session_version::v44);
}

// ── pos_scalars_more_enums.toml: millis + block + insecure_plain_tcp profile ───
//    Covers:
//      scalar_mappers.cpp: sending_time_precision="millis"
//      scalar_mappers.cpp: app_backpressure="block"
//      scalar_mappers.cpp: security_profile.kind="insecure_plain_tcp"

TEST(LoadHappyPath, Cov_ScalarsMoreEnums) {
    auto result = load_fixture("pos_scalars_more_enums.toml");
    ASSERT_TRUE(result.has_value())
        << "pos_scalars_more_enums.toml must load successfully; diagnostics: "
        << [&]() -> std::string {
        if (!result.has_value()) {
            std::string s;
            for (const auto& d : result.error()) s += "[" + d.key_path + "] " + d.message + "; ";
            return s;
        }
        return "(load succeeded)";
    }();

    ASSERT_EQ(result->sessions.size(), std::size_t{1});
    const auto& cfg = result->sessions[0].config;

    // sending_time_precision = "millis" → millis
    EXPECT_EQ(cfg.sending_time_precision, fixpp::core::fix_time_precision::millis)
        << "sending_time_precision must be millis";

    // app_backpressure = "block" → block
    using BPM = fixpp::session::SessionConfig::backpressure_mode;
    EXPECT_EQ(cfg.app_backpressure, BPM::block) << "app_backpressure must be block";

    // security_profile.kind = "insecure_plain_tcp" → insecure_plain_tcp
    using K = fixpp::session::SecurityProfile::kind;
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
    EXPECT_EQ(cfg.security_profile.k, K::insecure_plain_tcp)
        << "security_profile.k must be insecure_plain_tcp for kind=\"insecure_plain_tcp\"";
#ifdef __clang__
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif
}

// ── load_toml_config with a nonexistent file: hits std::exception arm ─────────
//    (load_toml_config's parse-phase catch(const std::exception& e))

TEST(LoadHappyPath, Cov_NonexistentFile) {
    const std::filesystem::path nonexistent{"/tmp/this_file_does_not_exist_fixpp_044.toml"};

    asio::io_context ctx;
    fixpp::config::LoadOptions opts;
    opts.engine_executor = ctx.get_executor();
    auto result = fixpp::config::load_toml_config(nonexistent, opts);

    ASSERT_FALSE(result.has_value()) << "loading a nonexistent file must fail";

    using RC = fixpp::config::reason_class;
    EXPECT_TRUE(has_diag_hp(result.error(), RC::parse_error, ""))
        << "expected parse_error at key_path=\"\" for file-not-found";
}

// ── Direct tests on loader_internal.cpp helpers ───────────────────────────────
//
// display_value() and is_credential_key() are non-static, non-inline functions
// declared in loader_internal.hpp and compiled into fixpp_config_toml (which
// the test binary already links).  We forward-declare them here to avoid
// depending on the private internal include path.
//
// These tests cover branch arms that are structurally unreachable through the
// public load_toml_config() API:
//   • display_value() non-credential passthrough (loader_internal.cpp,
//     branch 33-False + branch 28:39-False)
//   • is_credential_key() with a bare key (no dot) → branch 26-True
//
// loader_internal.cpp's resolve_path OS-error fallback arm is genuinely
// unreachable without OS-level fault injection and remains uncovered.

namespace fixpp::config::detail {
[[nodiscard]] bool is_credential_key(std::string_view key_path) noexcept;
[[nodiscard]] std::string_view display_value(std::string_view key_path,
                                             std::string_view value) noexcept;
}  // namespace fixpp::config::detail

TEST(LoadHappyPath, Cov_DisplayValueNonCredential) {
    // A key that is NOT a credential: display_value must return the value
    // verbatim (covers display_value's non-credential return in loader_internal.cpp and the False
    // branch of "if (is_credential_key(key_path))").
    std::string_view v = fixpp::config::detail::display_value("session[0].host", "fix.example.com");
    EXPECT_EQ(v, "fix.example.com")
        << "display_value must pass through the value for a non-credential key";
}

TEST(LoadHappyPath, Cov_IsCredentialKeyBareNoDoc) {
    // A bare key (no dot) such as "username" or "password":
    // rfind('.') returns npos → the True branch of is_credential_key's ternary.
    // The final segment IS "username" → returns true.
    EXPECT_TRUE(fixpp::config::detail::is_credential_key("username"))
        << "bare 'username' with no dot must be a credential key";
    // A bare key that is NOT a credential: branch 26-True AND both
    // operands of the || are false (branch 28:39-False side).
    EXPECT_FALSE(fixpp::config::detail::is_credential_key("host"))
        << "bare 'host' must not be a credential key";
}

// ── #4 (Gate B r1): null LoadOptions::resource must not cause UB ─────────────
//
// LoadOptions::resource defaults to std::pmr::get_default_resource() (non-null),
// but the public struct allows LoadOptions{.resource = nullptr}.  XmlLoader::load
// and make_file_cert_source both document mr!=nullptr as a caller precondition
// with release UB.  The fix substitutes get_default_resource() at load entry.
//
// Discriminating post-condition: passing nullptr must yield a NORMAL load result
// (not a crash / assert / terminate / UB).  We exercise the full dictionary-backed
// TLS path (happy_full.toml) so that both XmlLoader::load AND make_file_cert_source
// are reached with the substituted resource.

TEST(LoadHappyPath, GateBR1_NullResourceSubstituted) {
    const std::filesystem::path p =
        std::filesystem::path{std::string{FIXPP_CONFIG_FIXTURE_DIR}} / "happy_full.toml";
    asio::io_context ctx;
    fixpp::config::LoadOptions opts;
    opts.engine_executor = ctx.get_executor();
    opts.resource = nullptr;  // explicit null — triggers the new guard

    // Must produce a normal result (ConfigBundle), not crash / terminate / UB.
    // Under ASan+UBSan the null-dereference / precondition-violation would be
    // caught before this assertion is reached if the guard is missing.
    auto result = fixpp::config::load_toml_config(p, opts);
    EXPECT_TRUE(result.has_value())
        << "null LoadOptions::resource must be silently substituted with "
           "get_default_resource() and load must succeed (#4 Gate B r1); "
           "if this crashes or fails, the null-resource guard is missing";
}

// ── 093 (data-model E-7; quickstart Q-31): logon_timeout_ms at its range's ends ──
//
// logon_timeout_bounds.toml sets it to 1 in session[0] and to UINT32_MAX in session[1]:
// both ends of 0 < v <= UINT32_MAX are accepted as bare integers.
TEST(LoadHappyPath, LogonTimeoutAcceptsBothEndsOfItsRange) {
    auto result = load_fixture("logon_timeout_bounds.toml");
    ASSERT_TRUE(result.has_value()) << "logon_timeout_bounds.toml failed to load";
    ASSERT_EQ(result->sessions.size(), 2U);
    EXPECT_EQ(result->sessions[0].config.logon_timeout_ms, std::uint32_t{1});
    EXPECT_EQ(result->sessions[1].config.logon_timeout_ms, std::uint32_t{4294967295U});
}

// 103-resend-logon-reset-fidelity (tasks T025; FR-001): a session whose table and [default]
// leave `reset_seqnum_policy` out loads with the new default, bilateral_lenient. The fixture
// is logon_timeout_bounds.toml; the cell first checks that its text names no such key, so a
// fixture edit that adds one turns this cell red rather than letting it pass on the key.
TEST(LoadHappyPath, ResetSeqnumPolicyAbsent_LoadsAsBilateralLenient) {
    std::ifstream in{std::filesystem::path{std::string{FIXPP_CONFIG_FIXTURE_DIR}} /
                     "logon_timeout_bounds.toml"};
    ASSERT_TRUE(in.good());
    std::string const text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    ASSERT_EQ(text.find("reset_seqnum_policy"), std::string::npos);

    auto result = load_fixture("logon_timeout_bounds.toml");
    ASSERT_TRUE(result.has_value()) << "logon_timeout_bounds.toml failed to load";
    ASSERT_FALSE(result->sessions.empty());
    for (auto const& s : result->sessions) {
        EXPECT_EQ(s.config.reset_seqnum_policy_field,
                  fixpp::session::reset_seqnum_policy::bilateral_lenient);
    }
}
