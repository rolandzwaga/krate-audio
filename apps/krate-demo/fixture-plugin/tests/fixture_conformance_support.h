#pragma once
// Krate Demo fixture tests: what the conformance cases share (specs/krate-demo-phase17 plan §3.14, §3.15, §7.2; tasks.md
// T091; FR-020, FR-039). The sixteen hooks of the shared probe over the fixture, a transport and an event route that can
// be broken on purpose, and the runner of the seeded negatives. Frozen by T091.
//
// A negative changes what the probe sees and never product code:
//
//   Negative{.name = "the status says open after the close", .group = TestSupport::kLifecycleGroup,
//            .expectedCheck = "lifecycle.status", .expectedElement = {},
//            .breakIt = [](BrokenFixture& broken) {
//                broken.changeAnswers<Presentation::LifecycleResponse>(
//                    Presentation::PresentationOperation::GetLifecycleStatus,
//                    [](Presentation::LifecycleResponse& response) { ... });
//            }}

#include "fixture_test_support.h"

#include "presentation_conformance_probe.h"

#include "presentation/presentation_wire_codec.h"

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace TestSupport = Krate::TestSupport;

// ------------------------------------------------------------------------------
// The hooks of the unbroken fixture
// ------------------------------------------------------------------------------

// All sixteen rows of FR-020. The fixture has no zoom and says so; it stays headless. The presentation clock stands
// still until advanceClock moves it. The hooks open an editor of their own, so FixtureSession::openEditor() and
// editorOpen() must not be used beside them. Destroy the hooks before the session.
//
// shownRect answers nothing for an element of which no part shows, and drawnHighlights leaves out a highlight that is
// empty for the same reason: the region that is scrolled out of view.
[[nodiscard]] TestSupport::PresentationConformanceHooks conformanceHooks(FixtureSession& session);

// ------------------------------------------------------------------------------
// The fixture with one fault
// ------------------------------------------------------------------------------

// Stands in front of the fixture's transport and of its events. Without a change it passes everything on as it is.
// Destroy it before the session. Everything here is called on the UI thread, but a CallChange also runs on each other
// thread that sends a request.
class BrokenFixture final : public Presentation::IPresentationTransport {
public:
    using RawAnswer = TestSupport::detail::RawAnswer;
    using RealCall = std::function<RawAnswer(std::string_view operation, const std::string& request)>;
    // Answers a request in place of `real`, which it may call with this request, with another one, or not at all.
    using CallChange =
        std::function<RawAnswer(std::string_view operation, const std::string& request, const RealCall& real)>;
    // What arrives in place of one event of the fixture: nothing, the event, or several, in this order. Runs inside the
    // fixture's delivery, so it never throws.
    using EventChange =
        std::function<std::vector<Presentation::PresentationEvent>(const Presentation::PresentationEvent& event)>;

    explicit BrokenFixture(FixtureSession& session);
    ~BrokenFixture();
    BrokenFixture(const BrokenFixture&) = delete;
    BrokenFixture& operator=(const BrokenFixture&) = delete;
    BrokenFixture(BrokenFixture&&) = delete;
    BrokenFixture& operator=(BrokenFixture&&) = delete;

    // The hooks to run the probe with. Assign to a member to replace that hook. To wrap one, move the old function into
    // the new one first.
    [[nodiscard]] TestSupport::PresentationConformanceHooks& hooks() { return hooks_; }
    [[nodiscard]] FixtureSession& session() { return session_; }
    // Of the editor that hooks().openEditor has opened.
    [[nodiscard]] VSTGUI::CFrame& openFrame() const { return frame_(); }

    // A later change sees the answers and events of the earlier ones.
    void changeCalls(CallChange change);
    void changeEvents(EventChange change);

    // Lets `change` edit each answer to `operation`, contract errors included. An answer that is no Response passes.
    template <class Response>
    void changeAnswers(Presentation::PresentationOperation operation, std::function<void(Response&)> change) {
        changeCalls([operation, change = std::move(change)](std::string_view name, const std::string& request,
                                                            const RealCall& real) {
            RawAnswer answer = real(name, request);
            if (name == Presentation::toWireName(operation) && answer.result == Steinberg::kResultOk) {
                if (auto decoded = decode<Response>(answer.document); decoded.value.has_value()) {
                    change(*decoded.value);
                    answer.document = Presentation::Wire::encodePresentationResponse(*decoded.value);
                }
            }
            return answer;
        });
    }

    // An event that the fixture did not send. No EventChange sees it.
    void sendEvent(const Presentation::PresentationEvent& event);

