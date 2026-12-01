// ==============================================================================
// Fix plan T4.39: a factory pad sounds the same at 96 kHz as at 48 kHz
// ==============================================================================
// T4.28 (MB-276) made the modal bank and the Hertz contact noise rate
// invariant; the factory kits at 96 kHz still read far more than their own
// hit-to-hit spread against 48 kHz (T4.39's verification). Each case renders
// pads of the factory kits through the real Processor, 32 hits per set (pad hit
// counts, so 32 noise realisations), velocity 100, from silence, and compares
// octave-band levels:
//
//   - bands: 8 octaves from 62.5 Hz to 16 kHz over the first second, from a
//     Hann-windowed STFT whose window is 8192 samples at 48 kHz and the SAME
//     LENGTH IN SECONDS at every other rate (the FFT zero padded to a power of
//     2), 75 % overlap, energy in continuous-time units, power mean of the 32
//     hits. A fixed 8192-sample window is twice as wide in Hz at 96 kHz and
//     leaks a strong tone across a band edge (it read Vintage Wood 43, whose
//     120 Hz ring is identical at both rates, 3 dB apart);
//   - distance: RMS over the bands within 40 dB of the 48 kHz render's loudest
//     band of (band at the test rate - band at 48 kHz), in dB;
//   - floor: the same distance between two disjoint 32-hit sets at 48 kHz
//     (hit counts 32..63 against 0..31), the pad's own hit-to-hit spread;
//     the test rate plays hit counts 0..31 (fix plan T4.39, ruling Q3: 8
//     hits left a median floor of 0.5 dB, so the median bar could not be
//     read apart from the hit-to-hit noise). The every-pad cases and the
//     note-42 hats read 64-hit sets the same way (fix plan T8.6 follow-up,
//     kLongHits).
//
// Acceptance (fix plan T4.39, step 4): at 96 kHz no pad is more than 1 dB
// above its own 48 kHz floor, and the median distance over every enabled
// factory pad is at most 0.6 dB. The per-push cases hold the worst pads of the
// verification run and the pads the fix plan names; the [long] cases hold
// every enabled factory pad (one case per kit category) and the median.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "state/state_codec.h"

#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/primitives/fft.h>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstpresetfile.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <numbers>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr int    kBlock       = 256;
constexpr int    kBuses       = Membrum::kMaxOutputBuses;
constexpr int    kHits        = 32;  // fix plan T4.39, ruling Q3
// Fix plan T8.6 follow-up (MARGIN rule): on 32-hit sets the over-floor reading
// of the noisiest pads spans 0.5-0.9 dB over disjoint sets (a NoiseBurst hat's
// floor alone 0.3-1.4 dB); 64-hit sets halve that. The every-pad cases and the
// note-42 hats read 64-hit sets; the median keeps 32.
constexpr int    kLongHits    = 64;
constexpr float  kVelocity    = 100.0f / 127.0f;
constexpr int    kBands       = 8;
constexpr double kBandLoHz    = 62.5;
constexpr double kInBandDb    = 40.0;  // bands within this of the loudest count
constexpr double kOverFloorDb = 1.0;   // fix plan T4.39, step 4
constexpr double kMedianDb    = 0.6;   // fix plan T4.39, step 4

struct KitRef
{
    const char* category;
    const char* name;
};
constexpr std::array<KitRef, 20> kKits{{
    {"Acoustic", "Acoustic Studio Kit"}, {"Acoustic", "Jazz Brushes"}, {"Acoustic", "Orchestral"},
    {"Acoustic", "Rock Big Room"}, {"Acoustic", "Vintage Wood"},
    {"Electronic", "808 Electronic Kit"}, {"Electronic", "909 Drum Machine"},
    {"Electronic", "LinnDrum CR-78"}, {"Electronic", "Modular West Coast"},
    {"Electronic", "Trap Modern"},
    {"Percussive", "Cajon and Frames"}, {"Percussive", "Hand Drums"}, {"Percussive", "Latin Perc"},
    {"Percussive", "Tabla"}, {"Percussive", "World Metal"},
    {"Unnatural", "Chaos Engine"}, {"Unnatural", "Drone and Sustain"},
    {"Unnatural", "Experimental FX Kit"}, {"Unnatural", "Ghost Bones"},
    {"Unnatural", "Glass Bell Garden"},
}};

