// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_104_rigs.hpp — the reset_on_logout rigs of
// tests/session/test_104_reset_on_logout.cpp (104-sequence-reset-fidelity): the admin-counting
// application, the store doubles, Rol104 (a resend_gap Scene with a HookedStore), Live104 (an
// Engine session on plain_rig) and the late-parse filler, shared with the 107-too-low-peer-logout
// cells (107 tasks.md T031, which lifted them here from that file).
//
// Live104's transport reading needs FIXPP_TEST_PEER_HANG_UP_READING, which
// session/plain_engine_rig.hpp defines on the platforms that take it, so that header is included
// first.
#pragma once

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <asio/awaitable.hpp>
#include <asio/bind_cancellation_slot.hpp>
#include <asio/cancellation_signal.hpp>
#include <asio/co_spawn.hpp>
#include <asio/detached.hpp>
#include <asio/io_context.hpp>
#include <asio/use_future.hpp>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fixpp/core/error.hpp>
#include <fixpp/log/format_registry.hpp>
#include <fixpp/log/logger.hpp>
#include <fixpp/log/record.hpp>
#include <fixpp/session/direction.hpp>
#include <fixpp/session/message_store.hpp>
#include <fixpp/session/message_store_factory.hpp>
#include <fixpp/session/retrieve_visitor.hpp>
#include <fixpp/session/seqnum.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/session/session_event.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <fixpp/transport/tls_transport.hpp>
#include <fixpp/wire/offset_table.hpp>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <memory_resource>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "session/mock_reconnect_factory.hpp"
#include "session/plain_engine_rig.hpp"
#include "session/resend_gap_scene.hpp"
#include "session/test_104_support.hpp"
#include "support/blocking_write_transport.hpp"
#include "support/engine_test_access.hpp"
#include "support/extract_tag.hpp"
#include "support/hooked_store.hpp"
#include "support/log_capture.hpp"
#include "support/memory_store_test_access.hpp"
#include "support/seqnum_manager_test_access.hpp"
#include "support/session_executor_of.hpp"
#include "support/session_test_access.hpp"
#include "support/store_double.hpp"
#include "support/transport_double.hpp"

namespace fixpp::test_support::t104 {

using fixpp::session::close_mode;
using fixpp::session::direction_t;
using fixpp::session::fsm_state;
using fixpp::session::seqnum_t;
using fixpp::session::session_role;
using fixpp::session::session_test_access;
using fixpp::test_support::CallReading;
using fixpp::test_support::HookedStore;
using fixpp::test_support::HookedStoreFactory;
using fixpp::test_support::kHoldBound;
using fixpp::test_support::StoreLog;
namespace plain_rig = fixpp::test_support::plain_rig;
namespace rg = fixpp::test_support::resend_gap;

inline constexpr auto kReleaseBudget =
    std::chrono::duration_cast<std::chrono::milliseconds>(kHoldBound) / 2;

// The too-high Logout's bound T, ms, on the mock clock.
inline constexpr std::uint32_t kBoundT = 2000;
// session_test_access::peer_logout_phase's `none` and `pending`.
inline constexpr int kNone = 0;
inline constexpr int kPending = 1;

// Counts fromAdmin calls by MsgType, as 103's TooHighLogoutState103 cells do. A cell can make
// fromAdmin throw on or reject a Logout(35=5) or reject one other MsgType, make toAdmin throw on
// a Logout or on a Reject(35=3), run a hook at each toAdmin, read the manager's numbers inside
// onLogout, and read the state inside onCreate.
class AdminCountingApp104 final : public rg::GapApp {
public:
    enum class on_logout_from_admin : std::uint8_t { accept, throw_, reject };
    on_logout_from_admin logout_from_admin = on_logout_from_admin::accept;
    // When not empty, fromAdmin rejects a frame of this MsgType (app_do_not_send).
    std::string reject_from_admin_type;
    bool throw_on_logout_to_admin = false;
    bool throw_on_reject_to_admin = false;
    // Run inside each toAdmin with its MsgType, after the call is counted and before a throw.
    std::function<void(std::string_view)> to_admin_hook;
    fixpp::session::Session* session = nullptr;  // read inside onLogout and onCreate
    int on_create_calls = 0;
    std::optional<fsm_state> state_at_create;  // session->state() inside the first onCreate
    int on_logout_calls = 0;

