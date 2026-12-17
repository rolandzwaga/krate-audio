// ==============================================================================
// Krate::Plugins::BlockEventCursor - unit tests (block-rate audit T2.2, design 2.2)
// ==============================================================================
// Tests for: plugins/shared/src/processor/block_event_cursor.h, Profundum's
// clampOffset / buildEventOrder / overflow reader lifted into shared code.
//
// Each event carries its identity (its list index) in Event::ppqPosition, so a
// delivery can be traced back to the event it came from whatever its type.
//
// drain() is Profundum's slice loop (plugins/profundum/src/processor/processor.cpp,
// "while (cursor < total)"): popDue at the slice start, then the slice runs to the
// next pending offset. An event is delivered at the cursor it was popped at.
//
// ALLOCATION READING FORM: the count is read from the LIVE detector singleton
// INSIDE the scope and REQUIREd after it closes. This TU must NOT include
// <allocation_operator_overrides.h>; test_allocation_detector.cpp owns them.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/block_event_cursor.h"

#include <allocation_detector.h>
#include <test_helpers/vst_event_list.h>

#include "pluginterfaces/vst/ivstevents.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <set>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::Plugins::BlockEventCursor;
using Steinberg::int32;
using Steinberg::Vst::Event;

namespace {

struct Delivery {
    int id;              // the event's list index (Event::ppqPosition)
    std::size_t offset;  // the cursor it was delivered at
    std::uint16_t type;
};

Event makeEvent(std::uint16_t type, int32 offset, int id) {
    Event e{};
    e.type = type;
    e.sampleOffset = offset;
    e.ppqPosition = static_cast<double>(id);
    if (type == Event::kNoteOnEvent) {
        e.noteOn.pitch = 60;
        e.noteOn.velocity = 0.8f;
        e.noteOn.noteId = -1;
    } else if (type == Event::kNoteOffEvent) {
        e.noteOff.pitch = 60;
        e.noteOff.noteId = -1;
    } else if (type == Event::kNoteExpressionValueEvent) {
        e.noteExpressionValue.typeId = 0;
        e.noteExpressionValue.noteId = 0;
        e.noteExpressionValue.value = 0.5;
    }
    return e;
}

int idOf(const Event& e) { return static_cast<int>(e.ppqPosition); }

/// Krate::Test::EventList whose getEvent fails for the listed indices.
class FailingEventList final : public Krate::Test::EventList {
public:
    explicit FailingEventList(std::set<int32> failing) : failing_(std::move(failing)) {}
    Steinberg::tresult PLUGIN_API getEvent(int32 index, Event& e) override {
        if (failing_.contains(index)) {
            return Steinberg::kResultFalse;
        }
        return Krate::Test::EventList::getEvent(index, e);
    }

private:
    std::set<int32> failing_;
};

/// Profundum's slice loop over the cursor; returns every delivery in order.
template <class Cursor>
std::vector<Delivery> drain(Cursor& cursor, std::size_t total) {
    std::vector<Delivery> out;
    std::size_t pos = 0;
    while (pos < total) {
        cursor.popDue(pos, [&](const Event& e) { out.push_back({.id = idOf(e), .offset = pos, .type = e.type}); });
        pos = cursor.hasPending() ? cursor.nextOffset() : total;
    }
    return out;
}

/// Profundum's clampOffset with the total == 0 rule of the design.
std::size_t clampRef(int32 o, std::size_t total) {
    if (o < 0 || total == 0) {
        return 0;
    }
    return std::min(static_cast<std::size_t>(o), total - 1u);
}

/// Independent recomputation of Profundum's order: a stable sort of the first
/// kMax readable events on the clamped offset, then the rest in list order at
/// max(clamped offset, previous effective offset), seeded with the last sorted.
std::vector<std::pair<int, std::size_t>> profundumOrder(Krate::Test::EventList& list,
                                                        std::size_t total, std::size_t kMax) {
    const int32 count = list.getEventCount();
    std::vector<std::pair<int, std::size_t>> sorted;
    for (int32 i = 0; i < count && std::cmp_less(i, kMax); ++i) {
        Event e{};
        if (list.getEvent(i, e) == Steinberg::kResultOk) {
            sorted.emplace_back(i, clampRef(e.sampleOffset, total));
        }
    }
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const auto& a, const auto& b) { return a.second < b.second; });
    std::size_t prev = sorted.empty() ? 0u : sorted.back().second;
    for (int32 i = static_cast<int32>(kMax); i < count; ++i) {
        Event e{};
        if (list.getEvent(i, e) == Steinberg::kResultOk) {
            prev = std::max(prev, clampRef(e.sampleOffset, total));
            sorted.emplace_back(i, prev);
        }
    }
    return sorted;
}

}  // namespace

