# Feature Specification: Krate Demo Phase 12: Demo Host Presentation Integration

**Spec slug:** `krate-demo-phase12`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 12 (lines 1403-1492: components :1414-1459, the eight operations
:1425-1434, what a demo file can ask for :1438-1441, measurable outcomes :1461-1488, "Does NOT" :1490, "Needs from the
user" :1492). Decisions log S1 (no AI, no MCP), S4 (validation is the only gate), Q2 (separate host process, JSON-RPC
over stdio), Q3 (Windows only), Q12 (FFmpeg ddagrab, OBS not used), Q13 (withdrawn with S1), R-OPT (optional
presentation build, :26-34). Preference order and who owns time (:306-335). Research row R13 (:469). Dependency Graph
(:2005): Phase 12 needs 3, 5, 7, 8, 10 and 11. Removed by ruling and not built here: the MCP server and its eight
tools (:2108), the "AI demo planner / MCP client" layer (:2109).
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): §8 (:494-517), §10, §10.1 and §11
(:589-690), §18 (:899-930); addendum §5, §7 (:1585), §8 to §8.2 (:1626-1666), §9.1, §10 and §10.1 (:1709-1788), §11
(:1790), §12 (:1811), §14.5 (:1896), §14.6 (:1908), §15 Phase D (:1963).
**Contract used:** `specs/krate-demo/contracts/presentation-api.md`, version 1.0, frozen in Phase 3. This phase calls it
and does not change it. Below, "contract" means that file.
**Depends on:**

- Phase 3: the contract, the wire codec and the host side of the VST3 transport
  (`plugins/shared/src/presentation/vst3/presentation_host_adapter.h`), and the fixture plugin.
- Phase 5: the demo host, its JSON-RPC protocol, the `HostAdapter` and the `PresentationAdapter` rungs.
- Phase 7: the demo-file schema (the `select_page` and `presentation` actions already exist in it), the validator and
  its timing classes.
- Phase 8: the authoring pack, its catalog and its completeness check.
- Phase 10: the engine, whose log and cleanup record already reserve `presentationReset`.
- Phase 11: the presentation build of Profundum with 275 elements, whose page tabs are named by the sidecar's page IDs
  (`specs/krate-demo-phase11/spec.md` DS8).

**Probe results read:** `specs/krate-demo/probes/results.md` P3-01 (:806), P3-02 (:840), P3-05 (:887), P3-06 (:905),
P3-07 (:920), P3-09 (:950), P3-10 (:965), P3-11 (:978), P3-15 (:1039), P1-18 (:594), P1-20 (:634).
**Outside tools:** the roadmap names no new tool or library for this phase, and this spec adds none. The host protocol
stays JSON-RPC 2.0 (https://www.jsonrpc.org/specification, fixed by Q2 and used since Phase 5), and the new schemas are
checked by the Ajv version already pinned (8.20.0, `apps/krate-demo/package.json`).

**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
The application contains no AI.
**Date:** 2026-12-25. Verified against `feat/krate-demo` at `b7d49710e`.

---

## Overview

Phase 12 connects the two halves that already exist: a plugin that can be asked, by name, to show something (Phase 11)
and an engine that replays a demo file (Phase 10). Today the validator refuses every `select_page` and `presentation`
action, and the engine has no code to replay one. Afterwards a demo file can select a page, open a menu, show a tooltip
or highlight a control beside its parameter changes and notes, and the recording shows it.

**What exists afterwards**

- The demo host finds the plugin's Presentation API, keeps its schema for the plugin session, and offers eight
  presentation operations in its protocol.
- `krate-demo presentation <operation>` runs each of the eight from the command line.
- `krate-demo metadata` stores the discovered schema in the project's snapshot, and `export-pack` lists its elements in
  `catalog.json`, so the author of a demo file picks names from a list.
- The validator checks each presentation action against that schema before anything is recorded.
- The engine brings the editor into a known, verified state before each recording, runs each action by its timing
  class, confirms the result with the plugin, and reports a failure in the form of a validation finding.
- A plugin without the API is still demonstrated with parameters, notes and presets.

**What is proved on which plugin.** Profundum has no panel that expands and nothing that scrolls (Phase 11). The roadmap
assigns `expand`, `collapse` and `scroll_to` to the fixture plugin until a product plugin has them (:1382,
:1511-1513). The fixture has neither a panel nor a scroll container today, so it gains one of each (FR-060). All ten
element actions then run on a real plugin in this phase. `scroll_to` on a product plugin stays open until Phase 19 or 20,
and the compliance file says so.

## Clarifications

### Session 2026-12-25

The answers are the recommended ones, applied under the user's blanket approval of 2026-12-25. They were not answered one
by one.

- Q1. Which presentation operations may a demo file ask for? A: the ten element actions, `clear_all_highlights`,
  `reset_presentation_state` and `select_page`. The other five operations stay with the engine, the validator and the
  command line. [FR-021, FR-009, SC-010]
- Q2. May a segment's `entry` name the page and the panels it starts with? A: yes, both `entry.pageId` and
  `entry.panels`, optional, applied before the recording starts; the demo-file schema stays version 1. [FR-022, FR-036,
  SC-010, SC-014]
- Q3. Which failures that can be computed from the file must the validator refuse? C: hidden tabs, the number of
  highlights showing at once and collapsed panels. A new rule `too_many_highlights` takes highlight ends, tab switches and
  narration holds into account. The validator also follows `expand`, `collapse`, `open`, `close` and `entry.panels`, and
  refuses an action on an element inside a collapsed panel as `element_unavailable`. [FR-026, FR-068, SC-010, SC-035]
- Q4. When does `krate-demo presentation <operation>` return, and what decides its exit code? C: it waits for the end of
  the operation, at most `--timeout-ms` (default 5000), and prints the first answer and the final operation record. Exit 1
  when the operation ends `failed` or `cancelled`, or when the time is up. Each `--before` step is waited for in the same
  way, except the last one before `wait_for_presentation_operation`. `--hold-ms <n>` keeps the editor open with the result
  showing before the reset. [FR-054, FR-055, FR-056, FR-070, SC-021]
- Q5. May `entry.panels` name a panel on a page that is not the segment's start page? A: no. The validator refuses it as
  `element_unavailable`, judged after `entry.pageId`. The author expands that panel on camera after selecting its page.
  [FR-022, FR-026, SC-010]
- Q6. How does a snapshot tell "no Presentation API" from "made before this phase"? A: the snapshot stays as written.
  `metadata` and `export-pack` print one line when there is no schema, and the hint of `presentation_unavailable` names both
  causes: an old snapshot, or a plugin build without the API. [FR-018, FR-024, FR-033, SC-009, SC-010, SC-012]
- Q7. Does `retries` limit every further attempt? A: yes, one shared budget. Every further attempt counts against
  `retries`, whatever the cause, and each presentation error gets at most one more attempt even when `retries` is 2 or 3.
  With `retries: 0` nothing is repeated. [FR-050, SC-018]
- Q8. What happens to a take when the plugin reports a change that no operation caused? B: the take is kept with a warning
  in the run report that names the element and the time. Expected ends of timed highlights give none. [FR-069, SC-036]

## Terms

| Term | Meaning here |
|---|---|
| bridge | The host module that owns the connection to the plugin's Presentation API (FR-001) |
| schema | The plugin's presentation schema: its elements, their actions, capabilities and highlight styles |
| stored schema / live schema | The schema in the project's snapshot / the one the loaded plugin answers with |
| `schemaRevision`, `schemaGeneration` | The contract's two version numbers of a schema (`presentation-api.md:165-179`) |
| contract error | One of the ten error codes of the contract (`presentation-api.md:630-658`) |
| ON build / OFF build | A plugin built with `KRATE_PRESENTATION_API` on / off (R-OPT) |
| phase tree | `build/krate-demo-probes`, the ON build tree. `build/windows-x64-release` is never ON |

## Scope

**In scope**

1. Host: discovery, schema cache, eight operations, operation tracking, event notifications (FR-001 to FR-013).
2. Orchestrator: the host port for the eight operations and rung 2 of the `PresentationAdapter` (FR-014 to FR-017).
3. Metadata snapshot: the stored schema (FR-018 to FR-020).
4. Demo file, format specification and validator (FR-021 to FR-029).
5. Authoring pack (FR-030 to FR-034).
6. Engine: initial state, timing classes, state checks, restoration, cleanup, failure reports (FR-035 to FR-053).
7. CLI (FR-054 to FR-057).
8. Fixture plugin, test snapshots, checks and CI (FR-058 to FR-067).

**Non-goals**

- No MCP server, no MCP dependency, no AI of any kind (S1; roadmap :1490).
- No shared presentation SDK extracted from Profundum: Phase 17 (roadmap :1490).
- No change to the contract, to Profundum's presentation code, its elements or its `editor.uidesc`.
- No second plugin with the API and no Krate plugin with an expanding panel: Phase 13 (Seraphis, Q11).
- No accessibility automation and no coordinate automation: rungs 3 and 4 stay refused by name.
- No GUI, camera or zoom effect, subtitle or title: Phases 15, 16, 22 and 24.
- No size limit or shortened form of the catalog: export prints sizes as Phase 8 decided.
- No new parameter, no new state byte, no change to any plugin's `process()`.
- Nothing for macOS, Linux or WSL.

---

## Decisions made in this spec

These are choices the roadmap or an earlier phase leaves to this phase, with the reason. What the user decided is under
"Clarifications".

- **DS1. The host confirms, the orchestrator decides.** The bridge transports, caches and tracks. What a failure means
  for a recording is decided in the engine, which knows the demo file. The host holds no plugin-specific name.
- **DS2. The protocol stays version 1.** Eight methods and one notification are added. An older host is not a protocol
  violation: rung 2 is then refused by name. This is the precedent of the optional `slate` member (Phase 9 PD3,
  `apps/krate-demo/src/host/types.ts:216-217`).
- **DS3. A contract error is a value, not a protocol error.** A method that reached the plugin answers with the
  contract's response document, error or not, so the code and its details arrive unchanged. A JSON-RPC error means the
  plugin was never asked or gave no valid answer.
- **DS4. No ninth operation.** The contract's `cancel_operation`, `get_operation_status`, `get_lifecycle_status` and
  `negotiate_presentation_version` are used inside the bridge and are not protocol methods. The roadmap lists eight.
- **DS5. The stored schema is an optional member of the snapshot, still schema version 1.** A new version would make
  every existing project's recordings stale (the replay-map part carries the version, `src/project/parts.ts`), although
  nothing they show changed. `pronunciation` is the precedent.
- **DS6. The live schema always decides.** Validation before the host starts uses the stored schema. Validation after
  the plugin is loaded uses the live one. A changed plugin bundle is already refused earlier (`plugin_build_changed`,
  `src/engine/run.ts`), so a difference with an unchanged bundle is rare; it is still checked, never assumed away.
- **DS7. `select_page` shows a page, found by name.** A catalog page and the tab element that shows it have the same ID
  (Phase 11 DS8). No mapping table exists, and a page without such a tab is `action_not_supported`. A nested tab can be
  selected while the page above it is hidden, and the plugin never navigates for the host
  (`presentation-api.md:367-377`). So the engine selects the page's ancestor tabs from the outermost inward and then the
  page's own tab, in one `set_presentation_state` request. Selecting a tab that is already selected is a no-op success
  (`:385-391`), so all of them are always sent. The file's `presentation` action `select` selects one tab and nothing
  else.
- **DS8. Two waits between live actions.** (a) A concurrent action waits for an unfinished must-complete action before it.
  `FORMAT.md` accepts a `highlight` in the same moment as the action before it, but the contract refuses a highlight on an
  element whose tab is not selected yet (`presentation-api.md:367-377`). Issuing it at the later of its own time and that
  completion keeps both true. This is the rule `capture_marker` already has. (b) A `reset_presentation_state` waits for
  every unfinished concurrent action before it. Otherwise the bridge would cancel a highlight issued just before (FR-006),
  and a valid file would fail. The wait does not move the reset's own deadline (FR-041).
- **DS9. A failed presentation action is repeated as a whole attempt, never inside a take.** A repeated action would be
  late in the picture. The contract's "retry once" (`presentation-api.md:652-653`) therefore means one more attempt.
  **One departure from the contract's dispositions:** for `element_unavailable` it says "retry after making it available
  (select its tab), else revise" (`:651`). The engine never selects a tab the file did not ask for, because the take would
  then show something else than the file says. It goes straight to "else revise". Every further attempt comes out of the
  one `retries` budget (FR-050).
- **DS10. The validator follows tabs, panels and highlights.** The schema gives each element's parent and each tab's,
  panel's and section's default, so the validator knows, at every action, whether the element is on a page that is showing
  and inside no collapsed panel; with the highlight limit of the capabilities it also knows how many highlights are showing.
  An action on a hidden element and a highlight beyond the limit always fail in the plugin
  (`presentation-api.md:367-377`, "Highlighting"). The contract calls an element inside a collapsed panel `visible`, although
  nothing of it shows, so the validator refuses that too. Refusing these before the run is part of validating "every
  referenced element identifier and action" (roadmap :1443-1444). Popups, tooltips and scrolling are not predicted.
- **DS11. The mandatory examples of the pack depend on the plugin.** Examples that use presentation are exported only
  when the snapshot holds a schema. Without it they would be invalid files in a pack that promises valid ones.
- **DS12. An action at the very end of a segment is waited for.** `FORMAT.md` asks for no time after a last action, and the
  addendum's own example ends with `clear_highlight`. The engine keeps the take running until such an action has ended. It
  already does so for a `load_preset` there (`src/engine/segment.ts:726`). No new validator rule is needed, and no file
  that validates fails for this reason. The longest wait past the final cursor follows from FR-041 and FR-043:
  - a must-complete action: `settleMs` (300 ms);
  - a concurrent action that first waits for a must-complete one at the final cursor: 300 ms for that one, at most 50 ms
    until the issue, 300 ms to complete, so 650 ms.
- **DS13. The engine issues presentation actions live; they are not in the uploaded schedule.** This departs from the split
  the roadmap proposes (:329-335), where the host process runs them from the schedule and live commands are not used in a
  recorded run. Reasons:
  - A must-complete action decides whether anything after it is uploaded (FR-042). With one schedule for everything, the
    next notes would already have sounded when the action turns out to have failed. Phase 10 cut the schedule into pieces
    for this reason (`specs/krate-demo-phase10/spec.md` DS4 steps 5 and 7).
  - `load_preset` already runs this way in recorded runs, so there is one mechanism, not two.
  - In the schedule, the host would have to know completion, state checks and failure rules, which DS1 keeps out of it.

  **What is lost:** the exact sample of a picture change. An action is issued at most 50 ms late (3 frames at 60 fps), and
  the log holds its lateness. The sound loses nothing: parameter points and notes stay in the uploaded schedule on their
  samples (FR-042, SC-017).

---

## Functional requirements

Each requirement ends with its source: `R` a roadmap line, `P` a plan line or section, `C` a contract line, `DS` a
decision above.

### Host: the bridge

- **FR-001** One host module (the bridge) owns a `PresentationHostAdapter` for the loaded plugin instance. It is created
  after `plugin.load` succeeded and after each `state.reset` or `state.apply` that made a new component and controller,
  and it is destroyed on the UI thread before the controller is released. No other host file calls the adapter. [R
  :1415-1418]
- **FR-002** On creation the bridge asks whether the controller has the interface, then negotiates with major 1. Results:
  *supported*, *not supported* (no interface), or *unsupported version* (negotiation refused). The last two are not
  errors of `plugin.load`; the plugin stays usable for everything else. [R :1415, :1486-1487; C dispositions :646]
- **FR-003** The bridge caches the schema for the plugin session, keyed by revision and generation. It drops the cache
  on `schema_changed` and when it is destroyed. A `presentation.getSchema` with a valid cache does not call the
  plugin. [R :1415-1416]
- **FR-004** Every call into the plugin runs on the host's UI thread (`On::Ui`). No presentation code runs on, waits for
  or blocks the audio thread, and the audio thread never calls the bridge. The bridge writes one line to the host's log for
  each call into the plugin, with the operation; every line of that log already names its thread
  (`host/src/host_log.cpp:37-48`). [R cross-cutting; P §14.6 item 9]
- **FR-005** The bridge tracks each operation it started: identifier, operation, status, element, action. It learns the
  end from the plugin's event. When the editor closes, it reads the record of each unfinished operation instead, because
  the contract sends no event for that case (`presentation-api.md:590-594`). It does so for every close, by the host or by
  the user: both pass through `PluginUiCalls::removed` (`host/src/editor_window.cpp:325-339`). [R :1417]
- **FR-006** Before it runs a reset, the bridge cancels every operation it still tracks as unfinished. This is the only
  use of cancellation. When the editor closes it cancels nothing: the plugin itself ends each unfinished operation as
  `operation_cancelled` with the reason `editor_closed`, and FR-005 reads it. [R :1417; DS4; C :590-594]
- **FR-007** The receiver the bridge registers only copies the event into a queue. It calls no operation, because the
  contract refuses a changing call from inside an event (`presentation-api.md:660-669`). [C]
- **FR-008** Queued events are sent as the notification `presentation.events`, in order, at most 512 per notification,
  from the UI thread after the event delivery has returned. The queue holds 8192 events (the largest schema, 4096
  elements, with a state and a visibility event each). When it is full, later events are counted, not queued, and the
  next notification carries `dropped: <count>`. A dropped event never changes a result: operation ends are tracked in
  the bridge before the queue. [R :1418; Phase 11 plan R5]

### Host: the protocol

- **FR-009** The protocol gains eight methods, all on the UI thread and all needing a loaded plugin:

  | Method | Operation (roadmap :1425-1434) | Needs an open editor |
  |---|---|---|
  | `presentation.getSchema` | `get_presentation_schema` | no |
  | `presentation.getState` | `get_presentation_state` | yes |
  | `presentation.getCapabilities` | `get_presentation_capabilities` | no |
  | `presentation.performAction` | `perform_presentation_action` | yes |
  | `presentation.setState` | `set_presentation_state` | yes |
  | `presentation.waitForOperation` | `wait_for_presentation_operation` | no |
  | `presentation.clearAllHighlights` | `clear_all_highlights` | yes |
  | `presentation.resetState` | `reset_presentation_state` | yes |

  Seven of them carry the contract's own request and response documents (`apps/krate-demo/contracts/presentation/`)
  unchanged, as `request` and `response`. [R :1418-1434]
- **FR-010** `presentation.getCapabilities` never fails for a plugin without the API: it answers `supported: false`, with
  the reason `no_interface` or `unsupported_api_version`, and lists no operation, element or style. The other seven then
  fail with the new host error `presentation_not_supported`. A transport failure or an answer that is not a valid
  contract document fails with the new host error `presentation_transport_failed`. [R :1486; DS3]
- **FR-011** `presentation.waitForOperation` takes an operation identifier and a `timeoutMs` (1 to 60000). It answers
  when the operation has ended, with its record, or at the deadline with `outcome: "timed_out"` and the last status. It
  waits without blocking the UI thread or the request thread: other requests are answered meanwhile. A deadline does not
  cancel the operation. An identifier the bridge does not know is the contract's `invalid_action_arguments`. [R :1417,
  :1432]
