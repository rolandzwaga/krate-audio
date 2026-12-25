// Krate Demo host tests: shared test support (specs/krate-demo-phase5 plan §7.1 "Executable rules", §6 rules 1 to 3,
// PD12, PD13; FR-121, FR-124, FR-127; tasks.md T003 item 4, T058).
//
// HostSessionFixture wires a HostApp to an InMemoryTransport through a forwarding transport that also files every line
// the host writes into an inbox (replies by id, notifications in order), so request() waits for its own reply and
// notifications() reads without re-parsing the transport's log. The UI thread is a TestUiThread: a GetMessage loop with
// COM initialised as the editorhost's wWinMain does (platform.cpp:151) and the HostApp QuitFn shaped as Platform::quit
// (platform.cpp:78-91: terminate(), then the loop's quit). Test code may use the standard synchronisation types: the
// FR-124 wrapper rule binds apps/krate-demo/host/src only.

#include "host_test_support.h"

#include "editor_lifecycle_harness.h"
#include "fixture_controller.h"
#include "fixture_ids.h"
#include "fixture_processor.h"
#include "fixture_received_record.h"
#include "fixture_test_support.h"
#include "host_sync.h"
#include "plugin_ui_calls.h"
#include "protocol.h"
#include "scoped_settings_dir.h"

#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/main/pluginfactory.h"

#include <catch2/catch_test_macros.hpp>

#include <objbase.h> // CoInitialize / CoUninitialize (after windows.h, from host_test_support.h)

#include <algorithm>
#include <atomic>
#include <cctype>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fstream>
#include <future>
#include <iterator>
#include <mutex>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace Krate::DemoHost::Test {

namespace {

using json = nlohmann::json;
using namespace std::chrono_literals;

// A safety guard against a hang, never a time bar.
constexpr std::chrono::seconds kGuard{30};

[[nodiscard]] std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

// A line without its '\n' and a '\r' before it.
[[nodiscard]] std::string_view withoutLineEnd(std::string_view line)
{
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
        line.remove_suffix(1);
    return line;
}

[[nodiscard]] bool waitUntil(const std::function<bool()>& predicate, std::chrono::milliseconds guard)
{
    const auto deadline = std::chrono::steady_clock::now() + guard;
    while (!predicate()) {
        if (std::chrono::steady_clock::now() >= deadline)
            return false;
        std::this_thread::sleep_for(2ms);
    }
    return true;
}

[[nodiscard]] bool equalsIgnoreCase(std::string_view a, std::string_view b)
{
    return std::ranges::equal(a, b, [](char x, char y) {
        return std::toupper(static_cast<unsigned char>(x)) == std::toupper(static_cast<unsigned char>(y));
    });
}

// The n of the message log's <case>-<pid>-<n>.jsonl: one serial per process, so two transports never share a file.
[[nodiscard]] unsigned nextMessageLogSerial()
{
    static std::atomic<unsigned> serial{0};
    return serial.fetch_add(1, std::memory_order_relaxed) + 1;
}

// ------------------------------------------------------------------------------
// The inbox: every line the host wrote, filed by kind
// ------------------------------------------------------------------------------

class Inbox {
public:
    // A line the host wrote (the host's threads, under RpcServer::writeMutex_).
    void onLine(std::string_view line)
    {
        json message = json::parse(withoutLineEnd(line), nullptr, false);
        if (message.is_discarded() || !message.is_object())
            return;
        {
            const std::scoped_lock lock(mutex_);
            const auto id = message.find("id");
            if (id != message.end()) {
                if (id->is_number_integer() && (message.contains("result") || message.contains("error"))) {
                    // The key is read first: `map[key] = std::move(message)` moves `message` (operator= takes its
                    // argument by value, the right operand is sequenced first) before `id` is dereferenced.
                    const auto key = id->get<std::int64_t>();
                    replies_[key] = std::move(message);
                }
            } else if (const auto method = message.find("method"); method != message.end() && method->is_string()) {
                const std::string name = method->get<std::string>();
                if (name == "host.exiting")
                    exited_ = true;
                notifications_.emplace_back(name, message.value("params", json::object()));
            }
        }
        changed_.notify_all();
    }

    // The reply to `id`; nullopt when the guard expired or the host announced its exit without answering.
    [[nodiscard]] std::optional<json> takeReply(std::int64_t id, std::chrono::milliseconds guard)
    {
        std::unique_lock lock(mutex_);
        (void)changed_.wait_for(lock, guard, [&] { return replies_.contains(id) || exited_; });
        const auto found = replies_.find(id);
        if (found == replies_.end())
            return std::nullopt;
        json reply = std::move(found->second);
        replies_.erase(found);
        return reply;
    }

    [[nodiscard]] std::vector<json> notifications(std::string_view method) const
    {
        std::vector<json> out;
        const std::scoped_lock lock(mutex_);
        for (const auto& [name, params] : notifications_)
            if (name == method)
                out.push_back(params);
        return out;
    }

