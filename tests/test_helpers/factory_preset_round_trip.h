#pragma once

// ==============================================================================
// Factory preset round trip: a shipped preset's component state, loaded into the
// real Processor, must come back from getState byte for byte.
// ==============================================================================
// The stopgap for the hand-written factory preset generators (state-path audit
// F4, fix plan T4.1): a generator that drifts from Processor::getState writes
// presets the processor reads differently from how it would save them. The
// shipped files are the generators' output (byte-identical when the plan was
// written), so checking them checks the generators.

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstpresetfile.h"

#include <algorithm>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

namespace Krate::TestSupport {

/// Every .vstpreset under `root`, sorted, so a failure names the same file on every OS.
[[nodiscard]] inline std::vector<std::filesystem::path> findFactoryPresets(const std::filesystem::path& root) {
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (entry.is_regular_file() && entry.path().extension() == ".vstpreset") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

/// The preset file's component-state ("Comp") chunk; empty if the file or the chunk cannot be read.
[[nodiscard]] inline std::vector<char> readComponentChunk(const std::filesystem::path& file) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;
    IPtr<IBStream> stream = owned(FileStream::open(file.string().c_str(), "rb"));
    if (stream == nullptr) {
        return {};
    }
    PresetFile preset(stream);
    if (!preset.readChunkList()) {
        return {};
    }
    const PresetFile::Entry* entry = preset.getEntry(kComponentState);
    if (entry == nullptr || entry->size <= 0) {
        return {};
    }
    std::vector<char> bytes(static_cast<size_t>(entry->size));
    int32 read = 0;
    if (stream->seek(entry->offset, IBStream::kIBSeekSet, nullptr) != kResultOk ||
        stream->read(bytes.data(), static_cast<int32>(bytes.size()), &read) != kResultOk ||
        read != static_cast<int32>(bytes.size())) {
        return {};
    }
    return bytes;
}

/// What a fresh, initialized `ProcessorT` returns from getState after setState(`bytes`).
/// `setStateOk` reports whether setState accepted the stream.
template <typename ProcessorT>
[[nodiscard]] std::vector<char> roundTripThroughProcessor(const std::vector<char>& bytes, bool& setStateOk) {
    using namespace Steinberg;
    ProcessorT processor;
    setStateOk = false;
    if (processor.initialize(nullptr) != kResultOk) {
        return {};
    }
    std::vector<char> in(bytes);
    MemoryStream loadStream(in.data(), static_cast<TSize>(in.size()));
    setStateOk = processor.setState(&loadStream) == kResultOk;

    MemoryStream saveStream;
    std::vector<char> out;
    if (processor.getState(&saveStream) == kResultOk) {
        int64 size = 0;
        saveStream.seek(0, IBStream::kIBSeekEnd, &size);
        out.assign(saveStream.getData(), saveStream.getData() + size);
    }
    processor.terminate();
    return out;
}

/// "" when equal; otherwise the sizes and the first differing offset.
[[nodiscard]] inline std::string describeFirstDifference(const std::vector<char>& expected,
                                                         const std::vector<char>& actual) {
    if (expected == actual) {
        return {};
    }
    const auto [e, a] = std::mismatch(expected.begin(), expected.end(), actual.begin(), actual.end());
    const auto offset = static_cast<size_t>(e - expected.begin());
    std::ostringstream text;
    text << "preset " << expected.size() << " bytes, getState " << actual.size() << " bytes, first difference at offset "
         << offset;
    if (e != expected.end() && a != actual.end()) {
        text << std::hex << " (preset 0x" << (static_cast<unsigned>(*e) & 0xFFu) << ", getState 0x"
             << (static_cast<unsigned>(*a) & 0xFFu) << ")" << std::dec;
    }
    if (expected.size() == actual.size()) {
        size_t differing = 0;
        size_t last = offset;
        for (size_t i = offset; i < expected.size(); ++i) {
            if (expected[i] != actual[i]) {
                ++differing;
                last = i;
            }
        }
        text << ", " << differing << " bytes differ, the last at offset " << last;
    }
    return text.str();
}

}  // namespace Krate::TestSupport
