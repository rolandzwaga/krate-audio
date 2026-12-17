// Presentation API wire codec (specs/krate-demo-phase3 plan §3.2 "presentation/presentation_wire_codec.h"; FR-024,
// FR-025, SC-011). nlohmann::json is used here only, never in a header.
//
// Encoders build nlohmann::ordered_json objects key by key in the order of the wire schemas'
// `properties` (apps/krate-demo/contracts/presentation/*.schema.json); no unordered container is iterated.
// Decoders read the document strictly against those schemas: a key that `additionalProperties: false` forbids, a
// missing required key, a wrong type, an unknown enum name or a value outside its PresentationLimits bound is a decode
// failure. Every decoder catches every exception and answers the step-1 error (invalid_action_arguments, a static
// field name). Request documents are then checked with the contract's validate* helpers, which carry the same bounds.
// The only doubles, ScrollFraction::vertical / horizontal, are range-checked by comparison alone
// (`!(v >= 0.0 && v <= 1.0)`); nothing here classifies a value as non-finite (plan §3.2 "Non-finite and out-of-range
// numbers"). The request byte bound is the adapter's (PresentationLimits::kMaxRequestBytes), not the codec's.

#include "presentation/presentation_wire_codec.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace Krate::Plugins::Presentation::Wire {

namespace {

using Json = nlohmann::ordered_json;   // keeps the document's key order (state.elements is in schema order, PD6)
namespace L = PresentationLimits;

constexpr std::int64_t kAnyInt64Min = std::numeric_limits<std::int64_t>::min();
constexpr std::int64_t kAnyInt64Max = std::numeric_limits<std::int64_t>::max();

// ==============================================================================
// Decode failure: static field and reason, thrown inside the .cpp only and caught by codecDecode
// ==============================================================================

struct CodecFailure {
    std::string_view field;    // static text
    std::string_view reason;   // static text
};

[[noreturn]] void codecFail(std::string_view field, std::string_view reason) {
    throw CodecFailure{.field = field, .reason = reason};
}

template <typename T>
Decoded<T> codecFailure(std::string_view field, std::string_view reason) noexcept {
    Decoded<T> decoded;
    PresentationError error;
    error.code = ErrorCode::InvalidActionArguments;
    try {
        error.message.reserve(field.size() + reason.size() + 2);
        error.message.append(field).append(": ").append(reason);
    } catch (...) {   // bad_alloc while naming the field: the code alone still answers step 1
        error.message.clear();
    }
    decoded.error = std::move(error);
    return decoded;
}

template <typename T, typename Read>
Decoded<T> codecDecode(std::string_view text, Read read) noexcept {
    try {
        const Json document = Json::parse(text.data(), text.data() + text.size());
        Decoded<T> decoded;
        decoded.value = read(document);
        return decoded;
    } catch (const CodecFailure& failure) {
        return codecFailure<T>(failure.field, failure.reason);
    } catch (const Json::exception&) {   // parse error, number overflow (1e999), type error
        return codecFailure<T>("document", "not_json");
    } catch (...) {                      // bad_alloc
        return codecFailure<T>("document", "decode_failed");
    }
}

// ==============================================================================
// Readers
// ==============================================================================

const Json* codecMember(const Json& object, std::string_view key) {
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (it.key() == key) {
            return &it.value();
        }
    }
    return nullptr;
}

// An object whose keys are all in `allowed` (additionalProperties: false).
void codecObject(const Json& value, std::string_view field, std::initializer_list<std::string_view> allowed) {
    if (!value.is_object()) {
        codecFail(field, "not_object");
    }
    for (auto it = value.begin(); it != value.end(); ++it) {
        bool known = false;
        for (const std::string_view key : allowed) {
            if (it.key() == key) {
                known = true;
                break;
            }
        }
        if (!known) {
            codecFail(field, "unknown_key");
        }
    }
}

const Json& codecRequired(const Json& object, std::string_view key, std::string_view field) {
    const Json* member = codecMember(object, key);
    if (member == nullptr) {
        codecFail(field, "missing");
    }
    return *member;
}

bool codecBool(const Json& value, std::string_view field) {
    if (!value.is_boolean()) {
        codecFail(field, "not_boolean");
    }
    return value.get<bool>();
}

// A JSON integer in [lo, hi]; hi >= 0 in every use.
std::int64_t codecInteger(const Json& value, std::string_view field, std::int64_t lo, std::int64_t hi) {
    if (value.is_number_unsigned()) {
        const auto unsignedValue = value.get<std::uint64_t>();
        if (std::cmp_greater(unsignedValue, hi) || std::cmp_less(unsignedValue, lo)) {
            codecFail(field, "out_of_range");
        }
        return static_cast<std::int64_t>(unsignedValue);
    }
    if (value.is_number_integer()) {
        const auto signedValue = value.get<std::int64_t>();
        if (signedValue < lo || signedValue > hi) {
            codecFail(field, "out_of_range");
        }
        return signedValue;
    }
    codecFail(field, "not_integer");
}

// operationId and sequence: an integer of at least 1, no maximum (presentation-api.md "Large operation identifiers").
std::uint64_t codecCounter(const Json& value, std::string_view field) {
    if (value.is_number_unsigned()) {
        const auto counter = value.get<std::uint64_t>();
        if (counter < 1u) {
            codecFail(field, "out_of_range");
        }
        return counter;
    }
    if (value.is_number_integer()) {
        codecFail(field, "out_of_range");   // negative
    }
    codecFail(field, "not_integer");
}

std::uint32_t codecVersionNumber(const Json& value, std::string_view field) {
    return static_cast<std::uint32_t>(codecInteger(value, field, 0, std::numeric_limits<std::uint32_t>::max()));
}

// common#/$defs/scrollFraction: a number in [0, 1], range-checked by comparison only (plan §3.2).
double codecFraction(const Json& value, std::string_view field) {
    if (!value.is_number()) {
        codecFail(field, "not_number");
    }
    const auto fraction = value.get<double>();
    if (fraction < 0.0 || fraction > 1.0) {
        codecFail(field, "out_of_range");
    }
    return fraction;
}

const std::string& codecString(const Json& value, std::string_view field) {
    if (!value.is_string()) {
        codecFail(field, "not_string");
    }
    return value.get_ref<const std::string&>();
}

