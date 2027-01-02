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
#include <asio/awaitable.hpp>
#include <asio/co_spawn.hpp>
#include <asio/detached.hpp>
#include <asio/io_context.hpp>
#include <asio/use_future.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fixpp/core/error.hpp>
#include <fixpp/log/logger.hpp>
#include <fixpp/session/application.hpp>
#include <fixpp/session/direction.hpp>
#include <fixpp/session/memory_store.hpp>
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
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "session/plain_engine_rig.hpp"
#include "session/resend_gap_scene.hpp"
#include "session/scan_frame_header.hpp"
#include "session/test_099_fixt_support.hpp"
#include "session/test_103_reconnect_rig.hpp"
#include "session/test_105_support.hpp"
#include "support/hooked_store.hpp"
#include "support/recording_store.hpp"
#include "support/seqnum_manager_test_access.hpp"
#include "support/session_executor_of.hpp"
#include "support/session_test_access.hpp"
#include "support/toml_106_bundle.hpp"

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

// `body` with 8 and 9 ahead of it and 10 after it.
std::vector<std::byte> framed(std::string_view begin_string, std::string_view body) {
    namespace pr = fixpp::test_support::plain_rig;
    return pr::to_bytes(pr::frame(begin_string, body));
}

// What a frame's header has beside its 35, 34 and 52: the peer's own CompIDs, stamped now.
struct Header {
    bool has_49 = true;
    bool has_56 = true;
    std::string_view sender = {};        // 49 in place of the peer's CompID
    std::string_view target = {};        // 56 in place of the session's CompID
    std::string_view begin_string = {};  // 8 in place of the session's BeginString
    std::chrono::seconds stamped = {};   // 52, as an offset from now
};

// A frame from the peer of `s`: 35, 34, 49, 52, 56 in that order, then `extra`. 34 is the text
// given, which may be empty; nullopt leaves the field out.
std::vector<std::byte> frame109(rg::Scene const& s, std::string_view msg_type,
                                std::optional<std::string_view> seq, std::string_view extra = {},
                                Header const& h = {}) {
    std::string body = "35=" + std::string{msg_type} + "\x01";
    if (seq) body += "34=" + std::string{*seq} + "\x01";
    std::string const sender = h.sender.empty() ? s.cfg.target_comp_id : std::string{h.sender};
    if (h.has_49) body += "49=" + sender + "\x01";
    body += "52=" + s.sending_time(h.stamped) + "\x01";
    std::string const target = h.target.empty() ? s.cfg.sender_comp_id : std::string{h.target};
    if (h.has_56) body += "56=" + target + "\x01";
    body += std::string{extra};
    return framed(h.begin_string.empty() ? s.cfg.begin_string : std::string{h.begin_string}, body);
}

// A MemoryStore's next number, read on an io_context of its own.
seqnum_t stored(fixpp::session::MemoryStore& inner, fixpp::session::direction_t dir) {
    asio::io_context tmp;
    auto next = asio::co_spawn(tmp, inner.next_seqnum(dir, false), asio::use_future);
    tmp.run();
    auto const r = next.get();
    return r ? *r : 0U;
}

constexpr int kMarkPending = 1;  // session_test_access::peer_logout_phase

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

    [[nodiscard]] seqnum_t store_in() const {
        return stored(*st->inner, fixpp::session::direction_t::inbound);
    }
    [[nodiscard]] seqnum_t store_out() const {
        return stored(*st->inner, fixpp::session::direction_t::outbound);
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
    seqnum_t applied_to = 0;   // NextNumIn after a SequenceReset that is applied; 0: none is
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

// A resend outstanding, before its deadline.
bool prepare_during_resend(rg::Scene& s) { return rg::open_gap(s).n != 0U; }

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

constexpr CloseFrame kSeqNumAbsent{
    "SeqNumAbsent", prepare_active,
    [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", std::nullopt); }, false, ""};
constexpr CloseFrame kSeqNumZero{"SeqNumZero", prepare_active,
                                 [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", "0"); },
                                 false, ""};
constexpr std::string_view kLogonFields =
    "98=0\x01"
    "108=30\x01";
constexpr CloseFrame kSecondLogon{"SecondLogon", prepare_active,
                                  [](rg::Scene const& s, seqnum_t n) {
                                      return frame109(s, "A", std::to_string(n), kLogonFields);
                                  },
                                  false, ""};
constexpr CloseFrame kFaultedLogon{
    "FaultedLogon", prepare_active,
    [](rg::Scene const& s, seqnum_t n) { return frame109(s, "A", std::to_string(n), "9x9=1\x01"); },
    false, ""};

// A session whose close(graceful) has its Logout held in the store call.
struct CloseHeld {
    GateScene g;
    std::future<fixpp::core::expected_t<void>> close_fut;
    std::chrono::steady_clock::time_point began;  // no later than close()'s grace was armed

    // With an app the session has reset_on_logout on.
    explicit CloseHeld(std::chrono::milliseconds grace, bool validate = false,
                       bool validate_seq = true, std::shared_ptr<rg::GapApp> const& app = nullptr)
        : g{rg::Options{.validate = validate,
                        .validate_sequence_numbers = validate_seq,
                        .app = app,
                        .logout_timeout_ms = static_cast<std::uint32_t>(grace.count()),
                        .test_request_threshold = 4 * std::chrono::milliseconds{rg::kGapBound}},
            [&app](fixpp::session::SessionConfig& cfg) { cfg.reset_on_logout = app != nullptr; }} {}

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
    bool const pending = s.test_request_pending();
    auto const delivered = s.app->delivered.size();
    std::size_t const written = f.rejects.empty() ? 0U : 1U;

    EXPECT_TRUE(s.feed(f.make(s, n)).has_value());
    EXPECT_EQ(s.state(), fsm_state::Active)
        << "at the frame the session is " << rg::state_name(s.state());
    EXPECT_FALSE(c.close_ready()) << "close() returned at the frame";
    EXPECT_EQ(s.count("5", mark), 0U) << "a Logout at the frame: " << s.written(mark);
    EXPECT_EQ(s.sent.size(), mark + written) << "at the frame: " << s.written(mark);
    EXPECT_EQ(s.app->delivered.size(), delivered) << "fromApp";
    EXPECT_EQ(s.test_request_pending(), pending) << "the pending TestRequest";
    auto const rejects = s.of_type("3", mark);
    EXPECT_EQ(rejects.size(), written) << s.written(mark);
    if (!f.rejects.empty() && !rejects.empty()) {
        EXPECT_EQ(rg::field(rejects.front(), 371), f.rejects);
    }
    if (f.applied_to != 0) {
        // The stored number is not read: it does not follow an absolute jump (L-029-1).
        EXPECT_EQ(s.next_in(), f.applied_to) << "NextNumIn";
    } else {
        EXPECT_EQ(s.next_in(), f.consumed ? n + 1 : n) << "NextNumIn";
        EXPECT_EQ(c.g.store_in(), s.next_in()) << "the store's NextNumIn";
    }

    c.g.st->release_all();
    (void)s.pump_until([&] { return s.state() != fsm_state::Active; }, kShortCloseGrace / 4);
    EXPECT_EQ(s.state(), fsm_state::LogoutSent)
        << "after the release the session is " << rg::state_name(s.state());
    s.drain();
    EXPECT_FALSE(c.close_ready()) << "close() returned without the peer's Logout";
    EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
    EXPECT_EQ(s.sent.size(), mark + written + 1) << s.written(mark);
}

constexpr CloseFrame kCloseFrames[] = {kTooLow,       kLateOrigSendingTime, kPastGapDeadline,
                                       kSeqNumAbsent, kSeqNumZero,          kSecondLogon,
                                       kFaultedLogon};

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

// ── Contract C-1: a missing or zero 34, and a Logout with an unusable one ──────────────────────
//
// Every cell of this section has reset_on_logout on and a persistent store, so that a reset on the
// refused frame's account would show in the numbers. The TestRequest threshold is above the resend
// gap deadline, so a cell can pass that deadline with a silent peer.

namespace {

constexpr std::string_view kAbsentText = "Received message without MsgSeqNum";
constexpr std::string_view kUnreadableText = "MsgSeqNum is empty or not a number";
constexpr std::string_view kSecondLogonText = "Logon received while logged on";
constexpr std::string_view kSecondLogonResetText =
    "Resetting sequence numbers while logged on is not supported";
std::string zero_text(seqnum_t next_in) {
    return "MsgSeqNum too low, expecting " + std::to_string(next_in) + " but received 0";
}

// Records the inbound administrative messages and the onLogout calls; rejects those of veto_type.
class App109 final : public rg::GapApp {
public:
    std::vector<std::string> from_admin_types;
    std::string veto_type;
    int logouts = 0;
    std::function<void()> on_logout;                         // called inside onLogout when set
    fixpp::session::Session* stop_on_logon_reply = nullptr;  // see logon_received()

    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        from_admin_types.emplace_back(msg.msg_type());
        if (!veto_type.empty() && msg.msg_type() == veto_type) {
            return std::unexpected(fixpp::core::error::app_do_not_send);
        }
        return {};
    }
    void onLogout(const fixpp::session::SessionId& /*id*/) override {
        ++logouts;
        if (on_logout) on_logout();
    }
    void toAdmin(const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
                 const fixpp::session::SessionId& id) override {
        GapApp::toAdmin(msg, id);
        if (stop_on_logon_reply != nullptr && msg.msg_type() == "A") {
            session_test_access::note_engine_stop(*stop_on_logon_reply);
        }
    }
};

// The readings right before a refused frame, and what one ending of contract C-1 leaves after it.
struct Ending {
    GateScene& g;
    App109& app;
    std::size_t mark;
    seqnum_t in;
    seqnum_t out;
    std::size_t events;
    int to_admin;
    std::size_t from_admin;
    std::size_t delivered;

    Ending(GateScene& scene, App109& a)
        : g{scene},
          app{a},
          mark{scene.s->sent.size()},
          in{scene.s->next_in()},
          out{scene.store_out()},
          events{scene.s->session->recent_events().size()},
          to_admin{a.to_admin_count("5")},
          from_admin{a.from_admin_types.size()},
          delivered{a.delivered.size()} {}

    // Written since the mark: exactly the Logout, numbered next, with that Text and no 1409;
    // NextNumIn kept, live and stored, or with advanced one higher; the frame in no callback;
    // toAdmin with the Logout once; no session event.
    void expect_one_logout(std::string_view text, bool advanced = false) const {
        rg::Scene& s = *g.s;
        ASSERT_EQ(s.written(mark), "35=5/34=" + std::to_string(out));
        EXPECT_EQ(rg::field(s.sent[mark], 58), text);
        EXPECT_EQ(rg::field(s.sent[mark], 1409), "");
        expect_numbers(advanced ? in + 1 : in, out + 1);
        EXPECT_EQ(app.to_admin_count("5") - to_admin, g.s->engine.application ? 1 : 0)
            << "toAdmin with a Logout";
    }
    void expect_kept(seqnum_t next_out) const { expect_numbers(in, next_out); }
    // The same with one added to NextNumIn, live and stored.
    void expect_advanced(seqnum_t next_out) const { expect_numbers(in + 1, next_out); }
    void expect_numbers(seqnum_t next_in, seqnum_t next_out) const {
        rg::Scene& s = *g.s;
        EXPECT_EQ(s.next_in(), next_in) << "NextNumIn";
        EXPECT_EQ(g.store_in(), next_in) << "the store's NextNumIn";
        EXPECT_EQ(g.store_out(), next_out) << "the store's NextNumOut";
        EXPECT_EQ(s.session->recent_events().size(), events) << "a session event";
        EXPECT_EQ(app.from_admin_types.size(), from_admin) << "fromAdmin";
        EXPECT_EQ(app.delivered.size(), delivered) << "fromApp";
    }
};

GateScene ending_scene(std::shared_ptr<App109> const& app, bool validate, bool validate_seq = true,
                       bool redeliver = false) {
    return GateScene{
        rg::Options{.validate = validate,
                    .redeliver_poss_dup = redeliver,
                    .validate_sequence_numbers = validate_seq,
                    .app = app,
                    .test_request_threshold = 4 * std::chrono::milliseconds{rg::kGapBound}},
        [](fixpp::session::SessionConfig& cfg) { cfg.reset_on_logout = true; }};
}

// Active, and the store the readings use is the one this session writes: it has the Logon.
bool active_and_stored(GateScene const& g) {
    return g.s->open_to_active() && g.s->next_in() == 2U && g.store_in() == 2U;
}

struct Typed {
    std::string_view name;
    std::string_view msg_type;
    std::string_view fields;
};

// Feeds `frame` to an Active session; it must draw one Logout with `text` and the wait, which
// the bound ends and, in a second run, the peer's Logout.
void expect_logout_then_wait(bool validate, bool validate_seq, Typed const& t,
                             std::optional<std::string_view> seq, std::string_view text) {
    SCOPED_TRACE(std::string{t.name} + (validate ? ", validating" : ", not validating") +
                 (validate_seq ? "" : ", sequence validation off"));
    for (bool const peer_answers : {false, true}) {
        SCOPED_TRACE(peer_answers ? "the peer's Logout ends the wait" : "the bound ends the wait");
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, validate, validate_seq);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(frame109(s, t.msg_type, seq, t.fields)).has_value());
        ASSERT_NO_FATAL_FAILURE(e.expect_one_logout(text));
        EXPECT_EQ(app->logouts, 0) << "onLogout before the wait ended";
        if (peer_answers) {
            ASSERT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
            (void)s.feed(frame109(s, "5", std::to_string(e.in)));
            EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        } else {
            fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the ending's Logout");
            e.expect_kept(e.out + 1);
        }
        EXPECT_EQ(s.sent.size(), e.mark + 1) << "after the Logout: " << s.written(e.mark);
        EXPECT_EQ(app->logouts, 1) << "onLogout";
    }
}

constexpr std::string_view kOrder =
    "11=ORD\x01"
    "54=1\x01"
    "60=20240101-00:00:00.000\x01";

}  // namespace

// [RED-first] C-1.1. On the base a session without a validator ends silently, or applies the
// Reset-mode SequenceReset, and a validating one Rejects.
TEST(Refusal109, SeqNumAbsent_LogoutWithText) {
    Typed const types[] = {
        {"Heartbeat", "0", ""},
        {"TestRequest", "1", "112=PEER-TR\x01"},
        {"NewOrderSingle", "D", kOrder},
        {"SequenceReset, Reset mode", "4", "36=10\x01"},
        {"SequenceReset, GapFill mode", "4",
         "123=Y\x01"
         "36=10\x01"},
        {"Logon", "A", kLogonFields},
    };
    for (bool const validate : {false, true}) {
        for (Typed const& t : types) {
            expect_logout_then_wait(validate, true, t, std::nullopt, kAbsentText);
        }
    }
}

// [RED-first] C-1.2. On the base the session ends silently.
TEST(Refusal109, SeqNumZero_TooLowLogout) {
    std::string const text = zero_text(2);
    Typed const types[] = {{"Heartbeat", "0", ""}, {"NewOrderSingle", "D", kOrder}};
    for (bool const validate : {false, true}) {
        for (bool const validate_seq : {true, false}) {
            for (Typed const& t : types) {
                expect_logout_then_wait(validate, validate_seq, t, "0", text);
            }
            expect_logout_then_wait(validate, validate_seq, types[1], "000", text);
        }
    }
    // Without a validator only: the validation test dictionary does not define these fields.
    Typed const more[] = {
        {"SequenceReset, GapFill mode", "4",
         "123=Y\x01"
         "36=10\x01"},
        {"NewOrderSingle, 43=N", "D",
         "43=N\x01"
         "11=ORD\x01"},
    };
    for (bool const validate_seq : {true, false}) {
        for (Typed const& t : more) expect_logout_then_wait(false, validate_seq, t, "0", text);
    }
}

namespace {

namespace t099 = fixpp::session::test099;

struct StockVersion {
    std::string_view begin_string;
    t099::DictPtr const& (*dictionary)();
    bool fixt;
};
constexpr StockVersion kFix44{"FIX.4.4", [] -> t099::DictPtr const& { return t099::fix44(); },
                              false};
constexpr StockVersion kFixt11{"FIXT.1.1", [] -> t099::DictPtr const& { return t099::fixt11(); },
                               true};
constexpr StockVersion kStockVersions[] = {
    {"FIX.4.1",
     []() -> t099::DictPtr const& {
         static t099::DictPtr const d = t099::load_vendored("FIX41.xml");
         return d;
     },
     false},
    kFix44,
    kFixt11,
};

// Runs open(); false when it fails or does not end.
bool opened(rg::Scene& s) {
    auto open = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                               s.session->open(), asio::use_future);
    return s.pump_until([&] { return rg::Scene::ready(open); }) && open.get().has_value();
}

// Rebuilds the session of s on a stock dictionary and brings it to Active, NextNumIn 2.
bool open_stock(rg::Scene& s, StockVersion const& v) {
    s.cfg.begin_string = v.begin_string;
    s.cfg.dictionary = v.dictionary();
    if (v.fixt) s.cfg.default_appl_ver_id = fixpp::dict::application_version::v50sp2;
    s.session = std::make_unique<fixpp::session::Session>(
        s.engine, s.cfg, v.fixt ? t099::shared_registry().get() : nullptr);
    if (v.fixt) {
        t099::adopt_fixture_routes(*s.session, t099::Fixture{.registry = t099::shared_registry(),
                                                             .session_dict = v.dictionary()});
    }
    if (!opened(s)) return false;
    (void)s.feed(frame109(s, "A", "1", std::string{kLogonFields} + (v.fixt ? "1137=9\x01" : "")));
    return s.state() == fsm_state::Active && s.next_in() == 2U;
}

// A FIXT.1.1 session with session_status_on_too_low_logout on, Active at NextNumIn 2; null after a
// failed setup. The TestRequest threshold is above the resend gap deadline.
std::unique_ptr<rg::Scene> fixt_scene() {
    auto s = std::make_unique<rg::Scene>(
        rg::Options{.test_request_threshold = 4 * std::chrono::milliseconds{rg::kGapBound}});
    s->cfg.session_status_on_too_low_logout = true;
    if (!open_stock(*s, kFixt11)) return nullptr;
    return s;
}

}  // namespace

// [RED-first] C-1.2b, and 1409 for C-1.2. On the base the session ends silently in both runs.
TEST(Refusal109, SeqNumZero_AtGapDeadline) {
    auto const run = [](bool past) {
        SCOPED_TRACE(past ? "past the deadline" : "before the deadline");
        auto const s = fixt_scene();
        ASSERT_NE(s, nullptr) << "setup";
        (void)s->feed(frame109(*s, "0", std::to_string(2 + rg::kGapWidth)));
        ASSERT_TRUE(s->resend_outstanding()) << "setup: no gap: " << s->written();
        s->pass(past ? std::chrono::seconds{rg::kGapBound}
                     : rg::kGapBound - std::chrono::seconds{1});
        ASSERT_EQ(s->state(), fsm_state::Active) << "setup: " << s->written();
        auto const mark = s->sent.size();
        (void)s->feed(frame109(*s, "0", "0"));
        auto const logouts = s->of_type("5", mark);
        ASSERT_EQ(logouts.size(), 1U) << s->written(mark);
        EXPECT_EQ(s->sent.size(), mark + 1) << s->written(mark);
        EXPECT_EQ(rg::field(logouts.front(), 58),
                  past ? "ResendRequest unanswered, expecting MsgSeqNum 2" : zero_text(2));
        EXPECT_EQ(rg::field(logouts.front(), 1409), past ? "" : "9");
        EXPECT_EQ(s->next_in(), 2U) << "NextNumIn";
        fixpp::test_support::expect_r2_wait(s->read_r2_wait(), "the ending's Logout");
    };
    run(false);
    run(true);
}

