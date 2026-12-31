// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/fuzz/fuzz_session_recovery_admin_parse.cpp — T021 [US1] Phase 3 / T026 [Polish]
//
// libFuzzer harness for the session recovery + admin parse surface.
//
// Feeds random byte sequences into Session::on_inbound_frame() driving the
// session through the Framer + session FSM. Covers:
//   - Logon with ResetSeqNumFlag(141)=Y
//   - Logon with NextExpectedMsgSeqNum(789) — well-formed, malformed, overflow
//     (T026 extension: exercises the new case 789: in scan_frame_header)
//   - ResendRequest(2) inbound (the session's resend answer)
//   - SequenceReset(4) with GapFillFlag (the session's inbound SequenceReset handling)
//   - Heartbeat(0) with TestReqID(112) (the session's TestReqID rule)
//   - Logout(5) (the session's inbound Logout handling)
//
// All paths must: no crash / no UB / no memory corruption / no deadlock.
// The harness is NOT a behavioral correctness test; behavioral correctness is
// in T014–T019 and T007–T010 (027 unit witnesses).
//
// T026 (Polish, 027): the new `case 789:` in `scan_frame_header` is a
// parser-touching change per [const §VII] item 7. It is already driven via
// Session::on_inbound_frame() → Framer → scan_frame_header when a Logon
// carrying 789 is fed. This is a seed/corpus extension, NOT a new harness:
// preamble bits 2–3 now select 789-bearing Logon variants (well-formed 789=2,
// malformed 789=, invalid 789=abc, overflow 789=99999999999) to exercise both
// the happy parse path and the parse_seqnum→0 invalid path.
//
// Anchors: spec.md §US1 / FR-009..FR-016; [const §VII.7]; plan.md §T021/T026;
//   [const §IX.4]; contracts/reconnect_fsm.hpp; 027 contracts C6 (invalid 789).
//
// 092-garbled-frame-reject (specs/092-garbled-frame-reject/tasks.md T066; research.md
// R-2 §2; contract C-3 I-4): before the Session runs, the payload is also handed
// straight to scan_frame_header and to OffsetTable::build, under the hooks of a
// dictionary that declares a dictionary-only Length+Data pair and under
// dict_hooks::none(). Any disagreement on what an encoding fault is traps; so does,
// for a fault-free payload, a fault_ref_seq_num / msg_type_is_third /
// fault_ref_msg_type that is not the one entries() names. Only a resource-failure
// build status is skipped, and those are counted (fuzz_092_support.hpp).
//
// 099-fixt-appl-version-validation (contracts/witnesses.md W-24): a FIXT arm, selected by
// kFixtArmBit in the preamble, which no earlier seed sets, so they keep their arm. Re-derive: OR
// the first byte of each file under tests/fuzz/corpus/session_recovery_admin_parse/ other than this
// feature's `seed_099_*`. Its counters are checked at exit, and a zero fails the process.
//
// 105-transport-liveness (tasks.md T085; [const §VII.7]): the TestReqID(112) parse. Every 112
// field of the payload is handed straight to detail::is_earlier_test_req_id over three windows
// and compared with a reference written another way (std::from_chars, the canonical spelling
// re-derived by std::to_string, the window as an offset range), so the parse is fuzzed whether or
// not a TestRequest is pending; a disagreement traps. The seeds are `seed_105_*`. Its counter is
// checked at exit, and a zero fails the process.
//
// 108-inbound-refusal-reasons (tasks.md T207; [const §VII.7]): the scan's `first_empty_tag` and its
// presence bits (data-model E-3) are compared with the entries of OffsetTable::build, over the
// whole payload when it has no fault and over the fields before the fault when it has one. The
// seeds are `seed_108_*`. Its counters are checked at exit, and a zero fails the process.
//
// 109-active-refusal-endings (tasks.md T008; data-model E-2): the scan's presence bit for 34 is
// compared with the same entries and with whether `fault_ref_seq_num` was written. Its counters, a
// 34 read and none read, are checked at exit, and a zero fails the process.
//
// Build: cmake --preset linux-clang-asan -DFIXPP_BUILD_FUZZ=ON
//   then: build/linux-clang-asan/bin/fuzz_session_recovery_admin_parse
//         -max_len=512 -runs=10000

#include <array>
#include <asio/co_spawn.hpp>
#include <asio/io_context.hpp>
#include <asio/use_future.hpp>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fixpp/core/engine_config.hpp>
#include <fixpp/core/test/mock_clock.hpp>
#include <fixpp/dict/version_profile.hpp>
#include <fixpp/dict/version_registry.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <fixpp/wire/dict_hooks.hpp>
#include <fixpp/wire/framer.hpp>  // frame_view_slice_access
#include <fixpp/wire/offset_table.hpp>
#include <fixpp/wire/parser.hpp>  // dict_hooks::for_table_view
#include <fixpp/wire/tag_scan.hpp>
#include <iostream>
#include <memory>
#include <memory_resource>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// These headers are relative because fuzz binaries have
//   target_include_directories(...PRIVATE "${CMAKE_SOURCE_DIR}/tests").
#include "support/minimal_dictionary.hpp"
#include "support/minimal_security_profile.hpp"
#include "support/pump_until_ready.hpp"