    std::vector<std::string> from_admin_types;
    struct Numbers {
        seqnum_t next_in = 0;
        seqnum_t next_out = 0;
    };
    std::vector<Numbers> on_logout_numbers;  // one entry per onLogout call

    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        from_admin_types.emplace_back(msg.msg_type());
        if (msg.msg_type() == "5") {
            if (logout_from_admin == on_logout_from_admin::throw_) {
                throw std::runtime_error("AdminCountingApp104: fromAdmin");
            }
            if (logout_from_admin == on_logout_from_admin::reject) {
                return std::unexpected(fixpp::core::error::app_do_not_send);
            }
        }
        if (!reject_from_admin_type.empty() && msg.msg_type() == reject_from_admin_type) {
            return std::unexpected(fixpp::core::error::app_do_not_send);
        }
        return {};
    }
    void toAdmin(const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
                 const fixpp::session::SessionId& id) override {
        GapApp::toAdmin(msg, id);
        if (to_admin_hook) to_admin_hook(msg.msg_type());
        if (throw_on_logout_to_admin && msg.msg_type() == "5") {
            throw std::runtime_error("AdminCountingApp104: toAdmin");
        }
        if (throw_on_reject_to_admin && msg.msg_type() == "3") {
            throw std::runtime_error("AdminCountingApp104: toAdmin on a Reject");
        }
    }
    void onCreate(const fixpp::session::SessionId& /*id*/) override {
        ++on_create_calls;
        if (session != nullptr && !state_at_create) state_at_create = session->state();
    }
    std::function<void()> on_logout_hook;  // run inside each onLogout, after the reading
    void onLogout(const fixpp::session::SessionId& /*id*/) override {
        ++on_logout_calls;
        if (on_logout_hook) on_logout_hook();
        if (session == nullptr) return;
        auto& m = session_test_access::seqnum_mgr(*session);
        on_logout_numbers.push_back(
            {.next_in = m.next_inbound_unsafe(), .next_out = m.next_outbound_unsafe()});
    }
    [[nodiscard]] int from_admin_count(std::string_view msg_type) const {
        int n = 0;
        for (auto const& t : from_admin_types) n += static_cast<int>(t == msg_type);
        return n;
    }
};

// A MessageStore that forwards to a shared StoreDouble, so a cell keeps the double after the
// session is gone. It reports itself persistent, as StoreDouble's factories do by default.
class SharedStoreDouble104 final : public fixpp::session::MessageStore {
public:
    explicit SharedStoreDouble104(std::shared_ptr<fixpp::session::test::StoreDouble> d) noexcept
        : fixpp::session::MessageStore(flush_thunk_for<SharedStoreDouble104>()), d_{std::move(d)} {}
    asio::awaitable<fixpp::core::expected_t<void>> store(seqnum_t seq,
                                                         std::span<const std::byte> frame,
                                                         direction_t dir) noexcept override {
        return d_->store(seq, frame, dir);
    }
    asio::awaitable<fixpp::core::expected_t<void>> retrieve(
        seqnum_t begin, seqnum_t end, direction_t dir,
        fixpp::session::retrieve_visitor& visitor) noexcept override {
        return d_->retrieve(begin, end, dir, visitor);
    }
    asio::awaitable<fixpp::core::expected_t<seqnum_t>> next_seqnum(
        direction_t dir, bool increment) noexcept override {
        return d_->next_seqnum(dir, increment);
    }
    asio::awaitable<fixpp::core::expected_t<void>> reset() noexcept override {
        return (*d_).reset();
    }

private:
    std::shared_ptr<fixpp::session::test::StoreDouble> d_;
};
class StoreDoubleFactory104 final : public fixpp::session::MessageStoreFactory {
public:
    std::shared_ptr<fixpp::session::test::StoreDouble> store =
        std::make_shared<fixpp::session::test::StoreDouble>();
    [[nodiscard]] fixpp::core::expected_t<std::unique_ptr<fixpp::session::MessageStore>> make(
        std::string_view, std::string_view, std::pmr::memory_resource*, std::size_t,
        asio::any_io_executor) noexcept override {
        return std::make_unique<SharedStoreDouble104>(store);
    }
};

