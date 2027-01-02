// SPDX-License-Identifier: AGPL-3.0-or-later
//
// include/fixpp/session/session_config.hpp
//
// fixpp::session::SessionConfig — value-typed, FROZEN at Session::open
// ([arch §5.6] — close-and-reopen only; I-13). The executor and clock axes
// follow ONE uniform pattern:
//     resolved = override.value_or(engine_anchor)
// The dictionary has no engine anchor and is required on the session, with no
// fallback: `Session::open()` refuses a null one. This corrects 007's FR-016
// (099-fixt-appl-version-validation, FR-019, fixpp#651). EngineConfig::dictionaries
// answers versions other than the session dictionary's own, through the registry.
// Namespace-scoped threading_mode / lock_policy enums + the CLOSED, 2-value
// nested SessionConfig::backpressure_mode (drop_oldest UNREPRESENTABLE on the
// app/session message path — [const §XV.15] / [2d §6.4] / I-14). The frozen
// field implementers switch on is SessionConfig::app_backpressure.
// [2d §4.5]. Realizes specs/007-threading-clock/contracts/session_config.hpp.
//
// NO close_timeout field (D-9): the close-timeout VALUE lives in the
// session-module Phase-4 spec (005), not 2d's frozen config shape; 2d wires
// only the timeout mechanism ([2d §4.7] / [2d §6.7]'s cancellation_propagation_timeout notes).
//
// 104-sequence-reset-fidelity supersedes 024 contracts/reset-knobs.md C3.1's "in either
// direction" for reset_on_logout by name (contract RR-1 and RR-2; B-104-1), and removes
// reset_on_logout's term from close()'s teardown reset (contract RR-2 item 4): the two
// knobs' comments below.
#pragma once

#include <asio/any_io_executor.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fixpp/core/detail/asio_recycler_config.hpp>
#include <fixpp/core/trace_context.hpp>
#include <fixpp/session/compid_authorization_policy.hpp>  // value-typed member ⇒ complete type (013 T011)
#include <fixpp/session/message_store_factory.hpp>  // shared_ptr member ⇒ complete type (FR-001a)
#include <fixpp/session/security_profile.hpp>       // value-typed member ⇒ complete type
#include <fixpp/session/session_types.hpp>  // 070: session_posture/msg_direction/supported_msg_type (shared w/ admin_messages.hpp)
#include <fixpp/tap/tap_consumer.hpp>  // value-typed member ⇒ complete type
#include <functional>
#include <memory>
#include <memory_resource>
#include <optional>
#include <span>
#include <string>
#include <type_traits>

namespace fixpp::core {
class Clock;
}
namespace fixpp::dict {
class Dictionary;
class dictionary_snapshot;  // fixpp#215 item 1 (Option C) — shared_ptr member ⇒ fwd-decl suffices
}  // namespace fixpp::dict
namespace fixpp::tls {
class cert_source;
}
namespace fixpp::log {
class Logger;  // 017 T012: logger_override field ([2d §4.5]; replaces log_sink_override)
}
namespace fixpp::otel {
class TracerProvider;  // 017 T012: tracer_override field ([2d §4.5])
}
// Endpoint is a value type used by reconnect_endpoint field; needs full def.
// [const §XV.9] check: endpoint.hpp only includes <cstdint>/<string>/<utility>
// — no shared_mutex or awaitable chains. Safe to include here.
#include <fixpp/transport/endpoint.hpp>
// ReconnectPolicy is an optional value-typed member (016 T008) ⇒ needs the
// complete type. [const §XV.9] check: reconnect_policy.hpp includes only
// <chrono>/<cstdint>/<memory_resource>/<vector> — no shared_mutex / awaitable.
#include <fixpp/transport/reconnect_policy.hpp>
// 026 T003 — fix_time_precision for sending_time_precision field below.
// [const §XV.9] verified safe in Gate A (New-5): fix_time.hpp is mutex-free
// chrono; it pulls no std::mutex into the session.hpp awaitable closure.
#include <fixpp/core/fix_time.hpp>
// 033 T003 — application_version enum for default_appl_ver_id field (E3).
// [const §XV.9] verified safe: version_profile.hpp includes only <cstdint>,
// <string_view>, <type_traits>, <fixpp/core/error.hpp> — no std::mutex.
#include <fixpp/dict/version_profile.hpp>

namespace fixpp::transport {
class TransportFactory;  // [2d §4.5] forward decl per [2h App D §D.2] sign-off; the actual
                         // SessionConfig::transport_factory_override field wiring lands in
                         // the post-012 session-Phase-4 spec (this is reachability only).
}

