// ==============================================================================
// Layer 1: DSP Primitives
// held_note_buffer.h - Arpeggiator note tracking and selection
// ==============================================================================
// Constitution Principle II: Real-Time Audio Thread Safety
// - No allocation, no locks, no exceptions, no I/O
//
// Constitution Principle III: Modern C++ Standards
// - constexpr where possible, std::array over C-style arrays
//
// Constitution Principle IX: Layered DSP Architecture
// - Layer 1: Only depends on Layer 0 (Xorshift32 from core/random.h)
// ==============================================================================

#pragma once

#include <krate/dsp/core/random.h>
#include <krate/dsp/core/scale_harmonizer.h>
#include <krate/dsp/core/audio_constants.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace Krate::DSP {

// =============================================================================
// Data Types
// =============================================================================

/// @brief A single held MIDI note with insertion-order tracking.
struct HeldNote {
    uint8_t note{0};          ///< MIDI note number (0-127)
    uint8_t velocity{0};      ///< MIDI velocity (1-127; 0 never stored)
    uint16_t insertOrder{0};  ///< Monotonically increasing counter for chronological ordering
};

/// @brief Arpeggiator pattern mode.
enum class ArpMode : uint8_t {
    Up = 0,       ///< Ascending pitch order, wrap at top
    Down,         ///< Descending pitch order, wrap at bottom
    UpDown,       ///< Ascending then descending, no endpoint repeat
    DownUp,       ///< Descending then ascending, no endpoint repeat
    Converge,     ///< Outside edges inward: lowest, highest, 2nd-lowest, ...
    Diverge,      ///< Center outward: center note(s), then expanding
    Random,       ///< Uniform random selection
    Walk,         ///< Random +/-1 step, clamped to bounds
    AsPlayed,     ///< Insertion order (chronological)
    Chord,        ///< All notes simultaneously
    Gravity,      ///< Nearest-neighbor: next note = closest held note not yet played in this pass
    Markov        ///< Transition probability matrix over scale degrees (7x7 diatonic)
};

/// @brief Size of the Markov transition matrix (7x7 = 49 cells).
inline constexpr size_t kMarkovMatrixDim = 7;
inline constexpr size_t kMarkovMatrixSize = kMarkovMatrixDim * kMarkovMatrixDim;

/// @brief Octave expansion ordering mode.
enum class OctaveMode : uint8_t {
    Sequential = 0,  ///< Complete pattern at each octave before advancing
    Interleaved      ///< Each note at all octave transpositions before next note
};

/// @brief Result of NoteSelector::advance(). Fixed-capacity, no heap allocation.
// SC-003: zero heap allocation -- no dynamic containers used
struct ArpNoteResult {
    std::array<uint8_t, 32> notes{};       ///< MIDI note numbers (with octave offset applied)
    std::array<uint8_t, 32> velocities{};  ///< Corresponding velocities
    size_t count{0};                        ///< Number of valid entries (0 = empty, 1 = single, N = chord)
};

// =============================================================================
// HeldNoteBuffer
// =============================================================================

/// @brief Fixed-capacity (32) buffer tracking currently held MIDI notes.
///
/// Provides two views: pitch-sorted (ascending) for directional arp modes,
/// and insertion-ordered (chronological) for AsPlayed mode.
///
/// @par Real-Time Safety
/// All operations are noexcept and use zero heap allocation.
/// Designed for single-threaded (audio thread) access.
// SC-003: zero heap allocation -- no dynamic containers used
class HeldNoteBuffer {
public:
    static constexpr size_t kMaxNotes = 32;