// A string of minCodePoints to maxCodePoints UTF-8 code points (JSON Schema minLength / maxLength).
std::string codecText(const Json& value, std::string_view field, std::size_t minCodePoints, std::size_t maxCodePoints) {
    const std::string& text = codecString(value, field);
    const std::size_t length = detail::presentationCodePointCount(text);
    if (length < minCodePoints) {
        codecFail(field, "too_short");
    }
    if (length > maxCodePoints) {
        codecFail(field, "too_long");
    }
    return text;
}

std::string codecElementId(const Json& value, std::string_view field) {
    const std::string& id = codecString(value, field);
    if (!isValidElementId(id)) {
        codecFail(field, "bad_grammar");
    }
    return id;
}

std::string codecSegment(const Json& value, std::string_view field) {
    const std::string& segment = codecString(value, field);
    if (!isValidSegmentId(segment)) {
        codecFail(field, "bad_grammar");
    }
    return segment;
}

template <typename Enum>
Enum codecEnum(const Json& value, std::string_view field) {
    const std::optional<Enum> parsed = parseWireName<Enum>(codecString(value, field));
    if (!parsed.has_value()) {
        codecFail(field, "unknown_value");
    }
    return *parsed;
}

// Checks only: a reference returned from a const-reference parameter could outlive a temporary argument.
void codecCheckArray(const Json& value, std::string_view field, std::size_t minItems, std::size_t maxItems) {
    if (!value.is_array()) {
        codecFail(field, "not_array");
    }
    if (value.size() < minItems) {
        codecFail(field, "too_few");
    }
    if (value.size() > maxItems) {
        codecFail(field, "too_many");
    }
}

ApiVersion codecVersion(const Json& value, std::string_view field) {
    codecObject(value, field, {"major", "minor"});
    ApiVersion version;
    version.major = codecVersionNumber(codecRequired(value, "major", field), field);
    version.minor = codecVersionNumber(codecRequired(value, "minor", field), field);
    return version;
}

// The response's apiVersion (required); every response except negotiate_presentation_version must carry this
// plugin's major (apiVersionV1 / errorResponseV1).
ApiVersion codecResponseVersion(const Json& document, bool anyMajor) {
    const ApiVersion version = codecVersion(codecRequired(document, "apiVersion", "apiVersion"), "apiVersion");
    if (!anyMajor && version.major != kApiVersion.major) {
        codecFail("apiVersion.major", "other_major");
    }
    return version;
}

std::int64_t codecSchemaNumber(const Json& value, std::string_view field) {
    return codecInteger(value, field, L::kMinSchemaNumber, L::kMaxSchemaNumber);
}

// uniqueItems arrays of enum names.
std::vector<ActionType> codecActions(const Json& value, std::string_view field) {
    const Json& array = value;
    codecCheckArray(array, field, 0, WireNameTable<ActionType>::kNames.size());
    std::vector<ActionType> actions;
    actions.reserve(array.size());
    unsigned seen = 0;
    for (const Json& item : array) {
        const auto action = codecEnum<ActionType>(item, field);
        const unsigned bit = 1u << static_cast<unsigned>(action);
        if ((seen & bit) != 0u) {
            codecFail(field, "duplicate");
        }
        seen |= bit;
        actions.push_back(action);
    }
    return actions;
}

CapabilitySet codecCapabilities(const Json& value, std::string_view field) {
    const Json& array = value;
    codecCheckArray(array, field, 0, WireNameTable<Capability>::kNames.size());
    CapabilitySet set;
    for (const Json& item : array) {
        const auto capability = codecEnum<Capability>(item, field);
        if (set.hasCapability(capability)) {
            codecFail(field, "duplicate");
        }
        set.addCapability(capability);
    }
    return set;
}

std::vector<std::string> codecHighlightStyles(const Json& value, std::string_view field) {
    const Json& array = value;
    codecCheckArray(array, field, 0, L::kMaxHighlightStyles);
    std::vector<std::string> styles;
    styles.reserve(array.size());
    for (const Json& item : array) {
        std::string style = codecSegment(item, field);
        for (const std::string& earlier : styles) {
            if (earlier == style) {
                codecFail(field, "duplicate");
            }
        }
        styles.push_back(std::move(style));
    }
    return styles;
}

// common#/$defs/error
PresentationError codecError(const Json& value) {
    codecObject(value, "error",
                {"code", "message", "elementId", "action", "property", "operationId", "reason",
                 "expectedSchemaRevision", "actualSchemaRevision", "expectedSchemaGeneration",
                 "actualSchemaGeneration"});
    PresentationError error;
    error.code = codecEnum<ErrorCode>(codecRequired(value, "code", "error.code"), "error.code");
    error.message = codecText(codecRequired(value, "message", "error.message"), "error.message", 0,
                              L::kMaxErrorMessageLength);
    if (const Json* member = codecMember(value, "elementId")) {
        error.elementId = codecElementId(*member, "error.elementId");
    }
    if (const Json* member = codecMember(value, "action")) {
        error.action = codecEnum<ActionType>(*member, "error.action");
    }
    if (const Json* member = codecMember(value, "property")) {
        error.property = codecEnum<StateProperty>(*member, "error.property");
    }
    if (const Json* member = codecMember(value, "operationId")) {
        error.operationId = codecCounter(*member, "error.operationId");
    }
    if (const Json* member = codecMember(value, "reason")) {
        error.reason = codecSegment(*member, "error.reason");
    }
    if (const Json* member = codecMember(value, "expectedSchemaRevision")) {
        error.expectedSchemaRevision = codecSchemaNumber(*member, "error.expectedSchemaRevision");
    }
    if (const Json* member = codecMember(value, "actualSchemaRevision")) {
        error.actualSchemaRevision = codecSchemaNumber(*member, "error.actualSchemaRevision");
    }
    if (const Json* member = codecMember(value, "expectedSchemaGeneration")) {
        error.expectedSchemaGeneration = codecSchemaNumber(*member, "error.expectedSchemaGeneration");
    }
    if (const Json* member = codecMember(value, "actualSchemaGeneration")) {
        error.actualSchemaGeneration = codecSchemaNumber(*member, "error.actualSchemaGeneration");
    }
    return error;
}