// [RED-first] C-1.2a. On the base the session ends silently. The message at NextNumIn afterwards
// shows the session still works.
TEST(Refusal109, SeqNumZero_PossDup) {
    // OrigSendingTime(122), and the 373 of the Reject it draws, or empty: none. An empty 122 is
    // answered at the empty-value test, ahead of stage 1.
    struct Orig {
        std::string_view name;
        std::string_view field;
        std::string_view reason;
    };
    Orig const origs[] = {
        {"122 valid", "", ""},
        {"122 absent", "", "1"},
        {"122 empty", "122=\x01", "4"},
        {"122 malformed", "122=NOT-A-TIME\x01", "6"},
    };
    auto const run = [](std::string_view type, bool redeliver, bool validate_seq, Orig const& o) {
        SCOPED_TRACE(std::string{"35="} + std::string{type} +
                     (redeliver ? ", redelivery on, " : ", redelivery off, ") +
                     (validate_seq ? "" : "sequence validation off, ") + std::string{o.name});
        bool const valid = o.reason.empty();
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false, validate_seq, redeliver);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        std::string extra = "43=Y\x01";
        extra += valid ? "122=" + s.sending_time() + "\x01" : std::string{o.field};
        if (type == "D") extra += "11=COPY\x01";
        EXPECT_TRUE(s.feed(frame109(s, type, "0", extra)).has_value());
        ASSERT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        if (valid) {
            EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        } else {
            ASSERT_EQ(s.written(e.mark), "35=3/34=" + std::to_string(e.out));
            EXPECT_EQ(rg::field(s.sent[e.mark], 45), "0");
            EXPECT_EQ(rg::field(s.sent[e.mark], 371), "122");
            EXPECT_EQ(rg::field(s.sent[e.mark], 373), o.reason);
        }
        std::vector<std::string> want;
        if (type == "D" && redeliver && valid) want.emplace_back("COPY");
        EXPECT_EQ(app->delivered, want);
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin) << "fromAdmin";
        EXPECT_EQ(s.next_in(), 2U) << "NextNumIn";
        EXPECT_EQ(g.store_in(), 2U) << "the store's NextNumIn";
        (void)s.feed(s.order(2));
        want.emplace_back("ORD2");
        EXPECT_EQ(app->delivered, want) << "the next message";
        EXPECT_EQ(s.next_in(), 3U) << "NextNumIn after the next message";
    };
    for (std::string_view const type : {"D", "0"}) {
        for (bool const redeliver : {false, true}) {
            for (bool const validate_seq : {true, false}) {
                for (Orig const& o : origs) run(type, redeliver, validate_seq, o);
            }
        }
    }
    // A 122 later than 52 ends the session: stage 1's Reject, then its Logout without a Text.
    auto const late = [](std::string_view type, bool validate_seq) {
        SCOPED_TRACE(std::string{"122 later than 52, 35="} + std::string{type} +
                     (validate_seq ? "" : ", sequence validation off"));
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false, validate_seq, true);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        std::string const extra =
            "43=Y\x01"
            "122=" +
            s.sending_time(std::chrono::seconds{60}) + "\x01";
        EXPECT_TRUE(s.feed(frame109(s, type, "0", extra)).has_value());
        ASSERT_EQ(s.written(e.mark),
                  "35=3/34=" + std::to_string(e.out) + " 35=5/34=" + std::to_string(e.out + 1));
        EXPECT_EQ(rg::field(s.sent[e.mark], 45), "0");
        EXPECT_EQ(rg::field(s.sent[e.mark], 371), "122");
        EXPECT_EQ(rg::field(s.sent[e.mark], 373), "10");
        EXPECT_EQ(rg::field(s.sent[e.mark + 1], 58), "");
        e.expect_kept(e.out + 2);
        fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "stage 1's Logout");
    };
    // Past the resend gap deadline that deadline's Logout is the answer, 122 valid or not.
    auto const past_deadline = [](std::string_view type, bool has_122) {
        SCOPED_TRACE(std::string{"past the gap deadline, 35="} + std::string{type} +
                     (has_122 ? "" : ", 122 absent"));
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false, true, true);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        (void)s.feed(s.order(2 + rg::kGapWidth));
        ASSERT_TRUE(s.resend_outstanding()) << "setup: no gap: " << s.written();
        s.pass(rg::kGapBound);
        Ending const e{g, *app};
        std::string extra = "43=Y\x01";
        if (has_122) extra += "122=" + s.sending_time() + "\x01";
        EXPECT_TRUE(s.feed(frame109(s, type, "0", extra)).has_value());
        ASSERT_NO_FATAL_FAILURE(
            e.expect_one_logout("ResendRequest unanswered, expecting MsgSeqNum 2"));
        fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the deadline's Logout");
    };
    for (std::string_view const type : {"D", "0"}) {
        for (bool const on : {true, false}) {
            late(type, on);
            past_deadline(type, on);
        }
    }
}

namespace {

// A Logout whose 34 is unusable, and the Text of the reply at NextNumIn 2.
struct UnusableLogout {
    std::string_view name;
    std::optional<std::string_view> seq;
    std::string_view text;
};
constexpr UnusableLogout kUnusableLogouts[] = {
    {"34 absent", std::nullopt, kAbsentText},
    {"34=0", "0", "MsgSeqNum too low, expecting 2 but received 0"},
    {"34 empty", "", kUnreadableText},
    {"34=X", "X", kUnreadableText},
    {"34=-5", "-5", kUnreadableText},
};

}  // namespace

// [RED-first] C-1.3. On the base the session ends silently.
TEST(Refusal109, LogoutUnusableSeqNum_OneReply) {
    auto const run = [](bool validate, UnusableLogout const& u, std::string_view extra) {
        SCOPED_TRACE(std::string{u.name} + (validate ? ", validating" : ", not validating") +
                     (extra.empty() ? "" : ", 43=Y"));
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, validate);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(frame109(s, "5", u.seq, extra)).has_value());
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        ASSERT_NO_FATAL_FAILURE(e.expect_one_logout(u.text));
        EXPECT_EQ(app->logouts, 1) << "onLogout";
    };
    for (UnusableLogout const& u : kUnusableLogouts) {
        for (bool const validate : {false, true}) run(validate, u, {});
        run(false, u, "43=Y\x01");
    }
    // SessionStatus(1409) goes with the too-low Text alone.
    auto const run_fixt = [](UnusableLogout const& u) {
        SCOPED_TRACE(std::string{u.name} + ", FIXT.1.1 with 1409 asked for");
        auto const s = fixt_scene();
        ASSERT_NE(s, nullptr) << "setup";
        auto const mark = s->sent.size();
        (void)s->feed(frame109(*s, "5", u.seq));
        ASSERT_EQ(s->count("5", mark), 1U) << s->written(mark);
        EXPECT_EQ(rg::field(s->sent[mark], 58), u.text);
        EXPECT_EQ(rg::field(s->sent[mark], 1409), u.seq == "0" ? "9" : "");
    };
    for (UnusableLogout const& u : kUnusableLogouts) run_fixt(u);
}

// [RED-first] X-1. The peer's Logout at 5 is pending while its gap is open; the refused frame's
// Logout answers it, so there is no wait, and what the pending Logout is owed runs once that Logout
// has its number: the reset, or after a veto the Reject naming it. On the base the frame ends the
// session silently and nothing is owed.
TEST(Refusal109, EndingClaimsMark) {
    struct Row {
        std::string_view type;
        std::optional<std::string_view> seq;
        std::string_view text;
        std::string_view fields = {};
    };
    Row const rows[] = {
        {"0", std::nullopt, kAbsentText},
        {"0", "0", "MsgSeqNum too low, expecting 2 but received 0"},
        {"5", std::nullopt, kAbsentText},
        {"A", "2", kSecondLogonText, kLogonFields},
        {"A", "2", kSecondLogonText, "9x9=1\x01"},
    };
    auto const run = [](Row const& r, bool vetoed) {
        SCOPED_TRACE(std::string{"35="} + std::string{r.type} +
                     (r.seq ? ", 34=" + std::string{*r.seq} : ", no 34") + " " + bar(r.fields) +
                     (vetoed ? ", vetoed" : ""));
        auto app = std::make_shared<App109>();
        if (vetoed) app->veto_type = "5";
        GateScene g = ending_scene(app, false);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        (void)s.feed(s.logout(5));
        ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), kMarkPending) << "setup";
        Ending const e{g, *app};
        (void)s.feed(frame109(s, r.type, r.seq, r.fields));
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        std::string const logout = "35=5/34=" + std::to_string(e.out);
        ASSERT_EQ(s.written(e.mark),
                  vetoed ? logout + " 35=3/34=" + std::to_string(e.out + 1) : logout);
        EXPECT_EQ(rg::field(s.sent[e.mark], 58), r.text);
        if (vetoed) {
            EXPECT_EQ(rg::field(s.sent[e.mark + 1], 45), "5");
            EXPECT_EQ(s.next_in(), 2U) << "NextNumIn";
            EXPECT_EQ(g.store_in(), 2U) << "the store's NextNumIn";
            EXPECT_EQ(g.store_out(), e.out + 2) << "the store's NextNumOut";
        } else {
            EXPECT_EQ(s.next_in(), 1U) << "NextNumIn after the owed reset";
            EXPECT_EQ(g.store_in(), 1U) << "the store's NextNumIn after the owed reset";
            EXPECT_EQ(g.store_out(), 1U) << "the store's NextNumOut after the owed reset";
        }
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin) << "a second fromAdmin";
        EXPECT_EQ(app->logouts, 1) << "onLogout";
    };
    for (Row const& r : rows) {
        for (bool const vetoed : {false, true}) run(r, vetoed);
    }
}

// C-1, the paragraph under its table: no ending of C-1 and no Reject of C-2 leaves a log
// record. A garbled frame before each leaves one in the same capture, and it is the only one.
TEST(Refusal109, RefusedFrame_NoLogRecord) {
    struct Row {
        std::string_view name;
        std::string_view type;
        std::optional<std::string_view> seq;
        std::string_view fields;
        std::string_view draws;  // the MsgType of the one frame written
    };
    Row const rows[] = {
        {"34 absent", "0", std::nullopt, "", "5"},
        {"34 zero", "0", "0", "", "5"},
        {"a Logout, 34 absent", "5", std::nullopt, "", "5"},
        {"a second Logon", "A", "2", kLogonFields, "5"},
        {"a second Logon, 141=Y", "A", "2",
         "98=0\x01"
         "108=30\x01"
         "141=Y\x01",
         "5"},
        {"a faulted Logon", "A", "2", "9x9=1\x01", "5"},
        {"34 empty", "0", "", "", "3"},
        {"34 not a number", "0", "X", "", "3"},
    };
    for (Row const& r : rows) {
        SCOPED_TRACE(r.name);
        t105::LogCapture log;
        GateScene g{{},
                    [&log](fixpp::session::SessionConfig& c) { c.logger_override = log.logger; }};
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        (void)s.feed(framed(s.cfg.begin_string,
                            "49=TW\x01"
                            "35=0\x01"
                            "56=ISLD\x01"));
        auto const mark = s.sent.size();
        ASSERT_EQ(s.state(), fsm_state::Active) << "setup: the garbled frame ended the session";
        (void)s.feed(frame109(s, r.type, r.seq, r.fields));
        EXPECT_EQ(s.sent.size(), mark + 1) << s.written(mark);
        EXPECT_EQ(s.count(r.draws, mark), 1U) << s.written(mark);
        (void)log.logger->shutdown();
        auto const records = log.sink->records();
        EXPECT_EQ(records.size(), 1U) << "log records";
        if (records.empty()) continue;
        EXPECT_EQ(records.front().format_id,
                  FIXPP_FORMAT_ID("inbound garbled frame disregarded: kind={} discarded_bytes={} "
                                  "suppressed_since_last={}"));
    }
}

// ── Contract C-1.4 to C-1.6a and C-5: a second Logon ───────────────────────────────────────────

namespace {

// What the session of a second Logon is; a resend is opened by an application message above it.
struct LogonScene {
    bool validate = false;
    bool with_app = true;
    bool during_resend = false;
    bool reset_on_logon = false;
    bool validate_seq = true;
};

// At NextNumIn, below it and above it; and 0, which a frame that is not a Logon cannot use.
constexpr seqnum_t kLogonNumbers[] = {2U, 1U, 7U, 60U};
constexpr seqnum_t kLogonZero[] = {0U};

// Feeds a frame of MsgType A at each number: it must draw one Logout with that text and the wait.
void expect_second_logon_ending(LogonScene const& c, std::string_view fields, std::string_view text,
                                std::span<seqnum_t const> numbers = kLogonNumbers) {
    for (seqnum_t const seq : numbers) {
        SCOPED_TRACE("34=" + std::to_string(seq) + (c.validate ? ", validating" : "") +
                     (c.with_app ? "" : ", no Application") +
                     (c.during_resend ? ", during a resend" : "") +
                     (c.reset_on_logon ? ", reset_on_logon" : "") +
                     (c.validate_seq ? "" : ", sequence validation off"));
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, c.validate, c.validate_seq);
        rg::Scene& s = *g.s;
        if (!c.with_app) s.engine.application = nullptr;
        s.cfg.reset_on_logon = c.reset_on_logon;
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        if (!active_and_stored(g)) {
            ADD_FAILURE() << "setup: Active at NextNumIn 2, stored";
            continue;
        }
        if (c.during_resend) {
            (void)s.feed(s.order(2 + rg::kGapWidth));
            if (!s.resend_outstanding()) {
                ADD_FAILURE() << "setup: no resend is outstanding: " << s.written();
                continue;
            }
        }
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(frame109(s, "A", std::to_string(seq), fields)).has_value());
        e.expect_one_logout(text);
        fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the ending's Logout");
        e.expect_kept(e.out + 1);
        EXPECT_EQ(s.sent.size(), e.mark + 1) << "after the Logout: " << s.written(e.mark);
        EXPECT_EQ(app->logouts, c.with_app ? 1 : 0) << "onLogout";
    }
}

LogonScene const kLogonScenes[] = {
    {},
    {.validate = true},
    {.with_app = false},
    {.validate = true, .with_app = false},
    {.during_resend = true},
    {.reset_on_logon = true},
    {.validate_seq = false},
};

}  // namespace

// [RED-first] C-1.4. On the base, by number: fromApp, or Reject 99 without an Application; the
// too-low Logout; a ResendRequest, or nothing during a resend.
TEST(Refusal109, SecondLogon_SameLogoutAtAnyNumber) {
    for (LogonScene const& c : kLogonScenes) {
        expect_second_logon_ending(c, kLogonFields, kSecondLogonText);
        expect_second_logon_ending(c, kLogonFields, kSecondLogonText, kLogonZero);
    }
    expect_second_logon_ending({},
                               std::string{kLogonFields} +
                                   "43=N\x01"
                                   "141=N\x01",
                               kSecondLogonText);
}

// [RED-first] C-1.5. 34=1 with 141=Y is what a counterparty that starts over sends: on the base it
// draws the too-low Logout.
TEST(Refusal109, SecondLogonReset_NotSupported) {
    std::string const fields = std::string{kLogonFields} + "141=Y\x01";
    for (LogonScene const& c : kLogonScenes) {
        // The validation test dictionary has no ResetSeqNumFlag(141): its gate Rejects the frame.
        if (c.validate) continue;
        expect_second_logon_ending(c, fields, kSecondLogonResetText);
        expect_second_logon_ending(c, fields, kSecondLogonResetText, kLogonZero);
    }
}

// [RED-first] C-1.6. The number is what the scan read before the fault, whatever its place against
// NextNumIn; PossDupFlag(43) and ResetSeqNumFlag(141) are not read. On the base the session ends
// silently.
TEST(Refusal109, FaultedLogon_LogoutWithText) {
    constexpr std::string_view kFaults[] = {
        "9x9=1\x01",
        "43=Y\x01"
        "141=Y\x01"
        "9x9=1\x01",
        // RawDataLength(95) does not end where RawData(96) does.
        "95=5\x01"
        "96=ab\x01",
    };
    for (std::string_view const fault : kFaults) {
        SCOPED_TRACE(bar(fault));
        for (bool const validate : {false, true}) {
            expect_second_logon_ending({.validate = validate},
                                       std::string{kLogonFields} + std::string{fault},
                                       kSecondLogonText);
        }
    }
    auto app = std::make_shared<App109>();
    GateScene g = ending_scene(app, false);
    rg::Scene& s = *g.s;
    ASSERT_TRUE(active_and_stored(g)) << "setup";
    Ending const e{g, *app};
    (void)s.feed(frame109(s, "A", "4294967295", "9x9=1\x01"));
    e.expect_one_logout(kSecondLogonText);
}

// [control] C-1.6a. No number from 1 to 4294967295 was read before the fault: the Logon is
// disregarded, and the message at NextNumIn is then processed.
TEST(Refusal109, FaultedLogon_UnusableNumber_Disregarded) {
    struct Row {
        std::optional<std::string_view> seq;
        std::string_view rest;
    };
    Row const rows[] = {
        {"", "9x9=1\x01"},
        {"X", "9x9=1\x01"},
        {"0", "9x9=1\x01"},
        {"4294967296", "9x9=1\x01"},
        {std::nullopt,
         "9x9=1\x01"
         "34=2\x01"},
    };
    for (Row const& r : rows) {
        SCOPED_TRACE(r.seq ? "34=" + std::string{*r.seq} : "the fault comes before 34");
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(frame109(s, "A", r.seq, r.rest)).has_value());
        EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        e.expect_kept(e.out);
        ASSERT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        (void)s.feed(s.order(2));
        EXPECT_EQ(app->delivered, std::vector<std::string>{"ORD2"});
        EXPECT_EQ(g.store_in(), 3U) << "the store's NextNumIn";
    }
}

namespace {

// A Logon with 43=Y: where it stands, and what it draws.
struct PossDupLogon {
    std::string_view name;
    // Active at NextNumIn 2, plus what the row needs.
    bool (*prepare)(rg::Scene& s);
    seqnum_t seq;
    bool has_122;
    bool redeliver;
    bool validate_seq;
    std::string_view draws;  // "" nothing; "2" a ResendRequest; "3" stage 1's Reject; "5" a Logout
    bool consumed;
    bool with_app = true;
    bool late_122 = false;  // 122 is later than 52: stage 1's Logout follows its Reject
    std::string_view extra = {};
};

// The tail of a resend: 5 opens a gap at 2 with 6 and 7 behind it, and 2 to 5 are resent. The
// session's resend flag is clear while 6 and 7 are still to come. NextNumIn is 6.
bool prepare_tail(rg::Scene& s) {
    if (!s.open_to_active()) return false;
    for (std::uint32_t const seq : {5U, 6U, 7U}) (void)s.feed(s.order(seq));
    for (std::uint32_t const seq : {2U, 3U, 4U, 5U}) (void)s.feed(s.poss_dup_order(seq));
    return s.next_in() == 6U && !s.resend_outstanding() && s.state() == fsm_state::Active;
}

}  // namespace

// [RED-first] C-5, at NextNumIn, and below it with redelivery: on the base fromApp has the Logon,
// or without an Application a Reject 99 answers it. The other runs are controls.
TEST(Refusal109, PossDupLogon_SequenceOnly) {
    PossDupLogon const rows[] = {
        {"at N", prepare_active, 2, true, false, true, "", true},
        {"at N, redelivery on", prepare_active, 2, true, true, true, "", true},
        {"at N, no Application", prepare_active, 2, true, false, true, "", true, false},
        {"at N, sequence validation off", prepare_active, 2, true, false, false, "", true},
        {"at N, 122 absent", prepare_active, 2, false, false, true, "3", false},
        {"at N, 122 later than 52", prepare_active, 2, true, false, true, "3", false, true, true},
        {"above N during a resend, 122 later than 52", prepare_during_resend, 60, true, true, true,
         "3", false, true, true},
        {"at N, 141=Y", prepare_active, 2, true, false, true, "", true, true, false, "141=Y\x01"},
        {"below N, 141=Y, redelivery on", prepare_active, 1, true, true, true, "", false, true,
         false, "141=Y\x01"},
        {"below N", prepare_active, 1, true, false, true, "", false},
        {"below N, redelivery on", prepare_active, 1, true, true, true, "", false},
        {"below N, 122 absent", prepare_active, 1, false, true, true, "3", false},
        {"above N", prepare_active, 5, true, false, true, "2", false},
        {"above N, 122 absent", prepare_active, 5, false, false, true, "2", false},
        {"above N, redelivery on, sequence validation off", prepare_active, 5, true, true, false,
         "", false},
        {"above N during a resend", prepare_during_resend, 60, true, true, true, "", false},
        {"above N during a resend, 122 absent", prepare_during_resend, 60, false, false, true, "3",
         false},
        {"above N in the tail of a resend, 122 absent", prepare_tail, 8, false, false, true, "2",
         false},
        {"above N past the gap deadline", prepare_past_gap_deadline, 60, true, true, true, "5",
         false},
        {"at N past the gap deadline, 122 absent", prepare_past_gap_deadline, 2, false, false, true,
         "5", false},
        {"at N past the gap deadline, 122 later than 52", prepare_past_gap_deadline, 2, true, false,
         true, "3", false, true, true},
        {"above N past the gap deadline, 122 later than 52", prepare_past_gap_deadline, 60, true,
         true, true, "3", false, true, true},
    };
    auto const run = [](PossDupLogon const& r) {
        SCOPED_TRACE(r.name);
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false, r.validate_seq, r.redeliver);
        rg::Scene& s = *g.s;
        if (!r.with_app) {
            s.engine.application = nullptr;
            s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        }
        ASSERT_TRUE(r.prepare(s) && g.store_in() == s.next_in()) << "setup: " << s.written();
        Ending const e{g, *app};
        std::string extra = std::string{kLogonFields} + "43=Y\x01" + std::string{r.extra};
        std::chrono::seconds const ahead{r.late_122 ? 60 : 0};
        if (r.has_122) extra += "122=" + s.sending_time(ahead) + "\x01";
        EXPECT_TRUE(s.feed(frame109(s, "A", std::to_string(r.seq), extra)).has_value());
        EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        ASSERT_EQ(s.sent.size() - e.mark, r.draws.empty() ? 0U
                                          : r.late_122    ? 2U
                                                          : 1U)
            << s.written(e.mark);
        if (!r.draws.empty()) {
            std::string const& drawn = s.sent[e.mark];
            EXPECT_EQ(rg::field(drawn, 35), r.draws) << s.written(e.mark);
            if (r.draws == "2") {
                EXPECT_EQ(rg::field(drawn, 7), std::to_string(e.in));
            }
            if (r.draws == "3") {
                EXPECT_EQ(rg::field(drawn, 371), "122");
                EXPECT_EQ(rg::field(drawn, 373), r.late_122 ? "10" : "1");
            }
            if (r.draws == "5") {
                EXPECT_EQ(rg::field(drawn, 58), "ResendRequest unanswered, expecting MsgSeqNum 2");
            }
        }
        EXPECT_EQ(s.next_in(), r.consumed ? e.in + 1 : e.in) << "NextNumIn";
        EXPECT_EQ(g.store_in(), s.next_in()) << "the store's NextNumIn";
        EXPECT_EQ(app->delivered.size(), e.delivered) << "fromApp";
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin) << "fromAdmin";
        if (r.late_122) {
            EXPECT_EQ(rg::field(s.sent[e.mark + 1], 35), "5") << s.written(e.mark);
            EXPECT_EQ(rg::field(s.sent[e.mark + 1], 58), "");
            fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "stage 1's Logout");
        }
    };
    for (PossDupLogon const& r : rows) run(r);
}