// tasks.md T028's store double: a HookedStore behind a store whose next armed outbound
// store() is refused without reaching the HookedStore, with store_cancelled or with
// store_io_failure, or (io_failure_after_store, tasks.md T038's R-5b) forwarded to the
// HookedStore and then answered store_io_failure, so the inner store has taken the number.
// Every other call, the reset calls and the flush included, goes to the HookedStore, so its
// per-call record and its log read as for a HookedStore.
//
// T038 adds two readings on the same double, through StoreSide104: the MsgType of every
// outbound store() call, recorded at the call whatever its outcome; and one selected outbound
// next_seqnum(_, false), which the HookedStore holds (its on_outbound_read, armed here), with
// the value it returned and StoreLog::writes.size() at its return.
enum class refuse_mode : std::uint8_t { none, cancelled, io_failure, io_failure_after_store };
struct StoreSide104 {
    bool hold_next_read = false;   // select the next outbound next_seqnum(_, false)
    bool arm_hooked_hold = false;  // read by the HookedStore's on_outbound_read
    bool read_selected = false;    // the selected read was issued
    std::optional<seqnum_t> held_read_value;
    std::optional<std::size_t> held_read_returned_at;  // StoreLog::writes.size() at its return
    std::vector<std::string> outbound_store_types;     // 35 of each outbound store() call
};
class RefusingStore104 final : public fixpp::session::MessageStore {
public:
    RefusingStore104(std::unique_ptr<HookedStore> inner, refuse_mode* next, StoreSide104* side,
                     StoreLog* log) noexcept
        : fixpp::session::MessageStore(flush_thunk_for<RefusingStore104>()),
          inner_{std::move(inner)},
          next_{next},
          side_{side},
          log_{log} {}
    asio::awaitable<fixpp::core::expected_t<void>> store(seqnum_t seq,
                                                         std::span<const std::byte> frame,
                                                         direction_t dir) noexcept override {
        if (dir == direction_t::outbound) {
            side_->outbound_store_types.push_back(rg::field(
                std::string_view{reinterpret_cast<const char*>(frame.data()), frame.size()}, 35));
        }
        if (dir == direction_t::outbound && *next_ != refuse_mode::none) {
            auto const m = *next_;
            *next_ = refuse_mode::none;
            if (m == refuse_mode::io_failure_after_store) return stored_then_failed(seq, frame);
            return refused(m);
        }
        return inner_->store(seq, frame, dir);
    }
    asio::awaitable<fixpp::core::expected_t<void>> retrieve(
        seqnum_t begin, seqnum_t end, direction_t dir,
        fixpp::session::retrieve_visitor& visitor) noexcept override {
        return inner_->retrieve(begin, end, dir, visitor);
    }
    asio::awaitable<fixpp::core::expected_t<seqnum_t>> next_seqnum(
        direction_t dir, bool increment) noexcept override {
        if (dir == direction_t::outbound && !increment && side_->hold_next_read) {
            side_->hold_next_read = false;
            side_->read_selected = true;
            return held_read();
        }
        return inner_->next_seqnum(dir, increment);
    }
    asio::awaitable<fixpp::core::expected_t<void>> reset() noexcept override {
        return (*inner_).reset();
    }
    asio::awaitable<fixpp::core::expected_t<void>> reset_to(seqnum_t next_in,
                                                            seqnum_t next_out) noexcept override {
        return inner_->reset_to(next_in, next_out);
    }
    asio::awaitable<fixpp::core::expected_t<void>> flush_for_session_close() {
        return inner_->flush_for_session_close();
    }

private:
    static asio::awaitable<fixpp::core::expected_t<void>> refused(refuse_mode const m) {
        co_return std::unexpected(m == refuse_mode::cancelled
                                      ? fixpp::core::error::store_cancelled
                                      : fixpp::core::error::store_io_failure);
    }
    asio::awaitable<fixpp::core::expected_t<void>> stored_then_failed(
        seqnum_t const seq, std::span<const std::byte> frame) {
        (void)co_await inner_->store(seq, frame, direction_t::outbound);
        co_return std::unexpected(fixpp::core::error::store_io_failure);
    }
    // The HookedStore's next_seqnum reads arm_hooked_hold synchronously when it is called, so
    // the hold it selects is this read's.
    asio::awaitable<fixpp::core::expected_t<seqnum_t>> held_read() {
        side_->arm_hooked_hold = true;
        auto r = co_await inner_->next_seqnum(direction_t::outbound, false);
        if (r) side_->held_read_value = *r;
        side_->held_read_returned_at = log_->writes.size();
        co_return r;
    }
    std::unique_ptr<HookedStore> inner_;
    refuse_mode* next_;
    StoreSide104* side_;
    StoreLog* log_;
};
class RefusingStoreFactory104 final : public fixpp::session::MessageStoreFactory {
public:
    RefusingStoreFactory104(std::shared_ptr<HookedStoreFactory> hooked, refuse_mode* next,
                            StoreSide104* side)
        : hooked_{std::move(hooked)}, next_{next}, side_{side} {}
    [[nodiscard]] bool yields_persistent_store() const noexcept override { return true; }
    [[nodiscard]] fixpp::core::expected_t<std::unique_ptr<fixpp::session::MessageStore>> make(
        std::string_view, std::string_view, std::pmr::memory_resource*, std::size_t,
        asio::any_io_executor) noexcept override {
        ++hooked_->log->stores_made;
        return std::make_unique<RefusingStore104>(
            std::make_unique<HookedStore>(hooked_->outbound_next, std::move(hooked_->hooks),
                                          hooked_->log, hooked_->mode),
            next_, side_, hooked_->log.get());
    }

private:
    std::shared_ptr<HookedStoreFactory> hooked_;
    refuse_mode* next_;
    StoreSide104* side_;
};