    [[nodiscard]] bool exited() const
    {
        const std::scoped_lock lock(mutex_);
        return exited_;
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::unordered_map<std::int64_t, json> replies_;
    std::vector<std::pair<std::string, json>> notifications_;
    bool exited_ = false;
};

// What the HostApp owns: reads from and writes to the fixture's InMemoryTransport, and files each written line in the
// inbox. The fixture owns both, so they outlive the HostApp and stay readable after the host has exited.
class ForwardingTransport final : public LineTransport {
public:
    ForwardingTransport(InMemoryTransport& target, Inbox& inbox) : target_(&target), inbox_(&inbox) {}

    Read tryReadLine(std::string& out) override { return target_->tryReadLine(out); }

    bool writeLine(std::string_view line) override
    {
        const bool written = target_->writeLine(line);
        inbox_->onLine(line);
        return written;
    }

private:
    InMemoryTransport* target_; // never null: the fixture owns both and outlives the HostApp
    Inbox* inbox_;
};

} // namespace

// ------------------------------------------------------------------------------
// InMemoryTransport
// ------------------------------------------------------------------------------

struct InMemoryTransport::Impl {
    std::string caseName;
    mutable std::mutex mutex;
    std::condition_variable lineWritten;
    std::deque<std::string> input;  // lines to the host
    bool inputClosed = false;
    std::vector<std::string> output; // lines the host wrote, without '\n'
    std::ofstream messageLog;        // open only when KRATE_DEMO_HOST_MESSAGE_DIR is set

    // Under `mutex`. {"dir": "in"|"out", "line": <the line as a string>} (plan §7.1 "Message log").
    void logLine(const char* direction, std::string_view line)
    {
        if (!messageLog.is_open())
            return;
        const json record{{"dir", direction}, {"line", std::string(line)}};
        messageLog << record.dump(-1, ' ', false, json::error_handler_t::replace) << '\n';
        messageLog.flush();
    }
};

InMemoryTransport::InMemoryTransport(std::string caseName) : impl_(std::make_unique<Impl>())
{
    impl_->caseName = std::move(caseName);
    // Test code reads the variable, never the host core (PD12).
    const std::string dir = Krate::TestSupport::readEnv("KRATE_DEMO_HOST_MESSAGE_DIR").value_or(std::string{});
    if (dir.empty())
        return;
    const std::string name = impl_->caseName + "-" + std::to_string(GetCurrentProcessId()) + "-" +
                             std::to_string(nextMessageLogSerial()) + ".jsonl";
    impl_->messageLog.open(std::filesystem::path(dir) / name, std::ios::binary | std::ios::app);
    if (!impl_->messageLog.is_open())
        FAIL_CHECK("InMemoryTransport: cannot open the message log in KRATE_DEMO_HOST_MESSAGE_DIR " << dir);
}

InMemoryTransport::~InMemoryTransport() = default;

LineTransport::Read InMemoryTransport::tryReadLine(std::string& out)
{
    const std::scoped_lock lock(impl_->mutex);
    if (!impl_->input.empty()) {
        out = std::move(impl_->input.front());
        impl_->input.pop_front();
        return Read::Line;
    }
    return impl_->inputClosed ? Read::Eof : Read::NoData;
}

bool InMemoryTransport::writeLine(std::string_view line)
{
    const std::string_view text = withoutLineEnd(line);
    {
        const std::scoped_lock lock(impl_->mutex);
        impl_->output.emplace_back(text);
        impl_->logLine("out", text);
    }
    impl_->lineWritten.notify_all();
    return true;
}

void InMemoryTransport::pushLine(std::string line)
{
    const std::scoped_lock lock(impl_->mutex);
    impl_->logLine("in", line);
    impl_->input.push_back(std::move(line));
}

void InMemoryTransport::closeInput()
{
    const std::scoped_lock lock(impl_->mutex);
    impl_->inputClosed = true;
}

std::vector<std::string> InMemoryTransport::written() const
{
    const std::scoped_lock lock(impl_->mutex);
    return impl_->output;
}

bool InMemoryTransport::waitFor(const std::function<bool(const nlohmann::json&)>& predicate,
                                std::chrono::milliseconds guard)
{
    const auto deadline = std::chrono::steady_clock::now() + guard;
    std::size_t checked = 0;
    for (;;) {
        std::vector<std::string> fresh;
        {
            std::unique_lock lock(impl_->mutex);
            if (!impl_->lineWritten.wait_until(lock, deadline, [&] { return impl_->output.size() > checked; }))
                return false;
            fresh.assign(impl_->output.begin() + static_cast<std::ptrdiff_t>(checked), impl_->output.end());
            checked = impl_->output.size();
        }
        // The predicate runs outside the lock, so it may itself read the transport.
        for (const std::string& line : fresh) {
            const json message = json::parse(line, nullptr, false);
            if (!message.is_discarded() && predicate(message))
                return true;
        }
    }
}

// ------------------------------------------------------------------------------
// TestUiThread
// ------------------------------------------------------------------------------

struct TestUiThread::Impl {
    static constexpr UINT kRunQueued = WM_APP + 2;
    static constexpr const wchar_t* kWindowClass = L"KrateDemoHostTestUiThread";

