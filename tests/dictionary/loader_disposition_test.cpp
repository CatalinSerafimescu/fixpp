// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/dictionary/loader_disposition_test.cpp
//
// 083-group-delimiter-resolution T035 / T042 — the load-disposition witnesses
// for FR-006 (fail-closed default), FR-006a (explicit tolerant opt-in),
// FR-006c (per-loader exception type), FR-006d / C-3.6 (a group producing zero
// contexts must NOT fail closed) and FR-023 / C-3.4 (the Entity-2 completeness
// invariant).
//
// Anchors:
//   tasks:     specs/083-group-delimiter-resolution/tasks.md T035, T042
//   research:  research.md D-7 (+ its C-7.1 / C-7.3 precondition records)
//   contract:  contracts/group_ctx_delims.md C-6.1, C-6.1a, C-6.1b, C-3.4,
//              C-3.4a, C-3.6, C-3.7

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/error.hpp>
#include <fixpp/dict/loader_policy.hpp>
#include <fixpp/dict/orchestra_loader.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <fixpp/wire/parser.hpp>
#include <memory_resource>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

// Gate B r1 F1 (fixpp#216 P1-1): the direct `find_incomplete_group_context()`
// unit test and the FR-023 rejection-witness test seam, same pattern as
// tests/capi/capi_group_delimiter_ctx_test.cpp's W-11a include.
#include "dictionary_internal.hpp"
#include "support/frame_view_factory.hpp"
#include "support/table_view_test_access.hpp"

namespace {

using fixpp::dict::group_delimiter_collision_error;
using fixpp::dict::orchestra_parse_error;
using fixpp::dict::unresolved_group_policy;
using fixpp::dict::xml_parse_error;

// Gate B r1 F1: RAII guard for the FR-023 test seam
// (`detail::set_force_incomplete_group_context_for_testing`). Declared BEFORE
// any `try` in each user so a thrown exception still resets it — the flag is
// a process-global shared by every case in this 20-file bucket binary
// (dictionary_pure_tests).
struct ForceIncompleteGroupContextGuard {
    ForceIncompleteGroupContextGuard() {
        fixpp::dict::detail::set_force_incomplete_group_context_for_testing(true);
    }
    ~ForceIncompleteGroupContextGuard() {
        fixpp::dict::detail::set_force_incomplete_group_context_for_testing(false);
    }
};

// ── W-4/W-5 fixture: an OTHERWISE VALID dictionary carrying exactly one group
// whose delimiter cannot be resolved. `NoBad(700)` is declared as a group in
// message `V1` with NO children at all, so its document-order walk emits no
// first member. `NoGood(600)/FieldA(610)` is a well-formed sibling, present so
// the tolerant case can assert that the REST of the dictionary still loads —
// without it, "loads" would be indistinguishable from "loaded nothing".
constexpr std::string_view kUnresolvableGroupXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'>)"
    R"(<fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='9' name='BodyLength' type='INT'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoGood' type='NUMINGROUP'/>)"
    R"(<field number='610' name='FieldA' type='STRING'/>)"
    R"(<field number='700' name='NoBad' type='NUMINGROUP'/>)"
    R"(</fields>)"
    R"(<messages>)"
    R"(<message name='V1Msg' msgtype='V1' msgcat='app'>)"
    R"(<field name='BeginString' required='N'/>)"
    R"(<field name='BodyLength' required='N'/>)"
    R"(<field name='MsgType' required='N'/>)"
    R"(<field name='CheckSum' required='N'/>)"
    R"(<group name='NoGood' required='N'>)"
    R"(<field name='FieldA' required='N'/>)"
    R"(</group>)"
    R"(<group name='NoBad' required='N'></group>)"  // <- no members: unresolvable
    R"(</message>)"
    R"(</messages></fix>)";

// ── FR-006d / C-6.1a class 2 fixture: `NoBad(700)` is declared in <fields> and
// used as a group ONLY inside a component that no message references. It is
// therefore reachable from no message expansion and produces ZERO contexts, so
// C-6.1 must NOT fire even though its delimiter is likewise unresolved.
constexpr std::string_view kZeroContextGroupXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'>)"
    R"(<fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='9' name='BodyLength' type='INT'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoGood' type='NUMINGROUP'/>)"
    R"(<field number='610' name='FieldA' type='STRING'/>)"
    R"(<field number='700' name='NoBad' type='NUMINGROUP'/>)"
    R"(</fields>)"
    R"(<components>)"
    R"(<component name='UnreferencedComp'>)"
    R"(<group name='NoBad' required='N'></group>)"
    R"(</component>)"
    R"(</components>)"
    R"(<messages>)"
    R"(<message name='V1Msg' msgtype='V1' msgcat='app'>)"
    R"(<field name='BeginString' required='N'/>)"
    R"(<field name='BodyLength' required='N'/>)"
    R"(<field name='MsgType' required='N'/>)"
    R"(<field name='CheckSum' required='N'/>)"
    R"(<group name='NoGood' required='N'>)"
    R"(<field name='FieldA' required='N'/>)"
    R"(</group>)"
    R"(</message>)"
    R"(</messages></fix>)";

// ── C-3.4a's `!members.empty()` leg (T042): message `V2` reuses the
// NUMINGROUP-typed tag 600 as a PLAIN SCALAR <field>, contributing no context.
// That must not read as a completeness violation.
constexpr std::string_view kScalarReuseXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'>)"
    R"(<fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='9' name='BodyLength' type='INT'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoGood' type='NUMINGROUP'/>)"
    R"(<field number='610' name='FieldA' type='STRING'/>)"
    R"(</fields>)"
    R"(<messages>)"
    R"(<message name='V1Msg' msgtype='V1' msgcat='app'>)"
    R"(<field name='MsgType' required='N'/>)"
    R"(<group name='NoGood' required='N'>)"
    R"(<field name='FieldA' required='N'/>)"
    R"(</group>)"
    R"(</message>)"
    R"(<message name='V2Msg' msgtype='V2' msgcat='app'>)"
    R"(<field name='MsgType' required='N'/>)"
    R"(<field name='NoGood' required='N'/>)"  // scalar reuse, NOT a group here
    R"(</message>)"
    R"(</messages></fix>)";

// ── FR-006c / C-6.1b: the Orchestra twin of kUnresolvableGroupXml.
constexpr std::string_view kOrchestraUnresolvableXml =
    R"(<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository' )"
    R"(name='FIX' version='FIX.Latest_EP303'>)"
    R"(<fixr:datatypes>)"
    R"(<fixr:datatype name='String'/><fixr:datatype name='int'/>)"
    R"(<fixr:datatype name='NumInGroup'/>)"
    R"(</fixr:datatypes>)"
    R"(<fixr:fields>)"
    R"(<fixr:field id='35' name='MsgType' type='String'/>)"
    R"(<fixr:field id='700' name='NoBad' type='NumInGroup'/>)"
    R"(</fixr:fields>)"
    R"(<fixr:groups>)"
    R"(<fixr:group id='7000' name='BadGrp'>)"
    R"(<fixr:numInGroup id='700'/>)"
    R"(</fixr:group>)"
    R"(</fixr:groups>)"
    R"(<fixr:messages>)"
    R"(<fixr:message id='1' name='V1Msg' msgType='V1'>)"
    R"(<fixr:structure>)"
    R"(<fixr:fieldRef id='35'/>)"
    R"(<fixr:groupRef id='7000'/>)"
    R"(</fixr:structure>)"
    R"(</fixr:message>)"
    R"(</fixr:messages>)"
    R"(</fixr:repository>)";

// ── Gate B r1 F1 (fixpp#216): a WELL-FORMED Orchestra twin of
// kScalarReuseXml's `V1` message — group `NoGood(600)` has a real member
// `FieldA(610)`, so it loads and registers a context under the default policy
// with no seam involved. Used with `ForceIncompleteGroupContextGuard` to
// exercise the FR-023 throw itself (as `orchestra_parse_error`) on a
// dictionary that would otherwise load cleanly.
constexpr std::string_view kOrchestraValidGroupXml =
    R"(<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository' )"
    R"(name='FIX' version='FIX.Latest_EP303'>)"
    R"(<fixr:datatypes>)"
    R"(<fixr:datatype name='String'/><fixr:datatype name='int'/>)"
    R"(<fixr:datatype name='NumInGroup'/>)"
    R"(</fixr:datatypes>)"
    R"(<fixr:fields>)"
    R"(<fixr:field id='35' name='MsgType' type='String'/>)"
    R"(<fixr:field id='600' name='NoGood' type='NumInGroup'/>)"
    R"(<fixr:field id='610' name='FieldA' type='String'/>)"
    R"(</fixr:fields>)"
    R"(<fixr:groups>)"
    R"(<fixr:group id='6000' name='GoodGrp'>)"
    R"(<fixr:numInGroup id='600'/>)"
    R"(<fixr:fieldRef id='610'/>)"
    R"(</fixr:group>)"
    R"(</fixr:groups>)"
    R"(<fixr:messages>)"
    R"(<fixr:message id='1' name='V1Msg' msgType='V1'>)"
    R"(<fixr:structure>)"
    R"(<fixr:fieldRef id='35'/>)"
    R"(<fixr:groupRef id='6000'/>)"
    R"(</fixr:structure>)"
    R"(</fixr:message>)"
    R"(</fixr:messages>)"
    R"(</fixr:repository>)";

// ── Gate B r1 F1 (fixpp#261 PR review) — the FIX 4.0/4.1/4.2 legacy shape
// (L-063-1): the group count tag NoGood(600) is declared type='INT', not
// NUMINGROUP. Otherwise identical to kOrchestraValidGroupXml/
// kUnresolvableGroupXml's well-formed sibling — a real group with a real
// member, FieldA(610). Used with ForceIncompleteGroupContextGuard to prove
// the FR-023 completeness sweep now examines this population, which the
// datatype-gated predicate used to skip entirely.
constexpr std::string_view kIntTypedValidGroupXml =
    R"(<fix type='FIX' major='4' minor='2' servicepack='0'>)"
    R"(<fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='9' name='BodyLength' type='INT'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoGood' type='INT'/>)"
    R"(<field number='610' name='FieldA' type='STRING'/>)"
    R"(</fields>)"
    R"(<messages>)"
    R"(<message name='V1Msg' msgtype='V1' msgcat='app'>)"
    R"(<field name='MsgType' required='N'/>)"
    R"(<group name='NoGood' required='N'>)"
    R"(<field name='FieldA' required='N'/>)"
    R"(</group>)"
    R"(</message>)"
    R"(</messages></fix>)";

// ── Gate B r1 F1 (fixpp#261 PR review) — the Orchestra twin of
// kIntTypedValidGroupXml: NoGood(600) is declared type='int', not
// 'NumInGroup'.
constexpr std::string_view kOrchestraIntTypedValidGroupXml =
    R"(<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository' )"
    R"(name='FIX' version='FIX.Latest_EP303'>)"
    R"(<fixr:datatypes>)"
    R"(<fixr:datatype name='String'/><fixr:datatype name='int'/>)"
    R"(</fixr:datatypes>)"
    R"(<fixr:fields>)"
    R"(<fixr:field id='35' name='MsgType' type='String'/>)"
    R"(<fixr:field id='600' name='NoGood' type='int'/>)"
    R"(<fixr:field id='610' name='FieldA' type='String'/>)"
    R"(</fixr:fields>)"
    R"(<fixr:groups>)"
    R"(<fixr:group id='6000' name='GoodGrp'>)"
    R"(<fixr:numInGroup id='600'/>)"
    R"(<fixr:fieldRef id='610'/>)"
    R"(</fixr:group>)"
    R"(</fixr:groups>)"
    R"(<fixr:messages>)"
    R"(<fixr:message id='1' name='V1Msg' msgType='V1'>)"
    R"(<fixr:structure>)"
    R"(<fixr:fieldRef id='35'/>)"
    R"(<fixr:groupRef id='6000'/>)"
    R"(</fixr:structure>)"
    R"(</fixr:message>)"
    R"(</fixr:messages>)"
    R"(</fixr:repository>)";

// ── Gate B r1 F1 (fixpp#261 PR review) — the Int-typed twin of
// kScalarReuseXml: V1 declares NoGood(600) [type='INT'] as a real group with
// member FieldA(610); V2 reuses tag 600 as a plain scalar <field>. Pins that
// C-3.4a's `!members.empty()` exclusion still holds once the sweep's
// candidate source is the DICTIONARY-WIDE structural tag set rather than a
// per-message type test — the false-rejection widening the fix queue warns
// against would flag V2 even though it contributes no context.
constexpr std::string_view kIntTypedScalarReuseXml =
    R"(<fix type='FIX' major='4' minor='2' servicepack='0'>)"
    R"(<fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='9' name='BodyLength' type='INT'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoGood' type='INT'/>)"
    R"(<field number='610' name='FieldA' type='STRING'/>)"
    R"(</fields>)"
    R"(<messages>)"
    R"(<message name='V1Msg' msgtype='V1' msgcat='app'>)"
    R"(<field name='MsgType' required='N'/>)"
    R"(<group name='NoGood' required='N'>)"
    R"(<field name='FieldA' required='N'/>)"
    R"(</group>)"
    R"(</message>)"
    R"(<message name='V2Msg' msgtype='V2' msgcat='app'>)"
    R"(<field name='MsgType' required='N'/>)"
    R"(<field name='NoGood' required='N'/>)"  // scalar reuse, NOT a group here
    R"(</message>)"
    R"(</messages></fix>)";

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

// ── fixpp#264 fixture: a COMPLETE dictionary whose deepest group context has an
// ancestor chain one longer than `kMaxGroupContextDepth`. Past the clamp was the
// only region where the FR-023 completeness probe and the registration path could
// build different keys for the same context, and one-past is the minimum that
// reaches it. Since W2 D-665-1 neither builds a key from the parent relation: the
// registration path keys each capture by its own path, and the narrowed check asks
// each count tag for a capture in its message (R-W2-7); the fixture still pins that
// a complete deep dictionary loads and resolves.
//
// Shape: `NoA<i>` count tags nested one inside the next, each declaring its own
// scalar `D<i>` BEFORE its nested child group so document order gives every one
// of them a resolvable first member. That ordering is load-bearing: a group
// whose first emission is its child group's count tag still resolves, but a
// group with NO scalar and no child at all would trip xml_loader's FR-006
// `captured == 0` disposition and the load would be rejected for an unrelated
// reason — indistinguishable, from the outside, from the rejection this fixture
// exists to catch. `NoLeaf` sits inside the innermost `NoA<i>` with its own
// member `LeafF`, so ITS parent path — ancestors only, own `no_tag` excluded
// (C-1.3 / Entity 1) — is the full `kDeepChainLen` chain.
//
// Nothing here is malformed: every group has a member and every field is
// declared, so a rejection of this input is a false rejection of valid input.
// Derived, not hardcoded: the fixture must sit exactly one level past the
// clamp, which is the minimal chain length at which two clamp orders can
// disagree. A literal here would silently stop reproducing #264 if K grew.
inline constexpr std::uint16_t kDeepChainLen =
    static_cast<std::uint16_t>(fixpp::dict::kMaxGroupContextDepth + 1);
static_assert(kDeepChainLen > fixpp::dict::kMaxGroupContextDepth,
              "the fixture must nest PAST the clamp or it pins nothing");
inline constexpr std::uint16_t kDeepCountBase = 900;   // NoA<i> = 900 + i
inline constexpr std::uint16_t kDeepDelimBase = 1000;  // D<i>   = 1000 + i
inline constexpr std::uint16_t kDeepLeafNoTag = 9000;
inline constexpr std::uint16_t kDeepLeafDelim = 9001;

// ── fixpp#264 review (F1) fixture: two DISTINCT contexts for the same group
// whose ancestor chains differ only PAST the clamp, so they collapse to one
// `group_ctx_key`. `NoLeaf` is declared under two siblings at level K+1, so its
// two chains are `[NoA1..NoAK, NoX]` and `[NoA1..NoAK, NoY]` — identical in
// their first K elements, which is all the key keeps.
//
// The two contexts also declare DIFFERENT delimiters, which is what makes the
// collision harmful rather than merely redundant: whichever record survives a
// key-based dedup answers for both, so a message nested under the loser parses
// with the winner's delimiter.
[[nodiscard]] std::string make_clamp_collision_xml() {
    auto const k = static_cast<std::uint16_t>(fixpp::dict::kMaxGroupContextDepth);
    std::string xml = R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
                      R"(<field number='35' name='MsgType' type='STRING'/>)";
    for (std::uint16_t i = 1; i <= k; ++i) {
        xml += "<field number='" + std::to_string(kDeepCountBase + i) + "' name='NoA" +
               std::to_string(i) + "' type='NUMINGROUP'/>";
        xml += "<field number='" + std::to_string(kDeepDelimBase + i) + "' name='D" +
               std::to_string(i) + "' type='STRING'/>";
    }
    xml += R"(<field number='920' name='NoX' type='NUMINGROUP'/>)"
           R"(<field number='921' name='NoY' type='NUMINGROUP'/>)"
           R"(<field number='1920' name='DX' type='STRING'/>)"
           R"(<field number='1921' name='DY' type='STRING'/>)"
           R"(<field number='9000' name='NoLeaf' type='NUMINGROUP'/>)"
           R"(<field number='9001' name='LX' type='STRING'/>)"
           R"(<field number='9002' name='LY' type='STRING'/>)"
           R"(</fields><messages><message name='ClashMsg' msgtype='C' msgcat='app'>)"
           R"(<field name='MsgType' required='N'/>)";
    for (std::uint16_t i = 1; i <= k; ++i) {
        xml += "<group name='NoA" + std::to_string(i) + "' required='N'>";
        xml += "<field name='D" + std::to_string(i) + "' required='N'/>";
    }
    // Two siblings at level K+1, each declaring NoLeaf with its OWN delimiter.
    xml += R"(<group name='NoX' required='N'><field name='DX' required='N'/>)"
           R"(<group name='NoLeaf' required='N'><field name='LX' required='N'/></group></group>)"
           R"(<group name='NoY' required='N'><field name='DY' required='N'/>)"
           R"(<group name='NoLeaf' required='N'><field name='LY' required='N'/></group></group>)";
    for (std::uint16_t i = 0; i < k; ++i) {
        xml += "</group>";
    }
    xml += R"(</message></messages></fix>)";
    return xml;
}

// ── fixpp#264 review F1, ORCHESTRA twin: the same clamp collision as
// `make_clamp_collision_xml()`, in Orchestra's grammar. FR-005 / C-1.5 — a
// one-loader fix is a half-restructure, and the Orchestra throw shipped without
// a witness of its own.
//
// `NoLeaf(9000)` is declared by TWO group definitions (ids 6100/6101) with
// DIFFERENT first members, referenced from two siblings at level K+1, so its two
// ancestor chains agree in their first K entries and diverge only past the
// clamp.
[[nodiscard]] std::string make_orchestra_clamp_collision_xml() {
    auto const k = static_cast<std::uint16_t>(fixpp::dict::kMaxGroupContextDepth);
    std::string xml =
        R"(<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository' )"
        R"(name='FIX' version='FIX.Latest_EP303'>)"
        R"(<fixr:datatypes><fixr:datatype name='String'/><fixr:datatype name='int'/>)"
        R"(<fixr:datatype name='NumInGroup'/></fixr:datatypes>)"
        R"(<fixr:fields><fixr:field id='35' name='MsgType' type='String'/>)";
    for (std::uint16_t i = 1; i <= k; ++i) {
        xml += "<fixr:field id='" + std::to_string(kDeepCountBase + i) + "' name='NoA" +
               std::to_string(i) + "' type='NumInGroup'/>";
        xml += "<fixr:field id='" + std::to_string(kDeepDelimBase + i) + "' name='D" +
               std::to_string(i) + "' type='String'/>";
    }
    xml += R"(<fixr:field id='920' name='NoX' type='NumInGroup'/>)"
           R"(<fixr:field id='921' name='NoY' type='NumInGroup'/>)"
           R"(<fixr:field id='1920' name='DX' type='String'/>)"
           R"(<fixr:field id='1921' name='DY' type='String'/>)"
           R"(<fixr:field id='9000' name='NoLeaf' type='NumInGroup'/>)"
           R"(<fixr:field id='9001' name='LX' type='String'/>)"
           R"(<fixr:field id='9002' name='LY' type='String'/>)"
           R"(</fixr:fields><fixr:groups>)";
    // A<i> holds its own scalar then a groupRef to A<i+1>; the innermost holds
    // both level-K+1 siblings.
    for (std::uint16_t i = 1; i <= k; ++i) {
        xml += "<fixr:group id='" + std::to_string(6000 + i) + "' name='AGrp" + std::to_string(i) +
               "'><fixr:numInGroup id='" + std::to_string(kDeepCountBase + i) +
               "'/><fixr:fieldRef id='" + std::to_string(kDeepDelimBase + i) + "'/>";
        if (i < k) {
            xml += "<fixr:groupRef id='" + std::to_string(6000 + i + 1) + "'/>";
        } else {
            xml += R"(<fixr:groupRef id='6020'/><fixr:groupRef id='6021'/>)";
        }
        xml += "</fixr:group>";
    }
    xml += R"(<fixr:group id='6020' name='XGrp'><fixr:numInGroup id='920'/>)"
           R"(<fixr:fieldRef id='1920'/><fixr:groupRef id='6100'/></fixr:group>)"
           R"(<fixr:group id='6021' name='YGrp'><fixr:numInGroup id='921'/>)"
           R"(<fixr:fieldRef id='1921'/><fixr:groupRef id='6101'/></fixr:group>)"
           // Same no_tag, DIFFERENT delimiter — the whole point.
           R"(<fixr:group id='6100' name='LeafUnderX'><fixr:numInGroup id='9000'/>)"
           R"(<fixr:fieldRef id='9001'/></fixr:group>)"
           R"(<fixr:group id='6101' name='LeafUnderY'><fixr:numInGroup id='9000'/>)"
           R"(<fixr:fieldRef id='9002'/></fixr:group>)"
           R"(</fixr:groups><fixr:messages>)"
           R"(<fixr:message id='1' name='ClashMsg' msgType='C'><fixr:structure>)"
           R"(<fixr:fieldRef id='35'/><fixr:groupRef id='6001'/>)"
           R"(</fixr:structure></fixr:message></fixr:messages></fixr:repository>)";
    return xml;
}

[[nodiscard]] std::string make_deep_nesting_xml() {
    std::string xml = R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
                      R"(<field number='8' name='BeginString' type='STRING'/>)"
                      R"(<field number='9' name='BodyLength' type='INT'/>)"
                      R"(<field number='10' name='CheckSum' type='STRING'/>)"
                      R"(<field number='35' name='MsgType' type='STRING'/>)";
    for (std::uint16_t i = 1; i <= kDeepChainLen; ++i) {
        xml += "<field number='" + std::to_string(kDeepCountBase + i) + "' name='NoA" +
               std::to_string(i) + "' type='NUMINGROUP'/>";
        xml += "<field number='" + std::to_string(kDeepDelimBase + i) + "' name='D" +
               std::to_string(i) + "' type='STRING'/>";
    }
    xml +=
        "<field number='" + std::to_string(kDeepLeafNoTag) + "' name='NoLeaf' type='NUMINGROUP'/>";
    xml += "<field number='" + std::to_string(kDeepLeafDelim) + "' name='LeafF' type='STRING'/>";
    xml += R"(</fields><messages><message name='DeepMsg' msgtype='M' msgcat='app'>)"
           R"(<field name='MsgType' required='N'/>)";
    for (std::uint16_t i = 1; i <= kDeepChainLen; ++i) {
        xml += "<group name='NoA" + std::to_string(i) + "' required='N'>";
        xml += "<field name='D" + std::to_string(i) + "' required='N'/>";
    }
    xml += "<group name='NoLeaf' required='N'><field name='LeafF' required='N'/></group>";
    for (std::uint16_t i = 0; i < kDeepChainLen; ++i) {
        xml += "</group>";
    }
    xml += R"(</message></messages></fix>)";
    return xml;
}

}  // namespace

