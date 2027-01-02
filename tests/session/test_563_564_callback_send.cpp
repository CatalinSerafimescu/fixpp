// SPDX-License-Identifier: AGPL-3.0-or-later
//
// tests/session/test_563_564_callback_send.cpp
//
// fixpp#563 and fixpp#564 (batch B41).
//
// Subject: a Session::send started from inside an Application callback, on the
// session's own executor. co_spawn's first step is a dispatch, so when the
// spawning thread is already running that executor the send's body begins
// inline, inside the callback.
//
// #563: send_impl peeks the outbound MsgSeqNum before toApp, stamps the frame
// with the peeked value, and advances the counter after toApp. A send that ran
// its own body inside toApp would peek the same value. What a send started
// inside each callback does is the table "What an application observes" of
// `.specify/563-564-callback-send.md` §2.1.
//
// #564: the session's debug guard, on a build without NDEBUG. Which nesting of
// one callback inside another it aborts is the table "Every nesting on one
// thread, against the checks" of `.specify/563-564-callback-send.md` §2.2. No
// cell depends on another: run each alone with --gtest_filter.
//
// Cells:
//   ToAppStartsSend           #563's shape. toApp for message ONE starts a send
//                             of message TWO. Asserts "deferred", and that the
//                             two frames carry consecutive MsgSeqNums in the
//                             order they are transmitted in, ONE first.
//   ToAppStartsSend_OnStrand  the same cell with a strand as the fixture's
//                             executor, over which the session's strand is a
//                             second one.
//   ToAppStartsSend_FileStore the same cell on a persistent FileStore, where
//                             a refused store() is session-fatal.
//   SequentialSends           control. The same two messages, the second
//                             started after the first completed.
//   SequentialSends_FileStore control for the FileStore cell.
//   ToAppStartsSend_NextSendIsRetained
//                             what follows that pair: a third message, sent on
//                             its own after both completed, must be transmitted
//                             and retained under its MsgSeqNum.
//   SequentialSends_NextSendIsRetained
//                             its control.
//   FromAppSendsReply         #564's acceptance shape. fromApp for an inbound
//                             35=D starts a send of a reply. Asserts "nested",
//                             on a build with asserts too: fromApp is not an
//                             outbound callback, so the send's toApp may run
//                             inside it.
//   OnLogonStartsSend, FromAdminStartsSend
//                             the same contract for a send started in onLogon
//                             (the peer's Logon acknowledges an initiator) and
//                             in fromAdmin (an inbound Heartbeat). Each asserts
//                             "nested".
//   ToAdminStartsSend         batch B41. The peer sends a TestRequest; toAdmin
//                             for the Heartbeat that answers it starts a send
//                             of an application message. The reply leaf reads
//                             the next outbound MsgSeqNum before toAdmin and
//                             advances the counter after it, so this is the
//                             toApp cell's shape with an admin frame as the
//                             outer one. Asserts "deferred", and that the
//                             Heartbeat is transmitted first.
//   TestRequestThenSend       its control: the same send started after the
//                             TestRequest was fully processed.
//   ToAdminStartsSend_AssignFirstSite
//                             batch B41. The peer sends an in-sequence 35=D with
//                             PossDupFlag(43)=Y and no OrigSendingTime(122); the
//                             session answers with a Reject and stays Active.
//                             That Reject's leaf advances the outbound counter
//                             BEFORE toAdmin, so the Reject owns its MsgSeqNum
//                             when toAdmin starts a send of an application
//                             message. The question is order: whether the two
//                             frames are transmitted, and offered to the store,
//                             in ascending MsgSeqNum order. Asserts "deferred",
//                             like ToAdminStartsSend.
//   ToAdminStartsSend_AssignFirstSite_Sequential
//                             its control: the same send started after the
//                             inbound frame was fully processed.
//   ToAdminStartsSend_AssignFirstSite_FileStore
//                             ToAdminStartsSend_AssignFirstSite on a persistent
//                             FileStore.
//   OverlappingSends          batch B41. No callback is involved: one handler
//                             on the session's executor starts send A and then
//                             send B without waiting for A, repeated over many
//                             pairs. This is the shape a send deferred out of a
//                             callback has while the frame that callback
//                             belongs to is still being stored. Asserts that
//                             wire order, MsgSeqNum order and start order
//                             agree, and that every frame is retained under its
//                             own number; prints how many pairs ran and how
//                             many did not keep the order.
//   OverlappingSends_FileStore
//                             the same on a persistent FileStore, whose store()
//                             suspends on a file-I/O pool. The fixture's pool
//                             has one thread.
//   FileStoreFixture_WorkEndingOnThePoolThread_DoesNotStopTheNextPump
//                             fixpp#602. Work on the fixture's io_context that
//                             ends on the file pool's thread, between two pumps,
//                             must not leave the next pump a stopped io_context.
//   FileStoreFixture_ReleaseBetweenTheWindowAndTheRetake_DoesNotStopTheNextPump
//                             fixpp#602. The same, for work that ends after
//                             run()'s window has returned and before run() takes
//                             the fixture's guard again.
//   FileStoreFixture_StopFromThePoolAfterTheRetake_DoesNotStopTheNextPump
//                             fixpp#602. The same, for a stop() from the file
//                             pool's running job that lands after run() has taken
//                             the fixture's guard again.
//   FileStoreFixture_SetupOpenBlockedPastTheWindow_IsWaitedFor,
//   FileStoreFixture_SetupLogonPastTheWindow_IsWaitedFor
//                             fixpp#602 / fixpp#640. The store's make() blocking
//                             the session's thread past the setup open()'s
//                             window, or a store job of the setup's peer Logon
//                             held up on the file pool past its window: the
//                             setup must wait past the window and reach Active.
//   FileStoreFixture_SetupPastTheExtension_StillReportsTheMiss,
//   FileStoreFixture_SetupWindowReturningEarly_StillReportsTheMiss
//                             the same wait must still report the miss when the
//                             job outlasts it, or when the window returned early
//                             on a stopped io_context.
//   FromAppSendsReply_NestedToAppThrows
//                             batch B41. fromApp starts a send whose toApp
//                             throws, which makes Session::send await a
//                             terminal close while fromApp is on the stack.
//   FromAppSendsReply_NestedToAppThrows_FileStore
//                             the same on a FileStore, where the session
//                             persists the inbound number after fromApp.
//   FromAppSendsReply_NestedToAppThrows_FromAppRejects
//                             the same, with fromApp returning an error after
//                             it started the send, which asks the session for a
//                             BusinessMessageReject.
//   FromAppStartsClose_Terminal
//                             batch B41; no send is involved. fromApp starts
//                             Session::close(terminal) with a co_spawn on the
//                             session's executor.
//   FromAppStartsClose_Graceful
//                             the same with close(graceful), whose Logout goes
//                             through toAdmin. No peer Logout is fed; the
//                             cell ends the close's wait for it by advancing
//                             the mock clock.
//   FromAppStartsClose_Terminal_FileStore
//                             the terminal cell on a FileStore, where the
//                             inbound arm persists its number after fromApp.
//   FromAdminStartsClose_Terminal
//                             fromAdmin for an inbound TestRequest starts
//                             close(terminal); the arm goes on to its Heartbeat
//                             reply after fromAdmin returns.
//   ToAppStartsClose_Graceful, ToAppStartsClose_Terminal,
//   ToAppStartsClose_Graceful_FileStore, ToAdminStartsClose_Graceful,
//   ToAdminStartsClose_Graceful_AssignFirstSite
//                             batch B41. An OUTBOUND callback starts
//                             Session::close: the toApp of an application
//                             send, the toAdmin of the Heartbeat that answers a
//                             TestRequest (callback before the counter
//                             advances), or the toAdmin of the PossDup Reject
//                             (counter advanced first). The close is started
//                             once.
//   each close cell above, also with _LiveWrite, _FileStore, _NoStore or two of
//   them after its name; ToAppStartsClose_Terminal_ResetOnDisconnect_*
//                             the arms of the close cells: the same cell on the
//                             live transport, on a FileStore, on a session with
//                             no store, and, for the terminal close started in
//                             toApp, with reset_on_disconnect set. What every
//                             arm asserts is the list "The arms every close
//                             cell has" of `.specify/563-564-callback-send.md`
//                             §3 and the cell's row of "Cells that must turn"
//                             there. Each arm's values are spelled out at its
//                             TEST.
//   ToAdminStartsClose_Terminal, ToAdminStartsClose_Terminal_AssignFirstSite
//                             batch B41. toAdmin starts close(terminal): the
//                             toAdmin of the Heartbeat that answers a
//                             TestRequest, or of the PossDup Reject. With the
//                             arms of the close cells.
//   ToAppStartsCloseThenSend_Terminal, ToAppStartsCloseThenSend_Graceful,
//   ToAppStartsSendThenClose_Graceful, LogoutToAdminStartsSend_GracefulClose,
//   FromAppStartsCloseThenSend_Graceful, LogoutToAdminStartsSend_PeerLogout
//                             batch B41. One callback starts a close and a
//                             send, in the order the name gives; or the toAdmin
//                             of a Logout starts a send, where the Logout is a
//                             graceful close's or the one that confirms a
//                             logout the peer started. With the arms of the
//                             close cells; the last one on the synchronous sink
//                             only. What each shape asserts is spelled out in
//                             run_close_and_send_in_one_callback.
//   FromAppStartsCloseBehindAnotherClose_Terminal,
//   FromAppStartsCloseBehindAnotherClose_Graceful
//                             batch B41. fromApp starts a close while a handler
//                             that starts another close of the same mode is
//                             already queued behind the frame's delivery, so
//                             the other close runs first. The graceful one with
//                             the arms of the close cells.
//   FromAppStartsClose_Terminal_TwoFramesInOneRead
//                             batch B41. Two application frames delivered by
//                             one coroutine with nothing between them; fromApp
//                             for the first starts a terminal close. On a
//                             MemoryStore and, with _FileStore, on a FileStore;
//                             each also with _LiveWrite.
//   CloseCancelledWhileItWaits_Terminal_EmitTerminal,
//   CloseCancelledWhileItWaits_Terminal_EmitTotal,
//   CloseCancelledWhileItWaits_Graceful_EmitTerminal,
//   CloseCancelledWhileItWaits_Graceful_EmitTotal
//                             batch B41. fromApp starts a close of the named
//                             mode by a co_spawn bound to a cancellation slot
//                             of the cell, and emits on that slot before it
//                             returns. With the arms of the close cells.
//   OnLogonStartsClose_<role>_<mode>, OnLogonStartsNoClose_<role>_FileStore,
//   OnLogoutOfGracefulCloseStartsClose_Terminal,
//   OnLogoutAfterUnsentEndingLogoutStartsClose_<mode>,
//   OnCreateStartsClose_<role>_<mode>
//                             batch B41. A close started in a lifecycle
//                             callback; <role> is Initiator or Acceptor, <mode>
//                             Terminal or Graceful. The onLogon cells set a
//                             heartbeat interval, feed the peer's Logon on the
//                             session's executor, run on a MemoryStore and,
//                             with _FileStore, on a FileStore, and read the
//                             liveness loop's sleep through a clock that counts
//                             the sleeps in flight; the NoClose cells are the
//                             positive control of that reading. The onLogout
//                             cells have the arms of the close cells. The
//                             onCreate cells run on each store kind. The
//                             onLogon and onCreate cells run on the synchronous
//                             sink only. What each callback's cells assert is
//                             spelled out in run_lifecycle_callback_starts_close.
//   ToAdminOfGracefulCloseStartsClose_Terminal,
//   ToAdminOfGracefulCloseStartsNoClose
//                             batch B41; `.specify/563-564-callback-send.md`
//                             §2.6 and §3, "§2.6's rows". The test body starts a
//                             graceful close; the toAdmin of its Logout starts
//                             a terminal one. The Logout is then cut: the
//                             session is Disconnected before the Logout takes
//                             its number, and the Logout is stored where there
//                             is a store and is not transmitted. The NoClose
//                             cells are the control: with no terminal close
//                             started there, the Logout is transmitted and the
//                             wait for the peer's Logout ends when the cell
//                             advances the mock clock. Both with the arms of
//                             the close cells; the suffixes of the Terminal
//                             cells name what an arm adds (a strand, a gate on
//                             the file executor, reset_on_logout,
//                             reset_on_disconnect, a store double, the next
//                             outbound number at its maximum).
//   ToAdminOfGracefulCloseStartsClose_Graceful,
//   FromAppStartsGracefulThenTerminalClose,
//   CutLogoutBehindAHeldStoreLock, CutLogoutOnAStoreThatHolds,
//   FrameAfterTheCutLogoutsStoreCall, ArrivalWhileTheCutLogoutIsStored,
//   LogoutsWriteHeldPastTheLogoutTimeout,
//   SendInItsStoreCallWhenTheLogoutIsCut, OnLogoutOfTheCutLogoutStarts
//                             the other cells of §2.6: its controls, what
//                             arrives and what the application starts once the
//                             cut is decided, and the bound of ruling R-9. Each
//                             runner's comment names its row of §3.
//   ToAppStartsSend_NoStore, ToAdminStartsSend_NoStore,
//   ToAdminStartsSend_AssignFirstSite_NoStore, OverlappingSends_NoStore
//                             batch B41. The callback-started and overlapping
//                             shapes on a session with no MessageStore
//                             (SessionConfig::store_factory left null), where
//                             store_then_emit goes straight to the transport.
//                             This fixture's capture is a synchronous function,
//                             so the write is not a suspension point here. The
//                             three cells that start a send in a callback
//                             assert "deferred" and consecutive MsgSeqNums in
//                             transmit order. (c) and (d) do not apply.
//   the same four with _LiveWrite
//                             the same with a live transport attached, whose
//                             async_write records the frame and then suspends
//                             once, so the send path goes through the write
//                             gate and yields there.
//   ToAppStartsSendOnAnotherSession
//                             two sessions on one io_context. toApp of session
//                             A starts a send on session B, on B's executor.
//                             Asserts that B's send is not deferred: the depth
//                             the send reads is B's own.
//   DeferredSendCancelled_Terminal, DeferredSendCancelled_Total,
//   DeferredSendCancelled_Terminal_ThrowIfCancelledOff
//                             toApp starts a send by a co_spawn whose completion
//                             token is bound to a cancellation slot the cell
//                             owns, and emits on that slot before it returns,
//                             while the send waits to start. Terminal: the send
//                             returns dispatch_aborted, consumes nothing and
//                             leaves the session Active. Total: the chain's
//                             filter drops the emission and the send completes;
//                             a control for the first. The third: the send is
//                             awaited from a coroutine that turned
//                             throw_if_cancelled off, so it is not refused
//                             before it starts.
//   StoreCompletingOutOfOrder_OverlappingSends,
//   StoreCompletingOutOfOrder_SendStartedInToApp
//                             a store that returns from its first store() call
//                             only after a later frame has been transmitted.
//                             The later frame goes out first. This is the
//                             consequence of a store that breaks the ordering
//                             requirement on MessageStore::store; it is not a
//                             wanted behaviour.
//   ToAppStartsSend_OverABufferItFrees
//                             toApp starts a detached send over a heap buffer
//                             and frees the buffer before it returns. The
//                             transmitted frame carries the payload. The memory
//                             checker is the witness that nothing read the
//                             freed buffer.
//   ToAppRunsTheIoContext_DirectExecutor_SendNestsAndThePollEnds
//                             builds with NDEBUG only. direct_executor over the
//                             bare io_context; toApp starts a send and then
//                             runs the io_context itself. That setup is outside
//                             the contract (the design note's §2.1, "When the
//                             post does not move the send out of the
//                             callback"), so this cell pins behaviour outside
//                             the contract: it is there only to fail when the
//                             deferred send defers again each time it resumes,
//                             which keeps the callback's loop from ending.
//   ToAppRunsTheIoContext_OverAStrand_SendIsDeferred
//                             the same callback on a session in the default
//                             mode, with a strand as the fixture's executor.
//                             The send still starts after toApp returned.
//   DISABLED_MemoryCheckerPositiveControl_UseAfterFree
//                             a control for a memory checker, not a measurement
//                             of fixpp: reads a heap block after deleting it.
//                             It runs only with --gtest_also_run_disabled_tests,
//                             and then only in a binary built with
//                             AddressSanitizer or with
//                             B41_RUN_UNDER_MEMORY_CHECKER=1 in the environment
//                             (for valgrind's memcheck on an uninstrumented
//                             binary); otherwise it is skipped. A checker that
//                             reports nothing for this cell cannot report a
//                             use-after-free for any other.
//
// Suite CallbackGuard: the debug guard of the callback sites (fixpp#564,
// `.specify/563-564-callback-send.md` §2.2), on builds with asserts only; under
// NDEBUG every cell of the suite skips. Death cells: each expects the process to
// abort at one named assertion and matches a piece of that assertion's text,
// spelled out in this file.
//   ASecondThreadsEntryDies, ASecondThreadsEntryDiesAfterANestedScopeEnded,
//   NestedEntryOnOneThreadPasses, ASecondThreadsEntryDiesWithNoDataRaceOnTheToken
//                             the owner token, entered through
//                             session_test_access::enter_callback_scope on a
//                             session that was never opened. The last one runs
//                             only in a ThreadSanitizer build.
//   AFrameFedFromToAppDies, AFrameFedFromToAdminDies, AFrameFedFromOnLogonDies
//                             a callback feeds the next expected application
//                             frame to on_inbound_frame, by a co_spawn that
//                             begins inline. Death at the parse-site assertion.
//   OnLogoutEnteredInsideToAppDies
//                             toApp feeds a frame whose MsgSeqNum(34) is 0,
//                             which disconnects the session with no parse and no
//                             emit. Death at the onLogout site's assertion.
//   ToAdminEnteredInsideToAppDies
//                             direct_executor over the bare io_context, with a
//                             heartbeat interval: toApp advances the mock clock
//                             and runs the io_context, so the liveness loop's
//                             Heartbeat begins inside toApp. Death at the
//                             assertion of the overload that calls toApp and
//                             toAdmin.
//   DeferredSendResumedInsideToAppDies
//                             direct_executor over the bare io_context: toApp
//                             starts a send and then runs the io_context, so
//                             the send resumes inside toApp. Death at the
//                             assertion of the deferred path.
//   WaitedCloseResumedInsideFromAppDies
//                             direct_executor over the bare io_context: fromApp
//                             starts a terminal close and then runs the
//                             io_context, so the close resumes inside fromApp.
//                             Death at the assertion of the close's wait.
//
// Running the callback-starts-close cells under a memory checker: this fixture
// keeps the Session on the test's stack for the whole cell, so no cell frees the
// Session while one of its arms is running or suspended. What a sanitizer can
// see here is a read or write of something close() itself released.
//
// Witness, in every cell that starts a send inside a callback: where the
// send's toApp ran. "nested": while the starting callback was on the stack.
// "deferred": after the cell's hook had seen its co_spawn return. "never ran".
// A cell requires one of the first two and fails on the other; "never ran" is
// reported as PATH NOT DRIVEN, because a pass of the sequence-number
// assertions would then say nothing about the send.
//
// Store: a volatile bounded MemoryStore, except in the cells named _FileStore,
// _NoStore or StoreCompletingOutOfOrder_.
// The interleaving of the two sends depends on where a send first suspends,
// and that is inside the store (MemoryStore::store starts with a post). A
// persistent store turns a refused store() into a session-fatal error.
// A store is also what assertion (c) reads.
//
// Not covered here: Engine::send from a callback. It hops to the engine's
// control strand before returning to the session's, and needs an Engine with a
// live transport; tests/session/test_563_564_engine_callback_send.cpp holds
// the cells that start it directly inside a callback (batch B41), and
// tests/session/test_application_engine_send.cpp the ones that post it.
//
// mock_clock: nothing here depends on elapsed time. HeartBtInt is 0, so no
// liveness loop runs, except in CallbackGuard.ToAdminEnteredInsideToAppDies,
// which sets an interval and advances the mock clock itself, and in the
// OnLogonStartsClose and OnLogonStartsNoClose cells, which set an interval so
// that a started liveness loop has a sleep in flight. Where a cell itself ends
// a graceful close's wait for the peer's Logout, it does so by advancing the
// mock clock (Fixture::end_logout_wait_when).

#include <gmock/gmock-matchers.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <asio/any_io_executor.hpp>
#include <asio/awaitable.hpp>
#include <asio/bind_cancellation_slot.hpp>
#include <asio/cancellation_signal.hpp>
#include <asio/cancellation_type.hpp>
#include <asio/co_spawn.hpp>
#include <asio/deferred.hpp>
#include <asio/detached.hpp>
#include <asio/io_context.hpp>
#include <asio/post.hpp>
#include <asio/strand.hpp>
#include <asio/this_coro.hpp>
#include <asio/thread_pool.hpp>
#include <asio/use_future.hpp>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fixpp/core/clock.hpp>
#include <fixpp/core/engine_config.hpp>
#include <fixpp/core/error.hpp>
#include <fixpp/core/fix_time.hpp>
#include <fixpp/core/test/mock_clock.hpp>
#include <fixpp/session/admin_messages.hpp>
#include <fixpp/session/application.hpp>
#include <fixpp/session/direction.hpp>
#include <fixpp/session/file_store.hpp>
#include <fixpp/session/file_store_factory.hpp>
#include <fixpp/session/memory_store.hpp>
#include <fixpp/session/memory_store_factory.hpp>
#include <fixpp/session/message_store.hpp>
#include <fixpp/session/message_store_factory.hpp>
#include <fixpp/session/retrieve_visitor.hpp>
#include <fixpp/session/seqnum.hpp>
#include <fixpp/session/session.hpp>
#include <fixpp/session/session_config.hpp>
#include <fixpp/session/session_fsm.hpp>
#include <fixpp/transport/endpoint.hpp>
#include <fixpp/transport/tls_transport.hpp>
#include <fixpp/transport/transport.hpp>
#include <fixpp/wire/parser.hpp>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "support/hooked_store.hpp"
#include "support/keep_running.hpp"
#include "support/minimal_dictionary.hpp"
#include "support/minimal_security_profile.hpp"
#include "support/pump_until_ready.hpp"
#include "support/seqnum_manager_test_access.hpp"
#include "support/session_test_access.hpp"
#include "support/temp_dir.hpp"

using namespace std::chrono_literals;
using fixpp::core::error;
using fixpp::core::expected_t;
using fixpp::wire::access_mode;
using fixpp::wire::MessageView;

// Two test seams of src/session/file_store.cpp, for FileStoreSeams below. Their
// declarations in file_store.hpp are behind FIXPP_TEST_HOOKS, which this target is not
// built with; the definitions are compiled in every build.
#ifndef FIXPP_TEST_HOOKS
namespace fixpp::session {
void install_store_offload_probe(void (*probe)(std::thread::id) noexcept) noexcept;
void install_store_offload_exit_probe(void (*probe)(std::thread::id) noexcept) noexcept;
}  // namespace fixpp::session
#endif

namespace fixpp::session::test {

// printf stays: std::println needs <print>, which libstdc++ 13 (the linux-gcc-release
// toolchain) does not ship.
// NOLINTBEGIN(modernize-use-std-print)

namespace {

constexpr std::string_view kSender = "ISLD";
constexpr std::string_view kTarget = "TW";
constexpr std::string_view kBegin = "FIX.4.2";
constexpr std::string_view kStamp52 = "20240101-00:00:00.000";

constexpr std::string_view kIdOne = "B28-ONE";
constexpr std::string_view kIdTwo = "B28-TWO";
constexpr std::string_view kPayloadOne =
    "35=D\x01"
    "11=B28-ONE\x01"
    "55=AAA\x01";
constexpr std::string_view kPayloadTwo =
    "35=D\x01"
    "11=B28-TWO\x01"
    "55=BBB\x01";
constexpr std::string_view kIdThree = "B28-THREE";
constexpr std::string_view kPayloadThree =
    "35=D\x01"
    "11=B28-THREE\x01"
    "55=CCC\x01";

std::vector<std::byte> bytes_of(std::string_view s) {
    std::vector<std::byte> v;
    v.reserve(s.size());
    for (char c : s) v.push_back(static_cast<std::byte>(c));
    return v;
}

std::string text_of(std::span<const std::byte> b) {
    return {reinterpret_cast<const char*>(b.data()), b.size()};
}

// An inbound frame from the peer: MsgType, 34, 49, 52, 56, then `rest`. `peer` is its CompID.
std::vector<std::byte> peer_frame(std::string_view msg_type, std::uint32_t seq,
                                  std::string_view rest, std::string_view peer = kTarget) {
    std::string body = "35=" + std::string(msg_type) + "\x01";
    body += "34=" + std::to_string(seq) + "\x01";
    body += "49=" + std::string(peer) + "\x01";
    body += "52=" + std::string(kStamp52) + "\x01";
    body += "56=" + std::string(kSender) + "\x01";
    body += rest;
    std::string full = "8=" + std::string(kBegin) + "\x01";
    full += "9=" + std::to_string(body.size()) + "\x01";
    full += body;
    unsigned int cs = 0;
    for (unsigned char c : full) cs += c;
    char csbuf[8];
    std::snprintf(csbuf, sizeof(csbuf), "%03u", cs & 0xFFU);
    full += "10=" + std::string(csbuf) + "\x01";
    return bytes_of(full);
}

// Value of tag `tag` in a SOH-delimited frame, matched at a field boundary.
std::string field(std::string_view frame, std::uint32_t tag) {
    const std::string needle = "\x01" + std::to_string(tag) + "=";
    auto pos = frame.find(needle);
    if (pos == std::string_view::npos) return {};
    pos += needle.size();
    const auto end = frame.find('\x01', pos);
    return std::string(
        frame.substr(pos, end == std::string_view::npos ? std::string_view::npos : end - pos));
}

// MsgSeqNum(34) of a frame, or 0 when the field is absent or not a number.
seqnum_t seq_of(std::string_view frame) {
    const std::string v = field(frame, 34);
    seqnum_t out = 0;
    const auto [ptr, ec] = std::from_chars(v.data(), v.data() + v.size(), out);
    if (ec != std::errc{} || ptr != v.data() + v.size()) return 0;
    return out;
}

std::string describe(std::string_view frame) {
    return "[35=" + field(frame, 35) + " 34=" + field(frame, 34) + " 11=" + field(frame, 11) + "]";
}

std::string describe(const std::vector<std::string>& frames) {
    std::string out;
    for (const auto& f : frames) out += describe(f) + " ";
    return out.empty() ? "(none)" : out;
}

class CallbackApp final : public Application {
public:
    int from_app_calls = 0;
    int to_app_calls = 0;
    std::function<void()> on_from_app;
    std::function<void()> on_to_app;
    // Called with the admin frame's MsgType(35).
    std::function<void(std::string_view)> on_to_admin;
    // Called with "onLogon" or "onLogout".
    std::function<void(const char*)> on_lifecycle;
    // Called from onCreate, which a Session fires at the end of open(). Set it
    // before open().
    std::function<void()> on_create;
    // Called with the inbound admin frame's MsgType(35).
    std::function<void(std::string_view)> on_from_admin;
    // What fromApp returns, after on_from_app ran.
    expected_t<void> from_app_result;
    // What toApp returns, after on_to_app ran.
    expected_t<void> to_app_result;

    expected_t<void> fromApp(const MessageView<access_mode::Index>& /*mv*/,
                             const SessionId& /*id*/) override {
        ++from_app_calls;
        if (on_from_app) on_from_app();
        return from_app_result;
    }
    expected_t<void> fromAdmin(const MessageView<access_mode::Index>& mv,
                               const SessionId& /*id*/) override {
        if (on_from_admin) {
            const auto mt = mv.get(35);
            on_from_admin(mt ? mt->as_string() : std::string_view{});
        }
        return {};
    }
    void onCreate(const SessionId& /*id*/) override {
        if (on_create) on_create();
    }
    void onLogon(const SessionId& /*id*/) override {
        if (on_lifecycle) on_lifecycle("onLogon");
    }
    void onLogout(const SessionId& /*id*/) override {
        if (on_lifecycle) on_lifecycle("onLogout");
    }
    expected_t<void> toApp(const MessageView<access_mode::Index>& /*mv*/,
                           const SessionId& /*id*/) override {
        ++to_app_calls;
        if (on_to_app) on_to_app();
        return to_app_result;
    }
    void toAdmin(const MessageView<access_mode::Index>& mv, const SessionId& /*id*/) override {
        if (!on_to_admin) return;
        const auto mt = mv.get(35);
        on_to_admin(mt ? mt->as_string() : std::string_view{});
    }
};

struct SendOutcome {
    bool done = false;
    bool threw = false;
    std::optional<error> err;
};

auto record_into(SendOutcome& o) {
    return [&o](std::exception_ptr ep, expected_t<void> r) {
        o.done = true;
        o.threw = static_cast<bool>(ep);
        if (!ep && !r) o.err = r.error();
    };
}

std::string describe(const SendOutcome& o) {
    if (!o.done) return "not completed";
    if (o.threw) return "threw";
    if (o.err) return "error " + std::to_string(static_cast<int>(*o.err));
    return "ok";
}

class CollectVisitor final : public retrieve_visitor {
public:
    std::vector<std::string> frames;

    asio::awaitable<expected_t<visit_result>> on_frame(
        seqnum_t /*seq*/, std::span<const std::byte> frame) noexcept override {
        frames.push_back(text_of(frame));
        co_return visit_result::cont;
    }
};

// What the store returns for one outbound sequence number.
struct Retained {
    expected_t<void> status;
    std::vector<std::string> frames;
};

enum class ExecKind { io_context, strand };
// `none` leaves SessionConfig::store_factory null: the session has no store.
enum class StoreKind { memory, file, none };

struct LiveWrites {
    std::size_t started = 0;
    int in_flight = 0;
    int max_in_flight = 0;
    // close() calls on the transport, the writes begun after the first one, and
    // how many of those the transport refused.
    std::size_t closes = 0;
    // How many of `closes` were made through close_async(); the others are direct
    // calls. A pin of the call sequence on this double: it does not say what a TLS
    // peer reads.
    std::size_t async_closes = 0;
    // Called at each close() and each close_async(), with the call's name.
    std::function<void(const char*)> on_close_call;
    std::size_t begun_after_close = 0;
    std::size_t refused_after_close = 0;
    // Set it before the transport is attached. True: a write begun after close()
    // returns transport_write_error, is not counted in `started` and hands
    // nothing to `on_write`, as a closed socket does. False: such a write is
    // handed to `on_write` like any other, which a closed socket does not do.
    bool refuse_after_close = true;
};

// A live transport for a session that is already Active: async_write hands the
// frame to `on_write`, then suspends once on its executor before completing, so
// a write is a real suspension point and two writes in flight would show in
// `stats`. Reads report end of stream; no read pump is run on it. close() is
// counted in `stats`; LiveWrites::refuse_after_close says what a later write does.
class SuspendingWriteTransport final : public fixpp::transport::Transport {
public:
    SuspendingWriteTransport(std::function<void(std::span<const std::byte>)> on_write,
                             LiveWrites& stats)
        : on_write_{std::move(on_write)}, stats_{stats} {}

    [[nodiscard]] asio::awaitable<expected_t<fixpp::transport::ConnectInfo>> async_connect(
        fixpp::transport::Endpoint const& ep) override {
        fixpp::transport::ConnectInfo info;
        info.remote = ep;
        info.local = fixpp::transport::Endpoint{"127.0.0.1", 0};
        info.family = 2;
        co_return info;
    }
    [[nodiscard]] asio::awaitable<expected_t<std::size_t>> async_read_some(
        std::span<std::byte> /*buf*/) override {
        co_return std::unexpected{error::transport_read_eof};
    }
    [[nodiscard]] asio::awaitable<expected_t<std::size_t>> async_write(
        std::span<const std::byte> buf) override {
        if (stats_.closes > 0) {
            ++stats_.begun_after_close;
            if (stats_.refuse_after_close) {
                ++stats_.refused_after_close;
                co_return std::unexpected{error::transport_write_error};
            }
        }
        ++stats_.started;
        stats_.max_in_flight = std::max(stats_.max_in_flight, ++stats_.in_flight);
        on_write_(buf);
        const std::size_t n = buf.size();
        co_await asio::post(co_await asio::this_coro::executor, asio::deferred);
        --stats_.in_flight;
        co_return n;
    }
    [[nodiscard]] expected_t<void> cancel() noexcept override { return {}; }
    [[nodiscard]] expected_t<void> close() noexcept override {
        ++stats_.closes;
        if (stats_.on_close_call) stats_.on_close_call("the transport's close()");
        return {};
    }
    // What Transport::close_async() does, counted.
    [[nodiscard]] asio::awaitable<expected_t<void>> close_async() override {
        ++stats_.async_closes;
        if (stats_.on_close_call) stats_.on_close_call("the transport's close_async()");
        co_return close();
    }

private:
    std::function<void(std::span<const std::byte>)> on_write_;
    LiveWrites& stats_;  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members)
};

enum class TransportKind { sync_capture, live_suspending_write };

// SessionConfig::logout_disconnect_timeout_ms of a cell that starts a graceful
// close. A close that has sent its Logout waits up to that long, on the
// session's clock, for a peer Logout the cell never feeds; a cell that lets it
// wait ends that wait by advancing the mock clock. A close whose Logout was cut
// arms no such wait. close() also arms a timer on real time for the same
// duration; the value is one that no run of a cell reaches, so that timer ends
// nothing.
constexpr std::uint32_t kLogoutWaitMs = 60000;

// The bound of a pump that waits for a close in a cell that sets kLogoutWaitMs. The
// close's timer on real time is the competing ender of the wait for the peer's Logout: a
// pump that outlasted it would let a close whose escalation was lost complete, and the
// cell would read that as an escalation. So the bound is derived from the timer's
// duration and is not written beside it; kGraceOverPumpBound is the margin, as a ratio.
constexpr std::chrono::milliseconds kClosePumpBound{kLogoutWaitMs / 12};
constexpr int kGraceOverPumpBound = 4;
static_assert(kClosePumpBound * kGraceOverPumpBound <= std::chrono::milliseconds{kLogoutWaitMs},
              "a pump that waits for a close must end well before the close's real-time timer");
// Fixture::end_logout_wait_when pumps with the default budget before it advances the clock.
static_assert(fixpp::test_support::kPumpBudget * kGraceOverPumpBound <=
                  std::chrono::milliseconds{kLogoutWaitMs},
              "the default pump budget must end well before the close's real-time timer");

// What happened in a cell, in order, each entry with the real time since start(), on
// std::chrono::steady_clock. The session's mock clock stands in these cells, and
// close()'s grace timer is a real timer, so the mock clock is not the clock that is
// read. Written from the session's thread and from the file pool's threads.
struct EventLog {
    void start() {
        const std::scoped_lock lock{m_};
        from_ = std::chrono::steady_clock::now();
        started_ = true;
    }
    // Milliseconds since start(); -1 before it.
    [[nodiscard]] long long ms() const {
        const std::scoped_lock lock{m_};
        return started_ ? since_start_() : -1;
    }
    // Notes nothing before start(). Returns what ms() returns.
    long long note(const std::string& what) {
        const std::scoped_lock lock{m_};
        if (!started_) return -1;
        const long long at = since_start_();
        events_.push_back(what + " at " + std::to_string(at) + " ms");
        return at;
    }
    [[nodiscard]] std::vector<std::string> events() const {
        const std::scoped_lock lock{m_};
        return events_;
    }

private:
    [[nodiscard]] long long since_start_() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - from_)
            .count();
    }
    mutable std::mutex m_;
    std::chrono::steady_clock::time_point from_;
    bool started_ = false;
    std::vector<std::string> events_;
};

// The test seams of src/session/file_store.cpp that these cells read (declared at the
// top of this file): the offload probe and its exit companion. The exit probe fires on the pool
// thread when an offloaded callable has returned, before the offload's completion is handed back to
// the caller's executor, and for every offload of the store, whichever operation it serves.
// Fixture::run's miss report reads counts(); the Fixture of a FileStore cell installs the
// probes for it.
struct FileStoreSeams {
    // What the probes have seen, never reset, so a reader takes the difference between two
    // reads. A count carries no operation's identity: a body counted here may serve another
    // operation than the one a caller awaits. The entry probe is the pointer the store loaded
    // when it submitted the body and the exit probe the one loaded when the body returned, so
    // a body submitted before install_probes() or returning after remove() is counted at one
    // end only. The stamps are steady_clock ticks; 0 before the first.
    struct Counts {
        long long begun = 0;
        long long exited = 0;
        long long last_begin_ticks = 0;
        long long last_exit_ticks = 0;
        bool installed = false;
    };
    [[nodiscard]] static Counts counts() noexcept {
        return {.begun = begun_.load(),
                .exited = exited_.load(),
                .last_begin_ticks = last_begin_ticks_.load(),
                .last_exit_ticks = last_exit_ticks_.load(),
                .installed = installed_.load()};
    }
    // The bodies of offloaded store work begun since reset_bodies().
    [[nodiscard]] static int bodies_begun() noexcept {
        return static_cast<int>(begun_.load() - bodies_base_.load());
    }
    static void reset_bodies() noexcept { bodies_base_.store(begun_.load()); }
    // Installs the offload probe, which counts a body and, where `log` is not null,
    // notes it there, and the exit probe, which notes there that an offloaded callable
    // has returned. remove() takes both out again.
    static void install(EventLog* log) noexcept {
        log_.store(log);
        install_probes();
    }
    // install() without touching the log.
    static void install_probes() noexcept {
        install_store_offload_probe(&on_body_);
        install_store_offload_exit_probe(&on_exit_);
        installed_.store(true);
    }
    static void remove() noexcept {
        install_store_offload_exit_probe(nullptr);
        install_store_offload_probe(nullptr);
        installed_.store(false);
        log_.store(nullptr);
    }

private:
    [[nodiscard]] static long long now_ticks() noexcept {
        return static_cast<long long>(std::chrono::steady_clock::now().time_since_epoch().count());
    }
    static void on_body_(std::thread::id /*unused*/) noexcept {
        begun_.fetch_add(1);
        last_begin_ticks_.store(now_ticks());
        if (EventLog* log = log_.load()) log->note("the write's body begins");
    }
    static void on_exit_(std::thread::id /*unused*/) noexcept {
        exited_.fetch_add(1);
        last_exit_ticks_.store(now_ticks());
        if (EventLog* log = log_.load()) log->note("an offloaded body returns");
    }
    static inline std::atomic<long long> begun_{0};
    static inline std::atomic<long long> bodies_base_{0};
    static inline std::atomic<long long> exited_{0};
    static inline std::atomic<long long> last_begin_ticks_{0};
    static inline std::atomic<long long> last_exit_ticks_{0};
    static inline std::atomic<bool> installed_{false};
    static inline std::atomic<EventLog*> log_{nullptr};
};

struct Fixture {
    asio::io_context ioc;
    // With a FileStore: keeps `ioc` from stopping between two pumps when an offload's work
    // is released on the pool thread (tests/support/keep_running.hpp). Engaged by cfg();
    // run() releases it for its window and takes it again after a window that returned
    // ready. Released before every drain, which waits for the io_context to stop.
    std::optional<fixpp::test_support::keep_running> keep;
    // The FileStore cell's file-I/O executor. Declared after ioc, so it is
    // joined before ioc is destroyed.
    asio::thread_pool file_pool{1};
    std::filesystem::path file_dir;
    StoreKind store_kind;
    // The MemoryStore's outbound capacity; a cell that sends more frames raises
    // it before calling cfg().
    std::size_t memory_outbound_capacity = 16;
    // SessionConfig::role, read by cfg(). open_to_active() drives either role
    // to Active.
    session_role role = session_role::initiator;
    // Read by cfg(). True: threading_mode::direct_executor, attested, so the
    // session runs on `exec` itself with no strand of its own. With
    // ExecKind::io_context that is the bare io_context executor, and a callback
    // that runs the io_context can then run a handler posted to the session's
    // executor. False: the default mode, a strand made over `exec`.
    bool direct_executor = false;
    // SessionConfig::heartbeat_interval, read by cfg(). Zero: the liveness loop
    // returns at once. A cell that sets another value uses the 108= of
    // open_to_active()'s peer Logon, and closes the session before it leaves,
    // because the liveness loop is a detached coroutine over the Session.
    // The Logon arm spawns that loop on the executor the arm itself runs on, and
    // open_to_active() feeds the peer's Logon on `exec`. So in the default mode
    // the loop then runs on `exec` and not on the session's strand; a
    // default-mode cell that sets another value than zero brings the session to
    // Active with open_to_active_on_session_executor(), or feeds the Logon with
    // feed_peer_logon_on_session_executor().
    std::chrono::seconds heartbeat_interval{0};
    // SessionConfig::reset_on_logout and SessionConfig::reset_on_disconnect, read by
    // cfg().
    bool reset_on_logout = false;
    bool reset_on_disconnect = false;
    // SessionConfig::target_comp_id, read by cfg(); use_peer() sets it and the Logon below.
    std::string peer_comp_id{kTarget};
    // The peer's Logon. A member, so that it outlives a delivery a cell starts
    // and does not wait for.
    std::vector<std::byte> peer_logon = logon_from(kTarget);
    static std::vector<std::byte> logon_from(std::string_view peer) {
        return peer_frame("A", 1,
                          "98=0\x01"
                          "108=30\x01",
                          peer);
    }
    // Before cfg(): the peer's CompID.
    void use_peer(std::string peer) {
        peer_logon = logon_from(peer);
        peer_comp_id = std::move(peer);
    }
    // Called with every frame the session transmits, after it is appended to `wire`.
    std::function<void(const std::string&)> on_transmit;
    // Test-only: run() calls it after its window has returned and before it takes `keep`
    // again, on the miss path too, before that path's drain. It receives whether the window
    // returned ready or a setup wait recovered from its miss.
    std::function<void(bool)> between_window_and_retake;
    LiveWrites live_writes;
    asio::any_io_executor exec;
    std::shared_ptr<fixpp::core::mock_clock> clock;
    std::shared_ptr<CallbackApp> app = std::make_shared<CallbackApp>();
    fixpp::core::EngineConfig engine;
    std::vector<std::string> wire;

    explicit Fixture(ExecKind kind, StoreKind store = StoreKind::memory)
        : store_kind(store),
          exec(kind == ExecKind::strand ? asio::any_io_executor{asio::make_strand(ioc)}
                                        : asio::any_io_executor{ioc.get_executor()}) {
        clock = std::make_shared<fixpp::core::mock_clock>(
            std::chrono::system_clock::time_point{} + std::chrono::seconds{1704067200},
            fixpp::core::steady_time_point{}, exec);
        engine.clock = clock;
        engine.executor = exec;
        engine.application = app;
        // Counts this fixture's offloads for run()'s miss report. install_probes() leaves a
        // cell's log alone; a cell's remove() takes the probes out, and the report then reads
        // installed=0.
        if (store_kind == StoreKind::file) {
            counts_at_construction = FileStoreSeams::counts();
            FileStoreSeams::install_probes();
        }
    }

    Fixture(const Fixture&) = delete;
    Fixture& operator=(const Fixture&) = delete;

    ~Fixture() {
        if (store_kind == StoreKind::file) FileStoreSeams::remove();
        if (!file_dir.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(file_dir, ec);
        }
    }

    SessionConfig cfg() {
        SessionConfig c;
        c.sender_comp_id = std::string(kSender);
        c.target_comp_id = peer_comp_id;
        c.begin_string = std::string(kBegin);
        c.role = role;
        if (direct_executor) {
            c.mode = threading_mode::direct_executor;
            c.already_serialized_executor = true;
        }
        c.heartbeat_interval = heartbeat_interval;
        c.reset_on_logout = reset_on_logout;
        c.reset_on_disconnect = reset_on_disconnect;
        c.security_profile = fixpp::test_support::make_minimal_security_profile();
        c.dictionary = fixpp::test_support::make_minimal_dictionary();
        c.executor_override = exec;
        c.reset_seqnum_policy_field = reset_seqnum_policy::bilateral_lenient;
        c.transport_send = [this](std::span<const std::byte> f) { transmitted(f); };
        if (store_kind == StoreKind::none) {
            // No store_factory: the session runs without a MessageStore.
        } else if (store_kind == StoreKind::file) {
            file_dir = fixpp::test_support::unique_temp_dir("b28_563");
            FileStore::Config fc;
            fc.directory = file_dir;
            fc.max_frame_bytes = 4096;
            fc.file_io_executor = file_pool.get_executor();
            c.store_factory = std::make_shared<FileStoreFactory>(fc);
            keep.emplace(fixpp::test_support::keep_running_for(ioc));
        } else {
            MemoryStore::Config sc;
            sc.inbound_capacity = 16;
            sc.outbound_capacity = memory_outbound_capacity;
            sc.max_frame_bytes = 4096;
            c.store_factory = std::make_shared<MemoryStoreFactory>(sc);
        }
        return c;
    }

    // How long run() waits for its fence on `file_pool`: a pump's budget, because a pool job
    // that holds the pool's thread longer than that fails the cell's next pump anyway.
    static constexpr auto kRetakeFenceBound = fixpp::test_support::kPumpBudget;
    // The failure run() reports when its fence has not run within kRetakeFenceBound.
    static constexpr const char* kRetakeFenceExpired =
        "Fixture::run: the file pool's fence did not run within kRetakeFenceBound, so a stop() "
        "of the pool's job can still land; site: ";

    // The real time run() gives the call before it reports a miss.
    static constexpr auto kRunWindow = 500ms;

    // What note_window_miss records for one miss of run()'s window. `ready_ms` runs from the
    // end of the window's grace, and is empty when the call did not become ready in a wait.
    // `to_ready_ms` runs from the window's start to ready, and is floored once from the sum
    // of the two durations rather than added from the two floored parts, which can read 1 ms
    // short of the true total.
    struct WindowMiss {
        std::string site;
        long long window_ms = -1;
        bool window_stopped = false;
        std::optional<long long> ready_ms;
        std::optional<long long> to_ready_ms;
        bool recovered = false;
    };
    // One entry per window miss of run(), in the order they happened.
    std::vector<WindowMiss> window_misses;
    // The probes' counts when this fixture was built; set for a FileStore fixture only.
    FileStoreSeams::Counts counts_at_construction;

    // How long a setup wait (run_setup) waits after a window miss. It must stay below every
    // real-time timer that can complete or fail a setup call, or the wait could let one end
    // the call. With a Session driven directly, as here, open() and the peer Logon's arm start
    // none: the establishment deadline is armed by the Engine's loops, the liveness loop
    // sleeps on the session's mock clock, and close()'s grace timer belongs to close().
    // Re-derive that before relying on it: grep src/session/session.cpp and
    // src/session/engine.cpp for steady_timer, sleep_until and logon_timeout_ms, and read which
    // function arms each.
    std::chrono::steady_clock::duration setup_extension_budget = fixpp::test_support::kPumpBudget;

    // Prints one line for a miss of run()'s window, with the offload counts since run()'s
    // entry, and records it in window_misses. `inflight` is begun minus exited since this
    // fixture was built (FileStoreSeams::Counts says what neither tells). At a setup wait, a
    // real-time timer of the call would be able to complete it inside the wait, which
    // setup_extension_budget rules out; so a time to ready says the call completed by itself.
    void note_window_miss(const char* site, bool setup,
                          const fixpp::test_support::window_or_wait_result& r,
                          const FileStoreSeams::Counts& at_entry) {
        const auto now = std::chrono::steady_clock::now();
        const FileStoreSeams::Counts at_miss = FileStoreSeams::counts();
        const auto to_ms = [](std::chrono::steady_clock::duration d) {
            return static_cast<long long>(
                std::chrono::duration_cast<std::chrono::milliseconds>(d).count());
        };
        const auto age_ms = [&](long long ticks) {
            if (ticks == 0) return -1LL;
            return to_ms(now - std::chrono::steady_clock::time_point{
                                   std::chrono::steady_clock::duration{ticks}});
        };
        WindowMiss m{.site = site,
                     .window_ms = to_ms(r.window_elapsed),
                     .window_stopped = r.window_stopped,
                     .ready_ms = std::nullopt,
                     .to_ready_ms = std::nullopt,
                     .recovered = r.recovered};
        if (r.wait_to_ready) {
            m.ready_ms = to_ms(*r.wait_to_ready);
            m.to_ready_ms = to_ms(r.window_elapsed + *r.wait_to_ready);
        }
        const long long inflight = (at_miss.begun - counts_at_construction.begun) -
                                   (at_miss.exited - counts_at_construction.exited);
        std::printf(
            "[ MEASURED ] Fixture::run window miss: site=%s window_ms=%lld window_stopped=%d "
            "forced=%d store=%s probes_installed=%d begun=%lld exited=%lld inflight=%lld "
            "last_begin_age_ms=%lld last_exit_age_ms=%lld setup=%d then: %s%s recovered=%d\n",
            site, m.window_ms, m.window_stopped ? 1 : 0, r.forced ? 1 : 0,
            store_kind == StoreKind::file ? "file" : "not file", at_miss.installed ? 1 : 0,
            at_miss.begun - at_entry.begun, at_miss.exited - at_entry.exited, inflight,
            age_ms(at_miss.last_begin_ticks), age_ms(at_miss.last_exit_ticks), setup ? 1 : 0,
            m.ready_ms ? "ready after " : "not ready",
            m.ready_ms ? (std::to_string(*m.ready_ms) + " ms").c_str() : "", m.recovered ? 1 : 0);
        std::fflush(stdout);
        window_misses.push_back(std::move(m));
    }

    template <class T>
    expected_t<T> run(asio::awaitable<expected_t<T>> a, const char* site) {
        return run_impl(std::move(a), site, /*setup=*/false);
    }

    // run() for a setup wait: a session's open() and the setup peer Logon. A FileStore's work
    // there can outlast the window on a slow lane, so a miss is followed by a wait of up to
    // setup_extension_budget (run_window_or_wait_until_ready), and a call that recovers in it
    // goes on as after a window that returned ready. Not for close() or any call a real-time
    // timer can end: setup_extension_budget says why. Every other run() waits for nothing.
    template <class T>
    expected_t<T> run_setup(asio::awaitable<expected_t<T>> a, const char* site) {
        return run_impl(std::move(a), site, /*setup=*/true);
    }

    template <class T>
    expected_t<T> run_impl(asio::awaitable<expected_t<T>> a, const char* site, bool setup) {
        auto fut = asio::co_spawn(exec, std::move(a), asio::use_future);
        // `keep` is released for the window, after the co_spawn, whose own work keeps `ioc`
        // from stopping at the release. The window then returns when `ioc` runs out of work,
        // as it does with no FileStore, and that includes work an offload releases on the
        // pool thread. After a window that returned ready, or a setup wait that recovered
        // from its miss, `keep` is taken again on the
        // executor it was released from; then a no-op is run on `file_pool` and waited for;
        // then `ioc` is restarted if it is stopped. The restart is there because a release
        // whose decrement came before the re-take can have stopped `ioc`. The fence is there
        // because asio::detail::scheduler::work_finished decrements the count and only then
        // calls stop(), so a pool thread's stop() can land after the re-take: once the no-op
        // has run, the job the pool's thread was running at the re-take has returned, with any
        // stop() it made. That holds on these conditions: `file_pool` has one thread; the
        // release runs inside a pool job, as an offload frame's destruction does; no f.run()
        // runs while a cell's FileGate holds the pool's thread until the cell releases it (a
        // hold the gate ends by itself only delays the fence by what is left of it, within
        // kRetakeFenceBound); a cell calls f.ioc.stop()
        // only from a `file_pool` job posted before the re-take, so that job is queued ahead
        // of this fence. A fence that has not run within kRetakeFenceBound fails the cell
        // (kRetakeFenceExpired).
        std::optional<asio::io_context::executor_type> kept_on;
        if (keep) kept_on = keep->get_executor();
        keep.reset();
        const FileStoreSeams::Counts at_entry = FileStoreSeams::counts();
        const auto r = fixpp::test_support::run_window_or_wait_until_ready(
            ioc, fut, kRunWindow,
            setup ? setup_extension_budget : std::chrono::steady_clock::duration::zero(), site);
        if (!r.ready || r.recovered) note_window_miss(site, setup, r, at_entry);
        const bool ready = r.ready;
        if (between_window_and_retake) between_window_and_retake(ready);
        if (!ready) {
            fixpp::test_support::cancel_and_drain_or_report(ioc, *clock, site);
            ADD_FAILURE() << fixpp::test_support::kWindowMiss << site;
            return std::unexpected(fixpp::test_support::kWindowMissSentinel);
        }
        if (kept_on) {
            keep.emplace(*kept_on);
            const auto fenced = std::make_shared<std::promise<void>>();
            auto ran = fenced->get_future();
            asio::post(file_pool, [fenced] { fenced->set_value(); });
            if (ran.wait_for(kRetakeFenceBound) != std::future_status::ready) {
                ADD_FAILURE() << kRetakeFenceExpired << site;
            }
            if (ioc.stopped()) ioc.restart();
        }
        return fut.get();
    }

    // Pumps until `pred` holds. On a miss the spawned sends are drained before
    // this returns, so the caller may leave the test body.
    template <class Pred>
    [[nodiscard]] bool pump_done(Pred pred, const char* site) {
        if (fixpp::test_support::pump_until(ioc, pred, site)) return true;
        keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(ioc, *clock, site);
        ADD_FAILURE() << fixpp::test_support::kPumpBudgetMiss << site;
        return false;
    }

    void transmitted(std::span<const std::byte> f) {
        wire.push_back(text_of(f));
        if (on_transmit) on_transmit(wire.back());
    }

    // Attaches a SuspendingWriteTransport to an Active session. From here on the
    // session writes through it, and the config-time transport_send is not used.
    void attach_live_transport(Session& s) {
        s.attach_accepted_transport(
            std::make_unique<SuspendingWriteTransport>(
                [this](std::span<const std::byte> f) { transmitted(f); }, live_writes),
            fixpp::transport::handshake_result{});
    }

    // Initiator: open() emits the Logon, then the peer's Logon acknowledges it.
    // Acceptor: open() emits nothing, and the session answers the peer's Logon.
    bool open_to_active(Session& s) {
        if (!run_setup(s.open(), "CallbackSend::open")) return false;
        if (!run_setup(s.on_inbound_frame(std::span<const std::byte>{peer_logon}),
                       "CallbackSend::logon")) {
            return false;
        }
        return s.state() == fsm_state::Active;
    }

    // Delivers the peer's Logon to `s` on the session's own executor; `token`
    // receives the result of on_inbound_frame. The Logon arm, and the liveness
    // loop it spawns, then run on the session's strand in the default mode too.
    // Call it after open(), which binds that executor.
    template <class Token>
    void feed_peer_logon_on_session_executor(Session& s, Token&& token) {
        asio::co_spawn(s.executor().underlying(),
                       s.on_inbound_frame(std::span<const std::byte>{peer_logon}),
                       std::forward<Token>(token));
    }

    // open_to_active(), with the peer's Logon fed on the session's own executor.
    bool open_to_active_on_session_executor(Session& s) {
        if (!run_setup(s.open(), "CallbackSend::open_before_logon_on_session_executor")) {
            return false;
        }
        SendOutcome fed;
        feed_peer_logon_on_session_executor(s, record_into(fed));
        if (!pump_done([&] { return fed.done; }, "CallbackSend::logon_on_session_executor")) {
            return false;
        }
        return !fed.threw && !fed.err && s.state() == fsm_state::Active;
    }

    // Ends a graceful close's wait for the peer's Logout without real time. Pumps
    // until `ready` holds, then advances the mock clock past `timeout`, the
    // session's logout_disconnect_timeout_ms. `ready` says that everything the
    // cell expects before the end of that wait has happened. When `ready` does
    // not hold within the pump's bound, the clock is not advanced, a failure
    // that carries `missing()` is reported, and false is returned; the caller
    // then drains what it spawned before it leaves the test body.
    template <class Ready, class Missing>
    [[nodiscard]] bool end_logout_wait_when(Ready ready, Missing missing,
                                            std::chrono::milliseconds timeout, const char* site) {
        if (!fixpp::test_support::pump_until(ioc, std::move(ready), site)) {
            ADD_FAILURE() << fixpp::test_support::kPumpBudgetMiss << site
                          << ": the mock clock was not advanced, because " << missing();
            return false;
        }
        clock->advance(timeout + std::chrono::milliseconds{1});
        return true;
    }

    // Delivers `frames` the way the Engine's read pump delivers the complete
    // frames of one read: one coroutine, one co_await of on_inbound_frame per
    // frame, nothing between two frames. Like the pump it stops at the first
    // frame whose delivery returns an error; unlike the pump it does not close
    // the session then. Returns one result per frame delivered. Start it on the
    // session's executor.
    static asio::awaitable<std::vector<expected_t<void>>> deliver_in_one_read(
        Session& s, std::vector<std::vector<std::byte>> frames) {
        std::vector<expected_t<void>> results;
        for (const auto& frame : frames) {
            results.push_back(co_await s.on_inbound_frame(std::span<const std::byte>{frame}));
            if (!results.back()) break;
        }
        co_return results;
    }

    Retained retained(Session& s, seqnum_t seq) {
        Retained out;
        MessageStore* store = session_test_access::store(s);
        if (store == nullptr || seq == 0) {
            out.status = std::unexpected(error::session_invalid_argument);
            return out;
        }
        CollectVisitor v;
        out.status =
            run(store->retrieve(seq, seq, direction_t::outbound, v), "CallbackSend::retrieve");
        out.frames = std::move(v.frames);
        return out;
    }

    std::string store_next_out(Session& s) {
        MessageStore* store = session_test_access::store(s);
        if (store == nullptr) return "no store";
        const auto r =
            run(store->next_seqnum(direction_t::outbound, false), "CallbackSend::store_next");
        return r ? std::to_string(*r) : "error " + std::to_string(static_cast<int>(r.error()));
    }
};

// ── The fixtures of the cells of `.specify/563-564-callback-send.md` §2.6 ─────
//
// §3 "§2.6's rows", "Fixture additions". Each is used only by a cell that asks for it.

// The gate on the FileStore's file executor: the state a GatedFileExecutor shares with
// the cell. Until arm() it lets every job through untouched. Once armed it numbers the
// jobs handed to the executor and notes in `log` when each is handed over, begins and
// ends. What else it does is its mode.
struct FileGate : std::enable_shared_from_this<FileGate> {
    enum class Mode {
        // The first mode. The thread that hands a job over waits until the pool has
        // run every job handed to it. No job is held, so no job passes another; the
        // completion of the store call is queued on the session's executor before the
        // submitting thread goes on.
        submitter_waits_for_the_pool,
        // The second mode, the order-keeping hold. arm() posts a job that holds the
        // pool's one thread until release(). Every job handed to the executor after
        // that queues behind it, and they run in the order they were handed over.
        holds_the_pools_thread,
        // The third mode. The first job handed over is kept back until release(), and
        // every later job goes to the pool at once: later jobs pass the kept one. The
        // condition that makes that safe is the cell's to keep and to check: no
        // cancellation reaches the kept job's coroutine while the job is kept (§3,
        // "Fixture additions", the bullet on the gate). It is not used to hold the
        // Logout's own write.
        keeps_the_first_job,
        // The fourth mode. The first job handed over sleeps for `delay` on the pool's thread
        // before it runs; every job runs in the order it was handed over. The sleep comes
        // before the job's body, so the store's entry probe has not fired while it lasts.
        delays_the_first_job,
    };

    FileGate(asio::thread_pool& file_pool, Mode gate_mode,
             std::chrono::milliseconds first_job_delay = std::chrono::milliseconds{0})
        : pool{&file_pool}, mode{gate_mode}, delay{first_job_delay} {}
    FileGate(const FileGate&) = delete;
    FileGate& operator=(const FileGate&) = delete;

    asio::thread_pool* pool;
    Mode mode;
    // Fourth mode: how long the first job sleeps, and whether it has been handed over.
    std::chrono::milliseconds delay;
    std::atomic<int> delayed_jobs{0};
    std::shared_ptr<EventLog> log = std::make_shared<EventLog>();
    std::atomic<bool> armed{false};
    // Since arm(): the jobs handed to the executor, and those of them that have ended
    // or, in the third mode, are kept.
    std::atomic<int> handed{0};
    std::atomic<int> ended{0};
    // First mode: how often the submitting thread waited, and whether a wait gave up
    // at its bound.
    std::atomic<int> submitter_waits{0};
    std::atomic<bool> submitter_wait_ran_out{false};
    // Second mode: the holding job is running.
    std::atomic<int> holding_jobs{0};
    std::atomic<bool> let_go{false};
    // Third mode: the kept job. Touched from the session's thread only.
    std::atomic<int> kept_jobs{0};
    std::function<void()> kept;

    // Called from the session's thread. The gate is owned by a shared_ptr.
    void arm() {
        if (armed.load()) return;
        if (mode == Mode::holds_the_pools_thread) {
            asio::post(*pool, [g = shared_from_this()] {
                g->log->note("a job of the cell takes the pool's thread and holds it");
                g->holding_jobs.fetch_add(1);
                while (!g->let_go.load()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds{1});
                }
                g->log->note("the cell's job lets the thread go");
            });
        }
        armed.store(true);
    }
    // Lets the held thread go and hands the kept job to the pool. Called from the
    // session's thread; a second call does nothing.
    void release() {
        let_go.store(true);
        std::function<void()> job = std::move(kept);
        kept = nullptr;
        if (job) asio::post(*pool, std::move(job));
    }
    // The gate did what its mode is for: a cell whose gate held nothing must not pass.
    [[nodiscard]] bool acted() const {
        switch (mode) {
            case Mode::submitter_waits_for_the_pool:
                return submitter_waits.load() > 0 && !submitter_wait_ran_out.load();
            case Mode::holds_the_pools_thread:
                return holding_jobs.load() > 0 && handed.load() > 0;
            case Mode::keeps_the_first_job:
                return kept_jobs.load() > 0;
            case Mode::delays_the_first_job:
                return delayed_jobs.load() > 0;
        }
        return false;
    }

    // Declared after the Fixture in a cell, so that the gate is released before the
    // fixture joins its pool. `released` may be null.
    struct ReleaseOnExit {
        explicit ReleaseOnExit(std::shared_ptr<FileGate> released) : gate{std::move(released)} {}
        ReleaseOnExit(const ReleaseOnExit&) = delete;
        ReleaseOnExit& operator=(const ReleaseOnExit&) = delete;
        ~ReleaseOnExit() {
            if (gate) gate->release();
        }
        std::shared_ptr<FileGate> gate;
    };
};

// The executor a cell gives the FileStore as its file_io_executor, in front of the
// fixture's pool.
struct GatedFileExecutor {
    asio::thread_pool::executor_type inner;
    std::shared_ptr<FileGate> gate;

    [[nodiscard]] asio::execution_context& query(
        asio::execution::context_t /*unused*/) const noexcept {
        return asio::query(inner, asio::execution::context);
    }
    static constexpr asio::execution::blocking_t query(
        asio::execution::blocking_t /*unused*/) noexcept {
        // NOLINTNEXTLINE(readability-static-accessed-through-instance): asio's spelling
        return asio::execution::blocking.never;
    }
    [[nodiscard]] GatedFileExecutor require(asio::execution::blocking_t::never_t /*unused*/) const {
        return *this;
    }
    template <class F>
    void execute(F&& f) const {
        if (!gate->armed.load()) {
            // NOLINTNEXTLINE(readability-static-accessed-through-instance): asio's spelling
            asio::require(inner, asio::execution::blocking.never).execute(std::forward<F>(f));
            return;
        }
        const int k = gate->handed.fetch_add(1) + 1;
        gate->log->note("job " + std::to_string(k) + " is handed to the file executor");
        auto job = std::make_shared<std::decay_t<F>>(std::forward<F>(f));
        const bool delayed = gate->mode == FileGate::Mode::delays_the_first_job && k == 1;
        if (delayed) gate->delayed_jobs.fetch_add(1);
        std::function<void()> run = [g = gate, k, job, delayed] {
            if (delayed) {
                g->log->note("job " + std::to_string(k) + " sleeps");
                std::this_thread::sleep_for(g->delay);
            }
            g->log->note("job " + std::to_string(k) + " begins");
            std::move (*job)();
            g->log->note("job " + std::to_string(k) + " ends");
            g->ended.fetch_add(1);
        };
        if (gate->mode == FileGate::Mode::keeps_the_first_job && k == 1) {
            gate->kept = std::move(run);
            gate->kept_jobs.fetch_add(1);
            return;
        }
        // NOLINTNEXTLINE(readability-static-accessed-through-instance): asio's spelling
        asio::require(inner, asio::execution::blocking.never).execute(std::move(run));
        if (gate->mode != FileGate::Mode::submitter_waits_for_the_pool) return;
        gate->submitter_waits.fetch_add(1);
        const auto bound = std::chrono::steady_clock::now() + fixpp::test_support::kHoldBound;
        while (gate->ended.load() < gate->handed.load()) {
            if (std::chrono::steady_clock::now() >= bound) {
                gate->submitter_wait_ran_out.store(true);
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    }
    friend bool operator==(const GatedFileExecutor& a, const GatedFileExecutor& b) noexcept {
        return a.inner == b.inner && a.gate == b.gate;
    }
};

// A store in front of the store another factory makes, which notes each outbound
// store() call when it is made and when it has returned. It forwards everything,
// the graceful close's flush included.
struct StoreCalls {
    struct Call {
        seqnum_t seq = 0;
        bool returned = false;
    };
    std::vector<Call> outbound;
    [[nodiscard]] bool made(seqnum_t seq) const {
        return std::ranges::any_of(outbound, [&](const Call& c) { return c.seq == seq; });
    }
    [[nodiscard]] bool returned(seqnum_t seq) const {
        return std::ranges::any_of(outbound,
                                   [&](const Call& c) { return c.seq == seq && c.returned; });
    }
};

class RecordingStore final : public MessageStore {
public:
    RecordingStore(std::unique_ptr<MessageStore> inner, std::shared_ptr<StoreCalls> calls)
        : MessageStore(flush_thunk_for<RecordingStore>()),
          inner_{std::move(inner)},
          calls_{std::move(calls)} {}

    asio::awaitable<expected_t<void>> store(seqnum_t seq, std::span<const std::byte> frame,
                                            direction_t dir) noexcept override {
        if (dir != direction_t::outbound) co_return co_await inner_->store(seq, frame, dir);
        const std::size_t at = calls_->outbound.size();
        calls_->outbound.push_back({.seq = seq, .returned = false});
        auto r = co_await inner_->store(seq, frame, dir);
        calls_->outbound[at].returned = true;
        co_return r;
    }
    asio::awaitable<expected_t<void>> retrieve(seqnum_t begin, seqnum_t end, direction_t dir,
                                               retrieve_visitor& visitor) noexcept override {
        return inner_->retrieve(begin, end, dir, visitor);
    }
    asio::awaitable<expected_t<seqnum_t>> next_seqnum(direction_t dir,
                                                      bool increment) noexcept override {
        return inner_->next_seqnum(dir, increment);
    }
    asio::awaitable<expected_t<void>> reset() noexcept override { return (*inner_).reset(); }
    asio::awaitable<expected_t<void>> reset_to(seqnum_t next_in_value,
                                               seqnum_t next_out_value) noexcept override {
        return inner_->reset_to(next_in_value, next_out_value);
    }
    asio::awaitable<expected_t<void>> flush_for_session_close() {
        if (const auto hook = inner_->flush_hook(); hook != nullptr) {
            co_return co_await hook(*inner_);
        }
        co_return expected_t<void>{};
    }

private:
    std::unique_ptr<MessageStore> inner_;
    std::shared_ptr<StoreCalls> calls_;
};

class RecordingStoreFactory final : public fixpp::session::MessageStoreFactory {
public:
    explicit RecordingStoreFactory(std::shared_ptr<fixpp::session::MessageStoreFactory> inner)
        : inner_{std::move(inner)} {}
    std::shared_ptr<StoreCalls> calls = std::make_shared<StoreCalls>();

    [[nodiscard]] bool yields_persistent_store() const noexcept override {
        return inner_->yields_persistent_store();
    }
    [[nodiscard]] expected_t<std::unique_ptr<MessageStore>> make(
        std::string_view sender, std::string_view target, std::pmr::memory_resource* mr,
        std::size_t max_store_memory_bytes,
        asio::any_io_executor file_io_executor) noexcept override {
        auto made =
            inner_->make(sender, target, mr, max_store_memory_bytes, std::move(file_io_executor));
        if (!made) return std::unexpected(made.error());
        return expected_t<std::unique_ptr<MessageStore>>{
            std::make_unique<RecordingStore>(std::move(*made), calls)};
    }

private:
    std::shared_ptr<fixpp::session::MessageStoreFactory> inner_;
};

// The store doubles of NC-24: a MemoryStore behind a store whose outbound store()
// calls, once the cell has armed it, do one of three things.
struct SteppedStoreState {
    enum class Kind {
        // More suspensions than the shipped stores make: kHops posts on the caller's
        // executor before the frame is stored.
        more_hops,
        // No suspension at all: the call returns at once, and the frame is stored
        // behind it by a call of its own. The control of more_hops: its call has
        // returned before anything else runs on the caller's executor.
        returns_at_once,
        // The call waits until a cancellation reaches it or the cell releases it. On a
        // cancellation it stores nothing and returns store_cancelled, and it leaves the
        // caller's cancellation state as it found it.
        holds_then_reports_the_cancellation,
        // The same, but it resets the caller's cancellation state before it returns, as
        // the lock sequence of the shipped stores does: the recorded cancellation is
        // lost to the caller.
        holds_then_loses_the_cancellation,
    };
    static constexpr int kHops = 8;

    explicit SteppedStoreState(Kind store_kind) : kind{store_kind} {}
    Kind kind;
    bool armed = false;
    // Outbound store() calls begun since arm(), and those of them that have returned.
    int calls = 0;
    int returned = 0;
    int hops_done = 0;
    // A holding call was ended by a cancellation, or by release().
    bool reached_by_a_cancellation = false;
    bool released = false;
    // Set by the store while a call holds; release() cancels it.
    asio::steady_timer* holding_on = nullptr;

    void arm() { armed = true; }
    [[nodiscard]] bool in_a_call() const { return calls > returned; }
    void release() {
        released = true;
        if (holding_on != nullptr) holding_on->cancel();
    }
};

class SteppedStore final : public MessageStore {
public:
    explicit SteppedStore(std::shared_ptr<SteppedStoreState> state)
        : state_{std::move(state)},
          inner_{MemoryStore::Config{.policy = fixpp::session::capacity_policy::unbounded}} {}

    asio::awaitable<expected_t<void>> store(seqnum_t seq, std::span<const std::byte> frame,
                                            direction_t dir) noexcept override {
        if (dir != direction_t::outbound || !state_->armed) {
            co_return co_await inner_.store(seq, frame, dir);
        }
        ++state_->calls;
        auto ex = co_await asio::this_coro::executor;
        if (state_->kind == SteppedStoreState::Kind::returns_at_once) {
            asio::co_spawn(
                ex,
                [this, seq, dir, copy = std::vector<std::byte>(frame.begin(), frame.end())]()
                    -> asio::awaitable<void> {
                    (void)co_await inner_.store(seq, std::span<const std::byte>{copy}, dir);
                },
                asio::detached);
            ++state_->returned;
            co_return expected_t<void>{};
        }
        if (state_->kind == SteppedStoreState::Kind::more_hops) {
            bool cancelled = false;
            try {
                for (int i = 0; i < SteppedStoreState::kHops; ++i) {
                    co_await asio::post(ex, asio::use_awaitable);
                    ++state_->hops_done;
                }
            } catch (const std::system_error&) {
                cancelled = true;
            }
            if (cancelled) {
                state_->reached_by_a_cancellation = true;
                ++state_->returned;
                co_return std::unexpected(error::store_cancelled);
            }
            auto r = co_await inner_.store(seq, frame, dir);
            ++state_->returned;
            co_return r;
        }
        // A holding kind. The timer never expires: the wait ends when release()
        // cancels the timer, or when a cancellation reaches this coroutine.
        if (!state_->released) {
            asio::steady_timer hold{ex, std::chrono::steady_clock::time_point::max()};
            state_->holding_on = &hold;
            try {
                (void)co_await hold.async_wait(asio::as_tuple(asio::use_awaitable));
            } catch (const std::system_error&) {  // NOLINT(bugprone-empty-catch)
                // A cancellation recorded before the wait began: the wait is not made.
            }
            state_->holding_on = nullptr;
        }
        if (state_->released) {
            auto r = co_await inner_.store(seq, frame, dir);
            ++state_->returned;
            co_return r;
        }
        state_->reached_by_a_cancellation = true;
        if (state_->kind == SteppedStoreState::Kind::holds_then_loses_the_cancellation) {
            co_await asio::this_coro::reset_cancellation_state();
        }
        ++state_->returned;
        co_return std::unexpected(error::store_cancelled);
    }
    asio::awaitable<expected_t<void>> retrieve(seqnum_t begin, seqnum_t end, direction_t dir,
                                               retrieve_visitor& visitor) noexcept override {
        return inner_.retrieve(begin, end, dir, visitor);
    }
    asio::awaitable<expected_t<seqnum_t>> next_seqnum(direction_t dir,
                                                      bool increment) noexcept override {
        return inner_.next_seqnum(dir, increment);
    }
    asio::awaitable<expected_t<void>> reset() noexcept override { return inner_.reset(); }

private:
    std::shared_ptr<SteppedStoreState> state_;
    MemoryStore inner_;
};

class SteppedStoreFactory final : public fixpp::session::MessageStoreFactory {
public:
    explicit SteppedStoreFactory(SteppedStoreState::Kind kind)
        : state{std::make_shared<SteppedStoreState>(kind)} {}
    std::shared_ptr<SteppedStoreState> state;

    // As a MemoryStore's factory answers: the session does not hydrate from it.
    [[nodiscard]] bool yields_persistent_store() const noexcept override { return false; }
    [[nodiscard]] expected_t<std::unique_ptr<MessageStore>> make(
        std::string_view /*sender*/, std::string_view /*target*/, std::pmr::memory_resource* /*mr*/,
        std::size_t /*max_store_memory_bytes*/,
        asio::any_io_executor /*file_io_executor*/) noexcept override {
        return expected_t<std::unique_ptr<MessageStore>>{std::make_unique<SteppedStore>(state)};
    }
};

// One outbound store() call held by the cell: the first one made after arm(). Declared
// after the Fixture and before the Session: the double's hooks point at this object,
// and its destructor releases the hold before the fixture joins its pool.
struct StoreCallHold {
    enum class By {
        // A FileStore behind the gate's second mode: the pool's one thread is held, so
        // the call's write job and every job after it wait in the order they were
        // handed over. The fixture is made with StoreKind::file.
        file_store_order_kept,
        // A FileStore behind the gate's third mode: the call's write job is kept and
        // later jobs pass it. Only for a call whose coroutine no cancellation reaches
        // (FileGate::Mode::keeps_the_first_job). The fixture is made with
        // StoreKind::file.
        file_store_first_job_kept,
        // The holding store double, a HookedStore: the call completes in the
        // MemoryStore behind it and then does not return until release(), or until
        // fixpp::test_support::kHoldBound has passed, which ran_out() reports. No lock
        // is held, so another store operation completes during the hold. The fixture
        // is made with StoreKind::none.
        holding_double,
    };

    StoreCallHold(By hold_by, Fixture& fixture)
        : by{hold_by},
          gate{std::make_shared<FileGate>(fixture.file_pool,
                                          hold_by == By::file_store_first_job_kept
                                              ? FileGate::Mode::keeps_the_first_job
                                              : FileGate::Mode::holds_the_pools_thread)} {}
    StoreCallHold(const StoreCallHold&) = delete;
    StoreCallHold& operator=(const StoreCallHold&) = delete;
    ~StoreCallHold() { release(); }

    By by;
    std::shared_ptr<FileGate> gate;
    std::shared_ptr<fixpp::test_support::HookedStoreFactory> factory;
    bool armed = false;
    bool released = false;
    int stores_while_armed = 0;

    [[nodiscard]] const char* name() const {
        switch (by) {
            case By::file_store_order_kept:
                return "FileStore, the pool's one thread held, order kept";
            case By::file_store_first_job_kept:
                return "FileStore, the first job kept at the gate";
            case By::holding_double:
                return "the holding store double";
        }
        return "?";
    }
    // Replaces the store factory of `cfg`, which the caller has from fixture.cfg().
    void install(Fixture& fixture, SessionConfig& cfg) {
        if (by == By::holding_double) {
            factory = std::make_shared<fixpp::test_support::HookedStoreFactory>();
            factory->hooks.on_outbound_store = [this] {
                return armed && ++stores_while_armed == 1;
            };
            factory->hooks.release_when = [this] { return released; };
            cfg.store_factory = factory;
            return;
        }
        FileStore::Config fc;
        fc.directory = fixture.file_dir;
        fc.max_frame_bytes = 4096;
        fc.file_io_executor =
            GatedFileExecutor{.inner = fixture.file_pool.get_executor(), .gate = gate};
        cfg.store_factory = std::make_shared<FileStoreFactory>(fc);
    }
    void arm() {
        armed = true;
        if (by != By::holding_double) gate->arm();
    }
    // The call is held: its job is at the gate, or the double is in its hold.
    [[nodiscard]] bool holding() const {
        return by == By::holding_double ? stores_while_armed > 0 : gate->acted();
    }
    void release() {
        released = true;
        gate->release();
    }
    // The double gave its hold up at its bound, so what followed was not in a hold.
    [[nodiscard]] bool ran_out() const { return factory && factory->log->hold_timed_out; }
};

seqnum_t next_out(Session& s) { return session_test_access::seqnum_mgr(s).next_outbound_unsafe(); }
seqnum_t next_in(Session& s) { return session_test_access::seqnum_mgr(s).next_inbound_unsafe(); }

const std::string* frame_with_id(const std::vector<std::string>& frames, std::string_view id) {
    const auto it =
        std::ranges::find_if(frames, [&](const std::string& f) { return field(f, 11) == id; });
    return it == frames.end() ? nullptr : &*it;
}

// (c): the store's frame under the MsgSeqNum a transmitted frame carries is
// that frame.
void expect_retained_as_sent(Fixture& f, Session& sess, const std::string& sent,
                             const std::string& context) {
    const seqnum_t seq = seq_of(sent);
    const Retained got = f.retained(sess, seq);
    EXPECT_TRUE(got.status.has_value())
        << "(c) retrieve of outbound 34=" << seq << " failed with error "
        << (got.status ? 0 : static_cast<int>(got.status.error())) << ". " << context;
    ASSERT_EQ(got.frames.size(), 1U)
        << "(c) the store holds no frame under outbound 34=" << seq << ", which " << describe(sent)
        << " was transmitted with. " << context;
    EXPECT_EQ(got.frames.front(), sent)
        << "(c) the store's frame under outbound 34=" << seq << " is "
        << describe(got.frames.front()) << ", but " << describe(sent)
        << " was transmitted with that MsgSeqNum. " << context;
}

std::string describe_retained(const Retained& r) {
    std::string out = describe(r.frames);
    if (!r.status)
        out += " (retrieve error " + std::to_string(static_cast<int>(r.status.error())) + ")";
    return out;
}

// What was transmitted: exactly message ONE and then message TWO, under the
// MsgSeqNums that follow the Logon's.
void expect_one_then_two(const std::vector<std::string>& sent, const std::string& context) {
    ASSERT_EQ(sent.size(), 2U) << "exactly two frames must be transmitted. " << context;
    EXPECT_EQ(field(sent[0], 11), kIdOne) << "message ONE must be transmitted first. " << context;
    EXPECT_EQ(seq_of(sent[0]), 2U) << "message ONE must carry MsgSeqNum 2. " << context;
    EXPECT_EQ(field(sent[1], 11), kIdTwo) << "message TWO must be transmitted second. " << context;
    EXPECT_EQ(seq_of(sent[1]), 3U) << "message TWO must carry MsgSeqNum 3. " << context;
}

enum class Shape { started_in_to_app, sequential };

// What a cell asserts once ONE and TWO have been sent: (b)-(d) on that pair, or
// that a third message, sent afterwards on its own, is transmitted and retained.
enum class Then { check_pair, third_send };

// Two application messages, ONE then TWO, on an Active initiator whose Logon
// consumed outbound MsgSeqNum 1.
void run_two_sends(Shape shape, ExecKind kind, Then then = Then::check_pair,
                   StoreKind store = StoreKind::memory) {
    Fixture f{kind, store};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";

    const auto ex = sess.executor().underlying();
    const auto one = bytes_of(kPayloadOne);
    const auto two = bytes_of(kPayloadTwo);
    const std::size_t wire_before = f.wire.size();

    SendOutcome first;
    SendOutcome second;
    bool outer_live = false;
    std::optional<bool> inner_saw_outer_live;
    // The session's NextNumOut inside the second send's toApp, and in the outer
    // toApp once the second send's co_spawn returned. Printed with every
    // failure, not asserted.
    std::string seen_in_second_to_app = "not recorded";
    std::string seen_after_spawn = "not recorded";

    if (shape == Shape::started_in_to_app) {
        f.app->on_to_app = [&] {
            if (f.app->to_app_calls == 1) {
                outer_live = true;
                asio::co_spawn(ex, sess.send(two), record_into(second));
                outer_live = false;
                seen_after_spawn =
                    std::to_string(next_out(sess)) +
                    (second.done ? " (second send completed)" : " (second send pending)");
            } else if (f.app->to_app_calls == 2) {
                inner_saw_outer_live = outer_live;
                seen_in_second_to_app = std::to_string(next_out(sess));
            }
        };
        asio::co_spawn(ex, sess.send(one), record_into(first));
        if (!f.pump_done([&] { return first.done && second.done; }, "CallbackSend::in_to_app")) {
            return;
        }
    } else {
        asio::co_spawn(ex, sess.send(one), record_into(first));
        if (!f.pump_done([&] { return first.done; }, "CallbackSend::first")) return;
        asio::co_spawn(ex, sess.send(two), record_into(second));
        if (!f.pump_done([&] { return second.done; }, "CallbackSend::second")) return;
    }

    // Both sends have completed: nothing below runs with a send in flight.
    const std::vector<std::string> sent(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before),
                                        f.wire.end());
    const std::string context =
        "Transmitted, in wire order: " + describe(sent) + "; send(ONE): " + describe(first) +
        "; send(TWO): " + describe(second) +
        "; NextNumOut: manager=" + std::to_string(next_out(sess)) +
        ", store=" + f.store_next_out(sess) +
        "; state=" + std::to_string(static_cast<int>(sess.state())) +
        "; NextNumOut in the second send's toApp=" + seen_in_second_to_app +
        ", after the second send's co_spawn returned=" + seen_after_spawn + ".";

    // (a) Witness, then the classification: a send started in toApp is deferred.
    if (shape == Shape::started_in_to_app) {
        ASSERT_TRUE(inner_saw_outer_live.has_value())
            << "PATH NOT DRIVEN: the second send's toApp never ran. " << context;
        // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above requires it
        EXPECT_FALSE(*inner_saw_outer_live)
            << "a send started in toApp must be deferred, but it ran nested: its toApp ran while "
               "the outer toApp was on the stack. "
            << context;
        // (e) Both sends report success.
        EXPECT_EQ(describe(first), "ok") << "(e) " << context;
        EXPECT_EQ(describe(second), "ok") << "(e) " << context;
    }
    EXPECT_EQ(f.app->to_app_calls, 2) << "each send must reach toApp once. " << context;

    if (then == Then::third_send) {
        if (shape == Shape::started_in_to_app) {
            // The pair itself, before the third send is started.
            expect_one_then_two(sent, context);
            if (::testing::Test::HasFatalFailure()) return;
            expect_retained_as_sent(f, sess, sent[0], context);
            expect_retained_as_sent(f, sess, sent[1], context);
        }
        const auto three = bytes_of(kPayloadThree);
        SendOutcome third;
        asio::co_spawn(ex, sess.send(three), record_into(third));
        if (!f.pump_done([&] { return third.done; }, "CallbackSend::third")) return;
        const std::vector<std::string> all(
            f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before), f.wire.end());
        const std::string after = "Before the third send: " + context +
                                  " With it, in wire order: " + describe(all) +
                                  "; send(THREE): " + describe(third) +
                                  "; NextNumOut: manager=" + std::to_string(next_out(sess)) +
                                  ", store=" + f.store_next_out(sess) + ".";
        const std::string* sent_three = frame_with_id(all, kIdThree);
        ASSERT_NE(sent_three, nullptr) << "message THREE was not transmitted. " << after;
        EXPECT_EQ(seq_of(*sent_three), 4U)
            << "the third message must carry the MsgSeqNum after the first two. " << after;
        expect_retained_as_sent(f, sess, *sent_three, after);
        EXPECT_EQ(next_out(sess), 5U) << after;
        if (shape == Shape::started_in_to_app) {
            EXPECT_EQ(f.store_next_out(sess), "5")
                << "the store's NextNumOut must agree with the manager's. " << after;
        }
        return;
    }

    // (b) Both frames transmitted, under distinct and consecutive MsgSeqNums.
    ASSERT_EQ(sent.size(), 2U) << "(b) exactly two frames must be transmitted. " << context;
    const std::string* sent_one = frame_with_id(sent, kIdOne);
    const std::string* sent_two = frame_with_id(sent, kIdTwo);
    ASSERT_NE(sent_one, nullptr) << "(b) message ONE was not transmitted. " << context;
    ASSERT_NE(sent_two, nullptr) << "(b) message TWO was not transmitted. " << context;
    std::vector<seqnum_t> seqs{seq_of(*sent_one), seq_of(*sent_two)};
    std::ranges::sort(seqs);
    EXPECT_EQ(seqs, (std::vector<seqnum_t>{2U, 3U}))
        << "(b) the two frames must carry distinct, consecutive MsgSeqNum(34) values, 2 and 3. "
        << context;
    if (shape == Shape::started_in_to_app) expect_one_then_two(sent, context);

    // (c) The store retains each frame under the MsgSeqNum it was sent with.
    expect_retained_as_sent(f, sess, *sent_one, context);
    expect_retained_as_sent(f, sess, *sent_two, context);

    // (d) Two sends consume two sequence numbers.
    EXPECT_EQ(next_out(sess), 4U) << "(d) NextNumOut must have advanced by two. " << context;
    if (shape == Shape::started_in_to_app) {
        EXPECT_EQ(f.store_next_out(sess), "4")
            << "(d) the store's NextNumOut must agree with the manager's. " << context;
    }
    EXPECT_EQ(sess.state(), fsm_state::Active) << context;
}

}  // namespace

TEST(CallbackSend, ToAppStartsSend) {
    run_two_sends(Shape::started_in_to_app, ExecKind::io_context);
}

TEST(CallbackSend, ToAppStartsSend_OnStrand) {
    run_two_sends(Shape::started_in_to_app, ExecKind::strand);
}

TEST(CallbackSend, ToAppStartsSend_FileStore) {
    run_two_sends(Shape::started_in_to_app, ExecKind::io_context, Then::check_pair,
                  StoreKind::file);
}

TEST(CallbackSend, SequentialSends) { run_two_sends(Shape::sequential, ExecKind::io_context); }

TEST(CallbackSend, SequentialSends_FileStore) {
    run_two_sends(Shape::sequential, ExecKind::io_context, Then::check_pair, StoreKind::file);
}

TEST(CallbackSend, ToAppStartsSend_NextSendIsRetained) {
    run_two_sends(Shape::started_in_to_app, ExecKind::io_context, Then::third_send);
}

TEST(CallbackSend, SequentialSends_NextSendIsRetained) {
    run_two_sends(Shape::sequential, ExecKind::io_context, Then::third_send);
}

TEST(CallbackSend, FromAppSendsReply) {
    Fixture f{ExecKind::io_context};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";
    ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";

    const auto ex = sess.executor().underlying();
    const auto reply = bytes_of(kPayloadOne);
    const std::size_t wire_before = f.wire.size();

    SendOutcome nested;
    bool outer_live = false;
    std::optional<bool> inner_saw_outer_live;
    f.app->on_from_app = [&] {
        outer_live = true;
        asio::co_spawn(ex, sess.send(reply), record_into(nested));
        outer_live = false;
    };
    f.app->on_to_app = [&] { inner_saw_outer_live = outer_live; };

    const auto order = peer_frame("D", 2,
                                  "11=PEER-1\x01"
                                  "54=1\x01"
                                  "55=AAPL\x01");
    const auto in_r =
        f.run(sess.on_inbound_frame(std::span<const std::byte>{order}), "CallbackSend::order");
    // fromApp not reached means no send was started: nothing to wait for.
    if (!f.pump_done([&] { return nested.done || f.app->from_app_calls == 0; },
                     "CallbackSend::reply")) {
        return;
    }

    const std::vector<std::string> sent(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before),
                                        f.wire.end());
    const std::string context =
        "Transmitted, in wire order: " + describe(sent) + "; send(reply): " + describe(nested) +
        "; NextNumOut: manager=" + std::to_string(next_out(sess)) +
        ", store=" + f.store_next_out(sess) + "; NextNumIn=" + std::to_string(next_in(sess)) + ".";

    // Witness, then the classification: a send started in fromApp runs nested.
    ASSERT_EQ(f.app->from_app_calls, 1)
        << "PATH NOT DRIVEN: the inbound 35=D did not reach fromApp. " << context;
    ASSERT_TRUE(inner_saw_outer_live.has_value())
        << "PATH NOT DRIVEN: the send's toApp never ran. " << context;
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above requires it
    ASSERT_TRUE(*inner_saw_outer_live)
        << "a send started in fromApp must run nested, but it was deferred: its toApp ran only "
           "after fromApp had returned. "
        << context;

    // The reply: sent once, under the next outbound MsgSeqNum, and retained.
    EXPECT_EQ(describe(nested), "ok") << context;
    ASSERT_EQ(sent.size(), 1U) << "the reply must be transmitted exactly once. " << context;
    EXPECT_EQ(field(sent.front(), 11), kIdOne) << context;
    EXPECT_EQ(seq_of(sent.front()), 2U)
        << "the reply must carry the next outbound MsgSeqNum. " << context;
    expect_retained_as_sent(f, sess, sent.front(), context);
    EXPECT_EQ(next_out(sess), 3U) << "one send consumes one sequence number. " << context;

    // The triggering frame: processed normally.
    EXPECT_TRUE(in_r.has_value()) << "on_inbound_frame failed with error "
                                  << (in_r ? 0 : static_cast<int>(in_r.error())) << ". " << context;
    EXPECT_EQ(next_in(sess), 3U) << "the inbound 35=D must have been consumed. " << context;
    EXPECT_EQ(sess.state(), fsm_state::Active) << context;
}

enum class StartedIn { on_logon, from_admin };

// A Session::send started in onLogon or in fromAdmin, on the session's executor.
// Neither is an outbound callback, so the send runs nested: its toApp runs while
// the starting callback is on the stack.
//   on_logon:   an initiator after open(); the peer's Logon makes it Active, and
//               onLogon starts the send.
//   from_admin: an Active initiator; the peer's Heartbeat reaches fromAdmin, which
//               starts the send. A Heartbeat draws no reply, so the send's frame is
//               the only one transmitted.
void run_send_started_in(StartedIn site) {
    const bool in_on_logon = site == StartedIn::on_logon;
    const char* site_name = in_on_logon ? "onLogon" : "fromAdmin";
    Fixture f{ExecKind::io_context};
    Session sess{f.engine, f.cfg()};
    if (in_on_logon) {
        ASSERT_TRUE(f.run_setup(sess.open(), "CallbackSend::send_started_in_open").has_value())
            << "setup: open failed";
        ASSERT_EQ(next_in(sess), 1U) << "setup: no inbound frame may have been consumed yet";
    } else {
        ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
        ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";
    }
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";

    const auto ex = sess.executor().underlying();
    const auto payload = bytes_of(kPayloadOne);
    const std::size_t wire_before = f.wire.size();

    SendOutcome send;
    SendOutcome inbound;
    bool started = false;
    bool outer_live = false;
    std::optional<bool> inner_saw_outer_live;
    const auto start_send = [&] {
        started = true;
        outer_live = true;
        asio::co_spawn(ex, sess.send(payload), record_into(send));
        outer_live = false;
    };
    if (in_on_logon) {
        f.app->on_lifecycle = [&](const char* name) {
            if (!started && std::string_view{name} == "onLogon") start_send();
        };
    } else {
        f.app->on_from_admin = [&](std::string_view msg_type) {
            if (!started && msg_type == "0") start_send();
        };
    }
    f.app->on_to_app = [&] { inner_saw_outer_live = outer_live; };

    const auto frame = in_on_logon ? peer_frame("A", 1,
                                                "98=0\x01"
                                                "108=30\x01")
                                   : peer_frame("0", 2, "");
    asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{frame}),
                   record_into(inbound));
    // The callback not reached means no send was started: nothing more to wait for.
    if (!f.pump_done([&] { return inbound.done && (send.done || !started); },
                     "CallbackSend::send_started_in")) {
        return;
    }

    const std::string classification = !inner_saw_outer_live.has_value() ? "never ran"
                                       : *inner_saw_outer_live           ? "nested"
                                                                         : "deferred";
    const std::vector<std::string> sent(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before),
                                        f.wire.end());
    const std::string context =
        std::string("Started in: ") + site_name + ". Classification: " + classification +
        ". Transmitted, in wire order: " + describe(sent) + "; send: " + describe(send) +
        "; on_inbound_frame: " + describe(inbound) +
        "; NextNumOut: manager=" + std::to_string(next_out(sess)) +
        ", store=" + f.store_next_out(sess) + "; NextNumIn=" + std::to_string(next_in(sess)) +
        "; state=" + std::to_string(static_cast<int>(sess.state())) + ".";
    ::testing::Test::RecordProperty("classification", classification);

    // Witness, then the classification.
    ASSERT_TRUE(started) << "PATH NOT DRIVEN: the inbound frame did not reach " << site_name << ". "
                         << context;
    ASSERT_NE(classification, "never ran")
        << "PATH NOT DRIVEN: the send's toApp never ran. " << context;
    EXPECT_EQ(classification, "nested")
        << "a send started in " << site_name << " must run nested. " << context;

    // The send: transmitted once, under the next outbound MsgSeqNum, and retained.
    EXPECT_EQ(describe(send), "ok") << context;
    ASSERT_EQ(sent.size(), 1U) << "exactly one frame must be transmitted. " << context;
    EXPECT_EQ(field(sent.front(), 11), kIdOne) << context;
    EXPECT_EQ(seq_of(sent.front()), 2U)
        << "the frame must carry the next outbound MsgSeqNum. " << context;
    expect_retained_as_sent(f, sess, sent.front(), context);
    EXPECT_EQ(next_out(sess), 3U) << "one send consumes one sequence number. " << context;
    EXPECT_EQ(f.store_next_out(sess), "3")
        << "the store's NextNumOut must agree with the manager's. " << context;

    // The inbound frame: processed normally.
    EXPECT_EQ(describe(inbound), "ok") << context;
    EXPECT_EQ(next_in(sess), in_on_logon ? 2U : 3U)
        << "the inbound frame must have been consumed. " << context;
    EXPECT_EQ(sess.state(), fsm_state::Active) << context;
}

TEST(CallbackSend, OnLogonStartsSend) { run_send_started_in(StartedIn::on_logon); }

TEST(CallbackSend, FromAdminStartsSend) { run_send_started_in(StartedIn::from_admin); }

enum class AdminShape { send_inside_to_admin, send_after_test_request };

// A TestRequest from the peer on an Active initiator. The session answers with
// a Heartbeat; an application message is sent either from inside that
// Heartbeat's toAdmin or after the TestRequest was fully processed.
void run_test_request_then_send(AdminShape shape) {
    Fixture f{ExecKind::io_context};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";
    ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";

    const auto ex = sess.executor().underlying();
    const auto order = bytes_of(kPayloadOne);
    const std::size_t wire_before = f.wire.size();
    const bool inside = shape == AdminShape::send_inside_to_admin;

    SendOutcome send;
    bool outer_live = false;
    std::optional<bool> inner_saw_outer_live;
    int heartbeat_to_admin_calls = 0;
    std::string seen_in_to_app = "not recorded";
    std::string seen_after_spawn = "not recorded";

    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (msg_type != "0") return;
        ++heartbeat_to_admin_calls;
        if (!inside || heartbeat_to_admin_calls != 1) return;
        outer_live = true;
        // A build with asserts may stop inside the co_spawn; these two lines
        // bracket it.
        std::fprintf(stderr, "[ B41 ] toAdmin(Heartbeat): starting Session::send\n");
        asio::co_spawn(ex, sess.send(order), record_into(send));
        std::fprintf(stderr, "[ B41 ] toAdmin(Heartbeat): co_spawn returned\n");
        outer_live = false;
        seen_after_spawn =
            std::to_string(next_out(sess)) + (send.done ? " (send completed)" : " (send pending)");
    };
    f.app->on_to_app = [&] {
        inner_saw_outer_live = outer_live;
        seen_in_to_app = std::to_string(next_out(sess));
    };

    const auto test_request = peer_frame("1", 2, "112=B41-TR\x01");
    const auto in_r = f.run(sess.on_inbound_frame(std::span<const std::byte>{test_request}),
                            "CallbackSend::test_request");
    if (!inside) asio::co_spawn(ex, sess.send(order), record_into(send));
    // No Heartbeat toAdmin means no send was started inside it: nothing to wait for.
    if (!f.pump_done([&] { return send.done || (inside && heartbeat_to_admin_calls == 0); },
                     "CallbackSend::admin_send")) {
        return;
    }

    const std::string classification = !inside                             ? "sequential (control)"
                                       : !inner_saw_outer_live.has_value() ? "never ran"
                                       : *inner_saw_outer_live             ? "nested"
                                                                           : "deferred";
    const std::vector<std::string> sent(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before),
                                        f.wire.end());
    const std::string context =
        "Classification: " + classification + ". Transmitted, in wire order: " + describe(sent) +
        "; send: " + describe(send) + "; on_inbound_frame(TestRequest): " +
        (in_r ? "ok" : "error " + std::to_string(static_cast<int>(in_r.error()))) +
        "; NextNumOut: manager=" + std::to_string(next_out(sess)) +
        ", store=" + f.store_next_out(sess) + "; NextNumIn=" + std::to_string(next_in(sess)) +
        "; state=" + std::to_string(static_cast<int>(sess.state())) +
        "; NextNumOut in the send's toApp=" + seen_in_to_app +
        ", in toAdmin after the co_spawn returned=" + seen_after_spawn + ".";
    ::testing::Test::RecordProperty("classification", classification);
    std::printf("[ MEASURED ] %s\n", context.c_str());
    std::fflush(stdout);

    // Witness.
    ASSERT_EQ(heartbeat_to_admin_calls, 1)
        << "PATH NOT DRIVEN: the TestRequest was not answered through one Heartbeat toAdmin. "
        << context;
    ASSERT_NE(classification, "never ran")
        << "PATH NOT DRIVEN: the send's toApp never ran. " << context;
    if (inside) {
        EXPECT_EQ(classification, "deferred")
            << "a send started in toAdmin must be deferred. " << context;
    }

    EXPECT_EQ(describe(send), "ok") << context;
    EXPECT_TRUE(in_r.has_value()) << context;

    // The Heartbeat and the application message: both transmitted, under
    // distinct and consecutive MsgSeqNums, each retained under its own.
    ASSERT_EQ(sent.size(), 2U) << "exactly two frames must be transmitted. " << context;
    const auto hb_it =
        std::ranges::find_if(sent, [](const std::string& fr) { return field(fr, 35) == "0"; });
    const std::string* sent_order = frame_with_id(sent, kIdOne);
    ASSERT_NE(hb_it, sent.end()) << "the Heartbeat was not transmitted. " << context;
    ASSERT_NE(sent_order, nullptr) << "the application message was not transmitted. " << context;
    EXPECT_EQ(field(*hb_it, 112), "B41-TR") << context;
    std::vector<seqnum_t> seqs{seq_of(*hb_it), seq_of(*sent_order)};
    std::ranges::sort(seqs);
    EXPECT_EQ(seqs, (std::vector<seqnum_t>{2U, 3U}))
        << "the two frames must carry distinct, consecutive MsgSeqNum(34) values, 2 and 3. "
        << context;
    if (inside) {
        EXPECT_EQ(field(sent[0], 35), "0")
            << "the Heartbeat must be transmitted first. " << context;
        EXPECT_EQ((std::vector<seqnum_t>{seq_of(sent[0]), seq_of(sent[1])}),
                  (std::vector<seqnum_t>{2U, 3U}))
            << "the two frames must be transmitted in ascending MsgSeqNum(34) order, 2 then 3. "
            << context;
    }
    expect_retained_as_sent(f, sess, *hb_it, context);
    expect_retained_as_sent(f, sess, *sent_order, context);

    EXPECT_EQ(next_out(sess), 4U) << "NextNumOut must have advanced by two. " << context;
    EXPECT_EQ(f.store_next_out(sess), "4")
        << "the store's NextNumOut must agree with the manager's. " << context;
    EXPECT_EQ(next_in(sess), 3U) << "the TestRequest must have been consumed. " << context;
    EXPECT_EQ(sess.state(), fsm_state::Active) << context;
}

TEST(CallbackSend, ToAdminStartsSend) {
    run_test_request_then_send(AdminShape::send_inside_to_admin);
}

TEST(CallbackSend, TestRequestThenSend) {
    run_test_request_then_send(AdminShape::send_after_test_request);
}

// An in-sequence PossDup 35=D without OrigSendingTime(122) on an Active
// initiator. The session answers with a Reject(35=3) and stays Active; an
// application message is sent either from inside that Reject's toAdmin or after
// the inbound frame was fully processed.
void run_poss_dup_reject_then_send(AdminShape shape, StoreKind store = StoreKind::memory) {
    Fixture f{ExecKind::io_context, store};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";
    ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";

    const auto ex = sess.executor().underlying();
    const auto order = bytes_of(kPayloadOne);
    const std::size_t wire_before = f.wire.size();
    const bool inside = shape == AdminShape::send_inside_to_admin;

    SendOutcome send;
    bool outer_live = false;
    std::optional<bool> inner_saw_outer_live;
    int reject_to_admin_calls = 0;
    std::string seen_in_to_admin = "not recorded";
    std::string seen_in_to_app = "not recorded";
    std::string seen_after_spawn = "not recorded";

    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (msg_type != "3") return;
        ++reject_to_admin_calls;
        seen_in_to_admin = std::to_string(next_out(sess));
        if (!inside || reject_to_admin_calls != 1) return;
        outer_live = true;
        // A build with asserts may stop inside the co_spawn; these two lines
        // bracket it.
        std::fprintf(stderr, "[ B41 ] toAdmin(Reject): starting Session::send\n");
        asio::co_spawn(ex, sess.send(order), record_into(send));
        std::fprintf(stderr, "[ B41 ] toAdmin(Reject): co_spawn returned\n");
        outer_live = false;
        seen_after_spawn =
            std::to_string(next_out(sess)) + (send.done ? " (send completed)" : " (send pending)");
    };
    f.app->on_to_app = [&] {
        inner_saw_outer_live = outer_live;
        seen_in_to_app = std::to_string(next_out(sess));
    };

    const auto poss_dup = peer_frame("D", 2,
                                     "43=Y\x01"
                                     "11=PEER-DUP\x01"
                                     "54=1\x01"
                                     "55=AAPL\x01");
    const auto in_r = f.run(sess.on_inbound_frame(std::span<const std::byte>{poss_dup}),
                            "CallbackSend::poss_dup");
    if (!inside) asio::co_spawn(ex, sess.send(order), record_into(send));
    // No Reject toAdmin means no send was started inside it: nothing to wait for.
    if (!f.pump_done([&] { return send.done || (inside && reject_to_admin_calls == 0); },
                     "CallbackSend::reject_send")) {
        return;
    }

    const std::string classification = !inside                             ? "sequential (control)"
                                       : !inner_saw_outer_live.has_value() ? "never ran"
                                       : *inner_saw_outer_live             ? "nested"
                                                                           : "deferred";
    const std::vector<std::string> sent(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before),
                                        f.wire.end());
    const std::string context =
        "Classification: " + classification + ". Transmitted, in wire order: " + describe(sent) +
        "; send: " + describe(send) + "; on_inbound_frame(PossDup 35=D): " +
        (in_r ? "ok" : "error " + std::to_string(static_cast<int>(in_r.error()))) +
        "; NextNumOut: manager=" + std::to_string(next_out(sess)) +
        ", store=" + f.store_next_out(sess) + "; NextNumIn=" + std::to_string(next_in(sess)) +
        "; state=" + std::to_string(static_cast<int>(sess.state())) +
        "; NextNumOut in the Reject's toAdmin=" + seen_in_to_admin +
        ", in the send's toApp=" + seen_in_to_app +
        ", in toAdmin after the co_spawn returned=" + seen_after_spawn +
        "; the store holds under outbound 34=2: " + describe_retained(f.retained(sess, 2)) +
        ", under 34=3: " + describe_retained(f.retained(sess, 3)) + ".";
    ::testing::Test::RecordProperty("classification", classification);
    std::printf("[ MEASURED ] %s\n", context.c_str());
    std::fflush(stdout);

    // Witness.
    ASSERT_EQ(reject_to_admin_calls, 1)
        << "PATH NOT DRIVEN: the inbound frame was not answered through one Reject toAdmin. "
        << context;
    ASSERT_NE(classification, "never ran")
        << "PATH NOT DRIVEN: the send's toApp never ran. " << context;
    if (inside) {
        EXPECT_EQ(classification, "deferred")
            << "a send started in toAdmin must be deferred. " << context;
    }

    ASSERT_EQ(sent.size(), 2U) << "exactly two frames must be transmitted. " << context;
    const auto rj_it =
        std::ranges::find_if(sent, [](const std::string& fr) { return field(fr, 35) == "3"; });
    const std::string* sent_order = frame_with_id(sent, kIdOne);
    ASSERT_NE(rj_it, sent.end()) << "the Reject was not transmitted. " << context;
    ASSERT_NE(sent_order, nullptr) << "the application message was not transmitted. " << context;

    // (a) Distinct MsgSeqNums.
    EXPECT_NE(seq_of(*rj_it), seq_of(*sent_order))
        << "(a) the Reject and the application message must carry distinct MsgSeqNum(34) values. "
        << context;
    // (b) Transmitted in ascending MsgSeqNum order.
    EXPECT_EQ((std::vector<seqnum_t>{seq_of(sent[0]), seq_of(sent[1])}),
              (std::vector<seqnum_t>{2U, 3U}))
        << "(b) the two frames must be transmitted in ascending MsgSeqNum(34) order, 2 then 3. "
        << context;
    if (inside) {
        EXPECT_EQ(field(sent[0], 35), "3")
            << "(b) the Reject must be transmitted first. " << context;
    }
    // (c) The store holds each frame under its own number.
    expect_retained_as_sent(f, sess, *rj_it, context);
    expect_retained_as_sent(f, sess, *sent_order, context);
    // (d) The store and the manager agree on the next outbound number.
    EXPECT_EQ(f.store_next_out(sess), std::to_string(next_out(sess)))
        << "(d) the store's NextNumOut must agree with the manager's. " << context;
    EXPECT_EQ(next_out(sess), 4U) << "(d) NextNumOut must have advanced by two. " << context;
    // (e) Both operations report what happened.
    EXPECT_EQ(describe(send), "ok") << "(e) " << context;
    EXPECT_TRUE(in_r.has_value()) << "(e) " << context;

    EXPECT_EQ(next_in(sess), 3U) << "the rejected frame must have been consumed. " << context;
    EXPECT_EQ(sess.state(), fsm_state::Active) << context;
}

TEST(CallbackSend, ToAdminStartsSend_AssignFirstSite) {
    run_poss_dup_reject_then_send(AdminShape::send_inside_to_admin);
}

TEST(CallbackSend, ToAdminStartsSend_AssignFirstSite_Sequential) {
    run_poss_dup_reject_then_send(AdminShape::send_after_test_request);
}

TEST(CallbackSend, ToAdminStartsSend_AssignFirstSite_FileStore) {
    run_poss_dup_reject_then_send(AdminShape::send_inside_to_admin, StoreKind::file);
}

// Pairs of sends, A then B, both started from one handler on the session's
// executor, B without waiting for A. No Application callback starts anything.
void run_overlapping_sends(StoreKind store, TransportKind transport = TransportKind::sync_capture) {
    constexpr std::size_t kPairs = 200;
    Fixture f{ExecKind::io_context, store};
    f.memory_outbound_capacity = (2 * kPairs) + 16;
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);
    ASSERT_EQ(sess.state(), fsm_state::Active) << "setup: session left Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";

    const auto ex = sess.executor().underlying();
    const auto payload = [](char which, std::size_t i) {
        return bytes_of(std::string("35=D\x01"
                                    "11=OV-") +
                        which + "-" + std::to_string(i) +
                        "\x01"
                        "55=AAA\x01");
    };
    const auto id_of = [](char which, std::size_t i) {
        return std::string("OV-") + which + "-" + std::to_string(i);
    };
    const std::size_t wire_start = f.wire.size();
    const auto started = std::chrono::steady_clock::now();

    std::size_t pairs_run = 0;
    std::size_t wire_not_in_start_order = 0;     // B transmitted before A, or a frame missing
    std::size_t numbers_not_in_start_order = 0;  // A, B not stamped 2+2i, 3+2i
    std::size_t same_number = 0;                 // A and B stamped alike
    std::size_t sends_failed = 0;
    std::string first_anomaly;

    for (std::size_t i = 0; i < kPairs; ++i) {
        const auto a_payload = payload('A', i);
        const auto b_payload = payload('B', i);
        SendOutcome a;
        SendOutcome b;
        std::string out_after_a = "not recorded";
        std::string out_after_b = "not recorded";
        const std::size_t wire_before = f.wire.size();
        asio::post(ex, [&] {
            asio::co_spawn(ex, sess.send(a_payload), record_into(a));
            out_after_a =
                std::to_string(next_out(sess)) + (a.done ? " (A completed)" : " (A pending)");
            asio::co_spawn(ex, sess.send(b_payload), record_into(b));
            out_after_b = std::to_string(next_out(sess));
        });
        if (!f.pump_done([&] { return a.done && b.done; }, "CallbackSend::overlapping")) return;
        ++pairs_run;

        const std::vector<std::string> sent(
            f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before), f.wire.end());
        const auto want_a = static_cast<seqnum_t>(2 + (2 * i));
        const std::string* sent_a = frame_with_id(sent, id_of('A', i));
        const std::string* sent_b = frame_with_id(sent, id_of('B', i));
        const bool wire_ok = sent.size() == 2 && sent_a == sent.data() && sent_b == sent.data() + 1;
        const bool numbers_ok = sent_a != nullptr && sent_b != nullptr &&
                                seq_of(*sent_a) == want_a && seq_of(*sent_b) == want_a + 1;
        const bool alike =
            sent_a != nullptr && sent_b != nullptr && seq_of(*sent_a) == seq_of(*sent_b);
        const bool ok = !a.err && !a.threw && !b.err && !b.threw;
        if (!wire_ok) ++wire_not_in_start_order;
        if (!numbers_ok) ++numbers_not_in_start_order;
        if (alike) ++same_number;
        if (!ok) ++sends_failed;
        if (first_anomaly.empty() && (!wire_ok || !numbers_ok || !ok)) {
            // Built for the first anomaly only: a diagnostic, not a string grown per pass.
            // NOLINTBEGIN(performance-inefficient-string-concatenation)
            first_anomaly = "pair " + std::to_string(i) + ": transmitted " + describe(sent) +
                            "; send(A): " + describe(a) + "; send(B): " + describe(b) +
                            "; NextNumOut after A's co_spawn returned=" + out_after_a +
                            ", after B's=" + out_after_b;
            // NOLINTEND(performance-inefficient-string-concatenation)
        }
        if (sess.state() != fsm_state::Active) break;
    }
    const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - started)
                                .count();

    // Retention: one range retrieve over every number the pairs used, compared
    // with what was transmitted under each number.
    const std::vector<std::string> all(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_start),
                                       f.wire.end());
    std::size_t not_retained_as_sent = 0;
    std::string retrieve_status = "not run";
    if (MessageStore* st = session_test_access::store(sess); st != nullptr && pairs_run > 0) {
        CollectVisitor v;
        const auto last = static_cast<seqnum_t>(1 + (2 * pairs_run));
        const auto r = f.run(st->retrieve(2, last, direction_t::outbound, v),
                             "CallbackSend::overlapping_retrieve");
        retrieve_status = r ? "ok" : "error " + std::to_string(static_cast<int>(r.error()));
        for (const auto& fr : all) {
            const auto held = std::ranges::find_if(
                v.frames, [&](const std::string& h) { return seq_of(h) == seq_of(fr); });
            if (held == v.frames.end() || *held != fr) ++not_retained_as_sent;
        }
    }

    const std::string context =
        "Pairs requested=" + std::to_string(kPairs) + ", run=" + std::to_string(pairs_run) +
        "; pairs not transmitted in start order=" + std::to_string(wire_not_in_start_order) +
        "; pairs whose MsgSeqNums were not in start order=" +
        std::to_string(numbers_not_in_start_order) +
        "; pairs sharing one MsgSeqNum=" + std::to_string(same_number) +
        "; pairs with a failed send=" + std::to_string(sends_failed) +
        "; frames transmitted=" + std::to_string(all.size()) +
        ", of them not retained under their own number=" + std::to_string(not_retained_as_sent) +
        " (range retrieve: " + retrieve_status +
        "); NextNumOut: manager=" + std::to_string(next_out(sess)) +
        ", store=" + f.store_next_out(sess) +
        "; state=" + std::to_string(static_cast<int>(sess.state())) +
        "; live writes started=" + std::to_string(f.live_writes.started) +
        ", most in flight at once=" + std::to_string(f.live_writes.max_in_flight) +
        "; elapsed ms=" + std::to_string(elapsed_ms) +
        "; first anomaly: " + (first_anomaly.empty() ? std::string("none") : first_anomaly) + ".";
    std::printf("[ MEASURED ] %s\n", context.c_str());
    std::fflush(stdout);

    EXPECT_EQ(pairs_run, kPairs) << context;
    EXPECT_EQ(same_number, 0U) << "(a) two overlapping sends must not share a MsgSeqNum. "
                               << context;
    EXPECT_EQ(wire_not_in_start_order, 0U)
        << "every pair must be transmitted in the order its sends were started. " << context;
    EXPECT_EQ(numbers_not_in_start_order, 0U)
        << "every pair must take consecutive MsgSeqNums in the order its sends were started. "
        << context;
    EXPECT_EQ(not_retained_as_sent, 0U)
        << "every frame must be retained under the MsgSeqNum it was transmitted with. " << context;
    if (store != StoreKind::none) {
        EXPECT_EQ(f.store_next_out(sess), std::to_string(next_out(sess)))
            << "the store's NextNumOut must agree with the manager's. " << context;
    }
    EXPECT_EQ(next_out(sess), 2U + (2U * kPairs)) << "every send must take one number. " << context;
    EXPECT_LE(f.live_writes.max_in_flight, 1) << "one live write in flight at a time. " << context;
    EXPECT_EQ(sends_failed, 0U) << context;
    EXPECT_EQ(sess.state(), fsm_state::Active) << context;
}

TEST(CallbackSend, OverlappingSends) { run_overlapping_sends(StoreKind::memory); }

TEST(CallbackSend, OverlappingSends_FileStore) { run_overlapping_sends(StoreKind::file); }

TEST(CallbackSend, OverlappingSends_NoStore) { run_overlapping_sends(StoreKind::none); }

TEST(CallbackSend, OverlappingSends_NoStore_LiveWrite) {
    run_overlapping_sends(StoreKind::none, TransportKind::live_suspending_write);
}

// ── The FileStore fixture's io_context, when work on it ends on the pool thread (#602) ──
//
// A job on the fixture's file pool takes a work guard on the fixture's io_context once the
// session is Active, a pump runs a handler to its end while that guard is held, and then the
// job releases the guard and ends: the io_context's last outstanding work reaches zero on the
// pool thread, after the pump has restarted the io_context. A FileStore offload's frame can
// release the work it keeps on the io_context in that order (tests/support/keep_running.hpp).
// The pool has one thread, so the job starts after every earlier offload has returned and its
// release is the last one. The send after it must still complete within the fixture's pump.
// The io_context is read as not stopped before the first pump, as in OffloadPump
// (tests/session/test_598_store_offload.cpp).
TEST(CallbackSend, FileStoreFixture_WorkEndingOnThePoolThread_DoesNotStopTheNextPump) {
    // Before the fixture: the pool's job reads them until the fixture joins its pool.
    std::atomic<bool> holding{false};
    std::atomic<bool> release{false};
    std::atomic<bool> ended{false};
    std::atomic<bool> released_by_the_cell{false};
    Fixture f{ExecKind::io_context, StoreKind::file};
    // After the fixture: lets the job go on every exit, before the fixture joins its pool.
    struct release_on_exit {
        std::atomic<bool>& r;
        ~release_on_exit() { r.store(true); }
    } const release_guard{release};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    const auto payload =
        bytes_of(std::string("35=D\x01"
                             "11=POOL-1\x01"
                             "55=AAA\x01"));

    const auto spin_until = [](auto pred) {
        const auto until = std::chrono::steady_clock::now() + fixpp::test_support::kPumpBudget;
        while (!pred()) {
            if (std::chrono::steady_clock::now() >= until) return false;
            std::this_thread::yield();
        }
        return true;
    };
    asio::post(f.file_pool, [&] {
        auto guard = asio::make_work_guard(f.ioc);
        holding.store(true);
        const auto until = std::chrono::steady_clock::now() + fixpp::test_support::kHoldBound;
        while (!release.load() && std::chrono::steady_clock::now() < until) {
            std::this_thread::yield();
        }
        // False when the job's own bound ended the hold, during the first pump or before it.
        released_by_the_cell.store(release.load());
        guard.reset();
        ended.store(true);
    });
    const bool held = spin_until([&] { return holding.load(); });
    const bool stopped_before_first = f.ioc.stopped();
    bool first = false;
    asio::post(f.ioc, [&first] { first = true; });
    const bool first_ran = f.pump_done([&first] { return first; }, "CallbackSend::pool_work_first");
    release.store(true);
    const bool job_ended = spin_until([&] { return ended.load(); });
    const bool stopped = f.ioc.stopped();

    SendOutcome sent;
    const auto send_started = std::chrono::steady_clock::now();
    asio::co_spawn(sess.executor().underlying(), sess.send(payload), record_into(sent));
    const bool send_done =
        f.pump_done([&sent] { return sent.done; }, "CallbackSend::pool_work_send");
    const auto send_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - send_started)
                             .count();
    const std::string context =
        "held=" + std::to_string(held) +
        " stopped_before_first=" + std::to_string(stopped_before_first) +
        " first_ran=" + std::to_string(first_ran) + " job_ended=" + std::to_string(job_ended) +
        " released_by_the_cell=" + std::to_string(released_by_the_cell.load()) +
        " stopped=" + std::to_string(stopped) + " send: " + describe(sent) +
        " send_ms=" + std::to_string(send_ms);
    std::printf("[ MEASURED ] %s\n", context.c_str());
    std::fflush(stdout);

    ASSERT_TRUE(held && !stopped_before_first && first_ran && job_ended &&
                released_by_the_cell.load())
        << "the path was not exercised: " << context;
    EXPECT_FALSE(stopped) << "the fixture's io_context stopped when the pool thread's work ended. "
                          << context;
    EXPECT_TRUE(send_done && !sent.err && !sent.threw)
        << "the send after it did not complete. " << context;
}

// The same io_context, when work on it ends after run()'s window has returned and before
// run() takes the fixture's guard again. A thread of the cell's own holds a work guard on
// the io_context through the window, so the window runs to its deadline with the call ready;
// the fixture's hook between the window and the re-take then lets that thread release its
// guard, which is then the io_context's last outstanding work. The pump after run() must
// still run a handler posted to it. The thread is not one of the file pool's: the pool has
// one thread, and the call's own offloads run on it.
TEST(CallbackSend, FileStoreFixture_ReleaseBetweenTheWindowAndTheRetake_DoesNotStopTheNextPump) {
    // Before the thread: it reads them until it is joined.
    std::atomic<bool> holding{false};
    std::atomic<bool> release{false};
    std::atomic<bool> ended{false};
    std::atomic<bool> released_by_the_cell{false};
    Fixture f{ExecKind::io_context, StoreKind::file};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    const auto order = peer_frame("D", 2,
                                  "11=PEER-RT\x01"
                                  "54=1\x01"
                                  "55=AAPL\x01");

    const auto spin_until = [](auto pred) {
        const auto until = std::chrono::steady_clock::now() + fixpp::test_support::kPumpBudget;
        while (!pred()) {
            if (std::chrono::steady_clock::now() >= until) return false;
            std::this_thread::yield();
        }
        return true;
    };
    std::jthread holder{[&] {
        auto guard = asio::make_work_guard(f.ioc);
        holding.store(true);
        const auto until = std::chrono::steady_clock::now() + fixpp::test_support::kHoldBound;
        while (!release.load() && std::chrono::steady_clock::now() < until) {
            std::this_thread::yield();
        }
        // False when the thread's own bound ended the hold, inside the window or before it.
        released_by_the_cell.store(release.load());
        guard.reset();
        ended.store(true);
    }};
    // After the thread: lets it go on every exit, before it is joined.
    struct release_on_exit {
        std::atomic<bool>& r;
        ~release_on_exit() { r.store(true); }
    } const release_guard{release};
    const bool held = spin_until([&] { return holding.load(); });

    bool armed = true;
    bool stopped_at_hook = false;
    bool holder_ended = false;
    bool stopped_by_release = false;
    f.between_window_and_retake = [&](bool /*window_ready*/) {
        if (!armed) return;
        armed = false;
        stopped_at_hook = f.ioc.stopped();
        release.store(true);
        holder_ended = spin_until([&] { return ended.load(); });
        stopped_by_release = f.ioc.stopped();
    };
    const auto run_started = std::chrono::steady_clock::now();
    const auto r = f.run(sess.on_inbound_frame(std::span<const std::byte>{order}),
                         "CallbackSend::retake_order");
    f.between_window_and_retake = nullptr;
    const auto window_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now() - run_started)
                               .count();
    const bool stopped_after_run = f.ioc.stopped();

    bool next = false;
    asio::post(f.ioc, [&next] { next = true; });
    const auto next_started = std::chrono::steady_clock::now();
    const bool next_done = f.pump_done([&next] { return next; }, "CallbackSend::retake_next");
    const auto next_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - next_started)
                             .count();
    const std::string context =
        "held=" + std::to_string(held) + " run=" + std::string(r ? "ok" : "error") +
        " window_ms=" + std::to_string(window_ms) +
        " stopped_at_hook=" + std::to_string(stopped_at_hook) +
        " holder_ended=" + std::to_string(holder_ended) +
        " released_by_the_cell=" + std::to_string(released_by_the_cell.load()) +
        " stopped_by_release=" + std::to_string(stopped_by_release) +
        " stopped_after_run=" + std::to_string(stopped_after_run) +
        " next_done=" + std::to_string(next_done) + " next_ms=" + std::to_string(next_ms);
    std::printf("[ MEASURED ] %s\n", context.c_str());
    std::fflush(stdout);

    ASSERT_TRUE(held && r.has_value() && !stopped_at_hook && holder_ended &&
                released_by_the_cell.load() && stopped_by_release)
        << "the path was not exercised: " << context;
    EXPECT_FALSE(stopped_after_run)
        << "run() returned with the fixture's io_context stopped. " << context;
    EXPECT_TRUE(next_done) << "the pump after run() ran nothing. " << context;
}

// How long the next cell's pool job holds the pool's thread before it stops the fixture's
// io_context. The conditions it meets: it is well inside Fixture::kRetakeFenceBound (the
// static_assert below), so run()'s fence waits the job out; and a fence bound shortened
// below it expires before the job's stop() lands, so the stop() lands after run() returns.
constexpr std::chrono::milliseconds kLateStopAfter{500};
static_assert(kLateStopAfter * kGraceOverPumpBound <= Fixture::kRetakeFenceBound,
              "the late-stop cell's job must end well inside run()'s fence bound");

// The same io_context, when a stop() from the job the file pool's thread is running lands
// after run() has taken the fixture's guard again. The model: a job J, posted to the pool
// from the fixture's hook between the window and the re-take, holds the pool's one thread
// for kLateStopAfter and then calls stop() on the io_context. J stands for the job whose
// work-guard release decremented the work count before the re-take and whose stop() comes
// after it (asio::detail::scheduler::work_finished decrements the count, then calls
// stop()). The decrement half is not modelled: the re-take restores the count, so only the
// stop() reaches the fixture. run() must not return while such a stop() can still land, and
// the pump after it must still run a handler posted to it.
TEST(CallbackSend, FileStoreFixture_StopFromThePoolAfterTheRetake_DoesNotStopTheNextPump) {
    // Before the fixture: the pool's job reads them until the fixture joins its pool.
    std::atomic<bool> holding{false};
    std::atomic<bool> stop_sent{false};
    std::atomic<bool> ended{false};
    Fixture f{ExecKind::io_context, StoreKind::file};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    const auto order = peer_frame("D", 2,
                                  "11=PEER-LS\x01"
                                  "54=1\x01"
                                  "55=AAPL\x01");

    const auto spin_until = [](auto pred) {
        const auto until = std::chrono::steady_clock::now() + fixpp::test_support::kPumpBudget;
        while (!pred()) {
            if (std::chrono::steady_clock::now() >= until) return false;
            std::this_thread::yield();
        }
        return true;
    };
    bool armed = true;
    bool hook_ran = false;
    bool held = false;
    f.between_window_and_retake = [&](bool window_ready) {
        if (!armed || !window_ready) return;
        armed = false;
        hook_ran = true;
        asio::post(f.file_pool, [&] {
            holding.store(true);
            std::this_thread::sleep_for(kLateStopAfter);
            f.ioc.stop();
            stop_sent.store(true);
            ended.store(true);
        });
        held = spin_until([&] { return holding.load(); });
    };
    const auto run_started = std::chrono::steady_clock::now();
    const auto r = f.run(sess.on_inbound_frame(std::span<const std::byte>{order}),
                         "CallbackSend::late_stop_order");
    const bool stop_landed_before_return = stop_sent.load();
    f.between_window_and_retake = nullptr;
    const auto run_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - run_started)
                            .count();
    const bool job_ended = spin_until([&] { return ended.load(); });
    const bool stopped_after_job = f.ioc.stopped();

    bool next = false;
    asio::post(f.ioc, [&next] { next = true; });
    const auto next_started = std::chrono::steady_clock::now();
    const bool next_done = f.pump_done([&next] { return next; }, "CallbackSend::late_stop_next");
    const auto next_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - next_started)
                             .count();
    const std::string context =
        "hook_ran=" + std::to_string(hook_ran) + " held=" + std::to_string(held) +
        " run=" + std::string(r ? "ok" : "error") + " run_ms=" + std::to_string(run_ms) +
        " stop_landed_before_return=" + std::to_string(stop_landed_before_return) +
        " job_ended=" + std::to_string(job_ended) +
        " stopped_after_job=" + std::to_string(stopped_after_job) +
        " next_done=" + std::to_string(next_done) + " next_ms=" + std::to_string(next_ms);
    std::printf("[ MEASURED ] %s\n", context.c_str());
    std::fflush(stdout);

    ASSERT_TRUE(hook_ran && held && r.has_value() && job_ended)
        << "the path was not exercised: " << context;
    EXPECT_TRUE(stop_landed_before_return)
        << "run() returned while a stop() of the pool's job could still land. " << context;
    EXPECT_FALSE(stopped_after_job)
        << "the fixture's io_context was left stopped by the pool's job. " << context;
    EXPECT_TRUE(next_done) << "the pump after run() ran nothing. " << context;
}

namespace {

// The margin of every real-time hold-up in the setup cells that has a deadline to outlast:
// the test's thread can be descheduled for up to this long between the deadline and the
// check after it, and the miss stays a miss. Each hold-up is its deadline plus this margin
// and no more, because every one is paid in real time on every run of the binary.
constexpr std::chrono::milliseconds kSetupMargin = Fixture::kRunWindow / 5;
// How long a setup cell holds up a store job its window waits on.
constexpr std::chrono::milliseconds kSetupJobDelay = Fixture::kRunWindow + kSetupMargin;
static_assert(kSetupJobDelay > Fixture::kRunWindow + fixpp::test_support::kPumpSlice,
              "the held job must outlast the window and its grace");
// How long the blocked-make cell's make() sleeps. make() runs on the window's own thread, so
// descheduling cannot end the window before make() returns, and no kSetupMargin is needed;
// the few milliseconds keep a sleep that steady_clock reads as a hair short past the window.
constexpr std::chrono::milliseconds kMakePastTheWindow =
    Fixture::kRunWindow + std::chrono::milliseconds{5};
// How much longer than its hold-ups a recovered setup cell may take, from the window's start
// to ready, for the work around them on a slow lane. A setup wait that pumped out its whole
// budget instead of stopping at ready falls outside it.
constexpr std::chrono::milliseconds kSetupBandSlack = 4 * Fixture::kRunWindow;
static_assert((kSetupJobDelay + kSetupBandSlack) * 2 <= fixpp::test_support::kPumpBudget,
              "the band must exclude a setup wait that pumps its whole budget");

// Gives `cfg` a FileStore in `f.file_dir` behind a gate in its fourth mode: after the gate's
// arm(), the next job handed to the file executor sleeps for `by` before it runs.
std::shared_ptr<FileGate> delay_a_store_job(Fixture& f, SessionConfig& cfg,
                                            std::chrono::milliseconds by) {
    auto gate = std::make_shared<FileGate>(f.file_pool, FileGate::Mode::delays_the_first_job, by);
    gate->log->start();
    FileStore::Config fc;
    fc.directory = f.file_dir;
    fc.max_frame_bytes = 4096;
    fc.file_io_executor = GatedFileExecutor{.inner = f.file_pool.get_executor(), .gate = gate};
    cfg.store_factory = std::make_shared<FileStoreFactory>(fc);
    return gate;
}

// A store factory in front of another, whose make() sleeps for `by` on the thread that calls
// it before it delegates. Session::open() calls make() inline on the session's executor, so
// the sleep blocks the io_context that run()'s window is running, as a FileStore's open
// scan does while it syncs the log to disk.
class SlowMakeStoreFactory final : public fixpp::session::MessageStoreFactory {
public:
    SlowMakeStoreFactory(std::shared_ptr<fixpp::session::MessageStoreFactory> inner,
                         std::chrono::milliseconds by)
        : inner_{std::move(inner)}, by_{by} {}
    // Set by make(): how often it ran, and whether the last call ran on this thread.
    std::atomic<int> makes{0};
    std::atomic<bool> made_on_the_constructing_thread{false};

    [[nodiscard]] bool yields_persistent_store() const noexcept override {
        return inner_->yields_persistent_store();
    }
    [[nodiscard]] expected_t<std::unique_ptr<MessageStore>> make(
        std::string_view sender, std::string_view target, std::pmr::memory_resource* mr,
        std::size_t max_store_memory_bytes,
        asio::any_io_executor file_io_executor) noexcept override {
        makes.fetch_add(1);
        made_on_the_constructing_thread.store(std::this_thread::get_id() == constructed_on_);
        std::this_thread::sleep_for(by_);
        return inner_->make(sender, target, mr, max_store_memory_bytes,
                            std::move(file_io_executor));
    }

private:
    std::shared_ptr<fixpp::session::MessageStoreFactory> inner_;
    std::chrono::milliseconds by_;
    std::thread::id constructed_on_ = std::this_thread::get_id();
};

// The fixture's window misses, then the gate's events.
std::string describe(const Fixture& f, const FileGate& gate) {
    std::string out = std::to_string(f.window_misses.size()) + " window miss(es)";
    for (const auto& m : f.window_misses) {
        out += "; site=" + m.site + " window_ms=" + std::to_string(m.window_ms) +
               " window_stopped=" + std::to_string(m.window_stopped) +
               " ready_ms=" + (m.ready_ms ? std::to_string(*m.ready_ms) : std::string("none")) +
               " to_ready_ms=" +
               (m.to_ready_ms ? std::to_string(*m.to_ready_ms) : std::string("none")) +
               " recovered=" + std::to_string(m.recovered);
    }
    out += "; gate:";
    for (const auto& e : gate.log->events()) out += " [" + e + "]";
    return out;
}

// What a setup cell asserts of the one miss it causes at `site`, where `held` says the cell's
// hold-ups ran once and `held_ms` is their total: there is exactly one miss at `site`; the
// window ran its whole length and was not stopped, the call became ready within the setup
// wait, the time from the window's start to ready is at least `held_ms` and less than
// kSetupBandSlack more, and run() went on to take the fixture's guard again. A miss at another
// setup site, which a slow disk can cause on its own, must have recovered: a failed one fails
// the cell. Prints the cell's context line first.
void expect_one_recovered_setup_miss(const Fixture& f, const FileGate& gate, bool held,
                                     std::chrono::milliseconds held_ms, const char* site,
                                     bool active, const std::string& prefix) {
    const std::string context =
        prefix + " active=" + std::to_string(active) + " " + describe(f, gate);
    std::printf("[ MEASURED ] %s\n", context.c_str());
    std::fflush(stdout);
    const auto at_site = [site](const Fixture::WindowMiss& m) { return m.site == site; };
    const auto it = std::find_if(f.window_misses.begin(), f.window_misses.end(), at_site);
    ASSERT_TRUE(held && it != f.window_misses.end()) << "the path was not exercised: " << context;
    const Fixture::WindowMiss& m = *it;
    EXPECT_EQ(std::count_if(f.window_misses.begin(), f.window_misses.end(), at_site), 1) << context;
    for (const auto& other : f.window_misses) {
        if (other.site != site) {
            EXPECT_TRUE(other.recovered)
                << "a miss at " << other.site << " did not recover. " << context;
        }
    }
    EXPECT_FALSE(m.window_stopped) << context;
    EXPECT_GE(m.window_ms, Fixture::kRunWindow.count())
        << "the window returned before its end. " << context;
    EXPECT_TRUE(m.recovered && m.to_ready_ms.has_value())
        << "the setup wait did not recover from the miss. " << context;
    if (m.to_ready_ms) {
        EXPECT_GE(*m.to_ready_ms, held_ms.count()) << context;
        EXPECT_LT(*m.to_ready_ms, (held_ms + kSetupBandSlack).count()) << context;
    }
    EXPECT_TRUE(active) << "setup: session did not reach Active. " << context;
    EXPECT_TRUE(f.keep.has_value())
        << "run() did not take the fixture's guard again after the setup wait. " << context;
}

}  // namespace

// fixpp#602 / fixpp#640: a FileStore cell's setup open() whose work outlasts run()'s window
// by blocking the thread the window runs on. The FileStore's factory sleeps past the window
// inside make(), which open() calls inline, so the window's run_for cannot return before
// make() does, and the Logon's store job is handed to the pool after the window. That job is
// held up by kSetupMargin, so the window's one-slice grace cannot cover it on a fast disk.
// The setup must still reach Active, by waiting past the window.
TEST(CallbackSend, FileStoreFixture_SetupOpenBlockedPastTheWindow_IsWaitedFor) {
    Fixture f{ExecKind::io_context, StoreKind::file};
    auto cfg = f.cfg();
    const auto gate = delay_a_store_job(f, cfg, kSetupMargin);
    const auto slow = std::make_shared<SlowMakeStoreFactory>(cfg.store_factory, kMakePastTheWindow);
    cfg.store_factory = slow;
    Session sess{f.engine, cfg};
    gate->arm();
    const bool active = f.open_to_active(sess);
    expect_one_recovered_setup_miss(
        f, *gate,
        slow->makes.load() == 1 && slow->made_on_the_constructing_thread.load() && gate->acted(),
        kMakePastTheWindow + kSetupMargin, "CallbackSend::open", active,
        "makes=" + std::to_string(slow->makes.load()) + " made_on_the_test_thread=" +
            std::to_string(slow->made_on_the_constructing_thread.load()));
}

// The same for the setup's peer Logon, its store job held up on the file pool past an
// on-time window. The gate is armed after open()'s run has returned, so the job held up is
// the first one handed over after that: one of the inbound Logon's.
TEST(CallbackSend, FileStoreFixture_SetupLogonPastTheWindow_IsWaitedFor) {
    Fixture f{ExecKind::io_context, StoreKind::file};
    auto cfg = f.cfg();
    const auto gate = delay_a_store_job(f, cfg, kSetupJobDelay);
    Session sess{f.engine, cfg};
    bool active = false;
    if (f.run_setup(sess.open(), "CallbackSend::open")) {
        gate->arm();
        active = f.run_setup(sess.on_inbound_frame(std::span<const std::byte>{f.peer_logon}),
                             "CallbackSend::logon") &&
                 sess.state() == fsm_state::Active;
    }
    expect_one_recovered_setup_miss(f, *gate, gate->acted(), kSetupJobDelay, "CallbackSend::logon",
                                    active, "logon");
}

namespace {

// The setup-wait budget of the next cell, and the delay of its held job: the job outlasts
// the window and the budget together by kSetupMargin, and ends inside the drain's quiesce
// budget, so the drain after the miss ends after it.
constexpr std::chrono::milliseconds kShortSetupBudget = fixpp::test_support::kPumpSlice;
constexpr std::chrono::milliseconds kPastTheShortBudget =
    Fixture::kRunWindow + kShortSetupBudget + kSetupMargin;
static_assert(kPastTheShortBudget < fixpp::test_support::kQuiesceBudget,
              "a drain after a miss must outlast the held store job");
static_assert(kPastTheShortBudget < Fixture::kRetakeFenceBound,
              "a held job must end inside run()'s fence bound");
// How long the stopping cell's pool job waits before it stops the fixture's io_context:
// well inside the window, so the window returns before its end. The store job queued behind
// it is then held up by kSetupMargin, past the stop and the grace after it.
constexpr std::chrono::milliseconds kStopInsideTheWindow = kSetupMargin;
static_assert(kStopInsideTheWindow * 2 < Fixture::kRunWindow,
              "the stop must land well inside the window");

// Writes every failure the death-test child's test has recorded to stderr, which is what
// EXPECT_EXIT reads: the failure reports themselves, not a text the child wrote for them.
// gtest does not forward events to listeners in a death-test child, so the child reads its
// test's result instead.
void echo_failures_to_stderr() {
    const ::testing::TestInfo* info = ::testing::UnitTest::GetInstance()->current_test_info();
    if (info == nullptr) return;
    const ::testing::TestResult* result = info->result();
    for (int i = 0; i < result->total_part_count(); ++i) {
        const ::testing::TestPartResult& r = result->GetTestPartResult(i);
        if (r.failed()) std::fprintf(stderr, "child failure: %s\n", r.message());
    }
    std::fflush(stderr);
}

// The exit code of the next cells' children: 0 when the setup open() missed its window once,
// did not recover, failed, and reported a failure; 2 when `exercised` is false or the miss
// was not that one; 3 when no failure was reported; 4 when the setup recovered or the
// session reached Active.
int setup_miss_verdict(const Fixture& f, const FileGate& gate, bool active, bool exercised,
                       const std::string& prefix) {
    const bool reported = ::testing::Test::HasNonfatalFailure();
    echo_failures_to_stderr();
    const std::string context = prefix + " active=" + std::to_string(active) +
                                " reported=" + std::to_string(reported) + " " + describe(f, gate);
    std::fprintf(stderr, "child: %s\n", context.c_str());
    std::fflush(stderr);
    if (!exercised || !gate.acted() || f.window_misses.size() != 1 ||
        f.window_misses.front().site != "CallbackSend::open") {
        return 2;
    }
    if (!reported) return 3;
    if (active || f.window_misses.front().recovered) return 4;
    return 0;
}

// A child: the held store job outlasts the window and the setup wait's budget together.
int setup_miss_past_the_budget() {
    Fixture f{ExecKind::io_context, StoreKind::file};
    f.setup_extension_budget = kShortSetupBudget;
    auto cfg = f.cfg();
    const auto gate = delay_a_store_job(f, cfg, kPastTheShortBudget);
    Session sess{f.engine, cfg};
    gate->arm();
    const bool active = f.open_to_active(sess);
    return setup_miss_verdict(f, *gate, active, true, "past_the_budget");
}

// A child: a pool job stops the io_context inside the window while the held store job is
// pending, so the window returns early with the call not ready.
int setup_miss_window_returns_early() {
    // Before the fixture: the pool's job writes it until the fixture joins its pool.
    std::atomic<bool> stopped_by_the_job{false};
    Fixture f{ExecKind::io_context, StoreKind::file};
    auto cfg = f.cfg();
    const auto gate = delay_a_store_job(f, cfg, kSetupMargin);
    Session sess{f.engine, cfg};
    // The job takes the pool's one thread, so the held store job queues behind it.
    asio::post(f.file_pool, [&] {
        std::this_thread::sleep_for(kStopInsideTheWindow);
        f.ioc.stop();
        stopped_by_the_job.store(true);
    });
    gate->arm();
    const bool active = f.open_to_active(sess);
    // A forced miss (FIXPP_FORCE_WINDOW_MISS) does not run the window, so the job's stop()
    // can land in the drain instead and end it with the open still waiting on the held job.
    // The held job and what it completes run here before the fixture goes.
    (void)fixpp::test_support::pump_until(
        f.ioc, [&] { return gate->ended.load() >= 1; }, fixpp::test_support::kPumpBudget,
        fixpp::test_support::kPumpSlice);
    f.ioc.restart();
    f.ioc.run_for(Fixture::kRunWindow);
    const bool early =
        !f.window_misses.empty() && f.window_misses.front().window_ms < Fixture::kRunWindow.count();
    return setup_miss_verdict(
        f, *gate, active, stopped_by_the_job.load() && early,
        "window_returns_early stopped_by_the_job=" + std::to_string(stopped_by_the_job.load()));
}

// Runs `child` as a death-test child, which must exit 0 and must have reported the setup
// open()'s window miss: the child is its own process, so the failure it reports there does
// not fail the cell.
void expect_the_setup_miss_reported(int (*child)()) {
    // NOLINTNEXTLINE(concurrency-mt-unsafe): the death-test child's verdict is its exit code
    EXPECT_EXIT(
        std::exit(child()), ::testing::ExitedWithCode(0),
        ::testing::AllOf(::testing::HasSubstr("was not ready when its preserved window returned"),
                         ::testing::HasSubstr("Site: CallbackSend::open")));
}

}  // namespace

// fixpp#602 / fixpp#640: a setup wait must not hide a call that does not complete. The miss
// must still be reported, and the setup must fail, when the held store job outlasts the
// window and the setup wait's budget together.
TEST(CallbackSend, FileStoreFixture_SetupPastTheExtension_StillReportsTheMiss) {
    expect_the_setup_miss_reported(&setup_miss_past_the_budget);
}

// The same for a window that returns before its end because the io_context was stopped,
// with the call not ready: a setup wait must not recover from it either.
TEST(CallbackSend, FileStoreFixture_SetupWindowReturningEarly_StillReportsTheMiss) {
    expect_the_setup_miss_reported(&setup_miss_window_returns_early);
}

// ── The close cells ──────────────────────────────────────────────────────────
//
// A callback of an Active session starts Session::close, or starts a send whose
// own toApp throws, which makes Session::send await a terminal close. The arms
// and what each asserts: `.specify/563-564-callback-send.md` §3, "The arms every
// close cell has" and the rows of "Cells that must turn".

const char* name_of(fsm_state s) {
    switch (s) {
        case fsm_state::NotConnected:
            return "NotConnected";
        case fsm_state::LogonSent:
            return "LogonSent";
        case fsm_state::LogonReceived:
            return "LogonReceived";
        case fsm_state::Active:
            return "Active";
        case fsm_state::LogoutSent:
            return "LogoutSent";
        case fsm_state::Disconnected:
            return "Disconnected";
    }
    return "unknown";
}

// The lifecycle of Session's close model, by the value
// session_test_access::lifecycle_value returns.
const char* lifecycle_name(int value) {
    switch (value) {
        case 0:
            return "never_opened";
        case 1:
            return "open";
        case 2:
            return "closing";
        case 3:
            return "closed_drained";
        default:
            return "unknown";
    }
}

// The session's FSM state and lifecycle, read together.
std::string where_is(const Session& s) {
    return std::string(name_of(s.state())) + " " +
           lifecycle_name(session_test_access::lifecycle_value(s));
}

// MsgType(35), MsgSeqNum(34) and, where the frame has one, ClOrdID(11).
std::string brief(std::string_view frame) {
    std::string out = "35=" + field(frame, 35) + " 34=" + field(frame, 34);
    if (const std::string id = field(frame, 11); !id.empty()) out += " 11=" + id;
    return out;
}

// The last outbound MsgSeqNum a close cell reads from the store.
constexpr seqnum_t kRetainedThrough = 4;

// What one arm of a close cell must show. Each TEST spells its arm's values out.
struct CloseExpect {
    // In the order they happen, each followed by the session's FSM state and
    // lifecycle at that moment: the starting callback's return, onLogout, every
    // transmit, the completion of the operation the callback started and the
    // completion of the operation that called the callback.
    std::vector<std::string> order;
    // Every toApp and toAdmin other than the starting callback, in order, each
    // followed by the session's FSM state and lifecycle on its entry.
    std::vector<std::string> callbacks;
    // The result of the operation that called the callback, and of the one the
    // callback started. Empty: success.
    std::optional<error> outer;
    std::optional<error> started;
    // The frames transmitted after the Logon exchange.
    std::vector<std::string> wire;
    // What the store returns for each outbound MsgSeqNum from 1 to
    // kRetainedThrough. Empty: the session has no store.
    std::vector<std::string> retained;
    // The manager's next numbers.
    seqnum_t next_out = 0;
    seqnum_t next_in = 0;
    // The store's next numbers. Empty: not asserted. The inbound one is asserted
    // on a FileStore, where the session persists the inbound advance, and in the
    // reset_on_disconnect arms, whose subject is what the reset left in the store.
    std::optional<seqnum_t> store_next_out;
    std::optional<seqnum_t> store_next_in;
    // On the live transport: the writes begun after the transport's close(), and
    // how many of them the transport refused.
    std::size_t writes_after_close = 0;
    std::size_t writes_refused = 0;
};

// The recorder of a close cell. The cell's hooks call it; check_close_arm()
// compares what it holds with the arm's CloseExpect.
struct CloseCell {
    Fixture& f;     // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members)
    Session& sess;  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members)
    std::size_t wire_before;
    std::vector<std::string> order;
    std::vector<std::string> callbacks;
    int on_logout_calls = 0;
    int logout_to_admin_calls = 0;
    // The manager's next outbound number, read inside onLogout. In a cell whose close
    // emits a Logout it says whether onLogout ran before that Logout was numbered, and
    // so before its store call.
    std::optional<seqnum_t> next_out_at_on_logout;
    // The operation that called the starting callback, and the one it started.
    SendOutcome outer;
    SendOutcome started;
    // Read inside the starting callback, after the co_spawn that starts the
    // operation returned.
    struct Inside {
        bool read = false;
        std::string state;
        std::string lifecycle;
        int on_logout_calls = 0;
        int logout_to_admin_calls = 0;
        bool started_completed = false;
    } inside;

    CloseCell(Fixture& fixture, Session& session)
        : f(fixture), sess(session), wire_before(fixture.wire.size()) {}
    CloseCell(const CloseCell&) = delete;
    CloseCell& operator=(const CloseCell&) = delete;

    void note(const std::string& what) { order.push_back(what + " [" + where_is(sess) + "]"); }
    void callback(const std::string& what) {
        callbacks.push_back(what + " [" + where_is(sess) + "]");
    }
    void transmitted(const std::string& frame) { note("transmit " + brief(frame)); }
    void lifecycle_callback(const char* name) {
        if (std::string_view{name} != "onLogout") return;
        ++on_logout_calls;
        next_out_at_on_logout = session_test_access::seqnum_mgr(sess).next_outbound_unsafe();
        note("onLogout");
    }
    // A toAdmin other than the starting callback.
    void to_admin(std::string_view msg_type) {
        if (msg_type == "5") ++logout_to_admin_calls;
        callback("toAdmin 35=" + std::string(msg_type));
    }
    void read_inside_callback() {
        inside.read = true;
        inside.state = name_of(sess.state());
        inside.lifecycle = lifecycle_name(session_test_access::lifecycle_value(sess));
        inside.on_logout_calls = on_logout_calls;
        inside.logout_to_admin_calls = logout_to_admin_calls;
        inside.started_completed = started.done;
    }
    // What had not completed when the cell's pump reached its bound. The cell
    // records it before it drains, because the drain completes what it cancels.
    std::string pending_at_the_bound;
    void record_pending() {
        pending_at_the_bound =
            std::string(outer.done ? "" : "the operation that called the callback had not; ") +
            (started.done ? "" : "the operation the callback started had not; ");
    }
    // A completion handler that records the outcome into `o` and notes
    // "<what> completes".
    auto completes(SendOutcome& o, const char* what) {
        return [this, &o, what](std::exception_ptr ep, expected_t<void> r) {
            record_into(o)(ep, std::move(r));
            note(std::string(what) + " completes");
        };
    }
};

std::string literal(const std::vector<std::string>& v) {
    std::string out = "{";
    for (const auto& e : v) out += (out.size() > 1 ? ", \"" : "\"") + e + "\"";
    return out + "}";
}

std::string literal(const std::optional<seqnum_t>& v) { return v ? std::to_string(*v) : "{}"; }

// The store's next number in one direction. Empty: the session has no store,
// or the read failed.
std::optional<seqnum_t> store_next(Fixture& f, Session& s, direction_t dir) {
    MessageStore* store = session_test_access::store(s);
    if (store == nullptr) return std::nullopt;
    const auto r = f.run(store->next_seqnum(dir, false), "CallbackSend::close_cell_store_next");
    if (!r) return std::nullopt;
    return *r;
}

// What the store returns for each outbound MsgSeqNum from 1 to kRetainedThrough:
// the frame, "none" where the store reports that it holds no frame under that
// number, or the read's error. Empty when the session has no store. `full`
// receives the frames' bytes, one entry per number.
std::vector<std::string> retained_frames(Fixture& f, Session& s, std::vector<std::string>& full) {
    std::vector<std::string> out;
    if (session_test_access::store(s) == nullptr) return out;
    for (seqnum_t seq = 1; seq <= kRetainedThrough; ++seq) {
        const Retained got = f.retained(s, seq);
        full.emplace_back(got.frames.size() == 1 ? got.frames.front() : std::string{});
        if (!got.status) {
            out.push_back(got.status.error() == error::store_seqnum_gap
                              ? "none"
                              : "error " + std::to_string(static_cast<int>(got.status.error())));
        } else if (got.frames.size() == 1) {
            out.push_back(brief(got.frames.front()));
        } else {
            out.push_back(std::to_string(got.frames.size()) + " frames");
        }
    }
    return out;
}

// The assertions every arm of a close cell makes. `callback` names the starting
// callback; `completed` says whether the cell's pump saw both operations
// complete within its bound.
void check_close_arm(CloseCell& cell, const CloseExpect& want, const char* callback, bool completed,
                     const std::string& context) {
    Fixture& f = cell.f;
    Session& sess = cell.sess;
    const bool has_store = session_test_access::store(sess) != nullptr;

    std::vector<std::string> retained_full;
    const std::vector<std::string> retained = retained_frames(f, sess, retained_full);
    const std::optional<seqnum_t> store_out = store_next(f, sess, direction_t::outbound);
    const std::optional<seqnum_t> store_in = store_next(f, sess, direction_t::inbound);
    // The wire, the order and the state are read after the store reads: those
    // run the io_context, so an event that arrives after both operations
    // completed is read too.
    const std::vector<std::string> wire_full(
        f.wire.begin() + static_cast<std::ptrdiff_t>(cell.wire_before), f.wire.end());
    std::vector<std::string> wire;
    // NOLINTNEXTLINE(performance-inefficient-vector-operation): test bookkeeping, built once
    for (const auto& frame : wire_full) wire.push_back(brief(frame));
    const std::string at_the_end = where_is(sess);

    const std::string reading =
        std::string("starting callback: ") + callback +
        "; inside it after the start: " + cell.inside.state + " " + cell.inside.lifecycle +
        ", onLogout calls " + std::to_string(cell.inside.on_logout_calls) +
        ", Logout toAdmin calls " + std::to_string(cell.inside.logout_to_admin_calls) +
        ", the started operation " +
        (cell.inside.started_completed ? "completed" : "not completed") +
        "; at the end: " + at_the_end + "; .order = " + literal(cell.order) +
        ", .callbacks = " + literal(cell.callbacks) + ", .outer = " + describe(cell.outer) +
        ", .started = " + describe(cell.started) + ", .wire = " + literal(wire) +
        ", .retained = " + literal(retained) + ", .next_out = " + std::to_string(next_out(sess)) +
        ", .next_in = " + std::to_string(next_in(sess)) +
        ", .store_next_out = " + literal(store_out) + ", .store_next_in = " + literal(store_in) +
        ", .writes_after_close = " + std::to_string(f.live_writes.begun_after_close) +
        ", .writes_refused = " + std::to_string(f.live_writes.refused_after_close) +
        "; transport close() calls " + std::to_string(f.live_writes.closes) +
        ", live writes started " + std::to_string(f.live_writes.started) + ", most in flight " +
        std::to_string(f.live_writes.max_in_flight) + ". " + context;
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);

    ASSERT_TRUE(cell.inside.read) << "PATH NOT DRIVEN: " << callback
                                  << " did not start the operation. " << reading;
    EXPECT_TRUE(completed) << "both operations must complete within the pump's bound; "
                           << cell.pending_at_the_bound << reading;

    EXPECT_EQ(cell.inside.lifecycle, "open")
        << "inside the callback after the start, the lifecycle is open. " << reading;
    EXPECT_EQ(cell.inside.state, "Active")
        << "inside the callback after the start, the session is Active. " << reading;
    EXPECT_EQ(cell.inside.on_logout_calls, 0)
        << "inside the callback after the start, onLogout has not run. " << reading;
    EXPECT_EQ(cell.inside.logout_to_admin_calls, 0)
        << "inside the callback after the start, the Logout's toAdmin has not run. " << reading;
    EXPECT_FALSE(cell.inside.started_completed)
        << "inside the callback after the start, the operation it started has not completed. "
        << reading;

    EXPECT_EQ(cell.order, want.order)
        << "the order of the starting callback's return, onLogout, each transmit and the two "
           "completions, each with the session's FSM state and lifecycle at that moment. "
        << reading;
    EXPECT_EQ(cell.callbacks, want.callbacks)
        << "the other toApp and toAdmin calls, each with the session's FSM state and lifecycle "
           "on its entry. "
        << reading;
    EXPECT_EQ(at_the_end, "Disconnected closed_drained")
        << "at the end the session is closed. " << reading;

    EXPECT_TRUE(cell.outer.done && !cell.outer.threw)
        << "the operation that called the callback must complete without throwing. " << reading;
    EXPECT_EQ(cell.outer.err, want.outer)
        << "the result of the operation that called the callback. " << reading;
    EXPECT_TRUE(cell.started.done && !cell.started.threw)
        << "the operation the callback started must complete without throwing. " << reading;
    EXPECT_EQ(cell.started.err, want.started)
        << "the result of the operation the callback started. " << reading;

    EXPECT_EQ(wire, want.wire) << "what was transmitted. " << reading;
    EXPECT_EQ(has_store, !want.retained.empty())
        << "the arm's values and the session disagree on whether there is a store. " << reading;
    EXPECT_EQ(retained, want.retained) << "what the store retained. " << reading;
    if (has_store) {
        // A transmitted frame is retained byte for byte under its own number.
        for (const auto& frame : wire_full) {
            const seqnum_t seq = seq_of(frame);
            ASSERT_TRUE(seq >= 1 && seq <= kRetainedThrough)
                << "a transmitted frame carries a MsgSeqNum outside the range read. " << reading;
            EXPECT_EQ(retained_full[seq - 1], frame)
                << "the store's frame under outbound 34=" << seq
                << " is not the frame transmitted with that number. " << reading;
        }
    }
    EXPECT_EQ(next_out(sess), want.next_out) << "the manager's next outbound number. " << reading;
    EXPECT_EQ(next_in(sess), want.next_in) << "the manager's next inbound number. " << reading;
    if (has_store) {
        EXPECT_EQ(store_out, want.store_next_out)
            << "the store's next outbound number. " << reading;
    }
    if (want.store_next_in) {
        EXPECT_EQ(store_in, want.store_next_in) << "the store's next inbound number. " << reading;
    }
    EXPECT_EQ(f.live_writes.begun_after_close, want.writes_after_close)
        << "the writes begun after the transport's close(). " << reading;
    EXPECT_EQ(f.live_writes.refused_after_close, want.writes_refused)
        << "the writes the transport refused. " << reading;
    EXPECT_LE(f.live_writes.max_in_flight, 1) << "one live write in flight at a time. " << reading;
}

enum class FromAppReturns { ok, reject };

// fromApp for an inbound 35=D starts a send whose toApp throws, so the send
// awaits a terminal close while fromApp is on the stack.
void run_nested_to_app_throws(StoreKind store, FromAppReturns from_app_returns,
                              TransportKind transport, const CloseExpect& expect) {
    Fixture f{ExecKind::io_context, store};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);
    ASSERT_EQ(sess.state(), fsm_state::Active) << "setup: session left Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";
    ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";

    const auto ex = sess.executor().underlying();
    const auto reply = bytes_of(kPayloadOne);
    CloseCell cell{f, sess};
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    bool in_from_app = false;
    std::optional<bool> throwing_to_app_inside_from_app;

    f.app->on_from_app = [&] {
        in_from_app = true;
        // A build with asserts may stop inside the co_spawn; these two lines
        // bracket it.
        std::fprintf(stderr, "[ B41 ] fromApp: starting Session::send\n");
        asio::co_spawn(ex, sess.send(reply), cell.completes(cell.started, "send"));
        std::fprintf(stderr, "[ B41 ] fromApp: co_spawn returned\n");
        cell.read_inside_callback();
        cell.note("fromApp returns");
        in_from_app = false;
    };
    f.app->on_to_app = [&] {
        if (throwing_to_app_inside_from_app.has_value()) {
            cell.callback("toApp");
            return;
        }
        throwing_to_app_inside_from_app = in_from_app;
        cell.callback("toApp throws");
        throw std::runtime_error{"B41: toApp throws"};
    };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_to_admin = [&](std::string_view msg_type) { cell.to_admin(msg_type); };
    if (from_app_returns == FromAppReturns::reject) {
        f.app->from_app_result = std::unexpected(error::session_invalid_argument);
    }

    const auto inbound = peer_frame("D", 2,
                                    "11=PEER-1\x01"
                                    "54=1\x01"
                                    "55=AAPL\x01");
    asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{inbound}),
                   cell.completes(cell.outer, "on_inbound_frame"));
    // Bounded: a call that does not complete is reported below, not waited for.
    const auto all_done = [&] {
        return cell.outer.done && (cell.started.done || f.app->from_app_calls == 0);
    };
    const bool completed = fixpp::test_support::pump_until(f.ioc, all_done, std::chrono::seconds{5},
                                                           fixpp::test_support::kPumpSlice,
                                                           "CallbackSend::nested_to_app_throws");
    if (!completed) {
        cell.record_pending();
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                        "CallbackSend::nested_to_app_throws");
    }

    const std::string classification = !throwing_to_app_inside_from_app.has_value() ? "never ran"
                                       : *throwing_to_app_inside_from_app           ? "nested"
                                                                                    : "deferred";
    const std::string context =
        "The send's toApp that throws: " + classification + "; fromApp returned " +
        (from_app_returns == FromAppReturns::reject ? "an error" : "success") + ".";
    ASSERT_EQ(f.app->from_app_calls, 1)
        << "PATH NOT DRIVEN: the inbound 35=D did not reach fromApp. " << context;
    ASSERT_EQ(classification, "nested")
        << "PATH NOT DRIVEN: the send's toApp must run, and throw, while fromApp is on the "
           "stack. "
        << context;
    check_close_arm(cell, expect, "fromApp", completed, context);
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows) {
    run_nested_to_app_throws(StoreKind::memory, FromAppReturns::ok, TransportKind::sync_capture,
                             CloseExpect{.order = {"fromApp returns [Active open]",
                                                   "on_inbound_frame completes [Active open]",
                                                   "onLogout [Disconnected closing]",
                                                   "send completes [Disconnected closed_drained]"},
                                         .callbacks = {"toApp throws [Active open]"},
                                         .outer = {},
                                         .started = error::app_callback_threw,
                                         .wire = {},
                                         .retained = {"35=A 34=1", "none", "none", "none"},
                                         .next_out = 2,
                                         .next_in = 3,
                                         .store_next_out = 2,
                                         .store_next_in = {},
                                         .writes_after_close = 0,
                                         .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_LiveWrite) {
    run_nested_to_app_throws(StoreKind::memory, FromAppReturns::ok,
                             TransportKind::live_suspending_write,
                             CloseExpect{.order = {"fromApp returns [Active open]",
                                                   "on_inbound_frame completes [Active open]",
                                                   "onLogout [Disconnected closing]",
                                                   "send completes [Disconnected closed_drained]"},
                                         .callbacks = {"toApp throws [Active open]"},
                                         .outer = {},
                                         .started = error::app_callback_threw,
                                         .wire = {},
                                         .retained = {"35=A 34=1", "none", "none", "none"},
                                         .next_out = 2,
                                         .next_in = 3,
                                         .store_next_out = 2,
                                         .store_next_in = {},
                                         .writes_after_close = 0,
                                         .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_NoStore) {
    run_nested_to_app_throws(StoreKind::none, FromAppReturns::ok, TransportKind::sync_capture,
                             CloseExpect{.order = {"fromApp returns [Active open]",
                                                   "on_inbound_frame completes [Active open]",
                                                   "onLogout [Disconnected closing]",
                                                   "send completes [Disconnected closed_drained]"},
                                         .callbacks = {"toApp throws [Active open]"},
                                         .outer = {},
                                         .started = error::app_callback_threw,
                                         .wire = {},
                                         .retained = {},
                                         .next_out = 2,
                                         .next_in = 3,
                                         .store_next_out = {},
                                         .store_next_in = {},
                                         .writes_after_close = 0,
                                         .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_NoStore_LiveWrite) {
    run_nested_to_app_throws(StoreKind::none, FromAppReturns::ok,
                             TransportKind::live_suspending_write,
                             CloseExpect{.order = {"fromApp returns [Active open]",
                                                   "on_inbound_frame completes [Active open]",
                                                   "onLogout [Disconnected closing]",
                                                   "send completes [Disconnected closed_drained]"},
                                         .callbacks = {"toApp throws [Active open]"},
                                         .outer = {},
                                         .started = error::app_callback_threw,
                                         .wire = {},
                                         .retained = {},
                                         .next_out = 2,
                                         .next_in = 3,
                                         .store_next_out = {},
                                         .store_next_in = {},
                                         .writes_after_close = 0,
                                         .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_FileStore) {
    run_nested_to_app_throws(
        StoreKind::file, FromAppReturns::ok, TransportKind::sync_capture,
        CloseExpect{.order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                              "send completes [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {"toApp throws [Active open]"},
                    .outer = {},
                    .started = error::app_callback_threw,
                    .wire = {},
                    .retained = {"35=A 34=1", "none", "none", "none"},
                    .next_out = 2,
                    .next_in = 3,
                    .store_next_out = 2,
                    .store_next_in = 3,
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_FileStore_LiveWrite) {
    run_nested_to_app_throws(
        StoreKind::file, FromAppReturns::ok, TransportKind::live_suspending_write,
        CloseExpect{.order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                              "send completes [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {"toApp throws [Active open]"},
                    .outer = {},
                    .started = error::app_callback_threw,
                    .wire = {},
                    .retained = {"35=A 34=1", "none", "none", "none"},
                    .next_out = 2,
                    .next_in = 3,
                    .store_next_out = 2,
                    .store_next_in = 3,
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_FromAppRejects) {
    run_nested_to_app_throws(
        StoreKind::memory, FromAppReturns::reject, TransportKind::sync_capture,
        CloseExpect{.order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                              "send completes [Disconnected closed_drained]",
                              "transmit 35=j 34=2 [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {"toApp throws [Active open]", "toApp [Active open]"},
                    .outer = {},
                    .started = error::app_callback_threw,
                    .wire = {"35=j 34=2"},
                    .retained = {"35=A 34=1", "35=j 34=2", "none", "none"},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = 3,
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_FromAppRejects_LiveWrite) {
    run_nested_to_app_throws(
        StoreKind::memory, FromAppReturns::reject, TransportKind::live_suspending_write,
        CloseExpect{.order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                              "send completes [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {"toApp throws [Active open]", "toApp [Active open]"},
                    .outer = error::dispatch_aborted,
                    .started = error::app_callback_threw,
                    .wire = {},
                    .retained = {"35=A 34=1", "35=j 34=2", "none", "none"},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = 3,
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_FromAppRejects_FileStore) {
    run_nested_to_app_throws(
        StoreKind::file, FromAppReturns::reject, TransportKind::sync_capture,
        CloseExpect{.order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                              "send completes [Disconnected closed_drained]",
                              "transmit 35=j 34=2 [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {"toApp throws [Active open]", "toApp [Active open]"},
                    .outer = {},
                    .started = error::app_callback_threw,
                    .wire = {"35=j 34=2"},
                    .retained = {"35=A 34=1", "35=j 34=2", "none", "none"},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = 3,
                    .store_next_in = 3,
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_FromAppRejects_FileStore_LiveWrite) {
    run_nested_to_app_throws(
        StoreKind::file, FromAppReturns::reject, TransportKind::live_suspending_write,
        CloseExpect{.order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                              "send completes [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {"toApp throws [Active open]", "toApp [Active open]"},
                    .outer = error::dispatch_aborted,
                    .started = error::app_callback_threw,
                    .wire = {},
                    .retained = {"35=A 34=1", "35=j 34=2", "none", "none"},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = 3,
                    .store_next_in = 2,
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_FromAppRejects_NoStore) {
    run_nested_to_app_throws(
        StoreKind::none, FromAppReturns::reject, TransportKind::sync_capture,
        CloseExpect{
            .order = {"fromApp returns [Active open]", "transmit 35=j 34=2 [Active open]",
                      "on_inbound_frame completes [Active open]", "onLogout [Disconnected closing]",
                      "send completes [Disconnected closed_drained]"},
            .callbacks = {"toApp throws [Active open]", "toApp [Active open]"},
            .outer = {},
            .started = error::app_callback_threw,
            .wire = {"35=j 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppSendsReply_NestedToAppThrows_FromAppRejects_NoStore_LiveWrite) {
    run_nested_to_app_throws(
        StoreKind::none, FromAppReturns::reject, TransportKind::live_suspending_write,
        CloseExpect{.order = {"fromApp returns [Active open]", "transmit 35=j 34=2 [Active open]",
                              "onLogout [Disconnected closing]",
                              "on_inbound_frame completes [Disconnected closing]",
                              "send completes [Disconnected closed_drained]"},
                    .callbacks = {"toApp throws [Active open]", "toApp [Active open]"},
                    .outer = {},
                    .started = error::app_callback_threw,
                    .wire = {"35=j 34=2"},
                    .retained = {},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = {},
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

enum class CloseFrom { from_app, from_admin };

// An inbound callback of an Active session starts Session::close on the
// session's executor, directly.
void run_callback_starts_close(CloseFrom from, close_mode mode, StoreKind store,
                               TransportKind transport, const CloseExpect& expect) {
    Fixture f{ExecKind::io_context, store};
    auto cfg = f.cfg();
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    Session sess{f.engine, cfg};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);
    ASSERT_EQ(sess.state(), fsm_state::Active) << "setup: session left Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";
    ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";

    const auto ex = sess.executor().underlying();
    const char* callback_name = from == CloseFrom::from_app ? "fromApp" : "fromAdmin";
    CloseCell cell{f, sess};
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };

    const auto start_close = [&] {
        // A build with asserts may stop inside the co_spawn; these two lines
        // bracket it.
        std::fprintf(stderr, "[ B41 ] %s: starting Session::close\n", callback_name);
        asio::co_spawn(ex, sess.close(mode), cell.completes(cell.started, "close"));
        std::fprintf(stderr, "[ B41 ] %s: co_spawn returned\n", callback_name);
        cell.read_inside_callback();
        cell.note(std::string(callback_name) + " returns");
    };

    if (from == CloseFrom::from_app) {
        f.app->on_from_app = [&] {
            if (!cell.inside.read) start_close();
        };
    } else {
        f.app->on_from_admin = [&](std::string_view msg_type) {
            if (msg_type == "1" && !cell.inside.read) start_close();
        };
    }
    f.app->on_to_app = [&] { cell.callback("toApp"); };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_to_admin = [&](std::string_view msg_type) { cell.to_admin(msg_type); };

    const auto inbound = from == CloseFrom::from_app ? peer_frame("D", 2,
                                                                  "11=PEER-1\x01"
                                                                  "54=1\x01"
                                                                  "55=AAPL\x01")
                                                     : peer_frame("1", 2, "112=B41-TR\x01");
    asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{inbound}),
                   cell.completes(cell.outer, "on_inbound_frame"));
    // A graceful close then waits for a peer Logout; everything the arm expects
    // before the end of that wait has happened once on_inbound_frame completed
    // and onLogout ran.
    bool completed = true;
    if (mode == close_mode::graceful) {
        completed = f.end_logout_wait_when(
            [&] { return cell.outer.done && cell.on_logout_calls > 0; },
            [&] {
                return std::string(cell.outer.done ? "onLogout has not run"
                                                   : "on_inbound_frame has not completed");
            },
            std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms},
            "CallbackSend::callback_starts_close_logout_wait");
    }
    // Bounded: an operation that does not complete is reported below, not waited for.
    completed =
        completed &&
        fixpp::test_support::pump_until(
            f.ioc, [&] { return cell.outer.done && (cell.started.done || !cell.inside.read); },
            kClosePumpBound, fixpp::test_support::kPumpSlice,
            "CallbackSend::callback_starts_close");
    if (!completed) {
        cell.record_pending();
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                        "CallbackSend::callback_starts_close");
    }

    const std::string context = std::string("Close mode: ") +
                                (mode == close_mode::terminal ? "terminal" : "graceful") + ".";
    check_close_arm(cell, expect, callback_name, completed, context);
}

TEST(CallbackSend, FromAppStartsClose_Terminal) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::terminal, StoreKind::memory, TransportKind::sync_capture,
        CloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = 2,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Terminal_LiveWrite) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::terminal, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = 2,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Terminal_NoStore) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::terminal, StoreKind::none, TransportKind::sync_capture,
        CloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {},
            .retained = {},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Terminal_NoStore_LiveWrite) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::terminal, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {},
            .retained = {},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Terminal_FileStore) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::terminal, StoreKind::file, TransportKind::sync_capture,
        CloseExpect{.order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = {},
                    .started = {},
                    .wire = {},
                    .retained = {"35=A 34=1", "none", "none", "none"},
                    .next_out = 2,
                    .next_in = 3,
                    .store_next_out = 2,
                    .store_next_in = 3,
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Terminal_FileStore_LiveWrite) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::terminal, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseExpect{.order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = {},
                    .started = {},
                    .wire = {},
                    .retained = {"35=A 34=1", "none", "none", "none"},
                    .next_out = 2,
                    .next_in = 3,
                    .store_next_out = 2,
                    .store_next_in = 3,
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Graceful) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::graceful, StoreKind::memory, TransportKind::sync_capture,
        CloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Graceful_LiveWrite) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::graceful, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Graceful_FileStore) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::graceful, StoreKind::file, TransportKind::sync_capture,
        CloseExpect{
            .order = {"fromApp returns [Active open]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Graceful_FileStore_LiveWrite) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::graceful, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"fromApp returns [Active open]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Graceful_NoStore) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::graceful, StoreKind::none, TransportKind::sync_capture,
        CloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Graceful_NoStore_LiveWrite) {
    run_callback_starts_close(
        CloseFrom::from_app, close_mode::graceful, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAdminStartsClose_Terminal) {
    run_callback_starts_close(
        CloseFrom::from_admin, close_mode::terminal, StoreKind::memory, TransportKind::sync_capture,
        CloseExpect{.order = {"fromAdmin returns [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]",
                              "transmit 35=0 34=2 [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {"toAdmin 35=0 [Active open]"},
                    .outer = {},
                    .started = {},
                    .wire = {"35=0 34=2"},
                    .retained = {"35=A 34=1", "35=0 34=2", "none", "none"},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = 3,
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAdminStartsClose_Terminal_LiveWrite) {
    run_callback_starts_close(
        CloseFrom::from_admin, close_mode::terminal, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseExpect{.order = {"fromAdmin returns [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {"toAdmin 35=0 [Active open]"},
                    .outer = error::dispatch_aborted,
                    .started = {},
                    .wire = {},
                    .retained = {"35=A 34=1", "35=0 34=2", "none", "none"},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = 3,
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAdminStartsClose_Terminal_FileStore) {
    run_callback_starts_close(
        CloseFrom::from_admin, close_mode::terminal, StoreKind::file, TransportKind::sync_capture,
        CloseExpect{.order = {"fromAdmin returns [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]",
                              "transmit 35=0 34=2 [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {"toAdmin 35=0 [Active open]"},
                    .outer = {},
                    .started = {},
                    .wire = {"35=0 34=2"},
                    .retained = {"35=A 34=1", "35=0 34=2", "none", "none"},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = 3,
                    .store_next_in = 3,
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAdminStartsClose_Terminal_FileStore_LiveWrite) {
    run_callback_starts_close(
        CloseFrom::from_admin, close_mode::terminal, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseExpect{.order = {"fromAdmin returns [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]",
                              "on_inbound_frame completes [Disconnected closed_drained]"},
                    .callbacks = {"toAdmin 35=0 [Active open]"},
                    .outer = error::dispatch_aborted,
                    .started = {},
                    .wire = {},
                    .retained = {"35=A 34=1", "35=0 34=2", "none", "none"},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = 3,
                    .store_next_in = 2,
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, FromAdminStartsClose_Terminal_NoStore) {
    run_callback_starts_close(
        CloseFrom::from_admin, close_mode::terminal, StoreKind::none, TransportKind::sync_capture,
        CloseExpect{
            .order = {"fromAdmin returns [Active open]", "transmit 35=0 34=2 [Active open]",
                      "on_inbound_frame completes [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=0 [Active open]"},
            .outer = {},
            .started = {},
            .wire = {"35=0 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAdminStartsClose_Terminal_NoStore_LiveWrite) {
    run_callback_starts_close(
        CloseFrom::from_admin, close_mode::terminal, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseExpect{.order = {"fromAdmin returns [Active open]", "transmit 35=0 34=2 [Active open]",
                              "onLogout [Disconnected closing]",
                              "on_inbound_frame completes [Disconnected closing]",
                              "close completes [Disconnected closed_drained]"},
                    .callbacks = {"toAdmin 35=0 [Active open]"},
                    .outer = {},
                    .started = {},
                    .wire = {"35=0 34=2"},
                    .retained = {},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = {},
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

// Whose outbound callback starts the second operation.
enum class OuterSite {
    app_send,         // the toApp of a Session::send
    heartbeat_reply,  // the toAdmin of the Heartbeat answering a TestRequest
    poss_dup_reject,  // the toAdmin of the Reject answering a PossDup without 122
};
enum class Starts { close_graceful, close_terminal, send };
enum class ResetOnDisconnect { no, yes };

// An outbound callback of an Active session starts a second operation on the
// session's executor, directly: a close or a send. An arm that starts a close
// asserts through check_close_arm against `expect`; an arm that starts a send
// does not read `expect`.
void run_outbound_callback_starts(OuterSite site, Starts starts, StoreKind store,
                                  TransportKind transport = TransportKind::sync_capture,
                                  const CloseExpect& expect = {},
                                  ResetOnDisconnect reset = ResetOnDisconnect::no) {
    Fixture f{ExecKind::io_context, store};
    auto cfg = f.cfg();
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    cfg.reset_on_disconnect = reset == ResetOnDisconnect::yes;
    Session sess{f.engine, cfg};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);
    ASSERT_EQ(sess.state(), fsm_state::Active) << "setup: session left Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";
    ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";

    const auto ex = sess.executor().underlying();
    const std::size_t wire_before = f.wire.size();
    const auto outer_payload = bytes_of(
        "35=D\x01"
        "11=B41-OUTER\x01"
        "55=AAA\x01");
    const auto inner_payload = bytes_of(
        "35=D\x01"
        "11=B41-INNER\x01"
        "55=BBB\x01");
    const char* inner_name = starts == Starts::send ? "send" : "close";
    const char* outer_name = site == OuterSite::app_send ? "send" : "on_inbound_frame";

    bool started = false;
    bool in_callback = false;
    bool outer_done = false;
    bool inner_done = false;
    std::string outer_result = "not completed";
    std::string inner_result = "not completed";
    std::string seen_in_callback = "not recorded";
    std::string seen_when_outer_done = "not recorded";
    std::optional<bool> inner_to_app_in_callback;  // Starts::send only
    std::vector<std::string> events;               // from the second operation's start on, in order
    CloseCell cell{f, sess};

    const auto session_now = [&] {
        return "state=" + std::to_string(static_cast<int>(sess.state())) +
               " lifecycle=" + std::to_string(session_test_access::lifecycle_value(sess));
    };
    const auto where = [&] {
        return std::string(in_callback ? " (starting callback on the stack)"
                                       : " (starting callback returned)");
    };
    const auto result_text = [](std::exception_ptr ep, const expected_t<void>& r) {
        return ep  ? std::string("threw")
               : r ? std::string("ok")
                   : "error " + std::to_string(static_cast<int>(r.error()));
    };
    const auto start_inner = [&](const char* callback) {
        started = true;
        in_callback = true;
        const auto on_done = [&](std::exception_ptr ep, expected_t<void> r) {
            inner_done = true;
            inner_result = result_text(ep, r);
            events.push_back(std::string("the ") + inner_name + "'s completion handler" + where());
            record_into(cell.started)(ep, std::move(r));
            cell.note(std::string(inner_name) + " completes");
        };
        // A build with asserts may stop inside the co_spawn; these two lines
        // bracket it.
        std::fprintf(stderr, "[ B41 ] %s: starting Session::%s\n", callback, inner_name);
        if (starts == Starts::send) {
            asio::co_spawn(ex, sess.send(inner_payload), on_done);
        } else {
            asio::co_spawn(ex,
                           sess.close(starts == Starts::close_terminal ? close_mode::terminal
                                                                       : close_mode::graceful),
                           on_done);
        }
        std::fprintf(stderr, "[ B41 ] %s: co_spawn returned\n", callback);
        seen_in_callback = session_now() + ", NextNumOut=" + std::to_string(next_out(sess)) + ", " +
                           inner_name + " " + inner_result;
        events.push_back(std::string(callback) + " returns");
        cell.read_inside_callback();
        cell.note(std::string(callback) + " returns");
        in_callback = false;
    };

    f.on_transmit = [&](const std::string& frame) {
        cell.transmitted(frame);
        if (started) {
            events.push_back("transmit " + describe(frame) + where() + " " + session_now());
        }
    };
    f.app->on_to_app = [&] {
        if (site == OuterSite::app_send && f.app->to_app_calls == 1) {
            start_inner("toApp");
            return;
        }
        if (!started) return;
        cell.callback("toApp");
        if (starts == Starts::send && !inner_to_app_in_callback.has_value()) {
            inner_to_app_in_callback = in_callback;
        }
        events.push_back("toApp, call " + std::to_string(f.app->to_app_calls) + where());
    };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (!started && site == OuterSite::heartbeat_reply && msg_type == "0") {
            start_inner("toAdmin(35=0)");
            return;
        }
        if (!started && site == OuterSite::poss_dup_reject && msg_type == "3") {
            start_inner("toAdmin(35=3)");
            return;
        }
        // Any other admin frame, the close's own Logout included, is only recorded.
        if (started) {
            events.push_back("toAdmin 35=" + std::string(msg_type) + where());
            cell.to_admin(msg_type);
        }
    };
    f.app->on_lifecycle = [&](const char* name) {
        cell.lifecycle_callback(name);
        if (started) events.push_back(std::string(name) + where() + " " + session_now());
    };

    const auto on_outer_done = [&](std::exception_ptr ep, expected_t<void> r) {
        outer_done = true;
        outer_result = result_text(ep, r);
        seen_when_outer_done = session_now();
        events.push_back(std::string("the outer ") + outer_name + "'s completion handler");
        record_into(cell.outer)(ep, std::move(r));
        cell.note(std::string(outer_name) + " completes");
    };
    const auto inbound = site == OuterSite::heartbeat_reply ? peer_frame("1", 2, "112=B41-TR\x01")
                                                            : peer_frame("D", 2,
                                                                         "43=Y\x01"
                                                                         "11=PEER-DUP\x01"
                                                                         "54=1\x01"
                                                                         "55=AAPL\x01");
    if (site == OuterSite::app_send) {
        asio::co_spawn(ex, sess.send(outer_payload), on_outer_done);
    } else {
        asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{inbound}),
                       on_outer_done);
    }
    // A graceful close then waits for a peer Logout; everything the arm expects
    // before the end of that wait has happened once the outer operation completed
    // and onLogout ran.
    bool logout_wait_ended = true;
    if (starts == Starts::close_graceful) {
        logout_wait_ended = f.end_logout_wait_when(
            [&] { return outer_done && cell.on_logout_calls > 0; },
            [&] {
                return outer_done ? std::string("onLogout has not run")
                                  : std::string("the outer ") + outer_name + " has not completed";
            },
            std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms},
            "CallbackSend::outbound_callback_starts_logout_wait");
    }
    // Bounded: an operation that does not complete is reported below, not waited for.
    const bool completed =
        logout_wait_ended &&
        fixpp::test_support::pump_until(
            f.ioc, [&] { return outer_done && (inner_done || !started); }, kClosePumpBound,
            fixpp::test_support::kPumpSlice, "CallbackSend::outbound_callback_starts");

    if (starts != Starts::send) {
        if (!completed) {
            cell.record_pending();
            f.keep.reset();
            fixpp::test_support::cancel_and_drain_or_report(
                f.ioc, *f.clock, "CallbackSend::outbound_callback_starts");
        }
        const char* starting_callback = site == OuterSite::app_send          ? "toApp"
                                        : site == OuterSite::heartbeat_reply ? "toAdmin(35=0)"
                                                                             : "toAdmin(35=3)";
        const std::string close_context =
            std::string("Outer: ") + outer_name +
            "; close mode: " + (starts == Starts::close_terminal ? "terminal" : "graceful") +
            (reset == ResetOnDisconnect::yes ? "; reset_on_disconnect set." : ".");
        ASSERT_TRUE(started) << "PATH NOT DRIVEN: the starting callback never ran. "
                             << close_context;
        check_close_arm(cell, expect, starting_callback, completed, close_context);
        return;
    }

    // Store reads: each bounded, each into storage that outlives a late completion.
    MessageStore* st = session_test_access::store(sess);
    const auto store_next_out = [&]() -> std::string {
        if (st == nullptr) return "no store";
        auto slot = std::make_shared<std::pair<bool, std::string>>(false, "read not completed");
        asio::co_spawn(f.exec, st->next_seqnum(direction_t::outbound, false),
                       [slot](std::exception_ptr ep, expected_t<seqnum_t> r) {
                           slot->first = true;
                           slot->second =
                               ep  ? "threw"
                               : r ? std::to_string(*r)
                                   : "error " + std::to_string(static_cast<int>(r.error()));
                       });
        (void)fixpp::test_support::pump_until(
            f.ioc, [&] { return slot->first; }, std::chrono::seconds{2},
            fixpp::test_support::kPumpSlice, "CallbackSend::outbound_callback_starts_store");
        return slot->second;
    };
    std::vector<std::shared_ptr<CollectVisitor>> visitors;
    // The frames the store returns for one outbound number, and the read's status.
    const auto store_holds = [&](seqnum_t seq) -> std::pair<std::string, std::vector<std::string>> {
        if (st == nullptr) return {"no store", {}};
        auto visitor = std::make_shared<CollectVisitor>();
        visitors.push_back(visitor);
        auto slot = std::make_shared<std::pair<bool, std::string>>(false, "read not completed");
        asio::co_spawn(f.exec, st->retrieve(seq, seq, direction_t::outbound, *visitor),
                       [slot](std::exception_ptr ep, expected_t<void> r) {
                           slot->first = true;
                           slot->second =
                               ep  ? "threw"
                               : r ? "ok"
                                   : "error " + std::to_string(static_cast<int>(r.error()));
                       });
        (void)fixpp::test_support::pump_until(
            f.ioc, [&] { return slot->first; }, std::chrono::seconds{2},
            fixpp::test_support::kPumpSlice, "CallbackSend::outbound_callback_starts_retrieve");
        return {slot->second, slot->first ? visitor->frames : std::vector<std::string>{}};
    };

    const std::vector<std::string> sent(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before),
                                        f.wire.end());
    std::vector<seqnum_t> wire_seqs;
    // NOLINTNEXTLINE(performance-inefficient-vector-operation): test bookkeeping, built once
    for (const auto& fr : sent) wire_seqs.push_back(seq_of(fr));
    std::vector<seqnum_t> unique_seqs = wire_seqs;
    std::ranges::sort(unique_seqs);
    const bool distinct = std::ranges::adjacent_find(unique_seqs) == unique_seqs.end();
    const bool ascending =
        std::ranges::adjacent_find(wire_seqs, std::greater_equal<>{}) == wire_seqs.end();
    unique_seqs.erase(std::ranges::unique(unique_seqs).begin(), unique_seqs.end());

    const bool has_store = st != nullptr;
    bool all_retained = true;
    std::string store_text;
    for (const seqnum_t seq : unique_seqs) {
        const auto [status, frames] = store_holds(seq);
        store_text += " 34=" + std::to_string(seq) + ": " + describe(frames) + "(" + status + ")";
        for (const auto& fr : sent) {
            if (seq_of(fr) != seq) continue;
            if (frames.size() != 1 || frames.front() != fr) all_retained = false;
        }
    }
    const std::string manager_out = std::to_string(next_out(sess));
    const std::string store_out = store_next_out();
    const bool store_agrees = store_out == manager_out;
    const bool outcomes_ok = outer_result == "ok" && inner_result == "ok";
    const auto verdict = [](bool applies, bool holds) {
        return std::string(!applies ? "n/a (no store)" : holds ? "holds" : "FAILS");
    };

    const std::string classification = !inner_to_app_in_callback.has_value() ? "never ran"
                                       : *inner_to_app_in_callback           ? "nested"
                                                                             : "deferred";
    std::string event_text;
    for (const auto& e : events) event_text += " [" + e + "]";
    const std::string context =
        std::string("Outer: ") + outer_name + "; started inside its callback: " + inner_name +
        "; the inner send's toApp: " + classification +
        ". Transmitted, in wire order: " + describe(sent) + "; the store holds under" +
        (store_text.empty() ? " (nothing read)" : store_text) + "; outer " + outer_name + ": " +
        outer_result + "; " + inner_name + ": " + inner_result +
        "; NextNumOut: manager=" + manager_out + ", store=" + store_out +
        "; inside the starting callback after the co_spawn returned: " + seen_in_callback +
        "; when the outer operation completed: " + seen_when_outer_done +
        "; at the end: " + session_now() + "; from the second operation's start on, in order:" +
        (event_text.empty() ? " (none)" : event_text) +
        "; live writes started=" + std::to_string(f.live_writes.started) +
        ", most in flight at once=" + std::to_string(f.live_writes.max_in_flight) +
        ". (a) distinct MsgSeqNums: " + verdict(true, distinct) +
        "; (b) ascending wire order: " + verdict(true, ascending) +
        "; (c) each frame retained under its own number: " + verdict(has_store, all_retained) +
        "; (d) store and manager agree: " + verdict(has_store, store_agrees) +
        "; (e) both operations report success: " + verdict(true, outcomes_ok) + ".";
    std::printf("[ MEASURED ] %s\n", context.c_str());
    std::fflush(stdout);
    if (!completed) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                        "CallbackSend::outbound_callback_starts");
    }

    ASSERT_TRUE(started) << "PATH NOT DRIVEN: the starting callback never ran. " << context;
    ASSERT_NE(classification, "never ran")
        << "PATH NOT DRIVEN: the inner send's toApp never ran. " << context;
    EXPECT_EQ(classification, "deferred")
        << "a send started in toApp or toAdmin must be deferred. " << context;
    // The outer frame, then the send's, under consecutive numbers.
    ASSERT_EQ(sent.size(), 2U) << "exactly two frames must be transmitted. " << context;
    EXPECT_EQ(field(sent[1], 11), "B41-INNER")
        << "the frame of the send started in the callback must be transmitted second. " << context;
    EXPECT_EQ(wire_seqs, (std::vector<seqnum_t>{2U, 3U}))
        << "the two frames must carry MsgSeqNum(34) 2 then 3. " << context;
    EXPECT_TRUE(distinct) << "(a) " << context;
    EXPECT_TRUE(ascending) << "(b) " << context;
    if (has_store) {
        EXPECT_TRUE(all_retained) << "(c) " << context;
        EXPECT_TRUE(store_agrees) << "(d) " << context;
    }
    EXPECT_TRUE(outcomes_ok) << "(e) " << context;
    EXPECT_LE(f.live_writes.max_in_flight, 1) << "one live write in flight at a time. " << context;
    EXPECT_EQ(manager_out, "4") << "two frames must take two numbers. " << context;
}

TEST(CallbackSend, ToAppStartsClose_Graceful) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_graceful, StoreKind::memory, TransportKind::sync_capture,
        CloseExpect{
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send completes [Active closing]", "transmit 35=5 34=3 [Active closing]",
                      "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = 4,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Graceful_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_graceful, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send completes [Active closing]", "transmit 35=5 34=3 [Active closing]",
                      "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = 4,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Graceful_NoStore) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_graceful, StoreKind::none, TransportKind::sync_capture,
        CloseExpect{.order = {"toApp returns [Active open]",
                              "transmit 35=D 34=2 11=B41-OUTER [Active open]",
                              "send completes [Active open]", "transmit 35=5 34=3 [Active closing]",
                              "onLogout [LogoutSent closing]",
                              "close completes [Disconnected closed_drained]"},
                    .callbacks = {"toAdmin 35=5 [Active closing]"},
                    .outer = {},
                    .started = {},
                    .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
                    .retained = {},
                    .next_out = 4,
                    .next_in = 2,
                    .store_next_out = {},
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Graceful_NoStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_graceful, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active open]",
                      "send completes [Active closing]", "transmit 35=5 34=3 [Active closing]",
                      "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Graceful_FileStore) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_graceful, StoreKind::file, TransportKind::sync_capture,
        CloseExpect{
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send completes [Active closing]", "transmit 35=5 34=3 [Active closing]",
                      "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = 4,
            .store_next_in = 2,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Graceful_FileStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_graceful, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send completes [Active closing]", "transmit 35=5 34=3 [Active closing]",
                      "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = 4,
            .store_next_in = 2,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_graceful, StoreKind::memory,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "transmit 35=0 34=2 [Active closing]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=0 34=2", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=0 34=2", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_graceful, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "transmit 35=0 34=2 [Active closing]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=0 34=2", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=0 34=2", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_FileStore) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_graceful, StoreKind::file,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "transmit 35=0 34=2 [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "on_inbound_frame completes [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=0 34=2", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=0 34=2", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_FileStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_graceful, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "transmit 35=0 34=2 [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "on_inbound_frame completes [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=0 34=2", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=0 34=2", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_NoStore) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_graceful, StoreKind::none,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "transmit 35=0 34=2 [Active open]",
                      "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=0 34=2", "35=5 34=3"},
            .retained = {},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_NoStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_graceful, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "transmit 35=0 34=2 [Active open]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=0 34=2", "35=5 34=3"},
            .retained = {},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_AssignFirstSite) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_graceful, StoreKind::memory,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "transmit 35=3 34=2 [Active closing]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=3 34=2", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=3 34=2", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_AssignFirstSite_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_graceful, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "transmit 35=3 34=2 [Active closing]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=3 34=2", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=3 34=2", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_AssignFirstSite_FileStore) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_graceful, StoreKind::file,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "transmit 35=3 34=2 [Active closing]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=3 34=2", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=3 34=2", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_AssignFirstSite_FileStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_graceful, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "transmit 35=3 34=2 [Active closing]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=3 34=2", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=3 34=2", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_AssignFirstSite_NoStore) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_graceful, StoreKind::none,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "transmit 35=3 34=2 [Active open]",
                      "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=3 34=2", "35=5 34=3"},
            .retained = {},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Graceful_AssignFirstSite_NoStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_graceful, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "transmit 35=3 34=2 [Active open]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = {},
            .started = {},
            .wire = {"35=3 34=2", "35=5 34=3"},
            .retained = {},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Terminal) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_terminal, StoreKind::memory, TransportKind::sync_capture,
        CloseExpect{.order = {"toApp returns [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]",
                              "transmit 35=D 34=2 11=B41-OUTER [Disconnected closed_drained]",
                              "send completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = {},
                    .started = {},
                    .wire = {"35=D 34=2 11=B41-OUTER"},
                    .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "none", "none"},
                    .next_out = 3,
                    .next_in = 2,
                    .store_next_out = 3,
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Terminal_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_terminal, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseExpect{.order = {"toApp returns [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]",
                              "send completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = error::dispatch_aborted,
                    .started = {},
                    .wire = {},
                    .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "none", "none"},
                    .next_out = 3,
                    .next_in = 2,
                    .store_next_out = 3,
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Terminal_FileStore) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_terminal, StoreKind::file, TransportKind::sync_capture,
        CloseExpect{.order = {"toApp returns [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]",
                              "transmit 35=D 34=2 11=B41-OUTER [Disconnected closed_drained]",
                              "send completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = {},
                    .started = {},
                    .wire = {"35=D 34=2 11=B41-OUTER"},
                    .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "none", "none"},
                    .next_out = 3,
                    .next_in = 2,
                    .store_next_out = 3,
                    .store_next_in = 2,
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Terminal_FileStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_terminal, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseExpect{.order = {"toApp returns [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]",
                              "send completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = error::dispatch_aborted,
                    .started = {},
                    .wire = {},
                    .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "none", "none"},
                    .next_out = 3,
                    .next_in = 2,
                    .store_next_out = 3,
                    .store_next_in = 2,
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Terminal_NoStore) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_terminal, StoreKind::none, TransportKind::sync_capture,
        CloseExpect{.order = {"toApp returns [Active open]",
                              "transmit 35=D 34=2 11=B41-OUTER [Active open]",
                              "send completes [Active open]", "onLogout [Disconnected closing]",
                              "close completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = {},
                    .started = {},
                    .wire = {"35=D 34=2 11=B41-OUTER"},
                    .retained = {},
                    .next_out = 3,
                    .next_in = 2,
                    .store_next_out = {},
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Terminal_NoStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_terminal, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active open]",
                      "onLogout [Disconnected closing]", "send completes [Disconnected closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {"35=D 34=2 11=B41-OUTER"},
            .retained = {},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsClose_Terminal_ResetOnDisconnect_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_terminal, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseExpect{.order = {"toApp returns [Active open]", "onLogout [Disconnected closing]",
                              "send completes [Disconnected closing]",
                              "close completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = error::dispatch_aborted,
                    .started = {},
                    .wire = {},
                    .retained = {"none", "none", "none", "none"},
                    .next_out = 1,
                    .next_in = 1,
                    .store_next_out = 1,
                    .store_next_in = 1,
                    // The teardown reset lowered the next outbound number during the send's
                    // store call, so D-OUT-10 (ruling R-19) stops the transmit.
                    .writes_after_close = 0,
                    .writes_refused = 0},
        ResetOnDisconnect::yes);
}

TEST(CallbackSend, ToAppStartsClose_Terminal_ResetOnDisconnect_FileStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::app_send, Starts::close_terminal, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseExpect{.order = {"toApp returns [Active open]", "onLogout [Disconnected closing]",
                              "send completes [Disconnected closing]",
                              "close completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = error::dispatch_aborted,
                    .started = {},
                    .wire = {},
                    .retained = {"none", "none", "none", "none"},
                    .next_out = 1,
                    .next_in = 1,
                    .store_next_out = 1,
                    .store_next_in = 1,
                    // The teardown reset lowered the next outbound number during the send's
                    // store call, so D-OUT-10 (ruling R-19) stops the transmit.
                    .writes_after_close = 0,
                    .writes_refused = 0},
        ResetOnDisconnect::yes);
}

// A terminal close started in toAdmin, at the site that calls toAdmin before it assigns
// the frame's MsgSeqNum: the Heartbeat that answers a TestRequest. The operation that
// called toAdmin is on_inbound_frame.
TEST(CallbackSend, ToAdminStartsClose_Terminal) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_terminal, StoreKind::memory,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "transmit 35=0 34=2 [Disconnected closed_drained]",
                      "on_inbound_frame completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {"35=0 34=2"},
            .retained = {"35=A 34=1", "35=0 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Terminal_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_terminal, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "on_inbound_frame completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = error::dispatch_aborted,
            .started = {},
            .wire = {},
            .retained = {"35=A 34=1", "35=0 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Terminal_FileStore) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_terminal, StoreKind::file,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "transmit 35=0 34=2 [Disconnected closed_drained]",
                      "on_inbound_frame completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {"35=0 34=2"},
            .retained = {"35=A 34=1", "35=0 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Terminal_FileStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_terminal, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "on_inbound_frame completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = error::dispatch_aborted,
            .started = {},
            .wire = {},
            .retained = {"35=A 34=1", "35=0 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = 2,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Terminal_NoStore) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_terminal, StoreKind::none,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=0) returns [Active open]", "transmit 35=0 34=2 [Active open]",
                      "on_inbound_frame completes [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {"35=0 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Terminal_NoStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::heartbeat_reply, Starts::close_terminal, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseExpect{.order = {"toAdmin(35=0) returns [Active open]",
                              "transmit 35=0 34=2 [Active open]", "onLogout [Disconnected closing]",
                              "on_inbound_frame completes [Disconnected closing]",
                              "close completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = {},
                    .started = {},
                    .wire = {"35=0 34=2"},
                    .retained = {},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = {},
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

// The same at the site that assigns the frame's MsgSeqNum before it calls toAdmin: the
// Reject that answers a PossDup without OrigSendingTime.
TEST(CallbackSend, ToAdminStartsClose_Terminal_AssignFirstSite) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_terminal, StoreKind::memory,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "transmit 35=3 34=2 [Disconnected closed_drained]",
                      "on_inbound_frame completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {"35=3 34=2"},
            .retained = {"35=A 34=1", "35=3 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Terminal_AssignFirstSite_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_terminal, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "on_inbound_frame completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {},
            .retained = {"35=A 34=1", "35=3 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Terminal_AssignFirstSite_FileStore) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_terminal, StoreKind::file,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "transmit 35=3 34=2 [Disconnected closed_drained]",
                      "on_inbound_frame completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {"35=3 34=2"},
            .retained = {"35=A 34=1", "35=3 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Terminal_AssignFirstSite_FileStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_terminal, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "on_inbound_frame completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {},
            .retained = {"35=A 34=1", "35=3 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Terminal_AssignFirstSite_NoStore) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_terminal, StoreKind::none,
        TransportKind::sync_capture,
        CloseExpect{
            .order = {"toAdmin(35=3) returns [Active open]", "transmit 35=3 34=2 [Active open]",
                      "on_inbound_frame completes [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = {},
            .started = {},
            .wire = {"35=3 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminStartsClose_Terminal_AssignFirstSite_NoStore_LiveWrite) {
    run_outbound_callback_starts(
        OuterSite::poss_dup_reject, Starts::close_terminal, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseExpect{.order = {"toAdmin(35=3) returns [Active open]",
                              "transmit 35=3 34=2 [Active open]", "onLogout [Disconnected closing]",
                              "on_inbound_frame completes [Disconnected closing]",
                              "close completes [Disconnected closed_drained]"},
                    .callbacks = {},
                    .outer = {},
                    .started = {},
                    .wire = {"35=3 34=2"},
                    .retained = {},
                    .next_out = 3,
                    .next_in = 3,
                    .store_next_out = {},
                    .store_next_in = {},
                    .writes_after_close = 0,
                    .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsSend_NoStore) {
    run_outbound_callback_starts(OuterSite::app_send, Starts::send, StoreKind::none);
}

TEST(CallbackSend, ToAdminStartsSend_NoStore) {
    run_outbound_callback_starts(OuterSite::heartbeat_reply, Starts::send, StoreKind::none);
}

TEST(CallbackSend, ToAdminStartsSend_AssignFirstSite_NoStore) {
    run_outbound_callback_starts(OuterSite::poss_dup_reject, Starts::send, StoreKind::none);
}

TEST(CallbackSend, ToAppStartsSend_NoStore_LiveWrite) {
    run_outbound_callback_starts(OuterSite::app_send, Starts::send, StoreKind::none,
                                 TransportKind::live_suspending_write);
}

TEST(CallbackSend, ToAdminStartsSend_NoStore_LiveWrite) {
    run_outbound_callback_starts(OuterSite::heartbeat_reply, Starts::send, StoreKind::none,
                                 TransportKind::live_suspending_write);
}

TEST(CallbackSend, ToAdminStartsSend_AssignFirstSite_NoStore_LiveWrite) {
    run_outbound_callback_starts(OuterSite::poss_dup_reject, Starts::send, StoreKind::none,
                                 TransportKind::live_suspending_write);
}

namespace {

// How a cell classifies a send it started in a callback (the file header, "Witness").
std::string classify(const std::optional<bool>& to_app_ran_inside_the_callback) {
    return !to_app_ran_inside_the_callback.has_value() ? "never ran"
           : *to_app_ran_inside_the_callback           ? "nested"
                                                       : "deferred";
}

}  // namespace

namespace {

// ── A close and a send started in one callback ───────────────────────────────
//
// `.specify/563-564-callback-send.md` §3, "New cells", the row of a close() and a
// send started in one callback; §2.1 "The deferred path", step 5.

// A recorded result as an arm's values spell it.
std::string result_of(const SendOutcome& o) {
    if (!o.done) return "not completed";
    if (o.threw) return "threw";
    if (!o.err) return "ok";
    if (*o.err == error::session_invalid_state_for_send) return "session_invalid_state_for_send";
    if (*o.err == error::session_already_closed) return "session_already_closed";
    if (*o.err == error::dispatch_aborted) return "dispatch_aborted";
    return "error " + std::to_string(static_cast<int>(*o.err));
}

std::string in_quotes(const std::string& s) { return "\"" + s + "\""; }

// Which callback starts what, and in which order.
enum class OneCallbackStarts {
    // The toApp of a send starts a close and then a second send.
    terminal_close_then_send_in_to_app,
    graceful_close_then_send_in_to_app,
    // The toApp of a send starts a second send and then a close.
    send_then_graceful_close_in_to_app,
    // The test body starts a graceful close; the toAdmin of its Logout starts a send.
    send_in_the_closes_logout_to_admin,
    // The fromApp of an inbound 35=D starts a close and then a send.
    graceful_close_then_send_in_from_app,
    // The peer sends a Logout and no close() is started; the toAdmin of the Logout
    // that confirms it starts a send.
    send_in_the_confirming_logouts_to_admin,
};

// What one arm must show. Each TEST spells its arm's values out.
struct CloseAndSendExpect {
    // The session's FSM state and lifecycle inside the starting callback, after its
    // last co_spawn returned.
    std::string inside;
    // Where the toApp of the send the callback started ran (the file header,
    // "Witness").
    std::string send_to_app;
    // As CloseExpect::order, with the completion of each operation of the shape.
    std::vector<std::string> order;
    // As CloseExpect::callbacks.
    std::vector<std::string> callbacks;
    // The result of the operation that called the callback, of the close and of the
    // send the callback started, as result_of() spells it. "not started": the shape
    // has no such operation.
    std::string outer;
    std::string close;
    std::string send;
    // As the members of CloseExpect with these names.
    std::vector<std::string> wire;
    std::vector<std::string> retained;
    seqnum_t next_out = 0;
    seqnum_t next_in = 0;
    std::optional<seqnum_t> store_next_out;
    std::optional<seqnum_t> store_next_in;
    // The session's FSM state and lifecycle once every operation completed.
    std::string at_the_end;
    std::size_t writes_after_close = 0;
    std::size_t writes_refused = 0;
};

// One callback of an Active session starts a send, and in every shape but the last a
// close is started too: by the same callback, or by the test body where the callback
// is that close's own Logout's toAdmin. The send's payload is "B41-INNER"; where a
// send calls the callback, its payload is "B41-OUTER".
void run_close_and_send_in_one_callback(OneCallbackStarts shape, StoreKind store,
                                        TransportKind transport, const CloseAndSendExpect& expect) {
    Fixture f{ExecKind::io_context, store};
    auto cfg = f.cfg();
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    Session sess{f.engine, cfg};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);
    ASSERT_EQ(sess.state(), fsm_state::Active) << "setup: session left Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";
    ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";

    const auto ex = sess.executor().underlying();
    const auto outer_payload = bytes_of(
        "35=D\x01"
        "11=B41-OUTER\x01"
        "55=AAA\x01");
    const auto inner_payload = bytes_of(
        "35=D\x01"
        "11=B41-INNER\x01"
        "55=BBB\x01");
    const bool in_to_app = shape == OneCallbackStarts::terminal_close_then_send_in_to_app ||
                           shape == OneCallbackStarts::graceful_close_then_send_in_to_app ||
                           shape == OneCallbackStarts::send_then_graceful_close_in_to_app;
    const bool in_logout_to_admin =
        shape == OneCallbackStarts::send_in_the_closes_logout_to_admin ||
        shape == OneCallbackStarts::send_in_the_confirming_logouts_to_admin;
    const bool in_from_app = shape == OneCallbackStarts::graceful_close_then_send_in_from_app;
    const bool has_close = shape != OneCallbackStarts::send_in_the_confirming_logouts_to_admin;
    const bool close_started_by_the_body =
        shape == OneCallbackStarts::send_in_the_closes_logout_to_admin;
    const bool has_outer = !close_started_by_the_body;
    const close_mode mode = shape == OneCallbackStarts::terminal_close_then_send_in_to_app
                                ? close_mode::terminal
                                : close_mode::graceful;
    const char* outer_name = in_to_app ? "send(OUTER)" : "on_inbound_frame";

    // cell.outer is the operation that called the callback, cell.started the send
    // the callback started.
    CloseCell cell{f, sess};
    SendOutcome close_op;
    bool starting = false;  // the starting callback is on the stack
    bool close_completed_inside = false;
    std::optional<bool> send_to_app_inside;

    const auto start_close = [&] {
        asio::co_spawn(ex, sess.close(mode), cell.completes(close_op, "close"));
    };
    const auto start_send = [&] {
        asio::co_spawn(ex, sess.send(inner_payload), cell.completes(cell.started, "send(INNER)"));
    };
    const auto starting_callback = [&](const char* name) {
        starting = true;
        // A build with asserts may stop inside a co_spawn; these two lines bracket
        // them.
        std::fprintf(stderr, "[ B41 ] %s: starting the operations\n", name);
        switch (shape) {
            case OneCallbackStarts::terminal_close_then_send_in_to_app:
            case OneCallbackStarts::graceful_close_then_send_in_to_app:
            case OneCallbackStarts::graceful_close_then_send_in_from_app:
                start_close();
                start_send();
                break;
            case OneCallbackStarts::send_then_graceful_close_in_to_app:
                start_send();
                start_close();
                break;
            case OneCallbackStarts::send_in_the_closes_logout_to_admin:
            case OneCallbackStarts::send_in_the_confirming_logouts_to_admin:
                start_send();
                break;
        }
        std::fprintf(stderr, "[ B41 ] %s: the co_spawns returned\n", name);
        cell.read_inside_callback();
        close_completed_inside = close_op.done;
        cell.note(std::string(name) + " returns");
        starting = false;
    };

    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_to_app = [&] {
        if (in_to_app && !cell.inside.read && !starting) {
            starting_callback("toApp");
            return;
        }
        if (!send_to_app_inside.has_value()) send_to_app_inside = starting;
        cell.callback("toApp");
    };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (in_logout_to_admin && msg_type == "5" && !cell.inside.read && !starting) {
            starting_callback("toAdmin(35=5)");
            return;
        }
        cell.to_admin(msg_type);
    };
    f.app->on_from_app = [&] {
        if (in_from_app && !cell.inside.read && !starting) starting_callback("fromApp");
    };

    const auto peer_order = peer_frame("D", 2,
                                       "11=PEER-1\x01"
                                       "54=1\x01"
                                       "55=AAPL\x01");
    const auto peer_logout = peer_frame("5", 2, "");
    if (in_to_app) {
        asio::co_spawn(ex, sess.send(outer_payload), cell.completes(cell.outer, "send(OUTER)"));
    } else if (close_started_by_the_body) {
        start_close();
    } else {
        const auto& inbound = in_from_app ? peer_order : peer_logout;
        asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{inbound}),
                       cell.completes(cell.outer, "on_inbound_frame"));
    }

    const auto outer_done = [&] { return cell.outer.done || !has_outer; };
    const auto pending = [&] {
        return std::string(outer_done() ? "" : std::string(outer_name) + " had not completed; ") +
               (cell.started.done ? "" : "send(INNER) had not completed; ") +
               (close_op.done || !has_close ? "" : "the close had not completed; ");
    };
    // A graceful close waits for a peer Logout; everything the arm expects before
    // the end of that wait has happened once the other operations completed and
    // onLogout ran.
    bool completed = true;
    if (has_close && mode == close_mode::graceful) {
        completed = f.end_logout_wait_when(
            [&] { return outer_done() && cell.started.done && cell.on_logout_calls > 0; },
            [&] { return pending() + (cell.on_logout_calls > 0 ? "" : "onLogout had not run"); },
            std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms},
            "CallbackSend::close_and_send_logout_wait");
    }
    // Bounded: an operation that does not complete is reported below, not waited for.
    completed =
        completed &&
        fixpp::test_support::pump_until(
            f.ioc,
            [&] { return outer_done() && cell.started.done && (close_op.done || !has_close); },
            kClosePumpBound, fixpp::test_support::kPumpSlice, "CallbackSend::close_and_send");
    // Recorded before the drain, which completes what it cancels.
    const std::string pending_at_the_bound = completed ? std::string{} : pending();
    if (!completed) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                        "CallbackSend::close_and_send");
    }

    const bool has_store = session_test_access::store(sess) != nullptr;
    std::vector<std::string> retained_full;
    const std::vector<std::string> retained = retained_frames(f, sess, retained_full);
    const std::optional<seqnum_t> store_out = store_next(f, sess, direction_t::outbound);
    const std::optional<seqnum_t> store_in = store_next(f, sess, direction_t::inbound);
    // Read after the store reads, which run the io_context.
    const std::vector<std::string> wire_full(
        f.wire.begin() + static_cast<std::ptrdiff_t>(cell.wire_before), f.wire.end());
    std::vector<std::string> wire;
    // NOLINTNEXTLINE(performance-inefficient-vector-operation): test bookkeeping, built once
    for (const auto& frame : wire_full) wire.push_back(brief(frame));
    const std::string at_the_end = where_is(sess);
    const std::string inside = cell.inside.state + " " + cell.inside.lifecycle;
    const std::string send_to_app = classify(send_to_app_inside);
    const std::string outer_result = has_outer ? result_of(cell.outer) : "not started";
    const std::string close_result = has_close ? result_of(close_op) : "not started";
    const std::string send_result = result_of(cell.started);
    const seqnum_t manager_out = next_out(sess);
    const seqnum_t manager_in = next_in(sess);

    // The arm's values as read, in the form its TEST spells them out.
    const std::string reading =
        "CloseAndSendExpect{.inside = " + in_quotes(inside) +
        ", .send_to_app = " + in_quotes(send_to_app) + ", .order = " + literal(cell.order) +
        ", .callbacks = " + literal(cell.callbacks) + ", .outer = " + in_quotes(outer_result) +
        ", .close = " + in_quotes(close_result) + ", .send = " + in_quotes(send_result) +
        ", .wire = " + literal(wire) + ", .retained = " + literal(retained) +
        ", .next_out = " + std::to_string(manager_out) +
        ", .next_in = " + std::to_string(manager_in) + ", .store_next_out = " + literal(store_out) +
        ", .store_next_in = " + literal(store_in) + ", .at_the_end = " + in_quotes(at_the_end) +
        ", .writes_after_close = " + std::to_string(f.live_writes.begun_after_close) +
        ", .writes_refused = " + std::to_string(f.live_writes.refused_after_close) +
        "}; inside the starting callback: onLogout calls " +
        std::to_string(cell.inside.on_logout_calls) + ", Logout toAdmin calls " +
        std::to_string(cell.inside.logout_to_admin_calls) + ", the close " +
        (close_completed_inside ? "completed" : "not completed") + ", send(INNER) " +
        (cell.inside.started_completed ? "completed" : "not completed") +
        "; transport close() calls " + std::to_string(f.live_writes.closes) +
        ", live writes started " + std::to_string(f.live_writes.started) + ", most in flight " +
        std::to_string(f.live_writes.max_in_flight) + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);

    // A session that no close() has closed is closed here, so that nothing of it is
    // left running when the cell returns.
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal), "CallbackSend::close_and_send_teardown");
    }

    ASSERT_TRUE(cell.inside.read) << "PATH NOT DRIVEN: the starting callback never ran. "
                                  << reading;
    EXPECT_TRUE(completed) << "every operation must complete within the pump's bound; "
                           << pending_at_the_bound << reading;

    // Inside the starting callback, after its last co_spawn returned.
    if (has_close && !close_started_by_the_body) {
        EXPECT_EQ(cell.inside.lifecycle, "open")
            << "inside the callback after the start, the lifecycle is open. " << reading;
    }
    EXPECT_EQ(inside, expect.inside)
        << "inside the callback after the starts, the session's FSM state and lifecycle. "
        << reading;
    EXPECT_EQ(cell.inside.on_logout_calls, 0)
        << "inside the callback after the starts, onLogout has not run. " << reading;
    EXPECT_EQ(cell.inside.logout_to_admin_calls, 0)
        << "inside the callback after the starts, no Logout's toAdmin other than the starting "
           "callback has run. "
        << reading;
    EXPECT_FALSE(close_completed_inside)
        << "inside the callback after the starts, the close has not completed. " << reading;
    EXPECT_FALSE(cell.inside.started_completed)
        << "inside the callback after the starts, the send has not completed. " << reading;

    // What the shape's row states, spelled out apart from the arm's values.
    const bool inner_on_the_wire = frame_with_id(wire_full, "B41-INNER") != nullptr;
    const bool inner_retained = std::ranges::any_of(
        retained_full, [](const std::string& frame) { return field(frame, 11) == "B41-INNER"; });
    const bool logout_is_last = !wire_full.empty() && field(wire_full.back(), 35) == "5";
    switch (shape) {
        case OneCallbackStarts::terminal_close_then_send_in_to_app:
        case OneCallbackStarts::graceful_close_then_send_in_to_app:
        case OneCallbackStarts::send_in_the_closes_logout_to_admin: {
            EXPECT_EQ(cell.started.err, std::optional<error>{error::session_invalid_state_for_send})
                << "the send returns session_invalid_state_for_send. " << reading;
            EXPECT_FALSE(cell.started.threw) << reading;
            EXPECT_EQ(send_to_app, "never ran")
                << "a send that is refused does not reach its toApp. " << reading;
            EXPECT_FALSE(inner_on_the_wire)
                << "nothing of the refused send is transmitted. " << reading;
            EXPECT_FALSE(inner_retained) << "nothing of the refused send is stored. " << reading;
            // The numbers taken after the Logon's: the outer frame's where a send
            // calls the callback, and the Logout's where the close is graceful.
            const seqnum_t taken = (in_to_app ? 1U : 0U) + (mode == close_mode::graceful ? 1U : 0U);
            EXPECT_EQ(manager_out, 2U + taken)
                << "the refused send consumes no MsgSeqNum. " << reading;
            if (mode == close_mode::graceful) {
                EXPECT_TRUE(logout_is_last)
                    << "the Logout is the last frame transmitted. " << reading;
            }
            break;
        }
        case OneCallbackStarts::send_then_graceful_close_in_to_app: {
            EXPECT_EQ(send_to_app, "deferred") << reading;
            ASSERT_GE(wire_full.size(), 2U)
                << "the send's frame and then the Logout must be transmitted. " << reading;
            const std::string& before_last = wire_full[wire_full.size() - 2];
            EXPECT_EQ(field(before_last, 11), "B41-INNER")
                << "the send's frame is transmitted, then the Logout. " << reading;
            EXPECT_TRUE(logout_is_last)
                << "the send's frame is transmitted, then the Logout. " << reading;
            EXPECT_EQ(seq_of(wire_full.back()), seq_of(before_last) + 1)
                << "the Logout carries the MsgSeqNum after the send's. " << reading;
            break;
        }
        case OneCallbackStarts::graceful_close_then_send_in_from_app: {
            EXPECT_EQ(send_to_app, "nested")
                << "the close has not begun, so the send is admitted and its toApp runs inside "
                   "fromApp. "
                << reading;
            EXPECT_EQ(send_result, "ok") << "the send is admitted. " << reading;
            ASSERT_EQ(wire_full.size(), 2U)
                << "the send's frame and then the Logout must be transmitted. " << reading;
            EXPECT_EQ(field(wire_full[0], 11), "B41-INNER")
                << "the send's frame is transmitted, then the Logout. " << reading;
            EXPECT_TRUE(logout_is_last)
                << "the send's frame is transmitted, then the Logout. " << reading;
            EXPECT_EQ(close_result, "ok") << reading;
            break;
        }
        case OneCallbackStarts::send_in_the_confirming_logouts_to_admin: {
            // 103 (FR-021, research D4.6): from the confirming Logout's toAdmin on, a Logout
            // of the session is in flight, so the send is refused whether or not the
            // Logout's emit suspends; with no store the session has also left Active.
            EXPECT_EQ(cell.started.err, std::optional<error>{error::session_invalid_state_for_send})
                << "the send returns session_invalid_state_for_send. " << reading;
            EXPECT_FALSE(cell.started.threw) << reading;
            EXPECT_EQ(send_to_app, "never ran")
                << "a send that is refused does not reach its toApp. " << reading;
            EXPECT_FALSE(inner_on_the_wire)
                << "nothing of the refused send is transmitted. " << reading;
            EXPECT_FALSE(inner_retained) << "nothing of the refused send is stored. " << reading;
            ASSERT_FALSE(wire_full.empty()) << "the confirming Logout is transmitted. " << reading;
            EXPECT_TRUE(logout_is_last)
                << "no frame is transmitted after the confirming Logout. " << reading;
            break;
        }
    }

    // The arm's values.
    EXPECT_EQ(send_to_app, expect.send_to_app)
        << "where the toApp of the send the callback started ran. " << reading;
    EXPECT_EQ(cell.order, expect.order)
        << "the order of the starting callback's return, onLogout, each transmit and the "
           "completions, each with the session's FSM state and lifecycle at that moment. "
        << reading;
    EXPECT_EQ(cell.callbacks, expect.callbacks)
        << "the other toApp and toAdmin calls, each with the session's FSM state and lifecycle "
           "on its entry. "
        << reading;
    EXPECT_EQ(outer_result, expect.outer)
        << "the result of the operation that called the callback. " << reading;
    EXPECT_EQ(close_result, expect.close) << "the result of the close. " << reading;
    EXPECT_EQ(send_result, expect.send)
        << "the result of the send the callback started. " << reading;
    EXPECT_EQ(wire, expect.wire) << "what was transmitted. " << reading;
    EXPECT_EQ(has_store, !expect.retained.empty())
        << "the arm's values and the session disagree on whether there is a store. " << reading;
    EXPECT_EQ(retained, expect.retained) << "what the store retained. " << reading;
    if (has_store) {
        // A transmitted frame is retained byte for byte under its own number.
        for (const auto& frame : wire_full) {
            const seqnum_t seq = seq_of(frame);
            ASSERT_TRUE(seq >= 1 && seq <= kRetainedThrough)
                << "a transmitted frame carries a MsgSeqNum outside the range read. " << reading;
            EXPECT_EQ(retained_full[seq - 1], frame)
                << "the store's frame under outbound 34=" << seq
                << " is not the frame transmitted with that number. " << reading;
        }
        EXPECT_EQ(store_out, expect.store_next_out)
            << "the store's next outbound number. " << reading;
    }
    EXPECT_EQ(manager_out, expect.next_out) << "the manager's next outbound number. " << reading;
    EXPECT_EQ(manager_in, expect.next_in) << "the manager's next inbound number. " << reading;
    if (expect.store_next_in) {
        EXPECT_EQ(store_in, expect.store_next_in) << "the store's next inbound number. " << reading;
    }
    EXPECT_EQ(at_the_end, expect.at_the_end)
        << "the session's FSM state and lifecycle once every operation completed. " << reading;
    EXPECT_EQ(f.live_writes.begun_after_close, expect.writes_after_close)
        << "the writes begun after the transport's close(). " << reading;
    EXPECT_EQ(f.live_writes.refused_after_close, expect.writes_refused)
        << "the writes the transport refused. " << reading;
    EXPECT_LE(f.live_writes.max_in_flight, 1) << "one live write in flight at a time. " << reading;
}

}  // namespace

// toApp starts a terminal close and then a send. The close runs first and the send is
// refused.
TEST(CallbackSend, ToAppStartsCloseThenSend_Terminal) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::terminal_close_then_send_in_to_app, StoreKind::memory,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "send(INNER) completes [Disconnected closed_drained]",
                      "transmit 35=D 34=2 11=B41-OUTER [Disconnected closed_drained]",
                      "send(OUTER) completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "ok",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=D 34=2 11=B41-OUTER"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsCloseThenSend_Terminal_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::terminal_close_then_send_in_to_app, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "send(INNER) completes [Disconnected closed_drained]",
                      "send(OUTER) completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "dispatch_aborted",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsCloseThenSend_Terminal_FileStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::terminal_close_then_send_in_to_app, StoreKind::file,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "send(INNER) completes [Disconnected closed_drained]",
                      "transmit 35=D 34=2 11=B41-OUTER [Disconnected closed_drained]",
                      "send(OUTER) completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "ok",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=D 34=2 11=B41-OUTER"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsCloseThenSend_Terminal_FileStore_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::terminal_close_then_send_in_to_app, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "send(INNER) completes [Disconnected closed_drained]",
                      "send(OUTER) completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "dispatch_aborted",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsCloseThenSend_Terminal_NoStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::terminal_close_then_send_in_to_app, StoreKind::none,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active open]",
                      "send(OUTER) completes [Active open]", "onLogout [Disconnected closing]",
                      "close completes [Disconnected closed_drained]",
                      "send(INNER) completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "ok",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=D 34=2 11=B41-OUTER"},
            .retained = {},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsCloseThenSend_Terminal_NoStore_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::terminal_close_then_send_in_to_app, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{.inside = "Active open",
                           .send_to_app = "never ran",
                           .order = {"toApp returns [Active open]",
                                     "transmit 35=D 34=2 11=B41-OUTER [Active open]",
                                     "onLogout [Disconnected closing]",
                                     "send(INNER) completes [Disconnected closing]",
                                     "send(OUTER) completes [Disconnected closing]",
                                     "close completes [Disconnected closed_drained]"},
                           .callbacks = {},
                           .outer = "ok",
                           .close = "ok",
                           .send = "session_invalid_state_for_send",
                           .wire = {"35=D 34=2 11=B41-OUTER"},
                           .retained = {},
                           .next_out = 3,
                           .next_in = 2,
                           .store_next_out = {},
                           .store_next_in = {},
                           .at_the_end = "Disconnected closed_drained",
                           .writes_after_close = 0,
                           .writes_refused = 0});
}

// toApp starts a graceful close and then a send. The send resumes while the close is
// emitting its Logout, with the session still Active, and is refused because a close has
// begun.
TEST(CallbackSend, ToAppStartsCloseThenSend_Graceful) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_to_app, StoreKind::memory,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]", "send(INNER) completes [Active closing]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send(OUTER) completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = 4,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsCloseThenSend_Graceful_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_to_app, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]", "send(INNER) completes [Active closing]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send(OUTER) completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = 4,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsCloseThenSend_Graceful_FileStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_to_app, StoreKind::file,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]", "send(INNER) completes [Active closing]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send(OUTER) completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = 4,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsCloseThenSend_Graceful_FileStore_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_to_app, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]", "send(INNER) completes [Active closing]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send(OUTER) completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = 4,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsCloseThenSend_Graceful_NoStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_to_app, StoreKind::none,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active open]",
                      "send(OUTER) completes [Active open]", "transmit 35=5 34=3 [Active closing]",
                      "onLogout [LogoutSent closing]", "send(INNER) completes [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsCloseThenSend_Graceful_NoStore_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_to_app, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active open]",
                      "send(INNER) completes [Active closing]",
                      "send(OUTER) completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=5 34=3"},
            .retained = {},
            .next_out = 4,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

// toApp starts a send and then a graceful close. The send resumes first and is admitted.
TEST(CallbackSend, ToAppStartsSendThenClose_Graceful) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_then_graceful_close_in_to_app, StoreKind::memory,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "deferred",
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send(OUTER) completes [Active closing]",
                      "transmit 35=D 34=3 11=B41-INNER [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=4 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=D 34=3 11=B41-INNER", "35=5 34=4"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=D 34=3 11=B41-INNER",
                         "35=5 34=4"},
            .next_out = 5,
            .next_in = 2,
            .store_next_out = 5,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsSendThenClose_Graceful_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_then_graceful_close_in_to_app, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "deferred",
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send(OUTER) completes [Active closing]",
                      "transmit 35=D 34=3 11=B41-INNER [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=4 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=D 34=3 11=B41-INNER", "35=5 34=4"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=D 34=3 11=B41-INNER",
                         "35=5 34=4"},
            .next_out = 5,
            .next_in = 2,
            .store_next_out = 5,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsSendThenClose_Graceful_FileStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_then_graceful_close_in_to_app, StoreKind::file,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "deferred",
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send(OUTER) completes [Active closing]",
                      "transmit 35=D 34=3 11=B41-INNER [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=4 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=D 34=3 11=B41-INNER", "35=5 34=4"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=D 34=3 11=B41-INNER",
                         "35=5 34=4"},
            .next_out = 5,
            .next_in = 2,
            .store_next_out = 5,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsSendThenClose_Graceful_FileStore_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_then_graceful_close_in_to_app, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "deferred",
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active closing]",
                      "send(OUTER) completes [Active closing]",
                      "transmit 35=D 34=3 11=B41-INNER [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=4 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=D 34=3 11=B41-INNER", "35=5 34=4"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-OUTER", "35=D 34=3 11=B41-INNER",
                         "35=5 34=4"},
            .next_out = 5,
            .next_in = 2,
            .store_next_out = 5,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsSendThenClose_Graceful_NoStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_then_graceful_close_in_to_app, StoreKind::none,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "deferred",
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active open]",
                      "send(OUTER) completes [Active open]",
                      "transmit 35=D 34=3 11=B41-INNER [Active open]",
                      "send(INNER) completes [Active open]", "transmit 35=5 34=4 [Active closing]",
                      "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=D 34=3 11=B41-INNER", "35=5 34=4"},
            .retained = {},
            .next_out = 5,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAppStartsSendThenClose_Graceful_NoStore_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_then_graceful_close_in_to_app, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "deferred",
            .order = {"toApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-OUTER [Active open]",
                      "send(OUTER) completes [Active closing]",
                      "transmit 35=D 34=3 11=B41-INNER [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=4 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-OUTER", "35=D 34=3 11=B41-INNER", "35=5 34=4"},
            .retained = {},
            .next_out = 5,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

// The toAdmin of a graceful close's Logout starts a send. The close has begun, so the
// send is refused.
TEST(CallbackSend, LogoutToAdminStartsSend_GracefulClose) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_in_the_closes_logout_to_admin, StoreKind::memory,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active closing",
            .send_to_app = "never ran",
            .order = {"toAdmin(35=5) returns [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "not started",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, LogoutToAdminStartsSend_GracefulClose_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_in_the_closes_logout_to_admin, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active closing",
            .send_to_app = "never ran",
            .order = {"toAdmin(35=5) returns [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "not started",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, LogoutToAdminStartsSend_GracefulClose_FileStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_in_the_closes_logout_to_admin, StoreKind::file,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active closing",
            .send_to_app = "never ran",
            .order = {"toAdmin(35=5) returns [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "not started",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, LogoutToAdminStartsSend_GracefulClose_FileStore_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_in_the_closes_logout_to_admin, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active closing",
            .send_to_app = "never ran",
            .order = {"toAdmin(35=5) returns [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "not started",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, LogoutToAdminStartsSend_GracefulClose_NoStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_in_the_closes_logout_to_admin, StoreKind::none,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active closing",
            .send_to_app = "never ran",
            .order = {"toAdmin(35=5) returns [Active closing]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "send(INNER) completes [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "not started",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, LogoutToAdminStartsSend_GracefulClose_NoStore_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_in_the_closes_logout_to_admin, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active closing",
            .send_to_app = "never ran",
            .order = {"toAdmin(35=5) returns [Active closing]",
                      "transmit 35=5 34=2 [Active closing]",
                      "send(INNER) completes [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .outer = "not started",
            .close = "ok",
            .send = "session_invalid_state_for_send",
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

// fromApp starts a graceful close and then a send. The close waits for fromApp to return
// and has not begun; a send started in fromApp does not wait, so it is admitted and its
// toApp runs inside fromApp.
TEST(CallbackSend, FromAppStartsCloseThenSend_Graceful) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_from_app, StoreKind::memory,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "nested",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=D 34=2 11=B41-INNER [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-INNER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-INNER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsCloseThenSend_Graceful_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_from_app, StoreKind::memory,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "nested",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=D 34=2 11=B41-INNER [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-INNER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-INNER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsCloseThenSend_Graceful_FileStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_from_app, StoreKind::file,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "nested",
            .order = {"fromApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-INNER [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-INNER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-INNER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = 3,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsCloseThenSend_Graceful_FileStore_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_from_app, StoreKind::file,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "nested",
            .order = {"fromApp returns [Active open]",
                      "transmit 35=D 34=2 11=B41-INNER [Active closing]",
                      "send(INNER) completes [Active closing]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-INNER", "35=5 34=3"},
            .retained = {"35=A 34=1", "35=D 34=2 11=B41-INNER", "35=5 34=3", "none"},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = 4,
            .store_next_in = 3,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsCloseThenSend_Graceful_NoStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_from_app, StoreKind::none,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "nested",
            .order = {"transmit 35=D 34=2 11=B41-INNER [Active open]",
                      "fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "send(INNER) completes [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-INNER", "35=5 34=3"},
            .retained = {},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsCloseThenSend_Graceful_NoStore_LiveWrite) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::graceful_close_then_send_in_from_app, StoreKind::none,
        TransportKind::live_suspending_write,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "nested",
            .order = {"transmit 35=D 34=2 11=B41-INNER [Active open]",
                      "fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "send(INNER) completes [Active closing]",
                      "transmit 35=5 34=3 [Active closing]", "onLogout [LogoutSent closing]",
                      "close completes [Disconnected closed_drained]"},
            .callbacks = {"toApp [Active open]", "toAdmin 35=5 [Active closing]"},
            .outer = "ok",
            .close = "ok",
            .send = "ok",
            .wire = {"35=D 34=2 11=B41-INNER", "35=5 34=3"},
            .retained = {},
            .next_out = 4,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

// The peer starts the logout; the toAdmin of the Logout that confirms it starts a send. 103
// (FR-021, research D4.6) refuses a send while a Logout of the session is in flight, so the
// send is refused on every arm and no frame follows the confirming Logout. That supersedes
// the limitation these arms pinned (`.specify/563-564-callback-send.md` §7, the bullet on a
// logout the peer began, annotated there). The arm with no store reaches the same ending
// with the session already out of Active. On the synchronous sink only: the row of this
// shape names it.
TEST(CallbackSend, LogoutToAdminStartsSend_PeerLogout) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_in_the_confirming_logouts_to_admin, StoreKind::memory,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toAdmin(35=5) returns [Active open]", "send(INNER) completes [Active open]",
                      "transmit 35=5 34=2 [Active open]", "onLogout [Disconnected open]",
                      "on_inbound_frame completes [Disconnected open]"},
            .callbacks = {},
            .outer = "ok",
            .close = "not started",
            .send = "session_invalid_state_for_send",
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected open",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, LogoutToAdminStartsSend_PeerLogout_FileStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_in_the_confirming_logouts_to_admin, StoreKind::file,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toAdmin(35=5) returns [Active open]", "send(INNER) completes [Active open]",
                      "transmit 35=5 34=2 [Active open]", "onLogout [Disconnected open]",
                      "on_inbound_frame completes [Disconnected open]"},
            .callbacks = {},
            .outer = "ok",
            .close = "not started",
            .send = "session_invalid_state_for_send",
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = 3,
            .at_the_end = "Disconnected open",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, LogoutToAdminStartsSend_PeerLogout_NoStore) {
    run_close_and_send_in_one_callback(
        OneCallbackStarts::send_in_the_confirming_logouts_to_admin, StoreKind::none,
        TransportKind::sync_capture,
        CloseAndSendExpect{
            .inside = "Active open",
            .send_to_app = "never ran",
            .order = {"toAdmin(35=5) returns [Active open]", "transmit 35=5 34=2 [Active open]",
                      "onLogout [Disconnected open]",
                      "on_inbound_frame completes [Disconnected open]",
                      "send(INNER) completes [Disconnected open]"},
            .callbacks = {},
            .outer = "ok",
            .close = "not started",
            .send = "session_invalid_state_for_send",
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected open",
            .writes_after_close = 0,
            .writes_refused = 0});
}

namespace {

// ── A close that waits while another close runs first ────────────────────────
//
// `.specify/563-564-callback-send.md` §3, "New cells", the row of a close that waits
// while another close runs first; §2.1a "Where the wait sits".

// What one arm must show. Each TEST spells its arm's values out.
struct BehindAnotherCloseExpect {
    // In the order they happen, each followed by the session's FSM state and
    // lifecycle at that moment: fromApp's return, the start of the other close,
    // onLogout, every transmit, the completion of on_inbound_frame and the
    // completion of the close fromApp started. The completion of the other close is
    // not in it: co_spawn posts the completion handler of a coroutine that never
    // suspended, so where that handler runs says nothing about the close.
    std::vector<std::string> order;
    // As CloseExpect::callbacks.
    std::vector<std::string> callbacks;
    // The result of on_inbound_frame, of the close fromApp started and of the other
    // close, as result_of() spells it.
    std::string inbound;
    std::string callbacks_close;
    std::string other_close;
    // The session's FSM state and lifecycle when the co_spawn that started the other
    // close returned.
    std::string after_the_other_start;
    // How often the hook installed with set_close_flush_hook ran.
    int flush_hook_calls = 0;
    // As the members of CloseExpect with these names.
    std::vector<std::string> wire;
    std::vector<std::string> retained;
    seqnum_t next_out = 0;
    seqnum_t next_in = 0;
    std::optional<seqnum_t> store_next_out;
    std::optional<seqnum_t> store_next_in;
    std::size_t writes_after_close = 0;
    std::size_t writes_refused = 0;
};

// fromApp for an inbound 35=D starts a close. Before the io_context runs, the cell
// has queued the frame's delivery and, behind it, a handler that starts another close
// of the same mode. That handler is then ahead of the post the callback's close
// makes, so the other close runs first.
void run_close_behind_another_close(close_mode mode, StoreKind store, TransportKind transport,
                                    const BehindAnotherCloseExpect& expect) {
    Fixture f{ExecKind::io_context, store};
    auto cfg = f.cfg();
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    Session sess{f.engine, cfg};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);
    ASSERT_EQ(sess.state(), fsm_state::Active) << "setup: session left Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";
    ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";

    const auto ex = sess.executor().underlying();
    int flush_hook_calls = 0;
    sess.set_close_flush_hook([&] {
        ++flush_hook_calls;
        return expected_t<void>{};
    });

    // cell.outer is on_inbound_frame, cell.started the close fromApp starts.
    CloseCell cell{f, sess};
    SendOutcome other_close;
    bool other_started = false;
    bool other_started_before_the_callback = false;
    bool callbacks_close_done_at_the_other_start = false;
    std::string after_the_other_start = "not recorded";

    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_to_app = [&] { cell.callback("toApp"); };
    f.app->on_to_admin = [&](std::string_view msg_type) { cell.to_admin(msg_type); };
    f.app->on_from_app = [&] {
        if (cell.inside.read) return;
        other_started_before_the_callback = other_started;
        // A build with asserts may stop inside the co_spawn; these two lines
        // bracket it.
        std::fprintf(stderr, "[ B41 ] fromApp: starting Session::close\n");
        asio::co_spawn(ex, sess.close(mode), cell.completes(cell.started, "the callback's close"));
        std::fprintf(stderr, "[ B41 ] fromApp: co_spawn returned\n");
        cell.read_inside_callback();
        cell.note("fromApp returns");
    };

    const auto inbound = peer_frame("D", 2,
                                    "11=PEER-1\x01"
                                    "54=1\x01"
                                    "55=AAPL\x01");
    asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{inbound}),
                   cell.completes(cell.outer, "on_inbound_frame"));
    asio::post(ex, [&] {
        other_started = true;
        callbacks_close_done_at_the_other_start = cell.started.done;
        cell.note("the other close starts");
        asio::co_spawn(ex, sess.close(mode), record_into(other_close));
        after_the_other_start = where_is(sess);
    });

    const auto pending = [&] {
        return std::string(cell.outer.done ? "" : "on_inbound_frame had not completed; ") +
               (other_started ? "" : "the other close had not started; ") +
               (other_close.done ? "" : "the other close had not completed; ") +
               (cell.started.done ? "" : "the callback's close had not completed; ");
    };
    // A graceful close waits for a peer Logout; everything the arm expects before
    // the end of that wait has happened once on_inbound_frame completed and
    // onLogout ran.
    bool completed = true;
    if (mode == close_mode::graceful) {
        completed = f.end_logout_wait_when(
            [&] { return cell.outer.done && other_started && cell.on_logout_calls > 0; },
            [&] { return pending() + (cell.on_logout_calls > 0 ? "" : "onLogout had not run"); },
            std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms},
            "CallbackSend::behind_another_close_logout_wait");
    }
    // Bounded: an operation that does not complete is reported below, not waited for.
    completed = completed && fixpp::test_support::pump_until(
                                 f.ioc,
                                 [&] {
                                     return cell.outer.done && other_close.done &&
                                            (cell.started.done || !cell.inside.read);
                                 },
                                 kClosePumpBound, fixpp::test_support::kPumpSlice,
                                 "CallbackSend::behind_another_close");
    // Recorded before the drain, which completes what it cancels.
    const std::string pending_at_the_bound = completed ? std::string{} : pending();
    if (!completed) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                        "CallbackSend::behind_another_close");
    }

    const bool has_store = session_test_access::store(sess) != nullptr;
    std::vector<std::string> retained_full;
    const std::vector<std::string> retained = retained_frames(f, sess, retained_full);
    const std::optional<seqnum_t> store_out = store_next(f, sess, direction_t::outbound);
    const std::optional<seqnum_t> store_in = store_next(f, sess, direction_t::inbound);
    // Read after the store reads, which run the io_context.
    const std::vector<std::string> wire_full(
        f.wire.begin() + static_cast<std::ptrdiff_t>(cell.wire_before), f.wire.end());
    std::vector<std::string> wire;
    // NOLINTNEXTLINE(performance-inefficient-vector-operation): test bookkeeping, built once
    for (const auto& frame : wire_full) wire.push_back(brief(frame));
    const std::string at_the_end = where_is(sess);
    const std::string inbound_result = result_of(cell.outer);
    const std::string callbacks_close_result = result_of(cell.started);
    const std::string other_close_result = result_of(other_close);
    const seqnum_t manager_out = next_out(sess);
    const seqnum_t manager_in = next_in(sess);

    // The arm's values as read, in the form its TEST spells them out.
    const std::string reading =
        "BehindAnotherCloseExpect{.order = " + literal(cell.order) +
        ", .callbacks = " + literal(cell.callbacks) + ", .inbound = " + in_quotes(inbound_result) +
        ", .callbacks_close = " + in_quotes(callbacks_close_result) +
        ", .other_close = " + in_quotes(other_close_result) +
        ", .after_the_other_start = " + in_quotes(after_the_other_start) +
        ", .flush_hook_calls = " + std::to_string(flush_hook_calls) + ", .wire = " + literal(wire) +
        ", .retained = " + literal(retained) + ", .next_out = " + std::to_string(manager_out) +
        ", .next_in = " + std::to_string(manager_in) + ", .store_next_out = " + literal(store_out) +
        ", .store_next_in = " + literal(store_in) +
        ", .writes_after_close = " + std::to_string(f.live_writes.begun_after_close) +
        ", .writes_refused = " + std::to_string(f.live_writes.refused_after_close) +
        "}; inside fromApp after the start: " + cell.inside.state + " " + cell.inside.lifecycle +
        ", onLogout calls " + std::to_string(cell.inside.on_logout_calls) +
        ", Logout toAdmin calls " + std::to_string(cell.inside.logout_to_admin_calls) +
        ", the callback's close " +
        (cell.inside.started_completed ? "completed" : "not completed") + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + "; at the end: " + at_the_end +
        "; transport close() calls " + std::to_string(f.live_writes.closes) +
        ", live writes started " + std::to_string(f.live_writes.started) + ", most in flight " +
        std::to_string(f.live_writes.max_in_flight) +
        ". Close mode of both closes: " + (mode == close_mode::terminal ? "terminal" : "graceful") +
        ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);

    // A session that no close() has closed is closed here, so that nothing of it is
    // left running when the cell returns.
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal),
                    "CallbackSend::behind_another_close_teardown");
    }

    ASSERT_TRUE(cell.inside.read) << "PATH NOT DRIVEN: fromApp did not start its close. "
                                  << reading;
    ASSERT_FALSE(other_started_before_the_callback)
        << "PATH NOT DRIVEN: the other close had started before fromApp started its own. "
        << reading;
    ASSERT_TRUE(other_started) << "PATH NOT DRIVEN: the other close never started. " << reading;
    ASSERT_FALSE(callbacks_close_done_at_the_other_start)
        << "PATH NOT DRIVEN: the callback's close had completed before the other close started. "
        << reading;
    EXPECT_TRUE(completed) << "every operation must complete within the pump's bound; "
                           << pending_at_the_bound << reading;

    EXPECT_EQ(cell.inside.lifecycle, "open")
        << "inside the callback after the start, the lifecycle is open. " << reading;
    EXPECT_EQ(cell.inside.state, "Active")
        << "inside the callback after the start, the session is Active. " << reading;
    EXPECT_EQ(cell.inside.on_logout_calls, 0)
        << "inside the callback after the start, onLogout has not run. " << reading;
    EXPECT_EQ(cell.inside.logout_to_admin_calls, 0)
        << "inside the callback after the start, the Logout's toAdmin has not run. " << reading;
    EXPECT_FALSE(cell.inside.started_completed)
        << "inside the callback after the start, the close it started has not completed. "
        << reading;

    // What the row states, spelled out apart from the arm's values.
    EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;
    EXPECT_EQ(at_the_end, "Disconnected closed_drained")
        << "the lifecycle ends closed_drained. " << reading;
    EXPECT_FALSE(cell.started.threw) << reading;
    EXPECT_FALSE(other_close.threw) << reading;
    if (mode == close_mode::terminal) {
        ASSERT_EQ(after_the_other_start, "Disconnected closed_drained")
            << "PATH NOT DRIVEN: the other close must run to its end without suspending, so that "
               "it is finished when the callback's close resumes. "
            << reading;
        EXPECT_EQ(cell.started.err, std::optional<error>{error::session_already_closed})
            << "the callback's close returns exactly session_already_closed. " << reading;
        EXPECT_EQ(other_close.err, std::optional<error>{}) << reading;
        EXPECT_EQ(flush_hook_calls, 0) << "a terminal close does not call the hook. " << reading;
    } else {
        EXPECT_EQ(callbacks_close_result, other_close_result)
            << "the callback's close joins the other one: both return the same result. " << reading;
        EXPECT_EQ(std::ranges::count_if(
                      wire_full, [](const std::string& frame) { return field(frame, 35) == "5"; }),
                  1)
            << "the Logout is transmitted once. " << reading;
        EXPECT_EQ(flush_hook_calls, 1) << "the hook has run once. " << reading;
    }

    // The arm's values.
    EXPECT_EQ(cell.order, expect.order)
        << "the order of fromApp's return, the start of the other close, onLogout, each "
           "transmit and the completions, each with the session's FSM state and lifecycle at "
           "that moment. "
        << reading;
    EXPECT_EQ(cell.callbacks, expect.callbacks)
        << "the toApp and toAdmin calls, each with the session's FSM state and lifecycle on its "
           "entry. "
        << reading;
    EXPECT_EQ(inbound_result, expect.inbound) << "the result of on_inbound_frame. " << reading;
    EXPECT_EQ(callbacks_close_result, expect.callbacks_close)
        << "the result of the close fromApp started. " << reading;
    EXPECT_EQ(other_close_result, expect.other_close)
        << "the result of the other close. " << reading;
    EXPECT_EQ(after_the_other_start, expect.after_the_other_start)
        << "the session when the co_spawn that started the other close returned. " << reading;
    EXPECT_EQ(flush_hook_calls, expect.flush_hook_calls)
        << "how often the close's flush hook ran. " << reading;
    EXPECT_EQ(wire, expect.wire) << "what was transmitted. " << reading;
    EXPECT_EQ(has_store, !expect.retained.empty())
        << "the arm's values and the session disagree on whether there is a store. " << reading;
    EXPECT_EQ(retained, expect.retained) << "what the store retained. " << reading;
    if (has_store) {
        EXPECT_EQ(store_out, expect.store_next_out)
            << "the store's next outbound number. " << reading;
    }
    EXPECT_EQ(manager_out, expect.next_out) << "the manager's next outbound number. " << reading;
    EXPECT_EQ(manager_in, expect.next_in) << "the manager's next inbound number. " << reading;
    if (expect.store_next_in) {
        EXPECT_EQ(store_in, expect.store_next_in) << "the store's next inbound number. " << reading;
    }
    EXPECT_EQ(f.live_writes.begun_after_close, expect.writes_after_close)
        << "the writes begun after the transport's close(). " << reading;
    EXPECT_EQ(f.live_writes.refused_after_close, expect.writes_refused)
        << "the writes the transport refused. " << reading;
    EXPECT_LE(f.live_writes.max_in_flight, 1) << "one live write in flight at a time. " << reading;
}

}  // namespace

// Both closes terminal. The other close runs to its end without suspending, so the
// callback's close resumes on a closed session. One arm: the row fixes the synchronous
// sink, and a store whose calls suspend would let the other close suspend.
TEST(CallbackSend, FromAppStartsCloseBehindAnotherClose_Terminal) {
    run_close_behind_another_close(
        close_mode::terminal, StoreKind::memory, TransportKind::sync_capture,
        BehindAnotherCloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "the other close starts [Active open]", "onLogout [Disconnected closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .inbound = "ok",
            .callbacks_close = "session_already_closed",
            .other_close = "ok",
            .after_the_other_start = "Disconnected closed_drained",
            .flush_hook_calls = 0,
            .wire = {},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = 2,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

// Both closes graceful. The callback's close resumes while the other one is in flight and
// joins it; the hook installed with set_close_flush_hook counts the runs of a graceful
// close's body.
TEST(CallbackSend, FromAppStartsCloseBehindAnotherClose_Graceful) {
    run_close_behind_another_close(
        close_mode::graceful, StoreKind::memory, TransportKind::sync_capture,
        BehindAnotherCloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "the other close starts [Active open]", "transmit 35=5 34=2 [Active closing]",
                      "onLogout [LogoutSent closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .inbound = "ok",
            .callbacks_close = "ok",
            .other_close = "ok",
            .after_the_other_start = "Active closing",
            .flush_hook_calls = 1,
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsCloseBehindAnotherClose_Graceful_LiveWrite) {
    run_close_behind_another_close(
        close_mode::graceful, StoreKind::memory, TransportKind::live_suspending_write,
        BehindAnotherCloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "the other close starts [Active open]", "transmit 35=5 34=2 [Active closing]",
                      "onLogout [LogoutSent closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .inbound = "ok",
            .callbacks_close = "ok",
            .other_close = "ok",
            .after_the_other_start = "Active closing",
            .flush_hook_calls = 1,
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsCloseBehindAnotherClose_Graceful_FileStore) {
    run_close_behind_another_close(
        close_mode::graceful, StoreKind::file, TransportKind::sync_capture,
        BehindAnotherCloseExpect{
            .order = {"fromApp returns [Active open]", "the other close starts [Active open]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .inbound = "ok",
            .callbacks_close = "ok",
            .other_close = "ok",
            .after_the_other_start = "Active closing",
            .flush_hook_calls = 1,
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsCloseBehindAnotherClose_Graceful_FileStore_LiveWrite) {
    run_close_behind_another_close(
        close_mode::graceful, StoreKind::file, TransportKind::live_suspending_write,
        BehindAnotherCloseExpect{
            .order = {"fromApp returns [Active open]", "the other close starts [Active open]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .inbound = "ok",
            .callbacks_close = "ok",
            .other_close = "ok",
            .after_the_other_start = "Active closing",
            .flush_hook_calls = 1,
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = 3,
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsCloseBehindAnotherClose_Graceful_NoStore) {
    run_close_behind_another_close(
        close_mode::graceful, StoreKind::none, TransportKind::sync_capture,
        BehindAnotherCloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "the other close starts [Active open]", "transmit 35=5 34=2 [Active closing]",
                      "onLogout [LogoutSent closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .inbound = "ok",
            .callbacks_close = "ok",
            .other_close = "ok",
            .after_the_other_start = "LogoutSent closing",
            .flush_hook_calls = 1,
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsCloseBehindAnotherClose_Graceful_NoStore_LiveWrite) {
    run_close_behind_another_close(
        close_mode::graceful, StoreKind::none, TransportKind::live_suspending_write,
        BehindAnotherCloseExpect{
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "the other close starts [Active open]", "transmit 35=5 34=2 [Active closing]",
                      "onLogout [LogoutSent closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .inbound = "ok",
            .callbacks_close = "ok",
            .other_close = "ok",
            .after_the_other_start = "Active closing",
            .flush_hook_calls = 1,
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .writes_after_close = 0,
            .writes_refused = 0});
}

namespace {

// ── A close that begins late, a close cancelled while it waits, and a close started
//    in a lifecycle callback ────────────────────────────────────────────────────
//
// `.specify/563-564-callback-send.md` §3, "New cells": the rows of two application
// frames delivered by one coroutine, of a close that waits and is cancelled
// meanwhile, and of a close started in each lifecycle callback.

// What one arm of these cells must show. Each TEST spells its arm's values out.
struct ArmValues {
    // The session's FSM state and lifecycle on entry to the callback that starts
    // the close.
    std::string entered;
    // In the order they happen, each followed by the session's FSM state and
    // lifecycle at that moment: what the arm's hooks note, among them every
    // transmit, onLogout and the completion of each operation.
    std::vector<std::string> order;
    // As CloseExpect::callbacks.
    std::vector<std::string> callbacks;
    // The result of each operation of the arm, as "<operation>: <result>", with the
    // result as result_of() spells it.
    std::vector<std::string> results;
    // As the members of CloseExpect with these names, with the frames counted from
    // the construction of the arm's CloseCell.
    std::vector<std::string> wire;
    std::vector<std::string> retained;
    seqnum_t next_out = 0;
    seqnum_t next_in = 0;
    std::optional<seqnum_t> store_next_out;
    // Read on a FileStore only.
    std::optional<seqnum_t> store_next_in;
    // The session's FSM state and lifecycle when the arm's operations had completed.
    std::string at_the_end;
    std::size_t writes_after_close = 0;
    std::size_t writes_refused = 0;
};

std::string literal_of(const ArmValues& v) {
    return "ArmValues{.entered = " + in_quotes(v.entered) + ", .order = " + literal(v.order) +
           ", .callbacks = " + literal(v.callbacks) + ", .results = " + literal(v.results) +
           ", .wire = " + literal(v.wire) + ", .retained = " + literal(v.retained) +
           ", .next_out = " + std::to_string(v.next_out) +
           ", .next_in = " + std::to_string(v.next_in) +
           ", .store_next_out = " + literal(v.store_next_out) +
           ", .store_next_in = " + literal(v.store_next_in) +
           ", .at_the_end = " + in_quotes(v.at_the_end) +
           ", .writes_after_close = " + std::to_string(v.writes_after_close) +
           ", .writes_refused = " + std::to_string(v.writes_refused) + "}";
}

// Reads an arm's values once its operations have completed, or the pump's bound
// was reached. `full_wire` receives the transmitted frames' bytes.
ArmValues read_arm_values(Fixture& f, Session& sess, const CloseCell& cell, std::string entered,
                          std::vector<std::string> results, std::vector<std::string>& full_wire) {
    ArmValues got;
    got.entered = std::move(entered);
    got.results = std::move(results);
    // Read before the store reads, which run the io_context.
    got.at_the_end = where_is(sess);
    std::vector<std::string> retained_full;
    got.retained = retained_frames(f, sess, retained_full);
    got.store_next_out = store_next(f, sess, direction_t::outbound);
    // The fixture's reset_on_disconnect knob is set only by an arm whose subject is what
    // the reset left in the store.
    if (f.store_kind == StoreKind::file || f.reset_on_disconnect) {
        got.store_next_in = store_next(f, sess, direction_t::inbound);
    }
    full_wire.assign(f.wire.begin() + static_cast<std::ptrdiff_t>(cell.wire_before), f.wire.end());
    for (const auto& frame : full_wire) got.wire.push_back(brief(frame));
    got.order = cell.order;
    got.callbacks = cell.callbacks;
    got.next_out = next_out(sess);
    got.next_in = next_in(sess);
    got.writes_after_close = f.live_writes.begun_after_close;
    got.writes_refused = f.live_writes.refused_after_close;
    return got;
}

// What the starting callback read after its co_spawn returned.
std::string inside_text(const CloseCell& cell, const char* callback) {
    if (!cell.inside.read) return std::string("; ") + callback + " started no close";
    return std::string("; inside ") + callback + " after the start: " + cell.inside.state + " " +
           cell.inside.lifecycle + ", onLogout calls " +
           std::to_string(cell.inside.on_logout_calls) + ", Logout toAdmin calls " +
           std::to_string(cell.inside.logout_to_admin_calls) + ", the close " +
           (cell.inside.started_completed ? "completed" : "not completed");
}

std::string transport_text(const Fixture& f) {
    return "; transport close() calls " + std::to_string(f.live_writes.closes) +
           " of which through close_async " + std::to_string(f.live_writes.async_closes) +
           ", live writes started " + std::to_string(f.live_writes.started) + ", most in flight " +
           std::to_string(f.live_writes.max_in_flight);
}

void expect_arm_values(const ArmValues& got, const ArmValues& want, const std::string& reading) {
    EXPECT_EQ(got.entered, want.entered)
        << "the session on entry to the callback that starts the close. " << reading;
    EXPECT_EQ(got.order, want.order)
        << "the order of what the arm notes, each with the session's FSM state and lifecycle at "
           "that moment. "
        << reading;
    EXPECT_EQ(got.callbacks, want.callbacks)
        << "the other callbacks, each with the session's FSM state and lifecycle on its entry. "
        << reading;
    EXPECT_EQ(got.results, want.results) << "the result of each operation. " << reading;
    EXPECT_EQ(got.wire, want.wire) << "what was transmitted. " << reading;
    EXPECT_EQ(got.retained, want.retained) << "what the store retained. " << reading;
    EXPECT_EQ(got.next_out, want.next_out) << "the manager's next outbound number. " << reading;
    EXPECT_EQ(got.next_in, want.next_in) << "the manager's next inbound number. " << reading;
    EXPECT_EQ(got.store_next_out, want.store_next_out)
        << "the store's next outbound number. " << reading;
    EXPECT_EQ(got.store_next_in, want.store_next_in)
        << "the store's next inbound number. " << reading;
    EXPECT_EQ(got.at_the_end, want.at_the_end)
        << "the session when the arm's operations had completed. " << reading;
    EXPECT_EQ(got.writes_after_close, want.writes_after_close)
        << "the writes begun after the transport's close(). " << reading;
    EXPECT_EQ(got.writes_refused, want.writes_refused)
        << "the writes the transport refused. " << reading;
}

// The index in `order` of the first entry that begins with `what`, or the size
// of `order` when there is none.
std::size_t position_of(const std::vector<std::string>& order, std::string_view what) {
    const auto it = std::ranges::find_if(
        order, [&](const std::string& entry) { return entry.starts_with(what); });
    return static_cast<std::size_t>(it - order.begin());
}

// ── Two application frames delivered by one coroutine ────────────────────────
//
// §3, "New cells", the row of two application frames delivered by one coroutine;
// §2.1a "The close can be late".

// The first fromApp starts a terminal close. The two frames are delivered as the
// read pump delivers the complete frames of one read (Fixture::deliver_in_one_read).
void run_two_frames_in_one_read(StoreKind store, TransportKind transport, const ArmValues& expect) {
    Fixture f{ExecKind::io_context, store};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);
    ASSERT_EQ(sess.state(), fsm_state::Active) << "setup: session left Active";
    ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";

    const auto ex = sess.executor().underlying();
    CloseCell cell{f, sess};
    std::string entered = "not recorded";
    int from_app_calls = 0;
    bool delivery_threw = false;
    std::optional<std::vector<expected_t<void>>> delivered;

    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_to_app = [&] { cell.callback("toApp"); };
    f.app->on_to_admin = [&](std::string_view msg_type) { cell.to_admin(msg_type); };
    f.app->on_from_app = [&] {
        if (++from_app_calls != 1) {
            cell.note("fromApp for the second frame");
            return;
        }
        entered = where_is(sess);
        // A build with asserts may stop inside the co_spawn; these two lines
        // bracket it.
        std::fprintf(stderr, "[ B41 ] fromApp: starting Session::close\n");
        asio::co_spawn(ex, sess.close(close_mode::terminal),
                       cell.completes(cell.started, "the close"));
        std::fprintf(stderr, "[ B41 ] fromApp: co_spawn returned\n");
        cell.read_inside_callback();
        cell.note("fromApp for the first frame returns");
    };

    std::vector<std::vector<std::byte>> frames;
    frames.push_back(peer_frame("D", 2,
                                "11=PEER-1\x01"
                                "54=1\x01"
                                "55=AAPL\x01"));
    frames.push_back(peer_frame("D", 3,
                                "11=PEER-2\x01"
                                "54=1\x01"
                                "55=AAPL\x01"));
    asio::co_spawn(ex, Fixture::deliver_in_one_read(sess, std::move(frames)),
                   [&](std::exception_ptr ep, std::vector<expected_t<void>> results) {
                       delivery_threw = static_cast<bool>(ep);
                       delivered = std::move(results);
                       cell.note("the delivery completes");
                   });

    const auto pending = [&] {
        return std::string(delivered.has_value() ? "" : "the delivery had not completed; ") +
               (cell.started.done ? "" : "the close had not completed; ");
    };
    // Bounded: an operation that does not complete is reported below, not waited for.
    const bool completed = fixpp::test_support::pump_until(
        f.ioc, [&] { return delivered.has_value() && (cell.started.done || !cell.inside.read); },
        std::chrono::seconds{5}, fixpp::test_support::kPumpSlice,
        "CallbackSend::two_frames_in_one_read");
    // Recorded before the drain, which completes what it cancels.
    const std::string pending_at_the_bound = completed ? std::string{} : pending();
    if (!completed) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                        "CallbackSend::two_frames_in_one_read");
    }

    std::vector<std::string> results;
    if (!delivered.has_value()) {
        results.emplace_back("the delivery: not completed");
    } else if (delivery_threw) {
        results.emplace_back("the delivery: threw");
    } else {
        for (std::size_t i = 0; i < delivered->size(); ++i) {
            const expected_t<void>& r = (*delivered)[i];
            results.push_back(
                "frame " + std::to_string(i + 1) + ": " +
                (r ? std::string("ok") : "error " + std::to_string(static_cast<int>(r.error()))));
        }
    }
    results.push_back("the close: " + result_of(cell.started));
    std::vector<std::string> full_wire;
    const ArmValues got = read_arm_values(f, sess, cell, entered, results, full_wire);
    const std::string reading = literal_of(got) + inside_text(cell, "fromApp") +
                                "; fromApp calls " + std::to_string(from_app_calls) +
                                "; onLogout calls " + std::to_string(cell.on_logout_calls) +
                                transport_text(f) + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);

    // A session that no close() has closed is closed here, so that nothing of it is
    // left running when the cell returns.
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal),
                    "CallbackSend::two_frames_in_one_read_teardown");
    }

    ASSERT_TRUE(cell.inside.read) << "PATH NOT DRIVEN: fromApp did not start its close. "
                                  << reading;
    EXPECT_TRUE(completed) << "every operation must complete within the pump's bound; "
                           << pending_at_the_bound << reading;

    EXPECT_EQ(cell.inside.lifecycle, "open")
        << "inside the callback after the start, the lifecycle is open. " << reading;
    EXPECT_EQ(cell.inside.state, "Active")
        << "inside the callback after the start, the session is Active. " << reading;
    EXPECT_EQ(cell.inside.on_logout_calls, 0)
        << "inside the callback after the start, onLogout has not run. " << reading;
    EXPECT_FALSE(cell.inside.started_completed)
        << "inside the callback after the start, the close it started has not completed. "
        << reading;

    // What the row states, spelled out apart from the arm's values.
    EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;
    EXPECT_EQ(got.at_the_end, "Disconnected closed_drained")
        << "the lifecycle ends closed_drained. " << reading;
    EXPECT_EQ(result_of(cell.started), "ok") << "the close's result is ok. " << reading;
    ASSERT_TRUE(delivered.has_value() && !delivery_threw) << reading;
    const std::size_t second_from_app = position_of(got.order, "fromApp for the second frame");
    const std::size_t on_logout = position_of(got.order, "onLogout");
    if (store == StoreKind::file) {
        EXPECT_EQ(from_app_calls, 1)
            << "on a persistent store the second fromApp does not run. " << reading;
        // The ASSERT_TRUE on delivered.has_value() above returns when it is empty.
        // NOLINTBEGIN(bugprone-unchecked-optional-access)
        ASSERT_EQ(delivered->size(), 2U)
            << "the second frame's on_inbound_frame must have been awaited. " << reading;
        EXPECT_TRUE((*delivered)[1].has_value())
            << "the second frame's on_inbound_frame returns ok. " << reading;
        // NOLINTEND(bugprone-unchecked-optional-access)
        EXPECT_LT(on_logout, position_of(got.order, "the delivery completes"))
            << "the close has begun when the second frame's on_inbound_frame returns. " << reading;
    } else {
        EXPECT_EQ(from_app_calls, 2) << "on a volatile store the second fromApp runs. " << reading;
        EXPECT_LT(second_from_app, on_logout)
            << "the second fromApp runs before onLogout. " << reading;
    }

    // The arm's values.
    expect_arm_values(got, expect, reading);
}

}  // namespace

// The MemoryStore arms pin a disclosed limitation, not a wanted behaviour: on a volatile
// store the Active arm does not suspend after fromApp, so the second frame of the read is
// delivered, fromApp included, before the close that the first fromApp started begins
// (`.specify/563-564-callback-send.md` §2.1a, "The close can be late").
TEST(CallbackSend, FromAppStartsClose_Terminal_TwoFramesInOneRead) {
    run_two_frames_in_one_read(
        StoreKind::memory, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp for the first frame returns [Active open]",
                      "fromApp for the second frame [Active open]",
                      "the delivery completes [Active open]", "onLogout [Disconnected closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .results = {"frame 1: ok", "frame 2: ok", "the close: ok"},
            .wire = {},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 4,
            .store_next_out = 2,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Terminal_TwoFramesInOneRead_LiveWrite) {
    run_two_frames_in_one_read(
        StoreKind::memory, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp for the first frame returns [Active open]",
                      "fromApp for the second frame [Active open]",
                      "the delivery completes [Active open]", "onLogout [Disconnected closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .results = {"frame 1: ok", "frame 2: ok", "the close: ok"},
            .wire = {},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 4,
            .store_next_out = 2,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

// The FileStore arms pin where that limitation stops: the Active arm suspends in its persist
// of the first frame's inbound number, the close runs meanwhile, and the second frame reaches
// a session that is no longer Active, so its fromApp does not run.
TEST(CallbackSend, FromAppStartsClose_Terminal_TwoFramesInOneRead_FileStore) {
    run_two_frames_in_one_read(
        StoreKind::file, TransportKind::sync_capture,
        ArmValues{.entered = "Active open",
                  .order = {"fromApp for the first frame returns [Active open]",
                            "onLogout [Disconnected closing]",
                            "the close completes [Disconnected closed_drained]",
                            "the delivery completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"frame 1: ok", "frame 2: ok", "the close: ok"},
                  .wire = {},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 3,
                  .store_next_out = 2,
                  .store_next_in = 3,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, FromAppStartsClose_Terminal_TwoFramesInOneRead_FileStore_LiveWrite) {
    run_two_frames_in_one_read(
        StoreKind::file, TransportKind::live_suspending_write,
        ArmValues{.entered = "Active open",
                  .order = {"fromApp for the first frame returns [Active open]",
                            "onLogout [Disconnected closing]",
                            "the close completes [Disconnected closed_drained]",
                            "the delivery completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"frame 1: ok", "frame 2: ok", "the close: ok"},
                  .wire = {},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 3,
                  .store_next_out = 2,
                  .store_next_in = 3,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

namespace {

// ── A close that waits, cancelled meanwhile ──────────────────────────────────
//
// §3, "New cells", the row of a close that waits, in each mode, cancelled
// meanwhile; §2.1a "Cancellation and the wait".

// fromApp for an inbound 35=D starts a close of mode `mode` by a co_spawn whose
// completion token is bound to a slot of the cell, and emits `emission` on that
// slot before it returns. The row names "a callback"; the cell takes fromApp.
void run_waiting_close_cancelled(close_mode mode, asio::cancellation_type emission, StoreKind store,
                                 TransportKind transport, const ArmValues& expect) {
    Fixture f{ExecKind::io_context, store};
    auto cfg = f.cfg();
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    Session sess{f.engine, cfg};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);
    ASSERT_EQ(sess.state(), fsm_state::Active) << "setup: session left Active";
    ASSERT_EQ(next_in(sess), 2U) << "setup: the peer's Logon must have been consumed";

    const auto ex = sess.executor().underlying();
    CloseCell cell{f, sess};
    asio::cancellation_signal signal;
    std::string entered = "not recorded";
    std::string after_the_emission = "not recorded";
    bool emitted = false;
    bool slot_has_a_handler = false;
    // The completion token of the close the cell cancels. A closure call produces
    // it, so that the call is a direct argument of co_spawn: both co_spawn census
    // instruments (tools/audit_co_spawn_named_closure.py and
    // tools/reconcile_co_spawn_census.py) must list the site.
    const auto completes_with_slot = [&](SendOutcome& o) {
        return asio::bind_cancellation_slot(signal.slot(), cell.completes(o, "the close"));
    };

    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_to_app = [&] { cell.callback("toApp"); };
    f.app->on_to_admin = [&](std::string_view msg_type) { cell.to_admin(msg_type); };
    f.app->on_from_app = [&] {
        if (cell.inside.read) return;
        entered = where_is(sess);
        // A build with asserts may stop inside the co_spawn; these two lines
        // bracket it.
        std::fprintf(stderr, "[ B41 ] fromApp: starting Session::close\n");
        asio::co_spawn(ex, sess.close(mode), completes_with_slot(cell.started));
        std::fprintf(stderr, "[ B41 ] fromApp: co_spawn returned\n");
        slot_has_a_handler = signal.slot().has_handler();
        cell.read_inside_callback();
        signal.emit(emission);
        emitted = true;
        after_the_emission = where_is(sess);
        cell.note("fromApp returns");
    };

    const auto inbound = peer_frame("D", 2,
                                    "11=PEER-1\x01"
                                    "54=1\x01"
                                    "55=AAPL\x01");
    asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{inbound}),
                   cell.completes(cell.outer, "on_inbound_frame"));

    const auto pending = [&] {
        return std::string(cell.outer.done ? "" : "on_inbound_frame had not completed; ") +
               (cell.started.done ? "" : "the close had not completed; ");
    };
    // A graceful close waits for a peer Logout; everything the arm expects before
    // the end of that wait has happened once on_inbound_frame completed and
    // onLogout ran. A close that has completed is in no wait.
    bool completed = true;
    if (mode == close_mode::graceful) {
        completed = f.end_logout_wait_when(
            [&] { return cell.started.done || (cell.outer.done && cell.on_logout_calls > 0); },
            [&] { return pending() + (cell.on_logout_calls > 0 ? "" : "onLogout had not run"); },
            std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms},
            "CallbackSend::waiting_close_cancelled_logout_wait");
    }
    // Bounded: an operation that does not complete is reported below, not waited for.
    completed =
        completed &&
        fixpp::test_support::pump_until(
            f.ioc, [&] { return cell.outer.done && (cell.started.done || !cell.inside.read); },
            kClosePumpBound, fixpp::test_support::kPumpSlice,
            "CallbackSend::waiting_close_cancelled");
    // Recorded before the drain, which completes what it cancels.
    const std::string pending_at_the_bound = completed ? std::string{} : pending();
    if (!completed) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                        "CallbackSend::waiting_close_cancelled");
    }

    std::vector<std::string> full_wire;
    const ArmValues got = read_arm_values(
        f, sess, cell, entered,
        {"on_inbound_frame: " + result_of(cell.outer), "the close: " + result_of(cell.started)},
        full_wire);
    const std::string reading =
        literal_of(got) + inside_text(cell, "fromApp") + ", the cell's slot " +
        (slot_has_a_handler ? "has a handler" : "has no handler") +
        "; after the emission: " + after_the_emission + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + transport_text(f) +
        ". Close mode: " + (mode == close_mode::terminal ? "terminal" : "graceful") +
        "; emission: " + (emission == asio::cancellation_type::terminal ? "terminal" : "total") +
        ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);

    // A session that no close() has closed is closed here, so that nothing of it is
    // left running when the cell returns.
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal),
                    "CallbackSend::waiting_close_cancelled_teardown");
    }

    ASSERT_TRUE(cell.inside.read) << "PATH NOT DRIVEN: fromApp did not start its close. "
                                  << reading;
    ASSERT_TRUE(emitted) << "PATH NOT DRIVEN: fromApp made no emission. " << reading;
    EXPECT_EQ(cell.inside.lifecycle, "open")
        << "inside the callback after the start, the lifecycle is open. " << reading;
    EXPECT_EQ(cell.inside.state, "Active")
        << "inside the callback after the start, the session is Active. " << reading;
    EXPECT_EQ(cell.inside.on_logout_calls, 0)
        << "inside the callback after the start, onLogout has not run. " << reading;
    EXPECT_EQ(cell.inside.logout_to_admin_calls, 0)
        << "inside the callback after the start, the Logout's toAdmin has not run. " << reading;
    // Witness: the emission was made on a slot the close's chain listens on, while
    // the close had not completed.
    ASSERT_FALSE(cell.inside.started_completed)
        << "PATH NOT DRIVEN: the close had completed before the emission, so it was not waiting. "
        << reading;
    ASSERT_TRUE(slot_has_a_handler)
        << "PATH NOT DRIVEN: the co_spawn left no handler in the cell's slot, so the emission "
           "reached nothing. "
        << reading;
    EXPECT_EQ(after_the_emission, "Active open")
        << "the emission changes nothing inside the callback. " << reading;
    EXPECT_TRUE(completed) << "every operation must complete within the pump's bound; "
                           << pending_at_the_bound << reading;

    // What the row states, spelled out apart from the arm's values.
    EXPECT_EQ(got.at_the_end, "Disconnected closed_drained")
        << "the session reaches closed_drained. " << reading;
    EXPECT_FALSE(cell.started.threw) << reading;
    EXPECT_EQ(result_of(cell.started), "ok") << "the close's result is ok. " << reading;
    EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;

    // The arm's values.
    expect_arm_values(got, expect, reading);
    EXPECT_LE(f.live_writes.max_in_flight, 1) << "one live write in flight at a time. " << reading;
}

}  // namespace

// A terminal and a graceful close, each with a `terminal` and with a `total` emission made
// while the close waits for fromApp to return.
//
// A terminal close; the emission is `terminal`. close() resets its cancellation state to
// one that records nothing before it waits, so the emission is not recorded and the close
// runs. A wait in front of that reset would record the emission.
TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTerminal) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::terminal, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = 2,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTerminal_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::terminal, StoreKind::memory,
        TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = 2,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTerminal_FileStore) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::terminal, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "Active open",
                  .order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                            "the close completes [Disconnected closed_drained]",
                            "on_inbound_frame completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"on_inbound_frame: ok", "the close: ok"},
                  .wire = {},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 3,
                  .store_next_out = 2,
                  .store_next_in = 3,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTerminal_FileStore_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::terminal, StoreKind::file,
        TransportKind::live_suspending_write,
        ArmValues{.entered = "Active open",
                  .order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                            "the close completes [Disconnected closed_drained]",
                            "on_inbound_frame completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"on_inbound_frame: ok", "the close: ok"},
                  .wire = {},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 3,
                  .store_next_out = 2,
                  .store_next_in = 3,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTerminal_NoStore) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::terminal, StoreKind::none,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {},
            .retained = {},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTerminal_NoStore_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::terminal, StoreKind::none,
        TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {},
            .retained = {},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

// A terminal close; the emission is `total`.
TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTotal) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::total, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = 2,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTotal_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::total, StoreKind::memory,
        TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = 2,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTotal_FileStore) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::total, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "Active open",
                  .order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                            "the close completes [Disconnected closed_drained]",
                            "on_inbound_frame completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"on_inbound_frame: ok", "the close: ok"},
                  .wire = {},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 3,
                  .store_next_out = 2,
                  .store_next_in = 3,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTotal_FileStore_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::total, StoreKind::file,
        TransportKind::live_suspending_write,
        ArmValues{.entered = "Active open",
                  .order = {"fromApp returns [Active open]", "onLogout [Disconnected closing]",
                            "the close completes [Disconnected closed_drained]",
                            "on_inbound_frame completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"on_inbound_frame: ok", "the close: ok"},
                  .wire = {},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 3,
                  .store_next_out = 2,
                  .store_next_in = 3,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTotal_NoStore) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::total, StoreKind::none,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {},
            .retained = {},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Terminal_EmitTotal_NoStore_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::terminal, asio::cancellation_type::total, StoreKind::none,
        TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "onLogout [Disconnected closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {},
            .retained = {},
            .next_out = 2,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

// A graceful close; the emission is `terminal`. The cell ends the close's wait for the
// peer's Logout by advancing the mock clock.
TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTerminal) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::terminal, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTerminal_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::terminal, StoreKind::memory,
        TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTerminal_FileStore) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::terminal, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "Active open",
                  .order = {"fromApp returns [Active open]",
                            "on_inbound_frame completes [Active closing]",
                            "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                            "the close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=5 [Active closing]"},
                  .results = {"on_inbound_frame: ok", "the close: ok"},
                  .wire = {"35=5 34=2"},
                  .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
                  .next_out = 3,
                  .next_in = 3,
                  .store_next_out = 3,
                  .store_next_in = 3,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTerminal_FileStore_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::terminal, StoreKind::file,
        TransportKind::live_suspending_write,
        ArmValues{.entered = "Active open",
                  .order = {"fromApp returns [Active open]",
                            "on_inbound_frame completes [Active closing]",
                            "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                            "the close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=5 [Active closing]"},
                  .results = {"on_inbound_frame: ok", "the close: ok"},
                  .wire = {"35=5 34=2"},
                  .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
                  .next_out = 3,
                  .next_in = 3,
                  .store_next_out = 3,
                  .store_next_in = 3,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTerminal_NoStore) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::terminal, StoreKind::none,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTerminal_NoStore_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::terminal, StoreKind::none,
        TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

// A graceful close; the emission is `total`.
TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTotal) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::total, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTotal_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::total, StoreKind::memory,
        TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {"35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTotal_FileStore) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::total, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "Active open",
                  .order = {"fromApp returns [Active open]",
                            "on_inbound_frame completes [Active closing]",
                            "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                            "the close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=5 [Active closing]"},
                  .results = {"on_inbound_frame: ok", "the close: ok"},
                  .wire = {"35=5 34=2"},
                  .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
                  .next_out = 3,
                  .next_in = 3,
                  .store_next_out = 3,
                  .store_next_in = 3,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTotal_FileStore_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::total, StoreKind::file,
        TransportKind::live_suspending_write,
        ArmValues{.entered = "Active open",
                  .order = {"fromApp returns [Active open]",
                            "on_inbound_frame completes [Active closing]",
                            "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                            "the close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=5 [Active closing]"},
                  .results = {"on_inbound_frame: ok", "the close: ok"},
                  .wire = {"35=5 34=2"},
                  .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
                  .next_out = 3,
                  .next_in = 3,
                  .store_next_out = 3,
                  .store_next_in = 3,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTotal_NoStore) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::total, StoreKind::none,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, CloseCancelledWhileItWaits_Graceful_EmitTotal_NoStore_LiveWrite) {
    run_waiting_close_cancelled(
        close_mode::graceful, asio::cancellation_type::total, StoreKind::none,
        TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active open",
            .order = {"fromApp returns [Active open]", "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=5 [Active closing]"},
            .results = {"on_inbound_frame: ok", "the close: ok"},
            .wire = {"35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 3,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

namespace {

// ── A close started in a lifecycle callback ──────────────────────────────────
//
// §3, "New cells", the row of a close started in each lifecycle callback; §2.1a
// "The lifecycle callbacks".

// Forwards to the fixture's mock clock and counts the sleeps in flight, in two
// classes: those whose deadline lies exactly `interval` ahead of the clock when
// the sleep begins, and all others. With `interval` the session's heartbeat
// interval and a clock that nobody has advanced since the session last sent and
// last received a frame, the first class is the liveness loop's sleep. A third
// count, read apart from the two, holds the sleeps of the second class whose
// deadline lies exactly `logout_wait` ahead of the clock when the sleep begins;
// a zero `logout_wait` counts none. With `logout_wait` the session's
// logout_disconnect_timeout_ms, different from `interval`, a clock that nobody
// has advanced since the close sent its Logout, and the close's wait the only
// sleep of that length in flight (the session's sleeps that can have that length:
// `git grep -n logout_disconnect_timeout_ms -- src/session`), that count holds
// the wait of a graceful close for the peer's Logout. The connection bound
// (106 D3) parks on the session's clock too: its sleep is in the second class and
// must not be read as that wait.
class SleepCountingClock final : public fixpp::core::Clock {
public:
    struct Counts {
        std::size_t interval_begun = 0;
        std::size_t interval_in_flight = 0;
        std::size_t other_in_flight = 0;
        std::size_t logout_wait_in_flight = 0;
    };

    SleepCountingClock(std::shared_ptr<fixpp::core::mock_clock> inner,
                       std::chrono::milliseconds interval,
                       std::chrono::milliseconds logout_wait = std::chrono::milliseconds::zero())
        : inner_{std::move(inner)}, interval_{interval}, logout_wait_{logout_wait} {}

    // Called when a sleep of the first class begins.
    std::function<void()> on_interval_sleep;

    [[nodiscard]] const Counts& counts() const noexcept { return *counts_; }

    [[nodiscard]] fixpp::core::utc_time_point now() const noexcept override {
        return inner_->now();
    }
    [[nodiscard]] fixpp::core::steady_time_point steady_now() const noexcept override {
        return inner_->steady_now();
    }
    [[nodiscard]] asio::awaitable<void> sleep_until(
        fixpp::core::steady_time_point deadline) override {
        // Counted in a coroutine of its own, so that a sleep that ends by an
        // exception, or whose frame is destroyed, is counted out too.
        struct InFlight {
            std::shared_ptr<Counts> counts;
            bool of_interval;
            bool of_logout_wait;
            InFlight(std::shared_ptr<Counts> c, bool i, bool w)
                : counts{std::move(c)}, of_interval{i}, of_logout_wait{w} {
                ++(of_interval ? counts->interval_in_flight : counts->other_in_flight);
                if (of_logout_wait) ++counts->logout_wait_in_flight;
            }
            InFlight(const InFlight&) = delete;
            InFlight& operator=(const InFlight&) = delete;
            ~InFlight() {
                --(of_interval ? counts->interval_in_flight : counts->other_in_flight);
                if (of_logout_wait) --counts->logout_wait_in_flight;
            }
        };
        const auto ahead = deadline - inner_->steady_now();
        const bool of_interval = ahead == interval_;
        const bool of_logout_wait = !of_interval &&
                                    logout_wait_ > std::chrono::milliseconds::zero() &&
                                    ahead == logout_wait_;
        const InFlight in_flight{counts_, of_interval, of_logout_wait};
        if (of_interval) {
            ++counts_->interval_begun;
            if (on_interval_sleep) on_interval_sleep();
        }
        co_await inner_->sleep_until(deadline);
    }
    void cancel_sleeps() noexcept override { inner_->cancel_sleeps(); }
    void forget_session(Session* s) noexcept override { inner_->forget_session(s); }

private:
    std::shared_ptr<fixpp::core::mock_clock> inner_;
    std::chrono::milliseconds interval_;
    std::chrono::milliseconds logout_wait_;
    std::shared_ptr<Counts> counts_ = std::make_shared<Counts>();
};

// The least peer CompID length at which the too-low Logout for a MsgSeqNum(34) of 0 at NextNumIn
// 2 does not fit inbound_logout_leaf_'s buffer while the session's Logon fits a buffer of that
// size, or 0. Only the length of each value counts.
[[nodiscard]] std::size_t ending_logout_overflowing_peer_length() {
    constexpr std::size_t kLeafBuffer = 256;  // inbound_logout_leaf_'s buffer
    for (std::size_t len = 1; len < kLeafBuffer; ++len) {
        const std::string peer(len, 'P');
        std::array<std::byte, 4096> buf{};
        const auto logout = fixpp::session::build_logout(
            buf, 2, kSender, peer, "MsgSeqNum too low, expecting 2 but received 0", kBegin,
            kStamp52);
        if (!logout || logout->size() <= kLeafBuffer) continue;
        const auto logon = fixpp::session::build_logon(buf, 1, kSender, peer, kBegin, 30, kStamp52);
        return logon && logon->size() <= kLeafBuffer ? len : 0U;
    }
    return 0U;
}

enum class LifecycleArm {
    // onLogon starts the close, inside the Logon arm.
    on_logon,
    // The setup of on_logon with no close started: the positive control of the
    // readings "no sleep of the heartbeat interval". `mode` is not read.
    on_logon_no_close,
    // The test body starts a graceful close; its onLogout starts a close.
    on_logout_of_a_graceful_close,
    // The test body starts a graceful close; the toAdmin of its Logout starts a
    // close. toAdmin is not a lifecycle callback: the arm is here because its
    // setup and its readings are those of the arm above.
    to_admin_of_a_graceful_closes_logout,
    // The test body delivers a frame whose MsgSeqNum(34) is 0 from a peer whose CompID is
    // long enough that the ending Logout does not fit its buffer: nothing is written, no
    // wait is armed, and the session records Disconnected without a close(); that write's
    // onLogout starts a close. (109 supersedes the frame's own silent ending, which this
    // arm drove with an ordinary CompID: contract C-1.2 answers a 0 with a Logout.)
    on_logout_after_unsent_ending_logout,
    // onCreate starts the close, inside open().
    on_create,
};

// The heartbeat interval of the arms that run the Logon arm. It is the 108= of
// the peer's Logon the fixture feeds.
constexpr std::chrono::seconds kLifecycleHeartbeat{30};

// What an arm of run_lifecycle_callback_starts_close() sets apart from its values. The
// defaults are the fixture's.
struct ArmSetup {
    // The executor the session is given: the io_context's, or a strand over it.
    ExecKind exec = ExecKind::io_context;
    bool reset_on_logout = false;
    bool reset_on_disconnect = false;
    // A FileStore arm: the gate on the store's file executor, armed inside the
    // starting callback.
    std::optional<FileGate::Mode> gate;
    // In place of the arm's store: the stepped store double, armed inside the starting
    // callback.
    std::optional<SteppedStoreState::Kind> stepped_store;

    [[nodiscard]] static ArmSetup on_a_strand() {
        ArmSetup s;
        s.exec = ExecKind::strand;
        return s;
    }
    [[nodiscard]] static ArmSetup with_reset_on_logout() {
        ArmSetup s;
        s.reset_on_logout = true;
        return s;
    }
    [[nodiscard]] static ArmSetup with_reset_on_disconnect() {
        ArmSetup s;
        s.reset_on_disconnect = true;
        return s;
    }
    [[nodiscard]] static ArmSetup behind_the_gate(FileGate::Mode mode) {
        ArmSetup s;
        s.gate = mode;
        return s;
    }
    [[nodiscard]] static ArmSetup on_the_stepped_store(SteppedStoreState::Kind kind) {
        ArmSetup s;
        s.stepped_store = kind;
        return s;
    }
};

void run_lifecycle_callback_starts_close(LifecycleArm arm, session_role role, close_mode mode,
                                         StoreKind store, TransportKind transport,
                                         const ArmValues& expect, const ArmSetup& setup = {}) {
    const bool logon_arm = arm == LifecycleArm::on_logon || arm == LifecycleArm::on_logon_no_close;
    const bool starts_a_close = arm != LifecycleArm::on_logon_no_close;
    const bool to_admin_arm = arm == LifecycleArm::to_admin_of_a_graceful_closes_logout;
    const bool on_logout_arm = arm == LifecycleArm::on_logout_of_a_graceful_close ||
                               arm == LifecycleArm::on_logout_after_unsent_ending_logout;
    const char* starting = arm == LifecycleArm::on_create ? "onCreate"
                           : logon_arm                    ? "onLogon"
                           : to_admin_arm                 ? "toAdmin(Logout)"
                                                          : "onLogout";
    Fixture f{setup.exec, store};
    f.role = role;
    f.reset_on_logout = setup.reset_on_logout;
    f.reset_on_disconnect = setup.reset_on_disconnect;
    // Elsewhere the interval stays zero and no liveness loop runs.
    if (logon_arm) f.heartbeat_interval = kLifecycleHeartbeat;
    if (arm == LifecycleArm::on_logout_after_unsent_ending_logout) {
        const std::size_t len = ending_logout_overflowing_peer_length();
        ASSERT_NE(len, 0U) << "setup: no CompID length overflows the Logout and fits the Logon";
        f.use_peer(std::string(len, 'P'));
    }
    auto cfg = f.cfg();
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    // The arm's gate, or its store double (ArmSetup). Both are armed inside the starting
    // callback, so what they act on is what the session does after it.
    std::shared_ptr<FileGate> gate;
    std::shared_ptr<SteppedStoreState> stepped;
    if (setup.gate) {
        gate = std::make_shared<FileGate>(f.file_pool, *setup.gate);
        FileStore::Config fc;
        fc.directory = f.file_dir;
        fc.max_frame_bytes = 4096;
        fc.file_io_executor = GatedFileExecutor{.inner = f.file_pool.get_executor(), .gate = gate};
        cfg.store_factory = std::make_shared<FileStoreFactory>(fc);
    }
    if (setup.stepped_store) {
        const auto factory = std::make_shared<SteppedStoreFactory>(*setup.stepped_store);
        stepped = factory->state;
        cfg.store_factory = factory;
    }
    // After `f`, so that the gate is released before the fixture joins its pool.
    const FileGate::ReleaseOnExit release_on_exit{gate};
    const auto clock = std::make_shared<SleepCountingClock>(
        f.clock, kLifecycleHeartbeat, std::chrono::milliseconds{kLogoutWaitMs});
    cfg.clock_override = clock;
    const bool validate_gate = cfg.validate_inbound_messages;
    Session sess{f.engine, cfg};
    // Before open(), so that the arm's wire holds an initiator's Logon too.
    CloseCell cell{f, sess};
    std::string entered = starts_a_close ? "not recorded" : "no close started";
    int from_app_calls = 0;
    // The stepped store, read when the close the callback started has had its turn on
    // the session's executor: empty until then.
    std::optional<bool> stepped_in_a_call_at_the_closes_turn;

    const auto start_close = [&] {
        entered = where_is(sess);
        // A build with asserts may stop inside the co_spawn; these two lines
        // bracket it.
        std::fprintf(stderr, "[ B41 ] %s: starting Session::close\n", starting);
        asio::co_spawn(sess.executor().underlying(), sess.close(mode),
                       cell.completes(cell.started, "the callback's close"));
        std::fprintf(stderr, "[ B41 ] %s: co_spawn returned\n", starting);
        cell.read_inside_callback();
        cell.note(std::string(starting) + " returns");
    };
    clock->on_interval_sleep = [&] { cell.note("a sleep of the heartbeat interval begins"); };
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_to_app = [&] { cell.callback("toApp"); };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (to_admin_arm && msg_type == "5" && !cell.inside.read) {
            cell.note("toAdmin(Logout)");
            start_close();
            // The close's flush has been through the file executor by now, so the next
            // job handed to it is the Logout's write.
            if (gate) gate->arm();
            if (stepped) {
                stepped->arm();
                // Posted after the close was started, onto the executor the close waits
                // on by one post: this handler runs after that post, so after the close
                // has had its turn.
                asio::post(sess.executor().underlying(),
                           [&] { stepped_in_a_call_at_the_closes_turn = stepped->in_a_call(); });
            }
            return;
        }
        cell.to_admin(msg_type);
    };
    f.app->on_from_app = [&] {
        ++from_app_calls;
        cell.callback("fromApp");
    };
    f.app->on_create = [&] {
        if (arm != LifecycleArm::on_create) return;
        cell.note("onCreate");
        start_close();
    };
    f.app->on_lifecycle = [&](const char* name) {
        if (std::string_view{name} == "onLogon") {
            if (!logon_arm) return;
            cell.note("onLogon");
            if (starts_a_close && !cell.inside.read) start_close();
            return;
        }
        cell.lifecycle_callback(name);
        if (on_logout_arm && !cell.inside.read) start_close();
    };

    const auto seq_num_zero = peer_frame("D", 0,
                                         "11=PEER-1\x01"
                                         "54=1\x01"
                                         "55=AAPL\x01",
                                         f.peer_comp_id);
    const char* outer_name = "on_inbound_frame";
    bool setup_ok = true;
    // Real time, from before the arm's operation is started.
    const auto real_from = std::chrono::steady_clock::now();
    if (gate) gate->log->start();
    if (arm == LifecycleArm::on_create) {
        outer_name = "open";
        asio::co_spawn(f.exec, sess.open(), cell.completes(cell.outer, outer_name));
    } else if (logon_arm) {
        setup_ok = f.run_setup(sess.open(), "CallbackSend::lifecycle_open").has_value();
        if (setup_ok) {
            f.feed_peer_logon_on_session_executor(sess, cell.completes(cell.outer, outer_name));
        }
    } else {
        setup_ok = f.open_to_active(sess);
        if (setup_ok && transport == TransportKind::live_suspending_write) {
            f.attach_live_transport(sess);
        }
        if (setup_ok && (arm == LifecycleArm::on_logout_of_a_graceful_close || to_admin_arm)) {
            outer_name = "the graceful close";
            asio::co_spawn(sess.executor().underlying(), sess.close(close_mode::graceful),
                           cell.completes(cell.outer, outer_name));
        } else if (setup_ok) {
            asio::co_spawn(sess.executor().underlying(),
                           sess.on_inbound_frame(std::span<const std::byte>{seq_num_zero}),
                           cell.completes(cell.outer, outer_name));
        }
    }
    const fixpp::core::steady_time_point clock_before = f.clock->steady_now();
    // The frames on the arm's wire before the test body's operation began.
    const std::size_t wire_at_the_start = f.wire.size() - cell.wire_before;

    const auto pending = [&] {
        return std::string(cell.outer.done ? ""
                                           : std::string(outer_name) + " had not completed; ") +
               (cell.started.done || !starts_a_close ? ""
                                                     : "the callback's close had not completed; ");
    };
    // The gate's second mode: whether the holding job was running with a job handed over
    // when the settle began, how many jobs had been handed over then, and how many
    // handlers the settle ran.
    constexpr std::size_t kSettleTurns = 512;
    bool gate_holds_the_write = false;
    int jobs_handed_at_the_settle = 0;
    std::size_t settle_turns = 0;
    bool completed = setup_ok;
    if (completed && !starts_a_close) {
        // The control: a started liveness loop has a sleep in flight while the
        // session is Active.
        completed = fixpp::test_support::pump_until(
            f.ioc, [&] { return cell.outer.done && clock->counts().interval_in_flight > 0; },
            std::chrono::seconds{5}, fixpp::test_support::kPumpSlice,
            "CallbackSend::lifecycle_control");
    } else if (completed) {
        // A graceful close the callback started may wait for a peer Logout; it is
        // in that wait once a sleep of the logout wait's length is in flight.
        // An arm whose test body starts the graceful close does not advance the
        // clock. There the terminal close the callback starts must bring the end:
        // started in onLogout it ends the wait, and started in the Logout's toAdmin
        // it cuts the Logout, so that no wait is armed.
        if (mode == close_mode::graceful) {
            completed = f.end_logout_wait_when(
                [&] {
                    return cell.started.done ||
                           (cell.outer.done && clock->counts().logout_wait_in_flight > 0);
                },
                [&] {
                    return pending() + (clock->counts().logout_wait_in_flight > 0
                                            ? ""
                                            : "no close was in its wait for the peer's Logout");
                },
                std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms},
                "CallbackSend::lifecycle_logout_wait");
        }
        if (gate && gate->mode == FileGate::Mode::holds_the_pools_thread) {
            // The gate's second mode. The Logout's write job waits behind the cell's job
            // on the pool's one thread until the session's executor has run dry. "Run
            // dry" is a bounded settle and not a test that nothing is left to run: a
            // close that has joined posts itself again while it waits, so the executor
            // then always has a handler.
            gate_holds_the_write = fixpp::test_support::pump_until(
                f.ioc, [&] { return gate->acted() || cell.outer.done; }, kClosePumpBound,
                fixpp::test_support::kPumpSlice, "CallbackSend::lifecycle_gate_holds");
            gate_holds_the_write = gate_holds_the_write && gate->acted() && !cell.outer.done;
            jobs_handed_at_the_settle = gate->handed.load();
            while (settle_turns < kSettleTurns && f.ioc.poll_one() != 0) ++settle_turns;
            f.ioc.restart();
            gate->release();
        }
        // Bounded: an operation that does not complete is reported below, not
        // waited for.
        completed =
            completed &&
            fixpp::test_support::pump_until(
                f.ioc, [&] { return cell.outer.done && (cell.started.done || !cell.inside.read); },
                kClosePumpBound, fixpp::test_support::kPumpSlice, "CallbackSend::lifecycle");
    }
    // Recorded before the drain, which completes what it cancels.
    const std::string pending_at_the_bound = completed ? std::string{} : pending();
    const auto real_elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - real_from);
    const auto logout_sent_visits =
        std::ranges::count(sess.fsm_visit_history(), fsm_state::LogoutSent);
    const SleepCountingClock::Counts sleeps = clock->counts();
    const bool clock_advanced = f.clock->steady_now() != clock_before;
    if (setup_ok && !completed) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock, "CallbackSend::lifecycle");
    }

    std::vector<std::string> results{std::string(outer_name) + ": " + result_of(cell.outer)};
    if (starts_a_close) results.push_back("the callback's close: " + result_of(cell.started));
    std::vector<std::string> full_wire;
    const ArmValues got = read_arm_values(f, sess, cell, entered, results, full_wire);
    const std::string reading =
        literal_of(got) + inside_text(cell, starting) + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + "; fromApp calls " + std::to_string(from_app_calls) +
        "; sleeps of the heartbeat interval: begun " + std::to_string(sleeps.interval_begun) +
        ", in flight when the arm's operations had completed " +
        std::to_string(sleeps.interval_in_flight) + "; the mock clock was " +
        (clock_advanced ? "advanced" : "not advanced") + transport_text(f) +
        "; real time from the start of the arm's operation until its pump ended " +
        std::to_string(real_elapsed.count()) + " ms; next outbound number when onLogout ran " +
        literal(cell.next_out_at_on_logout) + "; visits of LogoutSent " +
        std::to_string(logout_sent_visits) + "; executor " +
        (setup.exec == ExecKind::strand ? "a strand" : "the io_context") + ", reset_on_logout " +
        (setup.reset_on_logout ? "set" : "not set") + ", reset_on_disconnect " +
        (setup.reset_on_disconnect ? "set" : "not set") +
        (gate ? "; the gate: jobs handed " + std::to_string(gate->handed.load()) + ", ended " +
                    std::to_string(gate->ended.load()) + ", waits of the submitting thread " +
                    std::to_string(gate->submitter_waits.load()) +
                    (gate->submitter_wait_ran_out.load() ? " (one gave up at its bound)" : "") +
                    ", the holding job running " + std::to_string(gate->holding_jobs.load()) +
                    ", jobs handed when the settle began " +
                    std::to_string(jobs_handed_at_the_settle) + ", the settle ran " +
                    std::to_string(settle_turns) + " handler(s) and ended by " +
                    (settle_turns < kSettleTurns ? "an empty executor" : "its bound") +
                    "; the executor's jobs = " + literal(gate->log->events())
              : std::string{}) +
        (stepped ? "; the stepped store: calls " + std::to_string(stepped->calls) + ", returned " +
                       std::to_string(stepped->returned) + ", hops " +
                       std::to_string(stepped->hops_done) +
                       ", in a call when the callback's close had had its turn: " +
                       (!stepped_in_a_call_at_the_closes_turn.has_value() ? "not read"
                        : *stepped_in_a_call_at_the_closes_turn           ? "yes"
                                                                          : "no")
                 : std::string{}) +
        ". Role: " + (role == session_role::initiator ? "initiator" : "acceptor") +
        "; the close's mode: " +
        (!starts_a_close                ? "none"
         : mode == close_mode::terminal ? "terminal"
                                        : "graceful") +
        ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);

    // A session that no close() has closed is closed here, and a liveness loop it
    // left asleep is waited for, so that nothing of the session is left running
    // when the cell returns.
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal), "CallbackSend::lifecycle_teardown");
    }
    EXPECT_TRUE(fixpp::test_support::pump_until(
        f.ioc, [&] { return clock->counts().interval_in_flight == 0; }, std::chrono::seconds{5},
        fixpp::test_support::kPumpSlice, "CallbackSend::lifecycle_sleeps_ended"))
        << "a sleep of the heartbeat interval was still in flight after the session closed. "
        << reading;

    ASSERT_TRUE(setup_ok) << "setup: the session did not open or did not reach Active. " << reading;
    EXPECT_TRUE(completed) << "every operation must complete within the pump's bound; "
                           << pending_at_the_bound << reading;

    if (!starts_a_close) {
        // The control. Its count is the one the arms with a close are read against.
        EXPECT_EQ(result_of(cell.outer), "ok") << reading;
        EXPECT_EQ(got.at_the_end, "Active open")
            << "with no close started the session is Active. " << reading;
        EXPECT_GE(sleeps.interval_in_flight, 1U)
            << "with no close started, the liveness loop has a sleep of the heartbeat interval "
               "in flight while the session is Active. "
            << reading;
        expect_arm_values(got, expect, reading);
        return;
    }

    ASSERT_TRUE(cell.inside.read) << "PATH NOT DRIVEN: " << starting << " did not start its close. "
                                  << reading;
    EXPECT_EQ(cell.inside.state + " " + cell.inside.lifecycle, entered)
        << "inside the callback after the start, the session has the state and lifecycle the "
           "callback entered with. "
        << reading;
    EXPECT_FALSE(cell.inside.started_completed)
        << "inside the callback after the start, the close it started has not completed. "
        << reading;
    EXPECT_FALSE(cell.started.threw) << reading;
    EXPECT_EQ(got.at_the_end.substr(got.at_the_end.find(' ') + 1), "closed_drained")
        << "the session ends closed. " << reading;
    const auto logouts_sent = std::ranges::count_if(
        full_wire, [](const std::string& frame) { return field(frame, 35) == "5"; });

    // What the row states for each callback, spelled out apart from the arm's values.
    switch (arm) {
        case LifecycleArm::on_logon:
            EXPECT_EQ(cell.inside.lifecycle, "open")
                << "inside the callback after the start, the lifecycle is open. " << reading;
            EXPECT_EQ(cell.inside.state, "Active")
                << "inside the callback after the start, the session is Active. " << reading;
            EXPECT_EQ(cell.inside.on_logout_calls, 0)
                << "inside the callback after the start, onLogout has not run. " << reading;
            EXPECT_EQ(result_of(cell.started), "ok") << "the close's result is ok. " << reading;
            EXPECT_EQ(sleeps.interval_in_flight, 0U)
                << "no sleep of the heartbeat interval is in flight when the close has "
                   "completed. "
                << reading;
            if (store == StoreKind::file) {
                EXPECT_EQ(sleeps.interval_begun, 0U)
                    << "on a persistent store no liveness loop is started: no sleep of the "
                       "heartbeat interval begins. "
                    << reading;
                EXPECT_EQ(result_of(cell.outer), "ok")
                    << "on a persistent store on_inbound_frame returns ok. " << reading;
            } else {
                EXPECT_GE(sleeps.interval_begun, 1U)
                    << "on a volatile store the Logon arm finishes first, liveness loop "
                       "included: a sleep of the heartbeat interval begins. "
                    << reading;
                EXPECT_LT(position_of(got.order, "a sleep of the heartbeat interval begins"),
                          position_of(got.order, "onLogout"))
                    << "on a volatile store the liveness loop starts before the close begins. "
                    << reading;
                if (mode == close_mode::graceful) {
                    ASSERT_FALSE(full_wire.empty()) << reading;
                    EXPECT_EQ(field(full_wire.back(), 35), "5")
                        << "a graceful close sends its Logout after the Logon exchange. "
                        << reading;
                    EXPECT_EQ(logouts_sent, 1) << "the Logout is transmitted once. " << reading;
                }
            }
            break;
        case LifecycleArm::on_logout_of_a_graceful_close:
            EXPECT_EQ(cell.inside.lifecycle, "closing")
                << "onLogout runs inside the graceful close. " << reading;
            EXPECT_EQ(result_of(cell.started), "ok")
                << "the terminal close joins the graceful one and returns its result. " << reading;
            EXPECT_EQ(result_of(cell.outer), result_of(cell.started))
                << "the two closes return the same result. " << reading;
            EXPECT_FALSE(clock_advanced)
                << "the cell does not advance the mock clock: the graceful close's wait for the "
                   "peer's Logout ends because the terminal close joined it. "
                << reading;
            EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;
            EXPECT_EQ(logouts_sent, 1) << "the Logout is transmitted once. " << reading;
            break;
        case LifecycleArm::to_admin_of_a_graceful_closes_logout:
            EXPECT_EQ(cell.inside.lifecycle, "closing")
                << "the Logout's toAdmin runs inside the graceful close. " << reading;
            EXPECT_EQ(cell.inside.state, "Active")
                << "inside the callback after the start, the session is Active: the Logout has "
                   "not been sent. "
                << reading;
            EXPECT_EQ(cell.inside.on_logout_calls, 0)
                << "inside the callback after the start, onLogout has not run. " << reading;
            EXPECT_EQ(result_of(cell.started), "ok")
                << "the terminal close joins the graceful one and returns its result. " << reading;
            EXPECT_EQ(result_of(cell.outer), result_of(cell.started))
                << "the two closes return the same result. " << reading;
            // The reading "not advanced" has its positive control in the
            // ToAdminOfGracefulCloseStartsNoClose cells: with no close started in the
            // callback, the graceful close stays in its wait until the clock is advanced.
            EXPECT_FALSE(clock_advanced)
                << "the cell does not advance the mock clock: the Logout is cut, so the graceful "
                   "close arms no wait for the peer's Logout. "
                << reading;
            EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;
            // The one ending of `.specify/563-564-callback-send.md` §2.6 (§3, NC-21): the
            // same clauses in every arm. An arm with a gate or a store double is stopped
            // first if that did not act, so that it cannot pass having held nothing.
            if (gate) {
                ASSERT_TRUE(gate->acted())
                    << "PATH NOT DRIVEN: the gate on the file executor held nothing. " << reading;
            }
            if (gate && gate->mode == FileGate::Mode::holds_the_pools_thread) {
                ASSERT_TRUE(gate_holds_the_write)
                    << "PATH NOT DRIVEN: the holding job was not running with the Logout's "
                       "write job handed over before a close completed. "
                    << reading;
                // The first job handed over after the arming is the Logout's write. Where
                // a cancellation reaches the Logout's store call while that job waits,
                // asio hands the cancellation to the file executor as a job of its own,
                // behind the write's: so more than one job can be handed over by then.
                ASSERT_GE(jobs_handed_at_the_settle, 1)
                    << "PATH NOT DRIVEN: at least one job, the Logout's write, is handed to "
                       "the file executor between the arming and the settle. "
                    << reading;
            }
            if (stepped && stepped->kind == SteppedStoreState::Kind::more_hops) {
                ASSERT_EQ(stepped_in_a_call_at_the_closes_turn, std::optional<bool>{true})
                    << "PATH NOT DRIVEN: the store's call was not still suspended when the "
                       "terminal close had had its turn. "
                    << reading;
            }
            if (stepped && stepped->kind == SteppedStoreState::Kind::returns_at_once) {
                ASSERT_EQ(stepped_in_a_call_at_the_closes_turn, std::optional<bool>{false})
                    << "PATH NOT DRIVEN: the control's store call had not returned when the "
                       "terminal close had had its turn. "
                    << reading;
            }
            EXPECT_EQ(logouts_sent, 0) << "the Logout is not on the wire. " << reading;
            EXPECT_EQ(f.live_writes.started, 0U)
                << "no live write of the Logout is begun. " << reading;
            if (store != StoreKind::none && !setup.reset_on_disconnect) {
                ASSERT_EQ(got.retained.size(), kRetainedThrough) << reading;
                EXPECT_EQ(got.retained[1], "35=5 34=2")
                    << "the store holds the Logout under its number. " << reading;
            }
            if (!setup.reset_on_disconnect) {
                EXPECT_EQ(got.next_out, 3U)
                    << "the next outbound number is the Logout's plus one. " << reading;
            }
            EXPECT_NE(position_of(got.order, "onLogout [Disconnected closing]"), got.order.size())
                << "onLogout runs with the session Disconnected. " << reading;
            EXPECT_EQ(cell.next_out_at_on_logout, std::optional<seqnum_t>{2})
                << "the next outbound number read inside onLogout is the Logout's own: onLogout "
                   "ran before the Logout was numbered and stored. "
                << reading;
            EXPECT_EQ(logout_sent_visits, 0)
                << "LogoutSent was never the session's state. " << reading;
            if (transport == TransportKind::live_suspending_write) {
                EXPECT_EQ(f.live_writes.closes - f.live_writes.async_closes, 1U)
                    << "the transport's close() is called once directly. " << reading;
                EXPECT_EQ(f.live_writes.async_closes, 1U)
                    << "the transport's close_async() is called once. " << reading;
                EXPECT_EQ(f.live_writes.begun_after_close, 0U)
                    << "no write is begun after the close. " << reading;
            }
            EXPECT_LT(real_elapsed, std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms} /
                                        kGraceOverPumpBound)
                << "the arm ends well before close()'s timer on real time could end it. "
                << reading;
            break;
        case LifecycleArm::on_logout_after_unsent_ending_logout:
            ASSERT_FALSE(validate_gate)
                << "PATH NOT DRIVEN: the validate gate is on, so the frame may not reach the "
                   "Active arm's Guard (4). "
                << reading;
            EXPECT_EQ(cell.inside.lifecycle, "open")
                << "inside the callback after the start, the lifecycle is open. " << reading;
            EXPECT_EQ(from_app_calls, 0) << "the frame is not delivered to fromApp. " << reading;
            EXPECT_EQ(entered, "Disconnected open")
                << "the write of Disconnected is outside close(): onLogout runs with the "
                   "lifecycle open, so no close is in flight for the callback's close to join. "
                << reading;
            EXPECT_EQ(full_wire.size(), wire_at_the_start)
                << "the route emits no frame, and neither does the callback's close. " << reading;
            EXPECT_NE(cell.started.err, std::optional<error>{error::session_already_closed})
                << "the callback's close does not return session_already_closed. " << reading;
            EXPECT_EQ(result_of(cell.started), "ok")
                << "the callback's close is the session's first and returns ok. " << reading;
            EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;
            // A direct Session: no read pump takes the connection-end latch before the bound's
            // exit does, so a latch left set shows as a second close.
            if (transport == TransportKind::live_suspending_write) {
                EXPECT_EQ(f.live_writes.closes, 1U) << "the transport is closed once. " << reading;
            }
            break;
        case LifecycleArm::on_create:
            EXPECT_EQ(cell.inside.lifecycle, "open")
                << "inside the callback after the start, the lifecycle is open. " << reading;
            EXPECT_EQ(result_of(cell.outer), "ok") << "open() returns ok. " << reading;
            EXPECT_EQ(result_of(cell.started), "ok") << "the close's result is ok. " << reading;
            EXPECT_EQ(cell.on_logout_calls, 0) << "onLogout does not run. " << reading;
            EXPECT_EQ(logouts_sent, 0) << "no Logout is transmitted. " << reading;
            if (role == session_role::initiator) {
                EXPECT_LT(position_of(got.order, "transmit 35=A"),
                          position_of(got.order, "onCreate"))
                    << "an initiator's Logon is transmitted before onCreate runs. " << reading;
            } else {
                EXPECT_TRUE(full_wire.empty()) << "an acceptor transmits nothing. " << reading;
            }
            break;
        case LifecycleArm::on_logon_no_close:
            break;
    }

    expect_arm_values(got, expect, reading);
    EXPECT_LE(f.live_writes.max_in_flight, 1) << "one live write in flight at a time. " << reading;
}

}  // namespace

// onLogon starts a close. On a persistent store the Logon arm is suspended in its persist
// of the inbound number when the close runs, and stops when it resumes: it starts no
// liveness loop. On a volatile store the arm finishes first, liveness loop included. An
// initiator and an acceptor, a terminal and a graceful close. On the synchronous sink only:
// the live transport double attaches to a session that is already Active.
TEST(CallbackSend, OnLogonStartsClose_Initiator_Terminal) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logon, session_role::initiator, close_mode::terminal, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogon [Active open]",
                      "onLogon returns [Active open]",
                      "a sleep of the heartbeat interval begins [Active open]",
                      "on_inbound_frame completes [Active open]", "onLogout [Disconnected closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"on_inbound_frame: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 2,
            .store_next_out = 2,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, OnLogonStartsClose_Initiator_Terminal_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logon, session_role::initiator, close_mode::terminal, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "Active open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogon [Active open]",
                            "onLogon returns [Active open]", "onLogout [Disconnected closing]",
                            "the callback's close completes [Disconnected closed_drained]",
                            "on_inbound_frame completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = 2,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogonStartsClose_Initiator_Graceful) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logon, session_role::initiator, close_mode::graceful, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{.entered = "Active open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogon [Active open]",
                            "onLogon returns [Active open]",
                            "a sleep of the heartbeat interval begins [Active open]",
                            "on_inbound_frame completes [Active open]",
                            "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]", "toAdmin 35=5 [Active closing]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1", "35=5 34=2"},
                  .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
                  .next_out = 3,
                  .next_in = 2,
                  .store_next_out = 3,
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogonStartsClose_Initiator_Graceful_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logon, session_role::initiator, close_mode::graceful, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "Active open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogon [Active open]",
                            "onLogon returns [Active open]",
                            "on_inbound_frame completes [Active closing]",
                            "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]", "toAdmin 35=5 [Active closing]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1", "35=5 34=2"},
                  .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
                  .next_out = 3,
                  .next_in = 2,
                  .store_next_out = 3,
                  .store_next_in = 2,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogonStartsClose_Acceptor_Terminal) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logon, session_role::acceptor, close_mode::terminal, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"transmit 35=A 34=1 [LogonReceived open]", "onLogon [Active open]",
                      "onLogon returns [Active open]",
                      "a sleep of the heartbeat interval begins [Active open]",
                      "on_inbound_frame completes [Active open]", "onLogout [Disconnected closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonReceived open]"},
            .results = {"on_inbound_frame: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "none", "none", "none"},
            .next_out = 2,
            .next_in = 2,
            .store_next_out = 2,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, OnLogonStartsClose_Acceptor_Terminal_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logon, session_role::acceptor, close_mode::terminal, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "Active open",
                  .order = {"transmit 35=A 34=1 [LogonReceived open]", "onLogon [Active open]",
                            "onLogon returns [Active open]", "onLogout [Disconnected closing]",
                            "the callback's close completes [Disconnected closed_drained]",
                            "on_inbound_frame completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonReceived open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = 2,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogonStartsClose_Acceptor_Graceful) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logon, session_role::acceptor, close_mode::graceful, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"transmit 35=A 34=1 [LogonReceived open]", "onLogon [Active open]",
                      "onLogon returns [Active open]",
                      "a sleep of the heartbeat interval begins [Active open]",
                      "on_inbound_frame completes [Active open]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonReceived open]", "toAdmin 35=5 [Active closing]"},
            .results = {"on_inbound_frame: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1", "35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, OnLogonStartsClose_Acceptor_Graceful_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logon, session_role::acceptor, close_mode::graceful, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{
            .entered = "Active open",
            .order = {"transmit 35=A 34=1 [LogonReceived open]", "onLogon [Active open]",
                      "onLogon returns [Active open]",
                      "on_inbound_frame completes [Active closing]",
                      "transmit 35=5 34=2 [Active closing]", "onLogout [LogoutSent closing]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonReceived open]", "toAdmin 35=5 [Active closing]"},
            .results = {"on_inbound_frame: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1", "35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

// The positive control of the readings "no sleep of the heartbeat interval" above: the same
// setup on a persistent store, with no close started in onLogon.
TEST(CallbackSend, OnLogonStartsNoClose_Initiator_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logon_no_close, session_role::initiator, close_mode::terminal,
        StoreKind::file, TransportKind::sync_capture,
        ArmValues{.entered = "no close started",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogon [Active open]",
                            "a sleep of the heartbeat interval begins [Active open]",
                            "on_inbound_frame completes [Active open]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = 2,
                  .at_the_end = "Active open",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogonStartsNoClose_Acceptor_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logon_no_close, session_role::acceptor, close_mode::terminal,
        StoreKind::file, TransportKind::sync_capture,
        ArmValues{.entered = "no close started",
                  .order = {"transmit 35=A 34=1 [LogonReceived open]", "onLogon [Active open]",
                            "a sleep of the heartbeat interval begins [Active open]",
                            "on_inbound_frame completes [Active open]"},
                  .callbacks = {"toAdmin 35=A [LogonReceived open]"},
                  .results = {"on_inbound_frame: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = 2,
                  .at_the_end = "Active open",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

// The test body starts a graceful close; onLogout, which that close fires, starts a terminal
// one. The terminal close joins the graceful one, and the wait for the peer's Logout ends
// without the cell advancing the clock.
TEST(CallbackSend, OnLogoutOfGracefulCloseStartsClose_Terminal) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_of_a_graceful_close, session_role::initiator, close_mode::terminal,
        StoreKind::memory, TransportKind::sync_capture,
        ArmValues{
            .entered = "LogoutSent closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "transmit 35=5 34=2 [Active closing]",
                      "onLogout [LogoutSent closing]", "onLogout returns [LogoutSent closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]", "toAdmin 35=5 [Active closing]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1", "35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutOfGracefulCloseStartsClose_Terminal_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_of_a_graceful_close, session_role::initiator, close_mode::terminal,
        StoreKind::memory, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "LogoutSent closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "transmit 35=5 34=2 [Active closing]",
                      "onLogout [LogoutSent closing]", "onLogout returns [LogoutSent closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]", "toAdmin 35=5 [Active closing]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1", "35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutOfGracefulCloseStartsClose_Terminal_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_of_a_graceful_close, session_role::initiator, close_mode::terminal,
        StoreKind::file, TransportKind::sync_capture,
        ArmValues{
            .entered = "LogoutSent closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "transmit 35=5 34=2 [Active closing]",
                      "onLogout [LogoutSent closing]", "onLogout returns [LogoutSent closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]", "toAdmin 35=5 [Active closing]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1", "35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutOfGracefulCloseStartsClose_Terminal_FileStore_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_of_a_graceful_close, session_role::initiator, close_mode::terminal,
        StoreKind::file, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "LogoutSent closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "transmit 35=5 34=2 [Active closing]",
                      "onLogout [LogoutSent closing]", "onLogout returns [LogoutSent closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]", "toAdmin 35=5 [Active closing]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1", "35=5 34=2"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutOfGracefulCloseStartsClose_Terminal_NoStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_of_a_graceful_close, session_role::initiator, close_mode::terminal,
        StoreKind::none, TransportKind::sync_capture,
        ArmValues{
            .entered = "LogoutSent closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "transmit 35=5 34=2 [Active closing]",
                      "onLogout [LogoutSent closing]", "onLogout returns [LogoutSent closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]", "toAdmin 35=5 [Active closing]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1", "35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutOfGracefulCloseStartsClose_Terminal_NoStore_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_of_a_graceful_close, session_role::initiator, close_mode::terminal,
        StoreKind::none, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "LogoutSent closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "transmit 35=5 34=2 [Active closing]",
                      "onLogout [LogoutSent closing]", "onLogout returns [LogoutSent closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]", "toAdmin 35=5 [Active closing]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1", "35=5 34=2"},
            .retained = {},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

namespace {

// What the Logout's toAdmin starts in run_graceful_close_with_no_close_started().
enum class InToAdmin { nothing, a_second_graceful_close };

// The controls of the ToAdminOfGracefulCloseStartsClose cells (§3, NC-25 (a) and (b)):
// their setup with no terminal close started in the Logout's toAdmin. The Logout is not
// cut: it is transmitted, and the graceful close stays in its wait for the peer's Logout
// and ends when the cell advances the mock clock. With a_second_graceful_close the
// callback starts a graceful close, which waits, joins the first and returns its result.
void run_graceful_close_with_no_close_started(StoreKind store, TransportKind transport,
                                              InToAdmin in_to_admin = InToAdmin::nothing) {
    Fixture f{ExecKind::io_context, store};
    auto cfg = f.cfg();
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    const auto clock = std::make_shared<SleepCountingClock>(f.clock, kLifecycleHeartbeat);
    cfg.clock_override = clock;
    Session sess{f.engine, cfg};
    // Before open(), as in the cells this one is the control of.
    CloseCell cell{f, sess};
    const bool starts_a_close = in_to_admin == InToAdmin::a_second_graceful_close;
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        cell.to_admin(msg_type);
        if (starts_a_close && msg_type == "5" && !cell.inside.read) {
            asio::co_spawn(sess.executor().underlying(), sess.close(close_mode::graceful),
                           cell.completes(cell.started, "the callback's close"));
            cell.read_inside_callback();
        }
    };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);

    const fixpp::core::steady_time_point clock_before = f.clock->steady_now();
    asio::co_spawn(sess.executor().underlying(), sess.close(close_mode::graceful),
                   cell.completes(cell.outer, "the graceful close"));
    // The close is in its wait once onLogout has run and a sleep is in flight on the
    // session's clock. HeartBtInt is 0, so no liveness loop sleeps there.
    const auto in_its_wait = [&] {
        return cell.on_logout_calls > 0 && clock->counts().other_in_flight > 0;
    };
    const bool reached_the_wait = fixpp::test_support::pump_until(
        f.ioc, [&] { return cell.outer.done || in_its_wait(); }, kClosePumpBound,
        fixpp::test_support::kPumpSlice, "CallbackSend::no_close_started_reaches_the_wait");
    // Read before the clock is advanced.
    const bool done_in_the_wait = cell.outer.done || cell.started.done;
    const std::string where_in_the_wait = where_is(sess);
    const std::size_t noted_in_the_wait = cell.order.size();
    const bool advanced_in_the_wait = f.clock->steady_now() != clock_before;

    bool completed =
        reached_the_wait && !done_in_the_wait &&
        f.end_logout_wait_when(
            in_its_wait, [] { return std::string("the graceful close had left its wait"); },
            std::chrono::milliseconds{cfg.logout_disconnect_timeout_ms},
            "CallbackSend::no_close_started_logout_wait");
    // Bounded: a close that does not complete is reported below, not waited for.
    completed =
        completed &&
        fixpp::test_support::pump_until(
            f.ioc, [&] { return cell.outer.done && (cell.started.done || !starts_a_close); },
            kClosePumpBound, fixpp::test_support::kPumpSlice, "CallbackSend::no_close_started");
    const bool clock_advanced = f.clock->steady_now() != clock_before;
    if (!completed) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                        "CallbackSend::no_close_started");
    }

    const std::string at_the_end = where_is(sess);
    const std::vector<std::string> wire(
        f.wire.begin() + static_cast<std::ptrdiff_t>(cell.wire_before), f.wire.end());
    const auto logouts_sent = std::ranges::count_if(
        wire, [](const std::string& frame) { return field(frame, 35) == "5"; });
    const std::string reading =
        std::string(starts_a_close ? "a second graceful close started in the Logout's toAdmin"
                                   : "no close started in the Logout's toAdmin") +
        "; in the wait: " + where_in_the_wait + ", the graceful close " +
        (done_in_the_wait ? "completed" : "not completed") + ", the mock clock " +
        (advanced_in_the_wait ? "advanced" : "not advanced") + "; at the end: " + at_the_end +
        ", the mock clock " + (clock_advanced ? "advanced" : "not advanced") +
        "; .order = " + literal(cell.order) +
        "; entries of .order noted before the clock was advanced: " +
        std::to_string(noted_in_the_wait) + "; .callbacks = " + literal(cell.callbacks) +
        "; the graceful close: " + result_of(cell.outer) + "; the close started in toAdmin: " +
        (starts_a_close ? result_of(cell.started) : std::string("none")) + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + transport_text(f) + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);

    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal), "CallbackSend::no_close_started_teardown");
    }

    ASSERT_TRUE(reached_the_wait)
        << "PATH NOT DRIVEN: the graceful close neither completed nor reached its wait for the "
           "peer's Logout. "
        << reading;
    EXPECT_FALSE(done_in_the_wait)
        << "with no terminal close started in the Logout's toAdmin, no close completes while "
           "the mock clock stands. "
        << reading;
    EXPECT_EQ(where_in_the_wait, "LogoutSent closing")
        << "in its wait the graceful close has sent the Logout and has not finished. " << reading;
    EXPECT_TRUE(completed) << "the graceful close must complete once the mock clock has passed "
                              "logout_disconnect_timeout_ms. "
                           << reading;
    EXPECT_TRUE(clock_advanced) << reading;
    EXPECT_EQ(position_of(cell.order, "the graceful close completes"), noted_in_the_wait)
        << "the graceful close's completion is the first thing noted after the clock was "
           "advanced. "
        << reading;
    EXPECT_EQ(result_of(cell.outer), "ok") << reading;
    EXPECT_EQ(at_the_end, "Disconnected closed_drained") << reading;
    EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;
    EXPECT_EQ(logouts_sent, 1) << "the Logout is transmitted once. " << reading;
    EXPECT_LE(f.live_writes.max_in_flight, 1) << "one live write in flight at a time. " << reading;
    if (transport == TransportKind::live_suspending_write) {
        // The Logout step's own deadline ended the wait, so close() makes no direct call.
        EXPECT_EQ(f.live_writes.closes - f.live_writes.async_closes, 0U)
            << "the transport's close() is not called directly. " << reading;
        EXPECT_EQ(f.live_writes.async_closes, 1U)
            << "the transport's close_async() is called once. " << reading;
    }
    if (starts_a_close) {
        ASSERT_TRUE(cell.inside.read)
            << "PATH NOT DRIVEN: the Logout's toAdmin did not start its close. " << reading;
        EXPECT_EQ(result_of(cell.started), result_of(cell.outer))
            << "the close started in toAdmin joins the first and returns its result. " << reading;
    }
}

// §3, NC-25 (c): a terminal close that had taken close()'s wait before the Logout step
// read the count. In one fromApp the callback starts a graceful close and then a terminal
// one. Both wait by one post, in that order, and the terminal one is counted. The
// graceful close resumes first and runs the Logout step, which reads a count that is not
// zero and does not move across the Logout's toAdmin. So the Logout is not cut. The
// clause is positive on purpose: an arm in which no Logout is emitted cannot tell a step
// that tests the count for "not zero" from one that tests it for "moved".
void run_terminal_close_that_waited_before_the_logout_step(StoreKind store) {
    Fixture f{ExecKind::io_context, store};
    auto cfg = f.cfg();
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    // Declared before the session, so that it outlives the delivery.
    const auto order = peer_frame("D", 2,
                                  "11=PEER-1\x01"
                                  "54=1\x01"
                                  "55=AAPL\x01");
    Session sess{f.engine, cfg};
    CloseCell cell{f, sess};
    // Assigned after open(), which binds the session's executor.
    asio::any_io_executor ex;
    SendOutcome terminal;
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_to_admin = [&](std::string_view msg_type) { cell.to_admin(msg_type); };
    f.app->on_from_app = [&] {
        if (cell.inside.read) return;
        cell.note("fromApp");
        asio::co_spawn(ex, sess.close(close_mode::graceful),
                       cell.completes(cell.started, "the graceful close"));
        asio::co_spawn(ex, sess.close(close_mode::terminal),
                       cell.completes(terminal, "the terminal close"));
        cell.read_inside_callback();
        cell.note("fromApp returns");
    };
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ex = sess.executor().underlying();
    const std::size_t wire_after_the_logon = f.wire.size();
    const fixpp::core::steady_time_point clock_before = f.clock->steady_now();
    asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{order}),
                   cell.completes(cell.outer, "on_inbound_frame"));
    // Bounded: an operation that does not complete is reported below, not waited for.
    const bool completed = fixpp::test_support::pump_until(
        f.ioc, [&] { return cell.outer.done && cell.started.done && terminal.done; },
        kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::terminal_close_waited_before_the_logout_step");
    const bool clock_advanced = f.clock->steady_now() != clock_before;
    if (!completed) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(
            f.ioc, *f.clock, "CallbackSend::terminal_close_waited_before_the_logout_step");
    }
    std::vector<std::string> wire;
    for (std::size_t i = wire_after_the_logon; i < f.wire.size(); ++i) {
        wire.push_back(brief(f.wire[i]));
    }
    const auto logouts_sent =
        std::ranges::count_if(wire, [](const std::string& w) { return w.starts_with("35=5"); });
    const std::string reading =
        std::string(
            "a graceful and then a terminal close started in one fromApp; inside "
            "fromApp after the two starts: ") +
        (cell.inside.read ? cell.inside.state + " " + cell.inside.lifecycle
                          : "fromApp did not run") +
        "; .order = " + literal(cell.order) + "; .callbacks = " + literal(cell.callbacks) +
        "; the wire after the Logon exchange = " + literal(wire) +
        "; on_inbound_frame: " + result_of(cell.outer) +
        "; the graceful close: " + result_of(cell.started) +
        "; the terminal close: " + result_of(terminal) + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + "; the mock clock was " +
        (clock_advanced ? "advanced" : "not advanced") + "; " + where_is(sess) + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal),
                    "CallbackSend::terminal_close_waited_before_the_logout_step_teardown");
    }

    ASSERT_TRUE(cell.inside.read)
        << "PATH NOT DRIVEN: fromApp did not run and start the two closes. " << reading;
    EXPECT_EQ(logouts_sent, 1) << "the Logout is transmitted once: it is not cut. " << reading;
    EXPECT_TRUE(completed) << "every operation completes within the pump's bound. " << reading;
}

}  // namespace

// The condition of `.specify/563-564-callback-send.md` §2.6 (§3, NC-21): the test body starts
// a graceful close, and the toAdmin of that close's Logout starts a terminal one. The Logout
// is cut: the session is written Disconnected when toAdmin has returned, the Logout is
// numbered and stored where there is a store, and it is not transmitted. Every arm asserts
// the same clauses; they are spelled out in run_lifecycle_callback_starts_close.
TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::file, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_FileStore_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::file, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_NoStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::none, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_NoStore_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::none, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0});
}

// NC-21's seventh arm: the fixture's executor is a strand over the io_context, and the
// session's own strand is made over that.
TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_Strand) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::on_a_strand());
}

// §3, NC-22: the FileStore arm on the live transport, forced into each order of the Logout's
// store call against the terminal close by the gate on the file executor. First arm: the
// thread that hands the Logout's write over waits until the pool is idle, so the completion
// of the store call is queued on the session's executor first.
TEST(CallbackSend,
     ToAdminOfGracefulCloseStartsClose_Terminal_FileStore_LiveWrite_StoreCompletionFirst) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::file, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::behind_the_gate(FileGate::Mode::submitter_waits_for_the_pool));
}

// NC-22, second arm: the Logout's write job waits behind the cell's job on the pool's thread
// until the session's executor has run dry, so whatever the terminal close brings about on
// the session's executor comes before the completion of the store call. The order of the
// file executor's jobs is kept.
TEST(CallbackSend,
     ToAdminOfGracefulCloseStartsClose_Terminal_FileStore_LiveWrite_StoreCompletionLast) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::file, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::behind_the_gate(FileGate::Mode::holds_the_pools_thread));
}

// §3, NC-23: NC-21's six arms with reset_on_logout set. 104-sequence-reset-fidelity
// (contract RR-1; B-104-1) supersedes "a Logout that was cut is not a Logout that was
// sent, so the teardown reset does not fire" by name: reset_on_logout resets only when a
// Logout received from the peer reaches its reset point, no peer Logout is received here,
// and the Logout fixpp sends, cut or not, makes no reset. So the store still holds the
// Logout, and the next outbound number is the Logout's plus one in the manager and in the
// store.
TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_ResetOnLogout) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::with_reset_on_logout());
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_ResetOnLogout_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::with_reset_on_logout());
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_ResetOnLogout_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::file, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::with_reset_on_logout());
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_ResetOnLogout_FileStore_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::file, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = 2,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::with_reset_on_logout());
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_ResetOnLogout_NoStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::none, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::with_reset_on_logout());
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_ResetOnLogout_NoStore_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::none, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = {},
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::with_reset_on_logout());
}

// §3, NC-24 (a): the condition on a store whose store() call suspends more often than the
// shipped stores' do. The call is still suspended when the terminal close has had its turn.
TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_StoreWithMoreHops) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::on_the_stepped_store(SteppedStoreState::Kind::more_hops));
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_StoreWithMoreHops_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::live_suspending_write,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::on_the_stepped_store(SteppedStoreState::Kind::more_hops));
}

// The control of the two cells above, on their reading "the store's call was still
// suspended when the terminal close had had its turn": the same store double, whose call
// here returns without suspending. That reading is then "no", and the ending is the same.
TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_StoreThatReturnsAtOnce) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"35=A 34=1", "35=5 34=2", "none", "none"},
            .next_out = 3,
            .next_in = 2,
            .store_next_out = 3,
            .store_next_in = {},
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::on_the_stepped_store(SteppedStoreState::Kind::returns_at_once));
}

// §3, NC-33: the condition with reset_on_disconnect set (ruling R-10). The teardown reset of
// close() runs after the Logout step, as on every close with this setting: the store is
// emptied, and both next numbers are their initial value in the manager and in the store.
// The Logout is not on the wire. That the Logout was stored before the reset is not
// asserted here.
TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_ResetOnDisconnect) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"none", "none", "none", "none"},
            .next_out = 1,
            .next_in = 1,
            .store_next_out = 1,
            .store_next_in = 1,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::with_reset_on_disconnect());
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_ResetOnDisconnect_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::to_admin_of_a_graceful_closes_logout, session_role::initiator,
        close_mode::terminal, StoreKind::file, TransportKind::sync_capture,
        ArmValues{
            .entered = "Active closing",
            .order = {"transmit 35=A 34=1 [LogonSent open]", "toAdmin(Logout) [Active closing]",
                      "toAdmin(Logout) returns [Active closing]", "onLogout [Disconnected closing]",
                      "the graceful close completes [Disconnected closed_drained]",
                      "the callback's close completes [Disconnected closed_drained]"},
            .callbacks = {"toAdmin 35=A [LogonSent open]"},
            .results = {"the graceful close: ok", "the callback's close: ok"},
            .wire = {"35=A 34=1"},
            .retained = {"none", "none", "none", "none"},
            .next_out = 1,
            .next_in = 1,
            .store_next_out = 1,
            .store_next_in = 1,
            .at_the_end = "Disconnected closed_drained",
            .writes_after_close = 0,
            .writes_refused = 0},
        ArmSetup::with_reset_on_disconnect());
}

// The condition of the cells above, with the session's next outbound number at its
// maximum when the graceful close starts (`.specify/563-564-callback-send.md` §3, NC-32;
// §2.6 "The mechanism", statement 4, "The exit"). The Logout's toAdmin is called before
// the Logout takes its number. So the terminal close is started first, and
// assign_outbound() then refuses the number: the Logout step leaves by its exit after a
// failed assign_outbound(), before any store call and any transmit. The state history
// is read through fsm_visit_history(), which gains an entry at every recorded
// transition, also at one that does not change the state.
TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Terminal_OutboundNumberAtItsMaximum) {
    Fixture f{ExecKind::io_context, StoreKind::memory};
    auto cfg = f.cfg();
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    Session sess{f.engine, cfg};
    // Before open(), as in the cells above.
    CloseCell cell{f, sess};
    // Assigned after open(), which binds the session's executor.
    asio::any_io_executor ex;
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (msg_type == "5" && !cell.inside.read) {
            cell.note("toAdmin(Logout)");
            asio::co_spawn(ex, sess.close(close_mode::terminal),
                           cell.completes(cell.started, "the callback's close"));
            cell.read_inside_callback();
            cell.note("toAdmin(Logout) returns");
            return;
        }
        cell.to_admin(msg_type);
    };
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ex = sess.executor().underlying();
    const auto visits_of = [&](fsm_state s) {
        return std::ranges::count(sess.fsm_visit_history(), s);
    };
    const auto history_text = [&] {
        std::vector<std::string> names;
        for (const fsm_state s : sess.fsm_visit_history()) names.emplace_back(name_of(s));
        return literal(names);
    };
    // The frames transmitted until here are the Logon exchange's.
    const std::size_t wire_after_the_logon = f.wire.size();
    const auto disconnected_before = visits_of(fsm_state::Disconnected);
    const std::string history_before = history_text();

    auto& mgr = session_test_access::seqnum_mgr(sess);
    seqnum_manager_test_access::set_counters(mgr, mgr.next_inbound_unsafe(), seqnum_max);
    const seqnum_t out_when_the_close_began = next_out(sess);
    const fixpp::core::steady_time_point clock_before = f.clock->steady_now();
    asio::co_spawn(ex, sess.close(close_mode::graceful),
                   cell.completes(cell.outer, "the graceful close"));
    // Bounded: a close that does not complete is reported below, not waited for. The
    // cell does not advance the clock.
    const bool completed = fixpp::test_support::pump_until(
        f.ioc, [&] { return cell.outer.done && (cell.started.done || !cell.inside.read); },
        kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::outbound_number_at_its_maximum");
    // Recorded before the drain, which completes what it cancels.
    const std::string graceful_result = result_of(cell.outer);
    const std::string terminal_result = result_of(cell.started);
    const bool clock_advanced = f.clock->steady_now() != clock_before;
    if (!completed) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(
            f.ioc, *f.clock, "CallbackSend::outbound_number_at_its_maximum");
    }

    const std::size_t history_size = sess.fsm_visit_history().size();
    const auto disconnected_visits = visits_of(fsm_state::Disconnected);
    const auto logout_sent_visits = visits_of(fsm_state::LogoutSent);
    std::vector<std::string> wire;
    for (std::size_t i = wire_after_the_logon; i < f.wire.size(); ++i) {
        wire.push_back(brief(f.wire[i]));
    }
    const std::string reading =
        std::string(
            "the next outbound number at its maximum; when the close began: next "
            "outbound number ") +
        std::to_string(out_when_the_close_began) + " (the maximum is " +
        std::to_string(seqnum_max) + "), the state history " + history_before +
        "; inside toAdmin after the start: " +
        (cell.inside.read ? cell.inside.state + " " + cell.inside.lifecycle
                          : "toAdmin did not run") +
        "; at the end: the state history " + history_text() + ", visits of Disconnected " +
        std::to_string(disconnected_visits) + " (before the close " +
        std::to_string(disconnected_before) + "), visits of LogoutSent " +
        std::to_string(logout_sent_visits) + "; .order = " + literal(cell.order) +
        "; .callbacks = " + literal(cell.callbacks) +
        "; the wire after the Logon exchange = " + literal(wire) + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + "; the graceful close: " + graceful_result +
        "; the callback's close: " + terminal_result + "; next outbound number " +
        std::to_string(next_out(sess)) + "; the mock clock was " +
        (clock_advanced ? "advanced" : "not advanced") + "; " + where_is(sess) + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);

    // A session that no close() has closed is closed here.
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal),
                    "CallbackSend::outbound_number_at_its_maximum_teardown");
    }

    ASSERT_EQ(out_when_the_close_began, seqnum_max)
        << "PATH NOT DRIVEN: the next outbound number was not at its maximum when the close "
           "began. "
        << reading;
    ASSERT_TRUE(cell.inside.read)
        << "PATH NOT DRIVEN: the Logout's toAdmin did not run and start its close. " << reading;
    ASSERT_LT(history_size, 16U)
        << "PATH NOT DRIVEN: the state history has wrapped, so it no longer holds every "
           "transition of this session. "
        << reading;
    EXPECT_EQ(disconnected_visits, 1)
        << "the state history holds one visit of Disconnected. " << reading;
    EXPECT_TRUE(wire.empty()) << "nothing is on the wire after the Logon. " << reading;
    EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;
    EXPECT_EQ(logout_sent_visits, 0) << "LogoutSent was never the session's state. " << reading;
    EXPECT_TRUE(completed) << "both closes complete, with the mock clock standing. " << reading;
    EXPECT_FALSE(clock_advanced) << reading;
    EXPECT_EQ(graceful_result, "ok") << reading;
    EXPECT_EQ(terminal_result, "ok") << reading;
}

// The control of the cells above: no close is started in the Logout's toAdmin.
TEST(CallbackSend, ToAdminOfGracefulCloseStartsNoClose) {
    run_graceful_close_with_no_close_started(StoreKind::memory, TransportKind::sync_capture);
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsNoClose_LiveWrite) {
    run_graceful_close_with_no_close_started(StoreKind::memory,
                                             TransportKind::live_suspending_write);
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsNoClose_FileStore) {
    run_graceful_close_with_no_close_started(StoreKind::file, TransportKind::sync_capture);
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsNoClose_FileStore_LiveWrite) {
    run_graceful_close_with_no_close_started(StoreKind::file, TransportKind::live_suspending_write);
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsNoClose_NoStore) {
    run_graceful_close_with_no_close_started(StoreKind::none, TransportKind::sync_capture);
}

TEST(CallbackSend, ToAdminOfGracefulCloseStartsNoClose_NoStore_LiveWrite) {
    run_graceful_close_with_no_close_started(StoreKind::none, TransportKind::live_suspending_write);
}

// §3, NC-25 (b): a second graceful close started in the Logout's toAdmin.
TEST(CallbackSend, ToAdminOfGracefulCloseStartsClose_Graceful) {
    run_graceful_close_with_no_close_started(StoreKind::memory, TransportKind::sync_capture,
                                             InToAdmin::a_second_graceful_close);
}

TEST(CallbackSend, FromAppStartsGracefulThenTerminalClose) {
    run_terminal_close_that_waited_before_the_logout_step(StoreKind::memory);
}

TEST(CallbackSend, FromAppStartsGracefulThenTerminalClose_NoStore) {
    run_terminal_close_that_waited_before_the_logout_step(StoreKind::none);
}

// ── The cells of `.specify/563-564-callback-send.md` §2.6 beyond the six arms ──
//
// §3, "§2.6's rows", NC-24 (b) and NC-26 to NC-31. In each the test body starts a
// graceful close and the toAdmin of its Logout starts a terminal one, so the Logout is
// cut, unless the cell's comment says otherwise.

namespace {

// A logout timeout that close()'s grace timer, a timer on real time, reaches while a
// cell holds a store call. The cells of NC-24 (b) and NC-28 count on
// std::chrono::steady_clock from an instant read right before the graceful close is
// spawned, and assert that no close completes before one timeout has elapsed. They keep
// their hold until both closes have completed and one timeout has elapsed, or until
// kClosePumpBound: the release waits for the closes and not for a time, so a slow run
// only takes longer, and a close that waits for the held call meets the bound with the
// hold still in place. The bound is the competing event's margin, as a ratio of the
// timeout: the grace timer must end the closes well inside it.
constexpr std::uint32_t kShortLogoutMs = 300;
static_assert(kClosePumpBound >= std::chrono::milliseconds{kGraceOverPumpBound * kShortLogoutMs},
              "a cell holding a store call must wait well past the short logout timeout");
// The cells of NC-29 hold the Logout's own write job on real time until three timeouts
// have elapsed, so a close that waits for that job completes at three timeouts or later.
constexpr long long kHoldPastTheTimeoutMs = 3LL * kShortLogoutMs;

// How many handlers a cell lets the session's executor run before it reads a snapshot.
// A bound and not a test that nothing is left to run: a close that has joined posts
// itself again while it waits.
constexpr std::size_t kSnapshotTurns = 512;

std::size_t run_handlers(asio::io_context& ioc, std::size_t most) {
    std::size_t turns = 0;
    while (turns < most && ioc.poll_one() != 0) ++turns;
    ioc.restart();
    return turns;
}

// The peer's order, MsgSeqNum 2: the frame after the Logon exchange.
std::vector<std::byte> peer_order_2() {
    return peer_frame("D", 2,
                      "11=PEER-1\x01"
                      "54=1\x01"
                      "55=AAPL\x01");
}

enum class HeldFor { until_released, past_the_logout_timeout };

// The held-lock scene (§3, NC-26 and NC-28). A FileStore session is Active, its file
// executor behind the gate's third mode. The peer's order arrives; its inbound persist
// takes the store's lock, and its job is the one the gate keeps, so the lock stays taken
// while the pool stays free. The test body starts a graceful close, whose flush goes
// through the pool; the Logout's toAdmin starts a terminal close; the Logout's store
// call reaches the lock.
//   until_released (NC-26): the cell reads a snapshot, opens the gate and pumps. Nothing
//     cancels the Logout's store call, so the Logout is retained and both closes
//     complete once the lock is free, with the mock clock standing.
//   past_the_logout_timeout (NC-28, the bound of ruling R-9): logout_disconnect_timeout_ms
//     is kShortLogoutMs and the gate stays closed until both closes have completed and
//     one timeout has elapsed, or until kClosePumpBound. The grace timer ends the close:
//     both closes complete at its expiry, and nothing is stored for the Logout.
// The kept job's coroutine is spawned with record_into(), a handler with no cancellation
// slot, so no cancellation reaches it while its job is kept: the condition of the
// gate's third mode.
void run_cut_logout_behind_a_held_store_lock(TransportKind transport, HeldFor held_for) {
    const bool short_timeout = held_for == HeldFor::past_the_logout_timeout;
    Fixture f{ExecKind::io_context, StoreKind::file};
    const auto gate = std::make_shared<FileGate>(f.file_pool, FileGate::Mode::keeps_the_first_job);
    // After `f`, so that the gate is released before the fixture joins its pool.
    const FileGate::ReleaseOnExit release_on_exit{gate};
    auto cfg = f.cfg();
    std::shared_ptr<StoreCalls> store_calls;
    {
        // The fixture's FileStore, its file executor behind the gate, and its store()
        // calls recorded.
        FileStore::Config fc;
        fc.directory = f.file_dir;
        fc.max_frame_bytes = 4096;
        fc.file_io_executor = GatedFileExecutor{.inner = f.file_pool.get_executor(), .gate = gate};
        const auto recording =
            std::make_shared<RecordingStoreFactory>(std::make_shared<FileStoreFactory>(fc));
        store_calls = recording->calls;
        cfg.store_factory = recording;
    }
    const std::uint32_t timeout_ms = short_timeout ? kShortLogoutMs : kLogoutWaitMs;
    cfg.logout_disconnect_timeout_ms = timeout_ms;
    const auto clock = std::make_shared<SleepCountingClock>(f.clock, kLifecycleHeartbeat);
    cfg.clock_override = clock;
    // Declared before the session, so that it outlives the delivery.
    const auto order = peer_order_2();
    Session sess{f.engine, cfg};
    CloseCell cell{f, sess};
    // Assigned after open(), which binds the session's executor.
    asio::any_io_executor ex;
    EventLog times;
    long long graceful_done_ms = -1;
    long long terminal_done_ms = -1;
    int from_app_calls = 0;
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_from_app = [&] {
        ++from_app_calls;
        cell.note("fromApp");
    };
    f.app->on_lifecycle = [&](const char* name) {
        if (std::string_view{name} == "onLogout") times.note("onLogout");
        cell.lifecycle_callback(name);
    };
    f.live_writes.on_close_call = [&](const char* what) { times.note(what); };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (msg_type == "5" && !cell.inside.read) {
            cell.note("toAdmin(Logout)");
            times.note("toAdmin(Logout)");
            asio::co_spawn(ex, sess.close(close_mode::terminal),
                           [&](std::exception_ptr ep, expected_t<void> r) {
                               terminal_done_ms = times.note("the terminal close completes");
                               cell.completes(cell.started, "the callback's close")(ep,
                                                                                    std::move(r));
                           });
            cell.read_inside_callback();
            cell.note("toAdmin(Logout) returns");
            return;
        }
        cell.to_admin(msg_type);
    };
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);
    ex = sess.executor().underlying();
    const std::size_t wire_after_the_logon = f.wire.size();

    // The other writer: the peer's order. Its inbound persist is kept at the gate with
    // the store's lock taken.
    gate->arm();
    SendOutcome inbound;
    asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{order}),
                   record_into(inbound));
    const bool persist_kept = fixpp::test_support::pump_until(
        f.ioc, [&] { return gate->kept_jobs.load() > 0; }, kClosePumpBound,
        fixpp::test_support::kPumpSlice, "CallbackSend::held_lock_persist_kept");

    const fixpp::core::steady_time_point clock_before = f.clock->steady_now();
    times.start();
    asio::co_spawn(ex, sess.close(close_mode::graceful),
                   [&](std::exception_ptr ep, expected_t<void> r) {
                       graceful_done_ms = times.note("the graceful close completes");
                       cell.completes(cell.outer, "the graceful close")(ep, std::move(r));
                   });
    // The close's own flush goes through the file executor before the Logout step; this
    // pump waits for it.
    const bool close_started = fixpp::test_support::pump_until(
        f.ioc, [&] { return cell.inside.read; }, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::held_lock_close_started");
    const std::size_t turns = run_handlers(f.ioc, kSnapshotTurns);

    // The snapshot, with the lock held.
    const std::string where_in_the_snapshot = where_is(sess);
    const bool a_close_done_in_the_snapshot = cell.outer.done || cell.started.done;
    const bool inbound_returned_in_the_snapshot = inbound.done;
    const std::size_t sleeps_in_the_snapshot = clock->counts().other_in_flight;
    const int on_logout_calls_in_the_snapshot = cell.on_logout_calls;
    const bool to_admin_returned_in_the_snapshot =
        position_of(cell.order, "toAdmin(Logout) returns") != cell.order.size();
    const bool logout_store_made_in_the_snapshot = store_calls->made(2);
    const bool logout_store_returned_in_the_snapshot = store_calls->returned(2);

    // NC-28: the gate stays closed until both closes have completed and the logout
    // timeout has elapsed. A close that waits for the gate meets kClosePumpBound with the
    // gate still closed.
    std::string past_the_timeout = "not applicable";
    bool closes_done_past_the_timeout = false;
    if (short_timeout) {
        (void)fixpp::test_support::pump_until(
            f.ioc,
            [&] {
                return cell.outer.done && cell.started.done &&
                       times.ms() >= static_cast<long long>(kShortLogoutMs);
            },
            kClosePumpBound, fixpp::test_support::kPumpSlice,
            "CallbackSend::held_lock_past_the_timeout");
        closes_done_past_the_timeout = cell.outer.done && cell.started.done;
        past_the_timeout = where_is(sess) + ", the graceful close " + result_of(cell.outer) +
                           ", the terminal close " + result_of(cell.started) + ", onLogout calls " +
                           std::to_string(cell.on_logout_calls) + ", the mock clock " +
                           (f.clock->steady_now() != clock_before ? "advanced" : "not advanced");
    }
    const bool clock_stood_until_the_gate_opened = f.clock->steady_now() == clock_before;

    const long long gate_opened_ms = times.note("the gate is opened");
    gate->release();
    const auto all_done = [&] { return cell.outer.done && cell.started.done && inbound.done; };
    const bool completed_without_the_clock =
        fixpp::test_support::pump_until(f.ioc, all_done, kClosePumpBound,
                                        fixpp::test_support::kPumpSlice, "CallbackSend::held_lock");
    const bool clock_advanced = f.clock->steady_now() != clock_before;
    if (!completed_without_the_clock) {
        // A step in a wait that only the session's clock ends: the run is made to end.
        f.clock->advance(std::chrono::milliseconds{timeout_ms} + std::chrono::milliseconds{1});
        if (!fixpp::test_support::pump_until(f.ioc, all_done, kClosePumpBound,
                                             fixpp::test_support::kPumpSlice,
                                             "CallbackSend::held_lock_after_the_clock")) {
            f.keep.reset();
            fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                            "CallbackSend::held_lock");
        }
    }

    const std::string at_the_end = where_is(sess);
    const auto logout_sent_visits =
        std::ranges::count(sess.fsm_visit_history(), fsm_state::LogoutSent);
    std::vector<std::string> retained_full;
    const std::vector<std::string> retained = retained_frames(f, sess, retained_full);
    const std::optional<seqnum_t> store_out = store_next(f, sess, direction_t::outbound);
    const std::optional<seqnum_t> store_in = store_next(f, sess, direction_t::inbound);
    std::vector<std::string> wire;
    for (std::size_t i = wire_after_the_logon; i < f.wire.size(); ++i) {
        wire.push_back(brief(f.wire[i]));
    }
    const auto logouts_sent =
        std::ranges::count_if(wire, [](const std::string& w) { return w.starts_with("35=5"); });
    const std::string reading =
        std::string("the held-lock scene, ") +
        (short_timeout ? "held past the logout timeout" : "held until released") + ", transport " +
        (transport == TransportKind::live_suspending_write ? "live" : "the synchronous sink") +
        ", logout_disconnect_timeout_ms " + std::to_string(timeout_ms) +
        "; the persist was kept at the gate: " + (persist_kept ? "yes" : "NO") +
        "; inside toAdmin after the start: " +
        (cell.inside.read ? cell.inside.state + " " + cell.inside.lifecycle
                          : "toAdmin did not run") +
        "; the snapshot, after " + std::to_string(turns) + " handler(s): " + where_in_the_snapshot +
        ", a close " + (a_close_done_in_the_snapshot ? "COMPLETED" : "not completed") +
        ", sleeps in flight on the session's clock " + std::to_string(sleeps_in_the_snapshot) +
        ", onLogout calls " + std::to_string(on_logout_calls_in_the_snapshot) +
        ", the Logout's store call " + (logout_store_made_in_the_snapshot ? "made" : "NOT made") +
        (logout_store_returned_in_the_snapshot ? " and RETURNED" : " and not returned") +
        ", the held on_inbound_frame " +
        (inbound_returned_in_the_snapshot ? "RETURNED" : "not returned") +
        "; past the timeout, the gate still closed: " + past_the_timeout +
        "; the gate was opened at " + std::to_string(gate_opened_ms) +
        " ms; after it: completed without the clock " +
        (completed_without_the_clock ? "yes" : "NO") + ", the mock clock " +
        (clock_advanced ? "ADVANCED by then" : "not advanced by then") +
        "; the graceful close completed at " + std::to_string(graceful_done_ms) +
        " ms, the terminal close at " + std::to_string(terminal_done_ms) +
        " ms; times = " + literal(times.events()) + "; .order = " + literal(cell.order) +
        "; .callbacks = " + literal(cell.callbacks) +
        "; the wire after the Logon exchange = " + literal(wire) +
        "; .retained = " + literal(retained) + "; next_out " + std::to_string(next_out(sess)) +
        ", next_in " + std::to_string(next_in(sess)) + ", store next out " + literal(store_out) +
        ", store next in " + literal(store_in) + "; the graceful close: " + result_of(cell.outer) +
        "; the terminal close: " + result_of(cell.started) +
        "; on_inbound_frame: " + result_of(inbound) + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + "; visits of LogoutSent " +
        std::to_string(logout_sent_visits) + "; fromApp calls " + std::to_string(from_app_calls) +
        "; at the end: " + at_the_end + transport_text(f) + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal), "CallbackSend::held_lock_teardown");
    }

    // The path.
    ASSERT_TRUE(persist_kept) << "PATH NOT DRIVEN: no job of the store was kept at the gate. "
                              << reading;
    ASSERT_EQ(gate->kept_jobs.load(), 1) << "PATH NOT DRIVEN: one job is kept. " << reading;
    ASSERT_FALSE(inbound_returned_in_the_snapshot)
        << "PATH NOT DRIVEN: the held on_inbound_frame had returned at the snapshot, so the "
           "store's lock was not held by its persist. "
        << reading;
    ASSERT_TRUE(close_started) << "PATH NOT DRIVEN: toAdmin did not start its close. " << reading;
    ASSERT_TRUE(to_admin_returned_in_the_snapshot)
        << "PATH NOT DRIVEN: the Logout's toAdmin had not returned at the snapshot. " << reading;
    ASSERT_TRUE(logout_store_made_in_the_snapshot)
        << "PATH NOT DRIVEN: the Logout's store call had not been made at the snapshot. "
        << reading;
    if (short_timeout) {
        ASSERT_GE(gate_opened_ms, static_cast<long long>(kShortLogoutMs))
            << "PATH NOT DRIVEN: the gate was opened before the logout timeout had elapsed. "
            << reading;
    }

    // The snapshot: the ending while the lock is held.
    EXPECT_EQ(sleeps_in_the_snapshot, 0U)
        << "no sleep is in flight on the session's clock: the step is at the store's lock, "
           "not in a wait. "
        << reading;
    EXPECT_TRUE(where_in_the_snapshot.starts_with("Disconnected"))
        << "the session is Disconnected while the Logout's store call is in flight. " << reading;
    EXPECT_EQ(on_logout_calls_in_the_snapshot, 1) << "onLogout has run once. " << reading;
    EXPECT_FALSE(logout_store_returned_in_the_snapshot)
        << "the Logout's store call has not returned while the lock is held. " << reading;
    EXPECT_FALSE(a_close_done_in_the_snapshot)
        << "neither close completes while the lock is held. " << reading;

    // What both arms end with.
    EXPECT_EQ(logouts_sent, 0) << "the Logout is not on the wire. " << reading;
    EXPECT_EQ(f.live_writes.started, 0U) << "no live write is begun. " << reading;
    EXPECT_EQ(result_of(cell.outer), "ok") << reading;
    EXPECT_EQ(result_of(cell.started), "ok") << reading;
    EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;
    EXPECT_NE(position_of(cell.order, "onLogout [Disconnected closing]"), cell.order.size())
        << "onLogout runs with the session Disconnected, when the cut is decided. " << reading;
    EXPECT_EQ(logout_sent_visits, 0) << "LogoutSent was never the session's state. " << reading;
    EXPECT_EQ(at_the_end, "Disconnected closed_drained") << reading;
    EXPECT_EQ(result_of(inbound), "ok") << "the held on_inbound_frame returns ok. " << reading;
    EXPECT_EQ(std::ranges::count(sess.fsm_visit_history(), fsm_state::Disconnected), 1)
        << "the state history holds one Disconnected entry. " << reading;
    // D-598-2 (fixpp#598) removed the store's operation_aborted handler these cells counted, so no
    // catch exists to fire.
    EXPECT_EQ(store_in, std::optional<seqnum_t>{3})
        << "the store's next inbound number is the peer's order's plus one. " << reading;
    // Past the logout timeout the cut Logout's store call was cancelled, so D-OUT-3 (rulings
    // R-16 and R-19) takes its number back.
    EXPECT_EQ(next_out(sess), short_timeout ? 2U : 3U)
        << "the session's next outbound number is the Logout's plus one, or the Logout's own "
           "where its store call was cancelled. "
        << reading;
    if (transport == TransportKind::live_suspending_write) {
        EXPECT_EQ(f.live_writes.closes - f.live_writes.async_closes, 1U)
            << "the transport's close() is called once directly. " << reading;
        EXPECT_EQ(f.live_writes.async_closes, 1U)
            << "the transport's close_async() is called once. " << reading;
    }
    ASSERT_EQ(retained.size(), kRetainedThrough) << reading;

    if (!short_timeout) {
        // NC-26: nothing cancels the Logout's store call.
        EXPECT_TRUE(completed_without_the_clock)
            << "both closes complete within the pump's bound once the lock is free. " << reading;
        EXPECT_FALSE(clock_advanced) << "the mock clock is not advanced. " << reading;
        EXPECT_EQ(retained[1], "35=5 34=2")
            << "the Logout is retained under its number. " << reading;
        EXPECT_EQ(store_out, std::optional<seqnum_t>{3})
            << "the store's next outbound number is the Logout's plus one. " << reading;
        return;
    }

    // NC-28: the bound. The grace timer ends the close while the lock is still held.
    EXPECT_TRUE(closes_done_past_the_timeout)
        << "both closes have completed with the gate still closed. " << reading;
    EXPECT_TRUE(clock_stood_until_the_gate_opened)
        << "the mock clock stands until the gate is opened. " << reading;
    EXPECT_GE(graceful_done_ms, static_cast<long long>(kShortLogoutMs))
        << "the graceful close does not complete before the logout timeout has elapsed. "
        << reading;
    EXPECT_GE(terminal_done_ms, static_cast<long long>(kShortLogoutMs))
        << "the terminal close does not complete before the logout timeout has elapsed. "
        << reading;
    EXPECT_FALSE(retained[1].starts_with("35="))
        << "nothing is stored under the Logout's number. " << reading;
    EXPECT_EQ(store_out, std::optional<seqnum_t>{2})
        << "the store's next outbound number is the Logout's own. " << reading;
}

}  // namespace

TEST(CallbackSend, CutLogoutBehindAHeldStoreLock) {
    run_cut_logout_behind_a_held_store_lock(TransportKind::sync_capture, HeldFor::until_released);
}

TEST(CallbackSend, CutLogoutBehindAHeldStoreLock_LiveWrite) {
    run_cut_logout_behind_a_held_store_lock(TransportKind::live_suspending_write,
                                            HeldFor::until_released);
}

TEST(CallbackSend, CutLogoutBehindAHeldStoreLock_PastTheLogoutTimeout_LiveWrite) {
    run_cut_logout_behind_a_held_store_lock(TransportKind::live_suspending_write,
                                            HeldFor::past_the_logout_timeout);
}

namespace {

// §3, NC-24 (b): the bound of ruling R-9 on a store of another kind. The Logout's store
// call holds until a cancellation reaches it, on the live transport, with
// logout_disconnect_timeout_ms short; the cell releases the store only when both closes
// have completed and the timeout has elapsed, or at kClosePumpBound. The grace timer
// ends the close: the join cancels the Logout
// step, the cancellation ends the store's hold, and the step leaves at once. The second
// kind of store loses the recorded cancellation, as the lock sequence of the shipped
// stores does: a step that still waited after its store call would then wait on the
// session's clock, which stands, and that arm's closes would not complete.
void run_cut_logout_on_a_store_that_holds(SteppedStoreState::Kind kind) {
    Fixture f{ExecKind::io_context, StoreKind::memory};
    auto cfg = f.cfg();
    const auto factory = std::make_shared<SteppedStoreFactory>(kind);
    const std::shared_ptr<SteppedStoreState> store = factory->state;
    cfg.store_factory = factory;
    cfg.logout_disconnect_timeout_ms = kShortLogoutMs;
    Session sess{f.engine, cfg};
    CloseCell cell{f, sess};
    // Assigned after open(), which binds the session's executor.
    asio::any_io_executor ex;
    EventLog times;
    long long graceful_done_ms = -1;
    long long terminal_done_ms = -1;
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_lifecycle = [&](const char* name) {
        if (std::string_view{name} == "onLogout") times.note("onLogout");
        cell.lifecycle_callback(name);
    };
    f.live_writes.on_close_call = [&](const char* what) { times.note(what); };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (msg_type == "5" && !cell.inside.read) {
            cell.note("toAdmin(Logout)");
            asio::co_spawn(ex, sess.close(close_mode::terminal),
                           [&](std::exception_ptr ep, expected_t<void> r) {
                               terminal_done_ms = times.note("the terminal close completes");
                               cell.completes(cell.started, "the callback's close")(ep,
                                                                                    std::move(r));
                           });
            cell.read_inside_callback();
            store->arm();
            cell.note("toAdmin(Logout) returns");
            return;
        }
        cell.to_admin(msg_type);
    };
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    f.attach_live_transport(sess);
    ex = sess.executor().underlying();
    const std::size_t wire_after_the_logon = f.wire.size();

    const fixpp::core::steady_time_point clock_before = f.clock->steady_now();
    times.start();
    asio::co_spawn(ex, sess.close(close_mode::graceful),
                   [&](std::exception_ptr ep, expected_t<void> r) {
                       graceful_done_ms = times.note("the graceful close completes");
                       cell.completes(cell.outer, "the graceful close")(ep, std::move(r));
                   });
    // The grace timer of close() is what is waited for, with the store's call still held:
    // the call is released when both closes have completed and the timeout has elapsed. A
    // close that waits for the release meets kClosePumpBound with the call still held.
    (void)fixpp::test_support::pump_until(
        f.ioc,
        [&] {
            return cell.outer.done && cell.started.done &&
                   times.ms() >= static_cast<long long>(kShortLogoutMs);
        },
        kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::store_that_holds_past_the_timeout");
    const bool closes_done_before_the_release = cell.outer.done && cell.started.done;
    const int calls_before_the_release = store->calls;
    const bool clock_stood = f.clock->steady_now() == clock_before;
    const std::string before_the_release = where_is(sess) + ", the graceful close " +
                                           result_of(cell.outer) + ", the terminal close " +
                                           result_of(cell.started);

    const long long released_ms = times.note("the cell releases the store's call");
    store->release();
    const auto all_done = [&] { return cell.outer.done && cell.started.done; };
    const bool completed = fixpp::test_support::pump_until(f.ioc, all_done, kClosePumpBound,
                                                           fixpp::test_support::kPumpSlice,
                                                           "CallbackSend::store_that_holds");
    if (!completed) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                        "CallbackSend::store_that_holds");
    }

    std::vector<std::string> retained_full;
    const std::vector<std::string> retained = retained_frames(f, sess, retained_full);
    std::vector<std::string> wire;
    for (std::size_t i = wire_after_the_logon; i < f.wire.size(); ++i) {
        wire.push_back(brief(f.wire[i]));
    }
    const auto logouts_sent =
        std::ranges::count_if(wire, [](const std::string& w) { return w.starts_with("35=5"); });
    const std::string reading =
        std::string("the cut Logout on a store that holds its call; the store ") +
        (kind == SteppedStoreState::Kind::holds_then_loses_the_cancellation
             ? "resets the caller's cancellation state"
             : "leaves the caller's cancellation state alone") +
        "; logout_disconnect_timeout_ms " + std::to_string(kShortLogoutMs) +
        "; store() calls held before the release " + std::to_string(calls_before_the_release) +
        "; before the release: " + before_the_release + ", the mock clock " +
        (clock_stood ? "not advanced" : "ADVANCED") + "; the store's call was released at " +
        std::to_string(released_ms) + " ms; a cancellation reached the store's call: " +
        (store->reached_by_a_cancellation ? "yes" : "NO") + "; the graceful close completed at " +
        std::to_string(graceful_done_ms) + " ms, the terminal close at " +
        std::to_string(terminal_done_ms) + " ms; times = " + literal(times.events()) +
        "; .order = " + literal(cell.order) +
        "; the wire after the Logon exchange = " + literal(wire) +
        "; .retained = " + literal(retained) + "; next_out " + std::to_string(next_out(sess)) +
        "; the graceful close: " + result_of(cell.outer) +
        "; the terminal close: " + result_of(cell.started) + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + "; at the end: " + where_is(sess) +
        transport_text(f) + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal), "CallbackSend::store_that_holds_teardown");
    }

    ASSERT_TRUE(cell.inside.read) << "PATH NOT DRIVEN: toAdmin did not start its close. "
                                  << reading;
    ASSERT_EQ(calls_before_the_release, 1)
        << "PATH NOT DRIVEN: the Logout's store call was not made and held. " << reading;
    ASSERT_GE(released_ms, static_cast<long long>(kShortLogoutMs))
        << "PATH NOT DRIVEN: the store's call was released before the logout timeout had "
           "elapsed. "
        << reading;
    EXPECT_TRUE(closes_done_before_the_release)
        << "both closes complete while the store's call is still held by the cell. " << reading;
    EXPECT_TRUE(clock_stood) << "the mock clock stands. " << reading;
    EXPECT_GE(graceful_done_ms, static_cast<long long>(kShortLogoutMs))
        << "the graceful close does not complete before the logout timeout has elapsed. "
        << reading;
    EXPECT_GE(terminal_done_ms, static_cast<long long>(kShortLogoutMs))
        << "the terminal close does not complete before the logout timeout has elapsed. "
        << reading;
    EXPECT_TRUE(store->reached_by_a_cancellation)
        << "a cancellation reached the store's call. " << reading;
    EXPECT_EQ(logouts_sent, 0) << "the Logout is not on the wire. " << reading;
    ASSERT_EQ(retained.size(), kRetainedThrough) << reading;
    EXPECT_FALSE(retained[1].starts_with("35="))
        << "nothing is stored under the Logout's number. " << reading;
    // The cut Logout's store call was cancelled, so D-OUT-3 (rulings R-16 and R-19) takes back
    // its number.
    EXPECT_EQ(next_out(sess), 2U) << "the next outbound number is the Logout's own. " << reading;
    EXPECT_EQ(std::ranges::count(sess.fsm_visit_history(), fsm_state::Disconnected), 1)
        << "the state history holds one Disconnected entry. " << reading;
    EXPECT_EQ(result_of(cell.outer), "ok") << reading;
    EXPECT_EQ(result_of(cell.started), "ok") << reading;
}

// §3, NC-27, the two arms after the store call. The Logout's toAdmin starts the terminal
// close and posts, twice over, a handler that delivers a Logout from the peer: the first
// post is ahead of the store call's leading post and the second behind it, so the
// delivery runs when the Logout's store call has returned and before the closes
// complete. With no store there is no store call: the delivery then comes when the
// Logout has taken its number, which is the last thing the step does before it leaves.
void run_frame_after_the_cut_logouts_store_call(StoreKind store) {
    Fixture f{ExecKind::io_context, store};
    auto cfg = f.cfg();
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    std::shared_ptr<StoreCalls> store_calls;
    if (store != StoreKind::none) {
        const auto recording = std::make_shared<RecordingStoreFactory>(cfg.store_factory);
        store_calls = recording->calls;
        cfg.store_factory = recording;
    }
    // Declared before the session, so that it outlives the delivery.
    const auto peer_logout = peer_frame("5", 2, "");
    Session sess{f.engine, cfg};
    CloseCell cell{f, sess};
    // Assigned after open(), which binds the session's executor.
    asio::any_io_executor ex;
    SendOutcome fed;
    bool delivered = false;
    std::string at_the_arrival = "not delivered";
    seqnum_t out_at_the_arrival = 0;
    seqnum_t in_at_the_arrival = 0;
    bool store_call_returned_at_the_arrival = false;
    bool a_close_done_at_the_arrival = false;
    int on_logout_calls_at_the_arrival = 0;
    std::size_t wire_at_the_arrival = 0;
    std::size_t callbacks_at_the_arrival = 0;
    fixpp::core::steady_time_point clock_at_the_arrival{};
    int from_app_calls = 0;
    int from_admin_calls = 0;
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_from_app = [&] { ++from_app_calls; };
    f.app->on_from_admin = [&](std::string_view msg_type) {
        ++from_admin_calls;
        cell.note("fromAdmin 35=" + std::string(msg_type));
    };
    f.app->on_to_app = [&] { cell.callback("toApp"); };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (msg_type == "5" && !cell.inside.read) {
            cell.note("toAdmin(Logout)");
            asio::co_spawn(ex, sess.close(close_mode::terminal),
                           cell.completes(cell.started, "the callback's close"));
            cell.read_inside_callback();
            asio::post(ex, [&] {
                asio::post(ex, [&] {
                    delivered = true;
                    at_the_arrival = where_is(sess);
                    out_at_the_arrival = next_out(sess);
                    in_at_the_arrival = next_in(sess);
                    store_call_returned_at_the_arrival = store_calls && store_calls->returned(2);
                    a_close_done_at_the_arrival = cell.outer.done || cell.started.done;
                    on_logout_calls_at_the_arrival = cell.on_logout_calls;
                    wire_at_the_arrival = f.wire.size();
                    callbacks_at_the_arrival = cell.callbacks.size();
                    clock_at_the_arrival = f.clock->steady_now();
                    cell.note("the peer's Logout is delivered");
                    asio::co_spawn(ex,
                                   sess.on_inbound_frame(std::span<const std::byte>{peer_logout}),
                                   cell.completes(fed, "on_inbound_frame"));
                });
            });
            cell.note("toAdmin(Logout) returns");
            return;
        }
        cell.to_admin(msg_type);
    };
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ex = sess.executor().underlying();

    asio::co_spawn(ex, sess.close(close_mode::graceful),
                   cell.completes(cell.outer, "the graceful close"));
    const auto all_done = [&] { return cell.outer.done && cell.started.done && fed.done; };
    const bool completed_without_the_clock = fixpp::test_support::pump_until(
        f.ioc, all_done, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::frame_after_the_store_call");
    const bool clock_advanced_after_the_arrival =
        delivered && f.clock->steady_now() != clock_at_the_arrival;
    if (!completed_without_the_clock) {
        // A step in a wait that only the session's clock ends: the run is made to end.
        f.clock->advance(std::chrono::milliseconds{kLogoutWaitMs} + std::chrono::milliseconds{1});
        if (!fixpp::test_support::pump_until(f.ioc, all_done, kClosePumpBound,
                                             fixpp::test_support::kPumpSlice,
                                             "CallbackSend::frame_after_the_store_call_clock")) {
            f.keep.reset();
            fixpp::test_support::cancel_and_drain_or_report(
                f.ioc, *f.clock, "CallbackSend::frame_after_the_store_call");
        }
    }
    std::vector<std::string> wire_after_the_arrival;
    for (std::size_t i = wire_at_the_arrival; delivered && i < f.wire.size(); ++i) {
        wire_after_the_arrival.push_back(brief(f.wire[i]));
    }
    std::vector<std::string> callbacks_after_the_arrival;
    for (std::size_t i = callbacks_at_the_arrival; delivered && i < cell.callbacks.size(); ++i) {
        callbacks_after_the_arrival.push_back(cell.callbacks[i]);
    }
    std::vector<std::string> retained_full;
    const std::vector<std::string> retained = retained_frames(f, sess, retained_full);
    const std::optional<seqnum_t> store_out = store_next(f, sess, direction_t::outbound);
    const std::string reading =
        std::string("a frame after the cut Logout's store call; store ") +
        (store == StoreKind::none ? "none" : "MemoryStore") +
        "; at the arrival: " + at_the_arrival + ", next_out " + std::to_string(out_at_the_arrival) +
        ", next_in " + std::to_string(in_at_the_arrival) + ", the Logout's store call " +
        (store_calls ? (store_call_returned_at_the_arrival ? "returned" : "NOT returned")
                     : "not made: no store") +
        ", a close " + (a_close_done_at_the_arrival ? "COMPLETED" : "not completed") +
        ", onLogout calls " + std::to_string(on_logout_calls_at_the_arrival) +
        "; onLogout ran with next outbound number " + literal(cell.next_out_at_on_logout) +
        "; after the arrival: fromApp calls " + std::to_string(from_app_calls) +
        ", fromAdmin calls " + std::to_string(from_admin_calls) +
        ", toAdmin and toApp = " + literal(callbacks_after_the_arrival) +
        ", transmitted = " + literal(wire_after_the_arrival) + ", the mock clock " +
        (clock_advanced_after_the_arrival ? "ADVANCED" : "not advanced") +
        "; on_inbound_frame: " + result_of(fed) + "; .order = " + literal(cell.order) +
        "; .retained = " + literal(retained) + "; next_out " + std::to_string(next_out(sess)) +
        ", next_in " + std::to_string(next_in(sess)) + ", store next out " + literal(store_out) +
        "; the graceful close: " + result_of(cell.outer) +
        "; the terminal close: " + result_of(cell.started) + "; completed without the clock " +
        (completed_without_the_clock ? "yes" : "NO") + "; at the end: " + where_is(sess) + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal),
                    "CallbackSend::frame_after_the_store_call_teardown");
    }

    // The path.
    ASSERT_TRUE(cell.inside.read) << "PATH NOT DRIVEN: toAdmin did not start its close. "
                                  << reading;
    ASSERT_TRUE(delivered) << "PATH NOT DRIVEN: no frame was delivered. " << reading;
    if (store_calls) {
        ASSERT_TRUE(store_call_returned_at_the_arrival)
            << "PATH NOT DRIVEN: the Logout's store call had not returned at the arrival. "
            << reading;
    } else {
        ASSERT_EQ(out_at_the_arrival, 3U)
            << "PATH NOT DRIVEN: the Logout had not taken its number at the arrival. " << reading;
    }
    ASSERT_FALSE(a_close_done_at_the_arrival)
        << "PATH NOT DRIVEN: a close had completed before the arrival. " << reading;

    // What every arm of NC-27 asserts.
    EXPECT_TRUE(at_the_arrival.starts_with("Disconnected"))
        << "the session is Disconnected when the arrival comes. " << reading;
    EXPECT_EQ(on_logout_calls_at_the_arrival, 1) << "onLogout has run. " << reading;
    EXPECT_EQ(cell.next_out_at_on_logout, std::optional<seqnum_t>{2})
        << "onLogout ran with the next outbound number the Logout's own. " << reading;
    EXPECT_EQ(from_app_calls, 0) << "no fromApp follows the arrival. " << reading;
    EXPECT_EQ(from_admin_calls, 0) << "no fromAdmin follows the arrival. " << reading;
    EXPECT_TRUE(callbacks_after_the_arrival.empty())
        << "no toAdmin and no toApp follows the arrival. " << reading;
    EXPECT_EQ(next_out(sess), out_at_the_arrival)
        << "the next outbound number does not move at the arrival. " << reading;
    EXPECT_EQ(next_in(sess), in_at_the_arrival)
        << "the next inbound number does not move at the arrival. " << reading;
    EXPECT_TRUE(wire_after_the_arrival.empty()) << "nothing is transmitted. " << reading;
    EXPECT_EQ(result_of(cell.outer), "ok") << reading;
    EXPECT_EQ(result_of(cell.started), "ok") << reading;
    EXPECT_TRUE(completed_without_the_clock)
        << "both closes complete within the pump's bound. " << reading;
    EXPECT_FALSE(clock_advanced_after_the_arrival)
        << "the mock clock is not advanced after the arrival. " << reading;
    if (store != StoreKind::none) {
        ASSERT_EQ(retained.size(), kRetainedThrough) << reading;
        EXPECT_EQ(retained[1], "35=5 34=2")
            << "the Logout is retained under its number. " << reading;
        EXPECT_FALSE(retained[2].starts_with("35="))
            << "nothing is stored above the Logout. " << reading;
        EXPECT_EQ(store_out, std::optional<seqnum_t>{3})
            << "the store's next outbound number is the Logout's plus one. " << reading;
    }
}

}  // namespace

TEST(CallbackSend, CutLogoutOnAStoreThatHolds_ReportsTheCancellation_LiveWrite) {
    run_cut_logout_on_a_store_that_holds(
        SteppedStoreState::Kind::holds_then_reports_the_cancellation);
}

TEST(CallbackSend, CutLogoutOnAStoreThatHolds_LosesTheCancellation_LiveWrite) {
    run_cut_logout_on_a_store_that_holds(
        SteppedStoreState::Kind::holds_then_loses_the_cancellation);
}

TEST(CallbackSend, FrameAfterTheCutLogoutsStoreCall) {
    run_frame_after_the_cut_logouts_store_call(StoreKind::memory);
}

TEST(CallbackSend, FrameAfterTheCutLogoutsStoreCall_NoStore) {
    run_frame_after_the_cut_logouts_store_call(StoreKind::none);
}

namespace {

enum class Arrival { peer_logout, app_message, test_request, send, liveness_wake };

const char* arrival_name(Arrival what) {
    switch (what) {
        case Arrival::peer_logout:
            return "a Logout from the peer";
        case Arrival::app_message:
            return "an application message from the peer";
        case Arrival::test_request:
            return "a TestRequest from the peer";
        case Arrival::send:
            return "a Session::send from another coroutine";
        case Arrival::liveness_wake:
            return "a wake of the liveness loop";
    }
    return "?";
}

// §3, NC-27, the twelve arms in the hold of the Logout's own store call. The Logout's
// toAdmin starts the terminal close and arms the hold, so the call that is held is the
// Logout's. The cell waits until the call is held, reads the session, starts the
// arrival, lets the session's executor run a bounded number of handlers, reads again,
// releases the hold and pumps to the end. The session was written Disconnected when the
// cut was decided, so the arrival meets a session that is not Active. With
// reset_on_logout set, a peer Logout arriving then meets Disconnected and reaches no
// receipt arm, so no reset is made (104, contract RR-1, RT-1).
void run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By by, Arrival what,
                                                          bool reset_on_logout = false) {
    Fixture f{ExecKind::io_context,
              by == StoreCallHold::By::holding_double ? StoreKind::none : StoreKind::file};
    if (what == Arrival::liveness_wake) f.heartbeat_interval = kLifecycleHeartbeat;
    f.reset_on_logout = reset_on_logout;
    StoreCallHold hold{by, f};
    auto cfg = f.cfg();
    hold.install(f, cfg);
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    const auto clock = std::make_shared<SleepCountingClock>(f.clock, kLifecycleHeartbeat);
    cfg.clock_override = clock;
    // Declared before the session, so that they outlive every coroutine over it.
    const auto peer_logout = peer_frame("5", 2, "");
    const auto peer_order = peer_order_2();
    const auto peer_test_request = peer_frame("1", 2, "112=ARRIVAL-TR\x01");
    const auto payload = bytes_of(kPayloadOne);
    Session sess{f.engine, cfg};
    CloseCell cell{f, sess};
    // Assigned after open(), which binds the session's executor.
    asio::any_io_executor ex;
    int from_app_calls = 0;
    int from_admin_calls = 0;
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_from_app = [&] {
        ++from_app_calls;
        cell.note("fromApp");
    };
    f.app->on_from_admin = [&](std::string_view msg_type) {
        ++from_admin_calls;
        cell.note("fromAdmin 35=" + std::string(msg_type));
    };
    f.app->on_to_app = [&] { cell.callback("toApp"); };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (msg_type == "5" && !cell.inside.read) {
            cell.note("toAdmin(Logout)");
            asio::co_spawn(ex, sess.close(close_mode::terminal),
                           cell.completes(cell.started, "the callback's close"));
            cell.read_inside_callback();
            // The close's flush has been through the file executor by now, so the call
            // that is held is the Logout's.
            hold.arm();
            cell.note("toAdmin(Logout) returns");
            return;
        }
        cell.to_admin(msg_type);
    };
    // The liveness arm's loop runs on the session's executor.
    const bool opened = what == Arrival::liveness_wake ? f.open_to_active_on_session_executor(sess)
                                                       : f.open_to_active(sess);
    ASSERT_TRUE(opened) << "setup: session did not reach Active";
    ex = sess.executor().underlying();

    asio::co_spawn(ex, sess.close(close_mode::graceful),
                   cell.completes(cell.outer, "the graceful close"));
    const bool store_held = fixpp::test_support::pump_until(
        f.ioc, [&] { return hold.holding(); }, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::arrival_store_held");
    // A bounded number of handlers: the double's store completes behind its hook, and a
    // close that has joined posts itself again.
    (void)run_handlers(f.ioc, 64);

    // The start of the hold.
    const std::string at_the_hold = where_is(sess);
    const seqnum_t out_at_the_hold = next_out(sess);
    const seqnum_t in_at_the_hold = next_in(sess);
    const std::size_t wire_at_the_hold = f.wire.size();
    const std::size_t callbacks_at_the_hold = cell.callbacks.size();
    const int from_admin_at_the_hold = from_admin_calls;
    const int from_app_at_the_hold = from_app_calls;
    const int on_logout_calls_at_the_hold = cell.on_logout_calls;
    const bool a_close_done_at_the_hold = cell.outer.done || cell.started.done;
    const std::size_t interval_sleeps_at_the_hold = clock->counts().interval_in_flight;

    // The arrival.
    SendOutcome op;
    cell.note(std::string("in the hold: ") + arrival_name(what));
    switch (what) {
        case Arrival::peer_logout:
            asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{peer_logout}),
                           cell.completes(op, "on_inbound_frame"));
            break;
        case Arrival::app_message:
            asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{peer_order}),
                           cell.completes(op, "on_inbound_frame"));
            break;
        case Arrival::test_request:
            asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{peer_test_request}),
                           cell.completes(op, "on_inbound_frame"));
            break;
        case Arrival::send:
            asio::co_spawn(ex, sess.send(std::span<const std::byte>{payload}),
                           cell.completes(op, "the send"));
            break;
        case Arrival::liveness_wake:
            // Just past one heartbeat interval: the loop's sleep ends.
            f.clock->advance(kLifecycleHeartbeat + std::chrono::milliseconds{1});
            op.done = true;
            break;
    }
    const fixpp::core::steady_time_point clock_after_the_arrival = f.clock->steady_now();
    const std::size_t turns = run_handlers(f.ioc, 2 * kSnapshotTurns);

    // In the hold, after the arrival.
    const bool op_done_in_the_hold = op.done;
    const std::string op_result_in_the_hold = result_of(op);
    const std::string in_the_hold = where_is(sess);
    const seqnum_t out_in_the_hold = next_out(sess);
    const seqnum_t in_in_the_hold = next_in(sess);
    const std::size_t wire_in_the_hold = f.wire.size() - wire_at_the_hold;
    const bool a_close_done_in_the_hold = cell.outer.done || cell.started.done;
    const std::size_t interval_sleeps_in_the_hold = clock->counts().interval_in_flight;
    const bool ran_out_in_the_hold = hold.ran_out();

    hold.release();
    const auto all_done = [&] { return cell.outer.done && cell.started.done && op.done; };
    const bool completed_without_more_clock = fixpp::test_support::pump_until(
        f.ioc, all_done, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::arrival_in_the_hold");
    const bool clock_advanced_after_the_arrival = f.clock->steady_now() != clock_after_the_arrival;
    if (!completed_without_more_clock) {
        // A step in a wait that only the session's clock ends: the run is made to end.
        f.clock->advance(std::chrono::milliseconds{kLogoutWaitMs} + std::chrono::milliseconds{1});
        if (!fixpp::test_support::pump_until(f.ioc, all_done, kClosePumpBound,
                                             fixpp::test_support::kPumpSlice,
                                             "CallbackSend::arrival_in_the_hold_after_the_clock")) {
            f.keep.reset();
            fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                            "CallbackSend::arrival_in_the_hold");
        }
    }

    const std::string at_the_end = where_is(sess);
    const seqnum_t out_at_the_end = next_out(sess);
    const seqnum_t in_at_the_end = next_in(sess);
    std::vector<std::string> retained_full;
    const std::vector<std::string> retained = retained_frames(f, sess, retained_full);
    const std::optional<seqnum_t> store_out = store_next(f, sess, direction_t::outbound);
    const std::optional<seqnum_t> store_in = store_next(f, sess, direction_t::inbound);
    std::vector<std::string> wire_after_the_hold;
    for (std::size_t i = wire_at_the_hold; i < f.wire.size(); ++i) {
        wire_after_the_hold.push_back(brief(f.wire[i]));
    }
    std::vector<std::string> callbacks_after_the_hold;
    for (std::size_t i = callbacks_at_the_hold; i < cell.callbacks.size(); ++i) {
        callbacks_after_the_hold.push_back(cell.callbacks[i]);
    }
    const std::string reading =
        std::string("an arrival in the hold of the cut Logout's own store call: ") +
        arrival_name(what) + "; store " + hold.name() + "; reset_on_logout " +
        (reset_on_logout ? "set" : "not set") +
        "; the store call was held: " + (store_held ? "yes" : "NO") +
        "; the double's hold ran out its bound: " + (ran_out_in_the_hold ? "YES" : "no") +
        "; onLogout ran with next outbound number " + literal(cell.next_out_at_on_logout) +
        "; at the start of the hold: " + at_the_hold + ", onLogout calls " +
        std::to_string(on_logout_calls_at_the_hold) + ", next_out " +
        std::to_string(out_at_the_hold) + ", next_in " + std::to_string(in_at_the_hold) +
        ", a close completed " + (a_close_done_at_the_hold ? "YES" : "no") +
        ", sleeps of the heartbeat interval in flight " +
        std::to_string(interval_sleeps_at_the_hold) + "; in the hold after the arrival (" +
        std::to_string(turns) + " handler(s)): " + in_the_hold + ", the arrival's operation " +
        (op_done_in_the_hold ? "returned " + op_result_in_the_hold : "not returned") +
        ", next_out " + std::to_string(out_in_the_hold) + ", next_in " +
        std::to_string(in_in_the_hold) + ", frames transmitted " +
        std::to_string(wire_in_the_hold) + ", a close completed " +
        (a_close_done_in_the_hold ? "YES" : "no") +
        ", sleeps of the heartbeat interval in flight " +
        std::to_string(interval_sleeps_in_the_hold) + "; after the release: completed " +
        (completed_without_more_clock ? "yes" : "NO") + ", the mock clock " +
        (clock_advanced_after_the_arrival ? "ADVANCED after the arrival"
                                          : "not advanced after the arrival") +
        "; the arrival's operation: " + result_of(op) + "; since the hold began: fromApp calls " +
        std::to_string(from_app_calls - from_app_at_the_hold) + ", fromAdmin calls " +
        std::to_string(from_admin_calls - from_admin_at_the_hold) +
        ", toAdmin and toApp = " + literal(callbacks_after_the_hold) +
        ", transmitted = " + literal(wire_after_the_hold) + "; .order = " + literal(cell.order) +
        "; .retained = " + literal(retained) + "; next_out " + std::to_string(out_at_the_end) +
        ", next_in " + std::to_string(in_at_the_end) + ", store next out " + literal(store_out) +
        ", store next in " + literal(store_in) + "; the graceful close: " + result_of(cell.outer) +
        "; the terminal close: " + result_of(cell.started) + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + "; at the end: " + at_the_end + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal), "CallbackSend::arrival_teardown");
    }
    EXPECT_TRUE(fixpp::test_support::pump_until(
        f.ioc, [&] { return clock->counts().interval_in_flight == 0; }, std::chrono::seconds{5},
        fixpp::test_support::kPumpSlice, "CallbackSend::arrival_sleeps_ended"))
        << "a sleep of the heartbeat interval was still in flight after the session closed. "
        << reading;

    // The path.
    ASSERT_TRUE(cell.inside.read) << "PATH NOT DRIVEN: toAdmin did not start its close. "
                                  << reading;
    ASSERT_TRUE(store_held) << "PATH NOT DRIVEN: the Logout's store call was not held. " << reading;
    ASSERT_FALSE(ran_out_in_the_hold)
        << "PATH NOT DRIVEN: the store double gave its hold up before the release. " << reading;
    ASSERT_FALSE(a_close_done_at_the_hold)
        << "PATH NOT DRIVEN: a close had completed before the arrival. " << reading;
    ASSERT_EQ(out_at_the_hold, 3U)
        << "PATH NOT DRIVEN: the Logout had not taken its number at the start of the hold. "
        << reading;
    if (what == Arrival::liveness_wake) {
        ASSERT_GE(interval_sleeps_at_the_hold, 1U)
            << "PATH NOT DRIVEN: the liveness loop was not asleep at the start of the hold. "
            << reading;
    }

    // What every arm of NC-27 asserts.
    EXPECT_TRUE(at_the_hold.starts_with("Disconnected"))
        << "the session is Disconnected when the arrival comes. " << reading;
    EXPECT_EQ(on_logout_calls_at_the_hold, 1) << "onLogout has run. " << reading;
    EXPECT_EQ(cell.next_out_at_on_logout, std::optional<seqnum_t>{2})
        << "onLogout ran with the next outbound number the Logout's own. " << reading;
    EXPECT_EQ(from_app_calls - from_app_at_the_hold, 0)
        << "no fromApp follows the arrival. " << reading;
    EXPECT_EQ(from_admin_calls - from_admin_at_the_hold, 0)
        << "no fromAdmin follows the arrival. " << reading;
    EXPECT_TRUE(callbacks_after_the_hold.empty())
        << "no toAdmin and no toApp follows the arrival. " << reading;
    EXPECT_EQ(out_in_the_hold, out_at_the_hold)
        << "the next outbound number does not move at the arrival. " << reading;
    EXPECT_EQ(in_in_the_hold, in_at_the_hold)
        << "the next inbound number does not move at the arrival. " << reading;
    EXPECT_EQ(out_at_the_end, out_at_the_hold)
        << "no outbound number is taken after the arrival. " << reading;
    EXPECT_EQ(in_at_the_end, in_at_the_hold)
        << "no inbound number is consumed after the arrival. " << reading;
    EXPECT_EQ(wire_in_the_hold, 0U) << "nothing is transmitted in the hold. " << reading;
    EXPECT_TRUE(wire_after_the_hold.empty()) << "nothing is transmitted. " << reading;
    EXPECT_EQ(result_of(cell.outer), "ok") << reading;
    EXPECT_EQ(result_of(cell.started), "ok") << reading;
    EXPECT_FALSE(clock_advanced_after_the_arrival)
        << "the mock clock is not advanced after the arrival. " << reading;
    ASSERT_EQ(retained.size(), kRetainedThrough) << reading;
    EXPECT_EQ(retained[1], "35=5 34=2") << "the Logout is retained under its number. " << reading;
    EXPECT_FALSE(retained[2].starts_with("35="))
        << "nothing is stored above the Logout. " << reading;
    EXPECT_EQ(store_out, std::optional<seqnum_t>{3})
        << "the store's next outbound number is the Logout's plus one"
        << (reset_on_logout ? ": the reset did not fire. " : ". ") << reading;

    // The hold arms.
    EXPECT_FALSE(a_close_done_in_the_hold)
        << "neither close completes while the Logout's store call is held. " << reading;
    EXPECT_TRUE(completed_without_more_clock)
        << "both closes complete within the pump's bound once the store call is released. "
        << reading;
    switch (what) {
        case Arrival::peer_logout:
        case Arrival::app_message:
        case Arrival::test_request:
            EXPECT_TRUE(op_done_in_the_hold)
                << "the inbound delivery returns in the hold. " << reading;
            EXPECT_EQ(result_of(op), "ok") << reading;
            break;
        case Arrival::send:
            EXPECT_TRUE(op_done_in_the_hold) << "the send returns in the hold. " << reading;
            EXPECT_EQ(op_result_in_the_hold, "session_invalid_state_for_send")
                << "the send is refused. " << reading;
            break;
        case Arrival::liveness_wake:
            EXPECT_EQ(interval_sleeps_in_the_hold, 0U)
                << "after its wake the liveness loop has no sleep in flight. " << reading;
            break;
    }
    EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;
    EXPECT_EQ(at_the_end, "Disconnected closed_drained") << reading;
}

}  // namespace

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_PeerLogout_FileStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::file_store_order_kept,
                                                         Arrival::peer_logout);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_PeerLogout_ResetOnLogout_FileStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::file_store_order_kept,
                                                         Arrival::peer_logout,
                                                         /*reset_on_logout=*/true);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_PeerLogout_HoldingStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::holding_double,
                                                         Arrival::peer_logout);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_PeerLogout_ResetOnLogout_HoldingStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::holding_double,
                                                         Arrival::peer_logout,
                                                         /*reset_on_logout=*/true);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_AppMessage_FileStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::file_store_order_kept,
                                                         Arrival::app_message);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_AppMessage_HoldingStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::holding_double,
                                                         Arrival::app_message);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_TestRequest_FileStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::file_store_order_kept,
                                                         Arrival::test_request);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_TestRequest_HoldingStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::holding_double,
                                                         Arrival::test_request);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_Send_FileStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::file_store_order_kept,
                                                         Arrival::send);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_Send_HoldingStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::holding_double,
                                                         Arrival::send);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_LivenessWake_FileStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::file_store_order_kept,
                                                         Arrival::liveness_wake);
}

TEST(CallbackSend, ArrivalWhileTheCutLogoutIsStored_LivenessWake_HoldingStore) {
    run_arrival_while_the_cut_logouts_store_call_is_held(StoreCallHold::By::holding_double,
                                                         Arrival::liveness_wake);
}

namespace {

enum class LogoutRoute { cut, not_cut };

// §3, NC-29: the Logout's own write job still in the file executor past a short
// logout_disconnect_timeout_ms, on a file executor that keeps the order of its jobs (the
// gate's second mode, on the fixture's pool of one thread). Inside the Logout's toAdmin
// the cell's job takes the pool's thread, so the write's job, and after it the job of
// any cancellation, wait behind it in that order. On the cut route the toAdmin also
// starts the terminal close; on the other the graceful close runs alone, a route §2.6
// does not change. The logout timeout does not bound a close here: a pin of that
// limitation.
void run_logouts_write_held_past_the_logout_timeout(LogoutRoute route) {
    const bool cut = route == LogoutRoute::cut;
    Fixture f{ExecKind::io_context, StoreKind::file};
    const auto gate =
        std::make_shared<FileGate>(f.file_pool, FileGate::Mode::holds_the_pools_thread);
    // After `f`, so that they run before the fixture joins its pool.
    const FileGate::ReleaseOnExit release_on_exit{gate};
    struct RemoveTheProbeOnExit {
        RemoveTheProbeOnExit() = default;
        RemoveTheProbeOnExit(const RemoveTheProbeOnExit&) = delete;
        RemoveTheProbeOnExit& operator=(const RemoveTheProbeOnExit&) = delete;
        ~RemoveTheProbeOnExit() { FileStoreSeams::remove(); }
    } const remove_the_probe_on_exit;
    auto cfg = f.cfg();
    {
        FileStore::Config fc;
        fc.directory = f.file_dir;
        fc.max_frame_bytes = 4096;
        fc.file_io_executor = GatedFileExecutor{.inner = f.file_pool.get_executor(), .gate = gate};
        cfg.store_factory = std::make_shared<FileStoreFactory>(fc);
    }
    cfg.logout_disconnect_timeout_ms = kShortLogoutMs;
    Session sess{f.engine, cfg};
    CloseCell cell{f, sess};
    // Assigned after open(), which binds the session's executor.
    asio::any_io_executor ex;
    // The gate's log is the cell's one sequence: the executor's jobs, the write's body,
    // the callbacks and the closes, each with its real time.
    EventLog& log = *gate->log;
    long long graceful_done_ms = -1;
    long long terminal_done_ms = -1;
    f.on_transmit = [&](const std::string& frame) {
        log.note("transmit " + brief(frame));
        cell.transmitted(frame);
    };
    f.app->on_lifecycle = [&](const char* name) {
        if (std::string_view{name} == "onLogout") log.note("onLogout");
        cell.lifecycle_callback(name);
    };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (msg_type == "5" && !cell.inside.read) {
            cell.note("toAdmin(Logout)");
            log.note("toAdmin(Logout)");
            if (cut) {
                asio::co_spawn(ex, sess.close(close_mode::terminal),
                               [&](std::exception_ptr ep, expected_t<void> r) {
                                   terminal_done_ms = log.note("the terminal close completes");
                                   cell.completes(cell.started, "the callback's close")(
                                       ep, std::move(r));
                               });
            }
            cell.read_inside_callback();
            // The close's flush has been through the pool. From here on the store's
            // seams count this Logout's store call alone, and the gate numbers the
            // executor's jobs.
            FileStoreSeams::reset_bodies();
            FileStoreSeams::install(&log);
            gate->arm();
            cell.note("toAdmin(Logout) returns");
            return;
        }
        cell.to_admin(msg_type);
    };
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ex = sess.executor().underlying();
    const std::size_t wire_after_the_logon = f.wire.size();

    const fixpp::core::steady_time_point clock_before = f.clock->steady_now();
    log.start();
    asio::co_spawn(ex, sess.close(close_mode::graceful),
                   [&](std::exception_ptr ep, expected_t<void> r) {
                       graceful_done_ms = log.note("the graceful close completes");
                       cell.completes(cell.outer, "the graceful close")(ep, std::move(r));
                   });
    const bool write_job_held = fixpp::test_support::pump_until(
        f.ioc, [&] { return gate->acted(); }, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::logouts_write_held");
    (void)run_handlers(f.ioc, 64);
    const seqnum_t out_at_the_hold = next_out(sess);
    const bool a_close_done_at_the_hold = cell.outer.done || cell.started.done;

    // Real time: the grace timer of close() expires with the pool's thread still held.
    (void)fixpp::test_support::pump_until(
        f.ioc, [&] { return log.ms() >= kHoldPastTheTimeoutMs; },
        std::chrono::milliseconds{2 * kHoldPastTheTimeoutMs}, fixpp::test_support::kPumpSlice,
        "CallbackSend::logouts_write_held_past_the_timeout");
    const int bodies_past_the_timeout = FileStoreSeams::bodies_begun();
    const bool a_close_done_past_the_timeout = cell.outer.done || cell.started.done;
    const std::string where_past_the_timeout = where_is(sess);
    const int on_logout_calls_past_the_timeout = cell.on_logout_calls;
    const std::size_t transmitted_past_the_timeout = f.wire.size() - wire_after_the_logon;
    const bool clock_stood_past_the_timeout = f.clock->steady_now() == clock_before;

    const long long let_go_ms = log.note("the cell lets the pool's thread go");
    gate->release();
    const auto all_done = [&] { return cell.outer.done && (!cut || cell.started.done); };
    const bool completed_without_the_clock = fixpp::test_support::pump_until(
        f.ioc, all_done, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::logouts_write_held_after");
    const bool clock_advanced = f.clock->steady_now() != clock_before;
    if (!completed_without_the_clock) {
        // A step in a wait that only the session's clock ends: the run is made to end.
        f.clock->advance(std::chrono::milliseconds{kLogoutWaitMs} + std::chrono::milliseconds{1});
        if (!fixpp::test_support::pump_until(f.ioc, all_done, kClosePumpBound,
                                             fixpp::test_support::kPumpSlice,
                                             "CallbackSend::logouts_write_held_after_the_clock")) {
            f.keep.reset();
            fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                            "CallbackSend::logouts_write_held");
        }
    }
    // Every job handed to the executor has ended before the seams are read.
    (void)fixpp::test_support::pump_until(
        f.ioc, [&] { return gate->ended.load() >= gate->handed.load(); }, std::chrono::seconds{2},
        fixpp::test_support::kPumpSlice, "CallbackSend::logouts_write_held_jobs_ended");

    const int bodies_at_the_end = FileStoreSeams::bodies_begun();
    FileStoreSeams::remove();
    const std::vector<std::string> sequence = log.events();
    std::vector<std::string> retained_full;
    const std::vector<std::string> retained = retained_frames(f, sess, retained_full);
    const std::optional<seqnum_t> store_out = store_next(f, sess, direction_t::outbound);
    std::vector<std::string> wire;
    for (std::size_t i = wire_after_the_logon; i < f.wire.size(); ++i) {
        wire.push_back(brief(f.wire[i]));
    }
    const auto logouts_sent =
        std::ranges::count_if(wire, [](const std::string& w) { return w.starts_with("35=5"); });
    const auto at = [&](std::string_view what) {
        const auto it = std::ranges::find_if(
            sequence, [&](const std::string& e) { return e.starts_with(what); });
        return static_cast<std::size_t>(it - sequence.begin());
    };
    const std::string reading =
        std::string("the Logout's own write job held past the logout timeout; route ") +
        (cut ? "cut" : "not cut") + "; logout_disconnect_timeout_ms " +
        std::to_string(kShortLogoutMs) +
        "; the write's job was held: " + (write_job_held ? "yes" : "NO") + ", jobs handed " +
        std::to_string(gate->handed.load()) + "; at the hold: next_out " +
        std::to_string(out_at_the_hold) + ", a close " +
        (a_close_done_at_the_hold ? "COMPLETED" : "not completed") +
        "; past the timeout, the thread still held: " + where_past_the_timeout + ", a close " +
        (a_close_done_past_the_timeout ? "COMPLETED" : "not completed") + ", onLogout calls " +
        std::to_string(on_logout_calls_past_the_timeout) + ", frames transmitted " +
        std::to_string(transmitted_past_the_timeout) + ", write bodies begun " +
        std::to_string(bodies_past_the_timeout) + ", the mock clock " +
        (clock_stood_past_the_timeout ? "not advanced" : "ADVANCED") +
        "; the thread was let go at " + std::to_string(let_go_ms) +
        " ms; after it: completed without the clock " +
        (completed_without_the_clock ? "yes" : "NO") + ", the mock clock " +
        (clock_advanced ? "ADVANCED by then" : "not advanced by then") +
        "; the graceful close: " + result_of(cell.outer) + " at " +
        std::to_string(graceful_done_ms) +
        " ms; the terminal close: " + (cut ? result_of(cell.started) : std::string("not started")) +
        " at " + std::to_string(terminal_done_ms) + " ms; write bodies begun " +
        std::to_string(bodies_at_the_end) + "; store next out " + literal(store_out) +
        ", .retained = " + literal(retained) + "; next_out " + std::to_string(next_out(sess)) +
        "; the wire after the Logon exchange = " + literal(wire) + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + "; at the end: " + where_is(sess) +
        "; sequence = " + literal(sequence) + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal), "CallbackSend::logouts_write_held_teardown");
    }

    // The path.
    ASSERT_TRUE(cell.inside.read) << "PATH NOT DRIVEN: the Logout's toAdmin did not run. "
                                  << reading;
    ASSERT_TRUE(write_job_held)
        << "PATH NOT DRIVEN: the cell's job did not hold the pool's thread with the Logout's "
           "write job handed to the executor. "
        << reading;
    ASSERT_EQ(out_at_the_hold, 3U)
        << "PATH NOT DRIVEN: the Logout had not taken its number at the hold. " << reading;
    ASSERT_EQ(bodies_past_the_timeout, 0)
        << "PATH NOT DRIVEN: the write's body had begun while the thread was held. " << reading;
    ASSERT_GE(let_go_ms, kHoldPastTheTimeoutMs)
        << "PATH NOT DRIVEN: the thread was let go before three timeouts had elapsed. " << reading;

    // With the thread still held well past the expiry.
    EXPECT_TRUE(clock_stood_past_the_timeout) << "the mock clock stands. " << reading;
    EXPECT_FALSE(a_close_done_past_the_timeout)
        << "no close has completed while the write's job waits in the file executor. " << reading;
    if (cut) {
        EXPECT_TRUE(where_past_the_timeout.starts_with("Disconnected"))
            << "the session is Disconnected. " << reading;
        EXPECT_EQ(on_logout_calls_past_the_timeout, 1)
            << "onLogout ran when the cut was decided. " << reading;
        EXPECT_EQ(transmitted_past_the_timeout, 0U) << "nothing is on the wire. " << reading;
    }

    // After the thread is let go.
    EXPECT_TRUE(completed_without_the_clock)
        << "each close completes once the file executor has run the write's job. " << reading;
    EXPECT_FALSE(clock_advanced) << "the mock clock is not advanced. " << reading;
    EXPECT_EQ(result_of(cell.outer), "ok") << reading;
    if (cut) {
        EXPECT_EQ(result_of(cell.started), "ok") << reading;
    }
    EXPECT_EQ(bodies_at_the_end, 1) << "the write's body ran once. " << reading;
    // D-598-2 (fixpp#598) removed the store's operation_aborted handler these cells counted, so no
    // catch exists to fire.
    ASSERT_EQ(retained.size(), kRetainedThrough) << reading;
    EXPECT_EQ(retained[1], "35=5 34=2") << "the Logout reads back under its number. " << reading;
    EXPECT_EQ(store_out, std::optional<seqnum_t>{3})
        << "the store's next outbound number is the Logout's plus one. " << reading;
    EXPECT_EQ(next_out(sess), 3U) << "the session's next outbound number is the Logout's plus one. "
                                  << reading;
    if (cut) {
        EXPECT_EQ(logouts_sent, 0) << "nothing is on the wire. " << reading;
    } else {
        EXPECT_EQ(logouts_sent, 1) << "the Logout is transmitted once. " << reading;
        // The latest point noted before the store call's completion is handed back is the
        // exit probe's: the write's syscalls have returned there, on the pool thread, and
        // the completion is posted after it, so it comes before the transmit causally. The
        // gate's "job 1 ends" is noted after the job has posted that completion, so its
        // order against the transmit is not fixed. The first offload to return after job 1
        // begins is job 1's: the pool has one thread. That the frame is durable is shown by
        // the readback above ("the Logout reads back under its number").
        EXPECT_LT(at("job 1 begins"), at("an offloaded body returns"))
            << "the first offloaded body to return is the Logout's write job's. " << reading;
        EXPECT_LT(at("an offloaded body returns"), at("transmit 35=5 34=2"))
            << "the Logout is transmitted after its write's syscalls have returned. " << reading;
    }
}

// §3, NC-30: a Session::send that has its number and is suspended in its own store call
// when the cut is decided. The hold is armed by the test body before the send, so the
// call that is held is the send's; then the graceful close starts, and its Logout's
// toAdmin starts the terminal close. The state write of the cut does not reach a send
// that is already past its test of the state: a pin of that.
// On a FileStore the hold is the gate's third mode. The send is spawned with a handler
// that has no cancellation slot, so no cancellation reaches the kept job's coroutine;
// the check is the retrieval of the send's frame.
void run_send_in_its_store_call_when_the_logout_is_cut(StoreCallHold::By by) {
    const bool file_store = by != StoreCallHold::By::holding_double;
    Fixture f{ExecKind::io_context, file_store ? StoreKind::file : StoreKind::none};
    StoreCallHold hold{by, f};
    auto cfg = f.cfg();
    hold.install(f, cfg);
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    // Declared before the session, so that it outlives the send.
    const auto payload = bytes_of(kPayloadOne);
    Session sess{f.engine, cfg};
    CloseCell cell{f, sess};
    // Assigned after open(), which binds the session's executor.
    asio::any_io_executor ex;
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_to_app = [&] { cell.callback("toApp"); };
    f.app->on_lifecycle = [&](const char* name) { cell.lifecycle_callback(name); };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (msg_type == "5" && !cell.inside.read) {
            cell.note("toAdmin(Logout)");
            asio::co_spawn(ex, sess.close(close_mode::terminal),
                           cell.completes(cell.started, "the callback's close"));
            cell.read_inside_callback();
            cell.note("toAdmin(Logout) returns");
            return;
        }
        cell.to_admin(msg_type);
    };
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ex = sess.executor().underlying();

    const fixpp::core::steady_time_point clock_before = f.clock->steady_now();
    hold.arm();
    SendOutcome sent;
    asio::co_spawn(ex, sess.send(std::span<const std::byte>{payload}),
                   cell.completes(sent, "the send"));
    const bool send_held = fixpp::test_support::pump_until(
        f.ioc, [&] { return hold.holding(); }, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::send_in_its_store_call_held");
    (void)run_handlers(f.ioc, 64);
    const seqnum_t out_with_the_send_held = next_out(sess);
    const bool send_done_before_the_close = sent.done;
    const std::size_t wire_at_the_hold = f.wire.size();

    asio::co_spawn(ex, sess.close(close_mode::graceful),
                   cell.completes(cell.outer, "the graceful close"));
    const bool close_started = fixpp::test_support::pump_until(
        f.ioc, [&] { return cell.inside.read; }, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::send_in_its_store_call_close_started");
    const std::size_t turns = run_handlers(f.ioc, 2 * kSnapshotTurns);
    const bool send_done_when_the_cut_was_decided = sent.done;
    const std::string with_the_send_held =
        where_is(sess) + ", the send " + (sent.done ? "returned" : "not returned") +
        ", the graceful close " + (cell.outer.done ? "completed" : "not completed") +
        ", the terminal close " + (cell.started.done ? "completed" : "not completed") +
        ", onLogout calls " + std::to_string(cell.on_logout_calls) + ", next_out " +
        std::to_string(next_out(sess)) + ", frames transmitted " +
        std::to_string(f.wire.size() - wire_at_the_hold);
    const std::size_t transmitted_with_the_send_held = f.wire.size() - wire_at_the_hold;
    const bool ran_out_in_the_hold = hold.ran_out();

    hold.release();
    const auto all_done = [&] { return cell.outer.done && cell.started.done && sent.done; };
    const bool completed_without_the_clock = fixpp::test_support::pump_until(
        f.ioc, all_done, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::send_in_its_store_call");
    const bool clock_advanced = f.clock->steady_now() != clock_before;
    if (!completed_without_the_clock) {
        // A step in a wait that only the session's clock ends: the run is made to end.
        f.clock->advance(std::chrono::milliseconds{kLogoutWaitMs} + std::chrono::milliseconds{1});
        if (!fixpp::test_support::pump_until(f.ioc, all_done, kClosePumpBound,
                                             fixpp::test_support::kPumpSlice,
                                             "CallbackSend::send_in_its_store_call_clock")) {
            f.keep.reset();
            fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                            "CallbackSend::send_in_its_store_call");
        }
    }

    std::vector<std::string> retained_full;
    const std::vector<std::string> retained = retained_frames(f, sess, retained_full);
    const std::optional<seqnum_t> store_out = store_next(f, sess, direction_t::outbound);
    std::vector<std::string> wire_after_the_hold;
    for (std::size_t i = wire_at_the_hold; i < f.wire.size(); ++i) {
        wire_after_the_hold.push_back(brief(f.wire[i]));
    }
    const std::string reading =
        std::string("a send in its own store call when the Logout is cut; store ") + hold.name() +
        "; the send's store call was held: " + (send_held ? "yes" : "NO") +
        "; the double's hold ran out its bound: " + (ran_out_in_the_hold ? "YES" : "no") +
        "; next_out with the send held " + std::to_string(out_with_the_send_held) +
        "; toAdmin(Logout) ran: " + (close_started ? "yes" : "NO") +
        "; after it, with the send held (" + std::to_string(turns) +
        " handler(s)): " + with_the_send_held +
        "; after the release: completed without the clock " +
        (completed_without_the_clock ? "yes" : "NO") + ", the mock clock " +
        (clock_advanced ? "ADVANCED" : "not advanced") + "; the send: " + result_of(sent) +
        "; transmitted since the hold = " + literal(wire_after_the_hold) +
        "; .order = " + literal(cell.order) + "; .callbacks = " + literal(cell.callbacks) +
        "; .retained = " + literal(retained) + "; next_out " + std::to_string(next_out(sess)) +
        ", store next out " + literal(store_out) +
        "; the graceful close: " + result_of(cell.outer) +
        "; the terminal close: " + result_of(cell.started) + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + "; at the end: " + where_is(sess) + ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal),
                    "CallbackSend::send_in_its_store_call_teardown");
    }

    // The path.
    ASSERT_TRUE(send_held) << "PATH NOT DRIVEN: the send's store call was not held. " << reading;
    ASSERT_FALSE(ran_out_in_the_hold)
        << "PATH NOT DRIVEN: the store double gave its hold up before the release. " << reading;
    ASSERT_EQ(out_with_the_send_held, 3U)
        << "PATH NOT DRIVEN: the send had not taken its number, 2. " << reading;
    ASSERT_FALSE(send_done_before_the_close)
        << "PATH NOT DRIVEN: the send had returned before the close began. " << reading;
    ASSERT_TRUE(close_started) << "PATH NOT DRIVEN: the Logout's toAdmin did not start its close. "
                               << reading;
    ASSERT_FALSE(send_done_when_the_cut_was_decided)
        << "PATH NOT DRIVEN: the send had returned when the cut was decided. " << reading;

    EXPECT_EQ(transmitted_with_the_send_held, 0U)
        << "nothing is transmitted while the send's store call is held. " << reading;
    EXPECT_EQ(result_of(sent), "ok") << "the send returns success. " << reading;
    ASSERT_EQ(wire_after_the_hold.size(), 1U)
        << "one frame is transmitted, the send's, when its store call has returned. " << reading;
    EXPECT_TRUE(wire_after_the_hold[0].starts_with("35=D 34=2"))
        << "the send keeps its number. " << reading;
    ASSERT_EQ(retained.size(), kRetainedThrough) << reading;
    EXPECT_TRUE(retained[1].starts_with("35=D 34=2"))
        << "the send's frame is retrieved under its number. " << reading;
    EXPECT_EQ(retained[2], "35=5 34=3")
        << "the Logout has the next number and is retained. " << reading;
    EXPECT_FALSE(retained[3].starts_with("35="))
        << "nothing is stored above the Logout. " << reading;
    EXPECT_EQ(next_out(sess), 4U) << reading;
    EXPECT_EQ(store_out, std::optional<seqnum_t>{4}) << reading;
    EXPECT_TRUE(completed_without_the_clock)
        << "everything completes within the pump's bound once the send's store call is "
           "released. "
        << reading;
    EXPECT_FALSE(clock_advanced) << "the mock clock is not advanced. " << reading;
    EXPECT_EQ(result_of(cell.outer), "ok") << reading;
    EXPECT_EQ(result_of(cell.started), "ok") << reading;
    // D-598-2 (fixpp#598) removed the store's operation_aborted handler these cells counted, so no
    // catch exists to fire.
}

}  // namespace

TEST(CallbackSend, LogoutsWriteHeldPastTheLogoutTimeout_Cut) {
    run_logouts_write_held_past_the_logout_timeout(LogoutRoute::cut);
}

TEST(CallbackSend, LogoutsWriteHeldPastTheLogoutTimeout_NotCut) {
    run_logouts_write_held_past_the_logout_timeout(LogoutRoute::not_cut);
}

TEST(CallbackSend, SendInItsStoreCallWhenTheLogoutIsCut_FileStore) {
    run_send_in_its_store_call_when_the_logout_is_cut(StoreCallHold::By::file_store_first_job_kept);
}

TEST(CallbackSend, SendInItsStoreCallWhenTheLogoutIsCut_HoldingStore) {
    run_send_in_its_store_call_when_the_logout_is_cut(StoreCallHold::By::holding_double);
}

namespace {

enum class StartedInOnLogout { terminal_close, graceful_close, send };

const char* started_name(StartedInOnLogout what) {
    switch (what) {
        case StartedInOnLogout::terminal_close:
            return "a terminal close()";
        case StartedInOnLogout::graceful_close:
            return "a graceful close()";
        case StartedInOnLogout::send:
            return "a Session::send";
    }
    return "?";
}

enum class CutStore {
    memory,
    file,
    none,
    // A FileStore whose lock another writer holds when the cut Logout's store call
    // reaches it: the held-lock scene, on the gate's third mode. The peer's order
    // arrives first, and the gate keeps its inbound persist's job until the cell opens
    // it. The kept job's coroutine is spawned with record_into(), a handler with no
    // cancellation slot.
    file_with_its_lock_held,
};

const char* cut_store_name(CutStore store) {
    switch (store) {
        case CutStore::memory:
            return "MemoryStore";
        case CutStore::file:
            return "FileStore";
        case CutStore::none:
            return "none";
        case CutStore::file_with_its_lock_held:
            return "FileStore, its lock held by another writer";
    }
    return "?";
}

// §3, NC-31: what the application starts inside the onLogout that runs when the cut is
// decided. The condition of NC-21; inside that onLogout the application starts one more
// operation. onLogout runs there with the session Disconnected and before the Logout
// takes its number, so a close it starts joins, and a send it starts is refused.
// Neither ends the grace wait of the cut Logout.
void run_on_logout_of_the_cut_logout_starts(CutStore store, TransportKind transport,
                                            StartedInOnLogout what) {
    const bool lock_held = store == CutStore::file_with_its_lock_held;
    const bool has_store = store != CutStore::none;
    const bool third_is_a_close = what != StartedInOnLogout::send;
    Fixture f{ExecKind::io_context, store == CutStore::memory ? StoreKind::memory
                                    : store == CutStore::none ? StoreKind::none
                                                              : StoreKind::file};
    StoreCallHold hold{StoreCallHold::By::file_store_first_job_kept, f};
    auto cfg = f.cfg();
    if (lock_held) hold.install(f, cfg);
    cfg.logout_disconnect_timeout_ms = kLogoutWaitMs;
    const auto clock = std::make_shared<SleepCountingClock>(f.clock, kLifecycleHeartbeat);
    cfg.clock_override = clock;
    // Declared before the session, so that they outlive every coroutine over it.
    const auto order = peer_order_2();
    const auto payload = bytes_of(kPayloadOne);
    Session sess{f.engine, cfg};
    CloseCell cell{f, sess};
    // Assigned after open(), which binds the session's executor.
    asio::any_io_executor ex;
    SendOutcome third;
    SendOutcome inbound;
    bool started_in_on_logout = false;
    std::string state_in_on_logout = "onLogout did not run";
    // Printed and not asserted (§3, NC-31): the count of terminal closes that have taken
    // close()'s wait, and the record of the cut, each read inside onLogout and at the end.
    std::uint64_t waited_before_the_start = 0;
    std::uint64_t waited_after_the_start = 0;
    bool cut_recorded_in_on_logout = false;
    f.on_transmit = [&](const std::string& frame) { cell.transmitted(frame); };
    f.app->on_from_app = [&] { cell.note("fromApp"); };
    f.app->on_to_app = [&] { cell.callback("toApp"); };
    f.app->on_lifecycle = [&](const char* name) {
        cell.lifecycle_callback(name);
        if (std::string_view{name} != "onLogout" || started_in_on_logout) return;
        started_in_on_logout = true;
        state_in_on_logout = where_is(sess);
        waited_before_the_start = session_test_access::waited_terminal_closes(sess);
        switch (what) {
            case StartedInOnLogout::terminal_close:
                asio::co_spawn(ex, sess.close(close_mode::terminal),
                               cell.completes(third, "the close started in onLogout"));
                break;
            case StartedInOnLogout::graceful_close:
                asio::co_spawn(ex, sess.close(close_mode::graceful),
                               cell.completes(third, "the close started in onLogout"));
                break;
            case StartedInOnLogout::send:
                asio::co_spawn(ex, sess.send(std::span<const std::byte>{payload}),
                               cell.completes(third, "the send started in onLogout"));
                break;
        }
        waited_after_the_start = session_test_access::waited_terminal_closes(sess);
        cut_recorded_in_on_logout = session_test_access::logout_cut(sess);
        cell.note("onLogout returns");
    };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (msg_type == "5" && !cell.inside.read) {
            cell.note("toAdmin(Logout)");
            asio::co_spawn(ex, sess.close(close_mode::terminal),
                           cell.completes(cell.started, "the callback's close"));
            cell.read_inside_callback();
            cell.note("toAdmin(Logout) returns");
            return;
        }
        cell.to_admin(msg_type);
    };
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    if (transport == TransportKind::live_suspending_write) f.attach_live_transport(sess);
    ex = sess.executor().underlying();

    bool persist_kept = true;
    if (lock_held) {
        hold.arm();
        asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{order}),
                       record_into(inbound));
        persist_kept = fixpp::test_support::pump_until(
            f.ioc, [&] { return hold.holding(); }, kClosePumpBound, fixpp::test_support::kPumpSlice,
            "CallbackSend::on_logout_starts_persist_kept");
    } else {
        inbound.done = true;
    }
    const std::size_t wire_at_the_start = f.wire.size();
    const int to_app_before = f.app->to_app_calls;
    const std::size_t callbacks_at_the_start = cell.callbacks.size();
    const fixpp::core::steady_time_point clock_before = f.clock->steady_now();
    asio::co_spawn(ex, sess.close(close_mode::graceful),
                   cell.completes(cell.outer, "the graceful close"));
    const bool close_started = fixpp::test_support::pump_until(
        f.ioc, [&] { return cell.inside.read; }, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::on_logout_starts_close_started");

    // The snapshot of the two arms with the lock held.
    std::string in_the_snapshot = "not applicable";
    bool a_close_done_in_the_snapshot = false;
    bool third_done_in_the_snapshot = false;
    bool inbound_returned_in_the_snapshot = false;
    std::size_t sleeps_in_the_snapshot = 0;
    if (lock_held) {
        (void)run_handlers(f.ioc, kSnapshotTurns);
        a_close_done_in_the_snapshot = cell.outer.done || cell.started.done;
        third_done_in_the_snapshot = third.done;
        inbound_returned_in_the_snapshot = inbound.done;
        sleeps_in_the_snapshot = clock->counts().other_in_flight;
        in_the_snapshot =
            where_is(sess) + ", the graceful close " +
            (cell.outer.done ? "completed" : "not completed") + ", the close started in toAdmin " +
            (cell.started.done ? "completed" : "not completed") + ", what onLogout started " +
            (third.done ? "completed: " + result_of(third) : "not completed") +
            ", sleeps in flight on the session's clock " + std::to_string(sleeps_in_the_snapshot) +
            ", the held on_inbound_frame " + (inbound.done ? "RETURNED" : "not returned");
        hold.release();
    }
    const auto all_done = [&] {
        return cell.outer.done && cell.started.done && third.done && inbound.done;
    };
    const bool completed_without_the_clock = fixpp::test_support::pump_until(
        f.ioc, all_done, kClosePumpBound, fixpp::test_support::kPumpSlice,
        "CallbackSend::on_logout_starts");
    const bool clock_advanced = f.clock->steady_now() != clock_before;
    if (!completed_without_the_clock) {
        // A step in a wait that only the session's clock ends: the run is made to end.
        f.clock->advance(std::chrono::milliseconds{kLogoutWaitMs} + std::chrono::milliseconds{1});
        if (!fixpp::test_support::pump_until(f.ioc, all_done, kClosePumpBound,
                                             fixpp::test_support::kPumpSlice,
                                             "CallbackSend::on_logout_starts_after_the_clock")) {
            f.keep.reset();
            fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock,
                                                            "CallbackSend::on_logout_starts");
        }
    }

    const std::string at_the_end = where_is(sess);
    const std::uint64_t waited_at_the_end = session_test_access::waited_terminal_closes(sess);
    const bool cut_recorded_at_the_end = session_test_access::logout_cut(sess);
    const auto logout_sent_visits =
        std::ranges::count(sess.fsm_visit_history(), fsm_state::LogoutSent);
    std::vector<std::string> retained_full;
    const std::vector<std::string> retained = retained_frames(f, sess, retained_full);
    const std::optional<seqnum_t> store_out = store_next(f, sess, direction_t::outbound);
    const std::optional<seqnum_t> store_in = store_next(f, sess, direction_t::inbound);
    std::vector<std::string> wire;
    for (std::size_t i = wire_at_the_start; i < f.wire.size(); ++i) {
        wire.push_back(brief(f.wire[i]));
    }
    std::vector<std::string> callbacks_since;
    for (std::size_t i = callbacks_at_the_start; i < cell.callbacks.size(); ++i) {
        callbacks_since.push_back(cell.callbacks[i]);
    }
    const std::string reading =
        std::string("the onLogout of the cut Logout starts ") + started_name(what) + "; store " +
        cut_store_name(store) + "; transport " +
        (transport == TransportKind::live_suspending_write ? "live" : "the synchronous sink") +
        "; onLogout ran with next outbound number " + literal(cell.next_out_at_on_logout) +
        "; inside onLogout: " + state_in_on_logout +
        "; terminal closes that took the wait, read inside onLogout: " +
        std::to_string(waited_before_the_start) + " before the start and " +
        std::to_string(waited_after_the_start) + " after it, and at the end " +
        std::to_string(waited_at_the_end) + "; the cut recorded: inside onLogout " +
        (cut_recorded_in_on_logout ? "yes" : "NO") + ", at the end " +
        (cut_recorded_at_the_end ? "yes" : "NO") + "; the persist was kept at the gate: " +
        (lock_held ? (persist_kept ? "yes" : "NO") : "not applicable") +
        "; the snapshot: " + in_the_snapshot + "; completed without the clock " +
        (completed_without_the_clock ? "yes" : "NO") + ", the mock clock " +
        (clock_advanced ? "ADVANCED" : "not advanced") +
        "; the graceful close: " + result_of(cell.outer) +
        "; the close started in toAdmin: " + result_of(cell.started) +
        "; what onLogout started: " + result_of(third) +
        "; on_inbound_frame: " + (lock_held ? result_of(inbound) : std::string("not fed")) +
        "; toAdmin and toApp since the close began = " + literal(callbacks_since) +
        "; toApp calls since " + std::to_string(f.app->to_app_calls - to_app_before) +
        "; transmitted since the close began = " + literal(wire) +
        "; .order = " + literal(cell.order) + "; .retained = " + literal(retained) + "; next_out " +
        std::to_string(next_out(sess)) + ", store next out " + literal(store_out) +
        ", store next in " + literal(store_in) + "; onLogout calls " +
        std::to_string(cell.on_logout_calls) + "; visits of LogoutSent " +
        std::to_string(logout_sent_visits) + "; at the end: " + at_the_end + transport_text(f) +
        ".";
    std::printf("[ MEASURED ] %s\n", reading.c_str());
    std::fflush(stdout);
    if (session_test_access::lifecycle_value(sess) == 1) {
        (void)f.run(sess.close(close_mode::terminal), "CallbackSend::on_logout_starts_teardown");
    }

    // The path.
    ASSERT_TRUE(close_started) << "PATH NOT DRIVEN: toAdmin did not start its terminal close. "
                               << reading;
    ASSERT_TRUE(started_in_on_logout) << "PATH NOT DRIVEN: onLogout did not run. " << reading;
    ASSERT_EQ(cell.next_out_at_on_logout, std::optional<seqnum_t>{2})
        << "PATH NOT DRIVEN: onLogout did not run with the next outbound number still the "
           "Logout's own, so it did not run before the Logout was numbered. "
        << reading;
    ASSERT_TRUE(state_in_on_logout.starts_with("Disconnected"))
        << "PATH NOT DRIVEN: inside onLogout the session was not Disconnected. " << reading;
    if (lock_held) {
        ASSERT_TRUE(persist_kept) << "PATH NOT DRIVEN: no job of the store was kept at the gate. "
                                  << reading;
        ASSERT_EQ(hold.gate->kept_jobs.load(), 1)
            << "PATH NOT DRIVEN: one job is kept. " << reading;
        ASSERT_FALSE(inbound_returned_in_the_snapshot)
            << "PATH NOT DRIVEN: the held on_inbound_frame had returned at the snapshot, so "
               "the store's lock was not held by its persist. "
            << reading;
    }

    // What every arm asserts.
    EXPECT_EQ(next_out(sess), 3U) << "the Logout takes its number and nothing else takes one. "
                                  << reading;
    if (has_store) {
        ASSERT_EQ(retained.size(), kRetainedThrough) << reading;
        EXPECT_EQ(retained[1], "35=5 34=2")
            << "the Logout is retained under its number. " << reading;
        EXPECT_FALSE(retained[2].starts_with("35="))
            << "nothing is stored above the Logout. " << reading;
        EXPECT_EQ(store_out, std::optional<seqnum_t>{3})
            << "the store's next outbound number is the Logout's plus one. " << reading;
    }
    EXPECT_TRUE(wire.empty()) << "nothing is transmitted. " << reading;
    EXPECT_TRUE(callbacks_since.empty())
        << "no toAdmin and no toApp follows the cut Logout's toAdmin. " << reading;
    EXPECT_EQ(cell.on_logout_calls, 1) << "onLogout runs once. " << reading;
    EXPECT_EQ(logout_sent_visits, 0) << "LogoutSent was never the session's state. " << reading;
    EXPECT_EQ(result_of(cell.outer), "ok") << "the graceful close returns success. " << reading;
    EXPECT_EQ(result_of(cell.started), "ok")
        << "the close started in toAdmin returns success. " << reading;
    EXPECT_TRUE(completed_without_the_clock)
        << "everything completes within the pump's bound. " << reading;
    EXPECT_FALSE(clock_advanced) << "the mock clock is not advanced. " << reading;
    EXPECT_EQ(at_the_end, "Disconnected closed_drained") << reading;

    if (third_is_a_close) {
        EXPECT_EQ(result_of(third), "ok")
            << "the close started in onLogout returns success. " << reading;
        if (transport == TransportKind::live_suspending_write) {
            EXPECT_EQ(f.live_writes.started, 0U) << "no live write is begun. " << reading;
            EXPECT_EQ(f.live_writes.closes - f.live_writes.async_closes, 1U)
                << "the transport's close() is called once directly. " << reading;
            EXPECT_EQ(f.live_writes.async_closes, 1U)
                << "the transport's close_async() is called once. " << reading;
        }
    } else {
        EXPECT_EQ(result_of(third), "session_invalid_state_for_send")
            << "the send started in onLogout is refused. " << reading;
        EXPECT_EQ(f.app->to_app_calls - to_app_before, 0)
            << "no toApp runs for the send. " << reading;
    }

    if (lock_held) {
        EXPECT_FALSE(a_close_done_in_the_snapshot)
            << "neither the graceful close nor the close started in toAdmin completes while "
               "the lock is held. "
            << reading;
        if (third_is_a_close) {
            EXPECT_FALSE(third_done_in_the_snapshot)
                << "the close started in onLogout does not complete while the lock is held. "
                << reading;
        } else {
            EXPECT_TRUE(third_done_in_the_snapshot)
                << "the send has returned its refusal while the lock is held. " << reading;
        }
        EXPECT_EQ(sleeps_in_the_snapshot, 0U)
            << "no sleep is in flight on the session's clock while the lock is held. " << reading;
        EXPECT_EQ(result_of(inbound), "ok") << reading;
        // D-598-2 (fixpp#598) removed the store's operation_aborted handler these cells counted, so
        // no catch exists to fire.
        EXPECT_EQ(store_in, std::optional<seqnum_t>{3})
            << "the store's next inbound number is the peer's order's plus one. " << reading;
    }
}

}  // namespace

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsTerminalClose) {
    run_on_logout_of_the_cut_logout_starts(CutStore::memory, TransportKind::sync_capture,
                                           StartedInOnLogout::terminal_close);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsTerminalClose_LiveWrite) {
    run_on_logout_of_the_cut_logout_starts(CutStore::memory, TransportKind::live_suspending_write,
                                           StartedInOnLogout::terminal_close);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsTerminalClose_FileStore) {
    run_on_logout_of_the_cut_logout_starts(CutStore::file, TransportKind::sync_capture,
                                           StartedInOnLogout::terminal_close);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsTerminalClose_FileStore_LiveWrite) {
    run_on_logout_of_the_cut_logout_starts(CutStore::file, TransportKind::live_suspending_write,
                                           StartedInOnLogout::terminal_close);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsTerminalClose_NoStore) {
    run_on_logout_of_the_cut_logout_starts(CutStore::none, TransportKind::sync_capture,
                                           StartedInOnLogout::terminal_close);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsTerminalClose_NoStore_LiveWrite) {
    run_on_logout_of_the_cut_logout_starts(CutStore::none, TransportKind::live_suspending_write,
                                           StartedInOnLogout::terminal_close);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsGracefulClose) {
    run_on_logout_of_the_cut_logout_starts(CutStore::memory, TransportKind::sync_capture,
                                           StartedInOnLogout::graceful_close);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsGracefulClose_FileStore) {
    run_on_logout_of_the_cut_logout_starts(CutStore::file, TransportKind::sync_capture,
                                           StartedInOnLogout::graceful_close);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsGracefulClose_NoStore) {
    run_on_logout_of_the_cut_logout_starts(CutStore::none, TransportKind::sync_capture,
                                           StartedInOnLogout::graceful_close);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsSend) {
    run_on_logout_of_the_cut_logout_starts(CutStore::memory, TransportKind::sync_capture,
                                           StartedInOnLogout::send);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsSend_FileStore) {
    run_on_logout_of_the_cut_logout_starts(CutStore::file, TransportKind::sync_capture,
                                           StartedInOnLogout::send);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsSend_NoStore) {
    run_on_logout_of_the_cut_logout_starts(CutStore::none, TransportKind::sync_capture,
                                           StartedInOnLogout::send);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsTerminalClose_StoreLockHeld) {
    run_on_logout_of_the_cut_logout_starts(CutStore::file_with_its_lock_held,
                                           TransportKind::sync_capture,
                                           StartedInOnLogout::terminal_close);
}

TEST(CallbackSend, OnLogoutOfTheCutLogoutStartsSend_StoreLockHeld) {
    run_on_logout_of_the_cut_logout_starts(CutStore::file_with_its_lock_held,
                                           TransportKind::sync_capture, StartedInOnLogout::send);
}

// The Logout that answers a frame whose MsgSeqNum(34) is 0 does not fit its buffer, so the
// session records Disconnected with no close() and no emit; onLogout, which that write fires,
// starts a close. It is the session's first.
TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Terminal) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::sync_capture,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Terminal_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::terminal, StoreKind::memory, TransportKind::live_suspending_write,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Terminal_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::terminal, StoreKind::file, TransportKind::sync_capture,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = 2,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Terminal_FileStore_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::terminal, StoreKind::file, TransportKind::live_suspending_write,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = 2,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Terminal_NoStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::terminal, StoreKind::none, TransportKind::sync_capture,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = {},
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Terminal_NoStore_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::terminal, StoreKind::none, TransportKind::live_suspending_write,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = {},
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Graceful) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::graceful, StoreKind::memory, TransportKind::sync_capture,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Graceful_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::graceful, StoreKind::memory, TransportKind::live_suspending_write,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Graceful_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::graceful, StoreKind::file, TransportKind::sync_capture,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = 2,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Graceful_FileStore_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::graceful, StoreKind::file, TransportKind::live_suspending_write,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = 2,
                  .store_next_in = 2,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Graceful_NoStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::graceful, StoreKind::none, TransportKind::sync_capture,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = {},
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnLogoutAfterUnsentEndingLogoutStartsClose_Graceful_NoStore_LiveWrite) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_logout_after_unsent_ending_logout, session_role::initiator,
        close_mode::graceful, StoreKind::none, TransportKind::live_suspending_write,
        ArmValues{.entered = "Disconnected open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onLogout [Disconnected open]",
                            "onLogout returns [Disconnected open]",
                            "on_inbound_frame completes [Disconnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"on_inbound_frame: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {},
                  .next_out = 2,
                  .next_in = 2,
                  .store_next_out = {},
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

// onCreate starts a close, inside open(). The session never reached Active: open() returns
// ok and the session ends closed with no onLogout and no Logout. An initiator has
// transmitted its Logon before onCreate runs. On the synchronous sink only, as the onLogon
// arms.
TEST(CallbackSend, OnCreateStartsClose_Initiator_Terminal) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::initiator, close_mode::terminal, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{.entered = "LogonSent open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onCreate [LogonSent open]",
                            "onCreate returns [LogonSent open]", "open completes [LogonSent open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 1,
                  .store_next_out = 2,
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Initiator_Terminal_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::initiator, close_mode::terminal, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "LogonSent open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onCreate [LogonSent open]",
                            "onCreate returns [LogonSent open]", "open completes [LogonSent open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 1,
                  .store_next_out = 2,
                  .store_next_in = 1,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Initiator_Terminal_NoStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::initiator, close_mode::terminal, StoreKind::none,
        TransportKind::sync_capture,
        ArmValues{.entered = "LogonSent open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onCreate [LogonSent open]",
                            "onCreate returns [LogonSent open]", "open completes [LogonSent open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {},
                  .next_out = 2,
                  .next_in = 1,
                  .store_next_out = {},
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Initiator_Graceful) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::initiator, close_mode::graceful, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{.entered = "LogonSent open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onCreate [LogonSent open]",
                            "onCreate returns [LogonSent open]", "open completes [LogonSent open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 1,
                  .store_next_out = 2,
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Initiator_Graceful_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::initiator, close_mode::graceful, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "LogonSent open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onCreate [LogonSent open]",
                            "onCreate returns [LogonSent open]", "open completes [LogonSent open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {"35=A 34=1", "none", "none", "none"},
                  .next_out = 2,
                  .next_in = 1,
                  .store_next_out = 2,
                  .store_next_in = 1,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Initiator_Graceful_NoStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::initiator, close_mode::graceful, StoreKind::none,
        TransportKind::sync_capture,
        ArmValues{.entered = "LogonSent open",
                  .order = {"transmit 35=A 34=1 [LogonSent open]", "onCreate [LogonSent open]",
                            "onCreate returns [LogonSent open]", "open completes [LogonSent open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {"toAdmin 35=A [LogonSent open]"},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {"35=A 34=1"},
                  .retained = {},
                  .next_out = 2,
                  .next_in = 1,
                  .store_next_out = {},
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Acceptor_Terminal) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::acceptor, close_mode::terminal, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{.entered = "NotConnected open",
                  .order = {"onCreate [NotConnected open]", "onCreate returns [NotConnected open]",
                            "open completes [NotConnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {},
                  .retained = {"none", "none", "none", "none"},
                  .next_out = 1,
                  .next_in = 1,
                  .store_next_out = 1,
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Acceptor_Terminal_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::acceptor, close_mode::terminal, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "NotConnected open",
                  .order = {"onCreate [NotConnected open]", "onCreate returns [NotConnected open]",
                            "open completes [NotConnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {},
                  .retained = {"none", "none", "none", "none"},
                  .next_out = 1,
                  .next_in = 1,
                  .store_next_out = 1,
                  .store_next_in = 1,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Acceptor_Terminal_NoStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::acceptor, close_mode::terminal, StoreKind::none,
        TransportKind::sync_capture,
        ArmValues{.entered = "NotConnected open",
                  .order = {"onCreate [NotConnected open]", "onCreate returns [NotConnected open]",
                            "open completes [NotConnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {},
                  .retained = {},
                  .next_out = 1,
                  .next_in = 1,
                  .store_next_out = {},
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Acceptor_Graceful) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::acceptor, close_mode::graceful, StoreKind::memory,
        TransportKind::sync_capture,
        ArmValues{.entered = "NotConnected open",
                  .order = {"onCreate [NotConnected open]", "onCreate returns [NotConnected open]",
                            "open completes [NotConnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {},
                  .retained = {"none", "none", "none", "none"},
                  .next_out = 1,
                  .next_in = 1,
                  .store_next_out = 1,
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Acceptor_Graceful_FileStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::acceptor, close_mode::graceful, StoreKind::file,
        TransportKind::sync_capture,
        ArmValues{.entered = "NotConnected open",
                  .order = {"onCreate [NotConnected open]", "onCreate returns [NotConnected open]",
                            "open completes [NotConnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {},
                  .retained = {"none", "none", "none", "none"},
                  .next_out = 1,
                  .next_in = 1,
                  .store_next_out = 1,
                  .store_next_in = 1,
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

TEST(CallbackSend, OnCreateStartsClose_Acceptor_Graceful_NoStore) {
    run_lifecycle_callback_starts_close(
        LifecycleArm::on_create, session_role::acceptor, close_mode::graceful, StoreKind::none,
        TransportKind::sync_capture,
        ArmValues{.entered = "NotConnected open",
                  .order = {"onCreate [NotConnected open]", "onCreate returns [NotConnected open]",
                            "open completes [NotConnected open]",
                            "the callback's close completes [Disconnected closed_drained]"},
                  .callbacks = {},
                  .results = {"open: ok", "the callback's close: ok"},
                  .wire = {},
                  .retained = {},
                  .next_out = 1,
                  .next_in = 1,
                  .store_next_out = {},
                  .store_next_in = {},
                  .at_the_end = "Disconnected closed_drained",
                  .writes_after_close = 0,
                  .writes_refused = 0});
}

// Two sessions, A and B, on one io_context; each has its own strand, Application
// and capture. A's toApp starts a send on B by a co_spawn onto B's executor, which
// is idle, so B's send begins inline. The depth that Session::send reads belongs to
// the session, so B's send does not wait for A's toApp to return.
TEST(CallbackSend, ToAppStartsSendOnAnotherSession) {
    Fixture f{ExecKind::io_context};
    const auto app_b = std::make_shared<CallbackApp>();
    fixpp::core::EngineConfig engine_b;
    engine_b.clock = f.clock;
    engine_b.executor = f.exec;
    engine_b.application = app_b;
    std::vector<std::string> wire_b;
    auto cfg_b = f.cfg();
    cfg_b.transport_send = [&wire_b](std::span<const std::byte> fr) {
        wire_b.push_back(text_of(fr));
    };
    Session a{f.engine, f.cfg()};
    Session b{engine_b, cfg_b};
    ASSERT_TRUE(f.open_to_active(a)) << "setup: session A did not reach Active";
    ASSERT_TRUE(f.open_to_active(b)) << "setup: session B did not reach Active";
    ASSERT_EQ(next_out(a), 2U) << "setup: A's Logon must have consumed outbound MsgSeqNum 1";
    ASSERT_EQ(next_out(b), 2U) << "setup: B's Logon must have consumed outbound MsgSeqNum 1";

    const auto ex_a = a.executor().underlying();
    const auto ex_b = b.executor().underlying();
    const auto one = bytes_of(kPayloadOne);
    const auto two = bytes_of(kPayloadTwo);
    const std::size_t wire_a_before = f.wire.size();
    const std::size_t wire_b_before = wire_b.size();

    SendOutcome on_a;
    SendOutcome on_b;
    bool a_to_app_live = false;
    std::optional<bool> b_to_app_saw_a_live;
    f.app->on_to_app = [&] {
        a_to_app_live = true;
        asio::co_spawn(ex_b, b.send(two), record_into(on_b));
        a_to_app_live = false;
    };
    app_b->on_to_app = [&] { b_to_app_saw_a_live = a_to_app_live; };
    asio::co_spawn(ex_a, a.send(one), record_into(on_a));
    if (!f.pump_done([&] { return on_a.done && on_b.done; }, "CallbackSend::another_session")) {
        return;
    }

    const std::vector<std::string> sent_a(
        f.wire.begin() + static_cast<std::ptrdiff_t>(wire_a_before), f.wire.end());
    const std::vector<std::string> sent_b(
        wire_b.begin() + static_cast<std::ptrdiff_t>(wire_b_before), wire_b.end());
    const std::string context =
        "B's send, relative to A's toApp: " + classify(b_to_app_saw_a_live) +
        ". A transmitted: " + describe(sent_a) + "; B transmitted: " + describe(sent_b) +
        "; A's send: " + describe(on_a) + "; B's send: " + describe(on_b) +
        "; NextNumOut: A=" + std::to_string(next_out(a)) + ", B=" + std::to_string(next_out(b)) +
        ".";

    ASSERT_EQ(f.app->to_app_calls, 1) << "PATH NOT DRIVEN: A's toApp must run once. " << context;
    ASSERT_TRUE(b_to_app_saw_a_live.has_value())
        << "PATH NOT DRIVEN: B's toApp never ran. " << context;
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): the ASSERT_TRUE above requires it
    EXPECT_TRUE(*b_to_app_saw_a_live)
        << "a send on session B started in session A's toApp must not be deferred: B's toApp "
           "must run before A's toApp returns. "
        << context;

    EXPECT_EQ(describe(on_a), "ok") << context;
    EXPECT_EQ(describe(on_b), "ok") << context;
    ASSERT_EQ(sent_a.size(), 1U) << context;
    ASSERT_EQ(sent_b.size(), 1U) << context;
    EXPECT_EQ(field(sent_a.front(), 11), kIdOne) << context;
    EXPECT_EQ(seq_of(sent_a.front()), 2U) << context;
    EXPECT_EQ(field(sent_b.front(), 11), kIdTwo) << context;
    EXPECT_EQ(seq_of(sent_b.front()), 2U) << context;
    EXPECT_EQ(a.state(), fsm_state::Active) << context;
    EXPECT_EQ(b.state(), fsm_state::Active) << context;
}

namespace {

enum class Emission { terminal, total, terminal_with_throw_if_cancelled_off };

// Session::send awaited from a coroutine that first turns throw_if_cancelled off.
asio::awaitable<expected_t<void>> send_with_throw_if_cancelled_off(
    Session& s, std::span<const std::byte> payload) {
    co_await asio::this_coro::throw_if_cancelled(false);
    co_return co_await s.send(payload);
}

// toApp for ONE starts send(TWO) by a co_spawn whose completion token is bound to
// `signal`'s slot, and emits on that signal before it returns. A send started in
// toApp waits for the callback to return before it starts, so the emission reaches
// it while it waits. A detached co_spawn has no slot, and an emission would then
// reach nothing.
void run_deferred_send_cancelled(Emission emission) {
    Fixture f{ExecKind::io_context};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";

    const auto ex = sess.executor().underlying();
    const auto one = bytes_of(kPayloadOne);
    const auto two = bytes_of(kPayloadTwo);
    const std::size_t wire_before = f.wire.size();

    asio::cancellation_signal signal;
    SendOutcome first;
    SendOutcome second;
    bool outer_live = false;
    std::optional<bool> inner_saw_outer_live;
    // Read in toApp(ONE), between the co_spawn's return and the emission.
    bool emitted = false;
    bool slot_has_a_handler = false;
    bool second_pending_at_emission = false;
    int to_app_calls_at_emission = 0;
    // The completion token of the send the cell cancels. A closure call produces it,
    // so that the call is a direct argument of co_spawn: both co_spawn census
    // instruments (tools/audit_co_spawn_named_closure.py and
    // tools/reconcile_co_spawn_census.py) must list the site.
    const auto record_into_on_the_slot = [&](SendOutcome& o) {
        return asio::bind_cancellation_slot(signal.slot(), record_into(o));
    };
    f.app->on_to_app = [&] {
        if (f.app->to_app_calls != 1) {
            if (!inner_saw_outer_live.has_value()) inner_saw_outer_live = outer_live;
            return;
        }
        outer_live = true;
        if (emission == Emission::terminal_with_throw_if_cancelled_off) {
            asio::co_spawn(ex, send_with_throw_if_cancelled_off(sess, two),
                           record_into_on_the_slot(second));
        } else {
            asio::co_spawn(ex, sess.send(two), record_into_on_the_slot(second));
        }
        slot_has_a_handler = signal.slot().has_handler();
        second_pending_at_emission = !second.done;
        to_app_calls_at_emission = f.app->to_app_calls;
        signal.emit(emission == Emission::total ? asio::cancellation_type::total
                                                : asio::cancellation_type::terminal);
        emitted = true;
        outer_live = false;
    };
    asio::co_spawn(ex, sess.send(one), record_into(first));
    // Fixture::pump_done, spelled out. tools/audit_co_spawn_named_closure.py credits a
    // co_spawn with a drive it can read in the scope of the closure it calls, and it
    // does not read a fixture's member as one.
    if (!fixpp::test_support::pump_until(
            f.ioc, [&] { return first.done && second.done; }, "CallbackSend::cancelled")) {
        f.keep.reset();
        fixpp::test_support::cancel_and_drain_or_report(f.ioc, *f.clock, "CallbackSend::cancelled");
        ADD_FAILURE() << fixpp::test_support::kPumpBudgetMiss << "CallbackSend::cancelled";
        return;
    }

    const std::string classification = classify(inner_saw_outer_live);
    const std::vector<std::string> sent(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before),
                                        f.wire.end());
    const std::string store_out = f.store_next_out(sess);
    const Retained under_three = f.retained(sess, 3);
    const std::string context =
        "send(TWO)'s toApp: " + classification + ". Transmitted, in wire order: " + describe(sent) +
        "; send(ONE): " + describe(first) + "; send(TWO): " + describe(second) +
        "; NextNumOut: manager=" + std::to_string(next_out(sess)) + ", store=" + store_out +
        "; the store holds under outbound 34=3: " + describe_retained(under_three) +
        "; state=" + std::to_string(static_cast<int>(sess.state())) +
        "; toApp calls: " + std::to_string(f.app->to_app_calls) + ".";

    // Witness: the emission was made on a slot the chain listens on, while the send
    // had neither completed nor reached its own toApp.
    ASSERT_TRUE(emitted) << "PATH NOT DRIVEN: toApp(ONE) never ran. " << context;
    ASSERT_TRUE(slot_has_a_handler)
        << "PATH NOT DRIVEN: the co_spawn installed no handler in the cell's slot. " << context;
    ASSERT_TRUE(second_pending_at_emission)
        << "PATH NOT DRIVEN: send(TWO) had completed before the emission. " << context;
    ASSERT_EQ(to_app_calls_at_emission, 1)
        << "PATH NOT DRIVEN: send(TWO) had reached its own toApp before the emission, so it was "
           "not waiting to start. "
        << context;

    EXPECT_EQ(describe(first), "ok") << context;
    if (emission == Emission::terminal) {
        // The send is refused before it starts: it has consumed nothing.
        EXPECT_FALSE(second.threw) << context;
        EXPECT_EQ(second.err, std::optional<error>{error::dispatch_aborted}) << context;
        EXPECT_EQ(classification, "never ran")
            << "a send cancelled before it starts must not reach its toApp. " << context;
        EXPECT_EQ(sess.state(), fsm_state::Active) << "the session must stay Active. " << context;
        ASSERT_EQ(sent.size(), 1U) << "nothing of send(TWO) may be transmitted. " << context;
        EXPECT_EQ(field(sent.front(), 11), kIdOne) << context;
        EXPECT_EQ(seq_of(sent.front()), 2U) << context;
        EXPECT_EQ(next_out(sess), 3U) << "send(TWO) must consume no MsgSeqNum. " << context;
        EXPECT_EQ(store_out, "3") << "send(TWO) must consume no MsgSeqNum. " << context;
        EXPECT_TRUE(under_three.frames.empty())
            << "nothing of send(TWO) may be stored. " << context;
        return;
    }
    // The send is not refused before it starts: its own toApp runs, after toApp(ONE)
    // returned. With a total emission the chain's terminal-only filter dropped it.
    // With throw_if_cancelled off the cancellation is recorded, and the test the
    // deferred path applies before it starts the send does not hold.
    EXPECT_EQ(classification, "deferred") << context;
    // What the send does from there on. For the throw_if_cancelled arm the design
    // note does not say what the send returns after its toApp; these lines pin it.
    EXPECT_EQ(describe(second), "ok") << context;
    expect_one_then_two(sent, context);
    EXPECT_EQ(next_out(sess), 4U) << context;
    EXPECT_EQ(sess.state(), fsm_state::Active) << context;
}

}  // namespace

TEST(CallbackSend, DeferredSendCancelled_Terminal) {
    run_deferred_send_cancelled(Emission::terminal);
}

TEST(CallbackSend, DeferredSendCancelled_Total) { run_deferred_send_cancelled(Emission::total); }

TEST(CallbackSend, DeferredSendCancelled_Terminal_ThrowIfCancelledOff) {
    run_deferred_send_cancelled(Emission::terminal_with_throw_if_cancelled_off);
}

namespace {

enum class SecondSend { overlapping, started_in_to_app };

// A store that breaks the ordering requirement on MessageStore::store: its first
// store() call after the session is Active completes in the store and then does not
// return to the session until message TWO has been transmitted. The session
// transmits a frame when that frame's store() call returns, so TWO goes out before
// ONE although ONE was started, and numbered, first. This is what such a store
// costs; it is not a wanted behaviour.
void run_store_completing_out_of_order(SecondSend shape) {
    Fixture f{ExecKind::io_context, StoreKind::none};
    bool armed = false;
    int stores_while_armed = 0;
    const auto factory = std::make_shared<fixpp::test_support::HookedStoreFactory>();
    factory->hooks.on_outbound_store = [&] { return armed && ++stores_while_armed == 1; };
    factory->hooks.release_when = [&] { return frame_with_id(f.wire, kIdTwo) != nullptr; };
    auto cfg = f.cfg();
    cfg.store_factory = factory;
    Session sess{f.engine, cfg};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";
    armed = true;

    const auto ex = sess.executor().underlying();
    const auto one = bytes_of(kPayloadOne);
    const auto two = bytes_of(kPayloadTwo);
    const std::size_t wire_before = f.wire.size();

    SendOutcome first;
    SendOutcome second;
    bool outer_live = false;
    std::optional<bool> inner_saw_outer_live;
    if (shape == SecondSend::started_in_to_app) {
        f.app->on_to_app = [&] {
            if (f.app->to_app_calls == 1) {
                outer_live = true;
                asio::co_spawn(ex, sess.send(two), record_into(second));
                outer_live = false;
            } else if (f.app->to_app_calls == 2) {
                inner_saw_outer_live = outer_live;
            }
        };
        asio::co_spawn(ex, sess.send(one), record_into(first));
    } else {
        asio::post(ex, [&] {
            asio::co_spawn(ex, sess.send(one), record_into(first));
            asio::co_spawn(ex, sess.send(two), record_into(second));
        });
    }
    if (!f.pump_done([&] { return first.done && second.done; }, "CallbackSend::out_of_order")) {
        return;
    }

    const std::vector<std::string> sent(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before),
                                        f.wire.end());
    const std::string context =
        "Transmitted, in wire order: " + describe(sent) + "; send(ONE): " + describe(first) +
        "; send(TWO): " + describe(second) +
        "; outbound store() calls after Active: " + std::to_string(stores_while_armed) +
        "; the held call was released by its bound: " +
        (factory->log->hold_timed_out ? "yes" : "no") +
        "; NextNumOut=" + std::to_string(next_out(sess)) +
        "; state=" + std::to_string(static_cast<int>(sess.state())) + ".";

    // Witness: the first store() call was held and released by TWO's transmit, and
    // in the second shape TWO was started in ONE's toApp and deferred.
    ASSERT_EQ(stores_while_armed, 2)
        << "PATH NOT DRIVEN: each send must make one store() call. " << context;
    ASSERT_FALSE(factory->log->hold_timed_out)
        << "PATH NOT DRIVEN: the held store() call was released by its bound, not by the "
           "transmit of message TWO. "
        << context;
    if (shape == SecondSend::started_in_to_app) {
        ASSERT_EQ(classify(inner_saw_outer_live), "deferred")
            << "PATH NOT DRIVEN: send(TWO) was not deferred out of toApp(ONE). " << context;
    }

    EXPECT_EQ(describe(first), "ok") << context;
    EXPECT_EQ(describe(second), "ok") << context;
    ASSERT_EQ(sent.size(), 2U) << "exactly two frames must be transmitted. " << context;
    EXPECT_EQ(field(sent[0], 11), kIdTwo)
        << "message TWO, whose store() call returned first, is transmitted first. " << context;
    EXPECT_EQ(seq_of(sent[0]), 3U) << "message TWO was numbered second. " << context;
    EXPECT_EQ(field(sent[1], 11), kIdOne) << context;
    EXPECT_EQ(seq_of(sent[1]), 2U) << "message ONE was numbered first. " << context;
    EXPECT_EQ(next_out(sess), 4U) << context;
}

}  // namespace

TEST(CallbackSend, StoreCompletingOutOfOrder_OverlappingSends) {
    run_store_completing_out_of_order(SecondSend::overlapping);
}

TEST(CallbackSend, StoreCompletingOutOfOrder_SendStartedInToApp) {
    run_store_completing_out_of_order(SecondSend::started_in_to_app);
}

// toApp for ONE starts a detached send over a heap buffer and frees the buffer
// before it returns. A send started in toApp builds its frame after toApp returned,
// so it must have taken its own copy of the payload first. The buffer is on the
// heap because a memory checker sees a read of a freed heap block without further
// options.
TEST(CallbackSend, ToAppStartsSend_OverABufferItFrees) {
    Fixture f{ExecKind::io_context};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    ASSERT_EQ(next_out(sess), 2U) << "setup: the Logon must have consumed outbound MsgSeqNum 1";

    const auto ex = sess.executor().underlying();
    const auto one = bytes_of(kPayloadOne);
    constexpr std::string_view kHeapId = "B41-HEAP";
    constexpr std::string_view kHeapPayload =
        "35=D\x01"
        "11=B41-HEAP\x01"
        "55=HHH\x01";
    const std::size_t wire_before = f.wire.size();

    SendOutcome first;
    bool outer_live = false;
    std::optional<bool> inner_saw_outer_live;
    f.app->on_to_app = [&] {
        if (f.app->to_app_calls != 1) {
            if (!inner_saw_outer_live.has_value()) inner_saw_outer_live = outer_live;
            return;
        }
        outer_live = true;
        auto heap = std::make_unique<std::vector<std::byte>>(bytes_of(kHeapPayload));
        asio::co_spawn(ex, sess.send(std::span<const std::byte>{*heap}), asio::detached);
        heap.reset();
        outer_live = false;
    };
    asio::co_spawn(ex, sess.send(one), record_into(first));
    // The detached send has no completion to wait for: its frame on the wire ends
    // the wait.
    if (!f.pump_done([&] { return first.done && frame_with_id(f.wire, kHeapId) != nullptr; },
                     "CallbackSend::freed_buffer")) {
        return;
    }

    const std::vector<std::string> sent(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before),
                                        f.wire.end());
    const std::string context = "The detached send's toApp: " + classify(inner_saw_outer_live) +
                                ". Transmitted, in wire order: " + describe(sent) +
                                "; send(ONE): " + describe(first) +
                                "; NextNumOut=" + std::to_string(next_out(sess)) + ".";

    // Witness: the send built its frame after toApp(ONE) had freed the buffer.
    ASSERT_EQ(classify(inner_saw_outer_live), "deferred")
        << "PATH NOT DRIVEN: the send did not start after toApp(ONE) returned, so it read the "
           "buffer before the buffer was freed. "
        << context;

    const std::string* heap_frame = frame_with_id(sent, kHeapId);
    ASSERT_NE(heap_frame, nullptr) << context;
    EXPECT_EQ(field(*heap_frame, 35), "D") << context;
    // The payload's fields after MsgType, contiguous and in order.
    EXPECT_NE(heap_frame->find("\x01"
                               "11=B41-HEAP\x01"
                               "55=HHH\x01"),
              std::string::npos)
        << "the transmitted frame must carry the payload's bytes. " << context;
    EXPECT_EQ(seq_of(*heap_frame), 3U) << context;
    EXPECT_EQ(describe(first), "ok") << context;
}

namespace {

// The most handlers the callback's loop below runs. A loop that ends because no
// handler is ready ends below it. A deferred send that posted itself again each
// time it resumed would keep one handler ready for ever, and the loop would end
// here instead.
constexpr std::size_t kPollBound = 64;

struct PollInsideToApp {
    bool entered = false;
    // The handler the callback posts onto the bare io_context: whether it ran while
    // the callback was on the stack. It is the control of the callback's loop.
    std::optional<bool> control_ran_inside;
    std::size_t polled = 0;
    bool bound_hit = false;
    std::optional<bool> inner_saw_outer_live;
    SendOutcome first;
    SendOutcome second;
    // Called by the callback around its loop.
    std::function<void()> before_poll;
    std::function<void()> after_poll;
};

// send(ONE) on the session's executor. Its toApp starts send(TWO) there, posts a
// handler onto the bare io_context, and then runs the io_context one handler at a
// time until none is ready or kPollBound have run. The second send's own toApp
// starts nothing and runs nothing. Returns once both sends completed or the pump's
// budget ran out.
[[nodiscard]] bool start_a_send_in_to_app_then_run_the_io_context(Fixture& f, Session& sess,
                                                                  PollInsideToApp& r) {
    const auto ex = sess.executor().underlying();
    const auto one = bytes_of(kPayloadOne);
    const auto two = bytes_of(kPayloadTwo);
    bool outer_live = false;
    f.app->on_to_app = [&] {
        if (f.app->to_app_calls != 1) {
            if (!r.inner_saw_outer_live.has_value()) r.inner_saw_outer_live = outer_live;
            return;
        }
        r.entered = true;
        outer_live = true;
        asio::co_spawn(ex, sess.send(two), record_into(r.second));
        asio::post(f.ioc.get_executor(), [&] { r.control_ran_inside = outer_live; });
        if (r.before_poll) r.before_poll();
        while (r.polled < kPollBound && f.ioc.poll_one() != 0) ++r.polled;
        r.bound_hit = r.polled >= kPollBound;
        if (r.after_poll) r.after_poll();
        outer_live = false;
    };
    asio::co_spawn(ex, sess.send(one), record_into(r.first));
    return f.pump_done([&] { return r.first.done && r.second.done; },
                       "CallbackSend::poll_in_to_app");
}

std::string describe(const PollInsideToApp& r) {
    return "send(TWO)'s toApp: " + classify(r.inner_saw_outer_live) +
           "; the handler posted onto the bare io_context: " + classify(r.control_ran_inside) +
           "; the callback's loop ran " + std::to_string(r.polled) + " handler(s), bound " +
           std::to_string(kPollBound) + "; send(ONE): " + describe(r.first) +
           "; send(TWO): " + describe(r.second) + ".";
}

}  // namespace

// direct_executor, attested, over the bare io_context executor: a handler posted to
// the session's executor is one the callback's own run of the io_context can run. So
// the send started in toApp resumes inside toApp and, with the assertions compiled
// out, runs nested. This cell pins behaviour outside the contract (the file header
// has the pointer). It is there only so that a deferred send which defers again each
// time it resumes fails a cell: the callback's loop then ends at its bound.
TEST(CallbackSend, ToAppRunsTheIoContext_DirectExecutor_SendNestsAndThePollEnds) {
#ifndef NDEBUG
    GTEST_SKIP() << "on a build with assertions this setup aborts: "
                    "CallbackGuard.DeferredSendResumedInsideToAppDies";
#else
    Fixture f{ExecKind::io_context};
    f.direct_executor = true;
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    PollInsideToApp r;
    if (!start_a_send_in_to_app_then_run_the_io_context(f, sess, r)) return;
    const std::string context = describe(r);

    ASSERT_TRUE(r.entered) << "PATH NOT DRIVEN: toApp(ONE) never ran. " << context;
    ASSERT_EQ(classify(r.control_ran_inside), "nested")
        << "PATH NOT DRIVEN: the callback's loop did not run a handler posted onto the "
           "io_context. "
        << context;
    EXPECT_FALSE(r.bound_hit) << "the callback's loop must end below its bound. " << context;
    EXPECT_EQ(classify(r.inner_saw_outer_live), "nested") << context;
#endif
}

// The same callback on a session in the default mode, with a strand as the
// fixture's executor: the session's strand is a second strand, made over that one.
// A post onto the session's strand is not a handler the callback's run of the
// io_context can run while the strand's own handler holds the callback.
TEST(CallbackSend, ToAppRunsTheIoContext_OverAStrand_SendIsDeferred) {
    Fixture f{ExecKind::strand};
    Session sess{f.engine, f.cfg()};
    ASSERT_TRUE(f.open_to_active(sess)) << "setup: session did not reach Active";
    const std::size_t wire_before = f.wire.size();
    PollInsideToApp r;
    if (!start_a_send_in_to_app_then_run_the_io_context(f, sess, r)) return;
    const std::vector<std::string> sent(f.wire.begin() + static_cast<std::ptrdiff_t>(wire_before),
                                        f.wire.end());
    const std::string context =
        describe(r) + " Transmitted, in wire order: " + describe(sent) + ".";

    ASSERT_TRUE(r.entered) << "PATH NOT DRIVEN: toApp(ONE) never ran. " << context;
    ASSERT_EQ(classify(r.control_ran_inside), "nested")
        << "PATH NOT DRIVEN: the callback's loop did not run a handler posted onto the "
           "io_context, so it cannot show that it does not run the send. "
        << context;
    EXPECT_FALSE(r.bound_hit) << context;
    EXPECT_EQ(classify(r.inner_saw_outer_live), "deferred")
        << "the send must start after toApp(ONE) returned. " << context;
    EXPECT_EQ(describe(r.first), "ok") << context;
    EXPECT_EQ(describe(r.second), "ok") << context;
    expect_one_then_two(sent, context);
    EXPECT_EQ(sess.state(), fsm_state::Active) << context;
}

// ── Suite CallbackGuard: the debug guard (`.specify/563-564-callback-send.md` §2.2) ──
//
// Builds with asserts only. A death cell runs its statement in a child process and
// requires an abort whose output holds a piece of ONE assertion's text. The pieces
// are spelled out here and not taken from session.hpp or session.cpp: an expectation
// read from its subject cannot fail. Each is a substring of a single string literal
// of the assertion, because the C library prints adjacent literals unjoined.
//
// A statement that reaches its end without an abort leaves through std::exit, with
// the exit codes its comment gives, so that a missing death is a failed assertion
// of the cell and not a hang or a teardown over a detached coroutine.

#ifdef __has_feature
#if __has_feature(thread_sanitizer)
#define B41_BUILT_WITH_TSAN 1
#endif
#endif
#ifdef __SANITIZE_THREAD__
#define B41_BUILT_WITH_TSAN 1
#endif

#ifndef NDEBUG
namespace {

// The owner token's assertion (callback_owner_hold / callback_dispatch_scope).
constexpr const char* kOwnerTokenText = "concurrent session callback entry";
// The assertion of a function that parses over the session's inbound parse buffer.
constexpr const char* kParseSiteText = "inbound parse begun inside a callback";
// The assertion of the parse_and_dispatch_ overload that calls toApp and toAdmin.
constexpr const char* kOutboundEntryText = "toApp or toAdmin entered inside toApp or toAdmin";
// The assertion at the onLogon and onLogout sites.
constexpr const char* kLifecycleEntryText = "onLogon or onLogout entered inside toApp or toAdmin";
// The assertion of the deferred path of Session::send, where it resumes after its post.
constexpr const char* kDeferredSendText = "deferred send resumed inside toApp or toAdmin";
// The assertion of Session::close, where it resumes after its wait.
constexpr const char* kWaitedCloseText = "close resumed inside a callback";

// Lines a statement writes to stderr around the step that is expected to abort.
constexpr const char* kLeftNestedScopeLine = "[ B41 ] the first thread has left its nested scope";
constexpr const char* kStepBeginsLine = "[ B41 ] the callback begins the step";
constexpr const char* kStepReturnedLine = "[ B41 ] the callback's step returned";

void mark(const char* line) {
    std::fprintf(stderr, "%s\n", line);
    std::fflush(stderr);
}

// The abort came after the callback began its step and before the step returned,
// that is, with the callback on the stack; and it carries `text`.
auto died_inside_the_step_at(const char* text) {
    return ::testing::AllOf(::testing::HasSubstr(kStepBeginsLine), ::testing::HasSubstr(text),
                            ::testing::Not(::testing::HasSubstr(kStepReturnedLine)));
}

// ── NC-9: the owner token, through session_test_access::enter_callback_scope ──
//
// The statements enter and leave scopes on a session that was never opened, so the
// guard's state is the only session state their threads share. A statement that
// starts threads starts them inside the death statement.

// A first thread enters a scope and stays inside; a second thread enters after the
// first has told it so through a promise. With `first_nests_and_leaves` the first
// thread has by then entered a nested scope, left it, and printed
// kLeftNestedScopeLine. Returns only if the second thread's entry did not abort.
void enter_from_a_second_thread_while_a_first_is_inside(bool first_nests_and_leaves) {
    fixpp::core::EngineConfig engine;
    Session sess{engine, SessionConfig{}};
    std::promise<void> first_is_inside;
    std::promise<void> release_first;
    std::thread first{[&] {
        [[maybe_unused]] const auto outer = session_test_access::enter_callback_scope(sess);
        if (first_nests_and_leaves) {
            {
                [[maybe_unused]] const auto nested =
                    session_test_access::enter_callback_scope(sess);
            }
            mark(kLeftNestedScopeLine);
        }
        first_is_inside.set_value();
        release_first.get_future().wait();
    }};
    first_is_inside.get_future().wait();
    std::thread second{[&] {
        [[maybe_unused]] const auto scope = session_test_access::enter_callback_scope(sess);
    }};
    second.join();
    release_first.set_value();
    first.join();
}

// One thread enters a scope, enters a nested one, leaves both, and enters again.
// Exit code 0: no assertion fired.
[[noreturn]] void enter_nested_leave_both_and_enter_again() {
    fixpp::core::EngineConfig engine;
    Session sess{engine, SessionConfig{}};
    {
        [[maybe_unused]] const auto outer = session_test_access::enter_callback_scope(sess);
        { [[maybe_unused]] const auto nested = session_test_access::enter_callback_scope(sess); }
    }
    { [[maybe_unused]] const auto again = session_test_access::enter_callback_scope(sess); }
    std::exit(0);  // NOLINT(concurrency-mt-unsafe)
}

#ifdef B41_BUILT_WITH_TSAN
// As the promise statement, but the only ordering between the two threads is a flag
// that the first stores and the second loads with memory_order_relaxed, which orders
// nothing for ThreadSanitizer. The first thread stays inside its scope until the
// second has either died or passed. The main thread starts both and then joins
// them, so the death statement does not return first; a join orders nothing between
// the two threads. Returns only if the second thread's entry did not abort.
void enter_from_a_second_thread_ordered_by_a_relaxed_flag_alone() {
    fixpp::core::EngineConfig engine;
    Session sess{engine, SessionConfig{}};
    std::atomic<bool> first_is_inside{false};
    std::atomic<bool> second_passed{false};
    std::thread first{[&] {
        [[maybe_unused]] const auto scope = session_test_access::enter_callback_scope(sess);
        first_is_inside.store(true, std::memory_order_relaxed);
        while (!second_passed.load(std::memory_order_relaxed)) std::this_thread::yield();
    }};
    std::thread second{[&] {
        while (!first_is_inside.load(std::memory_order_relaxed)) std::this_thread::yield();
        { [[maybe_unused]] const auto scope = session_test_access::enter_callback_scope(sess); }
        second_passed.store(true, std::memory_order_relaxed);
    }};
    first.join();
    second.join();
}
#endif

// ── NC-19: a frame fed from inside a callback ─────────────────────────────────

enum class FedFrom { to_app, to_admin, on_logon };
enum class FedFrame {
    // An application frame with the inbound number the session expects when the
    // callback feeds it: its arm reaches a parse.
    next_expected_application,
    // The same frame with NextNumIn at its maximum when the callback feeds it: in sequence
    // and with no next value (092 FR-019), so the session records Disconnected with no
    // parse over the buffer and no emit. 109 supersedes the MsgSeqNum(34) of 0 here:
    // contract C-1.2 answers that one with a Logout.
    next_expected_at_the_maximum,
};

// A callback of the session feeds one frame to on_inbound_frame, by a co_spawn on
// the session's executor, which begins inline. The callback is the toApp of a send
// on an Active session, the toAdmin of the Heartbeat that answers the peer's
// TestRequest, or the onLogon that the peer's Logon fires.
// Exit codes: 2 = setup failed; 3 = the feeding callback never ran; 0 = the feed
// returned without an abort.
[[noreturn]] void feed_a_frame_from_inside_a_callback(FedFrom from, FedFrame what) {
    Fixture f{ExecKind::io_context};
    Session sess{f.engine, f.cfg()};
    // std::exit reports this death-test child's verdict as its exit code.
    // NOLINTBEGIN(concurrency-mt-unsafe)
    const bool up = from == FedFrom::on_logon
                        ? f.run_setup(sess.open(), "CallbackGuard::open").has_value()
                        : f.open_to_active(sess);
    if (!up) std::exit(2);
    if (what == FedFrame::next_expected_at_the_maximum) {
        auto& mgr = session_test_access::seqnum_mgr(sess);
        fixpp::session::seqnum_manager_test_access::set_counters(
            mgr, std::numeric_limits<seqnum_t>::max(), mgr.peek_outbound());
    }
    const auto ex = sess.executor().underlying();
    std::vector<std::byte> fed_frame;
    bool fed = false;
    const auto feed = [&] {
        fed = true;
        fed_frame = peer_frame("D", static_cast<std::uint32_t>(next_in(sess)),
                               "11=PEER-FED\x01"
                               "54=1\x01"
                               "55=AAPL\x01");
        mark(kStepBeginsLine);
        asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{fed_frame}),
                       asio::detached);
        mark(kStepReturnedLine);
    };
    f.app->on_to_app = [&] {
        if (from == FedFrom::to_app && !fed) feed();
    };
    f.app->on_to_admin = [&](std::string_view msg_type) {
        if (from == FedFrom::to_admin && !fed && msg_type == "0") feed();
    };
    f.app->on_lifecycle = [&](const char* name) {
        if (from == FedFrom::on_logon && !fed && std::string_view{name} == "onLogon") feed();
    };

    const auto payload = bytes_of(kPayloadOne);
    const auto test_request = peer_frame("1", 2, "112=B41-TR\x01");
    const auto logon = peer_frame("A", 1,
                                  "98=0\x01"
                                  "108=30\x01");
    SendOutcome outer;
    if (from == FedFrom::to_app) {
        asio::co_spawn(ex, sess.send(payload), record_into(outer));
    } else {
        const auto& frame = from == FedFrom::to_admin ? test_request : logon;
        asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{frame}),
                       record_into(outer));
    }
    (void)fixpp::test_support::pump_until(
        f.ioc, [&] { return outer.done; }, std::chrono::seconds{5}, fixpp::test_support::kPumpSlice,
        "CallbackGuard::feed_from_inside_a_callback");
    std::exit(fed ? 0 : 3);
    // NOLINTEND(concurrency-mt-unsafe)
}

// ── NC-20: an outbound callback inside an outbound callback ───────────────────

// direct_executor, attested, over the bare io_context executor, with a heartbeat
// interval. A send from the statement; its toApp advances the mock clock by the
// interval and then runs the io_context, so the liveness loop wakes and begins its
// emit, whose toAdmin is entered with toApp on the stack.
// Exit codes: 2 = setup failed; 3 = toApp never ran; 0 = the callback's poll()
// returned without an abort.
[[noreturn]] void run_the_io_context_inside_to_app_after_the_heartbeat_interval() {
    constexpr std::chrono::seconds kInterval{30};
    Fixture f{ExecKind::io_context};
    f.direct_executor = true;
    f.heartbeat_interval = kInterval;
    Session sess{f.engine, f.cfg()};
    // std::exit reports this death-test child's verdict as its exit code.
    // NOLINTBEGIN(concurrency-mt-unsafe)
    if (!f.open_to_active(sess)) std::exit(2);
    const auto ex = sess.executor().underlying();
    bool entered = false;
    f.app->on_to_app = [&] {
        if (entered) return;
        entered = true;
        f.clock->advance(kInterval);
        mark(kStepBeginsLine);
        (void)f.ioc.poll();
        mark(kStepReturnedLine);
    };
    const auto payload = bytes_of(kPayloadOne);
    SendOutcome outer;
    asio::co_spawn(ex, sess.send(payload), record_into(outer));
    (void)fixpp::test_support::pump_until(
        f.ioc, [&] { return outer.done; }, std::chrono::seconds{5}, fixpp::test_support::kPumpSlice,
        "CallbackGuard::poll_inside_to_app");
    std::exit(entered ? 0 : 3);
    // NOLINTEND(concurrency-mt-unsafe)
}

// ── NC-16: a deferred send that resumes inside the callback that started it ────

// direct_executor, attested, over the bare io_context executor. A send from the
// statement; its toApp starts a second send and then runs the io_context, so the
// second send resumes after its post with toApp on the stack.
// Exit codes: 2 = setup failed; 3 = toApp never ran; 0 = the callback's loop
// returned without an abort.
[[noreturn]] void run_the_io_context_inside_to_app_after_starting_a_send() {
    Fixture f{ExecKind::io_context};
    f.direct_executor = true;
    Session sess{f.engine, f.cfg()};
    // std::exit reports this death-test child's verdict as its exit code.
    // NOLINTBEGIN(concurrency-mt-unsafe)
    if (!f.open_to_active(sess)) std::exit(2);
    PollInsideToApp r;
    r.before_poll = [] { mark(kStepBeginsLine); };
    r.after_poll = [] { mark(kStepReturnedLine); };
    (void)start_a_send_in_to_app_then_run_the_io_context(f, sess, r);
    std::exit(r.entered ? 0 : 3);
    // NOLINTEND(concurrency-mt-unsafe)
}

// ── NC-16, second arm: a waiting close that resumes inside the callback that started it ──

// direct_executor, attested, over the bare io_context executor. The peer's 35=D is
// delivered from the statement; its fromApp starts a terminal close and then runs the
// io_context, so the close resumes after its wait with fromApp on the stack.
// Exit codes: 2 = setup failed; 3 = fromApp never ran; 0 = the callback's loop
// returned without an abort.
[[noreturn]] void run_the_io_context_inside_from_app_after_starting_a_close() {
    Fixture f{ExecKind::io_context};
    f.direct_executor = true;
    Session sess{f.engine, f.cfg()};
    // std::exit reports this death-test child's verdict as its exit code.
    // NOLINTBEGIN(concurrency-mt-unsafe)
    if (!f.open_to_active(sess)) std::exit(2);
    const auto ex = sess.executor().underlying();
    bool entered = false;
    SendOutcome inbound;
    SendOutcome close_op;
    f.app->on_from_app = [&] {
        if (entered) return;
        entered = true;
        asio::co_spawn(ex, sess.close(close_mode::terminal), record_into(close_op));
        mark(kStepBeginsLine);
        std::size_t polled = 0;
        while (polled < kPollBound && f.ioc.poll_one() != 0) ++polled;
        mark(kStepReturnedLine);
    };
    const auto order = peer_frame("D", 2,
                                  "11=PEER-1\x01"
                                  "54=1\x01"
                                  "55=AAPL\x01");
    asio::co_spawn(ex, sess.on_inbound_frame(std::span<const std::byte>{order}),
                   record_into(inbound));
    (void)fixpp::test_support::pump_until(
        f.ioc, [&] { return inbound.done && close_op.done; }, std::chrono::seconds{5},
        fixpp::test_support::kPumpSlice, "CallbackGuard::poll_inside_from_app");
    std::exit(entered ? 0 : 3);
    // NOLINTEND(concurrency-mt-unsafe)
}

}  // namespace
#endif  // !NDEBUG

// NC-9 (a). A first thread is inside; a second enters after a handshake. This shows
// that the second thread's entry is detected. It does not show that the detection is
// free of a data race: the handshake orders the first thread's write before the
// second thread's read, for ThreadSanitizer as for the hardware, so a token built as
// a plain member passes this cell on every preset. The relaxed-flag cell below,
// which runs under ThreadSanitizer only, is the witness of the token's atomicity.
TEST(CallbackGuard, ASecondThreadsEntryDies) {
#ifdef NDEBUG
    GTEST_SKIP() << "the owner token's assertion is compiled out under NDEBUG";
#else
    EXPECT_DEATH(enter_from_a_second_thread_while_a_first_is_inside(false),
                 ::testing::HasSubstr(kOwnerTokenText));
#endif
}

// NC-9 (b). The first thread has entered a nested scope and left it; its outer scope
// is still live when the second thread enters. The line the first thread prints
// after its nested scope ended is part of the match, so a death at the nested entry
// itself does not pass.
TEST(CallbackGuard, ASecondThreadsEntryDiesAfterANestedScopeEnded) {
#ifdef NDEBUG
    GTEST_SKIP() << "the owner token's assertion is compiled out under NDEBUG";
#else
    EXPECT_DEATH(enter_from_a_second_thread_while_a_first_is_inside(true),
                 ::testing::AllOf(::testing::HasSubstr(kLeftNestedScopeLine),
                                  ::testing::HasSubstr(kOwnerTokenText)));
#endif
}

// NC-9 (c). Control: one thread enters a nested scope, leaves both, and enters
// again, and no assertion fires.
TEST(CallbackGuard, NestedEntryOnOneThreadPasses) {
#ifdef NDEBUG
    GTEST_SKIP() << "the guard's assertions are compiled out under NDEBUG";
#else
    EXPECT_EXIT(enter_nested_leave_both_and_enter_again(), ::testing::ExitedWithCode(0), "");
#endif
}

// NC-9 (d). The second thread's entry dies at the owner token's assertion, and the
// detection itself draws no ThreadSanitizer report. The child is a fresh process
// (the threadsafe style), so no thread of this binary's other cells is in it.
TEST(CallbackGuard, ASecondThreadsEntryDiesWithNoDataRaceOnTheToken) {
#if defined(B41_BUILT_WITH_TSAN) && !defined(NDEBUG)
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_DEATH(enter_from_a_second_thread_ordered_by_a_relaxed_flag_alone(),
                 ::testing::AllOf(::testing::HasSubstr(kOwnerTokenText),
                                  ::testing::Not(::testing::HasSubstr("ThreadSanitizer"))));
#else
    GTEST_SKIP() << "needs ThreadSanitizer and a build with assertions";
#endif
}

// NC-19, the dispatch arms. The fed frame is in sequence, so its arm reaches the
// parse over the session's buffer, with the feeding callback on the stack.
TEST(CallbackGuard, AFrameFedFromToAppDies) {
#ifdef NDEBUG
    GTEST_SKIP() << "the parse-site assertion is compiled out under NDEBUG";
#else
    EXPECT_DEATH(
        feed_a_frame_from_inside_a_callback(FedFrom::to_app, FedFrame::next_expected_application),
        died_inside_the_step_at(kParseSiteText));
#endif
}

TEST(CallbackGuard, AFrameFedFromToAdminDies) {
#ifdef NDEBUG
    GTEST_SKIP() << "the parse-site assertion is compiled out under NDEBUG";
#else
    EXPECT_DEATH(
        feed_a_frame_from_inside_a_callback(FedFrom::to_admin, FedFrame::next_expected_application),
        died_inside_the_step_at(kParseSiteText));
#endif
}

TEST(CallbackGuard, AFrameFedFromOnLogonDies) {
#ifdef NDEBUG
    GTEST_SKIP() << "the parse-site assertion is compiled out under NDEBUG";
#else
    EXPECT_DEATH(
        feed_a_frame_from_inside_a_callback(FedFrom::on_logon, FedFrame::next_expected_application),
        died_inside_the_step_at(kParseSiteText));
#endif
}

// NC-19, the lifecycle arm. The fed frame disconnects the session with no parse over
// the buffer and no emit, so onLogout is entered inside toApp.
TEST(CallbackGuard, OnLogoutEnteredInsideToAppDies) {
#ifdef NDEBUG
    GTEST_SKIP() << "the lifecycle sites' assertion is compiled out under NDEBUG";
#else
    EXPECT_DEATH(feed_a_frame_from_inside_a_callback(FedFrom::to_app,
                                                     FedFrame::next_expected_at_the_maximum),
                 died_inside_the_step_at(kLifecycleEntryText));
#endif
}

// NC-20. The liveness loop's toAdmin is entered inside toApp.
TEST(CallbackGuard, ToAdminEnteredInsideToAppDies) {
#ifdef NDEBUG
    GTEST_SKIP() << "the outbound-entry assertion is compiled out under NDEBUG";
#else
    EXPECT_DEATH(run_the_io_context_inside_to_app_after_the_heartbeat_interval(),
                 died_inside_the_step_at(kOutboundEntryText));
#endif
}

// NC-16, first arm. The abort must come from the deferred path's own assertion,
// inside the callback's loop. If the send went on from there to its own toApp, the
// process would abort with the outbound-entry text, which this cell does not accept.
TEST(CallbackGuard, DeferredSendResumedInsideToAppDies) {
#ifdef NDEBUG
    GTEST_SKIP() << "the deferred path's assertion is compiled out under NDEBUG";
#else
    EXPECT_DEATH(run_the_io_context_inside_to_app_after_starting_a_send(),
                 died_inside_the_step_at(kDeferredSendText));
#endif
}

// NC-16, second arm. The abort must come from the assertion of the close's wait,
// inside the callback's loop. A run in which that assertion does not fire leaves
// through std::exit, which this cell does not accept.
TEST(CallbackGuard, WaitedCloseResumedInsideFromAppDies) {
#ifdef NDEBUG
    GTEST_SKIP() << "the assertion of the close's wait is compiled out under NDEBUG";
#else
    EXPECT_DEATH(run_the_io_context_inside_from_app_after_starting_a_close(),
                 died_inside_the_step_at(kWaitedCloseText));
#endif
}

#ifdef __has_feature
#if __has_feature(address_sanitizer)
#define B41_BUILT_WITH_ASAN 1
#endif
#endif
#ifdef __SANITIZE_ADDRESS__
#define B41_BUILT_WITH_ASAN 1
#endif

// Not a measurement of fixpp: see the file header.
TEST(CallbackSend, DISABLED_MemoryCheckerPositiveControl_UseAfterFree) {
#ifdef B41_BUILT_WITH_ASAN
    const bool run = true;
#else
    const char* opt_in =
        std::getenv("B41_RUN_UNDER_MEMORY_CHECKER");  // NOLINT(concurrency-mt-unsafe)
    const bool run = opt_in != nullptr && std::string_view{opt_in} == "1";
#endif
    if (!run) GTEST_SKIP() << "not built with AddressSanitizer, and not opted in for a checker";
    // The read of the deleted block is the fault this control plants for the memory checker.
    // NOLINTBEGIN(cppcoreguidelines-owning-memory,clang-analyzer-cplusplus.NewDelete)
    auto* block = new int[4]{1, 2, 3, 4};
    int* volatile dangling = block;
    delete[] block;
    std::printf("[ B41 ] reading a deleted heap block: %d\n", dangling[1]);
    // NOLINTEND(cppcoreguidelines-owning-memory,clang-analyzer-cplusplus.NewDelete)
    std::fflush(stdout);
#ifdef B41_BUILT_WITH_ASAN
    FAIL() << "AddressSanitizer did not stop the read of a deleted heap block.";
#endif
}

// NOLINTEND(modernize-use-std-print)

}  // namespace fixpp::session::test
