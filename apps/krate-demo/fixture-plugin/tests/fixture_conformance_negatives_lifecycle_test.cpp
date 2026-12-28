// Krate Demo fixture tests: the seeded negatives of the lifecycle table (specs/krate-demo-phase17 tasks.md T104; plan §7.2;
// FR-033, FR-039).

#include "fixture_conformance_support.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Presentation::OperationStatus;
using Presentation::PresentationOperation;

FixtureViewState viewsOf(BrokenFixture& broken) {
    return FixtureTestAccess::views(broken.session().controller());
}

// Only after an editor was really open: before the first one the status stays right.
void statusOpenAfterClose(BrokenFixture& broken) {
    const auto closed = std::make_shared<std::atomic<bool>>(false);   // a second thread may ask for the status
    auto& hooks = broken.hooks();
    hooks.openEditor = [closed, open = std::move(hooks.openEditor)] {
        const bool opened = open();
        if (opened)
            closed->store(false);
        return opened;
    };
    hooks.closeEditor = [&broken, closed, close = std::move(hooks.closeEditor)] {
        const bool wasOpen = viewsOf(broken).editorOpen;
        close();
        if (wasOpen)
            closed->store(true);
    };
    broken.changeAnswers<Presentation::LifecycleResponse>(
        PresentationOperation::GetLifecycleStatus, [closed](Presentation::LifecycleResponse& response) {
            if (!closed->load() || !response.result.has_value())
                return;
            response.result->editorExists = true;
            response.result->editorVisible = true;
            response.result->operationsAvailable = true;
        });
}

void actionAcceptedWithoutEditor(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::ActionResponse>(
        PresentationOperation::PerformPresentationAction, [](Presentation::ActionResponse& response) {
            if (!response.error.has_value() || response.error->code != Presentation::ErrorCode::EditorUnavailable)
                return;
            response.status = OperationStatus::Accepted;
            response.error.reset();
        });
}

void operationOpenOverClose(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::OperationStatusResponse>(
        PresentationOperation::GetOperationStatus, [](Presentation::OperationStatusResponse& response) {
            if (!response.result.has_value() || !response.result->error.has_value() ||
                response.result->error->reason != "editor_closed")
                return;
            response.result->status = OperationStatus::Pending;
            response.result->results.clear();   // only an ended operation has them
            response.result->error.reset();
        });
}

// The new editor really shows the old tab, so its views, its state and its events agree with each other.
void newEditorOnOldTab(BrokenFixture& broken) {
    const auto leftTab = std::make_shared<std::string>();
    auto& hooks = broken.hooks();
    hooks.closeEditor = [&broken, leftTab, close = std::move(hooks.closeEditor)] {
        if (const FixtureViewState views = viewsOf(broken); views.editorOpen)
            *leftTab = views.selectedTab;
        close();
    };
    hooks.openEditor = [&broken, leftTab, open = std::move(hooks.openEditor), click = hooks.selectTabAsUser,
                        tick = hooks.tick] {
        const bool wasOpen = viewsOf(broken).editorOpen;
        if (!open())
            return false;
        if (!wasOpen && !leftTab->empty() && viewsOf(broken).selectedTab != *leftTab) {
            click(*leftTab);
            tick();   // publishes it, so that the first state query sees it
        }
        return true;
    };
}

void emptyAnswerOnSecondThread(BrokenFixture& broken) {
    broken.changeCalls([uiThread = std::this_thread::get_id(), done = std::make_shared<std::atomic<bool>>(false)](
                           std::string_view operation, const std::string& request,
                           const BrokenFixture::RealCall& real) {
        if (std::this_thread::get_id() != uiThread && !done->exchange(true))
            return BrokenFixture::RawAnswer{.result = Steinberg::kResultOk, .document = {}};
        return real(operation, request);
    });
}

void eventAfterShutdown(BrokenFixture& broken) {
    auto& hooks = broken.hooks();
    hooks.terminateController = [&broken, terminate = std::move(hooks.terminateController)] {
        terminate();
        Presentation::ElementState hidden;
        hidden.visible = false;
        hidden.available = false;
        Presentation::PresentationEvent late;
        late.type = Presentation::EventType::ElementVisibilityChanged;
        late.elementId = "main.controls_tab";
        late.state = hidden;
        broken.sendEvent(late);
    };
}

// The first count is what the later ones are compared with.
void referenceLeft(BrokenFixture& broken) {
    auto& hooks = broken.hooks();
    hooks.referenceCount = [counted = std::make_shared<bool>(false), count = std::move(hooks.referenceCount)] {
        return count() + (std::exchange(*counted, true) ? 1U : 0U);
    };
}

} // namespace

std::vector<Negative> lifecycleNegatives() {
    return {
        // plan §7.2, lifecycle.status
        {.name = "the status says open after the editor has closed",
         .group = TestSupport::kLifecycleGroup,
         .expectedCheck = "lifecycle.status",
         .expectedElement = {},
         .breakIt = statusOpenAfterClose},
        // FR-046, contract row FR-043
        {.name = "an editor operation is accepted without an editor",
         .group = TestSupport::kLifecycleGroup,
         .expectedCheck = "lifecycle.no_editor",
         .expectedElement = {},
         .breakIt = actionAcceptedWithoutEditor},
        // FR-046, contract row FR-044
        {.name = "an operation stays open over the close",
         .group = TestSupport::kLifecycleGroup,
         .expectedCheck = "lifecycle.editor_closed",
         .expectedElement = {},
         .breakIt = operationOpenOverClose},
        // plan §7.2, lifecycle.new_editor
        {.name = "the second editor starts on the tab the first one had left",
         .group = TestSupport::kLifecycleGroup,
         .expectedCheck = "lifecycle.new_editor",
         .expectedElement = {},
         .breakIt = newEditorOnOldTab},
        // plan §7.2, lifecycle.concurrent
        {.name = "one call from the second thread returns kResultOk with an empty document",
         .group = TestSupport::kLifecycleGroup,
         .expectedCheck = "lifecycle.concurrent",
         .expectedElement = {},
         .breakIt = emptyAnswerOnSecondThread},
        // FR-046, contract row FR-045
        {.name = "an event after shutdown",
         .group = TestSupport::kLifecycleGroup,
         .expectedCheck = "lifecycle.after_shutdown",
         .expectedElement = {},
         .breakIt = eventAfterShutdown},
        // plan §7.2, lifecycle.references
        {.name = "the reference count is one higher at the end",
         .group = TestSupport::kLifecycleGroup,
         .expectedCheck = "lifecycle.references",
         .expectedElement = {},
         .breakIt = referenceLeft},
    };
}

TEST_CASE("KrateDemoFixture_ConformanceNegatives_Lifecycle", "[krate-demo][fixture][conformance]") {
    runNegatives(lifecycleNegatives());
}

} // namespace Krate::DemoFixture::Test
