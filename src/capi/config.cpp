// SPDX-License-Identifier: AGPL-3.0-or-later
//
// src/capi/config.cpp — C-ABI opaque config builders (CA-005, T012)
// [2i §4.2] / specs/050-c-abi-session-send-recv/contracts/config-builders.md.
//
// Two opaque builder families wrap a heap EngineConfig/SessionConfig under
// construction (E-1/E-3). create = construction-time thunk (catch → *_CONFIG);
// setters validate cheaply (else defer to open/create); destroy is NULL-safe and
// never-throws. The builder is CONSUMED (moved into the engine/registry) by
// fixpp_engine_create / fixpp_session_open on success — see engine.cpp /
// session.cpp; on failure it is untouched and the caller still owns it.
// THREAD: SINGLE_THREAD per handle. All symbols here are construction-time.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "capi_internal.hpp"
#include "fix/c_api/engine.h"
#include "fix/c_api/session.h"
#include "fixpp/dict/version_profile.hpp"
#include "fixpp/session/config_byte_floor.hpp"  // 090-capi-refusals (fixpp#452): contains_forbidden_config_byte (D-5b/FR-011)
#include "fixpp/session/memory_store.hpp"
#include "fixpp/session/memory_store_factory.hpp"
#include "fixpp/session/security_profile.hpp"

namespace {

// The gate of a builder call taking a dictionary handle. Positive tag gate ([2i §4.2.2]): destroyed
// (DEAD) or wrong-type handles return INVALID_HANDLE BEFORE the shared_ptr member is read. A DEAD
// tag means dict was already destroyed; any non-DICT tag means a mismatched handle was cast.
// Returns the wrapper, or nullptr and sets *err.
const fixpp_dict* check_dict_handle(fixpp_dict_t* dict, fixpp_error_t* err) noexcept {
    if (dict == nullptr) {
        *err = FIXPP_ERR_CAPI_CONFIG_INVALID;  // null outer handle — existing mapping preserved
        return nullptr;
    }
    const auto* h = reinterpret_cast<const fixpp_dict*>(dict);
    if (h->tag_ != FIXPP_HANDLE_TAG_DICT) {
        *err = FIXPP_ERR_INVALID_HANDLE;
        return nullptr;
    }
    if (h->dict == nullptr) {
        *err = FIXPP_ERR_CAPI_CONFIG_INVALID;  // empty dict wrapper
        return nullptr;
    }
    return h;
}

}  // namespace

extern "C" {

// ── Engine-config builder ───────────────────────────────────────────────────

fixpp_error_t fixpp_engine_config_create(fixpp_engine_config_t** out_cfg) {
    if (out_cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    *out_cfg = nullptr;
    try {
        // NOLINTNEXTLINE(cppcoreguidelines-owning-memory) -- C-ABI handle
        *out_cfg = new fixpp_engine_config{};
        return FIXPP_ERR_OK;
    } catch (...) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
}

fixpp_error_t fixpp_engine_config_set_worker_threads(fixpp_engine_config_t* cfg, uint32_t n) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    if (n == 0) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
    cfg->worker_threads = n;
    return FIXPP_ERR_OK;
}

fixpp_error_t fixpp_engine_config_set_realtime_clock(fixpp_engine_config_t* cfg) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    cfg->want_realtime_clock = true;
    return FIXPP_ERR_OK;
}

// 099-fixt-appl-version-validation (contracts/surface.md): the handle errors are
// fixpp_session_config_set_dictionary's.
fixpp_error_t fixpp_engine_config_add_dictionary(fixpp_engine_config_t* cfg, fixpp_dict_t* dict) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    fixpp_error_t err = FIXPP_ERR_OK;
    const fixpp_dict* const h = check_dict_handle(dict, &err);
    if (h == nullptr) {
        return err;
    }
    try {
        cfg->dictionaries.push_back(h->dict);
    } catch (...) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
    return FIXPP_ERR_OK;
}

