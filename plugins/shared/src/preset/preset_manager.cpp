#include "preset_manager.h"
#include "preset_state_transport.h"
#include "../platform/preset_paths.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstpresetfile.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <cctype>
#include <ranges>
#include <sstream>
#include <utility>

namespace Krate::Plugins {

namespace {

/// "<what>: N bytes (the limit is M bytes, 16 MiB)": the error a refused over-cap preset save or load shows.
std::string stateTooLargeError(const char* what, std::uint64_t bytes) {
    return std::string(what) + ": " + std::to_string(bytes) + " bytes (the limit is " +
           std::to_string(kMaxPresetStateBytes) + " bytes, " + std::to_string(kMaxPresetStateBytes / (std::size_t{1024} * 1024)) +
           " MiB)";
}

// FR-065: the five XML entities, so a description round-trips through the Info chunk's Comment attribute.
std::string xmlEscapeAttribute(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::string xmlUnescapeAttribute(const std::string& text) {
    static constexpr std::pair<const char*, char> kEntities[] = {
        {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        bool replaced = false;
        if (text[i] == '&') {
            for (const auto& [entity, ch] : kEntities) {
                const std::string_view e(entity);
                if (text.compare(i, e.size(), e) == 0) {
                    out += ch;
                    i += e.size();
                    replaced = true;
                    break;
                }
            }
        }
        if (!replaced) {
            out += text[i];
            ++i;
        }
    }
    return out;
}

// FR-065: the value of the Info chunk's Comment attribute, or empty when there is none.
std::string commentFromMetaXml(const std::string& xml) {
    const std::size_t attr = xml.find("id=\"Comment\"");
    if (attr == std::string::npos) {
        return {};
    }
    const std::size_t elementEnd = xml.find('>', attr);
    const std::size_t value = xml.find("value=\"", attr);
    if (value == std::string::npos || (elementEnd != std::string::npos && value > elementEnd)) {
        return {};
    }
    const std::size_t begin = value + 7;
    const std::size_t end = xml.find('"', begin);
    if (end == std::string::npos) {
        return {};
    }
    return xmlUnescapeAttribute(xml.substr(begin, end - begin));
}

constexpr Steinberg::int32 kMaxMetaInfoBytes = 1 << 20;  // a larger Info chunk is malformed; nothing is read

/// A state request ID unique across every manager in the process (Membrum runs two on one controller), never 0.
std::uint32_t nextStateRequestId() {
    // editor-window-ok: the ids must differ in the whole process
    static std::atomic<std::uint32_t> counter{0};
    std::uint32_t id = counter.fetch_add(1, std::memory_order_relaxed) + 1;
    if (id == 0) {
        id = counter.fetch_add(1, std::memory_order_relaxed) + 1;
    }
    return id;
}

}  // namespace

PresetManager::PresetManager(
    PresetManagerConfig config,
    std::filesystem::path userDirOverride,
    std::filesystem::path factoryDirOverride
)
    : config_(std::move(config))
    , userDirOverride_(std::move(userDirOverride))
    , factoryDirOverride_(std::move(factoryDirOverride))
{
}

PresetManager::~PresetManager() = default;

// =============================================================================
// Scanning
// =============================================================================

PresetManager::PresetList PresetManager::scanPresets() {
    cachedPresets_.clear();

    // Scan user presets
    auto userDir = getUserPresetDirectory();
    if (!userDir.empty() && std::filesystem::exists(userDir)) {
        scanDirectory(userDir, false);
    }

    // Scan factory presets
    auto factoryDir = getFactoryPresetDirectory();
    if (!factoryDir.empty() && std::filesystem::exists(factoryDir)) {
        scanDirectory(factoryDir, true);
    }

    // Sort by name
    std::sort(cachedPresets_.begin(), cachedPresets_.end());

    return cachedPresets_;
}

void PresetManager::scanDirectory(const std::filesystem::path& dir, bool isFactory) {
    namespace fs = std::filesystem;
    std::error_code ec;

    for (const auto& entry : fs::recursive_directory_iterator(dir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".vstpreset") {
            auto info = parsePresetFile(entry.path(), isFactory);
            if (info.isValid()) {
                cachedPresets_.push_back(std::move(info));
            }
        }
    }
}

PresetInfo PresetManager::parsePresetFile(const std::filesystem::path& path, bool isFactory) const {
    PresetInfo info;
    info.path = path;
    info.isFactory = isFactory;

    // Extract name from filename (without extension)
    info.name = path.stem().string();

    // Try to read metadata from preset file
    readMetadata(path, info);

    // Get parent directory for category and subcategory
    auto parent = path.parent_path();
    std::string parentName;
    if (parent.has_filename()) {
        parentName = parent.filename().string();
    }

    // If no category from metadata, use parent directory name
    if (info.category.empty()) {
        info.category = parentName;
    }

    // Derive subcategory from parent directory name
    // Check if parent directory matches any configured subcategory name
    for (const auto& subcatName : config_.subcategoryNames) {
        if (parentName == subcatName) {
            info.subcategory = subcatName;
            break;
        }
    }
    // If no match found, subcategory remains empty

    return info;
}

PresetManager::PresetList PresetManager::getPresetsForSubcategory(const std::string& subcategory) const {
    if (subcategory.empty()) {
        // Empty = "All" filter - return all presets
        return cachedPresets_;
    }

    PresetList filtered;
    for (const auto& preset : cachedPresets_) {
        if (preset.subcategory == subcategory) {
            filtered.push_back(preset);
        }
    }
    return filtered;
}

PresetManager::PresetList PresetManager::searchPresets(std::string_view query) const {
    if (query.empty()) {
        return cachedPresets_;
    }

    PresetList results;

    // Convert query to lowercase
    std::string lowerQuery(query);
    std::transform(lowerQuery.begin(), lowerQuery.end(), lowerQuery.begin(),
        [](unsigned char c) { return std::tolower(c); });

    for (const auto& preset : cachedPresets_) {
        // Convert name to lowercase for comparison
        std::string lowerName = preset.name;
        std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
            [](unsigned char c) { return std::tolower(c); });

        if (lowerName.find(lowerQuery) != std::string::npos) {
            results.push_back(preset);
        }
    }

    return results;
}

// =============================================================================
// Load/Save
// =============================================================================

bool PresetManager::loadPreset(const PresetInfo& preset) {
    if (!preset.isValid()) {
        lastError_ = "Invalid preset info";
        return false;
    }

    if (!loadProvider_) {
        lastError_ = "No load provider available";
        return false;
    }

    if (!std::filesystem::exists(preset.path)) {
        lastError_ = "Preset file not found: " + preset.path.string();
        return false;
    }

    // Open file stream for reading
    auto *stream = Steinberg::Vst::FileStream::open(preset.path.string().c_str(), "rb");
    if (!stream) {
        lastError_ = "Failed to open preset file: " + preset.path.string();
        return false;
    }

    bool success = false;

    {
        // Use PresetFile to parse the preset and extract component state
        Steinberg::Vst::PresetFile presetFile(stream);
        bool chunkListOk = presetFile.readChunkList();
        bool seekOk = chunkListOk && presetFile.seekToComponentState();

        if (seekOk) {
            // Get the entry for component state chunk
            const auto* entry = presetFile.getEntry(Steinberg::Vst::kComponentState);
            if (entry && std::cmp_greater(entry->size, kMaxPresetStateBytes)) {
                // Refused before a byte of it is read: nothing reaches the load provider or the processor.
                lastError_ = stateTooLargeError("Preset state too large", static_cast<std::uint64_t>(entry->size));
            } else if (entry) {
                // Create a read-only stream for just the component state chunk
                auto componentStream = Steinberg::owned(
                    new Steinberg::Vst::ReadOnlyBStream(stream, entry->offset, entry->size));
                success = loadProvider_(componentStream, preset);
                if (!success) {
                    lastError_ = "Load provider failed to apply preset state";
                }
            } else {
                lastError_ = "Preset file missing component state chunk";
            }
        } else if (!chunkListOk) {
            lastError_ = "Failed to read preset chunk list";
        } else {
            lastError_ = "Failed to seek to component state";
        }
    }

    stream->release();

    if (!success && lastError_.empty()) {
        lastError_ = "Failed to load preset data";
    }

    if (success) {
        lastError_.clear();
    }
    return success;
}

bool PresetManager::savePreset(
    const std::string& name,
    const std::string& subcategory,
    const std::string& description,
    SaveCompletion onLateCompletion
) {
    if (!isValidPresetName(name)) {
        lastError_ = "Invalid preset name";
        return false;
    }

    // Check if we have a way to get the component state
    if (!stateRequester_ && !stateProvider_) {
        lastError_ = "No state requester or state provider available";
        return false;
    }

    // Create preset directory structure
    auto userDir = getUserPresetDirectory();
    if (userDir.empty()) {
        lastError_ = "Could not access user preset directory";
        return false;
    }

    // Determine subdirectory from subcategory
    std::string subDir = subcategory;
    if (subDir.empty() && !config_.subcategoryNames.empty()) {
        subDir = config_.subcategoryNames[0];
    }

    auto targetDir = userDir / subDir;
    Platform::ensureDirectoryExists(targetDir);

    // Create full path
    auto presetPath = targetDir / (name + ".vstpreset");

    // Build metadata XML using config
    std::ostringstream xml;
    xml << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    xml << "<MetaInfo>\n";
    xml << "  <Attr id=\"MediaType\" value=\"VstPreset\" type=\"string\"/>\n";
    xml << R"(  <Attr id="PlugInName" value=")" << config_.pluginName << "\" type=\"string\"/>\n";
    xml << R"(  <Attr id="PlugInCategory" value=")" << config_.pluginCategoryDesc << "\" type=\"string\"/>\n";
    xml << R"(  <Attr id="Name" value=")" << name << "\" type=\"string\"/>\n";
    xml << R"(  <Attr id="MusicalCategory" value=")" << subcategory << "\" type=\"string\"/>\n";
    xml << R"(  <Attr id="MusicalInstrument" value=")" << subDir << "\" type=\"string\"/>\n";
    if (!description.empty()) {
        xml << R"(  <Attr id="Comment" value=")" << xmlEscapeAttribute(description) << "\" type=\"string\"/>\n";
    }
    xml << "</MetaInfo>\n";

    return saveWithComponentState(presetPath, xml.str(), "Failed to save preset data", std::move(onLateCompletion));
}

