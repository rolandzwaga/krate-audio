# Krate Presentation API

**Status:** v1 (API 1.0), frozen by Krate Demo Phase 3.

Platform: Windows only (user ruling 2026-12-15).

This is the specification of the Plugin Presentation API, written for a plugin implementer and for the host side. The
C++ contract is `plugins/shared/src/presentation/presentation_contract.h` (namespace `Krate::Plugins::Presentation`);
the JSON wire form is the 15 schema files under `apps/krate-demo/contracts/presentation/`. Requirement numbers
(FR-nnn, DSn, Qn) refer to `specs/krate-demo-phase2/spec.md`, except where a sentence says "Phase 3 FR-nnn" or
"Phase 3 DSn" and in the four sections after "Proved by", where they refer to `specs/krate-demo-phase3/spec.md`;
`P3-NN` is an entry of `specs/krate-demo/probes/results.md`. "add. §N" is the addendum of
`specs/ai_vst_demo_production_system_plan.md`, "plan §N" its main part; roadmap lines are those of
`specs/Krate-demo-roadmap.md`. Phase 3 revised this document with its findings and froze it as contract v1 (roadmap
line 842); "Changes from v0" lists every change. After the freeze a change to the header, the transport header or a
wire schema is a minor-version step (Phase 3 DS11: change, raise `kApiVersion.minor`, regenerate the lock manifest
`apps/krate-demo/contracts/presentation/v1.lock.json` in the same commit). Every rule below is a contract rule; where a
rule can only be proved by a running implementation, the "Proved by" section names the phase that proves it.

## Purpose and the three control domains

VST automation reaches parameters, presets, MIDI and plugin state, but a demonstration also has to drive the plugin's
editor: select tabs and pages, open and close popups and menus, expand and collapse panels, scroll to a control, show
tooltips, highlight controls and regions, query the current presentation state and discover which presentation
operations a plugin supports (add. §1). Driving those through mouse coordinates, image recognition or simulated clicks
would make the system fragile and tie it to each plugin's GUI implementation, so the plugin exposes a dedicated,
versioned Presentation API that it implements and a host controls.

The system has three control domains, kept apart (add. §2; roadmap lines 153-155):

- **audio control** (parameters, MIDI, presets, plugin state) goes through the VST interface;
- **presentation control** (tabs, popups, panels, highlights, UI state) goes through this Presentation API;
- demonstration **orchestration** (the demonstration file's timing, recording, narration and execution) goes through
  the demo host API, which the demonstration file drives. The addendum's MCP row is removed by ruling S1; nothing of
  the orchestration domain is part of this contract.

The VST interface stays responsible for anything that changes the sound or the musical behaviour of the plugin; the
Presentation API controls only how the plugin is displayed (add. §2.2, lines 1225-1241). Where a UI operation has an
associated audio parameter, the parameter interface stays the source of truth for the audio value, and the
Presentation API must not become an alternative parameter automation mechanism (see "Relation to parameters").

The contract is framework-independent: a plugin can use VSTGUI, JUCE, a custom GUI or another framework without
changing the externally visible API (add. §3). It is also transport-independent: how it crosses the VST3 boundary was
Phase 3's decision (add. §9, line 1711; roadmap lines 832-838), recorded in the informative section "VST3 transport";
the header includes no VST3 or VSTGUI header.

## Design principles

The ten principles of add. §16 (`specs/ai_vst_demo_production_system_plan.md:2008-2017`) are binding rules of this
contract; an implementation or a later revision that breaks one is a defect:

1. **Semantic, not positional:** the host controls named UI elements, never screen coordinates. No structure carries
   a coordinate, a size, a pointer or a handle (see "Security and bounds").
2. **Plugin-owned presentation:** the plugin implements and renders its own presentation changes; the host draws
   nothing over the captured screen.
3. **Separate audio and presentation state:** VST parameters remain the source of truth for audio behaviour; the
   Presentation API holds no parameter state and changes no parameter.
4. **Discoverable capabilities:** the host discovers what a plugin supports (`get_presentation_capabilities`,
   `get_presentation_schema`) rather than assuming it.
5. **Versioned contract:** the interface is explicitly versioned and every session starts with a compatibility check
   (`negotiate_presentation_version`).
6. **Asynchronous execution:** UI operations execute on the UI thread and never block audio processing.
7. **Observable state:** the host can query and verify the actual presentation state at any time
   (`get_presentation_state`).
8. **Framework independence:** the contract is independent of the plugin's GUI framework; the header uses the C++20
   standard library only. It is compiled only in a Windows presentation build (`KRATE_PRESENTATION_API` ON, see
   Packaging).
9. **MCP independence:** in the addendum, MCP is a host-facing integration and not part of the plugin interface. Under
   ruling S1 (roadmap lines 188-189) no MCP server is built at all, and what binds is that the plugin contract carries
   no orchestration protocol of any kind: no model, speech or MCP dependency, and no notion of a demonstration file,
   a scene or a timeline.
10. **Reusable beyond video:** the API also serves automated UI testing, documentation capture, plugin exploration and
    other future tooling, and it names no consumer.

The Plugin Presentation API is a first-class part of the demo host architecture, not an optional workaround for a few
awkward GUI controls (add. §16).

## Versioning

The API version is `{major, minor}` (DS3). This contract is version 1.0 (`kApiVersion = {1, 0}`,
`presentation_contract.h:39`), frozen by Phase 3. The v0 proposal (API 0.1) never shipped and has no reader, so its
schemas were replaced, not kept beside v1 (Phase 3 DS10). A major must match exactly; a minor only adds (an optional
field, an element type, an action, a capability, an event, an error code, an operation name).

**Interface identifiers (Phase 3 DS10).** `kPresentationInterfaceName = "krate.presentation"` is the family name: it
names the API across every major and never changes. The 16-byte `kPresentationInterfaceUuid` together with the major
identifies one interface: the UUID is fixed for API major 1, and every incompatible (major) change takes a new UUID,
and with it a new interface identifier. A minor step keeps the UUID. The VST3 IIDs of the transport are derived from
this UUID and from `kPresentationEventReceiverUuid` (see "VST3 transport"), so a VST3 caller of another major finds no
interface at all.

Every plugin session starts with `negotiate_presentation_version` (FR-013). The host offers the range it supports,
`min` and `max`, each `{major, minor}`, ordered by major then minor; the plugin supports one version P and every lower
minor of that major. The plugin answers by these five steps, in order:

1. `min` greater than `max` is `invalid_action_arguments`;
2. if `P.major` is below `min.major` or above `max.major`, the answer is `unsupported_api_version` carrying P;
3. the host's highest minor for `P.major` is `max.minor` when `P.major` equals `max.major`, and unbounded when
   `P.major` is below `max.major`; its lowest minor for `P.major` is `min.minor` when `P.major` equals `min.major`, and
   0 otherwise;
4. the agreed version is `{P.major, min(P.minor, host's highest minor for P.major)}`;
5. if the agreed minor is below the host's lowest minor for `P.major`, the answer is `unsupported_api_version` carrying
   P.

The examples, restated for a 1.0 plugin, and the row Phase 3 FR-071 adds (each is a row of the C++ case
`Presentation_VersionNegotiation`, `plugins/shared/tests/test_presentation_contract.cpp:1063-1067`):

- host `{1,2}`..`{1,5}`, plugin `{1,0}`: `unsupported_api_version` (the plugin's minor is below the host's lowest);
- host `{0,3}`..`{2,2}`, plugin `{1,0}`: agreed `{1,0}` (the plugin's major lies inside the range);
- host `{0,3}`..`{1,2}`, plugin `{1,0}`: agreed `{1,0}` (the plugin's major is the host's highest);
- host `{1,3}`..`{2,2}`, plugin `{1,0}`: `unsupported_api_version` (the plugin's major is the host's lowest, and
  its minor is below `min.minor`);
- host `{0,1}`..`{0,9}`, plugin `{1,0}`: `unsupported_api_version` (a host of major 0 only; Phase 3 FR-071).

After agreement the plugin emits nothing the agreed minor does not define. Every response document of every operation
carries the plugin's `apiVersion` (required on the wire), so a reader checks the version of each response it reads;
the `negotiate_presentation_version` response accepts any major, so that a host can read the `unsupported_api_version`
answer of a plugin of another major, and every other response requires major 1.

Under PD19, requests and events carry no `apiVersion`: their version is the session's agreed version. The host sends
requests only inside a plugin session whose `negotiate_presentation_version` agreed major 1, and the negotiation
request is the one request read before it. The host drops an event that arrives before a successful negotiation, and
validates every later event against the v1 schema. A host that receives `unsupported_api_version` stops using the
presentation API for that plugin and continues with parameters, MIDI and host operations only (see "Errors").

## Identifiers

Every presentation element has a stable semantic identifier that describes the purpose of the element, not its
implementation (add. §3.1). The eight examples of add. §3.1 (`specs/ai_vst_demo_production_system_plan.md:1269-1276`)
are valid identifiers:

- `main.oscillator_tab`
- `main.filter_tab`
- `main.envelopes_tab`
- `oscillator.waveform_popup`
- `oscillator.routing_panel`
- `filter.filter_type_popup`
- `filter.cutoff_control`
- `modulation.matrix_tab`

**Grammar (FR-002).** An element identifier is 1 to 8 segments joined by `.`; a segment matches `[a-z][a-z0-9_]*`, is 1
to 48 characters, contains no `__` and does not end in `_`; the whole identifier is at most 128 characters. A segment's
tokens are its `_`-separated parts. Four machine rules are heuristics against the coordinate-like, index-like and
pointer-like forms the addendum forbids; they catch only what they state, and the review checklist is the real guard
against index-style and position-style names:

1. no segment contains a run of three or more digits (`x120`, `knob_117`); a one- or two-digit index such as `knob_12`
   passes this rule and is caught only by the checklist;
2. no token matches `[xywh][0-9]+` (a coordinate or size token: `x12_y40`, `w80`);
3. no two consecutive tokens are all digits (`at_80_40`, `pos_10_20`);
4. no segment is pointer-like: after an optional leading `x`, six or more characters drawn only from `0-9a-f` with at
   least one digit (`x7ff6a1`).

`osc2` and `env_12_mode` stay valid. The plugin identifier, a tag, a highlight style, an error reason and a
presentation mode are one-segment identifiers of the same grammar; a related-parameter identifier is an element-style
identifier. The C++ predicates are `isValidElementId` and `isValidSegmentId`; the wire patterns are `elementId` and
`segmentId` in `common.schema.json`; both are checked against the one fixture
`apps/krate-demo/contracts/presentation/fixtures/identifiers.json`.

**What an identifier never names (FR-003).** An identifier never names a widget class, a widget path, a memory
address, a screen coordinate, a size, a component index or a temporary implementation detail.

**Stability (FR-003, DS11).** An identifier stays the same across GUI redesigns while the element keeps its meaning.
When an element's meaning changes, it takes a new identifier and the old one disappears from the schema; an
identifier is never kept under a new meaning. A schema carries two numbers, each an integer from 1 to 2^31 − 1:

- `schemaRevision` is published: the plugin author declares it in the plugin's schema, raises it in any build whose
  schema differs from the previous release's (an element added, removed, renamed or changed in meaning; an action,
  relation, metadata field or default changed), never lowers it, and `schemaRevision` is never reset; it does not
  change during a plugin session.
- `schemaGeneration` is the session counter: it is 1 when the plugin instance is created and rises by one on every
  schema change during the session (an element that appears or disappears at run time), and `schema_changed`
  carries it.

Phase 12's cross-run revision comparison relies on these two rules: it stores the published `schemaRevision` in the
project's metadata snapshot and validates a stored demonstration file again when the live plugin's revision differs
(roadmap lines 1418-1420), and because a meaning change always takes a new identifier, an old file that names the old
identifier then fails validation with `unknown_element` instead of replaying against an element that now means
something else.

## Element types

There are exactly eight element types, in add. §3.2 order: `tab` (a selectable tab or page), `popup` (a popup menu,
selector or dropdown), `panel` (an expandable or collapsible panel), `section` (a logical section of the UI), `control`
(a visible control associated with a plugin parameter), `tooltip` (contextual explanatory UI), `scroll_container` (a
scrollable UI region) and `region` (a semantic visual region that can be highlighted). Later contract versions may add
types (a minor change).

Elements may have a parent. The schema exposes the parent relation and no other part of the GUI component tree
(add. §3.2). A tooltip is a separate element: an element of type `tooltip` whose `parent` is the element it explains
(`parent` is required for this type), identified `<parent id>.tooltip` by convention. No other type advertises
`show_tooltip` or `hide_tooltip`, and the plugin exposes only the tooltips it chooses.

There are exactly ten actions, in add. §4.3 order: `select`, `open`, `close`, `expand`, `collapse`, `highlight`,
`clear_highlight`, `show_tooltip`, `hide_tooltip`, `scroll_to`. The actions a type may advertise are fixed by the
contract (DS8); an element advertises a subset of its type's row:

| Type | Allowed actions |
|---|---|
| `tab` | `select`, `highlight`, `clear_highlight`, `scroll_to` |
| `popup` | `open`, `close`, `highlight`, `clear_highlight`, `scroll_to` |
| `panel` | `open`, `close`, `expand`, `collapse`, `highlight`, `clear_highlight`, `scroll_to` |
| `section` | `expand`, `collapse`, `highlight`, `clear_highlight`, `scroll_to` |
| `control` | `highlight`, `clear_highlight`, `scroll_to` |
| `tooltip` | `show_tooltip`, `hide_tooltip` |
| `scroll_container` | `highlight`, `clear_highlight`, `scroll_to` |
| `region` | `highlight`, `clear_highlight`, `scroll_to` |

`scroll_to` on an element scrolls its nearest `scroll_container` ancestor so that the element is in view.

A panel has one expansion state (Q2): on a `panel`, `open` is a synonym of `expand` and `close` a synonym of
`collapse`, kept so that the addendum's vocabulary still works; a panel's state carries only `expanded`, and the state
property `open` applies to popups only. A panel's `open` and `close` need the capability `panel_expansion`, and a
panel's `open` never counts as a popup.

## Element metadata

An element definition (`element.schema.json`, C++ `ElementDefinition`) carries (add. §3.3, FR-007):

- `id` (required): the element identifier;
- `type` (required): one of the eight types;
- `label` (required): the human-readable name, 1 to 64 characters;
- `description` (optional): at most 512 characters;
- `parent` (optional, required for a `tooltip`): the identifier of another element of the same schema; a parent chain
  has no cycle and ends at an element with no parent;
- `actions` (required, unique, may be empty): the actions this element supports, a subset of its type's row;
- `relatedParameters` (optional, at most 16): semantic parameter identifiers;
- `tags` (optional, at most 16): one-segment identifiers;
- `default` (optional): `selected` for a tab, `expanded` for a panel or a section; it is the state
  `reset_presentation_state` returns the element to.

An element entry never carries `state` (Q4): the schema is a static declaration, and an element's current state comes
only through `get_presentation_state`. The schema is static and editor-independent: `get_presentation_schema` is
answered with or without an editor from the plugin's declared element list, and two calls that return equal
`schemaRevision` and `schemaGeneration` return equal documents.

**Tab groups.** A tab group is the set of `tab` elements that share one `parent`, or the set of `tab` elements that
have no parent. Exactly one tab per tab group is selected at any time, and each tab group has exactly one tab with
`default.selected = true`. The top-level group is the group of tabs that have no parent; a schema whose tabs all have
a parent has no top-level group, and its state carries no `selectedTab`. Every group's selection is in
`elements[id].selected` of the state; `selectedTab` names only the top-level group's selection.

**Related parameters (FR-008).** `relatedParameters` is informational: it names semantic parameter identifiers (the
ones the catalog uses), never a VST parameter ID, an index or a tag. No operation reads or writes a parameter value; a
value is always read and changed through the VST parameter interface, and the GUI follows normal parameter automation.

**Capabilities (FR-009).** There are exactly ten, in add. §4.5 order: `tab_selection`, `popup_control`,
`panel_expansion`, `highlighting`, `tooltip_control`, `scroll_to_element`, `state_inspection`, `state_restoration`,
`async_completion`, `event_notifications`. Capabilities are declared explicitly and never inferred from which elements
exist. An element may advertise an action only if the plugin declares its capability: `select` needs `tab_selection`;
`open` / `close` on a popup need `popup_control`; `expand` / `collapse`, and `open` / `close` on a panel, need
`panel_expansion`; `highlight` / `clear_highlight` need `highlighting`; `show_tooltip` / `hide_tooltip` need
`tooltip_control`; `scroll_to` needs `scroll_to_element`. The capabilities response also says which operations are
editor-independent: exactly six of the eleven (see "Operations").

## Operations

The operation set is eleven named, fixed operations (FR-019): the five of add. §4 and `negotiate_presentation_version`,
`get_operation_status`, `cancel_operation`, `clear_all_highlights`, `reset_presentation_state` and
`get_lifecycle_status`. The C++ provider has no generic dispatch by method name: `IPresentationProvider` has one typed
method per operation. The VST3 transport dispatches by operation name over this closed set of eleven (see VST3
transport). Six are queries and five are mutating; six work without an editor:

| Operation | Editor-independent | Kind |
|---|---|---|
| `negotiate_presentation_version` | yes | query |
| `get_presentation_capabilities` | yes | query |
| `get_lifecycle_status` | yes | query |
| `get_presentation_schema` | yes | query |
| `get_presentation_state` | no | query |
| `get_operation_status` | yes | query |
| `cancel_operation` | yes | mutating |
| `perform_presentation_action` | no | mutating |
| `set_presentation_state` | no | mutating |
| `clear_all_highlights` | no | mutating |
| `reset_presentation_state` | no | mutating |

An operation that is not editor-independent fails with `editor_unavailable` when no editor exists.

**Replies (DS9, FR-093).** Every interface call returns at once and never waits for GUI work.

- A query is answered at once, on any non-audio thread, from the plugin's latest published snapshot: an immutable copy
  of the capabilities, lifecycle status, schema, presentation state and operation records that the UI thread publishes
  after every change it applies. A query never returns accepted, never carries an operation identifier, is never
  deferred and never reads its result from an operation record; its response is the result or an error.
- The UI thread publishes the snapshot after every change it applies and before it reports the operation that caused
  the change `completed`, so a query issued after a `completed` status or event reports the applied state. Publication
  is a swap under a lock that the audio thread never takes and that is held for the swap only, never during GUI work.
- Every mutating request returns at once with an operation identifier and an initial status (`accepted` or `pending`;
  `completed` or `failed` when it was made on the UI thread and finished or rejected at once) and is applied on the UI
  thread.

**The operations.**

- `get_presentation_capabilities` (FR-010) returns the API version, the plugin identifier, the declared capabilities,
  the highlight styles, the maximum number of simultaneous highlights (1 when several are not supported) and the
  editor-independent operations.
- `get_presentation_schema` (FR-011) returns the API version, the plugin identifier, `schemaRevision`,
  `schemaGeneration`, the element definitions, the supported action types (the union over the elements), the
  capabilities and the highlight styles. The host may cache it for the plugin session, keyed by the two numbers.
- `get_presentation_state` (FR-012) with no element list returns the complete state; with a list (at most 4096
  identifiers) the state of those elements only, and an unknown identifier in the list is `unknown_element`. The
  response carries `apiVersion`, `schemaRevision`, `schemaGeneration` and the state payload: `elements` (required, a
  map from identifier to element state), `selectedTab` (the top-level group's selected tab, absent when there is no
  top-level group) and `presentationMode` (optional, one segment). It reports what the views show, never what was last
  requested.
- `negotiate_presentation_version` (FR-013): see "Versioning".
- `perform_presentation_action` (FR-014) performs one action on one element, with optional `arguments`, the optional
  guards `schemaRevision` and `schemaGeneration`, and an optional `timeoutMs`; it returns an operation identifier and
  an initial status. Only `highlight` takes arguments in v1: an optional `style` (a declared highlight style, default
  `demo_focus`) and an optional `durationMs`. An unknown argument key, or arguments on any other action, is
  `invalid_action_arguments`. `show_tooltip` shows the plugin's own tooltip content; host-supplied text is not part of
  v1.
- `set_presentation_state` (FR-015) takes 1 to 64 changes `{elementId, property, value}` with boolean values, plus the
  same optional guards and `timeoutMs`. Properties and the types they apply to: `selected` (tab; only `true`, since a
  tab is deselected by selecting another), `open` (popup only), `expanded` (panel, section), `highlighted` (any type
  whose row allows `highlight`; `true` uses the default style persistently), `tooltipVisible` (tooltip). A property that
  does not apply to the element's type is `invalid_action_arguments`. No property names a parameter, and the
  operation cannot carry a parameter value.
- `get_operation_status` (FR-016) returns an operation's record from the published snapshot: `operationId`,
  `operation` (which of the four mutating kinds created it: `perform_presentation_action`, `set_presentation_state`,
  `clear_all_highlights`, `reset_presentation_state`), `status`, and where applicable the action, the element, the
  per-change results and, for `failed` or `cancelled`, the error.
- `cancel_operation` (FR-017): see "Operations and statuses".
- `clear_all_highlights` (FR-018) removes every highlight; it completes only when none is drawn. It is a named
  operation, not one of the ten actions, and needs no element.
- `reset_presentation_state` (DS5): see below.
- `get_lifecycle_status` (FR-043): see "Lifecycle, capture and restoration".

**Atomicity of `set_presentation_state` (DS4).** Validation is all-or-nothing and execution is not atomic: if any
change is invalid, none is applied and the operation ends `failed`, each invalid change reported `failed` with its
error and each valid change reported `not_applied`; if all are valid, the changes are applied in request order, a
change that fails during execution does not undo the ones before it, and the response reports one result per change.
Each per-change result (`changeResult`, C++ `ChangeResult`) is `{elementId, property, outcome, error?}`, where `outcome`
is exactly one of `applied`, `not_applied` and `failed`, and `error` is present exactly when `outcome` is `failed`. The
results are in the response when the request ends at once, and always in the operation record once the operation is
terminal, one result per change in request order.

**Ruling R-1 (results at the change-count bound).** In a `set_presentation_state` response, `results` is absent
exactly when the change count is outside 1 to 64 (0 changes, or more than 64): the error (`invalid_action_arguments`,
field `changes`) is the whole answer, and a truncated list is never sent. Every other end at once carries exactly one
result per change: each invalid change `failed` with its error and every other change `not_applied`, and a
request-level failure such as `editor_unavailable` or a guard mismatch marks every change `not_applied`.

**The reset (DS5).** `reset_presentation_state` clears every highlight, hides every tooltip, closes every popup,
selects each tab group's declared default tab, sets each panel and section to its declared default expansion (a panel:
`expanded` only) and scrolls each scroll container to its start; it applies to every element, visible or not, emits
the state events of each change it makes, and completes only after all of it is applied.