// The throwing-reset_to store double (contract RR-2 item 4, the close() wait): a HookedStore behind
// a store whose reset_to suspends once, by a post, and then throws std::runtime_error, counting
// each throw in `*throws`. The throw is inside the returned coroutine's body, so it reaches the
// unit through the awaitable and not out of the noexcept override. Every other call goes to the
// HookedStore.
class ThrowingResetToStore104 final : public fixpp::session::MessageStore {
public:
    ThrowingResetToStore104(std::unique_ptr<HookedStore> inner, int* throws) noexcept
        : fixpp::session::MessageStore(flush_thunk_for<ThrowingResetToStore104>()),
          inner_{std::move(inner)},
          throws_{throws} {}
    asio::awaitable<fixpp::core::expected_t<void>> store(seqnum_t seq,
                                                         std::span<const std::byte> frame,
                                                         direction_t dir) noexcept override {
        return inner_->store(seq, frame, dir);
    }
    asio::awaitable<fixpp::core::expected_t<void>> retrieve(
        seqnum_t begin, seqnum_t end, direction_t dir,
        fixpp::session::retrieve_visitor& visitor) noexcept override {
        return inner_->retrieve(begin, end, dir, visitor);
    }
    asio::awaitable<fixpp::core::expected_t<seqnum_t>> next_seqnum(
        direction_t dir, bool increment) noexcept override {
        return inner_->next_seqnum(dir, increment);
    }
    asio::awaitable<fixpp::core::expected_t<void>> reset() noexcept override {
        return (*inner_).reset();
    }
    asio::awaitable<fixpp::core::expected_t<void>> reset_to(
        seqnum_t /*next_in*/, seqnum_t /*next_out*/) noexcept override {
        // cppcheck-suppress throwInNoexceptFunction  // the body throws to the awaiter
        return post_then_throw();
    }
    asio::awaitable<fixpp::core::expected_t<void>> flush_for_session_close() {
        return inner_->flush_for_session_close();
    }

private:
    asio::awaitable<fixpp::core::expected_t<void>> post_then_throw() {
        co_await asio::post(co_await asio::this_coro::executor, asio::use_awaitable);
        throw_reset_to();
        co_return fixpp::core::expected_t<void>{};
    }
    void throw_reset_to() {
        ++*throws_;
        throw std::runtime_error("ThrowingResetToStore104: reset_to threw");
    }
    std::unique_ptr<HookedStore> inner_;
    int* throws_;
};
class ThrowingResetToStoreFactory104 final : public fixpp::session::MessageStoreFactory {
public:
    ThrowingResetToStoreFactory104(std::shared_ptr<HookedStoreFactory> hooked, int* throws)
        : hooked_{std::move(hooked)}, throws_{throws} {}
    [[nodiscard]] bool yields_persistent_store() const noexcept override { return true; }
    [[nodiscard]] fixpp::core::expected_t<std::unique_ptr<fixpp::session::MessageStore>> make(
        std::string_view, std::string_view, std::pmr::memory_resource*, std::size_t,
        asio::any_io_executor) noexcept override {
        ++hooked_->log->stores_made;
        return std::make_unique<ThrowingResetToStore104>(
            std::make_unique<HookedStore>(hooked_->outbound_next, std::move(hooked_->hooks),
                                          hooked_->log, hooked_->mode),
            throws_);
    }

private:
    std::shared_ptr<HookedStoreFactory> hooked_;
    int* throws_;
};