- **FR-012** `host.capabilities` lists the eight methods, reports `presentation.rung: 2`, and the host version is raised.
  The protocol version stays 1. [DS2]
- **FR-013** No method, parameter, result, notification or error text of these additions carries a screen position, a
  size, a window handle, a view class, a memory address or any other framework detail. [R :1436-1437; principle
  "semantic, never positional"]

### Orchestrator: host port and rungs

- **FR-014** The `HostAdapter` offers the eight operations as typed calls and `presentation.events` as a typed event.
  Each result separates "the plugin answered" (success or contract error) from a host error. Values read from the host
  are checked against the schemas before use, as for every other message. [R :1421-1423]
- **FR-015** The request timeout of `presentation.waitForOperation` is its own `timeoutMs` plus the default request
  timeout, so that a legal wait never makes the client kill the host. [Phase 5 DS11]
- **FR-016** `PresentationAdapter` holds the preference order of plan §8 in code: window operations and presets go by
  rung 1, presentation actions by rung 2. Rungs 3 (accessibility) and 4 (coordinates) reject with their name and the
  reason, as today (`src/presentation/index.ts:103-109`). When a presentation action is asked for and rung 2 is not
  there, it fails; it never falls through to another rung. [R :306-323, :1419-1420]
- **FR-017** With a host that reports `presentation.rung: 1`, rung 2 answers `not_available` and names the host version.
  Everything else keeps working. [DS2]

### Metadata snapshot

- **FR-018** `krate-demo metadata` asks the loaded plugin for capabilities and schema in the session it already uses for
  the parameter dump, without opening an editor. If the plugin has the API, the snapshot gets the optional top-level
  member `presentation` with both answers. If not, the member is absent, and the command prints one line that says the
  snapshot has no presentation schema. No negative answer is stored. [R :1444-1446; DS5; Clarifications Q6]
- **FR-019** Generation refuses, before writing anything, a schema that is not valid under the contract, names another
  plugin than the snapshot, has a tab group without exactly one default, has a parent that does not exist or a cycle, or
  has a `relatedParameters` entry that is not a parameter ID of the snapshot. The message names the element. [principle
  "every contract is checked where it is read"; add. §12]
- **FR-020** Generating twice from the same bundle gives the same bytes. The change report between two snapshots lists
  elements added, removed and changed, by ID. [R :20-22, "a plugin update must make it possible to regenerate"]

### Demo file, format specification and validator

- **FR-021** The demo-file actions stay as they are: `presentation` with an element maps to
  `perform_presentation_action`; the element-less `clear_all_highlights` and `reset_presentation_state` map to the
  operations of that name; `select_page` shows that page (DS7), and the engine sends it as one
  `set_presentation_state`. No other operation can be asked for in a file: schema, state, capabilities, set state and wait
  stay with the engine, the validator and the command line. [R :1438-1441; Clarifications Q1]
- **FR-022** A segment's `entry` gains two optional members: `pageId`, a catalog page, and `panels`, a list of at most 64
  `{elementId, expanded}` with each element at most once. They are applied before recording (FR-036 steps 6 and 7).
  Without them the segment starts on the plugin's default page and with its default panels. A file without these members
  means exactly what it means today, so the schema version stays 1. A member of `panels` must be on a page that shows after
  `entry.pageId` (FR-026); the author expands any other panel on camera after selecting its page. [R :1453-1454; add. §8.1
  steps 6 and 7; Clarifications Q2, Q5]
- **FR-023** `select_page` and `entry.pageId` resolve to the element that has the page's ID and the type `tab` and offers
  `select`; its ancestor tabs are found through `parent`. If the page exists and no such element does, the rule is
  `action_not_supported`, and `allowed` lists the pages that can be shown. An ID that is no page stays `unknown_page`.
  [DS7]
- **FR-024** The checks that exist (`unknown_element`, `unsupported_action`, `invalid_action_arguments`,
  `presentation_unavailable`, `src/validator/rules.ts:105-120`) now run in every command, because every command supplies
  the stored schema (`validate`, stage 1 of `run`, `export-pack`) or the live one (stage 2 of `run`). `entry.panels` goes
  through the same checks, with `expand` or `collapse` as the action. The fix hint of `presentation_unavailable` names both
  causes of a missing schema, a snapshot made before this phase and a plugin build without the Presentation API: run
  `metadata` again, with a build that has the API. [R :1443-1444, :1484-1485; Clarifications Q6]