    std::thread thread;
    std::thread::id id;               // written by the thread before start() returns
    std::atomic<HWND> window{nullptr}; // the message-only window post() wakes
    std::mutex mutex;
    std::deque<std::function<void()>> queue;
    std::atomic<bool> loopReturned{false};

    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == kRunQueued) {
            // NOLINTNEXTLINE(performance-no-int-to-ptr): Win32 hands the pointer back as an integer (LPARAM / LONG_PTR / DWORD_PTR)
            if (auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)); self != nullptr)
                self->runQueued();
            return 0;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    static void registerWindowClass()
    {
        static std::once_flag once;
        std::call_once(once, [] {
            WNDCLASSEXW cls{};
            cls.cbSize = sizeof(cls);
            cls.lpfnWndProc = &Impl::windowProc;
            cls.hInstance = GetModuleHandleW(nullptr);
            cls.lpszClassName = kWindowClass;
            RegisterClassExW(&cls);
        });
    }

    // The closures queued so far, in post order; one posted while these run waits for its own message.
    void runQueued()
    {
        std::deque<std::function<void()>> batch;
        {
            const std::scoped_lock lock(mutex);
            batch.swap(queue);
        }
        for (std::function<void()>& fn : batch)
            fn();
    }

    void run(std::promise<void>& ready)
    {
        const HRESULT com = CoInitialize(nullptr); // as the editorhost's wWinMain (platform.cpp:151)
        registerWindowClass();
        HWND hwnd = CreateWindowExW(0, kWindowClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                    GetModuleHandleW(nullptr), nullptr);
        if (hwnd != nullptr)
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        id = std::this_thread::get_id();
        window.store(hwnd, std::memory_order_release);
        ready.set_value();

        // The editorhost's loop (platform.cpp:127-132).
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        window.store(nullptr, std::memory_order_release);
        if (hwnd != nullptr)
            DestroyWindow(hwnd);
        {
            const std::scoped_lock lock(mutex);
            queue.clear(); // closures posted after the quit never run
        }
        if (SUCCEEDED(com))
            CoUninitialize();
        loopReturned.store(true, std::memory_order_release);
    }
};

TestUiThread::TestUiThread() : impl_(std::make_unique<Impl>()) {}

TestUiThread::~TestUiThread()
{
    if (!impl_->thread.joinable())
        return;
    if (!loopReturned())
        quit();
    impl_->thread.join();
}

void TestUiThread::start()
{
    if (impl_->thread.joinable())
        return;
    std::promise<void> ready;
    std::future<void> started = ready.get_future();
    // The thread owns the promise, so this frame may return while set_value is still finishing.
    impl_->thread = std::thread([impl = impl_.get(), ready = std::move(ready)]() mutable {
        try {
            impl->run(ready);
        } catch (...) { // NOLINT(bugprone-empty-catch): set_value throws only for a satisfied promise; run never does
        }
    });
    started.wait();
}

void TestUiThread::post(std::function<void()> fn)
{
    {
        const std::scoped_lock lock(impl_->mutex);
        impl_->queue.push_back(std::move(fn));
    }
    if (HWND hwnd = impl_->window.load(std::memory_order_acquire); hwnd != nullptr)
        PostMessageW(hwnd, Impl::kRunQueued, 0, 0);
}

void TestUiThread::quit()
{
    // PostQuitMessage reaches the calling thread's queue only, so another thread asks the UI thread to post it.
    if (std::this_thread::get_id() == impl_->id) {
        PostQuitMessage(0);
        return;
    }
    post([] { PostQuitMessage(0); });
}

std::thread::id TestUiThread::id() const
{
    return impl_->id;
}

bool TestUiThread::loopReturned() const
{
    return impl_->loopReturned.load(std::memory_order_acquire);
}

// ------------------------------------------------------------------------------
// The fixture core's in-process factory (specs/krate-demo-phase12 plan §7.1)
// ------------------------------------------------------------------------------

namespace {

// The controller between its initialize and its terminate, else nullptr, so no caller gets a released one. Written on
// the UI thread.
struct FixtureCoreSlot {
    std::atomic<Krate::DemoFixture::FixtureController*> newest{nullptr};
};

// The fixture's controller, which names itself in the slot. Its uidesc comes from the source tree: this executable has
// no bundle resources.
class FixtureCoreController final : public Krate::DemoFixture::FixtureController {
public:
    explicit FixtureCoreController(std::shared_ptr<FixtureCoreSlot> slot) : slot_(std::move(slot))
    {
        Krate::DemoFixture::FixtureTestAccess::setUidescPath(*this, KRATE_DEMO_FIXTURE_UIDESC);
    }

