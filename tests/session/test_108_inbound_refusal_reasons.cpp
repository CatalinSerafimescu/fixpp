// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_108_inbound_refusal_reasons.cpp — 108-inbound-refusal-reasons' Session cells
// (ctest session_108_tests, labels session;108; suite prefix Refusal108). Registered by tasks.md
// T007 as a compiling stub; each cell task appends its cells here.
//
// CONDITION this file keeps, checked by reading: a cell that names a production symbol 108 adds
// says so in its task, and every other cell compiles on the base for its RED reading.

#include <gtest/gtest.h>

#include <array>
#include <asio/co_spawn.hpp>
#include <asio/use_future.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fixpp/core/error.hpp>
#include <fixpp/dict/version_registry.hpp>
#include <fixpp/session/admin_messages.hpp>
#include <fixpp/session/application.hpp>
#include <fixpp/session/direction.hpp>
#include <fixpp/session/seqnum.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <functional>
#include <map>
#include <memory>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "session/resend_gap_scene.hpp"
#include "session/scan_frame_header.hpp"
#include "session/test_099_fixt_support.hpp"
#include "support/recording_store.hpp"
#include "support/session_executor_of.hpp"
#include "support/session_test_access.hpp"

namespace {

namespace rg = fixpp::test_support::resend_gap;
using fixpp::session::fsm_state;
using fixpp::session::seqnum_t;
using fixpp::session::session_test_access;

// Counts fromAdmin calls by MsgType and accepts every one.
class FromAdminCounter final : public rg::GapApp {
public:
    std::vector<std::string> from_admin_types;
    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        from_admin_types.emplace_back(msg.msg_type());
        return {};
    }
    [[nodiscard]] int from_admin_count(std::string_view msg_type) const {
        int n = 0;
        for (auto const& t : from_admin_types) n += static_cast<int>(t == msg_type);
        return n;
    }
};

// session_test_access::peer_logout_phase's `pending`.
constexpr int kMarkPending = 1;

}  // namespace

// ── tasks.md T011: the helpers' leaf pins contract C-9a "Leaf pins" owes ───────────────────────
//
// [pin] Leaf 10b3c (data-model E-1): a too-high Logout while 103's mark is already pending, no
// resend outstanding. on_inbound_active_too_high_logout_ sets no mark and calls no fromAdmin, so
// the frame goes on to 10b4: AwaitingResend and fixpp's ResendRequest from NextNumIn. The mark
// is reached with a first too-high Logout at N + 3; a GapFill at N to N + 2 then fills the gap
// below the mark's number, which ends the resend and leaves the mark pending; the second
// too-high Logout comes at N + 6.
TEST(Refusal108, Leaf10b3c_TooHighLogoutMarkPending_ResendRequestNoMark) {
    constexpr std::uint32_t kBoundMs = 2000;
    auto app = std::make_shared<FromAdminCounter>();
    rg::Scene s{rg::Options{.app = app, .logout_timeout_ms = kBoundMs}};
    ASSERT_TRUE(s.open_to_active());
    seqnum_t const n = s.next_in();

    (void)s.feed(s.logout(n + 3));
    ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), kMarkPending)
        << "setup: no pending mark";
    ASSERT_EQ(session_test_access::peer_logout_bound_count(*s.session), 1) << "setup: no bound";
    ASSERT_EQ(app->from_admin_count("5"), 1) << "setup: the first Logout's fromAdmin";
    (void)s.feed(s.gap_fill(n, n + 2, /*poss_dup=*/false));
    ASSERT_EQ(s.next_in(), n + 2) << "setup: the GapFill did not move NextNumIn below the mark";
    ASSERT_FALSE(s.resend_outstanding()) << "setup: the GapFill did not end the resend";
    ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), kMarkPending)
        << "setup: the mark was claimed below its number";

    auto const mark = s.sent.size();
    auto const r = s.feed(s.logout(n + 6));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(app->from_admin_count("5"), 1) << "fromAdmin for the Logout met with a mark pending";
    EXPECT_EQ(session_test_access::peer_logout_bound_count(*s.session), 1)
        << "a second bound started";
    EXPECT_EQ(session_test_access::peer_logout_phase(*s.session), kMarkPending)
        << "the pending mark changed";
    auto const rr = s.of_type("2", mark);
    ASSERT_EQ(rr.size(), 1U) << "the frame drew " << s.written(mark);
    EXPECT_EQ(rg::field(rr.front(), 7), std::to_string(n + 2)) << "the ResendRequest's BeginSeqNo";
    EXPECT_EQ(s.sent.size() - mark, 1U) << "the frame drew " << s.written(mark);
    EXPECT_TRUE(s.resend_outstanding()) << "AwaitingResend not entered";
    EXPECT_EQ(s.next_in(), n + 2) << "NextNumIn moved";
    EXPECT_EQ(s.state(), fsm_state::Active);

    // The bound still runs; it ends at its own deadline, so the Session is not destroyed with it.
    s.pass(std::chrono::milliseconds{kBoundMs});
    EXPECT_EQ(session_test_access::peer_logout_bound_count(*s.session), 0);
}

