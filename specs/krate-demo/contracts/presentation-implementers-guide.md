# Krate Presentation API: the implementer's guide

How to give a Krate Audio plugin the Presentation API, version 1.0.

The rules are in the contract, `specs/krate-demo/contracts/presentation-api.md`. This guide says where things are, what a
plugin has to write, and how to prove that it works. It names a section of the contract in quotation marks and does not
repeat its text. Where the two differ, the contract is right and this guide has a defect.

"The helper" is the library below `plugins/shared/src/presentation/helper/`. "The probe" is the conformance suite,
`tests/test_helpers/presentation_conformance_probe.h`. Every path is relative to the repository. The Presentation API is
built on Windows only (part 8).

The work, in order:

1. Write the element table and the parameter texts (parts 5 and 6).
2. Write the editor adapter: a small class that selects tabs, moves panels and opens the preset browser (part 4).
3. Add the service to the controller, inside the guard (parts 4 and 8).
4. Write the test session, the hooks and the walker's list, and register the one call of the probe (part 7).
5. Commit the schema listing, and take the plugin off the lint's list (parts 6 and 7).

## 1. The ten SDK contents

| # | SDK content | Name | Path |
|---|---|---|---|
| 1 | The public C++ interface definition | `IPresentationProvider` | `plugins/shared/src/presentation/presentation_contract.h` |
| 2 | Version and capability definitions | `ApiVersion` | `plugins/shared/src/presentation/presentation_contract.h` |
| 3 | Standard element and action types | `ElementType` | `plugins/shared/src/presentation/presentation_contract.h` |
| 4 | Request and response structures | `ActionRequest` | `plugins/shared/src/presentation/presentation_contract.h` |
| 5 | Event definitions | `PresentationEvent` | `plugins/shared/src/presentation/presentation_contract.h` |
| 6 | Error codes | `ErrorCode` | `plugins/shared/src/presentation/presentation_contract.h` |
| 7 | Reference implementation or helper base class | `PresentationService` | `plugins/shared/src/presentation/helper/` |
| 8 | Documentation of the implementation requirements | this guide | `specs/krate-demo/contracts/presentation-implementers-guide.md` |
| 9 | Conformance test suite | `checkPresentationConformance` | `tests/test_helpers/presentation_conformance_probe.h` |
| 10 | Example implementations | the fixture plugin and Profundum | `apps/krate-demo/fixture-plugin/` and `plugins/profundum/` |

Each of the first six rows names one type to start from; the related types are in the same header. The wire form of rows 4
and 5 is in `plugins/shared/src/presentation/presentation_wire_codec.h`, the JSON schemas are in
`apps/krate-demo/contracts/presentation/`, and the VST3 transport is in `plugins/shared/src/presentation/vst3/`. A plugin
that uses the helper calls neither the codec nor the transport's adapter itself.

## 2. Versioning

Three numbers, which are easy to mix up:

| Number | Says | Who raises it |
|---|---|---|
| `kApiVersion` | which contract the plugin was built against | a change of the contract, never a plugin |
| `schemaRevision` | which list of elements this build publishes | the plugin's author (part 6) |
| `schemaGeneration` | how often the list has changed since the plugin was loaded | the running plugin; 1 at the start |

**At negotiation** the plugin answers with one version or with `unsupported_api_version`, by the steps of "Versioning". The
helper does that. A plugin without the helper calls `negotiateVersion` with `kApiVersion` and returns its result.

**A minor step** only adds: an optional field, a type, an action, a capability, an event, an error code, an operation name.
The interface identifier stays. A plugin goes on working as it is and offers the addition when its table uses it. What it
sends has to stay inside the agreed minor. Today there is only 1.0, so the helper has nothing to hold back; the change that
brings 1.1 has to add that to the helper.

**A major step** is a new interface with a new identifier. A host of another major finds no interface in the plugin and goes
on without presentation. All plugins move together, because they share the contract header.

A change of the contract header, the transport header or a wire schema is itself a version step. It raises the number and
rewrites `apps/krate-demo/contracts/presentation/v1.lock.json` in the same commit. No plugin needs such a change to
implement the contract; if one seems to, stop and report the gap.

## 3. Errors

What a host should do after each code is in the contract, "Errors".