/// The component state of a factory kit preset.
std::vector<std::uint8_t> loadKitComponentState(int kit)
{
    const auto& k = kKits[static_cast<std::size_t>(kit)];
    const auto path = std::filesystem::path(MEMBRUM_RESOURCES_DIR) / "presets" / "Kit Presets"
                      / k.category / (std::string(k.name) + ".vstpreset");
    std::ifstream in(path, std::ios::binary);
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    std::vector<std::uint8_t> comp;
    if (bytes.empty())
        return comp;
    auto stream = owned(new MemoryStream(bytes.data(), static_cast<TSize>(bytes.size())));
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    PresetFile preset(stream);
    if (!preset.readChunkList())
        return comp;
    const auto* entry = preset.getEntry(kComponentState);
    if (entry == nullptr)
        return comp;
    comp.resize(static_cast<std::size_t>(entry->size));
    stream->seek(entry->offset, IBStream::kIBSeekSet, nullptr);
    int32 got = 0;
    stream->read(comp.data(), static_cast<int32>(comp.size()), &got);
    if (got != static_cast<int32>(comp.size()))
        comp.clear();
    return comp;
}

class Rig
{
public:
    explicit Rig(double sampleRate)
    {
        proc_ = std::make_unique<Membrum::Processor>();
        proc_->initialize(nullptr);
        ProcessSetup setup{};
        setup.processMode        = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.maxSamplesPerBlock = kBlock;
        setup.sampleRate         = sampleRate;
        proc_->setupProcessing(setup);
        proc_->setActive(true);
        buf_.assign(static_cast<std::size_t>(kBuses * 2 * kBlock), 0.0f);
        for (int c = 0; c < kBuses * 2; ++c)
            chans_[static_cast<std::size_t>(c)] = buf_.data() + static_cast<std::size_t>(c * kBlock);
        for (int b = 0; b < kBuses; ++b)
        {
            auto& bb            = bus_[static_cast<std::size_t>(b)];
            bb.numChannels      = 2;
            bb.channelBuffers32 = &chans_[static_cast<std::size_t>(b * 2)];
            bb.silenceFlags     = 0;
        }
        data_.processMode            = kRealtime;
        data_.symbolicSampleSize     = kSample32;
        data_.numSamples             = kBlock;
        data_.numOutputs             = kBuses;
        data_.outputs                = bus_.data();
        data_.inputParameterChanges  = &params_;
        data_.inputEvents            = &events_;
    }
    ~Rig()
    {
        proc_->setActive(false);
        proc_->terminate();
    }
    Rig(const Rig&)            = delete;
    Rig& operator=(const Rig&) = delete;
    Rig(Rig&&)                 = delete;
    Rig& operator=(Rig&&)      = delete;

    /// Load the kit (from silence: every voice and the limiter start fresh).
    void load(const std::vector<std::uint8_t>& comp)
    {
        proc_->setActive(false);
        MemoryStream ms;
        int32 written = 0;
        ms.write(const_cast<std::uint8_t*>(comp.data()), static_cast<int32>(comp.size()), &written);
        ms.seek(0, IBStream::kIBSeekSet, nullptr);
        proc_->setState(&ms);
        proc_->setActive(true);
    }

    Membrum::VoicePool& pool() noexcept { return proc_->voicePoolForTest(); }