    // `context` is the factory's slot (FixtureCoreFactory::createContext).
    static Steinberg::FUnknown* create(void* context)
    {
        return static_cast<Steinberg::Vst::IEditController*>(
            new FixtureCoreController(*static_cast<const std::shared_ptr<FixtureCoreSlot>*>(context)));
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override
    {
        const Steinberg::tresult result = FixtureController::initialize(context);
        if (result == Steinberg::kResultOk)
            slot_->newest.store(this, std::memory_order_release);
        return result;
    }

    Steinberg::tresult PLUGIN_API terminate() override
    {
        Krate::DemoFixture::FixtureController* self = this;
        slot_->newest.compare_exchange_strong(self, nullptr, std::memory_order_acq_rel);
        return FixtureController::terminate();
    }

private:
    std::shared_ptr<FixtureCoreSlot> slot_;
};

// The classes of fixture_entry.cpp. The factory keeps the slot, its create context, alive while a host holds it.
class FixtureCoreFactory final : public Steinberg::CPluginFactory {
public:
    FixtureCoreFactory(const Steinberg::PFactoryInfo& info, std::shared_ptr<FixtureCoreSlot> slot)
        : CPluginFactory(info), slot_(std::move(slot))
    {
    }

    [[nodiscard]] void* createContext() noexcept { return &slot_; }

private:
    std::shared_ptr<FixtureCoreSlot> slot_;
};

[[nodiscard]] VST3::Hosting::PluginFactory makeFixtureCoreFactory(std::shared_ptr<FixtureCoreSlot> slot)
{
    const Steinberg::PFactoryInfo info("Krate Audio", "", "", Steinberg::PFactoryInfo::kNoFlags);
    auto* factory = new FixtureCoreFactory(info, std::move(slot));
    // The SDK's reference-counted pattern: owned() adopts the one reference new returned (smartpointer.h).
    const Steinberg::IPtr<Steinberg::IPluginFactory> adopted =
        Steinberg::owned(static_cast<Steinberg::IPluginFactory*>(factory));

    const Steinberg::PClassInfo2 processor(Krate::DemoFixture::kFixtureProcessorUID.toTUID(),
                                           Steinberg::PClassInfo::kManyInstances, kVstAudioEffectClass,
                                           Krate::DemoFixture::kFixtureName, Steinberg::Vst::kDistributable, "Fx",
                                           "Krate Audio", "0.1.0", kVstVersionString);
    factory->registerClass(&processor, &Krate::DemoFixture::FixtureProcessor::createInstance, nullptr);
    const Steinberg::PClassInfo2 controller(Krate::DemoFixture::kFixtureControllerUID.toTUID(),
                                            Steinberg::PClassInfo::kManyInstances, kVstComponentControllerClass,
                                            Krate::DemoFixture::kFixtureControllerName, 0, "", "Krate Audio", "0.1.0",
                                            kVstVersionString);
    factory->registerClass(&controller, &FixtureCoreController::create, factory->createContext());
    return VST3::Hosting::PluginFactory(adopted);
}

} // namespace

// ------------------------------------------------------------------------------
// HostSessionFixture
// ------------------------------------------------------------------------------

struct HostSessionFixture::Impl {
    explicit Impl(std::string name) : caseName(std::move(name)), transport(caseName) {}

    std::string caseName;
    std::filesystem::path tempDir;
    Inbox inbox;                 // declared before the app: outlives it
    InMemoryTransport transport;
    TestUiThread ui;
    std::unique_ptr<HostApp> app;
    std::vector<std::shared_ptr<TestDoubleHandle>> doubles; // every handle loadDouble returned stays valid
    std::shared_ptr<FixtureCoreSlot> fixtureCore = std::make_shared<FixtureCoreSlot>(); // loadFixtureCore's controller
    std::atomic<std::int64_t> nextId{1};
    std::atomic<bool> inputClosed{false};
    std::atomic<bool> quitRequested{false};
    std::atomic<std::uint64_t> lastAudioBlock{0};
    bool started = false;
    std::mutex loadedMutex;
    std::string loadedClassId; // classInfo.classId of the last plugin.load answered with a result

    // The HostApp QuitFn, shaped as Platform::quit (platform.cpp:78-91): once, terminate() then the loop's quit.
    void platformQuit()
    {
        if (quitRequested.exchange(true))
            return;
        app->terminate();
        ui.quit();
    }

