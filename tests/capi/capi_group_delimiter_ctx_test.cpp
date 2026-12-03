// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/capi/capi_group_delimiter_ctx_test.cpp
//
// 083-group-delimiter-resolution T049 — the C-ABI construction-path witnesses
// (FR-018 / FR-018a / FR-018b; contracts/capi_group_grammar.md C-9.1..C-9.5).
//
// One rule on both paths: a message the BUILDER accepts is never rejected by
// the engine's own inbound validation on delimiter grounds, and vice versa.
//
//   W-11  ConstructionAcceptsIffValidationAccepts
//   W-11a CommitDoesNotRebuildTableViewPerMessage
//   W-11b DictFreeHandleStillSkipsDelimiterCheck
//   W-12  DisclosedDelimiterMoveRejectsOldOrder
//   W-13  GroupBeginStillAcceptsEveryRegisteredGroup
//
// Anchors: tasks.md T049/T053; contracts/capi_group_grammar.md; research.md D-10/D-13.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <memory_resource>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "capi_internal.hpp"
#include "capi_loopback_support.hpp"
#include "dictionary_internal.hpp"  // 083 T049: as_table_view_call_count() seam
#include "fix/c_api/engine.h"
#include "fix/c_api/message.h"
#include "fix/c_api/session.h"
#include "fixpp/dict/dictionary.hpp"
#include "fixpp/dict/orchestra_loader.hpp"
#include "fixpp/dict/xml_loader.hpp"

using namespace fixpp::capi_test;
using fixpp::dict::Dictionary;
using fixpp::dict::field_data_type;
using fixpp::dict::XmlLoader;

namespace {

// ── The DIVERGENT NESTED fixture (W-11) ─────────────────────────────────────
// `NoInner(500)` appears in BOTH messages, nested one level inside
// `NoWrap(400)` — so its context path is [400], NON-EMPTY, and a key off by one
// path element would produce a different key rather than an accidentally equal
// one. Its declaration order DIFFERS between the two messages:
//
//   D : NoWrap(400){ WrapA(401), NoInner(500){ InnerX(501), InnerY(502) } }
//         -> ("D", [400], 500) delimiter = 501
//   E : NoWrap(400){ WrapA(401), NoInner(500){ InnerY(502), InnerX(501) } }
//         -> ("E", [400], 500) delimiter = 502
//
// D is lexically first, so the dictionary-GLOBAL first-seen value for 500 is
// 501. In message E the context-correct delimiter (502) therefore DIFFERS from
// the global — which is what makes a fall-through to the global observable at
// all. A non-divergent fixture would pass either way and witness nothing.
constexpr std::string_view kDivergentNestedXml = R"xml(
<fix type="FIX" major="4" minor="2" servicepack="0">
  <header>
    <field name="BeginString"  required="Y"/>
    <field name="BodyLength"   required="Y"/>
    <field name="MsgType"      required="Y"/>
    <field name="SenderCompID" required="Y"/>
    <field name="TargetCompID" required="Y"/>
    <field name="MsgSeqNum"    required="Y"/>
    <field name="SendingTime"  required="Y"/>
  </header>
  <trailer>
    <field name="CheckSum" required="Y"/>
  </trailer>
  <fields>
    <field number="8"   name="BeginString"  type="STRING"/>
    <field number="9"   name="BodyLength"   type="INT"/>
    <field number="10"  name="CheckSum"     type="STRING"/>
    <field number="34"  name="MsgSeqNum"    type="SEQNUM"/>
    <field number="35"  name="MsgType"      type="STRING"/>
    <field number="49"  name="SenderCompID" type="STRING"/>
    <field number="52"  name="SendingTime"  type="UTCTIMESTAMP"/>
    <field number="56"  name="TargetCompID" type="STRING"/>
    <field number="11"  name="ClOrdID"      type="STRING"/>
    <field number="112" name="TestReqID"    type="STRING"/>
    <field number="400" name="NoWrap"       type="NUMINGROUP"/>
    <field number="401" name="WrapA"        type="STRING"/>
    <field number="500" name="NoInner"      type="NUMINGROUP"/>
    <field number="501" name="InnerX"       type="STRING"/>
    <field number="502" name="InnerY"       type="STRING"/>
    <field number="600" name="NoExtra"      type="NUMINGROUP"/>
    <field number="601" name="ExtraA"       type="STRING"/>
  </fields>
  <messages>
    <message name="Heartbeat" msgtype="0" msgcat="admin">
      <field name="TestReqID" required="N"/>
    </message>
    <message name="MsgD" msgtype="D" msgcat="app">
      <field name="ClOrdID" required="N"/>
      <group name="NoWrap" required="N">
        <field name="WrapA" required="N"/>
        <group name="NoInner" required="N">
          <field name="InnerX" required="N"/>
          <field name="InnerY" required="N"/>
        </group>
      </group>
    </message>
    <message name="MsgE" msgtype="E" msgcat="app">
      <field name="ClOrdID" required="N"/>
      <group name="NoWrap" required="N">
        <field name="WrapA" required="N"/>
        <group name="NoInner" required="N">
          <field name="InnerY" required="N"/>
          <field name="InnerX" required="N"/>
        </group>
      </group>
    </message>
    <!-- Gate B r1 C7 — MsgF declares NoExtra(600) only at its OWN root, never
         nested under NoWrap(400). Its bare delimiter (601) still resolves
         globally (Dictionary::group_first_field), so group_begin admits it
         anywhere; only the exact ("D", [400], 600) context is unregistered. -->
    <message name="MsgF" msgtype="F" msgcat="app">
      <group name="NoExtra" required="N">
        <field name="ExtraA" required="N"/>
      </group>
    </message>
  </messages>
</fix>
)xml";

