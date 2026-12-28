# Base check: Innexus (T015)

Read at HEAD `81ecb13c3`. `git log 239cb3cb0..HEAD -- plugins/innexus plugins/shared/src/ui` is empty, so the lines of the spec and the plan still apply. Nothing was built and no test was run. A statement that is a
conclusion and not a line of code says "from reading".

Short names: `C` = `plugins/innexus/src/controller/controller.cpp`, `H` = `controller.h`, `S` = `controller_view_sync.cpp`, `A` = `controller_adsr.cpp`, `ST` = `controller_state.cpp`, `M` = `modulator_sub_controller.cpp`
(all in `plugins/innexus/src/controller/`), `V` = `plugins/innexus/src/controller/views`, `U` = `plugins/innexus/resources/editor.uidesc`, `T` = `plugins/innexus/tests`, `SUI` = `plugins/shared/src/ui`,
`VG` = `extern/vst3sdk/vstgui4/vstgui`.

**Result: one CONTRADICTION**, inside the spec: FR-023 resets five members at the last close, S1 and DS7 keep today's reset, and today only three are reset (row F8). Its effect is small and visible with one window. The
choices are under the first table. Everything else holds, or has moved, or is a gap that the later tasks need: "Points to carry on" (P1 to P13) at the end.

---

## 1. Facts

### FR-023

| No | Claim | Verdict | What is there |
|---|---|---|---|
| F1 | `createCustomView` :947, `didOpen` :1091, `willClose` :1156 | holds | the same lines in `C` |
| F2 | The views in `controller.h:224-284` become per window | holds | H:224 (`displayTimer_`) to H:284 (`activeEditor_`). The range also has members that are not views: H:244-245, H:251 (part 2) |
| F3 | IN-1: a second window overwrites the pointers of the display views | holds, but not for the modulator views | assigned without a condition at C:982, :988, :994, :1000, :1023, :1030, :1058. The two `ModulatorActivityView` pointers are "first free slot" (C:1009-1012): both are taken when window 2 opens, so the views of the **second** window are never stored and freeze, not those of the first (P4) |
| F4 | IN-1: any close nulls all, stops the timer, resets the data state (:1156-1207) | holds, except F8 | the editor argument is unnamed (C:1156); timer C:1159-1163; pointers C:1181-1196; data state C:1201-1203 |
| F5 | IN-2: the six containers are looked up only while the pointer is null (:150, :196, :243, :297, :321) | holds | the same five lines in `S`. S:243 covers two containers (modal, waveguide). Which window is frozen depends on the container: P3 |
| F6 | IN-3: the overlay is made only when none exists (:1130), so Expand in window 2 opens it in window 1 | holds | C:1130; the button C:171-240 calls `openAdsrExpandedOverlay()` at C:231. After window 1 has closed the pointer is null (C:1196), so Expand in window 2 does nothing |
| F7 | IN-4: any close removes `sampleDropOverlay_`, the overlay of the window opened last (:1173-1178); `getFrame()` is null in a headless editor | holds | C:1173-1178. `CFrame::open` returns false without a system window (`VG/lib/cframe.cpp:206-209`); `CViewContainer::addView` attaches only when attached itself (`VG/lib/cviewcontainer.cpp:526-530`); the frame is set in `CView::attached` (`VG/lib/cview.cpp:446-452`) and returned at :1137-1139. `attachTree` on the template root does not change this: the overlay is its sibling in the frame, not its child |
| F8 | `sharedDisplay_`, `dataExchangeActive_`, `fallbackTickCounter_`, `lastProcessedFrameCounter_`, `staleTickCount_`: advanced once per tick, reset at last close | **CONTRADICTION** with S1 and DS7 ("reset exactly where one window resets it today") | `willClose` resets the first three (C:1201-1203). `lastProcessedFrameCounter_` and `staleTickCount_` are never reset: written only at S:408, S:431 and S:432 |
| F9 | `modInstanceCounter_` numbers the two modulator sub-controllers | holds | H:227, set to 0 at C:1096 and C:1206, used in `createSubController` C:1072-1083, which gets the editor and does not use it |

**The choices for F8.**

