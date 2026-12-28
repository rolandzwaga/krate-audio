# Base check: Membrum (T016)

Read at HEAD `81ecb13c3`. `git log 239cb3cb0..HEAD -- plugins/membrum` is empty, so the lines of the spec and the plan still apply. Everything here was read in the code. Nothing was built and no test was run; where a statement is a
conclusion from reading, it says "from reading".

Short names: `C` = `plugins/membrum/src/controller/controller.cpp`, `H` = `plugins/membrum/src/controller/controller.h`, `S` = `plugins/membrum/src/controller/controller_view_sync.cpp`,
`ST` = `plugins/membrum/src/controller/controller_state.cpp`, `U` = `plugins/membrum/resources/editor.uidesc`, `T` = `plugins/membrum/tests/unit`, `UI` = `plugins/membrum/src/ui`, `SUI` = `plugins/shared/src/ui`,
`VG` = `extern/vst3sdk/vstgui4/vstgui`.

**Result: no CONTRADICTION with an FR.** Twelve points the tasks T086, T102 and T190 need are in "Points to carry on" (P1 to P12) at the end. P1 is a gap in plan 4.7.

---

## 1. Facts

### FR-025

| Claim | Verdict | What is there |
|---|---|---|
| `createCustomView` :716, `verifyView` :961, `didOpen` :1194, `willClose` :1313 | holds | the same lines in `C` |
| ME-1: a second window overwrites the pointers, the first freezes | holds | `createCustomView` assigns `padGridView_` (C:853) and `kitMetersView_` (C:865), the browsers (C:938, C:951); `verifyView` assigns the rest (C:969-1161). One pointer each in `H` |
| ME-2: `willClose` ignores its editor argument (:1313), stops the timer, nulls every pointer, ends the dimming | holds | C:1313 has the parameter unnamed; C:1318-1322 timer; C:1330 `setContextParamDependency(false)`; C:1336-1357 pointers |
| ME-3: overlay made only when none exists (:1259); Expand button (:912-921) | holds, button moved by two lines | C:1259; the button is C:914-922, its action C:917-920 opens `filterEnvOverlay_` |
| ME-4: any close drops the queued refreshes and forgets the UI thread (:1334-1335); with `activeEditor_` null an off-thread refresh is applied on that thread (`controller_view_sync.cpp:81-95`) | holds as code | C:1329 editor null, C:1334 word 0, C:1335 thread id none; S:81-95, the apply at S:93-94. What such an apply reaches today: P2 |

### Plan 4.7

| Row | Verdict | What is there |
|---|---|---|
| Views to slots; `viewWillDelete` (`controller.cpp:1175-1192`) goes | holds | C:1176-1192. It covers 9 pointers (output bus, pitch envelope, morph pad, morph duration, morph curve, "Dur" label, inline ADSR, size knob, size label). The others live outside the switch container and are cleared only in `willClose` |
| Overlay :1259, Expand button :912-921 | holds | C:1259-1286, C:914-922 |
| Poll timer 33 ms (:1212), drain, meters, status countdown | holds | C:1212-1226. The countdown is in `updateMeterViews`, S:520-542 |
| `pendingViewRefresh_`, dimming, `setContextParamDependency` (:1334-1335) | holds, one line apart | `setContextParamDependency(false)` is C:1330; C:1334-1335 are the word and the thread id |
| Bits queued before `firstOpen` | holds | `initialize` calls `syncGlobalProxyFromPad` (C:357), which asks for a refresh (C:695), so bits are set before any window |
| `uiThreadId_` (`controller.h:323`, `controller.cpp:1206`, :1335) | holds | a plain `std::thread::id`, read from another thread in S:83-87: a data race today |
| `requestViewRefresh` applies at once when `activeEditor_ == nullptr` | holds | S:93-94 |
| A set is made before `didOpen` (`vst3editor.cpp:1330`, :1365) | holds | `enableEditing` fails at VG/plugin-bindings/vst3editor.cpp:1330-1335; `didOpen` :1365; `willClose` :1378 |
| A grid from `createCustomView` with no open window still follows (`test_audit_ui_controller_batch.cpp:72`) | holds | the cases at T/controller/test_audit_ui_controller_batch.cpp:87, :109, :226 need it |

