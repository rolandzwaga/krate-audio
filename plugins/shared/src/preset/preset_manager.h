#pragma once

// ==============================================================================
// PresetManager - Preset File Operations (Shared)
// ==============================================================================
// Handles all preset file operations including scanning, loading, saving,
// importing, and deleting presets. Generalized via PresetManagerConfig.
//
// Thread Safety: All methods must be called from UI thread only.
//
// Constitution Compliance:
// - Principle II: No audio thread involvement
// - Principle VI: Cross-platform via std::filesystem
// ==============================================================================

#include "preset_info.h"
#include "preset_manager_config.h"
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <filesystem>
#include <functional>
#include <optional>

namespace Steinberg {
    class IBStream;  // NOLINT(cppcoreguidelines-virtual-class-destructor): SDK interface, refcounted
}

namespace Krate::Plugins {

class PresetManager {
public:
    using PresetList = std::vector<PresetInfo>;

    /// Callback type for providing component state stream
    /// Returns an IBStream* (caller takes ownership), or nullptr on failure
    using StateProvider = std::function<Steinberg::IBStream*()>;

    /// Asks the processor for its getState bytes under @p requestId (preset_state_transport.h,
    /// requestProcessorState). False when the request could not be sent. The reply comes back through onStateBytes,
    /// inside this call or later.
    using StateRequester = std::function<bool(std::uint32_t requestId)>;

    /// Told whether a save that had to wait for the processor's reply was written (true) or failed (false).
    using SaveCompletion = std::function<void(bool saved)>;

    /// Callback type for loading component state with host notification
    /// Takes an IBStream containing component state and the PresetInfo being loaded,
    /// applies it (preset_state_transport.h, loadPresetStateSinglePath)
    /// @return true on success
    using LoadProvider = std::function<bool(Steinberg::IBStream*, const PresetInfo&)>;

    /// How long a save waits for the processor's reply before it fails.
    static constexpr std::chrono::milliseconds kStateReplyTimeout{2000};

    /// Constructor
    /// @param config Plugin-specific configuration (processorUID, pluginName, etc.)
    /// @param userDirOverride Optional override for user preset directory (for testing)
    /// @param factoryDirOverride Optional override for factory preset directory (for testing)
    explicit PresetManager(
        PresetManagerConfig config,
        std::filesystem::path userDirOverride = {},
        std::filesystem::path factoryDirOverride = {}
    );

    ~PresetManager();

    // ==========================================================================
    // Scanning
    // ==========================================================================

    /// Scan all preset directories and return combined list
    PresetList scanPresets();

    /// Get presets filtered by subcategory.
    /// Empty string returns ALL presets (equivalent to "All" UI filter).
    /// Non-empty string returns only presets matching that subcategory.
    PresetList getPresetsForSubcategory(const std::string& subcategory) const;

    /// Search presets by name (case-insensitive)
    PresetList searchPresets(std::string_view query) const;

    // ==========================================================================
    // Load/Save
    // ==========================================================================

    /// Load a preset, restoring all parameters
    bool loadPreset(const PresetInfo& preset);

    /// Save current state as new preset.
    /// @return true when the preset was written. False with hasPendingSave() true when it waits for the processor's
    ///         reply: @p onLateCompletion then reports the outcome. False otherwise: getLastError() says why.
    bool savePreset(
        const std::string& name,
        const std::string& subcategory,
        const std::string& description = "",
        SaveCompletion onLateCompletion = {}
    );

    /// Overwrite an existing user preset with current state
    /// Factory presets cannot be overwritten. Return value and @p onLateCompletion as for savePreset.
    bool overwritePreset(const PresetInfo& preset, SaveCompletion onLateCompletion = {});

    /// True while a save waits for the processor's state reply.
    bool hasPendingSave() const { return pendingSave_.has_value(); }

    /// The processor's reply to the request @p requestId (preset_state_transport.h, forwardStateBytes). Finishes the
    /// pending save it belongs to; a reply to any other request is dropped.
    void onStateBytes(std::uint32_t requestId, const void* data, std::size_t size);

    /// Fails a pending save whose reply is older than kStateReplyTimeout. The waiting UI calls it from a timer.
    void pollPendingSave();
    void pollPendingSave(std::chrono::steady_clock::time_point now);

    /// Drops a pending save: a later reply writes nothing and nobody is told.
    void cancelPendingSave() { pendingSave_.reset(); }

    /// Delete a user preset
    /// Factory presets cannot be deleted
    bool deletePreset(const PresetInfo& preset);

    /// Import a preset from external location
    bool importPreset(const std::filesystem::path& sourcePath);

    // ==========================================================================
    // Directory Access
    // ==========================================================================

    /// Get user preset directory path (creates if needed)
    std::filesystem::path getUserPresetDirectory() const;

    /// Get factory preset directory path
    std::filesystem::path getFactoryPresetDirectory() const;

    // ==========================================================================
    // Validation
    // ==========================================================================

    /// Validate preset name for filesystem compatibility
    static bool isValidPresetName(const std::string& name);

    /// Get last error message
    std::string getLastError() const { return lastError_; }

    /// Set callback for obtaining component state stream
    void setStateProvider(StateProvider provider) { stateProvider_ = std::move(provider); }

    /// Set the processor state request (used instead of a state provider when set)
    void setStateRequester(StateRequester requester) { stateRequester_ = std::move(requester); }

    /// Set callback for loading component state with host notification
    void setLoadProvider(LoadProvider provider) { loadProvider_ = std::move(provider); }

    /// Get the configuration
    const PresetManagerConfig& getConfig() const { return config_; }

private:
    /// A save waiting for the processor's state reply.
    struct PendingSave {
        std::uint32_t requestId = 0;
        std::filesystem::path target;
        std::string xml;
        std::string failureMessage;
        std::chrono::steady_clock::time_point started;
        SaveCompletion completion;
    };

    PresetManagerConfig config_;
    StateProvider stateProvider_;
    StateRequester stateRequester_;
    LoadProvider loadProvider_;
    PresetList cachedPresets_;
    std::string lastError_;
    std::filesystem::path userDirOverride_;
    std::filesystem::path factoryDirOverride_;
    std::optional<PendingSave> pendingSave_;
    bool requestInFlight_ = false;      // true while stateRequester_ runs: a reply inside it is not late
    bool replyInsideRequestOk_ = false;  // the outcome of such a reply

    /// Gets the component state (requester or provider), then writes the preset at @p target.
    bool saveWithComponentState(const std::filesystem::path& target, std::string xml, const char* failureMessage,
                                SaveCompletion onLateCompletion);

    /// Writes the preset at @p target via a temporary file; on failure leaves @p target untouched and sets lastError_.
    bool writePresetFile(const std::filesystem::path& target, const std::string& xml,
                         Steinberg::IBStream& componentStream, const char* failureMessage);

    // Scanning helpers
    void scanDirectory(const std::filesystem::path& dir, bool isFactory);
    PresetInfo parsePresetFile(const std::filesystem::path& path, bool isFactory) const;

    // Metadata helpers
    static bool writeMetadata(const std::filesystem::path& path, const PresetInfo& info);
    static bool readMetadata(const std::filesystem::path& path, PresetInfo& info);
};

} // namespace Krate::Plugins
