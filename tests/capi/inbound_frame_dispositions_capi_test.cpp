// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/capi/inbound_frame_dispositions_capi_test.cpp — 093-inbound-frame-dispositions,
// the C-ABI surface (contract C-7 rows 7 and 8; data-model E-7, E-8; quickstart Q-1's
// C arm, Q-16's C arm, Q-30 and Q-33's C arms; tasks.md T090, T091).
//
// A C-ABI initiator engine faces a raw TCP acceptor peer
// (inbound_frame_dispositions_capi_support.hpp). The cells:
//   - Q-30: fixpp_session_config_set_logon_timeout_ms refuses a null handle and zero;
//     fixpp_session_garbled_frame_count refuses a null handle and a null `out`, writes
//     0 before the session exists, and reads the count after a garble (Q-1's C arm)
//     and after a frame whose third field is not MsgType(35);
//   - the getter's "thread-safe" token: another thread reads the count while the
//     session counts garbles on its strand. TSan is what fails it on a race, so it
//     carries weight on linux-clang-tsan;
//   - Q-16's C arm: a timeout set through the setter is honoured at T, on wall time;
//   - Q-33's C arms: the C group getters inside a C callback at headroom exhaustion.
//
// Q-16's band. The C ABI has only a real-time clock, so the close is timed on wall
// time from a stamp taken before fixpp_engine_start, which precedes the deadline's
// start. The lower bound is T. The upper bound is half the default timeout, derived
// from the competing timeout rather than from expected latency: a setter that is
// ignored closes at the default, outside the band. To check the band against other
// close sources on a pre-Active initiator, make the setter store nothing and run the
// cell: it must fail the upper bound (tasks.md T090).
//
// Q-33's C arms. The frames are FIX 4.4 NewOrderSingles of exactly L = 65536 bytes:
// a NoPartyIDs(453) group, then "2=x<SOH>" fields (tag 2 is not a NewOrderSingle field,
// so each is an unknown field) to fill the frame, so the parse leaves only the
// callback headroom. The filler is not empty: 108 (B106) FR-004 supersedes 093's empty filler here:
// in Active a session without a validator answers a frame's first empty value with Reject 4 before
// any parse. The assertions branch at runtime on the library's own condition, the parse arena's
// upstream (fixpp::detail::arena_upstream()), and no arm is skipped:
//   - null upstream: each getter's exhaustion arm;
//   - forwarding upstream (MSVC debug): each read succeeds and the spill witness
//     records the spill.
// Each arm has a control: the same group without the padding, which leaves the
// headroom intact, so the getter returns OK with the group's count. The parent group
// handle is taken while the headroom is intact.

#include <gtest/gtest.h>

#include <asio/co_spawn.hpp>
#include <asio/use_future.hpp>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <memory_resource>
#include <string>
#include <string_view>
#include <thread>

#include "capi_internal.hpp"
#include "fix/c_api/message.h"
#include "fix/c_api/session.h"
#include "fixpp/core/pmr_arena_upstream.hpp"
#include "fixpp/session/session.hpp"
#include "inbound_frame_dispositions_capi_support.hpp"
#include "support/session_test_access.hpp"

using namespace std::chrono_literals;
using namespace fixpp::capi_test::ifd;