## State and state authority

Per element, the state (`common#/$defs/elementState`, C++ `ElementState`) holds the properties that apply to its
type (FR-020): `selected` (tab), `open` (popup only), `expanded` (panel, section), `visible` (any), `available` (any),
`highlighted` (absent, or `{style, persistent}`), `tooltipVisible` (tooltip) and `scrollFraction` (scroll container,
read-only, `{vertical, horizontal}` each in [0, 1] of its scroll range, where supported).

The plugin is authoritative for its actual presentation state (add. §5). The host may request changes but must not
assume a requested change happened until a completion event or a state query confirms it. For example, requesting
that a popup open does not guarantee that it is open: the editor may not exist, the element may not be available in
the current mode, or the request may fail (add. §5, line 1508).

**Wire and conformance split.** On the wire every element-state property is optional, because the addendum's §4.2
example, which validates verbatim, reports only `open` and `expanded`; the schema checks each present property's type
and range. That a complete state response lists every element, each with `visible`, `available` and every property its
type carries, is a conformance rule that no wire schema can check; it is proved later (see "Proved by").

**Visibility and availability (Q1, FR-037).** An element is `visible` when it has no parent, or when its parent is
visible and, if the parent is a `tab`, that tab is selected; an element under an unselected tab is not visible.
`available` equals `visible`, except for `select` on a tab: a tab is available for `select` when its group's parent is
visible (a tab of the top-level group: whenever the editor exists), so a host can select a tab of a nested group while
the page that shows it is hidden. Every action (`close`, `clear_highlight` and `hide_tooltip` included) and every
`set_presentation_state` change on an element that is not available fails at once with `element_unavailable`, even
when it would be a no-op; the plugin never navigates for the host, which selects the tab explicitly. When a tab switch
hides a subtree, whether the host or the user made it, the plugin closes every popup, hides every tooltip and clears
every highlight in that subtree, and each is an applied state change reported as such, as are the `visible` and
`available` flips of the hidden and the shown elements; `selected` and `expanded` of hidden elements are kept. A hidden
element never reports `open`, `tooltipVisible` or `highlighted` as set.

**One popup, one tooltip (Q6, FR-038).** Per editor, at most one popup is open and at most one tooltip is visible.
Opening a popup (by the action, a `set_presentation_state` change or the user) while another is open first closes the
other, and showing a tooltip while another is visible first hides the other; each close or hide is its own applied
state change, delivered before the new one's, and the operation completes when the new popup or tooltip is shown. A
second `open` or `show_tooltip` never fails for that reason.

**No-op success (Q8, FR-039).** A request for the state an element is already in (`select` on the selected tab, `open`
on an open popup, `expand` on an expanded panel, `clear_highlight` on an element that is not highlighted,
`hide_tooltip` on a hidden tooltip, `scroll_to` on an element already in view, `highlight` with the style and
persistence it already has, a `set_presentation_state` change to the value an element already has) is a no-op success:
it completes with each change `applied`, makes no state change, emits no state event, and still emits its terminal
event. It is never an error. Availability comes first: a no-op on an unavailable element is `element_unavailable`. A
`highlight` request that carries `durationMs` restarts the expiry even when the state is unchanged.

