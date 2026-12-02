#pragma once
// SPDX-License-Identifier: AGPL-3.0-or-later
// tests/support/group_read_100.hpp — TEST-ONLY support for 100-wire-group-read-integrity's group
// read cells (tasks T010 to T017; research D9).
//
//   - `fix44()`: the shipped FIX 4.4 dictionary and its `as_table_view()`, loaded once per process
//     from FIXPP_DICT_DATA_DIR (the including target defines it).
//   - `frame44(body)`: a FIX.4.4 frame around `body` (8=, a correct 9=, `body`, 10=000);
//     `make_frame_view` does not check the checksum value.
//   - `parsed44`: such a frame parsed with a table view (FIX 4.4's by default) into its own
//     arena.
//   - `oversized_instance(members, tail)` and `kPastInstanceCap`: a NewOrderSingle body whose
//     one NoPartyIDs(453) instance is as large as the caller asks.
//   - `d7_data_split_frame()` and `kD7RootEntryCap`: D7's frame, whose second 690 instance the root
//     reads whole and a nested sub-table over that instance alone splits (R-W2-28).
//   - `recording_resource`: forwards to an upstream resource and records every allocation request
//     (bytes, alignment, whether it succeeded), so an arena-stepping cell can name which
//     allocation of a read was the first to fail.
//   - `stepped_arena`: a fixed buffer of a given size as a `monotonic_buffer_resource` over
//     `null_memory_resource()` (the construction 073's failloud tests use), behind a
//     `recording_resource`. The cell owns the arena, so it asserts on every lane (research D9
//     "Lanes").
//   - `step_parse_rooms`: parses one frame on a `stepped_arena` at each room from empty, one
//     byte at a time, and hands each parsed view to the caller's cell.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fixpp/dict/dictionary.hpp>
#include <fixpp/dict/table_view.hpp>
#include <fixpp/dict/xml_loader.hpp>
#include <fixpp/wire/offset_table.hpp>
#include <fixpp/wire/parser.hpp>
#include <memory_resource>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "support/frame_view_factory.hpp"
#include "support/wire_test_hooks.hpp"

namespace fixpp::test100 {

struct loaded_dictionary {
    fixpp::dict::Dictionary dict;
    fixpp::dict::table_view tv;
};

#ifdef FIXPP_DICT_DATA_DIR
// The shipped FIX44.xml, loaded on first use and kept for the process.
[[nodiscard]] inline loaded_dictionary const& fix44() {
    static loaded_dictionary const d = [] {
        auto dict =
            fixpp::dict::XmlLoader{}.load(std::filesystem::path{FIXPP_DICT_DATA_DIR} / "FIX44.xml",
                                          std::pmr::get_default_resource());
        auto tv = dict.as_table_view();
        return loaded_dictionary{std::move(dict), std::move(tv)};
    }();
    return d;
}
#endif

[[nodiscard]] inline std::vector<std::byte> frame44(std::string const& body) {
    std::string full = "8=FIX.4.4\x01";
    full += "9=" + std::to_string(body.size()) + "\x01";
    full += body;
    full += "10=000\x01";
    std::vector<std::byte> out(full.size());
    std::memcpy(out.data(), full.data(), full.size());
    return out;
}

// The session header fields the frames below carry after 8 and 9.
[[nodiscard]] inline std::string header44(std::string const& msg_type) {
    return "35=" + msg_type +
           "\x01"
           "49=S\x01"
           "56=T\x01"
           "34=2\x01"
           "52=20240101-00:00:00.000\x01";
}

// `frame44(body)` parsed with `tv` into its own arena. `mv` is empty when the frame or the
// parse failed.
struct parsed44 {
    std::vector<std::byte> buf;
    std::optional<fixpp::wire::frame_view> fv;
    std::pmr::monotonic_buffer_resource arena;
    std::optional<fixpp::wire::MessageView<fixpp::wire::access_mode::Index>> mv;

