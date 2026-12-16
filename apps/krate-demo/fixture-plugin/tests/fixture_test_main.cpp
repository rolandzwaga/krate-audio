// Krate Demo fixture tests: Catch2 main (specs/krate-demo-phase3 plan §7.1; FR-006, SC-002).
// A case that runs no assertion fails (WarnAbout::NoAssertions), so a case cannot pass vacuously.

#include <catch2/catch_session.hpp>
#include <enable_ftz_daz.h>
#include <krate/dsp/core/simd_dispatch.h>

// Provide moduleHandle symbol required by VST3 SDK's moduleinit.cpp, as plugins/shared/tests/test_main.cpp does.
void* moduleHandle = nullptr;  // NOLINT(misc-use-internal-linkage,cppcoreguidelines-avoid-non-const-global-variables): moduleinit.cpp declares `extern void* moduleHandle;` and links against this exact definition

int main(int argc, char* argv[]) {
    enableFTZDAZ();
    Krate::DSP::pinSimdDispatchForTests();   // one SIMD target on every runner (simd_dispatch.h)

    Catch::Session session;
    const int parsed = session.applyCommandLine(argc, argv);
    if (parsed != 0)
        return parsed;
    // Or-ed after applyCommandLine, so a command line -w keeps its own bits and NoAssertions is always on.
    auto& config = session.configData();
    config.warnings = static_cast<Catch::WarnAbout::What>(config.warnings | Catch::WarnAbout::NoAssertions);
    return session.run();
}
