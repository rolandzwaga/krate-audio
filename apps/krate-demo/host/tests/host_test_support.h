#pragma once
// Krate Demo host tests: shared test support (specs/krate-demo-phase5 plan §7.1 "Executable rules", §6 rules 1 to 3,
// PD12, PD13; FR-121, FR-124, FR-127; tasks.md T003 item 4). Frozen by T003 (tasks.md rule 9): T058 implements it in
// host_test_support.cpp and host_test_access.cpp, and keeps its private state behind the Impl pointers below.
//
// HostTestAccess is the friend every host core class declares (PD12) and only this test executable defines. Every
// case that creates a host session does so through HostSessionFixture (FR-124), whose teardown CHECKs the seam
// counters and the pending-reply count.

#include "host_app.h"
#include "scoped_settings_dir.h"
#include "scoped_user_profile.h"
#include "test_seams.h"
#include "test_double_plugin.h"

#include "public.sdk/source/vst/hosting/module.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Krate::DemoFixture {
class FixtureController; // fixture-plugin/src/fixture_controller.h
class FixtureProcessor; // fixture-plugin/src/fixture_processor.h
} // namespace Krate::DemoFixture

namespace Krate::DemoHost {

// The test-only accessor (PD12). Static members only; defined in host_test_access.cpp.
struct HostTestAccess {
    static TestSeams& seams();
    static void resetSeamCounts();
    // Every audio log record the writer drained, in order (HostLog keepInMemory_).
    static std::vector<AudioLogRecord> deliveryRecords(HostApp& app);
    // Every "transition" log record's fields, in order (plan §3.10).
    static std::vector<nlohmann::json> transitionRecords(HostApp& app);
    // DS15: plugin.load's tail over an in-process factory. Runs on the UI thread and waits for it.
    static Outcome<nlohmann::json> loadFromFactory(HostApp& app, const VST3::Hosting::PluginFactory& factory,
                                                   std::optional<std::string> classId);
    static Steinberg::Vst::IComponent* component(HostApp& app);
    static PluginUiCalls* uiCalls(HostApp& app);
    static PluginUiCalls::ScaleCalls scaleCalls(HostApp& app);
    static HWND editorHwnd(HostApp& app); // FR-078: the WM_CLOSE / WM_DPICHANGED hook's target
    // FR-073 / spec B-2: the editor window's IPlugFrame and its attached IPlugView, else nullptr (UI thread only).
    static Steinberg::IPlugFrame* editorFrame(HostApp& app);
    static Steinberg::IPlugView* editorView(HostApp& app);
    static std::size_t pendingCount(HostApp& app);
    static void postToUi(HostApp& app, std::function<void()> fn);
    // HostApp::start on the calling thread (the test UI thread); tasks.md correction 4.
    static bool start(HostApp& app, const StartOptions& options);
    // Phase 9 (specs/krate-demo-phase9 tasks.md correction 4): the commit half of schedule.upload without validation
    // (ProcessLoop::upload), which posts prepareSlate for each slate entry as a committed upload does. Not on the
    // audio thread. The result is the upload ID.
    static Outcome<std::uint32_t> enqueueBatch(HostApp& app, std::unique_ptr<ScheduleBatch> batch);
    // Phase 9 PD5: the last run's bounded slate log (at most 16 signals, in applied order) and the count of slate
    // signals it did not take. Read after the run stopped.
    static std::vector<SlateSignal> slateLog(HostApp& app);
    static std::uint32_t slateLogOverflow(HostApp& app);
    // specs/krate-demo-phase25 plan §3.16, for SC-005: atomics only. The live points the audio thread has not taken yet
    // (the live ring's sizeApprox) and whether a stop has been requested of the run.
    static std::size_t livePointsWaiting(HostApp& app);
    static bool stopRequested(HostApp& app);
};

} // namespace Krate::DemoHost

namespace Krate::DemoHost::Test {

// ------------------------------------------------------------------------------
// The in-memory line transport (plan §3.6)
// ------------------------------------------------------------------------------

// The host side reads what pushLine queued and writes into written(). When KRATE_DEMO_HOST_MESSAGE_DIR is set (read by
// test code only, never by the core, PD12), every line in either direction is appended to
// <dir>/<case>-<pid>-<n>.jsonl as {"dir": "out"|"in", "line": <the line>} (plan §7.1 "Message log").
class InMemoryTransport final : public LineTransport {
public:
    explicit InMemoryTransport(std::string caseName);
    ~InMemoryTransport() override;
    InMemoryTransport(const InMemoryTransport&) = delete;
    InMemoryTransport& operator=(const InMemoryTransport&) = delete;

    // LineTransport (the host's ipc thread)
    Read tryReadLine(std::string& out) override;
    bool writeLine(std::string_view line) override;

    // Test side
    void pushLine(std::string line); // one line to the host, without its '\n'
    void closeInput();               // the host reads Eof once the queued lines are read
    [[nodiscard]] std::vector<std::string> written() const;
    // Waits until a written line, parsed as JSON, satisfies `predicate`; false when `guard` expires first.
    bool waitFor(const std::function<bool(const nlohmann::json&)>& predicate, std::chrono::milliseconds guard);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ------------------------------------------------------------------------------
// The test UI thread: a GetMessage loop standing in for the editorhost platform's
// ------------------------------------------------------------------------------

class TestUiThread {
public:
    TestUiThread();
    ~TestUiThread();
    TestUiThread(const TestUiThread&) = delete;
    TestUiThread& operator=(const TestUiThread&) = delete;