- **FR-025** An element-less action is refused as `unsupported_action` when no element of the schema offers the actions
  it needs: `clear_all_highlights` needs the capability `highlighting`; `reset_presentation_state` needs only a schema.
  [add. §4.1 capabilities]
- **FR-026** New rule `element_unavailable` (error): the action's element is on a tab that is not selected at that point
  of the segment, or is inside a collapsed panel or section (any ancestor through `parent`; the panel itself is not inside
  itself). A panel or section that neither declares `default.expanded` nor offers an action that changes its expansion
  cannot collapse: it hides nothing, and no check expects an `expanded` value of it (all 14 sections of Profundum; Phase 11
  `spec.md:345`, "Profundum has no `expanded` property"). The validator starts from the schema's default tabs and default expansions, applies `entry.pageId` and then
  `entry.panels`, and follows `select_page` (the page's tab and all its ancestor tabs become selected), `select` of a tab
  (that tab only), `expand` and `collapse`, `open` and `close` of a panel (their synonyms), and
  `reset_presentation_state` (all defaults). A `select` of a tab is judged by the contract's own rule, that its group's
  parent is visible, and by the collapsed-panel rule. A member of `entry.panels` on a page that is not showing after
  `entry.pageId` is refused under the same rule. A collapsed outer panel does not refuse a member of `entry.panels`,
  because nothing of it happens on camera and the plugin accepts it. The finding names the tab that must be selected or the
  panel that must be expanded first. [DS7, DS10; C :367-377; Clarifications Q3, Q5]
- **FR-068** New rule `too_many_highlights` (error): a `highlight` would make more highlights show at once than the
  capabilities' maximum. The validator counts per segment, from none, by element (highlighting an element again replaces
  its highlight and its duration, and adds none). A highlight stops counting at `clear_highlight` of its element, at
  `clear_all_highlights`, at `reset_presentation_state`, when a followed tab switch hides its element (FR-026), and, when
  it has a `durationMs`, once its end lies more than `settleMs` (300 ms) in the past: its time starts when the plugin draws
  it, which may be that much after its cursor time. Collapsing a panel clears nothing, as in the plugin. Narration holds
  lengthen a timed highlight and move the later actions (`src/engine/compile.ts:127-143`); the verdict holds for the
  compiled timeline with any holds. The finding names the highlights that are showing. [DS10; C "Highlighting";
  Clarifications Q3]
