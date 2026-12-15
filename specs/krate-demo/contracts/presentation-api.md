# Krate Presentation API

**Status:** v0 proposal (API 0.1); frozen as v1 by Phase 3.

Platform: Windows only (user ruling 2026-12-15).

This is the specification of the Plugin Presentation API, written for a plugin implementer and for the host side. The
C++ contract is `plugins/shared/src/presentation/presentation_contract.h` (namespace `Krate::Plugins::Presentation`);
the JSON wire form is the 15 schema files under `apps/krate-demo/contracts/presentation/`. Requirement numbers
(FR-nnn, DSn, Qn) refer to `specs/krate-demo-phase2/spec.md`; "add. §N" is the addendum of
`specs/ai_vst_demo_production_system_plan.md`, "plan §N" its main part; roadmap lines are those of
`specs/Krate-demo-roadmap.md`. Phase 3 revises this document with its findings and freezes it as contract v1 (roadmap
line 842). Every rule below is a contract rule; where a rule can only be proved by a running implementation, the
"Proved by" section names the phase that proves it.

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
changing the externally visible API (add. §3). It is also transport-independent: how it crosses the VST3 boundary is
Phase 3's decision (add. §9, line 1711; roadmap lines 832-838), and the header includes no VST3 or VSTGUI header.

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
   standard library only. The header is compiled into the product plugins, which ship on Windows, macOS and Linux and
   are built there by their own existing CI, so it stays plain portable C++; that is the plugins' build, not a Krate
   Demo requirement.
9. **MCP independence:** in the addendum, MCP is a host-facing integration and not part of the plugin interface. Under
   ruling S1 (roadmap lines 188-189) no MCP server is built at all, and what binds is that the plugin contract carries
   no orchestration protocol of any kind: no model, speech or MCP dependency, and no notion of a demonstration file,
   a scene or a timeline.
10. **Reusable beyond video:** the API also serves automated UI testing, documentation capture, plugin exploration and
    other future tooling, and it names no consumer.

The Plugin Presentation API is a first-class part of the demo host architecture, not an optional workaround for a few
awkward GUI controls (add. §16).

## Versioning

The API version is `{major, minor}` (DS3). This proposal is version 0.1 (`kApiVersion = {0, 1}` in the header); Phase 3
freezes 1.0. A major must match exactly; a minor only adds (an optional field, an element type, an action, a
capability, an event, an error code). The interface identifiers `kPresentationInterfaceName = "krate.presentation"` and
the 16-byte `kPresentationInterfaceUuid` are fixed for API major 0 only, and every incompatible (major) change takes a
new interface identifier.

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

The four examples (each is a row of the C++ case `Presentation_VersionNegotiation`):

- host `{0,2}`..`{0,5}`, plugin `{0,1}`: `unsupported_api_version`;
- host `{0,3}`..`{1,2}`, plugin `{0,7}`: agreed `{0,7}`;
- host `{0,3}`..`{1,2}`, plugin `{1,5}`: agreed `{1,2}`;
- host `{0,3}`..`{1,2}`, plugin `{0,1}`: `unsupported_api_version`.

After agreement the plugin emits nothing the agreed minor does not define. Every response document of every operation
carries the plugin's `apiVersion` (required on the wire), so a reader checks the version of each response it reads;
the `negotiate_presentation_version` response accepts any major, so that a host can read the `unsupported_api_version`
answer of a plugin of another major, and every other v0 response requires major 0.

Under PD19, requests and events carry no `apiVersion`: their version is the session's agreed version. The host sends
requests only inside a plugin session whose `negotiate_presentation_version` agreed major 0, and the negotiation
request is the one request read before it. The host drops an event that arrives before a successful negotiation, and
validates every later event against the v0 schema. A host that receives `unsupported_api_version` stops using the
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
`get_lifecycle_status`. There is no generic dispatch by method name. Six are queries and five are mutating; six work
without an editor:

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
  an initial status. Only `highlight` takes arguments in v0: an optional `style` (a declared highlight style, default
  `demo_focus`) and an optional `durationMs`. An unknown argument key, or arguments on any other action, is
  `invalid_action_arguments`. `show_tooltip` shows the plugin's own tooltip content; host-supplied text is not part of
  v0.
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
events only inside a session whose negotiation agreed major 0, and the host drops an event that arrives before a
successful negotiation.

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
thread"). The reply rules of DS9 ("Operations") are for calls off the UI thread, which a transport other than the edit
controller may produce.

No contract operation is reachable from `process()`, `processParameterChanges()` or `processEvents()` of any plugin,
and no type of the contract is part of component state or a parameter (FR-041).