    parsed44(std::string const& body, fixpp::dict::table_view const& tv) : buf(frame44(body)) {
        auto f = fixpp::wire::test::make_frame_view(buf);
        if (!f) {
            return;
        }
        fv.emplace(*f);
        fixpp::wire::Parser<fixpp::wire::access_mode::Index> parser{tv};
        auto r = parser.parse(*fv, &arena);
        if (r) {
            mv.emplace(std::move(*r));
        }
    }
#ifdef FIXPP_DICT_DATA_DIR
    explicit parsed44(std::string const& body) : parsed44(body, fix44().tv) {}
#endif
};

// A NewOrderSingle body whose one NoPartyIDs(453) instance holds PartyID(448) and `members`
// PartyIDSource(447) fields, then `tail`, then Side(54) after the group.
[[nodiscard]] inline std::string oversized_instance(std::size_t members, std::string const& tail) {
    std::string b = header44("D") +
                    "11=ORD1\x01"
                    "453=1\x01"
                    "448=P\x01";
    for (std::size_t i = 0; i < members; ++i) {
        b += "447=D\x01";
    }
    return b + tail + "54=1\x01";
}
// An instance member count past the default per-instance entry cap.
inline constexpr std::size_t kPastInstanceCap =
    fixpp::wire::default_max_group_entries_per_instance + 8U;

// D7 (R-W2-28): message U whose group 690 has two instances; instance 1 carries RawDataLength(95)
// for the RawData(96) that opens instance 2. A root whose 690 is delimited by 96 with 95 a member
// reads that 96 value whole; a sub-table over instance 2 alone splits it at each SOH, into 700=1,
// 701=x and a run of 58s. The cells' own tables declare the groups.
[[nodiscard]] inline std::vector<std::byte> d7_data_split_frame() {
    std::string value = std::string{"a\x01"} +
                        "700=1\x01"
                        "701=x\x01";
    for (int i = 0; i < 10; ++i) {
        value += "58=f\x01";
    }
    value += "58=g";
    return frame44(std::string{"35=U\x01"
                               "690=2\x01"
                               "96=x\x01"
                               "95="} +
                   std::to_string(value.size()) +
                   "\x01"
                   "96=" +
                   value +
                   "\x01"
                   "58=t\x01");
}
// The root's entry cap for that frame: at least the root's own entries, fewer than the sub-table's.
inline constexpr std::size_t kD7RootEntryCap = 10;

class recording_resource final : public std::pmr::memory_resource {
public:
    struct event {
        std::size_t bytes;
        std::size_t align;
        bool ok;
    };

    explicit recording_resource(std::pmr::memory_resource* upstream) noexcept
        : upstream_{upstream} {}

    // Starts a new window: `first_failure()` and `events()` report only requests made after it.
    void mark() noexcept { mark_ = log_.size(); }
    [[nodiscard]] std::optional<event> first_failure() const {
        for (std::size_t i = mark_; i < log_.size(); ++i) {
            if (!log_[i].ok) {
                return log_[i];
            }
        }
        return std::nullopt;
    }
    [[nodiscard]] std::size_t requests_since_mark() const noexcept { return log_.size() - mark_; }
    // The requests made after the mark, in order (T039: which allocation a read made first).
    [[nodiscard]] std::span<event const> events_since_mark() const noexcept {
        return {log_.data() + mark_, log_.size() - mark_};
    }

private:
    void* do_allocate(std::size_t bytes, std::size_t align) override {
        try {
            void* p = upstream_->allocate(bytes, align);
            log_.push_back({bytes, align, true});
            return p;
        } catch (...) {
            log_.push_back({bytes, align, false});
            throw;
        }
    }
    void do_deallocate(void* p, std::size_t bytes, std::size_t align) override {
        upstream_->deallocate(p, bytes, align);
    }
    [[nodiscard]] bool do_is_equal(std::pmr::memory_resource const& other) const noexcept override {
        return this == &other;
    }

    std::pmr::memory_resource* upstream_;
    std::vector<event> log_;
    std::size_t mark_ = 0;
};

class stepped_arena {
public:
    explicit stepped_arena(std::size_t room)
        : buf_(room == 0 ? 1 : room),
          mono_{buf_.data(), room, std::pmr::null_memory_resource()},
          rec_{&mono_} {}
    stepped_arena(stepped_arena const&) = delete;
    stepped_arena& operator=(stepped_arena const&) = delete;

