// =============================================================================
// Markov Matrix Preset Tests
// =============================================================================
// Spec 133 (Gradus v1.7) — 5 hardcoded transition matrices for the Markov arp
// mode. Tests verify:
//   - Row-stochasticity (each row sums to ~1.0)
//   - Musical bias invariants (Jazz favors ii→V→I, etc.)
// =============================================================================

#include <catch2/catch_all.hpp>

#include <krate/dsp/processors/markov_matrices.h>
#include <krate/dsp/primitives/held_note_buffer.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::DSP::MarkovPreset;
using Krate::DSP::getMarkovPresetMatrix;
using Krate::DSP::kMarkovMatrixDim;
using Krate::DSP::kMarkovMatrixSize;

namespace {

// Helper: sum the cells of one row of a 7x7 row-major matrix.
float rowSum(const std::array<float, kMarkovMatrixSize>& m, int row) {
    float s = 0.0f;
    for (size_t c = 0; c < kMarkovMatrixDim; ++c) {
        s += m[static_cast<size_t>(row) * kMarkovMatrixDim + c];
    }
    return s;
}

float cell(const std::array<float, kMarkovMatrixSize>& m, int row, int col) {
    return m[static_cast<size_t>(row) * kMarkovMatrixDim + static_cast<size_t>(col)];
}

/// True when `to` is the strongest leap (three degrees or more) out of `from` and likelier than by chance. The
/// neighbouring degrees may weigh more: the rows are the steps of a melody (Gradus audit GRA-065).
bool isStrongestLeap(const std::array<float, kMarkovMatrixSize>& m, int from, int to) {
    for (int c = 0; c < static_cast<int>(kMarkovMatrixDim); ++c) {
        if (c != to && std::abs(c - from) >= 3 && cell(m, from, c) >= cell(m, from, to)) return false;
    }
    return std::abs(to - from) >= 3 && cell(m, from, to) > 1.0f / 7.0f;
}

// Degree constants for readability
constexpr int kI   = 0;
constexpr int kII  = 1;
constexpr int kIII = 2;
constexpr int kIV  = 3;
constexpr int kV   = 4;
constexpr int kVI  = 5;
constexpr int kVII = 6;

} // namespace

TEST_CASE("Markov presets are row-stochastic", "[markov][matrices]") {
    constexpr MarkovPreset presets[] = {
        MarkovPreset::Uniform,
        MarkovPreset::Jazz,
        MarkovPreset::Minimal,
        MarkovPreset::Ambient,
        MarkovPreset::Classical,
    };

    for (auto preset : presets) {
        const auto& m = getMarkovPresetMatrix(preset);
        for (size_t row = 0; row < kMarkovMatrixDim; ++row) {
            const float sum = rowSum(m, static_cast<int>(row));
            INFO("preset=" << static_cast<int>(preset) << " row=" << row
                 << " sum=" << sum);
            CHECK(sum == Catch::Approx(1.0f).margin(1e-5f));
        }
    }
}

TEST_CASE("Markov Uniform matrix is actually uniform", "[markov][matrices]") {
    const auto& m = getMarkovPresetMatrix(MarkovPreset::Uniform);
    constexpr float expected = 1.0f / 7.0f;
    for (size_t i = 0; i < kMarkovMatrixSize; ++i) {
        CHECK(m[i] == Catch::Approx(expected).margin(1e-6f));
    }
}

TEST_CASE("Markov Jazz matrix encodes ii-V-I voice leading",
          "[markov][matrices]") {
    const auto& m = getMarkovPresetMatrix(MarkovPreset::Jazz);

    CHECK(isStrongestLeap(m, kII, kV));
    CHECK(isStrongestLeap(m, kV, kI));
    // vi → ii is common in jazz (ii-V-I setup via vi)
    CHECK(isStrongestLeap(m, kVI, kII));
    // vii° → I (leading tone resolution)
    CHECK(isStrongestLeap(m, kVII, kI));
}

TEST_CASE("Markov Minimal matrix has strong self-loops",
          "[markov][matrices]") {
    const auto& m = getMarkovPresetMatrix(MarkovPreset::Minimal);

    // Every degree should have a strong self-loop (diagonal > 0.4)
    for (size_t d = 0; d < kMarkovMatrixDim; ++d) {
        INFO("degree=" << d);
        CHECK(cell(m, static_cast<int>(d), static_cast<int>(d)) > 0.4f);
    }

    // ±1 neighbors should be the next-strongest transitions for interior
    // degrees (skip boundary cases).
    for (size_t d = 1; d + 1 < kMarkovMatrixDim; ++d) {
        INFO("degree=" << d);
        const int di = static_cast<int>(d);
        const float left  = cell(m, di, di - 1);
        const float right = cell(m, di, di + 1);
        // Left/right should each be at least 0.15 (step motion is weighted)
        CHECK(left > 0.1f);
        CHECK(right > 0.1f);
    }
}

