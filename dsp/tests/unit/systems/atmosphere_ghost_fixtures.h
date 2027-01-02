// ==============================================================================
// atmosphere_ghost_fixtures.h
// Shared, test-only fixtures for the Vorago Phase 10a AtmosphereEngine ghost
// extension (reverse grains + event-triggered grains)
// ==============================================================================
// Spec:  specs/vorago-phase10a-ghost-extension/spec.md
// Plan:  specs/vorago-phase10a-ghost-extension/plan.md   (S3.2 "Per-criterion
//        design", P-2 "full-ring pre-roll", S3.3 non-finiteness)
// Tasks: specs/vorago-phase10a-ghost-extension/tasks.md  T002 (this file),
//        T005 (appends the base-commit PROVENANCE constants below)
//
// WHY THIS FILE EXISTS. Five Phase 10a TUs share one operating point, one
// pre-roll rule, one excitation and one non-finiteness predicate. Defining them
// once is what makes SC-001's mechanism checkable: T005 copies THIS header,
// unchanged, into a worktree at the base commit
// `374580d7d0f0631561413310bd3085e15ba7279c` and runs the IDENTICAL fixture
// function there to harvest the stored references. Duplicating the fixtures per
// TU would make "the base-commit worktree runs the identical fixture" a claim
// no reader can check.
//
// HARD CONSTRAINT: THIS HEADER MUST COMPILE AGAINST THE BASE COMMIT.
// It may therefore name ONLY shipped `AtmosphereEngine` API. No
// `setGrainReverseProbability`, no `triggerGrain`, no `getReverseRngState`, no
// `kReverseSalt` and no other Phase 10a accessor appears anywhere below - those
// arrive at T008/T010/T013/T015/T017 and belong in the cases, not here.
//
// NO CMAKE ENTRY. `dsp/tests/CMakeLists.txt`'s `dsp_systems_tests` source list
// is enumerated and names `.cpp` only; a test-local header living beside its
// TUs is house-legal, with precedents in this directory:
//   dsp/tests/unit/systems/ecosystem_metrics_test_helpers.h
//   dsp/tests/unit/systems/harmonic_cloud_pre_amendment_fingerprints.h
//   dsp/tests/unit/systems/vorago_perf_budget.h                     (T001)
//
// ODR SWEEP (roadmap line 594), run this session over `dsp/ plugins/ tools/`:
//   VoragoGhostFix        0 hits
//   applyVoragoGhost      0 hits
//   GhostConfig           0 hits
//   preRollFullRing       0 hits
//   excitePinkPlusTone    0 hits
//   exciteChirp           0 hits
//   schedulerTicks        0 hits
//   isNonFiniteBits       13 hits, ALL of them inside the anonymous namespace of
//                         `plugins/seraphis/tests/integration/effects_chain_test.cpp`
//                         (declared `:965`, defined `:2623`) - a different test
//                         binary (`seraphis_tests`), internal linkage, and this
//                         one is `VoragoGhostFix::isNonFiniteBits`. No collision.
// Everything here is `inline` and namespace-qualified, so every including TU
// shares one definition.
// ==============================================================================
#pragma once

#include <krate/dsp/core/db_utils.h>          // L0  detail::opaqueFloatBits
#include <krate/dsp/core/math_constants.h>    // L0  kTwoPi
#include <krate/dsp/core/random.h>            // L0  Xorshift32, deriveStreamSeed
#include <krate/dsp/systems/atmosphere_engine.h>  // L3  the component under test

