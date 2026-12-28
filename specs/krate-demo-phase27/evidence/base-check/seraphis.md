# Base check: Seraphis (T019)

Read at commit `81ecb13c31cfca87a6a9770860cc9f92e577b0aa`. Nothing was built or run: every "goes red" below is a conclusion from reading, not a test result.

Short names: `C` = `plugins/seraphis/src/controller`, `U` = `plugins/seraphis/src/ui`, `T` = `plugins/seraphis/tests/unit/controller`, `TP` = `plugins/seraphis/tests/unit/presentation`.
"ON" = a build with `KRATE_PRESENTATION_API`.

**Result: no row contradicts an FR. Two present test cases do not survive the plan as written (S-1, S-2), and the plan does not list them. Both need a decision before T220.**

## Points for T020

| Id | What | Where | What it changes |
|---|---|---|---|
| **S-1** | `Seraphis_MultiEditor_RefcountGatesCorrectly` opens the **null editor twice** and requires a count of 2, then a count of 1 and an open gate after one close. Plan 3.3 says "a second `didOpen` for an open window does nothing", and FR-004 makes the null editor one key. The count would be 1, and the first close would shut the gate | `T/custom_view_test.cpp:1255`, :1270-1271, :1275-1277, :1287; section :1314-1317 | The case goes red. Not listed in plan 7.5. Choice: two real headless editors in the fixture, same assertions. The file is in T220's list. The alternative, counting a repeated open, breaks plan 3.3 |
| **S-2** | "loading a preset from an open browser after the controller terminates is safe" requires that the browser is **still open after `terminate()`** and a refused load. Today `terminate()` does not touch the browser (`C/controller.cpp:200-217`); only `willClose` closes it (:480). In plan 3.3 `terminate()` runs `closing` for every open window, and `closePresetBrowserIn` belongs to `closing` | `T/editor_lifecycle_test.cpp:642-650`, check at :647 | The check at :647 goes red: a refused load leaves the browser as it is, so a closed one stays closed (`plugins/shared/src/ui/preset_browser_view.cpp:384-395`). Not in plan 7.5. Choices below |
| S-3 | Session controls that no event moves: mode 9001, blend 9003, tilt 9004, slot bar 9200. They show session state, so FR-043 allows no exclusion. Plan 7.3 has an action for "observe / edit" and "slot", but none for blend and tilt | `U/edit_sub_controller.h:68-83`; `plugins/seraphis/resources/editor.uidesc:248`, :255, :262, :366 | Without an event for all four in the reference run the probe reports `view_never_moved`. T127 has to add it |
| S-4 | The cloud view starts a gesture without naming a window: `controller_->beginEditGesture()` | `U/cloud_view.cpp:471` | Plan 4.9's `beginEditGesture(editor)` needs the window there. `windowOf(this)` works without a change of the constructor `(rect, controller)`, which tests use, also `plugins/seraphis/tests/integration/partial_edit_test.cpp:1491-1492` (not in T220's list) |
| S-5 | `subControllerInstanceCountForTest()` is `const` and calls the const `forEach` | `C/controller.h:254-258`; `plugins/shared/src/ui/per_editor_views.h:60` | Plan 3.3 declares only a non-const `forEach`: a const overload is needed, or the seam loses `const` |
| S-6 | There is a second schema listing since phase 23: `presentation-schema.r2.txt`, and `schemaRevision` is 2 | `plugins/seraphis/tests/data/`; `C/presentation_schema.cpp:366` | Plan and T220 name only `r1`. `r2` is the listing in force, so it has to stay unchanged as well |

**Choices for S-2**

