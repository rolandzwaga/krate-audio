// ==============================================================================
// Gradus: the SpeedCurveTable message, byte for byte (state-path audit T4, ruling B)
// ==============================================================================
// Speed-curve points are not parameters: they reach Processor::notify only through this message, which the editor
// sends and the factory preset generator will send too. The encoding lives in one place
// (parameters/speed_curve_message.h); this case pins what the controller puts on the wire, so moving the encoder
// cannot change a byte.

#include <editor_windows_probe.h>
#include <preset_browser_probe.h>

#include "controller/controller.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "ui/detail_strip.h"
#include "ui/speed_curve_data.h"
#include "ui/speed_curve_editor.h"
#include "ui/speed_curve_presets.h"
#include "ui/toggle_button.h"

#include "base/source/updatehandler.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <set>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

struct CapturedMessage {
    std::string id;
    Steinberg::int64 lane = -1;
    Steinberg::int64 enabled = -1;
    Steinberg::int64 depth = 0;
    std::vector<char> table;
    std::vector<char> curveData;
};

std::vector<char> binary(Steinberg::Vst::IAttributeList& attrs, const char* key) {
    const void* data = nullptr;
    Steinberg::uint32 size = 0;
    if (attrs.getBinary(key, data, size) != Steinberg::kResultOk || data == nullptr) {
        return {};
    }
    const auto* first = static_cast<const char*>(data);
    return {first, first + size};
}

// The processor end of the connection: records every message the controller sends, and hands it on to `processor`.
class RecordingPeer final : public Steinberg::Vst::IConnectionPoint {
public:
    std::vector<CapturedMessage> messages;
    Steinberg::Vst::IConnectionPoint* processor = nullptr;

    Steinberg::tresult PLUGIN_API connect(IConnectionPoint* /*other*/) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API disconnect(IConnectionPoint* /*other*/) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        CapturedMessage m;
        m.id = message->getMessageID();
        if (auto* attrs = message->getAttributes()) {
            attrs->getInt("lane", m.lane);
            attrs->getInt("enabled", m.enabled);
            attrs->getInt("depth", m.depth);
            m.table = binary(*attrs, "table");
            m.curveData = binary(*attrs, "curveData");
        }
        messages.push_back(std::move(m));
        if (processor != nullptr) processor->notify(message);
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
};

template <typename T>
void append(std::vector<char>& out, T value) {
    const auto* bytes = reinterpret_cast<const char*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

/// The wire format: presetIndex (int32), point count (int32), then x, y, cpLeftX, cpLeftY, cpRightX, cpRightY per point.
std::vector<char> expectedCurveData(const Gradus::SpeedCurveData& curve) {
    std::vector<char> out;
    append(out, static_cast<Steinberg::int32>(curve.presetIndex));
    append(out, static_cast<Steinberg::int32>(curve.points.size()));
    for (const auto& p : curve.points) {
        for (const float v : {p.x, p.y, p.cpLeftX, p.cpLeftY, p.cpRightX, p.cpRightY}) {
            append(out, v);
        }
    }
    return out;
}

std::vector<char> expectedTable(const Gradus::SpeedCurveData& curve) {
    std::array<float, 256> table{};
    curve.bakeToTable(table);
    std::vector<char> out(sizeof(table));
    std::memcpy(out.data(), table.data(), sizeof(table));
    return out;
}

Steinberg::int64 depthBits(float depth) {
    Steinberg::int64 bits = 0;
    std::memcpy(&bits, &depth, sizeof(float));
    return bits;
}

}  // namespace

