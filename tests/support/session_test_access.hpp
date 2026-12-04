#pragma once
// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/support/session_test_access.hpp — TEST-ONLY access to Session internals.
//
// fixpp#511: `Session` declares `friend struct session_test_access;`
// unconditionally. Define this struct only in this header; a differing
// definition of this struct elsewhere in the program is an ODR violation
// (ill-formed, no diagnostic required).
// A test that needs private state includes this header. Add new accessors HERE,
// never as members of `Session` gated behind a test macro: the library is
// compiled without it, so a TU that defined the macro would see a different
// `Session`. Never installed; production targets must not include this
// header. Needs no test macro.

#include <asio/awaitable.hpp>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <fixpp/session/session.hpp>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace fixpp::session {

struct session_test_access {
    // The internal SeqnumManager. Drain-contract tests (009 T021, FR-011) acquire
    // its async_mutex directly to manufacture a holder that is in flight when
    // close() drains it; other tests seed or read the counters.
    [[nodiscard]] static SeqnumManager& seqnum_mgr(Session& s) noexcept { return s.seqnum_mgr_; }

    // Drive store_then_emit with a caller-supplied frame (034 T010). Its over-bound
    // branch (frame.size() > kMaxMaskableLogonBytes) is production-unreachable,
    // because build_logon caps its output at that bound; a hand-crafted larger 35=A
    // frame exercises the fail-closed skip-store-but-transmit branch against the
    // real bound.
    [[nodiscard]] static asio::awaitable<fixpp::core::expected_t<void>> store_then_emit(
        Session& s, seqnum_t stamped_seq, std::span<const std::byte> frame) noexcept {
        return s.store_then_emit(stamped_seq, frame);
    }

    // Drive persist_inbound_advance_ directly (104, cell R-1r's seam arms). No pump arm issues
    // an inbound persist once a reset point has run, so contract RR-4's boundary in it is
    // witnessed through this forwarder.
    [[nodiscard]] static asio::awaitable<fixpp::core::expected_t<void>> persist_inbound_advance(
        Session& s) noexcept {
        return s.persist_inbound_advance_();
    }

    // True iff the session validates: validate_inbound_messages and open() set a route with a
    // validator (099-fixt-appl-version-validation, data-model E-6). A FIXT session's route holds
    // one whether it validates or not. Lets 041 T016 (SC-005) prove the default path constructs
    // none.
    [[nodiscard]] static bool has_validator(Session const& s) noexcept {
        return s.cfg_.validate_inbound_messages && s.session_route_.validator != nullptr;
    }

    // 101-inbound-reject-fidelity W101-51: refuse_active_frame_ called directly with the route
    // the Active arm would select for `frame` and a header the cell builds. The SessionRejectReason
    // of its refusal, or -1 when it passes the frame. A template so this header needs no include
    // of the internal FrameHeader.
    template <class FrameHeaderT>
    [[nodiscard]] static int refuse_active_frame_reason(Session const& s,
                                                        std::span<const std::byte> frame,
                                                        FrameHeaderT const& hdr) noexcept {
        auto const route = s.select_route_(frame, /*establishment_arm=*/false);
        auto const v = s.refuse_active_frame_(frame, hdr, route);
        return v.outcome == Session::validate_outcome::reject ? v.reject.reason : -1;
    }

    // 108-inbound-refusal-reasons (tasks.md T020): validate_inbound_ over the route the Active arm
    // would select for `frame`, as a receiving session's gate validates the frame. First: the
    // SessionRejectReason of its refusal, -1 when it passes the frame, -2 when its parse fails;
    // second: the refusal's RefTagID. The session must validate (has_validator). A template for
    // the reason refuse_active_frame_reason gives.
    template <class FrameHeaderT>
    [[nodiscard]] static std::pair<int, int> validate_inbound_reason(
        Session const& s, std::span<const std::byte> frame, FrameHeaderT const& hdr) noexcept {
        auto const route = s.select_route_(frame, /*establishment_arm=*/false);
        auto const v = s.validate_inbound_(frame, hdr, route);
        switch (v.outcome) {
            case Session::validate_outcome::pass:
                return {-1, 0};
            case Session::validate_outcome::parse_failed:
                return {-2, 0};
            case Session::validate_outcome::reject:
                break;
        }
        return {v.reject.reason, v.reject.ref_tag_id};
    }

