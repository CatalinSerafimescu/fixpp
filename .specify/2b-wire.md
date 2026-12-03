# Design Doc 2b — Wire: Framer, Parser, Offset Table, Writer, Validator

> **Status:** Draft v0.2 — Gate A round 1 converged
> **Date:** 2026-05-07
> **Owner:** `fixpp::wire` (`src/wire/` + `include/fixpp/wire/`).
> **Inherits:** `[arch §4.3]` (wire surface), `[arch §5.2]` (allocator policy), `[arch §5.3]` (error model), `[arch §5.5]` (lifetime model), `[arch §6]` (plugin pattern — `Validator` is now a runtime-virtual plugin, not a concept-bound template; see §4.6 + Appendix C), `[arch §10]` (handoff requirements), `[arch §11 row 1]` (hybrid offset-table measurement spike).
> **Cites:** `[const §VIII.5]` (hot-path discipline; zero `new`/`delete` between parse and `fromApp`), `[const §X.2]` (no C++ leakage through C ABI — wire is invisible to C ABI), `[const §XIV.2]` (≤5 pure-virtual on plugin interfaces), `[const §XVII.1]` (Codex Gate A before `/tasks`), `[const §VI.5]` (Normative References), `[FIX50SP2 §3]` (Tag=Value encoding, BodyLength, CheckSum, repeating groups, Length+Data), `[FIX50SP2 §3.3]` (field data types — `Length` integer; feeds 2a), `[FIX50SP2 §2.1]` (Session-Reject SessionRejectReason 2 — tag not defined for this message type), `[SYN §3.1 Q1]` (offset table eager/lazy decision), `[SYN §3.1 Q2]` (typed-accessor flyweight + lifetime contract), `[SYN §3.1 Q3]` (repeating-group representation), `[SYN §3.1 Q4]` (custom-field handling).
> **Catalogue rows owned (in part):** **W-001..W-014** (Tag=Value, header/trailer, BodyLength, CheckSum, repeating groups incl. nested, Length+Data, all FIX data types, pipelined framing, zero-copy parser, offset-table O(1) lookup, serializer, validator), **OSS-006** (header-only zero-copy parser), **OSS-008** (offset-table layer over iterator parser), **OSS-013** (multi-message TCP framing), and the **parse / serialize / validate behavior** of every generated typed message under `A-001..A-034` / `M-001..M-012` / `P-001..P-008` / `C-001..C-003` / `R-001..R-005` / `N-001..N-003` (Appendix A). Wire owns *how bytes go on/off the wire*; the typed *classes themselves* are owned by **2c**; *field data type representation* is owned by **2a** (decimal) and 2c (everything else).
> **Convergence log:** see end-of-doc Appendix C — addresses Codex `codex_2b_wire_review.md` (3 P1, 5 P2, 2 P3) and Opus adversarial `opus_2b_wire_adversarial_review.md` (10 Codex verdicts including 3 P2→P1 escalations + 2 clusters into Root cause #1; 4 new P1 / 4 new P2 / 2 new P3; 3 root causes).

---

## 1. Goals

1. Define the five public wire primitives — `Framer`, `Parser`, `OffsetTable`, `Writer`, `Validator` — and the `View` flyweight base they share, so every higher layer (typed messages from **2c**, session FSM from `2d`-adjacent modules, MessageStore from **2e**, C-ABI accessors from **2i**, tap from **2l**) compiles against a single, locked surface.
2. Lock the **flyweight + caller-owned-buffer** model `[SYN §3.1 Q2]`: views never own bytes; lifetime is the buffer's; enforcement is layered (`[[clang::lifetimebound]]` on Clang; debug-build generation counters trap on use-after-reuse).
3. Lock the **hybrid offset-table** access model `[SYN §3.1 Q1]`: eager when consumer goes through the typed dictionary surface (random-access intent); lazy on the raw iterator path (streaming intent); choice templated by access mode — *no runtime branch on the hot path*.
4. Lock the **repeating-group representation** `[SYN §3.1 Q3]`: typed `group_view<T>` is the default; `.iter()` opt-out skips group-index construction for streaming callers.
5. Lock the **custom-field handling** `[SYN §3.1 Q4]`: opaque round-trip preservation by default; `unknown_fields()` filtered view over the offset table; no vector materialization; per-session dialect overlays (COM-011, owned by **2c**) promote known-unknowns into the typed surface.

   Updated (098-dialect-overlay): an overlay does not promote a tag into the typed surface. 098's overlay is applied when the dictionary is loaded and yields one merged dictionary; a field the overlay adds is declared there, so it is not an unknown field, and it is read by tag, because the typed tier reflects the base dictionary (L-098-2 in `spec/behaviors-and-limitations.md`).

6. Specify the **framing** discipline: multi-message TCP reads, partial-read carry-over, BodyLength + CheckSum verification *before* the parser sees a frame.
7. Specify the **error surface** for wire failures (parse errors, validator errors, framer errors), routed through `[arch §5.3]`'s `expected_t<T>` and the `fixpp::core::error` enum.
8. Stay zero-allocation between parse and `fromApp` `[const §VIII.5]` and exception-free across the same window `[arch §5.3]`.

### 1.1 Scope boundary — what wire owns vs what it doesn't

Wire owns the *wire format mechanics* — bytes-in / bytes-out, structural validity, and the index over a parsed frame. It does **not** own:

- **Field representation types.** Decimal is `decimal<T>` from **2a**; integer/string/timestamp/UTCTimestamp/etc. are `dict::field_traits<...>` from **2c**. Wire calls into those traits' `from_chars` / `to_chars` at the byte boundary; it never re-implements field decoding.
- **Typed message classes.** `fixpp::v50sp2::NewOrderSingle{view}` is generated by **2c**. Wire provides the underlying `MessageView` and `OffsetTable`; codegen wraps them with typed accessors.
- **Session semantics.** Sequence numbers, gap fills, ResendRequest/Test Request — all session-FSM concerns owned by `2d`-adjacent (and the session module's own Phase 4 spec). Wire reports a parsed-and-structurally-valid frame upward; it does *not* know about MsgSeqNum invariants.
- **Application semantics.** Order-state-machine concerns belong in user code; wire does not interpret OrdStatus, ExecType, etc.
- **FIX dialect overlays.** Adding/replacing tag definitions for a counterparty-specific dialect is a **2c** concern (the dialect overlay re-binds `dict::FieldRef`s); wire just consumes whichever metadata table the dictionary hands over.

### 1.2 Magnitude domain — what the wire layer is sized for

> **Critical:** these caps are sized in the **right dimension**. The offset table allocates *one entry per field occurrence*, not per distinct tag. A `MarketDataIncrementalRefresh` with 100 instruments × 10 levels per side reuses ~30 distinct tags but emits ~6000 occurrences. v0.1 conflated the two; v0.2 caps in occurrence space.

- **Frame size.** Default `Framer` accepts frames up to **256 KiB** (`fixpp::wire::default_max_frame_bytes`). Above that → `error::wire_frame_too_large`. Configurable per-`SessionConfig`. Rationale, by venue / message type:
  - FX retail / single-instrument equities: typical inbound ≤ 4 KiB → ~64× headroom.
  - Equity options `SecurityList` over a single underlying (CBOE SPX, ~3000 active strikes): ~150 KiB → ~1.7× headroom. Tight; users on equity-options venues should raise to 1 MiB.
  - 1000-strike option-chain `MarketDataIncrementalRefresh`: ~200 KiB → ~1.28× headroom. Same caveat — raise the cap.
  - Default 256 KiB is *not* "10× headroom for everyone"; it's "comfortable for FX/equities, tight for options, raise for derivatives". Document this trade so users tune for their venue.
- **Offset-table entries.** Default cap of **4096 total field occurrences per message** in the offset table (`default_max_offset_entries`); configurable. Above → `error::wire_offset_table_full`. This is the load-bearing memory bound — a 4096-entry table is `4096 × 12 = 48 KiB` of arena (§4.4) plus a `8192-slot` open-address pointer overlay (32 KiB on a 4-byte slot). At the cap the offset table consumes ~80 KiB of the per-message arena before any hash-overlay rehash growth.
  Updated (100-wire-group-read-integrity): `error::wire_offset_table_full` has a second cause. The overlay build counts its probes against one per-build budget of `kMaxBuildProbe` per occurrence and fails with `wire_offset_table_full` when the budget is spent, clearing the table as the entry cap does (`OffsetTable::build`, research D1 of `specs/100-wire-group-read-integrity/`). Only a frame crafted against the per-process overlay seed reaches the budget; a frame within it indexes every distinct tag.
- **Repeating-group entries per instance.** Default cap of **4096 entries per group instance** (`default_max_group_entries_per_instance`); configurable. Above → `error::wire_group_too_large`. Per-instance, not aggregate (a `NewOrderList` with 100 orders × 50 legs each is allowed because no single instance exceeds 4096; a single 8192-entry leg block is not). Real-venue caveat: CME / equity-options `SecurityList` responses on full options chains can produce single group instances > 4096 (e.g., CME SPX equity options ≈ 3000 active strikes; some venue snapshots include inactive strikes pushing past 5000). Users on those venues raise to 65535 (the natural `uint16_t` saturation, since `NoXxx` is a FIX `NumInGroup` integer field) and accept the per-message-arena footprint that follows.
- **Tag numeric range.** `uint16_t` (0..65535) — covers FIX standard tag space (1..~5000) plus user-defined custom tags (5000..9999) plus dialect overlay headroom. Above → `error::wire_tag_out_of_range`. The offset-table entry is **12 bytes** (§4.4 — `uint16_t tag + uint32_t offset + uint32_t length + 2-byte group sub-index tail`), pinned by `static_assert` at the same site. *No separate distinct-tag cap*; the v0.1 "4096 distinct tags per message" cap is **deleted** — distinct-tag count was never the cost driver, and the `uint16_t` storage shape already saturates at 65535.

These are caller-tunable bounds, not invariants of the FIX spec; they exist to bound memory and DoS surface against a hostile peer. The `[arch §11 row 1]` measurement spike (§10 Q1) measures both the raw `entry[]` array and the hash overlay, in occurrence space, on the venue/message corpora named above.

## 2. Non-goals

- **No FIXP / SOFH / SBE encoding** in v1.0 (W-015, W-016 are P3 — post-v1 per `[arch §4.3]` catalogue list). The wire layer is structured to accommodate a future binary encoding (the `Parser`/`Writer`/`OffsetTable` split is encoding-neutral on paper), but the v1.0 bytes are exclusively Tag=Value SOH `[FIX50SP2 §3]`.
- **No checksum-bypass mode.** Some legacy QuickFIX users disable CheckSum verification for performance; we don't. CheckSum is *cheap* (an unsigned byte-sum modulo 256, not a hash — see §6.1 step 5 / §4.5 for the exact algorithm; v0.1 incorrectly described it as XOR) and skipping it loses a primary corruption signal. If a counterparty mandates skipping, the user wraps `Framer` with their own pre-validator — we do not provide a switch.
- **No allocation between parse and `fromApp`** `[const §VIII.5]`. The per-message arena (`SessionConfig::message_arena`, `[arch §5.2]`) is reset *after* `fromApp` returns, not during. Trait specializations that allocate (e.g., `decimal<cpp_dec_float>`) must use the arena; the wire layer always passes it.
- **No exceptions across the parse → `fromApp` boundary** `[arch §5.3]`. The five wire primitives are `noexcept` end-to-end; trait wrappers around throwing third-party libraries trap (`fixpp::core::detail::trap_throw`, see `2a §4.2 note`).
- **No session-FSM behavior.** Sequence checks, ResendRequest, TestRequest, etc., are **session-module-Phase-4** concerns. Wire reports `frame_parsed_ok` upward and leaves dispatch to the session FSM.
- **No bidirectional coupling with codegen.** Wire is a leaf module from codegen's perspective; codegen depends on wire (calls `Parser`/`Writer`), not the other way around. The `Validator` interface (§4.6 — runtime-virtual in v0.2) holds a `dict::table_view` *by value*; `dict::table_view` is itself a concept-shaped value type (defined in **2c**), so there is no virtual `wire/` → `dict/` runtime edge. The dict-side cost is N values per supported FIX version, not N templated `Validator` instantiations.

## 3. Inherited surface

From `[arch §4.3]`:

> `fixpp::wire::Parser` — header-only zero-copy parser; iterator + offset-table layered access.
> `fixpp::wire::OffsetTable` — `(tag, offset, length)` index, eager or lazy depending on access mode.
> `fixpp::wire::Writer` — serialiser over a caller-supplied buffer; auto BodyLength + CheckSum at commit.
> `fixpp::wire::Validator` — message-level structural and field-level type/required checks driven by dictionary metadata.
> `fixpp::wire::Framer` — multi-message TCP-read framing; partial-read handling.
>
> Lifetime contract (operationalised):
> - All views are flyweights over a caller-owned buffer.
> - C++ side: `[[clang::lifetimebound]]` on view constructors; partial on GCC; ignored on MSVC.
> - Debug-build runtime check: views hold a generation counter from the originating buffer pool. Access after buffer reuse traps.

From `[arch §10]` row 2b:

> Wire parser + offset table — eager/lazy hybrid, lifetime-contract enforcement, validator — cross-cutting hooks: §4.3 surface; §5.5 lifetimes.

From `[arch §11]` row 1:

> Eager vs lazy offset table — measurement spike to confirm Instrument-heavy footprint. Owner: 2b. Disposition: DECIDED hybrid `[SYN §3.1 Q1]`; spike pending.

This document refines that surface; it does **not** diverge.

## 4. Public API — C++

### 4.1 The `View` flyweight base

```cpp
// include/fixpp/wire/view.hpp
namespace fixpp::wire {

// All wire-layer views inherit the flyweight contract: zero-copy, no ownership,
// lifetime is the underlying buffer's. The base is empty at runtime; it exists
// to anchor the [[clang::lifetimebound]] markers and the debug-build generation
// counter.
class View {
public:
    constexpr View() noexcept = default;

    // [[clang::lifetimebound]] on `*this` here: the returned span aliases
    // the View's data, which itself aliases the originating buffer. Clang
    // chains the warning into the caller's lifetime context.
    [[nodiscard]] constexpr std::span<const std::byte>
    bytes() const noexcept [[clang::lifetimebound]]
        { return {data_, len_}; }
    [[nodiscard]] constexpr bool empty() const noexcept { return len_ == 0; }

protected:
    constexpr View(std::byte const* data [[clang::lifetimebound]],
                   std::size_t len,
                   detail::generation_token gen) noexcept
        : data_(data), len_(len)
#ifndef NDEBUG
        , gen_(gen)
#endif
    {}

#ifndef NDEBUG
    void check_alive() const noexcept;   // traps if gen_ != originating-pool's current generation
#else
    constexpr void check_alive() const noexcept {}
#endif

private:
    std::byte const* data_ {};
    std::size_t      len_  {};
#ifndef NDEBUG
    detail::generation_token gen_ {};
#endif
};

}  // namespace fixpp::wire
```

Notes:

- `[[clang::lifetimebound]]` on the constructor's `data` parameter triggers Clang's lifetime-check (best-effort warning). GCC honours it on parameters of view-returning functions. MSVC ignores; we accept that gap per `[const §IX.4]`.
- `detail::generation_token` is a 4-byte `(pool_id : uint16_t, gen : uint16_t)` POD. Release builds optimise it out (zero-sized member via `[[no_unique_address]]` plus `#ifndef NDEBUG`). Debug builds trap inside `check_alive()` if the originating pool has rotated past `gen`.
- Views are trivially copyable in release; debug adds the 4-byte token. We do not expose the token publicly — users can never mint a `View` directly, only receive one from `Parser` / `Framer`.

### 4.2 `Framer` — multi-message TCP framing

```cpp
// include/fixpp/wire/framer.hpp
namespace fixpp::wire {

class Framer {
public:
    struct Config {
        std::size_t max_frame_bytes = default_max_frame_bytes;     // 256 KiB
        // CheckSum verification is mandatory and not configurable. Per §2
        // non-goal "no checksum-bypass mode" and `[FIX50SP2 §3]` / W-005,
        // the only way to skip CheckSum is via `detail::framer_test_hooks`
        // in a tests/-only header — never the production API.
    };

    explicit Framer(Config c = {}) noexcept;

    // Feed bytes received from the transport. Returns zero or more complete
    // frame views into the caller-supplied `out` span; partial trailing bytes
    // are carried over inside `carry` for the next call.
    //
    // Lifetime: the returned span aliases `out`, and each frame_view inside
    // it aliases either `incoming` (when a complete frame fits in this feed)
    // or `carry` (when the previous feed left a partial that this feed
    // completed). Callers must NOT outlive `out`, `incoming`, or `carry`
    // across the next feed() call — the next feed() may rewrite carry's head
    // and the previous feed's incoming span is gone by then. Typical usage:
    // session FSM calls feed(), iterates the returned spans, hands each
    // frame_view to Parser::parse() synchronously, and never retains them.
    [[nodiscard]] expected_t<std::span<frame_view>>
    feed(std::span<const std::byte> incoming   [[clang::lifetimebound]],
         pmr_carry_buffer&          carry      [[clang::lifetimebound]],
         std::span<frame_view>      out        [[clang::lifetimebound]]) noexcept
        [[clang::lifetimebound]];

    // Diagnostic surface for partial-read state (used by tests and the tap).
    [[nodiscard]] std::size_t pending_bytes() const noexcept;
};

// pmr_carry_buffer wraps a fixed-capacity PMR vector sized to
// max_frame_bytes + small constant on construction (one allocation, lifetime
// of the session). It MUST be backed by a SessionConfig::framer_carry_arena
// (a session-lifetime PMR resource — typically a monotonic resource pinned
// to the session's lifetime), NOT by the per-message arena: carry by
// definition spans messages, so a per-message-reset arena would invalidate
// the carry between calls. The Framer never reallocates; bounded growth is
// rejected as `error::wire_frame_too_large` at the top of feed().
class pmr_carry_buffer { /* … */ };

// frame_view = bytes of one complete FIX message, BodyLength-validated and
// CheckSum-verified. Hand to Parser::parse() to get a MessageView.
class frame_view : public View {
public:
    // Body bytes (everything between 9=BodyLength's SOH and 10=CheckSum's '1').
    // Aliases the View's data; lifetime is the originating buffer's.
    [[nodiscard]] constexpr std::span<const std::byte>
    body() const noexcept [[clang::lifetimebound]];

    // (Note: the v0.1 frame_view::checksum() and body_length() accessors are
    // removed in v0.2. They returned values the caller had no reason to
    // re-verify — Framer already enforced both. If a debug introspection
    // need surfaces, reintroduce as `detail::frame_debug_view` in a
    // tests/-only header. Per Opus P3 — Codex round 2 of architecture
    // applied the same surface-discipline rule.)
};

}  // namespace fixpp::wire
```

Framing algorithm (§6.1):

1. Locate `8=FIXT.1.1` (or other BeginString) in the carry+incoming stream.
2. Parse `9=BodyLength` immediately after; reject if absent or non-numeric.
3. Locate the trailing `10=CheckSum` exactly `BodyLength` bytes past the byte after `9=...|`.
4. Verify `CheckSum` — **the unsigned byte-sum modulo 256** of every byte from the start of `8=...` through the SOH byte immediately preceding `10=` (per `[FIX50SP2 §3]` / W-005); compare to the parsed `10=NNN` (three ASCII digits, zero-padded). Mismatch → `error::wire_checksum_mismatch`.
5. If complete: emit a `frame_view` spanning the full `8=...|...|10=NNN|`. If partial: copy the trailing-incomplete bytes into `carry` and return.

The carry buffer is PMR-backed by `SessionConfig::framer_carry_arena` (session lifetime — see the `pmr_carry_buffer` comment above for why it cannot be the per-message arena). `Framer` itself owns no memory beyond its `Config`.

### 4.3 `Parser` — header-only zero-copy parser

```cpp
// include/fixpp/wire/parser.hpp
namespace fixpp::wire {

// Access mode is a compile-time selector — no runtime branch on the hot path.
// IterMode = streaming consumers (logger, tap); skips offset-table build.
// IndexMode = random-access consumers (typed messages, validator); eager build.
enum class access_mode { Iter, Index };

template <access_mode Mode = access_mode::Index>
class Parser {
public:
    // dict_metadata aliases a dictionary-table value (typically a static
    // constexpr instance generated by 2c, or a runtime overlay). The Parser
    // captures it by value (it is itself a value type — see §7.2 for the
    // dict::table_view shape) and does not extend its lifetime; callers must
    // ensure the dictionary outlives the Parser.
    explicit Parser(dict::table_view dict_metadata) noexcept;

    // Parse a checksummed frame. Returns a MessageView aliased into `frame`.
    // mr is the per-message arena; in Index mode the OffsetTable + hash
    // overlay are allocated here. In Iter mode mr is unused (offset table
    // is not built); pass nullptr or any resource — no calls land on it.
    [[nodiscard]] expected_t<MessageView<Mode>>
    parse(frame_view const& frame [[clang::lifetimebound]],
          std::pmr::memory_resource* mr) noexcept
        [[clang::lifetimebound]];

    // Allocation-free overload for Iter mode (mr would be unused anyway).
    [[nodiscard]] expected_t<MessageView<access_mode::Iter>>
    parse_iter(frame_view const& frame [[clang::lifetimebound]]) noexcept
        [[clang::lifetimebound]]
        requires (Mode == access_mode::Iter);
};

template <access_mode Mode>
class MessageView : public View {
public:
    // Common surface (both modes). All return-by-view accessors are
    // [[clang::lifetimebound]] on *this — the strings/iterators/views they
    // return alias the originating frame buffer's bytes; the MessageView
    // itself does not own them.

    [[nodiscard]] constexpr std::string_view
    msg_type() const noexcept [[clang::lifetimebound]];

    [[nodiscard]] constexpr std::uint32_t  msg_seq_num() const noexcept;

    [[nodiscard]] field_iterator
    begin() const noexcept [[clang::lifetimebound]];

    [[nodiscard]] field_iterator
    end() const noexcept [[clang::lifetimebound]];

    // Index-mode-only surface
    [[nodiscard]] OffsetTable const&
    offsets() const noexcept [[clang::lifetimebound]]
        requires (Mode == access_mode::Index);

    template <std::uint16_t Tag>
    [[nodiscard]] expected_t<field_view> get() const noexcept
        [[clang::lifetimebound]]
        requires (Mode == access_mode::Index);

    [[nodiscard]] expected_t<field_view>
    get(std::uint16_t tag) const noexcept [[clang::lifetimebound]]
        requires (Mode == access_mode::Index);

    // Repeating-group access (Index mode)
    template <std::uint16_t NoTag, class GroupT>
    [[nodiscard]] group_view<GroupT>
    group() const noexcept [[clang::lifetimebound]]
        requires (Mode == access_mode::Index);

    // Unknown-fields view (Index mode) — opaque round-trip, no vector materialization
    [[nodiscard]] unknown_fields_view
    unknown_fields() const noexcept [[clang::lifetimebound]]
        requires (Mode == access_mode::Index);
};

}  // namespace fixpp::wire
```

The two modes share `MessageView<>` via `requires`-constrained members; codegen instantiates `Parser<Index>` for typed access, the tap and logger instantiate `Parser<Iter>`. Each translation unit picks one — there is no runtime dispatch.

**`field_iterator` Length+Data handling.** The iterator must skip SOH bytes inside `data`-typed fields per `[FIX50SP2 §3]` Length+Data semantics. Because Iter mode is dict-free by design (§6.3 — the tap consumer never looks up tags), `field_iterator` cannot consult the runtime dictionary. v0.2 resolves this by using a **static `constexpr` table of FIX-standard Length+Data tag pairs** (`RawDataLength`/`RawData`, `XmlDataLen`/`XmlData`, `EncodedTextLen`/`EncodedText`, etc., enumerated from `[FIX50SP2 §3.3]`'s field-pair list) baked into `field_iterator`'s implementation. The table is exhaustive against the standard FIX 5.0 SP2 dictionary; dialect overlays that introduce *new* Length+Data pairs (rare; mostly venue-specific binary BLOB fields) need either Index mode (which has the runtime dict) or a 2c-supplied static-table specialization. This trade is logged as §10 Q5.

Updated (098-dialect-overlay): this paragraph predates fixpp#426. Since #426 `field_iterator` takes a `dict_hooks` value with no default and pairs Length+Data through it (`include/fixpp/wire/parser.hpp`), so Iter mode given a dictionary's hooks is not limited to the static table; 098 retired L-004-1, which still said it was. A pair an overlay adds between its own fields reaches Iter mode through those hooks; a site with no dictionary uses the standard table (L-426-1).

Updated (100-wire-group-read-integrity): `field_iterator` and the dictionary-backed `MessageView<Iter>` constructor now take the bundle as `dict_hooks const*` and hold the pointer, not a `dict_hooks` value; the bundle must outlive the iterator or the view (B-100-7).

### 4.4 `OffsetTable` — `(tag, offset, length)` index

```cpp
// include/fixpp/wire/offset_table.hpp
namespace fixpp::wire {

class OffsetTable {
public:
    struct entry {
        std::uint16_t tag;       // 0..65535 (uint16_t range; §1.2)
        std::uint32_t offset;    // byte offset into the originating frame
        std::uint32_t length;    // value length (after '=', before SOH)
        std::uint16_t group_index_link;
            // 0 = top-level (not part of any group); otherwise an index into
            // OffsetTable's group-sub-index table identifying which group
            // instance this entry belongs to. Compressed pointer; expanded
            // lazily by group(no_tag).
    };
    static_assert(sizeof(entry) == 12);
    static_assert(alignof(entry) == 4);   // packed; no padding holes

    // Eager construction during parse (Index mode). `mr` is captured into the
    // OffsetTable as a member; subsequent lazy allocations (e.g., group())
    // re-use it. Lifetime contract: `mr` MUST outlive the OffsetTable
    // (typically both live in the per-message arena, which the session FSM
    // resets after fromApp returns).
    OffsetTable(frame_view const& frame [[clang::lifetimebound]],
                std::pmr::memory_resource* mr [[clang::lifetimebound]]) noexcept;

    [[nodiscard]] expected_t<entry> find(std::uint16_t tag) const noexcept;     // O(1) average

    // Returned span aliases the OffsetTable's internal entry[] array (which
    // lives in the captured mr). [[clang::lifetimebound]] on *this binds the
    // span lifetime to the table.
    [[nodiscard]] std::span<entry const>
    entries() const noexcept [[clang::lifetimebound]];

    [[nodiscard]] std::size_t size() const noexcept;

    // Group sub-index — built lazily on first group(no_tag) access (most
    // consumers don't touch every group). Allocates from the captured mr;
    // reused across subsequent group() calls within the same OffsetTable
    // lifetime. Returned reference aliases the table.
    [[nodiscard]] expected_t<group_index const&>
    group(std::uint16_t no_tag) const noexcept [[clang::lifetimebound]];
};

}  // namespace fixpp::wire
```

Memory shape (occurrence-keyed, per §1.2):

- `entry` is 12 bytes. Real-message footprints (top-level entries + active group sub-indices), all from the per-message arena:
  - Logon / Heartbeat / Test Request: ~10–20 entries ⇒ 120–240 B.
  - NewOrderSingle (single instrument, no allocation legs): ~25 entries ⇒ 300 B.
  - NewOrderList (10 orders × 5 legs): ~600 entries ⇒ ~7.2 KiB.
  - MarketDataIncrementalRefresh (100 instruments × 10 levels): ~6000 entries ⇒ ~72 KiB raw + ~32 KiB hash overlay = ~104 KiB. **Past the 4096 default cap** — a venue producing this needs `default_max_offset_entries` raised; users on options/derivatives venues must tune.
  - Worst-case at the default cap: 4096 entries × 12 B + 8192-slot pointer overlay ≈ 80 KiB.
- The lookup overlay is open-addressing robin-hood, capacity = next-power-of-two ≥ 1.25 × n. Average O(1); worst case O(n). The spike (§10 Q1) confirms the chosen load factor against the venue corpora named in §1.2.
  Updated (100-wire-group-read-integrity): the overlay is open addressing with linear probing that keeps each tag's first occurrence; it does not displace entries, so it is not robin-hood. The build's total probe work is bounded by the per-build probe budget (the §1.2 note); `find()` is unchanged.
- The group sub-index is a `pmr::vector<pmr::vector<entry>>`-shaped structure on the same arena: outer vector is one entry per group instance, inner vectors are the entries for that instance. Built on demand for the requested `no_tag` only — `MessageView` instances that touch only the typed accessors don't pay for groups they don't read. Reused across subsequent `group<>()` calls within the same `MessageView` lifetime.

### 4.5 `Writer` — serializer

Updated (W1, `.specify/688-707-559-wire-headroom-token.md` D-559-1, fixpp#559): the constructor took a `scratch_mr` for group bookkeeping that was never built: `open_group` writes the count up front and closing a group writes nothing. `Writer` is constructed from its destination alone and allocates nothing, with or without groups; the signature below is as built.

```cpp
// include/fixpp/wire/writer.hpp
namespace fixpp::wire {

class Writer {
public:
    // dst is the caller-supplied output buffer (typically session's send arena).
    // Writer aliases dst, which must outlive the Writer; it allocates nothing.
    explicit Writer(std::span<std::byte> dst [[clang::lifetimebound]]) noexcept;

    // Type-erased append; the typed overloads below are the normal callers.
    [[nodiscard]] expected_t<void>
    append_raw(std::uint16_t tag, std::span<const std::byte> value) noexcept;

    // Typed convenience overloads — dispatch to the field's traits' to_chars.
    template <class T>
    [[nodiscard]] expected_t<void> append(std::uint16_t tag, T const& v) noexcept;

    // Repeating-group helpers: open NoXxx, append entries, close to seal counts.
    // Returned group_writer aliases *this; nesting must close in LIFO order.
    [[nodiscard]] expected_t<group_writer>
    open_group(std::uint16_t no_tag, std::uint32_t count) noexcept
        [[clang::lifetimebound]];

    // Commit fills in BodyLength (tag 9) and CheckSum (tag 10) and returns the
    // total byte count written. After commit, the Writer is consumed.
    [[nodiscard]] expected_t<std::size_t> commit() && noexcept;

    [[nodiscard]] std::size_t bytes_written() const noexcept;
};

class group_writer {
public:
    [[nodiscard]] expected_t<void>
    append_field(std::uint16_t tag, std::span<const std::byte> value) noexcept;
    template <class T>
    [[nodiscard]] expected_t<void>
    append_field(std::uint16_t tag, T const& v) noexcept;
    void close() && noexcept;        // RAII fallback if not explicitly closed
};

}  // namespace fixpp::wire
```

`Writer::commit()` algorithm — **digit-only BodyLength**, no space padding (per `[FIX50SP2 §3]` / `[FIX50SP2 §3.3]` `Length` data type, which forbids padding):

1. While the user appends fields, the writer tracks `body_start_offset` (the byte position where `35=MsgType...|...` begins) and `body_end_offset` (the byte position immediately *before* `10=CheckSum`'s `1` character).
2. At `commit()`, compute `body_length = body_end_offset - body_start_offset`.
3. Render `body_length` as a digit-only ASCII integer (1..10 digits for BodyLength up to `default_max_frame_bytes` = 256 KiB ⇒ ≤ 6 digits in practice).
4. Determine the gap between the placeholder (which `Writer` reserved with the *correct* digit count via a pre-flight estimate at first `append_*` call — when the in-progress body is committed, the estimate is upper-bound by `bytes_written` so far, which is monotonically known) and the actual digit count. If the estimate overshot by `k` bytes, `memmove` the body left by `k` bytes to close the gap. Worst case: a single 256-KiB `memmove`; bounded.
5. Compute CheckSum: **unsigned byte-sum modulo 256** of every byte from `8=...` through the SOH preceding `10=`. Render as 3 ASCII digits, zero-padded.

Rationale for digit-only over space-padded: `[FIX50SP2 §3.3]`'s `Length` definition is "Integer field representing the length of an integer value… without leading zeroes or sign character" — leading spaces are not permitted, and digit-strict counterparties (e.g., QuickFIX's strict-mode parser, several venue gateways) will reject a `9=   123|` frame outright. The `memmove` cost (one move per message, bounded by frame size) is amortized into the `Writer::commit ≤ 80 ns` Tier 1 ceiling (§6.6) on representative 20-tag messages; for 200-tag Instrument-heavy messages the ceiling relaxes to ≤ 800 ns (also recorded in §6.6 v0.2).

### 4.6 `Validator` — runtime-virtual plugin interface

> **v0.2 design change.** v0.1 made `Validator` a concept-bound template parameterized by `DictTableView`. That sidestepped — rather than satisfied — the `[const §XIV.2]` plugin cap, broke the constitutional plugin pattern (`Validator` was the only "interface" with no runtime substitution), and forced per-FIX-version template instantiation that conflicts with the engine's "one symbol set per build" goal (`[arch §4.1]`, mirrored in 2a's `FIXPP_DECIMAL_T` rule). v0.2 makes `Validator` a runtime-virtual interface with **exactly 5 pure-virtuals** — within the cap — with a `dictionary_driven_validator` default implementation that internally consults the dictionary metadata. Users wanting stricter rules (regulator overlays, dialect strict-mode toggles) inject a different impl at session-construct time without rebuilding. Per Opus adversarial NEW P1.

```cpp
// include/fixpp/wire/validator.hpp
namespace fixpp::wire {

// Plugin interface — exactly 5 pure-virtual methods (`[const §XIV.2]` cap).
// Default impl: dictionary_driven_validator (in src/wire/, separately).
class Validator {
public:
    virtual ~Validator() noexcept = default;

    // Whole-message validation. Walks every present dictionary-known field
    // and applies (a) header/trailer order, (b) required-field presence,
    // (c) field-level type/enum/length checks, (d) conditional-required
    // rules per `[FIX50SP2 §3.4]`. Returns OK ONLY IF every dictionary-known
    // field present in the message has been type-checked by the impl.
    [[nodiscard]] virtual expected_t<void>
    validate(MessageView<access_mode::Index> const& msg,
             std::pmr::memory_resource* scratch_mr) const noexcept = 0;

    // Defense-in-depth re-check, invoked by typed accessors when users call
    // strongly-typed get<Tag>(). When validate(msg) has already cleared the
    // message, this is redundant for fields that validate(msg) checked; it
    // remains as a safety net for code paths that bypass validate() (e.g.,
    // C-ABI accessors that hand a tag/value pair directly to user code).
    [[nodiscard]] virtual expected_t<void>
    validate_field(std::uint16_t tag,
                   std::span<const std::byte> value) const noexcept = 0;

    // Required-field set for a given MsgType — exposed for callers that
    // want to drive validate() externally (e.g., the conformance test
    // harness; the C-ABI `fixpp_msg_required_fields` introspection).
    [[nodiscard]] virtual std::span<std::uint16_t const>
    required_fields(std::string_view msg_type) const noexcept = 0;

    // Is `tag` declared for `msg_type` per the dictionary? Drives the
    // dictionary-known-but-invalid-for-msg-type case (§6.5 rule 4 in v0.2,
    // which is now a hard validation error, not an unknown_fields() route).
    [[nodiscard]] virtual bool
    field_valid_for(std::string_view msg_type,
                    std::uint16_t tag) const noexcept = 0;

    // First-field-of-group rule per `[FIX50SP2 §3]` — used by group_view::iter()
    // to identify group-instance boundaries when streaming-mode consumers walk
    // a repeating group without the offset-table sub-index.
    [[nodiscard]] virtual std::uint16_t
    group_first_field(std::uint16_t no_tag) const noexcept = 0;
};

// Default implementation, exported by 2c. Constructed from a dict::table_view
// (a value-typed metadata handle); holds the table by value and consults it
// inside the virtual methods. Allocates from the scratch_mr passed to
// validate() — see §6.5 for why scratch is needed and what's allocated.
class dictionary_driven_validator final : public Validator {
public:
    explicit dictionary_driven_validator(dict::table_view dict) noexcept;
    /* …virtual overrides… */
};

}  // namespace fixpp::wire
```

Plugin-cap accounting (`[const §XIV.2]`): exactly 5 pure-virtual methods. The cap permits ≤ 5; satisfied directly. (Compare to `Application` callbacks in `[arch §6.x]` which justify 6 with explicit semantic distinctness — `Validator` does not need that justification.)

Validation rules (§6.5):

1. Header order: `8=BeginString | 9=BodyLength | 35=MsgType | ...` per `[FIX50SP2 §3]`. Out-of-order header → `error::wire_header_out_of_order`.
2. Trailer: `10=CheckSum` is the last field; nothing follows. Already enforced by `Framer`; double-checked here for defense in depth.
3. **Every dictionary-known field present is type-checked** (type, enum membership, length constraint, conditional-required). v0.1 made this opt-in per typed accessor; v0.2 makes it unconditional under `validate(msg)`. Per Codex P2 / Opus P2→P1 escalation: validation cannot depend on which fields user code happens to read. Failure → `error::wire_field_value_out_of_range` (or `wire_field_value_truncated` for the precision-loss case 2a §6.4 produces, which the validator surfaces unchanged).
4. Required fields: the validator's `required_fields(msg_type)` set MUST be present; missing → `error::wire_required_field_missing`.
5. **Dictionary-known-but-invalid-for-this-MsgType tag is a hard validation error**, not an unknown-fields route. v0.1 routed these to `unknown_fields()` for round-trip preservation; v0.2 returns `error::wire_unexpected_tag` and the session FSM emits a Session-Reject with `SessionRejectReason = 2` ("Tag not defined for this message type") per `[FIX50SP2 §2.1]`. Only **dictionary-missing** tags (genuinely unknown to both the standard dictionary and the active dialect overlay) flow to `unknown_fields()` for opaque round-trip. Per Codex P2 / Opus P2→P1.
6. Conditional rules per `[FIX50SP2 §3.4]` (Conditional-Required field semantics): supported by the v1.0 default validator at the dictionary metadata's discretion — `dict::table_view` carries the `is_required` predicate as a closure (or per-field rule pointer) per **2c**'s metadata generation rules.

### 4.7 Repeating-group view

```cpp
// include/fixpp/wire/group_view.hpp
namespace fixpp::wire {

// GroupT is a typed group struct generated by 2c (e.g., NewOrderSingle::leg).
// group_view is a flyweight over a group sub-index entry.
template <class GroupT>
class group_view : public View {
public:
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] GroupT
    operator[](std::size_t i) const noexcept [[clang::lifetimebound]];

    // Streaming opt-out: skips group-index construction. Users who want
    // to walk legs sequentially without paying the index cost call .iter().
    [[nodiscard]] iterator iter() const noexcept [[clang::lifetimebound]];

    class iterator { /* … forward iterator over group entries … */ };
};

}  // namespace fixpp::wire
```

`group_view<GroupT>::size()` and `operator[]` use the offset-table's group sub-index (built on first call). `.iter()` walks the raw byte stream from the `NoXxx` field forward, identifying group-instance boundaries by the dictionary's first-field-of-group rule (per `[FIX50SP2 §3]`); no sub-index construction.

Updated (W2, `.specify/665-736-group-context.md` D-667-1, D-668-1, D-666-1; fixpp#667, #668, #666): as built since W2. A nested group read builds its instance's sub-table under the root message's `OffsetTable::Config`, its caps included, where it used the default `Config`. A cached nested sub-table serves a call only under the group context it was built for; one whose build failed answers every context on its slice. The validator's group walk asks the same registration and definition, `table_view::wire_group_resolve`, so it walks a group wherever the read splits one.

### 4.8 Unknown-fields view

```cpp
// include/fixpp/wire/unknown_fields.hpp
namespace fixpp::wire {

// Filtered view over the offset table — yields only entries whose tag is
// genuinely unknown (not declared by the dictionary at all, not declared by
// the active dialect overlay either). Tags that the dictionary DOES define
// but that are invalid for the current MsgType are NOT routed here in v0.2;
// they produce a validation error per §4.6 rule 5 / §6.5 rule 5. Iteration
// walks the offset table inline; no vector materialization.
class unknown_fields_view : public View {
public:
    class iterator { /* … forward iterator yielding (tag, value) pairs … */ };
    [[nodiscard]] iterator begin() const noexcept [[clang::lifetimebound]];
    [[nodiscard]] iterator end()   const noexcept [[clang::lifetimebound]];
    [[nodiscard]] bool     empty() const noexcept;
};

}  // namespace fixpp::wire
```

Updated (W1, `.specify/688-707-559-wire-headroom-token.md` D-688-1, fixpp#688, ruling R-W1-3): as built since W1. Until W1 the parser materialised the list in the parse resource and classified by `field_valid_for(msg_type, tag)`; it now walks the offset table as it is iterated and classifies by `table_view::tag_defined`, the "not declared by the dictionary at all" above. `begin()` and `end()` carry no `[[clang::lifetimebound]]`: the iterator holds its scan state by value and points at the `MessageView`'s parse storage, not at the view, so an iterator taken from a temporary view is valid while the `MessageView` lives, and the attribute would make clang reject that idiom (`-Wdangling`). The iterator's `operator*` returns the (tag, value) pair by value, because a reference into the iterator's own state would dangle across `++`. `MessageView<Index>` remembers where the first unknown entry is, so a later `unknown_fields()` call does not rescan the frame (D-688-2).

Round-trip preservation: when a `Writer` echoes a parsed message (e.g., for resend on the session-FSM gap-fill path), it must walk both the typed fields *and* the unknown-fields view, preserving the original byte order. The merge is in-place two-pointer (both streams are offset-keyed and pre-sorted by stream position), so the merge buffer cost is zero — no allocation. The session FSM and the message store use **raw-frame storage** (per 2a §7.1 v0.3, confirmed at **2e**), so true byte-identical round-trip is the store's responsibility, not the writer's; the writer's job is structural fidelity for messages that *originate* in our process.

## 5. C ABI surface — none (delegated to 2i)

The wire layer is C++-only. No wire types (`MessageView`, `OffsetTable`, `frame_view`, `group_view`, `unknown_fields_view`) appear in `<fix/c_api.h>`. C-ABI consumers see only the **2i**-owned `fixpp_msg_t` opaque handle and the `fixpp_msg_field_*` accessor family, which internally delegates to the wire `MessageView` they wrap. This keeps `[const §X.2]` (no C++ leakage) intact.

## 6. Behavioral contract

### 6.1 Framing (TCP byte-stream → frame_view)

Inputs: a chunk of bytes `incoming` plus any `carry` from the previous call. Algorithm:

1. Append `incoming` to the logical stream `carry || incoming`.
2. Locate `8=` at offset 0 of the logical stream; if not at offset 0 → `error::wire_framing_resync` (the session FSM decides whether to disconnect).
3. Parse the BeginString (`8=…|`), BodyLength (`9=…|`). Reject non-numeric BodyLength → `error::wire_invalid_body_length`. Reject BodyLength > `Config::max_frame_bytes` → `error::wire_frame_too_large`.
4. If the logical stream contains fewer than `header_bytes + body_length + checksum_bytes` bytes → carry the partial; emit nothing this call.
5. Compute CheckSum as the **unsigned byte-sum modulo 256** of every byte in `[start_of_8 .. start_of_10)` (per `[FIX50SP2 §3]` / W-005); compare against the parsed `10=NNN` (three ASCII digits, zero-padded). Mismatch → `error::wire_checksum_mismatch` (advance past this frame; session FSM disconnects). *Not XOR* — v0.1 said "XOR sum mod 256" in error; converged to byte-sum-mod-256 in v0.2.
6. Emit `frame_view` for the complete frame; advance the logical stream past it; loop to step 2.

Carry handling: at most `header_bytes + body_length` bytes are ever carried; the carry buffer is at most `Config::max_frame_bytes + small constant`. Bounded.

### 6.2 Parse (frame_view → MessageView)

Inputs: a `frame_view` (already CheckSum-verified by `Framer`), an access mode (`Iter` or `Index`), and a PMR resource (Index mode only).

`Iter` mode:

1. Initialize a forward `field_iterator` pointing at the first byte after the `35=` field (header is parsed inline by the iterator).
2. `MessageView<Iter>::msg_type()` and `msg_seq_num()` are computed by walking the header inline; no offset table.
3. Allocations: zero. The iterator holds three pointers and a generation token (debug only).

`Index` mode:

1. Walk the frame once, emitting `(tag, offset, length)` entries into the `OffsetTable` arena allocator.
2. Build the open-address hash overlay (capacity = next-power-of-two ≥ 1.25 × n).
3. Group sub-index is *not* built — deferred to first `group<>()` call.
4. Allocations: the offset table itself + the hash overlay; both come from the per-message arena `[arch §5.2]`. No allocation outside the arena.

Both modes reject malformed frames with `error::wire_invalid_field_format` (e.g., missing `=`, missing trailing SOH on the last field, non-ASCII tag digits).

### 6.3 Hybrid offset-table access mode

The choice between `Iter` and `Index` is **per translation unit**, picked by the consumer:

- Codegen (**2c**) instantiates `Parser<Index>` because typed accessors need random-access tag lookup.
- The session FSM (`2d`-adjacent) instantiates `Parser<Index>` for inbound dispatch (it routes by `MsgType`, then hands off the typed view to user `fromApp`).
- The tap consumer (**2l**) instantiates `Parser<Iter>` — it streams bytes outward and never looks up tags.
- The async logger (**2k**) does not parse at all; it logs raw frame views.

Because `Parser<Mode>` is a template, each TU's compiler picks one branch and emits one symbol set. There is no `if (mode == Iter)` on the hot path. The cost of choosing wrong is only the one-time `OffsetTable` build; the cost of choosing right is zero.

The Phase 2 measurement spike (§10 Q1) confirms the eager-mode footprint on a real Instrument-heavy message (NewOrderList with 100 orders × 50 legs ≈ 5000 tags ⇒ ~60 KiB OffsetTable). If footprint is unacceptable we revisit with a sparse-encoding tweak; we do *not* drop hybrid mode.

### 6.4 Lifetime contract

- Every `View`-derived type (`MessageView`, `frame_view`, `field_view`, `group_view`, `unknown_fields_view`, `OffsetTable::entry`) is a flyweight over the originating `frame_view`'s buffer. Outliving that buffer is undefined behavior in release; debug builds trap.
- `[[clang::lifetimebound]]` annotations cover every constructor and view-returning member. Best-effort warnings on Clang and partial GCC; ignored on MSVC `[const §IX.4]`.
- Debug builds wire `detail::generation_token` into each `View` and trap inside `View::check_alive()` (called from every accessor) when the originating buffer pool's generation has rotated past the view's token. Updated (W1, `.specify/688-707-559-wire-headroom-token.md` D-688-1): as built for the unknown-field view, `MessageView::unknown_fields()` checks before its scan, and the iterator's `operator*` and `operator++` check the token the view was built with; the view's `begin()`, `end()` and `empty()` read no frame memory after construction and do not check. Debug-only — release strips the token entirely (`[[no_unique_address]]` empty member).
- Buffer pool generations rotate when a session arena resets between message batches `[arch §5.2]`. The session FSM ensures rotation happens *after* `fromApp` returns; user code that captures a `MessageView` past `fromApp` and accesses it later will trap in debug, UB in release. Documented as the *one* user-facing footgun of the flyweight contract — see `2c §7.x` for codegen's mitigation (typed messages own no view past their constructor).

### 6.5 Validation

- Triggered explicitly by the session FSM after parse and before dispatch. Not implicit in `Parser::parse` — keeps the parse hot path lean for consumers who don't validate (e.g., the tap, the async logger). When called, validation is **complete** (every dictionary-known field present is type-checked), not opt-in (v0.1's per-accessor rule was unsound — see Appendix C, Codex P2 → Opus P2→P1 escalation).
- `Validator::validate(msg, scratch_mr)` allocates from `scratch_mr` (typically the per-message arena `[arch §5.2]`). Allocation cost is bounded:
  - A `seen[]` bitmap sized to `default_max_offset_entries / 8` ≈ 512 B (in occurrence space, not distinct-tag space).
  - A `required_remaining` set materialized from `Validator::required_fields(msg_type)` — typical FIX `MsgType` declares 5–25 required fields ⇒ 10–50 B as a sorted `pmr::vector<uint16_t>`.
  - The `Conditional` rule walker uses no extra arena beyond stack space (rules are evaluated in-place against the offset table).
  - Total scratch per validate(): ~600 B worst case at the §1.2 cap.
- `Validator::validate_field(tag, value)` is allocation-free; it consults `dict::table_view`'s field-type rule and applies the type's validator directly to the byte span.
- Validator failures produce one of: `wire_required_field_missing`, `wire_header_out_of_order`, `wire_invalid_field_format`, `wire_field_value_out_of_range`, `wire_unexpected_tag` (the v0.2 dict-known-but-invalid-for-msg-type case), and `wire_field_value_truncated` (raised by 2a's decimal traits and surfaced unchanged). See §6.7 for the canonical list of `fixpp::core::error` variants this design introduces.

Updated (099-fixt-appl-version-validation): `dictionary_driven_validator` gains a non-virtual `validate` overload taking an envelope table and a `table()` accessor. `Validator` keeps its five pure virtuals (`[const §XIV.2]`), and the class adds no data member.

*Updated (101-inbound-reject-fidelity):* the validator also produces `wire_invalid_msg_type` (the table does not define the frame's MsgType) and `wire_undefined_tag` (a tag the table's dictionary does not define at all; `wire_unexpected_tag` keeps the tag the dictionary defines but not for this message). The list above and the table below predate them and are history; the current set is `fixpp::core::error` in `include/fixpp/core/error.hpp`, and the 373 each maps to is `wire_error_to_session_reject_reason` in `include/fixpp/wire/reject_reason_map.hpp`.

### 6.6 Allocation, exceptions, threading

#### Arenas — two lifetime classes, pinned

Updated (W1, `.specify/688-707-559-wire-headroom-token.md` D-559-1): a third, the writer-scratch arena, was listed here; the writer never allocated from it, and its constructor no longer takes one. What remains is two arenas plus the validator's caller-supplied scratch.

- **Per-message arena** (`SessionConfig::message_arena`, `[arch §5.2]`) — reset by the session FSM after `fromApp` returns. Holds: the `OffsetTable` `entry[]` array, the open-addressing hash overlay, the group sub-indices built lazily by `OffsetTable::group()`, the validator's `seen[]` bitmap and `required_remaining` set. *Lifetime is one inbound message.*
- **Framer carry arena** (`SessionConfig::framer_carry_arena`) — session lifetime, NOT per-message. Holds: the `pmr_carry_buffer`, sized at construction to `Config::max_frame_bytes + small constant`. *Lifetime is the session.* Carry by definition spans messages, so a per-message-reset arena would invalidate the carry between calls. v0.1 documented carry as living in the per-message arena; v0.2 corrects this — carry MUST live in `framer_carry_arena`. Per Opus adversarial NEW P1.

#### Allocation budget (zero-`new`/`delete` enforcement)

- **Zero `new`/`delete`** between parse and `fromApp` `[const §VIII.5]`. The two arenas above, and the validator's caller-supplied scratch, absorb every wire-layer allocation; the global heap is never touched on the hot path. `tools/check_alloc.py` (§9 seam #10) verifies under `mallocnesia` on Linux/Clang Tier 1.
- **Iter mode** is zero-allocation end-to-end (no offset table; no validator; no writer in the typical Iter consumer path).
- **Index mode** allocates from the per-message arena only; bounded by §1.2 caps.
- **Validator** allocates ~600 B worst-case from the scratch arena passed to `validate()` (§6.5 detail).
- **Writer** allocates nothing (§4.5).

#### Exceptions

All public surfaces are `noexcept`. Internal helpers that *might* throw (e.g., custom dictionary-table types if a user supplies a non-`noexcept` `dict::table_view` specialization) are wrapped in the same `trap_throw` helper used by 2a `§4.2 note`. Framer/Parser/OffsetTable/Writer/Validator's pure-virtual methods are declared `noexcept` — implementers wrapping throwing code must trap inside the override.

#### Threading

- `Framer` is not thread-safe — one per session, owned by the session's I/O strand.
- `Parser`, `Writer`, `OffsetTable`, `MessageView`, `Validator` are value types (or virtual interfaces with value-semantics-on-substitution). Safe on a single thread; not synchronized for concurrent access.
- Updated (W2, `.specify/665-736-group-context.md` D-736-1, fixpp#736): as built since W2, no `const` member writes an `OffsetTable` that holds no entries, so a view shared without entries (the one a null reify handle returns) may be read by any number of threads; any other `MessageView` is still read by one thread at a time.

#### View-escape contract — load-bearing, distinct from 2a

A `MessageView` (and every view derived from it: `field_view`, `group_view<T>`, `unknown_fields_view`, `OffsetTable::entry` spans) **aliases the originating frame buffer**; the buffer's lifetime is the per-message arena's slot, and that slot is reset by the session FSM after `fromApp` returns. Capturing a `MessageView` past `fromApp` return is undefined in release; debug builds trap via the §6.4 generation-counter mechanism.

Contrast with 2a v0.3 §6.5: `decimal<T>::parse(span)` *consumes* the input span eagerly — the resulting `decimal<T>` does **not** alias. Wire views are the inverse: they alias by design (zero-copy). User code crossing a strand/thread boundary (e.g., `fromApp` posting work to a thread-pool executor per `[arch §5.1]`) cannot transport a `MessageView` directly. The supported escape hatch is **`MessageView::reify(mr) → fixpp::v50sp2::owning_message_t<...>`** defined in 2c (a deep-copy into caller-owned PMR storage; the resulting owning value is safe to move across threads, at the cost of the copy). 2c §X.Y owns the `reify`/`owning_message_t` shape; this doc records the contract and the cross-reference.

#### Latency targets (default dictionary, Linux/Clang/x86_64, warm cache)

These are bench-harness regression bars (§9 seam #5); CI fails on >5% regression vs the previous tagged release. Per Opus adversarial NEW P2: v0.1 had a wishful 250 ns Index-parse target — the math (12.5 ns/tag including hash insert) didn't square with the Iter target. v0.2 relaxes it to a defensible budget.

| Operation | Workload | Ceiling | Notes |
|---|---|---|---|
| `Framer::feed` | one frame, no carry, 80-byte body | ≤ 30 ns | byte scan + checksum sum |
| `Parser<Iter>::parse_iter` | 20-tag message | ≤ 80 ns | ~4 ns/tag, no hash insert |
| `Parser<Index>::parse` | 20-tag message | ≤ 400 ns | ~20 ns/tag including hash insert + dispatch (was 250 ns in v0.1) |
| `Parser<Index>::parse` | 200-tag Instrument-heavy | ≤ 4 µs | ~20 ns/tag, dominated by hash overlay |
| `OffsetTable::find` | after build, 32-slot hash | ≤ 15 ns | one cache line, one probe |
| `Validator::validate` | 20-tag message, full pass | ≤ 200 ns | required-set + per-field type check |
| `Writer::commit` | 20-tag message | ≤ 80 ns | byte loop + memmove for BodyLength backpatch |
| `Writer::commit` | 200-tag Instrument-heavy | ≤ 800 ns | memmove dominates |

### 6.7 Errors introduced by this design

Per Opus adversarial NEW P2: v0.1 named ~13 wire-layer errors throughout §6 without enumerating them. v0.2 collects them so **2i** has a stable C-ABI mapping target and `[const §X.4]` forwards-compat rules apply against a known list.

| `fixpp::core::error` variant | Source section | Remediation class |
|---|---|---|
| `wire_frame_too_large` | §6.1 step 3 | hostile peer or misconfig — disconnect |
| `wire_invalid_body_length` | §6.1 step 3 | malformed frame — disconnect |
| `wire_checksum_mismatch` | §6.1 step 5 | corruption or hostile peer — disconnect |
| `wire_framing_resync` | §6.1 step 2 | peer sent garbage between frames — disconnect or attempt resync |
| `wire_invalid_field_format` | §6.2 | malformed bytes mid-field — Session-Reject + disconnect |
| `wire_offset_table_full` | §1.2 / §4.4 | peer exceeded the entry cap — Session-Reject; raise cap if from a known good venue |
| `wire_group_too_large` | §1.2 / §4.4 | peer exceeded per-group cap — Session-Reject; raise cap if from a known good venue |
| `wire_tag_out_of_range` | §1.2 | peer sent tag > uint16_t max — Session-Reject |
| `wire_required_field_missing` | §6.5 rule 4 | conformance error — Session-Reject |
| `wire_header_out_of_order` | §6.5 rule 1 | conformance error — Session-Reject |
| `wire_field_value_out_of_range` | §6.5 rule 3 | conformance error — Session-Reject |
| `wire_field_value_truncated` | from 2a §6.4 (raised by decimal traits; surfaced unchanged) | precision-loss in field representation — Session-Reject + log |
| `wire_unexpected_tag` | §6.5 rule 5 | dictionary-known tag invalid for this MsgType — Session-Reject SessionRejectReason 2 per `[FIX50SP2 §2.1]` |

Updated (100-wire-group-read-integrity): `wire_offset_table_full` is also the error of an overlay build that spends its per-build probe budget (the §1.2 note), so its row's cause reads "peer exceeded the entry cap, or sent a frame crafted against the overlay seed". On an inbound session a frame that fails on the budget takes 092's late-parse-failure terminal close, with no Reject, no Logout and no callback (research D1 and the contract's "Parse" section in `specs/100-wire-group-read-integrity/`).

(13 variants. The v0.1-implicit `wire_tag_count_exceeded` is *deleted* — it was the dropped distinct-tag cap from §1.2's wrong-dimension model.)

**2i** confirms the C-ABI mapping. Following 2a v0.3 §7.4's coalescing pattern, the natural C-ABI grouping is: framing/protocol errors → `FIXPP_ERR_WIRE_INVALID_FRAME`; capacity errors → `FIXPP_ERR_WIRE_LIMIT_EXCEEDED`; conformance errors → `FIXPP_ERR_WIRE_CONFORMANCE`; precision/truncation → reuses 2a's `FIXPP_ERR_DECIMAL_PRECISION_LOSS`. Final coalescing is 2i's call.

## 7. Integration with adjacent modules

### 7.1 Decimal (`[arch §4.1]`, owner **2a**)

The wire parser invokes `decimal_traits<FIXPP_DECIMAL_T>::from_chars(span, mr)` for FLOAT-typed fields; the writer invokes `to_chars(value, dst)`. The per-message arena (`[arch §5.2]`) is the `mr` passed in. Wire never sees the underlying `T` — it is handed a span and reads back a `decimal<T>`. Lossy traits (`is_lossless_for_fix_float == false`) are *not* gated at the wire layer — per `2a §7.1` (v0.3), the gate lives at the typed-payload persistence sink (**2e**), not here. Wire passes parsed values upward unchanged.

### 7.2 Dictionary / codegen (`[arch §4.2]`, owner **2c**)

`Parser<Index>` is parameterized by a `dict::table_view` value type (defined in **2c**) — a concept-shaped contract that must provide:

- `field_ref(tag) → optional<FieldRef>` — looks up a field's type and constraints.
- `required_fields(msg_type) → span<uint16_t>` — required-field list for this message type.
- `field_valid_for(msg_type, tag) → bool` — is this tag declared for this message type?
- `group_first_field(no_tag) → uint16_t` — the dictionary's "first field of group" rule (per `[FIX50SP2 §3]`) used by `group_view::iter()` (Index mode only — Iter mode uses the static Length+Data table per §4.3).

`Validator` itself is **runtime-virtual** (§4.6) — switched in v0.2 from concept-bound to virtual to satisfy `[const §XIV.2]`'s plugin-interface contract directly. The default impl `dictionary_driven_validator` *holds* a `dict::table_view` by value. Multiple FIX versions co-existing in one binary (FIX 4.4 + FIX 5.0 SP2 — a hard requirement per `[arch §3]`) instantiate two `dict::table_view` values, but only one `Validator` impl class — so the binary cost is one vtable + N values, not N×M template instantiations. **2c** ships the production `dict::table_view` for each supported FIX version + dialect overlay; tests use `mock_dict_table` (test seam #1) plus `mock_validator` (a value-substituted virtual impl).

### 7.3 Threading + Clock (`[arch §5.1]`, owner **2d**)

Wire is clock-free — it does not stamp parse times, does not measure elapsed durations, does not decide based on wall-clock. The `Framer` reports the byte counts and the parse outcome; the session FSM (using **2d**'s `Clock` interface) stamps SendingTime, drives heartbeat timers, etc. This separation keeps wire deterministic in tests without injecting a clock.

### 7.4 MessageStore + typed-payload persistence (`[arch §4.4]`-adjacent, owner **2e**)

**Two distinct persistence sinks** — distinguishing them was the crux of the 2a v0.3 convergence and is repeated here so 2e cannot misread the rule:

- **MessageStore (the session-FSM-driven journal/replay sink).** The session FSM hands **raw frame bytes** (the `frame_view::bytes()`) to MessageStore for journaling and replay — *not* parsed `MessageView`s, and *not* parsed-then-re-serialized typed payloads. This is the 2a §7.1 v0.3 rule: replay = raw frames, decimal-trait-agnostic, byte-identical. Wire's contribution to this path is just the `frame_view::bytes()` accessor (§4.2). **MessageStore does not require a lossy-traits `static_assert`** — the bytes stored are the bytes received, and the chosen `FIXPP_DECIMAL_T` is irrelevant to the storage shape.
- **Typed-payload persistence (a *different* sink).** SBE/Avro snapshotting, control-plane decoded-record streams, audit pipelines that emit normalized typed records — these sinks persist *parsed values*, not raw frames. They lose precision irrecoverably under a `is_lossless_for_fix_float == false` engine-wide alias. The `static_assert(decimal_traits<FIXPP_DECIMAL_T>::is_lossless_for_fix_float, "...")` lives at the **typed-payload persistence write site** (defined by **2e** for any typed-payload variant of MessageStore, by **2j** for control-plane decoded snapshots) — *not* at MessageStore's raw-frame path, *not* at the wire layer.

Wire owns neither assert; the constraint is recorded here only because the wire layer is the visible producer that 2e/2j consume from. **2e** confirms the raw-frame design as the canonical MessageStore (§10 Q6); if 2e elects a typed-payload variant alongside the raw-frame default, the assert lives there.

### 7.5 C ABI message rep (`[arch §4.10]`, owner **2i**)

`fixpp_msg_t` is an opaque handle; internally it carries a `MessageView<Index>*` plus the originating frame's lifetime metadata. **2i** owns:

- The opaque handle shape and reference-counting (or arena-tied lifetime) discipline.
- The accessor functions (`fixpp_msg_field_int`, `fixpp_msg_field_decimal`, `fixpp_msg_field_string`, etc.) that translate between `MessageView::get<Tag>()` and the C-typed output.
- Error-code mapping from `fixpp::core::error` to `fixpp_error_t`.

Wire contributes: nothing C-facing. The Index-mode `MessageView` is the C++ surface that **2i** wraps.

### 7.6 Tap (`[arch §4.9]`, owner **2l**)

The tap consumer reads `frame_view::bytes()` from the parser hand-off, ring-buffers them, and ships to a downstream consumer process. Tap never re-parses; it ships the original bytes. The parser's `Iter` mode exists in part for tap's own use when it does need fielded access (rare; usually for header-only filtering before ring write).

## 8. PMR — recap

Two arenas with two lifetime classes, plus the validator's caller-supplied scratch (canonical reference; see §6.6 for the discussion). Updated (W1, `.specify/688-707-559-wire-headroom-token.md` D-559-1): the `Writer::scratch_mr` row is gone, and so is the writer group-bookkeeping the message arena was said to hold; the writer allocates nothing.

| Arena | Lifetime | Holds | Reset by |
|---|---|---|---|
| `SessionConfig::message_arena` | per-message (reset after `fromApp`) | `OffsetTable::entry[]`, hash overlay, group sub-indices, validator scratch (`seen[]` + `required_remaining`) | session FSM after `fromApp` returns |
| `SessionConfig::framer_carry_arena` | session lifetime | `pmr_carry_buffer` (sized `max_frame_bytes + small constant` once at construction) | session destruction only |

Per `[const §VIII.5]`: zero `new`/`delete` between parse and `fromApp`. The arena reset cadence for `message_arena` (per-message — the choice this doc requires — vs per-batch) is logged as `2b §10 Q4` and confirmed at **2d**; wire's preference is per-message because it bounds peak per-session memory most tightly. v0.1's "Carry is allocated from a caller-supplied PMR resource (typically `SessionConfig::message_arena`)" claim was *wrong on the lifetime axis* — carry spans messages and cannot live in a per-message-reset arena. Per Opus adversarial NEW P1.

## 9. Test seams

Per `[arch §10]` requirement (4): every design doc ends with the test seams it exposes.

1. **`mock_dict_table`** — header-only specialization of the `dict::table_view` concept; injects per-test `field_ref` / `required_fields` / `field_valid_for` tables. Lives in `tests/support/mock_dict_table.hpp`. Used by every `Parser<Index>` and `Validator` test that doesn't need the full generated dictionary. **`mock_validator`** — value-substituted virtual `Validator` impl (since v0.2 `Validator` is runtime-virtual) — same path.
2. **W-001..W-014 conformance corpus** — `tests/wire/conformance/` holds per-row corpora: `w001_tag_value_soh.csv`, `w002_header_order.csv`, etc. Each row drives a parameterized GTest. `[FIX50SP2 §3]` is the oracle.
3. **Round-trip property test** — for any FIX-valid byte sequence `b`, the round-trip `b → Parser::parse → reify → Writer → commit` produces a byte sequence whose re-parse yields a `MessageView` value-equal to the original (field-by-field, ignoring trailing whitespace insensitivity). Run on a corpus of 10⁴ generated samples.
4. **Multi-message framing (partial reads)** — feed bytes to `Framer` in 1-byte, 7-byte, 64-byte, and full-frame chunks; verify the same set of `frame_view`s emerges. Catches off-by-one in carry-handling.
5. **Latency regression** — Google Benchmark on `Framer::feed`, `Parser<Iter/Index>::parse`, `OffsetTable::find`, `Validator::validate`, `Writer::commit`, plus the 200-tag Instrument-heavy variant for parse and writer commit. CI fails on >5% regression vs baseline. Targets per §6.6 v0.2.
6. **Offset-table footprint micro-bench** — measures `OffsetTable` arena-bytes (raw `entry[]` + hash overlay separately) for representative messages (Logon, NewOrderSingle, NewOrderList × {1, 10, 100} orders, MarketDataIncrementalRefresh × {10, 100, 1000} entries on 10-level books, `SecurityList` × {1000, 3000, 5000} strikes). The Phase 2 spike (§10 Q1) consumes this.
7. **Lifetime-trap test (debug build)** — construct a `MessageView`, rotate the originating arena's generation, access the view → expect trap. Also: confirm release builds *don't* trap (UB is acceptable in release; we don't try to make it deterministic). Add a Clang `-Wdangling` smoke test that verifies the lifetimebound annotations actually fire on a known-bad capture pattern.
8. **Repeating-group equivalence** — for any group-bearing message, `group_view::iter()` and `group_view::operator[]` enumerate the same entries in the same order. Catches divergence between the two paths.
9. **Unknown-fields preservation** — generate messages with (a) intentionally-unknown tags (dictionary-missing); (b) dictionary-known-but-invalid-for-this-MsgType tags. Verify (a) the typed accessors see only typed tags; (b) `unknown_fields()` enumerates *only* the dictionary-missing ones; (c) the dictionary-known-invalid ones produce `error::wire_unexpected_tag` from the validator (v0.2 rule split per §6.5 rule 5); (d) round-trip writes the dictionary-missing tags back in original byte positions.
10. **Allocation guard (Linux)** — `tools/check_alloc.py` runs the `Framer → Parser<Index> → Validator → Writer → commit` loop under `mallocnesia`; any heap allocation between parse and commit fails CI. Verifies the §6.6 arena pinning. Same Linux-only caveat as 2a §9 seam #6.
11. **Fuzzer (libFuzzer)** — `tests/fuzz/fuzz_wire_framer.cpp`, `fuzz_wire_parser.cpp`, `fuzz_wire_validator.cpp`; ASan + UBSan invariants. Required by `[const §IX.4]`.
12. **CheckSum/BodyLength corruption corpus** — bit-flips in body, off-by-one BodyLength values, valid CheckSums on truncated frames, **explicit space-padded BodyLength** (`9=   123|`) frames (verifying the v0.2 `Framer` rejects them per `[FIX50SP2 §3.3]` `Length` data-type rule), and **XOR-checksum frames** (verifying the v0.2 byte-sum-mod-256 algorithm rejects them). `Framer` rejects each with the documented error.
13. **Arena pinning test** — construct `Framer` and `Parser<Index>` with distinct PMR `monotonic_buffer_resource`s (carry, message); verify allocations land on the correct arena per §6.6. Reset each independently and confirm no use-after-reset on the others. Updated (W1, `.specify/688-707-559-wire-headroom-token.md` D-559-1): the seam named three arenas, the third a `Writer` scratch; the writer allocates nothing, so there is no writer half to pin (`tests/wire/three_arena_pinning_test.cpp` keeps its name).
14. **Validator domain test** — feed messages with malformed *optional* fields (a wrong-type `Price`, an out-of-enum `Side`); verify `Validator::validate(msg)` rejects unconditionally — not contingent on any typed accessor having been called. Catches a regression to v0.1's per-accessor model.

## 10. Open questions

| # | Question | Disposition | Owner |
|---|---|---|---|
| 1 | Hybrid offset-table footprint on Instrument-heavy messages — at the §1.2 default cap of 4096 entries the table is ~80 KiB; full options-chain venues blow past it. Confirm the §4.4 hash-overlay design holds, and document the venue/message corpora at which the cap should be raised. | Spike during 2b implementation; produce the footprint table called out in §9 seam #6 (raw entry[] + hash overlay separately, across Logon / NewOrderList / MDIR / SecurityList workloads). | 2b (this doc, post-Gate-A spike) |
| 2 | Coroutine HALO firing on the inbound dispatch path (parser → session FSM → user `fromApp`) across our compiler matrix (Clang, GCC, MSVC) — does the heap-allocation elision actually happen, or do we need explicit allocator threading? | Verify by spike at **2d** (it owns the threading contract); 2b's parse is the producer side. | 2b + 2d |
| 3 | Generation-counter cost in debug — measure `View::check_alive()` overhead on a 200-tag message read loop; if > 2× release we revisit (e.g., sample-only check). | Bench during 2b implementation; if problematic, fall back to per-N-access sampling. | 2b |
| 4 | Per-message arena reset cadence — is "reset between every message" right (lowest peak memory, may thrash mimalloc on a hot session) or "reset between batches of N" (higher peak, fewer resets)? Wire's design (§6.6, §8) **assumes per-message reset**; if 2d picks differently, §6.6 needs an update. | Confirm at **2d** threading contract. | 2b + 2d |
| 5 | `field_iterator` Length+Data table — in Iter mode the iterator uses a static `constexpr` table of FIX-standard Length+Data tag pairs (§4.3). Dialect overlays that introduce *new* binary BLOB fields cannot be served by Iter mode under the current design. Is that acceptable for v1.0, or does a dialect overlay need to inject its own static table? | Confirm at **2c**; expected disposition: acceptable for v1.0 (Iter consumers are tap/logger which don't read BLOB fields anyway), revisit if a real dialect needs it. | 2b + 2c |
| 6 | Confirm with **2e** that MessageStore's canonical persistence model is **raw FIX frames** (not parsed/typed payloads). 2a §7.1 v0.3 and 2b §7.4 both depend on this; if 2e elects a typed-payload variant alongside, the §6.7 / §7.4 framing must be revised so the lossy-traits `static_assert` lands at the right call site. | Confirm at **2e**. | 2b + 2e |

Updated (098-dialect-overlay): row 5 is answered. An overlay may add a Length+Data pair between fields it adds, and Iter mode pairs through `dict_hooks` since fixpp#426 (the §4.3 note).

## 11. Hand-off

- After Gate A and user sign-off, **2b** unblocks **2c** (codegen has a stable wire surface to template against), **2d** (threading contract knows what to inject around the parse → dispatch path), **2e** (MessageStore knows the raw-frame contract), **2i** (C-ABI accessors know the underlying `MessageView<Index>` shape), **2k** (logger has the `frame_view::bytes()` it logs), **2l** (tap has the same).
- **2b** does not add a new catalogue row. W-001..W-014 are already OFFICIAL; OSS-006/008/013 already OFFICIAL; the per-message parse/serialize/validate behavior of generated typed messages is inherited from the W-009/W-014 rows already owned here.
- `feature-catalogue.md` does **not** need a row added when 2b lands. (Distinct from 2d's `NFR-015` clock row, tracked in `[arch §11]` row 7.)

---

## Appendix A — Catalogue row coverage

`fixpp::wire`'s primitives implement the following OFFICIAL catalogue rows. For each row, this doc owns the *wire-format mechanics* (parse / serialize / validate); **2c** owns the *typed message classes themselves*; **2a** owns the FLOAT field-type representation; **2i** owns the C-ABI accessor signatures.

| Row range | Family | What 2b covers |
|---|---|---|
| W-001 | Tag=Value SOH encoding | `Parser`, `Writer` byte format. |
| W-002 | Standard header ordering | `Validator` rule §6.5 step 1. |
| W-003 | Standard trailer / CheckSum last | `Framer` step 5; `Validator` defense in depth §6.5 step 2. |
| W-004 | BodyLength computation | `Writer::commit`; `Framer` parse + verify. |
| W-005 | CheckSum computation | `Framer::feed` step 5; `Writer::commit`. |
| W-006 | Repeating groups | `group_view<T>`, `OffsetTable::group_index`. |
| W-007 | Nested repeating groups | recursive `group_view` (P1 row; v1.0 supported). |
| W-008 | Length+Data pair handling | `Parser` field iterator detects `<len>=N` `<data>=…` pairs and skips SOH inside the data field. |
| W-009 | All FIX data types | per-field traits dispatch (decimal: 2a; everything else: 2c's `dict::field_traits<…>`). |
| W-010 | Pipelined message framing | `Framer::feed` multi-message emission (§6.1). |
| W-011 | Zero-copy parser | `View` flyweight base (§4.1); no copy in the parse path. |
| W-012 | Offset-table O(1) lookup | `OffsetTable::find` open-address hash (§4.4). |
| W-013 | Serializer with auto BodyLength/CheckSum | `Writer::commit` (§4.5). |
| W-014 | Validator | `Validator::validate` (§4.6). |
| OSS-006 | Header-only zero-copy parser | header-only `Parser<Mode>` template (§4.3). |
| OSS-008 | Offset-table layer over iterator parser | `OffsetTable` overlaid on `field_iterator` (§4.4). |
| OSS-013 | Multi-message TCP framing | `Framer` (§4.2). |
| A-001..A-034, M-001..M-012, P-001..P-008, C-001..C-003, R-001..R-005, N-001..N-003 | All generated typed-message families | parse / serialize / validate of every field on every typed message; the typed *classes* are 2c, the wire infrastructure is here. |

(Final per-message validator rule confirmation lands at **2c** when codegen emits the dictionary metadata; the list above is upper-bound, not exhaustive on a per-rule basis.)

## Appendix B — Normative References

Per `[const §VI.5]`, every `/specify` artifact lists the exact coverage-index references that inform it. This doc binds to:

| Topic | Source | Where applied |
|---|---|---|
| Tag=Value SOH encoding | `[FIX50SP2 §3] Encoding` (catalogue **W-001**) | §4.2 framing, §4.3 parsing, §6.1, §6.2 |
| BodyLength + CheckSum computation | `[FIX50SP2 §3] BodyLength, CheckSum` (catalogue **W-004**, **W-005**) | §4.2, §4.5, §6.1 |
| Standard header / trailer order | `[FIX50SP2 §3] Standard Header / Trailer` (catalogue **W-002**, **W-003**) | §6.5 validation |
| Repeating-group encoding (incl. nested, first-field-of-group rule) | `[FIX50SP2 §3] Repeating groups` (catalogue **W-006**, **W-007**) | §4.7 group_view; §7.2 dictionary contract |
| Length+Data pair semantics | `[FIX50SP2 §3] Length+Data pairs` (catalogue **W-008**) | §6.2 parse; §4.4 offset-table entry |
| FIX field data types incl. `Length` integer (digits-only, no padding) | `[FIX50SP2 §3.3] Field data types` (catalogue **W-009**) | §4.5 BodyLength digit-only commit; §7.1 (decimal), §7.2 (everything else) |
| Conditional-Required field semantics | `[FIX50SP2 §3.4] Conditional fields` | §4.6 rule 6, §6.5 validator |
| Session-Reject SessionRejectReason 2 ("Tag not defined for this message type") | `[FIX50SP2 §2.1] Session-level error processing` | §4.6 rule 5, §6.5 rule 5 |
| Hot-path allocation discipline | `[const §VIII.5]` | §6.6, §8 PMR recap |
| Exception discipline | `[arch §5.3]` | §6.6 |
| Plugin interface ≤5 pure-virtual cap | `[const §XIV.2]` | §4.6 Validator (runtime-virtual interface, exactly 5 methods, default impl `dictionary_driven_validator`; v0.1's concept-bound design is replaced — see Appendix C) |
| Normative-References completeness rule | `[const §VI.5]` | this Appendix B |
| Codex Gate A trigger (non-trivial design) | `[const §XVII.1]` | this doc requires Gate A before `/tasks` (wire is non-ABI-touching, so `[const §X.6]` does not apply) |
| Architectural inheritance | `[arch §4.3]`, `[arch §5.2]`, `[arch §5.3]`, `[arch §5.5]`, `[arch §10]`, `[arch §11 row 1]` | §3 |
| Offset-table eager/lazy decision | `[SYN §3.1 Q1]` | §1, §4.3, §4.4, §6.3, §10 Q1 |
| Flyweight + lifetime contract | `[SYN §3.1 Q2]` | §4.1, §6.4 |
| Repeating-group representation | `[SYN §3.1 Q3]` | §4.7 |
| Custom-field handling | `[SYN §3.1 Q4]` | §4.8 |

Engineering-judgment decisions (256 KiB default frame cap, `default_max_offset_entries = 4096`, `default_max_group_entries_per_instance = 4096`, `uint16_t` tag range, 12-byte OffsetTable entry, hash-overlay load factor, latency Tier 1 ceilings, three-arena pinning, `Validator` virtual-vs-concept choice) cite `[SYN §3.1]` and `[const §XIV.2]` inline at point of use and are intentionally omitted from this appendix.

## Appendix C — Convergence log (v0.1 → v0.2)

Inputs:
- Codex Gate A: `research/reviews/codex_2b_wire_review.md` — 3 P1, 5 P2, 2 P3.
- Opus adversarial: `research/reviews/opus_2b_wire_adversarial_review.md` — judges all 10 Codex findings (3 P2 escalations to P1; 2 P2 clusters into Root cause #1; 5 confirms-as-stated) + 4 new P1 / 4 new P2 / 2 new P3 + 3 root causes.

### Root cause fixes (collapse multiple findings)

| Root cause | Findings collapsed | Resolution |
|---|---|---|
| **#1 — §1.2 sized in distinct-tag instead of occurrence-entry dimension** | Codex P2 (8-vs-12-byte entry) + Codex P2 (cap-vs-entries) + §6.3 5000-tag wishful-spike framing + the §1.2 `_reserved` 8-byte claim | **§1.2 rewritten** in occurrence space: `default_max_offset_entries = 4096` (entries-per-message), `default_max_group_entries_per_instance = 4096`, `uint16_t` tag range with `[0, 65535]` saturation (no separate distinct-tag cap — deleted). `sizeof(entry) == 12` pinned in both §1.2 and §4.4 with `static_assert` co-located. Memory examples in §4.4 rebuilt against real venue corpora (Logon ~120 B; NewOrderList 10×5 ~7.2 KiB; MDIR 100×10 ~104 KiB *past the cap* — caveat documented). The §6.3 footprint claim is recomputed: 4096 entries × 12 B + 8192-slot pointer overlay ≈ 80 KiB at the cap; spike (§9 seam #6, §10 Q1) measures both raw and overlay. |
| **#2 — Validator's enforcement domain left implicit** | Codex P2 (per-accessor validation) + Opus NEW P1 (concept-binding sidesteps the plugin cap) + ambient confusion across §4.6 / §6.5 / §7.2 | **§4.6 rewritten as runtime-virtual interface** with exactly 5 pure-virtuals (within `[const §XIV.2]` cap); default impl `dictionary_driven_validator` holds `dict::table_view` by value. `validate(msg, scratch_mr)` validates **every dictionary-known field present** unconditionally — type, enum, length, conditional-required. Per-accessor `validate_field` becomes defense-in-depth, not the only path. Opens runtime-pluggable validator slot (regulator overlays, dialect strict-mode toggles) and avoids per-FIX-version template instantiation. §7.2 rewritten to match. |
| **#3 — Lifetime contract asserted in prose but never instantiated in .hpp snippets** | Codex P2 (missing `[[clang::lifetimebound]]` on accessors) + Opus NEW P2 (cross-thread View escape under-spec'd) + Opus NEW P3 (Length+Data parser ownership ambiguous) | **All view-returning accessors carry `[[clang::lifetimebound]]`** in §4.1–§4.8: `View::bytes`, `frame_view::body`, `MessageView::msg_type / begin / end / offsets / get / group / unknown_fields`, `OffsetTable::entries / group`, `Writer::open_group`, `group_view::operator[] / iter`, `unknown_fields_view::begin / end`, `Framer::feed`, `Parser::parse`. §6.6 gains a load-bearing **View-escape contract** paragraph (mirroring 2a §6.5 with the inverse rule — wire views *do* alias) pointing at `MessageView::reify(mr) → owning_message_t<>` defined in 2c as the supported escape hatch for cross-strand work. §4.3 `field_iterator`'s Length+Data handling is pinned to a static `constexpr` table of FIX-standard pairs (§10 Q5 logs the dialect-overlay edge case). |

### Codex Gate A findings

| Finding | Severity | Resolution |
|---|---|---|
| Codex P1 #1 — `Framer::Config::verify_checksum` switch contradicts §2 non-goal | P1 | **`verify_checksum` deleted** from public `Framer::Config` (§4.2). Comment block in `Config` documents the rule; test-only corruption injection moves to `detail::framer_test_hooks` in a `tests/`-only header (Opus confirm-at-P1 framing). |
| Codex P1 #2 — XOR sum mod 256 vs FIX byte-sum mod 256 | P1 | **§6.1 step 5 + §4.5 commit algorithm rewritten** to specify "unsigned byte-sum modulo 256" per `[FIX50SP2 §3]` / W-005. New §9 seam #12 case explicitly rejects XOR-checksum frames; new corpus row catches the regression. The v0.1 wording is called out in v0.2 inline so future readers see the bug-and-fix. |
| Codex P1 #3 — BodyLength padded with leading spaces is non-conformant | P1 | **§4.5 commit algorithm rewritten** to use a digit-only render with `memmove` backpatch (worst case one frame-sized memmove, amortized into the §6.6 latency budget; 200-tag commit ceiling relaxed from implicit to explicit ≤ 800 ns). The space-padding rationale (mistakenly cited `[FIX50SP2 §3.3]`) is replaced with the correct reading: `Length` data type forbids padding. §9 seam #12 extended to verify the framer rejects space-padded BodyLength on read. |
| Codex P2 — `[[clang::lifetimebound]]` missing on view-returning accessors | P2 → P1 (Opus escalation; resolved as Root cause #3) | See Root cause #3 above. |
| Codex P2 — 8-byte vs 12-byte offset-table entry contradiction | P2 (cluster into Root cause #1) | See Root cause #1 above. |
| Codex P2 — Tag cap should bound entries, not distinct tags | P2 (cluster into Root cause #1) | See Root cause #1 above. |
| Codex P2 — Field-type validation opt-in per accessor | P2 → P1 (Opus escalation; resolved as Root cause #2) | See Root cause #2 above. |
| Codex P2 — Dictionary-known-but-invalid-for-MsgType routed to `unknown_fields()` | P2 → P1 (Opus escalation) | **§6.5 rule 5 + §4.6 rule 5 rewritten**: dictionary-missing → `unknown_fields()` (opaque round-trip); dictionary-known-but-invalid-for-msg-type → `error::wire_unexpected_tag` and Session-Reject `SessionRejectReason = 2` per `[FIX50SP2 §2.1]`. §4.8 `unknown_fields_view` comment block rewritten to reflect the split. §9 seam #9 split into the two cases with separate verification. |
| Codex P3 — Stale `[const §VIII.1]` / `[const §X.6]` citations | P3 | **Status block citation list corrected**: `[const §VIII.5]` (zero-allocation) replaces the v0.1 `[const §VIII.1]` (which is the benchmark-framework rule); `[const §X.6]` (ABI-touching Gate A trigger) dropped — wire is not ABI-touching. Appendix B updated. |
| Codex P3 — Vague `[FIX50SP2 §5.x]` reference | P3 | **`[FIX50SP2 §5.x]` removed**; v0.2 cites `[FIX50SP2 §3.4]` (Conditional-Required fields) which is the exact section. Appendix B adds the row. The Q5 reframing (now Length+Data instead of Conditional rules) inherits the corrected anchor. |

### Opus adversarial — new findings

| Finding | Severity | Resolution |
|---|---|---|
| NEW P1 — §1.2 sizing model wrong dimension (root cause #1) | P1 | See Root cause #1. |
| NEW P1 — Validator concept-binding does not satisfy the ≤5-pure-virtual cap; sidesteps the plugin pattern (root cause #2) | P1 | See Root cause #2. |
| NEW P1 — §7.4 quietly re-frames 2a's signed-off MessageStore rule and may invert it for 2e | P1 | **§7.4 rewritten** with explicit two-sink distinction: (a) MessageStore = raw FIX frames, decimal-trait-agnostic, no assert; (b) typed-payload persistence sink (SBE/Avro snapshots, control-plane decoded records) = a *different* sink with the lossy-traits `static_assert`. New §10 Q6 logs the cross-doc 2e confirmation. §6.7 errors table calls out the framing in the precision/truncation row. |
| NEW P1 — Hot-path allocations on parse → fromApp path that §6.6 says are zero | P1 | **§6.6 rewritten with a three-arena pinning table** (per-message arena, framer carry arena, writer scratch arena). Carry buffer pinned to `SessionConfig::framer_carry_arena` (session lifetime, *not* per-message). Validator scratch arena passed explicitly via `validate(msg, scratch_mr)`. Writer scratch_mr captured at construction. New §9 seam #13 verifies three-arena pinning. §8 PMR recap rewritten to match. |
| NEW P2 — Latency 250ns Index parse target is wishful | P2 | **§6.6 latency table relaxed**: Index parse 20-tag from ≤ 250 ns → ≤ 400 ns (~20 ns/tag including hash insert + dispatch — defensible on Skylake). 200-tag relaxed to ≤ 4 µs. Iter parse target unchanged. Writer commit 200-tag added explicitly at ≤ 800 ns to absorb the digit-only `memmove`. |
| NEW P2 — Cross-thread View-escape under-specified vs 2a | P2 | **§6.6 View-escape contract paragraph added** (see Root cause #3). Names `MessageView::reify(mr) → owning_message_t<>` as the supported escape hatch (defined in 2c). Contrasts with 2a v0.3 §6.5's eager-consume rule. |
| NEW P2 — Error-name list silently expands `fixpp::core::error` | P2 | **New §6.7 "Errors introduced by this design" sub-table** enumerates exactly 13 wire-layer variants with their source section, remediation class, and proposed C-ABI coalescing target. 2i has a stable mapping target. v0.1's implicit `wire_tag_count_exceeded` is deleted per Root cause #1 (the cap moved). |
| NEW P2 — §1.2 caps don't model real venue cardinalities | P2 | **§1.2 cap discussion rewritten** with per-venue / per-message-type rationale (FX retail, equity-options SecurityList, 1000-strike MDIR). Defaults remain modest (256 KiB / 4096 / 4096) but the trade is documented so users tuning for derivatives venues know what to test against. |
| NEW P3 — Length+Data ownership in Iter mode unspecified | P3 (root cause #3) | **§4.3 `field_iterator` Length+Data clarification added**: static `constexpr` table of FIX-standard pairs from `[FIX50SP2 §3.3]`. §10 Q5 reframed from "Conditional rules" to "dialect-overlay Length+Data extension." |
| NEW P3 — Missing `[[nodiscard]]` on `expected_t`-returning calls + dead `frame_view::checksum/body_length` accessors | P3 | **`[[nodiscard]]` added across the API blocks** (§4.2 `Framer::feed`, §4.3 `Parser::parse`, §4.4 `OffsetTable::find`/`group`, §4.5 `Writer::append_*`/`commit`, §4.6 `Validator::validate`/`validate_field`, §4.7 `group_view::iter`, §4.8 `unknown_fields_view::begin/end`). Dead `frame_view::checksum()` / `body_length()` accessors **removed** from the public surface (§4.2); if a debug introspection need surfaces, reintroduce as `detail::frame_debug_view`. |

**Net effect:** all 3 Codex P1, 5 Codex P2, 2 Codex P3 resolved (with 3 P2 escalations); all 4 new P1, 4 new P2, 2 new P3 resolved; all 3 root causes addressed at the source (§1.2 dimension, §4.6 enforcement domain, §4.x lifetime annotations). v0.2 is the recommended pre-Gate-A-final draft per the converged review's closing recommendation.