### Plan 1 (PC4) and plan 7.3

| Claim | Verdict | What is there |
|---|---|---|
| PC4: only `requestViewRefresh` is written for a call from another thread (S:73-95) | holds, with a gap | `updateOutputBusTooltip()` is called beside it, on the thread of the caller: P1 |
| ME-1, ME-2, ME-3 by the probe | holds | what shows them: P9, P11 |
| ME-4 by `Membrum_RefreshFromAnotherThread` | holds | conditions for a red run: P2, P3 |
| "Membrum if the seams it has do not cover the whole timer body" | they do not cover it whole | part 5 "Seams", P8 |
| SC-018: UI Mode common to both windows | holds | parameter 280 rules the switch container (U:367, hidden control U:376) |

---

## 2. Members

Kinds by S1. "Slot" = `ViewSlot` in the new `editor_views.h`.

### View pointers

| Member | `H` | After the phase |
|---|---|---|
| `padGridView_` | 328 | slot |
| `kitMetersView_` | 346 | slot |
| `pitchEnvelopeDisplay_` | 353 | slot |
| `cpuLabel_`, `activeVoicesLabel_`, `presetStatusLabel_` | 355, 360, 367 | slots |
| `outputBusSelView_` | 374 | slot |
| `xyMorphPad_`, `morphDurationView_`, `morphCurveView_`, `morphDurLabel_` | 380-383 | slots |
| `sizeKnobView_`, `sizeLabelView_` | 391, 392 | slots |
| `filterEnvDisplay_` | 403 | slot |
| `filterEnvOverlay_`, `filterEnvOverlayDisplay_` | 409, 410 | slots, one overlay per window |
| `kitInlineBrowser_`, `padInlineBrowser_` | 578, 579 | slots |
| `updateBannerView_` | 569 | gone; `windows_.banner(editor)` |

### Listener, timer, thread, editor

| Member | `H` | Kind | After the phase |
|---|---|---|---|
| base `VSTGUI::ViewListenerAdapter`, `viewWillDelete` | 48, 93 | listener | gone (the slots watch) |
| `activeEditor_` | 316 | "the" editor | gone |
| `pollTimer_` | 317 | tick, first open to last close | shared solution, 33 ms |
| `uiThreadId_` | 323 | controller | controller, `std::atomic<std::thread::id>`, written in `created`, cleared in `lastClose` |
| `pendingViewRefresh_` | 324 | controller, atomic word | controller |
| `contextParamDependency_` | 433 | "editor open" state | controller; `firstOpen` to `lastClose` |

There is **no watcher and no mutable static, inline or thread_local variable** in Membrum's `src/controller` or `src/ui`. The only table is `static constexpr` (UI/pad_grid_view.cpp:70).

### State, mirrors and processor data: all stay in the controller

| Member | `H` | What it is |
|---|---|---|
| `selectedPadIndex_` | 279 | mirror of parameter 260, so common to both windows (DS5, FR-014) |
| `proxyGesturePad_` | 285 | pad of an open gesture, per parameter; a second window shares it as it shares the parameter |
| `bodyTrimAwaitKey_`, `bodyTrimAwaitMask_`, `bodyTrimReceivedKey_`, `bodyTrimReceivedMask_`, `bodyTrimReceived_` | 296-300 | state load |
| `suppressProxyForward_` | 310 | re-entry guard |
| `busActive_` | 311 | processor data (bus mask) |
| `gridMeta_` | 336 | mirror for the pad grid; refreshed once, then each window is given it (P6) |
| `presetStatusClearTicks_` | 511 | countdown; once per tick, not once per window |
| `cachedMeters_`, `pendingMeters_`, `lastPushedMeters_`, `appliedBusActiveMask_` | 516, 521, 524, 528 | processor data, taken once (S2) |
| `padGlowMirror_` | 540 | processor data. `PadGlowPublisher::snapshot` (plugins/membrum/src/dsp/pad_glow_publisher.h:64-73) does not consume, so two grids do not take data from each other |
| `dataExchangeReceiver_` | 546 | processor data |
| `kitPresetManager_`, `padPresetManager_` | 558, 559 | per controller |
| `updateChecker_` | 568 | per controller |
| `lastKitPresetName_`, `lastKitPresetPath_`, `padPresetNames_`, `padPresetPaths_` | 584-587 | session data shown by every window |
| `padPresetLoadFailed_`, `kitPresetLoadFailed_` | 592, 593 | one-shot flags, taken in the tick |

