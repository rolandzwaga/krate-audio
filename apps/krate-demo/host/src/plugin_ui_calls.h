// Krate Demo host: the ONE wrapper of every IEditController / IEditController2 / IPlugView / content-scale call, and
// of IComponent::getState / setState (plan §3.16, PD10; FR-124, FR-061). Each PluginUiCalls method first checks the
// calling thread: off the UI thread it calls sync::noteOffUiCall(name), then makes the call (FR-124 counts, it does not
// refuse; the class holds no log, the seam counter is the record). This file's .cpp is the only host/src file that
// calls these interface methods.
#pragma once

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstunits.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <utility>

namespace Krate::DemoHost {

// IComponent::getState / setState, in this file so the state calls stay in the one wrapper file (plan §7.5).
class PluginComponentCalls {
public:
    explicit PluginComponentCalls(Steinberg::Vst::IComponent* component);
    Steinberg::tresult getState(Steinberg::IBStream* state); // the caller records the tresult and thread
    Steinberg::tresult setState(Steinberg::IBStream* state); // the caller records the tresult and thread

private:
    Steinberg::Vst::IComponent* component_;
};

// Virtual so a test can record calls through a derived double (mirror_test.cpp). PluginSession::ui() returns one
// object for the session's life, rebound on load / unload / recreate, so EditorWindow and Mirror may hold a reference.
class PluginUiCalls {
public:
    explicit PluginUiCalls(Steinberg::Vst::IEditController* controller);
    virtual ~PluginUiCalls();
    PluginUiCalls(const PluginUiCalls&) = delete;
    PluginUiCalls& operator=(const PluginUiCalls&) = delete;

    void rebind(Steinberg::Vst::IEditController* controller) noexcept; // UI thread; nullptr = no plugin
    [[nodiscard]] bool bound() const noexcept;

    // IEditController
    virtual Steinberg::int32 getParameterCount();
    virtual Steinberg::tresult getParameterInfo(Steinberg::int32 index, Steinberg::Vst::ParameterInfo& info);
    virtual Steinberg::tresult getParamStringByValue(Steinberg::Vst::ParamID id, double value,
                                                     Steinberg::Vst::String128 string);
    virtual double getParamNormalized(Steinberg::Vst::ParamID id);
    virtual Steinberg::tresult setParamNormalized(Steinberg::Vst::ParamID id, double value);
    virtual Steinberg::tresult setComponentState(Steinberg::IBStream* state);
    virtual Steinberg::tresult setControllerState(Steinberg::IBStream* state); // IEditController::setState
    virtual Steinberg::tresult getControllerState(Steinberg::IBStream* state); // IEditController::getState
    virtual Steinberg::tresult setComponentHandler(Steinberg::Vst::IComponentHandler* handler);
    virtual Steinberg::IPlugView* createEditorView(); // createView(ViewType::kEditor); the caller owns one reference

    // IMidiMapping and IUnitInfo, optional interfaces of the controller (specs/krate-demo-phase25 plan §3.1). Without
    // the interface: false, and nothing is asked. bus: the event input bus index.
    [[nodiscard]] virtual bool hasMidiMapping(); // IMidiMapping, queried in rebind()
    virtual bool getMidiControllerAssignment(std::int32_t bus, std::int16_t channel, std::int16_t controller,
                                             Steinberg::Vst::ParamID& id);
    virtual bool getUnitByBus(std::int32_t bus, std::int32_t channel, Steinberg::Vst::UnitID& unit);

    // IPlugView
    virtual Steinberg::tresult isPlatformTypeSupported(Steinberg::IPlugView* view, Steinberg::FIDString type);
    virtual Steinberg::tresult attached(Steinberg::IPlugView* view, void* parent, Steinberg::FIDString type);
    virtual Steinberg::tresult removed(Steinberg::IPlugView* view);
    // Called at the end of removed(), on the UI thread: every way an editor closes passes there
    // (specs/krate-demo-phase12 plan §3.1 "Editor closed", FR-005). Set once by HostApp.
    void setRemovedObserver(std::function<void()> observer) { removedObserver_ = std::move(observer); }
    virtual Steinberg::tresult getSize(Steinberg::IPlugView* view, Steinberg::ViewRect* size);
    virtual Steinberg::tresult onSize(Steinberg::IPlugView* view, Steinberg::ViewRect* newSize);
    virtual Steinberg::tresult onFocus(Steinberg::IPlugView* view, Steinberg::TBool state);
    virtual Steinberg::tresult canResize(Steinberg::IPlugView* view);
    virtual Steinberg::tresult checkSizeConstraint(Steinberg::IPlugView* view, Steinberg::ViewRect* rect);
    virtual Steinberg::tresult setFrame(Steinberg::IPlugView* view, Steinberg::IPlugFrame* frame);

    // IPlugViewContentScaleSupport (queried from the view). The origin is counted (SC-050): HostRequest only from
    // EditorWindow::setContentScale (window.setContentScale, and the remembered scale a reopen restores).
    enum class ScaleOrigin : std::uint8_t { HostRequest, Other };
    [[nodiscard]] virtual bool supportsContentScale(Steinberg::IPlugView* view);
    virtual Steinberg::tresult setContentScaleFactor(Steinberg::IPlugView* view, float factor, ScaleOrigin origin);
    struct ScaleCalls {
        std::uint64_t hostRequest = 0;
        std::uint64_t other = 0;
    };
    [[nodiscard]] ScaleCalls scaleCalls() const noexcept; // read by tests through HostTestAccess

private:
    friend struct HostTestAccess;

    Steinberg::Vst::IEditController* controller_;
    Steinberg::IPtr<Steinberg::Vst::IMidiMapping> midiMapping_; // rebind() sets both; released by rebind(nullptr)
    Steinberg::IPtr<Steinberg::Vst::IUnitInfo> unitInfo_;
    std::atomic<std::uint64_t> scaleHostRequest_{0};
    std::atomic<std::uint64_t> scaleOther_{0};
    std::function<void()> removedObserver_;
};

} // namespace Krate::DemoHost
