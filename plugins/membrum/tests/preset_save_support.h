#pragma once

// ==============================================================================
// Membrum kit / pad preset bytes, written by the processor (state-path-audit T3)
// ==============================================================================
// A kit or pad preset save is the processor's own: the controller writes no
// blob. A test that wants the preset a controller would save hands every
// parameter value that controller shows to a processor, as a host hands a
// processor the controller's edits, and lets the processor write the preset.
// A preset LOAD reaches the processor first (the shared single path), so a
// loading controller needs a connected processor and a host context:
// ConnectedMembrum.
// ==============================================================================

#include "controller/controller.h"
#include "membrum_processor_rig.h"
#include "plugin_ids.h"
#include "preset/preset_state_transport.h"
#include "processor/processor.h"
#include "ui/ui_mode.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <vector>

namespace Membrum::TestHelpers {

inline std::vector<char> bytesOf(Steinberg::MemoryStream& stream)
{
    return {stream.getData(), stream.getData() + stream.getSize()};
}

inline Steinberg::IPtr<Steinberg::MemoryStream> streamOfBytes(std::vector<char> bytes)
{
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    Steinberg::int32 written = 0;
    stream->write(bytes.data(), static_cast<Steinberg::int32>(bytes.size()), &written);
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    return stream;
}

/// The same as streamOfBytes, for code that releases the stream itself (refcount 1, caller owns it).
inline Steinberg::IBStream* newStreamOfBytes(std::vector<char> bytes)
{
    auto* stream = new Steinberg::MemoryStream();
    Steinberg::int32 written = 0;
    stream->write(bytes.data(), static_cast<Steinberg::int32>(bytes.size()), &written);
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    return stream;
}

/// The preset of @p kind (kKitPresetKind / kPadPresetKind) with @p arg that a processor writes once it holds every
/// parameter value @p source shows (one process block with them as the host's parameter queue).
inline std::vector<char> presetFromControllerParams(Membrum::Controller& source, Steinberg::int64 kind,
                                                    Steinberg::int64 arg)
{
    constexpr Steinberg::int32 kBlock = 256;
    Membrum::Processor proc;
    REQUIRE(proc.initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                                       .symbolicSampleSize = Steinberg::Vst::kSample32,
                                       .maxSamplesPerBlock = kBlock,
                                       .sampleRate = 48000.0};
    REQUIRE(proc.setupProcessing(setup) == Steinberg::kResultOk);
    REQUIRE(proc.setActive(true) == Steinberg::kResultOk);

    Krate::Test::ParameterChanges changes;
    for (Steinberg::int32 i = 0; i < source.getParameterCount(); ++i)
    {
        Steinberg::Vst::ParameterInfo info{};
        if (source.getParameterInfo(i, info) != Steinberg::kResultOk ||
            (info.flags & Steinberg::Vst::ParameterInfo::kIsReadOnly) != 0)
            continue;
        changes.addChange(info.id, source.getParamNormalized(info.id));
    }
    std::array<float, kBlock> outL{};
    std::array<float, kBlock> outR{};
    Membrum::TestRig::OutputBuses bus(outL.data(), outR.data(), kBlock);
    Krate::Test::EventList events;
    Steinberg::Vst::ProcessData data{};
    data.processMode = Steinberg::Vst::kRealtime;
    data.symbolicSampleSize = Steinberg::Vst::kSample32;
    data.numSamples = kBlock;
    bus.attach(data);
    data.inputParameterChanges = &changes;
    data.inputEvents = &events;
    REQUIRE(proc.process(data) == Steinberg::kResultOk);

    Steinberg::MemoryStream out;
    REQUIRE(proc.writeSubPresetForTest(kind, arg, &out) == Steinberg::kResultOk);
    proc.setActive(false);
    proc.terminate();
    return bytesOf(out);
}

/// The kit preset @p source would save: its parameters, its UI mode.
inline std::vector<char> kitPresetFromControllerParams(Membrum::Controller& source)
{
    const bool advanced = Membrum::UI::uiModeFromNormalized(static_cast<float>(
                              source.getParamNormalized(Membrum::kUiModeId))) == Membrum::UI::UiMode::Advanced;
    return presetFromControllerParams(source, Membrum::kKitPresetKind, advanced ? 1 : 0);
}

/// The pad preset @p source would save for @p pad.
inline std::vector<char> padPresetFromControllerParams(Membrum::Controller& source, int pad)
{
    return presetFromControllerParams(source, Membrum::kPadPresetKind, pad);
}

/// The shared preset load message (KratePresetLoadState) a controller sends for a kit preset
/// (kKitPresetKind) or a pad preset into pad @p arg (kPadPresetKind); Processor::notify applies it.
inline Steinberg::IPtr<Steinberg::Vst::HostMessage> presetLoadMessage(const std::vector<char>& bytes,
                                                                     Steinberg::int64 kind, Steinberg::int64 arg = 0)
{
    auto msg = Steinberg::owned(new Steinberg::Vst::HostMessage());
    msg->setMessageID(Krate::Plugins::kPresetLoadStateMsgId);
    auto* attrs = msg->getAttributes();
    REQUIRE(attrs != nullptr);
    attrs->setBinary(Krate::Plugins::kPresetStateAttr, bytes.data(), static_cast<Steinberg::uint32>(bytes.size()));
    attrs->setInt(Krate::Plugins::kPresetLoadKindAttr, kind);
    attrs->setInt(Krate::Plugins::kPresetLoadArgAttr, arg);
    return msg;
}

/// A Controller and a Processor connected both ways with a host context, as a host builds them: a kit or pad preset
/// load reaches the processor first.
struct ConnectedMembrum
{
    Steinberg::Vst::HostApplication host;
    Membrum::Processor proc;
    Membrum::Controller ctrl;

    ConnectedMembrum()
    {
        REQUIRE(proc.initialize(&host) == Steinberg::kResultOk);
        REQUIRE(ctrl.initialize(&host) == Steinberg::kResultOk);
        REQUIRE(ctrl.connect(procConn()) == Steinberg::kResultOk);
        REQUIRE(proc.connect(ctrlConn()) == Steinberg::kResultOk);
    }
    ~ConnectedMembrum()
    {
        proc.disconnect(ctrlConn());
        ctrl.disconnect(procConn());
        ctrl.terminate();
        proc.terminate();
    }
    ConnectedMembrum(const ConnectedMembrum&) = delete;
    ConnectedMembrum& operator=(const ConnectedMembrum&) = delete;
    ConnectedMembrum(ConnectedMembrum&&) = delete;
    ConnectedMembrum& operator=(ConnectedMembrum&&) = delete;

    Steinberg::Vst::IConnectionPoint* procConn()
    {
        return static_cast<Steinberg::Vst::IConnectionPoint*>(static_cast<Steinberg::Vst::AudioEffect*>(&proc));
    }
    Steinberg::Vst::IConnectionPoint* ctrlConn()
    {
        return static_cast<Steinberg::Vst::IConnectionPoint*>(static_cast<Steinberg::Vst::EditControllerEx1*>(&ctrl));
    }
};

} // namespace Membrum::TestHelpers
