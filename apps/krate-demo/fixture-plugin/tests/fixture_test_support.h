#pragma once
// Krate Demo fixture tests: shared test support (specs/krate-demo-phase3 plan §7.1 "Shared test support", PD7, DS5;
// tasks.md T004). Not under tests/test_helpers/, which SC-023 keeps unchanged. Frozen by T004, except where T050 (the
// IPresentationEventReceiver base of FixtureRecordingReceiver) and T100 (the candidate base removed, the arrival-thread
// read-out added) change it. Names no codec or VST3 presentation type except through the contract header and, from
// T050, IPresentationEventReceiver (the receiver's base).

#include "fixture_controller.h"
#include "fixture_live_objects.h"
#include "fixture_processor.h"
#include "fixture_test_seams.h"
#include "fixture_view_host.h"

#include "presentation/presentation_contract.h"
#include "presentation/vst3/presentation_transport.h"

#include "scoped_settings_dir.h"

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/gui/iplugview.h"
#include "vstgui/lib/cframe.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Krate::DemoFixture {

// The test-only accessor the fixture core declares a friend of its classes (fixture_test_seams.h). Static members only;
// defined in fixture_test_access.cpp, except the frameOverlayCount template below.
struct FixtureTestAccess {
    // Runs one UI-thread drain tick, as the editor's timer would (DrainTrigger::Explicit).
    static void drain(FixtureController& controller);
    static FixtureViewState views(FixtureController& controller);
    static void setUidescPath(FixtureController& controller, std::string path);
    static FixtureTestSeams& seams(FixtureController& controller);
    static std::thread::id lastDrainThread(FixtureController& controller);
    static float appliedGain(FixtureProcessor& processor);
    static std::uint64_t processCalls(FixtureProcessor& processor);
    // DS5 (specs/krate-demo-phase5 plan §3.23): what process() received. clearReceived only while not processing.
    static const FixtureReceivedRecord& received(FixtureProcessor& processor);
    static void clearReceived(FixtureProcessor& processor);
    static std::uint64_t uiThreadViolations();
    static std::uint64_t checkedMutations();
    // One view mutation on the calling thread (the DS7 negative case calls it from a second thread).
    static void mutateFromThisThread(FixtureController& controller);
    static FixtureTrackedMutex& snapshotLock(FixtureController& controller);
    static FixtureTrackedMutex& dispatcherLock(FixtureController& controller);
    static int liveObjects(FixtureLiveKind kind);
    static int overlayPopupOpens();
    static int overlayPopupCloses();
    // Attached children of the editor's frame whose type is T (an overlay class of fixture_overlays.h).
    template <class T>
    static int frameOverlayCount(FixtureController& controller) {
        if (controller.editor_ == nullptr)
            return 0;
        const VSTGUI::CFrame* frame = controller.editor_->getFrame();
        if (frame == nullptr)
            return 0;
        int count = 0;
        frame->forEachChild([&count](VSTGUI::CView* view) {
            if (dynamic_cast<T*>(view) != nullptr)
                ++count;
        });
        return count;
    }
    static std::thread::id uiThread(FixtureController& controller);
    // The arrival thread of every IPresentationTransport call since the last read-out, in call order (plan §3.5
    // "Per-call fields", FR-017); resets the record. Call it only while no transport call is in flight.
    static std::vector<std::thread::id> takeCallThreads(FixtureController& controller) {
        const std::size_t count = controller.callCount_.exchange(0, std::memory_order_acq_rel);
        const std::size_t stored = std::min(count, controller.callThreads_.size());
        return {controller.callThreads_.begin(), controller.callThreads_.begin() + static_cast<std::ptrdiff_t>(stored)};
    }
};

} // namespace Krate::DemoFixture

namespace Krate::DemoFixture::Test {

namespace Presentation = Plugins::Presentation;

// ------------------------------------------------------------------------------
// PD7 bundle locator (FR-007)
// ------------------------------------------------------------------------------

struct FixtureBundleLocation {
    std::filesystem::path path;   // canonical bundle path when found and allowed
    std::string refusal;          // non-empty when refused; then path is not to be loaded
};

// Finds <bundleName>.vst3 of the test executable's own configuration in the build tree (PD7). Prints
// "FIXTURE-BUNDLE <canonical path>" on success.
FixtureBundleLocation findFixtureBundle(std::string_view bundleName);
// Refuses a candidate outside allowedRoot or under a system VST3 root.
FixtureBundleLocation checkBundlePath(const std::filesystem::path& candidate, const std::filesystem::path& allowedRoot);

// ------------------------------------------------------------------------------
// Event receiver (hand-written refcount)
// ------------------------------------------------------------------------------

class FixtureRecordingReceiver final : public Presentation::IPresentationEventReceiver {
public:
    struct Record {
        std::string document;                                  // the raw event document
        std::thread::id thread;                                // the thread that delivered it
        std::optional<Presentation::PresentationEvent> event;  // the decoded event (from T087)
    };

    FixtureRecordingReceiver() = default;
    FixtureRecordingReceiver(const FixtureRecordingReceiver&) = delete;
    FixtureRecordingReceiver& operator=(const FixtureRecordingReceiver&) = delete;

    // FUnknown
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override;
    Steinberg::uint32 PLUGIN_API addRef() override;
    Steinberg::uint32 PLUGIN_API release() override;

    // IPresentationEventReceiver (the shipped event route, T050)
    void PLUGIN_API onPresentationEventDocument(const Steinberg::char8* json, Steinberg::int32 bytes) override;

    [[nodiscard]] std::vector<Record> records() const;
    [[nodiscard]] std::size_t count() const;
    void clear();

