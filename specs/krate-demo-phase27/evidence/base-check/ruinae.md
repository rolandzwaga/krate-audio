# Base check: Ruinae (T018)

Read on phase base `81ecb13c3`. `git log 239cb3cb0..HEAD -- src tests` in `plugins/ruinae` is empty, so the lines of the plan can be compared directly. Nothing was built or run; every statement comes from reading.

**Result:** no CONTRADICTION. FR-022 and RU-1, RU-2, RU-3 and RU-5 hold. Six things the tasks must know:

1. **RU-4, "pattern preset":** plan 7.3 expects `action_wrong_window`. The code gives `action_no_effect` (part 1, D1). `EV/defects.json` needs the other kind.
2. **RU-2 has a use after free that no row names:** when the window that opened first closes first, `adsrExpandedOverlay_` dangles (part 1, D2). The red run may crash in that close order instead of reporting.
3. **The drawer animation has no seam.** `CVSTGUITimer::fire` is protected, and Linux has no run loop in a test (part 5.7).
4. **Paste must be enabled when a lane is built, not only in `opened`:** the lanes do not exist in `opened` unless Tab_Seq is shown (part 1, D3).
5. **More places than RU-4 names act on the newest window's grid:** route removal, tab bar, heatmap click, ring click (part 1, D4).
6. **Five display classes and all eight lanes need getters** before they can be described (part 5.4).

Short names: `C/` = `plugins/ruinae/src/controller/`, `T/` = `plugins/ruinae/tests/`, `UI/` = `plugins/shared/src/ui/`, `uidesc` = `plugins/ruinae/resources/editor.uidesc`.

---

## 1. Facts

### FR-022 and plan 7.3

| Claim | Result |
|---|---|
| `didOpen` :470, `willClose` :749 | holds (`C/controller.cpp`) |
| About 60 cached views, `controller.h:339-600` | holds as a range. Exact: 70 view members, 79 entries in the inventory (`C/controller.cpp:666-747`; rings count 7, harmonizer rows 4). 68 of the members go through `CachedViewRegistry`; `adsrExpandedOverlay_` and `updateBannerView_` do not |
| `CachedViewRegistry` nulls a pointer when its view is deleted | holds (`C/cached_view_registry.h:47`, :61, :69) |
| RU-1: a second window overwrites every pointer | holds. It happens in `verifyView`, thus before `didOpen` |
| RU-1: closing the second clears all and stops the timer (:749-765) | holds (`viewRegistry_.clear()` :752, timers :759-760). Closing the older window runs nothing, because all of `willClose` stands behind `activeEditor_ == editor` (:750) |
| RU-2: overlay only when none exists (:516); Expand in window 2 opens it in window 1 | holds. See D2 |
| RU-2: `expandedEnvType_`, `adsrExpandedEnv_` | holds (`controller.h:366`, :525). They are two copies of one value, both set in `openAdsrExpandedOverlay` (`controller.cpp:884`, :942). One per-window value is enough |
| RU-3: one drawer state and one animation; named members | holds (`controller.h:477-483`, :563-565; `C/controller_settings.cpp:13-78`) |
| RU-4: pattern buttons act on the window opened last | holds (`controller.cpp:839-852` use `stepPatternEditor_`) |
| RU-4: pattern menu acts on the window opened last | **not as written**, see D1. The defect itself holds |
| RU-4: copy and paste of a lane (`controller_arp.cpp:93-145`) | holds. `onLaneCopy` is :92-111, `onLanePaste` :113-153, both through `getArpLane` :52-60 |
| RU-5: every open sends `EditorState` 1; close of the newest sends 0 | holds (:488-499, :776-787) |
| RU-5: `processor.cpp:586` stops publishing skipped steps | holds (`if (callArpSkipped_ && editorOpen_...)`); the flag is set in `processor_messaging.cpp:120-129` |
| Clipboard cleared at :766 | holds |
| Voice routes by message reach the grid; the two gesture guards | names hold (`controller.h:344`, :346). The message path uses a third guard, `suppressVoiceRouteSync_` (:347, `controller.cpp:454`), which FR-022 and plan 4.4 do not name. See D4 |

### Plan 4.4, and what 4.1 says for this plugin