// [pin] Leaf 11ar (data-model E-1): an in-sequence GapFill whose NewSeqNo(36) is below NextNumIn
// after the +1, sequence validation on, no Application. The +1 is persisted, then
// apply_inbound_sequence_reset writes Reject 373=5 naming 36 (class row 20) and NewSeqNo is not
// applied. The store reports itself persistent, so the advance reaches it as next_seqnum(inbound,
// increment).
TEST(Refusal108, Leaf11ar_GapFillNewSeqNoBelow_Reject5) {
    rg::Scene s{rg::Options{.recording_store = true, .recording_store_persistent = true}};
    s.engine.application = nullptr;
    s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    ASSERT_TRUE(s.open_to_active());
    seqnum_t const n = s.next_in();
    s.log->arm();
    auto const at = s.log->mark();

    auto const mark = s.sent.size();
    auto const r = s.feed(s.gap_fill(n, n, /*poss_dup=*/false));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    auto const rejects = s.of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the GapFill drew " << s.written(mark);
    EXPECT_EQ(s.sent.size() - mark, 1U) << "the GapFill drew " << s.written(mark);
    auto const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << "RefSeqNum(45)";
    EXPECT_EQ(rg::field(rj, 371), "36") << "RefTagID(371)";
    EXPECT_EQ(rg::field(rj, 372), "4") << "RefMsgType(372)";
    EXPECT_EQ(rg::field(rj, 373), "5") << "SessionRejectReason(373)";
    EXPECT_EQ(s.next_in(), n + 1) << "NewSeqNo applied, or the +1 not taken";
    EXPECT_EQ(s.state(), fsm_state::Active);

    using fixpp::test_support::StoreCall;
    using fixpp::test_support::store_op;
    auto const* const persist = s.log->first_after(at, [](StoreCall const& c) {
        return c.op == store_op::next_seqnum && c.dir == fixpp::session::direction_t::inbound &&
               c.increment;
    });
    ASSERT_NE(persist, nullptr) << "the +1 was not persisted";
    EXPECT_TRUE(persist->returned() && !persist->error.has_value()) << "the persist failed";
    auto const* const reject_store = s.log->first_after(at, [](StoreCall const& c) {
        return c.op == store_op::store && c.dir == fixpp::session::direction_t::outbound;
    });
    ASSERT_NE(reject_store, nullptr) << "the Reject was not stored";
    EXPECT_LT(persist->called_at, reject_store->called_at)
        << "the +1 must be persisted before the Reject";
}

// ── Phase 2 (tasks.md T019 to T021): the Reject's shape (contract C-1) ──────────────────────────
//
// The rig is resend_gap_scene.hpp's Scene with its configuration replaced before open(): the
// session's BeginString and a vendored dictionary, validating, and on FIXT the 099 support's
// shared registry (FIXT11, FIX50SP2, FIX Latest) with DefaultApplVerID 9 and its route set. The
// session is the initiator; the peer is "TW", the session "ISLD", as in the Scene.

namespace {

namespace t099 = fixpp::session::test099;

struct Version {
    const char* label;
    const char* begin_string;
    const char* dict_file;  // the session dictionary, under dictionaries/
    bool fixt;
};

// FIXT.1.1 with FIXT11 as the session dictionary, and FIXT.1.1 with FIX50SP2 as the session
// dictionary and FIXT11 as the transport (tasks.md T020's extra case).
const Version kVersions[] = {
    {"FIX40", "FIX.4.0", "FIX40.xml", false},
    {"FIX41", "FIX.4.1", "FIX41.xml", false},
    {"FIX42", "FIX.4.2", "FIX42.xml", false},
    {"FIX43", "FIX.4.3", "FIX43.xml", false},
    {"FIX44", "FIX.4.4", "FIX44.xml", false},
    {"FIXT11", "FIXT.1.1", "FIXT11.xml", true},
    {"FIXT11_FIX50SP2", "FIXT.1.1", "FIX50SP2.xml", true},
};

std::string version_label(::testing::TestParamInfo<Version> const& i) { return i.param.label; }
void PrintTo(Version const& v, std::ostream* os) { *os << v.label; }

// The vendored dictionary, loaded once per process; on FIXT the 099 support's own copies, which
// its registry and route sets are keyed on.
t099::DictPtr const& dict_of(Version const& v) {
    if (v.fixt) {
        return std::string_view{v.dict_file} == "FIXT11.xml" ? t099::fixt11() : t099::fix50sp2();
    }
    // Ahead of `loaded`, so that the resource outlives the dictionaries it holds.
    (void)t099::dict_resource();
    static std::map<std::string, t099::DictPtr> loaded;
    auto& d = loaded[v.dict_file];
    if (!d) d = t099::load_vendored(v.dict_file);
    return d;
}

// A Scene on `v`, validating. `tweak` edits the configuration before the session is built;
// `o` is the Scene's own options (its application among them); `with_app` false registers no
// Application.
std::unique_ptr<rg::Scene> version_scene(
    Version const& v, std::function<void(fixpp::session::SessionConfig&)> const& tweak = {},
    rg::Options const& o = rg::Options{.validate = true}, bool with_app = true) {
    auto s = std::make_unique<rg::Scene>(o);
    if (!with_app) s->engine.application = nullptr;
    s->cfg.begin_string = v.begin_string;
    s->cfg.dictionary = dict_of(v);
    s->cfg.validate_inbound_messages = true;
    if (v.fixt) s->cfg.default_appl_ver_id = fixpp::dict::application_version::v50sp2;
    if (tweak) tweak(s->cfg);
    s->session = std::make_unique<fixpp::session::Session>(
        s->engine, s->cfg, v.fixt ? t099::shared_registry().get() : nullptr);
    if (v.fixt) {
        t099::adopt_fixture_routes(
            *s->session,
            t099::Fixture{.registry = t099::shared_registry(), .session_dict = dict_of(v)});
    }
    return s;
}

// A frame on `v`, from the peer unless `sender` and `target` say otherwise: 35, 34, 49, 52, 56 in
// that order, then `extra`; stamped now.
std::vector<std::byte> vframe(Version const& v, rg::Scene const& s, std::string_view msg_type,
                              std::uint32_t seq, std::string_view extra = {},
                              std::string_view sender = "TW", std::string_view target = "ISLD") {
    std::string body = "35=" + std::string{msg_type} + "\x01";
    body += "34=" + std::to_string(seq) + "\x01";
    body += "49=" + std::string{sender} + "\x01";
    body += "52=" + s.sending_time() + "\x01";
    body += "56=" + std::string{target} + "\x01";
    body += std::string{extra};
    std::string full = "8=" + std::string{v.begin_string} + "\x01" +
                       "9=" + std::to_string(body.size()) + "\x01" + body;
    unsigned int cs = 0;
    for (unsigned char const c : full) cs += c;
    std::array<char, 8> csbuf{};
    std::snprintf(csbuf.data(), csbuf.size(), "%03u", cs & 0xFFU);
    full += "10=" + std::string{csbuf.data()} + "\x01";
    std::vector<std::byte> out(full.size());
    std::memcpy(out.data(), full.data(), full.size());
    return out;
}

// open(), then the peer's Logon at 1: Active, NextNumIn 2.
[[nodiscard]] bool version_active(rg::Scene& s, Version const& v) {
    auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                              s.session->open(), asio::use_future);
    if (!s.pump_until([&] { return rg::Scene::ready(fut); }) || !fut.get().has_value()) {
        return false;
    }
    (void)s.feed(vframe(v, s, "A", 1,
                        v.fixt ? std::string_view{"98=0\x01" "108=30\x01" "1137=9\x01"}
                               : std::string_view{"98=0\x01" "108=30\x01"}));
    return s.state() == fsm_state::Active;
}