namespace fixpp::session {

enum class RejectPolicy : std::uint8_t;  // owned by 005; declared for the field

// FR-017 / D-6 / Clarifications Q1=A — per-session ResetSeqNumFlag(141)=Y
// policy. Default = bilateral_lenient (feature 103, specs/103-resend-logon-reset-fidelity/
// data-model "Reset policy"; FR-001), the policy table:
//   - bilateral_lenient (default) — the initiator sends 141=Y when a reset setting is on
//                         and both numbers are 1; it accepts an acknowledgement without
//                         141=Y; an acceptor accepts a Logon without 141=Y and mirrors a
//                         141=Y Logon.
//   - bilateral_strict  — the initiator always sends 141=Y, after a durable reset of both
//                         numbers to 1 (34=1); an acknowledgement without 141=Y is refused
//                         (session_seqnum_reset_mismatch); an acceptor refuses a Logon
//                         without 141=Y with a Logout and Text, before the sequence check,
//                         and mirrors a 141=Y Logon.
//   - unilateral        — the initiator as lenient; an acceptor accepts a Logon without
//                         141=Y and does not mirror a 141=Y Logon.
// Under every policy a Logon fixpp sends with 141=Y carries 34=1 and both stored numbers
// are 1 when it is built (FR-002).
// Per-session granularity (not engine-wide) so multi-tenant acceptors can pair
// counterparties running different engines. [data-model §E-4]
enum class reset_seqnum_policy : std::uint8_t {
    bilateral_strict = 0,
    bilateral_lenient = 1,
    unilateral = 2,
};

enum class threading_mode : std::uint8_t {
    per_session_strand = 0,  // default — make_strand wrap; callbacks serialised
    direct_executor = 1,     // expert opt-out — needs already_serialized_executor
};

enum class lock_policy : std::uint8_t {
    mutex = 0,  // default
    spin = 1,   // opt-in; store-write path always mutex ([const §XI.5])
};

// Selects the role for a Session at construction time; drives Session::open()
// initial-state choice (specs/009-session-fsm-finalize/contracts/session_role.hpp).
// - initiator: open() sets fsm_state_ = LogonSent + emits initial Logon.
// - acceptor:  open() sets fsm_state_ = NotConnected + waits for peer Logon.
enum class session_role : std::uint8_t {
    initiator = 0,
    acceptor = 1,
};

// 070-fix44-closeout — session_posture / msg_direction / supported_msg_type are
// defined in the light shared header fixpp/session/session_types.hpp (included at
// the TOP of this file, outside the namespace) so admin_messages.hpp can obtain the
// COMPLETE supported_msg_type for its logon_advertise_options `std::span` member
// (MSVC's std::span rejects span<incomplete-type> with C2036). [data-model E1/E3]

// Portable "closed enum" attribute (no-op where unsupported). Placed after
// the enum name per the Clang spelling; a static_assert at every switch site
// (T048) enumerates exactly the 2 values and a runtime out-of-range cast is
// rejected with error::invalid_session_config (seam 13).
#if defined(__clang__) && defined(__has_attribute)
#if __has_attribute(enum_extensibility)
#define FIXPP_ENUM_CLOSED __attribute__((enum_extensibility(closed)))
#endif
#endif
#ifndef FIXPP_ENUM_CLOSED
#define FIXPP_ENUM_CLOSED
#endif

// Compile-time exhaustiveness guard for switch sites over backpressure_mode.
// Place FIXPP_ASSERT_BACKPRESSURE_SWITCH_EXHAUSTIVE(T) immediately before any
// switch(backpressure_mode), enumeration BLOCK_VAL and DISCONNECT_VAL below.
// The static_assert fires if the underlying integer range of T ever grows
// beyond the 2 legal values (block=0, disconnect_and_recover=1). Dropping
// drop_oldest from the enum is intentional per [const §XV.15] / [2d §6.4] /
// I-14; this macro is the compile-time enforcement companion.
//
// Usage pattern (at every switch site):
//   FIXPP_ASSERT_BACKPRESSURE_SWITCH_EXHAUSTIVE(SessionConfig::backpressure_mode);
//   switch (cfg.app_backpressure) {
//       case SessionConfig::backpressure_mode::block:              ...
//       case SessionConfig::backpressure_mode::disconnect_and_recover: ...
//   }
#define FIXPP_ASSERT_BACKPRESSURE_SWITCH_EXHAUSTIVE(T)                                   \
    static_assert(static_cast<std::uint8_t>(T::block) == 0 &&                            \
                      static_cast<std::uint8_t>(T::disconnect_and_recover) == 1,         \
                  "backpressure_mode must be closed: exactly {block=0, "                 \
                  "disconnect_and_recover=1}. drop_oldest is BANNED on the app/session " \
                  "path ([const §XV.15] / [2d §6.4] / I-14). Extend this list if "       \
                  "the enum changes and update ALL switch sites.")

// Value-typed; FROZEN at Session::open ([arch §5.6] — close-and-reopen only).
struct SessionConfig {
    enum class FIXPP_ENUM_CLOSED backpressure_mode : std::uint8_t {
        block = 0,                   // push back to producer (default)
        disconnect_and_recover = 1,  // terminate session; ResendRequest on reconnect
    };

    std::optional<asio::any_io_executor> executor_override;
    threading_mode mode = threading_mode::per_session_strand;
    lock_policy locks = lock_policy::mutex;
    bool already_serialized_executor = false;            // MUST be true when mode==direct_executor
    std::shared_ptr<fixpp::core::Clock> clock_override;  // null → EngineConfig::clock

    // Precondition (Session::open, fixpp#452 / FR-012/FR-013): none of these
    // three may contain a byte < 0x20 (incl. SOH \x01) or '=' (0x3D) — the
    // fixpp::session::contains_forbidden_config_byte floor
    // (config_byte_floor.hpp). open() rejects with
    // core::error::invalid_session_config before any emission.
    std::string sender_comp_id;  // identity owned by 005
    std::string target_comp_id;
    std::string begin_string;