- **FR-027** `FORMAT.md` changes in the same step as the schema and the rules. [R :1440-1441; the rule "the format
  specification and the schema move together"] It gains:
  - the two entry members, and the statement that a segment without them starts on the default tabs and with the default
    panels, which the catalog marks (FR-030);
  - `select_page` as a usable action, and how it differs from `presentation: select` (DS7);
  - one worked example for each of the ten element actions and the two element-less ones;
  - the rules `element_unavailable` (hidden tabs, collapsed panels and the start-page limit of `entry.panels`) and
    `too_many_highlights` (how highlights are counted, FR-068), and the reworded condition for `presentation_unavailable`
    ("the catalog lists no element") with its two causes (FR-024);
  - the chapter on the four timing classes in full, including DS8, DS12 and what "completed" means for each action;
  - in the example of `scroll_to`: an element inside a scroll container is scrolled to before it is highlighted, because a
    highlight that nobody can see fails the take (FR-046);
  - the chapter "Failed actions" (`authoring/FORMAT.md:750-768`), which names every cause today and would be wrong
    otherwise. It adds a presentation action that fails, completes late or whose result is not shown by the plugin, and
    these causes of `entry_state_failed`: the presentation schema or state cannot be read, highlights are not cleared,
    popups are not closed, `entry.pageId` or a member of `entry.panels` is not reached, or the final check disagrees. It
    says that such a finding also carries the contract's error code (FR-051).

  `AUTHORING.md` explains how to read the elements in `catalog.json`, their defaults included. Every example still
  validates.
- **FR-028** The addendum's `show_filter_cutoff` (add. §10.1) becomes a fixture demo file: the same five actions, in the
  same order, with the addendum's values, in the names of today's schema. [R :1442-1443]
  1. `presentation` `select` on `main.filter_tab`;
  2. `presentation` `highlight` on `filter.cutoff_control` with the style `demo_focus` and no duration;
  3. `set_parameter` `filter.cutoff` to 0.75, as an instant set;
  4. `play_note` 36, velocity 100, 3000 ms;
  5. `presentation` `clear_highlight` on `filter.cutoff_control`.

  Only what the format requires is added: the `wait`s, the narration entry and the file's own header members.
- **FR-029** The validation report names the schema it was checked against, in a new optional member with `pluginId`,
  `schemaRevision` and `schemaGeneration`. Today the identity is only on the in-memory validation result
  (`src/validator/gate.ts:189-199`); the report does not carry it, and its schema is closed. The member is absent when no
  schema was accepted. [S4; "an unvalidated file is never replayed"]

### Authoring pack

- **FR-030** `catalog.json` gains the optional members `elements`, `highlightStyles` and `maxHighlights`, taken from the
  stored schema and capabilities. Each element has `id`, `type`, `name` (the schema's label), `description`, `parent`,
  `actions`, `relatedParameters` and, where the schema declares it, `default` (`selected` for a tab, `expanded` for a
  panel or section). The author needs the defaults, because FR-026 judges by them. No size, position or other geometry is
  exported. Without a stored schema `elements` is an empty list. [R :1447-1450]
- **FR-031** The validator's lookup tables (`src/validator/tables.ts:15-25`) gain the elements with their actions and
  defaults, the highlight styles and the highlight limit, from the same schema and capabilities the rules judge by. The action table is
  built from it: an element action is `supported` when at least one element offers it, an element-less one by FR-025,
  `select_page` when at least one page has its tab. [R :1448; the roadmap rule "the validator's lookup tables are the
  source of the catalog"]
- **FR-032** The completeness check of Phase 8 (`src/authoring/complete.ts`) compares the catalog with those tables in both
  directions: every element, action, default and highlight style, and the value of `maxHighlights`. A name or value that
  one side lacks or holds differently stops the export and is named. [R :1223, :1483-1484]
- **FR-033** `authoring/examples/profundum/` gains one example per presentation action Profundum offers (`select`,
  `open`, `close`, `highlight`, `clear_highlight`, `show_tooltip`, `hide_tooltip`), one for each of the two element-less
  actions, and one for `select_page`. The complete example gains presentation actions; a version without them stays, for
  a pack without a schema. The export includes the examples that fit the snapshot (DS11), and every exported example
  validates with no error, no warning and no note. The coverage rule of `src/authoring/examples.ts`, one example per
  supported action, covers the presentation actions too. When the snapshot holds no schema, `export-pack` prints one line
  that says so. [R :1450, "the pack's complete example gains presentation actions"; Clarifications Q6]
- **FR-034** The export's size line and the record of the lane state the catalog size with and without elements. [Phase
  8 DS7]

### Engine: before the recording

- **FR-035** `run` validates twice, as today. Stage 2 uses the live schema and capabilities (DS6). If the stored and the live schema differ
  in revision or in content, the run warns with both revisions, and only the result of stage 2 counts. A file that is
  invalid under the live schema stops the run as a validation failure before anything is recorded. Requests that change
  the editor carry the revision and generation the file was validated against. [R :1445-1446]
- **FR-036** Before each recording, after the entry state is reached and before the recorder starts, the engine runs the
  eight steps of add. §8.1 in order:

  | Step | What is done | Fails when |
  |---|---|---|
  | 1 Open the editor | rung 1, as today | the editor does not open |
  | 2 Discover the schema | `get_presentation_schema` (cached) | its identity is not the validated one |
  | 3 Query the current state | full `get_presentation_state`; kept for restoration and logged (FR-037) | error answer |
  | 4 Clear highlights | `clear_all_highlights`, then wait | not completed |
  | 5 Close popups | `reset_presentation_state`, then wait | not completed |
  | 6 Select the page | `set_presentation_state` for `entry.pageId`: its parent tabs, then the tab | any change not applied |
  | 7 Expand or collapse panels | `set_presentation_state` for `entry.panels` | any change not applied |
  | 8 Verify | full `get_presentation_state`: no highlight, popup or tooltip; the default tabs and panels, as changed by steps 6 and 7 | any difference |

  Steps 6 and 7 are recorded as `not_requested` when the entry asks for nothing. [R :1452-1455, :1488]
- **FR-037** The execution log of each attempt lists the eight steps with result and time. It also holds three states, each
  as the selected tabs and the expansion of every panel and section: `capturedState` (step 3), `verifiedState` (step 8)
  and `restoredState` (queried at the end of the cleanup, FR-048). A state that was never queried is absent. [R :1488]
- **FR-038** A failure in steps 2 to 8 fails the attempt before the recorder starts, as `entry_state_failed`, and names
  the step. It is retried by FR-050. [add. §11]
- **FR-039** Without the API, step 1 runs and steps 2 to 8 are recorded as `not_supported`. A file with parameters, notes
  and presets then runs as today. [R :1486-1487]

### Engine: during the recording

- **FR-040** `select_page`, the eight must-complete element actions and `reset_presentation_state` are issued at their time
  by the same loop that issues `load_preset`, one after another. A presentation action issued more than 50 ms late fails, as
  `load_preset` does (`src/engine/segment.ts`, `LATE_MS`). For a reset that waited (FR-043) the 50 ms count from the end of
  that wait; its deadline of FR-041 does not move. [R :1451; plan §10; DS13]
- **FR-041** A must-complete action has succeeded when three things hold: the operation ended `completed`; that was at
  most `settleMs` (300 ms) after its time; and a state query then shows the result of the table. [R :1451-1452, "the host
  does not assume success"]
  - "Its time" is the action's own cursor time, also for a reset that had to wait. The reason is the rule of
    `FORMAT.md`: the next fixed-time action may stand exactly `settleMs` later.
  - The request's `timeoutMs` is the time that is left at the issue. When nothing is left, the action is not issued and
    fails as too late.
  - At the end of a segment the same 300 ms apply, past the final cursor (DS12).

  | Action | State that must be shown |
  |---|---|
  | `select` | the tab is `selected` |
  | `select_page` | the page's tab and all its ancestor tabs are `selected` |
  | `open` / `close` of a popup | `open` is true / false |
  | `expand` / `collapse`, and `open` / `close` of a panel | `expanded` is true / false (on a panel these are synonyms, `presentation-api.md:211-214`) |
  | `show_tooltip` / `hide_tooltip` | `tooltipVisible` is true / not set |
  | `scroll_to` | the element is `visible`. The contract has no "in view" property; the log keeps the container's `scrollFraction` |
  | `reset_presentation_state` | as step 8 of FR-036, with the default tabs and panels |

- **FR-042** Parameter changes and notes after a must-complete action are uploaded only when it has succeeded. They keep
  the exact sample positions they have today: a presentation action moves no sound. [plan §10; Phase 10 DS4]
- **FR-043** A concurrent action is issued at the later of its own time and the success of the must-complete action
  before it. The 50 ms limit counts from there. Nothing waits for it, neither the next action nor an upload, with two
  exceptions: a `reset_presentation_state` is issued at the later of its own time and the end of the concurrent actions
  before it (DS8 b), and the take does not end while one is unfinished (DS12). A concurrent action must end `completed`
  within `settleMs` after its **issue**, not after its cursor time, or it fails: no other action is placed by its end. A
  highlight that a later action of the file removes has still completed. [DS8, DS12; FORMAT.md timing classes]
- **FR-044** A concurrent action does not divide the uploaded schedule. Today the schedule is cut at every live action
  (`src/engine/pieces.ts:109-142`); it is then cut at must-complete ones only. [plan §10.1]
- **FR-045** A `capture_marker` waits for a must-complete presentation action exactly as it waits for `load_preset`: it
  is recorded at the later of its own time and that action's success. It never waits for a concurrent action. If the
  success lies after the final cursor (at most `settleMs`, FR-041), the recorded content ends at the marker instead of at
  the final cursor, because the recorder refuses a marker outside the content (`src/capture/controller.ts:210-242`).
  [Phase 10 PD5; add. §10.1, "wait for a tab selection to complete before recording a close-up"]
- **FR-046** For each action that changed something on a page that shows, the take gets one `visibleChanges` entry, so that
  the existing check of the recording (Phase 9 FR-048, `ui_not_updating`) also covers what the plugin says it changed. [R
  :1409-1410, "integrate presentation operations with recording"; Phase 10 spec :97-98]
  - An action counts when at least one state event of its operation is about an element that is `visible` before or after
    the change, a change of `visible` itself included. A change of an element that stays hidden does not count: a reset
    also changes hidden elements and reports it (`presentation-api.md:344-349`), and no pixel moves. Example: it puts a
    nested tab back while the page above that tab is not showing. The engine takes `visible` before the change from the
    state verified in step 8 of FR-036, brought up to date by every event since.
  - Its label is the action's path. Its sample is the one at which the action was **issued**, not completed: the check
    compares the frames after that sample with the last frame before it (`src/capture/verify.ts:325-341`), so a change
    drawn before its completion was reported would be missed otherwise.
  - The capture refuses a sample outside the content (`src/capture/controller.ts:226-231`). An action at the final cursor
    issued at most 50 ms after the content's end is entered at the content's end. One issued later than that (a concurrent
    action that waited, DS12) gives no entry: its change is not part of the content.
  - An action that changed nothing (already open, already selected) gives no entry. A highlight that ends by its own
    duration gives none either: no action caused that change.
- **FR-047** The execution log records for each presentation action: element, issue time, operation identifier, end
  status, completion time, and the checked state or the contract error. [R :1451-1452; plan §18]

### Engine: after the recording, and failures

- **FR-048** The cleanup step `presentationReset` becomes real. After the processing has stopped and before the editor
  closes, on success, failure and abort alike, the engine resets the presentation state. If the plugin declares
  `state_restoration`, it then restores the tabs and panels captured in step 3, by the contract's rule
  (`presentation-api.md:613-628`), queries the state, writes it to the log as `restoredState` (FR-037) and compares it with
  `capturedState`. In a recorded run the restore normally changes nothing: every attempt opens a new editor
  (`src/engine/segment.ts:563`), a new editor starts in the default state (`presentation-api.md:593-594`), and the reset
  leaves that same state. SC-019 therefore proves the restore outside a recorded run. Results: `ok`, `failed`, `skipped`
  (host or editor gone) or `not_applicable` (no API). A failure here is a warning; the recording stays valid, and the
  session is not used again, as for any failed cleanup step. [R :1455; add. §8.2]
- **FR-049** No failed presentation action is ignored. A failed must-complete or concurrent action ends the attempt,
  releases the notes, resets the presentation state, and its recording is not used. Later segments still run. [R
  :1456-1457; add. §11]
- **FR-050** What happens next follows the contract's dispositions (`presentation-api.md:640-656`), except for
  `element_unavailable` (DS9):

  | Contract error | Reaction |
  |---|---|
  | `action_execution_failed`, `operation_timeout` | one more attempt, then the segment fails |
  | `editor_unavailable` | one more attempt, which opens the editor again |
  | `schema_revision_mismatch` | fetch the schema, validate and compile again; invalid now: the run stops as a validation failure; else one more attempt |
  | `unknown_element`, `unsupported_action`, `invalid_action_arguments`, `element_unavailable` | no retry; reported for the file's author |
  | `operation_cancelled` | no retry; reported with its reason, for example `superseded` or `editor_closed` |
  | `unsupported_api_version` | cannot occur inside a run: FR-002 reports the API as not supported |

  A state query that disagrees after `completed`, and a completion that is too late, count as
  `action_execution_failed`. There is one retry budget, the run configuration's `retries` (0 to 3, default 1). Every "one
  more attempt" of this table counts against it, together with the further attempts for any other cause. One segment gets
  at most one further attempt for the same contract error code, also when `retries` is 2 or 3: a second failure with that
  code ends the segment. With `retries: 0` nothing is repeated. [DS9; Clarifications Q7]
- **FR-051** Every failed presentation action is reported in the form of a validation finding: the action's path in the
  file, the element, the action, the contract's error code with its reason, the message and a fix hint. The user can
  paste it back to the author. The code is a separate field; the rule stays `action_failed` (or `entry_state_failed`
  for an entry). [R :1457-1459]
- **FR-052** A plugin that sends `schema_changed` during a run is handled as `schema_revision_mismatch` before the next
  attempt starts. [R :1415-1416]
- **FR-053** The engine and the validator contain no element ID, page name or plugin name. [principle "no plugin-specific
  knowledge"]
- **FR-069** A change that the plugin reports without an operation identifier while a take is recording does not fail the
  attempt by itself. The take is kept, and the run record and the run report get the warning
  `presentation_changed_unexpectedly`, which names the element and the time in the segment. A change is one of `selected`,
  `open`, `expanded`, `highlighted`, `tooltipVisible` or `scrollFraction` against the state the engine tracks (FR-046);
  a `visible` or `available` flip is a consequence and gets no warning of its own. The expected end of a timed highlight,
  its removal no earlier than its `durationMs` after its issue, gives no warning. A must-complete check that no longer
  agrees still fails the attempt (FR-041). [C "Events", emission rule 3; Clarifications Q8]

### Command line

- **FR-054** `krate-demo presentation <operation> <projectDir> --host <exe>` runs one of the eight operations, named as in
  the roadmap's table, on the project's plugin. It starts a host, loads the plugin by the project's explicit path, opens
  the editor only when the operation needs one, prints the result as one JSON document on stdout (FR-070), resets the
  presentation state when it changed it, and shuts the host down. The session gets the `seeds` and the `zoomSeed` of the
  project's run configuration, as `run` passes them (`src/engine/segment.ts:255-263`): a plugin's editor may start an
  update check when it opens, and the seed is what keeps it off the network. An operation that needs an editor is
  therefore refused with exit code 2, before a host starts, in two cases: the project has no run configuration, or its run
  configuration has no `seeds` member (the member is optional, `src/engine/run-configuration.ts:26`). An empty list is
  accepted: with it the project's author says that this plugin needs no seed, as for the fixture. [R :1421-1423, :1479;
  Safety]
- **FR-055** Options carry the contract's fields: `--element`, `--action`, `--style`, `--duration-ms`, `--timeout-ms`,
  `--change <element>:<property>=<true|false>` (repeatable), `--operation-id`. `--timeout-ms` (1 to 60000, default 5000) is
  the longest the command waits for the end of one operation (FR-070). `--hold-ms <n>` (1 to 60000, only with an operation
  that opens the editor) is the one option that is not a contract field. No option takes a position. [R :1479;
  Clarifications Q4]
  - `--before <step>` (repeatable) runs a step first, in the same host. A step is
    `perform_presentation_action:<element>:<action>`, `clear_all_highlights` or `reset_presentation_state`; anything else
    is wrong usage. No file format is added.
  - It is needed because an operation identifier or a highlight does not outlive the host. Without it
    `wait_for_presentation_operation` could never be shown to work. That operation takes the identifier of the last
    `--before` step when `--operation-id` is left out.
- **FR-056** Exit codes follow the existing table (`src/cli/usage.ts`): 0 done; 1 the plugin answered with a contract
  error, an operation that was waited for ended `failed` or `cancelled` or did not end in time (FR-070), or the plugin has
  no API (except `get_presentation_capabilities`, which then prints the empty report and exits
  0); 2 wrong usage, including an unknown operation, which lists the eight; 4 the host failed; 5 interrupted; 6 a
  precondition failed, including a run in progress for the project. [R :1479-1480]
- **FR-057** The command writes no project artifact and records nothing. It is for tests and exploration, and no recorded
  run uses it (roadmap :334-335). The live calls the engine makes itself in a recorded run are DS13.
- **FR-070** For an operation that changes something (`perform_presentation_action`, `set_presentation_state`,
  `clear_all_highlights`, `reset_presentation_state`) the command waits for the end of the operation, at most
  `--timeout-ms`, and prints the plugin's first answer and the final operation record in the one JSON document; when the
  time is up, the record is the one with the last status. It exits 1 when the operation ends `failed` or `cancelled`, or
  when the time is up. `wait_for_presentation_operation` exits by the same rule. Each `--before` step is waited for in the
  same way, and one that fails or runs out of time ends the command with exit 1 before the next step. The exception is the
  last `--before` step before `wait_for_presentation_operation`: that operation itself waits for it. With `--hold-ms <n>`
  the editor stays open for n ms with the result showing, after the wait and before the reset. [Clarifications Q4]

### Fixture plugin, checks and CI

- **FR-058** The fixture plugin's presentation schema is brought in line with its sidecar, so that FR-019 holds for it:
  - Its plugin identifier becomes `fixture`, the sidecar's `plugin.id` (`tests/fixtures/metadata/fixture-sidecar.json`).
    Today it answers `krate_demo_fixture` (`fixture-plugin/src/fixture_provider.cpp:57`), and both FR-019 and
    `src/validator/presentation-intake.ts` refuse such a mismatch. The probe variant (`:55`) becomes `fixture_probe`. The
    provider changes, not the sidecar: that is one constant, while the sidecar's ID is also in the demo files, snapshots
    and tests of Phases 6 to 14.
  - Its related parameter `gain` (`:94`) becomes the parameter ID of the sidecar, `output.gain`. [FR-019]
- **FR-059** The fixture's sidecar names two pages by the fixture's tab elements, `main.controls_tab` and
  `main.about_tab`, in place of its one page `page.main`, so that `select_page` is tested on the fixture too. [DS7]
- **FR-060** The fixture gains two elements that move something on the screen. The fixture is a test tool: no product
  plugin changes. [R :1382, :1475, :1511-1513]
  - A panel under its controls tab, collapsed by default, that really shows and hides a region, with `expand`,
    `collapse`, `highlight` and `clear_highlight`; it declares `panel_expansion`. The state property `open` is refused on
    it, as the contract says (`presentation-api.md:211-214`); the fixture's code allows it on a panel today
    (`fixture_provider.cpp:185-186`).
  - A scroll container under its about tab, with content larger than its view, and in it one region that is out of view
    at the start and offers `scroll_to`, `highlight` and `clear_highlight`; it declares `scroll_to_element` and reports
    `scrollFraction`. A reset scrolls it back to its start.

  With FR-058 this raises the fixture's `schemaRevision` to 2.
- **FR-061** Two checks prove that no coordinate route exists. [R :1477-1478; R13]
  - The input-injection check (`apps/krate-demo/probes/checks/no-input-injection.mjs`) also covers the host's production
    source and this phase's lane scripts. Today its roots (:23-41) hold the orchestrator source and the host's tests, not
    `apps/krate-demo/host/src`.
  - A new test walks the demo-file, catalog, snapshot, host-protocol and presentation schemas. It fails on any property
    with a name of the contract's list (`presentation-api.md:730-733`: `x`, `y`, `width`, `height`, `left`, `top`, `right`,
    `bottom`, `rect`, `bounds`, `origin`, `size`, `position`, `point`, `coordinates`, `pixels`, `handle`). The exceptions
    are a list of JSON Pointers in the test: the `width` and `height` of the editor-window messages and their log lines, and
    the `origin` of `plugin.edit`, which says who made the edit. All 14 exist today in the host-protocol schemas; none is added.
- **FR-062** `tools/lint-demo-no-ai.js` and `tools/lint-demo-plugin-names.js` stay green over the new code without a new
  exception. The first gains one rule, with a self-test case: no file under `apps/krate-demo/` outside `node_modules` has
  `mcp` as a word of its name or holds the MCP method names `tools/list` or `tools/call`. The existing rules only see MCP
  packages, not a server written by hand. The lint does not read the fixture plugin; the older check
  `apps/krate-demo/probes/checks/no-ai-no-network.mjs` does. That check therefore runs too, and its `ROOTS` (:23-32) gain
  `specs/krate-demo-phase12/evidence`. [R :1481-1482]
- **FR-063** Each new or changed schema has valid and invalid fixtures, is closed (no unknown members), and has its
  version checked where it is read. The protocol lock file is updated in the same step. [cross-cutting rule on contracts]
- **FR-064** No case in a local gate needs a real window, a recorder or a Profundum bundle. Headless editor tests use the
  fixture as today. Tests that need more are hidden (C++) or opt-in through an environment variable (TypeScript). A case
  that asserts on wall-clock time carries `[wallclock]` or `[performance]`; `tools/lint-wallclock-tags.js` does not scan
  `apps/krate-demo`, so the reviewer checks it. [task rule on lanes]
- **FR-065** CI: the jobs `orchestrator-windows` and `native-windows` of `demo-ci.yml` run the new cases. The second
  already builds Profundum with the API on and installs off, and runs the opt-in metadata case on it; that case now also
  covers the stored schema. No new job is added. [roadmap cross-cutting]
- **FR-066** Zero warnings (MSVC, `tsc` strict, `eslint --max-warnings 0`); clang-tidy on the changed files. [cross-cutting]
- **FR-067** The committed test snapshots follow. [FR-018, FR-033]
  - The fixture's snapshot (`tests/fixtures/demo-files/fixture-reference/`) is generated again after FR-058 to FR-060, with
    its new hash in the README. A build-stage agent does this with the host and the fixture it built.
  - Profundum gets a second snapshot beside the existing one, with the presentation schema, and its hash in the README. The
    existing file has none and stays unchanged; it is the "snapshot without a schema" of the tests. The new one is written
    by this phase's `krate-demo metadata` from the ON bundle that Phase 11's lane B11 built in the phase tree. The agent
    first checks the bundle against the SHA-256 in that lane's record, seeds the profile, opens no editor and builds no
    Profundum target. If the bundle does not match, the agent stops and the main loop runs lane B11 again.

---

## Success criteria

All are about Windows. "Contract tests" are the `node --test` files (`npm run test:contracts`), "vitest" is `npm test`,
both in `apps/krate-demo`. C++ cases are in `krate_demo_host_tests` or `krate_demo_fixture_tests` and run through
`node tools/run-gate.js`. Exact case names are fixed in the plan.

Three plugins serve the Catch2 cases of the host, and each criterion names its own:

- **fixture bundle**: the real `KrateDemoFixture.vst3`. In it every test seam holds its default (no delay,
  `fixture-plugin/src/fixture_test_seams.h:3-5`).
- **fixture core**: the same code compiled into the test and loaded through `HostTestAccess::loadFromFactory`, so that a
  case can set the delay per action and hold an operation open.
- **scripted double**: the existing `TestDoublePlugin`, extended with a presentation transport that a case scripts. It
  counts its calls and records their order and thread. It cannot fake an impossible plugin: its documents pass the
  contract's schemas, its event numbers rise, and it sends events only after negotiation.

"Headless editor" means the view attached without a window through `PluginUiCalls`, as in
`host/tests/settings_test.cpp:104-128`.

### Host and protocol

- **SC-001 Discover and cache.** Catch2, fixture bundle: after `plugin.load`, `getSchema` answers with all fixture elements
  and no editor open. Scripted double: a second call makes 0 further calls into the plugin. After `schema_changed`, after
  `state.reset`, and after unload and load, the next call makes exactly 1. [FR-001 to FR-003]
- **SC-002 Eight operations.** Catch2, fixture bundle: each of the eight methods succeeds with a headless editor, and each
  that needs an editor answers `editor_unavailable` without one. An unknown element answers `unknown_element`, with the
  contract document unchanged. [FR-009, FR-010, FR-013]
  - The messages this phase adds hold no address and no framework name (`HWND`, `VSTGUI`, `Steinberg`, `CView`, `CControl`,
    `CFrame`). Checked are the requests, responses and errors of the eight methods and every `presentation.events`. Older
    messages are not: `plugin.load` and `host.log` carry class IDs, and `state.capture` a SHA-256, all rightly.
  - An address is, inside a text member, `0x` followed by hexadecimal digits, or a whole word of 8 or more hexadecimal
    digits with at least one letter among them. A planted address of each form is found.
- **SC-003 Waiting.** Catch2. [FR-005, FR-006, FR-011]
  - Fixture core with a delay: a wait on a popup being opened returns after the popup's end event. During a wait 20 of 20
    `host.ping` requests are answered while the wait is still pending. That is a check of order, as in
    `host/tests/ipc_test.cpp:226-232`, not of time. A wait with a 50 ms limit on an operation held open answers
    `timed_out`, and the operation is still unfinished afterwards. Closing the headless editor ends a wait with
    `cancelled` and the reason `editor_closed`.
  - Fixture core: a wait on an identifier that was never given out answers `invalid_action_arguments` in the contract's
    document, at once. A wait on an operation that has already ended answers with its record, at once; with it `timeoutMs`
    1 and 60000 are accepted, and 0 and 60001 are refused.
  - Scripted double: with one unfinished operation, a reset sends exactly one `cancel_operation` before
    `reset_presentation_state`. With none it sends no cancel. A closing editor sends none either.
  - Fixture core in a real window, hidden case, lane C12: an operation still unfinished when the window closes ends as
    `editor_closed`, once by `editor.close` and once by `WM_CLOSE` sent from inside the test
    (`host/tests/window_test.cpp:196-208`). The bundle cannot show this: without a delay its operations end at the next 10
    ms tick (`fixture-plugin/src/fixture_editor.cpp:14`). So the case sets a delay of 60 s, and right before each close a
    wait of 1 ms must answer `timed_out` with a status that is not an end status, else the case fails.
- **SC-004 Events.** Catch2, scripted double: 5000 events sent in one burst arrive complete and in order, in notifications
  of at most 512. With 9000, 8192 arrive and `dropped` is 808. No bridge call is made from inside an event. [FR-007,
  FR-008]
- **SC-005 No API.** Catch2, with the double without a presentation interface: `plugin.load` succeeds, `getCapabilities` answers
  `supported: false` with an empty report, and the other seven fail with `presentation_not_supported`. With the scripted
  double refusing major 1 the reason is `unsupported_api_version`. A scripted answer that is no valid contract document
  gives `presentation_transport_failed`. [FR-002, FR-010]
- **SC-006 Audio is not touched.** Catch2. [FR-004, FR-042; add. §14.6 item 9]
  - Fixture bundle with a headless editor, `realtime` pacing, no assertion on time (as
    `KrateDemoHost_RealtimeRunsDeliverIdentically`, `host/tests/schedule_test.cpp:907`): 2000 blocks of 128 samples at 48 kHz
    with a gain ramp and notes, all uploaded before the start. Meanwhile 200 presentation operations run, each issued when
    the one before has ended. Unpaced, the blocks could all be over before the first operation is applied.
  - Bars of that case: all 200 operations end `completed`. At least 100 of them end while the count of processed blocks is
    above 0 and below 2000. The host's delivery log equals that of the same run, same editor, without operations (same
    entries, offsets and order). The two outputs null at -80 dB or lower over all frames, in the null form defined under
    SC-025.
  - Scripted double: the same 200 operations make 0 calls into the plugin from any thread but the UI thread.
  - Fixture bundle, paced in real time, one case tagged `[performance]`, in no gate and run alone in lane B12: with the 200
    operations 0 blocks are skipped, and the lateness bars of `KrateDemoHost_RealtimePacingBound`
    (`host/tests/pacing_test.cpp:269`) hold.
- **SC-007 Protocol contract.** Contract tests: 34 methods and 11 notifications match the lock file; valid and invalid
  fixtures for all new schemas; an older host's answer (26 methods, rung 1) is still valid. [FR-009, FR-012, FR-063]
- **SC-008 Rungs.** Vitest: with a rung-2 host the adapter performs an action; with a rung-1 host rung 2 is
  `not_available` and window operations still work; rungs 3 and 4 are refused by name; a failed rung-2 call makes 0 calls
  on another rung. A 60000 ms wait does not end the host early. [FR-014 to FR-017]

### Metadata, file and pack

- **SC-009 Stored schema.** Vitest: the snapshot of the fixture holds its schema; two generations are byte-equal; a plugin
  without the API gives a snapshot equal to today's; each defect of FR-019 is refused, naming the element, with no file
  written. Without the API, `metadata` prints the one line of FR-018. The change report between two schemas names one added, one removed and one changed element by ID. The parts that recordings depend on have the same hash with and without `presentation`. [FR-018 to FR-020,
  FR-058; Clarifications Q6]
- **SC-010 Rules.** Vitest, accept and reject fixtures. [FR-021 to FR-026]
  - A file with a `set_presentation_state`, state, schema, capabilities or wait action is refused.
  - Collapsed panel: an action on an element inside a panel that is collapsed by default is refused, and accepted after
    `expand`, after `open` and through `entry.panels`; refused again after `collapse`, `close` and a reset. A member of
    `entry.panels` on a page that is not the start page is `element_unavailable`, and accepted when `entry.pageId` shows its
    page.
  - A snapshot without a schema: the hint of `presentation_unavailable` names both causes.
  - `element_unavailable`: refused on a hidden page, accepted after `select_page`, after `select`, and through
    `entry.pageId`. From one top-level page, `select_page` of a page nested under another one is accepted, and so is a
    `highlight` on it afterwards. A `select` of that nested tab alone is accepted only when its parent is visible.
  - Each entry member. A page without a tab: `action_not_supported`, with exactly the pages that have one in `allowed`.
  - `clear_all_highlights` against a schema without `highlighting`: `unsupported_action`.
  - A missing element: `unknown_element` and a list of valid ones.
  - All earlier demo-file fixtures keep their verdict, except the ones that existed to show that `select_page` was
    unsupported, which are listed in the plan.
- **SC-011 Format specification.** Vitest: `FORMAT.md` has a worked example for all 12 presentation actions and
  `select_page`; each validates with 0 findings against the example catalog and schema; the timing table equals the one in
  code; the rule table lists every rule; the chapter "Failed actions" names `entry.pageId`, `entry.panels` and the
  contract's error code. The `show_filter_cutoff` fixture validates and compiles, and its five actions have the types,
  order and values of FR-028; SC-016 runs it. [FR-027, FR-028]
- **SC-012 Pack.** Vitest. [FR-030 to FR-033, FR-067]
  - Fixture snapshot, with examples under `tests/fixtures/authoring/examples`: every element and action of the schema is in
    `catalog.json`, and the exported defaults equal the schema's. One missing and one extra element, action and highlight
    style, a changed default and a changed `maxHighlights` each make the completeness check fail and name it.
  - Without a schema `elements` is empty, no presentation example is exported and `export-pack` prints the one line of FR-033.
  - Profundum: every file under `authoring/examples/profundum` validates with 0 errors, warnings and notes against the
    committed snapshot with a schema (FR-067). The files that use no presentation do so against the one without.
- **SC-013 Profundum pack.** Lane C12: `export-pack profundum` from the ON build lists all 275 elements with their
  actions, and 0 differ from the schema the plugin answers with. All its examples validate with 0 findings. The lane's
  snapshot has the same author's view and presentation schema as the committed one of FR-067. [FR-030 to FR-034, FR-067]

### Engine

- **SC-014 Eight steps.** Vitest with a scripted host: the calls before the recorder start are the eight steps, in order,
  for every attempt; the log holds each step, the captured and the verified state. With one step failing at a time (2 to 8), the
  recorder is started 0 times and the finding names the step. Without the API the recorder starts and steps 2 to 8 are
  `not_supported`. [FR-036 to FR-039]
- **SC-015 Must-complete.** Vitest: for each row of FR-041, the segment goes on when the state agrees and fails when the
  operation ended `completed` but the state disagrees; it fails at 301 ms and passes at 300 ms; nothing after the action
  is uploaded before it succeeded. `select_page` of a page nested under another top-level page sends one request with the
  ancestor tab first and succeeds. The same limits hold for an action at the final cursor. A reset that waited 200 ms for a
  highlight is sent with a `timeoutMs` of at most 100, passes when it completes 300 ms after its own time and fails at 301
  ms. When the highlight ends 300 ms after the reset's time, the reset is not sent and fails. [FR-021, FR-040 to FR-043]
- **SC-016 Concurrent.** Vitest: a highlight at the same time as a tab selection is issued after its success and within 50
  ms; the next must-complete action and all uploads are not delayed by a highlight that never ends; that highlight fails
  the attempt. A reset right after a highlight is issued after the highlight has completed, and the attempt succeeds. A
  file with only concurrent actions is uploaded in 1 piece. The `show_filter_cutoff` fixture, whose last action is a
  `clear_highlight` at the final cursor, runs to the end and succeeds. A `select` and a `highlight` at the final cursor,
  where the selection completes after 300 ms: the highlight passes when it completes 300 ms after its issue and fails at 301
  ms, and the take ends at most 650 ms past the final cursor. [FR-028, FR-043, FR-044; DS12]
- **SC-032 Markers.** Vitest: a marker at the same cursor time as a tab selection is recorded at the selection's success
  sample, not at its cursor time. When the selection fails, no marker is recorded. A marker after a selection at the final
  cursor is inside the recorded content. [FR-045]
- **SC-033 Visible changes.** Vitest with a scripted host: an action with a state event gives exactly one `visibleChanges`
  entry, with its path as label and its issue sample. An action that changes nothing and a highlight that ends by its
  duration give none. A scripted recording whose picture does not change at an entry fails with `ui_not_updating`. [FR-046]
  - Hidden changes: `select_page` of a nested page, `select_page` of another top-level page, then a reset that only puts the
    hidden nested tab back gives no entry for the reset, and the take passes. The same holds for a reset that only
    collapses a panel on a hidden page. A reset that changes a hidden tab and also closes a popup that shows gives one.
  - The end: a change issued at the final cursor lies inside the content. A highlight that waited for a selection and was
    issued more than 50 ms after the content's end gives none.
- **SC-017 Same sound.** Vitest: the uploaded items, put back on the segment's clock, are equal for a file with and
  without its presentation actions, for every engine fixture that has some. [FR-042, FR-044]
- **SC-018 Failures.** Vitest: each row of FR-050 gives its number of attempts and its end; the finding has path, element,
  action, code, message and hint; with `retries: 0` every failure gives one attempt; with `retries: 3` the same
  code twice ends the segment after 2 attempts, and two different retried causes each take one attempt from the one
  budget. After each failure notes are released before the reset, the reset comes before the editor closes, and the next
  segment runs. An `editor.closed` by the user while a highlight is unfinished fails the
  attempt, releases the notes, records the reset as `skipped` and names the highlight. A schema change between two segments
  leads to a new validation. [FR-049 to FR-052]
- **SC-019 Restoration.** [FR-037, FR-048]
  - Real fixture, opt-in host test, lane C12, because it opens an editor window. In one editor the test expands the panel
    and selects `main.about_tab`; the engine's own code captures; the test selects `main.controls_tab` and collapses the
    panel; the engine's code resets and restores. Every `selected` and `expanded` value then equals the captured one.
    Negative control, in the same test: after the reset alone the same comparison fails.
  - Vitest, a unit test of how the requests are built and nothing more: for a captured state with other tabs, a nested one
    among them, and an expanded panel, the engine sends exactly the expected `set_presentation_state` requests: ancestor
    tabs before what they show, at most 64 changes per request, the captured selections last. A failing restore gives a
    warning, keeps the recording and closes the session.
  - The recorded runs of SC-025 and SC-026: `restoredState` equals `capturedState` in every execution log. This shows that
    the cleanup ran and left nothing behind. It does not prove the restore, because both are the default state (FR-048).
- **SC-020 Logs.** Contract tests: execution logs, run records and validation reports with the new members validate,
  `capturedState`, `verifiedState` and `restoredState` among them; those written before this phase still validate. [FR-029,
  FR-037, FR-047, FR-048, FR-051]
- **SC-031 Two schemas.** Vitest with a scripted host: a live schema with another revision gives one warning with both
  revisions, and the report names the live one. A live schema without an element the file uses ends the run as a
  validation failure with 0 recordings started. With equal schemas there is no warning. Requests carry the validated
  revision and generation. [FR-029, FR-035]

### Command line, checks, real runs, CI

- **SC-021 CLI.** Vitest with a scripted host: usage, options and every exit code of FR-056; a malformed `--before` or
  `--change` exits 2; the seeds of the run configuration reach the session; an operation that needs an editor exits 2 with 0
  hosts started when that file is missing or has no `seeds`, and runs when `seeds` is an empty list; a listing of the
  project directory with hashes is equal before and after the command. Lane C12, because the command opens a real editor
  window: each of the eight operations against the fixture and against Profundum exits 0; an unknown element exits 1 and prints `unknown_element`. Vitest
  with a scripted host, for the waiting: the output holds the first answer and the final record; `failed`, `cancelled` and
  a wait that reaches `--timeout-ms` (5000 when absent) each exit 1; a failing `--before` step exits 1 with nothing after
  it run; every `--before` step is waited for except the last one before `wait_for_presentation_operation`; with
  `--hold-ms` the reset is sent no sooner than that after the wait ended, on a fake clock. [FR-054 to FR-057, FR-070]
- **SC-022 No coordinates.** `node apps/krate-demo/probes/checks/no-input-injection.mjs` and its `--self-test` exit 0 with
  `apps/krate-demo/host/src` and `specs/krate-demo-phase12/evidence` among the roots. The schema test of FR-061 finds 0
  properties outside its list of exceptions, every exception still exists, and a planted property fails it. [FR-013,
  FR-061]
- **SC-023 No AI, no plugin names.** [FR-053, FR-062]
  - `node tools/lint-demo-no-ai.js` (with the new MCP rule: 0 hits) and `node tools/lint-demo-plugin-names.js` exit 0,
    both with `--self-test` too. The diff of `package.json` adds no dependency.
  - `node apps/krate-demo/probes/checks/no-ai-no-network.mjs` and its `--self-test` exit 0, with
    `specs/krate-demo-phase12/evidence` among its roots. It covers the changed fixture plugin and the lane scripts.
  - Vitest: no element ID of the fixture's or of Profundum's committed schema, page IDs included, occurs in `src/` or
    `host/src/`; a planted one is found.
- **SC-024 Fixture panel and scrolling.** Catch2, `krate_demo_fixture_tests`: expand and collapse change the view and the
  reported state, and the property `open` is refused on the panel. The region in the scroll container is out of view, then
  in view after `scroll_to`, and `scrollFraction` has changed; a reset brings both back. The fixture's existing cases pass
  with revision 2. [FR-058 to FR-060]
- **SC-025 Real run on Profundum.** Lane C12, recorded with ddagrab: one demo file that selects two pages, one of them
  nested under a page that is not showing, opens and closes a popup, shows and hides a tooltip, highlights two controls and
  clears them, together with parameter ramps and notes. [FR-036 to FR-047; add. §14.5, §14.6 items 2 to 4 and 6 to 9]
  - The run exits 0. Every must-complete action is confirmed in the log at most 300 ms after its time, every concurrent one
    at most 300 ms after its issue.
  - The file has a capture marker for each of these views. A marker that shows a highlight stands at least 300 ms after the
    highlight's time and before its end, because a marker does not wait for a concurrent action. In the frame at each
    marker the main loop looks for the named page, popup, tooltip or highlight and answers yes or no in `judgement.md`. The
    criterion passes only when every answer is yes.
  - The recorded sound nulls at -80 dB or lower against a run of the same file without presentation actions. **The null
    form** is that of Phase 10 SC-001 (`specs/krate-demo-phase10/spec.md:964-973`, computed as in its `evidence/null.mjs`):
    per segment and channel, `20*log10(rms(a - b) / rms(a))` with `a` the run without presentation actions; both takes
    aligned at their `contentStartSample`; over that run's whole content interval; the worst channel counts. A channel whose
    `rms(a)` is below -60 dBFS fails the lane, so silence cannot pass.
  - Item 9 of add. §14.6: the host's log (`host-log.jsonl`) has a `block` record for every block index of the take (0
    skipped), as many as its `stop` line counts. It has at least one line for a presentation call, every such line names
    the thread `ui` (FR-004), and there is no `handler_call_on_audio_thread` line.