[[nodiscard]] bool has_field(std::string_view frame, std::uint32_t tag) {
    return frame.find("\x01" + std::to_string(tag) + "=") != std::string_view::npos;
}

// The reply kinds a session writes, each from its frame at NextNumIn `n`, with the site's own
// Text and the Text C-1.2 composes where the shape drops a field:
//   - the validate gate's enumeration failure (Side(54) outside every stock dictionary's
//     enumeration, on a NewOrderSingle: reason 5, RefTagID 54);
//   - refuse_active_frame_'s refusal of a Heartbeat whose second, different MsgType(35) lies past
//     the header (reason 14, RefTagID 35, RefMsgType the first MsgType);
//   - Phase 3 (tasks.md T031): a TestRequest its Application's fromAdmin vetoes with an error the
//     reason map does not name (reason 99, no RefTagID, no site Text);
//   - Phase 3 (T034): with no Application and validation off, a MsgType no table defines (reason
//     11, no RefTagID, no site Text) and a NewOrderSingle, which every table defines: a
//     BusinessMessageReject 380=3 from FIX.4.2, below it a Reject with Text "Unsupported message
//     type" (contract C-5.1).
enum class KindMode : std::uint8_t { gate, refuse, veto, undefined_type, unsupported_type };
struct RejectKind {
    const char* name;
    int reason;
    std::uint32_t ref_tag;
    const char* ref_msg_type;
    const char* site_text;     // the site's Text, empty when the site writes none
    const char* dropped_text;  // C-1.2's Text where the shape drops 371 or 373, before " (<tag>)"
    KindMode mode;
};
const RejectKind kGateEnum{"gate_enum",
                           5,
                           54,
                           "D",
                           "Value is incorrect (out of range) for this tag",
                           "Value is incorrect (out of range) for this tag",
                           KindMode::gate};
const RejectKind kOrder{"refuse_order",
                        14,
                        35,
                        "0",
                        "Tag specified out of required order",
                        "Tag specified out of required order",
                        KindMode::refuse};
const RejectKind kVeto99{"veto_99", 99, 0, "1", "", "Other", KindMode::veto};
const RejectKind kUndefined11{"undefined_11",          11, 0, "ZZ", "", "Invalid MsgType",
                              KindMode::undefined_type};
const RejectKind kUnsupported{"unsupported",
                              0,
                              0,
                              "D",
                              "Unsupported message type",
                              "Unsupported message type",
                              KindMode::unsupported_type};
const RejectKind* const kKinds[] = {&kGateEnum, &kOrder, &kVeto99, &kUndefined11, &kUnsupported};

// fromAdmin rejects frames of one MsgType with one error and accepts every other.
class VetoApp final : public rg::GapApp {
public:
    VetoApp(std::string msg_type, fixpp::core::error e)
        : msg_type_{std::move(msg_type)}, error_{e} {}
    int vetoes = 0;
    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        if (msg.msg_type() != msg_type_) return {};
        ++vetoes;
        return std::unexpected(error_);
    }

private:
    std::string msg_type_;
    fixpp::core::error error_;
};

std::unique_ptr<rg::Scene> kind_scene(
    RejectKind const& k, Version const& v,
    std::function<void(fixpp::session::SessionConfig&)> const& tweak = {}) {
    switch (k.mode) {
        case KindMode::veto:
            return version_scene(v, tweak,
                                 rg::Options{.validate = true,
                                             .app = std::make_shared<VetoApp>(
                                                 "1", fixpp::core::error::app_do_not_send)});
        case KindMode::undefined_type:
        case KindMode::unsupported_type:
            return version_scene(
                v,
                [&tweak](fixpp::session::SessionConfig& c) {
                    if (tweak) tweak(c);
                    c.validate_inbound_messages = false;
                },
                rg::Options{.validate = true}, /*with_app=*/false);
        case KindMode::gate:
        case KindMode::refuse:
            break;
    }
    return version_scene(v, tweak);
}

