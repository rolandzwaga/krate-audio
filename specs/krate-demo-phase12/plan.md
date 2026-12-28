# Krate Demo Phase 12: Demo Host Presentation Integration. Technical plan

**Status:** DRAFT plan for the reviewed spec. No implementation yet. Windows only (user ruling 2026-12-15).
**Date:** 2026-12-25. **Base:** `feat/krate-demo` at `c414cc3b4`.
**Spec:** `specs/krate-demo-phase12/spec.md` (DS1-DS13, FR-001 to FR-070, SC-001 to SC-036). A plan decision (PD) that
refines the spec says so. All PDs are listed in section 12.
**Contract:** `specs/krate-demo/contracts/presentation-api.md` 1.0, frozen. This phase calls it and changes no word of it.

**THE APPLICATION CONTAINS NO AI.** Nothing here adds a model call, a speech service, an MCP server or an outbound
network call. Nothing generates input, and nothing carries a screen position.

---

## 0. Reading guide and corrections to the spec

Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `plugins/`, `extern/` or `.github/`.
Every `file:line` was read for this plan at `c414cc3b4`.

| Spec says | What the code shows | Effect |
|---|---|---|
| Contracts table: "the run record's warning names gain `presentation_changed_unexpectedly`" | FR-035 (two schemas) and FR-048 (failed reset) also demand warnings, and the warning names are a closed list (`src/engine/categories.ts:37-39`) copied into both execution schemas | Four names are added, not one (PD12) |
| FR-048: the reset is a cleanup step "on success, failure and abort alike" | On success the editor is closed by `Attempt.#closeEditor` (`src/engine/segment.ts:785-793`, called at `:436`); `cleanupAttempt` runs only after a failure (`:443`) | One function, called from both places, before the editor closes (section 3.13) |
| SC-018: a user's close "names the highlight" | When the capture ended the take, its record replaces whatever the engine met (`src/engine/segment.ts:587-595`), and `window_closed` is a capture category (`categories.ts:63`) | A presentation action unfinished at the close wins over `window_closed` (PD13) |
| `run.ts`: "compile again after a schema change" | `runSegmentWithRetries` reads its segment once, before the loop (`segment.ts:1269`); `ctx.compiled` is already a getter (`run.ts:317-320`) | The segment is read again at the start of every attempt (section 3.11) |
| FR-023: `allowed` lists the pages that can be shown | Today the finding is at `/type` with a description (`src/validator/semantic-host.ts:117-122`), and an unknown page gives two findings | The finding moves to `/pageId`; an unknown page gives only `unknown_page` (PD8) |
| SC-011: `show_filter_cutoff` validates against the example schema | The example schema's `main.filter_tab` has no `default` (`tests/fixtures/demo-files/example/presentation-schema.json:7`). FR-026 would then see no tab selected and refuse older inline tests that highlight without selecting | The fixture gets `"default": { "selected": true }`. A lone tab is its group's default by the contract anyway. No assertion changes |
| Contracts table: `presentation.rung` "in `host.capabilities`" | `contracts/host-protocol/host-ready.schema.json` holds its own copy of the capabilities: 26 method names (:6-13), `methods` of exactly 26 (:23-24), `rung` `const: 1` (:57). `host.ready` carries the same answer (`host/src/host_app.cpp:130-132`) | `host-ready.schema.json` changes too, or no session starts (section 4.2) |
| `DryRunOutline` is not mentioned | Its `liveActions[].type` is the literal `'load_preset'` (`src/engine/index.ts:48`) | The type widens to the three live types |
| FR-066: clang-tidy | `tools/run-clang-tidy.ps1:88`, `:308-320` has the target `krate-demo`; the `.sh` script has none, by the Windows-only ruling | No script change (section 8.2) |
| FR-060: the fixture limits | `kMaxHighlights = 4` is explained as "every element that allows highlight" (`fixture-plugin/src/fixture_provider.cpp:61-62`). With the panel, the container and the region there are 7 | The value stays 4, so the limit can be reached. Only the comment changes |

Existing pieces the spec does not name, reused here: `RpcServer::addPending` / `completePending` (`host/src/rpc_server.h`),
`HostMethods::pollOnIpc` (`host/src/host_methods.cpp:230-233`), `failureOutcome` (`src/engine/failure.ts:32`),
`readLockState` (`src/engine/jobs.ts:161`), `inSession` (`src/metadata/generate.ts:75`).

---

## 1. Summary

1. **Host.** A bridge object owns the `PresentationHostAdapter`. It negotiates, caches the schema, tracks operations and
   queues events. Eight methods and one notification go over the existing JSON-RPC protocol v1.
2. **Orchestrator port.** `HostAdapter.presentationApi` offers the eight operations as typed calls. `PresentationAdapter`
   rung 2 becomes real.
3. **Snapshot, validator, pack.** The schema is stored in the snapshot, judged by the validator with a model of tabs,
   panels and highlights, and listed in `catalog.json`.
4. **Engine.** Eight steps before the recorder, issue and confirmation of each action by its timing class, a reset and a
   restore afterwards, and failures reported as findings.
5. **CLI.** `krate-demo presentation <operation>`.
6. **Fixture plugin.** One expanding panel and one scroll container.

What this phase does **not** have: a change under `plugins/`, `dsp/`, `cmake/`, `extern/` or in the root `CMakeLists.txt`; a
new npm package, C++ library or test executable; a new parameter or state byte; a new CI job.

---

## 2. Architecture

```
validate / run / export-pack            metadata ──► snapshot.presentation {capabilities, schema}
        │                                                   │
        ▼                                                   ▼
 src/validator/presentation-state.ts (pure) ◄── presentation-intake.ts ──► src/authoring (catalog, examples)
        │ ValidatedDemo (schema, limits)
        ▼
 src/engine/compile.ts ─► run.ts ─► segment.ts ─► presentation.ts   src/cli/presentation.ts
                                        │                                  │
                                        └────────► src/presentation/index.ts (rung 2)
                                                          │
                                        src/host/presentation-api.ts (typed calls, events)
                                                          │ JSON-RPC 2.0 over stdio, protocol 1
════════════════════════════════════════════════ process boundary ═══════════════════════════
 ipc thread: RpcServer ─► HostMethods::pollOnIpc (deadline check)
 ui thread:  HostMethods ─► PresentationMethods ─► PresentationBridge ─► PresentationHostAdapter ─► plugin
 audio thread: ProcessLoop (unchanged; never sees the bridge)
```

**Import rules**

- `src/validator/presentation-state.ts` is pure. It imports validator types only.
- `src/validator/` and `src/authoring/` import nothing from `src/host/` or `src/engine/`, as today.
- `src/engine/presentation.ts` imports `src/host/` types and `presentation-state.ts`. It never imports `src/capture/`.
- `src/cli/run-command.ts` keeps its static graph free of the host (`tests/unit/run-gate-cli.test.ts`).
- Only `host/src/presentation_bridge.{h,cpp}` name `PresentationHostAdapter`. A new rule in
  `host/tests/host-source-rules.test.mjs` holds it (section 3.3).

**Threads**