TEST_CASE("Gradus SpeedCurveTable message carries the curve byte for byte", "[gradus][controller][state]") {
    Steinberg::Vst::HostApplication host;
    RecordingPeer peer;
    Steinberg::IPtr<Gradus::Controller> ctrl = Steinberg::owned(new Gradus::Controller());
    REQUIRE(ctrl->initialize(&host) == Steinberg::kResultOk);
    REQUIRE(ctrl->connect(&peer) == Steinberg::kResultOk);

    Gradus::SpeedCurveData shaped;
    shaped.enabled = true;
    shaped.presetIndex = -1;
    Gradus::SpeedCurvePoint mid;
    mid.x = 0.5f;
    mid.y = 0.83f;
    mid.cpLeftX = 0.37f;
    mid.cpLeftY = 0.91f;
    mid.cpRightX = 0.64f;
    mid.cpRightY = 0.12f;
    shaped.points.insert(shaped.points.begin() + 1, mid);

    Gradus::SpeedCurveData disabled;
    disabled.enabled = false;
    disabled.presetIndex = 3;

    struct Sent {
        size_t lane;
        const Gradus::SpeedCurveData* curve;
        double depth;
    };
    const std::array<Sent, 3> sends = {{{0, &shaped, 0.375}, {5, &disabled, 0.9}, {7, &shaped, 0.1}}};
    for (const Sent& s : sends) {
        ctrl->setParamNormalized(static_cast<Steinberg::Vst::ParamID>(Gradus::kArpVelocityLaneSpeedCurveDepthId + s.lane),
                                 s.depth);
        ctrl->sendSpeedCurveTableForTest(s.lane, *s.curve);
    }

    REQUIRE(peer.messages.size() == sends.size());
    for (size_t i = 0; i < sends.size(); ++i) {
        INFO("message " << i << ", lane " << sends[i].lane);
        const CapturedMessage& m = peer.messages[i];
        const Gradus::SpeedCurveData& curve = *sends[i].curve;
        CHECK(m.id == "SpeedCurveTable");
        CHECK(m.lane == static_cast<Steinberg::int64>(sends[i].lane));
        CHECK(m.enabled == (curve.enabled ? 1 : 0));
        CHECK(m.depth == depthBits(static_cast<float>(sends[i].depth)));
        CHECK(m.table == expectedTable(curve));
        CHECK(m.curveData == expectedCurveData(curve));
    }

    ctrl->disconnect(&peer);
    ctrl->terminate();
}