    void start();
    void post(std::function<void()> fn); // runs `fn` on the UI thread
    void quit();                         // the HostApp QuitFn: the loop returns
    [[nodiscard]] std::thread::id id() const;
    [[nodiscard]] bool loopReturned() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// One reply: exactly one of the two is set (neither when the guard expired).
struct HostReply {
    std::optional<nlohmann::json> result;
    std::optional<nlohmann::json> error;
};

// ------------------------------------------------------------------------------
// HostSessionFixture (FR-124)
// ------------------------------------------------------------------------------

// Temp dir temp_directory_path()/"krate-demo-host-<pid>-<case>", sync::resetSeamCounts(), the transport, the UI
// thread, and a HostApp started through HostTestAccess::start with logPath = <temp>/host.log. The destructor shuts a
// live host down gracefully, CHECKs (never REQUIREs) offUiCalls, audioWaits, ipcWaits, handlerCallsOnAudio,
// handlerCallsOffUi all 0 and pendingCount == 0, and removes the temp dir.
class HostSessionFixture {
public:
    explicit HostSessionFixture(std::string caseName);
    ~HostSessionFixture();
    HostSessionFixture(const HostSessionFixture&) = delete;
    HostSessionFixture& operator=(const HostSessionFixture&) = delete;

    HostReply request(std::string_view method, nlohmann::json params = nlohmann::json::object(),
                      std::chrono::seconds guard = std::chrono::seconds{30});
    // request, then REQUIREs a result and returns it.
    nlohmann::json call(std::string_view method, nlohmann::json params = nlohmann::json::object(),
                        std::chrono::seconds guard = std::chrono::seconds{30});

    nlohmann::json loadFixture();                                  // plugin.load of fixtureBundlePath()
    TestDoubleHandle& loadDouble(const TestDoubleOptions& options); // the in-process double (DS15)
    // specs/krate-demo-phase12 plan §7.1: the fixture plugin's core linked into this executable, loaded through an
    // in-process factory, so a case reaches its seams. The result is plugin.load's.
    nlohmann::json loadFixtureCore();
    // The controller of the instance the host holds now, for FixtureTestAccess::seams (fixture_test_support.h) on the UI
    // thread. nullptr before loadFixtureCore. state.reset and state.apply make another one, whose seams hold their
    // defaults: ask again after each.
    [[nodiscard]] Krate::DemoFixture::FixtureController* newestController();
    nlohmann::json loadProfundum(); // hidden cases only; FAILs when KRATE_DEMO_PROFUNDUM_VST3 is unset

    [[nodiscard]] std::vector<nlohmann::json> notifications(std::string_view method) const;
    [[nodiscard]] std::vector<std::string> writtenLines() const; // every line the host wrote, in order, without '\n'
    [[nodiscard]] std::vector<std::string> hostLogEvents(std::string_view event) const; // lines of the --log JSONL
    [[nodiscard]] std::filesystem::path path(std::string_view name) const;               // <temp dir>/<name>

    void closeInput();
    void sendRawLine(std::string_view line);

    HostApp& app();
    // PD13: the loaded class ID equals kFixtureProcessorUID (fixture_ids.h:19) and the received record's magic and
    // layout match, else nullptr.
    Krate::DemoFixture::FixtureProcessor* fixtureProcessor();
    std::uint64_t audioBlock(); // the audio block counter of the current run

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ------------------------------------------------------------------------------
// HeadlessEditor (specs/krate-demo-phase12 plan §7.1)
// ------------------------------------------------------------------------------

// APPDATA and USERPROFILE on one temp directory. A case declares it before its HostSessionFixture, so the session's
// threads have joined before the restore (scoped_settings_dir.h:80-81).
struct RedirectedSettings {
    Krate::TestSupport::ScopedSettingsDirRedirect redirect;
    ScopedUserProfile profile{redirect.root()};
};

// The loaded plugin's editor view, attached without a window through PluginUiCalls on the session's UI thread, as
// settings_test.cpp does. The host's own EditorWindow knows nothing of it, so state.reset does not close it: close()
// first, and make another after. Declared after the HostSessionFixture; the settings argument proves the redirect.
class HeadlessEditor {
public:
    HeadlessEditor(HostSessionFixture& session, const RedirectedSettings& settings); // REQUIREs the attach
    ~HeadlessEditor();                                                               // close()
    HeadlessEditor(const HeadlessEditor&) = delete;
    HeadlessEditor& operator=(const HeadlessEditor&) = delete;

    void close(); // PluginUiCalls::removed, then the view's release; idempotent
    [[nodiscard]] bool isOpen() const noexcept;

private:
    struct Impl; // host_test_support.cpp
    std::unique_ptr<Impl> impl_;
};

// KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR + "/KrateDemoFixture.vst3" (the build tree, never a system folder).
[[nodiscard]] std::filesystem::path fixtureBundlePath();

// A WAV file as written by the host (plan §3.11).
struct WavInfo {
    std::uint16_t formatTag = 0;
    std::uint16_t bits = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t channels = 0;
    std::uint64_t frames = 0;
    std::vector<float> interleaved;
};
[[nodiscard]] WavInfo readWav(const std::filesystem::path& file);

// Plan §6 rule 1: <root>/Krate Audio/<plugin>/update_state.json with last_check_epoch = now, and ui_state.json with
// zoom_percent when given. <plugin> comes from the calling case, never from host code.
void seedProductSettings(const std::filesystem::path& root, std::string_view plugin, std::optional<int> zoomPercent);

} // namespace Krate::DemoHost::Test