    // Hands a route set to a session right after construction and before open(), as the role
    // loops do through session_engine_access (099, tasks.md T007, T039).
    static void adopt_routes(Session& s, std::shared_ptr<const detail::fixt_route_set> set) {
        s.routes_ = std::move(set);
    }

    // data-model E-10's msg_type_defaults_, in stored order, and its capacity (099, W-25). Read
    // them while nothing pumps.
    [[nodiscard]] static std::vector<std::pair<std::string, fixpp::dict::application_version>>
    msg_type_defaults(Session const& s) {
        std::vector<std::pair<std::string, fixpp::dict::application_version>> out;
        out.reserve(s.msg_type_defaults_.size());
        for (auto const& e : s.msg_type_defaults_) {
            out.emplace_back(std::string(e.msg_type, e.len), e.version);
        }
        return out;
    }
    [[nodiscard]] static std::size_t msg_type_defaults_capacity(Session const& s) noexcept {
        return s.msg_type_defaults_.capacity();
    }
    [[nodiscard]] static void const* msg_type_defaults_block(Session const& s) noexcept {
        return s.msg_type_defaults_.data();
    }

    // The route set the session holds: null on a non-FIXT session (099, W-15).
    [[nodiscard]] static std::shared_ptr<const detail::fixt_route_set> routes(Session const& s) {
        return s.routes_;
    }

    // True iff the session reached lifecycle::closed_drained. The issue #151 C-ABI
    // reaped-close tests wait on this: onLogout fires on the Active edge, before the
    // drain completes, so a fixed sleep could race the closing window.
    [[nodiscard]] static bool is_drained(Session const& s) noexcept {
        return s.state_ == Session::lifecycle::closed_drained;
    }

    // True iff close() has begun and has not completed (lifecycle::closing). A cell
    // whose hook starts a close() reads it to show the close ran to its first suspension.
    [[nodiscard]] static bool is_closing(Session const& s) noexcept {
        return s.state_ == Session::lifecycle::closing;
    }

    // True iff live_peer_id_ holds a value. 043 T008 asserts that both transport
    // attach paths leave it empty on insecure_plain_tcp (D-10).
    [[nodiscard]] static bool live_peer_id_has_value(Session const& s) noexcept {
        return s.live_peer_id_.has_value();
    }

    // The inbound limit L open() stored (093, data-model E-2). Q-13 reads it.
    [[nodiscard]] static std::uint32_t inbound_limit(Session const& s) noexcept {
        return s.inbound_limit_;
    }

    // The capacity of the carry open() allocated: L plus one read (093, data-model E-2).
    [[nodiscard]] static std::size_t carry_capacity(Session const& s) noexcept {
        // Precondition: open() succeeded, so carry_ holds a value.
        // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
        return s.carry_->capacity();
    }

    // The size of the per-session parse buffer open() allocated (093, data-model E-2).
    [[nodiscard]] static std::size_t parse_buffer_bytes(Session const& s) noexcept {
        return s.inbound_parse_buf_.size();
    }

    // How many requests the parse buffer's spill witness has seen: every allocation an
    // inbound parse, or a lazy read inside a callback, made past the buffer (093,
    // contract C-3 I-2).
    [[nodiscard]] static std::uint64_t parse_spills(Session const& s) noexcept {
        return s.parse_spill_witness_.spills();
    }

    // Shortens the parse buffer to its first `bytes` (093, contract C-3 I-4): an
    // admitted frame's parse then draws past it, which reaches the spill witness. The
    // defence cells use it after open(); `bytes` must not exceed the current size.
    static void shrink_parse_buffer(Session& s, std::size_t bytes) noexcept {
        s.inbound_parse_buf_ = s.inbound_parse_buf_.first(bytes);
    }

    // Lowers the entry cap every inbound parse runs under (093, data-model E-2): a
    // frame with more fields than `n` then fails its parse with wire_offset_table_full
    // on every lane. The defence cells use it after open().
    static void lower_inbound_entry_cap(Session& s, std::size_t n) noexcept {
        s.inbound_entry_cap_ = n;
    }