    /// One hit of `note`, `numSamples` of the main bus, mono (L + R) / 2. Once
    /// every voice has ended and 16 blocks in a row stay below 1e-8, the rest
    /// of the window is left at zero instead of rendered (as TestRig::render
    /// does): it adds no energy to a band within 40 dB of the loudest.
    std::vector<float> renderHit(int note, int numSamples)
    {
        std::vector<float> mono(static_cast<std::size_t>(numSamples), 0.0f);
        int quietBlocks = 0;
        for (int start = 0; start < numSamples && quietBlocks < 16; start += kBlock)
        {
            const int n = std::min(kBlock, numSamples - start);
            events_.clear();
            params_.clear();
            if (start == 0)
                events_.addNoteOn(static_cast<int16>(note), kVelocity, 0);
            std::fill(buf_.begin(), buf_.end(), 0.0f);
            data_.numSamples = n;
            proc_->process(data_);
            float blockPeak = 0.0f;
            for (int s = 0; s < n; ++s)
            {
                float l = chans_[0][s];
                float r = chans_[1][s];
                if (!Krate::DSP::detail::isFinite(l)) l = 0.0f;
                if (!Krate::DSP::detail::isFinite(r)) r = 0.0f;
                mono[static_cast<std::size_t>(start + s)] = 0.5f * (l + r);
                blockPeak = std::max({blockPeak, std::abs(l), std::abs(r)});
            }
            if (!proc_->voicePoolForTest().isAnyVoiceActive() && blockPeak < 1e-8f)
                ++quietBlocks;
            else
                quietBlocks = 0;
        }
        return mono;
    }

private:
    std::unique_ptr<Membrum::Processor>                              proc_;
    std::vector<float>                                               buf_;
    std::array<float*, static_cast<std::size_t>(kBuses * 2)>          chans_{};
    std::array<AudioBusBuffers, static_cast<std::size_t>(kBuses)>     bus_{};
    ProcessData                                                      data_{};
    Krate::Test::EventList                                           events_;
    Krate::Test::ParameterChanges                                    params_;
};

/// Octave-band energies (continuous-time units) of the first second of `x`:
/// Hann window of 8192 samples at 48 kHz, the same length in seconds at
/// `sampleRate` (FFT zero padded to the next power of 2), hop = window / 4.
std::array<double, kBands> octaveBands(const std::vector<float>& x, double sampleRate)
{
    const int win = static_cast<int>(std::lround(8192.0 * sampleRate / 48000.0));
    int nfft = 8192;
    while (nfft < win)
        nfft *= 2;
    const int hop = win / 4;
    const int len = std::min(static_cast<int>(std::lround(sampleRate)), static_cast<int>(x.size()));

    Krate::DSP::FFT fft;
    fft.prepare(static_cast<std::size_t>(nfft));
    std::vector<float> frame(static_cast<std::size_t>(nfft), 0.0f);
    std::vector<Krate::DSP::Complex> spec(static_cast<std::size_t>(nfft / 2 + 1));
    std::vector<double> power(spec.size(), 0.0);
    for (int start = -win + hop; start < len; start += hop)
    {
        for (int i = 0; i < win; ++i)
        {
            const int idx = start + i;
            const double w = 0.5 * (1.0 - std::cos(2.0 * std::numbers::pi * static_cast<double>(i)
                                                   / static_cast<double>(win)));
            frame[static_cast<std::size_t>(i)] =
                (idx >= 0 && idx < len) ? static_cast<float>(x[static_cast<std::size_t>(idx)] * w) : 0.0f;
        }
        fft.forward(frame.data(), spec.data());
        for (std::size_t k = 0; k < spec.size(); ++k)
        {
            const double m = static_cast<double>(spec[k].magnitude());
            power[k] += m * m;
        }
    }
    // Parseval: sum |X_k|^2 / nfft = sum (w x)^2; / sampleRate for seconds;
    // the overlap's window energy (0.375 win / hop) is the same at every rate.
    std::array<double, kBands> bands{};
    for (std::size_t k = 1; k < power.size(); ++k)
    {
        const double f = static_cast<double>(k) * sampleRate / static_cast<double>(nfft);
        const int b = static_cast<int>(std::floor(std::log2(f / kBandLoHz)));
        if (b >= 0 && b < kBands)
            bands[static_cast<std::size_t>(b)] +=
                power[k] / (sampleRate * static_cast<double>(nfft)) * static_cast<double>(hop)
                / static_cast<double>(win);
    }
    return bands;
}

