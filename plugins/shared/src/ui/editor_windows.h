#pragma once

// ==============================================================================
// EditorWindows - one set of views, selection and listeners per editor window
// ==============================================================================
// A host may show two editor windows of one plugin instance, and both share the controller. The controller declares a
// struct of slots (`Views`) with the selection of a window, and has one EditorWindows<Views> as its only window member.
//
// The controller forwards didOpen and willClose, and calls terminate() in its own terminate. The rest it gives as Hooks:
//
//   made    of(editor)      at the first call that names the editor, while VSTGUI builds the views: `created`
//   opened  didOpen         count up; at the first window `firstOpen` and the tick starts; `opened`; the banner polls
//   closed  willClose       the controls that are being edited end their edits; `closing`, while the views live; the
//                           banner stops, watchers and listeners go, the set goes; count down; at the last window the
//                           tick stops, the kept logic goes, `lastClose`
//
// A window may close in the middle of a drag, and VSTGUI ends no edit then. A view that sends the edits of its drags by
// itself, not as a control (ADSRDisplay, StepPatternEditor), ends them in its own removed().
//
// Which window: a click acts on the window of its control, and a parameter, a state or data on every window (forEach).
// A callback that lives in a view must not hold a Window or a view by pointer, because VSTGUI can still call it after
// willClose. It holds `window.ref()`, which is null then.
//
// A window may close itself or another one, and open one, inside any function that is called from here. A set that
// closes meanwhile stays in memory until the outermost of these functions has returned.
//
// Calls for an unknown editor or a view in no window do nothing. A null editor is a key like any other, for headless
// tests. UI thread only, except anyOpen().
//
// No .cpp of the library KratePluginsShared may include this file (window_watcher.h says why).
// ==============================================================================

#include "per_editor_views.h"
#include "update_banner_view.h"
#include "view_slot.h"
#include "watched_control.h"
#include "window_watcher.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/icontrollistener.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <list>
#include <optional>
#include <utility>
#include <vector>

namespace Krate::Plugins {

template <typename Views>
class EditorWindows {
public:
    class Window;

    /// What a callback keeps of its window. The controller outlives its editors, so the ref never outlives `windows_`.
    class WindowRef {
    public:
        WindowRef() = default;
        /// The window, nullptr once it has closed.
        [[nodiscard]] Window* get() const noexcept { return windows_ == nullptr ? nullptr : windows_->living(id_); }

    private:
        friend EditorWindows;
        WindowRef(EditorWindows* windows, std::uint64_t id) noexcept : windows_(windows), id_(id) {}

        EditorWindows* windows_ = nullptr;
        std::uint64_t id_ = 0;
    };

    /// The set of one editor. Only EditorWindows makes one that works.
    class Window {
    public:
        Window() = default;
        ~Window() { release(); }
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;
        Window(Window&&) = delete;
        Window& operator=(Window&&) = delete;

        Views views{};
        Views* operator->() noexcept { return &views; }

        /// Null in headless calls without an editor.
        [[nodiscard]] VSTGUI::VST3Editor* editor() const noexcept { return editor_; }
        /// The frame of its own editor; null without one.
        [[nodiscard]] VSTGUI::CFrame* frame() const noexcept { return frame_.get(); }
        /// From didOpen to willClose; already false in `closing`.
        [[nodiscard]] bool isOpen() const noexcept { return state_ == State::Open; }
        [[nodiscard]] WindowRef ref() const noexcept { return WindowRef(windows_, id_); }

        /// Calls `handler(window, id)` at every change of one of `params`, until the window closes. With `atOnce` also
        /// now, with the first id: the window shows the start value, and no other window hears of it. A null in
        /// `params` is left out.
        void watch(const std::vector<Steinberg::Vst::Parameter*>& params,
                   std::function<void(Window&, Steinberg::Vst::ParamID)> handler, bool atOnce = true) {
            if (isGone())
                return;
            const WindowWatcher::Handler forThis = [this, handler = std::move(handler)](Steinberg::Vst::ParamID id) {
                run([&handler, id](Window& window) { handler(window, id); });
            };
            watchers_.push_back(Steinberg::owned(new WindowWatcher(params, forThis)));
            if (!atOnce)
                return;
            for (auto* parameter : params) {
                if (parameter != nullptr) {
                    forThis(parameter->getInfo().id);
                    return;
                }
            }
        }

