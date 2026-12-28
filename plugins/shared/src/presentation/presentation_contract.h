#pragma once
// Presentation API contract v1 (API 1.0), frozen by Krate Demo Phase 3. Specification: specs/krate-demo/contracts/presentation-api.md

// Test reach: tools/affected-tests.js scans the Krate Demo fixture, not the wire schemas or fixtures/identifiers.json,
// so a change to those alone reaches no case; [presentation] cases exist only in the ON tree (FR-111). Run
//   node tools/run-gate.js --scope all --share 4 --bin build/krate-demo-probes/bin/Release --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests   # gate-all-ok: wire schemas under apps/ are outside affected-tests SCAN_ROOTS
// and node --test "apps/krate-demo/contracts/presentation/*.test.mjs" (FR-066).

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Krate::Plugins::Presentation {

// ==============================================================================
// Interface identifiers and version (FR-023 items 1, 2; DS3)
// ==============================================================================

inline constexpr std::string_view kPresentationInterfaceName = "krate.presentation";
// Generated once in the build stage (16 random bytes, recorded in the ODR record); fixed for API major 1.
inline constexpr std::array<std::uint8_t, 16> kPresentationInterfaceUuid = {
    0xbf, 0x80, 0x99, 0x38, 0xa3, 0x24, 0xae, 0x7d, 0x68, 0x89, 0xed, 0x13, 0x17, 0xe6, 0xae, 0xc7};
// The event path's version: fixed for API major 1; changes with the major exactly as kPresentationInterfaceUuid (DS10).
// Krate Demo P3-01 (check 6, the event route: the host-implemented receiver interface and its IID); IID byte order
// P3-14.
inline constexpr std::array<std::uint8_t, 16> kPresentationEventReceiverUuid = {
    0x33, 0x08, 0x54, 0xd8, 0x8d, 0xcc, 0x67, 0x83, 0x02, 0xc7, 0xc2, 0x42, 0xe4, 0x25, 0xc4, 0x04};

struct ApiVersion {
    std::uint32_t major = 0;   // wire "major"; glibc's major()/minor() are function-like macros and never expand here
    std::uint32_t minor = 0;
    friend constexpr auto operator<=>(const ApiVersion&, const ApiVersion&) = default;
};
inline constexpr ApiVersion kApiVersion{.major = 1, .minor = 0};

struct VersionRange {          // wire {"min", "max"} (FR-013); min/max are never followed by '(' here
    ApiVersion min;
    ApiVersion max;
};

// ==============================================================================
// Enums (FR-023 items 3 to 5, 7 to 9; FR-015; FR-016; PD7). Enumerators in the addendum's order.
// ==============================================================================

enum class ElementType : std::uint8_t {
    Tab, Popup, Panel, Section, Control, Tooltip, ScrollContainer, Region
};

enum class ActionType : std::uint8_t {
    Select, Open, Close, Expand, Collapse, Highlight, ClearHighlight, ShowTooltip, HideTooltip, ScrollTo
};

enum class Capability : std::uint8_t {
    TabSelection, PopupControl, PanelExpansion, Highlighting, TooltipControl, ScrollToElement, StateInspection,
    StateRestoration, AsyncCompletion, EventNotifications
};

enum class EventType : std::uint8_t {
    PresentationStateChanged, SelectedTabChanged, ElementVisibilityChanged, ActionCompleted, ActionFailed,
    SchemaChanged
};

enum class OperationStatus : std::uint8_t {
    Accepted, Pending, Completed, Failed, Cancelled
};

enum class ErrorCode : std::uint8_t {
    UnsupportedApiVersion, UnknownElement, UnsupportedAction, InvalidActionArguments, EditorUnavailable,
    ElementUnavailable, ActionExecutionFailed, OperationTimeout, OperationCancelled, SchemaRevisionMismatch
};

enum class StateProperty : std::uint8_t {
    Selected, Open, Expanded, Highlighted, TooltipVisible
};

enum class OperationKind : std::uint8_t {
    PerformPresentationAction, SetPresentationState, ClearAllHighlights, ResetPresentationState
};

enum class ChangeOutcome : std::uint8_t {
    Applied, NotApplied, Failed
};

enum class PresentationOperation : std::uint8_t {
    NegotiatePresentationVersion, GetPresentationCapabilities, GetLifecycleStatus, GetPresentationSchema,
    GetPresentationState, PerformPresentationAction, SetPresentationState, GetOperationStatus, CancelOperation,
    ClearAllHighlights, ResetPresentationState
};

// FR-048: on no wire document, but it has a name table like every enum except CheckStep (FR-025).
enum class ErrorDisposition : std::uint8_t {
    AbortPresentation, Revise, RetryAfterEditorOpens, RetryAfterAvailableElseRevise, RetryOnceThenAbortScene, NoAction,
    RefetchSchemaThenRetry
};

// FR-029: the eight request-check steps, in order. Not on the wire: no name table.
enum class CheckStep : std::uint8_t {
    ShapeAndBounds = 1, EditorExists, SchemaGuards, ElementKnown, ActionAdvertised, ArgumentValues, ElementAvailable,
    Capacity
};

// ==============================================================================
// Name tables (FR-025): the wire spelling of every value, in enumerator order
// ==============================================================================

template <typename Enum> struct WireNameTable;   // primary template: declared only

template <> struct WireNameTable<ElementType> {
    static constexpr std::array<std::string_view, 8> kNames{"tab", "popup", "panel", "section", "control",
                                                             "tooltip", "scroll_container", "region"};
};
template <> struct WireNameTable<ActionType> {
    static constexpr std::array<std::string_view, 10> kNames{"select", "open", "close", "expand", "collapse",
                                                              "highlight", "clear_highlight", "show_tooltip",
                                                              "hide_tooltip", "scroll_to"};
};
template <> struct WireNameTable<Capability> {
    static constexpr std::array<std::string_view, 10> kNames{"tab_selection", "popup_control", "panel_expansion",
                                                              "highlighting", "tooltip_control", "scroll_to_element",
                                                              "state_inspection", "state_restoration",
                                                              "async_completion", "event_notifications"};
};
template <> struct WireNameTable<EventType> {
    static constexpr std::array<std::string_view, 6> kNames{"presentation_state_changed", "selected_tab_changed",
                                                             "element_visibility_changed", "action_completed",
                                                             "action_failed", "schema_changed"};
};
template <> struct WireNameTable<OperationStatus> {
    static constexpr std::array<std::string_view, 5> kNames{"accepted", "pending", "completed", "failed",
                                                             "cancelled"};
};
template <> struct WireNameTable<ErrorCode> {
    static constexpr std::array<std::string_view, 10> kNames{"unsupported_api_version", "unknown_element",
                                                              "unsupported_action", "invalid_action_arguments",
                                                              "editor_unavailable", "element_unavailable",
                                                              "action_execution_failed", "operation_timeout",
                                                              "operation_cancelled", "schema_revision_mismatch"};
};
template <> struct WireNameTable<StateProperty> {
    static constexpr std::array<std::string_view, 5> kNames{"selected", "open", "expanded", "highlighted",
                                                             "tooltipVisible"};
};
template <> struct WireNameTable<OperationKind> {
    static constexpr std::array<std::string_view, 4> kNames{"perform_presentation_action", "set_presentation_state",
                                                             "clear_all_highlights", "reset_presentation_state"};
};
template <> struct WireNameTable<ChangeOutcome> {
    static constexpr std::array<std::string_view, 3> kNames{"applied", "not_applied", "failed"};
};
template <> struct WireNameTable<PresentationOperation> {
    static constexpr std::array<std::string_view, 11> kNames{
        "negotiate_presentation_version", "get_presentation_capabilities", "get_lifecycle_status",
        "get_presentation_schema", "get_presentation_state", "perform_presentation_action", "set_presentation_state",
        "get_operation_status", "cancel_operation", "clear_all_highlights", "reset_presentation_state"};
};
template <> struct WireNameTable<ErrorDisposition> {
    static constexpr std::array<std::string_view, 7> kNames{"abort_presentation", "revise", "retry_after_editor_opens",
                                                             "retry_after_available_else_revise",
                                                             "retry_once_then_abort_scene", "no_action",
                                                             "refetch_schema_then_retry"};
};

// "" for an out-of-range value.
template <typename Enum>
[[nodiscard]] constexpr std::string_view toWireName(Enum value) noexcept {
    const auto& names = WireNameTable<Enum>::kNames;
    const auto index = static_cast<std::size_t>(value);
    return index < names.size() ? names[index] : std::string_view{};
}

// Empty when the name is unknown.
template <typename Enum>
[[nodiscard]] constexpr std::optional<Enum> parseWireName(std::string_view name) noexcept {
    const auto& names = WireNameTable<Enum>::kNames;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (names[i] == name) {
            return static_cast<Enum>(i);
        }
    }
    return std::nullopt;
}