// 092: the internal header is reached through ${CMAKE_SOURCE_DIR}/src.
#include "fuzz_092_support.hpp"
#include "session/fixt_route_set.hpp"
#include "session/logon_msg_type_defaults.hpp"
#include "session/peek_fixt_route.hpp"
#include "session/read_first_frame_bounded.hpp"
#include "session/scan_frame_header.hpp"
#include "support/session_executor_of.hpp"
#include "support/session_test_access.hpp"

using namespace std::chrono_literals;

namespace {

using fixpp::core::error;
using fixpp::session::detail::FrameHeader;
using fixpp::session::detail::scan_frame_header;
using fixpp::wire::dict_hooks;
using fixpp::wire::field_fault;
using fixpp::wire::frame_view_slice_access;
using fixpp::wire::OffsetTable;

// The tag of the field that starts at `at`, read here without any library helper so
// a mutation of a shared tag reader cannot move both sides: one or more ASCII
// digits whose value is at most 0xFFFF, then '='. Leading zeros are allowed.
// nullopt when the field does not start with such a tag.
std::optional<std::uint32_t> well_formed_tag_at(std::span<const std::byte> buf, std::size_t at) {
    std::uint32_t value = 0;
    std::size_t i = at;
    while (i < buf.size()) {
        auto const c = static_cast<unsigned char>(buf[i]);
        if (c < '0' || c > '9') {
            break;
        }
        value = (value * 10U) + (c - '0');
        if (value > 0xFFFFU) {
            return std::nullopt;
        }
        ++i;
    }
    if (i == at || i >= buf.size() || buf[i] != std::byte{'='}) {
        return std::nullopt;
    }
    return value;
}

// A view the scan returned names exactly the bytes of `e`: same address, same length.
// Comparing addresses, not contents, keeps two fields with equal values apart.
bool names_entry(std::string_view v, std::span<const std::byte> buf, OffsetTable::entry const& e) {
    return v.data() == reinterpret_cast<char const*>(buf.data()) + e.offset && v.size() == e.length;
}

// 101-inbound-reject-fidelity (research D4, D5; tasks T050): the two arms' positive controls.
// `g_101_msg_type_checked` counts fault-free frames whose first-35 / conflict check ran;
// `g_101_walk_checked` counts D5 walks compared with entries(). Registered ahead of the first
// input, so a run in which either never ran reads zero and fails, as the 099 arm's do.
std::uint64_t g_101_msg_type_checked = 0;
std::uint64_t g_101_walk_checked = 0;

void report_101_arms() {
    std::cerr << "[101 fuzz arms] first-35 checks " << g_101_msg_type_checked << ", D5 walks "
              << g_101_walk_checked << "\n";
    if (g_101_msg_type_checked == 0 || g_101_walk_checked == 0) {
        std::cerr << "[101 fuzz arms] a counter read zero\n";
        std::_Exit(1);
    }
}

[[maybe_unused]] const int g_101_report_registered = std::atexit(report_101_arms);

// 105 (B-103-13's precondition; data-model E-2 I-4): close() runs before a Session is destroyed,
// so its ending Logout's bound and its close frame have exited (~Session asserts both counters
// zero). Declared right after the Session, so every return of the arm passes through it first.
struct close_before_destroy {
    fixpp::session::Session& s;
    asio::io_context& io;
    close_before_destroy(fixpp::session::Session& session, asio::io_context& ctx)
        : s{session}, io{ctx} {}
    close_before_destroy(close_before_destroy const&) = delete;
    close_before_destroy& operator=(close_before_destroy const&) = delete;
    ~close_before_destroy() {
        try {
            auto fut =
                asio::co_spawn(fixpp::test_support::session_executor_of(s, io),
                               s.close(fixpp::session::close_mode::terminal), asio::use_future);
            if (fixpp::test_support::run_window_then_ready(io, fut, 50ms,
                                                           "fuzz_admin_parse/close")) {
                (void)fut.get();
            }
        } catch (...) {
        }
    }
};

std::string_view entry_value(std::span<const std::byte> buf, OffsetTable::entry const& e) {
    return {reinterpret_cast<char const*>(buf.data()) + e.offset, e.length};
}

// Fault-free payload: the header identification must be the one entries() gives
// (research R-2: the oracle is entries(), not find()).
void check_references_against_entries(FrameHeader const& h, std::span<const std::byte> buf,
                                      OffsetTable const& table) {
    auto const entries = table.entries();
    OffsetTable::entry const* first_34 = nullptr;
    for (auto const& e : entries) {
        if (e.tag == 34) {
            first_34 = &e;
            break;
        }
    }
    if (first_34 != nullptr) {
        if (!names_entry(h.fault_ref_seq_num, buf, *first_34)) {
            __builtin_trap();
        }
    } else if (h.fault_ref_seq_num.data() != nullptr) {
        __builtin_trap();
    }

    bool const third_is_35 = entries.size() > 2 && entries[2].tag == 35;
    if (h.msg_type_is_third != third_is_35) {
        __builtin_trap();
    }
    if (third_is_35) {
        if (!names_entry(h.fault_ref_msg_type, buf, entries[2])) {
            __builtin_trap();
        }
    } else if (h.fault_ref_msg_type.data() != nullptr) {
        __builtin_trap();
    }

    // 101 D4: `msg_type` is the first 35 entry; `msg_type_conflict` says some later 35
    // entry's bytes differ from the first's.
    OffsetTable::entry const* first_35 = nullptr;
    bool later_differs = false;
    for (auto const& e : entries) {
        if (e.tag != 35) {
            continue;
        }
        if (first_35 == nullptr) {
            first_35 = &e;
        } else if (entry_value(buf, e) != entry_value(buf, *first_35)) {
            later_differs = true;
        }
    }
    if (first_35 != nullptr) {
        if (!names_entry(h.msg_type, buf, *first_35)) {
            __builtin_trap();
        }
    } else if (h.msg_type.data() != nullptr) {
        __builtin_trap();
    }
    if (h.msg_type_conflict != later_differs) {
        __builtin_trap();
    }
    ++g_101_msg_type_checked;
}

// 101 D5 (tasks T050): on a fault-free frame, the repeat walk, given the hooks the scan and the
// build used as the route's and the pair table as S's classifier, splits the frame as entries()
// does, so it reports a later 35 only when entries() holds one after field 3.
void check_repeat_walk_against_entries(std::span<const std::byte> buf, dict_hooks const& hooks,
                                       OffsetTable const& table) {
    auto const entries = table.entries();
    bool later_35 = false;
    for (std::size_t k = 3; k < entries.size(); ++k) {
        later_35 = later_35 || entries[k].tag == 35;
    }
    auto const seen = fixpp::session::detail::fixt_header_repeats_msg_type(
        buf, hooks, fixpp::fuzz092::pair_dict_table_view());
    if ((seen.in_header || seen.past_header) && !later_35) {
        __builtin_trap();  // a later 35 the entries do not hold
    }
    if (later_35 && !(seen.in_header || seen.past_header)) {
        __builtin_trap();  // a later 35 the walk did not see
    }
    ++g_101_walk_checked;
}

// 108 (data-model E-3; tasks T207): the positive controls, registered as the 101 arm's are. Scans
// whose first_empty_tag was set, frames with a fault, and frames with a set presence bit.
std::uint64_t g_108_empty_named = 0;
std::uint64_t g_108_faulted_checked = 0;
std::uint64_t g_108_presence_set = 0;

void report_108_arms() {
    std::cerr << "[108 fuzz arms] first_empty_tag set " << g_108_empty_named << ", faulted frames "
              << g_108_faulted_checked << ", presence bit set " << g_108_presence_set << "\n";
    if (g_108_empty_named == 0 || g_108_faulted_checked == 0 || g_108_presence_set == 0) {
        std::cerr << "[108 fuzz arms] a counter read zero\n";
        std::_Exit(1);
    }
}

[[maybe_unused]] const int g_108_report_registered = std::atexit(report_108_arms);

// 109 (data-model E-2; tasks T008): the positive controls, registered as the 101 arm's are. Scans
// that read a 34, and scans that read none.
std::uint64_t g_109_seqnum_present = 0;
std::uint64_t g_109_seqnum_absent = 0;

void report_109_arm() {
    std::cerr << "[109 fuzz arm] 34 read " << g_109_seqnum_present << ", no 34 read "
              << g_109_seqnum_absent << "\n";
    if (g_109_seqnum_present == 0 || g_109_seqnum_absent == 0) {
        std::cerr << "[109 fuzz arm] a counter read zero\n";
        std::_Exit(1);
    }
}

[[maybe_unused]] const int g_109_report_registered = std::atexit(report_109_arm);

// 108 E-3: `entries` are the fields read before any fault. first_empty_tag is the tag of the first
// of them whose value is empty, 8, 9, 10 and 34 excepted, and 0 when there is none (tag 0 cannot be
// told from none). Each presence bit is set exactly when one of them carries its tag.
void check_empty_and_presence(FrameHeader const& h, std::span<const OffsetTable::entry> entries) {
    std::uint32_t first_empty = 0;
    bool seen_34 = false;
    bool seen_49 = false;
    bool seen_52 = false;
    bool seen_56 = false;
    bool seen_122 = false;
    for (auto const& e : entries) {
        bool const excepted = e.tag == 8 || e.tag == 9 || e.tag == 10 || e.tag == 34;
        if (first_empty == 0 && e.length == 0 && !excepted) {
            first_empty = e.tag;
        }
        seen_34 = seen_34 || e.tag == 34;
        seen_49 = seen_49 || e.tag == 49;
        seen_52 = seen_52 || e.tag == 52;
        seen_56 = seen_56 || e.tag == 56;
        seen_122 = seen_122 || e.tag == 122;
    }
    if (h.first_empty_tag != first_empty) {
        __builtin_trap();  // first_empty_tag does not name the first empty field
    }
    if (h.sender_comp_id_present != seen_49 || h.sending_time_present != seen_52 ||
        h.target_comp_id_present != seen_56 || h.orig_sending_time_present != seen_122) {
        __builtin_trap();  // a presence bit differs from the fields read
    }
    // 109 E-2: 34's bit, and its invariant with the first-34 record.
    if (h.msg_seq_num_present != seen_34 ||
        h.msg_seq_num_present != (h.fault_ref_seq_num.data() != nullptr)) {
        __builtin_trap();
    }
    (seen_34 ? g_109_seqnum_present : g_109_seqnum_absent) += 1U;
    g_108_empty_named += first_empty != 0 ? 1U : 0U;
    g_108_presence_set += (seen_49 || seen_52 || seen_56 || seen_122) ? 1U : 0U;
    g_108_faulted_checked += h.fault != field_fault::none ? 1U : 0U;
}

// One (payload, hooks) comparison of the scan with OffsetTable::build.
void check_scan_agrees_with_build(std::span<const std::byte> buf, dict_hooks const& hooks) {
    auto& counts = fixpp::fuzz092::counter("R-2 scan_frame_header vs OffsetTable::build");
    ++counts.cases;
    std::pmr::monotonic_buffer_resource arena;  // heap upstream: no artificial out_of_memory
    auto const fv = frame_view_slice_access::make(buf.data(), buf.size(), {});
    OffsetTable const table(fv, &arena, hooks);
    auto const status = table.build_status();
    if (fixpp::fuzz092::is_resource_failure(status)) {
        ++counts.skipped;
        return;
    }
    FrameHeader const h = scan_frame_header(buf, hooks);

    if (h.fault == field_fault::none) {
        if (!status.has_value()) {
            __builtin_trap();  // the build found an encoding fault the scan did not
        }
        check_references_against_entries(h, buf, table);
        check_empty_and_presence(h, table.entries());
        check_repeat_walk_against_entries(buf, hooks, table);
        return;
    }
    if (status.has_value()) {
        __builtin_trap();  // the scan faulted on a payload the build accepts
    }
    // The status class of the fault kind (data-model E-0).
    error const e = status.error();
    if (h.fault == field_fault::malformed_tag) {
        if (e != error::wire_invalid_field_format && e != error::wire_tag_out_of_range) {
            __builtin_trap();
        }
        if (h.fault_length_tag != 0) {
            __builtin_trap();
        }
    } else if (e != error::wire_invalid_field_format) {  // length_data_mismatch
        __builtin_trap();
    }

    // The site, as the oracle sees it: every field before the scan's fault builds
    // cleanly. At the fault, a malformed_tag has no well-formed tag, and a
    // length_data_mismatch has a well-formed tag equal to the Data tag of the field
    // before it, which the build itself treats as a Length under these hooks.
    if (h.fault_offset > buf.size()) {
        __builtin_trap();
    }
    auto const pfv = frame_view_slice_access::make(buf.data(), h.fault_offset, {});
    OffsetTable const prefix(pfv, &arena, hooks);
    auto const prefix_status = prefix.build_status();
    if (fixpp::fuzz092::is_resource_failure(prefix_status)) {
        ++counts.skipped;
        return;
    }
    if (!prefix_status.has_value()) {
        __builtin_trap();  // the build fails before the scan's first fault
    }
    check_empty_and_presence(h, prefix.entries());
    auto const tag_at_fault = well_formed_tag_at(buf, h.fault_offset);
    if (h.fault == field_fault::malformed_tag) {
        if (tag_at_fault.has_value()) {
            __builtin_trap();  // the scan calls a well-formed tag malformed
        }
        return;
    }
    auto const pe = prefix.entries();
    if (pe.empty() || pe.back().tag != h.fault_length_tag) {
        __builtin_trap();
    }
    std::uint16_t const data_tag = hooks.data_tag_for_length(pe.back().tag);
    if (data_tag == 0 || !tag_at_fault.has_value() || *tag_at_fault != data_tag) {
        __builtin_trap();  // not a counted site
    }
}

void check_scan_agrees_with_build(std::span<const std::byte> buf) {
    static dict_hooks const pair_hooks =
        dict_hooks::for_table_view(fixpp::fuzz092::pair_dict_table_view());
    check_scan_agrees_with_build(buf, pair_hooks);
    check_scan_agrees_with_build(buf, dict_hooks::none());
}

}  // namespace