std::vector<std::byte> kind_frame(RejectKind const& k, Version const& v, rg::Scene const& s,
                                  std::uint32_t n) {
    switch (k.mode) {
        case KindMode::gate:
            return vframe(v, s, "D", n, "54=Z\x01");
        case KindMode::refuse:
            return vframe(v, s, "0", n,
                          "112=TR\x01"
                          "35=1\x01");
        case KindMode::veto:
            return vframe(v, s, "1", n, "112=TR\x01");
        case KindMode::undefined_type:
            return vframe(v, s, "ZZ", n);
        case KindMode::unsupported_type:
            break;
    }
    return vframe(v, s, "D", n, "11=ORD1\x01");
}

// The reply's MsgType: a BusinessMessageReject for the unsupported kind from FIX.4.2 (FIXT.1.1
// included), else a Reject.
std::string_view reply_type(RejectKind const& k, Version const& v) {
    std::string_view const bs = v.begin_string;
    bool const below_42 = bs == "FIX.4.0" || bs == "FIX.4.1";
    return k.mode == KindMode::unsupported_type && !below_42 ? "j" : "3";
}

// Contract C-1.3, by BeginString, spelled out from the contract: which of 371, 372 and 373 a
// Reject with `reason` carries on the stock dictionaries.
struct Shape {
    bool ref_tag;
    bool ref_msg_type;
    bool reason;
};
Shape c13_shape(Version const& v, int reason) {
    std::string_view const bs = v.begin_string;
    if (bs == "FIX.4.0" || bs == "FIX.4.1") return {false, false, false};
    if (bs == "FIX.4.2") return {true, true, reason >= 0 && reason <= 11};
    if (bs == "FIX.4.3") return {true, true, reason >= 0 && reason <= 17};
    return {true, true, true};
}

// Contract C-1.2: the site's Text where the shape drops neither 371's declaration nor 373, else
// the composed Text, with " (<tag>)" where 371 is not declared and the Reject names a tag.
std::string c12_text(Shape const& want, RejectKind const& k) {
    if (want.ref_tag && want.reason) return k.site_text;
    std::string t = k.dropped_text;
    if (!want.ref_tag && k.ref_tag > 0) t += " (" + std::to_string(k.ref_tag) + ")";
    return t;
}

class Refusal108 : public ::testing::TestWithParam<Version> {};

}  // namespace

// [RED-first] tasks.md T019 (contract C-1.1 to C-1.3; class row 17's shape half), with Phase 3's
// kinds (T031's veto 99, T034's 11 and BusinessMessageReject): each kind on each BeginString
// carries the fields C-1.3 gives it and C-1.2's Text. The frame is consumed, the session stays up.
TEST_P(Refusal108, RejectShape_ByBeginString) {
    Version const& v = GetParam();
    for (RejectKind const* k : kKinds) {
        SCOPED_TRACE(std::string{v.label} + " " + k->name);
        auto s = kind_scene(*k, v);
        ASSERT_TRUE(version_active(*s, v)) << "setup: the session did not reach Active: "
                                           << s->written();
        seqnum_t const n = s->next_in();
        auto const mark = s->sent.size();
        auto const r = s->feed(kind_frame(*k, v, *s, n));
        EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
        auto const replies = s->of_type(reply_type(*k, v), mark);
        ASSERT_EQ(replies.size(), 1U) << "the frame drew " << s->written(mark);
        EXPECT_EQ(s->sent.size() - mark, 1U) << "the frame drew " << s->written(mark);
        std::string const& rj = replies.front();
        EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << "RefSeqNum(45): " << rj;
        if (reply_type(*k, v) == "j") {
            EXPECT_EQ(rg::field(rj, 372), k->ref_msg_type) << "RefMsgType(372): " << rj;
            EXPECT_EQ(rg::field(rj, 380), "3") << "BusinessRejectReason(380): " << rj;
            EXPECT_FALSE(has_field(rj, 58)) << "Text(58): " << rj;
        } else {
            Shape const want = c13_shape(v, k->reason);
            bool const tag_written = want.ref_tag && k->ref_tag > 0;
            EXPECT_EQ(has_field(rj, 371), tag_written) << "RefTagID(371)'s presence: " << rj;
            if (tag_written) EXPECT_EQ(rg::field(rj, 371), std::to_string(k->ref_tag)) << rj;
            EXPECT_EQ(has_field(rj, 372), want.ref_msg_type)
                << "RefMsgType(372)'s presence: " << rj;
            if (want.ref_msg_type) EXPECT_EQ(rg::field(rj, 372), k->ref_msg_type) << rj;
            EXPECT_EQ(has_field(rj, 373), want.reason)
                << "SessionRejectReason(373)'s presence: " << rj;
            if (want.reason) EXPECT_EQ(rg::field(rj, 373), std::to_string(k->reason)) << rj;
            std::string const text = c12_text(want, *k);
            EXPECT_EQ(has_field(rj, 58), !text.empty()) << "Text(58)'s presence: " << rj;
            EXPECT_EQ(rg::field(rj, 58), text) << "Text(58): " << rj;
        }
        EXPECT_EQ(s->next_in(), n + 1) << "the frame was not consumed";
        EXPECT_EQ(s->state(), fsm_state::Active);
    }
}