| Code | When a plugin returns it | Does the helper answer it? |
|---|---|---|
| `unsupported_api_version` | The offered range holds no version of the plugin's major that it can serve. | yes |
| `unknown_element` | The identifier is well formed and not in the schema. | yes |
| `unsupported_action` | The element exists and does not offer the action. In `set_presentation_state`: the type has the property, but the element does not offer the action behind it. | yes |
| `invalid_action_arguments` | The request is malformed or outside a bound; the style is not declared; the type does not have the property; the operation identifier is unknown or no longer kept. | yes. A document that cannot be read, or that is too long, is answered before it, by the transport library |
| `editor_unavailable` | One of the five editor operations arrives and no editor is open. | yes |
| `element_unavailable` | The element is below a tab that is not selected. | yes |
| `action_execution_failed` | The request was valid and could not be carried out, or a capacity is used up. The `reason` says which; see the list below. | yes. `reentrant_call` comes from the transport library |
| `operation_timeout` | The operation was not completed within its `timeoutMs`. | yes |
| `operation_cancelled` | The host cancelled the operation, or something else ended it first: `editor_closed`, `superseded`. | yes |
| `schema_revision_mismatch` | A guard in the request differs from the plugin's number. The error holds the expected and the actual value of each guard that differs. | yes |

So a plugin on the helper writes no error of its own. A plugin without the helper returns all ten itself.

**The order of the checks.** A request that breaks several rules gets the error of the lowest of the eight steps ("Error
precedence" in the contract). The steps are the enum `CheckStep`; `firstFailedCheckStep` picks the lowest one, and
`errorCodeForCheckStep` gives its code. The helper makes the checks on the calling thread, before anything is queued. When
the operation's turn comes on the UI thread it checks again what may have changed since, in this order: available, bound to a
view, already so, capacity, shown on the screen.

**The reasons behind `action_execution_failed`** point at the plugin more often than at the request:

- `view_not_bound`: no view, or more than one, passes the row's key. The table is wrong (part 6).
- `panel_not_moved`: the adapter's `movePanel` returned and the panel is not at the asked position. The adapter is wrong, or
  the panel moves over time (part 9).
- `popup_not_shown`, `popup_not_closed`, `closed_by_user`: a menu or the preset browser did not open, did not close, or was
  closed by the user before it was fully drawn.
- `element_not_shown`: a panel covers the element, or the element is in a collapsed one. The host moves the panel first.
- `panel_shape_not_served`: part 9.
- `too_many_highlights`, `too_many_pending_operations`: a capacity.
- `reentrant_call`: the host called a mutating operation from inside an event.

An error without a reason and with the message "Internal error." means that an exception was caught, in practice out of
memory. No exception leaves the provider.

A failure of the transport itself is a VST3 result and not one of the ten codes ("VST3 transport"). One matters here:
`kNotInitialized` means that the service is not running, because the controller is not initialised or because the table was
refused.

## 4. Lifecycle

The controller owns one `PresentationService` (`plugins/shared/src/presentation/helper/presentation_service.h`). The service
owns everything else: the provider, the timer, the locks, the drawn overlays, and the adapter of the open editor.

| Controller function | Call | Where in the function |
|---|---|---|
| constructor | make the service from the element table and a function that makes the editor adapter | the member is never null |
| `initialize` | `startService` | last, on success |
| `terminate` | `stopService` | first, while the base class still holds the component handler |
| `didOpen` | `editorOpened` | last, when all views exist and the editor shows its default state |
| `willClose` | `editorClosing` | first, while the views and the preset browser still exist |
| the function that opens the preset browser | `presetBrowserOpening` | just before it opens; true means that a hidden browser was shown again, so make no second one |
| `invokePresentationOperation` | `invokeTransport` | the whole body |
| `setPresentationEventReceiver` | `setReceiver` | the whole body |

The controller also derives from `IPresentationTransport` and lists it with `DEF_INTERFACE`. Its destructor is defined in the
`.cpp` file, because the header only declares the service.

**Before an editor exists** the six editor-independent operations work, the schema included. The other five answer
`editor_unavailable`.

**While an editor is open** a request is checked and queued on the calling thread. A timer on the UI thread applies it, every
10 ms. Only that tick changes views and sends the events of an operation. No lock is held while a view changes or an event is
delivered, and the audio thread takes none of the locks.

**A new editor starts in the default state.** The helper reads the views when `editorOpened` is called and does not set them.
So `didOpen` puts pages, tabs and panels at the defaults that the table declares before it makes that call. The check
`lifecycle.new_editor` finds an editor that remembers its last page.

**When the editor closes,** every open operation ends as `cancelled` with the reason `editor_closed`, and no event is sent for
it. A queued operation is never given to the next editor. Identifiers go on rising over all editors, and also over
`terminate` and a new `initialize`.

**With two editors on one controller,** the one that opened last is served. The close of the other one changes nothing. For
the plugin that means two things: the adapter touches only the views of its own frame, and the controller must not keep a
pointer to a view of an editor that has closed.

**At shutdown** `stopService` first refuses new calls, then ends all operations, then waits for a call that is still inside.
After it no event is sent.

**The editor adapter** is the plugin's half (`EditorAdapter` in
`plugins/shared/src/presentation/helper/presentation_editor_adapter.h`):