| Row | Result |
|---|---|
| Inventory used by `view_lifecycle_rig.h:188-203` | holds (:188, :195, :203) |
| `specs/krate-demo-phase19/spec.md:135` names the registry | holds; also :786 |
| Overlay :516, :880-947 | holds; `closeAdsrExpandedOverlay` ends at :950 |
| `ADSRExpandButton` gets the editor in its constructor | today it has the controller only (`C/controller_presets.cpp:125-140`), built at :262, :271, :280, where `editor` is at hand (:189) |
| Drawer struct `{ open, progress, animation }` | today there are **two** flags: `settingsDrawerOpen_` (set when the animation ends, `controller_settings.cpp:54`) and `settingsDrawerTargetOpen_` (set at the click, :14). A click during the animation reverses it (:16-18), and the overlay click tests `settingsDrawerOpen_` (`controller.cpp:807`). The struct needs both, or the behavior in mid-animation changes |
| Trails :563, `lastPolledSteps_`, `lastSkipCodes_` | holds |
| `valueChanged` :797, `verifyView` `controller_verify_view.cpp:44`, `bottom_bar_test.cpp:94` | holds. The editor argument of `verifyView` is unnamed today (:48) |
| Lanes `controller_arp.cpp:27-145` | holds as a range; the wiring goes on to :167 |
| Grid `controller_mod_matrix.cpp:49-215` | holds; wiring :49-142, sync :144-213, push :215-275 |
| `controller_adsr.cpp:25` `ADSRDisplay**` | holds |
| Tick: two public functions | holds (`controller.h:248`, :253); interval 33 ms (`controller.cpp:476`) |
| Eight controller files | holds. `cached_view_registry.h` is **not listed** in `plugins/ruinae/CMakeLists.txt` (sources :32-42), so removing it needs no CMake edit; only `editor_views.h` is added |
| 4.1 step 5, closures | the four preset buttons capture `[editor]` (`controller_presets.cpp:198`, :209, :220, :230) and call static functions that go through `frameOf(editor)` (:156-179). They are per window already. They live in the editor's own views, so they need no change |
| 4.1 step 7, seams without `...ForTest` are renamed | `pollProcessorDisplays` and `pollArpLanePlayheads` have no such ending; 4.4 keeps their names. 4.4 is the more special rule. They run over every window, so they do not need `newest()` |

### Differences and additions

**D1. The pattern menu in window 1 does nothing at all.** `valueChanged` compares `control == presetDropdown_` (`controller.cpp:821`). With two windows that is window 2's menu, so the menu of window 1 falls through, its tag matches no case, and neither window changes. Expected finding: `action_no_effect`, pressed in first. "Pattern invert" and "lane copy and paste" do give `action_wrong_window`.

**D2. Use after free of the envelope overlay.** `adsrExpandedOverlay_` belongs to the window that opened first. When that window closes first, `willClose` skips its body (:750), the frame deletes the overlay, and the pointer stays. The next tick (:594), `setParamNormalized` (`controller_view_sync.cpp:485`), `syncAllViews` (:810) or Expand (:881) reads freed memory. The window that stays never gets an overlay, because the pointer is not null at :516. A slot per window repairs both. Consequence for T136: the close order "first closes" can crash the red run.

**D3. Paste at build.** Plan 4.4: "`opened` enables it when the clipboard is full". The lanes are built with Tab_Seq (`uidesc:3647`), often after `opened`. What works for them today is `wireCopyPasteCallbacks` at build (`controller_verify_view.cpp:560`, `controller_arp.cpp:165`). That line must stay; with it, `opened` has nothing left to enable.

**D4. Other places that act on the newest window's grid,** beyond RU-4:

| Place | Today with two windows |
|---|---|
| Route removed, tab 0 (`controller_mod_matrix.cpp:120` -> `pushAllGlobalRouteParams` :215-223) | window 1 removes a route, the parameters are pushed from window 2's grid, which was not shifted. The removal is lost |
| Route removed, tab 1 (:122-130) | sends window 2's voice routes to the processor |
| Tab bar (`controller_verify_view.cpp:612-616`) | switches window 2's grid |
| Heatmap cell click (:600-603), ring click (`controller_mod_matrix.cpp:308-311`), both through `selectModulationRoute` (:326-331) | select in window 2's grid |
| `suppressModMatrixSync_` (`controller_view_sync.cpp:506`, :793) | while window 1 edits, window 2's grid is not written either, and nothing repeats it at the end |
| `suppressVoiceRouteSync_` (`controller.cpp:454`) | the same for voice routes; `cachedVoiceRoutes_` is still updated by the echo (:453) |

FR-022's general rule ("act on their own window") covers them. T211 should list them by name, and the hooks of T126 can add "grid tab" and "route removed" as actions.