- What one window shows today: the host is idle and the cache is cleared (cached counter 0, last counter 0, stale count 3). Close and reopen: nothing is pushed, and the harmonic display keeps its placeholder "No analysis data"
  (`V/harmonic_display_view.cpp:64-70`).
- With all five reset: the stale count runs 0 to 3 again, after three ticks (about 90 ms) an empty frame is pushed (S:406-427), `hasData_` becomes true (`V/harmonic_display_view.cpp:32`) and the placeholder disappears. This is what
  the first open of an instance already does.
- **(a)** Reset the three that are reset today. Follows S1, DS7 and "nothing changes with one window". Recommended (from reading).
- **(b)** Reset all five, as FR-023 is worded, and accept that the placeholder disappears after a reopen.

### Plan 4.5

| Row | Verdict | What is there |
|---|---|---|
| Views to slots; modulator views "first free slot" per window | holds | H:231-281, C:1009-1012 |
| Look-up by tag in the frame of the window | holds | the five look-ups read `activeEditor_->getFrame()` (S:150-151, :196-197, :243-244, :297-298, :321-322) |
| `onDisplayTimerFired`, 30 ms (:1099) | holds | C:1099-1100, body S:367-471. "Transport" in the plan's cell: the tick reads no transport. A stopped host is seen only as "no new frame" (S:401-429) |
| `tickWindow`: visibility, `updateData`, playback position | holds, with a gap | a window opened later gets nothing at its first tick while no new frame arrives, because of the early return at S:401-429 (P1) |
| Reset of the data state (:1156-1207) to `lastClose` | holds | three members: F8 |
| Removal of `sampleDropOverlay_` (:1173-1178) goes | holds | the pointer has no other reader (P12) |
| `testTickDisplayTimer()` (`controller.h:176`) stays | holds | H:176, calls `onDisplayTimerFired()`. Three tests call it with **no window open** (P2) |

### Plan 7.3 and the candidates

| Row | Verdict | What is there |
|---|---|---|
| IN-1, two lines (first, both open; second, after the first closes) | holds | from reading: harmonic, confidence, memory, evolution and ADSR views. Do not use a modulator view for the first line (F3) |
| IN-2 (second, both open, `visible` of the impact or bow container; event exciter type; pointers filled at first open, :1110, :1113) | holds | C:1110, C:1113. Only a frame look-up in window 1 fills them, and it needs no attached frame |
| IN-3 (`action_wrong_window`, "expand envelope" in second) | holds | the unfixed code gives more findings: window 2 has no `ADSRExpandedOverlayView`, so also `view_missing`, and the child index of the drop overlay in window 2 is one lower (P5) |
| IN-4 (no red line) | holds | F7. `SampleDropOverlayView::getDropTarget()` can be called directly |
| X-IN-1 (playback position does not reach the overlay) | holds (from reading) | the only caller of `setPlaybackState` in `plugins/innexus/src` is S:466-470, on `adsrDisplayView_`. Nothing calls it on `adsrExpandedOverlay_->getDisplay()` |
| X-IN-2 (the rate knob gets another tag, not its value) | **probably not a bug** (from reading; the case decides) | lines: `syncRateKnobValue` M:27-52, calls M:82-83 and M:110-111. It does nothing without a frame, but `setTag` itself brings the value: see below |
| T180: "the other tables of W5" | none in Innexus | the only mutable static in `src/controller` and `src/update` is `noteNames`, `V/confidence_indicator_view.cpp:65`. There is no `src/ui` |
| T180: `controller_state.cpp` "keeps writing the same bytes" | has no object | `ST` writes nothing: `setComponentState` (ST:60-95) and `importSnapshotFromJson` (ST:100-123) only read. The controller does not override `getState` |

**X-IN-2, the chain.** `CControl::setTag` tells the listener about the change (`VG/lib/controls/ccontrol.cpp:170-177`). The listener is set before the tag (`VG/uidescription/viewcreator/controlcreator.cpp:85-89`), and it is the editor
(`DelegationController::getControlListener`, `VG/uidescription/delegationcontroller.h:26`, forwards to the editor, whose default returns itself, `VG/uidescription/icontroller.h:23`).
`VST3Editor::controlTagDidChange` (`VG/plugin-bindings/vst3editor.cpp:737-756`) makes a `ParameterChangeListener` for the new tag, and its constructor calls `parameter->changed()` (:103-115), which writes the value into the control
without a frame. The comment at M:23-26 says the opposite. T133 or T180 runs `Innexus_ModRateKnobValue`; if it is green on unfixed code, X-IN-2 is recorded as "not a bug".

