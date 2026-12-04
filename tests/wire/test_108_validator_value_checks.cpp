// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/wire/test_108_validator_value_checks.cpp — 108-inbound-refusal-reasons' validator cells
// (suite ValueChecks108, in wire_dict_tests, which carries label 108). Registered by tasks.md T008
// as a compiling stub; each cell task appends its cells here.
//
// CONDITION this file keeps, checked by reading: a cell that names a production symbol 108 adds
// says so in its task, and every other cell compiles on the base for its RED reading.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fixpp/core/error.hpp>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/table_view.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <fixpp/wire/parser.hpp>
#include <fixpp/wire/reject_reason_map.hpp>
#include <fixpp/wire/validator.hpp>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <memory_resource>
#include <optional>
#include <ostream>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/frame_view_factory.hpp"

// [RED-first] tasks.md T022 (contract C-9 row 17; FR-006): the reason map names an
// incorrect format 6, and an error it does not name 99, never 3. wire_field_value_truncated is
// still 6 (C-2.4's precision-loss edge, which the validator cannot reach with the configured
// decimal type, so the map is its witness).
TEST(ValueChecks108, ReasonMap_FormatIs6_Default99) {
    using fixpp::core::error;
    using fixpp::wire::wire_error_to_session_reject_reason;
    EXPECT_EQ(wire_error_to_session_reject_reason(error::wire_invalid_field_format), 6);
    EXPECT_EQ(wire_error_to_session_reject_reason(error::wire_field_value_truncated), 6);
    // Errors the map does not name: a store fault and an application's own veto.
    EXPECT_EQ(wire_error_to_session_reject_reason(error::store_io_failure), 99);
    EXPECT_EQ(wire_error_to_session_reject_reason(error::app_do_not_send), 99);
    // The slot tasks.md T026 adds (data-model E-4): an empty value is 4.
    EXPECT_EQ(wire_error_to_session_reject_reason(error::wire_field_value_empty), 4);
}

// ── tasks.md T043 (data-model E-4; contract C-2.1; spec D-8, D-18; owner Q3) ─────────────────────
//
// The validator's per-field order: has-value (4), format (6), enumeration (5), membership (2 or
// 0), in wire order, the first faulty field deciding. Each cell reads the reason through the
// reason map (wire_error_to_session_reject_reason) and the tag through validate's RefTagID out
// parameter, so it compiles on the base, where the empty value has no error slot of its own.

