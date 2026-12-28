// Krate Demo host tests: Catch2 main (specs/krate-demo-phase5 plan §7.1 "Executable rules"; tasks.md T003 item 2). The
// fixture tests' main (apps/krate-demo/fixture-plugin/tests/fixture_test_main.cpp), plus per-monitor-v2 DPI awareness
// set through the editorhost's User32Library (window.h) before the session runs, as the host process sets it.
// A case that runs no assertion fails (WarnAbout::NoAssertions), so a case cannot pass vacuously.

#include <catch2/catch_session.hpp>
#include <enable_ftz_daz.h>
#include <krate/dsp/core/simd_dispatch.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "public.sdk/samples/vst-hosting/editorhost/source/platform/win32/window.h"

// Provide moduleHandle symbol required by VST3 SDK's moduleinit.cpp, as plugins/shared/tests/test_main.cpp does.
void* moduleHandle = nullptr;  // NOLINT(misc-use-internal-linkage,cppcoreguidelines-avoid-non-const-global-variables): moduleinit.cpp declares `extern void* moduleHandle;` and links against this exact definition

int main(int argc, char* argv[]) {
    enableFTZDAZ();
    Krate::DSP::pinSimdDispatchForTests();   // one SIMD target on every runner (simd_dispatch.h)
    // The host's editor window is DPI-aware per monitor (v2); the in-process cases see the same scale messages.
    Steinberg::Vst::EditorHost::User32Library::instance().setProcessDpiAwarenessContext(
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    Catch::Session session;
    const int parsed = session.applyCommandLine(argc, argv);
    if (parsed != 0)
        return parsed;
    // Or-ed after applyCommandLine, so a command line -w keeps its own bits and NoAssertions is always on.
    auto& config = session.configData();
    config.warnings = static_cast<Catch::WarnAbout::What>(config.warnings | Catch::WarnAbout::NoAssertions);
    return session.run();
}
