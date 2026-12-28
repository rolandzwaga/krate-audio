#if defined(_WIN32)

#include "logging_component_handler.h"

#include "thread_log.h"

#include <nlohmann/json.hpp>

#include <string_view>
#include <utility>

namespace KrateDemo::Probe {

namespace {

// No C++ exception crosses a PLUGIN_API boundary (plan §3.2.9): a log line that cannot be written is dropped.
void logLine(ThreadLog& log, std::string_view event, const nlohmann::json& fields) noexcept
{
    try {
        log.line(event, fields);
    } catch (...) { // NOLINT(bugprone-empty-catch) a probe log failure must not unwind into the plugin
    }
}

std::string threadNameOrEmpty()
{
    const char* name = ThreadLog::threadName();
    return name != nullptr ? std::string(name) : std::string();
}

std::string iidString(const Steinberg::TUID iid)
{
    Steinberg::char8 text[33] {};
    Steinberg::FUID::fromTUID(iid).toString(text); // funknown.cpp:290 (32 hex digits)
    return text;
}

} // namespace

IMPLEMENT_REFCOUNT(LoggingComponentHandler)

Steinberg::tresult PLUGIN_API LoggingComponentHandler::queryInterface(const Steinberg::TUID _iid, void** obj)
{
    using Steinberg::FUnknownPrivate::iidEqual;
    Steinberg::tresult result = Steinberg::kNoInterface;
    *obj = nullptr;
    if (iidEqual(_iid, Steinberg::FUnknown::iid) || iidEqual(_iid, Steinberg::Vst::IComponentHandler::iid)) {
        addRef();
        *obj = static_cast<Steinberg::Vst::IComponentHandler*>(this);
        result = Steinberg::kResultOk;
    } else if (iidEqual(_iid, Steinberg::Vst::IComponentHandler2::iid)) {
        addRef();
        *obj = static_cast<Steinberg::Vst::IComponentHandler2*>(this);
        result = Steinberg::kResultOk;
    }
    try {
        logLine(log_, "handler_query", {{"iid", iidString(_iid)}, {"answered", result == Steinberg::kResultOk}});
    } catch (...) { // NOLINT(bugprone-empty-catch) iidString may throw bad_alloc; the answer stands without the line
    }
    return result;
}

LoggingComponentHandler::LoggingComponentHandler(ThreadLog& log)
: log_(log), uiThread_(Steinberg::Vst::ThreadChecker::create())
{
    FUNKNOWN_CTOR
}

LoggingComponentHandler::~LoggingComponentHandler()
{
    FUNKNOWN_DTOR
}

void LoggingComponentHandler::setPerformEditSink(PerformEditSink sink)
{
    sink_ = std::move(sink);
}

std::vector<LoggingComponentHandler::Call> LoggingComponentHandler::takeCalls()
{
    const std::scoped_lock lock(callsMutex_);
    return std::exchange(calls_, {});
}

void LoggingComponentHandler::record(const char* call, Steinberg::Vst::ParamID id, double value, int32_t flags) noexcept
{
    try {
        Call entry {.call = call, .id = id, .value = value, .flags = flags, .thread = threadNameOrEmpty(),
                    .ns = ThreadLog::nowNs()};
        logLine(log_, "handler",
                {{"call", entry.call}, {"id", id}, {"value", value}, {"flags", flags}});
        const std::scoped_lock lock(callsMutex_);
        calls_.push_back(std::move(entry));
    } catch (...) { // NOLINT(bugprone-empty-catch) bad_alloc / a lock failure must not unwind into the plugin
    }
}

Steinberg::tresult PLUGIN_API LoggingComponentHandler::beginEdit(Steinberg::Vst::ParamID id)
{
    record("beginEdit", id, 0.0, 0);
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API LoggingComponentHandler::performEdit(Steinberg::Vst::ParamID id,
                                                                   Steinberg::Vst::ParamValue valueNormalized)
{
    // Plan §3.2.5 "parameter queue": the parameter queue has one producer, the UI thread. A call on another thread
    // is recorded and refused, never queued.
    if (!uiThread_ || !uiThread_->test()) {
        record("performEdit (refused: not the UI thread)", id, valueNormalized, 0);
        return Steinberg::kResultFalse;
    }
    record("performEdit", id, valueNormalized, 0);
    if (sink_) {
        try {
            sink_(id, valueNormalized);
        } catch (...) {
            record("performEdit (sink failed)", id, valueNormalized, 0);
            return Steinberg::kResultFalse;
        }
    }
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API LoggingComponentHandler::endEdit(Steinberg::Vst::ParamID id)
{
    record("endEdit", id, 0.0, 0);
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API LoggingComponentHandler::restartComponent(Steinberg::int32 flags)
{
    // The flags are recorded as the plugin sent them (RestartFlags, ivsteditcontroller.h); the spike acts on none.
    record("restartComponent", 0, 0.0, flags);
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API LoggingComponentHandler::setDirty(Steinberg::TBool state)
{
    record("setDirty", 0, state ? 1.0 : 0.0, 0);
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API LoggingComponentHandler::requestOpenEditor(Steinberg::FIDString name)
{
    try {
        logLine(log_, "handler_request_open_editor", {{"name", name ? std::string(name) : std::string("<null>")}});
    } catch (...) { // NOLINT(bugprone-empty-catch) the call is still recorded below
    }
    record("requestOpenEditor", 0, 0.0, 0);
    return Steinberg::kResultFalse;
}

Steinberg::tresult PLUGIN_API LoggingComponentHandler::startGroupEdit()
{
    record("startGroupEdit", 0, 0.0, 0);
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API LoggingComponentHandler::finishGroupEdit()
{
    record("finishGroupEdit", 0, 0.0, 0);
    return Steinberg::kResultOk;
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
