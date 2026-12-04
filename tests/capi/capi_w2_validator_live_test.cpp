// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/capi/capi_w2_validator_live_test.cpp
//
// W2 (.specify/665-736-group-context.md §8, §11.2; ruling R-W2-36 (1)): the C-ABI 1.20 BREAKING
// paragraph of fixpp_session_config_set_validate_inbound_messages (include/fix/c_api/session.h),
// witnessed at the C surface. A validating FIX 4.4 C-ABI initiator over dictionaries/FIX44.xml; a
// real TCP peer writes the frames byte for byte. NoPartySubIDs(802), which FIX 4.4's
// NewOrderSingle declares only under NoPartyIDs(453), met at D's root is Rejected naming 802 and
// is not delivered. The same count with its instance meets the count of 802's only definition, so
// the frame names a count tag at a level that does not declare it, not a short group. The second
// cell reads the paragraph's D-665-1 clause over FIX44.xml with groups added (R-W2-59).
//
// 108-inbound-refusal-reasons (contract C-8.2; B-108-4): the Capi108Live cells read the C-ABI 1.21
// clauses of session.h on the same rig, on a validating session or on one that is not.
//
// After fixpp_engine_start every check is non-fatal, so a failing check still reaches the close
// and the destroys and the binary exits with a test failure.

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "fix/c_api/dict.h"
#include "fix/c_api/engine.h"
#include "fix/c_api/error.h"
#include "fix/c_api/message.h"
#include "fix/c_api/session.h"
#include "fix/c_api/version.h"
#include "support/fixt_raw_peer.hpp"
#include "support/wait_until.hpp"

namespace {

using namespace std::chrono_literals;
using fixpp::test_support::fix_frame;
using fixpp::test_support::fix_utc_now;
using fixpp::test_support::FixtRawPeer;
using fixpp::test_support::frame_field;

constexpr auto kStep = 15s;

// The ClOrdID(11) of every message the receive callback saw, in order.
struct Delivered {
    std::mutex mu;
    std::vector<std::string> ids;