    /// @brief Add or update a note in the buffer.
    /// If the note already exists, updates velocity without adding a duplicate.
    /// If the buffer is full and the note is new, silently ignores the request.
    /// @param note MIDI note number (0-127)
    /// @param velocity MIDI velocity (1-127)
    void noteOn(uint8_t note, uint8_t velocity) noexcept {
        // Check for duplicate -- linear scan entries_[0..size_-1]
        for (size_t i = 0; i < size_; ++i) {
            if (entries_[i].note == note) {
                // Update velocity in both arrays
                entries_[i].velocity = velocity;
                // Find in pitchSorted_ and update there too
                for (size_t j = 0; j < size_; ++j) {
                    if (pitchSorted_[j].note == note) {
                        pitchSorted_[j].velocity = velocity;
                        break;
                    }
                }
                return;
            }
        }

        // Not found -- add new note if capacity available
        if (size_ >= kMaxNotes) {
            return;  // Silently ignore if full
        }

        HeldNote newNote{.note = note, .velocity = velocity, .insertOrder = nextInsertOrder_};
        ++nextInsertOrder_;

        // Append to entries_ (insertion order)
        entries_[size_] = newNote;

        // Insertion-sort into pitchSorted_ (ascending by note)
        size_t insertPos = size_;
        for (size_t i = 0; i < size_; ++i) {
            if (pitchSorted_[i].note > note) {
                insertPos = i;
                break;
            }
        }
        // Shift elements right to make room
        for (size_t i = size_; i > insertPos; --i) {
            pitchSorted_[i] = pitchSorted_[i - 1];
        }
        pitchSorted_[insertPos] = newNote;

        ++size_;
    }

    /// @brief Remove a note from the buffer.
    /// If the note is not found, silently ignores the request.
    /// @param note MIDI note number (0-127)
    void noteOff(uint8_t note) noexcept {
        // Linear scan entries_ to find pitch
        size_t entryIdx = size_;  // sentinel: not found
        for (size_t i = 0; i < size_; ++i) {
            if (entries_[i].note == note) {
                entryIdx = i;
                break;
            }
        }

        if (entryIdx == size_) {
            return;  // Not found -- silently ignore
        }

        // Shift-left to remove from entries_
        for (size_t i = entryIdx; i + 1 < size_; ++i) {
            entries_[i] = entries_[i + 1];
        }

        // Find and remove from pitchSorted_
        size_t pitchIdx = 0;
        for (size_t i = 0; i < size_; ++i) {
            if (pitchSorted_[i].note == note) {
                pitchIdx = i;
                break;
            }
        }
        for (size_t i = pitchIdx; i + 1 < size_; ++i) {
            pitchSorted_[i] = pitchSorted_[i + 1];
        }

        --size_;
    }

    /// @brief Remove all notes and reset the insertion order counter.
    void clear() noexcept {
        size_ = 0;
        nextInsertOrder_ = 0;
    }

    /// @brief Get the number of currently held notes.
    [[nodiscard]] size_t size() const noexcept {
        return size_;
    }

    /// @brief Check if the buffer is empty.
    [[nodiscard]] bool empty() const noexcept {
        return size_ == 0;
    }

    /// @brief Get notes sorted by pitch (ascending MIDI note number).
    /// @return Span of held notes in pitch-ascending order
    [[nodiscard]] std::span<const HeldNote> byPitch() const noexcept {
        return {pitchSorted_.data(), size_};
    }

    /// @brief Get notes in insertion order (chronological noteOn order).
    /// @return Span of held notes in the order they were added
    [[nodiscard]] std::span<const HeldNote> byInsertOrder() const noexcept {
        return {entries_.data(), size_};
    }

private:
    std::array<HeldNote, kMaxNotes> entries_{};       ///< Notes in insertion order
    std::array<HeldNote, kMaxNotes> pitchSorted_{};   ///< Notes sorted by pitch (ascending)
    size_t size_{0};
    uint16_t nextInsertOrder_{0};
};

// =============================================================================
// NoteSelector
// =============================================================================

/// @brief Stateful traversal engine for arpeggiator note selection.
///
/// Receives a `const HeldNoteBuffer&` on each advance() call and produces
/// the next note(s) to play according to the active ArpMode, octave range,
/// and OctaveMode. Holds NO reference to any buffer internally.
///
/// @par Real-Time Safety
/// All operations are noexcept and use zero heap allocation.
// SC-003: zero heap allocation -- no dynamic containers used
class NoteSelector {
public:
    /// @brief Construct with optional PRNG seed (for deterministic testing).
    explicit NoteSelector(uint32_t seed = 1) noexcept
        : rng_(seed) {}

    /// @brief Set the arp pattern mode. Calls reset() internally.
    void setMode(ArpMode mode) noexcept {
        mode_ = mode;
        reset();
    }

