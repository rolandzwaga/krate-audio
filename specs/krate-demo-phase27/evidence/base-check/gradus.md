# Base check: Gradus (T014)

Read at `81ecb13c3`; the last commit that touched `plugins/gradus` is `1dc43ed35`. Nothing was built or run: every
"bug" below is a reading of the code, not a measurement.

Short names: **H** = `plugins/gradus/src/controller/controller.h`, **C** = `controller.cpp`, **VV** =
`controller_verify_view.cpp`, **VS** = `controller_view_sync.cpp`, **ARP** = `controller_arp.cpp` (same folder);
**UI** = `plugins/gradus/src/ui/`, **SH** = `plugins/shared/src/ui/`, **UID** = `plugins/gradus/resources/editor.uidesc`,
**T** = `plugins/gradus/tests/`.

**Result: no CONTRADICTION with FR-024. Four things need a decision before T102 / T122 / T170** (details in parts 1 and 5):

1. `PianoRollView` can neither move nor be described in the probe as planned (its parameters are linked only when it is attached; the probe never attaches in case 1).
2. GR-3 has no headless way to press "Copy" in a chosen window: a seam in the shared lanes is needed (Ruinae uses the same lanes).
3. The eight speed-curve depth knobs are not bound to their parameters. By reading, they write nothing to the host and do not follow it.
4. A new window does not show everything the tick shows. `opened` should run the window's sync once with **all** flags.

## 1. Facts

| Source | Claim | Finding |
|---|---|---|
| FR-024 | `didOpen` :355, `willClose` :385 | holds: C:355, C:385 (to :464) |
| FR-024, plan 4.6 | lanes, ring, bridge, strips, knobs, labels, piano roll, Markov editor at `controller.h:174-285` | holds: H:174 (timer), H:178-229, H:233-245, H:255, H:258, H:285 |
| FR-024 | `pianoRollView_` becomes per window | the member exists (H:255), but **nothing reads it**: only writes at C:348, C:437, VV:79. A slot would have no reader. No contradiction; T170 may drop it |
| FR-024 | `SpeedCurveViews` joins the set | holds: H:233-245, a `PerEditorViews` today |
| GR-1 | a second window overwrites the pointers through `constructArpLanes()` at :361 | holds: C:361, VV:299, :346, :491, :676, :738; also `createCustomView` C:332, :338, :348 and `verifyView` VV:67-208 |
| GR-2 | any close stops `viewSyncTimer_` and nulls every lane and view (:385-432) | holds: C:388, C:397-433, and the piano roll at C:437. The editor argument is used only for the speed curves (C:445, :455, :461) |
| GR-3 | copy and paste use the lanes of the newest window (`controller_arp.cpp:88-136`) | holds: `onLaneCopy` ARP:88-105, `onLanePaste` ARP:107-143, both through `getArpLane` ARP:27-35 |
| GR-3 | only that window gets the paste entry enabled | holds: ARP:101-104 |
| DS4 | the clipboard is one per controller, never cleared, enabled in a later window | holds: H:275; no write other than ARP:94-99; `wireCopyPasteCallbacks` enables it at open (ARP:155) |
| FR-024 | `viewDirtyFlags_` is read once per tick | holds: VS:200 |
| plan 4.6 | `takePendingViewDirtyFlags()` is called in `syncViewsFromParams()` (:198) | the function is at VS:198, but it calls `viewDirtyFlags_.exchange` itself (VS:200). `takePendingViewDirtyFlags` (H:157-160) does the same and is called only by a test. Same effect |
| FR-024 | lane building :693-705, :870-906, :995 uses the newest editor | holds: VV:693-694, :870, :894, :906, :995 |
| plan 4.6 | `constructArpLanes()` :215-1190 | VV:219-1188 (heading comment from :215) |
| plan 4.6 | a form without an argument stays "if a test calls it" | no test calls it (part 6), so no `...ForTest` form is needed |
| plan 4.6 | containers removed in `willClose` :385-463 | C:455-460: the eight curve editors and the bar only. See part 3 |
| plan 4.6, DS3 | a new window opens on the first lane | holds: `DetailStrip::selectedLane_ = 0` (`UI/detail_strip.h`, private members) and `SpeedCurveViews::selectedLane = 0` (H:243) |
| plan 7.3 | GR-1: `differs`, both open, first, a lane, delivery playhead | can be shown: VS:333-361 writes only the newest lanes. Lanes have `getPlaybackStep` / `getPlayheadStep` |
| plan 7.3 | GR-2: `differs`, first closes, second, a lane | can be shown: the timer is gone (C:388), and a direct call of the sync finds null lanes |
| plan 7.3 | GR-3: `action_wrong_window`, "lane copy and paste", pressed in first | the defect holds, but **the press needs a seam**, see part 5.6 |
| plan 7.3 | `syncViewsFromParams` is private, `controller.h:172-175` | holds: H:172, H:175 |
| X-GR-1 | dimming runs only in the refresh of the flag (VS:466) | holds: VS:466-522 is the only place. Note for the test in part 5.8 |
| plan 3.9 | parameter 4001 at `editor.uidesc:597` | holds, part 7 |
| FR-062 / shared solution | the preset browser and dialog act on their own editor | holds: C:309-318 capture `[editor]`; C:373-374 add them per frame |