    std::vector<std::string> snapshot() {
        std::scoped_lock const lock{mu};
        return ids;
    }
};

void on_message(const fixpp_msg_t* inbound, void* user) {
    auto* d = static_cast<Delivered*>(user);
    char const* value = nullptr;
    std::size_t len = 0;
    std::string id = "<no 11>";
    if (fixpp_msg_get_string(inbound, 11, &value, &len) == FIXPP_ERR_OK && value != nullptr) {
        id.assign(value, len);
    }
    std::scoped_lock const lock{d->mu};
    d->ids.push_back(std::move(id));
}

std::string header(unsigned seq) {
    return "34=" + std::to_string(seq) + "\x01" + "49=TW\x01" + "52=" + fix_utc_now() + "\x01" +
           "56=ISLD\x01";
}

constexpr std::string_view kOrderFields =
    "21=1\x01"
    "55=X\x01"
    "54=1\x01"
    "60=20240101-00:00:00\x01"
    "40=1\x01"
    "38=1\x01";

// A NewOrderSingle with ClOrdID cl_ord_id, then tail.
std::string order(unsigned seq, std::string_view cl_ord_id, std::string_view tail) {
    return fix_frame("FIX.4.4", "35=D\x01" + header(seq) + "11=" + std::string{cl_ord_id} +
                                    "\x01"
                                    "21=1\x01"
                                    "55=X\x01"
                                    "54=1\x01"
                                    "60=20240101-00:00:00\x01"
                                    "40=1\x01"
                                    "38=1\x01" +
                                    std::string{tail});
}

fixpp_session_config_t* fix44_config(fixpp_dict_t* dict, std::uint16_t port, bool validate) {
    fixpp_session_config_t* sc = nullptr;
    EXPECT_EQ(fixpp_session_config_create(&sc), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_comp_ids(sc, "ISLD", "TW"), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_begin_string(sc, "FIX.4.4"), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_role(sc, FIXPP_ROLE_INITIATOR), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_heartbeat_seconds(sc, 30), FIXPP_ERR_OK);
    EXPECT_EQ(
        fixpp_session_config_set_security(sc, FIXPP_SECURITY_INSECURE_PLAIN_TCP, nullptr, nullptr),
        FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_tcp_endpoint(sc, "127.0.0.1", port), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_dictionary(sc, dict), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_validate_inbound_messages(sc, validate), FIXPP_ERR_OK);
    return sc;
}

struct RigOptions {
    bool validate = true;
    std::string ack_tail{};   // fields after the acknowledgement's own
    bool establishes = true;  // false: the acknowledgement is one the session refuses
    bool closes = true;       // false: drive closes the session itself
};

// A C session over the dictionary file at path, its Logon exchange done, then
// `drive(peer, delivered, handle)`. Every check after fixpp_engine_start is non-fatal.
template <class Drive>
void with_session(std::string const& path, RigOptions const& opt, Drive drive) {
    fixpp_dict_t* dict = nullptr;
    ASSERT_EQ(fixpp_dict_load_from_xml(path.c_str(), &dict), FIXPP_ERR_OK) << path;
    fixpp_engine_config_t* ec = nullptr;
    ASSERT_EQ(fixpp_engine_config_create(&ec), FIXPP_ERR_OK);
    ASSERT_EQ(fixpp_engine_config_set_realtime_clock(ec), FIXPP_ERR_OK);
    fixpp_engine_t* engine = nullptr;
    ASSERT_EQ(
        fixpp_engine_create(ec, FIXPP_C_ABI_VERSION_MAJOR, FIXPP_C_ABI_VERSION_MINOR, &engine),
        FIXPP_ERR_OK);

    FixtRawPeer peer;
    fixpp_session_config_t* sc = fix44_config(dict, peer.port(), opt.validate);
    fixpp_session_t* h = nullptr;
    fixpp_error_t const opened = fixpp_session_open(engine, sc, &h);
    EXPECT_EQ(opened, FIXPP_ERR_OK) << "fixpp_session_open refused the config";
    if (opened != FIXPP_ERR_OK) {
        fixpp_session_config_destroy(sc);
        fixpp_engine_destroy(engine);
        fixpp_dict_destroy(dict);
        return;
    }
    Delivered delivered;
    EXPECT_EQ(fixpp_session_register_callback(h, on_message, &delivered), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_engine_start(engine), FIXPP_ERR_OK);

    if (peer.accept(kStep)) {
        auto const logon = peer.read_msg_type("A", kStep);
        EXPECT_TRUE(logon.has_value()) << "no Logon from the initiator";
        // Answers 141 as the session's Logon asked (a mirroring peer), whatever the policy.
        std::string const reset = frame_field(logon.value_or(""), 141) == "Y" ? "141=Y\x01" : "";
        EXPECT_TRUE(peer.write(fix_frame(
            "FIX.4.4", "35=A\x01" + header(1) + "98=0\x01" + "108=30\x01" + reset + opt.ack_tail)));
        if (opt.establishes) {
            bool established = false;
            EXPECT_TRUE(fixpp::test_support::wait_until_observed(
                [&] {
                    return fixpp_session_is_established(h, &established) == FIXPP_ERR_OK &&
                           established;
                },
                kStep))
                << "the session did not reach Active";
        }

        drive(peer, delivered, h);
    } else {
        ADD_FAILURE() << "the session did not connect";
    }

    if (opt.closes) {
        EXPECT_EQ(fixpp_session_close(h), FIXPP_ERR_OK);
    }
    fixpp_engine_destroy(engine);
    fixpp_dict_destroy(dict);
    peer.close();
}

template <class Drive>
void with_validating_session(std::string const& path, Drive drive) {
    with_session(path, {}, [&drive](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t*) {
        drive(peer, delivered);
    });
}

TEST(W2SessionCapi, ValidatingSessionRejects802AtTheRoot) {
    std::string const path = (std::filesystem::path{FIXPP_DICT_DATA_DIR} / "FIX44.xml").string();
    with_validating_session(path, [](FixtRawPeer& peer, Delivered& delivered) {
        std::optional<std::string> reject;
        // The positive control before: D's fields alone are delivered.
        EXPECT_TRUE(peer.write(order(2, "C2", "")));
        // 802 at D's root, its count met by one instance.
        EXPECT_TRUE(peer.write(order(3, "C3",
                                     "802=1\x01"
                                     "523=x\x01")));
        reject = peer.read_msg_type("3", kStep);
        // The positive control after: 802 under 453, where D declares it, is delivered.
        EXPECT_TRUE(peer.write(order(4, "C4",
                                     "453=1\x01"
                                     "448=a\x01"
                                     "802=1\x01"
                                     "523=x\x01")));
        EXPECT_TRUE(fixpp::test_support::wait_until_observed(
            [&] { return delivered.snapshot().size() >= 2U; }, kStep))
            << "the two control frames did not both reach the callback";

        EXPECT_TRUE(reject.has_value()) << "no Reject for 802 at D's root";
        EXPECT_EQ(frame_field(reject.value_or(""), 45), "3");
        EXPECT_EQ(frame_field(reject.value_or(""), 371), "802");
        EXPECT_EQ(frame_field(reject.value_or(""), 372), "D");
        EXPECT_EQ(frame_field(reject.value_or(""), 373), "2");
        EXPECT_EQ(delivered.snapshot(), (std::vector<std::string>{"C2", "C4"}));
    });
}

// A file in its own directory, removed on scope exit.
struct ScratchFile {
    std::filesystem::path dir;
    std::filesystem::path path;
    explicit ScratchFile(std::string const& text)
        : dir{std::filesystem::temp_directory_path() /
              ("fixpp_w2_session_" +
               std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))},
          path{dir / "dict.xml"} {
        std::filesystem::create_directories(dir);
        std::ofstream{path, std::ios::binary} << text;
    }
    ~ScratchFile() {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    ScratchFile(ScratchFile const&) = delete;
    ScratchFile& operator=(ScratchFile const&) = delete;
};

// FIX44.xml with root groups added to NewOrderSingle: NoW2N(9600) {W2Y, W2Z} and NoW2M(9601)
// {W2W, W2Z}, which share W2Z(9613); NoW2P(9602) and NoW2Q(9603), which hold NoW2K(9604) at two
// definitions, {W2X, W2KY} and {W2X, W2KZ}; NoW2U(9606) and NoW2V(9607), which hold the required
// group NoW2L(9605) {W2LX, W2LY, W2LZ} at two required sets, W2LY in NoW2U and W2LZ in NoW2V.
std::string fix44_with_shared_tags() {
    std::ifstream in{std::filesystem::path{FIXPP_DICT_DATA_DIR} / "FIX44.xml", std::ios::binary};
    std::string text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    constexpr std::string_view kOrder = "<message name='NewOrderSingle' msgtype='D' msgcat='app'>";
    constexpr std::string_view kFields = "</fields>";
    auto const order_at = text.find(kOrder);
    auto const fields_at = text.rfind(kFields);
    EXPECT_NE(order_at, std::string::npos);
    EXPECT_NE(fields_at, std::string::npos);
    if (order_at == std::string::npos || fields_at == std::string::npos) {
        return {};
    }
    text.insert(fields_at,
                "<field number='9600' name='NoW2N' type='NUMINGROUP'/>"
                "<field number='9601' name='NoW2M' type='NUMINGROUP'/>"
                "<field number='9610' name='W2Y' type='STRING'/>"
                "<field number='9611' name='W2W' type='STRING'/>"
                "<field number='9613' name='W2Z' type='STRING'/>"
                "<field number='9602' name='NoW2P' type='NUMINGROUP'/>"
                "<field number='9603' name='NoW2Q' type='NUMINGROUP'/>"
                "<field number='9604' name='NoW2K' type='NUMINGROUP'/>"
                "<field number='9620' name='W2PA' type='STRING'/>"
                "<field number='9621' name='W2QA' type='STRING'/>"
                "<field number='9622' name='W2X' type='STRING'/>"
                "<field number='9623' name='W2KY' type='STRING'/>"
                "<field number='9624' name='W2KZ' type='STRING'/>"
                "<field number='9605' name='NoW2L' type='NUMINGROUP'/>"
                "<field number='9606' name='NoW2U' type='NUMINGROUP'/>"
                "<field number='9607' name='NoW2V' type='NUMINGROUP'/>"
                "<field number='9633' name='W2UA' type='STRING'/>"
                "<field number='9634' name='W2VA' type='STRING'/>"
                "<field number='9630' name='W2LX' type='STRING'/>"
                "<field number='9631' name='W2LY' type='STRING'/>"
                "<field number='9632' name='W2LZ' type='STRING'/>");
    text.insert(
        order_at + kOrder.size(),
        "<group name='NoW2N' required='N'><field name='W2Y' required='N'/>"
        "<field name='W2Z' required='N'/></group>"
        "<group name='NoW2M' required='N'><field name='W2W' required='N'/>"
        "<field name='W2Z' required='N'/></group>"
        "<group name='NoW2P' required='N'><field name='W2PA' required='N'/>"
        "<group name='NoW2K' required='N'><field name='W2X' required='N'/>"
        "<field name='W2KY' required='N'/></group></group>"
        "<group name='NoW2Q' required='N'><field name='W2QA' required='N'/>"
        "<group name='NoW2K' required='N'><field name='W2X' required='N'/>"
        "<field name='W2KZ' required='N'/></group></group>"
        "<group name='NoW2U' required='N'><field name='W2UA' required='N'/>"
        "<group name='NoW2L' required='Y'><field name='W2LX' required='N'/>"
        "<field name='W2LY' required='Y'/><field name='W2LZ' required='N'/></group></group>"
        "<group name='NoW2V' required='N'><field name='W2VA' required='N'/>"
        "<group name='NoW2L' required='Y'><field name='W2LX' required='N'/>"
        "<field name='W2LY' required='N'/><field name='W2LZ' required='Y'/></group></group>");
    return text;
}

// One NoW2P(9602) or NoW2Q(9603) instance whose NoW2K(9604) holds two instances, W2X(9622) then
// `member`.
std::string two_under(int parent, int parent_member, int member) {
    std::string const pair = "9622=a\x01" + std::to_string(member) + "=b\x01";
    return std::to_string(parent) + "=1\x01" + std::to_string(parent_member) + "=p\x01" +
           "9604=2\x01" + pair + pair;
}

// One NoW2U(9606) or NoW2V(9607) instance whose NoW2L(9605) holds one instance, W2LX(9630) then
// `member`.
std::string required_under(int parent, int parent_member, int member) {
    return std::to_string(parent) + "=1\x01" + std::to_string(parent_member) + "=p\x01" +
           "9605=1\x01" + "9630=a\x01" + std::to_string(member) + "=b\x01";
}

// session.h's 1.20 clause on a tag a custom dictionary declares at more than one place of one
// message (ruling R-W2-59): each group is validated at its own occurrence's definition. N and M
// share W2Z; P and Q hold their own NoW2K member; XP and XQ hold the other occurrence's, so the
// count is not met. LU and LV hold the W2L member their own occurrence requires, and XLU and XLV
// the one the other occurrence requires. SHORT names one instance more than it holds. The order is
// the peer's, so the last control's delivery means every frame before it was decided.
TEST(W2SessionCapi, ValidatingSessionReadsEachGroupAtItsOwnDefinition) {
    ScratchFile const file{fix44_with_shared_tags()};
    with_validating_session(file.path.string(), [](FixtRawPeer& peer, Delivered& delivered) {
        EXPECT_TRUE(peer.write(order(2, "C2", "")));
        EXPECT_TRUE(peer.write(order(3, "N",
                                     "9600=2\x01"
                                     "9610=a\x01"
                                     "9613=b\x01"
                                     "9610=c\x01"
                                     "9613=d\x01")));
        EXPECT_TRUE(peer.write(order(4, "M",
                                     "9601=2\x01"
                                     "9611=a\x01"
                                     "9613=b\x01"
                                     "9611=c\x01"
                                     "9613=d\x01")));
        EXPECT_TRUE(peer.write(order(5, "P", two_under(9602, 9620, 9623))));
        EXPECT_TRUE(peer.write(order(6, "Q", two_under(9603, 9621, 9624))));
        EXPECT_TRUE(peer.write(order(7, "XP", two_under(9602, 9620, 9624))));
        EXPECT_TRUE(peer.write(order(8, "XQ", two_under(9603, 9621, 9623))));
        EXPECT_TRUE(peer.write(order(9, "LU", required_under(9606, 9633, 9631))));
        EXPECT_TRUE(peer.write(order(10, "LV", required_under(9607, 9634, 9632))));
        EXPECT_TRUE(peer.write(order(11, "XLU", required_under(9606, 9633, 9632))));
        EXPECT_TRUE(peer.write(order(12, "XLV", required_under(9607, 9634, 9631))));
        EXPECT_TRUE(peer.write(order(13, "SHORT",
                                     "9600=2\x01"
                                     "9610=a\x01"
                                     "9613=b\x01")));
        EXPECT_TRUE(peer.write(order(14, "C14", "")));
        EXPECT_TRUE(fixpp::test_support::wait_until_observed(
            [&] {
                auto const ids = delivered.snapshot();
                return !ids.empty() && ids.back() == "C14";
            },
            kStep))
            << "the last control frame did not reach the callback";
        EXPECT_EQ(delivered.snapshot(),
                  (std::vector<std::string>{"C2", "N", "M", "P", "Q", "LU", "LV", "C14"}));
    });
}

// ── 108: session.h's C-ABI 1.21 clauses ───────────────────────────────────────────────────────
// Each cell ends with a control the session must still answer, or with the ending it reads, so a
// session that died earlier cannot pass on "nothing was delivered".

std::string fix44_path() {
    return (std::filesystem::path{FIXPP_DICT_DATA_DIR} / "FIX44.xml").string();
}

// A NewOrderSingle whose header is `hdr` (34 to 56, spelled by the cell).
std::string order_with_header(std::string const& hdr, std::string_view cl_ord_id) {
    return fix_frame("FIX.4.4", "35=D\x01" + hdr + "11=" + std::string{cl_ord_id} + "\x01" +
                                    std::string{kOrderFields});
}

std::string header_of(unsigned seq, std::string_view sender, std::string_view sending_time,
                      std::string_view target) {
    auto const field = [](std::string_view tag, std::string_view value) {
        return value == "absent" ? std::string{}
                                 : std::string{tag} + "=" + std::string{value} + "\x01";
    };
    return "34=" + std::to_string(seq) + "\x01" + field("49", sender) + field("52", sending_time) +
           field("56", target);
}

bool is_established(fixpp_session_t* h) {
    bool established = false;
    EXPECT_EQ(fixpp_session_is_established(h, &established), FIXPP_ERR_OK);
    return established;
}

void expect_ends(fixpp_session_t* h) {
    EXPECT_TRUE(fixpp::test_support::wait_until_observed([h] { return !is_established(h); }, kStep))
        << "the session did not end at the peer's Logout";
}

void expect_delivered(Delivered& delivered, std::vector<std::string> const& ids) {
    EXPECT_TRUE(fixpp::test_support::wait_until_observed(
        [&] {
            auto const seen = delivered.snapshot();
            return !seen.empty() && seen.back() == ids.back();
        },
        kStep))
        << "the last control did not reach the callback";
    EXPECT_EQ(delivered.snapshot(), ids);
}

void expect_reject(FixtRawPeer& peer, std::string const& ref_seq, std::string const& ref_tag,
                   std::string const& ref_msg_type, std::string const& reason) {
    SCOPED_TRACE("the Reject of MsgSeqNum " + ref_seq);
    auto const reject = peer.read_msg_type("3", kStep);
    EXPECT_TRUE(reject.has_value()) << "no Reject";
    EXPECT_EQ(frame_field(reject.value_or(""), 45), ref_seq);
    EXPECT_EQ(frame_field(reject.value_or(""), 371), ref_tag);
    EXPECT_EQ(frame_field(reject.value_or(""), 372), ref_msg_type);
    EXPECT_EQ(frame_field(reject.value_or(""), 373), reason);
}

fixpp_error_t send_order(fixpp_session_t* h, std::string_view cl_ord_id) {
    std::string const payload =
        "35=D\x01"
        "11=" +
        std::string{cl_ord_id} + "\x01" + std::string{kOrderFields};
    return fixpp_session_send(h, reinterpret_cast<std::uint8_t const*>(payload.data()),
                              payload.size());
}

// The receive callback's clause, and the version entry's first item: a session without validation
// Rejects an empty value and does not deliver the message.
TEST(Capi108Live, NonValidating_EmptyValue_Reject4_NotDelivered) {
    with_session(fix44_path(), {.validate = false},
                 [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
                     EXPECT_TRUE(peer.write(order(2, "C2", "")));
                     EXPECT_TRUE(peer.write(order(3, "E3", "58=\x01")));
                     EXPECT_TRUE(peer.write(order(4, "C4", "")));
                     expect_reject(peer, "3", "58", "D", "4");
                     expect_delivered(delivered, {"C2", "C4"});
                     EXPECT_TRUE(is_established(h));
                 });
}

// The validation setter's clause: 4 for an empty value, 6 for one that breaks its datatype's syntax
// (114 is a Boolean, 99 a Price).
TEST(Capi108Live, Validating_EmptyValueIs4_BadFormatIs6_NotDelivered) {
    with_session(fix44_path(), {}, [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
        EXPECT_TRUE(peer.write(order(2, "E2", "58=\x01")));
        EXPECT_TRUE(peer.write(order(3, "F3", "114=X\x01")));
        EXPECT_TRUE(peer.write(order(4, "F4", "99=abc\x01")));
        EXPECT_TRUE(peer.write(order(5, "C5", "58=t\x01")));
        expect_reject(peer, "2", "58", "D", "4");
        expect_reject(peer, "3", "114", "D", "6");
        expect_reject(peer, "4", "99", "D", "6");
        expect_delivered(delivered, {"C5"});
        EXPECT_TRUE(is_established(h));
    });
}

// The validation setter's Logon half: an acknowledgement with an empty value is Rejected and does
// not establish the session, which goes on waiting; one without it then does.
TEST(Capi108Live, ValidatingLogon_EmptyValue_Reject4_NotEstablished) {
    with_session(fix44_path(), {.ack_tail = "553=\x01", .establishes = false},
                 [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
                     expect_reject(peer, "1", "553", "A", "4");
                     EXPECT_FALSE(is_established(h));
                     EXPECT_TRUE(peer.write(
                         fix_frame("FIX.4.4", "35=A\x01" + header(1) + "98=0\x01" + "108=30\x01")));
                     EXPECT_TRUE(peer.write(order(2, "C2", "")));
                     expect_delivered(delivered, {"C2"});
                     EXPECT_TRUE(is_established(h));
                 });
}

// is_established's second item: a frame without 49 or 56 draws Reject 1 and the session goes on.
TEST(Capi108Live, NonValidating_AbsentCompId_Reject1_StaysEstablished) {
    with_session(fix44_path(), {.validate = false},
                 [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
                     EXPECT_TRUE(peer.write(
                         order_with_header(header_of(2, "absent", fix_utc_now(), "ISLD"), "N49")));
                     EXPECT_TRUE(peer.write(
                         order_with_header(header_of(3, "TW", fix_utc_now(), "absent"), "N56")));
                     EXPECT_TRUE(peer.write(order(4, "C4", "")));
                     expect_reject(peer, "2", "49", "D", "1");
                     expect_reject(peer, "3", "56", "D", "1");
                     expect_delivered(delivered, {"C4"});
                     EXPECT_TRUE(is_established(h));
                     EXPECT_EQ(send_order(h, "OUT"), FIXPP_ERR_OK);
                 });
}

// The same item for the peer's Logout, on either kind of session.
TEST(Capi108Live, LogoutWithoutCompId_Reject1_NotProcessed) {
    for (bool const validate : {false, true}) {
        SCOPED_TRACE(validate ? "validating" : "not validating");
        with_session(
            fix44_path(), {.validate = validate},
            [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
                EXPECT_TRUE(peer.write(fix_frame(
                    "FIX.4.4", "35=5\x01" + header_of(2, "absent", fix_utc_now(), "ISLD"))));
                EXPECT_TRUE(peer.write(order(3, "C3", "")));
                expect_reject(peer, "2", "49", "5", "1");
                expect_delivered(delivered, {"C3"});
                EXPECT_TRUE(is_established(h));
            });
    }
}

// is_established's first item, its CompID half, and send's clause: Reject 9, a Logout naming the
// value, established during the wait, sends refused, the end at the peer's Logout.
TEST(Capi108Live, WrongCompId_Reject9_Logout_SendRefusedDuringTheWait) {
    with_session(fix44_path(), {.validate = false},
                 [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
                     EXPECT_TRUE(peer.write(
                         order_with_header(header_of(2, "INTRUDER", fix_utc_now(), "ISLD"), "W2")));
                     expect_reject(peer, "2", "49", "D", "9");
                     auto const logout = peer.read_msg_type("5", kStep);
                     EXPECT_TRUE(logout.has_value()) << "no Logout";
                     EXPECT_TRUE(frame_field(logout.value_or(""), 58).contains("INTRUDER"));
                     EXPECT_TRUE(is_established(h)) << "during the wait";
                     EXPECT_EQ(send_order(h, "OUT"), FIXPP_ERR_SESSION_INVALID_STATE);
                     EXPECT_TRUE(is_established(h)) << "the send was not refused during the wait";
                     EXPECT_TRUE(peer.write(fix_frame("FIX.4.4", "35=5\x01" + header(3))));
                     expect_ends(h);
                     EXPECT_TRUE(delivered.snapshot().empty());
                 });
}

// close's clause: a close during the identity Logout's wait writes no Logout of its own.
TEST(Capi108Live, WrongBeginString_CloseDuringTheWait_OneLogout) {
    with_session(
        fix44_path(), {.validate = false, .closes = false},
        [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
            EXPECT_TRUE(peer.write(fix_frame(
                "FIX.4.2", "35=D\x01" + header(2) + "11=B2\x01" + std::string{kOrderFields})));
            auto const logout = peer.read_msg_type("5", kStep);
            EXPECT_TRUE(logout.has_value()) << "no Logout";
            EXPECT_TRUE(frame_field(logout.value_or(""), 58).contains("FIX.4.2"));
            EXPECT_TRUE(is_established(h)) << "during the wait";
            fixpp_error_t rc = FIXPP_ERR_UNKNOWN;
            std::thread closer{[&rc, h] { rc = fixpp_session_close(h); }};
            // Reads to the end of the connection, which close waits for.
            EXPECT_FALSE(peer.read_msg_type("5", kStep).has_value())
                << "a second Logout during the wait";
            closer.join();
            EXPECT_EQ(rc, FIXPP_ERR_OK);
            EXPECT_TRUE(delivered.snapshot().empty());
        });
}

// is_established's third item: an inbound Reject passes the SendingTime(52) check.
TEST(Capi108Live, InboundReject_StaleSendingTime_Reject10_LogoutAndTheWait) {
    with_session(fix44_path(), {.validate = false},
                 [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
                     EXPECT_TRUE(peer.write(fix_frame(
                         "FIX.4.4", "35=3\x01" + header_of(2, "TW", "20240101-00:00:00", "ISLD") +
                                        "45=1\x01")));
                     expect_reject(peer, "2", "52", "3", "10");
                     EXPECT_TRUE(peer.read_msg_type("5", kStep).has_value()) << "no Logout";
                     EXPECT_TRUE(is_established(h)) << "during the wait";
                     EXPECT_TRUE(peer.write(fix_frame("FIX.4.4", "35=5\x01" + header(3))));
                     expect_ends(h);
                     EXPECT_TRUE(delivered.snapshot().empty());
                 });
}

// An inbound Reject's values are checked too: on a session without validation its first empty one,
// on a validating one the dictionary (44 is not a field of MsgType 3).
TEST(Capi108Live, InboundReject_ValuesChecked_StaysEstablished) {
    with_session(fix44_path(), {.validate = false},
                 [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
                     EXPECT_TRUE(peer.write(
                         fix_frame("FIX.4.4", "35=3\x01" + header(2) + "45=1\x01" + "58=\x01")));
                     EXPECT_TRUE(peer.write(order(3, "C3", "")));
                     expect_reject(peer, "2", "58", "3", "4");
                     expect_delivered(delivered, {"C3"});
                     EXPECT_TRUE(is_established(h));
                 });
    with_session(fix44_path(), {}, [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
        EXPECT_TRUE(
            peer.write(fix_frame("FIX.4.4", "35=3\x01" + header(2) + "45=1\x01" + "44=1\x01")));
        EXPECT_TRUE(peer.write(order(3, "C3", "")));
        expect_reject(peer, "2", "44", "3", "2");
        expect_delivered(delivered, {"C3"});
        EXPECT_TRUE(is_established(h));
    });
}

// is_established's empty 52 item: Reject 4, where Reject 10 and a Logout ended the session.
TEST(Capi108Live, EmptySendingTime_Reject4_StaysEstablished) {
    for (bool const validate : {false, true}) {
        SCOPED_TRACE(validate ? "validating" : "not validating");
        with_session(
            fix44_path(), {.validate = validate},
            [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
                EXPECT_TRUE(peer.write(order_with_header(header_of(2, "TW", "", "ISLD"), "T2")));
                EXPECT_TRUE(peer.write(order(3, "C3", "")));
                expect_reject(peer, "2", "52", "D", "4");
                expect_delivered(delivered, {"C3"});
                // No Logout was written: the next of the two frames is the Heartbeat.
                EXPECT_TRUE(
                    peer.write(fix_frame("FIX.4.4", "35=1\x01" + header(4) + "112=T4\x01")));
                auto const answer = peer.read_until(
                    [](std::string const& f) {
                        return frame_field(f, 35) == "5" || frame_field(f, 112) == "T4";
                    },
                    kStep);
                EXPECT_EQ(frame_field(answer.value_or(""), 35), "0");
                EXPECT_TRUE(is_established(h));
            });
    }
}

// is_established's PossDup Logout item, its empty 52.
TEST(Capi108Live, PossDupLogout_EmptySendingTime_Reject4_StaysEstablished) {
    with_session(fix44_path(), {.validate = false},
                 [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
                     EXPECT_TRUE(peer.write(fix_frame("FIX.4.4",
                                                      "35=5\x01"
                                                      "34=2\x01"
                                                      "43=Y\x01"
                                                      "49=TW\x01"
                                                      "52=\x01"
                                                      "56=ISLD\x01"
                                                      "122=" +
                                                          fix_utc_now() + "\x01")));
                     EXPECT_TRUE(peer.write(order(3, "C3", "")));
                     expect_reject(peer, "2", "52", "5", "4");
                     expect_delivered(delivered, {"C3"});
                     EXPECT_TRUE(is_established(h));
                 });
}

// is_established's SequenceReset item: Rejected, not applied and not consumed, so MsgSeqNum 2 is
// still expected.
TEST(Capi108Live, NonValidating_GapFillWithEmptyValue_Reject4_NotApplied) {
    with_session(
        fix44_path(), {.validate = false},
        [](FixtRawPeer& peer, Delivered& delivered, fixpp_session_t* h) {
            EXPECT_TRUE(peer.write(fix_frame(
                "FIX.4.4", "35=4\x01" + header(2) + "123=Y\x01" + "36=10\x01" + "58=\x01")));
            EXPECT_TRUE(peer.write(order(2, "C2", "")));
            expect_reject(peer, "2", "58", "4", "4");
            expect_delivered(delivered, {"C2"});
            EXPECT_TRUE(is_established(h));
        });
}

}  // namespace