**D5. A gesture that is open when its window closes is never ended.** `VST3Editor::close` calls `willClose` first (`vst3editor.cpp:1378`) and then `removeAll`, which clears the mouse-down view without a cancel event (`cviewcontainer.cpp:557-578`). `ModMatrixGrid` ends its gesture only in `onMouseUp` and `onMouseCancel` (`UI/mod_matrix_grid.h:608-684`). So the host gets no `endEdit`, and `openGridGestureId_` keeps its value; `willClose` does not reset it. The one `endEdit` of `Ruinae_GridDragIsOneGesture` must therefore come from `closing`, for the window that holds the gesture.

**D6. Statics** (FR-046): none that can change in `C/`. Outside it, two tables of constant text are written without the second `const`, so a check for mutable statics may name them: `plugins/ruinae/src/parameters/filter_params.h:325` (`vowels`) and `env_params.h:232` (`kCpSuffix`). `kSkipTitles` (`controller.cpp:230`) and `kArpButtonColors` (`controller_presets.cpp:146`) are constants. The pickers' `sOpenInstance_` are where FR-031 says (`UI/oscillator_type_selector.h:1037`, `UI/lfo_shape_selector.h:944`).

### Candidates of another class (FR-067), not confirmed by a run

| Candidate | Evidence |
|---|---|
| Harmonizer rows are not dimmed when Tab_Fx is built with fewer than 4 voices | `verifyView` only caches them (`controller_verify_view.cpp:713-720`); the alpha is set only by a change (`controller_view_sync.cpp:412-421`) or a state load (:719-729). The default is 4 voices, so it shows only with a saved or set value |
| The lanes do not show the Euclidean overlay when Tab_Seq is built with Euclidean on | `setEuclideanOverlay` is called only at `controller_view_sync.cpp:247` and :657, never in `verifyView` |

---

## 2. Members

Kinds by S1. Lines are `C/controller.h`. "Slot" = `ViewSlot` in the window's set.

