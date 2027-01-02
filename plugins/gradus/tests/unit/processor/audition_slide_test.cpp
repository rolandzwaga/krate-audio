// ==============================================================================
// The audition glides on a Slide step in Slide Time (Gradus audit GRA-075)
// ==============================================================================
// Arp Slide Time was a parameter without any effect. Ruling: a note of a Slide
// step starts in the audition at the pitch of the note it slides from and moves
// to its own, evenly in semitones, in Slide Time; each note of a chord comes from
// the nearest note of the chord before it. The MIDI output stays as it is.
//
// The pitch is measured on the audio of the sine: the time between two rising
// zero crossings. The note before the slide fades in 30 ms, so the measurement
// starts after that.
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "vst_param_changes.h"
#include "vst_event_list.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

constexpr double kStepMs = 500.0;    // 1/4 at 120 BPM
constexpr double kReleaseMs = 35.0;  // the note before is silent after this

struct MidiEvent {
    int64_t sample = 0;
    bool on = false;
    int pitch = 0;
    int velocity = 0;

    friend bool operator==(const MidiEvent&, const MidiEvent&) = default;
};

struct Recording {
    std::vector<float> audio;  ///< the left output
    std::vector<MidiEvent> midi;
    double sampleRate = 0.0;
};

using Settings = std::vector<std::pair<ParamID, ParamValue>>;

/// Up in 1/4 notes with every second step a Slide, the audition a sine at full level; `settings` on top.
Recording play(const std::vector<int16>& keys, double slideMs, int steps, double sampleRate, int32 blockSize,
               const Settings& settings = {})
{
    using namespace Gradus;
    Processor processor;
    REQUIRE(processor.initialize(nullptr) == kResultOk);
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.sampleRate = sampleRate;
    setup.maxSamplesPerBlock = blockSize;
    REQUIRE(processor.setupProcessing(setup) == kResultOk);
    REQUIRE(processor.setActive(static_cast<TBool>(true)) == kResultOk);

    Krate::Test::ParameterChanges changes;
    changes.add(kArpSourceModeId, 0.0);  // Live
    changes.add(kArpModeId, 0.0);        // Up
    changes.add(kArpOctaveRangeId, 0.0);
    changes.add(kArpTempoSyncId, 1.0);
    changes.add(kArpNoteValueId, 13.0 / 29.0);           // 1/4
    changes.add(kArpGateLengthId, 99.0 / 199.0);         // 100 %: each note lasts until the next
    changes.add(kArpModifierLaneLengthId, 1.0 / 31.0);   // 2 steps
    changes.add(kArpModifierLaneStep0Id, 1.0 / 255.0);   // Active
    changes.add(kArpModifierLaneStep1Id, 5.0 / 255.0);   // Active | Slide
    changes.add(kArpSlideTimeId, slideMs / 500.0);
    changes.add(kAuditionEnabledId, 1.0);
    changes.add(kAuditionVolumeId, 1.0);
    changes.add(kAuditionWaveformId, 0.0);  // sine
    changes.add(kAuditionDecayId, 1.0);     // the longest
    for (const auto& [id, value] : settings) changes.add(id, value);
    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    for (const int16 key : keys) inEvents.addNoteOn(key, 0.8f);

    std::vector<float> left(static_cast<size_t>(blockSize), 0.0f);
    std::vector<float> right(static_cast<size_t>(blockSize), 0.0f);
    float* channels[2] = {left.data(), right.data()};
    AudioBusBuffers outputBus{};
    outputBus.numChannels = 2;
    outputBus.channelBuffers32 = channels;
    ProcessContext context{};
    context.state = ProcessContext::kPlaying | ProcessContext::kTempoValid;
    context.tempo = 120.0;
    context.sampleRate = sampleRate;
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = blockSize;
    data.numOutputs = 1;
    data.outputs = &outputBus;
    data.inputParameterChanges = &changes;
    data.inputEvents = &inEvents;
    data.outputEvents = &outEvents;
    data.processContext = &context;

    Recording result;
    result.sampleRate = sampleRate;
    const auto total = static_cast<int64_t>(steps * kStepMs * 0.001 * sampleRate);
    for (int64_t start = 0; start < total; start += blockSize) {
        context.projectTimeSamples = start;
        outEvents.clear();
        REQUIRE(processor.process(data) == kResultOk);
        inEvents.clear();
        changes.clear();
        result.audio.insert(result.audio.end(), left.begin(), left.end());
        for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
            Event e{};
            if (outEvents.getEvent(i, e) != kResultOk || start + e.sampleOffset >= total) continue;
            if (e.type == Event::kNoteOnEvent) {
                result.midi.push_back({start + e.sampleOffset, true, e.noteOn.pitch,
                                       static_cast<int>(std::lround(e.noteOn.velocity * 127.0f))});
            } else if (e.type == Event::kNoteOffEvent) {
                result.midi.push_back({start + e.sampleOffset, false, e.noteOff.pitch, 0});
            }
        }
    }
    REQUIRE(processor.setActive(static_cast<TBool>(false)) == kResultOk);
    REQUIRE(processor.terminate() == kResultOk);
    result.audio.resize(static_cast<size_t>(total));
    return result;
}