// D reaches NoN(500) under two parents, NoP1(400) and NoP2(700), and NoB(510), whose delimiter
// is the Data field RawData(96), under the same two. W2 D-665-1 registers one context key per
// occurrence, so commit and the entry Data setter have an answer under each parent.
constexpr std::string_view kTwoParentsXml = R"xml(
<fix type="FIX" major="4" minor="2" servicepack="0">
  <header>
    <field name="BeginString"  required="Y"/>
    <field name="BodyLength"   required="Y"/>
    <field name="MsgType"      required="Y"/>
    <field name="SenderCompID" required="Y"/>
    <field name="TargetCompID" required="Y"/>
    <field name="MsgSeqNum"    required="Y"/>
    <field name="SendingTime"  required="Y"/>
  </header>
  <trailer>
    <field name="CheckSum" required="Y"/>
  </trailer>
  <fields>
    <field number="8"   name="BeginString"   type="STRING"/>
    <field number="9"   name="BodyLength"    type="INT"/>
    <field number="10"  name="CheckSum"      type="STRING"/>
    <field number="34"  name="MsgSeqNum"     type="SEQNUM"/>
    <field number="35"  name="MsgType"       type="STRING"/>
    <field number="49"  name="SenderCompID"  type="STRING"/>
    <field number="52"  name="SendingTime"   type="UTCTIMESTAMP"/>
    <field number="56"  name="TargetCompID"  type="STRING"/>
    <field number="95"  name="RawDataLength" type="LENGTH"/>
    <field number="96"  name="RawData"       type="DATA"/>
    <field number="400" name="NoP1"          type="NUMINGROUP"/>
    <field number="401" name="P1A"           type="STRING"/>
    <field number="500" name="NoN"           type="NUMINGROUP"/>
    <field number="501" name="NX"            type="STRING"/>
    <field number="502" name="NY"            type="STRING"/>
    <field number="510" name="NoB"           type="NUMINGROUP"/>
    <field number="511" name="BX"            type="STRING"/>
    <field number="700" name="NoP2"          type="NUMINGROUP"/>
    <field number="701" name="P2A"           type="STRING"/>
  </fields>
  <messages>
    <message name="MsgD" msgtype="D" msgcat="app">
      <group name="NoP1" required="N">
        <field name="P1A" required="N"/>
        <group name="NoN" required="N">
          <field name="NX" required="N"/>
          <field name="NY" required="N"/>
        </group>
        <group name="NoB" required="N">
          <field name="RawData" required="N"/>
          <field name="RawDataLength" required="N"/>
          <field name="BX" required="N"/>
        </group>
      </group>
      <group name="NoP2" required="N">
        <field name="P2A" required="N"/>
        <group name="NoN" required="N">
          <field name="NX" required="N"/>
          <field name="NY" required="N"/>
        </group>
        <group name="NoB" required="N">
          <field name="RawData" required="N"/>
          <field name="RawDataLength" required="N"/>
          <field name="BX" required="N"/>
        </group>
      </group>
    </message>
  </messages>
</fix>
)xml";

// The two parents of kTwoParentsXml: each one's count tag and its own delimiter.
struct ParentGroup {
    uint16_t count_tag;
    uint16_t delimiter;
};
constexpr std::array<ParentGroup, 2> kTwoParents{
    {{.count_tag = 400, .delimiter = 401}, {.count_tag = 700, .delimiter = 701}}};

// Groups whose only member the same message declares at another place too.
//   D: NoN(500) and NoM(510), siblings under NoP(400), share Y(501); NoA(520) and NoB(530), beside
//      them, share nothing.
//   E: NoR1(540) shares SenderSubID(50) with the header, NoR2(550) shares X(551) with the body's
//      root, which declares X after the group.
//   F: NoS(560) and NoT(570), siblings under NoP, share the Data field RawData(96), whose Length is
//      outside both.
//   G: NoC(580) under NoP shares nothing.
constexpr std::string_view kSharedMemberXml = R"xml(
<fix type="FIX" major="4" minor="2" servicepack="0">
  <header>
    <field name="BeginString"  required="Y"/>
    <field name="BodyLength"   required="Y"/>
    <field name="MsgType"      required="Y"/>
    <field name="SenderCompID" required="Y"/>
    <field name="TargetCompID" required="Y"/>
    <field name="MsgSeqNum"    required="Y"/>
    <field name="SendingTime"  required="Y"/>
    <field name="SenderSubID"  required="N"/>
  </header>
  <trailer>
    <field name="CheckSum" required="Y"/>
  </trailer>
  <fields>
    <field number="8"   name="BeginString"   type="STRING"/>
    <field number="9"   name="BodyLength"    type="INT"/>
    <field number="10"  name="CheckSum"      type="STRING"/>
    <field number="34"  name="MsgSeqNum"     type="SEQNUM"/>
    <field number="35"  name="MsgType"       type="STRING"/>
    <field number="49"  name="SenderCompID"  type="STRING"/>
    <field number="50"  name="SenderSubID"   type="STRING"/>
    <field number="52"  name="SendingTime"   type="UTCTIMESTAMP"/>
    <field number="56"  name="TargetCompID"  type="STRING"/>
    <field number="95"  name="RawDataLength" type="LENGTH"/>
    <field number="96"  name="RawData"       type="DATA"/>
    <field number="400" name="NoP"           type="NUMINGROUP"/>
    <field number="401" name="P1"            type="STRING"/>
    <field number="500" name="NoN"           type="NUMINGROUP"/>
    <field number="501" name="Y"             type="STRING"/>
    <field number="510" name="NoM"           type="NUMINGROUP"/>
    <field number="520" name="NoA"           type="NUMINGROUP"/>
    <field number="521" name="AX"            type="STRING"/>
    <field number="530" name="NoB"           type="NUMINGROUP"/>
    <field number="531" name="BX"            type="STRING"/>
    <field number="540" name="NoR1"          type="NUMINGROUP"/>
    <field number="550" name="NoR2"          type="NUMINGROUP"/>
    <field number="551" name="X"             type="STRING"/>
    <field number="560" name="NoS"           type="NUMINGROUP"/>
    <field number="570" name="NoT"           type="NUMINGROUP"/>
    <field number="580" name="NoC"           type="NUMINGROUP"/>
    <field number="581" name="CX"            type="STRING"/>
  </fields>
  <messages>
    <message name="MsgD" msgtype="D" msgcat="app">
      <group name="NoP" required="N">
        <field name="P1" required="N"/>
        <group name="NoN" required="N"><field name="Y" required="N"/></group>
        <group name="NoM" required="N"><field name="Y" required="N"/></group>
        <group name="NoA" required="N"><field name="AX" required="N"/></group>
        <group name="NoB" required="N"><field name="BX" required="N"/></group>
      </group>
    </message>
    <message name="MsgE" msgtype="E" msgcat="app">
      <group name="NoR1" required="N"><field name="SenderSubID" required="N"/></group>
      <group name="NoR2" required="N"><field name="X" required="N"/></group>
      <field name="X" required="N"/>
    </message>
    <message name="MsgF" msgtype="F" msgcat="app">
      <group name="NoP" required="N">
        <field name="P1" required="N"/>
        <field name="RawDataLength" required="N"/>
        <group name="NoS" required="N"><field name="RawData" required="N"/></group>
        <group name="NoT" required="N"><field name="RawData" required="N"/></group>
      </group>
    </message>
    <message name="MsgG" msgtype="G" msgcat="app">
      <group name="NoP" required="N">
        <field name="P1" required="N"/>
        <group name="NoC" required="N"><field name="CX" required="N"/></group>
      </group>
    </message>
  </messages>
</fix>
)xml";

// A group of kSharedMemberXml: its message, whether it sits under NoP(400) or at the root, its
// count tag and its delimiter.
struct GroupPlace {
    const char* msg_type;
    bool under_nop;
    uint16_t count_tag;
    uint16_t delimiter;
};
constexpr std::array<GroupPlace, 4> kSharedMemberPlaces{
    {{.msg_type = "D", .under_nop = true, .count_tag = 500, .delimiter = 501},
     {.msg_type = "D", .under_nop = true, .count_tag = 510, .delimiter = 501},
     {.msg_type = "E", .under_nop = false, .count_tag = 540, .delimiter = 50},
     {.msg_type = "E", .under_nop = false, .count_tag = 550, .delimiter = 551}}};

