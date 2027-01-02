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
#include <cstdlib>
#include <cstring>
#include <fixpp/core/error.hpp>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/version_registry.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <fixpp/log/record.hpp>
#include <fixpp/session/admin_messages.hpp>
#include <fixpp/session/application.hpp>
#include <fixpp/session/direction.hpp>
#include <fixpp/session/seqnum.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <fixpp/wire/offset_table.hpp>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <memory_resource>
#include <optional>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "session/plain_engine_rig.hpp"
#include "session/resend_gap_scene.hpp"
#include "session/scan_frame_header.hpp"
#include "session/test_099_fixt_support.hpp"
#include "session/test_104_rigs.hpp"
#include "session/test_105_support.hpp"
#include "support/log_capture.hpp"
#include "support/r2_wait_reading.hpp"
#include "support/recording_store.hpp"
#include "support/seqnum_manager_test_access.hpp"
#include "support/session_executor_of.hpp"
#include "support/session_test_access.hpp"
#include "support/toml_106_bundle.hpp"
#include "support/validation_test_dictionary.hpp"

namespace {

namespace rg = fixpp::test_support::resend_gap;
using fixpp::session::fsm_state;
using fixpp::session::seqnum_t;
using fixpp::session::session_test_access;

// Counts fromAdmin calls by MsgType and accepts every one, but those of veto_type when it is set.
class FromAdminCounter final : public rg::GapApp {
public:
    std::vector<std::string> from_admin_types;
    std::string veto_type;
    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        from_admin_types.emplace_back(msg.msg_type());
        if (!veto_type.empty() && msg.msg_type() == veto_type) {
            return std::unexpected(fixpp::core::error::app_do_not_send);
        }
        return {};
    }
    // Called inside onLogout when set (the Disconnected edge out of Active).
    std::function<void()> on_logout;
    void onLogout(const fixpp::session::SessionId& /*id*/) override {
        if (on_logout) on_logout();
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

    using fixpp::test_support::store_op;
    using fixpp::test_support::StoreCall;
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
        t099::adopt_fixture_routes(*s->session, t099::Fixture{.registry = t099::shared_registry(),
                                                              .session_dict = dict_of(v)});
    }
    return s;
}

// `body` framed: 8 and 9 ahead of it, 10 after it.
std::string seal(std::string_view begin_string, std::string const& body) {
    std::string full = "8=" + std::string{begin_string} + "\x01" +
                       "9=" + std::to_string(body.size()) + "\x01" + body;
    unsigned int cs = 0;
    for (unsigned char const c : full) cs += c;
    std::array<char, 8> csbuf{};
    std::snprintf(csbuf.data(), csbuf.size(), "%03u", cs & 0xFFU);
    return full + "10=" + csbuf.data() + "\x01";
}

std::vector<std::byte> bytes_of(std::string const& frame) {
    std::vector<std::byte> out(frame.size());
    std::memcpy(out.data(), frame.data(), frame.size());
    return out;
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
    return bytes_of(seal(v.begin_string, body));
}

// The same frame as vframe's from the peer, with TargetCompID(56) left out.
std::vector<std::byte> vframe_no56(Version const& v, rg::Scene const& s, std::string_view msg_type,
                                   std::uint32_t seq) {
    std::string body = "35=" + std::string{msg_type} + "\x01";
    body += "34=" + std::to_string(seq) + "\x01";
    body += "49=TW\x01";
    body += "52=" + s.sending_time() + "\x01";
    return bytes_of(seal(v.begin_string, body));
}

// A PossDup frame on v from the peer: 35, 34, 43=Y, 49, then pre, then SendingTime(52) as given
// (absent when nullopt), 56, then OrigSendingTime(122) as given (absent when nullopt), then extra.
std::vector<std::byte> pd_frame(Version const& v, std::string_view msg_type, seqnum_t seq,
                                std::optional<std::string> const& f52,
                                std::optional<std::string> const& f122, std::string_view pre = {},
                                std::string_view extra = {}) {
    std::string body = "35=" + std::string{msg_type} + "\x01";
    body += "34=" + std::to_string(seq) + "\x01";
    body += "43=Y\x01";
    body += "49=TW\x01";
    body += std::string{pre};
    if (f52) body += "52=" + *f52 + "\x01";
    body += "56=ISLD\x01";
    if (f122) body += "122=" + *f122 + "\x01";
    body += std::string{extra};
    return bytes_of(seal(v.begin_string, body));
}

// open(), then the peer's Logon at 1: Active, NextNumIn 2.
[[nodiscard]] bool version_active(rg::Scene& s, Version const& v) {
    auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                              s.session->open(), asio::use_future);
    if (!s.pump_until([&] { return rg::Scene::ready(fut); }) || !fut.get().has_value()) {
        return false;
    }
    (void)s.feed(vframe(v, s, "A", 1,
                        v.fixt ? std::string_view{"98=0\x01"
                                                  "108=30\x01"
                                                  "1137=9\x01"}
                               : std::string_view{"98=0\x01"
                                                  "108=30\x01"}));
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
//     type" (contract C-5.1);
//   - Phase 4a (T044): the validate gate's empty value (Symbol(55)= on a NewOrderSingle: reason 4,
//     RefTagID 55) and its format failure (BeginSeqNo(7)=X on a ResendRequest: reason 6, RefTagID
//     7);
//   - Phase 6 (T061): an inbound Reject its Application's fromAdmin vetoes with an error the reason
//     map does not name (reason 99, RefMsgType 3, no RefTagID, no site Text);
//   - Phase 7 (T070): an in-sequence GapFill its Application's fromAdmin vetoes the same way
//     (reason 99, RefMsgType 4, no RefTagID, no site Text).
enum class KindMode : std::uint8_t {
    gate,
    refuse,
    veto,
    undefined_type,
    unsupported_type,
    gate_empty,
    gate_format,
    veto_reject,
    veto_gap_fill,
    comp_id,
    absent_comp_id,
    poss_dup_bad_122,
    poss_dup_bad_52
};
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
const RejectKind kGateEmpty{"gate_empty",
                            4,
                            55,
                            "D",
                            "Tag specified without a value",
                            "Tag specified without a value",
                            KindMode::gate_empty};
const RejectKind kGateFormat{"gate_format",
                             6,
                             7,
                             "2",
                             "Incorrect data format for value",
                             "Incorrect data format for value",
                             KindMode::gate_format};
const RejectKind kVetoReject99{"veto_reject_99", 99, 0, "3", "", "Other", KindMode::veto_reject};
const RejectKind kVetoGapFill99{"veto_gap_fill_99",     99, 0, "4", "", "Other",
                                KindMode::veto_gap_fill};
// Phase 8b (tasks.md T078): a Heartbeat whose SenderCompID(49) is not the peer's draws Reject 9
// naming 49, then the identity Logout, so it joins T020's kinds only (T019's cell counts one
// frame).
const RejectKind kCompId9{"comp_id_9",      9, 49, "0", "CompID problem", "CompID problem",
                          KindMode::comp_id};
// Phase 10 (tasks.md T097): a Heartbeat without TargetCompID(56), on a session without a validator
// so that step 5c answers it: Reject 1 naming 56. It joins T020's kinds only, as kCompId9 does.
const RejectKind kAbsent1{
    "absent_comp_id_1",      1, 56, "0", "Required tag missing", "Required tag missing",
    KindMode::absent_comp_id};
// Phase 11 (tasks.md T105): a PossDup Logout whose OrigSendingTime(122), or whose SendingTime(52),
// is not a time, on a session without a validator: stage 1's Reject 6. T020's kinds only.
const RejectKind kPossDup122Bad6{
    "poss_dup_122_bad_6",      6, 122, "5", "", "Incorrect data format for value",
    KindMode::poss_dup_bad_122};
const RejectKind kPossDup52Bad6{
    "poss_dup_52_bad_6",      6, 52, "5", "", "Incorrect data format for value",
    KindMode::poss_dup_bad_52};
// The kinds a tree may write no reply for last (the unsupported kind, then the later phases'):
// their reply-count ASSERT ends the loop, so every kind before them is still read.
const RejectKind* const kKinds[] = {&kGateEnum,    &kOrder,        &kVeto99,
                                    &kUndefined11, &kGateEmpty,    &kGateFormat,
                                    &kUnsupported, &kVetoReject99, &kVetoGapFill99};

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
        case KindMode::veto_reject:
            return version_scene(v, tweak,
                                 rg::Options{.validate = true,
                                             .app = std::make_shared<VetoApp>(
                                                 "3", fixpp::core::error::app_do_not_send)});
        case KindMode::veto_gap_fill:
            return version_scene(v, tweak,
                                 rg::Options{.validate = true,
                                             .app = std::make_shared<VetoApp>(
                                                 "4", fixpp::core::error::app_do_not_send)});
        case KindMode::absent_comp_id:
        case KindMode::poss_dup_bad_122:
        case KindMode::poss_dup_bad_52:
            return version_scene(v, [&tweak](fixpp::session::SessionConfig& c) {
                if (tweak) tweak(c);
                c.validate_inbound_messages = false;
            });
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
        case KindMode::gate_empty:
        case KindMode::gate_format:
        case KindMode::comp_id:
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
        case KindMode::gate_empty:
            return vframe(v, s, "D", n, "55=\x01");
        case KindMode::gate_format:
            return vframe(v, s, "2", n,
                          "7=X\x01"
                          "16=0\x01");
        case KindMode::veto_reject:
            return vframe(v, s, "3", n, "45=1\x01");
        case KindMode::veto_gap_fill:
            return vframe(v, s, "4", n,
                          "123=Y\x01"
                          "36=" +
                              std::to_string(n + 5) + "\x01");
        case KindMode::comp_id:
            return vframe(v, s, "0", n, {}, "XX");
        case KindMode::absent_comp_id:
            return vframe_no56(v, s, "0", n);
        case KindMode::poss_dup_bad_122:
            return pd_frame(v, "5", n, s.sending_time(), "NOT-A-TIME");
        case KindMode::poss_dup_bad_52:
            return pd_frame(v, "5", n, "20261301-99:99:99", s.sending_time());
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

// ── tasks.md T145: the pair cell's kinds beyond KindMode's, one per Reject frame shape no kind
// above writes (which of 371, 372 and 58 the site gives, and its 373), each by its real route ──

// A frame on `v` from the peer with MsgType `type`, number `n`, SendingTime `s52`, then `extra`;
// SenderCompID(49) `sender`, TargetCompID(56) left out when `with_56` is false.
std::vector<std::byte> pair_frame(Version const& v, std::string_view type, seqnum_t n,
                                  std::string_view s52, std::string_view extra = {},
                                  std::string_view sender = "TW", bool with_56 = true) {
    std::string body = "35=" + std::string{type} + "\x01";
    body += "34=" + std::to_string(n) + "\x01";
    body += "49=" + std::string{sender} + "\x01";
    body += "52=" + std::string{s52} + "\x01";
    if (with_56) body += "56=ISLD\x01";
    body += std::string{extra};
    return bytes_of(seal(v.begin_string, body));
}

// A MsgType the outbound ceiling has no room for: the Reject is sent without RefMsgType(372)
// (101 D7). Its size is the ceiling's, so the frame with 372 cannot fit.
std::string const& long_type() {
    static std::string const t(4096, 'Z');
    return t;
}

struct PairKind {
    std::string name;
    int reason;             // the site's 373
    std::uint32_t ref_tag;  // the site's 371, 0 when it names none
    bool ref_msg_type;      // 372 written where the table declares it
    bool site_text;         // the site gives a Text of its own
    bool validating;
    bool with_app;
    std::shared_ptr<rg::GapApp> app;  // null: the Scene's own
    std::function<std::vector<std::byte>(Version const&, rg::Scene const&, seqnum_t)> frame;
};

std::vector<PairKind> pair_kinds() {
    using fixpp::core::error;
    using Frame = std::function<std::vector<std::byte>(Version const&, rg::Scene const&, seqnum_t)>;
    constexpr std::string_view kStale = "20200101-00:00:00";
    auto const of = [](std::string type, std::string extra) -> Frame {
        return [type, extra](Version const& v, rg::Scene const& s, seqnum_t n) {
            return pair_frame(v, type, n, s.sending_time(), extra);
        };
    };
    auto const pd = [](std::string type, std::optional<std::string> f122) -> Frame {
        return [type, f122](Version const& v, rg::Scene const& s, seqnum_t n) {
            return pd_frame(v, type, n, s.sending_time(), f122);
        };
    };
    std::vector<PairKind> ks;
    // The validate gate's and refuse_active_frame_'s, on a validating session.
    auto const gate = [&ks](std::string name, int reason, std::uint32_t tag, bool rmt, Frame f) {
        ks.push_back({std::move(name), reason, tag, rmt, true, true, true, nullptr, std::move(f)});
    };
    gate("gate_undefined_tag_0", 0, 9999, true, of("0", "9999=X\x01"));
    gate("gate_required_missing_1", 1, 112, true, of("1", ""));
    gate("gate_tag_not_for_type_2", 2, 7, true, of("0", "7=1\x01"));
    gate("gate_msg_type_11", 11, 0, true, of("ZZ", ""));
    gate("gate_empty_msg_type_11", 11, 0, false, of("", ""));
    gate("refuse_repeat_13", 13, 35, true,
         of("0",
            "35=1\x01"
            "112=TR\x01"));
    gate("refuse_repeat_13_long_type", 13, 35, false,
         of(long_type(),
            "35=1\x01"
            "112=TR\x01"));
    gate("refuse_order_14_long_type", 14, 35, false,
         of(long_type(),
            "112=TR\x01"
            "35=1\x01"));
    // Guard (3)'s: the Reject, then the ending's Logout.
    ks.push_back({"sending_time_10", 10, 52, true, false, true, true, nullptr,
                  [kStale](Version const& v, rg::Scene const&, seqnum_t n) {
                      return pair_frame(v, "0", n, kStale);
                  }});
    // A fromAdmin veto with each error the reason map names.
    struct Mapped {
        error e;
        int reason;
    };
    for (Mapped const m :
         {Mapped{error::wire_invalid_tag_number, 0}, Mapped{error::wire_required_field_missing, 1},
          Mapped{error::wire_unexpected_tag, 2}, Mapped{error::wire_field_value_empty, 4},
          Mapped{error::wire_field_value_out_of_range, 5},
          Mapped{error::wire_invalid_field_format, 6}, Mapped{error::wire_invalid_msg_type, 11},
          Mapped{error::wire_header_out_of_order, 14}}) {
        ks.push_back({"veto_mapped_" + std::to_string(m.reason), m.reason, 0, true, false, true,
                      true, std::make_shared<VetoApp>("1", m.e), of("1", "112=TR\x01")});
    }
    // The Reset-mode SequenceReset: vetoed, and with a NewSeqNo below NextNumIn.
    ks.push_back({"veto_reset_99", 99, 0, true, false, true, true,
                  std::make_shared<VetoApp>("4", error::app_do_not_send), of("4", "36=99\x01")});
    ks.push_back(
        {"reset_backward_5", 5, 36, true, false, true, true, nullptr, of("4", "36=1\x01")});
    // On a session without a validator.
    auto const nv = [&ks](std::string name, int reason, std::uint32_t tag, bool rmt, bool text,
                          Frame f, bool with_app = true) {
        ks.push_back(
            {std::move(name), reason, tag, rmt, text, false, with_app, nullptr, std::move(f)});
    };
    // Stage 1 writes no Text of its own. An empty value reaches it on a Logout only: step 5b
    // answers any other MsgType's, so its 4 has no long-type form.
    nv("poss_dup_122_absent_1", 1, 122, true, false, pd("5", std::nullopt));
    nv("poss_dup_122_absent_1_long_type", 1, 122, false, false, pd(long_type(), std::nullopt));
    nv("poss_dup_122_empty_4", 4, 122, true, false, pd("5", std::string{}));
    nv("poss_dup_122_bad_6_long_type", 6, 122, false, false,
       pd(long_type(), std::string{"NOT-A-TIME"}));
    nv("poss_dup_52_absent_1", 1, 52, true, false,
       [](Version const& v, rg::Scene const& s, seqnum_t n) {
           return pd_frame(v, "5", n, std::nullopt, s.sending_time());
       });
    nv("poss_dup_52_empty_4", 4, 52, true, false,
       [](Version const& v, rg::Scene const& s, seqnum_t n) {
           return pd_frame(v, "5", n, std::string{}, s.sending_time());
       });
    nv("empty_msg_type_4", 4, 35, false, true, of("", ""));
    nv("malformed_tag_0", 0, 0, true, true, of("0", "abc=1\x01"));
    nv("malformed_tag_0_long_type", 0, 0, false, true, of(long_type(), "abc=1\x01"));
    nv("length_data_5_long_type", 5, 95, false, true,
       of(long_type(),
          "95=\x01"
          "96=abc\x01"));
    nv("absent_comp_id_1_long_type", 1, 56, false, true,
       [](Version const& v, rg::Scene const& s, seqnum_t n) {
           return pair_frame(v, long_type(), n, s.sending_time(), {}, "TW", /*with_56=*/false);
       });
    nv("comp_id_9_long_type", 9, 49, false, true,
       [](Version const& v, rg::Scene const& s, seqnum_t n) {
           return pair_frame(v, long_type(), n, s.sending_time(), {}, "XX");
       });
    nv("sending_time_10_long_type", 10, 52, false, false,
       [kStale](Version const& v, rg::Scene const&, seqnum_t n) {
           return pair_frame(v, long_type(), n, kStale);
       });
    nv("undefined_11_long_type", 11, 0, false, false, of(long_type(), ""), /*with_app=*/false);
    return ks;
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
        ASSERT_TRUE(version_active(*s, v))
            << "setup: the session did not reach Active: " << s->written();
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
            if (tag_written) {
                EXPECT_EQ(rg::field(rj, 371), std::to_string(k->ref_tag)) << rj;
            }
            EXPECT_EQ(has_field(rj, 372), want.ref_msg_type)
                << "RefMsgType(372)'s presence: " << rj;
            if (want.ref_msg_type) {
                EXPECT_EQ(rg::field(rj, 372), k->ref_msg_type) << rj;
            }
            EXPECT_EQ(has_field(rj, 373), want.reason)
                << "SessionRejectReason(373)'s presence: " << rj;
            if (want.reason) {
                EXPECT_EQ(rg::field(rj, 373), std::to_string(k->reason)) << rj;
            }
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
// empty list cannot pass. pair_kinds() adds a kind per frame shape kKinds' do not write. Each
// Reject is held to the shape its kind names, so a misrouted frame cannot stand for its kind.
TEST_P(Refusal108, FixppPair_NoRejectOfOwnReject) {
    Version const& v = GetParam();
    auto peer = version_scene(v, [](fixpp::session::SessionConfig& c) {
        c.sender_comp_id = "TW";
        c.target_comp_id = "ISLD";
        c.role = fixpp::session::session_role::acceptor;
    });
    {
        auto fut =
            asio::co_spawn(fixpp::test_support::session_executor_of(*peer->session, peer->ioc),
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
    std::vector<RejectKind const*> kinds{std::begin(kKinds), std::end(kKinds)};
    kinds.push_back(&kCompId9);
    kinds.push_back(&kAbsent1);
    kinds.push_back(&kPossDup122Bad6);
    kinds.push_back(&kPossDup52Bad6);
    auto const peer_accepts = [&peer](std::string const& rj) {
        auto const verdict = session_test_access::validate_inbound_reason(
            *peer->session, std::as_bytes(std::span{rj.data(), rj.size()}),
            fixpp::session::detail::FrameHeader{});
        EXPECT_EQ(verdict.first, -1)
            << "the receiving gate refused the reply: reason " << verdict.first << ", RefTagID "
            << verdict.second << ": " << rj;
    };
    // The Reject has the shape its kind names (C-1.3, C-1.2), so the kind's own route wrote it.
    auto const has_shape = [&v](std::string const& rj, int reason, std::uint32_t ref_tag,
                                bool ref_msg_type, bool site_text) {
        Shape const want = c13_shape(v, reason);
        EXPECT_TRUE(has_field(rj, 45)) << rj;
        EXPECT_EQ(rg::field(rj, 371),
                  want.ref_tag && ref_tag > 0 ? std::to_string(ref_tag) : std::string{})
            << "RefTagID(371): " << rj;
        EXPECT_EQ(has_field(rj, 372), want.ref_msg_type && ref_msg_type)
            << "RefMsgType(372)'s presence: " << rj;
        EXPECT_EQ(rg::field(rj, 373), want.reason ? std::to_string(reason) : std::string{})
            << "SessionRejectReason(373): " << rj;
        EXPECT_EQ(has_field(rj, 58), site_text || !want.ref_tag || !want.reason)
            << "Text(58)'s presence: " << rj;
    };
    for (RejectKind const* k : kinds) {
        SCOPED_TRACE(std::string{v.label} + " " + k->name);
        auto s = kind_scene(*k, v);
        ASSERT_TRUE(version_active(*s, v))
            << "setup: the session did not reach Active: " << s->written();
        auto const mark = s->sent.size();
        (void)s->feed(kind_frame(*k, v, *s, s->next_in()));
        auto const replies = s->of_type(reply_type(*k, v), mark);
        ASSERT_EQ(replies.size(), 1U) << "the kind wrote no reply: " << s->written(mark);
        if (reply_type(*k, v) == "3") {
            has_shape(replies.front(), k->reason, k->ref_tag, /*ref_msg_type=*/true,
                      *k->site_text != '\0');
        }
        peer_accepts(replies.front());
    }
    for (PairKind const& k : pair_kinds()) {
        SCOPED_TRACE(std::string{v.label} + " " + k.name);
        rg::Options opt{.validate = true};
        if (k.app) opt.app = k.app;
        auto s = version_scene(
            v,
            [&k](fixpp::session::SessionConfig& c) { c.validate_inbound_messages = k.validating; },
            opt, k.with_app);
        ASSERT_TRUE(version_active(*s, v))
            << "setup: the session did not reach Active: " << s->written();
        auto const mark = s->sent.size();
        (void)s->feed(k.frame(v, *s, s->next_in()));
        auto const replies = s->of_type("3", mark);
        EXPECT_EQ(replies.size(), 1U) << "the kind wrote " << replies.size() << " Rejects";
        if (replies.size() != 1U) continue;
        has_shape(replies.front(), k.reason, k.ref_tag, k.ref_msg_type, k.site_text);
        peer_accepts(replies.front());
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
    EXPECT_EQ(
        text_of(fixpp::session::build_reject(buf, 2, "ISLD", "TW", 1, 0, "0", 3, "FIX.4.2", kTime)),
        std::string{"8=FIX.4.2\x01"
                    "9=66\x01"
                    "35=3\x01"
                    "34=2\x01"
                    "49=ISLD\x01"
                    "52=20240101-00:00:00.000\x01"
                    "56=TW\x01"
                    "45=1\x01"
                    "372=0\x01"
                    "373=3\x01"
                    "10=123\x01"});
    // Reason 99 with a Text and a tag.
    EXPECT_EQ(text_of(fixpp::session::build_reject_with_text(buf, 3, "ISLD", "TW", 2, 54, "D", 99,
                                                             "FIX.4.4", kTime, "Other")),
              std::string{"8=FIX.4.4\x01"
                          "9=83\x01"
                          "35=3\x01"
                          "34=3\x01"
                          "49=ISLD\x01"
                          "52=20240101-00:00:00.000\x01"
                          "56=TW\x01"
                          "45=2\x01"
                          "371=54\x01"
                          "372=D\x01"
                          "373=99\x01"
                          "58=Other\x01"
                          "10=192\x01"});
    // A negative reason, a tag of 0, an empty MsgType and an empty Text.
    EXPECT_EQ(text_of(fixpp::session::build_reject_with_text(buf, 4, "ISLD", "TW", 3, 0, "", -5,
                                                             "FIX.4.0", kTime, "")),
              std::string{"8=FIX.4.0\x01"
                          "9=60\x01"
                          "35=3\x01"
                          "34=4\x01"
                          "49=ISLD\x01"
                          "52=20240101-00:00:00.000\x01"
                          "56=TW\x01"
                          "45=3\x01"
                          "373=0\x01"
                          "10=106\x01"});
    // Reason 0 with a tag and an empty MsgType, through build_reject.
    EXPECT_EQ(text_of(fixpp::session::build_reject(buf, 5, "ISLD", "TW", 4, 371, "", 0, "FIXT.1.1",
                                                   kTime)),
              std::string{"8=FIXT.1.1\x01"
                          "9=68\x01"
                          "35=3\x01"
                          "34=5\x01"
                          "49=ISLD\x01"
                          "52=20240101-00:00:00.000\x01"
                          "56=TW\x01"
                          "45=4\x01"
                          "371=371\x01"
                          "373=0\x01"
                          "10=058\x01"});
}

// [pin] contract C-1.6: the public builders' error in a buffer too small for the frame, for every
// length below the frame's, and the frame in a buffer of exactly its size.
TEST(Refusal108, PublicBuildRejectWithText_TinyBuffer) {
    struct In {
        const char* name;
        int tag;
        std::string_view msg_type;
        int reason;
        std::string_view text;
        std::string_view frame;
    };
    In const ins[] = {
        {"every_field", 54, "D", 99, "Other",
         "8=FIX.4.4\x01"
         "9=83\x01"
         "35=3\x01"
         "34=3\x01"
         "49=ISLD\x01"
         "52=20240101-00:00:00.000\x01"
         "56=TW\x01"
         "45=2\x01"
         "371=54\x01"
         "372=D\x01"
         "373=99\x01"
         "58=Other\x01"
         "10=192\x01"},
        {"required_only", 0, "", -5, "",
         "8=FIX.4.4\x01"
         "9=60\x01"
         "35=3\x01"
         "34=3\x01"
         "49=ISLD\x01"
         "52=20240101-00:00:00.000\x01"
         "56=TW\x01"
         "45=2\x01"
         "373=0\x01"
         "10=108\x01"},
    };
    for (In const& in : ins) {
        SCOPED_TRACE(in.name);
        std::vector<std::byte> buf(in.frame.size());
        auto const build = [&](std::size_t len) {
            return fixpp::session::build_reject_with_text(
                std::span{buf}.first(len), 3, "ISLD", "TW", 2, in.tag, in.msg_type, in.reason,
                "FIX.4.4", "20240101-00:00:00.000", in.text);
        };
        for (std::size_t len = 0; len < in.frame.size(); ++len) {
            auto const r = build(len);
            ASSERT_FALSE(r.has_value()) << "a frame in " << len << " bytes";
            EXPECT_EQ(r.error(), fixpp::core::error::wire_field_value_truncated) << len;
        }
        auto const r = build(in.frame.size());
        ASSERT_TRUE(r.has_value());
        EXPECT_EQ((std::string_view{reinterpret_cast<const char*>(r->data()), r->size()}),
                  in.frame);
    }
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

// [control; teeth M-20] (data-model E-2): on a FIXT session the Reject is shaped by the transport
// table, not by the session dictionary's. Here the session dictionary is FIX50SP2 with an overlay
// that defines a MsgType 3 declaring neither RefTagID(371) nor SessionRejectReason(373); FIXT11
// declares both. A TestRequest without TestReqID(112) draws Reject 1 naming 112, with no Text of
// the shaping step's.
TEST(Refusal108, RejectShape_Fixt_SessionDictionaryWithItsOwnMsgType3_JudgedByTransport) {
    auto const dict = t099::overlay_on(
        "FIX50SP2.xml",
        "<fix type='FIX' major='5' minor='0' servicepack='2'><messages>"
        "<message name='Reject' msgtype='3' msgcat='admin'>"
        "<field name='RefSeqNum' required='Y' /><field name='RefMsgType' required='N' />"
        "<field name='Text' required='N' /></message></messages></fix>");
    auto const table = dict->as_table_view();
    auto const own = table.valid_tags_for("3");
    ASSERT_TRUE(own.found()) << "setup: the session dictionary defines no MsgType 3";
    ASSERT_FALSE(own.contains(371) || own.contains(373)) << "setup: it declares 371 or 373";
    auto const registry = t099::make_registry({t099::fixt11(), t099::fix50sp2()});
    rg::Scene s{rg::Options{.validate = true}};
    s.cfg.begin_string = "FIXT.1.1";
    s.cfg.dictionary = dict;
    s.cfg.validate_inbound_messages = true;
    s.cfg.default_appl_ver_id = fixpp::dict::application_version::v50sp2;
    s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg, registry.get());
    Version const& v = version_named("FIXT11_FIX50SP2");
    ASSERT_TRUE(version_active(s, v)) << "setup: " << s.written();
    seqnum_t const n = s.next_in();
    auto const mark = s.sent.size();
    (void)s.feed(vframe(v, s, "1", n));
    auto const rejects = s.of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the frame drew " << s.written(mark);
    std::string const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 371), "112") << "RefTagID(371): " << rj;
    EXPECT_EQ(rg::field(rj, 372), "1") << "RefMsgType(372): " << rj;
    EXPECT_EQ(rg::field(rj, 373), "1") << "SessionRejectReason(373): " << rj;
    EXPECT_EQ(rg::field(rj, 58), "Required tag missing") << "Text(58): " << rj;
}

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

namespace {

// A second Logon at N in Active draws one Logout with that Text and the wait, and N is kept (109,
// FR-008; contract C-1.4).
void expect_second_logon_logout(rg::Scene& s, std::size_t mark, seqnum_t n) {
    ASSERT_EQ(s.sent.size(), mark + 1) << "the Logon drew " << s.written(mark);
    EXPECT_EQ(rg::field(s.sent[mark], 35), "5") << s.sent[mark];
    EXPECT_EQ(rg::field(s.sent[mark], 58), "Logon received while logged on") << s.sent[mark];
    EXPECT_EQ(s.next_in(), n) << "kept";
    fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "the second Logon's Logout");
}

}  // namespace

// tasks.md T035 (row 24b): a Logon at N in Active with no Application. 109 (FR-008) supersedes
// spec D-12's Reject 99 (contract C-5.2).
TEST(Refusal108, DupLogonNoApplication_LogoutWithText) {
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
        expect_second_logon_logout(*s, mark, n);
    }
}

// tasks.md T035 (row 24a): a Logon at N in Active with an Application registered. 109 (FR-008)
// supersedes its delivery to fromApp.
TEST(Refusal108, Row24a_DupLogonWithApplication_LogoutNotDelivered) {
    rg::Scene s;
    ASSERT_TRUE(s.open_to_active());
    seqnum_t const n = s.next_in();
    auto const delivered = s.app->delivered.size();
    auto const mark = s.sent.size();
    (void)s.feed(s.logon(n));
    EXPECT_EQ(s.app->delivered.size(), delivered) << "the Logon reached fromApp";
    expect_second_logon_logout(s, mark, n);
}

// ── Phase 4a (tasks.md T044 to T046a): the validating session's value checks ───────────────────
//
// The rig is the Phase 2 rig above (version_scene, vframe): a validating Scene on a stock
// dictionary. Each Reject 4 a cell expects carries the Text the gate writes for 4.

namespace {

constexpr std::string_view kText4 = "Tag specified without a value";
constexpr std::string_view kText5 = "Value is incorrect (out of range) for this tag";
constexpr std::string_view kText6 = "Incorrect data format for value";

// A frame on v: 35, 34 (as given, so it may be empty or 0), 49, 52 (as given), 56 (as given; "-"
// leaves 56 out), then extra.
std::vector<std::byte> pframe(Version const& v, std::string_view msg_type, std::string_view seq,
                              std::string_view extra, std::string const& sending_time,
                              std::string_view target = "ISLD") {
    std::string body = "35=" + std::string{msg_type} + "\x01";
    body += "34=" + std::string{seq} + "\x01";
    body += "49=TW\x01";
    body += "52=" + sending_time + "\x01";
    if (target != "-") body += "56=" + std::string{target} + "\x01";
    body += std::string{extra};
    return bytes_of(seal(v.begin_string, body));
}

// The one frame written since mark is a Reject with these 45, 371, 372, 373 and 58.
::testing::AssertionResult only_reject(rg::Scene const& s, std::size_t mark,
                                       std::string const& ref_seq, std::uint16_t ref_tag,
                                       std::string_view ref_msg_type, int reason,
                                       std::string_view text) {
    if (s.sent.size() - mark != 1U || s.count("3", mark) != 1U) {
        return ::testing::AssertionFailure()
               << "want one Reject; the frame drew " << s.written(mark);
    }
    std::string const& rj = s.sent.back();
    std::string const want = "45=" + ref_seq + " 371=" + std::to_string(ref_tag) +
                             " 372=" + std::string{ref_msg_type} +
                             " 373=" + std::to_string(reason) + " 58=" + std::string{text};
    std::string const got = "45=" + rg::field(rj, 45) + " 371=" + rg::field(rj, 371) +
                            " 372=" + rg::field(rj, 372) + " 373=" + rg::field(rj, 373) +
                            " 58=" + rg::field(rj, 58);
    if (got != want) {
        return ::testing::AssertionFailure() << "the Reject reads " << got << ", want " << want;
    }
    return ::testing::AssertionSuccess();
}

// A NewOrderSingle's fields every TC 14 version requires, with Symbol(55) as given.
std::string nos_fields(std::string_view symbol, std::string_view side = "1") {
    return "11=ORD1\x01"
           "21=1\x01"
           "55=" +
           std::string{symbol} +
           "\x01"
           "54=" +
           std::string{side} +
           "\x01"
           "60=20240101-00:00:00.000\x01"
           "40=1\x01"
           "38=100\x01";
}

const Version kTc14Versions[] = {version_named("FIX42"), version_named("FIX44"),
                                 version_named("FIXT11")};

class Refusal108Tc14 : public ::testing::TestWithParam<Version> {};

}  // namespace

// [RED-first 14d, 14f; pin 14e] tasks.md T044 (SC-002; User Story 1 scenarios 1 to 4; TC 14d to
// 14f): on a validating session in Active, each frame at N draws one Reject naming the field,
// with the reason and Text TC 14 gives; the frame is consumed, not delivered, the session stays
// Active.
TEST_P(Refusal108Tc14, Tc14_Validating) {
    Version const& v = GetParam();
    struct Sub {
        const char* name;
        const char* msg_type;
        std::string extra;
        std::uint16_t ref_tag;
        int reason;
        std::string_view text;
    };
    Sub const subs[] = {
        {"14d 55=", "D", nos_fields(""), 55, 4, kText4},
        {"14e 54=Z", "D", nos_fields("AAPL", "Z"), 54, 5, kText5},
        {"14f 7=X", "2",
         "7=X\x01"
         "16=0\x01",
         7, 6, kText6},
        {"14f 43=X", "0", "43=X\x01", 43, 6, kText6},
    };
    for (Sub const& sub : subs) {
        SCOPED_TRACE(std::string{v.label} + " " + sub.name);
        auto s = version_scene(v);
        ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
        seqnum_t const n = s->next_in();
        auto const mark = s->sent.size();
        auto const r = s->feed(vframe(v, *s, sub.msg_type, n, sub.extra));
        EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
        EXPECT_TRUE(only_reject(*s, mark, std::to_string(n), sub.ref_tag, sub.msg_type, sub.reason,
                                sub.text));
        EXPECT_TRUE(s->app->delivered.empty()) << "fromApp reached";
        EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
        EXPECT_EQ(s->state(), fsm_state::Active);
    }
}

INSTANTIATE_TEST_SUITE_P(Versions, Refusal108Tc14, ::testing::ValuesIn(kTc14Versions),
                         version_label);

// ── tasks.md T045, T046: Refusal108Precedence.Precedence_EmptyValue (contract C-9a "Pairs")
// ────────
//
// One TEST_P; its parameter is the pair row and the session kind. The validating kind (T045,
// T046): a FIX.4.2 session on the stock dictionary, the empty field SenderSubID(50), a
// String header field every MsgType of that dictionary admits, so the base's gate passes the
// frame and the frame reaches the leaf the row names. The non-validating kind (T055): the same
// session with validate_inbound_messages off, the same rows, and the rows only it reaches. A row's
// frame otherwise passes that dictionary (each MsgType's required fields present). Each row asserts
// its pair's "After" and "NextNumIn after" cells and that its "Today" reading does not occur.

namespace {

enum class SessionKind108 : std::uint8_t { validating, non_validating };

// The kind the running instance builds its Scenes for; set by the TEST_P for its body only.
SessionKind108 g_prec_kind = SessionKind108::validating;
struct PrecKindScope {
    explicit PrecKindScope(SessionKind108 k) { g_prec_kind = k; }
    ~PrecKindScope() { g_prec_kind = SessionKind108::validating; }
    PrecKindScope(PrecKindScope const&) = delete;
    PrecKindScope& operator=(PrecKindScope const&) = delete;
};

// The configuration edit the running kind makes: none, or validation off.
void prec_kind_tweak(fixpp::session::SessionConfig& c) {
    if (g_prec_kind == SessionKind108::non_validating) c.validate_inbound_messages = false;
}

struct PrecRow {
    const char* name;  // the instance name, before the kind
    void (*run)(SessionKind108);
};

constexpr std::uint16_t kEmptyTag = 50;
constexpr std::string_view kEmpty = "50=\x01";

Version const& prec_version() { return version_named("FIX42"); }

// Options for a row's Scene; app null: no Application.
struct PrecOpts {
    std::shared_ptr<rg::GapApp> app = std::make_shared<FromAdminCounter>();
    bool seq_validation = true;
    bool redeliver_poss_dup = false;
    bool recording_store = false;
};

std::unique_ptr<rg::Scene> prec_scene(PrecOpts const& o) {
    rg::Options opt{.validate = true,
                    .redeliver_poss_dup = o.redeliver_poss_dup,
                    .validate_sequence_numbers = o.seq_validation,
                    .app = o.app,
                    .recording_store = o.recording_store,
                    .recording_store_persistent = o.recording_store,
                    .test_request_threshold = std::chrono::milliseconds{rg::kHeartBtInt}};
    return version_scene(prec_version(), prec_kind_tweak, opt, /*with_app=*/o.app != nullptr);
}

std::unique_ptr<rg::Scene> prec_active(PrecOpts const& o) {
    auto s = prec_scene(o);
    if (!version_active(*s, prec_version())) {
        ADD_FAILURE() << "setup: the session did not reach Active: " << s->written();
        return nullptr;
    }
    return s;
}

std::vector<std::byte> pf(rg::Scene const& s, std::string_view msg_type, seqnum_t seq,
                          std::string_view extra) {
    return pframe(prec_version(), msg_type, std::to_string(seq), extra, s.sending_time());
}

FromAdminCounter const& counter(rg::Scene const& s) {
    return static_cast<FromAdminCounter const&>(*s.app);
}

// The liveness loop's TestRequest after one quiet HeartBtInt (the Scene's threshold is one
// HeartBtInt); with seed, its TestReqID is "TR<seed>", so "TR<seed - 2>" is an earlier id of this
// connection. Returns the pending id, or "" after a failed gate.
std::string pending_test_request(rg::Scene& s, std::uint32_t seed = 5) {
    session_test_access::set_next_test_request_id(*s.session, seed);
    auto const before = s.count("1");
    s.pass(rg::kHeartBtInt);
    if (s.count("1") != before + 1 || !s.test_request_pending() || s.state() != fsm_state::Active) {
        ADD_FAILURE() << "setup: no TestRequest pending; the session wrote " << s.written();
        return {};
    }
    return s.last_test_req_id();
}
std::string earlier_id(std::uint32_t seed = 5) { return "TR" + std::to_string(seed - 2); }

// A gap above NextNumIn: a Heartbeat at N + kGapWidth draws fixpp's ResendRequest from N.
rg::Gap prec_gap(rg::Scene& s) {
    seqnum_t const n = s.next_in();
    auto const before = s.sent.size();
    (void)s.feed(pf(s, "0", n + rg::kGapWidth, ""));
    if (s.count("2", before) != 1U || !s.resend_outstanding()) {
        ADD_FAILURE() << "setup: no gap opened; the session wrote " << s.written(before);
        return {};
    }
    return rg::Gap{.n = n, .mark = s.sent.size()};
}

// Acceptor, left in LogonReceived by the Logon call's superseded exit: the reply Logon's toAdmin
// sets the engine-stop flag (as Engine::stop()'s step 1 does), so the arm returns without its
// state write. NextNumIn 2.
class StopOnReplyLogon final : public rg::GapApp {
public:
    fixpp::session::Session* session = nullptr;
    void toAdmin(const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
                 const fixpp::session::SessionId& id) override {
        GapApp::toAdmin(msg, id);
        if (session != nullptr && msg.msg_type() == "A") {
            session_test_access::note_engine_stop(*session);
        }
    }
};
std::unique_ptr<rg::Scene> prec_logon_received() {
    auto app = std::make_shared<StopOnReplyLogon>();
    rg::Options opt{.role = fixpp::session::session_role::acceptor, .validate = true, .app = app};
    auto s = version_scene(prec_version(), prec_kind_tweak, opt);
    app->session = s->session.get();
    auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s->session, s->ioc),
                              s->session->open(), asio::use_future);
    if (!s->pump_until([&] { return rg::Scene::ready(fut); }) || !fut.get().has_value()) {
        ADD_FAILURE() << "setup: open() failed";
        return nullptr;
    }
    (void)s->feed(pf(*s, "A", 1,
                     "98=0\x01"
                     "108=30\x01"));
    if (s->state() != fsm_state::LogonReceived ||
        !session_test_access::engine_stop_requested(*s->session) || s->next_in() != 2U) {
        ADD_FAILURE() << "setup: not left in LogonReceived: " << rg::state_name(s->state());
        return nullptr;
    }
    app->session = nullptr;
    return s;
}