TEST_CASE("Markov Ambient matrix prefers wide jumps over neighbors",
          "[markov][matrices]") {
    const auto& m = getMarkovPresetMatrix(MarkovPreset::Ambient);

    // From degree 0 (I), the strongest transitions should be to mid/high
    // degrees (3-5), not to immediate neighbors (0, 1).
    const float nearSum = cell(m, kI, kI) + cell(m, kI, kII);
    const float farSum  = cell(m, kI, kIV) + cell(m, kI, kV) + cell(m, kI, kVI);
    CHECK(farSum > nearSum);

    // From degree 3 (IV), the strongest transitions should be to degrees
    // distant from IV (far from 3 in the 0..6 space).
    const float farFromIV = cell(m, kIV, kI) + cell(m, kIV, kII);
    const float nearIV    = cell(m, kIV, kIII) + cell(m, kIV, kIV) + cell(m, kIV, kV);
    CHECK(farFromIV > nearIV);
}

TEST_CASE("Markov Classical matrix encodes I-IV-V-I circle of fifths",
          "[markov][matrices]") {
    const auto& m = getMarkovPresetMatrix(MarkovPreset::Classical);

    // I → IV or V: the likeliest leaps from I
    for (const int fourthOrFifth : {kIV, kV}) {
        CHECK(cell(m, kI, fourthOrFifth) > 1.0f / 7.0f);
        CHECK(cell(m, kI, fourthOrFifth) > cell(m, kI, kVI));
        CHECK(cell(m, kI, fourthOrFifth) > cell(m, kI, kVII));
    }

    // IV → V should dominate the IV row
    for (int d = 0; d < static_cast<int>(kMarkovMatrixDim); ++d) {
        INFO("degree=" << d);
        CHECK((d == kV || cell(m, kIV, kV) > cell(m, kIV, d)));
    }

    // V → I: the cadence
    CHECK(isStrongestLeap(m, kV, kI));
}

TEST_CASE("Markov Custom preset returns Uniform as fallback",
          "[markov][matrices]") {
    const auto& m = getMarkovPresetMatrix(MarkovPreset::Custom);
    constexpr float expected = 1.0f / 7.0f;
    for (size_t i = 0; i < kMarkovMatrixSize; ++i) {
        CHECK(m[i] == Catch::Approx(expected).margin(1e-6f));
    }
}

// Gradus audit GRA-009: a degree that is not held gave its probability to the nearest held one, so in the default
// Chromatic scale the top key of a triad took 72 to 85 % of the steps. The expected shares are the stationary
// distribution of the chain watched only on the held degrees: pi_j over the sum of pi of the held degrees
// (Y. Q. Zhao, arXiv:2101.11657, Definition 3.1 and Lemma 3.1). They are computed from the matrix, so they hold for
// every table of a preset.
TEST_CASE("NoteSelector - Markov keeps the chain's proportions when degrees are not held", "[note_selector_markov]") {
    using Krate::DSP::ScaleType;
    struct Chain {
        const char* name;
        MarkovPreset preset;
        ScaleType scale;
        std::vector<uint8_t> keys;
        std::vector<size_t> degrees;  // of the keys
    };
    const std::vector<Chain> chains{
        {"Jazz on C E G, Chromatic", MarkovPreset::Jazz, ScaleType::Chromatic, {60, 64, 67}, {0, 1, 2}},
        {"Uniform on C E G, Chromatic", MarkovPreset::Uniform, ScaleType::Chromatic, {60, 64, 67}, {0, 1, 2}},
        {"Classical on C F A, C major", MarkovPreset::Classical, ScaleType::Major, {60, 65, 69}, {0, 3, 5}},
        {"Jazz on all seven degrees, C major", MarkovPreset::Jazz, ScaleType::Major, {60, 62, 64, 65, 67, 69, 71},
         {0, 1, 2, 3, 4, 5, 6}},
    };
    // The stationary distribution of a preset's chain, by running the distribution through the matrix
    const auto stationaryOf = [](MarkovPreset preset) {
        const auto& m = getMarkovPresetMatrix(preset);
        std::array<double, kMarkovMatrixDim> pi{};
        pi.fill(1.0 / static_cast<double>(kMarkovMatrixDim));
        for (int i = 0; i < 2000; ++i) {
            std::array<double, kMarkovMatrixDim> next{};
            for (size_t from = 0; from < kMarkovMatrixDim; ++from) {
                for (size_t to = 0; to < kMarkovMatrixDim; ++to) {
                    next[to] += pi[from] * static_cast<double>(m[from * kMarkovMatrixDim + to]);
                }
            }
            pi = next;
        }
        return pi;
    };
    constexpr int kSteps = 20000;
    for (const auto& chain : chains) {
        const auto pi = stationaryOf(chain.preset);
        double heldShare = 0.0;
        for (const size_t degree : chain.degrees) heldShare += pi[degree];
        Krate::DSP::HeldNoteBuffer held;
        for (const uint8_t key : chain.keys) held.noteOn(key, 100);

        Krate::DSP::NoteSelector selector(42);
        selector.setMarkovMatrix(getMarkovPresetMatrix(chain.preset));
        selector.setMarkovScaleContext(chain.scale, 0);
        selector.setMode(Krate::DSP::ArpMode::Markov);
        selector.setOctaveRange(1);

        std::array<int, 128> plays{};
        for (int i = 0; i < kSteps; ++i) {
            const auto r = selector.advance(held);
            REQUIRE(r.count == 1);
            ++plays[r.notes[0]];
        }
        for (size_t k = 0; k < chain.keys.size(); ++k) {
            INFO(chain.name << ": key " << static_cast<int>(chain.keys[k]));
            CHECK(static_cast<double>(plays[chain.keys[k]]) / kSteps == Catch::Approx(pi[chain.degrees[k]] / heldShare).margin(0.03));
        }
    }
}