// Builds a session config over an inline dictionary, mirroring
// message_write_test.cpp's PMR/shared_ptr pattern.
fixpp_session_config_t* make_cfg_with_dict(std::string_view xml, const char* sender,
                                           const char* target) {
    constexpr std::size_t kBufSize = 256U * 1024U;
    auto buf = std::make_unique<std::array<std::byte, kBufSize>>();
    auto* mr = new std::pmr::monotonic_buffer_resource{buf->data(), buf->size()};
    Dictionary d = XmlLoader{}.load_from_string(xml, mr);
    auto* raw_dict = new Dictionary{std::move(d)};
    auto* raw_buf = buf.release();
    auto dict_ptr = std::shared_ptr<const Dictionary>{raw_dict, [mr, raw_buf](const Dictionary* p) {
                                                          delete p;
                                                          delete mr;
                                                          delete raw_buf;
                                                      }};
    auto* fd = new fixpp_dict{dict_ptr};
    auto* dict_handle = reinterpret_cast<fixpp_dict_t*>(fd);

    fixpp_session_config_t* sc = nullptr;
    EXPECT_EQ(fixpp_session_config_create(&sc), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_comp_ids(sc, sender, target), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_begin_string(sc, "FIX.4.2"), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_role(sc, FIXPP_ROLE_ACCEPTOR), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_heartbeat_seconds(sc, 30), FIXPP_ERR_OK);
    EXPECT_EQ(
        fixpp_session_config_set_security(sc, FIXPP_SECURITY_INSECURE_PLAIN_TCP, nullptr, nullptr),
        FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_dictionary(sc, dict_handle), FIXPP_ERR_OK);
    delete fd;
    return sc;
}

// Same, from a shipped dictionary FILE (W-12 runs on the real FIX44).
fixpp_session_config_t* make_cfg_from_file(const char* filename, const char* begin_string,
                                           const char* sender, const char* target) {
    constexpr std::size_t kArena = 64U * 1024U * 1024U;
    auto* storage = new std::byte[kArena];
    auto* mr = new std::pmr::monotonic_buffer_resource{storage, kArena};
    Dictionary d = XmlLoader{}.load(std::filesystem::path{FIXPP_DICT_DATA_DIR} / filename, mr);
    auto* raw_dict = new Dictionary{std::move(d)};
    auto dict_ptr = std::shared_ptr<const Dictionary>{raw_dict, [mr, storage](const Dictionary* p) {
                                                          delete p;
                                                          delete mr;
                                                          delete[] storage;
                                                      }};
    auto* fd = new fixpp_dict{dict_ptr};
    auto* dict_handle = reinterpret_cast<fixpp_dict_t*>(fd);

    fixpp_session_config_t* sc = nullptr;
    EXPECT_EQ(fixpp_session_config_create(&sc), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_comp_ids(sc, sender, target), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_begin_string(sc, begin_string), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_role(sc, FIXPP_ROLE_ACCEPTOR), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_heartbeat_seconds(sc, 30), FIXPP_ERR_OK);
    EXPECT_EQ(
        fixpp_session_config_set_security(sc, FIXPP_SECURITY_INSECURE_PLAIN_TCP, nullptr, nullptr),
        FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_dictionary(sc, dict_handle), FIXPP_ERR_OK);
    delete fd;
    return sc;
}

// Same, with NO dictionary configured (W-11b).
fixpp_session_config_t* make_cfg_dict_free(const char* sender, const char* target) {
    fixpp_session_config_t* sc = nullptr;
    EXPECT_EQ(fixpp_session_config_create(&sc), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_comp_ids(sc, sender, target), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_begin_string(sc, "FIX.4.2"), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_role(sc, FIXPP_ROLE_ACCEPTOR), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_session_config_set_heartbeat_seconds(sc, 30), FIXPP_ERR_OK);
    EXPECT_EQ(
        fixpp_session_config_set_security(sc, FIXPP_SECURITY_INSECURE_PLAIN_TCP, nullptr, nullptr),
        FIXPP_ERR_OK);
    return sc;
}

// Builds `35=E` carrying NoWrap(400) x1 whose nested NoInner(500) instance opens
// with `inner_first`, then commits. Returns the commit's error code.
fixpp_error_t build_and_commit_nested(fixpp_session_t* sess, uint16_t inner_first,
                                      uint16_t inner_second) {
    fixpp_msg_t* msg = nullptr;
    EXPECT_EQ(fixpp_msg_create_outbound(sess, "E", 1, &msg), FIXPP_ERR_OK);
    if (msg == nullptr) {
        return FIXPP_ERR_INVALID_HANDLE;
    }
    fixpp_group_builder_t* outer = nullptr;
    EXPECT_EQ(fixpp_msg_group_begin(msg, 400, &outer), FIXPP_ERR_OK);
    fixpp_entry_t* oe = nullptr;
    EXPECT_EQ(fixpp_group_builder_add_entry(outer, &oe), FIXPP_ERR_OK);
    // NoWrap's own delimiter is WrapA(401) in BOTH messages — held correct so
    // the only thing under test is the NESTED context's delimiter.
    EXPECT_EQ(fixpp_entry_set_string(oe, 401, "W", 1), FIXPP_ERR_OK);

    fixpp_group_builder_t* inner = nullptr;
    EXPECT_EQ(fixpp_entry_group_begin(oe, 500, &inner), FIXPP_ERR_OK);
    fixpp_entry_t* ie = nullptr;
    EXPECT_EQ(fixpp_group_builder_add_entry(inner, &ie), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_entry_set_string(ie, inner_first, "A", 1), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_entry_set_string(ie, inner_second, "B", 1), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_msg_group_end(msg, inner), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_msg_group_end(msg, outer), FIXPP_ERR_OK);

    const uint8_t* out = nullptr;
    std::size_t len = 0;
    fixpp_error_t const rc = fixpp_msg_commit(msg, &out, &len);
    fixpp_msg_destroy(msg);
    return rc;
}

// Builds `35=D` with one NoN(500) instance under `parent`, whose own first field is its
// delimiter, and commits. The NoN instance holds `first`, then `second`.
fixpp_error_t commit_non_under(fixpp_session_t* sess, ParentGroup parent, uint16_t first,
                               uint16_t second) {
    fixpp_msg_t* msg = nullptr;
    EXPECT_EQ(fixpp_msg_create_outbound(sess, "D", 1, &msg), FIXPP_ERR_OK);
    if (msg == nullptr) {
        return FIXPP_ERR_INVALID_HANDLE;
    }
    fixpp_group_builder_t* outer = nullptr;
    EXPECT_EQ(fixpp_msg_group_begin(msg, parent.count_tag, &outer), FIXPP_ERR_OK);
    fixpp_entry_t* oe = nullptr;
    EXPECT_EQ(fixpp_group_builder_add_entry(outer, &oe), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_entry_set_string(oe, parent.delimiter, "W", 1), FIXPP_ERR_OK);
    fixpp_group_builder_t* inner = nullptr;
    EXPECT_EQ(fixpp_entry_group_begin(oe, 500, &inner), FIXPP_ERR_OK);
    fixpp_entry_t* ie = nullptr;
    EXPECT_EQ(fixpp_group_builder_add_entry(inner, &ie), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_entry_set_string(ie, first, "A", 1), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_entry_set_string(ie, second, "B", 1), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_msg_group_end(msg, inner), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_msg_group_end(msg, outer), FIXPP_ERR_OK);
    const uint8_t* out = nullptr;
    std::size_t len = 0;
    fixpp_error_t const rc = fixpp_msg_commit(msg, &out, &len);
    fixpp_msg_destroy(msg);
    return rc;
}

