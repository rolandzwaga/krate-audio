// Krate Demo host tests: the test-only definition of HostTestAccess (specs/krate-demo-phase5 plan PD12; tasks.md T003
// item 4, T058). The host core declares it a friend and never defines it, so no seam is reachable from krate_demo_host.
// Every accessor reads a member of the core under the rule its header states: deliveryRecords / transitionRecords
// under HostLog::memoryMutex_, the editor and view accessors on the UI thread (the caller posts them there), the rest
// after the calls that wrote them returned.

#include "host_test_support.h"

#include <chrono>
#include <cstdint>
#include <exception>
#include <future>
#include <memory>
#include <utility>
#include <vector>

namespace Krate::DemoHost {

namespace {

// A load that has not come back in this long is a hung UI thread; the case fails by the returned outcome.
constexpr std::chrono::seconds kUiGuard{30};

[[nodiscard]] Outcome<nlohmann::json> notRunning(std::string message)
{
    return Outcome<nlohmann::json>::failure(HostError{.name = HostErrorName::Unsupported,
                                                      .message = std::move(message)});
}

} // namespace

TestSeams& HostTestAccess::seams()
{
    return testSeams(); // the process's one TestSeams (test_seams.h)
}

void HostTestAccess::resetSeamCounts()
{
    sync::resetSeamCounts();
}

std::vector<AudioLogRecord> HostTestAccess::deliveryRecords(HostApp& app)
{
    const sync::Lock lock(app.log_.memoryMutex_);
    return app.log_.memoryAudio_;
}

std::vector<nlohmann::json> HostTestAccess::transitionRecords(HostApp& app)
{
    const sync::Lock lock(app.log_.memoryMutex_);
    return app.log_.memoryTransitions_;
}

Outcome<nlohmann::json> HostTestAccess::loadFromFactory(HostApp& app, const VST3::Hosting::PluginFactory& factory,
                                                        std::optional<std::string> classId)
{
    if (!app.started_)
        return notRunning("HostTestAccess::loadFromFactory: the host is not started");

    // The closure owns everything it reads except `app`, which outlives the fixture's UI thread; a guard expiry leaves
    // no reference to this frame behind.
    auto result = std::make_shared<std::promise<Outcome<nlohmann::json>>>();
    std::future<Outcome<nlohmann::json>> future = result->get_future();
    postToUi(app, [&app, factory, classId = std::move(classId), result] {
        try {
            if (app.methods_ == nullptr) {
                result->set_value(notRunning("HostTestAccess::loadFromFactory: the host has no method table"));
                return;
            }
            result->set_value(app.methods_->loadFromFactory(factory, classId));
        } catch (...) {
            result->set_exception(std::current_exception());
        }
    });
    if (future.wait_for(kUiGuard) != std::future_status::ready)
        return notRunning("HostTestAccess::loadFromFactory: the UI thread did not run the load within 30 s");
    try {
        return future.get();
    } catch (const std::exception& error) {
        return notRunning(std::string("HostTestAccess::loadFromFactory threw: ") + error.what());
    }
}

Steinberg::Vst::IComponent* HostTestAccess::component(HostApp& app)
{
    return app.session_ != nullptr ? app.session_->component() : nullptr;
}

PluginUiCalls* HostTestAccess::uiCalls(HostApp& app)
{
    return app.session_ != nullptr ? &app.session_->ui() : nullptr;
}

PluginUiCalls::ScaleCalls HostTestAccess::scaleCalls(HostApp& app)
{
    return app.session_ != nullptr ? app.session_->ui().scaleCalls() : PluginUiCalls::ScaleCalls{};
}

HWND HostTestAccess::editorHwnd(HostApp& app)
{
    return app.editor_ != nullptr ? app.editor_->hwnd() : nullptr;
}

Steinberg::IPlugFrame* HostTestAccess::editorFrame(HostApp& app)
{
    // Spec B-2: the open editor window is the view's IPlugFrame.
    if (app.editor_ == nullptr || !app.editor_->isOpen())
        return nullptr;
    return static_cast<Steinberg::IPlugFrame*>(app.editor_.get());
}

Steinberg::IPlugView* HostTestAccess::editorView(HostApp& app)
{
    return app.editor_ != nullptr ? app.editor_->view() : nullptr;
}

std::size_t HostTestAccess::pendingCount(HostApp& app)
{
    return app.server_ != nullptr ? app.server_->pendingCount() : 0;
}

void HostTestAccess::postToUi(HostApp& app, std::function<void()> fn)
{
    app.dispatcher_.post(std::move(fn));
}

bool HostTestAccess::start(HostApp& app, const StartOptions& options)
{
    // Before the log is used (host_log.h): drained audio records and transition lines are also kept in memory.
    app.log_.keepInMemory_ = true;
    return app.start(options);
}

Outcome<std::uint32_t> HostTestAccess::enqueueBatch(HostApp& app, std::unique_ptr<ScheduleBatch> batch)
{
    if (app.loop_ == nullptr)
        return Outcome<std::uint32_t>::failure(HostError{.name = HostErrorName::Unsupported,
                                                         .message = "HostTestAccess::enqueueBatch: no process loop"});
    return app.loop_->upload(std::move(batch));
}

std::vector<SlateSignal> HostTestAccess::slateLog(HostApp& app)
{
    return app.loop_ != nullptr ? app.loop_->slateLog() : std::vector<SlateSignal>{};
}

std::uint32_t HostTestAccess::slateLogOverflow(HostApp& app)
{
    return app.loop_ != nullptr ? app.loop_->slateLogOverflow() : 0;
}

std::size_t HostTestAccess::livePointsWaiting(HostApp& app)
{
    return app.loop_ != nullptr ? app.loop_->livePointsWaiting() : 0;
}

bool HostTestAccess::stopRequested(HostApp& app)
{
    return app.loop_ != nullptr && app.loop_->stopRequested();
}

} // namespace Krate::DemoHost