- It reads and selects a segment of each tab group, and it reads, moves and measures each panel. A group is named by the
  identifier of its tabs' parent, a panel by its own.
- It opens and closes the preset browser.
- A function for something the plugin does not have stays as it is.
- It reads from the live views and never from what was requested last.
- It has no function for a parameter, and it must not get one.

The helper draws menus, tooltips and highlights inside the frame ("Popups, tooltips and highlights"). In a presentation build
that holds for every option menu of the editor, also for one that the user opens.

## 5. Identifiers

The grammar and what an identifier must never name are in "Identifiers". `isValidElementId` checks the grammar.

**The pattern both plugins use** is `<area>.<parameter ID with "." written as "_">`. The area is the part of the editor in
which the control stands, and the parameter ID is the semantic one, never the VST number. Profundum's parameter `core.depth`
is shown twice, so it has two elements: `the_mass.core_depth` on the Main page and `core_spectrum.core_depth` on the Advanced
page. An element without a parameter is named by its purpose in the same area: `header.page_switch`, `header.preset_browser`.

- Do not write a row for a tooltip. The helper makes `<element>.tooltip` for each row that says it has one.
- Name what the element is for. A name such as `knob_12` or `left_panel` passes the grammar and is still wrong.
- **An identifier is never changed without a new `schemaRevision`** (part 6). A demonstration file names elements by it. A
  control that moves to another place and keeps its meaning keeps its identifier. When the meaning changes, the element gets a
  new one, and the old one is never used again.

## 6. The schema

**The table.** A plugin declares an `ElementTable` of `ElementRow`s
(`plugins/shared/src/presentation/helper/presentation_element_table.h`), and one `ParameterText` for each parameter. A row holds:

- the identifier, the type and the parent;
- a label and a description, or nothing, which takes both from the row's first parameter;
- the VST parameters of its view, seven at most;
- for a tab, whether it is the default of its group; for a panel, whether it starts expanded;
- whether it has a tooltip, and whether it is the preset browser;
- the key that finds its view, and where its rectangle comes from.

The helper derives the rest: actions, tooltips, related parameters, defaults, tab groups, and the documents for schema and
capabilities. The order of the rows is the order of the schema. Of two panels that overlap, the later row lies on top.

The schema does not come from the editor, because it has to be the same without one ("Element metadata"). The tests compare it
with the live editor instead.

**How a view is found.** A `ViewKey` has these parts. Every part that is set must hold:

- `controlTag`: the control's tag, which is a parameter or a tag of the editor's own;
- `customViewName`: the attribute `custom-view-name` in the editor description;
- `label`: the attribute `uidesc-label`;
- `inside`: where the view lies, by the label of the nearest container that has one, or by a container that passes a class
  test, one of its pages, or outside it;
- `viewClass`: a class test that the plugin writes. It is needed where two views share a tag, such as a knob and its readout.

Exactly one view must pass the whole key. The helper does the search; a plugin writes no matching function.

**The rectangle** comes from one of three places (`RectSource`):

- `OwnView`: the view itself;
- `StripSegment`: one segment of a strip that several tabs share;
- `UnionOfChildren`: the views of its children, for a section that has no view of its own.

**The check of the table.** `checkElementTable` returns each broken rule with its row. A running plugin with a refused table
does not start the service. One test of the plugin therefore expects no problem from the table, and another one expects no
unbound row in the open editor. Profundum's are `Profundum_PresentationTable` and `Profundum_PresentationSchemaMatchesEditor` in
`plugins/profundum/tests/unit/presentation/presentation_schema_test.cpp`.

