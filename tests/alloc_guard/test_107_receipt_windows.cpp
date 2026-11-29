// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/alloc_guard/test_107_receipt_windows.cpp
//
// 107-too-low-peer-logout T163c (ruling R18, claim-ok: a ruling id; plan, Constitution Check,
// post-design row VIII §5, XV §1): the route windows of the received-Logout endings, on the 544
// run-thread rig (tests/support/run_thread_engine_rig.hpp), for the mallocnesia interceptor, which
// sees std::aligned_alloc. Rows D1 (the peer's in-sequence Logout, the control), D5 (the too-low
// Logout's receipt sub-arm) and D11a (a pending mark claimed through send_ending_logout_ by a
// too-low non-Logout frame, the owed-reset consumer), each with reset_on_logout set.
//
// COLD WINDOWS. Each window is the session's first ending in the run thread's scheduler call:
// the Engine's acceptor serves one connection per registered session (run_accept_loop returns
// after its read pump), so the rig cannot run the same ending on an earlier connection first.
// asio's recycler, which belongs to the scheduler call, may therefore not yet hold the route's
// blocks, and a reading of these windows is recorded, never asserted: no interceptor
// registration is made for them.
//
// THE WINDOW. It opens before the peer's frame is written (the run thread may process the frame
// as soon as it is on the socket) and closes at the peer reader's EOF completion, the rig's
// PeerReader::on_end. That completion runs on the run thread; it records NextNumIn, which reads
// 1 only once the reset unit has run, then holds the run thread, spinning on an atomic without
// allocating, until the test thread has closed the window. So the window holds the frame's
// handling, the reset and the connection's close, and nothing after them.
//
// THE KNOWN POSITIVE. D1_TailPlant_OverLimitArm creates and destroys a coroutine frame larger
// than the recycler's limit from the EOF completion, after the reset and before the window
// closes, so the interceptor reports std::aligned_alloc at the window's tail.
//
// To read a window under the interceptor, from a Release build tree:
//   GTEST_FILTER='B107ReceiptWindows.<case>' python3 tools/check_alloc.py
//     --binary bin/test_107_receipt_windows --mallocnesia lib/libmallocnesia.so --max-allocs <N>
// (one command line)
// with N above the window's count, so the run continues and the interceptor prints every
// intercepted call.
//
// Every cell asserts after Rig::stop(): the session logged on and ended, fromAdmin for a Logout
// ran once, the store reads {1, 1}, the session is Disconnected, and the EOF completion ran once
// and read NextNumIn 1. A window that never reached the reset cannot pass.

#include <gtest/gtest.h>

#include <asio/awaitable.hpp>
#include <asio/co_spawn.hpp>
#include <asio/detached.hpp>
#include <asio/post.hpp>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <fixpp/session/memory_store_factory.hpp>
#include <fixpp/session/message_store.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "support/alloc_guard_markers.hpp"
#include "support/recycler_driver.hpp"
#include "support/run_thread_engine_rig.hpp"
#include "support/session_test_access.hpp"

namespace {

namespace rt = fixpp::test_support::run_thread_rig;
namespace rc = fixpp::test_support::recycler;
using fixpp::session::fsm_state;
using fixpp::session::seqnum_t;

void open_window() {
    if (alloc_guard_start) alloc_guard_start();
}
void close_window() {
    if (alloc_guard_end) alloc_guard_end();
}

// The rig's Application, wrapped: it counts the Logouts fromAdmin sees, and forwards onLogon,
// which the rig waits on, and fromAdmin.
class App107 final : public fixpp::session::Application {
public:
    explicit App107(std::shared_ptr<rt::App> inner) : inner_{std::move(inner)} {}

    std::atomic<std::uint64_t> logout_from_admin{0};

    void onLogon(fixpp::session::SessionId const& id) override { inner_->onLogon(id); }

