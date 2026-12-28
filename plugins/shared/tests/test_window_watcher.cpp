// ==============================================================================
// WindowWatcher (specs/krate-demo-phase27: FR-006, SC-004)
// ==============================================================================
// A watcher listens to its parameters from its construction to deactivate(), and leaves no dependent and no reference
// behind. The dependents are counted by the SDK's own UpdateHandler.
// ==============================================================================

#include "ui/window_watcher.h"

#include "base/source/updatehandler.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <type_traits>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::Plugins::ParameterLogic;
using Krate::Plugins::WindowWatcher;
using Steinberg::IDependent;
using Steinberg::IPtr;
using Steinberg::owned;
using Steinberg::UpdateHandler;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::Parameter;

// The parameters hold the watcher's address.
static_assert(!std::is_copy_constructible_v<WindowWatcher>);
static_assert(!std::is_copy_assignable_v<WindowWatcher>);

IPtr<Parameter> makeParameter(ParamID id) {
    UpdateHandler::instance();  // a parameter takes no dependent before the handler exists
    Steinberg::Vst::ParameterInfo info{};
    info.id = id;
    return owned(new Parameter(info));
}

std::size_t dependentsOf(Parameter* parameter) {
    return UpdateHandler::instance()->countDependencies(parameter);
}

void flushQueued() {
    UpdateHandler::instance()->triggerDeferedUpdates();
}

/// A watcher that writes the id of every call into `calls`.
IPtr<WindowWatcher> makeWatcher(const std::vector<Parameter*>& watched, std::vector<ParamID>& calls) {
    return owned(new WindowWatcher(watched, [&calls](ParamID id) { calls.push_back(id); }));
}

TEST_CASE("Shared_WindowWatcher_OneDependentPerParameterWhileItLives", "[editor-windows][window-watcher]") {
    const auto first = makeParameter(11);
    const auto second = makeParameter(22);
    const auto other = makeParameter(33);
    CHECK(dependentsOf(first) == 0);
    CHECK(dependentsOf(second) == 0);

    std::vector<ParamID> calls;
    // A plugin passes what getParameterObject answers, which is null for an id that is not registered.
    auto watcher = makeWatcher({first, nullptr, second}, calls);
    CHECK(dependentsOf(first) == 1);
    CHECK(dependentsOf(second) == 1);
    CHECK(dependentsOf(other) == 0);
    CHECK(first->getRefCount() == 2);
    CHECK(second->getRefCount() == 2);

    SECTION("until it is deactivated") {
        const IPtr<ParameterLogic> logic = watcher;
        logic->deactivate();
        CHECK(dependentsOf(first) == 0);
        CHECK(dependentsOf(second) == 0);
        first->setNormalized(0.5);
        CHECK(calls.empty());
    }
    SECTION("until it is destroyed") {}

    watcher = nullptr;
    CHECK(dependentsOf(first) == 0);
    CHECK(dependentsOf(second) == 0);
    CHECK(first->getRefCount() == 1);
    CHECK(second->getRefCount() == 1);
    second->setNormalized(0.5);
    CHECK(calls.empty());
}

TEST_CASE("Shared_WindowWatcher_ASecondDeactivateDoesNothing", "[editor-windows][window-watcher]") {
    const auto parameter = makeParameter(11);
    std::vector<ParamID> callsOfThis;
    std::vector<ParamID> callsOfOther;
    const auto watcher = makeWatcher({parameter}, callsOfThis);
    const auto otherWindow = makeWatcher({parameter}, callsOfOther);
    CHECK(dependentsOf(parameter) == 2);

    for (int round = 1; round <= 2; ++round) {
        INFO("deactivate no. " << round);
        watcher->deactivate();
        CHECK(dependentsOf(parameter) == 1);
        CHECK(parameter->getRefCount() == 3);
    }

    parameter->setNormalized(0.5);
    CHECK(callsOfThis.empty());
    CHECK(callsOfOther == std::vector<ParamID>{11});
}

TEST_CASE("Shared_WindowWatcher_AQueuedUpdateIsNotDeliveredAfterDeactivate", "[editor-windows][window-watcher]") {
    const auto parameter = makeParameter(11);
    std::vector<ParamID> calls;
    const auto watcher = makeWatcher({parameter}, calls);

    parameter->deferUpdate();
    CHECK(calls.empty());
    flushQueued();
    CHECK(calls == std::vector<ParamID>{11});  // a queued update does arrive while it listens
    calls.clear();

    SECTION("it was the only one that listens") {
        parameter->deferUpdate();
        watcher->deactivate();
        flushQueued();
    }
    SECTION("another window still listens") {  // the update stays in the queue, for the other one
        std::vector<ParamID> callsOfOther;
        const auto otherWindow = makeWatcher({parameter}, callsOfOther);
        parameter->deferUpdate();
        watcher->deactivate();
        flushQueued();
        CHECK(callsOfOther == std::vector<ParamID>{11});
    }
    SECTION("a delivery that reaches it all the same") {
        watcher->deactivate();
        watcher->update(parameter, IDependent::kChanged);
    }
    CHECK(calls.empty());
}

