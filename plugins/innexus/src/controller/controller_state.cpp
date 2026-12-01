// ==============================================================================
// Edit Controller Implementation
// ==============================================================================

#include "controller.h"
#include "state/component_state.h"
#include "dsp/harmonic_snapshot_json.h"
#include "parameters/innexus_params.h"
#include "parameters/note_value_ui.h"
#include "plugin_ids.h"
#include "preset/innexus_preset_config.h"
#include "update/innexus_update_config.h"
#include "version.h"

#include "controller/views/harmonic_display_view.h"
#include "controller/views/confidence_indicator_view.h"
#include "controller/views/memory_slot_status_view.h"
#include "controller/views/evolution_position_view.h"
#include "controller/views/modulator_activity_view.h"
#include "controller/modulator_sub_controller.h"
#include "ui/adsr_expanded_overlay.h"
#include "controller/sample_drop_target.h"
#include "ui/adsr_display.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"
#include "ui/update_banner_view.h"
#include "display/shared_display_bridge.h"
#include "display/display_bridge_log.h"

#include "vstgui/uidescription/uiattributes.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cfileselector.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cviewcontainer.h"
#include "pluginterfaces/base/ibstream.h"
#include "public.sdk/source/common/memorystream.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace Innexus {

// ==============================================================================
// Controller state / preset snapshot (setComponentState, importSnapshotFromJson)
// ==============================================================================


// ==============================================================================
// Set Component State (FR-056: Restore controller parameters from processor state)
// ==============================================================================
// The one reader of the Innexus state layout (state/component_state.h), the one
// the processor loads with, then one mapping to normalized parameters. Host
// loads and preset-browser loads (loadComponentStateWithNotify mirrors through
// here) are the same path.
Steinberg::tresult PLUGIN_API Controller::setComponentState(
    Steinberg::IBStream* state)
{
    // The snapshot holds the 8 memory slots (about 12 KB): off the stack
    auto loaded = std::make_unique<ComponentState>();
    if (readComponentState(state, *loaded) != Steinberg::kResultOk)
        return Steinberg::kResultFalse;

    componentStateToController(*loaded,
        [this](Steinberg::Vst::ParamID id, double value) {
            setParamNormalized(id, value);
        });

    // The sample's file name for the display (FR-056)
    const std::string& fullPath = loaded->filePath;
    const std::string filename = fullPath.empty()
        ? std::string{}
        : std::filesystem::path(fullPath).filename().string();
    loadedSampleFilename_ = filename;
    loadedSampleFullPath_ = fullPath;
    // A preset-browser load happens with the editor open.
    setSampleFilenameDisplay(filename, fullPath);

    // SharedDisplayBridge: the instance ID the state ended with
    if (loaded->hasInstanceId)
    {
        instanceId_ = loaded->instanceId;
        sharedDisplay_ = static_cast<SharedDisplay*>(
            Krate::Plugins::SharedDisplayBridge::instance().lookupInstance(instanceId_));
        KRATE_BRIDGE_LOG("Innexus::Controller::setComponentState() — id=0x%llx, bridge=%s",
            static_cast<unsigned long long>(instanceId_),
            sharedDisplay_ ? "found" : "NOT found");
    }

    return Steinberg::kResultOk;
}

// ==============================================================================
// Import Snapshot from JSON (FR-025, FR-029)
// ==============================================================================
bool Controller::importSnapshotFromJson(const std::string& filePath,
                                        int slotIndex)
{
    // Read file
    std::ifstream f(filePath);
    if (!f.is_open()) return false;
    const std::string json((std::istreambuf_iterator<char>(f)),
                            std::istreambuf_iterator<char>());

    // Parse
    Krate::DSP::HarmonicSnapshot snap{};
    if (!Innexus::jsonToSnapshot(json, snap)) return false;

    // Dispatch to processor via IMessage (FR-029)
    auto* msg = allocateMessage();
    if (!msg) return false;
    msg->setMessageID("HarmonicSnapshotImport");
    auto* attrs = msg->getAttributes();
    attrs->setInt("slotIndex", static_cast<Steinberg::int64>(slotIndex));
    attrs->setBinary("snapshotData", &snap, sizeof(snap));
    sendMessage(msg);
    msg->release();
    return true;
}
} // namespace Innexus