// T1: with a state requester the bytes come from the processor's own getState, by message. A reply inside the request
// (the usual case) finishes the save here; a later one finishes it in onStateBytes. Either way, nothing touches the
// target until the bytes are in hand (T0).
bool PresetManager::saveWithComponentState(const std::filesystem::path& target, std::string xml,
                                           const char* failureMessage, SaveCompletion onLateCompletion) {
    if (pendingSave_) {
        lastError_ = "A preset save is still waiting for the processor";
        return false;
    }

    if (stateRequester_) {
        const std::uint32_t requestId = nextStateRequestId();
        pendingSave_ = PendingSave{.requestId = requestId,
                                   .target = target,
                                   .xml = std::move(xml),
                                   .failureMessage = failureMessage,
                                   .started = std::chrono::steady_clock::now(),
                                   .completion = std::move(onLateCompletion)};
        requestInFlight_ = true;
        replyInsideRequestOk_ = false;
        const bool sent = stateRequester_(requestId);
        requestInFlight_ = false;

        if (!pendingSave_ || pendingSave_->requestId != requestId) {
            return replyInsideRequestOk_;  // answered inside the request; lastError_ is already set
        }
        if (!sent) {
            pendingSave_.reset();
            lastError_ = "Could not get the processor's state";
            return false;
        }
        lastError_ = "Waiting for the processor's state";
        return false;
    }

    Steinberg::IBStream* componentStream = stateProvider_();
    if (componentStream == nullptr) {
        lastError_ = "Failed to obtain component state";
        return false;
    }
    const bool written = writePresetFile(target, xml, *componentStream, failureMessage);
    componentStream->release();
    if (written) {
        lastError_.clear();
    }
    return written;
}

