# Research: 107 — A peer's Logout below NextNumIn: the reset and the callback

**Base**: `origin/main` `b93b8a28`, where every reading below was made; the branch adds spec commits only. Readings name
symbols, not lines: re-derive each with `codegraph_explore` (`projectPath` = this tree) or `git grep -n '<symbol>'`.
The spec's Clarifications bind every decision here. Decisions are the sections headed D. Points the documents and the engines leave
open are recorded as **orchestrator-ruling candidates** OR-1 to OR-7: the orchestrator confirms or overturns each; none
is an owner ruling. **Status (2026-11-27):** the orchestrator ruled on every candidate under the owner's delegation (the parent
repository's `decisions/speckit/107-too-low-peer-logout-owner-rulings.md`): OR-1 confirmed as ruling R1, OR-2 as R2,
OR-3 and OR-4 as R3, OR-5 as R4 (conditional on quickstart §1's check); R5 overturns OR-6's and OR-7's "keep and file a
follow-up" candidates and folds both into 107 (D5); R6 applies the plan's spec findings to spec.md. **Rulings R7 and R8
(2026-11-27):** R7 defines 107's scope as a class, every received peer Logout that ends the session, enumerated once
below ("The closed enumeration") and decided in D9; R8 removes the Reject after fixpp's own Logout (D10). Where an
earlier decision here and the enumeration differ, the enumeration holds. **Ruling R9 (2026-11-27)** confirms P-1 to
P-3, I-1 and I-2, and settles U-7 and U-9 to U-12: U-7 puts the mark route's `fromAdmin` at receipt, U-11 brings the
validation-off Logout into the class (row E1), and U-10 stays outside it as a limitation. U-8's mechanism is decided
in D11, with the plan's I-3 and its new points U-13 and U-14. **Ruling R10 (2026-11-27)** confirms I-3 (a vetoed
mark's Reject is written after the Logout that acknowledges or claims the mark), keeps U-13 outside the class (as
D11f), and includes U-14: row E2 splits into E2-upper (in the class, E1's route) and E2-lower (outside it, ignored).
The section "T135" below records the point R10 left open: the same PossDup Logout when stage 1 refuses it. **Ruling
R11 (2026-11-28)** settles it as that section's option (A): stage 1 keeps running first. With sequence validation
off, such a Logout above NextNumIn whose OrigSendingTime(122) is missing or unparseable takes row D7's disposition (a
Reject with 373=1; the session stays Active; outside the class), and one whose 122 is later than SendingTime(52)
takes row D4's (a Reject with 373=10, the Logout, the reset under the knob, no `fromAdmin`). Rows D4 and D7 widen;
no row is added.

**Sources, in the owner's order (2026-11-27):**
1. The official FIX documents: FIX Session Layer, November 2020 with errata (FIX-SL), and FIX Session Layer Test Cases,
   June 2020 (FIX-TC), read from text extracted from the local PDFs.
2. Where they do not settle a point and QuickFIX's behaviour has no obvious downside: QuickFIX, C++ first (the drop-in
   target). Local checkouts under `reference-engines/` in the parent repository: quickfix-cpp `v1.16.0` (`2ce8a60`),
   quickfixj `QFJ_RELEASE_3_0_2` (`6334e2d2`), quickfixgo `v0.9.12` (`eff945dd`). Re-derive each with
   `git describe --tags --always` and `git rev-parse --short HEAD` in the checkout.
3. Correctness first; every deviation from QuickFIX goes to B&L (D7).

## Findings that shape the decisions

- **F-1. Arm B records Disconnected inside its helper.** `Session::on_inbound_active_out_of_sequence_`'s Arm B
  (`chk_error == session_seqnum_too_low`) builds the too-low Text and calls `send_ending_logout_`. That helper makes the
  kind `ending_kind::reply` for a 35=5 frame (105 T143c), claims a pending too-high mark, awaits `inbound_logout_leaf_`,
  and, since a reply arms no wait, calls `record_disconnected_unless_already_()` right after the leaf. `onLogout`
  therefore fires inside the helper: any step added after it returns runs after Disconnected and after `onLogout`.
- **F-2. Arm B opens no receipt.** It constructs no `pending_receipt_owner`, so `logout_seen_` stays `none` and no reset
  point is entered. `enter_receipt_reset_point_` asserts (Debug) that a pump frame finds its marker not `none`, and
  `close()` waits only for a receipt whose marker is `pending` (B-104-2). A reset point added to the route needs the
  owner at its entry.