    // Called after each document is recorded, outside the lock, on the delivering thread (the re-entry case).
    std::function<void(std::string_view)> onEvent;

private:
    ~FixtureRecordingReceiver() = default;   // destroyed by release() only

    void record(const std::string& document);

    std::atomic<Steinberg::uint32> refCount_{1};
    mutable std::mutex mutex_;
    std::vector<Record> records_;
};

// ------------------------------------------------------------------------------
// In-process fixture session (DS5)
// ------------------------------------------------------------------------------

struct FixtureTransportReply {
    Steinberg::tresult result = Steinberg::kResultFalse;
    std::string document;
};

// Creates FixtureProcessor and FixtureController from the core on the calling thread (the UI thread), with the source
// editor.uidesc, settings redirected (FR-008), and the receiver registered. The destructor closes the editor and
// terminates both.
class FixtureSession {
public:
    enum class Drain : std::uint8_t { Explicit, Timer };

    explicit FixtureSession(Drain drain = Drain::Explicit);
    ~FixtureSession();
    FixtureSession(const FixtureSession&) = delete;
    FixtureSession& operator=(const FixtureSession&) = delete;

    FixtureController& controller();
    FixtureProcessor& processor();

    // Headless: attached(nullptr, nativePlatformType()) (FR-008).
    void openEditor();
    void closeEditor();
    [[nodiscard]] bool editorOpen() const;
    // One explicit UI-thread drain (FixtureTestAccess::drain).
    void drain();

    // One wire call through the controller's transport, from the calling thread (from T087).
    FixtureTransportReply call(std::string_view operation, std::string_view requestJson);

    // Typed calls: encode, call, REQUIRE the decode succeeded (from T087).
    Presentation::NegotiateResponse
    negotiate(Presentation::VersionRange offered = {.min = Presentation::kApiVersion, .max = Presentation::kApiVersion});
    Presentation::CapabilitiesResponse capabilities();
    Presentation::LifecycleResponse lifecycle();
    Presentation::SchemaResponse schema();
    Presentation::StateResponse state(const Presentation::StateQuery& query = {});
    Presentation::OperationStatusResponse status(Presentation::OperationId operationId);
    Presentation::ActionResponse perform(const Presentation::ActionRequest& request);
    Presentation::StateChangeResponse setState(const Presentation::StateChangeRequest& request);
    Presentation::CancelResponse cancel(Presentation::OperationId operationId);
    Presentation::ActionResponse clearAll(const Presentation::OperationOptions& options = {});
    Presentation::ActionResponse reset(const Presentation::OperationOptions& options = {});

    // Registered on the UI thread at construction.
    FixtureRecordingReceiver& receiver();

    // Drains until the operation is terminal; FAILs at the guard.
    Presentation::OperationRecord waitTerminal(Presentation::OperationId operationId,
                                               std::chrono::seconds guard = std::chrono::seconds{10});

private:
    // First member: restored last, after every object that could write settings is gone.
    Krate::TestSupport::ScopedSettingsDirRedirect settings_;
    Steinberg::IPtr<FixtureProcessor> processor_;
    Steinberg::IPtr<FixtureController> controller_;
    Steinberg::IPtr<FixtureRecordingReceiver> receiver_;
    Steinberg::IPtr<Steinberg::IPlugView> editor_;
};

// ------------------------------------------------------------------------------
// DS7 delta guard (FR-048, SC-005; plan §7.1 "Shared test support", "Record lines")
// ------------------------------------------------------------------------------

enum class Ds7Mode : std::uint8_t { Default, ViolationsOnly };

// Constructed at the top of a case. requireClean(), the case's last statement, REQUIREs 0 new UI-thread violations and,
// in Default mode, at least 1 checked mutation, and prints one P3-04-RESULT line. When requireClean() was not reached
// and no exception is in flight, the destructor repeats both checks with CHECK.
class FixtureDs7DeltaGuard {
public:
    explicit FixtureDs7DeltaGuard(Ds7Mode mode = Ds7Mode::Default);
    ~FixtureDs7DeltaGuard();
    FixtureDs7DeltaGuard(const FixtureDs7DeltaGuard&) = delete;
    FixtureDs7DeltaGuard& operator=(const FixtureDs7DeltaGuard&) = delete;

    void requireClean();

private:
    Ds7Mode mode_;
    std::uint64_t violationsAtStart_;
    std::uint64_t checkedAtStart_;
    int uncaughtAtStart_;
    bool clean_ = false;
};

// ------------------------------------------------------------------------------
// FR-052 comparison and the FR-054 issuer
// ------------------------------------------------------------------------------

// Exactly FR-052's four view fields (visible page, popup open, highlight attached, tooltip shown) against a
// get_presentation_state answer for every element; no control value (one parameter path). UI thread, after the drain
// that applied the last operation.
void requireStateEqualsViews(FixtureSession& session);

struct FixtureIssuerOptions {
    int operations = 1000;
    int maxInFlight = 64;
    std::chrono::seconds hangGuard{10};
};

struct FixtureIssuerResult {
    int completed = 0;
    int rejected = 0;
    int failed = 0;
    int tooManyPending = 0;
};

// FR-054 issuer protocol: a non-UI thread issues select, alternating between the two tabs; the calling thread is the
// UI thread and drains, calling onEachDrain after each drain.
FixtureIssuerResult runIssuerWhileDraining(FixtureSession& session, FixtureIssuerOptions options,
                                           const std::function<void()>& onEachDrain = {});

} // namespace Krate::DemoFixture::Test
