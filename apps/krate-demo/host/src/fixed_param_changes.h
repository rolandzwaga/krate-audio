// Krate Demo host: host-owned fixed-capacity parameter changes (plan §3.11, PD4, PD10). The SDK's ParameterChanges
// grows on the audio thread (parameterchanges.cpp:68-91, :155-183), so the host implements IParameterChanges /
// IParamValueQueue over arrays sized at process.configure. Header-only. Thread: audio (all methods except configure).
// Both classes answer queryInterface for their IID and FUnknown; addRef / release return 1 (they live inside
// ProcessLoop and are never handed out for keeping). addPoint refuses an offset below the last one (VST3 requires
// ascending offsets) and a full queue; addParameterData fails when full and never grows.
#pragma once

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Krate::DemoHost {

class FixedParamValueQueue final : public Steinberg::Vst::IParamValueQueue {
public:
    // Storage owned by FixedParameterChanges (configure); `capacity` points.
    void bindStorage(std::int32_t* offsets, Steinberg::Vst::ParamValue* values, std::int32_t capacity) noexcept
    {
        offsets_ = offsets;
        values_ = values;
        capacity_ = capacity;
        count_ = 0;
    }
    void begin(Steinberg::Vst::ParamID id) noexcept // a new block's queue for `id`, 0 points
    {
        id_ = id;
        count_ = 0;
    }

    // IParamValueQueue
    Steinberg::Vst::ParamID PLUGIN_API getParameterId() override { return id_; }
    Steinberg::int32 PLUGIN_API getPointCount() override { return count_; }
    Steinberg::tresult PLUGIN_API getPoint(Steinberg::int32 index, Steinberg::int32& sampleOffset,
                                           Steinberg::Vst::ParamValue& value) override
    {
        if (index < 0 || index >= count_)
            return Steinberg::kResultFalse;
        sampleOffset = offsets_[index];
        value = values_[index];
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API addPoint(Steinberg::int32 sampleOffset, Steinberg::Vst::ParamValue value,
                                           Steinberg::int32& index) override
    {
        if (count_ >= capacity_)
            return Steinberg::kResultFalse;
        if (count_ > 0 && sampleOffset < offsets_[count_ - 1])
            return Steinberg::kResultFalse;
        offsets_[count_] = sampleOffset;
        values_[count_] = value;
        index = count_;
        ++count_;
        return Steinberg::kResultTrue;
    }

    // FUnknown
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override
    {
        if (obj == nullptr)
            return Steinberg::kInvalidArgument;
        QUERY_INTERFACE(iid, obj, Steinberg::FUnknown::iid, Steinberg::Vst::IParamValueQueue)
        QUERY_INTERFACE(iid, obj, Steinberg::Vst::IParamValueQueue::iid, Steinberg::Vst::IParamValueQueue)
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

private:
    Steinberg::Vst::ParamID id_ = 0;
    std::int32_t* offsets_ = nullptr;
    Steinberg::Vst::ParamValue* values_ = nullptr;
    std::int32_t capacity_ = 0;
    std::int32_t count_ = 0;
};

class FixedParameterChanges final : public Steinberg::Vst::IParameterChanges {
public:
    void configure(std::int32_t maxParams, std::int32_t maxPointsPerParam) // allocates (configure only)
    {
        const std::size_t params = maxParams > 0 ? static_cast<std::size_t>(maxParams) : 0;
        const std::size_t points = maxPointsPerParam > 0 ? static_cast<std::size_t>(maxPointsPerParam) : 0;
        queues_ = std::vector<FixedParamValueQueue>(params);
        offsets_.assign(params * points, 0);
        values_.assign(params * points, 0.0);
        for (std::size_t i = 0; i < params; ++i)
            queues_[i].bindStorage(offsets_.data() + i * points, values_.data() + i * points,
                                   static_cast<std::int32_t>(points));
        slotOfDump_.assign(params, -1);
        dumpOfSlot_.assign(params, -1);
        used_ = 0;
    }
    void clear() noexcept // start of every block: 0 queues
    {
        for (std::int32_t slot = 0; slot < used_; ++slot) {
            const std::int32_t dumpIndex = dumpOfSlot_[static_cast<std::size_t>(slot)];
            if (dumpIndex >= 0)
                slotOfDump_[static_cast<std::size_t>(dumpIndex)] = -1;
        }
        used_ = 0;
    }
    // The block's queue of `id` (dumpIndex = its index in the parameter dump), added on first use; nullptr when full.
    FixedParamValueQueue* queueFor(Steinberg::Vst::ParamID id, std::int32_t dumpIndex) noexcept
    {
        const bool indexed = dumpIndex >= 0 && static_cast<std::size_t>(dumpIndex) < slotOfDump_.size();
        if (indexed) {
            const std::int32_t slot = slotOfDump_[static_cast<std::size_t>(dumpIndex)];
            if (slot >= 0)
                return &queues_[static_cast<std::size_t>(slot)];
        }
        std::int32_t slot = findUsed(id);
        if (slot < 0)
            slot = take(id, indexed ? dumpIndex : -1);
        if (slot < 0)
            return nullptr;
        if (indexed) {
            slotOfDump_[static_cast<std::size_t>(dumpIndex)] = slot;
            dumpOfSlot_[static_cast<std::size_t>(slot)] = dumpIndex;
        }
        return &queues_[static_cast<std::size_t>(slot)];
    }

    // IParameterChanges
    Steinberg::int32 PLUGIN_API getParameterCount() override { return used_; }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API getParameterData(Steinberg::int32 index) override
    {
        if (index < 0 || index >= used_)
            return nullptr;
        return &queues_[static_cast<std::size_t>(index)];
    }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API addParameterData(const Steinberg::Vst::ParamID& id,
                                                                  Steinberg::int32& index) override
    {
        std::int32_t slot = findUsed(id);
        if (slot < 0)
            slot = take(id, -1);
        if (slot < 0)
            return nullptr;
        index = slot;
        return &queues_[static_cast<std::size_t>(slot)];
    }

    // FUnknown
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override
    {
        if (obj == nullptr)
            return Steinberg::kInvalidArgument;
        QUERY_INTERFACE(iid, obj, Steinberg::FUnknown::iid, Steinberg::Vst::IParameterChanges)
        QUERY_INTERFACE(iid, obj, Steinberg::Vst::IParameterChanges::iid, Steinberg::Vst::IParameterChanges)
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

private:
    std::int32_t findUsed(Steinberg::Vst::ParamID id) noexcept
    {
        for (std::int32_t slot = 0; slot < used_; ++slot) {
            if (queues_[static_cast<std::size_t>(slot)].getParameterId() == id)
                return slot;
        }
        return -1;
    }
    // The next free queue, begun for `id`; -1 when every queue is in use.
    std::int32_t take(Steinberg::Vst::ParamID id, std::int32_t dumpIndex) noexcept
    {
        if (static_cast<std::size_t>(used_) >= queues_.size())
            return -1;
        const std::int32_t slot = used_++;
        queues_[static_cast<std::size_t>(slot)].begin(id);
        dumpOfSlot_[static_cast<std::size_t>(slot)] = dumpIndex;
        return slot;
    }

    std::vector<FixedParamValueQueue> queues_;    // used in addition order: getParameterData(i) = queues_[i]
    std::vector<std::int32_t> offsets_;           // maxParams x maxPointsPerParam
    std::vector<Steinberg::Vst::ParamValue> values_;
    std::vector<std::int32_t> slotOfDump_;        // dump index -> used queue, -1 = none this block
    std::vector<std::int32_t> dumpOfSlot_;        // used queue -> dump index, -1 = added by ID only
    std::int32_t used_ = 0;
};

} // namespace Krate::DemoHost