    /// @brief Set the octave range (1-4). 1 = no transposition.
    /// An octave the new range no longer has ends at once: the pattern goes on at its position, in the first octave.
    void setOctaveRange(int octaves) noexcept {
        octaveRange_ = std::clamp(octaves, 1, 4);
        if (octaveOffset_ >= octaveRange_) {
            octaveOffset_ = 0;
        }
    }

    /// @brief Set the octave ordering mode (Sequential or Interleaved).
    void setOctaveMode(OctaveMode mode) noexcept {
        octaveMode_ = mode;
    }

    /// @brief Set the 7x7 Markov transition matrix (row-major).
    /// Rows need not sum to 1.0 — the sampler normalizes on the fly.
    /// Only consulted when mode is ArpMode::Markov.
    void setMarkovMatrix(const std::array<float, kMarkovMatrixSize>& matrix) noexcept {
        markovMatrix_ = matrix;
    }

    /// @brief Set scale context for Markov mode's held-note-to-degree mapping.
    /// Chromatic scale falls back to held-note-index indexing.
    void setMarkovScaleContext(ScaleType scale, int rootNote) noexcept {
        markovScale_ = scale;
        markovRoot_ = rootNote;
    }

    /// @brief Advance to the next note(s) in the pattern.
    [[nodiscard]] ArpNoteResult advance(const HeldNoteBuffer& held) noexcept {
        if (held.empty()) {
            return {};
        }

        ArpNoteResult result;
        const auto pitched = held.byPitch();
        const auto size = pitched.size();

        switch (mode_) {
            case ArpMode::Up: {
                advanceUp(pitched, size, result);
                break;
            }
            case ArpMode::Down: {
                advanceDown(pitched, size, result);
                break;
            }
            case ArpMode::UpDown: {
                advanceUpDown(pitched, size, result);
                break;
            }
            case ArpMode::DownUp: {
                advanceDownUp(pitched, size, result);
                break;
            }
            case ArpMode::Converge: {
                advanceConverge(pitched, size, result);
                break;
            }
            case ArpMode::Diverge: {
                advanceDiverge(pitched, size, result);
                break;
            }
            case ArpMode::Random: {
                advanceRandom(pitched, size, result);
                break;
            }
            case ArpMode::Walk: {
                advanceWalk(pitched, size, result);
                break;
            }
            case ArpMode::AsPlayed: {
                advanceAsPlayed(held, size, result);
                break;
            }
            case ArpMode::Chord: {
                // FR-020: Return all held notes simultaneously, no octave transposition
                const auto pitchView = held.byPitch();
                result.count = size;
                for (size_t i = 0; i < size; ++i) {
                    result.notes[i] = pitchView[i].note;
                    result.velocities[i] = pitchView[i].velocity;
                }
                break;
            }
            case ArpMode::Gravity: {
                advanceGravity(pitched, size, result);
                break;
            }
            case ArpMode::Markov: {
                advanceMarkov(pitched, size, result);
                break;
            }
        }

        return result;
    }

    /// @brief Reset to the beginning of the current pattern.
    void reset() noexcept {
        noteIndex_ = 0;
        pingPongPos_ = 0;
        octaveOffset_ = 0;
        walkIndex_ = 0;
        convergeStep_ = 0;
        direction_ = 1;
        lastPickedNote_ = -1;
        lastGravityNote_ = -1;
        gravityVisited_.fill(false);
        lastMarkovDegree_ = -1;
    }

    /// @brief Restart the random sequence (Random / Walk / Markov) from `seed`. reset() keeps it running.
    void reseed(uint32_t seed) noexcept { rng_.seed(seed); }

private:
    /// @brief Apply octave transposition with MIDI clamping (FR-028).
    static uint8_t applyOctave(uint8_t baseNote, int octaveOffset) noexcept {
        return static_cast<uint8_t>(std::clamp(static_cast<int>(baseNote) + octaveOffset * 12, 0, 127));
    }

    /// @brief Advance octave state for Sequential mode after pattern index wraps.
    /// For ascending modes: octaveOffset_ goes 0, 1, ..., octaveRange_-1, 0, ...
    void advanceOctaveSequentialAscending() noexcept {
        ++octaveOffset_;
        if (octaveOffset_ >= octaveRange_) {
            octaveOffset_ = 0;
        }
    }