---

## 2. Members

Lines in `H`. "Slot" = `ViewSlot<T>` in the set of the window.

| Member | Line | Kind by S1 | Place after the phase |
|---|---|---|---|
| `harmonicDisplayView_`, `confidenceIndicatorView_`, `memorySlotStatusView_`, `evolutionPositionView_` | 231-234 | view pointer | slot |
| `modActivityView0_`, `modActivityView1_` | 235-236 | view pointer | slot, first free one of the window |
| `sampleFilenameLabel_`, `sampleLoadContainer_` | 239-240 | view pointer | slot |
| `sampleDropOverlay_` | 241 | view pointer | slot only if something reads it (P12); otherwise gone |
| `adsrDisplayView_`, `adsrExpandedOverlay_` | 257, 260 | view pointer | slot |
| `impactKnobContainer_`, `bowKnobContainer_`, `feedbackContainer_`, `latencyModeContainer_`, `modalKnobContainer_`, `waveguideKnobContainer_` | 266, 269, 273, 277, 280, 281 | view pointer | slot |
| `updateBannerView_` | 254 | view pointer | shared solution (`banner(editor)`) |
| `displayTimer_` | 224 | timer | shared solution, `tickIntervalMs = 30` |
| `activeEditor_` | 284 | "the" editor | gone |
| `modInstanceCounter_` | 227 | per-window value | set, default 0 |
| `cachedDisplayData_` | 220 | processor data | controller |
| `lastProcessedFrameCounter_`, `staleTickCount_` | 287, 290 | data state | controller, once per tick; reset: F8 |
| `sharedDisplay_`, `dataExchangeActive_`, `fallbackTickCounter_` | 302-304 | data state | controller, reset in `lastClose` as today |
| `dataExchangeReceiver_` | 221 | processor data | controller |
| `instanceId_` | 301 | instance value | controller |
| `loadedSampleFilename_`, `loadedSampleFullPath_` | 244-245 | present state, shown at open | controller |
| `updateChecker_`, `presetManager_`, `noteExpressionTypes_` | 217, 251, 309 | instance object | controller |

- W1 finds 19 raw view or editor pointers: 17 for slots, the banner and `activeEditor_`. W2 finds `displayTimer_`.
- No watcher (`IDependent`) and no control listener is in the controller. **No remembered selection exists**, so DS3 has nothing to do here. The open state of the overlay and the drag state are in their views.
- Per window already, outside the controller: `rateKnob_` (raw `CControl*`, `modulator_sub_controller.h:93`), the three tags (:96-102), `syncToggle_` (`WatchedControl`, :105); `dropTarget_` and `dragState_`
  (`sample_drop_target.h:218-220`).
- Functions that take the window afterwards: `updateAdsrDisplayFromParams` S:57, `updateSampleLoadVisibility` S:127, `updateImpactKnobVisibility` S:146, `updateBowVisibility` S:192, `updateResonatorVisibility` S:238,
  `updateFeedbackVisibility` S:293, `openAdsrExpandedOverlay` and `closeAdsrExpandedOverlay` A:163-195.
- Functions that go through all windows: `setSampleFilenameDisplay` S:113 (callers C:1104, C:1286, S:96, ST:81; keep its signature, then `ST` needs no change), `setParamNormalized` with the ADSR forward A:57-74 (`forwardAdsrParamToDisplay`, static, A:121), the calls of
  `updateAdsrDisplayFromParams` at C:1332 and C:1388.
- `terminate()` (C:920-927) touches no view and no timer. `windows_.terminate()` goes before the call of the base class. The new header goes into `krate_plugin_core(innexus_core ...)`, `plugins/innexus/CMakeLists.txt:20`.

---

## 3. `didOpen` and `willClose`

