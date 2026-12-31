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
#include <string>
#include <string_view>
#include <vector>

#include "session/resend_gap_scene.hpp"
#include "session/scan_frame_header.hpp"
#include "session/test_099_fixt_support.hpp"
#include "session/test_105_support.hpp"
#include "support/hooked_store.hpp"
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

// What a frame's header has beside its 35, 34 and 52: the peer's own CompIDs, stamped now.
struct Header {
    bool has_49 = true;
    bool has_56 = true;
    std::string_view sender = {};       // 49 in place of the peer's CompID
    std::chrono::seconds stamped = {};  // 52, as an offset from now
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
    if (h.has_56) body += "56=" + s.cfg.sender_comp_id + "\x01";
    body += std::string{extra};
    std::string full =
        "8=" + s.cfg.begin_string + "\x01" + "9=" + std::to_string(body.size()) + "\x01" + body;
    unsigned int cs = 0;
    for (unsigned char const c : full) cs += c;
    std::array<char, 8> csbuf{};
    std::snprintf(csbuf.data(), csbuf.size(), "%03u", cs & 0xFFU);
    return bytes_of(full + "10=" + csbuf.data() + "\x01");
}

// A MemoryStore's next number, read on an io_context of its own.
seqnum_t stored(fixpp::session::MemoryStore& inner, fixpp::session::direction_t dir) {
    asio::io_context tmp;
    auto next = asio::co_spawn(tmp, inner.next_seqnum(dir, false), asio::use_future);
    tmp.run();
    auto const r = next.get();
    return r ? *r : 0U;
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

    explicit CloseHeld(std::chrono::milliseconds grace, bool validate = false,
                       bool validate_seq = true)
        : g{rg::Options{.validate = validate,
                        .validate_sequence_numbers = validate_seq,
                        .logout_timeout_ms = static_cast<std::uint32_t>(grace.count()),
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
std::string zero_text(seqnum_t next_in) {
    return "MsgSeqNum too low, expecting " + std::to_string(next_in) + " but received 0";
}

// Records the inbound administrative messages and the onLogout calls; rejects those of veto_type.
class App109 final : public rg::GapApp {
public:
    std::vector<std::string> from_admin_types;
    std::string veto_type;
    int logouts = 0;

    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        from_admin_types.emplace_back(msg.msg_type());
        if (!veto_type.empty() && msg.msg_type() == veto_type) {
            return std::unexpected(fixpp::core::error::app_do_not_send);
        }
        return {};
    }
    void onLogout(const fixpp::session::SessionId& /*id*/) override { ++logouts; }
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
    // NextNumIn kept, live and stored; the frame in no callback; toAdmin with the Logout once; no
    // session event.
    void expect_one_logout(std::string_view text) const {
        rg::Scene& s = *g.s;
        ASSERT_EQ(s.written(mark), "35=5/34=" + std::to_string(out));
        EXPECT_EQ(rg::field(s.sent[mark], 58), text);
        EXPECT_EQ(rg::field(s.sent[mark], 1409), "");
        expect_kept(out + 1);
        EXPECT_EQ(app.to_admin_count("5") - to_admin, g.s->engine.application ? 1 : 0)
            << "toAdmin with a Logout";
    }
    void expect_kept(seqnum_t next_out) const {
        rg::Scene& s = *g.s;
        EXPECT_EQ(s.next_in(), in) << "NextNumIn";
        EXPECT_EQ(g.store_in(), in) << "the store's NextNumIn";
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

// A FIXT.1.1 session with session_status_on_too_low_logout on, Active at NextNumIn 2; null after a
// failed setup. The TestRequest threshold is above the resend gap deadline.
std::unique_ptr<rg::Scene> fixt_scene() {
    namespace t099 = fixpp::session::test099;
    auto s = std::make_unique<rg::Scene>(
        rg::Options{.test_request_threshold = 4 * std::chrono::milliseconds{rg::kGapBound}});
    s->cfg.begin_string = "FIXT.1.1";
    s->cfg.dictionary = t099::fixt11();
    s->cfg.default_appl_ver_id = fixpp::dict::application_version::v50sp2;
    s->cfg.session_status_on_too_low_logout = true;
    s->session =
        std::make_unique<fixpp::session::Session>(s->engine, s->cfg, t099::shared_registry().get());
    // The routes open() would build, built once for every cell of this binary.
    t099::adopt_fixture_routes(*s->session, t099::Fixture{.registry = t099::shared_registry(),
                                                          .session_dict = t099::fixt11()});
    auto open = asio::co_spawn(fixpp::test_support::session_executor_of(*s->session, s->ioc),
                               s->session->open(), asio::use_future);
    if (!s->pump_until([&] { return rg::Scene::ready(open); }) || !open.get().has_value()) {
        return nullptr;
    }
    (void)s->feed(frame109(*s, "A", "1", std::string{kLogonFields} + "1137=9\x01"));
    if (s->state() != fsm_state::Active || s->next_in() != 2U) return nullptr;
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
    auto const run = [](std::string_view type, bool redeliver, bool validate_seq, bool has_122) {
        SCOPED_TRACE(std::string{"35="} + std::string{type} +
                     (redeliver ? ", redelivery on" : ", redelivery off") +
                     (validate_seq ? "" : ", sequence validation off") +
                     (has_122 ? ", 122 valid" : ", 122 absent"));
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, false, validate_seq, redeliver);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        Ending const e{g, *app};
        std::string extra = "43=Y\x01";
        if (has_122) extra += "122=" + s.sending_time() + "\x01";
        if (type == "D") extra += "11=COPY\x01";
        EXPECT_TRUE(s.feed(frame109(s, type, "0", extra)).has_value());
        ASSERT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        if (has_122) {
            EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
        } else {
            ASSERT_EQ(s.written(e.mark), "35=3/34=" + std::to_string(e.out));
            EXPECT_EQ(rg::field(s.sent[e.mark], 45), "0");
            EXPECT_EQ(rg::field(s.sent[e.mark], 371), "122");
            EXPECT_EQ(rg::field(s.sent[e.mark], 373), "1");
        }
        std::vector<std::string> want;
        if (type == "D" && redeliver && has_122) want.emplace_back("COPY");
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
                for (bool const has_122 : {true, false})
                    run(type, redeliver, validate_seq, has_122);
            }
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
    static constexpr int kPending = 1;  // session_test_access::peer_logout_phase
    struct Row {
        std::string_view type;
        std::optional<std::string_view> seq;
        std::string_view text;
    };
    Row const rows[] = {
        {"0", std::nullopt, kAbsentText},
        {"0", "0", "MsgSeqNum too low, expecting 2 but received 0"},
        {"5", std::nullopt, kAbsentText},
    };
    auto const run = [](Row const& r, bool vetoed) {
        SCOPED_TRACE(std::string{"35="} + std::string{r.type} + (r.seq ? ", 34=0" : ", no 34") +
                     (vetoed ? ", vetoed" : ""));
        auto app = std::make_shared<App109>();
        if (vetoed) app->veto_type = "5";
        GateScene g = ending_scene(app, false);
        rg::Scene& s = *g.s;
        ASSERT_TRUE(active_and_stored(g)) << "setup";
        (void)s.feed(s.logout(5));
        ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), kPending) << "setup";
        Ending const e{g, *app};
        (void)s.feed(frame109(s, r.type, r.seq));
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

// ── Contract C-1.4 to C-1.6a and C-5: a second Logon ───────────────────────────────────────────

namespace {

constexpr std::string_view kSecondLogonText = "Logon received while logged on";
constexpr std::string_view kSecondLogonResetText =
    "Resetting sequence numbers while logged on is not supported";

// What the session of a second Logon is; a resend is opened by an application message above it.
struct LogonScene {
    bool validate = false;
    bool with_app = true;
    bool during_resend = false;
    bool reset_on_logon = false;
};

// Feeds a frame of MsgType A at each number: it must draw one Logout with that text and the wait.
void expect_second_logon_ending(LogonScene const& c, std::string_view fields,
                                std::string_view text) {
    for (seqnum_t const seq : {2U, 1U, 7U, 60U}) {
        SCOPED_TRACE("34=" + std::to_string(seq) + (c.validate ? ", validating" : "") +
                     (c.with_app ? "" : ", no Application") +
                     (c.during_resend ? ", during a resend" : "") +
                     (c.reset_on_logon ? ", reset_on_logon" : ""));
        auto app = std::make_shared<App109>();
        GateScene g = ending_scene(app, c.validate);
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
};

}  // namespace

// [RED-first] C-1.4. On the base, by number: fromApp, or Reject 99 without an Application; the
// too-low Logout; a ResendRequest, or nothing during a resend.
TEST(Refusal109, SecondLogon_SameLogoutAtAnyNumber) {
    for (LogonScene const& c : kLogonScenes) {
        expect_second_logon_ending(c, kLogonFields, kSecondLogonText);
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
        if (!c.validate) expect_second_logon_ending(c, fields, kSecondLogonResetText);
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
        std::string extra = std::string{kLogonFields} + "43=Y\x01";
        if (r.has_122) extra += "122=" + s.sending_time() + "\x01";
        EXPECT_TRUE(s.feed(frame109(s, "A", std::to_string(r.seq), extra)).has_value());
        EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
        ASSERT_EQ(s.sent.size() - e.mark, r.draws.empty() ? 0U : 1U) << s.written(e.mark);
        if (!r.draws.empty()) {
            std::string const& drawn = s.sent[e.mark];
            EXPECT_EQ(rg::field(drawn, 35), r.draws) << s.written(e.mark);
            if (r.draws == "2") EXPECT_EQ(rg::field(drawn, 7), std::to_string(e.in));
            if (r.draws == "3") EXPECT_EQ(rg::field(drawn, 371), "122");
            if (r.draws == "5") {
                EXPECT_EQ(rg::field(drawn, 58), "ResendRequest unanswered, expecting MsgSeqNum 2");
            }
        }
        EXPECT_EQ(s.next_in(), r.consumed ? e.in + 1 : e.in) << "NextNumIn";
        EXPECT_EQ(g.store_in(), s.next_in()) << "the store's NextNumIn";
        EXPECT_EQ(app->delivered.size(), e.delivered) << "fromApp";
        EXPECT_EQ(app->from_admin_types.size(), e.from_admin) << "fromAdmin";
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
    std::shared_ptr<App109> app = std::make_shared<App109>();
    std::shared_ptr<fixpp::test_support::HookedStoreFactory> factory =
        std::make_shared<fixpp::test_support::HookedStoreFactory>();
    rg::Scene s{rg::Options{.app = app}};
    std::future<fixpp::core::expected_t<void>> close_fut;

    FlushHeld() {
        factory->hooks.flush_until = [this] { return released; };
        s.cfg.store_factory = factory;
        s.cfg.reset_on_logout = true;
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    }
    FlushHeld(FlushHeld const&) = delete;
    FlushHeld& operator=(FlushHeld const&) = delete;
    ~FlushHeld() { released = true; }

    [[nodiscard]] seqnum_t store_in() const {
        return stored(*factory->log->inner, fixpp::session::direction_t::inbound);
    }
    [[nodiscard]] seqnum_t store_out() const {
        return stored(*factory->log->inner, fixpp::session::direction_t::outbound);
    }
    // Active at NextNumIn 2, live and stored, with the close held.
    [[nodiscard]] bool hold() {
        if (!s.open_to_active() || s.next_in() != 2U || store_in() != 2U) return false;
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
};
void PrintTo(OrderRow const& r, std::ostream* os) { *os << r.name; }

constexpr std::chrono::seconds kStale{-600};  // outside the SendingTime threshold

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
        ASSERT_NO_FATAL_FAILURE(e.expect_one_logout(r.text));
        fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the ending's Logout");
        return;
    }
    ASSERT_EQ(s.written(e.mark), "35=3/34=" + std::to_string(e.out));
    EXPECT_EQ(rg::field(s.sent[e.mark], 45), r.ref_seq);
    EXPECT_EQ(rg::field(s.sent[e.mark], 371), r.rejects);
    EXPECT_EQ(rg::field(s.sent[e.mark], 373), r.reason);
    e.expect_kept(e.out + 1);
    EXPECT_EQ(s.state(), fsm_state::Active) << rg::state_name(s.state());
}

// While a wait armed from Active is open the frame is absorbed: nothing is written, NextNumIn is
// kept, and the wait goes on to its bound.
TEST_P(Refusal109Order, ArmedWait) {
    OrderRow const& r = GetParam();
    auto app = std::make_shared<App109>();
    GateScene g = ending_scene(app, r.validate, r.validate_seq);
    rg::Scene& s = *g.s;
    ASSERT_TRUE(r.prepare(s) && s.next_in() == 2U && g.store_in() == 2U) << "setup";
    auto const setup = s.sent.size();
    (void)s.feed(frame109(s, "0", "2", {}, Header{.stamped = kStale}));
    ASSERT_EQ(s.count("5", setup), 1U) << "setup: no wait: " << s.written(setup);
    ASSERT_EQ(session_test_access::ending_wait_phase(*s.session),
              session_test_access::ending_phase::armed)
        << "setup";
    Ending const e{g, *app};
    EXPECT_TRUE(s.feed(r.make(s, e.in)).has_value());
    EXPECT_EQ(s.sent.size(), e.mark) << "the frame drew " << s.written(e.mark);
    e.expect_kept(e.out);
    fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the open wait");
    EXPECT_EQ(s.sent.size(), e.mark) << s.written(e.mark);
}

// While close()'s Logout is in its store call the frame is absorbed, and close() waits for the
// peer's Logout.
TEST_P(Refusal109Order, ClosePhase1) {
    OrderRow const& r = GetParam();
    CloseHeld c{kCloseGrace, r.validate, r.validate_seq};
    ASSERT_TRUE(r.prepare(*c.g.s)) << "setup";
    ASSERT_NO_FATAL_FAILURE(feed_then_release(c, CloseFrame{r.name, r.prepare, r.make, false, ""}));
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
