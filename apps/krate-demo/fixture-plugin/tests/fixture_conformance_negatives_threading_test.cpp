// Krate Demo fixture tests: the seeded negatives of the threading table (specs/krate-demo-phase17 tasks.md T105; plan §7.2;
// FR-034 to FR-036, FR-039).

#include "fixture_conformance_support.h"

#include "fixture_ids.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

// ------------------------------------------------------------------------------
// The breaks. Each is called on the UI thread.
// ------------------------------------------------------------------------------

// Every action that the sweep asks for is followed by `fault`. The operations of the second thread are not.
void afterEachAction(BrokenFixture& broken, std::function<void()> fault) {
    broken.changeCalls([uiThread = std::this_thread::get_id(), fault = std::move(fault)](
                           std::string_view operation, const std::string& request,
                           const BrokenFixture::RealCall& real) {
        BrokenFixture::RawAnswer answer = real(operation, request);
        if (std::this_thread::get_id() == uiThread &&
            operation == Presentation::toWireName(Presentation::PresentationOperation::PerformPresentationAction))
            fault();
        return answer;
    });
}

// process() takes a lock of the presentation code, once per block. In every block, so that it does not matter when the
// probe names the audio thread and reads its counters.
void lockOnAudioThread(BrokenFixture& broken) {
    auto& processBlock = broken.hooks().audio.processBlock;
    processBlock = [&session = broken.session(), real = std::move(processBlock)] {
        {
            const std::scoped_lock lock(FixtureTestAccess::snapshotLock(session.controller()));
        }
        real();
    };
}

// One view change on another thread, in the first tick after the second thread has sent an operation. The UI thread
// waits for it, so two threads never touch the views at once.
void changeViewOffUiThread(BrokenFixture& broken) {
    const auto operationsRun = std::make_shared<std::atomic<bool>>(false);
    broken.changeCalls([operationsRun, uiThread = std::this_thread::get_id()](
                           std::string_view operation, const std::string& request,
                           const BrokenFixture::RealCall& real) {
        if (std::this_thread::get_id() != uiThread)
            operationsRun->store(true);
        return real(operation, request);
    });
    auto& tick = broken.hooks().tick;
    tick = [operationsRun, done = std::make_shared<bool>(false), violate = broken.hooks().violateUiThread,
            real = std::move(tick)] {
        if (operationsRun->load() && !std::exchange(*done, true))
            violate();
        real();
    };
}

// Bypass moves a little further with each action. Not the gain, which the automation moves too.
void moveParameterWithActions(BrokenFixture& broken) {
    afterEachAction(broken, [&session = broken.session()] {
        FixtureController& controller = session.controller();
        const Steinberg::Vst::ParamValue now = controller.getParamNormalized(kBypassId);
        static_cast<void>(controller.setParamNormalized(kBypassId, (now + 1.0) / 2.0));
    });
}

// Each reading is one byte longer than the one before, so any two of them differ.
void changeComponentState(BrokenFixture& broken) {
    auto& componentState = broken.hooks().audio.componentState;
    componentState = [readings = std::make_shared<std::size_t>(0), real = std::move(componentState)] {
        std::vector<std::uint8_t> state = real();
        state.resize(state.size() + (*readings)++);
        return state;
    };
}

// Each action also tells the host about an edit, of the value that the gain has already.
void sendEditWithActions(BrokenFixture& broken) {
    afterEachAction(broken, [&session = broken.session()] {
        FixtureController& controller = session.controller();
        static_cast<void>(controller.beginEdit(kGainId));
        static_cast<void>(controller.performEdit(kGainId, controller.getParamNormalized(kGainId)));
        static_cast<void>(controller.endEdit(kGainId));
    });
}

// The gain control stays at its default, which the automation of the hooks never sends.
void showOldGain(BrokenFixture& broken) {
    auto& walkEditor = broken.hooks().walkEditor;
    walkEditor = [real = std::move(walkEditor)] {
        TestSupport::FrameWalk walk = real();
        for (TestSupport::WalkedView& view : walk.views) {
            if (std::find(view.parameters.begin(), view.parameters.end(), static_cast<std::int32_t>(kGainId)) !=
                view.parameters.end())
                view.normalizedValue = 1.0f;
        }
        return walk;
    };
}

} // namespace

std::vector<Negative> threadingNegatives() {
    using TestSupport::kThreadingGroup;
    return {
        // FR-046, contract row FR-040: one violation of each
        {.name = "a presentation lock on the audio thread",
         .group = kThreadingGroup,
         .expectedCheck = "audio.lock",
         .expectedElement = {},
         .breakIt = lockOnAudioThread},
        // FR-046, contract row FR-040: one violation of each
        {.name = "a view change off the UI thread",
         .group = kThreadingGroup,
         .expectedCheck = "audio.ui_thread",
         .expectedElement = {},
         .breakIt = changeViewOffUiThread},
        // plan §7.2, audio.counter_blind: the seeded violation does nothing, the counter of the locks
        {.name = "the seeded lock on the audio thread does nothing",
         .group = kThreadingGroup,
         .expectedCheck = "audio.counter_blind",
         .expectedElement = {},
         .breakIt = [](BrokenFixture& broken) { broken.hooks().violateAudioLock = [] {}; }},
        // plan §7.2, audio.counter_blind: the seeded violation does nothing, the counter of the view changes
        {.name = "the seeded view change off the UI thread does nothing",
         .group = kThreadingGroup,
         .expectedCheck = "audio.counter_blind",
         .expectedElement = {},
         .breakIt = [](BrokenFixture& broken) { broken.hooks().violateUiThread = [] {}; }},
        // FR-046, contract row FR-036: a parameter that moved
        {.name = "an action moves a parameter",
         .group = kThreadingGroup,
         .expectedCheck = "audio.parameters",
         .expectedElement = {},
         .breakIt = moveParameterWithActions},
        // SC-013: a changed component state
        {.name = "the component state changes",
         .group = kThreadingGroup,
         .expectedCheck = "audio.component_state",
         .expectedElement = {},
         .breakIt = changeComponentState},
        // SC-013: an edit sent to the host
        {.name = "an action sends an edit to the host",
         .group = kThreadingGroup,
         .expectedCheck = "audio.host_edit",
         .expectedElement = {},
         .breakIt = sendEditWithActions},
        // SC-013: a control that shows an old value after an automation
        {.name = "a control shows an old value after an automation",
         .group = kThreadingGroup,
         .expectedCheck = "audio.automation",
         .expectedElement = {},
         .breakIt = showOldGain},
    };
}

TEST_CASE("KrateDemoFixture_ConformanceNegatives_Threading", "[krate-demo][fixture][conformance]") {
    const std::vector<Negative> negatives = threadingNegatives();
    runNegatives(negatives);
}

} // namespace Krate::DemoFixture::Test
