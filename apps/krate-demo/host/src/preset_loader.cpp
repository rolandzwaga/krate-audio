// Krate Demo host: preset.load (plan §3.18; FR-062, SC-012).
// Docs (read 2026-12-17):
//   GetFileAttributesW   https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfileattributesw
//   WideCharToMultiByte  https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-widechartomultibyte
//   CompareStringOrdinal https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-comparestringordinal
//
// The state calls: PresetFile::loadPreset (vstpresetfile.cpp:122-156) takes the raw IComponent* and IEditController*
// and calls their setState / setComponentState itself, past the one call wrapper (plan §3.16, PD10: every component
// and controller state call goes through PluginComponentCalls / PluginUiCalls, logged with its thread), and
// PluginSession exposes no controller pointer. So the host runs loadPreset's own steps over the chunk list it has
// already read and checked, with loadPreset's own acceptance (verify: kResultOk or kNotImplemented, :53-56): the
// component chunk to IComponent::setState (:142-143, :468-477), the same chunk to the controller's setComponentState
// (:148, :480-490), the controller chunk, when present, to the controller's setState (:152, :520-527, an empty chunk
// accepted), each through a ReadOnlyBStream over the chunk (vstpresetfile.h:238-243) as those restore functions build
// it. Nothing is written. The state captured before the first of those calls (captureState) is applied again when a
// later one refuses (FR-062 "leave the state unchanged"), which loadPreset does not do.
#include "preset_loader.h"

#include "plugin_session.h"
#include "plugin_ui_calls.h"
#include "state_blob.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/smartpointer.h"
#include "public.sdk/source/vst/vstpresetfile.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Krate::DemoHost {

namespace {

using Steinberg::IPtr;
using Steinberg::tresult;
using Steinberg::Vst::PresetFile;
using Steinberg::Vst::ReadOnlyBStream;

constexpr std::wstring_view kPresetExtension = L".vstpreset";

// PresetFile's verify (vstpresetfile.cpp:53-56).
bool accepted(tresult result) noexcept
{
    return result == Steinberg::kResultOk || result == Steinberg::kNotImplemented;
}

Outcome<nlohmann::json> refused(std::string_view reason, std::string message)
{
    HostError error{.name = HostErrorName::PresetRefused, .message = std::move(message), .path = "/params/path"};
    error.data["reason"] = std::string(reason);
    return Outcome<nlohmann::json>::failure(std::move(error));
}

bool hasPresetExtension(const std::filesystem::path& path)
{
    const std::wstring& text = path.native();
    if (text.size() < kPresetExtension.size())
        return false;
    const std::wstring_view tail = std::wstring_view(text).substr(text.size() - kPresetExtension.size());
    return CompareStringOrdinal(tail.data(), static_cast<int>(tail.size()), kPresetExtension.data(),
                                static_cast<int>(kPresetExtension.size()), TRUE) == CSTR_EQUAL;
}

// FileStream::open takes a char* path for fopen (vstpresetfile.cpp:664-666), read in the process's ANSI code page;
// nullopt when the path has a character that code page cannot carry (fopen could not open it). With the system code
// page set to UTF-8 (GetACP() == CP_UTF8) the flags and lpUsedDefaultChar must be 0 / null (WideCharToMultiByte's
// remarks) and every path converts.
std::optional<std::string> ansiPath(const std::filesystem::path& path)
{
    const std::wstring& wide = path.native();
    if (wide.empty())
        return std::string{};
    const bool utf8 = GetACP() == CP_UTF8;
    const DWORD flags = utf8 ? 0 : WC_NO_BEST_FIT_CHARS;
    BOOL usedDefault = FALSE;
    BOOL* const usedDefaultOut = utf8 ? nullptr : &usedDefault;
    const int length = static_cast<int>(wide.size());
    const int size = WideCharToMultiByte(CP_ACP, flags, wide.data(), length, nullptr, 0, nullptr, usedDefaultOut);
    if (size <= 0 || usedDefault != FALSE)
        return std::nullopt;
    std::string out(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_ACP, flags, wide.data(), length, out.data(), size, nullptr, usedDefaultOut) != size ||
        usedDefault != FALSE)
        return std::nullopt;
    return out;
}

// After a failed open: absent (the file or a directory on its path does not exist) or there but not readable.
bool fileAbsent(const std::filesystem::path& path)
{
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
        return false;
    const DWORD error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

IPtr<ReadOnlyBStream> chunkStream(Steinberg::IBStream* source, const PresetFile::Entry& entry)
{
    return Steinberg::owned(new ReadOnlyBStream(source, entry.offset, entry.size));
}

} // namespace

Outcome<nlohmann::json> loadPresetFile(PluginSession& session, const std::filesystem::path& path)
{
    const LoadedClass* loaded = session.loadedClass();
    if (!session.loaded() || loaded == nullptr || session.component() == nullptr)
        return Outcome<nlohmann::json>::failure(HostError{.name = HostErrorName::NoPluginLoaded,
                                                          .message = "no plugin is loaded", .path = ""});

    if (!hasPresetExtension(path))
        return refused("not_vstpreset", "the path does not end in .vstpreset");

    const std::optional<std::string> narrow = ansiPath(path);
    IPtr<Steinberg::IBStream> stream;
    if (narrow.has_value())
        stream = Steinberg::owned(Steinberg::Vst::FileStream::open(narrow->c_str(), "rb"));
    if (!stream) {
        if (fileAbsent(path))
            return refused("missing", "the preset file does not exist");
        return refused("unreadable", narrow.has_value() ? "the preset file cannot be opened for reading"
                                                        : "the preset path cannot be passed to fopen (ANSI code page)");
    }

    PresetFile preset(stream);
    if (!preset.readChunkList())
        return refused("load_failed", "the preset's chunk list does not read");

    const Steinberg::FUID loadedId = Steinberg::FUID::fromTUID(loaded->info.ID().data());
    if (preset.getClassID() != loadedId)
        return refused("foreign_class", "the preset belongs to another class than the loaded one");

    // :468-471: no component chunk fails the load.
    const PresetFile::Entry* componentChunk = preset.getEntry(Steinberg::Vst::kComponentState);
    if (componentChunk == nullptr)
        return refused("load_failed", "the preset has no component state");

    // FR-062 "leave the state unchanged": the state before the first state call, restored when a later call refuses
    // (a plugin without component state has nothing to restore).
    const Outcome<StateBlobs> saved = captureState(session);
    const auto failed = [&session, &saved](std::string message) {
        if (saved.ok() && !saved.value->component.empty())
            (void)applyState(session, *saved.value);
        return refused("load_failed", std::move(message));
    };
    {
        PluginComponentCalls componentCalls(session.component());
        const tresult result = componentCalls.setState(chunkStream(stream, *componentChunk));
        if (!accepted(result))
            return failed("IComponent::setState answered " + std::to_string(result));
    }

    PluginUiCalls& uiCalls = session.ui();
    {
        const tresult result = uiCalls.setComponentState(chunkStream(stream, *componentChunk));
        if (!accepted(result))
            return failed("IEditController::setComponentState answered " + std::to_string(result));
    }
    if (const PresetFile::Entry* controllerChunk = preset.getEntry(Steinberg::Vst::kControllerState);
        controllerChunk != nullptr) {
        const tresult result = uiCalls.setControllerState(chunkStream(stream, *controllerChunk));
        if (!accepted(result) && controllerChunk->size != 0)
            return failed("IEditController::setState answered " + std::to_string(result));
    }

    return Outcome<nlohmann::json>::success(nlohmann::json{{"loaded", true}});
}

} // namespace Krate::DemoHost