// ============================================================================
// W-4 — an unresolvable group is REJECTED under the fail-closed DEFAULT, and
// the diagnostic NAMES the offending group (FR-006 / C-6.1).
// ============================================================================
TEST(LoaderDisposition, UnresolvableGroupRejectedUnderFailClosedDefault) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    bool threw = false;
    std::string what;
    try {
        // NOTE: called with NO policy argument, so this also pins that the
        // DEFAULT is fail-closed (C-6.6) rather than merely that the option
        // exists.
        auto d = fixpp::dict::XmlLoader{}.load_from_string(kUnresolvableGroupXml, &mr);
        (void)d;
    } catch (xml_parse_error const& e) {
        threw = true;
        what = e.what();
    }
    ASSERT_TRUE(threw) << "FR-006 / C-6.1: a group whose delimiter cannot be resolved must "
                          "REJECT the load under the default policy, not be silently dropped — "
                          "the silent drop is what concealed three FIX50SP2 groups.";
    // The diagnostic must NAME the group, not merely report that something
    // failed: the whole point is that an operator can find it.
    EXPECT_NE(what.find("NoBad"), std::string::npos)
        << "the diagnostic must name the offending group by name; got: " << what;
    EXPECT_NE(what.find("700"), std::string::npos)
        << "the diagnostic must name the offending group's NumInGroup tag; got: " << what;
}

// ============================================================================
// W-5 — the SAME dictionary LOADS under the explicit tolerant opt-in, with the
// offending group left UNREGISTERED rather than half-registered (FR-006a /
// FR-023a).
// ============================================================================
TEST(LoaderDisposition, UnresolvableGroupSkippedUnderTolerantOptIn) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    auto dict = fixpp::dict::XmlLoader{}.load_from_string(kUnresolvableGroupXml, &mr,
                                                          unresolved_group_policy::tolerant);

    // The rest of the dictionary is intact — otherwise "it loaded" would be
    // satisfied by loading nothing.
    EXPECT_EQ(dict.group_first_field(600), 610)
        << "FR-006a: tolerant mode must skip only the unresolvable group, leaving well-formed "
           "siblings fully resolved.";

    // And the offending group is UNREGISTERED, not registered with a bogus
    // delimiter. A half-registration would put tag 0 into the member set and
    // read downstream as 'not a group' — silently, which is the failure mode
    // tolerant mode exists to avoid, not to introduce.
    EXPECT_EQ(dict.group_first_field(700), 0)
        << "FR-023a: a tolerantly-skipped group must be left UNREGISTERED so it never enters "
           "the consumer's enumeration.";
    auto const tv = dict.as_table_view();
    std::array<std::uint16_t, 0> const root{};
    EXPECT_EQ(tv.group_first_field("V1", root, std::uint16_t{700}), 0)
        << "FR-023a: the skipped group must not appear in the per-context store either.";
}

// ============================================================================
// W-6 — all ten shipped dictionaries load under the fail-closed DEFAULT. This
// is C-7.1's checked-in twin: the precondition was run as a one-off before the
// throw was enabled (research.md D-7), and this keeps it pinned.
// ============================================================================
TEST(LoaderDisposition, AllTenShippedDictionariesLoadUnderFailClosedDefault) {
    for (auto const& d : kAllTen) {
        std::vector<std::byte> buf(64U * 1024U * 1024U);
        std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
        auto const path = d.is_orchestra
                              ? std::filesystem::path{FIXPP_ORCHESTRA_DATA_DIR} / d.filename
                              : std::filesystem::path{FIXPP_DICT_DATA_DIR} / d.filename;
        try {
            if (d.is_orchestra) {
                auto dict = fixpp::dict::OrchestraLoader{}.load(path, &mr);
                EXPECT_GT(dict.messages().size(), 0U) << d.label;
            } else {
                auto dict = fixpp::dict::XmlLoader{}.load(path, &mr);
                EXPECT_GT(dict.messages().size(), 0U) << d.label;
            }
        } catch (std::exception const& e) {
            ADD_FAILURE() << "C-7.1 / W-6: " << d.label
                          << " must load under the fail-closed default. Enabling FR-006's throw "
                             "without this holding is the one unacceptable outcome. what()="
                          << e.what();
        }
    }
}

// ============================================================================
// FR-006d / C-6.1a class 2 — a group DECLARED but reachable from no message
// expansion produces ZERO contexts, and must NOT fail closed. This is the
// disposition the six real survivors take (tags 384/627 in FIX50/SP1/SP2).
// ============================================================================
TEST(LoaderDisposition, DeclaredGroupWithZeroContextsDoesNotFailClosed) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    // Default policy — this must NOT throw.
    auto dict = fixpp::dict::XmlLoader{}.load_from_string(kZeroContextGroupXml, &mr);

    EXPECT_EQ(dict.group_first_field(600), 610) << "the well-formed sibling must still resolve.";
    // NoBad(700) is declared and unresolved, but contributes zero contexts, so
    // C-6.1 must not fire on it (C-3.6). It stays unresolved — informational,
    // not fatal.
    EXPECT_EQ(dict.group_first_field(700), 0)
        << "FR-006d / C-3.6: a group reachable from no message expansion contributes zero "
           "contexts and is an informational diagnostic, never a load rejection.";
}

// ============================================================================
// FR-006c / C-6.1b — the Orchestra loader's rejection is the DERIVED
// `orchestra_parse_error`, not the base. This is not cosmetic: the Orchestra
// fuzz harness catches the derived type, so a base `xml_parse_error` would
// escape to its terminal rethrow and crash the fuzzer on every input carrying
// an unresolvable group.
// ============================================================================
TEST(LoaderDisposition, OrchestraRejectionIsOrchestraParseError) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    bool caught_derived = false;
    try {
        auto d = fixpp::dict::OrchestraLoader{}.load_from_string(kOrchestraUnresolvableXml, &mr);
        (void)d;
    } catch (orchestra_parse_error const& e) {
        caught_derived = true;
        EXPECT_NE(std::string{e.what()}.find("700"), std::string::npos)
            << "the diagnostic must name the offending group's NumInGroup tag; got: " << e.what();
    } catch (xml_parse_error const&) {
        ADD_FAILURE() << "FR-006c / C-6.1b: OrchestraLoader threw the BASE xml_parse_error. The "
                         "Orchestra fuzz harness catches orchestra_parse_error, so the base type "
                         "escapes to its terminal rethrow and crashes the fuzzer.";
    }
    EXPECT_TRUE(caught_derived)
        << "FR-006 must reject an unresolvable group in the Orchestra loader too — FR-005 / "
           "C-1.5: a one-loader fix is a half-restructure.";

    // And the tolerant opt-in is the SAME option with the SAME semantics on
    // this loader (C-6.4).
    std::vector<std::byte> buf2(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr2{buf2.data(), buf2.size()};
    EXPECT_NO_THROW({
        auto d = fixpp::dict::OrchestraLoader{}.load_from_string(kOrchestraUnresolvableXml, &mr2,
                                                                 unresolved_group_policy::tolerant);
        (void)d;
    }) << "C-6.4: tolerant mode must behave identically in both loaders.";
}

// ============================================================================
// T042 / C-3.4a's `!members.empty()` leg — a message that reuses a
// NUMINGROUP-typed tag as a PLAIN SCALAR contributes no context, so it must
// not read as an Entity-2 completeness violation. Without this leg the FR-023
// check would reject every dictionary with a scalar-reused group tag.
// ============================================================================
TEST(LoaderDisposition, ScalarReuseOfGroupTagIsNotACompletenessViolation) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    // V2 uses tag 600 as a scalar. The load must succeed under the default.
    auto dict = fixpp::dict::XmlLoader{}.load_from_string(kScalarReuseXml, &mr);

    auto const tv = dict.as_table_view();
    std::array<std::uint16_t, 0> const root{};
    // V1's genuine group context resolves.
    EXPECT_EQ(tv.group_first_field("V1", root, std::uint16_t{600}), 610)
        << "V1 declares NoGood(600) as a real group; its context must resolve.";
    // V2 contributes NO context for 600 — it is a scalar there. The context
    // store has no V2 entry, so this query MISSES and falls through to the bare
    // global (the legacy bare group_first_field(no_tag) fallback). That fall-through is the
    // documented behaviour, not a registration: what this case pins is that the load SUCCEEDED,
    // i.e. the scalar reuse did not trip C-3.4.
    SUCCEED() << "load succeeded with a NumInGroup-typed tag reused as a scalar";
}

// ============================================================================
// Gate B r1 F1 (fixpp#216 P1-1) — a DIRECT unit test of
// `detail::find_incomplete_group_context()` on a hand-built handle with one
// `group_ctx_delim_pool_` record simply never populated. Needs no loader, no
// XML, and no test seam: it covers the detector's found-branch
// (find_incomplete_group_context()'s found-branch) in complete isolation from whether the
// loaders' throw is reachable.
// ============================================================================
TEST(LoaderDisposition, FindIncompleteGroupContextDetectsMissingRecord) {
    std::array<std::byte, 4096> buf{};
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    fixpp::dict::detail::dict_metadata_handle h{&mr};

    // One message: NoGood(600) is a registered NumInGroup context with one
    // member, FieldA(610) — exactly C-3.4a's "!members.empty()" registration
    // predicate — but NO delimiter record is added to the pool.
    fixpp::dict::FieldRef group_fr{};
    group_fr.tag = 600;
    group_fr.type = fixpp::dict::field_data_type::NumInGroup;
    group_fr.group_no_tag = 0;

    fixpp::dict::FieldRef member_fr{};
    member_fr.tag = 610;
    member_fr.type = fixpp::dict::field_data_type::String;
    member_fr.group_no_tag = 600;

    h.fields_.push_back(group_fr);
    h.fields_.push_back(member_fr);
    h.per_msg_field_offsets_.push_back({.start = 0, .count = 2});
    // The violation under test: zero delimiter records for this message.
    h.per_msg_group_ctx_delim_offsets_.push_back({.start = 0, .count = 0});

    std::array<std::uint16_t, 1> const structural_tags{600};
    auto const bad = fixpp::dict::detail::find_incomplete_group_context(h, structural_tags);
    ASSERT_TRUE(bad.has_value())
        << "a registered context (NoGood/600, with member FieldA/610) that has no delimiter "
           "record must be detected as the FR-023 / C-3.4 violation it is.";
    EXPECT_EQ(bad->first, 0U);
    EXPECT_EQ(bad->second, 600);
}

// ============================================================================
// Gate B r1 F1 (fixpp#261 PR review) — the `field_data_type::Int` twin of
// FindIncompleteGroupContextDetectsMissingRecord above. Proves the datatype-
// gated predicate (`fr.type == NumInGroup`) misses exactly the population 082
// added: legacy FIX 4.0/4.1/4.2 dialects whose `<group>` count fields are
// INT-typed. Identical fixture, ONLY the type differs.
// ============================================================================
TEST(LoaderDisposition, FindIncompleteGroupContextDetectsMissingRecordIntTyped) {
    std::array<std::byte, 4096> buf{};
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    fixpp::dict::detail::dict_metadata_handle h{&mr};

    // Same as the NumInGroup-typed fixture above, except the count tag's own
    // FieldRef.type is Int — matching how FIX 4.0/4.1/4.2 declare <group>
    // count fields (L-063-1).
    fixpp::dict::FieldRef group_fr{};
    group_fr.tag = 600;
    group_fr.type = fixpp::dict::field_data_type::Int;
    group_fr.group_no_tag = 0;

    fixpp::dict::FieldRef member_fr{};
    member_fr.tag = 610;
    member_fr.type = fixpp::dict::field_data_type::String;
    member_fr.group_no_tag = 600;

    h.fields_.push_back(group_fr);
    h.fields_.push_back(member_fr);
    h.per_msg_field_offsets_.push_back({.start = 0, .count = 2});
    // The violation under test: zero delimiter records for this message.
    h.per_msg_group_ctx_delim_offsets_.push_back({.start = 0, .count = 0});

    std::array<std::uint16_t, 1> const structural_tags{600};
    auto const bad = fixpp::dict::detail::find_incomplete_group_context(h, structural_tags);
    ASSERT_TRUE(bad.has_value())
        << "an Int-typed registered context (NoGood/600, with member FieldA/610) that has no "
           "delimiter record must be detected as the FR-023 / C-3.4 violation it is, exactly as "
           "the NumInGroup-typed case above — the sweep's candidate source is structural "
           "(caller-supplied group tags), not FieldRef.type. RED before the Gate B r1 F1 fix "
           "(proven: bad.has_value() == false, see the fix's commit message for the transcript).";
    EXPECT_EQ(bad->first, 0U);
    EXPECT_EQ(bad->second, 600);
}

// ============================================================================
// Gate B r1 F1 (fixpp#216 P1-1) — the FR-023 / C-3.4 REJECTION witness itself:
// constructs a dictionary reaching the invariant and asserts the load is
// rejected (contracts/group_ctx_delims.md C-3.4's Witnesses clause, verbatim).
//
// C-7.3's zero-population measurement (research.md D-7) means no ORDINARY
// dialect reaches this throw, so `ForceIncompleteGroupContextGuard` is used to
// truncate a real, otherwise-valid dictionary's delimiter run to zero records
// immediately before the check both loaders run — `find_incomplete_group_context`
// then genuinely misses and the throw fires for the real reason it exists to
// catch (proven by the mutation test below: deleting the detector call turns
// this RED).
//
// The assertion discriminates the FR-023 throw from 072's
// `group_delimiter_collision_error` (also an `xml_parse_error`, dict/error.hpp)
// by BOTH catch type (caught separately, ADD_FAILURE if it fires instead) AND
// the FR-023 message text — never the base class alone
// (`feedback_witness_asserts_named_postcondition_not_proxy`).
// ============================================================================
TEST(LoaderDisposition, ContextWithoutDelimiterRecordRejectedAtFinalize) {
    ForceIncompleteGroupContextGuard const guard;

    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    bool threw = false;
    std::string what;
    try {
        // kScalarReuseXml's V1 message is otherwise valid: NoGood(600) has a
        // real member, FieldA(610). Messages sort bytewise ("V1" < "V2"), so
        // message index 0 — the one the seam truncates — is V1.
        auto d = fixpp::dict::XmlLoader{}.load_from_string(kScalarReuseXml, &mr);
        (void)d;
    } catch (group_delimiter_collision_error const& e) {
        ADD_FAILURE() << "the wrong guard fired (072's nested/parent delimiter collision check, "
                         "not the FR-023 completeness invariant this test targets): "
                      << e.what();
        return;
    } catch (xml_parse_error const& e) {
        threw = true;
        what = e.what();
    }
    ASSERT_TRUE(threw) << "FR-023 / C-3.4: a count tag with members and no occurrence record "
                          "in its message must reject the load.";
    EXPECT_NE(what.find("but no group occurrence record there (FR-023 completeness invariant)"),
              std::string::npos)
        << "the diagnostic must name the FR-023 completeness invariant specifically; got: " << what;
    EXPECT_NE(what.find("600"), std::string::npos)
        << "the diagnostic must name the offending group's NumInGroup tag; got: " << what;
    EXPECT_NE(what.find("V1"), std::string::npos)
        << "the diagnostic must name the offending message; got: " << what;
}

// Gate B r1 F1 — the Orchestra twin (FR-006c: the Orchestra loader's own
// exception type, discriminated by catch type). Reuses the Orchestra fixture
// idiom already established at `OrchestraRejectionIsOrchestraParseError`
// above.
TEST(LoaderDisposition, ContextWithoutDelimiterRecordRejectedAtFinalizeOrchestra) {
    ForceIncompleteGroupContextGuard const guard;

    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    bool caught_derived = false;
    std::string what;
    try {
        auto d = fixpp::dict::OrchestraLoader{}.load_from_string(kOrchestraValidGroupXml, &mr);
        (void)d;
    } catch (orchestra_parse_error const& e) {
        caught_derived = true;
        what = e.what();
    } catch (xml_parse_error const& e) {
        ADD_FAILURE() << "FR-006c / C-6.1b: OrchestraLoader threw the BASE xml_parse_error, not "
                         "the derived orchestra_parse_error; got: "
                      << e.what();
        return;
    }
    ASSERT_TRUE(caught_derived) << "FR-023 / C-3.4 must reject in the Orchestra loader too, as "
                                   "its own orchestra_parse_error (FR-006c).";
    EXPECT_NE(what.find("but no group occurrence record there (FR-023 completeness invariant)"),
              std::string::npos)
        << "the diagnostic must name the FR-023 completeness invariant specifically; got: " << what;
    EXPECT_NE(what.find("600"), std::string::npos)
        << "the diagnostic must name the offending group's NumInGroup tag; got: " << what;
}

// ============================================================================
// Gate B r1 F1 (fixpp#261 PR review) — the loader-seam twin of
// ContextWithoutDelimiterRecordRejectedAtFinalize, on an INT-typed group
// (kIntTypedValidGroupXml). Before the fix, the FR-023 sweep's `fr.type ==
// NumInGroup` gate meant this exact fixture, forced incomplete by the SAME
// guard, LOADED SUCCESSFULLY — the guard truncated the delimiter run, but the
// detector never even looked at tag 600 because its FieldRef.type is Int.
// That silent gap is exactly what F-1 reports; this proves it is closed.
// ============================================================================
TEST(LoaderDisposition, ContextWithoutDelimiterRecordRejectedAtFinalizeIntTyped) {
    ForceIncompleteGroupContextGuard const guard;

    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    bool threw = false;
    std::string what;
    try {
        auto d = fixpp::dict::XmlLoader{}.load_from_string(kIntTypedValidGroupXml, &mr);
        (void)d;
    } catch (group_delimiter_collision_error const& e) {
        ADD_FAILURE() << "the wrong guard fired (072's nested/parent delimiter collision check, "
                         "not the FR-023 completeness invariant this test targets): "
                      << e.what();
        return;
    } catch (xml_parse_error const& e) {
        threw = true;
        what = e.what();
    }
    ASSERT_TRUE(threw) << "FR-023 / C-3.4: an Int-typed count tag with members and no "
                          "occurrence record must reject the load — the sweep's candidate "
                          "source is structural, not FieldRef.type.";
    EXPECT_NE(what.find("but no group occurrence record there (FR-023 completeness invariant)"),
              std::string::npos)
        << "the diagnostic must name the FR-023 completeness invariant specifically; got: " << what;
    EXPECT_NE(what.find("600"), std::string::npos)
        << "the diagnostic must name the offending group's count tag; got: " << what;
    EXPECT_NE(what.find("V1"), std::string::npos)
        << "the diagnostic must name the offending message; got: " << what;
}

// Gate B r1 F1 — the Orchestra twin (FR-006c), on kOrchestraIntTypedValidGroupXml.
TEST(LoaderDisposition, ContextWithoutDelimiterRecordRejectedAtFinalizeIntTypedOrchestra) {
    ForceIncompleteGroupContextGuard const guard;

    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    bool caught_derived = false;
    std::string what;
    try {
        auto d =
            fixpp::dict::OrchestraLoader{}.load_from_string(kOrchestraIntTypedValidGroupXml, &mr);
        (void)d;
    } catch (orchestra_parse_error const& e) {
        caught_derived = true;
        what = e.what();
    } catch (xml_parse_error const& e) {
        ADD_FAILURE() << "FR-006c / C-6.1b: OrchestraLoader threw the BASE xml_parse_error, not "
                         "the derived orchestra_parse_error; got: "
                      << e.what();
        return;
    }
    ASSERT_TRUE(caught_derived) << "FR-023 / C-3.4 must reject an Int-typed context in the "
                                   "Orchestra loader too, as its own orchestra_parse_error "
                                   "(FR-006c).";
    EXPECT_NE(what.find("but no group occurrence record there (FR-023 completeness invariant)"),
              std::string::npos)
        << "the diagnostic must name the FR-023 completeness invariant specifically; got: " << what;
    EXPECT_NE(what.find("600"), std::string::npos)
        << "the diagnostic must name the offending group's count tag; got: " << what;
}