    session_role role = session_role::initiator;  // FR-004; default preserves 005 behavior

    std::shared_ptr<MessageStoreFactory>
        store_factory;  // FR-001a — shared ownership (was unique_ptr pre-010); stateless factory
                        // may be shared across Sessions, each calling make() to mint its own
                        // MessageStore (per-Session uniqueness invariant preserved)
    std::shared_ptr<fixpp::tls::cert_source> cert_source;
    fixpp::session::SecurityProfile
        security_profile;  // no-implicit-default (N-P2-3); kind::unset → Session::open() rejects
                           // (FR-018; lives in `session` per architecture.md's SecurityProfile enum
                           // row)

    std::shared_ptr<const fixpp::dict::Dictionary> dictionary;  // required

    // fixpp#215 item 1 (Option C, `.specify/215-dictionary-view.md` §3/§5a) —
    // OPTIONAL pre-built snapshot of `dictionary`.
    //
    // `Dictionary::as_table_view()` has no cache: every call is a full walk of
    // every message, group and field, and since 083 it also builds the
    // per-context delimiter store. A caller that has ALREADY paid for that walk
    // can hand the result over here instead of making `Session::open()` walk the
    // same Dictionary a second time. Null (the default) → `open()` builds its
    // own, exactly as before; every existing producer of a SessionConfig is
    // unaffected.
    //
    // The C-ABI is the only producer today: `fixpp_session_open` needs its own
    // `fixpp_session::tv_` for the outbound commit path, so it mints ONE
    // snapshot via `fixpp::dict::make_dictionary_snapshot` and passes it here.
    //
    // PROVENANCE: `open()` rejects (fail-closed, `error::invalid_session_config`)
    // when `dict_snapshot->source()` is not pointer-identical to `dictionary`
    // above — see `Session::open()`. Unlike the retired `dictionary_view`
    // field, a mismatched pair is now detected rather than silently driving the
    // wrong grammar. `make_dictionary_snapshot` is the sole minter of a
    // snapshot; the type cannot be copied, moved, or value-constructed, so the
    // only way to seat a view here is to derive it from `dictionary` through
    // that factory.
    std::shared_ptr<const fixpp::dict::dictionary_snapshot>
        dict_snapshot;  // null → open() builds one

    std::optional<std::chrono::seconds> heartbeat_interval;  // value owned by 005
    // 105 (FR-010 to FR-012; research D6), superseding 005 research D-8's 1 × HeartBtInt: the
    // inbound silence after which the liveness loop sends a TestRequest; the session gives up
    // after more than twice that inbound silence with the TestRequest unanswered.
    // Unset: 1.2 × HeartBtInt. A set value of zero or below is refused by Session::open() and
    // Engine::register_session (invalid_session_config); there is no upper bound.
    std::optional<std::chrono::milliseconds> test_request_threshold;  // value owned by 005
    std::optional<std::chrono::milliseconds> sending_time_threshold;  // value owned by 005
    RejectPolicy reject_policy{};                                     // owned by 005

    std::pmr::memory_resource* message_arena = nullptr;  // null → engine default
    // 093-inbound-frame-dispositions (data-model E-2, contract C-7 row 15): open()
    // allocates the read pump's carry from framer_carry_arena (null → new_delete), L plus
    // one read plus a container proxy's slack, and the per-session parse buffer B(L) from
    // the session arena (session_arena, else the engine's default_session_resource, else
    // the default resource). A failure is an open() error (out_of_memory).
    std::pmr::memory_resource* framer_carry_arena = nullptr;  // owned by 2b; recorded here
    std::pmr::memory_resource* session_arena = nullptr;

    fixpp::otel::trace_context initial_trace_context{};  // value-typed (C-P2-4)

    // 017 T012 — per-session logger override (engine-anchor + session-override
    // per [2d §4.5]). null → Engine resolves its own EngineConfig::logger.
    // Replaces the former log_sink_override (a single Sink); logger_override
    // supplies a whole Logger instance so the session can enqueue records to
    // a custom ring. [2k §4.5 / contracts/adjacent-amendments.md item 3/4]
    std::shared_ptr<fixpp::log::Logger> logger_override;  // null → engine default

    // 017 T012 — per-session tracer override. null → Engine resolves its own
    // EngineConfig::tracer. meter_override intentionally omitted — metrics are
    // engine-scoped (anchor §4.8). [2k / contracts/adjacent-amendments.md item 3]
    std::shared_ptr<fixpp::otel::TracerProvider> tracer_override;  // null → engine default

    fixpp::tap::TapConsumer tap_consumer;  // default = no tap

    backpressure_mode app_backpressure = backpressure_mode::block;

    // Out-of-band test/transport sink (US4 / T046 / seam #11).
    // Called with the committed outbound frame span AFTER store(outbound)
    // completes (durable-before-transmit, I-3). If null, outbound frames are
    // silently dropped (mirrors today's "no transport" state for earlier phases).
    // The 2d::TransportFactory replaces this in the transport/ feature (deferred).
    // NO std::mutex — must only be called from the session executor strand.
    // ([const §XV.9] grep gate: this field is a std::function, not std::mutex.)
    std::function<void(std::span<const std::byte>)> transport_send;

