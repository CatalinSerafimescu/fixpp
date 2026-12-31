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
#include <fixpp/core/error.hpp>
#include <fixpp/session/direction.hpp>
#include <fixpp/session/seqnum.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <fixpp/wire/tag_scan.hpp>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "session/resend_gap_scene.hpp"
#include "session/scan_frame_header.hpp"
#include "session/test_105_support.hpp"
#include "support/session_executor_of.hpp"
#include "support/session_test_access.hpp"

namespace {

namespace rg = fixpp::test_support::resend_gap;
namespace t105 = fixpp::test_support::t105;
using fixpp::session::fsm_state;
using fixpp::session::seqnum_t;
using fixpp::session::session_test_access;
using fixpp::session::detail::FrameHeader;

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
// [control] A TestRequest; the silence that draws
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

// ── The presence bit and the class of a 34 (data-model E-2) ────────────────────────────────────
//
// These cells name symbols 109 adds, so the base cannot be read: there the bit reads as nullopt and
// the class as kNoClass, and the cells fail.

namespace {

// `text` with every '|' as SOH, bar's reverse.
std::string soh(std::string_view text) {
    std::string out{text};
    std::ranges::replace(out, '|', '\x01');
    return out;
}

template <class H>
std::optional<bool> presence_bit(H const& h) {
    if constexpr (requires { h.msg_seq_num_present; }) {
        return h.msg_seq_num_present;
    } else {
        return std::nullopt;
    }
}

// A 34's text whose type argument puts classify_unusable_seqnum's namespace in reach of
// argument-dependent lookup.
template <class H>
struct raw_34 {
    std::string_view text;
    // NOLINTNEXTLINE(google-explicit-constructor)
    operator std::string_view() const noexcept { return text; }
};

constexpr std::string_view kNoClass = "no classify_unusable_seqnum";

template <class Raw>
std::string_view class_name(Raw raw) {
    if constexpr (requires { classify_unusable_seqnum(raw); }) {
        using C = decltype(classify_unusable_seqnum(raw));
        switch (classify_unusable_seqnum(raw)) {
            case C::unreadable_empty:
                return "unreadable_empty";
            case C::unreadable_format:
                return "unreadable_format";
            case C::zero:
                return "zero";
            case C::overflow:
                return "overflow";
        }
        return "?";
    } else {
        return kNoClass;
    }
}

}  // namespace

// The bit is set exactly when the scan has read a 34, whatever its value, before any fault; that is
// when fault_ref_seq_num, the first 34, has been written.
TEST(SeqNumClass109, PresenceBit_SetWhenA34WasRead) {
    using fixpp::wire::field_fault;
    struct Row {
        std::string_view name;
        std::string_view frame;
        bool present;
        std::string_view first;
        field_fault fault;
    };
    Row const rows[] = {
        {"absent", "8=FIX.4.2|9=0|35=0|49=TW|10=000|", false, "", field_fault::none},
        {"empty", "8=FIX.4.2|9=0|35=0|34=|49=TW|10=000|", true, "", field_fault::none},
        {"X", "8=FIX.4.2|9=0|35=0|34=X|49=TW|10=000|", true, "X", field_fault::none},
        {"7", "8=FIX.4.2|9=0|35=0|34=7|49=TW|10=000|", true, "7", field_fault::none},
        {"repeated, the first empty", "8=FIX.4.2|9=0|35=0|34=|34=7|10=000|", true, "",
         field_fault::none},
        {"repeated, the last empty", "8=FIX.4.2|9=0|35=0|34=7|34=|10=000|", true, "7",
         field_fault::none},
        {"empty, then a fault", "8=FIX.4.2|9=0|35=0|34=|4x=TW|10=000|", true, "",
         field_fault::malformed_tag},
        {"7, then a fault", "8=FIX.4.2|9=0|35=0|34=7|4x=TW|10=000|", true, "7",
         field_fault::malformed_tag},
        {"a fault, then 7", "8=FIX.4.2|9=0|35=0|4x=TW|34=7|10=000|", false, "",
         field_fault::malformed_tag},
    };
    for (Row const& r : rows) {
        SCOPED_TRACE(r.name);
        std::string const frame = soh(r.frame);
        FrameHeader const h = fixpp::session::detail::scan_frame_header(
            std::as_bytes(std::span{frame.data(), frame.size()}));
        EXPECT_EQ(presence_bit(h), std::optional<bool>{r.present});
        EXPECT_EQ(h.fault_ref_seq_num.data() != nullptr, r.present) << "fault_ref_seq_num";
        EXPECT_EQ(h.fault_ref_seq_num, r.first);
        EXPECT_EQ(h.fault, r.fault);
    }
}

TEST(SeqNumClass109, UnusableClass_ByText) {
    struct Row {
        std::string_view text;
        std::string_view want;
    };
    Row const rows[] = {
        {"", "unreadable_empty"},
        {"X", "unreadable_format"},
        {"-5", "unreadable_format"},
        {"+5", "unreadable_format"},
        {"1.0", "unreadable_format"},
        {"5X", "unreadable_format"},
        {"0X", "unreadable_format"},
        // Any non-digit byte, also after digits whose value is above the limit.
        {"4294967296X", "unreadable_format"},
        {"0", "zero"},
        {"00", "zero"},
        {"000000000000000000000000", "zero"},
        {"4294967296", "overflow"},
        {"4294967297", "overflow"},
        {"4294967300", "overflow"},
        {"5000000000", "overflow"},
        {"0004294967296", "overflow"},
        // Above 64 bits.
        {"99999999999999999999999999", "overflow"},
    };
    for (Row const& r : rows) {
        SCOPED_TRACE(r.text);
        EXPECT_EQ(class_name(raw_34<FrameHeader>{r.text}), r.want);
    }
}

// [control] The other side of the overflow boundary: 4294967295 is a number, so it has no class.
// The session reads it as above NextNumIn, stays Active and asks from NextNumIn.
TEST(SeqNumClass109, LargestNumber_IsUsable) {
    GateScene g;
    rg::Scene& s = *g.s;
    ASSERT_TRUE(s.open_to_active()) << "setup";
    auto const mark = s.sent.size();
    (void)s.feed(frame109(s, "0", "4294967295"));
    auto const requests = s.of_type("2", mark);
    ASSERT_EQ(requests.size(), 1U) << s.written(mark);
    EXPECT_EQ(rg::field(requests.front(), 7), "2");
    EXPECT_EQ(s.sent.size() - mark, 1U) << s.written(mark);
    EXPECT_EQ(s.next_in(), 2U);
    EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
}

// ── Contract C-7.1 and C-7.2: while close()'s Logout is on the wire (FR-013) ───────────────────
//
// close(graceful)'s phase-1 Logout is held in its store call, a frame that draws an ending is fed,
// and the call is released. The frame writes no Logout and ends nothing; close() writes its one
// Logout and returns at the peer's Logout, or at logout_disconnect_timeout_ms when none comes. A
// store call is held after the inner store has it, so that a Reject numbered after the Logout is
// stored too.

namespace {

// logout_disconnect_timeout_ms of these sessions, close()'s grace in real time. It outlasts every
// step of a cell that reads close()'s return on the peer's Logout.
constexpr std::chrono::milliseconds kCloseGrace{10'000};
// The same for the cell in which the grace is what ends close().
constexpr std::chrono::milliseconds kShortCloseGrace{2'000};

struct CloseFrame {
    std::string_view name;
    // Active at NextNumIn 2 with the frame's own precondition met; false after a failure.
    bool (*prepare)(rg::Scene& s);
    std::vector<std::byte> (*make)(rg::Scene const& s, seqnum_t next_in);
    bool consumed;             // the frame's number is consumed
    std::string_view rejects;  // the tag its Reject names, or empty: no Reject
};
void PrintTo(CloseFrame const& f, std::ostream* os) { *os << f.name; }

bool prepare_active(rg::Scene& s) { return s.open_to_active(); }
// A gap open and past its deadline. The TestRequest threshold of these sessions is above the
// deadline, so the liveness loop has nothing to give up on.
bool prepare_past_gap_deadline(rg::Scene& s) {
    if (rg::open_gap(s).n == 0U) return false;
    s.pass(rg::kGapBound);
    return s.state() == fsm_state::Active && s.resend_outstanding();
}

constexpr CloseFrame kTooLow{
    "TooLow", prepare_active,
    [](rg::Scene const& s, seqnum_t n) { return frame109(s, "0", std::to_string(n - 1)); }, false,
    ""};
constexpr CloseFrame kLateOrigSendingTime{
    "LateOrigSendingTime", prepare_active,
    [](rg::Scene const& s, seqnum_t n) {
        return frame109(s, "0", std::to_string(n),
                        "43=Y\x01"
                        "122=" +
                            s.sending_time(std::chrono::seconds{60}) + "\x01");
    },
    true, "122"};
constexpr CloseFrame kPastGapDeadline{"PastGapDeadline", prepare_past_gap_deadline,
                                      [](rg::Scene const& s, seqnum_t n) {
                                          return frame109(s, "0",
                                                          std::to_string(n + rg::kGapWidth + 1));
                                      },
                                      false, ""};

// A session whose close(graceful) has its Logout held in the store call.
struct CloseHeld {
    GateScene g;
    std::future<fixpp::core::expected_t<void>> close_fut;
    std::chrono::steady_clock::time_point began;  // no later than close()'s grace was armed

    explicit CloseHeld(std::chrono::milliseconds grace)
        : g{rg::Options{.logout_timeout_ms = static_cast<std::uint32_t>(grace.count()),
                        .test_request_threshold = 4 * std::chrono::milliseconds{rg::kGapBound}}} {}

    [[nodiscard]] bool close_ready() const { return rg::Scene::ready(close_fut); }
    [[nodiscard]] bool hold() {
        rg::Scene& s = *g.s;
        g.st->hold_after_inner = true;
        g.st->hold_when = [&s](t105::store_call k, seqnum_t) {
            return k == t105::store_call::store_outbound &&
                   session_test_access::logout_in_flight(*s.session);
        };
        began = std::chrono::steady_clock::now();
        close_fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                   s.session->close(fixpp::session::close_mode::graceful),
                                   asio::use_future);
        (void)s.pump_until([this] { return g.st->parked == 1U; }, kShortCloseGrace / 4);
        g.st->hold_when = nullptr;
        return g.st->parked == 1U && s.state() == fsm_state::Active;
    }
};

class Refusal109CloseLogoutInFlight : public ::testing::TestWithParam<CloseFrame> {};

// Feeds the frame while close()'s Logout is held, reads that it ended nothing, releases the hold
// and reads that close() has written its one Logout and waits for the peer's.
void feed_then_release(CloseHeld& c, CloseFrame const& f) {
    rg::Scene& s = *c.g.s;
    seqnum_t const n = s.next_in();
    ASSERT_EQ(c.g.store_in(), n) << "setup: the store's NextNumIn";
    auto const mark = s.sent.size();
    ASSERT_TRUE(c.hold()) << "setup: close()'s Logout was not held: " << s.written(mark);
    ASSERT_EQ(s.sent.size(), mark) << "setup: " << s.written(mark);

    EXPECT_TRUE(s.feed(f.make(s, n)).has_value());
    EXPECT_EQ(s.state(), fsm_state::Active)
        << "at the frame the session is " << rg::state_name(s.state());
    EXPECT_FALSE(c.close_ready()) << "close() returned at the frame";
    EXPECT_EQ(s.count("5", mark), 0U) << "a Logout at the frame: " << s.written(mark);
    auto const rejects = s.of_type("3", mark);
    EXPECT_EQ(rejects.size(), f.rejects.empty() ? 0U : 1U) << s.written(mark);
    if (!f.rejects.empty() && !rejects.empty()) {
        EXPECT_EQ(rg::field(rejects.front(), 371), f.rejects);
    }
    EXPECT_EQ(s.next_in(), f.consumed ? n + 1 : n) << "NextNumIn";
    EXPECT_EQ(c.g.store_in(), s.next_in()) << "the store's NextNumIn";

    c.g.st->release_all();
    (void)s.pump_until([&] { return s.state() != fsm_state::Active; }, kShortCloseGrace / 4);
    EXPECT_EQ(s.state(), fsm_state::LogoutSent)
        << "after the release the session is " << rg::state_name(s.state());
    s.drain();
    EXPECT_FALSE(c.close_ready()) << "close() returned without the peer's Logout";
    EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
}

constexpr CloseFrame kCloseFrames[] = {kTooLow, kLateOrigSendingTime, kPastGapDeadline};

}  // namespace

// [RED-first] C-7.1. On the base the frame records Disconnected and close() returns with no wait.
TEST_P(Refusal109CloseLogoutInFlight, EndingFrame_Absorbed_PeerLogoutEndsClose) {
    CloseHeld c{kCloseGrace};
    rg::Scene& s = *c.g.s;
    ASSERT_TRUE(GetParam().prepare(s)) << "setup";
    auto const mark = s.sent.size();
    ASSERT_NO_FATAL_FAILURE(feed_then_release(c, GetParam()));
    if (s.state() == fsm_state::LogoutSent) {
        (void)s.feed(frame109(s, "5", std::to_string(s.next_in())));
    }
    // The grace is what else completes close(): the return is read well before it can expire.
    EXPECT_TRUE(s.pump_until([&] { return c.close_ready(); }, kCloseGrace / 4))
        << "close() did not return on the peer's Logout";
    EXPECT_LT(std::chrono::steady_clock::now() - c.began, kCloseGrace) << "the grace may have run";
    ASSERT_TRUE(c.close_ready());
    EXPECT_TRUE(c.close_fut.get().has_value());
    EXPECT_EQ(s.state(), fsm_state::Disconnected);
    EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
}

INSTANTIATE_TEST_SUITE_P(Frames, Refusal109CloseLogoutInFlight, ::testing::ValuesIn(kCloseFrames),
                         [](auto const& info) { return std::string{info.param.name}; });

// [RED-first] C-7.2. No Logout from the peer: close() returns the same code, at its grace and not
// before.
TEST(Refusal109CloseGrace, EndingFrame_Absorbed_GraceEndsClose) {
    CloseHeld c{kShortCloseGrace};
    rg::Scene& s = *c.g.s;
    ASSERT_TRUE(kTooLow.prepare(s)) << "setup";
    auto const mark = s.sent.size();
    ASSERT_NO_FATAL_FAILURE(feed_then_release(c, kTooLow));
    ASSERT_TRUE(s.pump_until([&] { return c.close_ready(); }, 2 * kShortCloseGrace))
        << "close() did not return";
    EXPECT_GE(std::chrono::steady_clock::now() - c.began, kShortCloseGrace)
        << "close() did not wait for its grace";
    EXPECT_TRUE(c.close_fut.get().has_value());
    EXPECT_EQ(s.state(), fsm_state::Disconnected);
    EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
}