// ==============================================================================
// Capability set (FR-023 item 5)
// ==============================================================================

struct CapabilitySet {
    std::uint16_t bits = 0;
    // Bit static_cast<unsigned>(c); a value outside the enum is never set and never reported.
    [[nodiscard]] constexpr bool hasCapability(Capability c) const noexcept {
        const auto bit = static_cast<unsigned>(c);
        return !toWireName(c).empty() && ((static_cast<unsigned>(bits) >> bit) & 1u) != 0u;
    }
    constexpr void addCapability(Capability c) noexcept {
        if (!toWireName(c).empty()) {
            bits = static_cast<std::uint16_t>(static_cast<unsigned>(bits) | (1u << static_cast<unsigned>(c)));
        }
    }
    [[nodiscard]] constexpr std::size_t capabilityCount() const noexcept {   // loop, no <bit>
        std::size_t count = 0;
        for (unsigned bit = 0; bit < 16u; ++bit) {
            if (((static_cast<unsigned>(bits) >> bit) & 1u) != 0u) {
                ++count;
            }
        }
        return count;
    }
    friend constexpr bool operator==(const CapabilitySet&, const CapabilitySet&) = default;
};

// ==============================================================================
// Limits (FR-027, FR-050; DS6; PD9)
// ==============================================================================

namespace PresentationLimits {
inline constexpr std::size_t kMaxElementIdLength = 128;
inline constexpr std::size_t kMaxElementIdSegments = 8;
inline constexpr std::size_t kMaxSegmentLength = 48;          // also: plugin id, tag, style, reason, mode
inline constexpr std::size_t kMinLabelLength = 1;             // PD9
inline constexpr std::size_t kMaxLabelLength = 64;            // code points (PD4)
inline constexpr std::size_t kMaxDescriptionLength = 512;     // code points
inline constexpr std::size_t kMaxErrorMessageLength = 512;    // code points
inline constexpr std::size_t kMaxSchemaElements = 4096;
inline constexpr std::size_t kMaxRelatedParameters = 16;
inline constexpr std::size_t kMaxTags = 16;
inline constexpr std::size_t kMaxHighlightStyles = 16;
inline constexpr std::int64_t kMinSimultaneousHighlights = 1;
inline constexpr std::int64_t kMaxSimultaneousHighlights = 32;
inline constexpr std::size_t kMaxStateQueryElements = 4096;
inline constexpr std::size_t kMinChangesPerRequest = 1;
inline constexpr std::size_t kMaxChangesPerRequest = 64;
inline constexpr std::size_t kMaxNonTerminalOperations = 256; // FR-034 (behaviour proved in Phases 3, 17)
inline constexpr std::size_t kMaxKeptOperationRecords = 256;  // FR-016 (same)
inline constexpr std::int64_t kMinDurationMs = 1;
inline constexpr std::int64_t kMaxDurationMs = 600000;
inline constexpr std::int64_t kMinTimeoutMs = 1;
inline constexpr std::int64_t kMaxTimeoutMs = 60000;
inline constexpr std::int64_t kMinSchemaNumber = 1;           // schemaRevision and schemaGeneration (DS11)
inline constexpr std::int64_t kMaxSchemaNumber = 2147483647;
inline constexpr std::size_t kMaxRequestBytes = 1048576;   // P3-01: transport request bound; derivation in presentation-api.md "VST3 transport"
} // namespace PresentationLimits

// ==============================================================================
// Structures (FR-023 item 6; the wire mapping is FR-055). No field carries a coordinate, size, pointer, handle,
// tag number or class name (FR-052).
// ==============================================================================

using OperationId = std::uint64_t;   // >= 1, strictly increasing per plugin instance, never reused (FR-032)

struct ValidationFailure {           // static text only: a failure allocates nothing (FR-026)
    ErrorCode code = ErrorCode::InvalidActionArguments;
    std::string_view field;          // e.g. "elementId", "arguments.durationMs", "changes[].property"
    std::string_view reason;         // one segment, e.g. "too_long", "bad_grammar", "out_of_range"
};

struct ElementDefault {              // wire "default"
    std::optional<bool> selected;
    std::optional<bool> expanded;
};
struct ElementDefinition {
    std::string elementId;                       // wire "id" (PD10)
    ElementType type = ElementType::Region;
    std::string label;
    std::optional<std::string> description;
    std::optional<std::string> parent;           // required for Tooltip (FR-005)
    std::vector<ActionType> actions;             // unique, may be empty
    std::vector<std::string> relatedParameters;  // semantic parameter identifiers (FR-008)
    std::vector<std::string> tags;
    std::optional<ElementDefault> defaultState;  // wire "default"; selected for Tab, expanded for Panel / Section
};