void fixpp_engine_config_destroy(fixpp_engine_config_t* cfg) {
    delete cfg;  // NOLINT(cppcoreguidelines-owning-memory) NULL-safe; never throws
}

// ── Session-config builder ──────────────────────────────────────────────────

fixpp_error_t fixpp_session_config_create(fixpp_session_config_t** out_cfg) {
    if (out_cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    *out_cfg = nullptr;
    try {
        // NOLINTNEXTLINE(cppcoreguidelines-owning-memory) -- C-ABI handle
        auto* h = new fixpp_session_config{};
        // Default in-memory store so a session is functional with no store
        // setter (v1.0 exposes none; data-model E-3 "engine defaults"). Use the
        // UNBOUNDED policy — a default bounded MemoryStore::Config exceeds the
        // 1 GiB per-session cap and would trip the storage-DoS guard at make()
        // (memory_store_factory.hpp's `make()` DoS guard / EngineConfig comment).
        fixpp::session::MemoryStore::Config mcfg{};
        mcfg.policy = fixpp::session::capacity_policy::unbounded;
        h->cfg.store_factory = std::make_shared<fixpp::session::MemoryStoreFactory>(mcfg);
        *out_cfg = h;
        return FIXPP_ERR_OK;
    } catch (...) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
}

fixpp_error_t fixpp_session_config_set_comp_ids(fixpp_session_config_t* cfg, const char* sender,
                                                const char* target) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    if (sender == nullptr || target == nullptr || sender[0] == '\0' || target[0] == '\0') {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;  // both required (eager validation)
    }
    // 090-capi-refusals (fixpp#452, FR-011, EC-6): the byte floor (D-5b),
    // checked for BOTH arguments BEFORE either is written to cfg->cfg — a bad
    // target must not leave a new sender stored (atomicity).
    if (fixpp::session::contains_forbidden_config_byte(sender) ||
        fixpp::session::contains_forbidden_config_byte(target)) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
    try {
        cfg->cfg.sender_comp_id = sender;
        cfg->cfg.target_comp_id = target;
    } catch (...) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
    return FIXPP_ERR_OK;
}

fixpp_error_t fixpp_session_config_set_begin_string(fixpp_session_config_t* cfg,
                                                    const char* begin_string) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    if (begin_string == nullptr || begin_string[0] == '\0') {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
    // 090-capi-refusals (fixpp#452, FR-011, EC-6): the byte floor (D-5b).
    if (fixpp::session::contains_forbidden_config_byte(begin_string)) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
    try {
        cfg->cfg.begin_string = begin_string;
    } catch (...) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
    return FIXPP_ERR_OK;
}

fixpp_error_t fixpp_session_config_set_role(fixpp_session_config_t* cfg, fixpp_session_role role) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    // A C caller can pass an out-of-range value (FFI bypass). A typed enum LOAD of
    // an out-of-range value is UB (-fsanitize=enum), so read the raw bytes and
    // switch on the integer; an out-of-range value falls through to CONFIG_INVALID.
    int raw = 0;
    static_assert(sizeof(role) <= sizeof(raw), "role wider than int");
    std::memcpy(&raw, &role, sizeof(role));
    switch (raw) {
        case FIXPP_ROLE_INITIATOR:
            cfg->cfg.role = fixpp::session::session_role::initiator;
            return FIXPP_ERR_OK;
        case FIXPP_ROLE_ACCEPTOR:
            cfg->cfg.role = fixpp::session::session_role::acceptor;
            return FIXPP_ERR_OK;
        default:
            break;
    }
    return FIXPP_ERR_CAPI_CONFIG_INVALID;  // out-of-range cast (FFI bypass)
}

fixpp_error_t fixpp_session_config_set_heartbeat_seconds(fixpp_session_config_t* cfg, uint32_t n) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    cfg->cfg.heartbeat_interval = std::chrono::seconds{n};
    return FIXPP_ERR_OK;
}