## 2. Members (H, private part)

| Member | Line | Kind | After the phase |
|---|---|---|---|
| `viewDirtyFlags_` | 173 | once per controller, atomic | controller |
| `viewSyncTimer_` | 174 | tick timer | shared solution (`tickIntervalMs = 33`) |
| `velocityLane_` .. `midiDelayLane_` (nine) | 178-186 | view pointers (interface) | slots, `ViewSlot<IArpLane>` ×9 |
| `ringDisplay_` | 189 | view pointer | slot |
| `detailStrip_` | 192 | view pointer | slot |
| `ringDataBridge_` | 195 | per-window values and raw lane pointers | set |
| `laneSwingKnobs_[8]`, `laneJitterKnobs_[8]` | 198, 200 | view pointers | slots |
| `ratchetDecayKnob_/Label_`, `ratchetSubSwingKnob_/Label_` | 202-206 | view pointers | slots |
| `strumTimeKnob_/Label_`, `strumDirectionMenu_/Label_` | 208-211 | view pointers | slots |
| `velCurveKnob_/Label_`, `velCurveTypeMenu_/Label_` | 213-216 | view pointers | slots |
| `transposeKnob_/Label_`, `pinNoteKnob_/Label_`, `rangeLowKnob_/Label_`, `rangeHighKnob_/Label_`, `rangeModeMenu_` | 219-227 | view pointers | slots |
| `pinFlagStrip_` | 229 | view pointer | slot |
| `speedCurves_` (`PerEditorViews`) | 245 | per-editor map | gone; its struct becomes a member of the set |
| `SpeedCurveViews::editors[8]`, `depthKnobs[8]`, `container`, `toggle`, `depthLabel`, `presetMenu` | 234-239 | view pointers | slots |
| `SpeedCurveViews::toggleListener`, `presetListener`, `depthListener` | 240-242 | control listeners | shared solution (`window.listen`) |
| `SpeedCurveViews::selectedLane` | 243 | per-window selection | selection; starts at 0 |
| `speedCurveData_[8]`, `hasSpeedCurveData_` | 248-249 | state mirror | controller |
| `pianoRollView_` | 255 | view pointer, never read | gone (or slot, if FR-024 is taken to the letter) |
| `markovEditor_` | 258 | view pointer | slot |
| `clipboard_` | 275 | common data (DS4) | controller |
| `presetManager_`, `updateChecker_` | 281, 284 | common | controller; both live until the destructor (C:116-123) |
| `updateBannerView_` | 285 | view pointer | shared solution |
| `activeEditor_` | 288 | "the" editor | gone |

There is no watcher (`IDependent`) in the controller. No mutable `static` was found in `UI/*.h` or in the controller; the
static data are `const` / `constexpr` (for example `UI/ring_data_bridge.h:138`, `UI/lane_tab_bar.h:175`).

Values that views hold per window already, and that need no move: `DetailStrip::selectedLane_`, `MarkovMatrixEditor::expanded_`,
the scroll position of the piano roll.

## 3. `didOpen` and `willClose`