struct HighlightState {
    std::string style;
    bool persistent = true;
};
struct ScrollFraction {              // read-only (FR-052); no arithmetic here
    double vertical = 0.0;
    double horizontal = 0.0;
};
struct ElementState {
    std::optional<bool> selected;
    std::optional<bool> open;
    std::optional<bool> expanded;
    std::optional<bool> visible;
    std::optional<bool> available;
    std::optional<bool> tooltipVisible;
    std::optional<HighlightState> highlighted;
    std::optional<ScrollFraction> scrollFraction;
};
struct ElementStateEntry {
    std::string elementId;
    ElementState state;
};
struct PresentationState {                       // the bare payload (wire "state")
    std::vector<ElementStateEntry> elements;     // schema order (PD6)
    std::optional<std::string> selectedTab;      // top-level tab group only (FR-007, FR-012)
    std::optional<std::string> presentationMode;
};

struct PresentationCapabilities {
    std::string pluginId;
    CapabilitySet capabilities;
    std::vector<std::string> highlightStyles;
    std::int64_t maxHighlights = 1;
    std::vector<PresentationOperation> editorIndependentOperations;   // exactly the six of FR-043
};
struct PresentationSchema {
    std::string pluginId;
    std::int64_t schemaRevision = 1;    // published, raised per build, never reset (DS11)
    std::int64_t schemaGeneration = 1;  // session counter (DS11)
    std::vector<ElementDefinition> elements;
    std::vector<ActionType> actionTypes;   // union over the elements
    CapabilitySet capabilities;
    std::vector<std::string> highlightStyles;
};
struct LifecycleStatus {
    bool editorExists = false;
    bool editorVisible = false;
    bool operationsAvailable = false;
    std::int64_t nonTerminalOperations = 0;
};
struct StateReport {
    std::int64_t schemaRevision = 1;
    std::int64_t schemaGeneration = 1;
    PresentationState state;
};

struct StateQuery {                                   // absent elementIds = complete state
    std::optional<std::vector<std::string>> elementIds;
};
struct HighlightArguments {
    std::optional<std::string> style;
    std::optional<std::int64_t> durationMs;
};
struct ActionRequest {
    std::string elementId;
    ActionType action = ActionType::Select;
    std::optional<HighlightArguments> arguments;      // only with Highlight (FR-014)
    std::optional<std::int64_t> schemaRevision;       // guards (FR-048)
    std::optional<std::int64_t> schemaGeneration;
    std::optional<std::int64_t> timeoutMs;
};
struct StateChange {
    std::string elementId;
    StateProperty property = StateProperty::Selected;
    bool value = true;
};
struct StateChangeRequest {
    std::vector<StateChange> changes;                 // 1 to 64
    std::optional<std::int64_t> schemaRevision;
    std::optional<std::int64_t> schemaGeneration;
    std::optional<std::int64_t> timeoutMs;
};
struct OperationOptions {                             // clear_all_highlights, reset_presentation_state
    std::optional<std::int64_t> timeoutMs;
};

struct PresentationError {
    ErrorCode code = ErrorCode::ActionExecutionFailed;
    std::string message;                              // <= 512 code points, no address (FR-047)
    std::optional<std::string> elementId;
    std::optional<ActionType> action;
    std::optional<StateProperty> property;
    std::optional<OperationId> operationId;
    std::optional<std::string> reason;                // one segment: editor_closed, too_many_highlights, ...
    std::optional<std::int64_t> expectedSchemaRevision;
    std::optional<std::int64_t> actualSchemaRevision;
    std::optional<std::int64_t> expectedSchemaGeneration;
    std::optional<std::int64_t> actualSchemaGeneration;
};
struct ChangeResult {
    std::string elementId;
    StateProperty property = StateProperty::Selected;
    ChangeOutcome outcome = ChangeOutcome::NotApplied;
    std::optional<PresentationError> error;           // present exactly when outcome == Failed
};
struct OperationRecord {
    OperationId operationId = 0;
    OperationKind operation = OperationKind::PerformPresentationAction;
    OperationStatus status = OperationStatus::Accepted;
    std::optional<std::string> elementId;
    std::optional<ActionType> action;
    std::vector<ChangeResult> results;                // set_presentation_state: one per change once terminal
    std::optional<PresentationError> error;           // failed or cancelled
};
struct CancelResult {
    OperationId operationId = 0;
    OperationStatus status = OperationStatus::Cancelled;
    bool alreadyTerminal = false;
};

struct PresentationEvent {
    EventType type = EventType::PresentationStateChanged;
    std::uint64_t sequence = 1;                       // +1 per event of the plugin session
    std::optional<std::string> elementId;
    std::optional<ElementState> state;
    std::optional<OperationId> operationId;
    std::optional<OperationStatus> status;
    std::optional<PresentationError> error;
    std::optional<std::int64_t> schemaRevision;
    std::optional<std::int64_t> schemaGeneration;
};

// Response envelopes. Every response carries the plugin's apiVersion (FR-013).
template <typename Payload>
struct QueryResult {                                  // "<payload> or error" (FR-055)
    ApiVersion apiVersion = kApiVersion;
    std::optional<Payload> result;                    // exactly one of result / error
    std::optional<PresentationError> error;
};
using NegotiateResponse       = QueryResult<ApiVersion>;   // result = agreedVersion
using CapabilitiesResponse    = QueryResult<PresentationCapabilities>;
using LifecycleResponse       = QueryResult<LifecycleStatus>;
using SchemaResponse          = QueryResult<PresentationSchema>;
using StateResponse           = QueryResult<StateReport>;
using OperationStatusResponse = QueryResult<OperationRecord>;
using CancelResponse          = QueryResult<CancelResult>;
struct ActionResponse {                               // perform, clear_all_highlights, reset (initial status)
    ApiVersion apiVersion = kApiVersion;
    OperationId operationId = 0;
    OperationStatus status = OperationStatus::Accepted;   // Accepted | Pending | Completed | Failed
    std::optional<PresentationError> error;               // exactly when Failed
};
struct StateChangeResponse {
    ApiVersion apiVersion = kApiVersion;
    OperationId operationId = 0;
    OperationStatus status = OperationStatus::Accepted;
    std::vector<ChangeResult> results;                // when the request ends at once (FR-015; R-1)
    std::optional<PresentationError> error;
};

// ==============================================================================
// Interfaces (FR-024; DS9; FR-093). No VST3 or VSTGUI base; no exception; the only pointer is the host's sink.
// ==============================================================================

class IPresentationEventSink {
public:
    // Must not call back into the provider's mutating operations re-entrantly.
    // Thread: plugin's UI thread only (FR-021).
    virtual void onPresentationEvent(const PresentationEvent& event) noexcept = 0;
protected:
    ~IPresentationEventSink() = default;   // not owned through this interface
};

