// Krate Demo Phase 1 host spike: IComponentHandler that logs every plugin-to-host edit call (FR-021, FR-031 check 5).
// Never shipped.
#pragma once

#include "public.sdk/source/common/threadchecker.h"
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace KrateDemo::Probe {

class ThreadLog;

// Construct it on the UI thread: that thread is the one performEdit accepts (plan §3.2.5 "parameter queue").
// IComponentHandler2 (ivsteditcontroller.h:307) is answered too, so a plugin that queries it has its setDirty /
// requestOpenEditor / group-edit calls logged; every queryInterface is logged with its answer.
class LoggingComponentHandler : public Steinberg::Vst::IComponentHandler, public Steinberg::Vst::IComponentHandler2 {
public:
    struct Call { std::string call; Steinberg::Vst::ParamID id; double value; int32_t flags; std::string thread; int64_t ns; };
    // Runs on the UI thread only, inside performEdit. T016 wires it to ProcessLoop::queueParam with
    // toController=false (FR-031 check 5).
    using PerformEditSink = std::function<void(Steinberg::Vst::ParamID, double)>;

    explicit LoggingComponentHandler(ThreadLog& log);
    virtual ~LoggingComponentHandler();
    LoggingComponentHandler(const LoggingComponentHandler&) = delete;
    LoggingComponentHandler& operator=(const LoggingComponentHandler&) = delete;

    void setPerformEditSink(PerformEditSink sink); // UI thread
    // Returns the calls recorded since the last takeCalls(), and clears them. Every call is also in the log already.
    std::vector<Call> takeCalls();

    //--- IComponentHandler (ivsteditcontroller.h:217)
    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override;
    // UI thread: logged, recorded, handed to the sink, kResultOk. Any other thread: logged, recorded as refused,
    // kResultFalse, never queued.
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id,
                                              Steinberg::Vst::ParamValue valueNormalized) override;
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID id) override;
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32 flags) override;

    //--- IComponentHandler2 (ivsteditcontroller.h:307)
    Steinberg::tresult PLUGIN_API setDirty(Steinberg::TBool state) override;
    // The spike opens no editor on the plugin's request: logged, kResultFalse.
    Steinberg::tresult PLUGIN_API requestOpenEditor(Steinberg::FIDString name) override;
    Steinberg::tresult PLUGIN_API startGroupEdit() override;
    Steinberg::tresult PLUGIN_API finishGroupEdit() override;

    DECLARE_FUNKNOWN_METHODS

private:
    void record(const char* call, Steinberg::Vst::ParamID id, double value, int32_t flags) noexcept;

    ThreadLog& log_;
    // Binds to the constructing thread (threadchecker_win32.cpp:43), as ConnectionProxy's does (connectionproxy.h:45).
    std::unique_ptr<Steinberg::Vst::ThreadChecker> uiThread_;
    PerformEditSink sink_;
    std::mutex callsMutex_; // calls may arrive on any thread the plugin chooses
    std::vector<Call> calls_;
};

} // namespace KrateDemo::Probe