- **SC-026 Real run on the fixture.** Lane C12, recorded with ddagrab: one fixture demo file with a gain ramp and notes. It
  is the evidence for add. §14.6 item 5. [FR-048, FR-060]
  - It shows the page `main.about_tab`, scrolls to the region there, shows the page `main.controls_tab`, expands and later
    collapses the panel, highlights the gain control and the panel, opens and closes the mode popup, and shows and hides
    the gain tooltip.
  - The run exits 0, with every action confirmed as in SC-025. The log shows `expanded` true and then false, and a changed
    `scrollFraction`.
  - In the frames at the markers the panel's region is there and then gone, and the scrolled region is in view, judged as
    in SC-025. The sound nulls at -80 dB or lower against the run without presentation actions, in the null form of SC-025
    with its floor.
- **SC-027 Real run without the API.** Lane C12, with the OFF bundle of Profundum in `build/windows-x64-release`, loaded by
  path and not built by this lane. [FR-010, FR-039]
  - Before anything starts, the bundle exists and `node tools/check-presentation-absent.js` exits 0 on it, else the lane
    ends with exit 2. Its path, size, time and SHA-256 go into the record. Phase 11's lane U11 is what builds it.
  - The report is empty, the catalog lists no element, a file with parameters and notes records with exit 0, and a file
    with a highlight is refused before recording.