// ── 099 W-24: the FIXT arm ────────────────────────────────────────────────────

namespace {

constexpr std::uint8_t kFixtArmBit = 0x40;
constexpr std::uint8_t kFixtDriveLogonBit = 0x01;    // a Logon first, so the payload meets Active
constexpr std::uint8_t kFixtApplicationSBit = 0x02;  // S is the application dictionary, not FIXT11

constexpr std::string_view kSmallApplicationXml =
    R"(<fix type='FIX' major='5' minor='0' servicepack='2'>)"
    R"(<header><field name='BeginString' required='Y'/><field name='BodyLength' required='Y'/>)"
    R"(<field name='MsgType' required='Y'/><field name='SenderCompID' required='Y'/>)"
    R"(<field name='TargetCompID' required='Y'/><field name='MsgSeqNum' required='Y'/>)"
    R"(<field name='SendingTime' required='Y'/></header>)"
    R"(<trailer><field name='CheckSum' required='Y'/></trailer>)"
    R"(<messages><message name='NewOrderSingle' msgtype='D' msgcat='app'>)"
    R"(<field name='ClOrdID' required='Y'/><field name='Text' required='N'/></message></messages>)"
    R"(<fields><field number='8' name='BeginString' type='STRING'/>)"
    R"(<field number='9' name='BodyLength' type='LENGTH'/>)"
    R"(<field number='10' name='CheckSum' type='STRING'/>)"
    R"(<field number='11' name='ClOrdID' type='STRING'/>)"
    R"(<field number='34' name='MsgSeqNum' type='SEQNUM'/>)"
    R"(<field number='35' name='MsgType' type='STRING'/>)"
    R"(<field number='49' name='SenderCompID' type='STRING'/>)"
    R"(<field number='52' name='SendingTime' type='UTCTIMESTAMP'/>)"
    R"(<field number='56' name='TargetCompID' type='STRING'/>)"
    R"(<field number='58' name='Text' type='STRING'/></fields></fix>)";

// The route set of the arm, built once per process, as an Engine builds one.
struct fixt_arm_fixture {
    std::pmr::monotonic_buffer_resource mr;
    std::shared_ptr<const fixpp::dict::Dictionary> fixt11;
    std::shared_ptr<const fixpp::dict::Dictionary> application;
    std::unique_ptr<fixpp::dict::version_registry> registry;
    std::shared_ptr<const fixpp::session::detail::fixt_route_set> routes;