| Line | Statement | Goes to |
|---|---|---|
| C:357 | `activeEditor_ = editor` | gone |
| C:361 | `constructArpLanes()` | `opened`, as `constructArpLanes(Window&)` |
| C:364-365 | start of the 33 ms timer | gone (shared solution) |
| C:368-376 | preset browser and save dialog | `opened`. `frameSize` (C:370) is not used by any line |
| C:379-380 | `checkForUpdate(false)` | `opened` |
| C:381-382 | `startPolling()` | gone (shared solution) |
| C:388 | timer = null | gone |
| C:391-394 | stop polling, null the banner | gone |
| C:397-405 | nine lanes = null | gone (slots) |
| C:406 | `ringDataBridge_.clearLanes()` | gone with the set, **plus one new statement in `closing`**, below |
| C:407-433, C:437 | all other pointers = null | gone (slots) |
| C:445-453 | unregister the three listeners | gone (`window.listen` releases them) |
| C:455-460 | remove eight curve editors and the bar from the frame | gone, below |
| C:461 | `speedCurves_.forget(editor)` | gone |
| C:463 | `activeEditor_ = nullptr` | gone |

- `created`, `firstOpen`, `lastClose`: nothing.
- `tick`: take the flags once (`takePendingViewDirtyFlags()`). `tickWindow`: VS:201-528 for one window with that value.
- `opened`: after `constructArpLanes(Window&)`, run the same window sync once with all flags set. Reason in part 5.8.

**Containers that must still be taken off the frame: none,** on two conditions:

1. The listeners are unregistered before they are freed. `CControl` keeps raw pointers to its sub-listeners. This order is in the shared solution (listeners are released before the set is deleted). It is also what comment C:438-444 protects.
2. `closing` calls `ringDisplay->getRenderer()->setDataSource(nullptr)`. Today the bridge is a member of the controller, which outlives every view. In the set it dies in `willClose`, while the ring lives until the frame closes, and `RingRenderer::dataSource_` is a raw pointer (`UI/ring_renderer.h:79`, :946) that is read on draw and mouse. The renderer checks for null at :115, :164, :190, :259, :465, :859 and :898. The other reads are in the ring and playhead drawing functions, which `draw` calls only behind the check at :259, and in the hover indicator behind :859. So a null source is safe.

All other views call back into the controller (`this`) or into the set. The closures into the set are part 4.

## 4. Callbacks that capture a view or window, and uses of "the" editor

| Place | Captures | Today | After |
|---|---|---|---|
| C:310-317 Presets, Save | `editor` | own window | stays |
| VV:749, :775 transform buttons | `this, lane, stepBaseParamId` | own lane; the closure lives in that lane | stays |
| VV:801 transform of the delay lane | `this, delayLane` | own lane | stays |
| ARP:152-153 copy and paste | `this, laneIdx` | **newest window** (GR-3) | `this, window.ref(), laneIdx` |
| VV:890-891 curve committed | `this, i` | common data, shown in all windows (C:491-503) | stays |
| VV:982-990 depth listener | `this, &curves` | own window | `window.listen`; `&curves` would dangle |
| VV:1028-1037 toggle listener | `this, &curves` | own window | same |
| VV:1041-1050 preset listener | `&curves` | own window | same |
| VV:1102-1120 ring edits | `this` | parameters only | stays |
| VV:1126-1170 contextual visibility, stored in the strip (:1173) | `this, renderer, &curves` | the curves are of the own window, but the knobs, labels and pin strip are the controller's pointers: **a lane picked in window 1 shows and hides the controls of the newest window** | `this, window.ref()` |
| VV:1174-1178 ring to strip | `this`, reads `detailStrip_` | **a click in the ring of window 1 selects the lane in the newest window** | `this, window.ref()` |
| VV:698-705 Markov, :642-650 pin strip, :226-261 lanes | `this` | parameters only | stays |

The two bold rows of the strip and the ring have no defect id. They are the action "lane" of T122 (FR-044) and are red by
`action_wrong_window` pressed in first, both by the tab and by the ring. They go into the changelog text of GR-3 or get an id at T020.

Uses of "the" editor (`activeEditor_`): C:357, C:463, VV:693-694, VV:870, VV:894, VV:906, VV:995, VS:466-467.
`verifyView` has an unnamed editor parameter (VV:64); it must be named and used for the slots.

## 5. The editor for the probe

**5.1 Template.** `editor` (UID:140, 1100 x 816). Path in tests: `GRADUS_RESOURCES_DIR` + `/editor.uidesc`.

**5.2 Switch containers.** One, UID:637-641: `template-names="EmptyContent,PianoRollContent"` (2 templates),
`template-switch-control="ArpSourceMode"` (tag 3741). `EmptyContent` (UID:655) is an empty container **by design**: it has no child.
`page_not_built` looks at the switch container's own child, which is there, so this is no finding as long as T081 does not look one level deeper.
`PianoRollContent` (UID:665) has five tagged controls and the `PianoRollView` (UID:732) in a `CScrollView`.