// ============================================================================
// Gate B r1 F1 (fixpp#261 PR review) — the negative counterpart to the two
// tests above: proves widening the sweep's candidate source to the
// DICTIONARY-WIDE structural tag set (rather than per-message FieldRef.type)
// did NOT reopen the false-rejection hazard the fix queue names. V1 declares
// a real Int-typed group (so tag 600 IS in the structural set); V2 reuses the
// same tag as a plain scalar and must NOT be flagged, exactly as
// ScalarReuseOfGroupTagIsNotACompletenessViolation pins for the
// NumInGroup-typed case.
// ============================================================================
TEST(LoaderDisposition, IntTypedScalarReuseOfGroupTagIsNotACompletenessViolation) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    // The load itself is the assertion under test: if the widened sweep's
    // structural tag set (built dictionary-wide) mistakenly flagged V2's
    // scalar reuse as an incomplete context, this would throw
    // xml_parse_error — discriminated explicitly rather than left to an
    // uncaught-exception failure, so the test's intent is legible from the
    // assertion itself.
    std::optional<fixpp::dict::Dictionary> dict;
    EXPECT_NO_THROW({
        dict = fixpp::dict::XmlLoader{}.load_from_string(kIntTypedScalarReuseXml, &mr);
    }) << "the structural sweep's !members.empty() exclusion must still hold per-message when the "
          "candidate source is the dictionary-wide structural tag set (V2's scalar reuse of "
          "NoGood(600) must not read as an incomplete context)";
    ASSERT_TRUE(dict.has_value());

    auto const tv = dict->as_table_view();
    std::array<std::uint16_t, 0> const root{};
    // V1's genuine Int-typed group context resolves.
    EXPECT_EQ(tv.group_first_field("V1", root, std::uint16_t{600}), 610)
        << "V1 declares NoGood(600) as a real Int-typed group; its context must resolve.";
}

// ============================================================================
// T042 / FR-023 / C-3.4 — a property pin (NOT the rejection witness — see
// `ContextWithoutDelimiterRecordRejectedAtFinalize` above for that): every
// shipped dictionary's registered contexts resolve a non-zero delimiter,
// which is what lets finalize()'s check pass on all ten without a carve-out.
//
// Why the assertion is shaped as "all ten load, and every registered context
// resolves a non-zero delimiter" rather than as a hand-built violating
// dictionary: the invariant holds BY CONSTRUCTION on ordinary input, and that
// is worth stating rather than engineering around. `captured == 0` means no
// FieldRef was emitted at the group's level, so no FieldRef carries its
// `group_no_tag`, so C-3.4a's `!members.empty()` leg excludes it from the
// registered set — there is no reachable ORDINARY input that registers a
// context and omits its record. The check is defence in depth against a
// future change breaking that correspondence, and this case pins the
// property it defends.
//
// The measured precondition is recorded in research.md D-7 (C-7.3): R\E = 0 on
// all ten, with E taken from the INDEPENDENT document-order oracle rather than
// from the loader's own table.
// ============================================================================
TEST(LoaderDisposition, AllShippedContextsHaveADelimiterRecord) {
    // The invariant is live: every shipped dictionary passes finalize()'s
    // check, and no registered context resolves the 0 that a missing record
    // would produce. A 0 here would be SILENT, not loud: set_group_first_ctx
    // stores it AND injects tag 0 as a member, after which the validator reads
    // the group as not-a-group and skips it.
    for (auto const& d : kAllTen) {
        if (d.is_orchestra) {
            // Not re-derived by this walk (which would cost a second 64 MB
            // re-parse of the same file). Covered TRANSITIVELY instead: W-6
            // (`AllTenShippedDictionariesLoadUnderFailClosedDefault`, above)
            // asserts the Orchestra dictionary loads successfully under the
            // fail-closed default, and the FR-023 finalize() check enforced in
            // BOTH loaders (`ContextWithoutDelimiterRecordRejectedAtFinalizeOrchestra`
            // proves it fires when it should) is exactly what would reject
            // that load if any registered context had no delimiter record —
            // so "loads" already implies "every context here resolves a
            // non-zero delimiter".
            continue;
        }
        std::vector<std::byte> buf(64U * 1024U * 1024U);
        std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
        auto dict = fixpp::dict::XmlLoader{}.load(
            std::filesystem::path{FIXPP_DICT_DATA_DIR} / d.filename, &mr);
        auto const tv = dict.as_table_view();
        std::size_t checked = 0;
        std::size_t zero = 0;
        for (auto const& msg : dict.messages()) {
            auto const fields = dict.message_fields(msg.msg_type);
            for (auto const& fr : fields) {
                if (fr.type != fixpp::dict::field_data_type::NumInGroup) {
                    continue;
                }
                bool has_members = false;
                for (auto const& m : fields) {
                    if (m.group_no_tag == fr.tag) {
                        has_members = true;
                        break;
                    }
                }
                if (!has_members || fr.group_no_tag != 0) {
                    continue;  // top-level contexts only — enough to pin the property
                }
                ++checked;
                std::array<std::uint16_t, 0> const root{};
                if (tv.group_first_field(msg.msg_type, root, fr.tag) == 0) {
                    ++zero;
                }
            }
        }
        EXPECT_EQ(zero, 0U) << "FR-023 / C-3.4: " << d.label << " has " << zero << " of " << checked
                            << " registered top-level contexts resolving delimiter 0, i.e. with "
                               "no Entity-2 record. finalize() should have rejected the load.";
    }
}

// FR-023a — the tolerant twin. A tolerantly-skipped group is skipped, not
// half-registered: it must not appear in the consumer's enumeration at all.
TEST(LoaderDisposition, ContextWithoutDelimiterRecordTolerantModeSkipsGroup) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    auto dict = fixpp::dict::XmlLoader{}.load_from_string(kUnresolvableGroupXml, &mr,
                                                          unresolved_group_policy::tolerant);
    auto const tv = dict.as_table_view();
    std::array<std::uint16_t, 0> const root{};

    // Skipped, not half-registered. A half-registration would store delimiter 0
    // and inject tag 0 into the member set — which reads downstream as
    // "not a group" and silently drops the group instead of loudly skipping it.
    EXPECT_EQ(tv.group_first_field("V1", root, std::uint16_t{700}), 0)
        << "FR-023a: the skipped group must not be registered.";
    auto const members = tv.group_member_tags("V1", root, std::uint16_t{700});
    for (auto const m : members) {
        EXPECT_NE(m, 0) << "FR-023a: a half-registration would inject tag 0 as a member — the "
                           "silent-drop shape tolerant mode exists to avoid, not to introduce.";
    }

    // And the well-formed sibling is untouched, so "skipped" did not mean
    // "gave up on the dictionary".
    EXPECT_EQ(tv.group_first_field("V1", root, std::uint16_t{600}), 610);
}

// ============================================================================
// fixpp#264 — the FR-023 completeness probe and the registration path had to
// build the SAME key for the same group context. Since W2 D-665-1 (R-W2-7)
// neither walks the parent relation, so the history below is the reason this
// fixture exists, and the pin (loads and resolves) is what still holds.
//
// Both walked a group's ancestor chain outward and reversed it to outermost-first.
// The K=16 clamp belongs to `make_group_ctx_delim` / `make_group_ctx_key`,
// which keep the OUTERMOST `kMaxGroupContextDepth` entries. The probe used to
// clamp DURING its walk instead, which keeps the INNERMOST 16 — the same 16
// only while the chain is no longer than K. At 17 the two keys differ by
// construction, the probe's `lower_bound` misses a record that IS there, and a
// COMPLETE dictionary is rejected at load as an internal-invariant violation.
//
// The pin is that a complete deep dictionary LOADS **and** that its deepest
// context RESOLVES — the second half catches a registration side that stores the
// context but not its delimiter.
//
// This test canNOT distinguish "probe fixed" from "FR-023 deleted outright": on
// this input the correct behaviour IS "no rejection", so it stays green either
// way. Measured, not assumed. That property is pinned instead by
// `ContextWithoutDelimiterRecordRejectedAtFinalize` and its Orchestra twin,
// which go RED when the check is neutered.
// ============================================================================
TEST(LoaderDisposition, DeepAncestorChainLoadsAndResolvesDelimiter) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    auto const xml = make_deep_nesting_xml();

    // The `try` deliberately wraps the LOAD and nothing else: its failure
    // message names a load rejection, and if it also covered the assertions
    // below, any `xml_parse_error` escaping those would be misreported as one.
    std::optional<fixpp::dict::Dictionary> dict;
    try {
        dict.emplace(fixpp::dict::XmlLoader{}.load_from_string(xml, &mr));
    } catch (xml_parse_error const& e) {
        FAIL() << "fixpp#264: a COMPLETE dictionary nesting " << kDeepChainLen
               << " groups was rejected at load. RED before the fix with the FR-023 completeness "
                  "message; any other message means the fixture, not the probe, is at fault. "
                  "what(): "
               << e.what();
    }
    ASSERT_TRUE(dict.has_value());
    auto const tv = dict->as_table_view();

    // The leaf's full ancestor chain, outermost first.
    std::vector<std::uint16_t> full_path;
    for (std::uint16_t i = 1; i <= kDeepChainLen; ++i) {
        full_path.push_back(static_cast<std::uint16_t>(kDeepCountBase + i));
    }

    // `make_group_ctx_key` stores this context under the OUTERMOST K of that
    // chain. `group_ctx_query` does NOT clamp — it hashes and compares the
    // caller's span verbatim — so the query passes the same truncated prefix
    // the stored key holds. A caller passing the untruncated chain misses; that
    // is a separate lookup-side divergence and is not what this case pins.
    std::span<std::uint16_t const> const key_path{full_path.data(),
                                                  fixpp::dict::kMaxGroupContextDepth};

    auto const first = tv.group_first_field_exact("M", key_path, kDeepLeafNoTag);
    ASSERT_TRUE(first.has_value())
        << "fixpp#264: the depth-" << full_path.size() << " context for NoLeaf(" << kDeepLeafNoTag
        << ") was registered by as_table_view() but cannot be found under the key "
           "as_table_view() itself built.";
    EXPECT_EQ(*first, kDeepLeafDelim)
        << "fixpp#264: the deepest context must resolve to its declared first member. A 0 "
           "here means the context is present but empty.";

    // The assertion above is BLIND to every path element at index >= K: the
    // clamp erases them, so a registration walk that wrongly included the
    // group's own no_tag (violating C-1.3 / Entity 1) would still produce an
    // identical clamped key and keep this test green. A depth-1 context cannot
    // be truncated, so it sees exactly that class of error.
    std::array<std::uint16_t, 1> const shallow_path{static_cast<std::uint16_t>(kDeepCountBase + 1)};
    auto const shallow =
        tv.group_first_field_exact("M", std::span<std::uint16_t const>{shallow_path},
                                   static_cast<std::uint16_t>(kDeepCountBase + 2));
    ASSERT_TRUE(shallow.has_value())
        << "the depth-1 context for NoA2 must be registered under its exact one-element "
           "ancestor path; a MISS means the registration walk built a different path than "
           "the key builder did.";
    EXPECT_EQ(*shallow, static_cast<std::uint16_t>(kDeepDelimBase + 2));
}

// ============================================================================
// fixpp#264 review F1 — two contexts that differ only PAST the clamp must be
// REFUSED at load, not silently merged.
//
// Making deep dictionaries loadable (the #264 fix) is what exposes this: on
// `main` the spurious FR-023 rejection kept every depth->K chain out of the
// store, so the collision was unreachable. `group_ctx_key::parent_path` is a
// fixed `kMaxGroupContextDepth` array, so these two contexts genuinely cannot be
// stored apart; the key-dedup in `flush_group_ctx_delims` would keep the first
// and DROP the second, leaving the survivor to answer for both.
//
// A lone context past the clamp is NOT affected and must keep loading — that is
// `DeepAncestorChainLoadsAndResolvesDelimiter` above, and it is why this rejects
// only a measured collision rather than depth alone. Every shipped dictionary
// nests far below K, so this cannot fire on one (pinned by
// `AllShippedContextsHaveADelimiterRecord`).
// ============================================================================
TEST(LoaderDisposition, ContextsCollidingPastTheClampAreRejectedAtLoad) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    auto const xml = make_clamp_collision_xml();
    bool threw = false;
    std::string what;
    try {
        auto dict = fixpp::dict::XmlLoader{}.load_from_string(xml, &mr);
        // Reached only when the collision was NOT refused. Report what the
        // merged context actually resolves to — that is the defect, and a bare
        // "did not throw" would not show it.
        auto const tv = dict.as_table_view();
        std::vector<std::uint16_t> path;
        for (std::uint16_t i = 1; i <= fixpp::dict::kMaxGroupContextDepth; ++i) {
            path.push_back(static_cast<std::uint16_t>(kDeepCountBase + i));
        }
        auto const merged = tv.group_first_field_exact("C", std::span<std::uint16_t const>{path},
                                                       std::uint16_t{9000});
        ADD_FAILURE() << "fixpp#264 F1: two contexts for NoLeaf(9000) whose chains differ only "
                         "past kMaxGroupContextDepth were accepted. The clamped key now answers "
                         "for both, resolving delimiter "
                      << (merged.has_value() ? *merged : 0)
                      << " regardless of which parent a message nests under (LX=9001, LY=9002).";
    } catch (xml_parse_error const& e) {
        threw = true;
        what = e.what();
    }
    ASSERT_TRUE(threw);
    EXPECT_NE(what.find("collapse to the same context key"), std::string::npos)
        << "the diagnostic must name the collision, not a completeness violation — the FR-023 "
           "message would send a reader looking for a missing record that is not missing. got: "
        << what;
    EXPECT_NE(what.find("9000"), std::string::npos)
        << "the diagnostic must name the offending NumInGroup tag; got: " << what;
}

// ============================================================================
// fixpp#264 review F1, ORCHESTRA twin of
// ContextsCollidingPastTheClampAreRejectedAtLoad.
//
// FR-005 / C-1.5: a one-loader fix is a half-restructure. The collision refusal
// lives in the SHARED `flush_group_ctx_delims`, but each loader raises its own
// exception type (FR-006c), and the Orchestra `throw` shipped with no witness —
// so nothing proved its type or its message were right.
// ============================================================================
TEST(LoaderDisposition, ContextsCollidingPastTheClampAreRejectedAtLoadOrchestra) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};

    bool caught_derived = false;
    std::string what;
    try {
        auto d = fixpp::dict::OrchestraLoader{}.load_from_string(
            make_orchestra_clamp_collision_xml(), &mr);
        (void)d;
    } catch (orchestra_parse_error const& e) {
        caught_derived = true;
        what = e.what();
    } catch (xml_parse_error const&) {
        ADD_FAILURE() << "FR-006c / C-6.1b: OrchestraLoader threw the BASE xml_parse_error. The "
                         "Orchestra fuzz harness catches orchestra_parse_error, so the base type "
                         "escapes to its terminal rethrow and crashes the fuzzer.";
    }
    ASSERT_TRUE(caught_derived)
        << "the clamp collision must be refused by the Orchestra loader too — the check is shared, "
           "only the exception type differs.";
    EXPECT_NE(what.find("collapse to the same context key"), std::string::npos)
        << "the diagnostic must name the collision, not a completeness violation; got: " << what;
    EXPECT_NE(what.find("9000"), std::string::npos)
        << "the diagnostic must name the offending NumInGroup tag; got: " << what;
}

// ============================================================================
// fixpp#264 review F1 — the FALSE-POSITIVE arm of the collision check.
//
// `ContextsCollidingPastTheClampAreRejectedAtLoad` proves the check FIRES. That
// is only half of it: a forced-HIT arm cannot catch a check that fires when it
// should not, and this one refuses to load a dictionary, so a spurious hit is a
// hard rejection of valid input — the very defect #264 was filed about.
//
// The benign case the dedup exists for is a group reached TWICE in one message
// (e.g. via a component used in both the header and the body). Both captures
// carry the same key AND the same full chain; while they also hold one canonical
// definition (W2 D-665-2), the first must simply be kept.
//
// Note this is a real distinction only PAST the clamp. Below it the stored key
// IS the full chain, so "same key" already implies "same chain" and the two arms
// coincide — which is why the fixture below is built at depth K+1.
// ============================================================================
TEST(LoaderDisposition, BenignDuplicateCaptureIsKeptNotRejected) {
    std::array<std::byte, 8192> buf{};
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    fixpp::dict::detail::dict_metadata_handle h{&mr};

    // A chain one longer than the clamp, so the stored key is genuinely lossy.
    std::vector<std::uint16_t> chain;
    for (std::uint16_t i = 1; i <= fixpp::dict::kMaxGroupContextDepth + 1; ++i) {
        chain.push_back(static_cast<std::uint16_t>(kDeepCountBase + i));
    }

    fixpp::dict::detail::DelimCapture cap;
    // TWO captures, same context, same chain, same delimiter — the header/body
    // duplicate. Not a collision: nothing is being lost by keeping one.
    cap.out.push_back({.rec = fixpp::dict::detail::make_group_ctx_delim(chain, 9000, 9001),
                       .full_path = chain,
                       .members = {},
                       .required = {}});
    cap.out.push_back({.rec = fixpp::dict::detail::make_group_ctx_delim(chain, 9000, 9001),
                       .full_path = chain,
                       .members = {},
                       .required = {}});

    auto const clash = fixpp::dict::detail::flush_group_ctx_delims(h, cap);
    ASSERT_FALSE(clash.has_value())
        << "a duplicate capture of the SAME context with the SAME ancestor chain is the benign "
           "case the key-dedup exists for. Reporting it as a collision would reject valid "
           "dictionaries — a spurious HIT, which the fires-correctly test cannot detect.";
    ASSERT_EQ(h.per_msg_group_ctx_delim_offsets_.size(), 1U);
    EXPECT_EQ(h.per_msg_group_ctx_delim_offsets_[0].count, 1U)
        << "the duplicate must be collapsed to ONE record, not stored twice.";
    ASSERT_EQ(h.group_ctx_delim_pool_.size(), 1U);
    EXPECT_EQ(h.group_ctx_delim_pool_[0].delimiter, 9001);
}

// ============================================================================
// W2 D-665-1 (fixpp#665; .specify/665-736-group-context.md §2.4, §2.6 items 1-3):
// `group_ctx_` is registered from the loaders' per-occurrence captures, so a count tag
// a message reaches at two paths gets a context at each, with that occurrence's own
// members. Each cell has an XML and an Orchestra form (the two loaders share the
// capture state). Member sets are compared as sets (§2.5).
// ============================================================================
namespace {

[[nodiscard]] std::set<std::uint16_t> as_set(std::span<std::uint16_t const> tags) {
    return {tags.begin(), tags.end()};
}

// Loads `text` with `Loader`; a refusal fails the cell with the loader's message
// (orchestra_parse_error derives from xml_parse_error).
template <class Loader>
[[nodiscard]] std::optional<fixpp::dict::Dictionary> load_or_report(std::string_view text,
                                                                    std::pmr::memory_resource* mr) {
    try {
        return Loader{}.load_from_string(text, mr);
    } catch (xml_parse_error const& e) {
        ADD_FAILURE() << "the dictionary was refused: " << e.what();
    }
    return std::nullopt;
}

// Asserts that `(msg_type, path, no_tag)` has its own `group_ctx_` record with delimiter
// `delimiter` and exactly `members`. `group_first_field_exact` first, because the
// three-argument accessors fall back to the bare store on a context miss.
void expect_ctx_record(fixpp::dict::table_view const& tv, std::string_view msg_type,
                       std::span<std::uint16_t const> path, std::uint16_t no_tag,
                       std::uint16_t delimiter, std::set<std::uint16_t> const& members,
                       std::string_view what) {
    auto const exact = tv.group_first_field_exact(msg_type, path, no_tag);
    ASSERT_TRUE(exact.has_value()) << what << ": no group_ctx_ record at this key";
    EXPECT_EQ(*exact, delimiter) << what << ": delimiter";
    EXPECT_EQ(tv.group_first_field(msg_type, path, no_tag), delimiter) << what << ": delimiter";
    EXPECT_EQ(as_set(tv.group_member_tags(msg_type, path, no_tag)), members) << what << ": members";
}

// ── §2.6 item 1 (bullet 2, shape C): NoB(800) under NoA(600) with {X(610)} and under
// NoZ(700) with {Y(620)}, in one message.
constexpr std::string_view kW2TwoDefinitionsXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoA' type='NUMINGROUP'/>)"
    R"(<field number='601' name='A1' type='STRING'/>)"
    R"(<field number='700' name='NoZ' type='NUMINGROUP'/>)"
    R"(<field number='701' name='Z1' type='STRING'/>)"
    R"(<field number='800' name='NoB' type='NUMINGROUP'/>)"
    R"(<field number='610' name='X' type='STRING'/>)"
    R"(<field number='620' name='Y' type='STRING'/>)"
    R"(</fields><messages><message name='MMsg' msgtype='M' msgcat='app'>)"
    R"(<field name='MsgType' required='N'/>)"
    R"(<group name='NoA' required='N'><field name='A1' required='N'/>)"
    R"(<group name='NoB' required='N'><field name='X' required='N'/></group></group>)"
    R"(<group name='NoZ' required='N'><field name='Z1' required='N'/>)"
    R"(<group name='NoB' required='N'><field name='Y' required='N'/></group></group>)"
    R"(</message></messages></fix>)";

constexpr std::string_view kW2OrchestraHead =
    R"(<fixr:repository xmlns:fixr='http://fixprotocol.io/2020/orchestra/repository' )"
    R"(name='FIX' version='FIX.Latest_EP303'><fixr:datatypes>)"
    R"(<fixr:datatype name='String'/><fixr:datatype name='int'/>)"
    R"(<fixr:datatype name='NumInGroup'/></fixr:datatypes>)";

[[nodiscard]] std::string w2_two_definitions_orchestra() {
    return std::string{kW2OrchestraHead} +
           R"(<fixr:fields><fixr:field id='35' name='MsgType' type='String'/>)"
           R"(<fixr:field id='600' name='NoA' type='NumInGroup'/>)"
           R"(<fixr:field id='601' name='A1' type='String'/>)"
           R"(<fixr:field id='700' name='NoZ' type='NumInGroup'/>)"
           R"(<fixr:field id='701' name='Z1' type='String'/>)"
           R"(<fixr:field id='800' name='NoB' type='NumInGroup'/>)"
           R"(<fixr:field id='610' name='X' type='String'/>)"
           R"(<fixr:field id='620' name='Y' type='String'/></fixr:fields><fixr:groups>)"
           R"(<fixr:group id='6001' name='AGrp'><fixr:numInGroup id='600'/>)"
           R"(<fixr:fieldRef id='601'/><fixr:groupRef id='6003'/></fixr:group>)"
           R"(<fixr:group id='6002' name='ZGrp'><fixr:numInGroup id='700'/>)"
           R"(<fixr:fieldRef id='701'/><fixr:groupRef id='6004'/></fixr:group>)"
           R"(<fixr:group id='6003' name='BUnderA'><fixr:numInGroup id='800'/>)"
           R"(<fixr:fieldRef id='610'/></fixr:group>)"
           R"(<fixr:group id='6004' name='BUnderZ'><fixr:numInGroup id='800'/>)"
           R"(<fixr:fieldRef id='620'/></fixr:group>)"
           R"(</fixr:groups><fixr:messages><fixr:message id='1' name='MMsg' msgType='M'>)"
           R"(<fixr:structure><fixr:fieldRef id='35'/><fixr:groupRef id='6001'/>)"
           R"(<fixr:groupRef id='6002'/></fixr:structure></fixr:message></fixr:messages>)"
           R"(</fixr:repository>)";
}

void check_two_definitions(fixpp::dict::Dictionary const& dict) {
    auto const tv = dict.as_table_view();
    std::array<std::uint16_t, 1> const under_a{600};
    std::array<std::uint16_t, 1> const under_z{700};
    expect_ctx_record(tv, "M", under_a, 800, 610, {610}, "NoB under NoA");
    expect_ctx_record(tv, "M", under_z, 800, 620, {620}, "NoB under NoZ");
}

// ── §2.6 item 2 (bullet 1): NoN(900) = {Zf(901)}, one definition, under P1(600) and under
// P2(700) in one message.
constexpr std::string_view kW2TwoParentsXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='P1' type='NUMINGROUP'/>)"
    R"(<field number='601' name='X1' type='STRING'/>)"
    R"(<field number='700' name='P2' type='NUMINGROUP'/>)"
    R"(<field number='701' name='X2' type='STRING'/>)"
    R"(<field number='900' name='NoN' type='NUMINGROUP'/>)"
    R"(<field number='901' name='Zf' type='STRING'/>)"
    R"(</fields><components><component name='CN'>)"
    R"(<group name='NoN' required='N'><field name='Zf' required='N'/></group>)"
    R"(</component></components><messages><message name='MMsg' msgtype='M' msgcat='app'>)"
    R"(<field name='MsgType' required='N'/>)"
    R"(<group name='P1' required='N'><field name='X1' required='N'/>)"
    R"(<component name='CN' required='N'/></group>)"
    R"(<group name='P2' required='N'><field name='X2' required='N'/>)"
    R"(<component name='CN' required='N'/></group>)"
    R"(</message></messages></fix>)";