// No method may be called on the audio thread (FR-040, FR-041).
// Snapshot lock (DS9): queries read a published snapshot; the lock that guards it is never taken by the audio
// thread and is held only for the swap of the snapshot.
// bad_alloc: every method is noexcept, so an implementation must not let std::bad_alloc (or any exception) escape
// one; it would call std::terminate.
class IPresentationProvider {
public:
    // Queries (DS9, FR-093): answered at once from the published snapshot;
    // never return Accepted, never carry an operation identifier.
    // Thread: any non-audio thread. Editor-independent.
    virtual NegotiateResponse negotiatePresentationVersion(const VersionRange& offered) noexcept = 0;
    // Thread: any non-audio thread. Editor-independent.
    virtual CapabilitiesResponse getPresentationCapabilities() noexcept = 0;
    // Thread: any non-audio thread. Editor-independent.
    virtual LifecycleResponse getLifecycleStatus() noexcept = 0;
    // Thread: any non-audio thread. Editor-independent, static.
    virtual SchemaResponse getPresentationSchema() noexcept = 0;
    // Thread: any non-audio thread. Needs an editor.
    virtual StateResponse getPresentationState(const StateQuery& query) noexcept = 0;
    // Thread: any non-audio thread. Editor-independent.
    virtual OperationStatusResponse getOperationStatus(OperationId operationId) noexcept = 0;
    // Mutating (DS9): return at once with an operation identifier; the change is applied on the UI thread.
    // Thread: any non-audio thread. Needs an editor.
    virtual ActionResponse performPresentationAction(const ActionRequest& request) noexcept = 0;
    // Thread: any non-audio thread. Needs an editor.
    virtual StateChangeResponse setPresentationState(const StateChangeRequest& request) noexcept = 0;
    // Thread: any non-audio thread. Editor-independent.
    virtual CancelResponse cancelOperation(OperationId operationId) noexcept = 0;
    // Thread: any non-audio thread. Needs an editor.
    virtual ActionResponse clearAllHighlights(const OperationOptions& options) noexcept = 0;
    // Thread: any non-audio thread. Needs an editor.
    virtual ActionResponse resetPresentationState(const OperationOptions& options) noexcept = 0;
    // Thread: UI thread. nullptr unregisters; after it returns the old sink is never called (FR-045).
    virtual void setPresentationEventSink(IPresentationEventSink* sink) noexcept = 0;
protected:
    ~IPresentationProvider() = default;
};

// ==============================================================================
// Helpers (FR-026). All [[nodiscard]], noexcept, allocation-free, std only; pure functions, callable on any thread.
// ==============================================================================

namespace detail {
// UTF-8 code points: every byte that is not a continuation byte (10xxxxxx) starts one.
[[nodiscard]] constexpr std::size_t presentationCodePointCount(std::string_view utf8) noexcept {   // PD4
    std::size_t count = 0;
    for (const char c : utf8) {
        if ((static_cast<unsigned char>(c) & 0xC0u) != 0x80u) {
            ++count;
        }
    }
    return count;
}
// True for a non-empty token of '0' to '9' only.
[[nodiscard]] constexpr bool presentationTokenIsDigits(std::string_view token) noexcept {
    return !token.empty() && token.find_first_not_of("0123456789") == std::string_view::npos;
}
// FR-002 for one segment: 1 to 48 of [a-z0-9_], first a-z, no "__", no trailing '_'; rule 1 no run of three digits;
// over the '_'-separated tokens, rule 2 no token [xywh][0-9]+ and rule 3 no two consecutive all-digit tokens; rule 4
// not (after one optional leading 'x') six or more of [0-9a-f] with at least one digit.
[[nodiscard]] constexpr bool presentationSegmentPasses(std::string_view segment) noexcept {   // grammar + rules 1 to 4
    if (segment.empty() || segment.size() > PresentationLimits::kMaxSegmentLength) {
        return false;
    }
    if (segment.front() < 'a' || segment.front() > 'z') {
        return false;
    }
    std::size_t digitRun = 0;
    for (std::size_t i = 0; i < segment.size(); ++i) {
        const char c = segment[i];
        const bool digit = c >= '0' && c <= '9';
        if (c == '_') {
            if (i + 1 == segment.size() || segment[i + 1] == '_') {
                return false;
            }
        } else if (!digit && (c < 'a' || c > 'z')) {
            return false;
        }
        digitRun = digit ? digitRun + 1 : 0;
        if (digitRun >= 3) {
            return false;   // rule 1
        }
    }

    std::string_view rest = segment;
    bool previousAllDigits = false;
    for (;;) {
        const std::size_t underscore = rest.find('_');
        std::string_view token = rest;
        if (underscore != std::string_view::npos) {
            token.remove_suffix(rest.size() - underscore);
        }
        const char head = token.front();   // tokens are non-empty: no "__", no leading or trailing '_'
        std::string_view tail = token;
        tail.remove_prefix(1);
        if ((head == 'x' || head == 'y' || head == 'w' || head == 'h') && presentationTokenIsDigits(tail)) {
            return false;   // rule 2
        }
        const bool allDigits = presentationTokenIsDigits(token);
        if (allDigits && previousAllDigits) {
            return false;   // rule 3
        }
        previousAllDigits = allDigits;
        if (underscore == std::string_view::npos) {
            break;
        }
        rest.remove_prefix(underscore + 1);
    }

    std::string_view body = segment;
    if (body.front() == 'x') {
        body.remove_prefix(1);
    }
    if (body.size() >= 6) {
        bool allHex = true;
        bool anyDigit = false;
        for (const char c : body) {
            if (c >= '0' && c <= '9') {
                anyDigit = true;
            } else if (c < 'a' || c > 'f') {
                allHex = false;
            }
        }
        if (allHex && anyDigit) {
            return false;   // rule 4
        }
    }
    return true;
}
} // namespace detail

// FR-002
[[nodiscard]] constexpr bool isValidElementId(std::string_view id) noexcept {
    if (id.empty() || id.size() > PresentationLimits::kMaxElementIdLength) {
        return false;
    }
    std::string_view rest = id;
    std::size_t segments = 0;
    for (;;) {
        const std::size_t dot = rest.find('.');
        std::string_view segment = rest;
        if (dot != std::string_view::npos) {
            segment.remove_suffix(rest.size() - dot);
        }
        ++segments;
        if (segments > PresentationLimits::kMaxElementIdSegments || !detail::presentationSegmentPasses(segment)) {
            return false;
        }
        if (dot == std::string_view::npos) {
            return true;
        }
        rest.remove_prefix(dot + 1);
    }
}