    /// @brief Up mode: ascending pitch order with octave support.
    void advanceUp(std::span<const HeldNote> pitched, size_t size,
                   ArpNoteResult& result) noexcept {
        noteIndex_ = std::min(noteIndex_, size - 1);
        if (octaveMode_ == OctaveMode::Sequential) {
            result.notes[0] = applyOctave(pitched[noteIndex_].note, octaveOffset_);
            result.velocities[0] = pitched[noteIndex_].velocity;
            result.count = 1;
            noteIndex_ = (noteIndex_ + 1) % size;
            if (noteIndex_ == 0) {
                advanceOctaveSequentialAscending();
            }
        } else {
            // Interleaved: each note at all octaves before next
            result.notes[0] = applyOctave(pitched[noteIndex_].note, octaveOffset_);
            result.velocities[0] = pitched[noteIndex_].velocity;
            result.count = 1;
            ++octaveOffset_;
            if (octaveOffset_ >= octaveRange_) {
                octaveOffset_ = 0;
                noteIndex_ = (noteIndex_ + 1) % size;
            }
        }
    }

    /// @brief Down mode: descending pitch order with octave support.
    /// Down mode reverses the octave order: starts at the highest octave and descends.
    /// octaveOffset_ still counts 0, 1, 2, ... but the effective offset is reversed.
    void advanceDown(std::span<const HeldNote> pitched, size_t size,
                     ArpNoteResult& result) noexcept {
        noteIndex_ = std::min(noteIndex_, size - 1);
        size_t downIdx = size - 1 - noteIndex_;
        // Reverse octave: offset 0 maps to octaveRange_-1, offset 1 maps to octaveRange_-2, etc.
        int effectiveOctave = (octaveRange_ - 1) - octaveOffset_;
        if (octaveMode_ == OctaveMode::Sequential) {
            result.notes[0] = applyOctave(pitched[downIdx].note, effectiveOctave);
            result.velocities[0] = pitched[downIdx].velocity;
            result.count = 1;
            noteIndex_ = (noteIndex_ + 1) % size;
            if (noteIndex_ == 0) {
                advanceOctaveSequentialAscending();
            }
        } else {
            // Interleaved: each note at all octaves (descending) before next
            result.notes[0] = applyOctave(pitched[downIdx].note, effectiveOctave);
            result.velocities[0] = pitched[downIdx].velocity;
            result.count = 1;
            ++octaveOffset_;
            if (octaveOffset_ >= octaveRange_) {
                octaveOffset_ = 0;
                noteIndex_ = (noteIndex_ + 1) % size;
            }
        }
    }

    /// @brief UpDown mode: ping-pong ascending/descending with octave support.
    void advanceUpDown(std::span<const HeldNote> pitched, size_t size,
                       ArpNoteResult& result) noexcept {
        if (size == 1) {
            result.notes[0] = applyOctave(pitched[0].note, octaveOffset_);
            result.velocities[0] = pitched[0].velocity;
            result.count = 1;
            // For single note with octaves, advance octave each call
            if (octaveRange_ > 1) {
                advanceOctaveSequentialAscending();
            }
            return;
        }
        size_t cycleLen = 2 * (size - 1);
        size_t pos = pingPongPos_ % cycleLen;
        size_t idx = (pos < size) ? pos : (2 * (size - 1) - pos);
        if (octaveMode_ == OctaveMode::Sequential) {
            result.notes[0] = applyOctave(pitched[idx].note, octaveOffset_);
            result.velocities[0] = pitched[idx].velocity;
            result.count = 1;
            pingPongPos_ = (pingPongPos_ + 1) % cycleLen;
            if (pingPongPos_ == 0) {
                advanceOctaveSequentialAscending();
            }
        } else {
            result.notes[0] = applyOctave(pitched[idx].note, octaveOffset_);
            result.velocities[0] = pitched[idx].velocity;
            result.count = 1;
            ++octaveOffset_;
            if (octaveOffset_ >= octaveRange_) {
                octaveOffset_ = 0;
                pingPongPos_ = (pingPongPos_ + 1) % cycleLen;
            }
        }
    }