**Per-window values:** none are kept in the controller. The page follows a parameter; hover, drag and open popups live in the views.

---

## 3. `didOpen` and `willClose`

### `didOpen` (C:1194-1311)

| Statement | Goes to |
|---|---|
| :1201 `activeEditor_ = editor` | gone |
| :1206 `uiThreadId_ = this_thread` | `created` |
| :1212-1226 timer | shared solution, `tickIntervalMs = 33` |
| :1217 guard `activeEditor_ == nullptr` | gone; the timer lives only while a window is open |
| :1222 `drainPendingViewRefresh()` | `tick` (take the bits once), `tickWindow` (apply to the window) |
| :1223 `consumeMetersForUiTick()` | `tick` (take the meters, one countdown), `tickWindow` (write the views) |
| :1232-1234 `editor->getFrame()`, return when null | `opened`, with the frame of the window. Without a frame only the popups are skipped (P3) |
| :1236 `frameDesignRect` | `opened` |
| :1238-1246 kit browser and save dialog | `opened`, first |
| :1247-1252 pad browser and save dialog | `opened`, second: `kKitBrowser` and `kPadBrowser` (C:87-88) are the order in the frame |
| :1259-1286 filter envelope overlay | `opened`, per window, without the test "none exists" |
| :1291 `updateMorphControlsEnabled()` | `opened`, for this window |
| :1294 `updateFilterEnvDisplay()` | `opened`, for this window |
| :1297 `updatePitchEnvelopeDisplay()` | `opened`, for this window |
| :1299 `updateSizePitchIndicator()` | `opened`, for this window |
| :1303 `updateContextControlsEnabled()` | `opened`, for this window |
| :1304 `setContextParamDependency(true)` | `firstOpen`, which also drains the bits queued before it |
| :1307-1308 `checkForUpdate(false)` | `opened` (every editor asks, FR-009) |
| :1309-1310 `startPolling()` | gone; the shared solution polls the banner of each window |
| not there today | `opened` must also show the present status text (P5), meter values and preset names |

### `willClose` (C:1313-1358)

| Statement | Goes to |
|---|---|
| :1318-1322 stop the timer | shared solution, after the last close |
| :1324-1328 banner `stopPolling()`, null | shared solution, for the closing window |
| :1329 `activeEditor_ = nullptr` | gone |
| :1330 `setContextParamDependency(false)` | `lastClose` |
| :1334 `pendingViewRefresh_ = 0` | `lastClose` |
| :1335 `uiThreadId_ = none` | `lastClose` |
| :1336-1351, :1356-1357 pointers to null | gone (slots) |

`closing` has nothing to do for Membrum.

**Terminate.** Membrum's controller has **no `terminate()` override**; the comment at H:554 only speaks of one. Plan 4.1 needs a new one that calls `windows_.terminate()` first (P4).

---

## 4. Callbacks and "the" editor

### Callbacks

| Where | Captures today | After the phase |
|---|---|---|
| C:934 kit browser "Browse", C:946 pad browser "Browse" | **`[editor]`, a raw `VST3Editor*`** | `window.ref()` by plan 4.1's rule (P7) |
| C:917-920 Expand button | `[this]`, opens `filterEnvOverlay_` | `[this, ref]`, opens the overlay of its own window |
| C:1212 timer | `[this]` | gone |
| C:762 pad meta; :768 select; :782, :803 audition; :821 enable | `[this]` | unchanged, they reach parameters and `gridMeta_` only |
| C:897-907 mode button | `[this]` | unchanged. The button dies inside its own call, because the parameter rebuilds the page |
| C:1016-1030 pitch envelope; C:1143-1157 inline ADSR; C:1267-1283 overlay ADSR | `[this]` | unchanged, parameters only |
| C:1059 `XYMorphPad::setController(this)` | controller | unchanged |
| C:878 polyphony slider `setListener(editor)` | its own editor | unchanged, already per window |

