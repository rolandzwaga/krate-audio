// Krate Demo host: the sounding-note set of the audio thread (plan §3.13; FR-053, FR-054, SC-011). Header-only,
// allocation-free. A noteOn of a sounding note needs a noteOff (velocity 0) at the same offset first; a noteOff of a
// silent note is delivered and logged note_unmatched. panicEvents emits a noteOff per sounding note at the given offset
// and clears the set; the released notes go back to the requester through an SPSC ring (audio -> ipc, capacity
// kReleasedRingCapacity: at most 16 x 128 notes plus the end marker), which the IPC loop polls while a panic is pending.
// Thread: audio (popping the ring: ipc).
#pragma once

#include "spsc_ring.h"

#include "public.sdk/source/vst/hosting/eventlist.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>

namespace Krate::DemoHost {

class NoteTracker {
public:
    struct Released {
        std::int16_t channel = 0;
        std::int16_t pitch = 0;
        bool endMarker = false; // the last entry of one panic's list
    };
    static constexpr std::size_t kReleasedRingCapacity = 2049;

    // A noteOn of (channel, pitch). true = the note was sounding: the caller inserts a noteOff (velocity 0) at the
    // same offset before the noteOn (FR-053).
    [[nodiscard]] bool noteOn(std::int16_t channel, std::int16_t pitch) noexcept
    {
        if (!inRange(channel, pitch))
            return false;
        auto bit = sounding_[static_cast<std::size_t>(channel)][static_cast<std::size_t>(pitch)];
        const bool wasSounding = bit;
        bit = true;
        return wasSounding;
    }
    // A noteOff of (channel, pitch). false = the note was silent (note_unmatched; the noteOff is still delivered).
    [[nodiscard]] bool noteOff(std::int16_t channel, std::int16_t pitch) noexcept
    {
        if (!inRange(channel, pitch))
            return false;
        auto bit = sounding_[static_cast<std::size_t>(channel)][static_cast<std::size_t>(pitch)];
        const bool wasSounding = bit;
        bit = false;
        return wasSounding;
    }
    // One noteOff per sounding note into `events` (event bus 0) at `sampleOffset`, the set cleared. When `released`
    // is given, every released note and then one end marker are pushed onto it. Returns the note-offs emitted. A note
    // whose noteOff the event list refuses (full) stays sounding and is not reported released.
    std::int32_t panicEvents(Steinberg::Vst::EventList& events, std::int32_t sampleOffset,
                             SpscRing<Released>* released) noexcept
    {
        std::int32_t emitted = 0;
        for (std::size_t channel = 0; channel < sounding_.size(); ++channel) {
            if (sounding_[channel].none())
                continue;
            for (std::size_t pitch = 0; pitch < sounding_[channel].size(); ++pitch) {
                if (!sounding_[channel][pitch])
                    continue;
                Steinberg::Vst::Event event{};
                event.busIndex = 0;
                event.sampleOffset = sampleOffset;
                event.type = Steinberg::Vst::Event::kNoteOffEvent;
                event.noteOff.channel = static_cast<Steinberg::int16>(channel);
                event.noteOff.pitch = static_cast<Steinberg::int16>(pitch);
                event.noteOff.velocity = 0.0f;
                event.noteOff.noteId = -1;
                event.noteOff.tuning = 0.0f;
                if (events.addEvent(event) != Steinberg::kResultTrue)
                    continue;
                sounding_[channel][pitch] = false;
                ++emitted;
                if (released != nullptr) // capacity 16 x 128 + 1: never full within one panic
                    static_cast<void>(released->tryPush(
                        Released{static_cast<std::int16_t>(channel), static_cast<std::int16_t>(pitch), false}));
            }
        }
        if (released != nullptr)
            static_cast<void>(released->tryPush(Released{0, 0, true}));
        return emitted;
    }
    [[nodiscard]] bool anySounding() const noexcept
    {
        for (const std::bitset<128>& channel : sounding_) {
            if (channel.any())
                return true;
        }
        return false;
    }
    void clear() noexcept
    {
        for (std::bitset<128>& channel : sounding_)
            channel.reset();
    }

private:
    static bool inRange(std::int16_t channel, std::int16_t pitch) noexcept
    {
        return channel >= 0 && channel < 16 && pitch >= 0 && pitch < 128;
    }

    std::array<std::bitset<128>, 16> sounding_{};
};

} // namespace Krate::DemoHost
