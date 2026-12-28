// Krate Demo Phase 1 host spike: the editor window (window mode only; plan §3.2.7; FR-034, FR-044, FR-047).
// Never shipped.
#pragma once

#include "public.sdk/samples/vst-hosting/editorhost/source/platform/iwindow.h"
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace KrateDemo::Probe {

class ThreadLog;

// editorhost.cpp:51-89 (WindowController) with two changes: onContentScaleFactorChanged records the value and does not
// forward it (FR-047), and resizeView is logged. Never IPlatform::kill (PD4): a failed attach or remove is recorded and
// logged instead, and closing the window does not quit the loop (edge case "Editor closed during a run").
class SpikeWindowController : public Steinberg::Vst::EditorHost::IWindowController, public Steinberg::IPlugFrame {
public:
    SpikeWindowController(const Steinberg::IPtr<Steinberg::IPlugView>& plugView, ThreadLog& log);
    ~SpikeWindowController() noexcept override;

    void onShow(Steinberg::Vst::EditorHost::IWindow& w) override;
    void onClose(Steinberg::Vst::EditorHost::IWindow& w) override;
    void onResize(Steinberg::Vst::EditorHost::IWindow& w, Steinberg::Vst::EditorHost::Size newSize) override;
    Steinberg::Vst::EditorHost::Size constrainSize(Steinberg::Vst::EditorHost::IWindow& w,
                                                   Steinberg::Vst::EditorHost::Size requestedSize) override;
    void onContentScaleFactorChanged(Steinberg::Vst::EditorHost::IWindow& window, float newScaleFactor) override;

    // IPlugFrame
    Steinberg::tresult PLUGIN_API resizeView(Steinberg::IPlugView* view, Steinberg::ViewRect* newSize) override;

    void closePlugView();
    // The last scale factor the platform offered (never forwarded); nullopt if none was offered.
    [[nodiscard]] std::optional<float> offeredContentScale() const noexcept;
    // The plug view while it is attached; null after closePlugView.
    [[nodiscard]] const Steinberg::IPtr<Steinberg::IPlugView>& plugView() const noexcept;
    // The attach result of onShow: kResultTrue when attached; the failing tresult otherwise (call in attachCall()).
    [[nodiscard]] Steinberg::tresult attachResult() const noexcept;
    [[nodiscard]] const char* attachCall() const noexcept;
    // True once the platform window called onClose (the user closed it, or the host did).
    [[nodiscard]] bool windowClosed() const noexcept;

private:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID _iid, void** obj) override;
    // As editorhost.cpp:82-85: a plug-in call of release must not destroy this object.
    Steinberg::uint32 PLUGIN_API addRef() override;
    Steinberg::uint32 PLUGIN_API release() override;

    ThreadLog& log_;
    Steinberg::IPtr<Steinberg::IPlugView> plugView_;
    Steinberg::Vst::EditorHost::IWindow* window_ = nullptr;
    bool resizeViewRecursionGuard_ = false;
    std::optional<float> offeredScale_;
    Steinberg::tresult attachResult_ = Steinberg::kNotInitialized;
    const char* attachCall_ = "attached";
    bool windowClosed_ = false;
};

struct ScaleCall {
    float value;
    Steinberg::tresult result;
    int32_t widthBefore, heightBefore, widthAfter, heightAfter;
};

class EditorSession {
public:
    explicit EditorSession(ThreadLog& log);
    EditorSession(const EditorSession&) = delete;
    EditorSession& operator=(const EditorSession&) = delete;

    nlohmann::json open(Steinberg::Vst::IEditController& controller, const std::string& title);
    nlohmann::json close();
    [[nodiscard]] nlohmann::json info() const;
    nlohmann::json contentScale(float factor);
    [[nodiscard]] void* hwnd() const noexcept; // a Win32 HWND; nullptr when closed
    [[nodiscard]] bool isOpen() const noexcept;
    [[nodiscard]] const std::vector<ScaleCall>& scaleCalls() const;

private:
    void destroyWindow();

    ThreadLog& log_;
    std::vector<ScaleCall> scaleCalls_;
    std::shared_ptr<SpikeWindowController> controller_;
    Steinberg::Vst::EditorHost::WindowPtr window_;
};

} // namespace KrateDemo::Probe