// The pair's common "After": one Reject 4 naming kEmptyTag (or tag), the session up.
void expect_reject4(rg::Scene const& s, std::size_t mark, seqnum_t ref_seq,
                    std::string_view msg_type, std::uint16_t tag = kEmptyTag,
                    fsm_state state = fsm_state::Active) {
    EXPECT_TRUE(only_reject(s, mark, std::to_string(ref_seq), tag, msg_type, 4, kText4));
    EXPECT_EQ(s.state(), state);
}

// ── T045: the in-sequence and admin leaves ──────────────────────────────────────────────────────

// E1: a Heartbeat at N with a stale SendingTime(52). Today: Reject 10, Logout.
void row_e1(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pframe(prec_version(), "0", std::to_string(n), kEmpty,
                                  s->sending_time(std::chrono::seconds{-600})));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "0");
    EXPECT_EQ(s->count("5", mark), 0U) << "the SendingTime Logout";
    EXPECT_EQ(s->next_in(), n + 1) << "consumed";
}

// E2: check_comp_id on, a Heartbeat at N whose TargetCompID(56) is not the session's. Today: the
// silent ending. Active and LogonReceived.
void row_e2(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    ASSERT_TRUE(s->cfg.check_comp_id);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r =
        s->feed(pframe(prec_version(), "0", std::to_string(n), kEmpty, s->sending_time(), "OTHER"));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "0");
    EXPECT_EQ(s->next_in(), n + 1) << "consumed";
}
void row_e2_lr(SessionKind108) {
    auto s = prec_logon_received();
    ASSERT_TRUE(s);
    ASSERT_TRUE(s->cfg.check_comp_id);
    auto const mark = s->sent.size();
    auto const r = s->feed(pframe(prec_version(), "0", "2", kEmpty, s->sending_time(), "OTHER"));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, 2, "0", kEmptyTag, fsm_state::LogonReceived);
    EXPECT_EQ(s->next_in(), 3U) << "consumed";
}

// E3: a Reset-mode SequenceReset at N with NewSeqNo(36) above, equal to NextNumIn (the absent
// branch's leaf: FIX.4.2 requires 36, so a validating gate never passes it absent) and below.
// Today: fromAdmin, then the reset applied, nothing, or Reject 5 naming 36.
void e3(seqnum_t (*new_seq_no)(seqnum_t)) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(
        pf(*s, "4", n, "36=" + std::to_string(new_seq_no(n)) + "\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "4");
    EXPECT_EQ(counter(*s).from_admin_count("4"), 0) << "fromAdmin";
    EXPECT_EQ(s->next_in(), n) << "the reset applied, or the frame consumed";
}
void row_e3_above(SessionKind108) {
    e3([](seqnum_t n) { return n + 5; });
}
void row_e3_equal(SessionKind108) {
    e3([](seqnum_t n) { return n; });
}
void row_e3_below(SessionKind108) {
    e3([](seqnum_t) { return seqnum_t{1}; });
}

// E3 at 9ad: a resend outstanding past its bound, an Application that counts fromAdmin, NewSeqNo
// below NextNumIn. Today: fromAdmin and Reject 5, then the deadline's Logout. After: the
// deadline's Logout alone.
void row_e3_gap_deadline(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    // Past the bound: the TestRequest after one quiet HeartBtInt, answered by a Heartbeat above
    // NextNumIn, then one HeartBtInt and a second.
    auto const e = s->mock->steady_now();
    std::string const id = pending_test_request(*s);
    ASSERT_FALSE(id.empty());
    (void)s->feed(pf(*s, "0", g.n + rg::kGapWidth + 1, "112=" + id + "\x01"));
    ASSERT_FALSE(s->test_request_pending()) << "setup: the Heartbeat did not answer";
    s->pass(rg::kHeartBtInt + std::chrono::seconds{1});
    ASSERT_GE(s->mock->steady_now() - e, rg::kGapBound) << "setup: not past the bound";
    ASSERT_TRUE(s->resend_outstanding() && s->state() == fsm_state::Active)
        << "setup: " << s->written(g.mark);
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "4", g.n, "36=1\x01" + std::string{kEmpty}));
    EXPECT_TRUE(rg::deadline_logout_written(*s, mark, r));
    EXPECT_EQ(s->count("3", mark), 0U) << "a Reject: " << s->written(mark);
    EXPECT_EQ(counter(*s).from_admin_count("4"), 0) << "fromAdmin";
}

// KS: sequence validation off; a Reset-mode SequenceReset at N with NewSeqNo above. Today:
// fromAdmin, the reset not applied.
void row_ks(SessionKind108) {
    auto s = prec_active({.seq_validation = false});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r =
        s->feed(pf(*s, "4", n, "36=" + std::to_string(n + 5) + "\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "4");
    EXPECT_EQ(counter(*s).from_admin_count("4"), 0) << "fromAdmin";
    EXPECT_EQ(s->next_in(), n);
}

// E10: a GapFill at N with NewSeqNo above N, and below N + 1. Today: applied; or the +1, then
// Reject 5 naming 36.
void e10(seqnum_t (*new_seq_no)(seqnum_t)) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "4", n,
                              "123=Y\x01"
                              "36=" +
                                  std::to_string(new_seq_no(n)) + "\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "4");
    EXPECT_EQ(counter(*s).from_admin_count("4"), 0) << "fromAdmin";
    EXPECT_EQ(s->next_in(), n) << "NewSeqNo applied, or the +1 taken";
}
void row_e10_above(SessionKind108) {
    e10([](seqnum_t n) { return n + 5; });
}
void row_e10_below(SessionKind108) {
    e10([](seqnum_t n) { return n; });
}

// KG: sequence validation off; a GapFill at N. Today: fromAdmin, the +1.
void row_kg(SessionKind108) {
    auto s = prec_active({.seq_validation = false});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "4", n,
                              "123=Y\x01"
                              "36=" +
                                  std::to_string(n + 5) + "\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "4");
    EXPECT_EQ(counter(*s).from_admin_count("4"), 0) << "fromAdmin";
    EXPECT_EQ(s->next_in(), n) << "consumed";
}

// E11: a TestRequest at N. Today: fromAdmin, then the Heartbeat.
void row_e11(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "1", n, "112=PEER\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "1");
    EXPECT_EQ(counter(*s).from_admin_count("1"), 0) << "fromAdmin";
    EXPECT_EQ(s->count("0", mark), 0U) << "the Heartbeat";
    EXPECT_EQ(s->next_in(), n + 1);
}

// E12: a TestRequest pending, a Heartbeat at N with an empty TestReqID(112). Today: it answers.
void row_e12(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    ASSERT_FALSE(pending_test_request(*s).empty());
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", n, "112=\x01"));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "0", 112);
    EXPECT_TRUE(s->test_request_pending()) << "the TestRequest was answered";
    EXPECT_EQ(s->next_in(), n + 1);
}

// E12m: a TestRequest pending, a Heartbeat at N whose 112 is neither the pending id nor an
// earlier one. Before 108: the silent ending.
void row_e12m(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    ASSERT_FALSE(pending_test_request(*s).empty());
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", n, "112=XYZ\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "0");
    EXPECT_TRUE(s->test_request_pending());
    EXPECT_EQ(s->next_in(), n + 1);
}

// E13: a ResendRequest at N. Today: answered (a GapFill: the Scene has no store).
void row_e13(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "2", n,
                              "7=1\x01"
                              "16=0\x01" +
                                  std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "2");
    EXPECT_EQ(s->count("4", mark), 0U) << "a resend";
    EXPECT_EQ(s->next_in(), n + 1);
}

// E14: no Application, a NewOrderSingle at N. Today: Reject 3.
void row_e14(SessionKind108) {
    auto s = prec_active({.app = nullptr});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "D", n, std::string{kEmpty} + nos_fields("AAPL")));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "D");
    EXPECT_EQ(s->next_in(), n + 1);
}

// E15: no Application, a Logon at N in Active. Today: Reject 3, consumed.
void row_e15(SessionKind108) {
    auto s = prec_active({.app = nullptr});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "A", n,
                              "98=0\x01"
                              "108=30\x01" +
                                  std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "A");
    EXPECT_EQ(s->next_in(), n) << "kept (35=A)";
}

// E16: an Application, a Logon at N in Active. Today: delivered to fromApp.
void row_e16(SessionKind108) {
    auto s = prec_active({.app = std::make_shared<rg::GapApp>()});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "A", n,
                              "98=0\x01"
                              "108=30\x01" +
                                  std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "A");
    EXPECT_TRUE(s->app->delivered.empty()) << "fromApp reached";
    EXPECT_EQ(s->next_in(), n) << "kept (35=A)";
}

// E17: LogonReceived, a Heartbeat at 2. Today: persisted, nothing written.
void row_e17(SessionKind108) {
    auto s = prec_logon_received();
    ASSERT_TRUE(s);
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", 2, kEmpty));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, 2, "0", kEmptyTag, fsm_state::LogonReceived);
    EXPECT_EQ(s->next_in(), 3U) << "consumed";
}

// ── T046: the sequence leaves (10a to 10p) ──────────────────────────────────────────────────────

// E4: MsgSeqNum(34)=0. Before 108: the silent ending.
void row_e4(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", 0, kEmpty));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, 0, "0");
    EXPECT_EQ(s->next_in(), n) << "kept";
}

// E5: a TestRequest above NextNumIn, no resend outstanding. Today: fixpp's ResendRequest.
void row_e5(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "1", n + 5, "112=PEER\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n + 5, "1");
    EXPECT_FALSE(s->resend_outstanding()) << "AwaitingResend entered";
    EXPECT_EQ(s->next_in(), n);
}

// E5a: a TestRequest pending, a Heartbeat above NextNumIn whose 112 is the pending id, or an
// earlier id, with the empty field. Today: answered (or kept), then AwaitingResend and fixpp's
// ResendRequest.
void e5a(bool answers) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    std::string const id = pending_test_request(*s);
    ASSERT_FALSE(id.empty());
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(
        pf(*s, "0", n + 5, "112=" + (answers ? id : earlier_id()) + "\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n + 5, "0");
    EXPECT_TRUE(s->test_request_pending()) << "the TestRequest was answered";
    EXPECT_FALSE(s->resend_outstanding()) << "AwaitingResend entered";
    EXPECT_EQ(s->next_in(), n);
}
void row_e5a_answers(SessionKind108) { e5a(true); }
void row_e5a_earlier(SessionKind108) { e5a(false); }

// E5m: the same with a 112 that is neither. Before 108: the silent ending.
void row_e5m(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    ASSERT_FALSE(pending_test_request(*s).empty());
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", n + 5, "112=XYZ\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n + 5, "0");
    EXPECT_TRUE(s->test_request_pending());
    EXPECT_FALSE(s->resend_outstanding());
    EXPECT_EQ(s->next_in(), n);
}

// E5b: a ResendRequest above NextNumIn, no resend outstanding. Today: answered, then fixpp's
// ResendRequest.
void row_e5b(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "2", n + 5,
                              "7=1\x01"
                              "16=0\x01" +
                                  std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n + 5, "2");
    EXPECT_FALSE(s->resend_outstanding());
    EXPECT_EQ(s->next_in(), n);
}

// E6: 43=Y on a Heartbeat at N, OrigSendingTime(122) empty, absent (with the empty field) or not
// a time (with the empty field). Today: Reject 1 naming 122.
void e6(std::string const& orig, std::uint16_t tag) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", n, "43=Y\x01" + orig));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "0", tag);
    EXPECT_EQ(s->next_in(), n + 1);
}
void row_e6_empty(SessionKind108) { e6("122=\x01", 122); }
void row_e6_absent(SessionKind108) { e6(std::string{kEmpty}, kEmptyTag); }
void row_e6_unparseable(SessionKind108) {
    e6("122=NOT-A-TIME\x01" + std::string{kEmpty}, kEmptyTag);
}

// E6a: 43=Y at N, 122 later than 52. Today: Reject 10 naming 122, the Logout.
void row_e6a(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r =
        s->feed(pf(*s, "0", n,
                   "43=Y\x01"
                   "122=" +
                       s->sending_time(std::chrono::seconds{10}) + "\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "0");
    EXPECT_EQ(s->count("5", mark), 0U);
    EXPECT_EQ(s->next_in(), n + 1);
}

// E7: a Heartbeat below NextNumIn. Today: the too-low Logout.
void row_e7(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    (void)s->feed(pf(*s, "0", n, ""));
    ASSERT_EQ(s->next_in(), n + 1) << "setup";
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", n, kEmpty));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "0");
    EXPECT_EQ(s->count("5", mark), 0U) << "the too-low Logout";
    EXPECT_EQ(s->next_in(), n + 1);
}

// 43=Y with a valid 122 (equal to 52).
std::string poss_dup(rg::Scene const& s) {
    return "43=Y\x01"
           "122=" +
           s.sending_time() + "\x01";
}

// E8: a PossDup TestRequest below NextNumIn; above it with a resend outstanding; off it with
// sequence validation off. Today: ignored.
void row_e8_too_low(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    (void)s->feed(pf(*s, "0", n, ""));
    ASSERT_EQ(s->next_in(), n + 1) << "setup";
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "1", n, poss_dup(*s) + "112=PEER\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "1");
    EXPECT_EQ(s->next_in(), n + 1);
}
void row_e8_too_high_resend(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    seqnum_t const at = g.n + rg::kGapWidth + 1;
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "1", at, poss_dup(*s) + "112=PEER\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, at, "1");
    EXPECT_EQ(s->next_in(), g.n);
}
void row_e8_knob_off(SessionKind108) {
    auto s = prec_active({.seq_validation = false});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "1", n + 5, poss_dup(*s) + "112=PEER\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n + 5, "1");
    EXPECT_EQ(s->next_in(), n);
}

// E8b: a PossDup NewOrderSingle below NextNumIn: an Application with redeliver_poss_dup on, one
// with it off, and none. Today: redelivered to fromApp, or dropped.
void e8b(PrecOpts o) {
    auto s = prec_active(o);
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    (void)s->feed(pf(*s, "0", n, ""));
    ASSERT_EQ(s->next_in(), n + 1) << "setup";
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "D", n, poss_dup(*s) + std::string{kEmpty} + nos_fields("AAPL")));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "D");
    if (o.app) {
        EXPECT_TRUE(s->app->delivered.empty()) << "fromApp reached";
    }
    EXPECT_EQ(s->next_in(), n + 1);
}
void row_e8b_redeliver(SessionKind108) {
    e8b({.app = std::make_shared<rg::GapApp>(), .redeliver_poss_dup = true});
}
void row_e8b_no_redeliver(SessionKind108) { e8b({.app = std::make_shared<rg::GapApp>()}); }
void row_e8b_no_application(SessionKind108) { e8b({.app = nullptr}); }

// E9: a TestRequest above NextNumIn with a resend outstanding. Today: ignored.
void row_e9(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    seqnum_t const at = g.n + rg::kGapWidth + 1;
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "1", at, "112=PEER\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, at, "1");
    EXPECT_TRUE(s->resend_outstanding());
    EXPECT_EQ(s->next_in(), g.n);
}

// E9a: a resend outstanding, a TestRequest pending, a Heartbeat above NextNumIn: 112 empty
// (answers), or an earlier id with the empty field. Today: cleared, or kept, no advance.
void e9a(bool answers) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    ASSERT_FALSE(pending_test_request(*s).empty());
    seqnum_t const at = g.n + rg::kGapWidth + 1;
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(
        *s, "0", at,
        answers ? std::string{"112=\x01"} : "112=" + earlier_id() + "\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, at, "0", answers ? std::uint16_t{112} : kEmptyTag);
    EXPECT_TRUE(s->test_request_pending()) << "the TestRequest was answered";
    EXPECT_EQ(s->next_in(), g.n);
}
void row_e9a_answers(SessionKind108) { e9a(true); }
void row_e9a_earlier(SessionKind108) { e9a(false); }

// E9b: a ResendRequest above NextNumIn with a resend outstanding. Today: answered.
void row_e9b(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    seqnum_t const at = g.n + rg::kGapWidth + 1;
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "2", at,
                              "7=1\x01"
                              "16=0\x01" +
                                  std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, at, "2");
    EXPECT_EQ(s->next_in(), g.n);
}

// E9m: a resend outstanding, a TestRequest pending, a Heartbeat above with a mismatched 112.
// Before 108: the silent ending.
void row_e9m(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    ASSERT_FALSE(pending_test_request(*s).empty());
    seqnum_t const at = g.n + rg::kGapWidth + 1;
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", at, "112=XYZ\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, at, "0");
    EXPECT_TRUE(s->test_request_pending());
    EXPECT_EQ(s->next_in(), g.n);
}

// E9n: a resend outstanding, no TestRequest pending, a Heartbeat above. Today: ignored.
void row_e9n(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    ASSERT_FALSE(s->test_request_pending());
    seqnum_t const at = g.n + rg::kGapWidth + 1;
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", at, kEmpty));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, at, "0");
    EXPECT_EQ(s->next_in(), g.n);
}

// K1: sequence validation off, a TestRequest pending, a Heartbeat off NextNumIn: 112 empty
// (answers), or an earlier id with the empty field. Today: cleared, or kept.
void k1(bool answers) {
    auto s = prec_active({.seq_validation = false});
    ASSERT_TRUE(s);
    ASSERT_FALSE(pending_test_request(*s).empty());
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(
        *s, "0", n + 5,
        answers ? std::string{"112=\x01"} : "112=" + earlier_id() + "\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n + 5, "0", answers ? std::uint16_t{112} : kEmptyTag);
    EXPECT_TRUE(s->test_request_pending()) << "the TestRequest was answered";
    EXPECT_EQ(s->next_in(), n);
}
void row_k1_answers(SessionKind108) { k1(true); }
void row_k1_earlier(SessionKind108) { k1(false); }

// K1m: the same with a mismatched 112. Before 108: the silent ending.
void row_k1m(SessionKind108) {
    auto s = prec_active({.seq_validation = false});
    ASSERT_TRUE(s);
    ASSERT_FALSE(pending_test_request(*s).empty());
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", n + 5, "112=XYZ\x01" + std::string{kEmpty}));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n + 5, "0");
    EXPECT_TRUE(s->test_request_pending());
    EXPECT_EQ(s->next_in(), n);
}

// K1n: sequence validation off, no TestRequest pending, a Heartbeat off NextNumIn. Today: ignored.
void row_k1n(SessionKind108) {
    auto s = prec_active({.seq_validation = false});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", n + 5, kEmpty));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n + 5, "0");
    EXPECT_EQ(s->next_in(), n);
}

// K2: sequence validation off, an Application, a NewOrderSingle off NextNumIn. Today: delivered
// to fromApp without advance. K2n: no Application. Today: nothing.
void k2(PrecOpts o) {
    o.seq_validation = false;
    auto s = prec_active(o);
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "D", n + 5, std::string{kEmpty} + nos_fields("AAPL")));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n + 5, "D");
    if (o.app) {
        EXPECT_TRUE(s->app->delivered.empty()) << "fromApp reached";
    }
    EXPECT_EQ(s->next_in(), n);
}
void row_k2(SessionKind108) { k2({.app = std::make_shared<rg::GapApp>()}); }
void row_k2n(SessionKind108) { k2({.app = nullptr}); }

// E18: a Heartbeat at the expected number when NextNumIn cannot advance. Today and After (a pin:
// the base already answers so): Disconnected, nothing written, store_seqnum_overflow.
void row_e18(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    auto& mgr = session_test_access::seqnum_mgr(*s->session);
    fixpp::session::seqnum_manager_test_access::set_counters(mgr, fixpp::session::seqnum_max,
                                                             mgr.next_outbound_unsafe());
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", fixpp::session::seqnum_max, kEmpty));
    ASSERT_FALSE(r.has_value()) << "on_inbound_frame returned success";
    EXPECT_EQ(r.error(), fixpp::core::error::store_seqnum_overflow);
    EXPECT_EQ(s->sent.size(), mark) << "the frame drew " << s->written(mark);
    EXPECT_EQ(s->state(), fsm_state::Disconnected);
}

// ── T055: the rows only the non-validating kind reaches ──────────────────────────────────────────

// E2 × 5c: check_comp_id on, a Heartbeat at N with TargetCompID(56) absent and the empty field.
// Today: Guard (2)'s silent ending. After: Reject 4 naming the empty field (step 5b runs before
// step 5c).
void row_e2_absent56(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    ASSERT_TRUE(s->cfg.check_comp_id);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r =
        s->feed(pframe(prec_version(), "0", std::to_string(n), kEmpty, s->sending_time(), "-"));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "0");
    EXPECT_EQ(s->next_in(), n + 1) << "consumed";
}

// E5b, E9b and E13 at 10b2r, 10gr and 16cr: a ResendRequest with BeginSeqNo(7) absent and
// EndSeqNo(16) empty. Today: Reject 1 naming 7 (at 10b2r and 16cr after the request's own
// handling). After: Reject 4 naming 16.
constexpr std::string_view kNo7Empty16 = "16=\x01";
void row_e5b_no7(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "2", n + 5, kNo7Empty16));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n + 5, "2", 16);
    EXPECT_FALSE(s->resend_outstanding());
    EXPECT_EQ(s->next_in(), n);
}
void row_e9b_no7(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    seqnum_t const at = g.n + rg::kGapWidth + 1;
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "2", at, kNo7Empty16));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, at, "2", 16);
    EXPECT_EQ(s->next_in(), g.n);
}
void row_e13_no7(SessionKind108) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "2", n, kNo7Empty16));
    EXPECT_TRUE(r.has_value());
    expect_reject4(*s, mark, n, "2", 16);
    EXPECT_EQ(s->next_in(), n + 1);
}

PrecRow const kNonValidatingOnlyRows[] = {
    {"CompIdAbsent56", row_e2_absent56},
    {"TooHighResendRequestBeginSeqNoAbsent", row_e5b_no7},
    {"TooHighResendRequestResendOutstandingBeginSeqNoAbsent", row_e9b_no7},
    {"ResendRequestBeginSeqNoAbsent", row_e13_no7},
};

PrecRow const kPrecRows[] = {
    {"SendingTime", row_e1},
    {"CompId", row_e2},
    {"CompIdLogonReceived", row_e2_lr},
    {"ResetSequenceResetAbove", row_e3_above},
    {"ResetSequenceResetEqual", row_e3_equal},
    {"ResetSequenceResetBelow", row_e3_below},
    {"ResetSequenceResetGapDeadline", row_e3_gap_deadline},
    {"KnobOffResetSequenceReset", row_ks},
    {"GapFillAbove", row_e10_above},
    {"GapFillBelow", row_e10_below},
    {"KnobOffGapFill", row_kg},
    {"TestRequest", row_e11},
    {"HeartbeatEmpty112", row_e12},
    {"HeartbeatMismatchedTestReqId", row_e12m},
    {"ResendRequest", row_e13},
    {"UnsupportedNoApplication", row_e14},
    {"LogonNoApplication", row_e15},
    {"LogonWithApplication", row_e16},
    {"LogonReceived", row_e17},
    {"MsgSeqNumZero", row_e4},
    {"TooHigh", row_e5},
    {"TooHighHeartbeatPendingTestRequestAnswers", row_e5a_answers},
    {"TooHighHeartbeatPendingTestRequestEarlier", row_e5a_earlier},
    {"TooHighHeartbeatMismatchedTestReqId", row_e5m},
    {"TooHighResendRequest", row_e5b},
    {"PossDupStage1Empty122", row_e6_empty},
    {"PossDupStage1Absent122", row_e6_absent},
    {"PossDupStage1Unparseable122", row_e6_unparseable},
    {"PossDupOrigSendingTimeLater", row_e6a},
    {"TooLow", row_e7},
    {"TooLowPossDup", row_e8_too_low},
    {"TooHighPossDupResendOutstanding", row_e8_too_high_resend},
    {"KnobOffPossDup", row_e8_knob_off},
    {"PossDupApplicationRedeliver", row_e8b_redeliver},
    {"PossDupApplicationNoRedeliver", row_e8b_no_redeliver},
    {"PossDupApplicationNoApplication", row_e8b_no_application},
    {"TooHighResendOutstanding", row_e9},
    {"HeartbeatEmpty112ResendOutstandingAnswers", row_e9a_answers},
    {"HeartbeatEmpty112ResendOutstandingEarlier", row_e9a_earlier},
    {"TooHighResendRequestResendOutstanding", row_e9b},
    {"HeartbeatMismatchedTestReqIdResendOutstanding", row_e9m},
    {"HeartbeatNoPendingResendOutstanding", row_e9n},
    {"KnobOffHeartbeatEmpty112Answers", row_k1_answers},
    {"KnobOffHeartbeatEmpty112Earlier", row_k1_earlier},
    {"KnobOffHeartbeatMismatchedTestReqId", row_k1m},
    {"KnobOffHeartbeatNoPending", row_k1n},
    {"KnobOffDelivery", row_k2},
    {"KnobOffNoApplication", row_k2n},
    {"Overflow", row_e18},
};

struct PrecCell {
    PrecRow row;
    SessionKind108 kind;
};
void PrintTo(PrecCell const& c, std::ostream* os) { *os << c.row.name; }

// Every row on each kind, and the non-validating kind's own rows.
std::vector<PrecCell> prec_cells() {
    std::vector<PrecCell> out;
    for (PrecRow const& r : kPrecRows) out.push_back({r, SessionKind108::validating});
    for (PrecRow const& r : kPrecRows) out.push_back({r, SessionKind108::non_validating});
    for (PrecRow const& r : kNonValidatingOnlyRows) {
        out.push_back({r, SessionKind108::non_validating});
    }
    return out;
}

std::string prec_cell_name(::testing::TestParamInfo<PrecCell> const& i) {
    return std::string{i.param.row.name} +
           (i.param.kind == SessionKind108::validating ? "_Validating" : "_NonValidating");
}

class Refusal108Precedence : public ::testing::TestWithParam<PrecCell> {};

}  // namespace

// [RED-first; Overflow a pin] tasks.md T045, T046 and T055 (contract C-9a "Pairs", columns 5a and
// 5b's E and K pairs): each instance is one pair row on one session kind; its base reading is the
// pair's "Today" cell.
TEST_P(Refusal108Precedence, Precedence_EmptyValue) {
    PrecKindScope const kind{GetParam().kind};
    GetParam().row.run(GetParam().kind);
}

INSTANTIATE_TEST_SUITE_P(Rows, Refusal108Precedence, ::testing::ValuesIn(prec_cells()),
                         prec_cell_name);

// tasks.md T046a (contract C-2.4; spec Edge Cases "An empty MsgSeqNum"): a validating session, a
// Heartbeat with 34=: Reject 4 naming 34 with 45=0; Active. 109 (FR-005) supersedes C-2.4's
// "nothing consumed": NextNumIn goes up by one, persisted before the Reject. The store reports
// itself persistent, so the advance reaches it as next_seqnum(inbound, increment).
TEST(Refusal108, EmptyMsgSeqNum_Validating_Reason4_45Is0) {
    auto s = prec_active({.recording_store = true});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    s->log->arm();
    auto const at = s->log->mark();
    auto const mark = s->sent.size();
    auto const r = s->feed(pframe(prec_version(), "0", "", "", s->sending_time()));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(only_reject(*s, mark, "0", 34, "0", 4, kText4));
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_EQ(s->state(), fsm_state::Active);
    using fixpp::test_support::store_op;
    using fixpp::test_support::StoreCall;
    auto const* const persist = s->log->first_after(at, [](StoreCall const& c) {
        return c.op == store_op::next_seqnum && c.dir == fixpp::session::direction_t::inbound &&
               c.increment;
    });
    ASSERT_NE(persist, nullptr) << "the advance was not persisted";
    EXPECT_TRUE(persist->returned() && !persist->error.has_value()) << "the persist failed";
    auto const* const reject_store = s->log->first_after(at, [](StoreCall const& c) {
        return c.op == store_op::store && c.dir == fixpp::session::direction_t::outbound;
    });
    ASSERT_NE(reject_store, nullptr) << "the Reject was not stored";
    EXPECT_LT(persist->called_at, reject_store->called_at)
        << "the advance must be persisted before the Reject";
}

// ── Phase 5a (tasks.md T051 to T054a): an empty value on a session without a validator ─────────
//
// The rig is the Phase 2 rig with validate_inbound_messages off (nv_active); the Phase 4a helpers
// above (pf, only_reject, prec_active) serve both kinds. A framing field's empty value is read
// through plain_engine_rig.hpp's real read pump, where the framer sees it.

namespace {

void no_validation(fixpp::session::SessionConfig& c) { c.validate_inbound_messages = false; }

// FIX.4.2 on the stock dictionary, validation off, in Active; an Application that counts
// fromAdmin.
std::unique_ptr<rg::Scene> nv_active() {
    rg::Options opt{.validate = true, .app = std::make_shared<FromAdminCounter>()};
    auto s = version_scene(prec_version(), no_validation, opt);
    if (!version_active(*s, prec_version())) {
        ADD_FAILURE() << "setup: the session did not reach Active: " << s->written();
        return nullptr;
    }
    if (s->cfg.validate_inbound_messages) {
        ADD_FAILURE() << "setup: the session validates";
        return nullptr;
    }
    return s;
}

// A peer Logout processed as a Logout (107): fromAdmin once, the reply Logout, no Reject.
void expect_processed_logout(rg::Scene const& s, std::size_t mark) {
    EXPECT_EQ(counter(s).from_admin_count("5"), 1) << "fromAdmin";
    EXPECT_EQ(s.count("5", mark), 1U) << "the reply Logout: " << s.written(mark);
    EXPECT_EQ(s.count("3", mark), 0U) << "a Reject: " << s.written(mark);
}

}  // namespace

// [RED-first] tasks.md T051 (User Story 1 scenario 5; contract C-2.2): on a session without a
// validator, TC 14d's frame draws the validating session's Reject; the order is not delivered.
TEST_P(Refusal108Tc14, Tc14d_NonValidating) {
    Version const& v = GetParam();
    auto s = version_scene(v, no_validation);
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    ASSERT_FALSE(s->cfg.validate_inbound_messages) << "setup: the session validates";
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(vframe(v, *s, "D", n, nos_fields("")));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(only_reject(*s, mark, std::to_string(n), 55, "D", 4, kText4));
    EXPECT_TRUE(s->app->delivered.empty()) << "fromApp reached";
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// [RED-first] tasks.md T051 (class row 4b; contract C-2.2): two empty fields; the Reject names the
// first in wire order.
TEST(Refusal108, Row4b_FirstEmptyInWireOrder) {
    auto s = nv_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "D", n, "58=\x01" + nos_fields("")));
    EXPECT_TRUE(r.has_value());
    EXPECT_TRUE(only_reject(*s, mark, std::to_string(n), 58, "D", 4, kText4));
    EXPECT_TRUE(s->app->delivered.empty()) << "fromApp reached";
    EXPECT_EQ(s->next_in(), n + 1);
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// [control; teeth M-22] tasks.md T052 (contract C-2.2: a Logout is exempt): a Logout with an empty
// field on a session without a validator is processed as a Logout.
TEST(Refusal108, Row4b_LogoutExempt) {
    auto s = nv_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "5", n, kEmpty));
    EXPECT_TRUE(r.has_value());
    expect_processed_logout(*s, mark);
}

// [pin; teeth M-18] tasks.md T052 (class row 4's 35=5 half, FR-009, F-5): a validating session
// processes a Logout carrying an empty field, or a tag its dictionary does not define, as a
// Logout.
TEST(Refusal108, Validating_LogoutWithEmptyOrUndefinedField_ProcessedAsLogout) {
    struct Sub {
        const char* name;
        std::string_view extra;
    };
    Sub const subs[] = {{"58 empty", "58=\x01"}, {"9999 undefined", "9999=X\x01"}};
    for (Sub const& sub : subs) {
        SCOPED_TRACE(sub.name);
        auto s = prec_active({});
        ASSERT_TRUE(s);
        seqnum_t const n = s->next_in();
        auto const mark = s->sent.size();
        auto const r = s->feed(pf(*s, "5", n, sub.extra));
        EXPECT_TRUE(r.has_value());
        expect_processed_logout(*s, mark);
    }
}

// [RED-first] tasks.md T053 (contract C-2.4): an empty MsgType(35) as the third field on a
// session without a validator: Reject 4 naming 35, no RefMsgType(372), consumed at the expected
// number.
TEST(Refusal108, EmptyMsgType_NonValidating_Reason4_371Is35) {
    auto s = nv_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "", n, ""));
    EXPECT_TRUE(r.has_value());
    ASSERT_EQ(s->sent.size() - mark, 1U) << "the frame drew " << s->written(mark);
    std::string const& rj = s->sent.back();
    EXPECT_EQ(rg::field(rj, 35), "3");
    EXPECT_EQ(rg::field(rj, 373), "4");
    EXPECT_EQ(rg::field(rj, 371), "35");
    EXPECT_EQ(rg::field(rj, 45), std::to_string(n));
    EXPECT_FALSE(has_field(rj, 372)) << "RefMsgType(372) written";
    EXPECT_EQ(rg::field(rj, 58), kText4);
    EXPECT_EQ(s->next_in(), n + 1) << "consumed at the expected number";
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// [pin] tasks.md T053 (TC 2(q); contract C-2.4): a validating session answers the same frame
// with Reject 11 and no RefTagID(371).
TEST(Refusal108, EmptyMsgType_Validating_Reason11) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "", n, ""));
    EXPECT_TRUE(r.has_value());
    ASSERT_EQ(s->sent.size() - mark, 1U) << "the frame drew " << s->written(mark);
    std::string const& rj = s->sent.back();
    EXPECT_EQ(rg::field(rj, 35), "3");
    EXPECT_EQ(rg::field(rj, 373), "11");
    EXPECT_FALSE(has_field(rj, 371)) << "RefTagID(371) written";
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// [pin] tasks.md T054 (class row 2; spec D-7): an empty Length followed by a non-empty Data is the
// header scan's pair fault: 092's Reject 5 naming the Length.
TEST(Refusal108, Row2_PairFaultKeepsReason5) {
    auto s = nv_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", n,
                              "95=\x01"
                              "96=abc\x01"));
    EXPECT_TRUE(r.has_value());
    ASSERT_EQ(s->sent.size() - mark, 1U) << "the frame drew " << s->written(mark);
    std::string const& rj = s->sent.back();
    EXPECT_EQ(rg::field(rj, 35), "3");
    EXPECT_EQ(rg::field(rj, 373), "5");
    EXPECT_EQ(rg::field(rj, 371), "95");
}

// [pin] tasks.md T054 (spec D-7, F-5): an empty Length followed by an empty Data is read
// without a fault. It asserts only what holds on both trees: the scan records no fault (the
// non-empty Data shape through the same call is the control that the scan knows the pair), no
// Reject 5 names 95, and the garbled-frame count does not move.
TEST(Refusal108, Scan_EmptyLengthAndEmptyData_ReadWithoutFault) {
    auto s = nv_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const faulting = pf(*s, "0", n,
                             "95=\x01"
                             "96=abc\x01");
    ASSERT_EQ(fixpp::session::detail::scan_frame_header(faulting).fault,
              fixpp::wire::field_fault::length_data_mismatch)
        << "control: the scan does not read 95 and 96 as a pair";
    auto const f = pf(*s, "0", n,
                      "95=\x01"
                      "96=\x01");
    EXPECT_EQ(fixpp::session::detail::scan_frame_header(f).fault, fixpp::wire::field_fault::none)
        << "the scan faulted";
    auto const garbled = s->session->garbled_frame_count();
    auto const mark = s->sent.size();
    auto const r = s->feed(f);
    EXPECT_TRUE(r.has_value());
    for (std::size_t i = mark; i < s->sent.size(); ++i) {
        std::string const& w = s->sent[i];
        EXPECT_FALSE(rg::field(w, 35) == "3" && rg::field(w, 373) == "5" &&
                     rg::field(w, 371) == "95")
            << "a Reject 5 names 95: " << s->written(mark);
    }
    EXPECT_EQ(s->session->garbled_frame_count(), garbled) << "the garbled-frame count";
}

