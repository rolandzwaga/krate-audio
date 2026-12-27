// Krate Demo host: the host log (plan §3.10).
#include "host_log.h"

#include "host_clock.h"

#include <ios>
#include <string>
#include <utility>

namespace Krate::DemoHost {

namespace {

// The event name of a drained audio record (host_log.h, AudioLogKind).
const char* kindName(std::uint32_t kind) noexcept
{
    switch (static_cast<AudioLogKind>(kind)) {
    case kAudioLogBlock:
        return "block";
    case kAudioLogApplyParam:
        return "apply_param";
    case kAudioLogApplyNoteOn:
    case kAudioLogApplyNoteOff:
        return "apply_event";
    case kAudioLogLivePoint:
        return "live_point";
    case kAudioLogNoteUnmatched:
        return "note_unmatched";
    case kAudioLogPanic:
        return "panic";
    case kAudioLogApplySlate:
        return "apply_slate";
    case kAudioLogApplyController:
        return "apply_controller";
    case kAudioLogReturnController:
        return "return_controller";
    }
    return "unknown"; // unreachable for a valid enumerator
}

// One JSONL line ('\n' included). Invalid UTF-8 in a string is replaced, never thrown.
std::string formatLine(std::int64_t tNs, const char* thread, std::string_view event, nlohmann::json fields)
{
    nlohmann::json line = nlohmann::json::object();
    line["tNs"] = std::to_string(tNs);
    line["thread"] = thread;
    line["event"] = std::string(event);
    line["fields"] = std::move(fields);
    std::string text = line.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    text.push_back('\n');
    return text;
}

const char* controllerKindName(ControllerLogKind kind) noexcept
{
    switch (kind) {
    case ControllerLogKind::ControlChange:
        return "controlChange";
    case ControllerLogKind::PitchBend:
        return "pitchBend";
    case ControllerLogKind::ChannelPressure:
        return "channelPressure";
    case ControllerLogKind::ProgramChange:
        return "programChange";
    }
    return "unknown"; // unreachable: two bits, four kinds
}

// apply_controller and return_controller name their own members (specs/krate-demo-phase25 plan §3.5, FR-007), beside
// the run, block and uploadId of every record; the other kinds write the record's members.
nlohmann::json recordFields(const AudioLogRecord& record)
{
    if (record.kind == kAudioLogApplyController) {
        const ControllerLogFields midi = unpackControllerLog(record.transition);
        nlohmann::json fields{
            {"run", record.run},         {"block", record.block},
            {"uploadId", record.uploadId}, {"kind", controllerKindName(midi.kind)},
            {"channel", midi.channel},   {"number", midi.number},
            {"id", record.id},           {"value", record.v},
            {"scheduled", record.a},     {"applied", record.b},
            {"offset", record.offset},
        };
        if (midi.kind == ControllerLogKind::ControlChange)
            fields["controller"] = midi.controller;
        return fields;
    }
    if (record.kind == kAudioLogReturnController) {
        return nlohmann::json{
            {"run", record.run}, {"block", record.block}, {"uploadId", record.uploadId},
            {"id", record.id},   {"value", record.v},     {"sample", record.b},
        };
    }
    return nlohmann::json{
        {"kind", record.kind},   {"run", record.run},           {"block", record.block},
        {"a", record.a},         {"b", record.b},               {"v", record.v},
        {"id", record.id},       {"offset", record.offset},     {"uploadId", record.uploadId},
        {"transition", record.transition},
    };
}

} // namespace

HostLog::HostLog() : audioRing_(std::make_unique<SpscRing<AudioLogRecord>>(kAudioRingRecords)) {}

HostLog::~HostLog()
{
    try {
        close();
    } catch (...) { // NOLINT(bugprone-empty-catch): a failed final flush cannot be reported from a destructor
    }
}

bool HostLog::open(const std::filesystem::path& file)
{
    const sync::Lock lock(fileMutex_);
    if (file_.is_open())
        file_.close();
    file_.clear();
    file_.open(file, std::ios::binary | std::ios::out | std::ios::trunc);
    return file_.is_open() && file_.good();
}

void HostLog::close()
{
    const sync::Lock lock(fileMutex_);
    if (file_.is_open()) {
        file_.flush();
        file_.close();
    }
}

void HostLog::line(std::string_view event, nlohmann::json fields)
{
    const std::int64_t tNs = steadyNowNs();
    if (keepInMemory_ && event == "transition") {
        const sync::Lock lock(memoryMutex_);
        memoryTransitions_.push_back(fields);
    }
    const std::string text = formatLine(tNs, sync::roleName(sync::thisThreadRole()), event, std::move(fields));

    const sync::Lock lock(fileMutex_);
    if (!file_.is_open())
        return;
    file_.write(text.data(), static_cast<std::streamsize>(text.size()));
    file_.flush();
}

bool HostLog::pushAudio(const AudioLogRecord& record) noexcept
{
    if (audioRing_->tryPush(record))
        return true;
    droppedRecords_.fetch_add(1, std::memory_order_relaxed);
    return false;
}

std::vector<AudioLogRecord> HostLog::drainAudio()
{
    std::string batch;
    std::vector<AudioLogRecord> kept;
    std::vector<AudioLogRecord> handlerCallsOnAudio;
    // Only the records present now: a drain that chased the producer would never end while the audio thread outruns
    // it, and the writer would never reach the WAV ring (whose full ring then stalls and overflows the audio thread).
    AudioLogRecord record{};
    for (std::size_t left = audioRing_->sizeApprox(); left > 0 && audioRing_->tryPop(record); --left) {
        if (keepInMemory_)
            kept.push_back(record);
        batch += formatLine(record.tNs, "audio", kindName(record.kind), recordFields(record));
        if (record.kind == kAudioLogLivePoint && record.transition == kLivePointOriginPluginFromAudio) {
            handlerCallsOnAudio.push_back(record);
            batch += formatLine(steadyNowNs(), sync::roleName(sync::thisThreadRole()), "handler_call_on_audio_thread",
                                nlohmann::json{{"call", "performEdit"}, {"id", record.id}, {"value", record.v},
                                               {"run", record.run}, {"block", record.block}});
        }
    }
    if (batch.empty())
        return handlerCallsOnAudio;

    if (!kept.empty()) {
        const sync::Lock lock(memoryMutex_);
        memoryAudio_.insert(memoryAudio_.end(), kept.begin(), kept.end());
    }

    const sync::Lock lock(fileMutex_);
    if (file_.is_open()) {
        file_.write(batch.data(), static_cast<std::streamsize>(batch.size()));
        file_.flush();
    }
    return handlerCallsOnAudio;
}

std::uint64_t HostLog::droppedRecords() const noexcept
{
    return droppedRecords_.load(std::memory_order_relaxed);
}

} // namespace Krate::DemoHost
