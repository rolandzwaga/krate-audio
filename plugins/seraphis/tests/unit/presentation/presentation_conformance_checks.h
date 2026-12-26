#pragma once

// ==============================================================================
// Presentation API conformance checks (Krate Demo Phase 13 T022, FR-059, plan section 7.1)
// ==============================================================================
// What any plugin with the Presentation API must satisfy. The checks reach the plugin only through ConformanceHooks and
// find the elements they need in the schema and the state that it returns, so this header and its .cpp include no header
// of a plugin and name none of its elements. Each check asserts with Catch2 and runs on the plugin's UI thread.
// ==============================================================================

#include "presentation/presentation_contract.h"
#include "presentation/vst3/presentation_transport.h"

#include <functional>
#include <string>
#include <vector>

namespace SeraphisTest {

namespace Presentation = Krate::Plugins::Presentation;

struct ConformanceHooks {
    std::function<void()> openEditor, closeEditor;
    std::function<void()> drain;  // one tick of the plugin's presentation timer
    std::function<Presentation::IPresentationTransport*()> transport;
    std::function<Presentation::PresentationState()> readViews;  // the oracle: read from the live views
    std::function<std::vector<Presentation::PresentationEvent>()> takeEvents;  // received since the last call
    /// Installs an observer that gets each event while the plugin's receiver call is still running; an empty one
    /// removes it. For checkPanel.
    std::function<void(std::function<void(const Presentation::PresentationEvent&)>)> observeEvents;
    std::vector<std::string> forbiddenText;             // names that must never appear in a document
    std::vector<std::string> forbiddenOutsideSchema{};  // names that only the schema document may hold
};

/// Version 1.0 is agreed and a range without major 1 refused; capabilities and schema pass the contract's validators; two
/// schema calls are equal. With and without an editor.
void checkDiscovery(const ConformanceHooks& hooks);

/// `unknown_element`, `unsupported_action`, `editor_unavailable`, `element_unavailable`, and the seven precedence pairs,
/// each with its control request. The state is unchanged after each.
void checkErrors(const ConformanceHooks& hooks);

/// The whole bounds table of Phase 11's SC-032, inside and outside. Every document is searched for `forbiddenText` and
/// for an address, and every one but the schema for `forbiddenOutsideSchema`.
void checkBounds(const ConformanceHooks& hooks);

/// The reported state equals `readViews` after each action that the schema offers, on one element per type.
void checkStateEqualsViews(const ConformanceHooks& hooks);

/// The contract's emission rules over the events of such a run: state events first, one terminal event per operation,
/// rising sequence numbers, and after a request that changes nothing only the terminal event.
void checkEventRules(const ConformanceHooks& hooks);

/// Before, during and after an editor: the five editor operations refused or answered, the default state after
/// reopening, the record of a closed editor's operation still readable.
void checkLifecycle(const ConformanceHooks& hooks);

/// Expand and collapse of each panel in the schema: the state event before the terminal event, `expanded` in the state
/// at that moment, a repeated request without a state event, and `visible` of the panel's children unchanged by both.
/// Fails when the schema holds no panel.
void checkPanel(const ConformanceHooks& hooks);

}  // namespace SeraphisTest