    /// @brief DownUp mode: ping-pong descending/ascending with octave support.
    void advanceDownUp(std::span<const HeldNote> pitched, size_t size,
                       ArpNoteResult& result) noexcept {
        if (size == 1) {
            result.notes[0] = applyOctave(pitched[0].note, octaveOffset_);
            result.velocities[0] = pitched[0].velocity;
            result.count = 1;
            if (octaveRange_ > 1) {
                advanceOctaveSequentialAscending();
            }
            return;
        }
        size_t cycleLen = 2 * (size - 1);
        size_t pos = (pingPongPos_ + (size - 1)) % cycleLen;
        size_t idx = (pos < size) ? pos : (2 * (size - 1) - pos);
        if (octaveMode_ == OctaveMode::Sequential) {
            result.notes[0] = applyOctave(pitched[idx].note, octaveOffset_);
            result.velocities[0] = pitched[idx].velocity;
            result.count = 1;
            pingPongPos_ = (pingPongPos_ + 1) % cycleLen;
            if (pingPongPos_ == 0) {
                advanceOctaveSequentialAscending();
            }
        } else {
            result.notes[0] = applyOctave(pitched[idx].note, octaveOffset_);
            result.velocities[0] = pitched[idx].velocity;
            result.count = 1;
            ++octaveOffset_;
            if (octaveOffset_ >= octaveRange_) {
                octaveOffset_ = 0;
                pingPongPos_ = (pingPongPos_ + 1) % cycleLen;
            }
        }
    }

    /// @brief Converge mode: outside-in pattern with octave support.
    void advanceConverge(std::span<const HeldNote> pitched, size_t size,
                         ArpNoteResult& result) noexcept {
        size_t step = convergeStep_ % size;
        size_t idx;
        if (step % 2 == 0) {
            idx = step / 2;              // From bottom
        } else {
            idx = size - 1 - (step / 2); // From top
        }
        if (octaveMode_ == OctaveMode::Sequential) {
            result.notes[0] = applyOctave(pitched[idx].note, octaveOffset_);
            result.velocities[0] = pitched[idx].velocity;
            result.count = 1;
            convergeStep_ = (convergeStep_ + 1) % size;
            if (convergeStep_ == 0) {
                advanceOctaveSequentialAscending();
            }
        } else {
            result.notes[0] = applyOctave(pitched[idx].note, octaveOffset_);
            result.velocities[0] = pitched[idx].velocity;
            result.count = 1;
            ++octaveOffset_;
            if (octaveOffset_ >= octaveRange_) {
                octaveOffset_ = 0;
                convergeStep_ = (convergeStep_ + 1) % size;
            }
        }
    }

    /// @brief Diverge mode: center-out pattern with octave support.
    void advanceDiverge(std::span<const HeldNote> pitched, size_t size,
                        ArpNoteResult& result) noexcept {
        size_t step = convergeStep_ % size;
        size_t idx;
        if (size % 2 == 0) {
            size_t half = size / 2;
            if (step % 2 == 0) {
                idx = half - 1 - step / 2;
            } else {
                idx = half + (step - 1) / 2;
            }
        } else {
            size_t center = size / 2;
            if (step == 0) {
                idx = center;
            } else if (step % 2 == 1) {
                idx = center - (step + 1) / 2;
            } else {
                idx = center + step / 2;
            }
        }
        if (octaveMode_ == OctaveMode::Sequential) {
            result.notes[0] = applyOctave(pitched[idx].note, octaveOffset_);
            result.velocities[0] = pitched[idx].velocity;
            result.count = 1;
            convergeStep_ = (convergeStep_ + 1) % size;
            if (convergeStep_ == 0) {
                advanceOctaveSequentialAscending();
            }
        } else {
            result.notes[0] = applyOctave(pitched[idx].note, octaveOffset_);
            result.velocities[0] = pitched[idx].velocity;
            result.count = 1;
            ++octaveOffset_;
            if (octaveOffset_ >= octaveRange_) {
                octaveOffset_ = 0;
                convergeStep_ = (convergeStep_ + 1) % size;
            }
        }
    }

    /// @brief Play a note that Random, Walk, Gravity or Markov chose, in the current octave.
    void playPick(const HeldNote& pick, ArpNoteResult& result) noexcept {
        result.notes[0] = applyOctave(pick.note, octaveOffset_);
        result.velocities[0] = pick.velocity;
        result.count = 1;
        lastPickedNote_ = static_cast<int>(pick.note);
    }

