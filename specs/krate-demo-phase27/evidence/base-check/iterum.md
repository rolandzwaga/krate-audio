# Base check: Iterum (T013)

Read at `81ecb13c3`. `git diff --stat 239cb3cb0 HEAD -- plugins/iterum` is empty: the plugin is as it was when the plan was read, so line numbers compare one to one.
Read only; nothing was built or run. What a test would show is said as "by reading".

Short names: `ctl.h`, `ctl.cpp` = `plugins/iterum/src/controller/controller.{h,cpp}`; `vis.h` = `visibility_controller.h`, `bridge.h` = `tap_editor_param_bridge.h`, `cv.h`, `cv.cpp` = `custom_views.{h,cpp}`, `sync.h`, `sync.cpp` = `delay_time_sync_controller.{h,cpp}`, all in the same folder;
`tap.h`, `tap.cpp` = `plugins/iterum/src/ui/tap_pattern_editor.{h,cpp}`; `uidesc` = `plugins/iterum/resources/editor.uidesc`; `T/` = `plugins/iterum/tests/unit/`; `vst3editor.cpp`, `uiviewswitchcontainer.cpp` = the files of VSTGUI below `extern/vst3sdk`.

**Result: no CONTRADICTION.** Seven differences for T020, none against the FR: D1 to D7 at the end of part 1.

## 1. Facts

| Source | Claim | Now |
|---|---|---|
| FR-020 | `didOpen` :849, `willClose` :1048 | holds |
| FR-020 | Eight visibility watchers and the tap editor bridge, `controller.h:193-240` | holds: `ctl.h:197`, `:200`, `:207`, `:209`, `:234`, `:235`, `:236`, `:237`, and the bridge `:211` |
| IT-1 | Any close deactivates and drops all of them, :1057-1088 | holds: `ctl.cpp:1057-1068` deactivates, `:1075-1084` drops; the editor is ignored (`:1050`). `:1071` also nulls `activeEditor_`, so the staying window has no look-up either |
| IT-2 | The watchers look at `&activeEditor_`, :888-948 | holds: `ctl.cpp:889`, `:898`, `:907`, `:915`, `:931`, `:937`, `:943`, `:949`; read at `vis.h:96`, `:135`, `:245`, `:276` |
| IT-2 | The tap editor and `syncAllViews` reach one window only | holds: `ctl.cpp:1194`, `:1300`, both through `tapEditor()` |
| IT-3 | `tapEditor()` (:1178) searches `activeEditor_`; Reset (:1167) | holds. After any close `activeEditor_` is null, `tapEditor()` returns null (`:1179-1181`) and Reset does nothing |
| IT-4 | The leak of FR-006 | holds for the **eight** visibility watchers: `new` is assigned to an `IPtr` (`ctl.cpp:888`, `:897`, `:906`, `:914`, `:930`, `:936`, `:942`, `:948`), whose `operator=(I*)` adds a reference (`smartpointer.h:159-168`). The bridge does **not** leak: `Steinberg::owned` (`ctl.cpp:970`) |
| Plan 4.2 | Eight members, `controller.cpp:888-949` | holds |
| Plan 4.2 | `tapEditorBridge_` :970; `tapEditor()` :1178; reveal of taps :673; Copy and Reset `custom_views.cpp:13`, :24 | holds |
| Plan 4.2 | `FrameInvalidationGuard` `controller.h:268`, `controller.cpp:287`; `syncAllViews` :1298 | holds |
| Plan 4.2 | "same tags, thresholds and **enabling** as now" | the tags and thresholds are in part 3. There is **no enabling**: the rules call `setVisible` and `invalid` only (`vis.h:116-121`, `:262-265`). See D3 |
| Plan 4.2 | `resetPatternToDefault()` used by `tap_editor_screenshot_test.cpp:229` | holds, the only use in a test |
| Plan 4.2 | No test builds a class of `visibility_controller.h` or `tap_editor_param_bridge.h` | holds. `T/vst/editor_lifecycle_test.cpp` and `T/controller/visibility_controller_{null_safety,multi_control}_test.cpp` have mocks; no test includes either header |
| Plan 4.2 | Push counts, `tap_editor_controller_test.cpp:515-519` | holds: around one `setComponentState`, id pushes +0 and full pushes +1 |
| Plan 4.2 | "`opened` pushes the full state once, **as today**" | **not where it happens today.** See D1 |
| Plan 3.2 | `CompoundVisibilityController` `visibility_controller.h:326`, `deferUpdate()` :56 | holds. Iterum builds no `CompoundVisibilityController`; its one other mention is the cast at `vis.h:450` |
| Plan 4.11 X-IT-1 | A page that is built again shows its hidden state only after the next change | **not so by reading.** See D2 |
| Plan 7.3 IT-1 | `differs`; first closes; after-close; second; `visible` or `mouse enabled` | holds for `visible`; `mouse enabled` never changes (D3) |
| Plan 7.3 IT-2 | `differs`; both open; first; the same views | holds by reading |
| Plan 7.3 IT-3 | `action_wrong_window`; "reset pattern"; pressed in first | holds by reading; how the action must be written: D5 |
| Plan 7.3 IT-4 | `Iterum_ClosedWindowsLeaveNoWatcher` | red by reading. Each round of two windows leaves the first window's watchers registered: per round +1 dependent on `kDigitalEraId`, +3 on `kMultiTapTimingPatternId`, +4 on `kFreezePatternTypeId` (after 10 rounds +10, +30, +40). With one window at a time the objects leak but no dependent stays, so the case needs two windows |
| Plan 7.3 | "Iterum and Vorago have no tick" | holds: the controller has no timer |
| Plan 3.9 | Iterum 1 (:708) | holds, part 7 |