// BR-037: Ruinae's 1024-entry queue applies everything queued so far at sample 0 when
// the 1025th event arrives (processor_midi.cpp queueTimedEvent). The cursor must keep
// every event at its own offset however many there are.
TEST_CASE("BlockEventCursor_OverflowKeepsEveryOffset", "[shared][block_event_cursor]")
{
    constexpr std::size_t kTotal = 8192;

    const auto checkEveryOffsetKept = [](const std::vector<Delivery>& got,
                                         const std::vector<int32>& offsets) {
        REQUIRE(got.size() == offsets.size());
        std::size_t atOwnOffset = 0;
        for (std::size_t k = 0; k < got.size(); ++k) {
            CHECK(std::cmp_equal(got[k].id, k));  // list order (offsets strictly increase)
            CHECK(std::cmp_equal(got[k].offset, offsets[k]));
            if (k > 0) {
                CHECK(got[k].offset >= got[k - 1].offset);
            }
            if (std::cmp_equal(got[k].offset, offsets[k])) {
                ++atOwnOffset;
            }
        }
        // None at sample 0 unless its own offset is 0.
        const auto atZero = std::count_if(got.begin(), got.end(),
                                          [](const Delivery& d) { return d.offset == 0u; });
        CHECK(atZero == std::count(offsets.begin(), offsets.end(), 0));
        return atOwnOffset;
    };

    SECTION("2000 note events over an 8192-sample block")
    {
        Krate::Test::EventList list;
        std::vector<int32> offsets;
        for (int i = 0; i < 2000; ++i) {
            const auto offset = static_cast<int32>(i * 4);  // 0 .. 7996, strictly increasing
            offsets.push_back(offset);
            auto e = makeEvent((i % 2 == 0) ? Event::kNoteOnEvent : Event::kNoteOffEvent, offset, i);
            list.addEvent(e);
        }
        auto cursor = std::make_unique<BlockEventCursor<>>();
        cursor->begin(&list, kTotal);
        const auto got = drain(*cursor, kTotal);
        const std::size_t atOwnOffset = checkEveryOffsetKept(got, offsets);
        CHECK(atOwnOffset == 2000u);  // 2000 of 2000 at their own offsets
        CHECK_FALSE(cursor->hasPending());

        // The defect this pins: Ruinae's queue model delivers the first 1025 at sample 0.
        std::size_t ruinaeAtOwn = 0;
        for (std::size_t k = 0; k < offsets.size(); ++k) {
            const std::size_t ruinaeOffset = (k <= 1024u) ? 0u : static_cast<std::size_t>(offsets[k]);
            if (std::cmp_equal(ruinaeOffset, offsets[k])) {
                ++ruinaeAtOwn;
            }
        }
        CHECK(ruinaeAtOwn < atOwnOffset);
    }

    SECTION("1025 events: 4 notes among 1021 controller-like events")
    {
        Krate::Test::EventList list;
        std::vector<int32> offsets;
        const std::set<int> noteIndices{0, 341, 682, 1024};  // the last one is past the sorted capacity
        for (int i = 0; i < 1025; ++i) {
            const auto offset = static_cast<int32>(i * 7 + 3);  // 3 .. 7171
            offsets.push_back(offset);
            const std::uint16_t type = noteIndices.contains(i) ? Event::kNoteOnEvent
                                                                     : Event::kNoteExpressionValueEvent;
            auto e = makeEvent(type, offset, i);
            list.addEvent(e);
        }
        auto cursor = std::make_unique<BlockEventCursor<>>();
        cursor->begin(&list, kTotal);
        const auto got = drain(*cursor, kTotal);
        const std::size_t atOwnOffset = checkEveryOffsetKept(got, offsets);
        CHECK(atOwnOffset == 1025u);
        for (const int n : noteIndices) {
            CHECK(got[static_cast<std::size_t>(n)].type == Event::kNoteOnEvent);
            CHECK(std::cmp_equal(got[static_cast<std::size_t>(n)].offset, offsets[static_cast<std::size_t>(n)]));
        }
    }
}

