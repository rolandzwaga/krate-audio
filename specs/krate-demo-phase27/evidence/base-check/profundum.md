# Base check: Profundum (T019)

Read at commit `81ecb13c31cfca87a6a9770860cc9f92e577b0aa`. Nothing was built or run: every "goes red" below is a conclusion from reading, not a test result.

Short names: `C` = `plugins/profundum/src/controller`, `U` = `plugins/profundum/src/ui`, `T` = `plugins/profundum/tests/unit/controller`, `TP` = `plugins/profundum/tests/unit/presentation`.
"ON" = a build with `KRATE_PRESENTATION_API`.

**Result: no row contradicts an FR. Two present test cases do not survive the plan as written (P-1, P-2), and neither file is in T230's list. Both need a decision before T230.**

## Points for T020

| Id | What | Where | What it changes |
|---|---|---|---|
| **P-1** | `Profundum_UiLayout` changes the page of an **open** window with `ctl.setActivePage()`, `ctl.setActiveTab()` and `panel->showSessionState()`. In plan 4.10 the panel reads the page of its window and the controller holds only "last chosen", so these calls would not move the open window | `T/editor_layout_test.cpp:1038`, :1063-1065 | The case checks MAIN four times or goes red. Plan 4.10 speaks only of :977-1006. Choices: a setter that takes the editor and writes window and last chosen (the test names the editor), or the test presses the two strips. Assertions stay in both |
| **P-2** | "opening the preset browser after the controller terminates with the editor open is safe" asks `presetBrowserViewForTest()` **after** `terminate()`. The seam answers from the newest editor (`C/controller.cpp:1071-1073`); `windows_.terminate()` drops every set, so it answers null | `T/editor_lifecycle_test.cpp:558-564`, `REQUIRE` at :560 | Goes red. Choice: take the pointer in the "before terminate" callback, as the Seraphis case does (`plugins/seraphis/tests/unit/controller/editor_lifecycle_test.cpp:636-641`); assertions stay. `openPresetBrowser(editor)` itself still works, it goes by the frame of its editor (`C/controller.cpp:1057-1069`) |
| P-3 | That same case leaves the browser **open** when the editor closes. Today `willClose` closes it and removes the keyboard hook from the living frame (`C/controller.cpp:1025-1027`). After `terminate()` the later `willClose` does nothing (FR-004), so the hook stays until the frame dies | `plugins/shared/src/ui/preset_browser_view.cpp:1027-1046` | Not checked whether that can reach freed memory. Seraphis has the same question; choice 1 of its S-2 (the controller's `willClose` closes the browser itself) answers both |
| P-4 | `EditorViews::panel` is not a view. `ProfundumPanelSubController` is a `DelegationController`, an `IControlListener` that is no `CView` | `C/controller.h:448`; `extern/vst3sdk/vstgui4/vstgui/uidescription/delegationcontroller.h:12`, `icontroller.h:19` | A `ViewSlot` cannot watch it by itself. It stays a pointer that its destructor clears, as today, or a slot whose view is the template root |
| P-5 | `unregisterPanel` runs from the destructor of the panel, after `willClose`. It searches with `forEach` and must keep doing so: `of(editor)` would make a new set for a closed editor | `C/controller.h:227-233`; `U/panel_sub_controller.cpp:115-125` | A trap for T230 |
| P-6 | The present seams ask more of the shared solution than plan 3.3 says, see "Needs of the present tests" in part 5 | | Input for T052 |
| P-7 | There is a second schema listing since phase 23: `presentation-schema.r2.txt`, and `schemaRevision` is 2 | `plugins/profundum/tests/data/`; `C/presentation_schema.cpp:496` | Plan and T230 name only `r1`. `r2` has to stay unchanged as well |

**A visible bug today that the phase fixes:** page and tab are one value for all windows, but each panel shows its page only when it is told to. Example: window 2 is on ADVANCED, window 1 picks MAIN, then a tab pick in window 2 re-reads the common page and window 2 jumps to MAIN (`U/panel_sub_controller.cpp:157`, :305-310, :520-543). It deserves a line in the changelog.

## 1. Facts

### FR-030

| Claim | Now |
|---|---|
| `EditorViews` holds raw pointers | holds. Struct `C/controller.h:441-451`, `views_` :452; the comment starts at :438 |
| `stopPolling`, `forget`, `stopEditorSyncTimer` | holds. `C/controller.cpp:1028-1030`, :1033, :1034-1036; also in `terminate()` :188 |
| Page and tab are one value for all windows | holds. `C/controller.h:458-459` |
| FR-013: a new window starts on the last chosen page and tab | holds already today: the panel reads the common values when it is built |

### Plan 4.1 and 4.10

| Claim | Now |
|---|---|
| ON: `stopService()` is the first statement of `terminate()` (`controller.cpp:183-187`) | holds, :186 |
| `EditorViews` at `controller.h:439-452`; `activePage_`, `activeTab_` at :458-459 | holds |
| `panel_sub_controller.cpp` :157, :163, :184, :188, :306-310, :520, :526, :540, :543 | holds. The first pair starts at :305 |
| `editorSyncTimer_`, 100 ms | holds. `C/controller.h:454`, made at `C/controller.cpp:989-992` |
| `hasEditorSyncTimerForTest`, `editorSyncIntervalForTest`, `editorSyncTickForTest` | hold. `C/controller.h:251-256` |
| `willClose` resets page and tab when the closing window is the newest (`controller.cpp:1017-1024`) | holds, ON only, :1019-1023 |
| `editorClosing` returns at once after `stopService` (`presentation_service.cpp:134-140`) | holds |
| The public `newestEditor()` (:248) moves inside the macro | holds that it is outside today. Users: `C/controller.cpp:122-128` and :1063 (macro), :1019 (macro), :1072 (`...ForTest`, **outside** the macro), `U/presentation_adapter.cpp:70`. The seam has to use `windows_.newestEditor()` |
| `editor_layout_test.cpp:977-1006` stays | holds for these lines. The same file has P-1 further down |
| Section "terminate with the editor open", checks :831-832 | holds. `TP/presentation_lifecycle_test.cpp:786`, :831-832. It asks `activePage()` / `activeTab()`, the last chosen values; `closing` inside `terminate()` resets them, so it stays green |
| `plugins/profundum/CLAUDE.md:115-117`, "Sync timer" | holds. It says "stopped in `willClose` / `terminate`", which becomes untrue |

### Plan 7.3 and 3.9

| Claim | Now |
|---|---|
| Pages: MAIN, and ADVANCED with each of its three tabs | holds. `editor.uidesc` page-main :148, page-advanced :207, tab-sections :209, tab-modulation :367, tab-settings :421 |
| Actions "page", "tab" | hold. Strips with session tags 9100 (:142) and 9110 (:208) |
| Parameter 200, `CoreDepth`, :153, in `page-main` | holds |
| Output gain (0), :307, is inside `page-advanced` (:207) | holds |

## 2. Members

Kinds by table S1 of the spec.

| Member (`C/controller.h`) | Line | Kind | Afterwards |
|---|---|---|---|
| `EditorViews::ringKnobs` (targets x 4) | 443-444 | views, per window | array of slots |
| `EditorViews::adsrDisplay` | 445 | view, per window | slot |
| `EditorViews::barViews` (2) | 446 | views, per window; **written** at `C/controller.cpp:938-943`, read nowhere | slots, or gone |
| `EditorViews::spreadView` | 447 | view, per window | slot |
| `EditorViews::panel` | 448 | sub-controller, per window, no view | set (P-4) |
| `EditorViews::morphIndicator` | 449 | view, per window | slot |
| `EditorViews::updateBanner` | 450 | view, per window | shared solution (`banner(editor)`) |
| `views_` | 452 | the store | shared solution (`EditorWindows`) |
| `editorSyncTimer_` | 454 | timer, one while a window is open | shared solution (tick, 100 ms) |
| `openGestures_` | 455 | `beginEdit` minus `endEdit`, all windows | controller |
| `activePage_`, `activeTab_` | 458, 459 | selection, per window (DS3) | selection `page`, `tab` in the set; the members stay as "last chosen" |
| `paramBeingSet_` | 456 | echo guard | controller |
| `presetManager_`, `updateChecker_` | 405, 406 | services | controller; both must outlive `terminate()` (`C/controller.cpp:189-192`) |
| `presetTabLabels_` | 408 | fixed list | controller |
| `mirror_`, `compare_`, `compareChanges_`, `inStateLoad_`, `redisplayCount_`, `pullAwaitingReply_`, `pullRedisplayed_`, `names_` | 409-419 | mirrors of processor state and their transport | controller |
| `cachedFrame_`, `dataExchangeReceiver_`, counters, `frameSinceOpen_` | 423-431 | processor data | controller |
| `field_`, `spreadModel_` | 435, 436 | model computed from parameters | controller |
| `presentation_` (ON) | 135 | service | controller |

The controller has no listener and no watcher; it follows parameters in `setParamNormalized` (`C/controller.cpp:275-334`). The panel holds raw pointers to views of its own window (`U/panel_sub_controller.h:196-210`); only `macroControls_` is dropped when a view dies. `HarmonicBarView` has a timer of its own, 33 ms, from `attached()`; it stays.

`clearRingKnobs()` writes `views.ringKnobs = {}` (`C/controller.h:322-324`). Slots are neither copied nor moved, so this does not compile with slots: clear each one.

## 3. `didOpen` and `willClose`

`Controller::didOpen`, `C/controller.cpp:979-1014`

| Line | Statement | Goes to |
|---|---|---|
| 980 | `views_.of(editor)` | gone, shared |
| 983-986 | `addPresetBrowser(frame, ...)`: one hidden browser per frame | `opened` |
| 989-992 | make the sync timer when there is none | gone; `tick` with `tickIntervalMs` 100 |
| 994-996 | `refreshMacroRings()`, `refreshSpreadModel()`, `refreshEndpointCaptions()` | `opened`. They run over every window, which is harmless |
| 997-999 | panel `refreshAnchorDimming()` | `opened`, for this window |
| 1001-1003 | `updateChecker_->checkForUpdate(false)` | `opened` |
| 1004-1006 | `updateBanner->startPolling()` | gone, shared |
| 1007-1013 | ON, only with a frame: `showPageAndTab(0, 0)`, `presentation_->editorOpened(editor)` | `opened`, last, for this window |

`created` sets `page` and `tab` to the last chosen values (FR-013).

`Controller::willClose`, `C/controller.cpp:1016-1037`

| Line | Statement | Goes to |
|---|---|---|
| 1018 | ON: `presentation_->editorClosing(editor)` | `closing`, first |
| 1019-1023 | ON: page and tab back to 0 / 0 when the closing window is the newest | `closing`, second; writes the last chosen values |
| 1027 | `closePresetBrowserIn(frameOf(editor))` | `closing`, see P-3 |
| 1028-1030 | `updateBanner->stopPolling()` | gone, shared |
| 1033 | `views_.forget(editor)` | gone, shared |
| 1034-1036 | stop the timer when no window is left | gone, shared |

`firstOpen`, `lastClose`, `tickWindow`: empty.
`tick`: the body of `onEditorSyncTick` (:1085-1090): when `openGestures_` is 0, send `kMsgRequestSync` once. The first half of its condition, "no timer", goes.
`terminate()`: `stopEditorSyncTimer()` (:188) becomes `windows_.terminate()`.

Noted, not confirmed: when a window closes between `beginEdit` and `endEdit` and no `endEdit` follows, `openGestures_` stays above 0 and the pull stops for the life of the controller. The same today.

## 4. Callbacks and "the" editor

**Callbacks that capture a view, a frame or a window: none in the controller.**

| Where | Captures | Verdict |
|---|---|---|
| `C/controller.cpp:107` (ON, constructor) | `this` | fine |
| `C/controller.cpp:725`, :733, :738 (callbacks of the envelope display) | `this` only | fine |
| `C/controller.cpp:989-992` (sync timer) | `this` | goes with the timer |
| `ProfundumPanelSubController::owner_`, `editor_` (`U/panel_sub_controller.h:192-193`) | raw pointers, made and deleted with the views of that editor | allowed: `editor_` is the key of its window |

**Places that use "the" editor (newest) or the one common value**

| Place | Afterwards |
|---|---|
| `C/controller.h:216-219` `activePage()`, `setActivePage()`, `activeTab()`, `setActiveTab()` | last chosen only, see P-1 |
| `C/controller.h:248` `newestEditor()` | inside the macro |
| `C/controller.h:260-262` `panelForTest()`, :331-333 `morphIndicatorForTest()` | stay |
| `C/controller.cpp:122-128` `showPageAndTab(page, tab)` (ON) | takes the window. Caller `U/presentation_adapter.cpp:58-59` means the served one: pass the newest |
| `C/controller.cpp:130`, :135-137 `presetBrowserIsOpen()`, `closePresetBrowser()` (ON) | served window, stay inside the macro |
| `C/controller.cpp:1063` | inside the macro, stays |
| `C/controller.cpp:1071-1073` `presetBrowserViewForTest()` | stays, asks `windows_` (P-2) |
| `U/panel_sub_controller.cpp:157`, :163, :184, :188, :305-310, :520, :526, :540, :543 | page and tab of the window of `editor_`; a pick also writes the last chosen ones |

Three register functions have a default editor of `nullptr`: `registerRingKnob` (`C/controller.h:320`), `registerMorphIndicator` (:330), `wireAdsrDisplay` (:347). Tests use them without a window, so the set of the null editor must work without `didOpen`.

## 5. The editor for the probe

- **Template:** `editor` (`plugins/profundum/resources/editor.uidesc:133-134`), 960 x 600, `sub-controller="ProfundumPanel"`.
- **Switch containers:** none.
- **Pages the plugin shows itself:** MAIN; ADVANCED with SECTIONS, MODULATION, SETTINGS. Go there by pressing the strips (tags 9100 and 9110) in the window under test, which is also the way of the user (`U/panel_sub_controller.cpp:289`).
- **Processor data,** four ways:

| Data | Call in a test |
|---|---|
| Spectrum frame | `queueOpened(...)`, then `onDataExchangeBlocksReceived(P::kProfundumFrameUserContextId, 1u, &block, 0)`; example `T/editor_windows_test.cpp:100-108`; receiver `C/controller.cpp:785-836` |
| Compare mode | `controller.notify(message)` with `kMsgCompareMode`, integer `mode`; example `T/editor_windows_test.cpp:91-97`; receiver `C/controller.cpp:478` |
| Endpoint | `notify` with `kMsgEndpoint`, integer `endpoint`, binary `blob` of `kMorphStateBytes`; `C/controller.cpp:442-467` |
| Names of the endpoints | `setComponentState`, or `setEndpointName` |

  The message names are in `plugins/profundum/src/plugin_ids.h:98-103`.
- **Tick seam:** `editorSyncTickForTest()` (`C/controller.h:256`) runs the whole timer body. None is missing.
- **Untagged views that an FR names:** none for Profundum. One untagged label does change, "Held at A" (:265): it shows only with Anchor Morph Mode = Hold **and** Edit Target = B (`U/panel_sub_controller.cpp:455-469`). The default mode is Blend (`plugins/profundum/src/parameters/morph_params.h:179`), so an event has to set both (1000 and 1001) if it is to be seen moving.

**Custom view classes**

| Class (count) | Getters for the text |
|---|---|
| `HarmonicBarView` (2), `U/harmonic_bar_view.h` | `variant()` :72, `barHeightsForTest()` :75, `anchorHeightForTest()` :76. Its timer does not run headless: call `onTickForTest(dt)` :77 on each view with the same `dt` first |
| `SpreadCurveView` (1) | `sampledValuesForTest()` :56, `kneeMarksForTest()` :57, `wideLabelVisibleForTest()` :58 |
| `OffsetRingKnob` (19) | `getOffset()` :53, `ringSpan()` :56, and those of `ArcKnob` |
| `MorphIndicatorSlider` (1) | `indicatorPosition()` :54, `hasIndicator()` :55 |
| `ArcKnob` (46), shared | `plugins/shared/src/ui/arc_knob.h:81-110` |
| `BipolarSlider` (6), shared | `bipolar_slider.h:73-96` |
| `ADSRDisplay` (1), shared | `adsr_display.h:240-256`, :374-381, :436-450, :554-581 |
| `OutlineBrowserButton` (1, preset button), shared | `title()` (`outline_button.h`) |
| `ZoomSegmentButton` (2), shared | the selected segment of its base class `CSegmentButton` |
| `UpdateBannerView`, `CheckForUpdatesButton`, `VersionLabel` (1 each), shared, `update_banner_view.h:33`, :278, :406 | **none (PC8)**. The banner's visibility is readable through `CView` |

**Controls that no event moves**

| Control | Tag | Verdict |
|---|---|---|
| Page strip, tab strip | 9100, 9110 | moved by the pages |
| Compare switches | 9200, 9203 | moved by the compare message |
| Copy buttons | 9201, 9202, 9204, 9205 | push buttons with a fixed face: named exclusions |
| Name fields and captions | 9210, 9211, 9220, 9221 | moved by a state load or an endpoint message, when the two states have different names |
| Preset button | 9400 | fixed face: named exclusion |
| `VersionLabel`, `CheckForUpdatesButton`, `UpdateBannerView` | none | named exclusions, the same in all nine plugins |
| `ZoomSegmentButton` (2) | -1 | show the zoom of their window: moved by a zoom event, or the common exclusion |

**Needs of the present tests on the shared solution (P-6)**

| Seam | What the test asks | So |
|---|---|---|
| `editorSyncIntervalForTest()` | 100 while a timer exists, 0 otherwise (`T/editor_sync_test.cpp:68-69`) | `EditorWindows` has no accessor for the interval. The controller can answer `hasTimerForTest() ? 100 : 0` |
| `hasEditorSyncTimerForTest()` | true while a window is open (`T/editor_sync_test.cpp:62-71`, `T/editor_windows_test.cpp:176`, :183), today "the timer **object** exists" (`C/controller.h:251`) | `hasTimerForTest()` must mean the object, not that a platform timer runs; otherwise these cases go red on Linux |
| `editorSyncTickForTest()` after the last close | sends nothing (`T/editor_sync_test.cpp:98-100`) | `tickForTest()` does nothing when no window is open |
| `viewPointersNullForTest()` | false after a registration for a window that was never opened, true after `willClose(nullptr)` (`T/editor_lifecycle_test.cpp:387-396`) | answer from "is there any set" (`newest() == nullptr`), not from `openCount()` |

## 6. Tests that touch what moves

`T` files unless named otherwise; `preset_browser_test.cpp` is in `plugins/profundum/tests/integration`.

| Name | Uses | Edit |
|---|---|---|
| `setActivePage()`, `setActiveTab()`, `showSessionState()` | `editor_layout_test.cpp:1063-1065` | P-1 |
| `presetBrowserViewForTest()` | `editor_lifecycle_test.cpp:559` | P-2 |
| | `preset_browser_test.cpp:515`, :517, :523, :561; `editor_layout_test.cpp:1312`; `TP/presentation_tooltip_test.cpp:480` | none |
| `activePage()`, `activeTab()` | `editor_layout_test.cpp:977`, :983, :990, :1005, :1006; `TP/presentation_lifecycle_test.cpp:287-288`, :831-832, :882, :885; `TP/presentation_menus_test.cpp:446`; `TP/presentation_state_test.cpp:531-532`; `TP/presentation_tabs_test.cpp:292-293` | none: one window, or the served one picked last |
| `panelForTest()` | `editor_layout_test.cpp:1038`; `macro_ui_test.cpp:607`, :698; `morph_component_test.cpp:349`, :529, :603 | none |
| `presetBrowserIsOpen()` | `TP/presentation_lifecycle_test.cpp:289`; `TP/presentation_menus_test.cpp:566`; `TP/presentation_popup_test.cpp:329`; `TP/presentation_state_test.cpp:533` | none |
| `closePresetBrowser()` | `TP/presentation_state_test.cpp:680` | none |
| `openPresetBrowser(editor)` | `preset_browser_test.cpp:516`, :556, :558; `editor_lifecycle_test.cpp:561`; `TP/presentation_menus_test.cpp:573`; `TP/presentation_two_editors_test.cpp:369` | none |
| `viewPointersNullForTest()` | `preset_browser_test.cpp:562`; `editor_lifecycle_test.cpp:269-431`; `editor_sync_test.cpp:72`, :160; `editor_windows_test.cpp:184` | none (P-6) |
| `hasEditorSyncTimerForTest()`, `editorSyncIntervalForTest()`, `editorSyncTickForTest()` | `editor_sync_test.cpp:62-130`; `editor_windows_test.cpp:176`, :183 | none (P-6) |
| `registerRingKnob()`, `clearRingKnobs()` | `macro_ui_test.cpp:578`, :592 | none |
| `registerMorphIndicator()`, `morphIndicatorForTest()` | `ui_views_test.cpp:341-382`; `editor_lifecycle_test.cpp:392-423` | none |
| `wireAdsrDisplay()` | `custom_view_laws_test.cpp:355`, :382 | none |
| `willClose(nullptr)` | `editor_lifecycle_test.cpp:394`; `editor_sync_test.cpp:159` | none |

No test calls `newestEditor()`. `TP/presentation_oracle.cpp`, the only presentation test that T230 lists, uses none of these names. T230's list needs `T/editor_layout_test.cpp` (P-1) and `T/editor_lifecycle_test.cpp` (P-2).

## 7. For W27

Holds. Parameter 200 is `CoreDepth` (`plugins/profundum/src/plugin_ids.h:151`, `editor.uidesc:51`). Its `OffsetRingKnob` (:153) is inside `mass-group` (:149) inside `page-main` (:148), the page a new controller shows first. There is no switch container.
One caution: a window opens on the page chosen last, so in an OFF build the control is visible at open only when nobody picked ADVANCED before in that controller.