**Differences for T020**

- **D1. The full push happens when the view is built, not in `didOpen`.** `createCustomView` calls `pushAllToTapEditor(*patternEditor)` (`ctl.cpp:794`), every time a MultiTap panel is built. `didOpen` pushes nothing.
  So `opened` must push nothing. A push there would be a second one when the editor opens on MultiTap, and it would find no view on the nine other modes. `atOnce = false` is right.
- **D2. X-IT-1 will probably be "not a bug".** The watchers do look up by tag at a change only, but building a page **is** followed by such a change.
  For each control of the new page `verifyView` calls `ParameterChangeListener::addControl` (`vst3editor.cpp:1049-1060`), and that calls `parameter->deferUpdate()` (`:150-151`), which reaches every dependent of the parameter at the next flush, so the watcher too.
  The watched parameter of each rule has a control on the page the rule works on: Era `uidesc:452` (DigitalPanel), Timing Pattern `:560` (MultiTapPanel), Pattern Type `:617` (FreezePanel).
  `Iterum_RebuiltPageKeepsVisibility` must therefore flush the deferred updates after the page change (`triggerDeferedUpdates`), as `T/vst/editor_panels_test.cpp:163-167` does. Without the flush it is red for a reason no host has.
  What remains is the time until the host's next idle flush. The new `WindowWatcher` keeps this, because it is a dependent as well.
- **D3. No rule changes `mouse enabled`.** IT-1 and IT-2 must be matched on `visible` only. `defects.json` should not wait for the other field.
- **D4. `CopyPatternButton` and `ResetPatternButton` have no editor.** Both hold only the controller (`cv.h:60`, `:80`; built at `ctl.cpp:727`, `:739`). `T/vst/pattern_button_style_test.cpp:62` and `:66` build them with `(rect, nullptr)`.
  A new editor argument needs a default (`= nullptr`), or this test goes into `test-edits.md`; plan 7.5 does not list it. Copy needs no editor at all: it reads and writes parameters only (`ctl.cpp:1132-1165`). Only Reset needs one.
- **D5. IT-3 has two halves, and the probe covers one.** Reset writes parameters: every active tap, bracketed (`tap.cpp:827-838`). After the fix the tap editors of **both** windows follow, which FR-044 allows ("only what a parameter changes").
  The `effect` of "reset pattern" must therefore accept a change in both windows and ask for one in the pressed one. On unfixed code only the second window changes, which gives the line of 7.3.
  The action needs, in both windows: mode MultiTap, Timing Pattern Custom, and a tap that is off its default. Host edits: two begins per active tap (time and level), so 8 with the default of 4 taps.
  The second half, "does nothing after any window has closed", is not in the action step, where both windows are open. T121 should add it as a named case: close one window, press Reset in the other, expect the edits.