        /// Calls `onValue(window, control)` when the control changes, until the control or the window goes.
        void listen(VSTGUI::CControl* control, std::function<void(Window&, VSTGUI::CControl&)> onValue) {
            if (control == nullptr || isGone())
                return;
            if (windows_->callbackDepth_ == 0)  // else one of them may be running
                listeners_.remove_if([](const Listener& listener) { return listener.isDone(); });
            listeners_.emplace_back(*this, *control, std::move(onValue));
        }

    private:
        friend EditorWindows;

        enum class State : std::uint8_t { Built, Open, Closing, Closed };

        class Listener final : public VSTGUI::IControlListener {
        public:
            Listener(Window& window, VSTGUI::CControl& control,
                     std::function<void(Window&, VSTGUI::CControl&)> onValue)
                : window_(window), onValue_(std::move(onValue)) {
                control_.emplace(this).watch(&control);
            }
            ~Listener() override = default;
            Listener(const Listener&) = delete;
            Listener& operator=(const Listener&) = delete;
            Listener(Listener&&) = delete;
            Listener& operator=(Listener&&) = delete;
            [[nodiscard]] bool isDone() const { return !control_ || control_->get() == nullptr; }
            void disconnect() { control_.reset(); }

            void valueChanged(VSTGUI::CControl* control) override {
                window_.run([this, control](Window& window) { onValue_(window, *control); });
            }

        private:
            Window& window_;
            std::function<void(Window&, VSTGUI::CControl&)> onValue_;
            std::optional<WatchedControl> control_;
        };

        /// The open of its editor has failed: the frame came and went without a didOpen. The next editor may have the
        /// same address, so this set is no window any more.
        [[nodiscard]] bool isDead() const noexcept {
            return state_ == State::Built && hadFrame_ && frame_.get() == nullptr;
        }
        [[nodiscard]] bool isGone() const noexcept { return state_ == State::Closed || isDead(); }

        /// Only while the caller holds the editor: later its address may be anybody's.
        void rememberFrame() {
            if (frame_.get() == nullptr && editor_ != nullptr)
                frame_ = editor_->getFrame();
            hadFrame_ = hadFrame_ || frame_.get() != nullptr;
        }

        /// Runs one function for this window; a set that it closes lives until it has returned.
        template <typename Function>
        void run(const Function& function) {
            if (isGone())
                return;
            const CallbackScope scope(*windows_);
            function(*this);
        }

        /// Ends everything that could still call for this window. The set itself may live on for a while.
        void release() {
            state_ = State::Closed;
            if (auto* banner = banner_.get())
                banner->stopPolling();
            for (const auto& watcher : watchers_)
                watcher->deactivate();
            watchers_.clear();
            for (Listener& listener : listeners_)
                listener.disconnect();
        }

        EditorWindows* windows_ = nullptr;
        std::uint64_t id_ = 0;
        VSTGUI::VST3Editor* editor_ = nullptr;
        ViewSlot<VSTGUI::CFrame> frame_;
        bool hadFrame_ = false;
        State state_ = State::Built;
        ViewSlot<UpdateBannerView> banner_;
        std::vector<Steinberg::IPtr<WindowWatcher>> watchers_;
        std::list<Listener> listeners_;  // a list: the controls hold their addresses
    };

    /// Every one may be empty.
    struct Hooks {
        std::function<void(Window&)> created;     ///< the set was made: the start values of the selection
        std::function<void()> firstOpen;          ///< 0 -> 1 windows, before `opened`
        std::function<void(Window&)> opened;      ///< every open: watchers, overlays, show the present state
        std::function<void(Window&)> closing;     ///< every close, while the views live
        std::function<void()> lastClose;          ///< 1 -> 0 windows, after everything of the window was released
        std::function<void()> tick;               ///< once per tick, first: take the data
        std::function<void(Window&)> tickWindow;  ///< then for every open window: show it
        std::uint32_t tickIntervalMs = 0;         ///< 0: no tick
    };

    /// Hides the frames of the open windows, so that a bulk change repaints them once. Its end shows and repaints
    /// those that are still open. A guard inside another one finds them hidden and leaves them to the outer one.
    class InvalidationGuard {
    public:
        ~InvalidationGuard() {
            for (const WindowRef& ref : hidden_) {
                Window* const window = ref.get();
                if (window == nullptr || window->frame() == nullptr)
                    continue;
                window->frame()->setVisible(true);
                window->frame()->invalid();
            }
        }
        InvalidationGuard(const InvalidationGuard&) = delete;
        InvalidationGuard& operator=(const InvalidationGuard&) = delete;
        InvalidationGuard(InvalidationGuard&&) = delete;
        InvalidationGuard& operator=(InvalidationGuard&&) = delete;