// common#/$defs/elementState
ElementState codecElementState(const Json& value) {
    codecObject(value, "state",
                {"selected", "open", "expanded", "visible", "available", "highlighted", "tooltipVisible",
                 "scrollFraction"});
    ElementState state;
    if (const Json* member = codecMember(value, "selected")) {
        state.selected = codecBool(*member, "state.selected");
    }
    if (const Json* member = codecMember(value, "open")) {
        state.open = codecBool(*member, "state.open");
    }
    if (const Json* member = codecMember(value, "expanded")) {
        state.expanded = codecBool(*member, "state.expanded");
    }
    if (const Json* member = codecMember(value, "visible")) {
        state.visible = codecBool(*member, "state.visible");
    }
    if (const Json* member = codecMember(value, "available")) {
        state.available = codecBool(*member, "state.available");
    }
    if (const Json* member = codecMember(value, "highlighted")) {
        codecObject(*member, "state.highlighted", {"style", "persistent"});
        HighlightState highlight;
        highlight.style = codecSegment(codecRequired(*member, "style", "state.highlighted.style"),
                                       "state.highlighted.style");
        highlight.persistent = codecBool(codecRequired(*member, "persistent", "state.highlighted.persistent"),
                                         "state.highlighted.persistent");
        state.highlighted = std::move(highlight);
    }
    if (const Json* member = codecMember(value, "tooltipVisible")) {
        state.tooltipVisible = codecBool(*member, "state.tooltipVisible");
    }
    if (const Json* member = codecMember(value, "scrollFraction")) {
        codecObject(*member, "state.scrollFraction", {"vertical", "horizontal"});
        ScrollFraction fraction;
        fraction.vertical = codecFraction(codecRequired(*member, "vertical", "state.scrollFraction.vertical"),
                                          "state.scrollFraction.vertical");
        fraction.horizontal = codecFraction(codecRequired(*member, "horizontal", "state.scrollFraction.horizontal"),
                                            "state.scrollFraction.horizontal");
        state.scrollFraction = fraction;
    }
    return state;
}

// common#/$defs/changeResult; error present exactly when outcome is failed.
std::vector<ChangeResult> codecChangeResults(const Json& value) {
    const Json& array = value;
    codecCheckArray(array, "results", 0, L::kMaxChangesPerRequest);
    std::vector<ChangeResult> results;
    results.reserve(array.size());
    for (const Json& item : array) {
        codecObject(item, "results[]", {"elementId", "property", "outcome", "error"});
        ChangeResult result;
        result.elementId = codecElementId(codecRequired(item, "elementId", "results[].elementId"),
                                          "results[].elementId");
        result.property = codecEnum<StateProperty>(codecRequired(item, "property", "results[].property"),
                                                   "results[].property");
        result.outcome = codecEnum<ChangeOutcome>(codecRequired(item, "outcome", "results[].outcome"),
                                                  "results[].outcome");
        const Json* error = codecMember(item, "error");
        if (result.outcome == ChangeOutcome::Failed) {
            if (error == nullptr) {
                codecFail("results[].error", "missing");
            }
            result.error = codecError(*error);
        } else if (error != nullptr) {
            codecFail("results[].error", "not_allowed");
        }
        results.push_back(std::move(result));
    }
    return results;
}

// error present exactly when `errorExpected`.
std::optional<PresentationError> codecStatusError(const Json& document, bool errorExpected) {
    const Json* error = codecMember(document, "error");
    if (errorExpected) {
        if (error == nullptr) {
            codecFail("error", "missing");
        }
        return codecError(*error);
    }
    if (error != nullptr) {
        codecFail("error", "not_allowed");
    }
    return std::nullopt;
}

// element.schema.json
ElementDefinition codecElement(const Json& value) {
    codecObject(value, "elements[]",
                {"id", "type", "label", "description", "parent", "actions", "relatedParameters", "tags", "default"});
    ElementDefinition element;
    element.elementId = codecElementId(codecRequired(value, "id", "elements[].id"), "elements[].id");
    element.type = codecEnum<ElementType>(codecRequired(value, "type", "elements[].type"), "elements[].type");
    element.label = codecText(codecRequired(value, "label", "elements[].label"), "elements[].label",
                              L::kMinLabelLength, L::kMaxLabelLength);
    if (const Json* member = codecMember(value, "description")) {
        element.description = codecText(*member, "elements[].description", 0, L::kMaxDescriptionLength);
    }
    if (const Json* member = codecMember(value, "parent")) {
        element.parent = codecElementId(*member, "elements[].parent");
    } else if (element.type == ElementType::Tooltip) {
        codecFail("elements[].parent", "missing");
    }
    element.actions = codecActions(codecRequired(value, "actions", "elements[].actions"), "elements[].actions");
    for (const ActionType action : element.actions) {
        if (!isActionAllowedForType(element.type, action)) {
            codecFail("elements[].actions", "not_allowed_for_type");
        }
    }
    if (const Json* member = codecMember(value, "relatedParameters")) {
        const Json& array = *member;
        codecCheckArray(array, "elements[].relatedParameters", 0, L::kMaxRelatedParameters);
        element.relatedParameters.reserve(array.size());
        for (const Json& item : array) {
            element.relatedParameters.push_back(codecElementId(item, "elements[].relatedParameters"));
        }
    }
    if (const Json* member = codecMember(value, "tags")) {
        const Json& array = *member;
        codecCheckArray(array, "elements[].tags", 0, L::kMaxTags);
        element.tags.reserve(array.size());
        for (const Json& item : array) {
            element.tags.push_back(codecSegment(item, "elements[].tags"));
        }
    }
    if (const Json* member = codecMember(value, "default")) {
        // tab: selected only; panel and section: expanded only; every other type: no default.
        switch (element.type) {
        case ElementType::Tab:
            codecObject(*member, "elements[].default", {"selected"});
            break;
        case ElementType::Panel:
        case ElementType::Section:
            codecObject(*member, "elements[].default", {"expanded"});
            break;
        default:
            codecFail("elements[].default", "not_allowed_for_type");
        }
        ElementDefault defaults;
        if (const Json* selected = codecMember(*member, "selected")) {
            defaults.selected = codecBool(*selected, "elements[].default.selected");
        }
        if (const Json* expanded = codecMember(*member, "expanded")) {
            defaults.expanded = codecBool(*expanded, "elements[].default.expanded");
        }
        element.defaultState = defaults;
    }
    return element;
}

