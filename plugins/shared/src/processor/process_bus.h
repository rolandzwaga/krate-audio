#pragma once

// ==============================================================================
// Krate::Plugins process bus view - the main-output guard, silent input, output
// silence flags and the tail length (block-rate design 2.6,
// specs/block-rate-audit/shared-design.md)
// ==============================================================================
// - resolveMainOut: the main output bus as two channel pointers, valid only when
//   numOutputs > 0, outputs != nullptr, outputs[0].channelBuffers32 != nullptr,
//   outputs[0].numChannels >= 2 and both channel pointers are non-null, checked
//   in that order so nothing is read before the guard that makes it safe. An
//   inactive bus has null channel pointers (ivstaudioprocessor.h, AudioBusBuffers:
//   "if an audio bus is currently inactive, the actual sample buffer addresses are
//   safe to be null"), so it is invalid (BR-134). numSamples is not looked at
//   (the zero-length rule belongs to the slicer, design 2.4). It never writes.
// - resolveInputOrSilence: an input channel pointer, or `silence` when the bus or
//   channel is missing or inactive. `silence` is a zeroed scratch the plugin
//   prepares in setupProcessing, one maxSlice long; it is never written here. A
//   missing input renders as silent input, so tails keep running (BR-137).
// - writeSilenceFlags: REPLACES bus.silenceFlags (never ORs into the host's
//   bits): bit 0 when every one of the n left samples is zero, bit 1 likewise for
//   the right, every other bit cleared. A null pointer counts as silent. The zero
//   test reads the sample's bits (+0 and -0 only), so a NaN is never zero under
//   fast-math either. Any extra condition (Ruinae R-105: silent only while no
//   voice sounds) is the plugin's decision, made before it calls this.
// - tailSamplesFromSeconds: kInfiniteTail when infinite. Otherwise
//   ceil(seconds x sampleRate), where a product within 1e-9 x max(1, |product|) of
//   an integer counts as that integer (0.1 s at 44.1 kHz is 4410, not 4411: 0.1 has
//   no exact binary form and fast-math may contract the product). The snap is a
//   comparison and a branch, never arithmetic expected to cancel. Non-finite,
//   zero or negative seconds, or a non-finite or non-positive rate -> 0. Clamped to
//   kInfiniteTail - 1, so a finite tail never reads as infinite.
//
// It replaces these hand-written copies; each plugin's adoption task (phase 3,
// step 1) deletes its own (line numbers of commit e020ff96):
//   the output guards      seraphis processor.cpp:1237-1259, vorago :334-356,
//                          profundum :353-375
//   unguarded output writes gradus processor.cpp:396-405, membrum :505-517, 549,
//                          691-734 (BR-134)
//   early returns without output or silence flags
//                          iterum processor.cpp:197-213, disrumpo :324-340 (BR-137)
//   tail arithmetic        ruinae processor.cpp:743-775, vorago :640-662,
//                          profundum ceilMsToSamples (:54-67)
// Seraphis, Innexus and Gradus gain a getTailSamples through it.
//
// Header-only free functions; no state, no allocation, lock, throw or I/O.
// ==============================================================================

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <krate/dsp/core/db_utils.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Krate::Plugins {

/// The main output bus's two channels. left / right are null unless valid.
struct StereoOut {
    float* left = nullptr;
    float* right = nullptr;
    bool valid = false;
};

/// The main output bus (bus 0) as a stereo pair, or {nullptr, nullptr, false}.
[[nodiscard]] inline StereoOut resolveMainOut(Steinberg::Vst::ProcessData& data) noexcept
{
    if (data.numOutputs <= 0 || data.outputs == nullptr) return {};
    const Steinberg::Vst::AudioBusBuffers& bus = data.outputs[0];
    if (bus.channelBuffers32 == nullptr || bus.numChannels < 2) return {};
    float* left = bus.channelBuffers32[0];
    float* right = bus.channelBuffers32[1];
    if (left == nullptr || right == nullptr) return {};
    return StereoOut{.left = left, .right = right, .valid = true};
}

/// Input `channel` of input bus `bus`, or `silence` when that bus or channel is missing or inactive.
[[nodiscard]] inline const float* resolveInputOrSilence(const Steinberg::Vst::ProcessData& data, int bus,
                                                        int channel, const float* silence) noexcept
{
    if (bus < 0 || channel < 0 || data.numInputs <= bus || data.inputs == nullptr) return silence;
    const Steinberg::Vst::AudioBusBuffers& in = data.inputs[bus];
    if (in.channelBuffers32 == nullptr || channel >= in.numChannels) return silence;
    const float* p = in.channelBuffers32[channel];
    return p != nullptr ? p : silence;
}

namespace detail {

/// True when every one of the n samples is +0 or -0. Reads the bits, so a NaN is never zero under fast-math.
[[nodiscard]] inline bool allSamplesZero(const float* s, std::size_t n) noexcept
{
    if (s == nullptr) return true;
    return std::all_of(s, s + n, [](float v) { return (std::bit_cast<std::uint32_t>(v) & 0x7FFFFFFFu) == 0u; });
}

} // namespace detail

/// Replaces bus.silenceFlags: bit 0 = the n left samples are all zero, bit 1 = the right; a null pointer is silent.
inline void writeSilenceFlags(Steinberg::Vst::AudioBusBuffers& bus, const float* left, const float* right,
                              std::size_t n) noexcept
{
    Steinberg::uint64 flags = 0;
    if (detail::allSamplesZero(left, n)) flags |= 1u;
    if (detail::allSamplesZero(right, n)) flags |= 2u;
    bus.silenceFlags = flags;
}

/// ceil(seconds x sampleRate) samples, exact under fast-math; kInfiniteTail when infinite (see the header comment).
[[nodiscard]] inline Steinberg::uint32 tailSamplesFromSeconds(double seconds, double sampleRate,
                                                              bool infinite) noexcept
{
    if (infinite) return Steinberg::Vst::kInfiniteTail;
    if (!Krate::DSP::detail::isFinite(seconds) || !Krate::DSP::detail::isFinite(sampleRate)) return 0;
    if (seconds <= 0.0 || sampleRate <= 0.0) return 0;

    constexpr Steinberg::uint32 kMaxFinite = Steinberg::Vst::kInfiniteTail - 1;
    const double product = seconds * sampleRate;
    if (!Krate::DSP::detail::isFinite(product) || product >= static_cast<double>(kMaxFinite)) return kMaxFinite;

    const double rounded = static_cast<double>(std::llround(product));
    const double tolerance = 1e-9 * std::max(1.0, std::fabs(product));
    const double samples = std::fabs(product - rounded) <= tolerance ? rounded : std::ceil(product);
    if (samples >= static_cast<double>(kMaxFinite)) return kMaxFinite;
    return static_cast<Steinberg::uint32>(samples);
}

} // namespace Krate::Plugins