| Member | Line | Kind | Place after the phase |
|---|---|---|---|
| `activeEditor_` | 339 | the newest window | gone; `windows_` |
| `stepPatternEditor_`, `presetDropdown_` | 340, 341 | view | slot, `arp` |
| `xyMorphPad_` | 342 | view | slot, `synth` |
| `modMatrixGrid_` | 343 | view | slot, `mod` |
| `suppressModMatrixSync_` | 344 | guard | controller: the source window, null when none |
| `openGridGestureId_` | 346 | guard | the gesture of that window; ended in `closing` (D5) |
| `suppressVoiceRouteSync_` | 347 | guard | as `suppressModMatrixSync_` |
| `cachedVoiceRoutes_` | 353 | state mirror | controller |
| `ringIndicators_[7]` | 357 | view | slots, `synth`. The uidesc has only indices 0 and 1 (:1037, :1046) |
| `ampEnvDisplay_`, `filterEnvDisplay_`, `modEnvDisplay_` | 359-361 | view | slots, `synth` |
| `adsrExpandedOverlay_` | 364 | overlay, raw pointer outside the registry | slot, `overlay` |
| `expandedEnvType_`, `adsrExpandedEnv_` | 366, 525 | session state | selection, one value |
| `euclideanControlsGroup_`, `euclideanDotDisplay_` | 369, 372 | view | slots, `arp` |
| `lfo1RateGroup_`, `lfo2RateGroup_`, `lfo1NoteValueGroup_`, `lfo2NoteValueGroup_` | 375-379 | view | slots, `mod` |
| `lfo1WaveformDisplay_`, `lfo2WaveformDisplay_`, `chaosModDisplay_`, `runglerDisplay_`, `sampleHoldDisplay_`, `randomModDisplay_` | 382-395 | view | slots, `mod` |
| `sidechainActive_` | 398 | processor data | controller |
| `sidechainIndicatorEnvFollower_`, `...PitchFollower_`, `...Transient_` | 401-403 | view | slots, `mod` |
| `chaosRateGroup_`, `chaosNoteValueGroup_`, `shRateGroup_`, `shNoteValueGroup_`, `randomRateGroup_`, `randomNoteValueGroup_` | 406-415 | view | slots, `mod` |
| `delayTimeGroup_`, `delayNoteValueGroup_`, `phaserRateGroup_`, `phaserNoteValueGroup_` | 418-423 | view | slots, `fx` |
| `noModulationGroup_`, `phaserControlsGroup_`, `flangerControlsGroup_`, `chorusControlsGroup_` | 426-429 | view | slots, `fx` |
| `flangerRateGroup_`, `flangerNoteValueGroup_`, `chorusRateGroup_`, `chorusNoteValueGroup_` | 432-437 | view | slots, `fx` |
| `tranceGateRateGroup_`, `tranceGateNoteValueGroup_`, `arpRateGroup_`, `arpNoteValueGroup_` | 440-445 | view | slots, `arp` |
| `arpLaneContainer_` and the eight lanes | 448-456 | view | slots, `arp` |
| `polyGroup_`, `monoGroup_` | 459-460 | view | slots, `synth` |
| `harmonizerVoiceRows_[4]` | 463 | view | slots, `fx` |
| `oscAPWKnob_`, `oscBPWKnob_`, `spectralCurveDropdown_`, `spectralBitsGroup_` | 468-474 | view | slots, `synth` |
| `settingsDrawer_`, `settingsOverlay_`, `gearButton_` | 477-479 | view | slots, `overlay` |
| `settingsAnimTimer_` | 480 | view-moving timer | set, `DrawerState` |
| `settingsDrawerOpen_`, `settingsDrawerProgress_`, `settingsDrawerTargetOpen_` | 481-483 | session state | set, `DrawerState` (both flags, see part 1) |
| `bulkParamLoad_` | 488 | guard over a load | controller |
| `FrameInvalidationGuard` | 496-510 | guard over "the" frame | gone; `windows_.hideFrames()` |
| `playbackPollTimer_`, `trailTimer_` | 517, 559 | tick; the second is only another pointer to the first (`controller.cpp:478`) | shared solution; `trailTimer_` gone |
| `morphPadFollowsProcessor_` | 522 | processor data; set at `controller_view_sync.cpp:67`, never reset | controller |
| `clipboard_` | 556 | clipboard | controller, cleared in `lastClose` |
| `laneTrailStates_`, `lastPolledSteps_` | 563-564 | what a window's lanes show | set |
| `lastSkipCodes_` | 565 | per window in FR-022; "events taken once in `tick`" in plan 4.4 | set, start value in `opened`. Reading a code consumes nothing (it is a parameter), so both texts can be met |
| `wasTransportPlaying_` | 566 | processor data (edge) | controller. The edge is taken once in `tick`; the clearing it causes runs in every window |
| `arpEuclideanGroup_` | 573 | view | slot, `arp` |
| `diceButton_` | 576 | view; only written (`controller_verify_view.cpp:918`) and listed in the inventory | slot, `arp`, kept for the inventory name only |
| `arpRootNoteGroup_`, `arpQuantizeInputGroup_` | 583, 586 | view | slots, `arp` |
| `presetManager_`, `updateChecker_` | 596, 599 | service | controller |
| `updateBannerView_` | 600 | view, raw pointer outside the registry | shared solution, `windows_.banner(editor)` |
| `viewRegistry_` | 604 | view follower | gone |

**Listeners.** The controller itself is the listener (`IControlListener`), registered in `C/controller_verify_view.cpp`: tags 10006 to 10009 (:54-56), pattern menu (:70), gear 10020 (:910), overlay 10021 (:915), dice 3291 (:919). None is ever unregistered. After: `window.listen`. **Watchers** (`IDependent`): none of its own.

---

## 3. `didOpen` and `willClose`

`C/controller.cpp`.

| Line | Statement | Goes to |
|---|---|---|
| 471 | `activeEditor_ = editor` | gone; shared solution |
| 474-479 | poll timer, 33 ms; `trailTimer_` | shared solution, tick from first open |
| 482-483 | clear trails, `lastPolledSteps_` | gone; a new set starts so. Today a second open also wipes the trails of window 1 |
| 485-486 | read the present skip codes | `opened` |
| 488-499 | `EditorState` 1 | `firstOpen` |
| 501-511 | two preset browsers (synth, arp), save dialog | `opened`, order kept: the indices `kSynthBrowser` and `kArpBrowser` depend on it (`controller_presets.cpp:143-144`) |
| 513-532, 537 | overlay, its display's three edit callbacks, `addView` | `opened`, without `!adsrExpandedOverlay_`; into the slot |
| 534-535 | close callback calls `closeAdsrExpandedOverlay` | gone: `close()` hides the view before it calls back (`UI/adsr_expanded_overlay.h:45`), so the test at `controller.cpp:948` is always false |
| 542-544 | `checkForUpdate(false)` | `opened` (plan 4.1 step 4) |
| 545-547 | banner `startPolling` | shared solution |