    /// @brief Interleaved in Random, Walk, Gravity and Markov: the last pick again in its next octave (FR-023).
    /// @return false when a new note is due: every octave was played, or the key was released
    bool repeatPickInNextOctave(std::span<const HeldNote> pitched, ArpNoteResult& result) noexcept {
        if (octaveMode_ != OctaveMode::Interleaved || octaveOffset_ == 0) return false;
        for (const HeldNote& held : pitched) {
            if (static_cast<int>(held.note) != lastPickedNote_) continue;
            playPick(held, result);
            advanceOctaveSequentialAscending();
            return true;
        }
        octaveOffset_ = 0;
        return false;
    }

    /// @brief Random mode: uniform random selection with octave support.
    void advanceRandom(std::span<const HeldNote> pitched, size_t size,
                       ArpNoteResult& result) noexcept {
        if (repeatPickInNextOctave(pitched, result)) return;
        playPick(pitched[rng_.next() % size], result);
        // Random doesn't have a pattern cycle, advance octave per call
        advanceOctaveSequentialAscending();
    }

    /// @brief Walk mode: random +/-1 step, clamped at both ends. In Sequential
    /// the walk runs over the held notes of every octave in turn (octaveOffset_
    /// is the octave it is in); in Interleaved over the held notes alone.
    void advanceWalk(std::span<const HeldNote> pitched, size_t size,
                     ArpNoteResult& result) noexcept {
        if (repeatPickInNextOctave(pitched, result)) return;
        const bool sequential = octaveMode_ == OctaveMode::Sequential;
        walkIndex_ = std::min(walkIndex_, size - 1);
        if ((rng_.next() & 1) != 0) {
            if (walkIndex_ < size - 1) {
                ++walkIndex_;
            } else if (sequential && octaveOffset_ < octaveRange_ - 1) {
                walkIndex_ = 0;
                ++octaveOffset_;
            }
        } else if (walkIndex_ > 0) {
            --walkIndex_;
        } else if (sequential && octaveOffset_ > 0) {
            walkIndex_ = size - 1;
            --octaveOffset_;
        }
        playPick(pitched[walkIndex_], result);
        if (!sequential) advanceOctaveSequentialAscending();
    }

    /// @brief Gravity mode: pick the held note closest in pitch to the last
    /// played note among those not yet played in this pass (the lower one on a
    /// tie), so a pass visits every held note. On the first advance (no last
    /// note), picks the lowest held note. Creates smooth stepwise motion
    /// through chords.
    void advanceGravity(std::span<const HeldNote> pitched, size_t size,
                         ArpNoteResult& result) noexcept {
        if (repeatPickInNextOctave(pitched, result)) return;

        // size when every held note was played in this pass
        const auto nearestUnvisited = [this, pitched, size]() noexcept {
            size_t nearest = size;
            int bestDistance = 256;
            for (size_t i = 0; i < size; ++i) {
                const int note = static_cast<int>(pitched[i].note);
                if (note == lastGravityNote_ || gravityVisited(pitched[i].note)) continue;
                const int d = std::abs(note - lastGravityNote_);
                if (d < bestDistance) {
                    bestDistance = d;
                    nearest = i;
                }
            }
            return nearest;
        };

        size_t pickIdx = 0;  // first advance: start from lowest held note
        if (lastGravityNote_ >= 0) {
            pickIdx = nearestUnvisited();
            if (pickIdx == size) {
                // The pass is complete: the next one starts from the last note
                gravityVisited_.fill(false);
                gravityVisited(static_cast<uint8_t>(lastGravityNote_)) = true;
                pickIdx = nearestUnvisited();
            }
            if (pickIdx == size) pickIdx = 0;  // the only held note repeats
        }
        gravityVisited(pitched[pickIdx].note) = true;

        playPick(pitched[pickIdx], result);
        lastGravityNote_ = static_cast<int>(pitched[pickIdx].note);
        advanceOctaveSequentialAscending();
    }

    /// @brief The Gravity mark of a note (a host may send a pitch above 127).
    [[nodiscard]] bool& gravityVisited(uint8_t note) noexcept {
        return gravityVisited_[note & 0x7Fu];
    }