// "<payload> or errorResponse": the error form is exactly {apiVersion, error}. `payloadKeys` includes "apiVersion".
template <typename Payload, typename ReadPayload>
QueryResult<Payload> codecQuery(const Json& document, bool anyMajor, std::initializer_list<std::string_view> payloadKeys,
                                ReadPayload readPayload) {
    if (!document.is_object()) {
        codecFail("document", "not_object");
    }
    QueryResult<Payload> response;
    response.apiVersion = codecResponseVersion(document, anyMajor);
    if (const Json* error = codecMember(document, "error"); error != nullptr && document.size() == 2) {
        response.error = codecError(*error);
        return response;
    }
    codecObject(document, "document", payloadKeys);
    response.result = readPayload(document);
    return response;
}

// ==============================================================================
// Writers (schema property order)
// ==============================================================================

template <typename Enum>
std::string codecName(Enum value) {
    return std::string(toWireName(value));
}

std::string codecDump(const Json& document) {
    return document.dump(-1, ' ', false, Json::error_handler_t::replace);
}

Json codecWriteVersion(const ApiVersion& version) {
    Json json = Json::object();
    json["major"] = version.major;
    json["minor"] = version.minor;
    return json;
}

Json codecWriteError(const PresentationError& error) {
    Json json = Json::object();
    json["code"] = codecName(error.code);
    json["message"] = error.message;
    if (error.elementId) {
        json["elementId"] = *error.elementId;
    }
    if (error.action) {
        json["action"] = codecName(*error.action);
    }
    if (error.property) {
        json["property"] = codecName(*error.property);
    }
    if (error.operationId) {
        json["operationId"] = *error.operationId;
    }
    if (error.reason) {
        json["reason"] = *error.reason;
    }
    if (error.expectedSchemaRevision) {
        json["expectedSchemaRevision"] = *error.expectedSchemaRevision;
    }
    if (error.actualSchemaRevision) {
        json["actualSchemaRevision"] = *error.actualSchemaRevision;
    }
    if (error.expectedSchemaGeneration) {
        json["expectedSchemaGeneration"] = *error.expectedSchemaGeneration;
    }
    if (error.actualSchemaGeneration) {
        json["actualSchemaGeneration"] = *error.actualSchemaGeneration;
    }
    return json;
}

Json codecWriteElementState(const ElementState& state) {
    Json json = Json::object();
    if (state.selected) {
        json["selected"] = *state.selected;
    }
    if (state.open) {
        json["open"] = *state.open;
    }
    if (state.expanded) {
        json["expanded"] = *state.expanded;
    }
    if (state.visible) {
        json["visible"] = *state.visible;
    }
    if (state.available) {
        json["available"] = *state.available;
    }
    if (state.highlighted) {
        Json highlight = Json::object();
        highlight["style"] = state.highlighted->style;
        highlight["persistent"] = state.highlighted->persistent;
        json["highlighted"] = std::move(highlight);
    }
    if (state.tooltipVisible) {
        json["tooltipVisible"] = *state.tooltipVisible;
    }
    if (state.scrollFraction) {
        Json fraction = Json::object();
        fraction["vertical"] = state.scrollFraction->vertical;
        fraction["horizontal"] = state.scrollFraction->horizontal;
        json["scrollFraction"] = std::move(fraction);
    }
    return json;
}

Json codecWriteChangeResults(const std::vector<ChangeResult>& results) {
    Json array = Json::array();
    for (const ChangeResult& result : results) {
        Json json = Json::object();
        json["elementId"] = result.elementId;
        json["property"] = codecName(result.property);
        json["outcome"] = codecName(result.outcome);
        if (result.error) {
            json["error"] = codecWriteError(*result.error);
        }
        array.push_back(std::move(json));
    }
    return array;
}

template <typename Enum>
Json codecWriteNames(const std::vector<Enum>& values) {
    Json array = Json::array();
    for (const Enum value : values) {
        array.push_back(codecName(value));
    }
    return array;
}

Json codecWriteStrings(const std::vector<std::string>& values) {
    Json array = Json::array();
    for (const std::string& value : values) {
        array.push_back(value);
    }
    return array;
}

Json codecWriteCapabilities(const CapabilitySet& capabilities) {
    Json array = Json::array();
    for (std::size_t i = 0; i < WireNameTable<Capability>::kNames.size(); ++i) {
        const auto capability = static_cast<Capability>(i);
        if (capabilities.hasCapability(capability)) {
            array.push_back(codecName(capability));
        }
    }
    return array;
}

Json codecWriteElement(const ElementDefinition& element) {
    Json json = Json::object();
    json["id"] = element.elementId;
    json["type"] = codecName(element.type);
    json["label"] = element.label;
    if (element.description) {
        json["description"] = *element.description;
    }
    if (element.parent) {
        json["parent"] = *element.parent;
    }
    json["actions"] = codecWriteNames(element.actions);
    if (!element.relatedParameters.empty()) {
        json["relatedParameters"] = codecWriteStrings(element.relatedParameters);
    }
    if (!element.tags.empty()) {
        json["tags"] = codecWriteStrings(element.tags);
    }
    if (element.defaultState) {
        Json defaults = Json::object();
        if (element.defaultState->selected) {
            defaults["selected"] = *element.defaultState->selected;
        }
        if (element.defaultState->expanded) {
            defaults["expanded"] = *element.defaultState->expanded;
        }
        json["default"] = std::move(defaults);
    }
    return json;
}

// "<payload> or errorResponse".
template <typename Payload, typename WritePayload>
std::string codecWriteQuery(const QueryResult<Payload>& response, WritePayload writePayload) {
    Json json = Json::object();
    json["apiVersion"] = codecWriteVersion(response.apiVersion);
    if (response.error) {
        json["error"] = codecWriteError(*response.error);
    } else if (response.result) {
        writePayload(json, *response.result);
    }
    return codecDump(json);
}

void codecWriteGuards(Json& json, const std::optional<std::int64_t>& schemaRevision,
                      const std::optional<std::int64_t>& schemaGeneration,
                      const std::optional<std::int64_t>& timeoutMs) {
    if (schemaRevision) {
        json["schemaRevision"] = *schemaRevision;
    }
    if (schemaGeneration) {
        json["schemaGeneration"] = *schemaGeneration;
    }
    if (timeoutMs) {
        json["timeoutMs"] = *timeoutMs;
    }
}