struct PitchAt {
    double ms = 0.0;
    double note = 0.0;  ///< MIDI note number, with its fraction
};

/// The pitch of every cycle that lies in [fromMs, toMs), at the middle of the cycle.
std::vector<PitchAt> pitchesIn(const Recording& r, double fromMs, double toMs)
{
    const auto from = static_cast<size_t>(fromMs * 0.001 * r.sampleRate);
    const auto to = std::min(static_cast<size_t>(toMs * 0.001 * r.sampleRate), r.audio.size());
    std::vector<PitchAt> pitches;
    double last = -1.0;
    for (size_t i = from + 1; i < to; ++i) {
        const double a = r.audio[i - 1];
        const double b = r.audio[i];
        if (a >= 0.0 || b < 0.0) continue;
        const double crossing = static_cast<double>(i - 1) + a / (a - b);
        if (last >= 0.0) {
            const double hz = r.sampleRate / (crossing - last);
            pitches.push_back({(crossing + last) * 500.0 / r.sampleRate, 69.0 + 12.0 * std::log2(hz / 440.0)});
        }
        last = crossing;
    }
    return pitches;
}

/// Every cycle in [fromMs, toMs) has the pitch `expected(ms)` within 0.1 semitones.
template <typename Expected>
void checkPitch(const Recording& r, double fromMs, double toMs, Expected expected)
{
    const auto pitches = pitchesIn(r, fromMs, toMs);
    REQUIRE(static_cast<double>(pitches.size()) > (toMs - fromMs) * 0.2);  // 200 Hz and more
    PitchAt worst = pitches.front();
    for (const PitchAt& p : pitches) {
        if (std::abs(p.note - expected(p.ms)) > std::abs(worst.note - expected(worst.ms))) worst = p;
    }
    INFO("the worst cycle of " << fromMs << " to " << toMs << " ms, at " << worst.ms << " ms: pitch " << worst.note
                               << ", expected " << expected(worst.ms));
    CHECK(std::abs(worst.note - expected(worst.ms)) < 0.1);
}