namespace {

std::shared_ptr<fixpp::session::Session> lookup(CInitiator& c) {
    auto* e = reinterpret_cast<fixpp_engine*>(c.engine);
    if (e->state_ == nullptr || !e->state_->engine_.has_value()) return nullptr;
    return e->state_->engine_->lookup(c.id);
}

// ── Q-30: the setter ────────────────────────────────────────────────────────

TEST(CapiInboundFrameDispositionsQ30, SetLogonTimeoutRefusesANullHandleAndZero) {
    EXPECT_EQ(fixpp_session_config_set_logon_timeout_ms(nullptr, 500), FIXPP_ERR_NULL_HANDLE);

    fixpp_session_config_t* sc = nullptr;
    ASSERT_EQ(fixpp_session_config_create(&sc), FIXPP_ERR_OK);
    auto const stored = [sc] {
        return reinterpret_cast<fixpp_session_config*>(sc)->cfg.logon_timeout_ms;
    };
    EXPECT_EQ(fixpp_session_config_set_logon_timeout_ms(sc, 700), FIXPP_ERR_OK);
    EXPECT_EQ(stored(), 700U) << "the setter stores its value";
    EXPECT_EQ(fixpp_session_config_set_logon_timeout_ms(sc, 0), FIXPP_ERR_CAPI_CONFIG_INVALID);
    EXPECT_EQ(stored(), 700U) << "a refused zero leaves the stored value as it was";
    EXPECT_EQ(fixpp_session_config_set_logon_timeout_ms(sc, UINT32_MAX), FIXPP_ERR_OK);
    EXPECT_EQ(stored(), UINT32_MAX);
    fixpp_session_config_destroy(sc);
}

// ── Q-30: the getter's refusals and its value before the session exists ─────

TEST(CapiInboundFrameDispositionsQ30, GarbledFrameCountRefusals) {
    std::uint64_t out = 77;
    EXPECT_EQ(fixpp_session_garbled_frame_count(nullptr, nullptr), FIXPP_ERR_NULL_HANDLE);
    EXPECT_EQ(fixpp_session_garbled_frame_count(nullptr, &out), FIXPP_ERR_NULL_HANDLE);
    EXPECT_EQ(out, 0U) << "*out is written 0 before the handle is checked";

    RawAcceptor peer;
    CInitiator c{peer.port(), 30};
    ASSERT_TRUE(c.opened);
    EXPECT_EQ(fixpp_session_garbled_frame_count(c.session, nullptr), FIXPP_ERR_NULL_HANDLE);

    // Opened, engine not started: the session does not exist yet.
    out = 77;
    EXPECT_EQ(fixpp_session_garbled_frame_count(c.session, &out), FIXPP_ERR_OK);
    EXPECT_EQ(out, 0U) << "0 before the session exists";

    // A closed handle is invalidated.
    EXPECT_EQ(fixpp_session_close(c.session), FIXPP_ERR_THREAD_SESSION_LIFECYCLE);
    out = 77;
    EXPECT_EQ(fixpp_session_garbled_frame_count(c.session, &out), FIXPP_ERR_INVALID_HANDLE);
    EXPECT_EQ(out, 0U) << "*out is written 0 before the handle is checked";
}

// After fixpp_engine_start, until the engine builds the session for a connection: an
// acceptor with no peer has started and bound, and no session exists yet.
TEST(CapiInboundFrameDispositionsQ30, GarbledFrameCountIsZeroAfterStartUntilTheSessionIsBuilt) {
    CInitiator a{0, 30, {}, record_receive, nullptr, FIXPP_ROLE_ACCEPTOR};
    ASSERT_TRUE(a.start()) << "setup";
    ASSERT_NE(a.bound_port(), 0U) << "setup";
    EXPECT_EQ(lookup(a), nullptr) << "precondition: no session is built before a connection";
    std::uint64_t out = 77;
    EXPECT_EQ(fixpp_session_garbled_frame_count(a.session, &out), FIXPP_ERR_OK);
    EXPECT_EQ(out, 0U) << "0 after start, before the session exists";
}

// ── Q-1's C arm: the count after a garble, through C and C++ ────────────────

TEST(CapiInboundFrameDispositionsQ1, TheCountReadsOneAfterAGarble) {
    RawAcceptor peer;
    CInitiator c{peer.port(), 30};
    ASSERT_TRUE(establish(c, peer, 30)) << "setup";

    std::uint64_t before = 77;
    EXPECT_EQ(fixpp_session_garbled_frame_count(c.session, &before), FIXPP_ERR_OK);
    EXPECT_EQ(before, 0U);

    // Junk before a frame start is one garbled region (TC 2d).
    ASSERT_TRUE(peer.write("GARBLE" + heartbeat(2)));
    ASSERT_TRUE(peer.fence(3, "Q1")) << "the session answers the TestRequest after the junk";

    std::uint64_t after = 0;
    EXPECT_EQ(fixpp_session_garbled_frame_count(c.session, &after), FIXPP_ERR_OK);
    EXPECT_EQ(after, 1U) << "through C";
    auto const s = lookup(c);
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->garbled_frame_count(), 1U) << "through C++";
    EXPECT_TRUE(c.established()) << "the session carried on";
}