    // ── 013-session-reconnect-binding extensions (4 new fields) [data-model §E-4] ──

    // FR-017 / Clarifications Q1=A — per-session ResetSeqNumFlag policy.
    // Default bilateral_lenient (feature 103, FR-001; the policy table is at the enum
    // above). bilateral_lenient: a restarted initiator logs on at its stored numbers with
    // no 141=Y unless a reset setting is on and both numbers are 1; it accepts an
    // acknowledgement without 141=Y. bilateral_strict: every Logon resets both numbers
    // durably to 1 and carries 141=Y; a peer Logon or acknowledgement without 141=Y is
    // refused with session_seqnum_reset_mismatch(116). unilateral: as lenient, and an
    // acceptor does not mirror 141=Y. [FIX-SL §4.1.1; 103 data-model "Reset policy"]
    reset_seqnum_policy reset_seqnum_policy_field{reset_seqnum_policy::bilateral_lenient};

    // ── 024-reset-refresh-on-logon (S-017) — lifecycle reset knobs ──────────
    //
    // Three additive bool knobs that trigger a durable seqnum reset to {1,1}
    // at the corresponding session lifecycle event.  All default false =
    // QuickFIX-compatible no-op; default-off is an EXPLICIT per-field default,
    // not an implicit-zero ([const §XII.5]).  The QuickFIX cfg-key spellings
    // (ResetOnLogon / ResetOnLogout / ResetOnDisconnect) inform naming so a
    // future cfg_loader mapping is 1:1, but the loader is NOT extended in this
    // slice (C1.2).  ABI note: adding three bool members changes SessionConfig
    // struct layout → a normal source rebuild is required (no C-ABI surface;
    // SessionConfig is a C++-only value type).
    //
    // reset_on_logon  (QuickFIX: ResetOnLogon)
    //   Initiator: reset seqnums to {1,1} before building the outbound Logon;
    //   the Logon then carries ResetSeqNumFlag(141)=Y (OR-of-three predicate).
    //   Acceptor: reset before check_inbound so a fresh peer 34=1 is admitted
    //   even when local next-expected > 1.
    // [data-model §"Additive config fields"; C1.1; research D5]
    bool reset_on_logon = false;

    // refresh_on_logon  (QuickFIX: RefreshOnLogon)
    //   When true AND policy != bilateral_strict AND store_is_persistent:
    //   re-read BOTH seqnum counters from the persistent store at EACH logon
    //   (including reconnect), overwriting the in-memory manager unconditionally
    //   (store-wins, up or down).  Primary use: standby session that inherits a
    //   primary's store and must adopt the primary's counters on every reconnect.
    //   Default false (no-op; byte-identical to 029 one-shot behaviour).
    //   Suppressed under bilateral_strict (C3.3): under strict the Logon always resets,
    //   so a refresh has nothing to set (feature 103, research D2.2).
    //   No-op when the store is non-persistent (INV-RoL-2 / FR-005).
    // [025 data-model C1/C2/C3/C4; contracts/refresh-knob.md C1]
    bool refresh_on_logon = false;

    // reset_on_logout  (QuickFIX: ResetOnLogout)
    //   Reset seqnums to {1,1} when a Logout RECEIVED from the peer reaches its
    //   arm's reset point: after the reply when one is owed and after
    //   Disconnected is recorded, before the transport closes (contract RR-3).
    //   A Logout fixpp sends, answered or not, makes no reset of its own: a
    //   graceful close resets only when the peer's Logout is received.  Does
    //   NOT fire on an abnormal disconnect with no Logout (that is
    //   reset_on_disconnect).
    //   104-sequence-reset-fidelity (FR-001, FR-002; contract RR-1, RR-2;
    //   B-104-1) supersedes 024 C3.1's "in either direction" by name.
    // [data-model §"Additive config fields"; C1.1; C3.1; research D5]
    bool reset_on_logout = false;

    // reset_on_disconnect  (QuickFIX: ResetOnDisconnect)
    //   Reset seqnums to {1,1} on ANY transport disconnect/teardown, including
    //   an abnormal connection drop (no Logout exchanged): close()'s teardown
    //   reset, on a graceful close, a terminal one, or a raw read-pump EOF or
    //   transport error.  It is close()'s only teardown-reset term:
    //   104-sequence-reset-fidelity (contract RR-2 item 4) removes
    //   reset_on_logout's term, so with both knobs set a received Logout resets
    //   at its reset point and the teardown resets again (contract RT-5).
    // [data-model §"Additive config fields"; C1.1; C4.1; research D5]
    bool reset_on_disconnect = false;

    // FR-008 / Clarifications Q5=A — initiator-graceful Logout disconnect
    // timeout in milliseconds. Default 2000 ms (matches QuickFIX/J
    // SessionState.logoutTimeoutMs=2000L). 0 reaches the session: TOML's mapper
    // accepts any uint32, and the C ABI has no setter for this field (re-derive:
    // `command grep -rn logout_disconnect include/fix/c_api`). What 0 means at each
    // use (103; FR-006, FR-010): close(graceful)'s grace is 0, as
    // before 103; drive_reconnect's drain, when it has to wait, force-closes the old
    // transport at once; a too-high Logout is acknowledged at once, with no
    // ResendRequest.
    // On a FileStore session the timeout does not bound a graceful close while the
    // Logout's write job is in the file executor: a cancellation does not take a job
    // out of an executor, so the close completes only after the file executor has run
    // that write (L-563-7; fixpp#598).
    std::uint32_t logout_disconnect_timeout_ms{2000};

