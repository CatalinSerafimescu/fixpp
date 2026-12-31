// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_109_active_refusal_endings.cpp — 109-active-refusal-endings' Session cells
// (ctest session_109_tests, labels session;109; suite prefixes Refusal109 and SeqNumClass109).
// Each cell task appends its cells here.
//
// CONDITION this file keeps, checked by reading: it compiles on the base, so that a cell can be
// read there. A cell that needs a symbol 109 adds names it in a dependent context, and fails where
// the symbol is missing.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <asio/co_spawn.hpp>
#include <asio/io_context.hpp>
#include <asio/use_future.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fixpp/session/direction.hpp>
#include <fixpp/session/seqnum.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "session/resend_gap_scene.hpp"
#include "session/test_105_support.hpp"

namespace {

namespace rg = fixpp::test_support::resend_gap;
namespace t105 = fixpp::test_support::t105;
using fixpp::session::fsm_state;
using fixpp::session::seqnum_t;

// ── The rig ───────────────────────────────────────────────────────────────────────────────────

// `frame` with every SOH as '|'. No value in this file holds a '|'.
std::string bar(std::string_view frame) {
    std::string out{frame};
    std::ranges::replace(out, '\x01', '|');
    return out;
}

std::vector<std::byte> bytes_of(std::string_view frame) {
    std::vector<std::byte> out(frame.size());
    std::memcpy(out.data(), frame.data(), frame.size());
    return out;
}

// A frame from the peer of `s`, stamped now: 35, 34, 49, 52, 56 in that order, then `extra`. 34 is
// the text given, which may be empty; nullopt leaves the field out.
std::vector<std::byte> frame109(rg::Scene const& s, std::string_view msg_type,
                                std::optional<std::string_view> seq, std::string_view extra = {}) {
    std::string body = "35=" + std::string{msg_type} + "\x01";
    if (seq) body += "34=" + std::string{*seq} + "\x01";
    body += "49=" + s.cfg.target_comp_id + "\x01";
    body += "52=" + s.sending_time() + "\x01";
    body += "56=" + s.cfg.sender_comp_id + "\x01";
    body += std::string{extra};
    std::string full =
        "8=" + s.cfg.begin_string + "\x01" + "9=" + std::to_string(body.size()) + "\x01" + body;
    unsigned int cs = 0;
    for (unsigned char const c : full) cs += c;
    std::array<char, 8> csbuf{};
    std::snprintf(csbuf.data(), csbuf.size(), "%03u", cs & 0xFFU);
    return bytes_of(full + "10=" + csbuf.data() + "\x01");
}

// An rg::Scene whose store is a GateStore, which reports itself persistent: a cell can hold or fail
// a store call and read the store's numbers. The holds are released before the Scene's teardown.
struct GateScene {
    std::shared_ptr<t105::gate_store_state> st = std::make_shared<t105::gate_store_state>();
    std::unique_ptr<rg::Scene> s;

    explicit GateScene(rg::Options const& o = {},
                       std::function<void(fixpp::session::SessionConfig&)> const& tweak = {}) {
        s = std::make_unique<rg::Scene>(o);
        s->cfg.store_factory = std::make_shared<t105::GateStoreFactory>(st);
        if (tweak) tweak(s->cfg);
        s->session = std::make_unique<fixpp::session::Session>(s->engine, s->cfg);
    }
    GateScene(GateScene const&) = delete;
    GateScene& operator=(GateScene const&) = delete;
    ~GateScene() {
        st->hold_when = nullptr;
        st->release_all();
    }

    // The store's next inbound number, read from its inner MemoryStore on an io_context of its own.
    [[nodiscard]] seqnum_t store_in() const {
        asio::io_context tmp;
        auto in =
            asio::co_spawn(tmp, st->inner->next_seqnum(fixpp::session::direction_t::inbound, false),
                           asio::use_future);
        tmp.run();
        auto const r = in.get();
        return r ? *r : 0U;
    }
};

}  // namespace