// Gradus audit GRA-044: the curves of the MIDI Delay and the Sequencer Note lane (ruling T4.1 (a)). Whatever page or strip
// shows them: each of the ten lanes has a switch and a curve editor, and both reach the processor's lane.
TEST_CASE("Gradus: every lane with a Speed Curve Depth has a curve in the editor", "[gradus][controller][ui][speedcurve]") {
    using Krate::TestSupport::PresetBrowserProbeDetail::ProbeEditor;
    using Steinberg::Vst::ParamID;
    const std::set<Steinberg::int64> allLanes{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};  // engine order: 8 MIDI Delay, 9 Sequencer Note
    const auto depthId = [](Steinberg::int64 lane) -> ParamID {
        if (lane == 8) return Gradus::kArpMidiDelayLaneSpeedCurveDepthId;
        if (lane == 9) return Gradus::kArpSequencerNoteLaneSpeedCurveDepthId;
        return static_cast<ParamID>(Gradus::kArpVelocityLaneSpeedCurveDepthId + lane);
    };
    const auto depthOf = [](Steinberg::int64 lane) { return 0.05 + 0.09 * static_cast<double>(lane); };
    const std::string uidesc = std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc";
    constexpr auto kPreset = Gradus::SpeedCurvePreset::Triangle;

    Krate::TestSupport::ensureVstguiInitialized();
    Steinberg::Vst::HostApplication host;
    Gradus::Processor processor;
    REQUIRE(processor.initialize(&host) == Steinberg::kResultOk);
    RecordingPeer peer;
    peer.processor = &processor;
    const auto ctrl = Steinberg::owned(new Gradus::Controller());
    REQUIRE(ctrl->initialize(&host) == Steinberg::kResultOk);
    REQUIRE(ctrl->connect(&peer) == Steinberg::kResultOk);
    for (const Steinberg::int64 lane : allLanes) ctrl->setParamNormalized(depthId(lane), depthOf(lane));

    const auto curveEditorsOf = [](const ProbeEditor& window) {
        std::vector<Gradus::SpeedCurveEditor*> curves;
        window.frame().getChildViewsOfType<Gradus::SpeedCurveEditor>(curves, true);
        return curves;
    };
    // A headless frame attaches no view, so the container of the pages stays empty by itself (editor_windows_pages.h).
    const auto showPageOfSource = [](const ProbeEditor& window) {
        Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
        Krate::TestSupport::EditorWindowsProbeDetail::followControls(window.frame());
    };
    // The page of Source = Live, then the one of Sequencer: on each, every lane of the strip in turn.
    for (const double source : {0.0, 1.0}) {
        ctrl->setParamNormalized(Gradus::kArpSourceModeId, source);
        ProbeEditor window(*ctrl, "editor", uidesc);
        showPageOfSource(window);
        std::vector<Gradus::DetailStrip*> strips;
        window.frame().getChildViewsOfType<Gradus::DetailStrip>(strips, true);
        REQUIRE(strips.size() == 1);
        for (int lane = 0; lane <= 8; ++lane) {
            strips.front()->selectLane(lane);
            // The switch of a curve is bound to no parameter.
            std::vector<Krate::Plugins::ToggleButton*> switches;
            window.frame().getChildViewsOfType<Krate::Plugins::ToggleButton>(switches, true);
            for (auto* const toggle : switches) {
                if (toggle->getTag() != -1 || !toggle->isVisible()) continue;
                toggle->setValueNormalized(1.0F);
                toggle->valueChanged();
            }
        }
        for (auto* const curve : curveEditorsOf(window)) curve->applyPreset(kPreset);
        window.close();
    }

    std::set<Steinberg::int64> lanesOn;
    std::set<Steinberg::int64> lanesShaped;
    Gradus::SpeedCurveData shape;
    shape.points = Gradus::generatePreset(kPreset);
    for (const CapturedMessage& m : peer.messages) {
        if (m.id != "SpeedCurveTable") continue;
        INFO("a message for lane " << m.lane);
        CHECK(allLanes.contains(m.lane));
        CHECK(m.depth == depthBits(static_cast<float>(ctrl->getParamNormalized(depthId(m.lane)))));
        if (m.enabled != 1) continue;
        lanesOn.insert(m.lane);
        if (m.table == expectedTable(shape)) lanesShaped.insert(m.lane);
    }
    CHECK(lanesOn == allLanes);
    CHECK(lanesShaped == allLanes);

    // The project that the processor saves shows every curve again.
    Steinberg::MemoryStream saved;
    REQUIRE(processor.getState(&saved) == Steinberg::kResultOk);
    const auto reopened = Steinberg::owned(new Gradus::Controller());
    REQUIRE(reopened->initialize(&host) == Steinberg::kResultOk);
    saved.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    REQUIRE(reopened->setComponentState(&saved) == Steinberg::kResultOk);
    reopened->setParamNormalized(Gradus::kArpSourceModeId, 1.0);  // with the page of the Sequencer Note lane
    {
        ProbeEditor window(*reopened, "editor", uidesc);
        showPageOfSource(window);
        const auto curves = curveEditorsOf(window);
        const auto shown = std::ranges::count_if(curves, [](const Gradus::SpeedCurveEditor* curve) {
            return curve->curveData().enabled && curve->curveData().presetIndex == static_cast<int>(kPreset);
        });
        CHECK(shown == static_cast<std::ptrdiff_t>(allLanes.size()));
        window.close();
    }

    reopened->terminate();
    ctrl->disconnect(&peer);
    ctrl->terminate();
    processor.terminate();
}

}} // namespace KRATE_UNITY_ID