// ── Contract C-7.3 and C-7.5: a Logout with an unusable 34 around close() ──────────────────────

// [control] C-7.3. While close()'s Logout is on the wire the peer's Logout ends the session at the
// frame, whatever its 34, and nothing more is written.
TEST(Refusal109CloseLogoutInFlight, PeerLogoutUnusable_EndsClose) {
    for (UnusableLogout const& u : kUnusableLogouts) {
        SCOPED_TRACE(u.name);
        CloseHeld c{kCloseGrace};
        rg::Scene& s = *c.g.s;
        ASSERT_TRUE(s.open_to_active()) << "setup";
        seqnum_t const n = s.next_in();
        auto const mark = s.sent.size();
        ASSERT_TRUE(c.hold()) << "setup: close()'s Logout was not held: " << s.written(mark);
        EXPECT_TRUE(s.feed(frame109(s, "5", u.seq)).has_value());
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        EXPECT_EQ(s.sent.size(), mark) << "at the frame: " << s.written(mark);
        EXPECT_EQ(s.next_in(), n) << "NextNumIn";
        EXPECT_EQ(c.g.store_in(), n) << "the store's NextNumIn";
        c.g.st->release_all();
        // The grace is what else completes close(): the return is read well before it can expire.
        ASSERT_TRUE(s.pump_until([&] { return c.close_ready(); }, kCloseGrace / 4))
            << "close() did not return";
        EXPECT_LT(std::chrono::steady_clock::now() - c.began, kCloseGrace)
            << "the grace may have run";
        EXPECT_TRUE(c.close_fut.get().has_value());
        // The Logout is close()'s own: the frame does not cut its store call.
        EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
        EXPECT_EQ(s.sent.size(), mark + 1) << s.written(mark);
    }
}

namespace {

// A session whose close(graceful) is held in its store flush: begun, and its Logout not yet
// started. The held flush always has a handler ready, so a frame is fed with feed_spawn().
struct FlushHeld {
    bool released = false;
    bool hold_persist = false;      // the next inbound persists are held once written
    bool persist_released = false;  // ends those holds
    std::shared_ptr<App109> app = std::make_shared<App109>();
    std::shared_ptr<fixpp::test_support::HookedStoreFactory> factory =
        std::make_shared<fixpp::test_support::HookedStoreFactory>();
    rg::Scene s{rg::Options{.app = app}};
    std::future<fixpp::core::expected_t<void>> close_fut;

    FlushHeld() {
        factory->hooks.flush_until = [this] { return released; };
        factory->hooks.on_inbound_persist_call = [this] { return hold_persist; };
        factory->hooks.release_when = [this] { return persist_released; };
        s.cfg.store_factory = factory;
        s.cfg.reset_on_logout = true;
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    }
    FlushHeld(FlushHeld const&) = delete;
    FlushHeld& operator=(FlushHeld const&) = delete;
    ~FlushHeld() { released = persist_released = true; }

    [[nodiscard]] seqnum_t store_in() const {
        return stored(*factory->log->inner, fixpp::session::direction_t::inbound);
    }
    [[nodiscard]] seqnum_t store_out() const {
        return stored(*factory->log->inner, fixpp::session::direction_t::outbound);
    }
    // Active at NextNumIn 2, live and stored, with the close held.
    [[nodiscard]] bool hold() {
        return s.open_to_active() && s.next_in() == 2U && store_in() == 2U && begin_close();
    }
    [[nodiscard]] bool begin_close() {
        close_fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                   s.session->close(fixpp::session::close_mode::graceful),
                                   asio::use_future);
        return s.pump_until([this] { return factory->log->flushes_begun == 1; }) &&
               s.state() == fsm_state::Active;
    }
    [[nodiscard]] bool feed(std::vector<std::byte> f) {
        auto fut = s.feed_spawn(std::move(f));
        return s.pump_until([&] { return rg::Scene::ready(fut); }) && fut.get().has_value();
    }
    // Releases the flush; true when close() returned success and the hold had not expired.
    [[nodiscard]] bool release() {
        bool const held = !rg::Scene::ready(close_fut) && !factory->log->flush_hold_timed_out;
        released = true;
        return held && s.pump_until([this] { return rg::Scene::ready(close_fut); }) &&
               close_fut.get().has_value();
    }
};

}  // namespace

// [RED-first] C-7.5's second half. On the base nothing is written.
TEST(Refusal109CloseLogoutInFlight, PeerLogoutUnusable_BeforePhase1_OneReply) {
    for (UnusableLogout const& u : kUnusableLogouts) {
        SCOPED_TRACE(u.name);
        FlushHeld c;
        rg::Scene& s = c.s;
        ASSERT_TRUE(c.hold()) << "setup: close() was not held in its flush";
        auto const mark = s.sent.size();
        seqnum_t const out = c.store_out();
        auto const from_admin = c.app->from_admin_types.size();
        EXPECT_TRUE(c.feed(frame109(s, "5", u.seq)));
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        EXPECT_EQ(s.written(mark), "35=5/34=" + std::to_string(out));
        EXPECT_EQ(s.next_in(), 2U) << "NextNumIn";
        EXPECT_EQ(c.store_in(), 2U) << "the store's NextNumIn: a reset, or an advance";
        EXPECT_EQ(c.store_out(), out + 1) << "the store's NextNumOut";
        EXPECT_EQ(c.app->from_admin_types.size(), from_admin) << "fromAdmin";
        EXPECT_TRUE(c.release()) << "close() did not return";
        ASSERT_EQ(s.count("5", mark), 1U) << s.written(mark);
        EXPECT_EQ(s.sent.size(), mark + 1) << s.written(mark);
        EXPECT_EQ(rg::field(s.sent[mark], 58), u.text);
        EXPECT_EQ(c.app->logouts, 1) << "onLogout";
    }
}

// [control] C-7.5's first sentence: the frame ends the session, and neither it nor close() writes a
// Logout.
TEST(Refusal109CloseLogoutInFlight, EndingFrame_BeforePhase1_NoLogout) {
    for (CloseFrame const& f : {kSeqNumZero, kTooLow}) {
        SCOPED_TRACE(f.name);
        FlushHeld c;
        rg::Scene& s = c.s;
        ASSERT_TRUE(c.hold()) << "setup: close() was not held in its flush";
        auto const mark = s.sent.size();
        seqnum_t const out = c.store_out();
        EXPECT_TRUE(c.feed(f.make(s, s.next_in())));
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        EXPECT_EQ(s.next_in(), 2U) << "NextNumIn";
        EXPECT_EQ(c.store_in(), 2U) << "the store's NextNumIn";
        EXPECT_EQ(c.store_out(), out) << "the store's NextNumOut";
        EXPECT_TRUE(c.release()) << "close() did not return";
        EXPECT_EQ(s.sent.size(), mark) << s.written(mark);
    }
}

namespace {

// A peer's Logout that reaches a session whose close() is writing its own.
struct PeerLogout {
    std::string_view name;
    std::vector<std::byte> (*make)(rg::Scene const& s, seqnum_t next_in);
    bool ends = false;           // it ends the session, and so close()
    bool past_deadline = false;  // with a resend gap past its deadline
    bool validate = false;       // on a validating session
};

// 43=Y with the 122 given, or with none.
std::vector<std::byte> copied_logout(rg::Scene const& s, seqnum_t seq,
                                     std::optional<std::string> const& orig) {
    return frame109(s, "5", std::to_string(seq),
                    "43=Y\x01" + (orig ? "122=" + *orig + "\x01" : std::string{}));
}

constexpr PeerLogout kPeerLogouts[] = {
    {"a wrong BeginString",
     [](rg::Scene const& s, seqnum_t n) {
         return frame109(s, "5", std::to_string(n), {}, Header{.begin_string = "FIX.4.9"});
     }},
    {"a wrong 49",
     [](rg::Scene const& s, seqnum_t n) {
         return frame109(s, "5", std::to_string(n), {}, Header{.sender = "XX"});
     }},
    {"a wrong 56",
     [](rg::Scene const& s, seqnum_t n) {
         return frame109(s, "5", std::to_string(n), {}, Header{.target = "XX"});
     }},
    {"a wrong 49, past the deadline",
     [](rg::Scene const& s, seqnum_t n) {
         return frame109(s, "5", std::to_string(n - 1), {}, Header{.sender = "XX"});
     },
     false, true},
    {"no 49",
     [](rg::Scene const& s, seqnum_t n) {
         return frame109(s, "5", std::to_string(n), {}, Header{.has_49 = false});
     }},
    {"no 49, past the deadline",
     [](rg::Scene const& s, seqnum_t n) {
         return frame109(s, "5", std::to_string(n - 1), {}, Header{.has_49 = false});
     },
     true, true},
    {"two MsgTypes, validating",
     [](rg::Scene const& s, seqnum_t n) { return frame109(s, "5", std::to_string(n), "35=0\x01"); },
     false, false, true},
    {"two MsgTypes, validating, past the deadline",
     [](rg::Scene const& s, seqnum_t n) {
         return frame109(s, "5", std::to_string(n - 1), "35=0\x01");
     },
     true, true, true},
    {"43=Y below NextNumIn",
     [](rg::Scene const& s, seqnum_t n) { return copied_logout(s, n - 1, s.sending_time()); }},
    {"43=Y below NextNumIn, past the deadline",
     [](rg::Scene const& s, seqnum_t n) { return copied_logout(s, n - 1, s.sending_time()); }, true,
     true},
    {"43=Y at NextNumIn, no 122",
     [](rg::Scene const& s, seqnum_t n) { return copied_logout(s, n, std::nullopt); }},
    {"43=Y below NextNumIn, an empty 122",
     [](rg::Scene const& s, seqnum_t n) { return copied_logout(s, n - 1, ""); }},
    {"43=Y below NextNumIn, no 122, past the deadline",
     [](rg::Scene const& s, seqnum_t n) { return copied_logout(s, n - 1, std::nullopt); }, true,
     true},
    {"43=Y below NextNumIn, a late 122",
     [](rg::Scene const& s, seqnum_t n) {
         return copied_logout(s, n - 1, s.sending_time(std::chrono::seconds{60}));
     },
     true},
    {"43=Y at NextNumIn",
     [](rg::Scene const& s, seqnum_t n) { return copied_logout(s, n, s.sending_time()); }, true},
    {"43=Y above NextNumIn",
     [](rg::Scene const& s, seqnum_t n) { return copied_logout(s, n + 3, s.sending_time()); },
     true},
    {"below NextNumIn",
     [](rg::Scene const& s, seqnum_t n) { return frame109(s, "5", std::to_string(n - 1)); }, true},
    {"above NextNumIn",
     [](rg::Scene const& s, seqnum_t n) { return frame109(s, "5", std::to_string(n + 3)); }, true},
};

}  // namespace

// C-7.6: which of the peer's Logouts end close() while its own is being written. One that does not
// leaves the wait for the answer to follow, which the same Logout then ends.
TEST(Refusal109CloseLogoutInFlight, PeerLogout_RefusedOrIgnored_CloseWaits) {
    auto const run = [](PeerLogout const& p, bool validate_seq) {
        SCOPED_TRACE(std::string{p.name} + (validate_seq ? "" : ", sequence validation off"));
        CloseHeld c{kCloseGrace, p.validate, validate_seq};
        rg::Scene& s = *c.g.s;
        ASSERT_TRUE(!p.validate ? p.past_deadline ? prepare_past_gap_deadline(s) : prepare_active(s)
                                : open_stock(s, kFix44))
            << "setup";
        if (p.validate && p.past_deadline) {
            (void)s.feed(frame109(s, "0", std::to_string(s.next_in() + rg::kGapWidth)));
            ASSERT_TRUE(s.resend_outstanding()) << "setup";
            s.pass(rg::kGapBound);
        }
        auto const mark = s.sent.size();
        ASSERT_TRUE(c.hold()) << "setup: close()'s Logout was not held: " << s.written(mark);
        (void)s.feed(p.make(s, s.next_in()));
        EXPECT_EQ(s.state(), p.ends ? fsm_state::Disconnected : fsm_state::Active)
            << "at the frame: " << rg::state_name(s.state());
        c.g.st->release_all();
        if (!p.ends) {
            (void)s.pump_until([&] { return s.state() != fsm_state::Active; }, kCloseGrace / 4);
            ASSERT_EQ(s.state(), fsm_state::LogoutSent) << rg::state_name(s.state());
            s.drain();
            EXPECT_FALSE(c.close_ready()) << "close() returned without an answer";
            (void)s.feed(p.make(s, s.next_in()));
        }
        // The grace is what else completes close(): the return is read well before it can expire.
        ASSERT_TRUE(s.pump_until([&] { return c.close_ready(); }, kCloseGrace / 4))
            << "close() did not return";
        EXPECT_LT(std::chrono::steady_clock::now() - c.began, kCloseGrace)
            << "the grace may have run";
        EXPECT_TRUE(c.close_fut.get().has_value());
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
    };
    for (PeerLogout const& p : kPeerLogouts) {
        run(p, true);
        // With sequence validation off no gap opens, so there is no deadline to pass.
        if (!p.past_deadline) run(p, false);
    }
}

// ── Contract C-2: an unreadable 34, and the switch ─────────────────────────────────────────────
//
// The switch does not exist on the base: a cell sets it in a dependent context, and there it reads
// as today's behaviour, NextNumIn kept.

namespace {

namespace toml106 = fixpp::test_support::toml106;

constexpr std::string_view kEmptyText = "Tag specified without a value";
constexpr std::string_view kFormatText = "Incorrect data format for value";
constexpr std::string_view kDeadlineText = "ResendRequest unanswered, expecting MsgSeqNum 2";
constexpr std::chrono::seconds kStale{-600};  // outside the SendingTime threshold
constexpr seqnum_t kMaxSeqNum = 4294967295U;

template <class Config>
void set_switch(Config& c, bool advance) {
    if constexpr (requires { c.advance_on_unreadable_seqnum; }) {
        c.advance_on_unreadable_seqnum = advance;
    }
}
template <class Config>
std::optional<bool> switch_of(Config const& c) {
    if constexpr (requires { c.advance_on_unreadable_seqnum; }) {
        return c.advance_on_unreadable_seqnum;
    } else {
        return std::nullopt;
    }
}

struct Unreadable {
    std::string_view seq;
    std::string_view reason;  // 373
    std::string_view text;    // 58
};
constexpr Unreadable kUnreadables[] = {
    {"", "4", kEmptyText},    {"X", "6", kFormatText},   {"-5", "6", kFormatText},
    {"+5", "6", kFormatText}, {"1.0", "6", kFormatText},
};

// PossDupFlag(43)=Y and an OrigSendingTime(122) that passes stage 1.
std::string copy_fields(rg::Scene const& s) {
    return "43=Y\x01"
           "122=" +
           s.sending_time() + "\x01";
}

bool prepare_fix44(rg::Scene& s) { return open_stock(s, kFix44); }

// A gap open at NextNumIn, past its deadline.
bool past_gap_deadline(rg::Scene& s) {
    (void)s.feed(frame109(s, "0", std::to_string(s.next_in() + rg::kGapWidth)));
    if (!s.resend_outstanding()) return false;
    s.pass(rg::kGapBound);
    return s.state() == fsm_state::Active;
}

// fixpp's TestRequest is unanswered.
bool prepare_test_request_pending(rg::Scene& s) {
    if (!s.open_to_active()) return false;
    // Staging (ci/mock-clock-staging-sweep.sh): KIND D, the TestRequest's instant is computed from
    // the last inbound frame; the loop steps until it is pending, and its cap makes the setup fail.
    for (int i = 0; i < 20 && !s.test_request_pending(); ++i) s.pass(rg::kHeartBtInt);
    return s.test_request_pending() && s.state() == fsm_state::Active;
}

// Opens a wait armed from Active with a frame at NextNumIn whose 52 is stale.
bool arm_wait(rg::Scene& s) {
    auto const mark = s.sent.size();
    (void)s.feed(frame109(s, "0", std::to_string(s.next_in()), {}, Header{.stamped = kStale}));
    return s.count("5", mark) == 1U && session_test_access::ending_wait_phase(*s.session) ==
                                           session_test_access::ending_phase::armed;
}

// A frame with an unreadable 34 at an Active session, and the check whose Reject answers it.
struct Refused {
    std::string_view name;
    bool validate;
    std::vector<std::byte> (*make)(rg::Scene const& s, seqnum_t next_in);
    std::string_view tag;     // 371
    std::string_view reason;  // 373
    bool ends = false;        // 108's Logout follows the Reject
    bool identity = false;    // step 7: absorbed while fixpp's own Logout is on the wire
};
constexpr Refused kRefused[] = {
    {"Unreadable", false, [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", "X"); }, "34",
     "6"},
    {"UnreadableEmpty", false,
     [](rg::Scene const& s, seqnum_t) { return frame109(s, "D", "", kOrder); }, "34", "4"},
    {"UnreadableNegative_Validating", true,
     [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", "-5"); }, "34", "6"},
    {"GateNotANumber", true, [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", "X"); },
     "34", "6"},
    {"GateRequiredField", true,
     [](rg::Scene const& s, seqnum_t) { return frame109(s, "D", "-5", rg::kSideAndTime); }, "11",
     "1"},
    {"EmptyOtherField", false,
     [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", "X", "112=\x01"); }, "112", "4"},
    {"No49", false,
     [](rg::Scene const& s, seqnum_t) {
         return frame109(s, "0", "X", {}, Header{.has_49 = false});
     },
     "49", "1"},
    {"StaleSendingTime", false,
     [](rg::Scene const& s, seqnum_t) {
         return frame109(s, "0", "X", {}, Header{.stamped = kStale});
     },
     "52", "10", true},
    {"WrongTargetCompId", false,
     [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", "X", {}, Header{.target = "XX"}); },
     "56", "9", true, true},
};

// Reads the answer to such a frame: the Reject, with 45=0, and 108's Logout where it follows.
void expect_refusal(Ending const& e, Refused const& r) {
    rg::Scene& s = *e.g.s;
    std::string want = "35=3/34=" + std::to_string(e.out);
    if (r.ends) want += " 35=5/34=" + std::to_string(e.out + 1);
    ASSERT_EQ(s.written(e.mark), want);
    EXPECT_EQ(rg::field(s.sent[e.mark], 45), "0");
    EXPECT_EQ(rg::field(s.sent[e.mark], 371), r.tag);
    EXPECT_EQ(rg::field(s.sent[e.mark], 373), r.reason);
    EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
}

}  // namespace

// [RED-first without a validator, and for -5 with one; control for the others] C-2.1. On the base
// the session ends silently.
TEST(Refusal109, SeqNumUnreadable_Reject) {
    // A NewOrderSingle's fields for FIX.4.1, which has no TransactTime(60), and for the others.
    static constexpr std::string_view kOrder41 =
        "11=ORD\x01"
        "21=1\x01"
        "55=IBM\x01"
        "54=1\x01"
        "40=1\x01"
        "38=100\x01";
    static std::string const kStockOrder = std::string{kOrder41} + "60=20240101-00:00:00.000\x01";
    auto const run = [](StockVersion const& v, bool validate, Typed const& t, Unreadable const& u) {
        SCOPED_TRACE(std::string{v.begin_string} + (validate ? ", validating, " : ", ") +
                     std::string{t.name} + ", 34=" + std::string{u.seq});
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, validate);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(open_stock(s, v) && g.store_in() == 2U) << "setup: " << s.written();
        Ending const e{g, *app};
        int const rejects = app->to_admin_count("3");
        EXPECT_TRUE(s.feed(frame109(s, t.msg_type, u.seq, t.fields)).has_value());
        EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        ASSERT_EQ(s.written(e.mark), "35=3/34=" + std::to_string(e.out));
        std::string const& reject = s.sent[e.mark];
        // FIX.4.0 and FIX.4.1 have no 371, 372 or 373 in a Reject: the Text names the tag.
        bool const old = v.begin_string == "FIX.4.1";
        EXPECT_EQ(rg::field(reject, 45), "0");
        EXPECT_EQ(rg::field(reject, 371), old ? "" : "34");
        EXPECT_EQ(rg::field(reject, 372), old ? "" : t.msg_type);
        EXPECT_EQ(rg::field(reject, 373), old ? "" : u.reason);
        EXPECT_EQ(rg::field(reject, 58), std::string{u.text} + (old ? " (34)" : ""));
        EXPECT_EQ(app->to_admin_count("3") - rejects, 1) << "toAdmin with the Reject";
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin) << "fromAdmin";
        EXPECT_EQ(app->delivered.size(), e.delivered) << "fromApp";
        EXPECT_EQ(s.session->recent_events().size(), e.events) << "a session event";
    };
    for (StockVersion const& v : kStockVersions) {
        for (bool const validate : {false, true}) {
            Typed const types[] = {
                {"Heartbeat", "0", ""},
                {"TestRequest", "1", "112=PEER-TR\x01"},
                {"NewOrderSingle", "D", v.begin_string == "FIX.4.1" ? kOrder41 : kStockOrder}};
            for (Typed const& t : types) {
                for (Unreadable const& u : kUnreadables) run(v, validate, t, u);
            }
        }
    }
}

// [RED-first] C-2.2. The persist is held: nothing is written until it returns. The message at the
// number after it is then in sequence.
TEST(Refusal109, Unreadable_AdvancePersistedBeforeReject) {
    auto const run = [](bool validate, Unreadable const& u) {
        SCOPED_TRACE((validate ? "validating, 34=" : "34=") + std::string{u.seq});
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, validate);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        auto const calls = static_cast<std::ptrdiff_t>(g.st->calls.size());
        g.st->hold_when = [](t105::store_call k, seqnum_t) {
            return k == t105::store_call::increment_inbound;
        };
        auto fut = s.feed_spawn(frame109(s, "0", u.seq));
        s.drain();
        EXPECT_EQ(g.st->parked, 1U) << "the advance is not persisted";
        EXPECT_EQ(s.sent.size(), e.mark) << "ahead of the persist: " << s.written(e.mark);
        g.st->hold_when = nullptr;
        g.st->release_all();
        s.drain();
        ASSERT_TRUE(rg::Scene::ready(fut)) << "the frame's delivery did not return";
        EXPECT_TRUE(fut.get().has_value());
        EXPECT_EQ(s.written(e.mark), "35=3/34=" + std::to_string(e.out));
        e.expect_advanced(e.out + 1);
        EXPECT_EQ(std::count(g.st->calls.begin() + calls, g.st->calls.end(),
                             t105::store_call::increment_inbound),
                  1)
            << "inbound persists";
        (void)s.feed(s.order(3));
        EXPECT_EQ(app->delivered, std::vector<std::string>{"ORD3"});
        EXPECT_EQ(g.store_in(), 4U) << "the store's NextNumIn";
    };
    for (bool const validate : {false, true}) {
        for (Unreadable const& u : kUnreadables) run(validate, u);
    }
}

// [RED-first] C-2.3, with each check's own Reject. On the base NextNumIn is kept.
TEST(Refusal109, Unreadable_OtherChecksReject_SameAdvance) {
    auto const run = [](Refused const& r) {
        SCOPED_TRACE(r.name);
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, r.validate);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(r.make(s, e.in)).has_value());
        ASSERT_NO_FATAL_FAILURE(expect_refusal(e, r));
        e.expect_advanced(e.out + (r.ends ? 2 : 1));
    };
    for (Refused const& r : kRefused) run(r);
}

// [RED-first without a validator; control for the others] C-2.4. The Reject is written and
// NextNumIn kept, so the message at it is then processed.
TEST(Refusal109, Unreadable_NeverAdvances) {
    struct Row {
        std::string_view name;
        bool validate;
        std::string_view type;
        std::string_view seq;
        std::string_view fields;
        bool copy = false;  // with copy_fields
        Header header = {};
        std::string_view tag = "34";
        std::string_view reason = "6";
    };
    constexpr std::string_view kGapFill =
        "123=Y\x01"
        "36=10\x01";
    Row const rows[] = {
        {"GapFill", false, "4", "X", kGapFill},
        {.name = "GapFill, 34 empty",
         .validate = false,
         .type = "4",
         .seq = "",
         .fields = kGapFill,
         .reason = "4"},
        {"GapFill, validating", true, "4", "-5", kGapFill},
        {"SequenceReset in Reset mode, validating", true, "4", "X", "36=10\x01"},
        {"Logon with 43=Y", false, "A", "X", kLogonFields, true},
        {"Logon with 43=Y, validating", true, "A", "-5", kLogonFields, true},
        {"Logon, validating", true, "A", "X", kLogonFields},
        {.name = "Logout without 49",
         .validate = false,
         .type = "5",
         .seq = "X",
         .fields = "",
         .header = Header{.has_49 = false},
         .tag = "49",
         .reason = "1"},
    };
    auto const run = [](Row const& r) {
        SCOPED_TRACE(r.name);
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, r.validate);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(open_stock(s, kFix44) && g.store_in() == 2U) << "setup";
        Ending const e{g, *app};
        std::string const fields =
            (r.copy ? copy_fields(s) : std::string{}) + std::string{r.fields};
        EXPECT_TRUE(s.feed(frame109(s, r.type, r.seq, fields, r.header)).has_value());
        ASSERT_EQ(s.written(e.mark), "35=3/34=" + std::to_string(e.out));
        EXPECT_EQ(rg::field(s.sent[e.mark], 45), "0");
        EXPECT_EQ(rg::field(s.sent[e.mark], 371), r.tag);
        EXPECT_EQ(rg::field(s.sent[e.mark], 373), r.reason);
        EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        e.expect_kept(e.out + 1);
        (void)s.feed(frame109(s, "0", "2"));
        EXPECT_EQ(g.store_in(), 3U) << "the store's NextNumIn after the message at it";
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin + 1) << "fromAdmin with it";
    };
    for (Row const& r : rows) run(r);
}