enum class store_kind : std::uint8_t { hooked, memory, store_double, refusing, throwing_reset_to };

// What a Rol104 builds; the defaults are R-1y's and R-1z's.
struct Opts104 {
    session_role role = session_role::initiator;
    bool reset_on_logout = true;
    bool reset_on_disconnect = false;
    store_kind store = store_kind::hooked;
    std::uint32_t logout_timeout_ms = kBoundT;
    bool with_clock = true;
    bool fail_held = false;  // HookedStore's fail_held: a held operation returns store_io_failure
    // When set, the session's TransportFactory (SessionConfig::transport_factory_override), so a
    // standalone initiator can drive_reconnect().
    std::shared_ptr<fixpp::transport::TransportFactory> transport_factory = nullptr;
    // The session's HeartBtInt and the HeartBtInt(108) of the peer's Logon.
    std::chrono::seconds heartbeat = rg::kHeartBtInt;
    // When set, the session's SessionConfig::logger_override.
    std::shared_ptr<fixpp::log::Logger> logger = nullptr;
};

// A Scene whose session has reset_on_logout and a HookedStore. Every member a store hook, a
// spawned close or a cell-local delivery touches is declared before the Scene, so it outlives
// whatever the Scene's teardown resumes; the destructor's body releases a hold first.
class Rol104 {
public:
    struct Control {
        bool hold_next_store = false;    // the next outbound store() holds until `released`
        bool hold_next_persist = false;  // the next inbound persist holds until `released`
        bool released = false;
        bool throw_next_write = false;  // the config-time sink throws on its next write
        refuse_mode refuse_next_store = refuse_mode::none;  // store_kind::refusing only
        StoreSide104 side;                                  // store_kind::refusing only
        int reset_to_throws = 0;  // store_kind::throwing_reset_to only: its reset_to's throws
    };
    struct CloseRun {
        bool started = false;  // set when spawn_close() is called, and never cleared
        bool done = false;
        std::optional<fixpp::core::expected_t<void>> result;
        std::vector<StoreLog::Write> writes_at_return;  // StoreLog::writes as close() returned
    };
    struct Delivery {
        bool done = false;
        std::optional<fixpp::core::expected_t<void>> first;
        std::optional<fixpp::core::expected_t<void>> second;
    };