| Line | Statement | Goes to |
|---|---|---|
| 750 | `if (activeEditor_ == editor)` | gone: every close acts on its own window |
| 752 | `viewRegistry_.clear()` | shared solution forgets the set |
| 754-757 | drawer timer and state | gone with the set. The timer must stop before the views die; the set goes in `willClose`, before `removeAll` |
| 759-760 | poll timer | shared solution, last close |
| 762-763 | trails, last steps | gone with the set |
| 764 | `wasTransportPlaying_ = false` | `lastClose` |
| 766 | `clipboard_.clear()` | `lastClose` |
| 768 | overlay pointer | gone with the slot |
| 771-774 | banner `stopPolling` | shared solution |
| 776-787 | `EditorState` 0 | `lastClose` |
| 789 | `activeEditor_ = nullptr` | gone |
| new | end the open grid gesture (D5) | `closing` |

`didOpen` creates nothing for `created`. **Tick body** (`pollProcessorDisplays` :550-613, `pollArpLanePlayheads` :615-664):

| Line | Part | Hook |
|---|---|---|
| 553-554, 570 | read transport, voice active | `tick` |
| 557-561 | step editor | `tickWindow` |
| 564-567 | morph pad, not while **this** pad is dragged | `tickWindow` |
| 591-595 | three envelope displays, open overlay with the envelope of the window | `tickWindow` |
| 598-610 | transport stops | edge in `tick`; clearing in every window, before the playhead part of the same tick |
| 641-650 | playheads and trails | `tickWindow` |
| 654-663 | skip codes | one read in `tick`, given to every window |

`terminate()` (:306-316): lines 307 to 310 become `windows_.terminate()`, first statement. Two present cases need the views to survive it with the editor open: `T/unit/controller/view_switch_lifecycle_test.cpp:229` clicks lane buttons and removes a voice route after `terminate`, and `editor_lifecycle_test.cpp:114`, :340. A `WindowRef` that answers null then is enough.

---

## 4. Callbacks and places that use "the" editor

### Closures that capture a view (plan 4.1's rule)

| Place (`C/controller_verify_view.cpp`) | Captures | Needs |
|---|---|---|
| :448-464 bar lanes, transform | `[this, lane, stepBaseParamId]` | `ref` and the lane's slot, or no change: the lane outlives its own callback. It never reaches another window |
| :473-491 modifier, :495-513 condition, :517-535 chord, :539-557 inversion | `[this, lane = ...]` | the same |

No closure captures a frame or a `Window`. The preset buttons capture `[editor]` (part 1).

### Closures that capture only `this` and then use a member view, so the newest window

| Place | Uses |
|---|---|
| `controller_arp.cpp:155-167` copy, paste | `getArpLane(i)` |
| `controller_verify_view.cpp:601` heatmap, :612 tab bar | `modMatrixGrid_` |
| `controller_mod_matrix.cpp:308` ring select | `modMatrixGrid_` |
| `controller_mod_matrix.cpp:58`, :69, :79, :90, :113 the five grid callbacks | the guards; :120 and :129 the grid |
| `controller_settings.cpp:20` drawer timer | `settingsDrawer_`, `settingsOverlay_`, `gearButton_`, drawer state |
| `controller.cpp:535` overlay close | `adsrExpandedOverlay_`; goes away |
| `controller.cpp:476` poll timer | everything; becomes the tick |

Closures that capture `this` and only edit a parameter need no window: `controller_verify_view.cpp:82-90`, :141-153, :243-253, :292-302, :363-373, :409-419; `controller_adsr.cpp:62-77`; `controller.cpp:523-531`.
`xyPad->setController(this)` (:567) and `indicator->setController(this)` (`controller_mod_matrix.cpp:305`) hand over the controller, not a view.

### Places that use "the" editor

| Place | Use | After |
|---|---|---|
| `controller.cpp:360` | `FrameInvalidationGuard(activeEditor_)` | `hideFrames()` |
| `controller_view_sync.cpp:830-832` | `activeEditor_->getFrame()->invalid()` | every window |
| `controller.cpp:471`, :750, :789 | bookkeeping | gone |
| `controller.cpp:545`, :771; `controller_presets.cpp:246` | `updateBannerView_` | `windows_.banner(editor)` |
| `controller.cpp:797-856` | `valueChanged` | the window of the control |
| `controller.cpp:880-950` | overlay functions | `Window&` |
| `controller.cpp:453-456`; `controller_presets.cpp:349` | voice routes into the grid | every window; the source window is left out in the first |
| `controller_view_sync.cpp:54-523`, :532-833 | parameters, state | every window |

`handleArpSkipEvent` (`controller_arp.cpp:27-50`) takes the window. `RuinaeEditor::onMouseEvent` (`controller.cpp:112-130`) works on the frame it is given; no change.