    // 093-inbound-frame-dispositions (FR-006; contract C-4; data-model E-7): the
    // establishment timeout T, in milliseconds. One absolute deadline per connection, on
    // EngineConfig::clock (SessionConfig::clock_override does not move it), from accept on
    // the acceptor and from the return of drive_reconnect() on the initiator, until the
    // session first reaches Active. On expiry the connection is closed, with
    // session_event_establishment_timeout and a log record once a Session exists.
    // Zero is refused with invalid_session_config by Engine::register_session and by
    // Session::open().
    std::uint32_t logon_timeout_ms{10000};

    /// 106-logon-guards-write-bounds (contract C-4.1, C-4.2; data-model E-7): an opt-in limit,
    /// in milliseconds, on every write the session makes on its live transport except a
    /// Logout's: an application send, a Heartbeat, a TestRequest, a Reject, each frame of a
    /// resend answer, a Logon or reply Logon, a SequenceReset and a ResendRequest. The clock
    /// starts when the write is handed to the transport; the wait at the session's write gate
    /// does not count. A write that has not completed within the limit ends the session
    /// (contract C-4.3). 0, the default, is off. Any uint32 is accepted. There is no C setter:
    /// a C session always runs with the limit off. TOML: the session scalar `write_timeout_ms`.
    std::uint32_t write_timeout_ms{0};

    /// 108-inbound-refusal-reasons (contract C-7; fixpp#734): opt-in by counterparty agreement.
    /// When true, every too-low Logout ("MsgSeqNum too low, expecting X but received Y") a
    /// FIXT.1.1 session writes carries SessionStatus(1409)=9 next to its Text. Any other Logout
    /// and any other BeginString carry none. Off by default, because a counterparty whose FIXT11
    /// dictionary enumerates 1409 as 0 to 8, as QuickFIX C++'s and QuickFIX/J's do, Rejects such a
    /// Logout. There is no C setter: a C session always runs with the option off. TOML: the
    /// session scalar `session_status_on_too_low_logout`.
    bool session_status_on_too_low_logout{false};

    /// 109-active-refusal-endings (FR-004, FR-017; contract C-2, C-8.1; fixpp#752): what an Active
    /// session does with the expected inbound number when it Rejects a message whose
    /// MsgSeqNum(34) is empty or not a number. True, the default: the number advances by one,
    /// before the Reject is written, when the message can be the expected one. Usually
    /// that is a live message when nothing the peer has to resend is still to come, and one with
    /// PossDupFlag(43)=Y when something is. With validate_sequence_numbers off, every such message
    /// without PossDupFlag(43)=Y advances the number. The session then does not ask again on this
    /// connection for the number it passed, so the application can miss a message. B-109-2 in
    /// spec/behaviors-and-limitations.md has the exact rule, the cases in which this passes over a
    /// message, and when to choose false. The head of its section 109 says which MsgSeqNum(34)
    /// counts when a message has more than one.
    /// False: the number is kept. With validate_sequence_numbers on, a later message above it can
    /// open a gap, and the session then asks the counterparty to send again from the expected
    /// number on. With it off nothing asks for it on this connection. A Logout, a SequenceReset
    /// and a Logon never advance it this way.
    /// TOML: the session scalar `advance_on_unreadable_seqnum`.
    bool advance_on_unreadable_seqnum{true};

    // FR-023 / Clarifications Q3=A — operator-supplied allow-list of
    // {principal → {compid_set}} bindings. Default-constructed = empty
    // allow-list = default-deny (rejects ALL Logons). Operator MUST enumerate
    // bindings before opening any session. COPY-CONSTRUCTIBLE per [data-model §E-3]
    // + 010 W-5 (CompIdAuthorizationPolicy pimpl supports copy). [data-model §E-4]
    CompIdAuthorizationPolicy compid_authorization_policy;

    // FR-030 / 2h Appendix D §D.2 reservation — operator-supplied per-session
    // transport factory override. Default nullptr => engine substitutes
    // EngineConfig::default_transport_factory at Session::open-time per:
    //   resolved_factory = transport_factory_override.value_or(
    //                          EngineConfig::default_transport_factory).
    // OWNERSHIP TYPE: std::shared_ptr<TransportFactory> (NOT unique_ptr) per
    // 010 FR-001a precedent — unique_ptr would break the
    // static_assert(std::is_copy_constructible_v<SessionConfig>) invariant
    // below. The "no factory shared across Sessions" invariant is preserved
    // via a Session::open-time hygiene assertion (Phase 3 T030) checking
    // use_count()==1. The shared_ptr type is for SessionConfig COPY SEMANTICS
    // ONLY; cross-Session sharing is FORBIDDEN. [2h Appendix D §D.1+§D.2]
    std::shared_ptr<fixpp::transport::TransportFactory> transport_factory_override;

