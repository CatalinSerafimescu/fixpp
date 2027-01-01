// SPDX-License-Identifier: AGPL-3.0-or-later
//
// include/fixpp/session/session.hpp
//
// fixpp::session::Session — the MINIMAL REAL skeleton (Clarifications
// 2026-05-19 Q1 / D-4 / E10). 2d-OWNED surface ONLY — NO FIX FSM. The full
// FIX establishment FSM (Logon / gap-fill / ResendRequest / sequence-reset /
// concrete heartbeat values / send()) is owned by the deferred 005, which
// EXTENDS this same type. 007 ships only what the threading contract needs:
// the executor→session_executor binding, two-phase close, the engine-internal
// session_arena() accessor, and the session_local<trace_context> slot.
// [2d §4.5]/§4.6/§4.7. Realizes specs/007-threading-clock/contracts/session.hpp.
//
// Phase 2 ships the SHAPE (this header + the out-of-line skeleton in
// src/session/session.cpp). The 2d-owned BEHAVIOUR is wired per user story:
//   open()  executor-resolution/rejections  → T020 (US1)
//   open()  effective_clock resolution       → T030 (US2)
//   close() two-phase / idempotency          → T037/T038/T039 (US3)
//   trace slot population/teardown           → T045 (US4)
//   open()  config-validation rejections     → T050 (US5)
#pragma once

#include <array>
#include <asio/any_io_executor.hpp>
#include <asio/awaitable.hpp>
#include <asio/cancellation_signal.hpp>
#include <asio/post.hpp>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>  // std::uncaught_exceptions: ending_write_unwind_guard
#include <expected>
#include <fixpp/core/clock.hpp>  // steady_time_point (T041 US3 liveness)
#include <fixpp/core/detail/asio_recycler_config.hpp>
#include <fixpp/core/error.hpp>  // expected_t
#include <fixpp/core/session_executor.hpp>
#include <fixpp/core/session_local.hpp>
#include <fixpp/core/trace_context.hpp>
#include <fixpp/session/compid_authorization_policy.hpp>  // bound_principal
#include <fixpp/session/detail/log_rate_gate.hpp>         // 105 (research D8): log_rate_gate
#include <fixpp/session/detail/replay_gate.hpp>           // 103 (research D5′): replay_gate_
// 066-dict-backed-inbound-parse T002: inbound_tv_ is a
// std::optional<table_view> Session MEMBER (not a unique_ptr to an
// incomplete type like validator_), so table_view must be complete here.
// [const §XV.9] guard confirmed clean — table_view.hpp has a deliberately
// minimal include graph (no mutex, no heavy asio; see its own file header
// and validator.hpp's own identical §XV.9 confirmation) — the check_no_std_mutex
// _corpus Tier-1 gate (tests/sync/CMakeLists.txt) covers this file.
#include <fixpp/dict/table_view.hpp>
#include <fixpp/session/message_store.hpp>  // 008-message-store — MessageStore complete type
#include <functional>
#include <memory>
#include <memory_resource>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
// (the unique_ptr<MessageStore> member's
// nested type alias flush_hook_fn requires it).
#include <fixpp/session/reconnect_fsm.hpp>   // 013 T023 — ReconnectFsm driver (FR-009 state owner)
#include <fixpp/session/seqnum.hpp>          // 005 US2 — seqnum_t / seqnum_min
#include <fixpp/session/seqnum_manager.hpp>  // 005 US2 — SeqnumManager (T031)
#include <fixpp/session/session_config.hpp>  // FR-001 / D-1 — by-value cfg_ member requires complete type (W-5 lifetime fix, 010)
#include <fixpp/session/session_event.hpp>  // 013 T013a — SessionEvent + kSessionEventRingCapacity
#include <fixpp/session/session_fsm.hpp>    // 005-session-establishment-fsm — fsm_state enum
#include <fixpp/wire/framer.hpp>            // 093 E-2: pmr_carry_buffer, the carry open() allocates

namespace fixpp::core {
struct EngineConfig;
class Clock;
}  // namespace fixpp::core

namespace fixpp::transport {
class Transport;
struct handshake_result;
}  // namespace fixpp::transport

namespace fixpp::dict {
// 033 T006: non-owning handle for the engine-built application-version registry.
// Forward-declared to keep session.hpp free of version_registry.hpp's includes
// ([const §XV.9] — full def in session.cpp via version_registry.hpp include).
class version_registry;
}  // namespace fixpp::dict

namespace fixpp::wire {
// 041-validation-gate-wiring T014: forward-declare the validator so session.hpp
// can hold a unique_ptr<dictionary_driven_validator> without including
// validator.hpp here. Including validator.hpp in session.hpp would pull
// dict/table_view.hpp and potentially std::vector into the awaitable closure,
// risking a [const §XV.9] violation. Full definition in session.cpp via
// #include <fixpp/wire/validator.hpp>.
class dictionary_driven_validator;
}  // namespace fixpp::wire

namespace fixpp::session::detail {
// 099-fixt-appl-version-validation (data-model E-1): forward-declared so this installed header
// gains no validator.hpp. Full definition in src/session/fixt_route_set.hpp.
class fixt_route_set;
// Forward-declare FrameHeader so session.hpp can reference it in the
// validate_inbound_or_reject_ private helper declaration without including
// scan_frame_header.hpp (an internal non-public header) here.
// Full definition in src/session/scan_frame_header.hpp, included by session.cpp.
// [const §XV.9] — forward-decl keeps the awaitable closure mutex-free.
struct FrameHeader;
}  // namespace fixpp::session::detail

namespace fixpp::session {

struct logon_interpret_result;  // admin_messages.hpp; by reference only (no new include)

// graceful: phase 1 (engine-internal FileStore::flush_for_session_close()
// hook once → Logout exchange under a CHILD asio::cancellation_state below
// the root) → phase 2 (root cancellation_type::total). terminal: skip phase 1
// (hook NOT invoked). partial is NOT in the v1.0 surface (N-P1-3).
enum class close_mode : std::uint8_t { graceful = 0, terminal = 1 };

// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding) — Session is heap-allocated once per
// session; the 39-byte padding doesn't fit on a hot path. Field order tracks the
// FSM/handshake/seqnum/store/clock/exec/state groupings; reordering for tight packing would obscure
// that structure. Defer to a dedicated perf pass if profiling shows it matters.
class Session {
public:
    // The ctor pre-conditions a non-null session_arena via the [2d §4.5]
    // resolution chain so session_arena()'s never-null contract holds for
    // the whole session lifetime (I-18). engine is borrowed and MUST
    // outlive the Session (engine-owned lifetime — [arch §4.4]). cfg is
    // COPIED into cfg_ by value (FR-001 / D-1 / W-5 lifetime fix); the
    // caller may freely drop or mutate the config after the ctor returns.
    //
    // NOT noexcept (W3.1 / /simplify B-1, 010-session-cfg-lifetime): the
    // SessionConfig copy-ctor invoked in the initializer list can throw
    // — std::string (sender_comp_id / target_comp_id / begin_string) may
    // allocate when above the SSO threshold; std::function<void(span)>
    // transport_send may allocate for non-SBO captures; std::shared_ptr
    // copies bump a refcount whose atomic op is noexcept but whose enclosing
    // copy ctor is not annotated noexcept by the standard. Declaring this
    // ctor `noexcept` while constructing `SessionConfig cfg_;` from a
    // potentially-throwing copy would call std::terminate on any thrown
    // copy — UB-class hazard. Matches the close() precedent below (NOT
    // noexcept because std::make_shared allocates).
    // 033 T006: app_version_registry is a non-owning nullable handle to the
    // engine-built dict::version_registry (data-model E2 serviceability check at
    // inbound FIXT Logon). Default null = no registry (test construction path;
    // FIX.4.x sessions that never consult the registry). The Engine passes
    // &engine.app_version_registry_ — its lifetime spans all Sessions.
    // [033 data-model.md E2; research R2 threading; T006]
    Session(const fixpp::core::EngineConfig& engine, const SessionConfig& cfg,
            const fixpp::dict::version_registry* app_version_registry = nullptr);

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    Session(Session&&) = delete;
    Session& operator=(Session&&) = delete;
    ~Session();

    // Minimal 2d-OWNED open() shape (D-4). The FIX establishment FSM is
    // 005's; the 2d-owned obligations bound here: (1) resolve the session
    // executor as SessionConfig::executor_override.value_or(
    // EngineConfig::executor) and feed it to make_session_executor (the
    // SINGLE error::executor_not_serialised point — FR-009/I-06); (2)
    // resolve effective_clock = clock_override ?: EngineConfig::clock ONCE,
    // bound to session lifetime (FR-005/I-03), and refuse a null one →
    // clock_not_set (108 FR-020, fixpp#745), as Engine::start() refuses a
    // null EngineConfig::clock (validate_engine_config); (3) populate the
    // session_local<trace_context> slot from initial_trace_context (FR-014);
    // (4) reject null dictionary / null EngineConfig::executor / sentinel
    // security_profile / incompatible combo / a SenderCompID, TargetCompID,
    // BeginString or configured RefMsgType(372) holding a byte < 0x20 (incl.
    // SOH \x01) or '=' (0x3D) (fixpp#452, FR-012/FR-013) →
    // invalid_session_config (FR-018); (5) reject a second open() →
    // session_already_open (slot 51).
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> open() noexcept;

    // Two-phase close ([2d §4.7] close() declaration frozen shape). Idempotent
    // THREE-STATE model (I-10): already-closing → SAME in-flight awaitable,
    // no error; never-opened / already-closed(drained) →
    // error::session_already_closed, with no side effects.
    // OD-29 (093 — terminal close escalates a graceful one): the already-closing
    // join has no side effects unless a terminal close arrives while a graceful
    // one is in flight. Then the terminal close ends the graceful close's grace
    // wait, or keeps its phase 1 (the Logout exchange) from starting, so the
    // transport closes now; both callers get the in-flight result. A graceful
    // close on a closing session, and close()'s wait for a reset unit, are
    // unchanged. graceful
    // runs the engine-internal FileStore::flush_for_session_close() hook
    // once in phase 1 (after the last in-flight store(...) resumes, before
    // the Logout async_write); terminal skips phase 1 entirely (hook NOT
    // invoked). partial excluded (N-P1-3).
    //
    // Started inside a callback of this session (fixpp#563;
    // `.specify/563-564-callback-send.md` §2.1a, ruling R-4): a close in either
    // mode waits, by one post onto the session's executor, while a callback
    // that runs under callback_dispatch_scope is on the stack, and tests the
    // lifecycle only when it resumes. So it begins after the callback returns:
    // inside the callback, after the start, the session is as it was, with no
    // Logout emitted and onLogout not run. It then meets the arm that called
    // the callback as a close from another thread does: while that arm is
    // suspended, or after it has finished. Another close can run during the
    // wait; this one then joins it or returns session_already_closed, as a
    // repeated close does. The wait is one post, so it holds only where the
    // callback does not run the session's own executor (the reentrancy
    // contract below).
    //
    // fixpp#590 (`.specify/563-564-callback-send.md` §2.6, rulings R-8 and
    // R-9): a terminal close started inside the toAdmin of a graceful close's
    // Logout narrows OD-29 above. That Logout is cut: it is numbered, stored
    // where the session has a store, and not transmitted, and the session is
    // Disconnected, with onLogout run, before the Logout takes its number. The
    // terminal close then joins without ending the grace wait: nothing cancels
    // the cut Logout's store call before the grace timer, of
    // logout_disconnect_timeout_ms, expires. Both callers get the in-flight
    // result.
    //
    // PRECONDITION — v1.0 caller model (gate-b/r1 RC#2, P1.3→P2):
    //   close() is called from within the session's serialisation domain
    //   (strand under per_session_strand mode; attested executor under
    //   direct_executor). Concurrent foreign-thread invocation is UNDEFINED
    //   in v1.0; the C-ABI thunk (2i) is responsible for serialising user-
    //   thread invocations onto the session domain before calling close().
    //   Inside that domain a second close() can reach the `closing` branch:
    //   close() suspends after it has written `closing` (its Logout
    //   exchange, its drains), and a close made meanwhile, or one that
    //   resumes then from its wait above, finds the first in flight and
    //   joins it by that branch's polling loop.
    //   TODO(005): when the C-ABI thunk (2i) wires real concurrent callers,
    //   harden with atomic<lifecycle> + atomic_shared_ptr/mutex to make
    //   foreign-thread concurrent close safe.
    //
    // NOTE on noexcept (gate-b/r1 RC#2, P2.1): `close()` is NOT declared
    // noexcept because the first-close path allocates via std::make_shared
    // and may invoke the user-supplied close_flush_hook_ (std::function),
    // both of which can throw. Under the project-wide D-9 terminate-on-OOM
    // policy a bad_alloc from make_shared on the cold path would terminate;
    // the hook's exception guarantee is the hook author's responsibility. The
    // C-ABI thunk (2i) wraps the call in try/catch as its projection.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> close(
        close_mode mode = close_mode::graceful);

    // ENGINE-INTERNAL accessor (callable from fixpp::session/ ONLY —
    // [arch §2.3] leaf rule; consumed by the merged-006 session-side helper
    // async_lock_via_session_executor per [2f App D §D.1]). noexcept; NEVER
    // null — the ctor pre-conditioned the [2d §4.5] resolution chain
    // (SessionConfig::session_arena ?: EngineConfig::default_session_resource
    // ?: std::pmr::get_default_resource()); frozen at open, never swapped
    // mid-session (I-18).
    [[nodiscard]] std::pmr::memory_resource* session_arena() const noexcept;

    // ENGINE-INTERNAL (fixpp::session/ + test seams). The resolved
    // session_executor binding (FR-007/FR-009). Valid only after a
    // successful open(); precondition: state_ == open.
    [[nodiscard]] const fixpp::core::session_executor& executor() const noexcept { return exec_; }
    [[nodiscard]] bool is_open() const noexcept { return state_ == lifecycle::open; }

    // The canonical session trace-context accessor (017 owned amendment #1 /
    // contracts/adjacent-amendments.md §1 / [2k App D §D.1]).
    // Returns the session-domain trace_context stored in trace_slot_ at open()
    // from SessionConfig::initial_trace_context. Used by FIXPP_SLOG callers:
    //   auto const& tc = session.get_trace_context();
    //   FIXPP_SLOG(logger, info, tc, cat::session, "msg {}", ...);
    // Valid only after a successful open(); plain value ownership (NOT thread_local).
    // [[clang::lifetimebound]] on the implicit *this: the returned reference is
    // bound to the Session object lifetime.
    [[nodiscard]]
    const fixpp::otel::trace_context& get_trace_context() const noexcept [[clang::lifetimebound]] {
        return trace_slot_.load();
    }

    // The single effective_clock resolved ONCE at open() (FR-005 / I-03):
    // SessionConfig::clock_override ?: EngineConfig::clock, bound to the
    // session lifetime. Every session-scoped consumer reads this; valid only
    // after a successful open().
    [[nodiscard]] const std::shared_ptr<fixpp::core::Clock>& effective_clock() const noexcept {
        return effective_clock_;
    }

    // ENGINE-INTERNAL (fixpp::session/ + seam tests). The phase-1 close
    // flush seam (D-16 / I-07): 007 ships NO MessageStore/FileStore type —
    // the real non-virtual FileStore::flush_for_session_close() reached via
    // the session's unique_ptr<MessageStore> friend mechanism is 2e/005's.
    // 007 wires only the CALL SITE and asserts the 2d-owned ORDERING
    // property (D-5 scripted-test-double scoping). The seam-5 scripted
    // double installs a hook here; close(graceful) invokes it EXACTLY ONCE
    // in phase 1 (after the last in-flight store(...) resumes, before the
    // Logout step); close(terminal) NEVER invokes it. A hook returning
    // unexpected{store_io_failure} is logged and close proceeds (I-07).
    using close_flush_hook = std::function<fixpp::core::expected_t<void>()>;
    void set_close_flush_hook(close_flush_hook hook) noexcept {
        close_flush_hook_ = std::move(hook);
    }

    // ENGINE-INTERNAL (fixpp::session/ + seam tests). The ROOT cancellation
    // slot (T039 / I-07). close()'s phase 2, and drive_reconnect's drain, fire
    // cancellation_type::total on it. 103 (research D1) supersedes the list of
    // in-flight work this comment named (transport read/write, awaitable-mutex
    // acquire, cancellable_dispatch, the parser→fromApp chain): what the slot reaches
    // is stated at `root_cancel_` below, with its recipe (cell RS-1). The scripted double binds a
    // sleep/dispatch to it and asserts the propagation property only.
    [[nodiscard]] asio::cancellation_slot root_cancellation_slot() noexcept {
        return root_cancel_.slot();
    }

    // ── 005-session-establishment-fsm scaffold (T016) ─────────────────────────
    //
    // These methods complete the [FIX-SL §4.10] Session lifecycle surface.
    // Bodies land per user story (Phase 3–6); Phase 2 ships declarations only.
    //
    // Reentrancy contract (documented per entry point, [const §X.5] / FR-016):
    //   "session-strand" below means executor(): a coroutine running on it, its
    //   underlying() once open() has bound it. 103 (B-103-12): a build with assertions
    //   checks it at every replay-gate acquire where that executor is a strand.
    //   on_inbound_frame() — session-strand; engine's transport feeds it after
    //                        parse/frame-validate; inbound ordering: store(inbound)
    //                        completes BEFORE fromAdmin/fromApp is dispatched.
    //                        A caller co_awaits each call to completion before it
    //                        makes the next on the same Session; overlapping calls
    //                        are outside this contract, and builds with assertions
    //                        assert it where an inbound reply takes the session's
    //                        inbound reply slot (101-inbound-reject-fidelity D7,
    //                        FR-008).
    //   send()             — session-strand; durable-before-transmit (I-3):
    //                        store(seq, committed, outbound) BEFORE transport write.
    //                        Started inside toApp or toAdmin of this session it
    //                        begins after that callback returns; started in any
    //                        other callback, or outside one, it runs inline
    //                        (fixpp#563; send()'s comment below).
    //   close()            — session-strand; started inside any callback of this
    //                        session it begins after that callback returns
    //                        (fixpp#563; close()'s comment above).
    //   state()            — session-strand; single-writer on the per-session strand.
    //   fromAdmin/fromApp  — user callbacks dispatched via cancellable_dispatch
    //                        ([2d §6.5]) on the per-session strand (default mode).
    //   every callback     — must not run the session's own executor before it
    //                        returns (poll, run_one, run_for on the context that
    //                        executor belongs to). send()'s and close()'s waits
    //                        are one post onto that executor and rely on it. A
    //                        strand never runs a second handler of the session
    //                        inside the first, so per_session_strand, a session
    //                        under the Engine and direct_executor attested over
    //                        a strand cannot break this; direct_executor attested
    //                        over a bare io_context executor can, and there the
    //                        behaviour is undefined; debug builds assert on some
    //                        of its routes, not on all
    //                        (`.specify/563-564-callback-send.md` §2.1 and §2.2,
    //                        ruling R-7; spec/behaviors-and-limitations.md
    //                        L-007-2).
    // All public surfaces noexcept across the inbound-process / timer-fire window;
    // a throwing user callback TRAPS (core::detail::trap_throw) — FR-015.