// The code fixpp_entry_set_data(96) returns on an instance of `group_tag` under `parent`, after
// `first` (0: none) is set on that instance.
fixpp_error_t set_data_under(fixpp_session_t* sess, ParentGroup parent, uint16_t group_tag,
                             uint16_t first) {
    fixpp_msg_t* msg = nullptr;
    EXPECT_EQ(fixpp_msg_create_outbound(sess, "D", 1, &msg), FIXPP_ERR_OK);
    if (msg == nullptr) {
        return FIXPP_ERR_INVALID_HANDLE;
    }
    fixpp_group_builder_t* outer = nullptr;
    EXPECT_EQ(fixpp_msg_group_begin(msg, parent.count_tag, &outer), FIXPP_ERR_OK);
    fixpp_entry_t* oe = nullptr;
    EXPECT_EQ(fixpp_group_builder_add_entry(outer, &oe), FIXPP_ERR_OK);
    EXPECT_EQ(fixpp_entry_set_string(oe, parent.delimiter, "W", 1), FIXPP_ERR_OK);
    fixpp_group_builder_t* inner = nullptr;
    EXPECT_EQ(fixpp_entry_group_begin(oe, group_tag, &inner), FIXPP_ERR_OK);
    fixpp_entry_t* ie = nullptr;
    EXPECT_EQ(fixpp_group_builder_add_entry(inner, &ie), FIXPP_ERR_OK);
    if (first != 0) {
        EXPECT_EQ(fixpp_entry_set_string(ie, first, "A", 1), FIXPP_ERR_OK);
    }
    constexpr std::array<uint8_t, 3> kBlob{'a', 'b', 'c'};
    fixpp_error_t const rc = fixpp_entry_set_data(ie, 96, kBlob.data(), kBlob.size());
    fixpp_msg_destroy(msg);
    return rc;
}

// Builds one instance of `place`'s group, calls `fill` on it, and commits.
template <class Fill>
fixpp_error_t commit_one_instance(fixpp_session_t* sess, GroupPlace const& place, Fill fill) {
    fixpp_msg_t* msg = nullptr;
    EXPECT_EQ(fixpp_msg_create_outbound(sess, place.msg_type, 1, &msg), FIXPP_ERR_OK);
    if (msg == nullptr) {
        return FIXPP_ERR_INVALID_HANDLE;
    }
    fixpp_group_builder_t* outer = nullptr;
    fixpp_group_builder_t* group = nullptr;
    if (place.under_nop) {
        EXPECT_EQ(fixpp_msg_group_begin(msg, 400, &outer), FIXPP_ERR_OK);
        fixpp_entry_t* oe = nullptr;
        EXPECT_EQ(fixpp_group_builder_add_entry(outer, &oe), FIXPP_ERR_OK);
        EXPECT_EQ(fixpp_entry_set_string(oe, 401, "W", 1), FIXPP_ERR_OK);
        EXPECT_EQ(fixpp_entry_group_begin(oe, place.count_tag, &group), FIXPP_ERR_OK);
    } else {
        EXPECT_EQ(fixpp_msg_group_begin(msg, place.count_tag, &group), FIXPP_ERR_OK);
    }
    fixpp_entry_t* e = nullptr;
    EXPECT_EQ(fixpp_group_builder_add_entry(group, &e), FIXPP_ERR_OK);
    fill(e);
    EXPECT_EQ(fixpp_msg_group_end(msg, group), FIXPP_ERR_OK);
    if (outer != nullptr) {
        EXPECT_EQ(fixpp_msg_group_end(msg, outer), FIXPP_ERR_OK);
    }
    const uint8_t* out = nullptr;
    std::size_t len = 0;
    fixpp_error_t const rc = fixpp_msg_commit(msg, &out, &len);
    fixpp_msg_destroy(msg);
    return rc;
}

// The commit's code when the instance holds `first` alone.
fixpp_error_t commit_with_first(fixpp_session_t* sess, GroupPlace const& place, uint16_t first) {
    return commit_one_instance(sess, place, [first](fixpp_entry_t* e) {
        EXPECT_EQ(fixpp_entry_set_string(e, first, "A", 1), FIXPP_ERR_OK);
    });
}

// The code fixpp_entry_set_data(96) returns on an instance of `place`'s group, after `first`
// (0: none) is set on that instance, and the code of the commit that follows.
struct SetThenCommit {
    fixpp_error_t set_data;
    fixpp_error_t commit;
};
SetThenCommit set_data_then_commit(fixpp_session_t* sess, GroupPlace const& place, uint16_t first) {
    fixpp_error_t rc = FIXPP_ERR_INVALID_HANDLE;
    fixpp_error_t const committed =
        commit_one_instance(sess, place, [first, &rc](fixpp_entry_t* e) {
            if (first != 0) {
                EXPECT_EQ(fixpp_entry_set_string(e, first, "A", 1), FIXPP_ERR_OK);
            }
            constexpr std::array<uint8_t, 3> kBlob{'a', 'b', 'c'};
            rc = fixpp_entry_set_data(e, 96, kBlob.data(), kBlob.size());
        });
    return {.set_data = rc, .commit = committed};
}

struct SessionFixture {
    fixpp_engine_t* eng = nullptr;
    fixpp_session_t* sess = nullptr;
};

fixpp_error_t make_engine(fixpp_engine_t** out) {
    return fixpp_engine_create(make_engine_cfg(), 1, 0, out);
}

SessionFixture open_session(fixpp_session_config_t* sc) {
    SessionFixture f;
    EXPECT_EQ(make_engine(&f.eng), FIXPP_ERR_OK);
    set_loopback_endpoint(sc, "127.0.0.1", 0);
    EXPECT_EQ(fixpp_session_open(f.eng, sc, &f.sess), FIXPP_ERR_OK);
    return f;
}

struct DictFile {
    std::string label;
    std::string filename;
    bool is_orchestra;
};

std::vector<DictFile> const kAllTen{
    {.label = "FIX40", .filename = "FIX40.xml", .is_orchestra = false},
    {.label = "FIX41", .filename = "FIX41.xml", .is_orchestra = false},
    {.label = "FIX42", .filename = "FIX42.xml", .is_orchestra = false},
    {.label = "FIX43", .filename = "FIX43.xml", .is_orchestra = false},
    {.label = "FIX44", .filename = "FIX44.xml", .is_orchestra = false},
    {.label = "FIX50", .filename = "FIX50.xml", .is_orchestra = false},
    {.label = "FIX50SP1", .filename = "FIX50SP1.xml", .is_orchestra = false},
    {.label = "FIX50SP2", .filename = "FIX50SP2.xml", .is_orchestra = false},
    {.label = "FIXT11", .filename = "FIXT11.xml", .is_orchestra = false},
    {.label = "Orchestra FIX Latest", .filename = "OrchestraFIXLatest.xml", .is_orchestra = true},
};

}  // namespace