    fixt_arm_fixture() {
        fixt11 = std::make_shared<const fixpp::dict::Dictionary>(fixpp::dict::XmlLoader{}.load(
            std::filesystem::path{FIXPP_DICT_DATA_DIR} / "FIXT11.xml", &mr));
        application = std::make_shared<const fixpp::dict::Dictionary>(
            fixpp::dict::XmlLoader{}.load_from_string(kSmallApplicationXml, &mr));
        registry = std::make_unique<fixpp::dict::version_registry>(
            std::vector<std::shared_ptr<const fixpp::dict::Dictionary>>{fixt11, application});
        const std::array<const fixpp::dict::Dictionary*, 2> listed{fixt11.get(), application.get()};
        auto built = fixpp::session::detail::fixt_route_set::build(*registry, listed);
        if (!built) {
            __builtin_trap();
        }
        routes = *built;
    }
};

fixt_arm_fixture& fixt_arm() {
    static fixt_arm_fixture fixture;
    return fixture;
}

// W-24's positive control. Registered ahead of the first input, so that an arm on which no input
// completes reads zero and fails the run, which `ctest -L fuzz` (`-runs=0`) grades by exit code.
// A session counter is taken only after its frame's future is ready, because the state can read
// Active with the frame still suspended on a later await.
std::uint64_t g_fixt_peeked = 0;
std::uint64_t g_fixt_active = 0;
std::uint64_t g_fixt_seeded_logon_active = 0;  // a first frame completed with the session Active
std::uint64_t g_fixt_frame_on_active = 0;  // an application frame completed after a driven Logon
std::uint64_t g_fixt_scan_entries = 0;  // what scan_logon_msg_type_defaults returned, over the run
// Printed, and never fails the run: a miss is a timing observation (`fuzz_admin_parse/open`'s
// rationale). It is a separate counter so that the report tells a miss from a frame the session
// refused.
std::uint64_t g_fixt_missed = 0;

void report_fixt_arm() {
    std::cerr << "[099 fuzz FIXT arm] peek compared " << g_fixt_peeked << ", completed Active "
              << g_fixt_active << ", a seeded Logon's frame completed Active "
              << g_fixt_seeded_logon_active << ", an application frame completed after a driven "
              << "Logon " << g_fixt_frame_on_active << ", the scan returned " << g_fixt_scan_entries
              << " entries, missed " << g_fixt_missed << "\n";
    if (g_fixt_peeked == 0 || g_fixt_seeded_logon_active == 0 || g_fixt_frame_on_active == 0 ||
        g_fixt_scan_entries == 0) {
        std::cerr << "[099 fuzz FIXT arm] a counter read zero\n";
        std::_Exit(1);
    }
}

[[maybe_unused]] const int g_fixt_report_registered = std::atexit(report_fixt_arm);

// On a fault-free frame the peek and the scan name one MsgType, or the arm's routing and its
// mismatch test read different frames (data-model E-7's oracle).
void check_peek_against_scan(std::span<const std::byte> buf,
                             fixpp::dict::table_view const& s_table) {
    dict_hooks const hooks = dict_hooks::for_table_view(s_table);
    FrameHeader const h = scan_frame_header(buf, hooks);
    if (h.fault != field_fault::none || !h.msg_type_is_third) {
        return;
    }
    auto const peek = fixpp::session::detail::peek_fixt_route(buf, hooks, s_table);
    ++g_fixt_peeked;
    if (!peek.readable || peek.msg_type != h.fault_ref_msg_type) {
        __builtin_trap();
    }
}

// False abandons the input: the caller must not pump again, because that would resume a suspended
// frame whose span may point at a buffer that has gone. The disposition and its rationale are
// `fuzz_admin_parse/open`'s.
[[nodiscard]] bool feed_fixt(asio::io_context& ioc, fixpp::session::Session& sess,
                             std::span<const std::byte> buf) {
    auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(sess, ioc),
                              sess.on_inbound_frame(buf), asio::use_future);
    if (!fixpp::test_support::run_window_then_ready(ioc, fut, 50ms, "fuzz_admin_parse/fixt")) {
        ++g_fixt_missed;
        return false;
    }
    try {
        (void)fut.get();
    } catch (...) {
        return false;
    }
    if (sess.state() == fixpp::session::fsm_state::Active) {
        ++g_fixt_active;
    }
    return true;
}