TEST_CASE("Audition: a Slide step glides from the note before it in Slide Time",
          "[gradus][processor][audition][slide]")
{
    const double sampleRate = GENERATE(44100.0, 96000.0);
    const int32 blockSize = GENERATE(int32{64}, int32{512});
    INFO(sampleRate << " Hz, blocks of " << blockSize);

    // Steps: 60 at 0 ms, slide to 72 at 500 ms, 60 at 1000 ms without a slide
    SECTION("evenly in semitones, in 200 ms and in 60 ms") {
        const double slideMs = GENERATE(200.0, 60.0);
        INFO("Slide Time " << slideMs << " ms");
        const auto r = play({60, 72}, slideMs, 3, sampleRate, blockSize);
        const auto expected = [slideMs](double ms) { return 60.0 + 12.0 * std::min(1.0, (ms - kStepMs) / slideMs); };
        checkPitch(r, kReleaseMs, kStepMs, [](double) { return 60.0; });
        checkPitch(r, kStepMs + kReleaseMs, 2.0 * kStepMs, expected);
        checkPitch(r, 2.0 * kStepMs + kReleaseMs, 3.0 * kStepMs, [](double) { return 60.0; });
    }

    SECTION("the longest Slide Time, and the note after the slide starts at its own pitch") {
        const auto r = play({60, 72}, 500.0, 3, sampleRate, blockSize);
        checkPitch(r, kStepMs + kReleaseMs, 2.0 * kStepMs, [](double ms) { return 60.0 + 12.0 * (ms - kStepMs) / 500.0; });
        checkPitch(r, 2.0 * kStepMs + kReleaseMs, 3.0 * kStepMs, [](double) { return 60.0; });
    }

    SECTION("a ratchet strikes the note again during its glide: the second strike has its own pitch") {
        const auto r = play({60, 72}, 400.0, 2, sampleRate, blockSize,
                            {{Gradus::kArpRatchetLaneLengthId, 1.0 / 31.0},
                             {Gradus::kArpRatchetLaneStep0Id, 0.0},
                             {Gradus::kArpRatchetLaneStep1Id, 1.0 / 3.0}});
        checkPitch(r, kStepMs + kReleaseMs, 1.5 * kStepMs, [](double ms) { return 60.0 + 12.0 * (ms - kStepMs) / 400.0; });
        checkPitch(r, 1.5 * kStepMs + kReleaseMs, 2.0 * kStepMs, [](double) { return 72.0; });
    }

    SECTION("0 ms: no glide") {
        const auto r = play({60, 72}, 0.0, 2, sampleRate, blockSize);
        checkPitch(r, kStepMs + kReleaseMs, 2.0 * kStepMs, [](double) { return 72.0; });
    }

    SECTION("a slide with no note before it: no glide") {
        const auto r = play({72}, 200.0, 1, sampleRate, blockSize, {{Gradus::kArpModifierLaneStep0Id, 5.0 / 255.0}});
        checkPitch(r, 0.0, kStepMs, [](double) { return 72.0; });
    }
}

/// How strongly the audio holds a tone that moves evenly from `from` to `to` in `slideMs`, starting at `startMs`.
double strengthOfGlide(const Recording& r, double startMs, double slideMs, double from, double to)
{
    const auto first = static_cast<size_t>(startMs * 0.001 * r.sampleRate);
    const auto begin = static_cast<size_t>((startMs + kReleaseMs) * 0.001 * r.sampleRate);
    const auto end = static_cast<size_t>((startMs + slideMs) * 0.001 * r.sampleRate);
    double phase = 0.0;
    double re = 0.0;
    double im = 0.0;
    for (size_t i = first; i < end; ++i) {
        const double done = static_cast<double>(i - first) / static_cast<double>(end - first);
        phase += 2.0 * std::numbers::pi * 440.0 * std::exp2((from + (to - from) * done - 69.0) / 12.0) / r.sampleRate;
        if (i < begin) continue;
        re += r.audio[i] * std::cos(phase);
        im += r.audio[i] * std::sin(phase);
    }
    return std::hypot(re, im) / static_cast<double>(end - begin);
}