// [RED-first; teeth M-4] tasks.md T054 (spec D-7): the same frame draws Reject 4 naming 95;
// consumed, not processed.
TEST(Refusal108, Scan_EmptyLengthAndEmptyData_Reason4) {
    auto s = nv_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "0", n,
                              "95=\x01"
                              "96=\x01"));
    EXPECT_TRUE(r.has_value());
    EXPECT_TRUE(only_reject(*s, mark, std::to_string(n), 95, "0", 4, kText4));
    EXPECT_EQ(counter(*s).from_admin_count("0"), 0) << "fromAdmin";
    EXPECT_EQ(s->next_in(), n + 1) << "consumed";
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// tasks.md T054a (contract C-2.4; F-1): a frame whose only empty field is MsgSeqNum(34), on a
// session without a validator. 109 (FR-003, FR-005) supersedes row 8's silent ending: Reject 4
// naming 34 with 45=0, NextNumIn up by one, Active.
TEST(Refusal108, EmptyMsgSeqNumOnly_NonValidating_Reason4) {
    auto s = nv_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pframe(prec_version(), "0", "", "", s->sending_time()));
    EXPECT_TRUE(r.has_value());
    EXPECT_TRUE(only_reject(*s, mark, "0", 34, "0", 4, kText4));
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// [pin] tasks.md T054a (contract C-2.4): an empty BeginString(8), BodyLength(9) or CheckSum(10) is
// the framer's, read through the real read pump on a session without a validator: no Reject is
// written, and the next good frame is processed.
TEST(Refusal108, EmptyFramingField_NeverReason4) {
    namespace pr = fixpp::test_support::plain_rig;
    // Empties the value of the framing field `prefix` names in a good frame, keeping every other
    // byte.
    auto const empty_value = [](std::string f, std::string_view prefix) {
        auto const at = prefix == "8=" ? std::size_t{0} : f.find("\x01" + std::string{prefix}) + 1;
        auto const v = at + prefix.size();
        f.erase(v, f.find('\x01', v) - v);
        return f;
    };
    struct Sub {
        const char* name;
        std::string_view prefix;
    };
    Sub const subs[] = {{"8", "8="}, {"9", "9="}, {"10", "10="}};
    for (Sub const& sub : subs) {
        SCOPED_TRACE(sub.name);
        pr::Rig rig;
        bool const active = rig.start(rig.cfg()) && rig.to_active();
        auto const before = rig.peer.received.size();
        bool const processed =
            active && rig.deliver(empty_value(rig.heartbeat(2), sub.prefix) + rig.heartbeat(2)) &&
            rig.run_until([&] {
                auto const sess = rig.session();
                return sess && session_test_access::seqnum_mgr(*sess).next_inbound_unsafe() == 3U;
            });
        std::string const written = rig.peer.received.substr(before);
        auto const st = rig.state();
        rig.stop();
        ASSERT_TRUE(active) << "setup";
        EXPECT_TRUE(processed) << "the good frame after it was not processed";
        EXPECT_TRUE(pr::frames_of_type(written, "3").empty()) << "a Reject was written";
        EXPECT_EQ(st, fsm_state::Active);
    }
}

// ── Phase 6 (tasks.md T061 to T064): the peer's Reject reaches fromAdmin, is logged, and is
// checked ──
//
// The rig is the precedence rig's session (FIX.4.2 on the stock dictionary, validating unless a
// cell turns validation off) with a LogCapture as its logger, so a cell reads the inbound Reject's
// record through the capture. The record's format string is spelled out here, not read from
// session.cpp, and the capture finds the record by its FIXPP_FORMAT_ID.

namespace {

constexpr char kInboundRejectRecordFormat[] =
    "inbound Reject: RefSeqNum={} RefTagID={} RefMsgType={} SessionRejectReason={} Text={} "
    "TextLength={}";

// fromAdmin counts the Reject(35=3) frames it sees, runs on_reject inside the call, and vetoes them
// with veto when set; fromApp counts every call. With stop_on_reply_logon set, the reply Logon's
// toAdmin sets the engine-stop flag (as StopOnReplyLogon does), leaving an acceptor in
// LogonReceived.
class RejectProbe final : public rg::GapApp {
public:
    int rejects = 0;
    int from_app = 0;
    std::optional<fixpp::core::error> veto;
    std::function<void()> on_reject;
    fixpp::session::Session* stop_on_reply_logon = nullptr;

    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        if (msg.msg_type() != "3") return {};
        ++rejects;
        if (on_reject) on_reject();
        if (veto) return std::unexpected(*veto);
        return {};
    }
    fixpp::core::expected_t<void> fromApp(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& id) override {
        ++from_app;
        return rg::GapApp::fromApp(msg, id);
    }
    void toAdmin(const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
                 const fixpp::session::SessionId& id) override {
        rg::GapApp::toAdmin(msg, id);
        if (stop_on_reply_logon != nullptr && msg.msg_type() == "A") {
            session_test_access::note_engine_stop(*stop_on_reply_logon);
        }
    }
};

struct RjOpts {
    std::shared_ptr<rg::GapApp> app = std::make_shared<RejectProbe>();
    bool validating = true;
    bool recording_store = false;
};

// The precedence rig's session on FIX.4.2, logging through cap; app null: no Application.
std::unique_ptr<rg::Scene> rj_scene(
    fixpp::test_support::LogCapture const& cap, RjOpts const& o,
    fixpp::session::session_role role = fixpp::session::session_role::initiator) {
    rg::Options opt{.role = role,
                    .validate = true,
                    .app = o.app,
                    .recording_store = o.recording_store,
                    .recording_store_persistent = o.recording_store,
                    .test_request_threshold = std::chrono::milliseconds{rg::kHeartBtInt}};
    bool const validating = o.validating;
    auto const logger = cap.logger;
    return version_scene(
        prec_version(),
        [validating, logger](fixpp::session::SessionConfig& c) {
            c.validate_inbound_messages = validating;
            c.logger_override = logger;
        },
        opt, /*with_app=*/o.app != nullptr);
}

std::unique_ptr<rg::Scene> rj_active(fixpp::test_support::LogCapture const& cap, RjOpts const& o) {
    auto s = rj_scene(cap, o);
    if (!version_active(*s, prec_version())) {
        ADD_FAILURE() << "setup: the session did not reach Active: " << s->written();
        return nullptr;
    }
    return s;
}

// An acceptor left in LogonReceived (as prec_logon_received), with a RejectProbe. NextNumIn 2.
std::unique_ptr<rg::Scene> rj_logon_received(fixpp::test_support::LogCapture const& cap,
                                             std::shared_ptr<RejectProbe> const& app) {
    auto s = rj_scene(cap, {.app = app}, fixpp::session::session_role::acceptor);
    app->stop_on_reply_logon = s->session.get();
    auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s->session, s->ioc),
                              s->session->open(), asio::use_future);
    if (!s->pump_until([&] { return rg::Scene::ready(fut); }) || !fut.get().has_value()) {
        ADD_FAILURE() << "setup: open() failed";
        return nullptr;
    }
    (void)s->feed(pf(*s, "A", 1,
                     "98=0\x01"
                     "108=30\x01"));
    app->stop_on_reply_logon = nullptr;
    if (s->state() != fsm_state::LogonReceived || s->next_in() != 2U) {
        ADD_FAILURE() << "setup: not left in LogonReceived: " << rg::state_name(s->state());
        return nullptr;
    }
    return s;
}

RejectProbe& probe(rg::Scene const& s) { return static_cast<RejectProbe&>(*s.app); }

// One argument of the record: a number, or an inline string of these bytes.
struct WantArg {
    bool number;
    std::uint64_t value;
    std::string_view text;
};
WantArg num(std::uint64_t v) { return {.number = true, .value = v, .text = {}}; }
WantArg str(std::string_view t) { return {.number = false, .value = 0, .text = t}; }

// The record is the inbound Reject's, at warn, and its six arguments are want's, kind included.
::testing::AssertionResult record_reads(fixpp::log::Record const& r,
                                        std::array<WantArg, 6> const& want) {
    using Kind = fixpp::log::ArgValue::Kind;
    if (r.level != fixpp::log::Level::warn) {
        return ::testing::AssertionFailure() << "the record is not at warn";
    }
    if (r.arg_count != 6U) {
        return ::testing::AssertionFailure()
               << "the record has " << static_cast<int>(r.arg_count) << " arguments";
    }
    for (std::size_t i = 0; i < want.size(); ++i) {
        fixpp::log::ArgValue const& a = r.args[i];
        if (want[i].number) {
            if (a.kind != Kind::u64 || a.u64 != want[i].value) {
                return ::testing::AssertionFailure()
                       << "argument " << i << " is not the number " << want[i].value << " (kind "
                       << static_cast<int>(a.kind) << ")";
            }
        } else {
            std::string_view const got = a.kind == Kind::inline_str
                                             ? std::string_view{a.inl.data, a.inl.len}
                                             : std::string_view{"<not an inline string>"};
            if (a.kind != Kind::inline_str || got != want[i].text) {
                return ::testing::AssertionFailure() << "argument " << i << " reads \"" << got
                                                     << "\", want \"" << want[i].text << "\"";
            }
        }
    }
    return ::testing::AssertionSuccess();
}

std::vector<fixpp::log::Record> reject_records(fixpp::test_support::LogCapture& cap) {
    return cap.records_of(FIXPP_FORMAT_ID(kInboundRejectRecordFormat));
}

// A Reject(35=3) from the peer at seq; stamped now, or offset away from now.
std::vector<std::byte> rj_frame(rg::Scene const& s, seqnum_t seq, std::string_view extra,
                                std::chrono::seconds offset = {}) {
    return pframe(prec_version(), "3", std::to_string(seq), extra, s.sending_time(offset));
}
constexpr std::chrono::seconds kStale{-600};

// The two frames written since mark are Reject 10 naming SendingTime(52) for the inbound Reject
// numbered ref_seq, then a Logout.
::testing::AssertionResult reject10_then_logout(rg::Scene const& s, std::size_t mark,
                                                seqnum_t ref_seq) {
    if (s.sent.size() - mark != 2U || rg::field(s.sent[mark], 35) != "3" ||
        rg::field(s.sent[mark + 1], 35) != "5") {
        return ::testing::AssertionFailure()
               << "want a Reject then a Logout; the frame drew " << s.written(mark);
    }
    std::string const& rj = s.sent[mark];
    std::string const want = "45=" + std::to_string(ref_seq) + " 371=52 372=3 373=10 58=";
    std::string const got = "45=" + rg::field(rj, 45) + " 371=" + rg::field(rj, 371) +
                            " 372=" + rg::field(rj, 372) + " 373=" + rg::field(rj, 373) +
                            " 58=" + rg::field(rj, 58);
    if (got != want) {
        return ::testing::AssertionFailure() << "the Reject reads " << got << ", want " << want;
    }
    return ::testing::AssertionSuccess();
}

// count fields with distinct user-defined tags and the value "v".
std::string rj_filler(std::size_t count) {
    std::string out;
    for (std::size_t i = 0; i < count; ++i) out += std::to_string(5000 + i) + "=v\x01";
    return out;
}

}  // namespace

// [RED-first] tasks.md T061 (class row 18; User Story 2 scenarios 1 and 2; contract C-3.2): an
// inbound Reject at N with 45=7, 372=D, 371=54, 373=5 and a Text: the record is written before
// fromAdmin (its count read inside fromAdmin), fromAdmin once, never fromApp, NextNumIn N + 1
// persisted, nothing written, Active.
TEST(Refusal108, Tc7_InboundReject_FromAdminOnce_Logged) {
    fixpp::test_support::LogCapture cap;
    auto s = rj_active(cap, {.recording_store = true});
    ASSERT_TRUE(s);
    RejectProbe& app = probe(*s);
    std::optional<std::size_t> seen_at_from_admin;
    app.on_reject = [&] {
        auto const r = cap.flushed_records_of(FIXPP_FORMAT_ID(kInboundRejectRecordFormat));
        seen_at_from_admin = r ? r->size() : std::numeric_limits<std::size_t>::max();
    };
    seqnum_t const n = s->next_in();
    s->log->arm();
    auto const at = s->log->mark();
    auto const mark = s->sent.size();
    auto const r = s->feed(rj_frame(*s, n,
                                    "45=7\x01"
                                    "371=54\x01"
                                    "372=D\x01"
                                    "373=5\x01"
                                    "58=bad side\x01"));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(app.rejects, 1) << "fromAdmin for the Reject";
    EXPECT_EQ(seen_at_from_admin, std::optional<std::size_t>{1U})
        << "the record was not written before fromAdmin";
    EXPECT_EQ(app.from_app, 0) << "fromApp";
    EXPECT_EQ(s->sent.size(), mark) << "the Reject drew " << s->written(mark);
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_TRUE(advance_persisted(*s, at));
    EXPECT_EQ(s->state(), fsm_state::Active);
    auto const records = reject_records(cap);
    ASSERT_EQ(records.size(), 1U) << "the inbound Reject's records";
    EXPECT_TRUE(
        record_reads(records[0], {num(7), num(54), str("D"), num(5), str("bad side"), num(8)}));
}

// [RED-first] tasks.md T061 (contract C-3.2, C-3.6): fromAdmin vetoes the inbound Reject with
// wire_required_field_missing: exactly one Reject, 45=N, 372=3, 373=1, no 371; NextNumIn N + 1
// persisted; Active; the record written; fromApp never called.
TEST(Refusal108, Tc7_InboundRejectVetoed_RejectOfReject) {
    fixpp::test_support::LogCapture cap;
    auto s = rj_active(cap, {.recording_store = true});
    ASSERT_TRUE(s);
    RejectProbe& app = probe(*s);
    app.veto = fixpp::core::error::wire_required_field_missing;
    seqnum_t const n = s->next_in();
    s->log->arm();
    auto const at = s->log->mark();
    auto const mark = s->sent.size();
    auto const r = s->feed(rj_frame(*s, n,
                                    "45=7\x01"
                                    "372=D\x01"
                                    "58=no\x01"));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(app.rejects, 1) << "fromAdmin for the Reject";
    EXPECT_EQ(app.from_app, 0) << "fromApp";
    auto const rejects = s->of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the veto drew " << s->written(mark);
    EXPECT_EQ(s->sent.size() - mark, 1U) << "the veto drew " << s->written(mark);
    std::string const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << "RefSeqNum(45): " << rj;
    EXPECT_EQ(rg::field(rj, 372), "3") << "RefMsgType(372): " << rj;
    EXPECT_EQ(rg::field(rj, 373), "1") << "SessionRejectReason(373): " << rj;
    EXPECT_FALSE(has_field(rj, 371)) << "RefTagID(371): " << rj;
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_TRUE(advance_persisted(*s, at));
    EXPECT_EQ(s->state(), fsm_state::Active);
    auto const records = reject_records(cap);
    ASSERT_EQ(records.size(), 1U) << "the inbound Reject's records";
    EXPECT_TRUE(record_reads(records[0], {num(7), str(""), str("D"), str(""), str("no"), num(2)}));
}

// [RED-first] tasks.md T061 (contract C-3.3; spec D-7): an inbound Reject at N whose 373 is empty,
// on a validating session and on one without a validator: Reject 4 naming 373 (45=N, 372=3),
// NextNumIn N + 1, no fromAdmin, no record, Active.
TEST(Refusal108, InboundReject_EmptyRefusedBeforeFromAdmin) {
    for (bool const validating : {true, false}) {
        SCOPED_TRACE(validating ? "validating" : "without a validator");
        fixpp::test_support::LogCapture cap;
        auto s = rj_active(cap, {.validating = validating});
        ASSERT_TRUE(s);
        seqnum_t const n = s->next_in();
        auto const mark = s->sent.size();
        auto const r = s->feed(rj_frame(*s, n,
                                        "45=7\x01"
                                        "373=\x01"));
        EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
        EXPECT_TRUE(only_reject(*s, mark, std::to_string(n), 373, "3", 4, kText4));
        EXPECT_EQ(probe(*s).rejects, 0) << "fromAdmin";
        EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
        EXPECT_EQ(s->state(), fsm_state::Active);
        EXPECT_TRUE(reject_records(cap).empty()) << "a record for a refused Reject";
    }
}

// [RED-first] tasks.md T062 (spec D-20; contract C-8.4): a Text longer than 15 bytes: the record
// holds its first 15 bytes and its full length.
TEST(Refusal108, Tc7_InboundReject_LongText_PrefixAndLength) {
    fixpp::test_support::LogCapture cap;
    auto s = rj_active(cap, {});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    (void)s->feed(rj_frame(*s, n,
                           "45=7\x01"
                           "372=D\x01"
                           "58=ABCDEFGHIJKLMNOPQRSTUVWXYZ\x01"));
    EXPECT_EQ(probe(*s).rejects, 1) << "fromAdmin for the Reject";
    auto const records = reject_records(cap);
    ASSERT_EQ(records.size(), 1U) << "the inbound Reject's records";
    EXPECT_TRUE(record_reads(
        records[0], {num(7), str(""), str("D"), str(""), str("ABCDEFGHIJKLMNO"), num(26)}));
}

namespace {

// T062's InboundReject_NoApplication_Logged instances: Active with no Application, and
// LogonReceived (an Application registered, nothing delivered there).
struct NoDeliveryCase {
    const char* name;
    bool logon_received;
};
const NoDeliveryCase kNoDeliveryCases[] = {{"ActiveNoApplication", false}, {"LogonReceived", true}};
void PrintTo(NoDeliveryCase const& c, std::ostream* os) { *os << c.name; }
class Refusal108InboundRejectNoDelivery : public ::testing::TestWithParam<NoDeliveryCase> {};

}  // namespace

// [RED-first] tasks.md T062 (spec D-19; contract C-3.2): with no Application in Active, and
// in LogonReceived, an inbound Reject at N is logged and consumed: the record, NextNumIn N + 1,
// nothing written, nothing delivered, the state unchanged.
TEST_P(Refusal108InboundRejectNoDelivery, InboundReject_NoApplication_Logged) {
    fixpp::test_support::LogCapture cap;
    auto app = std::make_shared<RejectProbe>();
    auto s =
        GetParam().logon_received ? rj_logon_received(cap, app) : rj_active(cap, {.app = nullptr});
    ASSERT_TRUE(s);
    fsm_state const before = s->state();
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(rj_frame(*s, n,
                                    "45=1\x01"
                                    "373=0\x01"
                                    "58=t\x01"));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(s->sent.size(), mark) << "the Reject drew " << s->written(mark);
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_EQ(s->state(), before);
    if (GetParam().logon_received) {
        EXPECT_EQ(app->rejects, 0) << "fromAdmin in LogonReceived";
        EXPECT_EQ(app->from_app, 0) << "fromApp";
    }
    auto const records = reject_records(cap);
    ASSERT_EQ(records.size(), 1U) << "the inbound Reject's records";
    EXPECT_TRUE(record_reads(records[0], {num(1), str(""), str(""), num(0), str("t"), num(1)}));
}

INSTANTIATE_TEST_SUITE_P(Cases, Refusal108InboundRejectNoDelivery,
                         ::testing::ValuesIn(kNoDeliveryCases),
                         [](::testing::TestParamInfo<NoDeliveryCase> const& i) {
                             return std::string{i.param.name};
                         });

namespace {

// T062's InboundReject_LateParseFailure_RecordFieldsAbsent instances.
struct LateParseCase {
    const char* name;
    bool with_application;
};
const LateParseCase kLateParseCases[] = {{"NoApplication", false}, {"ApplicationActive", true}};
void PrintTo(LateParseCase const& c, std::ostream* os) { *os << c.name; }
class Refusal108InboundRejectLateParse : public ::testing::TestWithParam<LateParseCase> {};

}  // namespace

// [RED-first] tasks.md T062 (spec D-19; data-model E-7 step 3; contract C-3.2): a session
// without a validator (its gate runs no parse) whose inbound entry cap is lowered, as
// TooLowPeerLogout107.LateParseFailure_NoReset lowers it, so the inbound Reject at N fails the late
// parse. No Application: the record with every field absent and Text's length 0, the session up,
// NextNumIn N + 1. An Application in Active: the record, then the late-parse close
// (close_on_late_parse_failure_), no fromAdmin, no Reject written.
TEST_P(Refusal108InboundRejectLateParse, InboundReject_LateParseFailure_RecordFieldsAbsent) {
    fixpp::test_support::LogCapture cap;
    auto app = std::make_shared<RejectProbe>();
    auto s =
        rj_active(cap, {.app = GetParam().with_application ? app : nullptr, .validating = false});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    session_test_access::lower_inbound_entry_cap(*s->session,
                                                 fixpp::wire::default_max_offset_entries);
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, n,
                           "45=7\x01"
                           "58=late\x01" +
                               rj_filler(fixpp::wire::default_max_offset_entries + 100)));
    EXPECT_EQ(s->count("3", mark), 0U) << "a Reject: " << s->written(mark);
    if (GetParam().with_application) {
        EXPECT_EQ(app->rejects, 0) << "fromAdmin after a failed parse";
        EXPECT_FALSE(s->session->is_open()) << "the late-parse close";
    } else {
        EXPECT_TRUE(s->session->is_open()) << "the session was closed";
        EXPECT_EQ(s->state(), fsm_state::Active);
        EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    }
    auto const records = reject_records(cap);
    ASSERT_EQ(records.size(), 1U) << "the inbound Reject's records";
    EXPECT_TRUE(record_reads(records[0], {str(""), str(""), str(""), str(""), str(""), num(0)}));
}

INSTANTIATE_TEST_SUITE_P(Cases, Refusal108InboundRejectLateParse,
                         ::testing::ValuesIn(kLateParseCases),
                         [](::testing::TestParamInfo<LateParseCase> const& i) {
                             return std::string{i.param.name};
                         });

namespace {

// T062's InboundReject_Record_AbsentVsZeroVsNonNumeric instances (contract C-8.4): the inbound
// Reject's fields and the record's six arguments they give.
struct RecordCase {
    const char* name;
    const char* fields;
    std::array<WantArg, 6> want;
};
const RecordCase kRecordCases[] = {
    {"Absent371And373", "45=7\x01", {num(7), str(""), str(""), str(""), str(""), num(0)}},
    {"Absent45", "373=2\x01", {str(""), str(""), str(""), num(2), str(""), num(0)}},
    {"Zero",
     "45=7\x01"
     "371=0\x01"
     "373=0\x01",
     {num(7), num(0), str(""), num(0), str(""), num(0)}},
    {"NonNumeric373",
     "45=7\x01"
     "373=X\x01",
     {num(7), str(""), str(""), str("X"), str(""), num(0)}},
    {"NonNumeric45", "45=1A\x01", {str("1A"), str(""), str(""), str(""), str(""), num(0)}},
    {"Overflowing45",
     "45=99999999999999999999999\x01",
     {str("999999999999999"), str(""), str(""), str(""), str(""), num(0)}},
};
void PrintTo(RecordCase const& c, std::ostream* os) { *os << c.name; }
class Refusal108InboundRejectRecord : public ::testing::TestWithParam<RecordCase> {};

}  // namespace

// [RED-first] tasks.md T062 (contract C-8.4): on a session without a validator (so 373=X
// reaches the record), each inbound Reject at N is delivered and its record encodes 45, 371 and 373
// as a number when present and numeric, as an empty inline string when absent, and as their first
// 15 bytes inline otherwise (a value past the u64 range included), so an absent field never reads
// as a received 0.
TEST_P(Refusal108InboundRejectRecord, InboundReject_Record_AbsentVsZeroVsNonNumeric) {
    fixpp::test_support::LogCapture cap;
    auto s = rj_active(cap, {.validating = false});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    (void)s->feed(rj_frame(*s, n, GetParam().fields));
    EXPECT_EQ(probe(*s).rejects, 1) << "fromAdmin for the Reject";
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    auto const records = reject_records(cap);
    ASSERT_EQ(records.size(), 1U) << "the inbound Reject's records";
    EXPECT_TRUE(record_reads(records[0], GetParam().want));
}

INSTANTIATE_TEST_SUITE_P(Cases, Refusal108InboundRejectRecord, ::testing::ValuesIn(kRecordCases),
                         [](::testing::TestParamInfo<RecordCase> const& i) {
                             return std::string{i.param.name};
                         });

// [RED-first] tasks.md T063 (class row 7; User Story 2 scenario 4; contract C-3.3): an inbound
// Reject at N with a SendingTime outside the bound: Reject 10 naming 52, then the Logout, as for
// any other MsgType; consumed; no fromAdmin.
TEST(Refusal108, InboundReject_SendingTimeChecked) {
    fixpp::test_support::LogCapture cap;
    auto s = rj_active(cap, {});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(rj_frame(*s, n, "45=1\x01", kStale));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(reject10_then_logout(*s, mark, n));
    EXPECT_EQ(probe(*s).rejects, 0) << "fromAdmin";
    EXPECT_EQ(s->next_in(), n + 1) << "consumed";
}

// [pin; teeth M-18] tasks.md T063 (class row 7's 35=5 half; F-5): a Logout at N with a SendingTime
// outside the bound is processed as a Logout: fromAdmin once, the reply Logout, no Reject 10.
TEST(Refusal108, LogoutStaleSendingTime_ProcessedNoReject10) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r =
        s->feed(pframe(prec_version(), "5", std::to_string(n), "", s->sending_time(kStale)));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    expect_processed_logout(*s, mark);
}

namespace {

// The validation test dictionary's XML (validation_test_dictionary.hpp) with its Reject message
// removed: the same dictionary but for MsgType 3.
std::shared_ptr<const fixpp::dict::Dictionary> dictionary_without_msg_type_3() {
    constexpr std::string_view kOpen = R"(<message name="Reject" msgtype="3")";
    constexpr std::string_view kClose = "</message>";
    static_assert(fixpp::test_support::kValidationTestFix42Xml.contains(kOpen));
    std::string xml{fixpp::test_support::kValidationTestFix42Xml};
    auto const begin = xml.find(kOpen);
    xml.erase(begin, xml.find(kClose, begin) + kClose.size() - begin);
    constexpr std::size_t kBufSize = 128U * 1024U;
    // Destroyed in reverse order: the dictionary, then its resource, then the buffer.
    struct Owned {
        std::unique_ptr<std::array<std::byte, kBufSize>> buf;
        std::unique_ptr<std::pmr::monotonic_buffer_resource> mr;
        std::unique_ptr<const fixpp::dict::Dictionary> dict;
    };
    auto owned = std::make_shared<Owned>();
    owned->buf = std::make_unique<std::array<std::byte, kBufSize>>();
    owned->mr = std::make_unique<std::pmr::monotonic_buffer_resource>(owned->buf->data(),
                                                                      owned->buf->size());
    owned->dict = std::make_unique<const fixpp::dict::Dictionary>(
        fixpp::dict::XmlLoader{}.load_from_string(xml, owned->mr.get()));
    return std::shared_ptr<const fixpp::dict::Dictionary>{owned, owned->dict.get()};
}

}  // namespace

// [pin] tasks.md T069a (contract C-9 row 18): a validating session whose dictionary
// defines no MsgType 3 answers a well-formed Reject at N with Reject 45=N, 372=3, 373=11, alone;
// consumed and persisted; Active. Two such sessions answer each other's Rejects so without bound
// (B&L, T146).
TEST(Refusal108, InboundReject_NoMsgType3InDictionary_Reject11) {
    Version const& v = version_named("FIX42");
    auto const dict = dictionary_without_msg_type_3();
    ASSERT_TRUE(dict->message_fields("3").empty()) << "the dictionary defines MsgType 3";
    ASSERT_FALSE(dict->message_fields("A").empty()) << "the dictionary lost its Logon";
    auto s = version_scene(
        v, [&dict](fixpp::session::SessionConfig& c) { c.dictionary = dict; },
        rg::Options{.validate = true, .recording_store = true, .recording_store_persistent = true});
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    seqnum_t const n = s->next_in();
    s->log->arm();
    auto const at = s->log->mark();
    auto const mark = s->sent.size();
    (void)s->feed(vframe(v, *s, "3", n,
                         "45=1\x01"
                         "373=0\x01"));
    auto const rejects = s->of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the Reject drew " << s->written(mark);
    EXPECT_EQ(s->sent.size() - mark, 1U) << "the Reject drew " << s->written(mark);
    std::string const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 45), std::to_string(n)) << rj;
    EXPECT_EQ(rg::field(rj, 372), "3") << rj;
    EXPECT_EQ(rg::field(rj, 373), "11") << "SessionRejectReason(373): " << rj;
    EXPECT_EQ(s->next_in(), n + 1) << "not consumed";
    EXPECT_TRUE(advance_persisted(*s, at));
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// ── tasks.md T064: Refusal108Stale52.Precedence_InboundRejectStale52 (contract C-9a's pairs
// for an inbound Reject with a stale SendingTime) ──
//
// Each row sends a Reject(35=3) with a SendingTime outside the bound in its pair's shape, on the
// precedence rig's validating session, and asserts the pair's "After" and "NextNumIn after" cells.

namespace {

// Past the resend gap deadline with the gap g open (as row_e3_gap_deadline reaches it): the
// TestRequest after one quiet HeartBtInt, answered by a Heartbeat above NextNumIn, then one
// HeartBtInt and a second. False after a failed setup step, reported.
bool past_gap_deadline(rg::Scene& s, rg::Gap const& g) {
    auto const e = s.mock->steady_now();
    std::string const id = pending_test_request(s);
    if (id.empty()) return false;
    (void)s.feed(pf(s, "0", g.n + rg::kGapWidth + 1, "112=" + id + "\x01"));
    if (s.test_request_pending()) {
        ADD_FAILURE() << "setup: the Heartbeat did not answer";
        return false;
    }
    s.pass(rg::kHeartBtInt + std::chrono::seconds{1});
    if (s.mock->steady_now() - e < rg::kGapBound || !s.resend_outstanding() ||
        s.state() != fsm_state::Active) {
        ADD_FAILURE() << "setup: not past the bound: " << s.written(g.mark);
        return false;
    }
    return true;
}

// MsgSeqNumZero: 34=0. Before 108: the silent ending.
void r1_msg_seq_num_zero() {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, 0, "45=1\x01", kStale));
    EXPECT_TRUE(reject10_then_logout(*s, mark, 0));
    EXPECT_EQ(s->next_in(), n) << "kept";
}

// TooHigh: above NextNumIn, no resend outstanding. Today: fixpp's ResendRequest.
void r2_too_high() {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, n + 5, "45=1\x01", kStale));
    EXPECT_TRUE(reject10_then_logout(*s, mark, n + 5));
    EXPECT_FALSE(s->resend_outstanding()) << "AwaitingResend entered";
    EXPECT_EQ(s->next_in(), n) << "kept";
}

// PossDupStage1: 43=Y at N with a stale 52 and the OrigSendingTime(122) field orig_122 makes.
// Today: stage 1 passes (processed), Arm C's Reject 1 naming 122, or Arm D's Reject 10 naming 122
// and the Logout.
void r3(std::string (*orig_122)(rg::Scene const&)) {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, n, "43=Y\x01" + orig_122(*s) + "45=1\x01", kStale));
    EXPECT_TRUE(reject10_then_logout(*s, mark, n));
    EXPECT_EQ(s->next_in(), n + 1) << "consumed";
}
void r3_valid_122() {
    r3([](rg::Scene const& s) { return "122=" + s.sending_time(kStale) + "\x01"; });
}
void r3_absent_122() {
    r3([](rg::Scene const&) { return std::string{}; });
}
void r3_unparseable_122() {
    r3([](rg::Scene const&) { return std::string{"122=NOT-A-TIME\x01"}; });
}
void r3_later_122() {
    r3([](rg::Scene const& s) {
        return "122=" + s.sending_time(kStale + std::chrono::seconds{100}) + "\x01";
    });
}
// 10c1d: off NextNumIn with a resend outstanding past its bound, 122 absent. Today: the
// deadline's Logout, nothing consumed.
void r3_gap_deadline() {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    ASSERT_TRUE(past_gap_deadline(*s, g));
    seqnum_t const at = g.n + rg::kGapWidth + 2;
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, at,
                           "43=Y\x01"
                           "45=1\x01",
                           kStale));
    EXPECT_TRUE(reject10_then_logout(*s, mark, at));
    EXPECT_EQ(s->next_in(), g.n) << "kept";
}

// TooLow: below NextNumIn. Today: the too-low Logout.
void r4_too_low() {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    (void)s->feed(pf(*s, "0", n, ""));
    ASSERT_EQ(s->next_in(), n + 1) << "setup";
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, n, "45=1\x01", kStale));
    EXPECT_TRUE(reject10_then_logout(*s, mark, n));
    EXPECT_EQ(s->next_in(), n + 1) << "kept";
}

// TooLowPossDup: below NextNumIn, 43=Y. Today: ignored.
void r5_too_low_poss_dup() {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    (void)s->feed(pf(*s, "0", n, ""));
    ASSERT_EQ(s->next_in(), n + 1) << "setup";
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, n,
                           "43=Y\x01"
                           "122=" +
                               s->sending_time(kStale) +
                               "\x01"
                               "45=1\x01",
                           kStale));
    EXPECT_TRUE(reject10_then_logout(*s, mark, n));
    EXPECT_EQ(s->next_in(), n + 1) << "kept";
}

// TooHighResendOutstanding: above NextNumIn with a resend outstanding. Today: ignored.
void r6_too_high_resend_outstanding() {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    seqnum_t const at = g.n + rg::kGapWidth + 1;
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, at, "45=1\x01", kStale));
    EXPECT_TRUE(reject10_then_logout(*s, mark, at));
    EXPECT_EQ(s->next_in(), g.n) << "kept";
}

// LogonReceived: Today: persisted. After: Reject 10, then Disconnected with no Logout.
void r7_logon_received() {
    auto s = prec_logon_received();
    ASSERT_TRUE(s);
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, 2, "45=1\x01", kStale));
    EXPECT_TRUE(only_reject(*s, mark, "2", 52, "3", 10, ""));
    EXPECT_EQ(s->state(), fsm_state::Disconnected);
    EXPECT_EQ(s->next_in(), 3U) << "consumed";
}

// Overflow: at the expected number when NextNumIn cannot advance. Today and After (a pin):
// Disconnected, nothing written, store_seqnum_overflow.
void r8_overflow() {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    auto& mgr = session_test_access::seqnum_mgr(*s->session);
    fixpp::session::seqnum_manager_test_access::set_counters(mgr, fixpp::session::seqnum_max,
                                                             mgr.next_outbound_unsafe());
    auto const mark = s->sent.size();
    auto const r = s->feed(rj_frame(*s, fixpp::session::seqnum_max, "45=1\x01", kStale));
    ASSERT_FALSE(r.has_value()) << "on_inbound_frame returned success";
    EXPECT_EQ(r.error(), fixpp::core::error::store_seqnum_overflow);
    EXPECT_EQ(s->sent.size(), mark) << "the frame drew " << s->written(mark);
    EXPECT_EQ(s->state(), fsm_state::Disconnected);
}

// GapDeadline: off NextNumIn with a resend outstanding past its bound. Today: the deadline's
// Logout.
void r9_gap_deadline() {
    auto s = prec_active({});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    ASSERT_TRUE(past_gap_deadline(*s, g));
    seqnum_t const at = g.n + rg::kGapWidth + 2;
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, at, "45=1\x01", kStale));
    EXPECT_TRUE(reject10_then_logout(*s, mark, at));
    EXPECT_EQ(s->next_in(), g.n) << "kept";
}

// RK and RKn: sequence validation off, off NextNumIn, with an Application or none. Today:
// delivered to fromAdmin without advance, or nothing.
void rk(PrecOpts o) {
    o.seq_validation = false;
    auto s = prec_active(o);
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    (void)s->feed(rj_frame(*s, n + 5, "45=1\x01", kStale));
    EXPECT_TRUE(reject10_then_logout(*s, mark, n + 5));
    if (o.app) {
        EXPECT_EQ(counter(*s).from_admin_count("3"), 0) << "fromAdmin";
    }
    EXPECT_EQ(s->next_in(), n) << "kept";
}
void rk_knob_off() { rk({}); }
void rk_knob_off_no_application() { rk({.app = nullptr}); }

struct Stale52Row {
    const char* name;
    void (*run)();
};
const Stale52Row kStale52Rows[] = {
    {"MsgSeqNumZero", r1_msg_seq_num_zero},
    {"TooHigh", r2_too_high},
    {"PossDupStage1Valid122", r3_valid_122},
    {"PossDupStage1Absent122", r3_absent_122},
    {"PossDupStage1Unparseable122", r3_unparseable_122},
    {"PossDupStage1Later122", r3_later_122},
    {"PossDupStage1GapDeadline", r3_gap_deadline},
    {"TooLow", r4_too_low},
    {"TooLowPossDup", r5_too_low_poss_dup},
    {"TooHighResendOutstanding", r6_too_high_resend_outstanding},
    {"LogonReceived", r7_logon_received},
    {"Overflow", r8_overflow},
    {"GapDeadline", r9_gap_deadline},
    {"KnobOff", rk_knob_off},
    {"KnobOffNoApplication", rk_knob_off_no_application},
};
void PrintTo(Stale52Row const& r, std::ostream* os) { *os << r.name; }
class Refusal108Stale52 : public ::testing::TestWithParam<Stale52Row> {};

}  // namespace

// [RED-first; Overflow a pin; teeth M-30] tasks.md T064 (contract C-9a's pairs for an
// inbound Reject with a stale SendingTime): each instance is one pair row; its base reading is the
// pair's "Today" cell.
TEST_P(Refusal108Stale52, Precedence_InboundRejectStale52) { GetParam().run(); }

INSTANTIATE_TEST_SUITE_P(Rows, Refusal108Stale52, ::testing::ValuesIn(kStale52Rows),
                         [](::testing::TestParamInfo<Stale52Row> const& i) {
                             return std::string{i.param.name};
                         });

// ── Phase 7 (tasks.md T070): the GapFill reaches fromAdmin ──────────────────────────────────────
//
// The precedence rig's validating session (FIX.4.2, stock dictionary), sequence validation on.

namespace {

// fromAdmin counts the SequenceReset(35=4) frames it sees and vetoes them with veto when set.
class GapFillProbe final : public rg::GapApp {
public:
    int gap_fills = 0;
    std::optional<fixpp::core::error> veto;

    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        if (msg.msg_type() != "4") return {};
        ++gap_fills;
        if (veto) return std::unexpected(*veto);
        return {};
    }
};

}  // namespace

