#pragma once

// ==============================================================================
// WindowWatcher - calls a function when a parameter changes, for as long as one editor window wants it
// ==============================================================================
// It registers as a dependent of each parameter that it watches. Parameter::setNormalized runs every dependent's
// update() at once, on the calling thread; only deferUpdate() queues. setParamNormalized is a call of the UI thread,
// so everything here runs there.
//
// The owner calls deactivate() before the window's views go. After it nothing is delivered any more, also not an
// update that was queued before. The watcher keeps a reference on its parameters until it is destroyed.
//
// Take a new one with Steinberg::owned(new WindowWatcher(...)): assigning the raw pointer to an IPtr adds a second
// reference that nobody releases.
//
// No .cpp of the library KratePluginsShared may include this file: shared_tests compiles the class with
// KRATE_EDITOR_WINDOWS_TEST_COUNT, and a program may hold only one definition of it.
// ==============================================================================

#include "base/source/fobject.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <functional>
#include <utility>
#include <vector>

namespace Krate::Plugins {

/// Parameter logic that must stop listening before it is released.
class ParameterLogic : public Steinberg::FObject {
public:
    /// No delivery after it, and no dependent left. May be called twice.
    virtual void deactivate() noexcept = 0;
};

/// Watches one or more parameters for one window and calls a function with the id of the one that changed.
class WindowWatcher final : public ParameterLogic {
public:
    using Handler = std::function<void(Steinberg::Vst::ParamID)>;

    /// A null in `watched` is left out. The handler is not called for the start value.
    WindowWatcher(const std::vector<Steinberg::Vst::Parameter*>& watched, Handler handler)
        : handler_(std::move(handler)) {
        watched_.reserve(watched.size());
        for (auto* parameter : watched) {
            if (parameter == nullptr)
                continue;
            watched_.emplace_back(parameter);
            parameter->addDependent(this);
        }
#ifdef KRATE_EDITOR_WINDOWS_TEST_COUNT
        ++liveCount_;
#endif
    }

    ~WindowWatcher() override {
        WindowWatcher::deactivate();
#ifdef KRATE_EDITOR_WINDOWS_TEST_COUNT
        --liveCount_;
#endif
    }

    WindowWatcher(const WindowWatcher&) = delete;
    WindowWatcher& operator=(const WindowWatcher&) = delete;
    WindowWatcher(WindowWatcher&&) = delete;
    WindowWatcher& operator=(WindowWatcher&&) = delete;

    void deactivate() noexcept override {
        if (!active_)
            return;
        active_ = false;
        for (const auto& parameter : watched_)
            parameter->removeDependent(this);
    }

    void PLUGIN_API update(Steinberg::FUnknown* changed, Steinberg::int32 message) override {
        if (!active_ || message != IDependent::kChanged)
            return;
        for (const auto& parameter : watched_) {
            if (parameter->unknownCast() != changed)
                continue;
            // The handler may close the window, which releases this watcher while the function still runs.
            const Steinberg::IPtr<WindowWatcher> alive(this);
            handler_(parameter->getInfo().id);
            return;
        }
    }

#ifdef KRATE_EDITOR_WINDOWS_TEST_COUNT
    /// How many watchers live in this program.
    [[nodiscard]] static int liveCountForTest() noexcept { return liveCount_; }
#endif

private:
    std::vector<Steinberg::IPtr<Steinberg::Vst::Parameter>> watched_;
    Handler handler_;
    bool active_ = true;

#ifdef KRATE_EDITOR_WINDOWS_TEST_COUNT
    // editor-window-ok: test counter, read by shared_tests only
    static inline int liveCount_ = 0;
#endif
};

} // namespace Krate::Plugins