**5.3 Pages the plugin shows itself.** The nine lanes of the `DetailStrip` (`selectLane`, `UI/detail_strip.h`). They must be in the hook
list `pages`: the contextual knobs, ten labels, pin strip, and curve bar change their visibility only with the lane. The Speed Curve switch
of a lane is needed as well: depth knobs, depth label, preset menu and curve editors show only when that lane's curve is enabled (C:505-544).
So one of the two component states needs an enabled curve. The Markov editor needs arp mode 11 (VS:308-312).

**5.4 Custom view classes.** "missing" = shown, but no getter.

| Class | Getters | Missing (PC8) |
|---|---|---|
| `RingDisplay` (`UI/ring_display.h:16`) | `getRenderer()` :29 | |
| `RingRenderer` (`UI/ring_renderer.h:67`) | `geometry()` :81, `laneStepCount(i)` (`UI/ring_geometry.h:154`) | selected lane; data source (values, playheads, Euclid; the bridge has getters for them) |
| `DetailStrip` (`UI/detail_strip.h:22`) | `selectedLane()` :105, `getTabBar()` :107 | |
| `LaneTabBar` (`UI/lane_tab_bar.h:22`) | `selectedTab()` :43 | `tabActive_`; nothing calls `setTabActive` (:46), so it never changes |
| `PinFlagStrip` (`UI/pin_flag_strip.h:30`) | `getStepValue` :45, `getNumSteps` :62 | |
| `MarkovMatrixEditor` (`UI/markov_matrix_editor.h:38`) | `getCellValue` :135, `isExpanded()` :104; the preset menu is a child `COptionMenu` | |
| `SpeedCurveEditor` (`UI/speed_curve_editor.h:40`) | `curveData()` :65 | |
| **`PianoRollView`** (`UI/piano_roll_view.h:46`) | **none** | `steps_` :249, `activeLength_` :250, `playheadStep_` :251 |
| `MidiDelayLaneEditor` (`UI/midi_delay_lane_editor.h:96`) | `getStepValue` :165, `isCollapsed` :253, `getActiveLength` :302 | `playheadStep_` :774, speed |
| **`PlayheadOverlayView`** (`UI/midi_delay_lane_editor.h:40`) | **none** | `playheadStep_` :84. Its value is the one of the delay lane, so one getter on the lane is enough |
| shared `ArpLaneEditor` | `getLaneType`, `getActiveLength`, `getNormalizedStepValue`, `getScaleType`, `isCollapsed`; `getPlaybackStep` (`SH/step_pattern_editor.h:175`) | paste enabled, speed (in the private `header_`, `SH/arp_lane_editor.h:1413`) |
| shared `ArpModifierLane`, `ArpConditionLane` | `getStepFlags` / `getStepCondition`, `getNumSteps`, `getPlayheadStep` | the same two (`header_` :677, :732) |
| shared `ArpChordLane`, `ArpInversionLane` (`EnumPopupArpLane`) | `getStepValue` :107, `getNumSteps` :119, `getPlayheadStep` :120, `isCollapsed` :169 | the same two (`header_` :667) |
| shared `ArcKnob`, `ToggleButton`, `ActionButton`, `OutlineActionButton`, `UpdateBannerView`, `CheckForUpdatesButton`, `VersionLabel`, `ZoomOptionMenu`, preset browser, save dialog | for T082 | |

`ArpLaneHeader` has `isPasteEnabled()` (`SH/arp_lane_header.h:141`) and `getSpeedMultiplier()` (:154); only a way to the header is missing.

**5.5 `PianoRollView` cannot move in case 1.** It registers its dependents and reads its first values only in `attached()`
(`UI/piano_roll_view.h`, `attached` with `registerAllDependents` and `refreshAllFromController`). A headless frame never attaches the tree
(`T/unit/ui/editor_screenshot_test.cpp:102`), and plan 3.6 says that `attachTree` is never used for the comparisons of case 1. So the view
shows no step, no length and no playhead there: `not_described`, then `view_never_moved`. A live view may not be excluded (FR-043).
In a real host it is right today, as each view follows the parameters itself. Ways out, to be chosen at T020:
- (a) three one-line getters, and the Gradus hook attaches this one view by hand after its page is built (`view->attached(parent)`), in window and reference alike; or
- (b) `attachTree` for the page containers of case 1 in general, which touches the frozen rule of T081.

