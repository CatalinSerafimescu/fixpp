// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_107_support.hpp — test-only helpers shared by 107-too-low-peer-logout's own
// test files (test_107_*.cpp), in the shape of the 105 and 106 feature headers (tasks.md T009).
//
// What it holds: the reuse of 105's direct rig and 105's store that holds a call; an Application
// whose fromAdmin answer for a Logout(35=5) is settable (accept, reject or throw), which counts
// fromAdmin by MsgType and records the order of fromAdmin, onLogout and onLogon with the store's
// numbers and whether the session's own Logout was on the wire at each; a reader of the frames
// the peer received after a mark; a counter of the sequence_numbers_reset{by_peer_request =
// false} event; and the matcher of the five observables (tasks.md "O5").
//
// The rigs tasks.md T031 lifted from test_105_logout_wait.cpp and test_104_reset_on_logout.cpp
// are in tests/session/test_105_wait_rig.hpp and tests/session/test_104_rigs.hpp.
//
// CONDITIONS this header keeps, checked by reading:
//   - it names no production symbol 107 adds, so it compiles on the base (tasks.md, Execution
//     rules);
//   - an expectation is spelled out by the cell that states it, never read from a production
//     constant or helper: the matcher compares the cell's literal values with its readings, so a
//     mutant cannot move both sides of a comparison;
//   - no helper reports with ASSERT_*: a miss is an ADD_FAILURE plus a false, empty or nullopt
//     return, so a helper called inside an Engine window never returns early past the engine's
//     stop;
//   - no helper pumps an io_context; a cell waits through tests/support/pump_until_ready.hpp's
//     readiness-checked helpers or its rig's own.
#pragma once

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <fixpp/core/error.hpp>
#include <fixpp/session/seqnum.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_event.hpp>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "session/resend_gap_scene.hpp"
#include "session/test_105_direct_rig.hpp"
#include "session/test_105_support.hpp"
#include "support/extract_tag.hpp"

namespace fixpp::test_support::t107 {

namespace rgs = fixpp::test_support::resend_gap;
using DirectRig = fixpp::test_support::t105::DirectRig;
using GateStoreFactory = fixpp::test_support::t105::GateStoreFactory;
using seqnum_t = fixpp::session::seqnum_t;

// The store's numbers as {NextNumOut, NextNumIn}; nullopt when the cell could not read them.
using StoreReading = std::optional<std::pair<seqnum_t, seqnum_t>>;

// ── The Application ───────────────────────────────────────────────────────────────────────────

// What fromAdmin answers for a Logout(35=5).
enum class logout_answer : std::uint8_t { accept, reject, throw_ };

// One callback, in the order the session called it.
struct CallbackEntry {
    std::string which;          // "fromAdmin <MsgType>", "onLogout" or "onLogon"
    StoreReading store;         // the store's numbers at the call, when the cell set a reader
    bool own_logout_on_wire{};  // whether the session's own Logout was on the wire at the call
    std::optional<fixpp::session::fsm_state> state;  // the session's state, when read
    std::optional<std::size_t> events;  // the reset events in the session's ring, when read
};

// Counts fromAdmin by MsgType and records the callback order. fromAdmin for 35=5 answers as
// `on_logout` says; every other administrative message is accepted. The readers are the
// cell's: `read_store` returns the store's numbers, `own_logout_on_wire` whether the
// session's own Logout is on the wire, `read_state` the session's state and `read_events` the
// reset events in its ring. Each is called inside the callback, on the session's executor, so
// it must not suspend or pump. `inside_logout_from_admin`, when set, runs inside fromAdmin for
// 35=5 after the call is recorded and before its answer.
class App107 : public rgs::GapApp {
public:
    logout_answer on_logout = logout_answer::accept;
    std::map<std::string, int, std::less<>> from_admin_by_type;
    // The fromAdmin calls for 35=5 that returned the rejection, so "called and rejected" cannot
    // read the same as "never called".
    int logout_rejections_returned = 0;
    int logons = 0;
    int logouts = 0;
    std::vector<CallbackEntry> order;
    std::function<StoreReading()> read_store;
    std::function<bool()> own_logout_on_wire;
    std::function<fixpp::session::fsm_state()> read_state;
    std::function<std::size_t()> read_events;
    std::function<void()> inside_logout_from_admin;
    // When set, toAdmin throws for an outbound Logout(35=5) and returns for every other frame.
    bool throw_on_logout_to_admin = false;
    // When set, toAdmin throws for an outbound Reject(35=3) and returns for every other frame.
    bool throw_on_reject_to_admin = false;