**What Phase 3 must prove (FR-042; roadmap lines 851-860).** On the fixture plugin and the chosen transport, Phase 3
proves that every GUI mutation runs on the UI thread, including when the request entered the host on another thread;
that a delayed operation reports `accepted` or `pending` first and `completed` only after the state is applied, with a
query after completion reporting the applied state (the published snapshot); that the failure, timeout and
cancellation paths each behave as specified; and that no presentation operation blocks audio processing (1,000
operations issued during a run, no `process()` call over its baseline bar, no lock shared with the processor). The
proof may revise DS9 with a measured reason, and the revision goes into the frozen v1 text.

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
Presentation state never survives editor destruction in v0: a new editor always starts in the default state that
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
the round trip. A new editor always starts in the default state, and v0 defines no second capability for plugin-side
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

Lengths of `label`, `description` and `message` are counted in Unicode code points. The helpers allocate nothing on
any input.

**A closed operation set (FR-051).** The operation set is closed: only the eleven named operations exist, there is no
arbitrary code execution and no method invocation by name, and no request names a function, a class, a view, a tag
number or a file.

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
of the form `urn:krate-demo:presentation:v0:<stem>` (no network address) and `additionalProperties: false` on every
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

The C++ cases in `shared_tests` compare the header with the wire schemas. `tools/affected-tests.js` does not scan
`apps/`, so a change that touches only a wire schema or the identifier fixture reaches no C++ case under the default
`--scope affected`, and `run-gate.js` would print a vacuous `GATE GREEN nothing to run` (FR-066). For such a change the
covering run is the following command, together with the node test above:

```
node tools/run-gate.js --scope all --share 4 --filter '[presentation]~[long]~[.]~[performance]~[perf]~[benchmark]~[!benchmark]' shared_tests   # gate-all-ok: wire schemas under apps/ are outside affected-tests SCAN_ROOTS
```

The header's second comment names the same command. The C++ side runs in CI (`.github/workflows/ci.yml`) from Phase 2
on; the node test has no CI home until Phase 4 creates `demo-ci.yml` (DS10), and until then it runs locally.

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
  `extern/vst3sdk/vstgui4/vstgui/lib/platform/iplatformframe.h:87`) is decision D7, Phase 3's. No input route other than
  this action opens them, since the project injects no input.
- The 129 tooltips: `tooltip`, `show_tooltip` / `hide_tooltip`. VSTGUI's Win32 tooltip is a separate `WS_POPUP` window
  (P1-18), with the same capture finding and the same D7 owner.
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
  (Seraphis) and the fixture plugin cover them.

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

This phase specifies the behaviours below; it implements none of them. Each is proved by the phase and the roadmap
outcome named in the last column (Phase 3, roadmap lines 845-862, the fixture plugin; Phase 11, roadmap line 1348 on,
Profundum; Phase 17, roadmap lines 1684-1686 and 1697 on, the conformance probe).

