#pragma once

// ==============================================================================
// Presentation conformance probe (Krate Demo Phase 17, FR-019 to FR-039, plan section 3.14)
// ==============================================================================
// What any plugin with the Presentation API must satisfy, in one call. The probe knows the plugin only through the hooks
// and through the schema that the plugin returns; it picks its elements by type and action.
//
// Usage, in a registered test of the plugin:
//   Krate::TestSupport::PresentationConformanceHooks hooks;  // all sixteen rows, see presentation_conformance_run.h
//   Krate::TestSupport::checkPresentationConformance(hooks);
//
// The complete function prints one line and then asserts that there is no finding:
//   PRESENTATION-CONFORMANCE {"plugin":"...","groups":[...],"checks":{...},"types":{...},"actions":{...},"findings":0}
// `checks` says how many comparisons each check made. A check that the schema calls for and that made none is a finding
// `checks.not_run`; an empty hook that a check needs is a finding `hook.missing`.
//
// A group can run alone, for a seeded negative. It prints and asserts nothing. Every run terminates the controller at its
// end, and the next one initialises it again through the hook.
//
// This is the only file of the probe that a caller includes. UI thread only. The signatures are frozen by T090.
// ==============================================================================

#include "presentation_conformance_highlight.h"
#include "presentation_conformance_interface.h"
#include "presentation_conformance_lifecycle.h"
#include "presentation_conformance_operations.h"
#include "presentation_conformance_run.h"
#include "presentation_conformance_schema.h"
#include "presentation_conformance_sweep.h"
#include "presentation_conformance_threading.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <format>
#include <iostream>
#include <map>
#include <string>

namespace Krate::TestSupport {

namespace detail {

inline void behaviourChecks(ProbeRun& run) {
    sweepOnce(run, SweepScope::All);
    highlightRules(run);
    operationChecks(run);
}

/// {"name":count,...}. The names are fixed words of the probe and the contract, so nothing needs an escape.
[[nodiscard]] inline std::string countsAsJson(const std::map<std::string, std::size_t>& counts) {
    std::string json;
    for (const auto& [name, count] : counts) {
        json += std::format(R"({}"{}":{})", json.empty() ? "" : ",", name, count);
    }
    return "{" + json + "}";
}

[[nodiscard]] inline std::string conformanceLine(const ConformanceReport& report) {
    std::string groups;
    for (const std::string& group : report.groups) {
        groups += std::format(R"({}"{}")", groups.empty() ? "" : ",", group);
    }
    return std::format(
        R"(PRESENTATION-CONFORMANCE {{"plugin":"{}","groups":[{}],"checks":{},"types":{},"actions":{},"findings":{}}})",
        report.pluginId, groups, countsAsJson(report.checks), countsAsJson(report.types), countsAsJson(report.actions),
        report.findings.size());
}

}  // namespace detail

/// FR-023 to FR-025.
inline void runInterfaceGroup(const PresentationConformanceHooks& hooks, ConformanceReport& report) {
    detail::ProbeRun run(hooks, report);
    run.runGroup(kInterfaceGroup, detail::interfaceChecks);
}

/// FR-026 to FR-031.
inline void runBehaviourGroup(const PresentationConformanceHooks& hooks, ConformanceReport& report) {
    detail::ProbeRun run(hooks, report);
    run.runGroup(kBehaviourGroup, detail::behaviourChecks);
}

/// FR-032.
inline void runSchemaGroup(const PresentationConformanceHooks& hooks, ConformanceReport& report) {
    detail::ProbeRun run(hooks, report);
    run.runGroup(kSchemaGroup, detail::schemaChecks);
}

/// FR-033.
inline void runLifecycleGroup(const PresentationConformanceHooks& hooks, ConformanceReport& report) {
    detail::ProbeRun run(hooks, report);
    run.runGroup(kLifecycleGroup, detail::lifecycleChecks);
}

/// FR-034 to FR-036.
inline void runThreadingGroup(const PresentationConformanceHooks& hooks, ConformanceReport& report) {
    detail::ProbeRun run(hooks, report);
    run.runGroup(kThreadingGroup, detail::threadingChecks);
}

/// The `highlight.*` checks of the behaviour group alone (SC-014).
inline void runHighlightChecks(const PresentationConformanceHooks& hooks, ConformanceReport& report) {
    detail::ProbeRun run(hooks, report);
    if (run.isReady()) {
        run.recorder().runCheck("highlight.failed", [&run] {
            detail::sweepOnce(run, detail::SweepScope::HighlightsOnly);
            detail::highlightRules(run);
        });
    }
    detail::reportChecksNotRun(report, run.offered(), kBehaviourGroup, "highlight.");
}

/// Every group in one run. Asserts and prints nothing.
[[nodiscard]] inline ConformanceReport runPresentationConformance(const PresentationConformanceHooks& hooks) {
    ConformanceReport report;
    {
        detail::ProbeRun run(hooks, report);
        run.runGroup(kInterfaceGroup, detail::interfaceChecks);
        run.runGroup(kBehaviourGroup, detail::behaviourChecks);
        run.runGroup(kSchemaGroup, detail::schemaChecks);
        run.runGroup(kLifecycleGroup, detail::lifecycleChecks);
        run.runGroup(kThreadingGroup, detail::threadingChecks);
        detail::reportChecksNotRun(report, run.offered(), kAnyGroup);
    }
    return report;
}

/// The complete function: runs every group, prints the one line, then asserts 0 findings and names each one. Leaves the
/// report with the caller, who can ask it what was used.
inline void checkPresentationConformance(const PresentationConformanceHooks& hooks, ConformanceReport& report) {
    report = runPresentationConformance(hooks);
    std::cout << detail::conformanceLine(report) + "\n" << std::flush;

    std::string found;
    for (const ConformanceFinding& finding : report.findings) {
        found += std::format("{} [{}] {}\n", finding.check, finding.elementId, finding.text);
    }
    INFO(found);
    CHECK(report.findings.empty());
}

inline void checkPresentationConformance(const PresentationConformanceHooks& hooks) {
    ConformanceReport report;
    checkPresentationConformance(hooks, report);
}

}  // namespace Krate::TestSupport