---

## 5. The editor for the probe

### 5.1 Template and switch containers

Template **`editor`**, 1400 x 800 (`uidesc:4307`); `createView` gives a `RuinaeEditor` with it (`controller.cpp:379-386`).

| uidesc line | Control, tag | Templates | Inside |
|---|---|---|---|
| 4364 | MainTab, 10023 | 4: Tab_Sound, Tab_Mod, Tab_Fx, Tab_Seq; fade 120 ms | `editor` |
| 3839 | OscAType, 100 | 10 | Tab_Sound |
| 3934 | OscBType, 200 | 10 | Tab_Sound |
| 3970 | FilterViewMode, 10016 | 2 | Tab_Sound |
| 1070 | FilterType, 400 | 13 | Filter_TypeSpecific |
| 4005 | DistortionViewMode, 10017 | 2 | Tab_Sound |
| 1358 | DistortionType, 500 | 7 (Dist_Clean, 6 x Dist_General_Active) | Distortion_General |
| 1384 | DistortionType, 500 | 7 | Distortion_TypeSpecific |
| 2492 | ModSourceViewMode, 10019 | 10 | Tab_Mod |
| 2957 | DelayType, 1600 | 5 | Tab_Fx |

Ten containers, 70 pages. Every control is a registered parameter, so both windows follow (DS5). Two containers share the tag 500 and never stand in the tree together.

**Pages the plugin shows itself** (visibility, no container): modulation type None / Phaser / Flanger / Chorus (`uidesc:2584`, 2593, 2695, 2779), Poly / Mono (:4045, :4057), the rate and note-value pairs, the two Euclidean groups (:3454, :3667), the settings overlay and drawer (:4377, :4392), the envelope overlay. All but the last two items follow parameters.

### 5.2 Includes the hooks file needs

View classes that only `entry.cpp` registers (:19-33) do not exist in a test program unless a test file includes them: `action_button.h`, `arc_knob.h`, `bipolar_slider.h`, `fieldset_container.h`, `oscillator_type_selector.h`, `lfo_shape_selector.h`, `toggle_button.h`, `icon_segment_button.h`. Without the segment button and the selector, MainTab, FilterViewMode, DistortionViewMode, OscAType and OscBType have no control (`T/unit/controller/view_lifecycle_rig.h:40-44`). Today other files of the same program bring them (`editor_screenshot_test.cpp:21-30`). The hooks file should include all eight, so that it does not depend on them.

### 5.3 Custom view classes that are described

| Class | Getters |
|---|---|
| `ArcKnob` | value; `getModulationRange` :81 |
| `ToggleButton` | value |
| `IconSegmentButton` | `getSelectedSegment` :171 |
| `ActionButton` | value; `getIconStyle` :92 (never changes) |
| `FieldsetContainer` | `getTitle` :74 (never changes) |
| `OscillatorTypeSelector` | `getCurrentIndex` :429, `isPopupOpen` :439 |
| `LfoShapeSelector` | `getCurrentIndex` :371, `isPopupOpen` :381 |
| `ADSRDisplay` | :436-444, `isPlaybackDotVisible` :374, `getPlaybackDotPosition` :381, `getBezierHandlePixelPos` :889 |
| `ADSRExpandedOverlayView` | `isOpen` :46, `getDisplay` :48; the title is a child `CTextLabel` |
| `XYMorphPad` | `getMorphX` :126, `getMorphY` :129, modulation ranges :139, :142 |
| `ModRingIndicator` | `getBaseValue` :96, `getArcs` :108, `getDestinationIndex` :117 |
| `ModMatrixGrid` | `getActiveTab` :130, `getGlobalRoute` :152, `getVoiceRoute` :158, `getSelectedSlot` :254, `isExpanded` :275, `getScrollOffset` :292 |
| `ModHeatmap` | `cellAt` :94, `getMode` :106 |
| `CategoryTabBar` | `getSelectedTab` :26 |
| `EuclideanDotDisplay` | `getHits` :61, `getSteps` :70, `getRotation` :76 |
| `ArpLaneContainer` | `getLaneCount` :93, `getLane` :95, `getScrollOffset` :149 |
| `OutlineButton`, `OutlineActionButton` | `title` (`UI/outline_button.h:131`, :162); `ADSRExpandButton` inherits it |

`FixedOptionMenu` is a `COptionMenu`; its value is its description.

### 5.4 Classes without enough getters (PC8)