TEST_CASE("Shared_WindowWatcher_GivesTheIdOfTheParameterThatChanged", "[editor-windows][window-watcher]") {
    const auto first = makeParameter(11);
    const auto second = makeParameter(22);
    std::vector<ParamID> calls;
    const auto watcher = makeWatcher({first, second}, calls);
    CHECK(calls.empty());  // the start value is the caller's part

    second->setNormalized(0.5);
    first->setNormalized(0.25);
    second->setNormalized(0.75);
    CHECK(calls == std::vector<ParamID>{22, 11, 22});
}

TEST_CASE("Shared_WindowWatcher_OnlyAChangeCounts", "[editor-windows][window-watcher]") {
    const auto parameter = makeParameter(11);
    std::vector<ParamID> calls;
    const auto watcher = makeWatcher({parameter}, calls);

    parameter->changed(IDependent::kWillChange);
    parameter->changed(IDependent::kWillDestroy);
    parameter->changed(IDependent::kDestroyed);
    CHECK(calls.empty());
    parameter->changed(IDependent::kChanged);
    CHECK(calls == std::vector<ParamID>{11});
}

TEST_CASE("Shared_WindowWatcher_OneReferenceAfterOwned", "[editor-windows][window-watcher]") {
    const auto parameter = makeParameter(11);
    const int livingBefore = WindowWatcher::liveCountForTest();
    std::vector<ParamID> calls;
    auto watcher = makeWatcher({parameter}, calls);
    CHECK(watcher->getRefCount() == 1);
    CHECK(WindowWatcher::liveCountForTest() == livingBefore + 1);

    parameter->setNormalized(0.5);
    CHECK(calls.size() == 1);
    CHECK(watcher->getRefCount() == 1);  // a call leaves no reference behind

    watcher = nullptr;
    CHECK(WindowWatcher::liveCountForTest() == livingBefore);
}

TEST_CASE("Shared_WindowWatcher_TheLiveCountReturnsToItsFirstValue", "[editor-windows][window-watcher]") {
    const auto parameter = makeParameter(11);
    const int livingBefore = WindowWatcher::liveCountForTest();
    std::vector<ParamID> calls;
    std::vector<IPtr<WindowWatcher>> watchers;
    for (int i = 1; i <= 3; ++i) {
        watchers.push_back(makeWatcher({parameter}, calls));
        CHECK(WindowWatcher::liveCountForTest() == livingBefore + i);
    }

    watchers.front()->deactivate();
    CHECK(WindowWatcher::liveCountForTest() == livingBefore + 3);  // deactivated, but not released
    watchers.clear();
    CHECK(WindowWatcher::liveCountForTest() == livingBefore);
    CHECK(dependentsOf(parameter) == 0);
}

// A change may close a window: the one whose function runs, or another one.
TEST_CASE("Shared_WindowWatcher_ReleasedDuringADelivery", "[editor-windows][window-watcher]") {
    const auto parameter = makeParameter(11);
    const int livingBefore = WindowWatcher::liveCountForTest();
    std::vector<ParamID> calls;
    IPtr<WindowWatcher> closing;

    SECTION("by its own function, which still finishes") {
        int livingInTheCall = 0;
        closing = owned(new WindowWatcher({parameter}, [&, added = ParamID{7}](ParamID id) {
            closing->deactivate();
            closing = nullptr;
            livingInTheCall = WindowWatcher::liveCountForTest();
            calls.push_back(id + added);  // `added` lives in the function object itself
        }));
        parameter->setNormalized(0.5);
        CHECK(livingInTheCall == livingBefore + 1);
        CHECK(calls == std::vector<ParamID>{18});
        CHECK(WindowWatcher::liveCountForTest() == livingBefore);
        CHECK(dependentsOf(parameter) == 0);
    }
    SECTION("by the function of another window, before its own turn") {
        int callsOfOther = 0;
        const auto otherWindow = owned(new WindowWatcher({parameter}, [&](ParamID) {
            ++callsOfOther;
            closing = nullptr;
        }));
        closing = makeWatcher({parameter}, calls);
        parameter->setNormalized(0.5);
        CHECK(callsOfOther == 1);
        CHECK(calls.empty());
        CHECK(WindowWatcher::liveCountForTest() == livingBefore + 1);
        CHECK(dependentsOf(parameter) == 1);
    }
}

}} // namespace KRATE_UNITY_ID