- **SC-028 Failure and abort in a real window.** Lane C12. The engine's reaction to a closed editor is SC-018. [FR-048 to
  FR-051]
  - Abort, in a real run: `abort` is written to the run's stdin while a popup is open, as in lane C10. The run exits 5; the
    popup had been confirmed open; after the cleanup 0 notes sound; no host process is left; the run record is `aborted`
    and `presentationReset` is `ok`.
  - Closed window, a hidden host case with the fixture bundle and three notes sounding: `WM_CLOSE` is sent from inside the
    test while a highlight is showing. Processing goes on. After `transport.panic` no note is held, and the 100 ms of the
    WAV that start one plugin tail after the panic are at or below -100 dBFS RMS (the metric of Phase 5 SC-011).
- **SC-029 Clean build and nothing installed.** Lane B12. [FR-066; Safety]
  - It builds the host, its tests, the fixture and the fixture's tests. The build log holds the compile line of every C++
    file the phase changed, because the script first deletes the object files of these targets.
    `node tools/check-build-warnings.js` exits 0 on the log.
  - It does not build, check or validate Profundum again: no source of Profundum changes, and Phase 11 SC-026 has passed for
    this bundle. The script reads that record instead (`specs/krate-demo-phase11/evidence/records/lane-b11/result.json`).
    The record must have `passed` true, `bundleCheck.exitCode` **1** (the interface is present; 0 or 2 would be a failure)
    and `pluginval.exitCode` 0. The bundle's SHA-256 must equal the recorded one before and after the build, and
    `git diff --name-only <its HEAD> HEAD -- plugins dsp cmake extern CMakeLists.txt` must be empty. Otherwise B12 ends with
    exit 2, and lane B11 runs again first. That is the only way the bundle is ever rebuilt.
  - A listing of the system VST3 folders and of `C:\ProgramData\Krate Audio` is equal before and after.