**The committed listing** is the whole schema as text, for example `plugins/profundum/tests/data/presentation-schema.r1.txt`. A
test compares the running plugin with it (`Profundum_PresentationSchemaRevision` in the same file). A hidden case writes a new
listing to a path that you give it; read the file before you copy it into place.

**When `schemaRevision` rises.** Every commit that changes the listing raises the number by exactly one and adds a new file
with that number. That covers an element, a text, an action, a relation and a default. Older listings are never edited or
removed. A change of a key or of a class test does not reach the listing and needs no new revision.

**When the editor changes,** change the row in the same commit. The comparison is red otherwise, but only in a presentation
build.

## 7. The conformance suite

One call in one registered test runs all checks:

    Krate::TestSupport::PresentationConformanceHooks hooks;   // fill in every row of the hook table below
    Krate::TestSupport::checkPresentationConformance(hooks);

The probe knows the plugin only through these hooks and through the schema that the plugin returns. It picks elements by type
and action. **What a plugin declares, the probe tests:** each action that any element offers makes its checks due.

### What each group checks

| Group | Checks | What they compare |
|---|---|---|
| `interface` | `discovery.version`, `schema.equal`, `schema.valid`, `errors.code`, `errors.lowest_step`, `errors.state_unchanged`, `errors.guard_values`, `queries.at_once`, `bounds.limit`, `bounds.forbidden_text`, `bounds.unknown_operation` | The negotiation. Two equal schema documents that keep the contract's rules. The right error for each wrong request, the lowest step first, with the state left as it was. Queries that do not wait for an open operation. Both sides of each bound. No address, no coordinate, no view tag and no internal name in any document. No operation outside the eleven. |
| `behaviour` | `tabs.selected`, `tabs.hidden_subtree`, `popups.one_open`, `tooltip.text`, `tooltip.one_visible`, `panels.moved`, `scroll.in_view`, `highlight.rect`, `highlight.failed`, `highlight.default_style`, `highlight.style`, `highlight.replaced`, `highlight.expired`, `highlight.cleared`, `highlight.maximum`, `state.equals_views`, `state.complete`, `events.order`, `events.one_terminal`, `events.no_op`, `events.failure`, `events.after_views`, `changes.atomic`, `reset.defaults`, `restore.state`, `operations.timeout`, `operations.cancel`, `operations.open_limit`, `operations.kept`, `operations.identifiers` | Every action of every element, at every tab and panel position, against the live views. The drawn highlight against the element's rectangle, at each zoom step. The events and their order. Requests with several changes, reset and restore. The life of an operation. |
| `schema` | `schema.element_shown`, `schema.composite`, `schema.view_without_element`, `schema.related_parameter`, `walk.view_without_entry`, `walk.entry_without_view`, `walk.entry_with_two_views` | The schema against the editor, in both directions: every element shows by one view of the matching kind, and every view that a user can operate has an element or a stated reason. The `walk.` checks are about the caller's list. |
| `lifecycle` | `lifecycle.status`, `lifecycle.no_editor`, `lifecycle.editor_closed`, `lifecycle.new_editor`, `lifecycle.concurrent`, `lifecycle.after_shutdown`, `lifecycle.references` | The plugin before, with and after an editor. Open operations over a close. A second thread that sends requests while the editor opens and closes and while the plugin shuts down. No event afterwards. An unchanged reference count. |
| `threading` | `audio.lock`, `audio.ui_thread`, `audio.counter_blind`, `audio.parameters`, `audio.component_state`, `audio.host_edit`, `audio.automation` | No presentation lock on the audio thread and no view change off the UI thread, after both counters have been seen to count. No parameter, no state byte and no host edit changed by any action. Automated values that show in the editor meanwhile. |
| `any` | `hook.missing`, `wait.guard`, `checks.not_run` | The run itself: a hook that is empty, a wait that did not end, a check that was due and compared nothing. |

### The hooks

All sixteen rows have to be filled. A hook that a due check needs and that is empty is a finding, not a skipped check. The
type is in `tests/test_helpers/presentation_conformance_run.h`.