    HostReply request(std::string_view method, json params, std::chrono::milliseconds guard)
    {
        const std::int64_t id = nextId.fetch_add(1);
        const json message{{"jsonrpc", "2.0"},
                           {"protocol", kProtocolMajor},
                           {"id", id},
                           {"method", std::string(method)},
                           {"params", std::move(params)}};
        transport.pushLine(message.dump(-1, ' ', false, json::error_handler_t::replace));

        HostReply reply;
        const std::optional<json> answer = inbox.takeReply(id, guard);
        if (!answer.has_value())
            return reply;
        if (const auto result = answer->find("result"); result != answer->end()) {
            reply.result = *result;
            noteLoadState(method, *result);
        } else if (const auto error = answer->find("error"); error != answer->end()) {
            reply.error = *error;
        }
        return reply;
    }

    // PD13: which class the session holds, from plugin.load / plugin.unload results.
    void noteLoadState(std::string_view method, const json& result)
    {
        if (method == "plugin.load") {
            std::string classId;
            const auto info = result.find("classInfo"); // end() when `result` is not an object
            if (info != result.end() && info->is_object())
                if (const auto id = info->find("classId"); id != info->end() && id->is_string())
                    classId = id->get<std::string>();
            const std::scoped_lock lock(loadedMutex);
            loadedClassId = std::move(classId);
        } else if (method == "plugin.unload") {
            const std::scoped_lock lock(loadedMutex);
            loadedClassId.clear();
        }
    }