void codecReadGuards(const Json& document, std::optional<std::int64_t>& schemaRevision,
                     std::optional<std::int64_t>& schemaGeneration, std::optional<std::int64_t>& timeoutMs) {
    // Any integer here: the bounds are the validate* helpers' (step 1, the same field names).
    if (const Json* member = codecMember(document, "schemaRevision")) {
        schemaRevision = codecInteger(*member, "schemaRevision", kAnyInt64Min, kAnyInt64Max);
    }
    if (const Json* member = codecMember(document, "schemaGeneration")) {
        schemaGeneration = codecInteger(*member, "schemaGeneration", kAnyInt64Min, kAnyInt64Max);
    }
    if (const Json* member = codecMember(document, "timeoutMs")) {
        timeoutMs = codecInteger(*member, "timeoutMs", kAnyInt64Min, kAnyInt64Max);
    }
}

void codecApplyValidation(const std::optional<ValidationFailure>& failure) {
    if (failure.has_value()) {
        codecFail(failure->field, failure->reason);
    }
}

} // namespace

// ==============================================================================
// Requests
// ==============================================================================

std::string encodePresentationRequest(const VersionRange& offered) {
    Json json = Json::object();
    json["min"] = codecWriteVersion(offered.min);
    json["max"] = codecWriteVersion(offered.max);
    return codecDump(json);
}

std::string encodePresentationRequest(const StateQuery& query) {
    Json json = Json::object();
    if (query.elementIds) {
        json["elementIds"] = codecWriteStrings(*query.elementIds);
    }
    return codecDump(json);
}

std::string encodePresentationRequest(const ActionRequest& request) {
    Json json = Json::object();
    json["elementId"] = request.elementId;
    json["action"] = codecName(request.action);
    if (request.arguments) {
        Json arguments = Json::object();
        if (request.arguments->style) {
            arguments["style"] = *request.arguments->style;
        }
        if (request.arguments->durationMs) {
            arguments["durationMs"] = *request.arguments->durationMs;
        }
        json["arguments"] = std::move(arguments);
    }
    codecWriteGuards(json, request.schemaRevision, request.schemaGeneration, request.timeoutMs);
    return codecDump(json);
}

std::string encodePresentationRequest(const StateChangeRequest& request) {
    Json json = Json::object();
    Json changes = Json::array();
    for (const StateChange& change : request.changes) {
        Json item = Json::object();
        item["elementId"] = change.elementId;
        item["property"] = codecName(change.property);
        item["value"] = change.value;
        changes.push_back(std::move(item));
    }
    json["changes"] = std::move(changes);
    codecWriteGuards(json, request.schemaRevision, request.schemaGeneration, request.timeoutMs);
    return codecDump(json);
}

std::string encodePresentationRequest(const OperationOptions& options) {
    Json json = Json::object();
    if (options.timeoutMs) {
        json["timeoutMs"] = *options.timeoutMs;
    }
    return codecDump(json);
}

std::string encodeOperationIdRequest(OperationId operationId) {
    Json json = Json::object();
    json["operationId"] = operationId;
    return codecDump(json);
}

std::string encodeEmptyRequest() {
    return codecDump(Json::object());
}

Decoded<VersionRange> decodeNegotiateRequest(std::string_view json) noexcept {
    return codecDecode<VersionRange>(json, [](const Json& document) {
        codecObject(document, "document", {"min", "max"});
        VersionRange range;
        range.min = codecVersion(codecRequired(document, "min", "min"), "min");
        range.max = codecVersion(codecRequired(document, "max", "max"), "max");
        codecApplyValidation(validateVersionRange(range));
        return range;
    });
}

Decoded<StateQuery> decodeStateQueryRequest(std::string_view json) noexcept {
    return codecDecode<StateQuery>(json, [](const Json& document) {
        codecObject(document, "document", {"elementIds"});
        StateQuery query;
        if (const Json* member = codecMember(document, "elementIds")) {
            const Json& array = *member;
            codecCheckArray(array, "elementIds", 0, L::kMaxStateQueryElements);
            std::vector<std::string> ids;
            ids.reserve(array.size());
            for (const Json& item : array) {
                ids.push_back(codecString(item, "elementIds[]"));
            }
            query.elementIds = std::move(ids);
        }
        codecApplyValidation(validateStateQuery(query));
        return query;
    });
}

Decoded<ActionRequest> decodeActionRequest(std::string_view json) noexcept {
    return codecDecode<ActionRequest>(json, [](const Json& document) {
        codecObject(document, "document",
                    {"elementId", "action", "arguments", "schemaRevision", "schemaGeneration", "timeoutMs"});
        ActionRequest request;
        request.elementId = codecString(codecRequired(document, "elementId", "elementId"), "elementId");
        request.action = codecEnum<ActionType>(codecRequired(document, "action", "action"), "action");
        if (const Json* member = codecMember(document, "arguments")) {
            codecObject(*member, "arguments", {"style", "durationMs"});
            HighlightArguments arguments;
            if (const Json* style = codecMember(*member, "style")) {
                arguments.style = codecString(*style, "arguments.style");
            }
            if (const Json* duration = codecMember(*member, "durationMs")) {
                arguments.durationMs = codecInteger(*duration, "arguments.durationMs", kAnyInt64Min, kAnyInt64Max);
            }
            request.arguments = std::move(arguments);
        }
        codecReadGuards(document, request.schemaRevision, request.schemaGeneration, request.timeoutMs);
        codecApplyValidation(validateActionRequest(request));
        return request;
    });
}

Decoded<StateChangeRequest> decodeStateChangeRequest(std::string_view json) noexcept {
    return codecDecode<StateChangeRequest>(json, [](const Json& document) {
        codecObject(document, "document", {"changes", "schemaRevision", "schemaGeneration", "timeoutMs"});
        StateChangeRequest request;
        const Json& changes = codecRequired(document, "changes", "changes");
        codecCheckArray(changes, "changes", L::kMinChangesPerRequest, L::kMaxChangesPerRequest);
        request.changes.reserve(changes.size());
        for (const Json& item : changes) {
            codecObject(item, "changes[]", {"elementId", "property", "value"});
            StateChange change;
            change.elementId = codecString(codecRequired(item, "elementId", "changes[].elementId"),
                                           "changes[].elementId");
            change.property = codecEnum<StateProperty>(codecRequired(item, "property", "changes[].property"),
                                                       "changes[].property");
            change.value = codecBool(codecRequired(item, "value", "changes[].value"), "changes[].value");
            request.changes.push_back(std::move(change));
        }
        codecReadGuards(document, request.schemaRevision, request.schemaGeneration, request.timeoutMs);
        codecApplyValidation(validateStateChangeRequest(request));
        return request;
    });
}