// After a Heartbeat whose third field is not MsgType(35), in Active. The disregarded frame
// takes no MsgSeqNum, so the fence carries the number it carried.
TEST(CapiInboundFrameDispositionsQ1, TheCountReadsOneAfterA35NotThirdFrameInActive) {
    RawAcceptor peer;
    CInitiator c{peer.port(), 30};
    ASSERT_TRUE(establish(c, peer, 30)) << "setup";

    std::string const not_third =
        frame44(fix_fields({{34, "2"}, {35, "0"}}) +
                fix_fields({{49, kPeerCompId}, {52, utc_now_sending_time()}, {56, kEngineCompId}}));
    ASSERT_TRUE(peer.write(not_third));
    ASSERT_TRUE(peer.fence(2, "Q1N")) << "the session answers the TestRequest after the frame";

    std::uint64_t after = 0;
    EXPECT_EQ(fixpp_session_garbled_frame_count(c.session, &after), FIXPP_ERR_OK);
    EXPECT_EQ(after, 1U) << "through C";
    EXPECT_TRUE(c.established()) << "the session carried on";
}

// ── The getter's "thread-safe" token ────────────────────────────────────────
//
// A thread other than the engine's reads the count in a loop while the session counts
// garbles on its strand. The reads never decrease, and the last one, taken after the
// fence has shown every garble counted, equals the count. The reader starts only once
// the session is published, so it reads the live counter, and it is joined before the
// engine is destroyed (the engine asserts no lookup lease is outstanding). The cell
// writes the first half of the garbles, then waits, up to a budget under the session's
// HeartBtInt, for the reader to publish a non-final read strictly between 0 and the
// garble count, and only then writes the rest. On a miss it stops and joins the reader
// before it fails.
TEST(CapiInboundFrameDispositionsQ30, TheCountIsReadFromAnotherThreadWhileTheSessionCounts) {
    constexpr std::uint32_t kGarbles = 20;
    constexpr std::uint32_t kFirstHalf = kGarbles / 2;
    constexpr std::chrono::milliseconds kOverlapBudget{10000};
    RawAcceptor peer;
    CInitiator c{peer.port(), 30};
    ASSERT_TRUE(establish(c, peer, 30)) << "setup";

    std::atomic<bool> stop{false};
    std::atomic<bool> saw_intermediate{false};
    bool calls_ok = true;
    bool monotonic = true;
    std::uint64_t last = 0;
    std::uint64_t reads = 0;
    std::thread reader([&] {
        std::uint64_t prev = 0;
        for (;;) {
            bool const final_read = stop.load(std::memory_order_acquire);
            std::uint64_t v = 0;
            if (fixpp_session_garbled_frame_count(c.session, &v) != FIXPP_ERR_OK) calls_ok = false;
            if (v < prev) monotonic = false;
            prev = v;
            ++reads;
            if (final_read) {
                last = v;
                return;
            }
            if (v > 0U && v < kGarbles) saw_intermediate.store(true, std::memory_order_release);
        }
    });

    bool written = true;
    for (std::uint32_t i = 0; i < kFirstHalf; ++i) {
        written = written && peer.write("GARBLE" + heartbeat(2U + i));
    }
    auto const overlap_deadline = std::chrono::steady_clock::now() + kOverlapBudget;
    while (written && !saw_intermediate.load(std::memory_order_acquire) &&
           std::chrono::steady_clock::now() < overlap_deadline) {
        std::this_thread::sleep_for(1ms);
    }
    bool const overlapped = written && saw_intermediate.load(std::memory_order_acquire);
    if (!overlapped) {
        stop.store(true, std::memory_order_release);
        reader.join();
    }
    ASSERT_TRUE(overlapped) << "written=" << written << ": the reader published no count in (0, "
                            << kGarbles << ") within " << kOverlapBudget.count() << " ms";

    for (std::uint32_t i = kFirstHalf; i < kGarbles; ++i) {
        written = written && peer.write("GARBLE" + heartbeat(2U + i));
    }
    bool const fenced = written && peer.fence(2U + kGarbles, "TS");
    stop.store(true, std::memory_order_release);
    reader.join();

    EXPECT_TRUE(written && fenced) << "every garble was counted before the last read";
    EXPECT_TRUE(calls_ok);
    EXPECT_TRUE(monotonic) << "a read went below an earlier one";
    EXPECT_EQ(last, kGarbles);
    EXPECT_GT(reads, 1U);
}