// [RED-first without a validator, and for -5 with one; control for the others] C-2.5. NextNumIn is
// kept whichever check Rejects the frame, and the next message opens a gap.
TEST(Refusal109, SwitchOff_KeepsNumber) {
    auto const run = [](Refused const& r, bool gap) {
        SCOPED_TRACE(std::string{r.name} + (gap ? ", a gap open and 43=Y" : ""));
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, r.validate);
        rg::Scene& s = *g.s;
        set_switch(s.cfg, false);
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        if (gap) {
            (void)s.feed(s.order(2 + rg::kGapWidth));
            ASSERT_TRUE(s.resend_outstanding()) << "setup: no gap: " << s.written();
        }
        Ending const e{g, *app};
        EXPECT_TRUE(
            s.feed(gap ? frame109(s, "0", "X", copy_fields(s)) : r.make(s, e.in)).has_value());
        ASSERT_NO_FATAL_FAILURE(expect_refusal(e, r));
        e.expect_kept(e.out + (r.ends ? 2 : 1));
        if (r.ends || gap) return;
        auto const mark = s.sent.size();
        (void)s.feed(s.order(3));
        ASSERT_EQ(s.count("2", mark), 1U) << "no ResendRequest: " << s.written(mark);
        EXPECT_EQ(rg::field(s.of_type("2", mark).front(), 7), "2");
        EXPECT_TRUE(app->delivered.empty()) << "fromApp";
    };
    for (Refused const& r : kRefused) run(r, false);
    run(kRefused[0], true);
}

// [RED-first] C-2.6, at each step that has the deadline call. On the base a frame that will advance
// draws that deadline's Logout, or a silent end.
TEST(Refusal109, Unreadable_AtGapDeadline) {
    struct Row {
        std::string_view name;
        bool validate;
        std::string_view seq;
        std::string_view fields;
        Header header;
        std::string_view tag;
        std::string_view reason;
    };
    Row const rows[] = {
        {"5a", true, "X", "", {}, "34", "6"},
        {"5b", false, "X", "112=\x01", {}, "112", "4"},
        {"5c", false, "X", "", Header{.has_49 = false}, "49", "1"},
        {"10a-ii", false, "X", "", {}, "34", "6"},
        {"10a-ii, empty", false, "", "", {}, "34", "4"},
        {"10a-ii, validating", true, "-5", "", {}, "34", "6"},
    };
    auto const run = [](Row const& r, bool advance, bool copy) {
        SCOPED_TRACE(std::string{r.name} + (advance ? "" : ", the switch off") +
                     (copy ? ", 43=Y" : ""));
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, r.validate);
        rg::Scene& s = *g.s;
        set_switch(s.cfg, advance);
        ASSERT_TRUE(open_stock(s, kFix44) && past_gap_deadline(s) && g.store_in() == 2U)
            << "setup: " << s.written();
        Ending const e{g, *app};
        std::string const fields = (copy ? copy_fields(s) : std::string{}) + std::string{r.fields};
        EXPECT_TRUE(s.feed(frame109(s, "0", r.seq, fields, r.header)).has_value());
        if (!advance || !copy) {
            ASSERT_NO_FATAL_FAILURE(e.expect_one_logout(kDeadlineText));
            fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the deadline's Logout");
            return;
        }
        ASSERT_NO_FATAL_FAILURE(
            expect_refusal(e, Refused{r.name, r.validate, nullptr, r.tag, r.reason}));
        e.expect_advanced(e.out + 1);
    };
    for (Row const& r : rows) {
        run(r, true, true);
        run(r, true, false);
        run(r, false, true);
    }
}

// C-2.6, the other side: these answers stay past the resend gap deadline. A Logout with an unusable
// 34 and no 49 is Rejected before that 34 is looked at, so the deadline's Logout takes its place,
// with no wait.
TEST(Refusal109, PastTheGapDeadline_OtherAnswersStay) {
    struct Row {
        std::string_view name;
        std::string_view type;
        std::optional<std::string_view> seq;
        Header header;
        std::string_view text;
        bool advances = false;  // one is added to NextNumIn with the Logout
    };
    Row const rows[] = {
        {"34 absent", "0", std::nullopt, {}, kAbsentText},
        {"a wrong BeginString", "0", "1", Header{.begin_string = "FIX.4.9"},
         "Incorrect BeginString: received FIX.4.9, expected FIX.4.2", true},
        {"a Logout, 34=X", "5", "X", {}, kUnreadableText},
        {"a Logout, 34=X, no 49", "5", "X", Header{.has_49 = false}, kDeadlineText},
    };
    for (Row const& r : rows) {
        SCOPED_TRACE(r.name);
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g) && past_gap_deadline(s)) << "setup: " << s.written();
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(frame109(s, r.type, r.seq, {}, r.header)).has_value());
        EXPECT_EQ(s.state(), r.type == "5" ? fsm_state::Disconnected : fsm_state::Active)
            << rg::state_name(s.state());
        ASSERT_NO_FATAL_FAILURE(e.expect_one_logout(r.text, r.advances));
    }
    {
        SCOPED_TRACE("a header fault after a 34 below NextNumIn");
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g) && past_gap_deadline(s)) << "setup: " << s.written();
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(frame109(s, "0", "1", "9x9=1\x01")).has_value());
        EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        ASSERT_EQ(s.written(e.mark), "35=3/34=" + std::to_string(e.out));
        EXPECT_EQ(rg::field(s.sent[e.mark], 45), "1");
        e.expect_kept(e.out + 1);
    }
    for (Refused const& r : kRefused) {
        if (!r.ends) continue;
        SCOPED_TRACE(r.name);
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, r.validate);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g) && past_gap_deadline(s)) << "setup: " << s.written();
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(r.make(s, e.in)).has_value());
        ASSERT_NO_FATAL_FAILURE(expect_refusal(e, r));
        EXPECT_NE(rg::field(s.sent[e.mark + 1], 58), kDeadlineText);
        e.expect_kept(e.out + 2);
    }
}

// [RED-first] C-2.6. The frame's 35 repeats with another value, so its refusal names the first 34;
// both 34s are given. On the base the deadline judges the last one.
TEST(Refusal109, TwoSeqNums_DeadlineAndConsumeAgree) {
    auto const run = [](std::string_view first, std::string_view last, bool advances) {
        SCOPED_TRACE("34=" + std::string{first} + ", then 34=" + std::string{last});
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, true);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g) && past_gap_deadline(s)) << "setup: " << s.written();
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(frame109(s, "0", first,
                                    "35=D\x01"
                                    "34=" +
                                        std::string{last} + "\x01"))
                        .has_value());
        if (!advances) {
            ASSERT_NO_FATAL_FAILURE(e.expect_one_logout(kDeadlineText));
            return;
        }
        ASSERT_EQ(s.written(e.mark), "35=3/34=" + std::to_string(e.out));
        EXPECT_EQ(rg::field(s.sent[e.mark], 45), first);
        EXPECT_EQ(rg::field(s.sent[e.mark], 371), "35");
        EXPECT_EQ(rg::field(s.sent[e.mark], 372), "0");
        e.expect_advanced(e.out + 1);
    };
    run("X", "2", false);
    run("2", "X", true);
}

// [RED-first] C-2.7, a failed persist: Disconnected, no Reject and no Logout, the store's error.
// The live number has moved, the stored one has not.
TEST(Refusal109, Unreadable_PersistFails) {
    namespace ts = fixpp::test_support;
    auto const run = [](Refused const& r, fixpp::core::error want) {
        bool const cancelled = want == fixpp::core::error::store_cancelled;
        SCOPED_TRACE(std::string{r.name} + (cancelled ? ", cancelled" : ", an I/O failure"));
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, r.validate);
        rg::Scene& s = *g.s;
        auto const factory = std::make_shared<ts::RecordingStoreFactory>(
            std::make_shared<t105::GateStoreFactory>(g.st));
        s.cfg.store_factory = factory;
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        factory->log->arm();
        factory->log->fail_code = want;
        factory->log->fail_in = [](ts::StoreCall const& c) {
            return c.op == ts::store_op::next_seqnum && c.increment &&
                   c.dir == fixpp::session::direction_t::inbound;
        };
        auto const got = s.feed(r.make(s, e.in));
        ASSERT_FALSE(got.has_value());
        EXPECT_EQ(got.error(), want);
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        EXPECT_EQ(s.next_in(), e.in + 1) << "NextNumIn";
        EXPECT_EQ(g.store_in(), e.in) << "the store's NextNumIn";
        EXPECT_EQ(g.store_out(), e.out) << "the store's NextNumOut";
    };
    for (Refused const& r : kRefused) {
        run(r, fixpp::core::error::store_io_failure);
        run(r, fixpp::core::error::store_cancelled);
    }
}

// [RED-first] C-2.7, NextNumIn at its maximum: Disconnected, nothing written. The CompID check
// returns success, as 108 has it. On the base the frame is Rejected, or ends the session with
// success.
TEST(Refusal109, Unreadable_AtMaximum) {
    auto const run = [](Refused const& r) {
        SCOPED_TRACE(r.name);
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, r.validate);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        auto& mgr = session_test_access::seqnum_mgr(*s.session);
        fixpp::session::seqnum_manager_test_access::set_counters(mgr, kMaxSeqNum,
                                                                 mgr.peek_outbound());
        Ending const e{g, *app};
        auto const got = s.feed(r.make(s, e.in));
        EXPECT_EQ(got.has_value(), r.identity);
        if (!got) {
            EXPECT_EQ(got.error(), fixpp::core::error::store_seqnum_overflow);
        }
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        EXPECT_EQ(s.next_in(), kMaxSeqNum) << "NextNumIn";
        EXPECT_EQ(g.store_in(), 2U) << "the store's NextNumIn";
    };
    for (Refused const& r : kRefused) run(r);
}

// [RED-first] C-2.7, a close() begun while the persist is held: the advance stands in both runs.
// A terminal one has recorded Disconnected when the persist returns, so no Reject is written; a
// graceful one is in its flush and has not started its Logout, so the Reject goes out ahead of it.
TEST(Refusal109, Unreadable_HeldPersist_CloseBegins) {
    {
        SCOPED_TRACE("close(terminal)");
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        bool released_on_logout = false;
        app->on_logout = [&] {
            released_on_logout = true;
            g.st->release_all();
        };
        g.st->hold_when = [](t105::store_call k, seqnum_t) {
            return k == t105::store_call::increment_inbound;
        };
        auto fut = s.feed_spawn(frame109(s, "0", "X"));
        s.drain();
        EXPECT_EQ(g.st->parked, 1U) << "setup: the persist was not held";
        g.st->hold_when = nullptr;
        auto close_fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                        s.session->close(fixpp::session::close_mode::terminal),
                                        asio::use_future);
        EXPECT_TRUE(
            s.pump_until([&] { return rg::Scene::ready(close_fut) && rg::Scene::ready(fut); }));
        app->on_logout = nullptr;
        EXPECT_TRUE(released_on_logout) << "setup: not released on the Disconnected edge";
        EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        EXPECT_EQ(s.next_in(), e.in + 1) << "NextNumIn";
        EXPECT_EQ(g.store_in(), e.in + 1) << "the store's NextNumIn";
        EXPECT_EQ(g.store_out(), e.out) << "the store's NextNumOut";
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
    }
    {
        SCOPED_TRACE("close(graceful)");
        FlushHeld c;
        rg::Scene& s = c.s;
        ASSERT_TRUE(s.open_to_active() && s.next_in() == 2U && c.store_in() == 2U) << "setup";
        auto const mark = s.sent.size();
        seqnum_t const out = c.store_out();
        c.hold_persist = true;
        auto fut = s.feed_spawn(frame109(s, "0", "X"));
        EXPECT_TRUE(
            s.pump_until([&] { return c.store_in() == 3U; }, std::chrono::milliseconds{500}))
            << "setup: no persist";
        c.hold_persist = false;
        EXPECT_TRUE(c.begin_close()) << "setup: close() was not held in its flush";
        EXPECT_FALSE(rg::Scene::ready(fut)) << "setup: the persist was not held";
        EXPECT_EQ(s.sent.size(), mark) << "ahead of the persist: " << s.written(mark);
        c.persist_released = true;
        EXPECT_TRUE(s.pump_until([&] { return rg::Scene::ready(fut); }));
        EXPECT_FALSE(c.factory->log->hold_timed_out) << "setup: the persist's hold expired";
        EXPECT_EQ(s.written(mark), "35=3/34=" + std::to_string(out));
        EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        EXPECT_EQ(s.next_in(), 3U) << "NextNumIn";
        EXPECT_EQ(c.store_in(), 3U) << "the store's NextNumIn";
        EXPECT_FALSE(c.factory->log->flush_hold_timed_out) << "setup: the flush's hold expired";
        c.released = true;
        EXPECT_TRUE(s.pump_until([&] { return s.state() == fsm_state::LogoutSent; }))
            << rg::state_name(s.state());
        EXPECT_TRUE(c.feed(frame109(s, "5", "3")));
        EXPECT_TRUE(s.pump_until([&] { return rg::Scene::ready(c.close_fut); }))
            << "close() did not return";
        EXPECT_EQ(s.written(mark),
                  "35=3/34=" + std::to_string(out) + " 35=5/34=" + std::to_string(out + 1));
    }
}

// [RED-first for the steps with a Reject; control for the CompID check] C-2.8. While fixpp's own
// Logout is on the wire no Reject is written and the advance stands; the CompID check absorbs the
// frame. On the base NextNumIn is kept.
TEST(Refusal109, Unreadable_OwnLogoutOnWire) {
    auto const armed_wait = [](Refused const& r) {
        SCOPED_TRACE(std::string{r.name} + ", an armed wait");
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, r.validate);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g) && arm_wait(s)) << "setup: " << s.written();
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(r.make(s, e.in)).has_value());
        EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        e.expect_numbers(r.identity ? e.in : e.in + 1, e.out);
        fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the open wait");
    };
    for (Refused const& r : kRefused) {
        armed_wait(r);
        SCOPED_TRACE(std::string{r.name} + ", close()'s phase 1");
        CloseHeld c{kCloseGrace, r.validate};
        ASSERT_TRUE(prepare_active(*c.g.s)) << "setup";
        ASSERT_NO_FATAL_FAILURE(
            feed_then_release(c, CloseFrame{r.name, prepare_active, r.make, !r.identity, ""}));
    }
}

namespace {

// An acceptor left in LogonReceived, NextNumIn 2; its arm has not persisted the Logon's advance. An
// inbound frame meets that state only while a close() or a stop is under way: the reply Logon's
// toAdmin sets the engine-stop flag, as Engine::stop() does, so the Logon's arm returns without
// recording Active.
bool logon_received(GateScene const& g, App109& app) {
    rg::Scene& s = *g.s;
    app.stop_on_logon_reply = s.session.get();
    bool const active = s.open_to_active();
    app.stop_on_logon_reply = nullptr;
    return !active && s.state() == fsm_state::LogonReceived && s.next_in() == 2U;
}
GateScene logon_received_scene(std::shared_ptr<App109> const& app, bool validate, bool redeliver) {
    return GateScene{rg::Options{.role = fixpp::session::session_role::acceptor,
                                 .validate = validate,
                                 .redeliver_poss_dup = redeliver,
                                 .app = app}};
}

}  // namespace