    // The walk hook walks with this change of the list in fixture_frame_list.h.
    void changeFrameList(std::function<void(std::vector<TestSupport::FrameListEntry>&)> change);

    // A made-up second popup, or a second tooltip of the gain control, in the schema, the complete state, the events and
    // the hooks that read the views. It works, but neither it nor the real one closes the other, which is the fault. For
    // the behaviour group: the walk does not show it, and set_presentation_state and a state query by name do not know
    // it.
    void addSecondPopup();
    void addSecondTooltip();

    // FUnknown. The object belongs to its scope: release() never destroys it.
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override;
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

    // IPresentationTransport
    Steinberg::tresult PLUGIN_API invokePresentationOperation(const Steinberg::char8* operationName,
                                                              const Steinberg::char8* request,
                                                              Steinberg::int32 requestBytes,
                                                              Steinberg::IBStream* response) override;
    Steinberg::tresult PLUGIN_API setPresentationEventReceiver(Steinberg::FUnknown* receiver) override;

private:
    struct MadeUpElement;

    template <class Response>
    [[nodiscard]] static Presentation::Wire::Decoded<Response> decode(std::string_view document) {
        namespace Wire = Presentation::Wire;
        if constexpr (std::is_same_v<Response, Presentation::NegotiateResponse>)
            return Wire::decodeNegotiateResponse(document);
        else if constexpr (std::is_same_v<Response, Presentation::CapabilitiesResponse>)
            return Wire::decodeCapabilitiesResponse(document);
        else if constexpr (std::is_same_v<Response, Presentation::LifecycleResponse>)
            return Wire::decodeLifecycleResponse(document);
        else if constexpr (std::is_same_v<Response, Presentation::SchemaResponse>)
            return Wire::decodeSchemaResponse(document);
        else if constexpr (std::is_same_v<Response, Presentation::StateResponse>)
            return Wire::decodeStateResponse(document);
        else if constexpr (std::is_same_v<Response, Presentation::OperationStatusResponse>)
            return Wire::decodeOperationStatusResponse(document);
        else if constexpr (std::is_same_v<Response, Presentation::CancelResponse>)
            return Wire::decodeCancelResponse(document);
        else if constexpr (std::is_same_v<Response, Presentation::ActionResponse>)
            return Wire::decodeActionResponse(document);
        else {
            static_assert(std::is_same_v<Response, Presentation::StateChangeResponse>, "not a response type");
            return Wire::decodeStateChangeResponse(document);
        }
    }

    void receive(const std::string& document);
    void deliver(const std::string& document);
    void addMadeUpElement(MadeUpElement element);

    FixtureSession& session_;
    RealCall call_;
    std::function<VSTGUI::CFrame&()> frame_;   // of the open editor
    std::vector<EventChange> eventChanges_;
    std::vector<std::string> documents_;   // delivered since the last takeEvents
    std::function<void(const std::string&)> observer_;
    TestSupport::PresentationConformanceHooks hooks_;
};

// ------------------------------------------------------------------------------
// The seeded negatives (FR-039)
// ------------------------------------------------------------------------------

struct Negative {
    std::string_view name;    // unique in its table
    std::string_view group;   // one of the five group names of the probe
    std::string_view expectedCheck, expectedElement;   // no element: any will do
    // Runs once per negative, on a fixture of its own. What the fault remembers belongs in the functions it installs.
    std::function<void(BrokenFixture&)> breakIt;
    bool nothingElse = false;   // no other check may have a finding
};

// One group of the probe, by its name. Asserts nothing.
[[nodiscard]] TestSupport::ConformanceReport runConformanceGroup(std::string_view group,
                                                                 const TestSupport::PresentationConformanceHooks& hooks);

// Call it once in a TEST_CASE, as its last statement. Each group of the table runs unbroken once and must give no
// finding; then each negative runs in a section of its own, and the expected finding must be among those it gives, or
// the only kind of finding for a row with nothingElse.
void runNegatives(std::span<const Negative> negatives);

// One table per file fixture_conformance_negatives_<group>_test.cpp (T101 to T106).
[[nodiscard]] std::vector<Negative> interfaceNegatives();
[[nodiscard]] std::vector<Negative> behaviourNegatives();
[[nodiscard]] std::vector<Negative> schemaNegatives();
[[nodiscard]] std::vector<Negative> lifecycleNegatives();
[[nodiscard]] std::vector<Negative> threadingNegatives();
[[nodiscard]] std::vector<Negative> hooksNegatives();

} // namespace Krate::DemoFixture::Test