- **D6. Two debug blocks use `activeEditor_` and no Release build compiles them.** `ctl.cpp:542-543` and `:618-619` are inside `#if defined(_DEBUG) && defined(_WIN32)` (the blocks end at :584 and :657). T160 must change them by reading; only a Debug build on Windows shows a mistake. `didOpen` has a third block (:987-1037) that uses its own argument.
- **D7. `performEdit` does not know which window sent the edit.** Plan 4.2 wants the reveal of taps "for the window whose editor sent it". `Controller::performEdit(tag, value)` (`ctl.cpp:662-679`) gets no editor.
  One way: the window whose control with the tag 902 `isEditing()`, else the first window that has a tap editor (the plan's own fallback). The result is the same in both: `placeRevealedTaps` writes through the parameters (`tap.cpp:740-753`), and every tap editor holds the same values once IT-2 is fixed.
  It must run for **one** window only, or the edits are sent twice.

## 2. Members

| Member | Line in `ctl.h` | Kind (S1) | After |
|---|---|---|---|
| `activeEditor_` | 193 | "the" editor | gone |
| `digitalAgeVisibilityController_` | 197 | watcher that acts on views | shared solution, per window (`window.watch`) |
| `multitapNoteValueVisibilityController_` | 200 | the same | the same |
| `customPatternControlsVisibilityController_` | 207 | the same | the same |
| `copyPatternButtonVisibilityController_` | 209 | the same | the same |
| `freezeEuclideanContainerController_`, `freezeGranularContainerController_`, `freezeDronesContainerController_`, `freezeNoiseBurstsContainerController_` | 234-237 | the same | the same |
| `tapEditorBridge_` | 211 | watcher that acts on a view | one watcher per window, `atOnce = false` (D1) |
| `tapCountBeforeSet_` | 214 | mirror of a parameter | controller |
| `tapEditorFullPushCount_`, `tapEditorIdPushCount_` | 216, 217 | counters read by a test | controller. They then count over all windows; with one window the numbers are as today |
| `presetManager_` | 243 | preset manager | controller |
| `updateChecker_` | 250 | update checker | controller |
| `updateBannerView_` | 251 | view pointer | shared solution (`banner(editor)`) |
| `bulkParamLoad_` | 260 | flag of a load | controller |
| `FrameInvalidationGuard` (struct) | 268-282 | guard for one frame | gone, `windows_.hideFrames()` |

There is no slot to make: the banner is the only cached view pointer, and the tap editor is looked up by its tag. There is no selection, no controller timer and no editor counter. The page is the parameter Mode (FR-014).

`DelayTimeSyncController` (eight names, `ctl.cpp:829-844`) is made per window by VSTGUI and stays as it is. It gets the editor as its parent and finds the edit controller through it (`sync.cpp:23-24`).
Its pointers `timeControls_` (`sync.h:60`) and `syncToggle_` (`:63`, a `WatchedControl`) belong to one panel. `VST3Editor` calls `valueChanged` on the toggle of each window, so the tag swap (`sync.cpp:84-101`) follows in every window.

## 3. `didOpen` and `willClose`

| `didOpen` | Statement | Goes to |
|---|---|---|
| :851 | `activeEditor_ = editor` | gone |
| :867-868 | editor and frame | `window.frame()` |
| :869-872 | `platformFrame->setupGenericOptionMenu(true)` | `opened` |
| :887-890 | Age rule | `opened`, `window.watch` |
| :896-900 | Note Value rule | the same |
| :906-910 | custom pattern controls rule | the same |
| :914-917 | Copy rule | the same |
| :928-952 | four Freeze rules | the same |
| :959-972 | tap editor bridge | `opened`, one `window.watch` with `atOnce = false` |
| :980-983 | `addPresetBrowser`, `addSavePresetDialog` | `opened` |
| :987-1037 | debug log | `opened`, or it stays in `didOpen`; it reads its argument only |
| :1040-1042 | `updateChecker_->checkForUpdate(false)` | `opened` (plan 4.1 step 4) |
| :1043-1045 | `updateBannerView_->startPolling()` | gone, shared solution |

| `willClose` | Statement | Goes to |
|---|---|---|
| :1057-1068 | deactivate the nine | gone, shared solution |
| :1071 | `activeEditor_ = nullptr` | gone |
| :1075-1084 | drop the nine | gone, shared solution |
| :1087-1090 | banner: stop polling, null | gone, shared solution |

`created`, `firstOpen`, `closing`, `lastClose`, `tick`, `tickWindow`: empty. Iterum does not close its preset browser at a close today, unlike Vorago; nothing here asks for a change of that.
`terminate()` (`ctl.cpp:256-261`): `windows_.terminate()` before the base class. The checker still lives to the destructor.

**The start value (`atOnce`) works in a host.** `VST3Editor::open` attaches the tree in `frame->open` (`vst3editor.cpp:1359`) before `didOpen` (`:1365`), and an attached switch container builds its page (`uiviewswitchcontainer.cpp:166-173`, `:243-259`). In a headless editor the page is built later; the deferred update of D2 then sets the visibility.

**The rules, for `visibility_rules.h`** (v = normalized value)

| Watched parameter | Shown or hidden | Shown when |
|---|---|---|
| `kDigitalEraId` (605) | all controls with the tags 9902 and `kDigitalAgeId` (606) | v >= 0.25 |
| `kMultiTapTimingPatternId` (900) | the container of the first control with `kMultiTapNoteValueId` | 14/19 <= v < 1.0 |
| the same | all controls with `kMultiTapSnapDivisionId` (913), `kMultiTapCustomLengthId` (914), 922, 923 | v >= 0.99 |
| the same | all controls with 921 | v < 0.99 |
| `kFreezePatternTypeId` (1015) | the container of `kFreezeEuclideanStepsId` | -0.01 <= v < 0.166 |
| the same | the container of `kFreezeGranularDensityId` | 0.166 <= v < 0.5 |
| the same | the container of `kFreezeDroneVoiceCountId` | 0.5 <= v < 0.833 |
| the same | the container of `kFreezeNoiseColorId` | 0.833 <= v < 1.01 |

Two forms are needed: "all controls with a tag" (`vis.h:132-158`) and "the parent of the first control with a tag" (`:275-305`). Plan 4.2's one signature `applyVisibility(CFrame&, tags, bool)` covers the first only. The value is compared as `float` (`vis.h:99`, `:247`).
The label tags 921 and 922 are shared: 921 is the label `uidesc:605` and the Copy button; 922 is two labels, `uidesc:597` and `:599`.

## 4. Callbacks and "the" editor

**Callbacks**

| Closure | Captures | Verdict |
|---|---|---|
| `ctl.cpp:706` Presets button | the controller, **`editor`** (pointer) | against plan 4.1's rule in the letter. `openPresetBrowser(editor)` only asks `frameOf(editor)` (:1107). Change it to `window.ref()` |
| `ctl.cpp:717` Save Preset button | the controller, **`editor`** | the same (:1111) |
| `ctl.cpp:782-789` sink of the tap editor | the controller | stays |
| `ctl.cpp:971` handler of the bridge | the controller, finds the view through `activeEditor_` | becomes the handler with `(Window&, id)` |
| `ctl.cpp:241`, `:243-246`, `:289-291` | the controller | stay |
| `ctl.cpp:760` `readColor` | locals, called at once | stays |
| `vis.h:141`, `:283` | locals, called at once | go with the file |
| `cv.h:60`, `:80` | the controller, no editor | D4 |

**Places that use "the" editor**

| Place | Use | After |
|---|---|---|
| `ctl.cpp:287` | `FrameInvalidationGuard frameGuard(activeEditor_)` | `windows_.hideFrames()` |
| `ctl.cpp:294`, `:1298-1303` | `syncAllViews()` | `forEach` |
| `ctl.cpp:542-543`, `:618-619` | debug logging | D6 |
| `ctl.cpp:673` | reveal of taps | D7 |
| `ctl.cpp:889` to `:949` | eight times `&activeEditor_` | the window |
| `ctl.cpp:1169` | Reset | the window of the button |
| `ctl.cpp:1178-1187` | `tapEditor()` | `tapEditor(Window&)` |
| `ctl.cpp:1194` | per-parameter push | the window of the watcher |
| `ctl.cpp:802` | `updateBannerView_` by reference | the overload with a slot |

`tapEditor()` is public (`ctl.h:161`) and no test calls it, so its new argument breaks nothing. `resetPatternToDefault()` is `const` (`ctl.h:154`).

## 5. The editor for the probe

**Template:** `"Editor"` with a capital E (`uidesc:698`), 940 x 608.

**Switch containers:** one, `uidesc:706`. Its control is `Mode`, tag 2 (`uidesc:24`, `kModeId`), an `IconSegmentButton` (`:704`). Ten templates: Granular, Spectral, Shimmer, Tape, BBD, Digital, PingPong, Reverse, MultiTap, Freeze (`uidesc:184` to `:609`). `animation-time="0"`. The start page is Digital, index 5 of 0 to 9 (`ctl.cpp:203-204`), not the first one.

**Pages the plugin shows itself:** none. Parts it shows and hides by a rule (part 3): the Age row (`uidesc:453-455`); the NOTE VALUE fieldset (`:582`); Snap, Length, two labels and Reset (`:597-601`); the Copy row (`:605-606`); the Freeze fieldsets EUCLIDEAN (`:643`), GRANULAR SCATTER (`:656`), HARMONIC DRONES (`:670`), NOISE BURSTS (`:683`).

**Untagged views:** FR-020 names none. The five fieldsets above have no tag and are what a watcher rules, so `namedViews` should hold their paths; otherwise nothing asks that they move. The red run gives the exact paths.

**Custom view classes**

| Class | Where | Getters that describe it |
|---|---|---|
| `Iterum::TapPatternEditor`, tag 920 | `uidesc:602`; `tap.h:53` | complete: `getTapTimeRatio`, `getTapLevel` (:97-98), `getActiveTapCount` (:102), `getSnapDivision` (:117), `getCustomLength` (:121), `getTempo` (:125), `getPresetLength`, `getPresetTapCount`, `getPresetTapTimeRatio`, `getPresetTapTimeMs`, `getPresetTapLevel` (:130-135), `isEditable` (:139). Not covered: hover and drag, which are the mouse's |
| `CopyPatternButton`, tag 921 (global namespace) | `uidesc:606`; `cv.h:46` | `getTitle()` of `CTextButton` |
| `ResetPatternButton`, tag 923 (global namespace) | `uidesc:601`; `cv.h:66` | the same |
| `FieldsetContainer` | all panels | `getTitle()`, colours, radius, widths (`fieldset_container.h:63-87`) |
| `IconSegmentButton` | `uidesc:704` | `getSelectedSegment()` (`icon_segment_button.h:171`), names, icons, colours |
| `ToggleButton` | panels | `getTitle()`, colours, icon (`toggle_button.h:101-155`) |
| `ArcKnob` | panels, footer | a `CControl`; the generic fields do |
| `OutlineActionButton` | Save Preset, Presets, `uidesc:713-714` | `title()` (`outline_button.h:162`, from `OutlineButton`) |
| `ZoomOptionMenu` | `uidesc:703` | a `COptionMenu`; the generic fields do |
| `UpdateBannerView` | `uidesc:716` | visibility; no getter for the text |
| `CheckForUpdatesButton`, `VersionLabel` | `uidesc:712`, `:711` | none; both show only private members (`update_banner_view.h:394-396`, `:421`) |
| `PresetBrowserView`, `SavePresetDialogView` | overlays, siblings of the root in the frame | `isOpen()` |

No getter of Iterum's own is missing, so T102 has nothing to add here.

**Processor data:** none. There is no DataExchange, and `notify` takes only the reply to a preset save (`ctl.cpp:249-254`). `deliveries` and `showsProcessorData` stay empty.
The one value the processor reports is the parameter MultiTap Tempo (`kMultiTapTempoId`, 915, hidden and read-only). It arrives as `setParamNormalized(kMultiTapTempoId, v)`. FR-041 speaks of "every registered writable parameter", plan 3.6 (case 1) gives read-only and hidden ones the event too. The plan's form is needed here: only 915 moves `getTempo()`.

**What else must move:** the taps are visible at a comparison only on the MultiTap page; `getPresetLength()`, `getPresetTapTimeRatio()` and `getPresetTapLevel()` follow only while the pattern is not Custom (`ctl.cpp:1259-1263`).

**Tags change while a window is open:** in the eight panels with a time control, Sync gives that control and its read-out the tag of the note value (`sync.cpp:84-101`). The path of the probe holds the tag (`...#410`), so the path of these views changes with the event. Both sides change alike; an exclusion or a `namedViews` entry must not use such a path.

**Controls that no event moves**

| View | What it shows | Proposal |
|---|---|---|
| Copy (921), Reset (923) | a fixed face; their visibility moves with the pattern | no exclusion needed |
| Save Preset, Presets | a fixed face; no `CControl` | exclusion |
| `VersionLabel`, `CheckForUpdatesButton` | version; a check the user starts | exclusion |
| `ZoomOptionMenu`, no tag (-1) | the zoom step of its own window | needs an event, or one rule for all nine plugins (T082, T083, T120) |
| `UpdateBannerView` | an update that was found | the same |
| tagged controls of the closed browser and dialog (tags 1 to 31 and 100 to 103) | overlays | the same |

The tags 1 and 2 are used twice in one frame: `Gain` = 1 and `Mode` = 2, and `kSaveButtonTag` = 1 and `kSearchFieldTag` = 2 in the preset browser (`preset_browser_view.h:36-37`). A look-up by tag must start at the root template, not at the frame, or take the first hit in tree order (the root comes before the overlays).

**Seams that tick:** the controller has no tick, so none is missing.

**A headless editor that works:** `T/vst/editor_panels_test.cpp:117-146`: open, `root_->attached(frame)`, flush, `setAnimationTime(0)`; `switchTo` (:163-167) sets the Mode control, calls `valueChanged()` and flushes.

## 6. Tests that touch what moves

There is no `presentation/` folder below `plugins/iterum/tests`.

| Test | Name used | After |
|---|---|---|
| `T/vst/tap_editor_screenshot_test.cpp:229` | `resetPatternToDefault()` | becomes the `...ForTest` name (in plan 7.5) |
| `T/vst/pattern_button_style_test.cpp:62`, `:66` | `CopyPatternButton(rect, nullptr)`, `ResetPatternButton(rect, nullptr)` | D4 |
| `T/vst/tap_editor_controller_test.cpp:357`, `:374`, `:387`, `:400`, `:413`, `:427`, `:444`, `:466` | `copyCurrentPatternToCustom()` | stays |
| same file `:515-519` | the two push counters | stay, with the same numbers (D1) |
| `T/vst/editor_open_close_test.cpp:115`, `T/preset/preset_state_paths_test.cpp:28` | `presetManagerForTest(user, factory)` | stays |
| `T/vst/editor_panels_test.cpp` | the button classes and tags of the panels | names stay |
| `T/vst/editor_lifecycle_test.cpp`, `T/controller/visibility_controller_null_safety_test.cpp` | `activeEditor_` in comments and mocks only | stay as they are (T160) |

No test uses `tapEditor()`, `syncAllViews`, `FrameInvalidationGuard`, `visibility_controller.h` or `tap_editor_param_bridge.h`.

**Other places for T160, T020 and T241**

- `plugins/iterum/CMakeLists.txt:36` lists `visibility_controller.h` and must lose the line. `tap_editor_param_bridge.h` is not in the list.
- `.claude/skills/vst-guide/THREAD-SAFETY.md` cites `visibility_controller.h`, which goes.
- The workflows `.claude/workflows/iterum-tap-editor.js` and `iterum-ui-consistency.js`, and older documents below `specs/` (`iterum-tap-editor`, `iterum-ui-redesign`, `142-gradus-piano-roll-sequencer`), name the two files as well. They are records of finished work.
- The comments at `ctl.cpp:605-606` name `VisibilityController` and `TapEditorParamBridge` and become wrong.

## 7. For W27

Parameter 1 is `kGainId` (`plugins/iterum/src/plugin_ids.h:56`), control tag `Gain` = 1 (`uidesc:23`). **Confirmed:**

- Its control is the `ArcKnob` at `uidesc:708`, 32 x 32; the read-out at `:710` has the same tag and changes too.
- Around it are the footer container (`uidesc:707`) and the root template (`:698`). Neither is hidden, and no rule of part 3 names them.
- It is outside the one switch container (`uidesc:706`), so it is visible on every page. That matters, because this editor opens on page 5 (Digital).
- The update banner covers the header (`uidesc:716`, 0, 0, 940 x 52), not the footer.