    // Whether a 141=Y reset unit's store operation is in flight (093, data-model E-10).
    [[nodiscard]] static bool reset_unit_in_flight(Session const& s) noexcept {
        return s.reset_unit_in_flight_;
    }

    // Whether Engine::stop()'s step 1 has run on the session's strand (093, data-model
    // E-13).
    // What Engine::stop() calls on each of its sessions first (103 tasks T059, R-588-f(2)),
    // for a cell that drives a Session with no Engine.
    static void note_engine_stop(Session& s) noexcept { s.note_engine_stop_(); }
    [[nodiscard]] static bool engine_stop_requested(Session const& s) noexcept {
        return s.engine_stop_requested_;
    }

    // ensure_hydrated_'s re-entrancy flag (.specify/536-537-538-recovery-liveness.md,
    // D-CAN-1, "One member the unwinding would leave set"). Read it on the session
    // strand.
    [[nodiscard]] static bool hydrating(Session const& s) noexcept { return s.hydrating_; }

    // run_logout_phase1's wake for the peer's confirming Logout
    // (.specify/536-537-538-recovery-liveness.md, D-536-3): non-null only while that
    // wait is in flight. A cell reads whether it is set, or wraps it to count its
    // calls. Session strand only.
    [[nodiscard]] static std::function<void()>& logout_wait_wake(Session& s) noexcept {
        return s.logout_wait_wake_;
    }

    // Whether a TestRequest of the liveness loop is pending: the loop wrote one and no
    // Heartbeat has answered it (fixpp#537, .specify/536-537-538-recovery-liveness.md,
    // D-537-6 and D-537-8). Session strand only.
    [[nodiscard]] static bool test_request_pending(Session const& s) noexcept {
        return !s.pending_test_req_id_.empty();
    }

    // Seeds the per-session TestReqID counter, as a Session that has issued that many
    // TestRequests would hold it (105-transport-liveness, contract C-1 row 8). Session strand
    // only.
    static void set_next_test_request_id(Session& s, std::uint32_t n) noexcept {
        s.next_test_request_id_ = n;
    }

    // Whether a resend is outstanding: the session sent a ResendRequest and NextNumIn has
    // not passed the gap it recorded (fixpp#537, D-537-5). Session strand only.
    [[nodiscard]] static bool resend_outstanding(Session const& s) noexcept {
        return s.reconnect_fsm_.is_awaiting_resend();
    }

    // The instant of the session's clock at which the last frame reached the inbound
    // liveness writer. A cell that moved a mock clock before it sent a frame over a socket
    // reads it to tell when that frame reached the session. Session strand only.
    [[nodiscard]] static fixpp::core::steady_time_point last_inbound_steady(
        Session const& s) noexcept {
        return s.last_inbound_steady_;
    }

    // The session's store, or null before open() (093 plan OD-25: a cell issues a
    // competing store operation on it).
    [[nodiscard]] static MessageStore* store(Session& s) noexcept { return s.store_.get(); }