[[nodiscard]] std::string w2_two_parents_orchestra() {
    return std::string{kW2OrchestraHead} +
           R"(<fixr:fields><fixr:field id='35' name='MsgType' type='String'/>)"
           R"(<fixr:field id='600' name='P1' type='NumInGroup'/>)"
           R"(<fixr:field id='601' name='X1' type='String'/>)"
           R"(<fixr:field id='700' name='P2' type='NumInGroup'/>)"
           R"(<fixr:field id='701' name='X2' type='String'/>)"
           R"(<fixr:field id='900' name='NoN' type='NumInGroup'/>)"
           R"(<fixr:field id='901' name='Zf' type='String'/></fixr:fields><fixr:groups>)"
           R"(<fixr:group id='6001' name='P1Grp'><fixr:numInGroup id='600'/>)"
           R"(<fixr:fieldRef id='601'/><fixr:groupRef id='6003'/></fixr:group>)"
           R"(<fixr:group id='6002' name='P2Grp'><fixr:numInGroup id='700'/>)"
           R"(<fixr:fieldRef id='701'/><fixr:groupRef id='6003'/></fixr:group>)"
           R"(<fixr:group id='6003' name='NGrp'><fixr:numInGroup id='900'/>)"
           R"(<fixr:fieldRef id='901'/></fixr:group>)"
           R"(</fixr:groups><fixr:messages><fixr:message id='1' name='MMsg' msgType='M'>)"
           R"(<fixr:structure><fixr:fieldRef id='35'/><fixr:groupRef id='6001'/>)"
           R"(<fixr:groupRef id='6002'/></fixr:structure></fixr:message></fixr:messages>)"
           R"(</fixr:repository>)";
}

[[nodiscard]] std::vector<std::byte> w2_raw_frame(std::string const& body) {
    std::string const nine = "9=" + std::to_string(body.size()) + "\x01";
    std::string const full = "8=FIX.4.4\x01" + nine + body + "10=000\x01";
    std::vector<std::byte> out(full.size());
    std::memcpy(out.data(), full.data(), full.size());
    return out;
}

// Reads `parent`'s one instance from the frame, then that instance's nested NoN(900), and
// returns the values of Zf(901) in NoN's instances.
[[nodiscard]] std::vector<std::string> nested_non_values(fixpp::dict::table_view const& tv,
                                                         std::vector<std::byte> const& buf,
                                                         std::uint16_t parent) {
    std::vector<std::string> out;
    auto const fv = fixpp::wire::test::make_frame_view(buf);
    if (!fv.has_value()) {
        ADD_FAILURE() << "make_frame_view failed";
        return out;
    }
    std::pmr::monotonic_buffer_resource arena;
    fixpp::wire::MessageView<fixpp::wire::access_mode::Index> const mv{
        *fv, &arena, fixpp::wire::dict_hooks::for_table_view(tv)};
    auto const outer = mv.offsets().group_slices(parent);
    if (outer.size() != 1U) {
        ADD_FAILURE() << "group " << parent << ": " << outer.size() << " instances, want 1";
        return out;
    }
    auto const ctx = fixpp::wire::group_context{.msg_type = "M"}.pushed(parent);
    auto const nested =
        mv.offsets().nested_group_slices(outer[0].data, outer[0].len, std::uint16_t{900}, ctx);
    for (auto const& s : nested.slices) {
        auto const z = fixpp::wire::get({s.data, s.len}, std::uint16_t{901}, fv->token());
        out.emplace_back(z.has_value() ? std::string{z->as_string()} : std::string{"<no 901>"});
    }
    return out;
}

void check_two_parents(fixpp::dict::Dictionary const& dict) {
    auto const tv = dict.as_table_view();
    std::array<std::uint16_t, 0> const root{};
    std::array<std::uint16_t, 1> const under_p1{600};
    std::array<std::uint16_t, 1> const under_p2{700};
    expect_ctx_record(tv, "M", root, 600, 601, {601, 900}, "P1");
    expect_ctx_record(tv, "M", root, 700, 701, {701, 900}, "P2");
    expect_ctx_record(tv, "M", under_p1, 900, 901, {901}, "NoN under P1");
    expect_ctx_record(tv, "M", under_p2, 900, 901, {901}, "NoN under P2");

    auto const buf = w2_raw_frame(
        "35=M\x01"
        "600=1\x01"
        "601=a\x01"
        "900=1\x01"
        "901=b\x01"
        "700=1\x01"
        "701=c\x01"
        "900=1\x01"
        "901=d\x01");
    // P1's read is the positive control: an empty P2 read cannot pass for a broken read.
    EXPECT_EQ(nested_non_values(tv, buf, 600), (std::vector<std::string>{"b"}))
        << "P1's instance, read through its nested NoN";
    EXPECT_EQ(nested_non_values(tv, buf, 700), (std::vector<std::string>{"d"}))
        << "P2's instance, read through its nested NoN";
}

// ── §2.6 item 3 (the FR-023 sweep, §2.4): P(500) = {X(510)} at the root, with no nested
// group, and Q(400) = {Qd(410), P{X, N(300){Zz(310)}}}; both declaration orders.
constexpr std::string_view kW2SweepXmlHead =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='400' name='Q' type='NUMINGROUP'/>)"
    R"(<field number='410' name='Qd' type='STRING'/>)"
    R"(<field number='500' name='P' type='NUMINGROUP'/>)"
    R"(<field number='510' name='X' type='STRING'/>)"
    R"(<field number='300' name='N' type='NUMINGROUP'/>)"
    R"(<field number='310' name='Zz' type='STRING'/>)"
    R"(</fields><messages><message name='MMsg' msgtype='M' msgcat='app'>)"
    R"(<field name='MsgType' required='N'/>)";
constexpr std::string_view kW2SweepXmlRootP =
    R"(<group name='P' required='N'><field name='X' required='N'/></group>)";
constexpr std::string_view kW2SweepXmlQ =
    R"(<group name='Q' required='N'><field name='Qd' required='N'/>)"
    R"(<group name='P' required='N'><field name='X' required='N'/>)"
    R"(<group name='N' required='N'><field name='Zz' required='N'/></group></group></group>)";

[[nodiscard]] std::string w2_sweep_xml(bool root_p_first) {
    std::string xml{kW2SweepXmlHead};
    xml += root_p_first ? kW2SweepXmlRootP : kW2SweepXmlQ;
    xml += root_p_first ? kW2SweepXmlQ : kW2SweepXmlRootP;
    xml += R"(</message></messages></fix>)";
    return xml;
}

[[nodiscard]] std::string w2_sweep_orchestra(bool root_p_first) {
    std::string xml =
        std::string{kW2OrchestraHead} +
        R"(<fixr:fields><fixr:field id='35' name='MsgType' type='String'/>)"
        R"(<fixr:field id='400' name='Q' type='NumInGroup'/>)"
        R"(<fixr:field id='410' name='Qd' type='String'/>)"
        R"(<fixr:field id='500' name='P' type='NumInGroup'/>)"
        R"(<fixr:field id='510' name='X' type='String'/>)"
        R"(<fixr:field id='300' name='N' type='NumInGroup'/>)"
        R"(<fixr:field id='310' name='Zz' type='String'/></fixr:fields><fixr:groups>)"
        R"(<fixr:group id='6001' name='PRoot'><fixr:numInGroup id='500'/>)"
        R"(<fixr:fieldRef id='510'/></fixr:group>)"
        R"(<fixr:group id='6002' name='PNested'><fixr:numInGroup id='500'/>)"
        R"(<fixr:fieldRef id='510'/><fixr:groupRef id='6003'/></fixr:group>)"
        R"(<fixr:group id='6003' name='NGrp'><fixr:numInGroup id='300'/>)"
        R"(<fixr:fieldRef id='310'/></fixr:group>)"
        R"(<fixr:group id='6004' name='QGrp'><fixr:numInGroup id='400'/>)"
        R"(<fixr:fieldRef id='410'/><fixr:groupRef id='6002'/></fixr:group>)"
        R"(</fixr:groups><fixr:messages><fixr:message id='1' name='MMsg' msgType='M'>)"
        R"(<fixr:structure><fixr:fieldRef id='35'/>)";
    xml += root_p_first ? R"(<fixr:groupRef id='6001'/><fixr:groupRef id='6004'/>)"
                        : R"(<fixr:groupRef id='6004'/><fixr:groupRef id='6001'/>)";
    xml += R"(</fixr:structure></fixr:message></fixr:messages></fixr:repository>)";
    return xml;
}

void check_sweep_shape(fixpp::dict::Dictionary const& dict) {
    auto const tv = dict.as_table_view();
    std::array<std::uint16_t, 2> const q_p{400, 500};
    expect_ctx_record(tv, "M", q_p, 300, 310, {310}, "N under [Q, P]");
}

}  // namespace

TEST(LoaderDisposition, W2CountTagWithTwoDefinitionsUnderTwoParents) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    auto const dict = load_or_report<fixpp::dict::XmlLoader>(kW2TwoDefinitionsXml, &mr);
    ASSERT_TRUE(dict.has_value());
    check_two_definitions(*dict);
}

TEST(LoaderDisposition, W2CountTagWithTwoDefinitionsUnderTwoParentsOrchestra) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    auto const dict =
        load_or_report<fixpp::dict::OrchestraLoader>(w2_two_definitions_orchestra(), &mr);
    ASSERT_TRUE(dict.has_value());
    check_two_definitions(*dict);
}

TEST(LoaderDisposition, W2CountTagUnderTwoParentsIsAMemberOfBoth) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    auto const dict = load_or_report<fixpp::dict::XmlLoader>(kW2TwoParentsXml, &mr);
    ASSERT_TRUE(dict.has_value());
    check_two_parents(*dict);
}

TEST(LoaderDisposition, W2CountTagUnderTwoParentsIsAMemberOfBothOrchestra) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    auto const dict = load_or_report<fixpp::dict::OrchestraLoader>(w2_two_parents_orchestra(), &mr);
    ASSERT_TRUE(dict.has_value());
    check_two_parents(*dict);
}

TEST(LoaderDisposition, W2SweepPerOccurrenceRootPFirst) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    auto const dict = load_or_report<fixpp::dict::XmlLoader>(w2_sweep_xml(true), &mr);
    ASSERT_TRUE(dict.has_value());
    check_sweep_shape(*dict);
}

TEST(LoaderDisposition, W2SweepPerOccurrenceNestedPFirst) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    auto const dict = load_or_report<fixpp::dict::XmlLoader>(w2_sweep_xml(false), &mr);
    ASSERT_TRUE(dict.has_value());
    check_sweep_shape(*dict);
}

TEST(LoaderDisposition, W2SweepPerOccurrenceRootPFirstOrchestra) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    auto const dict = load_or_report<fixpp::dict::OrchestraLoader>(w2_sweep_orchestra(true), &mr);
    ASSERT_TRUE(dict.has_value());
    check_sweep_shape(*dict);
}

TEST(LoaderDisposition, W2SweepPerOccurrenceNestedPFirstOrchestra) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    auto const dict = load_or_report<fixpp::dict::OrchestraLoader>(w2_sweep_orchestra(false), &mr);
    ASSERT_TRUE(dict.has_value());
    check_sweep_shape(*dict);
}

// ============================================================================
// W2 D-665-2 with R-W2-21 (fixpp#665; .specify/665-736-group-context.md §2.5, §2.6 items 4-7
// and 9.6): a key two occurrences reach with different canonical definitions (delimiter, member
// set, required set; members compared as sets) is refused at load, in flush_group_ctx_delims
// for message keys and in SectionGroupSink for section keys; at a section key, one group
// definition the section walk's visited dedup reaches again through a reference whose required
// scope gives a different required set is refused at that reference. Every tag a fixture uses is
// declared, so no walk skips it.
// ============================================================================
namespace {

// Loads `text` with `Loader` and asserts it is refused with `Loader`'s own exception type (never
// the delimiter-collision guard) and a message holding each of `needles`.
template <class Loader>
void expect_refused(std::string_view text, std::vector<std::string> const& needles,
                    std::string_view what) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    std::string message;
    bool refused = false;
    try {
        auto const d = Loader{}.load_from_string(text, &mr);
        (void)d;
    } catch (group_delimiter_collision_error const& e) {
        ADD_FAILURE() << what << ": the delimiter-collision guard fired instead: " << e.what();
        return;
    } catch (orchestra_parse_error const& e) {
        if constexpr (std::is_same_v<Loader, fixpp::dict::XmlLoader>) {
            ADD_FAILURE() << what << ": the XML loader threw orchestra_parse_error: " << e.what();
            return;
        }
        refused = true;
        message = e.what();
    } catch (xml_parse_error const& e) {
        if constexpr (std::is_same_v<Loader, fixpp::dict::OrchestraLoader>) {
            ADD_FAILURE() << what
                          << ": the Orchestra loader threw the base xml_parse_error: " << e.what();
            return;
        }
        refused = true;
        message = e.what();
    }
    if (!refused) {
        ADD_FAILURE() << what << ": the dictionary loaded; it must be refused";
        return;
    }
    for (auto const& n : needles) {
        EXPECT_NE(message.find(n), std::string::npos)
            << what << ": the message lacks \"" << n << "\"; got: " << message;
    }
}

// The section record `table_view` holds at the key (parent_path, no_tag), or null.
[[nodiscard]] fixpp::dict::group_record const* section_record_at(
    fixpp::dict::table_view const& tv, std::span<std::uint16_t const> parent_path,
    std::uint16_t no_tag) {
    auto const& store = fixpp::dict::table_view_test_access::section_records(tv);
    auto const it = store.find(fixpp::dict::make_group_ctx_key({}, parent_path, no_tag));
    return it == store.end() ? nullptr : &it->second;
}

// The occurrence record `table_view` holds at the key (msg_type, [], no_tag), or null.
[[nodiscard]] fixpp::dict::group_record const* occurrence_record_at_root(
    fixpp::dict::table_view const& tv, std::string_view msg_type, std::uint16_t no_tag) {
    auto const& store = fixpp::dict::table_view_test_access::occurrence_records(tv);
    auto const it = store.find(fixpp::dict::make_group_ctx_key(msg_type, {}, no_tag));
    return it == store.end() ? nullptr : &it->second;
}

// ── §2.6 item 4 (N5-1): NoT(600) in M's body {T610} and in the trailer {T620}.
constexpr std::string_view kW2BodyTrailerXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
    R"(<field number='610' name='T610' type='STRING'/>)"
    R"(<field number='620' name='T620' type='STRING'/>)"
    R"(<field number='612' name='F1' type='STRING'/></fields>)"
    R"(<header><field name='BeginString' required='Y'/></header>)"
    R"(<messages><message name='MMsg' msgtype='M' msgcat='app'><field name='F1' required='N'/>)"
    R"(<group name='NoT' required='N'><field name='T610' required='N'/></group>)"
    R"(</message></messages>)"
    R"(<trailer><group name='NoT' required='N'><field name='T620' required='N'/></group>)"
    R"(<field name='CheckSum' required='Y'/></trailer><components/></fix>)";

// An Orchestra repository with `fields` (fixr:field elements) after MsgType(35), BeginString(8)
// and CheckSum(10), then the `components`, `groups` and `messages` element bodies.
[[nodiscard]] std::string w2_orchestra(std::string_view fields, std::string_view components,
                                       std::string_view groups, std::string_view messages) {
    return std::string{kW2OrchestraHead} +
           R"(<fixr:fields><fixr:field id='35' name='MsgType' type='String'/>)"
           R"(<fixr:field id='8' name='BeginString' type='String'/>)"
           R"(<fixr:field id='10' name='CheckSum' type='String'/>)" +
           std::string{fields} + "</fixr:fields><fixr:components>" + std::string{components} +
           "</fixr:components><fixr:groups>" + std::string{groups} +
           "</fixr:groups><fixr:messages>" + std::string{messages} +
           "</fixr:messages></fixr:repository>";
}

constexpr std::string_view kW2OrchFields603 =
    R"(<fixr:field id='603' name='NoT' type='NumInGroup'/>)"
    R"(<fixr:field id='610' name='T610' type='String'/>)"
    R"(<fixr:field id='611' name='T611' type='String'/>)"
    R"(<fixr:field id='620' name='T620' type='String'/>)";

// A message M whose structure is `structure`.
[[nodiscard]] std::string w2_orch_msg_m(std::string_view structure) {
    return R"(<fixr:message id='1' name='MMsg' msgType='M'><fixr:structure>)" +
           std::string{structure} + "</fixr:structure></fixr:message>";
}

[[nodiscard]] std::string w2_body_trailer_orchestra() {
    return w2_orchestra(
        kW2OrchFields603,
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/>)"
        R"(<fixr:groupRef id='6'/></fixr:component>)",
        R"(<fixr:group id='5' name='TBody'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/></fixr:group>)"
        R"(<fixr:group id='6' name='TTrailer'><fixr:numInGroup id='603'/><fixr:fieldRef id='620'/></fixr:group>)",
        w2_orch_msg_m(R"(<fixr:componentRef id='1024'/><fixr:fieldRef id='35'/>)"
                      R"(<fixr:groupRef id='5'/><fixr:componentRef id='1025'/>)"));
}

// ── §2.6 item 5 (required only): equal delimiter and members, different required sets.
constexpr std::string_view kW2RequiredOnlyXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
    R"(<field number='610' name='T1' type='STRING'/>)"
    R"(<field number='620' name='T2' type='STRING'/></fields>)"
    R"(<header><field name='BeginString' required='Y'/></header>)"
    R"(<messages><message name='MMsg' msgtype='M' msgcat='app'>)"
    R"(<group name='NoT' required='Y'><field name='T1' required='Y'/><field name='T2' required='N'/>)"
    R"(</group></message></messages>)"
    R"(<trailer><group name='NoT' required='Y'><field name='T1' required='Y'/>)"
    R"(<field name='T2' required='Y'/></group><field name='CheckSum' required='Y'/></trailer>)"
    R"(<components/></fix>)";

// Group 5 referenced at M's root with presence="required" and through component 9 without;
// 1024 and 1025 do not reference it.
[[nodiscard]] std::string w2_required_only_orchestra() {
    return w2_orchestra(
        kW2OrchFields603,
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/></fixr:component>)"
        R"(<fixr:component id='9' name='C9'><fixr:groupRef id='5'/></fixr:component>)",
        R"(<fixr:group id='5' name='TGrp'><fixr:numInGroup id='603'/>)"
        R"(<fixr:fieldRef id='610' presence='required'/><fixr:fieldRef id='611'/></fixr:group>)",
        w2_orch_msg_m(R"(<fixr:componentRef id='1024'/><fixr:fieldRef id='35'/>)"
                      R"(<fixr:groupRef id='5' presence='required'/><fixr:componentRef id='9'/>)"
                      R"(<fixr:componentRef id='1025'/>)"));
}

// ── §2.6 item 6 (section key, the sink's comparison): no message expands 1024 or 1025.
[[nodiscard]] std::string w2_section_clash_orchestra() {
    return w2_orchestra(
        kW2OrchFields603,
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:groupRef id='5'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/>)"
        R"(<fixr:groupRef id='6'/></fixr:component>)",
        R"(<fixr:group id='5' name='THead'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/></fixr:group>)"
        R"(<fixr:group id='6' name='TTrail'><fixr:numInGroup id='603'/><fixr:fieldRef id='620'/></fixr:group>)",
        w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}
