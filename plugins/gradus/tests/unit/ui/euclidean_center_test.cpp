// ==============================================================================
// The Euclidean ring shows the rhythm that plays (Gradus audit GRA-012)
// ==============================================================================
// The ring had a Bjorklund generator of its own, which threw the leftover groups of the Euclidean division away: 457 of
// the 496 patterns with 1 <= hits < steps <= 32 were not those of the engine. It also ignored a rotation equal to or
// above the number of steps, which the engine takes modulo the steps.
// ==============================================================================

#include "ui/euclidean_center.h"

#include <krate/dsp/core/euclidean_pattern.h>
#include <krate/dsp/processors/arpeggiator_core.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Gradus::EuclideanCenter;
using Krate::DSP::ArpeggiatorCore;
using Krate::DSP::EuclideanPattern;

namespace {

/// "x..x..x." for hits at 0, 3 and 6 of 8 steps.
std::string asText(std::uint32_t mask, int steps) {
    std::string text;
    for (int i = 0; i < steps; ++i) text += ((mask >> i) & 1U) != 0U ? 'x' : '.';
    return text;
}

/// The steps of the first cycle on which the arpeggiator plays a note: one held key, 1/16 at 120 BPM.
std::uint32_t playedByTheEngine(int hits, int steps, int rotation) {
    constexpr double kSampleRate = 48000.0;
    constexpr std::size_t kBlock = 500;
    constexpr int kStepSamples = 6000;
    ArpeggiatorCore arp;
    arp.prepare(kSampleRate, kBlock);
    arp.setEnabled(true);
    arp.setMode(Krate::DSP::ArpMode::Up);
    arp.setNoteValue(Krate::DSP::NoteValue::Sixteenth, Krate::DSP::NoteModifier::None);
    arp.setEuclideanSteps(steps);
    arp.setEuclideanHits(hits);
    arp.setEuclideanRotation(rotation);
    arp.setEuclideanEnabled(true);
    arp.noteOn(60, 100);

    Krate::DSP::BlockContext ctx;
    ctx.sampleRate = kSampleRate;
    ctx.blockSize = kBlock;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    std::uint32_t mask = 0;
    std::array<Krate::DSP::ArpEvent, 128> events{};
    for (int start = 0; start < steps * kStepSamples; start += static_cast<int>(kBlock)) {
        ctx.transportPositionSamples = start;
        const std::size_t count = arp.processBlock(ctx, std::span<Krate::DSP::ArpEvent>(events.data(), events.size()));
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].type == Krate::DSP::ArpEvent::Type::NoteOn)
                mask |= std::uint32_t{1} << ((start + events[i].sampleOffset) / kStepSamples);
        }
    }
    return mask;
}

}  // namespace

TEST_CASE("Euclidean ring draws the rhythm the engine plays", "[ui][euclidean]")
{
    SECTION("the tresillo")
    {
        // E(3,8) = [x..x..x.]: Demaine et al., The Distance Geometry of Music, 2007 (arXiv 0705.4085)
        CHECK(asText(EuclideanCenter::patternFor(3, 8, 0), 8) == "x..x..x.");
    }

    SECTION("the notes of the arpeggiator")
    {
        struct Setting {
            int hits;
            int steps;
            int rotation;
        };
        for (const Setting s : {Setting{3, 8, 0}, Setting{3, 8, 2}, Setting{5, 8, 0}, Setting{5, 16, 0}, Setting{7, 12, 5},
                                Setting{4, 16, 1}, Setting{5, 8, 11}, Setting{12, 7, 0}, Setting{0, 8, 0}}) {
            INFO("E(" << s.hits << "," << s.steps << ") rotation " << s.rotation);
            CHECK(asText(EuclideanCenter::patternFor(s.hits, s.steps, s.rotation), s.steps) ==
                  asText(playedByTheEngine(s.hits, s.steps, s.rotation), s.steps));
        }
    }

    SECTION("every setting of the three controls")
    {
        ArpeggiatorCore arp;
        arp.prepare(44100.0, 512);
        int different = 0;
        int wrongCount = 0;
        std::string first;
        for (int steps = 2; steps <= 32; ++steps) {
            for (int hits = 0; hits <= 32; ++hits) {
                for (int rotation = 0; rotation <= 31; ++rotation) {
                    arp.setEuclideanSteps(steps);
                    arp.setEuclideanHits(hits);
                    arp.setEuclideanRotation(rotation);
                    const std::uint32_t engine = EuclideanPattern::generate(arp.euclideanHits(), arp.euclideanSteps(),
                                                                            arp.euclideanRotation());
                    const std::uint32_t ring = EuclideanCenter::patternFor(hits, steps, rotation);
                    if (std::popcount(ring) != std::min(hits, steps)) ++wrongCount;
                    if (ring == engine) continue;
                    if (different++ == 0) {
                        first = "E(" + std::to_string(hits) + "," + std::to_string(steps) + ") rotation " +
                                std::to_string(rotation) + ": ring " + asText(ring, steps) + ", engine " +
                                asText(engine, steps);
                    }
                }
            }
        }
        INFO("first difference: " << first);
        CHECK(different == 0);
        CHECK(wrongCount == 0);
    }

    SECTION("a rotation above the number of steps goes round again")
    {
        CHECK(asText(EuclideanCenter::patternFor(3, 8, 10), 8) == asText(EuclideanCenter::patternFor(3, 8, 2), 8));
    }
}

}} // namespace KRATE_UNITY_ID