    // 103 (fixpp#577, research D4.2 to D4.6): the pending-Logout mark's phase (0 none,
    // 1 pending, 2 acking), the Logout owner, and the bound's join counter. Read on the
    // session's strand.
    [[nodiscard]] static int peer_logout_phase(Session const& s) noexcept {
        return static_cast<int>(s.peer_logout_.phase);
    }
    [[nodiscard]] static bool logout_in_flight(Session const& s) noexcept {
        return s.logout_in_flight_;
    }
    // 103 Phase 9: the liveness loops' join counter, the callback depth, the connection
    // generation. Read on the session's strand.
    [[nodiscard]] static int liveness_count(Session const& s) noexcept {
        return s.liveness_counter_->load(std::memory_order_acquire);
    }
    [[nodiscard]] static std::uint32_t callback_depth(Session const& s) noexcept {
        return s.callback_depth_;
    }
    [[nodiscard]] static std::uint32_t conn_gen(Session const& s) noexcept { return s.conn_gen_; }
    // 105 (research D10, the spawn-failure seams): the close frame's spawn fails while the
    // predicate returns true; and the close frame's join counter.
    static void set_close_frame_spawn_fails(Session& s, std::function<bool()> fails) {
        s.close_frame_spawn_fails_ = std::move(fails);
    }
    [[nodiscard]] static int connection_close_count(Session const& s) noexcept {
        return s.connection_close_counter_->load(std::memory_order_acquire);
    }
    // 105-transport-liveness (data-model E-3): the ending Logout's state and seams.
    using ending_phase = Session::ending_wait_state::phase_t;
    [[nodiscard]] static ending_phase ending_wait_phase(Session const& s) noexcept {
        return s.ending_wait_.phase;
    }
    [[nodiscard]] static bool ending_wait_cut(Session const& s) noexcept {
        return s.ending_wait_.cut;
    }
    [[nodiscard]] static int ending_logout_bound_count(Session const& s) noexcept {
        return s.ending_logout_bound_counter_->load(std::memory_order_acquire);
    }
    static void set_ending_bound_spawn_fails(Session& s, std::function<bool()> fails) {
        s.ending_bound_spawn_fails_ = std::move(fails);
    }
    static void set_ending_bound_race_throws(Session& s, std::function<bool()> throws) {
        s.ending_bound_race_throws_ = std::move(throws);
    }
    // 106-logon-guards-write-bounds (tasks.md T031): the connection bound's seams and the Logon
    // arms' commit-freeze hook.
    static void set_connection_bound_spawn_fails(Session& s, std::function<bool()> fails) {
        s.connection_bound_spawn_fails_ = std::move(fails);
    }
    static void set_connection_bound_wait_throws(Session& s, std::function<bool()> throws) {
        s.connection_bound_wait_throws_ = std::move(throws);
    }
    static void set_commit_freeze_hook(Session& s, std::function<void()> hook) {
        s.commit_freeze_hook_ = std::move(hook);
    }
    // 106 (tasks.md T078, T083): the ending claim, as its enumerator's value (0 is none), and
    // the connection bound's join counter, for the seam cells.
    [[nodiscard]] static int ending_claim(Session const& s) noexcept {
        return static_cast<int>(s.ending_claim_);
    }
    [[nodiscard]] static int connection_bound_count(Session const& s) noexcept {
        return s.connection_bound_counter_->load(std::memory_order_acquire);
    }
    static void wake_connection_bound(Session& s) noexcept { s.wake_connection_bound_(); }
    // 106 (contract C-4.3): the write limit's epoch counter, so a cell can place the next limited
    // write's epoch at the counter's wrap. Session strand only.
    static void set_write_epoch(Session& s, std::uint32_t epoch) noexcept {
        s.write_epoch_ = epoch;
    }
    // 106 (data-model E-3): the two marks the connection bound reads, the liveness loop's emit
    // not returned and a limited write in flight. Session strand only.
    [[nodiscard]] static bool emit_in_flight(Session const& s) noexcept {
        return s.emit_in_flight_;
    }
    [[nodiscard]] static bool write_in_flight(Session const& s) noexcept {
        return s.write_in_flight_;
    }
    [[nodiscard]] static int peer_logout_bound_count(Session const& s) noexcept {
        return s.peer_logout_bound_counter_->load(std::memory_order_acquire);
    }
    // The bound's two test seams (cells F1, F2): the bound awaits the first before its
    // first test, and the second between its publish-and-re-test and its race's wait.
    static void set_peer_logout_bound_hold_first_run(Session& s,
                                                     std::function<asio::awaitable<void>()> hold) {
        s.peer_logout_bound_hold_first_run_ = std::move(hold);
    }
    static void set_peer_logout_bound_hold_before_race(
        Session& s, std::function<asio::awaitable<void>()> hold) {
        s.peer_logout_bound_hold_before_race_ = std::move(hold);
    }
    // Whether the bound's wake is published (research D4.4). Read on the session's strand.
    [[nodiscard]] static bool peer_logout_wake_published(Session const& s) noexcept {
        return static_cast<bool>(s.peer_logout_wake_);
    }
    // Drops a published wake without calling it. A cell calls it only once it has failed on
    // finding a wake published where none may be, so that its teardown does not call through
    // a wake whose timer is gone and the cell ends as a test failure, not an abort.
    static void drop_peer_logout_wake(Session& s) noexcept { s.peer_logout_wake_ = nullptr; }
    // Replaces the config-time transport callback open() installed (a direct-Session cell's
    // sink), so a cell can make the transport fail after the session is open.
    static void set_transport_send(Session& s,
                                   std::function<void(std::span<const std::byte>)> send) {
        s.transport_send_ = std::move(send);
    }