// [RED-first] tasks.md T070 (User Story 4 scenario 1; contract C-3.4): an in-sequence GapFill at N
// with NewSeqNo N + 5: fromAdmin once, NextNumIn N + 5, nothing written, Active.
TEST(Refusal108, GapFill_FromAdminOnce) {
    auto app = std::make_shared<GapFillProbe>();
    auto s = prec_active({.app = app});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "4", n,
                              "123=Y\x01"
                              "36=" +
                                  std::to_string(n + 5) + "\x01"));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(app->gap_fills, 1) << "fromAdmin for the GapFill";
    EXPECT_EQ(s->next_in(), n + 5) << "NewSeqNo not applied";
    EXPECT_EQ(s->sent.size(), mark) << "the GapFill drew " << s->written(mark);
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// [RED-first] tasks.md T070 (User Story 4 scenario 2; contract C-3.4): a gap open from N (fixpp's
// ResendRequest outstanding); the GapFill at N that would close it (NewSeqNo past the gap's far
// end), vetoed with wire_field_value_out_of_range: one Reject 45=N, 372=4, 373=5, no 371; NewSeqNo
// not applied; NextNumIn N + 1 persisted; the resend still outstanding; Active.
TEST(Refusal108, GapFillVeto_NewSeqNoNotApplied) {
    auto app = std::make_shared<GapFillProbe>();
    app->veto = fixpp::core::error::wire_field_value_out_of_range;
    auto s = prec_active({.app = app, .recording_store = true});
    ASSERT_TRUE(s);
    rg::Gap const g = prec_gap(*s);
    ASSERT_NE(g.n, 0U);
    seqnum_t const beyond_gap = g.n + rg::kGapWidth + 1;
    s->log->arm();
    auto const at = s->log->mark();
    auto const mark = s->sent.size();
    auto const r = s->feed(pf(*s, "4", g.n,
                              "123=Y\x01"
                              "36=" +
                                  std::to_string(beyond_gap) + "\x01"));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(app->gap_fills, 1) << "fromAdmin for the GapFill";
    auto const rejects = s->of_type("3", mark);
    ASSERT_EQ(rejects.size(), 1U) << "the veto drew " << s->written(mark);
    EXPECT_EQ(s->sent.size() - mark, 1U) << "the veto drew " << s->written(mark);
    std::string const& rj = rejects.front();
    EXPECT_EQ(rg::field(rj, 45), std::to_string(g.n)) << "RefSeqNum(45): " << rj;
    EXPECT_EQ(rg::field(rj, 372), "4") << "RefMsgType(372): " << rj;
    EXPECT_EQ(rg::field(rj, 373), "5") << "SessionRejectReason(373): " << rj;
    EXPECT_FALSE(has_field(rj, 371)) << "RefTagID(371): " << rj;
    EXPECT_EQ(s->next_in(), g.n + 1) << "NewSeqNo applied, or the +1 not taken";
    EXPECT_TRUE(advance_persisted(*s, at));
    EXPECT_TRUE(s->resend_outstanding()) << "the resend state changed";
    EXPECT_EQ(s->state(), fsm_state::Active);
}

// ── Phase 8a (tasks.md T076, T077, T080): a wrong BeginString is answered, and the guard order is
// QuickFIX C++'s ──
//
// TC 2(i)'s cells run on the Phase 2 rig (version_scene, vframe) on FIX.4.4; the order pairs on
// the precedence rig (FIX.4.2). A wrong BeginString's frame is the session's frame with
// 8=FIXT.1.1. Each pair with a LogonReceived instance is a TEST_P of its own suite, as
// Refusal108Precedence.

namespace {

// v with BeginString(8) FIXT.1.1: vframe on it writes the frames of a peer whose BeginString is
// wrong for v's session.
Version wrong_begin_string(Version const& v) {
    return Version{.label = "FIXT11_on_wire",
                   .begin_string = "FIXT.1.1",
                   .dict_file = v.dict_file,
                   .fixt = false};
}

// The one frame written since mark is a Logout whose Text(58) is text.
::testing::AssertionResult only_identity_logout(rg::Scene const& s, std::size_t mark,
                                                std::string_view text) {
    if (s.sent.size() - mark != 1U || s.count("5", mark) != 1U) {
        return ::testing::AssertionFailure()
               << "want one Logout; the frame drew " << s.written(mark);
    }
    if (rg::field(s.sent.back(), 58) != text) {
        return ::testing::AssertionFailure()
               << "the Logout's Text reads \"" << rg::field(s.sent.back(), 58) << "\", want \""
               << text << "\"";
    }
    return ::testing::AssertionSuccess();
}

// The two frames written since mark are Reject 10 naming SendingTime(52) for the frame of this
// MsgType numbered ref_seq, then a Logout; with logout false, the Reject alone.
::testing::AssertionResult reject10_for(rg::Scene const& s, std::size_t mark, seqnum_t ref_seq,
                                        std::string_view msg_type, bool logout) {
    std::size_t const want_frames = logout ? 2U : 1U;
    if (s.sent.size() - mark != want_frames || rg::field(s.sent[mark], 35) != "3" ||
        (logout && rg::field(s.sent[mark + 1], 35) != "5")) {
        return ::testing::AssertionFailure()
               << (logout ? "want a Reject then a Logout" : "want one Reject")
               << "; the frame drew " << s.written(mark);
    }
    std::string const& rj = s.sent[mark];
    std::string const want =
        "45=" + std::to_string(ref_seq) + " 371=52 372=" + std::string{msg_type} + " 373=10";
    std::string const got = "45=" + rg::field(rj, 45) + " 371=" + rg::field(rj, 371) +
                            " 372=" + rg::field(rj, 372) + " 373=" + rg::field(rj, 373);
    if (got != want) {
        return ::testing::AssertionFailure() << "the Reject reads " << got << ", want " << want;
    }
    return ::testing::AssertionSuccess();
}

enum class OrderState : std::uint8_t { active, logon_received };
struct OrderCase {
    const char* name;
    OrderState state;
};
const OrderCase kOrderCases[] = {{"Active", OrderState::active},
                                 {"LogonReceived", OrderState::logon_received}};
std::string order_case_name(::testing::TestParamInfo<OrderCase> const& i) { return i.param.name; }
void PrintTo(OrderCase const& c, std::ostream* os) { *os << c.name; }

std::unique_ptr<rg::Scene> order_scene(OrderCase const& c) {
    return c.state == OrderState::active ? prec_active({}) : prec_logon_received();
}

class Refusal108OrderBeginString : public ::testing::TestWithParam<OrderCase> {};
class Refusal108OrderSendingTime : public ::testing::TestWithParam<OrderCase> {};

}  // namespace

// [RED-first] tasks.md T076 (class row 5; TC 2(i); User Story 3 scenarios 1 and 3; contract C-4.1;
// quickstart §2 step 4): an Active FIX.4.4 session, a Heartbeat at N with 8=FIXT.1.1. The frame is
// not counted as garbled (the first assertion); then a Logout whose Text names the received and the
// expected BeginString, no Reject, NextNumIn N + 1 persisted, Active through the wait and
// Disconnected at its bound.
TEST(Refusal108, Tc2i_BeginStringMismatch_LogoutWaitDisconnect) {
    Version const& v = version_named("FIX44");
    auto s = version_scene(
        v, {},
        rg::Options{.validate = true, .recording_store = true, .recording_store_persistent = true});
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    seqnum_t const n = s->next_in();
    auto const garbled = s->session->garbled_frame_count();
    s->log->arm();
    auto const at = s->log->mark();
    auto const mark = s->sent.size();
    auto const r = s->feed(vframe(wrong_begin_string(v), *s, "0", n));
    EXPECT_EQ(s->session->garbled_frame_count(), garbled) << "the frame was counted as garbled";
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(only_identity_logout(*s, mark,
                                     "Incorrect BeginString: received FIXT.1.1, expected FIX.4.4"));
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_TRUE(advance_persisted(*s, at));
    fixpp::test_support::expect_r2_wait(s->read_r2_wait(), "the BeginString Logout");
}

// [RED-first] tasks.md T076 (pairs B1, B2; contract C-4.1, C-4.4; teeth M-8): a validating session,
// a Heartbeat at N with 8=FIXT.1.1 and ClOrdID(11), which the dictionary does not define for a
// Heartbeat: a fault the validate gate answers on the base and the head alike (an empty String
// value is not one on the base). Active: the BeginString Logout alone, NextNumIn N + 1, the wait
// armed (Active). LogonReceived: the silent ending, nothing written, NextNumIn kept.
TEST_P(Refusal108OrderBeginString, Order_BeginStringBeforeValidation) {
    bool const active = GetParam().state == OrderState::active;
    auto s = order_scene(GetParam());
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    (void)s->feed(vframe(wrong_begin_string(prec_version()), *s, "0", n, "11=ORD1\x01"));
    if (active) {
        EXPECT_TRUE(only_identity_logout(
            *s, mark, "Incorrect BeginString: received FIXT.1.1, expected FIX.4.2"));
        EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
        EXPECT_EQ(s->state(), fsm_state::Active) << "the wait was not armed";
    } else {
        EXPECT_EQ(s->sent.size(), mark) << "the frame drew " << s->written(mark);
        EXPECT_EQ(s->next_in(), n) << "NextNumIn";
        EXPECT_EQ(s->state(), fsm_state::Disconnected);
    }
}

INSTANTIATE_TEST_SUITE_P(States, Refusal108OrderBeginString, ::testing::ValuesIn(kOrderCases),
                         order_case_name);

// [RED-first] tasks.md T077 (contract C-4.1; teeth M-27): a Logout at N with 8=FIXT.1.1,
// reset_on_logout on, an Application registered: the BeginString Logout as the reply, Disconnected
// at the frame with the mock clock not moved (no wait), NextNumIn N + 1 (a reset would read 1), no
// fromAdmin for the Logout.
TEST(Refusal108, Tc2i_WrongBeginStringLogout_ReplyNoWait_NotProcessed) {
    Version const& v = version_named("FIX44");
    auto s = version_scene(
        v, [](fixpp::session::SessionConfig& c) { c.reset_on_logout = true; },
        rg::Options{.validate = true, .app = std::make_shared<FromAdminCounter>()});
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(vframe(wrong_begin_string(v), *s, "5", n));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(only_identity_logout(*s, mark,
                                     "Incorrect BeginString: received FIXT.1.1, expected FIX.4.4"));
    EXPECT_EQ(s->state(), fsm_state::Disconnected) << "the reply Logout left the session waiting";
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_EQ(counter(*s).from_admin_count("5"), 0) << "the wrong-BeginString Logout was processed";
}

// [RED-first] tasks.md T080 (pairs T1, T2; User Story 3 scenario 5; contract C-4.4; teeth M-9): a
// Heartbeat at N with a SendingTime outside the bound and a wrong TargetCompID(56). Active: Reject
// 10 naming 52, the Logout, Active through the wait and Disconnected at its bound; consumed.
// LogonReceived: Reject 10, then Disconnected with no Logout; consumed.
TEST_P(Refusal108OrderSendingTime, Order_SendingTimeBeforeCompId) {
    bool const active = GetParam().state == OrderState::active;
    auto s = order_scene(GetParam());
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    (void)s->feed(
        pframe(prec_version(), "0", std::to_string(n), "", s->sending_time(kStale), "XX"));
    EXPECT_TRUE(reject10_for(*s, mark, n, "0", /*logout=*/active));
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    if (active) {
        fixpp::test_support::expect_r2_wait(s->read_r2_wait(), "the SendingTime Logout");
    } else {
        EXPECT_EQ(s->state(), fsm_state::Disconnected);
    }
}

INSTANTIATE_TEST_SUITE_P(States, Refusal108OrderSendingTime, ::testing::ValuesIn(kOrderCases),
                         order_case_name);

// ── tasks.md T087d: C-4.1's advance whatever MsgSeqNum(34) and MsgType(35) say ─────────────────

namespace {

struct AdvanceCase {
    const char* name;
    const char* msg_type;
    int offset;  // the frame's 34 is N + offset
    bool new_seq_no;
};
const AdvanceCase kAdvanceCases[] = {{"SequenceResetAtN", "4", 0, true},
                                     {"HeartbeatAboveN", "0", 5, false},
                                     {"HeartbeatBelowN", "0", -1, false}};
std::string advance_case_name(::testing::TestParamInfo<AdvanceCase> const& i) {
    return i.param.name;
}
void PrintTo(AdvanceCase const& c, std::ostream* os) { *os << c.name; }

class Refusal108Tc2iAdvance : public ::testing::TestWithParam<AdvanceCase> {};

}  // namespace

// [RED-first] tasks.md T087d (contract C-4.1; teeth M-10): an Active FIX.4.4 session and a frame
// with 8=FIXT.1.1: a Reset-mode SequenceReset at N, a Heartbeat at N + 5, a Heartbeat at N - 1.
// Each draws the BeginString Logout alone and NextNumIn N + 1, persisted, with the wait armed
// (Active). consume_rejected_seqnum_'s rule keeps N for the SequenceReset, and check_inbound of the
// frame's 34 keeps N for the two Heartbeats, so either reading of step 1 in place of C-4.1's fails
// here.
TEST_P(Refusal108Tc2iAdvance, Tc2i_BeginStringMismatch_AdvancesWhatever34And35) {
    AdvanceCase const& c = GetParam();
    Version const& v = version_named("FIX44");
    auto s = version_scene(
        v, {},
        rg::Options{.validate = true, .recording_store = true, .recording_store_persistent = true});
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    seqnum_t const n = s->next_in();
    s->log->arm();
    auto const at = s->log->mark();
    auto const mark = s->sent.size();
    auto const seq = static_cast<std::uint32_t>(static_cast<std::int64_t>(n) + c.offset);
    std::string const extra =
        c.new_seq_no ? "36=" + std::to_string(n + 10) + "\x01" : std::string{};
    auto const r = s->feed(vframe(wrong_begin_string(v), *s, c.msg_type, seq, extra));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(only_identity_logout(*s, mark,
                                     "Incorrect BeginString: received FIXT.1.1, expected FIX.4.4"));
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_TRUE(advance_persisted(*s, at));
    EXPECT_EQ(s->state(), fsm_state::Active) << "the wait was not armed";
}

INSTANTIATE_TEST_SUITE_P(Frames, Refusal108Tc2iAdvance, ::testing::ValuesIn(kAdvanceCases),
                         advance_case_name);

// ── Phase 8b (tasks.md T078 to T082): a present wrong CompID, and the identity arm's claim ──────

namespace {

namespace t104 = fixpp::test_support::t104;

// The two frames written since mark are Reject 9 naming tag for the frame of this MsgType numbered
// ref_seq, with the Text C-4.2 gives, then a Logout whose Text(58) is logout_text.
::testing::AssertionResult reject9_then_logout(rg::Scene const& s, std::size_t mark,
                                               seqnum_t ref_seq, std::string_view msg_type,
                                               std::uint32_t tag, std::string_view logout_text) {
    if (s.sent.size() - mark != 2U || rg::field(s.sent[mark], 35) != "3" ||
        rg::field(s.sent[mark + 1], 35) != "5") {
        return ::testing::AssertionFailure()
               << "want a Reject then a Logout; the frame drew " << s.written(mark);
    }
    std::string const& rj = s.sent[mark];
    std::string const want = "45=" + std::to_string(ref_seq) + " 371=" + std::to_string(tag) +
                             " 372=" + std::string{msg_type} + " 373=9 58=CompID problem";
    std::string const got = "45=" + rg::field(rj, 45) + " 371=" + rg::field(rj, 371) +
                            " 372=" + rg::field(rj, 372) + " 373=" + rg::field(rj, 373) +
                            " 58=" + rg::field(rj, 58);
    if (got != want) {
        return ::testing::AssertionFailure() << "the Reject reads " << got << ", want " << want;
    }
    if (rg::field(s.sent[mark + 1], 58) != logout_text) {
        return ::testing::AssertionFailure()
               << "the Logout's Text reads \"" << rg::field(s.sent[mark + 1], 58) << "\", want \""
               << logout_text << "\"";
    }
    return ::testing::AssertionSuccess();
}

// "<35>;" of each frame written since mark.
std::string types_since(rg::Scene const& s, std::size_t mark) {
    std::string out;
    for (auto i = mark; i < s.sent.size(); ++i) out += rg::field(s.sent[i], 35) + ";";
    return out;
}

// A Heartbeat on rg::Scene (FIX.4.2) from the peer with 8=FIXT.1.1.
std::vector<std::byte> fixt_heartbeat(rg::Scene const& s, std::uint32_t seq) {
    return vframe(wrong_begin_string(version_named("FIX42")), s, "0", seq);
}

// A Heartbeat on rg::Scene from a SenderCompID(49) that is not the peer's.
std::vector<std::byte> other_49_heartbeat(rg::Scene const& s, std::uint32_t seq) {
    return rg::Scene::raw("0", seq, "XX", s.sending_time());
}

// A Rol104 (reset_on_logout on) whose peer's too-high Logout at N + gap left 103's mark pending.
// Its fromAdmin accepts the Logout, so the claim owes the reset.
[[nodiscard]] bool mark_pending(t104::Rol104& r, seqnum_t n, std::uint32_t gap) {
    (void)r.s.feed(r.s.logout(n + gap));
    return r.phase() == t104::kPending && r.app->from_admin_count("5") == 1;
}

struct ClaimCase {
    const char* name;
    bool comp_id;
};
const ClaimCase kClaimCases[] = {{"CompId", true}, {"BeginString", false}};
std::string claim_case_name(::testing::TestParamInfo<ClaimCase> const& i) { return i.param.name; }
void PrintTo(ClaimCase const& c, std::ostream* os) { *os << c.name; }
class Refusal108ClaimsMark : public ::testing::TestWithParam<ClaimCase> {};

struct NotConsumedCase {
    const char* name;
    const char* msg_type;
    bool gap_fill;
};
const NotConsumedCase kNotConsumedCases[] = {
    {"GapFill", "4", true}, {"SequenceReset", "4", false}, {"Logon", "A", false}};
std::string not_consumed_name(::testing::TestParamInfo<NotConsumedCase> const& i) {
    return i.param.name;
}
void PrintTo(NotConsumedCase const& c, std::ostream* os) { *os << c.name; }
class Refusal108Tc2kNotConsumed : public ::testing::TestWithParam<NotConsumedCase> {};

enum class FitCase : std::uint8_t { configured_comp_ids, received_comp_id };
std::string fit_case_name(::testing::TestParamInfo<FitCase> const& i) {
    return i.param == FitCase::configured_comp_ids ? "ConfiguredCompIds" : "ReceivedCompId";
}
class Refusal108DoesNotFit : public ::testing::TestWithParam<FitCase> {};

// A hold the cells below wait for at most, well inside HookedStore's own bound.
constexpr auto kIdentityHoldWindow =
    std::chrono::duration_cast<std::chrono::milliseconds>(fixpp::test_support::kHoldBound) / 4;

}  // namespace

// [RED-first] tasks.md T078 (class row 6; TC 2(k); User Story 3 scenario 2; contract C-4.2): an
// Active FIX.4.4 session, check_comp_id on, a Heartbeat at N whose SenderCompID(49) is XX: Reject
// 45=N, 371=49, 372=0, 373=9, Text "CompID problem"; then a Logout whose Text names the field and
// the received value; NextNumIn N + 1, persisted; Active through the wait and Disconnected at its
// bound.
TEST(Refusal108, Tc2k_CompIdMismatch_Reject9With371_Logout) {
    Version const& v = version_named("FIX44");
    auto s = version_scene(
        v, {},
        rg::Options{.validate = true, .recording_store = true, .recording_store_persistent = true});
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    seqnum_t const n = s->next_in();
    s->log->arm();
    auto const at = s->log->mark();
    auto const mark = s->sent.size();
    auto const r = s->feed(vframe(v, *s, "0", n, {}, "XX"));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(reject9_then_logout(*s, mark, n, "0", 49, "Incorrect SenderCompID: received XX"));
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_TRUE(advance_persisted(*s, at));
    fixpp::test_support::expect_r2_wait(s->read_r2_wait(), "the CompID Logout");
}

// [RED-first] tasks.md T078 (contract C-4.2): both CompIDs wrong; the Reject names 49 and the
// Logout SenderCompID.
TEST(Refusal108, Tc2k_BothWrong_371Is49) {
    Version const& v = version_named("FIX44");
    auto s = version_scene(v);
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(vframe(v, *s, "0", n, {}, "XX", "YY"));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(reject9_then_logout(*s, mark, n, "0", 49, "Incorrect SenderCompID: received XX"));
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_EQ(s->state(), fsm_state::Active) << "the wait was not armed";
}

// [RED-first] tasks.md T078 (FR-013; spec D-14, D-16; data-model E-6 step 0a): reset_on_logout on
// and 103's mark pending (the peer's too-high Logout at N + 3, accepted by fromAdmin). A frame at N
// that fails an identity check: the identity Logout (after Reject 9 for the CompID kind) claims the
// mark, and the claim's owed reset follows that Logout, once. The BeginString instance is a
// Heartbeat with 8=FIXT.1.1, the CompID one a Heartbeat with 49=XX.
TEST_P(Refusal108ClaimsMark, IdentityLogout_ClaimsPendingMark) {
    bool const comp_id = GetParam().comp_id;
    t104::Rol104 r{fixpp::session::session_role::initiator};
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    seqnum_t const n = s.next_in();
    ASSERT_TRUE(mark_pending(r, n, 3)) << "setup: no pending mark";
    auto const mark = s.sent.size();
    auto const res = s.feed(comp_id ? other_49_heartbeat(s, n) : fixt_heartbeat(s, n));
    EXPECT_TRUE(res.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(r.phase(), t104::kNone) << "the identity Logout did not claim the mark";
    EXPECT_EQ(types_since(s, mark), comp_id ? "3;5;" : "5;")
        << "the frame drew " << s.written(mark);
    EXPECT_EQ(r.reset_tos().size(), 1U) << "the claim's owed reset, once";
    EXPECT_EQ(r.store_numbers(t104::store_kind::hooked), (t104::Rol104::Numbers{.in = 1, .out = 1}))
        << "the store after the owed reset";
}

INSTANTIATE_TEST_SUITE_P(Kinds, Refusal108ClaimsMark, ::testing::ValuesIn(kClaimCases),
                         claim_case_name);

// [RED-first] tasks.md T079 (contract C-4.2; teeth M-27): a Logout at N whose SenderCompID(49)
// is XX, reset_on_logout on, an Application registered: Reject 9 (372=5), then the reply Logout,
// Disconnected at the frame with the mock clock not moved (no wait), NextNumIn N + 1 (a reset would
// read 1), no fromAdmin for the Logout.
TEST(Refusal108, Tc2k_Logout_Reject9_ReplyNoWait_NotProcessed) {
    Version const& v = version_named("FIX44");
    auto s = version_scene(
        v, [](fixpp::session::SessionConfig& c) { c.reset_on_logout = true; },
        rg::Options{.validate = true, .app = std::make_shared<FromAdminCounter>()});
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(vframe(v, *s, "5", n, {}, "XX"));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(reject9_then_logout(*s, mark, n, "5", 49, "Incorrect SenderCompID: received XX"));
    EXPECT_EQ(s->state(), fsm_state::Disconnected) << "the reply Logout left the session waiting";
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn";
    EXPECT_EQ(counter(*s).from_admin_count("5"), 0) << "the wrong-CompID Logout was processed";
}

// [RED-first] tasks.md T079 (contract C-4.2): a GapFill, a Reset-mode SequenceReset and a Logon
// at N whose TargetCompID(56) is YY: Reject 9 naming 56, then the Logout; NextNumIn kept (a Reject
// does not consume a SequenceReset's or a Logon's number); the wait armed (Active).
TEST_P(Refusal108Tc2kNotConsumed, Tc2k_SequenceResetAndLogon_NotConsumed) {
    NotConsumedCase const& c = GetParam();
    Version const& v = version_named("FIX44");
    auto s = version_scene(v);
    ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    std::string const extra = std::string_view{c.msg_type} == "A"
                                  ? std::string{"98=0\x01" "108=30\x01"}
                                  : (c.gap_fill ? std::string{"123=Y\x01"} : std::string{}) +
                                        "36=" + std::to_string(n + 5) + "\x01";
    auto const r = s->feed(vframe(v, *s, c.msg_type, n, extra, "TW", "YY"));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(
        reject9_then_logout(*s, mark, n, c.msg_type, 56, "Incorrect TargetCompID: received YY"));
    EXPECT_EQ(s->next_in(), n) << "NextNumIn";
    EXPECT_EQ(s->state(), fsm_state::Active) << "the wait was not armed";
}

INSTANTIATE_TEST_SUITE_P(Frames, Refusal108Tc2kNotConsumed, ::testing::ValuesIn(kNotConsumedCases),
                         not_consumed_name);

// [RED-first] tasks.md T081 (spec D-14; data-model E-6 step 0a; contract C-4.3): reset_on_logout
// on; 103's mark pending at S = N + 3 (the peer's too-high Logout), and a GapFill at N to S, so
// NextNumIn is S and the mark still pending. A Heartbeat at S whose SenderCompID(49) is XX: its
// advance passes S, and its persist is held. While held: nothing written, the mark claimed and its
// bound gone, Active (a claim taken only after the advance would let the woken bound acknowledge
// the mark meanwhile). After the release: Reject 9 (45=S), one Logout, the owed reset once.
TEST(Refusal108, Identity_AdvanceWakesBound_Reject9ThenOneLogout) {
    t104::Rol104 r{fixpp::session::session_role::initiator};
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    seqnum_t const n = s.next_in();
    ASSERT_TRUE(mark_pending(r, n, 3)) << "setup: no pending mark";
    (void)s.feed(s.gap_fill(n, n + 3, /*poss_dup=*/false));
    ASSERT_EQ(s.next_in(), n + 3) << "setup: NextNumIn is not the mark's number";
    ASSERT_EQ(r.phase(), t104::kPending) << "setup: the GapFill claimed the mark";
    ASSERT_EQ(r.bound_count(), 1) << "setup: no bound";
    auto const mark = s.sent.size();
    r.ctl.hold_next_persist = true;
    auto fut = s.feed_spawn(other_49_heartbeat(s, n + 3));
    bool const held = s.pump_until([&] { return !r.ctl.hold_next_persist; }, kIdentityHoldWindow);
    (void)s.pump_until([&] { return r.bound_count() == 0; }, kIdentityHoldWindow);
    std::size_t const written_while_held = s.sent.size() - mark;
    int const phase_while_held = r.phase();
    int const bound_while_held = r.bound_count();
    fsm_state const state_while_held = s.state();
    r.ctl.released = true;
    bool const done = s.pump_until([&] { return rg::Scene::ready(fut); });
    EXPECT_TRUE(held) << "the identity advance's persist was not held";
    EXPECT_EQ(written_while_held, 0U) << "written while the persist was held: " << s.written(mark);
    EXPECT_EQ(phase_while_held, t104::kNone) << "the mark was not claimed at the arm's entry";
    EXPECT_EQ(bound_while_held, 0) << "the bound still ran while the persist was held";
    EXPECT_EQ(state_while_held, fsm_state::Active) << "the session left Active while held";
    EXPECT_TRUE(done) << "the frame's delivery did not return";
    EXPECT_FALSE(r.log().hold_timed_out) << "the hold ended by its bound, not its release";
    EXPECT_TRUE(
        reject9_then_logout(s, mark, n + 3, "0", 49, "Incorrect SenderCompID: received XX"));
    EXPECT_EQ(r.reset_tos().size(), 1U) << "the claim's owed reset, once";
}

// [RED-first] tasks.md T081 (B-104-2; contract C-4.3; teeth M-52's second arm): reset_on_logout on,
// an unvetoed mark pending, a Heartbeat at N whose SenderCompID(49) is XX. The arm's second
// outbound store, its identity Logout's (numbered by then; Reject 9's is the first), is held, and
// close(terminal) is begun there. Then that store is released and the claim's reset_to held:
// close() may return only after the reset_to returns. The first hold alone does not show the
// receipt: close() also joins that Logout's bound.
TEST(Refusal108, Identity_ClaimHoldsReceipt_CloseWaitsForReset) {
    // Declared before the rig, so they outlive every store call its teardown resumes.
    bool count_stores = false;
    int stores = 0;
    bool held = false;
    bool logout_released = false;
    bool reset_held = false;
    t104::Rol104 r{fixpp::session::session_role::initiator};
    r.factory->hooks.on_outbound_store = [&] {
        if (!count_stores || ++stores != 2) return false;
        held = true;
        return true;
    };
    r.factory->hooks.on_reset = [&] { reset_held = true; };
    r.factory->hooks.release_when = [&, ctl = &r.ctl] {
        return ctl->released || (!reset_held && logout_released);
    };
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    seqnum_t const n = s.next_in();
    ASSERT_TRUE(mark_pending(r, n, 3)) << "setup: no pending mark";
    ASSERT_FALSE(reset_held) << "setup: a reset before the frame";
    auto const mark = s.sent.size();
    count_stores = true;
    auto fut = s.feed_spawn(other_49_heartbeat(s, n));
    (void)s.pump_until([&] { return held; }, kIdentityHoldWindow);
    r.spawn_close(fixpp::session::close_mode::terminal);
    bool const close_before_release =
        s.pump_until([&] { return r.close_run.done; }, kIdentityHoldWindow);
    logout_released = true;
    bool const reset_reached = s.pump_until([&] { return reset_held; }, kIdentityHoldWindow);
    bool const close_before_reset =
        s.pump_until([&] { return r.close_run.done; }, kIdentityHoldWindow);
    r.ctl.released = true;
    bool const close_returned = r.close_returned_within(t104::kReleaseBudget);
    auto const at_return = r.store_numbers(t104::store_kind::hooked);
    (void)s.pump_until([&] { return rg::Scene::ready(fut); }, t104::kReleaseBudget);
    EXPECT_TRUE(held) << "the identity Logout's store call was not held";
    EXPECT_FALSE(close_before_release) << "close() returned while the identity Logout was held";
    EXPECT_TRUE(reset_reached) << "the claim's reset_to was not issued after the release";
    EXPECT_FALSE(close_before_reset) << "close() returned while the claim's reset_to was held";
    EXPECT_TRUE(close_returned) << "close() did not return after the release";
    EXPECT_FALSE(r.log().hold_timed_out) << "a hold ended by its bound, not its release";
    EXPECT_FALSE(r.close_reset_wait_expired()) << "close()'s wait ended by its bound";
    EXPECT_EQ(types_since(s, mark), "3;5;") << "the frame drew " << s.written(mark);
    EXPECT_EQ(r.reset_tos().size(), 1U) << "the claim's reset, once";
    EXPECT_EQ(at_return, (t104::Rol104::Numbers{.in = 1, .out = 1}))
        << "the store when close() returned";
}

// tasks.md T096a (contract C-4.3): reset_on_logout on, an unvetoed mark pending, a Heartbeat at N
// whose SenderCompID(49) is XX; the identity arm's advance persist is held. TerminalClose
// [RED-first]: close(terminal) is begun during the hold, so the session is Disconnected when the
// arm resumes: nothing is written after the release, no outbound number is assigned, no reset is
// owed, and close() returns. NoClose [control]: the same window with no close, Reject 9 then the
// Logout, and the claim's reset, so "nothing written" cannot pass by the arm not running.
namespace {
enum class PersistWindowClose : std::uint8_t { terminal, none };
std::string persist_window_name(::testing::TestParamInfo<PersistWindowClose> const& i) {
    return i.param == PersistWindowClose::terminal ? "TerminalClose" : "NoClose";
}
class Refusal108TerminalCloseInPersist : public ::testing::TestWithParam<PersistWindowClose> {};
}  // namespace

TEST_P(Refusal108TerminalCloseInPersist, Identity_TerminalCloseDuringAdvancePersist_WritesNothing) {
    PersistWindowClose const mode = GetParam();
    t104::Rol104 r{fixpp::session::session_role::initiator};
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    seqnum_t const n = s.next_in();
    ASSERT_TRUE(mark_pending(r, n, 3)) << "setup: no pending mark";
    auto const before = r.store_numbers(t104::store_kind::hooked);
    ASSERT_TRUE(before.has_value()) << "setup: the store's numbers";
    auto const mark = s.sent.size();
    r.ctl.hold_next_persist = true;
    auto fut = s.feed_spawn(other_49_heartbeat(s, n));
    bool const held = s.pump_until([&] { return !r.ctl.hold_next_persist; }, kIdentityHoldWindow);
    bool close_before_release = false;
    if (mode == PersistWindowClose::terminal) {
        r.spawn_close(fixpp::session::close_mode::terminal);
        close_before_release = s.pump_until([&] { return r.close_run.done; }, kIdentityHoldWindow);
    }
    std::size_t const written_while_held = s.sent.size() - mark;
    fsm_state const state_while_held = s.state();
    r.ctl.released = true;
    bool const close_returned =
        mode == PersistWindowClose::none || r.close_returned_within(t104::kReleaseBudget);
    bool const done = s.pump_until([&] { return rg::Scene::ready(fut); }, t104::kReleaseBudget);
    auto const after = r.store_numbers(t104::store_kind::hooked);
    EXPECT_TRUE(held) << "the identity advance's persist was not held";
    EXPECT_EQ(written_while_held, 0U) << "written while the persist was held: " << s.written(mark);
    EXPECT_FALSE(r.log().hold_timed_out) << "the hold ended by its bound, not its release";
    EXPECT_TRUE(done) << "the frame's delivery did not return";
    if (mode == PersistWindowClose::terminal) {
        EXPECT_EQ(state_while_held, fsm_state::Disconnected)
            << "setup: the terminal close had not recorded Disconnected during the hold";
        EXPECT_FALSE(close_before_release) << "close() returned while the arm held its receipt";
        EXPECT_TRUE(close_returned) << "close() did not return after the release";
        EXPECT_EQ(s.sent.size(), mark) << "written after the terminal close: " << s.written(mark);
        ASSERT_TRUE(after.has_value()) << "the store's numbers after the release";
        EXPECT_EQ(after->out, before->out)
            << "an outbound number assigned after the terminal close";
        EXPECT_EQ(after->in, n + 1) << "the store's NextNumIn: the arm's advance stands";
        EXPECT_TRUE(r.reset_tos().empty()) << "a reset after the terminal close";
    } else {
        EXPECT_EQ(state_while_held, fsm_state::Active) << "the session left Active while held";
        EXPECT_TRUE(
            reject9_then_logout(s, mark, n, "0", 49, "Incorrect SenderCompID: received XX"));
        EXPECT_EQ(r.reset_tos().size(), 1U) << "the claim's owed reset, once";
    }
}

INSTANTIATE_TEST_SUITE_P(Closes, Refusal108TerminalCloseInPersist,
                         ::testing::Values(PersistWindowClose::terminal, PersistWindowClose::none),
                         persist_window_name);

// tasks.md T082 (contract C-4.3's last sentence; research.md's risk on a Text that may not fit).
// ConfiguredCompIds [RED-first]: CompIDs of 80 bytes each, so the session's Logon still fits its
// builder's buffer and the BeginString identity Logout does not; a Heartbeat with 8=FIXT.1.1:
// nothing written, NextNumIn N + 1 persisted (the arm ran), Disconnected. ReceivedCompId
// [RED-first]: a SenderCompID(49) of 240 bytes, so the CompID identity Logout's Text does not fit:
// Reject 9 written, NextNumIn N + 1, then Disconnected; the frame is not counted as garbled.
TEST_P(Refusal108DoesNotFit, IdentityLogout_DoesNotFit_StillDisconnected) {
    bool const configured = GetParam() == FitCase::configured_comp_ids;
    Version const& v = version_named("FIX44");
    std::string const ours = configured ? std::string(80, 'S') : std::string{"ISLD"};
    std::string const theirs = configured ? std::string(80, 'T') : std::string{"TW"};
    auto s = version_scene(
        v,
        [&](fixpp::session::SessionConfig& c) {
            c.sender_comp_id = ours;
            c.target_comp_id = theirs;
        },
        rg::Options{.validate = true, .recording_store = true, .recording_store_persistent = true});
    {
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s->session, s->ioc),
                                  s->session->open(), asio::use_future);
        ASSERT_TRUE(s->pump_until([&] { return rg::Scene::ready(fut); }));
        ASSERT_TRUE(fut.get().has_value()) << "setup: open()";
        (void)s->feed(vframe(v, *s, "A", 1,
                             "98=0\x01"
                             "108=30\x01",
                             theirs, ours));
        ASSERT_EQ(s->state(), fsm_state::Active) << "setup: " << s->written();
    }
    seqnum_t const n = s->next_in();
    auto const garbled = s->session->garbled_frame_count();
    s->log->arm();
    auto const at = s->log->mark();
    auto const mark = s->sent.size();
    auto const r = s->feed(configured ? vframe(wrong_begin_string(v), *s, "0", n, {}, theirs, ours)
                                      : vframe(v, *s, "0", n, {}, std::string(240, 'X'), ours));
    EXPECT_EQ(s->session->garbled_frame_count(), garbled) << "the frame was counted as garbled";
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    if (configured) {
        EXPECT_EQ(s->sent.size(), mark) << "the frame drew " << s->written(mark);
    } else {
        auto const rejects = s->of_type("3", mark);
        EXPECT_EQ(s->sent.size() - mark, 1U) << "the frame drew " << s->written(mark);
        ASSERT_EQ(rejects.size(), 1U) << "the frame drew " << s->written(mark);
        EXPECT_EQ(rg::field(rejects.front(), 373), "9") << rejects.front();
        EXPECT_EQ(rg::field(rejects.front(), 371), "49") << rejects.front();
    }
    EXPECT_EQ(s->next_in(), n + 1) << "NextNumIn: the identity arm's advance";
    EXPECT_TRUE(advance_persisted(*s, at));
    EXPECT_EQ(s->state(), fsm_state::Disconnected);
}

INSTANTIATE_TEST_SUITE_P(Instances, Refusal108DoesNotFit,
                         ::testing::Values(FitCase::configured_comp_ids, FitCase::received_comp_id),
                         fit_case_name);

// ── Phase 9 (tasks.md T088 to T092): the identity Logout's wait, and absorption while fixpp's own
// Logout is on the wire ─────────────────────────────────────────────────────────────────────────

namespace {

namespace t105 = fixpp::test_support::t105;
using t105::store_call;

// A GateStore's next number in direction d, read from its inner MemoryStore on an io_context of
// its own.
[[nodiscard]] seqnum_t gate_next(t105::gate_store_state const& st, fixpp::session::direction_t d) {
    asio::io_context tmp;
    auto in = asio::co_spawn(tmp, st.inner->next_seqnum(d, false), asio::use_future);
    tmp.run();
    auto const r = in.get();
    return r ? *r : 0U;
}
// The calls of this kind made at or after index from of a GateStore's call list.
[[nodiscard]] std::size_t gate_calls(t105::gate_store_state const& st, store_call k,
                                     std::size_t from) {
    std::size_t n = 0;
    for (std::size_t i = from; i < st.calls.size(); ++i) n += st.calls[i] == k ? 1U : 0U;
    return n;
}

// An rg::Scene (FIX.4.2, the peer TW, the session ISLD) whose store is a GateStore, so a cell can
// hold a store call and read the store's numbers. The holds are released before the Scene's own
// teardown.
struct GateScene {
    std::shared_ptr<t105::gate_store_state> st = std::make_shared<t105::gate_store_state>();
    std::unique_ptr<rg::Scene> s;