- **SC-030 CI.** Jobs `orchestrator-windows` and `native-windows` (`demo-ci.yml`) and `build-windows` / `test-windows`
  (`ci.yml`) are green on the roadmap pull request; `build-windows` shows that the OFF bundles carry no presentation code.
  No case in a local gate needs a real window, a recorder or a Profundum bundle: the compliance file lists every hidden and
  every opt-in case of the phase with the tag or environment variable that enables it. [FR-064, FR-065]
- **SC-034 Static checks.** `npm run typecheck` and `npm run lint` exit 0 in `apps/krate-demo`. `tools/run-clang-tidy.ps1`
  reports 0 warnings on the changed C++ files. `node tools/check-build-warnings.js` exits 0 on the log of every build the
  phase makes. [FR-066]

### Added by the clarifications

- **SC-035 Highlight count.** Vitest: with a maximum of N, N highlights are accepted and the next is refused with
  `too_many_highlights`, naming those showing. It is accepted after `clear_highlight`, `clear_all_highlights`, a reset, a
  tab switch that hides one, and for one timed highlight whose end is more than 300 ms past, and refused at 300 ms past. A
  second highlight of the same element adds none. Collapsing a panel frees none. A file accepted without holds has, compiled
  with holds, never more than N highlights showing. [FR-068]
- **SC-036 Unexpected changes.** Vitest with a scripted host: a state event without an operation identifier during a take
  keeps the take and gives the warning `presentation_changed_unexpectedly` with the element and the time, in the run record
  and the report. The expected end of a timed highlight, events of the engine's own operations and a `visible` flip alone
  give none; the removal of a timed highlight before its duration gives one. [FR-069]

### Acceptance lists of the addendum

| Add. §14.5: the host can ... | Proved by |
|---|---|
| discover and cache a plugin's schema | SC-001 |
| execute presentation actions through its API | SC-002, SC-021 |
| wait for required actions to complete | SC-003, SC-015, SC-032 |
| combine them with parameter automation | SC-017, SC-025 |
| combine them with MIDI playback | SC-017, SC-025 |
| restore a predictable initial state | SC-014, SC-019, SC-026 |
| clear all temporary highlights | SC-002, SC-014 |
| surface failed actions (under S1: to the user, in a form that can be pasted back) | SC-018, SC-028 |
| reject plans that name elements that do not exist | SC-010 |

The compliance file states add. §14.6 in these words: this phase closes items 2, 3, 4, 6, 7, 8 and 9 on Profundum and
proves item 5 against the fixture only; item 5 on a Krate plugin and item 1 close in Phase 13; item 10 closes in Phase
17. Items 1, 5 and 10 are not marked done here. For item 9 it cites SC-006, the log check of SC-025 and, for the plugin's
side, Phase 11 SC-020 (`Profundum_PresentationThreads`). It also states that `scroll_to` is proved on the fixture only and
stays open on a product plugin until Phase 19 or 20.

---

## Lanes that need the user or the main loop

No agent runs any of these, and none is in a gate. Each is a script under `specs/krate-demo-phase12/evidence/` with an
entry in `evidence/lanes.md` and its record under `evidence/records/`. Until its record exists, a compliance row says
`pending-lane`.

| Lane | Who | First | What is run | Record |
|---|---|---|---|---|
| B12 | main loop | Nothing else heavy running; the script checks that both install switches of the phase tree are OFF. The user does nothing: this tree installs nothing | The check of Phase 11's B11 record and bundle (SC-029); the object files of the targets deleted, then a capped build of the host, its tests, the fixture and the fixture's tests in `build/krate-demo-probes`; the warning check on the log; folder listings before and after; last and alone, the `[performance]` case of SC-006 | `records/lane-b12/`, with HEAD and the SHA-256 of each binary and of the ON bundle (SC-029, SC-006) |
| C12 | main loop, on the user's unlocked desktop, unattended | B12 passed for HEAD and its binaries still have the recorded SHA-256; the OFF bundle passes the check of SC-027. **The user** unlocks the desktop, turns notifications off, and leaves it alone during the lane | The hidden window cases of the host (SC-003, SC-028) and the opt-in host tests; `metadata` and `export-pack` for Profundum in a temporary project; the eight CLI operations on the fixture and Profundum; the recorded runs of SC-025 to SC-028; a check that no host process is left. Every project of Profundum has the seeded run configuration | `records/lane-c12/`: run records, execution logs, frames, `judgement.md`, catalog sizes, the null figures, the seed's hash before and after each session (SC-003, SC-013, SC-019, SC-021, SC-025 to SC-028) |
| CI | **user** | The user opens the one roadmap pull request into `main` | `orchestrator-windows`, `native-windows`, `build-windows`, `test-windows` | job log lines in the compliance file (SC-030) |

Each script ends with exit code 0 (passed), 1 (a check failed) or 2 (a precondition is missing; nothing was started). A
changed seed fails the lane.

Order: this phase's build stage, then Phase 11's lanes B11, W11 and U11, then B12, C12 and CI.

- W11 and U11 have passed **before B12 starts**, not before the build stage: both need the user, and this phase changes no
  plugin source, so neither lane's result depends on it (main loop, 2026-12-25; the draft had them first). If one of them
  fails, Profundum is fixed under Phase 11, B11 runs again and the snapshot of FR-067 is written again before B12. W11
  accepts only a B11 record that names the current HEAD, with the binaries of that record unchanged
  (`specs/krate-demo-phase11/evidence/lanes.md:28-29`). Every commit of this phase moves HEAD, and its builds replace the
  fixture tests in the same tree, so B11 runs again right before W11.
- W11 is the first look at the ON editor in a real window, and U11 builds the OFF bundle that SC-027 uses.
- If B11 runs again after B12 for any reason, B12 runs again before C12. If the bundle's SHA-256 has changed, the snapshot of
  FR-067 is written again first.

Not needed, and why:

- A new build of the ON bundle of Profundum, its bundle check and pluginval: Phase 11's lane B11 passed them on this source
  (SC-029).
- A build of an OFF plugin bundle in `build/windows-x64-release`, which would install and need the user to unload the
  plugin: no product source changes.
- `node tools/gen-screenshots.js`: no editor changes.
- The CPU lane: no plugin's `process()` and no part of the host's audio loop changes; SC-006's one timing case runs in
  B12. If `node tools/affected-tests.js --timing --base <ref>` nevertheless names a case, the main loop runs it alone.
- An authoring trial with an LLM: Phase 16. Voice files: none are used.

---

## Contracts

| Schema | Version and change | Written by | Read by, and where the version is checked |
|---|---|---|---|
| Host protocol (`contracts/host-protocol/`) | stays 1; 8 methods, notification `presentation.events`, 2 error names, `presentation.rung` 1 or 2 | host | `src/host/client.ts` and `adapter.ts`; the protocol version at `host.ready`, the rung in `host.capabilities`; pinned by `host-protocol.lock.json` |
| Presentation API contract (`contracts/presentation/`) | 1.0, unchanged; its documents travel inside the new methods | plugin | the bridge (negotiation, major 1); `src/validator/presentation-intake.ts` (`apiVersion.major`) |
| Metadata snapshot (`contracts/plugin-metadata/plugin-metadata.schema.json`) | stays 1; optional `presentation` | `krate-demo metadata` | validator, pack, engine; `parseSnapshot` checks the version |
| Demo file (`contracts/demo-file/demo-file.schema.json`) | stays 1; optional `entry.pageId` and `entry.panels`. **`FORMAT.md` changes with it (FR-027)**, and the schema bundled in the pack | the author, outside the application | the validation gate, `schemaVersion` |
| Validation report (`contracts/validation-report/validation-report.schema.json`) | stays 1; optional member with the identity of the presentation schema (FR-029) | the validation gate | the user, `run`, `validate`; `schemaVersion` |
| Catalog (`contracts/catalog/catalog.schema.json`) | stays 1; optional `elements` (each with an optional `default`), `highlightStyles`, `maxHighlights` | `export-pack` | the author; the completeness check, `schemaVersion` |
| Execution log and run record (`contracts/execution/`) | stay 1; `presentationReset` gains three results; optional members for the eight steps, the three states `capturedState`, `verifiedState` and `restoredState` (FR-037), the per-action result and the contract code in a finding; the run record's warning names gain `presentation_changed_unexpectedly` (FR-069) | engine | report and later phases; `schemaVersion` |

All additions are optional members or added enum values. Files written before this phase stay valid. An older build of
the application refuses the new members, because every schema is closed; no silent misreading is possible.

## Safety

- **Loading.** Plugins are loaded by explicit path from a build tree (`build/krate-demo-probes` in tests and lanes),
  never from a system VST3 folder.
- **Settings.** The host runs with `APPDATA` and `USERPROFILE` in its own session directory
  (`src/host/types.ts:294`), so a remembered zoom of the user is neither read nor written. C++ cases use
  `tests/test_helpers/scoped_settings_dir.h`.
- **No network.** A product plugin's editor starts its update check when it opens
  (`plugins/profundum/src/controller/controller.cpp:965-968`), and on an empty profile that is a network request and
  perhaps a banner in the picture. So every session and lane that opens such an editor runs on a redirected profile with a
  seeded `update_state.json`; a seed that changed fails the lane. The `presentation` command refuses to open an editor when
  the run configuration has no `seeds` member (FR-054).
- **Files.** Tests and lanes write projects to a temporary directory, and records to `evidence/records/`. The
  `presentation` command writes nothing. No test writes to a system plug-in folder, `C:\ProgramData` or the user's settings.
- **Stopping.** The existing order stays: schedule cleared, notes released, capture stopped, processing stopped. Then the
  presentation reset, then the editor closes, then the state reset. A presentation call that hangs cannot keep notes
  sounding, because they are released before it. A host that does not answer is killed by the client's timeout.
- **Threads.** Changes to the GUI run on the plugin's UI thread. Nothing on the audio thread knows about presentation.
- **Input.** No click, key or mouse move is ever generated, and no window but the plugin's own is touched. The hidden
  window cases send `WM_CLOSE` to the test's own editor window; that is a window message, not input.
- **Untrusted text.** Labels, descriptions and messages come from the plugin. They are length-checked by the contract,
  written as data, and never interpreted.
- **Never touched by a test:** the installed plugins, the user's running hosts, presets and settings, WSL.

## Edge cases

