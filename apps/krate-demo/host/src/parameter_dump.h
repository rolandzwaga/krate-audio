// Krate Demo host: the parameter dump (plan §3.16, §3.12 "immutable snapshot"; FR-030, FR-061, DS13, SC-037).
// Owned and rebuilt by the UI thread: per index getParameterInfo, getParamNormalized, getParamStringByValue, and the
// stepCount + 1 value strings when 1 <= stepCount <= 256 (else valueStringsOmitted: true and no list). markStale on
// kParamValuesChanged / kParamTitlesChanged; the next plugin.listParameters re-reads once, logs dump_reread and
// publishes a new snapshot. The IPC thread reads only the published immutable DumpSnapshot (plugin_session.h), taken
// by pointer copy under a sync::Mutex; std::atomic<std::shared_ptr> is not used (MSVC implements it with a lock).
#pragma once

#include "host_sync.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <memory>

namespace Krate::DemoHost {

class PluginUiCalls;
struct DumpSnapshot; // plugin_session.h
struct MidiMapping;  // midi_mapping.h

class ParameterDump {
public:
    ParameterDump();
    ~ParameterDump();
    ParameterDump(const ParameterDump&) = delete;
    ParameterDump& operator=(const ParameterDump&) = delete;

    void rebuild(PluginUiCalls& ui);              // UI thread; clears stale
    void refreshValues(PluginUiCalls& ui);        // UI thread: every entry's value and valueString re-read (FR-030)
    void markStale() noexcept;                    // UI thread (restartComponent)
    [[nodiscard]] bool stale() const noexcept;
    [[nodiscard]] nlohmann::json toJson() const;  // UI thread: plugin.listParameters' `parameters` array (DS13)
    void setHasEventBus(bool hasEventBus) noexcept; // UI thread, at load: copied into the next published snapshot
    // UI thread: the snapshot of the current dump without a MIDI mapping, not published; readMidiMapping reads it.
    [[nodiscard]] DumpSnapshot draft() const;
    void publish(const MidiMapping& mapping);     // UI thread: a new immutable snapshot, draft() with this mapping
    [[nodiscard]] std::shared_ptr<const DumpSnapshot> snapshot() const; // any thread except audio; null = none
    void publishNull();                           // UI thread: before unload / recreate tears the plugin down

private:
    friend struct HostTestAccess;

    nlohmann::json entries_ = nlohmann::json::array();
    std::atomic<bool> stale_{false};
    bool hasEventBus_ = false;
    mutable sync::Mutex snapshotMutex_;
    std::shared_ptr<const DumpSnapshot> snapshot_;
};

} // namespace Krate::DemoHost
