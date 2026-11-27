#pragma once

#include "../types.h"
#include "loss.h"
#include "render_voice.h"

#include <span>
#include <vector>

namespace MembrumFit {

// A PadParamOffset (pad_config.h) naming one optimisable PadConfig float
// member; the offset-to-member map is the plugin's pad field table
// (dsp/pad_field_table.h).
using ParamIndex = int;

struct RefineContext {
    std::span<const float>    target;
    double                    sampleRate = 44100.0;
    Membrum::PadConfig        initial{};
    std::vector<ParamIndex>   optimisable;        // PadParamOffset values with a float PadConfig member (dsp/pad_field_table.h)
    LossWeights               weights{};
    int                       maxEvals = 300;
    float                     earlyStopRelLoss = 0.01f;  // 1 %
    int                       earlyStopWindow  = 20;
};

struct RefineResult {
    Membrum::PadConfig final{};
    float              initialLoss = 0.0f;
    float              finalLoss   = 0.0f;
    int                evalCount   = 0;
    bool               convergedBOBYQA = false;
    bool               escapedCMAES    = false;
};

// Run derivative-free BOBYQA over the provided optimisable parameter indices.
// Frozen parameters (discrete selectors, macros, morph block) are kept at
// their initial values.
RefineResult refineBOBYQA(const RefineContext& ctx,
                          RenderableMembrumVoice& voice);

// Extract / apply a flat float vector to the optimisable parameters of a
// PadConfig. Exposed for tests.
std::vector<float> padConfigToVector(const Membrum::PadConfig& cfg,
                                     std::span<const ParamIndex> indices);
void vectorToPadConfig(std::span<const float> x,
                       std::span<const ParamIndex> indices,
                       Membrum::PadConfig& cfg);

}  // namespace MembrumFit