| # | Hook | Members | What to put behind it |
|---|---|---|---|
| 1 | The editor, a tick, the transport and the events | `openEditor`, `closeEditor`, `tick`, `transport`, `takeEvents` | The plugin's test session. `tick` runs one tick of the presentation timer. A run has thousands of ticks, so call the timer's callback directly after the waiting messages (`tickNow()` in the sessions of Profundum and Seraphis) and do not wait until the timer is due. |
| 2 | An event while it is being delivered | `observeEvents` | The session's event receiver. |
| 3 | The state, read from the live views | `readViews` | Your own reading of the views, never the plugin's answer. |
| 4 | Each live view with its element or the reason why it has none | `walkEditor` | `walkFrame` with the short list; see below. |
| 5 | The rectangle an element shows, and each drawn highlight | `shownRect`, `drawnHighlights` | Both in design units and in window pixels, from the views. |
| 6 | Each drawn tooltip, and the text that belongs to an element | `drawnTooltips`, `tooltipTextOf` | The text comes from the tooltip attribute of the live view. |
| 7 | Zoom and content scale | `zoom` | A `ZoomHooks` with `setZoom` and `setContentScale`, or `NoZoom` as a statement. |
| 8 | A change of tab as a user makes it | `selectTabAsUser` | A direct call on the live view. Never simulated input. |
| 9 | The presentation clock | `advanceClock` | The helper's test seam `clock`. The probe never waits for time to pass. |
| 10 | An apply that fails on a given element, and its end | `failApplyOn`, `stopFailing` | The table bound anew with a wrong key for that row. |
| 11 | The end and the new start of the controller, and its reference count | `terminateController`, `reinitializeController`, `referenceCount` | The session. |
| 12 | Processing, parameter values, component state, host edits | `audio` | An `AudioHooks` with `startProcessing`, `processBlock`, `stopProcessing`, `parameterValues`, `componentState`, `hostEdits` and `automatedValues`. |
| 13 | The two counters, and which thread is the audio thread | `counters`, `setAudioThread` | `PresentationLockProbe` and `PresentationUiThreadCheck` of the helper. |
| 14 | One violation of each counter, on purpose | `violateAudioLock`, `violateUiThread` | A lock taken on the audio thread; a view change noted off the UI thread. |
| 15 | Names that no document may hold | `forbiddenNames`, `forbiddenOutsideSchema` | Class names, view names and tag names of the plugin. The first list must not be empty. No tag numbers: the probe learns them from `walkEditor`. |
| 16 | The length of the hang guard | `hangGuard` | Leave the 10 s that it has. |

The helper's test seams are in `plugins/shared/src/presentation/helper/presentation_test_seams.h`. Only test code reaches them,
through a `PresentationTestAccess` that each test executable defines for itself.

### What the probe finds in a text and in a view

- **A coordinate** is a pair of numbers in brackets or after `at`, a size such as `640x480`, a number after `x =` or `width:`, or
  a number of pixels. A field that is named after a position (the list in `presentation-api.md`) is one too.
- **A view tag** is a whole number of three digits or more, inside a text, that a control of the open editor has as its tag. A
  number that the text gives as an amount is none: with a unit, in a range, or as a limit ("from 100 to 200 %", "at most 2000").
  So a tag of one or two digits is not found, and a plain "100" in a description can be a finding when a control has that tag.
  Give the number its unit then.
- **The matching kind** is judged by VSTGUI's own classes: a `control` is not an option menu, a text or a container; a `popup` is a
  menu or a button; a `section` or a `panel` is a container; a `scroll_container` scrolls. A view of the plugin's own class fits
  every type, because the probe cannot know what it is. A `region` can be anything.

### What a further plugin writes by hand

- **The hooks** above. Most of them are one line over the plugin's test session.
- **The short list** for the frame walker (`tests/test_helpers/presentation_frame_walker.h`). The short list has one entry per
  element, with the identifier, the parent and how to find the view, and it is written by hand and not copied from the element
  table.

A view that is deliberately no element gets an entry with a reason in place of the identifier. The walker reports a view that
no entry covers, and an entry that finds no view or more than one.

The list must be independent, because it is the second opinion on the table. A list that is made from the table repeats the
table's mistakes, and the comparison then proves nothing. So the file with the list includes neither the plugin's table nor
the helper's bindings, and its class tests are its own. `apps/krate-demo/fixture-plugin/tests/fixture_frame_list.h` is an
example.

Tests never use the user's setup. The session redirects the settings folder (`tests/test_helpers/scoped_settings_dir.h`), seeds
the update state so that no editor asks the update server, and never shows a window.

### How to read a finding