    Control ctl;
    CloseRun close_run;
    Delivery delivery;
    std::deque<std::vector<std::byte>> frames;  // a cell-local delivery's bytes
    std::shared_ptr<HookedStoreFactory> factory = std::make_shared<HookedStoreFactory>();
    std::shared_ptr<StoreDoubleFactory104> double_factory =
        std::make_shared<StoreDoubleFactory104>();
    std::shared_ptr<AdminCountingApp104> app = std::make_shared<AdminCountingApp104>();
    rg::Scene s;

    explicit Rol104(session_role const role) : Rol104(Opts104{.role = role}) {}
    explicit Rol104(Opts104 const& o)
        : s{rg::Options{.role = o.role,
                        .heartbeat = o.heartbeat,
                        .with_clock = o.with_clock,
                        .app = app,
                        .with_store = o.store == store_kind::memory,
                        .logout_timeout_ms = o.logout_timeout_ms}} {
        factory->hooks.on_outbound_store = [c = &ctl] {
            if (!c->hold_next_store) return false;
            c->hold_next_store = false;
            return true;
        };
        factory->hooks.release_when = [c = &ctl] { return c->released; };
        factory->hooks.on_inbound_persist_call = [c = &ctl] {
            if (!c->hold_next_persist) return false;
            c->hold_next_persist = false;
            return true;
        };
        factory->hooks.on_outbound_read = [c = &ctl] {
            if (!c->side.arm_hooked_hold) return false;
            c->side.arm_hooked_hold = false;
            return true;
        };
        factory->hooks.fail_held = o.fail_held;
        // These cells read the state at a reset call; the transport reading is not read.
        factory->log->call_snapshot = [this] { return CallReading{.state = s.session->state()}; };
        s.cfg.reset_on_logout = o.reset_on_logout;
        s.cfg.reset_on_disconnect = o.reset_on_disconnect;
        if (o.store == store_kind::hooked) s.cfg.store_factory = factory;
        if (o.store == store_kind::store_double) s.cfg.store_factory = double_factory;
        if (o.transport_factory) {
            s.cfg.transport_factory_override = o.transport_factory;
            s.cfg.reconnect_endpoint = fixpp::transport::Endpoint{"127.0.0.1", 19099};
        }
        if (o.logger) s.cfg.logger_override = o.logger;
        if (o.store == store_kind::refusing) {
            s.cfg.store_factory = std::make_shared<RefusingStoreFactory104>(
                factory, &ctl.refuse_next_store, &ctl.side);
        }
        if (o.store == store_kind::throwing_reset_to) {
            s.cfg.store_factory =
                std::make_shared<ThrowingResetToStoreFactory104>(factory, &ctl.reset_to_throws);
        }
        s.cfg.transport_send = t104::throwing_sink(
            s.cfg.transport_send,
            [c = &ctl](std::span<const std::byte> /*frame*/) {
                return std::exchange(c->throw_next_write, false);
            },
            "Rol104: the sink's write failed");
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        app->session = s.session.get();
    }
    Rol104(Rol104 const&) = delete;
    Rol104& operator=(Rol104 const&) = delete;
    ~Rol104() { ctl.released = true; }

    [[nodiscard]] StoreLog& log() const { return *factory->log; }