// Its required-only twin: two definitions with equal members, 610 required in group 5 only,
// both referenced with presence="required".
[[nodiscard]] std::string w2_section_required_only_orchestra() {
    return w2_orchestra(
        kW2OrchFields603,
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:groupRef id='5' presence='required'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/>)"
        R"(<fixr:groupRef id='6' presence='required'/></fixr:component>)",
        R"(<fixr:group id='5' name='THead'><fixr:numInGroup id='603'/>)"
        R"(<fixr:fieldRef id='610' presence='required'/></fixr:group>)"
        R"(<fixr:group id='6' name='TTrail'><fixr:numInGroup id='603'/>)"
        R"(<fixr:fieldRef id='610'/></fixr:group>)",
        w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}
// The XML twin: a dictionary with no message, NoT(600) in the header {T610} and in the trailer
// {T620}.
constexpr std::string_view kW2SectionClashNoMessageXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
    R"(<field number='610' name='T610' type='STRING'/>)"
    R"(<field number='620' name='T620' type='STRING'/></fields>)"
    R"(<header><field name='BeginString' required='Y'/>)"
    R"(<group name='NoT' required='N'><field name='T610' required='N'/></group></header>)"
    R"(<messages/>)"
    R"(<trailer><group name='NoT' required='N'><field name='T620' required='N'/></group>)"
    R"(<field name='CheckSum' required='Y'/></trailer><components/></fix>)";

// ── §2.6 items 6b and 6c.1: one group referenced from 1024 and 1025 with different presence;
// no message references either. `own_required` makes 610 required in its own right (6b); without
// it the intrinsic set is empty (6c.1). `required_in_header` picks which reference carries
// presence="required".
[[nodiscard]] std::string w2_section_reference_orchestra(bool own_required,
                                                         bool required_in_header) {
    std::string const req = R"( presence='required')";
    std::string const head_ref = required_in_header ? req : std::string{};
    std::string const trail_ref = required_in_header ? std::string{} : req;
    return w2_orchestra(
        kW2OrchFields603,
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:groupRef id='5')" +
            head_ref +
            R"(/></fixr:component>)"
            R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/>)"
            R"(<fixr:groupRef id='5')" +
            trail_ref + R"(/></fixr:component>)",
        R"(<fixr:group id='5' name='TGrp'><fixr:numInGroup id='603'/><fixr:fieldRef id='610')" +
            (own_required ? req : std::string{}) + R"(/></fixr:group>)",
        w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}

// ── §2.6 item 6c.2: one component holding NoT(600) required="Y" {T1 required="Y"}, referenced
// from the header with required="Y" and from the trailer with required="N".
constexpr std::string_view kW2ComponentScopeXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
    R"(<field number='610' name='T1' type='STRING'/>)"
    R"(<field number='612' name='F1' type='STRING'/></fields>)"
    R"(<header><field name='BeginString' required='Y'/><component name='C' required='Y'/></header>)"
    R"(<messages><message name='MMsg' msgtype='M' msgcat='app'><field name='F1' required='N'/>)"
    R"(</message></messages>)"
    R"(<trailer><component name='C' required='N'/><field name='CheckSum' required='Y'/></trailer>)"
    R"(<components><component name='C'><group name='NoT' required='Y'>)"
    R"(<field name='T1' required='Y'/></group></component></components></fix>)";

// ── §2.6 item 7 (false-positive arm): one definition reached twice at a message key, and two
// occurrences whose members differ only in order or repeats.
constexpr std::string_view kW2SameDefinitionTwiceXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
    R"(<field number='610' name='T1' type='STRING'/>)"
    R"(<field number='620' name='T2' type='STRING'/></fields>)"
    R"(<header><field name='BeginString' required='Y'/><component name='C' required='N'/></header>)"
    R"(<messages><message name='MMsg' msgtype='M' msgcat='app'><component name='C' required='N'/>)"
    R"(</message></messages>)"
    R"(<trailer><field name='CheckSum' required='Y'/></trailer>)"
    R"(<components><component name='C'><group name='NoT' required='N'>)"
    R"(<field name='T1' required='Y'/><field name='T2' required='N'/></group>)"
    R"(</component></components></fix>)";

[[nodiscard]] std::string w2_same_definition_twice_orchestra() {
    return w2_orchestra(
        kW2OrchFields603,
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:componentRef id='9'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/></fixr:component>)"
        R"(<fixr:component id='9' name='C9'><fixr:groupRef id='5'/></fixr:component>)",
        R"(<fixr:group id='5' name='TGrp'><fixr:numInGroup id='603'/>)"
        R"(<fixr:fieldRef id='610' presence='required'/><fixr:fieldRef id='611'/></fixr:group>)",
        w2_orch_msg_m(R"(<fixr:componentRef id='1024'/><fixr:fieldRef id='35'/>)"
                      R"(<fixr:componentRef id='9'/><fixr:componentRef id='1025'/>)"));
}

// NoT(600) in M's body {D1, A1, B1} and in the trailer {D1, B1, A1, B1}: one canonical definition.
constexpr std::string_view kW2OrderAndRepeatsXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
    R"(<field number='640' name='D1' type='STRING'/>)"
    R"(<field number='610' name='A1' type='STRING'/>)"
    R"(<field number='620' name='B1' type='STRING'/></fields>)"
    R"(<header><field name='BeginString' required='Y'/></header>)"
    R"(<messages><message name='MMsg' msgtype='M' msgcat='app'><group name='NoT' required='N'>)"
    R"(<field name='D1' required='N'/><field name='A1' required='N'/><field name='B1' required='N'/>)"
    R"(</group></message></messages>)"
    R"(<trailer><group name='NoT' required='N'><field name='D1' required='N'/>)"
    R"(<field name='B1' required='N'/><field name='A1' required='N'/><field name='B1' required='N'/>)"
    R"(</group><field name='CheckSum' required='Y'/></trailer><components/></fix>)";

// Groups 1 and 2, one numInGroup, {640, 610, 620} and {640, 620, 610, 620}, both at M's root.
[[nodiscard]] std::string w2_order_and_repeats_orchestra() {
    return w2_orchestra(
        R"(<fixr:field id='601' name='NoT' type='NumInGroup'/>)"
        R"(<fixr:field id='640' name='D1' type='String'/>)"
        R"(<fixr:field id='610' name='A1' type='String'/>)"
        R"(<fixr:field id='620' name='B1' type='String'/>)",
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/></fixr:component>)",
        R"(<fixr:group id='1' name='G1'><fixr:numInGroup id='601'/><fixr:fieldRef id='640'/>)"
        R"(<fixr:fieldRef id='610'/><fixr:fieldRef id='620'/></fixr:group>)"
        R"(<fixr:group id='2' name='G2'><fixr:numInGroup id='601'/><fixr:fieldRef id='640'/>)"
        R"(<fixr:fieldRef id='620'/><fixr:fieldRef id='610'/><fixr:fieldRef id='620'/></fixr:group>)",
        w2_orch_msg_m(
            R"(<fixr:componentRef id='1024'/><fixr:fieldRef id='35'/>)"
            R"(<fixr:groupRef id='1'/><fixr:groupRef id='2'/><fixr:componentRef id='1025'/>)"));
}

// ── §2.6 item 9.6: a header group whose declaration-first member, Hi(650), is not its lowest tag.
constexpr std::string_view kW2SectionDelimiterXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
    R"(<field number='650' name='Hi' type='STRING'/>)"
    R"(<field number='640' name='Lo' type='STRING'/></fields>)"
    R"(<header><field name='BeginString' required='Y'/><group name='NoT' required='N'>)"
    R"(<field name='Hi' required='N'/><field name='Lo' required='N'/></group></header>)"
    R"(<messages><message name='MMsg' msgtype='M' msgcat='app'><field name='MsgType' required='N'/>)"
    R"(</message></messages>)"
    R"(<trailer><field name='CheckSum' required='Y'/></trailer><components/></fix>)";

[[nodiscard]] std::string w2_section_delimiter_orchestra() {
    return w2_orchestra(
        R"(<fixr:field id='603' name='NoT' type='NumInGroup'/>)"
        R"(<fixr:field id='650' name='Hi' type='String'/>)"
        R"(<fixr:field id='640' name='Lo' type='String'/>)",
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:groupRef id='5'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/></fixr:component>)",
        R"(<fixr:group id='5' name='TGrp'><fixr:numInGroup id='603'/><fixr:fieldRef id='650'/>)"
        R"(<fixr:fieldRef id='640'/></fixr:group>)",
        w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}

// ── R-W2-31 item 2, A: a header group referenced required="N" (Orchestra: without presence)
// whose first member is required in its own right. M expands the header, so its message capture
// holds the same occurrence.
constexpr std::string_view kW2SectionOptionalReferenceXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
    R"(<field number='610' name='T1' type='STRING'/>)"
    R"(<field number='620' name='T2' type='STRING'/></fields>)"
    R"(<header><field name='BeginString' required='Y'/><group name='NoT' required='N'>)"
    R"(<field name='T1' required='Y'/><field name='T2' required='N'/></group></header>)"
    R"(<messages><message name='MMsg' msgtype='M' msgcat='app'><field name='MsgType' required='N'/>)"
    R"(</message></messages>)"
    R"(<trailer><field name='CheckSum' required='Y'/></trailer><components/></fix>)";

[[nodiscard]] std::string w2_section_optional_reference_orchestra() {
    return w2_orchestra(
        kW2OrchFields603,
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:groupRef id='5'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/></fixr:component>)",
        R"(<fixr:group id='5' name='TGrp'><fixr:numInGroup id='603'/>)"
        R"(<fixr:fieldRef id='610' presence='required'/><fixr:fieldRef id='611'/></fixr:group>)",
        w2_orch_msg_m(R"(<fixr:componentRef id='1024'/><fixr:fieldRef id='35'/>)"
                      R"(<fixr:componentRef id='1025'/>)"));
}

// ── R-W2-31 item 2, B: group 5 referenced from 1024 and from 1025, both presence="required",
// 610 required in its own right; no message references either.
[[nodiscard]] std::string w2_section_group_twice_equal_presence_orchestra() {
    return w2_orchestra(
        kW2OrchFields603,
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:groupRef id='5' presence='required'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/>)"
        R"(<fixr:groupRef id='5' presence='required'/></fixr:component>)",
        R"(<fixr:group id='5' name='TGrp'><fixr:numInGroup id='603'/>)"
        R"(<fixr:fieldRef id='610' presence='required'/><fixr:fieldRef id='611'/></fixr:group>)",
        w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}

// Loads `text` with `Loader` (a refusal fails the cell) and returns its table view.
template <class Loader>
[[nodiscard]] std::optional<fixpp::dict::table_view> load_table(std::string_view text) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    auto const d = load_or_report<Loader>(text, &mr);
    if (!d.has_value()) {
        return std::nullopt;
    }
    return d->as_table_view();
}

}  // namespace

TEST(LoaderDisposition, W2DefinitionClashBodyAndTrailer) {
    expect_refused<fixpp::dict::XmlLoader>(
        kW2BodyTrailerXml, {"NumInGroup tag 600", "in message 'M'", "(definition clash)"},
        "NoT in M's body and in the trailer");
}

TEST(LoaderDisposition, W2DefinitionClashBodyAndTrailerOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_body_trailer_orchestra(), {"NumInGroup tag 603", "in message 'M'", "(definition clash)"},
        "NoT in M's body and in 1025");
}

TEST(LoaderDisposition, W2RequiredOnlyClashAtAMessageKey) {
    expect_refused<fixpp::dict::XmlLoader>(
        kW2RequiredOnlyXml, {"NumInGroup tag 600", "in message 'M'", "(definition clash)"},
        "NoT in M's body and in the trailer, T2 required in the trailer only");
}

TEST(LoaderDisposition, W2RequiredOnlyClashAtAMessageKeyOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_required_only_orchestra(),
        {"NumInGroup tag 603", "in message 'M'", "(definition clash)"},
        "group 5 at M's root, presence='required' and through component 9 without");
}

TEST(LoaderDisposition, W2SectionDefinitionClashOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_section_clash_orchestra(),
        {"NumInGroup tag 603", "header or trailer", "(definition clash)"},
        "1024 and 1025 reference two definitions of 603 with different first members");
}

TEST(LoaderDisposition, W2SectionRequiredOnlyClashOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_section_required_only_orchestra(),
        {"NumInGroup tag 603", "header or trailer", "(definition clash)"},
        "1024 and 1025 reference two definitions of 603 differing in the required set only");
}

// Two definitions with equal member sets and required sets and different first members differ
// only in their delimiter: a clash at a message key and at a section key.
TEST(LoaderDisposition, W2DelimiterOnlyClashAtAMessageKey) {
    expect_refused<fixpp::dict::XmlLoader>(
        R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
        R"(<field number='8' name='BeginString' type='STRING'/>)"
        R"(<field number='10' name='CheckSum' type='STRING'/>)"
        R"(<field number='35' name='MsgType' type='STRING'/>)"
        R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
        R"(<field number='610' name='T1' type='STRING'/>)"
        R"(<field number='620' name='T2' type='STRING'/></fields>)"
        R"(<header><field name='BeginString' required='Y'/></header>)"
        R"(<messages><message name='MMsg' msgtype='M' msgcat='app'><group name='NoT' required='N'>)"
        R"(<field name='T1' required='N'/><field name='T2' required='N'/></group></message></messages>)"
        R"(<trailer><group name='NoT' required='N'><field name='T2' required='N'/>)"
        R"(<field name='T1' required='N'/></group><field name='CheckSum' required='Y'/></trailer>)"
        R"(<components/></fix>)",
        {"NumInGroup tag 600", "in message 'M'", "(definition clash)"},
        "NoT {T1, T2} in M's body and {T2, T1} in the trailer");
}

TEST(LoaderDisposition, W2SectionDelimiterOnlyClashOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_orchestra(
            kW2OrchFields603,
            R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
            R"(<fixr:groupRef id='5'/></fixr:component>)"
            R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/>)"
            R"(<fixr:groupRef id='6'/></fixr:component>)",
            R"(<fixr:group id='5' name='THead'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/>)"
            R"(<fixr:fieldRef id='620'/></fixr:group>)"
            R"(<fixr:group id='6' name='TTrail'><fixr:numInGroup id='603'/><fixr:fieldRef id='620'/>)"
            R"(<fixr:fieldRef id='610'/></fixr:group>)",
            w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)")),
        {"NumInGroup tag 603", "header or trailer", "(definition clash)"},
        "603 {610, 620} from 1024 and {620, 610} from 1025");
}

// Two section clashes in one dictionary: the refusal names the first one the walk meets.
TEST(LoaderDisposition, W2SectionTwoClashesNameTheFirstOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_orchestra(
            std::string{kW2OrchFields603} +
                R"(<fixr:field id='604' name='NoU' type='NumInGroup'/>)",
            R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
            R"(<fixr:groupRef id='5'/><fixr:groupRef id='7'/></fixr:component>)"
            R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/>)"
            R"(<fixr:groupRef id='8'/><fixr:groupRef id='6'/></fixr:component>)",
            R"(<fixr:group id='5' name='THead'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/></fixr:group>)"
            R"(<fixr:group id='6' name='TTrail'><fixr:numInGroup id='603'/><fixr:fieldRef id='620'/></fixr:group>)"
            R"(<fixr:group id='7' name='UHead'><fixr:numInGroup id='604'/><fixr:fieldRef id='610'/></fixr:group>)"
            R"(<fixr:group id='8' name='UTrail'><fixr:numInGroup id='604'/><fixr:fieldRef id='620'/></fixr:group>)",
            w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)")),
        {"NumInGroup tag 604", "header or trailer", "(definition clash)"},
        "603 and 604 each defined twice; the trailer reaches 604's second definition first");
}

TEST(LoaderDisposition, W2SectionDefinitionClashNoMessageXml) {
    expect_refused<fixpp::dict::XmlLoader>(
        kW2SectionClashNoMessageXml,
        {"NumInGroup tag 600", "header or trailer", "(definition clash)"},
        "a message-free dictionary with NoT in the header and in the trailer");
}

TEST(LoaderDisposition, W2SectionReferenceScopeClashRequiredFirstOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_section_reference_orchestra(/*own_required=*/true, /*required_in_header=*/true),
        {"NumInGroup tag 603", "header or trailer", "(definition clash)"},
        "group 5 from 1024 with presence='required' and from 1025 without");
}

TEST(LoaderDisposition, W2SectionReferenceScopeClashOptionalFirstOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_section_reference_orchestra(/*own_required=*/true, /*required_in_header=*/false),
        {"NumInGroup tag 603", "header or trailer", "(definition clash)"},
        "group 5 from 1024 without presence and from 1025 with presence='required'");
}

TEST(LoaderDisposition, W2SectionReferenceScopeControlEmptyIntrinsicOrchestra) {
    auto const tv = load_table<fixpp::dict::OrchestraLoader>(
        w2_section_reference_orchestra(/*own_required=*/false, /*required_in_header=*/true));
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 603);
    ASSERT_NE(rec, nullptr) << "the section walk recorded group 5 at ([], 603)";
    EXPECT_EQ(rec->delimiter, 610);
}

TEST(LoaderDisposition, W2SectionComponentScopeControlXml) {
    auto const tv = load_table<fixpp::dict::XmlLoader>(kW2ComponentScopeXml);
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 600);
    ASSERT_NE(rec, nullptr) << "the section walk recorded NoT at ([], 600)";
    EXPECT_EQ(rec->delimiter, 610);
}

TEST(LoaderDisposition, W2SameDefinitionTwiceLoads) {
    auto const tv = load_table<fixpp::dict::XmlLoader>(kW2SameDefinitionTwiceXml);
    ASSERT_TRUE(tv.has_value());
    EXPECT_EQ(tv->group_first_field_exact("M", {}, 600), std::optional<std::uint16_t>{610});
}

TEST(LoaderDisposition, W2SameDefinitionTwiceLoadsOrchestra) {
    auto const tv = load_table<fixpp::dict::OrchestraLoader>(w2_same_definition_twice_orchestra());
    ASSERT_TRUE(tv.has_value());
    EXPECT_EQ(tv->group_first_field_exact("M", {}, 603), std::optional<std::uint16_t>{610});
}

TEST(LoaderDisposition, W2OrderAndRepeatsOnlyLoads) {
    auto const tv = load_table<fixpp::dict::XmlLoader>(kW2OrderAndRepeatsXml);
    ASSERT_TRUE(tv.has_value());
    EXPECT_EQ(tv->group_first_field_exact("M", {}, 600), std::optional<std::uint16_t>{640});
}

TEST(LoaderDisposition, W2OrderAndRepeatsOnlyLoadsOrchestra) {
    auto const tv = load_table<fixpp::dict::OrchestraLoader>(w2_order_and_repeats_orchestra());
    ASSERT_TRUE(tv.has_value());
    EXPECT_EQ(tv->group_first_field_exact("M", {}, 601), std::optional<std::uint16_t>{640});
}

TEST(LoaderDisposition, W2SectionDelimiterIsDeclarationFirst) {
    auto const xml = load_table<fixpp::dict::XmlLoader>(kW2SectionDelimiterXml);
    ASSERT_TRUE(xml.has_value());
    auto const* xrec = section_record_at(*xml, {}, 600);
    ASSERT_NE(xrec, nullptr) << "XML: no section record at ([], 600)";
    EXPECT_EQ(xrec->delimiter, 650) << "XML: the section delimiter is the declaration-first member";

    auto const orch = load_table<fixpp::dict::OrchestraLoader>(w2_section_delimiter_orchestra());
    ASSERT_TRUE(orch.has_value());
    auto const* orec = section_record_at(*orch, {}, 603);
    ASSERT_NE(orec, nullptr) << "Orchestra: no section record at ([], 603)";
    EXPECT_EQ(orec->delimiter, 650)
        << "Orchestra: the section delimiter is the declaration-first member";
}

// R-W2-31 item 2, A: the section record of a group referenced required="N" has an empty required
// set, as the message capture of the same header group has.
TEST(LoaderDisposition, W2SectionRequiredSetEmptyUnderOptionalReference) {
    auto const tv = load_table<fixpp::dict::XmlLoader>(kW2SectionOptionalReferenceXml);
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 600);
    ASSERT_NE(rec, nullptr) << "the section walk recorded NoT at ([], 600)";
    EXPECT_EQ(rec->delimiter, 610);
    EXPECT_TRUE(rec->required.empty()) << "the reference is required='N'";
    auto const* occ = occurrence_record_at_root(*tv, "M", 600);
    ASSERT_NE(occ, nullptr) << "M's capture recorded NoT at (M, [], 600)";
    EXPECT_TRUE(occ->required.empty()) << "the reference is required='N'";
}

TEST(LoaderDisposition, W2SectionRequiredSetEmptyUnderOptionalReferenceOrchestra) {
    auto const tv =
        load_table<fixpp::dict::OrchestraLoader>(w2_section_optional_reference_orchestra());
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 603);
    ASSERT_NE(rec, nullptr) << "the section walk recorded group 5 at ([], 603)";
    EXPECT_EQ(rec->delimiter, 610);
    EXPECT_TRUE(rec->required.empty()) << "the groupRef has no presence";
    auto const* occ = occurrence_record_at_root(*tv, "M", 603);
    ASSERT_NE(occ, nullptr) << "M's capture recorded group 5 at (M, [], 603)";
    EXPECT_TRUE(occ->required.empty()) << "the groupRef has no presence";
}

// R-W2-31 item 2, B: one group reached twice at a section key with equal presence gives one
// required set, so it loads.
TEST(LoaderDisposition, W2SectionGroupTwiceEqualPresenceLoadsOrchestra) {
    auto const tv =
        load_table<fixpp::dict::OrchestraLoader>(w2_section_group_twice_equal_presence_orchestra());
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 603);
    ASSERT_NE(rec, nullptr) << "the section walk recorded group 5 at ([], 603)";
    EXPECT_EQ(rec->delimiter, 610);
    EXPECT_EQ(rec->required, (std::vector<std::uint16_t>{610}));
}