fixpp_error_t fixpp_session_config_set_logon_timeout_ms(fixpp_session_config_t* cfg, uint32_t ms) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    // 093-inbound-frame-dispositions (data-model E-7): zero is refused here, as
    // Engine::register_session and Session::open() refuse it.
    if (ms == 0) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
    cfg->cfg.logon_timeout_ms = ms;
    return FIXPP_ERR_OK;
}

fixpp_error_t fixpp_session_config_set_security(fixpp_session_config_t* cfg,
                                                fixpp_security_kind kind, const char* cert,
                                                const char* key) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    // Full TLS wiring (cert_source + transport factory) is NOT plumbed in
    // Feature B: the frozen 2-arg setter carries no CA-bundle path, so mtls_ca
    // cannot establish — selecting TLS sets the kind but Session::open() fails
    // closed (no TLS factory). The functional v1.0 path is the plaintext
    // round-trip; full TLS-over-C-ABI is a v1.x setter refinement (L-050-x).
    (void)cert;
    (void)key;
    // Out-of-range value (FFI bypass): a typed enum LOAD of an out-of-range value
    // is UB (-fsanitize=enum), so read the raw bytes and switch on the integer;
    // out-of-range falls through to CONFIG_INVALID.
    int raw = 0;
    static_assert(sizeof(kind) <= sizeof(raw), "kind wider than int");
    std::memcpy(&raw, &kind, sizeof(kind));
    switch (raw) {
        case FIXPP_SECURITY_TLS:
            cfg->cfg.security_profile.k = fixpp::session::SecurityProfile::kind::mtls_ca;
            return FIXPP_ERR_OK;
        case FIXPP_SECURITY_INSECURE_PLAIN_TCP:
            // Loud opt-in enumerator: confine the -Wdeprecated suppression here
            // (043 D-9 selection-site friction is satisfied at the C consumer's
            // explicit FIXPP_SECURITY_INSECURE_PLAIN_TCP choice).
            // Portable `#elif defined` spelling: see is_insecure_plain_tcp() in
            // fixpp/session/security_profile.hpp.
            // NOLINTBEGIN(readability-use-concise-preprocessor-directives)
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
            // NOLINTEND(readability-use-concise-preprocessor-directives)
            cfg->cfg.security_profile.k = fixpp::session::SecurityProfile::kind::insecure_plain_tcp;
            // NOLINTBEGIN(readability-use-concise-preprocessor-directives)
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif
            // NOLINTEND(readability-use-concise-preprocessor-directives)
            return FIXPP_ERR_OK;
        default:
            break;
    }
    return FIXPP_ERR_CAPI_CONFIG_INVALID;  // out-of-range cast
}

fixpp_error_t fixpp_session_config_set_dictionary(fixpp_session_config_t* cfg, fixpp_dict_t* dict) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    fixpp_error_t err = FIXPP_ERR_OK;
    const fixpp_dict* const h = check_dict_handle(dict, &err);
    if (h == nullptr) {
        return err;
    }
    cfg->cfg.dictionary = h->dict;  // thin pass-through (creation is Feature C / L-050-1)
    return FIXPP_ERR_OK;
}

// 099-fixt-appl-version-validation (FR-016): the ApplVerID wire value, by the one parser. This
// profile's default is Unknown, so an empty value fails as an unparseable one does.
fixpp_error_t fixpp_session_config_set_default_appl_ver_id(fixpp_session_config_t* cfg,
                                                           const char* wire_value) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    if (wire_value == nullptr) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
    const auto parsed = fixpp::dict::resolve_application_version(
        fixpp::dict::version_profile{.session = fixpp::dict::session_version::Unknown,
                                     .default_appl = fixpp::dict::application_version::Unknown,
                                     .has_per_message_override = false,
                                     ._reserved = 0},
        wire_value);
    if (!parsed.has_value()) {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;
    }
    cfg->cfg.default_appl_ver_id = *parsed;
    return FIXPP_ERR_OK;
}