// ── Q-16's C arm ────────────────────────────────────────────────────────────

TEST(CapiInboundFrameDispositionsQ16, ATimeoutSetThroughTheSetterIsHonouredAtT) {
    constexpr std::chrono::milliseconds kT{500};
    constexpr std::chrono::milliseconds kUpper = kDefaultLogonTimeout / 2;

    RawAcceptor peer;
    CInitiator c{peer.port(), 30, [&](fixpp_session_config_t* sc) {
                     EXPECT_EQ(fixpp_session_config_set_logon_timeout_ms(
                                   sc, static_cast<std::uint32_t>(kT.count())),
                               FIXPP_ERR_OK);
                 }};
    auto const t0 = std::chrono::steady_clock::now();
    bool const started = c.start();
    bool const accepted = started && peer.accept();
    bool const logon = accepted && peer.read_logon();
    // The peer never answers the Logon.
    bool const closed = logon && peer.wait_eof(t0 + kUpper);
    auto const elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0);
    bool const est = c.established();

    ASSERT_TRUE(started && accepted && logon) << "setup";
    EXPECT_TRUE(closed) << "no close within half the default timeout: elapsed " << elapsed.count()
                        << " ms";
    EXPECT_GE(elapsed, kT) << "closed before T";
    EXPECT_LT(elapsed, kUpper);
    EXPECT_FALSE(est);
}

// ── C-8 L-18: an open() allocation failure, seen through C ──────────────────
//
// Session::open() runs in the engine's role loop, which returns on its error, so an
// allocation failure there (plan OD-23: core::error::out_of_memory) reaches C only as a
// session that is never published: the initiator never connects, the getter reads 0,
// and fixpp_session_close takes its never-published branch,
// FIXPP_ERR_THREAD_SESSION_LIFECYCLE. The failure is forced by giving the carry block a
// null memory resource through the opaque config (the C ABI has no arena setter). The
// control is the same session without it, which connects.
// The bound on each wait: the control connects and publishes within it; the failing
// session, whose role loop has returned, does neither however long the wait.
constexpr std::chrono::milliseconds kL18Budget{2000};