void PresetManager::onStateBytes(std::uint32_t requestId, const void* data, std::size_t size) {
    if (!pendingSave_ || pendingSave_->requestId != requestId) {
        return;  // a reply to a request this manager did not make, or one that timed out or was cancelled
    }
    PendingSave pending = std::move(*pendingSave_);
    pendingSave_.reset();

    bool written = false;
    if (data == nullptr || size == 0) {
        lastError_ = "The processor returned an empty state";  // never an empty preset (F9)
    } else {
        auto componentStream = Steinberg::owned(new Steinberg::MemoryStream());
        std::vector<char> bytes(static_cast<const char*>(data), static_cast<const char*>(data) + size);
        Steinberg::int32 copied = 0;
        componentStream->write(bytes.data(), static_cast<Steinberg::int32>(bytes.size()), &copied);
        componentStream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        written = writePresetFile(pending.target, pending.xml, *componentStream, pending.failureMessage.c_str());
        if (written) {
            lastError_.clear();
        }
    }

    if (requestInFlight_) {
        replyInsideRequestOk_ = written;  // savePreset / overwritePreset return it
        return;
    }
    if (pending.completion) {
        pending.completion(written);
    }
}

void PresetManager::pollPendingSave() {
    pollPendingSave(std::chrono::steady_clock::now());
}

