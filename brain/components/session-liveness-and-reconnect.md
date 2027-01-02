---
type: Flow Decision Map
title: Liveness, heartbeat and reconnect — the timeout family
description: Three coroutines that decide a peer is gone. Their invariants and enforcement sites; the constants are deliberately not reproduced.
status: stable
refs:
  - include/fixpp/session/reconnect_fsm.hpp
  - include/fixpp/session/session.hpp
  - src/session/session.cpp
  - src/session/engine.cpp
  - .specify/536-537-538-recovery-liveness.md
  - specs/093-inbound-frame-dispositions/contracts/inbound-frame-dispositions.md
  - specs/105-transport-liveness/research.md
  - specs/105-transport-liveness/data-model.md
  - specs/106-logon-guards-write-bounds/research.md
  - specs/109-active-refusal-endings/research.md
  - specs/109-active-refusal-endings/data-model.md
  - spec/behaviors-and-limitations.md
codegraph_entry: [run_liveness_loop, run_read_pump, drive_reconnect_attempt, drive_reconnect, ReconnectFsm]
constitution: ["§XI.2"]
---

# Liveness, heartbeat and reconnect

> ## ⚠️ The CODE is authoritative. This page is not.
>
> SecondBrain is a **consultant**, not a source of truth. It points you at the right files and explains
> **why** a decision was taken and what was **rejected** — that half is historical and does not change
> retroactively. It does **not** establish what the code does today.
>
> **Anything here describing current behaviour is a LEAD TO CHECK, not a fact to cite.** Verify against
> source before you rely on it, and cite the source, not this page.
>
> This page exists because signed-off design documents rotted. **It has no immunity from that** — a page
> trusted instead of read becomes the next fossil, and it would be a worse one, because it is the page
> people come to for the fossil list.

## Participants

`run_liveness_loop`, `drive_reconnect`, `drive_reconnect_attempt`, `run_logout_phase1` — derive the
current list with `python3 tools/brain_inventory.py --census`, never from a list written here.

> ## ⛔ CORRECTION 2026-08-31 — three names this page used to list are DEAD STUBS
>
> `run_heartbeat_cadence`, `run_inbound_liveness_watch` and `drive_logout` in
> `src/session/reconnect_fsm.cpp` have **one-line bodies** (`co_return expected_t<void>{};`). Their own
> comments say the logic is *"deferred to Phase 4"* and *"lives in session.cpp run_liveness_loop() for
> Phase 3."* **The live implementation is `Session::run_liveness_loop()`.**
>
> This page previously cited two of those stubs as the enforcement site for its two headline
> invariants. **It pointed readers at empty functions** — the exact fossil class this bundle exists to
> prevent, committed by the bundle. Found by a blind agent during the A4 measurement, not by review.
>
> ⭐ **Root cause, and it is the transferable part:** `brain_inventory.py` derives "long-lived
> coroutines" from a **signature**, and a stub has a signature. A declaration-shaped instrument cannot
> tell a flow from a placeholder. **Re-derive before trusting any name here** — measure the body, do
> not match the signature:
>
> ```bash
> python3 tools/brain_inventory.py --census    # now flags stubs; see the STUB marker
> ```
>
> ⚠️ **Since 105 the stubs are gone** (FR-013, fixpp#559 sites 2 and 3): `drive_logout`, `run_heartbeat_cadence`,
> `run_inbound_liveness_watch` and the other caller-less members of `ReconnectFsm` are deleted, with two of its
> constructor's parameters (B&L `B-105-7`). The correction above stays as the record of why this page once
> pointed at them. Re-derive: `git grep -nE 'drive_logout|run_heartbeat_cadence|run_inbound_liveness_watch' -- src include`.
>
> ⚠️ **Superseded by 105, by name** (frozen bundles, annotated here, not edited): `specs/005-session-establishment-fsm/research.md`
> D-8's TestRequest threshold of 1 × HeartBtInt (now T, default 1.2 × HeartBtInt, the give-up at 2T, 105 research D6);
> `specs/013-session-reconnect-binding/`'s readings that the transport stays open after a liveness or Logout ending
> (every ending closes its connection, 105 contract C-1); 092 contract C-2 O-1 and 093 FR-006 phase (b) for a refused
> connection's close (105 FR-007); 103 Arm B's disclosure and 104's DQ-8 (`L-103-5`, closed by 105's R-2 wait).