    using Numbers = t104::Numbers104;
    [[nodiscard]] Numbers manager_numbers() const { return t104::manager_numbers(*s.session); }
    // The store's next inbound and outbound numbers: a StoreDouble's directly, a MemoryStore's
    // (the HookedStore's inner one, or the session's own) through next_seqnum(dir, false),
    // pumped. Empty when a read fails or does not return.
    [[nodiscard]] std::optional<Numbers> store_numbers(store_kind const k) {
        if (k == store_kind::store_double) {
            return Numbers{.in = double_factory->store->current_next_inbound(),
                           .out = double_factory->store->current_next_outbound()};
        }
        fixpp::session::MessageStore* st = k == store_kind::hooked || k == store_kind::refusing
                                               ? factory->log->inner.get()
                                               : session_test_access::store(*s.session);
        return t104::read_store_numbers(st, s, kReleaseBudget);
    }
    [[nodiscard]] int phase() const { return session_test_access::peer_logout_phase(*s.session); }
    [[nodiscard]] int bound_count() const {
        return session_test_access::peer_logout_bound_count(*s.session);
    }

    // Starts close(mode); close_run records its result and StoreLog::writes in the handler
    // in which close() returns.
    void spawn_close(close_mode const mode) {
        close_run.started = true;
        asio::co_spawn(
            fixpp::test_support::session_executor_of(*s.session, s.ioc),
            [this, mode]() -> asio::awaitable<void> {
                close_run.result = co_await s.session->close(mode);
                close_run.writes_at_return = factory->log->writes;
                close_run.done = true;
            },
            asio::detached);
    }
    // Pumps the close for `budget`; true if it returned. When it has not, the mock clock is
    // moved past logon_timeout_ms (the bound of close()'s wait) and the close is pumped to
    // its end, so the cell ends on its assertion and not on a hang.
    [[nodiscard]] bool close_returned_within(std::chrono::milliseconds const budget) {
        if (s.pump_until([this] { return close_run.done; }, budget)) return true;
        s.mock->advance(std::chrono::milliseconds{s.cfg.logon_timeout_ms} +
                        std::chrono::milliseconds{1});
        (void)s.pump_until([this] { return close_run.done; });
        return false;
    }

    // Delivers two frames back to back from one coroutine, as the read pump does: nothing
    // runs on the context between the first frame's return and the second's start.
    void spawn_one_delivery(std::vector<std::byte> first, std::vector<std::byte> second) {
        frames.push_back(std::move(first));
        frames.push_back(std::move(second));
        auto const a = std::span<const std::byte>{frames[frames.size() - 2]};
        auto const b = std::span<const std::byte>{frames.back()};
        asio::co_spawn(
            fixpp::test_support::session_executor_of(*s.session, s.ioc),
            [this, a, b]() -> asio::awaitable<void> {
                delivery.first = co_await s.session->on_inbound_frame(a);
                delivery.second = co_await s.session->on_inbound_frame(b);
                delivery.done = true;
            },
            asio::detached);
    }

    // The reset_to calls on the record.
    [[nodiscard]] std::vector<StoreLog::Call> reset_tos() const {
        std::vector<StoreLog::Call> out;
        for (auto const& c : log().calls) {
            if (c.kind == StoreLog::call_kind::reset_to) out.push_back(c);
        }
        return out;
    }
    [[nodiscard]] bool close_reset_wait_expired() const {
        return std::ranges::any_of(s.session->recent_events(), [](auto const& ev) {
            return std::holds_alternative<fixpp::session::session_event_close_reset_wait_expired>(
                ev);
        });
    }
};

// One engine-managed session on plain_rig with reset_on_logout, a HookedStore and an
// admin-counting application. Members the hooks and spawned coroutines touch are declared
// before the Rig.
class Live104 {
public:
    struct CloseRun {
        bool done = false;
        std::vector<StoreLog::Write> writes_at_return;
    };
    Rol104::Control ctl;
    std::shared_ptr<CloseRun> close_run = std::make_shared<CloseRun>();
    std::shared_ptr<HookedStoreFactory> factory = std::make_shared<HookedStoreFactory>();
    std::shared_ptr<AdminCountingApp104> app = std::make_shared<AdminCountingApp104>();
    plain_rig::Rig rig{app};
    std::shared_ptr<fixpp::session::Session> sess;

