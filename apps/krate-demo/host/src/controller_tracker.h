// Krate Demo host: the parameters the run's controllers have moved away from their defaults
// (specs/krate-demo-phase25 plan §3.4; FR-009, FR-010, FR-020). Header-only; every operation is O(1) and only prepare
// allocates. A panic or a stop returns each member once, by parameter and not by controller: two controllers of one
// parameter share its place. Every index is one of the run's own dump. Program entries, param entries and live points
// never touch the set. Thread: audio, except prepare (ui, before the run).
#pragma once

#include "midi_mapping.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Krate::DemoHost {

class ControllerTracker {
public:
    static constexpr std::size_t kMaxMembers = kMidiChannels * kMidiControllers; // 2080: every controller of one mapping

    // UI thread, before the run; the only allocation.
    void prepare(std::span<const Steinberg::Vst::ParamID> idsOfRun)
    {
        id_.assign(idsOfRun.begin(), idsOfRun.end());
        rest_.assign(idsOfRun.size(), 0.0);
        position_.assign(idsOfRun.size(), -1);
        members_.assign(std::min(idsOfRun.size(), kMaxMembers), -1);
        count_ = 0;
    }

    // The index is in range, belongs to this ID, and the parameter is a member or there is room for one more.
    [[nodiscard]] bool canTrack(std::int32_t runIndex, Steinberg::Vst::ParamID id) const noexcept
    {
        if (runIndex < 0 || static_cast<std::size_t>(runIndex) >= id_.size())
            return false;
        const auto at = static_cast<std::size_t>(runIndex);
        return id_[at] == id && (position_[at] >= 0 || count_ < members_.size());
    }

    // Only after canTrack. value == rest: the parameter leaves the set; else it is in the set. The comparison is of two
    // copies of one double: normalizedOf (midi_mapping.h) hands out the stored default itself.
    void applied(std::int32_t runIndex, double value, double rest) noexcept
    {
        const auto at = static_cast<std::size_t>(runIndex);
        const std::int32_t position = position_[at];
        if (value == rest) {
            if (position < 0)
                return;
            const std::int32_t last = members_[--count_]; // the last member takes the free place
            members_[static_cast<std::size_t>(position)] = last;
            position_[static_cast<std::size_t>(last)] = position;
            position_[at] = -1;
            return;
        }
        rest_[at] = rest;
        if (position < 0) {
            position_[at] = static_cast<std::int32_t>(count_);
            members_[count_++] = runIndex;
        }
    }

    // f(runIndex, id, rest) per member, then the set is empty.
    template <class F>
    void releaseAll(F&& f) noexcept
    {
        for (std::size_t i = 0; i < count_; ++i) {
            const std::int32_t runIndex = members_[i];
            const auto at = static_cast<std::size_t>(runIndex);
            position_[at] = -1;
            f(runIndex, id_[at], rest_[at]);
        }
        count_ = 0;
    }

    [[nodiscard]] std::size_t size() const noexcept { return count_; }

private:
    std::vector<Steinberg::Vst::ParamID> id_; // per index of the run's dump; never written after prepare
    std::vector<double> rest_;
    std::vector<std::int32_t> position_;      // position_[runIndex] = place in members_, -1 = absent
    std::vector<std::int32_t> members_;       // room for min(dump count, kMaxMembers)
    std::size_t count_ = 0;
};

} // namespace Krate::DemoHost