No callback captures a frame. The lambdas inside UI/preset_inline_browser_view.h:129, :137, :145 capture the view itself, which owns the buttons.

### Places that use "the" editor or a single view

| Place | Line | After the phase |
|---|---|---|
| `requestViewRefresh` | S:81-95 (`activeEditor_` :93) | the recorded thread decides (plan 4.7) |
| `updateContextControlsEnabled` | S:356-366, walks the frame of `activeEditor_` | per window |
| timer guard | C:1217 | gone |
| `verifyView`, editor parameter unnamed | C:964 | named, and used to find the set |
| `createSharedEditorView(..., updateBannerView_)` in `createCustomView` | C:735-737 | `windows_.banner(editor)` |
| single-view functions | `updateOutputBusTooltip` S:40-64, `updateSizePitchIndicator` S:123, `updatePresetBrowserNames` S:145, `updatePadGrid` S:197-211, `updateMorphPadPosition` S:213, `updateMorphControlsEnabled` S:222, `updateFilterEnvDisplay` S:406-442, `updatePitchEnvelopeDisplay` S:453-483, `updateMeterViews` S:489-543 | each takes a window |

---

## 5. The editor for the probe

**Template:** `EditorDefault` (U:362, 1280 x 800).

**Switch containers:** one, `UIViewSwitchContainer` U:367; control `UiMode`, **tag 280**; **2 templates**: `SelectedPadSimple` (U:133), `SelectedPadAdvanced` (U:181); animation 120 ms. The control that rules it is a hidden 1x1
`CParamDisplay` (U:376).

**Pages the plugin shows itself:** none.

**Popups per window:** kit browser (index 0), pad browser (index 1), kit save dialog, pad save dialog, filter envelope overlay. The Expand button is only on the Advanced page (U:301).

### Custom view classes and what describes them

| Class | Getters | Enough? |
|---|---|---|
| `PadGridView` | UI/pad_grid_view.h: `padEnabled` :165, `selectedPadIndex` :170, `glowBucketForPad` :197, `padConfigFor` :205, texts :87-98 | yes |
| `KitMetersView` | UI/kit_meters_view.h: `peakLForTest` :35, `peakRForTest` :36 | yes. The value depends on the number of ticks (it falls by 0.92612 per call, UI/kit_meters_view.cpp:24), so both windows must be ticked alike |
| `PresetInlineBrowserView` | UI/preset_inline_browser_view.h: `currentPresetName` :53, `currentPresetPath` :58 | yes |
| `PolyphonySlider` | a `CControl`, its value | yes |
| `ModeToggleButton` | `title()` of the outline button (SUI/outline_button.h:162) | yes, its title differs per page |
| `IconExpandActionButton` (UI/membrum_buttons.h:34-121) | **none** | no getter needed: a fixed glyph, only hover changes. Exclusion "shows only a fixed face" |
| `PitchEnvelopeDisplay` | SUI/pitch_envelope_display.h:187-194 | yes |
| `ADSRDisplay` | SUI/adsr_display.h:240-256, :436-444 | yes |
| `XYMorphPad` | SUI/xy_morph_pad.h:126, :129, `isDragging` :146 | yes |
| `ArcKnob`, `ToggleButton` | value; title | yes |
| `FieldsetContainer` | `getTitle` SUI/fieldset_container.h:74 | yes, static |
| `ADSRExpandedOverlayView` | SUI/adsr_expanded_overlay.h: `isOpen` :46, `getDisplay` :48 | yes |
| `PresetBrowserView`, `SavePresetDialogView` | `isOpen`: SUI/preset_browser_view.h:69, SUI/save_preset_dialog_view.h:53 | yes |
| `ZoomSegmentButton` | selected segment (SUI/zoom_control_view.h:62) | yes. The zoom is per window |
| `UpdateBannerView`, `CheckForUpdatesButton`, `VersionLabel` | **none** (SUI/update_banner_view.h:33, :278, :406; message and flags are private) | shared classes, T012 and T082 |

### Processor data and how a test delivers it