| `didOpen` | Statement | Goes to |
|---|---|---|
| C:1093 | `activeEditor_ = editor` | gone |
| C:1096 | `modInstanceCounter_ = 0` | gone: a new set starts at 0 (`created` has nothing to do) |
| C:1099-1100 | timer | shared solution |
| C:1103-1104 | sample file name | `opened` |
| C:1107, :1110, :1113, :1116 | visibility: sample load, impact, bow, feedback and latency | `opened`, and `updateResonatorVisibility` with them, which is missing today (P6) |
| C:1119-1122 | frame, `frameDesignRect` | `opened` |
| C:1124-1127 | preset browser, save dialog | `opened` |
| C:1130-1135 | ADSR overlay | `opened`, without the condition; slot of the window; the close callback captures `window.ref()` |
| C:1138-1143 | drop overlay | `opened` |
| C:1147-1148 | `checkForUpdate(false)` | `opened` (runs at every open today) |
| C:1149-1150 | `startPolling` | shared solution |

| `willClose` | Statement | Goes to |
|---|---|---|
| C:1159-1163 | timer stopped | shared solution, at the last close |
| C:1166-1170 | banner | shared solution |
| C:1173-1178 | drop overlay removed | gone: it belongs to the frame of its window |
| C:1181-1196 | 16 pointers nulled | gone: the slots end with their set |
| C:1198 | `activeEditor_ = nullptr` | gone |
| C:1201-1203 | data state | `lastClose` (F8) |
| C:1206 | counter | gone |

`firstOpen` and `closing` have nothing.

| Timer body | Statement | Goes to |
|---|---|---|
| S:370-382 | five visibility calls | `tickWindow` |
| S:386-398 | Tier 3 fallback | `tick` |
| S:401-412, S:431-432 | new frame, no frame, or cache cleared: decide, count | `tick`, which leaves the decision for the windows |
| S:413-425 | empty frame to the views | `tickWindow` |
| S:435-470 | cached frame and ADSR playback to the views | `tickWindow` |

---

## 4. Callbacks and "the" editor

| Place | Captures | After |
|---|---|---|
| C:1043-1050, Presets and Save buttons | `[editor]`, a `VST3Editor*` | allowed (root `CLAUDE.md`, FR-032): no view, no window |
| C:1099-1100, timer | `[this]` | gone |
| C:1133, close callback of the overlay | `[this]`, acts on `adsrExpandedOverlay_` | `window.ref()`. It does nothing today: `close()` hides first and calls it then (`SUI/adsr_expanded_overlay.h:45`), and A:191-195 sees `!isOpen()` |
| C:171-240, `ADSRExpandButton` | holds `Controller*`, calls `openAdsrExpandedOverlay()` (C:231) without a window | `windowOf(this)` or a `WindowRef` |
| C:63-166, `SampleLoadButton`; file selector callback C:154-161 | `[ctrl]`, the raw controller, no view | stays. It can arrive after the editor closed: `CNewFileSelector::run` keeps itself alive (`VG/lib/cfileselector.cpp:187-202`) |
| A:87-112, ADSR display callbacks | `[this]`, parameter edits only | stay. They reach every window through `setParamNormalized` |
| `sample_drop_target.h:95-96`, `SampleDropTarget` | raw `Controller*` and its overlay, which owns it | stay |
| S:153, :199, :246, :300, :324, `search` lambdas | `[this, &search]`, run at once, not stored | search the frame of the window they are given |
| C:907-914, preset manager | `[this]` | stay |

"The" editor, `activeEditor_`: C:1093, C:1198, S:150-151, S:196-197, S:243-244, S:297-298, S:321-322. Nothing else in the plugin uses it.

---

## 5. The editor for the probe

**Template.** `Editor`, 800 x 1035 (U:188). The second template `modulator_panel` (U:1237) is used twice (U:571, U:577). There is **no `UIViewSwitchContainer`** and no page that the plugin shows itself. There is no presentation folder.

The hook file must include the headers of the shared view creators itself (`ui/action_button.h`, `arc_knob.h`, `bipolar_slider.h`, `fieldset_container.h`, `toggle_button.h`): in the plugin `entry.cpp` does it, and that file is not in
`innexus_tests` (`T/unit/controller/editor_screenshot_test.cpp:20-26`).

### Paths (child index; `0` is the template root in the frame)