1. `closing` does not close the browser when `terminate()` runs it, and `willClose` of the controller closes it itself (`closePresetBrowserIn(frameOf(editor))`, then `windows_.willClose(editor)`). Behaviour and test stay as they are. `willClose` is then two lines, FR-003 says one.
2. The browser closes at `terminate()`. The assertion at :647 changes; FR-049 allows only one changed assertion, so this needs a ruling.
3. `terminate()` keeps the hook out of the shared solution: it drops the sets without `closing`. That breaks plan 4.10 (Profundum's reset to page 0 at `terminate()`).

Choice 1 is the smallest. With choices 2 and 3 a browser that is **opened after** `terminate()` keeps its keyboard hook until its frame dies, because the later `willClose` does nothing (FR-004); today `willClose` removes the hook while the frame lives (`C/controller.cpp:479-480`).

## 1. Facts

### FR-030 and FR-049

| Claim | Now |
|---|---|
| `EditorViews` holds raw pointers | holds. Struct `C/controller.h:480-488`, `views_` :489 |
| `stopPolling`, `forget`, an own count `editorOpenCount_` | holds. `C/controller.cpp:481-483`, :486, :502-511; member `C/controller.h:470` |
| Gate message only at first open and last close | holds. `C/controller.cpp:460-465` and :502-511, `EditMessage` kind 0 with a = 1 or 0 |
| A gesture survives the close of the other window | holds today, by `if (views_.empty())` (`C/controller.cpp:492-495`). Side effect of today's rule: when the **leading** window closes and the other stays, the gesture is left open |
| `setSelectedSlot` shows the slot in both windows (`controller.cpp:595-608`) | holds. The function ends at :610 |
| Edit messages carry `owner_->selectedSlot()` (`edit_sub_controller.cpp:160`, :173, :190) | holds |
| Kind 6 goes out once per pick | holds. `C/controller.cpp:595-610` |
| The processor only ends a blend with kind 6 and keeps the number for a test (`processor.cpp:4123-4126`) | holds |
| `Seraphis_SlotBarShowsTheSelectedSlot`, :198-205, asserts "shows in both" | holds. `T/editor_windows_test.cpp:198-205` |
| FR-004: `terminate()` with open windows, "as the probe checks today" | holds for the probe itself (`tests/test_helpers/terminate_with_editor_open_probe.h:52-76`). The case that uses it asks for more: S-2 |

### Plan 4.1 and 4.9

| Claim | Now |
|---|---|
| ON: `stopService()` is the first statement of `terminate()` (`controller.cpp:200-204`) | holds, :203 |
| `EditorViews` at `controller.h:479-489` | holds (:480-489) |
| `selectedSlot_` at :500 | holds |
| `blendSourceSlot()` at `controller.h:231-233`, used at `edit_sub_controller.cpp:162` and :191 as `message.b` | holds |
| `editThrottle_` once per controller | holds. `C/controller.h:464`. One gesture at a time by design (comment above `C/controller.cpp:645`) |
| `cloudView()` :246, `drawer()` :249 | holds. :245-247 and :248-250 |
| The use at `controller.cpp:529` is inside the presentation macro | holds. `views_.newestEditor()` in `togglePresetBrowser`, block :527-532 |
| `editorOpenCountForTest()` returns the count | holds, `C/controller.h:401`. See S-1 for what tests expect of it |
| `plugins/seraphis/CLAUDE.md:209-217`, "Teardown discipline" | holds. It names `PerEditorViews views_` and the reset of `editorOpenCount_`, so it becomes untrue with the phase |

### Plan 7.3 and 3.9

| Claim | Now |
|---|---|
| Pages: the drawer open on each of its seven tabs | holds. `U/drawer_container.h:83`, :92, :97, :100; tab names in `editor.uidesc:294` |
| Actions "drawer handle", "drawer tab", "slot", "observe / edit" | each control exists: tags 9002, 9100, 9200, 9001 (`U/edit_sub_controller.h:68-83`) |
| `lastSentEditMessageForTest()` at `controller.h:360` | holds |
| `Seraphis_EditGoesToTheSlotOfItsWindow`: slots, kinds 7, 4, 5, `b` | possible as written. One caution: slots 2 and 3 start on the same factory state (`plugins/seraphis/src/parameters/morph_params.h:90`, defaults `{0, 3, 0, 0}`). A Blend alone in window B (slot 2, `b` 3) changes nothing in the mirror; the Tilt does. Order the checks "mirror has changed" after the Tilt |
| Parameter for W27: 0, `editor.uidesc:189` | holds, part 7 |
| `custom_view_test.cpp:563` calls `blendSourceSlot()` | holds |

## 2. Members

Kinds by table S1 of the spec.

| Member (`C/controller.h`) | Line | Kind | Afterwards |
|---|---|---|---|
| `EditorViews::cloudView` | 481 | view, per window | slot |
| `EditorViews::drawer` | 482 | view, per window | slot |
| `EditorViews::drawerHandle` | 483 | view, per window | slot |
| `EditorViews::slotBar` | 484 | view, per window | slot |
| `EditorViews::macroRings` (5) | 485 | views, per window; read only by `macroRingsForTest()` :270-272 | five slots. The seam returns an array of raw pointers by value, so it has to copy out of the slots |
| `EditorViews::updateBanner` | 486 | view, per window | shared solution (`banner(editor)`) |
| `EditorViews::subControllerInstances` | 487 | count, per window, for tests | set |
| `views_` | 489 | the store | shared solution (`EditorWindows`) |
| `editorOpenCount_` | 470 | count of windows | gone |
| `selectedSlot_` | 500 | selection, per window (DS3) | selection `slot` in the set; the member stays as "last chosen" |
| `editThrottle_` | 464 | one gesture per controller | controller, plus the id of the leading window |
| `mirrorBlendSnapshot_`, `mirrorBlendSnapshotValid_` | 465, 466 | state of that gesture | controller |
| `cachedCloudFrame_` | 445 | processor data | controller |
| `dataExchangeReceiver_` | 443 | processor data, transport | controller |
| `slotMirror_`, `lastSlotStateIndex_` | 450, 459 | mirror of component state | controller |
| `lastSentEditMessage_`, `editMessagesSent_` | 448, 449 | test record of the messages | controller |
| `presetManager_`, `updateChecker_` | 437, 438 | services | controller; both must outlive `terminate()` (`C/controller.cpp:212-215`) |
| `paramBeingSet_` | 496 | echo guard inside `setParamNormalized` | controller |
| `presentation_` (ON) | 132 | service | controller |

The controller has **no** timer, listener or watcher. The cloud view has a timer of its own, 33 ms, made in `attached()` and ended in `removed()` (`U/cloud_view.cpp:386-403`); it stays.
The cloud view also keeps its own slot, `selectedSlot_` (`U/cloud_view.h:239`), and its messages use that one (`U/cloud_view.cpp:445-452`). So drags in the cloud are already per window, as long as `opened` and a pick write it.

## 3. `didOpen` and `willClose`

`Controller::didOpen`, `C/controller.cpp:434-469`

| Line | Statement | Goes to |
|---|---|---|
| 435 | `views_.of(editor)` | gone, `EditorWindows::didOpen` does it |
| 438-440 | `updateChecker_->checkForUpdate(false)` | `opened` |
| 441-443 | `updateBanner->startPolling()` | gone, shared |
| 448-450 | `drawer->setActiveTab(0)` | `opened` |
| 452 | `showSelectedSlot(views)` | `opened`, with the slot of this window |
| 460-465 | count up; at 0 -> 1 the gate message with a = 1 | count gone; message to `firstOpen`. It then goes out before the views are shown, today after. No view depends on it |
| 466-468 | ON: `presentation_->editorOpened(editor)` | `opened`, last |

`created` sets `slot` to `selectedSlot_` (FR-013).

`Controller::willClose`, `C/controller.cpp:471-512`

| Line | Statement | Goes to |
|---|---|---|
| 473 | ON: `presentation_->editorClosing(editor)` | `closing`, first |
| 480 | `closePresetBrowserIn(frameOf(editor))` | `closing`, subject to S-2 |
| 481-483 | `updateBanner->stopPolling()` | gone, shared |
| 486 | `views_.forget(editor)` | gone, shared |
| 492-495 | drop the gesture and the blend snapshot when no window is left | `closing`, **only when this window leads the gesture**. It is abandoned, not flushed, as today |
| 502-511 | count down with a floor; at 1 -> 0 the gate message with a = 0 | count and floor gone; message to `lastClose` |

`tick`, `tickWindow`: none (`tickIntervalMs` 0).

`terminate()` (:200-217) sets the count to 0 (:210) and sends nothing today. With `windows_.terminate()` a host that terminates first gets the gate message "closed". That is a small change of behaviour; no present check forbids it: the count of messages in `T/custom_view_test.cpp:1324` is taken after `terminate()`.
The hooks must stay configured after `terminate()`: the same section calls `didOpen(nullptr)` after it and expects a new gate message (:1326-1328).

## 4. Callbacks and "the" editor

**Callbacks that capture a view, a frame or a window: none in the controller.** What there is:

| Where | Captures | Verdict |
|---|---|---|
| `C/controller.cpp:112-115` (ON, constructor) | `this`; gets the frame as an argument | fine |
| `U/cloud_view.cpp:390` (own timer) | the view itself, which ends the timer in `removed()` | fine |
| `SeraphisEditSubController::editor_`, `owner_` (`U/edit_sub_controller.h:120`) | raw editor pointer, made and deleted with the views of that editor | allowed: it is a key for `windows_.of(editor)` |
| `U/cloud_view` `controller_` | raw controller pointer | fine; the editor holds a reference on the controller |

**Places that use "the" editor (newest) or the one common value**

| Place | Use | Afterwards |
|---|---|---|
| `C/controller.h:245-250` `cloudView()`, `drawer()` | newest set | `...ForTest` |
| `C/controller.h:270-272` `macroRingsForTest()` | newest set | stays |
| `C/controller.cpp:553-555` `presetBrowserForTest()` | newest editor | stays |
| `C/controller.cpp:529` | newest editor, ON only | stays inside the macro |
| `C/controller.cpp:595-610` `setSelectedSlot(int)` | writes the common slot, shows it in every window, clears `mirrorBlendSnapshotValid_`, sends kind 6 | `setSelectedSlot(editor, slot)`; only caller `U/edit_sub_controller.cpp:151` |
| `C/controller.cpp:588-593` `showSelectedSlot` | common slot | slot of the window |
| `C/controller.h:231-233` `blendSourceSlot()` | common slot | `static int blendSourceSlot(int slot)` |
| `U/edit_sub_controller.cpp:160`, :162, :173, :190, :191 | common slot | slot of `editor_`'s window |
| `U/edit_sub_controller.cpp:199`, `U/cloud_view.cpp:471` | `beginEditGesture()` without a window | with the leading window (S-4) |

`toggleDrawer` :557, `setDrawerTab` :564, `setCloudViewEditMode` :582 take the editor already. They must also work for a set that was never opened: `T/custom_view_test.cpp:1036-1060` calls them with a null editor and no `didOpen`.

`endEditGesture()` (`U/edit_sub_controller.cpp:217`) takes no window. With one gesture at a time that is enough.

## 5. The editor for the probe

- **Template:** `editor` (`plugins/seraphis/resources/editor.uidesc:165`), 1000 x 700, `sub-controller="SeraphisEdit"` (:167).
- **Switch containers:** none.
- **Pages the plugin shows itself:** the seven child containers of `DrawerContainer` (:277): Cloud, Morph, Body, Atmos, Aether, FX, Life/Env. Open the drawer with `toggleDrawer(editor)`, step with `setDrawerTab(editor, 0..6)`. Collapsed rect and open rect: `U/drawer_container.h:61-62`.
- **Processor data:** one way, a `CloudFrame`. `controller.onDataExchangeBlocksReceived(0, 1, &block, 0)` with a block that points at a `CloudFrame`; the newest block of at least `sizeof(CloudFrame)` wins, the user context id is not looked at (`C/controller.cpp:762-780`). The same bytes can come through `notify` (:788-803) as the IMessage form. Example: `TP/presentation_threads_test.cpp:802`.
  The view pulls the frame from the controller at its own tick or draw. Headless its timer never runs, so the describer has to call `onTimerForTest()` (`U/cloud_view.cpp:405`) or `renderForTest()` before it reads.
- **State that reaches views without a parameter:** `setComponentState` seeds `slotMirror_` and `cachedCloudFrame_` (`C/controller.cpp:263-295`, :292).
- **Tick seam:** none, and none is missing: the controller has no tick.
- **Untagged views that an FR names:** none for Seraphis.

**Custom view classes**

| Class (count) | Getters for the text |
|---|---|
| `CloudView` (1), `U/cloud_view.h` | `mode()` :118, `selectedSlot()` :121, `referenceHz()` :136, `selectedSlotContributes()` :144, `drawnPointsForTest()` :177 after `renderForTest()` :211. Counters :147-149 are no picture: leave them out |
| `DrawerContainer` (1), `U/drawer_container.h` | `isOpen()` :83, `activeTab()` :92, `tabPageCount()` :97, `tabPage()` :100 |
| `MacroRingKnob` (5) | none of its own; those of its base class `ArcKnob` |
| `ArcKnob` (79), shared | `plugins/shared/src/ui/arc_knob.h:81-110` |
| `ToggleButton` (13), shared | `plugins/shared/src/ui/toggle_button.h:101-155` |
| `IconSegmentButton` (2), shared | `getSelectedSegment()` :171 |
| `OutlineBrowserButton` (1, preset button), shared | `title()` (`outline_button.h`) |
| `ZoomOptionMenu` (1), shared | the value of its base class `COptionMenu` |
| `UpdateBannerView`, `CheckForUpdatesButton`, `VersionLabel` (1 each), shared, `update_banner_view.h:33`, :278, :406 | **none (PC8)**. The banner's visibility is readable through `CView` |

`renderForTest()` changes the draw counter and the cached points, so call it once per comparison and window. It gives positions and sizes; colour and the override marks are not covered.

**Controls that no event moves**

| Control | Tag | Verdict |
|---|---|---|
| Mode, Blend, Tilt, slot bar | 9001, 9003, 9004, 9200 | S-3: must be moved by `pages` or an event of the reference run |
| Drawer handle, tab bar | 9002, 9100 | moved by the drawer pages |
| Preset button | 9000 | fixed face: named exclusion |
| `VersionLabel`, `CheckForUpdatesButton`, `UpdateBannerView` | none | fixed, or shown by the update check only: named exclusions, the same in all nine plugins |
| `ZoomOptionMenu` | -1 | shows the zoom of its window: moved by a zoom event, or the common exclusion |

## 6. Tests that touch what moves

`T` files unless named otherwise.

| Name | Uses | Edit |
|---|---|---|
| `cloudView()` | `custom_view_test.cpp:1023`, :1529, :1639; `editor_lifecycle_test.cpp:372`, :450, :479 | new name |
| `drawer()` | `custom_view_test.cpp:1024`, :1530, :1640; `editor_lifecycle_test.cpp:373`; `editor_screenshot_test.cpp:146`, :209; `editor_windows_test.cpp:248`; `TP/presentation_lifecycle_test.cpp:296`, :943, :1070 | new name |
| `blendSourceSlot()` | `custom_view_test.cpp:563` | argument (plan 7.5) |
| `selectedSlot()` of the controller | `custom_view_test.cpp:562`; `editor_windows_test.cpp:189`, :195 | none; it means "last chosen" from now on |
| slot shown in both windows | `editor_windows_test.cpp:198-205` | changed assertion (FR-049) |
| `editorOpenCountForTest()` | `custom_view_test.cpp:1252-1320` | S-1 |
| browser open after `terminate()` | `editor_lifecycle_test.cpp:601-651` | S-2 |
| `macroRingsForTest()` | `custom_view_test.cpp:1025`, :1533; `editor_lifecycle_test.cpp:374` | none |
| `subControllerInstanceCountForTest()` | `custom_view_test.cpp:956`, :963, :1019, :1021; `editor_lifecycle_test.cpp:377`; `editor_windows_test.cpp:249` | none (S-5) |
| `presetBrowserForTest()` | `custom_view_test.cpp:1172-1201`; `editor_lifecycle_test.cpp:638`; `TP/presentation_menus_test.cpp:166`; `TP/presentation_state_test.cpp:849` | none |
| `togglePresetBrowser(editor)` | `editor_lifecycle_test.cpp:637` | none |
| `setCloudViewEditMode(editor, ...)` | `editor_screenshot_test.cpp:157`, :160 | none |
| `beginEditGesture()` without argument | `custom_view_test.cpp:1357`, :1401, :1417 | none if the new parameter has a default |
| null editor: `didOpen` / `willClose` / `createCustomView` / `createSubController` | `custom_view_test.cpp:950`, :959, :961, :1020, :1050, :1060, :1255-1326 | none apart from S-1 |

No test calls the controller's `setSelectedSlot`. `TP/presentation_oracle.cpp` and `TP/presentation_schema_test.cpp`, which T220 lists, use none of these names. `U/presentation_adapter.cpp` (:105, :113) and `C/presentation_schema.cpp` use none either.

## 7. For W27

Holds. Parameter 0 is `MasterGain` (`plugins/seraphis/src/plugin_ids.h:82`, `editor.uidesc:47`). Its `CSlider` (:189) is a direct child of the template root, in the header; no container around it is hidden and there is no switch container.