void PresetManager::pollPendingSave(std::chrono::steady_clock::time_point now) {
    if (!pendingSave_ || now - pendingSave_->started < kStateReplyTimeout) {
        return;
    }
    SaveCompletion completion = std::move(pendingSave_->completion);
    pendingSave_.reset();
    lastError_ = "The processor did not answer the save request";
    if (completion) {
        completion(false);
    }
}

// T0 (F9): the component state is obtained before any file is opened, and the preset is written to a temporary file
// next to the target that replaces it only once it is complete. A failed save therefore leaves no file, and a failed
// overwrite leaves the old bytes as they were.
bool PresetManager::writePresetFile(const std::filesystem::path& target, const std::string& xml,
                                    Steinberg::IBStream& componentStream, const char* failureMessage) {
    // The browser never writes a preset it cannot load: an over-cap state is refused before any file is opened.
    Steinberg::int64 start = 0;
    Steinberg::int64 end = 0;
    if (componentStream.tell(&start) == Steinberg::kResultOk &&
        componentStream.seek(0, Steinberg::IBStream::kIBSeekEnd, &end) == Steinberg::kResultOk) {
        componentStream.seek(start, Steinberg::IBStream::kIBSeekSet, nullptr);
        if (end - start > static_cast<Steinberg::int64>(kMaxPresetStateBytes)) {
            lastError_ = stateTooLargeError("State too large for a preset", static_cast<std::uint64_t>(end - start));
            return false;
        }
    }

    std::filesystem::path tempPath = target;
    tempPath += ".tmp";  // ".tmp" extension: the scan lists only ".vstpreset" files

    auto* stream = Steinberg::Vst::FileStream::open(tempPath.string().c_str(), "wb");
    if (stream == nullptr) {
        lastError_ = "Failed to create preset file: " + tempPath.string();
        return false;
    }

    bool success = Steinberg::Vst::PresetFile::savePreset(
        stream,
        config_.processorUID,
        &componentStream,
        nullptr,  // No controller stream needed
        xml.c_str(),
        static_cast<Steinberg::int32>(xml.size())
    );
    stream->release();  // closes the file, so the rename below can replace the target

    std::error_code ec;
    if (success) {
        std::filesystem::rename(tempPath, target, ec);
        success = !ec;
    }
    if (!success) {
        std::error_code removeEc;
        std::filesystem::remove(tempPath, removeEc);
        lastError_ = failureMessage;
        if (ec) {
            lastError_ += ": " + ec.message();
        }
        return false;
    }
    return true;
}

bool PresetManager::overwritePreset(const PresetInfo& preset, SaveCompletion onLateCompletion) {
    if (preset.isFactory) {
        lastError_ = "Cannot overwrite factory presets";
        return false;
    }

    if (preset.path.empty() || !std::filesystem::exists(preset.path)) {
        lastError_ = "Preset file not found";
        return false;
    }

    // Check if we have a way to get the component state
    if (!stateRequester_ && !stateProvider_) {
        lastError_ = "No state requester or state provider available";
        return false;
    }

    // Build metadata XML (preserve existing metadata)
    std::ostringstream xml;
    xml << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    xml << "<MetaInfo>\n";
    xml << "  <Attr id=\"MediaType\" value=\"VstPreset\" type=\"string\"/>\n";
    xml << R"(  <Attr id="PlugInName" value=")" << config_.pluginName << "\" type=\"string\"/>\n";
    xml << R"(  <Attr id="PlugInCategory" value=")" << config_.pluginCategoryDesc << "\" type=\"string\"/>\n";
    xml << R"(  <Attr id="Name" value=")" << preset.name << "\" type=\"string\"/>\n";
    xml << R"(  <Attr id="MusicalCategory" value=")" << preset.category << "\" type=\"string\"/>\n";
    xml << R"(  <Attr id="MusicalInstrument" value=")" << preset.subcategory << "\" type=\"string\"/>\n";
    if (!preset.description.empty()) {
        xml << R"(  <Attr id="Comment" value=")" << xmlEscapeAttribute(preset.description) << "\" type=\"string\"/>\n";
    }
    xml << "</MetaInfo>\n";

    return saveWithComponentState(preset.path, xml.str(), "Failed to overwrite preset data",
                                  std::move(onLateCompletion));
}

