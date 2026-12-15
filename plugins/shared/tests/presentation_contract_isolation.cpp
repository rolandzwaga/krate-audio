// ==============================================================================
// Krate Demo Phase 2 (FR-062): the Presentation API contract compiles with nothing but the standard library.
// ==============================================================================
// Built as the OBJECT library presentation_contract_isolation (plugins/shared/tests/CMakeLists.txt): one TU, one
// include directory (plugins/shared/src), never linked. A VST3, VSTGUI or KrateDSP include in the header fails this
// compile on every OS, and a method that loses noexcept fails a static_assert below.
// ==============================================================================

#include "presentation/presentation_contract.h"   // the only include

namespace P = Krate::Plugins::Presentation;

namespace {
template <class T> T& presentationRef() noexcept;   // declared, never defined: used only in unevaluated operands
} // namespace

// noexcept of the thirteen interface methods (FR-024): the eleven operations, setPresentationEventSink,
// onPresentationEvent.
static_assert(noexcept(presentationRef<P::IPresentationProvider>().negotiatePresentationVersion(presentationRef<const P::VersionRange>())));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().getPresentationCapabilities()));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().getLifecycleStatus()));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().getPresentationSchema()));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().getPresentationState(presentationRef<const P::StateQuery>())));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().getOperationStatus(P::OperationId{1})));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().performPresentationAction(presentationRef<const P::ActionRequest>())));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().setPresentationState(presentationRef<const P::StateChangeRequest>())));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().cancelOperation(P::OperationId{1})));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().clearAllHighlights(presentationRef<const P::OperationOptions>())));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().resetPresentationState(presentationRef<const P::OperationOptions>())));
static_assert(noexcept(presentationRef<P::IPresentationProvider>().setPresentationEventSink(nullptr)));
static_assert(noexcept(presentationRef<P::IPresentationEventSink>().onPresentationEvent(presentationRef<const P::PresentationEvent>())));

// The constexpr helpers evaluate at compile time: the identifier grammar, and the first name of each of the eleven
// name tables (FR-025).
static_assert(P::isValidElementId("filter.cutoff_control"));
static_assert(P::parseWireName<P::ElementType>("tab") == P::ElementType::Tab);
static_assert(P::parseWireName<P::ActionType>("select") == P::ActionType::Select);
static_assert(P::parseWireName<P::Capability>("tab_selection") == P::Capability::TabSelection);
static_assert(P::parseWireName<P::EventType>("presentation_state_changed") == P::EventType::PresentationStateChanged);
static_assert(P::parseWireName<P::OperationStatus>("accepted") == P::OperationStatus::Accepted);
static_assert(P::parseWireName<P::ErrorCode>("unsupported_api_version") == P::ErrorCode::UnsupportedApiVersion);
static_assert(P::parseWireName<P::StateProperty>("selected") == P::StateProperty::Selected);
static_assert(P::parseWireName<P::OperationKind>("perform_presentation_action") == P::OperationKind::PerformPresentationAction);
static_assert(P::parseWireName<P::ChangeOutcome>("applied") == P::ChangeOutcome::Applied);
static_assert(P::parseWireName<P::PresentationOperation>("negotiate_presentation_version") == P::PresentationOperation::NegotiatePresentationVersion);
static_assert(P::parseWireName<P::ErrorDisposition>("abort_presentation") == P::ErrorDisposition::AbortPresentation);

// NOLINTNEXTLINE(misc-use-internal-linkage): compiled in an OBJECT library that is never linked; internal linkage would make it an unused function (-Wunused-function / C4505)
void presentationContractIsolationProbe() noexcept {
    // Every structure of the header, default-constructed.
    P::ApiVersion apiVersion;
    P::VersionRange versionRange;
    P::CapabilitySet capabilitySet;
    P::ValidationFailure validationFailure;
    P::ElementDefault elementDefault;
    P::ElementDefinition elementDefinition;
    P::HighlightState highlightState;
    P::ScrollFraction scrollFraction;
    P::ElementState elementState;
    P::ElementStateEntry elementStateEntry;
    P::PresentationState presentationState;
    P::PresentationCapabilities presentationCapabilities;
    P::PresentationSchema presentationSchema;
    P::LifecycleStatus lifecycleStatus;
    P::StateReport stateReport;
    P::StateQuery stateQuery;
    P::HighlightArguments highlightArguments;
    P::ActionRequest actionRequest;
    P::StateChange stateChange;
    P::StateChangeRequest stateChangeRequest;
    P::OperationOptions operationOptions;
    P::PresentationError presentationError;
    P::ChangeResult changeResult;
    P::OperationRecord operationRecord;
    P::CancelResult cancelResult;
    P::PresentationEvent presentationEvent;
    P::NegotiateResponse negotiateResponse;
    P::CapabilitiesResponse capabilitiesResponse;
    P::LifecycleResponse lifecycleResponse;
    P::SchemaResponse schemaResponse;
    P::StateResponse stateResponse;
    P::OperationStatusResponse operationStatusResponse;
    P::CancelResponse cancelResponse;
    P::ActionResponse actionResponse;
    P::StateChangeResponse stateChangeResponse;
    P::NegotiationOutcome negotiationOutcome;
    (void)apiVersion;
    (void)versionRange;
    (void)capabilitySet;
    (void)validationFailure;
    (void)elementDefault;
    (void)highlightState;
    (void)scrollFraction;
    (void)elementState;
    (void)elementStateEntry;
    (void)presentationState;
    (void)lifecycleStatus;
    (void)stateReport;
    (void)stateChange;
    (void)changeResult;
    (void)operationRecord;
    (void)cancelResult;
    (void)presentationEvent;
    (void)negotiateResponse;
    (void)capabilitiesResponse;
    (void)lifecycleResponse;
    (void)schemaResponse;
    (void)stateResponse;
    (void)operationStatusResponse;
    (void)cancelResponse;
    (void)actionResponse;
    (void)stateChangeResponse;
    (void)negotiationOutcome;

    // Every helper, once (FR-062): the validators on default-constructed input, the constexpr helpers at run time.
    (void)P::toWireName(P::ElementType::Tab);
    (void)P::parseWireName<P::ElementType>("tab");
    (void)P::isValidElementId("filter.cutoff_control");
    (void)P::isValidSegmentId("filter");
    (void)P::isActionAllowedForType(P::ElementType::Tab, P::ActionType::Select);
    (void)P::capabilityForAction(P::ElementType::Tab, P::ActionType::Select);
    (void)P::isValidStatusTransition(P::OperationStatus::Accepted, P::OperationStatus::Completed);
    (void)P::isValidInitialStatus(P::OperationStatus::Accepted);
    (void)P::errorCodeForCheckStep(P::CheckStep::ShapeAndBounds);
    (void)P::firstFailedCheckStep(std::uint8_t{1});
    (void)P::negotiateVersion(versionRange, apiVersion);
    (void)P::validateVersionRange(versionRange);
    (void)P::defaultDisposition(P::ErrorCode::UnknownElement);
    (void)P::validateElementDefinition(elementDefinition);
    (void)P::validateSchemaDocument(presentationSchema);
    (void)P::validateCapabilities(presentationCapabilities);
    (void)P::validateStateQuery(stateQuery);
    (void)P::validateActionRequest(actionRequest);
    (void)P::validateHighlightArguments(highlightArguments);
    (void)P::validateStateChangeRequest(stateChangeRequest);
    (void)P::validateOperationOptions(operationOptions);
    (void)P::validatePresentationError(presentationError);
}