// ============================================================================
// W2 D-665-2, the component replay (R-W2-24, R-W2-22; .specify/665-736-group-context.md §2.5,
// §2.6 items 6d and 6e): a component met again at one section path is replayed into the current
// group's member list with the bits its first walk cached, each ANDed with the reference's scope.
// ============================================================================
namespace {

// The XML fields of the 6d / 6e fixtures: NoT(600), T0(609), T1(610), F1(612).
constexpr std::string_view kW2ReplayXmlFields =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
    R"(<field number='609' name='T0' type='STRING'/>)"
    R"(<field number='610' name='T1' type='STRING'/>)"
    R"(<field number='612' name='F1' type='STRING'/></fields>)";

// §2.6 item 6d.1 (seed_665s_compacc.xml): the header and the trailer each hold a NoT group
// {T0, component C}, C = {T1}; message M.
[[nodiscard]] std::string w2_replay_second_definition_xml() {
    return std::string{kW2ReplayXmlFields} +
           R"(<header><field name='BeginString' required='Y'/><group name='NoT' required='N'>)"
           R"(<field name='T0' required='N'/><component name='C' required='N'/></group></header>)"
           R"(<messages><message name='MMsg' msgtype='M' msgcat='app'><field name='F1' required='N'/>)"
           R"(</message></messages>)"
           R"(<trailer><group name='NoT' required='N'><field name='T0' required='N'/>)"
           R"(<component name='C' required='N'/></group><field name='CheckSum' required='Y'/></trailer>)"
           R"(<components><component name='C'><field name='T1' required='N'/></component>)"
           R"(</components></fix>)";
}

// §2.6 item 6d.3's XML twin: no message; the header NoT is {T0, C} and the trailer NoT is {C}.
[[nodiscard]] std::string w2_replay_component_only_no_message_xml() {
    return std::string{kW2ReplayXmlFields} +
           R"(<header><field name='BeginString' required='Y'/><group name='NoT' required='N'>)"
           R"(<field name='T0' required='N'/><component name='C' required='N'/></group></header>)"
           R"(<messages/>)"
           R"(<trailer><group name='NoT' required='N'><component name='C' required='N'/></group>)"
           R"(<field name='CheckSum' required='Y'/></trailer>)"
           R"(<components><component name='C'><field name='T1' required='N'/></component>)"
           R"(</components></fix>)";
}

// §2.6 items 6e.1 / 6e.3 (seed_665s_compref.xml): a header NoT group (required="Y") {T0, C, C},
// C = {T1 required="Y"}; `optional_first` puts the C reference with required="N" first.
[[nodiscard]] std::string w2_replay_component_twice_xml(bool optional_first) {
    std::string const opt = R"(<component name='C' required='N'/>)";
    std::string const req = R"(<component name='C' required='Y'/>)";
    return std::string{kW2ReplayXmlFields} +
           R"(<header><field name='BeginString' required='Y'/><group name='NoT' required='Y'>)"
           R"(<field name='T0' required='N'/>)" +
           (optional_first ? opt + req : req + opt) +
           R"(</group></header>)"
           R"(<messages><message name='MMsg' msgtype='M' msgcat='app'><field name='F1' required='N'/>)"
           R"(</message></messages>)"
           R"(<trailer><field name='CheckSum' required='Y'/></trailer>)"
           R"(<components><component name='C'><field name='T1' required='Y'/></component>)"
           R"(</components></fix>)";
}

// §2.6 items 6d.2 / 6d.3 (seed_orch_665s_compacc.xml, seed_orch_665s_compacc_empty.xml): 1024
// references group 5 and 1025 group 6, both numInGroup 603; group 5 is {610, component 9}, group
// 6 is `group6_body`; component 9 is {611}; no message references 1024, 1025 or either group.
[[nodiscard]] std::string w2_replay_second_definition_orchestra(std::string_view group6_body) {
    return w2_orchestra(
        kW2OrchFields603,
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:groupRef id='5'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/>)"
        R"(<fixr:groupRef id='6'/></fixr:component>)"
        R"(<fixr:component id='9' name='C9'><fixr:fieldRef id='611'/></fixr:component>)",
        R"(<fixr:group id='5' name='THead'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/>)"
        R"(<fixr:componentRef id='9'/></fixr:group>)"
        R"(<fixr:group id='6' name='TTrail'><fixr:numInGroup id='603'/>)" +
            std::string{group6_body} + R"(</fixr:group>)",
        w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}

// §2.6 items 6e.2 / 6e.3 (seed_orch_665s_compref.xml): 1024 references group 5
// presence="required"; group 5 is {610, component 9, component 9}, one reference with
// presence="required"; component 9 is {611 presence="required"}. `optional_first` puts the
// reference without presence first.
[[nodiscard]] std::string w2_replay_component_twice_orchestra(bool optional_first) {
    std::string const opt = R"(<fixr:componentRef id='9'/>)";
    std::string const req = R"(<fixr:componentRef id='9' presence='required'/>)";
    return w2_orchestra(
        kW2OrchFields603,
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:groupRef id='5' presence='required'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/></fixr:component>)"
        R"(<fixr:component id='9' name='C9'><fixr:fieldRef id='611' presence='required'/>)"
        R"(</fixr:component>)",
        R"(<fixr:group id='5' name='TGrp'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/>)" +
            (optional_first ? opt + req : req + opt) + R"(</fixr:group>)",
        w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}

// The XML 6e cells: the section record at ([], 600) and M's capture of the same header group.
void expect_replayed_required_xml(bool optional_first) {
    auto const tv =
        load_table<fixpp::dict::XmlLoader>(w2_replay_component_twice_xml(optional_first));
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 600);
    ASSERT_NE(rec, nullptr) << "the section walk recorded NoT at ([], 600)";
    EXPECT_EQ(rec->delimiter, 609);
    EXPECT_EQ(rec->required, (std::vector<std::uint16_t>{610}))
        << "one reference to C is required='Y' and C's T1 is required='Y'";
    auto const* occ = occurrence_record_at_root(*tv, "M", 600);
    ASSERT_NE(occ, nullptr) << "M's capture recorded NoT at (M, [], 600)";
    EXPECT_EQ(occ->required, (std::vector<std::uint16_t>{610}));
}

void expect_replayed_required_orchestra(bool optional_first) {
    auto const tv = load_table<fixpp::dict::OrchestraLoader>(
        w2_replay_component_twice_orchestra(optional_first));
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 603);
    ASSERT_NE(rec, nullptr) << "the section walk recorded group 5 at ([], 603)";
    EXPECT_EQ(rec->delimiter, 610);
    EXPECT_EQ(rec->required, (std::vector<std::uint16_t>{611}))
        << "one reference to component 9 is presence='required' and 611 is required in it";
}

}  // namespace

// §2.6 item 6d.1: the trailer's NoT replays C, so both definitions are {T0, T1} and load.
TEST(LoaderDisposition, W2SectionComponentReplayedIntoSecondDefinitionLoads) {
    auto const tv = load_table<fixpp::dict::XmlLoader>(w2_replay_second_definition_xml());
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 600);
    ASSERT_NE(rec, nullptr) << "the section walk recorded NoT at ([], 600)";
    EXPECT_EQ(rec->delimiter, 609);
    EXPECT_EQ(rec->members, (std::vector<std::uint16_t>{609, 610}));
}

// §2.6 item 6d.2: group 6 replays component 9, so both definitions are {610, 611} and load.
TEST(LoaderDisposition, W2SectionComponentReplayedIntoSecondDefinitionLoadsOrchestra) {
    auto const tv = load_table<fixpp::dict::OrchestraLoader>(w2_replay_second_definition_orchestra(
        R"(<fixr:fieldRef id='610'/><fixr:componentRef id='9'/>)"));
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 603);
    ASSERT_NE(rec, nullptr) << "the section walk recorded group 5 at ([], 603)";
    EXPECT_EQ(rec->delimiter, 610);
    EXPECT_EQ(rec->members, (std::vector<std::uint16_t>{610, 611}));
}

// §2.6 item 6d.3: group 6 is component 9 alone, {611}, which differs from group 5's {610, 611}.
TEST(LoaderDisposition, W2SectionComponentOnlyDefinitionClashOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_replay_second_definition_orchestra(R"(<fixr:componentRef id='9'/>)"),
        {"NumInGroup tag 603", "header or trailer", "(definition clash)"},
        "group 6 holds only component 9, which group 5 met first at ([603])");
}

// §2.6 item 6d.3's XML twin: the trailer's NoT is C alone, {T1}, against the header's {T0, T1}.
TEST(LoaderDisposition, W2SectionComponentOnlyDefinitionClashNoMessageXml) {
    expect_refused<fixpp::dict::XmlLoader>(
        w2_replay_component_only_no_message_xml(),
        {"NumInGroup tag 600", "header or trailer", "(definition clash)"},
        "a message-free dictionary whose trailer NoT holds only C, which the header NoT met first");
}

// §2.6 item 6e.1: C referenced required="N" first, then required="Y".
TEST(LoaderDisposition, W2SectionComponentTwiceOptionalFirstRequiredSet) {
    expect_replayed_required_xml(/*optional_first=*/true);
}

// §2.6 item 6e.2: component 9 referenced without presence first, then presence="required".
TEST(LoaderDisposition, W2SectionComponentTwiceOptionalFirstRequiredSetOrchestra) {
    expect_replayed_required_orchestra(/*optional_first=*/true);
}

// §2.6 item 6e.3: the reverse order, one pin per loader.
TEST(LoaderDisposition, W2SectionComponentTwiceRequiredFirstRequiredSet) {
    expect_replayed_required_xml(/*optional_first=*/false);
}

TEST(LoaderDisposition, W2SectionComponentTwiceRequiredFirstRequiredSetOrchestra) {
    expect_replayed_required_orchestra(/*optional_first=*/false);
}

// R-W2-43: 6e's fixtures with both component references optional. Neither the first walk nor the
// replay may leave the component's required member required in the section record, which the
// message's capture of the same header group (XML) says independently.
TEST(LoaderDisposition, W2SectionComponentTwiceBothOptionalRequiredSetEmpty) {
    std::string text = w2_replay_component_twice_xml(true);
    std::string const req = "<component name='C' required='Y'/>";
    auto const at = text.find(req);
    ASSERT_NE(at, std::string::npos) << "fixture";
    text.replace(at, req.size(), "<component name='C' required='N'/>");
    auto const tv = load_table<fixpp::dict::XmlLoader>(text);
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 600);
    ASSERT_NE(rec, nullptr) << "the section walk recorded NoT at ([], 600)";
    EXPECT_EQ(rec->members, (std::vector<std::uint16_t>{609, 610}));
    EXPECT_TRUE(rec->required.empty()) << "T1 is required only inside an optional component";
    auto const* occ = occurrence_record_at_root(*tv, "M", 600);
    ASSERT_NE(occ, nullptr) << "M's capture recorded NoT at (M, [], 600)";
    EXPECT_TRUE(occ->required.empty());
}
TEST(LoaderDisposition, W2SectionComponentTwiceBothOptionalRequiredSetEmptyOrchestra) {
    std::string text = w2_replay_component_twice_orchestra(true);
    std::string const req = "<fixr:componentRef id='9' presence='required'/>";
    auto const at = text.find(req);
    ASSERT_NE(at, std::string::npos) << "fixture";
    text.replace(at, req.size(), "<fixr:componentRef id='9'/>");
    auto const tv = load_table<fixpp::dict::OrchestraLoader>(text);
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 603);
    ASSERT_NE(rec, nullptr) << "the section walk recorded group 5 at ([], 603)";
    EXPECT_EQ(rec->members, (std::vector<std::uint16_t>{610, 611}));
    EXPECT_TRUE(rec->required.empty()) << "611 is required only inside an optional component";
}

// fixpp#650 (.specify/650-676-677-loader-guards.md §4): 6e's fixtures with the component also at
// the header's own level, before the group. That walk belongs to no group and emits into none, so
// it must not answer for the replay inside the group.
TEST(LoaderDisposition, W2SectionComponentAtTheSectionLevelThenTwiceInAGroupRequiredSet) {
    std::string text = w2_replay_component_twice_xml(true);
    std::string const group = "<group name='NoT' required='Y'>";
    auto const at = text.find(group);
    ASSERT_NE(at, std::string::npos) << "fixture";
    text.insert(at, "<component name='C' required='N'/>");
    auto const tv = load_table<fixpp::dict::XmlLoader>(text);
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 600);
    ASSERT_NE(rec, nullptr) << "the section walk recorded NoT at ([], 600)";
    EXPECT_EQ(rec->members, (std::vector<std::uint16_t>{609, 610}));
    EXPECT_EQ(rec->required, (std::vector<std::uint16_t>{610}))
        << "the second reference to C is required='Y' and C's T1 is required='Y'";
}

TEST(LoaderDisposition, W2SectionComponentAtTheSectionLevelThenTwiceInAGroupRequiredSetOrchestra) {
    std::string text = w2_replay_component_twice_orchestra(true);
    std::string const group = "<fixr:groupRef id='5' presence='required'/>";
    auto const at = text.find(group);
    ASSERT_NE(at, std::string::npos) << "fixture";
    text.insert(at, "<fixr:componentRef id='9'/>");
    auto const tv = load_table<fixpp::dict::OrchestraLoader>(text);
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 603);
    ASSERT_NE(rec, nullptr) << "the section walk recorded group 5 at ([], 603)";
    EXPECT_EQ(rec->members, (std::vector<std::uint16_t>{610, 611}));
    EXPECT_EQ(rec->required, (std::vector<std::uint16_t>{611}))
        << "the second reference to component 9 is presence='required' and 611 is required in it";
}

// ── W2 D-686-1 (fixpp#686; .specify/665-736-group-context.md §4.5): the delimiter guard over
// every occurrence and every ancestor. Tags: NoQ(603) < NoN(604) < NoP(605) < NoM(606), which
// §4.5 item 4's pool order rests on; NoH(607), NoS1(608), NoS2(609) for the sibling controls;
// X1(610), Y(611), W(612), P1(613), Z(614), H1(615).
namespace {

constexpr std::string_view kW2DelimXmlFields =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
    R"(<field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='603' name='NoQ' type='NUMINGROUP'/>)"
    R"(<field number='604' name='NoN' type='NUMINGROUP'/>)"
    R"(<field number='605' name='NoP' type='NUMINGROUP'/>)"
    R"(<field number='606' name='NoM' type='NUMINGROUP'/>)"
    R"(<field number='607' name='NoH' type='NUMINGROUP'/>)"
    R"(<field number='608' name='NoS1' type='NUMINGROUP'/>)"
    R"(<field number='609' name='NoS2' type='NUMINGROUP'/>)"
    R"(<field number='610' name='X1' type='STRING'/>)"
    R"(<field number='611' name='Y' type='STRING'/>)"
    R"(<field number='612' name='W' type='STRING'/>)"
    R"(<field number='613' name='P1' type='STRING'/>)"
    R"(<field number='614' name='Z' type='STRING'/>)"
    R"(<field number='615' name='H1' type='STRING'/></fields>)";

constexpr std::string_view kW2DelimOrchFields =
    R"(<fixr:field id='603' name='NoQ' type='NumInGroup'/>)"
    R"(<fixr:field id='604' name='NoN' type='NumInGroup'/>)"
    R"(<fixr:field id='605' name='NoP' type='NumInGroup'/>)"
    R"(<fixr:field id='606' name='NoM' type='NumInGroup'/>)"
    R"(<fixr:field id='607' name='NoH' type='NumInGroup'/>)"
    R"(<fixr:field id='608' name='NoS1' type='NumInGroup'/>)"
    R"(<fixr:field id='609' name='NoS2' type='NumInGroup'/>)"
    R"(<fixr:field id='610' name='X1' type='String'/>)"
    R"(<fixr:field id='611' name='Y' type='String'/>)"
    R"(<fixr:field id='612' name='W' type='String'/>)"
    R"(<fixr:field id='613' name='P1' type='String'/>)"
    R"(<fixr:field id='614' name='Z' type='String'/>)"
    R"(<fixr:field id='615' name='H1' type='String'/>)";

// 1024 = {BeginString} plus `header_groups`; 1025 = {CheckSum}.
[[nodiscard]] std::string w2_delim_orch_components(std::string_view header_groups) {
    return R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)" +
           std::string{header_groups} +
           R"(</fixr:component><fixr:component id='1025' name='StandardTrailer'>)"
           R"(<fixr:fieldRef id='10'/></fixr:component>)";
}

// A message `msg_type` whose structure is the header, MsgType, `body` and the trailer.
[[nodiscard]] std::string w2_delim_orch_msg(std::string_view id, std::string_view msg_type,
                                            std::string_view body) {
    return "<fixr:message id='" + std::string{id} + "' name='Msg" + std::string{msg_type} +
           "' msgType='" + std::string{msg_type} +
           "'><fixr:structure><fixr:componentRef id='1024'/><fixr:fieldRef id='35'/>" +
           std::string{body} + "<fixr:componentRef id='1025'/></fixr:structure></fixr:message>";
}

// A message-free XML dictionary whose header holds `header_groups`.
[[nodiscard]] std::string w2_delim_no_message_xml(std::string_view header_groups) {
    return std::string{kW2DelimXmlFields} + R"(<header><field name='BeginString' required='Y'/>)" +
           std::string{header_groups} +
           R"(</header><messages/><trailer><field name='CheckSum' required='Y'/></trailer>)"
           R"(<components/></fix>)";
}

// §4.5 item 1 (seed_686.xml): A holds NoP{P1, NoN{X1}}, B holds NoQ{X1, NoN{X1}}.
[[nodiscard]] std::string w2_delim_parent_xml() {
    return std::string{kW2DelimXmlFields} +
           R"(<messages><message name='MsgA' msgtype='A' msgcat='app'>)"
           R"(<field name='MsgType' required='N'/><group name='NoP' required='N'>)"
           R"(<field name='P1' required='N'/><group name='NoN' required='N'>)"
           R"(<field name='X1' required='N'/></group></group></message>)"
           R"(<message name='MsgB' msgtype='B' msgcat='app'>)"
           R"(<field name='MsgType' required='N'/><group name='NoQ' required='N'>)"
           R"(<field name='X1' required='N'/><group name='NoN' required='N'>)"
           R"(<field name='X1' required='N'/></group></group></message></messages></fix>)";
}

[[nodiscard]] std::string w2_delim_parent_orchestra() {
    return w2_orchestra(
        kW2DelimOrchFields, w2_delim_orch_components(""),
        R"(<fixr:group id='5001' name='PGrp'><fixr:numInGroup id='605'/><fixr:fieldRef id='613'/>)"
        R"(<fixr:groupRef id='5003'/></fixr:group>)"
        R"(<fixr:group id='5002' name='QGrp'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/>)"
        R"(<fixr:groupRef id='5003'/></fixr:group>)"
        R"(<fixr:group id='5003' name='NGrp'><fixr:numInGroup id='604'/><fixr:fieldRef id='610'/>)"
        R"(</fixr:group>)",
        w2_delim_orch_msg("1", "A", R"(<fixr:groupRef id='5001'/>)") +
            w2_delim_orch_msg("2", "B", R"(<fixr:groupRef id='5002'/>)"));
}

// §4.5 item 2 (seed_686anc.xml): NoP{X1, NoN{Y, NoM{X1}}} in message A.
[[nodiscard]] std::string w2_delim_ancestor_xml() {
    return std::string{kW2DelimXmlFields} +
           R"(<messages><message name='MsgA' msgtype='A' msgcat='app'>)"
           R"(<field name='MsgType' required='N'/><group name='NoP' required='N'>)"
           R"(<field name='X1' required='N'/><group name='NoN' required='N'>)"
           R"(<field name='Y' required='N'/><group name='NoM' required='N'>)"
           R"(<field name='X1' required='N'/></group></group></group></message></messages></fix>)";
}

// The ancestor chain NoP{X1, NoN{Y, NoM{X1}}} as Orchestra groups 5001..5003.
constexpr std::string_view kW2DelimOrchAncestorGroups =
    R"(<fixr:group id='5001' name='PGrp'><fixr:numInGroup id='605'/><fixr:fieldRef id='610'/>)"
    R"(<fixr:groupRef id='5002'/></fixr:group>)"
    R"(<fixr:group id='5002' name='NGrp'><fixr:numInGroup id='604'/><fixr:fieldRef id='611'/>)"
    R"(<fixr:groupRef id='5003'/></fixr:group>)"
    R"(<fixr:group id='5003' name='MGrp'><fixr:numInGroup id='606'/><fixr:fieldRef id='610'/>)"
    R"(</fixr:group>)";

// §4.5 item 2's Orchestra twin (seed_orch_686.xml's message A).
[[nodiscard]] std::string w2_delim_ancestor_orchestra() {
    return w2_orchestra(kW2DelimOrchFields, w2_delim_orch_components(""),
                        kW2DelimOrchAncestorGroups,
                        w2_delim_orch_msg("1", "A", R"(<fixr:groupRef id='5001'/>)"));
}

