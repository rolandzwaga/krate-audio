// Krate Demo fixture tests: the seeded negatives of the hooks table (specs/krate-demo-phase17 tasks.md T106; plan
// §7.2; FR-020, FR-021, FR-037, FR-039).
//
// A finding of this table must also say which hook is missing or which check did not run, and runNegatives() looks at no
// text. So the case below runs its rows itself, in the same way: every group unbroken once, then each row broken.
// EXPECTED RED until T111 to T117.

#include "fixture_conformance_support.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Hooks = TestSupport::PresentationConformanceHooks;

constexpr std::array kGroups{TestSupport::kInterfaceGroup, TestSupport::kBehaviourGroup, TestSupport::kSchemaGroup,
                             TestSupport::kLifecycleGroup, TestSupport::kThreadingGroup};

// SC-013, "a hook that is missing": one row per hook, with a group that has a due check which needs it. `name` is the one
// that the probe gives the hook. The hang guard has a default, and an empty forbiddenOutsideSchema says "no such name".
struct MissingHook {
    std::string_view name, group;
    void (*remove)(Hooks&);
};

constexpr std::array kMissingHooks{
    MissingHook{.name = "openEditor",
                .group = TestSupport::kLifecycleGroup,
                .remove = [](Hooks& hooks) { hooks.openEditor = nullptr; }},
    MissingHook{.name = "closeEditor",
                .group = TestSupport::kLifecycleGroup,
                .remove = [](Hooks& hooks) { hooks.closeEditor = nullptr; }},
    MissingHook{.name = "tick",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.tick = nullptr; }},
    MissingHook{.name = "transport",
                .group = TestSupport::kInterfaceGroup,
                .remove = [](Hooks& hooks) { hooks.transport = nullptr; }},
    MissingHook{.name = "takeEvents",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.takeEvents = nullptr; }},
    MissingHook{.name = "observeEvents",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.observeEvents = nullptr; }},
    MissingHook{.name = "readViews",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.readViews = nullptr; }},
    MissingHook{.name = "walkEditor",
                .group = TestSupport::kSchemaGroup,
                .remove = [](Hooks& hooks) { hooks.walkEditor = nullptr; }},
    MissingHook{.name = "shownRect",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.shownRect = nullptr; }},
    MissingHook{.name = "drawnHighlights",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.drawnHighlights = nullptr; }},
    MissingHook{.name = "drawnTooltips",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.drawnTooltips = nullptr; }},
    MissingHook{.name = "tooltipTextOf",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.tooltipTextOf = nullptr; }},
    // Unset, which is not the statement NoZoom of the unbroken fixture; then a zoom of which one half is missing.
    MissingHook{.name = "zoom",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.zoom = std::monostate{}; }},
    MissingHook{.name = "zoom.setZoom",
                .group = TestSupport::kBehaviourGroup,
                .remove =
                    [](Hooks& hooks) {
                        hooks.zoom = TestSupport::ZoomHooks{.setZoom = nullptr, .setContentScale = [](double) {}};
                    }},
    MissingHook{.name = "zoom.setContentScale",
                .group = TestSupport::kBehaviourGroup,
                .remove =
                    [](Hooks& hooks) {
                        hooks.zoom = TestSupport::ZoomHooks{.setZoom = [](int) {}, .setContentScale = nullptr};
                    }},
    MissingHook{.name = "selectTabAsUser",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.selectTabAsUser = nullptr; }},
    MissingHook{.name = "advanceClock",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.advanceClock = nullptr; }},
    MissingHook{.name = "failApplyOn",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.failApplyOn = nullptr; }},
    MissingHook{.name = "stopFailing",
                .group = TestSupport::kBehaviourGroup,
                .remove = [](Hooks& hooks) { hooks.stopFailing = nullptr; }},
    MissingHook{.name = "terminateController",
                .group = TestSupport::kLifecycleGroup,
                .remove = [](Hooks& hooks) { hooks.terminateController = nullptr; }},
    MissingHook{.name = "reinitializeController",
                .group = TestSupport::kLifecycleGroup,
                .remove = [](Hooks& hooks) { hooks.reinitializeController = nullptr; }},
    MissingHook{.name = "referenceCount",
                .group = TestSupport::kLifecycleGroup,
                .remove = [](Hooks& hooks) { hooks.referenceCount = nullptr; }},
    MissingHook{.name = "audio.startProcessing",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.audio.startProcessing = nullptr; }},
    MissingHook{.name = "audio.processBlock",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.audio.processBlock = nullptr; }},
    MissingHook{.name = "audio.stopProcessing",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.audio.stopProcessing = nullptr; }},
    MissingHook{.name = "audio.parameterValues",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.audio.parameterValues = nullptr; }},
    MissingHook{.name = "audio.componentState",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.audio.componentState = nullptr; }},
    MissingHook{.name = "audio.hostEdits",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.audio.hostEdits = nullptr; }},
    MissingHook{.name = "audio.automatedValues",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.audio.automatedValues = nullptr; }},
    MissingHook{.name = "counters",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.counters = nullptr; }},
    MissingHook{.name = "setAudioThread",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.setAudioThread = nullptr; }},
    MissingHook{.name = "violateAudioLock",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.violateAudioLock = nullptr; }},
    MissingHook{.name = "violateUiThread",
                .group = TestSupport::kThreadingGroup,
                .remove = [](Hooks& hooks) { hooks.violateUiThread = nullptr; }},
    MissingHook{.name = "forbiddenNames",
                .group = TestSupport::kInterfaceGroup,
                .remove = [](Hooks& hooks) { hooks.forbiddenNames.clear(); }},
};