| FR | Behaviour stated now, proved later | Proved by |
|---|---|---|
| FR-011 | two calls with equal `schemaRevision` and `schemaGeneration` return equal documents; answered with or without an editor | Phase 3 (roadmap lines 849-851, requests before editor creation, on the fixture), Phase 11 (roadmap lines 1349-1352, "the host can retrieve the presentation schema", "schema revisions are detectable"), Phase 17 (roadmap lines 1684-1686) |
| FR-012 | an unknown identifier in the subset is `unknown_element`; the state reports what the views show | Phase 3 (roadmap lines 856-858, "the state the plugin reports equals the state of the actual views"), Phase 11 (roadmap lines 1349-1355, "invalid identifiers are rejected", "presentation state queries return the actual UI state"), Phase 17 (roadmap lines 1684-1686) |
| FR-014 | `highlight` without `style` uses `demo_focus`; `show_tooltip` shows the plugin's own content | Phase 11 (roadmap lines 1353-1356, "highlights appear on the correct controls"), Phase 17 (roadmap lines 1684-1686) |
| FR-015 | DS4: all-or-nothing validation, then non-atomic in-order execution, one result per change | Phase 3 (roadmap lines 855-858, the failure paths), Phase 17 (roadmap lines 1684-1686) |
| FR-016 | the record of every operation, kept for the last 256 terminal operations | Phase 3 (roadmap lines 856-858, the asynchronous and failure paths), Phase 17 (roadmap lines 1684-1686) |
| FR-017 | `cancel_operation` ends a non-terminal operation `cancelled` or reports `alreadyTerminal` | Phase 3 (roadmap lines 856-858, the cancellation path), Phase 17 (roadmap lines 1684-1686) |
| FR-018 | `clear_all_highlights` completes only when no highlight is drawn | Phase 11 (roadmap lines 1353-1356, "highlights can be removed reliably"), Phase 17 (roadmap lines 1684-1686) |
| FR-019 | the DS5 reset returns every element to its declared default and completes only after all of it is applied | Phase 3 (roadmap lines 856-858, on the fixture), Phase 17 (roadmap lines 1681-1686, the helper's reset and the conformance probe) |
| FR-020 | the conformance rule: a complete state lists every element with `visible`, `available` and every property of its type | Phase 3 (roadmap lines 856-858), Phase 17 (roadmap lines 1684-1686) |
| FR-028 | the event emission rules, exactly one terminal event per operation | Phase 3 (roadmap lines 856-858), Phase 11 (roadmap lines 1353-1356, "state notifications reflect successful changes"), Phase 17 (roadmap lines 1684-1686) |
| FR-029 | one error per request, the lowest failed step of the eight steps | Phase 3 (roadmap lines 856-858, the failure paths), Phase 11 (roadmap lines 1349-1352, "invalid identifiers are rejected", "unsupported operations are reported correctly"), Phase 17 (roadmap lines 1684-1686) |
| FR-031 | `completed` only after the state is applied in the views | Phase 3 (roadmap lines 856-858, "`completed` only after the state is applied"), Phase 17 (roadmap lines 1684-1686) |
| FR-032 | operation identifiers strictly increasing per plugin instance, not per editor, never reused | Phase 3 (roadmap lines 850-853, "recreation leaves no stale operation state"), Phase 17 (roadmap lines 1684-1686) |
| FR-033 | `timeoutMs` ends an unfinished operation `failed` with `operation_timeout` | Phase 3 (roadmap lines 856-858, the timeout path), Phase 17 (roadmap lines 1684-1686) |
| FR-034 | at most 256 non-terminal operations; beyond that `too_many_pending_operations` | Phase 3 (roadmap lines 856-858), Phase 17 (roadmap lines 1684-1686) |
| FR-035 | `too_many_highlights` beyond the declared maximum; highlighting again replaces style and duration; `durationMs` expiry ends as a state change | Phase 11 (roadmap lines 1353-1356), Phase 17 (roadmap lines 1684-1686) |
| FR-036 | no presentation request modifies unrelated plugin state or any parameter; a parameter-backed page is never a `tab` (PD20) | Phase 11 (roadmap lines 1361-1365, "every parameter value is equal before and after a sweep of all actions"), Phase 17 (roadmap lines 1684-1686) |
| FR-037 | strict visibility and availability; a tab switch clears the hidden subtree | Phase 3 (roadmap lines 856-858), Phase 11 (roadmap lines 1353-1356, "selecting a tab updates the visible page"), Phase 17 (roadmap lines 1684-1686) |
| FR-038 | at most one popup open and one tooltip visible | Phase 11 (roadmap lines 1353-1356, "opening and closing a popup works"), Phase 17 (roadmap lines 1684-1686) |
| FR-039 | no-op success, no state event, the terminal event still fires | Phase 3 (roadmap lines 856-858), Phase 17 (roadmap lines 1684-1686) |
| FR-040 | GUI mutations on the UI thread; nothing on or blocking the audio thread | Phase 3 (roadmap lines 854-860, UI-thread dispatch and 1,000 operations during a run), Phase 11 (roadmap lines 1361-1365), Phase 17 (roadmap lines 1684-1686) |
| FR-043 | the lifecycle status; the five editor-dependent operations fail with `editor_unavailable` without an editor | Phase 3 (roadmap lines 850-853, "a request before editor creation fails with the editor-unavailable error"), Phase 11 (roadmap lines 1357-1360), Phase 17 (roadmap lines 1684-1686) |
| FR-044 | editor destruction cancels every non-terminal operation with `editor_closed`; a new editor starts in the default state | Phase 3 (roadmap lines 850-853, "recreation leaves no stale operation state"), Phase 11 (roadmap lines 1357-1360), Phase 17 (roadmap lines 1684-1686) |
| FR-045 | plugin shutdown resolves every non-terminal operation; no sink call after it is unregistered | Phase 3 (roadmap lines 850-853, "plugin shutdown cancels or resolves pending operations"), Phase 11 (roadmap lines 1357-1360), Phase 17 (roadmap lines 1684-1686) |
| FR-048 | a guard mismatch fails with `schema_revision_mismatch` carrying the expected and actual values | Phase 11 (roadmap lines 1349-1352, "schema revisions are detectable"), Phase 17 (roadmap lines 1684-1686) |
| FR-049 | the capture-and-restore round trip of `selected` and `expanded` (`state_restoration`) | Phase 3 (roadmap lines 850-853, "recreation leaves no stale operation state"), Phase 17 (roadmap lines 1684-1686) |
| FR-093 | queries answered at once from the published snapshot; mutating requests return an operation identifier | Phase 3 (roadmap lines 851-860, asynchronous completion and UI-thread dispatch over the chosen transport), Phase 17 (roadmap lines 1684-1686) |