// [RED-first] tasks.md T020 (SC-010): a fixpp peer on the same version accepts every Reject a
// fixpp session writes, with Phase 3's kinds (T031, T034). Each reply is fed to the receiving
// session's validator for its MsgType, the one its gate (validate_inbound_) uses, through
// session_test_access::validate_inbound_reason. Each kind must have produced its reply, so an
// empty list cannot pass.
TEST_P(Refusal108, FixppPair_NoRejectOfOwnReject) {
    Version const& v = GetParam();
    auto peer = version_scene(v, [](fixpp::session::SessionConfig& c) {
        c.sender_comp_id = "TW";
        c.target_comp_id = "ISLD";
        c.role = fixpp::session::session_role::acceptor;
    });
    {
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*peer->session, peer->ioc),
                                  peer->session->open(), asio::use_future);
        ASSERT_TRUE(peer->pump_until([&] { return rg::Scene::ready(fut); }));
        ASSERT_TRUE(fut.get().has_value()) << "setup: the receiving session did not open";
    }
    ASSERT_TRUE(session_test_access::has_validator(*peer->session))
        << "setup: the receiving session does not validate";
    // The receiving session in Active, as a peer that reads the reply is: on FIXT its Logon's
    // DefaultApplVerID(1137) is what routes an application MsgType (the BusinessMessageReject).
    (void)peer->feed(vframe(v, *peer, "A", 1,
                            v.fixt ? std::string_view{"98=0\x01"
                                                      "108=30\x01"
                                                      "1137=9\x01"}
                                   : std::string_view{"98=0\x01"
                                                      "108=30\x01"},
                            "ISLD", "TW"));
    ASSERT_EQ(peer->state(), fsm_state::Active)
        << "setup: the receiving session did not reach Active: " << peer->written();
    for (RejectKind const* k : kKinds) {
        SCOPED_TRACE(std::string{v.label} + " " + k->name);
        auto s = kind_scene(*k, v);
        ASSERT_TRUE(version_active(*s, v)) << "setup: the session did not reach Active: "
                                           << s->written();
        auto const mark = s->sent.size();
        (void)s->feed(kind_frame(*k, v, *s, s->next_in()));
        auto const replies = s->of_type(reply_type(*k, v), mark);
        ASSERT_EQ(replies.size(), 1U) << "the kind wrote no reply: " << s->written(mark);
        std::string const& rj = replies.front();
        auto const verdict = session_test_access::validate_inbound_reason(
            *peer->session, std::as_bytes(std::span{rj.data(), rj.size()}),
            fixpp::session::detail::FrameHeader{});
        EXPECT_EQ(verdict.first, -1)
            << "the receiving gate refused the reply: reason " << verdict.first << ", RefTagID "
            << verdict.second << ": " << rj;
    }
}

INSTANTIATE_TEST_SUITE_P(Versions, Refusal108, ::testing::ValuesIn(kVersions), version_label);

// [pin] tasks.md T021 (contract C-1.6): the public builders' bytes for a fixed input set do not
// change. Each expected frame is written out literally (9= and 10= included), so the comparison
// does not read its expectation from the builder it checks.
TEST(Refusal108, PublicBuildRejectWithText_ByteIdentical) {
    constexpr std::string_view kTime = "20240101-00:00:00.000";
    std::array<std::byte, 512> buf{};
    auto const text_of = [](fixpp::core::expected_t<std::span<std::byte>> const& r) {
        return r ? std::string{reinterpret_cast<const char*>(r->data()), r->size()}
                 : std::string{"<error "} + std::to_string(static_cast<int>(r.error())) + ">";
    };
    // Reason 3, a tag of 0, MsgType "0".
    EXPECT_EQ(text_of(fixpp::session::build_reject(buf, 2, "ISLD", "TW", 1, 0, "0", 3, "FIX.4.2",
                                                    kTime)),
              std::string{"8=FIX.4.2\x01" "9=66\x01" "35=3\x01" "34=2\x01" "49=ISLD\x01" "52=20240101-00:00:00.000\x01" "56=TW\x01" "45=1\x01" "372=0\x01" "373=3\x01" "10=123\x01"});
    // Reason 99 with a Text and a tag.
    EXPECT_EQ(text_of(fixpp::session::build_reject_with_text(buf, 3, "ISLD", "TW", 2, 54, "D", 99,
                                                             "FIX.4.4", kTime, "Other")),
              std::string{"8=FIX.4.4\x01" "9=83\x01" "35=3\x01" "34=3\x01" "49=ISLD\x01" "52=20240101-00:00:00.000\x01" "56=TW\x01" "45=2\x01" "371=54\x01" "372=D\x01" "373=99\x01" "58=Other\x01" "10=192\x01"});
    // A negative reason, a tag of 0, an empty MsgType and an empty Text.
    EXPECT_EQ(text_of(fixpp::session::build_reject_with_text(buf, 4, "ISLD", "TW", 3, 0, "", -5,
                                                             "FIX.4.0", kTime, "")),
              std::string{"8=FIX.4.0\x01" "9=60\x01" "35=3\x01" "34=4\x01" "49=ISLD\x01" "52=20240101-00:00:00.000\x01" "56=TW\x01" "45=3\x01" "373=0\x01" "10=106\x01"});
    // Reason 0 with a tag and an empty MsgType, through build_reject.
    EXPECT_EQ(text_of(fixpp::session::build_reject(buf, 5, "ISLD", "TW", 4, 371, "", 0, "FIXT.1.1",
                                                    kTime)),
              std::string{"8=FIXT.1.1\x01" "9=68\x01" "35=3\x01" "34=5\x01" "49=ISLD\x01" "52=20240101-00:00:00.000\x01" "56=TW\x01" "45=4\x01" "371=371\x01" "373=0\x01" "10=058\x01"});
}

// ── Phase 3 (tasks.md T031 to T035): a veto and an unsupported MsgType carry the reason FIX names
// ──