(a) is smaller. The dependents are taken off again by `removed()` (:200) or the destructor (:65-69), and the controller outlives both. T122 must check that a hand-attached view inside an unattached tree closes cleanly.

**5.6 The action "lane copy and paste".** Copy and Paste are entries of the right-click menu of the lane header
(`ArpLaneHeader::handleRightClick`, `SH/arp_lane_header.h:237`), and `COptionMenu::popup` does not open headless (plan 3.6). The callbacks are
private. `Controller::onLaneCopy(int)` and `onLanePaste(int)` are public (H:100-101), but name no window, so calling them does not show GR-3.
Needed for the red run and for `Gradus_ClipboardAcrossWindows`: a read-only access to the header in the four shared lane classes, and
a `...ForTest` on `ArpLaneHeader` that runs the copy or paste callback under the same condition as the menu (`pasteEnabled_`). RU-4 needs the same.
T102's file list names a view header "only where PC8 needs a getter", so T020 should add this seam to it.

- `effect` of copy: paste enabled in the header of every lane but the delay lane. `changesOtherWindow = true`, `hostEdits = 0`.
- `effect` of paste: the target lane's values. `changesOtherWindow = true` (parameters), `hostEdits` = length of the copy, plus 1 when the lengths differ (ARP:117-137).

**5.7 Processor data.** No DataExchange and no data message; `notify` (C:270-278) handles only the reply to a preset save. The data are ten
hidden read-only output parameters, value = step / 32: `kArpVelocityPlayheadId` 3294, `Gate` 3295, `Pitch` 3296, `Ratchet` 3297, `Modifier` 3298,
`Condition` 3299, `Chord` 3371, `Inversion` 3372, `MidiDelay` 3740, and `kArpSequencerNoteLanePlayheadId` 3811 (`plugin_ids.h`).
Delivery in a test: `controller.setParamNormalized(Gradus::kArpVelocityPlayheadId, 5.0 / 32.0)`, and so on, then the tick.
Shown by: the nine lanes, the delay overlay, the ring (eight lanes), the piano roll (3811 only).

**5.8 What a new window does not show.** The sync shows these from the parameters, but `constructArpLanes` does not. A late window differs from one that was open at the change:

| Value | Shown by the sync | At open | 
|---|---|---|
| dimming with Source = Sequencer (X-GR-1) | VS:466-522 | nothing |
| playheads of the nine lanes | VS:333-361 | lanes start at -1. When the transport stands still they stay so |
| playheads and Euclid of the ring | the bridge in the controller keeps them over a close: `clearLanes` clears lanes only (`UI/ring_data_bridge.h:65`) | a bridge per window starts at step 0 (:171). Euclid is read at VV:1091-1096 |
| lane speed at normalized 0 (0.25x) | VS:388-397 | skipped by `norm > 0.01` (VV:236), so the header shows 1.0x |
| length of the delay lane in the ring geometry | VS:421 (index 8) | the loop covers 0 to 7 (VV:1080) |

One call of the window sync with all flags in `opened` closes the whole table, without a line for each.
X-GR-1's test must drain the flags first (tick, or `takePendingViewDirtyFlags()`): flags that were set while no window was open stay
pending, and the first tick would dim the new window and hide the bug.

**5.9 Untagged views that FR-024 names** (`namedViews`): the ring, the detail strip, the pin strip (child of the strip), the piano roll, the Markov
editor and the curve bar with its toggle, depth label, preset menu and eight curve editors (children of the frame); ten labels:
`RatchetDecayLabel` UID:465, `RatchetSubSwingLabel` :478, `StrumTimeLabel` :488, `StrumDirectionLabel` :498, `TransposeLabel` :512, `PinNoteLabel` :521,
`RangeLoLabel` :530, `RangeHiLabel` :539, `VelCurveLabel` :556, `VelCurveTypeLabel` :564. The nine lanes have tag -1 as well.

**5.10 Controls that no event moves.**

