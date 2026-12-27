// Krate Demo host: the controller / view / component-state call wrapper (plan §3.16, PD10; FR-124, FR-150, SC-050).
// The only host/src file that calls IEditController, IPlugView, IPlugViewContentScaleSupport and IComponent::getState /
// setState methods (host-source-rules.test.mjs, rule 4). Every PluginUiCalls method counts a call made off the UI
// thread (sync::noteOffUiCall) and then makes it: FR-124 counts, it does not refuse.
#include "plugin_ui_calls.h"

#include "host_sync.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"

namespace Krate::DemoHost {

namespace {

using Steinberg::tresult;

// FR-124: the thread rule of every controller / view call. Counted, never refused (plan §3.16).
void requireUi(const char* name) noexcept
{
    if (sync::thisThreadRole() != sync::ThreadRole::Ui)
        sync::noteOffUiCall(name);
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// PluginComponentCalls

PluginComponentCalls::PluginComponentCalls(Steinberg::Vst::IComponent* component) : component_(component) {}

tresult PluginComponentCalls::getState(Steinberg::IBStream* state)
{
    if (component_ == nullptr)
        return Steinberg::kNotInitialized;
    return component_->getState(state);
}

tresult PluginComponentCalls::setState(Steinberg::IBStream* state)
{
    if (component_ == nullptr)
        return Steinberg::kNotInitialized;
    return component_->setState(state);
}

// ---------------------------------------------------------------------------------------------------------------------
// PluginUiCalls: IEditController

PluginUiCalls::PluginUiCalls(Steinberg::Vst::IEditController* controller) : controller_(nullptr)
{
    rebind(controller);
}

PluginUiCalls::~PluginUiCalls() = default;

void PluginUiCalls::rebind(Steinberg::Vst::IEditController* controller) noexcept
{
    controller_ = controller;
    // Both optional; null without a controller, so no reference outlives the instance.
    midiMapping_ = Steinberg::U::cast<Steinberg::Vst::IMidiMapping>(controller);
    unitInfo_ = Steinberg::U::cast<Steinberg::Vst::IUnitInfo>(controller);
}

bool PluginUiCalls::bound() const noexcept
{
    return controller_ != nullptr;
}

Steinberg::int32 PluginUiCalls::getParameterCount()
{
    requireUi("IEditController::getParameterCount");
    return controller_ != nullptr ? controller_->getParameterCount() : 0;
}

tresult PluginUiCalls::getParameterInfo(Steinberg::int32 index, Steinberg::Vst::ParameterInfo& info)
{
    requireUi("IEditController::getParameterInfo");
    return controller_ != nullptr ? controller_->getParameterInfo(index, info) : Steinberg::kNotInitialized;
}

tresult PluginUiCalls::getParamStringByValue(Steinberg::Vst::ParamID id, double value, Steinberg::Vst::String128 string)
{
    requireUi("IEditController::getParamStringByValue");
    return controller_ != nullptr ? controller_->getParamStringByValue(id, value, string) : Steinberg::kNotInitialized;
}

double PluginUiCalls::getParamNormalized(Steinberg::Vst::ParamID id)
{
    requireUi("IEditController::getParamNormalized");
    return controller_ != nullptr ? controller_->getParamNormalized(id) : 0.0;
}

tresult PluginUiCalls::setParamNormalized(Steinberg::Vst::ParamID id, double value)
{
    requireUi("IEditController::setParamNormalized");
    return controller_ != nullptr ? controller_->setParamNormalized(id, value) : Steinberg::kNotInitialized;
}

tresult PluginUiCalls::setComponentState(Steinberg::IBStream* state)
{
    requireUi("IEditController::setComponentState");
    return controller_ != nullptr ? controller_->setComponentState(state) : Steinberg::kNotInitialized;
}

tresult PluginUiCalls::setControllerState(Steinberg::IBStream* state)
{
    requireUi("IEditController::setState");
    return controller_ != nullptr ? controller_->setState(state) : Steinberg::kNotInitialized;
}

tresult PluginUiCalls::getControllerState(Steinberg::IBStream* state)
{
    requireUi("IEditController::getState");
    return controller_ != nullptr ? controller_->getState(state) : Steinberg::kNotInitialized;
}

tresult PluginUiCalls::setComponentHandler(Steinberg::Vst::IComponentHandler* handler)
{
    requireUi("IEditController::setComponentHandler");
    return controller_ != nullptr ? controller_->setComponentHandler(handler) : Steinberg::kNotInitialized;
}

Steinberg::IPlugView* PluginUiCalls::createEditorView()
{
    requireUi("IEditController::createView");
    return controller_ != nullptr ? controller_->createView(Steinberg::Vst::ViewType::kEditor) : nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// PluginUiCalls: IMidiMapping, IUnitInfo

bool PluginUiCalls::hasMidiMapping()
{
    return midiMapping_.get() != nullptr;
}

bool PluginUiCalls::getMidiControllerAssignment(std::int32_t bus, std::int16_t channel, std::int16_t controller,
                                                Steinberg::Vst::ParamID& id)
{
    requireUi("IMidiMapping::getMidiControllerAssignment");
    return midiMapping_.get() != nullptr &&
           midiMapping_->getMidiControllerAssignment(bus, channel, controller, id) == Steinberg::kResultTrue;
}

bool PluginUiCalls::getUnitByBus(std::int32_t bus, std::int32_t channel, Steinberg::Vst::UnitID& unit)
{
    requireUi("IUnitInfo::getUnitByBus");
    return unitInfo_.get() != nullptr &&
           unitInfo_->getUnitByBus(Steinberg::Vst::MediaTypes::kEvent, Steinberg::Vst::BusDirections::kInput, bus,
                                   channel, unit) == Steinberg::kResultTrue;
}

// ---------------------------------------------------------------------------------------------------------------------
// PluginUiCalls: IPlugView

tresult PluginUiCalls::isPlatformTypeSupported(Steinberg::IPlugView* view, Steinberg::FIDString type)
{
    requireUi("IPlugView::isPlatformTypeSupported");
    return view != nullptr ? view->isPlatformTypeSupported(type) : Steinberg::kInvalidArgument;
}

tresult PluginUiCalls::attached(Steinberg::IPlugView* view, void* parent, Steinberg::FIDString type)
{
    requireUi("IPlugView::attached");
    return view != nullptr ? view->attached(parent, type) : Steinberg::kInvalidArgument;
}

tresult PluginUiCalls::removed(Steinberg::IPlugView* view)
{
    requireUi("IPlugView::removed");
    if (view == nullptr)
        return Steinberg::kInvalidArgument;
    const tresult result = view->removed();
    if (removedObserver_) // FR-005 of specs/krate-demo-phase12: every way an editor closes passes here
        removedObserver_();
    return result;
}

tresult PluginUiCalls::getSize(Steinberg::IPlugView* view, Steinberg::ViewRect* size)
{
    requireUi("IPlugView::getSize");
    return view != nullptr ? view->getSize(size) : Steinberg::kInvalidArgument;
}

tresult PluginUiCalls::onSize(Steinberg::IPlugView* view, Steinberg::ViewRect* newSize)
{
    requireUi("IPlugView::onSize");
    return view != nullptr ? view->onSize(newSize) : Steinberg::kInvalidArgument;
}

tresult PluginUiCalls::onFocus(Steinberg::IPlugView* view, Steinberg::TBool state)
{
    requireUi("IPlugView::onFocus");
    return view != nullptr ? view->onFocus(state) : Steinberg::kInvalidArgument;
}

tresult PluginUiCalls::canResize(Steinberg::IPlugView* view)
{
    requireUi("IPlugView::canResize");
    return view != nullptr ? view->canResize() : Steinberg::kInvalidArgument;
}

tresult PluginUiCalls::checkSizeConstraint(Steinberg::IPlugView* view, Steinberg::ViewRect* rect)
{
    requireUi("IPlugView::checkSizeConstraint");
    return view != nullptr ? view->checkSizeConstraint(rect) : Steinberg::kInvalidArgument;
}

tresult PluginUiCalls::setFrame(Steinberg::IPlugView* view, Steinberg::IPlugFrame* frame)
{
    requireUi("IPlugView::setFrame");
    return view != nullptr ? view->setFrame(frame) : Steinberg::kInvalidArgument;
}

// ---------------------------------------------------------------------------------------------------------------------
// PluginUiCalls: IPlugViewContentScaleSupport

bool PluginUiCalls::supportsContentScale(Steinberg::IPlugView* view)
{
    requireUi("IPlugView::queryInterface(IPlugViewContentScaleSupport)");
    if (view == nullptr)
        return false;
    Steinberg::FUnknownPtr<Steinberg::IPlugViewContentScaleSupport> scale(view);
    return scale.getInterface() != nullptr;
}

tresult PluginUiCalls::setContentScaleFactor(Steinberg::IPlugView* view, float factor, ScaleOrigin origin)
{
    requireUi("IPlugViewContentScaleSupport::setContentScaleFactor");
    // SC-050: every attempt is counted by its origin, so a path that would forward a monitor scale shows up in `other`
    // even when the view does not support content scaling.
    if (origin == ScaleOrigin::HostRequest)
        scaleHostRequest_.fetch_add(1, std::memory_order_relaxed);
    else
        scaleOther_.fetch_add(1, std::memory_order_relaxed);
    if (view == nullptr)
        return Steinberg::kInvalidArgument;
    Steinberg::FUnknownPtr<Steinberg::IPlugViewContentScaleSupport> scale(view);
    if (scale.getInterface() == nullptr)
        return Steinberg::kNotImplemented;
    return scale->setContentScaleFactor(factor);
}

PluginUiCalls::ScaleCalls PluginUiCalls::scaleCalls() const noexcept
{
    return ScaleCalls{.hostRequest = scaleHostRequest_.load(std::memory_order_relaxed),
                      .other = scaleOther_.load(std::memory_order_relaxed)};
}

} // namespace Krate::DemoHost