    // Engine feeds a verified inbound FIX frame (post-Framer/Parser, [2e]
    // inbound ordering). Returns the FSM-defined disposition.
    // PLACEHOLDER — body wired per US1/T024 (Phase 3).
    //
    // Ruling R-14 (`.specify/536-537-538-recovery-liveness.md` §9): awaiting the result
    // throws nothing. An exception met while the frame is processed is caught at the
    // inbound entry, the session is recorded Disconnected, and the result is
    // store_cancelled for a cancellation (asio's operation_aborted) and dispatch_aborted
    // for any other exception. A Logon arm that a close() or an Engine::stop() has
    // superseded records nothing, and returns success for a cancellation. After a caught
    // exception no cancellation is recorded on the caller's coroutine thread, and that
    // thread's cancellation filter is asio's default.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> on_inbound_frame(
        std::span<const std::byte> frame) noexcept;

    // User output. Stamps SendingTime(52) from effective_clock, assigns
    // MsgSeqNum(34), Writer::commit, store(seq, committed, outbound) BEFORE
    // transport::async_write (durable-before-transmit, I-3).
    // PLACEHOLDER — body wired per US1/T023 (Phase 3).
    //
    // Started inside a callback of this session (fixpp#563;
    // `.specify/563-564-callback-send.md` §2.1, ruling R-1). No emit body begins
    // while this session has toApp or toAdmin on the stack:
    //   - in fromApp, fromAdmin or onLogon the send runs inline: it is numbered,
    //     and its toApp runs, inside the callback;
    //   - in toApp or toAdmin it waits, by one post onto the session's executor,
    //     and starts after that callback returns. It is then numbered after the
    //     frame whose callback started it and, on a store that completes its
    //     store() calls in the order they were made (message_store.hpp),
    //     transmitted after it. The payload is copied before the wait, so
    //     `app_payload` need not outlive the callback;
    //   - in onLogout or onCreate the session is not Active, and the send is
    //     refused as any send outside Active is.
    // Results a send that waited can return, beside those of a send that did not:
    //   - session_invalid_state_for_send: by the time it starts, the session has
    //     left Active or a close() has begun;
    //   - dispatch_aborted with the session's state untouched: it was cancelled
    //     before it started. So dispatch_aborted from send() does not by itself
    //     mean Disconnected; read state() to tell the two apart.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> send(
        std::span<const std::byte> app_payload) noexcept;

    // Current FSM state (read-only; single-writer on the per-session strand).
    // PLACEHOLDER — returns NotConnected until Phase 3 wires the FSM field.
    [[nodiscard]] fsm_state state() const noexcept;

    // 070-fix44-closeout S-030 (FR-007): the peer's advertised MaxMessageSize(383)
    // read from its inbound Logon (nullopt ⇒ peer advertised none). Observability
    // only in this feature — captured to inform the deferred outbound-respect
    // behavior; there is no hard outbound guard here (see spec Assumptions).
    [[nodiscard]] std::optional<std::uint32_t> peer_max_message_size() const noexcept {
        return peer_advertised_max_message_size_;
    }

    // 093-inbound-frame-dispositions (data-model E-4; FR-003): the number of garbled
    // inbound regions this session has disregarded, Framer garbles and frames whose
    // third field is not MsgType(35) alike. Monotonic. A relaxed load, so any thread
    // may call it. It is not ordered with the rest of the session's state: a caller
    // that needs the value to reflect a given frame synchronises by other means.
    [[nodiscard]] std::uint64_t garbled_frame_count() const noexcept {
        return garbled_frames_.load(std::memory_order_relaxed);
    }

    // FR-004 / D-2 — set of recent FSM transitions (capacity ≤16).
    // Returns a std::span view over the underlying std::array<fsm_state, 16>
    // in PHYSICAL-BUFFER ORDER (index 0..15).
    //
    // CONTRACT: containment / membership-witness only. The returned span gives
    // the set of transitions recorded over the most recent ≤16
    // record_state_transition_() calls. Tests assert membership via Contains /
    // std::find / history_contains; callers MUST NOT infer event order from
    // index position (the buffer is NOT chronologically ordered).
    //
    // Always-on, zero-cost-when-unread (~1ns push per transition). Used by
    // FR-004 observability tests and FR-006 matrix witness per-cell checks.
    // Empty before the first record_state_transition_() call.
    [[nodiscard]] std::span<const fsm_state> fsm_visit_history() const noexcept;

    // 013 FR-035 — NEW ring-buffer accessor for SessionEvent observability.
    // DISTINCT from fsm_visit_history() (FSM-state observation; unchanged).
    // Returns a std::span view over the underlying fixed-capacity ring of
    // SessionEvent values (capacity = kSessionEventRingCapacity = 16).
    // Membership-witness semantics per 010 F-04 contract — NOT chronologically
    // ordered. Body wired in Phase 5 T040; declaration here satisfies Phase 2.
    // [data-model §E-6 / contracts/session_ext.hpp]
    [[nodiscard]] std::span<const SessionEvent> recent_events() const noexcept;

    // 013 T044 — FR-030 / D-11 — Operator-facing credential rotation forwarder.
    // Pure forwarder: validates nullptr + factory-present, then delegates to
    // cfg_.transport_factory_override->reload_credentials(new_source).
    // Returns error::session_invalid_argument (slot 119) if new_source is nullptr
    // or no transport_factory_override is configured. NO direct atomic-swap in
    // Session — the factory IS the symmetric authority per
    // [[feedback_half_restructure_symmetric_api]].
    // Active session / Transport state UNAFFECTED — only the NEXT
    // TransportFactory::make() call (next reconnect cycle) observes the rotated
    // source per FR-031.
    //
    // session_event_credentials_rotated WIRED in 014 T017/T018:
    // The event fires BEFORE the first handshake on the rotated cert_source
    // (data-model E-3; contracts C3; FR-009) via the FSM's
    // emit_credentials_rotated_ callback injected by Session::open() at T018.
    // Session::open() wires: reconnect_fsm_.set_emit_credentials_rotated(
    //     [this](session_event_credentials_rotated ev){ emit_event(std::move(ev)); });
    // The real leaf SHA-256 fingerprint is computed inside drive_reconnect_attempt
    // via co_await snap->load_credentials() per FR-010.
    // DEFERRED comment from 013 RESOLVED. [FR-032; data-model §E-3; T017/T018]
    [[nodiscard]] fixpp::core::expected_t<void> reload_credentials(
        std::shared_ptr<fixpp::tls::cert_source> new_source) noexcept;

    // 033 T008 / data-model E2 — negotiated FIXT application version profile.
    // Strand-confined accessor; valid (non-Unknown) only after a FIXT session has
    // reached Active and set negotiated_appl_version_ at inbound-Logon parse.
    // Returns {session=vt11, default_appl=negotiated_appl_version_, ...} for FIXT
    // sessions; returns {session=Unknown, default_appl=Unknown, ...} for FIX.4.x
    // sessions (negotiated_appl_version_ stays Unknown — no FIXT negotiation).
    // Return by value (dict::version_profile is 4 bytes, trivially copyable) —
    // no [[clang::lifetimebound]] needed.
    // Reachable from fromApp via Engine::lookup(SessionId)→shared_ptr<Session>.
    // [033 data-model.md E2; FR-005; SC-006/W5; INV-FIXT-2]
    [[nodiscard]] fixpp::dict::version_profile negotiated_version_profile() const noexcept;

    // The per-session strand callback-dispatch path (FR-008 / I-05 / T021):
    // every application callback ({onLogon,onLogout,toAdmin,fromAdmin,toApp,
    // fromApp,store op,clock wake,transport completion}) is submitted onto
    // the resolved serialisation domain via the bound session_executor.
    // Under per_session_strand exec_ wraps asio::make_strand so no two run
    // concurrently within a session and fromApp(N+1) never begins before
    // fromApp(N) returns; under direct_executor it is the attested
    // already-serialised executor. The engine NEVER picks a concrete
    // executor — exec_ derives from
    // SessionConfig::executor_override.value_or(EngineConfig::executor).
    //
    // LIFETIME PRECONDITION (engine-internal contract): the caller MUST keep
    // this Session alive until ALL work dispatched here has fully run — the
    // posted handler captures `this`, and in debug builds its
    // callback_owner_hold (below) stores to `callback_owner_` AFTER the user
    // callback returns. Destroying the Session while a dispatched callback is
    // queued or running (incl. that trailing store) is UB / a data race.
    // The Engine satisfies this on teardown via stop() → close(terminal) +
    // join-before-registry-clear; a caller that constructs a raw Session and
    // drives it directly (the seam/unit tests) MUST drain `exec_` itself before
    // the Session goes out of scope (e.g. a guard-less post onto executor() +
    // wait — see tests/session/test_executor_compat.cpp run_combo). Phase-5
    // app-callback wiring inherits this requirement (spec/behaviors-and-
    // limitations.md L-015-4; cf. detached-write keepalive, 014).
    template <class F>
    void dispatch_app_callback(F&& f) const {
        asio::post(exec_, [this, g = std::forward<F>(f)]() mutable {
            // Seam 16 / Edge Case: in DEBUG builds a detected
            // concurrent session-callback entry trips the
            // strand-invariant assert (the symptom of
            // direct_executor attested over a genuinely
            // non-serialised executor). RELEASE builds compile
            // this out — that misuse is documented
            // user-contract-violation UB, not a runtime guard.
            //
            // The hold is RAII, so a token it installed is cleared on scope
            // exit even if the callback throws. It carries the owner token
            // only: the depth of all callbacks counts callback_dispatch_scope
            // entries, so a caller that runs an Application callback under
            // this function must enter one of those instead
            // (`.specify/563-564-callback-send.md` §2.2).
            [[maybe_unused]] const callback_owner_hold hold{*this};
            g();
        });
    }

private:
    // ── fixpp#564 (`.specify/563-564-callback-send.md` §2.2) — the owner token ──
    //
    // callback_owner_hold — the debug diagnostic for a broken threading contract:
    // a second thread entering a session's callbacks while a first is inside (the
    // symptom of direct_executor attested over an executor that does not
    // serialise). Supersedes the `in_dispatch_` flag, whose exchange aborted on
    // every second entry, a nested one on the owner's own thread included.
    //
    // In DEBUG builds, construction compares and swaps `callback_owner_` from
    // "no owner" to the calling thread:
    //   - the swap succeeds: this hold installed the token and clears it on exit;
    //   - it fails and the owner is the calling thread: a nested entry, which
    //     passes and leaves the token alone on exit;
    //   - it fails and the owner is another thread: the assertion fires.
    // A foreign thread therefore reads and writes only the atomic here, and
    // asserts before its caller touches a plain member.
    // In RELEASE builds the class is empty and does nothing.
    class callback_owner_hold {
    public:
#ifndef NDEBUG
        explicit callback_owner_hold(const Session& s) noexcept : session_(s) {
            const void* const self = callback_thread_tag_();
            const void* owner = nullptr;
            installed_ = session_.callback_owner_.compare_exchange_strong(
                owner, self, std::memory_order_acq_rel, std::memory_order_acquire);
            assert((installed_ || owner == self) &&
                   "concurrent session callback entry: strand "
                   "invariant violated (direct_executor attested "
                   "over a non-serialised executor?)");
        }
        ~callback_owner_hold() noexcept {
            if (installed_) session_.callback_owner_.store(nullptr, std::memory_order_release);
        }
#else
        explicit callback_owner_hold(const Session& /*s*/) noexcept {}
        ~callback_owner_hold() = default;
#endif
        callback_owner_hold(const callback_owner_hold&) = delete;
        callback_owner_hold(callback_owner_hold&&) = delete;
        callback_owner_hold& operator=(const callback_owner_hold&) = delete;
        callback_owner_hold& operator=(callback_owner_hold&&) = delete;

    private:
#ifndef NDEBUG
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
        const Session& session_;
        bool installed_ = false;
#endif
    };

public:
    // ── 019-app-callbacks T007; fixpp#564 ─────────────────────────────────────
    //
    // callback_dispatch_scope — RAII scope for direct on-strand Application
    // callback sites (research D3). It does two things, in this order:
    //
    //   1. the owner token (callback_owner_hold above; DEBUG builds only);
    //   2. the depth of all callbacks, `callback_depth_`, in every build type:
    //      incremented on entry, decremented on exit.
    //
    // The hold is the first member, so the swap is the scope's first action and
    // the clear its last: the depth is incremented after the swap and
    // decremented before the clear, on any exit path (a throwing callback
    // included). A nested entry on the owner's thread is not an error here. The
    // nestings that are outside the contract are asserted where they begin: at
    // the parse sites, in the stack-arena overload of parse_and_dispatch_ and at
    // the onLogon and onLogout sites (src/session/session.cpp).
    //
    // Usage at a direct on-strand call site (T011/T014/T016 sites):
    //   callback_dispatch_scope cs{*this};
    //   app->fromApp(view, id);           // guarded
    //   // cs dtor fires on any exit path
    //
    // Does NOT itself suppress exceptions — the throw-wrapper invoke_callback_safe
    // (below) wraps the call for the terminal-close disposition (FR-011; D5).
    //
    // Anchor: specs/019-app-callbacks/research.md D3/D5; data-model.md INV-2;
    //         tasks.md T007; `.specify/563-564-callback-send.md` §2.2.
    //         [const §XV.9] — no std::mutex, no exception paths.
    struct callback_dispatch_scope {
        explicit callback_dispatch_scope(const Session& s) noexcept
            : owner_(s), depth_(s.callback_depth_) {
            ++depth_;
        }
        ~callback_dispatch_scope() noexcept { --depth_; }
        callback_dispatch_scope(const callback_dispatch_scope&) = delete;
        callback_dispatch_scope(callback_dispatch_scope&&) = delete;
        callback_dispatch_scope& operator=(const callback_dispatch_scope&) = delete;
        callback_dispatch_scope& operator=(callback_dispatch_scope&&) = delete;

    private:
        // Declared first: constructed before the depth is touched, destroyed after.
        [[no_unique_address]] callback_owner_hold owner_;
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
        std::uint32_t& depth_;
    };

    // invoke_callback_safe — throw→terminal-close wrapper scaffold (FR-011; D5).
    //
    // Wraps a callable that invokes one Application method in a try/catch block.
    // On catch: stores app_callback_threw as the pending error, then calls
    // close(terminal) via the session's close method (which must be co_awaited
    // by the caller). The US1/US2/US3 implementation tasks wire this at each
    // callback site; this scaffold is the single shared shape they call.
    //
    // Returns: the callable's return value on success (expected_t<void>{} for
    //   void callbacks); unexpected(error::app_callback_threw) on catch.
    //
    // NOTE: This is a scaffold — the caller is responsible for co_awaiting
    // close(terminal) when the result is app_callback_threw. The US1-US3 tasks
    // (T011/T014/T016) handle this; the scaffold itself only catches + records.
    // [research D5; FR-011; data-model.md "Reject/veto value mapping"]
    template <class F>
    [[nodiscard]] static fixpp::core::expected_t<void> invoke_callback_safe(F&& f) noexcept {
        try {
            if constexpr (std::is_void_v<decltype(std::forward<F>(f)())>) {
                std::forward<F>(f)();
                return {};
            } else {
                return std::forward<F>(f)();
            }
        } catch (...) {
            // A throw from a user callback is a fatal contract violation per
            // FR-011. The caller must terminal-close the session. We record
            // app_callback_threw here; the caller co_awaits close(terminal).
            return std::unexpected(fixpp::core::error::app_callback_threw);
        }
    }

    // fixpp#511: test-only access to private state goes through ONE named friend,
    // defined in tests/support/session_test_access.hpp (never installed). The
    // friend is unconditional on purpose: a member gated behind a test macro would
    // make a test TU's Session a different class from the library's, an ODR
    // violation (ill-formed, no diagnostic required).
    friend struct session_test_access;

    // 093-inbound-frame-dispositions (data-model E-11, plan OD-12): the engine's one
    // named seam into a Session's private state, for run_read_pump and the accept
    // loop. Defined in src/session/session_engine_access.hpp, which is never
    // installed. Production code, not test access, and unconditional for the same
    // ODR reason as the friend above. Engine hooks go there, never into this
    // class's public surface.
    friend struct session_engine_access;

    // 015 T011 — Engine-internal acceptor attach primitive.
    // Called by the engine's run_accept_loop STRICTLY-BEFORE the first
    // on_inbound_frame (happens-before invariant Gate A New-1 / E-4).
    // Actions: set live_peer_id_, rebind transport_send_, take ownership.
    // Does NOT transition the FSM. NOT install_reconnected_transport (which
    // re-enters LogonSent — initiator-only; Gate A Codex-2).
    // Declared public for accessibility from engine.cpp's run_accept_loop.
    // By convention only the engine's accept loop should call this method.
    // §XV.9: handshake_result forward-declared above; full def in session.cpp.
    // [data-model §E-2; T011; contracts C1 step 5; FR-005/006; T-041]
    void attach_accepted_transport(std::unique_ptr<fixpp::transport::Transport> transport,
                                   fixpp::transport::handshake_result hr) noexcept;

    // 015 T016(b) — Engine connect-loop driver (SC-010 delta (7)).
    // Public awaitable over the private reconnect_fsm_.drive_reconnect_attempt():
    // connects + handshakes + authorizes + install_reconnected_transport (which
    // rebinds transport_send_ to the live sink + re-enters LogonSent), and THEN
    // emits the initial Logon POST-connect over that now-live sink (connect-then-
    // Logon, FR-003 / E-1a — grounded in QuickFIX-cpp setResponder→generateLogon
    // and Fix8 connect→send(generate_logon)). On reconnect exhaustion/cancel or a
    // Logon-emit failure the session is left Disconnected and the error returned.
    // Declared public for accessibility from engine.cpp's run_connect_loop; by
    // convention only the engine's connect loop should call it. The post-connect
    // emit is folded in here (NOT a third public method) to hold the SC-010
    // surface at exactly the two documented additions.
    // [data-model §E-1a; T016(b); FR-003/FR-004; SC-010 (7)]
    //
    // 103 (research D1 steps 0b to 4, "drain, then reconnect"; FR-006) supersedes the
    // "only the engine's connect loop" convention: drive_reconnect is an application entry
    // point (it supersedes .specify/563-564-callback-send.md §2.1a's drive_reconnect row,
    // "engine-driven; not an application entry point from a callback"). Its contract:
    //   - Single flight: a second call while one is in flight returns
    //     session_already_open, with no drain and no connect.
    //   - From a callback it first posts onto the session's executor, as close() does.
    //   - A closing, closed or stopped Session returns session_already_closed.
    //   - The reader fence: an acceptor, or an initiator whose Engine read pump owns the
    //     installed transport (cfg_.engine_managed with a transport installed), returns
    //     session_already_open, nothing changed. SessionConfig::engine_managed is public:
    //     a standalone initiator that sets it is treated as Engine-owned.
    //   - From Active or LogonReceived it records Disconnected (onLogout fires from
    //     Active), then waits until no emit is in flight and no inbound frame is being
    //     processed, bounded by logout_disconnect_timeout_ms (at the bound the old
    //     transport is force-closed and the wait goes on), then retires the old
    //     connection's liveness loop and too-high Logout bound, then connects.
    //   - A cancellation of the caller's own slot during that wait returns
    //     dispatch_aborted with nothing installed and the cancellation left pending.
    //   - A close() or Engine::stop() that runs during the connect is caught at the
    //     install, which installs nothing and returns session_already_closed.
    // The tests run in the order above; data-model.md "Reconnect drain" has the endings
    // table. BREAKING (public C++; C ABI unchanged; 103, B-103-9): from Active a direct
    // caller now sees onLogout fire, and the call can return session_already_closed,
    // dispatch_aborted or session_already_open without reconnecting.
    // Why the post from a callback: the closing test reads the state the call resumes
    // into, and onLogout, fired where Disconnected is recorded, does not run nested in the
    // callback.
    // The latches onLogon_fired_, onLogout_fired_ and reached_active_ stay set across the
    // reconnect: the new connection fires no onLogon and no onLogout, and its establishment
    // deadline stays disarmed. logout_seen_ is not a latch: 104-sequence-reset-fidelity
    // (contract RR-2 items 1 and 6; data-model "`logout_seen_`") supersedes B-103-9's
    // "a Logout seen on the old connection still triggers reset_on_logout's teardown reset"
    // by name. A received Logout resets at its arm's reset point on the connection that
    // received it, the teardown resets only under reset_on_disconnect, and
    // install_reconnected_transport returns the marker to `none`.
    // Standalone initiator precondition: the caller's own reader has left
    // live_transport() before the call, and starts on the new live_transport() after it
    // returns. A reader still on the old live_transport() reads a destroyed transport, and
    // nothing reads the new one (FR-006).
    // drive_reconnect must not be bound to root_cancellation_slot(): its own drain emits
    // that signal, which would cancel it (see `root_cancel_`; cell RS-1).
    // Two caller preconditions every Session awaitable has, named here because the bounds
    // and the gate make them checkable or load-bearing: close() runs before the Session is
    // destroyed (close() joins the too-high Logout's bound, 105's ending Logout bound and its
    // close frame, and 106's connection bound, which runs on every opened session's connection
    // from its first limited write or its liveness loop's start, and ~Session asserts each
    // counter is 0 in builds with assertions, with no
    // exemption (105-transport-liveness, contract C-9; B-103-13); a release build does not
    // check, and a bound still alive then resumes into a destroyed Session, as the liveness
    // loop already would); and research D1's
    // lifetime rule: a Session whose replay-gate timer exists, like one with a transport,
    // is destroyed before its execution context (B-103-13).
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> drive_reconnect() noexcept;

    // 015 T016(b) — live-transport accessor for the read-pump (SC-010 delta (8)).
    // Returns the live transport installed post-connect: reconnected_transport_
    // (initiator, via drive_reconnect → install_reconnected_transport) or
    // accepted_transport_ (acceptor, via attach_accepted_transport). PRECONDITION:
    // a live transport has been installed (post drive_reconnect / attach); the
    // engine only calls this after a successful install. Declared public for
    // accessibility from engine.cpp's run_connect_loop. [T016(b); FR-003; SC-010 (8)]
    [[nodiscard]] fixpp::transport::Transport& live_transport() noexcept;