TEST_CASE("BlockEventCursor_SortsStably", "[shared][block_event_cursor]")
{
    Krate::Test::EventList list;
    const std::vector<std::pair<std::uint16_t, int32>> events{
        {Event::kNoteOnEvent, 50},   // 0
        {Event::kNoteOffEvent, 10},  // 1: note-off ...
        {Event::kNoteOnEvent, 30},   // 2
        {Event::kNoteOnEvent, 10},   // 3: ... then note-on at the same offset
        {Event::kNoteOnEvent, 0},    // 4
        {Event::kNoteOffEvent, 30},  // 5
    };
    for (std::size_t i = 0; i < events.size(); ++i) {
        auto e = makeEvent(events[i].first, events[i].second, static_cast<int>(i));
        list.addEvent(e);
    }
    BlockEventCursor<> cursor;
    cursor.begin(&list, 64);
    const auto got = drain(cursor, 64);

    const std::vector<int> expectedIds{4, 1, 3, 2, 5, 0};
    const std::vector<std::size_t> expectedOffsets{0, 10, 10, 30, 30, 50};
    REQUIRE(got.size() == expectedIds.size());
    for (std::size_t k = 0; k < got.size(); ++k) {
        CHECK(got[k].id == expectedIds[k]);
        CHECK(got[k].offset == expectedOffsets[k]);
    }
    // The same-offset note-off -> note-on pair keeps its meaning.
    CHECK(got[1].type == Event::kNoteOffEvent);
    CHECK(got[2].type == Event::kNoteOnEvent);
}

TEST_CASE("BlockEventCursor_ClampsOffsets", "[shared][block_event_cursor]")
{
    SECTION("negative -> 0, at or past the end -> total - 1")
    {
        Krate::Test::EventList list;
        const std::vector<int32> offsets{-5, 3, 100, 64, 63};
        for (std::size_t i = 0; i < offsets.size(); ++i) {
            auto e = makeEvent(Event::kNoteOnEvent, offsets[i], static_cast<int>(i));
            list.addEvent(e);
        }
        BlockEventCursor<> cursor;
        cursor.begin(&list, 64);
        const auto got = drain(cursor, 64);
        const std::vector<int> expectedIds{0, 1, 2, 3, 4};
        const std::vector<std::size_t> expectedOffsets{0, 3, 63, 63, 63};
        REQUIRE(got.size() == expectedIds.size());
        for (std::size_t k = 0; k < got.size(); ++k) {
            CHECK(got[k].id == expectedIds[k]);
            CHECK(got[k].offset == expectedOffsets[k]);
        }
    }

    SECTION("total == 0: every offset clamps to 0")
    {
        Krate::Test::EventList list;
        const std::vector<int32> offsets{-1, 0, 5};
        for (std::size_t i = 0; i < offsets.size(); ++i) {
            auto e = makeEvent(Event::kNoteOnEvent, offsets[i], static_cast<int>(i));
            list.addEvent(e);
        }
        BlockEventCursor<> cursor;
        cursor.begin(&list, 0);
        REQUIRE(cursor.hasPending());
        CHECK(cursor.nextOffset() == 0u);
        CHECK(cursor.nextCutOffset() == 0u);
        std::vector<int> ids;
        cursor.popDue(0, [&](const Event& e) { ids.push_back(idOf(e)); });
        CHECK(ids == std::vector<int>{0, 1, 2});
        CHECK_FALSE(cursor.hasPending());
        CHECK(cursor.nextCutOffset() == 0u);  // total
    }
}