Negative withoutHook(const MissingHook& missing) {
    return {.name = missing.name,
            .group = missing.group,
            .expectedCheck = "hook.missing",
            .expectedElement = {},
            .breakIt = [remove = missing.remove](BrokenFixture& broken) { remove(broken.hooks()); }};
}

// SC-013, "an operation that never ends", with the guard set short through its hook. Only the first operation that the
// probe waits for never ends, so that the run has one long wait and the checks behind it can do their work.
Negative operationThatNeverEnds() {
    return {.name = "an operation never ends",
            .group = TestSupport::kBehaviourGroup,
            .expectedCheck = "wait.guard",
            .expectedElement = {},
            .breakIt = [](BrokenFixture& broken) {
                broken.hooks().hangGuard = std::chrono::milliseconds{200};
                const auto endless = std::make_shared<Presentation::OperationId>(0);   // 0: none yet
                broken.changeAnswers<Presentation::OperationStatusResponse>(
                    Presentation::PresentationOperation::GetOperationStatus,
                    [endless](Presentation::OperationStatusResponse& response) {
                        if (!response.result.has_value())
                            return;
                        if (*endless == 0)
                            *endless = response.result->operationId;
                        if (response.result->operationId != *endless)
                            return;
                        response.result->status = Presentation::OperationStatus::Pending;
                        response.result->results.clear();   // these two belong to an operation that has ended
                        response.result->error.reset();
                    });
            }};
}

// Plan 7.2, `checks.not_run`: without a schema no part of a group runs, so every check that is always due counts 0.
Negative noSchema() {
    return {.name = "the plugin gives no schema, so no check runs",
            .group = TestSupport::kSchemaGroup,
            .expectedCheck = "checks.not_run",
            .expectedElement = {},
            .breakIt = [](BrokenFixture& broken) {
                broken.changeCalls([](std::string_view operation, const std::string& request,
                                      const BrokenFixture::RealCall& real) {
                    if (operation ==
                        Presentation::toWireName(Presentation::PresentationOperation::GetPresentationSchema))
                        return BrokenFixture::RawAnswer{};   // refused
                    return real(operation, request);
                });
            }};
}

TestSupport::ConformanceReport runBroken(const Negative& negative) {
    FixtureSession session;
    BrokenFixture broken(session);
    negative.breakIt(broken);
    return runConformanceGroup(negative.group, broken.hooks());
}