## Invariants, and where each is enforced

| Invariant | Why | Enforced at |
|---|---|---|
| **Liveness escalates in two stages — probe, then terminate** | a silent peer and a dead peer are indistinguishable from one missed interval; the probe disambiguates before the session is torn down | **`Session::run_liveness_loop()`** in `src/session/session.cpp` — ⚠️ **not** `run_inbound_liveness_watch`, which is a stub (see the correction above). FR-004 / FR-007. **The two thresholds are NOT reproduced here** — read the source: since 105 they are T, `test_request_threshold` or `detail::default_test_request_threshold`, and the give-up instants `detail::test_request_give_up_instant` and `detail::held_test_request_cap` (`src/session/read_first_frame_bounded.hpp`), as `run_liveness_loop` uses them (105 data-model E-4). ⚠️ **Amended by 106:** the loop no longer decides the give-up alone; the connection bound (`Session::decide_give_up_`, `spawn_connection_bound_`) may decide it while the loop is suspended in a write, and while the loop's own emit has not returned the instant is `detail::held_test_request_cap`'s (106 research D3, D4; `B-106-3`). A copied constant is what rots |
| **The outbound timer is armed on Active entry, rearmed on every outbound, cancelled on Disconnected entry** | the cadence is *"nothing sent for HeartBtInt"*, not *"every HeartBtInt"* — so any outbound resets it and an idle session sends the minimum | **`Session::run_liveness_loop()`** — ⚠️ **not** `run_heartbeat_cadence`, which is a stub |
| **The inbound deadline the loop sleeps to moves on every frame that is neither garbled nor faulty** | the owner's ruling R-1 on #516 (093): any such frame proves the peer is alive. Before 093 only a frame reaching the end of the Active arm moved it, so a peer whose traffic took an early return (a too-high frame, a GapFill, a Reject, …) drew a TestRequest | one write to `last_inbound_steady_` in the LogonReceived/Active arm of `on_inbound_frame`, after the fault and third-field checks; B&L `B-093-9`. Garbled and faulty frames do not move it (`B-092-5`) |
| **Until the first Active, a third timeout ends the connection: the establishment deadline** (093, `logon_timeout_ms`) | establishment had no bound, and 093's disregard of garbled frames before Logon would otherwise let a peer hold a connection open forever. It runs on the engine's clock and has no effect after the first Active, so it never races the liveness loop | `run_read_pump` (loop-head test) and `run_accept_loop` (the first-frame read) in `src/session/engine.cpp`; B&L `B-093-4` |
| **An inbound Heartbeat's `TestReqID(112)` must match the most recent outbound TestRequest** — ⚠️ **since 105 the 112 rule is contract C-5.4 / `B-105-5`** (absent answers; an earlier TestRequest's 112 of this connection neither answers nor ends; only one never sent on this connection ends it; not compared with none pending). ⚠️ **That last part is superseded by 109** (research D9, contract C-6, `B-105-5` amended): no other 112 answers or ends, the TestRequest stays pending, and the window of sent ids is removed | an unmatched reply proves liveness of *something*, not of the exchange being probed | FR-006 → `session_testreqid_mismatch`, a slot kept but no longer reported (109) |
| **Reconnect mints a FRESH `Transport` per attempt; the dead instance is destroyed first** | a `Transport` is never reused across attempts | `drive_reconnect_attempt`; disclosed as **`B-012-2`** |
| **All elapsed/threshold measurements use `steady_now()`, not `now()`** | `now()` is not promised monotonic, so a wall-clock step would fire or suppress timeouts spuriously | disclosed as **`B-007-3`** |