// ============================================================================
// W-11 — construction accepts iff validation accepts, BOTH directions, on a
// DIVERGENT context under a NON-EMPTY ancestor path (C-9.1 / C-9.2).
// ============================================================================
TEST(CapiGroupDelimiterCtx, ConstructionAcceptsIffValidationAccepts) {
    // Fixture pin, asserted rather than assumed: the context under test really
    // IS divergent, i.e. its own delimiter differs from the dictionary-global
    // first-seen value. Without this the case would pass on a fixture where a
    // fall-through to the global is unobservable, and witness nothing.
    {
        constexpr std::size_t kBufSize = 256U * 1024U;
        auto buf = std::make_unique<std::array<std::byte, kBufSize>>();
        std::pmr::monotonic_buffer_resource mr{buf->data(), buf->size()};
        auto const dict = XmlLoader{}.load_from_string(kDivergentNestedXml, &mr);
        auto const tv = dict.as_table_view();
        std::array<uint16_t, 1> const path400{400};
        EXPECT_EQ(dict.group_first_field(500), 501)
            << "fixture: the dictionary-GLOBAL first-seen delimiter for 500 must be D's (501).";
        EXPECT_EQ(tv.group_first_field("E", path400, uint16_t{500}), 502)
            << "fixture: E's own context ([400], 500) must resolve to 502 — otherwise this "
               "context is not divergent and the case witnesses nothing.";
    }

    // Direction 1: the CONTEXT-CORRECT opening tag (502) must COMMIT.
    {
        auto f = open_session(make_cfg_with_dict(kDivergentNestedXml, "CTXA", "CTXB"));
        EXPECT_EQ(build_and_commit_nested(f.sess, /*inner_first=*/502, /*inner_second=*/501),
                  FIXPP_ERR_OK)
            << "FR-018 / C-9.1: the builder must accept the order message E's OWN declaration "
               "defines (delimiter 502). Rejecting it would mean construction disagrees with "
               "inbound validation, which accepts exactly this order.";
        fixpp_engine_destroy(f.eng);
    }

    // Direction 2: the GLOBAL-first-seen opening tag (501) must be REJECTED.
    // This is the half that fails against a context-free resolution: pre-T052
    // the bare global says 501, so the wrong order was accepted and the right
    // one rejected — exactly inverted.
    {
        auto f = open_session(make_cfg_with_dict(kDivergentNestedXml, "CTXC", "CTXD"));
        EXPECT_EQ(build_and_commit_nested(f.sess, /*inner_first=*/501, /*inner_second=*/502),
                  FIXPP_ERR_TYPE_MISMATCH)
            << "FR-018: opening E's nested group with the DIFFERENT context's delimiter (501, "
               "D's) must be rejected at commit — inbound validation rejects it too.";
        fixpp_engine_destroy(f.eng);
    }
}

// ============================================================================
// W-11a — the table_view is built ONCE per opened session and NEVER per
// message (C-9.2a / D-13; `dict->as_table_view()` in the commit path is barred
// by [const §XV.1], a constitution violation rather than a slow path).
// ============================================================================
TEST(CapiGroupDelimiterCtx, CommitDoesNotRebuildTableViewPerMessage) {
    fixpp::dict::detail::reset_as_table_view_call_count();

    auto f = open_session(make_cfg_with_dict(kDivergentNestedXml, "CNTA", "CNTB"));
    auto const after_open = fixpp::dict::detail::as_table_view_call_count();

    // The session builds exactly one view at open. (Constructing the fixture
    // dictionary itself does not call as_table_view, so this is attributable.)
    EXPECT_EQ(after_open, 1U)
        << "C-9.2a: fixpp_session_open must build the session's table_view exactly ONCE.";

    constexpr int kMessages = 5;
    for (int i = 0; i < kMessages; ++i) {
        EXPECT_EQ(build_and_commit_nested(f.sess, 502, 501), FIXPP_ERR_OK) << "message " << i;
    }

    EXPECT_EQ(fixpp::dict::detail::as_table_view_call_count(), after_open)
        << "C-9.2a / [const §XV.1]: committing " << kMessages
        << " group-bearing messages must add ZERO as_table_view() calls. A per-message rebuild "
           "would be a constitution violation, not merely a slow path — and it is invisible to "
           "every functional assertion, which is why this counter exists.";
    fixpp_engine_destroy(f.eng);
}

// ============================================================================
// fixpp#215 item 1 / `.specify/215-dictionary-view.md` §5b, as amended by
// `.specify/495-493-486-dict-reify-copy.md` §6 (D-4, T-19(c)) — the public C ABI
// must SHARE the config snapshot's table owner into fixpp_session::tv_ (through
// shared_dictionary_view), not copy the table_view into a fresh control block.
// This tells a share from a copy, not an alias from a share: the registered
// SessionConfig::dict_snapshot also holds the table.
// ============================================================================
TEST(CapiGroupDelimiterCtx, SessionHandleSharesDictionarySnapshotTable) {
    auto f = open_session(make_cfg_with_dict(kDivergentNestedXml, "ALIA", "ALIB"));

    auto* sess = f.sess;
    ASSERT_NE(sess, nullptr);
    EXPECT_GT(sess->tv_.use_count(), 1L)
        << "fixpp_session::tv_ must SHARE the config snapshot's table (shared_dictionary_view), "
           "not copy the table_view. A copy has its own control block and reads exactly 1.";

    fixpp_engine_destroy(f.eng);
}