    void toAdmin(const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
                 const fixpp::session::SessionId& id) override {
        rgs::GapApp::toAdmin(msg, id);
        if (throw_on_logout_to_admin && msg.msg_type() == "5") {
            throw std::runtime_error("App107: toAdmin throws on the Logout");
        }
        if (throw_on_reject_to_admin && msg.msg_type() == "3") {
            throw std::runtime_error("App107: toAdmin throws on the Reject");
        }
    }
    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        std::string const type{msg.msg_type()};
        ++from_admin_by_type[type];
        record("fromAdmin " + type);
        if (type != "5") return {};
        if (inside_logout_from_admin) inside_logout_from_admin();
        switch (on_logout) {
            case logout_answer::accept:
                return {};
            case logout_answer::reject:
                ++logout_rejections_returned;
                return std::unexpected(fixpp::core::error::app_do_not_send);
            case logout_answer::throw_:
                throw std::runtime_error("App107: fromAdmin throws on the Logout");
        }
        return {};
    }
    void onLogon(const fixpp::session::SessionId& /*id*/) override {
        ++logons;
        record("onLogon");
    }
    void onLogout(const fixpp::session::SessionId& /*id*/) override {
        ++logouts;
        record("onLogout");
    }

    [[nodiscard]] int from_admin_count(std::string_view msg_type) const {
        auto const it = from_admin_by_type.find(msg_type);
        return it == from_admin_by_type.end() ? 0 : it->second;
    }
    // The order's names alone, for a cell that asserts the sequence.
    [[nodiscard]] std::vector<std::string> order_names() const {
        std::vector<std::string> out;
        out.reserve(order.size());
        for (auto const& e : order) out.push_back(e.which);
        return out;
    }

private:
    void record(std::string which) {
        order.push_back(CallbackEntry{
            .which = std::move(which),
            .store = read_store ? read_store() : StoreReading{},
            .own_logout_on_wire = own_logout_on_wire ? own_logout_on_wire() : false,
            .state =
                read_state ? std::optional<fixpp::session::fsm_state>{read_state()} : std::nullopt,
            .events = read_events ? std::optional<std::size_t>{read_events()} : std::nullopt});
    }
};

// ── The peer's side ───────────────────────────────────────────────────────────────────────────

// Whether `frame` carries `tag` at a field boundary, whatever its value (extract_tag returns ""
// for an absent field and for an empty value alike).
[[nodiscard]] inline bool has_tag(std::string_view frame, std::uint32_t tag) {
    std::string const needle = std::to_string(tag) + "=";
    for (auto pos = frame.find(needle); pos != std::string_view::npos;
         pos = frame.find(needle, pos + 1)) {
        if (pos == 0 || frame[pos - 1] == '\x01') return true;
    }
    return false;
}

[[nodiscard]] inline std::string field(std::string_view frame, std::uint32_t tag) {
    return fixpp::test_support::extract_tag(std::as_bytes(std::span{frame.data(), frame.size()}),
                                            tag);
}

// What the peer received after a mark, read from the frames the cell collected (each one whole
// frame) and whether its read ended in EOF.
struct PeerReading {
    std::size_t logouts = 0;
    bool logout_has_text = false;  // the first Logout carries Text(58)
    std::string logout_text;       // its Text(58), when it carries one
    std::size_t rejects = 0;
    std::string reject_ref_seq;  // RefSeqNum(45) of the first Reject
    std::string reject_reason;   // SessionRejectReason(373) of the first Reject (108)
    std::size_t resend_requests = 0;
    bool eof = false;
};

[[nodiscard]] inline PeerReading read_peer(std::vector<std::string> const& frames_after, bool eof) {
    PeerReading r;
    r.eof = eof;
    for (auto const& f : frames_after) {
        std::string const type = field(f, 35);
        if (type == "5") {
            if (r.logouts == 0) {
                r.logout_has_text = has_tag(f, 58);
                r.logout_text = field(f, 58);
            }
            ++r.logouts;
        } else if (type == "3") {
            if (r.rejects == 0) {
                r.reject_ref_seq = field(f, 45);
                r.reject_reason = field(f, 373);
            }
            ++r.rejects;
        } else if (type == "2") {
            ++r.resend_requests;
        }
    }
    return r;
}

// ── The event ─────────────────────────────────────────────────────────────────────────────────