| Case | What happens |
|---|---|
| Invalid demo file, or one changed after validation | Refused as today: only a validation result bound to the file's hash reaches the engine |
| Unknown element, action, page or style | Refused before the run, with the rule and the valid values (FR-023, FR-024) |
| Element on a page that is not showing | Refused before the run with `element_unavailable`; the finding names the tab to select (FR-026) |
| Element inside a collapsed panel | Refused before the run with `element_unavailable`; the finding names the panel to expand (FR-026) |
| `entry.panels` names a panel off the start page | Refused before the run with `element_unavailable` (FR-022, FR-026) |
| `select_page` of a page nested under one that is not showing | Its ancestor tabs are selected first, in the same request (DS7) |
| Reset in the same moment as a highlight | The reset waits for the highlight to complete (DS8). It must still complete within 300 ms of its own time (FR-041) |
| Must-complete action or marker at the very end of a segment | Waited for, at most 300 ms past the final cursor (DS12, FR-045) |
| Highlight at the very end, right after a tab selection there | Waited for, at most 650 ms past the final cursor (DS12) |
| Reset that changes only hidden elements | No `visibleChanges` entry; the take passes (FR-046) |
| Highlight on an element scrolled out of view | The contract calls the element `visible` and the plugin accepts it. The picture does not change, so the take fails with `ui_not_updating`. `FORMAT.md` says to scroll to it first (FR-027) |
| Unknown parameter, preset or pattern; ramp on a parameter that is not automatable | Unchanged: the existing rules apply (Q15) |
| Snapshot made before this phase, plugin has the API | Presentation actions are refused as `presentation_unavailable`; the hint names both causes and says to run `metadata` again (FR-024) |
| Snapshot has a schema, the loaded plugin has none | Stage 2 refuses the presentation actions; nothing is recorded. A file without any runs (FR-035, FR-039) |
| Stored and live schema differ | Warning, and the live one decides (FR-035) |
| Schema changes during a run | Validated and compiled again before the next attempt (FR-050, FR-052) |
| Action asks for what is already so | Success without a state event; no `visibleChanges` entry (FR-046) |
| Popup open when a tab is selected | The plugin closes it (`presentation-api.md:367-377`); a later `close` succeeds as a no-op if it is still on the visible page, else it is refused by FR-026 |
| Second popup or tooltip while one is showing | The plugin closes the first; no failure (`presentation-api.md:379-383`) |
| A second changing request while a popup is still opening | The must-complete rule prevents it in a run. From the CLI the plugin cancels the first with `superseded` |
| More highlights than the plugin allows | Refused before the run with `too_many_highlights` (FR-068). If the plugin still refuses one at run time: `action_execution_failed`, handled by FR-050. The catalog states the limit |
| Timed highlight still showing at the segment's end | Allowed; the cleanup removes it |
| Narration lengthens a highlight | The compiled duration is sent, as Phase 14 computes it |
| Plugin crashes or hangs during a presentation action | The host dies or is killed by the timeout; the attempt fails as `host_failed`, as today; the cleanup records `skipped` |
| Someone closes the editor during a run | The plugin ends unfinished operations as `editor_closed`; the attempt fails; notes are released (SC-018, SC-028) |
| Someone clicks in the plugin during a run | The plugin reports the change without an operation. A must-complete check that no longer agrees fails the attempt; otherwise the take is kept with a warning that names the element and the time (FR-069) |
| Notes on after an abort | Released before the presentation reset (Safety) |
| Recorder not running or failing | Unchanged (Phase 9 and 10); the initial state runs before the recorder starts, so its failure costs no recording |
| Older host | Rung 2 `not_available`, named; the rest works (FR-017) |
| Catalog or contract version not known | Refused where it is read, naming both versions |
| Voice file missing or of the wrong length | Not reached by this phase (Phase 14) |

---

## Existing repo pieces

Read for this spec. Paths without a root are under `apps/krate-demo/`.

| File | What it is | Phase 12 |
|---|---|---|
| `plugins/shared/src/presentation/vst3/presentation_host_adapter.h:24-73` | host-side adapter: typed calls for the 11 contract operations, event callback | used by the bridge, unchanged |
| `host/src/protocol.cpp:19-46` | method table, 26 rows with thread and `needsPlugin` | 8 rows |
| `host/src/host_methods.cpp` (`capabilities` :259) | request handling, continuations, `state.reset` | new methods, rung 2, bridge lifetime |
| `host/src/plugin_session.cpp:394-420` (`releaseInstance`) | releases component and controller on the UI thread | the bridge goes before the controller |
| `host/src/errors.h`, `rpc_server.h`, `ui_dispatcher.h`, `plugin_ui_calls.h` | host errors, notifications, UI posting, the one wrapper for controller calls | two error names; the rest reused |
| `host/CMakeLists.txt:28-45` | `krate_demo_host_core`, host version 0.2.0 | new source, links `krate_presentation_vst3`, new version |
| `contracts/host-protocol/` with `host-protocol.lock.json` | schemas and lock: 26 methods, 10 notifications | additions |
| `src/host/types.ts:203-218`, `:292-303`; `adapter.ts:210`; `client.ts:45-57` | capabilities, window port, request timeouts | rung type, new port, wait timeout |
| `src/presentation/index.ts:103-109` | rung 2 rejected "until Phase 12", rungs 3 and 4 refused | rung 2 real |
| `src/metadata/generate.ts`, `snapshot.ts`, `types.ts`, `diff.ts` | snapshot generation and change report | stored schema |
| `src/project/parts.ts`, `kinds.ts:46` (`REPLAY_INPUTS`) | what makes a recording stale; the bundle hash is included | unchanged; a changed schema means a changed bundle |
| `src/validator/tables.ts:15-32` | the lookup tables; `select_page` and `presentation` not supported "before Phase 12" | support, elements and styles from the schema |
| `src/validator/host-profile.ts:22-27` | `presentationRung: 1`, `pageSelection: false` | rung 2, page selection |
| `contracts/validation-report/validation-report.schema.json` | closed; no member for the presentation schema | one optional member |
| `src/validator/semantic-host.ts:40`, `:112-136` | element checks, `action_not_supported`, `presentation_unavailable` | page join, capability check, new rule |
| `src/validator/rules.ts:100-120` | the rule table | `element_unavailable`, `too_many_highlights`, the hint of `presentation_unavailable` |
| `src/validator/gate.ts:35-42`, `:91`, `:174-199` | takes a schema; its identity is on the in-memory result, not in the report | supplied by every command; identity in the report |
| `src/validator/presentation-intake.ts:55-88` | accepts or refuses a supplied schema | reused |
| `src/validator/types.ts:68-92` | the 12 presentation actions and their timing classes | unchanged |
| `src/cli/validation-inputs.ts` | builds the validation context, without a schema | adds the stored schema |
| `src/authoring/catalog.ts`, `complete.ts`, `examples.ts:31`, `build-pack.ts` | catalog, completeness, examples (none for presentation) | elements and examples |
| `authoring/FORMAT.md:567-604`, `:648-760`; `authoring/AUTHORING.md` | the format, timing classes, failed actions | FR-027 |
| `contracts/demo-file/demo-file.schema.json:46-64`, `:206-245` | `entry`, presentation actions | two entry members |
| `src/engine/compile.ts:35-53`, `:127-157` | live actions with timing class and highlight length | entry members; tab of a page |
| `src/engine/pieces.ts:109-142` | cuts the schedule at every live action | cut at must-complete ones |
| `src/engine/segment.ts:558-596`, `:640-729`, `:742-768` | open, record, poll loop, finish; :708 throws for any live action but `load_preset`; :759 empty `visibleChanges` | initial state, actions, changes |
| `src/engine/run.ts:325-380` | session, stage 2, one compile, segments | live schema; compile again after a schema change |
| `src/engine/cleanup.ts:20`, `:102`, `:146`; `execution-log.ts:106`; `failure.ts:15`, `:66`; `categories.ts` | `presentationReset: 'not_applicable'`; retry classes | real step; contract codes |
| `contracts/execution/execution-log.schema.json:157-165`, `run-record.schema.json:57-65` | the same as a constant | results |
| `src/cli/usage.ts` | commands and exit codes | `presentation` |
| `fixture-plugin/src/fixture_provider.cpp:55-57`, `:88-99`, `:185-186`, `:258`; `fixture_ids.h:32` | plugin ID `krate_demo_fixture`, 5 elements, revision 1 | plugin ID `fixture`; panel and scroll container; revision 2 |
| `tests/fixtures/metadata/fixture-sidecar.json`; `tests/fixtures/demo-files/{fixture-reference,profundum}/` | sidecar with one page; committed snapshots | two pages; FR-067 |
| `host/tests/test_double_plugin.h`, `host_test_support.cpp:612-632`, `window_test.cpp:196-208` | in-process test double, loading of bundle and double, `WM_CLOSE` helper | presentation transport for the double; reused |
| `src/capture/verify.ts:325-341`, `controller.ts:210-242` | the visible-change check; refusal outside the content | used, unchanged |
| `plugins/profundum/demo/metadata.json`, Profundum's presentation provider (Phase 11) | page IDs equal tab IDs; 275 elements | used, unchanged |
| `probes/checks/no-input-injection.mjs:23-41` | injection scan; `host/src` is not among its roots | roots added |
| `probes/checks/no-ai-no-network.mjs:23-32` | AI and network scan of the probes, the fixture plugin and the Presentation API | one root added |
| `tools/lint-demo-no-ai.js`, `tools/lint-demo-plugin-names.js` | no AI; no plugin names in application source | one MCP rule in the first; the second unchanged |
| `.github/workflows/demo-ci.yml:49`, `:212`; `ci.yml:480`, `:1689` | the four Windows jobs | runs the new cases |

## New components

Names are proposals; the plan fixes them.

| Module / file | Purpose |
|---|---|
| `host/src/presentation_bridge.{h,cpp}` | FR-001 to FR-008: adapter, cache, operation tracking, event queue |
| `host/src/presentation_methods.{h,cpp}` | FR-009 to FR-013: the eight methods and the wait |
| `contracts/host-protocol/presentation-*.schema.json` with fixtures | one schema per method, one for the notification |
| `src/validator/presentation-state.ts` | FR-023, FR-026, FR-068: page to tab; selected tabs, expanded panels and showing highlights at each action |
| `src/engine/presentation.ts` | FR-036, FR-041, FR-048: eight steps, expected state, restoration |
| `src/cli/presentation.ts` | FR-054 to FR-057 |
| `authoring/examples/profundum/action-select_page.json`, `action-presentation-*.json` | FR-033 |
| `tests/fixtures/demo-files/` additions | `show_filter_cutoff`, rule fixtures, engine fixtures, the Profundum snapshot with a schema (FR-067) |
| `host/tests/`: scripted presentation transport of `TestDoublePlugin`, an in-process factory for the fixture core, new cases | SC-001 to SC-006, SC-028 |
| `tests/unit/` additions, one opt-in host test | success criteria |
| the coordinate-name test and the element-ID test | SC-022, SC-023 |
| `specs/krate-demo-phase12/evidence/lane-b12-build.mjs`, `lane-c12.mjs`, `lanes.md` | the lanes |

---

## Review notes

No review issue was rejected. Where two issues asked for different things, or the spec solved one in another way:

- **Sample of a visible change (FR-046).** One issue asked for the completion sample, another for the issue sample. The issue
  sample is right: the check needs a frame from before the change as its reference.
- **Closing the editor (FR-006).** Cancelling before a close was dropped, so the reason is `editor_closed` for every close.
- **`schema_changed` (SC-001).** It is sent by the scripted double. The fixture needs no way to change its schema at run time.
- **`--before` (FR-055).** It is a repeatable option, not a file, so no new contract is added.
- **The 300 ms limit (FR-041, FR-043, DS12).** For a must-complete action it counts from the cursor time, because the next
  note may stand 300 ms later. For a concurrent one it counts from the issue. The most past the final cursor is 650 ms, not
  the 600 ms of the issue: the 50 ms of allowed lateness lie between the two waits.
- **Exit code of the bundle check (SC-029).** The lane no longer runs the check. It requires the recorded exit code 1 of
  lane B11.
- **A change after the content's end (FR-046).** Not raised by an issue. It follows from the 650 ms: the capture refuses such
  a sample, so the action gives no entry.
- **Seeds (FR-054).** The command refuses a run configuration without `seeds`, but accepts an empty list, so that the fixture
  needs no invented seed. `run` keeps its present behaviour.