## Surprising shipped behaviour — read the B&L rows, not this page

- **`B-005-6`** — `HeartBtInt=0` disables heartbeating **entirely**: no timers run at all. An
  operator expecting a default cadence gets none.
- **`L-009-2`** — TestRequest ID uniqueness is **per-session-lifetime only** and wraps at
  `UINT32_MAX`; not unique across sessions or restarts.
- **`B-536-1`, `L-536-1`** — a session's close no longer sweeps the clock, so it no longer stops the
  liveness loops of the other sessions on that clock; an explicit `Clock::cancel_sleeps()` still ends
  every loop on the clock, and nothing restarts them.
- **`B-537-2`, `B-537-3`, `L-537-1`** — while a resend is outstanding: the deadline of an unfilled gap,
  a too-high Heartbeat that answers a pending TestRequest, and the one pattern with no ending.

⚠️ **A limitation is open only if it is in the LIVE B&L file.** Resolved rows move to
`spec/behaviors-and-limitations-closed.md`, so a repo-wide grep reports closed ones as open.

## Where the reconnect *decisions* live

`drive_reconnect_attempt` is also the initiator's connect+handshake path, reused by
`run_connect_loop` — which is why the acceptor and initiator paths converge on one
`handshake_result`. See [`engine-accept-path`](./engine-accept-path.md) for the acceptor half.

## The liveness loop, an unfilled gap, and the initiator's Logon emission (fixpp#536 / #537; note §10)

The design is `.specify/536-537-538-recovery-liveness.md` (§3 for the loop, §4 for the gap, §10 for the
Logon emission). Its rejected alternatives for #536 and #537 are on [`session`](./session.md).

- **How `close()` ends this session's loop (D-536-2).** Not by sweeping the clock: by its own root
  cancellation, which the loop accepts because it resets its cancellation filter to total
  immediately before each of its two sleeps, and reaches its TestRequest's grace sleep only while the
  session is Active. The reset is needed because every Heartbeat or TestRequest the loop sends takes
  the sequence-number lock, and the lock sequence leaves the coroutine thread with a terminal filter
  (fixpp#583). Measured before the fix: a loop that had sent a frame ignored `close`'s total
  cancellation and `close` waited for the sweep (the note's §3.4).
- **The deadline of an unfilled gap is not in the loop (D-537-5, ruling R-6).** It is checked when a
  frame above the expected number arrives; no timer is added and no line of the loop changes. The
  dead-peer ending stays the loop's: an unanswered TestRequest, then a silent `Disconnected` at the
  grace check. A too-high Heartbeat answers a pending TestRequest (D-537-6, D-537-8), so a live peer
  that answers is ended by the deadline's Logout and not by the grace check.
- **The initiator's Logon emission (D-OUT-5, ruling R-20).** `emit_initiator_logon_`, which
  `Session::open` and `Session::drive_reconnect` both await, takes any exception out of its awaits,
  records `Disconnected`, clears `hydrating_`, leaves its caller with no cancellation recorded, and
  returns `store_cancelled` for a cancellation, at any store call of it. Before, a cancellation thrown
  by an await left `open()` as an exception with the state `LogonSent` and `hydrating_` set.
  **Rejected:** `dispatch_aborted` from that handler, v0.9's code (a cancelled hydration read would
  then return one code or the other by timing); its own batch (R-20).
- **The boundary ruling R-22 leaves.** A cancellation that reaches `drive_reconnect` before the Logon
  emission, in the backoff wait, the connect, the TLS handshake or just after the connection is up,
  still ends as a returned error or a thrown exception by timing, and after a successful connect can
  leave the session `LogonSent` with a live transport. That is fixpp#585 (batch B47), not fixed here;
  the note's §10.5 has the routes.