private:
    // ── 024-reset-refresh-on-logon (S-017) — durable reset helper ────────────
    //
    // Disposition for the store-failure handling in reset_seqnums_to_one_durable.
    // The disposition is keyed on the TRIGGER CAUSE (not the call site):
    //   fatal  — knob-driven Logon reset: a store failure propagates the error
    //            so the caller can block reaching Active (C2.6; research D2).
    //   logged — teardown / 013-only received-141: store failure is swallowed
    //            and logged (I-07 logged-then-proceed) and the method co_returns
    //            success (matching session.cpp's existing store_->reset() logged-then-proceed
    //            pattern; C2.6 zero-regression clause; data-model §"Durable reset helper").
    // Logic lives in session.cpp to keep this enum include-free ([const §XV.9]).
    // [024 data-model §"Durable reset helper"; C2.6; research D2]
    enum class reset_disposition : std::uint8_t { fatal = 0, logged = 1 };

    // reset_seqnums_to_one_durable — shared durable-reset helper (T003).
    // Body: co_await seqnum_mgr_.reset_to_one() then co_await store_->reset().
    // store_ null-checked (matching session.cpp's existing `if (store_)` null-guard pattern).
    // Disposition controls store-failure handling (see reset_disposition above).
    // NOT wired to any trigger in this slice (T002/T003 foundational only);
    // wired in T007 (initiator Logon), T008 (acceptor Logon), T014 (teardown).
    // [024 data-model §"Durable reset helper"; C2.6; research D2]
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> reset_seqnums_to_one_durable(
        reset_disposition disposition) noexcept;  // wired in T007/T008/T014

    // 070-fix44-closeout S-029: a Logon arm's refusal with a Logout, first written for a
    // TestMessageIndicator(464) posture mismatch (or malformed 464). Emits a Logout(35=5)
    // carrying reason_text (fire toAdmin → assign_outbound → store_then_emit), then transitions
    // to Disconnected — the session never reaches Active. Mirrors the Logon-time
    // Logout+disconnect disposition (session.cpp's 070-fix44-closeout S-029 posture-mismatch call
    // site). Its callers: `git grep -n 'refuse_logon_with_logout_(' -- src`.
    // [FR-002; D-F]
    // arm: the calling Logon arm's expected state (093 plan OD-26), passed to the
    // Logout's store_then_emit and to the Disconnected write after it. arms_wait: whether a
    // transmitted Logout arms the R-2 wait (105, data-model E-3); false for a refusal whose arm
    // returns an error, which closes the connection at once.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> refuse_logon_with_logout_(
        std::string_view reason_text, fsm_state arm, bool arms_wait = true) noexcept;
    // 104 (research D5; the T093 record in the 104 evidence file): a Logon arm's too-low Logout,
    // its text written from NextNumIn, read at the body's start, and `received` (the frame's
    // MsgSeqNum). The text buffer lives in this callee's frame, so a cold branch does not grow
    // the Logon arms' frames. Its endings are refuse_logon_with_logout_'s.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> refuse_too_low_logon_(
        seqnum_t received, fsm_state arm) noexcept;

    const fixpp::core::EngineConfig& engine_;
    SessionConfig cfg_;  // FR-001 / D-1 — by-value copy (W-5 lifetime fix, 010); caller may drop or
                         // mutate the config after the ctor returns without causing UAF
    std::pmr::memory_resource* session_arena_;  // resolved in ctor, never null

    fixpp::core::session_executor exec_;                   // bound at open() (T020)
    std::shared_ptr<fixpp::core::Clock> effective_clock_;  // resolved at open() (T030)
    // fixpp#564 (`.specify/563-564-callback-send.md` §2.2): the debug guard's state.
    // The members exist in every build type, so the class has one definition.
    //
    // callback_owner_: the owner token (seam 16). Null: no owner. Otherwise the
    // callback_thread_tag_() of the thread whose callback_owner_hold installed it.
    // Atomic because the misuse it detects is two threads here at once; its
    // operations compile out under NDEBUG. mutable: dispatch_app_callback is const.
    //
    // The two depths are plain integers, written and read only on the session's
    // serialisation domain, and maintained in every build type.
    // callback_depth_: how many callback_dispatch_scope objects are live, that is,
    // how many callbacks of this session are on the stack. mutable: the scope takes
    // the session by const reference.
    // outbound_callback_depth_: how many of them are toApp or toAdmin. Its one
    // writer is the stack-arena overload of parse_and_dispatch_.
    mutable std::atomic<const void*> callback_owner_{nullptr};
    mutable std::uint32_t callback_depth_ = 0;
    std::uint32_t outbound_callback_depth_ = 0;
    // fixpp#590 (`.specify/563-564-callback-send.md` §2.6 "The mechanism", ruling
    // R-8): the state of the one ending for a terminal close started in the toAdmin
    // of a graceful close's Logout. Both members are written and read only on the
    // session's serialisation domain, as the two depths above.
    //
    // waited_terminal_closes_: how many terminal close() calls have taken close()'s
    // wait for a callback to return (§2.1a). It only grows. Its writer is close(),
    // inside the block of that wait and before the post; a graceful close does not
    // write it, and neither does a terminal close that takes no wait. Its reader is
    // run_logout_phase1, before the Logout's toAdmin and again when the callback
    // has returned: where the count moved, a terminal close was started inside that
    // callback, and the Logout is cut. The test is "moved", not "non-zero".
    //
    // logout_cut_: the record of the cut. Its writer is run_logout_phase1, when it
    // finds that the count moved, with no suspension since the callback returned.
    // It is never cleared: a Session is opened once, and a second graceful close
    // joins the first and runs no Logout step. Its reader is close(): a terminal
    // close that joins does not end the grace wait of a Logout that was cut, and
    // the direct transport close after the join is made for one.
    std::uint64_t waited_terminal_closes_ = 0;
    bool logout_cut_ = false;
    // An address that identifies the calling thread for as long as it lives: the
    // owner token's value. Defined out of line, in session.cpp, so that the inline
    // callers in every translation unit of one linked image get the same address.
    [[nodiscard]] static const void* callback_thread_tag_() noexcept;
    fixpp::core::session_local<fixpp::otel::trace_context> trace_slot_;  // [2d §4.6]

    // Lifecycle state for the idempotent three-state close model (I-10);
    // never-opened vs open vs closing vs closed(drained).
    enum class lifecycle : std::uint8_t {
        never_opened = 0,
        open = 1,
        closing = 2,
        closed_drained = 3,
    };
    lifecycle state_ = lifecycle::never_opened;

    // Phase-1 flush seam (D-16). Default-empty: a graceful close with no
    // installed hook simply skips phase-1 flush. 007 placeholder retained
    // here for the scripted seam-5 test double; 008's A1 close-path dispatch
    // (via `store_->flush_hook()` returning a typed `flush_hook_fn`) is wired
    // by T032 in Phase 4 alongside this field, NOT in place of it (the
    // typed-thunk pointer captured below is the live mechanism; the
    // `close_flush_hook_` std::function remains for 007's scripted scoping).
    close_flush_hook close_flush_hook_;

    // ── 008-message-store ownership wiring (T011 / FR-005 / FR-025 /
    //    FR-026) ────────────────────────────────────────────────────────────
    //
    // store_arena_resource_ is the engine-provided dedicated PMR resource
    // whose lifetime matches the store instance — peer of session_arena_,
    // NOT a sub-resource (FR-026 "persisted bytes outlive any per-session-
    // arena reset cadence"). Default upstream is std::pmr::get_default_resource().
    // Used as the 3rd `mr` argument to MessageStoreFactory::make() at open()
    // when the caller's MemoryStore::Config::store_resource is null.
    //
    // store_ is bound at open() if cfg_.store_factory is non-null (the
    // 007-baseline smoke path leaves it null; 005's FSM open() will require
    // it). N1 unique ownership: no sharing across sessions, no mid-session
    // swap (FR-025; [arch §5.6]).
    //
    // DESTRUCTION ORDER (CRITICAL): store_ MUST destruct BEFORE
    // store_arena_resource_ — the store frees back to this resource on its
    // own dtor. Member declaration order dictates the destruction order
    // (reverse of declaration); store_ is declared AFTER store_arena_resource_
    // here.
    std::pmr::monotonic_buffer_resource store_arena_resource_;
    std::unique_ptr<MessageStore> store_;

    // A1-pinned graceful-close hook (FR-028 / I-17 / Opus N3-P2-1). Read
    // ONCE from store_->flush_hook() at open() — engine-internal factory-
    // type tag. Null when no store wired OR when the concrete impl does
    // not satisfy detail::has_flush_for_session_close (MemoryStore path).
    // Dispatched at close(graceful) by T032; close(terminal) skips entirely.
    MessageStore::flush_hook_fn close_flush_hook_a1_ = nullptr;

    // Root cancellation signal (T039). close()'s phase 2 and drive_reconnect's drain
    // fire cancellation_type::total on this, and it reaches only what is bound to
    // root_cancellation_slot(). 103 (research D1) requires every binder of that slot to
    // be a spawn of the liveness loop; transport I/O, mutex acquires, sends, the reconnect,
    // the Logout phase and callback chains must not bind it. The comments that rely on
    // this point here. Re-derive the binders with
    // `command grep -n 'root_cancel_.slot()\|root_cancellation_slot()' src include`;
    // cell RS-1 (tasks T014 (a), T134) checks the set, with a seeded binder as its
    // known positive.
    asio::cancellation_signal root_cancel_;

    // Idempotent THREE-STATE close (I-10): the FIRST close() runs the body
    // and caches its result here; a concurrent/subsequent call while
    // state_==closing observes the SAME in-flight result (no error, no side
    // effects) by awaiting this shared slot rather than re-running phase 1/2.
    std::shared_ptr<std::optional<fixpp::core::expected_t<void>>> close_result_;

    // ── 005-session-establishment-fsm FSM state field (T016) ─────────────────
    // Current FSM state; single-writer on the per-session strand (data-model E2).
    // Initialised to NotConnected; transitions wired per user story (Phase 3–6).
    // Separate from the lifecycle state_ above (that tracks open/close lifecycle;
    // this tracks the FIX protocol state).
    fsm_state fsm_state_ = fsm_state::NotConnected;

    // 070-fix44-closeout S-030 (FR-007): peer's advertised MaxMessageSize(383),
    // parsed from its inbound Logon. Observability only (no outbound guard here).
    std::optional<std::uint32_t> peer_advertised_max_message_size_;

    // 093-inbound-frame-dispositions (data-model E-2): the session's one inbound
    // limit L, set by open() from inbound_limit_for(cfg_) (src/session/inbound_limit.hpp).
    // 0 until open() runs.
    std::uint32_t inbound_limit_ = 0;

    // 093 (contract C-3 I-2): the spill witness, the upstream of the parse buffer's and
    // the carry's monotonic resources. It counts every request that reaches it (every
    // allocation past the buffer or the carry block), then forwards it to
    // fixpp::detail::arena_upstream(): null on every lane except MSVC's debug STL, where
    // the request is served from the heap. mutable: validate_inbound_ is const.
    class spill_witness final : public std::pmr::memory_resource {
    public:
        [[nodiscard]] std::uint64_t spills() const noexcept {
            return spills_.load(std::memory_order_relaxed);
        }

    private:
        void* do_allocate(std::size_t bytes, std::size_t alignment) override;
        void do_deallocate(void* p, std::size_t bytes, std::size_t alignment) override;
        [[nodiscard]] bool do_is_equal(
            std::pmr::memory_resource const& other) const noexcept override;
        std::atomic<std::uint64_t> spills_{0};
    };
    mutable spill_witness parse_spill_witness_;

    // 093 (data-model E-2): the per-session parse buffer B(L), allocated once by open()
    // from session_arena_ (inbound_parse_block_) and released at destruction. Every
    // inbound parse builds a fresh monotonic_buffer_resource over inbound_parse_buf_,
    // upstream parse_spill_witness_, with inbound_entry_cap_ = N(L) as its entry cap.
    // The span is the whole block except under session_test_access's shrink.
    std::span<std::byte> inbound_parse_block_;
    std::span<std::byte> inbound_parse_buf_;
    std::size_t inbound_entry_cap_ = 0;

    // 093 (data-model E-2, plan OD-13): the read pump's carry, allocated once by open()
    // and borrowed by run_read_pump through session_engine_access. One block from
    // cfg_.framer_carry_arena (carry_arena_), a monotonic resource over exactly that
    // block (upstream parse_spill_witness_), and the carry over that resource, whose
    // noexcept constructor's reserve the block serves. ~Session releases them in
    // reverse order. 093 supersedes the pump-local carry of 015 T015.
    std::pmr::memory_resource* carry_arena_ = nullptr;
    std::span<std::byte> carry_block_;
    std::optional<std::pmr::monotonic_buffer_resource> carry_resource_;
    std::optional<fixpp::wire::pmr_carry_buffer> carry_;

    // 093 (data-model E-4): the count garbled_frame_count() reads. Written only by
    // note_garbles_, on the session strand, with relaxed ordering.
    // Placement condition: the count is monotonic per SessionId for the engine's life
    // only while the engine builds one Session per SessionEntry per Engine::start().
    // Re-derive before relying on it: read what follows the run_read_pump call in
    // run_accept_loop and in run_connect_loop (src/session/engine.cpp), and the
    // lifecycle note above `class Engine` (include/fixpp/session/engine.hpp). If a
    // Session ever serves a second connection, this placement must be re-derived.
    std::atomic<std::uint64_t> garbled_frames_{0};

    // The rate state of a session log record written at most once per max(HeartBtInt, 1 s) on
    // effective_clock_: whether one has been written, the earliest time of the next, and the
    // occurrences suppressed since the last. One instance per record; admit_log_record_ is its
    // only writer. 105 (research D8; data-model E-7) hoists the struct to
    // detail/log_rate_gate.hpp, so the engine's accept loop holds one too; the name stays.
    using log_rate_gate = detail::log_rate_gate;
    // Admits a record now, returning the occurrences suppressed since the previous one (and
    // starting the next window), or counts `occurrences` as suppressed and returns nullopt.
    [[nodiscard]] std::optional<std::uint64_t> admit_log_record_(
        log_rate_gate& gate, std::uint64_t occurrences) noexcept;

    // 093 (data-model E-12): the logger, resolved once at open() from
    // cfg_.logger_override, else the engine's; null when neither is set. And the
    // garble log's rate state (a log_rate_gate since 101): whether a garble record has been
    // written, the earliest time of the next one on effective_clock_, and the regions of
    // rate-suppressed summaries since the last record (plan OD-21).
    std::shared_ptr<fixpp::log::Logger> logger_;
    log_rate_gate garble_log_gate_;

    // note_garbles_ — 093 (data-model E-4, E-12): accounts one summary of disregarded
    // inbound bytes. Reached from the engine through session_engine_access (the read
    // pump after a feed, the accept loop once after open()) and from contract C-2 step
    // 1. Adds `regions` to the count; when regions > 0 it emits one
    // session_event_garbled_frame and writes a garble log record, at most one per
    // max(HeartBtInt, 1 s). Session strand only.
    void note_garbles_(fixpp::wire::garble_summary const& g) noexcept;

    // 101-inbound-reject-fidelity D7 (FR-007), the outbound-ceiling record: a Reject that exceeds
    // kSendFrameBytes even without 372, or a BusinessMessageReject that exceeds it with 372, is not
    // sent, and writes one session log record per max(HeartBtInt, 1 s) on effective_clock_, as the
    // garble record does. One rate state and one suppressed count serve both message types (one
    // cause), never reset, so they carry across connections. The record names the type not sent,
    // the inbound MsgType's length (never its bytes) and the count suppressed since the last one.
    log_rate_gate reply_ceiling_log_gate_;
    void note_reply_over_ceiling_(bool business_reject, std::size_t ref_msg_type_len) noexcept;

    // 093-inbound-frame-dispositions (FR-013, data-model E-12): a frame over L was
    // refused at framing once this Session exists. Writes one FIXPP_SLOG record with
    // the failure kind and L; the read pump then closes the session terminally.
    // Reached through session_engine_access.
    void note_frame_too_large_() noexcept;

    // 093 (data-model E-6): true once the session has first entered Active. Set by
    // record_state_transition_ on that entry, whether or not an application is attached
    // (onLogon_fired_ latches only with one), and never cleared. The read pump stops
    // testing the establishment deadline once it is set. Written and read on the
    // session strand.
    // Placement condition: as garbled_frames_ above; a Session reused for a second
    // connection would need this reset when the transport is installed.
    bool reached_active_ = false;

    // note_establishment_timeout_ — 093 (data-model E-5, E-12; contract C-4): the
    // establishment deadline passed before the first Active. Emits
    // session_event_establishment_timeout and writes one log record carrying
    // logon_timeout_ms. Reached from the read pump through session_engine_access, just
    // before it closes the session. Session strand only.
    void note_establishment_timeout_() noexcept;

    // ── FR-004 / D-2 — FSM transition ring-buffer (capacity 16) ──────────────
    // Stores the last ≤16 fsm_state values recorded via record_state_transition_.
    // Written exclusively via record_state_transition_; ring wraps at index 16.
    // fsm_visit_count_ saturates at UINT8_MAX to avoid overflow; the write index
    // is tracked separately (fsm_visit_write_idx_) so the ring keeps rotating
    // even after fsm_visit_count_ saturates (F-13 fix).
    std::array<fsm_state, 16> fsm_visit_history_{};
    std::uint8_t fsm_visit_count_ = 0;
    std::uint32_t fsm_visit_write_idx_ = 0;

    // FR-004 / D-2 — route every FSM transition through this helper so the
    // ring-buffer is always in sync with fsm_state_.
    void record_state_transition_(fsm_state new_state) noexcept;

    // ── 019 T016 — lifecycle callback fire-once guards ────────────────────────
    //
    // onLogon_fired_ and onLogout_fired_ are set BEFORE the respective callback
    // is invoked, providing the INV-7 once-per-session guarantee across all three
    // converging onLogout exit paths:
    //   graceful close → record_state_transition_(Disconnected)
    //   terminal close → record_state_transition_(Disconnected)
    //   callback-threw → close(terminal) → record_state_transition_(Disconnected)
    // Both flags are checked inside record_state_transition_ so only ONE function
    // must be updated when new paths reach Disconnected.
    //
    // lifecycle_cb_threw_: set to true if a lifecycle callback (onLogon) threw.
    // record_state_transition_ is noexcept so it cannot propagate; callers that
    // transition TO Active check this flag and call close(terminal) if set.
    // (onLogout throws during a Disconnected transition — no further close needed.)
    // [019-app-callbacks T016; FR-009; data-model.md INV-7; research D3]
    bool onLogon_fired_ = false;
    bool onLogout_fired_ = false;
    bool lifecycle_cb_threw_ = false;

    // ── 029-persistent-seqnum-hydrate strand-confined flags (T005) ───────────
    //
    // hydrated_: true once ensure_hydrated_() has completed successfully (one-shot
    //   latch; set only after both reads + SeqnumManager::hydrate() succeed — D-9 /
    //   INV-H6 / C2.1). A transient read failure leaves it false so the next
    //   reconnect retries.
    // hydrating_: re-entrancy guard for ensure_hydrated_(); cleared on every exit of
    //   that function, an exception among them, so a failed hydrate is not sticky
    //   (C2.1 / D-9; `.specify/536-537-538-recovery-liveness.md` §9, D-CAN-1).
    // store_is_persistent_: captured ONCE at open() inside the if(cfg_.store_factory)
    //   branch from cfg_.store_factory->yields_persistent_store() (C2.2 / D-10).
    //   Null-store path leaves it false (default). When false, ensure_hydrated_()
    //   skips the read and persist_inbound_advance_() skips the write (INV-H4).
    // All three are strand-confined (single-writer on the per-session strand).
    // Additive POD bools; no new include — [const §XV.9] closure unaffected.
    bool hydrated_ = false;
    bool hydrating_ = false;
    bool store_is_persistent_ = false;

    // 032-initiator-reset-outbound-advance: latched emit-time fact that fixpp
    // actually emitted 141=Y in its initiator Logon (= initr_reset_seqnum at
    // session.cpp's initr_reset_seqnum). Unconditionally assigned on every initiator-Logon emit
    // (overwrites false when no 141=Y → stale-across-reconnect is structurally
    // impossible). Consumed one-shot on the peer_ack_sent_reset_flag arm.
    // Strand-confined; additive POD bool; no new include. [contract C4, data-model]
    bool own_logon_sent_reset_flag_ = false;

    // ── 033 T008 / data-model E2 — negotiated FIXT application version ────────
    // Set once at inbound FIXT Logon parse (after 1137 resolves and is verified
    // serviceable — FR-004/FR-004a). Strand-confined (single-writer on the session
    // strand, [const §XI.4]). Stays Unknown for FIX.4.x sessions throughout their
    // lifetime. Exposed via negotiated_version_profile() (public).
    // [033 data-model.md E2; INV-FIXT-2]
    fixpp::dict::application_version negotiated_appl_version_ =
        fixpp::dict::application_version::Unknown;

    // ── 033 T006 / data-model E2 — engine-built application version registry ──
    // Non-owning nullable handle to the Engine's engine-lifetime version_registry.
    // Null when Session is constructed without an engine (test paths, FIX.4.x
    // sessions that never need serviceability checks).
    // Captured in the Session ctor; never swapped mid-session.
    // The full type is forward-declared above; version_registry.hpp is included
    // only in session.cpp ([const §XV.9] — avoids dragging any dict internals
    // into the awaitable closure). [033 data-model.md E2; research R2 threading]
    const fixpp::dict::version_registry* app_version_registry_ = nullptr;

    // ── 041-validation-gate-wiring T014 — opt-in inbound validator ───────────
    //
    // Built once at open() when cfg_.validate_inbound_messages == true and
    // cfg_.dictionary is non-null (the fail-closed config gate T004 in
    // Engine::register_session guarantees this invariant for engine-managed
    // sessions; open() also guards directly so raw-Session construction paths
    // are covered). Null when validation is disabled (default path) — no
    // validator construction/invocation on the default inbound path (FR-002 /
    // SC-005 / [const §XV.1]).
    //
    // Held as unique_ptr to keep validator.hpp (which includes dict/table_view.hpp
    // and owns std::vector-backed tables) OUT of the awaitable closure via the
    // forward-declaration above ([const §XV.9]). The out-of-line dtor in
    // session.cpp provides the delete expression where the full type is visible.
    // [041 T014; data-model E-2; research R-2; [const §VIII.5]/§XV.1]
    //
    // 099-fixt-appl-version-validation (data-model E-6): stays null on a FIXT session, whose
    // validators live in routes_. Every reader goes through session_route_.
    std::unique_ptr<fixpp::wire::dictionary_driven_validator> validator_;

    // ── 066-dict-backed-inbound-parse T002 — inbound dict-membership table ──
    //
    // Resolved ONCE in open(), immediately after the non-null-dictionary guard
    // (session.cpp's inbound_tv_ assignment). Mirrors the validator's owned table_view (above /
    // session.cpp's validator_ assignment).
    // Stable-address referent (data-model.md "Session inbound table_view"): the
    // dict-backed Parser ctor stores std::addressof of the POINTEE (parser.hpp),
    // so the pointee's address must not move for the session lifetime — a
    // heap-owned object held by shared_ptr and never reseated per message
    // satisfies this at least as strongly as the former std::optional member did
    // (the address is now independent of the Session object itself).
    //
    // fixpp#215 item 1 (Option C) — shared_ptr, not std::optional-by-value: the
    // view is built by whoever gets there FIRST and then SHARED, instead of
    // every consumer walking the same Dictionary again. open() adopts
    // cfg_.dict_snapshot's table (via fixpp::dict::shared_dictionary_view, which
    // shares the table's own owner, not the snapshot — fixpp#495 D-4) when
    // the config supplies one (the C-ABI path, which needs the same view for
    // its outbound commit path) and otherwise builds one itself. Either way the
    // Session owns a strong reference for its whole lifetime, so the pointee
    // outlives every Parser built over it.
    //
    // fixpp#495: the owner object of every view parse_and_dispatch_ hands an
    // application — the OWNER-OBJECT RULE at Parser's owned-route constructor
    // (parser.hpp; note §3.1) applies. This site's fact: written only in open(),
    // before `state_ = lifecycle::open`, after which open()'s first check makes
    // further writes unreachable. Re-check with
    // `grep -n "inbound_tv_ *=" src/session/session.cpp`.
    //
    // Invariant: open() hard-fails (invalid_session_config) when
    // cfg_.dictionary is null, BEFORE this member is built — so
    // inbound_tv_ is GUARANTEED non-null whenever parse_and_dispatch_
    // runs (both callers, fire_to_admin_ and the receive loop, only run on a
    // successfully-opened session). open() is single-invocation per session
    // (state_ != never_opened rejects a second call) and reconnection is
    // driven by ReconnectFsm::drive_reconnect_attempt(), which does NOT
    // re-invoke open() — so no rebuild-during-parse hazard exists.
    //
    // 099-fixt-appl-version-validation (data-model E-6): on a FIXT session it is a copy of S's
    // owner from routes_, unless cfg_.dict_snapshot supplies it, and this session walks nothing
    // for it. A failed open() may leave it set; a retry reassigns it while no view exists.
    std::shared_ptr<const fixpp::dict::table_view> inbound_tv_;

    // ── 099-fixt-appl-version-validation (data-model E-1, E-6) — the route set ─
    //
    // Written in open() before the first observable mutation, read on the session's strand with
    // no lock. A failed open() leaves state_ at never_opened, and a retry keeps what is here.
    struct route_entry {
        // The parse route's owner object, under the owner-object rule at Parser's owned-route
        // constructor: an entry of routes_, or &inbound_tv_ on a non-FIXT session.
        std::shared_ptr<const fixpp::dict::table_view> const* owner = nullptr;
        // Null only when not validating, on a non-FIXT session.
        fixpp::wire::dictionary_driven_validator const* validator = nullptr;
        // S's table when this route's table is not S's, else null.
        fixpp::dict::table_view const* envelope = nullptr;
    };
    // begin_string is FIXT.1.1. Set ahead of open()'s FIXT check, so the registry and the default
    // are guaranteed only behind a successful open().
    bool fixt_routing_ = false;
    // Adopted from the Engine through session_engine_access::adopt_routes, or built in open() on
    // a directly constructed session. Null on a non-FIXT session.
    std::shared_ptr<const detail::fixt_route_set> routes_;
    // S's entry on a FIXT session; {&inbound_tv_, validator_.get(), nullptr} on any other.
    route_entry session_route_{};
    // One per application_version, indexed by its value, by data-model E-6's slot rule. A null
    // owner is a miss. An enumerator appended after vlatest must move this line.
    std::array<route_entry, static_cast<std::size_t>(fixpp::dict::application_version::vlatest) + 1>
        app_routes_{};
    // What judges an admin frame, by data-model E-6's transport route.
    route_entry transport_route_{};
    // Selection's read of the negotiated version, outside the establishment arms only.
    // negotiated_appl_version_ keeps its own writes (FR-027).
    fixpp::dict::application_version route_negotiated_ = fixpp::dict::application_version::Unknown;

    // data-model E-10: a peer's Message Type Defaults, written and read as route_negotiated_ is.
    // Sorted by MsgType. One block per FIXT session, reserved in open(), so no Logon grows it, and
    // empty on a non-FIXT session.
    struct msg_type_default {
        char msg_type[8]{};  // NOLINT(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays)
        std::uint8_t len{};
        fixpp::dict::application_version version;
    };
    static constexpr std::size_t kMaxMsgTypeDefaults = 256;
    static constexpr std::size_t kMaxMsgTypeDefaultBytes = sizeof(msg_type_default::msg_type);
    std::vector<msg_type_default> msg_type_defaults_;

    // What S3's block answers a Logon: on 1137 (data-model E-7's S3) or on its group (E-10's
    // endings).
    struct logon_group_refusal {
        int reason;
        int ref_tag;
    };
    // S3's decision, synchronous: the version 1137 resolved to, or the refusal. Each role's arm
    // calls it at its own place, under its own gate.
    [[nodiscard]] std::expected<fixpp::dict::application_version, logon_group_refusal>
    logon_appl_version_(std::optional<std::string_view> default_appl_ver_id,
                        std::span<const std::byte> frame) const noexcept;
    [[nodiscard]] std::optional<logon_group_refusal> refuse_msg_type_defaults_(
        std::span<const std::byte> frame) const noexcept;
    // The record site's half: clears, then keeps the subset E-10 names.
    void record_msg_type_defaults_(std::span<const std::byte> frame) noexcept;
    // Selection's step 6: the MsgType's entry, or Unknown. A binary search, no heap.
    [[nodiscard]] fixpp::dict::application_version msg_type_default_for_(
        std::string_view msg_type) const noexcept;

    // data-model E-7: one frame's route, chosen once at arm entry.
    enum class route_refusal : std::uint8_t { none, empty_value, unknown_value, no_dictionary };
    struct inbound_route {
        route_entry entry;
        // Unknown: admin, non-FIXT, establishment arm, or not resolved.
        fixpp::dict::application_version resolved = fixpp::dict::application_version::Unknown;
        route_refusal refusal = route_refusal::none;
        bool application = false;  // the third field's MsgType is not admin
        bool header_1128 = false;  // the peek saw 1128 before stopping
    };
    // Fills app_routes_ and transport_route_ from routes_. Precondition: session_route_ is S's
    // entry and routes_ is set.
    void bind_fixt_routes_() noexcept;
    // Selection, data-model E-7's steps. It decides nothing on its own: a refusal is the arm's to
    // act on, and only a validating session does.
    [[nodiscard]] inbound_route select_route_(std::span<const std::byte> frame,
                                              bool establishment_arm) const noexcept;
    // The table an establishment arm's interpret_logon reads with: the transport route's on FIXT.
    [[nodiscard]] std::shared_ptr<const fixpp::dict::table_view> const& interpret_logon_table_()
        const noexcept {
        return fixt_routing_ ? *transport_route_.owner : inbound_tv_;
    }
    // A FIXT session whose open() refused ahead of the route block, or in it. It holds no route,
    // so on_inbound_active_ disregards the frame before any arm reads one. session_route_.owner is
    // the first route member open() writes, and nothing in that block can fail after it.
    [[nodiscard]] bool fixt_routes_unbound_() const noexcept {
        return fixt_routing_ && session_route_.owner == nullptr;
    }

    // ── 029-persistent-seqnum-hydrate awaitable declarations ─────────────────
    //
    // ensure_hydrated_(): one-shot cold-open hydration gate (C2.1–C2.7).
    //   apply_inbound_seed: true → apply *in_r from the store; false → keep next_inbound
    //   at construction value seqnum_min (withheld on reset-Logon paths — RC-1 / C2.4).
    //   force: when true, bypass the one-shot hydrated_ latch and re-read the store.
    //   Used by refresh_on_logon (025) at each reconnect to adopt the store's counters
    //   unconditionally (store-wins, up or down — INV-RoL-4).  Default false preserves
    //   the pre-025 byte-identical cold-open behaviour.
    // persist_inbound_advance_(): site-keyed durable inbound +1, invoked after each
    //   delivering callback at every check_inbound-success site (C3). 104 (contract RR-4):
    //   once the receipt marker is `reached` it returns success with no store call.
    // 093 plan OD-26: `arm` is a Logon arm caller's expected state, for the Disconnected
    // write that follows a failed store operation (disconnect_unless_superseded_).
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> ensure_hydrated_(
        bool apply_inbound_seed, bool force = false,
        std::optional<fsm_state> arm = std::nullopt) noexcept;
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> persist_inbound_advance_(
        std::optional<fsm_state> arm = std::nullopt) noexcept;
    // consume_rejected_seqnum_(): fixpp#423 — an in-sequence message answered by a
    //   Reject before the seqnum gate consumes its MsgSeqNum (advance + persist).
    // close_filled_resend_gap_(): exit AwaitingResend once next_inbound passes the gap end;
    //   while the resend stays outstanding, refresh the instant its deadline counts from
    //   (fixpp#537; .specify/536-537-538-recovery-liveness.md, D-537-5).
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> consume_rejected_seqnum_(
        seqnum_t seq, std::string_view msg_type) noexcept;
    // 109 (FR-005; data-model E-6): the number a Reject of this frame consumes, for
    // consume_rejected_seqnum_ and for the resend gap deadline's "will not advance" test, so that
    // the two agree: `raw_34` as a number; NextNumIn when it is unreadable and the frame, not a
    // Logout, may advance it (SessionConfig::advance_on_unreadable_seqnum, Active,
    // unreadable_can_be_expected_); else 0. `raw_34` is the 34 the refusal names, which is not
    // always hdr's. A caller reads it after its last suspension before the consume.
    [[nodiscard]] seqnum_t rejected_seqnum_(
        std::string_view raw_34, fixpp::session::detail::FrameHeader const& hdr) const noexcept;
    // 109 (FR-017; data-model E-7, `unreadable_can_be_expected_`): whether a frame with an
    // unreadable 34 can be the message at NextNumIn. It reads what the frames before this one left
    // in the three members below.
    [[nodiscard]] bool unreadable_can_be_expected_(
        fixpp::session::detail::FrameHeader const& hdr) const noexcept;
    void close_filled_resend_gap_() noexcept;

    // ── 013 FR-035 — SessionEvent ring-buffer (capacity kSessionEventRingCapacity=16) ──
    // Stores the most recent ≤16 SessionEvent values emitted via emit_event().
    // Written exclusively from the per-session strand ([const §XI.4]).
    // Ring wraps at kSessionEventRingCapacity; membership-witness semantics
    // (NOT chronologically ordered). [data-model §E-6]
    std::array<SessionEvent, kSessionEventRingCapacity> recent_events_{};
    std::size_t events_count_ = 0;
    std::size_t events_write_idx_ = 0;

    // 013 FR-035 — emit a SessionEvent into recent_events_. Called from the
    // per-session strand only ([const §XI.4]). Body wired in Phase 5 T040;
    // declaration here satisfies Phase 2 (link-green via session.cpp stub).
    void emit_event(SessionEvent ev) noexcept;

    // 019 T014 — fire toAdmin for an engine-originated admin emit (FR-008/010).
    // Called BEFORE store_then_emit at every admin message build site (Logon/
    // Logout/Heartbeat/TestRequest/ResendRequest/SequenceReset). Inspect-only —
    // admin is NOT vetoable. On throw: terminal-close + records app_callback_threw
    // (throw→terminal-close is handled by the caller after this returns false).
    // Returns true if toAdmin completed normally (or no Application registered);
    // returns false if the callback threw (caller must terminal-close + return error).
    // Called directly on the session strand ([research D3; FR-008/010]).
    [[nodiscard]] bool fire_to_admin_(std::span<const std::byte> frame) noexcept;

    // parse_and_dispatch_'s value: whether the callback ran. Private; it never
    // leaves the session. [092 data-model E-3]
    enum class dispatch_outcome : std::uint8_t {
        dispatched,    // the callback ran and returned normally
        parse_failed,  // the re-frame or the parse failed; the callback did not run
    };

    // parse_and_dispatch_ — dedup helper: build a stack parse arena, re-frame +
    // parse `frame` into a MessageView<Index>, build the SessionId, open a
    // callback_dispatch_scope, and return invoke_callback_safe(cb(view, sid)).
    // On parse failure (Framer or Parser): returns dispatch_outcome::parse_failed and
    // the callback does not run. A call over bytes received from the peer (a late
    // inbound site) closes the session on it through close_on_late_parse_failure_; a
    // call over a frame fixpp built ignores it. Superseded decision: a parse failure
    // used to return success ("skip, not fatal"); 092-garbled-frame-reject contract
    // C-6 (owner ruling O-2) replaced it.
    // `arena_bytes` is explicit so each call site documents its sizing choice.
    // [const §VIII.5] (stack-only, no heap); [019-app-callbacks T014/T011/T013/T016;
    // 092 data-model E-3, contract C-6]
    template <class CB>
    [[nodiscard]] fixpp::core::expected_t<dispatch_outcome> parse_and_dispatch_(
        std::span<const std::byte> frame, std::size_t arena_bytes, CB&& cb) noexcept;

    // 093-inbound-frame-dispositions (data-model E-2, contract C-3): the overload every
    // late inbound site calls. It parses over the session's parse buffer B(L) instead
    // of a stack arena, under the entry cap N(L), reserving the frame's entries up
    // front; the admin and outbound sites keep the overload above (C-3 I-6). The tag
    // keeps the two overloads apart at each call site.
    struct inbound_parse_t {
        explicit inbound_parse_t() = default;
    };
    static constexpr inbound_parse_t inbound_parse_buffer{};
    // 099-fixt-appl-version-validation (research R-7): it parses with the frame's route, so the
    // view a receive callback reads was split by the one table that judged the frame.
    template <class CB>
    [[nodiscard]] fixpp::core::expected_t<dispatch_outcome> parse_and_dispatch_(
        std::span<const std::byte> frame, inbound_parse_t /*tag*/, inbound_route const& route,
        CB&& cb) noexcept;

    // close_on_late_parse_failure_ — 092-garbled-frame-reject contract C-6: the one
    // action every late inbound parse site takes when its parse fails (a
    // parse_and_dispatch_ parse_failed outcome, or a validate_inbound_ parse_failed
    // outcome). Closes the session terminally and sends nothing; the caller returns
    // its result without invoking the receive callback. It does not undo what ran
    // at the call site before the parse.
    // [092 data-model E-3; contract C-6; research R-4; spec FR-016]
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>>
    close_on_late_parse_failure_() noexcept;

    // 041-validation-gate-wiring T010 — carries a mapped
    // SessionRejectReason(373) and an optional RefTagID(371) through to the
    // Reject builder. 108 (B65/B106) D3 supersedes 019's reasonless overload (RefTagID 0,
    // SessionRejectReason 3): it is removed, so every caller names its 373. validate() returns a
    // wire_* error; the caller maps it via wire_error_to_session_reject_reason()
    // and passes the result here. ref_tag_id == 0 → 371 omitted.
    // [041 T010; data-model E-4; RC-C]
    // arm: a Logon arm caller's expected state (093 plan OD-26), passed to
    // store_then_emit and to the Disconnected write after a failed emit.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> emit_session_reject_(
        seqnum_t ref_seq, std::string_view ref_msg_type, int reason, int ref_tag_id = 0,
        std::string_view text = {}, std::optional<fsm_state> arm = std::nullopt) noexcept;

    // dispose_unparseable_ — 092-garbled-frame-reject (fixpp#507) contract C-2: the
    // disposition of a frame the header scan could not read (hdr.fault is set). Each
    // on_inbound_frame state arm calls it only on that branch, right after its scan
    // and before any guard, then returns. It reads only hdr.fault,
    // hdr.fault_length_tag, hdr.msg_type_is_third, hdr.fault_ref_seq_num and
    // hdr.fault_ref_msg_type (contract C-3 I-1). `state` is the arm's FSM state.
    // [092 contract C-1 step 3, C-2; data-model E-2; research R-3]
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> dispose_unparseable_(
        fixpp::session::detail::FrameHeader const& hdr, fsm_state state) noexcept;

    // validate_inbound_ — synchronous dedup helper (041 simplify-triage FIX-1/FIX-2 +
    // per-message coroutine-frame alloc fix):
    // Parse `frame` over the session's parse buffer B(L) (093, data-model E-2), run
    // session_route_.validator->validate(), and return the rejection decision WITHOUT emitting.
    //
    // Returns validate_outcome::pass when validation passes — caller continues
    // normally.
    // Returns validate_outcome::reject, with the RejectDecision, when a violation is
    // found; caller must co_await emit_session_reject_(parse_seqnum(hdr.msg_seq_num),
    //   hdr.msg_type, v.reject.reason, v.reject.ref_tag_id) inline.
    // Returns validate_outcome::parse_failed when the re-frame or the parse fails;
    // the caller closes the session through close_on_late_parse_failure_. Superseded
    // decision: that case used to return nullopt, read as "validation passes";
    // 092-garbled-frame-reject contract C-6 (owner ruling O-2) replaced it.
    //
    // SYNCHRONOUS — no co_await, no sub-coroutine frame allocated on the pass path.
    // PRECONDITION: cfg_.validate_inbound_messages && session_route_.validator must hold
    // (callers guard this — do NOT call without the guard).
    // PRECONDITION: hdr.msg_type != "5" (the Logout's exemption, checked by the caller).
    // 108 (B65) FR-009 supersedes 041 FR-004 / I-5's 35=3 exemption at the Active arm; the
    // establishment arms still skip 35=3 before calling.
    // [041 T014; data-model E-4; SC-005 zero-cost default-path; const §VIII.5;
    // 092 data-model E-3]
    struct RejectDecision {
        int reason = 0;
        int ref_tag_id = 0;
        // 099-fixt-appl-version-validation (data-model E-7, research R-9): a refusal of
        // refuse_active_frame_ names the third field's value as RefMsgType, which also keys the
        // consume, and the first 34 as RefSeqNum: the Active arm reads hdr.fault_ref_msg_type and
        // hdr.fault_ref_seq_num. Set on every session that refusal runs on (101 D5: non-FIXT
        // too), since msg_seq_num is last-wins. False everywhere else, and the arm reads
        // hdr.msg_type and hdr.msg_seq_num.
        bool names_third_field = false;
    };
    enum class validate_outcome : std::uint8_t { pass, reject, parse_failed };
    struct InboundValidation {
        validate_outcome outcome = validate_outcome::pass;
        RejectDecision reject{};  // meaningful only when outcome == reject
    };
    [[nodiscard]] InboundValidation validate_inbound_(
        std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route) const noexcept;
    // 099-fixt-appl-version-validation (data-model E-7): A1 and A2, the Active refusals, ahead of
    // the exemption of Reject and Logout; 101 D5: the repeat refusal on every validating session,
    // the 1128 refusal on a FIXT one.
    [[nodiscard]] InboundValidation refuse_active_frame_(
        std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route) const noexcept;
    // 099-fixt-appl-version-validation (data-model E-7's S1, FR-029, FR-005): an establishment arm
    // ends a validating FIXT session on an application frame; 101 D6: and any session on a frame
    // with two MsgTypes.
    [[nodiscard]] bool establishment_frame_refused_(
        inbound_route const& route, fixpp::session::detail::FrameHeader const& hdr) const noexcept;
    // 099-fixt-appl-version-validation (data-model E-7's S2, FR-010): a validating FIXT session
    // disconnects on a gate Reject of a Logon that names one of these tags.
    [[nodiscard]] bool logon_reject_disconnects_(fixpp::session::detail::FrameHeader const& hdr,
                                                 int ref_tag_id) const noexcept;

    // fixpp#544 (B35 Phase 4, `.specify/544-hot-path-zero-alloc.md` §2.2): on_inbound_frame's
    // split. on_inbound_frame is a non-coroutine that returns the Active arm's awaitable.
    // on_inbound_cold_ and on_inbound_active_slow_ are non-coroutines that return a sub-arm's
    // awaitable and pass `tic` on to it. on_inbound_active_ is the entry arm and declares `tic`
    // itself. inbound_sending_time_ok_ is synchronous. Every coroutine member below that takes
    // `tic` starts with FIXPP_INBOUND_SPLIT_ENTRY(tic), the callee half of the b3 boundary
    // defined in src/session/session.cpp. `tic` is the caller's saved throw_if_cancelled value.
    // Members taking `hdr` or a view are awaited directly by the arm that owns that storage.
    using inbound_result_t = asio::awaitable<fixpp::core::expected_t<void>>;
    using inbound_continue_t = asio::awaitable<std::optional<fixpp::core::expected_t<void>>>;
    [[nodiscard]] inbound_result_t on_inbound_active_(std::span<const std::byte> frame) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_cold_(bool tic,
                                                    std::span<const std::byte> frame) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_drained_(bool tic) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_not_connected_(
        bool tic, std::span<const std::byte> frame) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_logout_sent_(
        bool tic, std::span<const std::byte> frame) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_logon_sent_(
        bool tic, std::span<const std::byte> frame) noexcept;
    // The Logon path's mTLS CompID-authorisation gate, both its arms: false when it
    // refuses the identity (its event emitted, a live identity consumed; the caller records
    // Disconnected), true when it admits it or the session is not mTLS. Its callers, both Logon
    // arms (104): `git grep -n 'logon_identity_admitted_()' -- src`.
    [[nodiscard]] bool logon_identity_admitted_() noexcept;
    // 106 (research D1 item 2; data-model E-1): the identity decision a Logon arm's
    // validate-first Reject is held behind. True when an identity gate that applies refuses:
    // the mTLS half (mtls_ca or mtls_pinned, either role) evaluates the mTLS gate's arms with
    // no event and nothing consumed; the credentials half (the acceptor, whatever its security
    // profile) reads Username(553) and Password(554) through interpret_logon, refuses what
    // authorize_logon refuses, and refuses a frame interpret_logon refuses when
    // has_logon_validator(). A refusal then runs the consuming mTLS gate, for its event. Its
    // locals stay in its own frame, so none enters an arm's coroutine frame (104 T093).
    [[nodiscard]] bool logon_identity_refuses_(std::span<const std::byte> frame);
    // 106 (research D1 item 2): both Logon arms' test before a validate-first Reject. True when
    // the arm ends with nothing written: logon_identity_refuses_() refuses, or the Reject ends the
    // arm (logon_reject_disconnects_) and the consuming gate (logon_identity_admitted_()) refuses.
    // Evaluated in that order, short-circuiting, so the consuming gate runs only on the second
    // branch. Synchronous, so none of its locals enters an arm's coroutine frame (104 T093).
    [[nodiscard]] bool held_reject_refused_(std::span<const std::byte> frame,
                                            fixpp::session::detail::FrameHeader const& hdr,
                                            int ref_tag_id);
    // 106: the mTLS gate's one authorize computation, which logon_identity_admitted_() and
    // logon_identity_refuses_() share; pid is the live handshake identity (*live_peer_id_).
    [[nodiscard]] fixpp::core::expected_t<fixpp::session::bound_principal> authorize_live_identity_(
        fixpp::tls::peer_identity const& pid) const noexcept;
    // 106: the session's security profile is mtls_ca or mtls_pinned (the mTLS gate applies).
    [[nodiscard]] bool mtls_gate_applies_() const noexcept;
    // The acceptor's credentials gate (033 T023): the Logon's Username(553) and Password(554)
    // through compid_authorization_policy.authorize_logon, the asserted CompID being the
    // peer's SenderCompID (cfg_.target_comp_id). 106 D1: the acceptor's arm runs it once, after
    // interpret_logon, and logon_identity_refuses_() for a held validate-first Reject. Its callers:
    // `git grep -n 'logon_credentials_admitted_(' -- src`.
    [[nodiscard]] bool logon_credentials_admitted_(logon_interpret_result const& logon) const;
    // The Active arm's synchronous SendingTime(52) MaxLatency check.
    [[nodiscard]] bool inbound_sending_time_ok_(
        fixpp::session::detail::FrameHeader const& hdr) const noexcept;
    // 108 (data-model E-6): which identity check an Active frame failed; a CompID kind is a present
    // value that differs (49 when both differ).
    enum class identity_refusal : std::uint8_t { begin_string, sender_comp_id, target_comp_id };
    // 109 (data-model E-4): why an Active frame is answered with a Logout and never processed. The
    // MsgSeqNum(34) is absent; it is 0 without PossDupFlag(43)=Y; the frame is the peer's Logout
    // and its MsgSeqNum is absent, unreadable or 0; or the frame is a second Logon, with
    // ResetSeqNumFlag(141)=Y in the last value.
    enum class refusal_ending : std::uint8_t {
        seqnum_absent,
        seqnum_zero,
        logout_unusable,
        second_logon,
        second_logon_reset,
    };
    // The sub-arm a rarely-taken Active branch selects, with the arm locals it takes by value.
    struct inbound_slow_t {
        enum class kind : std::uint8_t {
            none,
            validate_failed,
            sending_time_reject,
            sequence_reset,
            too_high,
            out_of_sequence,
            gap_fill,
            logout,
            ending_response,
            from_admin_failed,
            test_request,
            resend_request,
            unsupported,
            from_app_failed,
            identity_refused,
            identity_wait_end,
            refusal_ending,
        };
        kind k = kind::none;
        InboundValidation v{};
        identity_refusal identity{};
        refusal_ending refusal{};
        seqnum_t next_expected = 0;
        seqnum_t seq = 0;
        fixpp::core::error chk_error{};
        fixpp::core::expected_t<dispatch_outcome> cb_r{};  // NOLINT(*redundant-member-init): frozen
    };
    // A non-coroutine: returns the awaitable of the sub-arm `slow` names.
    [[nodiscard]] inbound_result_t on_inbound_active_slow_(
        bool tic, std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_slow_t const& slow, inbound_route const& route) noexcept;
    // The Active arm's sub-arms. An inbound_continue_t returns nullopt when the arm continues.
    [[nodiscard]] inbound_result_t on_inbound_active_validate_failed_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr, InboundValidation v) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_active_sending_time_reject_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_active_sequence_reset_(
        bool tic, std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route) noexcept;
    // fixpp#537 (D-537-8): `hdr` is read for a Heartbeat that opens the gap. 107 (B126,
    // fixpp#719), ruling R7 (claim-ok: a ruling id): `frame` and `route` reach a too-high
    // Logout's fromAdmin (on_inbound_active_too_high_logout_).
    [[nodiscard]] inbound_result_t on_inbound_active_too_high_(
        bool tic, std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route, seqnum_t next_expected, seqnum_t seq) noexcept;
    // 107 (B126, fixpp#719; data-model E-4, E-8): `frame` and `route` reach the receipt
    // sub-arm, to which Arm D and the stage-1 deadline calls hand a refused 35=5 frame.
    [[nodiscard]] inbound_continue_t on_inbound_active_poss_dup_(
        bool tic, std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route) noexcept;
    // fixpp#537 (.specify/536-537-538-recovery-liveness.md §4.3, D-537-1 and D-537-2)
    // supersedes this arm's ending of the session at a second frame above NextNumIn while a
    // resend is outstanding: the frame is ignored.
    [[nodiscard]] inbound_result_t on_inbound_active_out_of_sequence_(
        bool tic, std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        fixpp::core::error chk_error, inbound_route const& route) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_active_gap_fill_(
        bool tic, std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_active_logout_(
        bool tic, std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route) noexcept;
    // 107 (B126, fixpp#719; data-model E-1): the too-low peer Logout, one of the frames the receipt
    // sub-arm below takes: MsgType(35) 5, a MsgSeqNum(34) that parses, is not 0 and is below
    // NextNumIn, no PossDupFlag(43)=Y, and sequence validation on. A caller reaches it with no
    // ending wait armed: an armed wait routes a 35=5 frame to on_inbound_ending_response_ first.
    [[nodiscard]] bool is_receipt_too_low_logout_(
        fixpp::session::detail::FrameHeader const& hdr) const noexcept;
    // 107 (B126, fixpp#719; research decisions D1 to D5; data-model E-2 to E-4): the receipt
    // sub-arm, beside on_inbound_active_logout_, for a received peer Logout that ends the session
    // on the route its caller hands over; at the gap deadline resend_gap_deadline_ hands it the
    // frame with the deadline's Text(58). Re-derive the callers: `git grep -n
    // 'on_inbound_active_too_low_logout_(' -- src`. Absorbed during an ending
    // in progress (W-8); otherwise it owns the receipt, claims a pending too-high mark, writes the
    // Logout through inbound_logout_leaf_ (the reply kind; text is its Text(58)), emits the
    // sequence_numbers_reset event in Active, calls fromAdmin when from_admin is set (a reject adds
    // the best-effort Reject), records Disconnected and, under reset_on_logout unless fromAdmin
    // rejected or threw, runs FIXPP_RECEIVED_LOGOUT_RESET_POINT. It persists nothing and does not
    // advance NextNumIn. from_admin is the frame class's (data-model E-3 step 4, E-8), which each
    // caller passes. 107 (B126, fixpp#719), ruling R9 (claim-ok: a ruling id; data-model E-12):
    // absorbs is false for the validation-off callers, which apply no W-8 absorption (E-12's
    // step 0); the recipe above finds them.
    [[nodiscard]] inbound_result_t on_inbound_active_too_low_logout_(
        bool tic, std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route, std::string_view sending_time, std::string_view text,
        bool from_admin, bool absorbs = true) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_active_from_admin_failed_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr,
        fixpp::core::expected_t<dispatch_outcome> cb_r) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_active_test_request_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_active_resend_request_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr) noexcept;
    // 103 (research D3): the answer to a ResendRequest. An absent BeginSeqNo(7) draws Reject
    // 373=1, 371=7 and no walk; an in-sequence request's advance is persisted first. A
    // request that is not in sequence (`in_sequence` false) persists nothing.
    [[nodiscard]] inbound_result_t answer_resend_request_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr, bool in_sequence) noexcept;
    // 108 (data-model E-9; research D10): judged by `route`'s table.
    [[nodiscard]] inbound_result_t on_inbound_active_unsupported_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route) noexcept;
    [[nodiscard]] inbound_result_t on_inbound_active_from_app_failed_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr,
        fixpp::core::expected_t<dispatch_outcome> cb_r) noexcept;
    // 108 (B106, #738) D8 (data-model E-6; contract C-4.1 to C-4.3): an Active frame whose identity
    // check failed. It claims a pending too-high mark at its entry (step 0a), then for a wrong
    // BeginString advances NextNumIn at the expected number whatever the frame's MsgSeqNum and
    // MsgType say, and for a wrong CompID consumes the frame's number as a Reject does and writes
    // Reject 9 (persisted either way); then it writes the identity Logout through
    // send_ending_logout_, handing it the claim, with the identity flag: the R-2 wait, or for a
    // 35=5 frame the reply with no wait. The frame is not processed.
    [[nodiscard]] inbound_result_t on_inbound_active_identity_refused_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr, identity_refusal kind) noexcept;
    // 109 (FR-001, FR-002, FR-006, FR-008, FR-009, FR-012; data-model E-4; contract C-1): the
    // ending of an Active frame the arm refuses for its MsgSeqNum(34) or as a second Logon, faulty
    // or not. NextNumIn is kept, no callback sees the frame, and the Logout goes through
    // send_ending_logout_: the R-2 wait, or for the peer's Logout the reply with no wait.
    [[nodiscard]] inbound_result_t on_inbound_active_refusal_ending_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr, refusal_ending why) noexcept;
    // 108 (B106, #738) E-1 step 3a (data-model E-6 "The identity wait's end"; contract C-4.3): the
    // peer's Logout while the identity Logout's wait is armed ends it. With the identity the
    // session checks (BeginString; CompIDs with check_comp_id on) correct, it is processed as
    // LogoutSent's confirming Logout (on_inbound_logout_sent_'s 35=5 branch); wrong, it ends the
    // wait unprocessed.
    [[nodiscard]] inbound_result_t on_inbound_identity_wait_end_(
        bool tic, std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route) noexcept;
    // fixpp#537 (D-537-5; §4.7 of the same note): the deadline of an unfilled resend gap,
    // twice HeartBtInt after NextNumIn last advanced. Called at each exit a frame above
    // NextNumIn can take while a resend is outstanding without ending the session. nullopt:
    // not expired, the caller goes on. Otherwise the caller returns the value at once: the
    // session has sent a Logout with a Text(58), where it could be built, and is
    // Disconnected. Off when HeartBtInt <= 0. 107 (B126,
    // fixpp#719; data-model E-4): a caller that passes receipt_route (and the frame) hands the
    // peer's Logout to on_inbound_active_too_low_logout_ past the deadline, with the deadline's
    // Text(58) as its Logout's and receipt_from_admin as its from_admin; with none the deadline's
    // own ending runs, as before. 109 (FR-005; data-model E-6): raw_34 is the MsgSeqNum(34) judged,
    // by default hdr's; a caller whose refusal names another passes that one.
    [[nodiscard]] inbound_continue_t resend_gap_deadline_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr,
        std::span<const std::byte> receipt_frame = {}, inbound_route const* receipt_route = nullptr,
        bool receipt_from_admin = true,
        std::optional<std::string_view> raw_34 = std::nullopt) noexcept;
    // fixpp#537 (D-537-6, D-537-8): the in-sequence TestReqID(112) disposition for a
    // Heartbeat that does not advance NextNumIn, by classify_test_req_id_ (105, ruling D-d).
    // False only for a mismatch, and the session is then Disconnected. The caller tests that a
    // TestRequest is pending.
    [[nodiscard]] bool answer_pending_test_request_(std::string_view test_req_id) noexcept;
    // 105 (research D5; ruling D-d; contract C-5.4): the TestReqID(112) rule of every Heartbeat
    // route, while a TestRequest is pending. An absent or the pending id answers it; the id of an
    // earlier TestRequest of this connection neither answers nor ends; any other is a mismatch.
    enum class test_req_id_class : std::uint8_t { answers, earlier, mismatch };
    [[nodiscard]] test_req_id_class classify_test_req_id_(
        std::string_view test_req_id) const noexcept;
    // Reply leaves (§2.2 class 2): each owns the buffer its reply frame is built in.
    [[nodiscard]] inbound_result_t inbound_reject_leaf_(
        bool tic, seqnum_t ref_seq, int ref_tag_id, std::string_view ref_msg_type, int reason,
        std::string_view sending_time, std::optional<fsm_state> arm = std::nullopt) noexcept;
    // 108 D3: `reason` has no default; a veto's is wire_error_to_session_reject_reason of its
    // error, carried by the mark and the owed record (D4).
    [[nodiscard]] inbound_result_t inbound_reject_best_effort_leaf_(
        bool tic, seqnum_t ref_seq, std::string_view ref_msg_type, int reason,
        std::string_view sending_time) noexcept;
    // 105 (data-model E-3): the ending a Logout's leaf writes for. R-1 is the liveness loop's
    // give-up, which claims the Logout owner and enters the ending state machine at its decision;
    // R-2 an ending the session starts (send_ending_logout_ and the Logon refusals); reply the
    // answer to the peer's Logout, and send_ending_logout_'s Logout when the frame that drew the
    // ending is the peer's Logout (T143c).
    enum class ending_kind : std::uint8_t { r1, r2, reply };
    // `text` is Text(58), or empty for a Logout without one (fixpp#537, D-537-5). 105: the leaf
    // enters the ending state machine at its owner claim (an R-1 has entered at its decision),
    // and leaves it when its write returns; *armed reports whether it armed the R-2 wait, and
    // claimed_mark that the caller claimed a pending too-high mark (C-2.8).
    [[nodiscard]] inbound_result_t inbound_logout_leaf_(bool tic, std::string_view sending_time,
                                                        std::string_view text,
                                                        ending_kind kind = ending_kind::reply,
                                                        bool* armed = nullptr,
                                                        bool claimed_mark = false) noexcept;
    [[nodiscard]] inbound_result_t inbound_logon_sent_logout_leaf_(
        bool tic, std::string_view text, std::string_view sending_time) noexcept;
    // fixpp#537 (D-537-7) supersedes the success returned for a request that could not be
    // built: Disconnected and dispatch_aborted.
    [[nodiscard]] inbound_result_t inbound_resend_request_leaf_(
        bool tic, seqnum_t begin_seqno, std::string_view sending_time) noexcept;
    [[nodiscard]] inbound_result_t inbound_heartbeat_reply_leaf_(
        bool tic, std::string_view test_req_id, std::string_view sending_time) noexcept;
    // 108 D10: `business_reject_reason` is BusinessRejectReason(380): 0 for a fromApp veto, 3
    // for an unsupported MsgType.
    [[nodiscard]] inbound_result_t inbound_business_reject_leaf_(
        bool tic, seqnum_t ref_seq, std::string_view ref_msg_type, int business_reject_reason,
        std::string_view sending_time) noexcept;
    [[nodiscard]] inbound_result_t inbound_acceptor_reply_logon_leaf_(
        bool tic, bool peer_sent_reset, int heartbt_sec, std::string_view reply_sending_time_view,
        seqnum_t& n_pre_outbound) noexcept;

    // 014 T010/T015 — PRIVATE handoff from ReconnectFsm on a successful attempt.
    // Called by ReconnectFsm::drive_reconnect_attempt() (step 8) via the
    // session_ back-pointer. ReconnectFsm is a value member of Session
    // (reconnect_fsm_, this file's member declaration) so the call is always in-domain.
    //
    // Responsibilities:
    //   - Take ownership of the live transport via reconnected_transport_.
    //   - Store handshake_result.peer_id as live_peer_id_ for the authorize
    //     site (E-2 / T015): the LogonSent→Active Logon-ack guard reads
    //     live_peer_id_ as arm (1-live) ahead of the override seam.
    //   - Re-enter LogonSent so the session re-drives Logon to Active.
    //
    // §XV.9 discipline: handshake_result is forward-declared above in this header
    // (namespace fixpp::transport { struct handshake_result; }).
    // A by-value parameter in a non-defining DECLARATION only needs the
    // forward declaration, so session.hpp stays free of tls_transport.hpp
    // (which pulls tls/pinset.hpp → std::shared_mutex into the awaitable
    // closure). The full definition is in session.cpp via #include
    // "fixpp/transport/tls_transport.hpp". [const §XV.9; 8e2d362 guard]
    //
    // [data-model §E-1 step 8; E-2; contracts C1; C2; FR-001; FR-006]
    //
    // 103 (research D1 step 4): the install is the reconnect's commit point. On a closing,
    // closed or stopped Session it closes `transport`, installs nothing, records no
    // transition and returns false; ReconnectFsm then returns session_already_closed.
    [[nodiscard]] bool install_reconnected_transport(
        std::unique_ptr<fixpp::transport::Transport> transport,
        fixpp::transport::handshake_result hr) noexcept;

    // ReconnectFsm is a value member of Session and needs access to the
    // private install_reconnected_transport() method. The friend declaration
    // enables the call from reconnect_fsm.cpp (which includes session.hpp).
    friend class ReconnectFsm;

    // ── 005 US2 seqnum counter manager (T031) ────────────────────────────────
    // Serialised by the async_mutex inside SeqnumManager (D-7 / [2f §7.3]).
    // Lifetime: bound to Session; drained at close().
    SeqnumManager seqnum_mgr_;

    // ── 005 US3 liveness loop (T039/T041) ────────────────────────────────────
    // run_liveness_loop — co_spawned on the session executor when the session
    // first enters Active state (LogonSent → Active via peer Logon-ack, or
    // NotConnected → LogonReceived → Active via acceptor path). Drives:
    // 105 (research D6; data-model E-4) supersedes 005 research D-8's 1 × HeartBtInt
    // TestRequest threshold. With T = test_request_threshold, or 1.2 × HeartBtInt when unset:
    //   1. Outbound idle: after heartbt_int of no outbound data → emit Heartbeat, unless a
    //      TestRequest is pending and no inbound frame arrived since it.
    //   2. Inbound silence: after T of no inbound data → emit TestRequest.
    //   3. Unanswered TestRequest: strictly after 2T of inbound silence with a TestRequest
    //      pending → 105 R-1 (research D3): the slot-74 record,
    //      a Logout with Text, then Disconnected; the connection closes at the loop's exit
    //      (105 D1).
    //   4. HeartBtInt <= 0: co_returns immediately (no timers armed — FR-006).
    // Runs under the root cancellation slot; Session::close() cancels it.
    // [feedback_asio_cospawn_total_cancellation_default]: the coroutine resets to
    // enable_total_cancellation.
    [[nodiscard]] asio::awaitable<void> run_liveness_loop() noexcept;

    // ── 005 US3 liveness state (T041) ────────────────────────────────────────
    // last_inbound_steady_ — the effective_clock.steady_now() at which the most
    // recent inbound frame that was neither garbled nor faulty reached the
    // LogonReceived/Active arm (093 contract C-5). Used by the liveness timer loop
    // to compute the inbound-silence elapsed time. Seeded at open() and on entering
    // Active. Single-writer on the per-session strand.
    fixpp::core::steady_time_point last_inbound_steady_;

    // pending_test_req_id_ — the TestReqID of the most recently issued
    // TestRequest that has not yet been acknowledged by an inbound Heartbeat; issued is when the
    // liveness loop built it, before its number, store and write (data-model E-4).
    // Empty when no TestRequest is outstanding. At the liveness loop's give-up it is the
    // TestReqID the slot-74 record and the Logout's Text(58) name (105 R-1, research D3).
    std::string pending_test_req_id_;

    // Per-session TestRequest ID counter (FR-010, RC#6). Replaces the prior
    // process-global `static tr_counter` in run_liveness_loop. Single-writer
    // on the session strand; wrap-around at UINT32_MAX is acceptable
    // (within-session uniqueness contract per spec.md §Edge Cases / research.md D-3).
    std::uint32_t next_test_request_id_ = 0;
    // 105 (research D5; data-model E-4): next_test_request_id_ when the current connection
    // started (open(), install_reconnected_transport, attach_accepted_transport), the floor of
    // detail::test_req_id_in_window, so a reconnect starts a new set of earlier ids.
    std::uint32_t test_request_id_floor_ = 0;

    // ── US4 / T046 transport surface ─────────────────────────────────────────
    // transport_send_ — two uses:
    //   (1) Pre-live / config-time sync sink: captured from cfg_.transport_send
    //       at open(); used by store_then_emit() when live_transport_ptr_()
    //       returns null (no live transport attached yet).
    //   (2) Gap-fill/resend-replay transmit-only path (on_inbound_frame, Active
    //       state ResendRequest handling): the fire-and-forget bridge is
    //       acceptable there (errors are synchronously detected and disconnect).
    // For normal outbound frames, store_then_emit() uses live_transport_ptr_()
    // for a direct co_await async_write (FQ-1, gate-b/r1).
    // Always called from the session strand (single-writer, no races).
    std::function<void(std::span<const std::byte>)> transport_send_;

    // 014 T010 — live reconnected transport (owned by Session after a successful
    // drive_reconnect_attempt). Null until the first successful reconnect.
    // The type is forward-declared in this header; the destructor is
    // instantiated in session.cpp where the full Transport definition is visible.
    // [data-model §E-1 step 8; contracts C1; FR-001]
    // shared_ptr (015 /simplify Q-1): the rebound transport_send_ detached write
    // captures a keepalive copy so an in-flight write outlives a Session freed by
    // Engine::stop()'s registry clear (the writes are not in the join counter).
    std::shared_ptr<fixpp::transport::Transport> reconnected_transport_;

    // 103 (specs/103-resend-logon-reset-fidelity/ data-model, research D1): the connection
    // generation. Incremented in install_reconnected_transport before its LogonSent
    // transition; connection-scoped recovery work captures it.
    std::uint32_t conn_gen_ = 0;

    // 103 (research D1 step 0b): drive_reconnect's single-flight flag, set at its entry and
    // cleared by an RAII holder on every exit. Session strand only.
    bool reconnect_in_flight_ = false;
    // 103 (research D1 step 3; data-model "inbound_depth_"): the inbound frames being
    // processed, raised by an RAII holder that is on_inbound_active_'s first statement and
    // lowered at its every exit; reaching 0 wakes the replay gate's waiters (the drain).
    // Precondition: the Session outlives the inbound frame.
    std::uint32_t inbound_depth_ = 0;
    struct inbound_depth_holder {
        explicit inbound_depth_holder(Session& s) noexcept : s_{s} { ++s_.inbound_depth_; }
        ~inbound_depth_holder();
        inbound_depth_holder(inbound_depth_holder const&) = delete;
        inbound_depth_holder& operator=(inbound_depth_holder const&) = delete;

    private:
        Session& s_;
    };
    // 109 (FR-017): what unreadable_can_be_expected_ knows of the peer's frames on this connection.
    // data-model E-7 is the one statement of the rule and of its reasons; its names and rows are
    // used here. Written by begin_connection_, note_logon_place_ and inbound_place_note only, on
    // the session strand.
    enum class new_message_place : std::uint8_t {
        consumed,
        not_consumed,
        unreadable_kept,  // not consumed, an unreadable one kept since the last consumed one
    };
    seqnum_t highest_inbound_above_ = 0;
    new_message_place last_new_message_ = new_message_place::consumed;
    bool resend_position_lost_ = false;
    // A Logon that left NextNumIn at or below its own number (tolerated under 789, or an unasked
    // 141=Y acknowledgement above 1) is a new message that was not consumed. Both Logon arms call
    // it after every reset and commit, right before they record Active.
    void note_logon_place_(seqnum_t logon_seq) noexcept;
    // E-7's frame_start and frame_end, around one frame of the Active arm. Declared after
    // inbound_depth_holder, so its write precedes the depth's fall, which a reconnect waits for.
    struct inbound_place_note {
        inbound_place_note(Session& s, fixpp::session::detail::FrameHeader const& hdr) noexcept;
        ~inbound_place_note();
        inbound_place_note(inbound_place_note const&) = delete;
        inbound_place_note& operator=(inbound_place_note const&) = delete;

        // The frame's refusal names this 34 and MsgType, and not the header's.
        void judge_by(std::string_view raw_34, std::string_view msg_type) noexcept {
            raw_34_ = raw_34;
            msg_type_ = msg_type;
        }
        void begin_string_failed() noexcept { begin_string_failed_ = true; }

    private:
        // The frame's number as E-3 orders it; 0 for E-7's "none".
        [[nodiscard]] seqnum_t number_() const noexcept;

        Session& s_;
        std::string_view raw_34_;    // into the frame
        std::string_view msg_type_;  // into the frame
        seqnum_t const next_in_;     // at the frame's start
        bool const gap_open_;        // at the frame's start
        bool const poss_dup_;        // the last 43 read, before a fault included
        bool const reset_mode_;      // read for a SequenceReset only
        bool const faulted_;
        bool const disregarded_;
        bool begin_string_failed_ = false;
    };
    // The drain of research D1 steps 2 and 3. Returns an error when drive_reconnect must
    // return it: session_already_closed, or dispatch_aborted on the caller's cancellation.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> drain_for_reconnect_() noexcept;

    // 015 T011 — live accepted transport (owned by Session after a successful
    // attach_accepted_transport call). Null until the engine's accept loop
    // attaches a peer. shared_ptr per 015 /simplify Q-1 (see reconnected_transport_).
    // [data-model §E-2; T011; contracts C1 step 5]
    std::shared_ptr<fixpp::transport::Transport> accepted_transport_;

    // 014 T015 — live peer identity from the most recent successful reconnect
    // handshake. Stored by install_reconnected_transport (step 8) and consumed
    // by arm (1-live) in the LogonSent→Active Logon-ack authorization
    // guard (session.cpp's arm (1-live) authorize block), which reset()s it after authorizing.
    // Nullopt until the first successful reconnect; each successful reconnect overwrites it and the
    // guard reset()s it on consume, so a stale identity from a prior session is never
    // re-authorized. [data-model §E-2; contracts C2; FR-006] peer_identity is transitively
    // available via session_config.hpp → compid_authorization_policy.hpp → peer_identity.hpp.
    std::optional<fixpp::tls::peer_identity> live_peer_id_;

    // Outbound seqnum is managed exclusively by seqnum_mgr_ (RC#A gate-b/r1-green).
    // Use seqnum_mgr_.peek_outbound() to read; seqnum_mgr_.assign_outbound() to advance.
    // The bare next_outbound_seq_ field was removed to prevent split-brain divergence
    // between admin paths and Session::send. [005 data-model.md E3; 009 spec.md FR-001(a)]

    // logout_confirmed_: set to true when an inbound Logout is received while
    // in LogoutSent state (the peer is confirming our Logout). The
    // run_logout_phase1 coroutine polls this to determine whether the
    // graceful-close completes normally or times out. Single-writer on strand.
    bool logout_confirmed_ = false;

    // logout_seen_, the receipt marker. 104-sequence-reset-fidelity (data-model
    // "`logout_seen_`"; contract RR-2) supersedes 024 T013 and 024
    // contracts/reset-knobs.md C3.1's "a Logout in either direction" by name: with
    // reset_on_logout set, the reset is made when a Logout RECEIVED from the peer
    // reaches its arm's reset point, and never for a Logout fixpp sends.
    //   RO-1: with reset_on_logout set, the marker is `pending` exactly while one awaited
    //         read-pump frame of a receipt arm (contract RT-1, "a peer Logout received by
    //         an awaited read-pump frame") is between its receipt and its reset point or
    //         exit; that frame is its one owner. It leaves `pending` once: to `reached` (the
    //         frame at its reset point, or close() closing out a receipt it could not wait
    //         for, with no reset) or to `none` (the frame's owner). A too-high Logout's
    //         detached bound never makes it `pending` (its owed receipt is the 103 mark,
    //         peer_logout_.phase); the bound writes it once, `none` to `reached`, at its
    //         reset point. With reset_on_logout off the marker stays `none`.
    //   RO-2: no Logout that fixpp sends changes the marker.
    //   RO-3: a receipt reset has one owner, the arm's reset unit, which close() waits for;
    //         the teardown never resets a `pending` receipt, and an arm that finds `reached`
    //         at its reset point runs no unit.
    // The writers and readers: `git grep -n logout_seen_ -- src include`.
    // One byte by its underlying type; no new include, so no std::mutex in the awaitable
    // closure [const §XV.9].
    enum class receipt_marker : std::uint8_t { none, pending, reached };
    receipt_marker logout_seen_ = receipt_marker::none;
    // 104 (contract RR-2 item 2): a pump frame's `pending` ends with that frame. The frame
    // calls release_pending_receipt_() before any close() it calls itself, so close() never
    // waits for its own caller, and declares a pending_receipt_owner, which calls it on every
    // other exit, by return or by exception. Each acts only from `pending`: a `reached`
    // marker is never undone. The too-high Logout's bound declares no owner. The owner's
    // constructor makes the `pending` write under reset_on_logout, so a write is never left
    // without its release.
    void release_pending_receipt_() noexcept {
        if (logout_seen_ == receipt_marker::pending) {
            logout_seen_ = receipt_marker::none;
        }
    }
    // 104-sequence-reset-fidelity (contract RR-6, ruling W; data-model "`wire_closed_by_reset_`"):
    // set when a reset point has run on this connection, so nothing more is transmitted on it
    // (the class: work in flight across the write of `reached`). Set only with the marker's
    // `reached` at a reset point, by mark_reset_point_reached_(); never by close()'s
    // close-out, which is why it is not the marker; cleared by install_reconnected_transport.
    // The places a frame is handed to the transport read it: `git grep -n
    // wire_closed_by_reset_ -- src include`. Session strand only.
    bool wire_closed_by_reset_ = false;
    // 104 (contract RR-5 item 6; the B41 rule, `.specify/536-537-538-recovery-liveness.md`
    // D-OUT-2): Disconnected is recorded only when the state is not Disconnected already, on
    // every path a refused or drained assign_outbound returns into and on a frame's way out
    // after a reset point fell in its suspension, because record_state_transition_ appends to
    // the state history on every call. Re-derive the paths: `git grep -n
    // 'seqnum_mgr_.assign_outbound()' -- src/session/session.cpp`, each failure branch read, and
    // each `inbound_logout_leaf_(` caller's write after its success return.
    void record_disconnected_unless_already_() noexcept {
        if (fsm_state_ != fsm_state::Disconnected) {
            record_state_transition_(fsm_state::Disconnected);
        }
    }
    // The reset point's two writes, in one statement block (contract RR-6 item 2): the
    // marker's `reached` and wire_closed_by_reset_.
    void mark_reset_point_reached_() noexcept {
        logout_seen_ = receipt_marker::reached;
        wire_closed_by_reset_ = true;
    }
    // 104 (contract RR-2 items 2, 3 and 5): the marker's move at a receipt arm's reset point,
    // called with reset_on_logout set, after the arm has reset its thread's cancellation state
    // and immediately before the unit it starts. True when the caller runs the reset unit.
    [[nodiscard]] bool enter_receipt_reset_point_() noexcept;
    class pending_receipt_owner {
    public:
        explicit pending_receipt_owner(Session& s) noexcept : s_(&s) {
            if (s.cfg_.reset_on_logout) {
                s.logout_seen_ = receipt_marker::pending;
            }
        }
        pending_receipt_owner(pending_receipt_owner const&) = delete;
        pending_receipt_owner& operator=(pending_receipt_owner const&) = delete;
        pending_receipt_owner(pending_receipt_owner&&) = delete;
        pending_receipt_owner& operator=(pending_receipt_owner&&) = delete;
        ~pending_receipt_owner() { s_->release_pending_receipt_(); }

    private:
        Session* s_;
    };

    // 024 T014 — teardown_reset_done_: single-fire guard for the teardown reset in
    // close(). Prevents a double trigger (graceful Logout → timeout → terminal close
    // path) from calling store_->reset() twice; the teardown's only term is
    // reset_on_disconnect (104, contract RR-2 item 4). FileStore::reset() is
    // non-idempotent I/O (full atomic-rename + fdatasync + dir-fsync per call).
    // [contracts/reset-knobs.md C5.1; plan.md Gate A note (e)]
    // Additive POD; no new include [const §XV.9].
    // 093-inbound-frame-dispositions (contract C-6) supersedes fixpp#518's in-unit
    // teardown_reset_done_ stops inside the 141=Y reset units: the unit sets the
    // manager before its one store operation, and close() waits for that operation, so
    // the flag is only close()'s single-fire latch.
    bool teardown_reset_done_ = false;

    // 093-inbound-frame-dispositions (data-model E-10; contract C-6) — the 141=Y reset
    // unit. run_reset_unit_ is its steps 3 and 4: the manager set (reset_to_one, then
    // both counters to the targets), stopping at the first error without returning
    // from the arm, then, only if that succeeded, the store's one reset_to. Plan OD-25
    // (superseding OD-14's in-place shield): the reset_to runs on an empty cancellation
    // slot, and the arm restores its own state after the unit (step 5).
    // 104 (contract RR-1; RR-5 items 1 and 4): it is also the receipt reset unit at a received
    // Logout's reset point; there, with the receipt marker `reached`, it freezes the manager
    // after the manager set (its definition in session.cpp has the condition).
    struct reset_unit_result {
        fixpp::core::expected_t<void> manager;
        fixpp::core::expected_t<void> store;
    };
    [[nodiscard]] asio::awaitable<reset_unit_result> run_reset_unit_(seqnum_t next_in,
                                                                     seqnum_t next_out) noexcept;
    // 104 (contract RT-4): at a received Logout's reset point, one log record when the receipt
    // reset unit returned an error, carrying the part that failed and its error; nothing when
    // it succeeded. The arm proceeds either way.
    void note_receipt_reset_failed_(reset_unit_result const& unit) noexcept;
    // 104 (contract RT-4), fixpp#708: the receipt reset unit as a receipt arm's reset point runs
    // it. A returned result goes to note_receipt_reset_failed_; a throw from the store's reset_to
    // goes to note_receipt_reset_threw_ and is then rethrown, so the arm ends as it would without
    // the record. The Logon arms' 141=Y unit does not run through it.
    [[nodiscard]] asio::awaitable<void> run_receipt_reset_unit_() noexcept;
    // fixpp#708: one log record when the receipt reset unit's store reset_to threw.
    void note_receipt_reset_threw_() noexcept;
    // Set across the unit's reset_to await and cleared after it, error paths included.
    // close() polls it (104, contract RR-2 item 4). Session strand only, as
    // teardown_reset_done_.
    bool reset_unit_in_flight_ = false;

    // OD-29 (093 — terminal close escalates a graceful one). A close(terminal) made
    // while a close(graceful) is in flight sets the latch, which close(graceful) reads
    // before its phase 1 starts, and calls the wake, which is non-null only while phase
    // 1 races its grace timer and ends that wait. Session strand only.
    // One exception (fixpp#590; `.specify/563-564-callback-send.md` §2.6, rulings
    // R-8 and R-9): for a Logout that was cut (logout_cut_) the latch is set and the
    // wake is not called, so the terminal close does not end the grace wait.
    bool close_escalated_ = false;
    std::function<void()> close_grace_wake_;

    // fixpp#536 (.specify/536-537-538-recovery-liveness.md, D-536-3) — the logout
    // wait's wake. run_logout_phase1 sets it while it waits for the peer's confirming
    // Logout and clears it on every exit from that wait; the LogoutSent arm calls it
    // when that Logout arrives. It supersedes the Clock::cancel_sleeps() call that
    // ended the wait. Session strand only.
    std::function<void()> logout_wait_wake_;

    // 093-inbound-frame-dispositions (data-model E-13; contract C-6) — the engine-stop
    // flag: Engine::stop()'s step 1 sets it on the session strand, through
    // session_engine_access, before it emits its cancellation. It has two readers.
    // logon_arm_superseded reads it, so every later predicate check on this strand
    // stops a Logon arm. Engine::send's body for a published session reads it, through
    // session_engine_access, before it admits the send
    // (`.specify/563-564-callback-send.md` §6, OD-3).
    // Written and read only on the session strand.
    // Placement condition: as garbled_frames_; a Session reused for a second connection
    // would need it reset when the transport is installed.
    bool engine_stop_requested_ = false;
    // 103 (research D5′; data-model "Replay gate", wake sources): engine stop wakes the
    // replay gate's waiters, so a send waiting behind a resend answer refuses.
    void note_engine_stop_() noexcept {
        engine_stop_requested_ = true;
        replay_gate_.wake_all();
        // 103 (research D4.4, D4.6): engine stop claims a pending mark and wakes the bound.
        // 107 (B126, fixpp#719), ruling R20 (claim-ok: a ruling id; data-model E-13's row): this
        // claim reads no veto and records nothing; a record no Logout in flight can still act on
        // is dropped.
        (void)claim_peer_logout_none_();
        drop_owed_claim_unless_in_flight_();
        // 106 (data-model E-3, the wakers): Engine::stop()'s step 1 wakes the connection bound,
        // which leaves on the closing_or_stopped_() term.
        wake_connection_bound_();
    }

    // ── 103 (fixpp#577, research D4.2 to D4.6) — a too-high Logout ─────────────
    // The pending-Logout mark: the too-high Logout's MsgSeqNum S, its arrival time, and
    // the phase (data-model "Pending-Logout mark"). Session strand only.
    // 107 (B126, fixpp#719), ruling R9 (U-7; claim-ok: a ruling id; data-model E-10, E-13): the
    // veto, set when the receipt's fromAdmin rejects the too-high Logout; the bound's
    // acknowledgement then writes no reset and the Reject (RefSeqNum(45) = seq) after its Logout.
    // Only the setter's whole-struct assignment clears it.
    struct peer_logout_mark {
        enum class phase_t : std::uint8_t { none, pending, acking };
        seqnum_t seq = 0;
        fixpp::core::steady_time_point at;
        phase_t phase = phase_t::none;
        // 108 (data-model E-5; research D4): the veto, as its SessionRejectReason.
        std::optional<std::uint8_t> veto = std::nullopt;
    };
    peer_logout_mark peer_logout_;
    // 107 (B126, fixpp#719), rulings R26 to R28 and R30 (1) (claim-ok: ruling ids; data-model
    // E-13): the owed claim record, one field for both owed kinds. A claim that moved a pending
    // mark records what its claiming Logout owes: `reset` for an unvetoed mark under
    // reset_on_logout, `reject` for a vetoed one (its Reject's RefSeqNum(45) is `ref`). The record
    // is actionable once the session's Logout in flight has its MsgSeqNum: `numbered` is cleared
    // where a writer takes the Logout owner (`git grep -n 'logout_in_flight_ = true' --
    // src/session`) and set at that writer's assignment point (the success of its assign_outbound),
    // so a claim made after the number is actionable at once. A consumer takes the record with
    // take_owed_claim_(), which clears it, and acts on an actionable one only. Re-derive the
    // writers and consumers: `git grep -n 'owed_claim_' -- src include`. Session strand only.
    struct owed_claim_record {
        enum class kind_t : std::uint8_t { none, reset, reject };
        kind_t kind = kind_t::none;
        bool numbered = false;
        seqnum_t ref = 0;
        // 108 (data-model E-5): a `reject` record's SessionRejectReason, the mark's veto.
        std::uint8_t reason = 0;
    };
    owed_claim_record owed_claim_;
    // What a claim of the mark did: whether it moved a pending mark to `none`, and the mark's veto
    // only when it did (ruling R20, claim-ok: a ruling id; the veto outlives the phase, so a claim
    // that moved no mark reports none).
    struct mark_claim {
        bool moved = false;
        std::optional<std::uint8_t> veto = std::nullopt;  // 108: the veto's SessionRejectReason
    };
    // 108 (data-model E-5): the claim of a mark that moved, read from the mark, so every claim site
    // carries its veto. Re-derive the claim sites:
    // `git grep -n 'moved_mark_claim_()\|record_owed_claim_(' -- src include`.
    [[nodiscard]] mark_claim moved_mark_claim_() const noexcept {
        return mark_claim{.moved = true, .veto = peer_logout_.veto};
    }
    // Records the owed outcome of an acknowledging claim (data-model E-13's field row).
    void record_owed_claim_(mark_claim const c) noexcept {
        if (!c.moved) {
            return;
        }
        if (c.veto) {
            owed_claim_.kind = owed_claim_record::kind_t::reject;
            owed_claim_.ref = peer_logout_.seq;
            owed_claim_.reason = *c.veto;
        } else if (cfg_.reset_on_logout) {
            owed_claim_.kind = owed_claim_record::kind_t::reset;
        }
    }
    // The consumer's read and clear, with no suspension between: the record when it is
    // actionable, otherwise kind `none`; the field is left `none` either way.
    [[nodiscard]] owed_claim_record take_owed_claim_() noexcept {
        owed_claim_record r = owed_claim_;
        owed_claim_.kind = owed_claim_record::kind_t::none;
        if (!r.numbered) {
            r.kind = owed_claim_record::kind_t::none;
        }
        return r;
    }
    // An ending that owes nothing drops a leftover record, except while a Logout is in flight: that
    // Logout's writer, or the consumer that joins it, takes it (ruling R28 (3), claim-ok: a ruling
    // id; E-13's last row: an owed reset already outstanding runs once). Re-derive the endings:
    // `git grep -n 'drop_owed_claim_unless_in_flight_()' -- src include`.
    void drop_owed_claim_unless_in_flight_() noexcept {
        if (!logout_in_flight_) {
            owed_claim_.kind = owed_claim_record::kind_t::none;
        }
    }
    // The writer's assignment point (data-model E-13): its Logout has its MsgSeqNum.
    void note_claiming_logout_numbered_() noexcept { owed_claim_.numbered = true; }
    // 107 (rulings R26, R27; claim-ok: ruling ids): the reset point of an owed claim reset whose
    // consumer holds no receipt marker. Re-derive the consumers:
    // `git grep -n 'enter_owed_reset_point_()' -- src`. A receipt reset point already reached on
    // this connection (the marker `reached`) runs no second unit; otherwise the marker moves to
    // `reached` and the caller runs the unit, so a receipt arm that reaches its own reset point
    // later runs none.
    [[nodiscard]] bool enter_owed_reset_point_() noexcept {
        if (logout_seen_ == receipt_marker::reached) {
            return false;
        }
        mark_reset_point_reached_();
        return true;
    }
    // The bound's wake (research D4.4): published by the bound and cleared in its body
    // when its race ends; on an exception exit before that clear, a frame-local clearer
    // clears it while the exception unwinds the frame (data-model "Pending-Logout mark").
    // Session strand only.
    std::function<void()> peer_logout_wake_;
    // The bound's join counter (research D4.4): incremented before the bound is spawned,
    // decremented by the bound's peer_logout_bound_join parameter, which touches only this
    // counter (liveness_counter_'s pattern).
    std::shared_ptr<std::atomic<int>> peer_logout_bound_counter_{
        std::make_shared<std::atomic<int>>(0)};
    // One hold on a detached frame's join counter: its constructor increments the counter and
    // its destructor decrements it. It is the frame's parameter, so the frame owns it from its
    // creation and releases the counter whether or not the body ran, an unstarted frame that
    // a throwing co_spawn destroys included. A moved-from hold releases nothing. It touches only
    // the counter. 105 (T129): the one hold class for such counters; each counter's own hold name
    // is an alias of it.
    class counter_join {
    public:
        explicit counter_join(std::shared_ptr<std::atomic<int>> counter) noexcept
            : counter_{std::move(counter)} {
            counter_->fetch_add(1, std::memory_order_relaxed);
        }
        counter_join(counter_join&&) noexcept = default;
        counter_join(counter_join const&) = delete;
        counter_join& operator=(counter_join const&) = delete;
        counter_join& operator=(counter_join&&) = delete;
        ~counter_join() {
            if (counter_) {
                counter_->fetch_sub(1, std::memory_order_release);
            }
        }

    private:
        std::shared_ptr<std::atomic<int>> counter_;
    };
    using peer_logout_bound_join = counter_join;
    // The Logout owner (research D4.6): at most one Logout of an established session is
    // in flight. Session strand only.
    bool logout_in_flight_ = false;
    // A too-high Logout in Active (research D4.2): with T = 0, or while the session
    // is itself ending (a Logout of its own in flight, a close begun or the stop noted; spec
    // FR-021's crossing clause), the acknowledgement at once (D4.5), returned as the frame's
    // result; otherwise the mark and its bound when
    // the phase is `none`, and nullopt, so the caller goes on (route (a) to fixpp's own
    // ResendRequest, route (b) to the frame's end). 107 (B126, fixpp#719), ruling R7 (claim-ok: a
    // ruling id; research decision D11; data-model E-10): both callers hand over the frame and
    // its route. The immediate acknowledgement hands them to acknowledge_peer_logout_; the
    // mark-setting branch sets the mark, then calls fromAdmin, then spawns the bound.
    [[nodiscard]] asio::awaitable<std::optional<fixpp::core::expected_t<void>>>
    on_inbound_active_too_high_logout_(bool tic, std::span<const std::byte> frame,
                                       fixpp::session::detail::FrameHeader const& hdr,
                                       inbound_route const& route, seqnum_t seq) noexcept;
    // The acknowledgement (research D4.5): the in-sequence route's Logout, its event and its
    // Disconnected. 107 (B126, fixpp#719), ruling R7 (claim-ok: a ruling id; R1's order;
    // data-model E-10): with a frame (the immediate acknowledgement, route set) fromAdmin runs
    // after the event and before Disconnected; with none (the bound) no fromAdmin runs and the
    // mark's veto is read instead.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> acknowledge_peer_logout_(
        bool tic, std::span<const std::byte> frame = {},
        fixpp::session::detail::FrameHeader const* hdr = nullptr,
        inbound_route const* route = nullptr) noexcept;
    // Research D4.3: close_filled_resend_gap_(), then the bound's wake when N passes S.
    void note_inbound_advance_() noexcept;
    // Research D4.6's `pending → none` claim, with the bound's wake. 107 (B126, fixpp#719), ruling
    // R20 (claim-ok: a ruling id; tasks T112): it reports whether it moved a pending mark, and the
    // mark's veto only when it did.
    mark_claim claim_peer_logout_none_() noexcept {
        mark_claim c;
        if (peer_logout_.phase == peer_logout_mark::phase_t::pending) {
            peer_logout_.phase = peer_logout_mark::phase_t::none;
            c = moved_mark_claim_();
        }
        wake_peer_logout_bound_();
        return c;
    }
    void wake_peer_logout_bound_() noexcept {
        if (peer_logout_wake_) {
            peer_logout_wake_();
        }
    }
    // Research D4.4: the bound, a detached coroutine on the session strand. An exception
    // that reaches its handler ends it closed: the mark `none` and the session Disconnected
    // (data-model "Pending-Logout mark", its exception rows).
    asio::awaitable<void> run_peer_logout_bound_(peer_logout_bound_join join,
                                                 std::uint32_t gen) noexcept;
    // The bound's body; run_peer_logout_bound_ awaits it and then releases the
    // connection-end latch (105 research D1 item 7), so the release runs only on an exit the
    // bound resumed to.
    asio::awaitable<void> run_peer_logout_bound_body_(std::uint32_t gen) noexcept;

    // Test seams of the bound (cells F1 and F2): when set, the bound awaits the first
    // before its first test, and the second between its publish-and-re-test and its
    // race's wait. Set only through session_test_access.
    std::function<asio::awaitable<void>()> peer_logout_bound_hold_first_run_;
    std::function<asio::awaitable<void>()> peer_logout_bound_hold_before_race_;

    // ── 013 Phase 3 T023/T026 — ReconnectFsm driver ─────────────────────────
    // 043 T012 (D-4/E-6) — Session-owned resolved transport factory.
    // Populated ONCE at open() to the effective factory:
    //   - insecure_plain_tcp + no override → built-in asio_plain_transport_factory
    //     (auto-derive, D-4).
    //   - Otherwise → transport_factory_override ? transport_factory_override
    //                                            : engine_.default_transport_factory
    //     (existing TLS resolution, preserved).
    // The SAME object used for BOTH the FR-008 kind()-check (US3/T023) AND the FSM
    // reconnect-mint (via set_transport_factory, E-5). Declared BEFORE reconnect_fsm_
    // so the owning shared_ptr outlives the FSM's non-owning factory_ raw pointer
    // (destruction order = reverse of declaration; honours reconnect_fsm.hpp's
    // "factory outlives this FSM" contract). Null until open(). [data-model §E-6; D-6]
    std::shared_ptr<fixpp::transport::TransportFactory> effective_transport_factory_;

    // Owns the AwaitingResend transient bool (NOT a new fsm_state per D-1),
    // the ResendState, and FR-001..FR-016 recovery state. Constructed from the
    // transport-factory pointer (non-owning) and the resolved reconnect policy;
    // the heartbeat and TestRequest timing and the ending Logout's timeout are
    // Session's (105 FR-013; data-model E-9, E-3, E-4).
    // Session::on_inbound_frame delegates state tracking to reconnect_fsm_;
    // the ResendRequest emit remains inline (has access to seqnum_mgr_ + store).
    // [data-model §E-1; contracts/reconnect_fsm.hpp]
    ReconnectFsm reconnect_fsm_;

    // last_outbound_steady_: monotonic time of the last outbound frame sent.
    // Seeded at open() → updated on every store_then_emit() call.
    // Used by the liveness loop to detect outbound idle → Heartbeat (T018 Cell A).
    fixpp::core::steady_time_point last_outbound_steady_;

    // FQ-A (gate-b/r2) — single serialized live-outbound write gate.
    // Held ACROSS each live async_write (acquire before write, release after
    // write completes). Ensures at most one async_write is ever in-flight on
    // the live Transport, satisfying transport.hpp's In-flight exclusivity contract.
    // Every live emit site (store_then_emit direct path, ResendRequest replay,
    // liveness HB/TR) acquires this gate before submitting to the transport.
    // Must be drained (cancel_and_drain()) in Session::close() AFTER root
    // cancellation fires, before seqnum_mgr_ drain, to satisfy the async_mutex
    // destructor's not_locked precondition. [transport.hpp In-flight exclusivity; FQ-A D-6]
    fixpp::sync::async_mutex write_gate_;

    // FQ-A (gate-b/r2) — liveness-loop lifetime counter.
    // Initialized to 0 at construction. The spawn sites increment it
    // synchronously BEFORE co_spawn so the counter is > 0 the instant a
    // detached liveness frame exists; the coroutine body owns only the
    // matching decrement via its RAII guard at exit.
    // Session::close() polls until it reaches 0 AFTER firing root_cancel_, so
    // that registry_.clear() cannot destroy the Session while the liveness
    // coroutine is still running and touching Session members / the live transport.
    // Using a shared_ptr avoids async_mutex destructor precondition issues when
    // tests destroy a Session without calling close() (e.g., after verifying
    // FSM state but before explicit teardown).
    // [feedback_detached_cospawn_write_not_in_join_counter; FQ-A D-6 F3/F4]
    std::shared_ptr<std::atomic<int>> liveness_counter_{std::make_shared<std::atomic<int>>(0)};
    // The liveness loop's body; run_liveness_loop awaits it and then releases the
    // connection-end latch, so the release runs only on an exit the loop resumed to.
    // adopted_bound: set by the body once it has spawned or adopted the connection bound (106,
    // the exit's loop_left).
    [[nodiscard]] asio::awaitable<void> run_liveness_loop_body_(bool& adopted_bound) noexcept;

    // ── 105-transport-liveness: the connection-end latch (research D1; data-model E-2) ──
    // Supersedes, for the connection, the rule that writing Disconnected is a state
    // transition and not a close (092's D-1/D-2/D-3 and 093 FR-006's establishment deadline
    // as the pre-Active close; the bundle's FR-019 names them): the edge into Disconnected
    // owes the connection's close, and the root that owns the ending consumes the owe.
    // connection_end_owed_ holds the conn_gen_ the close is owed on. Session strand only.
    std::optional<std::uint32_t> connection_end_owed_;
    // Held only around drain_for_reconnect_'s call in drive_reconnect (B-103-9): the drain
    // owns the old connection's close, so the edge it writes owes none.
    bool reconnect_drain_in_flight_ = false;
    // The one setter (data-model E-2): owes when the session is open and no drain is in flight.
    // Re-derive its callers: grep -n 'owe_connection_end_(' src/session/session.cpp
    void owe_connection_end_() noexcept;
    // Consumer (b), at the exit of every detached root and application call (research D1
    // item 7): when the latch is set on this connection, the session is open and no frame is
    // inside an arm, spawns close_transport_ on the live transport, then clears the latch. A
    // spawn that throws closes the transport synchronously instead (clarification D-g).
    void release_connection_end_() noexcept;
    // Runs release_connection_end_() when the frame that holds it ends: the application
    // calls' exits (send_body_, send_deferred_, drive_reconnect). Its destructor touches the
    // Session, as those frames' other holders do (the Session outlives the call).
    class connection_end_releaser {
    public:
        explicit connection_end_releaser(Session& s) noexcept : s_{s} {}
        connection_end_releaser(connection_end_releaser const&) = delete;
        connection_end_releaser& operator=(connection_end_releaser const&) = delete;
        ~connection_end_releaser() { s_.release_connection_end_(); }

    private:
        Session& s_;
    };
    // The close frame's join counter: +1 by connection_close_join's constructor, -1 by its
    // destructor. close() and drain_for_reconnect_ join it; ~Session asserts it is 0.
    std::shared_ptr<std::atomic<int>> connection_close_counter_{
        std::make_shared<std::atomic<int>>(0)};
    // One hold on connection_close_counter_ (counter_join): the close frame's parameter, so a
    // frame that is never published releases the counter too.
    using connection_close_join = counter_join;
    // The close frame (research D1 item 5): awaits close_async() on the transport it holds and
    // touches no member of Session, so its own spawn chain keeps close_async's cancellation
    // reset (research F-6). When close_async() throws, the frame calls the synchronous
    // Transport::close() instead: 105's C-8.6 widened by 106
    // (spec.md R23, claim-ok: a clarification id).
    static asio::awaitable<void> close_transport_(
        connection_close_join join, std::shared_ptr<fixpp::transport::Transport> transport);
    // Test seam (research D10, the spawn-failure seams): when set and it returns true,
    // release_connection_end_'s spawn throws std::bad_alloc after its join is built. Set only
    // through session_test_access.
    std::function<bool()> close_frame_spawn_fails_;

    // ── 105-transport-liveness: the ending Logout (research D2; data-model E-3) ──
    // One state machine for the write limit, the R-2 wait, the bound and the latch. Every
    // Logout the session writes to end a session (R-1's, every R-2 Logout before and after
    // Active, and the replies to the peer's Logout) enters it at its write point; close()'s own
    // Logout (run_logout_phase1) does not. Supersedes, for those Logouts, the rule that the
    // session records Disconnected after its Logout's write (the 536-537-538 note's endings and
    // 103's too-low Logout, which then closed only at close() or Engine::stop()).
    // Session strand only.
    struct ending_wait_state {
        enum class phase_t : std::uint8_t { none, writing, armed, resolved };
        phase_t phase = phase_t::none;
        ending_kind kind = ending_kind::reply;
        fsm_state entered_from = fsm_state::NotConnected;
        bool cut = false;                         // the bound closed the transport during the write
        fixpp::core::steady_time_point deadline;  // one budget for the write and the wait
        // 108 (data-model E-6, E-14): the identity arm's Logout armed this wait. Set where that
        // Logout arms it; every new write (enter_ending_write_) starts false, and it is read only
        // while the phase is armed, so a wait that has left armed carries no identity.
        bool identity = false;
        // Entered while the session was Active.
        [[nodiscard]] bool from_active() const noexcept {
            return entered_from == fsm_state::Active;
        }
    };
    ending_wait_state ending_wait_;
    // The connection's establishment deadline on engine_.clock, handed over once by an Engine's
    // read pump (session_engine_access::set_establishment_deadline); empty on a direct Session.
    std::optional<fixpp::core::steady_time_point> establishment_cap_;
    // A connection's start: no ending Logout and no establishment cap (data-model E-3 row 17), no
    // TestRequest pending and a new set of earlier TestReqIDs from test_request_id_floor_ (research
    // D5; data-model E-4): a TestRequest is pending only on the connection that issued it. 109
    // (data-model E-7): nothing received above NextNumIn, and the place in a resend known.
    // Synchronous. Its callers: grep -n 'begin_connection_()' src/session/session.cpp
    void begin_connection_() noexcept;
    // The bound's wake, in peer_logout_wake_'s shape.
    std::function<void()> ending_logout_wake_;
    // The bound's join counter, in peer_logout_bound_counter_'s shape: close() and
    // drain_for_reconnect_ join it after their transport close; ~Session asserts it is 0.
    std::shared_ptr<std::atomic<int>> ending_logout_bound_counter_{
        std::make_shared<std::atomic<int>>(0)};
    // One hold on ending_logout_bound_counter_ (counter_join): the bound's parameter.
    using ending_logout_bound_join = counter_join;
    // What entering writing found: no limit (timeout 0), the limit set up, or the
    // bound's spawn refused (an allocation failure: the Logout is not written).
    enum class ending_entry : std::uint8_t { unlimited, limited, refused };
    // Enters writing for an ending Logout of the given kind, its deadline read now, and spawns
    // the bound on ex (the entering coroutine's executor, never executor()). Synchronous.
    [[nodiscard]] ending_entry enter_ending_write_(ending_kind kind,
                                                   asio::any_io_executor const& ex) noexcept;
    // Leaves writing when the Logout's leaf returns (E-3, "Leaving writing"): arms the wait for
    // an R-2 that was transmitted, not cut, claimed no pending mark and whose session is still in
    // the state it entered from; otherwise none. Returns whether it armed. Synchronous.
    bool leave_ending_write_(bool transmitted, bool claimed_mark) noexcept;
    // An open wait's end: resolved, then the bound's wake, which re-tests. Synchronous.
    void resolve_ending_wait_() noexcept {
        ending_wait_.phase = ending_wait_state::phase_t::resolved;
        wake_ending_logout_bound_();
    }
    // An ending Logout's writer holds one from its write's start: while an exception unwinds the
    // frame (store_then_emit's operation_aborted for a cancelled store call) it leaves writing, as
    // leave_ending_write_(false, false); a suspended frame destroyed unresumed touches nothing.
    struct ending_write_unwind_guard {
        Session* s;
        int unwinding_at = std::uncaught_exceptions();
        ~ending_write_unwind_guard() {
            if (std::uncaught_exceptions() > unwinding_at) {
                (void)s->leave_ending_write_(false, false);
            }
        }
    };
    void wake_ending_logout_bound_() noexcept {
        if (ending_logout_wake_) {
            ending_logout_wake_();
        }
    }
    // An ending is in progress after Active: its Logout being written, or the wait armed.
    [[nodiscard]] bool ending_in_progress_() const noexcept {
        return ending_wait_.from_active() &&
               (ending_wait_.phase == ending_wait_state::phase_t::writing ||
                ending_wait_.phase == ending_wait_state::phase_t::armed);
    }
    // The liveness loop's one predicate (data-model E-4): it originates only while this holds.
    [[nodiscard]] bool liveness_may_originate_() const noexcept {
        return fsm_state_ == fsm_state::Active &&
               ending_wait_.phase == ending_wait_state::phase_t::none;
    }
    // The bound (research D2 item 8; data-model E-3, "The bound's loop" and "The bound's
    // exits"): a detached coroutine on the strand, its join counter held by its parameter.
    asio::awaitable<void> run_ending_logout_bound_(ending_logout_bound_join join,
                                                   std::uint32_t gen) noexcept;
    // The bound's live predicate for the phase it finds.
    [[nodiscard]] bool ending_bound_live_(std::uint32_t gen) const noexcept;
    // The expiry exit of the phase the bound finds (rows 4, 10, 11, 14), which its failure exit
    // takes too (row 16). Every step is noexcept.
    void expire_ending_wait_(std::uint32_t gen) noexcept;
    // The close frame on `transport` (the live one, read by the caller; nothing when null), with
    // D-g's synchronous fallback. It leaves the latch alone and makes no test of the session's
    // state (the bound's spawns, data-model E-2 I-2's exceptions).
    void spawn_connection_close_(std::shared_ptr<fixpp::transport::Transport> transport) noexcept;
    // The R-2 helper (research D2 item 1) after Active: claims a pending mark, writes the Logout
    // through inbound_logout_leaf_, then arms the wait or records Disconnected; absorbed while an
    // ending is in progress. `hdr` is the inbound frame that drew the ending, which every caller
    // has in hand: when it is the peer's Logout, MsgType(35) 5, the Logout is the leaf's reply
    // kind, its write limited and no wait armed (T143c, contract C-2 "Which Logouts"). Its
    // callers: `git grep -n 'send_ending_logout_(' -- src`. `identity` set: the Logout is the
    // identity arm's (108 data-model E-6, E-14), and a wait it arms carries
    // ending_wait_state::identity. It is that arm's claim of the mark (step 0a), whose owed outcome
    // the arm recorded and whose pending receipt it holds: the helper claims nothing, and acts on
    // that record after its Logout as on its own.
    // 109 (FR-013; data-model E-5): a frame that is not the peer's Logout is absorbed also
    // while fixpp's own Logout is on the wire (own_logout_on_the_wire_), close()'s phase 1 among
    // them: it writes nothing, claims nothing and records no Disconnected.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> send_ending_logout_(
        bool tic, fixpp::session::detail::FrameHeader const& hdr, std::string_view sending_time,
        std::string_view text, std::optional<mark_claim> identity = std::nullopt) noexcept;
    // The peer-frame silent endings (research D2 item 4): Disconnected unless an ending is in
    // progress after Active.
    void end_session_silently_() noexcept {
        if (ending_in_progress_()) {
            return;
        }
        record_state_transition_(fsm_state::Disconnected);
        // 107 (B126, fixpp#719), ruling R10 (U-13; claim-ok: a ruling id; data-model E-13): a
        // silent ending owes nothing.
        drop_owed_claim_unless_in_flight_();
    }
    // 107 (B126, fixpp#719), ruling R8 (claim-ok: a ruling id; plan I-1; data-model E-11): fixpp's
    // own Logout is on the wire or being written, so fixpp is the logout initiator and a rejecting
    // fromAdmin writes no Reject after it (FIX 4.4 Vol. 2, p. 25). True while an ending wait armed
    // after Active is open, in LogoutSent, and while the session's Logout owner is held. At a
    // frame's entry the owner can be held only by a writer outside that frame's dispatch: the pump
    // finishes a frame before it starts the next, and it drains frames while the bound
    // acknowledges. A site reads it at its entry, before its own leaf takes the owner and before
    // resolve_ending_wait_ ends a wait. Re-derive the owner's writers with
    // `git grep -n 'logout_in_flight_ = true' -- src/session`, the leaf's callers with
    // `git grep -n 'inbound_logout_leaf_(' -- src`, and the readers with
    // `git grep -n 'own_logout_on_the_wire_(\|writes_withheld_(' -- src`.
    [[nodiscard]] bool own_logout_on_the_wire_() const noexcept {
        return (ending_wait_.phase == ending_wait_state::phase_t::armed &&
                ending_wait_.from_active()) ||
               fsm_state_ == fsm_state::LogoutSent || logout_in_flight_;
    }
    // 108 (B106; data-model E-15, contract C-3.7): the session has recorded Disconnected. A
    // terminal close() records it with no suspension after its commit of closing, so a 108 write
    // site that resumes after a suspension of its own reads this alongside
    // own_logout_on_the_wire_(), before its number is assigned: holding, it writes nothing further
    // and owes nothing. The shared leaves do not read it: they also serve writers outside 108 and
    // 107's owed-claim Rejects, written after Disconnected by design. Read through
    // writes_withheld_().
    [[nodiscard]] bool disconnected_recorded_() const noexcept {
        return fsm_state_ == fsm_state::Disconnected;
    }
    // 108 (data-model E-15, contract C-3.7): what a 108 write site reads after a suspension of its
    // own. A read ahead of the site's first suspension is own_logout_on_the_wire_() alone.
    // Re-derive the readers with `git grep -n 'writes_withheld_()' -- src`.
    [[nodiscard]] bool writes_withheld_() const noexcept {
        return own_logout_on_the_wire_() || disconnected_recorded_();
    }
    // The frame's CompIDs are the session's, or check_comp_id is off. An absent one reads as empty.
    [[nodiscard]] bool comp_ids_match_(
        fixpp::session::detail::FrameHeader const& hdr) const noexcept;
    // The peer's Logout during a wait armed after Active (research D2 item 3): at NextNumIn the
    // in-sequence route (check_inbound, then on_inbound_active_logout_), off NextNumIn its own.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> on_inbound_ending_response_(
        bool tic, std::span<const std::byte> frame, fixpp::session::detail::FrameHeader const& hdr,
        inbound_route const& route) noexcept;
    // Test seams (research D10, the spawn-failure and in-body race seams): when set and they
    // return true, the bound's spawn throws std::bad_alloc after its join is built, and the
    // bound throws std::bad_alloc before it awaits its race. Set only through
    // session_test_access.
    std::function<bool()> ending_bound_spawn_fails_;
    std::function<bool()> ending_bound_race_throws_;
    // 106-logon-guards-write-bounds (research D9; data-model E-3): the connection bound's test
    // seams, in the shape of the two above. When set and they return true, the bound's spawn
    // fails and the bound's wait throws. Set only through session_test_access.
    std::function<bool()> connection_bound_spawn_fails_;
    std::function<bool()> connection_bound_wait_throws_;

    // ── 106-logon-guards-write-bounds: one ending claim (research D11; data-model E-10) ──────
    // Who decided this connection's ending. Reset to none in begin_connection_(); the
    // Disconnected edge takes it as internal when it is none, so a decider after any ending finds
    // it taken. Session strand only.
    enum class ending_claim : std::uint8_t {
        none,
        give_up,
        write_timeout,
        ending_logout,
        establishment_timeout,
        internal
    };
    ending_claim ending_claim_ = ending_claim::none;
    // Takes the claim for who: refused when it is taken, when closing_or_stopped_() holds (a
    // close() that has begun owns the ending) or while a reconnect drain owns the connection's
    // close. No suspension between the test and the set. Synchronous.
    [[nodiscard]] bool claim_ending_(ending_claim who) noexcept {
        if (ending_claim_ != ending_claim::none || closing_or_stopped_() ||
            reconnect_drain_in_flight_) {
            return false;
        }
        ending_claim_ = who;
        return true;
    }

    // ── 106: the connection bound (research D3, "The primitive"; data-model E-3) ──────────────
    // One coroutine per connection, spawned by the liveness loop at its start or by the first
    // live write with the limit on, whichever comes first, on that coroutine's executor; joined
    // by connection_bound_counter_. It decides the give-up while the loop is suspended in its
    // own emit (emit_in_flight_), and times every live write but a Logout's while
    // SessionConfig::write_timeout_ms is set (106 D5). Session strand only.
    struct connection_bound_state {
        bool running = false;
        std::uint32_t gen = 0;  // the connection generation it was spawned for
        bool shipping = false;  // effective_clock_ is system_clock_source (tested at the spawn)
        std::function<void()> wake;  // cancels the bound's own timer; set by the bound only
        // A liveness loop that spawned or adopted it has ended (set at that loop's exit,
        // data-model E-3's joiner row "teardown without close()"). A loop that leaves before
        // its spawn point (HeartBtInt 0) sets nothing.
        bool loop_left = false;
        // Spawned on this connection (reset by begin_connection_()): the first live write with
        // the limit on spawns it only when none was, so it is spawned at most once per
        // connection outside drive_reconnect's respawn (data-model E-3).
        bool spawned = false;
        // T, set by the liveness loop when it spawns or adopts the bound; read for G while the
        // loop's emit is in flight.
        std::chrono::milliseconds threshold{0};
        // The deadline of the bound's current wait (max when parked); a live write's start
        // wakes the bound only when this is later than the write's own deadline.
        fixpp::core::steady_time_point armed_until = fixpp::core::steady_time_point::max();
    };
    connection_bound_state connection_bound_;
    // 106 (research D5; data-model E-3, E-5): the write limit's state, written by
    // live_write_serialized_ just before its async_write with SessionConfig::write_timeout_ms
    // set (write_cut_epoch_ by the bound's expiry); begin_connection_() clears the flag and
    // the cut epoch. A write's epoch is never 0, so 0 in write_cut_epoch_ means no write of
    // the connection was cut. Session strand only.
    fixpp::core::steady_time_point write_started_at_;
    std::uint32_t write_epoch_ = 0;
    bool write_in_flight_ = false;
    std::uint32_t write_cut_epoch_ = 0;
    // The write limit's expiry (data-model E-5's steps, in their order). Synchronous.
    void expire_write_() noexcept;
    // The fail-closed ending of a connection whose bound cannot be spawned or respawned (research
    // D3, "Spawn failure", "One close"): the claim, Disconnected and one close. Synchronous.
    void fail_closed_without_bound_() noexcept;
    // The tail every decider of the connection's ending shares once it holds the claim (research
    // D3, "One close"): Disconnected unless already, then, while the session is open, the
    // connection's one close. The claim is the caller's. Synchronous.
    void end_connection_now_() noexcept;
    // Set by the liveness loop while its TestRequest or Heartbeat emit has not returned; cleared
    // by an RAII guard in the loop's frame at the return or an exception.
    bool emit_in_flight_ = false;
    std::shared_ptr<std::atomic<int>> connection_bound_counter_{
        std::make_shared<std::atomic<int>>(0)};
    using connection_bound_join = counter_join;
    // Not const: it resumes the bound, which writes this Session's state.
    // NOLINTNEXTLINE(readability-make-member-function-const)
    void wake_connection_bound_() noexcept {
        if (connection_bound_.wake) {
            connection_bound_.wake();
        }
    }
    // Spawns the bound on ex for this connection; false when the spawn fails (the seam, or an
    // allocation failure). Synchronous.
    [[nodiscard]] bool spawn_connection_bound_(asio::any_io_executor const& ex) noexcept;
    asio::awaitable<void> run_connection_bound_(connection_bound_join join,
                                                std::uint32_t gen) noexcept;
    // The bound's one waiting callee, on the bound's own timer (an asio::steady_timer, a template
    // parameter so this header names no timer type; defined and used in session.cpp only): false
    // when a deadline arm completed before its instant.
    template <class Timer>
    asio::awaitable<bool> connection_bound_wait_(Timer& timer,
                                                 fixpp::core::steady_time_point deadline);
    // The bound's exit terms (data-model E-3, the exit row). Synchronous.
    [[nodiscard]] bool connection_bound_exits_(std::uint32_t gen) const noexcept {
        return conn_gen_ != gen || fsm_state_ == fsm_state::Disconnected || closing_or_stopped_() ||
               reconnect_drain_in_flight_ || ending_claim_ != ending_claim::none ||
               connection_bound_.loop_left;
    }
    // The give-up's decision (research D3, "The decision"; data-model E-3): the claim, the
    // slot-74 record, the Text, the Logout owner and the R-1 Logout's enter_ending_write_; with
    // 105's ending bound refused, Disconnected and the connection's close at the decision. Returns
    // false when the claim is refused (nothing done). Synchronous.
    [[nodiscard]] bool decide_give_up_(std::chrono::milliseconds threshold,
                                       asio::any_io_executor const& ex) noexcept;
    // What the decision left for the write half (the loop's, after its emit returns).
    struct give_up_state {
        bool owner_claimed = false;
        bool closed = false;  // 105's ending bound was refused: closed at the decision
        std::array<char, 48> text_buf{};
        std::size_t text_len = 0;
    };
    give_up_state give_up_;
    // 106 (research D9 row "FR-006 commit"): run in a Logon arm between the classification of
    // the frame's MsgSeqNum and the commit of its advance, so a cell can freeze the manager there.
    // Set only through session_test_access.
    std::function<void()> commit_freeze_hook_;

    // ── 034-credential-store-redaction T004 — masker buffer bound ────────────
    // Upper bound for the coroutine-frame copy used in the masked-Logon persist
    // path (store_then_emit, T006). Bound to the build_logon builder's actual
    // maximum output capacity (session.cpp's `logon_buf` / `reply_buf` arrays
    // — both 256 bytes), so the over-bound branch in T006 is provably
    // dead for any frame that survives the MsgType=A gate (build_logon already
    // fails-closed with wire_frame_too_large above this size, and T007's
    // open()-time credential-length guard adds config-time defense for both roles).
    // NOT a public SessionConfig/ctor/template param (Art. X / non-template class).
    //
    // The dead over-bound branch earns its BRDA via session_test_access::store_then_emit
    // (tests/support/session_test_access.hpp): a test feeds a hand-crafted >256-byte
    // 35=A frame directly into store_then_emit, exercising the real branch against
    // this real bound. (An earlier design proposed a FIXPP_TEST_LOGON_MASK_BOUND
    // compile override; that could not reach this constant — store_then_emit is
    // compiled into libfixpp_session WITHOUT the test define — so frame-injection
    // through the test-access friend is the working seam for the same BRDA outcome.)
    // [034 data-model.md E1 / research R3 / contracts/store-redaction.md C2; plan ## Gate A]
    static constexpr std::size_t kMaxMaskableLogonBytes = 256;

    // store_then_emit: store(outbound) BEFORE transport_send (I-3).
    // stamped_seq: the MsgSeqNum already written into `frame` by the builder — passed
    //   explicitly since next_outbound_seq_ is removed (RC#A gate-b/r1-green unification).
    // Returns ok on success. Returns the store's own error, with nothing transmitted,
    //   when a persistent store fails the call (059); dispatch_aborted when the transport
    //   write fails or throws, and when the frame's number is no longer below the
    //   session's next outbound number once its store call has returned (D-OUT-10).
    //   104 (contract RR-4): dispatch_aborted, with the number taken back and no store call,
    //   when the receipt marker is already `reached` before the store call. Success with
    //   nothing transmitted when a reset point has run on the connection (ruling W, the
    //   exemption below).
    // Throws asio::system_error{operation_aborted} when the store call was cancelled,
    //   whether the store returned store_cancelled or let operation_aborted out: the
    //   frame is not transmitted, its number is taken back, and Disconnected is recorded
    //   first (not for a superseded Logon arm). The declaration is therefore not
    //   noexcept, and every chain of callers must end at a frame that holds a handler
    //   (recipe: `git grep -n 'store_then_emit(' -- src include bindings`, each caller
    //   followed to the first awaiting frame with a try).
    //   [.specify/536-537-538-recovery-liveness.md §10, D-OUT-2 and D-OUT-4; rulings
    //   R-15 and R-16, superseding decision D7 of feature 059]
    // arm: a Logon arm's expected state (093 plan OD-25). When set and
    //   logon_arm_superseded_(*arm) holds after the store, the frame is not transmitted
    //   and the call returns success; the caller's own predicate check follows. The
    //   test of the frame's number (D-OUT-10) comes first.
    // transmit: false for a Logout that was cut (fixpp#590;
    //   `.specify/563-564-callback-send.md` §2.6 "The mechanism", statement 3). The
    //   frame is then stored as with true, the store call's errors handled the same
    //   way, and the call returns success before the transmit step: neither the live
    //   write nor the synchronous sink runs, and the time of the last outbound frame
    //   is not updated. Only run_logout_phase1 passes it; every other caller takes
    //   the default.
    // exemption: 104 (contract RR-6 item 4) lifts ruling W for fixpp's own Logout in a
    //   crossing: while wire_closed_by_reset_ is set, a call carrying crossing_logout is
    //   transmitted where every other frame is held back, and D-OUT-10 does not refuse it.
    //   Only run_logout_phase1 passes it. While wire_closed_by_reset_ is set, a frame held back
    //   at D-OUT-10 or at the transmit (no exemption) returns success with nothing
    //   transmitted, before the time of the last outbound frame is updated.
    enum class wire_reset_exemption : std::uint8_t { none, crossing_logout };
    // 106 D5 supersedes 105 D-e's scope (only ending Logouts are limited): every non-Logout write
    //   is limited, opt-in. The write class (research D5; data-model E-6): every site that writes
    //   a Logout passes logout (the sites: `git grep -n 'build_logout(' -- src/session`, each
    //   followed to its store_then_emit); a logout write never arms the write limit, which every
    //   other live write does when SessionConfig::write_timeout_ms is set. The live path returns
    //   session_write_timeout for a write the limit cut, and dispatch_aborted for every other
    //   live-write failure, as before.
    enum class write_class : std::uint8_t { ordinary, logout };
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> store_then_emit(
        seqnum_t stamped_seq, std::span<const std::byte> frame,
        std::optional<fsm_state> arm = std::nullopt, bool transmit = true,
        wire_reset_exemption exemption = wire_reset_exemption::none, bool* transmitted = nullptr,
        write_class wclass = write_class::ordinary);

    // fixpp#518, 093 (data-model E-13; contract C-6): true when a Logon arm must stop
    // after a resume, because the session left the state the arm expects while the arm
    // was suspended, or Engine::stop()'s step 1 has run on this strand. The writer that
    // matters is close(), which an application can post from a callback the arm fires
    // (Engine::lookup() already returns the session) or from another thread, and which
    // owns the teardown once it begins. The arm then returns success, as in the
    // Disconnected row. `closing` is the signal because close() sets it before it can
    // yield the strand, while a graceful close() leaves the FSM in the arm's state until
    // its phase 1 writes. For an arm expecting a state other than Disconnected, the FSM
    // term covers `closed_drained` too: close() writes Disconnected before it gets there.
    // An arm expecting Disconnected cannot tell a completed close() from its own record
    // this way, so it asks closing_or_stopped_() instead. `never_opened` is not a close.
    [[nodiscard]] bool logon_arm_superseded_(fsm_state expected) const noexcept;

    // 103 (research D1, D4.4): a close() has begun or completed, or Engine::stop() has
    // noted the stop. The test the reconnect's commit point, its drain, its step 1 and the
    // too-high Logout's bound share.
    [[nodiscard]] bool closing_or_stopped_() const noexcept {
        return state_ == lifecycle::closing || state_ == lifecycle::closed_drained ||
               engine_stop_requested_;
    }

    // 093 plan OD-26: the Disconnected write that follows a store suspension on a Logon
    // arm (an error path, or a refusal's fail-closed write). With `arm` set and
    // logon_arm_superseded_(*arm) true, close() or Engine::stop() owns the teardown and
    // nothing is written; otherwise it records Disconnected, unless the state is
    // Disconnected already (.specify/536-537-538-recovery-liveness.md §8, B41).
    void disconnect_unless_superseded_(std::optional<fsm_state> arm) noexcept;

    // apply_inbound_sequence_reset: apply an inbound SequenceReset(35=4)
    // NewSeqNo(36) to the expected-inbound counter (S-023; FIX-SL §4.8 /
    // QuickFIX Session::nextSequenceReset arms):
    //   new_seqno > expected  → set_next_inbound (advance past gap / hard-reset)
    //   new_seqno < expected  → Reject(RefTagID=36, SessionRejectReason=5)
    //   new_seqno == expected → no-op
    //   new_seqno == 0 (absent/invalid) → no-op
    // Shared by both GapFill (123=Y) and Reset (123=N/absent) modes; the caller
    // places each mode relative to the seqnum gate (Reset bypasses it).
    // ref_seq is the rejected message's MsgSeqNum (for the Reject RefSeqNum).
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> apply_inbound_sequence_reset(
        seqnum_t new_seqno, seqnum_t ref_seq) noexcept;

    // fixpp#563 (`.specify/563-564-callback-send.md` §2.1 "Reader"): the body of send(),
    // and whether it tests the outbound-callback depth. send() passes `apply`: a send
    // that finds toApp or toAdmin of this session on the stack awaits send_deferred_ and
    // returns its result. send_deferred_ passes `skip`. The choice is an argument and not
    // a member, so nothing is left set when the send returns early.
    enum class send_depth_test : std::uint8_t { skip, apply };
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> send_body_(
        std::span<const std::byte> app_payload, send_depth_test depth_test) noexcept;

    // fixpp#563 (§2.1 "The deferred path"): copies the payload, posts once onto the
    // session's executor, applies the cancellation test of §2.1 "Cancellation at the hop
    // (OD-1)", refuses the send if a close() has begun, then awaits send_body_ over the copy.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> send_deferred_(
        std::span<const std::byte> app_payload);

    // send_impl: the actual send pipeline (frame building + store_then_emit).
    // Called under the try of the noexcept send_body_, which catches asio::system_error
    // thrown on async cancellation. May throw on store awaitable cancellation.
    // [F5 Round-A drift fix: noexcept-throw trap separation]
    // disconnect_required (gate-b/r2 FQ-1): out-param set true ONLY at the two
    // commit-region producer sites (assign_outbound overflow, store_then_emit
    // fatal) — carries disconnect PROVENANCE out of send_impl so Session::send
    // can decide the transition by origin, not by re-classifying the returned
    // error value (a toApp passthrough can carry a store-block error value
    // without having reached the commit region). Default-false; the caller
    // must initialize it. [contracts/store-then-emit-disposition.md item 3]
    // fixpp#544 (B35, `.specify/544-hot-path-zero-alloc.md` §2.5; rulings R-9, R-10):
    // send_impl is the send tail. It builds into `frame_buf` through build_send_frame_,
    // then runs toApp, assign_outbound and store_then_emit over it, so `frame_buf` must
    // outlive the call. Its callers must be send_body_ (over the session's frame slot) or
    // send_fallback_leaf_ (over the leaf's own buffer); re-check with
    // `git grep -n "send_impl(" -- src include`.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> send_impl(
        std::span<const std::byte> app_payload, std::span<std::byte> frame_buf,
        bool& disconnect_required);

    // fixpp#544 §2.5: the frame build of Session::send, a non-coroutine. It runs the 020
    // payload checks, the 022 scanner and excision pass, the SendingTime(52) stamp, the
    // MsgSeqNum peek and the framing, in that order, and writes the frame into `out`. It
    // uses send_strip_scratch_ and send_body_scratch_ without the slot flag. That is sound
    // while it neither suspends nor calls an Application callback, because the strand runs
    // one handler at a time. The clock's now() is the injected dependency it calls, at the
    // position the stamp has always had.
    struct send_frame_built {
        std::size_t size = 0;
        seqnum_t seq = 0;
    };
    [[nodiscard]] fixpp::core::expected_t<send_frame_built> build_send_frame_(
        std::span<const std::byte> app_payload, std::span<std::byte> out);

    // fixpp#544 §2.5 (R-10): the fallback for a send that finds the frame slot held (a send
    // deferred from toApp, or overlapping one suspended in its store or its write). Its frame
    // owns a frame buffer, so it is over asio's recycler limit and allocates; it never
    // writes the slot flag. Its first statement is FIXPP_INBOUND_SPLIT_ENTRY(tic), the
    // callee half of the b3 boundary Session::send awaits it through.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> send_fallback_leaf_(
        bool tic, std::span<const std::byte> app_payload, bool& disconnect_required);

    // 015 T016(d) — emit the initial initiator Logon via the admin-builder path
    // (build_logon + assign_outbound + store_then_emit). Extracted from open()'s
    // initiator arm so it can be driven from TWO call sites:
    //   • open() (per-session-direct model, 013/014) — emitted AT open;
    //   • drive_reconnect() (engine lazy-connect model) — emitted POST-connect
    //     once install_reconnected_transport has rebound transport_send_ to the
    //     live sink (connect-then-Logon, FR-003 / E-1a).
    // On any failure (build overflow / seqnum overflow / store-or-transport
    // throw) it transitions the session to Disconnected and returns the error —
    // the caller propagates it. An exception that an await of its body lets out is
    // taken inside it and returned as a value: store_cancelled for a cancellation,
    // dispatch_aborted for any other (.specify/536-537-538-recovery-liveness.md
    // §10, D-OUT-5; ruling R-20). Does NOT perform the LogonSent transition (the
    // caller owns that: open() before the call, install_reconnected_transport
    // before drive_reconnect's call). [data-model §E-1a; T016(d); FR-003/FR-004]
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> emit_initiator_logon_() noexcept;

    // FQ-A (gate-b/r2): returns the live transport as a shared_ptr<Transport>.
    // The keepalive across the async_write co_await ensures the Transport is not
    // freed by registry_.clear() while the write is in-flight (Q-1 UAF fix).
    // Returns nullptr if no live transport is attached yet.
    [[nodiscard]] std::shared_ptr<fixpp::transport::Transport> live_transport_shared_()
        const noexcept;

    // FQ-A (gate-b/r2): one serialized live write. Acquires write_gate_, holds a
    // shared_ptr<Transport> keepalive across the async_write, releases the gate
    // on completion (success or error). Returns dispatch_aborted on:
    //   - write_gate_ acquire cancelled (operation_aborted from cancel_and_drain)
    //   - async_write returns !has_value() (any transport error)
    // NEVER holds the gate across any read — guards write-submit→complete only.
    // [transport.hpp In-flight exclusivity; FQ-A D-6;
    // feedback_async_mutex_us3_asio_cancel_and_subagent_seams]
    // 104 (contract RR-6 item 3): `held_back` when, after the gate's grant, a reset point has
    // run on this connection and the call carries no exemption: nothing is handed to the
    // transport, and the caller treats it as success with no transmit.
    enum class live_write_outcome : std::uint8_t { written, held_back };
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<live_write_outcome>>
    live_write_serialized_(std::span<const std::byte> frame,
                           wire_reset_exemption exemption = wire_reset_exemption::none,
                           write_class wclass = write_class::ordinary) noexcept;

    // run_logout_phase1: emit Logout frame, then wait for peer Logout-confirm
    // OR clock-bound 2 s timeout (session_logout_timeout, slot 73) under a
    // CHILD cancellation_state. Called from close(graceful) phase 1. When the Logout
    // was not sent it returns the error at once and does not wait
    // (.specify/536-537-538-recovery-liveness.md §10, D-OUT-6; ruling R-17).
    // On the cut route (a terminal close() started inside the Logout's toAdmin;
    // fixpp#590, `.specify/563-564-callback-send.md` §2.6) the Logout is stored
    // and not transmitted, and the step returns without the wait.
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<void>> run_logout_phase1() noexcept;

    // 027 T005 — replay_outbound_range_: extracted from the inline
    // ResendRequest-reply walk (session.cpp's `replay_outbound_range_` body). Replays stored
    // outbound app messages in [begin, requested_end] (or through current when
    // end_is_through_current=true) with PossDupFlag(43)=Y+OrigSendingTime(122)
    // at their original MsgSeqNum and SendingTime(52) restamped (fixpp#420); collapses
    // admin/absent runs — and any stored app message whose replay frame cannot be
    // built, which also emits session_event_resend_slot_gap_filled (fixpp#424) —
    // into SequenceReset-GapFill(123=Y). Transmit-only (does NOT advance the live
    // outbound counter, not re-stored). [const §VIII.5]: fixed stack buffers.
    //
    // TWO-VALUE END MODEL (data-model I-NEX-3, research D-5, contracts C3), with 104's
    // clamp in front of it (research D3.3a; contract U6, which supersedes 027
    // contracts/next-expected-msgseqnum.md C3's explicit-end case by name): after the
    // gate's wait and the store tail read,
    //   end_is_through_current = end_is_through_current || requested_end >= next
    // where `next` is the tail read's next outbound number, or peek_outbound() with no
    // store; then
    //   eff_end = (end_is_through_current || requested_end > our_last)
    //               ? our_last : requested_end   (store-walk upper bound)
    //   empty/short-store GapFill NewSeqNo =
    //               end_is_through_current ? peek_outbound() : (requested_end+1)
    // A single (begin, end_inclusive) signature would lose requested_end, which the
    // NewSeqNo of an explicit end below the next outbound number still needs. The
    // EndSeqNo=0 => through-current resolution is conveyed via end_is_through_current
    // (NOT re-derived inside the helper).
    //
    // Returns replay_outcome::completed on success (resend complete, remain in Active).
    // Returns replay_outcome::superseded when `arm` is set and logon_arm_superseded_(*arm)
    //   held before one of the walk's effects (093 plan OD-25): the walk stopped there.
    // Returns std::unexpected(app_callback_threw) when a GapFill toAdmin threw.
    // Returns std::unexpected(dispatch_aborted) on transport write error.
    // Returns std::unexpected(<the store's own code>) when a store read of the walk
    //   failed (fixpp#538; .specify/536-537-538-recovery-liveness.md, D-538-4): the
    //   read of the store's next outbound number, with any error; or a slot's
    //   retrieve, with any code but store_seqnum_gap, store_seqnum_invalid and
    //   store_invalid_range, which fold into the GapFill run. The walk stops there
    //   and writes nothing more.
    //   In every unexpected case the CALLER owns record_state_transition_(Disconnected).
    //   The helper NEVER calls record_state_transition_ directly (D-5).
    //
    // Callers:
    //   (1) ResendRequest handler (Active): begin=rr_begin, requested_end=rr_end
    //       (raw parsed EndSeqNo), end_is_through_current=(rr_end==0); no arm.
    //   (2) 789 honor path (T014/T015, US1): begin=X, requested_end=N-1,
    //       end_is_through_current=true; the Logon arm's expected state.
    enum class replay_outcome : std::uint8_t { completed, superseded };
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<replay_outcome>> replay_outbound_range_(
        fixpp::session::seqnum_t begin, fixpp::session::seqnum_t requested_end,
        bool end_is_through_current, std::optional<fsm_state> arm = std::nullopt) noexcept;

    // 027 — honor_peer_next_expected_: shared body for the 789-honor dispatch.
    // Extracted from the acceptor (NotConnected) and initiator (LogonSent)
    // handlers; both are byte-for-byte identical EXCEPT the input expressions.
    //
    // Inputs:
    //   raw_789    — the raw string_view of tag 789's value from the inbound Logon
    //                (may be empty if tag was present but had no value).
    //   present_789 — true iff tag 789 appeared in the inbound Logon frame.
    //   next_outbound_ref — the next-outbound seq the peer's 789 is compared against
    //                (031): acceptor passes the PRE-reply outbound (captured before the
    //                reply Logon consumes a seq); initiator passes current peek_outbound()
    //                (byte-identical). The three comparisons use this; the resend RANGE
    //                still reads the live peek_outbound() (INV-NEX-RANGE).
    //   arm        — the calling Logon arm's expected state (093 plan OD-25).
    //
    // Outcomes (D-10 ordering preserved: invalid-X FIRST, then X>N, then X<N):
    //   in_sync_continue     — X==N (in sync), or X<N resend succeeded; caller continues.
    //   ended_disconnected   — X==0 invalid OR X>N violation: helper emitted Logout,
    //                          called record_state_transition_(Disconnected), caller MUST
    //                          co_return expected_t<void>{} (terminal, already handled).
    //   superseded           — logon_arm_superseded_(arm) held after a suspension, before
    //                          the helper's next effect: it stopped there and wrote no
    //                          state; caller MUST co_return expected_t<void>{}.
    //   unexpected(err)      — X<N resend failed; helper called
    //                          record_state_transition_(Disconnected); caller MUST
    //                          co_return std::unexpected(err).
    //
    // The presence guard (cfg_.enable_next_expected_msg_seq_num && present_789)
    // remains at each call site so the knob-off / tag-absent no-op stays visible.
    enum class logon_789_outcome : std::uint8_t {
        in_sync_continue,
        ended_disconnected,
        superseded
    };
    [[nodiscard]] asio::awaitable<fixpp::core::expected_t<logon_789_outcome>>
    honor_peer_next_expected_(std::string_view raw_789, bool present_789,
                              fixpp::session::seqnum_t next_outbound_ref, fsm_state arm) noexcept;

    // fixpp#544 (B35, `.specify/544-hot-path-zero-alloc.md` §2.5; rulings R-9, R-10): the
    // send path's session-owned storage, allocated with the Session, so once per session
    // and never per message ([const §XV.1]).
    //   - send_strip_scratch_ and send_body_scratch_: build_send_frame_'s scratch, used
    //     only inside that synchronous helper;
    //   - send_frame_slot_: the frame Session::send's primary path builds into; it is read
    //     until store_then_emit returns;
    //   - send_slot_in_use_: set and cleared only by Session::send's RAII holder, on the
    //     session strand. A send that finds it set takes send_fallback_leaf_.
    static constexpr std::size_t kSendFrameBytes = 4096;
    std::array<std::byte, kSendFrameBytes> send_strip_scratch_{};
    std::array<std::byte, kSendFrameBytes> send_body_scratch_{};
    std::array<std::byte, kSendFrameBytes> send_frame_slot_{};
    bool send_slot_in_use_ = false;
    // 103 (research D5′, fixpp#588; data-model "Replay gate"): a resend answer holds it
    // exclusive, every emitter outside the inbound chain shared. Strand-confined. Bound to
    // exec_ at open().
    detail::replay_gate replay_gate_;

    // 101-inbound-reject-fidelity D7 (FR-007, FR-008): the inbound reply slot. A session Reject
    // or BusinessMessageReject answering an inbound frame is built in its site's own buffer
    // (the sizes below); when that build runs out of room it is rebuilt here, up to the
    // outbound ceiling kSendFrameBytes. Allocated with the Session, as send_frame_slot_ is.
    // Only the inbound reply sites use it, and the holder (inbound_reply_slot_hold) keeps
    // inbound_reply_slot_held_ set from the rebuild until the site's tail returns.
    std::array<std::byte, kSendFrameBytes> inbound_reply_slot_{};
    bool inbound_reply_slot_held_ = false;
    // Each inbound reply site's own buffer, one size for every site: a frame that fits is built
    // there, as before.
    static constexpr std::size_t kInboundReplySiteBytes = 512;

    // Sets inbound_reply_slot_held_ when a rebuild takes the slot, and clears it when the
    // site's coroutine frame releases the holder: on every return, a throw, or the frame's
    // destruction by a close.
    class inbound_reply_slot_hold {
    public:
        explicit inbound_reply_slot_hold(Session& s) noexcept : s_(&s) {}
        inbound_reply_slot_hold(const inbound_reply_slot_hold&) = delete;
        inbound_reply_slot_hold& operator=(const inbound_reply_slot_hold&) = delete;
        inbound_reply_slot_hold(inbound_reply_slot_hold&&) = delete;
        inbound_reply_slot_hold& operator=(inbound_reply_slot_hold&&) = delete;
        ~inbound_reply_slot_hold() {
            if (taken_) {
                s_->inbound_reply_slot_held_ = false;
            }
        }
        // The slot, taken for this holder. Defined in session.cpp, where the assertion is.
        [[nodiscard]] std::span<std::byte> take() noexcept;

    private:
        Session* s_;
        bool taken_ = false;
    };
    // The echo policy (research D7 steps 1 to 4) for a session Reject and for a
    // BusinessMessageReject: built in `site` with 372 = `ref_msg_type` verbatim; on
    // wire_field_value_truncated, rebuilt with 372 in the slot `hold` takes; a Reject only,
    // when that also runs out of room and the MsgType is not empty, rebuilt once more without
    // 372. An error means nothing is sent. Non-coroutines: they neither suspend nor call back.
    //
    // 108 (B65/B106) D1 supersedes 101's B-101-4 (371, 372 and 373 on every BeginString): each
    // build is encode_session_reject_'s.
    [[nodiscard]] fixpp::core::expected_t<std::span<std::byte>> build_inbound_reject_(
        std::span<std::byte> site, inbound_reply_slot_hold& hold, seqnum_t seq, seqnum_t ref_seq,
        int ref_tag_id, std::string_view ref_msg_type, int reason, std::string_view sending_time,
        std::string_view text) noexcept;
    // 108 research D1 (data-model E-2, contract C-1): shapes one session Reject against
    // reject_judging_table_() and encodes it into `out`. The one caller of the shaping step and of
    // detail::build_shaped_reject in this class. A non-coroutine: it neither suspends nor calls
    // back.
    [[nodiscard]] fixpp::core::expected_t<std::span<std::byte>> encode_session_reject_(
        std::span<std::byte> out, seqnum_t seq, seqnum_t ref_seq, int ref_tag_id,
        std::string_view ref_msg_type, int reason, std::string_view sending_time,
        std::string_view text) const noexcept;
    // 108 research D1: the table a receiving session's validate gate uses for MsgType 3, as this
    // session holds it: the transport route's on FIXT, else the session dictionary's. Null while
    // none is bound, and a Reject built then keeps today's shape.
    [[nodiscard]] fixpp::dict::table_view const* reject_judging_table_() const noexcept {
        if (fixt_routing_) {
            return transport_route_.owner != nullptr ? transport_route_.owner->get() : nullptr;
        }
        return inbound_tv_.get();
    }
    [[nodiscard]] fixpp::core::expected_t<std::span<std::byte>> build_inbound_business_reject_(
        std::span<std::byte> site, inbound_reply_slot_hold& hold, seqnum_t seq, seqnum_t ref_seq,
        std::string_view ref_msg_type, int business_reject_reason,
        std::string_view sending_time) noexcept;
};

}  // namespace fixpp::session