namespace {

Version const& version_named(std::string_view label) {
    for (Version const& v : kVersions) {
        if (label == v.label) return v;
    }
    ADD_FAILURE() << "no version " << label;
    return kVersions[0];
}

// The store's +1 for the inbound direction, at or after `at` in the Scene's store log.
::testing::AssertionResult advance_persisted(rg::Scene const& s, std::size_t at) {
    using fixpp::test_support::store_op;
    using fixpp::test_support::StoreCall;
    auto const* const persist = s.log->first_after(at, [](StoreCall const& c) {
        return c.op == store_op::next_seqnum && c.dir == fixpp::session::direction_t::inbound &&
               c.increment;
    });
    if (persist == nullptr) return ::testing::AssertionFailure() << "the +1 was not persisted";
    if (!persist->returned() || persist->error.has_value()) {
        return ::testing::AssertionFailure() << "the persist failed";
    }
    return ::testing::AssertionSuccess();
}

// A Scene on `v` with no Application, validation off, and the persistent recording store.
std::unique_ptr<rg::Scene> no_app_scene(Version const& v) {
    return version_scene(
        v, [](fixpp::session::SessionConfig& c) { c.validate_inbound_messages = false; },
        rg::Options{.validate = true, .recording_store = true, .recording_store_persistent = true},
        /*with_app=*/false);
}

}  // namespace

// [RED-first] tasks.md T031 (class row 17; User Story 1 scenario 6; contract C-3.1): a TestRequest
// at N vetoed with wire_field_value_out_of_range draws one Reject, 45=N, 372=1, 373=5, no 371 and
// no 58 (FIX.4.4 drops nothing and the veto site has no Text); no Heartbeat; NextNumIn N + 1;
// Active.
TEST(Refusal108, AdminVeto_ReasonFromError) {
    Version const& v = version_named("FIX44");
    auto app = std::make_shared<VetoApp>("1", fixpp::core::error::wire_field_value_out_of_range);
    auto s = version_scene(v, {}, rg::Options{.validate = true, .app = app});
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(vframe(v, *s, "1", n, "112=TR\x01"));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(app->vetoes, 1) << "fromAdmin did not veto the TestRequest";
    auto const rejects = s->of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the veto drew " << s->written(mark);
    EXPECT_EQ(s->sent.size() - mark, 1U) << "the veto drew " << s->written(mark);
    EXPECT_TRUE(s->of_type("0", mark).empty()) << "a Heartbeat answered the vetoed TestRequest";
    std::string const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << "RefSeqNum(45): " << rj;
    EXPECT_EQ(rg::field(rj, 372), "1") << "RefMsgType(372): " << rj;
    EXPECT_EQ(rg::field(rj, 373), "5") << "SessionRejectReason(373): " << rj;
    EXPECT_FALSE(has_field(rj, 371)) << "RefTagID(371): " << rj;
    EXPECT_FALSE(has_field(rj, 58)) << "Text(58): " << rj;
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// [RED-first] tasks.md T031: a veto with an error the reason map does not name: 373=99 and no 58
// on FIX.4.4; on FIX.4.2 and FIX.4.3, whose 373 enumerations lack 99, no 373 and Text "Other"
// (contract C-1.2, spec D-10). 45=N, 372=1, no 371, NextNumIn N + 1, Active.
TEST(Refusal108, AdminVeto_UnmappedError_Reason99) {
    for (std::string_view const label : {"FIX44", "FIX43", "FIX42"}) {
        SCOPED_TRACE(label);
        Version const& v = version_named(label);
        auto app = std::make_shared<VetoApp>("1", fixpp::core::error::app_do_not_send);
        auto s = version_scene(v, {}, rg::Options{.validate = true, .app = app});
        ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
        seqnum_t const n = s->next_in();
        auto const mark = s->sent.size();
        (void)s->feed(vframe(v, *s, "1", n, "112=TR\x01"));
        auto const rejects = s->of_type("3", mark);
        ASSERT_EQ(rejects.size(), 1U) << "the veto drew " << s->written(mark);
        std::string const& rj = rejects.front();
        EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << rj;
        EXPECT_EQ(rg::field(rj, 372), "1") << rj;
        EXPECT_FALSE(has_field(rj, 371)) << rj;
        if (label == "FIX44") {
            EXPECT_EQ(rg::field(rj, 373), "99") << "SessionRejectReason(373): " << rj;
            EXPECT_FALSE(has_field(rj, 58)) << "Text(58): " << rj;
        } else {
            EXPECT_FALSE(has_field(rj, 373)) << "SessionRejectReason(373): " << rj;
            EXPECT_EQ(rg::field(rj, 58), "Other") << "Text(58): " << rj;
        }
        EXPECT_EQ(s->next_in(), n + 1);
        EXPECT_EQ(s->state(), fsm_state::Active);
    }
}

// [RED-first] tasks.md T032 (row 25; contract C-3.1): a Logout at NextNumIn vetoed with
// wire_field_value_out_of_range: the best-effort Reject carries 373=5, 45 = the Logout's number,
// 372=5 and no 371. FIX.4.2 on the minimal dictionary, which keeps every field.
TEST(Refusal108, LogoutVeto_RejectCarriesReason) {
    auto app = std::make_shared<VetoApp>("5", fixpp::core::error::wire_field_value_out_of_range);
    rg::Scene s{rg::Options{.app = app}};
    ASSERT_TRUE(s.open_to_active());
    seqnum_t const n = s.next_in();
    auto const mark = s.sent.size();
    (void)s.feed(s.logout(n));
    EXPECT_EQ(app->vetoes, 1) << "fromAdmin did not veto the Logout";
    auto const rejects = s.of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the veto drew " << s.written(mark);
    std::string const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << rj;
    EXPECT_EQ(rg::field(rj, 372), "5") << rj;
    EXPECT_EQ(rg::field(rj, 373), "5") << "SessionRejectReason(373): " << rj;
    EXPECT_FALSE(has_field(rj, 371)) << rj;
}

// [RED-first] tasks.md T032 (row 26; contract C-3.1; research D4): a too-high Logout at 5 vetoed
// with wire_field_value_out_of_range sets 103's mark with its veto; a too-low NewOrderSingle at 1
// then ends the session and its ending claims the mark. The owed Reject, after that ending's
// Logout as 107 routes it, carries 373=5, 45=5, 372=5 and no 371.
TEST(Refusal108, MarkVeto_OwedRejectCarriesReason) {
    auto app = std::make_shared<VetoApp>("5", fixpp::core::error::wire_field_value_out_of_range);
    rg::Scene s{rg::Options{.app = app, .logout_timeout_ms = 2000}};
    ASSERT_TRUE(s.open_to_active());
    ASSERT_EQ(s.next_in(), 2U) << "setup: NextNumIn";
    (void)s.feed(s.logout(5));
    ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), kMarkPending)
        << "setup: no pending mark";
    ASSERT_EQ(app->vetoes, 1) << "setup: the mark's fromAdmin did not veto";
    auto const mark = s.sent.size();
    (void)s.feed(s.order(1));
    auto const rejects = s.of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the ending drew " << s.written(mark);
    std::string const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 45), "5") << rj;
    EXPECT_EQ(rg::field(rj, 372), "5") << rj;
    EXPECT_EQ(rg::field(rj, 373), "5") << "SessionRejectReason(373): " << rj;
    EXPECT_FALSE(has_field(rj, 371)) << rj;
    // 107's order: the ending's Logout, then the owed Reject.
    auto const logouts = s.of_type("5", mark);
    ASSERT_EQ(logouts.size(), 1U) << "the ending drew " << s.written(mark);
    std::size_t at_logout = 0;
    std::size_t at_reject = 0;
    for (std::size_t i = mark; i < s.sent.size(); ++i) {
        if (rg::field(s.sent[i], 35) == "5") at_logout = i;
        if (rg::field(s.sent[i], 35) == "3") at_reject = i;
    }
    EXPECT_LT(at_logout, at_reject)
        << "the Reject was written before the Logout: " << s.written(mark);
}