// [RED-first without a validator, and for -5 with one] C-2.10: an unreadable 34 is Rejected and
// NextNumIn kept. The other frames are controls: they are answered as on the base.
TEST(Refusal109, LogonReceived_OnlyTheUnreadableReject) {
    auto const unreadable = [](bool validate, Unreadable const& u) {
        SCOPED_TRACE((validate ? "validating, 34=" : "34=") + std::string{u.seq});
        auto app = std::make_shared<App109>();
        GateScene g = logon_received_scene(app, validate, false);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(logon_received(g, *app)) << "setup: " << rg::state_name(s.state());
        Ending const e{g, *app};
        seqnum_t const in = g.store_in();
        EXPECT_TRUE(s.feed(frame109(s, "0", u.seq)).has_value());
        EXPECT_EQ(s.state(), fsm_state::LogonReceived) << rg::state_name(s.state());
        ASSERT_EQ(s.written(e.mark), "35=3/34=" + std::to_string(e.out));
        EXPECT_EQ(rg::field(s.sent[e.mark], 45), "0");
        EXPECT_EQ(rg::field(s.sent[e.mark], 371), "34");
        EXPECT_EQ(rg::field(s.sent[e.mark], 373), u.reason);
        EXPECT_EQ(s.next_in(), e.in) << "NextNumIn";
        EXPECT_EQ(g.store_in(), in) << "the store's NextNumIn";
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin) << "fromAdmin";
    };
    for (bool const validate : {false, true}) {
        for (Unreadable const& u : kUnreadables) unreadable(validate, u);
    }

    struct Control {
        std::string_view name;
        std::string_view type;
        std::optional<std::string_view> seq;
        std::string_view fields;
        bool copy;       // with copy_fields
        bool ends;       // Disconnected, nothing written
        bool delivered;  // fromApp has it
        bool consumed;
    };
    Control const controls[] = {
        {"34 absent", "0", std::nullopt, "", false, true, false, false},
        {"34=0", "0", "0", "", false, true, false, false},
        {"34=0 with 43=Y", "0", "0", "", true, true, false, false},
        {"34 overflowing", "0", "4294967296", "", false, true, false, false},
        {"a Logout, 34=X", "5", "X", "", false, true, false, false},
        {"a faulted Logon", "A", "2", "9x9=1\x01", false, true, false, false},
        {"a second Logon", "A", "2", kLogonFields, false, false, false, true},
        {"a second Logon with 43=Y below NextNumIn", "A", "1", kLogonFields, true, false, true,
         false},
    };
    auto const control = [](Control const& c) {
        SCOPED_TRACE(c.name);
        auto app = std::make_shared<App109>();
        GateScene g = logon_received_scene(app, false, true);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(logon_received(g, *app)) << "setup: " << rg::state_name(s.state());
        Ending const e{g, *app};
        seqnum_t const in = g.store_in();
        std::string const fields =
            (c.copy ? copy_fields(s) : std::string{}) + std::string{c.fields};
        EXPECT_TRUE(s.feed(frame109(s, c.type, c.seq, fields)).has_value());
        EXPECT_EQ(s.state(), c.ends ? fsm_state::Disconnected : fsm_state::LogonReceived)
            << rg::state_name(s.state());
        EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        EXPECT_EQ(app->delivered.size() - e.delivered, c.delivered ? 1U : 0U) << "fromApp";
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin) << "fromAdmin";
        EXPECT_EQ(s.next_in(), c.consumed ? e.in + 1 : e.in) << "NextNumIn";
        EXPECT_EQ(g.store_in(), c.consumed ? in + 1 : in) << "the store's NextNumIn";
    };
    for (Control const& c : controls) control(c);

    // And a Reset-mode SequenceReset without a 34, which is applied.
    auto app = std::make_shared<App109>();
    GateScene g = logon_received_scene(app, false, false);
    rg::Scene& s = *g.s;
    ASSERT_TRUE(logon_received(g, *app)) << "setup: " << rg::state_name(s.state());
    Ending const e{g, *app};
    EXPECT_TRUE(s.feed(frame109(s, "4", std::nullopt, "36=10\x01")).has_value());
    EXPECT_EQ(s.state(), fsm_state::LogonReceived) << rg::state_name(s.state());
    EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
    EXPECT_EQ(s.next_in(), 10U) << "NextNumIn";
    EXPECT_EQ(app->from_admin_types.size(), e.from_admin + 1) << "fromAdmin";
}

namespace {

// The switch load_toml_config gives the bundle's session; nullopt, with the diagnostics, when the
// load is refused or SessionConfig has no such member.
std::optional<bool> loaded_switch(toml106::Parts const& p) {
    auto const r = toml106::load_text(toml106::bundle(p));
    if (!r.has_value() || r->sessions.empty()) {
        ADD_FAILURE() << "the bundle was refused:" << toml106::seen(r);
        return std::nullopt;
    }
    return switch_of(r->sessions[0].config);
}

}  // namespace

// [RED-first] C-8.1. On the base the key is refused as unknown.
TEST(Refusal109, Switch_TomlKey) {
    using Read = std::optional<bool>;
    std::string const key = "advance_on_unreadable_seqnum = ";
    EXPECT_EQ(switch_of(fixpp::session::SessionConfig{}), Read{true}) << "the default";
    EXPECT_EQ(loaded_switch({}), Read{true}) << "absent";
    EXPECT_EQ(loaded_switch(toml106::in_session(key + "false")), Read{false}) << "set to false";
    EXPECT_EQ(loaded_switch(toml106::in_session(key + "true")), Read{true}) << "set to true";
    EXPECT_EQ(loaded_switch(toml106::in_defaults(key + "false")), Read{false}) << "inherited";
    toml106::Parts own = toml106::in_defaults(key + "false");
    own.session = key + "true";
    EXPECT_EQ(loaded_switch(own), Read{true}) << "the session's own key over [default]'s";
    // A value that is not a boolean is ignored and leaves the default, [default]'s boolean too.
    EXPECT_EQ(loaded_switch(toml106::in_session(key + "0")), Read{true}) << "an integer";
    EXPECT_EQ(loaded_switch(toml106::in_session(key + "\"false\"")), Read{true}) << "a string";
    own.session = key + "\"true\"";
    EXPECT_EQ(loaded_switch(own), Read{true}) << "a string over [default]'s false";
    // The near miss is refused, so the loads above were not accepted for want of a check.
    auto const misspelt = toml106::load_text(
        toml106::bundle(toml106::in_session("advance_on_unreadable_seqnums = false")));
    EXPECT_FALSE(misspelt.has_value()) << "a misspelt key was accepted";
}

// ── Contract C-3: when the default advances (FR-017) ───────────────────────────────────────────
//
// Each cell plays a trace of the peer's frames into an Active session on a persistent store and
// reads NextNumIn after every one, live and stored. The rule is data-model E-7's; research D3 has
// the traces. A trace is words "<frame>:<NextNumIn after it>":
//   n<q>      a new NewOrderSingle at q, ClOrdID(11) "ORD<q>"
//   r<q>      the same resent: 43=Y and a 122
//   nF<q>><m> a GapFill at q with NewSeqNo(36) m, without 43=Y; rF<q>><m> with it
//   Q<m>      a Reset-mode SequenceReset at NextNumIn with NewSeqNo(36) m
//   A<q>      a second Logon at q
// and, after the number: U the frame's 34 is X; G its third field is not 35, so it is disregarded;
// X it has an empty Text(58), so another check Rejects it with its 34 read; Z a header fault after
// its 34 and before any 43; B another BeginString; T two 34s, X then the number, and two 35s, so
// that its refusal names the first; N its 34 is 0 and it has no 56; O its 34 is 4294967296, which
// counts as NextNumIn + 1, the q given.

namespace {

// A NewOrderSingle's fields that both the dictionaries of these sessions accept.
std::string trace_order(seqnum_t seq) {
    return "11=ORD" + std::to_string(seq) +
           "\x01"
           "21=1\x01"
           "55=IBM\x01"
           "54=1\x01"
           "60=20240101-00:00:00.000\x01"
           "40=1\x01"
           "38=100\x01";
}

struct TraceFrame {
    std::vector<std::byte> bytes;
    bool jumps = false;     // a SequenceReset: NextNumIn can move further than the stored number
    bool gap_fill = false;  // a GapFill: at NextNumIn it is consumed as well
};

TraceFrame trace_frame(rg::Scene const& s, std::string const& word) {
    std::size_t at = 0;
    char const kind = word[at++];
    bool const gap_fill = word[at] == 'F';
    if (gap_fill) ++at;
    auto const number = [&] {
        seqnum_t n = 0;
        while (at < word.size() && word[at] >= '0' && word[at] <= '9') {
            n = n * 10 + static_cast<seqnum_t>(word[at++] - '0');
        }
        return n;
    };
    seqnum_t const first = number();
    std::string const seq = std::to_string(first);
    if (kind == 'Q') {
        return {frame109(s, "4", std::to_string(s.next_in()), "36=" + seq + "\x01"), true, false};
    }
    if (kind == 'A') return {frame109(s, "A", seq, kLogonFields)};
    std::string const copy = kind == 'r' ? copy_fields(s) : std::string{};
    if (gap_fill) {
        ++at;  // '>'
        std::string const fields = copy + "123=Y\x01" + "36=" + std::to_string(number()) + "\x01";
        bool const unreadable = at < word.size();
        return {frame109(s, "4", unreadable ? "X" : seq, fields), !unreadable, true};
    }
    std::string const order = trace_order(first);
    switch (at < word.size() ? word[at] : '.') {
        case 'U':
            return {frame109(s, "D", "X", copy + order)};
        case 'G':
            return {framed(s.cfg.begin_string,
                           "34=" + seq + "\x01" + "35=D\x01" + "49=TW\x01" + copy + order)};
        case 'X':
            return {frame109(s, "D", seq, copy + order + "58=\x01")};
        case 'Z':
            return {frame109(s, "D", seq, "9x9=1\x01" + copy + order)};
        case 'B':
            return {frame109(s, "D", seq, copy + order, Header{.begin_string = "FIX.4.9"})};
        case 'T':
            return {frame109(s, "D", "X",
                             "35=0\x01"
                             "34=" +
                                 seq + "\x01" + copy + order)};
        case 'N':
            return {frame109(s, "D", "0", copy + order, Header{.has_56 = false})};
        case 'O':
            return {frame109(s, "D", "4294967296", copy + order)};
        default:
            return {frame109(s, "D", seq, copy + order)};
    }
}

// Plays the trace. Every frame returns success and leaves the session Active. The stored number
// moves as the live one does, but for a SequenceReset's jump, of which a GapFill stores one
// (L-029-1).
void play(rg::Scene& s, fixpp::session::MemoryStore& store, std::string_view trace) {
    std::istringstream words{std::string{trace}};
    std::string so_far;
    for (std::string word; words >> word;) {
        so_far += (so_far.empty() ? "" : " ") + word;
        SCOPED_TRACE(so_far);
        auto const colon = word.find(':');
        auto const want = static_cast<seqnum_t>(std::stoul(word.substr(colon + 1)));
        TraceFrame f = trace_frame(s, word.substr(0, colon));
        seqnum_t const live = s.next_in();
        seqnum_t const in_store = stored(store, fixpp::session::direction_t::inbound);
        ASSERT_TRUE(s.feed(std::move(f.bytes)).has_value());
        ASSERT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        ASSERT_EQ(s.next_in(), want) << "NextNumIn";
        seqnum_t const moved = want - live;
        seqnum_t const moved_in_store = !f.jumps ? moved : f.gap_fill && moved != 0U ? 1U : 0U;
        ASSERT_EQ(stored(store, fixpp::session::direction_t::inbound), in_store + moved_in_store)
            << "the store's NextNumIn";
    }
}

// The ClOrdID numbers fromApp was given, in order.
std::string delivered_numbers(rg::GapApp const& app) {
    std::string out;
    for (std::string const& id : app.delivered) out += (out.empty() ? "" : " ") + id.substr(3);
    return out;
}
// BeginSeqNo(7) of each ResendRequest written since mark, in order.
std::string requests_from(rg::Scene const& s, std::size_t mark) {
    std::string out;
    for (std::string const& f : s.of_type("2", mark))
        out += (out.empty() ? "" : " ") + rg::field(f, 7);
    return out;
}

// An Active session whose NextNumIn is start, live and stored, with nothing received above it.
struct TraceScene {
    std::shared_ptr<App109> app = std::make_shared<App109>();
    GateScene g;
    std::size_t mark = 0;

    explicit TraceScene(bool validate = false, bool advance = true)
        : g{rg::Options{.validate = validate,
                        .app = app,
                        .test_request_threshold = 4 * std::chrono::milliseconds{rg::kGapBound}},
            [advance](fixpp::session::SessionConfig& cfg) { set_switch(cfg, advance); }} {}

    [[nodiscard]] bool start_at(seqnum_t start) {
        rg::Scene& s = *g.s;
        if (!(s.cfg.validate_inbound_messages ? open_stock(s, kFix44) : s.open_to_active())) {
            return false;
        }
        auto& mgr = session_test_access::seqnum_mgr(*s.session);
        seqnum_t const out = mgr.peek_outbound();
        fixpp::session::seqnum_manager_test_access::set_counters(mgr, start, out);
        asio::io_context tmp;
        asio::co_spawn(
            tmp,
            [&]() -> asio::awaitable<void> {
                (void)co_await g.st->inner->reset_to(1, out);
                for (seqnum_t n = 1; n < start; ++n) {
                    (void)co_await g.st->inner->next_seqnum(fixpp::session::direction_t::inbound,
                                                            true);
                }
            },
            asio::detached);
        tmp.run();
        mark = s.sent.size();
        return s.next_in() == start && g.store_in() == start && g.store_out() == out;
    }
};

struct Trace {
    seqnum_t start;
    std::string_view frames;
    std::string_view delivered;      // the numbers that reach fromApp, in order
    std::string_view requests;       // BeginSeqNo(7) of each ResendRequest, in order
    std::string_view deadline = {};  // the number the gap deadline's Logout then names, or empty
    bool validate = false;           // on the FIX.4.4 dictionary
    bool advance = true;             // the switch
};

void run_trace(Trace const& t) {
    SCOPED_TRACE(std::string{"from "} + std::to_string(t.start) +
                 (t.validate ? ", validating" : "") + (t.advance ? "" : ", the switch off"));
    TraceScene c{t.validate, t.advance};
    rg::Scene& s = *c.g.s;
    ASSERT_TRUE(c.start_at(t.start)) << "setup: " << s.written();
    play(s, *c.g.st->inner, t.frames);
    EXPECT_EQ(delivered_numbers(*c.app), t.delivered) << "fromApp";
    EXPECT_EQ(requests_from(s, c.mark), t.requests) << "ResendRequests: " << s.written(c.mark);
    EXPECT_EQ(s.count("5", c.mark), 0U) << "a Logout: " << s.written(c.mark);
    if (t.deadline.empty() || ::testing::Test::HasFailure()) return;
    s.pass(rg::kGapBound);
    auto const at = s.sent.size();
    (void)s.feed(frame109(s, "0", std::to_string(s.next_in() + rg::kGapWidth)));
    ASSERT_EQ(s.count("5", at), 1U) << "past the deadline: " << s.written(at);
    EXPECT_EQ(rg::field(s.of_type("5", at).front(), 58),
              "ResendRequest unanswered, expecting MsgSeqNum " + std::string{t.deadline});
}

// Runs open() and feeds the peer's Logon at seq; NextNumIn must then be 1, live and stored.
bool logon_above(TraceScene& c, seqnum_t seq, std::string_view fields) {
    rg::Scene& s = *c.g.s;
    if (!opened(s)) return false;
    (void)s.feed(
        frame109(s, "A", std::to_string(seq), std::string{kLogonFields} + std::string{fields}));
    c.mark = s.sent.size();
    return s.state() == fsm_state::Active && s.next_in() == 1U && c.g.store_in() == 1U;
}

// A session with enable_next_expected_msg_seq_num that tolerated the peer's Logon at 2, its 789
// the session's next number, with NextNumIn at 1; then the trace.
void run_after_789_logon(fixpp::session::session_role role, bool validate_seq,
                         std::string_view frames, std::string_view delivered,
                         std::string_view requests) {
    bool const acceptor = role == fixpp::session::session_role::acceptor;
    SCOPED_TRACE(acceptor ? "acceptor" : "initiator");
    TraceScene c;
    rg::Scene& s = *c.g.s;
    s.cfg.role = role;
    s.cfg.enable_next_expected_msg_seq_num = true;
    s.cfg.validate_sequence_numbers = validate_seq;
    s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    ASSERT_TRUE(logon_above(c, 2, acceptor ? "789=1\x01" : "789=2\x01"))
        << "setup: " << s.written();
    play(s, *c.g.st->inner, frames);
    EXPECT_EQ(delivered_numbers(*c.app), delivered) << "fromApp";
    EXPECT_EQ(requests_from(s, c.mark), requests) << s.written(c.mark);
}
constexpr fixpp::session::session_role kBothRoles[] = {fixpp::session::session_role::acceptor,
                                                       fixpp::session::session_role::initiator};

}  // namespace

// [RED-first] C-2.9. The peer's Logout at 3 opens a gap at 2 and waits for its number to be passed.
// Two unreadable resent frames pass it: the acknowledgement is written at once, with no clock move.
TEST(Refusal109, Unreadable_WakesMark) {
    auto app = std::make_shared<App109>();
    GateScene g = ending_scene(app, false);
    rg::Scene& s = *g.s;
    ASSERT_TRUE(active_and_stored(g)) << "setup";
    (void)s.feed(s.logout(3));
    ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), kMarkPending) << "setup";
    auto const mark = s.sent.size();
    (void)s.feed(frame109(s, "0", "X", copy_fields(s)));
    EXPECT_EQ(s.next_in(), 3U) << "NextNumIn";
    EXPECT_EQ(s.count("5", mark), 0U) << "before the number is passed: " << s.written(mark);
    (void)s.feed(frame109(s, "0", "X", copy_fields(s)));
    EXPECT_EQ(s.count("3", mark), 2U) << s.written(mark);
    EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
    EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
    EXPECT_EQ(app->logouts, 1) << "onLogout";
}

// FR-005: an unreadable resent frame's advance is progress of the resend, as any other
// advance is. It restarts the gap's deadline, and it closes the gap when NextNumIn passes its end.
TEST(Refusal109, Unreadable_RestartsDeadline_ClosesGap) {
    auto const unreadable = [](rg::Scene& s) {
        seqnum_t const n = s.next_in();
        (void)s.feed(frame109(s, "0", "X", copy_fields(s)));
        return s.next_in() == n + 1 && s.state() == fsm_state::Active;
    };
    {
        SCOPED_TRACE("the deadline");
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        (void)s.feed(s.order(2 + rg::kGapWidth));
        ASSERT_TRUE(s.resend_outstanding()) << "setup: no gap: " << s.written();
        std::chrono::milliseconds const bound{rg::kGapBound};
        s.pass(bound - std::chrono::milliseconds{1});
        ASSERT_TRUE(unreadable(s)) << "setup: no advance: " << s.written();
        auto const mark = s.sent.size();
        s.pass(bound - std::chrono::milliseconds{1});
        (void)s.feed(s.order(3 + rg::kGapWidth));
        EXPECT_EQ(s.count("5", mark), 0U) << "before the restarted deadline: " << s.written(mark);
        s.pass(std::chrono::milliseconds{1});
        (void)s.feed(s.order(4 + rg::kGapWidth));
        ASSERT_EQ(s.count("5", mark), 1U) << "at the restarted deadline: " << s.written(mark);
        EXPECT_EQ(rg::field(s.of_type("5", mark).front(), 58),
                  "ResendRequest unanswered, expecting MsgSeqNum 3");
    }
    {
        SCOPED_TRACE("the gap's end");
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        (void)s.feed(s.order(4));
        ASSERT_TRUE(s.resend_outstanding()) << "setup: no gap: " << s.written();
        EXPECT_TRUE(unreadable(s));
        EXPECT_TRUE(s.resend_outstanding()) << "at NextNumIn " << s.next_in();
        EXPECT_TRUE(unreadable(s));
        EXPECT_FALSE(s.resend_outstanding()) << "at NextNumIn " << s.next_in();
    }
}

// C-3, first table. [RED-first]: on the base the unreadable frame ends the session. Read on their
// numbers alone NoResend_PossDup and Resend_Live are controls: the base keeps them too.
TEST(Refusal109AdvanceTable, NoResend_Live) { run_trace({1, "n1U:2 n2:3", "2", ""}); }

TEST(Refusal109AdvanceTable, NoResend_PossDup) {
    run_trace({1, "r1U:1", "", ""});
    // A copy nobody asked for, after a finished resend and before the next new message.
    run_trace({1, "n2:1 r1:2 r2:3 r2U:3", "1 2", "1"});
}

TEST(Refusal109AdvanceTable, Resend_Live) {
    run_trace({1, "n2:1 n3U:1 r1:2", "1", "1"});
    run_trace({1, "n2O:1 n3U:1 r1:2", "1", "1"});
}

TEST(Refusal109AdvanceTable, Resend_PossDup) { run_trace({1, "n2:1 r1U:2", "", "1"}); }

TEST(Refusal109AdvanceTable, ResentTail_TwoUnreadable_NothingLost) {
    run_trace({10,
               "n13:10 n14U:10 n15:10 n16U:10 n17:10 r10:11 r11:12 r12:13 r13:14 r14U:15 r15:16 "
               "r16U:17 r17:18",
               "10 11 12 13 15 17", "10"});
}

TEST(Refusal109AdvanceTable, TailLive_Kept) {
    run_trace({1, "n3:1 r1:2 r2:3 n4U:3 r3:4", "1 2 3", "1"});
}

