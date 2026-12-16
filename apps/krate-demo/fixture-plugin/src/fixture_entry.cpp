// Krate Demo fixture: the VST3 factory (specs/krate-demo-phase3 plan §3.3 "Sources", FR-001). The bundle is built from
// this file only; everything else comes from the core library. The probe variant (FR-103) compiles the same file with
// KRATE_DEMO_FIXTURE_PROBE_POPUPS, which selects its own class IDs and names in fixture_ids.h.

#include "fixture_controller.h"
#include "fixture_ids.h"
#include "fixture_processor.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

BEGIN_FACTORY_DEF("Krate Audio", "", "")

    DEF_CLASS2(INLINE_UID_FROM_FUID(Krate::DemoFixture::kFixtureProcessorUID),
               PClassInfo::kManyInstances,
               kVstAudioEffectClass,
               Krate::DemoFixture::kFixtureName,
               Vst::kDistributable,
               "Fx",
               "0.1.0",
               kVstVersionString,
               Krate::DemoFixture::FixtureProcessor::createInstance)

    DEF_CLASS2(INLINE_UID_FROM_FUID(Krate::DemoFixture::kFixtureControllerUID),
               PClassInfo::kManyInstances,
               kVstComponentControllerClass,
               Krate::DemoFixture::kFixtureControllerName,
               0,
               "",
               "0.1.0",
               kVstVersionString,
               Krate::DemoFixture::FixtureController::createInstance)

END_FACTORY