// ============================================================================
// fixpp#215 item 2 — a CONTEXT MISS at the commit path fails CLOSED.
//
// 083 T052 states that this site "must NEVER fall back to the bare global
// `dict->group_first_field(e.tag)`", because a fallback "would let the builder
// accept an order inbound validation rejects". It enforced that by not WRITING
// a bare call — but the 3-arg `table_view::group_first_field` it did call
// applies that same fallback INTERNALLY on a context miss (L-063-3), so the
// rule was stated and not enforced. `group_first_field_exact` reports the miss;
// the miss now joins `tv == nullptr` on TYPE_MISMATCH.
//
// REACHABLE WITHOUT A DICTIONARY BUG — which is why this witness exists rather
// than a "not reachable" note. Nothing on the way here checks the group against
// the MESSAGE's grammar:
//   * fixpp_msg_group_begin gates on the BARE store
//     (`dict_->group_first_field(group_tag) == 0`, message_write.cpp), so NoWrap
//     (400) is accepted on ANY msg_type because it is a group SOMEWHERE.
//   * entry_set_bytes_impl runs no check_dict at all — only framing-tag and
//     group-collision checks — so WrapA(401) goes in unchallenged.
// Heartbeat ("0") declares NO group in this fixture, so ("0", [], 400) has no
// context record while the bare store still answers 401.
//
// PRE-FIX BEHAVIOUR (what makes this a witness and not a tautology): the bare
// fallback resolved 400 -> 401, the instance below opens with exactly 401, so
// the delimiter check PASSED and this committed FIXPP_ERR_OK — a group the
// Heartbeat grammar does not declare, serialised onto the wire, which inbound
// validation rejects. That is precisely the FR-018 construction-vs-validation
// disagreement 083 exists to close.
// ============================================================================
TEST(CapiGroupDelimiterCtx, CommitFailsClosedOnAContextMissRatherThanUsingTheBareStore) {
    auto f = open_session(make_cfg_with_dict(kDivergentNestedXml, "MISSA", "MISSB"));

    fixpp_msg_t* msg = nullptr;
    ASSERT_EQ(fixpp_msg_create_outbound(f.sess, "0", 1, &msg), FIXPP_ERR_OK)
        << "Heartbeat is declared in this dictionary, so the handle must be creatable — the "
           "rejection under test must come from the COMMIT, not from message creation.";

    fixpp_group_builder_t* outer = nullptr;
    ASSERT_EQ(fixpp_msg_group_begin(msg, 400, &outer), FIXPP_ERR_OK)
        << "group_begin gates on the BARE store, so it accepts 400 on a message that does not "
           "declare it. If this ever starts rejecting, the miss becomes unreachable from here "
           "and this witness must be re-pointed rather than deleted.";
    fixpp_entry_t* oe = nullptr;
    ASSERT_EQ(fixpp_group_builder_add_entry(outer, &oe), FIXPP_ERR_OK);
    // 401 is exactly what the bare store resolves for 400 — so a fallback would
    // find the instance well-formed. The commit must reject on the MISS itself,
    // not on a delimiter mismatch.
    ASSERT_EQ(fixpp_entry_set_string(oe, 401, "W", 1), FIXPP_ERR_OK);
    ASSERT_EQ(fixpp_msg_group_end(msg, outer), FIXPP_ERR_OK);

    const uint8_t* out = nullptr;
    std::size_t len = 0;
    EXPECT_EQ(fixpp_msg_commit(msg, &out, &len), FIXPP_ERR_TYPE_MISMATCH)
        << "fixpp#215 item 2: (\"0\", [], 400) has no context record, so the delimiter is "
           "UNKNOWN in this message's grammar. Resolving it from the bare global store instead "
           "is the fallback 083 T052 forbids; the commit must fail closed.";
    fixpp_msg_destroy(msg);
    fixpp_engine_destroy(f.eng);
}

// ============================================================================
// W2 D-665-1 (.specify/665-736-group-context.md §0, ruling R-W2-57): the C writers read the same
// context store. A count tag one message reaches under two parents has a context key under each,
// so fixpp_msg_commit checks the group's delimiter there instead of failing closed on a context
// miss, and fixpp_entry_set_data refuses the occurrence's Data delimiter (message.h, C-ABI 1.20).
// Both parents are asserted, so the cells do not depend on which of the two a per-tag store keeps.
// ============================================================================
TEST(CapiGroupDelimiterCtx, W2CommitAcceptsAGroupUnderEachOfItsTwoParents) {
    auto f = open_session(make_cfg_with_dict(kTwoParentsXml, "TWOPA", "TWOPB"));
    for (ParentGroup const p : kTwoParents) {
        EXPECT_EQ(commit_non_under(f.sess, p, 501, 502), FIXPP_ERR_OK)
            << "NoN(500), delimiter first, under " << p.count_tag;
    }
    fixpp_engine_destroy(f.eng);
}

// The near miss: the same groups with a member that is not the delimiter first.
TEST(CapiGroupDelimiterCtx, W2CommitRefusesAWrongFirstFieldUnderEachOfItsTwoParents) {
    auto f = open_session(make_cfg_with_dict(kTwoParentsXml, "TWOPC", "TWOPD"));
    for (ParentGroup const p : kTwoParents) {
        EXPECT_EQ(commit_non_under(f.sess, p, 502, 501), FIXPP_ERR_TYPE_MISMATCH)
            << "NoN(500), NY first, under " << p.count_tag;
    }
    fixpp_engine_destroy(f.eng);
}

TEST(CapiGroupDelimiterCtx, W2EntrySetDataRefusesADataDelimiterUnderEachOfItsTwoParents) {
    auto f = open_session(make_cfg_with_dict(kTwoParentsXml, "TWOPE", "TWOPF"));
    for (ParentGroup const p : kTwoParents) {
        EXPECT_EQ(set_data_under(f.sess, p, 510, 0), FIXPP_ERR_TYPE_MISMATCH)
            << "RawData(96) is NoB(510)'s delimiter under " << p.count_tag;
        EXPECT_EQ(set_data_under(f.sess, p, 500, 501), FIXPP_ERR_OK)
            << "control: 96 is not NoN(500)'s delimiter under " << p.count_tag;
    }
    fixpp_engine_destroy(f.eng);
}

// Ruling R-W2-59: the other way one message gives a context entry less than the dictionary
// declares, a member it declares at another place too (a sibling group, the header, the body's
// root). Both groups of each pair are asserted, so the cells do not depend on which place a per-tag
// store keeps.
TEST(CapiGroupDelimiterCtx, W2CommitAcceptsAGroupWhoseOnlyMemberIsDeclaredElsewhereToo) {
    auto f = open_session(make_cfg_with_dict(kSharedMemberXml, "SHRDA", "SHRDB"));
    for (GroupPlace const& p : kSharedMemberPlaces) {
        EXPECT_EQ(commit_with_first(f.sess, p, p.delimiter), FIXPP_ERR_OK)
            << "35=" << p.msg_type << ", group " << p.count_tag;
    }
    fixpp_engine_destroy(f.eng);
}

// The near misses: the same groups opened with P1(401), and siblings that share no member.
TEST(CapiGroupDelimiterCtx, W2CommitRefusesAWrongFirstFieldInAGroupThatSharesItsOnlyMember) {
    auto f = open_session(make_cfg_with_dict(kSharedMemberXml, "SHRDC", "SHRDD"));
    for (GroupPlace const& p : kSharedMemberPlaces) {
        EXPECT_EQ(commit_with_first(f.sess, p, 401), FIXPP_ERR_TYPE_MISMATCH)
            << "35=" << p.msg_type << ", group " << p.count_tag;
    }
    fixpp_engine_destroy(f.eng);
}

TEST(CapiGroupDelimiterCtx, W2CommitAcceptsSiblingsWithDistinctMembers) {
    auto f = open_session(make_cfg_with_dict(kSharedMemberXml, "SHRDE", "SHRDF"));
    for (GroupPlace const& p :
         {GroupPlace{.msg_type = "D", .under_nop = true, .count_tag = 520, .delimiter = 521},
          GroupPlace{.msg_type = "D", .under_nop = true, .count_tag = 530, .delimiter = 531}}) {
        EXPECT_EQ(commit_with_first(f.sess, p, p.delimiter), FIXPP_ERR_OK)
            << "group " << p.count_tag;
        EXPECT_EQ(commit_with_first(f.sess, p, 401), FIXPP_ERR_TYPE_MISMATCH)
            << "group " << p.count_tag << ", P1 first";
    }
    fixpp_engine_destroy(f.eng);
}

