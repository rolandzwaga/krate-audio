#pragma once

// ==============================================================================
// CouplingIntegrationFixture -- a prepared, active Membrum::Processor behind
// the host's 16 stereo output buses (Membrum::TestRig::OutputBuses, T8.1), for
// the coupling tests (test_coupling_integration.cpp,
// test_coupling_receivers.cpp). Moved out of test_coupling_integration.cpp by
// fix plan T4.1 so both TUs share one definition.
// ==============================================================================

#include "processor/processor.h"
#include "membrum_processor_rig.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

struct CouplingIntegrationFixture
{
    static constexpr double kDefaultSampleRate = 44100.0;
    static constexpr Steinberg::int32 kDefaultBlockSize = 512;

    Membrum::Processor processor;
    Krate::Test::EventListNoteIdEqPitch events;

    std::vector<float> outL;
    std::vector<float> outR;
    Membrum::TestRig::OutputBuses outputBus;
    Steinberg::Vst::ProcessData data{};

    Steinberg::int32 blockSize;

    explicit CouplingIntegrationFixture(Steinberg::int32 bs = kDefaultBlockSize,
                                        double sampleRate = kDefaultSampleRate)
        : outL(static_cast<std::size_t>(bs), 0.0f)
        , outR(static_cast<std::size_t>(bs), 0.0f)
        , blockSize(bs)
    {
        outputBus.bind(outL.data(), outR.data(), bs);

        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = bs;
        outputBus.attach(data);
        data.numInputs = 0;
        data.inputs = nullptr;
        data.inputParameterChanges = nullptr;
        data.outputParameterChanges = nullptr;
        data.inputEvents = &events;
        data.outputEvents = nullptr;
        data.processContext = nullptr;

        processor.initialize(nullptr);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.maxSamplesPerBlock = bs;
        setup.sampleRate = sampleRate;
        processor.setupProcessing(setup);
        processor.setActive(true);
    }

    ~CouplingIntegrationFixture()
    {
        processor.setActive(false);
        processor.terminate();
    }

    CouplingIntegrationFixture(const CouplingIntegrationFixture&) = delete;
    CouplingIntegrationFixture& operator=(const CouplingIntegrationFixture&) = delete;
    CouplingIntegrationFixture(CouplingIntegrationFixture&&) = delete;
    CouplingIntegrationFixture& operator=(CouplingIntegrationFixture&&) = delete;

    void clearBuffers()
    {
        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
    }

    void processBlock()
    {
        clearBuffers();
        processor.process(data);
    }

    void setParam(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value)
    {
        Krate::Test::ParameterChanges changes;
        changes.add(id, value);
        data.inputParameterChanges = &changes;
        // Process a silent block to apply the parameter
        clearBuffers();
        events.clear();
        processor.process(data);
        data.inputParameterChanges = nullptr;
    }

    float peakAmplitude() const
    {
        float peak = 0.0f;
        for (std::size_t i = 0; i < outL.size(); ++i)
            peak = std::max(peak, std::max(std::abs(outL[i]), std::abs(outR[i])));
        return peak;
    }

    double rmsEnergy() const
    {
        double sum = 0.0;
        for (std::size_t i = 0; i < outL.size(); ++i)
        {
            sum += static_cast<double>(outL[i]) * outL[i];
            sum += static_cast<double>(outR[i]) * outR[i];
        }
        return sum / (2.0 * static_cast<double>(outL.size()));
    }

    // Process multiple blocks and collect L channel samples
    std::vector<float> processNBlocks(int numBlocks)
    {
        std::vector<float> result;
        result.reserve(static_cast<std::size_t>(numBlocks) * static_cast<std::size_t>(blockSize));
        for (int b = 0; b < numBlocks; ++b)
        {
            processBlock();
            result.insert(result.end(), outL.begin(), outL.end());
            events.clear();
        }
        return result;
    }
};