    // 014 T009 — peer endpoint for initiator reconnect attempts.
    // Set by the operator at SessionConfig-build time; consumed by
    // Session::open() which calls reconnect_fsm_.set_reconnect_endpoint().
    // Default-constructed Endpoint (empty host, port=0) means "not configured".
    // [data-model §E-1 step 5 — async_connect(ep)]
    fixpp::transport::Endpoint reconnect_endpoint;

    // 016 T008 — per-session initiator reconnect backoff policy. nullopt ⇒ the
    // Session resolves ReconnectPolicy::defaults_quickfix_compat() at construction
    // (single 30 s interval, unbounded), discharging the 015 down-peer L2
    // carry-forward: the prior hard-coded empty ReconnectPolicy{} had a 0-backoff
    // schedule (delay_for_attempt == 0) ⇒ ~100% CPU busy-spin on repeated connect
    // failure. Operators set a finite max_attempts policy to bound reconnect (the
    // FSM then surfaces transport_reconnect_limit_exceeded at the cap). Optional
    // (no-implicit-default, [const §XII.5]); value-typed ⇒ keeps SessionConfig
    // copy-constructible. [FR-004; data-model §E-1 reconnect_policy]
    std::optional<fixpp::transport::ReconnectPolicy> reconnect_policy;

    // 015 T016(d) — engine-managed lazy-connect discriminator (connect-then-Logon).
    // Set ONLY by the Engine's run_connect_loop for initiator sessions it drives.
    // When true, Session::open()'s initiator arm is a NO-OP (no LogonSent
    // transition, no Logon emission) — exactly like the acceptor arm — because
    // there is no live transport yet. The connect loop then calls
    // Session::drive_reconnect(), whose install_reconnected_transport rebinds
    // transport_send_ and re-enters LogonSent, after which the initial Logon is
    // emitted POST-connect over the now-live sink (FR-003 / E-1a / Clarifications
    // 2026-05-31; grounded in QuickFIX-cpp setResponder→generateLogon + Fix8
    // connect→send(generate_logon)). DEFAULT false preserves the 013/014
    // per-session-direct model where open() emits the Logon at open.
    bool engine_managed = false;

    // 023 T009 — engine-only strand adoption seam (D3-B / E-3 / INV-3a).
    // When set by Engine::start(), Session::open() calls the adopt_strand_t
    // overload of make_session_executor, storing this executor DIRECTLY with
    // strand_wrapped=true instead of re-wrapping via make_strand (D1 anti-pattern).
    //
    // MUST NOT be set by non-engine callers. The ordinary user per_session_strand
    // path is BYTE-UNCHANGED: open() only uses this field when it is non-empty.
    // Default: nullopt (ordinary path; make_session_executor wraps with make_strand).
    //
    // Type: asio::any_io_executor (type-erased) so session_config.hpp need not
    // include <asio/strand.hpp>; the engine passes asio::any_io_executor{strand}.
    // Copy-constructible: asio::any_io_executor satisfies std::is_copy_constructible.
    std::optional<asio::any_io_executor> engine_adopt_strand;

    // 021 FR-010 / data-model §2 — inbound validated too-low possible-duplicate
    // APPLICATION-message disposition. When false (default, QFJ-parity), a
    // tolerated too-low app duplicate is dropped (no Application::fromApp call);
    // when true (QuickFIX-cpp parity), it is redelivered to fromApp (the replayed
    // frame carries 43=Y, so the callback sees it flagged possible-duplicate).
    // ADMINISTRATIVE duplicates are ALWAYS ignored regardless of this knob.
    // Neither setting advances the inbound seqnum or disconnects. This is a
    // protocol duplicate-discard (the message was already processed once;
    // MsgSeqNum < expected proves it) — NOT a [const §XV.15] backpressure drop.
    // Additive, default-valued public-header field ⇒ no ABI/behavior break.
    bool redeliver_poss_dup = false;

    // 022 FR-006 / D1 — send-path AllowPosDup knob (QuickFIX-J
    // SETTING_ALLOW_POS_DUP_MESSAGES parity, exact key spelling for 008
    // cfg_loader translation). When false (DEFAULT, matches both QFcpp
    // unconditional-strip and QFJ default), a plain Session::send STRIPS any
    // caller-supplied PossDupFlag(43) and OrigSendingTime(122) from the opaque
    // app payload before framing. When true, they are RETAINED verbatim (QFJ
    // sendRaw-as-is) — operator opt-in for callers that manage their own
    // duplicate flags. The automatic resend/retransmission path
    // (build_replay_frame) always re-adds 43=Y+122 regardless of this knob
    // (FR-007 — structurally independent; build_replay_frame never calls
    // send_impl). No C-ABI surface or error-slot change; additive C++ config
    // field ⇒ struct-layout change requiring a normal source rebuild;
    // default-strip is an intentional default wire-behavior change for plain
    // sends containing caller-supplied 43/122 (matching QF defaults).
    bool allow_pos_dup = false;