    /// @brief Markov mode: walk the 7x7 transition matrix over the scale
    /// degrees and emit a held note of the degree it reaches.
    ///
    /// The chain runs on silently through degrees that no held note has, so the
    /// held notes keep the proportions they have in the full chain (a censored
    /// Markov chain: Y. Q. Zhao, arXiv:2101.11657, Lemma 3.1). In Chromatic the
    /// held notes take the degrees in pitch order, from the eighth on again from
    /// the first. Notes that share a degree are drawn with equal chance.
    /// In Sequential the octave changes only where the chain, silent degrees
    /// included, passes from vii to I or back (advanceMarkovOctave).
    void advanceMarkov(std::span<const HeldNote> pitched, size_t size,
                       ArpNoteResult& result) noexcept {
        if (size == 0) {
            return;
        }
        if (repeatPickInNextOctave(pitched, result)) return;
        const bool sequential = octaveMode_ == OctaveMode::Sequential;
        if (size == 1 && (!sequential || octaveRange_ == 1)) {
            // Nothing to choose: one key, and no octave that depends on the chain
            playPick(pitched[0], result);
            advanceOctaveSequentialAscending();
            return;
        }

        // Every held note has a degree (modulo the matrix dimension: the
        // diminished scales have eight).
        const auto degreeOf = [this, pitched](size_t i) noexcept {
            if (markovScale_ == ScaleType::Chromatic) {
                return i % kMarkovMatrixDim;
            }
            const int degree = ScaleHarmonizer::noteToScaleDegree(
                markovScale_, markovRoot_, static_cast<int>(pitched[i].note));
            return static_cast<size_t>(degree) % kMarkovMatrixDim;
        };
        std::array<size_t, kMarkovMatrixDim> heldCount{};  // held notes per degree
        for (size_t i = 0; i < size; ++i) {
            ++heldCount[degreeOf(i)];
        }

        // Determine the current row (from lastMarkovDegree_). If no prior
        // state, pick the lowest available degree as the starting row.
        int currentDegree = lastMarkovDegree_;
        if (currentDegree < 0 ||
            std::cmp_greater_equal(currentDegree, kMarkovMatrixDim)) {
            currentDegree = 0;
            for (int d = 0; std::cmp_less(d, kMarkovMatrixDim); ++d) {
                if (heldCount[static_cast<size_t>(d)] > 0) {
                    currentDegree = d;
                    break;
                }
            }
        }

        // Run the chain to the next degree that is held. With all seven degrees
        // held this draws one number.
        int nextDegree = currentDegree;
        for (int draw = 0; draw < kMaxMarkovDraws; ++draw) {
            const int from = nextDegree;
            nextDegree = sampleMarkovRow(from);
            if (sequential) advanceMarkovOctave(from, nextDegree);
            if (heldCount[static_cast<size_t>(nextDegree)] > 0) break;
        }

        // A matrix whose chain is caught in degrees that are not held: take the
        // nearest held degree (prefer lower on ties).
        if (heldCount[static_cast<size_t>(nextDegree)] == 0) {
            const int targetDegree = nextDegree;
            int bestDistance = static_cast<int>(kMarkovMatrixDim) + 1;
            for (int d = 0; std::cmp_less(d, kMarkovMatrixDim); ++d) {
                if (heldCount[static_cast<size_t>(d)] == 0) continue;
                const int dist = std::abs(d - targetDegree);
                if (dist < bestDistance) {
                    bestDistance = dist;
                    nextDegree = d;
                }
            }
        }

        // One of the held notes of that degree; a single one draws no number.
        const auto degree = static_cast<size_t>(nextDegree);
        size_t skip = heldCount[degree] > 1 ? rng_.next() % heldCount[degree] : 0;
        size_t pickIdx = 0;
        for (size_t i = 0; i < size; ++i) {
            if (degreeOf(i) != degree) continue;
            pickIdx = i;
            if (skip == 0) break;
            --skip;
        }

        playPick(pitched[pickIdx], result);
        lastMarkovDegree_ = nextDegree;
        if (!sequential) advanceOctaveSequentialAscending();
    }