    [[nodiscard]] std::pmr::memory_resource* mr() noexcept { return &rec_; }
    [[nodiscard]] recording_resource& rec() noexcept { return rec_; }

private:
    std::vector<std::byte> buf_;
    std::pmr::monotonic_buffer_resource mono_;
    recording_resource rec_;
};

// Parses `frame44(body)` with `tv` (and `cfg`, when given) on a fresh `stepped_arena` at each
// room from 0 to `max_room`, one byte at a time, and calls `at_room(room, arena, view)` at each
// room whose parse succeeded; `at_room` returns true to stop the stepping. Returns false, having
// stepped nothing, when the frame could not be built.
template <class AtRoom>
[[nodiscard]] bool step_parse_rooms(std::string const& body, fixpp::dict::table_view const& tv,
                                    std::optional<fixpp::wire::OffsetTable::Config> cfg,
                                    std::size_t max_room, AtRoom at_room) {
    auto const buf = frame44(body);
    auto const fv = fixpp::wire::test::make_frame_view(buf);
    if (!fv) {
        return false;
    }
    fixpp::wire::Parser<fixpp::wire::access_mode::Index> parser{tv};
    for (std::size_t room = 0; room <= max_room; ++room) {
        stepped_arena arena{room};
        auto mv = cfg ? parser.parse(*fv, arena.mr(), *cfg) : parser.parse(*fv, arena.mr());
        if (!mv) {
            continue;
        }
        if (at_room(room, arena, *mv)) {
            break;
        }
    }
    return true;
}

// The kinds of allocation a group read makes, named by the request's size and alignment.
enum class alloc_kind : std::uint8_t {
    none,            // no request failed
    slices,          // a group's slice array (n x group_slice)
    group_row,       // the first row of a table's group_index_
    nested_row,      // the first row of the root's nested_cache_
    subtable,        // a nested sub-OffsetTable shell
    subtable_build,  // a sub-table's own entries_ or overlay_ (alignment of an entry or slot)
    other,
};

[[nodiscard]] inline char const* alloc_kind_name(alloc_kind k) noexcept {
    switch (k) {
        case alloc_kind::none:
            return "none";
        case alloc_kind::slices:
            return "slices";
        case alloc_kind::group_row:
            return "group_index_ row";
        case alloc_kind::nested_row:
            return "nested_cache_ row";
        case alloc_kind::subtable:
            return "sub-table shell";
        case alloc_kind::subtable_build:
            return "sub-table build";
        case alloc_kind::other:
            return "other";
    }
    return "?";
}

// Classifies the first failed request of `rec`'s window. `n_slices` is the instance count of the
// read whose slice array the cell targets; `extra_size` names one more request the caller
// classifies itself (a C cursor shell), reported as `other` with `is_extra` set.
struct classified {
    alloc_kind kind = alloc_kind::none;
    bool is_extra = false;
    std::size_t bytes = 0;
};
[[nodiscard]] inline classified classify_first_failure(recording_resource const& rec,
                                                       std::size_t n_slices,
                                                       std::size_t extra_size = 0) {
    auto const f = rec.first_failure();
    if (!f) {
        return {};
    }
    classified c{alloc_kind::other, false, f->bytes};
    if (extra_size != 0 && f->bytes == extra_size) {
        c.is_extra = true;
    } else if (f->bytes == sizeof(fixpp::wire::OffsetTable) &&
               f->align == alignof(fixpp::wire::OffsetTable)) {
        c.kind = alloc_kind::subtable;
    } else if (f->align == alignof(fixpp::wire::OffsetTable::entry) &&
               f->align < alignof(fixpp::wire::group_slice)) {
        c.kind = alloc_kind::subtable_build;
    } else if (f->bytes == fixpp::wire::offset_table_test_access::nested_cache_row_size) {
        c.kind = alloc_kind::nested_row;
    } else if (f->bytes == fixpp::wire::offset_table_test_access::group_span_size) {
        c.kind = alloc_kind::group_row;
    } else if (n_slices != 0 && f->bytes == n_slices * sizeof(fixpp::wire::group_slice) &&
               f->align == alignof(fixpp::wire::group_slice)) {
        c.kind = alloc_kind::slices;
    }
    return c;
}

}  // namespace fixpp::test100