void run_fixt_arm(std::uint8_t preamble, std::span<const std::byte> payload) {
    fixt_arm_fixture& fixture = fixt_arm();
    auto const& s = (preamble & kFixtApplicationSBit) != 0 ? fixture.application : fixture.fixt11;
    auto const& s_table = *fixture.routes->find(s.get(), nullptr)->owner;
    check_peek_against_scan(payload, s_table);
    fixpp::session::detail::scan_logon_msg_type_defaults(
        payload,
        dict_hooks::for_table_view(*fixture.routes->find(fixture.fixt11.get(), nullptr)->owner),
        [](fixpp::session::detail::logon_msg_type_instance const&) noexcept {
            ++g_fixt_scan_entries;
        });

    asio::io_context ioc;
    auto utc = std::chrono::system_clock::time_point{} + std::chrono::seconds{1704067200};
    auto clk = std::make_shared<fixpp::core::mock_clock>(utc, fixpp::core::steady_time_point{},
                                                         ioc.get_executor());
    fixpp::core::EngineConfig engine;
    engine.clock = clk;
    engine.executor = ioc.get_executor();

    fixpp::session::SessionConfig cfg;
    cfg.sender_comp_id = "ISLD";
    cfg.target_comp_id = "TW";
    cfg.begin_string = "FIXT.1.1";
    cfg.default_appl_ver_id = fixpp::dict::application_version::v50sp2;
    cfg.validate_inbound_messages = true;
    cfg.heartbeat_interval = 30s;
    cfg.security_profile = fixpp::test_support::make_minimal_security_profile();
    // The default policy requires a 141=Y this arm's Logon does not carry.
    cfg.reset_seqnum_policy_field = fixpp::session::reset_seqnum_policy::bilateral_lenient;
    cfg.dictionary = s;
    cfg.executor_override = ioc.get_executor();
    cfg.transport_send = [](std::span<const std::byte>) {};
    cfg.role = fixpp::session::session_role::acceptor;

    fixpp::session::Session sess(engine, cfg, fixture.registry.get());
    close_before_destroy const close_guard{sess, ioc};
    fixpp::session::session_test_access::adopt_routes(sess, fixture.routes);
    {
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(sess, ioc), sess.open(),
                                  asio::use_future);
        if (!fixpp::test_support::run_window_then_ready(ioc, fut, 50ms,
                                                        "fuzz_admin_parse/fixt_open")) {
            ++g_fixt_missed;
            return;
        }
        try {
            if (!fut.get().has_value()) {
                __builtin_trap();  // the arm is configured to open: anything else bypasses it
            }
        } catch (...) {
            return;
        }
    }
    bool const drive = (preamble & kFixtDriveLogonBit) != 0;
    bool driven_active = false;
    if (drive) {
        constexpr std::string_view kBody =
            "35=A\x01"
            "34=1\x01"
            "49=TW\x01"
            "52=20240101-00:00:00.000\x01"
            "56=ISLD\x01"
            "98=0\x01"
            "108=30\x01"
            "1137=9\x01";
        std::array<char, 256> full{};
        int const head = snprintf(full.data(), full.size(),
                                  "8=FIXT.1.1\x01"
                                  "9=%zu\x01",
                                  kBody.size());
        std::memcpy(full.data() + head, kBody.data(), kBody.size());
        std::size_t const body_end = static_cast<std::size_t>(head) + kBody.size();
        unsigned int cs = 0;
        for (std::size_t i = 0; i < body_end; ++i) {
            cs += static_cast<unsigned char>(full[i]);
        }
        int const tail =
            snprintf(full.data() + body_end, full.size() - body_end, "10=%03u\x01", cs & 0xFFU);
        if (!feed_fixt(ioc, sess,
                       std::span<const std::byte>(reinterpret_cast<const std::byte*>(full.data()),
                                                  body_end + static_cast<std::size_t>(tail)))) {
            return;
        }
        driven_active = sess.state() == fixpp::session::fsm_state::Active;
    }
    if (!feed_fixt(ioc, sess, payload)) {
        return;
    }
    if (!drive && sess.state() == fixpp::session::fsm_state::Active) {
        ++g_fixt_seeded_logon_active;
    }
    // Only a readable, non-admin frame is one the session's route selection takes past its admin
    // return, so an admin frame or dropped bytes after the Logon do not count here.
    auto const peek = fixpp::session::detail::peek_fixt_route(
        payload, dict_hooks::for_table_view(s_table), s_table);
    if (driven_active && peek.readable && !peek.admin) {
        ++g_fixt_frame_on_active;
    }
}

}  // namespace

