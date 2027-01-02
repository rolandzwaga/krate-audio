#pragma once

// ==============================================================================
// AuditionSlide — the pitch each note of a Slide step glides from
// ==============================================================================
// The built-in audition voices glide on a Slide step (GRA-075). This class
// follows the arp's notes and says, for each NoteOn, how far from its own pitch
// the note starts: at the nearest note of the chord the step slides from.
//
// That chord is what sounded when the step struck its first note. A note ends
// just before it is struck again and the others end with the last note of a
// strum, so the chord is kept until the step is over.
// ==============================================================================

#include <krate/dsp/processors/arpeggiator_core.h>  // ArpEvent

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace Gradus {

class AuditionSlide {
public:
    /// @brief A NoteOn of the arp or of an echo.
    /// @return Semitones from the note's own pitch to the pitch it starts at; 0: no glide.
    int noteOn(const Krate::DSP::ArpEvent& e) noexcept {
        if (e.note >= kPitches) return 0;
        const bool ofArp = e.gateSamples > 0;  // an echo carries no length
        int away = 0;
        if (ofArp && e.legato) {
            if (!sliding_ || e.step != slideStep_) {
                from_ = sounding_ | endedNow_;
                slideStep_ = e.step;
                sliding_ = true;
            }
            away = nearestFrom(static_cast<int>(e.note));
        } else if (ofArp) {
            sliding_ = false;
        }
        sounding_[e.note] = ofArp;
        return away;
    }

    /// @brief A NoteOff: it ends whatever sounds on the pitch.
    void noteOff(std::uint8_t note) noexcept {
        if (note >= kPitches || !sounding_[note]) return;
        sounding_[note] = false;
        endedNow_[note] = true;
    }

    /// @brief Time passes after the events so far: what has ended is no longer there to slide from.
    void advance() noexcept { endedNow_.reset(); }

    void reset() noexcept {
        sounding_.reset();
        endedNow_.reset();
        sliding_ = false;
    }

private:
    static constexpr std::size_t kPitches = 128;

    /// Of two notes equally far away, the lower one. 0 when nothing sounded.
    [[nodiscard]] int nearestFrom(int note) const noexcept {
        int nearest = 0;
        bool found = false;
        for (std::size_t p = 0; p < kPitches; ++p) {
            if (!from_[p]) continue;
            const int away = static_cast<int>(p) - note;
            if (!found || std::abs(away) < std::abs(nearest)) nearest = away;
            found = true;
        }
        return nearest;
    }

    std::bitset<kPitches> sounding_;  ///< The arp's notes that sound
    std::bitset<kPitches> endedNow_;  ///< Those that ended at the present sample
    std::bitset<kPitches> from_;      ///< The chord the present Slide step slides from
    std::uint16_t slideStep_ = 0;     ///< ArpEvent::step of the present Slide step
    bool sliding_ = false;            ///< The last note of the arp belongs to a Slide step
};

} // namespace Gradus