- **F-3. The in-sequence Logout path is the model for every step.** `Session::on_inbound_active_logout_`, in order: the
  receipt owner at entry; a wait armed after Active resolved; in Active, the pending mark claimed, the reply
  (`inbound_logout_leaf_`, kind reply), then the `session_event_sequence_numbers_reset{by_peer_request = false}` event;
  then `fromAdmin` through `parse_and_dispatch_` (a late parse failure releases the receipt and closes; a throw records
  Disconnected and returns `app_callback_threw`; a reject sets `from_admin_rejected` and writes
  `inbound_reject_best_effort_leaf_`'s Reject); then the inbound persist; then `record_disconnected_unless_already_()`;
  then, unless rejected and under `reset_on_logout`, the reset point (cancellation state reset,
  `enter_receipt_reset_point_`, `run_receipt_reset_unit_`). The reply comes before `fromAdmin` there (019 T016's comment,
  "AFTER the FSM acts").
- **F-4. The armed-wait route resets and calls no `fromAdmin`.** `Session::on_inbound_ending_response_` off NextNumIn: the
  receipt owner, the wait resolved, the event, Disconnected, the reset point under the knob; no `fromAdmin` and no reply.
  Pinned by `LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets` (its `expect_response` asserts the reset at
  EOF and `from_admin_logouts` 0 off NextNumIn). Ruling R5 adds `fromAdmin` there for E-1's frame (D5, OR-7).
- **F-5. The reply's own endings on the in-sequence path** (`ResetOnLogout104.ReplyEndings_*`, its `reply_ending` helper):
  a `toAdmin` throw or a failed number assignment returns from the leaf with an error, and no reset is made; a store
  failure or a write failure is discarded by the leaf, and the reset is made. A Logout that does not fit its buffer is
  not built; the leaf returns success and the path goes on.
- **F-6. Who calls `send_ending_logout_` with a frame that may be 35=5.** Re-derive with
  `git grep -n 'send_ending_logout_(' -- src`: Arm B, `resend_gap_deadline_` (the deadline's Logout),
  `on_inbound_active_poss_dup_` (the OrigSendingTime Reject's Logout) and `on_inbound_active_sending_time_reject_`.
  `resend_gap_deadline_` is itself called from the head of `on_inbound_active_out_of_sequence_`, from the PossDup stage-1
  arms (122 absent or unparseable) and from `on_inbound_active_validate_failed_` (re-derive with
  `git grep -n 'resend_gap_deadline_(' -- src`).
- **F-7. The C ABI reaches neither half.** No C setter writes `reset_on_logout`
  (`git grep -n reset_on_logout -- include/fix src/capi` prints nothing; `fixpp_session_config_set_reset_on_logon` is the
  only reset setter), and `CapiApplication` (`src/capi/capi_internal.hpp`) overrides `onLogon`, `onLogout`, `fromApp` and
  `toApp` only, so its `fromAdmin` is the default accept. No C entry point loads TOML (106 F-7). The Python binding wraps
  the C ABI. TOML has the key (`reset_on_logout` in `src/config/scalar_mappers.cpp` and the loader's recognised keys), so a
  TOML-loaded C++ session reaches the reset.
- **F-8. A send from inside `fromAdmin` runs inline.** `Session::send` waits only while `toApp` or `toAdmin` is on the
  stack (brain/components/session.md, the 563/564 rulings, R-1); from `fromAdmin` it runs inline. It is refused with
  `session_invalid_state_for_send` from the Logout owner's set until Disconnected (B-103-14).

## The documents

- **FIX-SL §4.8.1 "Ordered message processing"** (PDF p. 33–34): the session "should be terminated if the incoming
  message MsgSeqNum(34) is less than NextNumIn and PossDupFlag(43) is not set to 'Y', except if the message is the
  SequenceReset(35=4) with the GapFillFlag(123) set to 'N'"; a Logout "should be sent with the Text(58) field set to
  indicate that the value in MsgSeqNum(34) is less than NextNumIn ... and SessionStatus(1409) set to 9 ..., followed by
  terminating the transport layer connection". A Logout is not excepted.
- **FIX-TC §4.5.1, Scenario 2(c)**: the Logout "MsgSeqNum too low, expecting X but received Y", optionally a wait for the
  response "or wait 2 seconds, whichever comes first", then disconnect.
- **FIX-SL §5.4.7** (LFIXT) names its exceptions (a PossDup SequenceReset, a PossDup retransmittable message, a Logon with
  141=Y); a Logout is not one.
- **FIX 4.4 with Errata 20030618, Volume 2** ("Logout", p. 25; test cases 2(f) and 2(g), p. 40): the file
  `fix-44_VOL-2_w_Errata_20030618.pdf`, extracted from the parent repository's
  `research/G19-fix-fpml-iso20022/research/FIX-4.4-Specification-with-20030618-Errata-2573.zip`; Volume 1's SeqNum
  datatype (p. 14) is from the same archive. Pages are counted by form feeds in `pdftotext -layout` output and agree
  with the printed footers ("25 FIX 4.4 with Errata 20030618- Volume 2"). The same directory holds
  `FIX Session Protocol v4.4 Financial Exchange Specification.pdf`, "Version 4.4 Draft #2, March 25, 2003", whose
  pagination differs (the Logout sentence on p. 23, cases 2(f) and 2(g) on p. 38): it is not the edition this bundle
  cites (Gate A round 1, Codex F-9). The FIX Session Layer and Test Case pages above are from
  `FIX_Session_Layer_with_Errata_November_2020.pdf` and `FIX_Session_Testcases_June_2020.pdf`, in the same directory.
- **Silent on** a configured reset on a Logout exchange (an engine knob, not a FIX concept), on application callbacks,
  and on the order between a callback and the reply. The reply is settled by the documents (spec FR-001); the reset, the
  callback and its order are not, and fall to the owner rule's second step.

## The engines

One row per engine, one column per observable, for a peer Logout below NextNumIn, no 43=Y, logged on.

| Engine | Sequence check | `fromAdmin` runs | Reply | NextNumIn | ResetOnLogout reset | Disconnect | `fromAdmin` rejects | `fromAdmin` throws anything else |
|---|---|---|---|---|---|---|---|---|
| QuickFIX C++ (`Session::nextLogout`, `Session::verify`, `Session::next(const Message&, ...)`) | skipped: `verify(logout, false, false)` | inside `verify` (`fromCallback`, after its `try`), **before** the reply | `generateLogout()`, no Text | advanced (`incrNextTargetMsgSeqNum`) | yes (`m_state.reset`) | yes | a field exception leaves `nextLogout` before its reply, reset and disconnect; `next`'s catch writes a Reject (FieldNotFound 373=1, IncorrectDataFormat 373=6, IncorrectTagValue 373=5) and the session stays logged on. `RejectLogon` instead draws a Logout with its text and a disconnect, no Reject | propagates out of `Session::next`, whose catch list has no handler for it: no reply, no reset, no disconnect in the session |
| QuickFIX/J (`Session.nextLogout`, `Session.verify`, `Session.next(Message, boolean)`) | skipped: `verify(logout, false, false)` | inside `verify` (`fromCallback`, after its `try`), **before** the reply | `generateLogout(logout)`, no Text | advanced only when it equals the expected number (QFJ-750) | yes (`resetState`) | yes | `next`'s catch: `handleExceptionAndRejectMessage` writes a Reject for a non-Logon type; no reply, no reset, no disconnect. `RejectLogon`: a Logout (when `isLogoutBeforeDisconnect`) and a disconnect | rethrown by default; with `RejectMessageOnUnhandledException` a Reject 373=99 (QFJ-572) |
| QuickFIX/Go (`inSession.handleLogout`, `session.verifySelect`, `inSession.processReject`) | skipped: `verifySelect(msg, false, false, true)` | inside `verifySelect` (`verifyMsgAgainstAppImpl`, then `fromCallback`), **before** the reply | `sendLogoutInReplyTo`, no Text | not advanced (with ResetOnLogout the reset returns first; without it `checkTargetTooLow` returns before the increment) | yes (`dropAndReset`) | yes (`latentState`) | `processReject`'s default arm: `doReject` and `IncrNextTargetMsgSeqNum`, the session stays in session; no reply, no reset | not applicable (Go reports by return value) |
| fixpp at `b93b8a28` | applied: too low (Arm B) | not called | the too-low Logout with Text (FIX-SL §4.8.1) | not advanced | **no** | yes, after the write (105) | not reached | not reached |

What the three engines share: no too-low check for a Logout, `fromAdmin` before the reply, a plain reply, the reset under
the knob, and a rejecting `fromAdmin` that draws a Reject and keeps the session logged on.

**The routes ruling R5 adds (OR-6, OR-7).** Read from the same checkouts; symbols, not lines.

| Observable | QuickFIX C++ | QuickFIX/J | QuickFIX/Go | fixpp at `b93b8a28` | fixpp after 107 |
|---|---|---|---|---|---|
| A peer Logout above NextNumIn, no 43=Y, a resend outstanding: dispatch | `Session::next` sends every 35=5 to `nextLogout`; `verify(logout, false, false)` checks no number | `Session.next` to `nextLogout`; `verify(logout, false, false)` | `resendState.FixMsgIn` delegates to `inSession.FixMsgIn`, then `handleLogout`; `verifySelect(msg, false, false, true)` | before the deadline the 103 mark or the immediate acknowledgement; at it, the deadline's Logout | unchanged dispatch |
| its `fromAdmin` | called, before the reply | called, before the reply | called, before the reply | no (103 Risk R8) | yes (ruling R7 lifts R8; enumeration D8b) |
| its ResetOnLogout reset | yes (`m_state.reset`) | yes (`resetState`) | yes (`dropAndReset`) | at the acknowledgement yes; **at the deadline no** | yes, at the deadline too |
| A peer Logout after the engine's own Logout: reply | none (`m_state.sentLogout()`) | none (`state.isLogoutSent()`) | none (`logoutState.FixMsgIn` delegates to `inSession.FixMsgIn`; `IsLoggedOn` false) | none | none |
| its `fromAdmin` | called at any number (`verify` before the `sentLogout` test) | called at any number | called at any number (`verifySelect` → `verifyMsgAgainstAppImpl` → `fromCallback`) | at NextNumIn only | at any number but a PossDup one below NextNumIn, with validation on or off (rulings R5, R7; enumeration C1 to C7) |
| its reset | yes | yes | yes | yes | yes, unless `fromAdmin` rejects or throws, or MsgSeqNum(34) is missing, unparseable or 0 (enumeration C6) |
| a rejecting `fromAdmin`, the engine's own Logout already sent | a Reject (`Session::next`'s catch list); stays in its logout state | a Reject (`handleExceptionAndRejectMessage`) | a Reject (`processReject`) | the best-effort Reject at NextNumIn (unpinned) | no Reject (ruling R8, D10) |

## The closed enumeration of received-Logout routes (ruling R7)

**The closed enumeration: a later finding is checked against it, not added to scope.** A finding that
names a route not below means this table missed a row; a finding about a row below is decided by that
row's "After 107" and "Exception" cells.

Every route on which fixpp receives a peer Logout (35=5) at `b93b8a28`, read from source (symbols,
not lines). Re-derive the dispatch: `on_inbound_frame` → `on_inbound_active_` (LogonReceived and
Active) or `on_inbound_cold_` (NotConnected, LogonSent, LogoutSent, Disconnected); every MsgType 5
test with `git grep -n '"5"' -- src include`; every pending-mark claim with
`git grep -n claim_peer_logout_none_ -- src include`; every ending write with
`git grep -n 'enter_ending_write_(' -- src`. Inside `on_inbound_active_` the order is: the 103
acking drain, the header-fault and garble dispositions, the validate gate (a Logout is exempt from
the validator but not from `refuse_active_frame_`), the BeginString and CompID checks, the response
test (an ending wait armed after Active), the MsgSeqNum-0 ending, the too-high arm, the PossDup stage 1,
`check_inbound`, then the Logout arm. A Logout is exempt from the SendingTime check (I-5), so no route
turns on SendingTime.

Columns: **Ends on it** says whether the received Logout itself ends the session (the class of R7);
"Today" and "After 107" list, in order: what fixpp writes; `fromAdmin` (fA); the
`sequence_numbers_reset{by_peer_request = false}` event (ev); Disconnected with `onLogout` when the
session had logged on (D); the reset under `reset_on_logout` (R, after D, so `onLogout` sees the
pre-reset numbers); NextNumIn advanced (adv); when the connection closes. "Reject on reject" is what a
rejecting `fromAdmin` draws. QuickFIX readings: C++ `v1.16.0` (`2ce8a60`), QuickFIX/J
`QFJ_RELEASE_3_0_2` (`6334e2d2`), QuickFIX/Go `v0.9.12` (`eff945dd`), in `reference-engines/` of the
parent repository; the three call `fromAdmin` inside `Session::verify`, `Session.verify` and
`session.verifySelect` (`fromCallback`), before any reply, wherever their `verify` runs.

| # | Route: state · frame class · knob · timing | Ends on it | Today at `b93b8a28` | After 107 (R1–R8) | QuickFIX C++ · J · Go | Exception (reason) |
|---|---|---|---|---|---|---|
| A1 | NotConnected (acceptor): the first frame is a well-formed Logout | no session exists | nothing written; no fA, ev, R; D; closed | unchanged | C++ and J: `validLogonState` is false, `verify` throws, disconnect, no callback; Go: `logonState.FixMsgIn` refuses a non-Logon, `latentState` | **yes, both halves:** the Logon must be the first message (FIX-SL §4.8.8 Table 3, p. 39); there is no session to end; the engines agree |
| A2 | LogonSent (initiator), arm S: a Logout past the arm's guards, identity admitted, `reset_on_logout` on; today MsgSeqNum(34) is not read; after 107 34 and 43 are read to classify the frame (ruling R13) | yes | nothing written; no fA, no ev; D; R; no adv | **fA once, then D, then R** unless fA rejected or threw; *(ruling R13)* the frame class decides the reset and fA only: 34 missing, unparseable or 0: D, no fA, no R (P-1); 43=Y below NextNumIn (any 122: no stage 1 runs here): D, R, no fA (P-2); the arm ends on the frame as today; reject on reject: **no Reject** (U-9, ruling R9), no R; throw: `app_callback_threw`, no R; late parse failure: close, no R | C++ and J: `validLogonState` admits a Logout after `sentLogon`; `nextLogout`: fA, a reply Logout, reset, disconnect (J advances only in sequence, QFJ-750); Go: `logonState.FixMsgIn` refuses any non-Logon, no fA, no reset | none for the class's first row. No reply stays (104 DQ-9, FIX-TC 1B(e)); Go is not followed for fA (C++ is the drop-in target, owner rule). *(Ruling R13:)* the frame classes of decision D9 hold here as on every route; C++ and J classify neither field for a Logout, so P-1's and P-2's departures extend to this row |
| A3 | LogonSent, the same Logout, `reset_on_logout` off | yes | `interpret_logon` refuses it as a non-Logon: D; no gate | **arm S's branch runs whatever the knob:** the mTLS gate, **fA**, D; no R (knob off); *(ruling R13)* a frame whose 34 is missing, unparseable or 0, or 43=Y below NextNumIn: D, no fA | as A2, without the reset | none |
| A4 | LogonSent, mTLS identity not authorised | yes | knob on: D, the gate's event (`session_event_compid_authorization_failed`, emitted by `logon_identity_admitted_`; not the sequence-reset event), no R; knob off: D, no event (A3) | either knob: D, the gate's event; no fA, no R. The event reports the refusal and changes no state, as the gate already emits it under the knob at the base and in both roles' Logon arms (106 D1), so B-106-1's "changes nothing" holds | no mTLS identity gate in QuickFIX; the CompID check of `verify` (C++, J) and `checkCompID` (Go) refuse a wrong CompID before fA | **yes, both halves:** an unauthorised identity's frame changes nothing (B-106-1, 106 D1); the gate precedes ruling R13's classification |
| A5 | NotConnected or LogonSent: a frame carrying 35=5 that the arm refuses before reading it as a Logout (a header fault, `establishment_frame_refused_`); any state: a garbled frame, or a superseded Logon arm (`logon_arm_superseded_`) | ends by the refusal, or not at all | D (or nothing: garbled, superseded, LogoutSent's D-9) | unchanged | not comparable (the parse differs) | **yes, both halves:** not a readable Logout (092 contract C-2; 099, 101); a superseded arm's end is the close() or stop that superseded it |
| A6 | Disconnected, fixpp's wait armed before Active (fixpp refused a Logon with a Logout): the peer's Logout | no: the session ended at fixpp's refusal | the wait ends; nothing delivered, advanced or reset | unchanged | no wait: C++ `RejectLogon` → `generateLogout`, `disconnect`; Go `shutdownWithReason` | outside the class |
| A7 | LogoutSent (fixpp's `close(graceful)` Logout sent): the peer's Logout; today any 34 ends the wait; no CompID or SendingTime check (104 DQ-14); after 107 34 and 43 are read to classify the frame (ruling R13) | yes | nothing written; no fA, no ev; D; R; no adv; phase 1 woken | **fA once, then D, then R** unless fA rejected or threw; *(ruling R13)* the frame class decides the reset and fA only: 34 missing, unparseable or 0: the wait ends, D, phase 1 woken, no fA, no R (P-1); 43=Y below NextNumIn (any 122: no stage 1 runs here): the wait ends, D, R, phase 1 woken, no fA (P-2); whatever its 34 and 43, the frame ends the wait (104 DQ-14's ending); reject on reject: **no Reject** (R8: fixpp is the logout initiator; I-1, confirmed by R9), no R; throw: `app_callback_threw`, no R; late parse failure: close, no R | C++: fA in `verify`, "Received logout response", advance, reset, disconnect; J the same (QFJ-750); Go: `logoutState.FixMsgIn` → `inSession.handleLogout` → `verifySelect` → `fromCallback`; no reply (`IsLoggedOn` false); `dropAndReset` | none for the class's first row. *(Ruling R13:)* the frame classes of decision D9 hold here as on every route; QuickFIX classifies neither field for a Logout, so P-1's and P-2's departures extend to this row |
| B1 | Active or LogonReceived: BeginString differs, or the CompIDs differ with `check_comp_id` on | yes, silently | `end_session_silently_`: nothing written; D | unchanged | C++ and J process a Logout whose BeginString differs (`UnsupportedVersion` catch → `nextLogout`); CompIDs: C++ and J `doBadCompID` (Reject, Logout), Go `checkCompID` and `checkBeginString` → `processReject`; no fA on a CompID mismatch | **yes, both halves:** a frame failing the session's identity checks is not this peer's Logout (the rule of B-106-1, a correctness ground); departure from C++ and J for BeginString, recorded. The silent ending (no Logout) is a pre-existing departure from FIX-TC 2(i) (p. 9), unchanged, as D3 discloses §4.5.3's; filed as fixpp#738 (batch B106; ruling R14) |
| B2 | Active: the validate gate refuses the Logout (`refuse_active_frame_`, e.g. two MsgTypes) | no | a Reject; stays Active | unchanged | not comparable | outside the class |
| B2a | Active or AwaitingResend at or past the gap deadline: the validate gate refuses the Logout (`refuse_active_frame_`, e.g. two MsgTypes); `on_inbound_active_validate_failed_` runs `resend_gap_deadline_` before its Reject *(ruling R30 (5); tasks T010's finding)* | no: the deadline ends the session | the deadline's Logout (Text) through `send_ending_logout_`, kind reply (the frame's MsgType is 5); no Reject; no fA, ev, R; D; EOF at once | unchanged | not comparable | outside the class: the session is ended by the gap deadline, not by the received Logout, as U-13 and D11f (ruling R30 (5)); pinned by the [control] `Outside107.B2a_ValidateRefusedLogoutAtTheGapDeadline_DeadlineEndingNoFromAdminNoReset` (`session_107_tests`) |
| B3 | Active: the validate gate's late parse failure | yes, by the close | `close_on_late_parse_failure_` | unchanged | not comparable | **yes, both halves:** unparseable (092 C-6, B-092-6) |
| C1 | Active, fixpp's ending wait armed (`on_inbound_ending_response_`): at NextNumIn, `check_inbound` passes, any 43 | yes | no reply (owner set); ev; fA; persist (adv); D; R unless fA rejected or threw; reject on reject: the best-effort Reject (no cell pins it, U-6) | reject on reject: **no Reject** (R8); otherwise unchanged | all three: fA at any number (C++ `verify` before the `sentLogout()` test; J before `isLogoutSent()`; Go `logoutState` → `inSession`), no reply, reset | none |
| C2 | armed, at NextNumIn = `seqnum_max` (`check_inbound` refuses: overflow) | yes, by the internal ending | silent D, the error returned; no fA, R | unchanged | not comparable | **yes, both halves:** the number cannot be consumed (092 FR-019), an internal ending, not the Logout's processing |
| C3 | armed, below NextNumIn, no 43=Y, 34 valid, validation on | yes | no reply; ev; **no fA**; D; R; no adv | **+ fA** after ev, before D (FR-009); reject on reject: **no Reject** (R8), no R; throw or late parse failure: no R | all three: fA, no reply, reset | none |
| C4 | armed, above NextNumIn, any 43, 34 valid, validation on | yes | as C3 today | **+ fA** (R7 lifts 103 Risk R8); endings as C3 | all three: fA, no reply, reset | none |
| C5 | armed, below NextNumIn, 43=Y (any 122), either knob | yes | as C3 today | unchanged: R; **no fA** | all three: fA (C++ and Go check no 122 on a Logout; J's `validatePossDup` checks 122 first), reset | **yes, fA only:** a PossDup frame below NextNumIn is a possible duplicate, which fixpp delivers on no route (021 data-model row 6, admin PossDup ignored; FIX-SL §4.8.7, p. 39: "should be ignored when a message with the same MsgSeqNum(34) was previously processed"); applies to D6 and D8d too (P-2, confirmed by R9) |
| C6 | armed, 34 missing, unparseable or 0 (the response test runs before the MsgSeqNum-0 ending) | yes | no reply; ev; no fA; D; **R** | the wait ends; D; **no ev, no fA, no R** (the reset withdrawn) | 34 missing: with a data dictionary all three Reject it as a missing required header field before `nextLogout` and stay logged on (C++ `DataDictionary::validate` → `checkHasRequired`; J `DataDictionary.validate` under `validateIncomingMessage`; Go its `Validator`), no fA, no reset; 34 = 0: all three process it (C++ reads no 34 in `nextLogout`'s `verify`; J's QFJ-750 `getInt` reads 0 and skips the advance; Go's `handleLogout` resets before its number checks): fA, reset | **yes, both halves:** missing: "a serious application error" that terminates the connection (FIX-SL §4.5.3, p. 27); 0 or unparseable: not a valid MsgSeqNum (FIX 4.4 Vol. 1, p. 14, "SeqNum: … Value must be positive"), which is why fixpp's MsgSeqNum-0 ending exists (D3); the frame is not processed as a Logout; departure from all three for 34 = 0, recorded (P-1, confirmed by R9) |
| C7 | armed, validation off, off NextNumIn: below without 43=Y, or above with any 43; 34 valid | yes | as C3 today | **+ fA** (R7: "the validation-off armed route"); endings as C3 | all three: fA, reset | none |
| D1 | Active, no ending in progress: at NextNumIn, no 43=Y, or 43=Y with a valid 122 (`on_inbound_active_logout_`) | yes | the reply Logout; ev; fA; persist (adv); D; R unless fA rejected or threw; reject on reject: the best-effort Reject after the reply | unchanged (R2's model) | fA before the reply (104 DQ-13), reply, reset | none |
| D2 | Active: at NextNumIn, 43=Y, 122 missing or unparseable (stage 1, Arm C or RC#1; the deadline never fires at NextNumIn) | no | a Reject (371=122, 373=1), the number consumed; stays Active | unchanged | C++ and Go check no 122 on a Logout and process it; J's `validatePossDup` (QFJ-703) | outside the class |
| D3 | Active: 34 missing, unparseable or 0 (the MsgSeqNum-0 ending, ahead of the too-high arm and stage 1) | yes, silently | `end_session_silently_`: nothing written; D | unchanged | as C6 | **yes, both halves:** as C6 (for a missing 34 fixpp sends no Logout with Text, which §4.5.3 asks for: a pre-existing departure from the document, unchanged) |
| D4 | Active: 43=Y, 122 later than 52 (stage 1, Arm D), at or below NextNumIn, or above it with sequence validation off (ruling R11) (above it with validation on the too-high arm runs first, unless a resend is outstanding) | yes | a Reject (371=122, 373=10), then the Logout (kind reply, no wait); consumed at NextNumIn only; D; no fA, ev, R | the Reject, the Logout, **ev, D, R**; **no fA** | C++ and Go check no 122 on a Logout (no `doPossDup` without `checkTooLow`) and process it: fA, reply, reset; J's `validatePossDup` writes a Reject and a Logout and returns before `fromCallback` and the reset | **yes, fA only:** fixpp Rejected the frame, and a Reject is for "a message ... received but [that] cannot be properly processed" (FIX-SL §9.4, p. 65); R7 names this route for the reset; fixpp resets where J does not, recorded (P-3, confirmed by R9) |
| D5 | Active or AwaitingResend before the gap deadline: below NextNumIn, no 43=Y, validation on (Arm B) | yes | the too-low Logout (Text), kind reply; no fA, ev, R; D; no adv; EOF at once | the too-low Logout; **ev; fA; D; R** unless fA rejected or threw; reject on reject: a Reject after the Logout (R2: fixpp's Logout is the response); *(ruling R19)* a pending too-high mark claimed at entry, its veto read: a vetoed mark gets **no R**, its Reject (45 = S) after the Logout; EOF at once (FR-001 to FR-004) | no too-low check: a plain reply, fA before it, reset (C++ advances, J in sequence only, Go not) | none (the reply is FIX-SL §4.8.1's, a recorded departure) |
| D6 | before the deadline: below NextNumIn, 43=Y, valid 122 (021 row 6) | no | ignored; stays Active | unchanged | processed (no number check for a Logout): fA, reply, reset, disconnect | outside the class (FIX-SL §4.8.7; departure recorded) |
| D7 | before the deadline: below NextNumIn, or above NextNumIn with validation off (ruling R11) or with validation on and a resend outstanding (the too-high arm is skipped then; step 9 audit), 43=Y, 122 missing or unparseable (Arm C or RC#1) | no | a Reject, not consumed; stays Active | unchanged | as D2 | outside the class |
| D8a | AwaitingResend at or past the gap deadline (the frame does not advance NextNumIn, no wait armed): below NextNumIn, no 43=Y | yes | the deadline's Logout (Text), kind reply; no fA, ev, R; D; EOF at once | the deadline's Logout; **ev; fA; D; R** (D5 of this research); *(ruling R19)* a pending mark claimed as on D5 | no gap deadline: as D5 | none |
| D8b | at the deadline: above NextNumIn, no 43=Y, or 43=Y with a valid 122 (`check_inbound`'s refusal while a resend is outstanding) | yes | as D8a today | the deadline's Logout; **ev; fA (R7); D; R (FR-008)**; *(ruling R19)* while a too-high mark is pending (the frame is then D12's too): **no fA** (row D12's rule: the mark's receipt delivered the too-high Logout), the mark claimed with its veto read (a vetoed mark: no R, its Reject (45 = S) after the deadline's Logout) | no gap deadline: fA, plain reply, reset | none |
| D8c | at the deadline: 43=Y, 122 missing or unparseable (stage 1's deadline call, before its Reject) | yes | as D8a today | the deadline's Logout; **ev; D; R**; no fA | as D2 | **yes, fA only:** stage 1 refuses the frame (it draws the Reject when the deadline has not passed; FIX-SL §9.4) |
| D8d | at the deadline: below NextNumIn, 43=Y, valid 122 (the deadline precedes the PossDup ignore) | yes | as D8a today | the deadline's Logout; **ev; D; R**; no fA | processed: fA, reset | **yes, fA only:** a possible duplicate (as C5) |
| D9 | above NextNumIn (any 43; the too-high arm, or route (b) while a resend is outstanding) acknowledged at once: `logout_disconnect_timeout_ms` 0, no clock, a Logout of fixpp in flight, or closing or stopped (`on_inbound_active_too_high_logout_` → `acknowledge_peer_logout_`) | yes | the plain reply (none when a Logout is in flight); ev; no fA; D; R; no adv | **+ fA** after the reply and ev, before D (R7, R1's order); reject on reject: a Reject after the reply, **none when fixpp's own Logout was the one in flight** (R8); no R; throw: `app_callback_threw`, no R | fA before the reply, reply, reset | none |
| D10 | above NextNumIn, the 103 mark set (T > 0, a clock, no Logout in flight, not closing): fixpp's ResendRequest when none is outstanding; the bound acknowledges when NextNumIn passes S or at T | yes, at the acknowledgement | at the acknowledgement: the plain reply; ev; no fA; D; R; no adv | **+ fA at receipt** (R7; U-7, ruling R9; decision D11): after the mark is set, so B-103-7 refuses a send from it, and before fixpp's ResendRequest; at the acknowledgement the plain reply, ev, D, R unless fA rejected; reject on reject: the mark carries the veto, and the best-effort Reject follows the acknowledging Logout (R2; I-3); throw: `app_callback_threw`, the mark cleared, no bound, nothing written; late parse failure: the close, the mark cleared | no bounded recovery: fA, a plain reply at once, reset | none (the bounded recovery is 103's recorded departure) |
| D11a | a pending mark claimed by a later frame's ending through `send_ending_logout_` (Arm B on a too-low non-Logout frame, the gap deadline, Arm D, the SendingTime Reject's Logout) | yes: fixpp's Logout is the acknowledgement (103 D4.6) | fixpp's Logout, no wait (claimed, 105 C-2.8); D; **no R** (104 DQ-12); no fA | that ending's Logout; D; **R** unless the mark carries `fromAdmin`'s veto (R7; the mechanism is decision D11, U-8), *(R27, R28)* once the claiming Logout has its MsgSeqNum; fA at receipt (U-7, R9); a vetoed mark: R2's Reject after that ending's Logout (I-3) | reset at receipt | none |
| D11b | a pending mark claimed by `close(graceful)` | yes, as D11a | close's Logout; LogoutSent; no confirmation follows (the peer's Logout came first); D at close's grace; **no R** | as D11b today, **+ R** at close's D unless the mark carries the veto (decision D11; *(R27, R28)* once the claiming Logout has its MsgSeqNum); fA at receipt (U-7, R9); a vetoed mark: R2's Reject after close's Logout (I-3); where close writes no Logout of its own (a close escalated before phase 1, or a Logout already in flight), data-model E-13's D11b row | reset at receipt | none |
| D11c | a pending mark claimed by the liveness give-up (an unanswered TestRequest) | yes, as D11a | the give-up's Logout; D; **no R** | **+ R** at the give-up's D unless vetoed (decision D11; *(R27, R28)* once the claiming Logout has its MsgSeqNum); fA at receipt (U-7, R9); a vetoed mark: R2's Reject after the give-up's Logout (I-3) | reset at receipt | none |
| D11d | the bound's own claim refused (`logout_in_flight_` at its claim): the mark cleared, the Logout in flight owns the end | yes, as D11a | that ending's D; **no R** | **+ R** at that ending's D unless vetoed (decision D11: the owed reset is handed to the Logout in flight; *(R27, R28)* once that Logout has its MsgSeqNum); fA at receipt (U-7, R9); a vetoed mark: R2's Reject after the Logout in flight (I-3: the mark was set before it, so the peer's Logout came first) | reset at receipt | none |
| D11e | a pending mark claimed by the peer's in-sequence Logout (`on_inbound_active_logout_`'s claim) | the in-sequence Logout's | D1's route | D1's route, and *(ruling R16)* the claim reads the mark's veto: a vetoed mark gets **no R**, the session ends; the resent Logout's own fA stands (fA 2 in all, R10's re-pin); the veto's Reject (45 = S) after fixpp's confirming Logout, and **at most one Reject per MsgSeqNum** (none more when the resent Logout's `fromAdmin` also rejects); unvetoed: unchanged (D1) | — | — |
| D11f | a pending mark when `close(terminal)`, `Engine::stop()` or the transport's end (peer EOF, read error) ends the session; the transport reinstall clears the mark afterwards | no: the terminal close, the stop or the transport ends it | no Logout of fixpp; D at teardown; no R | the numbers kept, as today; **+ fA at receipt** (U-7, R9: delivered before the session knows how it ends); no owed reset (decision D11) | reset at receipt | outside the class: no acknowledgement of the Logout happens, an abnormal termination (FIX-SL §4.6, p. 29: "Termination by other means should be considered an abnormal condition"), and 104 RR-2 retired teardown resets for `reset_on_logout`; departure recorded |
| D12 | a second too-high Logout while the mark is pending | no: the first's route owns the end | ignored | unchanged: no fA (the receipt's fA runs only where the mark is set, decision D11); *(ruling R19)* at the gap deadline the frame is D8b's too and ends the session there: D8b's ending, with no fA | — | outside the class |
| D13 | any Logout while the 103 bound is acking | no: the acknowledgement in progress owns the end | drained at `on_inbound_active_`'s head | unchanged | — | outside the class |
| D14 | Active, the liveness give-up's Logout being written (`ending_in_progress_`; kind r1, which arms no wait): (i) at NextNumIn; (ii) above, not at the deadline; (iii) below without 43=Y, or any frame at the deadline | (i), (ii) yes; (iii) no: the give-up's D ends it | (i) D1's route, the leaf writing none; (ii) D9's immediate acknowledgement; (iii) `send_ending_logout_` absorbs it (W-8): nothing; no fA, R | (i) and (ii): as D1 and D9 after 107, and reject on reject: **no Reject** (R8: the give-up's Logout is fixpp's own); (iii) unchanged | not comparable (no give-up ending in QuickFIX) | (iii) outside the class: the end was decided by the give-up before the frame (105 C-2 W-8); the gap against (i) is U-10, ruled by R9: outside the class, recorded as limitation L-107-1 (D7) |
| D15 | Active during `close(graceful)`'s phase 1, its Logout in flight (close uses no 105 wait, so nothing is absorbed): at NextNumIn; below without 43=Y; above | yes | D1's, D5's (the leaf writing none) and D9's routes | as D1, D5 and D9 after 107, the leaf writing none; reject on reject: **no Reject** (R8) | C++ and J: their `sentLogout` branch (no reply), fA, reset | none |
| E1 | Active, validation off, out of sequence, no 43=Y, no wait armed (the knob-off arm) | today no; after 107 yes (U-11, ruling R9) | fA; no adv; stays Active | **the session ends** (U-11, R9; decision D11): the plain reply Logout, kind reply, no Text; **ev; fA** after the reply (R1); no adv (028 S4); **D; R** unless fA rejected or threw; reject on reject: R2's Reject after the reply, none when fixpp's own Logout was in flight (R8); throw: `app_callback_threw`, no R; late parse failure: the close, no R | no number check for a Logout: fA, reply, reset, disconnect | none (U-11, R9: a peer's Logout that leaves the session Active is a correctness defect; QuickFIX ends it) |
| E2-upper | Active, validation off, above NextNumIn, 43=Y past stage 1, no wait armed | today no; after 107 yes (U-14, ruling R10) | ignored (the PossDup arm precedes the knob-off arm); stays Active | **the session ends** as E1 (U-14, R10; decision D11): the plain reply Logout, kind reply, no Text; **ev; fA** after the reply (R1); no adv; **D; R** unless fA rejected or threw; E1's reject, throw and late-parse endings | processed (no number check for a Logout): fA, reply, reset, disconnect; J after `validatePossDup` passes | none (U-14, R10: validation off means no sequence check, and the frame is a Logout; U-11 read with U-12) |
| E2-lower | Active, validation off, below NextNumIn, 43=Y past stage 1 | no | ignored (the PossDup arm) | unchanged | processed | outside the class: a possible duplicate (FIX-SL §4.8.7, p. 39; P-2); ruling R10 |
| F1 | LogonReceived (the acceptor's Logon arm returned before its Active edge, superseded) | yes | the Active arm's routes; at NextNumIn `on_inbound_active_logout_`'s LogonReceived row: no reply, no ev, fA, persist, D, R | *(Gate A round 1; a reading derived from source, for round 2 to check)* E-1's frame takes the sub-arm, with `on_inbound_active_logout_`'s LogonReceived shape: no reply (`inbound_logout_leaf_` writes in Active only), no ev, **fA**, D with no `onLogout` (`record_state_transition_` fires it only on an edge out of Active), **R** under the knob; during `close(graceful)`'s phase 1 (its Logout in flight) D15's disposition, reject on reject: no Reject (R8). Pinned by tasks T040's cell on the 104 LogonReceived rig (`ResetOnLogout104.LogonReceivedLogoutWhileClosing_ResetOnceByTheArm`) | not comparable | none |

With validation off, a 43=Y Logout above NextNumIn that stage 1 refuses (122 missing, unparseable or later than 52)
is not E2-upper's frame: stage 1 runs before the PossDup and knob-off arms. *(Ruled by R11, option (A) of the section
"T135" below:)* a 122 later than 52 makes it row D4's frame, and a missing or unparseable 122 makes it row D7's.

Routes counted by sequence class collapse where the code does not read the class. *(Ruling R13:)* LogonSent and
LogoutSent (A2, A3, A7) read MsgSeqNum(34) and PossDupFlag(43) only to classify the frame for the reset and
`fromAdmin` (decision D9's table); whatever the class, the frame ends LogoutSent's wait and LogonSent's arm as today
(104 DQ-14), and NextNumIn is not advanced. The response test reads 34 only to split C1 from C2 to C7.

## D1 — Which frames take the new route (FR-001, FR-006)

*(Amended by ruling R7:)* D1 names the frames that leave `send_ending_logout_` for the receipt sub-arm at Arm B and
the deadline site. Which routes get the reset and `fromAdmin` is D9's, over the closed enumeration; the "Nothing else
changes route" list below is superseded by the enumeration's rows (LogoutSent, LogonSent, the 103 mark, the PossDup
deadline and Arm-D routes are now in the class).

**Decision.** The route is taken by a frame that is all of: MsgType(35) 5; refused by `check_inbound` as too low
(`chk_error == session_seqnum_too_low`); PossDupFlag(43) not `Y`; `validate_sequence_numbers` on; and reaching
`on_inbound_active_out_of_sequence_` at either of the two places there that write a Logout for it: the gap deadline at
its head (D5) and Arm B. Ruling R5 adds frames to the same receipt route by construction (D5): a too-high Logout
(no 43=Y, validation on) meeting the deadline at that head, which takes the route without `fromAdmin` (OR-6), and E-1's
frame arriving while fixpp's own ending wait is armed, which gains `fromAdmin` on `on_inbound_ending_response_`'s
off-NextNumIn branch (OR-7). Nothing else changes route:
- a PossDup Logout (43=Y): the PossDup stage, unchanged (FR-006);
- `validate_sequence_numbers` off: the knob-off arm, which already calls `fromAdmin` for an admin frame and stays Active
  (FR-006; re-derive in that arm's `is_admin_msgtype` dispatch); *(superseded for a Logout without 43=Y by ruling R9,
  U-11: it takes the receipt sub-arm, decision D11)*;
- a Logout the validate gate refuses (`on_inbound_active_validate_failed_`): a Reject and Active, as B-103-10's "Not
  covered" states;
- an ending wait armed: `on_inbound_ending_response_`, unchanged except that E-1's frame (below NextNumIn, no 43=Y,
  validation on) now reaches `fromAdmin` on its off-NextNumIn branch (R5, OR-7; D5);
- LogoutSent (`on_inbound_logout_sent_`) and LogonSent (B-104-1's LogonSent point): unchanged;
- a too-high Logout: 103's mark or acknowledgement before the deadline, unchanged; at the deadline, without 43=Y and with
  validation on, the deadline's Logout and then the same receipt route without `fromAdmin` (R5, OR-6; D5);
- a SendingTime or CompID failure: those guards run before `check_inbound` and keep their disposition, as in QuickFIX,
  whose `verify` returns before `fromCallback` there (no `fromAdmin`, no reset).
- While AwaitingResend with the deadline not reached, the frame reaches Arm B as in Active (spec edge case): the same
  route.

**Rationale.** Spec FR-001's predicate and FR-006's list of routes that keep today's behaviour. Keying the change on
`kind == ending_kind::reply` inside `send_ending_logout_` instead would also reset after the OrigSendingTime Reject's
Logout and after the PossDup Logouts at the deadline (F-6), which FR-006 freezes and where QuickFIX calls no
`fromAdmin` for the first. (The too-high Logout at the deadline, which that key would also catch, is ruling R5's and is
routed by D1's explicit terms, D5.)

**Alternatives.** The class-wide key (every peer Logout that draws a reply-kind ending): rejected for that over-reach. A
predicate in `resend_gap_deadline_` alone: misses Arm B.

## D2 — `fromAdmin` runs after the too-low Logout is written (FR-004; brief point b)

**Decision (OR-1 — confirmed, orchestrator ruling R1, 2026-11-27).** The order is the in-sequence path's (F-3): the too-low Logout first, then the event, then
`fromAdmin`, then Disconnected, then the reset point. **This departs from all three engines**, which call `fromAdmin`
before their reply; B&L records it (D7).

**Rationale: the owner rule's "obvious downside" test, applied to QuickFIX's order.**
1. *A send from inside `fromAdmin` would precede the ending Logout.* It runs inline (F-8), and before the Logout's owner
   is set nothing refuses it, so an application frame would be numbered, stored and written after the peer's too-low
   Logout and before fixpp's. With the reply first the owner is set and B-103-14 refuses the send. The session is ending
   by §4.8.1's "should be terminated", and a frame admitted at that point is one the counterparty may never process.
2. *A throwing `fromAdmin` would have to be followed by a write.* FR-004 requires the too-low Logout whatever `fromAdmin`
   does. With `fromAdmin` first, the throw path would still build, number, store and write a Logout after the
   Application contract's "A thrown exception ⇒ the engine terminal-closes the session" (`application.hpp`). No
   `app_callback_threw` path in `session.cpp` writes anything after the throw (re-derive with
   `git grep -n app_callback_threw -- src/session/session.cpp` and read what follows each).
3. *One order for every received Logout that fixpp answers.* The in-sequence path (019 T016) answers first; the too-low
   Logout is the same peer message.

**What the choice costs.** An application ported from QuickFIX C++ that inspects the Logout in `fromAdmin` sees it after
fixpp's answer is on the wire, as it already does for an in-sequence Logout; a rejecting `fromAdmin`'s Reject follows the
Logout (D3).

**Alternatives.** QuickFIX's order: rejected for the two downsides above; ruling R1 settled the choice. `fromAdmin` first with sends deferred while it runs: a new mechanism for one
route; not taken.

## D3 — A rejecting or throwing `fromAdmin` (FR-004; brief point a)

**Decision (OR-2 — confirmed, orchestrator ruling R2, 2026-11-27).**
- **Reject** (`fromAdmin` returns an error): the in-sequence path's best-effort Reject (`inbound_reject_best_effort_leaf_`,
  RefSeqNum(45) the frame's MsgSeqNum), written after the too-low Logout; no reset; Disconnected; the close at the
  frame's exit, as on every ending of this route. NextNumIn is not advanced (FR-003).
- **Throw**: Disconnected and `app_callback_threw`, as on the in-sequence path; no Reject, no reset. The too-low Logout
  was already written (D2), so the termination FR-004 requires holds by construction.
- **Late parse failure** of the frame in `parse_and_dispatch_`: the receipt released, then `close_on_late_parse_failure_`
  (092 C-6), as on the in-sequence path; no reset.

**Rationale.** All three engines draw a Reject for a rejecting `fromAdmin` on a Logout (the table), and so does fixpp's
in-sequence path, so "a Reject: yes" has no dissent. fixpp departs in what follows it: the engines keep the session logged
on, with no reply and no reset (QuickFIX/Go also advances NextNumIn); fixpp ends it, because FIX-SL §4.8.1 requires the
termination for a too-low message, and spec FR-004 fixes that. QuickFIX C++'s `RejectLogon` has no fixpp analogue
(`fromAdmin` reports by return value, `application.hpp`). A Reject after fixpp's own Logout is the in-sequence path's
shipped order (019 FR-005; B-104-1 lists "a `fromAdmin` throw or reject" among the endings before the reset point), and
it is witnessed on the current tree: `ResetOnLogout104.ReceiptEndsBeforeResetPoint_NoReset_FromAdminReject` asserts one
35=3 written after the in-sequence reply, and no reset. The Reject is best-effort: it is refused when a `close()` has
closed the receipt out first (`ResetOnLogout104.CloseOutThenFromAdminReject_*`), and the new route inherits that.

**Alternatives.** No Reject (the Logout already said why): rejected; the application asked for one, every engine sends
one, and the in-sequence path does. The Reject before the Logout: needs D2's rejected order. QuickFIX/J's opt-in QFJ-572
Reject on a throw (`RejectMessageOnUnhandledException`, 373=99): not followed, because fixpp's Application contract
ends the session on a throw ("A thrown exception ⇒ the engine terminal-closes the session", `application.hpp`), as its
in-sequence path does.

## D4 — The reset point, the event and `onLogout` (FR-002, FR-003; brief point c)

**Decision (OR-3 — confirmed, orchestrator ruling R3, 2026-11-27).** The route is a receipt arm in B-104-1's sense:
1. The receipt opens at the route's entry, after the ending-in-progress test (W-8, which absorbs the frame as today),
   with a `pending_receipt_owner` (F-2), so `close()` waits for it as for every other receipt (B-104-2) and
   `enter_receipt_reset_point_`'s assertion holds. The pending too-high mark is claimed, as `send_ending_logout_` claims it;
   *(ruling R19)* the claim reads the mark's veto, so a vetoed mark suppresses step 7 and its Reject (RefSeqNum(45) =
   S) follows step 2's Logout (data-model E-13's sub-arm row). The claim sets no owed reset: step 7 is the reset.
2. The too-low Logout (or the deadline's, D5) through `inbound_logout_leaf_` with kind reply: no wait. Its endings follow
   F-5: a `toAdmin` throw or a failed number assignment ends the receipt before the reset point (no reset); a Logout that
   does not fit, a store failure or a write failure does not (the reset is made). That is the spec's "the reset rule must
   not depend on the write having succeeded", read against B-104-1's reply endings.
3. The `session_event_sequence_numbers_reset{by_peer_request = false}` event, with or without the knob, as B-104-1 states
   the Active arm emits it "on every acknowledged peer Logout"; emitted while the state is still Active, as there.
4. `fromAdmin` (D2, D3).
5. No inbound persist: NextNumIn is not advanced (FR-003; under §4.8.1 the message is not processed).
6. Disconnected through `record_disconnected_unless_already_()`, so `onLogout` sees the numbers from before the reset.
7. Unless `fromAdmin` rejected, and under `reset_on_logout`: the reset point as the in-sequence path writes it
   (cancellation state reset, `enter_receipt_reset_point_`, `run_receipt_reset_unit_`, cancellation state restored). A
   failure of the unit is logged and not retried (104 RT-4), as at the other points.
8. The connection closes at the frame's exit (`release_connection_end_`, 105), so, with no `close()` or `Engine::stop()`
   begun (INV-107-5; ruling R17), the peer reads EOF after the reset, as
   `LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets` pins for the armed route.

**Consequence of F-1.** The route cannot end in `send_ending_logout_`'s own Disconnected, since steps 3 to 7 sit between
the leaf and the Disconnected. The plan names a new sub-arm for it (plan, "Source Code"); `send_ending_logout_` stays the
helper of every other caller.

**Knob off.** Steps 1 to 6 and 8 run; step 7 does not. A knob-off session therefore gains the event and `fromAdmin` for
this frame, where today it has neither: US1 scenario 2's "today's behaviour" holds for the stored numbers only (plan,
spec findings).

**Alternatives.** The event only under the knob: rejected; B-104-1 states it fires "with or without the knob" on the
other acknowledged routes, and FR-002 asks for "the same sequence-reset event those points emit". A reset at teardown
instead of a reset point: superseded by 104 RR-2 (no teardown reset for `reset_on_logout`).

## D5 — The gap deadline and AwaitingResend (spec edge cases; brief point d)

**Decision (OR-4 — confirmed, orchestrator ruling R3, 2026-11-27).** While a resend is outstanding:
- **Before the deadline** the frame reaches Arm B: D4's route with the too-low Text.
- **At or past the deadline** the head of `on_inbound_active_out_of_sequence_` hands the frame to the same sub-arm, whose step 2
  writes the deadline's Logout (its Text(58) and no Reject, unchanged, B-537-2), and D4's other steps apply to it as to
  the too-low Logout: the same receipt and claim (step 1), event, `fromAdmin`, Disconnected and reset point. Which Logout is written depends on the deadline; nothing
  else does.
- **The deadline's other callers** (the PossDup stage-1 arms, the validate gate's Reject site) see frames D1 excludes
  (43=Y, or refused by the validate gate), so they are unchanged.

**Rationale.** Spec edge case: "The reset under the knob and the `fromAdmin` delivery must follow the same rule as Story
1 whichever Logout is written." QuickFIX has no gap deadline; its `nextLogout` resets whatever the number.

**The too-high Logout at the deadline (OR-6 — decided in 107 by orchestrator ruling R5, 2026-11-27, overturning the
"keep and file a follow-up" candidate).** Today a **too-high** peer Logout at the deadline gets the deadline's Logout, no
`fromAdmin` and no reset (`LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` pins it
with `reset_on_logout` set), where the same too-high Logout before the deadline resets at its acknowledgement
(`acknowledge_peer_logout_`, B-103-7, B-104-1) and the armed route resets a Logout at any number.

**Decision.** A frame that is MsgType(35) 5, PossDupFlag(43) not `Y`, refused by `check_inbound` as too high, with
sequence validation on, and that meets the deadline at the head of `on_inbound_active_out_of_sequence_`, takes D4's
receipt route with the deadline's Logout (data-model E-4), and without step 4:
1. the receipt owner at entry, the pending too-high mark claimed (as `send_ending_logout_` claims it), *(ruling R19)*
   its veto read as in D4 step 1;
2. the deadline's Logout (its Text(58), no Reject, kind reply, no wait), with F-5's reply endings;
3. the `sequence_numbers_reset{by_peer_request = false}` event, with or without the knob;
4. ~~no `fromAdmin`~~ *(superseded by ruling R7, which lifts 103 Risk R8:)* `fromAdmin`, after the deadline's Logout
   and the event, with D4 step 4's endings (enumeration D8b); *(ruling R19:)* none while a too-high mark is pending,
   whose receipt delivered the too-high Logout (row D12's rule governs the delivery);
5. no persist, NextNumIn not advanced;
6. Disconnected (`onLogout` with the pre-reset numbers);
7. under `reset_on_logout`, the reset point (cancellation state reset, `enter_receipt_reset_point_`,
   `run_receipt_reset_unit_`, restored);
8. the close at the frame's exit.
This is `acknowledge_peer_logout_`'s shape with the deadline's Logout in place of the plain reply: the deadline's Logout
is the too-high Logout's acknowledgement at the deadline, so B-104-1's "a too-high Logout, at its acknowledgement" covers
it. One sub-arm serves the too-low and the too-high frame, with "call `fromAdmin`" true only for E-1's frame (below
NextNumIn), so the routes cannot drift.

**Engine evidence.** All three engines reset a too-high Logout under ResetOnLogout and call `fromAdmin` for it: QuickFIX
C++ `Session::next` sends every 35=5 to `Session::nextLogout`, whose `verify(logout, false, false)` checks no number,
then `m_state.reset` (`v1.16.0`, `2ce8a60`); QuickFIX/J `Session.nextLogout`, `verify(logout, false, false)`, then
`resetState` (`QFJ_RELEASE_3_0_2`, `6334e2d2`); QuickFIX/Go `resendState.FixMsgIn` delegates to `inSession.FixMsgIn`,
whose `handleLogout` calls `verifySelect(msg, false, false, true)` and then `dropAndReset` (`v0.9.12`, `eff945dd`). The
reset follows them, and since ruling R7 so does `fromAdmin` (plan U-5, settled). The PossDup Logout at the deadline is in
the class since R7 (enumeration D8c, D8d; plan U-4, settled).

**The armed-wait route's `fromAdmin` (OR-7 — decided in 107 by orchestrator ruling R5, 2026-11-27, overturning the
"keep and file a follow-up" candidate).** With fixpp's own ending wait armed, a peer Logout off NextNumIn ends the wait in
`on_inbound_ending_response_` and resets under the knob, but calls no `fromAdmin` (F-4), so after 107's D4 the same
too-low Logout would reach `fromAdmin` when no wait is armed and not when one is.

**Decision.** On the off-NextNumIn branch of `on_inbound_ending_response_`, a frame that meets E-1's terms other than "no
ending wait armed" (its MsgSeqNum(34) parses, is not 0, and is below `seqnum_mgr_.next_inbound_unsafe()`; PossDupFlag(43)
not `Y`; sequence validation on) is delivered to `fromAdmin`, between the event and Disconnected:
1. the receipt owner (today's), the wait resolved (today's), the event (today's);
2. `fromAdmin` through `parse_and_dispatch_`, with the armed in-sequence route's endings (`on_inbound_active_logout_`
   after its `resolve_ending_wait_`): a late parse failure releases the receipt and closes (`close_on_late_parse_failure_`);
   a throw records Disconnected and returns `app_callback_threw`; a reject marks the receipt rejected and calls
   `inbound_reject_best_effort_leaf_` (RefSeqNum(45) the frame's 34) as that route does;
3. no persist (NextNumIn not advanced, as today and as B-105-2 states);
4. Disconnected; then, unless rejected and under the knob, the reset point (today's).
No reply is written: fixpp's own Logout is the one, already on the wire before the wait was armed, so ruling R1's order
(fixpp's Logout before `fromAdmin`) holds by construction. A Logout above NextNumIn, one with 43=Y, one whose MsgSeqNum(34) is missing,
unparseable or 0, and any Logout with sequence validation off keep today's branch (no `fromAdmin`). The too-high one is
kept by B-103-7 (R8). One with 34 missing or 0 reaches this branch because the response test runs ahead of
`on_inbound_active_`'s MsgSeqNum-0 ending, and `parse_seqnum` reads it as 0, so a bare "below NextNumIn" test would
deliver it, where unarmed it ends the session silently (`LogoutWait105Direct.PeerLogoutMsgSeqNumZero_DuringWait_EndsWaitNoAdvance`
pins the armed reading). The 43=Y and validation-off ones keep their unarmed routes' disposition, which give such a frame no `fromAdmin` either (the PossDup stage ignores an admin 43=Y frame) or are frozen
by FR-006 (the knob-off arm).

**Engine evidence.** All three engines call `fromAdmin` for a Logout that answers their own Logout, at any number:
QuickFIX C++ `Session::nextLogout` runs `verify(logout, false, false)` (whose tail calls `fromCallback`) before it tests
`m_state.sentLogout()` (`2ce8a60`); QuickFIX/J `Session.nextLogout` runs `verify(logout, false, false)` (whose tail
calls `fromCallback`) before `state.isLogoutSent()` (`6334e2d2`); QuickFIX/Go `logoutState.FixMsgIn` delegates to
`inSession.FixMsgIn`, whose `handleLogout` calls `verifySelect(msg, false, false, true)`, which ends in
`verifyMsgAgainstAppImpl` and `fromCallback`, then skips the reply (`IsLoggedOn` false) and resets under ResetOnLogout
(`eff945dd`; this reading replaces "QuickFIX/Go's logout state was not read"). fixpp follows them for E-1's frame; for a
too-high one it keeps R8, as on its other too-high routes.

**What the armed reject draws (U-6, settled by ruling R8).** No cell pins what `on_inbound_active_logout_` writes
today when `fromAdmin` rejects a Logout that ended an armed wait: its best-effort Reject (re-derive with quickstart §1's
census). Ruling R8 removes that Reject on both armed routes, the in-sequence one and the new one, since fixpp's own
Logout is already on the wire (D10). Tasks add the in-sequence armed cell, RED first, beside the new one (D8).

*(Amended by rulings R7 and R8, 2026-11-27:)* the "no `fromAdmin`" of the too-high Logout at the deadline (step 4 of
OR-6's decision above) and of the armed branch for a Logout above NextNumIn or with sequence validation off are
superseded: R7 lifts 103 Risk R8, so both reach `fromAdmin` (enumeration rows D8b, C4, C7). The armed branch's
exclusions that remain are frame classes, not routes: a PossDup Logout below NextNumIn (C5) and one whose MsgSeqNum(34)
is missing, unparseable or 0 (C6, which also loses today's reset, D9 P-1). The closed enumeration and D9 govern every
route; where this section and the enumeration differ, the enumeration holds.

## D6 — Surfaces (brief point e)

**Decision (OR-5 — confirmed, orchestrator ruling R4, 2026-11-27, conditional: quickstart §1's check of the edge below is
a mandatory task, and its outcome decides 1.20).**
- **C ABI: no change; `version.h` stays at 1.19 and gains no entry** (the branch of ruling R4 where tasks T146 finds every reached arm equal; otherwise C-ABI 1.20 BREAKING-behaviour, contract C-5.1). By F-7 a C session cannot set `reset_on_logout` and
  its `fromAdmin` is the default accept, so neither observable of this feature reaches C; the reply, the close and
  `fixpp_session_is_established` (which follows `onLogout`) are unchanged. Under `[const §X.7]` a breaking change is one
  after which a consumer "sees a call it could already make fail or return a result other than the one documented";
  none does. 105 (1.18) and 106 (1.19) bumped because C observed their changes; that precedent does not apply.
- **The one path a C session can reach, read for what C observes.** After 107 the frame is parsed for `fromAdmin`
  (`parse_and_dispatch_`) where Arm B never parsed it. A too-low Logout that frames but fails that parse (over a parse
  ceiling) now ends through `close_on_late_parse_failure_`, a terminal `close()` (092 C-6's rule for every late inbound
  site), after the too-low Logout was written, where today it ends through Disconnected alone. A C session reaches it
  only with inbound validation off (`fixpp_session_config_set_validate_inbound_messages`): with it on, the validate gate
  parses first and that frame closes there, before `check_inbound`, today and after. What C reads is the same either way:
  the too-low Logout on the wire, the connection closed, `fixpp_session_is_established` false (it follows `onLogout`),
  and `fixpp_session_garbled_frame_count` unchanged (it counts the framer's garbled regions, not late parse failures).
  What this reading has not settled is whether a later C call on that session (`fixpp_session_close`,
  `fixpp_session_send`) returns otherwise after a terminal close than after a Disconnected ending; quickstart §1 has the
  check, and a difference there turns OR-5 into a 1.20 BREAKING entry for this edge (ruling R4). Ruling R5 adds a second
  such parse, on the armed route's off-NextNumIn branch (OR-7), so the same edge is reachable on a C session whose own
  ending wait is armed; the check covers both routes. ~~OR-6 adds no parse (no `fromAdmin` for a too-high Logout).~~
  *(Superseded by ruling R7, which gives the too-high Logout `fromAdmin`; step 9 audit:)* every route where 107 adds a
  parse that a C session reaches is checked: the unarmed route (D5), the gap deadline (D8a, D8b), the armed routes (C3,
  C4), the immediate acknowledgement of a too-high Logout (D9, `logout_disconnect_timeout_ms` 0), the mark's receipt
  (D10), a Logout of fixpp's in flight (D14 (ii), the give-up's; D15, `fixpp_session_close`'s), LogoutSent (A7) and
  LogonSent (A2); the validation-off routes (C7, E1, E2-upper and R11's halves of D4 and D7) have no C reach. "Returns
  differently" means a different return of `fixpp_session_close` or `fixpp_session_send`, or a different
  `fixpp_session_is_established` reading, against the same scene on the base; `fixpp_session_garbled_frame_count` is
  read beside them as a control, and the C ABI has no last-error accessor (`git grep -n -i last_error --
  include/fix/c_api` prints nothing). The precondition "inbound validation off" is the Active routes' (with it on,
  `on_inbound_active_`'s validate gate parses first and the frame closes there, today and after); for LogoutSent and
  LogonSent, which `on_inbound_cold_` handles, tasks T029 re-derives whether a validate gate runs before the arm and
  records the reach under each setting. The check runs with inbound validation off on every route, which reaches the
  edge whichever way that reading falls.
- **C++ API and ABI:** no public signature or type changes; one private member function in `Session` (no layout change).
  *(Superseded by ruling R9, below: the layout changes.)*
  `Application::fromAdmin`'s contract comment already covers "inbound admin message (MsgType 0/1/2/3/4/5)".
  *(Step 9 audit:)* its signature is unchanged, and its comment (`include/fixpp/session/application.hpp`) is re-read
  at tasks T159 with no change owed. What an application now sees per route (a Logout off NextNumIn, in LogonSent or
  LogoutSent, or at a too-high Logout's receipt before the session's end is decided: contract C-3.6) goes to B-107-1
  for application authors (tasks T156), not into the header.
  *(Ruling R43 (d):)* superseded on the `application.hpp` comment by R41 (3).
- **TOML:** no new key; `reset_on_logout` already loads, so a TOML-configured session reaches the reset.
- **Python:** unaffected (it wraps the C ABI).
- **Ruling R9 (U-7, U-8, U-11).** The validation-off route (U-11) is not C-reachable: no C setter writes
  `validate_sequence_numbers` (`git grep -n -i validate_sequence -- include/fix src/capi bindings` prints nothing, while
  `git grep -n reset_on_logon -- include/fix/c_api` prints its setter, so the search can report a hit), and no C entry
  point loads TOML; TOML has the key. U-7's `fromAdmin` at the mark adds a parse on a route a C session reaches (a too-high
  Logout with `logout_disconnect_timeout_ms` above 0 and a clock), so ruling R4's check covers the mark route too
  (quickstart §1). The C++ layout changes: the mark gains `fromAdmin`'s veto and `Session` the owed claim reset
  (decision D11). B&L records it in the 107 section, as B-106-6 records 106's `Session` change, and tasks re-run the
  size-pin census (quickstart §1).
- **Ruling R30 (3): the parse failure's reach from C.** tasks T029's cells make the Logout fail its parse through the
  test-only cap seam (`session_test_access::lower_inbound_entry_cap`, reached through `src/capi/capi_internal.hpp`).
  With the entry cap `open()` derives (`parse_capacity::entry_cap_for(L)`, N(L) = L / 3 + 1) no frame within L fails
  the parse on its field count; a malformed tag or a tag out of range is a fault of `scan_frame_header`, disposed
  before any route (092); and the parse buffer is budgeted by B(L) for the most fields a frame of L can hold (093
  data-model E-3). So the validation-off parse-failure edge (U-3) is not reachable from a C peer with the defaults,
  which supports R4's no-bump outcome. T029 read the field-count cause only; on the Logout routes the outcome rests on
  ruling R30 (2) whichever cause fails the parse (tasks T029, T146).

**Spec consequence (applied to spec.md by ruling R6).** SC-001 lists "C ABI" among the routes that reset, and the spec's Assumptions say `reset_on_logout`
"already exists on every surface". Both are false for C and Python (F-7). The C route can only witness SC-003 (the wire
unchanged), with the existing cell passing unmodified (D8).

**Alternatives.** A 1.20 bump by precedent: rejected; a version entry with no C-observable change misleads a consumer that
reads the history. Adding `fixpp_session_config_set_reset_on_logout` so C reaches the reset: a new symbol, outside the
spec's scope ("no new function or field").

## D7 — B&L delta (the LIVE `spec/behaviors-and-limitations.md`; brief point g; amended by rulings R7, R8)

Wording direction; conditions, not counts; no line numbers. Each amended row carries an "*(Amended …, 107:)*" marker
naming what it said, as 103 to 106 do. Every row below is stated against the closed enumeration's frame classes (D9).
- **B-104-1.** The title and first sentence become: with `reset_on_logout`, **every received peer Logout that ends the
  session** resets the numbers at its reset point, after Disconnected, **except** the frame classes of D9's table (a
  Logout whose MsgSeqNum(34) is missing, unparseable or 0; one whose identity the session refuses; an unreadable one; an
  acceptor's first frame), each with its reason. The reset-point list gains: the too-low Logout after its Logout (D5 of
  the enumeration), the Logout at the gap deadline after the deadline's Logout (D8a to D8d), the Arm-D Logout after its
  Reject and Logout (D4), and the ending that claims a pending too-high mark, at its Disconnected (D11a to D11d). Its
  no-reset list keeps the early endings, now naming them for every route (a `fromAdmin` throw or reject, a late parse
  failure, a failed inbound persist on the routes that persist (D1, C1), an ending Logout of any kind (reply, r2, r1, or `close(graceful)`'s), a claiming ending's
  included, whose `toAdmin` throws or whose number cannot be assigned (ruling R23), *(ruling R27)* a claiming ending's
  owed reset whenever its Logout never got its MsgSeqNum (also the replay gate's refusal, a build failure, a timer
  that wins before the assignment and the writer never assigns, and a `close(graceful)` escalated before phase 1 starts; *(ruling R28 (2))* also, on
  data-model E-13's D11b reading (ii), close's grace running out before the give-up's Logout gets a number it then
  never gets), a receipt `close()` could not wait for, a mark whose receipt `fromAdmin` rejected (its
  veto) at the mark's acknowledgement or claim; and a reset unit that fails, at any reset point, the claim consumers'
  included, is logged and not retried, 104 RT-4, L-104-2); "a too-high Logout left unacknowledged" narrows to D11f's terminal close, engine stop
  and transport end, and plan U-13's silent endings (outside the class, ruling R10); "a Logout in LogonSent on an mTLS session whose identity is not authorised" now holds with either
  knob. The armed route's reset for a 34 of 0 or missing is withdrawn (D9 P-1), and *(ruling R13)* so is the reset of
  LogoutSent and LogonSent for it (A2, A7). The event sentence states which routes
  emit it (the Active arm, the acknowledgements, the new receipt routes; not LogonSent or LogoutSent). Its "Against
  QuickFIX" sentence names 104's departures that survive (DQ-9, DQ-10, DQ-11, DQ-13; DQ-14 for the checks only) and
  retires DQ-12 (except D11f) and DQ-12a.
- **B-103-7.** "The too-high Logout reaches no `fromAdmin`" and "QuickFIX C++ calls `fromAdmin` at receipt; fixpp does
  not (Risk R8)" are **retired**: the too-high Logout reaches `fromAdmin` once (D9; on the mark route at receipt, U-7,
  ruling R9), and a rejecting or throwing one suppresses its reset. On the mark route a rejecting one's veto is carried
  to the acknowledgement, where its Reject follows the acknowledging or claiming Logout (I-3, confirmed by ruling R10; decision D11). 103 Risk R8 is named as lifted by 107's ruling R7.
- **B-103-10.** "there is no `fromAdmin`, no `fromApp` and no event" gains the exception: when the frame is the peer's
  own Logout, the receipt of B-104-1 follows (D5): the event, `fromAdmin` after the Logout's write, Disconnected, and
  under `reset_on_logout` the reset; a rejecting `fromAdmin` draws a Reject after the Logout and no reset. Its 105 T143b
  amendment (no wait) stays.
- **B-103-14.** Unchanged; D10 cites its FIX 4.4 quotation for R8.
- **B-105-2.** "The peer's Logout ends the wait at any MsgSeqNum(34) and draws no reply; NextNumIn advances only when it
  is in sequence" gains: it is delivered to `fromAdmin` at any number except a PossDup one below NextNumIn, with
  sequence validation on or off; a rejecting `fromAdmin` writes no Reject (FIX 4.4 Vol. 2 p. 25, R8) and suppresses
  the reset, a throw ends with `app_callback_threw` and no reset; a Logout whose MsgSeqNum(34) is missing,
  unparseable or 0 ends the wait with no event, no `fromAdmin` and no reset (107). Its disclosure "a claimed pending
  too-high mark's receipt does not reset (contract C-2.8)" narrows to D11f.
- **B-537-2.** "when the frame at the deadline is the peer's own Logout, no wait follows" gains: the receipt of
  B-104-1 follows, the event, Disconnected and the reset under the knob, and `fromAdmin` unless the frame is a
  PossDup one below NextNumIn or one stage 1 refuses (107).
- **B-103-15.** Untouched for a Logout absorbed at the deadline site by W-8 (D14 (iii)).
- **104's Departures table, rows DQ-12, DQ-12a and DQ-14** (in 104's spec; B-104-1 cites them): DQ-12 is retired except
  for D11f; DQ-12a is retired; DQ-14 keeps "no CompID or SendingTime check" and drops "or `fromAdmin`". *(Ruling
  R13:)* DQ-14's "resets" also gains D9's frame classes: those arms read MsgSeqNum(34) and PossDupFlag(43) to classify
  the frame, so a 34 missing, unparseable or 0 gets no reset and no `fromAdmin`, and a 43=Y Logout below NextNumIn no
  `fromAdmin`; the frame still ends the wait or the arm (the ending is unchanged).
- **105's "Departures from QuickFIX" rows.** "The peer's own Logout below NextNumIn, after Active": the reply's departure
  cites FIX-SL §4.8.1 and Test Case 2(c); "no reset" is struck; the row gains "`fromAdmin` after the Logout's write,
  where the engines call it before their reply". "Peer's Logout reply to fixpp's ending Logout, after Active": fixpp
  calls `fromAdmin` at any number but a PossDup one below NextNumIn, as the engines do at any number; a rejecting
  one writes no Reject, where the engines write one. "NextNumIn for the peer's Logout response off NextNumIn": the
  QuickFIX/Go cell's "not read for this plan" becomes "not advanced" (`handleLogout` resets and returns first under
  ResetOnLogout, else returns at `checkTargetTooLow` or `checkTargetTooHigh` before `IncrNextTargetMsgSeqNum`).
- **A new 107 section**: one behaviour row, **B-107-1** ("every received peer Logout that ends the session gets the
  reset and `fromAdmin`, except …", stating D9's frame-class table and D10's rule), and its **Departures from
  QuickFIX** table, one row per difference in the enumeration's QuickFIX column:
  - the too-low Logout's reply (FIX-SL §4.8.1, FIX-TC 2(c));
  - `fromAdmin` after fixpp's Logout (D2, R1);
  - a rejecting `fromAdmin` ends the session, with a Reject only where fixpp's Logout was the response (D3, D10; the
    engines write a Reject and stay logged on). Ground, per route: D5 by FIX-SL §4.8.1's termination; D8a and D8b by
    the deadline's Logout, which already ends the session (B-537-2); the armed rows, A7, D14 and D15 by fixpp's own
    Logout, after which the initiator ends the connection once the peer responds (FIX-SL §4.6, p. 29); D9, D10,
    D11a to D11d, E1 and E2-upper because the peer's Logout asked for the end and fixpp's Logout answered it (FIX-TC
    13(b), p. 14), as on the in-sequence route (019 FR-005, row D1);
  - a throwing `fromAdmin` ends the session with `app_callback_threw`, no reset (D3; QuickFIX C++ lets it propagate
    out of `Session::next` with no reply, no reset and no disconnect, QuickFIX/J rethrows it by default); ground: the
    Application contract, "A thrown exception ⇒ the engine terminal-closes the session" (`application.hpp`), and
    §4.8.1's termination on D5;
  - NextNumIn (the engines differ among themselves). Ground, per route class: below NextNumIn (D5, D8a, C3) the frame
    is not processed (FIX-SL §4.8.1; FR-003); above it (C4, D8b, D9, D10) advancing would skip the unfilled gap (FIX-SL
    §4.8.8 Table 3, p. 39, fills the gap before the acknowledgement); on E1 and E2-upper 028 S4's deliver-without-advance
    (fixpp#423: only an in-sequence number is consumed); LogoutSent and LogonSent do not advance it: they read
    MsgSeqNum(34) only to classify the frame (ruling R13; 104 DQ-14);
    at NextNumIn (C1, D1) it advances, as today;
  - no SessionStatus(1409) (FR-005, fixpp#734); ground: the owner's clarification (option B), a departure from the
    document's "should", recorded as such;
  - no `fromAdmin` for a PossDup Logout below NextNumIn (C5, D8d and, by ruling R13, LogoutSent and LogonSent, rows A7,
    A2 and A3; all three call it, except QuickFIX/Go in LogonSent, which calls none there (row A2); QuickFIX C++ classifies
    neither field for a Logout in any state), and no processing of
    one before the deadline (D6; all three process it); ground: FIX-SL §4.8.7 (p. 39), a possible duplicate;
  - Arm D's Logout resets and reaches no `fromAdmin` (row D4; QuickFIX C++ and Go process it, QuickFIX/J resets
    nothing). *(Widened by ruling R11:)* the row covers a 43=Y Logout whose 122 is later than 52 at or below NextNumIn,
    or above it with sequence validation off or a resend outstanding. It also names the half with 122 missing or
    unparseable above NextNumIn with validation off or a resend outstanding (row D7): fixpp Rejects it (371=122,
    373=1) and stays Active, where QuickFIX C++ and Go check no 122 on a Logout and process it (`fromAdmin`, the reply,
    the reset), and QuickFIX/J Rejects it as fixpp does (`validatePossDup`, with `RequiresOrigSendingTime` at its
    default, Y; with it N, QuickFIX/J processes the frame). The row discloses that the handling depends on the knob: above
    NextNumIn with validation on and no resend outstanding, the too-high arm runs before stage 1, so the same bytes
    are processed as a Logout and reach `fromAdmin` (rows C4, D9, D10), while with validation off stage 1 refuses
    them; ruling R11 chose the FIX-TC 2(g) reading (stage 1 first) for the validation-off ordering;
  - a Logout with MsgSeqNum(34) of 0 ends with no `fromAdmin` and no reset (C6, D3 and, by ruling R13, LogoutSent and
    LogonSent, rows A7, A2 and A3; all three engines process it and reset, except QuickFIX/Go in LogonSent, which refuses
    any non-Logon there with no `fromAdmin` and no reset (row A2); reasons: FIX 4.4 Vol. 1's positive SeqNum and fixpp's MsgSeqNum-0 ending); one with 34 missing ends the
    session (the three Reject it and stay logged on, FIX-SL §4.5.3 asks for the termination);
  - a Logout whose BeginString differs ends silently (B1; QuickFIX C++ and J process it); ground: correctness, B-106-1's
    rule (a frame failing the session's identity checks is not this peer's Logout). The silent ending itself is a
    pre-existing departure from FIX-TC 2(i) (p. 9: send a Logout naming the incorrect BeginString, then disconnect),
    unchanged by 107 and disclosed, as row D3 discloses §4.5.3's. The silent ending on a BeginString or CompID
    mismatch in Active is filed as fixpp#738 (batch B106; ruling R14);
  - LogonSent: `fromAdmin` as QuickFIX C++ and J, where QuickFIX/Go calls none (ground: the owner rule, C++ the
    drop-in target); no reply (DQ-9, kept; FIX-TC 1B(e));
  - a too-high Logout's bounded recovery (103's departure, re-worded), with `fromAdmin` at receipt as QuickFIX C++
    calls it (U-7, ruling R9); a rejecting one's Reject follows the acknowledging or claiming Logout, and the session
    still ends (the engines Reject at once and stay logged on; I-3);
  - a pending too-high mark ended by a terminal close, an engine stop, the transport or *(ruling R10, U-13)* another
    frame's silent ending keeps the numbers (D11f; the engines reset at receipt); its `fromAdmin` ran at receipt;
    ground: no acknowledgement of the Logout happens, an abnormal termination (FIX-SL §4.6, p. 29), and 104 RR-2
    retired teardown resets for `reset_on_logout`;
  - *(ruling R9, U-11)* with sequence validation off, an out-of-sequence Logout ends the session (E1), as the engines
    do; what departs is `fromAdmin` after the reply (R1) and NextNumIn not advanced (028 S4; QuickFIX C++ advances,
    QuickFIX/J only in sequence, QuickFIX/Go does not);
  - with sequence validation off, a PossDup Logout below NextNumIn is ignored (E2-lower; the engines process it); one
    above NextNumIn that stage 1 passed ends the session as E1 does (E2-upper, ruling R10, U-14), with E1's
    departures (R1's order; NextNumIn not advanced).
- **Limitations:** none from R5, R7 or R8. *(Ruling R18:)* `L-497-1` gains condition (7), conditions only: no zero
  is claimed for the received-Logout ending routes (the receipt sub-arm and the owed-reset unit), ungated work at most
  once per connection (544 R-6/R-7; tasks T157a). **Ruling R9 (U-10):** one row, **L-107-1**, conditions only, as spec.md's
  Edge Cases state them: with sequence validation on, a peer Logout that arrives while the liveness give-up's Logout is
  being written, and that the give-up's ending absorbs (below NextNumIn without PossDupFlag(43)=Y, or any Logout at the
  gap deadline), gets no `fromAdmin` and no reset, while a Logout at or above NextNumIn at the same moment gets both.
  With validation off none is absorbed (data-model E-12 step 0). The give-up's ending owns the end (105 C-2 W-8;
  enumeration D14 (iii)).
  It names a follow-up issue, filed with the B&L edit (its number written in then). Ruling R10 keeps
  plan U-13 outside the class as D11f is: it is disclosed in FR-006, B-104-1's no-reset list and the D11f Departures
  row, not as a limitation; U-14 is included (E2-upper). D11f and U-13 are Departures, not limitations, because fixpp
  keeps the numbers there by design on a document ground (FIX-SL §4.6, p. 29; 104 RR-2); a limitation records a gap
  fixpp would close (L-107-1). 107 retires no L- row (tasks T026's census rules each hit); a row a feature resolves
  moves to `spec/behaviors-and-limitations-closed.md` with its resolution and is never left in the live file as open.
- **Surfaces (ruling R9):** the 107 section states that the C ABI is unchanged at 1.19 (subject to R4's check, which
  now also covers the mark route's parse, D6) and that the C++ `Session` layout changes (the mark's veto and the owed
  claim reset, decision D11), marked C++ BREAKING (layout) with "Migration: a C++ consumer rebuilds", as B-106-6
  states 106's (pre-release: no C++ ABI promise).
- **Closing issue:** fixpp#719.

## D8 — Test design (FR-001 to FR-009, SC-001 to SC-004; brief point f)

**Cells that pin today's behaviour.** An inventory to re-derive at tasks time with quickstart §1's recipe; at least these:

| Cell (ctest) | Today | After 107 |
|---|---|---|
| `LogoutWait105.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitEofAtOnce` (`session_105_tests`, both roles; WaitCell sets `reset_on_logout`) | store {3, 3} at EOF; `from_admin_logouts` 0 | store {1, 1} at EOF; `from_admin_logouts` 1; reply, Text, EOF at once, NextNumIn 3 and one `onLogout` unchanged; the T143b banner comment rewritten |
| `LogoutWait105Direct.PeerLogoutBelowNextNumIn_TooLowLogoutNoWaitClosedAtOnce` | `from_admin_logouts` 0 | 1; a reset assertion only if `DirectRig` sets the knob (re-derive), else the new direct cells carry it |
| `LogoutWait105.PeerLogoutBelowNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` | shares `expect_gap_deadline_logout_no_wait`: no reset, `fromAdmin` 0 | its own expectation: the deadline's Logout and Text unchanged, store {1, 1}, `fromAdmin` 1. The helper is split by ruling R5: it keeps the no-reset expectation for the PossDup cell only (FR-006) |
| `LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` (`session_105_tests`, both roles) | shares `expect_gap_deadline_logout_no_wait`: store {2, written frames + 1} at EOF, `fromAdmin` 0 | store {1, 1} at EOF (FR-008, OR-6); `fromAdmin` 1 (ruling R7; was 0 under R5), the deadline's Logout and Text, no Reject, EOF at once, NextNumIn 2 and one `onLogout` unchanged |
| `LogoutWait105.PeerPossDupLogoutNoOrigSendingTimeAtGapDeadline_DeadlineLogoutNoWait` | the helper's no-reset expectation | *(superseded by ruling R7:)* re-pinned, the class table below (D8c) |
| `LogoutWait105.PeerPossDupLogoutLateOrigSendingTime_RejectThenLogoutNoWaitEofAtOnce`, `LogoutWait105Direct.PeerPossDupLogoutLateOrigSendingTime_RejectThenLogoutClosedAtOnce` | Reject, Logout, no reset, `fromAdmin` 0 | *(superseded by ruling R7:)* re-pinned, the class table below (D4) |
| `Capi105Wait.PeersLogoutAtTheGapDeadline_DeadlineLogoutThenEofAtOnce` (`capi_recovery_liveness`) | the deadline's Logout, EOF at once | unchanged and passing unmodified (C has no `reset_on_logout`, D6) |
| `Capi105Wait.PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce` (`capi_recovery_liveness`) | one too-low Logout, EOF at once, not established | unchanged and passing unmodified: SC-003's C witness (D6) |
| `ThornyRecoveryFixture.Qfj750_LogoutTooLowSeqnumStillDisconnects` (`interop_thorny_recovery_us2_tests`) | Disconnected | unchanged and passing unmodified (it asserts Disconnected only); its header comment is re-read for a "no reset" or "no callback" claim |
| `expect_response` (helper of the T042 cells) | ties `from_admin_logouts` to `at_next_num_in` (1 at NextNumIn, else 0) | the `fromAdmin` expectation becomes its own argument, so each caller states it; since rulings R7 and R8 the reset and the Reject count too |
| `LogoutWait105.TooLow_PeerLogoutBelowNextNumIn_EndsWaitAndResets` | armed: reset, `fromAdmin` 0 | `fromAdmin` 1 (FR-009, OR-7); reset, no reply, no persist, EOF and one `onLogout` unchanged; the armed half of SC-002's pair |
| `LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait` | armed, 43=Y below NextNumIn: reset, `fromAdmin` 0, no Reject | only its helper call changes; `fromAdmin` stays 0: the control of row C5, which is in the class (the session ends and resets) and takes D9's `fromAdmin` exception for a PossDup Logout below NextNumIn (P-2) |
| `LogoutWait105.GapDeadline_PeerLogoutAboveNextNumIn_EndsWaitAndResets` | armed, above NextNumIn: reset, `fromAdmin` 0 | *(superseded by ruling R7:)* `fromAdmin` 1, re-pinned, the class table below (C4) |
| `LogoutWait105.SendingTimeReject_PeerLogoutInSequence_EndsWait`, `LogoutWait105.OrigSendingTimeReject_PeerLogoutEndsWait`, `LogoutWait105.PeerLogoutPossDupY_AtNextNumIn_EndsWait` | armed, at NextNumIn: `fromAdmin` 1 | only their helper call changes |
| `LogoutWait105Direct.PeerLogoutMsgSeqNumZero_DuringWait_EndsWaitNoAdvance` (`tests/session/test_105_seams.cpp`) | armed, 34=0: the wait ends, NextNumIn kept, `fromAdmin` 0 | unchanged and passing unmodified: the control for FR-009's "not 0" term; its knob-on twin, new, pins P-1's "no reset" (C6) |
| `LogoutWait105Direct.PeerLogoutAtNextNumIn_CheckInboundRefuses_NotDelivered` (same file) | armed, at NextNumIn = `seqnum_max`: `check_inbound` refuses (overflow), not delivered | unchanged and passing unmodified (not a too-low refusal, so outside E-1) |
| `ResetOnLogout104.TooHighLogout_ResetAtAcknowledgement` (`session_104_tests`) | the 103 acknowledgement resets | unchanged: the shape OR-6's deadline route copies; its `fromAdmin` is read by the new D10 cell (U-7) |
| `ResetOnLogout104.TooHighLogout_ClaimedByClose_NoReset` | a claimed too-high mark (`close(terminal)`): no reset | unchanged and passing unmodified (enumeration D11f, outside the class) |
| `Capi105Wait.PeersLogout_EndsTheWait_PeerReadsEofAtOnce` (`capi_recovery_liveness`) | a C session's armed route: EOF at once, no frame after the peer's Logout | unchanged and passing unmodified (C's `fromAdmin` is the default accept) |
| B-103-10's cells (`TooLowLogout103.*`, `TooLowLogoutLongCompIds103.B5_*`, `TooLowLogoutMark103.B7_*`, `PossDupToleranceTest.ArmB_TooLow_*`, `UnparseableFrameDisposition.TooLowHeartbeat_*`, `CapiC7Witness.Row6_*`, `CapiC7Witness.TooLowOrder*`) | each too-low frame read at plan time is not a Logout (an order, a Heartbeat, a Reject; B7's too-low frame is an order after a too-high Logout's mark) | unchanged; tasks confirm each frame's MsgType with the recipe |

**New cells, RED first against `b93b8a28`.** File `tests/session/test_107_too_low_peer_logout.cpp`, ctest `session_107_tests`;
names are proposals; the 105 Engine and direct rigs are reused.
- `TooLowPeerLogout107.KnobOn_ResetsAtTheReceipt` (Engine, both roles): one Logout with the too-low Text, EOF at once,
  store {1, 1} at EOF, `onLogout` once with the pre-reset numbers, the event once, `fromAdmin` once. RED: the store,
  `fromAdmin`, the event.
- `TooLowPeerLogout107.KnobOff_KeepsTheNumbers` (Engine, both roles): the same, with the store unchanged. RED: `fromAdmin`,
  the event.
- `TooLowPeerLogout107Direct.KnobOn_Resets` and `TooLowPeerLogout107Direct.KnobOff_KeepsTheNumbers` (direct Session, both
  roles).
- `TooLowPeerLogout107.Order_LogoutThenFromAdminThenOnLogoutThenReset`: inside `fromAdmin` the too-low Logout is on the
  wire and the state is Active; inside `onLogout` the store still holds the old numbers; at EOF they are reset.
- `TooLowPeerLogout107.SendFromFromAdmin_Refused`: `Session::send` called in `fromAdmin` returns
  `session_invalid_state_for_send`, and no application frame is on the wire (D2, reason 1).
- `TooLowPeerLogout107.FromAdminRejects_RejectAfterTheLogout_NoReset`: the Logout, then one Reject with RefSeqNum(45) M,
  then EOF; the store unchanged under the knob; NextNumIn unchanged.
- `TooLowPeerLogout107.FromAdminThrows_AppCallbackThrew_NoReset`: one Logout, no Reject, `app_callback_threw` (direct),
  Disconnected, no reset.
- `TooLowPeerLogout107.LateParseFailure_NoReset`: a too-low Logout that frames but fails the dictionary parse; the session
  closes; no reset (the rig of `UnparseableFrameDisposition.LateSite_Active_Logout_FromAdmin_Closes`).
- `TooLowPeerLogout107.ReplyEndings_*` (F-5, the helper shape of `ResetOnLogout104.ReplyEndings_*`): `ToAdminThrow` and
  `AssignFailure` no reset; `StoreFailure`, `WriteFailure` and `DoesNotFit` (long CompIDs, B5's fit helper) reset.
- `TooLowPeerLogout107.AwaitingResendBeforeTheDeadline_Resets` and `TooLowPeerLogout107.AtTheGapDeadline_DeadlineLogoutThenReset` (D5).
- `TooLowPeerLogout107.ArmedAndUnarmed_SameNumbers` (SC-002): both routes in one cell, the same store reading at EOF.
- `TooLowPeerLogout107.CloseDuringTheReceipt_WaitsForTheReset`: a `close()` begun while the receipt's reset unit is held in
  its store call returns after the unit, and the reset is made once (B-104-2's wait, with the 104 rig's hold).
- `TooLowPeerLogout107.Toml_ResetOnLogout_Resets`: a session loaded from TOML with `reset_on_logout = true` resets (D6's TOML
  reach).
- Ruling R5's routes (D5):
  - `TooLowPeerLogout107.AboveAtTheGapDeadline_KnobOff_NumbersKept_EventOnce` (Engine, both roles): the deadline's Logout,
    the event once, `fromAdmin` 1 (ruling R7, as the re-pin table below; it was 0 under R5), the store unchanged. RED:
    the event and `fromAdmin`.
  - `TooLowPeerLogout107Direct.AboveAtTheGapDeadline_Resets`: the re-pinned Above cell's reading on a direct Session.
  - `TooLowPeerLogout107.AboveAtTheGapDeadline_OnLogoutBeforeReset`: inside `onLogout` the store holds the old numbers.
  - `TooLowPeerLogout107.Armed_TooLow_FromAdminAfterOwnLogout`: inside `fromAdmin` fixpp's own Logout is on the wire, no
    reply follows, and the store holds the old numbers; `onLogout` after it; reset at EOF.
  - `TooLowPeerLogout107.Armed_TooLow_FromAdminRejects_NoReset` with its control
    `TooLowPeerLogout107.ArmedAtNextNumIn_FromAdminRejects_Control` (the armed in-sequence route, which no cell pins
    today): *(amended by ruling R8:)* no Reject on either, no reset, the session ends; both are renamed in the class
    list below (`Armed107.*`).
  - `TooLowPeerLogout107.Armed_TooLow_FromAdminThrows_AppCallbackThrew_NoReset` (direct) and
    `TooLowPeerLogout107.Armed_TooLow_LateParseFailure_NoReset`.
  - ~~`TooLowPeerLogout107.Armed_SequenceValidationOff_NoFromAdmin_Control`~~ *(withdrawn by ruling R7: the armed
    branch with validation off reaches `fromAdmin`, `Armed107.ValidationOff_FromAdminOnce` below).*
  - `ArmedAndUnarmed_SameNumbers` (above) also reads the same `fromAdmin` count on both routes (SC-002).

**Controls that must pass unmodified (FR-006, SC-004),** now the enumeration's "outside the class" and exception rows:
the knob-off arm's admin delivery of a frame other than a Logout (`W7Admin.D5_SequenceChecksOff`; *(ruling R9, U-11:)* E1's
Logout is in the class, and the planned control `TooLowPeerLogout107.SequenceValidationOff_FromAdminStaysActive` is
withdrawn); the armed 43=Y route below
NextNumIn (C5, `LogoutWait105.PeerLogoutPossDupY_BelowNextNumIn_EndsWait`, whose helper call changes only);
`ResetOnLogout104.Answered_ResetAtReceipt` and `ResetOnLogout104.LogonSentLogout_Resets` (A7 and A2 keep their
reset; their `fromAdmin` is read by new cells); `ResetOnLogout104.LogonSentLogout_MtlsUnauthorised_NoReset` (A4);
`ResetOnLogout104.NotConnectedLogout_NoReset` (A1); `ResetOnLogout104.TooHighLogout_ClaimedByClose_NoReset` (D11f,
a terminal close); `TooHighLogoutEngine103.G_PeerEofWhilePending_NoLogout` (D11f); the 103 too-high Logout cells
that read no `fromAdmin` (`TooHighLogout103.*`, `ResetOnLogout104.TooHighLogout_ResetAtAcknowledgement`,
`Crossing103.*`), each re-read by the census for a `fromAdmin` count; and
`LogonTooLow104.ResetOnLogout_NoResetForTooLowLogout` (a too-low Logon, in a Logon arm).

**Re-pins the class brings (rulings R7, R8; each RED on the base first, re-derived by quickstart §1's census):**

| Cell (ctest) | Row | Today | After 107 |
|---|---|---|---|
| `LogoutWait105.PeerLogoutAboveNextNumInAtGapDeadline_DeadlineLogoutNoWaitEofAtOnce` (`session_105_tests`) | D8b | `fromAdmin` 0 (and no reset, re-pinned by R5 above) | `fromAdmin` 1 (R7), store {1, 1} |
| `LogoutWait105.PeerPossDupLogoutNoOrigSendingTimeAtGapDeadline_DeadlineLogoutNoWait` | D8c | the shared no-reset expectation | store {1, 1} at EOF, `fromAdmin` 0; the deadline's Logout and Text unchanged |
| `LogoutWait105.PeerPossDupLogoutLateOrigSendingTime_RejectThenLogoutNoWaitEofAtOnce` and `LogoutWait105Direct.PeerPossDupLogoutLateOrigSendingTime_RejectThenLogoutClosedAtOnce` | D4 | Reject, Logout, no reset, `fromAdmin` 0 | Reject and Logout unchanged; the reset under the knob (the direct twin only if `DirectRig` sets it), `fromAdmin` 0 |
| `expect_gap_deadline_logout_no_wait` (helper) | D8 | one no-reset, no-`fromAdmin` expectation | split: the reset and the `fromAdmin` count are arguments of each caller |
| `expect_response` (helper of the T042 cells) | C | `fromAdmin` tied to `at_next_num_in`; the reset always | the `fromAdmin` count, the reset and the Reject count are arguments |
| `LogoutWait105.GapDeadline_PeerLogoutAboveNextNumIn_EndsWaitAndResets` | C4 | `fromAdmin` 0 | `fromAdmin` 1 (R7; no longer a control) |
| `LogoutWait105Direct.PeerLogoutMsgSeqNumZero_DuringWait_EndsWaitNoAdvance` (`tests/session/test_105_seams.cpp`) | C6 | the wait ends, `fromAdmin` 0 (no store assertion) | unchanged; its knob-on twin is new (no reset, no event) |
| `ResetOnLogout104.LogonSentLogout_RolOff_MtlsUnauthorised_Unchanged` (`session_104_tests`) | A3, A4 | knob off: no gate event | the gate's event (arm S runs whatever the knob); no reset; no `fromAdmin` |
| `TooHighLogoutState103.H_LogoutResentInSequence_OneAckFromAdminOnce` (`session_103_tests`) | D10, D11e | `fromAdmin` for 35=5 once (the in-sequence one) | twice (U-7, ruling R9: the too-high one at receipt, then the in-sequence one); the one Logout and the claim unchanged; renamed `H_LogoutResentInSequence_OneAckFromAdminTwice`, since its name states the old count (its banner comment too) |
| `HookedStoreRecord104.ResetAndResetToRecordedApart` (`session_104_tests`) | — | *(corrected under ruling R9)* not a mark cell: the HookedStore record's self-test, five store-double arms with no Session and no `fromAdmin` | unchanged and passing unmodified; the 104 cell this row meant is the next one |
| `ResetOnLogout104.ClaimsAPendingBound_OneResetByTheArm_OneDelivery` (`session_104_tests`, helper `claims_pending_one_delivery`) | D10, D11e | a too-high Logout's mark, then a GapFill past S and the in-sequence Logout in one delivery: `fromAdmin` for 35=5 once, the helper's comment saying only the in-sequence arm reaches it | twice (U-7, R9); the comment rewritten; the one Logout, the claim and the one `reset_to` unchanged |
| `ResetOnLogout104.TooHighLogout_ClaimedByClose_NoReset`, `TooHighLogoutEngine103.G_PeerEofWhilePending_NoLogout` | D11f | no reset | no reset, unchanged; a `fromAdmin` count the census finds in either becomes 1 (U-7, R9) |
| `TooHighLogoutState103.J_WrongCompIdWhilePending_CounterZeroWithNoClockMove` | none (plan U-13; outside the class, ruling R10) | a pending mark, then another frame's silent ending | unchanged and passing unmodified: it asserts no store reading and no `fromAdmin` count; U-13's numbers are pinned by the new `TooHighLogout107.SilentEndingWhilePending_NoOwedResetLater` below |
| `ValidationCompatToggles.D5_KnobOff_FaultyLogout_CounterAdvances`, `W7Admin.D5_SequenceChecksOff` | A5; not a Logout | knob-off cells that read as E1 by name: a garbled Logout at NextNumIn, and a TestRequest | unchanged and passing unmodified: neither is a readable out-of-sequence Logout, so no cell pins E1 today (re-derive with quickstart §1) |
| `CallbackSend.*StartsClose_Graceful*` (`CloseExpect`, `tests/session/test_563_564_callback_send.cpp`) and `ApplicationLifecycle` test 4 (`tests/session/test_application_lifecycle.cpp`) | A7 | `close(graceful)`'s wait ended by the clock, no peer Logout in LogoutSent | unchanged: no confirming Logout reaches LogoutSent in them; a cell where the peer confirms would gain a `fromAdmin` entry after `onLogout`, which fires at fixpp's own Active→LogoutSent edge (data-model E-9) |
| `ResetOnLogout104.CloseNotHeldWhenReceiptEndsWithoutUnit_FromAdminThrow`, `ResetOnLogout104.ReceiptEndsBeforeResetPoint_NoReset_*`, `ResetOnLogout104.CloseOutThenFromAdminReject_*`, `AdminEmitToAdminCoverageTest.Reject_LogoutVeto`, `AdminEmitToAdminCoverageTest.Reject_LogoutVeto_Throw`, the LO-5 cells of `tests/session/test_103_too_high_logout_state.cpp` | D1 | an in-sequence Logout with no ending in progress: the reply, then `fromAdmin`'s throw or reject (a Reject after the reply) | unchanged: fixpp's Logout is the response, so R2's Reject stays (D10) |

**New cells for the class (proposals; `session_107_tests`):**
- A7: `LogoutSent107.FromAdminOnce_ThenDisconnected_ThenReset`; `LogoutSent107.FromAdminRejects_NoReject_NoReset`;
  `LogoutSent107.FromAdminThrows_AppCallbackThrew_NoReset` (direct); `LogoutSent107.LateParseFailure_Closes_NoReset`.
- A2, A3: `LogonSent107.KnobOn_FromAdminOnce_ThenReset`; `LogonSent107.KnobOff_FromAdminOnce_NoReset`;
  `LogonSent107.FromAdminRejects_NoReject_NoReset` (U-9).
- A2, A3, A7, the frame classes (ruling R13) *(proposed)*: `LogoutSent107.MsgSeqNumZero_WaitEnds_NoFromAdmin_NoReset`;
  `LogoutSent107.PossDupBelowNextNumIn_WaitEnds_NoFromAdmin_Reset`; `LogonSent107.KnobOn_MsgSeqNumZero_NoFromAdmin_NoReset`;
  `LogonSent107.KnobOff_MsgSeqNumZero_NoFromAdmin_NoReset`; `LogonSent107.KnobOn_PossDupBelowNextNumIn_NoFromAdmin_Reset`;
  `LogonSent107.KnobOff_PossDupBelowNextNumIn_NoFromAdmin_NoReset` (tasks T075a, T075b).
- C1, C3, C4, C7 (R8): `Armed107.AtNextNumIn_FromAdminRejects_NoReject_NoReset` (replaces the U-6 control);
  `Armed107.TooLow_FromAdminRejects_NoReject_NoReset` (replaces `TooLowPeerLogout107.Armed_TooLow_FromAdminRejects_NoReset`);
  `Armed107.Above_FromAdminOnce`; `Armed107.ValidationOff_FromAdminOnce` (replaces
  `TooLowPeerLogout107.Armed_SequenceValidationOff_NoFromAdmin_Control`).
- C6: `Armed107.MsgSeqNumZero_KnobOn_NoReset_NoEvent`.
- D4: `ArmD107.KnobOn_RejectLogoutThenReset_NoFromAdmin`.
- D8c, D8d: `Deadline107.PossDupBelow_ResetsNoFromAdmin` (the 43=Y valid-122 frame).
- D9: `TooHighLogout107.ImmediateAck_FromAdminAfterReply`; `TooHighLogout107.ImmediateAck_FromAdminRejects_RejectAfterReply_NoReset`;
  `TooHighLogout107.ImmediateAck_LogoutInFlight_FromAdminRejects_NoReject` (R8).
- D10: ~~`TooHighLogout107.Mark_FromAdminOnce` (at U-7's point)~~ *(replaced by ruling R9's D10 cells below)*.
- D11a to D11d: `TooHighLogout107.ClaimedByLaterEnding_Resets`, `TooHighLogout107.ClaimedByGracefulClose_Resets`,
  `TooHighLogout107.ClaimedByGiveUp_Resets`, `TooHighLogout107.BoundClaimRefused_LogoutInFlight_Resets`; D11f keeps
  `ResetOnLogout104.TooHighLogout_ClaimedByClose_NoReset`.
- D14 (i), D15 (R8): `GiveUp107.InSequenceLogout_FromAdminRejects_NoReject`,
  `CloseInFlight107.InSequenceLogout_FromAdminRejects_NoReject`, `CloseInFlight107.TooLowLogout_FromAdminRejects_NoReject`.
- SC-002: `Parity107.<frame class>_SameReadingOnEveryRoute`, one per row of D9's frame-class table, parameterised over
  the enumeration rows of that class that a rig can drive: the stored numbers, the `fromAdmin` count and the Reject
  count read at EOF must agree where the table's "After 107" agrees.

**New cells for ruling R9 (proposals; `session_107_tests`; each RED on the base first):**
- D10 (U-7): `TooHighLogout107.Mark_FromAdminAtReceipt_BeforeResendRequest` (inside `fromAdmin` the mark is set and no
  ResendRequest is on the wire; `fromAdmin` for 35=5 once over the whole exchange; the acknowledgement and the reset
  later); `TooHighLogout107.Mark_SendFromFromAdmin_Refused`; `TooHighLogout107.Mark_FromAdminRejects_RejectAfterAck_NoReset`;
  `TooHighLogout107.Mark_FromAdminThrows_AppCallbackThrew_NothingWritten` (direct: no ResendRequest, no Logout, no bound);
  `TooHighLogout107.Mark_LateParseFailure_Closes_NoBound`; `TooHighLogout107.SecondWhilePending_NoSecondFromAdmin` (D12).
- D11a to D11d (U-8, I-3): a vetoed twin of each claim cell above:
  `TooHighLogout107.ClaimedByLaterEnding_Vetoed_RejectAfterItsLogout_NoReset`,
  `TooHighLogout107.ClaimedByGracefulClose_Vetoed_RejectAfterItsLogout_NoReset`,
  `TooHighLogout107.ClaimedByGiveUp_Vetoed_RejectAfterItsLogout_NoReset`,
  `TooHighLogout107.BoundClaimRefused_Vetoed_RejectAfterTheLogoutInFlight_NoReset`; `TooHighLogout107.ClaimedByLaterEnding_CloseWaitsForTheOwedReset`
  (B-104-2); `TooHighLogout107.TerminalCloseWhilePending_NoOwedResetLater` (D11f: no stale owed reset after a reconnect).
- A2, A3 (U-9): `LogonSent107.FromAdminThrows_AppCallbackThrew_NoReset`, `LogonSent107.LateParseFailure_Closes_NoReset`
  (the reject cell is above).
- E1 (U-11): `ValidationOff107.OutOfSequenceLogout_KnobOn_EndsAndResets` (below and above NextNumIn, both roles: one plain
  reply with no Text, the event, `fromAdmin` once after the reply, NextNumIn unchanged, one `onLogout` with the pre-reset
  numbers, store {1, 1} at EOF); `ValidationOff107.OutOfSequenceLogout_KnobOff_EndsNumbersKept`;
  `ValidationOff107.FromAdminRejects_RejectAfterReply_NoReset`; `ValidationOff107.FromAdminThrows_AppCallbackThrew_NoReset`
  (direct); `ValidationOff107.LateParseFailure_Closes_NoReset`.
- E2-lower and E2-upper (U-14, ruling R10): the control `ValidationOff107.PossDupLogoutBelow_Ignored_StaysActive`
  (renamed from `ValidationOff107.PossDupLogout_Ignored_StaysActive` by R10's split: 43=Y with a valid 122, below
  NextNumIn; ignored, the session stays, `fromAdmin` 0); and `ValidationOff107.PossDupLogoutAbove_EndsAndResets`
  *(proposed)*: 43=Y with a valid 122, above NextNumIn, E1's readings, with a knob-off arm; RED on the base (ignored,
  stays Active). *(Ruling R11:)* the stage-1-refused frame above NextNumIn has two cells, as the section "T135" states
  them: `ValidationOff107.PossDupLogoutAbove_NoOrigSendingTime_RejectStaysActive` (row D7's validation-off half; a
  guard, GREEN on the base) and `ValidationOff107.PossDupLogoutAbove_LateOrigSendingTime_RejectLogoutReset_NoFromAdmin`
  (row D4's validation-off half; RED on the base on R and ev).
- U-13 (ruling R10): `TooHighLogout107.SilentEndingWhilePending_NoOwedResetLater` *(proposed)*: a frame failing the
  CompID check while a mark is pending, then a reconnect; the numbers kept on both connections, no owed reset.
- Rows outside the class with no 107 cell of their own (FR-006 asks the plan to cite the cell that pins each; tasks
  T091, T091a and T108a):
  - row A6: `LogoutWait105Acceptor.PreActiveTooLowLogon_PeerLogoutEndsWaitNoReset` (`session_105_tests`) reads the
    wait's end and the numbers, and no `fromAdmin` count, so `Outside107.PreActiveWait_PeerLogout_NoFromAdmin`
    *(proposed)* adds fA 0 and ev 0;
  - row B2: `OneMsgType101.W101_32_NonFixt_5ThenD_Reject14_NotLoggedOut` (`session_101_tests`), a 35=5 frame with a
    second MsgType: one Reject, the number consumed, the session Active;
  - rows D2, D6 and D7 (validation on): stage 1's and the PossDup arm's existing cells feed other MsgTypes, so
    `Outside107.PossDupLogoutAtNextNumIn_NoOrigSendingTime_RejectConsumedStaysActive`,
    `Outside107.PossDupLogoutBelow_ValidOrigSendingTime_IgnoredStaysActive` and
    `Outside107.PossDupLogoutBelow_NoOrigSendingTime_RejectStaysActive` *(proposed)* feed a Logout, and
    `Outside107.PossDupLogoutAbove_ResendOutstanding_NoOrigSendingTime_RejectStaysActive` *(proposed)* pins row D7's
    half above NextNumIn with a resend outstanding (validation on); row D7's validation-off half is pinned by `ValidationOff107.PossDupLogoutAbove_NoOrigSendingTime_RejectStaysActive`;
  - row D13: `TooHighLogoutState103.Acking_InSequenceFrameDrained_NextNumInUnchanged` drains a Heartbeat, so
    `TooHighLogout107.LogoutWhileTheBoundAcks_Drained_NoSecondFromAdmin` *(proposed)* drains a Logout.
- SC-002: the parity cell of the first frame class gains E1 and D10 among its routes.

**C ABI.** No RED cell is possible (D6). `Capi105Wait.PeersLogoutBelowNextNumIn_TooLowLogoutThenEofAtOnce` passing
unmodified is the C route's evidence for SC-003.

**Mutants:** quickstart §4; each new mechanism is deleted or moved, and a named cell goes RED.

## D9 — The class: every received Logout that ends the session (ruling R7)

**Decision.** On every route of the closed enumeration whose "Ends on it" is yes, the received Logout gets
(i) the `reset_on_logout` reset at a reset point after Disconnected, so `onLogout` sees the pre-reset
numbers, and (ii) one `fromAdmin`, except where the "Exception" column names a FIX-document or
correctness reason. The exceptions are keyed on the **frame class**, never on the route, so one frame
class gets one disposition on every route that ends on it (SC-002):

| Frame class | Reset | `fromAdmin` | Reason | Rows |
|---|---|---|---|---|
| a readable Logout, identity admitted, 34 valid, not 43=Y below NextNumIn, not refused by stage 1 | yes | yes | R7; QuickFIX calls `fromAdmin` for every Logout it processes and resets | A2, A3, A7, C1, C3, C4, C7, D1, D5, D8a, D8b, D9, D10, D11a–d, D14 (i, ii), D15, E1 (ruling R9), E2-upper (ruling R10), F1 |
| 43=Y below NextNumIn (any 122 on the armed route and, by ruling R13, in LogoutSent and LogonSent, which run no stage 1 (104 DQ-14); a valid 122 at the deadline) | yes | **no** | a possible duplicate: FIX-SL §4.8.7 (p. 39) and 021 row 6, which already keep it from the application on every route | C5, D8d; A2, A3, A7 (ruling R13) |
| 43=Y refused by stage 1 (122 missing, unparseable, or later than 52), on a route that runs stage 1: an event of stage 1, not a reading of the frame's 122; the armed wait, LogoutSent and LogonSent run none, so there such a frame at or above NextNumIn is the first row's (ruling R15(1)) | yes | **no** | the session layer refuses the frame: a Reject is for a message that "cannot be properly processed" (FIX-SL §9.4, p. 65) | D4 (with its halves above NextNumIn: validation off, ruling R11, or a resend outstanding), D8c |
| 34 missing, unparseable or 0 | **no** | **no** | missing: FIX-SL §4.5.3 (p. 27), "a serious application error" that terminates the connection; 0 or unparseable: not a valid MsgSeqNum (FIX 4.4 Vol. 1, p. 14: "SeqNum: … Value must be positive"), the correctness reason of fixpp's MsgSeqNum-0 ending; the frame is not processed as a Logout | C6, D3; A2, A3, A7 (ruling R13) |
| an identity the session refuses (BeginString, CompIDs, mTLS) | no | no | the rule of B-106-1: an unverified identity's frame changes nothing | A4, B1 |
| unreadable (a header fault, a late parse failure, an internal refusal of its number) | no | no | 092 contract C-2 and C-6, 092 FR-019 | A5, B3, C2 |
| the first frame of an acceptor | no | no | the Logon must be first (FIX-SL §4.8.8 Table 3, p. 39); no session exists | A1 |

**Routes outside the class** (the Logout does not end the session): A6, B2, D2, D6, D7 (with its halves above
NextNumIn, validation off, ruling R11, or a resend outstanding), D11f, D12, D13,
D14 (iii), E2-lower, and plan U-13's silent endings (no row; as D11f, ruling R10). FR-006 keeps each, except that
D11f's and U-13's `fromAdmin` now runs at receipt (U-7, ruling R9), before the session knows how it ends; their
numbers are kept. *(Ruling R9, U-11: E1 left this list. Ruling R10, U-14: E2's upper half left it.)*

**Parity decisions R7 forces** (each flagged for the orchestrator; the table states the choice; all three
confirmed by ruling R9):
- **P-1 (C6; A2, A3, A7 by ruling R13):** the armed route's reset for a Logout whose 34 is missing, unparseable or 0 is withdrawn,
  with its event, because the unarmed route (D3) ends silently and the documents give the reason for the
  stricter reading: §4.5.3 for a missing 34, the positive SeqNum of FIX 4.4 Vol. 1 for 0 or an unparseable value.
  The alternative (both reset) needs a reset on the silent ending of a frame that is not a valid Logout. All three
  engines process a Logout with 34 = 0 and reset; with a data dictionary they Reject one with no 34.
- **P-2 (C5, D8d; A2, A3, A7 by ruling R13):** no `fromAdmin` for a PossDup Logout below NextNumIn on any route, as 021 row 6 already
  gives it none unarmed (D6); its reset follows R7 on the routes that end. §4.8.7's "ignore" governs the frame's
  processing, so the application does not see it; the reset is not processing of the frame but the knob's effect on a
  session that ends, and where the session ends on the frame (C5: it resolves fixpp's own ending wait; D8d: the
  deadline's Logout ends it) the knob applies as on every ending of the class (R7).
- **P-3 (D4, D8c):** a Logout that stage 1 refuses resets (R7 names the Arm-D route) and reaches no
  `fromAdmin`; fixpp resets where QuickFIX/J does not.

**The too-high Logout's `fromAdmin` (R7 lifts 103 Risk R8).** Wherever the frame is in hand at the
acknowledgement (C4, D8b, D9), `fromAdmin` runs after fixpp's Logout, by R1's order. On the 103 mark route
(D10, D11a–d) the frame is in hand only at receipt, and there it runs (U-7, ruling R9; decision D11). Its rejecting or throwing
`fromAdmin` suppresses the reset, as on every route (FR-004).

**LogoutSent and LogonSent (A2, A3, A7).** Both end on the received Logout and reset today, with no
`fromAdmin` (104 DQ-14). After 107 each calls `fromAdmin` once, before Disconnected, through
`parse_and_dispatch_`, with the in-sequence path's throw and late-parse endings. Arm S's branch runs
whatever the knob, its mTLS gate first, so a knob-off session also delivers the Logout (A3) and a
refused identity draws the gate's event with either knob (A4). A rejecting `fromAdmin` writes no Reject
on either: in LogoutSent by R8, in LogonSent by U-9 (ruling R9: the session never became Active; a throw ends with
`app_callback_threw`, no reset). *(Ruling R13:)* each arm classifies the frame by MsgSeqNum(34) and PossDupFlag(43),
for the reset and `fromAdmin` only, before `fromAdmin` and after the mTLS gate: a 34 missing, unparseable or 0 gets
neither (P-1); a 43=Y Logout below NextNumIn, with any 122, gets the reset under the knob and no `fromAdmin` (P-2; the
reset as this table's row gives it). Whatever the class, the frame ends LogoutSent's wait (phase 1 woken) and
LogonSent's arm as today (104 DQ-14's ending); NextNumIn is not advanced. FR-012 has no exception for these states.
P-3's refused-PossDup case does not arise there: neither arm runs stage 1, so nothing refuses a PossDup frame.

**The take-over (D11a–d).** The claiming ending is fixpp's own Logout, which acknowledges the peer's
(103 D4.6). Under the knob the reset is made at that ending's Disconnected (R7), as the bound would have
made it, unless the mark carries `fromAdmin`'s veto, *(rulings R27, R28)* once the claiming Logout has its MsgSeqNum;
the mechanism is decision D11 (U-8). A terminal close, an engine stop or the transport's end (D11f) is not an
acknowledgement, and stays without a reset.

**Rationale.** Ruling R7: the class is defined once; QuickFIX calls `fromAdmin` for every Logout it
processes and resets on every one; each exception above is a FIX-document or correctness reason, applied
to the whole frame class.

**Alternatives.** Route-keyed exceptions (the 105 and 107 plan's FR-006 list): rejected by R7, because
they reproduce "the same Logout, different handling". Following QuickFIX on the exception rows: rejected
where a FIX document says otherwise (A1, C5, C6, D3, D4, D8c, D8d) or the identity is not verified (A4, B1).

## D10 — No Reject after fixpp's own Logout (ruling R8)

**Decision.** When fixpp is the logout initiator (its own Logout is on the wire or being written: the
armed wait, LogoutSent, the liveness give-up's Logout, `close(graceful)`'s Logout in flight), a rejecting
`fromAdmin` writes **no Reject**; the reset is not made and the session ends. Rows C1, C3, C4, C7, A7, D9
(when fixpp's Logout was the one in flight), D14 (i, ii) and D15. Where fixpp's Logout is the response (D1,
D5, D8a, D8b, D9 otherwise), R2's best-effort Reject after that Logout stays.

**The document.** FIX 4.4 with Errata 20030618, Volume 2, "Logout" (p. 25): "After sending the Logout
message, the logout initiator should not send any messages unless requested to do so by the logout
acceptor via a ResendRequest." A Reject is not requested by a ResendRequest, so it is excluded. The sentence binds
only the initiator: when fixpp's Logout is the response, fixpp is the logout acceptor, which it does not bind, so R2's
Reject after it stands (data-model E-11 defines the initiator as the side whose Logout came first). The same
sentence is what B-103-14 quotes for the send refusal. R8 rests on the FIX 4.4 text alone: the FIX
Session Layer of November 2020 (§4.6, p. 29) says the initiator "must wait for the peer to respond" and
has no such sentence. Extracted text and page re-derivation: `pdftotext -layout` over
`fix-44_VOL-2_w_Errata_20030618.pdf` from the parent repository's
`research/G19-fix-fpml-iso20022/research/FIX-4.4-Specification-with-20030618-Errata-2573.zip`, the page counted by
form feeds (the edition "The documents" names).

**What changes besides the new branch.** The armed in-sequence route (C1, `on_inbound_active_logout_`
after `resolve_ending_wait_`) writes its best-effort Reject today and no cell pins it (U-6): R8 changes
it too, so its cell is RED-first. QuickFIX writes a Reject there and stays in its logout state (C++
`Session::next`'s catch list; J `handleExceptionAndRejectMessage`; Go `processReject`): a departure the
document requires, recorded.

**Interpretation, confirmed by ruling R9 (I-1).** R8 names the armed route; D10 applies its reason (fixpp is the logout initiator) to
LogoutSent, the liveness give-up's Logout in flight and `close(graceful)`'s Logout in flight (rows A7, D9 when a
Logout is in flight, D14, D15), which the FIX 4.4 sentence covers equally.

**Alternatives.** R2's Reject on every route: rejected by R8 (the document takes priority).

## D11 — Ruling R9: the mark's `fromAdmin` (U-7), the take-over's reset (U-8), the validation-off Logout (U-11)

Decision D11 is this section; the enumeration's rows D11a to D11f are routes it serves.

**The mark's `fromAdmin` (U-7, ruled: at receipt).** In `on_inbound_active_too_high_logout_`, on the branch that sets
the mark only (phase `none`; from both callers, route (a) and route (b)), in this order:
1. the mark set, as today;
2. `fromAdmin` through `parse_and_dispatch_` (the arm is handed the frame and its route, where today it has only the
   number), so B-103-7's refusal of a send while the mark is pending covers a send from inside it (INV-107-2);
3. the bound spawned, as today;
4. back in the caller: fixpp's ResendRequest on route (a), none on route (b), as today.

Its endings: a reject sets the mark's veto and the route goes on as today; a throw clears the mark before any spawn,
records Disconnected and returns `app_callback_threw`, with nothing written (no ResendRequest, no Logout), as on every
route a throw ends (D2 reason 2); a late parse failure clears the mark and closes (`close_on_late_parse_failure_`). A
second too-high Logout while the mark is set (D12) reaches no `fromAdmin`: the call sits in the mark-setting branch;
at the gap deadline the receipt sub-arm skips it too (ruling R19; row D8b).
The immediate acknowledgement (D9) keeps `fromAdmin` after its reply (R1). `acknowledge_peer_logout_` is shared with
the bound, which has no frame, so the immediate branch hands it the frame and the bound hands it none; neither the
bound nor a claim site calls `fromAdmin` again. Ruling R9's reason: the session is still Active at receipt, so R1's
hazard (a send overtaking the ending Logout) does not arise; QuickFIX calls `fromAdmin` at the same point. Because
the call precedes the ending, D11f's endings have delivered it too; they stay outside the class, numbers kept.

**The veto at the acknowledgement (plan I-3, confirmed by ruling R10).** A vetoed mark suppresses the reset wherever the mark is
acknowledged or claimed, and its Reject (RefSeqNum(45) the mark's S) is the best-effort Reject of R2, written after the
Logout that acknowledges or claims the mark: the bound's (D10), a later frame's ending through `send_ending_logout_`
(D11a), `close(graceful)`'s (D11b), the liveness give-up's (D11c), and the Logout in flight at the bound's refused
claim (D11d); *(rulings R27, R28)* after a claiming Logout only once it has its MsgSeqNum (decision D11). R8 does not apply on any of them: `on_inbound_active_too_high_logout_` sets the mark only when no Logout
of fixpp's is in flight and no close or stop has begun, so on every mark route the peer's Logout came first and the
peer, not fixpp, is the logout initiator; fixpp's Logout is the response (103 D4.6), as on D1. The peer's in-sequence
Logout's claim (D11e, ruling R16) and the receipt sub-arm's claim (one site for its four callers: Arm B (rows D5, F1),
the gap deadline (D8a, D8b), the knob-off arm (E1) and the PossDup arm (E2-upper); ruling R19) read
the veto too: data-model E-13's rows for them. A terminal close,
a stop or the transport (D11f) writes nothing. Alternative: the Reject at receipt, where QuickFIX writes it (its
`fromAdmin` catch), the mark carrying only the veto, so nothing is written after a Logout of fixpp's; not taken,
because the U-7 candidate R9 chose defers it; ruling R10 confirmed the placement above (plan I-3).

**The take-over's reset (U-8, designed here).** The observable is the enumeration's: under the knob, unless the mark
carries a veto, the reset at the claiming ending's Disconnected, after `onLogout`, *(ruling R27)* once the claiming
Logout has its MsgSeqNum (below).
- The decision is the claiming site's, not `claim_peer_logout_none_`'s: `close()` calls that helper for both modes at
  one position, and `Engine::stop()` calls it too, but only an acknowledging claim owes the reset. The helper reports
  whether it moved a pending mark to `none`, and the mark's veto only when it did: a claim that moved no mark reports no
  veto (tasks T112; ruling R20). The reason is a stale veto. The mark's setter in `on_inbound_active_too_high_logout_`
  assigns the whole struct, so the veto is cleared only when the next mark is set; a claim that moves the phase to
  `none` leaves the veto as it was, and `install_reconnected_transport` writes only the phase. After a silent ending the
  same `Session` can reconnect in place, so a helper that reported the veto without a move would let connection 2's
  first claim with no mark (row D11e's) read connection 1's veto: no reset, and a Reject for the old S (tasks T107a's
  silent-ending pair, M50 arm (b)).
- The acknowledging claims are `send_ending_logout_`'s (D11a), `close(graceful)`'s (D11b), the liveness give-up's
  (D11c) and the bound's refused claim (D11d). One session-strand flag holds the owed reset from the claim to the
  consuming ending's tail; the bound's refused claim sets it for the Logout in flight, whose ending reads it. The receipt sub-arm's claim sets
  no owed reset (ruling R19): its own reset point is the reset, as on D11e. *(Ruling R26.)* The flag is one three-valued field
  (data-model E-13), `none`, `reset` or `reject`, which also holds a vetoed claim's owed Reject; the sub-arm's vetoed
  claim records `reject` there, and its unvetoed claim still records nothing. *(Ruling R27.)* A record is acted on only once the claiming Logout has its
  MsgSeqNum (below).
- The consumer, after its own Disconnected, runs `acknowledge_peer_logout_`'s reset-point sequence (cancellation state
  reset, `enter_receipt_reset_point_`, `run_receipt_reset_unit_`, restored), through one statement macro shared with that
  function (tasks T033, in `FIXPP_INBOUND_SPLIT_AWAIT`'s form, so it adds no coroutine frame; Gate A round 2, N-2),
  so the sites cannot drift, and clears the flag. A unit failure is logged, not retried (104 RT-4).
- `close()`'s wait (B-104-2): a consumer in an inbound pump frame (`send_ending_logout_`) holds the receipt `pending`
  (data-model E-2) from its claim to its reset point, so a `close()` begun meanwhile waits for it. `close(graceful)`
  runs its own owed reset in its body after its Disconnected and sets no marker, so it never waits on itself. The
  give-up and an in-flight ending outside a pump frame enter the reset point with the marker `none`, as the bound does.
  A `close()` begun between such a claim and its ending's Disconnected therefore does not wait for the owed reset
  through the marker; *(ruling R28 (3))* what becomes of the record if it ends the session first is the consumption
  rule below.
- *(Ruling R27, superseding the exit-keyed rule of rulings R23 (1), R24 (1), R25 and R26.)* The owed outcome is keyed
  on one point per writer, not on a list of exits: the record becomes actionable when the claiming Logout gets its
  MsgSeqNum, at the success of its writer's `seqnum_mgr_.assign_outbound()` await (`inbound_logout_leaf_`'s for D11a,
  D11c and the receipt sub-arm, `run_logout_phase1`'s for D11b, the Logout in flight's writer's for D11d), or at the
  claim when that Logout already had its number (data-model E-13 names the points and that hand-off). Every consumer
  (close's body, the give-up's tail, `send_ending_logout_`'s tail, the in-flight ending at D11d, the receipt sub-arm)
  acts on an actionable record and clears one that is not, with no reset and no Reject. *(Ruling R28 (3).)* A record
  keyed to a Logout in flight is consumed only once that Logout's writer has resolved (it assigned, or failed before
  assigning), by the writer's own completion path or by the consumer that joins it, never by close's body while that
  writer is unresolved; when close's grace ends its wait first, a reset due at the writer's later assignment is still
  made (a reset needs no transport) and the Reject is not written (data-model E-13, "When a record is consumed";
  mutant M51 arm (g), tasks T122d). So a Logout that got its number
  resets after a store or write failure, an unanswered wait or the cut route, and one that never got its number resets
  nothing and draws no Reject: the `toAdmin` throw, the failed assignment, the replay gate's refusal, the build failure
  and a timer that wins before the assignment and the writer never assigns (FR-004, data-model E-3 step 2, F-5, as ruling R25 corrected their
  reason: "a Logout that never got its number resets nothing"). The replay gate's refusal and the build failure are
  R27's departure from R25, which kept their reset by its rule against that reason; data-model E-13's D11b reading (i),
  at which no writer runs, and reading (ii)'s grace running out before the give-up's assignment, where that leaf then
  never assigns, follow from the same rule and *(ruling R28 (2))* are departures too, listed with R27's (tasks T156). The earlier rules were exit lists, and each review found an exit that fit none of their cases (the replay
  gate's refusal, the build failure, the poll-join's timer before `toAdmin`). The unanswered Logout stays D11b's own
  observable route, past the point, pinned with phase 1's deadline ending the wait (tasks T105). No flag-setting path
  reaches `install_reconnected_transport` with the flag set (tasks T022 re-checks this, D11d's hand-off first; tasks
  T106b to T106d; mutant M51, tasks T122d).
- *(Ruling R26; Gate A loop instance 2 round 3, N-1.)* R24 (2)'s Reject gate is keyed the way the reset is: a vetoed
  acknowledging claim records its owed Reject in the same field (data-model E-13), *(ruling R27)* acted on under the
  same keying as the reset (above), and every writer of that Reject (close's body, the give-up's tail, `send_ending_logout_`'s, the
  in-flight ending at D11d, the receipt sub-arm) reads it there. R25's text keyed it on a `run_logout_phase1`
  out-parameter, which sees only phase 1's own Logout: on D11b's reading (ii) close takes the poll-join and phase 1 never
  runs, so a give-up leaf whose `toAdmin` threw would have been followed by close's Reject, against R24 (2) and plan
  I-3. The out-parameter is dropped (nothing else read it), and so is the give-up's read of its leaf's result. Each
  consumer reads the field and sets it to `none` with no suspension between, so a record is acted on once, by the first
  consumer to reach it that *(ruling R28 (3))* may consume it (above). Phase 1's return for a Logout already in flight does not wait for that Logout to end; whether it
  can be reached once `closing` is committed is tasks T022's. Cells: tasks T106d (reading (ii)'s throwing twin); mutant
  M51 arm (d), widened to close's waiting route (tasks T122d).
- Nothing is owed, and the flag is cleared with no reset, wherever the mark is cleared without an acknowledgement:
  `close(terminal)`, `Engine::stop()`, the transport reinstall, the exception exits that clear the mark (the bound's
  handler, the spawn's catch, the receipt's throw), and plan U-13's silent endings, as ruled by R10 (outside the class, as D11f). A flag that
  survived them would reset a later connection's numbers, which 104 RR-2 forbids (Risk R10).
- The mark's veto and the owed flag (*(ruling R26)* one field for the owed reset and the owed Reject) are the C++ layout change of D6 (as amended by R9).

**The validation-off Logout (U-11, included; U-14, included by ruling R10).** With `validate_sequence_numbers` off and no wait armed, the knob-off
arm hands a 35=5 frame without 43=Y, at any number off NextNumIn, to D4's receipt sub-arm, where today it delivers it
and stays Active:
1. D4 step 1 (the receipt owner, the pending mark claimed and, by ruling R19, its veto read; whether a mark can be
   pending here at all is tasks T113a's reading, since the too-high arm sets the mark only with validation on), without step 0: the knob-off arm has no W-8 absorption
   today, so a Logout during the liveness give-up's write keeps its `fromAdmin` and takes this route with the leaf
   writing none, as D14 (i) and (ii) do (FR-006 loses nothing);
2. the plain reply Logout, `acknowledge_peer_logout_`'s (no Text: the sequence check whose result FIX-SL §4.8.1's Text
   reports is off), kind reply; with fixpp's own Logout in flight the leaf writes none, as on D14 and D15;
3. the event; 4. `fromAdmin` after the reply (R1), with D4 step 4's endings: a reject draws R2's Reject after the reply,
   or none when fixpp's own Logout was in flight (R8); a throw, `app_callback_threw`; a late parse failure, the close;
5. no persist: NextNumIn not advanced (028 S4's deliver-without-advance, unchanged for every other frame);
6. Disconnected; 7. under the knob, unless rejected or thrown, the reset point; 8. the close at the frame's exit.
QuickFIX ends the session on such a Logout (no number check for a Logout: `fromAdmin`, a plain reply, the reset), so
only R1's order and NextNumIn depart (D7). The route is not C-reachable (D6). *(Ruling R10, U-14:)* a PossDup Logout
above NextNumIn with validation off that stage 1 passed (E2-upper) takes the same steps: the PossDup arm, which runs
before the knob-off arm, hands a 35=5 frame above NextNumIn to them instead of ignoring it, and the endings are E1's.
Below NextNumIn (E2-lower) the PossDup arm still ignores it (FIX-SL §4.8.7, P-2). Stage 1 runs before both arms, so
a frame it refuses never reaches them (section "T135").

**U-12 (the literal reading rejected).** No change: a PossDup Logout at or above NextNumIn is processed (rows D1, C1,
C4, D8b, D9, D10), as FIX-TC 2(e) says: "If already received then ignore the message, otherwise accept and process the
message" (p. 9; 2(e) is stated for a MsgSeqNum(34) lower than expected, and U-12 reads its "otherwise" for a number not
yet received).

**U-10 (outside the class).** D14 (iii) is unchanged and recorded as limitation L-107-1 (D7).

## T135 — PossDup Logout above NextNumIn, validation off, OrigSendingTime missing/late: findings and ruling R11

**The point** (tasks.md T135; enumeration E2-upper; ruling R10, U-14). With sequence validation off and no ending wait
armed, a peer Logout with PossDupFlag(43)=Y and MsgSeqNum(34) above NextNumIn, whose OrigSendingTime(122) is missing,
present but unparseable, or later than SendingTime(52): does stage 1's OrigSendingTime check run first, or is the
Logout processed per U-14? Readings at `b93b8a28` (the branch changes no `src/`), by symbol; re-derive with
`codegraph_explore` or `git grep -n '<symbol>'`. This section proposed; ruling R11 (2026-11-28) took option (A).

**The knob.** `SessionConfig::validate_sequence_numbers` (`include/fixpp/session/session_config.hpp`, default true;
TOML key `validate_sequence_numbers`, read in `src/config/scalar_mappers.cpp`; no C setter, quickstart §1). Off
(028 S2, S4): Guard (4) of `Session::on_inbound_active_` skips the too-high arm, so no ResendRequest, no
AwaitingResend and no 103 mark; `on_inbound_active_out_of_sequence_` skips its 103 ResendRequest and Logout branches
and Arm B, and its knob-off arm delivers a refused frame without advancing NextNumIn. `SeqnumManager::check_inbound`
still classifies the number. The knob gates neither stage 1 nor the PossDup arm.

**fixpp, validation off (the point's frame).** In `Session::on_inbound_active_`: the response test applies only with a
wait armed; Guard (3) exempts 35=5; Guard (4) parses MsgSeqNum(34), skips the too-high arm on its
`cfg_.validate_sequence_numbers` term, then runs stage 1 (`on_inbound_active_poss_dup_`) for every 43=Y frame
other than 35=4, **before** `check_inbound`. Only when stage 1 returns `nullopt` (122 validated) does the frame
reach `check_inbound` and `on_inbound_active_out_of_sequence_`, where the PossDup arm precedes the knob-off arm. So
stage 1 runs first. Its arms, for a number above NextNumIn:
- **122 missing (Arm C) or present and unparseable (RC#1):** `resend_gap_deadline_` first, which cannot fire: no
  resend is outstanding with the knob off, because `ReconnectFsm::enter_awaiting_resend`'s only caller is
  `on_inbound_active_too_high_`, reached only through the knob-gated too-high arm (recipe:
  `git grep -n 'enter_awaiting_resend(' -- src`, then read the caller's guard). Then `consume_rejected_seqnum_`,
  whose `check_inbound` refuses a number above NextNumIn, so nothing is consumed. Then one Reject (371=122, 373=1).
  The session stays Active: no Logout, no event, no `fromAdmin`, no reset. These are row D7's observables; the frame
  does not end the session.
- **122 later than 52 (Arm D):** `consume_rejected_seqnum_` (nothing consumed), one Reject (371=122, 373=10), then
  `send_ending_logout_`, which arms no wait for the peer's own Logout (105 T143c); the session ends. Today there is no
  event, no `fromAdmin` and no reset. This is row D4's route and frame class, which after 107 resets under the knob
  and reaches no `fromAdmin` (D9, P-3).
- **122 parses, 52 does not:** stage 1 falls through (Arm D's comment: only 35=3 and 35=5 reach it, Guard (3) having
  ended any other type); the frame is E2-upper's.

So T135's "If it runs, the frame is stage-1-refused (D9's class: reset, no `fromAdmin`)" holds for the late-122
half. The missing or unparseable half does not end the session.

**fixpp, validation on (the same bytes), for contrast.**
- No resend outstanding: the too-high arm precedes stage 1, so the frame goes to `on_inbound_active_too_high_` and
  `on_inbound_active_too_high_logout_` (the 103 mark or the immediate acknowledgement, rows D9 and D10). 122 is never
  read: the frame is processed as a Logout and, after 107, reaches `fromAdmin` (R7).
- A resend outstanding: the too-high arm is skipped on its `is_awaiting_resend()` term and stage 1 runs. A missing
  122 meets the deadline (D8c) or draws Arm C's Reject; a late one takes Arm D (row D4 names "unless a resend is
  outstanding").
- Fixpp's ending wait armed: the response test precedes stage 1 (C4, at any 122).

**Observation for the orchestrator (not proposed for 107).** With validation on and no resend outstanding, and on the
armed wait, these bytes never reach stage 1, because the too-high arm and the response test run before it. A PossDup
Logout above NextNumIn with a missing or late 122 is therefore processed as a Logout there (C4, D9, D10), and after 107
it reaches `fromAdmin`. Two things follow:
- The too-high arm runs before stage 1 by the 021 order: the stage-1 comment in `Session::on_inbound_active_` says
  "forward gaps still ResendRequest per engine parity — user decision 2026-06-04". So "refused by stage 1" depends on
  the route above NextNumIn today.
- (A) does not create that dependence; (B) would extend it to validation off.

**The documents.**
- FIX-TC §4.5.1, Scenario 2 "Receive Message Standard Header" (PDF p. 9), applies to every received message:
  - (g) "PossDupFlag(43) set to Y and OrigSendingTime(122) not specified": "Send Reject(35=3) message with
    SessionRejectReason(373) set to 1 (Required tag missing)" and "Increment NextNumIn". No MsgSeqNum(34) condition.
  - (f) "OrigSendingTime(122) specified is greater than SendingTime(52) and MsgSeqNum(34) as expected": a Reject with
    373=10, "Increment NextNumIn", and optionally a Logout and the disconnect. Stated for the expected number only.
- FIX 4.4 Vol. 2's test cases 2(f) and 2(g) (p. 40) and FIXT 1.1's (`FIX_Transport_1.1.doc`, read with `catdoc`)
  say the same.
- The header tables: FIX-SL p. 63 and FIX 4.4 Vol. 2 p. 13. 122 is "Required for message retransmitted as a result of
  a ResendRequest".
- FIX-TC Scenario 13 (p. 14): "Receive valid Logout(35=5) request message unsolicited" draws the acknowledgement. A
  PossDup Logout that fails Scenario 2's header test is not a valid one.
- FIX-SL §9.4 (p. 65): a Reject is for a message "received but cannot be properly processed".
- Silent on a mode that turns off the sequence check (an engine setting, not a FIX concept), so silent on how that
  mode orders against the 122 check.
- FIX-SL §4.8.8 Table 3 (p. 39) has a Logout above NextNumIn draw a ResendRequest before the acknowledgement. The knob
  forgoes that by design (028).
- 2(g)'s "Increment NextNumIn" presumes a frame at NextNumIn. fixpp#423's rule consumes only in sequence, and with
  the knob off nothing advances off NextNumIn (028 S4), so here nothing is consumed.

**The engines** (read-only checkouts in the parent's `reference-engines/`, versions as above).
- **QuickFIX C++** (`src/C++/Session.cpp`): `Session::nextLogout` calls `Session::verify(logout, false, false)`.
  It reads no number, and `Session::doPossDup`, the only 122 check, is reached only from `Session::doTargetTooLow`,
  that is, only on `verify`'s `checkTooLow` path, which a Logout never takes.
  - So C++ processes this frame whatever its 122: `fromAdmin` in `verify`, the reply, the increment, the reset
    under ResetOnLogout, and the disconnect.
  - C++ has no ValidateSequenceNumbers setting (no match under `src/C++`), so there is no "validation off"
    equivalent. Its Logout path behaves as validation off would for every Logout.
- **QuickFIX/J** (`quickfixj-core/src/main/java/quickfix/Session.java`): `Session.nextLogout` calls
  `Session.verify(logout, false, false)`.
  - The too-high and too-low block is skipped, but `if (isPossibleDuplicate(msg) && !validatePossDup(msg))` sits
    outside it. It runs at any number and whatever `ValidateSequenceNumbers`, which only feeds the two check
    arguments of `Session.verify(Message)`.
  - `Session.validatePossDup`:
    - 122 > 52: `generateReject` (373=10, RefTagID 122) and `generateLogout(BAD_ORIG_TIME_TEXT)`, then `false`. No
      `fromAdmin`, no reset and no disconnect in `nextLogout`.
    - 122 missing, with `RequiresOrigSendingTime` (default true, `DefaultSessionFactory`; QFJ-703): a Reject with
      373=1, then `false`, and the session stays logged on. With the setting N, the frame passes and is processed.
  - So J's order is fixpp's.
- **QuickFIX/Go** (`in_session.go`, `session.go`): `inSession.handleLogout` calls
  `session.verifySelect(msg, false, false, true)`.
  - It has no 122 check. Go's 122 check is in `inSession.doTargetTooLow`, reached only on a too-low refusal of
    `verify`.
  - It processes the frame: `fromAdmin`, the reply, the reset.
  - It has no sequence-validation setting (`config/configuration.go`).

**The candidates.**
- **(A) Stage 1 first, as at the base for every knob setting.** The missing or unparseable half draws a Reject
  (373=1), consumes nothing and keeps the session Active: outside the class, with row D7's observables. The late half
  draws a Reject (373=10) and the Logout, and ends the session: row D4's frame class, the reset under the knob and no
  `fromAdmin`. No code change: T138 changes the PossDup arm, which stage 1 precedes.
- **(B) Skip stage 1 for a 35=5 frame above NextNumIn with validation off**, as the too-high arm does with validation
  on. The frame is then processed per U-14 (E2-upper): the plain reply, `fromAdmin` and the reset. This is QuickFIX
  C++'s and Go's result.

**Ruled (A) by R11 (2026-11-28).** With validation off, stage 1 runs before the PossDup and knob-off arms, as it does at the
base. A PossDup Logout above NextNumIn whose 122 is missing or unparseable draws Reject(373=1) and the session stays
Active (outside the class). One whose 122 is later than 52 draws Reject(373=10), then the Logout, and ends the session
with row D4's disposition: the reset under the knob, no `fromAdmin`. Reasons:
1. **The documents first.** FIX-TC 2(g) Rejects a PossDup message without 122 with no MsgSeqNum condition, and a
   Logout that fails it is not Scenario 13's "valid" Logout. Validation off removes the sequence check (028), not the
   header check. 2(f) is stated for the expected number, but fixpp already applies Arm D off it (below NextNumIn, and
   above it while a resend is outstanding, row D4). (A) keeps one disposition for the frame class wherever stage 1
   runs (SC-002, D9).
2. **Correctness.** The missing-122 Reject is not U-11's defect, which was a peer's Logout silently ignored: the peer
   receives a Reject naming tag 122 and can send a well-formed Logout. The late-122 frame ends the session, as 2(f)'s
   optional Logout and disconnect allow.
3. **QuickFIX.**
   - QuickFIX/J gives the same order whatever `ValidateSequenceNumbers`.
   - The departure from QuickFIX C++, the drop-in target, is the one decision D7 already records for row D4 (Arm D's Logout resets
     and reaches no `fromAdmin`, where QuickFIX C++ and Go process it).
   - The owner rule's second step (QuickFIX where the documents are silent) does not reach this point, because 2(g)
     speaks to it.
   - **Name for B&L:** C++ checks no 122 on a Logout on any route.
     - 122 missing or unparseable: fixpp Rejects and stays Active, where C++ processes the Logout (`fromAdmin`, the
       reply, the reset).
     - 122 later than 52: fixpp Rejects, writes its Logout, resets under the knob and calls no `fromAdmin`.
   - Do this by widening decision D7's existing row-D4 Departures row to "at or below NextNumIn, or above it with validation off or
     a resend outstanding", and adding the missing-122 half to the same row. Add no new row.

**Applied with ruling R11:**
- **Enumeration.**
  - Row D4's condition gains "or above it with sequence validation off".
  - Row D7's gains "or, with validation off, above NextNumIn".
  - Both keep their dispositions, and no row is added (R7's closed enumeration).
- **Cells for T134.**
  - `ValidationOff107.PossDupLogoutAbove_NoOrigSendingTime_RejectStaysActive`. Asserts Rj 1 (373=1), W none, fA 0,
    R unchanged, NextNumIn unchanged, stays Active. GREEN on the base: a guard of the mutant below.
  - `ValidationOff107.PossDupLogoutAbove_LateOrigSendingTime_RejectLogoutReset_NoFromAdmin`. Asserts Rj 1 (373=10),
    then the Logout, ev 1, fA 0, R {1, 1} under the knob, EOF. RED on the base: R and ev, as
    `ArmD107.KnobOn_RejectLogoutThenReset_NoFromAdmin`.
- **Mutant M43** (quickstart §4; tasks T143a): a change that routes a stage-1-refused 43=Y Logout above NextNumIn
  with validation off to the sub-arm, in two arms: (a) stage 1 moved after the PossDup arm; (b) stage 1 bypassed for
  every 35=5 frame. Both cells go RED under each arm; under arm (b) the Logout guards of rows D2 and D7 with
  validation on (tasks T091a) go RED too.

**Under (B), not taken:**
- The two cells read E2-upper's values instead.
- Stage 1 gains a 35=5, validation-off, above-NextNumIn bypass.
- B&L records a departure from QuickFIX/J and from FIX-TC 2(g).

## Supersession (each named in the code comment that changes it)

- B-103-7's "The too-high Logout reaches no `fromAdmin`" and 103 Risk R8: lifted by ruling R7 (D9); the comment at
  `on_inbound_active_too_high_logout_` and `acknowledge_peer_logout_` that says no out-of-sequence frame reaches
  `fromAdmin` names "107 (B126, fixpp#719), ruling R7".
- `on_inbound_logout_sent_`'s "no fromAdmin/fromApp dispatch" and arm S's "runs no fromAdmin" (104 RU-2, O19, W10):
  superseded by D9 for the Logout; arm S's "with the knob off the branch does not run" is superseded too (A3).
  *(Ruling R13:)* `on_inbound_logout_sent_`'s "The frame's MsgSeqNum is not read" (104 RR-3): the arm reads 34 and 43 to
  classify the frame (D9); NextNumIn is still not advanced. The new comment names "107 (B126, fixpp#719), ruling R13".
- `on_inbound_active_logout_`'s "fromAdmin reject on Logout: emit Reject(35=3) but still disconnect": narrowed by ruling
  R8 to the routes where fixpp's Logout is the response (D10).
- *(Ruling R43 (a):)* 019 FR-005's "engine emits session Reject(35=3)" on a `fromAdmin` reject: narrowed by rulings R8
  and R41 (3), since on some routes of a received Logout no Reject is sent (B-107-1). `Application::fromAdmin`'s comment
  (`include/fixpp/session/application.hpp`) says the engine may emit one and names "107 (B126, fixpp#719), rulings R8
  and R41 (3)"; the 019 T016 header line in `on_inbound_active_logout_` names "107 (B126, fixpp#719), rulings R8 and
  R43 (c)".
- 105 contract C-2.8's "a claimed pending too-high mark's receipt does not reset" and 104 DQ-12: superseded by D9 for
  D11a to D11d.

- 105 T143b's "NextNumIn is not advanced, fromAdmin is not called and no receipt reset is made" (the banner of the 105 T143b
  cells and Arm B's comment): superseded by 107 D2 to D4; the new comment names "107 (B126, fixpp#719)".
- 103 research D9's "Arm B ... ends the session" for a Logout: replaced by D4's route.
- B-103-10's "no `fromAdmin` ... and no event", for the peer's own Logout (D7).
- `on_inbound_ending_response_`'s comment "Off NextNumIn, acknowledge_peer_logout_'s shape, with no number consumed, no
  persist and no fromAdmin": superseded for E-1's frame by 107 D5 (OR-7, ruling R5), and since ruling R7 for every
  frame off NextNumIn but a PossDup one below it; for a MsgSeqNum(34) missing, unparseable or 0 its event and reset are
  withdrawn (D9 P-1, ruling R9). The new comment names "107 (B126, fixpp#719), ruling R5" and "ruling R9 (P-1)".
- *(Ruling R7, P-3:)* `on_inbound_active_poss_dup_`'s Arm D comment ("Reject(371=122, 373=10) + Logout + Disconnect"):
  the ending gains the event and the reset under the knob (D9 P-3); the comment tasks T093 writes names "107 (B126,
  fixpp#719), ruling R7".
- *(Ruling R11:)* supersedes no comment or recorded decision: stage 1's order is the base's (section "T135"), and its
  widening of rows D4 and D7 changes no code beyond the class's.
- `resend_gap_deadline_`'s comment ("through send_ending_logout_ ... unless the frame at the deadline is itself the
  peer's Logout (T143c)"; the T143c it names is 105 T143c): a peer Logout without 43=Y at the deadline leaves `send_ending_logout_` for the receipt sub-arm
  (D5, OR-6 and D4); the comment names the sub-arm.
- *(Ruling R41 (4):)* the gap deadline's own ending (fixpp#537 D-537-5; 105 T143c) for a PossDupFlag(43)=Y Logout below
  NextNumIn with a valid OrigSendingTime(122), at `on_inbound_active_out_of_sequence_`'s deadline site: superseded by
  ruling R7 (P-2, row D8d); the frame takes the receipt sub-arm with the deadline's Logout, without `fromAdmin`. The
  comment at that site names "107 (B126, fixpp#719), ruling R7".
- *(Ruling R41 (4):)* the banners of 105 T143c's cells in `tests/session/test_105_logout_wait.cpp`, which pinned no
  `fromAdmin` and no reset for the peer's Logout. At the gap deadline: `PeerLogoutAboveNextNumInAtGapDeadline_*` and
  `PeerLogoutBelowNextNumInAtGapDeadline_*` are superseded by 107 D5 (the receipt sub-arm), and
  `PeerPossDupLogoutNoOrigSendingTimeAtGapDeadline_*` by ruling R7 (row D8c). At the OrigSendingTime Reject's site (43=Y
  at NextNumIn with a late 122): `PeerPossDupLogoutLateOrigSendingTime_*` by ruling R7 (row D4, P-3). Each is re-pinned
  with its banner, and each banner names "107 (B126, fixpp#719)" with its decision.
- 105 T042's banner "fromAdmin called for the peer's Logout only at NextNumIn" (in
  `tests/session/test_105_logout_wait.cpp`): rewritten with the re-pinned cells (D8).
- *(Ruling R9:)* the knob-off arm's "Stay Active, counter unchanged (no advance)" (028 T009, S4) for a Logout without
  43=Y: superseded by D11 (U-11); the new comment names "107 (B126, fixpp#719), ruling R9".
- *(Ruling R9:)* B-103-7's "QuickFIX C++ calls `fromAdmin` at receipt; fixpp does not (Risk R8)": fixpp calls it at
  receipt (U-7); the comments of `on_inbound_active_too_high_logout_` (its declaration and its mark-setting branch) and
  of `acknowledge_peer_logout_` ("Shared by the immediate acknowledgement ... and the bound") state the frame each
  caller hands it (D11).
- *(Ruling R9:)* `claims_pending_one_delivery`'s comment in `tests/session/test_104_reset_on_logout.cpp` ("only the
  in-sequence Logout's arm hands the frame to fromAdmin") and the banner of
  `TooHighLogoutState103.H_LogoutResentInSequence_OneAckFromAdminOnce` ("fromAdmin once, for the resent frame"):
  rewritten with their re-pins (D8).

- *(Ruling R10:)* the PossDup arm's "Admin possdup: always silently ignore (row 6)" (021 T005, Stage 2) for a Logout
  above NextNumIn with sequence validation off: superseded by D11 (U-14); the new comment names "107 (B126, fixpp#719),
  ruling R10".

## Risks

- **R1. The receipt and `close()`.** A receipt opened without its owner at entry trips `enter_receipt_reset_point_`'s
  Debug assertion or lets `close()` race the reset. Bound by D4 step 1 and the `CloseDuringTheReceipt_*` cell with its
  mutant.
- **R2. `send_ending_logout_`'s Disconnected.** Reusing it unchanged puts `onLogout` before `fromAdmin` (F-1). Bound by the
  `Order_*` cell.
- **R3. Over-reach to the frozen routes.** Bound by D1's predicate and the FR-006 controls.
- **R4. The deadline's Text.** The deadline's Logout keeps its Text(58); bound by the re-pinned deadline cell.
- **R5. The `fromAdmin` predicate on several sites** (risk, not ruling R5). Arm B, the deadline site and the armed branch
  each test E-1's terms; a site that tests fewer (no 43=Y term, a too-high frame admitted, or a MsgSeqNum(34) of 0 read as
  below NextNumIn) gives `fromAdmin` to a frame that ruling R5 and 103's Risk R8 exclude. Bound by one predicate shared by
  those sites and quickstart §4's M12, M14 and M17.
- **R6. A reset on a frame FR-006 freezes** (risk, not ruling R6). Routing every 35=5 frame at the deadline site to the
  sub-arm would also reset the PossDup Logout there. *(Amended by ruling R7:)* the PossDup Logout at the deadline now
  resets (D8c, D8d); the risk becomes a reset or `fromAdmin` on a frame outside the class (D6, D7, E2-lower, D14 (iii),
  and D11f's and U-13's reset; E1 left the list with ruling R9, E2-upper with ruling R10). Bound by the outside-the-class controls and the parity cells.
- **R7. A route the enumeration missed.** Bound by the enumeration's recipe (every MsgType-5 test, every mark claim,
  every ending write) run again at tasks time; a site the recipe finds that no row covers is a defect of this table,
  reported, not a scope change.
- **R8. Reject suppression too wide or too narrow.** R8's rule keys on "fixpp's own Logout is on the wire or being
  written"; a site that tests only the armed wait misses LogoutSent, the give-up and close's phase 1 (D10). Bound by the
  R8 cells of D8 on each of those rows.
- **R9. `fromAdmin` at the wrong point of the mark route** (ruling R9, U-7): before the mark is set (a send from it
  would be admitted), after the bound's spawn (a throw would leave a live bound), or outside the mark-setting branch (a
  second too-high Logout would draw a second call). Bound by D8's D10 cells and quickstart §4's M29 to M31; at the gap
  deadline (ruling R19) by tasks T106a and M49.
- **R10. An owed claim reset, or a veto, that leaks** (U-8): one that survives a terminal ending, a stop or a transport
  reinstall would reset a later connection's numbers (104 RR-2). Bound by `TerminalCloseWhilePending_NoOwedResetLater`
  (the numbers) and, *(ruling R23, re-keyed by ruling R27)* by construction, decision D11's keying: every flag-setting
  ending reaches a consumer, which acts on an actionable record and clears one that is not, so M33 (the flag kept across
  the reinstall) has no cell (tasks T121), and the exits before the assignment point are bound by tasks T106b to T106d
  and M51. *(Ruling R20.)* A veto read on a later connection would suppress that connection's reset and write a Reject
  for the old S (decision D11's stale veto). Bound by tasks T107a's pairs and M50 (tasks T122c), arm (b) for the
  in-place reconnect.