// §4.5 item 3: the header holds NoP{X1, NoN{X1}}; M references neither 1024 nor 1025.
[[nodiscard]] std::string w2_delim_section_parent_orchestra() {
    return w2_orchestra(
        kW2DelimOrchFields, w2_delim_orch_components(R"(<fixr:groupRef id='5001'/>)"),
        R"(<fixr:group id='5001' name='PGrp'><fixr:numInGroup id='605'/><fixr:fieldRef id='610'/>)"
        R"(<fixr:groupRef id='5002'/></fixr:group>)"
        R"(<fixr:group id='5002' name='NGrp'><fixr:numInGroup id='604'/><fixr:fieldRef id='610'/>)"
        R"(</fixr:group>)",
        w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}

// §4.5 item 3b (seed_orch_686sec_anc.xml): the header holds the ancestor chain; M references
// neither 1024 nor 1025.
[[nodiscard]] std::string w2_delim_section_ancestor_orchestra() {
    return w2_orchestra(kW2DelimOrchFields,
                        w2_delim_orch_components(R"(<fixr:groupRef id='5001'/>)"),
                        kW2DelimOrchAncestorGroups, w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}

// §4.5 item 4 (seed_686pool.xml): M holds NoP(605){X1, NoN{Z}} then NoQ(603){W, NoN{X1}}.
[[nodiscard]] std::string w2_delim_pool_order_xml() {
    return std::string{kW2DelimXmlFields} +
           R"(<messages><message name='MsgM' msgtype='M' msgcat='app'>)"
           R"(<field name='MsgType' required='N'/><group name='NoP' required='N'>)"
           R"(<field name='X1' required='N'/><group name='NoN' required='N'>)"
           R"(<field name='Z' required='N'/></group></group><group name='NoQ' required='N'>)"
           R"(<field name='W' required='N'/><group name='NoN' required='N'>)"
           R"(<field name='X1' required='N'/></group></group></message></messages></fix>)";
}

// §4.5 item 4's Orchestra twin (seed_orch_686.xml's message M).
[[nodiscard]] std::string w2_delim_pool_order_orchestra() {
    return w2_orchestra(
        kW2DelimOrchFields, w2_delim_orch_components(""),
        R"(<fixr:group id='5001' name='PGrp'><fixr:numInGroup id='605'/><fixr:fieldRef id='610'/>)"
        R"(<fixr:groupRef id='5002'/></fixr:group>)"
        R"(<fixr:group id='5002' name='NUnderP'><fixr:numInGroup id='604'/><fixr:fieldRef id='614'/>)"
        R"(</fixr:group>)"
        R"(<fixr:group id='5003' name='QGrp'><fixr:numInGroup id='603'/><fixr:fieldRef id='612'/>)"
        R"(<fixr:groupRef id='5004'/></fixr:group>)"
        R"(<fixr:group id='5004' name='NUnderQ'><fixr:numInGroup id='604'/><fixr:fieldRef id='610'/>)"
        R"(</fixr:group>)",
        w2_delim_orch_msg("1", "M", R"(<fixr:groupRef id='5001'/><fixr:groupRef id='5003'/>)"));
}

// §4.5 item 5: siblings sharing a delimiter, in the header (NoH{H1, NoS1{X1}, NoS2{X1}}) and in
// M's body (NoP{P1, NoN{Y}, NoM{Y}}).
[[nodiscard]] std::string w2_delim_siblings_xml() {
    return std::string{kW2DelimXmlFields} +
           R"(<header><field name='BeginString' required='Y'/><group name='NoH' required='N'>)"
           R"(<field name='H1' required='N'/><group name='NoS1' required='N'>)"
           R"(<field name='X1' required='N'/></group><group name='NoS2' required='N'>)"
           R"(<field name='X1' required='N'/></group></group></header>)"
           R"(<messages><message name='MsgM' msgtype='M' msgcat='app'>)"
           R"(<field name='MsgType' required='N'/><group name='NoP' required='N'>)"
           R"(<field name='P1' required='N'/><group name='NoN' required='N'>)"
           R"(<field name='Y' required='N'/></group><group name='NoM' required='N'>)"
           R"(<field name='Y' required='N'/></group></group></message></messages>)"
           R"(<trailer><field name='CheckSum' required='Y'/></trailer><components/></fix>)";
}

[[nodiscard]] std::string w2_delim_siblings_orchestra() {
    return w2_orchestra(
        kW2DelimOrchFields, w2_delim_orch_components(R"(<fixr:groupRef id='5001'/>)"),
        R"(<fixr:group id='5001' name='HGrp'><fixr:numInGroup id='607'/><fixr:fieldRef id='615'/>)"
        R"(<fixr:groupRef id='5002'/><fixr:groupRef id='5003'/></fixr:group>)"
        R"(<fixr:group id='5002' name='S1Grp'><fixr:numInGroup id='608'/><fixr:fieldRef id='610'/>)"
        R"(</fixr:group>)"
        R"(<fixr:group id='5003' name='S2Grp'><fixr:numInGroup id='609'/><fixr:fieldRef id='610'/>)"
        R"(</fixr:group>)"
        R"(<fixr:group id='5004' name='PGrp'><fixr:numInGroup id='605'/><fixr:fieldRef id='613'/>)"
        R"(<fixr:groupRef id='5005'/><fixr:groupRef id='5006'/></fixr:group>)"
        R"(<fixr:group id='5005' name='NGrp'><fixr:numInGroup id='604'/><fixr:fieldRef id='611'/>)"
        R"(</fixr:group>)"
        R"(<fixr:group id='5006' name='MGrp'><fixr:numInGroup id='606'/><fixr:fieldRef id='611'/>)"
        R"(</fixr:group>)",
        w2_delim_orch_msg("1", "M", R"(<fixr:groupRef id='5004'/>)"));
}

// Loads `text` with `Loader` and asserts the load is refused with exactly
// `group_delimiter_collision_error` (for both loaders, as the 072 guard threw), its message
// holding each of `needles`.
template <class Loader>
void expect_delimiter_collision(std::string_view text, std::vector<std::string> const& needles,
                                std::string_view what) {
    std::vector<std::byte> buf(2U * 1024U * 1024U);
    std::pmr::monotonic_buffer_resource mr{buf.data(), buf.size()};
    try {
        auto const d = Loader{}.load_from_string(text, &mr);
        (void)d;
    } catch (group_delimiter_collision_error const& e) {
        EXPECT_TRUE(typeid(e) == typeid(group_delimiter_collision_error))
            << what << ": a type derived from group_delimiter_collision_error: " << e.what();
        std::string const message = e.what();
        for (auto const& n : needles) {
            EXPECT_NE(message.find(n), std::string::npos)
                << what << ": the message lacks \"" << n << "\"; got: " << message;
        }
        return;
    } catch (xml_parse_error const& e) {
        ADD_FAILURE() << what << ": refused by another check: " << e.what();
        return;
    }
    ADD_FAILURE() << what << ": the dictionary loaded; it must be refused";
}

}  // namespace

// §4.5 item 1: NoN's delimiter equals its parent's in B only.
TEST(LoaderDisposition, W2DelimiterCollisionWithParentInAnotherMessage) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        w2_delim_parent_xml(),
        {"nested group 604 has delimiter (first_field_tag) 610",
         "equal to an enclosing group 603's delimiter; a nested group's delimiter must differ from "
         "every enclosing group's"},
        "NoN under NoQ in B; A's NoN under NoP is clean");
}

TEST(LoaderDisposition, W2DelimiterCollisionWithParentInAnotherMessageOrchestra) {
    expect_delimiter_collision<fixpp::dict::OrchestraLoader>(
        w2_delim_parent_orchestra(),
        {"nested group 604 has delimiter (first_field_tag) 610",
         "equal to an enclosing group 603's delimiter; a nested group's delimiter must differ from "
         "every enclosing group's"},
        "group 5003 under 5002 in B; under 5001 in A it is clean");
}

// §4.5 item 2: NoM's delimiter equals its grandparent's, not its parent's.
TEST(LoaderDisposition, W2DelimiterCollisionWithGrandparent) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        w2_delim_ancestor_xml(),
        {"nested group 606 has delimiter (first_field_tag) 610",
         "equal to an enclosing group 605's delimiter; a nested group's delimiter must differ from "
         "every enclosing group's"},
        "NoM under NoN under NoP in A");
}

TEST(LoaderDisposition, W2DelimiterCollisionWithGrandparentOrchestra) {
    expect_delimiter_collision<fixpp::dict::OrchestraLoader>(
        w2_delim_ancestor_orchestra(),
        {"nested group 606 has delimiter (first_field_tag) 610",
         "equal to an enclosing group 605's delimiter; a nested group's delimiter must differ from "
         "every enclosing group's"},
        "group 5003 under 5002 under 5001 in A");
}

// §4.5 item 3: a header chain no message capture holds; parent collision.
TEST(LoaderDisposition, W2SectionDelimiterCollisionWithParentOrchestra) {
    expect_delimiter_collision<fixpp::dict::OrchestraLoader>(
        w2_delim_section_parent_orchestra(),
        {"nested group 604 has delimiter (first_field_tag) 610",
         "equal to an enclosing group 605's delimiter; a nested group's delimiter must differ from "
         "every enclosing group's"},
        "1024's group 5002 under 5001; M references neither 1024 nor 1025");
}

// §4.5 item 3's XML twin (the isolation of item 3b's R-W2-32 twin): no message.
TEST(LoaderDisposition, W2SectionDelimiterCollisionWithParentNoMessageXml) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        w2_delim_no_message_xml(R"(<group name='NoP' required='N'><field name='X1' required='N'/>)"
                                R"(<group name='NoN' required='N'><field name='X1' required='N'/>)"
                                R"(</group></group>)"),
        {"nested group 604 has delimiter (first_field_tag) 610",
         "equal to an enclosing group 605's delimiter; a nested group's delimiter must differ from "
         "every enclosing group's"},
        "a message-free dictionary whose header holds NoP{X1, NoN{X1}}");
}

// §4.5 item 3b: a header chain no message capture holds; grandparent collision only.
TEST(LoaderDisposition, W2SectionDelimiterCollisionWithGrandparentOrchestra) {
    expect_delimiter_collision<fixpp::dict::OrchestraLoader>(
        w2_delim_section_ancestor_orchestra(),
        {"nested group 606 has delimiter (first_field_tag) 610",
         "equal to an enclosing group 605's delimiter; a nested group's delimiter must differ from "
         "every enclosing group's"},
        "1024's group 5003 under 5002 under 5001; M references neither 1024 nor 1025");
}

// §4.5 item 3b's XML twin (R-W2-32): no message.
TEST(LoaderDisposition, W2SectionDelimiterCollisionWithGrandparentNoMessageXml) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        w2_delim_no_message_xml(R"(<group name='NoP' required='N'><field name='X1' required='N'/>)"
                                R"(<group name='NoN' required='N'><field name='Y' required='N'/>)"
                                R"(<group name='NoM' required='N'><field name='X1' required='N'/>)"
                                R"(</group></group></group>)"),
        {"nested group 606 has delimiter (first_field_tag) 610",
         "equal to an enclosing group 605's delimiter; a nested group's delimiter must differ from "
         "every enclosing group's"},
        "a message-free dictionary whose header holds NoP{X1, NoN{Y, NoM{X1}}}");
}

// §4.5 item 4 (R-W2-4): no co-occurring pair collides, so the dictionary loads, with NoN's
// delimiter per context.
TEST(LoaderDisposition, W2PoolOrderShapeLoads) {
    auto const tv = load_table<fixpp::dict::XmlLoader>(w2_delim_pool_order_xml());
    ASSERT_TRUE(tv.has_value());
    std::array<std::uint16_t, 1> const under_p{605};
    std::array<std::uint16_t, 1> const under_q{603};
    expect_ctx_record(*tv, "M", under_p, 604, 614, {614}, "NoN under NoP");
    expect_ctx_record(*tv, "M", under_q, 604, 610, {610}, "NoN under NoQ");
}

TEST(LoaderDisposition, W2PoolOrderShapeLoadsOrchestra) {
    auto const tv = load_table<fixpp::dict::OrchestraLoader>(w2_delim_pool_order_orchestra());
    ASSERT_TRUE(tv.has_value());
    std::array<std::uint16_t, 1> const under_p{605};
    std::array<std::uint16_t, 1> const under_q{603};
    expect_ctx_record(*tv, "M", under_p, 604, 614, {614}, "group 5002 under 5001");
    expect_ctx_record(*tv, "M", under_q, 604, 610, {610}, "group 5004 under 5003");
}

// §4.5 item 5: a delimiter shared by siblings is not a collision, in a section and in a body.
TEST(LoaderDisposition, W2SiblingDelimitersLoad) {
    auto const tv = load_table<fixpp::dict::XmlLoader>(w2_delim_siblings_xml());
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 607);
    ASSERT_NE(rec, nullptr) << "the section walk recorded NoH at ([], 607)";
    EXPECT_EQ(rec->delimiter, 615);
}

TEST(LoaderDisposition, W2SiblingDelimitersLoadOrchestra) {
    auto const tv = load_table<fixpp::dict::OrchestraLoader>(w2_delim_siblings_orchestra());
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 607);
    ASSERT_NE(rec, nullptr) << "the section walk recorded group 5001 at ([], 607)";
    EXPECT_EQ(rec->delimiter, 615);
}

// ── fixpp#763 (.specify/650-676-677-loader-guards.md §3): the guard over every direct member. A
// nested group that holds an enclosing group's delimiter anywhere at its own level, not only
// first, splits that group's instances wrongly, so the load is refused.
namespace {

// The refusal's text, for the nested group `no_tag`, the member and the enclosing group.
[[nodiscard]] std::string member_collision(int no_tag, int member, int ancestor) {
    return "fixpp::dict::group_delimiter_collision_error: nested group " + std::to_string(no_tag) +
           " holds " + std::to_string(member) + ", the delimiter of its enclosing group " +
           std::to_string(ancestor) +
           ", as a member; a nested group must not hold an enclosing group's delimiter";
}

[[nodiscard]] std::string d763_field(std::string_view name) {
    return "<field name='" + std::string{name} + "' required='N'/>";
}

[[nodiscard]] std::string d763_group(std::string_view name, std::string const& body) {
    return "<group name='" + std::string{name} + "' required='N'>" + body + "</group>";
}

// One message M whose body is `groups`; the header holds `header_groups`.
[[nodiscard]] std::string d763_message_xml(std::string const& groups,
                                           std::string const& header_groups = {}) {
    return std::string{kW2DelimXmlFields} + "<header>" + d763_field("BeginString") + header_groups +
           "</header><messages><message name='MsgM' msgtype='M' msgcat='app'>" +
           d763_field("MsgType") + groups + "</message></messages><trailer>" +
           d763_field("CheckSum") + "</trailer><components/></fix>";
}

[[nodiscard]] std::string d763_ref(std::string_view kind, int id) {
    return "<fixr:" + std::string{kind} + " id='" + std::to_string(id) + "'/>";
}

[[nodiscard]] std::string d763_orch_group(int id, int no_tag, std::string const& body) {
    return "<fixr:group id='" + std::to_string(id) + "' name='G" + std::to_string(id) + "'>" +
           d763_ref("numInGroup", no_tag) + body + "</fixr:group>";
}

// Message M's body refers to `groups`' group 5001; the header has no group.
[[nodiscard]] std::string d763_message_orchestra(std::string const& groups) {
    return w2_orchestra(kW2DelimOrchFields, w2_delim_orch_components(""), groups,
                        w2_delim_orch_msg("1", "M", d763_ref("groupRef", 5001)));
}

// The header refers to group 5001; message M refers to neither 1024 nor 1025.
[[nodiscard]] std::string d763_section_orchestra(std::string const& groups) {
    return w2_orchestra(kW2DelimOrchFields, w2_delim_orch_components(d763_ref("groupRef", 5001)),
                        groups, w2_orch_msg_m(d763_ref("fieldRef", 35)));
}

// NoP{X1, NoN{Y, X1}}.
[[nodiscard]] std::string d763_parent_groups() {
    return d763_group("NoP",
                      d763_field("X1") + d763_group("NoN", d763_field("Y") + d763_field("X1")));
}

[[nodiscard]] std::string d763_parent_groups_orchestra() {
    return d763_orch_group(5001, 605, d763_ref("fieldRef", 610) + d763_ref("groupRef", 5002)) +
           d763_orch_group(5002, 604, d763_ref("fieldRef", 611) + d763_ref("fieldRef", 610));
}

// NoP{X1, NoN{Y, NoM{W, X1}}}: the parent NoN neither holds X1 nor starts with it.
[[nodiscard]] std::string d763_grandparent_groups() {
    return d763_group(
        "NoP", d763_field("X1") +
                   d763_group("NoN", d763_field("Y") +
                                         d763_group("NoM", d763_field("W") + d763_field("X1"))));
}

[[nodiscard]] std::string d763_grandparent_groups_orchestra() {
    return d763_orch_group(5001, 605, d763_ref("fieldRef", 610) + d763_ref("groupRef", 5002)) +
           d763_orch_group(5002, 604, d763_ref("fieldRef", 611) + d763_ref("groupRef", 5003)) +
           d763_orch_group(5003, 606, d763_ref("fieldRef", 612) + d763_ref("fieldRef", 610));
}

// NoP{X1, NoN{Y, NoM{W, Y, X1}}}: NoM holds both ancestors' delimiters, the nearer one first.
[[nodiscard]] std::string d763_both_ancestors_groups() {
    return d763_group(
        "NoP", d763_field("X1") +
                   d763_group("NoN", d763_field("Y") +
                                         d763_group("NoM", d763_field("W") + d763_field("Y") +
                                                               d763_field("X1"))));
}

// NoP{X1, NoH{Y, NoM{W, Y}, NoN{Z, Y, X1}}}. Two groups offend: NoM(606), which closes first,
// holds NoH's delimiter; NoN(604), first in key order, holds NoH's and then NoP's.
[[nodiscard]] std::string d763_two_offenders_groups() {
    return d763_group(
        "NoP", d763_field("X1") +
                   d763_group("NoH", d763_field("Y") +
                                         d763_group("NoM", d763_field("W") + d763_field("Y")) +
                                         d763_group("NoN", d763_field("Z") + d763_field("Y") +
                                                               d763_field("X1"))));
}

[[nodiscard]] std::string d763_two_offenders_groups_orchestra() {
    return d763_orch_group(5001, 605, d763_ref("fieldRef", 610) + d763_ref("groupRef", 5002)) +
           d763_orch_group(5002, 607,
                           d763_ref("fieldRef", 611) + d763_ref("groupRef", 5003) +
                               d763_ref("groupRef", 5004)) +
           d763_orch_group(5003, 606, d763_ref("fieldRef", 612) + d763_ref("fieldRef", 611)) +
           d763_orch_group(
               5004, 604,
               d763_ref("fieldRef", 614) + d763_ref("fieldRef", 611) + d763_ref("fieldRef", 610));
}

// The 072 guard's conforming dialect before fixpp#763: NoOuter{SharedDelim, NoInner{InnerData,
// SharedDelim}}.
constexpr std::string_view kD763OldConformingXml =
    R"(<fix type='FIX' major='4' minor='4' servicepack='0'>)"
    R"(<fields>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='100' name='NoOuter' type='NUMINGROUP'/>)"
    R"(<field number='150' name='SharedDelim' type='INT'/>)"
    R"(<field number='200' name='NoInner' type='NUMINGROUP'/>)"
    R"(<field number='250' name='InnerData' type='STRING'/>)"
    R"(</fields>)"
    R"(<messages><message name='Ok' msgtype='U' msgcat='app'>)"
    R"(<field name='MsgType' required='N'/>)"
    R"(<group name='NoOuter' required='N'>)"
    R"(<field name='SharedDelim' required='N'/>)"
    R"(<group name='NoInner' required='N'>)"
    R"(<field name='InnerData' required='N'/>)"
    R"(<field name='SharedDelim' required='N'/>)"
    R"(</group></group></message></messages></fix>)";

}  // namespace

TEST(LoaderDisposition, D763MemberIsTheParentsDelimiter) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        kD763OldConformingXml, {member_collision(200, 150, 100)}, "the old conforming dialect");
}

TEST(LoaderDisposition, D763MemberIsTheParentsDelimiterOrchestra) {
    expect_delimiter_collision<fixpp::dict::OrchestraLoader>(
        d763_message_orchestra(d763_parent_groups_orchestra()), {member_collision(604, 610, 605)},
        "group 5002 under 5001 in M");
}

TEST(LoaderDisposition, D763MemberIsTheGrandparentsDelimiter) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(d763_message_xml(d763_grandparent_groups()),
                                                       {member_collision(606, 610, 605)},
                                                       "NoM under NoN under NoP in M");
}

TEST(LoaderDisposition, D763MemberIsTheGrandparentsDelimiterOrchestra) {
    expect_delimiter_collision<fixpp::dict::OrchestraLoader>(
        d763_message_orchestra(d763_grandparent_groups_orchestra()),
        {member_collision(606, 610, 605)}, "group 5003 under 5002 under 5001 in M");
}

// In the header, where no message capture holds the chain: a dictionary with no message in
// QuickFIX XML, a component no message refers to in Orchestra.
TEST(LoaderDisposition, D763SectionMemberIsTheParentsDelimiterNoMessageXml) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        w2_delim_no_message_xml(d763_parent_groups()), {member_collision(604, 610, 605)},
        "the header's NoN under NoP");
}

TEST(LoaderDisposition, D763SectionMemberIsTheParentsDelimiterOrchestra) {
    expect_delimiter_collision<fixpp::dict::OrchestraLoader>(
        d763_section_orchestra(d763_parent_groups_orchestra()), {member_collision(604, 610, 605)},
        "1024's group 5002 under 5001");
}

TEST(LoaderDisposition, D763SectionMemberIsTheGrandparentsDelimiterNoMessageXml) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        w2_delim_no_message_xml(d763_grandparent_groups()), {member_collision(606, 610, 605)},
        "the header's NoM under NoN under NoP");
}

TEST(LoaderDisposition, D763SectionMemberIsTheGrandparentsDelimiterOrchestra) {
    expect_delimiter_collision<fixpp::dict::OrchestraLoader>(
        d763_section_orchestra(d763_grandparent_groups_orchestra()),
        {member_collision(606, 610, 605)}, "1024's group 5003 under 5002 under 5001");
}

// Both checks go from the outermost ancestor inwards.
TEST(LoaderDisposition, D763TheOutermostAncestorIsReported) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        d763_message_xml(d763_both_ancestors_groups()), {member_collision(606, 610, 605)},
        "in a message");
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        w2_delim_no_message_xml(d763_both_ancestors_groups()), {member_collision(606, 610, 605)},
        "in the header");
}

// Of two groups that offend, the one reported is the first in key order, not the first closed, and
// with its outermost ancestor.
TEST(LoaderDisposition, D763TheFirstCaptureInKeyOrderIsReported) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        d763_message_xml(d763_two_offenders_groups()), {member_collision(604, 610, 605)},
        "in a message");
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        w2_delim_no_message_xml(d763_two_offenders_groups()), {member_collision(604, 610, 605)},
        "in the header");
}

TEST(LoaderDisposition, D763TheFirstCaptureInKeyOrderIsReportedOrchestra) {
    expect_delimiter_collision<fixpp::dict::OrchestraLoader>(
        d763_message_orchestra(d763_two_offenders_groups_orchestra()),
        {member_collision(604, 610, 605)}, "in a message");
    expect_delimiter_collision<fixpp::dict::OrchestraLoader>(
        d763_section_orchestra(d763_two_offenders_groups_orchestra()),
        {member_collision(604, 610, 605)}, "in 1024");
}

