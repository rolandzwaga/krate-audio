// ==============================================================================
// Disrumpo Test Main
// ==============================================================================
// Provides Catch2 main() function for the Disrumpo test executable.
// ==============================================================================

#include <catch2/catch_session.hpp>
#include <enable_ftz_daz.h>
#include <krate/dsp/core/simd_dispatch.h>

// Provide moduleHandle symbol required by VST3 SDK's moduleinit.cpp
// (needed when linking controller.cpp or any full VST3 component)
void* moduleHandle = nullptr;

int main(int argc, char* argv[]) {
    enableFTZDAZ();
    Krate::DSP::pinSimdDispatchForTests();   // one SIMD target on every runner (simd_dispatch.h)
    return Catch::Session().run(argc, argv);
}