TEST(CapiGroupDelimiterCtx, W2EntrySetDataRefusesADataDelimiterTwoSiblingsShare) {
    auto f = open_session(make_cfg_with_dict(kSharedMemberXml, "SHRDG", "SHRDH"));
    for (uint16_t const tag : {uint16_t{560}, uint16_t{570}}) {
        auto const r = set_data_then_commit(
            f.sess, {.msg_type = "F", .under_nop = true, .count_tag = tag, .delimiter = 96}, 0);
        EXPECT_EQ(r.set_data, FIXPP_ERR_TYPE_MISMATCH) << "RawData(96) is the delimiter of " << tag;
        EXPECT_EQ(r.commit, FIXPP_ERR_TYPE_MISMATCH) << "no instance of " << tag << " can be built";
    }
    EXPECT_EQ(
        set_data_then_commit(
            f.sess, {.msg_type = "G", .under_nop = true, .count_tag = 580, .delimiter = 581}, 581)
            .set_data,
        FIXPP_ERR_OK)
        << "control: 96 is not NoC(580)'s delimiter";
    fixpp_engine_destroy(f.eng);
}

// ============================================================================
// fixpp Gate B (PR #262 round 1), C7 — the WRONG-ANCESTOR axis of B-215-1's
// context miss. The sibling witness above covers a group opened on a message
// type that declares no group at all; this one covers a group the message
// DOES have another (correctly-nested) group under, but the SECOND group is
// opened at a nesting location the message never declares it at.
//
// MsgD declares NoWrap(400){WrapA(401), NoInner(500){...}} — so opening
// NoWrap(400) at the root IS a declared context: ("D", [], 400) resolves.
// MsgF separately declares NoExtra(600){ExtraA(601)} at ITS OWN root — so
// 600's bare/global delimiter (601) resolves via `group_first_field`, and
// `fixpp_entry_group_begin` (which gates on that SAME bare store, exactly
// like `fixpp_msg_group_begin`) admits opening 600 nested inside NoWrap's
// entry. But ("D", [400], 600) has no context record — MsgD never declares
// NoExtra anywhere, let alone nested under NoWrap — so this is a genuine
// wrong-ancestor miss, not a message-type miss.
//
// PRE-FIX BEHAVIOUR (what makes this a witness, not a tautology): the bare
// fallback resolves 600 -> 601, the instance below opens with exactly 601,
// so the delimiter check PASSED and this committed FIXPP_ERR_OK.
// ============================================================================
TEST(CapiGroupDelimiterCtx, CommitFailsClosedOnAWrongAncestorContextMiss) {
    auto f = open_session(make_cfg_with_dict(kDivergentNestedXml, "ANCA", "ANCB"));

    fixpp_msg_t* msg = nullptr;
    ASSERT_EQ(fixpp_msg_create_outbound(f.sess, "D", 1, &msg), FIXPP_ERR_OK);

    fixpp_group_builder_t* outer = nullptr;
    ASSERT_EQ(fixpp_msg_group_begin(msg, 400, &outer), FIXPP_ERR_OK)
        << "NoWrap(400) at the root IS declared for MsgD — the rejection under test must come "
           "from the NESTED group, not from opening the outer one.";
    fixpp_entry_t* oe = nullptr;
    ASSERT_EQ(fixpp_group_builder_add_entry(outer, &oe), FIXPP_ERR_OK);
    ASSERT_EQ(fixpp_entry_set_string(oe, 401, "W", 1), FIXPP_ERR_OK);

    fixpp_group_builder_t* inner = nullptr;
    ASSERT_EQ(fixpp_entry_group_begin(oe, 600, &inner), FIXPP_ERR_OK)
        << "entry_group_begin gates on the SAME bare store as msg_group_begin, so it accepts 600 "
           "nested under NoWrap even though MsgD never declares NoExtra there. If this ever "
           "starts rejecting, the miss becomes unreachable from here and this witness must be "
           "re-pointed rather than deleted.";
    fixpp_entry_t* ie = nullptr;
    ASSERT_EQ(fixpp_group_builder_add_entry(inner, &ie), FIXPP_ERR_OK);
    // 601 is exactly what the bare store resolves for 600 — so a fallback would
    // find the instance well-formed. The commit must reject on the MISS itself,
    // not on a delimiter mismatch.
    ASSERT_EQ(fixpp_entry_set_string(ie, 601, "Z", 1), FIXPP_ERR_OK);
    ASSERT_EQ(fixpp_msg_group_end(msg, inner), FIXPP_ERR_OK);
    ASSERT_EQ(fixpp_msg_group_end(msg, outer), FIXPP_ERR_OK);

    const uint8_t* out = nullptr;
    std::size_t len = 0;
    EXPECT_EQ(fixpp_msg_commit(msg, &out, &len), FIXPP_ERR_TYPE_MISMATCH)
        << "fixpp Gate B r1 C7: (\"D\", [400], 600) has no context record — MsgD never declares "
           "NoExtra nested under NoWrap. Resolving it from the bare global store instead is the "
           "fallback 083 T052 forbids; the commit must fail closed on the wrong-ancestor axis "
           "exactly as it does on the message-type axis.";
    fixpp_msg_destroy(msg);
    fixpp_engine_destroy(f.eng);
}

// ============================================================================
// W-11b — a DICT-FREE handle still skips the delimiter check entirely (C-9.4).
// "No dictionary" and "no view" are ONE state, so the dict-free disposition is
// unchanged by this feature.
// ============================================================================
TEST(CapiGroupDelimiterCtx, DictFreeHandleStillSkipsDelimiterCheck) {
    auto f = open_session(make_cfg_dict_free("DFA", "DFB"));

    fixpp_msg_t* msg = nullptr;
    // With no dictionary the msgtype is not validated either; "0" is accepted.
    ASSERT_EQ(fixpp_msg_create_outbound(f.sess, "0", 1, &msg), FIXPP_ERR_OK);
    ASSERT_NE(msg, nullptr);

    // MEASURED, correcting this case's first draft: a dict-free handle CAN open
    // a group. `group_begin`'s is-this-a-group predicate is dict-gated, and with
    // no dictionary there is nothing to reject against — so the builder is
    // permissive here and always has been. What C-9.4 actually says is that the
    // DELIMITER check is skipped, and that is what this case must pin.
    fixpp_group_builder_t* b = nullptr;
    ASSERT_EQ(fixpp_msg_group_begin(msg, 400, &b), FIXPP_ERR_OK)
        << "C-9.4: group_begin is dict-gated; with no dictionary it does not reject.";
    fixpp_entry_t* e = nullptr;
    ASSERT_EQ(fixpp_group_builder_add_entry(b, &e), FIXPP_ERR_OK);
    // Open the instance with a tag that would be the WRONG delimiter under the
    // divergent dictionary (501 is D's, not E's). With no dictionary this must
    // still commit: there is no delimiter to check against.
    ASSERT_EQ(fixpp_entry_set_string(e, 501, "A", 1), FIXPP_ERR_OK);
    ASSERT_EQ(fixpp_msg_group_end(msg, b), FIXPP_ERR_OK);

    const uint8_t* out = nullptr;
    std::size_t len = 0;
    EXPECT_EQ(fixpp_msg_commit(msg, &out, &len), FIXPP_ERR_OK)
        << "C-9.4: a dict-free handle must still commit — the delimiter check is SKIPPED, not "
           "failed closed. T052 added a fail-closed branch for a dictionary-PRESENT handle that "
           "cannot reach the session view; if that branch ever widened to cover the dict-free "
           "case it would break every dictionary-less C-ABI client, and this is the pin.";
    fixpp_msg_destroy(msg);
    fixpp_engine_destroy(f.eng);
}