    fixpp::core::expected_t<void> fromAdmin(
        fixpp::wire::MessageView<fixpp::wire::access_mode::Index> const& msg,
        fixpp::session::SessionId const& id) override {
        if (msg.msg_type() == "5") logout_from_admin.fetch_add(1, std::memory_order_release);
        return inner_->fromAdmin(msg, id);
    }

private:
    std::shared_ptr<rt::App> inner_;
};

// The coroutine the known positive creates: a frame over the recycler's limit. Called through a
// pointer the compiler cannot see through, so the frame's allocation is not elided.
using plant_fn = asio::awaitable<void> (*)(asio::any_io_executor);
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): the opaque pointer
plant_fn volatile g_plant = &rc::hold_across_post<rc::kOverLimitPlantBytes>::run;

// The window's closing callback's state. Every field the run thread reads is set before the
// stimulus is written.
struct closing_state {
    std::atomic<std::uint64_t> closings{0};
    std::atomic<bool> held{false};
    std::atomic<bool> release{false};
    std::atomic<seqnum_t> inbound_at_eof{0};
    std::atomic<fixpp::session::Session*> session{nullptr};
    bool plant = false;
    asio::any_io_executor plant_ex;

    // Runs on the run thread, which is the only thread driving the io_context, so the session's
    // strand is not running beside it.
    void on_end() {
        closings.fetch_add(1, std::memory_order_release);
        if (auto* s = session.load(std::memory_order_acquire)) {
            inbound_at_eof.store(
                fixpp::session::session_test_access::seqnum_mgr(*s).next_inbound_unsafe(),
                std::memory_order_release);
        }
        if (plant) {
            auto frame = g_plant(plant_ex);
            (void)frame;
        }
        held.store(true, std::memory_order_release);
        while (!release.load(std::memory_order_acquire)) std::this_thread::yield();
    }
};

enum class route : std::uint8_t { d1, d5, d11a };

// The frames before the window, and the window's stimulus. Seq 1 is the Logon.
struct route_frames {
    std::vector<std::string> before;
    std::string stimulus;
};

route_frames frames_of(rt::Rig const& rig, route r) {
    route_frames f;
    f.before.push_back(rig.heartbeat(2));
    switch (r) {
        case route::d1:
            f.stimulus = rig.msg("5", 3);
            break;
        case route::d5:
            f.stimulus = rig.msg("5", 2);
            break;
        case route::d11a:
            // A too-high Logout sets the 103 mark (fromAdmin at its receipt, fixpp's
            // ResendRequest); the too-low Heartbeat's ending claims it.
            f.before.push_back(rig.msg("5", 5));
            f.stimulus = rig.heartbeat(2);
            break;
    }
    return f;
}

struct cell_result {
    bool up = false;
    bool staged = false;
    bool window_closed = false;
    bool stopped = false;
    std::uint64_t logout_from_admin = 0;
    std::uint64_t closings = 0;
    seqnum_t inbound_at_eof = 0;
    std::optional<std::pair<seqnum_t, seqnum_t>> store;  // {NextNumOut, NextNumIn}
    rt::session_snapshot snap;
};

// The store's numbers, read by a coroutine on the session strand, outside every window.
std::optional<std::pair<seqnum_t, seqnum_t>> read_store(rt::Rig& rig) {
    auto const s = rig.session();
    if (!s) return std::nullopt;
    struct box {
        std::atomic<bool> done{false};
        bool ok = false;
        seqnum_t out = 0;
        seqnum_t in = 0;
    };
    auto b = std::make_shared<box>();
    asio::co_spawn(
        s->executor().underlying(),
        [s, b]() -> asio::awaitable<void> {
            auto* st = fixpp::session::session_test_access::store(*s);
            if (st != nullptr) {
                auto const o =
                    co_await st->next_seqnum(fixpp::session::direction_t::outbound, false);
                auto const i =
                    co_await st->next_seqnum(fixpp::session::direction_t::inbound, false);
                if (o && i) {
                    b->out = *o;
                    b->in = *i;
                    b->ok = true;
                }
            }
            b->done.store(true, std::memory_order_release);
        },
        asio::detached);
    if (!rig.wait_until([&] { return b->done.load(std::memory_order_acquire); }) || !b->ok) {
        return std::nullopt;
    }
    return std::pair{b->out, b->in};
}