    // false = the host never let its UI loop return; the caller must not destroy what its threads still use.
    bool teardown()
    {
        INFO("HostSessionFixture teardown of " << caseName);
        const auto loopReturned = [this] { return ui.loopReturned(); };
        if (started) {
            // A host that already closed (end of input, framing error, host.shutdown) is only waited for.
            if (!ui.loopReturned() && !inbox.exited() && !inputClosed.load())
                (void)request("host.shutdown", json::object(), kGuard);
            if (!waitUntil(loopReturned, kGuard)) {
                FAIL_CHECK("the UI loop did not return within 30 s of the host's shutdown");
                ui.post([this] {
                    app->terminate();
                    ui.quit();
                });
                if (!waitUntil(loopReturned, kGuard))
                    return false;
            }
        } else {
            // Nothing started (or start failed part way): terminate what exists and end the loop.
            ui.post([this] { platformQuit(); });
            if (!waitUntil(loopReturned, kGuard)) {
                FAIL_CHECK("the UI loop of a host that never started did not return within 30 s");
                return false;
            }
        }

        // FR-124: per process, reset at this fixture's start; a seeded case resets them before its teardown.
        const sync::SeamCounts counts = sync::seamCounts();
        CHECK(counts.offUiCalls == 0U);
        CHECK(counts.audioWaits == 0U);
        CHECK(counts.ipcWaits == 0U);
        CHECK(counts.handlerCallsOnAudio == 0U);
        CHECK(counts.handlerCallsOffUi == 0U);
        CHECK(HostTestAccess::pendingCount(*app) == 0U);
        return true;
    }
};

HostSessionFixture::HostSessionFixture(std::string caseName) : impl_(std::make_unique<Impl>(std::move(caseName)))
{
    Impl& s = *impl_;
    sync::resetSeamCounts();

    s.tempDir = std::filesystem::temp_directory_path() /
                ("krate-demo-host-" + std::to_string(GetCurrentProcessId()) + "-" + s.caseName);
    std::error_code ec;
    std::filesystem::remove_all(s.tempDir, ec);
    std::filesystem::create_directories(s.tempDir, ec);
    if (ec)
        FAIL_CHECK("HostSessionFixture: cannot create " << utf8(s.tempDir) << ": " << ec.message());

    s.app = std::make_unique<HostApp>(
        [&s] { return std::unique_ptr<LineTransport>(std::make_unique<ForwardingTransport>(s.transport, s.inbox)); },
        [&s] { s.platformQuit(); });

    s.ui.start();
    auto started = std::make_shared<std::promise<bool>>();
    std::future<bool> result = started->get_future();
    StartOptions options;
    options.logPath = s.tempDir / "host.log";
    s.ui.post([&s, started, options] {
        bool ok = false;
        try {
            ok = HostTestAccess::start(*s.app, options);
        } catch (...) {
            ok = false;
        }
        started->set_value(ok);
    });
    if (result.wait_for(kGuard) == std::future_status::ready)
        s.started = result.get();
    if (!s.started)
        FAIL_CHECK("HostSessionFixture: HostApp::start failed for " << s.caseName);
}

HostSessionFixture::~HostSessionFixture()
{
    bool clean = false;
    try {
        clean = impl_->teardown();
    } catch (...) {
        FAIL_CHECK("HostSessionFixture teardown threw");
    }
    if (!clean) {
        // A hung host's threads still use the session: leak it rather than destroy it under them (the case failed).
        [[maybe_unused]] const Impl* leaked = impl_.release();
        return;
    }

    const std::filesystem::path dir = impl_->tempDir;
    try {
        impl_->app.reset(); // every host thread has joined (terminate ran before the loop returned)
        impl_.reset();      // the UI thread joins, the message log closes
    } catch (...) {
        FAIL_CHECK("HostSessionFixture: destroying the session threw");
    }
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    if (ec)
        WARN("HostSessionFixture: could not remove " << utf8(dir) << ": " << ec.message());
}

HostReply HostSessionFixture::request(std::string_view method, nlohmann::json params, std::chrono::seconds guard)
{
    return impl_->request(method, std::move(params), guard);
}

nlohmann::json HostSessionFixture::call(std::string_view method, nlohmann::json params, std::chrono::seconds guard)
{
    HostReply reply = request(method, std::move(params), guard);
    INFO("method " << method << (reply.error ? ", error " + reply.error->dump() : std::string{}));
    REQUIRE(reply.result.has_value());
    return std::move(*reply.result);
}

nlohmann::json HostSessionFixture::loadFixture()
{
    return call("plugin.load", {{"path", utf8(fixtureBundlePath())}});
}

TestDoubleHandle& HostSessionFixture::loadDouble(const TestDoubleOptions& options)
{
    std::shared_ptr<TestDoubleHandle> handle;
    const VST3::Hosting::PluginFactory factory = makeTestDoubleFactory(options, handle);
    impl_->doubles.push_back(handle);
    Outcome<nlohmann::json> loaded = HostTestAccess::loadFromFactory(app(), factory, std::nullopt);
    INFO("loadDouble: " << (loaded.error ? loaded.error->message : std::string{}));
    REQUIRE(loaded.ok());
    {
        const std::scoped_lock lock(impl_->loadedMutex);
        impl_->loadedClassId.clear(); // the double, never the fixture (PD13)
    }
    return *handle;
}

nlohmann::json HostSessionFixture::loadFixtureCore()
{
    Outcome<nlohmann::json> loaded =
        HostTestAccess::loadFromFactory(app(), makeFixtureCoreFactory(impl_->fixtureCore), std::nullopt);
    INFO("loadFixtureCore: " << (loaded.error ? loaded.error->message : std::string{}));
    REQUIRE(loaded.ok());
    nlohmann::json result = loaded.take();
    impl_->noteLoadState("plugin.load", result); // PD13: the fixture's class, so fixtureProcessor() answers
    return result;
}

Krate::DemoFixture::FixtureController* HostSessionFixture::newestController()
{
    return impl_->fixtureCore->newest.load(std::memory_order_acquire);
}

nlohmann::json HostSessionFixture::loadProfundum()
{
    // Set by lanes P5 / W5 / T5 to the build tree's bundle (plan §6); never a system folder.
    const std::string bundle = Krate::TestSupport::readEnv("KRATE_DEMO_PROFUNDUM_VST3").value_or(std::string{});
    if (bundle.empty())
        FAIL("KRATE_DEMO_PROFUNDUM_VST3 is not set (lane P5 / W5 / T5 sets it to the build tree's Profundum.vst3)");
    return call("plugin.load", {{"path", bundle}});
}

std::vector<nlohmann::json> HostSessionFixture::notifications(std::string_view method) const
{
    return impl_->inbox.notifications(method);
}

std::vector<std::string> HostSessionFixture::writtenLines() const
{
    return impl_->transport.written();
}

std::vector<std::string> HostSessionFixture::hostLogEvents(std::string_view event) const
{
    std::vector<std::string> lines;
    std::ifstream in(impl_->tempDir / "host.log", std::ios::binary);
    std::string text;
    while (std::getline(in, text)) {
        const std::string_view line = withoutLineEnd(text);
        const json record = json::parse(line, nullptr, false); // a half-written last line is skipped
        if (record.is_discarded() || !record.is_object())
            continue;
        const auto name = record.find("event");
        if (name != record.end() && name->is_string() && name->get_ref<const std::string&>() == event)
            lines.emplace_back(line);
    }
    return lines;
}

std::filesystem::path HostSessionFixture::path(std::string_view name) const
{
    return impl_->tempDir / std::filesystem::path(name);
}

void HostSessionFixture::closeInput()
{
    impl_->inputClosed.store(true);
    impl_->transport.closeInput();
}

void HostSessionFixture::sendRawLine(std::string_view line)
{
    impl_->transport.pushLine(std::string(line));
}

HostApp& HostSessionFixture::app()
{
    return *impl_->app;
}

Krate::DemoFixture::FixtureProcessor* HostSessionFixture::fixtureProcessor()
{
    using Krate::DemoFixture::FixtureProcessor;
    using Krate::DemoFixture::FixtureReceivedRecord;

    // PD13, risk R4: the class first, then the record's magic and layout, before any read through the cast.
    std::string loaded;
    {
        const std::scoped_lock lock(impl_->loadedMutex);
        loaded = impl_->loadedClassId;
    }
    const std::string fixtureClass = VST3::UID::fromTUID(Krate::DemoFixture::kFixtureProcessorUID.toTUID()).toString();
    if (!impl_->started || !equalsIgnoreCase(loaded, fixtureClass))
        return nullptr;

    auto found = std::make_shared<std::promise<FixtureProcessor*>>();
    std::future<FixtureProcessor*> result = found->get_future();
    HostApp& host = app();
    HostTestAccess::postToUi(host, [&host, found] {
        FixtureProcessor* processor = nullptr;
        if (Steinberg::Vst::IComponent* component = HostTestAccess::component(host); component != nullptr) {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast): the load named the fixture class; the magic below confirms it
            auto* candidate = static_cast<FixtureProcessor*>(component);
            const FixtureReceivedRecord& record = Krate::DemoFixture::FixtureTestAccess::received(*candidate);
            if (record.magic == FixtureReceivedRecord::kMagic && record.layout == FixtureReceivedRecord::kLayout)
                processor = candidate;
        }
        found->set_value(processor);
    });
    if (result.wait_for(kGuard) != std::future_status::ready)
        return nullptr;
    return result.get();
}