using BandLevels = std::vector<std::array<double, kBands>>;

/// Band levels (dB) of every pad in `notes` of `kit` at `sampleRate`, for
/// `sets` consecutive sets of `hits` hits: set s is the power mean over hits
/// firstHit + s * hits .. firstHit + (s + 1) * hits - 1. Every hit is played on
/// a freshly loaded kit, so one Processor serves every set (preparing a kit
/// with FMImpulse pads takes seconds the first time).
std::vector<BandLevels> bandLevelSetsOf(const std::vector<std::uint8_t>& comp, const std::vector<int>& notes,
                                        double sampleRate, std::uint32_t firstHit, int hits, int sets);

std::vector<BandLevels> padBandLevelSets(int kit, const std::vector<int>& notes, double sampleRate,
                                         std::uint32_t firstHit, int hits, int sets)
{
    const auto comp = loadKitComponentState(kit);
    REQUIRE_FALSE(comp.empty());
    return bandLevelSetsOf(comp, notes, sampleRate, firstHit, hits, sets);
}

/// padBandLevelSets on a loaded kit, with no Catch2 macro: the median case
/// calls it from worker threads (Catch2 assertions are not thread-safe).
std::vector<BandLevels> bandLevelSetsOf(const std::vector<std::uint8_t>& comp, const std::vector<int>& notes,
                                        double sampleRate, std::uint32_t firstHit, int hits, int sets)
{
    Rig rig(sampleRate);
    const int numSamples = static_cast<int>(std::lround(sampleRate));
    std::vector<BandLevels> out(static_cast<std::size_t>(sets));
    for (int note : notes)
    {
        const int pad = note - Membrum::kFirstDrumNote;
        for (int s = 0; s < sets; ++s)
        {
            std::array<double, kBands> sum{};
            for (int h = 0; h < hits; ++h)
            {
                rig.load(comp);
                rig.pool().setPadHitCountForTest(pad, firstHit + static_cast<std::uint32_t>(s * hits + h));
                const auto bands = octaveBands(rig.renderHit(note, numSamples), sampleRate);
                for (int b = 0; b < kBands; ++b)
                    sum[static_cast<std::size_t>(b)] += bands[static_cast<std::size_t>(b)];
            }
            std::array<double, kBands> db{};
            for (int b = 0; b < kBands; ++b)
                db[static_cast<std::size_t>(b)] =
                    10.0 * std::log10(std::max(sum[static_cast<std::size_t>(b)] / hits, 1.0e-30));
            out[static_cast<std::size_t>(s)].push_back(db);
        }
    }
    return out;
}

/// Band levels (dB, power mean over hits firstHit .. firstHit + hits - 1) of
/// every pad in `notes` of `kit` at `sampleRate`.
BandLevels padBandLevels(int kit, const std::vector<int>& notes, double sampleRate, std::uint32_t firstHit,
                         int hits = kHits)
{
    return padBandLevelSets(kit, notes, sampleRate, firstHit, hits, 1).front();
}

double bandDistance(const std::array<double, kBands>& x, const std::array<double, kBands>& ref)
{
    const double loud = *std::max_element(ref.begin(), ref.end());
    double ss = 0.0;
    int n = 0;
    for (int b = 0; b < kBands; ++b)
    {
        const auto i = static_cast<std::size_t>(b);
        if (ref[i] < loud - kInBandDb)
            continue;
        const double d = x[i] - ref[i];
        ss += d * d;
        ++n;
    }
    return std::sqrt(ss / static_cast<double>(std::max(n, 1)));
}