    explicit GateScene(rg::Options const& o,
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
        return gate_next(*st, fixpp::session::direction_t::inbound);
    }
    [[nodiscard]] std::size_t calls_of(store_call k, std::size_t from = 0) const {
        return gate_calls(*st, k, from);
    }
};

// A Logout from the peer without TargetCompID(56).
std::vector<std::byte> logout_without_56(rg::Scene const& s, std::uint32_t seq) {
    std::string body =
        "35=5\x01"
        "34=" +
        std::to_string(seq) +
        "\x01"
        "49=TW\x01"
        "52=" +
        s.sending_time() + "\x01";
    return bytes_of(seal("FIX.4.2", body));
}

// The identity Logout's wait armed on s: a Heartbeat at NextNumIn with 8=FIXT.1.1, or with 49=XX
// (Reject 9 first); true when one Logout was written and the session waits (Active).
[[nodiscard]] bool arm_identity_wait(rg::Scene& s, bool comp_id) {
    auto const mark = s.sent.size();
    (void)s.feed(comp_id ? other_49_heartbeat(s, s.next_in()) : fixt_heartbeat(s, s.next_in()));
    return s.count("5", mark) == 1U && s.state() == fsm_state::Active;
}

// 107's wait after Guard (3)'s Logout armed on s: a NewOrderSingle at NextNumIn whose SendingTime
// is outside the threshold; true when Reject 10 and one Logout were written and the session waits.
[[nodiscard]] bool arm_sending_time_wait(rg::Scene& s) {
    auto const mark = s.sent.size();
    (void)s.feed(s.order_with_stale_sending_time(s.next_in()));
    return s.count("3", mark) == 1U && s.count("5", mark) == 1U && s.state() == fsm_state::Active;
}

// ── T088 ──
enum class WrongIdentity : std::uint8_t { begin_string, comp_id, no_56 };
enum class LogoutSeq : std::uint8_t { at_next_in, above, zero };
struct WrongWaitCase {
    const char* name;
    bool armed_by_comp_id;
    WrongIdentity wrong;
    LogoutSeq seq;
};
const WrongWaitCase kWrongWaitCases[] = {
    {"BsArmed_WrongBs_AtN", false, WrongIdentity::begin_string, LogoutSeq::at_next_in},
    {"BsArmed_WrongBs_Above", false, WrongIdentity::begin_string, LogoutSeq::above},
    {"BsArmed_WrongBs_Seq0", false, WrongIdentity::begin_string, LogoutSeq::zero},
    {"BsArmed_WrongCompId_AtN", false, WrongIdentity::comp_id, LogoutSeq::at_next_in},
    {"BsArmed_WrongCompId_Above", false, WrongIdentity::comp_id, LogoutSeq::above},
    {"BsArmed_WrongCompId_Seq0", false, WrongIdentity::comp_id, LogoutSeq::zero},
    {"BsArmed_No56_AtN", false, WrongIdentity::no_56, LogoutSeq::at_next_in},
    {"BsArmed_No56_Above", false, WrongIdentity::no_56, LogoutSeq::above},
    {"BsArmed_No56_Seq0", false, WrongIdentity::no_56, LogoutSeq::zero},
    {"CompIdArmed_WrongBs_AtN", true, WrongIdentity::begin_string, LogoutSeq::at_next_in},
    {"CompIdArmed_WrongBs_Above", true, WrongIdentity::begin_string, LogoutSeq::above},
    {"CompIdArmed_WrongBs_Seq0", true, WrongIdentity::begin_string, LogoutSeq::zero},
    {"CompIdArmed_WrongCompId_AtN", true, WrongIdentity::comp_id, LogoutSeq::at_next_in},
    {"CompIdArmed_WrongCompId_Above", true, WrongIdentity::comp_id, LogoutSeq::above},
    {"CompIdArmed_WrongCompId_Seq0", true, WrongIdentity::comp_id, LogoutSeq::zero},
    {"CompIdArmed_No56_AtN", true, WrongIdentity::no_56, LogoutSeq::at_next_in},
    {"CompIdArmed_No56_Above", true, WrongIdentity::no_56, LogoutSeq::above},
    {"CompIdArmed_No56_Seq0", true, WrongIdentity::no_56, LogoutSeq::zero}};
std::string wrong_wait_name(::testing::TestParamInfo<WrongWaitCase> const& i) {
    return i.param.name;
}
void PrintTo(WrongWaitCase const& c, std::ostream* os) { *os << c.name; }
class Refusal108IdentityWaitWrong : public ::testing::TestWithParam<WrongWaitCase> {};

// ── T089 ──
enum class LogoutClass : std::uint8_t { at_next_in, seq0, poss_dup_below, vetoed };
struct CorrectWaitCase {
    const char* name;
    bool armed_by_comp_id;
    bool reset_on_logout;
    LogoutClass cls;
    bool check_comp_id = true;
    bool without_56 = false;
};
const CorrectWaitCase kCorrectWaitCases[] = {
    {"BsArmed_AtN_KnobOn", false, true, LogoutClass::at_next_in},
    {"BsArmed_AtN_KnobOff", false, false, LogoutClass::at_next_in},
    {"BsArmed_Seq0_KnobOn", false, true, LogoutClass::seq0},
    {"BsArmed_PossDupBelow_KnobOn", false, true, LogoutClass::poss_dup_below},
    {"BsArmed_Vetoed_KnobOn", false, true, LogoutClass::vetoed},
    {"CompIdArmed_AtN_KnobOn", true, true, LogoutClass::at_next_in},
    {"CompIdArmed_AtN_KnobOff", true, false, LogoutClass::at_next_in},
    {"CompIdArmed_Seq0_KnobOn", true, true, LogoutClass::seq0},
    {"CompIdArmed_PossDupBelow_KnobOn", true, true, LogoutClass::poss_dup_below},
    {"CompIdArmed_Vetoed_KnobOn", true, true, LogoutClass::vetoed},
    {"BsArmed_CheckCompIdOff_No56_AtN_KnobOff", false, false, LogoutClass::at_next_in, false,
     true}};
std::string correct_wait_name(::testing::TestParamInfo<CorrectWaitCase> const& i) {
    return i.param.name;
}
void PrintTo(CorrectWaitCase const& c, std::ostream* os) { *os << c.name; }
class Refusal108IdentityWaitCorrect : public ::testing::TestWithParam<CorrectWaitCase> {};

// ── T092 ──
enum class CloseWindowCase : std::uint8_t {
    bs_heartbeat,
    bs_logout,
    comp_id_heartbeat,
    comp_id_logout,
    post_persist_comp_id,
    post_persist_bs
};
std::string close_window_name(::testing::TestParamInfo<CloseWindowCase> const& i) {
    switch (i.param) {
        case CloseWindowCase::bs_heartbeat:
            return "BeginStringHeartbeat";
        case CloseWindowCase::bs_logout:
            return "BeginStringLogout";
        case CloseWindowCase::comp_id_heartbeat:
            return "CompIdHeartbeat";
        case CloseWindowCase::comp_id_logout:
            return "CompIdLogout";
        case CloseWindowCase::post_persist_comp_id:
            return "PostPersistCompId";
        case CloseWindowCase::post_persist_bs:
            return "PostPersistBeginString";
    }
    return "?";
}
class Refusal108CloseLogoutInFlight : public ::testing::TestWithParam<CloseWindowCase> {};

}  // namespace

// [RED-first on its precondition] tasks.md T088 (data-model E-1 step 3a, E-6 "The identity wait's
// end"; contract C-4.3; teeth M-33, M-37): reset_on_logout on. After the identity Logout (armed by
// a wrong BeginString or a wrong SenderCompID), a peer Logout whose identity is wrong (its
// BeginString, its SenderCompID, or, with check_comp_id on, no TargetCompID(56)), at NextNumIn,
// above it, or with MsgSeqNum 0, ends the wait at once: Disconnected with the mock clock not moved
// since the wait was armed (only the frame can end it there), no fromAdmin, no reset, nothing
// written, NextNumIn and its persisted value kept.
TEST_P(Refusal108IdentityWaitWrong, IdentityWait_WrongIdentityLogout_EndsUnprocessed) {
    WrongWaitCase const& c = GetParam();
    auto app = std::make_shared<FromAdminCounter>();
    GateScene g{rg::Options{.app = app},
                [](fixpp::session::SessionConfig& cfg) { cfg.reset_on_logout = true; }};
    auto& s = *g.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    ASSERT_TRUE(arm_identity_wait(s, c.armed_by_comp_id))
        << "setup: no identity Logout and wait: " << s.written();
    seqnum_t const n = s.next_in();
    seqnum_t const stored = g.store_in();
    auto const mark = s.sent.size();
    auto const calls = g.st->calls.size();
    std::uint32_t const seq =
        c.seq == LogoutSeq::at_next_in ? n : (c.seq == LogoutSeq::above ? n + 5 : 0U);
    std::vector<std::byte> const f =
        c.wrong == WrongIdentity::begin_string
            ? vframe(wrong_begin_string(version_named("FIX42")), s, "5", seq)
            : (c.wrong == WrongIdentity::comp_id ? rg::Scene::raw("5", seq, "XX", s.sending_time())
                                                 : logout_without_56(s, seq));
    auto const r = s.feed(f);
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(s.state(), fsm_state::Disconnected) << "the wait did not end at the peer's Logout";
    EXPECT_EQ(app->from_admin_count("5"), 0) << "the wrong-identity Logout reached fromAdmin";
    EXPECT_EQ(g.calls_of(store_call::reset_to, calls) + g.calls_of(store_call::reset, calls), 0U)
        << "a reset";
    EXPECT_EQ(s.sent.size(), mark) << "the frame drew " << s.written(mark);
    EXPECT_EQ(s.next_in(), n) << "NextNumIn";
    EXPECT_EQ(g.store_in(), stored) << "the store's NextNumIn";
}

INSTANTIATE_TEST_SUITE_P(Cases, Refusal108IdentityWaitWrong, ::testing::ValuesIn(kWrongWaitCases),
                         wrong_wait_name);

// [RED-first on its precondition] tasks.md T089 (data-model E-6 "The identity wait's end"; contract
// C-4.3; teeth M-33, M-36): after the identity Logout, a correctly identified peer Logout ends the
// wait at once, processed as LogoutSent's confirming Logout: at NextNumIn, fromAdmin once and the
// reset only with reset_on_logout on, NextNumIn not advanced (step 8's in-sequence route would);
// MsgSeqNum 0, neither; PossDupFlag(43)=Y below NextNumIn, the reset and no fromAdmin; a fromAdmin
// veto, no reset and no Reject. Plus a BeginString-armed wait with check_comp_id off and a peer
// Logout without TargetCompID(56): correctly identified, since CompIDs are not judged there.
TEST_P(Refusal108IdentityWaitCorrect, IdentityWait_CorrectIdentityLogout_ProcessedAsLogoutSent) {
    CorrectWaitCase const& c = GetParam();
    bool const vetoed = c.cls == LogoutClass::vetoed;
    auto counter_app = std::make_shared<FromAdminCounter>();
    auto veto_app = std::make_shared<VetoApp>("5", fixpp::core::error::app_do_not_send);
    std::shared_ptr<rg::GapApp> app =
        vetoed ? std::shared_ptr<rg::GapApp>{veto_app} : std::shared_ptr<rg::GapApp>{counter_app};
    GateScene g{rg::Options{.app = app}, [&c](fixpp::session::SessionConfig& cfg) {
                    cfg.reset_on_logout = c.reset_on_logout;
                    cfg.check_comp_id = c.check_comp_id;
                }};
    auto& s = *g.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    ASSERT_TRUE(arm_identity_wait(s, c.armed_by_comp_id))
        << "setup: no identity Logout and wait: " << s.written();
    seqnum_t const n = s.next_in();
    auto const mark = s.sent.size();
    auto const calls = g.st->calls.size();
    std::vector<std::byte> f;
    switch (c.cls) {
        case LogoutClass::at_next_in:
        case LogoutClass::vetoed:
            f = c.without_56 ? logout_without_56(s, n) : s.logout(n);
            break;
        case LogoutClass::seq0:
            f = s.logout(0);
            break;
        case LogoutClass::poss_dup_below:
            f = s.frame("5", n - 1,
                        "43=Y\x01"
                        "122=" +
                            s.sending_time() + "\x01");
            break;
    }
    auto const r = s.feed(f);
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(s.state(), fsm_state::Disconnected) << "the wait did not end at the peer's Logout";
    EXPECT_EQ(s.sent.size(), mark) << "the frame drew " << s.written(mark);
    int const from_admin = vetoed ? veto_app->vetoes : counter_app->from_admin_count("5");
    bool const want_from_admin = c.cls == LogoutClass::at_next_in || vetoed;
    EXPECT_EQ(from_admin, want_from_admin ? 1 : 0) << "fromAdmin for the peer's Logout";
    bool const want_reset = c.reset_on_logout && (c.cls == LogoutClass::at_next_in ||
                                                  c.cls == LogoutClass::poss_dup_below);
    EXPECT_EQ(g.calls_of(store_call::reset_to, calls), want_reset ? 1U : 0U) << "the reset";
    EXPECT_EQ(g.calls_of(store_call::increment_inbound, calls), 0U)
        << "NextNumIn was advanced (an inbound persist)";
    if (!want_reset) {
        EXPECT_EQ(s.next_in(), n) << "NextNumIn was advanced";
    }
}

INSTANTIATE_TEST_SUITE_P(Cases, Refusal108IdentityWaitCorrect,
                         ::testing::ValuesIn(kCorrectWaitCases), correct_wait_name);

// [pin] tasks.md T090 (104 DQ-14; contract C-4.3): 107's wait after Guard (3)'s Logout absorbs a
// peer Logout whose SenderCompID(49) is wrong: nothing written, no fromAdmin, NextNumIn kept, and
// the wait runs to its bound.
TEST(Refusal108, SendingTimeWait_WrongCompIdLogout_Absorbed) {
    auto app = std::make_shared<FromAdminCounter>();
    GateScene g{rg::Options{.app = app},
                [](fixpp::session::SessionConfig& cfg) { cfg.reset_on_logout = true; }};
    auto& s = *g.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    ASSERT_TRUE(arm_sending_time_wait(s))
        << "setup: no SendingTime Logout and wait: " << s.written();
    seqnum_t const n = s.next_in();
    auto const mark = s.sent.size();
    auto const calls = g.st->calls.size();
    auto const r = s.feed(rg::Scene::raw("5", n, "XX", s.sending_time()));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(s.sent.size(), mark) << "the frame drew " << s.written(mark);
    EXPECT_EQ(app->from_admin_count("5"), 0) << "the wrong-CompID Logout reached fromAdmin";
    EXPECT_EQ(g.calls_of(store_call::reset_to, calls), 0U) << "a reset";
    EXPECT_EQ(s.next_in(), n) << "NextNumIn";
    fixpp::test_support::expect_r2_wait(s.read_r2_wait(), "107's wait after the absorbed Logout");
}

// [pin] tasks.md T090 (104 DQ-14; contract C-4.3): in LogoutSent a peer Logout whose
// SenderCompID(49) is wrong confirms close()'s Logout: fromAdmin once, the reset under
// reset_on_logout, close() returns.
TEST(Refusal108, LogoutSent_WrongCompIdConfirmingLogout_Processed) {
    auto app = std::make_shared<FromAdminCounter>();
    GateScene g{rg::Options{.app = app},
                [](fixpp::session::SessionConfig& cfg) { cfg.reset_on_logout = true; }};
    auto& s = *g.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    auto close_fut =
        asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                       s.session->close(fixpp::session::close_mode::graceful), asio::use_future);
    ASSERT_TRUE(s.pump_until([&] { return s.state() == fsm_state::LogoutSent; }))
        << "setup: close()'s Logout did not reach LogoutSent";
    auto const calls = g.st->calls.size();
    (void)s.feed(rg::Scene::raw("5", s.next_in(), "XX", s.sending_time()));
    EXPECT_EQ(app->from_admin_count("5"), 1) << "fromAdmin for the confirming Logout";
    EXPECT_EQ(g.calls_of(store_call::reset_to, calls), 1U) << "the reset";
    EXPECT_EQ(s.state(), fsm_state::Disconnected);
    EXPECT_TRUE(s.pump_until([&] { return rg::Scene::ready(close_fut); }))
        << "close() did not return";
}

// [control] tasks.md T091 (contract C-4.3; C-9a recipe step 5(b); teeth M-11): during 107's wait
// after Guard (3)'s Logout, a Heartbeat at NextNumIn with 8=FIXT.1.1, then one with 49=XX: each is
// absorbed: nothing written, NextNumIn and its persisted value unchanged, no persist made.
TEST(Refusal108, IdentityFailureDuringWait_Absorbed) {
    GateScene g{rg::Options{}};
    auto& s = *g.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    ASSERT_TRUE(arm_sending_time_wait(s))
        << "setup: no SendingTime Logout and wait: " << s.written();
    seqnum_t const n = s.next_in();
    seqnum_t const stored = g.store_in();
    auto const mark = s.sent.size();
    auto const calls = g.st->calls.size();
    (void)s.feed(fixt_heartbeat(s, n));
    (void)s.feed(other_49_heartbeat(s, n));
    EXPECT_EQ(s.sent.size(), mark) << "the frames drew " << s.written(mark);
    EXPECT_EQ(s.next_in(), n) << "NextNumIn";
    EXPECT_EQ(g.store_in(), stored) << "the store's NextNumIn";
    EXPECT_EQ(g.calls_of(store_call::increment_inbound, calls), 0U) << "an inbound persist";
    EXPECT_EQ(s.state(), fsm_state::Active) << "the wait did not go on";
}

// [control] tasks.md T091 (contract C-4.3; C-9a recipe step 5(b); teeth M-11): the liveness
// give-up's Logout held in its store call; a Heartbeat at NextNumIn with 8=FIXT.1.1, then one with
// 49=XX: each is absorbed: nothing written, NextNumIn and its persisted value unchanged, no persist
// made.
TEST(Refusal108, Identity_GiveUpLogoutInFlight_Absorbed) {
    auto app = std::make_shared<FromAdminCounter>();
    GateScene g{rg::Options{.app = app}};
    auto& s = *g.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    auto const m0 = s.sent.size();
    // Staging (ci/mock-clock-staging-sweep.sh): KIND D, the TestRequest and give-up instants are
    // computed from stored anchors (the last inbound frame, the TestRequest's write); each loop
    // steps until its event is read, and its cap leaves the setup assertion below to fail.
    for (int i = 0; i < 120 && s.count("1", m0) == 0U; ++i) s.pass(std::chrono::seconds{1});
    ASSERT_EQ(s.count("1", m0), 1U) << "setup: no TestRequest";
    g.st->hold_when = [&app](store_call k, seqnum_t) {
        return k == store_call::store_outbound && app->to_admin_count("5") >= 1;
    };
    for (int i = 0; i < 120 && g.st->parked == 0U; ++i) s.pass(std::chrono::seconds{1});
    ASSERT_EQ(g.st->parked, 1U) << "setup: the give-up's Logout was not held in its store call";
    g.st->hold_when = nullptr;
    seqnum_t const n = s.next_in();
    seqnum_t const stored = g.store_in();
    auto const mark = s.sent.size();
    auto const calls = g.st->calls.size();
    (void)s.feed(fixt_heartbeat(s, n));
    (void)s.feed(other_49_heartbeat(s, n));
    EXPECT_EQ(s.sent.size(), mark) << "the frames drew " << s.written(mark);
    EXPECT_EQ(s.next_in(), n) << "NextNumIn";
    EXPECT_EQ(g.store_in(), stored) << "the store's NextNumIn";
    EXPECT_EQ(g.calls_of(store_call::increment_inbound, calls), 0U) << "an inbound persist";
    g.st->release_all();
    s.drain();
}

// tasks.md T092 (contract C-4.3; C-9a's window (b3); teeth M-23, M-44). reset_on_logout on.
// Window (b3) [RED-first]: close(graceful)'s phase-1 Logout held in its store call; a Heartbeat or
// a Logout at NextNumIn with 8=FIXT.1.1 or 56=YY. Read before the release: nothing written,
// NextNumIn and its persisted value kept, no Disconnected at the frame, and for the Logout no
// fromAdmin and no reset. The wrong-BeginString Heartbeat is the frame that reaches Phase 8a's
// interim advance (NextNumIn + 1 before a Logout leaf that writes nothing). PostPersistCompId and
// PostPersistBeginString [RED-first]: the frame first, its advance's persist held, close(graceful)
// begun and its Logout written there, then the release: no Reject 9, no identity Logout, no
// Disconnected at the frame. Each then ends with the close's own ending: the peer's confirming
// Logout, close() returns.
TEST_P(Refusal108CloseLogoutInFlight, Identity_CloseLogoutInFlight_Absorbed) {
    CloseWindowCase const c = GetParam();
    bool const post =
        c == CloseWindowCase::post_persist_comp_id || c == CloseWindowCase::post_persist_bs;
    bool const bs = c == CloseWindowCase::bs_heartbeat || c == CloseWindowCase::bs_logout ||
                    c == CloseWindowCase::post_persist_bs;
    bool const logout = c == CloseWindowCase::bs_logout || c == CloseWindowCase::comp_id_logout;
    auto app = std::make_shared<FromAdminCounter>();
    GateScene g{rg::Options{.app = app},
                [](fixpp::session::SessionConfig& cfg) { cfg.reset_on_logout = true; }};
    auto& s = *g.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    seqnum_t const n = s.next_in();
    seqnum_t const stored = g.store_in();
    auto const mark = s.sent.size();
    auto const calls = g.st->calls.size();
    auto const frame_of = [&](bool as_logout) {
        std::string_view const t = as_logout ? "5" : "0";
        return bs ? vframe(wrong_begin_string(version_named("FIX42")), s, t, n)
                  : vframe(version_named("FIX42"), s, t, n, {}, "TW", "YY");
    };
    std::optional<std::future<fixpp::core::expected_t<void>>> close_fut;
    auto const spawn_close = [&] {
        close_fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                                   s.session->close(fixpp::session::close_mode::graceful),
                                   asio::use_future);
    };
    std::size_t written_at_frame = 0;
    std::size_t rejects_at_frame = 0;
    std::size_t logouts_at_frame = 0;
    bool disconnected_at_frame = false;
    seqnum_t in_at_frame = 0;
    seqnum_t stored_at_frame = 0;
    int from_admin_at_frame = 0;
    std::size_t resets_at_frame = 0;
    if (!post) {
        g.st->hold_when = [&app](store_call k, seqnum_t) {
            return k == store_call::store_outbound && app->to_admin_count("5") >= 1;
        };
        spawn_close();
        ASSERT_TRUE(s.pump_until([&] { return g.st->parked == 1U; }, kIdentityHoldWindow))
            << "setup: close()'s Logout was not held in its store call";
        g.st->hold_when = nullptr;
        (void)s.feed(frame_of(logout));
        written_at_frame = s.sent.size() - mark;
        disconnected_at_frame = s.state() == fsm_state::Disconnected;
        in_at_frame = s.next_in();
        stored_at_frame = g.store_in();
        from_admin_at_frame = app->from_admin_count("5");
        resets_at_frame = g.calls_of(store_call::reset_to, calls);
        g.st->release_all();
    } else {
        g.st->hold_when = [](store_call k, seqnum_t) { return k == store_call::increment_inbound; };
        auto fut = s.feed_spawn(frame_of(false));
        ASSERT_TRUE(s.pump_until([&] { return g.st->parked == 1U; }, kIdentityHoldWindow))
            << "setup: the frame's persist was not held";
        g.st->hold_when = nullptr;
        spawn_close();
        ASSERT_TRUE(
            s.pump_until([&] { return s.state() == fsm_state::LogoutSent; }, kIdentityHoldWindow))
            << "setup: close()'s Logout was not written";
        g.st->release_all();
        ASSERT_TRUE(s.pump_until([&] { return rg::Scene::ready(fut); }))
            << "setup: the frame's delivery did not return";
        rejects_at_frame = s.count("3", mark);
        logouts_at_frame = s.count("5", mark);
        disconnected_at_frame = s.state() == fsm_state::Disconnected;
    }
    (void)s.pump_until(
        [&] { return s.state() == fsm_state::LogoutSent || s.state() == fsm_state::Disconnected; });
    if (s.state() == fsm_state::LogoutSent) (void)s.feed(s.logout(s.next_in()));
    bool const closed = close_fut && s.pump_until([&] { return rg::Scene::ready(*close_fut); });
    if (!post) {
        EXPECT_EQ(written_at_frame, 0U) << "written at the frame: " << s.written(mark);
        EXPECT_FALSE(disconnected_at_frame) << "Disconnected at the frame";
        EXPECT_EQ(in_at_frame, n) << "NextNumIn at the frame";
        EXPECT_EQ(stored_at_frame, stored) << "the store's NextNumIn at the frame";
        if (logout) {
            EXPECT_EQ(from_admin_at_frame, 0) << "the Logout reached fromAdmin";
            EXPECT_EQ(resets_at_frame, 0U) << "a reset at the frame";
        }
    } else {
        EXPECT_EQ(rejects_at_frame, 0U) << "Reject 9 after close()'s Logout: " << s.written(mark);
        EXPECT_EQ(logouts_at_frame, 1U) << "a Logout besides close()'s: " << s.written(mark);
        EXPECT_FALSE(disconnected_at_frame) << "Disconnected at the frame";
    }
    EXPECT_TRUE(closed) << "close() did not return";
    EXPECT_EQ(s.state(), fsm_state::Disconnected);
}

INSTANTIATE_TEST_SUITE_P(
    Cases, Refusal108CloseLogoutInFlight,
    ::testing::Values(CloseWindowCase::bs_heartbeat, CloseWindowCase::bs_logout,
                      CloseWindowCase::comp_id_heartbeat, CloseWindowCase::comp_id_logout,
                      CloseWindowCase::post_persist_comp_id, CloseWindowCase::post_persist_bs),
    close_window_name);

// ── Phase 10 (tasks.md T097 to T099): an absent CompID draws Reject 1 and the session stays up
// (contract C-4.5; data-model E-1 step 5c, E-16) ──────────────────────────────────────────────

namespace {

constexpr std::string_view kText1 = "Required tag missing";

enum class AbsentTag : std::uint8_t { sender, target, both };

// The tag C-4.5 names: 49 when 49 is absent (alone or with 56), else 56.
std::uint16_t absent_tag_named(AbsentTag a) { return a == AbsentTag::target ? 56 : 49; }

// A frame on prec_version(): 35, 34, 49 unless absent, 52, 56 unless absent, then extra.
std::vector<std::byte> absent_frame(std::string_view msg_type, std::string_view seq,
                                    std::string_view extra, std::string const& sending_time,
                                    AbsentTag a) {
    std::string body = "35=" + std::string{msg_type} + "\x01";
    body += "34=" + std::string{seq} + "\x01";
    if (a == AbsentTag::target) body += "49=TW\x01";
    body += "52=" + sending_time + "\x01";
    if (a == AbsentTag::sender) body += "56=ISLD\x01";
    body += std::string{extra};
    return bytes_of(seal(prec_version().begin_string, body));
}

// A Scene on prec_version() for this phase's cells: validating or not, check_comp_id as given,
// the Application o.app (none when null), and the too-high Logout's bound T when given.
struct AbsentOpts {
    bool validating = false;
    bool check_comp_id = true;
    std::shared_ptr<rg::GapApp> app = std::make_shared<FromAdminCounter>();
    bool seq_validation = true;
    bool redeliver_poss_dup = false;
    std::optional<std::uint32_t> logout_timeout_ms = std::nullopt;
    fixpp::session::session_role role = fixpp::session::session_role::initiator;
    bool reset_on_logout = false;
    std::shared_ptr<fixpp::session::MessageStoreFactory> store = nullptr;  // none when null
    std::chrono::milliseconds test_request_threshold{rg::kHeartBtInt};
};
std::unique_ptr<rg::Scene> absent_scene(AbsentOpts const& o) {
    rg::Options opt{.role = o.role,
                    .validate = true,
                    .redeliver_poss_dup = o.redeliver_poss_dup,
                    .validate_sequence_numbers = o.seq_validation,
                    .app = o.app,
                    .logout_timeout_ms = o.logout_timeout_ms,
                    .test_request_threshold = o.test_request_threshold};
    bool const validating = o.validating;
    bool const check = o.check_comp_id;
    bool const reset = o.reset_on_logout;
    return version_scene(
        prec_version(),
        [validating, check, reset, &o](fixpp::session::SessionConfig& c) {
            c.validate_inbound_messages = validating;
            c.check_comp_id = check;
            c.reset_on_logout = reset;
            if (o.store) c.store_factory = o.store;
        },
        opt, /*with_app=*/o.app != nullptr);
}
std::unique_ptr<rg::Scene> absent_active(AbsentOpts const& o) {
    auto s = absent_scene(o);
    if (!version_active(*s, prec_version())) {
        ADD_FAILURE() << "setup: the session did not reach Active: " << s->written();
        return nullptr;
    }
    return s;
}
// StopOnReplyLogon's stop, with fromAdmin counted as FromAdminCounter counts it.
class StopOnReplyLogonCounter final : public rg::GapApp {
public:
    fixpp::session::Session* session = nullptr;
    std::vector<std::string> from_admin_types;
    void toAdmin(const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
                 const fixpp::session::SessionId& id) override {
        GapApp::toAdmin(msg, id);
        if (session != nullptr && msg.msg_type() == "A") {
            session_test_access::note_engine_stop(*session);
        }
    }
    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        from_admin_types.emplace_back(msg.msg_type());
        return {};
    }
};

// Acceptor left in LogonReceived as prec_logon_received() leaves it; NextNumIn 2.
std::unique_ptr<rg::Scene> absent_logon_received(AbsentOpts o) {
    auto app = std::make_shared<StopOnReplyLogonCounter>();
    o.app = app;
    o.role = fixpp::session::session_role::acceptor;
    auto s = absent_scene(o);
    app->session = s->session.get();
    auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s->session, s->ioc),
                              s->session->open(), asio::use_future);
    if (!s->pump_until([&] { return rg::Scene::ready(fut); }) || !fut.get().has_value()) {
        ADD_FAILURE() << "setup: open() failed";
        return nullptr;
    }
    (void)s->feed(pf(*s, "A", 1,
                     "98=0\x01"
                     "108=30\x01"));
    if (s->state() != fsm_state::LogonReceived ||
        !session_test_access::engine_stop_requested(*s->session) || s->next_in() != 2U) {
        ADD_FAILURE() << "setup: not left in LogonReceived: " << rg::state_name(s->state());
        return nullptr;
    }
    app->session = nullptr;
    return s;
}

// fromAdmin and fromApp calls the Scene's Application has seen.
struct AppCalls {
    int from_admin = 0;
    std::size_t from_app = 0;
};
AppCalls app_calls(rg::Scene const& s) {
    AppCalls c;
    if (auto const* fa = dynamic_cast<FromAdminCounter const*>(s.app.get())) {
        c.from_admin = static_cast<int>(fa->from_admin_types.size());
    } else if (auto const* lr = dynamic_cast<StopOnReplyLogonCounter const*>(s.app.get())) {
        c.from_admin = static_cast<int>(lr->from_admin_types.size());
    }
    if (s.app) c.from_app = s.app->delivered.size();
    return c;
}

// The Reject a frame drew, with SendingTime(52) and CheckSum(10) taken out, the other fields in
// their order: what C-4.5 requires two session kinds to write alike.
std::string without_52_and_10(std::string const& frame) {
    std::string out;
    std::size_t i = 0;
    while (i < frame.size()) {
        std::size_t const end = frame.find('\x01', i);
        std::size_t const stop = end == std::string::npos ? frame.size() : end + 1;
        std::string_view const f{frame.data() + i, stop - i};
        if (!f.starts_with("52=") && !f.starts_with("10=")) out += f;
        i = stop;
    }
    return out;
}

// ── T097 ──
enum class AbsentMsg : std::uint8_t { heartbeat, order, logout };
struct AbsentCase {
    AbsentTag tag;
    AbsentMsg msg;
    bool check_comp_id;
    bool validating;
    bool logon_received;
};
std::string absent_case_name(::testing::TestParamInfo<AbsentCase> const& i) {
    AbsentCase const& c = i.param;
    std::string n = c.tag == AbsentTag::sender   ? "No49"
                    : c.tag == AbsentTag::target ? "No56"
                                                 : "No49No56";
    n += c.msg == AbsentMsg::heartbeat ? "_Heartbeat"
         : c.msg == AbsentMsg::order   ? "_NewOrderSingle"
                                       : "_Logout";
    n += c.check_comp_id ? "_CheckOn" : "_CheckOff";
    n += c.validating ? "_Validating" : "_NonValidating";
    n += c.logon_received ? "_LogonReceived" : "_Active";
    return n;
}
void PrintTo(AbsentCase const& c, std::ostream* os) {
    *os << absent_case_name(::testing::TestParamInfo<AbsentCase>{c, 0});
}
std::vector<AbsentCase> absent_cases() {
    std::vector<AbsentCase> out;
    for (AbsentTag t : {AbsentTag::sender, AbsentTag::target, AbsentTag::both}) {
        for (AbsentMsg m : {AbsentMsg::heartbeat, AbsentMsg::order, AbsentMsg::logout}) {
            for (bool check : {true, false}) {
                for (bool validating : {true, false}) {
                    for (bool lr : {false, true}) out.push_back({t, m, check, validating, lr});
                }
            }
        }
    }
    return out;
}
class Refusal108AbsentCompId : public ::testing::TestWithParam<AbsentCase> {};

// One run of a T097 case on one session kind: the Reject written (empty when none), and what the
// cell reads after the frame.
struct AbsentRun {
    bool setup = false;
    bool returned_ok = false;
    std::string reject;
    std::size_t written = 0;
    std::string written_types;
    fsm_state state = fsm_state::NotConnected;
    fsm_state want_state = fsm_state::Active;
    seqnum_t n = 0;
    seqnum_t next_in = 0;
    AppCalls calls_before;
    AppCalls calls_after;
};
AbsentRun run_absent_case(AbsentCase const& c, bool validating) {
    AbsentRun out;
    AbsentOpts const o{.validating = validating, .check_comp_id = c.check_comp_id};
    auto s = c.logon_received ? absent_logon_received(o) : absent_active(o);
    if (!s) return out;
    out.setup = true;
    out.want_state = c.logon_received ? fsm_state::LogonReceived : fsm_state::Active;
    out.n = s->next_in();
    std::string_view const type = c.msg == AbsentMsg::heartbeat ? "0"
                                  : c.msg == AbsentMsg::order   ? "D"
                                                                : "5";
    std::string const extra = c.msg == AbsentMsg::order ? nos_fields("AAPL") : std::string{};
    out.calls_before = app_calls(*s);
    auto const mark = s->sent.size();
    auto const r =
        s->feed(absent_frame(type, std::to_string(out.n), extra, s->sending_time(), c.tag));
    out.returned_ok = r.has_value();
    out.written = s->sent.size() - mark;
    out.written_types = s->written(mark);
    auto const rejects = s->of_type("3", mark);
    if (!rejects.empty()) out.reject = rejects.front();
    out.state = s->state();
    out.next_in = s->next_in();
    out.calls_after = app_calls(*s);
    return out;
}

}  // namespace

// tasks.md T097 (class row 6a; FR-026; contract C-4.5; data-model E-16): a frame without 49, 56
// or both, on each session kind, check_comp_id on and off, in Active and LogonReceived: Reject 1
// naming the absent tag (49 when both), 45 = its 34, 372, consumed (rule C), not processed, the
// session up. A session without a validator also runs the validating twin on the same frame and
// asserts the two Rejects are the same bytes, 52 and 10 aside. [RED-first] the non-validating
// instances and the Logout instances of both kinds; [pin] the validating non-Logout instances
// (the gate's own Reject 1, data-model E-16).
TEST_P(Refusal108AbsentCompId, AbsentCompId_Reason1_StaysUp) {
    AbsentCase const& c = GetParam();
    AbsentRun const run = run_absent_case(c, c.validating);
    ASSERT_TRUE(run.setup);
    std::uint16_t const tag = absent_tag_named(c.tag);
    std::string_view const type = c.msg == AbsentMsg::heartbeat ? "0"
                                  : c.msg == AbsentMsg::order   ? "D"
                                                                : "5";
    EXPECT_TRUE(run.returned_ok) << "on_inbound_frame returned an error";
    EXPECT_EQ(run.written, 1U) << "the frame drew " << run.written_types;
    ASSERT_FALSE(run.reject.empty()) << "no Reject; the frame drew " << run.written_types;
    std::string const want = "45=" + std::to_string(run.n) + " 371=" + std::to_string(tag) +
                             " 372=" + std::string{type} + " 373=1 58=" + std::string{kText1};
    std::string const got =
        "45=" + rg::field(run.reject, 45) + " 371=" + rg::field(run.reject, 371) +
        " 372=" + rg::field(run.reject, 372) + " 373=" + rg::field(run.reject, 373) +
        " 58=" + rg::field(run.reject, 58);
    EXPECT_EQ(got, want);
    EXPECT_EQ(run.next_in, run.n + 1) << "NextNumIn: consumed at the expected number (rule C)";
    EXPECT_EQ(run.calls_after.from_admin, run.calls_before.from_admin) << "fromAdmin reached";
    EXPECT_EQ(run.calls_after.from_app, run.calls_before.from_app) << "fromApp reached";
    EXPECT_EQ(run.state, run.want_state) << "the session did not stay up";
    if (!c.validating) {
        AbsentRun const twin = run_absent_case(c, /*validating=*/true);
        ASSERT_TRUE(twin.setup);
        EXPECT_EQ(without_52_and_10(run.reject), without_52_and_10(twin.reject))
            << "the validating twin wrote a different Reject: " << twin.written_types;
    }
}

INSTANTIATE_TEST_SUITE_P(Cases, Refusal108AbsentCompId, ::testing::ValuesIn(absent_cases()),
                         absent_case_name);

// [RED-first on its precondition; a control for step 5c's presence test, teeth M-39] tasks.md
// T098 (contract C-4.5: a present but empty CompID is not absent): check_comp_id on, a Logout at N
// with 56= present and empty: row 6's Reject 9 naming 56 and the reply Logout, not row 6a's
// Reject 1.
TEST(Refusal108, AbsentCompId_EmptyCompIdLogout_Reject9) {
    auto s = absent_active({});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r =
        s->feed(pframe(prec_version(), "5", std::to_string(n), {}, s->sending_time(), ""));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(reject9_then_logout(*s, mark, n, "5", 56, "Incorrect TargetCompID: received "));
    EXPECT_EQ(s->state(), fsm_state::Disconnected);
}

// ── T099: pair A, one row per C-9a cell marked A ──