fixpp_error_t fixpp_session_config_set_validate_inbound_messages(fixpp_session_config_t* cfg,
                                                                 bool validate) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    cfg->cfg.validate_inbound_messages = validate;
    return FIXPP_ERR_OK;
}

fixpp_error_t fixpp_session_config_set_advance_on_unreadable_seqnum(fixpp_session_config_t* cfg,
                                                                    bool advance) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    cfg->cfg.advance_on_unreadable_seqnum = advance;
    return FIXPP_ERR_OK;
}

fixpp_error_t fixpp_session_config_set_reset_on_logon(fixpp_session_config_t* cfg,
                                                      bool reset_on_logon) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    cfg->cfg.reset_on_logon = reset_on_logon;
    return FIXPP_ERR_OK;
}

fixpp_error_t fixpp_session_config_set_reset_seqnum_policy(fixpp_session_config_t* cfg,
                                                           fixpp_reset_seqnum_policy kind) {
    if (cfg == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    // A C caller can pass an out-of-range value (FFI bypass). A typed enum LOAD of
    // an out-of-range value is UB (-fsanitize=enum), so read the raw bytes and
    // switch on the integer; an out-of-range value falls through to CONFIG_INVALID.
    int raw = 0;
    static_assert(sizeof(kind) <= sizeof(raw), "kind wider than int");
    std::memcpy(&raw, &kind, sizeof(kind));
    switch (raw) {
        case FIXPP_RESET_SEQNUM_BILATERAL_STRICT:
            cfg->cfg.reset_seqnum_policy_field =
                fixpp::session::reset_seqnum_policy::bilateral_strict;
            return FIXPP_ERR_OK;
        case FIXPP_RESET_SEQNUM_BILATERAL_LENIENT:
            cfg->cfg.reset_seqnum_policy_field =
                fixpp::session::reset_seqnum_policy::bilateral_lenient;
            return FIXPP_ERR_OK;
        case FIXPP_RESET_SEQNUM_UNILATERAL:
            cfg->cfg.reset_seqnum_policy_field = fixpp::session::reset_seqnum_policy::unilateral;
            return FIXPP_ERR_OK;
        default:
            break;
    }
    return FIXPP_ERR_CAPI_CONFIG_INVALID;  // out-of-range cast (FFI bypass)
}

fixpp_error_t fixpp_session_config_set_tcp_endpoint(fixpp_session_config_t* cfg, const char* host,
                                                    uint16_t port) {
    if (cfg == nullptr || host == nullptr) {
        return FIXPP_ERR_NULL_HANDLE;
    }
    if (host[0] == '\0') {
        return FIXPP_ERR_CAPI_CONFIG_INVALID;  // empty host (unusable)
    }
    // Steady-state thunk (spec.md FR-011): an escaping exception is an invariant
    // violation → fatal-log + abort, never translated.  Mirrors
    // fixpp_session_acceptor_bound_endpoint in session.cpp.
    try {
        // Mirror the L-050-5 seam (tests/capi/capi_loopback_support.hpp's `set_loopback_endpoint`),
        // now public: set the reconnect_endpoint so the engine's auto-derived plaintext factory can
        // connect (initiator) or bind (acceptor), and install the transport_send placeholder that
        // the accept loop rebinds to the live socket.
        cfg->cfg.reconnect_endpoint = fixpp::transport::Endpoint{host, port};
        cfg->cfg.transport_send = [](std::span<const std::byte>) {};
    } catch (...) {
        std::fputs(
            "fixpp C-ABI: fixpp_session_config_set_tcp_endpoint caught an escaping exception; "
            "aborting (steady-state invariant violation, FR-011)\n",
            stderr);
        std::abort();
    }
    return FIXPP_ERR_OK;
}

void fixpp_session_config_destroy(fixpp_session_config_t* cfg) {
    delete cfg;  // NOLINT(cppcoreguidelines-owning-memory) NULL-safe; never throws
}

}  // extern "C"
