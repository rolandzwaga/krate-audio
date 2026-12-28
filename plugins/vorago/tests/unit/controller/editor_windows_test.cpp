// ==============================================================================
// Vorago - every editor window on its own (specs/krate-demo-phase27)
// ==============================================================================
// Hidden until the plugin has its fix. The reports go to std::cout and not into INFO: red-run.mjs reads them line by
// line, and Catch2 wraps the lines of an INFO.
// ==============================================================================

#include "editor_windows_hooks.h"

#include <catch2/catch_test_macros.hpp>

#include <iostream>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

void requireNoFindings(const Krate::TestSupport::EditorWindowsReport& report) {
    std::cout << report.text() << std::flush;
    REQUIRE(report.findings.empty());
}

/// The window shows this page and no other, and its strip says so.
void checkPageShown(const Krate::TestSupport::EditorWindowsProbeDetail::ProbeWindow& window, int page) {
    namespace Detail = VoragoTest::EditorWindowsHooksDetail;
    CHECK(Detail::visiblePages(window.frame()) == std::vector<int>{page});
    CHECK(std::cmp_equal(Detail::pageStrip(window.frame()).getSelectedSegment(), page));
}

TEST_CASE("Vorago_EditorWindows", "[.][vorago][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks()));
}

TEST_CASE("Vorago_EditorWindowsShort", "[.][vorago][controller][ui][editor-windows][lifecycle]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindowsShort(editorWindowsHooks()));
}

TEST_CASE("Vorago_TwoInstances", "[.][vorago][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkTwoInstances(editorWindowsHooks()));
}

// A pick of a page changes the window in which it was made. A window that opens later starts with the last pick.
TEST_CASE("Vorago_LastChosenSelection", "[.][vorago][controller][ui][editor-windows]") {
    using namespace Krate::TestSupport::EditorWindowsProbeDetail;
    using VoragoTest::EditorWindowsHooksDetail::pickPage;

    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const ProbeWindow& first = instance.open();
    const ProbeWindow& second = instance.open();
    instance.settle();
    REQUIRE(VoragoTest::EditorWindowsHooksDetail::visiblePages(first.frame()) == std::vector<int>{0});
    REQUIRE(VoragoTest::EditorWindowsHooksDetail::visiblePages(second.frame()) == std::vector<int>{0});
    checkPageShown(first, 0);
    checkPageShown(second, 0);

    pickPage(first.frame(), 3);
    instance.settle();
    checkPageShown(first, 3);
    checkPageShown(second, 0);

    const ProbeWindow& third = instance.open();
    checkPageShown(third, 3);
    checkPageShown(first, 3);
    checkPageShown(second, 0);

    // The pick made last counts, not the window that opened last.
    pickPage(second.frame(), 5);
    instance.settle();
    checkPageShown(second, 5);
    checkPageShown(first, 3);
    checkPageShown(third, 3);
    checkPageShown(instance.open(), 5);

    while (!instance.windows().empty())
        instance.close(*instance.windows().back());
    checkPageShown(instance.open(), 5);
}

}} // namespace KRATE_UNITY_ID