namespace {

namespace dd = fixpp::dict;
using fixpp::wire::access_mode;
using fixpp::wire::dictionary_driven_validator;
using fixpp::wire::Parser;

std::pmr::memory_resource* dict_resource108() {
    // Never destroyed, so that it outlives every static dictionary in this file.
    static auto* const mr = new std::pmr::monotonic_buffer_resource;
    return mr;
}

bool is_fix5(std::string const& file) { return file.rfind("FIX5", 0) == 0; }

// A stock dictionary under dictionaries/, loaded once; the FIX 5 application dictionaries in the
// form a FIXT route uses.
dd::table_view const& stock_table(std::string const& file) {
    static std::map<std::string, std::pair<std::unique_ptr<dd::Dictionary const>, dd::table_view>>
        cache;
    auto it = cache.find(file);
    if (it == cache.end()) {
        auto d = std::make_unique<dd::Dictionary const>(dd::XmlLoader{}.load(
            std::filesystem::path{FIXPP_DICT_DATA_DIR} / file, dict_resource108()));
        dd::table_view tv = is_fix5(file) ? d->as_table_view(dd::fixt_framing) : d->as_table_view();
        it = cache.emplace(file, std::make_pair(std::move(d), std::move(tv))).first;
    }
    return it->second.second;
}

std::string stock_xml(std::string const& file) {
    std::ifstream in{std::filesystem::path{FIXPP_DICT_DATA_DIR} / file, std::ios::binary};
    return std::string{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}

std::string begin_string_of(std::string const& file) {
    if (file == "FIX40.xml") return "FIX.4.0";
    if (file == "FIX41.xml") return "FIX.4.1";
    if (file == "FIX42.xml") return "FIX.4.2";
    if (file == "FIX43.xml") return "FIX.4.3";
    if (file == "FIX44.xml") return "FIX.4.4";
    return "FIXT.1.1";
}

std::vector<std::byte> frame108(std::string const& begin_string, std::string const& body) {
    std::string const pre =
        "8=" + begin_string + "\x01" + "9=" + std::to_string(body.size()) + "\x01" + body;
    unsigned sum = 0;
    for (unsigned char const c : pre) sum += c;
    std::string chk = std::to_string(sum % 256U);
    chk.insert(0, 3 - chk.size(), '0');
    std::string const full = pre + "10=" + chk + "\x01";
    std::vector<std::byte> out(full.size());
    std::memcpy(out.data(), full.data(), full.size());
    return out;
}

// What validate returned: the reason the map gives its error (-1 for a pass) and RefTagID (0
// when validate wrote none).
struct Verdict108 {
    int reason = -1;
    std::uint16_t ref_tag = 0;
};
std::ostream& operator<<(std::ostream& os, Verdict108 const& v) {
    return os << "reason " << v.reason << ", RefTagID " << v.ref_tag;
}

Verdict108 validate108(dd::table_view const& tv, std::string const& begin_string,
                       std::string const& body, dd::table_view const* envelope = nullptr) {
    dictionary_driven_validator const v{tv};
    std::vector<std::byte> const buf = frame108(begin_string, body);
    std::array<std::byte, 8192> stack{};
    std::pmr::monotonic_buffer_resource arena{stack.data(), stack.size(),
                                              std::pmr::null_memory_resource()};
    auto fv = fixpp::wire::test::make_frame_view(buf);
    if (!fv) {
        ADD_FAILURE() << "make_frame_view failed";
        return {};
    }
    Parser<access_mode::Index> parser{tv};
    auto mv = parser.parse(*fv, &arena);
    if (!mv) {
        ADD_FAILURE() << "parse failed";
        return {};
    }
    Verdict108 out;
    auto const r = v.validate(*mv, &arena, &out.ref_tag, envelope);
    if (!r) out.reason = fixpp::wire::wire_error_to_session_reject_reason(r.error());
    return out;
}

constexpr const char* kStockFiles[] = {"FIX44.xml",    "FIX42.xml",    "FIX43.xml",
                                       "FIX50SP2.xml", "FIX50SP1.xml", "FIX50.xml",
                                       "FIX41.xml",    "FIX40.xml",    "FIXT11.xml"};

struct RawField {
    std::uint16_t tag;
    std::string name;
    std::string type;
};

// The field definitions of a dictionary's XML, read as text: every <field number= name= type=>.
// Independent of the loader, so a datatype the loader skips still has a row.
std::vector<RawField> const& raw_fields(std::string const& file) {
    static std::map<std::string, std::vector<RawField>> cache;
    if (auto const it = cache.find(file); it != cache.end()) return it->second;
    std::string const xml = stock_xml(file);
    std::regex const re{"<field number='([0-9]+)' name='([^']+)' type='([A-Z_]+)'"};
    std::vector<RawField> out;
    for (std::sregex_iterator it{xml.begin(), xml.end(), re}, end; it != end; ++it) {
        out.push_back(RawField{static_cast<std::uint16_t>(std::stoi((*it)[1].str())),
                               (*it)[2].str(), (*it)[3].str()});
    }
    return cache.emplace(file, std::move(out)).first->second;
}

std::vector<std::string> const& raw_msg_types(std::string const& file) {
    static std::map<std::string, std::vector<std::string>> cache;
    if (auto const it = cache.find(file); it != cache.end()) return it->second;
    std::string const xml = stock_xml(file);
    std::regex const re{"<message name='[^']+' msgtype='([^']+)'"};
    std::vector<std::string> out;
    for (std::sregex_iterator it{xml.begin(), xml.end(), re}, end; it != end; ++it) {
        out.push_back((*it)[1].str());
    }
    return cache.emplace(file, std::move(out)).first->second;
}

// A field of datatype TYPE, placed: the first dictionary of kStockFiles that defines the type,
// its first field of that type that some MsgType of that dictionary admits, and that MsgType.
struct Placement {
    std::string file;
    std::string msg_type;
    std::uint16_t tag = 0;
};
std::optional<Placement> place(std::string const& type) {
    for (const char* f : kStockFiles) {
        std::string const file{f};
        auto const& tv = stock_table(file);
        auto const& mts = raw_msg_types(file);
        for (RawField const& rf : raw_fields(file)) {
            if (rf.type != type || rf.tag == 8 || rf.tag == 9 || rf.tag == 10 || rf.tag == 35) {
                continue;
            }
            for (auto const& mt : mts) {
                if (tv.field_valid_for(mt, rf.tag)) return Placement{file, mt, rf.tag};
            }
        }
    }
    return std::nullopt;
}

std::set<std::string> stock_datatypes() {
    std::set<std::string> out;
    for (const char* f : kStockFiles) {
        std::string const file{f};
        for (RawField const& rf : raw_fields(file)) out.insert(rf.type);
    }
    return out;
}

const std::string kHb44 =
    "35=0\x01"
    "34=2\x01"
    "49=A\x01"
    "52=20240101-00:00:00\x01"
    "56=B\x01";
const std::string kNos50Head =
    "35=D\x01"
    "1128=9\x01"
    "34=2\x01"
    "49=A\x01"
    "52=20240101-00:00:00\x01"
    "56=B\x01";
const std::string kNos50Body =
    "11=C\x01"
    "21=1\x01"
    "55=X\x01"
    "54=1\x01"
    "60=20240101-00:00:00\x01"
    "40=1\x01"
    "38=1\x01";

}  // namespace

// [RED-first] tasks.md T043: an empty value of every datatype the stock dictionaries define,
// String, Boolean and the types folded into String included, draws 4 naming the tag. The
// datatype set is read from the XML text, not through the loader, and each datatype is placed in
// a MsgType that admits it (field_valid_for), alone after MsgType(35), so membership cannot
// decide. A datatype with no placeable field fails the cell. Then the envelope branch: an empty
// SenderSubID(50) in the header of a FIX 5.0 SP2 NewOrderSingle judged against FIXT11.
TEST(ValueChecks108, EmptyValue_EveryType_Reason4) {
    auto const types = stock_datatypes();
    ASSERT_FALSE(types.empty()) << "no datatype read from the stock dictionaries";
    for (auto const& type : types) {
        auto const p = place(type);
        if (!p) {
            ADD_FAILURE() << "no field of datatype " << type << " is admitted by a MsgType";
            continue;
        }
        SCOPED_TRACE(type + ": " + p->file + " 35=" + p->msg_type + " tag " +
                     std::to_string(p->tag));
        auto const got =
            validate108(stock_table(p->file), begin_string_of(p->file),
                        "35=" + p->msg_type + "\x01" + std::to_string(p->tag) + "=\x01");
        EXPECT_EQ(got.reason, 4) << got;
        EXPECT_EQ(got.ref_tag, p->tag) << got;
    }

    SCOPED_TRACE("envelope: FIXT11 over FIX50SP2, 50= on a NewOrderSingle");
    auto const got = validate108(stock_table("FIX50SP2.xml"), "FIXT.1.1",
                                 kNos50Head + "50=\x01" + kNos50Body, &stock_table("FIXT11.xml"));
    EXPECT_EQ(got.reason, 4) << got;
    EXPECT_EQ(got.ref_tag, 50) << got;
}

// [RED-first] tasks.md T043 (owner Q3; spec D-18): a value of a checked datatype that does not
// match its syntax draws 6 naming the tag: Int, SeqNum, NumInGroup, Length, DayOfMonth, Char,
// Float and its decimal kinds, and Boolean (Y or N). Each is placed as in the cell above.
TEST(ValueChecks108, BadFormat_Reason6) {
    struct Row {
        const char* type;
        const char* value;
    };
    const Row rows[] = {{"INT", "1A"},    {"SEQNUM", "1A"},       {"NUMINGROUP", "1A"},
                        {"LENGTH", "1A"}, {"DAYOFMONTH", "1A"},   {"CHAR", "AB"},
                        {"FLOAT", "1.A"}, {"PRICE", "1.A"},       {"QTY", "1.A"},
                        {"AMT", "1.A"},   {"PRICEOFFSET", "1.A"}, {"PERCENTAGE", "1.A"},
                        {"BOOLEAN", "X"}};
    for (Row const& row : rows) {
        auto const p = place(row.type);
        if (!p) {
            ADD_FAILURE() << "no field of datatype " << row.type << " is admitted by a MsgType";
            continue;
        }
        SCOPED_TRACE(std::string{row.type} + "=" + row.value + ": " + p->file +
                     " 35=" + p->msg_type + " tag " + std::to_string(p->tag));
        auto const got = validate108(
            stock_table(p->file), begin_string_of(p->file),
            "35=" + p->msg_type + "\x01" + std::to_string(p->tag) + "=" + row.value + "\x01");
        EXPECT_EQ(got.reason, 6) << got;
        EXPECT_EQ(got.ref_tag, p->tag) << got;
    }
}

// [RED-first] tasks.md T043 (owner Q3): PossDupFlag(43)=X, a Boolean whose enumeration is Y and N,
// fails its format before its enumeration: 6, not 5. On a FIX 4.4 Heartbeat, and through the
// envelope branch on a FIX 5.0 SP2 NewOrderSingle judged against FIXT11.
TEST(ValueChecks108, Boolean43X_FormatBeforeEnum_Reason6) {
    {
        SCOPED_TRACE("FIX44 Heartbeat");
        auto const got = validate108(stock_table("FIX44.xml"), "FIX.4.4", kHb44 + "43=X\x01");
        EXPECT_EQ(got.reason, 6) << got;
        EXPECT_EQ(got.ref_tag, 43) << got;
    }
    {
        SCOPED_TRACE("envelope: FIXT11 over FIX50SP2, NewOrderSingle");
        auto const got =
            validate108(stock_table("FIX50SP2.xml"), "FIXT.1.1",
                        kNos50Head + "43=X\x01" + kNos50Body, &stock_table("FIXT11.xml"));
        EXPECT_EQ(got.reason, 6) << got;
        EXPECT_EQ(got.ref_tag, 43) << got;
    }
}

// [RED-first] tasks.md T043 (spec D-8): a tag the dictionary defines for other messages, carrying
// a bad value, is judged on its value before its membership. On a FIX 4.4 Heartbeat:
// OrderQty(38)=1.A draws 6 and Side(54)=Z draws 5, each naming the tag (neither is a member of
// Heartbeat, which alone would draw 2).
TEST(ValueChecks108, OrderPerField_FirstFaultDecides) {
    std::string const file{"FIX44.xml"};
    auto const& tv = stock_table(file);
    ASSERT_FALSE(tv.field_valid_for("0", 38)) << "38 must not be a member of Heartbeat";
    ASSERT_FALSE(tv.field_valid_for("0", 54)) << "54 must not be a member of Heartbeat";
    ASSERT_TRUE(tv.tag_defined(38) && tv.tag_defined(54));
    {
        SCOPED_TRACE("38=1.A");
        auto const got = validate108(tv, "FIX.4.4", kHb44 + "38=1.A\x01");
        EXPECT_EQ(got.reason, 6) << got;
        EXPECT_EQ(got.ref_tag, 38) << got;
    }
    {
        SCOPED_TRACE("54=Z");
        auto const got = validate108(tv, "FIX.4.4", kHb44 + "54=Z\x01");
        EXPECT_EQ(got.reason, 5) << got;
        EXPECT_EQ(got.ref_tag, 54) << got;
    }
}

// [RED-first] tasks.md T043 (spec D-8): a tag no stock table defines draws 4 when its value is
// empty (has-value runs first) and keeps 0 when it carries a value. FIX 4.4 Heartbeat, tag 9999.
TEST(ValueChecks108, UndefinedEmpty_Reason4) {
    std::string const file{"FIX44.xml"};
    auto const& tv = stock_table(file);
    ASSERT_FALSE(tv.tag_defined(9999)) << "9999 must be undefined";
    auto const empty = validate108(tv, "FIX.4.4", kHb44 + "9999=\x01");
    EXPECT_EQ(empty.reason, 4) << "9999=: " << empty;
    EXPECT_EQ(empty.ref_tag, 9999) << "9999=: " << empty;
    auto const valued = validate108(tv, "FIX.4.4", kHb44 + "9999=V\x01");
    EXPECT_EQ(valued.reason, 0) << "9999=V: " << valued;
    EXPECT_EQ(valued.ref_tag, 9999) << "9999=V: " << valued;
}

// [control] tasks.md T043 (spec D-18): a Float of valid syntax outside the range fixpp represents
// (a mantissa past INT64_MAX: decimal_overflow) is out of range, 5, naming the tag; teeth M-21.
// FIX 4.4 NewOrderSingle, OrderQty(38).
TEST(ValueChecks108, DecimalOverflow_Reason5) {
    std::string const file{"FIX44.xml"};
    auto const& tv = stock_table(file);
    ASSERT_TRUE(tv.field_valid_for("D", 38));
    auto const got = validate108(tv, "FIX.4.4",
                                 "35=D\x01"
                                 "34=2\x01"
                                 "49=A\x01"
                                 "52=20240101-00:00:00\x01"
                                 "56=B\x01"
                                 "38=99999999999999999999\x01");
    EXPECT_EQ(got.reason, 5) << got;
    EXPECT_EQ(got.ref_tag, 38) << got;
}
