#pragma once

// ==============================================================================
// State fingerprint: a plugin's parameters and state bytes, written to a file
// ==============================================================================
// Two builds of one plugin have the same parameters and write the same state exactly when their fingerprint files are
// byte-equal (specs/krate-demo-phase27 FR-065, SC-008). The file holds
//   - one line per registered parameter, in the order of the container: id, title, units, step count, flags, default;
//   - Controller::getState and Processor::getState as hex, for the default state and after one factory preset was
//     loaded as a host loads it.
// It names no folder, so checkouts in different places can be compared.
//
// The case is hidden and is run by name, with the path of the file in KRATE_STATE_FINGERPRINT_OUT. Without the
// variable it fails: a run that compares nothing must not look like a pass.
// ==============================================================================

#include "preset_state_paths_probe.h"
#include "scoped_settings_dir.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string>

namespace Krate::TestSupport {

inline constexpr const char* kStateFingerprintEnvVar = "KRATE_STATE_FINGERPRINT_OUT";

template <typename Controller, typename Processor>
struct StateFingerprintHooks {
    /// A factory preset in the source tree (<PLUGIN>_RESOURCES_DIR), never an installed one.
    std::filesystem::path preset;
    /// Optional: blanks bytes of Processor::getState that differ from instance to instance (blankInstanceIdTrailer).
    std::function<void(std::string& state)> normalizeProcessorState;
};

/// Zeroes the random instance ID that Disrumpo and Innexus write as the last 8 bytes, after the int32 @p marker.
inline void blankInstanceIdTrailer(std::string& state, std::int32_t marker) {
    constexpr std::size_t kIdBytes = 8;
    constexpr std::size_t kTrailerBytes = sizeof(std::int32_t) + kIdBytes;
    REQUIRE(state.size() >= kTrailerBytes);
    std::int32_t found = 0;
    std::memcpy(&found, state.data() + state.size() - kTrailerBytes, sizeof found);
    REQUIRE(found == marker);
    std::memset(state.data() + state.size() - kIdBytes, 0, kIdBytes);
}

namespace StateFingerprintDetail {

/// In quotes; printable ASCII as it is, a quote, a backslash and every other UTF-16 unit as \uXXXX.
inline std::string quoted(const Steinberg::Vst::TChar* text) {
    std::string out = "\"";
    for (; *text != 0; ++text) {
        const unsigned unit = static_cast<std::uint16_t>(*text);
        if (unit >= 0x20U && unit < 0x7FU && unit != '"' && unit != '\\') {
            out += static_cast<char>(unit);
        } else {
            char escaped[16];
            std::snprintf(escaped, sizeof(escaped), "\\u%04X", unit);
            out += escaped;
        }
    }
    return out + '"';
}

inline std::string parameterLine(const Steinberg::Vst::ParameterInfo& info) {
    char numbers[96];
    // 17 significant digits: the default reads back exactly
    std::snprintf(numbers, sizeof(numbers), " steps=%d flags=0x%X default=%.17g\n", static_cast<int>(info.stepCount),
                  static_cast<unsigned>(info.flags), info.defaultNormalizedValue);
    return "param " + std::to_string(info.id) + " title=" + quoted(info.title) + " units=" + quoted(info.units) +
           numbers;
}

/// "<name> <size> bytes", then the bytes as hex, 32 to a line.
inline std::string hexBlock(const std::string& name, const std::string& bytes) {
    constexpr const char* kHex = "0123456789abcdef";
    std::string out = name + ' ' + std::to_string(bytes.size()) + " bytes";
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (i % 32 == 0) {
            out += "\n  ";
        }
        const unsigned byte = static_cast<unsigned char>(bytes[i]);
        out += kHex[byte >> 4U];
        out += kHex[byte & 0xFU];
    }
    return out + '\n';
}

/// Controller::getState as a hexBlock, or "<name> not implemented": a controller without a state of its own inherits the
/// SDK's answer kNotImplemented, and the file must show when that changes.
template <typename Controller>
[[nodiscard]] std::string controllerBlock(const std::string& name, Controller& controller) {
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    const Steinberg::tresult result = controller.getState(stream);
    if (result == Steinberg::kNotImplemented) {
        return name + " not implemented\n";
    }
    REQUIRE(result == Steinberg::kResultOk);
    return hexBlock(name, PresetStatePathsDetail::bytesOf(*stream));
}

}  // namespace StateFingerprintDetail

/// Writes the fingerprint of the plugin's real Controller and Processor to the path in KRATE_STATE_FINGERPRINT_OUT.
/// Fails without the variable, when the file cannot be written, when no parameter is registered, and when the preset
/// leaves the processor's state as it was.
template <typename Controller, typename Processor>
void writeStateFingerprint(const StateFingerprintHooks<Controller, Processor>& hooks) {
    using namespace StateFingerprintDetail;

    const std::optional<std::string> outPath = readEnv(kStateFingerprintEnvVar);
    INFO("the path of the file to write comes from " << kStateFingerprintEnvVar);
    REQUIRE(outPath.has_value());

    const ScopedSettingsDirRedirect settings;  // the controller's update checker reads its settings file
    const PresetStatePathsHooks<Controller, Processor> instanceHooks;
    PresetStatePathsDetail::Instance<Controller, Processor> instance(instanceHooks, /*lateReplies*/ false);

    const auto processorState = [&] {
        std::string state = instance.getState();
        if (hooks.normalizeProcessorState) {
            hooks.normalizeProcessorState(state);
        }
        return state;
    };

    const Steinberg::int32 count = instance.ctrl->getParameterCount();
    REQUIRE(count > 0);
    std::string text = "parameters " + std::to_string(count) + '\n';
    for (Steinberg::int32 i = 0; i < count; ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(instance.ctrl->getParameterInfo(i, info) == Steinberg::kResultOk);
        text += parameterLine(info);
    }

    const std::string defaultState = processorState();
    text += controllerBlock("default controller", *instance.ctrl);
    text += hexBlock("default processor", defaultState);

    // As a host loads a preset: the component state goes to the processor, then to the controller.
    INFO("preset " << hooks.preset.filename().string());
    const std::string preset = PresetStatePathsDetail::componentChunkOf(hooks.preset);
    REQUIRE_FALSE(preset.empty());
    REQUIRE(instance.proc->setState(PresetStatePathsDetail::streamOf(preset)) == Steinberg::kResultOk);
    REQUIRE(instance.ctrl->setComponentState(PresetStatePathsDetail::streamOf(preset)) == Steinberg::kResultOk);
    const std::string presetState = processorState();
    const bool presetChangedTheState = presetState != defaultState;
    REQUIRE(presetChangedTheState);
    text += "preset " + hooks.preset.stem().string() + '\n';
    text += controllerBlock("preset controller", *instance.ctrl);
    text += hexBlock("preset processor", presetState);

    std::ofstream file(*outPath, std::ios::binary | std::ios::trunc);  // binary: the same line ends on every OS
    file << text;
    file.close();
    const bool written = file.good();
    REQUIRE(written);
}

}  // namespace Krate::TestSupport
