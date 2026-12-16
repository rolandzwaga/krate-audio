#pragma once
// Krate Demo fixture: the editor (specs/krate-demo-phase3 plan §3.3 row fixture_editor, "UI thread and timer"; DS6,
// FR-004, FR-010). Derives from KrateVST3Editor and never calls enableZoom, so it writes no remembered zoom; no update
// banner, version label or zoom view. Its open hook creates the drain timer on the UI thread and its close hook stops it
// (DS6). Frozen.

#include "ui/krate_vst3_editor.h"

#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/vstguibase.h"

namespace Krate::DemoFixture {

class FixtureEditor : public Krate::Plugins::KrateVST3Editor {
public:
    FixtureEditor(Steinberg::Vst::EditController* controller, VSTGUI::UTF8StringPtr templateName,
                  VSTGUI::UTF8StringPtr uidescPath);

protected:
    bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& type) override;
    void PLUGIN_API close() override;

private:
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
};

} // namespace Krate::DemoFixture