// A finding of this check whose text begins with `textStart`.
bool hasFinding(const TestSupport::ConformanceReport& report, std::string_view check, std::string_view textStart) {
    return std::any_of(report.findings.begin(), report.findings.end(),
                       [check, textStart](const TestSupport::ConformanceFinding& finding) {
                           return finding.check == check && finding.text.starts_with(textStart);
                       });
}

std::string allFindings(const TestSupport::ConformanceReport& report) {
    std::string text = "findings:\n";
    for (const TestSupport::ConformanceFinding& finding : report.findings)
        text += finding.check + " [" + finding.elementId + "] " + finding.text + "\n";
    return text;
}

} // namespace

std::vector<Negative> hooksNegatives() {
    std::vector<Negative> negatives;
    negatives.reserve(kMissingHooks.size() + 2);
    for (const MissingHook& missing : kMissingHooks)
        negatives.push_back(withoutHook(missing));
    negatives.push_back(operationThatNeverEnds());
    negatives.push_back(noSchema());
    return negatives;
}

TEST_CASE("KrateDemoFixture_ConformanceNegatives_Hooks", "[krate-demo][fixture][conformance]") {
    for (const std::string_view group : kGroups) {
        DYNAMIC_SECTION("unbroken: " << group) {
            FixtureSession session;
            BrokenFixture unbroken(session);
            // The counterpart of the row "zoom": the statement NoZoom gives no finding.
            REQUIRE(std::holds_alternative<TestSupport::NoZoom>(unbroken.hooks().zoom));
            const TestSupport::ConformanceReport report = runConformanceGroup(group, unbroken.hooks());
            INFO(allFindings(report));
            CHECK(report.findings.empty());
        }
    }

    for (const MissingHook& missing : kMissingHooks) {
        DYNAMIC_SECTION("missing: " << missing.name) {
            const TestSupport::ConformanceReport report = runBroken(withoutHook(missing));
            INFO(allFindings(report));
            CHECK(hasFinding(report, "hook.missing", std::string(missing.name) + ":"));
        }
    }

    SECTION("the hang guard ends one wait, and the group goes on") {
        TestSupport::ConformanceReport report = runBroken(operationThatNeverEnds());
        INFO(allFindings(report));
        CHECK(hasFinding(report, "wait.guard", "waited for the end of an operation"));
        // The first wait is in the sweep. These two are the first and the last check of the part that follows it.
        CHECK(report.checks["changes.atomic"] > 0U);
        CHECK(report.checks["operations.identifiers"] > 0U);
    }

    SECTION("a group whose checks could not run says so") {
        const TestSupport::ConformanceReport report = runBroken(noSchema());
        INFO(allFindings(report));
        CHECK(hasFinding(report, "checks.not_run", "schema.element_shown:"));
    }

    SECTION("one due check with the count 0 is the one finding") {
        FixtureSession session;
        BrokenFixture unbroken(session);
        TestSupport::ConformanceReport ofTheRun;
        const TestSupport::detail::ProbeRun run(unbroken.hooks(), ofTheRun);   // for the fixture's own schema
        REQUIRE(run.isReady());

        TestSupport::ConformanceReport report;
        for (const TestSupport::ConformanceCheck& check : TestSupport::kConformanceChecks)
            report.checks[std::string(check.name)] = 1;
        for (const std::string_view group : kGroups)
            TestSupport::detail::reportChecksNotRun(report, run.offered(), group);
        INFO(allFindings(report));
        REQUIRE(report.findings.empty());

        report.checks["tooltip.text"] = 0;
        for (const std::string_view group : kGroups)
            TestSupport::detail::reportChecksNotRun(report, run.offered(), group);
        INFO(allFindings(report));
        CHECK(report.findings.size() == 1U);
        CHECK(hasFinding(report, "checks.not_run", "tooltip.text:"));
    }
}

} // namespace Krate::DemoFixture::Test