// [self-check of the rig; contract C-3's precondition] A valid frame is processed and stored: the
// live and the stored NextNumIn are equal before it and one higher after it, and fromApp has it.
// The builder writes 34 as the text given and leaves it out when there is none.
TEST(Refusal109Rig, ValidFrame_ProcessedAndStored) {
    GateScene g;
    rg::Scene& s = *g.s;
    ASSERT_TRUE(s.open_to_active()) << "setup";
    ASSERT_EQ(s.next_in(), 2U) << "setup";
    ASSERT_EQ(g.store_in(), 2U) << "setup: the store's NextNumIn";
    auto const mark = s.sent.size();
    EXPECT_TRUE(s.feed(frame109(s, "D", "2", rg::Scene::order_fields(2))).has_value());
    EXPECT_EQ(s.app->delivered, std::vector<std::string>{"ORD2"});
    EXPECT_EQ(s.next_in(), 3U);
    EXPECT_EQ(g.store_in(), 3U) << "the store's NextNumIn";
    EXPECT_EQ(s.sent.size(), mark) << s.written(mark);
    EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());

    auto const text = [](std::vector<std::byte> const& f) {
        return bar({reinterpret_cast<char const*>(f.data()), f.size()});
    };
    EXPECT_NE(text(frame109(s, "0", "")).find("|35=0|34=|49=TW|"), std::string::npos);
    EXPECT_NE(text(frame109(s, "0", "X")).find("|35=0|34=X|49=TW|"), std::string::npos);
    EXPECT_NE(text(frame109(s, "0", std::nullopt)).find("|35=0|49=TW|"), std::string::npos);
}

// ── Contract C-11: only valid frames ──────────────────────────────────────────────────────────
//
// [control: green on the base and at every exit check] A TestRequest; the silence that draws
// fixpp's Heartbeat and its TestRequest, answered; a message that opens a gap, then the resent
// ones; a Logout at NextNumIn. Every frame fixpp writes after its Logon equals its literal, whole:
// the literals are FIX.4.2 text with '|' for SOH, not read from the session.
TEST(Refusal109, ValidFrames_SameBytes) {
    GateScene g;
    rg::Scene& s = *g.s;
    ASSERT_TRUE(s.open_to_active()) << "setup";
    ASSERT_EQ(s.next_in(), 2U) << "setup";
    auto const mark = s.sent.size();
    (void)s.feed(s.test_request(2));
    // Two moves of the clock, one to each deadline of the liveness loop: HeartBtInt after the last
    // frame written, then the TestRequest's threshold after the last frame received.
    s.pass(rg::kHeartBtInt);
    s.pass(rg::kHeartBtInt / 5);
    (void)s.feed(s.heartbeat(3, "TR1"));
    EXPECT_FALSE(s.test_request_pending());
    (void)s.feed(s.order(6));
    for (std::uint32_t const seq : {4U, 5U, 6U}) (void)s.feed(s.poss_dup_order(seq));
    EXPECT_EQ(s.app->delivered, (std::vector<std::string>{"ORD4", "ORD5", "ORD6"}));
    EXPECT_EQ(s.next_in(), 7U);
    (void)s.feed(s.logout(7));
    EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());

    std::vector<std::string> const want{
        "8=FIX.4.2|9=61|35=0|34=2|49=ISLD|52=20240101-00:00:00.000|56=TW|112=PEER-TR|10=084|",
        "8=FIX.4.2|9=49|35=0|34=3|49=ISLD|52=20240101-00:00:30.000|56=TW|10=141|",
        "8=FIX.4.2|9=57|35=1|34=4|49=ISLD|52=20240101-00:00:36.000|56=TW|112=TR1|10=061|",
        "8=FIX.4.2|9=58|35=2|34=5|49=ISLD|52=20240101-00:00:36.000|56=TW|7=4|16=0|10=021|",
        "8=FIX.4.2|9=49|35=5|34=6|49=ISLD|52=20240101-00:00:36.000|56=TW|10=155|",
    };
    std::vector<std::string> got;
    for (std::size_t i = mark; i < s.sent.size(); ++i) got.push_back(bar(s.sent[i]));
    EXPECT_EQ(got, want);
}