Decoded<OperationOptions> decodeOperationOptionsRequest(std::string_view json) noexcept {
    return codecDecode<OperationOptions>(json, [](const Json& document) {
        codecObject(document, "document", {"timeoutMs"});
        OperationOptions options;
        if (const Json* member = codecMember(document, "timeoutMs")) {
            options.timeoutMs = codecInteger(*member, "timeoutMs", kAnyInt64Min, kAnyInt64Max);
        }
        codecApplyValidation(validateOperationOptions(options));
        return options;
    });
}

Decoded<OperationId> decodeOperationIdRequest(std::string_view json) noexcept {
    return codecDecode<OperationId>(json, [](const Json& document) {
        codecObject(document, "document", {"operationId"});
        return OperationId{codecCounter(codecRequired(document, "operationId", "operationId"), "operationId")};
    });
}

Decoded<std::monostate> decodeEmptyRequest(std::string_view json) noexcept {
    return codecDecode<std::monostate>(json, [](const Json& document) {
        codecObject(document, "document", {});
        return std::monostate{};
    });
}

// ==============================================================================
// Responses and events
// ==============================================================================

std::string encodePresentationResponse(const NegotiateResponse& response) {
    return codecWriteQuery(response, [](Json& json, const ApiVersion& agreed) {
        json["agreedVersion"] = codecWriteVersion(agreed);
    });
}

std::string encodePresentationResponse(const CapabilitiesResponse& response) {
    return codecWriteQuery(response, [](Json& json, const PresentationCapabilities& capabilities) {
        json["pluginId"] = capabilities.pluginId;
        json["capabilities"] = codecWriteCapabilities(capabilities.capabilities);
        json["highlightStyles"] = codecWriteStrings(capabilities.highlightStyles);
        json["maxHighlights"] = capabilities.maxHighlights;
        json["editorIndependentOperations"] = codecWriteNames(capabilities.editorIndependentOperations);
    });
}

std::string encodePresentationResponse(const LifecycleResponse& response) {
    return codecWriteQuery(response, [](Json& json, const LifecycleStatus& status) {
        json["editorExists"] = status.editorExists;
        json["editorVisible"] = status.editorVisible;
        json["operationsAvailable"] = status.operationsAvailable;
        json["nonTerminalOperations"] = status.nonTerminalOperations;
    });
}

std::string encodePresentationResponse(const SchemaResponse& response) {
    return codecWriteQuery(response, [](Json& json, const PresentationSchema& schema) {
        json["pluginId"] = schema.pluginId;
        json["schemaRevision"] = schema.schemaRevision;
        json["schemaGeneration"] = schema.schemaGeneration;
        Json elements = Json::array();
        for (const ElementDefinition& element : schema.elements) {
            elements.push_back(codecWriteElement(element));
        }
        json["elements"] = std::move(elements);
        json["actionTypes"] = codecWriteNames(schema.actionTypes);
        json["capabilities"] = codecWriteCapabilities(schema.capabilities);
        json["highlightStyles"] = codecWriteStrings(schema.highlightStyles);
    });
}

std::string encodePresentationResponse(const StateResponse& response) {
    return codecWriteQuery(response, [](Json& json, const StateReport& report) {
        json["schemaRevision"] = report.schemaRevision;
        json["schemaGeneration"] = report.schemaGeneration;
        Json state = Json::object();
        if (report.state.selectedTab) {
            state["selectedTab"] = *report.state.selectedTab;
        }
        if (report.state.presentationMode) {
            state["presentationMode"] = *report.state.presentationMode;
        }
        Json elements = Json::object();
        for (const ElementStateEntry& entry : report.state.elements) {   // schema order (PD6)
            elements[entry.elementId] = codecWriteElementState(entry.state);
        }
        state["elements"] = std::move(elements);
        json["state"] = std::move(state);
    });
}

std::string encodePresentationResponse(const OperationStatusResponse& response) {
    return codecWriteQuery(response, [](Json& json, const OperationRecord& record) {
        json["operationId"] = record.operationId;
        json["operation"] = codecName(record.operation);
        json["status"] = codecName(record.status);
        if (record.elementId) {
            json["elementId"] = *record.elementId;
        }
        if (record.action) {
            json["action"] = codecName(*record.action);
        }
        if (!record.results.empty()) {
            json["results"] = codecWriteChangeResults(record.results);
        }
        if (record.error) {
            json["error"] = codecWriteError(*record.error);
        }
    });
}

std::string encodePresentationResponse(const CancelResponse& response) {
    return codecWriteQuery(response, [](Json& json, const CancelResult& result) {
        json["operationId"] = result.operationId;
        json["status"] = codecName(result.status);
        json["alreadyTerminal"] = result.alreadyTerminal;
    });
}

std::string encodePresentationResponse(const ActionResponse& response) {
    Json json = Json::object();
    json["apiVersion"] = codecWriteVersion(response.apiVersion);
    json["operationId"] = response.operationId;
    json["status"] = codecName(response.status);
    if (response.error) {
        json["error"] = codecWriteError(*response.error);
    }
    return codecDump(json);
}

std::string encodePresentationResponse(const StateChangeResponse& response) {
    Json json = Json::object();
    json["apiVersion"] = codecWriteVersion(response.apiVersion);
    json["operationId"] = response.operationId;
    json["status"] = codecName(response.status);
    if (!response.results.empty()) {
        json["results"] = codecWriteChangeResults(response.results);
    }
    if (response.error) {
        json["error"] = codecWriteError(*response.error);
    }
    return codecDump(json);
}

std::string encodePresentationEvent(const PresentationEvent& event) {
    Json json = Json::object();   // no apiVersion: the event path's version is the receiver IID
    json["type"] = codecName(event.type);
    json["sequence"] = event.sequence;
    if (event.elementId) {
        json["elementId"] = *event.elementId;
    }
    if (event.state) {
        json["state"] = codecWriteElementState(*event.state);
    }
    if (event.operationId) {
        json["operationId"] = *event.operationId;
    }
    if (event.status) {
        json["status"] = codecName(*event.status);
    }
    if (event.error) {
        json["error"] = codecWriteError(*event.error);
    }
    if (event.schemaRevision) {
        json["schemaRevision"] = *event.schemaRevision;
    }
    if (event.schemaGeneration) {
        json["schemaGeneration"] = *event.schemaGeneration;
    }
    return codecDump(json);
}

std::string encodePresentationError(const PresentationError& error) {
    Json json = Json::object();
    json["apiVersion"] = codecWriteVersion(kApiVersion);
    json["error"] = codecWriteError(error);
    return codecDump(json);
}

