#pragma once

// Backward-compat helper for Phase 3 tests that used SharedParams API.
// Sets the given parameters on ALL 32 pad configs so any MIDI note
// in [36, 67] will use these values (equivalent to old shared behavior).

#include "voice_pool/voice_pool.h"
#include "dsp/pad_config.h"
#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"

namespace Membrum {
namespace TestHelpers {

inline void setAllPadsVoiceParams(VoicePool& pool,
                                  float material, float size,
                                  float decay, float strikePos,
                                  float level) noexcept
{
    for (int p = 0; p < kNumPads; ++p)
    {
        pool.setPadConfigField(p, kPadMaterial, material);
        pool.setPadConfigField(p, kPadSize, size);
        pool.setPadConfigField(p, kPadDecay, decay);
        pool.setPadConfigField(p, kPadStrikePosition, strikePos);
        pool.setPadConfigField(p, kPadLevel, level);
    }
}

inline void setAllPadsExciterType(VoicePool& pool, ExciterType type) noexcept
{
    for (int p = 0; p < kNumPads; ++p)
        pool.setPadConfigSelector(p, kPadExciterType, static_cast<int>(type));
}

inline void setAllPadsBodyModel(VoicePool& pool, BodyModelType model) noexcept
{
    for (int p = 0; p < kNumPads; ++p)
        pool.setPadConfigSelector(p, kPadBodyModel, static_cast<int>(model));
}

/// The SC-023 / SC-024 worst-case patch (MB-120). Every Tone Shaper and
/// Unnatural Zone value goes through the pad config, because
/// VoicePool::noteOn rewrites those fields in the voice from it
/// (applyPadConfigToVoice); a value written straight into a DrumVoice is
/// reset at note-on. The normalised values are the inverse of the decode
/// in dsp/pad_config_apply.h; the "off" branches write the PadConfig member
/// defaults, read from a default-constructed PadConfig.
inline void setAllPadsWorstCasePatch(VoicePool& pool,
                                     ExciterType ex, BodyModelType body,
                                     bool toneShaperOn, bool unnaturalOn)
{
    setAllPadsVoiceParams(pool, 0.5f, 0.5f, 0.7f, 0.3f, 0.8f);
    setAllPadsExciterType(pool, ex);
    setAllPadsBodyModel(pool, body);

    const PadConfig def{};
    for (int p = 0; p < kNumPads; ++p)
    {
        auto put = [&](int offset, float value) { pool.setPadConfigField(p, offset, value); };

        if (toneShaperOn)
        {
            put(kPadTSFilterType, 0.0f);            // Lowpass
            put(kPadTSFilterCutoff, 0.725364f);     // 20 * 1000^n = 3000 Hz
            put(kPadTSFilterResonance, 0.5f);
            put(kPadTSFilterEnvAmount, 0.8f);       // 2n - 1 = 0.6
            put(kPadTSFilterEnvAttack, 0.125992f);  // n^3 * 500 = 1 ms
            put(kPadTSFilterEnvDecay, 0.421716f);   // n^3 * 2000 = 150 ms
            put(kPadTSFilterEnvSustain, 0.2f);
            put(kPadTSFilterEnvRelease, 0.464159f); // n^3 * 2000 = 200 ms
            put(kPadTSDriveAmount, 0.5f);
            put(kPadTSFoldAmount, 0.3f);
            put(kPadTSPitchEnvStart, 0.451545f);    // 20 * 100^n = 160 Hz
            put(kPadTSPitchEnvEnd, 0.198970f);      // 50 Hz
            put(kPadTSPitchEnvTime, 0.04f);         // n * 500 = 20 ms
            put(kPadTSPitchEnvCurve, 1.0f);         // curve amount +1
        }
        else
        {
            put(kPadTSFilterType, def.tsFilterType);
            put(kPadTSFilterCutoff, def.tsFilterCutoff);
            put(kPadTSFilterResonance, def.tsFilterResonance);
            put(kPadTSFilterEnvAmount, def.tsFilterEnvAmount);
            put(kPadTSFilterEnvAttack, def.tsFilterEnvAttack);
            put(kPadTSFilterEnvDecay, def.tsFilterEnvDecay);
            put(kPadTSFilterEnvSustain, def.tsFilterEnvSustain);
            put(kPadTSFilterEnvRelease, def.tsFilterEnvRelease);
            put(kPadTSDriveAmount, def.tsDriveAmount);
            put(kPadTSFoldAmount, def.tsFoldAmount);
            put(kPadTSPitchEnvStart, def.tsPitchEnvStart);
            put(kPadTSPitchEnvEnd, def.tsPitchEnvEnd);
            put(kPadTSPitchEnvTime, def.tsPitchEnvTime);
            put(kPadTSPitchEnvCurve, def.tsPitchEnvCurve);
        }

        if (unnaturalOn)
        {
            put(kPadModeStretch, 0.466667f);        // 0.5 + 1.5n = 1.2
            put(kPadDecaySkew, 0.65f);              // 2n - 1 = 0.3
            put(kPadModeInjectAmount, 0.3f);
            put(kPadNonlinearCoupling, 0.3f);
            put(kPadMorphEnabled, 1.0f);
            put(kPadMorphStart, 0.2f);
            put(kPadMorphEnd, 0.8f);
            put(kPadMorphDuration, 0.145729f);      // 10 + 1990n = 300 ms
        }
        else
        {
            put(kPadModeStretch, def.modeStretch);
            put(kPadDecaySkew, def.decaySkew);
            put(kPadModeInjectAmount, def.modeInjectAmount);
            put(kPadNonlinearCoupling, def.nonlinearCoupling);
            put(kPadMorphEnabled, def.morphEnabled);
            put(kPadMorphStart, def.morphStart);
            put(kPadMorphEnd, def.morphEnd);
            put(kPadMorphDuration, def.morphDuration);
        }
    }
}

/// T2.6 (MB-053): main voices that still render while their slot is not
/// Active (a "ghost": no auto-release, note-off or voice count reaches it).
inline int countGhosts(VoicePool& pool) noexcept
{
    int n = 0;
    for (int s = 0; s < kMaxVoices; ++s)
    {
        if (pool.mainVoiceRef(s).isActive() &&
            pool.voiceMeta(s).state != VoiceSlotState::Active)
            ++n;
    }
    return n;
}

} // namespace TestHelpers
} // namespace Membrum