TEST(Refusal109AdvanceTable, LogonAbove789) {
    for (auto const role : kBothRoles) run_after_789_logon(role, true, "n3U:1", "", "");
}

TEST(Refusal109AdvanceTable, LogonAbove789_ValidationOff_Advances) {
    for (auto const role : kBothRoles) run_after_789_logon(role, false, "n3U:2", "", "");
}

// With sequence validation off an unreadable 43=Y frame never advances, whatever was received above
// NextNumIn: the tolerated Logon at 2 would make it the next resent message with validation on.
TEST(Refusal109AdvanceTable, ValidationOff_PossDup_Kept) {
    for (auto const role : kBothRoles) run_after_789_logon(role, false, "r1U:1 n1:2", "1", "");
}

// enable_next_expected_msg_seq_num is off: the acknowledgement's 141=Y alone lets it in at 5, and
// its reset leaves NextNumIn at 1 (B-104-4).
TEST(Refusal109AdvanceTable, UnaskedResetAck_AboveOne_Kept) {
    TraceScene c;
    ASSERT_TRUE(logon_above(c, 5, "141=Y\x01")) << "setup: " << c.g.s->written();
    play(*c.g.s, *c.g.st->inner, "n6U:1");
}

// The disclosed loss: 1 vanished, and 2 uses its number. With the switch off both are asked for.
TEST(Refusal109AdvanceTable, GarbledThenUnreadable_VanishedLost) {
    run_trace({1, "n1G:1 n2U:2 n3:2", "", "2"});
    run_trace({.start = 1,
               .frames = "n1G:1 n2U:1 n3:1",
               .delivered = "",
               .requests = "1",
               .advance = false});
}

TEST(Refusal109AdvanceTable, FirstAfterResend_Advances) {
    run_trace({10, "n13:10 r10:11 r11:12 r12:13 r13:14 n14U:15 n15:16", "10 11 12 13 15", "10"});
}

TEST(Refusal109AdvanceTable, SecondGap_ResentAdvances) {
    run_trace({10, "n13:10 r10:11 r11:12 r12:13 r13:14 n14:15 n16:15 r15U:16 r16:17",
               "10 11 12 13 14 16", "10 15"});
}

TEST(Refusal109AdvanceTable, SequenceReset_ThenNew_Advances) {
    run_trace({10, "n16:10 Q20:20 n20U:21 n21:22", "21", "10"});
}

// Connection 1 ends with a gap open, an unreadable new message kept and the place lost. Each of the
// three would keep a number on connection 2.
TEST(Refusal109AdvanceTable, NextConnection_StartsClear) {
    auto const st = std::make_shared<t105::gate_store_state>();
    fixpp::test_support::t103_reconnect::Rig r;
    r.s.cfg.store_factory = std::make_shared<t105::GateStoreFactory>(st);
    r.s.session = std::make_unique<fixpp::session::Session>(r.s.engine, r.s.cfg);
    r.app->session = r.s.session.get();
    ASSERT_TRUE(r.open_to_active() && r.s.next_in() == 2U) << "setup";
    ASSERT_NO_FATAL_FAILURE(play(r.s, *st->inner, "n8:2 n9U:2 rF2>3U:2"));
    auto const reconnected = r.reconnect();
    ASSERT_TRUE(reconnected.has_value()) << static_cast<int>(reconnected.error());
    (void)r.s.feed(r.ack(1, true));
    ASSERT_EQ(r.s.state(), fsm_state::Active) << "connection 2: " << r.after_mark_text();
    ASSERT_EQ(r.s.next_in(), 2U) << "connection 2";
    play(r.s, *st->inner, "n2U:3 n4:3 r3U:4 r4:5");
    EXPECT_EQ(delivered_numbers(*r.app), "4");
}

// C-3, second table: where fixpp has lost count, NextNumIn is kept. [RED-first] but for the cells
// of a wrong BeginString: on the base each session ends at its first unreadable frame, or with a
// validator keeps the number of the frame that is counted.
TEST(Refusal109AdvanceTable, UnreadableGapFill_ThenTwoUnreadable_Kept) {
    run_trace({10, "n17:10 rF10>11U:10 r11:10 r12U:10 r13U:10 r14:10 r15:10 r16:10 r17:10", "",
               "10", "10"});
    run_trace({1, "n2:1 n3:1 rF1>2U:1 r2U:1 r3U:1", "", "1", "1"});
}

TEST(Refusal109AdvanceTable, OverlappingResends_KeptNotLost) {
    std::string const rest =
        " n17:12 r12U:12 r13:12 r14:12 r15:12 r16:12 r12U:12 r13:12 r14:12 r15:12 r16:12 r17:12";
    run_trace({10, "n16:10 rF10>12:12" + rest, "", "10 12", "12"});
    run_trace({10, "n16:10 nF10>12:12" + rest, "", "10 12", "12"});
}

TEST(Refusal109AdvanceTable, OverlapPastHighest_KeptNotLost) {
    run_trace({10,
               "n16:10 n17U:10 n18U:10 r10:11 r11:12 r12:13 r13:14 r14:15 r15:16 r16:17 r17U:18 "
               "n19:18 r18U:18 r17U:18 r18U:18 r19:18",
               "10 11 12 13 14 15 16", "10 18", "18"});
}

TEST(Refusal109AdvanceTable, GarbledInOverlap_Kept) {
    run_trace({1, "n2:1 n3G:1 r1:2 r2:3 n4:3 r3:4 r3U:4 r4:5", "1 2 3 4", "1 3"});
    // Resent 1 is faulted before its 43 was read, and consumed.
    run_trace({1, "n2:1 n3G:1 r1Z:2 r2:3 n4:3 r3:4 r3U:4 r4:5", "2 3 4", "1 3"});
}

TEST(Refusal109AdvanceTable, NewAfterKeptNew_Kept) {
    run_trace({1, "n2:1 n3G:1 n4U:1 r1:2 r2:3 r3:4 n5U:4 r4:5", "1 2 3 4", "1"});
}

TEST(Refusal109AdvanceTable, FirstAfterKeptLive_AskedFor) {
    run_trace({10,
               "n16:10 n17U:10 r10:11 r11:12 r12:13 r13:14 r14:15 r15:16 r16:17 r17:18 n18U:18 "
               "n19:18 r18:19 r19:20",
               "10 11 12 13 14 15 16 17 18 19", "10 18"});
}

TEST(Refusal109AdvanceTable, RejectedAboveN_ThenUnreadable_Kept) {
    run_trace({1, "n2X:1 n3U:1 n4:1", "", "1"});
    run_trace({1, "n2Z:1 n3U:1 n4:1", "", "1"});
    run_trace({1, "n2N:1 n3U:1 n4:1", "", "1"});
}

TEST(Refusal109AdvanceTable, RejectedResent_ThenUnreadable_Kept) {
    run_trace({1, "n3:1 r1G:1 r2X:1 r3U:1", "", "1", "1"});
    run_trace({1, "n3:1 r1G:1 r2Z:1 r3U:1", "", "1", "1"});
}

// Live 4 counts as 3: the disclosed loss of GarbledThenUnreadable_VanishedLost.
TEST(Refusal109AdvanceTable, CountedUnreadable_RestoresNoCount) {
    run_trace({1, "n2:1 n3G:1 r1:2 r2:3 n4U:4 n5:4 r3U:4 r4U:4 r5:4", "1 2", "1 4", "4"});
}

TEST(Refusal109AdvanceTable, TwoSeqNums_CountedAsUnreadable) {
    run_trace({.start = 1,
               .frames = "n2:1 n3G:1 r1:2 r2:3 n4T:4 n5:4 r3U:4 r4U:4 r5:4",
               .delivered = "1 2",
               .requests = "1 4",
               .deadline = "4",
               .validate = true});
    // What live 4's Reject names.
    TraceScene c{true};
    rg::Scene& s = *c.g.s;
    ASSERT_TRUE(c.start_at(3)) << "setup";
    (void)s.feed(trace_frame(s, "n4T").bytes);
    ASSERT_EQ(s.count("3", c.mark), 1U) << s.written(c.mark);
    EXPECT_EQ(rg::field(s.sent[c.mark], 371), "35");
    EXPECT_EQ(rg::field(s.sent[c.mark], 45), "0");
}

TEST(Refusal109AdvanceTable, ResentOpensGap_Kept) { run_trace({1, "r3:1 r4U:1", "", "1"}); }

TEST(Refusal109AdvanceTable, SequenceReset_RestoresNoCount) {
    run_trace({10, "n16:10 Q20:20 n21:20 r20U:20", "", "10 20"});
}

TEST(Refusal109AdvanceTable, LogonAbove789_ThenRequest_Kept) {
    for (auto const role : kBothRoles) {
        run_after_789_logon(role, true, "n3:1 r1:2 rF2>3:3 r1U:3 rF2>3:3 r3:4", "1 3", "1");
    }
}

TEST(Refusal109AdvanceTable, ResetBeforeTheAnswer_Kept) {
    run_trace({1, "n2:1 Q3:3 n3:4 n4G:4 n5:4 r1U:4", "3", "1 4"});
}

TEST(Refusal109AdvanceTable, LostPlace_OutlivesTheNextNew) {
    run_trace({1, "n2:1 r1:2 n3:2 r2:3 n4:3 r2:3 r3:4 r4:5 n5:6 n6G:6 n7:6 r3U:6", "1 2 3 4 5",
               "1 2 3 6"});
}

TEST(Refusal109AdvanceTable, ResentOpensGap_NewKept) { run_trace({1, "r3:1 n4U:1", "", "1"}); }

namespace {

// Plays the trace, whose last-but-one frame draws fixpp's Logout: the last one comes during the
// wait and is written no answer. NextNumIn is read, live and stored, after every frame.
void run_trace_into_a_wait(seqnum_t start, std::string_view frames, std::string_view written) {
    TraceScene c;
    rg::Scene& s = *c.g.s;
    ASSERT_TRUE(c.start_at(start)) << "setup: " << s.written();
    play(s, *c.g.st->inner, frames);
    EXPECT_EQ(s.written(c.mark), written);
    EXPECT_TRUE(c.app->delivered.empty()) << delivered_numbers(*c.app);
    fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the open wait");
}

}  // namespace

TEST(Refusal109AdvanceTable, EndingFrame_StillCounts) {
    run_trace_into_a_wait(1, "A2:1 n3U:1", "35=5/34=2");
}

// [control] The next two: on the base a frame with an unreadable 34 is absorbed by the open wait.
TEST(Refusal109AdvanceTable, WrongBeginString_StillMissing) {
    run_trace_into_a_wait(2, "n4B:3 n5U:3", "35=5/34=2");
}

TEST(Refusal109AdvanceTable, WrongBeginString_DuringAResend) {
    run_trace_into_a_wait(1, "n2:1 n3B:2 r1U:2", "35=2/34=2 35=5/34=3");
}

// The highest number received is at its maximum when an unreadable live frame is kept: it stays
// there. Wrapped to 0 it would keep a resent message's number, or advance past a vanished one.
TEST(Refusal109AdvanceTable, HighestAtMaximum_DoesNotWrap) {
    run_trace({2, "n4294967295:2 n3U:2 r2U:3 r3:4", "3", "2"});
    run_trace({2, "n4294967295:2 n3U:2 r2:3 r3:4 n4:5 n5G:5 n6U:5", "2 3 4", "2"});
}

// A number above 32 bits counts as NextNumIn + 1, below the highest seen: it does not lower it.
TEST(Refusal109AdvanceTable, OverflowDuringAGap_HighestKept) {
    run_trace({1, "n5:1 n2O:1 r1:2 r2:3 n7U:3 r3:4", "1 2 3", "1"});
}

// A readable live frame above the gap is not consumed: the unreadable one before it still counts.
TEST(Refusal109AdvanceTable, ReadableAboveAfterKeptNew_StillKept) {
    run_trace({1, "n2:1 n3U:1 n4:1 r1:2 r2:3 r3:4 r4:5 n5U:5 n6:5", "1 2 3 4", "1 5"});
}

// A live message kept without a usable number counts as the one after the highest received, or as
// NextNumIn when nothing was received above it: its unreadable copy is then the next resent one.
TEST(Refusal109AdvanceTable, KeptWithoutANumber_Counts) {
    run_trace({2, "n3:2 n4U:2 r2:3 r3:4 r4U:5", "2 3", "2"});
    run_trace({2, "n2N:2 r2U:3", "", ""});
}

// With sequence validation off a live message kept without a usable number keeps nothing after it:
// the next unreadable live one advances NextNumIn.
TEST(Refusal109AdvanceTable, KeptWithoutANumber_ValidationOff_Advances) {
    for (auto const role : kBothRoles) {
        run_after_789_logon(role, false, "n1N:1 n2U:2 n2:3", "2", "");
    }
}

// Resent 3 opens the gap, so the place is lost while the last new message was consumed. A faulted
// frame, a resent one that is not consumed and a wrong BeginString(8) each leave it lost.
TEST(Refusal109AdvanceTable, LostPlace_OutlivesEveryRow) {
    run_trace({1, "r3:1 n2Z:1 r1U:1", "", "1"});
    run_trace({1, "r3:1 r2:1 r1U:1", "", "1"});
    run_trace_into_a_wait(1, "r3:1 n2B:2 r2U:2", "35=2/34=2 35=5/34=3");
}

// The switch off and sequence validation off: nothing asks for the refused message, and a later
// one is delivered without moving NextNumIn.
TEST(Refusal109AdvanceTable, SwitchOff_ValidationOff_NothingAsked) {
    TraceScene c{/*validate=*/false, /*advance=*/false};
    rg::Scene& s = *c.g.s;
    s.cfg.validate_sequence_numbers = false;
    s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    ASSERT_TRUE(c.start_at(2)) << "setup: " << s.written();
    play(s, *c.g.st->inner, "n2U:2 n3:2");
    EXPECT_EQ(delivered_numbers(*c.app), "3");
    EXPECT_EQ(requests_from(s, c.mark), "");
}

// ── Contract C-4: a MsgSeqNum(34) above 4294967295 (FR-007) ─────────────────────────────────────
//
// fixpp cannot hold the number, so it takes the frame as the one above NextNumIn. NextNumIn is 2
// in these cells, so the frame counts as 3.

namespace {

constexpr std::string_view kOverflows[] = {"4294967296", "99999999999999999999999999"};

GateScene overflow_scene(std::shared_ptr<App109> const& app, bool validate = false,
                         bool validate_seq = true, std::uint32_t logout_timeout_ms = 2000) {
    return GateScene{
        rg::Options{.validate = validate,
                    .validate_sequence_numbers = validate_seq,
                    .app = app,
                    .logout_timeout_ms = logout_timeout_ms,
                    .test_request_threshold = 4 * std::chrono::milliseconds{rg::kGapBound}},
        [](fixpp::session::SessionConfig& cfg) { cfg.reset_on_logout = true; }};
}

// The numbers after a Logout at the peer's request: the reset, or after a veto none.
void expect_reset_unless(bool vetoed, GateScene const& g, seqnum_t in) {
    seqnum_t const want = vetoed ? in : 1U;
    EXPECT_EQ(g.s->next_in(), want) << "NextNumIn";
    EXPECT_EQ(g.store_in(), want) << "the store's NextNumIn";
}

// The last two frames written are the Logout and, after a veto, its Reject with that 45.
void expect_reply(rg::Scene const& s, std::size_t mark, seqnum_t out, bool vetoed,
                  std::string_view ref) {
    std::string const logout = "35=5/34=" + std::to_string(out);
    ASSERT_EQ(s.written(mark), vetoed ? logout + " 35=3/34=" + std::to_string(out + 1) : logout);
    if (vetoed) {
        EXPECT_EQ(rg::field(s.sent[mark + 1], 45), ref);
    }
}

}  // namespace

// [RED-first] C-4.1. With sequence validation on the frame opens a gap that message 2 closes; with
// it off the message is delivered and NextNumIn kept, as for any other number above it. On the base
// the session ends silently.
TEST(Refusal109, SeqNumOverflow_TooHigh_GapCloses) {
    auto const run = [](std::string_view seq, bool validate, bool validate_seq) {
        SCOPED_TRACE("34=" + std::string{seq} + (validate ? ", validating" : "") +
                     (validate_seq ? "" : ", sequence validation off"));
        auto app = std::make_shared<App109>();
        GateScene g = overflow_scene(app, validate, validate_seq);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        EXPECT_TRUE(s.feed(frame109(s, "D", seq, rg::Scene::order_fields(9))).has_value());
        ASSERT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        EXPECT_EQ(s.resend_outstanding(), validate_seq);
        EXPECT_EQ(s.next_in(), 2U) << "NextNumIn";
        EXPECT_EQ(g.store_in(), 2U) << "the store's NextNumIn";
        if (validate_seq) {
            ASSERT_EQ(s.written(e.mark), "35=2/34=" + std::to_string(e.out));
            EXPECT_EQ(rg::field(s.sent[e.mark], 7), "2");
            EXPECT_TRUE(app->delivered.empty());
        } else {
            EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
            EXPECT_EQ(app->delivered, std::vector<std::string>{"ORD9"});
        }
        app->delivered.clear();
        EXPECT_TRUE(s.feed(frame109(s, "D", "2", rg::Scene::order_fields(2))).has_value());
        EXPECT_EQ(app->delivered, std::vector<std::string>{"ORD2"});
        EXPECT_FALSE(s.resend_outstanding()) << "message 2 did not close the gap";
        EXPECT_EQ(s.next_in(), 3U) << "NextNumIn";
        EXPECT_EQ(g.store_in(), 3U) << "the store's NextNumIn";
    };
    for (std::string_view const seq : kOverflows) {
        for (bool const validate : {false, true}) {
            for (bool const validate_seq : {true, false}) run(seq, validate, validate_seq);
        }
    }
}

// [RED-first] data-model E-3: with NextNumIn at its maximum there is no number above it, so the
// frame ends as the message at 4294967295 does. On the base it ends the session with success.
TEST(Refusal109, SeqNumOverflow_AtMaximum) {
    for (std::string_view const seq : {std::string_view{"4294967295"}, kOverflows[0]}) {
        SCOPED_TRACE(seq);
        auto app = std::make_shared<App109>();
        GateScene g = overflow_scene(app);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        auto& mgr = session_test_access::seqnum_mgr(*s.session);
        fixpp::session::seqnum_manager_test_access::set_counters(mgr, kMaxSeqNum,
                                                                 mgr.peek_outbound());
        auto const mark = s.sent.size();
        auto const got = s.feed(frame109(s, "0", seq));
        ASSERT_FALSE(got.has_value());
        EXPECT_EQ(got.error(), fixpp::core::error::store_seqnum_overflow);
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        EXPECT_EQ(s.sent.size(), mark) << s.written(mark);
        EXPECT_EQ(s.next_in(), kMaxSeqNum) << "NextNumIn";
    }
}

