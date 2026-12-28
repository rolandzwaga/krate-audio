// Krate Demo host: component and controller state (plan §3.18; FR-063 to FR-066, FR-144, DS4).
// Every IComponent / IEditController state call goes through PluginComponentCalls / PluginUiCalls (plan §3.16, PD10).
// Base64: RFC 4648 §4 (https://www.rfc-editor.org/rfc/rfc4648#section-4), the standard alphabet with '=' padding, as
// common.schema.json `base64` (^[A-Za-z0-9+/]*={0,2}$) requires. SHA-256: sha256Hex (session_env.h, BCryptHash).
#include "state_blob.h"

#include "plugin_session.h"
#include "plugin_ui_calls.h"
#include "session_env.h"

#include "pluginterfaces/base/smartpointer.h"
#include "public.sdk/source/common/memorystream.h"

#include <array>
#include <cstdint>
#include <string>
#include <utility>

namespace Krate::DemoHost {

namespace {

using Steinberg::IPtr;
using Steinberg::MemoryStream;
using Steinberg::tresult;

constexpr std::string_view kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr std::uint8_t kInvalid = 0xFF;

constexpr std::array<std::uint8_t, 256> makeDecodeTable()
{
    std::array<std::uint8_t, 256> table{};
    table.fill(kInvalid);
    for (std::size_t i = 0; i < kAlphabet.size(); ++i)
        table[static_cast<unsigned char>(kAlphabet[i])] = static_cast<std::uint8_t>(i);
    return table;
}
constexpr std::array<std::uint8_t, 256> kDecode = makeDecodeTable();

// PresetFile's verify (vstpresetfile.cpp:53-56): kNotImplemented is a plugin with no state of that kind (the SDK's
// defaults: Component::getState / setState, vstcomponent.cpp:159-168; EditController::setComponentState / setState /
// getState, vsteditcontroller.cpp:54-69), whose blob is empty.
bool accepted(tresult result) noexcept
{
    return result == Steinberg::kResultOk || result == Steinberg::kNotImplemented;
}

HostError stateError(HostErrorName name, std::string message, std::string path)
{
    return HostError{.name = name, .message = std::move(message), .path = std::move(path)};
}

// The bytes written, sized by a seek to the end (MemoryStream::seek, memorystream.cpp:134-157; its getSize shares a
// name with IPlugView::getSize, which the host-source rules keep to plugin_ui_calls.cpp).
std::vector<std::byte> bytesOf(MemoryStream& stream)
{
    Steinberg::int64 end = 0;
    if (stream.seek(0, Steinberg::IBStream::kIBSeekEnd, &end) != Steinberg::kResultOk || end <= 0)
        return {};
    const auto size = static_cast<std::size_t>(end);
    const auto* data = reinterpret_cast<const std::byte*>(stream.getData());
    if (data == nullptr || size == 0)
        return {};
    return {data, data + size};
}

// A stream over a copy of `blob` (MemoryStream reads non-const memory; the copy keeps the caller's bytes untouched).
struct BlobStream {
    std::vector<std::byte> bytes;
    IPtr<MemoryStream> stream;

    explicit BlobStream(std::span<const std::byte> blob)
        : bytes(blob.begin(), blob.end()),
          stream(Steinberg::owned(new MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()))))
    {
    }
};

} // namespace

Outcome<StateBlobs> captureState(PluginSession& session)
{
    if (!session.loaded() || session.component() == nullptr)
        return Outcome<StateBlobs>::failure(stateError(HostErrorName::NoPluginLoaded, "no plugin is loaded", ""));

    StateBlobs blobs;
    {
        const IPtr<MemoryStream> stream = Steinberg::owned(new MemoryStream());
        PluginComponentCalls componentCalls(session.component());
        const tresult result = componentCalls.getState(stream);
        if (!accepted(result)) {
            return Outcome<StateBlobs>::failure(stateError(
                HostErrorName::Unsupported, "IComponent::getState answered " + std::to_string(result), ""));
        }
        if (result == Steinberg::kResultOk)
            blobs.component = bytesOf(*stream);
    }
    {
        const IPtr<MemoryStream> stream = Steinberg::owned(new MemoryStream());
        PluginUiCalls& uiCalls = session.ui();
        const tresult result = uiCalls.getControllerState(stream);
        if (!accepted(result)) {
            return Outcome<StateBlobs>::failure(stateError(
                HostErrorName::Unsupported, "IEditController::getState answered " + std::to_string(result), ""));
        }
        if (result == Steinberg::kResultOk)
            blobs.controller = bytesOf(*stream);
    }
    return Outcome<StateBlobs>::success(std::move(blobs));
}