| Path | View | `U` |
|---|---|---|
| `0/0` | header | 195 |
| `0/0/3` | ZoomMenu | 203 |
| `0/0/9`, `/0`, `/1` | sample load container, its Load button, its file name label | 215, -, 217 |
| `0/0/10` | latency mode container | 221 |
| `0/2`, `0/4` | HarmonicDisplay, ConfidenceIndicator | |
| `0/7/6`, `0/9/8` | MemorySlotStatus, EvolutionPosition | |
| `0/10/0` to `0/10/2` | Presets, Save, CheckForUpdates | |
| `0/11`, `0/12` | the two modulator panels; the activity views are `0/11/0/4` and `0/12/0/4` | 571, 577 |
| `0/14/2`, `0/14/3` | impact container, bow container (`visible="false"`) | 726, 783 |
| `0/15/2`, `0/15/3` | modal container, waveguide container (no `visible="false"`) | 856, 926 |
| `0/19/0`, `0/19/3` | ADSRDisplay, Expand button | 1134, 1146 |
| `0/20` | feedback fieldset | 1196 |
| `0/21`, `0/22` | VersionLabel, UpdateBanner | 1226, 1230 |

`didOpen` adds to the frame, after the root and in this order: preset browser, save dialog, ADSR overlay, drop overlay. On unfixed code window 2 has no ADSR overlay.

Counts: ArcKnob 63, CParamDisplay 50, CTextLabel 87, CSegmentButton 6, COptionMenu 7, ToggleButton 8, BipolarSlider 1, ActionButton 2, FieldsetContainer 18.

**Untagged views that an FR names:** sample load container, file name label (text and tooltip), latency, impact, bow, modal and waveguide containers, feedback fieldset, drop overlay, ADSR display, ADSR overlay.

### Custom classes and their getters (PC8)

| Class | Getters |
|---|---|
| `HarmonicDisplayView` | `hasData`, `getAmplitude(i)`, `isActive(i)`. **None for `activeCount_`**, the number of bars (`V/harmonic_display_view.h:47`): needs one, for example `getActiveCountForTest()` (P9) |
| `ConfidenceIndicatorView` | `getConfidence`, `getF0`, `getNumVoices`, `getIsPolyphonic`, `getAnalysisMode`, `getVoice` (`V/confidence_indicator_view.h:39-44`) |
| `EvolutionPositionView` | `getPosition`, `getManualPosition`, `getShowGhost` (`V/evolution_position_view.h:27-29`) |
| `MemorySlotStatusView` | `isSlotOccupied` (`V/memory_slot_status_view.h:27`) |
| `ModulatorActivityView` | `getModIndex`, `getPhase`, `isActive` (`V/modulator_activity_view.h:29-31`) |
| `SampleDropOverlayView` | `getDragState` (`sample_drop_target.h:117`) |
| `ADSRDisplay` | `getAttackMs` to `getReleaseCurve` (`SUI/adsr_display.h:436-444`), `isPlaybackDotVisible` :374, `getPlaybackDotPosition` :381. None for the raw output or stage; the dot position is enough |
| `ADSRExpandedOverlayView` | `isOpen`, `getDisplay`. Its title is a child label |
| `SampleLoadButton`, `ADSRExpandButton` | **none.** Local classes in `C` without a header, with fixed faces "Load" and "Expand": found by path, described by an exclusion |
| shared: `OutlineActionButton` | `title()` |
| shared: `CheckForUpdatesButton`, `UpdateBannerView`, version label | T012 and T082 decide |

### Processor data and the call that delivers it

| Way | Call in a test |
|---|---|
| Display frame | `onDataExchangeBlocksReceived(0, 1, &block, false)` with a `DisplayData`, then the tick (pattern: `T/unit/controller/editor_screenshot_test.cpp:109-121`, `test_data_exchange_receiver.cpp:86-98`). `frameCounter` must differ from the last one shown, or the tick ignores the frame (S:401). Three ticks without a new frame clear every display (S:406-427). The ghost of the evolution view needs a position above 0.001 |
| Messages | `notify(...)` with `SampleFileLoaded` (binary `path`), `DetectedADSR` (`attackMs`, `decayMs`, `sustainLevel`, `releaseMs`, `amount`), `RecalledADSR` (those, `timeScale` and the three curves) (C:1269-1391; pattern `test_data_exchange_receiver.cpp:132-141`) |
| Shared buffer (Tier 3) | only when `setComponentState` found a living processor (ST:84-88), and after more than 10 ticks |
| Preset state bytes | `forwardStateBytes` (C:1265): no view shows them |