TEST_CASE("BlockEventCursor_OverflowOrderIsNonDecreasing", "[shared][block_event_cursor]")
{
    constexpr std::size_t kTotal = 128;
    Krate::Test::EventList list;
    // 8 sorted events (capacity 8), then 12 overflow events, some below the last sorted offset.
    const std::vector<int32> offsets{10, 20, 30, 40, 50, 60, 70, 80,
                                     5, 90, 85, 100, -3, 200, 110, 120, 127, 0, 64, 126};
    for (std::size_t i = 0; i < offsets.size(); ++i) {
        auto e = makeEvent(Event::kNoteOnEvent, offsets[i], static_cast<int>(i));
        list.addEvent(e);
    }
    BlockEventCursor<8> cursor;
    cursor.begin(&list, kTotal);
    const auto got = drain(cursor, kTotal);

    const std::vector<std::size_t> expectedOffsets{10, 20, 30, 40, 50, 60, 70, 80,
                                                   80, 90, 90, 100, 100, 127, 127, 127, 127, 127, 127, 127};
    REQUIRE(got.size() == offsets.size());  // none lost
    for (std::size_t k = 0; k < got.size(); ++k) {
        CHECK(std::cmp_equal(got[k].id, k));
        CHECK(got[k].offset == expectedOffsets[k]);
        if (k > 0) {
            CHECK(got[k].offset >= got[k - 1].offset);  // never earlier than the previous one
        }
    }
}

TEST_CASE("BlockEventCursor_NullAndEmptyLists", "[shared][block_event_cursor]")
{
    int calls = 0;
    const auto count = [&](const Event&) { ++calls; };

    SECTION("null list")
    {
        BlockEventCursor<> cursor;
        cursor.begin(nullptr, 64);
        CHECK_FALSE(cursor.hasPending());
        CHECK(cursor.nextCutOffset() == 64u);
        cursor.popDue(63, count);
        cursor.applyAllNow(count);
        CHECK(calls == 0);
    }

    SECTION("empty list")
    {
        Krate::Test::EventList list;
        BlockEventCursor<> cursor;
        cursor.begin(&list, 64);
        CHECK_FALSE(cursor.hasPending());
        CHECK(cursor.nextCutOffset() == 64u);
        cursor.popDue(63, count);
        cursor.applyAllNow(count);
        CHECK(calls == 0);
    }

    SECTION("getEvent fails for some indices, sorted and overflow alike")
    {
        FailingEventList list({1, 4, 7});
        for (int i = 0; i < 10; ++i) {
            auto e = makeEvent(Event::kNoteOnEvent, static_cast<int32>(i * 5), i);
            list.addEvent(e);
        }
        SECTION("drain")
        {
            BlockEventCursor<4> cursor;  // indices 4..9 are the overflow queue
            cursor.begin(&list, 64);
            const auto got = drain(cursor, 64);
            std::vector<int> ids;
            for (const auto& d : got) {
                ids.push_back(d.id);
                CHECK(std::cmp_equal(d.offset, d.id * 5));
            }
            CHECK(ids == std::vector<int>{0, 2, 3, 5, 6, 8, 9});
        }
        SECTION("applyAllNow")
        {
            BlockEventCursor<4> cursor;
            cursor.begin(&list, 0);
            std::vector<int> ids;
            cursor.applyAllNow([&](const Event& e) { ids.push_back(idOf(e)); });
            CHECK(ids == std::vector<int>{0, 2, 3, 5, 6, 8, 9});
        }
    }
}

TEST_CASE("BlockEventCursor_ApplyAllNowIsListOrder", "[shared][block_event_cursor]")
{
    Krate::Test::EventList list;
    const std::vector<int32> offsets{30, 5, 20, -1, 99};
    for (std::size_t i = 0; i < offsets.size(); ++i) {
        auto e = makeEvent(Event::kNoteOnEvent, offsets[i], static_cast<int>(i));
        list.addEvent(e);
    }

    const auto check = [&](auto& cursor) {
        cursor.begin(&list, 0);
        std::vector<int> ids;
        cursor.applyAllNow([&](const Event& e) { ids.push_back(idOf(e)); });
        CHECK(ids == std::vector<int>{0, 1, 2, 3, 4});  // list order, every event once
        CHECK_FALSE(cursor.hasPending());               // cursor empty afterwards
        int late = 0;
        cursor.popDue(0, [&](const Event&) { ++late; });
        CHECK(late == 0);
    };

    SECTION("all sorted")
    {
        BlockEventCursor<> cursor;
        check(cursor);
    }
    SECTION("sorted and overflow")
    {
        BlockEventCursor<2> cursor;
        check(cursor);
    }
}