struct PadReading
{
    int    kit   = 0;
    int    note  = 0;
    double d96   = 0.0;
    double floor = 0.0;
};

/// 96 kHz distance and 48 kHz floor of `notes` of `kit` on sets of `hits`
/// hits (48 kHz reference = hits 0 .. hits - 1, floor = the next `hits`, test
/// rate = hits 0 .. hits - 1); each pad printed.
std::vector<PadReading> readKit(int kit, const std::vector<int>& notes, int hits)
{
    const auto at48  = padBandLevelSets(kit, notes, 48000.0, 0u, hits, 2);
    const auto& ref  = at48[0];
    const auto& other = at48[1];
    const auto hi    = padBandLevels(kit, notes, 96000.0, 0u, hits);
    std::vector<PadReading> out;
    for (std::size_t i = 0; i < notes.size(); ++i)
    {
        PadReading r{.kit = kit, .note = notes[i], .d96 = bandDistance(hi[i], ref[i]),
                     .floor = bandDistance(other[i], ref[i])};
        UNSCOPED_INFO(kKits[static_cast<std::size_t>(kit)].name << " " << r.note << ": 96 kHz band distance "
                      << r.d96 << " dB, 48 kHz hit-to-hit floor " << r.floor << " dB, over floor "
                      << (r.d96 - r.floor) << " dB");
        out.push_back(r);
    }
    return out;
}

/// The enabled notes of a loaded kit, with no Catch2 macro (worker threads).
std::vector<int> enabledNotesOf(const std::vector<std::uint8_t>& comp)
{
    Rig rig(48000.0);
    rig.load(comp);
    std::vector<int> notes;
    for (int p = 0; p < Membrum::kNumPads; ++p)
        if (rig.pool().padConfig(p).enabled >= 0.5f)
            notes.push_back(Membrum::kFirstDrumNote + p);
    return notes;
}

std::vector<int> enabledNotes(int kit)
{
    const auto comp = loadKitComponentState(kit);
    REQUIRE_FALSE(comp.empty());
    return enabledNotesOf(comp);
}

/// The enabled pads of a kit from its stored state alone (no Processor, so
/// cheap): the pad's enabled slot, which is what the voice pool reads.
int storedEnabledPadCount(int kit)
{
    const auto comp = loadKitComponentState(kit);
    REQUIRE_FALSE(comp.empty());
    MemoryStream ms;
    int32 w = 0;
    ms.write(const_cast<std::uint8_t*>(comp.data()), static_cast<int32>(comp.size()), &w);
    ms.seek(0, IBStream::kIBSeekSet, nullptr);
    Membrum::State::KitSnapshot snap;
    REQUIRE(Membrum::State::readComponentState(&ms, snap) == kResultOk);
    int n = 0;
    for (const auto& p : snap.pads)
        if (p.sound[Membrum::kSlotEnabled] >= 0.5)
            ++n;
    return n;
}

void checkOverFloor(const std::vector<PadReading>& readings)
{
    for (const auto& r : readings)
    {
        INFO(kKits[static_cast<std::size_t>(r.kit)].name << " " << r.note << ": 96 kHz band distance "
             << r.d96 << " dB against the 48 kHz hit-to-hit floor " << r.floor << " dB (bar: floor + "
             << kOverFloorDb << " dB)");
        CHECK(r.d96 - r.floor <= kOverFloorDb);
    }
}

void checkPads(const std::vector<std::pair<int, int>>& pads, int hits = kHits)
{
    std::vector<PadReading> all;
    for (const auto& [kit, note] : pads)
    {
        const auto r = readKit(kit, {note}, hits);
        all.insert(all.end(), r.begin(), r.end());
    }
    checkOverFloor(all);
}

/// Every enabled pad of `kit`, on sets of kLongHits hits.
void checkKit(int kit)
{
    const auto all = readKit(kit, enabledNotes(kit), kLongHits);
    REQUIRE_FALSE(all.empty());
    checkOverFloor(all);
}

} // namespace