`showsProcessorData`: harmonic, confidence, memory, evolution, both activity views, and the playback part of `ADSRDisplay` (its envelope is parameters). With X-IN-1 fixed, also the display of the overlay.

### Component states

- States A and B must differ in: exciter type (one of them Bow; a list parameter that moves by one entry reaches only Impact, so bow would never show), resonance type (Waveguide), input source (Sidechain), Sync of both modulators (off in
  one), sample file path, ADSR.
- A file path gets into the state through `Processor::testInjectAnalysis` (`plugins/innexus/src/processor/processor.h:166`, `filePath` of the analysis).
- **End the hook's processor before the state is used.** The state ends with the instance id, and a living processor is found by it (ST:84-88). The Tier 3 fallback then adds data after 10 ticks that the test did not send.

### What no event of FR-041 moves

- Fixed faces, an exclusion each: 17 fieldsets with fixed titles (only `0/20` changes, by visibility), Load, Expand, Presets, Save, the version label, the Close button of the overlay.
- Shared, answered by T012, T082 and T100: ZoomMenu, UpdateBanner, CheckForUpdates, preset browser and save dialog.
- ADSR overlay, open state: only the action "expand envelope". Its display moves with 720-723 and 726-728.
- Drop overlay, drag state: only through its drop target (`onDragEnter`, `onDragLeave`), which needs a data package double. None exists: `T/unit/controller/test_sample_drop.cpp` tests only `isSupportedAudioFile`.
- **The rate knobs change their tag** with Sync: 612 and 618, 622 and 628 (M:78-117). A path that contains the tag then names another view. A state with Sync off, in which 612 and 622 move, is needed, or the path must not follow the
  tag (P8).

Every control tag that a view uses has a registered parameter. Registered without a control: 0 (bypass), 502 (analysis mode), 618 and 628 (shown by the rate knobs while Sync is on), 726-728 (shown by the ADSR displays). Tags 800-802
have two controls each, in the modal and in the waveguide container. 724 and 725 are not drawn by `ADSRDisplay`.

**Tick seam.** `testTickDisplayTimer()` (H:176) runs the whole timer body. None is missing.

**Action.** "expand envelope": a press on `0/19/3`. Effect: `overlayIn<ADSRExpandedOverlayView>(frame)` is there and `isOpen()`. Host edits: 0. Popups: ADSR overlay, preset browser, save dialog.

---

## 6. Tests that touch what moves

| Name | Uses | Effect |
|---|---|---|
| `testTickDisplayTimer` | `T/integration/test_data_exchange_pipeline.cpp:299`, :347, :377 (**no window open**); `T/unit/controller/editor_screenshot_test.cpp:119` | name stays; must work without a window (P2) |
| `getCachedDisplayData` | `test_data_exchange_pipeline.cpp:206`, `test_data_exchange_receiver.cpp:101` | stays |
| `createCustomView(..., nullptr, nullptr)` with a **null editor** and no `didOpen`, the view freed by the test | `T/unit/controller/test_adsr_display_wiring.cpp:35-36`, :59-60, :90-91 | `windows_.of(nullptr)` and a slot that forgets its view must allow it (P7) |
| `replacePresetManagerForTest`, `getPresetManager` | `editor_lifecycle_test.cpp:164-174`, :247; `T/unit/vst/preset_state_paths_test.cpp:41-42`, :96, :177, :193 | stay |
| `ModulatorSubController(int, nullptr)` | `test_modulator_sub_controller.cpp`, throughout | the constructor keeps its form |
| Editor life cycle | `editor_lifecycle_test.cpp:95-102`, :155-176 (terminate with an open editor), :202-234 (Sync), :238 (`Innexus_PresetBrowserPerEditor`) | stay green without an edit |

No test names a removed member (`activeEditor_`, `updateBannerView_`, an overlay or container pointer, `openAdsrExpandedOverlay`, `closeAdsrExpandedOverlay`, `modInstanceCounter_`). There is no `presentation/` folder in the tests. **No present
test needs an edit.**