TEST_CASE("Audition: each note of a chord glides from the nearest note of the chord before",
          "[gradus][processor][audition][slide]")
{
    constexpr double kSlideMs = 400.0;
    const auto r = play({60, 65}, kSlideMs, 2, 48000.0, 256, {{Gradus::kArpChordLaneStep0Id, 2.0 / 4.0}});  // triads
    std::vector<int> before;
    std::vector<int> after;
    for (const MidiEvent& e : r.midi) {
        if (e.on) (e.sample < 12000 ? before : after).push_back(e.pitch);
    }
    REQUIRE(before == std::vector<int>{60, 64, 67});
    REQUIRE(after == std::vector<int>{65, 69, 72});

    const std::vector<int> nearest{64, 67, 67};
    for (size_t i = 0; i < after.size(); ++i) {
        std::vector<int> starts = before;
        starts.push_back(after[i]);  // no glide
        int heard = 0;
        double best = -1.0;
        std::string strengths;
        for (const int start : starts) {
            const double strength = strengthOfGlide(r, kStepMs, kSlideMs, start, after[i]);
            strengths += "from " + std::to_string(start) + ": " + std::to_string(strength) + "  ";
            if (strength > best) {
                best = strength;
                heard = start;
            }
        }
        INFO("note " << after[i] << ": " << strengths);
        CHECK(heard == nearest[i]);
    }
}

// With strum the new notes start one after the other, and the old ones end with the last of them: a new note that sounds
// already is no note to slide from. A pitch that is in both chords ends just before it is struck again and still counts.
TEST_CASE("Audition: a strummed Slide chord glides from the chord before, not from its own first notes",
          "[gradus][processor][audition][slide]")
{
    constexpr double kSlideMs = 400.0;
    struct Chord {
        int16 key;
        double strum;  // of 100 ms
        std::vector<int> notes;
        std::vector<int> from;
    };
    const auto chord = GENERATE(Chord{65, 0.6, {65, 69, 72}, {64, 67, 67}}, Chord{67, 0.6, {67, 71, 74}, {67, 67, 67}},
                                Chord{67, 0.0, {67, 71, 74}, {67, 67, 67}});
    INFO("the chord on " << chord.key << ", strum " << chord.strum * 100.0 << " ms");
    const auto r = play({60, chord.key}, kSlideMs, 2, 48000.0, 256,
                        {{Gradus::kArpChordLaneStep0Id, 2.0 / 4.0}, {Gradus::kArpStrumTimeId, chord.strum}});
    std::vector<MidiEvent> after;
    for (const MidiEvent& e : r.midi) {
        if (e.on && e.sample >= 12000) after.push_back(e);
    }
    REQUIRE(after.size() == chord.notes.size());
    for (size_t i = 0; i < after.size(); ++i) {
        REQUIRE(after[i].pitch == chord.notes[i]);
        int heard = 0;
        double best = -1.0;
        std::string strengths;
        for (const int start : {60, 64, 65, 67, 69, 71, 72, 74}) {
            const double strength =
                strengthOfGlide(r, static_cast<double>(after[i].sample) / 48.0, kSlideMs, start, after[i].pitch);
            strengths += "from " + std::to_string(start) + ": " + std::to_string(strength) + "  ";
            if (strength > best) {
                best = strength;
                heard = start;
            }
        }
        INFO("note " << after[i].pitch << ": " << strengths);
        CHECK(heard == chord.from[i]);
    }
}

TEST_CASE("Audition: Slide Time changes the audition only, and without a click", "[gradus][processor][audition][slide]")
{
    const auto straight = play({60, 64, 72}, 0.0, 6, 44100.0, 512);
    const auto gliding = play({60, 64, 72}, 200.0, 6, 44100.0, 512);
    const bool sameAudio = straight.audio == gliding.audio;
    CHECK_FALSE(sameAudio);
    REQUIRE(straight.midi.size() > 10u);
    CHECK(straight.midi == gliding.midi);

    // A jump of level or wave shows in the second difference; a sine of 523 Hz at full level has 0.0056.
    float largest = 0.0f;
    for (size_t i = 2; i < gliding.audio.size(); ++i) {
        largest = std::max(largest, std::fabs(gliding.audio[i] - 2.0f * gliding.audio[i - 1] + gliding.audio[i - 2]));
    }
    CHECK(largest < 0.01f);
}

}} // namespace KRATE_UNITY_ID
