// ==============================================================================
// Shared Plugin Tests Main
// ==============================================================================
// Provides Catch2 main() function for the shared plugin tests executable.
// ==============================================================================

#include <catch2/catch_session.hpp>
#include <enable_ftz_daz.h>
#include <krate/dsp/core/simd_dispatch.h>

// Provide moduleHandle symbol required by VST3 SDK's moduleinit.cpp
// In a real plugin this comes from dllmain.cpp, but tests don't have DLL entry points.
void* moduleHandle = nullptr;  // NOLINT(misc-use-internal-linkage,cppcoreguidelines-avoid-non-const-global-variables): moduleinit.cpp declares `extern void* moduleHandle;` and links against this exact definition

int main(int argc, char* argv[]) {
    enableFTZDAZ();
    Krate::DSP::pinSimdDispatchForTests();   // one SIMD target on every runner (simd_dispatch.h)
    return Catch::Session().run(argc, argv);
}