The run prints one line that begins with `PRESENTATION-CONFORMANCE`. It holds the plugin's identifier, the number of
comparisons of each check, the types and actions used, and the number of findings. The test then fails with one line for each
finding: the check, the element in square brackets, and a sentence. Read them in this order:

1. `hook.missing` names the empty hook. The members of `audio` and of `zoom` have that word and a dot in front. Fill it in
   first, because other checks may not have run without it.
2. `checks.not_run` names a check that was due and compared nothing. Usually an earlier finding stopped it.
3. `wait.guard` means that an operation, an event or a flag never came. A call that never returns is not caught: the run hangs.
4. `walk.view_without_entry`, `walk.entry_without_view` and `walk.entry_with_two_views` are about your list. Correct the list,
   unless the editor is wrong.
5. `highlight.failed` with `view_not_bound` means a wrong key in the element table. The schema comparison cannot see that,
   because neither of its sides reads the keys.
6. `schema.element_shown` and `schema.view_without_element` mean that table and editor differ. Correct the table and see part 6.
7. `audio.counter_blind` means that a seeded violation was not counted, so a zero of that counter says nothing.
8. Everything else is a behaviour that breaks the contract. For a plugin on the helper, look at the adapter first, then at
   `didOpen`, and then at the helper.

Each check has at least one seeded negative in the fixture's tests, which shows what makes it fail; see
`apps/krate-demo/fixture-plugin/tests/fixture_conformance_negatives_behaviour_test.cpp` and its sister files. Never weaken a
check to make a plugin pass.

### How to leave the lint's list

`tools/lint-plugin-presentation.js` looks at every plugin directory, in CI and at commit. A plugin passes when a `.cpp` file
under its tests calls `checkPresentationConformance` and one of its CMake files registers that file. The plugins that do not
have the API yet are listed in `tools/lint-plugin-presentation-baseline.json`.

To leave the list, add the registered call and delete the plugin's name from the list in the same commit. With only the
first, the lint reports `stale-entry`; with only the second, `no-call`. The list can only shrink. The lint refuses a name that
was not on it at the start, so a new plugin has to implement the contract with its first push.

## 8. The build

Everything here exists only when the CMake option `KRATE_PRESENTATION_API` is ON. The details are in "Packaging". Three facts
decide where code goes:

1. **The option is OFF by default and Windows-only.** ON stops the configure on any other system. With it OFF the helper, the
   transport and the fixture are not compiled at all.
2. **A plugin's presentation code is only controller and editor code, inside the guard.** The processor, the DSP and everything
   that `process()` reaches hold none. It adds no parameter and no state byte, so both builds sound the same.
   `tools/lint-presentation-api-guard.js` checks where the option is named.
3. **A published plugin is built with it OFF and holds no presentation code.** `tools/check-presentation-absent.js` checks the
   bundles in CI.

**A presentation build is never installed.** It keeps the plugin's real identity, so an installed one would replace the
published plugin in the user's hosts. It lives in a build tree of its own, with both install switches OFF, and the demo host
loads it from there by its path:

    cmake -S . -B <a tree of its own> -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF

**CMake.** In the plugin's own file, inside `if(KRATE_PRESENTATION_API)`, add the presentation sources to the plugin's core
library and link `krate_presentation_helper` to it. Link it PUBLIC, because the layout of the controller class depends on the
option. Register the presentation tests inside the same condition. `plugins/profundum/CMakeLists.txt` and
`plugins/profundum/tests/CMakeLists.txt` show both.

**In the sources,** every presentation file of the plugin lies whole inside `#if KRATE_PRESENTATION_API`, and so does each
block in the controller. Put the files where Profundum has them: the table in `plugins/profundum/src/controller/`, the adapter in
`plugins/profundum/src/ui/`. The helper's own files never name the option.

**Running the tests.** Opening an editor starts an update check, so the run goes through a wrapper that redirects the user's
profile:

    node specs/krate-demo-phase17/evidence/test-profile.mjs node tools/run-gate.js --bin <the tree>/bin/Release \
      --share 4 --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests

That wrapper seeds the update state of Profundum and Seraphis only. A further plugin has to be added to such a wrapper before
its editor cases run in it.

## 9. What the helper does not serve

The helper covers what Profundum and Seraphis have, and several panels. It refuses the rest loudly and never serves it wrongly.