// Per push: one or two pads per case (ruling Q3), so each stays a short shard:
// the pads furthest above their own floor before the fix and the pads the fix
// plan names, one per cause found. Comments: 96 kHz distance - floor (dB) at
// 32 hits before the fix -> after it (T4.39 kit probe, kit3/base and kit3/t).
TEST_CASE("T4.39: 808 Electronic Kit 40 and Latin Perc 55 sound at 96 kHz within their 48 kHz hit-to-hit spread",
          "[sample_rate][kit]")
{
    // NoiseBurst SVF, and the NoiseBody wash: +1.24 -> -0.23, +2.47 -> +0.28.
    checkPads({{5, 40}, {12, 55}});
}

TEST_CASE("T4.39: Acoustic Studio Kit 58 and LinnDrum CR-78 54 sound at 96 kHz within their 48 kHz hit-to-hit spread",
          "[sample_rate][kit]")
{
    checkPads({{0, 58}, {7, 54}});  // NoiseBurst SVF: +2.66 -> -0.48, +1.90 -> -0.48
}

TEST_CASE("T4.39: Cajon and Frames 43 and Latin Perc 56 sound at 96 kHz within their 48 kHz hit-to-hit spread",
          "[sample_rate][kit]")
{
    checkPads({{10, 43}, {12, 56}});  // NoiseBurst SVF: +1.97 -> -0.29, +2.72 -> -0.53
}

TEST_CASE("T4.39: the note-42 closed hats of Experimental FX and 808 sound at 96 kHz within their 48 kHz hit-to-hit spread",
          "[sample_rate][kit]")
{
    // Named by the fix plan: +1.21 -> -0.98, +1.31 -> -1.59 on 32-hit sets. The
    // EFX hat's 48 kHz floor spans 0.3-1.4 dB over disjoint 32-hit sets, so both
    // hats read 64-hit sets (T8.6 follow-up).
    checkPads({{17, 42}, {5, 42}}, kLongHits);
}

TEST_CASE("T4.39: Experimental FX Kit 41 and Ghost Bones 45 sound at 96 kHz within their 48 kHz hit-to-hit spread",
          "[sample_rate][kit]")
{
    // The control grid in time (a Plate pitch sweep), and FMImpulse into a
    // Bell: +1.14 -> +0.01, +1.04 -> -0.07.
    checkPads({{17, 41}, {18, 45}});
}

TEST_CASE("T4.39: the Acoustic Studio Kit note-42 hat and Glass Bell Garden 64 sound at 96 kHz within their 48 kHz hit-to-hit spread",
          "[sample_rate][kit]")
{
    checkPads({{0, 42}, {19, 64}});  // named by the fix plan: +1.73 -> -1.53, +1.99 -> -0.72
}

TEST_CASE("T4.39: Drone and Sustain 57 (FMImpulse into String) sounds at 96 kHz within its 48 kHz hit-to-hit spread",
          "[sample_rate][kit]")
{
    // Fix plan T8.7 Q3: an FMImpulse pad's gains are per velocity step, so its
    // String gain came from the host-rate probe's sampled peak, which reads the
    // waveguide 1.05 dB quiet at 96 kHz (+1.03 over its floor on 64-hit sets).
    // The 48 kHz String gain at the step's velocity is handed on now.
    checkPads({{16, 57}}, kLongHits);
}

// Nightly: every enabled factory pad, one case per kit, so the gate's shards
// spread them (one case per category ran 14-23 min serially).
#define T439_EVERY_PAD_OF_KIT(N)                                                                               \
    TEST_CASE("T4.39: every factory pad of kit " #N " sounds at 96 kHz within its 48 kHz hit-to-hit spread",  \
              "[sample_rate][kit][long]")                                                                       \
    {                                                                                                           \
        checkKit(N);                                                                                            \
    }