    private:
        friend EditorWindows;
        explicit InvalidationGuard(EditorWindows& windows) {
            windows.forEach([this](Window& window) {
                if (!window.isOpen() || window.frame() == nullptr || !window.frame()->isVisible())
                    return;
                window.frame()->setVisible(false);
                hidden_.push_back(window.ref());
            });
        }

        std::vector<WindowRef> hidden_;
    };

    EditorWindows() = default;
    ~EditorWindows() { releaseKept(); }
    EditorWindows(const EditorWindows&) = delete;
    EditorWindows& operator=(const EditorWindows&) = delete;
    EditorWindows(EditorWindows&&) = delete;
    EditorWindows& operator=(EditorWindows&&) = delete;

    /// In Controller::initialize, before any window.
    void configure(Hooks hooks) { hooks_ = std::move(hooks); }

    void didOpen(VSTGUI::VST3Editor* editor) {
        const CallbackScope scope(*this);  // keeps `window` valid when a hook closes it
        Window& window = of(editor);
        if (window.state_ != Window::State::Built)
            return;
        window.state_ = Window::State::Open;
        if (++openCount_ == 1) {
            call(hooks_.firstOpen);
            if (wantsTick())
                timer_ = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>([this](VSTGUI::CVSTGUITimer*) { tick(); },
                                                                 hooks_.tickIntervalMs);
        }
        call(hooks_.opened, window);
        if (auto* banner = window.banner_.get(); banner != nullptr && window.isOpen())
            banner->startPolling();
    }

    void willClose(VSTGUI::VST3Editor* editor) {
        Window* const window = windows_.find(editor);
        if (window == nullptr || window->state_ == Window::State::Closing)
            return;
        if (window->state_ == Window::State::Built) {  // it never opened, so it is not counted
            drop(*window);
            return;
        }
        window->state_ = Window::State::Closing;
        window->run([](const Window& closing) { endEdits(closing.frame()); });
        call(hooks_.closing, *window);
        drop(*window);
        if (--openCount_ > 0)
            return;
        timer_ = nullptr;
        releaseKept();
        call(hooks_.lastClose);
    }

    /// Closes what is open, oldest first, and drops every set. The host may still hold the views and call willClose.
    void terminate() {
        const std::uint64_t end = nextId_;
        std::uint64_t id = 0;
        while (Window* const window = next(id, end)) {
            id = window->id_;
            willClose(window->editor_);
        }
        releaseKept();
    }

    /// The set of `editor`, made at the first call that names it. The reference stays valid until the window closes.
    [[nodiscard]] Window& of(VSTGUI::VST3Editor* editor) {
        if (Window* const known = windows_.find(editor)) {
            if (!known->isDead()) {
                known->rememberFrame();
                return *known;
            }
            drop(*known);
        }
        Window& window = windows_.of(editor);
        window.windows_ = this;
        window.id_ = nextId_++;
        window.editor_ = editor;
        window.rememberFrame();
        call(hooks_.created, window);
        return window;
    }

    /// The window that shows `view`; nullptr when none of this controller does. A view that is not attached knows no
    /// frame (a headless test never attaches one), so each window is searched for it.
    [[nodiscard]] Window* windowOf(const VSTGUI::CView* view) {
        if (view == nullptr)
            return nullptr;
        const VSTGUI::CFrame* const itsFrame = view->getFrame();
        auto* const sought = const_cast<VSTGUI::CView*>(view);  // NOLINT(cppcoreguidelines-pro-type-const-cast): isChild
        Window* found = nullptr;
        windows_.forEach([&](Window& window) {
            const VSTGUI::CFrame* const frame = window.frame();
            if (found != nullptr || frame == nullptr)
                return;
            if (itsFrame != nullptr ? itsFrame == frame : frame->isChild(sought, true))
                found = &window;
        });
        return found;
    }

    /// Every living set, also one whose views are being built. One that `function` makes is not visited.
    template <typename Function>
    void forEach(Function function) {
        const CallbackScope scope(*this);
        const std::uint64_t end = nextId_;
        std::uint64_t id = 0;
        while (Window* const window = next(id, end)) {
            id = window->id_;
            if (!window->isDead())
                function(*window);
        }
    }
    /// The same for a reader: `function` neither opens nor closes a window.
    template <typename Function>
    void forEach(Function function) const {
        windows_.forEach([&function](const Window& window) {
            if (!window.isDead())
                function(window);
        });
    }

    /// Any thread.
    [[nodiscard]] bool anyOpen() const noexcept { return openCount_ > 0; }
    [[nodiscard]] int openCount() const noexcept { return openCount_; }