// One segment, same heuristics.
[[nodiscard]] constexpr bool isValidSegmentId(std::string_view id) noexcept {
    return detail::presentationSegmentPasses(id);
}

// FR-006 table.
[[nodiscard]] constexpr bool isActionAllowedForType(ElementType type, ActionType action) noexcept {
    if (toWireName(type).empty()) {
        return false;
    }
    switch (action) {
    case ActionType::Select:
        return type == ElementType::Tab;
    case ActionType::Open:
    case ActionType::Close:
        return type == ElementType::Popup || type == ElementType::Panel;
    case ActionType::Expand:
    case ActionType::Collapse:
        return type == ElementType::Panel || type == ElementType::Section;
    case ActionType::Highlight:
    case ActionType::ClearHighlight:
    case ActionType::ScrollTo:
        return type != ElementType::Tooltip;
    case ActionType::ShowTooltip:
    case ActionType::HideTooltip:
        return type == ElementType::Tooltip;
    }
    return false;
}

// FR-009; empty when the pair is not allowed; Open/Close -> PopupControl on Popup, PanelExpansion on Panel.
[[nodiscard]] constexpr std::optional<Capability> capabilityForAction(ElementType type, ActionType action) noexcept {
    if (!isActionAllowedForType(type, action)) {
        return std::nullopt;
    }
    switch (action) {
    case ActionType::Select:
        return Capability::TabSelection;
    case ActionType::Open:
    case ActionType::Close:
        return type == ElementType::Panel ? Capability::PanelExpansion : Capability::PopupControl;
    case ActionType::Expand:
    case ActionType::Collapse:
        return Capability::PanelExpansion;
    case ActionType::Highlight:
    case ActionType::ClearHighlight:
        return Capability::Highlighting;
    case ActionType::ShowTooltip:
    case ActionType::HideTooltip:
        return Capability::TooltipControl;
    case ActionType::ScrollTo:
        return Capability::ScrollToElement;
    }
    return std::nullopt;
}

// FR-030
[[nodiscard]] constexpr bool isValidStatusTransition(OperationStatus from, OperationStatus to) noexcept {
    const bool toTerminal =
        to == OperationStatus::Completed || to == OperationStatus::Failed || to == OperationStatus::Cancelled;
    switch (from) {
    case OperationStatus::Accepted:
        return to == OperationStatus::Pending || toTerminal;
    case OperationStatus::Pending:
        return toTerminal;
    case OperationStatus::Completed:
    case OperationStatus::Failed:
    case OperationStatus::Cancelled:
        return false;
    }
    return false;
}

// Accepted, Pending, Completed, Failed.
[[nodiscard]] constexpr bool isValidInitialStatus(OperationStatus status) noexcept {
    return status == OperationStatus::Accepted || status == OperationStatus::Pending ||
           status == OperationStatus::Completed || status == OperationStatus::Failed;
}

// FR-029 table.
[[nodiscard]] constexpr ErrorCode errorCodeForCheckStep(CheckStep step) noexcept {
    switch (step) {
    case CheckStep::ShapeAndBounds:
    case CheckStep::ArgumentValues:
        return ErrorCode::InvalidActionArguments;
    case CheckStep::EditorExists:
        return ErrorCode::EditorUnavailable;
    case CheckStep::SchemaGuards:
        return ErrorCode::SchemaRevisionMismatch;
    case CheckStep::ElementKnown:
        return ErrorCode::UnknownElement;
    case CheckStep::ActionAdvertised:
        return ErrorCode::UnsupportedAction;
    case CheckStep::ElementAvailable:
        return ErrorCode::ElementUnavailable;
    case CheckStep::Capacity:
        return ErrorCode::ActionExecutionFailed;
    }
    return ErrorCode::InvalidActionArguments;   // a value outside the enum is a malformed request (step 1)
}

// Bit n = step n+1 failed; returns the lowest failed step, empty for mask 0.
[[nodiscard]] constexpr std::optional<CheckStep> firstFailedCheckStep(std::uint8_t failedMask) noexcept {
    for (unsigned bit = 0; bit < 8u; ++bit) {
        if (((static_cast<unsigned>(failedMask) >> bit) & 1u) != 0u) {
            return static_cast<CheckStep>(bit + 1u);
        }
    }
    return std::nullopt;
}

struct NegotiationOutcome {
    std::optional<ApiVersion> agreed;
    std::optional<ErrorCode> error;
    ApiVersion pluginVersion;
};

// FR-013
[[nodiscard]] constexpr NegotiationOutcome negotiateVersion(const VersionRange& host, ApiVersion plugin) noexcept {
    NegotiationOutcome outcome;
    outcome.pluginVersion = plugin;
    if (host.min > host.max) {   // step 1
        outcome.error = ErrorCode::InvalidActionArguments;
        return outcome;
    }
    if (plugin.major < host.min.major || plugin.major > host.max.major) {   // step 2
        outcome.error = ErrorCode::UnsupportedApiVersion;
        return outcome;
    }
    // Step 3: the host's highest minor for P.major is bounded only when P.major is the host's maximum major; its
    // lowest is min.minor when P.major is the host's minimum major, else 0.
    const std::uint32_t lowestMinor = plugin.major == host.min.major ? host.min.minor : 0u;
    ApiVersion agreed = plugin;   // step 4
    if (plugin.major == host.max.major && host.max.minor < agreed.minor) {
        agreed.minor = host.max.minor;
    }
    if (agreed.minor < lowestMinor) {   // step 5
        outcome.error = ErrorCode::UnsupportedApiVersion;
        return outcome;
    }
    outcome.agreed = agreed;
    return outcome;
}

// min <= max
[[nodiscard]] constexpr std::optional<ValidationFailure> validateVersionRange(const VersionRange& range) noexcept {
    if (range.min > range.max) {
        return ValidationFailure{.code = ErrorCode::InvalidActionArguments, .field = "min", .reason = "above_max"};
    }
    return std::nullopt;
}

// FR-048
[[nodiscard]] constexpr ErrorDisposition defaultDisposition(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::UnsupportedApiVersion:
        return ErrorDisposition::AbortPresentation;
    case ErrorCode::UnknownElement:
    case ErrorCode::UnsupportedAction:
    case ErrorCode::InvalidActionArguments:
        return ErrorDisposition::Revise;
    case ErrorCode::EditorUnavailable:
        return ErrorDisposition::RetryAfterEditorOpens;
    case ErrorCode::ElementUnavailable:
        return ErrorDisposition::RetryAfterAvailableElseRevise;
    case ErrorCode::ActionExecutionFailed:
    case ErrorCode::OperationTimeout:
        return ErrorDisposition::RetryOnceThenAbortScene;
    case ErrorCode::OperationCancelled:
        return ErrorDisposition::NoAction;
    case ErrorCode::SchemaRevisionMismatch:
        return ErrorDisposition::RefetchSchemaThenRetry;
    }
    return ErrorDisposition::Revise;   // a code outside the enum: report it so the file's author can revise
}