Decoded<NegotiateResponse> decodeNegotiateResponse(std::string_view json) noexcept {
    return codecDecode<NegotiateResponse>(json, [](const Json& document) {
        // negotiate-presentation-version.schema.json: apiVersion and agreedVersion of any major.
        return codecQuery<ApiVersion>(document, true, {"apiVersion", "agreedVersion"}, [](const Json& payload) {
            return codecVersion(codecRequired(payload, "agreedVersion", "agreedVersion"), "agreedVersion");
        });
    });
}

Decoded<CapabilitiesResponse> decodeCapabilitiesResponse(std::string_view json) noexcept {
    return codecDecode<CapabilitiesResponse>(json, [](const Json& document) {
        return codecQuery<PresentationCapabilities>(
            document, false,
            {"apiVersion", "pluginId", "capabilities", "highlightStyles", "maxHighlights",
             "editorIndependentOperations"},
            [](const Json& payload) {
                PresentationCapabilities capabilities;
                capabilities.pluginId = codecSegment(codecRequired(payload, "pluginId", "pluginId"), "pluginId");
                capabilities.capabilities =
                    codecCapabilities(codecRequired(payload, "capabilities", "capabilities"), "capabilities");
                capabilities.highlightStyles = codecHighlightStyles(
                    codecRequired(payload, "highlightStyles", "highlightStyles"), "highlightStyles");
                capabilities.maxHighlights =
                    codecInteger(codecRequired(payload, "maxHighlights", "maxHighlights"), "maxHighlights",
                                 L::kMinSimultaneousHighlights, L::kMaxSimultaneousHighlights);
                const Json& operations =
                    codecRequired(payload, "editorIndependentOperations", "editorIndependentOperations");
                codecCheckArray(operations, "editorIndependentOperations", 0,
                                WireNameTable<PresentationOperation>::kNames.size());
                unsigned seen = 0;
                for (const Json& item : operations) {
                    const auto operation = codecEnum<PresentationOperation>(item, "editorIndependentOperations");
                    const unsigned bit = 1u << static_cast<unsigned>(operation);
                    if ((seen & bit) != 0u) {
                        codecFail("editorIndependentOperations", "duplicate");
                    }
                    seen |= bit;
                    capabilities.editorIndependentOperations.push_back(operation);
                }
                return capabilities;
            });
    });
}

Decoded<LifecycleResponse> decodeLifecycleResponse(std::string_view json) noexcept {
    return codecDecode<LifecycleResponse>(json, [](const Json& document) {
        return codecQuery<LifecycleStatus>(
            document, false,
            {"apiVersion", "editorExists", "editorVisible", "operationsAvailable", "nonTerminalOperations"},
            [](const Json& payload) {
                LifecycleStatus status;
                status.editorExists =
                    codecBool(codecRequired(payload, "editorExists", "editorExists"), "editorExists");
                status.editorVisible =
                    codecBool(codecRequired(payload, "editorVisible", "editorVisible"), "editorVisible");
                status.operationsAvailable = codecBool(
                    codecRequired(payload, "operationsAvailable", "operationsAvailable"), "operationsAvailable");
                status.nonTerminalOperations = codecInteger(
                    codecRequired(payload, "nonTerminalOperations", "nonTerminalOperations"), "nonTerminalOperations",
                    0, static_cast<std::int64_t>(L::kMaxNonTerminalOperations));
                return status;
            });
    });
}

Decoded<SchemaResponse> decodeSchemaResponse(std::string_view json) noexcept {
    return codecDecode<SchemaResponse>(json, [](const Json& document) {
        return codecQuery<PresentationSchema>(
            document, false,
            {"apiVersion", "pluginId", "schemaRevision", "schemaGeneration", "elements", "actionTypes",
             "capabilities", "highlightStyles"},
            [](const Json& payload) {
                PresentationSchema schema;
                schema.pluginId = codecSegment(codecRequired(payload, "pluginId", "pluginId"), "pluginId");
                schema.schemaRevision =
                    codecSchemaNumber(codecRequired(payload, "schemaRevision", "schemaRevision"), "schemaRevision");
                schema.schemaGeneration = codecSchemaNumber(
                    codecRequired(payload, "schemaGeneration", "schemaGeneration"), "schemaGeneration");
                const Json& elements = codecRequired(payload, "elements", "elements");
                codecCheckArray(elements, "elements", 0, L::kMaxSchemaElements);
                schema.elements.reserve(elements.size());
                for (const Json& item : elements) {
                    schema.elements.push_back(codecElement(item));
                }
                schema.actionTypes =
                    codecActions(codecRequired(payload, "actionTypes", "actionTypes"), "actionTypes");
                schema.capabilities =
                    codecCapabilities(codecRequired(payload, "capabilities", "capabilities"), "capabilities");
                schema.highlightStyles = codecHighlightStyles(
                    codecRequired(payload, "highlightStyles", "highlightStyles"), "highlightStyles");
                return schema;
            });
    });
}

Decoded<StateResponse> decodeStateResponse(std::string_view json) noexcept {
    return codecDecode<StateResponse>(json, [](const Json& document) {
        return codecQuery<StateReport>(
            document, false, {"apiVersion", "schemaRevision", "schemaGeneration", "state"}, [](const Json& payload) {
                StateReport report;
                report.schemaRevision =
                    codecSchemaNumber(codecRequired(payload, "schemaRevision", "schemaRevision"), "schemaRevision");
                report.schemaGeneration = codecSchemaNumber(
                    codecRequired(payload, "schemaGeneration", "schemaGeneration"), "schemaGeneration");
                const Json& state = codecRequired(payload, "state", "state");
                codecObject(state, "state", {"selectedTab", "presentationMode", "elements"});
                if (const Json* member = codecMember(state, "selectedTab")) {
                    report.state.selectedTab = codecElementId(*member, "state.selectedTab");
                }
                if (const Json* member = codecMember(state, "presentationMode")) {
                    report.state.presentationMode = codecSegment(*member, "state.presentationMode");
                }
                const Json& elements = codecRequired(state, "elements", "state.elements");
                if (!elements.is_object()) {
                    codecFail("state.elements", "not_object");
                }
                if (elements.size() > L::kMaxSchemaElements) {   // maxProperties 4096
                    codecFail("state.elements", "too_many");
                }
                report.state.elements.reserve(elements.size());
                for (auto it = elements.begin(); it != elements.end(); ++it) {
                    if (!isValidElementId(it.key())) {
                        codecFail("state.elements", "bad_grammar");
                    }
                    report.state.elements.push_back(ElementStateEntry{.elementId = it.key(), .state = codecElementState(it.value())});
                }
                return report;
            });
    });
}