    // The session's replay gate (103, research D5′): a cell reads whether a walk waits at
    // it. Read it on the session's strand.
    [[nodiscard]] static detail::replay_gate const& replay_gate(Session const& s) noexcept {
        return s.replay_gate_;
    }

    // The numeric value of the session's Session::lifecycle (see the enum in session.hpp
    // for the names). Read it on the session's strand.
    [[nodiscard]] static int lifecycle_value(Session const& s) noexcept {
        return static_cast<int>(s.state_);
    }

    // The send path's frame-slot flag (fixpp#544 §2.5). Read and write it on the session
    // strand. A flag the test sets stays set: Session::send's holder clears only a flag it
    // set itself, and the fallback leaf never writes it.
    [[nodiscard]] static bool& send_slot_in_use(Session& s) noexcept { return s.send_slot_in_use_; }

    // The engine's outbound frame ceiling, Session::kSendFrameBytes, read by name so a cell
    // sizes its inputs off it rather than off a typed number (101-inbound-reject-fidelity,
    // tasks.md T005).
    [[nodiscard]] static constexpr std::size_t send_frame_bytes() noexcept {
        return Session::kSendFrameBytes;
    }

    // 101-inbound-reject-fidelity D7 (tasks.md T046): whether an inbound reply holds the inbound
    // reply slot, and each inbound reply site's own buffer, read by name.
    [[nodiscard]] static bool inbound_reply_slot_held(Session const& s) noexcept {
        return s.inbound_reply_slot_held_;
    }
    // The slot's bytes: a cell clears them before a reply and reads afterwards whether the
    // reply was rebuilt there.
    [[nodiscard]] static std::span<std::byte> inbound_reply_slot(Session& s) noexcept {
        return std::span<std::byte>{s.inbound_reply_slot_};
    }
    // The size of every inbound reply site's own buffer.
    [[nodiscard]] static constexpr std::size_t reply_site_buffer_bytes() noexcept {
        return Session::kInboundReplySiteBytes;
    }
    // The best-effort Reject leaf (answers a fromAdmin reject of SequenceReset or Logout), for
    // its unit cell (tasks.md T047): the awaitable, which the cell spawns on the session's
    // executor.
    [[nodiscard]] static asio::awaitable<fixpp::core::expected_t<void>>
    inbound_reject_best_effort_leaf(Session& s, seqnum_t ref_seq, std::string_view ref_msg_type,
                                    int reason, std::string_view sending_time) {
        return s.inbound_reject_best_effort_leaf_(false, ref_seq, ref_msg_type, reason,
                                                  sending_time);
    }

    // Enters a callback_dispatch_scope on `s`, as a callback site of the session does,
    // without a callback running; the scope ends when the returned object is destroyed
    // (fixpp#564). The scope touches the guard's state only, so a session that was never
    // opened will do, and that state is then all that two threads holding `s` share.
    [[nodiscard]] static Session::callback_dispatch_scope enter_callback_scope(
        Session const& s) noexcept {
        return Session::callback_dispatch_scope{s};
    }

    // The count of terminal close() calls that have taken close()'s wait for a callback to
    // return, and the record that a graceful close's Logout was cut (fixpp#590;
    // `.specify/563-564-callback-send.md` §2.6 "The mechanism", statements 1 and 4). They
    // are readings: a cell prints them and asserts effects, not these values. Read them on
    // the session's serialisation domain.
    [[nodiscard]] static std::uint64_t waited_terminal_closes(Session const& s) noexcept {
        return s.waited_terminal_closes_;
    }
    [[nodiscard]] static bool logout_cut(Session const& s) noexcept { return s.logout_cut_; }

    // 104 (data-model "`logout_seen_`"): the receipt marker, read by value, and its type
    // under a name a cell can spell (the type is private to Session). Read it on the
    // session's serialisation domain.
    using receipt_marker = Session::receipt_marker;
    [[nodiscard]] static receipt_marker logout_seen(Session const& s) noexcept {
        return s.logout_seen_;
    }
};

}  // namespace fixpp::session