// FR-007, FR-050. Checks in order, the first failure returned: elementId, type, label, description, parent, actions,
// relatedParameters, tags, default.
[[nodiscard]] inline std::optional<ValidationFailure> validateElementDefinition(const ElementDefinition& d) noexcept {
    namespace L = PresentationLimits;
    constexpr ErrorCode kCode = ErrorCode::InvalidActionArguments;
    if (!isValidElementId(d.elementId)) {
        return ValidationFailure{.code = kCode, .field = "elementId", .reason = "bad_grammar"};
    }
    if (toWireName(d.type).empty()) {
        return ValidationFailure{.code = kCode, .field = "type", .reason = "out_of_range"};
    }
    const std::size_t labelLength = detail::presentationCodePointCount(d.label);
    if (labelLength < L::kMinLabelLength) {
        return ValidationFailure{.code = kCode, .field = "label", .reason = "too_short"};
    }
    if (labelLength > L::kMaxLabelLength) {
        return ValidationFailure{.code = kCode, .field = "label", .reason = "too_long"};
    }
    if (d.description.has_value() && detail::presentationCodePointCount(*d.description) > L::kMaxDescriptionLength) {
        return ValidationFailure{.code = kCode, .field = "description", .reason = "too_long"};
    }
    if (d.parent.has_value()) {
        if (!isValidElementId(*d.parent)) {
            return ValidationFailure{.code = kCode, .field = "parent", .reason = "bad_grammar"};
        }
        if (*d.parent == d.elementId) {
            return ValidationFailure{.code = kCode, .field = "parent", .reason = "self_parent"};
        }
    } else if (d.type == ElementType::Tooltip) {
        return ValidationFailure{.code = kCode, .field = "parent", .reason = "missing"};
    }
    unsigned seenActions = 0;
    for (const ActionType action : d.actions) {
        if (toWireName(action).empty()) {
            return ValidationFailure{.code = kCode, .field = "actions[]", .reason = "out_of_range"};
        }
        const unsigned bit = 1u << static_cast<unsigned>(action);
        if ((seenActions & bit) != 0u) {
            return ValidationFailure{.code = kCode, .field = "actions[]", .reason = "duplicate"};
        }
        seenActions |= bit;
        if (!isActionAllowedForType(d.type, action)) {
            return ValidationFailure{.code = kCode, .field = "actions[]", .reason = "not_allowed_for_type"};
        }
    }
    if (d.relatedParameters.size() > L::kMaxRelatedParameters) {
        return ValidationFailure{.code = kCode, .field = "relatedParameters", .reason = "too_many"};
    }
    for (const std::string& parameter : d.relatedParameters) {
        if (!isValidElementId(parameter)) {
            return ValidationFailure{.code = kCode, .field = "relatedParameters[]", .reason = "bad_grammar"};
        }
    }
    if (d.tags.size() > L::kMaxTags) {
        return ValidationFailure{.code = kCode, .field = "tags", .reason = "too_many"};
    }
    for (const std::string& tag : d.tags) {
        if (!isValidSegmentId(tag)) {
            return ValidationFailure{.code = kCode, .field = "tags[]", .reason = "bad_grammar"};
        }
    }
    if (d.defaultState.has_value()) {
        if (d.defaultState->selected.has_value() && d.type != ElementType::Tab) {
            return ValidationFailure{.code = kCode, .field = "default.selected", .reason = "wrong_type"};
        }
        if (d.defaultState->expanded.has_value() && d.type != ElementType::Panel &&
            d.type != ElementType::Section) {
            return ValidationFailure{.code = kCode, .field = "default.expanded", .reason = "wrong_type"};
        }
    }
    return std::nullopt;
}