Decoded<OperationStatusResponse> decodeOperationStatusResponse(std::string_view json) noexcept {
    return codecDecode<OperationStatusResponse>(json, [](const Json& document) {
        return codecQuery<OperationRecord>(
            document, false,
            {"apiVersion", "operationId", "operation", "status", "elementId", "action", "results", "error"},
            [](const Json& payload) {
                OperationRecord record;
                record.operationId = codecCounter(codecRequired(payload, "operationId", "operationId"), "operationId");
                record.operation =
                    codecEnum<OperationKind>(codecRequired(payload, "operation", "operation"), "operation");
                record.status = codecEnum<OperationStatus>(codecRequired(payload, "status", "status"), "status");
                if (const Json* member = codecMember(payload, "elementId")) {
                    record.elementId = codecElementId(*member, "elementId");
                }
                if (const Json* member = codecMember(payload, "action")) {
                    record.action = codecEnum<ActionType>(*member, "action");
                }
                if (const Json* member = codecMember(payload, "results")) {
                    record.results = codecChangeResults(*member);
                }
                record.error = codecStatusError(payload, record.status == OperationStatus::Failed ||
                                                             record.status == OperationStatus::Cancelled);
                return record;
            });
    });
}

Decoded<CancelResponse> decodeCancelResponse(std::string_view json) noexcept {
    return codecDecode<CancelResponse>(json, [](const Json& document) {
        return codecQuery<CancelResult>(
            document, false, {"apiVersion", "operationId", "status", "alreadyTerminal"}, [](const Json& payload) {
                CancelResult result;
                result.operationId = codecCounter(codecRequired(payload, "operationId", "operationId"), "operationId");
                result.status = codecEnum<OperationStatus>(codecRequired(payload, "status", "status"), "status");
                result.alreadyTerminal =
                    codecBool(codecRequired(payload, "alreadyTerminal", "alreadyTerminal"), "alreadyTerminal");
                return result;
            });
    });
}

Decoded<ActionResponse> decodeActionResponse(std::string_view json) noexcept {
    return codecDecode<ActionResponse>(json, [](const Json& document) {
        codecObject(document, "document", {"apiVersion", "operationId", "status", "error"});
        ActionResponse response;
        response.apiVersion = codecResponseVersion(document, false);
        response.operationId = codecCounter(codecRequired(document, "operationId", "operationId"), "operationId");
        response.status = codecEnum<OperationStatus>(codecRequired(document, "status", "status"), "status");
        if (!isValidInitialStatus(response.status)) {
            codecFail("status", "not_initial");
        }
        response.error = codecStatusError(document, response.status == OperationStatus::Failed);
        return response;
    });
}

Decoded<StateChangeResponse> decodeStateChangeResponse(std::string_view json) noexcept {
    return codecDecode<StateChangeResponse>(json, [](const Json& document) {
        codecObject(document, "document", {"apiVersion", "operationId", "status", "results", "error"});
        StateChangeResponse response;
        response.apiVersion = codecResponseVersion(document, false);
        response.operationId = codecCounter(codecRequired(document, "operationId", "operationId"), "operationId");
        response.status = codecEnum<OperationStatus>(codecRequired(document, "status", "status"), "status");
        if (!isValidInitialStatus(response.status)) {
            codecFail("status", "not_initial");
        }
        if (const Json* member = codecMember(document, "results")) {
            response.results = codecChangeResults(*member);
        }
        response.error = codecStatusError(document, response.status == OperationStatus::Failed);
        return response;
    });
}

Decoded<PresentationEvent> decodePresentationEvent(std::string_view json) noexcept {
    return codecDecode<PresentationEvent>(json, [](const Json& document) {
        codecObject(document, "document",
                    {"type", "sequence", "elementId", "state", "operationId", "status", "error", "schemaRevision",
                     "schemaGeneration"});
        PresentationEvent event;
        event.type = codecEnum<EventType>(codecRequired(document, "type", "type"), "type");
        event.sequence = codecCounter(codecRequired(document, "sequence", "sequence"), "sequence");
        if (const Json* member = codecMember(document, "elementId")) {
            event.elementId = codecElementId(*member, "elementId");
        }
        if (const Json* member = codecMember(document, "state")) {
            event.state = codecElementState(*member);
        }
        if (const Json* member = codecMember(document, "operationId")) {
            event.operationId = codecCounter(*member, "operationId");
        }
        if (const Json* member = codecMember(document, "status")) {
            event.status = codecEnum<OperationStatus>(*member, "status");
        }
        if (const Json* member = codecMember(document, "error")) {
            event.error = codecError(*member);
        }
        if (const Json* member = codecMember(document, "schemaRevision")) {
            event.schemaRevision = codecSchemaNumber(*member, "schemaRevision");
        }
        if (const Json* member = codecMember(document, "schemaGeneration")) {
            event.schemaGeneration = codecSchemaNumber(*member, "schemaGeneration");
        }

        // event.schema.json allOf: the members each type requires.
        switch (event.type) {
        case EventType::PresentationStateChanged:
        case EventType::SelectedTabChanged:
        case EventType::ElementVisibilityChanged:
            if (!event.elementId) {
                codecFail("elementId", "missing");
            }
            if (!event.state) {
                codecFail("state", "missing");
            }
            break;
        case EventType::ActionCompleted:
            if (!event.operationId) {
                codecFail("operationId", "missing");
            }
            if (event.status != OperationStatus::Completed) {
                codecFail("status", "not_completed");
            }
            break;
        case EventType::ActionFailed:
            if (!event.operationId) {
                codecFail("operationId", "missing");
            }
            if (event.status != OperationStatus::Failed && event.status != OperationStatus::Cancelled) {
                codecFail("status", "not_failed_or_cancelled");
            }
            if (!event.error) {
                codecFail("error", "missing");
            }
            break;
        case EventType::SchemaChanged:
            if (!event.schemaRevision) {
                codecFail("schemaRevision", "missing");
            }
            if (!event.schemaGeneration) {
                codecFail("schemaGeneration", "missing");
            }
            break;
        }
        return event;
    });
}

} // namespace Krate::Plugins::Presentation::Wire