bool PresetManager::deletePreset(const PresetInfo& preset) {
    if (preset.isFactory) {
        lastError_ = "Cannot delete factory presets";
        return false;
    }

    if (preset.path.empty() || !std::filesystem::exists(preset.path)) {
        lastError_ = "Preset file not found";
        return false;
    }

    std::error_code ec;
    if (!std::filesystem::remove(preset.path, ec)) {
        lastError_ = "Failed to delete preset: " + ec.message();
        return false;
    }

    lastError_.clear();
    return true;
}

bool PresetManager::importPreset(const std::filesystem::path& sourcePath) {
    if (!std::filesystem::exists(sourcePath)) {
        lastError_ = "Source file not found";
        return false;
    }

    if (sourcePath.extension() != ".vstpreset") {
        lastError_ = "Invalid preset file type";
        return false;
    }

    // Create destination path
    auto userDir = getUserPresetDirectory();
    Platform::ensureDirectoryExists(userDir);

    auto destPath = userDir / sourcePath.filename();

    std::error_code ec;
    if (!std::filesystem::copy_file(sourcePath, destPath,
            std::filesystem::copy_options::skip_existing, ec)) {
        lastError_ = "Failed to import preset: " + ec.message();
        return false;
    }

    lastError_.clear();
    return true;
}

// =============================================================================
// Directory Access
// =============================================================================

std::filesystem::path PresetManager::getUserPresetDirectory() const {
    if (!userDirOverride_.empty()) {
        Platform::ensureDirectoryExists(userDirOverride_);
        return userDirOverride_;
    }
    auto path = Platform::getUserPresetDirectory(config_.pluginName);
    Platform::ensureDirectoryExists(path);
    return path;
}

std::filesystem::path PresetManager::getFactoryPresetDirectory() const {
    if (!factoryDirOverride_.empty()) {
        return factoryDirOverride_;
    }
    return Platform::getFactoryPresetDirectory(config_.pluginName);
}

// =============================================================================
// Validation
// =============================================================================

bool PresetManager::isValidPresetName(const std::string& name) {
    if (name.empty() || name.length() > 255) {
        return false;
    }

    // Check for invalid filesystem characters
    const std::string kInvalidChars = "/\\:*?\"<>|";
    return std::ranges::none_of(name, [&kInvalidChars](char c) {
        return kInvalidChars.find(c) != std::string::npos;
    });
}

// =============================================================================
// Metadata Helpers
// =============================================================================

bool PresetManager::writeMetadata(const std::filesystem::path& /*path*/, const PresetInfo& /*info*/) {
    // TODO: Implement XML metadata writing
    return true;
}

// FR-065: reads only the Info chunk's Comment attribute into info.description. Name and category keep coming from
// the filename and folder (parsePresetFile), so no plugin's browser regroups. A missing, truncated or malformed
// chunk leaves the description empty.
bool PresetManager::readMetadata(const std::filesystem::path& path, PresetInfo& info) {
    auto* stream = Steinberg::Vst::FileStream::open(path.string().c_str(), "rb");
    if (stream == nullptr) {
        return false;
    }
    bool ok = false;
    {
        Steinberg::Vst::PresetFile file(stream);
        Steinberg::int32 size = 0;
        if (file.readChunkList() && file.readMetaInfo(nullptr, size) && size > 0 && size <= kMaxMetaInfoBytes) {
            std::string xml(static_cast<std::size_t>(size), '\0');
            Steinberg::int32 got = size;
            if (file.readMetaInfo(xml.data(), got) && got > 0 && got <= size) {
                xml.resize(static_cast<std::size_t>(got));
                info.description = commentFromMetaXml(xml);
                ok = true;
            }
        }
    }
    stream->release();
    return ok;
}

} // namespace Krate::Plugins