| Piece | Thread |
|---|---|
| `PresentationBridge`, `PresentationMethods`, every call into the plugin, event delivery, `presentation.events` | host UI thread (the plugin's UI thread) |
| reading requests; the comparison "a wait's deadline has passed" (one atomic) | host IPC thread, which only posts to the UI thread |
| schedule, notes, recording of blocks | host audio thread, unchanged |
| everything in TypeScript | the one JavaScript thread |

---

## 3. Module design

### 3.1 `host/src/presentation_bridge.{h,cpp}` (FR-001 to FR-008)

```cpp
namespace Krate::DemoHost {

namespace Pres = Krate::Plugins::Presentation;

// UI thread only, except earliestDeadlineNs(). One object for the host's life, attached to one controller at a time.
class PresentationBridge {
public:
    enum class Support : std::uint8_t { Detached, Supported, NoInterface, UnsupportedApiVersion };
    struct Tracked {                                  // FR-005
        Pres::OperationId id = 0;
        std::string operation;                        // the contract's operation name
        std::string status;                           // the last status seen
        std::string elementId, action;                // empty: none
        bool ended = false;
    };
    using Notify = std::function<void(std::string_view method, const nlohmann::json& params)>;
    using EndSink = std::function<void(Pres::OperationId)>;       // called by flush(), after the events were sent
    using DetachSink = std::function<void()>;                     // called by detach()

    PresentationBridge(HostLog& log, UiDispatcher& dispatcher);
    void setSinks(Notify notify, EndSink onEnd, DetachSink onDetach);   // once, by HostMethods::bind

    void attach(Steinberg::Vst::IEditController* controller);     // FR-001, FR-002: adapter, supported(), negotiate(1)
    void detach();                                    // before the controller is released; see "Detach"
    [[nodiscard]] Support support() const noexcept;

    // One contract operation: the request document in, the response document out, unchanged (DS3).
    Outcome<nlohmann::json> invoke(std::string_view operation, const nlohmann::json& request);
    Outcome<nlohmann::json> schema();                 // FR-003: from the cache when it is valid
    Outcome<nlohmann::json> reset(const nlohmann::json& request); // FR-006: cancels what is unfinished, then resets
    Outcome<nlohmann::json> operationStatus(Pres::OperationId id);

    void editorRemoved();                             // FR-005: reads each unfinished record after a close
    void flush();                                     // FR-008: sends queued events, then reports ends
    [[nodiscard]] const Tracked* find(Pres::OperationId id) const noexcept;
};
}
```

**Attach.** `PluginSession` calls two hooks, set once by `HostApp`: `onInstanceReady(IEditController*)` at the end of
`setupInstance`, after the dump is published (`host/src/plugin_session.cpp:386-390`), and `beforeInstanceRelease()` as the
first statement of `releaseInstance` (`:393`). That covers load, `state.reset`, `state.apply`, unload and shutdown with two
lines, and the adapter dies on the UI thread before the controller (`presentation_host_adapter.h:28`).

1. Create the adapter. `supported()` false: `NoInterface`.
2. `setEventCallback(receiver)`.
3. `negotiatePresentationVersion` with major 1 only (`presentation_contract.h:41-44`). Refused: `UnsupportedApiVersion`, and
   the callback is cleared. A transport failure here is logged and treated as `NoInterface`.
4. None of these fails `plugin.load`.

**Detach.** Operation identifiers are unique per plugin instance only (`presentation-api.md:447-449`). They start at 1 again
in every new controller (`fixture-plugin/src/fixture_operation_tracker.h:35`,
`plugins/profundum/src/controller/presentation_service.h:78`). Every attempt makes a new instance in the same host session,
through `state.reset` (`src/engine/segment.ts:521`, `host/src/host_methods.cpp:569-582`). So nothing that is keyed by an
identifier may outlive its instance. `detach()` does, in this order:

1. clears the event callback, so that nothing new arrives;
2. calls `flush()`: the queued events of the old instance are sent, with their `dropped` count, and waits on operations that
   have ended are answered with their records;
3. calls `onDetach`, which is `failWaiters()`: every wait that is left ends with `presentation_transport_failed`;
4. clears all `Tracked` entries, the cached schema, the queue and the `dropped` count;
5. destroys the adapter. `support()` is then `Detached`.

A `flush` that was posted earlier finds an empty queue and does nothing. All of this is written before the answer to
`state.reset`, so the client never sees an old event after that answer.

**Invoke.** Uses `invokeRaw(operation, json)` (`presentation_host_adapter.h:62`) so that the document passes unchanged. The
answer is checked by the matching decoder (`presentation_wire_codec.h:55-63`) before it is returned.

| Outcome of `invokeRaw` | Host answer |
|---|---|
| document decodes, success or contract error | the document |
| `HostCallError::NotSupported`, or `support() != Supported` | `presentation_not_supported` |
| `TransportFailed`, or the document does not decode | `presentation_transport_failed` |

**Log.** Before each call: `log_.line("presentation_call", {{"operation", name}})`. `HostLog::line` adds the thread
(`host/src/host_log.cpp:37-48`). It writes only the file, not the `host.log` notification, so no schema changes.

**Events.** The receiver callback does three things and calls no operation (FR-007):

1. decodes the event; a `schema_changed` clears the cache;
2. marks a tracked operation as ended. An event can arrive before `invoke` returned its identifier; then an entry is
   created and `invoke` completes it;
3. copies the JSON into the queue (8192 entries, then a `dropped` count) and posts one `flush` when none is posted.

`flush` sends `presentation.events` in chunks of at most 512 and **only then** calls `onEnd` for each ended operation. Every
presentation request handler calls `flush` first too. So the client always sees an operation's events before the answer to
its wait. Section 3.12 relies on that order.

**Editor closed.** `PluginUiCalls` gains `void setRemovedObserver(std::function<void()>)`, called at the end of `removed()`.
Both ways to close pass there (`host/src/editor_window.cpp:325-339`). `editorRemoved()` reads `get_operation_status` of each
unfinished operation and ends it with that record.

**Tracking limit.** The bridge keeps the last 256 ended operations of the attached instance, as the plugin does. An older
identifier is answered by the plugin's own `get_operation_status`.

### 3.2 `host/src/presentation_methods.{h,cpp}` (FR-009 to FR-013)

```cpp
class PresentationMethods {
public:
    PresentationMethods(PresentationBridge& bridge, UiDispatcher& dispatcher);
    void bind(RpcServer& server) noexcept;
    // UI thread. nullopt: the request became a continuation (only presentation.waitForOperation).
    [[nodiscard]] std::optional<Outcome<nlohmann::json>> handle(const Request& request);
    void onOperationEnded(Pres::OperationId id);      // completes the waiters of id
    void pollOnIpc();                                 // IPC thread: reads earliestDeadlineNs_, posts expireWaiters()
    void expireWaiters();                             // UI thread: answers "timed_out" with the last status
    void failWaiters();                               // on detach: `presentation_transport_failed`
private:
    struct Waiter { nlohmann::json requestId; Pres::OperationId operation; std::int64_t deadlineNs; };
    std::vector<Waiter> waiters_;
    std::atomic<std::int64_t> earliestDeadlineNs_{INT64_MAX};
    std::atomic<bool> expiryPosted_{false};
};
```

`HostMethods::handleOnUi` routes every method that starts with `presentation.` here. `HostMethods::pollOnIpc` calls
`presentation_.pollOnIpc()` after `loop_.pollOnIpc()`; the IPC loop wakes every 2 ms.

**Wait (FR-011).** On the UI thread:

1. A tracked, ended operation: answer at once with its record.
2. An untracked identifier: `operationStatus(id)`. A record answers at once; the contract's `invalid_action_arguments` is
   returned unchanged as `outcome: "refused"`.
3. Otherwise `RpcServer::addPending` and a `Waiter`. The UI thread returns at once.
4. `onOperationEnded`, `expireWaiters` or `failWaiters` completes it through `completePending`. The last two and a shutdown
   (`answerAllPending`) cannot answer twice, because `completePending` answers by identifier once.

### 3.3 Other host files

| File | Change |
|---|---|
| `host/src/protocol.cpp:19-46` | 8 rows, `On::Ui`, `needsPlugin` true; the array grows to 34 |
| `host/src/errors.{h,cpp}` | `PresentationNotSupported` (-32021), `PresentationTransportFailed` (-32022). Both codes lie in JSON-RPC's range for implementation-defined server errors |
| `host/src/host_methods.{h,cpp}` | owns the bridge and the methods; `capabilities()` reports `{"rung", 2}` (`:259`) |
| `host/src/plugin_session.{h,cpp}` | the two instance hooks |
| `host/src/plugin_ui_calls.{h,cpp}` | `setRemovedObserver` |
| `host/CMakeLists.txt:28-45` | two sources; link `krate_presentation_vst3`; `KRATE_DEMO_HOST_VERSION="0.3.0"` |

The adapter boundary of section 2 becomes one more rule in `scanHostSources` of `host/tests/host-source-rules.test.mjs`:
`PresentationHostAdapter` is named in `presentation_bridge.h` and `presentation_bridge.cpp` only. The file has tests 1 to 8
today. A new test 9 is the rule's self-test with planted copies: one hit in `host_methods.cpp`, none in the two bridge
files, none in a comment. Test 1 also requires that both bridge files exist, so a rename cannot empty the rule.

### 3.4 JSON-RPC methods

All use the existing envelope (`jsonrpc`, `protocol: 1`, `id`, `method`, `params`). `Doc<x>` is a `$ref` to
`urn:krate-demo:presentation:v1:<x>#/$defs/request` or `/response`, never a copy.

| Method | `params` | `result` |
|---|---|---|
| `presentation.getSchema` | `{ request: Doc<get-presentation-schema> }` | `{ response: Doc<…> }` |
| `presentation.getState` | `{ request: Doc<get-presentation-state> }` | `{ response }` |
| `presentation.getCapabilities` | `{ request: Doc<get-presentation-capabilities> }` | `{ supported: true, response }` or `{ supported: false, reason: "no_interface" \| "unsupported_api_version" }` |
| `presentation.performAction` | `{ request: Doc<perform-presentation-action> }` | `{ response }` |
| `presentation.setState` | `{ request: Doc<set-presentation-state> }` | `{ response }` |
| `presentation.clearAllHighlights` | `{ request: Doc<clear-all-highlights> }` | `{ response }` |
| `presentation.resetState` | `{ request: Doc<reset-presentation-state> }` | `{ response }` |
| `presentation.waitForOperation` | `{ operationId, timeoutMs }` (1 to 60000) | see below |

```json
{ "oneOf": [
  { "type": "object", "additionalProperties": false, "required": ["outcome", "record"],
    "properties": { "outcome": { "enum": ["ended", "timed_out"] },
      "record": { "$ref": "urn:krate-demo:presentation:v1:get-operation-status#/$defs/response/oneOf/0" } } },
  { "type": "object", "additionalProperties": false, "required": ["outcome", "response"],
    "properties": { "outcome": { "const": "refused" },
      "response": { "$ref": "urn:krate-demo:presentation:v1:common#/$defs/errorResponseV1" } } } ] }
```

Notification `presentation.events`:

```json
{ "type": "object", "additionalProperties": false, "required": ["events"],
  "properties": {
    "events": { "type": "array", "maxItems": 512, "items": { "$ref": "urn:krate-demo:presentation:v1:event" } },
    "dropped": { "type": "integer", "minimum": 1 } } }
```

`events` may be empty only when `dropped` is present. A malformed `params` is `-32602` with its path, as today.

### 3.5 `src/host/` (FR-014, FR-015, FR-017)

New `src/host/presentation-types.ts` (types of the contract documents) and `src/host/presentation-api.ts`:

```ts
export interface ContractError {
  readonly code: ContractErrorCode;                 // the ten codes
  readonly message: string; readonly reason?: string; readonly elementId?: string; readonly action?: string;
  readonly expectedSchemaRevision?: number; readonly actualSchemaRevision?: number;
  readonly expectedSchemaGeneration?: number; readonly actualSchemaGeneration?: number;
}
/** The plugin answered. A host error is a rejection with HostAdapterError instead. */
export type PluginAnswer<T> = { readonly ok: true; readonly value: T } | { readonly ok: false; readonly error: ContractError };
export type CapabilitiesAnswer =
  | { readonly supported: true; readonly capabilities: PresentationCapabilities }
  | { readonly supported: false; readonly reason: 'no_interface' | 'unsupported_api_version' };
export type WaitAnswer =
  | { readonly outcome: 'ended' | 'timed_out'; readonly record: OperationRecord }
  | { readonly outcome: 'refused'; readonly error: ContractError };

export interface HostPresentationApi {
  readonly rung: 1 | 2;                             // from host.ready's capabilities
  readonly hostVersion: string;
  getSchema(): Promise<PluginAnswer<PresentationSchemaDocument>>;
  getState(elementIds?: readonly string[]): Promise<PluginAnswer<PresentationStateDocument>>;
  getCapabilities(): Promise<CapabilitiesAnswer>;
  performAction(request: ActionRequest): Promise<PluginAnswer<StartedOperation>>;
  setState(request: StateChangeRequest): Promise<PluginAnswer<StartedOperation>>;
  waitForOperation(operationId: number, timeoutMs: number): Promise<WaitAnswer>;
  clearAllHighlights(options?: OperationOptions): Promise<PluginAnswer<StartedOperation>>;
  resetState(options?: OperationOptions): Promise<PluginAnswer<StartedOperation>>;
}
```

- `HostAdapter` gains `readonly presentationApi: HostPresentationApi`. `HostPresentationPort` (`types.ts:292-303`) stays the
  window port.
- `HostEvent` gains `{ method: 'presentation.events'; params: { events: readonly PresentationEvent[]; dropped?: number } }`.
- `HostCapabilities.presentation.rung` becomes `1 | 2` (`types.ts:215`).
- `src/host/schemas.ts:24`: `CONTRACT_DIRS` gains `presentation`. Ajv resolves a `$ref` by the `$id` of an added schema and
  refuses the same `$id` twice, so the directory is added once per instance.
- `src/host/client.ts:54-62`: `requestTimeoutMs(method, timeouts, params)` returns `params.timeoutMs + timeouts.defaultMs`
  for `presentation.waitForOperation`. `presentation.resetState` and the rest keep the 2 s default: they only start an
  operation.
- With `rung: 1` every call rejects `HostAdapterError('unsupported', …, { rung: 2, answer: 'not_available', hostVersion })`
  and sends nothing.
- `src/host/protocol.ts:24-38` and `src/host/errors.ts:4`: the new names.

### 3.6 `src/presentation/index.ts` (FR-016, FR-017)

```ts
export interface PresentationAdapter {
  readonly rungs: { readonly 1: 'host'; readonly 2: 'plugin_api' | 'not_available'; readonly 3: 'refused'; readonly 4: 'refused' };
  /** Rung 2, or a rejection naming it. Never another rung. */
  readonly api: HostPresentationApi;
  /* the rung-1 operations stay as they are */
  requestRung(rung: 3 | 4): Promise<never>;
}
```

The loading of the plugin's own support (`getCapabilities().supported`) is the caller's question, not a rung. The engine
and the CLI use the adapter, not the host port, for presentation actions.

### 3.7 Metadata snapshot: `src/metadata/` (FR-018 to FR-020)

```ts
export interface SnapshotPresentation {               // types.ts
  readonly capabilities: PresentationCapabilities;    // the plugin's answer, unchanged
  readonly schema: PresentationSchemaDocument;        // the plugin's answer, unchanged
}
// Snapshot gains: readonly presentation?: SnapshotPresentation;
// presentation-check.ts (new, pure):
export function presentationProblems(p: SnapshotPresentation, snapshot: Snapshot): readonly { elementId?: string; text: string }[];
```

- `dumpSession` (`generate.ts:119-137`) also asks `presentationApi.getCapabilities()` and, when supported, `getSchema()`. No
  editor opens. A contract error or host error there ends the command as the existing host errors do.
- `presentationProblems` runs before anything is written. It checks: `presentationIntake` accepts the schema for the
  snapshot's plugin ID; the two documents name the same plugin; every parent exists; no cycle; exactly one default tab per
  tab group (tabs with the same parent); every `relatedParameters` entry is a parameter ID of the snapshot. Any problem
  throws `MetadataError('presentation_schema_invalid', …)`, one line per problem with the element ID.
- The host connection checks every answer against the contract and refuses a malformed schema first
  (`host_protocol_violation`, which ends the host). That error carries the refused answer (`data.refusedAnswer`), and
  `generate.ts` turns it into the same `presentation_schema_invalid` with the element ID (`presentation-refusal.ts`, which
  `presentation-check.ts` uses too).
- Elements keep the plugin's order. The document is canonicalised like the rest of the snapshot, so two generations are
  byte-equal.
- `diff.ts:12`: `ChangeEntity` gains `element`; lines come from the existing `byIdLines`.
- `src/cli/metadata.ts` prints `the plugin has no Presentation API: the snapshot has no presentation schema` when absent.
- `src/project/parts.ts` is not touched. The parts hash named members, so `presentation` changes no recording's staleness.

### 3.8 Validator: `src/validator/` (FR-021 to FR-026, FR-029, FR-068)

**New `presentation-state.ts`** (pure; used by the rules, the compiler, the tables, the pack and the engine):

```ts
export interface PresentationIndex {
  readonly byId: ReadonlyMap<string, PresentationElement>;
  ancestors(id: string): readonly string[];                    // nearest first
  tabGroup(id: string): readonly string[];                     // the tabs with the same parent, own included
  readonly defaultTabs: ReadonlySet<string>;
  readonly defaultExpanded: ReadonlyMap<string, boolean>;      // panels and sections that declare or can change it; absent default = false
  /** The page's tab with its ancestor tabs, outermost first; undefined when no tab shows the page (DS7). */
  pageTabs(pageId: string): readonly string[] | undefined;
}
export function indexSchema(schema: AcceptedPresentationSchema): PresentationIndex;

export interface ViewModel { readonly selected: ReadonlySet<string>; readonly expanded: ReadonlyMap<string, boolean> }
export function defaultView(index: PresentationIndex): ViewModel;
export function applyToView(index: PresentationIndex, view: ViewModel, step: ViewStep): ViewModel;
export function visibleIn(index: PresentationIndex, view: ViewModel, id: string): { readonly ok: true }
  | { readonly ok: false; readonly need: 'select_tab' | 'expand_panel'; readonly elementId: string };

export type ViewStep =
  | { readonly kind: 'select_page'; readonly tabs: readonly string[] }
  | { readonly kind: 'select'; readonly tab: string }
  | { readonly kind: 'expanded'; readonly elementId: string; readonly value: boolean }
  | { readonly kind: 'reset' };

export interface HighlightModel { /* element -> start, durationMs | null */ }
export function highlightsAt(model: HighlightModel, atMs: number): readonly string[];   // in order of start
```

**The walk** over one segment (`presentationFindings` in `semantic-host.ts`), in cursor order:

1. Start from `defaultView`. Apply `entry.pageId` (its tabs), then judge and apply `entry.panels`.
2. For each presentation action: the existing element checks first. Only an action with no finding is judged by
   `visibleIn` (`element_unavailable`), then by the highlight count (`too_many_highlights`), then applied to the view.
3. `select` of a tab is judged by its parent's visibility, not its own.
4. An `entry.panels` member is judged by tabs only. A collapsed outer panel does not refuse it.
5. An action that has a finding is not applied, so one mistake can give follow-up findings of the same kind but never a
   crash.

**Highlight count (FR-068).** A highlight started at `t` with duration `d` counts at `u` while `u <= t + d + settleMs`;
without `durationMs` it counts until removed. It is removed by `clear_highlight`, `clear_all_highlights`, a reset, and a tab
switch that hides its element. A new highlight of the same element replaces start and duration.
**Holds.** A hold at `h` lengthens a highlight when `t < h <= t + d` (`src/engine/compile.ts:127-143`) and moves later
actions by the same or a larger amount. So the distance between a highlight's end and any later action never shrinks: a
file accepted without holds is accepted with them. The 600000 ms cap only shortens. SC-035 tests this.

**Rules.** `rules.ts` goes from 56 to 58:

| Rule | Path | `allowed` |
|---|---|---|
| `element_unavailable` | the action's `/elementId`, `/pageId`, or `/entry/panels/<k>/elementId` | `{ values: [<the tab to select or panel to expand>] }` |
| `too_many_highlights` | the action's `/elementId` | `{ description: "at most N highlights at once; showing: a, b" }` |

`select_page` and `entry.pageId`: no tab for a known page gives `action_not_supported` at `/pageId`, with
`{ values: <pages that have a tab> }`, or a description when no page has one. `unknown_page` alone when the page does not
exist. `clear_all_highlights` without the capability `highlighting` is `unsupported_action` at `/action`.
`presentation_unavailable` also covers `select_page`, `entry.pageId` and `entry.panels` without a schema, and its hint reads:
"The snapshot has no presentation schema: it was made before Krate Demo stored one, or the plugin build has no Presentation
API. Run `krate-demo metadata` again with a build that has it, or remove the presentation actions." (PD8)

**Context and report.**

```ts
export interface ValidationContext { /* … */ readonly presentationSchema?: unknown; readonly presentationCapabilities?: unknown }
export interface ValidatedDemo { /* … */ readonly presentation: { readonly schema: AcceptedPresentationSchema;
  readonly maxHighlights: number | null; readonly capabilities: readonly string[] } | undefined }
```

- `src/cli/validation-inputs.ts:139` fills both members from `snapshot.presentation`. `validate`, stage 1 of `run` and
  `export-pack` get them that way.
- Capabilities that name another plugin than the schema refuse the intake. Without capabilities (a schema given alone by a
  test) the limit is `null` and `too_many_highlights` is not judged.
- `ValidationReport` gains the optional `presentationSchema { pluginId, schemaRevision, schemaGeneration }`.
- `host-profile.ts:14-28`: `presentationRung: 2`, `pageSelection: true`.

**Tables (`tables.ts`).** `tables(snapshot)` reads `snapshot.presentation` and adds:

```ts
readonly presentation: {
  readonly elements: readonly { readonly id: string; readonly type: string; readonly name: string;
    readonly description?: string; readonly parent?: string; readonly actions: readonly string[];
    readonly relatedParameters: readonly string[]; readonly default?: { readonly selected?: boolean; readonly expanded?: boolean } }[];
  readonly highlightStyles: readonly string[]; readonly maxHighlights: number | null;
};
```

`supported` follows FR-031: an element action when an element offers it, `clear_all_highlights` with the capability,
`reset_presentation_state` with any schema, `select_page` when a page has a tab.

### 3.9 Authoring pack: `src/authoring/` and `authoring/` (FR-027, FR-030 to FR-034)

- `catalog.ts`: `elements` (always written, `[]` without a schema), `highlightStyles` and `maxHighlights` (absent without
  one), copied from the tables.
- `complete.ts`: the lists `elements`, `elementActions`, `highlightStyles` and the value `maxHighlights`, both directions,
  with `default`, `type`, `parent` and `relatedParameters` compared as members.
- `examples.ts:31` `fileNameOf`: presentation kinds get `action-presentation-<action>.json`; `ACTION_NAME` accepts the new
  prefix. `select_page` already has its name.
- New `fittingExamples(examples, catalog)`: without a schema it drops every example that uses `select_page`,
  `presentation`, `entry.pageId` or `entry.panels`. It runs before `checkExamples`, so the coverage rule sees the same set
  that is exported (DS11).
- `build-pack.ts` passes schema and capabilities in the validation context and returns the size of `catalog.json` with and
  without `elements`; `src/cli/export-pack.ts` prints both, and `the snapshot has no presentation schema: the pack lists no
  element and no presentation example` when there is none.
- `authoring/examples/profundum/`: `action-select_page.json`, `action-presentation-{select,open,close,highlight,
  clear_highlight,show_tooltip,hide_tooltip,clear_all_highlights,reset_presentation_state}.json` and
  `walkthrough-presentation.json`. `walkthrough.json` stays as it is: it is the version without presentation actions.
- `FORMAT.md` and `AUTHORING.md`: section 4.4.

### 3.10 `src/engine/compile.ts` and `pieces.ts` (FR-021, FR-022, FR-044)

```ts
export interface LiveAction { /* … */ readonly pageTabs?: readonly string[] }        // select_page: outermost first
export interface CompiledSegment { readonly entry: { /* … */
  readonly page?: { readonly pageId: string; readonly tabs: readonly string[] };
  readonly panels?: readonly { readonly elementId: string; readonly expanded: boolean }[] } }
export interface CompiledDemo { /* … */ readonly presentation: ValidatedDemo['presentation'] }
```

`compile` resolves pages through `indexSchema` of the validated schema. A page without tabs there is an invariant error,
because the validator refused it.

**Two lists, two uses.** One exported helper `blockingActions(seg)` gives the must-complete live actions.

| Question | List |
|---|---|
| Where does `cutPieces` (`pieces.ts:109-142`) cut, and which piece number does a fixed-time action get from `Attempt.#pieceOf` (`segment.ts:1116-1121`)? | `blockingActions(seg)` in both, so they cannot drift |
| Which actions have **no** piece (`#pieceOf` returns null)? | all of `seg.liveActions`, concurrent ones included. `#liveIndices` (`segment.ts:420`) stays the full list |

With a piece number a highlight would be treated as an uploaded item: announced by `#upload` (`:631-636`), ended by
`#observeEnds` (`:732-739`), and reported `ok` by `#statusOf` (`:1133-1140`) although it was never issued. With null,
`action_started` of a concurrent action is emitted once, at its issue, and one that was never issued is logged `not_run`.

### 3.11 `src/engine/run.ts` (FR-035, FR-050, FR-052)

Step 10 becomes a function that the retry loop can call again:

```ts
/** Live schema and capabilities, validation, narration, compile and report. */
async function stage2(session: SessionHandle): Promise<{ readonly ok: true } | { readonly stop: RunStop }>;
// RunContext gains:
readonly revalidate: (session: SessionHandle) => Promise<{ readonly ok: true } | { readonly stop: RunStop }>;
```

1. `getCapabilities()`; when supported, `getSchema()`. Not supported or rung 1: both context members are `undefined`, so a
   file with presentation actions is refused here and a file without any runs (FR-039).
2. When the stored schema exists and differs from the live one in revision, generation or canonical content, warn
   `presentation_schema_differs`, naming both revisions. Once per run.
3. Validate, plan narration, compile, record the report, as today.

`runSegmentWithRetries` calls `revalidate` before an attempt when the last failure carried `schema_revision_mismatch`, or when
the session saw `schema_changed` since the last stage 2, also between two segments. It first calls
`host.resetToKnownState()`: `schemaGeneration` counts within one plugin instance and starts at 1 in each new one
(`presentation-api.md`, "Stability"), and the next attempt makes a new instance by its own reset. So the identity that is
validated must be that of a fresh instance (PD22). `{ kind: 'validation' }` ends the run with exit code 1. The segment is
read from `ctx.compiled` at the start of every attempt.

### 3.12 `src/engine/presentation.ts` (new; FR-036 to FR-047, FR-069)

```ts
/** What the plugin reported, kept current by events between queries. */
export class PresentationTracker {
  constructor(index: PresentationIndex, state: PresentationStateDocument);
  /** `dropped`: the notification's count of events that never arrived. Above 0 it sets `needsResync`. */
  onEvents(events: readonly PresentationEvent[], at: { readonly ms: number }, dropped?: number): void;
  readonly needsResync: boolean;
  /** Takes a full state after dropped events. `running`: the operations that are not settled yet. */
  resync(state: PresentationStateDocument, running: readonly number[]): void;
  /** True when an event of the operation was about an element visible before or after it (FR-046). */
  changedVisibly(operationId: number): boolean;
  takeUnexpected(): readonly { readonly elementId: string; readonly properties: readonly string[];      // FR-069
    readonly count: number; readonly firstMs: number; readonly lastMs: number }[];
  expectExpiry(elementId: string, notBeforeMs: number): void;
}
export type StepName = 'open_editor' | 'discover_schema' | 'query_state' | 'clear_highlights' | 'close_popups'
  | 'select_page' | 'set_panels' | 'verify';
export interface StepResult { readonly name: StepName; readonly at: string | null; readonly detail?: string;
  readonly result: 'ok' | 'failed' | 'not_requested' | 'not_supported' | 'not_reached' }

export async function runInitialSteps(io: PresentationIo, seg: CompiledSegment): Promise<InitialState>;   // steps 2-8
export function issueAction(io: PresentationIo, a: LiveAction, timeoutMs: number): RunningAction;
export function expectedState(index: PresentationIndex, a: LiveAction): (s: PresentationStateDocument) => string | null;
export function restoreRequests(index: PresentationIndex, captured: PresentationStateDocument): readonly StateChangeRequest[];
export async function resetAndRestore(io: PresentationIo, captured: PresentationStateDocument | null): Promise<ResetResult>;
```

`PresentationIo` is `{ api, index, identity, clock, sampleNow(): Promise<number> }`. `sampleNow` is `host.stats()`.

**Steps 2 to 8** (step 1 is the existing `openEditor`, `segment.ts:558-573`). Every changing request carries
`schemaRevision` and `schemaGeneration`. Each operation is waited for with 5000 ms. A failure stops the attempt with
`entry_state_failed`, the step's name in the message, and this path:

| Step | Path |
|---|---|
| 2, 3, 4, 5, 8 | `/segments/<i>` |
| 6 | `/segments/<i>/entry/pageId` |
| 7 | `/segments/<i>/entry/panels/<k>` of the first change that was not applied |

Each of these failures carries a `contractError`, by which section 3.13 judges the retry (FR-038, FR-050):

| Steps | Cause | `contractError` |
|---|---|---|
| 2 | the identity (plugin ID, revision or generation) is not the validated one, or the plugin no longer offers the API | `schema_revision_mismatch` |
| 2 to 8 | contract error in the first answer or in the operation's record | the plugin's code and reason |
| 6, 7 | a change that was not applied | the code of that change's own error, else the record's |
| 4 to 7 | not ended after 5000 ms | `action_execution_failed`, reason `completed_late` |
| 8 | the state disagrees | `action_execution_failed`, reason `state_disagrees` |
| 2 to 8 | `presentation_transport_failed` | `action_execution_failed`, reason `transport_failed` |

In the finding, `presentation.action` is then the contract operation that the step ran, for example
`set_presentation_state`. A host that is gone or hangs stays `host_failed`, as today.

**Issue and confirmation** of one action:

1. `performAction`, `setState` (for `select_page`: `pageTabs` in one request), `clearAllHighlights` or `resetState`.
2. `waitForOperation`, also when the first answer is already terminal. The answer comes after the operation's events.
3. `sampleNow()`: this is the completion sample.
4. Must-complete only: `getState` for the elements concerned (reset: all) and `expectedState`.

A failure of an action is one of these, all with the action's path:

| Cause | `contractError` |
|---|---|
| contract error in the first answer or in the record | the plugin's code and reason |
| completed, but after its limit | `action_execution_failed`, reason `completed_late` |
| not ended at its limit | `action_execution_failed`, reason `completed_late` |
| issued more than 50 ms late, or no time left at the issue | `action_execution_failed`, reason `issued_late` |
| `completed`, but the state disagrees | `action_execution_failed`, reason `state_disagrees` |
| `presentation_transport_failed` | `action_execution_failed`, reason `transport_failed` |

The four reasons are the engine's own. They keep the contract's grammar for a reason and are listed in `FORMAT.md`.

**The poll loop** (`segment.ts:640-729`) keeps its shape: one look at least every 10 ms. New state:

```ts
blocking: Running | null;            // the one must-complete action in flight (load_preset or presentation)
concurrent: Running[];               // issued, not ended
releaseSample: number;               // the success sample of the last must-complete action
```

Per look, after the existing checks and the resync below ("Dropped events"):

1. Settle `blocking`: on success upload the next piece, as today. On failure or past its limit, fail.
2. Settle each `concurrent`: remove it when it completed at most 300 ms after its issue; else fail.
3. Issue actions in file order while the next one is due:
   - **must-complete**: only when `blocking` is null. A `reset_presentation_state` also needs `concurrent` to be empty.
   - **concurrent**: only when `blocking` is null. Due at `max(own sample, releaseSample)`.
     `action_started` is emitted here, at the issue.
   - Lateness counts from the due sample. For a reset that waited, the due sample is the end of the last concurrent action;
     its deadline stays its own time plus 300 ms, and `timeoutMs` is what is left of it.
4. The loop ends when every live action is settled and the content end is reached.

`load_preset` runs through the same path with no state check; its messages and its category without `contractError` stay.

**Finish.** Markers take the success sample of the last must-complete action before them, as today (`segment.ts:747-757`).
`contentEndSample` is the later of the segment end and the last marker. `visibleChanges` gets one entry per action with
`changedVisibly`: the issue sample, or the content end when the issue came at most 50 ms after it, or no entry when later.

**Unexpected changes (FR-069).** An event without `operationId` that changes one of the six properties against the tracked
state is unexpected. The attempt gives one warning per element, at its end. The message names the element, the properties, how
many changes there were, and the time of the first and of the last in the segment (PD21). So a second change is reported, and
someone who drags a scroll bar does not cause hundreds of warnings. Not unexpected are a `visible` or `available` flip alone,
and the removal of a timed highlight no earlier than `durationMs` after its issue. An earlier removal is unexpected.

**Dropped events (FR-008).** The tracker starts from the state of step 8. A later `presentation.events` with `dropped` leaves
it stale. The next look of the poll loop then calls `getState()` for all elements once, before it settles anything, and gives
the answer to `resync`:

- The tracked state becomes the queried one.
- `changedVisibly` becomes true for every operation that is not settled yet, when the two states differ on an element that is
  `visible` before or after. An entry too many is still checked against the picture; one too few would hide a failure.
- Differences give no `presentation_changed_unexpectedly`, because their cause is not known. The attempt gets the warning
  `presentation_events_dropped` with the count instead, so the gap leaves a sign.
- After an error answer the next look asks again. Operation ends are not affected: the bridge tracks them before the queue.

**Closed editor.** On `editor.closed` the attempt sets its editor flag to closed. When the capture ends the take with
`window_closed` and a presentation action is unfinished, the attempt waits at most 300 ms for that action's record. The
record (`operation_cancelled`, `editor_closed`) becomes the failure (PD13).

### 3.13 `segment.ts`, `cleanup.ts`, `categories.ts`, `failure.ts` (FR-048 to FR-051)

```ts
// categories.ts
export type SegmentFailure = … & { readonly contractError?: { readonly code: ContractErrorCode; readonly reason?: string };
  readonly presentation?: { readonly action: string; readonly elementId?: string } };
export type RetryVerdict = 'retry' | 'retry_once_per_code' | 'revalidate_then_retry' | 'never';
export function retryVerdictOf(f: SegmentFailure): RetryVerdict;
```

| `contractError.code` | Verdict |
|---|---|
| `action_execution_failed`, `operation_timeout`, `editor_unavailable` | `retry_once_per_code` |
| `schema_revision_mismatch` | `revalidate_then_retry`, also once |
| `unknown_element`, `unsupported_action`, `invalid_action_arguments`, `element_unavailable`, `operation_cancelled`, `unsupported_api_version` | `never` |
| none (reset, preset, parameter, editor, capture, host) | today's `retryClassOf` |

`runSegmentWithRetries` keeps a set of codes already retried for the segment. Every further attempt adds to the one
`retriesUsed` counter (`segment.ts:1285`), so `retries: 0` repeats nothing. The verdict depends on the code, not on the
category: `entry_state_failed` with a code is judged like `action_failed` with that code. When a `schema_revision_mismatch`
finds no retry left, the segment fails and the next segment starts with a revalidation.

**Cleanup order** on failure: schedule cleared, notes released, capture stopped, processing stopped, **presentation reset**,
editor closed, state reset. The first two still go out in one turn (`cleanup.ts:61-65`). On success `#resetPresentation()`
runs right before `#closeEditor()`.

`resetAndRestore`: `resetState` and wait; with the capability `state_restoration`, the restore requests; `getState` as
`restoredState`; compare `selected` and `expanded` with `capturedState`.

| `presentationReset` | When |
|---|---|
| `not_applicable` (the constant of today) | no API |
| `skipped` | host or editor gone, or the editor never opened |
| `ok` | the state after it equals the captured one, or nothing was captured |
| `failed` | anything else. Warning `presentation_reset_failed`; the recording stays valid; the session is aborted after the promotion (`#abortAfterPromotion`, `segment.ts:791`), or at once in a failure cleanup |

`restoreRequests` puts the ancestor tabs of each hidden panel before the change on it, splits at 64 changes, and ends with
the captured selections.

**Findings.** `failureOutcome` keeps its signature. `Attempt.#findings()` adds the optional member
`presentation { action, elementId?, errorCode, reason? }`, the plugin's message and a hint per code. `ruleId` stays
`action_failed` or `entry_state_failed`. The run report (`src/cli/run-command.ts` `findingLines`) prints the member as the
lines `action:`, `element:` and `error: <code>[: <reason>]` after `value:`.

### 3.14 `src/cli/presentation.ts` and `usage.ts` (FR-054 to FR-057, FR-070)

```
krate-demo presentation <operation> <projectDir> --host <krate_demo_host.exe>
  [--element <id>] [--action <action>] [--style <style>] [--duration-ms <n>] [--timeout-ms <n>] [--hold-ms <n>]
  [--change <element>:<property>=<true|false>]... [--operation-id <id>] [--before <step>]...
```

| Operation | Options it takes beyond `--timeout-ms` and `--before` |
|---|---|
| `perform_presentation_action` | `--element`, `--action` (both required), `--style`, `--duration-ms`, `--hold-ms` |
| `set_presentation_state` | `--change` (1 to 64), `--hold-ms` |
| `get_presentation_state` | `--element` (optional), `--hold-ms` |
| `clear_all_highlights`, `reset_presentation_state` | `--hold-ms` |
| `wait_for_presentation_operation` | `--operation-id`, or the last `--before` step; `--hold-ms` when an editor is open |
| `get_presentation_schema`, `get_presentation_capabilities` | none |

An option that does not fit the operation is wrong usage. A `--before` step always opens the editor.

Order of work:

1. Parse. Wrong usage: exit 2, with the list of the eight for an unknown operation.
2. Open the project, `requireCurrentInputs`, `readLockState`. A failure or a live lock: exit 6.
3. When an editor is needed: read `run-configuration.json`. Missing, or no `seeds` member: exit 2, no host started.
4. Start a session in a new directory under `os.tmpdir()`, with `seeds` and `zoomSeed`. The directory is removed at the end;
   after a host failure it is kept and named on stderr.
5. Open the editor when needed. Run and wait for each `--before` step. Run the operation, wait, hold, reset when something
   changed, shut down.
6. Print one JSON document and exit.

```ts
interface PresentationOutput {                       // stdout, canonical JSON
  readonly schemaVersion: 1; readonly operation: string;
  readonly before: readonly { readonly step: string; readonly answer: unknown; readonly record?: OperationRecord }[];
  readonly answer: unknown;                          // the first answer: a contract document, or { supported: false, reason }
  readonly record?: OperationRecord; readonly timedOut?: true;
}
```

SIGINT follows the existing pattern: the host is asked to stop, exit 5.

### 3.15 Fixture plugin: `fixture-plugin/src/` and its sidecar (FR-058 to FR-060)

| Element | Type | Parent | Actions | Default |
|---|---|---|---|---|
| `controls.tone_panel` | panel | `main.controls_tab` | `expand`, `collapse`, `highlight`, `clear_highlight` | `expanded: false` |
| `about.scroll_area` | scroll_container | `main.about_tab` | `highlight`, `clear_highlight` | none |
| `about.notes_region` | region | `about.scroll_area` | `scroll_to`, `highlight`, `clear_highlight` | none |

- Plugin ID `fixture` (probe variant `fixture_probe`); `relatedParameter = "output.gain"`;
  `kFixtureSchemaRevision = 2` (`fixture_ids.h:32`); capabilities `panel_expansion` and `scroll_to_element`.
- `FixtureViewHost` gains `setPanelExpanded(bool)`, `scrollRegionIntoView()`, `resetScroll()`. `FixtureViewState` gains
  `panelExpanded`, `panelRegionVisible`, `regionInView` and `scrollVertical`. The header says "Frozen" for Phase 3; this phase
  is its next owner and changes the comment.
- The panel and the scroll area are built in code in `fixture_controller.cpp`, inside the two existing `FixtureTabPage`
  views (`fixture_overlays.h:63`), with `VSTGUI::CScrollView`. No `editor.uidesc` changes: the two uidesc files are
  compared by `fixture-plugin/tests/fixture-isolation.test.mjs`.
- `propertyApplies` (`fixture_provider.cpp:181-190`): `Open` on a popup only. `applyProperty` and `changeForAction` learn
  `Expanded` and `ScrollTo`. The reset collapses the panel and scrolls back. `buildState` reports `expanded` and
  `scrollFraction`.
- `sameState` compares `scrollFraction` by value, so a scroll emits its state event.

**Sidecar (FR-059).** In `tests/fixtures/metadata/fixture-sidecar.json` two pages replace `page.main`:

```json
"pages": [
  { "id": "main.controls_tab", "name": "Controls", "parameterIds": ["output.gain", "output.bypass"],
    "description": "The gain and bypass controls.", "documentationSectionIds": ["controls-page"] },
  { "id": "main.about_tab", "name": "About", "parameterIds": [],
    "description": "Text about the fixture. It has no parameter.", "documentationSectionIds": ["about-page"] } ]
```

- `page` of both parameters becomes `main.controls_tab`. A page without parameters is valid: the schema sets no minimum
  (`contracts/plugin-metadata/authoring-view.schema.json:163`).
- `relatedPageIds` of `feature.output` becomes `["main.controls_tab"]`, because the feature is about those two parameters.
- Neither page has a `parentPageId`: both tabs are at the top level. The names equal the tabs' labels
  (`fixture_provider.cpp:91-92`).

### 3.16 Error model

| Where | Failure | Seen as |
|---|---|---|
| plugin refuses or fails an operation | contract error document | a value (`PluginAnswer`, `OperationRecord`) |
| plugin without the API | `presentation_not_supported`; `getCapabilities` answers `supported: false` | run: `not_supported` steps; CLI exit 1 (capabilities: 0) |
| no valid document | `presentation_transport_failed` | engine reason `transport_failed`; CLI exit 4 |
| host gone, or a request without an answer | existing `host_crashed`, `host_hung` | `host_failed`, as today |
| initial state not reached | `entry_state_failed` with step, path and code | retried by section 3.13 |
| action fails | `action_failed` with path, element, action, code | retried by section 3.13 |
| live schema refuses the file | validation failure | run exit 1, nothing recorded |
| schema breaks FR-019 | `presentation_schema_invalid` | `metadata` refuses, nothing written |

---

## 4. Contracts

### 4.1 Overview

| Schema | Version | Change | Version checked at |
|---|---|---|---|
| `contracts/host-protocol/` | 1 | 9 new files, `common`, `host-capabilities`, `host-ready`, lock | `host.ready`; rung in `host.capabilities` |
| `contracts/presentation/` | 1.0 | none | `presentation-intake.ts:58-64`; bridge negotiation |
| `contracts/plugin-metadata/plugin-metadata.schema.json` | 1 | optional `presentation` | `readSnapshot`, `readOldSnapshot` (`diff.ts:42`) |
| `contracts/demo-file/demo-file.schema.json` | 1 | optional `entry.pageId`, `entry.panels` | gate intake (`gate.ts`, `SCHEMA_VERSION`) |
| `contracts/validation-report/` | 1 | optional `presentationSchema` | its reader, `schemaVersion` |
| `contracts/catalog/catalog.schema.json` | 1 | optional `elements`, `highlightStyles`, `maxHighlights` | `validateCatalogShape`; the author |
| `contracts/execution/execution-log.schema.json`, `run-record.schema.json` | 1 | see 4.5 | `readExecutionLog`, run-record reader |

Every schema stays closed. Every new member is optional. Each changed schema gets valid and invalid fixtures, and a "written
before Phase 12" valid fixture stays valid.

### 4.2 Host protocol

- New: `presentation-getSchema`, `-getState`, `-getCapabilities`, `-performAction`, `-setState`, `-waitForOperation`,
  `-clearAllHighlights`, `-resetState`, `-events` (`.schema.json`).
- `common.schema.json`: 8 method names, 8 `request` branches, `error_presentation_not_supported` and
  `error_presentation_transport_failed` in `errorObject`.
- `host-capabilities.schema.json`: `methods` `minItems` 26, `maxItems` 34; `presentation.rung` `enum: [1, 2]`.
- `host-ready.schema.json`: the same two changes in its own copy, and the 8 names in its own `$defs.methodName`. Without them
  the first line of the new host is refused. `host-heartbeat.schema.json:13` refers to that list, so `uiBusyWith` may name
  the new methods without an edit there.
- Fixtures of both schemas: today's answers (26 methods, rung 1) stay valid; new valid ones have 34 methods and rung 2; new
  invalid ones have rung 3.
- The contract test compares the name list of `common` with its own; it now does so for `host-ready` too, so the two copies
  cannot drift.
- `host-protocol.lock.json` lists 34 methods and 11 notifications.
- `host-protocol-contract.test.mjs` loads the presentation schemas as well.

### 4.3 Snapshot, report, catalog

```json
"presentation": { "type": "object", "additionalProperties": false, "required": ["capabilities", "schema"],
  "properties": {
    "capabilities": { "$ref": "urn:krate-demo:presentation:v1:get-presentation-capabilities#/$defs/response" },
    "schema": { "$ref": "urn:krate-demo:presentation:v1:get-presentation-schema#/$defs/response" } } }
```

An error response passes this shape, so `presentation-check.ts` and the intake refuse it by name. The loaders that compile
the snapshot schema (`src/metadata/schemas.ts`, the contract test) add the presentation schemas. The catalog keeps its own
closed `$defs/element`, because its member names differ (`name`, not `label`) and the pack must stand alone.

### 4.4 Demo file and `FORMAT.md` (one step)

```json
"pageId": { "$ref": "#/$defs/catalogId" },
"panels": { "type": "array", "minItems": 1, "maxItems": 64,
  "items": { "type": "object", "additionalProperties": false, "required": ["elementId", "expanded"],
    "properties": { "elementId": { "$ref": "urn:krate-demo:presentation:v1:common#/$defs/elementId" },
      "expanded": { "type": "boolean" } } } }
```

Both `$ref` targets are already used by this schema (`demo-file.schema.json:51`, `:228`). "Each element at most once" is
checked by the validator as `duplicate_id` at the second member, because JSON Schema cannot say it for one member. The
trigger text of that rule (`src/validator/rules.ts:194`) names the new case, and `FORMAT.md` with it.

In the **same step** as the schema, the rules and the bundled schema of the pack:

| `authoring/FORMAT.md` | Edit |
|---|---|
| segment `entry` | the two members, the default page and panels, the start-page limit |
| `select_page` (:573-582) | "Shows a page"; the difference from `presentation: select`; a worked example |
| `presentation` (:584-605) | one worked example per element action (10) and element-less action (2); `scroll_to` before `highlight` |
| Timeline, timing classes (:647-672) | the two waits of DS8, the end of a segment (DS12), what "completed" means per action |
| Waits and settling (:738-748) | unchanged rule, one sentence on the reset after a highlight |
| Failed actions (:750-768) | the new causes of `action_failed` and `entry_state_failed`, the error code and the four engine reasons |
| rules table | the two rules; the new text of `presentation_unavailable` and `action_not_supported` |
| Report illustrations | the `select_page` illustration is replaced; `presentation_unavailable` keeps its context without a schema |

**Examples that must validate in that step:** every `<!-- example -->` of `FORMAT.md`, the 10 files of
`tests/fixtures/authoring/examples/example_synth/`, the 10 existing Profundum examples, `authoring/` pack tests, and every
`accept.json`. `AUTHORING.md` gains "Reading the elements".

The 12 presentation examples need a richer schema than the example's. They use a new document set
`tests/fixtures/demo-files/example/presentation/{schema,capabilities}.json`: tabs `page.main` (default) and `page.filter`,
the nested `main.filter_tab`, `filter.cutoff_control`, a popup, a tooltip, a panel, a scroll container with a region.

### 4.5 Execution log and run record

```json
"presentation": { "type": "object", "additionalProperties": false, "required": ["steps"],
  "properties": {
    "schema": { "$ref": "#/$defs/presentationIdentity" },
    "steps": { "type": "array", "minItems": 8, "maxItems": 8, "items": { "$ref": "#/$defs/presentationStep" } },
    "capturedState": { "$ref": "#/$defs/presentationView" },
    "verifiedState": { "$ref": "#/$defs/presentationView" },
    "restoredState": { "$ref": "#/$defs/presentationView" } } }
```

- `presentationView`: `{ "selected": [ids, sorted], "expanded": { "<id>": boolean } }`.
- `action.live` gains the optional `presentation { elementId?, operationId, status, completedAt?, checkedState?, error? }`.
  `checkedState` holds the queried properties of the elements concerned, `scrollFraction` of the container included.
- `cleanup.presentationReset` is `oneOf` the constant `"not_applicable"` or a `cleanupStep`. The run record holds the same
  copy, and the existing contract test compares the two.
- `runTimeFinding` gains the optional `presentation { action, elementId?, errorCode, reason? }`.
- Warning names: `presentation_changed_unexpectedly`, `presentation_schema_differs`, `presentation_reset_failed`,
  `presentation_events_dropped`.
- `execution-log.ts` `DETERMINISTIC_VIEW_EXCLUSIONS` gains step times, `operationId` and `completedAt`.

---

## 5. Dependencies

**No new dependency of any kind.** `package.json` and both lockfiles stay byte-equal.

| Used | Version | Verified against |
|---|---|---|
| JSON-RPC 2.0 (codes -32000 to -32099 are free for server errors) | 2.0 | https://www.jsonrpc.org/specification |
| Ajv, `$ref` by `$id`, `addSchema` | 8.20.0 (`package.json`) | https://ajv.js.org/guide/combining-schemas.html |
| Node `util.parseArgs` with `multiple: true` | `^24.12.0` | already used so: `src/cli/usage.ts:110`; its error codes are measured in that file's header |
| TypeScript 6.0.3, vitest 5.1.2, vite 8.4.4, eslint 10.17.0, typescript-eslint 8.76.0, @types/node 24.19.5 | pinned | `package.json` |
| Presentation host adapter and wire codec | repo | `plugins/shared/src/presentation/vst3/presentation_host_adapter.h:24-73`, `presentation_wire_codec.h:23-64` |
| Its library target `krate_presentation_vst3` | repo | `plugins/shared/CMakeLists.txt:189-199` |
| nlohmann_json, Catch2, VST3 SDK hosting | as linked today | `host/CMakeLists.txt`, `host/tests/CMakeLists.txt` |
| `VSTGUI::CScrollView` (fixture only) | vendored | `extern/vst3sdk/vstgui4/vstgui/lib/cscrollview.h`; the task reads its constructor and `makeRectVisible` before use (`:37`, `:86`) |
| FFmpeg ddagrab | as Phase 9 | lane C12 only, unchanged configuration |

No model SDK, no speech SDK, no MCP library.

---

## 6. Safety design

- **Loading.** Every plugin by explicit path from `build/krate-demo-probes`; the OFF bundle of SC-027 from
  `build/windows-x64-release`. `host/src/module_path_guard.cpp` stays in force. No system VST3 folder.
- **Settings.** The host process already runs with `APPDATA` and `USERPROFILE` in its session directory
  (`src/host/types.ts:293-294`). In-process C++ editor cases use `ScopedSettingsDirRedirect`
  (`tests/test_helpers/scoped_settings_dir.h`) with `ScopedUserProfile`, as `host/tests/settings_test.cpp:98-128`.
- **No network.** Every session that opens a product editor carries the seed of the run configuration. The `presentation`
  command refuses without a `seeds` member. The snapshot of FR-067 opens no editor but gets the seeded profile anyway.
- **Files.** Tests write to temporary directories. Lanes write records to `specs/krate-demo-phase12/evidence/records/` and
  media to `F:/tmp/krate-demo-phase12/`. The `presentation` command writes nothing into the project.
- **Stop order.** Section 3.13. Notes are released before the presentation reset, so a hanging presentation call cannot keep
  one sounding. A host that does not answer within the request timeout is killed, as today.
- **Wait.** A waiting request blocks no thread. A 60 s wait does not trip the client's timeout (FR-015) or the heartbeat.
- **Audio thread.** No line of `process_loop.cpp`, `schedule.cpp`, `mirror.cpp` or `writer_thread.cpp` changes.
- **Input.** Nothing generates a click, key or mouse move. Hidden window cases send `WM_CLOSE` to their own window.
- **Untrusted text.** Labels and messages are length-checked by the contract's schemas, written as JSON strings, and never
  used in a path or a command.
- **Never in a local gate:** a product bundle target build, pluginval, a recorder, a real window, `gen-screenshots.js`,
  ProgramData, the user's settings, installed plugins, WSL. The one older case that opens a window is left out of the
  agents' gate by name (section 8.4).

---

## 7. Test plan

Lanes: **O** orchestrator (`npm test`, `npm run test:contracts`), **N** native (`node tools/run-gate.js --share 4 …`), **T**
tooling (`node …` checks), **B12**, **C12** (section 10), **CI**.

### 7.1 Helpers and fixtures

| File | Purpose |
|---|---|
| `tests/helpers/fake-presentation.ts` | A scripted plugin behind the fake host: schema, state, operations on the fake clock, events, per-operation delay, failure, state that disagrees |
| `tests/helpers/demo-files.ts` | `CONTEXT_MEMBERS` gains `presentationCapabilities` |
| `tests/fixtures/demo-files/rules/{element_unavailable,too_many_highlights}/` | accept, reject, expect, context, reject.txt |
| `tests/fixtures/demo-files/example/show-filter-cutoff.json` | FR-028 |
| `tests/fixtures/demo-files/example/presentation/` | section 4.4 |
| `tests/fixtures/demo-files/example/spanning-actions.json` | Engine fixture for SC-017, validated with the document set above. A ramp, a sweep and a chord run from 0 to 4000 ms. While all three run: `select` of `page.filter`, `select` of `main.filter_tab`, `highlight` of `filter.cutoff_control`, `reset_presentation_state`. A `wait` of at least `settleMs` and one more note or instant set follow each must-complete action, so every piece carries something |
| `tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json` | FR-067, hash in the README |
| `tests/fixtures/authoring/examples/fixture/` | the pack examples of the fixture plugin (SC-012) |
| `host/tests/test_double_plugin.{h,cpp}` | `TestDoubleOptions::presentation` (absent, refuses major 1, scripted) and `TestDoublePresentation`: answers, events, and a record of `{operation, thread}` per call. Every scripted document passes the wire decoder, except the one planted for SC-005 |
| `host/tests/host_test_support.{h,cpp}` | `loadFixtureCore()`: an in-process factory over `krate_demo_fixture_core` that keeps the newest controller (`state.reset` makes another one), so a case sets `FixtureTestSeams` through `FixtureTestAccess`; `HeadlessEditor` (attach and remove through `PluginUiCalls`) |

### 7.2 Success criteria

| SC | File: test names | Assertion | Lane |
|---|---|---|---|
| 001 | `host/tests/presentation_test.cpp`: `KrateDemoHost_PresentationDiscoversSchema`, `KrateDemoHost_PresentationSchemaCache` | 8 fixture elements without an editor; call counts 0, then 1 after `schema_changed`, `state.reset`, unload and load | N |
| 002 | same: `KrateDemoHost_PresentationEightOperations`, `KrateDemoHost_PresentationNeedsEditor`, `KrateDemoHost_PresentationTextIsSemantic` | each method; `editor_unavailable`; unchanged `unknown_element` document; a scanner over every captured line, with planted addresses found | N |
| 003 | `host/tests/presentation_wait_test.cpp`: `KrateDemoHost_PresentationWaitEnds`, `…WaitKeepsAnswering`, `…WaitTimesOut`, `…WaitEditorClosed`, `…WaitUnknownAndEnded`, `…WaitAfterStateReset`, `…ResetCancelsUnfinished` | order of replies on the in-memory transport; status after a time-out; 1, 0 and 0 cancels. The 50 ms wait asserts the outcome, not the time. `…WaitAfterStateReset` (fixture core): one operation ends, a second is held open and waited for; `state.reset` ends that wait with `presentation_transport_failed`. The first operation of the new instance is held open by a delay of 60 s. It has the same identifier as the first of the old one (asserted, else the case proves nothing), and a 1 ms wait on it answers `timed_out` with a status that is not an end status | N |
| 003 window | `host/tests/presentation_window_test.cpp`: `KrateDemoHostWindow_PresentationEditorClosed` (sections `editor.close`, `WM_CLOSE`) `[.][krate-demo-host-window]` | spec text | C12 |
| 004 | `presentation_test.cpp`: `KrateDemoHost_PresentationEventBatches`, `…EventOverflow`, `…NoCallFromEvent` | 5000 in order, chunks at most 512; 8192 and `dropped` 808; the double sees no call while delivering | N |
| 005 | same: `KrateDemoHost_PresentationNotSupported`, `…UnsupportedVersion`, `…BadDocument` | results and error names | N |
| 006 | `host/tests/presentation_audio_test.cpp`: `KrateDemoHost_PresentationLeavesAudioAlone`, `KrateDemoHost_PresentationCallsOnUiThread` | delivery logs equal; null depth through `null_depth.h`; at least 100 ends inside the run; 0 foreign threads | N |
| 006 timed | same file: `KrateDemoHost_PresentationRealtimeBound` `[krate-demo][host][performance]` | 0 skipped blocks; the bars of `pacing_test.cpp:269` | B12 |
| 007 | `contracts/host-protocol/host-protocol-contract.test.mjs` | 34 and 11; fixtures; the name lists of `common` and `host-ready` equal the test's own; the old `host.capabilities` and `host.ready` valid; rung 3 refused in both | O |
| 008 | `tests/unit/presentation-adapter.test.ts`, `host-presentation-api.test.ts` | rung table; call log empty after a failed call; 60000 ms wait on the fake clock with a live host | O |
| 009 | `tests/unit/metadata-presentation.test.ts`, `parts.test.ts`, `metadata-diff.test.ts` | byte equality; one case per defect with an unchanged directory listing; the printed line; equal parts hashes | O; real plugins in CI |
| 010 | `tests/unit/validator-presentation.test.ts`, the rule fixtures | one `it` per bullet of the spec. FR-059: against the regenerated snapshot in `fixture-reference/`, `select_page` of `main.controls_tab` and of `main.about_tab` validate, and each compiles to `pageTabs` with exactly the tab of the same ID | O |
| 011 | `tests/unit/format-doc.test.ts`, `show-filter-cutoff.test.ts` | 13 worked examples, 0 findings; timing and rule tables; the chapter "Failed actions", read alone, names `entry.pageId`, `entry.panels` and the contract's error code; the five actions | O |
| 012 | `tests/unit/authoring-presentation.test.ts`, `catalog-complete.test.ts`, `authoring-pack-profundum.test.ts`, `authoring-examples-profundum.test.ts` | one mutation per kind of difference; both Profundum snapshots | O |
| 013 | `lane-c12.mjs`, step `pack` | 275 elements; compared with the CLI's schema answer | C12 |
| 014 | `tests/unit/engine-presentation-initial.test.ts` | the fake's call list before `capture.start`; no API. One failing step at a time (2 to 8), with every cause of the second step table in 3.12: 0 recorder starts; the step's name, path and `contractError`; the number of attempts: 1 with `retries` 0, 2 with `retries` 1, and 1 with both when the code's verdict is `never` | O |
| 015 | `tests/unit/engine-presentation-must-complete.test.ts` | table over FR-041; 300 and 301 ms; the reset cases with 200 ms and 300 ms | O |
| 016 | `tests/unit/engine-presentation-concurrent.test.ts` | issue times; one piece; 300, 301 and 650 ms at the end; `show_filter_cutoff` runs | O |
| 017 | `tests/unit/engine-presentation-schedule.test.ts` | uploads on the segment clock, compared for every engine fixture with and without its presentation actions. The compared set must contain `spanning-actions.json` and `show-filter-cutoff.json`, and the first must be uploaded in more than one piece | O |
| 018 | `tests/unit/engine-presentation-failures.test.ts`, `engine-categories.test.ts` | attempts per code; order of the calls; `editor.closed`. Revalidation after a schema change between two segments, and with a new host session whose `schemaGeneration` differs from the validated one: attempt 1 fails at step 2, stage 2 runs again after a reset, attempt 2 completes and its requests carry the new generation. Concurrent actions: exactly one `action_started` each, at the issue sample; a highlight that still waits when its must-complete action fails has none and is logged `not_run` | O |
| 019 | `tests/unit/engine-presentation-restore.test.ts`; `tests/host-real/presentation-fixture.test.ts` (opt-in by `KRATE_DEMO_PRESENTATION_EDITOR=1` with the host variables) | request lists; real round trip with its negative control | O; C12 |
| 020 | `contracts/execution/execution-contract.test.mjs`, `contracts/validation-report/…` | new and old documents | O |
| 021 | `tests/unit/presentation-cli.test.ts`, `presentation-usage.test.ts` | exit codes; hosts started; seeds passed; directory hashes; waiting and `--hold-ms` on the fake clock | O; C12 for real plugins |
| 022 | `tests/unit/no-coordinates.test.ts`; `tests/unit/probe-checks.test.ts` | 14 pointers, each still there; a planted property fails; the check and its self-test exit 0 | O, T |
| 023 | `tools/lint-demo-no-ai.js`, `lint-demo-plugin-names.js`, both `--self-test`; `tests/unit/element-ids.test.ts`; `probe-checks.test.ts` | exit 0; IDs of both committed schemas not in `src/` or `host/src/` (comments stripped); a planted ID is found | O, T |
| 024 | `fixture-plugin/tests/fixture_panel_scroll_test.cpp`: `KrateDemoFixture_PanelExpandCollapse`, `KrateDemoFixture_PanelRefusesOpen`, `KrateDemoFixture_ScrollToRegion`, `KrateDemoFixture_ResetRestoresPanelAndScroll` | view state and reported state agree | N |
| 025, 026, 027 | `lane-c12.mjs`, steps `profundum`, `fixture`, `off` | section 10 | C12 |
| 028 | `lane-c12.mjs` step `abort`; `presentation_window_test.cpp`: `KrateDemoHostWindow_CloseDuringHighlight` `[.][krate-demo-host-window]` | spec text; -100 dBFS by the metric of `stop_test.cpp` | C12 |
| 029 | `lane-b12-build.mjs` | section 10 | B12 |
| 030 | the four CI jobs | section 8.3; the cases outside the local gates are listed in 7.5 | CI |
| 031 | `tests/unit/engine-presentation-schemas.test.ts` | one warning; report identity; 0 recordings; revisions in requests | O |
| 032 | `tests/unit/engine-presentation-markers.test.ts` | effective samples; content end | O |
| 033 | `tests/unit/engine-presentation-visible-changes.test.ts` | entries; the hidden cases; the two end cases; `ui_not_updating` through the capture's own verify code | O |
| 034 | typecheck, lint, tidy, warning check | exit 0 | O, N |
| 035 | `tests/unit/validator-highlights.test.ts` | boundary at 300 ms; a sweep over hold lists that compiles each accepted file and recounts | O |
| 036 | `tests/unit/engine-presentation-unexpected.test.ts` | One warning with element and time, in the run record and the report. Two changes of one element: one warning with the count and both times. A timed highlight removed before its `durationMs`: one warning. None for the expected end of a timed highlight, for events of the engine's own operations and for a `visible` flip alone. Dropped events: a notification with `dropped` while an operation runs gives exactly one full state query and one `presentation_events_dropped`; a `visibleChanges` entry when the queried state differs on a visible element, none when it does not. Without `dropped` there is no such query | O |
| 025 to 028, files | `tests/unit/lane-projects-phase12.test.ts` | the demo files of lane C12 validate and have the content that section 10 demands | O |

### 7.3 Functional requirements

| FR | Tests (by SC row) | FR | Tests (by SC row) |
|---|---|---|---|
| 001-003 | 001, 005 | 035 | 031 |
| 004 | 006, 025 | 036-039 | 014, 018, 027 |
| 005, 006 | 003 | 040-042 | 015, 017 |
| 007, 008 | 004, 036 | 043, 044 | 016, 017, 018 |
| 009, 010 | 002, 005, 007 | 045 | 032 |
| 011 | 003 | 046 | 033 |
| 012 | 007 | 047 | 015, 020 |
| 013 | 002, 022 | 048 | 018, 019 |
| 014-017 | 008 | 049-052 | 018, 031 |
| 018-020 | 009 | 053 | 023 |
| 021-026 | 010 | 054-057, 070 | 021 |
| 027 | 011 | 058-060 | 009, 010, 024, 026 |
| 028 | 011, 016 | 061, 062 | 022, 023 |
| 029 | 020, 031 | 063 | 007, 020 |
| 030-034 | 012, 013 | 064, 065 | 030 |
| 068 | 035 | 066 | 034 |
| 069 | 036 | 067 | 009, 012 |

### 7.4 Existing tests and fixtures that change

Allowed: a changed text, count or fixture that follows from an FR. No other assertion is touched.

| File | Why |
|---|---|
| `rules/action_not_supported/{accept,reject,expect}.json`, `reject.txt`, a new `context.json` | The rule now means "no tab shows this page"; path `/pageId` (FR-023) |
| `rules/unknown_page/reject.txt` | Only `unknown_page` is left |
| `rules/presentation_unavailable/reject.txt`, `rules/noncanonical_name/reject.txt` | New hint text, when they contain it |
| `rules/unsupported_action`, `unknown_element`, `invalid_action_arguments` `context.json` | Default tab of the example schema; verdicts unchanged |
| `tests/unit/validator-host.test.ts:138`, `validator-profundum.test.ts`, `validator-shapes.test.ts`, `validator-tables.test.ts`, `validator-registry.test.ts` | `select_page`; 56 to 58 rules; tables |
| `tests/unit/host-profile.test.ts:28` | rung 2, page selection |
| `tests/unit/presentation-adapter.test.ts:123`, `:140` | rung 2 is real |
| `tests/unit/format-doc.test.ts:43` | `REFUSED_TYPES` becomes empty and goes away |
| `tests/unit/authoring-catalog.test.ts`, `authoring-examples.test.ts`, `catalog-complete.test.ts`, `export-pack-cli.test.ts` | new members, names, lines |
| `tests/unit/engine-cleanup.test.ts`, `engine-log-view.test.ts`, `engine-pieces.test.ts` | seven cleanup steps; view exclusions; cut at must-complete only |
| `contracts/execution/fixtures/invalid/cleanup-presentation-reset.json` | It showed `ok` as invalid; it becomes a result outside the list |
| `contracts/host-protocol/host-protocol-contract.test.mjs` | 34 and 11; the name list of `host-ready` |
| `host/tests/protocol_test.cpp:332-362` | The method table has 34 rows: today's 26 in their order, then the 8 new ones in the order of section 3.4, all `On::Ui` |
| `tests/helpers/fake-host-core.ts:283`, `tests/unit/host-slate.test.ts:230` | The fake host reports 34 methods and rung 2. An option gives the old answer with rung 1, for SC-008 |
| `host/tests/host-source-rules.test.mjs` | One rule and its self-test are added (section 3.3). No existing rule changes |
| `tests/fixtures/metadata/fixture-sidecar.json` | two pages (section 3.15) |
| `tests/helpers/metadata-fixtures.ts`, `metadata-command.test.ts`, `host-adapter.test.ts`, `fixture-reference/` | the fixture's two pages (FR-059), the regenerated snapshot |
| `KrateDemoFixture_GatedSchemaHasFiveElements` | becomes `KrateDemoFixture_GatedSchemaHasEightElements` |
| fixture cases that name the plugin ID or revision 1 | FR-058 |
| `host/tests/slate_drawn_test.cpp:160`, `:168`, `:176` | host version 0.3.0 |

`node tests/helpers/pin-report-texts.ts` rewrites the pinned `reject.txt` files; the implementer reads the diff and accepts
only the files of this table.

### 7.5 C++ executables

| Executable | New TUs | Notes |
|---|---|---|
| `krate_demo_host_tests` | `presentation_test.cpp`, `presentation_wait_test.cpp`, `presentation_audio_test.cpp`, `presentation_window_test.cpp` | Exists; one allocation-override TU (`host_alloc_overrides.cpp`) and `pinSimdDispatchForTests()` in `main` already. Default tags `[krate-demo][host][presentation]` |
| `krate_demo_fixture_tests` | `fixture_panel_scroll_test.cpp` | Exists; `[krate-demo][fixture][panel]` |

No new executable. Both lists are enumerated in their `CMakeLists.txt`, so each new TU is registered by hand. No new case
asserts on wall-clock time except `KrateDemoHost_PresentationRealtimeBound`; none is `[long]`.

**Cases outside the local gates (SC-030).** The compliance file copies this list.

| Case | Needs | Enabled by | Runs in |
|---|---|---|---|
| `KrateDemoHostWindow_PresentationEditorClosed`, `KrateDemoHostWindow_CloseDuringHighlight` | a real window | tag `[.][krate-demo-host-window]` | C12 |
| `KrateDemoHost_PresentationRealtimeBound` | a quiet machine | tag `[performance]` | B12 |
| `presentation-fixture.test.ts` | a real window | `KRATE_DEMO_PRESENTATION_EDITOR=1` with the host variables | C12 |
| `metadata-profundum.test.ts` (exists; now also asserts the stored schema) | the Profundum bundle | `KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_PROFUNDUM_VST3` | CI |
| `host-real.test.ts:552`, "FR-071 (spec B-13)" (exists) | a real window that takes the focus | `KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_FIXTURE_VST3`; the agents' gate leaves it out by name (section 8.4) | C12, CI |

---

## 8. Build integration

### 8.1 `package.json`

No script and no dependency changes. New vitest files are collected from `tests/unit`. The new host test is selected by file
name in lane C12: `npm run test:host -- presentation-fixture.test.ts`. The contract globs already cover the new fixtures.

### 8.2 CMake and clang-tidy

- Root `CMakeLists.txt`: no edit. `KRATE_PRESENTATION_API` (:145) already gates `apps/krate-demo/fixture-plugin` and
  `apps/krate-demo/host` (:687-689). SC-029 needs an empty diff there.
- `host/CMakeLists.txt`, `host/tests/CMakeLists.txt`, `fixture-plugin/tests/CMakeLists.txt`: sources and one link.
- The fixture has no install or copy step, and gets none.
- clang-tidy: target `krate-demo` exists in `tools/run-clang-tidy.ps1`. The scan roots already hold both directories
  (`tools/affected-tests.js:49`, `:53`; `tools/tidy-changed-files.js:40`; `tools/header-consumers.js:41`).
  `build/windows-ninja` is configured again once, for the new files.

### 8.3 CI and commit gate

- `.github/workflows/demo-ci.yml`: **no edit.** `orchestrator-windows` runs all vitest and contract files.
  `native-windows` builds the two test executables and runs `metadata-fixture.test.ts` and `metadata-profundum.test.ts`,
  which now assert the stored schema.
- `tools/hooks/guard-ci-gates.js`: no edit; it runs the lints and contract globs by the same names.
- What only CI proves (SC-030): `orchestrator-windows` and `native-windows` prove the phase on a clean runner with a freshly
  built Profundum (SC-009 on the real plugin); `build-windows` proves that OFF bundles carry no presentation code;
  `test-windows` proves that no product test changed its verdict.
- `tools/lint-demo-no-ai.js`: rule `mcp-server` (a file name with the word `mcp`, or the two method names), its strings built
  from fragments, plus self-test cases. It scans everything under `apps/krate-demo/` outside `node_modules`, the fixture
  plugin and `probes/` included, for this rule only. The probe checks that must name these strings already build them from
  fragments.
- `probes/checks/no-input-injection.mjs:16-41`: roots `apps/krate-demo/host/src` (`.cpp`, `.h`) and
  `specs/krate-demo-phase12/evidence`. `no-ai-no-network.mjs:24-33`: the second one.

### 8.4 Gates per task

| Change | Gate |
|---|---|
| TypeScript | `npm run typecheck`, `npm run lint`, `npm test` |
| schema | the same plus `npm run test:contracts` |
| host or fixture C++ | build `krate_demo_host krate_demo_host_tests KrateDemoFixture krate_demo_fixture_tests` in `build/krate-demo-probes` with `-- -m:2 /nr:false`; `tools/check-build-warnings.js` on the log; `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release --filter '~[.]~[performance]~[long]' krate_demo_host_tests krate_demo_fixture_tests`; tidy |
| both sides | the host C++ gate above with `KRATE_DEMO_HOST_MESSAGE_DIR` set, then the opt-in host files (below) |
| tools | the two lints with `--self-test`, the two probe checks |
| tidy | `./tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4` |

**The opt-in host files.** Each throws at collection when a variable is missing (`tests/host-real/real-host-env.ts`), so the
gate sets all three. `<msg>` is a new, empty directory under the OS temp directory. The `run-gate.js` call before had it in
the same variable, and it is removed afterwards. In Git Bash, from `apps/krate-demo`:

```bash
KRATE_DEMO_HOST_EXE=F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe \
KRATE_DEMO_FIXTURE_VST3=F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3 \
KRATE_DEMO_HOST_MESSAGE_DIR=<msg> \
node node_modules/vitest/vitest.mjs run --config vitest.host.config.ts \
  host-real.test.ts metadata-fixture.test.ts host-gate-messages.test.ts -t '^(?!.*spec B-13)'
```

- `-t` leaves out the one case that opens a real editor window and takes the focus (`host-real.test.ts:552-562`). An agent
  never runs that file without it. Vitest must report exactly 1 skipped case; any other number means that a name has
  changed, and the gate is red.
- The command starts vitest directly, so that no second shell rewrites the pattern.
- The case is not lost. Lane C12 step 2 runs it, and CI `native-windows` runs the whole file, as today: CI is not a local
  gate, and no user works on its desktop.

One heavy job at a time. No CPU lane: no `process()` changes.

### 8.5 Order of work

1. Contracts: host protocol (`host-ready` included), execution, report, snapshot, catalog.
2. Fixture plugin (FR-058 to FR-060), its sidecar, its tests.
3. Test double, bridge, methods, host tests, `protocol_test.cpp`, the new source rule with its self-test.
4. Host port, rungs, fakes (rung 2), `host-slate.test.ts`.
5. Snapshot, then the two committed snapshots (FR-067).
6. Demo-file schema, validator, rules and `FORMAT.md`, in one step.
7. Pack and Profundum examples.
8. Compile, pieces, engine, logs.
9. CLI.
10. Checks, lints, lane scripts and their tests, the lane's demo files with their vitest case, `lanes.md`.

Steps 2 and 4 do not depend on each other. Lanes W11 and U11 of Phase 11 pass before lane B12, not
before step 1 (spec "Lanes", order).

---

## 9. Plugin-side changes

**None in a product plugin.** No file under `plugins/` or `dsp/` changes, no `editor.uidesc`, so no XSLT transform and no
screenshots lane. The default look of every product plugin is unchanged. These lints must stay green and see no new input:
`lint-plugin-editor-baseline`, `lint-plugin-state-paths`, `lint-audio-thread-allocations`, `lint-block-rate-probe`,
`lint-option-menu-popup`.

The fixture plugin is a test tool under `apps/krate-demo/`. Its look changes (a panel and a scroll area, built in code). It
is never shipped or installed. It uses VSTGUI classes only.

---

## 10. Lanes that need the user or the main loop

Scripts, `lanes.md` and records follow Phase 11's form (`specs/krate-demo-phase11/evidence/lanes.md`): exit 0 passed, 1 a
check failed, 2 a precondition is missing and nothing was started; `busyMachine()`; the last line names the verdict.
`evidence/lane-common.mjs` re-exports Phase 11's helpers and defines this phase's `RECORDS_DIR` and `phaseBase()`. The pure
parts of each script (record checks, null, log checks) are exported and tested by `evidence/*.test.mjs`, which open nothing.

| | **B12** | **C12** | **CI** |
|---|---|---|---|
| Script | `lane-b12-build.mjs` | `lane-c12.mjs`, `null.mjs` | the pull request |
| Who | main loop, alone | main loop, on the user's unlocked desktop | **user** |
| The user first | nothing | unlocks the desktop, turns notifications off, leaves it alone | opens the one roadmap pull request into `main` |
| Precondition | the phase is committed; Phase 11's W11 and U11 have passed; both install switches of the tree are OFF; the B11 record passes the check below | B12 passed for this HEAD and its binaries have the recorded SHA-256; the OFF bundle exists and `check-presentation-absent.js` exits 0 on it | B12 and C12 passed |
| Record | `records/lane-b12/result.json`, `build.log`, `warnings.log`, listings | `records/lane-c12/result.json`, run records, logs, frames, `judgement.md`, `null.json`, `catalog-sizes.json` | job log lines in the compliance file |
| Proves | SC-006 timed case, SC-029 | SC-003 window, SC-013, SC-019, SC-021, SC-025 to SC-028 | SC-030 |

**B12, in order**

1. Read `records/lane-b11/result.json` of Phase 11: `passed` true, `bundleCheck.exitCode` 1, `pluginval.exitCode` 0, bundle
   SHA-256 equal to the file, and an empty `git diff --name-only <its head> HEAD -- plugins dsp cmake extern CMakeLists.txt`.
   Else exit 2: lane B11 runs again.
2. List the system VST3 folders and `C:\ProgramData\Krate Audio`.
3. Delete the object files of the four targets. Capped build. `tools/check-build-warnings.js` on the log. Every C++ file the
   phase changed must have its compile line.
4. List again, compare, hash the bundle again.
5. Alone, after 20 s: `KrateDemoHost_PresentationRealtimeBound` by name.

**C12, in order.** Every Profundum project has the seeded run configuration; the seed's hash is checked before and after
each session.

1. Hidden host cases: `KrateDemoHostWindow_PresentationEditorClosed`, `KrateDemoHostWindow_CloseDuringHighlight`.
2. `presentation-fixture.test.ts` with its variables, and the "spec B-13" case of `host-real.test.ts`, which the agents' gate
   leaves out.
3. `metadata` and `export-pack` for Profundum in a temporary project; comparison with the committed snapshot and with the
   schema the CLI prints; catalog sizes.
4. The eight CLI operations on the fixture and on Profundum; one unknown element (exit 1).
5. Recorded runs: the Profundum file and its copy without presentation actions; the same pair on the fixture;
   `null.mjs` (at most -80 dB, floor -60 dBFS, in the form of Phase 10's `null.mjs`).
6. The abort run. The signal is the `action_started` event of the fixed-time action that follows the `open` in the file. It
   is emitted when the loop reaches that action's sample, and its piece is uploaded only after a confirmed must-complete
   action (`segment.ts` `#observeStarts`, FR-042). The lane
   reads it from `run-events.jsonl`, as lane C10 reads `take_started`, and then writes `abort` to stdin.
7. The OFF bundle: empty report, empty `elements`, one good run, one refused file.
8. The lane checks below, and one frame at each marker.
9. The main loop looks at the frames and writes `judgement.md`: one line per marker, yes or no. `--judge` reads it and sets
   the verdict. Until then the lane is `pending-judgement` and has not passed.

**Lane checks.** Each row is a named check in `result.json`. All must pass, and a check that could not be made is a failed
one.

| Run | Check | Bar |
|---|---|---|
| `profundum` | `sc025.exit` | the run and its copy without presentation actions exit 0 |
| | `sc025.actions` | the log holds every presentation action of the file, each with status `ok` |
| | `sc025.mustComplete` | every must-complete one is confirmed at most 300 ms after its own time |
| | `sc025.concurrent` | every concurrent one is confirmed at most 300 ms after its issue |
| | `sc025.blocks` | `host-log.jsonl` has a `block` record for every block index of the take (0 missing), as many as the `stop` line counts |
| | `sc025.uiThread` | at least one `presentation_call` line, and every one names the thread `ui` |
| | `sc025.noAudioThreadCall` | 0 `handler_call_on_audio_thread` lines |
| | `sc025.null` | at most -80 dB on the worst channel of each segment; every `rms(a)` at least -60 dBFS |
| | `sc025.frames` | `judgement.md` has one line per marker of the file, and every line says yes |
| `fixture` | `sc026.exit`, `sc026.actions`, `sc026.mustComplete`, `sc026.concurrent`, `sc026.null`, `sc026.frames` | as the same rows of SC-025 |
| | `sc026.expanded` | the `checkedState` of `controls.tone_panel` has `expanded` true after `expand` and false after `collapse` |
| | `sc026.scroll` | the vertical `scrollFraction` of `about.scroll_area` is above 0, its start value, after `scroll_to` |
| both, with their copies | `sc019.restored` | in every execution log `capturedState` and `restoredState` are present and equal |
| `off` | `sc027.bundle` | before anything starts: the bundle exists and `check-presentation-absent.js` exits 0, else exit 2. Its path, size, time and SHA-256 are in the record |
| | `sc027.report` | `get_presentation_capabilities` exits 0 with `supported: false` and no operation, element or style |
| | `sc027.catalog` | `elements` of the exported catalog is `[]` |
| | `sc027.plainRun` | the file with parameters and notes records and exits 0; steps 2 to 8 are `not_supported` |
| | `sc027.refused` | the file with a highlight exits 1 with 0 `take_started` events |
| `abort` | `sc028.popupOpen` | the `open` action has status `ok` and `checkedState.open` true, and no later `close` was issued |
| | `sc028.exit` | exit 5, and the run record is `aborted` |
| | `sc028.reset` | `presentationReset` is `ok` |
| | `sc028.notes` | the panic released the held note, and the `process.stop` after it has an empty `releasedNotes` |
| all | `noHostLeft` | no demo host process that the lane started is left |

**Demo files.** The files of steps 5 to 7 are in `evidence/projects/`. `tests/unit/lane-projects-phase12.test.ts` validates each
against its committed snapshot with 0 errors (the one that must be refused: with exactly its rule), and asserts this content
on the compiled timeline. So a file that validates but proves nothing is found before the desktop is used.

| File | Asserted content |
|---|---|
| `profundum` | `select_page` of two pages, one of them nested under a page that is not showing at that moment by the validator's own model; `open` and `close` of a popup; `show_tooltip` and `hide_tooltip`; `highlight` of two different controls, each with its `clear_highlight`; at least one ramp and two notes |
| `fixture` | `select_page` of `main.about_tab`, `scroll_to` the region, `select_page` of `main.controls_tab`, in this order; `expand` and later `collapse` of the panel; `highlight` of the gain control and of the panel; `open` and `close` of the mode popup; `show_tooltip` and `hide_tooltip` of the gain tooltip; a gain ramp and at least two notes |
| markers of both | One marker for each view: each page, the popup, the tooltip, each highlight; in `fixture` also the scrolled region, the expanded panel and the collapsed panel. Each lies after the action that makes its view and before the one that ends it. The marker of a highlight is at least 300 ms after the highlight's time and before its end (its `clear_highlight`, or its time plus `durationMs`) |
| copies of both | No presentation action, `select_page`, `entry.pageId` or `entry.panels`; the same compiled transitions, MIDI and duration as the original |
| `abort` | In this order: a note that is still held when the `close` comes; `open` of a popup; a wait of at least 300 ms; one fixed-time action (the signal); a wait of at least 5 s; `close` |
| `off` | One file with a ramp and notes and no presentation action; one with a `highlight`, refused as `presentation_unavailable` against the snapshot without a schema |

---

## 11. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | An answer to a wait overtakes the operation's events, and the engine misses a visible change | `flush` sends events before it completes waits (3.1). Both go through one writer in order. Case `…WaitEnds` checks the line order |
| R2 | Presentation work on the UI thread delays the next upload | Nothing new runs in the audio loop. Uploads follow the success as `load_preset`'s do. SC-006, SC-017 |
| R3 | A state query after completion sees a later change made by the user | The attempt fails and is retried once; the message names what disagreed |
| R4 | Polling every 10 ms measures completion too late and fails a good action | The completion sample is read right after the wait answers, not at the next look |
| R5 | A highlight at the count limit is refused because the clear before it is still queued in the plugin | The plugin applies requests in order. If it still refuses: `action_execution_failed`, one more attempt. The fixture's limit of 4 lets C12 and the host tests reach it |
| R6 | `ui_not_updating` on a change too small to see | The capture's threshold is unchanged. The lane files highlight large elements first; a failure names the action |
| R7 | The scroll view does not work headless | `readViews` reports position from the view itself. If `CScrollView` needs a window, the fixture uses a plain container that shifts its child; the contract sees the same state |
| R8 | The in-process fixture core and the fixture bundle disagree | Both compile the same sources. SC-001 and SC-002 use the bundle, SC-003 the core |
| R9 | Adding the presentation schemas slows every Ajv start | They are compiled once per process and on first use |
| R10 | A changed fixture hides a changed verdict | Section 7.4 is the closed list. A diff outside it stops the task |
| R11 | The Profundum bundle differs from B11's record when the snapshot is made | The agent stops and reports; the main loop runs B11 again. No agent builds it |
| R12 | Phase 11's lanes have not passed yet (W11, U11) | They are a precondition of lane B12, not of the build stage. A failure there is fixed under Phase 11; B11 runs again and the snapshot of FR-067 is written again before B12 |
| R13 | A plugin sends an event storm | Queue of 8192 with a dropped count; ends are tracked before the queue, so no result is lost. After a drop the engine queries the full state once and warns (3.12) |
| R14 | An operation of a new plugin instance has the identifier of an old one, and a wait reports the old end | `detach()` clears everything that is keyed by an identifier (3.1). Case `…WaitAfterStateReset` |

---

## 12. Plan decisions

| PD | Decision |
|---|---|
| PD1 | The bridge lives as long as the host and is attached and detached by two hooks in `PluginSession`. No other place knows when a controller is born or dies. After a detach nothing is left that is keyed by an operation identifier |
| PD2 | The bridge passes raw documents and validates them with the wire decoder. It never re-encodes an answer (DS3) |
| PD3 | Events go out before the answer to a wait. This order is part of the protocol's description in `presentation-events.schema.json` |
| PD4 | A wait's deadline is noticed on the IPC thread and answered on the UI thread, so all waiter data stays on one thread |
| PD5 | `waitForOperation` has three outcomes; `refused` carries the contract's document for an unknown identifier |
| PD6 | Presentation calls are logged to `host-log.jsonl` only, not as `host.log` notifications |
| PD7 | A schema's order of elements is kept as the plugin gives it, in snapshot and catalog |
| PD8 | `select_page` findings sit at `/pageId`. Without a schema `select_page`, `entry.pageId` and `entry.panels` are `presentation_unavailable`; an unknown page is only `unknown_page` |
| PD9 | One pure model of tabs, panels and highlights serves validator, compiler, tables and engine |
| PD10 | `cutPieces` and the piece numbers of `#pieceOf` share one list of blocking actions. No live action has a piece, concurrent ones included |
| PD11 | The engine's own four reasons (`completed_late`, `issued_late`, `state_disagrees`, `transport_failed`) travel under the code `action_execution_failed`, for actions and for steps 2 to 8. A wrong identity at step 2 is `schema_revision_mismatch` |
| PD12 | Four warning names, all in the closed list. No FR names `presentation_events_dropped`; without it, a gap in the events could hide a change that FR-069 wants reported |
| PD13 | A presentation action cut off by a closed editor is the attempt's failure, not `window_closed` |
| PD14 | `presentationReset` keeps the old constant for "no API", so earlier logs stay valid without a version change |
| PD15 | The CLI's session directory is temporary and outside the project |
| PD16 | `walkthrough.json` stays the example without presentation; `walkthrough-presentation.json` is new |
| PD17 | The fixture's new views are built in code, so no `editor.uidesc` changes |
| PD18 | The fixture keeps `maxHighlights` 4, which makes the limit reachable in a test |
| PD19 | A duplicate member of `entry.panels` is `duplicate_id` |
| PD20 | The two probe checks are run by vitest, so CI runs them without a workflow edit |
| PD21 | Unexpected changes give one warning per element and attempt. It names the properties, the number of changes, and the time of the first and of the last (FR-069) |
| PD22 | A revalidation first resets the plugin, because `schemaGeneration` belongs to one instance and each attempt makes a new one |
| PD23 | The window case of `host-real.test.ts` stays as it is; the agents' gate leaves it out by name. A variable of its own would drop it from CI or need a workflow edit |