## Events

There are exactly six events, in add. §5.1 order: `presentation_state_changed`, `selected_tab_changed`,
`element_visibility_changed`, `action_completed`, `action_failed`, `schema_changed`. An event (`event.schema.json`, C++
`PresentationEvent`) carries `type`, a `sequence` number that rises by one per event of the plugin session, and where
applicable `elementId`, `state` (the resulting element state), `operationId`, `status`, `error`, `schemaRevision` and
`schemaGeneration`. Required per type: `presentation_state_changed`, `selected_tab_changed` and
`element_visibility_changed` require `elementId` and `state`; `action_completed` requires `operationId` and `status`
(`completed`); `action_failed` requires `operationId`, `status` (`failed` or `cancelled`) and `error`;
`schema_changed` requires `schemaRevision` and `schemaGeneration`.

Events are delivered to the one registered sink (`setPresentationEventSink`, `IPresentationEventSink::onPresentationEvent`)
on the plugin's UI thread. Events are never the only way to learn state: every state an event reports can be queried.

**Emission rules (Q3, FR-028).**

1. Every applied element-state change emits `presentation_state_changed` with `elementId` and the resulting `state`,
   for every property including `visible` and `available`.
2. A tab selection in any tab group, nested groups included, also emits `selected_tab_changed`, and a flip of
   `visible` or `available` also emits `element_visibility_changed`, each with `elementId` and `state`.
3. Changes from every cause emit: a host operation, the user's own input in the editor, a `durationMs` expiry and the
   consequences of a tab switch. A state event caused by an operation carries its `operationId`; one with no operation
   carries none.
4. All state events of an operation come before its terminal event.
5. Every operation that reaches a terminal status emits exactly one terminal event: `completed` as `action_completed`;
   `failed` or `cancelled` as `action_failed` with its error (`operation_cancelled` for a cancelled one). This includes
   an operation that ends in its own response (an initial status of `completed` or `failed`). The only exception is the
   editor-closed cancellation (see "Lifecycle, capture and restoration"), and the shutdown resolution that follows it.
6. A no-op emits no state event and still emits its terminal event.
7. Queries emit nothing; `cancel_operation` creates no operation of its own and emits nothing itself, and the
   operation it cancels emits its terminal event as rule 5 says.