bool connects_with_carry_arena(std::pmr::memory_resource* carry_arena, bool& published,
                               std::uint64_t& count, fixpp_error_t& close_rc) {
    RawAcceptor peer;
    CInitiator c{peer.port(), 30, [&](fixpp_session_config_t* sc) {
                     reinterpret_cast<fixpp_session_config*>(sc)->cfg.framer_carry_arena =
                         carry_arena;
                 }};
    bool const started = c.start();
    EXPECT_TRUE(started);
    bool const connected = started && peer.accept(kL18Budget);
    auto const until = std::chrono::steady_clock::now() + kL18Budget;
    published = false;
    while (!published && std::chrono::steady_clock::now() < until) {
        published = lookup(c) != nullptr;
        if (!published) std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
    count = 77;
    EXPECT_EQ(fixpp_session_garbled_frame_count(c.session, &count), FIXPP_ERR_OK);
    peer.disconnect();
    close_rc = connected ? c.drain_then_close() : fixpp_session_close(c.session);
    return connected;
}

TEST(CapiInboundFrameDispositionsL18, AnOpenAllocationFailureIsASessionNeverPublished) {
    bool published = true;
    std::uint64_t count = 77;
    fixpp_error_t close_rc = FIXPP_ERR_OK;
    bool const connected =
        connects_with_carry_arena(std::pmr::null_memory_resource(), published, count, close_rc);
    EXPECT_FALSE(connected) << "the initiator connected although its open() failed";
    EXPECT_FALSE(published) << "the engine published a session whose open() failed";
    EXPECT_EQ(count, 0U);
    EXPECT_EQ(close_rc, FIXPP_ERR_THREAD_SESSION_LIFECYCLE);
}

TEST(CapiInboundFrameDispositionsL18, ControlWithoutTheFailingArenaConnects) {
    bool published = false;
    std::uint64_t count = 77;
    fixpp_error_t close_rc = FIXPP_ERR_OK;
    bool const connected = connects_with_carry_arena(nullptr, published, count, close_rc);
    EXPECT_TRUE(connected);
    EXPECT_TRUE(published);
    EXPECT_EQ(count, 0U);
}

// ── Q-33's C arms ───────────────────────────────────────────────────────────

constexpr std::size_t kInstances = 2000;
constexpr std::size_t kL = kDefaultLimit;

std::string order_head(std::uint32_t seq, std::string_view cl_ord_id) {
    return "35=D\x01" + peer_header(seq) + order_fields(cl_ord_id);
}

// NoPartyIDs(453) with `parties` instances.
std::string flat_parties(std::size_t parties) {
    std::string g = "453=" + std::to_string(parties) + "\x01";
    for (std::size_t i = 0; i < parties; ++i) {
        g += "448=P\x01"
             "447=D\x01"
             "452=1\x01";
    }
    return g;
}

// NoPartyIDs(453) with one instance whose NoPartySubIDs(802) has `subs` instances.
std::string nested_parties(std::size_t subs) {
    std::string g =
        "453=1\x01"
        "448=P\x01"
        "447=D\x01"
        "452=1\x01"
        "802=" +
        std::to_string(subs) + "\x01";
    for (std::size_t i = 0; i < subs; ++i) {
        g += "523=S\x01"
             "803=1\x01";
    }
    return g;
}

enum class Read { flat, nested };

// What the receive callback read from the message whose ClOrdID is "Q33". Written on
// the engine's worker, read by the test after the fence.
struct GroupReads {
    Read read = Read::flat;
    Recorder rec;
    std::atomic<int> calls{0};
    std::atomic<int> group_rc{-1};
    std::atomic<std::size_t> group_count{0};
    std::atomic<int> nested_rc{-1};
    std::atomic<std::size_t> nested_count{0};
};

void read_groups(const fixpp_msg_t* inbound, void* ud) {
    auto* r = static_cast<GroupReads*>(ud);
    char const* value = nullptr;
    std::size_t len = 0;
    if (fixpp_msg_get_string(inbound, 11, &value, &len) == FIXPP_ERR_OK &&
        std::string_view{value, len} == "Q33") {
        r->calls.fetch_add(1);
        const fixpp_group_t* g = nullptr;
        std::size_t n = 0;
        fixpp_error_t const rc = fixpp_msg_get_group(inbound, 453, &g, &n);
        r->group_rc.store(rc);
        r->group_count.store(n);
        if (r->read == Read::nested && rc == FIXPP_ERR_OK && g != nullptr) {
            const fixpp_group_t* ng = nullptr;
            std::size_t nn = 0;
            r->nested_rc.store(fixpp_group_get_nested_group(g, 0, 802, &ng, &nn));
            r->nested_count.store(nn);
        }
    }
    record_receive(inbound, &r->rec);
}

bool null_upstream() { return fixpp::detail::arena_upstream() == std::pmr::null_memory_resource(); }

// The spill witness's count, read on the session's strand.
std::uint64_t parse_spills(CInitiator& c) {
    auto const s = lookup(c);
    if (!s) return 0;
    std::weak_ptr<fixpp::session::Session> const weak = s;
    auto fut = asio::co_spawn(
        s->executor().underlying(),
        [weak]() -> asio::awaitable<std::uint64_t> {
            if (auto p = weak.lock()) {
                co_return fixpp::session::session_test_access::parse_spills(*p);
            }
            co_return 0U;
        },
        asio::use_future);
    if (fut.wait_for(kStepBudget) != std::future_status::ready) return 0;
    return fut.get();
}

struct GroupRun {
    bool up = false;
    bool next = false;  // the session processed the next frame
    bool established = false;
    std::uint64_t spills = 0;
};

// Establishes a session whose receive callback reads groups per `reads`, delivers
// `frame` (ClOrdID "Q33", MsgSeqNum 2), then a NewOrderSingle "NEXT" and a fence.
GroupRun run_group_read(GroupReads& reads, std::string const& frame) {
    GroupRun r;
    RawAcceptor peer;
    CInitiator c{peer.port(), 30, {}, read_groups, &reads};
    r.up = !frame.empty() && establish(c, peer, 30) && peer.write(frame);
    r.next = r.up && peer.write(order(3, "NEXT")) && peer.fence(4, "Q33") &&
             reads.rec.received_id("NEXT");
    r.established = c.established();
    r.spills = parse_spills(c);
    return r;
}

// 100-wire-group-read-integrity (FR-005, FR-007) supersedes this cell's former null-upstream
// ending, FIXPP_ERR_TYPE_MISMATCH: a present, registered group whose read could not complete
// answers FIXPP_ERR_WIRE_LIMIT_EXCEEDED.
TEST(CapiInboundFrameDispositionsQ33, MsgGetGroupAtHeadroomExhaustion) {
    GroupReads reads;
    reads.read = Read::flat;
    auto const r =
        run_group_read(reads, frame44_of_size(order_head(2, "Q33") + flat_parties(kInstances), kL,
                                              "2", Pad::dense_nonempty));
    ASSERT_TRUE(r.up) << "setup";
    EXPECT_EQ(reads.calls.load(), 1) << "the frame reaches the receive callback";
    EXPECT_TRUE(r.next) << "the session processes the next frame";
    EXPECT_TRUE(r.established);
    if (null_upstream()) {
        EXPECT_EQ(reads.group_rc.load(), FIXPP_ERR_WIRE_LIMIT_EXCEEDED)
            << "FR-005: fixpp_msg_get_group reports exhaustion as FIXPP_ERR_WIRE_LIMIT_EXCEEDED; "
               "actual "
            << static_cast<int>(reads.group_rc.load());
    } else {
        EXPECT_EQ(reads.group_rc.load(), FIXPP_ERR_OK) << "the read succeeds from the heap";
        EXPECT_EQ(reads.group_count.load(), kInstances);
        EXPECT_GT(r.spills, 0U) << "and the spill witness records the spill";
    }
}

// The control: the same group without the padding leaves the headroom intact.
TEST(CapiInboundFrameDispositionsQ33, MsgGetGroupControlWithTheHeadroomIntact) {
    GroupReads reads;
    reads.read = Read::flat;
    auto const r = run_group_read(reads, frame44(order_head(2, "Q33") + flat_parties(kInstances)));
    ASSERT_TRUE(r.up) << "setup";
    EXPECT_EQ(reads.calls.load(), 1);
    EXPECT_TRUE(r.next);
    EXPECT_EQ(reads.group_rc.load(), FIXPP_ERR_OK);
    EXPECT_EQ(reads.group_count.load(), kInstances);
}

TEST(CapiInboundFrameDispositionsQ33, NestedGroupAtHeadroomExhaustion) {
    GroupReads reads;
    reads.read = Read::nested;
    auto const r =
        run_group_read(reads, frame44_of_size(order_head(2, "Q33") + nested_parties(kInstances), kL,
                                              "2", Pad::dense_nonempty));
    ASSERT_TRUE(r.up) << "setup";
    EXPECT_EQ(reads.calls.load(), 1) << "the frame reaches the receive callback";
    EXPECT_TRUE(r.next) << "the session processes the next frame";
    EXPECT_TRUE(r.established);
    EXPECT_EQ(reads.group_rc.load(), FIXPP_ERR_OK) << "the parent group, read with headroom left";
    EXPECT_EQ(reads.group_count.load(), 1U);
    if (null_upstream()) {
        EXPECT_EQ(reads.nested_rc.load(), FIXPP_ERR_WIRE_LIMIT_EXCEEDED)
            << "fixpp_group_get_nested_group reports exhaustion as "
               "FIXPP_ERR_WIRE_LIMIT_EXCEEDED";
    } else {
        EXPECT_EQ(reads.nested_rc.load(), FIXPP_ERR_OK) << "the read succeeds from the heap";
        EXPECT_EQ(reads.nested_count.load(), kInstances);
        EXPECT_GT(r.spills, 0U) << "and the spill witness records the spill";
    }
}

TEST(CapiInboundFrameDispositionsQ33, NestedGroupControlWithTheHeadroomIntact) {
    GroupReads reads;
    reads.read = Read::nested;
    auto const r =
        run_group_read(reads, frame44(order_head(2, "Q33") + nested_parties(kInstances)));
    ASSERT_TRUE(r.up) << "setup";
    EXPECT_EQ(reads.calls.load(), 1);
    EXPECT_TRUE(r.next);
    EXPECT_EQ(reads.group_rc.load(), FIXPP_ERR_OK);
    EXPECT_EQ(reads.group_count.load(), 1U);
    EXPECT_EQ(reads.nested_rc.load(), FIXPP_ERR_OK);
    EXPECT_EQ(reads.nested_count.load(), kInstances);
}

}  // namespace
