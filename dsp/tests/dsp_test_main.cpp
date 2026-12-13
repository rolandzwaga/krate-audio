// ==============================================================================
// Shared Catch2 entry point for all KrateDSP test executables.
// ==============================================================================
// The dsp_tests suite was split into one executable per layer (dsp_core_tests,
// dsp_primitives_tests, ...). Each needs a main, and each must enable FTZ/DAZ so
// denormal handling matches the audio-thread runtime before any test runs.
// ==============================================================================

#include <catch2/catch_session.hpp>
#include <enable_ftz_daz.h>
#include <krate/dsp/core/simd_dispatch.h>

int main(int argc, char* argv[]) {
    enableFTZDAZ();
    Krate::DSP::pinSimdDispatchForTests();   // one SIMD target on every runner (simd_dispatch.h)
    return Catch::Session().run(argc, argv);
}