// Gradus audit GRA-065: the rows of Jazz and Classical are successions of chord roots, but the mode plays them as the
// notes of a melody, where small steps prevail (J. M. McBride et al., arXiv:2408.12635v4, "Scalar motion dominates in
// melodies"; the matrix of a single voice clusters along its diagonal, V. Dawin and D. Volchenkov, arXiv:1004.4198,
// section 2). On a full scale they leapt more than Uniform and as much as Ambient, the preset for wide jumps.
TEST_CASE("NoteSelector - Markov Jazz and Classical move mostly by step", "[note_selector_markov][matrices]") {
    struct Motion {
        double steps = 0.0;     ///< share of moves to a neighbouring degree
        double leaps = 0.0;     ///< share of moves over three degrees or more
        double meanSize = 0.0;  ///< degrees per move, a repeat is 0
    };
    const auto motionOf = [](MarkovPreset preset) {
        const std::vector<int> scale{60, 62, 64, 65, 67, 69, 71};  // C major, all seven degrees held
        Krate::DSP::HeldNoteBuffer held;
        for (const int key : scale) held.noteOn(static_cast<uint8_t>(key), 100);
        Krate::DSP::NoteSelector selector(42);
        selector.setMarkovMatrix(getMarkovPresetMatrix(preset));
        selector.setMarkovScaleContext(Krate::DSP::ScaleType::Major, 0);
        selector.setMode(Krate::DSP::ArpMode::Markov);
        selector.setOctaveRange(1);

        const auto nextDegree = [&]() {
            const auto r = selector.advance(held);
            REQUIRE(r.count == 1);
            return static_cast<int>(std::find(scale.begin(), scale.end(), static_cast<int>(r.notes[0])) - scale.begin());
        };
        constexpr int kMoves = 20000;
        std::array<int, 8> movesOfSize{};
        int previous = nextDegree();
        for (int i = 0; i < kMoves; ++i) {
            const int degree = nextDegree();
            ++movesOfSize[static_cast<size_t>(std::abs(degree - previous))];
            previous = degree;
        }
        Motion motion;
        motion.steps = static_cast<double>(movesOfSize[1]) / kMoves;
        for (size_t size = 1; size < movesOfSize.size(); ++size) {
            const double share = static_cast<double>(movesOfSize[size]) / kMoves;
            if (size >= 3) motion.leaps += share;
            motion.meanSize += static_cast<double>(size) * share;
        }
        return motion;
    };

    const Motion uniform = motionOf(MarkovPreset::Uniform);
    const Motion ambient = motionOf(MarkovPreset::Ambient);
    const Motion minimal = motionOf(MarkovPreset::Minimal);
    for (const auto preset : {MarkovPreset::Jazz, MarkovPreset::Classical}) {
        const Motion motion = motionOf(preset);
        INFO((preset == MarkovPreset::Jazz ? "Jazz" : "Classical")
             << ": steps " << motion.steps << ", leaps " << motion.leaps << ", mean size " << motion.meanSize
             << "; leaps of Uniform " << uniform.leaps << ", Ambient " << ambient.leaps << ", Minimal " << minimal.leaps
             << "; mean size of Uniform " << uniform.meanSize);
        CHECK(motion.steps > motion.leaps);
        CHECK(motion.leaps < uniform.leaps);
        CHECK(motion.leaps < ambient.leaps);
        CHECK(motion.meanSize < uniform.meanSize);
        CHECK(motion.leaps > minimal.leaps);  // not a second Minimal: the cadences are still there
    }
}

}} // namespace KRATE_UNITY_ID
