#pragma once
// Krate Demo fixture: transport candidate (c), the transport interface answered by the editor's IPlugView
// (specs/krate-demo-phase3 plan §3.5 row (c); FR-013 to FR-017). FixtureEditor::queryInterface tries this first and
// falls back to VST3Editor::queryInterface on any result but kResultOk. Frozen for G4; copied to
// specs/krate-demo/probes/records/P3-01/candidates/ and deleted by T040 (FR-106).

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/smartpointer.h"

namespace Krate::DemoFixture {

class FixtureCandidateResponder;

Steinberg::tresult fixtureCandidateCQueryInterface(FixtureCandidateResponder* responder,
                                                   Steinberg::IPtr<Steinberg::FUnknown>& cache,
                                                   const Steinberg::TUID iid, void** obj) noexcept;

} // namespace Krate::DemoFixture