std::uint64_t HostSessionFixture::audioBlock()
{
    // host.ping answers on the IPC thread with the loop's block counter (plan §3.5); after the host's exit the last
    // value read stands.
    if (impl_->ui.loopReturned() || impl_->inbox.exited())
        return impl_->lastAudioBlock.load();
    const HostReply ping = request("host.ping", nlohmann::json::object(), std::chrono::seconds{10});
    if (ping.result.has_value()) {
        const auto block = ping.result->find("audioBlock");
        if (block != ping.result->end()) {
            if (block->is_string())
                impl_->lastAudioBlock.store(std::stoull(block->get<std::string>()));
            else if (block->is_number_unsigned() || block->is_number_integer())
                impl_->lastAudioBlock.store(block->get<std::uint64_t>());
        }
    }
    return impl_->lastAudioBlock.load();
}

// ------------------------------------------------------------------------------
// HeadlessEditor (specs/krate-demo-phase12 plan §7.1)
// ------------------------------------------------------------------------------

namespace {

// Runs `fn` on the session's UI thread and waits for it. false = the dispatcher of a host that shut down dropped it
// (at once, by the broken promise), or it did not run within the guard; it may still run later, so `fn` owns what it
// reads. Any exception of `fn` is rethrown here.
[[nodiscard]] bool runOnUi(HostApp& app, std::function<void()> fn)
{
    auto task = std::make_shared<std::packaged_task<void()>>(std::move(fn));
    std::future<void> finished = task->get_future();
    // The closure is the task's only owner, so dropping it breaks the promise.
    HostTestAccess::postToUi(app, [task = std::move(task)] { (*task)(); });
    if (finished.wait_for(kGuard) != std::future_status::ready)
        return false;
    try {
        finished.get();
    } catch (const std::future_error&) {
        return false;
    }
    return true;
}

} // namespace

struct HeadlessEditor::Impl {
    HostApp* app = nullptr;               // the session's, which outlives this editor
    Steinberg::IPlugView* view = nullptr; // the one reference createEditorView handed over; released on the UI thread
};

HeadlessEditor::HeadlessEditor(HostSessionFixture& session, const RedirectedSettings& settings)
    : impl_(std::make_unique<Impl>())
{
    // Both variables name the case's temp directory before any editor code runs.
    const std::optional<std::string> tempDir = settings.redirect.root().string();
    REQUIRE(Krate::TestSupport::readEnv(Krate::TestSupport::kSettingsEnvVar) == tempDir);
    REQUIRE(Krate::TestSupport::readEnv(ScopedUserProfile::kEnvVar) == tempDir);

    // The fixture core draws with this executable's VSTGUI (a bundle initialises its own). Called on the test thread,
    // the process's main thread: VSTGUI::exit runs at process exit there and belongs on the thread that called init.
    Krate::TestSupport::ensureVstguiInitialized();

    impl_->app = &session.app();
    PluginUiCalls* ui = HostTestAccess::uiCalls(*impl_->app);
    REQUIRE(ui != nullptr);

    struct Attempt {
        Steinberg::IPlugView* view = nullptr;
        bool created = false;
        Steinberg::tresult attached = Steinberg::kResultFalse;
    };
    const auto attempt = std::make_shared<Attempt>();
    const bool ran = runOnUi(*impl_->app, [ui, attempt] {
        attempt->view = ui->createEditorView();
        attempt->created = attempt->view != nullptr;
        if (!attempt->created)
            return;
        attempt->attached = ui->attached(attempt->view, nullptr, Krate::TestSupport::nativePlatformType());
        if (attempt->attached != Steinberg::kResultTrue) {
            attempt->view->release();
            attempt->view = nullptr;
        }
    });
    REQUIRE(ran);
    REQUIRE(attempt->created); // else no plugin with an editor is loaded
    REQUIRE(attempt->attached == Steinberg::kResultTrue);
    impl_->view = attempt->view;
}