// [RED-first] tasks.md T033 (row 19; FR-015; contract C-3.5): a Reset-mode SequenceReset at N with
// NewSeqNo N + 5, vetoed with wire_field_value_out_of_range: the reset is not applied and N is not
// consumed (NextNumIn stays N); the Reject carries 373=5, 45=N, 372=4, no 371; Active.
TEST(Refusal108, SequenceResetVeto_DerivedReason_NotApplied) {
    auto app = std::make_shared<VetoApp>("4", fixpp::core::error::wire_field_value_out_of_range);
    rg::Scene s{rg::Options{.app = app}};
    ASSERT_TRUE(s.open_to_active());
    seqnum_t const n = s.next_in();
    auto const mark = s.sent.size();
    (void)s.feed(s.sequence_reset(n, n + 5));
    EXPECT_EQ(app->vetoes, 1) << "fromAdmin did not veto the SequenceReset";
    auto const rejects = s.of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the veto drew " << s.written(mark);
    EXPECT_EQ(s.sent.size() - mark, 1U) << "the veto drew " << s.written(mark);
    std::string const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << rj;
    EXPECT_EQ(rg::field(rj, 372), "4") << rj;
    EXPECT_EQ(rg::field(rj, 373), "5") << "SessionRejectReason(373): " << rj;
    EXPECT_FALSE(has_field(rj, 371)) << rj;
    EXPECT_EQ(s.next_in(), n) << "the reset was applied or N consumed";
    EXPECT_EQ(s.state(), fsm_state::Active);
}