// [RED-first] C-4.2: 103's too-high Logout, four runs, each with fromAdmin accepting the Logout and
// rejecting it. On the base the session ends silently.
TEST(Refusal109, SeqNumOverflow_Logout) {
    auto const pending = [](rg::Scene const& s) {
        return s.state() == fsm_state::Active &&
               session_test_access::peer_logout_phase(*s.session) == kMarkPending;
    };
    // No gap, and a gap open. The Logout counts as 3: pending at NextNumIn 3, acknowledged at 4.
    auto const number_passed = [&](bool gap, bool vetoed) {
        SCOPED_TRACE(std::string{gap ? "a gap open" : "no gap"} + (vetoed ? ", vetoed" : ""));
        auto app = std::make_shared<App109>();
        if (vetoed) app->veto_type = "5";
        GateScene g = overflow_scene(app);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        if (gap) {
            (void)s.feed(s.order(9));
            ASSERT_TRUE(s.resend_outstanding()) << "setup";
        }
        Ending const e{g, *app};
        (void)s.feed(frame109(s, "5", kOverflows[0]));
        ASSERT_TRUE(pending(s)) << s.written(e.mark);
        EXPECT_EQ(s.written(e.mark), gap ? "nothing" : "35=2/34=" + std::to_string(e.out));
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin + 1) << "fromAdmin";
        EXPECT_EQ(s.next_in(), 2U) << "NextNumIn";
        (void)s.feed(s.poss_dup_order(2));
        EXPECT_EQ(s.next_in(), 3U) << "NextNumIn";
        ASSERT_TRUE(pending(s)) << "before its number is passed: " << s.written(e.mark);
        auto const mark = s.sent.size();
        seqnum_t const out = g.store_out();
        (void)s.feed(s.poss_dup_order(3));
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        ASSERT_NO_FATAL_FAILURE(expect_reply(s, mark, out, vetoed, "3"));
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin + 1) << "a second fromAdmin";
        expect_reset_unless(vetoed, g, 4);
        EXPECT_EQ(app->logouts, 1) << "onLogout";
    };
    // The same two, acknowledged at the bound.
    auto const at_the_bound = [&](bool gap, bool vetoed) {
        SCOPED_TRACE(std::string{"the bound, "} + (gap ? "a gap open" : "no gap") +
                     (vetoed ? ", vetoed" : ""));
        auto app = std::make_shared<App109>();
        if (vetoed) app->veto_type = "5";
        GateScene g = overflow_scene(app);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        if (gap) (void)s.feed(s.order(9));
        (void)s.feed(frame109(s, "5", kOverflows[0]));
        std::chrono::milliseconds const bound{s.cfg.logout_disconnect_timeout_ms};
        s.pass(bound - std::chrono::milliseconds{1});
        ASSERT_TRUE(pending(s)) << "before the bound: " << s.written();
        auto const mark = s.sent.size();
        seqnum_t const out = g.store_out();
        s.pass(std::chrono::milliseconds{1});
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        ASSERT_NO_FATAL_FAILURE(expect_reply(s, mark, out, vetoed, "3"));
        expect_reset_unless(vetoed, g, 2);
    };
    // No mark is set, so the Reject has the parsed number: a timeout of 0, which answers at once,
    // and sequence validation off, with and without 43=Y.
    auto const at_once = [](bool timeout_zero, bool copy, bool vetoed) {
        SCOPED_TRACE(std::string{timeout_zero ? "timeout 0" : "sequence validation off"} +
                     (copy ? ", 43=Y" : "") + (vetoed ? ", vetoed" : ""));
        auto app = std::make_shared<App109>();
        if (vetoed) app->veto_type = "5";
        GateScene g = overflow_scene(app, false, timeout_zero, timeout_zero ? 0U : 2000U);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        (void)s.feed(frame109(s, "5", kOverflows[0], copy ? copy_fields(s) : std::string{}));
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        ASSERT_NO_FATAL_FAILURE(expect_reply(s, e.mark, e.out, vetoed, "0"));
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin + 1) << "fromAdmin";
        expect_reset_unless(vetoed, g, 2);
        EXPECT_EQ(app->logouts, 1) << "onLogout";
    };
    // The peer's Logout at 5 is pending and vetoed, and the gap's deadline is past: this Logout
    // draws the deadline's, which answers the one at 5, and reaches no fromAdmin.
    auto const earlier_mark = [&] {
        SCOPED_TRACE("an earlier Logout pending, vetoed");
        auto app = std::make_shared<App109>();
        app->veto_type = "5";
        GateScene g = overflow_scene(
            app, false, true,
            static_cast<std::uint32_t>(2 * std::chrono::milliseconds{rg::kGapBound}.count()));
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        (void)s.feed(s.logout(5));
        s.pass(rg::kGapBound);
        ASSERT_TRUE(pending(s)) << "setup: " << s.written();
        ASSERT_TRUE(s.resend_outstanding()) << "setup";
        Ending const e{g, *app};
        (void)s.feed(frame109(s, "5", kOverflows[0]));
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        ASSERT_NO_FATAL_FAILURE(expect_reply(s, e.mark, e.out, true, "5"));
        EXPECT_EQ(rg::field(s.sent[e.mark], 58), kDeadlineText);
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin) << "a second fromAdmin";
        expect_reset_unless(true, g, 2);
        EXPECT_EQ(app->logouts, 1) << "onLogout";
    };
    for (bool const vetoed : {false, true}) {
        for (bool const gap : {false, true}) {
            number_passed(gap, vetoed);
            at_the_bound(gap, vetoed);
        }
        at_once(true, false, vetoed);
        at_once(false, true, vetoed);
        at_once(false, false, vetoed);
    }
    earlier_mark();
}

// [control] C-4.3 and FR-007: a Logout that ends an open wait, or that answers close()'s Logout in
// LogoutSent, ends it as on the base, with no fromAdmin and no reset. The one at NextNumIn + 1 gets
// both, so neither reading is blind.
TEST(Refusal109, SeqNumOverflow_EndsWait_Unchanged) {
    auto const run = [](bool overflowing, bool logout_sent) {
        SCOPED_TRACE(std::string{overflowing ? "overflowing" : "the number above NextNumIn"} +
                     (logout_sent ? ", in LogoutSent" : ", in an armed wait"));
        auto app = std::make_shared<App109>();
        GateScene g =
            overflow_scene(app, false, true, static_cast<std::uint32_t>(kCloseGrace.count()));
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        std::future<fixpp::core::expected_t<void>> close_fut;
        if (logout_sent) {
            close_fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                       s.session->close(fixpp::session::close_mode::graceful),
                                       asio::use_future);
            ASSERT_TRUE(
                s.pump_until([&] { return s.state() == fsm_state::LogoutSent; }, kCloseGrace / 4))
                << "setup: " << rg::state_name(s.state());
            s.drain();
        } else {
            ASSERT_TRUE(arm_wait(s)) << "setup: " << s.written();
        }
        Ending const e{g, *app};
        EXPECT_TRUE(
            s.feed(frame109(s, "5",
                            overflowing ? std::string{kOverflows[0]} : std::to_string(e.in + 1)))
                .has_value());
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin + (overflowing ? 0U : 1U))
            << "fromAdmin";
        if (logout_sent) {
            // The grace is what else completes close(): the return is read well before it expires.
            ASSERT_TRUE(s.pump_until([&] { return rg::Scene::ready(close_fut); }, kCloseGrace / 4))
                << "close() did not return";
            EXPECT_TRUE(close_fut.get().has_value());
            EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        }
        expect_reset_unless(overflowing, g, e.in);
        EXPECT_EQ(app->logouts, 1) << "onLogout";
    };
    for (bool const logout_sent : {false, true}) {
        run(true, logout_sent);
        run(false, logout_sent);
    }
}

// C-4.2, "at once" while fixpp is itself ending: a Logout of fixpp's own in flight, a
// close begun whose Logout has no number yet, and a stop noted. The Logout sets no mark and waits
// for no bound: fromAdmin has it once, and the reset follows unless fromAdmin refused it. A Logout
// of fixpp's own in flight is the one Logout, with no Reject after it.
TEST(Refusal109, SeqNumOverflow_Logout_AtOnceWhileEnding) {
    auto const own_in_flight = [](bool vetoed) {
        SCOPED_TRACE(std::string{"close()'s Logout in flight"} + (vetoed ? ", vetoed" : ""));
        auto app = std::make_shared<App109>();
        if (vetoed) app->veto_type = "5";
        CloseHeld c{kCloseGrace, false, true, app};
        rg::Scene& s = *c.g.s;
        ASSERT_TRUE(active_and_stored(c.g)) << "setup";
        Ending const e{c.g, *app};
        ASSERT_TRUE(c.hold()) << "setup: close()'s Logout was not held: " << s.written(e.mark);
        auto fed = s.feed_spawn(frame109(s, "5", kOverflows[0]));
        EXPECT_TRUE(
            s.pump_until([&] { return s.state() == fsm_state::Disconnected; }, kCloseGrace / 8))
            << "at the frame the session is " << rg::state_name(s.state());
        EXPECT_EQ(s.sent.size(), e.mark) << "at the frame: " << s.written(e.mark);
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin + 1) << "fromAdmin";
        c.g.st->release_all();
        // The grace is what else completes close(): the return is read well before it can expire.
        ASSERT_TRUE(
            s.pump_until([&] { return rg::Scene::ready(fed) && c.close_ready(); }, kCloseGrace / 4))
            << "the frame or close() did not return";
        EXPECT_LT(std::chrono::steady_clock::now() - c.began, kCloseGrace)
            << "the grace may have run";
        EXPECT_TRUE(fed.get().has_value());
        EXPECT_TRUE(c.close_fut.get().has_value());
        EXPECT_EQ(s.written(e.mark), "35=5/34=" + std::to_string(e.out));
        expect_reset_unless(vetoed, c.g, e.in);
        EXPECT_EQ(app->logouts, 1) << "onLogout";
    };
    auto const close_begun = [](bool vetoed) {
        SCOPED_TRACE(std::string{"close() begun"} + (vetoed ? ", vetoed" : ""));
        FlushHeld c;
        if (vetoed) c.app->veto_type = "5";
        rg::Scene& s = c.s;
        ASSERT_TRUE(c.hold()) << "setup: close() was not held in its flush";
        auto const mark = s.sent.size();
        seqnum_t const out = c.store_out();
        auto const from_admin = c.app->from_admin_types.size();
        EXPECT_TRUE(c.feed(frame109(s, "5", kOverflows[0])));
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        EXPECT_EQ(c.app->from_admin_types.size(), from_admin + 1) << "fromAdmin";
        EXPECT_TRUE(c.release()) << "close() did not return";
        ASSERT_NO_FATAL_FAILURE(expect_reply(s, mark, out, vetoed, "0"));
        EXPECT_EQ(s.next_in(), vetoed ? 2U : 1U) << "NextNumIn";
        EXPECT_EQ(c.store_in(), vetoed ? 2U : 1U) << "the store's NextNumIn";
        EXPECT_EQ(c.app->logouts, 1) << "onLogout";
    };
    auto const stop_noted = [](bool vetoed) {
        SCOPED_TRACE(std::string{"a stop noted"} + (vetoed ? ", vetoed" : ""));
        auto app = std::make_shared<App109>();
        if (vetoed) app->veto_type = "5";
        GateScene g = overflow_scene(app);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        session_test_access::note_engine_stop(*s.session);
        (void)s.feed(frame109(s, "5", kOverflows[0]));
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        ASSERT_NO_FATAL_FAILURE(expect_reply(s, e.mark, e.out, vetoed, "0"));
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin + 1) << "fromAdmin";
        expect_reset_unless(vetoed, g, e.in);
        EXPECT_EQ(app->logouts, 1) << "onLogout";
    };
    for (bool const vetoed : {false, true}) {
        own_in_flight(vetoed);
        close_begun(vetoed);
        stop_noted(vetoed);
    }
}

// ── Contract C-6: a TestReqID(112) never sent, while a TestRequest is pending (FR-011) ─────────
//
// [RED-first] On the base each of these Heartbeats ends the session silently, before its
// ResendRequest where it opens a gap. NextNumIn is 2 unless a cell says otherwise.

namespace {

// No TestRequest of the connection had these: a foreign text, the number after the last one
// issued, and the pending one's with a leading zero.
constexpr std::string_view kUnknownIds[] = {"NOT-SENT", "TR2", "TR01"};

// An Active session with TestRequest TR1 pending and, when gap is set, a resend outstanding.
struct PendingScene {
    std::shared_ptr<App109> app = std::make_shared<App109>();
    GateScene g;

    explicit PendingScene(bool validate_seq = true)
        : g{rg::Options{.validate_sequence_numbers = validate_seq, .app = app}} {}

    [[nodiscard]] bool reach(bool gap) {
        rg::Scene& s = *g.s;
        if (!active_and_stored(g)) return false;
        if (gap) (void)s.feed(s.order(9));
        // Staging (ci/mock-clock-staging-sweep.sh): KIND D, the TestRequest's instant is computed
        // from the last inbound frame; the loop steps until it is pending, and its cap makes the
        // setup fail. The steps stay short of the gap's deadline.
        for (int i = 0; i < 9 && !s.test_request_pending(); ++i) s.pass(rg::kHeartBtInt / 5);
        return s.state() == fsm_state::Active && still_pending() && s.resend_outstanding() == gap;
    }
    [[nodiscard]] bool still_pending() const {
        return g.s->test_request_pending() && g.s->last_test_req_id() == "TR1";
    }
};

std::vector<std::byte> heartbeat_with(rg::Scene const& s, seqnum_t seq, std::string_view id) {
    return frame109(s, "0", std::to_string(seq), "112=" + std::string{id} + "\x01");
}

}  // namespace

// Consumed and stored, with fromAdmin once.
TEST(Refusal109UnknownTestReqId, InSequence_StaysPending) {
    for (std::string_view const id : kUnknownIds) {
        SCOPED_TRACE(id);
        PendingScene p;
        rg::Scene& s = *p.g.s;
        ASSERT_TRUE(p.reach(false)) << "setup: " << s.written();
        Ending const e{p.g, *p.app};
        EXPECT_TRUE(s.feed(heartbeat_with(s, 2, id)).has_value());
        EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        EXPECT_TRUE(p.still_pending());
        EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        EXPECT_EQ(s.next_in(), 3U) << "NextNumIn";
        EXPECT_EQ(p.g.store_in(), 3U) << "the store's NextNumIn";
        EXPECT_EQ(p.app->from_admin_types.size(), e.from_admin + 1) << "fromAdmin";
    }
}

// The gap's ResendRequest goes out.
TEST(Refusal109UnknownTestReqId, OpensGap_StaysPending) {
    for (std::string_view const id : kUnknownIds) {
        SCOPED_TRACE(id);
        PendingScene p;
        rg::Scene& s = *p.g.s;
        ASSERT_TRUE(p.reach(false)) << "setup: " << s.written();
        Ending const e{p.g, *p.app};
        EXPECT_TRUE(s.feed(heartbeat_with(s, 5, id)).has_value());
        EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        EXPECT_TRUE(p.still_pending());
        ASSERT_EQ(s.written(e.mark), "35=2/34=" + std::to_string(e.out));
        EXPECT_EQ(rg::field(s.sent[e.mark], 7), "2");
        EXPECT_TRUE(s.resend_outstanding());
        e.expect_kept(e.out + 1);
    }
}

TEST(Refusal109UnknownTestReqId, DuringResend_StaysPending) {
    for (std::string_view const id : kUnknownIds) {
        SCOPED_TRACE(id);
        PendingScene p;
        rg::Scene& s = *p.g.s;
        ASSERT_TRUE(p.reach(true)) << "setup: " << s.written();
        Ending const e{p.g, *p.app};
        EXPECT_TRUE(s.feed(heartbeat_with(s, 10, id)).has_value());
        EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        EXPECT_TRUE(p.still_pending());
        EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        EXPECT_TRUE(s.resend_outstanding());
        e.expect_kept(e.out);
    }
}

// Above NextNumIn and below it.
TEST(Refusal109UnknownTestReqId, ValidationOff_OutOfSequence_StaysPending) {
    for (seqnum_t const seq : {5U, 1U}) {
        for (std::string_view const id : kUnknownIds) {
            SCOPED_TRACE(std::string{id} + " at " + std::to_string(seq));
            PendingScene p{false};
            rg::Scene& s = *p.g.s;
            ASSERT_TRUE(p.reach(false)) << "setup: " << s.written();
            Ending const e{p.g, *p.app};
            EXPECT_TRUE(s.feed(heartbeat_with(s, seq, id)).has_value());
            EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
            EXPECT_TRUE(p.still_pending());
            EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
            e.expect_kept(e.out);
        }
    }
}

// The give-up names the pending TestRequest, not the 112 received.
TEST(Refusal109UnknownTestReqId, GiveUp_NamesThePendingId) {
    PendingScene p;
    rg::Scene& s = *p.g.s;
    ASSERT_TRUE(p.reach(false)) << "setup: " << s.written();
    auto const mark = s.sent.size();
    (void)s.feed(heartbeat_with(s, 2, "NOT-SENT"));
    ASSERT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
    // Staging (ci/mock-clock-staging-sweep.sh): KIND D, the give-up's instant is computed from
    // stored anchors; the loop steps until the session ends, and its cap makes the cell fail.
    for (int i = 0; i < 40 && s.state() == fsm_state::Active; ++i) s.pass(rg::kHeartBtInt / 5);
    EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
    auto const logouts = s.of_type("5", mark);
    ASSERT_EQ(logouts.size(), 1U) << s.written(mark);
    EXPECT_EQ(rg::field(logouts.front(), 58), "TestRequest unanswered, TestReqID TR1");
}

// ── Contract C-10: precedence ─────────────────────────────────────────────────────────────────
//
// A frame with two faults, in three windows: none, an armed wait, and close()'s phase 1.