HeadlessEditor::~HeadlessEditor()
{
    try {
        close();
    } catch (...) {
        FAIL_CHECK("HeadlessEditor: closing the editor threw");
    }
}

void HeadlessEditor::close()
{
    if (impl_->view == nullptr)
        return;
    Steinberg::IPlugView* view = std::exchange(impl_->view, nullptr);
    PluginUiCalls* ui = HostTestAccess::uiCalls(*impl_->app);
    const bool closed = ui != nullptr && runOnUi(*impl_->app, [ui, view] {
        ui->removed(view);
        view->release();
    });
    // The view is leaked, never released off the UI thread, when that thread no longer runs.
    if (!closed)
        FAIL_CHECK("HeadlessEditor: the UI thread did not close the editor; close() it before the host shuts down");
}

bool HeadlessEditor::isOpen() const noexcept
{
    return impl_->view != nullptr;
}

// ------------------------------------------------------------------------------
// Free functions
// ------------------------------------------------------------------------------

std::filesystem::path fixtureBundlePath()
{
    return std::filesystem::path(KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR) / "KrateDemoFixture.vst3";
}

namespace {

[[nodiscard]] std::uint16_t readU16(const std::vector<char>& bytes, std::size_t at)
{
    std::uint16_t value = 0;
    std::memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}

[[nodiscard]] std::uint32_t readU32(const std::vector<char>& bytes, std::size_t at)
{
    std::uint32_t value = 0;
    std::memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}

} // namespace

WavInfo readWav(const std::filesystem::path& file)
{
    WavInfo info;
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return info;
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
        return info;

    std::size_t dataAt = 0;
    std::size_t dataBytes = 0;
    bool haveFormat = false;
    bool haveData = false;
    for (std::size_t at = 12; at + 8 <= bytes.size();) {
        const std::uint32_t size = readU32(bytes, at + 4);
        const std::size_t payload = at + 8;
        if (std::memcmp(bytes.data() + at, "fmt ", 4) == 0 && size >= 16 && payload + 16 <= bytes.size()) {
            info.formatTag = readU16(bytes, payload + 0);
            info.channels = readU16(bytes, payload + 2);
            info.sampleRate = readU32(bytes, payload + 4);
            info.bits = readU16(bytes, payload + 14);
            haveFormat = true;
        } else if (std::memcmp(bytes.data() + at, "data", 4) == 0) {
            dataAt = payload;
            dataBytes = std::min<std::size_t>(size, bytes.size() - payload); // a truncated file keeps what it holds
            haveData = true;
        }
        at = payload + static_cast<std::size_t>(size) + (size & 1u);
    }
    if (!haveFormat || !haveData || info.channels == 0 || info.bits == 0)
        return info;

    const std::size_t frameBytes = std::size_t{info.channels} * (info.bits / 8u);
    if (frameBytes == 0)
        return info;
    info.frames = dataBytes / frameBytes;
    if (info.formatTag == 3 && info.bits == 32) {
        info.interleaved.resize(static_cast<std::size_t>(info.frames) * info.channels);
        std::memcpy(info.interleaved.data(), bytes.data() + dataAt, info.interleaved.size() * sizeof(float));
    }
    return info;
}

void seedProductSettings(const std::filesystem::path& root, std::string_view plugin, std::optional<int> zoomPercent)
{
    // getAppSettingsDirectory = <APPDATA>/Krate Audio/<plugin> (plugins/shared/src/platform/preset_paths.cpp:53-60);
    // UpdateChecker::loadState reads last_check_epoch (update_checker.cpp:252-281), the zoom store zoom_percent
    // (editor_zoom_store.cpp:20-21).
    const std::filesystem::path dir = root / "Krate Audio" / std::filesystem::path(std::string(plugin));
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec)
        FAIL_CHECK("seedProductSettings: cannot create " << utf8(dir) << ": " << ec.message());

    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    {
        std::ofstream out(dir / "update_state.json", std::ios::binary | std::ios::trunc);
        out << json{{"last_check_epoch", static_cast<std::int64_t>(now)}}.dump();
        if (!out)
            FAIL_CHECK("seedProductSettings: cannot write update_state.json under " << utf8(dir));
    }
    if (zoomPercent.has_value()) {
        std::ofstream out(dir / "ui_state.json", std::ios::binary | std::ios::trunc);
        out << json{{"zoom_percent", *zoomPercent}}.dump();
        if (!out)
            FAIL_CHECK("seedProductSettings: cannot write ui_state.json under " << utf8(dir));
    }
}

} // namespace Krate::DemoHost::Test