---

## 7. W27

Parameter 1, `kMasterGainId` (C:257-259): **holds.** The knob is U:206 (700, 4, 42 x 42), its value display U:208, both directly in the header (U:195) of the template `Editor` (U:188). Neither the knob nor the header has
`visible="false"`, and the file has no switch container.

The UpdateBanner (U:1230, 0, 0, 800 x 60, last child) would cover the knob when it shows. It starts hidden (`SUI/update_banner_view.h:39`), so the lane must keep it hidden with its seeded `update_state.json`. The ADSR overlay, the browser and the
dialog start hidden, and the drop overlay draws nothing without a drag.

---

## Points to carry on

| No | For | Point |
|---|---|---|
| P1 | T180 | S2.5 needs what plan 4.5 does not say: a window opened later must get the cached frame at its first tick, although S:401-429 returns early when no new frame came. Per window: "has had the present frame". A first window must stay as it is today (F8) |
| P2 | T052, T180 | the tick must run its controller part with **zero windows**: `test_data_exchange_pipeline.cpp:299`, :347 and :377 need the cache cleared by the stale count without an editor. Plan 3.3 and FR-005 do not say it. If the shared `tickForTest()` does nothing without a window, `testTickDisplayTimer()` must call the controller part itself |
| P3 | T133 | impact, bow, feedback and latency containers are filled when window 1 opens, so the **second** is frozen. Modal and waveguide are filled at the first tick from `activeEditor_`: if no tick runs between the two opens, the **first** is frozen |
| P4 | T133 | the activity views of the **second** window are frozen while both are open. Belongs to IN-1 |
| P5 | T133 | `view_missing` of the ADSR overlay in second, and the shifted index of the drop overlay, belong to IN-3 |
| P6 | T180 | `updateResonatorVisibility()` is not called at open, only in the tick (S:379), and the waveguide container is not hidden in `U`. A new window shows modal and waveguide knobs on top of each other until the first tick (30 ms). `opened` calls it |
| P7 | T052 | `of(nullptr)` before any `didOpen`, see part 6 |
| P8 | T100, T123 | the tag change of the rate knobs and `view_never_moved` |
| P9 | T102 | a getter for `activeCount_` of `HarmonicDisplayView` |
| P10 | T123 | states and hook processor: part 5, "Component states" |
| P11 | `moved-names.md` | `specs/krate-demo-phase19/plan.md` cites `controller_view_sync.cpp` of Innexus at its lines 50 and 711, for the visibility timer and the containers |
| P12 | T180 | `sampleDropOverlay_` has no reader left; `overlayIn<SampleDropOverlayView>(frame)` finds the view for `Innexus_DropTargetPerWindow` |
| P13 | T180 | plan 4.1 renames seams without `ForTest`, plan 4.5 keeps `testTickDisplayTimer()`. The seam uses no `newest()`, so 4.5 can be followed |

### Other bug candidates (FR-067), from reading, none confirmed by a run

1. **The Sync toggle sends every host edit twice.** `WatchedControl` adds the sub-controller as a second listener (`SUI/watched_control.h:34-39`), `CControl` calls both (`VG/lib/controls/ccontrol.cpp:186-220`, :247-252), and
   `DelegationController` forwards its call to the editor again (`VG/uidescription/delegationcontroller.h:18-21`, end of `ModulatorSubController::valueChanged`). One click on 617 or 627 gives `beginEdit`, `performEdit` and `endEdit` twice. Other
   plugins with a delegating sub-controller can have the same.
2. **The Tier 3 fallback blinks when the host stops.** After the stale clear `lastProcessedFrameCounter_` stays at N and the cache is at 0 (S:411-412); the next tick takes the 0 as a new frame (S:431-432), and the one after copies the old buffer
   again because N differs from 0 (S:391-396). The displays then go on and off in a cycle of about five ticks.
3. **The Tier 3 fallback does not come back after close and reopen.** `sharedDisplay_` is set only in `setComponentState` (ST:87) and nulled at close (C:1201). The spec's edge cases accept that the fallback ends at the last close, so this is
   only a note.