namespace {

struct OrderRow {
    std::string_view name;
    bool validate;
    bool validate_seq;
    std::vector<std::byte> (*make)(rg::Scene const& s, seqnum_t next_in);
    std::string_view text = {};      // the Logout's Text at NextNumIn 2, or empty: no Logout
    std::string_view rejects = {};   // the tag the Reject names, or empty: no Reject
    std::string_view reason = "1";   // the Reject's 373
    std::string_view ref_seq = "0";  // the Reject's 45
    bool (*prepare)(rg::Scene& s) = prepare_active;  // Active at NextNumIn 2, and more
    bool consumed = false;                           // one is added to NextNumIn, in every window
    seqnum_t applied_to = 0;        // a SequenceReset applied, in every window: nothing is written
    bool pending = false;           // fixpp's TestRequest is still pending after the frame
    bool consumed_outside = false;  // one is added to NextNumIn with the Logout, in no window
};
void PrintTo(OrderRow const& r, std::ostream* os) { *os << r.name; }

std::vector<std::byte> second_logon_above(rg::Scene const& s, seqnum_t n) {
    return frame109(s, "A", std::to_string(n + 5), kLogonFields);
}
std::vector<std::byte> second_logon_above_the_gap(rg::Scene const& s, seqnum_t n) {
    return frame109(s, "A", std::to_string(n + rg::kGapWidth + 1), kLogonFields);
}
std::vector<std::byte> second_logon_unreadable(rg::Scene const& s, seqnum_t) {
    return frame109(s, "A", "X", kLogonFields);
}

constexpr OrderRow kOrderRows[] = {
    // Moved: step 4b, ahead of steps 5a to 7 and of a Reset-mode SequenceReset.
    {"SeqNumAbsent_ValidatorFault", true, true,
     [](rg::Scene const& s, seqnum_t) {
         return frame109(s, "D", std::nullopt,
                         "54=1\x01"
                         "60=20240101-00:00:00.000\x01");
     },
     kAbsentText, ""},
    {"SeqNumAbsent_EmptyValue", false, true,
     [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", std::nullopt, "112=\x01"); },
     kAbsentText, ""},
    {"SeqNumAbsent_No49", false, true,
     [](rg::Scene const& s, seqnum_t) {
         return frame109(s, "0", std::nullopt, {}, Header{.has_49 = false});
     },
     kAbsentText, ""},
    {"SeqNumAbsent_No56", false, true,
     [](rg::Scene const& s, seqnum_t) {
         return frame109(s, "0", std::nullopt, {}, Header{.has_56 = false});
     },
     kAbsentText, ""},
    {"SeqNumAbsent_StaleSendingTime", false, true,
     [](rg::Scene const& s, seqnum_t) {
         return frame109(s, "0", std::nullopt, {}, Header{.stamped = kStale});
     },
     kAbsentText, ""},
    {"SeqNumAbsent_WrongCompId", false, true,
     [](rg::Scene const& s, seqnum_t) {
         return frame109(s, "0", std::nullopt, {}, Header{.sender = "XX"});
     },
     kAbsentText, ""},
    {"SeqNumAbsent_ResetModeSequenceReset", false, true,
     [](rg::Scene const& s, seqnum_t) { return frame109(s, "4", std::nullopt, "36=10\x01"); },
     kAbsentText, ""},
    {"SeqNumAbsent_SecondLogon", false, true,
     [](rg::Scene const& s, seqnum_t) { return frame109(s, "A", std::nullopt, kLogonFields); },
     kAbsentText, ""},
    // Not moved: step 4, ahead of step 4b. 108's Logout for a wrong BeginString(8) adds one to
    // NextNumIn whatever the frame's 34.
    {.name = "WrongBeginString_SeqNumAbsent",
     .validate = false,
     .validate_seq = true,
     .make =
         [](rg::Scene const& s, seqnum_t) {
             return frame109(s, "0", std::nullopt, {}, Header{.begin_string = "FIX.4.3"});
         },
     .text = "Incorrect BeginString: received FIX.4.3, expected FIX.4.2",
     .consumed_outside = true},
    // Moved: step 2, a fault after a usable 34 in a second Logon.
    {"FaultedLogon", false, true, kFaultedLogon.make, kSecondLogonText, ""},
    // Moved: step 10a-iii, whatever validate_sequence_numbers.
    {"SeqNumZero_SequenceValidationOff", false, false,
     [](rg::Scene const& s, seqnum_t) { return frame109(s, "D", "0", kOrder); },
     "MsgSeqNum too low, expecting 2 but received 0", ""},
    // Not moved: step 5c's Reject, ahead of step 10a-i.
    {"LogoutSeqNumAbsent_No49", false, true,
     [](rg::Scene const& s, seqnum_t) {
         return frame109(s, "5", std::nullopt, {}, Header{.has_49 = false});
     },
     "", "49"},
    {"LogoutSeqNumZero_No56", false, true,
     [](rg::Scene const& s, seqnum_t) {
         return frame109(s, "5", "0", {}, Header{.has_56 = false});
     },
     "", "56"},
    {"LogoutSeqNumUnreadable_No49", true, true,
     [](rg::Scene const& s, seqnum_t) {
         return frame109(s, "5", "X", {}, Header{.has_49 = false});
     },
     "", "49"},
    // Moved: step 8b, ahead of the sequence steps and of the resend gap deadline.
    {"SecondLogon_AtNextNumIn", true, true, kSecondLogon.make, kSecondLogonText, ""},
    {"SecondLogon_AboveNextNumIn", true, true, second_logon_above, kSecondLogonText, ""},
    {.name = "SecondLogon_DuringAResend",
     .validate = true,
     .validate_seq = true,
     .make = second_logon_above_the_gap,
     .text = kSecondLogonText,
     .prepare = prepare_during_resend},
    {.name = "SecondLogon_PastTheGapDeadline",
     .validate = true,
     .validate_seq = true,
     .make = second_logon_above_the_gap,
     .text = kSecondLogonText,
     .prepare = prepare_past_gap_deadline},
    // Moved: an unreadable 34 is judged after step 8b on a session without a validator.
    {"SecondLogon_SeqNumUnreadable", false, true, second_logon_unreadable, kSecondLogonText, ""},
    // Not moved: the validate gate's Reject and step 5b's, ahead of step 8b.
    {"SecondLogon_SeqNumUnreadable_Validating", true, true, second_logon_unreadable, "", "34", "6"},
    {.name = "SecondLogon_ValidatorFault",
     .validate = true,
     .validate_seq = true,
     .make = [](rg::Scene const& s,
                seqnum_t n) { return frame109(s, "A", std::to_string(n), "98=0\x01"); },
     .rejects = "108",
     .ref_seq = "2"},
    {.name = "SecondLogon_EmptyValue",
     .validate = false,
     .validate_seq = true,
     .make =
         [](rg::Scene const& s, seqnum_t n) {
             return frame109(s, "A", std::to_string(n),
                             "98=0\x01"
                             "108=\x01");
         },
     .rejects = "108",
     .reason = "4",
     .ref_seq = "2"},
    // A second Logon that a check refuses past the resend gap deadline draws that deadline's
    // Logout, at NextNumIn too, since a refused Logon never advances it.
    {.name = "SecondLogon_SeqNumUnreadable_Validating_PastTheGapDeadline",
     .validate = true,
     .validate_seq = true,
     .make = second_logon_unreadable,
     .text = kDeadlineText,
     .prepare = prepare_past_gap_deadline},
    {.name = "SecondLogon_No49_PastTheGapDeadline",
     .validate = false,
     .validate_seq = true,
     .make =
         [](rg::Scene const& s, seqnum_t n) {
             return frame109(s, "A", std::to_string(n), kLogonFields, Header{.has_49 = false});
         },
     .text = kDeadlineText,
     .prepare = prepare_past_gap_deadline},
    // Moved: step 10a-ii, ahead of PossDup stage 1 and of the Heartbeat's TestReqID(112).
    {.name = "SeqNumUnreadable_PossDupNo122",
     .validate = false,
     .validate_seq = true,
     .make = [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", "X", "43=Y\x01"); },
     .rejects = "34",
     .reason = "6"},
    {.name = "SeqNumUnreadable_PossDupBad122",
     .validate = false,
     .validate_seq = true,
     .make =
         [](rg::Scene const& s, seqnum_t) {
             return frame109(s, "0", "",
                             "43=Y\x01"
                             "122=NOT-A-TIME\x01");
         },
     .rejects = "34",
     .reason = "4"},
    {.name = "SeqNumUnreadable_PendingTestReqId",
     .validate = false,
     .validate_seq = true,
     .make =
         [](rg::Scene const& s, seqnum_t) {
             return frame109(s, "0", "X", "112=" + rg::field(s.of_type("1").back(), 112) + "\x01");
         },
     .rejects = "34",
     .reason = "6",
     .prepare = prepare_test_request_pending,
     .consumed = true,
     .pending = true},
    // Moved: past the resend gap deadline a frame that advances is Rejected, any other draws that
    // deadline's Logout.
    {.name = "SeqNumUnreadable_PastTheGapDeadline",
     .validate = false,
     .validate_seq = true,
     .make = [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", "X"); },
     .text = kDeadlineText,
     .prepare = prepare_past_gap_deadline},
    {.name = "SeqNumUnreadable_PastTheGapDeadline_PossDup",
     .validate = false,
     .validate_seq = true,
     .make = [](rg::Scene const& s, seqnum_t) { return frame109(s, "0", "X", copy_fields(s)); },
     .rejects = "34",
     .reason = "6",
     .prepare = prepare_past_gap_deadline,
     .consumed = true},
    // Not moved: a Reset-mode SequenceReset is applied whatever its 34 (step 9), but for a
    // validating session's gate, which passes -5.
    {.name = "ResetModeSequenceReset_SeqNumEmpty",
     .validate = false,
     .validate_seq = true,
     .make = [](rg::Scene const& s, seqnum_t) { return frame109(s, "4", "", "36=10\x01"); },
     .applied_to = 10},
    {.name = "ResetModeSequenceReset_SeqNumNotANumber",
     .validate = false,
     .validate_seq = true,
     .make = [](rg::Scene const& s, seqnum_t) { return frame109(s, "4", "X", "36=10\x01"); },
     .applied_to = 10},
    {.name = "ResetModeSequenceReset_SeqNumZero",
     .validate = false,
     .validate_seq = true,
     .make = [](rg::Scene const& s, seqnum_t) { return frame109(s, "4", "0", "36=10\x01"); },
     .applied_to = 10},
    {.name = "ResetModeSequenceReset_SeqNumZero_Validating",
     .validate = true,
     .validate_seq = true,
     .make = [](rg::Scene const& s, seqnum_t) { return frame109(s, "4", "0", "36=10\x01"); },
     .prepare = prepare_fix44,
     .applied_to = 10},
    {.name = "ResetModeSequenceReset_SeqNumOverflow",
     .validate = false,
     .validate_seq = true,
     .make = [](rg::Scene const& s,
                seqnum_t) { return frame109(s, "4", "4294967296", "36=10\x01"); },
     .applied_to = 10},
    {.name = "ResetModeSequenceReset_SeqNumEmpty_Validating",
     .validate = true,
     .validate_seq = true,
     .make = [](rg::Scene const& s, seqnum_t) { return frame109(s, "4", "", "36=10\x01"); },
     .rejects = "34",
     .reason = "4",
     .prepare = prepare_fix44},
    {.name = "ResetModeSequenceReset_SeqNumNotANumber_Validating",
     .validate = true,
     .validate_seq = true,
     .make = [](rg::Scene const& s, seqnum_t) { return frame109(s, "4", "X", "36=10\x01"); },
     .rejects = "34",
     .reason = "6",
     .prepare = prepare_fix44},
    {.name = "ResetModeSequenceReset_SeqNumNegative_Validating",
     .validate = true,
     .validate_seq = true,
     .make = [](rg::Scene const& s, seqnum_t) { return frame109(s, "4", "-5", "36=10\x01"); },
     .prepare = prepare_fix44,
     .applied_to = 10},
};

class Refusal109Order : public ::testing::TestWithParam<OrderRow> {};

}  // namespace

// [RED-first for the moved rows; control for the others] On the base a moved row draws the later
// step's Reject, applies the SequenceReset, delivers the second Logon, asks for a resend, answers
// with the gap deadline's Logout, or ends silently.
TEST_P(Refusal109Order, NoWindow) {
    OrderRow const& r = GetParam();
    auto app = std::make_shared<App109>();
    GateScene g = ending_scene(app, r.validate, r.validate_seq);
    rg::Scene& s = *g.s;
    ASSERT_TRUE(r.prepare(s) && s.next_in() == 2U && g.store_in() == 2U) << "setup";
    Ending const e{g, *app};
    EXPECT_TRUE(s.feed(r.make(s, e.in)).has_value());
    if (!r.text.empty()) {
        ASSERT_NO_FATAL_FAILURE(e.expect_one_logout(r.text, r.consumed_outside));
        fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the ending's Logout");
        return;
    }
    EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
    if (r.applied_to != 0) {
        EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        EXPECT_EQ(s.next_in(), r.applied_to) << "NextNumIn";
        return;
    }
    ASSERT_EQ(s.written(e.mark), "35=3/34=" + std::to_string(e.out));
    EXPECT_EQ(rg::field(s.sent[e.mark], 45), r.ref_seq);
    EXPECT_EQ(rg::field(s.sent[e.mark], 371), r.rejects);
    EXPECT_EQ(rg::field(s.sent[e.mark], 373), r.reason);
    e.expect_numbers(r.consumed ? e.in + 1 : e.in, e.out + 1);
    EXPECT_EQ(s.test_request_pending(), r.pending) << "the pending TestRequest";
}

// While a wait armed from Active is open nothing is written for the frame, an ending is absorbed,
// a consume or a SequenceReset stands, and the wait goes on to its bound.
TEST_P(Refusal109Order, ArmedWait) {
    OrderRow const& r = GetParam();
    auto app = std::make_shared<App109>();
    GateScene g = ending_scene(app, r.validate, r.validate_seq);
    rg::Scene& s = *g.s;
    ASSERT_TRUE(r.prepare(s) && s.next_in() == 2U && g.store_in() == 2U) << "setup";
    ASSERT_TRUE(arm_wait(s)) << "setup: no wait: " << s.written();
    ASSERT_EQ(s.test_request_pending(), r.pending) << "setup";
    Ending const e{g, *app};
    EXPECT_TRUE(s.feed(r.make(s, e.in)).has_value());
    EXPECT_EQ(s.test_request_pending(), r.pending) << "the pending TestRequest";
    EXPECT_EQ(s.sent.size(), e.mark) << "the frame drew " << s.written(e.mark);
    if (r.applied_to != 0) {
        EXPECT_EQ(s.next_in(), r.applied_to) << "NextNumIn";
    } else {
        e.expect_numbers(r.consumed ? e.in + 1 : e.in, e.out);
    }
    fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the open wait");
    EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
}

// While close()'s Logout is in its store call the frame is answered as in the armed wait, and
// close() waits for the peer's Logout.
TEST_P(Refusal109Order, ClosePhase1) {
    OrderRow const& r = GetParam();
    CloseHeld c{kCloseGrace, r.validate, r.validate_seq};
    ASSERT_TRUE(r.prepare(*c.g.s)) << "setup";
    ASSERT_EQ(c.g.s->test_request_pending(), r.pending) << "setup";
    ASSERT_NO_FATAL_FAILURE(
        feed_then_release(c, CloseFrame{r.name, r.prepare, r.make, r.consumed, "", r.applied_to}));
}

INSTANTIATE_TEST_SUITE_P(Rows, Refusal109Order, ::testing::ValuesIn(kOrderRows),
                         [](auto const& info) { return std::string{info.param.name}; });

namespace {

// Active, silent until the liveness loop gives up, with the give-up's Logout held in its store
// call.
struct GiveUpHeld {
    std::shared_ptr<App109> app = std::make_shared<App109>();
    GateScene g;

    explicit GiveUpHeld(std::uint32_t logout_timeout_ms)
        : g{rg::Options{.app = app, .logout_timeout_ms = logout_timeout_ms}} {}

    [[nodiscard]] bool hold() {
        rg::Scene& s = *g.s;
        if (!s.open_to_active()) return false;
        auto const from = s.sent.size();
        // Staging (ci/mock-clock-staging-sweep.sh): KIND D, the TestRequest and give-up instants
        // are computed from stored anchors (the last inbound frame, the TestRequest's write); each
        // loop steps until its event is read, and its cap makes the setup fail.
        for (int i = 0; i < 120 && s.count("1", from) == 0U; ++i) s.pass(std::chrono::seconds{1});
        if (s.count("1", from) != 1U) return false;
        g.st->hold_when = [this](t105::store_call k, seqnum_t) {
            return k == t105::store_call::store_outbound && app->to_admin_count("5") >= 1;
        };
        for (int i = 0; i < 120 && g.st->parked == 0U; ++i) s.pass(std::chrono::seconds{1});
        g.st->hold_when = nullptr;
        return g.st->parked == 1U && s.state() == fsm_state::Active;
    }
};

}  // namespace

// [control] C-10's last sentence (C-7.3). While the give-up's Logout is being written, a Logout
// with an unusable 34 is absorbed, or with a timeout of 0 ends the session at the frame. Nothing is
// written for it either way.
TEST(Refusal109GiveUpWindow, PeerLogoutUnusable) {
    for (std::uint32_t const timeout_ms : {2000U, 0U}) {
        for (UnusableLogout const& u : kUnusableLogouts) {
            SCOPED_TRACE(std::string{u.name} + ", timeout " + std::to_string(timeout_ms));
            GiveUpHeld h{timeout_ms};
            rg::Scene& s = *h.g.s;
            ASSERT_TRUE(h.hold()) << "setup: the give-up's Logout was not held: " << s.written();
            auto const mark = s.sent.size();
            seqnum_t const n = s.next_in();
            EXPECT_TRUE(s.feed(frame109(s, "5", u.seq)).has_value());
            EXPECT_EQ(s.state(), timeout_ms == 0U ? fsm_state::Disconnected : fsm_state::Active)
                << rg::state_name(s.state());
            EXPECT_EQ(s.sent.size(), mark) << "at the frame: " << s.written(mark);
            EXPECT_EQ(s.next_in(), n) << "NextNumIn";
            EXPECT_EQ(h.g.store_in(), n) << "the store's NextNumIn";
            h.g.st->release_all();
            s.drain();
            // The Logout is the give-up's own: the frame does not cut its store call.
            EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
            EXPECT_EQ(s.sent.size(), mark + 1) << s.written(mark);
            EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        }
    }
}

// C-4.2, "at once" with a Logout of fixpp's own in flight and no close or stop: an overflowing
// Logout ends the session at the frame. fromAdmin has it once, and nothing is written for it, a
// Reject after a veto included.
TEST(Refusal109GiveUpWindow, PeerLogoutOverflow_AtOnce) {
    for (bool const vetoed : {false, true}) {
        SCOPED_TRACE(vetoed ? "vetoed" : "accepted");
        GiveUpHeld h{2000U};
        if (vetoed) h.app->veto_type = "5";
        rg::Scene& s = *h.g.s;
        ASSERT_TRUE(h.hold()) << "setup: the give-up's Logout was not held: " << s.written();
        auto const mark = s.sent.size();
        seqnum_t const n = s.next_in();
        auto const from_admin = h.app->from_admin_types.size();
        EXPECT_TRUE(s.feed(frame109(s, "5", kOverflows[0])).has_value());
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        EXPECT_EQ(s.sent.size(), mark) << "at the frame: " << s.written(mark);
        EXPECT_EQ(h.app->from_admin_types.size(), from_admin + 1) << "fromAdmin";
        EXPECT_EQ(s.next_in(), n) << "NextNumIn";
        EXPECT_EQ(h.g.store_in(), n) << "the store's NextNumIn";
        h.g.st->release_all();
        s.drain();
        EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
        EXPECT_EQ(s.sent.size(), mark + 1) << s.written(mark);
        EXPECT_EQ(h.app->logouts, 1) << "onLogout";
    }
}

// FR-013, "claims no pending mark". The liveness give-up owns the session's Logout from its
// decision, and claims the mark only when it writes it. In between, here while the loop's
// TestRequest is in its store call, a frame that would end the session is absorbed and the mark
// stays pending, so the give-up's Logout still pays what it owes: the reset, or the Reject of a
// veto.
TEST(Refusal109GiveUpWindow, EndingFrame_Absorbed_MarkStaysPending) {
    struct Row {
        std::string_view name;
        std::string_view type;
        std::optional<std::string_view> seq;
        std::string_view fields;
    };
    Row const rows[] = {
        {"34 absent", "0", std::nullopt, ""},
        {"34 below NextNumIn", "0", "1", ""},
        {"a second Logon", "A", "2", kLogonFields},
    };
    auto const run = [](Row const& r, bool vetoed) {
        SCOPED_TRACE(std::string{r.name} + (vetoed ? ", the Logout vetoed" : ""));
        auto app = std::make_shared<App109>();
        if (vetoed) app->veto_type = "5";
        // The mark's own bound is past the give-up.
        constexpr std::chrono::milliseconds kBound =
            10 * std::chrono::milliseconds{rg::kHeartBtInt};
        GateScene g{rg::Options{.app = app,
                                .logout_timeout_ms = static_cast<std::uint32_t>(kBound.count())},
                    [](fixpp::session::SessionConfig& cfg) { cfg.reset_on_logout = true; }};
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        (void)s.feed(s.logout(5));
        auto const pending = [&s] {
            return session_test_access::peer_logout_phase(*s.session) == kMarkPending;
        };
        ASSERT_TRUE(pending()) << "setup: no pending mark";
        g.st->hold_after_inner = true;
        g.st->hold_when = [&app](t105::store_call k, seqnum_t) {
            return k == t105::store_call::store_outbound && app->to_admin_count("1") >= 1;
        };
        // Staging (ci/mock-clock-staging-sweep.sh): KIND D, the TestRequest's and the give-up's
        // instants are computed from stored anchors (the last inbound frame); the loop steps until
        // the give-up is decided, and its cap makes the setup fail.
        for (int i = 0; i < 240 && !session_test_access::logout_in_flight(*s.session); ++i) {
            s.pass(std::chrono::seconds{1});
        }
        g.st->hold_when = nullptr;
        ASSERT_TRUE(session_test_access::logout_in_flight(*s.session)) << "setup: no give-up";
        ASSERT_EQ(g.st->parked, 1U) << "setup: the TestRequest is not held";
        ASSERT_TRUE(pending()) << "setup: the mark is not pending at the give-up";
        ASSERT_EQ(s.state(), fsm_state::Active) << "setup: " << rg::state_name(s.state());
        Ending const e{g, *app};

        EXPECT_TRUE(s.feed(frame109(s, r.type, r.seq, r.fields)).has_value());
        EXPECT_TRUE(pending()) << "the absorbed frame claimed the mark";
        EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        EXPECT_EQ(s.sent.size(), e.mark) << "at the frame: " << s.written(e.mark);
        EXPECT_EQ(s.next_in(), e.in) << "NextNumIn";

        g.st->release_all();
        s.drain();
        EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
        ASSERT_EQ(s.sent.size(), e.mark + (vetoed ? 3U : 2U)) << s.written(e.mark);
        EXPECT_EQ(rg::field(s.sent[e.mark], 35), "1") << s.written(e.mark);
        EXPECT_EQ(rg::field(s.sent[e.mark + 1], 35), "5") << s.written(e.mark);
        EXPECT_TRUE(rg::field(s.sent[e.mark + 1], 58).starts_with("TestRequest unanswered"));
        if (vetoed) {
            EXPECT_EQ(rg::field(s.sent[e.mark + 2], 35), "3") << s.written(e.mark);
            EXPECT_EQ(rg::field(s.sent[e.mark + 2], 45), "5");
        }
        EXPECT_EQ(s.next_in(), vetoed ? e.in : 1U) << "NextNumIn";
        EXPECT_EQ(g.store_in(), vetoed ? e.in : 1U) << "the store's NextNumIn";
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin) << "fromAdmin";
        EXPECT_EQ(app->logouts, 1) << "onLogout";
    };
    for (Row const& r : rows) {
        for (bool const vetoed : {false, true}) run(r, vetoed);
    }
}

// [RED-first] FR-013 with a timeout of 0: a too-low frame while the give-up's Logout is being
// written is absorbed; the Logout goes out once and the session ends after its write. On the base
// the frame ends the session.
TEST(Refusal109GiveUpWindow, TooLowFrame_TimeoutZero_Absorbed) {
    GiveUpHeld h{0U};
    rg::Scene& s = *h.g.s;
    ASSERT_TRUE(h.hold()) << "setup: the give-up's Logout was not held: " << s.written();
    auto const mark = s.sent.size();
    seqnum_t const n = s.next_in();
    EXPECT_TRUE(s.feed(kTooLow.make(s, n)).has_value());
    EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
    EXPECT_EQ(s.sent.size(), mark) << "at the frame: " << s.written(mark);
    EXPECT_EQ(s.next_in(), n) << "NextNumIn";
    h.g.st->release_all();
    s.drain();
    EXPECT_EQ(s.count("5", mark), 1U) << s.written(mark);
    EXPECT_EQ(s.state(), fsm_state::Disconnected) << rg::state_name(s.state());
    EXPECT_EQ(h.app->logouts, 1) << "onLogout";
}

namespace {

// An acceptor whose open() was refused for want of a clock still takes frames (fixpp#762): a Logon,
// then a frame that draws a refusal ending. Returns 0 when that frame met an Active session and
// nothing was written for it.
[[nodiscard]] int ending_without_a_clock(std::string_view type,
                                         std::optional<std::string_view> seq) {
    // The child inherits the cell's failures so far, which are not this call's.
    bool const failed_before = ::testing::Test::HasFailure();
    int rc = 0;
    {
        rg::Scene s{
            rg::Options{.role = fixpp::session::session_role::acceptor, .with_clock = false}};
        if (opened(s)) rc = 2;
        (void)s.feed(s.logon(1));
        if (s.state() != fsm_state::Active) rc = 3;
        auto const mark = s.sent.size();
        (void)s.feed(frame109(s, type, seq));
        if (s.sent.size() != mark) rc = 4;
    }
    return rc != 0 ? rc : (!failed_before && ::testing::Test::HasFailure() ? 5 : 0);
}

}  // namespace

// [regression] The refusal ending's null test: each run is a child, so that a crash ends the cell
// and not the binary, as in Refusal108.RefusedOpen_NoClock_*.
TEST(Refusal109, RefusedOpen_NoClock_EndingsDoNotCrash) {
    EXPECT_EXIT(std::exit(ending_without_a_clock("0", std::nullopt)), ::testing::ExitedWithCode(0),
                "")
        << "no MsgSeqNum";
    EXPECT_EXIT(std::exit(ending_without_a_clock("5", "X")), ::testing::ExitedWithCode(0), "")
        << "a Logout with an unreadable one";
}