// FR-007, FR-011, FR-026, FR-035. Checks in order, the first failure returned: pluginId, schemaRevision,
// schemaGeneration, element count, each element (validateElementDefinition's failure unchanged), unique ids, parents
// present, no parent cycle, one default per tab group, highlight styles, each action's capability, actionTypes.
// PD13: fixed-size stack scratch sized by kMaxSchemaElements (about 20 KB: parent index, visit marks, per-group
// counters) and pairwise identifier comparison, no heap; call it on a thread with a normal stack (UI and test
// threads have 1 MB or more).
[[nodiscard]] inline std::optional<ValidationFailure> validateSchemaDocument(const PresentationSchema& s) noexcept {
    namespace L = PresentationLimits;
    constexpr ErrorCode kCode = ErrorCode::InvalidActionArguments;
    if (!isValidSegmentId(s.pluginId)) {
        return ValidationFailure{.code = kCode, .field = "pluginId", .reason = "bad_grammar"};
    }
    if (s.schemaRevision < L::kMinSchemaNumber || s.schemaRevision > L::kMaxSchemaNumber) {
        return ValidationFailure{.code = kCode, .field = "schemaRevision", .reason = "out_of_range"};
    }
    if (s.schemaGeneration < L::kMinSchemaNumber || s.schemaGeneration > L::kMaxSchemaNumber) {
        return ValidationFailure{.code = kCode, .field = "schemaGeneration", .reason = "out_of_range"};
    }
    const std::size_t count = s.elements.size();
    if (count > L::kMaxSchemaElements) {
        return ValidationFailure{.code = kCode, .field = "elements", .reason = "too_many"};
    }
    for (const ElementDefinition& element : s.elements) {
        if (auto failure = validateElementDefinition(element)) {
            return failure;
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t j = i + 1; j < count; ++j) {
            if (s.elements[i].elementId == s.elements[j].elementId) {
                return ValidationFailure{.code = kCode, .field = "elements[].id", .reason = "duplicate"};
            }
        }
    }

    // Parent index per element; kNoParent for a top-level element.
    constexpr std::uint16_t kNoParent = 0xFFFF;
    std::array<std::uint16_t, L::kMaxSchemaElements> parentIndex{};
    for (std::size_t i = 0; i < count; ++i) {
        parentIndex[i] = kNoParent;
        const std::optional<std::string>& parent = s.elements[i].parent;
        if (!parent.has_value()) {
            continue;
        }
        std::size_t j = 0;
        while (j < count && s.elements[j].elementId != *parent) {
            ++j;
        }
        if (j == count) {
            return ValidationFailure{.code = kCode, .field = "elements[].parent", .reason = "unknown_parent"};
        }
        parentIndex[i] = static_cast<std::uint16_t>(j);
    }

    // Acyclic: walk up from each unvisited element, marking the walk 1 (on this walk); meeting a 1 again is a cycle.
    // The walk is then marked 2 (done), so each element is walked over at most twice.
    std::array<std::uint8_t, L::kMaxSchemaElements> visitMark{};
    for (std::size_t i = 0; i < count; ++i) {
        auto j = static_cast<std::uint16_t>(i);   // i < kMaxSchemaElements < kNoParent
        while (j != kNoParent && visitMark[j] == 0u) {
            visitMark[j] = 1u;
            j = parentIndex[j];
        }
        if (j != kNoParent && visitMark[j] == 1u) {
            return ValidationFailure{.code = kCode, .field = "elements[].parent", .reason = "cycle"};
        }
        j = static_cast<std::uint16_t>(i);
        while (j != kNoParent && visitMark[j] == 1u) {
            visitMark[j] = 2u;
            j = parentIndex[j];
        }
    }

    // Tab groups: the tabs sharing one parent (counted at the parent's index), or the tabs with no parent (the
    // top-level group). Each group that has a tab has exactly one default.selected == true.
    std::array<std::uint16_t, L::kMaxSchemaElements> groupDefaults{};
    std::size_t topLevelDefaults = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const ElementDefinition& element = s.elements[i];
        if (element.type != ElementType::Tab || !element.defaultState.has_value() ||
            !element.defaultState->selected.value_or(false)) {
            continue;
        }
        if (parentIndex[i] == kNoParent) {
            ++topLevelDefaults;
        } else {
            ++groupDefaults[parentIndex[i]];
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (s.elements[i].type != ElementType::Tab) {
            continue;
        }
        const std::size_t defaults =
            parentIndex[i] == kNoParent ? topLevelDefaults : static_cast<std::size_t>(groupDefaults[parentIndex[i]]);
        if (defaults == 0) {
            return ValidationFailure{.code = kCode, .field = "elements[].default.selected", .reason = "no_group_default"};
        }
        if (defaults > 1) {
            return ValidationFailure{.code = kCode, .field = "elements[].default.selected", .reason = "multiple_group_defaults"};
        }
    }

    if (s.highlightStyles.size() > L::kMaxHighlightStyles) {
        return ValidationFailure{.code = kCode, .field = "highlightStyles", .reason = "too_many"};
    }
    bool hasDemoFocus = false;
    for (std::size_t i = 0; i < s.highlightStyles.size(); ++i) {
        if (!isValidSegmentId(s.highlightStyles[i])) {
            return ValidationFailure{.code = kCode, .field = "highlightStyles[]", .reason = "bad_grammar"};
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (s.highlightStyles[j] == s.highlightStyles[i]) {
                return ValidationFailure{.code = kCode, .field = "highlightStyles[]", .reason = "duplicate"};
            }
        }
        hasDemoFocus = hasDemoFocus || s.highlightStyles[i] == "demo_focus";
    }
    if (s.capabilities.hasCapability(Capability::Highlighting) && !hasDemoFocus) {
        return ValidationFailure{.code = kCode, .field = "highlightStyles", .reason = "missing_demo_focus"};
    }

    unsigned elementActions = 0;
    for (const ElementDefinition& element : s.elements) {
        for (const ActionType action : element.actions) {
            const std::optional<Capability> capability = capabilityForAction(element.type, action);
            if (!capability.has_value() || !s.capabilities.hasCapability(*capability)) {
                return ValidationFailure{.code = kCode, .field = "capabilities", .reason = "missing_for_action"};
            }
            elementActions |= 1u << static_cast<unsigned>(action);
        }
    }
    unsigned advertisedActions = 0;
    for (const ActionType action : s.actionTypes) {
        if (toWireName(action).empty()) {
            return ValidationFailure{.code = kCode, .field = "actionTypes[]", .reason = "out_of_range"};
        }
        advertisedActions |= 1u << static_cast<unsigned>(action);
    }
    if (advertisedActions != elementActions) {
        return ValidationFailure{.code = kCode, .field = "actionTypes", .reason = "not_union"};
    }
    return std::nullopt;
}

// FR-010, FR-035, FR-050: pluginId, highlight styles, maxHighlights, editorIndependentOperations.
[[nodiscard]] inline std::optional<ValidationFailure> validateCapabilities(const PresentationCapabilities& c) noexcept {
    namespace L = PresentationLimits;
    constexpr ErrorCode kCode = ErrorCode::InvalidActionArguments;
    if (!isValidSegmentId(c.pluginId)) {
        return ValidationFailure{.code = kCode, .field = "pluginId", .reason = "bad_grammar"};
    }
    if (c.highlightStyles.size() > L::kMaxHighlightStyles) {
        return ValidationFailure{.code = kCode, .field = "highlightStyles", .reason = "too_many"};
    }
    bool hasDemoFocus = false;
    for (std::size_t i = 0; i < c.highlightStyles.size(); ++i) {
        if (!isValidSegmentId(c.highlightStyles[i])) {
            return ValidationFailure{.code = kCode, .field = "highlightStyles[]", .reason = "bad_grammar"};
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (c.highlightStyles[j] == c.highlightStyles[i]) {
                return ValidationFailure{.code = kCode, .field = "highlightStyles[]", .reason = "duplicate"};
            }
        }
        hasDemoFocus = hasDemoFocus || c.highlightStyles[i] == "demo_focus";
    }
    if (c.capabilities.hasCapability(Capability::Highlighting) && !hasDemoFocus) {
        return ValidationFailure{.code = kCode, .field = "highlightStyles", .reason = "missing_demo_focus"};
    }
    if (c.maxHighlights < L::kMinSimultaneousHighlights || c.maxHighlights > L::kMaxSimultaneousHighlights) {
        return ValidationFailure{.code = kCode, .field = "maxHighlights", .reason = "out_of_range"};
    }
    unsigned seenOperations = 0;
    for (const PresentationOperation operation : c.editorIndependentOperations) {
        if (toWireName(operation).empty()) {
            return ValidationFailure{.code = kCode, .field = "editorIndependentOperations[]", .reason = "out_of_range"};
        }
        const unsigned bit = 1u << static_cast<unsigned>(operation);
        if ((seenOperations & bit) != 0u) {
            return ValidationFailure{.code = kCode, .field = "editorIndependentOperations[]", .reason = "duplicate"};
        }
        seenOperations |= bit;
    }
    return std::nullopt;
}

// FR-012, FR-050: the subset size and each identifier's grammar; an absent subset is the complete state.
[[nodiscard]] inline std::optional<ValidationFailure> validateStateQuery(const StateQuery& q) noexcept {
    constexpr ErrorCode kCode = ErrorCode::InvalidActionArguments;
    if (!q.elementIds.has_value()) {
        return std::nullopt;
    }
    if (q.elementIds->size() > PresentationLimits::kMaxStateQueryElements) {
        return ValidationFailure{.code = kCode, .field = "elementIds", .reason = "too_many"};
    }
    for (const std::string& elementId : *q.elementIds) {
        if (!isValidElementId(elementId)) {
            return ValidationFailure{.code = kCode, .field = "elementIds[]", .reason = "bad_grammar"};
        }
    }
    return std::nullopt;
}