// ============================================================================
// W-12 — a DISCLOSED delimiter move rejects the OLD construction order and
// accepts the new one, on a REAL shipped dictionary (FR-019 class (b)).
//
// FIX44 `CollateralRequest(AX)` / `NoExecs(124)`: the pre-083 engine resolved
// this context's delimiter from the dictionary-global first-seen value
// **32 (LastQty)**; AX's own declaration says **17 (ExecID)**. So an integrator
// who built this group opening with 32 was accepted before and is rejected now
// — which is exactly the behaviour change T069 discloses, and C-9.7 records
// that the old order was never schema-valid under declaration order, so SC-007
// is not violated.
// ============================================================================
TEST(CapiGroupDelimiterCtx, DisclosedDelimiterMoveRejectsOldOrder) {
    auto build_ax = [](fixpp_session_t* sess, uint16_t first_tag) {
        fixpp_msg_t* msg = nullptr;
        EXPECT_EQ(fixpp_msg_create_outbound(sess, "AX", 2, &msg), FIXPP_ERR_OK);
        if (msg == nullptr) {
            return FIXPP_ERR_INVALID_HANDLE;
        }
        fixpp_group_builder_t* b = nullptr;
        EXPECT_EQ(fixpp_msg_group_begin(msg, 124, &b), FIXPP_ERR_OK);
        fixpp_entry_t* e = nullptr;
        EXPECT_EQ(fixpp_group_builder_add_entry(b, &e), FIXPP_ERR_OK);
        EXPECT_EQ(fixpp_entry_set_string(e, first_tag, "X", 1), FIXPP_ERR_OK);
        EXPECT_EQ(fixpp_msg_group_end(msg, b), FIXPP_ERR_OK);
        const uint8_t* out = nullptr;
        std::size_t len = 0;
        fixpp_error_t const rc = fixpp_msg_commit(msg, &out, &len);
        fixpp_msg_destroy(msg);
        return rc;
    };

    // Fixture pin: this really is a disclosed MOVE — global says 32, AX says 17.
    {
        constexpr std::size_t kArena = 64U * 1024U * 1024U;
        auto storage = std::make_unique<std::byte[]>(kArena);
        std::pmr::monotonic_buffer_resource mr{storage.get(), kArena};
        auto const dict =
            XmlLoader{}.load(std::filesystem::path{FIXPP_DICT_DATA_DIR} / "FIX44.xml", &mr);
        auto const tv = dict.as_table_view();
        std::array<uint16_t, 0> const root{};
        ASSERT_EQ(tv.group_first_field("AX", root, uint16_t{124}), 17)
            << "fixture: AX/NoExecs(124) must resolve to its OWN declaration order (17/ExecID).";
    }

    {
        auto f = open_session(make_cfg_from_file("FIX44.xml", "FIX.4.4", "W12A", "W12B"));
        EXPECT_EQ(build_ax(f.sess, 17), FIXPP_ERR_OK)
            << "W-12: the NEW (correct) opening tag 17/ExecID must be accepted.";
        fixpp_engine_destroy(f.eng);
    }
    {
        auto f = open_session(make_cfg_from_file("FIX44.xml", "FIX.4.4", "W12C", "W12D"));
        EXPECT_EQ(build_ax(f.sess, 32), FIXPP_ERR_TYPE_MISMATCH)
            << "W-12: the OLD opening tag 32/LastQty — accepted pre-083 because the engine used "
               "the dictionary-GLOBAL first-seen delimiter — must now be rejected. This is the "
               "disclosed behaviour change (FR-019 class (b) / T069).";
        fixpp_engine_destroy(f.eng);
    }
}

// ============================================================================
// W-13 (T053) — `group_begin`'s is-this-a-group PREDICATE still answers for
// EVERY registered group, in all ten dictionaries.
//
// This is D-10's total-regression pin. T028/T030 delete the one-level component
// scan that used to populate the global `GroupDef.first_field_tag`, and the
// same global is what `is_group_collision`, `fixpp_msg_group_begin` and `fixpp_entry_group_begin`
// use as a bare predicate. If the repopulating projection ever leaves it 0, the C ABI's group_begin
// rejects EVERY group through a GA-frozen ABI — and the whole hazard is that this would otherwise
// be found by a client after release.
//
// C-9.5: those three sites are deliberately NOT converted to context-keyed
// lookups. Making them so would reject a group whose context the caller has not
// yet established, which is every group.
// ============================================================================
TEST(CapiGroupDelimiterCtx, GroupBeginStillAcceptsEveryRegisteredGroup) {
    std::size_t total_groups = 0;
    for (auto const& d : kAllTen) {
        constexpr std::size_t kArena = 64U * 1024U * 1024U;
        auto storage = std::make_unique<std::byte[]>(kArena);
        std::pmr::monotonic_buffer_resource mr{storage.get(), kArena};
        auto const path = d.is_orchestra
                              ? std::filesystem::path{FIXPP_ORCHESTRA_DATA_DIR} / d.filename
                              : std::filesystem::path{FIXPP_DICT_DATA_DIR} / d.filename;
        auto const dict = d.is_orchestra ? fixpp::dict::OrchestraLoader{}.load(path, &mr)
                                         : XmlLoader{}.load(path, &mr);

        std::set<uint16_t> real_groups;
        for (auto const& msg : dict.messages()) {
            auto const fields = dict.message_fields(msg.msg_type);
            std::set<uint16_t> nig;
            std::set<uint16_t> has_members;
            for (auto const& fr : fields) {
                if (fr.type == field_data_type::NumInGroup) {
                    nig.insert(fr.tag);
                }
                if (fr.group_no_tag != 0) {
                    has_members.insert(fr.group_no_tag);
                }
            }
            for (auto const g : nig) {
                if (has_members.contains(g)) {
                    real_groups.insert(g);
                }
            }
        }
        for (auto const g : real_groups) {
            ++total_groups;
            EXPECT_NE(dict.group_first_field(g), 0)
                << "C-9.5 / D-10: " << d.label << " group " << g
                << " answers 0 to the bare is-this-a-group predicate, so the C ABI's "
                   "fixpp_msg_group_begin would REJECT it — through a GA-frozen ABI. The "
                   "projection that repopulates GroupDef.first_field_tag (T028/T030) must never "
                   "leave a reachable group at 0.";
        }
    }
    // Non-vacuity: an empty sweep would pass silently.
    EXPECT_GT(total_groups, 1000U)
        << "W-13 censused only " << total_groups
        << " groups across all ten dictionaries — far too few; the sweep is not reaching them.";
}