TEST_CASE("BlockEventCursor_NextCutOffsetSkipsNonCuttingEvents", "[shared][block_event_cursor]")
{
    constexpr std::size_t kTotal = 8192;
    Krate::Test::EventList list;
    const std::set<int> noteIndices{100, 600, 1500, 1900};
    std::vector<int32> offsets;
    for (int i = 0; i < 2004; ++i) {
        const auto offset = static_cast<int32>(i * 4);  // 0 .. 8012
        offsets.push_back(offset);
        const std::uint16_t type =
            noteIndices.contains(i) ? Event::kNoteOnEvent : Event::kNoteExpressionValueEvent;
        auto e = makeEvent(type, offset, i);
        list.addEvent(e);
    }
    const auto isNote = [](const Event& e) {
        return e.type == Event::kNoteOnEvent || e.type == Event::kNoteOffEvent;
    };
    // The next note at or after list index k (offsets increase with the index), or total.
    const auto nextNoteOffsetFrom = [&](int k) {
        const auto it = noteIndices.lower_bound(k);
        return (it == noteIndices.end()) ? kTotal : static_cast<std::size_t>(offsets[static_cast<std::size_t>(*it)]);
    };

    SECTION("notes cut, expressions do not: the four notes' offsets, then total")
    {
        auto cursor = std::make_unique<BlockEventCursor<2048>>();  // every event sorted
        cursor->begin(&list, kTotal, isNote);
        std::vector<std::size_t> cuts;
        std::vector<Delivery> got;
        std::size_t pos = 0;
        int firstUnconsumed = 0;
        while (pos < kTotal) {
            cursor->popDue(pos, [&](const Event& e) {
                got.push_back({.id = idOf(e), .offset = pos, .type = e.type});
                firstUnconsumed = idOf(e) + 1;
            });
            const bool pending = cursor->hasPending();
            const std::size_t nextCut = cursor->nextCutOffset();
            CHECK(nextCut == nextNoteOffsetFrom(firstUnconsumed));
            if (cuts.empty() || cuts.back() != nextCut) {
                cuts.push_back(nextCut);
            }
            pos = pending ? cursor->nextOffset() : kTotal;
        }
        CHECK(cuts == std::vector<std::size_t>{400, 2400, 6000, 7600, kTotal});
        REQUIRE(got.size() == 2004u);  // popDue still delivers every event at its offset
        for (std::size_t k = 0; k < got.size(); ++k) {
            CHECK(std::cmp_equal(got[k].id, k));
            CHECK(std::cmp_equal(got[k].offset, offsets[k]));
        }
    }

    SECTION("an overflow event always cuts")
    {
        // Capacity 1024: the notes at 1500 and 1900 and every expression from 1024 on are overflow events.
        auto cursor = std::make_unique<BlockEventCursor<>>();
        cursor->begin(&list, kTotal, isNote);
        std::size_t pos = 0;
        int firstUnconsumed = 0;
        std::size_t delivered = 0;
        while (pos < kTotal) {
            cursor->popDue(pos, [&](const Event& e) {
                CHECK(std::cmp_equal(pos, offsets[static_cast<std::size_t>(idOf(e))]));
                firstUnconsumed = idOf(e) + 1;
                ++delivered;
            });
            const bool pending = cursor->hasPending();
            const std::size_t nextCut = cursor->nextCutOffset();
            // Past the last sorted note (600) no sorted entry cuts: the next cut is the next overflow event
            // (list index 1024 on), whether or not it has been read yet.
            std::size_t expected = nextNoteOffsetFrom(firstUnconsumed);
            if (firstUnconsumed >= 2004) {
                expected = kTotal;
            } else if (firstUnconsumed > 600) {
                expected = static_cast<std::size_t>(offsets[static_cast<std::size_t>(std::max(firstUnconsumed, 1024))]);
            }
            CHECK(nextCut == expected);
            pos = pending ? cursor->nextOffset() : kTotal;
        }
        CHECK(delivered == 2004u);
    }

    SECTION("default cutsOf: nextCutOffset equals nextOffset")
    {
        auto cursor = std::make_unique<BlockEventCursor<>>();
        cursor->begin(&list, kTotal);
        std::size_t pos = 0;
        std::size_t delivered = 0;
        while (pos < kTotal) {
            cursor->popDue(pos, [&](const Event&) { ++delivered; });
            if (cursor->hasPending()) {
                CHECK(cursor->nextCutOffset() == cursor->nextOffset());
                pos = cursor->nextOffset();
            } else {
                CHECK(cursor->nextCutOffset() == kTotal);
                pos = kTotal;
            }
        }
        CHECK(delivered == 2004u);
    }
}