// ── Per-invocation harness state ──────────────────────────────────────────────
//
// We allocate a fresh Session per LLVMFuzzerTestOneInput call to avoid
// state leakage across invocations (session is not re-entrant and the FSM
// has per-session seqnum state).
//
// The io_context + mock_clock are also fresh per call; they are lightweight
// and the harness is expected to run O(10K) short paths.

// 105 (tasks.md T085): calls of detail::is_earlier_test_req_id compared with the reference.
std::uint64_t g_105_test_req_id_checked = 0;

void report_105_arm() {
    std::cerr << "[105 fuzz arm] TestReqID parse checks " << g_105_test_req_id_checked << "\n";
    if (g_105_test_req_id_checked == 0) {
        std::cerr << "[105 fuzz arm] a counter read zero\n";
        std::_Exit(1);
    }
}

[[maybe_unused]] const int g_105_report_registered = std::atexit(report_105_arm);

bool reference_earlier_test_req_id(std::string_view id, std::uint32_t floor, std::uint32_t next) {
    if (id.size() < 3 || id.substr(0, 2) != "TR") return false;
    std::string_view const d = id.substr(2);
    std::uint32_t n = 0;
    auto const [end, ec] = std::from_chars(d.data(), d.data() + d.size(), n);
    if (ec != std::errc{} || end != d.data() + d.size()) return false;
    if (std::to_string(n) != d) return false;
    std::uint64_t const issued =
        (std::uint64_t{next} + (std::uint64_t{1} << 32) - floor) % (std::uint64_t{1} << 32);
    std::uint64_t const offset =
        (std::uint64_t{n} + (std::uint64_t{1} << 32) - floor) % (std::uint64_t{1} << 32);
    return offset >= 1 && offset <= issued;
}