| Class | Missing | Members |
|---|---|---|
| `LfoWaveformDisplay` | everything | `UI/lfo_waveform_display.h:407-419`; not `playbackPhase_`, which animates |
| `RunglerDisplay` | everything | `UI/rungler_display.h:417-422` |
| `SampleHoldDisplay` | everything | `UI/sample_hold_display.h:161-162` |
| `RandomModDisplay` | everything | `UI/random_mod_display.h:137-138` |
| `ChaosModDisplay` | model, depth; has `getSpeed` :90 | `UI/chaos_mod_display.h:282`, :284 |
| `StepPatternEditor` | playing, Euclidean on / hits / rotation; has :124, :150, :175, :200, :272 | `isPlaying_` :1127, `euclideanEnabled_` :1137 |
| all eight lanes | **trail steps, skipped steps, paste enabled.** `ArpLaneHeader::isPasteEnabled` exists (`UI/arp_lane_header.h:141`), but no lane gives out its header. The rest is there: values, length, playhead, collapse, Euclidean (`ArpLaneEditor` :358-361), scale (:372), disabled (`EnumPopupArpLane` :270) | RU-3 (trails) and "copy enables paste in every window" cannot be seen without them |
| `UpdateBannerView`, `CheckForUpdatesButton`, `VersionLabel` | their text | `UI/update_banner_view.h:33`, :278, :406 |

The five displays do not animate in the probe: `AnimatedModDisplay` starts its timer in `attached` (`UI/animated_mod_display.h:71`), and the frame of case 1 is not attached.

`ADSRExpandButton` and `FixedOptionMenu` lie in an anonymous namespace (`controller_presets.cpp:64-148`). MSVC and GCC / Clang spell that differently in `typeid`, so a path with these classes is not the same text on all systems. The probe must unify the spelling, or no exclusion may name them.

### 5.5 Ways processor data arrives

**Output parameters:** `controller.setParamNormalized(id, v)`, then `controller.pollProcessorDisplays()`. IDs in `plugins/ruinae/src/plugin_ids.h`.

| Data | IDs | Value |
|---|---|---|
| Sidechain active | 3500 | 0 / 1; shown at once, no tick |
| Trance gate step | 3530 | (step + 1) / 32; 0 = none |
| Transport | 3531 | 0 / 1 |
| Envelope output, stage | 3532 to 3537 | output; stage / 4 |
| Voice active | 3538 | 0 / 1 |
| Morph pad | 3539, 3540 | position; from then on the pad ignores the mixer parameters |
| Playheads | 3294 to 3299, 3371, 3372 | step / 32; 1.0 = none |
| Skipped step per lane | 3520 to 3527 | (step + 1 + 33 * (seq & 3)) / 132; the code must differ from the last one |

**One message:** `VoiceModRouteState`, attribute `routeData`, 16 routes of 14 bytes, through `Controller::notify` (`controller.cpp:419-464`). No tick needed.

**State:** `setComponentState` (:322). A test that needs an answer to `VoiceModRouteUpdate` must connect a peer or a real processor (as `editor_lifecycle_test.cpp:196` does).

### 5.6 Untagged views that an FR names; controls that no event moves

Untagged: the pattern menu (`custom-id` `preset-dropdown`, `uidesc:3360`), Expand buttons (:4177, :4228, :4271), Presets and Save (:4337, :4340, :3589, :3590), the grid (:2515), the step editor (:3474), the lane container (:3647), the drawer (:4392), the banner (:4477).

| View | Why no FR-041 event moves it | Proposal |
|---|---|---|
| Buttons 10006 to 10009 (`uidesc:3366`, 3374, 3370, 3456) | no registered parameter, fixed face | exclusion |
| Dice 3291 (:3727) | resets its parameter at once (`controller.cpp:814-818`) | exclusion if the parameter event does not move it |
| Gear 10020 (:4347), overlay 10021 (:4376), drawer | session state | the hook opens the drawer in the reference run |
| Envelope overlay, step menu, grid tab, tab bar, selected route | session state | hook events |
| Presets, Save, Expand, `FieldsetContainer`, `VersionLabel` | nothing live | exclusion |
| `CheckForUpdatesButton`, `UpdateBanner` | need a check result | exclusion, or a checker with a result |
| `ZoomSegments` (:4343) | zoom, no parameter | hook event or exclusion |

### 5.7 Seams

`pollProcessorDisplays()` is the whole timer body and calls `pollArpLanePlayheads()` (:612). **No tick seam is missing.**