T439_EVERY_PAD_OF_KIT(0)
T439_EVERY_PAD_OF_KIT(1)
T439_EVERY_PAD_OF_KIT(2)
T439_EVERY_PAD_OF_KIT(3)
T439_EVERY_PAD_OF_KIT(4)
T439_EVERY_PAD_OF_KIT(5)
T439_EVERY_PAD_OF_KIT(6)
T439_EVERY_PAD_OF_KIT(7)
T439_EVERY_PAD_OF_KIT(8)
T439_EVERY_PAD_OF_KIT(9)
T439_EVERY_PAD_OF_KIT(10)
T439_EVERY_PAD_OF_KIT(11)
T439_EVERY_PAD_OF_KIT(12)
T439_EVERY_PAD_OF_KIT(13)
T439_EVERY_PAD_OF_KIT(14)
T439_EVERY_PAD_OF_KIT(15)
T439_EVERY_PAD_OF_KIT(16)
T439_EVERY_PAD_OF_KIT(17)
T439_EVERY_PAD_OF_KIT(18)
T439_EVERY_PAD_OF_KIT(19)
static_assert(kKits.size() == 20, "one every-pad case per factory kit");

// The per-kit cases above read more than 80 pads per kit category, as the
// per-category cases they replace required (counted from the stored kits:
// no render, so per push).
TEST_CASE("T4.39: the every-pad 96 kHz cases read more than 80 pads in every kit category", "[sample_rate][kit]")
{
    for (int category = 0; category < 4; ++category)
    {
        int pads = 0;
        for (int kit = category * 5; kit < category * 5 + 5; ++kit)
            pads += storedEnabledPadCount(kit);
        INFO(kKits[static_cast<std::size_t>(category * 5)].category << ": " << pads << " enabled pads");
        CHECK(pads > 80);
    }
}

TEST_CASE("T4.39: the median factory pad's 96 kHz band distance to 48 kHz is at most 0.6 dB",
          "[sample_rate][kit][long]")
{
    // The median needs every pad, so it stays one case; its 20 kits render on
    // worker threads (one Processor per kit, as a host runs instances side by
    // side) and are gathered in kit order, so the median does not depend on
    // the schedule. Catch2 assertions stay on this thread.
    std::vector<std::vector<std::uint8_t>> comps;
    for (int kit = 0; kit < static_cast<int>(kKits.size()); ++kit)
    {
        comps.push_back(loadKitComponentState(kit));
        REQUIRE_FALSE(comps.back().empty());
    }
    std::vector<std::vector<double>> perKit(comps.size());
    std::atomic<int> nextKit{0};
    const auto work = [&]() {
        for (int kit = nextKit++; kit < static_cast<int>(comps.size()); kit = nextKit++)
        {
            const auto& comp  = comps[static_cast<std::size_t>(kit)];
            const auto notes  = enabledNotesOf(comp);
            const auto ref    = bandLevelSetsOf(comp, notes, 48000.0, 0u, kHits, 1).front();
            const auto hi     = bandLevelSetsOf(comp, notes, 96000.0, 0u, kHits, 1).front();
            auto& out = perKit[static_cast<std::size_t>(kit)];
            for (std::size_t i = 0; i < notes.size(); ++i)
                out.push_back(bandDistance(hi[i], ref[i]));
        }
    };
    const unsigned threads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t)
        pool.emplace_back(work);
    for (auto& t : pool)
        t.join();
    std::vector<double> d;
    for (const auto& k : perKit)
        d.insert(d.end(), k.begin(), k.end());
    REQUIRE(d.size() > 400u);
    std::sort(d.begin(), d.end());
    const double median = d[d.size() / 2];
    INFO("median 96 kHz band distance over " << d.size() << " pads: " << median << " dB (bar "
         << kMedianDb << " dB)");
    std::printf("T4.39 MEDIAN %zu pads, %u threads: %.6f dB (bar %.1f dB)\n", d.size(), threads, median, kMedianDb);
    std::fflush(stdout);
    CHECK(median <= kMedianDb);
}