    // 026 T003 / data-model E4 — precision used to stamp newly-stamped outbound
    // SendingTime(52) only.  OrigSendingTime(122) on resend is the stored
    // original 52 preserved verbatim — never re-stamped at this precision
    // (I-NST-4; build_replay_frame byte-copies the stored 52 into 122).
    // Default millis ⇒ FIX 4.x parity = byte-identical no-op (FR-003/SC-002,
    // I-NST-1); nanos/micros/seconds are opt-in.
    // No-implicit-default: millis is an EXPLICIT per-field default
    // ([const §XII.5]).  ABI note: adding this field changes SessionConfig
    // struct layout → a normal source rebuild is required (no C-ABI surface;
    // SessionConfig is a C++-only value type).
    fixpp::core::fix_time_precision sending_time_precision =
        fixpp::core::fix_time_precision::millis;

    // 027 T003 / data-model E1 — enable NextExpectedMsgSeqNum(789) fast session
    // resume. Single knob controlling BOTH emitting our 789 in the outbound Logon
    // AND honoring a peer's inbound 789 (research D-2):
    //   emit: build_logon appends 789=<next_inbound_unsafe()> after the 141 block;
    //   honor: on inbound Logon carrying 789=X, proactively resend [X, N-1] via
    //          replay_outbound_range_() (eliminates the ResendRequest round-trip).
    // Default false = QuickFIX-compatible no-op; default-off is an EXPLICIT
    // per-field default ([const §XII.5]; parity with QFcpp m_sendNextExpectedMsgSeqNum
    // default false and QFJ enableNextExpectedMsgSeqNum default false).
    // ABI note: additive bool field changes SessionConfig struct layout → a normal
    // source rebuild is required (no C-ABI surface; SessionConfig is C++-only).
    // No new include: primitive bool, §XV.9 N/A (data-model E1).
    bool enable_next_expected_msg_seq_num = false;

    // 028 T003 / data-model E1 / contract C1 — steady-state inbound CompID
    // validation knob (QuickFIX: CheckCompID, default Y). Default true = strict
    // = current behaviour: SenderCompID(49)/TargetCompID(56) of every post-Logon
    // inbound message must match cfg.target_comp_id/cfg.sender_comp_id; mismatch
    // disconnects. false = QuickFIX-compat relaxation: steady-state CompID check
    // is skipped (Logon-establishment CompID check and BeginString(8) check remain
    // strict; 013 compid_authorization_policy allow-list also remains strict).
    // Note inverted polarity vs 021/022/024/026/027 knobs (those default false;
    // this defaults true because strict is the safe baseline and the relaxation
    // is the opt-in). No new include: primitive bool, §XV.9 N/A (data-model E1).
    bool check_comp_id = true;

    // 028 T003 / data-model E1 / contract C2 — inbound sequence-number
    // validation knob (QuickFIX: ValidateSequenceNumbers, default Y). Default
    // true = strict = current behaviour: too-high triggers ResendRequest +
    // AwaitingResend; too-low disconnects. false = QuickFIX-compat relaxation:
    // out-of-order frames (too-high or too-low) are delivered without advancing
    // the counter; no ResendRequest emitted; session stays Active. A
    // MsgSeqNum(34) that is missing, 0 or unreadable (B-109-1), a second Logon
    // (B-109-3) and a Logout have their own answers instead. The
    // too-low-Heartbeat(35=0) silent-drop, PossDup(43) path, and
    // Logon-time sequence checks remain strict. Note inverted polarity vs
    // 021/022/024/026/027 knobs (those default false; this defaults true).
    // No new include: primitive bool, §XV.9 N/A (data-model E1).
    bool validate_sequence_numbers = true;

    // 041 T002 / data-model E1 / contract C-5 — opt-in dictionary-driven inbound
    // message validation (FR-001). Default false = disabled = byte-identical
    // prior-release behaviour (FR-002/FR-009), but for a FIXT session's frame,
    // which its route's table scans and parses either way (099, FR-011). true =
    // enable: every inbound message in the processing states (NotConnected/LogonSent/
    // LogonReceived/Active) is validated before the seqnum gate (QuickFIX parity):
    // against cfg.dictionary, or on a FIXT session against the dictionary of the frame's
    // route (099-fixt-appl-version-validation, data-model E-7), where an establishment
    // arm refuses an application frame unvalidated. Requires dictionary != nullptr —
    // register_session rejects validate_inbound_messages=true + null dictionary with
    // invalid_session_config (C-5 fail-closed / FR-011). Note opposite polarity
    // vs validate_sequence_numbers (that defaults true, this defaults false —
    // this adds a new strictness rather than relaxing an existing one).
    // No new include: primitive bool, §XV.9 N/A (data-model E-1).
    bool validate_inbound_messages = false;

    // ── 033 T003 / data-model E3 — FIXT.1.1 / FIX 5.0 SP2 config extensions ──
    //
    // default_appl_ver_id: the default application version this side advertises in
    //   DefaultApplVerID(1137) on every outbound FIXT.1.1 Logon (initiator + acceptor
    //   reply). REQUIRED when begin_string=="FIXT.1.1"; unset => FIX.4.x path (byte-
    //   identical, INV-FIXT-1 / SC-002). Type: dict::application_version enum (NOT a
    //   raw wire string) — prevents "1137" index-reuse bugs (version_profile.hpp's wire↔C++ mapping
    //   table). An Unknown or missing value with begin_string=="FIXT.1.1" fails before Logon. [033
    //   data-model.md E3; research R2/R3; FR-001/FR-003]
    std::optional<fixpp::dict::application_version> default_appl_ver_id;