| Data | Call |
|---|---|
| Peaks, glow, voices, CPU, bus mask | `controller.onDataExchangeBlocksReceived(Membrum::kMetersDataExchangeUserContextId, n, blocks, false)` with `Membrum::MetersBlock` (plugins/membrum/src/processor/meters_block.h:24-40); helper in T/controller/test_meters_bridge.cpp:57-71. `busActiveMask` also changes the Output Bus tooltip (C:1413-1414) |
| Body trims | message `"BodyTrimMigrated"` through `notify` (C:1447-1475, ST:256-281); it changes parameters |
| Kit or pad preset | `kitPresetLoadProvider(stream, info)` ST:97-111, `padPresetLoadProvider(stream, info)` ST:113-126 (P12) |
| Project state | `setComponentState` ST:33-77: UI Mode to Simple (:47-48), selected pad (:65), names cleared (:73) |

### Untagged views that FR-025 needs compared

The labels "CPU" (U:430), "ActiveVoices" (U:408), "PresetStatus" (U:432), "Dur" (U:207) and "Size" (U:154, U:241); `PadGridView` (U:364); `MetersView` (U:429); the two inline browsers (U:395, U:400) with their name labels; `ADSRDisplay`
inline (U:300) and in the overlay. `XYMorphPad` (U:205) has tag 241.

### Controls that no event moves

The titles of the `FieldsetContainer`s, the Expand button, "<", ">" and "Browse" of the inline browsers, the overlay's "Close", `CheckForUpdatesButton`, `VersionLabel`. The update banner is live, but only when an update was found.

### Seams

| Seam | `H` | Covers |
|---|---|---|
| `drainPendingViewRefreshForTest()` | 245 | C:1222 |
| `consumeMetersForUiTick()` (public) | 219 | C:1223, with the status countdown |

Together they run both statements of the timer body. **Missing:** the guard of C:1217, and any proof that the timer body calls them (P8).

---

## 6. Tests that touch what moves

`plugins/membrum/tests/presentation/` does not exist.

**Removed names.** No test calls or names `activeEditor_`, `pollTimer_`, `updateBannerView_` or a view pointer in code. Two comments name what goes: T/controller/editor_lifecycle_test.cpp:88 (`Controller::viewWillDelete`),
T/controller/test_audit_ui_controller_batch.cpp:65 (`padGridView_`). No test calls `didOpen`, `willClose`, `verifyView` or `viewWillDelete` directly.

**Names that stay and are used.**

| Name | Used in |
|---|---|
| `createCustomView(..., nullptr)` | T/controller/test_audit_ui_controller_batch.cpp:72; T/controller/update_check_test.cpp:77, :82. So `created` must accept a null editor |
| `drainPendingViewRefreshForTest` | T/controller/test_audit_ui_controller_batch.cpp:315; T/controller/test_pitch_env_body_gate.cpp:183, :186, :238, :249, :268, :279, :289, :458, :471 |
| `takePitchEnvDisplayRefreshForTest` | T/vst/test_proxy_automation.cpp:506, :514: no editor at all, so the bits must stay queued while no thread is recorded (plan 4.7 gives this) |
| `consumeMetersForUiTick`, `lastPushedMetersForTest`, `padGlowMirrorForTest` | T/controller/test_meters_bridge.cpp:76, :244-257 |
| `isContextControlLiveForTest`, `isSizePitchOverriddenForTest` | T/controller/test_pitch_env_body_gate.cpp:151-187, :321-396 |
| `kitPresetManagerForTest`, `padPresetManagerForTest` | T/controller/editor_lifecycle_test.cpp:196-197; T/preset/test_preset_state_paths.cpp:58; T/state/test_body_trim.cpp:793, :819 |
| `lastKitPresetNameForTest`, `padPresetNameForTest` | T/ui/test_inline_preset_browser.cpp:127-158 |
| `selectedPadIndexForTest` (controller) | T/preset/test_pad_preset.cpp:95, :133, :291, :835; T/processor/test_coupling_state.cpp:250; T/state/test_body_trim.cpp:818; T/ui/test_inline_preset_browser.cpp:70, :143; T/vst/test_stepped_param_decode.cpp:116 |

From reading, **no existing Membrum test needs an edit**, if these names stay. No test reads the controller's source files as text.

**Not covered today:** `tests/test_helpers/terminate_with_editor_open_probe.h` is not used by Membrum.

