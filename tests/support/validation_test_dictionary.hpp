// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/support/validation_test_dictionary.hpp
//
// 041-validation-gate-wiring T012/T013 — richer inline FIX 4.2 dictionary for
// validation-gate witness tests. Extends the minimal dictionary with:
//   - Logon (35=A) with required SendingTime(52), EncryptMethod(98), HeartBtInt(108)
//   - Heartbeat (35=0) with optional TestReqID(112)
//   - NewOrderSingle (35=D) with required ClOrdID(11), Side(54), TransactTime(60),
//     and optional OrderQty(38, INT) and Price(44, PRICE→FLOAT)
//   - A repeating group in Heartbeat is NOT needed for T012; group tests use D
//   - INT field: OrderQty(38), for type-nonconformant (reason=5) testing
//   - FLOAT field: Price(44, PRICE→FLOAT), for decimal-precision-loss (reason=6)
//   - Reject (35=3) with FIX.4.2's fields, SessionRejectReason(373) declared without an
//     enumeration, so a session Reject keeps every field it gives (108 T069a; research D1)
//
// NOTE: tag 38 in this dict is OrderQty (INT), distinct from
//       core::error::wire_required_field_missing(38) — that is the error SLOT
//       number, not a FIX tag. No clash at the dictionary level.
//
// The Logon message includes SendingTime(52) as a required header field (shared
// header), so an absent 52 in a Logon frame → wire_required_field_missing →
// reason=1. A present-but-malformed 52 passes (field_type_of(52)→String in the
// 7-value enum; no format check on String).
//
// Used by:
//   tests/session/test_validate_gate_inbound.cpp  (T012)
//   tests/session/test_validate_gate_logon_arm.cpp (T013)
#pragma once

#include <array>
#include <cstddef>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <memory>
#include <memory_resource>
#include <string>
#include <string_view>

namespace fixpp::test_support {

// FIX 4.2 XML with Logon(35=A), Heartbeat(35=0), Reject(35=3), NewOrderSingle(35=D).
// Header fields: BeginString(8), BodyLength(9), MsgType(35), SenderCompID(49),
//   TargetCompID(56), MsgSeqNum(34), SendingTime(52)[required].
// Notable typed fields for T012 validation witnesses:
//   - ClOrdID(11): STRING
//   - OrderQty(38): INT  — for type-nonconformant reason=5 witness
//   - Price(44): PRICE (→ Float in the 7-value field_type enum) — for reason=5/6
//   - Side(54): CHAR — for type-nonconformant (multi-byte) reason=5 witness
//   - TransactTime(60): UTCTIMESTAMP (→ String in 7-value enum; no format check)
//   - TestReqID(112): STRING
// The header field order must be: 8, 9, 35, 49, 56, 34, 52 (standard FIX order).
constexpr std::string_view kValidationTestFix42Xml = R"xml(
<fix major="4" minor="2">
  <header>
    <field number="8"  name="BeginString"  required="Y"/>
    <field number="9"  name="BodyLength"   required="Y"/>
    <field number="35" name="MsgType"      required="Y"/>
    <field number="49" name="SenderCompID" required="Y"/>
    <field number="56" name="TargetCompID" required="Y"/>
    <field number="34" name="MsgSeqNum"    required="Y"/>
    <field number="52" name="SendingTime"  required="Y"/>
  </header>
  <trailer>
    <field number="10" name="CheckSum" required="Y"/>
  </trailer>
  <messages>
    <message name="Heartbeat" msgtype="0" msgcat="admin">
      <field number="112" name="TestReqID" required="N"/>
    </message>
    <message name="Reject" msgtype="3" msgcat="admin">
      <field number="45"  name="RefSeqNum"           required="Y"/>
      <field number="371" name="RefTagID"            required="N"/>
      <field number="372" name="RefMsgType"          required="N"/>
      <field number="373" name="SessionRejectReason" required="N"/>
      <field number="58"  name="Text"                required="N"/>
    </message>
    <message name="Logon" msgtype="A" msgcat="admin">
      <field number="98"  name="EncryptMethod" required="Y"/>
      <field number="108" name="HeartBtInt"    required="Y"/>
    </message>
    <message name="NewOrderSingle" msgtype="D" msgcat="app">
      <field number="11"  name="ClOrdID"      required="Y"/>
      <field number="54"  name="Side"         required="Y"/>
      <field number="60"  name="TransactTime" required="Y"/>
      <field number="38"  name="OrderQty"     required="N"/>
      <field number="44"  name="Price"        required="N"/>
    </message>
    <!-- 083-group-delimiter-resolution T018: NEW msgtype "N" — additive only,
         does not touch A/0/D above. Carries the #208 B-2 nested-delimiter
         shape (contracts/consume_group.md; tests/wire/
         consume_group_nested_delim_test.cpp W-1): outer group NoOuter(100)
         is delimited by NoInner(200) — itself a nested group's own count
         tag, with InnerField(201) as NoInner's delimiter. Exists so
         tests/fuzz/fuzz_wire_validator.cpp's corpus can exercise the new
         consume_group descent (its definition in validator.hpp) — the shipped dict above
         has zero groups, so consume_group was otherwise unreachable from
         that harness. -->
    <message name="NestedGroupTest" msgtype="N" msgcat="app">
      <group name="NoOuter" required="N">
        <group name="NoInner" required="N">
          <field name="InnerField" required="N"/>
        </group>
      </group>
    </message>
  </messages>
  <fields>
    <field number="8"   name="BeginString"  type="STRING"/>
    <field number="9"   name="BodyLength"   type="INT"/>
    <field number="10"  name="CheckSum"     type="STRING"/>
    <field number="11"  name="ClOrdID"      type="STRING"/>
    <field number="34"  name="MsgSeqNum"    type="INT"/>
    <field number="35"  name="MsgType"      type="STRING"/>
    <field number="38"  name="OrderQty"     type="INT"/>
    <field number="44"  name="Price"        type="PRICE"/>
    <field number="49"  name="SenderCompID" type="STRING"/>
    <field number="52"  name="SendingTime"  type="UTCTIMESTAMP"/>
    <field number="54"  name="Side"         type="CHAR"/>
    <field number="56"  name="TargetCompID" type="STRING"/>
    <field number="60"  name="TransactTime" type="UTCTIMESTAMP"/>
    <field number="98"  name="EncryptMethod" type="INT"/>
    <field number="108" name="HeartBtInt"   type="INT"/>
    <field number="112" name="TestReqID"    type="STRING"/>
    <field number="45"  name="RefSeqNum"    type="INT"/>
    <field number="58"  name="Text"         type="STRING"/>
    <field number="371" name="RefTagID"     type="INT"/>
    <field number="372" name="RefMsgType"   type="STRING"/>
    <field number="373" name="SessionRejectReason" type="INT"/>
    <!-- T018: NestedGroupTest(N) group fields — see the message block above. -->
    <field number="100" name="NoOuter"      type="NUMINGROUP"/>
    <field number="200" name="NoInner"      type="NUMINGROUP"/>
    <field number="201" name="InnerField"   type="STRING"/>
  </fields>
</fix>
)xml";