    // username / password: optional FIX Logon credentials emitted as
    //   Username(553) / Password(554) in the outbound Logon when set.
    //   Parsed and surfaced inbound (E5 / FR-008a). The Password of an outbound
    //   Logon is masked in the message store (034), and `logon_credentials`'s
    //   operator<< prints it as `***` (INV-FIXT-4 / FR-011). Validation of inbound credentials is deferred to a
    //   future config-gated feature (Clarify 2026-06-12 FR-008a); these fields
    //   cover the parse+surface slice only.
    //   [033 data-model.md E3; FR-008a; INV-FIXT-4]
    std::optional<std::string> username;
    std::optional<std::string> password;

    // ── 070-fix44-closeout S-029 / data-model E1 — local test/production posture ──
    // posture: enables TestMessageIndicator(464) mismatch enforcement on the Logon
    //   handshake. `nullopt` (default) ⇒ enforcement DISABLED — no new rejection path
    //   fires and no 464 is advertised (byte/disposition-identical baseline, FR-012).
    //   `production` ⇒ refuse an inbound Logon marked test (464=Y); advertise nothing.
    //   `test` ⇒ refuse an inbound Logon marked production (464=N or absent); advertise
    //   464=Y on our outbound Logon. Symmetric rule (research.md D-A):
    //     mismatch := (posture==production && peer_is_test) ||
    //                 (posture==test && !peer_is_test),   peer_is_test := (464=="Y").
    //   A non-empty 464 value ∉ {Y,N} is malformed → refused (explicit value check,
    //   before the posture comparison; 464 is BOOLEAN domain {Y,N} in FIX44.xml).
    //   No new include: session_posture is defined above at namespace scope;
    //   std::optional already used (§XV.9 N/A). [FR-001/FR-002/FR-003]
    std::optional<session_posture> posture;

    // ── 070-fix44-closeout S-030 / data-model E2 — negotiated MaxMessageSize(383) ──
    // advertised_max_message_size: when set, the engine advertises MaxMessageSize(383)
    //   =<value> on its outbound Logon, and the value is the session's inbound limit L.
    //   `nullopt` (default) ⇒ no 383 emitted, and L is 65536. No new include:
    //   std::optional already used. [FR-004/FR-005/FR-006/FR-007]
    //   093-inbound-frame-dispositions (FR-010, FR-013; plan OD-2, OD-3) supersedes 070's
    //   Active-only disconnect and its pre-establishment exemption: a frame over L is
    //   refused at framing in every state and closes the session (the acceptor's first
    //   frame closes the connection), and Engine::register_session and Session::open()
    //   refuse a value below 4096 or above 262144 (invalid_session_config).
    std::optional<std::uint32_t> advertised_max_message_size;

    // ── 070-fix44-closeout S-037 / data-model E3 — advertised supported MsgTypes ──
    // supported_msg_types: an ordered list of (MsgDirection, MsgType) pairs the engine
    //   advertises via the NoMsgTypes(384) repeating group on its outbound Logon —
    //   emitted as `384=k` then k contiguous `372=<MsgType>` `385=<S|R>` member pairs
    //   (RefMsgType-then-MsgDirection, per the FIX44 group delimiter order). Empty
    //   (default) ⇒ no 384 group emitted ⇒ byte-identical baseline (FR-012). The typed
    //   msg_direction enum renders to 'S'/'R', fail-closed (no off-enum value can reach
    //   the wire). supported_msg_type keeps SessionConfig copy-constructible. No new
    //   include: <vector>/<string> already used. [FR-008]
    std::vector<supported_msg_type> supported_msg_types;

    // FIXT session predicate: true iff begin_string=="FIXT.1.1" AND
    // default_appl_ver_id is set (E3 / FR-001). Must hold for the engine to emit
    // 1137 on the outbound Logon and to enforce its presence inbound (FR-004/FR-004a).
    // FIX.4.x sessions return false — no FIXT-only field is emitted (INV-FIXT-1).
    [[nodiscard]] bool is_fixt() const noexcept {
        return begin_string == "FIXT.1.1" && default_appl_ver_id.has_value();
    }
};

// FR-001 / D-1 — hygiene gate: SessionConfig must be copy-constructible so
// Session can hold it by value (W-5 lifetime fix, 010-session-cfg-lifetime).
// This static_assert fires at compile time if any future field addition breaks
// copyability (e.g., a unique_ptr<T> member). The std::shared_ptr<T> pattern
// (as used for store_factory post FR-001a amendment) is copy-constructible;
// unique_ptr<T> is not. Amendment: if a field must be non-copyable, convert
// it to shared_ptr per the FR-001a amendment pattern and update this comment.
static_assert(std::is_copy_constructible_v<SessionConfig>,
              "SessionConfig must be copy-constructible per 010 W-5 by-value "
              "Session::cfg_ membership (FR-001 / D-1). If a new field is not "
              "copy-constructible (e.g. unique_ptr<T>), convert to shared_ptr<T> "
              "following the FR-001a amendment pattern for store_factory.");

}  // namespace fixpp::session