**The drawer animation has none.** The drawer's rectangle, the gear's final value and `settingsDrawerOpen_` change only in the timer's closure (`controller_settings.cpp:20-68`). `CVSTGUITimer::fire` is protected (`cvstguitimer.h:41-45`). On Windows a test can pump messages (as `editor_lifecycle_test.cpp:268`); in a Linux test there is no run loop. What changes at once is the visibility of the overlay (:70-77), and that is enough for RU-3 to be red: gear in window 1 shows the overlay in window 2. For the green run of an open drawer, T210 should put one animation step into a function that a `...ForTest` seam calls. Without it the overlay click cannot close the drawer in a headless test either, because `settingsDrawerOpen_` never becomes true.

---

## 6. Tests that touch what moves

`T/presentation/` does not exist. No test names `CachedViewRegistry`, `openAdsrExpandedOverlay`, `closeAdsrExpandedOverlay`, `activeEditor_`, `FrameInvalidationGuard`, `didOpen` or `willClose` as code.

| Name | Uses below `T/` | What must stay true |
|---|---|---|
| `cachedViewPointerInventoryForTest` | `unit/controller/view_lifecycle_rig.h:188`, :195, :203 | all names stay listed, with null when no window is open: `pointer()` requires a known name (:210), and `mod_source_view_teardown_test.cpp:69` expects no non-null entry after close |
| names read through it | `arp_controller_test.cpp:419`, 420, 445; `editor_lifecycle_test.cpp:202-204`, 210, 278; `mod_source_view_teardown_test.cpp:38-47`, 96; `view_switch_lifecycle_test.cpp:89-107`, 113, 126-131, 138-140, 156-159, 209-213, 264; `integration/controller_state_test.cpp:670`, 695, 719 | the member names with the trailing `_`, not the paths of nested structs |
| `pollProcessorDisplays` | `editor_lifecycle_test.cpp:257`, 269, 281, 284 | public, same name |
| `pollArpLanePlayheads` | `arp_controller_test.cpp:426`, 433 | public, same name; works alone |
| `valueChanged(CControl*)` | `bottom_bar_test.cpp:94` | public; the button has **no parent and no window**, so `windowOf` gives null and the dice reset must still run |
| `cachedVoiceRouteForTest` | `preset_browser_test.cpp:499`, 503; `state_migration_test.cpp:958-961`; `state_one_reader_test.cpp:61` | unchanged; no window |
| `replacePresetManagerForTest`, static `openPresetBrowser`, `openArpPresetBrowser` | `editor_lifecycle_test.cpp:349`, 361-362, 375; `preset_state_paths_test.cpp:29` | unchanged |
| message `EditorState` | `unit/vst/skip_event_test.cpp:243` | sent by the test itself; same bytes |

The rig opens a plain `VSTGUI::VST3Editor`, not `RuinaeEditor` (`view_lifecycle_rig.h:122`). No name has to be changed in a test, so `test-edits.md` needs no entry for Ruinae.

---

## 7. For W27, and attaching the tree

**Parameter 0, Output knob: holds.** `MasterGain` is tag 0 (`uidesc:112`), the knob is at :4098-4099 in the `MASTER` fieldset (:4015), in Tab_Sound (:3775). No container around it is hidden; MonoGroup, which is hidden, is a neighbour (:4057). The only switch container around it is MainTab (:4364), whose first template is Tab_Sound, and Main Tab starts at index 0.

**Attaching the tree by hand: nothing found that stops it on any of the three systems** (read, not run).

- Five classes in use override `attached`: `ActionButton` :98, `ToggleButton` :190, `IconSegmentButton` :232 only turn on tooltips, which makes an object without a platform frame (`cframe.cpp:308-319`); `AnimatedModDisplay` :71 starts a timer; `FixedOptionMenu` registers a listener (`controller_presets.cpp:74`).
- Without a run loop, a timer on Linux returns false behind a `vstgui_assert` (`x11timer.cpp`, `start`). `didOpen` already makes such a timer in every present headless case (`controller.cpp:475`), so the attached tree adds no new kind of risk.
- `UIViewSwitchContainer::attached` rebuilds its page and links the control itself (`uiviewswitchcontainer.cpp:166-173`, :243-259). Nested containers follow, because a page is attached when it is added.
- Ruinae's tree is attached by hand already in `T/unit/controller/editor_screenshot_test.cpp` (`root->attached(cframe)`), a hidden case that only runs on demand. The first run on Linux and macOS will be SC-018.

So the wiring of `view_lifecycle_rig.h` can stay where it is, as plan section "SC-018" assumes. The five animated displays run in an attached tree; `attachTree` is not used for the comparisons of case 1, so this does no harm.