    /// @brief Draw the degree that follows `degree` from its matrix row.
    /// Normalizes on the fly (row sum may not equal 1.0 after user edits).
    [[nodiscard]] int sampleMarkovRow(int degree) noexcept {
        const size_t rowStart = static_cast<size_t>(degree) * kMarkovMatrixDim;
        float rowSum = 0.0f;
        for (size_t i = 0; i < kMarkovMatrixDim; ++i) {
            rowSum += markovMatrix_[rowStart + i];
        }
        if (rowSum > kSilenceThreshold) {
            // 24-bit-mantissa uniform in [0, 1)
            const float r = (rng_.next() & 0x00FFFFFFu) / 16777216.0f;
            const float target = r * rowSum;
            float cumulative = 0.0f;
            for (size_t i = 0; i < kMarkovMatrixDim; ++i) {
                cumulative += markovMatrix_[rowStart + i];
                if (cumulative >= target) {
                    return static_cast<int>(i);
                }
            }
            return degree;
        }
        // Degenerate row (all zero) — fall back to uniform random degree
        return static_cast<int>(rng_.next() % kMarkovMatrixDim);
    }

    /// @brief Markov in Sequential: one octave up when the chain passes from the
    /// top degree to the bottom one, one down the other way round. Past the last
    /// octave it goes on in the first and the reverse, so every octave gets the
    /// same share whatever the matrix: most of them pass vii to I far more often
    /// than back, and would stay in the top octave if the range stopped there.
    void advanceMarkovOctave(int from, int to) noexcept {
        constexpr int kTopDegree = static_cast<int>(kMarkovMatrixDim) - 1;
        if (from == kTopDegree && to == 0) {
            octaveOffset_ = (octaveOffset_ + 1) % octaveRange_;
        } else if (from == 0 && to == kTopDegree) {
            octaveOffset_ = (octaveOffset_ + octaveRange_ - 1) % octaveRange_;
        }
    }

    /// @brief AsPlayed mode: insertion order with octave support.
    void advanceAsPlayed(const HeldNoteBuffer& held, size_t size,
                         ArpNoteResult& result) noexcept {
        const auto ordered = held.byInsertOrder();
        noteIndex_ = std::min(noteIndex_, size - 1);
        if (octaveMode_ == OctaveMode::Sequential) {
            result.notes[0] = applyOctave(ordered[noteIndex_].note, octaveOffset_);
            result.velocities[0] = ordered[noteIndex_].velocity;
            result.count = 1;
            noteIndex_ = (noteIndex_ + 1) % size;
            if (noteIndex_ == 0) {
                advanceOctaveSequentialAscending();
            }
        } else {
            result.notes[0] = applyOctave(ordered[noteIndex_].note, octaveOffset_);
            result.velocities[0] = ordered[noteIndex_].velocity;
            result.count = 1;
            ++octaveOffset_;
            if (octaveOffset_ >= octaveRange_) {
                octaveOffset_ = 0;
                noteIndex_ = (noteIndex_ + 1) % size;
            }
        }
    }

    ArpMode mode_{ArpMode::Up};
    OctaveMode octaveMode_{OctaveMode::Sequential};
    int octaveRange_{1};
    size_t noteIndex_{0};
    size_t pingPongPos_{0};
    int direction_{1};
    size_t convergeStep_{0};
    size_t walkIndex_{0};
    int octaveOffset_{0};
    int lastPickedNote_{-1};   ///< Held note that Random, Walk, Gravity or Markov chose last (-1 = none)
    int lastGravityNote_{-1};  ///< Last note emitted by Gravity mode (-1 = none)
    std::array<bool, 128> gravityVisited_{};  ///< Per pitch: played in the current pass of Gravity mode

    // v1.7 Markov mode state
    static constexpr int kMaxMarkovDraws = 64;             ///< Draws per step until a held degree comes up
    std::array<float, kMarkovMatrixSize> markovMatrix_{};  ///< 7x7 row-major transition probs
    ScaleType markovScale_{ScaleType::Chromatic};          ///< Scale context (Chromatic = fallback)
    int markovRoot_{0};                                    ///< Root note 0=C..11=B
    int lastMarkovDegree_{-1};                             ///< Last sampled degree (-1 = none)

    Xorshift32 rng_;
};

} // namespace Krate::DSP