namespace {

enum class ASetup : std::uint8_t {
    active,               // Active, an Application that counts fromAdmin
    tr_pending,           // a TestRequest pending
    gap,                  // a resend outstanding (fixpp's ResendRequest from N)
    gap_tr_pending,       // both
    gap_mark_pending,     // a resend outstanding, 103's mark pending on a Logout above
    gap_past_deadline,    // a resend outstanding past its bound
    gap_zero_bound,       // a resend outstanding, the too-high Logout's bound T = 0
    zero_bound,           // T = 0
    mark_pending_filled,  // 103's mark pending, the gap below it filled (no resend outstanding)
    knob_off,             // sequence validation off
    no_app,               // no Application
    gap_app,              // an Application that delivers (GapApp)
    knob_off_gap_app,     // sequence validation off, GapApp
    knob_off_no_app,      // sequence validation off, no Application
    redeliver,            // GapApp with redeliver_poss_dup
    below,                // one frame consumed first, so N - 1 is below NextNumIn
    logon_received,       // LogonReceived, NextNumIn 2
    overflow,             // NextNumIn at seqnum_max
};
// The too-high Logout's bound T on these rows' sessions (zero_bound's aside).
constexpr std::uint32_t kAbsentBoundMs = 2000;

enum class ASeq : std::uint8_t { at_n, above, below, zero, mark_above };
enum class AAfter : std::uint8_t { reject, deadline_logout, overflow };

struct ARow {
    const char* name;
    ASetup setup;
    const char* type;
    ASeq seq;
    std::string (*extra)(rg::Scene const& s, seqnum_t at, std::string const& pending_id);
    bool stale52 = false;
    AAfter after = AAfter::reject;
};

std::string x_none(rg::Scene const&, seqnum_t, std::string const&) { return {}; }
std::string x_reset_above(rg::Scene const&, seqnum_t at, std::string const&) {
    return "36=" + std::to_string(at + 5) + "\x01";
}
std::string x_reset_equal(rg::Scene const&, seqnum_t at, std::string const&) {
    return "36=" + std::to_string(at) + "\x01";
}
std::string x_reset_below(rg::Scene const&, seqnum_t, std::string const&) { return "36=1\x01"; }
std::string x_gap_fill_above(rg::Scene const&, seqnum_t at, std::string const&) {
    return "123=Y\x01"
           "36=" +
           std::to_string(at + 5) + "\x01";
}
std::string x_gap_fill_below(rg::Scene const&, seqnum_t at, std::string const&) {
    return "123=Y\x01"
           "36=" +
           std::to_string(at) + "\x01";
}
std::string x_answers(rg::Scene const&, seqnum_t, std::string const& id) {
    return "112=" + id + "\x01";
}
std::string x_earlier(rg::Scene const&, seqnum_t, std::string const&) {
    return "112=" + earlier_id() + "\x01";
}
std::string x_mismatch(rg::Scene const&, seqnum_t, std::string const&) { return "112=XYZ\x01"; }
std::string x_test_request(rg::Scene const&, seqnum_t, std::string const&) {
    return "112=PEER\x01";
}
std::string x_resend(rg::Scene const&, seqnum_t, std::string const&) {
    return "7=1\x01"
           "16=0\x01";
}
std::string x_resend_no7(rg::Scene const&, seqnum_t, std::string const&) { return "16=0\x01"; }
std::string x_poss_dup_no122(rg::Scene const&, seqnum_t, std::string const&) { return "43=Y\x01"; }
std::string x_poss_dup(rg::Scene const& s, seqnum_t, std::string const&) { return poss_dup(s); }
std::string x_poss_dup_test_request(rg::Scene const& s, seqnum_t, std::string const&) {
    return poss_dup(s) + "112=PEER\x01";
}
std::string x_poss_dup_order(rg::Scene const& s, seqnum_t, std::string const&) {
    return poss_dup(s) + nos_fields("AAPL");
}
std::string x_order(rg::Scene const&, seqnum_t, std::string const&) { return nos_fields("AAPL"); }
std::string x_logon(rg::Scene const&, seqnum_t, std::string const&) {
    return "98=0\x01"
           "108=30\x01";
}

// The C-9a cells marked A (contract C-9a's grid, column 5c), in the grid's order. Row 8 (107's and
// 105's ending response) is not here: its frame arrives with fixpp's own Logout on the wire, so its
// After is FR-025's, pair W8's and W9's (Phase 12a).
ARow const kAbsentRows[] = {
    {"SendingTime", ASetup::active, "0", ASeq::at_n, x_none, true},
    {"ResetSequenceResetAbove", ASetup::active, "4", ASeq::at_n, x_reset_above},
    {"ResetSequenceResetEqual", ASetup::active, "4", ASeq::at_n, x_reset_equal},
    {"ResetSequenceResetBelow", ASetup::active, "4", ASeq::at_n, x_reset_below},
    {"ResetSequenceResetGapDeadline", ASetup::gap_past_deadline, "4", ASeq::at_n, x_reset_below,
     false, AAfter::deadline_logout},
    {"KnobOffResetSequenceReset", ASetup::knob_off, "4", ASeq::at_n, x_reset_above},
    {"MsgSeqNumZero", ASetup::active, "0", ASeq::zero, x_none},
    {"TooHighHeartbeatPendingTestRequestAnswers", ASetup::tr_pending, "0", ASeq::above, x_answers},
    {"TooHighHeartbeatPendingTestRequestEarlier", ASetup::tr_pending, "0", ASeq::above, x_earlier},
    {"TooHighHeartbeatMismatchedTestReqId", ASetup::tr_pending, "0", ASeq::above, x_mismatch},
    {"TooHighResendRequest", ASetup::active, "2", ASeq::above, x_resend},
    {"TooHighResendRequestBeginSeqNoAbsent", ASetup::active, "2", ASeq::above, x_resend_no7},
    {"TooHighLogout", ASetup::active, "5", ASeq::above, x_none},
    {"TooHighLogoutAcknowledgedAtOnce", ASetup::zero_bound, "5", ASeq::above, x_none},
    {"TooHighLogoutMarkPending", ASetup::mark_pending_filled, "5", ASeq::mark_above, x_none},
    {"TooHighTestRequest", ASetup::active, "1", ASeq::above, x_test_request},
    {"PossDupStage1Absent122", ASetup::active, "0", ASeq::at_n, x_poss_dup_no122},
    {"PossDupStage1GapDeadline", ASetup::gap_past_deadline, "0", ASeq::above, x_poss_dup_no122,
     false, AAfter::deadline_logout},
    {"PossDupStage1GapDeadlineLogout", ASetup::gap_past_deadline, "5", ASeq::above,
     x_poss_dup_no122, false, AAfter::deadline_logout},
    {"Overflow", ASetup::overflow, "0", ASeq::at_n, x_none, false, AAfter::overflow},
    {"GapDeadline", ASetup::gap_past_deadline, "0", ASeq::above, x_none, false,
     AAfter::deadline_logout},
    {"GapDeadlineLogout", ASetup::gap_past_deadline, "5", ASeq::above, x_none, false,
     AAfter::deadline_logout},
    {"HeartbeatNoPendingResendOutstanding", ASetup::gap, "0", ASeq::above, x_none},
    {"HeartbeatAnswersResendOutstanding", ASetup::gap_tr_pending, "0", ASeq::above, x_answers},
    {"HeartbeatEarlierResendOutstanding", ASetup::gap_tr_pending, "0", ASeq::above, x_earlier},
    {"HeartbeatMismatchedTestReqIdResendOutstanding", ASetup::gap_tr_pending, "0", ASeq::above,
     x_mismatch},
    {"ResendRequestResendOutstanding", ASetup::gap, "2", ASeq::above, x_resend},
    {"ResendRequestResendOutstandingBeginSeqNoAbsent", ASetup::gap, "2", ASeq::above, x_resend_no7},
    {"LogoutAboveResendOutstanding", ASetup::gap, "5", ASeq::above, x_none},
    {"LogoutAboveResendOutstandingAcknowledgedAtOnce", ASetup::gap_zero_bound, "5", ASeq::above,
     x_none},
    {"LogoutAboveResendOutstandingMarkPending", ASetup::gap_mark_pending, "5", ASeq::mark_above,
     x_none},
    {"KnobOffPossDupLogout", ASetup::knob_off, "5", ASeq::above, x_poss_dup},
    {"PossDupAdmin", ASetup::below, "1", ASeq::below, x_poss_dup_test_request},
    {"PossDupApplicationRedeliver", ASetup::redeliver, "D", ASeq::below, x_poss_dup_order},
    {"PossDupApplicationNoRedeliver", ASetup::gap_app, "D", ASeq::below, x_poss_dup_order},
    {"KnobOffLogout", ASetup::knob_off, "5", ASeq::above, x_none},
    {"KnobOffDelivery", ASetup::knob_off_gap_app, "D", ASeq::above, x_order},
    {"KnobOffNoApplication", ASetup::knob_off_no_app, "D", ASeq::above, x_order},
    {"TooHighResendOutstanding", ASetup::gap, "1", ASeq::above, x_test_request},
    {"TooLowLogout", ASetup::below, "5", ASeq::below, x_none},
    {"TooLow", ASetup::below, "0", ASeq::below, x_none},
    {"GapFillAbove", ASetup::active, "4", ASeq::at_n, x_gap_fill_above},
    {"GapFillBelow", ASetup::active, "4", ASeq::at_n, x_gap_fill_below},
    {"KnobOffGapFill", ASetup::knob_off, "4", ASeq::at_n, x_gap_fill_above},
    {"Logout", ASetup::active, "5", ASeq::at_n, x_none},
    {"FromAdmin", ASetup::active, "1", ASeq::at_n, x_test_request},
    {"HeartbeatNoPending", ASetup::active, "0", ASeq::at_n, x_none},
    {"HeartbeatPendingAnswers", ASetup::tr_pending, "0", ASeq::at_n, x_answers},
    {"HeartbeatPendingEarlier", ASetup::tr_pending, "0", ASeq::at_n, x_earlier},
    {"HeartbeatMismatchedTestReqId", ASetup::tr_pending, "0", ASeq::at_n, x_mismatch},
    {"TestRequestNoApplication", ASetup::no_app, "1", ASeq::at_n, x_test_request},
    {"ResendRequest", ASetup::active, "2", ASeq::at_n, x_resend},
    {"ResendRequestBeginSeqNoAbsent", ASetup::active, "2", ASeq::at_n, x_resend_no7},
    {"UnsupportedNoApplication", ASetup::no_app, "D", ASeq::at_n, x_order},
    {"LogonNoApplication", ASetup::no_app, "A", ASeq::at_n, x_logon},
    {"LogonWithApplication", ASetup::gap_app, "A", ASeq::at_n, x_logon},
    {"LogonReceived", ASetup::logon_received, "0", ASeq::at_n, x_none},
};

struct ACell {
    ARow row;
    bool check_comp_id;
    bool validating;
};
std::string absent_cell_name(::testing::TestParamInfo<ACell> const& i) {
    return std::string{i.param.row.name} + (i.param.check_comp_id ? "_CheckOn" : "_CheckOff") +
           (i.param.validating ? "_Validating" : "_NonValidating");
}
void PrintTo(ACell const& c, std::ostream* os) {
    *os << absent_cell_name(::testing::TestParamInfo<ACell>{c, 0});
}
// Each row on a session without a validator, check_comp_id on and off; a Logout row on a
// validating session too (the gate exempts 35=5, so only step 5c answers it there).
std::vector<ACell> absent_cells() {
    std::vector<ACell> out;
    for (ARow const& r : kAbsentRows) {
        for (bool check : {true, false}) {
            out.push_back({r, check, false});
            if (std::string_view{r.type} == "5") out.push_back({r, check, true});
        }
    }
    return out;
}
class Refusal108PrecedenceAbsentCompId : public ::testing::TestWithParam<ACell> {};

// A scene prepared for a row: the frame's number, NextNumIn the frame must leave, the pending
// TestReqID if any, and the readings the row's frame must not move.
struct APrepared {
    APrepared() = default;
    APrepared(APrepared&&) = default;
    APrepared& operator=(APrepared&&) = default;
    APrepared(APrepared const&) = delete;
    APrepared& operator=(APrepared const&) = delete;
    // A too-high Logout's bound still running ends at its own deadline before the Session goes.
    ~APrepared() {
        if (s && session_test_access::peer_logout_bound_count(*s->session) > 0) {
            s->pass(std::chrono::milliseconds{kAbsentBoundMs});
        }
    }
    std::unique_ptr<rg::Scene> s;
    seqnum_t at = 0;
    seqnum_t want_next_in = 0;
    std::string pending_id;
    bool resend_before = false;
    bool test_request_before = false;
    int mark_phase_before = 0;
    fsm_state want_state = fsm_state::Active;
};

APrepared prepare_absent_row(ARow const& row, bool check, bool validating) {
    APrepared p;
    AbsentOpts o{
        .validating = validating, .check_comp_id = check, .logout_timeout_ms = kAbsentBoundMs};
    switch (row.setup) {
        case ASetup::knob_off:
            o.seq_validation = false;
            break;
        case ASetup::no_app:
            o.app = nullptr;
            break;
        case ASetup::gap_app:
            o.app = std::make_shared<rg::GapApp>();
            break;
        case ASetup::knob_off_gap_app:
            o.seq_validation = false;
            o.app = std::make_shared<rg::GapApp>();
            break;
        case ASetup::knob_off_no_app:
            o.seq_validation = false;
            o.app = nullptr;
            break;
        case ASetup::redeliver:
            o.app = std::make_shared<rg::GapApp>();
            o.redeliver_poss_dup = true;
            break;
        case ASetup::zero_bound:
        case ASetup::gap_zero_bound:
            o.logout_timeout_ms = 0;
            break;
        default:
            break;
    }
    // Pair A's "After" at the resend gap deadline names no receipt sub-arm for a Logout: with
    // reset_on_logout on, a receipt would reset NextNumIn, which the cell reads.
    if (std::string_view{row.type} == "5" && row.after == AAfter::deadline_logout) {
        o.reset_on_logout = true;
    }
    if (row.setup == ASetup::logon_received) {
        p.s = absent_logon_received(o);
        p.want_state = fsm_state::LogonReceived;
    } else {
        p.s = absent_active(o);
    }
    if (!p.s) return p;
    rg::Scene& s = *p.s;
    seqnum_t const n = s.next_in();
    seqnum_t keep = n;  // NextNumIn when the frame is not consumed
    seqnum_t above = n + 5;
    switch (row.setup) {
        case ASetup::tr_pending:
            p.pending_id = pending_test_request(s);
            break;
        case ASetup::gap:
        case ASetup::gap_tr_pending:
        case ASetup::gap_zero_bound:
        case ASetup::gap_mark_pending: {
            rg::Gap const g = prec_gap(s);
            if (g.n == 0U) return {};
            keep = g.n;
            above = g.n + rg::kGapWidth + 1;
            if (row.setup == ASetup::gap_tr_pending) p.pending_id = pending_test_request(s);
            if (row.setup == ASetup::gap_mark_pending) {
                (void)s.feed(pf(s, "5", above, ""));
                if (session_test_access::peer_logout_phase(*s.session) != kMarkPending) {
                    ADD_FAILURE() << "setup: no pending mark";
                    return {};
                }
                above += 1;
            }
            break;
        }
        case ASetup::gap_past_deadline: {
            rg::Gap const g = prec_gap(s);
            if (g.n == 0U || !past_gap_deadline(s, g)) {
                ADD_FAILURE() << "setup: not past the resend gap's bound";
                return {};
            }
            keep = g.n;
            above = g.n + rg::kGapWidth + 2;
            break;
        }
        case ASetup::mark_pending_filled:
            (void)s.feed(pf(s, "5", n + 3, ""));
            (void)s.feed(pf(s, "4", n,
                            "123=Y\x01"
                            "36=" +
                                std::to_string(n + 2) + "\x01"));
            if (session_test_access::peer_logout_phase(*s.session) != kMarkPending ||
                s.next_in() != n + 2 || s.resend_outstanding()) {
                ADD_FAILURE() << "setup: no pending mark with the gap below it filled";
                return {};
            }
            keep = n + 2;
            above = n + 6;
            break;
        case ASetup::below:
            (void)s.feed(pf(s, "0", n, ""));
            if (s.next_in() != n + 1) {
                ADD_FAILURE() << "setup: the first Heartbeat was not consumed";
                return {};
            }
            keep = n + 1;
            break;
        case ASetup::overflow: {
            auto& mgr = session_test_access::seqnum_mgr(*s.session);
            fixpp::session::seqnum_manager_test_access::set_counters(
                mgr, fixpp::session::seqnum_max, mgr.next_outbound_unsafe());
            keep = fixpp::session::seqnum_max;
            break;
        }
        default:
            break;
    }
    std::string_view const type = row.type;
    bool const kept_type = type == "4" || type == "A";
    switch (row.seq) {
        case ASeq::at_n:
            p.at = row.setup == ASetup::gap_past_deadline ? keep : s.next_in();
            p.want_next_in = kept_type ? p.at : p.at + 1;
            break;
        case ASeq::above:
        case ASeq::mark_above:
            p.at = above;
            p.want_next_in = keep;
            break;
        case ASeq::below:
            p.at = keep - 1;
            p.want_next_in = keep;
            break;
        case ASeq::zero:
            p.at = 0;
            p.want_next_in = keep;
            break;
    }
    p.resend_before = s.resend_outstanding();
    p.test_request_before = s.test_request_pending();
    p.mark_phase_before = session_test_access::peer_logout_phase(*s.session);
    return p;
}

}  // namespace

// [RED-first; each instance's base reading in the evidence file] tasks.md T099 (contract C-9a,
// pair A; teeth M-38, M-40): each instance is one cell marked A with TargetCompID(56) absent and no
// fault before step 5c. After: Reject 1 naming 56, not processed (no fromAdmin, no fromApp, no
// TestRequest answered, no resend entered or ended, no mark set), the session up, NextNumIn by rule
// C; past the resend gap deadline, that deadline's Logout and no Reject; at overflow, E18's ending.
TEST_P(Refusal108PrecedenceAbsentCompId, Precedence_AbsentCompId) {
    ACell const& c = GetParam();
    APrepared p = prepare_absent_row(c.row, c.check_comp_id, c.validating);
    ASSERT_TRUE(p.s) << "setup";
    rg::Scene& s = *p.s;
    AppCalls const before = app_calls(s);
    std::string const st =
        c.row.stale52 ? s.sending_time(std::chrono::seconds{-600}) : s.sending_time();
    auto const mark = s.sent.size();
    auto const r = s.feed(absent_frame(c.row.type, std::to_string(p.at),
                                       c.row.extra(s, p.at, p.pending_id), st, AbsentTag::target));
    AppCalls const after = app_calls(s);
    switch (c.row.after) {
        case AAfter::overflow:
            ASSERT_FALSE(r.has_value()) << "on_inbound_frame returned success";
            EXPECT_EQ(r.error(), fixpp::core::error::store_seqnum_overflow);
            EXPECT_EQ(s.sent.size(), mark) << "the frame drew " << s.written(mark);
            EXPECT_EQ(s.state(), fsm_state::Disconnected);
            return;
        case AAfter::deadline_logout:
            if (std::string_view{c.row.type} == "5") {
                // send_ending_logout_ answers a 35=5 frame with the reply kind: the deadline's
                // Logout, no wait, Disconnected.
                EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
                EXPECT_EQ(s.sent.size() - mark, 1U) << "the frame drew " << s.written(mark);
                auto const logouts = s.of_type("5", mark);
                EXPECT_EQ(logouts.size(), 1U) << "the frame drew " << s.written(mark);
                if (!logouts.empty()) {
                    EXPECT_FALSE(rg::field(logouts.front(), 58).empty());
                }
                EXPECT_EQ(s.state(), fsm_state::Disconnected);
            } else {
                EXPECT_TRUE(rg::deadline_logout_written(s, mark, r));
            }
            EXPECT_EQ(s.count("3", mark), 0U) << "a Reject: " << s.written(mark);
            EXPECT_EQ(after.from_admin, before.from_admin) << "fromAdmin reached";
            EXPECT_EQ(s.next_in(), p.want_next_in) << "NextNumIn: a reset or a consume";
            return;
        case AAfter::reject:
            break;
    }
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_TRUE(only_reject(s, mark, std::to_string(p.at), 56, c.row.type, 1, kText1));
    EXPECT_EQ(s.state(), p.want_state) << "the session did not stay up";
    EXPECT_EQ(s.next_in(), p.want_next_in) << "NextNumIn (rule C)";
    EXPECT_EQ(after.from_admin, before.from_admin) << "fromAdmin reached";
    EXPECT_EQ(after.from_app, before.from_app) << "fromApp reached";
    EXPECT_EQ(s.resend_outstanding(), p.resend_before) << "the resend state moved";
    EXPECT_EQ(s.test_request_pending(), p.test_request_before) << "the TestRequest was answered";
    EXPECT_EQ(session_test_access::peer_logout_phase(*s.session), p.mark_phase_before)
        << "the too-high Logout's mark moved";
}

INSTANTIATE_TEST_SUITE_P(Cells, Refusal108PrecedenceAbsentCompId,
                         ::testing::ValuesIn(absent_cells()), absent_cell_name);

// ── Phase 11 (tasks.md T104 to T107): PossDup stage 1 tells absent, empty and unparseable apart
// (contract C-6; data-model E-3's presence bits, E-8) ───────────────────────────────────────────

namespace {

constexpr std::string_view kBad52 = "20261301-99:99:99";

// A session without a validator, reset_on_logout on (so a processed Logout would reset NextNumIn),
// an Application that counts fromAdmin; Active.
std::unique_ptr<rg::Scene> pd_active(AbsentOpts o = {}) {
    o.reset_on_logout = true;
    return absent_active(o);
}

// Stage 1's refusal of a frame at NextNumIn n: one Reject naming tag with reason, the frame
// consumed, not processed (no fromAdmin; for a Logout no reply and no reset, which would move
// NextNumIn back), the session Active.
void expect_stage1_refusal(rg::Scene const& s, std::size_t mark, seqnum_t n,
                           std::string_view msg_type, std::uint16_t tag, int reason,
                           int from_admin_before) {
    // Contract C-1.2: stage 1's site has no text, and FIX.4.2 declares every field it gives.
    EXPECT_TRUE(only_reject(s, mark, std::to_string(n), tag, msg_type, reason, {}));
    EXPECT_FALSE(has_field(s.sent.back(), 58)) << "Text(58): " << s.sent.back();
    EXPECT_EQ(s.next_in(), n + 1) << "NextNumIn: consumed, and not reset";
    EXPECT_EQ(static_cast<int>(counter(s).from_admin_types.size()), from_admin_before)
        << "fromAdmin reached";
    EXPECT_EQ(s.state(), fsm_state::Active);
}

}  // namespace

// [RED-first] tasks.md T104 (class row 10; contract C-6.1): a Heartbeat at N, 43=Y, an
// OrigSendingTime(122) that is not a time: Reject 6 naming 122 (base: 1).
TEST(Refusal108, PossDup_Malformed122_Reason6) {
    auto s = pd_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    int const fa = static_cast<int>(counter(*s).from_admin_types.size());
    auto const mark = s->sent.size();
    auto const r = s->feed(pd_frame(prec_version(), "0", n, s->sending_time(), "NOT-A-TIME"));
    EXPECT_TRUE(r.has_value());
    expect_stage1_refusal(*s, mark, n, "0", 122, 6, fa);
}

// [RED-first] tasks.md T104: a PossDup Logout at N with 122 present and empty: Reject 4 naming
// 122 (base: 1, the empty value read as absent); no reply, no fromAdmin, no reset.
TEST(Refusal108, PossDup_Empty122_Reason4) {
    auto s = pd_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    int const fa = static_cast<int>(counter(*s).from_admin_types.size());
    auto const mark = s->sent.size();
    auto const r = s->feed(pd_frame(prec_version(), "5", n, s->sending_time(), ""));
    EXPECT_TRUE(r.has_value());
    expect_stage1_refusal(*s, mark, n, "5", 122, 4, fa);
}

// [RED-first; teeth M-34] tasks.md T104: the same Logout with Text(58) present and empty ahead of
// the empty 122, so first_empty_tag names 58: Reject 4 still names 122 (base: 1).
TEST(Refusal108, PossDupLogout_EarlierEmptyField_Empty122_Reason4) {
    auto s = pd_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    int const fa = static_cast<int>(counter(*s).from_admin_types.size());
    auto const mark = s->sent.size();
    auto const r = s->feed(pd_frame(prec_version(), "5", n, s->sending_time(), "", "58=\x01"));
    EXPECT_TRUE(r.has_value());
    expect_stage1_refusal(*s, mark, n, "5", 122, 4, fa);
}

// [RED-first] tasks.md T105 (class row 12; contract C-6.2): a PossDup Logout at N with a valid
// 122 and a SendingTime(52) that is not a time: Reject 45=N, 372=5, 371=52, 373=6; NextNumIn
// N + 1; no Logout written, no fromAdmin, no reset; Active (base: falls through, processed).
TEST(Refusal108, PossDupLogout_Unparseable52_Reject6_StaysActive) {
    auto s = pd_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    int const fa = static_cast<int>(counter(*s).from_admin_types.size());
    auto const mark = s->sent.size();
    auto const r =
        s->feed(pd_frame(prec_version(), "5", n, std::string{kBad52}, s->sending_time()));
    EXPECT_TRUE(r.has_value());
    expect_stage1_refusal(*s, mark, n, "5", 52, 6, fa);
}

// [RED-first] tasks.md T105: the same with 52 present and empty: Reject 4 naming 52.
TEST(Refusal108, PossDupLogout_Empty52_Reject4) {
    auto s = pd_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    int const fa = static_cast<int>(counter(*s).from_admin_types.size());
    auto const mark = s->sent.size();
    auto const r = s->feed(pd_frame(prec_version(), "5", n, std::string{}, s->sending_time()));
    EXPECT_TRUE(r.has_value());
    expect_stage1_refusal(*s, mark, n, "5", 52, 4, fa);
}

// [RED-first] tasks.md T105: the same with 52 absent: Reject 1 naming 52.
TEST(Refusal108, PossDupLogout_Absent52_Reason1) {
    auto s = pd_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    int const fa = static_cast<int>(counter(*s).from_admin_types.size());
    auto const mark = s->sent.size();
    auto const r = s->feed(pd_frame(prec_version(), "5", n, std::nullopt, s->sending_time()));
    EXPECT_TRUE(r.has_value());
    expect_stage1_refusal(*s, mark, n, "5", 52, 1, fa);
}

// [RED-first; teeth M-34] tasks.md T105: Text(58) present and empty ahead of an empty 52:
// Reject 4 still names 52.
TEST(Refusal108, PossDupLogout_EarlierEmptyField_Empty52_Reason4) {
    auto s = pd_active();
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    int const fa = static_cast<int>(counter(*s).from_admin_types.size());
    auto const mark = s->sent.size();
    auto const r =
        s->feed(pd_frame(prec_version(), "5", n, std::string{}, s->sending_time(), "58=\x01"));
    EXPECT_TRUE(r.has_value());
    expect_stage1_refusal(*s, mark, n, "5", 52, 4, fa);
}

// ── T107: pairs S1 to S5 ──

namespace {

enum class S52 : std::uint8_t {
    too_low_on,
    too_low_off,
    too_high_mark,
    too_high_zero_bound,
    too_high_mark_pending,
    overflow,
    gap_deadline_above,
    knob_off_above
};
std::string s52_name(::testing::TestParamInfo<S52> const& i) {
    switch (i.param) {
        case S52::too_low_on:
            return "TooLow_SeqValidationOn";
        case S52::too_low_off:
            return "TooLow_SeqValidationOff";
        case S52::too_high_mark:
            return "TooHighResendOutstanding_Mark";
        case S52::too_high_zero_bound:
            return "TooHighResendOutstanding_ZeroBound";
        case S52::too_high_mark_pending:
            return "TooHighResendOutstanding_MarkPending";
        case S52::overflow:
            return "Overflow";
        case S52::gap_deadline_above:
            return "GapDeadlineAbove";
        case S52::knob_off_above:
            return "KnobOffAbove";
    }
    return "Unknown";
}
void PrintTo(S52 c, std::ostream* os) { *os << s52_name(::testing::TestParamInfo<S52>{c, 0}); }
class Refusal108PrecedencePossDup52 : public ::testing::TestWithParam<S52> {};

}  // namespace

// tasks.md T107 (contract C-9a pairs S1 to S5; teeth M-16's second arm): a PossDup Logout with a
// valid 122 and a SendingTime(52) that is not a time, at each later step. S1 TooLow (sequence
// validation on and off), S2 TooHighResendOutstanding (a mark set, T = 0, a mark already
// pending), S4 GapDeadlineAbove and S5 KnobOffAbove [RED-first, each pair's "Today"]: Reject 6
// naming 52, the frame not processed (no fromAdmin, no mark set or acknowledged, no reply),
// NextNumIn kept, Active; at S4 the deadline's Logout and the receipt sub-arm without fromAdmin. S3
// Overflow [pin]: Disconnected, nothing written, store_seqnum_overflow.
TEST_P(Refusal108PrecedencePossDup52, Precedence_PossDupLogoutUnparseable52) {
    S52 const c = GetParam();
    AbsentOpts o{.logout_timeout_ms = kAbsentBoundMs};
    if (c == S52::too_low_off || c == S52::knob_off_above) o.seq_validation = false;
    if (c == S52::too_high_zero_bound) o.logout_timeout_ms = 0;
    APrepared p;
    p.s = pd_active(o);
    ASSERT_TRUE(p.s);
    rg::Scene& s = *p.s;
    seqnum_t const n = s.next_in();
    seqnum_t at = n;
    seqnum_t keep = n;
    switch (c) {
        case S52::too_low_on:
        case S52::too_low_off:
            (void)s.feed(pf(s, "0", n, ""));
            ASSERT_EQ(s.next_in(), n + 1) << "setup";
            keep = n + 1;
            at = n;
            break;
        case S52::too_high_mark:
        case S52::too_high_zero_bound:
        case S52::too_high_mark_pending: {
            rg::Gap const g = prec_gap(s);
            ASSERT_NE(g.n, 0U);
            keep = g.n;
            at = g.n + rg::kGapWidth + 1;
            if (c == S52::too_high_mark_pending) {
                (void)s.feed(pf(s, "5", at, ""));
                ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), kMarkPending)
                    << "setup: no pending mark";
                at += 1;
            }
            break;
        }
        case S52::overflow: {
            auto& mgr = session_test_access::seqnum_mgr(*s.session);
            fixpp::session::seqnum_manager_test_access::set_counters(
                mgr, fixpp::session::seqnum_max, mgr.next_outbound_unsafe());
            at = fixpp::session::seqnum_max;
            break;
        }
        case S52::gap_deadline_above: {
            rg::Gap const g = prec_gap(s);
            ASSERT_NE(g.n, 0U);
            ASSERT_TRUE(past_gap_deadline(s, g));
            keep = g.n;
            at = g.n + rg::kGapWidth + 2;
            break;
        }
        case S52::knob_off_above:
            at = n + 5;
            break;
    }
    int const phase_before = session_test_access::peer_logout_phase(*s.session);
    std::size_t const fa = counter(s).from_admin_types.size();
    auto const mark = s.sent.size();
    auto const r = s.feed(pd_frame(prec_version(), "5", at, std::string{kBad52}, s.sending_time()));
    if (c == S52::overflow) {
        ASSERT_FALSE(r.has_value()) << "on_inbound_frame returned success";
        EXPECT_EQ(r.error(), fixpp::core::error::store_seqnum_overflow);
        EXPECT_EQ(s.sent.size(), mark) << "the frame drew " << s.written(mark);
        EXPECT_EQ(s.state(), fsm_state::Disconnected);
        return;
    }
    if (c == S52::gap_deadline_above) {
        // Arm C's receipt sub-arm with the deadline's Logout (contract C-9a pair S4): one Logout
        // with a Text, no wait.
        EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
        EXPECT_EQ(s.sent.size() - mark, 1U) << "the frame drew " << s.written(mark);
        auto const logouts = s.of_type("5", mark);
        EXPECT_EQ(logouts.size(), 1U) << "the frame drew " << s.written(mark);
        if (!logouts.empty()) {
            EXPECT_FALSE(rg::field(logouts.front(), 58).empty());
        }
        EXPECT_EQ(s.count("3", mark), 0U) << "a Reject: " << s.written(mark);
        EXPECT_EQ(counter(s).from_admin_types.size(), fa) << "fromAdmin reached";
        EXPECT_EQ(s.state(), fsm_state::Disconnected);
        EXPECT_EQ(s.next_in(), 1U) << "the receipt sub-arm's reset under the knob";
        return;
    }
    EXPECT_TRUE(r.has_value());
    EXPECT_TRUE(only_reject(s, mark, std::to_string(at), 52, "5", 6, {}));
    EXPECT_EQ(s.next_in(), keep) << "NextNumIn (kept off NextNumIn)";
    EXPECT_EQ(counter(s).from_admin_types.size(), fa) << "fromAdmin reached";
    EXPECT_EQ(session_test_access::peer_logout_phase(*s.session), phase_before)
        << "the too-high Logout's mark moved";
    EXPECT_EQ(s.state(), fsm_state::Active);
}

INSTANTIATE_TEST_SUITE_P(Pairs, Refusal108PrecedencePossDup52,
                         ::testing::Values(S52::too_low_on, S52::too_low_off, S52::too_high_mark,
                                           S52::too_high_zero_bound, S52::too_high_mark_pending,
                                           S52::overflow, S52::gap_deadline_above,
                                           S52::knob_off_above),
                         s52_name);

// ── Phases 12a to 12d: no Reject once fixpp's own Logout is on the wire (FR-025; contract C-3.7,
// C-9a dimension (b); data-model E-15; spec D-15, D-23) ─────────────────────────────────────────
//
// The windows (C-9a recipe step 5(b); re-derive them with
// git grep -n 'logout_in_flight_ = true' -- src/session):
//   B1   a wait armed from Active: a Heartbeat with a SendingTime outside the bound draws Reject 10
//        and the R-2 Logout first;
//   B2   the liveness give-up's Logout held in its store call;
//   B3   close(graceful)'s phase-1 Logout held in its store call;
//   B3LogonReceived  B3 with the session in LogonReceived;
//   Post timing (ii): the frame first, its own consume persist held, close(graceful) begun and its
//        Logout written there, then the persist's release.
// The rig is the precedence rig (FIX.4.2) over a GateStore: a hold there is a timer, so feed() and
// pass() work while a store call is held. reset_on_logout is on in every cell, so a processed
// Logout would show as a reset.

namespace {

enum class Window : std::uint8_t { b1, b2, b3, b3_logon_received, post };
constexpr unsigned kB1 = 1U;
constexpr unsigned kB2 = 2U;
constexpr unsigned kB3 = 4U;
constexpr unsigned kPost = 8U;
constexpr unsigned kB3LogonReceived = 16U;
constexpr unsigned kValidating = 1U;
constexpr unsigned kNonValidating = 2U;
constexpr unsigned kBothKinds = kValidating | kNonValidating;

const char* window_name(Window w) {
    switch (w) {
        case Window::b1:
            return "B1";
        case Window::b2:
            return "B2";
        case Window::b3:
            return "B3";
        case Window::b3_logon_received:
            return "B3LogonReceived";
        case Window::post:
            return "B3Post";
    }
    return "?";
}

// logout_disconnect_timeout_ms of these sessions: B1's wait on the mock clock, and close()'s grace
// in real time, which must outlast every pump a close cell makes before it reads (kWindowPump).
constexpr std::uint32_t kWindowBoundMs = 10'000;
constexpr std::chrono::milliseconds kWindowPump{kWindowBoundMs / 5};

// SessionConfig::test_request_threshold of a row that opens a gap with no TestRequest of its own.
constexpr std::chrono::milliseconds kGapThreshold{std::chrono::seconds{20}};
static_assert(2 * kGapThreshold < rg::kGapBound);

// What a row's session needs before its window opens.
enum class WSetup : std::uint8_t {
    none,
    tr_pending,      // a TestRequest pending
    gap,             // a resend outstanding
    gap_tr_pending,  // both
    knob_off,        // sequence validation off
    knob_off_tr_pending,
    gap_past_deadline  // a resend outstanding past its bound
};

// The window's session. A cell that ends early leaves its holds to the destructor, which releases
// them before the Scene's own teardown.
struct WindowScene {
    std::shared_ptr<t105::gate_store_state> st = std::make_shared<t105::gate_store_state>();
    std::unique_ptr<rg::Scene> s;
    std::string pending_id;
    fixpp::core::steady_time_point gap_at{};  // when the resend was asked for
    std::optional<std::future<fixpp::core::expected_t<void>>> close_fut;

    WindowScene(bool validating, bool check_comp_id, WSetup setup, bool logon_received = false,
                bool with_app = true)
        : setup_{setup} {
        AbsentOpts const o{
            .validating = validating,
            .check_comp_id = check_comp_id,
            .app = with_app ? std::make_shared<FromAdminCounter>() : nullptr,
            .seq_validation = setup != WSetup::knob_off && setup != WSetup::knob_off_tr_pending,
            .logout_timeout_ms = kWindowBoundMs,
            .reset_on_logout = true,
            .store = std::make_shared<t105::GateStoreFactory>(st),
            // The frame that opens a gap restarts the liveness loop's count, and the give-up comes
            // two thresholds after it: kept short of the gap's bound (kGapBound).
            .test_request_threshold =
                setup == WSetup::gap ? kGapThreshold : std::chrono::milliseconds{rg::kHeartBtInt}};
        s = logon_received ? absent_logon_received(o) : absent_active(o);
    }
    WindowScene(WindowScene const&) = delete;
    WindowScene& operator=(WindowScene const&) = delete;
    ~WindowScene() {
        st->hold_when = nullptr;
        st->release_all();
    }

    // The Application of an Active session that has one (absent_logon_received has its own).
    [[nodiscard]] FromAdminCounter& app() const { return static_cast<FromAdminCounter&>(*s->app); }
    [[nodiscard]] seqnum_t store_in() const {
        return gate_next(*st, fixpp::session::direction_t::inbound);
    }

    // The row's setup. In B2 the window is itself a TestRequest left unanswered, so one is pending
    // before the gap opens (tasks.md T118's W9 row at 10hb), and the gap's bound is not due when
    // the give-up comes; the cell reads that before its frame.
    [[nodiscard]] bool prepare(Window w) {
        bool const tr = setup_ == WSetup::tr_pending || setup_ == WSetup::gap_tr_pending ||
                        setup_ == WSetup::knob_off_tr_pending || w == Window::b2;
        if (tr) {
            pending_id = pending_test_request(*s);
            if (pending_id.empty()) return false;
        }
        if (setup_ == WSetup::gap || setup_ == WSetup::gap_tr_pending) {
            // A TestRequest above NextNumIn: a Heartbeat would answer the pending TestRequest.
            auto const before = s->sent.size();
            (void)s->feed(pf(*s, "1", s->next_in() + rg::kGapWidth, "112=PEER\x01"));
            gap_at = s->mock->steady_now();
            if (s->count("2", before) != 1U || !s->resend_outstanding()) {
                ADD_FAILURE() << "setup: no gap opened; the session wrote " << s->written(before);
                return false;
            }
        }
        if (setup_ == WSetup::gap_past_deadline) {
            gap_at = s->mock->steady_now();
            rg::Gap const g = prec_gap(*s);
            return g.n != 0U && past_gap_deadline(*s, g);
        }
        return true;
    }