    /// Kept from now to the last close, then deactivated and released.
    void keepWhileOpen(Steinberg::IPtr<ParameterLogic> logic) {
        if (logic)
            kept_.push_back(std::move(logic));
    }

    /// The slot for createSharedEditorView. The banner in it polls while the window is open.
    [[nodiscard]] ViewSlot<UpdateBannerView>& banner(VSTGUI::VST3Editor* editor) { return of(editor).banner_; }

    [[nodiscard]] InvalidationGuard hideFrames() { return InvalidationGuard(*this); }

    // For presentation code and ...ForTest functions only: a click or a parameter never means "the newest window".
    /// The set that was made last among those that live; nullptr when none does.
    [[nodiscard]] const Views* newest() const noexcept {
        const Window* const window = newestWindow();
        return window == nullptr ? nullptr : &window->views;
    }
    [[nodiscard]] VSTGUI::VST3Editor* newestEditor() const noexcept {
        const Window* const window = newestWindow();
        return window == nullptr ? nullptr : window->editor_;
    }

    /// What the timer does. Nothing without an open window.
    void tickForTest() { tick(); }
    [[nodiscard]] bool wantsTick() const noexcept { return anyOpen() && hooks_.tickIntervalMs != 0; }
    /// The timer object exists. On Linux without a run loop it never fires.
    [[nodiscard]] bool hasTimerForTest() const noexcept { return timer_ != nullptr; }

private:
    /// While one exists, sets that close are kept in `closed_`.
    class CallbackScope {
    public:
        explicit CallbackScope(EditorWindows& windows) : windows_(windows) { ++windows_.callbackDepth_; }
        ~CallbackScope() {
            --windows_.callbackDepth_;
            windows_.deleteClosed();
        }
        CallbackScope(const CallbackScope&) = delete;
        CallbackScope& operator=(const CallbackScope&) = delete;
        CallbackScope(CallbackScope&&) = delete;
        CallbackScope& operator=(CallbackScope&&) = delete;

    private:
        EditorWindows& windows_;
    };

    void call(const std::function<void()>& hook) {
        if (!hook)
            return;
        const CallbackScope scope(*this);
        hook();
    }
    void call(const std::function<void(Window&)>& hook, Window& window) {
        if (hook)
            window.run(hook);
    }

    /// Every control in the frame that is being edited ends its edits, and keeps its value. The host may do anything
    /// when it hears of one, so the views are held until the last has ended.
    static void endEdits(const VSTGUI::CFrame* frame) {
        if (frame == nullptr)
            return;
        std::vector<VSTGUI::SharedPointer<VSTGUI::CControl>> controls;
        frame->getChildViewsOfType<VSTGUI::CControl>(controls, true);
        for (const auto& control : controls) {
            while (control->isEditing())
                control->endEdit();
        }
    }

    void tick() {
        if (!wantsTick())
            return;
        const CallbackScope scope(*this);
        call(hooks_.tick);
        forEach([this](Window& window) {
            if (window.isOpen())
                call(hooks_.tickWindow, window);
        });
    }

    /// The oldest set with an id above `after` and below `end`. The store keeps the sets in the order of their ids.
    [[nodiscard]] Window* next(std::uint64_t after, std::uint64_t end) noexcept {
        Window* found = nullptr;
        windows_.forEach([&](Window& window) {
            if (found == nullptr && window.id_ > after && window.id_ < end)
                found = &window;
        });
        return found;
    }
    [[nodiscard]] Window* living(std::uint64_t id) noexcept {
        Window* const window = next(id - 1, id + 1);
        return window == nullptr || window->isDead() ? nullptr : window;
    }
    [[nodiscard]] const Window* newestWindow() const noexcept {
        const Window* newest = nullptr;
        forEach([&newest](const Window& window) { newest = &window; });
        return newest;
    }

    void drop(Window& window) {
        window.release();
        closed_.push_back(windows_.take(window.editor_));
        deleteClosed();
    }
    void deleteClosed() {
        if (callbackDepth_ > 0)
            return;
        std::list<PerEditorViews<Window>> going;
        going.swap(closed_);
    }
    void releaseKept() {
        for (const auto& logic : kept_)
            logic->deactivate();
        kept_.clear();
    }

    Hooks hooks_;
    PerEditorViews<Window> windows_;
    std::list<PerEditorViews<Window>> closed_;  // one set each
    int callbackDepth_ = 0;
    std::uint64_t nextId_ = 1;
    std::atomic<int> openCount_{0};
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
    std::vector<Steinberg::IPtr<ParameterLogic>> kept_;
};

} // namespace Krate::Plugins