| Not served | What happens | May be added by |
|---|---|---|
| Scroll containers, and with them `scroll_to` | The table check refuses a row of type `scroll_container` (`UnsupportedType`), so the service does not start. | Phase 19, with Gradus, which has scroll views |
| Timed panels: a panel that moves over time | The move fails with `action_execution_failed` and the reason `panel_not_moved`. It is never reported as `completed`, and the helper does not wait for it. | Phase 20, with Disrumpo and its animated band panels |
| A panel that leaves no single rectangle of an element: it covers a corner or the middle | `highlight`, `show_tooltip` and `open` on that element fail with `action_execution_failed` and the reason `panel_shape_not_served`. So does the move of the panel while the element is highlighted, shows its tooltip or has the open menu. Nothing is drawn and nothing moves. | Phase 19 or Phase 20, whichever brings the first plugin with such a panel; no plugin has one today |

Some things that the contract allows are left out as well: `open` and `close` on a panel, `expand` and `collapse` on a
section, a second highlight style, tags, a presentation mode, and a list of elements that changes while the plugin runs. The
schema of a plugin on the helper does not offer them, so no host asks for them.

If a plugin needs one of these, extend the helper with a test over a made-up table first (the cases are in
`plugins/shared/tests/test_presentation_helper.cpp` and its sister files). Do not build it beside the helper in the plugin.

## 10. The ten design principles

The principles of addendum section 16 are binding ("Design principles"). Each one is held by a check or by a rule:

| # | Principle | Held by |
|---|---|---|
| 1 | Semantic, not positional | `bounds.forbidden_text` and `schema.valid`. No structure of the contract has a field for a coordinate, a size or a handle. |
| 2 | Plugin-owned presentation | `highlight.rect` and `tooltip.text`, measured on what the plugin has drawn. The rule in "Popups, tooltips and highlights". |
| 3 | Separate audio and presentation state | `audio.parameters`, `audio.component_state` and `audio.host_edit`. The editor adapter has no parameter function. |
| 4 | Discoverable capabilities | `schema.valid`, `schema.equal` and `errors.code`. `tools/lint-demo-plugin-names.js` keeps plugin names and element identifiers out of the demo host and the orchestrator. |
| 5 | Versioned contract | `discovery.version` and `errors.guard_values`. The lock file `apps/krate-demo/contracts/presentation/v1.lock.json`. |
| 6 | Asynchronous execution | `audio.lock`, `audio.ui_thread`, `queries.at_once` and `events.after_views`. |
| 7 | Observable state | `state.equals_views` and `state.complete`. |
| 8 | Framework independence | The contract header uses the standard library only; `plugins/shared/tests/presentation_contract_isolation.cpp` is compiled to prove it. |
| 9 | MCP independence | `bounds.unknown_operation`: the eleven operations are a closed set, and none knows a demonstration file. `tools/lint-demo-no-ai.js` keeps models, speech services and MCP out of the application. |
| 10 | Reusable beyond video | The probe is itself such a use: an automated UI test over the same interface. The contract names no consumer. |

## 11. The two examples

They differ on purpose.

**Profundum is the example of the helper.** Take it as the pattern for a further plugin. It writes a table, texts, class tests
and an adapter, and no machinery. Start with `plugins/profundum/src/controller/presentation_schema.cpp`: the row builders, then the
table. Then read:

- `plugins/profundum/src/controller/presentation_parameter_texts.h`, the parameter texts;
- `plugins/profundum/src/ui/presentation_adapter.cpp`, the adapter;
- the guarded blocks in `plugins/profundum/src/controller/controller.cpp`, the calls of part 4;
- `plugins/profundum/tests/unit/presentation/presentation_conformance_test.cpp`, the call of the probe.

Profundum has no panel. For one, read `plugins/seraphis/src/ui/presentation_adapter.cpp`: Seraphis has a drawer that covers part of
the editor and holds the tabs, and a preset browser that is hidden and shown again.

**The fixture plugin is the example of the whole vocabulary, written by hand.** It has all eight element types and all ten
actions, a scroll container included, and it shares no code with the helper. That is why it shows that the probe tests the
contract and not the helper. Read it to understand a rule, not to copy it. Start with
`apps/krate-demo/fixture-plugin/src/fixture_provider.cpp`: the list of elements, then the eight checks, then the changes on the UI
thread. Its hooks are in `apps/krate-demo/fixture-plugin/tests/fixture_conformance_support.cpp`, and its call of the probe is in
`apps/krate-demo/fixture-plugin/tests/fixture_conformance_test.cpp`.