**Events and the version (PD19).** An event carries no `apiVersion`; its version is the session's. The plugin emits
events only inside a session whose negotiation agreed major 1, and the host drops an event that arrives before a
successful negotiation. Over VST3 the event path's version check is the receiver interface's IID (see "VST3
transport").

## Operations and statuses

There are exactly five operation statuses (add. §5.2): `accepted`, `pending`, `completed`, `failed`, `cancelled`. The
transitions are:

- `accepted` → `pending`;
- `accepted` → `completed`, `failed` or `cancelled`;
- `pending` → `completed`, `failed` or `cancelled`.

`completed`, `failed` and `cancelled` are terminal; no other transition exists and a status never goes back. The
initial status of a mutating request is one of `accepted`, `pending`, `completed` and `failed` (C++
`isValidStatusTransition`, `isValidInitialStatus`).

**Completion is truthful (FR-031).** `completed` means the requested state is applied in the views, so that a
`get_presentation_state` issued after the completion reports it. An asynchronous transition (an animated panel, a popup
whose menu is shown later) reports `pending` until it has finished.

**Operation identifiers (FR-032).** An operation identifier is an unsigned 64-bit integer of at least 1, strictly
increasing over the whole plugin instance, not per editor, and never reused; it carries no pointer or address. An
identifier from a closed editor's session can therefore never name an operation of the next one.

**Timeouts (FR-033).** A request may carry `timeoutMs` (1 to 60000); an operation not completed by then ends `failed`
with `operation_timeout`. Without `timeoutMs` the plugin applies no timeout; the host owns its own waiting.

**Capacity (FR-034).** At most 256 operations are non-terminal at once; a request beyond that fails at once with
`action_execution_failed` and the reason `too_many_pending_operations`.

**Records (FR-016).** The plugin keeps the records of the last 256 terminal operations; `get_operation_status` for an
identifier it never issued or no longer keeps is `invalid_action_arguments`.

**Cancellation (FR-017).** `cancel_operation` is a mutating request that returns at once with the operation's
identifier, the status the operation has after the request, and `alreadyTerminal`. It ends a non-terminal operation
`cancelled` when the operation has not started applying, or reports that it had already reached a terminal status
(`alreadyTerminal: true`, and which). A plugin that cannot stop an operation already applying lets it finish, returns
its current non-terminal status, and the operation reaches a terminal status that a later `get_operation_status`
reports.

## Threads

Every operation that mutates the GUI executes on the plugin's UI thread; no operation requires GUI work on the audio
thread; no operation may be called from the audio thread; a call from the host's UI thread or any other non-audio
thread is safe; and no call blocks, waits for or shares a lock with audio processing (add. §5.3, FR-040). The snapshot
lock of "Operations" is never taken by the audio thread and is held only for the swap. Each method of
`IPresentationProvider` states in its header comment the thread it may be called on; `onPresentationEvent` is called on
the plugin's UI thread only.

A host calls the VST3 edit controller on the UI thread: `IEditController`
(`extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h:468`) notes each method `[UI-thread & Connected]` (for
example `createView`, `ivsteditcontroller.h:537`) or `[UI-thread & Initialized]` (`setComponentHandler`, `:530`);
`IPlugView` (`extern/vst3sdk/pluginterfaces/gui/iplugview.h`) carries no threading note. The Phase 1 host made every
controller call on the UI thread (P1-03, `specs/krate-demo/probes/results.md:73`: "6 controller calls, 0 off the ui
thread"). The VST3 transport is a documented extension of that rule (Phase 3 DS12): `IPresentationTransport` sits on
the edit controller and may be called from any non-audio thread, and the reply rules of DS9 ("Operations") are what
make such a call safe: the call touches no view, answers a query from the published snapshot and queues a mutation for
the UI thread (see "VST3 transport").

No contract operation is reachable from `process()`, `processParameterChanges()` or `processEvents()` of any plugin,
and no type of the contract is part of component state or a parameter (FR-041).

**What Phase 3 measured (FR-042, Phase 3 FR-069; roadmap lines 851-860).** On the fixture plugin and the chosen
transport, DS9 is kept as v0 stated it: no measurement below gives a reason to revise it.

- **GUI mutations on the UI thread** (`P3-04`): every DS7 line of the Phase 3 gate (`records/P3-04/ds7.jsonl`, under
  `specs/krate-demo/probes/`) has `violationDelta` 0, including the cases whose requests entered on another thread;
  the one violation is the one `KrateDemoFixture_UiThreadCheckDetectsViolation` seeds, and the check caught it.
- **Events on the UI thread** (`P3-02`): across seven operations covering completion, cancellation, timeout and reset,
  all 29 events reached the host's receiver on thread `ui`, and none before the UI-thread drain.
- **Replies first, completion after the views** (`P3-05`, `P3-01` check 5): a delayed operation reports `accepted`
  or `pending` first and `completed` only after the view changed; the failure, timeout and cancellation paths each end
  in one terminal status with one terminal event. With the UI thread held, a `select` sent from a request thread was
  answered `accepted` and `get_presentation_state` was answered from the snapshot.
- **The real timer** (`P3-10`): with no drain seam, the editor's own VSTGUI timer completed a delayed operation in 58 ms,
  draining on the UI thread, and ended an expired one with `operation_timeout`.
- **No presentation lock on the audio thread** (Phase 3 FR-054): `KrateDemoFixture_AudioThreadTakesNoPresentationLock`
  runs the fixture's process loop on its own thread while a non-UI thread issues 1,000 `select` operations (at most 64
  in flight) and the UI thread drains them. It requires zero acquisitions of the snapshot lock and of the dispatcher
  lock by the audio thread, at least 1,000 of each by the other threads, 1,000 operations completed and 0 rejected,
  failed or `too_many_pending_operations` (`apps/krate-demo/fixture-plugin/tests/fixture_threads_test.cpp:600-609`). It
  passed in the Phase 3 gate (`records/P3-04/ds7.jsonl:43`). Its negative control,
  `KrateDemoFixture_LockSeamDetectsAudioThreadAcquisition`, takes each lock once from inside the audio loop and the
  seam reports it, so the zero is not vacuous; `apps/krate-demo/fixture-plugin/tests/fixture-isolation.test.mjs` finds
  no presentation header and no `<mutex>` or `<shared_mutex>` in any fixture processor source.

**The audio bar** (`P3-06`, Phase 3 DS9, FR-055): `KrateDemoFixture_PresentationDoesNotDelayProcess` gates the
measured `process()` p99.9, while 1,000 operations are issued, at 1.5 times the largest of three baseline p99.9 values
(N = 20,000 paced 128-sample calls at 48 kHz, K = 64 in flight). Lane T timed it alone on an idle machine: the baseline
p99.9 values were 4.7, 3.9 and 4.4 µs, so the bar was 7.05 µs; with presentation running the p99.9 was 3.4 µs (p50
0.3 µs, p99 2.0 µs), no call took longer than the slowest baseline call, and 1,000 operations completed with 0 rejected
and 0 failed. Presentation work does not delay `process()`, so the result gives no reason to revise DS9.

**The transport off the host's UI thread** (`P3-11`, Phase 3 DS12): headless, SC-019's run of record held the host's
UI thread for 3 s and the six editor-independent operations, called from the spike's RPC thread, answered within
1 ms, schema-valid, before the UI thread was free; the spike stopped cleanly while calls were in flight. In a real
window (lane W), on the probe and the standard fixture bundles, every transport call was entered on the RPC thread and
every event was delivered on the plugin's UI thread, with no crash, no deadlock and no wait on the host's UI thread.
GUI mutations on the UI thread are proved in process by the DS7 lines above (`P3-04`).

DS9 of v0 is therefore kept unchanged in v1 (Phase 3 FR-069): no measurement of `P3-02`, `P3-04`, `P3-05`, `P3-06`,
`P3-10` or `P3-11` gives a reason to revise it.

## Highlighting

The plugin knows the position and appearance of its own controls, so it renders highlights itself in its own visual
language; the host draws nothing over the captured screen (add. §6). The addendum's reasons: correct positioning
regardless of window size; correct positioning under display scaling; consistency across operating systems;
compatibility with GUI redesigns; consistent styling with the plugin's existing visual language; and no dependency on
screen coordinates (`specs/ai_vst_demo_production_system_plan.md:1584-1589`).

The rules (FR-035):

- Highlight styles are named, each a one-segment identifier; a plugin that declares `highlighting` declares at least
  `demo_focus`, and `highlight` without a `style` uses `demo_focus`.
- `durationMs` (1 to 600000) is optional: absent, the highlight is persistent; present, the highlight is removed
  automatically after that time, and the removal is an applied state change with its event.
- `clear_highlight` removes one element's highlight; `clear_all_highlights` removes all of them and completes only
  when none is drawn, so that no temporary visual state leaks into the next scene.
- Several highlights may be shown at once, up to the maximum the plugin declares (1 to 32; 1 when several are not
  supported); a highlight beyond it fails with `action_execution_failed` and the reason `too_many_highlights`.
- Highlighting an element again replaces its style and duration; highlighting it again with the style and persistence
  it already has is a no-op success.
- A highlight is cleared when a tab switch hides its element.
- Highlighting is presentation only and changes no audio behaviour.

## Relation to parameters

Presentation elements may be associated with parameters, through the informational `relatedParameters`, so that the
author of a demonstration knows which visible control corresponds to which audio parameter (add. §7). The actual
parameter value is always read and changed through the VST parameter interface, and the plugin's GUI updates normally
when a parameter changes through automation.

The rules (FR-036): the Presentation API is not a second automation mechanism; it holds no second parameter state; it
bypasses no parameter-change handling; and no presentation request modifies unrelated plugin state (add. §12, line
1842). Selecting a page is not a parameter unless the page genuinely is one (plan §8,
`specs/ai_vst_demo_production_system_plan.md:514`).

**Parameter-backed switches (PD20).** A page, tab or mode switch whose selection is a plugin parameter (example:
Iterum's `Mode`, `kModeId`, `plugins/iterum/src/plugin_ids.h:57`, `plugins/iterum/resources/editor.uidesc:704-706`) is
never a `tab` element and never takes `select` or a `set_presentation_state` change. It changes only through the host
parameter and may be declared only as a `control` with `relatedParameters` and `highlight` / `clear_highlight`. In
Iterum, `kModeId = 2` "selects active delay mode", and the `IconSegmentButton` with `control-tag="Mode"` drives the
`UIViewSwitchContainer` of the ten mode panels; declaring that strip as ten `tab` elements would make a presentation
request change an audio parameter, a second parameter path.

The addendum's six-step example combines both interfaces in one demonstration step (add. §7, lines 1637-1642):

1. select the filter tab (Presentation API);
2. highlight the cutoff control (Presentation API);
3. explain the cutoff parameter in narration (the demonstration file);
4. change the cutoff through VST automation (the parameter interface);
5. play a MIDI note or sequence (the host);
6. clear the highlight (Presentation API).

## Lifecycle, capture and restoration

**Lifecycle status (FR-043).** `get_lifecycle_status` reports whether an editor exists, whether it is visible, whether
presentation operations are available now, and the number of non-terminal operations; element availability is in the
state (`available`). The six editor-independent operations are `negotiate_presentation_version`,
`get_presentation_capabilities`, `get_lifecycle_status`, `get_presentation_schema`, `get_operation_status` and
`cancel_operation`; the other five fail without an editor with `editor_unavailable`.

**Editor destruction (FR-044).** When the editor is destroyed, every non-terminal operation ends `cancelled` with the
error `operation_cancelled` and the reason `editor_closed`; no `action_failed` event is sent for it (the one exception
to the terminal-event rule, since the editor's sink may be gone), and the record is kept for `get_operation_status`.
Presentation state never survives editor destruction in v1: a new editor always starts in the default state that
`reset_presentation_state` produces, whatever capabilities the plugin declares.

**Plugin shutdown (FR-045).** Every non-terminal operation is resolved as on editor destruction before the provider is
destroyed, and the sink is never called after `setPresentationEventSink(nullptr)` returns.

**Initial state (FR-046, add. §8.1).** The eight steps a host takes before recording, and the operations that serve
each (the host-side procedure itself is Phase 12's, roadmap lines 1425-1429):

| Step | Operation |
|---|---|
| Open the plugin editor | the host (no presentation operation) |
| Discover the presentation schema | `get_presentation_schema` |
| Query the current state | `get_presentation_state` |
| Clear temporary highlights | `clear_all_highlights` |
| Close transient popups | `reset_presentation_state`, or `set_presentation_state` |
| Select the required initial page | `reset_presentation_state`, or `set_presentation_state` |
| Expand or collapse relevant panels | `reset_presentation_state`, or `set_presentation_state` |
| Verify the resulting state | `get_presentation_state` |

**Capture and restore (FR-049, add. §8.2).** Capture is `get_presentation_state` with no element list, and restore is a
sequence of `set_presentation_state` requests (each at most 64 changes) whose changes are the captured values of the
restorable properties `selected` (each tab captured as selected) and `expanded` (each panel and section), ordered so
that the tabs that make an element visible are selected before the change on it and ending with the captured
selections. An element captured as not visible is reached by selecting its ancestor tabs, never skipped; a change to a
value already held is a no-op success. The transient properties `open`, `highlighted` and `tooltipVisible` are never
restored (a restore leaves popups closed, highlights cleared and tooltips hidden), and the read-only `scrollFraction`
cannot be set.

The capability `state_restoration` has exactly one meaning: for every state the plugin can reach, a restore built from
a capture, applied to the same schema (same `schemaRevision` and `schemaGeneration`) in the same or a later editor of
the same plugin instance, completes and leaves a `get_presentation_state` whose `selected` and `expanded` values equal
the captured ones. A plugin that does not declare it may still answer these operations, but the host must not rely on
the round trip. A new editor always starts in the default state, and v1 defines no second capability for plugin-side
survival of presentation state across editor destruction (OQ5): `selected` and `expanded` return only through the
host-driven round trip.

## Errors

There are exactly ten error codes (add. §11): `unsupported_api_version`, `unknown_element`, `unsupported_action`,
`invalid_action_arguments`, `editor_unavailable`, `element_unavailable`, `action_execution_failed`,
`operation_timeout`, `operation_cancelled`, `schema_revision_mismatch`. An error (`common#/$defs/error`, C++
`PresentationError`) carries `code`, `message` (at most 512 characters, no pointer or address), and where applicable
`elementId`, `action`, `property`, `operationId`, `reason` (one identifier segment, for example `editor_closed` or
`too_many_highlights`), `expectedSchemaRevision` and `actualSchemaRevision`, `expectedSchemaGeneration` and
`actualSchemaGeneration`.

Each code has a default disposition, so that the host can decide whether to retry, skip, revise or abort (FR-048);
under ruling S1, "revise" means: report it so that the demonstration file's author can revise the file. The host must
not silently ignore a failure.

| Code | Disposition |
|---|---|
| `unsupported_api_version` | abort presentation use; continue with parameters, MIDI and host operations only (plan §8, line 516) |
| `unknown_element` | revise |
| `unsupported_action` | revise |
| `invalid_action_arguments` | revise |
| `editor_unavailable` | retry after the host opens the editor |
| `element_unavailable` | retry after making it available (select its tab), else revise |
| `action_execution_failed` | retry once, then abort the scene |
| `operation_timeout` | retry once, then abort the scene |
| `operation_cancelled` | none (the host cancelled it or the editor closed) |
| `schema_revision_mismatch` | fetch the schema again, validate again, then retry |

A request carrying `schemaRevision` or `schemaGeneration` that differs from the current value fails with
`schema_revision_mismatch` and the expected and actual value of each guard that differs.

**Re-entry from the event sink (Phase 3 FR-089): reason `reentrant_call`.** The sink must not call back into a mutating
operation (`presentation_contract.h:443`). While an event is being delivered on the UI thread, a mutating operation
(`perform_presentation_action`, `set_presentation_state`, `cancel_operation`, `clear_all_highlights`,
`reset_presentation_state`) called on that thread, from inside `onPresentationEvent`, is not passed to the provider: it
is answered with the error `action_execution_failed`, reason `reentrant_call`, and the presentation state is unchanged.
It is a contract-level failure, so over VST3 it is an error document with `kResultOk`, never a transport `tresult`.
The rule is applied after check step 1 (a request that fails to decode gets its step-1 error) and before any provider
check, and no lock is held while the sink runs, so the rejected call cannot deadlock. A query from inside the sink is
answered normally from the snapshot, and a call on any other thread is unaffected (case
`KrateDemoFixture_SinkReentryRejected`).

**Error precedence (Q5, FR-029).** A request that breaks several rules is answered with exactly one error, that of the
lowest-numbered of these eight steps that fails; the wire error shape is unchanged (one `error`, never a list):

| Step | Check | Code |
|---|---|---|
| 1 | shape and bounds: the bounds of "Security and bounds", malformed identifiers, unknown argument keys | `invalid_action_arguments` |
| 2 | an editor exists (skipped by the six editor-independent operations) | `editor_unavailable` |
| 3 | the `schemaRevision` / `schemaGeneration` guards match | `schema_revision_mismatch` |
| 4 | the element identifier is in the schema | `unknown_element` |
| 5 | the element advertises the action | `unsupported_action` |
| 6 | argument values are valid against the schema (an undeclared highlight style, a property that does not apply to the element's type) | `invalid_action_arguments` |
| 7 | the element is available | `element_unavailable` |
| 8 | capacity (`too_many_pending_operations`, `too_many_highlights`) | `action_execution_failed` |

`operation_timeout` and `operation_cancelled` are outcomes of an operation, not request checks, and
`unsupported_api_version` belongs to negotiation. For `set_presentation_state` the order applies to the request and
to each change: steps 1 to 6 of every change, with the request's guards and capacity, are made before any change
applies (DS4); step 7 and a change's own capacity check are made when that change's turn comes, against the state the
earlier changes left, so one request can select a tab and then act on what the tab shows. In the header, the C++
validators implement step 1 and report `invalid_action_arguments` with a static field name, and `CheckStep` with
`firstFailedCheckStep` fixes the order of the eight steps.

## Security and bounds

The Presentation API is local, controlled communication between a host and a plugin, and an implementation still
validates everything it receives (add. §12). Every incoming identifier, argument and collection is checked against
these bounds first, as step 1 of the error precedence; a violation is `invalid_action_arguments` (or `unknown_element`
where the identifier is well-formed but not in the schema). The header holds them as constants in
`PresentationLimits`:

| Bound | Value | Checked by (C++ helper) |
|---|---|---|
| Identifier length (element, related parameter) | 128 characters, 8 segments, 48 per segment | `isValidElementId` |
| Plugin identifier, tag, highlight style, reason, presentation mode | one segment, 48 characters | `isValidSegmentId` |
| `label` | 1 to 64 characters | `validateElementDefinition` |
| `description` | 512 characters | `validateElementDefinition` |
| Error `message` | 512 characters | `validatePresentationError` |
| Elements in a schema | 4096 | `validateSchemaDocument` |
| Related parameters per element | 16 | `validateElementDefinition` |
| Tags per element | 16 | `validateElementDefinition` |
| Highlight styles | 16 | `validateCapabilities` |
| Simultaneous highlights (the maximum a plugin may declare) | 1 to 32 | `validateCapabilities` |
| Elements in a state query subset | 4096 | `validateStateQuery` |
| Changes in one `set_presentation_state` | 1 to 64 | `validateStateChangeRequest` |
| Non-terminal operations | 256 | the plugin's operation tracker (see "Proved by") |
| Kept terminal operation records | 256 | the plugin's operation tracker (see "Proved by") |
| `durationMs` | 1 to 600000 | `validateHighlightArguments` |
| `timeoutMs` | 1 to 60000 | `validateActionRequest`, `validateStateChangeRequest`, `validateOperationOptions` |
| `schemaRevision`, `schemaGeneration` | 1 to 2^31 − 1 | `validateSchemaDocument`, `validateActionRequest`, `validateStateChangeRequest` |
| Request document over the VST3 transport (`kMaxRequestBytes`) | 1048576 bytes | the plugin-side adapter, before the decode (see "VST3 transport") |

Lengths of `label`, `description` and `message` are counted in Unicode code points. The helpers allocate nothing on
any input.

**A closed operation set (FR-051).** The operation set is closed: only the eleven named operations exist, there is no
arbitrary code execution, the C++ provider offers no method invocation by name (one typed method per operation), the
VST3 transport's operation name selects one of the eleven by exact comparison and nothing else (see "VST3
transport"), and no request names a function, a class, a view, a tag number or a file.

**Nothing internal is exposed (FR-052).** No structure exposes an internal pointer, an address, a handle, a view tag,
a widget class name or a screen coordinate. No field of the header or of the wire schemas is named `x`, `y`, `width`,
`height`, `left`, `top`, `right`, `bottom`, `rect`, `bounds`, `origin`, `size`, `position`, `point`, `coordinates`,
`pixels` or `handle`. `scrollFraction` is a fraction of a scroll range, read-only, and cannot be set.

**Security rules of the lifecycle and the threads (FR-053).** Editor destruction and plugin shutdown are handled
safely as "Lifecycle, capture and restoration" states (every non-terminal operation resolved, the sink never called
after it is unregistered), a request never blocks the audio thread ("Threads"), and no presentation request modifies
unrelated plugin state ("Relation to parameters").

## Wire form

The wire form is JSON Schema draft 2020-12, 15 files under `apps/krate-demo/contracts/presentation/`, each with an `$id`
of the form `urn:krate-demo:presentation:v1:<stem>` (no network address) and `additionalProperties: false` on every
object with fixed properties (FR-055). The one map, the state's `elements`, instead has `propertyNames` with the
identifier pattern and `additionalProperties` set to the element-state schema. Four files define shared documents;
one file per operation defines that operation's request and response as `$defs/request` and `$defs/response`, so
every request and response of the eleven operations has a wire document, the empty ones included. A response of the
"result or error" form is a `oneOf` of the success object and `{apiVersion, error}`.

These documents are what the host protocol carries for presentation (Phases 5 and 12) and what the catalog's element
list is built from (Phase 12) (FR-056). Each maps to its C++ structure and its operation:

| Wire document | C++ | Operation |
|---|---|---|
| `common#/$defs/*` | the enums, `ApiVersion`, `PresentationError`, `ElementState`, `HighlightState`, `ScrollFraction`, `ChangeResult`, `OperationId` | all |
| `element` | `ElementDefinition` (`id` ↔ `elementId`, `default` ↔ `defaultState`) | `get_presentation_schema` |
| `state` | `PresentationState` | `get_presentation_state` |
| `event` | `PresentationEvent` | `IPresentationEventSink::onPresentationEvent` |
| `negotiate-presentation-version` | `VersionRange` / `NegotiateResponse` | `negotiate_presentation_version` |
| `get-presentation-capabilities` | (none) / `CapabilitiesResponse` | `get_presentation_capabilities` |
| `get-lifecycle-status` | (none) / `LifecycleResponse` | `get_lifecycle_status` |
| `get-presentation-schema` | (none) / `SchemaResponse` | `get_presentation_schema` |
| `get-presentation-state` | `StateQuery` / `StateResponse` (`StateReport`) | `get_presentation_state` |
| `perform-presentation-action` | `ActionRequest` / `ActionResponse` | `perform_presentation_action` |
| `set-presentation-state` | `StateChangeRequest` / `StateChangeResponse` | `set_presentation_state` |
| `get-operation-status` | `OperationId` / `OperationStatusResponse` (`OperationRecord`) | `get_operation_status` |
| `cancel-operation` | `OperationId` / `CancelResponse` (`CancelResult`) | `cancel_operation` |
| `clear-all-highlights` | `OperationOptions` / `ActionResponse` | `clear_all_highlights` |
| `reset-presentation-state` | `OperationOptions` / `ActionResponse` | `reset_presentation_state` |

The file name of each row is its stem plus `.schema.json`. Requests carry no `apiVersion`; every response carries it,
required (see "Versioning"). In a perform, clear-all-highlights or reset response, and in a `set_presentation_state`
response, `error` is present exactly when `status` is `failed`; in an operation record it is present exactly when
`status` is `failed` or `cancelled`; in a per-change result exactly when `outcome` is `failed`.

**Large operation identifiers.** `operationId` is an integer of at least 1 with no maximum on the wire. A JSON reader
that holds numbers as IEEE doubles loses precision above 2^53 − 1; an identifier counted from 1, one per operation,
does not reach that value (PD16).

**Running the checks.** The wire schemas are checked by the node test
`apps/krate-demo/contracts/presentation/presentation-wire.test.mjs` (after the one-time setup
`npm ci --prefix apps/krate-demo/contracts`, which installs Ajv 8.20.0):

```
node --test "apps/krate-demo/contracts/presentation/*.test.mjs"
```

The C++ cases in `shared_tests` compare the header with the wire schemas. `tools/affected-tests.js` scans the Krate
Demo fixture but not the wire schemas or the identifier fixture, so a change that touches only those reaches no C++
case under the default `--scope affected`, and `run-gate.js` would print a vacuous `GATE GREEN nothing to run`
(FR-066). The `[presentation]` cases exist only in a tree configured with `KRATE_PRESENTATION_API` ON (Phase 3 FR-111):
the default tree `build/windows-x64-release` is OFF and its `shared_tests` has none, so the command names the ON tree
`build/krate-demo-probes`. For such a change the covering run is the following command, together with the node test
above:

```
node tools/run-gate.js --scope all --share 4 --bin build/krate-demo-probes/bin/Release --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests   # gate-all-ok: wire schemas under apps/ are outside affected-tests SCAN_ROOTS
```

The header's second comment names the same command. In CI the C++ side runs in the Windows job that configures the
option ON (Phase 3 FR-116), never in a product build; the node test has no CI home until Phase 4 creates
`demo-ci.yml` (DS10), and until then it runs locally.

## Review checklist

The identifier grammar catches only what a machine can check. A plugin's schema is reviewed against this checklist
before it ships, and each item has one good and one bad example (FR-004, add. §3.1):

- **Not derived from a GUI class name.** Good: `filter.cutoff_control`. Bad: `arc_knob`, `c_option_menu`.
- **Not a widget hierarchy path.** Good: `oscillator.routing_panel`. Bad: `editor.header.view_3`.
- **Describes purpose, not appearance or position.** Good: `filter.cutoff_control`. Bad: `left_knob`, `top_panel`.
- **No coordinates, sizes or component indexes, whatever their digit count.** Good: `filter.cutoff_control`. Bad:
  `knob_12`, `row_2_col_3` (both pass the machine rules and are rejected only here).
- **Not tied to the current layout's grouping where the feature has its own name.** Good: `filter.filter_type_popup`
  (the feature's name). Bad: `page2.popup_a` (the layout's grouping).
- **A meaning change takes a new identifier and raises `schemaRevision`.** Good: `filter.drive_control` retired and
  `filter.saturation_control` added when the control's meaning changes. Bad: `filter.drive_control` kept for the new
  meaning.
- **A tooltip is identified `<parent id>.tooltip`.** Good: `filter.cutoff_control.tooltip`. Bad: `cutoff_help`. The
  convention is not machine-checked.
- **A parameter-backed page, tab or mode switch is never a `tab`** (PD20, "Relation to parameters"). Good: Iterum's
  mode strip declared as one `control`, `delay.mode_selector`, with `relatedParameters: ["mode"]` and the actions
  `highlight` and `clear_highlight`. Bad: the same strip declared as ten `tab` elements with `select`, which would
  change the `Mode` parameter through a presentation request.

## Profundum: which actions truly require GUI control

Research question R11 (roadmap lines 459, 809-810), answered from Profundum's editor as it is today
(`plugins/profundum/resources/editor.uidesc`, a fixed 960 × 600 template with the sub-controller `ProfundumPanel`,
`editor.uidesc:133-134`). Counts from a grep of 2026-12-15 at `a503386c`: 13 `class="COptionMenu"`, 129 `tooltip="`, 0
scroll containers (0 `CScrollView`), 46 `ArcKnob`, 19 `OffsetRingKnob`, 26 `CSegmentButton`, 3 `CParamDisplay`, 1
`ADSRDisplay`, 1 `MorphIndicatorSlider`, 2 `HarmonicBarView`, 1 `SpreadCurveView`; a case-insensitive grep for `theme`,
`help` and `overlay` in the uidesc finds no hit, and one for `theme` in
`plugins/profundum/src/controller/controller.cpp` finds no hit, so Profundum has no theme and no help overlay.

**What needs the Presentation API (FR-090).** Each need, the element type and actions that serve it, and why no other
route serves it:

- Page selection MAIN / ADVANCED (the page strip, `session-tag="9100"`, `editor.uidesc:142`) and tab selection
  SECTIONS / MODULATION / SETTINGS (the tab strip, `session-tag="9110"`, `editor.uidesc:208`): `tab`, `select`. Both are
  UI-only session tags, never parameters (`kSessionTagBase = 9000`, `kPageStripTag = 9100`, `kTabStripTag = 9110`,
  `plugins/profundum/src/ui/panel_sub_controller.h:69-71`), so no host or parameter route reaches them. The page strip
  is the top-level tab group; the tab strip, whose tabs have the ADVANCED page as parent, is a nested group.
- The preset browser (`PresetBrowserButton`, `editor.uidesc:146`; a frame-owned overlay,
  `plugins/profundum/src/controller/controller.h:197`, `:398-399`): `popup`, `open` / `close`. Loading a preset stays a
  host action (Phase 5).
- The 13 option menus: `popup`, `open` / `close`; choosing a value stays a parameter change. On Windows VSTGUI shows
  them as a native popup menu
  (`extern/vst3sdk/vstgui4/vstgui/lib/platform/win32/win32optionmenu.cpp:81`), a separate top-level window. Under the
  Q12 outcome (FFmpeg ddagrab, `specs/krate-demo/decisions/hosting.md:198-202`) a whole-monitor capture records the
  menu, while a capture cropped to the editor rectangle can cut off a menu that reaches past the editor's edge (P1-15,
  P1-18); whether menus are drawn inside the frame (`setupGenericOptionMenu`,
  `extern/vst3sdk/vstgui4/vstgui/lib/platform/iplatformframe.h:87`) is decision D7, ruled for v1 in "Popups, tooltips
  and highlights". No input route other than
  this action opens them, since the project injects no input.
- The 129 tooltips: `tooltip`, `show_tooltip` / `hide_tooltip`. VSTGUI's Win32 tooltip is a separate `WS_POPUP` window
  (P1-18), with the same capture finding and the same D7 owner. Phase 11 exposes 128 of the 129 (Phase 11 DS4). The
  exception is the tooltip of the "Held at A" label (`editor.uidesc:265`): the label is hidden until the anchor lock
  dims its section (`plugins/profundum/src/ui/panel_sub_controller.cpp:160-168`, `:460`), while `visible` follows from
  parents and tab selection only, so an element for the label would report visible while nothing shows. Neither the
  label nor its tooltip is an element; a plugin exposes only the tooltips it chooses ("Element types").
- The named groups and sections (`mass-group`, `editor.uidesc:149`; `anchor-group`, `:175`; the eight `section-*`
  containers of the SECTIONS tab, from `section-core-spectrum` at `:210`): `section`, `highlight` / `clear_highlight`;
  their visibility follows the selected page and tab.
- The parameter controls (46 `ArcKnob`, 19 `OffsetRingKnob`, the parameter-bound `CSegmentButton`s, 3 `CParamDisplay`,
  the `ADSRDisplay` at `:323`, the `MorphIndicatorSlider`): `control`, `highlight` / `clear_highlight`, with
  `relatedParameters`; their values move only through parameters.
- The live displays (`HarmonicBarView` at `:151` and `:212`, `SpreadCurveView` at `:287`): `region`, `highlight` /
  `clear_highlight`.
- The settings panel: the SETTINGS tab (`tab-settings`, `editor.uidesc:421`) of the nested tab group, `tab`, `select`.
- Not needed on Profundum: `expand` / `collapse` (no expandable panel) and `scroll_to` (0 scroll containers); Phase 13
  (Seraphis) and the fixture plugin cover them. On Seraphis: `Seraphis_PresentationPanel`, SC-008 of
  `specs/krate-demo-phase13/spec.md`.

**What is never a presentation action (FR-091).** Each of the following changes sound, state, settings or the network,
which the Presentation API never does, so each is never a presentation action on Profundum and must never be offered
as one:

- Compare A / A·B / B: `setCompare` sends `kMsgCompare` to the processor
  (`plugins/profundum/src/controller/controller.cpp:295-304`), and `pressCompare` also edits the Edit Target parameter
  1001 through `beginEdit` / `performEdit` (`controller.cpp:309-315`);
- Copy A→B and B→A: `copyEndpoint` sends `kMsgCopyEndpoint` and marks the state dirty
  (`plugins/profundum/src/controller/controller.cpp:283-293`);
- the endpoint-name fields (component state; name tags 9210 and 9211, `panel_sub_controller.h:78-79`);
- every parameter control's value;
- the editor zoom: a host-level known UI scale (Phase 5), remembered per computer (P1-13);
- the update check (it uses the network).

**Every plan §8 example by the preference order (FR-092).** The preference order is (plan §8,
`specs/ai_vst_demo_production_system_plan.md:506-510`): rung 1 explicit host API, rung 2 a dedicated control API (this
Presentation API), rung 3 accessibility or UI automation, rung 4 coordinate-based automation only as a last resort (not
implemented).

| Plan §8 example | Rung and owner on Profundum |
|---|---|
| Select a plugin page / tab | Rung 2, Presentation API: `tab`, `select` (page strip `editor.uidesc:142`, tab strip `editor.uidesc:208`) |
| Open or close a preset browser | Rung 2, Presentation API: `popup`, `open` / `close` (`editor.uidesc:146`); loading a preset is rung 1, a host action (Phase 5) |
| Resize the plugin window | Rung 1, explicit host API (window size, Phase 5); never a Presentation API action. The template is fixed at 960 × 600 (`editor.uidesc:133-134`) |
| Open a settings panel | Rung 2: the SETTINGS tab, `tab`, `select` (`editor.uidesc:421`) |
| Show a tooltip or help overlay | Rung 2: `tooltip`, `show_tooltip` / `hide_tooltip`; Profundum has no separate help overlay |
| Focus the plugin window | Rung 1, explicit host API (window focus, Phase 5); never a Presentation API action |
| Set a known UI scale or theme | UI scale: rung 1, host API (Phase 5; P1-13), never a Presentation API action. Theme: not applicable, Profundum has no theme |

## Proved by

Phase 2 specified the behaviours below and implemented none of them. Each is proved by the phase and the roadmap
outcome named in the last column (Phase 3, roadmap lines 845-862, the fixture plugin; Phase 11, roadmap line 1348 on,
Profundum; Phase 17, the conformance probe). Phase 3 proved its rows on the
fixture plugin through the chosen transport: each of them names its case in `krate_demo_fixture_tests` (Phase 3
FR-053) and its evidence line. `ds7.jsonl:N` is line N of `specs/krate-demo/probes/records/P3-04/ds7.jsonl`, the
case's own DS7 line (0 UI-thread violations) from the Phase 3 gate in which every non-hidden fixture case passed
(`P3-04`); a `P3-NN` named beside it is the entry that records the case's measured result.

Phase 11 proves its rows on Profundum, also through the chosen transport: each of them names its case in
`profundum_tests`, which is built only with `KRATE_PRESENTATION_API` ON, and as evidence the test file, under
`plugins/profundum/tests/unit/presentation/`, and the success criterion (SC-nnn) of `specs/krate-demo-phase11/spec.md`.

Phase 13 proves the same behaviours a second time, on Seraphis: a "Phase 13 case" is in `seraphis_tests`, also built
with `KRATE_PRESENTATION_API` ON; its test file is under `plugins/seraphis/tests/unit/presentation/`, and its success
criterion is one of `specs/krate-demo-phase13/spec.md`.

Phase 17 proves them on every implementation with one conformance probe,
`tests/test_helpers/presentation_conformance_probe.h`: each of its rows names the check, the three cases that run it
(in `krate_demo_fixture_tests`, `profundum_tests` and `seraphis_tests`; SC-011 and SC-005 of
`specs/krate-demo-phase17/spec.md`), and the case whose seeded negative shows that the check can fail (SC-013 there), in
`apps/krate-demo/fixture-plugin/tests/`.

| FR | Behaviour stated now, proved later | Proved by |
|---|---|---|
| FR-011 | two calls with equal `schemaRevision` and `schemaGeneration` return equal documents; answered with or without an editor | Phase 3 (roadmap lines 849-851, requests before editor creation, on the fixture), Phase 11 (roadmap lines 1349-1352, "the host can retrieve the presentation schema", "schema revisions are detectable"), Phase 17 (the conformance probe); case `KrateDemoFixture_SchemaStableWithAndWithoutEditor`, evidence `ds7.jsonl:5`; Phase 11 case `Profundum_PresentationSchemaRevision` (two calls return equal documents), evidence `presentation_schema_test.cpp`, SC-004; case `Profundum_PresentationSchemaChanged` (the generation rises with a schema change), evidence `presentation_state_test.cpp`, SC-035; Phase 13 case `Seraphis_PresentationDiscovery` (the same schema document before, with and after an editor), evidence `presentation_schema_test.cpp`, SC-001; Phase 17 check `schema.equal`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Interface` |
| FR-012 | an unknown identifier in the subset is `unknown_element`; the state reports what the views show | Phase 3 (roadmap lines 856-858, "the state the plugin reports equals the state of the actual views"), Phase 11 (roadmap lines 1349-1355, "invalid identifiers are rejected", "presentation state queries return the actual UI state"), Phase 17 (the conformance probe); case `KrateDemoFixture_StateEqualsViews` (with `unknown_element`), evidence `ds7.jsonl:9-10`; Phase 11 case `Profundum_PresentationErrors` (an unknown identifier in the subset), evidence `presentation_errors_test.cpp`, SC-005; case `Profundum_PresentationStateAndEvents` (the reported state equals the views), evidence `presentation_state_test.cpp`, SC-012; Phase 13 case `Seraphis_PresentationStateAndEvents` (the reported state equals the views), evidence `presentation_state_test.cpp`, SC-020; Phase 17 checks `errors.code` and `state.equals_views`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negatives in `KrateDemoFixture_ConformanceNegatives_Interface` and `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-014 | `highlight` without `style` uses `demo_focus`; `show_tooltip` shows the plugin's own content | Phase 11 (roadmap lines 1353-1356, "highlights appear on the correct controls"), Phase 17 (the conformance probe); Phase 11 case `Profundum_PresentationHighlightLifecycle` (the default style), evidence `presentation_highlight_test.cpp`, SC-008; case `Profundum_PresentationTooltips` (each of the 128 shows the view's own text), evidence `presentation_tooltip_test.cpp`, SC-011; Phase 13 case `Seraphis_PresentationHighlightLifecycle` (highlights through the default style), evidence `presentation_highlight_test.cpp`, SC-014; Phase 17 checks `highlight.default_style` and `tooltip.text`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negatives in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-015 | DS4: all-or-nothing validation, then non-atomic in-order execution, one result per change | Phase 3 (roadmap lines 855-858, the failure paths), Phase 17 (the conformance probe); case `KrateDemoFixture_SetStateAllOrNothing`, evidence `ds7.jsonl:14`; Phase 13 case `Seraphis_PresentationSetState` (one invalid change stops all; a change that fails in the run stops the later ones), evidence `presentation_state_test.cpp`, SC-022; Phase 17 check `changes.atomic`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-016 | the record of every operation, kept for the last 256 terminal operations | Phase 3 (roadmap lines 856-858, the asynchronous and failure paths), Phase 17 (the conformance probe); case `KrateDemoFixture_OperationRecords` (256 terminal records, the oldest dropped), evidence `ds7.jsonl:37`; Phase 13 case `Seraphis_PresentationOperations` (256 records are kept), evidence `presentation_state_test.cpp`, SC-025; Phase 17 check `operations.kept`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-017 | `cancel_operation` ends a non-terminal operation `cancelled` or reports `alreadyTerminal` | Phase 3 (roadmap lines 856-858, the cancellation path), Phase 17 (the conformance probe); case `KrateDemoFixture_CancelPath`, evidence `ds7.jsonl:35` and `P3-05` (cancellation); Phase 13 case `Seraphis_PresentationPendingOpen` (a cancel closes the menu first), evidence `presentation_popup_test.cpp`, SC-023; Phase 17 check `operations.cancel`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-018 | `clear_all_highlights` completes only when no highlight is drawn | Phase 11 (roadmap lines 1353-1356, "highlights can be removed reliably"), Phase 17 (the conformance probe); Phase 11 case `Profundum_PresentationHighlightLifecycle` (no overlay view is left in the frame), evidence `presentation_highlight_test.cpp`, SC-008; Phase 13 case `Seraphis_PresentationHighlightLifecycle` (no overlay view is left in the frame), evidence `presentation_highlight_test.cpp`, SC-014; Phase 17 check `highlight.cleared`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-019 | the DS5 reset returns every element to its declared default and completes only after all of it is applied | Phase 3 (roadmap lines 856-858, on the fixture), Phase 17 (the helper's reset and the conformance probe); case `KrateDemoFixture_ResetToDefaults`, evidence `ds7.jsonl:16-17`; Phase 13 case `Seraphis_PresentationResetAndRestore` (a reset from 56 states, the drawer included), evidence `presentation_state_test.cpp`, SC-021; Phase 17 check `reset.defaults`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-020 | the conformance rule: a complete state lists every element with `visible`, `available` and every property of its type | Phase 3 (roadmap lines 856-858), Phase 17 (the conformance probe); case `KrateDemoFixture_CompleteState`, evidence `ds7.jsonl:12`; Phase 13 case `Seraphis_PresentationStateAndEvents` (the complete state against the views), evidence `presentation_state_test.cpp`, SC-020; Phase 17 check `state.complete`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-028 | the event emission rules, exactly one terminal event per operation | Phase 3 (roadmap lines 856-858), Phase 11 (roadmap lines 1353-1356, "state notifications reflect successful changes"), Phase 17 (the conformance probe); case `KrateDemoFixture_EventEmission`, evidence `ds7.jsonl:30`; events on the UI thread only: `P3-02`; Phase 11 case `Profundum_PresentationStateAndEvents` (the event list of each step), evidence `presentation_state_test.cpp`, SC-012; case `Profundum_PresentationSchemaChanged` (one `schema_changed`), evidence `presentation_state_test.cpp`, SC-035; Phase 13 case `Seraphis_PresentationStateAndEvents` (the event list of each step), evidence `presentation_state_test.cpp`, SC-020; Phase 17 checks `events.one_terminal` and `events.order`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negatives in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-029 | one error per request, the lowest failed step of the eight steps | Phase 3 (roadmap lines 856-858, the failure paths), Phase 11 (roadmap lines 1349-1352, "invalid identifiers are rejected", "unsupported operations are reported correctly"), Phase 17 (the conformance probe); case `KrateDemoFixture_ErrorPrecedence` (one row per check step the fixture reaches), evidence `ds7.jsonl:32`; Phase 11 case `Profundum_PresentationErrors` (all seven neighbouring pairs of steps), evidence `presentation_errors_test.cpp`, SC-005; Phase 13 case `Seraphis_PresentationErrors` (all seven neighbouring pairs of steps), evidence `presentation_errors_test.cpp`, SC-006; Phase 17 check `errors.lowest_step`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Interface` |
| FR-031 | `completed` only after the state is applied in the views | Phase 3 (roadmap lines 856-858, "`completed` only after the state is applied"), Phase 17 (the conformance probe); case `KrateDemoFixture_CompletedAfterApplied`, evidence `ds7.jsonl:33` and `P3-05` (completion); Phase 13 case `Seraphis_PresentationPanel` (the drawer has its target rectangle when `action_completed` arrives), evidence `presentation_panel_test.cpp`, SC-008; Phase 17 check `events.after_views`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-032 | operation identifiers strictly increasing per plugin instance, not per editor, never reused | Phase 3 (roadmap lines 850-853, "recreation leaves no stale operation state"), Phase 17 (the conformance probe); case `KrateDemoFixture_OperationIdsAcrossEditors`, evidence `ds7.jsonl:4` and `P3-03` (under AddressSanitizer); Phase 13 case `Seraphis_PresentationOperations` (identifiers rise over two editors), evidence `presentation_state_test.cpp`, SC-025; Phase 17 check `operations.identifiers`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-033 | `timeoutMs` ends an unfinished operation `failed` with `operation_timeout` | Phase 3 (roadmap lines 856-858, the timeout path), Phase 17 (the conformance probe); case `KrateDemoFixture_TimeoutPath`, evidence `ds7.jsonl:34` and `P3-05` (timeout); the timer path: `P3-10`; Phase 13 case `Seraphis_PresentationPendingOpen` (a timeout closes the menu first), evidence `presentation_popup_test.cpp`, SC-023; Phase 17 check `operations.timeout`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-034 | at most 256 non-terminal operations; beyond that `too_many_pending_operations` | Phase 3 (roadmap lines 856-858), Phase 17 (the conformance probe); case `KrateDemoFixture_PendingLimit` (the 257th is `too_many_pending_operations`), evidence `ds7.jsonl:38`; Phase 13 case `Seraphis_PresentationOperations` (the 257th is refused), evidence `presentation_state_test.cpp`, SC-025; Phase 17 check `operations.open_limit`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-035 | `too_many_highlights` beyond the declared maximum; highlighting again replaces style and duration; `durationMs` expiry ends as a state change | Phase 11 (roadmap lines 1353-1356), Phase 17 (the conformance probe); Phase 11 case `Profundum_PresentationHighlightLifecycle` (the ninth is refused; replacement; expiry), evidence `presentation_highlight_test.cpp`, SC-008; Phase 13 case `Seraphis_PresentationHighlightLifecycle` (the ninth is refused, also when some of the 8 are not drawn; replacement; expiry), evidence `presentation_highlight_test.cpp`, SC-014; Phase 17 checks `highlight.maximum`, `highlight.replaced` and `highlight.expired`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negatives in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-036 | no presentation request modifies unrelated plugin state or any parameter; a parameter-backed page is never a `tab` (PD20) | Phase 11 (roadmap lines 1361-1365, "every parameter value is equal before and after a sweep of all actions"), Phase 17 (the conformance probe); Phase 11 case `Profundum_PresentationChangesNoParameter` (every action of every element), evidence `presentation_threads_test.cpp`, SC-019; Phase 13 case `Seraphis_PresentationChangesNoParameter` (every action of every element, in both drawer positions), evidence `presentation_threads_test.cpp`, SC-030; Phase 17 checks `audio.parameters`, `audio.component_state` and `audio.host_edit`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negatives in `KrateDemoFixture_ConformanceNegatives_Threading` |
| FR-037 | strict visibility and availability; a tab switch clears the hidden subtree | Phase 3 (roadmap lines 856-858), Phase 11 (roadmap lines 1353-1356, "selecting a tab updates the visible page"), Phase 17 (the conformance probe); case `KrateDemoFixture_VisibilityAndTabSwitch`, evidence `ds7.jsonl:19`; Phase 11 case `Profundum_PresentationTabSelection` (all six page and tab combinations; the page that is left is cleared), evidence `presentation_tabs_test.cpp`, SC-006; Phase 13 case `Seraphis_PresentationTabSelection` (all 42 page changes; the page that is left is cleared), evidence `presentation_tabs_test.cpp`, SC-011; Phase 17 check `tabs.hidden_subtree`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-038 | at most one popup open and one tooltip visible | Phase 11 (roadmap lines 1353-1356, "opening and closing a popup works"), Phase 17 (the conformance probe); Phase 11 case `Profundum_PresentationOptionMenus_OneAtATime` (one popup), evidence `presentation_menus_test.cpp`, SC-009; case `Profundum_PresentationTooltips` (one tooltip), evidence `presentation_tooltip_test.cpp`, SC-011; Phase 13 case `Seraphis_PresentationOptionMenus` (each of the 14 menus; its part `_OneAtATime`: one popup), evidence `presentation_menus_test.cpp`, SC-016; case `Seraphis_PresentationTooltips` (one tooltip), evidence `presentation_tooltip_test.cpp`, SC-019; Phase 17 checks `popups.one_open` and `tooltip.one_visible`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negatives in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-039 | no-op success, no state event, the terminal event still fires | Phase 3 (roadmap lines 856-858), Phase 17 (the conformance probe); case `KrateDemoFixture_NoOpSuccess`, evidence `ds7.jsonl:21`; Phase 13 case `Seraphis_PresentationStateAndEvents` (no-op requests send only their terminal event), evidence `presentation_state_test.cpp`, SC-020; Phase 17 check `events.no_op`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-040 | GUI mutations on the UI thread; nothing on or blocking the audio thread | Phase 3 (roadmap lines 854-860, UI-thread dispatch and 1,000 operations during a run), Phase 11 (roadmap lines 1361-1365), Phase 17 (the conformance probe); cases `KrateDemoFixture_UiThreadDispatch` and `KrateDemoFixture_AudioThreadTakesNoPresentationLock` (the non-timing half), evidence `ds7.jsonl:41` and `:43`, `P3-04`; the timing half is `KrateDemoFixture_PresentationDoesNotDelayProcess`, `P3-06` (lane T); Phase 11 case `Profundum_PresentationThreads` (1,000 operations beside `process()`, the non-timing half), evidence `presentation_threads_test.cpp`, SC-020; Phase 13 case `Seraphis_PresentationThreads` (1,000 operations beside `process()`, the non-timing half), evidence `presentation_threads_test.cpp`, SC-031; Phase 17 checks `audio.ui_thread` and `audio.lock`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negatives in `KrateDemoFixture_ConformanceNegatives_Threading` |
| FR-043 | the lifecycle status; the five editor-dependent operations fail with `editor_unavailable` without an editor | Phase 3 (roadmap lines 850-853, "a request before editor creation fails with the editor-unavailable error"), Phase 11 (roadmap lines 1357-1360), Phase 17 (the conformance probe); case `KrateDemoFixture_EditorUnavailable`, evidence `ds7.jsonl:1` and `P3-03`; Phase 11 case `Profundum_PresentationLifecycle` (the status and the answers before, during and after an editor), evidence `presentation_lifecycle_test.cpp`, SC-015; Phase 13 case `Seraphis_PresentationLifecycle` (the status and the answers before, during and after an editor), evidence `presentation_lifecycle_test.cpp`, SC-026; Phase 17 checks `lifecycle.status` and `lifecycle.no_editor`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negatives in `KrateDemoFixture_ConformanceNegatives_Lifecycle` |
| FR-044 | editor destruction cancels every non-terminal operation with `editor_closed`; a new editor starts in the default state | Phase 3 (roadmap lines 850-853, "recreation leaves no stale operation state"), Phase 11 (roadmap lines 1357-1360), Phase 17 (the conformance probe); cases `KrateDemoFixture_EditorDestructionCancels` and `KrateDemoFixture_DestroyDuringRequests`, evidence `ds7.jsonl:2` and `:11`, `P3-03` and `P3-13`; Phase 11 case `Profundum_PresentationLifecycle` (`editor_closed`; the reopened editor in the default state), evidence `presentation_lifecycle_test.cpp`, SC-015; Phase 13 case `Seraphis_PresentationLifecycle` (`editor_closed`; the reopened editor in the default state), evidence `presentation_lifecycle_test.cpp`, SC-026; Phase 17 checks `lifecycle.editor_closed` and `lifecycle.new_editor`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negatives in `KrateDemoFixture_ConformanceNegatives_Lifecycle` |
| FR-045 | plugin shutdown resolves every non-terminal operation; no sink call after it is unregistered | Phase 3 (roadmap lines 850-853, "plugin shutdown cancels or resolves pending operations"), Phase 11 (roadmap lines 1357-1360), Phase 17 (the conformance probe); case `KrateDemoFixture_ShutdownResolves`, evidence `ds7.jsonl:6` and `P3-03`; Phase 11 case `Profundum_PresentationLifecycle` (`terminate` with the editor open and closed), evidence `presentation_lifecycle_test.cpp`, SC-015; case `Profundum_PresentationDestroyDuringRequests` (`terminate` races the requests), evidence `presentation_lifecycle_test.cpp`, SC-017; Phase 13 case `Seraphis_PresentationLifecycle` (`terminate` with the editor open and closed), evidence `presentation_lifecycle_test.cpp`, SC-026; Phase 17 check `lifecycle.after_shutdown`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Lifecycle` |
| FR-048 | a guard mismatch fails with `schema_revision_mismatch` carrying the expected and actual values | Phase 11 (roadmap lines 1349-1352, "schema revisions are detectable"), Phase 17 (the conformance probe); Phase 11 case `Profundum_PresentationSchemaRevision` (both guards), evidence `presentation_schema_test.cpp`, SC-004; case `Profundum_PresentationSchemaChanged` (a guard from before the change), evidence `presentation_state_test.cpp`, SC-035; Phase 13 case `Seraphis_PresentationSchemaRevision` (both guards), evidence `presentation_schema_test.cpp`, SC-004; Phase 17 check `errors.guard_values`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Interface` |
| FR-049 | the capture-and-restore round trip of `selected` and `expanded` (`state_restoration`) | Phase 3 (roadmap lines 850-853, "recreation leaves no stale operation state"), Phase 17 (the conformance probe); case `KrateDemoFixture_StateRestorationRoundTrip`, evidence `ds7.jsonl:8` and `P3-03`; Phase 13 case `Seraphis_PresentationResetAndRestore` (all 14 combinations of page and drawer, in the same and in a new editor), evidence `presentation_state_test.cpp`, SC-021; Phase 17 check `restore.state`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Behaviour` |
| FR-093 | queries answered at once from the published snapshot; mutating requests return an operation identifier | Phase 3 (roadmap lines 851-860, asynchronous completion and UI-thread dispatch over the chosen transport), Phase 17 (the conformance probe); case `KrateDemoFixture_QueriesFromSnapshot`, evidence `ds7.jsonl:39`; off the UI thread: `P3-01` check 5; Phase 17 check `queries.at_once`, cases `KrateDemoFixture_PresentationConformance`, `Profundum_PresentationConformance` and `Seraphis_PresentationConformance`, seeded negative in `KrateDemoFixture_ConformanceNegatives_Interface` |

## Changes from v0

Every change Phase 3 made to the v0 proposal (API 0.1), each with the `P3-NN` entry of
`specs/krate-demo/probes/results.md` that gives its reason. A change made by a user ruling, not by a finding, names the
ruling and the entry that proves it. This section is history: it keeps the v0 names, and the v0-remnant check
(`apps/krate-demo/contracts/presentation/lib/v0-remnants.mjs`) skips it.

| Change | v0 | v1 | Entry and reason |
|---|---|---|---|
| `kApiVersion` | `{0, 1}` | `{1, 0}` (`presentation_contract.h:39`) | `P3-14`, which measured the transport IIDs of the v1 identity; the freeze itself (Phase 3 DS10, FR-067) |
| `kPresentationInterfaceUuid` | the v0 bytes | 16 new random bytes, fixed for API major 1 (`presentation_contract.h:26-27`; ODR record `specs/krate-demo-phase3/evidence/records/odr-search.md`) | `P3-14`: the `IPresentationTransport` IID is derived from it by the PD4 rule and held in the `COM_COMPATIBLE` byte order on Windows |
| `kPresentationEventReceiverUuid` | none | a second 16-byte constant, the UUID of `IPresentationEventReceiver`, fixed for API major 1 (`presentation_contract.h:31-32`) | `P3-01` (check 6: the event route needs a host-implemented receiver interface with its own IID, the event path's version check) and `P3-14` (its IID byte order) |
| `PresentationLimits::kMaxRequestBytes` | none | 1048576 bytes (`presentation_contract.h:245`), a step-1 bound of the VST3 transport | `P3-01`: the chosen transport carries a request as a byte buffer, so an oversized one needs a contract answer; derivation in "VST3 transport" |
| reason `reentrant_call` | none | a mutating call from inside the event sink is answered `action_execution_failed`, reason `reentrant_call` ("Errors") | `P3-02`: the sink is called on the plugin's UI thread only, so a call from inside it re-enters the provider on that thread (Phase 3 FR-089) |
| Wire `$id` and shared defs | `urn:krate-demo:presentation:v0:<stem>`; `apiVersionV0`, `errorResponseV0` requiring major 0 | `urn:krate-demo:presentation:v1:<stem>`; `apiVersionV1`, `errorResponseV1` requiring major 1; the negotiate response still accepts any major | `P3-14`: the wire major follows `kApiVersion` (Phase 3 FR-070) |
| "Versioning" | the version 0.1 text and four examples for 0.x plugins | the identifier rule of Phase 3 DS10 (name = family; UUID with the major = interface); the examples restated for a 1.0 plugin, plus the row of Phase 3 FR-071 | `P3-14` (the UUID and its IIDs) |
| The dispatch sentence in "Operations" and "Security and bounds" | stated for the whole API | scoped to the C++ provider; the VST3 transport dispatches by operation name over the closed set of eleven | `P3-01`: transport (a) passes the operation name (Phase 3 FR-104) |
| Design principle 8 | its second sentence described the header's place in the product plugins' builds | the sentence is removed; the header is compiled only in a Windows presentation build | user ruling R-OPT, 2026-12-15 (Phase 3 DS14); proved in CI by `P3-12` |
| "Wire form" covering command | the gate over the default tree | the same gate with `--bin build/krate-demo-probes/bin/Release`, the ON tree | user ruling R-OPT: `[presentation]` cases exist only in an ON tree (Phase 3 FR-111); `P3-12` |
| "Threads" | what Phase 3 had to prove | what it measured; DS9 kept | `P3-02`, `P3-04`, `P3-05`, `P3-10`; `P3-06` (lane T) and `P3-11` complete it |
| "Proved by" | the phases only | each Phase 3 row names its case and its evidence line | `P3-04` (the gate's per-case DS7 lines), with `P3-02`, `P3-03`, `P3-05`, `P3-10`, `P3-13` |
| New section "VST3 transport" | none | the transport choice, its ABI and its rules | `P3-01`, `P3-02`, `P3-13`, `P3-14`; `P3-11` confirms DS12 |
| New section "Popups, tooltips and highlights" | decision D7 open | the realisation rule for popups and tooltips the API opens | `P3-08`, `P3-09` (lane W) |
| New section "Packaging" | none | the build option, the placement rule for product plugins, how a presentation build is loaded | user ruling R-OPT (Phase 3 DS14, FR-113, FR-118); `P3-12` |

## VST3 transport

This section is informative for the contract, which stays transport-independent (Phase 3 FR-018); it is the rule set
of the VST3 transport in `plugins/shared/src/presentation/vst3/`, built only when `KRATE_PRESENTATION_API` is ON (see
"Packaging").

**The choice (`P3-01`).** Three candidates ran the same eight checks (Phase 3 FR-014):

- **Chosen: (a), a custom FUnknown interface on the edit controller**, found through `queryInterface`. It passed all
  eight checks, including check 5 (called from a request thread while the UI thread is held) and check 8 (with the
  SDK's `PlugProvider` connection proxies in place), and the six editor-independent operations answer with no editor.
- **Rejected: (b), `IMessage` / `IConnectionPoint`.** The controller has one peer, its component: a host `connect` to
  a connected controller returns `kResultFalse` (`extern/vst3sdk/public.sdk/source/vst/vstcomponentbase.cpp:71-73`),
  under the proxies no event reaches the host (check 6) and a reply goes to the component proxy (check 8), and a
  message sent off the proxy's thread is discarded (`extern/vst3sdk/public.sdk/source/vst/hosting/connectionproxy.cpp:75-79`).
- **Rejected: (c), a custom interface on the plug view.** It exists only while an editor exists, so the six
  editor-independent operations have no route without one (check 4).

The rows are `specs/krate-demo/probes/records/P3-01/rows.jsonl` (the shipped interface) and `rows-stage2.jsonl` (the
evaluation). The fixture carries transport (a) only.

**The ABI (Phase 3 FR-020, FR-104; `presentation/vst3/presentation_transport.h`).** Two FUnknown interfaces; only
`char8`, `int32`, `IBStream` and `FUnknown` cross the module boundary, never a `std::` type (Phase 3 DS2), and each
side converts with the one codec `presentation_wire_codec`:

- `IPresentationTransport`, implemented by the plugin on its edit controller:
  `invokePresentationOperation(const char8* operationName, const char8* request, int32 requestBytes, IBStream* response)`
  and `setPresentationEventReceiver(FUnknown* receiver)`.
- `IPresentationEventReceiver`, implemented by the host: `onPresentationEventDocument(const char8* json, int32 bytes)`.

The request and response are the wire documents of "Wire form" (UTF-8 JSON); the request is `requestBytes` long and not
NUL-terminated, and the response is written from position 0.

**Dispatch by operation name.** `operationName` is a NUL-terminated UTF-8 string compared exactly against the closed
set of eleven wire operation names of "Operations". A name outside it (unknown, empty, null, another case, a trailing
space) is a transport failure: `kInvalidArgument`, no provider method is called and the response stream is not touched
(`Presentation_TransportOperationNames`). A later minor version may add a name to the set and keeps the IID.

**Results.** `kResultOk` means a response document was written; it may be a contract error document, because every
contract-level failure (a malformed request, an oversized one, a re-entrant call, any of the eight check steps) is a
document (`Presentation_TransportMalformedRequestIsDocument`). A `tresult` other than `kResultOk` means only a
transport failure:

- `kInvalidArgument`: a null or unknown name, a null request with `requestBytes` above 0, a negative length, a null
  response, or a response stream that does not implement `ISizeableStream`; all checked before the provider is called,
  and the stream is not touched (`Presentation_TransportArgumentFailures`).
- `kInternalError`: the response cannot be written: `setStreamSize` failed, `write` refused or wrote fewer bytes, or
  `std::bad_alloc` was thrown while the response was encoded. The last is not recast as a contract error document: the
  ten codes have no resource-failure code, `action_execution_failed` would misreport a change that may have been
  applied, and writing any document needs the same allocation (`setStreamSize`) that has just failed. No exception
  crosses the boundary.

**The response stream.** The host's `IBStream` must also implement `ISizeableStream`. Per request the plugin-side
adapter calls `setStreamSize` once with the document's size and then one `write` of the whole document, so the
stream's one allocation happens before any byte is written and `write` itself allocates nothing; the library's
`PresentationResponseStream` is such a stream (`Presentation_ResponseStreamPreSized`). The order per request is: the
name, the arguments, the `ISizeableStream` query, the byte bound, the decode (check step 1), the re-entry rule, the
provider method, the encode, `setStreamSize`, `write`.

**The request bound, `PresentationLimits::kMaxRequestBytes` = 1048576 (1 MiB).** The largest schema-valid request in
compact encoding is `get_presentation_state` with `kMaxStateQueryElements` (4096) identifiers of `kMaxElementIdLength`
(128) ASCII characters: 4096 × (128 + 3 bytes for the quotes and the comma) = 536,576 bytes, plus an envelope under 64
bytes, about 537 KB; every other request is smaller (`set_presentation_state` carries at most 64 changes). 1 MiB is that
maximum with a margin of almost 2, so no compact schema-valid request is refused; only one padded with more than about
500 KB of insignificant whitespace is. The bound is checked before parsing, as check step 1 (`invalid_action_arguments`,
`Presentation_TransportRejectsOversize`); a maximal valid request is answered (`Presentation_TransportAnswersMaximalRequest`).
A byte length is not a JSON Schema keyword, so the wire schemas carry no counterpart; the constant sits in the locked
header.

**The event path and its version check.** Event documents carry no `apiVersion`, so the version check where an event
is read is the receiver's IID: `setPresentationEventReceiver` queries the host's `FUnknown*` for
`IPresentationEventReceiver::iid`, and an object that lacks it (another major's receiver) gets `kNoInterface` with the
receiver unchanged. The call must be made on the plugin's UI thread; from any other thread it returns `kResultFalse` and
changes nothing. `nullptr` clears the receiver, and a cleared receiver is never called again
(`Presentation_EventReceiverClearedNeverCalled`). Each event is delivered on the plugin's UI thread only (`P3-02`). The
adapter holds exactly one reference to the receiver while it is registered and releases it on clear or at `terminate`;
`queryInterface` for `IPresentationTransport` adds the one reference the host releases, so the controller's count
returns to its pre-query value (`P3-13`).

**IIDs (Phase 3 DS10, PD4).** Each IID's four longs are the 16 UUID bytes read big-endian in groups of four:
`IPresentationTransport` from `kPresentationInterfaceUuid`, `IPresentationEventReceiver` from
`kPresentationEventReceiverUuid` (`Presentation_TransportIidMatchesUuid`, `Presentation_EventReceiverIidMatchesUuid`).
The longs are independent of the FUID byte order; the Windows build holds them in the `COM_COMPATIBLE` order
(`extern/vst3sdk/pluginterfaces/base/funknown.h:36`, `P3-14`). A host that finds neither interface (`kNoInterface`,
`funknown.h:165`) reports "not supported" as a value, never as an exception or a crash
(`Presentation_HostAdapterNotSupported`).

**Thread rule (Phase 3 DS12, FR-091).** `IPresentationTransport` is a deliberate, documented extension of the
UI-thread rule of `IEditController` ("Threads"). `invokePresentationOperation` is callable from any non-audio thread
and never from the audio thread. On the calling thread it touches no view and no controller state the UI thread owns:
it checks the request, answers a query from the published snapshot, and queues a mutation for the UI thread, where
every GUI change is made later. That is the only reason an off-thread call is safe. `setPresentationEventReceiver` and
the event bridge run on the UI thread only. Only Krate's own host calls this interface; a third-party host never sees
it.

**Confirmation of the thread rule (`P3-01`, `P3-11`).** DS12 holds; the rule above is the v1 rule. In process, check
5 of `P3-01` called the transport from a request thread while the UI thread was held: the `select` was answered
`accepted` and `get_presentation_state` from the snapshot, before the UI thread was free. Through the spike, SC-019's
run of record (`P3-11`, headless half) held the host's UI thread for 3 s: the six editor-independent operations,
called from the RPC thread, answered within 1 ms and schema-valid, the held call answered about 3 s later, and a
`stop` sent during 50 calls ended with the adapter destroyed, nothing in flight and no timeout. In a real window
(`P3-11`, lane W), on the probe and the standard fixture bundles, every `presentation_call_entered` was on the RPC
thread and every event on thread `ui`, with no crash, no deadlock and no answer that waited for the host's UI thread.

**Re-entry rule (Phase 3 FR-089).** While the adapter delivers an event on the UI thread, a mutating operation called
on that thread from inside the receiver is not passed to the provider: it is answered `kResultOk` with the error
document `action_execution_failed`, reason `reentrant_call`, and the presentation state is unchanged. The flag that
marks a delivery is read on the UI thread only, so the rule needs no lock and none is held while the receiver runs; a
query from inside the receiver is answered normally (`KrateDemoFixture_SinkReentryRejected`; "Errors").

**Version step (Phase 3 DS11).** The transport header `presentation/vst3/presentation_transport.h` (both interfaces'
method signatures and both IID literals) and the two UUIDs in `presentation_contract.h` are covered by the lock
manifest. A change to `presentation/vst3/presentation_transport.h` or to either UUID is a version step under DS11: a
new UUID is a new major (a new interface, "Versioning"), and any other change raises `kApiVersion.minor` and
regenerates the lock in the same commit.

## Popups, tooltips and highlights

Decision D7 (roadmap lines 841-843): how a popup, a tooltip and a highlight that the Presentation API opens are
realised, so that they do not block the host and the recording captures them.

**What was measured.** The fixture realises all three inside the plugin frame as plugin-drawn overlay views, never a
platform window (Phase 3 DS8), so they work in a headless editor. A native `COptionMenu` cannot be popped up there:
`COptionMenu::popup` dereferences the frame's platform frame without a null check
(`extern/vst3sdk/vstgui4/vstgui/lib/controls/coptionmenu.cpp:539`), and a headless frame has none;
`KrateDemoFixture_PopupRealisations` proves that the fixture's popup path never reaches it and that the overlay popup
opens and closes from a request made off the UI thread, with the state equal to the views. On the desktop, lane W
opens three popup realisations through the contract's own `open` on the probe variant `KrateDemoFixtureProbe`: (a) a
native option menu (`TrackPopupMenu`, `extern/vst3sdk/vstgui4/vstgui/lib/platform/win32/win32optionmenu.cpp:81`, a
separate top-level window), (b) VSTGUI's generic in-frame menu after `setupGenericOptionMenu(true)`
(`extern/vst3sdk/vstgui4/vstgui/lib/platform/iplatformframe.h:87`) and (c) the fixture's overlay popup; it records the
platform tooltip (`IPlatformFrame::showTooltip`, `iplatformframe.h:45`), the fixture's in-frame tooltip view and the
highlight overlay, each captured cropped and whole-monitor. The verdicts per realisation are `P3-08` (does the popup
block the host) and the frames `P3-09` (is it captured).

**The verdicts (`P3-08`, `P3-09`).** By the FR-062 rule (has `popup()` returned at the end of the 5 s window while the
menu is shown):

- (a) the native option menu **blocks**: `popup()` stayed inside its modal loop until the close timer's `EndMenu()`
  ended it at 5004.8 ms. The UI thread still answered `echo_ui` (p95 0.613 ms), because the modal loop pumps
  messages, but the opening call does not return while the menu is up.
- (b) VSTGUI's generic in-frame menu **does not block**: `popup()` returned at 16.5 ms, `echo_ui` p95 0.600 ms, and
  the highlight passed while the menu was shown. Its frame shows the menu (Probe option 1 to 3, VSTGUI style), cropped
  and whole-monitor.
- (c) the fixture's overlay popup **does not block**: `popup()` returned at 3.4 ms, `echo_ui` p95 0.546 ms; it closed
  through the contract's `close`.
- Every plugin-drawn overlay is captured, cropped and whole-monitor: the mode popup, the highlight outline and the
  in-frame tooltip (DS8 holds). The whole-desktop capture also shows the native menu (a).
- The platform tooltip is not shown: `show_tooltip` completed, but no tooltip window appears anywhere on the monitor,
  because VSTGUI's only Windows path (`Win32Frame::showTooltip`,
  `extern/vst3sdk/vstgui4/vstgui/lib/platform/win32/win32frame.cpp:468-495`, `TTM_POPUP` at :492) pops the tip at the last mouse position
  and nothing moves the mouse (the API injects no input). A platform tooltip cannot be shown on request.

**The v1 realisation rule (Phase 3 FR-101).** For every plugin that implements the Presentation API:

- every popup the API opens uses VSTGUI's generic in-frame menu: the plugin calls `setupGenericOptionMenu(true)` when
  its editor opens, as Iterum does (`plugins/iterum/src/controller/controller.cpp:855-871`), and does so for every
  menu, mouse use included, so there is no second widget per menu;
- every tooltip the API shows is a plugin-drawn in-frame view, shown on `show_tooltip` and hidden on `hide_tooltip`:
  an API-opened tooltip is a plugin-drawn in-frame view;
- a native option menu and a platform tooltip are never the realisation of an API-opened popup or tooltip;
- a highlight is a plugin-drawn overlay in the frame ("Highlighting").

The fixture's own `controls.mode_popup` stays the plugin-drawn in-frame overlay (DS8), because its cases run in a
headless frame that has no platform frame; the generic menu itself is measured on the probe variant. The fixture's
tooltip is the plugin-drawn view the rule names. The rule is frozen into v1 because lane W's verdict for the generic
menu, realisation (b), is "does not block" and its frame shows the menu (Phase 3 FR-102, `P3-08`, `P3-09`). The native
menu is excluded because it blocks the opening call (a), and the platform tooltip because it cannot be shown without
input.

## Packaging

How the Presentation API is built, where a product plugin may put presentation code, and how a presentation build is
loaded (Phase 3 DS14, FR-110 to FR-118; user ruling R-OPT, 2026-12-15). How to implement the API in a plugin, step by step,
is in the implementer's guide, `specs/krate-demo/contracts/presentation-implementers-guide.md`.

- **The option.** One root CMake option, `KRATE_PRESENTATION_API`, default OFF (root `CMakeLists.txt:145`). It is
  Windows-only: ON on any other operating system stops the configure with a `FATAL_ERROR`
  (`cmake/KratePresentationApi.cmake`). ON adds the compile definition `KRATE_PRESENTATION_API=1` as a PUBLIC
  definition of `krate_presentation_vst3` (`plugins/shared/CMakeLists.txt:198`), so exactly the targets that link the
  library see it; OFF defines it nowhere.
- **What ON builds.** Only with the option ON are built: `krate_presentation_vst3`, `krate_presentation_helper` (the
  shared implementation that product plugins link, `plugins/shared/src/presentation/helper/`), every presentation test of
  `shared_tests` and `presentation_contract_isolation`, the fixture plugin and its tests, and the spike's presentation
  RPC methods. With it OFF none of that code is compiled and `shared_tests` has no presentation case. The tree
  `build/krate-demo-probes` is configured ON, with `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` OFF; the
  main tree `build/windows-x64-release` is never configured ON.
- **Published plugins carry no presentation code.** Every product build, and every macOS and Linux build, is OFF.
  `tools/check-presentation-absent.js` proves it on the CI bundles: the bytes of the interface IID are absent from
  each product binary, and the same check fails on `KrateDemoFixture.vst3` built ON (its positive control). Presentation
  code is Windows-only and has no portability requirement; it still uses VSTGUI abstractions where VSTGUI offers them.
- **Where a product plugin puts it (Phase 11 on).** A product plugin puts presentation code only in controller or
  editor code, inside `#if KRATE_PRESENTATION_API` blocks: never in the processor, the DSP, the preset and update code
  that processors include, or anything `process()` reaches, so the presentation build sounds identical to the published
  plugin. It adds no parameter and no state byte. `tools/lint-presentation-api-guard.js` enforces the placement: the
  token `KRATE_PRESENTATION_API` is allowed only under `plugins/<p>/src/controller/` and `plugins/<p>/src/ui/`, and
  anywhere else under `dsp/include` or `plugins/<p>/src` it fails (Phase 3 FR-114, PD17). No product plugin changed in
  Phase 3.
- **Loading a presentation build.** The presentation build of a plugin is never installed. The demo host loads it by
  explicit path from its build tree, never from a system VST3 folder, and it keeps the plugin's real UID: it is the same
  plugin, not a variant with new class IDs. The fixture plugin keeps its own class IDs (Phase 3 FR-001), because it is
  not a product plugin.