    void spawn_close(fixpp::session::close_mode mode) {
        close_fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s->session, s->ioc),
                                   s->session->close(mode), asio::use_future);
    }
    // The Logout owner is taken before the Logout's store call, with or without an Application.
    void hold_logout_store() {
        st->hold_when = [this](store_call k, seqnum_t) {
            return k == store_call::store_outbound &&
                   session_test_access::logout_in_flight(*s->session);
        };
    }

    // Opens B1, B2 or B3; Post opens inside the frame's own persist (deliver_post).
    [[nodiscard]] bool open(Window w) {
        auto const mark = s->sent.size();
        switch (w) {
            case Window::b1:
                (void)s->feed(pframe(prec_version(), "0", std::to_string(s->next_in()), "",
                                     s->sending_time(kStale)));
                if (s->count("3", mark) != 1U || s->count("5", mark) != 1U ||
                    s->state() != fsm_state::Active) {
                    ADD_FAILURE() << "setup: no R-2 wait: " << s->written(mark);
                    return false;
                }
                return true;
            case Window::b2:
                hold_logout_store();
                // Staging (ci/mock-clock-staging-sweep.sh): KIND D, the give-up instant is computed
                // from a stored anchor (the TestRequest's write); the loop steps until the hold is
                // read, and its cap leaves the check below to fail.
                for (int i = 0; i < 60 && st->parked == 0U; ++i) s->pass(std::chrono::seconds{1});
                break;
            case Window::b3:
            case Window::b3_logon_received:
                hold_logout_store();
                spawn_close(fixpp::session::close_mode::graceful);
                (void)s->pump_until([this] { return st->parked == 1U; }, kWindowPump);
                break;
            case Window::post:
                return true;
        }
        st->hold_when = nullptr;
        if (st->parked != 1U) {
            ADD_FAILURE() << "setup: the window's Logout was not held: " << s->written(mark);
            return false;
        }
        return true;
    }

    // Timing (ii): the frame's delivery with its consume persist held, close(graceful) begun
    // there, the release once its Logout is written. False when that window never opened.
    [[nodiscard]] bool deliver_post(std::vector<std::byte> frame) {
        st->hold_when = [](store_call k, seqnum_t) { return k == store_call::increment_inbound; };
        auto fut = s->feed_spawn(std::move(frame));
        bool const held = s->pump_until([this] { return st->parked == 1U; }, kWindowPump);
        st->hold_when = nullptr;
        if (held) {
            spawn_close(fixpp::session::close_mode::graceful);
            (void)s->pump_until([this] { return s->state() == fsm_state::LogoutSent; },
                                kWindowPump);
        }
        bool const logout_sent = s->state() == fsm_state::LogoutSent;
        st->release_all();
        bool const done = s->pump_until([&] { return rg::Scene::ready(fut); }, kWindowPump);
        EXPECT_TRUE(held) << "setup: the frame's own persist was not held";
        EXPECT_TRUE(!held || logout_sent) << "setup: close()'s Logout was not written";
        EXPECT_TRUE(done) << "the frame's delivery did not return";
        return held && logout_sent;
    }

    // The window's own ending, after the readings: B1's wait runs to its bound; B2's Logout goes
    // out and ends the session; B3's goes out, the peer's Logout confirms it and close() returns.
    void expect_own_ending(Window w, std::size_t mark) {
        if (w == Window::b1) {
            fixpp::test_support::expect_r2_wait(s->read_r2_wait(), "B1's wait");
            return;
        }
        st->release_all();
        if (w == Window::b2) {
            s->drain();
            EXPECT_EQ(s->count("5", mark), 1U) << "the give-up's Logout: " << s->written(mark);
            EXPECT_EQ(s->state(), fsm_state::Disconnected) << "the give-up's ending";
            return;
        }
        (void)s->pump_until(
            [this] {
                return s->state() == fsm_state::LogoutSent || s->state() == fsm_state::Disconnected;
            },
            kWindowPump);
        EXPECT_EQ(s->state(), fsm_state::LogoutSent) << "close()'s ending";
        EXPECT_EQ(s->count("5", mark), 1U) << "close()'s Logout: " << s->written(mark);
        if (s->state() == fsm_state::LogoutSent) (void)s->feed(s->logout(s->next_in()));
        EXPECT_TRUE(close_fut &&
                    s->pump_until([this] { return rg::Scene::ready(*close_fut); }, kWindowPump))
            << "close() did not return";
        EXPECT_EQ(s->state(), fsm_state::Disconnected);
    }

private:
    WSetup setup_;
};

using WFrame = std::vector<std::byte> (*)(rg::Scene const&, seqnum_t at);

// ── T112 to T115a: E-15's sites ──
struct Site {
    const char* name;
    bool validating;
    WFrame make;  // at NextNumIn
    // Guard (3)'s site: the refusal's ending (spec D-23).
    bool ends = false;
    // fromAdmin rejects frames of this MsgType (none when empty).
    std::string_view veto_type = {};
    bool with_app = true;
    // The site suspends before its Reject (the Reset-mode veto does not, E-15).
    bool suspends = true;
    // In B1 step 8 takes a Logout first.
    bool in_b1 = true;
    // The frame's number is kept: it is absorbed before its sequence step.
    bool kept = false;
};
const Site kSites[] = {
    // The validate gate (5a): BeginSeqNo(7), an Int field, empty.
    {"GateEmptyInt", true,
     [](rg::Scene const& s, seqnum_t at) {
         return pf(s, "2", at,
                   "7=\x01"
                   "16=0\x01");
     }},
    // Row 3, refuse_active_frame_: a second, different MsgType(35) past the header.
    {"TwoMsgTypes", true,
     [](rg::Scene const& s, seqnum_t at) {
         return pf(s, "0", at,
                   "112=TR\x01"
                   "35=1\x01");
     }},
    // 5b: an empty value on a session without a validator.
    {"EmptyValueNonValidating", false,
     [](rg::Scene const& s, seqnum_t at) { return pf(s, "0", at, kEmpty); }},
    // 5c: an absent TargetCompID(56).
    {"Absent56", false,
     [](rg::Scene const& s, seqnum_t at) {
         return absent_frame("0", std::to_string(at), "", s.sending_time(), AbsentTag::target);
     }},
    // Guard (3): a SendingTime outside the bound on a Heartbeat, and on an inbound Reject.
    {"Stale52", false,
     [](rg::Scene const& s, seqnum_t at) {
         return pframe(prec_version(), "0", std::to_string(at), "", s.sending_time(kStale));
     },
     /*ends=*/true},
    {"InboundRejectStale52", false,
     [](rg::Scene const& s, seqnum_t at) { return rj_frame(s, at, "45=1\x01", kStale); }},
    // The admin veto (on_inbound_active_from_admin_failed_): a TestRequest's, an inbound Reject's.
    {.name = "VetoTestRequest",
     .validating = false,
     .make = [](rg::Scene const& s, seqnum_t at) { return pf(s, "1", at, "112=TR\x01"); },
     .veto_type = "1"},
    {.name = "VetoInboundReject",
     .validating = false,
     .make = [](rg::Scene const& s, seqnum_t at) { return rj_frame(s, at, "45=1\x01"); },
     .veto_type = "3"},
    // The Reset-mode veto, and the GapFill's.
    {.name = "VetoSequenceReset",
     .validating = false,
     .make = [](rg::Scene const& s,
                seqnum_t at) { return pf(s, "4", at, "36=" + std::to_string(at + 5) + "\x01"); },
     .veto_type = "4",
     .suspends = false},
    {.name = "VetoGapFill",
     .validating = false,
     .make =
         [](rg::Scene const& s, seqnum_t at) {
             return pf(s, "4", at,
                       "123=Y\x01"
                       "36=" +
                           std::to_string(at + 5) + "\x01");
         },
     .veto_type = "4"},
    // The unsupported arm, no Application: an undefined MsgType and a defined one.
    {.name = "UnsupportedUndefined",
     .validating = false,
     .make = [](rg::Scene const& s, seqnum_t at) { return pf(s, "ZZ", at, ""); },
     .with_app = false},
    {.name = "UnsupportedDefined",
     .validating = false,
     .make = [](rg::Scene const& s, seqnum_t at) { return pf(s, "D", at, "11=ORD1\x01"); },
     .with_app = false},
    // Row 24b's Logon. 109 (FR-008, FR-013): its Logout is absorbed in each window; it makes no
    // inbound persist, so there is none to hold for a TerminalClose.
    {.name = "DupLogonNoApplication",
     .validating = false,
     .make =
         [](rg::Scene const& s, seqnum_t at) {
             return pf(s, "A", at,
                       "98=0\x01"
                       "108=30\x01");
         },
     .with_app = false,
     .suspends = false,
     .kept = true},
    // Stage 1: an OrigSendingTime(122) that is not a time, and an empty one on a Logout.
    {.name = "PossDupMalformed122",
     .validating = false,
     .make =
         [](rg::Scene const& s, seqnum_t at) {
             return pd_frame(prec_version(), "0", at, s.sending_time(), "NOT-A-TIME");
         }},
    {.name = "PossDupLogoutEmpty122",
     .validating = false,
     .make = [](rg::Scene const& s,
                seqnum_t at) { return pd_frame(prec_version(), "5", at, s.sending_time(), ""); },
     .in_b1 = false},
};
enum class SiteWindow : std::uint8_t {
    b1,
    b2,
    b3,
    b3_logon_received,
    reject_store,
    terminal_close
};
struct SiteCell {
    Site site;
    SiteWindow window;
};
std::string site_cell_name(::testing::TestParamInfo<SiteCell> const& i) {
    std::string out = i.param.site.name;
    switch (i.param.window) {
        case SiteWindow::b1:
            return out + "_B1";
        case SiteWindow::b2:
            return out + "_B2";
        case SiteWindow::b3:
            return out + "_B3";
        case SiteWindow::b3_logon_received:
            return out + "_B3LogonReceived";
        case SiteWindow::reject_store:
            return out + "_CloseDuringRejectStore";
        case SiteWindow::terminal_close:
            return out + "_TerminalClose";
    }
    return out;
}
void PrintTo(SiteCell const& c, std::ostream* os) {
    *os << site_cell_name(::testing::TestParamInfo<SiteCell>{c, 0});
}
std::vector<SiteCell> site_cells() {
    std::vector<SiteCell> out;
    for (Site const& site : kSites) {
        if (site.in_b1) out.push_back({site, SiteWindow::b1});
        for (auto w : {SiteWindow::b2, SiteWindow::b3}) out.push_back({site, w});
        if (site.suspends) out.push_back({site, SiteWindow::terminal_close});
        if (site.ends) {
            out.push_back({site, SiteWindow::b3_logon_received});
            out.push_back({site, SiteWindow::reject_store});
        }
    }
    return out;
}
class Refusal108OwnLogoutOnWire : public ::testing::TestWithParam<SiteCell> {};

}  // namespace

// tasks.md T112 and T114 (contract C-3.7, its C-9 row; teeth M-25): each of E-15's sites, its frame
// at NextNumIn. B1, B2, B3: while the window's Logout is held (B1: before the wait's bound) no
// Reject and no BusinessMessageReject reaches the store or the transport. The session's state,
// NextNumIn and the window's own ending are the W pairs' below, so that the controls assert only
// what the base and the head share. [RED-first] GateEmptyInt and TwoMsgTypes (base: the Reject is
// written); [control] EmptyValueNonValidating and Absent56 (base: nothing written there).
// TerminalClose [RED-first at the code before the read; teeth M-56's arm for the site] (tasks.md
// T096d): the site's own persist held, close(terminal) begun, the hold released inside onLogout,
// the edge on which the close records Disconnected, so the site resumes after it: nothing is
// written and no outbound number is assigned. tasks.md T113 (spec D-23; teeth M-25, M-42): Guard
// (3)'s site. [RED-first] Stale52 (base: Reject 10), which also asserts no Disconnected at the
// frame, and runs in LogonReceived (B3) too; [control] InboundRejectStale52 (base: 35=3 exempt).
// CloseDuringRejectStore [RED-first]: Reject 10 numbered and its store call held, close(graceful)'s
// Logout store call held behind it, both released in order: the Reject, then the Logout, and the
// site's ending is not called (base: it records Disconnected at the frame). tasks.md T112a, T113a
// and T115 (teeth M-25): the veto sites and the unsupported arm. [RED-first] VetoTestRequest,
// VetoSequenceReset, UnsupportedUndefined and UnsupportedDefined (base: Reject 3); [control]
// VetoInboundReject and VetoGapFill (base: no fromAdmin for those frames). With no Application no
// onLogout runs, so TerminalClose queues the release behind close(terminal)'s first step: that step
// records Disconnected before it can suspend, and the site resumes next. tasks.md T115a (teeth
// M-25): stage 1. [RED-first] PossDupMalformed122 and PossDupLogoutEmpty122 (base: Reject 1; B1 not
// run for the Logout, which step 8 takes first on the base and here).
TEST_P(Refusal108OwnLogoutOnWire, OwnLogoutOnWire_NoReject) {
    SiteCell const& c = GetParam();
    WindowScene w{c.site.validating, /*check_comp_id=*/true, WSetup::none,
                  c.window == SiteWindow::b3_logon_received, c.site.with_app};
    ASSERT_TRUE(w.s) << "setup";
    rg::Scene& s = *w.s;
    if (!c.site.veto_type.empty()) w.app().veto_type = c.site.veto_type;
    if (c.window == SiteWindow::terminal_close) {
        w.st->hold_when = [](store_call k, seqnum_t) { return k == store_call::increment_inbound; };
        bool released_on_logout = false;
        if (c.site.with_app) {
            w.app().on_logout = [&] {
                released_on_logout = true;
                w.st->release_all();
            };
        }
        auto const mark = s.sent.size();
        auto const calls = w.st->calls.size();
        seqnum_t const n = s.next_in();
        auto const out = session_test_access::seqnum_mgr(*s.session).next_outbound_unsafe();
        auto fut = s.feed_spawn(c.site.make(s, n));
        bool const held = s.pump_until([&] { return w.st->parked == 1U; }, kWindowPump);
        w.st->hold_when = nullptr;
        w.spawn_close(fixpp::session::close_mode::terminal);
        if (!c.site.with_app) w.st->release_all();
        bool const closed =
            s.pump_until([&] { return rg::Scene::ready(*w.close_fut); }, kWindowPump);
        bool const done = s.pump_until([&] { return rg::Scene::ready(fut); }, kWindowPump);
        if (c.site.with_app) w.app().on_logout = nullptr;
        EXPECT_TRUE(held) << "setup: the site's own persist was not held";
        EXPECT_EQ(released_on_logout, c.site.with_app)
            << "setup: the hold was not released on the Disconnected edge";
        EXPECT_TRUE(closed) << "close() did not return";
        EXPECT_TRUE(done) << "the frame's delivery did not return";
        EXPECT_EQ(s.sent.size(), mark) << "written after the terminal close: " << s.written(mark);
        EXPECT_EQ(gate_calls(*w.st, store_call::store_outbound, calls), 0U)
            << "an outbound store call";
        EXPECT_EQ(session_test_access::seqnum_mgr(*s.session).next_outbound_unsafe(), out)
            << "an outbound number assigned after the terminal close";
        EXPECT_EQ(s.next_in(), n + 1) << "the consume stands";
        EXPECT_EQ(s.state(), fsm_state::Disconnected);
        return;
    }
    if (c.window == SiteWindow::reject_store) {
        auto const mark = s.sent.size();
        w.st->hold_when = [](store_call k, seqnum_t) { return k == store_call::store_outbound; };
        auto fut = s.feed_spawn(c.site.make(s, s.next_in()));
        bool const reject_held = s.pump_until([&] { return w.st->parked == 1U; }, kWindowPump);
        w.spawn_close(fixpp::session::close_mode::graceful);
        bool const logout_held = s.pump_until([&] { return w.st->parked == 2U; }, kWindowPump);
        w.st->hold_when = nullptr;
        w.st->release_all();
        bool const done = s.pump_until([&] { return rg::Scene::ready(fut); }, kWindowPump);
        EXPECT_TRUE(reject_held) << "setup: the Reject's store call was not held";
        EXPECT_TRUE(logout_held) << "setup: close()'s Logout did not reach its store call";
        EXPECT_TRUE(done) << "the frame's delivery did not return";
        EXPECT_NE(s.state(), fsm_state::Disconnected) << "Disconnected at the frame";
        w.expect_own_ending(Window::b3, mark);
        EXPECT_EQ(types_since(s, mark), "3;5;") << "the transport read " << s.written(mark);
        return;
    }
    Window const win = c.window == SiteWindow::b1   ? Window::b1
                       : c.window == SiteWindow::b2 ? Window::b2
                       : c.window == SiteWindow::b3 ? Window::b3
                                                    : Window::b3_logon_received;
    ASSERT_TRUE(w.prepare(win));
    ASSERT_TRUE(w.open(win));
    auto const mark = s.sent.size();
    auto const calls = w.st->calls.size();
    seqnum_t const n = s.next_in();
    (void)s.feed(c.site.make(s, n));
    if (c.site.kept) {
        EXPECT_EQ(s.next_in(), n) << "NextNumIn";
        EXPECT_NE(s.state(), fsm_state::Disconnected) << "Disconnected at the frame";
    }
    EXPECT_EQ(s.count("3", mark) + s.count("j", mark), 0U)
        << "a Reject on the transport: " << s.written(mark);
    EXPECT_EQ(gate_calls(*w.st, store_call::store_outbound, calls), 0U)
        << "a frame reached the store while the window's Logout was held";
    if (c.site.ends) {
        EXPECT_NE(s.state(), fsm_state::Disconnected) << "Disconnected at the frame";
    }
}

INSTANTIATE_TEST_SUITE_P(Sites, Refusal108OwnLogoutOnWire, ::testing::ValuesIn(site_cells()),
                         site_cell_name);

// [pin] tasks.md T112 (data-model E-15; contract C-9; teeth M-32): a validating session's empty Int
// field draws a Reject whose store call is held; close(graceful) begins there and its Logout's
// store call is held behind it. Released in the order they were made, as a store keeps it: the
// Reject's MsgSeqNum is the one below the Logout's, and the Reject reaches the transport first.
TEST(Refusal108, RejectNumberedBeforeLogout_CloseDuringStore) {
    WindowScene w{/*validating=*/true, /*check_comp_id=*/true, WSetup::none};
    ASSERT_TRUE(w.s) << "setup";
    rg::Scene& s = *w.s;
    auto const mark = s.sent.size();
    w.st->hold_when = [](store_call k, seqnum_t) { return k == store_call::store_outbound; };
    auto fut = s.feed_spawn(kSites[0].make(s, s.next_in()));
    bool const reject_held = s.pump_until([&] { return w.st->parked == 1U; }, kWindowPump);
    w.spawn_close(fixpp::session::close_mode::graceful);
    bool const logout_held = s.pump_until([&] { return w.st->parked == 2U; }, kWindowPump);
    std::size_t const while_held = s.sent.size() - mark;
    w.st->hold_when = nullptr;
    w.st->release_all();
    bool const done = s.pump_until([&] { return rg::Scene::ready(fut); }, kWindowPump);
    (void)s.pump_until([&] { return s.state() == fsm_state::LogoutSent; }, kWindowPump);
    EXPECT_TRUE(reject_held) << "setup: the Reject's store call was not held";
    EXPECT_TRUE(logout_held) << "setup: close()'s Logout did not reach its store call";
    EXPECT_EQ(while_held, 0U) << "written while both were held: " << s.written(mark);
    EXPECT_TRUE(done) << "the frame's delivery did not return";
    EXPECT_EQ(types_since(s, mark), "3;5;") << "the transport read " << s.written(mark);
    if (s.sent.size() - mark == 2U) {
        EXPECT_EQ(std::stoul(rg::field(s.sent[mark], 34)) + 1U,
                  std::stoul(rg::field(s.sent[mark + 1], 34)))
            << s.written(mark);
    }
    w.expect_own_ending(Window::b3, mark);
}

// ── T116 to T119: the W pairs ──

namespace {

struct WRow {
    const char* pair;  // the pair's witness name in contract C-9a
    const char* row;   // the instance within the pair, empty when it has one
    WSetup setup;
    const char* type;
    ASeq seq;
    bool check_comp_id;
    unsigned kinds;
    unsigned windows;
    WFrame make;
};

std::vector<std::byte> absent56(rg::Scene const& s, std::string_view type, seqnum_t at,
                                std::string_view extra = {}, std::chrono::seconds offset = {}) {
    return absent_frame(type, std::to_string(at), extra, s.sending_time(offset), AbsentTag::target);
}
// 43=Y with a 122 later than the frame's 52.
std::string later_122(rg::Scene const& s) {
    return "43=Y\x01"
           "122=" +
           s.sending_time(std::chrono::seconds{10}) + "\x01";
}

// W10's frame: a PossDup Logout with a parseable 122 and SendingTime(52) as given.
std::vector<std::byte> pd_logout_52(rg::Scene const& s, seqnum_t at,
                                    std::optional<std::string> const& f52) {
    return pd_frame(prec_version(), "5", at, f52, s.sending_time());
}
std::vector<std::byte> pd_logout_absent_52(rg::Scene const& s, seqnum_t at) {
    return pd_logout_52(s, at, std::nullopt);
}
std::vector<std::byte> pd_logout_empty_52(rg::Scene const& s, seqnum_t at) {
    return pd_logout_52(s, at, std::string{});
}
std::vector<std::byte> pd_logout_bad_52(rg::Scene const& s, seqnum_t at) {
    return pd_logout_52(s, at, std::string{kBad52});
}

const WRow kWRows[] = {
    // W1: 5a, 5b × 7 and 5b × 5c.
    {"EmptyValueWrongCompId", "Wrong56", WSetup::none, "0", ASeq::at_n, true, kBothKinds,
     kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) {
         return pframe(prec_version(), "0", std::to_string(at), kEmpty, s.sending_time(), "OTHER");
     }},
    {"EmptyValueWrongCompId", "Absent56", WSetup::none, "0", ASeq::at_n, true, kNonValidating,
     kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "0", at, kEmpty); }},
    // W3: 5a, 5b × 10b1m, 10fm (a resend outstanding; sequence validation off), 16am.
    {"MismatchedTestReqId", "TooHigh", WSetup::tr_pending, "0", ASeq::above, true, kBothKinds, kB3,
     [](rg::Scene const& s, seqnum_t at) {
         return pf(s, "0", at, "112=XYZ\x01" + std::string{kEmpty});
     }},
    {"MismatchedTestReqId", "ResendOutstanding", WSetup::gap_tr_pending, "0", ASeq::above, true,
     kBothKinds, kB3,
     [](rg::Scene const& s, seqnum_t at) {
         return pf(s, "0", at, "112=XYZ\x01" + std::string{kEmpty});
     }},
    {"MismatchedTestReqId", "KnobOff", WSetup::knob_off_tr_pending, "0", ASeq::above, true,
     kBothKinds, kB3,
     [](rg::Scene const& s, seqnum_t at) {
         return pf(s, "0", at, "112=XYZ\x01" + std::string{kEmpty});
     }},
    {"MismatchedTestReqId", "InSequence", WSetup::tr_pending, "0", ASeq::at_n, true, kBothKinds,
     kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) {
         return pf(s, "0", at, "112=XYZ\x01" + std::string{kEmpty});
     }},
    // W4: 5a, 5b × 6.
    {"EmptyValueStaleSendingTime", "Stale52", WSetup::none, "0", ASeq::at_n, true, kBothKinds,
     kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) {
         return pframe(prec_version(), "0", std::to_string(at), kEmpty, s.sending_time(kStale));
     }},
    {"EmptyValueStaleSendingTime", "Empty52", WSetup::none, "0", ASeq::at_n, true, kBothKinds,
     kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const&, seqnum_t at) {
         return pframe(prec_version(), "0", std::to_string(at), "", "");
     }},
    // W5: 5a, 5b × 10a.
    {"EmptyValueMsgSeqNumZero", "", WSetup::none, "0", ASeq::zero, true, kBothKinds, kB3,
     [](rg::Scene const& s, seqnum_t at) { return pf(s, "0", at, kEmpty); }},
    // W6: 5a, 5b × 10c2.
    {"EmptyValuePossDupOrigSendingTimeLater", "", WSetup::none, "0", ASeq::at_n, true, kBothKinds,
     kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) {
         return pf(s, "0", at, later_122(s) + std::string{kEmpty});
     }},
    // W7: 5a, 5b × 10p.
    {"EmptyValueTooLow", "", WSetup::none, "0", ASeq::below, true, kBothKinds, kB3,
     [](rg::Scene const& s, seqnum_t at) { return pf(s, "0", at, kEmpty); }},

    // W8: 5c, check_comp_id on. A Logout row runs on a validating session too (5a exempts 35=5).
    {"AbsentCompIdCheckOn", "Heartbeat", WSetup::none, "0", ASeq::at_n, true, kNonValidating,
     kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "0", at); }},
    {"AbsentCompIdCheckOn", "HeartbeatAbove", WSetup::none, "0", ASeq::above, true, kNonValidating,
     kB3, [](rg::Scene const& s, seqnum_t at) { return absent56(s, "0", at); }},
    {"AbsentCompIdCheckOn", "GapFill", WSetup::none, "4", ASeq::at_n, true, kNonValidating, kB3,
     [](rg::Scene const& s, seqnum_t at) {
         return absent56(s, "4", at,
                         "123=Y\x01"
                         "36=" +
                             std::to_string(at + 5) + "\x01");
     }},
    {"AbsentCompIdCheckOn", "Logout", WSetup::none, "5", ASeq::at_n, true, kBothKinds,
     kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "5", at); }},

    // W9: 5c, check_comp_id off; one row per C-9a cell marked "W: W9", by its leaf.
    {"AbsentCompIdCheckOff", "SendingTime", WSetup::none, "0", ASeq::at_n, false, kNonValidating,
     kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "0", at, {}, kStale); }},
    {"AbsentCompIdCheckOff", "EndingResponse", WSetup::none, "5", ASeq::at_n, false, kBothKinds, kB1,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "5", at); }},
    {"AbsentCompIdCheckOff", "MsgSeqNumZero", WSetup::none, "0", ASeq::zero, false, kNonValidating,
     kB3, [](rg::Scene const& s, seqnum_t at) { return absent56(s, "0", at); }},
    {"AbsentCompIdCheckOff", "TooHighHeartbeatMismatchedTestReqId", WSetup::tr_pending, "0",
     ASeq::above, false, kNonValidating, kB3,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "0", at, "112=XYZ\x01"); }},
    {"AbsentCompIdCheckOff", "TooHighLogoutAcknowledgedAtOnce", WSetup::none, "5", ASeq::above, false,
     kBothKinds, kB2 | kB3, [](rg::Scene const& s, seqnum_t at) { return absent56(s, "5", at); }},
    {"AbsentCompIdCheckOff", "PossDupOrigSendingTimeLater", WSetup::none, "0", ASeq::at_n, false,
     kNonValidating, kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "0", at, later_122(s)); }},
    {"AbsentCompIdCheckOff", "HeartbeatMismatchedTestReqIdResendOutstanding", WSetup::gap_tr_pending,
     "0", ASeq::above, false, kNonValidating, kB3,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "0", at, "112=XYZ\x01"); }},
    {"AbsentCompIdCheckOff", "LogoutAboveResendOutstanding", WSetup::gap, "5", ASeq::above, false,
     kBothKinds, kB2 | kB3, [](rg::Scene const& s, seqnum_t at) { return absent56(s, "5", at); }},
    {"AbsentCompIdCheckOff", "KnobOffPossDupLogout", WSetup::knob_off, "5", ASeq::above, false,
     kBothKinds, kB2 | kB3,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "5", at, poss_dup(s)); }},
    {"AbsentCompIdCheckOff", "KnobOffLogout", WSetup::knob_off, "5", ASeq::above, false, kBothKinds,
     kB2 | kB3, [](rg::Scene const& s, seqnum_t at) { return absent56(s, "5", at); }},
    {"AbsentCompIdCheckOff", "TooLowLogout", WSetup::none, "5", ASeq::below, false, kBothKinds, kB3,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "5", at); }},
    {"AbsentCompIdCheckOff", "TooLow", WSetup::none, "0", ASeq::below, false, kNonValidating, kB3,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "0", at); }},
    {"AbsentCompIdCheckOff", "Logout", WSetup::none, "5", ASeq::at_n, false, kBothKinds,
     kB2 | kB3 | kPost, [](rg::Scene const& s, seqnum_t at) { return absent56(s, "5", at); }},
    {"AbsentCompIdCheckOff", "HeartbeatMismatchedTestReqId", WSetup::tr_pending, "0", ASeq::at_n,
     false, kNonValidating, kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) { return absent56(s, "0", at, "112=XYZ\x01"); }},

    // W2, W11 to W14: 6 × 7, 10a, 10c2, 10p, 10e1 and 10c1d (Guard (3)'s site, Phase 12b).
    {"StaleSendingTimeWrongCompId", "", WSetup::none, "0", ASeq::at_n, true, kBothKinds,
     kB1 | kB2 | kB3 | kB3LogonReceived | kPost,
     [](rg::Scene const& s, seqnum_t at) {
         return pframe(prec_version(), "0", std::to_string(at), "", s.sending_time(kStale),
                       "OTHER");
     }},
    {"InboundRejectStale52MsgSeqNumZero", "", WSetup::none, "3", ASeq::zero, true, kBothKinds, kB3,
     [](rg::Scene const& s, seqnum_t at) { return rj_frame(s, at, "45=1\x01", kStale); }},
    {"InboundRejectStale52PossDupArmD", "", WSetup::none, "3", ASeq::at_n, true, kBothKinds,
     kB1 | kB2 | kB3 | kPost,
     [](rg::Scene const& s, seqnum_t at) {
         return rj_frame(s, at,
                         "43=Y\x01"
                         "122=" +
                             s.sending_time(kStale + std::chrono::seconds{100}) +
                             "\x01"
                             "45=1\x01",
                         kStale);
     }},
    {"InboundRejectStale52TooLow", "", WSetup::none, "3", ASeq::below, true, kBothKinds, kB3,
     [](rg::Scene const& s, seqnum_t at) { return rj_frame(s, at, "45=1\x01", kStale); }},
    {"InboundRejectStale52GapDeadline", "OutOfSequence", WSetup::gap_past_deadline, "3", ASeq::above,
     true, kBothKinds, kB3,
     [](rg::Scene const& s, seqnum_t at) { return rj_frame(s, at, "45=1\x01", kStale); }},
    {"InboundRejectStale52GapDeadline", "PossDupStage1", WSetup::gap_past_deadline, "3",
     ASeq::above, true, kBothKinds, kB3,
     [](rg::Scene const& s, seqnum_t at) {
         return rj_frame(s, at,
                         "43=Y\x01"
                         "45=1\x01",
                         kStale);
     }},

    // W10: stage 1's 52 leg × 12, 10hb and 10i (Phase 12d). (b1): step 8 takes the Logout first.
    {"PossDupLogoutUnusable52", "Absent52", WSetup::none, "5", ASeq::at_n, true, kBothKinds,
     kB2 | kB3 | kPost, pd_logout_absent_52},
    {"PossDupLogoutUnusable52", "Empty52", WSetup::none, "5", ASeq::at_n, true, kBothKinds,
     kB2 | kB3 | kPost, pd_logout_empty_52},
    {"PossDupLogoutUnusable52", "Unparseable52", WSetup::none, "5", ASeq::at_n, true, kBothKinds,
     kB2 | kB3 | kPost, pd_logout_bad_52},
    {"PossDupLogoutUnusable52", "Absent52AboveResendOutstanding", WSetup::gap, "5", ASeq::above, true,
     kBothKinds, kB2 | kB3, pd_logout_absent_52},
    {"PossDupLogoutUnusable52", "Empty52AboveResendOutstanding", WSetup::gap, "5", ASeq::above, true,
     kBothKinds, kB2 | kB3, pd_logout_empty_52},
    {"PossDupLogoutUnusable52", "Unparseable52AboveResendOutstanding", WSetup::gap, "5", ASeq::above,
     true, kBothKinds, kB2 | kB3, pd_logout_bad_52},
    {"PossDupLogoutUnusable52", "Absent52KnobOffAbove", WSetup::knob_off, "5", ASeq::above, true,
     kBothKinds, kB2 | kB3, pd_logout_absent_52},
    {"PossDupLogoutUnusable52", "Empty52KnobOffAbove", WSetup::knob_off, "5", ASeq::above, true,
     kBothKinds, kB2 | kB3, pd_logout_empty_52},
    {"PossDupLogoutUnusable52", "Unparseable52KnobOffAbove", WSetup::knob_off, "5", ASeq::above, true,
     kBothKinds, kB2 | kB3, pd_logout_bad_52},
};

struct WCell {
    WRow row;
    bool validating;
    Window window;
};
std::string w_cell_name(::testing::TestParamInfo<WCell> const& i) {
    std::string const row = i.param.row.row;
    return std::string{i.param.row.pair} + (row.empty() ? "" : "_" + row) +
           (i.param.validating ? "_Validating_" : "_NonValidating_") + window_name(i.param.window);
}
void PrintTo(WCell const& c, std::ostream* os) {
    *os << w_cell_name(::testing::TestParamInfo<WCell>{c, 0});
}
std::vector<WCell> w_cells() {
    std::vector<WCell> out;
    for (WRow const& r : kWRows) {
        for (bool validating : {true, false}) {
            if ((r.kinds & (validating ? kValidating : kNonValidating)) == 0U) continue;
            if ((r.windows & kB1) != 0U) out.push_back({r, validating, Window::b1});
            if ((r.windows & kB2) != 0U) out.push_back({r, validating, Window::b2});
            if ((r.windows & kB3) != 0U) out.push_back({r, validating, Window::b3});
            if ((r.windows & kB3LogonReceived) != 0U) {
                out.push_back({r, validating, Window::b3_logon_received});
            }
            if ((r.windows & kPost) != 0U) out.push_back({r, validating, Window::post});
        }
    }
    return out;
}
class Refusal108PrecedenceOwnLogoutOnWire : public ::testing::TestWithParam<WCell> {};

}  // namespace

// tasks.md T116 to T119 (contract C-9a "Dimension (b)'s witnesses", pairs W1 to W14): each instance
// is one row of its pair in one window. Read while the window's Logout is held (B1: before the
// wait's bound; B3Post: after the frame's persist is released, close()'s Logout on the wire): no
// Reject and no BusinessMessageReject on the store or the transport, no Disconnected at the frame,
// no fromAdmin, no fromApp and no reset, and NextNumIn and its persisted value by rule C: consumed
// at the expected number, kept off it and for a SequenceReset. Then the window's own ending.
// [RED-first] B1, B2 and B3 (base: the pair's "Today" cell); [control] B3Post (teeth: the branch's
// post-suspension mutant arm, M-41a to M-41c, M-42, M-43a to M-43c).
TEST_P(Refusal108PrecedenceOwnLogoutOnWire, Precedence_OwnLogoutOnWire) {
    WCell const& c = GetParam();
    WindowScene w{c.validating, c.row.check_comp_id, c.row.setup,
                  c.window == Window::b3_logon_received};
    ASSERT_TRUE(w.s) << "setup";
    rg::Scene& s = *w.s;
    ASSERT_TRUE(w.prepare(c.window));
    ASSERT_TRUE(w.open(c.window));
    bool const gap = c.row.setup == WSetup::gap || c.row.setup == WSetup::gap_tr_pending ||
                     c.row.setup == WSetup::gap_past_deadline;
    seqnum_t const n = s.next_in();
    seqnum_t at = n;
    // Past the gap's deadline, setup has sent one more frame above it (past_gap_deadline).
    if (c.row.seq == ASeq::above) at = gap ? n + rg::kGapWidth + 2 : n + 5;
    if (c.row.seq == ASeq::below) at = n - 1;
    if (c.row.seq == ASeq::zero) at = 0;
    // At a resend-outstanding leaf (10fm, 10hb), not at the gap deadline's (10e1, 10e2) or at a
    // pending mark's (10hc).
    ASSERT_EQ(s.resend_outstanding(), gap) << "setup: the resend state";
    if (gap) {
        ASSERT_EQ(s.mock->steady_now() - w.gap_at >= rg::kGapBound,
                  c.row.setup == WSetup::gap_past_deadline)
            << "setup: the gap's bound, due or not";
    }
    ASSERT_EQ(session_test_access::peer_logout_phase(*s.session), t104::kNone)
        << "setup: 103's mark is set";
    if (c.row.setup == WSetup::tr_pending || c.row.setup == WSetup::gap_tr_pending ||
        c.row.setup == WSetup::knob_off_tr_pending) {
        ASSERT_TRUE(s.test_request_pending()) << "setup: no TestRequest pending";
    }
    // absent_logon_received leaves its Logon arm before that arm's persist, so the store is behind.
    seqnum_t const stored = w.store_in();
    if (c.window != Window::b3_logon_received) {
        ASSERT_EQ(stored, n) << "setup: the store's NextNumIn";
    }
    AppCalls const before = app_calls(s);
    auto const mark = s.sent.size();
    auto const calls = w.st->calls.size();
    auto frame = c.row.make(s, at);
    if (c.window == Window::post) {
        if (!w.deliver_post(std::move(frame))) {
            s.drain();
            return;
        }
    } else {
        EXPECT_TRUE(s.feed(std::move(frame)).has_value()) << "on_inbound_frame returned an error";
    }
    AppCalls const after = app_calls(s);
    // B3Post's window wrote close()'s Logout after the frame arrived.
    std::size_t const own = c.window == Window::post ? 1U : 0U;
    EXPECT_EQ(types_since(s, mark), own == 1U ? "5;" : "") << "written: " << s.written(mark);
    EXPECT_EQ(gate_calls(*w.st, store_call::store_outbound, calls), own) << "outbound store calls";
    EXPECT_NE(s.state(), fsm_state::Disconnected) << "Disconnected at the frame";
    EXPECT_EQ(after.from_admin, before.from_admin) << "fromAdmin reached";
    EXPECT_EQ(after.from_app, before.from_app) << "fromApp reached";
    EXPECT_EQ(gate_calls(*w.st, store_call::reset_to, calls), 0U) << "a reset at the frame";
    bool const consumed = c.row.seq == ASeq::at_n && std::string_view{c.row.type} != "4";
    EXPECT_EQ(s.next_in(), consumed ? n + 1 : n) << "NextNumIn";
    EXPECT_EQ(w.store_in(), consumed ? stored + 1 : stored) << "the store's NextNumIn";
    w.expect_own_ending(c.window, mark);
}