// The sequence_numbers_reset{by_peer_request = false} events in the session's ring. The ring
// holds kSessionEventRingCapacity events and overwrites once full, so a count across a mark is
// read only while the ring has room; reset_events_since() refuses otherwise.
[[nodiscard]] inline std::size_t reset_events(fixpp::session::Session const& s) noexcept {
    std::size_t n = 0;
    for (auto const& e : s.recent_events()) {
        if (auto const* r = std::get_if<fixpp::session::session_event_sequence_numbers_reset>(&e)) {
            n += static_cast<std::size_t>(!r->by_peer_request);
        }
    }
    return n;
}

struct ResetEventMark {
    std::size_t count = 0;
};

[[nodiscard]] inline ResetEventMark mark_reset_events(fixpp::session::Session const& s) noexcept {
    return ResetEventMark{.count = reset_events(s)};
}

// The events since `mark`; nullopt, with a failure, when the ring is full, where a count across
// the mark cannot be trusted.
[[nodiscard]] inline std::optional<std::size_t> reset_events_since(fixpp::session::Session const& s,
                                                                   ResetEventMark const& mark) {
    if (s.recent_events().size() >= fixpp::session::kSessionEventRingCapacity) {
        ADD_FAILURE() << "the session's event ring is full, so the reset events since the mark "
                         "cannot be counted";
        return std::nullopt;
    }
    return reset_events(s) - mark.count;
}

// ── The five observables (tasks.md "O5") ─────────────────────────────────────────────────────

// W: the Logout fixpp writes; O5::text holds its Text(58) when it carries one.
enum class written : std::uint8_t { none, plain, text };
// End: how the session ends.
enum class ending : std::uint8_t {
    eof_at_once,
    close_after_wait,
    app_callback_threw,
    late_parse_close,
    stays_active
};

[[nodiscard]] inline std::string_view written_name(written w) {
    switch (w) {
        case written::none:
            return "none";
        case written::plain:
            return "plain";
        case written::text:
            return "text";
    }
    return "?";
}
[[nodiscard]] inline std::string_view ending_name(ending e) {
    switch (e) {
        case ending::eof_at_once:
            return "EOF at once";
        case ending::close_after_wait:
            return "the close after a wait";
        case ending::app_callback_threw:
            return "app_callback_threw";
        case ending::late_parse_close:
            return "the late-parse close";
        case ending::stays_active:
            return "stays Active";
    }
    return "?";
}

// One cell's readings, or one row's "After 107" values as the cell spells them out.
struct O5 {
    StoreReading R;             // {NextNumOut, NextNumIn}
    int fA = 0;                 // fromAdmin calls for 35=5
    written W = written::none;  // the Logout written
    std::string text;           // its Text(58) when W is text
    std::size_t Rj = 0;         // Rejects
    std::string rj_ref;         // RefSeqNum(45) when Rj is 1
    ending end = ending::stays_active;
    int on_logout = 0;
    std::optional<std::size_t> ev;  // the event's count, where the row names it
};

// Compares a cell's readings with the values the cell states, one EXPECT per observable, each
// naming the site. Neither side is computed here.
inline void expect_o5(O5 const& got, O5 const& want, std::string_view site) {
    EXPECT_EQ(got.R, want.R) << site << ": R, the store's numbers {NextNumOut, NextNumIn}";
    EXPECT_EQ(got.fA, want.fA) << site << ": fA, fromAdmin calls for the Logout";
    EXPECT_EQ(written_name(got.W), written_name(want.W)) << site << ": W, the Logout written";
    if (want.W == written::text) {
        EXPECT_EQ(got.text, want.text) << site << ": W, the Logout's Text(58)";
    }
    EXPECT_EQ(got.Rj, want.Rj) << site << ": Rj, the Rejects";
    if (want.Rj == 1U) {
        EXPECT_EQ(got.rj_ref, want.rj_ref) << site << ": Rj, the Reject's RefSeqNum(45)";
    }
    EXPECT_EQ(ending_name(got.end), ending_name(want.end)) << site << ": End";
    EXPECT_EQ(got.on_logout, want.on_logout) << site << ": End, onLogout calls";
    if (want.ev.has_value()) {
        EXPECT_EQ(got.ev, want.ev) << site << ": ev, the sequence_numbers_reset events";
    }
}

// W from what the peer received.
[[nodiscard]] inline written written_of(PeerReading const& p) {
    if (p.logouts == 0) return written::none;
    return p.logout_has_text ? written::text : written::plain;
}

}  // namespace fixpp::test_support::t107