**Build files that change with the phase:** the controller source list, `plugins/membrum/CMakeLists.txt:166-177` (`editor_views.h`); the test list, `plugins/membrum/tests/CMakeLists.txt:177-232`.

---

## 7. For W27

Parameter **320** (Master Gain): `ArcKnob` U:389, inside `EditorDefault` (U:362) and the `CViewContainer` U:371 (origin 1040, 0; 240 x 800; not hidden). No switch container is around it. **The claim of plan 3.9 holds.** A
`CParamDisplay` (U:390) shows the same parameter.

---

## Points to carry on

None needs a decision of the user.

| Id | For | Point |
|---|---|---|
| P1 | T190 | **The Output Bus tooltip goes past the queue.** `updateOutputBusTooltip()` runs on the thread of the caller at C:529, :548 (`setParamNormalized`) and :684 (`syncGlobalProxyFromPad`); also at :630, :664, :1004. A worker that sets the selected pad therefore reaches `setTooltipText` even with a window open. After the phase that would be a `forEach` outside the recorded thread, against plan 4.7. There is no refresh flag for it (H:477-487, bits 0 to 7), so it needs a ninth, applied like the others |
| P2 | T102 | **How ME-4 becomes red** (from reading). After one of two windows closed, every pointer is null and `updateContextControlsEnabled` returns at once, so the off-thread apply reaches no view: "no view call on that thread" would pass on today's code, and only "the next tick applies it in the staying window" is red. To show the off-thread call itself, let the staying window rebuild its page after the close (step UI Mode, so `verifyView` fills the pointers again), then ask from the thread. Record in a virtual function (`setAlphaValue`, `setMouseEnabled`, `invalid`, `CTextLabel::setText`); `setTooltipText` is not virtual (VG/lib/cview.h:397) |
| P3 | T102, T190 | The second section of that case calls `didOpen` with a **null editor**. Today C:1232 dereferences it. The check before it (the grid unchanged by the worker, red today) must be a `REQUIRE`, so that the red run stops before the crash. After the phase `opened` must accept a window without editor and frame, and still push the present state |
| P4 | T190 | A `terminate()` override is new. `EditController::terminate` empties the parameter list, so `windows_.terminate()` and the end of the context dependency must run before the base call |
| P5 | T190 | The status text is written only on the tick that arms it (S:523-531), and `verifyView` empties a new label (C:988). A window that opens during the countdown would show nothing. `opened` must show the present text |
| P6 | T190 | `updatePadGrid` returns before `refreshGridMeta` when there is no grid (S:197-211). After the phase: refresh `gridMeta_` once, then give it to each window |
| P7 | T190 | The two "Browse" callbacks hold a raw `VST3Editor*` (C:934, :946). From reading they are safe today, because the editor outlives its views; plan 4.1's rule still asks for `window.ref()` |
| P8 | T102 | One tick seam is worth adding (plan 7.3 allows one line): it does what the timer body does, guard included, and T190 points it at the shared solution's tick. Then the probe also proves the wiring. The two present seams must stay for the tests of part 6 |
| P9 | T102 | `PadGridView` has its own 30 Hz timer, made only in `attached()` (UI/pad_grid_view.cpp:333-344). In a tree that is not attached, the hooks must call `pollGlow()` (UI/pad_grid_view.h:195) on both grids. Glow alone cannot show ME-1 or ME-2, because each grid reads the mirror itself; the selected pad, the enable flags, the meters and the labels can |
| P10 | T102 | **Flush the deferred updates before the tick** (from reading). VSTGUI's `updateControlValue` enables the mouse of a control on every update, and `Controller::update` (S:385-396) only queues the dimming. A flush after the tick leaves the context-only controls enabled until the next tick, a difference that is not a bug of the windows |
| P11 | T102 | For ME-3 show the Advanced page first (step UI Mode); the Expand button is only there. Its `onMouseDown` is UI/membrum_buttons.h:107 |
| P12 | T102 | A preset load that succeeds needs a connected processor: `Membrum::TestHelpers::ConnectedMembrum` (plugins/membrum/tests/preset_save_support.h:134-167). `loadPresetStateSinglePath` (plugins/shared/src/preset/preset_state_transport.cpp:166-205) returns false without one, which sets the failure flag and brings the status text on the next tick |