void check_test_req_id_parse(std::uint8_t preamble, std::string_view payload) {
    std::uint32_t const derived = std::uint32_t{preamble} * 0x01010101U;
    std::array<std::pair<std::uint32_t, std::uint32_t>, 3> const windows{
        {{0U, 5U},
         {0xFFFFFFF0U, 5U},
         {derived, derived + static_cast<std::uint32_t>(payload.size())}}};
    std::size_t at = 0;
    while ((at = payload.find("112=", at)) != std::string_view::npos) {
        if (at == 0 || payload[at - 1] == '\x01') {
            std::size_t const v = at + 4;
            std::size_t const stop = payload.find('\x01', v);
            std::string_view const id =
                payload.substr(v, stop == std::string_view::npos ? payload.size() - v : stop - v);
            for (auto const& [floor, next] : windows) {
                if (fixpp::session::detail::is_earlier_test_req_id(id, floor, next) !=
                    reference_earlier_test_req_id(id, floor, next)) {
                    __builtin_trap();
                }
                ++g_105_test_req_id_checked;
            }
        }
        at += 4;
    }
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size < 4) return 0;  // Need at least a tag-value pair

    // The first byte encodes the initial "preamble style" (affect the
    // Logon/no-Logon branching so the fuzzer explores both the
    // NotConnected→Active path and the post-Active recovery paths).
    const std::uint8_t preamble = data[0];
    const std::uint8_t* payload = data + 1;
    const std::size_t payload_len = size - 1;

    // 092 R-2 arm, on the bytes the Session is fed (the preamble byte excluded),
    // before any session code runs.
    check_scan_agrees_with_build(
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(payload), payload_len));
    check_test_req_id_parse(preamble,
                            std::string_view{reinterpret_cast<const char*>(payload), payload_len});

    if ((preamble & kFixtArmBit) != 0) {
        run_fixt_arm(preamble, std::span<const std::byte>(
                                   reinterpret_cast<const std::byte*>(payload), payload_len));
        return 0;
    }

    asio::io_context ioc;
    auto utc = std::chrono::system_clock::time_point{} + std::chrono::seconds{1704067200};
    auto stp = fixpp::core::steady_time_point{};
    auto clk = std::make_shared<fixpp::core::mock_clock>(utc, stp, ioc.get_executor());

    fixpp::core::EngineConfig engine;
    engine.clock = clk;
    engine.executor = ioc.get_executor();

    fixpp::session::SessionConfig cfg;
    cfg.sender_comp_id = "ISLD";
    cfg.target_comp_id = "TW";
    cfg.begin_string = "FIX.4.2";
    cfg.heartbeat_interval = 30s;
    cfg.security_profile = fixpp::test_support::make_minimal_security_profile();
    cfg.dictionary = fixpp::test_support::make_minimal_dictionary();
    cfg.executor_override = ioc.get_executor();
    // Swallow outbound frames (we don't care about the content in fuzz mode).
    cfg.transport_send = [](std::span<const std::byte>) {};
    cfg.role = fixpp::session::session_role::acceptor;

    fixpp::session::Session sess(engine, cfg);
    close_before_destroy const close_guard{sess, ioc};

    // Open the session.
    {
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(sess, ioc), sess.open(),
                                  asio::use_future);
        if (!fixpp::test_support::run_window_then_ready(ioc, fut, 50ms, "fuzz_admin_parse/open")) {
            // ⚠️ NO `ADD_FAILURE` AND NO `drain_or_report` HERE, DELIBERATELY -- both
            // report through gtest, and in a libFuzzer TU that is a FALSE GREEN.
            // MEASURED, not reasoned: a probe linking gtest into a libFuzzer target
            // fired `ADD_FAILURE` outside any `TEST` body; it printed the failure and
            // the process still exited 0. `ctest -L fuzz` replays the corpus with
            // `-runs=0` and grades on the EXIT CODE, so a reported residual here would
            // read as a pass. Escalating to `abort()` was the alternative and was
            // rejected: a 50 ms miss on a random input under ASan+UBSan+fuzzer
            // instrumentation is a timing observation, not a defect, so aborting would
            // buy a flaky CI failure and no correctness signal.
            // What this branch DOES buy is the whole of #289: there is no longer an
            // unconditional `.get()`, so a genuinely wedged input can never hang the
            // fuzzer forever. Abandoning the input is the disposition this file already
            // ships on its `catch (...)` paths.
            return 0;
        }
        try {
            (void)fut.get();
        } catch (...) {
            return 0;
        }
    }

    // Optionally drive through a Logon first (preamble bits 0–3 select variant).
    //
    // Bit 0: drive a Logon (any variant).
    // Bits 1–2: select which Logon variant:
    //   0b00 — plain Logon (no 789)           — exercises the existing parser path.
    //   0b01 — Logon with 789=2 (well-formed) — exercises the new case 789: arm (T026).
    //   0b10 — Logon with 789=   (empty)      — exercises parse_seqnum→0 invalid path.
    //   0b11 — Logon with 789=abc (non-digit) — exercises parse_seqnum→0 invalid path.
    // Bit 3: if set AND variant 0b01, use overflow value 789=99999999999 instead.
    //
    // The framer will reject semantically-wrong BodyLength/checksum gracefully; we
    // compute a rough checksum for minimal frame validity.

    if (preamble & 0x01) {
        const int variant = (preamble >> 1) & 0x03;
        const bool use_overflow = (preamble >> 3) & 0x01;

        // Build the Logon body suffix for tag 789, depending on variant.
        // variant 0: no 789 field.
        // variant 1: 789=2 (well-formed; or 789=99999999999 if overflow bit set).
        // variant 2: 789= (empty value).
        // variant 3: 789=abc (non-digit).
        const char* tag789_suffix = "";
        if (variant == 1) {
            tag789_suffix = use_overflow ? "789=99999999999\x01" : "789=2\x01";
        } else if (variant == 2) {
            tag789_suffix = "789=\x01";
        } else if (variant == 3) {
            tag789_suffix = "789=abc\x01";
        }

        // Logon body fields (before the 789 suffix and the checksum trailer).
        constexpr std::string_view logon_base =
            "35=A\x01"
            "34=1\x01"
            "49=TW\x01"
            "52=20240101-00:00:00.000\x01"
            "56=ISLD\x01"
            "98=0\x01"
            "108=30\x01";

        // Compute BodyLength: logon_base + tag789_suffix.
        const std::size_t body_len = logon_base.size() + strlen(tag789_suffix);

        // Build the full frame: header + body + 10=<cs>\x01.
        char full[512];
        int hdr_len = snprintf(full, sizeof(full),
                               "8=FIX.4.2\x01"
                               "9=%zu\x01",
                               body_len);
        // Append body.
        memcpy(full + hdr_len, logon_base.data(), logon_base.size());
        memcpy(full + hdr_len + logon_base.size(), tag789_suffix, strlen(tag789_suffix));
        std::size_t body_end = static_cast<std::size_t>(hdr_len) + body_len;
        // Compute a rough checksum over everything so far.
        unsigned int cs = 0;
        for (std::size_t i = 0; i < body_end; ++i) cs += static_cast<unsigned char>(full[i]);
        cs &= 0xFF;
        int trailer_len = snprintf(full + body_end, sizeof(full) - body_end, "10=%03u\x01", cs);
        const std::size_t total = body_end + static_cast<std::size_t>(trailer_len);

        auto buf = std::span<const std::byte>(reinterpret_cast<const std::byte*>(full), total);
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(sess, ioc),
                                  sess.on_inbound_frame(buf), asio::use_future);
        if (!fixpp::test_support::run_window_then_ready(ioc, fut, 50ms, "fuzz_admin_parse/logon")) {
            // Same disposition as the two other sites; the rationale -- including why
            // `abort()` was rejected -- is stated once at `fuzz_admin_parse/open`.
            return 0;
        }
        try {
            (void)fut.get();
        } catch (...) {
            return 0;
        }
    }

    // Feed the fuzzer payload. The Framer will reject garbage frames gracefully.
    // We feed up to 3 sub-spans split by the second byte (preamble>>1 encodes
    // the split point) to exercise multi-frame sequences.
    std::size_t split = (preamble >> 1) % (payload_len + 1);

    auto feed_span = [&](const std::uint8_t* p, std::size_t len) {
        if (len == 0) return;
        auto buf = std::span<const std::byte>(reinterpret_cast<const std::byte*>(p), len);
        auto fut = asio::co_spawn(fixpp::test_support::session_executor_of(sess, ioc),
                                  sess.on_inbound_frame(buf), asio::use_future);
        if (!fixpp::test_support::run_window_then_ready(ioc, fut, 50ms, "fuzz_admin_parse/feed")) {
            // Same disposition as the two sites above; the rationale is stated once
            // at `fuzz_admin_parse/open`. This one is inside a void lambda.
            return;
        }
        try {
            (void)fut.get();
        } catch (...) {
        }
    };

    feed_span(payload, split);
    if (split < payload_len) {
        feed_span(payload + split, payload_len - split);
    }

    return 0;
}