Outcome<void> applyState(PluginSession& session, const StateBlobs& blobs)
{
    if (!session.loaded() || session.component() == nullptr)
        return Outcome<void>::failure(stateError(HostErrorName::NoPluginLoaded, "no plugin is loaded", ""));

    {
        const BlobStream source(blobs.component);
        PluginComponentCalls componentCalls(session.component());
        const tresult result = componentCalls.setState(source.stream);
        if (!accepted(result)) {
            return Outcome<void>::failure(stateError(HostErrorName::Unsupported,
                                                     "IComponent::setState answered " + std::to_string(result),
                                                     "/params/component"));
        }
    }
    PluginUiCalls& uiCalls = session.ui();
    {
        // The same component bytes to the controller (FR-064).
        const BlobStream source(blobs.component);
        const tresult result = uiCalls.setComponentState(source.stream);
        if (!accepted(result)) {
            return Outcome<void>::failure(stateError(HostErrorName::Unsupported,
                                                     "IEditController::setComponentState answered " +
                                                         std::to_string(result),
                                                     "/params/component"));
        }
    }
    {
        // Controller-only state; an empty blob is accepted whatever the answer, as PresetFile::restoreControllerState
        // accepts an empty chunk (vstpresetfile.cpp:520-527).
        const BlobStream source(blobs.controller);
        const tresult result = uiCalls.setControllerState(source.stream);
        if (!accepted(result) && !blobs.controller.empty()) {
            return Outcome<void>::failure(stateError(HostErrorName::Unsupported,
                                                     "IEditController::setState answered " + std::to_string(result),
                                                     "/params/controller"));
        }
    }
    return Outcome<void>::success();
}

nlohmann::json blobJson(std::span<const std::byte> blob)
{
    return {{"base64", base64Encode(blob)}, {"sha256", sha256Hex(blob)}, {"bytes", blob.size()}};
}

std::string base64Encode(std::span<const std::byte> bytes)
{
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    std::size_t i = 0;
    for (; i + 3 <= bytes.size(); i += 3) {
        const auto triple = (std::to_integer<std::uint32_t>(bytes[i]) << 16) |
                            (std::to_integer<std::uint32_t>(bytes[i + 1]) << 8) |
                            std::to_integer<std::uint32_t>(bytes[i + 2]);
        out.push_back(kAlphabet[(triple >> 18) & 0x3F]);
        out.push_back(kAlphabet[(triple >> 12) & 0x3F]);
        out.push_back(kAlphabet[(triple >> 6) & 0x3F]);
        out.push_back(kAlphabet[triple & 0x3F]);
    }
    const std::size_t rest = bytes.size() - i;
    if (rest == 1) {
        const auto value = std::to_integer<std::uint32_t>(bytes[i]) << 16;
        out.push_back(kAlphabet[(value >> 18) & 0x3F]);
        out.push_back(kAlphabet[(value >> 12) & 0x3F]);
        out.append("==");
    } else if (rest == 2) {
        const auto value =
            (std::to_integer<std::uint32_t>(bytes[i]) << 16) | (std::to_integer<std::uint32_t>(bytes[i + 1]) << 8);
        out.push_back(kAlphabet[(value >> 18) & 0x3F]);
        out.push_back(kAlphabet[(value >> 12) & 0x3F]);
        out.push_back(kAlphabet[(value >> 6) & 0x3F]);
        out.push_back('=');
    }
    return out;
}

std::optional<std::vector<std::byte>> base64Decode(std::string_view text)
{
    // Canonical padded form only: a length that is a multiple of 4, '=' only as the last one or two characters.
    if (text.size() % 4 != 0)
        return std::nullopt;
    std::size_t padding = 0;
    if (!text.empty() && text.back() == '=')
        padding = (text.size() >= 2 && text[text.size() - 2] == '=') ? 2 : 1;

    std::vector<std::byte> out;
    out.reserve((text.size() / 4) * 3);
    for (std::size_t i = 0; i < text.size(); i += 4) {
        const bool lastQuad = i + 4 == text.size();
        const std::size_t padHere = lastQuad ? padding : 0;
        std::uint32_t quad = 0;
        for (std::size_t k = 0; k < 4; ++k) {
            std::uint8_t value = 0;
            if (k < 4 - padHere) {
                value = kDecode[static_cast<unsigned char>(text[i + k])];
                if (value == kInvalid)
                    return std::nullopt;
            }
            quad = (quad << 6) | value;
        }
        out.push_back(static_cast<std::byte>((quad >> 16) & 0xFF));
        if (padHere < 2)
            out.push_back(static_cast<std::byte>((quad >> 8) & 0xFF));
        if (padHere < 1)
            out.push_back(static_cast<std::byte>(quad & 0xFF));
    }
    return out;
}

} // namespace Krate::DemoHost