// FR-014, FR-035: style grammar, durationMs range. The typed struct has no other key; an unknown wire key is the
// transport's step 1 (Phase 3).
[[nodiscard]] inline std::optional<ValidationFailure> validateHighlightArguments(const HighlightArguments& a) noexcept {
    namespace L = PresentationLimits;
    constexpr ErrorCode kCode = ErrorCode::InvalidActionArguments;
    if (a.style.has_value() && !isValidSegmentId(*a.style)) {
        return ValidationFailure{.code = kCode, .field = "arguments.style", .reason = "bad_grammar"};
    }
    if (a.durationMs.has_value() && (*a.durationMs < L::kMinDurationMs || *a.durationMs > L::kMaxDurationMs)) {
        return ValidationFailure{.code = kCode, .field = "arguments.durationMs", .reason = "out_of_range"};
    }
    return std::nullopt;
}

// FR-014, FR-048, FR-050: elementId, action, arguments (only with Highlight, then validateHighlightArguments'
// failure unchanged), the schemaRevision / schemaGeneration guards, timeoutMs.
[[nodiscard]] inline std::optional<ValidationFailure> validateActionRequest(const ActionRequest& r) noexcept {
    namespace L = PresentationLimits;
    constexpr ErrorCode kCode = ErrorCode::InvalidActionArguments;
    if (!isValidElementId(r.elementId)) {
        return ValidationFailure{.code = kCode, .field = "elementId", .reason = "bad_grammar"};
    }
    if (toWireName(r.action).empty()) {
        return ValidationFailure{.code = kCode, .field = "action", .reason = "out_of_range"};
    }
    if (r.arguments.has_value()) {
        if (r.action != ActionType::Highlight) {
            return ValidationFailure{.code = kCode, .field = "arguments", .reason = "not_allowed"};
        }
        if (auto failure = validateHighlightArguments(*r.arguments)) {
            return failure;
        }
    }
    if (r.schemaRevision.has_value() &&
        (*r.schemaRevision < L::kMinSchemaNumber || *r.schemaRevision > L::kMaxSchemaNumber)) {
        return ValidationFailure{.code = kCode, .field = "schemaRevision", .reason = "out_of_range"};
    }
    if (r.schemaGeneration.has_value() &&
        (*r.schemaGeneration < L::kMinSchemaNumber || *r.schemaGeneration > L::kMaxSchemaNumber)) {
        return ValidationFailure{.code = kCode, .field = "schemaGeneration", .reason = "out_of_range"};
    }
    if (r.timeoutMs.has_value() && (*r.timeoutMs < L::kMinTimeoutMs || *r.timeoutMs > L::kMaxTimeoutMs)) {
        return ValidationFailure{.code = kCode, .field = "timeoutMs", .reason = "out_of_range"};
    }
    return std::nullopt;
}

// FR-015, FR-048, FR-050: change count, each change (elementId, property, selected only true), the guards,
// timeoutMs.
[[nodiscard]] inline std::optional<ValidationFailure> validateStateChangeRequest(const StateChangeRequest& r) noexcept {
    namespace L = PresentationLimits;
    constexpr ErrorCode kCode = ErrorCode::InvalidActionArguments;
    if (r.changes.size() < L::kMinChangesPerRequest) {
        return ValidationFailure{.code = kCode, .field = "changes", .reason = "too_few"};
    }
    if (r.changes.size() > L::kMaxChangesPerRequest) {
        return ValidationFailure{.code = kCode, .field = "changes", .reason = "too_many"};
    }
    for (const StateChange& change : r.changes) {
        if (!isValidElementId(change.elementId)) {
            return ValidationFailure{.code = kCode, .field = "changes[].elementId", .reason = "bad_grammar"};
        }
        if (toWireName(change.property).empty()) {
            return ValidationFailure{.code = kCode, .field = "changes[].property", .reason = "out_of_range"};
        }
        if (change.property == StateProperty::Selected && !change.value) {
            return ValidationFailure{.code = kCode, .field = "changes[].value", .reason = "selected_only_true"};
        }
    }
    if (r.schemaRevision.has_value() &&
        (*r.schemaRevision < L::kMinSchemaNumber || *r.schemaRevision > L::kMaxSchemaNumber)) {
        return ValidationFailure{.code = kCode, .field = "schemaRevision", .reason = "out_of_range"};
    }
    if (r.schemaGeneration.has_value() &&
        (*r.schemaGeneration < L::kMinSchemaNumber || *r.schemaGeneration > L::kMaxSchemaNumber)) {
        return ValidationFailure{.code = kCode, .field = "schemaGeneration", .reason = "out_of_range"};
    }
    if (r.timeoutMs.has_value() && (*r.timeoutMs < L::kMinTimeoutMs || *r.timeoutMs > L::kMaxTimeoutMs)) {
        return ValidationFailure{.code = kCode, .field = "timeoutMs", .reason = "out_of_range"};
    }
    return std::nullopt;
}

// timeoutMs
[[nodiscard]] inline std::optional<ValidationFailure> validateOperationOptions(const OperationOptions& o) noexcept {
    namespace L = PresentationLimits;
    if (o.timeoutMs.has_value() && (*o.timeoutMs < L::kMinTimeoutMs || *o.timeoutMs > L::kMaxTimeoutMs)) {
        return ValidationFailure{.code = ErrorCode::InvalidActionArguments, .field = "timeoutMs", .reason = "out_of_range"};
    }
    return std::nullopt;
}

// FR-047, FR-050: code, message length, reason grammar, elementId grammar.
[[nodiscard]] inline std::optional<ValidationFailure> validatePresentationError(const PresentationError& e) noexcept {
    constexpr ErrorCode kCode = ErrorCode::InvalidActionArguments;
    if (toWireName(e.code).empty()) {
        return ValidationFailure{.code = kCode, .field = "code", .reason = "out_of_range"};
    }
    if (detail::presentationCodePointCount(e.message) > PresentationLimits::kMaxErrorMessageLength) {
        return ValidationFailure{.code = kCode, .field = "message", .reason = "too_long"};
    }
    if (e.reason.has_value() && !isValidSegmentId(*e.reason)) {
        return ValidationFailure{.code = kCode, .field = "reason", .reason = "bad_grammar"};
    }
    if (e.elementId.has_value() && !isValidElementId(*e.elementId)) {
        return ValidationFailure{.code = kCode, .field = "elementId", .reason = "bad_grammar"};
    }
    return std::nullopt;
}

} // namespace Krate::Plugins::Presentation