// The header check keeps the enclosing groups when it leaves a finished sibling: NoP{X1,
// NoN{Y, NoH{W}}, NoM{Z, X1}}. NoN's branch is clean and comes first in key order.
TEST(LoaderDisposition, D763SectionCollisionAfterACleanSiblingNoMessageXml) {
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        w2_delim_no_message_xml(d763_group(
            "NoP", d763_field("X1") +
                       d763_group("NoN", d763_field("Y") + d763_group("NoH", d763_field("W"))) +
                       d763_group("NoM", d763_field("Z") + d763_field("X1")))),
        {member_collision(606, 610, 605)}, "the header's NoM after NoN and NoH");
}

// It also drops every group of that branch: NoP{P1, NoN{Y, NoH{W}}, NoM{Z, Y, W}} loads, since
// NoN and NoH do not enclose NoM.
TEST(LoaderDisposition, D763SectionMembersOfAFinishedBranchLoadNoMessageXml) {
    auto const tv = load_table<fixpp::dict::XmlLoader>(w2_delim_no_message_xml(d763_group(
        "NoP", d763_field("P1") +
                   d763_group("NoN", d763_field("Y") + d763_group("NoH", d763_field("W"))) +
                   d763_group("NoM", d763_field("Z") + d763_field("Y") + d763_field("W")))));
    ASSERT_TRUE(tv.has_value());
    std::array<std::uint16_t, 1> const under_p{605};
    auto const* rec = section_record_at(*tv, under_p, 606);
    ASSERT_NE(rec, nullptr) << "the section walk recorded NoM at ([605], 606)";
    EXPECT_EQ(rec->delimiter, 614);
}

// The message check goes past `kMaxGroupContextDepth`: NoLeaf{LeafF, D<n>} sits under n nested
// groups, each led by its own delimiter D<i>, and holds the innermost one's, where n is one more
// than the clamp keeps. The two loaders share the check, so one format answers for both.
TEST(LoaderDisposition, D763ACollisionPastTheClampIsReported) {
    std::string text = make_deep_nesting_xml();
    std::string const leaf = d763_field("LeafF");
    auto const at = text.find(leaf);
    ASSERT_NE(at, std::string::npos) << "fixture";
    text.insert(at + leaf.size(), d763_field("D" + std::to_string(kDeepChainLen)));
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        text,
        {member_collision(kDeepLeafNoTag, kDeepDelimBase + kDeepChainLen,
                          kDeepCountBase + kDeepChainLen)},
        "NoLeaf holds its parent's delimiter, the parent lying past the clamp");
}

// A definition clash in the same message is reported before a collision, though the collision comes
// first both in the document and in key order: NoP{X1, NoN{Y, X1}}, then NoS1{W} and NoS1{Z}.
TEST(LoaderDisposition, D763ADefinitionClashIsReportedFirst) {
    expect_refused<fixpp::dict::XmlLoader>(
        d763_message_xml(d763_parent_groups() + d763_group("NoS1", d763_field("W")) +
                         d763_group("NoS1", d763_field("Z"))),
        {"NumInGroup tag 608", "in message 'M'", "(definition clash)"}, "NoS1 twice after NoP");
}

TEST(LoaderDisposition, D763ADefinitionClashIsReportedFirstOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_orchestra(kW2DelimOrchFields, w2_delim_orch_components(""),
                     d763_parent_groups_orchestra() +
                         d763_orch_group(5003, 608, d763_ref("fieldRef", 612)) +
                         d763_orch_group(5004, 608, d763_ref("fieldRef", 614)),
                     w2_delim_orch_msg("1", "M",
                                       d763_ref("groupRef", 5001) + d763_ref("groupRef", 5003) +
                                           d763_ref("groupRef", 5004))),
        {"NumInGroup tag 608", "in message 'M'", "(definition clash)"}, "5003 and 5004 after 5001");
}

// The collision is looked for where a message, the header or the trailer expands a group. In a
// component that none of them reaches, no frame is read through it, and the dictionary loads; the
// same component referenced from the message is refused.
TEST(LoaderDisposition, D763AComponentNothingReachesLoads) {
    auto const text = [](std::string const& message_body) {
        return std::string{kW2DelimXmlFields} + "<header>" + d763_field("BeginString") +
               "</header><messages><message name='MsgM' msgtype='M' msgcat='app'>" +
               d763_field("MsgType") + message_body + "</message></messages><trailer>" +
               d763_field("CheckSum") + "</trailer><components><component name='Parties'>" +
               d763_parent_groups() + "</component></components></fix>";
    };
    EXPECT_TRUE(load_table<fixpp::dict::XmlLoader>(text({})).has_value());
    expect_delimiter_collision<fixpp::dict::XmlLoader>(
        text("<component name='Parties' required='N'/>"), {member_collision(604, 610, 605)},
        "the component referenced from the message");
}

// Not collisions, in a message and in the header: an outer group whose own delimiter is the
// nested group's count tag, NoP{NoN{X1}, P1}, since NoN does not hold its own count tag; and
// siblings that share a member, NoP{P1, NoN{Y, W}, NoM{Z, W}}.
TEST(LoaderDisposition, D763CountTagDelimiterAndSiblingMembersLoad) {
    std::string const count_tag =
        d763_group("NoP", d763_group("NoN", d763_field("X1")) + d763_field("P1"));
    std::string const siblings =
        d763_group("NoP", d763_field("P1") + d763_group("NoN", d763_field("Y") + d763_field("W")) +
                              d763_group("NoM", d763_field("Z") + d763_field("W")));
    for (auto const& [groups, delimiter] :
         {std::pair{count_tag, std::uint16_t{604}}, std::pair{siblings, std::uint16_t{613}}}) {
        auto const tv = load_table<fixpp::dict::XmlLoader>(d763_message_xml(groups, groups));
        ASSERT_TRUE(tv.has_value()) << delimiter;
        auto const* rec = section_record_at(*tv, {}, 605);
        ASSERT_NE(rec, nullptr) << delimiter;
        EXPECT_EQ(rec->delimiter, delimiter);
        EXPECT_EQ(tv->wire_group_first_field("M", {}, 605), delimiter);
    }
}

TEST(LoaderDisposition, D763CountTagDelimiterAndSiblingMembersLoadOrchestra) {
    std::string const count_tag =
        d763_orch_group(5001, 605, d763_ref("groupRef", 5002) + d763_ref("fieldRef", 613)) +
        d763_orch_group(5002, 604, d763_ref("fieldRef", 610));
    std::string const siblings =
        d763_orch_group(
            5001, 605,
            d763_ref("fieldRef", 613) + d763_ref("groupRef", 5002) + d763_ref("groupRef", 5003)) +
        d763_orch_group(5002, 604, d763_ref("fieldRef", 611) + d763_ref("fieldRef", 612)) +
        d763_orch_group(5003, 606, d763_ref("fieldRef", 614) + d763_ref("fieldRef", 612));
    for (auto const& [groups, delimiter] :
         {std::pair{count_tag, std::uint16_t{604}}, std::pair{siblings, std::uint16_t{613}}}) {
        auto const in_message =
            load_table<fixpp::dict::OrchestraLoader>(d763_message_orchestra(groups));
        ASSERT_TRUE(in_message.has_value()) << delimiter;
        EXPECT_EQ(in_message->wire_group_first_field("M", {}, 605), delimiter);
        auto const in_section =
            load_table<fixpp::dict::OrchestraLoader>(d763_section_orchestra(groups));
        ASSERT_TRUE(in_section.has_value()) << delimiter;
        auto const* rec = section_record_at(*in_section, {}, 605);
        ASSERT_NE(rec, nullptr) << delimiter;
        EXPECT_EQ(rec->delimiter, delimiter);
    }
}

// ============================================================================
// W2 R-W2-36 (2) (.specify/665-736-group-context.md §11.2; L-100-1's "not fixed" section-key
// bullet): one count tag with two definitions at one section key, in the two shapes the
// header-and-trailer cells do not build — two header components at one level, and two header paths
// deeper than kMaxGroupContextDepth that clamp to one key. No message expands the header, so no
// message capture holds either occurrence and only SectionGroupSink::record's clash test can refuse
// them. Each refusal has a control with equal definitions; the clamp shape also has the same two
// paths one level shallower, which are two keys.
// ============================================================================
namespace {

// The first count tag of the header chain NoG1(701){G1(801), NoG2(702){G2(802), …}}.
constexpr std::uint16_t kChainNoTag0 = 701;

// XML fields: BeginString(8), CheckSum(10), NoT(600), T610, T620, the chain's NoG<i>(700 + i) and
// G<i>(800 + i) for i in 1..17, NoA(720), A1(820), NoB(721), B1(821).
[[nodiscard]] std::string w2_l1001_xml_fields() {
    std::string s = R"(<fix type='FIX' major='4' minor='4' servicepack='0'><fields>)"
                    R"(<field number='8' name='BeginString' type='STRING'/>)"
                    R"(<field number='10' name='CheckSum' type='STRING'/>)"
                    R"(<field number='600' name='NoT' type='NUMINGROUP'/>)"
                    R"(<field number='610' name='T610' type='STRING'/>)"
                    R"(<field number='620' name='T620' type='STRING'/>)"
                    R"(<field number='720' name='NoA' type='NUMINGROUP'/>)"
                    R"(<field number='820' name='A1' type='STRING'/>)"
                    R"(<field number='721' name='NoB' type='NUMINGROUP'/>)"
                    R"(<field number='821' name='B1' type='STRING'/>)";
    for (int i = 1; i <= 17; ++i) {
        auto const n = std::to_string(i);
        s += "<field number='" + std::to_string(700 + i) + "' name='NoG" + n +
             "' type='NUMINGROUP'/><field number='" + std::to_string(800 + i) + "' name='G" + n +
             "' type='STRING'/>";
    }
    return s + "</fields>";
}

// A message-free XML dictionary whose header is BeginString then header_body.
[[nodiscard]] std::string w2_l1001_xml(std::string_view header_body, std::string_view components) {
    return w2_l1001_xml_fields() + R"(<header><field name='BeginString' required='Y'/>)" +
           std::string{header_body} +
           R"(</header><messages/><trailer><field name='CheckSum' required='Y'/></trailer>)"
           R"(<components>)" +
           std::string{components} + "</components></fix>";
}

// Shape 1: the header references components C1 = {NoT{T610}} and C2 = {NoT{second}}.
[[nodiscard]] std::string w2_two_header_components_xml(std::string_view second) {
    return w2_l1001_xml(
        R"(<component name='C1' required='N'/><component name='C2' required='N'/>)",
        R"(<component name='C1'><group name='NoT' required='N'><field name='T610' required='N'/>)"
        R"(</group></component><component name='C2'><group name='NoT' required='N'><field name=')" +
            std::string{second} + R"(' required='N'/></group></component>)");
}

// Shape 2: the header chain NoG1..NoG<depth>, each NoG<i> = {G<i>, …}, and inside NoG<depth> the
// siblings NoA{A1, NoT{T610}} and NoB{B1, NoT{second}}. NoT's two paths are the chain then NoA,
// and the chain then NoB: depth + 1 tags each, equal in their first depth.
[[nodiscard]] std::string w2_clamped_paths_xml(int depth, std::string_view second) {
    std::string open;
    std::string close;
    for (int i = 1; i <= depth; ++i) {
        auto const n = std::to_string(i);
        open += "<group name='NoG" + n + "' required='N'><field name='G" + n + "' required='N'/>";
        close += "</group>";
    }
    std::string const siblings =
        R"(<group name='NoA' required='N'><field name='A1' required='N'/>)"
        R"(<group name='NoT' required='N'><field name='T610' required='N'/></group></group>)"
        R"(<group name='NoB' required='N'><field name='B1' required='N'/>)"
        R"(<group name='NoT' required='N'><field name=')" +
        std::string{second} + R"(' required='N'/></group></group>)";
    return w2_l1001_xml(open + siblings + close, "");
}

// The Orchestra fields of both shapes: NoT(603), T610, T620, and the chain's as in the XML.
[[nodiscard]] std::string w2_l1001_orch_fields() {
    std::string s = R"(<fixr:field id='603' name='NoT' type='NumInGroup'/>)"
                    R"(<fixr:field id='610' name='T610' type='String'/>)"
                    R"(<fixr:field id='620' name='T620' type='String'/>)"
                    R"(<fixr:field id='720' name='NoA' type='NumInGroup'/>)"
                    R"(<fixr:field id='820' name='A1' type='String'/>)"
                    R"(<fixr:field id='721' name='NoB' type='NumInGroup'/>)"
                    R"(<fixr:field id='821' name='B1' type='String'/>)";
    for (int i = 1; i <= 17; ++i) {
        auto const n = std::to_string(i);
        s += "<fixr:field id='" + std::to_string(700 + i) + "' name='NoG" + n +
             "' type='NumInGroup'/><fixr:field id='" + std::to_string(800 + i) + "' name='G" + n +
             "' type='String'/>";
    }
    return s;
}

// Shape 1, Orchestra: 1024 references components 9 = {group 5} and 11 = {group 6}; group 5 is
// NoT{T610}, group 6 is NoT{second}. M references neither 1024 nor 1025.
[[nodiscard]] std::string w2_two_header_components_orchestra(std::string_view second) {
    return w2_orchestra(
        w2_l1001_orch_fields(),
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:componentRef id='9'/><fixr:componentRef id='11'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/></fixr:component>)"
        R"(<fixr:component id='9' name='C9'><fixr:groupRef id='5'/></fixr:component>)"
        R"(<fixr:component id='11' name='C11'><fixr:groupRef id='6'/></fixr:component>)",
        R"(<fixr:group id='5' name='TFirst'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/>)"
        R"(</fixr:group><fixr:group id='6' name='TSecond'><fixr:numInGroup id='603'/>)"
        R"(<fixr:fieldRef id=')" +
            std::string{second} + R"('/></fixr:group>)",
        w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}

// Shape 2, Orchestra: groups 9001..9000+depth form the chain under 1024; inside the last, group
// 9101 = NoA{A1, group 9201 = NoT{T610}} and group 9102 = NoB{B1, group 9202 = NoT{second}}.
[[nodiscard]] std::string w2_clamped_paths_orchestra(int depth, std::string_view second) {
    std::string groups;
    for (int i = 1; i <= depth; ++i) {
        groups += "<fixr:group id='" + std::to_string(9000 + i) + "' name='GGrp" +
                  std::to_string(i) + "'><fixr:numInGroup id='" + std::to_string(700 + i) +
                  "'/><fixr:fieldRef id='" + std::to_string(800 + i) + "'/>";
        groups += i < depth
                      ? "<fixr:groupRef id='" + std::to_string(9001 + i) + "'/>"
                      : std::string{R"(<fixr:groupRef id='9101'/><fixr:groupRef id='9102'/>)"};
        groups += "</fixr:group>";
    }
    groups +=
        R"(<fixr:group id='9101' name='AGrp'><fixr:numInGroup id='720'/><fixr:fieldRef id='820'/>)"
        R"(<fixr:groupRef id='9201'/></fixr:group>)"
        R"(<fixr:group id='9102' name='BGrp'><fixr:numInGroup id='721'/><fixr:fieldRef id='821'/>)"
        R"(<fixr:groupRef id='9202'/></fixr:group>)"
        R"(<fixr:group id='9201' name='TUnderA'><fixr:numInGroup id='603'/><fixr:fieldRef id='610'/>)"
        R"(</fixr:group><fixr:group id='9202' name='TUnderB'><fixr:numInGroup id='603'/>)"
        R"(<fixr:fieldRef id=')" +
        std::string{second} + R"('/></fixr:group>)";
    return w2_orchestra(
        w2_l1001_orch_fields(),
        R"(<fixr:component id='1024' name='StandardHeader'><fixr:fieldRef id='8'/>)"
        R"(<fixr:groupRef id='9001'/></fixr:component>)"
        R"(<fixr:component id='1025' name='StandardTrailer'><fixr:fieldRef id='10'/></fixr:component>)",
        groups, w2_orch_msg_m(R"(<fixr:fieldRef id='35'/>)"));
}

// The chain's count tags NoG1..NoG<depth>, then last.
[[nodiscard]] std::vector<std::uint16_t> w2_chain_path(int depth, std::uint16_t last) {
    std::vector<std::uint16_t> p;
    for (int i = 0; i < depth; ++i) {
        p.push_back(static_cast<std::uint16_t>(kChainNoTag0 + i));
    }
    p.push_back(last);
    return p;
}

}  // namespace

TEST(LoaderDisposition, W2SectionDefinitionClashTwoHeaderComponentsNoMessageXml) {
    expect_refused<fixpp::dict::XmlLoader>(
        w2_two_header_components_xml("T620"),
        {"NumInGroup tag 600", "at one header or trailer context key", "(definition clash)"},
        "the header's components C1 and C2 hold NoT {T610} and {T620}");
}

TEST(LoaderDisposition, W2SectionDefinitionClashTwoHeaderComponentsNoMessageOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_two_header_components_orchestra("620"),
        {"NumInGroup tag 603", "at one header or trailer context key", "(definition clash)"},
        "1024's components 9 and 11 hold groups 5 {610} and 6 {620}");
}

TEST(LoaderDisposition, W2SectionTwoHeaderComponentsEqualDefinitionLoadsXml) {
    auto const tv = load_table<fixpp::dict::XmlLoader>(w2_two_header_components_xml("T610"));
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 600);
    ASSERT_NE(rec, nullptr) << "the section walk recorded NoT at ([], 600)";
    EXPECT_EQ(rec->delimiter, 610);
}

TEST(LoaderDisposition, W2SectionTwoHeaderComponentsEqualDefinitionLoadsOrchestra) {
    auto const tv =
        load_table<fixpp::dict::OrchestraLoader>(w2_two_header_components_orchestra("610"));
    ASSERT_TRUE(tv.has_value());
    auto const* rec = section_record_at(*tv, {}, 603);
    ASSERT_NE(rec, nullptr) << "the section walk recorded group 5 at ([], 603)";
    EXPECT_EQ(rec->delimiter, 610);
}

// kMaxGroupContextDepth chain levels, then NoA or NoB: NoT's two paths differ only past the clamp.
TEST(LoaderDisposition, W2SectionDefinitionClashClampedPathsNoMessageXml) {
    expect_refused<fixpp::dict::XmlLoader>(
        w2_clamped_paths_xml(static_cast<int>(fixpp::dict::kMaxGroupContextDepth), "T620"),
        {"NumInGroup tag 600", "at one header or trailer context key", "(definition clash)"},
        "NoT {T610} under the chain then NoA, {T620} under the chain then NoB");
}

TEST(LoaderDisposition, W2SectionDefinitionClashClampedPathsNoMessageOrchestra) {
    expect_refused<fixpp::dict::OrchestraLoader>(
        w2_clamped_paths_orchestra(static_cast<int>(fixpp::dict::kMaxGroupContextDepth), "620"),
        {"NumInGroup tag 603", "at one header or trailer context key", "(definition clash)"},
        "group 9201 {610} under the chain then 9101, group 9202 {620} under the chain then 9102");
}

TEST(LoaderDisposition, W2SectionClampedPathsEqualDefinitionLoadsXml) {
    int const depth = static_cast<int>(fixpp::dict::kMaxGroupContextDepth);
    auto const tv = load_table<fixpp::dict::XmlLoader>(w2_clamped_paths_xml(depth, "T610"));
    ASSERT_TRUE(tv.has_value());
    auto const path =
        w2_chain_path(depth - 1, static_cast<std::uint16_t>(kChainNoTag0 + depth - 1));
    auto const* rec = section_record_at(*tv, path, 600);
    ASSERT_NE(rec, nullptr) << "the section walk recorded NoT at the clamped key";
    EXPECT_EQ(rec->delimiter, 610);
}

TEST(LoaderDisposition, W2SectionClampedPathsEqualDefinitionLoadsOrchestra) {
    int const depth = static_cast<int>(fixpp::dict::kMaxGroupContextDepth);
    auto const tv =
        load_table<fixpp::dict::OrchestraLoader>(w2_clamped_paths_orchestra(depth, "610"));
    ASSERT_TRUE(tv.has_value());
    auto const path =
        w2_chain_path(depth - 1, static_cast<std::uint16_t>(kChainNoTag0 + depth - 1));
    auto const* rec = section_record_at(*tv, path, 603);
    ASSERT_NE(rec, nullptr) << "the section walk recorded group 9201 at the clamped key";
    EXPECT_EQ(rec->delimiter, 610);
}

// One chain level fewer: NoT's two paths fit the key, so the two definitions are two records.
TEST(LoaderDisposition, W2SectionPathsAboveTheClampKeepTwoRecordsXml) {
    int const depth = static_cast<int>(fixpp::dict::kMaxGroupContextDepth) - 1;
    auto const tv = load_table<fixpp::dict::XmlLoader>(w2_clamped_paths_xml(depth, "T620"));
    ASSERT_TRUE(tv.has_value());
    auto const under_a = w2_chain_path(depth, 720);
    auto const under_b = w2_chain_path(depth, 721);
    auto const* a = section_record_at(*tv, under_a, 600);
    auto const* b = section_record_at(*tv, under_b, 600);
    ASSERT_NE(a, nullptr) << "no section record for NoT under NoA";
    ASSERT_NE(b, nullptr) << "no section record for NoT under NoB";
    EXPECT_EQ(a->delimiter, 610);
    EXPECT_EQ(b->delimiter, 620);
}

TEST(LoaderDisposition, W2SectionPathsAboveTheClampKeepTwoRecordsOrchestra) {
    int const depth = static_cast<int>(fixpp::dict::kMaxGroupContextDepth) - 1;
    auto const tv =
        load_table<fixpp::dict::OrchestraLoader>(w2_clamped_paths_orchestra(depth, "620"));
    ASSERT_TRUE(tv.has_value());
    auto const under_a = w2_chain_path(depth, 720);
    auto const under_b = w2_chain_path(depth, 721);
    auto const* a = section_record_at(*tv, under_a, 603);
    auto const* b = section_record_at(*tv, under_b, 603);
    ASSERT_NE(a, nullptr) << "no section record for group 9201";
    ASSERT_NE(b, nullptr) << "no section record for group 9202";
    EXPECT_EQ(a->delimiter, 610);
    EXPECT_EQ(b->delimiter, 620);
}