/// Returns a shared_ptr<const Dictionary> backed by a heap-allocated PMR
/// monotonic buffer. Includes Logon(35=A), Heartbeat(35=0), NOS(35=D) with
/// typed fields for validation-gate witnesses (T012/T013).
[[nodiscard]] inline std::shared_ptr<const fixpp::dict::Dictionary>
make_validation_test_dictionary() {
    constexpr std::size_t kBufSize = 128U * 1024U;
    auto buf = std::make_unique<std::array<std::byte, kBufSize>>();
    auto* mr = new std::pmr::monotonic_buffer_resource{buf->data(), buf->size()};

    fixpp::dict::Dictionary d =
        fixpp::dict::XmlLoader{}.load_from_string(kValidationTestFix42Xml, mr);

    auto* raw_dict = new fixpp::dict::Dictionary{std::move(d)};
    auto* raw_buf = buf.release();
    return std::shared_ptr<const fixpp::dict::Dictionary>{
        raw_dict, [mr, raw_buf](const fixpp::dict::Dictionary* p) {
            delete p;
            delete mr;
            delete raw_buf;
        }};
}

// The validation test dictionary loaded as FIX 4.4, with DefaultApplVerID(1137) declared
// on the Logon: a FIXT.1.1 session's dictionary. It declares neither DefaultApplExtID(1407)
// nor ApplExtID(1156). 097-fix-latest-applverid-10 moved it here from the session tests'
// file-local copies, so every caller loads this one definition.
//
// Each text it rewrites is checked against kValidationTestFix42Xml at compile time: an
// edit of that XML which drops one fails the build here, instead of loading a dictionary
// the rewrite never reached. This header stays free of gtest, because a fuzz target
// includes it.
[[nodiscard]] inline std::shared_ptr<const fixpp::dict::Dictionary> fix44_dictionary_with_1137() {
    constexpr std::string_view kVersion = R"(<fix major="4" minor="2">)";
    constexpr std::string_view kLogonHeartBtInt =
        R"(<field number="108" name="HeartBtInt"    required="Y"/>)";
    constexpr std::string_view kTestReqIdField =
        R"(<field number="112" name="TestReqID"    type="STRING"/>)";
    static_assert(kValidationTestFix42Xml.contains(kVersion));
    static_assert(kValidationTestFix42Xml.contains(kLogonHeartBtInt));
    static_assert(kValidationTestFix42Xml.contains(kTestReqIdField));

    std::string xml{kValidationTestFix42Xml};
    auto replace_once = [&xml](std::string_view from, std::string_view to) {
        xml.replace(xml.find(from), from.size(), to);
    };
    replace_once(kVersion, R"(<fix major="4" minor="4">)");
    replace_once(kLogonHeartBtInt,
                 R"(<field number="108" name="HeartBtInt"    required="Y"/>)"
                 R"(<field number="1137" name="DefaultApplVerID" required="N"/>)");
    replace_once(kTestReqIdField,
                 R"(<field number="112" name="TestReqID"    type="STRING"/>)"
                 R"(<field number="1137" name="DefaultApplVerID" type="STRING"/>)");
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

// fixpp#215 item 1 (Option C, `.specify/215-dictionary-view.md` §6 seam 1) —
// SIBLING of kValidationTestFix42Xml, separately loaded, sharing the same
// `<fix major="4" minor="2">` (so which_session_version() is EQUAL between
// the two — the discriminating property this seam requires) and disagreeing
// on exactly one rule: OrderQty(38) on NewOrderSingle is required="Y" here,
// vs required="N" above.
constexpr std::string_view kValidationTestFix42XmlRequiredOrderQty = R"xml(
<fix major="4" minor="2">
  <header>
    <field number="8"  name="BeginString"  required="Y"/>
    <field number="9"  name="BodyLength"   required="Y"/>
    <field number="35" name="MsgType"      required="Y"/>
    <field number="49" name="SenderCompID" required="Y"/>
    <field number="56" name="TargetCompID" required="Y"/>
    <field number="34" name="MsgSeqNum"    required="Y"/>
    <field number="52" name="SendingTime"  required="Y"/>
  </header>
  <trailer>
    <field number="10" name="CheckSum" required="Y"/>
  </trailer>
  <messages>
    <message name="Heartbeat" msgtype="0" msgcat="admin">
      <field number="112" name="TestReqID" required="N"/>
    </message>
    <message name="Reject" msgtype="3" msgcat="admin">
      <field number="45"  name="RefSeqNum"           required="Y"/>
      <field number="371" name="RefTagID"            required="N"/>
      <field number="372" name="RefMsgType"          required="N"/>
      <field number="373" name="SessionRejectReason" required="N"/>
      <field number="58"  name="Text"                required="N"/>
    </message>
    <message name="Logon" msgtype="A" msgcat="admin">
      <field number="98"  name="EncryptMethod" required="Y"/>
      <field number="108" name="HeartBtInt"    required="Y"/>
    </message>
    <message name="NewOrderSingle" msgtype="D" msgcat="app">
      <field number="11"  name="ClOrdID"      required="Y"/>
      <field number="54"  name="Side"         required="Y"/>
      <field number="60"  name="TransactTime" required="Y"/>
      <field number="38"  name="OrderQty"     required="Y"/>
      <field number="44"  name="Price"        required="N"/>
    </message>
  </messages>
  <fields>
    <field number="8"   name="BeginString"  type="STRING"/>
    <field number="9"   name="BodyLength"   type="INT"/>
    <field number="10"  name="CheckSum"     type="STRING"/>
    <field number="11"  name="ClOrdID"      type="STRING"/>
    <field number="34"  name="MsgSeqNum"    type="INT"/>
    <field number="35"  name="MsgType"      type="STRING"/>
    <field number="38"  name="OrderQty"     type="INT"/>
    <field number="44"  name="Price"        type="PRICE"/>
    <field number="49"  name="SenderCompID" type="STRING"/>
    <field number="52"  name="SendingTime"  type="UTCTIMESTAMP"/>
    <field number="54"  name="Side"         type="CHAR"/>
    <field number="56"  name="TargetCompID" type="STRING"/>
    <field number="60"  name="TransactTime" type="UTCTIMESTAMP"/>
    <field number="98"  name="EncryptMethod" type="INT"/>
    <field number="108" name="HeartBtInt"   type="INT"/>
    <field number="112" name="TestReqID"    type="STRING"/>
    <field number="45"  name="RefSeqNum"    type="INT"/>
    <field number="58"  name="Text"         type="STRING"/>
    <field number="371" name="RefTagID"     type="INT"/>
    <field number="372" name="RefMsgType"   type="STRING"/>
    <field number="373" name="SessionRejectReason" type="INT"/>
  </fields>
</fix>
)xml";

/// Sibling of make_validation_test_dictionary(): SEPARATELY loaded (a
/// distinct Dictionary object — provenance identity in seam 1 is pointer
/// equality, so this must never be the same shared_ptr as the other
/// factory's), disagreeing on exactly one rule (OrderQty(38) required on
/// NewOrderSingle).
[[nodiscard]] inline std::shared_ptr<const fixpp::dict::Dictionary>
make_validation_test_dictionary_required_order_qty() {
    constexpr std::size_t kBufSize = 128U * 1024U;
    auto buf = std::make_unique<std::array<std::byte, kBufSize>>();
    auto* mr = new std::pmr::monotonic_buffer_resource{buf->data(), buf->size()};

    fixpp::dict::Dictionary d =
        fixpp::dict::XmlLoader{}.load_from_string(kValidationTestFix42XmlRequiredOrderQty, mr);

    auto* raw_dict = new fixpp::dict::Dictionary{std::move(d)};
    auto* raw_buf = buf.release();
    return std::shared_ptr<const fixpp::dict::Dictionary>{
        raw_dict, [mr, raw_buf](const fixpp::dict::Dictionary* p) {
            delete p;
            delete mr;
            delete raw_buf;
        }};
}

}  // namespace fixpp::test_support