// [RED-first] tasks.md T034 (row 23; FR-007; contract C-5.1): no Application, validation off,
// FIX.4.4: a MsgType the judging dictionary does not define draws Reject 45=N, 372=ZZ, 373=11, no
// 371, no 58; consumed and persisted; Active.
TEST(Refusal108, Unsupported_Undefined_Reason11) {
    Version const& v = version_named("FIX44");
    auto s = no_app_scene(v);
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    seqnum_t const n = s->next_in();
    s->log->arm();
    auto const at = s->log->mark();
    auto const mark = s->sent.size();
    (void)s->feed(vframe(v, *s, "ZZ", n));
    auto const rejects = s->of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the frame drew " << s->written(mark);
    EXPECT_EQ(s->sent.size() - mark, 1U) << "the frame drew " << s->written(mark);
    std::string const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << rj;
    EXPECT_EQ(rg::field(rj, 372), "ZZ") << rj;
    EXPECT_EQ(rg::field(rj, 373), "11") << "SessionRejectReason(373): " << rj;
    EXPECT_FALSE(has_field(rj, 371)) << rj;
    EXPECT_FALSE(has_field(rj, 58)) << rj;
    EXPECT_EQ(s->next_in(), n + 1) << "not consumed";
    EXPECT_TRUE(advance_persisted(*s, at));
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// [RED-first] tasks.md T034: no Application, validation off: a NewOrderSingle, which every judging
// dictionary defines, draws a BusinessMessageReject 35=j with 45=N, 372=D, 380=3 on FIX.4.2 and
// above, FIXT.1.1 included; consumed and persisted; Active.
TEST(Refusal108, Unsupported_Defined_Bmr380Is3) {
    for (std::string_view const label : {"FIX42", "FIX43", "FIX44", "FIXT11", "FIXT11_FIX50SP2"}) {
        SCOPED_TRACE(label);
        Version const& v = version_named(label);
        auto s = no_app_scene(v);
        ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
        seqnum_t const n = s->next_in();
        s->log->arm();
        auto const at = s->log->mark();
        auto const mark = s->sent.size();
        (void)s->feed(vframe(v, *s, "D", n, "11=ORD1\x01"));
        auto const bmrs = s->of_type("j", mark);
        ASSERT_EQ(bmrs.size(), 1U) << "the frame drew " << s->written(mark);
        EXPECT_EQ(s->sent.size() - mark, 1U) << "the frame drew " << s->written(mark);
        std::string const& bmr = bmrs.front();
        EXPECT_EQ(rg::field(bmr, 45), std::to_string(n)) << bmr;
        EXPECT_EQ(rg::field(bmr, 372), "D") << bmr;
        EXPECT_EQ(rg::field(bmr, 380), "3") << "BusinessRejectReason(380): " << bmr;
        EXPECT_EQ(s->next_in(), n + 1) << "not consumed";
        EXPECT_TRUE(advance_persisted(*s, at));
        EXPECT_EQ(s->state(), fsm_state::Active);
    }
}

// [RED-first] tasks.md T034: below FIX.4.2 there is no BusinessMessageReject: the same
// NewOrderSingle draws a Reject in C-1's shape for those tables, 45=N and Text "Unsupported message
// type" only; consumed and persisted; Active.
TEST(Refusal108, Unsupported_Fix41_TextReject) {
    for (std::string_view const label : {"FIX41", "FIX40"}) {
        SCOPED_TRACE(label);
        Version const& v = version_named(label);
        auto s = no_app_scene(v);
        ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
        seqnum_t const n = s->next_in();
        s->log->arm();
        auto const at = s->log->mark();
        auto const mark = s->sent.size();
        (void)s->feed(vframe(v, *s, "D", n, "11=ORD1\x01"));
        auto const rejects = s->of_type("3", mark);
        ASSERT_EQ(rejects.size(), 1U) << "the frame drew " << s->written(mark);
        EXPECT_EQ(s->sent.size() - mark, 1U) << "the frame drew " << s->written(mark);
        std::string const& rj = rejects.front();
        EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << rj;
        EXPECT_EQ(rg::field(rj, 58), "Unsupported message type") << "Text(58): " << rj;
        EXPECT_FALSE(has_field(rj, 371)) << rj;
        EXPECT_FALSE(has_field(rj, 372)) << rj;
        EXPECT_FALSE(has_field(rj, 373)) << rj;
        EXPECT_EQ(s->next_in(), n + 1) << "not consumed";
        EXPECT_TRUE(advance_persisted(*s, at));
        EXPECT_EQ(s->state(), fsm_state::Active);
    }
}

// [RED-first] tasks.md T035 (row 24b; contract C-5.2; spec D-12): a Logon at N in Active with no
// Application draws a Reject with reason 99: 373=99 and no 58 on FIX.4.4; no 373 and Text "Other"
// on FIX.4.2 and FIX.4.3. 45=N, 372=A, no 371; the session stays Active.
TEST(Refusal108, DupLogonNoApplication_Reason99) {
    for (std::string_view const label : {"FIX44", "FIX43", "FIX42"}) {
        SCOPED_TRACE(label);
        Version const& v = version_named(label);
        auto s = version_scene(v, {}, rg::Options{.validate = true}, /*with_app=*/false);
        ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
        seqnum_t const n = s->next_in();
        auto const mark = s->sent.size();
        (void)s->feed(vframe(v, *s, "A", n,
                             "98=0\x01"
                             "108=30\x01"));
        auto const rejects = s->of_type("3", mark);
        ASSERT_EQ(rejects.size(), 1U) << "the Logon drew " << s->written(mark);
        std::string const& rj = rejects.front();
        EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << rj;
        EXPECT_EQ(rg::field(rj, 372), "A") << rj;
        EXPECT_FALSE(has_field(rj, 371)) << rj;
        if (label == "FIX44") {
            EXPECT_EQ(rg::field(rj, 373), "99") << "SessionRejectReason(373): " << rj;
            EXPECT_FALSE(has_field(rj, 58)) << "Text(58): " << rj;
        } else {
            EXPECT_FALSE(has_field(rj, 373)) << "SessionRejectReason(373): " << rj;
            EXPECT_EQ(rg::field(rj, 58), "Other") << "Text(58): " << rj;
        }
        EXPECT_EQ(s->state(), fsm_state::Active);
    }
}

// [pin] tasks.md T035 (row 24a, OUT; F-3): with an Application registered, a Logon at N in Active
// is delivered to fromApp once, no Reject is written, N is consumed and the session stays Active.
TEST(Refusal108, Row24a_DupLogonWithApplication_DeliveredToFromApp) {
    rg::Scene s;
    ASSERT_TRUE(s.open_to_active());
    seqnum_t const n = s.next_in();
    auto const delivered = s.app->delivered.size();
    auto const mark = s.sent.size();
    (void)s.feed(s.logon(n));
    EXPECT_EQ(s.app->delivered.size(), delivered + 1) << "the Logon did not reach fromApp";
    EXPECT_TRUE(s.of_type("3", mark).empty()) << "the Logon drew " << s.written(mark);
    EXPECT_EQ(s.next_in(), n + 1);
    EXPECT_EQ(s.state(), fsm_state::Active);
}