cell_result run_cell(route r, bool plant) {
    cell_result out;
    rt::options opt{.mode = rt::hook::signal_from_admin};
    opt.shape_session = [](fixpp::session::SessionConfig& c) {
        c.reset_on_logout = true;
        // A MemoryStore, so R is read from a store; bounded, so its slab is allocated once, at
        // open, before every window (B35RunThreadWindows.WE103_MemoryStoreTwin_*'s settings).
        fixpp::session::MemoryStore::Config sc;
        sc.inbound_capacity = 256;
        sc.outbound_capacity = 256;
        sc.max_frame_bytes = 4096;
        c.store_factory = std::make_shared<fixpp::session::MemoryStoreFactory>(sc);
    };
    rt::Rig rig{opt};
    auto const app = std::make_shared<App107>(rig.app);
    rig.opt.shape_engine = [app](fixpp::core::EngineConfig& ec) { ec.application = app; };

    closing_state closing;
    closing.plant = plant;
    closing.plant_ex = asio::any_io_executor{rig.ioc.get_executor()};
    rig.reader.on_end = [&closing] { closing.on_end(); };

    // Every frame is built before the run thread starts.
    route_frames const frames = frames_of(rig, r);

    out.up = rig.start_and_logon();
    auto const sess = rig.session();
    if (out.up && sess) {
        closing.session.store(sess.get(), std::memory_order_release);
        bool ok = true;
        for (auto const& f : frames.before) {
            auto const fa = app->logout_from_admin.load();
            auto const hb = rig.app->heartbeats.load();
            ok = ok && rt::raw_send_all(rig.peer_handle, f) && rig.wait_until([&] {
                return app->logout_from_admin.load() != fa || rig.app->heartbeats.load() != hb;
            });
        }
        out.staged = ok;
    }
    if (out.staged) {
        open_window();
        bool const sent = rt::raw_send_all(rig.peer_handle, frames.stimulus);
        out.window_closed =
            sent && rig.wait_until([&] { return closing.held.load(std::memory_order_acquire); });
        close_window();
    }
    closing.release.store(true, std::memory_order_release);
    out.logout_from_admin = app->logout_from_admin.load();
    out.store = read_store(rig);
    out.snap = rig.observe();
    out.stopped = rig.stop();
    out.closings = closing.closings.load();
    out.inbound_at_eof = closing.inbound_at_eof.load();
    return out;
}

void expect_window_reached_the_reset(cell_result const& r) {
    ASSERT_TRUE(r.up) << "the session did not log on";
    ASSERT_TRUE(r.staged) << "a frame before the window was not processed";
    EXPECT_TRUE(r.window_closed) << "the EOF completion did not run";
    EXPECT_TRUE(r.stopped) << "Engine::stop() did not complete";
    EXPECT_EQ(r.logout_from_admin, 1U) << "fromAdmin for a Logout";
    std::optional<std::pair<seqnum_t, seqnum_t>> const reset_store{std::pair{1U, 1U}};
    EXPECT_EQ(r.store, reset_store) << "the store's {NextNumOut, NextNumIn}";
    ASSERT_TRUE(r.snap.read) << "the strand-side state read did not run";
    EXPECT_EQ(r.snap.state, fsm_state::Disconnected);
    EXPECT_EQ(r.closings, 1U) << "the EOF completion's count";
    EXPECT_EQ(r.inbound_at_eof, 1U) << "NextNumIn at the EOF completion: the reset had not run";
}

TEST(B107ReceiptWindows, D1_InSequenceLogout) {
    expect_window_reached_the_reset(run_cell(route::d1, false));
}

TEST(B107ReceiptWindows, D1_TailPlant_OverLimitArm) {
    expect_window_reached_the_reset(run_cell(route::d1, true));
}

TEST(B107ReceiptWindows, D5_TooLowLogout) {
    expect_window_reached_the_reset(run_cell(route::d5, false));
}

TEST(B107ReceiptWindows, D11a_PendingMarkClaimedByTooLowHeartbeat) {
    expect_window_reached_the_reset(run_cell(route::d11a, false));
}

}  // namespace