INSTANTIATE_TEST_SUITE_P(Rows, Refusal108PrecedenceOwnLogoutOnWire, ::testing::ValuesIn(w_cells()),
                         w_cell_name);

// [control] tasks.md T115a (class rows 9 and 11, CONFORMS; teeth M-45): stage 1's other two
// answers, each on a Heartbeat at NextNumIn with 43=Y in window B3, ARE written while close()'s
// Logout is in flight: an absent 122 draws Arm C's Reject 1 naming 122 and the session goes on to
// close()'s own ending; a 122 later than its 52 draws Arm D's Reject 10 naming 122, and 109
// (FR-013) supersedes its Disconnected at the frame: the session goes on to close()'s own
// ending too. The Logout's store call is held after the store has it, so that the store takes the
// Reject's number.
TEST(Refusal108, OwnLogoutOnWire_Stage1ConformsControls) {
    for (bool const arm_d : {false, true}) {
        SCOPED_TRACE(arm_d ? "Arm D" : "Arm C");
        WindowScene w{/*validating=*/false, /*check_comp_id=*/true, WSetup::none};
        ASSERT_TRUE(w.s) << "setup";
        rg::Scene& s = *w.s;
        w.st->hold_after_inner = true;
        ASSERT_TRUE(w.open(Window::b3));
        auto const mark = s.sent.size();
        seqnum_t const n = s.next_in();
        (void)s.feed(pf(s, "0", n, arm_d ? later_122(s) : std::string{"43=Y\x01"}));
        EXPECT_TRUE(only_reject(s, mark, std::to_string(n), 122, "0", arm_d ? 10 : 1, {}));
        EXPECT_EQ(s.next_in(), n + 1) << "NextNumIn";
        EXPECT_NE(s.state(), fsm_state::Disconnected) << "Disconnected at the frame";
        w.expect_own_ending(Window::b3, mark);
    }
}

// ── Phase 14: SessionStatus(1409)=9 on a too-low Logout (#734; FR-018, FR-019; contract C-7) ────
//
// The RED-first cells read the option through its TOML key: option_from_toml loads a one-session
// bundle that sets `session_status_on_too_low_logout`, and adopt_option copies the loaded member
// into a Scene's configuration. The controls set the member itself (option_on). The member is named
// in a dependent context, so these cells also compile where SessionConfig has no such member; there
// the RED-first ones fail by the load's refusal and the missing field, and the controls pass.

namespace {

namespace toml106 = fixpp::test_support::toml106;

template <class Config>
void adopt_option(Config& to, Config const& from) {
    if constexpr (requires { to.session_status_on_too_low_logout; }) {
        to.session_status_on_too_low_logout = from.session_status_on_too_low_logout;
    }
}
template <class Config>
[[nodiscard]] bool option_of(Config const& c) {
    if constexpr (requires { c.session_status_on_too_low_logout; }) {
        return c.session_status_on_too_low_logout;
    } else {
        return false;
    }
}

template <class Config = fixpp::session::SessionConfig>
[[nodiscard]] Config option_on() {
    Config c{};
    if constexpr (requires { c.session_status_on_too_low_logout; }) {
        c.session_status_on_too_low_logout = true;
    }
    return c;
}

// The configuration load_toml_config resolves from the key set to `value` in a [[session]]; a
// refused load is reported, and the default configuration returned.
[[nodiscard]] fixpp::session::SessionConfig option_from_toml(std::string_view value = "true") {
    auto const r = toml106::load_text(toml106::bundle(
        toml106::in_session("session_status_on_too_low_logout = " + std::string{value})));
    if (!r.has_value() || r->sessions.empty()) {
        ADD_FAILURE() << "the key was refused:" << toml106::seen(r);
        return {};
    }
    return r->sessions[0].config;
}

// The whole Logout as the peer reads it, spelled here and not built by a production builder: 35,
// 34, 49, 52, 56, then `tail` (SessionStatus(1409) before Text(58), FIXT11.xml's order for 35=5).
[[nodiscard]] std::string logout_bytes(std::string_view begin_string, seqnum_t seq,
                                       std::string const& sending_time, std::string const& tail) {
    std::string const body =
        "35=5\x01"
        "34=" +
        std::to_string(seq) +
        "\x01"
        "49=ISLD\x01"
        "52=" +
        sending_time +
        "\x01"
        "56=TW\x01" +
        tail;
    return seal(begin_string, body);
}

[[nodiscard]] std::string too_low_58(seqnum_t expected, seqnum_t received) {
    return "58=MsgSeqNum too low, expecting " + std::to_string(expected) + " but received " +
           std::to_string(received) + "\x01";
}

// The entries of the too-low Logout site manifest (tasks.md T014; re-derive with quickstart C-6),
// each with the frame that reaches its write.
enum class TooLowSite : std::uint8_t {
    acceptor_logon,   // refuse_too_low_logon_ from on_inbound_not_connected_
    initiator_logon,  // refuse_too_low_logon_ from on_inbound_logon_sent_
    peer_logout,      // on_inbound_active_out_of_sequence_ → on_inbound_active_too_low_logout_
    other_frame,      // on_inbound_active_out_of_sequence_ → send_ending_logout_
};
struct TooLowCase {
    const char* name;
    TooLowSite site;
    fsm_state after;  // right after the frame: the R-2 wait keeps Active
};
const TooLowCase kTooLowCases[] = {
    {"AcceptorLogon", TooLowSite::acceptor_logon, fsm_state::Disconnected},
    {"InitiatorLogon", TooLowSite::initiator_logon, fsm_state::Disconnected},
    {"PeerLogout", TooLowSite::peer_logout, fsm_state::Disconnected},
    {"OtherFrame", TooLowSite::other_frame, fsm_state::Active},
};
std::string too_low_case_name(::testing::TestParamInfo<TooLowCase> const& i) {
    return i.param.name;
}
void PrintTo(TooLowCase const& c, std::ostream* os) { *os << c.name; }
class Refusal108TooLowLogout : public ::testing::TestWithParam<TooLowCase> {};

// Feeds the site's frame to a session of `v` with `option` adopted, and compares the one frame it
// writes, whole: `status` before the too-low Text when not empty.
void run_too_low_site(Version const& v, TooLowCase const& c,
                      fixpp::session::SessionConfig const& option, std::string const& status) {
    bool const acceptor = c.site == TooLowSite::acceptor_logon;
    bool const logon = acceptor || c.site == TooLowSite::initiator_logon;
    auto s = version_scene(
        v, [&option](fixpp::session::SessionConfig& cfg) { adopt_option(cfg, option); },
        rg::Options{.role = acceptor ? fixpp::session::session_role::acceptor
                                     : fixpp::session::session_role::initiator,
                    .validate = true});
    auto& mgr = session_test_access::seqnum_mgr(*s->session);
    if (logon) {
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s->session, s->ioc),
                                  s->session->open(), asio::use_future);
        ASSERT_TRUE(s->pump_until([&] { return rg::Scene::ready(fut); }) && fut.get().has_value())
            << "setup: open()";
        ASSERT_EQ(s->state(), acceptor ? fsm_state::NotConnected : fsm_state::LogonSent) << "setup";
        fixpp::session::seqnum_manager_test_access::set_counters(mgr, 5, mgr.peek_outbound());
    } else {
        ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
    }
    seqnum_t const n = s->next_in();
    seqnum_t const out = mgr.peek_outbound();
    seqnum_t const m = n - 1;
    ASSERT_GE(m, 1U) << "setup: no number below NextNumIn";
    auto const mark = s->sent.size();
    std::string_view const type = logon ? "A" : c.site == TooLowSite::peer_logout ? "5" : "0";
    std::string const fields = !logon ? std::string{}
                               : v.fixt
                                   ? std::string{"98=0\x01" "108=30\x01" "1137=9\x01"}
                                   : std::string{"98=0\x01" "108=30\x01"};
    (void)s->feed(vframe(v, *s, type, static_cast<std::uint32_t>(m), fields));
    ASSERT_EQ(s->sent.size(), mark + 1) << "the frame drew " << s->written(mark);
    EXPECT_EQ(s->sent[mark],
              logout_bytes(v.begin_string, out, s->sending_time(), status + too_low_58(n, m)));
    EXPECT_EQ(s->next_in(), n) << "NextNumIn";
    EXPECT_EQ(s->state(), c.after) << rg::state_name(s->state());
}

}  // namespace

// [RED-first] tasks.md T129 (class row 13; User Story 5 scenario 1; contract C-7.2): the option on,
// set through its TOML key, every too-low Logout of a FIXT.1.1 session carries 1409=9 next to its
// Text; the rest of the frame is the frame without it.
TEST_P(Refusal108TooLowLogout, SessionStatus1409_OnFixt_TooLowLogouts) {
    run_too_low_site(version_named("FIXT11"), GetParam(), option_from_toml(), "1409=9\x01");
}

// [pin] tasks.md T130 (contract C-7.1; SC-006): the option off, the default, each of those Logouts
// is the frame without 1409, byte for byte.
TEST_P(Refusal108TooLowLogout, SessionStatus1409_Off_ByteIdentical) {
    run_too_low_site(version_named("FIXT11"), GetParam(), {}, {});
}

// [control] tasks.md T130 (User Story 5 scenario 3; contract C-7.3): the option on, a FIX.4.4
// session's Logouts are the frames without 1409, byte for byte.
TEST_P(Refusal108TooLowLogout, SessionStatus1409_Fix44_Absent) {
    run_too_low_site(version_named("FIX44"), GetParam(), option_on(), {});
}

INSTANTIATE_TEST_SUITE_P(Manifest, Refusal108TooLowLogout, ::testing::ValuesIn(kTooLowCases),
                         too_low_case_name);

// [RED-first] tasks.md T129 (contract C-7.4): the key loads into the config, its false and its
// absence leave the option off, and SessionConfig's own default is off.
TEST(Refusal108, SessionStatus1409_TomlKey) {
    EXPECT_TRUE(option_of(option_from_toml("true"))) << "true";
    EXPECT_FALSE(option_of(option_from_toml("false"))) << "false";
    EXPECT_FALSE(option_of(fixpp::session::SessionConfig{})) << "the default";
    EXPECT_TRUE(option_of(option_on())) << "SessionConfig has no such member";
    auto const absent = toml106::load_text(toml106::bundle({}));
    ASSERT_TRUE(absent.has_value() && !absent->sessions.empty()) << toml106::seen(absent);
    EXPECT_FALSE(option_of(absent->sessions[0].config)) << "the key absent";
}

// [control] tasks.md T130 (contract C-7.2's last sentence): the option on, a FIXT.1.1 session's
// Logouts with another Text, or none, carry no 1409: the resend gap deadline's, and the reply to
// the peer's Logout at NextNumIn.
TEST(Refusal108, SessionStatus1409_OtherLogouts_Absent) {
    Version const& v = version_named("FIXT11");
    auto const option = option_on();
    auto const scene = [&] {
        return version_scene(
            v, [&option](fixpp::session::SessionConfig& cfg) { adopt_option(cfg, option); },
            rg::Options{.validate = true,
                        .test_request_threshold = std::chrono::milliseconds{rg::kHeartBtInt}});
    };
    {
        SCOPED_TRACE("the resend gap deadline");
        auto s = scene();
        ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
        auto const n = static_cast<std::uint32_t>(s->next_in());
        (void)s->feed(vframe(v, *s, "0", n + rg::kGapWidth));
        ASSERT_TRUE(s->resend_outstanding()) << "setup: no gap opened: " << s->written();
        auto const e = s->mock->steady_now();
        std::string const id = pending_test_request(*s);
        ASSERT_FALSE(id.empty());
        (void)s->feed(vframe(v, *s, "0", n + rg::kGapWidth + 1, "112=" + id + "\x01"));
        ASSERT_FALSE(s->test_request_pending()) << "setup: the Heartbeat did not answer";
        s->pass(rg::kHeartBtInt + std::chrono::seconds{1});
        ASSERT_GE(s->mock->steady_now() - e, rg::kGapBound) << "setup: not past the bound";
        ASSERT_EQ(s->state(), fsm_state::Active) << "setup: " << s->written();
        auto const mark = s->sent.size();
        seqnum_t const out = session_test_access::seqnum_mgr(*s->session).peek_outbound();
        (void)s->feed(vframe(v, *s, "0", n + rg::kGapWidth + 2));
        ASSERT_EQ(s->sent.size(), mark + 1) << "the frame drew " << s->written(mark);
        EXPECT_EQ(s->sent[mark], logout_bytes(v.begin_string, out, s->sending_time(),
                                              "58=ResendRequest unanswered, expecting MsgSeqNum " +
                                                  std::to_string(n) + "\x01"));
    }
    {
        SCOPED_TRACE("the reply to a Logout at NextNumIn");
        auto s = scene();
        ASSERT_TRUE(version_active(*s, v)) << "setup: " << s->written();
        auto const mark = s->sent.size();
        seqnum_t const out = session_test_access::seqnum_mgr(*s->session).peek_outbound();
        (void)s->feed(vframe(v, *s, "5", static_cast<std::uint32_t>(s->next_in())));
        ASSERT_EQ(s->sent.size(), mark + 1) << "the frame drew " << s->written(mark);
        EXPECT_EQ(s->sent[mark], logout_bytes(v.begin_string, out, s->sending_time(), {}));
    }
}

// [RED-first] tasks.md T135 (the spec's edge case; contract C-7.1, C-7.2): 1409 is a fixed addition
// to the frame, so CompIDs at which the too-low Logout fits its buffer without it can leave no room
// with it. The Logout is then not sent and the session still ends, as a Logout that does not fit
// does with the option off. The lengths are searched with the public builder, 1409's own length
// added to the Text's, which the frame carries byte for byte.
TEST(Refusal108, SessionStatus1409_DoesNotFit_StillEnds) {
    constexpr std::size_t kBuffer = 256;  // refuse_logon_with_logout_'s
    constexpr std::string_view k1409 = "1409=9\x01";
    Version const& v = version_named("FIXT11");
    constexpr seqnum_t kN = 5;
    constexpr seqnum_t kM = 4;
    std::string const text58 = too_low_58(kN, kM);
    std::string const text = text58.substr(3, text58.size() - 4);
    // The longest L for which the frame with `extra` more bytes fits, both CompIDs of length L.
    auto const longest = [&](std::size_t extra) {
        std::array<std::byte, kBuffer> buf{};
        std::size_t last = 0;
        for (std::size_t len = 1; len < kBuffer; ++len) {
            auto const r = fixpp::session::build_logout(
                buf, 1, std::string(len, 'S'), std::string(len, 'T'),
                text + std::string(extra, 'x'), v.begin_string, "20240101-00:00:00.000");
            if (!r) break;
            last = len;
        }
        return last;
    };
    std::size_t const without = longest(0);
    std::size_t const with = longest(k1409.size());
    ASSERT_GT(with, 0U) << "setup";
    ASSERT_GT(without, with) << "setup: no length fits without 1409 and not with it";
    auto const run = [&](std::size_t len, fixpp::session::SessionConfig const& option,
                         std::string const& want) {
        SCOPED_TRACE("CompIDs of length " + std::to_string(len));
        std::string const snd(len, 'S');
        std::string const tgt(len, 'T');
        auto s = version_scene(
            v,
            [&](fixpp::session::SessionConfig& cfg) {
                adopt_option(cfg, option);
                cfg.sender_comp_id = snd;
                cfg.target_comp_id = tgt;
            },
            rg::Options{.role = fixpp::session::session_role::acceptor, .validate = true});
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s->session, s->ioc),
                                  s->session->open(), asio::use_future);
        ASSERT_TRUE(s->pump_until([&] { return rg::Scene::ready(fut); }) && fut.get().has_value())
            << "setup: open()";
        fixpp::session::seqnum_manager_test_access::set_counters(
            session_test_access::seqnum_mgr(*s->session), kN, 1);
        (void)s->feed(vframe(v, *s, "A", kM,
                             "98=0\x01"
                             "108=30\x01"
                             "1137=9\x01",
                             tgt, snd));
        EXPECT_EQ(s->state(), fsm_state::Disconnected) << rg::state_name(s->state());
        EXPECT_EQ(s->next_in(), kN) << "NextNumIn";
        if (want.empty()) {
            EXPECT_TRUE(s->sent.empty()) << "frames written: " << s->written();
            return;
        }
        ASSERT_EQ(s->sent.size(), 1U) << "frames written: " << s->written();
        EXPECT_NE(s->sent.front().find("\x01"
                                       "56=" +
                                       tgt + "\x01" + want),
                  std::string::npos)
            << s->sent.front();
    };
    run(without, {}, text58);
    run(without, option_on(), {});
    run(with, option_on(), std::string{k1409} + text58);
}

// [RED-first] tasks.md T131 (User Story 5; contract C-7.5; FR-019): a validating FIXT.1.1 acceptor
// accepts an inbound Logon whose SessionStatus(1409) is 9 or 10 (base: Reject 5 naming 1409).
TEST(Refusal108, InboundLogon1409Is9_ValidatingFixt_Accepted) {
    Version const& v = version_named("FIXT11");
    for (std::string const status : {"9", "10"}) {
        SCOPED_TRACE("1409=" + status);
        auto s = version_scene(
            v, {}, rg::Options{.role = fixpp::session::session_role::acceptor, .validate = true});
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s->session, s->ioc),
                                  s->session->open(), asio::use_future);
        ASSERT_TRUE(s->pump_until([&] { return rg::Scene::ready(fut); }) && fut.get().has_value())
            << "setup: open()";
        (void)s->feed(vframe(v, *s, "A", 1,
                             "98=0\x01"
                             "108=30\x01"
                             "1137=9\x01"
                             "1409=" +
                                 status + "\x01"));
        EXPECT_EQ(s->count("3"), 0U) << "a Reject: " << ::testing::PrintToString(s->of_type("3"));
        EXPECT_EQ(s->count("A"), 1U) << "the reply Logon: " << s->written();
        EXPECT_EQ(s->state(), fsm_state::Active) << rg::state_name(s->state());
        EXPECT_EQ(s->next_in(), 2U) << "NextNumIn";
    }
}

// ── User Story 6: no Session without a clock (fixpp#745; contract C-8.1; data-model E-11) ──────

namespace {

// Runs s.session->open() to its result.
[[nodiscard]] std::optional<fixpp::core::expected_t<void>> opened(rg::Scene& s) {
    auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(*s.session, s.ioc),
                              s.session->open(), asio::use_future);
    if (!s.pump_until([&] { return rg::Scene::ready(fut); })) return std::nullopt;
    return fut.get();
}

}  // namespace

// [RED-first] tasks.md T138 (User Story 6; contract C-8.1; FR-020): open() with neither
// SessionConfig::clock_override nor EngineConfig::clock returns clock_not_set with nothing written,
// made or changed; the same handle opens once the engine has a clock (base: the first open()
// succeeds).
TEST(Refusal108, Open_NullClock_ClockNotSet) {
    rg::Scene s{rg::Options{.with_clock = false, .recording_store = true}};
    ASSERT_EQ(s.engine.clock, nullptr) << "setup";
    ASSERT_EQ(s.cfg.clock_override, nullptr) << "setup";
    s.log->arm();

    auto const refused = opened(s);
    ASSERT_TRUE(refused.has_value()) << "open() did not return";
    ASSERT_FALSE(refused->has_value()) << "open() succeeded with no clock";
    EXPECT_EQ(refused->error(), fixpp::core::error::clock_not_set);
    EXPECT_EQ(s.written(), "nothing");
    EXPECT_TRUE(s.app->to_admin_types.empty()) << s.app->to_admin_types.size() << " toAdmin calls";
    EXPECT_EQ(s.log->stores_made, 0) << "a store was made";
    EXPECT_TRUE(s.log->calls().empty()) << s.log->calls().size() << " store calls";
    EXPECT_FALSE(s.session->is_open());
    EXPECT_EQ(s.state(), fsm_state::NotConnected) << rg::state_name(s.state());
    EXPECT_EQ(s.session->effective_clock(), nullptr);

    s.engine.clock = s.mock;
    auto const second = opened(s);
    ASSERT_TRUE(second.has_value()) << "the second open() did not return";
    ASSERT_TRUE(second->has_value())
        << "the second open() returned error " << static_cast<int>(second->error());
    EXPECT_TRUE(s.session->is_open());
    EXPECT_EQ(s.session->effective_clock(), s.mock);
    EXPECT_EQ(s.written(), "35=A/34=1");
    EXPECT_EQ(s.state(), fsm_state::LogonSent) << rg::state_name(s.state());
}

// [control] tasks.md T138 (contract C-8.1; data-model E-11; teeth: M-15's second arm): a session
// whose only clock is its clock_override opens, and stamps its Logon from it.
TEST(Refusal108, Open_ClockOverrideOnly_Succeeds) {
    rg::Scene s{rg::Options{.with_clock = false}};
    s.cfg.clock_override = s.mock;
    s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
    ASSERT_EQ(s.engine.clock, nullptr) << "setup";

    auto const r = opened(s);
    ASSERT_TRUE(r.has_value()) << "open() did not return";
    ASSERT_TRUE(r->has_value()) << "open() returned error " << static_cast<int>(r->error());
    EXPECT_EQ(s.session->effective_clock(), s.mock);
    ASSERT_EQ(s.written(), "35=A/34=1");
    EXPECT_EQ(rg::field(s.sent[0], 52), s.sending_time());
    EXPECT_EQ(s.state(), fsm_state::LogonSent) << rg::state_name(s.state());
}

namespace {

// Frames after a refused open() (fixpp#762). The acceptor's open() is refused: with a clock, for an
// unset security profile; with none, for the clock. Then a Logon is fed, and what `rest` feeds: by
// default an order and a Heartbeat, in sequence. Returns 0 when open() returned `want` and nothing
// reached fromApp. Which state the frames leave is fixpp#762's and is not read here.
[[nodiscard]] int frames_after_refused_open(
    bool with_clock, bool with_app, fixpp::core::error want,
    std::function<void(rg::Scene&)> const& rest = [](rg::Scene& s) {
        (void)s.feed(s.order(2));
        (void)s.feed(s.heartbeat(3));
    }) {
    // The child inherits the cell's failures so far, which are not this call's.
    bool const failed_before = ::testing::Test::HasFailure();
    int rc = 0;
    {
        rg::Scene s{
            rg::Options{.role = fixpp::session::session_role::acceptor, .with_clock = with_clock}};
        if (!with_app) s.engine.application = nullptr;
        if (with_clock) s.cfg.security_profile = fixpp::session::SecurityProfile{};
        s.session = std::make_unique<fixpp::session::Session>(s.engine, s.cfg);
        auto const r = opened(s);
        if (!r || r->has_value() || r->error() != want || s.session->is_open()) rc = 2;
        (void)s.feed(s.logon(1));
        rest(s);
        if (!s.app->delivered.empty()) rc = 3;
    }
    return rc != 0 ? rc : (!failed_before && ::testing::Test::HasFailure() ? 4 : 0);
}

}  // namespace

// [regression] fixpp#745: the process survives the frames, in a child, so that a crash ends the
// cell and not the binary. The child exits with frames_after_refused_open's result.
TEST(Refusal108, RefusedOpen_ClockSet_NoApplication_FramesDoNotCrash) {
    EXPECT_EXIT(std::exit(frames_after_refused_open(true, false,
                                                    fixpp::core::error::invalid_session_config)),
                ::testing::ExitedWithCode(0), "");
}

TEST(Refusal108, RefusedOpen_ClockSet_WithApplication_FramesDoNotCrash) {
    EXPECT_EXIT(std::exit(frames_after_refused_open(true, true,
                                                    fixpp::core::error::invalid_session_config)),
                ::testing::ExitedWithCode(0), "");
}

TEST(Refusal108, RefusedOpen_NoClock_NoApplication_FramesDoNotCrash) {
    EXPECT_EXIT(
        std::exit(frames_after_refused_open(false, false, fixpp::core::error::clock_not_set)),
        ::testing::ExitedWithCode(0), "");
}

TEST(Refusal108, RefusedOpen_NoClock_WithApplication_FramesDoNotCrash) {
    EXPECT_EXIT(
        std::exit(frames_after_refused_open(false, true, fixpp::core::error::clock_not_set)),
        ::testing::ExitedWithCode(0), "");
}

// [RED-first] fixpp#745: as above, with a Logout behind the Logon: above NextNumIn, at it, and
// below it. A Logout is exempt from Guard (3), so it reaches the null tests of its own answers
// (base: open() succeeds with no clock).
TEST(Refusal108, RefusedOpen_NoClock_Logouts_DoNotCrash) {
    for (std::uint32_t const seq : {5U, 2U, 1U}) {
        SCOPED_TRACE("the Logout's MsgSeqNum " + std::to_string(seq) + ", NextNumIn 2");
        EXPECT_EXIT(std::exit(frames_after_refused_open(
                        false, false, fixpp::core::error::clock_not_set,
                        [seq](rg::Scene& s) { (void)s.feed(s.logout(seq)); })),
                    ::testing::ExitedWithCode(0), "");
    }
}

// ── The fault exits of the identity arm, of the identity wait's end and of the GapFill's
// fromAdmin ──
//
// Each cell reaches its exit through an existing test means (Rol104's HookedStore holds and fails a
// store operation; RefusingStore104 refuses an outbound store; the seqnum manager's counters set at
// seqnum_max; the inbound entry cap lowered; an Application that throws). A cell marked
// [mutant: ...] names the deletion its assertions are written to fail under; one marked
// [coverage-only] asserts what holds with or without its exit.

namespace {

// fromAdmin throws for one MsgType and answers every other one with success.
class ThrowingAdmin final : public rg::GapApp {
public:
    explicit ThrowingAdmin(std::string_view type) : type_{type} {}
    int calls = 0;

    fixpp::core::expected_t<void> fromAdmin(
        const fixpp::wire::MessageView<fixpp::wire::access_mode::Index>& msg,
        const fixpp::session::SessionId& /*id*/) override {
        if (msg.msg_type() != type_) return {};
        ++calls;
        throw std::runtime_error("ThrowingAdmin: fromAdmin throws");
    }

private:
    std::string type_;
};

struct FaultRun {
    bool setup = false;
    bool held = false;
    bool done = false;
    std::optional<fixpp::core::expected_t<void>> result;
    std::size_t written = 0;
    std::string frames;
};

// The identity arm's inbound persist (consume_rejected_seqnum_'s for a CompID, the arm's own
// advance for the BeginString) is held, then returns store_io_failure (Opts104::fail_held).
FaultRun identity_persist_fails(bool comp_id) {
    FaultRun o;
    t104::Rol104 r{t104::Opts104{.fail_held = true}};
    auto& s = r.s;
    if (!s.open_to_active()) return o;
    o.setup = true;
    seqnum_t const n = s.next_in();
    auto const mark = s.sent.size();
    r.ctl.hold_next_persist = true;
    auto fut = s.feed_spawn(comp_id ? other_49_heartbeat(s, n) : fixt_heartbeat(s, n));
    o.held = s.pump_until([&] { return !r.ctl.hold_next_persist; }, kIdentityHoldWindow);
    r.ctl.released = true;
    o.done = s.pump_until([&] { return rg::Scene::ready(fut); }, t104::kReleaseBudget);
    if (o.done) o.result = fut.get();
    o.written = s.sent.size() - mark;
    o.frames = s.written(mark);
    return o;
}

void expect_store_failure_returned(FaultRun const& o) {
    EXPECT_TRUE(o.setup) << "setup: Active";
    EXPECT_TRUE(o.held) << "setup: the inbound persist was not held";
    EXPECT_TRUE(o.done) << "the frame's delivery did not return";
    ASSERT_TRUE(o.result.has_value()) << "no result";
    ASSERT_FALSE(o.result->has_value()) << "the arm returned success";
    EXPECT_EQ(o.result->error(), fixpp::core::error::store_io_failure);
    EXPECT_EQ(o.written, 0U) << "the frame drew " << o.frames;
}

// The identity arm on a session whose NextNumIn is seqnum_max: the frame at seqnum_max cannot
// advance it.
void identity_overflow(bool comp_id) {
    rg::Scene s{rg::Options{}};
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    auto& mgr = session_test_access::seqnum_mgr(*s.session);
    fixpp::session::seqnum_manager_test_access::set_counters(mgr, fixpp::session::seqnum_max,
                                                             mgr.next_outbound_unsafe());
    auto const mark = s.sent.size();
    auto const r = s.feed(comp_id ? other_49_heartbeat(s, fixpp::session::seqnum_max)
                                  : fixt_heartbeat(s, fixpp::session::seqnum_max));
    EXPECT_TRUE(r.has_value()) << "on_inbound_frame returned an error";
    EXPECT_EQ(s.sent.size(), mark) << "the frame drew " << s.written(mark);
    EXPECT_EQ(s.state(), fsm_state::Disconnected);
}

// The GapFill at NextNumIn, NewSeqNo five above it, with extra fields after 36.
std::vector<std::byte> gap_fill_at(rg::Scene const& s, seqnum_t n, std::string const& extra) {
    return pf(s, "4", n,
              "123=Y\x01"
              "36=" +
                  std::to_string(n + 5) + "\x01" + extra);
}

}  // namespace

// [mutant: delete on_inbound_active_identity_refused_'s `co_return c;` after
// consume_rejected_seqnum_ fails] A CompID refusal whose number's persist fails: the store's error
// returned, no Reject 9 and no Logout written.
TEST(Refusal108, IdentityRefused_CompId_PersistFails_WritesNothing) {
    expect_store_failure_returned(identity_persist_fails(/*comp_id=*/true));
}

// [mutant: delete the BeginString advance's `co_return p;` after persist_inbound_advance_ fails]
// A BeginString refusal whose advance's persist fails: the store's error returned, no Logout.
TEST(Refusal108, IdentityRefused_BeginString_PersistFails_WritesNothing) {
    expect_store_failure_returned(identity_persist_fails(/*comp_id=*/false));
}

// [mutant: the CompID arm's overflow returns c, as any other consume failure] A CompID refusal at
// seqnum_max: consume_rejected_seqnum_'s overflow has recorded Disconnected, and the arm returns
// success with nothing written.
TEST(Refusal108, IdentityRefused_CompId_Overflow_EndsSilently) { identity_overflow(true); }

// [mutant: delete the BeginString arm's end_session_silently_() on overflow] A BeginString refusal
// at seqnum_max: Guard (2)'s silent ending, success, nothing written.
TEST(Refusal108, IdentityRefused_BeginString_Overflow_EndsSilently) { identity_overflow(false); }

// [mutant: delete `co_return rj;` after Reject 9's emit fails] A CompID refusal whose Reject 9 the
// store refuses (RefusingStore104, store_io_failure): the error returned, no Logout written.
TEST(Refusal108, IdentityRefused_CompId_Reject9StoreRefused_NoLogout) {
    t104::Rol104 r{t104::Opts104{.store = t104::store_kind::refusing}};
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    seqnum_t const n = s.next_in();
    auto const mark = s.sent.size();
    r.ctl.refuse_next_store = t104::refuse_mode::io_failure;
    auto const res = s.feed(other_49_heartbeat(s, n));
    EXPECT_FALSE(res.has_value()) << "the arm returned success";
    EXPECT_EQ(s.count("5", mark), 0U) << "a Logout after the refused Reject: " << s.written(mark);
    EXPECT_EQ(s.count("3", mark), 0U) << "the refused Reject was written: " << s.written(mark);
}

// [coverage-only] A CompID refusal whose Reject 9 store is held while a terminal close() records
// Disconnected: no Logout is written after the release. It asserts what the terminal close
// guarantees, whichever exit stops the Logout.
TEST(Refusal108, IdentityRefused_CompId_TerminalCloseDuringReject9_NoLogout) {
    t104::Rol104 r{fixpp::session::session_role::initiator};
    auto& s = r.s;
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    seqnum_t const n = s.next_in();
    auto const mark = s.sent.size();
    r.ctl.hold_next_store = true;
    auto fut = s.feed_spawn(other_49_heartbeat(s, n));
    bool const held = s.pump_until([&] { return !r.ctl.hold_next_store; }, kIdentityHoldWindow);
    r.spawn_close(fixpp::session::close_mode::terminal);
    bool const disconnected =
        s.pump_until([&] { return s.state() == fsm_state::Disconnected; }, kIdentityHoldWindow);
    r.ctl.released = true;
    bool const done = s.pump_until([&] { return rg::Scene::ready(fut); }, t104::kReleaseBudget);
    bool const close_returned = r.close_returned_within(t104::kReleaseBudget);
    EXPECT_TRUE(held) << "setup: Reject 9's store was not held";
    EXPECT_TRUE(disconnected) << "setup: the terminal close did not record Disconnected";
    EXPECT_TRUE(done) << "the frame's delivery did not return";
    EXPECT_TRUE(close_returned) << "close() did not return";
    EXPECT_EQ(s.count("5", mark), 0U) << "a Logout after the terminal close: " << s.written(mark);
}

// [mutant: delete on_inbound_identity_wait_end_'s parse_failed exit] The identity wait armed by a
// wrong BeginString; the peer's correct-identity Logout fails the late parse (the inbound entry cap
// lowered): no fromAdmin, the late-parse close.
TEST(Refusal108, IdentityWaitEnd_LateParseFailure_Closes) {
    auto app = std::make_shared<FromAdminCounter>();
    rg::Scene s{rg::Options{.app = app}};
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    ASSERT_TRUE(arm_identity_wait(s, /*comp_id=*/false)) << "setup: " << s.written();
    seqnum_t const n = s.next_in();
    session_test_access::lower_inbound_entry_cap(*s.session,
                                                 fixpp::wire::default_max_offset_entries);
    (void)s.feed(s.frame("5", n, rj_filler(fixpp::wire::default_max_offset_entries + 100)));
    EXPECT_EQ(app->from_admin_count("5"), 0) << "fromAdmin after a failed parse";
    EXPECT_FALSE(s.session->is_open()) << "the late-parse close";
}

// [mutant: delete on_inbound_identity_wait_end_'s app_callback_threw exit] The identity wait armed
// by a wrong BeginString; fromAdmin throws on the peer's correct-identity Logout:
// app_callback_threw returned, Disconnected.
TEST(Refusal108, IdentityWaitEnd_FromAdminThrows_Returned) {
    auto app = std::make_shared<ThrowingAdmin>("5");
    rg::Scene s{rg::Options{.app = app}};
    ASSERT_TRUE(s.open_to_active()) << "setup: Active";
    ASSERT_TRUE(arm_identity_wait(s, /*comp_id=*/false)) << "setup: " << s.written();
    auto const r = s.feed(s.logout(s.next_in()));
    EXPECT_EQ(app->calls, 1) << "fromAdmin for the peer's Logout";
    ASSERT_FALSE(r.has_value()) << "the throw was not returned";
    EXPECT_EQ(r.error(), fixpp::core::error::app_callback_threw);
    EXPECT_EQ(s.state(), fsm_state::Disconnected);
}

// [mutant: delete on_inbound_active_gap_fill_'s parse_failed exit] A session without a validator
// (its gate runs no parse), the inbound entry cap lowered: a GapFill at NextNumIn fails the late
// parse: no fromAdmin, no Reject, the late-parse close.
TEST(Refusal108, GapFill_LateParseFailure_Closes) {
    PrecKindScope const kind{SessionKind108::non_validating};
    auto app = std::make_shared<GapFillProbe>();
    auto s = prec_active({.app = app});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    session_test_access::lower_inbound_entry_cap(*s->session,
                                                 fixpp::wire::default_max_offset_entries);
    auto const mark = s->sent.size();
    (void)s->feed(gap_fill_at(*s, n, rj_filler(fixpp::wire::default_max_offset_entries + 100)));
    EXPECT_EQ(app->gap_fills, 0) << "fromAdmin after a failed parse";
    EXPECT_EQ(s->count("3", mark), 0U) << "a Reject: " << s->written(mark);
    EXPECT_FALSE(s->session->is_open()) << "the late-parse close";
}

// [mutant: delete on_inbound_active_gap_fill_'s app_callback_threw exit] fromAdmin throws on an
// in-sequence GapFill: app_callback_threw returned, no Reject, the terminal close.
TEST(Refusal108, GapFill_FromAdminThrows_TerminalClose) {
    auto app = std::make_shared<ThrowingAdmin>("4");
    auto s = prec_active({.app = app});
    ASSERT_TRUE(s);
    seqnum_t const n = s->next_in();
    auto const mark = s->sent.size();
    auto const r = s->feed(gap_fill_at(*s, n, ""));
    EXPECT_EQ(app->calls, 1) << "fromAdmin for the GapFill";
    ASSERT_FALSE(r.has_value()) << "the throw was not returned";
    EXPECT_EQ(r.error(), fixpp::core::error::app_callback_threw);
    EXPECT_EQ(s->count("3", mark), 0U) << "a Reject: " << s->written(mark);
    EXPECT_FALSE(s->session->is_open()) << "the terminal close";
}

// [mutant: the CompID test's `fsm_state_ == fsm_state::Active` read as true] Class row 6 in
// LogonReceived (data-model E-1 step 7): a Heartbeat at N whose SenderCompID(49) is XX ends the
// session silently: nothing written, Disconnected.
TEST(Refusal108, CompIdMismatch_LogonReceived_SilentEnding) {
    auto s = prec_logon_received();
    ASSERT_TRUE(s);
    auto const mark = s->sent.size();
    (void)s->feed(vframe(prec_version(), *s, "0", s->next_in(), {}, "XX"));
    EXPECT_EQ(s->sent.size(), mark) << "the frame drew " << s->written(mark);
    EXPECT_EQ(s->state(), fsm_state::Disconnected);
}

// [coverage-only: every append after 1409 needs room as well, so a buffer too small for 1409 is
// refused with or without 1409's own exit] build_logout with SessionStatus(1409) into every buffer
// shorter than its frame: each refused.
TEST(Refusal108, BuildLogout_SessionStatus_EveryShorterBufferRefused) {
    constexpr std::string_view kWhen = "20261204-00:00:00.000";
    std::array<std::byte, 512> big{};
    auto const full =
        fixpp::session::build_logout(big, 7, "ISLD", "TW", "text", "FIXT.1.1", kWhen, 9);
    ASSERT_TRUE(full.has_value()) << "the frame into 512 bytes";
    std::string const f(reinterpret_cast<char const*>(full->data()), full->size());
    ASSERT_NE(f.find("\x01"
                     "1409=9\x01"),
              std::string::npos)
        << "no 1409 in " << f;
    for (std::size_t size = 0; size < f.size(); ++size) {
        std::vector<std::byte> shorter(size);
        auto const r =
            fixpp::session::build_logout(shorter, 7, "ISLD", "TW", "text", "FIXT.1.1", kWhen, 9);
        EXPECT_FALSE(r.has_value()) << "built into " << size << " of " << f.size() << " bytes";
    }
}