    explicit Live104(session_role const role, std::uint32_t const logout_timeout_ms = kBoundT) {
        factory->hooks.on_outbound_store = [c = &ctl] {
            if (!c->hold_next_store) return false;
            c->hold_next_store = false;
            return true;
        };
        factory->hooks.release_when = [c = &ctl] { return c->released; };
        factory->log->call_snapshot = [this] {
#ifdef FIXPP_TEST_PEER_HANG_UP_READING
            bool const open = !plain_rig::peer_sees_hang_up(rig.peer);
#else
            bool const open = false;
#endif
            return CallReading{.state = sess ? sess->state() : fsm_state::NotConnected,
                               .transport_open = open};
        };
        cfg_ = rig.cfg(role);
        cfg_.reset_on_logout = true;
        cfg_.store_factory = factory;
        cfg_.logout_disconnect_timeout_ms = logout_timeout_ms;
    }
    Live104(Live104 const&) = delete;
    Live104& operator=(Live104 const&) = delete;
    ~Live104() {
        ctl.released = true;
        rig.stop();
    }

    [[nodiscard]] bool start_to_active() {
        // The Engine makes the Session at its connection, so it is looked up once Active.
        if (!rig.start(cfg_) || !rig.to_active()) return false;
        sess = rig.session();
        if (!sess) return false;
        app->session = sess.get();
        return true;
    }
    // The session's config, edited before start_to_active().
    [[nodiscard]] fixpp::session::SessionConfig& config() { return cfg_; }
    [[nodiscard]] StoreLog& log() const { return *factory->log; }
    [[nodiscard]] Rol104::Numbers manager_numbers() const { return t104::manager_numbers(*sess); }
    [[nodiscard]] std::optional<Rol104::Numbers> store_numbers() {
        return t104::read_store_numbers(factory->log->inner.get(), rig.ioc, [&](auto pred) {
            return rig.run_until(std::move(pred), kReleaseBudget);
        });
    }
    [[nodiscard]] std::vector<std::string> peer_frames(std::string_view msg_type) const {
        return plain_rig::frames_of_type(rig.peer.received, msg_type);
    }
    void spawn_close(close_mode const mode) {
        asio::any_io_executor const ex = sess->executor().underlying();
        auto const s = sess;
        auto const run = close_run;
        auto const lg = factory->log;
        asio::co_spawn(
            ex,
            [s, run, lg, mode]() -> asio::awaitable<void> {
                (void)co_await s->close(mode);
                run->writes_at_return = lg->writes;
                run->done = true;
            },
            asio::detached);
    }
    [[nodiscard]] bool close_returned_within(std::chrono::milliseconds const budget) {
        if (rig.run_until([&] { return close_run->done; }, budget)) return true;
        rig.clock->advance(std::chrono::milliseconds{cfg_.logon_timeout_ms} +
                           std::chrono::milliseconds{1});
        (void)rig.run_until([&] { return close_run->done; });
        return false;
    }
    [[nodiscard]] std::string gap_fill(std::uint32_t begin, std::uint32_t new_seq_no) const {
        return rig.msg("4", begin,
                       "43=Y\x01"
                       "122=" +
                           rig.sending_time() + "\x01" + "123=Y\x01" +
                           "36=" + std::to_string(new_seq_no) + "\x01");
    }

private:
    fixpp::session::SessionConfig cfg_;
};

// More fields than the session's lowered inbound entry cap, so the arm's late parse fails
// (093's input: unparseable_frame_disposition_test.cpp's late-site cells).
inline std::string late_parse_filler() {
    std::string out;
    for (std::size_t i = 0; i < fixpp::wire::default_max_offset_entries + 100; ++i) {
        out += std::to_string(5000 + i) + "=v\x01";
    }
    return out;
}

}  // namespace fixpp::test_support::t104
