#pragma once
// Krate Demo fixture: transport candidate (b), IMessage through the controller's connection point
// (specs/krate-demo-phase3 plan §3.5 row (b); FR-013 to FR-017). FixtureController::notify forwards here and falls back
// to the base class on kResultFalse (not a candidate message). Frozen for G4; copied to
// specs/krate-demo/probes/records/P3-01/candidates/ and deleted by T040 (FR-106).

#include "public.sdk/source/vst/vstcomponentbase.h"
#include "pluginterfaces/vst/ivstmessage.h"

namespace Krate::DemoFixture {

class FixtureCandidateResponder;

Steinberg::tresult fixtureCandidateBNotify(Steinberg::Vst::ComponentBase& self, FixtureCandidateResponder& responder,
                                           Steinberg::Vst::IMessage* message) noexcept;

} // namespace Krate::DemoFixture