// Acceptance: with the default cutsOf the cursor is Profundum's, bit for bit.
TEST_CASE("BlockEventCursor_MatchesProfundumOrder", "[shared][block_event_cursor]")
{
    constexpr std::size_t kTotal = 4096;
    std::mt19937 rng(20261202u);
    std::uniform_int_distribution<int32> offsetDist(-64, static_cast<int32>(kTotal) + 64);
    std::uniform_int_distribution<int> typeDist(0, 3);
    const std::uint16_t types[] = {Event::kNoteOnEvent, Event::kNoteOffEvent,
                                   Event::kNoteExpressionValueEvent, Event::kPolyPressureEvent};

    FailingEventList list({17, 999, 1024, 1300});
    for (int i = 0; i < 1500; ++i) {
        auto e = makeEvent(types[typeDist(rng)], offsetDist(rng), i);
        list.addEvent(e);
    }
    const auto expected = profundumOrder(list, kTotal, 1024);

    auto cursor = std::make_unique<BlockEventCursor<>>();
    cursor->begin(&list, kTotal);
    const auto got = drain(*cursor, kTotal);

    REQUIRE(got.size() == expected.size());
    REQUIRE(got.size() == 1496u);
    std::size_t mismatches = 0;
    for (std::size_t k = 0; k < got.size(); ++k) {
        if (got[k].id != expected[k].first || got[k].offset != expected[k].second) {
            ++mismatches;
        }
    }
    CHECK(mismatches == 0u);
}

TEST_CASE("BlockEventCursor_AllocatesNothing", "[shared][block_event_cursor]")
{
    constexpr std::size_t kTotal = 8192;
    Krate::Test::EventList list;
    for (int i = 0; i < 2000; ++i) {
        auto e = makeEvent(Event::kNoteOnEvent, static_cast<int32>(i * 4), i);
        list.addEvent(e);
    }
    auto cursor = std::make_unique<BlockEventCursor<>>();
    const auto isNote = [](const Event& e) { return e.type == Event::kNoteOnEvent; };

    std::size_t allocs = 0;
    std::size_t delivered = 0;
    std::size_t positionErrors = 0;
    {
        TestHelpers::AllocationScope scope;
        cursor->begin(&list, kTotal, isNote);
        std::size_t pos = 0;
        while (pos < kTotal) {
            cursor->popDue(pos, [&](const Event& e) {
                ++delivered;
                if (std::cmp_not_equal(pos, e.sampleOffset)) {
                    ++positionErrors;
                }
            });
            const bool pending = cursor->hasPending();
            (void)cursor->nextCutOffset();
            pos = pending ? cursor->nextOffset() : kTotal;
        }
        cursor->begin(&list, 0);
        cursor->applyAllNow([&](const Event&) { ++delivered; });
        allocs = scope.getAllocationCount();
    }
    REQUIRE(allocs == 0u);
    CHECK(delivered == 4000u);
    CHECK(positionErrors == 0u);

    // Non-vacuity: the detector counts in this binary.
    std::size_t probe = 0;
    {
        TestHelpers::AllocationScope scope;
        TestHelpers::allocateObservably();
        probe = scope.getAllocationCount();
    }
    CHECK(probe > 0u);
}

}} // namespace KRATE_UNITY_ID