#include <render_fingerprint.h>  // test_helpers  RenderFingerprint (section 6)

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace VoragoGhostFix {

// =============================================================================
// 1. The Vorago ghost operating point (FR-017)
// =============================================================================

/// The seven FR-017 ghost values, plus the prepare-time geometry they need.
///
/// The values are EXACTLY what `vorago_perf_test.cpp:611-632`'s
/// `buildAtmosphere()` writes, which is in turn what
/// `VoragoEngine::prepare()` installs (`vorago_engine.h:290-307`). They are
/// reproduced as literals rather than read from `VoragoEngineConfig` for two
/// reasons: this header may not grow a `vorago_engine.h` include (it has to
/// compile in a bare base-commit worktree with the smallest possible surface),
/// and the perf TU already reproduces them for the same reason it records at
/// `vorago_perf_test.cpp:626-628` - `VoragoEngine::kDefaultAtmosBlur` is an
/// engine-owned PRIVATE default, not part of the component contract.
///
/// `level = 0.60f` is `VoragoEngine::kGhostBurstPeak` (`vorago_engine.h:206`),
/// i.e. the ghost's ACTIVE level - the same deliberate divergence from the
/// prepare-time 0.0 that `buildAtmosphere()` documents at
/// `vorago_perf_test.cpp:600-610`: a level-0 arm measures the idle path.
struct GhostConfig {
    // --- prepare-time geometry ---
    double sampleRate = 48000.0;
    std::uint32_t seed = 1u;
    float captureSeconds = 20.0f;   ///< vorago_engine.h:120; C = nextPowerOf2(960 000) = 1 048 576
    bool blurEnabled = true;        ///< vorago_engine.h:121
    bool freezeEnabled = false;     ///< vorago_engine.h:123
    std::size_t blurFftSize = 1024;    ///< vorago_engine.h:124
    std::size_t freezeFftSize = 2048;  ///< vorago_engine.h:125
    std::size_t maxBlockSamples = 2048;  ///< vorago_engine.h:107

    // --- the seven FR-017 control values ---
    float density = 0.30f;
    float grainSeconds = 12.0f;
    float pitchSemitones = -12.0f;
    float positionSpread = 0.90f;
    float blur = 0.85f;           ///< roadmap line 114's darker blur default
    float decorrelation = 0.85f;
    float level = 0.60f;          ///< == VoragoEngine::kGhostBurstPeak (vorago_engine.h:206)
};

/// Prepare `engine` and write the Vorago ghost operating point onto it.
///
/// `prepare()` ends with `reset()` (`atmosphere_engine.h:400-402`), so the
/// engine is silent, the ring is empty and every counter is zero when this
/// returns - which is the precondition `preRollFullRing()` below assumes.
///
/// `setSeed()` is called AFTER `prepare()` deliberately: `prepare()`'s trailing
/// `reset()` re-seeds every stream from the stored seed, so seeding first and
/// preparing second would work too, but this order matches
/// `buildAtmosphere()`'s (`vorago_perf_test.cpp:614-621`) and leaves one
/// obvious place where the seed is set.
inline void applyVoragoGhost(Krate::DSP::AtmosphereEngine& engine,
                             const GhostConfig& config = GhostConfig{}) {
    engine.prepare(config.sampleRate,
                   Krate::DSP::AtmosphereEngine::PrepareConfig{
                       .captureSeconds = config.captureSeconds,
                       .blurEnabled = config.blurEnabled,
                       .freezeEnabled = config.freezeEnabled,
                       .blurFftSize = config.blurFftSize,
                       .freezeFftSize = config.freezeFftSize,
                       .maxBlockSamples = config.maxBlockSamples});
    engine.setSeed(config.seed);
    engine.setDensity(config.density);
    engine.setGrainSeconds(config.grainSeconds);
    engine.setPitchSemitones(config.pitchSemitones);
    engine.setPositionSpread(config.positionSpread);
    engine.setBlur(config.blur);
    engine.setDecorrelation(config.decorrelation);
    engine.setLevel(config.level);
}

// =============================================================================
// 2. Excitation (deterministic, portable)
// =============================================================================

/// Salts for the two excitation lanes. Arbitrary, and deliberately NOT any of
/// the component's own salts - `deriveStreamSeed` is a pure function of
/// (base, salt) (`core/random.h:102-111`) and these streams belong to the test,
/// not to the engine.
inline constexpr std::size_t kExciteSaltLeft = 0xA001;
inline constexpr std::size_t kExciteSaltRight = 0xA002;

/// Tone frequency, expressed in CYCLES PER SAMPLE rather than Hz so the
/// excitation is a pure function of (span length, seed) at any rate - which is
/// what lets one stored base-commit reference cover one fixture. 110 Hz at
/// 48 kHz.
inline constexpr double kToneCyclesPerSample = 110.0 / 48000.0;

/// Combined peak sits around -12 dBFS, matching the perf TU's own excitation
/// level (`vorago_perf_test.cpp:374`).
inline constexpr float kNoiseGain = 0.20f;
inline constexpr float kToneGain = 0.10f;

/// @brief Fill `left`/`right` with deterministic decorrelated pink noise plus a
///        steady low tone.
///
/// XORSHIFT32, NEVER `<random>`: `std::uniform_real_distribution` and friends
/// are not specified to produce the same sequence across standard libraries, so
/// a `<random>`-built excitation would give a different render on each
/// toolchain and no stored reference could survive CI. This is the same reason
/// `vorago_perf_test.cpp:380-381` states for its own excitation.
///
/// Pink shaping is Paul Kellet's three-pole economy filter - one multiply-add
/// per pole, no allocation, no transcendental. The two channels are
/// decorrelated by running two independent `Xorshift32` streams derived from
/// the same seed through `deriveStreamSeed` (`core/random.h:102-111`, which
/// never yields 0).
///
/// If the two spans differ in length, the shorter one bounds the generated
/// region and the remainder of the longer one is zeroed - so the function never
/// leaves a caller's buffer partially uninitialised.
inline void excitePinkPlusTone(std::span<float> left, std::span<float> right,
                               std::uint32_t seed) noexcept {
    std::fill(left.begin(), left.end(), 0.0f);
    std::fill(right.begin(), right.end(), 0.0f);

    Krate::DSP::Xorshift32 rngLeft{Krate::DSP::deriveStreamSeed(seed, kExciteSaltLeft)};
    Krate::DSP::Xorshift32 rngRight{Krate::DSP::deriveStreamSeed(seed, kExciteSaltRight)};

    // Kellet economy pink state, per channel.
    float bL0 = 0.0f, bL1 = 0.0f, bL2 = 0.0f;
    float bR0 = 0.0f, bR1 = 0.0f, bR2 = 0.0f;

    const double twoPi = static_cast<double>(Krate::DSP::kTwoPi);
    const double phaseStep = twoPi * kToneCyclesPerSample;
    double phase = 0.0;

    const std::size_t count = std::min(left.size(), right.size());
    for (std::size_t i = 0; i < count; ++i) {
        const float wL = rngLeft.nextFloat();   // [-1, 1]
        const float wR = rngRight.nextFloat();

        bL0 = 0.99765f * bL0 + wL * 0.0990460f;
        bL1 = 0.96300f * bL1 + wL * 0.2965164f;
        bL2 = 0.57000f * bL2 + wL * 0.1050186f;
        const float pinkL = bL0 + bL1 + bL2 + wL * 0.1848f;

        bR0 = 0.99765f * bR0 + wR * 0.0990460f;
        bR1 = 0.96300f * bR1 + wR * 0.2965164f;
        bR2 = 0.57000f * bR2 + wR * 0.1050186f;
        const float pinkR = bR0 + bR1 + bR2 + wR * 0.1848f;

        // Quadrature tone: the two channels carry the same partial 90 degrees
        // apart, so the pair is not a mono sum even before the noise.
        const float toneL = static_cast<float>(std::sin(phase));
        const float toneR = static_cast<float>(std::cos(phase));

        left[i] = kNoiseGain * pinkL + kToneGain * toneL;
        right[i] = kNoiseGain * pinkR + kToneGain * toneR;

        phase += phaseStep;
        if (phase >= twoPi) {
            phase -= twoPi;
        }
    }
}

/// @brief Fill `out` with a LINEAR chirp from `f0` to `f1` over `seconds`,
///        silence afterwards (SC-002's excitation).
///
/// The phase is evaluated in CLOSED FORM -
/// `phase(t) = 2*pi*(f0*t + 0.5*((f1-f0)/seconds)*t^2)` - rather than
/// accumulated per sample, so the instantaneous frequency at sample `i` is
/// exactly `f0 + sweepRate * i / sampleRate` with no accumulated drift. SC-002
/// (b) reads the sweep rate back off the rendered grain as a spectral-centroid
/// slope, so drift here would show up there as a measurement error.
///
/// The chirp occupies `[0, seconds)`; the caller places it in time by choosing
/// which sub-span it writes into. Samples beyond `seconds * sampleRate`, and
/// the whole span when the arguments are degenerate, are left at 0.
inline void exciteChirp(std::span<float> out, double sampleRate, double f0, double f1,
                        double seconds) noexcept {
    std::fill(out.begin(), out.end(), 0.0f);
    if (sampleRate <= 0.0 || seconds <= 0.0) {
        return;
    }

    const double sweepRate = (f1 - f0) / seconds;  // Hz per second
    const double twoPi = static_cast<double>(Krate::DSP::kTwoPi);
    const double spanSamples = seconds * sampleRate;
    const std::size_t limit =
        (spanSamples >= static_cast<double>(out.size()))
            ? out.size()
            : static_cast<std::size_t>(spanSamples);

    for (std::size_t i = 0; i < limit; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const double phase = twoPi * (f0 * t + 0.5 * sweepRate * t * t);
        out[i] = static_cast<float>(std::sin(phase));
    }
}

// =============================================================================
// 3. The full-ring pre-roll, defined ONCE (plan P-2 / S3.2)
// =============================================================================

/// @brief Render exactly `engine.getCaptureCapacitySamples()` samples of
///        excitation through `engine`, saturating its capture ring. Returns the
///        number of samples rendered.
///
/// WHY A SAMPLE COUNT AND NEVER A DURATION. `RollingCaptureBuffer::prepare()`
/// rounds the capacity UP to a power of two (`rolling_capture_buffer.h:75-93`,
/// echoed in the engine banner at `:37-40`), so the ring is NOT `captureSeconds`
/// of audio: at 48 kHz with `captureSeconds = 20` it is
/// `nextPowerOf2(960 000) = 1 048 576` samples = 21.845 s. Every seconds-stated
/// pre-roll in the reviewed drafts was short, and a short pre-roll leaves the
/// ring FILLING, where FR-050's reverse admission clause rejects births and a
/// ring-cold delta assertion fails on correct code. Availability saturates
/// because `RollingCaptureBuffer::getAvailableSamples()` is
/// `std::min(samplesWritten_, capacity_)` (`rolling_capture_buffer.h:443-445`),
/// so rendering `capacity_` samples saturates it and it stays saturated.
///
/// NO FIXTURE IN THIS PHASE STATES A PRE-ROLL IN SECONDS. A case that wants a
/// deliberately FILLING ring (T011 (A)) states its own explicit sample count
/// instead and does not call this helper.
///
/// @pre `engine` was just prepared (e.g. by `applyVoragoGhost`) or `reset()`.
/// @note Returns 0 for an unprepared engine (capacity is then 0), which is the
///       honest answer: nothing was rendered.
inline std::size_t preRollFullRing(Krate::DSP::AtmosphereEngine& engine, std::uint32_t seed = 1u,
                                   std::size_t blockSize = 512) {
    const std::size_t capacity = engine.getCaptureCapacitySamples();
    if (capacity == 0) {
        return std::size_t{0};
    }

    std::vector<float> inLeft(capacity, 0.0f);
    std::vector<float> inRight(capacity, 0.0f);
    excitePinkPlusTone(inLeft, inRight, seed);

    const std::size_t block = (blockSize == 0) ? std::size_t{1} : blockSize;
    std::vector<float> outLeft(block, 0.0f);
    std::vector<float> outRight(block, 0.0f);

    std::size_t rendered = 0;
    while (rendered < capacity) {
        const std::size_t n = std::min(block, capacity - rendered);
        engine.processStereoBlock(inLeft.data() + rendered, inRight.data() + rendered,
                                  outLeft.data(), outRight.data(), n);
        rendered += n;
    }
    return rendered;
}

/// @brief The capture ring's AVAILABLE sample count, computed by the test.
///
/// `AtmosphereEngine` exposes no `getAvailableSamples()` of its own (the name
/// appears at `atmosphere_engine.h:247`, `:255`, `:950`, `:1663`, `:1738`,
/// `:1995`, every one of them an internal `capture_.` use) and this phase does
/// NOT add one. The identity is exact:
/// `RollingCaptureBuffer::getAvailableSamples() == std::min(samplesWritten_,
/// capacity_)` (`rolling_capture_buffer.h:443-445`), and `samplesWritten_` is
/// the number of samples rendered since `prepare()`/`reset()`.
///
/// Returns `double` because every consumer compares it against the admission
/// arithmetic in `tryBirthGrain()`, which is computed in `double`.
[[nodiscard]] inline double availableSamples(std::size_t rendered, std::size_t capacity) noexcept {
    return static_cast<double>(std::min(rendered, capacity));
}

// =============================================================================
// 4. Non-finiteness, by bit pattern only
// =============================================================================

/// @brief True iff `value` is NaN or +/-Inf, decided on the BIT PATTERN.
///
/// NEVER `std::isnan` / `std::isinf` / `std::numeric_limits<float>::infinity()`
/// (FR-043, plan S3.3). Under `-ffast-math` / `-ffinite-math-only` the compiler
/// may assume no float is ever non-finite and fold such a test to `false`,
/// silently deleting the guard. A non-finite float is exactly "all eight
/// exponent bits set" - an INTEGER test on the bits, which no FP flag can
/// reshape.
///
/// The bits are read through the repo's own hardened launder,
/// `Krate::DSP::detail::opaqueFloatBits` (`core/db_utils.h:68-74`), rather than
/// a bare `memcpy`: on GCC/Clang it routes the integer through an empty `asm`
/// so value-provenance facts (LLVM `nofpclass`) cannot reach the test either.
/// The mask is the same one
/// `plugins/seraphis/tests/integration/effects_chain_test.cpp:2623-2627` uses.
///
/// Usable in EVERY Phase 10a TU, including the four that are deliberately NOT
/// on the `-fno-fast-math` list - which is the point: SC-004's detection-only
/// NaN/Inf check stays on the fast-math path and still has teeth.
[[nodiscard]] inline bool isNonFiniteBits(float value) noexcept {
    return (Krate::DSP::detail::opaqueFloatBits(value) & 0x7F800000u) == 0x7F800000u;
}

// =============================================================================
// 5. Scheduler tick accounting
// =============================================================================

/// @brief The number of density-scheduler birth ATTEMPTS a render of
///        `renderedSamples` samples produces at `density`.
///
/// `= 1 + floor(renderedSeconds / interonsetSeconds)`.
///
/// THE LEADING 1 IS THE FREE TICK AT SAMPLE 0, and it is the reason no test in
/// this phase hard-codes a tick count. `GrainScheduler::reset()` sets
/// `samplesUntilNextGrain_ = 0.0f` (`grain_scheduler.h:40`) and `process()`
/// decrements BEFORE testing `<= 0.0f` (`:73-76`), so the scheduler fires on the
/// very first rendered sample of a freshly reset engine. Assertions that
/// forgot it (the reviewed draft's bare `== 64`) are wrong on correct code.
///
/// THIS IS THE `jitter = 0` COUNT, i.e. the count at the nominal interonset
/// `sampleRate / density` (`grain_scheduler.h:100-103`). With jitter the
/// interval is scaled by `1 + u * jitter * 0.5`, `u` in [-1, 1] (`:78-88`), so
/// the realised count is bounded rather than predicted: a case that runs with
/// jitter uses the SHORTEST admissible interval to get a ceiling (e.g. T011 (C)
/// / T012 (a), where `density = 0.30`, `jitter = 0.5` gives
/// `(1/0.30) * (1 - 0.5*0.5) = 2.5 s`) and never claims equality.
///
/// The density floor mirrors the component's own: `GrainScheduler::setDensity`
/// applies `std::max(0.1f, grainsPerSecond)` (`grain_scheduler.h:47`) and
/// `AtmosphereEngine::kMinDensity` is documented as the same floor (`:303`), so
/// the effective interonset never divides by something smaller.
[[nodiscard]] inline std::size_t schedulerTicks(std::size_t renderedSamples, double sampleRate,
                                                float density) noexcept {
    if (sampleRate <= 0.0) {
        return std::size_t{1};  // the free tick at sample 0, and nothing else
    }
    const float effectiveDensity =
        std::max(Krate::DSP::AtmosphereEngine::kMinDensity, density);
    const double renderedSeconds = static_cast<double>(renderedSamples) / sampleRate;
    const double interonsetSeconds = 1.0 / static_cast<double>(effectiveDensity);
    return std::size_t{1} + static_cast<std::size_t>(
                                std::floor(renderedSeconds / interonsetSeconds));
}

// =============================================================================
// 6. Base-commit stored references
// =============================================================================
//
// ============================ PROVENANCE (T005) ==============================
//
// THESE ARE STORED REFERENCES, RE-MEASURED UNDER A DOCUMENTED RULE AND NEVER
// HAND-EDITED. A failure against one of them is a FINDING, not an invitation to
// update the literal. (The wording is the perf TU's own,
// `vorago_perf_test.cpp:236-253`, adopted deliberately.)
//
//   Base commit    374580d7d0f0631561413310bd3085e15ba7279c
//                  "feat(vorago): Phase 10 Voice and Engine"
//   Harvested by   a throwaway `git worktree add ../iterum-basecommit <sha>`,
//                  into which THIS header was copied unchanged alongside a
//                  throwaway `dsp/tests/ghost_ref_dump.cpp` registered in the
//                  worktree's `dsp/tests/CMakeLists.txt` only. The worktree was
//                  removed afterwards; nothing of it is committed. The dump
//                  therefore ran the IDENTICAL fixture functions defined above -
//                  which is the whole mechanism SC-001 clause 1 rests on.
//   Machine        CODEBOX, 13th Gen Intel(R) Core(TM) i9-13900HX,
//                  Windows 11 Pro 10.0.26200
//   Toolchain      MSVC 19.44 (cl.exe 14.44.35207), Visual Studio 17 2022
//                  generator, x64, Release. `enableFTZDAZ()` called before the
//                  first render, exactly as `dsp/tests/dsp_test_main.cpp` does
//                  for every KrateDSP test binary - denormal handling is part of
//                  the measured result.
//   Date           2026-09-23
//   Reproducible   The dump binary was run TWICE on this machine and the two
//                  outputs are byte-identical: every integer bit-identical and
//                  every fingerprint metric/checkpoint identical to the 17
//                  significant digits printed.
//
// NO BIT-EXACT FLOAT GOLDEN IS INTRODUCED HERE (roadmap line 605, FR-046). The
// two `RenderFingerprint` constants are consumed ONLY through
// `compareFingerprints(actual, reference).withinTolerance()`
// (`render_fingerprint.h:108-110`) at MEASURED per-comparison bounds; they are
// never compared for equality. The integer constants ARE exact equalities, and
// deliberately so - an integer counter and an `Xorshift32` state have no
// toolchain spread to absorb.
//
// =============================================================================

// -----------------------------------------------------------------------------
// 6.1 Fixture A - the 60 s AtmosphereEngine ghost render
//     (SC-001 clauses 1-3)
// -----------------------------------------------------------------------------
//
// EXACT PROTOCOL, so a consuming case can reproduce it without guessing:
//   AtmosphereEngine on the heap, `applyVoragoGhost(engine)` with the DEFAULT
//   `GhostConfig` above (48 kHz, seed 1, captureSeconds = 20, blur on, freeze
//   off, blurFftSize = 1024, freezeFftSize = 2048, maxBlockSamples = 2048, and
//   the seven FR-017 control values); excitation
//   `excitePinkPlusTone(inLeft, inRight, 1u)` over the WHOLE 2 880 000-sample
//   span; rendered front to back in blocks of `kReferenceRenderBlock` = 512;
//   the fingerprint is taken over the LEFT output channel, all 2 880 000
//   samples.
//
// Measured alongside, and recorded because a consumer should not have to
// rediscover it: `getCaptureCapacitySamples() == 1 048 576` at this
// configuration, i.e. the ring is 21.845 s and NOT the configured 20 s - the
// reason `preRollFullRing()` above states a sample count and never a duration.

/// The 60 s reference renders' block partition. Stated as a constant because
/// `AtmosphereEngine`'s output is partition-invariant only to within the
/// `render_fingerprint.h` tolerances (that invariance is itself a criterion,
/// SC-008 (e)), so a consumer that renders the reference fixture at a different
/// block size is not reproducing this measurement.
inline constexpr std::size_t kReferenceRenderBlock = 512u;

/// Sample count of both 60 s reference renders (60 s at 48 kHz).
inline constexpr std::size_t kReferenceRenderSamples = 2880000u;

/// Capture capacity observed at the `GhostConfig` default geometry.
/// `nextPowerOf2(20 * 48 000) = 1 048 576` (`rolling_capture_buffer.h:75-93`).
inline constexpr std::size_t kBaseCommitCaptureCapacity = 1048576u;

/// @brief Base-commit fingerprint of Fixture A's left channel.
/// @see PROVENANCE above. Consumed ONLY via `compareFingerprints(...)`.
/// RE-PINNED (block-rate audit T5.69, user ruling 2026-12-09 "store
/// readPosition as a double, and take scheduler option (a), carrying the
/// remainder"): GrainScheduler now carries each interval's fractional
/// remainder, so each grain interval keeps its sub-sample part (the onsets
/// move by under one sample per interval) and the density is exact. The
/// constant before it read worst metric relative error 1.28e-02 (the peak,
/// +0.11 dB; rms -0.01 %, meanAbs -0.01 %, total variation -0.07 %); every
/// counter (grains born / retired / skipped, the RNG state) was unchanged.
/// RE-PINNED AGAIN (block-rate audit T5.6, ruling R14 (a) and the in-run user
/// ruling of 2026-12-09), on top of T5.69: (1) the blur size is the size at
/// 44.1 kHz and the layer latency that size in ms, so at Fixture A's 48 kHz the
/// blurred bus leaves 1115 samples late instead of 1024
/// (kBaseCommitLatencySamples); (2) the grain pitch drift steps every
/// referenceScaledSamples(32, fs) samples (35 at 48 kHz) with its a and g from
/// that interval, so the walk is the 44.1 kHz walk in seconds. A DELIBERATE
/// change to what Fixture A renders: against the T5.69 constant it reads rms
/// +0.30 %, peak -9.1 % (-0.83 dB, the worst metric), meanAbs +0.61 %, total
/// variation -0.16 %, and the checkpoint samples moved; every counter is
/// unchanged. Harvested inside dsp_systems_tests by clause 1's own paste-ready
/// printer ('dsp_systems_tests.exe "AtmosphereGhost_DefaultInert"'), run twice
/// on the same binary; the two printed literals are byte-identical (md5
/// 7bf68b5c4d0fdfa8ec2fa3be12d983eb). Same machine and toolchain as the
/// PROVENANCE above. The drift lanes' 150 ms smoother then became the double
/// OnePoleSmoother transcription (same task); clause 1 passes against this
/// constant after it (bound 0.001), so it was not re-harvested.
inline constexpr Krate::DSP::TestUtils::RenderFingerprint kBaseCommitFingerprint{
    .rms = 0.045318883426688494,
    .peak = 0.310283362865448,
    .meanAbs = 0.032790417746025716,
    .totalVariation = 10641.583745060922,
    .checkpoints = {0.00000000f, 0.00000000f, 0.00543589890f, -0.0150014712f,
                    0.00839020498f, -0.0543303415f, 0.0500436388f, 0.0314029306f,
                    0.0386225209f, 0.00126798591f, -0.000307764625f, -0.0306121502f,
                    -0.0523730852f, 0.0117983026f, 0.00115373102f, -0.0161679313f,
                    0.00524709839f, -0.0355660357f, 0.0215239599f, 0.0946718603f,
                    -0.0193364527f, -0.0250209346f, -0.00731246592f, 0.00626041042f,
                    -0.0111375339f, -0.0693485141f, -0.0653378069f, 0.0335601307f,
                    0.0218251180f, -0.0139978267f, 0.0119367819f, 0.0198283028f}};

/// `getGrainRngState()` (`atmosphere_engine.h:1118`) after Fixture A.
/// SC-001 clause 2's no-trigger arm compares this as an INTEGER, at
/// probability 0 and at probability 1 - the check ADR-2's structural claim
/// needs and that no tolerance could absorb.
inline constexpr std::uint32_t kBaseCommitGrainRngState = 8918586u;

// SC-001 clause 3's counter identity, all after Fixture A
// (`atmosphere_engine.h:1053-1070`, `:1128`).
inline constexpr std::uint64_t kBaseCommitTotalBorn = 17u;
inline constexpr std::uint64_t kBaseCommitTotalRetired = 14u;
inline constexpr std::uint64_t kBaseCommitSkipPoolFull = 0u;
inline constexpr std::uint64_t kBaseCommitSkipRingCold = 1u;
/// The blur latency at Fixture A's 48 kHz: the 1024-sample blur at 44.1 kHz in
/// ms (block-rate audit T5.6, ruling R14 (a)), referenceScaledSamples(1024, 48000).
inline constexpr std::size_t kBaseCommitLatencySamples = 1115u;

// -----------------------------------------------------------------------------
// 6.2 Fixture B - the 60 s VoragoEngine default render plus one held note
//     (SC-010 (a), as amended by ruling B-2, spec.md "Session 2026-09-23
//     (build stage, T025 stop-and-surface)")
// -----------------------------------------------------------------------------
//
// EXACT PROTOCOL (the SOUNDING recipe of ruling B-2):
//   `TestUtils::Vorago::makeEngine(48000.0, VoragoEngineConfig{})`
//   (`tests/test_helpers/vorago_fixtures.h:734`), then, before any rendering,
//   `engine->setSeed(0x6057u)`, `engine->setPolyphony(1u)`,
//   `engine->noteOn(33u, 100u)` at sample 0 - and NOTHING else written: no
//   macro write, no `applyFastAttack`, no ecosystem-depth write, no other
//   setter. Then `TestUtils::Vorago::renderEngine(engine, l, r, 2 880 000, 512)`
//   (`:750`); the fingerprint is taken over the LEFT channel. The note is held
//   for the whole 60 s (no note-off). Any deviation makes the stored constant
//   inapplicable.
//
// HISTORY: the first harvest of this constant (2026-09-23, same base commit)
// used `VoragoEngineConfig` defaults with NO note-on and rendered 60 s of
// exact digital silence - every metric and all 32 checkpoints were 0. That
// made FR-046's measured-bounds derivation unsatisfiable (`compareFingerprints`
// divides by max(|reference|, 1e-12)), so ruling B-2 superseded it with the
// sounding recipe above. The all-zero constant is gone; it is not a fallback.
//
// PROVENANCE (third harvest - ruling B-3; SUPERSEDED 2026-09-28 by the fourth
// harvest below, kept for the record):
//   Base commit    374580d7d0f0631561413310bd3085e15ba7279c
//   Recipe         sounding recipe per B-2 (above)
//   Harvested      INSIDE `dsp_systems_tests` (B-3): the test binary's own link
//                  context, not a standalone dump - a standalone dump of the
//                  same commit reads 1.08e-4 higher on peak through /fp:fast
//                  COMDAT selection (`ContinuousBody::prepare` and
//                  `SubharmonicEngine::updateControl` are taken from
//                  continuous_body_test.obj / subharmonic_engine_test.obj in
//                  the test link, and compile differently in a small TU).
//   Harvested by   throwaway `git worktree add ../iterum-basecommit 374580d7`;
//                  one throwaway TEST_CASE with the paste-ready printer
//                  (`zz_harvest_fixture_b_test.cpp`) appended as the LAST
//                  entry of the worktree's `dsp_systems_tests` source list in
//                  `dsp/tests/CMakeLists.txt` - everything the shipped list
//                  has, in its order, then the harvest TU; worktree removed
//                  afterwards, nothing of it is committed.
//   Machine        CODEBOX, 13th Gen Intel(R) Core(TM) i9-13900HX,
//                  Windows 11 Pro 10.0.26200
//   Toolchain      MSVC 19.44.35228 (cl.exe 14.44.35207), Visual Studio 17 2022
//                  generator, x64, preset `windows-x64-release` (Release);
//                  `enableFTZDAZ()` via `dsp_test_main.cpp` before the render
//   Date           2026-09-23
//   Reproducible   `dsp_systems_tests.exe "ZZ_HarvestFixtureB"` was run TWICE;
//                  the two printed literals are byte-identical
//                  (md5 2b59e1ad46ffc3da16abc67f833a2f62)
//   Non-vacuous    rms = 0.10584018809847234 and peak = 0.28841844201087952 are
//                  both NON-ZERO, so a tolerance comparison against this
//                  reference exercises every metric and checkpoint; the
//                  consuming clause additionally guards `actual.rms > 0`.
//   Checkpoint 0   is exactly 0 because the render starts from a silent engine
//                  at sample 0 (printed with `std::showpoint` as `0.00000000f`).
// PROVENANCE (FIFTH harvest - Phase 13b FR-031(b) re-pin, user ruling
// 2026-09-28; SUPERSEDED 2026-09-30 by the sixth harvest below, kept for the
// record; its literal is in specs/vorago-phase13b-ecosystem-audibility/artifacts/
// final_ghost_fingerprint_harvest_run1.log):
//   Why            Phase 13b changes the default voicing BY DESIGN (FR-030): the
//                  ecosystem's agents now drive noise level, peak level, loop
//                  gain, ring coupling and peak freq wander through depth-scaled
//                  levers, and the peak/loop wake bases moved 0.50 -> 0.45. The
//                  third-harvest constant pinned the pre-13b render; clause (a)
//                  read worst metric error 0.0244 (bound 0.005) against it on the
//                  L2 tree, was carried as an EXPECTED RED through the tuning
//                  ladder, and is re-pinned ONCE here on the shipped tree
//                  (tasks T028). The clause's meaning is unchanged: "the
//                  ghost extension, default-inert, renders the default
//                  identically" - now against the 13b default.
//   Tree           Phase 13b FINAL tree: docs 6cef994b + fix e0beed68 + the
//                  phase's voice/engine edits INCLUDING the post-ladder wander-span
//                  fix (6 -> 3 st, Phase 10 SC-010) that moved the tree after the
//                  fourth harvest (which is therefore superseded). Committed as the
//                  phase's feat commit right after this harvest.
//   Recipe         sounding recipe per B-2 (unchanged; the consuming clause's
//                  own render, vorago_ghost_ext_test.cpp:458-507)
//   Harvested      INSIDE `dsp_systems_tests` (B-3): the consuming clause's own
//                  paste-ready printer, run as
//                  `dsp_systems_tests.exe "VoragoEngine_GhostExtensionWiring"`;
//                  logs specs/vorago-phase13b-ecosystem-audibility/artifacts/
//                  final_ghost_fingerprint_harvest_run1.log and _run2.log
//   Machine        CodeBox, 13th Gen Intel(R) Core(TM) i9-13900HX,
//                  Windows 11 Pro 10.0.26200
//   Toolchain      MSVC 19.44.35228 (cl.exe 14.44.35207), Visual Studio 17 2022
//                  generator, x64, preset `windows-x64-release` (Release);
//                  `enableFTZDAZ()` via `dsp_test_main.cpp` before the render
//   Date           2026-09-28
//   Reproducible   the case was run TWICE on the same binary; the two printed
//                  literals are byte-identical (md5 49afab675fb70cd1b3fdb3b0636c3198)
//   Non-vacuous    rms = 0.098545025744880874 and peak = 0.29962226748466492 are
//                  both NON-ZERO; checkpoint 0 is exactly 0 (silent engine at
//                  sample 0), as before.
// PROVENANCE (SIXTH harvest - Phase 14 FR-077 / FR-077a re-pin, user rulings
// 2026-09-30; SUPERSEDED the same day by the seventh harvest below, kept for
// the record; its literal is in specs/vorago-phase14-presets-release/artifacts/
// ghost_fingerprint_harvest6_run1.log):
//   Why            Phase 14 amends the default voicing BY RULING twice: sweep
//                  ruling S-1 adds the +30 dB noise-bus make-up in VoragoVoice
//                  (FR-077; the default -18 dB bed goes from inaudible to faint,
//                  and the faint bed re-routes the colony's trajectory), and
//                  sweep-2 ruling S-6 fixes NoiseGenerator's per-type level
//                  smoothers surviving reset() (FR-077a; the default slot-3
//                  MetallicHiss no longer fades in on its first render). The
//                  fifth-harvest constant pinned the 13b render; clause (a) read
//                  worst metric error 0.0864 (bound 0.005; checkpoint[30] 0.155
//                  vs 0.231) against it and is re-pinned ONCE here on the final
//                  Phase 14 tree. The clause's meaning is unchanged: "the ghost
//                  extension, default-inert, renders the default identically" -
//                  now against the Phase 14 default.
//   Tree           Phase 14 tree at the sixth harvest: 13b `59fbd9e6` + Phase 14
//                  docs `7a5198ed` + the phase's voice/plugin edits INCLUDING
//                  kNoiseBusMakeupDb = 30 (vorago_voice.h) and
//                  NoiseGenerator::snapLevelSmoothers() called from
//                  NoiseOrganism::applySlotConfiguration. Committed as the
//                  phase's feat commit.
//   Recipe         sounding recipe per B-2 (unchanged; the consuming clause's
//                  own render, vorago_ghost_ext_test.cpp:458-507)
//   Harvested      INSIDE `dsp_systems_tests` (B-3): the consuming clause's own
//                  paste-ready printer, run as
//                  `dsp_systems_tests.exe "VoragoEngine_GhostExtensionWiring"`;
//                  logs specs/vorago-phase14-presets-release/artifacts/
//                  ghost_fingerprint_harvest6_run1.log and _run2.log
//   Machine        CodeBox, 13th Gen Intel(R) Core(TM) i9-13900HX,
//                  Windows 11 Pro 10.0.26200
//   Toolchain      MSVC 19.44.35228 (cl.exe 14.44.35207), Visual Studio 17 2022
//                  generator, x64, preset `windows-x64-release` (Release);
//                  `enableFTZDAZ()` via `dsp_test_main.cpp` before the render
//   Date           2026-09-30
//   Reproducible   the case was run TWICE on the same binary; the two printed
//                  literals are byte-identical (md5 f1e53f803ff886a231cdc88ebed02698)
//   Non-vacuous    rms = 0.090743041569614491 and peak = 0.29633152484893799 are
//                  both NON-ZERO; checkpoint 0 is exactly 0 (silent engine at
//                  sample 0), as before.
// PROVENANCE (SEVENTH harvest - Phase 14 FR-077b re-pin, user ruling S-7
// 2026-09-30 17:25, specs/vorago-phase14-presets-release; SUPERSEDED 2026-10-04
// by the eighth harvest below, kept for the record; its literal is in
// specs/vorago-phase14-presets-release/artifacts/ghost_fingerprint_harvest7_run1.log):
//   Why            Re-author ruling S-7 adds the +12 dB ghost-tap make-up in
//                  VoragoEngine (FR-077b): the atmosphere's wet texture, which
//                  the default surface already carries at ghost peak level
//                  kGhostBurstPeak, is 12 dB louder in the render. The
//                  sixth-harvest constant pinned the pre-make-up render; clause
//                  (a) read worst metric error 0.1291 (bound 0.005;
//                  checkpoint[12] 0.259 vs 0.190) against it and is re-pinned
//                  ONCE here on the final Phase 14 tree. The clause's meaning is
//                  unchanged: "the ghost extension, default-inert, renders the
//                  default identically" - now against the Phase 14 default.
//   Tree           Phase 14 FINAL tree: the sixth-harvest tree plus
//                  kGhostTapMakeupDb = 12 (vorago_engine.h). Committed as the
//                  phase's feat commit.
//   Recipe         sounding recipe per B-2 (unchanged; the consuming clause's
//                  own render, vorago_ghost_ext_test.cpp:458-507)
//   Harvested      INSIDE `dsp_systems_tests` (B-3): the consuming clause's own
//                  paste-ready printer, run as
//                  `dsp_systems_tests.exe "VoragoEngine_GhostExtensionWiring"`;
//                  logs specs/vorago-phase14-presets-release/artifacts/
//                  ghost_fingerprint_harvest7_run1.log and _run2.log
//   Machine        CodeBox, 13th Gen Intel(R) Core(TM) i9-13900HX,
//                  Windows 11 Pro 10.0.26200
//   Toolchain      MSVC 19.44.35228 (cl.exe 14.44.35207), Visual Studio 17 2022
//                  generator, x64, preset `windows-x64-release` (Release);
//                  `enableFTZDAZ()` via `dsp_test_main.cpp` before the render
//   Date           2026-09-30
//   Reproducible   the case was run TWICE on the same binary; the two printed
//                  literals are byte-identical (md5 4805f945856d17ad52f15b0a41d75f4e)
//   Non-vacuous    rms = 0.096512938463810455 and peak = 0.33458879590034485 are
//                  both NON-ZERO; checkpoint 0 is exactly 0 (silent engine at
//                  sample 0), as before.
// PROVENANCE (this constant, EIGHTH harvest - Phase 13c FR-035 / SC-016 re-pin,
// tasks T059, specs/vorago-phase13c-capability-audibility):
//   Why            Phase 13c changes the default voicing BY RULING (the
//                  capability-audibility levers: bloom child gain
//                  kBloomChildGain = 1.5 (B-4), ecology wet make-up
//                  kEcologyWetMakeupDb = 30 (B-9), and the other ruled 13c
//                  ghost / route / attack / life / macro levers, all in
//                  vorago_voice.h / vorago_engine.h / vorago_macro_matrix.h /
//                  bloom_engine.h / feedback_ecology.h). The seventh-harvest
//                  constant pinned the Phase 14 render; clause (a) read worst
//                  metric error 0.186221 (bound 0.005; checkpoint[12] 0.143162
//                  vs 0.258899) against it (FR-034 ledger entry 3,
//                  artifacts/fr034_surfaced.md) and is re-pinned ONCE here on the
//                  final 13c tree (E-14). The clause's meaning is unchanged: "the
//                  ghost extension, default-inert, renders the default
//                  identically" - now against the Phase 13c default.
//   Tree           HEAD ae149a1c53307cb9bcc6227398f08926167379a2 (13c docs) + the
//                  phase's uncommitted dsp/include edits (git diff HEAD --
//                  dsp/include md5 e613c84f01125ecbe9e185872a0894d8: bloom_engine.h,
//                  feedback_ecology.h, vorago_engine.h, vorago_macro_matrix.h,
//                  vorago_voice.h); binary dsp_systems_tests.exe built
//                  2026-10-04 09:53:50 +0200.
//   Recipe         sounding recipe per B-2 (unchanged; the consuming clause's
//                  own render, vorago_ghost_ext_test.cpp:458-510)
//   Harvested      INSIDE `dsp_systems_tests` (B-3): the consuming clause's own
//                  paste-ready printer, run as
//                  `dsp_systems_tests.exe "VoragoEngine_GhostExtensionWiring"
//                  -c "clause (a) - the 60 s default render is unchanged from the
//                  base commit" -s`; logs
//                  specs/vorago-phase13c-capability-audibility/artifacts/
//                  reharvest_run1.log and reharvest_run2.log
//   Machine        CodeBox, 13th Gen Intel(R) Core(TM) i9-13900HX,
//                  Windows 11 Pro 10.0.26200
//   Toolchain      MSVC 19.44.35228, Visual Studio 17 2022 generator, x64,
//                  preset `windows-x64-release` (Release); `enableFTZDAZ()`
//                  via `dsp_test_main.cpp` before the render
//   Date           2026-10-04
//   Reproducible   the case was run TWICE on the same binary; the two printed
//                  literals are byte-identical (md5 32c7a7d17c12077e08316fa923ae05f8,
//                  over the printed block from `inline constexpr` to `}};`)
//   Non-vacuous    rms = 0.083921090720230143 and peak = 0.28364601731300354 are
//                  both NON-ZERO; checkpoint 0 is exactly 0 (silent engine at
//                  sample 0), as before.
// PROVENANCE (NINTH harvest - block-rate audit T5.6, ruling R14 (a),
// 2026-12-09; supersedes the eighth above, kept for the record):
//   Why            the smear and the atmosphere blur take their FFT sizes as
//                  the sizes at 44.1 kHz and report their latency in 44.1 kHz
//                  ms, so at Fixture B's 48 kHz the smear delays by 2229
//                  samples (was 2048) and the ghost blur by 1115 (was 1024).
//                  A DELIBERATE change to what Fixture B renders: the eighth-
//                  harvest constant read worst metric relative error 0.0019998
//                  (bound 0.005) - the metrics within their bound - and only
//                  the checkpoint samples moved with the shift.
//   Harvested      INSIDE dsp_systems_tests by clause (a)'s own paste-ready
//                  printer, run twice on the same binary (the gate shard and
//                  'dsp_systems_tests.exe "VoragoEngine_GhostExtensionWiring"');
//                  the two printed literals are byte-identical (md5
//                  72e8c49230e3f79fcc911a95c054512a over the printed block).
//   Machine        CodeBox, 13th Gen Intel(R) Core(TM) i9-13900HX, Windows 11 Pro
//   Toolchain      MSVC, Visual Studio 17 2022 generator, x64, preset
//                  windows-x64-release; enableFTZDAZ() via dsp_test_main.cpp
//   Non-vacuous    rms = 0.083985940611135734 and
//                  peak = 0.28325420618057251 are both NON-ZERO.
//   Re-checked     2026-12-09 (T5.6 run 11) on the tree with T5.69's scheduler
//                  and the drift on the 44.1 kHz time grid: clause (a) passes
//                  against this constant (bound 0.005), so it is not re-harvested.
// PROVENANCE (TENTH harvest - block-rate audit T9.56, rulings 2026-12-11 fix B
// and run24-T9.56-r1, case (2) of the task's pre-authorised ruling; supersedes
// the ninth above, kept for the record):
//   Why            ContinuousBody's excitation estimator moved to the 44.1 kHz
//                  window grid in physical time, its clause-5 gate reads a
//                  smoothed level, and a decrease is plant-limited while the
//                  body charges. A DELIBERATE change to what Fixture B renders:
//                  against the ninth constant, worst metric relative error
//                  0.0863 (bound 0.005): rms 0.083986 -> 0.089588 (+6.67 %),
//                  meanAbs 0.060556 -> 0.065739 (+8.56 %), totalVariation
//                  1146.86 -> 1245.87 (+8.63 %), peak 0.283254 -> 0.289744.
//   Whole move     the ruled 44.1 kHz sound change: the same recipe rendered at
//                  44.1 kHz moves by rms +6.39 %, meanAbs +9.07 %,
//                  totalVariation +9.05 % against the estimator without the
//                  change, and this 48 kHz render now matches the 44.1 kHz one
//                  (rms 0.05 %, meanAbs 0.14 %, totalVariation 0.19 %, peak
//                  0.46 %, all inside the unchanged 0.005 bound).
//   Harvested      INSIDE dsp_systems_tests by clause (a)'s own paste-ready
//                  printer, run twice on the same binary; the two printed
//                  literals are byte-identical (md5
//                  eb356878ad9487efb7ab5607d72fa838 over the printed block).
//   Machine        CodeBox, 13th Gen Intel(R) Core(TM) i9-13900HX, Windows 11 Pro
//   Toolchain      MSVC, Visual Studio 17 2022 generator, x64, preset
//                  windows-x64-release; enableFTZDAZ() via dsp_test_main.cpp
//   Non-vacuous    rms = 0.089588424807581696 and
//                  peak = 0.28974407911300659 are both NON-ZERO.
// PROVENANCE (ELEVENTH harvest - Seraphis audit T1.1, specs/seraphis-audit, 2027-01-02;
// supersedes the tenth above, kept for the record):
//   Why            HarmonicCloud measures inharmonicity against partial 1, so the
//                  fundamental stays at the played pitch. Vorago's default
//                  inharmonicity (0.015) had raised the whole cloud by 12.8 cents;
//                  it now sounds at the note and nearer to the body tuned to it. A
//                  DELIBERATE change to what Fixture B renders: against the tenth
//                  constant, worst metric relative error 0.0959 (bound 0.005): rms
//                  0.089588 -> 0.098181 (+9.6 %), meanAbs 0.065739 -> 0.071927
//                  (+9.4 %), totalVariation 1245.87 -> 1334.68 (+7.1 %), peak
//                  0.289744 -> 0.292398 (+0.9 %).
//   Harvested      INSIDE dsp_systems_tests by clause (a)'s own paste-ready
//                  printer, run twice on the same binary; the two printed
//                  literals are byte-identical.
//   Machine        Linux container, Intel Xeon 2.10 GHz
//   Toolchain      GCC 13.3.0, preset linux-release; enableFTZDAZ() via
//                  dsp_test_main.cpp. The FIRST harvest off Windows, at unchanged
//                  bounds; not yet re-checked with MSVC.
//   Non-vacuous    rms and peak are both NON-ZERO; checkpoint 0 is exactly 0
//                  (silent engine at sample 0), as before.
inline constexpr Krate::DSP::TestUtils::RenderFingerprint kBaseCommitVoragoFingerprint{
    .rms = 0.098181048648246019,
    .peak = 0.2923983633518219,
    .meanAbs = 0.071927446610728793,
    .totalVariation = 1334.6793499276064,
    .checkpoints = {
        0.00000000f, 2.15531031e-06f, -4.72119391e-05f, -0.000516832806f,
        -0.00220421562f, 0.00194107206f, 0.000197901230f, 0.0441532992f,
        -0.0222839247f, 0.0624698773f, -0.0414302982f, -0.120337479f,
        -0.0791965723f, -0.0918215141f, 0.212610453f, 0.0847472325f,
        0.135560244f, -0.0981320888f, -0.0123352511f, -0.0271757189f,
        -0.179689661f, -0.0726934895f, -0.133312076f, 0.175426483f,
        0.0596229918f, 0.0911699682f, 0.0208525155f, -0.126020655f,
        -0.0581979454f, -0.0883554369f, 0.177360728f, 0.0180531554f,}};

// -----------------------------------------------------------------------------
// 6.3 Fixture C - SC-011 (c)'s forward arm at the SHORT (filling-ring) pre-roll
// -----------------------------------------------------------------------------
//
// EXACT PROTOCOL: `applyVoragoGhost(engine)` with the default `GhostConfig`,
// then SC-011's ONE declared deviation - `setPitchSpread(0.0f)` and
// `setDriftRangeSemitones(0.0f)`, so `ratioMax == ratioMin == 2^(-12/12) = 0.5`
// exactly. Excitation `excitePinkPlusTone(inLeft, inRight, 1u)` over the whole
// 280 000-sample span. Rendered front to back in blocks of
// `kShortPreRollBlock` = 64, i.e. the 240 000-sample pre-roll AND the
// 40 000-sample measured span use the same 64-sample partition - a consumer
// that pre-rolls in a different block size is not reproducing this measurement.
// The reverse probability is absent at the base commit, so these are simply the
// forward values; SC-011 (c) re-renders the same fixture at probability 0.
//
// `triggerGrain()` does not exist at the base commit, so no trigger was fired
// here. A consuming case that fires one is NOT measuring against these figures.

/// Fixture C's pre-roll, in SAMPLES. Deliberately shorter than
/// `getCaptureCapacitySamples()` (1 048 576): this is the one fixture family
/// that renders the FILLING-ring regime, which is why it does not call
/// `preRollFullRing()`.
inline constexpr std::size_t kShortPreRollSamples = 240000u;

/// Fixture C's measured span, in samples (SC-011's `kRejectSpan`).
inline constexpr std::size_t kShortPreRollSpanSamples = 40000u;

/// Fixture C's block partition.
inline constexpr std::size_t kShortPreRollBlock = 64u;

// Counters after the full 280 000 samples of Fixture C.
inline constexpr std::uint64_t kBaseCommitShortPreRollBorn = 1u;
inline constexpr std::uint64_t kBaseCommitShortPreRollRetired = 0u;
inline constexpr std::uint64_t kBaseCommitShortPreRollRingCold = 1u;
inline constexpr std::uint64_t kBaseCommitShortPreRollPoolFull = 0u;
inline constexpr std::uint32_t kBaseCommitShortPreRollGrainRngState = 1385444124u;

}  // namespace VoragoGhostFix