- **The eight depth knobs, tags 3500-3507.** They are made in code with `new ArcKnob(rect, activeEditor_, tag)` (VV:995) and `addView` (:1009). VSTGUI binds a control to a parameter only in `VST3Editor::verifyView` and in `controlTagDidChange` (`vst3editor.cpp:744`, :1052), and neither runs here: `verifyView` is for views from the uidesc, and the constructor sets the tag without `setTag`. No view of the uidesc uses these tags (UID:109-116 only names them). So `getParameterChangeListener` finds nothing, and `valueChanged`, `controlBeginEdit` and `controlEndEdit` do nothing (:662-690, :703-722).
  - By this reading a turn of the knob does not change the parameter and is not told to the host; the message that its listener sends carries the old depth (C:483-484), although the comment there says the knob has written it.
  - The knob does not follow automation, a preset or the other window either. It reads its value once, at open (VV:1002-1003).
  - In the probe this is `differs` in a late window, whose knob has the new value while the reference keeps the old one.
  - Candidate of another class, **X-GR-2**: it needs a test and a red run first (FR-067). A likely repair is to construct the knob with tag -1 and call `setTag(id)`, which makes VSTGUI bind it.
- The delay lane's speed (`kArpMidiDelayLaneSpeedId` 3703): wired at open (VV:490), but not in the flags (VS:119 covers 3380-3387) nor in the sync (VS:378-387). A change by the host or in another window does not show in its header. Candidate **X-GR-3**. In the probe: `differs` in a late window once the header can be read.
- The delay lane has no Copy / Paste menu: it stores the callbacks (`UI/midi_delay_lane_editor.h:322-327`) and never gives them to its header. Not a window bug, and repairing it adds a function. Only noted; leave this lane out of the action "lane copy and paste".
- Fixed faces, allowed as exclusions: `VersionLabel`, the Presets and Save buttons, the Dice button, static text labels are VSTGUI classes without a tag.

**5.11 Tick seam: missing.** The whole timer body is `syncViewsFromParams()` (C:365), private (H:175). T102 adds one public line, for example
`void syncViewsForTest() { syncViewsFromParams(); }`. After T170 the same name calls the tick of the shared solution.

## 6. Tests that touch what moves

There is no `T/presentation/`.

| Name | Uses below `T/` |
|---|---|
| `constructArpLanes`, `getArpLane`, `onLaneCopy`, `onLanePaste`, `wireCopyPasteCallbacks` | no call. Comments only: `unit/ui/ring_edit_routing_test.cpp:7`, :9, :14, :186, :188, :194 |
| `activeEditor_`, `speedCurves_`, `updateBannerView_`, `viewSyncTimer_`, `syncViewsFromParams` | none |
| `createSharedEditorView` | comment only: `unit/ui/editor_lifecycle_test.cpp:65` |
| `takePendingViewDirtyFlags` | `unit/ui/ring_playhead_invalidation_test.cpp:60`, :66. The name and meaning must stay |
| `sendSpeedCurveTableForTest` | `preset_browser_load_test.cpp:406-407`, `speed_curve_message_test.cpp:146`. Stays |
| `onMarkovEditorEdit` | `unit/vst/gradus_vst_tests.cpp:619`, :642, :661. Stays |
| `replacePresetManagerForTest` | `unit/ui/editor_lifecycle_test.cpp`, `Gradus_PresetBrowserPerEditor`. Stays |

Cases that open editors and must stay green without an edit, all in `unit/ui/`: `editor_lifecycle_test.cpp` (lifecycle :51, shared views :69,
zoom :88, terminate with the editor open :118 and :178, `Gradus_SpeedCurveInEveryEditorWindow` :277, `Gradus_EditedSpeedCurveSurvivesReopening` :330,
`Gradus_PresetBrowserPerEditor` :358), `ring_edit_routing_test.cpp:147` and :209 (F12 reads the geometry right after open, without a tick), and
`editor_screenshot_test.cpp:97`, :148 (hidden). `Gradus_SpeedCurveInEveryEditorWindow` looks for the curve bar as a direct child of the frame, so the bar stays there.
Any two of the present fixtures can serve as component states: `T/fixtures/gradus_v2_preset_{default,heavy_lanes,midi_delay}.bin`; whether one has an enabled speed curve (5.3) was not checked.

## 7. For W27

Holds. `kAuditionVolumeId` = 4001; its `ArcKnob` is at UID:597, "102, 3", 28 x 28, inside the footer `CViewContainer` at UID:582
("0, 778", 1100 x 34), which is a direct child of the template `editor`. The knob is in no switch container (the only one is UID:637-641) and
no code hides it: tag 4001 is not in `verifyView`'s list (VV:134-210) nor in the list of the dimmed controls (`source_mode_disable_list.h`).
Neither the switch container nor the update banner (UID:644, y 0 to 60) covers it. It is visible when the editor opens.
