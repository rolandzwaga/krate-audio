# Base check: Disrumpo (T017)

Read at `81ecb13c3`. `git diff --stat 239cb3cb0 HEAD -- plugins/disrumpo` is empty: the plugin is as it was when the plan was read, so line numbers compare one to one.
Read only; nothing was built or run. What a test would show is said as "by reading".

Short names: `ctl.h`, `ctl.cpp` = `plugins/disrumpo/src/controller/controller.{h,cpp}`; `vis.h`, `vis.cpp` = `visibility_controllers.{h,cpp}`, `exp.h`, `exp.cpp` = `animated_expand_controller.{h,cpp}`, `sub.h` = `sub_controllers.h`, all in the same folder;
`views/` = `plugins/disrumpo/src/controller/views/`; `uidesc` = `plugins/disrumpo/resources/editor.uidesc`; `T/` = `plugins/disrumpo/tests/`; `VG` = `extern/vst3sdk/vstgui4/vstgui`; `vst3editor.cpp` = `VG/plugin-bindings/vst3editor.cpp`.

**Result: no CONTRADICTION of an FR.** Differences for T020: D1 to D9 at the end of part 1. D1, D2 and D3 change what a later task has to do.

## 1. Facts

| Source | Claim | Now |
|---|---|---|
| FR-021 | `didOpen` :1125, `willClose` :1387 | holds, `ctl.cpp:1125`, `:1387` |
| FR-021 DI-1 | `editorClosing_` at `controller.h:336`, set at `controller.cpp:1390` | holds. It is also set in `terminate()` (`ctl.cpp:143`) and cleared in `didOpen` (`:1126`) |
| FR-021 DI-1 | Any close stops the editor timer and nulls `activeEditor_` | holds, `ctl.cpp:1391`, `:1458` |
| FR-021 DI-1 | :1593 and :1629 then drop all data for the staying window | holds: `onDataExchangeBlocksReceived` returns (`:1593-1594`); `notify` skips the receiver (`:1629-1630`), after the state bytes (`:1628`) |
| FR-021 DI-1 | The flag rejects data only when no window is open | possible, but not by the row of plan 4.3: see **D1** |
| FR-021 DI-2 | Views and watchers exist once; a second window replaces them, any close drops them | holds: the pointers are overwritten in `createCustomView` (`ctl.cpp:836`, `:929`, `:977`, `:1064`) and `didOpen` (`:1138-1273`), nulled in `willClose` (`:1395-1453`). What stays frozen while both are open differs per view: see **D3** |
| FR-021 | Members at `controller.h:310-316`, :401-461, :491 | holds: `ctl.h:310`, `:313`, `:316`, `:401`, `:407`, `:413`, `:415`, `:432`, `:438`, `:444`, `:447`, `:453`, `:456`, `:462`, `:494` (`modPanelVisController_`; the plan names :491, the start of its comment) |
| FR-021 | `pendingMeters_` taken once, :1361, :1378 | holds: read in `updateLevelMeters` (`ctl.cpp:1378-1379`), cleared at `:1361` |
| FR-021 DI-3 | A second open resets `spectrumDataAvailable_`, `pendingMeters_`, `lastMeterTick_`, :1126-1131 | holds, `ctl.cpp:1127`, `:1130`, `:1131` |
| FR-021 DI-3 | It must not restart the analysis of the first window | It does not today: `startAnalysis` returns at once when active (`views/spectrum_display.cpp:143-145`). `setSpectrumFIFOs` gives the same two FIFOs. This part cannot be red |
| FR-021 DI-4 | The leak of FR-006 | holds for all watchers but one, see **D6** |
| FR-021 | Two `NodeSelectionController` of one band would write twice | holds by reading: `isUpdating_` is per object (`vis.cpp:307-311`), and `update` writes parameters (`:317-331`) |
| FR-021 DS5 | The panel's parameter asks for the size in every window | not so today: `ModPanelToggleController` works on `*editorPtr_`, the newest window (`vis.h:306`, `:322-338`) |
| Plan 3.1 / PC4 | The callback runs on the UI thread, `queueOpened` | holds, `ctl.cpp:1574-1580` |
| Plan 4.3 | Reset and look-up :1126-1135 | holds, `ctl.cpp:1126-1136` |
| Plan 4.3 | Watchers :1138-1272 | holds, `ctl.cpp:1138-1179` and `:1257-1270` |
| Plan 4.3 | `NodeSelectionController` ×4 at :1247 | moved: `ctl.cpp:1252-1255` |
| Plan 4.3 | `SweepVisualizationController(...)` at :1274 | moved: `ctl.cpp:1272-1273` |
| Plan 4.3 | It has a "part that sets the modulation offset once per tick" | there is no such part (`vis.cpp:538-692`): see **D7** |
| Plan 4.3 | `AnimatedExpandController` with `VST3Editor**`; 250 ms; rule for a hidden band | holds, `exp.h:75`; `ctl.cpp:1171-1173` (290 high, 250 ms, 690 wide); `exp.cpp:110-112`, `:161-169` |
| Plan 4.3 | `onEditorTimer` :1290-1362, 33 ms | holds, `ctl.cpp:1290-1362`, `:1275-1276` |
| Plan 4.3 | Analysis started at :1610-1615 and :1317-1322 | holds. There is a **third** place: `createCustomView` starts it when data is there already (`ctl.cpp:837-841`). `tickWindow` replaces all three |
| Plan 4.3 | `SpectrumDisplay::isAnalysisActive`, `spectrum_display.h:122` | holds |
| Plan 4.3 | `keyboardHandlers_` is a `PerEditorViews` | holds, `ctl.h:481` |
| Plan 4.3 | The drag bridge stays in the controller | fits: stateless, made once (`ctl.cpp:843-847`, `ctl.h:468`) |
| Plan 4.3 | High contrast, reduced motion :1205-1243 | moved: `ctl.cpp:1223-1250` |
| Plan 4.3 | `kBaseHeight`, `kModPanelHeight` used by `editor_screenshot_test.cpp:165`, :237 | `kBaseHeight` only, at both lines. `kModPanelHeight` has users in `ctl.cpp:555`, `:1186` and `vis.h:328-332`; no test names it |
| Plan 4.3 | `keyboard_shortcut_test.cpp:203` makes a `BandCountDisplayController` | holds, `:202-218` |
| Plan 4.3 | `editor_lifecycle_test.cpp:160-180` | holds, `:161-182` |
| Plan 4.11 X-DI-1 | `viewMode_` starts at `kWet` (`spectrum_display.h:246`); `setViewMode` only on `kChanged` | holds; `vis.cpp:152-171` |
| Plan 4.11 X-DI-1 | "nothing sends one at open" | **not so**: VSTGUI sends one in a host. See **D2** |
| Plan 7.3 DI-1 | `differs`; first closes; after-close; second; a level meter | holds by reading: data is dropped and `updateLevelMeters` needs `activeEditor_` (`ctl.cpp:1357-1360`), so the tick seam alone moves nothing |
| Plan 7.3 DI-2 | `differs`; both-open; first; spectrum, morph pad or band container | spectrum and band container hold; the morph pad does not: **D3** |
| Plan 7.3 | The tick seam is `controller.h:194` | holds; it is the whole timer body |
| Plan 3.9 | Disrumpo 3841 (:534) | holds, part 7 |
| FR-059, T125 | Six containers | holds for the elements of the file. 12 instances exist at run time: **D8** |

**Differences for T020**

- **D1. `editorClosing_` must not become `!windows_.anyOpen()`.** The flag starts false (`ctl.h:336`), so data is accepted **before the first editor was ever opened**. Only a close (or `terminate`) starts the rejection. With `!anyOpen()` that data is dropped, and present tests that T201 leaves as they are turn red:
  - `T/integration/data_exchange_spectrum_test.cpp:319-376` (no editor at all; Windows part), `:636-642`, `:735-742`;
  - `T/integration/display_delivery_test.cpp:335-361` (no editor; `delivered >= 4096`);
  - `T/unit/controller/editor_lifecycle_test.cpp:424` delivers before the first open; the offsets are required after a reopen (`:441-464`).

  A form that keeps both: a flag of its own that `lastClose` and `terminate()` set and `firstOpen` clears. It meets the FR's sentence in the only sense in which it is true today: with windows open nothing is rejected.
- **D2. X-DI-1 is probably not a bug, and its test can be red for the wrong reason.** The Spectrum Mode buttons are bound to parameter 3845 (`uidesc:545`, `:49`). While VSTGUI builds them it calls `parameter->deferUpdate()` (`vst3editor.cpp:150-151`, from `verifyView` :1042-1062). `open` then runs `didOpen` (:1365), which registers `SpectrumModeController`, and only then starts the 33 ms timer that delivers deferred updates (`IdleUpdateHandler`, :60-71, :1367). So the new window gets its `kChanged` and `applyMode` runs.
  The same path delivers the sweep overlay of a new window (`SweepVisualizationController::update`): its enable, intensity and falloff controls are in the file.
  `Disrumpo_SpectrumModeAtOpen` must therefore call `triggerDeferedUpdates()` after the open and before it reads. Without that it is red on correct code. If it is green then, `compliance.md` says "not a bug", as plan 4.11 provides.
- **D3. A morph pad is no line for DI-2.** `MorphPad`, `DynamicNodeSelector` and `NodeEditorBorder` watch their parameters themselves (`views/morph_pad.cpp:87`, `:138`, `:150`, `:167`; `views/dynamic_node_selector.cpp:36`, `:41`; `views/node_editor_border.cpp:28`). The pads of window 1 go on while both windows are open. What freezes them is a **close**: `willClose` deactivates the cached ones, those of the window opened last (`ctl.cpp:1419-1426`).
  Lines that do show DI-2 (both-open; first): the number of bands or a crossover of `SpectrumDisplay` (getters `spectrum_display.h:65`, `:75`), or field `visible` of a band container (events: Band Count 3843, crossovers 3856 to 3858).
- **D4. Three view classes lack getters (PC8).** Part 5. T102 adds one-line `...ForTest` getters; `Disrumpo_SpectrumModeAtOpen` needs the one of the view mode.
- **D5. Meters depend on the wall clock.** `dt` comes from `steady_clock` (`ctl.cpp:1352-1356`). A window and a reference in another controller tick at different moments, so `peakDb()` can differ once the peak hold has ended. `describe` should use `windowsReceivedForTest()`, `rmsDb()`, `clipLatched()`, and `peakDb()` only right after a louder delivery.
- **D6. DI-4 in detail.** `IPtr::operator=(I*)` adds a reference (`extern/vst3sdk/pluginterfaces/base/smartpointer.h:159-170`), so `member_ = new X` leaks one object per open, with one window too. That is `ctl.cpp:1143`, `:1146`, `:1163`, `:1171`, `:1179`, `:1253`, `:1263`, `:1272`. `CrossoverParamObserver` uses `Steinberg::owned` (`:1159`) and does not leak.
  With one window `deactivate()` removes the dependents, so `countDependencies()` is equal. With two, the replaced first set is never deactivated: its dependents stay after the last close. That is the red line of `Disrumpo_ClosedWindowsLeaveNoWatcher`. (The replaced crossover observer is destroyed and removes its own.)
  Until then the first set holds `&activeEditor_`, `&spectrumDisplay_` and `&sweepIndicator_`, so it acts on the **newest** window a second time: the panel's size is asked twice there, and never in window 1.
- **D7. Modulation offsets.** They are copied in the callback (`ctl.cpp:1603`) or in Tier 3 (`:1343-1346`) and shown by `updateModSliders` (`:1348-1351`, `:1636-1646`). The copy goes to `tick`, the walk to `tickWindow`. Nothing of the sweep watcher stays in `tick`; its only part there is the redraw at `:1291-1292`, which goes to `tickWindow`.
- **D8. 12 containers at run time.** 4 band tabs with 2 pages; then the type switch once inside each Shape page and once inside each expanded strip, 8 times 26 pages. Both type switches of a band follow one parameter. This weighs on the 5 s of SC-016.
- **D9. A state with a live processor joins two controllers.** The component state ends with the processor's instance ID. A controller that loaded it finds that processor in `SharedDisplayBridge` (`ctl.cpp:1299-1301`), and after 10 ticks without a block it **consumes** its meters (`:1337`). Window and reference would take data from each other. The hooks take the state bytes and destroy the processor before they make a controller.

**Two candidates for an `X-` id (FR-067), by reading, neither confirmed by a run**

- Morph pad, node types: `setNodeType` is called only while the pad is built (`ctl.cpp:925`). When a node's type changes in an open window, the pad keeps the old one until the editor opens again.
- Morph pad, selection: `selectedNode_` starts at -1 (`morph_pad.h:335`) and is set only by a click on that pad (`morph_pad.cpp:798`). It follows neither the parameter nor a pick in the node selector or in another window.

The probe cannot see either: window and reference behave alike.

## 2. Members

| Member | Line in `ctl.h` | Kind (S1) | After |
|---|---|---|---|
| `activeEditor_` | 310 | "the" editor | gone |
| `spectrumDisplay_` | 313 | view pointer | slot `spectrum` |
| `sweepIndicator_` | 316 | view pointer | slot `sweep` |
| `dataExchangeReceiver_` | 323 | transport of processor data | controller |
| `localInputFIFO_`, `localOutputFIFO_` | 326-327 | processor data | controller. Every display may read them: `readLatest` consumes nothing (`dsp/include/krate/dsp/primitives/spectrum_fifo.h:100-117`) |
| `cachedSpectrumSampleRate_` | 330 | processor data | controller |
| `spectrumDataAvailable_` | 333 | state of the data | controller; reset in `firstOpen` |
| `editorClosing_` | 336 | guard | controller, with the meaning of D1 |
| `instanceId_` | 342 | processor identity | controller |
| `sharedDisplay_` | 345 | pointer to the processor's display | controller; looked up in `firstOpen` and in each `tick` |
| `dataExchangeActive_`, `fallbackTickCounter_` | 347, 349 | state of the delivery | controller; reset in `lastClose` |
| `tier3Active_`, `tier3Source_` | 353, 355 | state of the fallback | controller; reset in `lastClose` |
| `tier3InputRead_`, `tier3OutputRead_`, `tier3Scratch_` | 356-360 | fallback copy | controller |
| `cachedModOffsets_` | 376 | processor data | controller. No open and no close resets it, and a test relies on that (`T/unit/controller/editor_lifecycle_test.cpp:424-464`) |
| `pendingMeters_`, `pendingMeterSampleRate_` | 388-389 | processor data | controller; `pendingMeters_` reset in `firstOpen`, taken once per `tick` |
| `lastMeterTick_` | 390 | time of the tick | controller; reset in `firstOpen` |
| `bandVisibilityControllers_` | 401 | watcher ×4 | set |
| `expandedVisibilityControllers_` | 407 | watcher ×4 | set, as `BandExpandAnimator` |
| `nodeSelectionControllers_` | 413 | parameter logic ×4 | shared solution, `keepWhileOpen` in `firstOpen` |
| `biasKnobVisibilityControllers_` | 415 | watcher ×4 | set |
| `shapeShadowStorage_` | 423 | mirror of state | controller |
| `dynamicNodeSelectors_` | 432 | view pointer ×4 (expanded strips only) | slots ×4 |
| `morphPads_` | 438 | view pointer ×4 | slots ×4 |
| `sweepVisualizationTimer_` | 444 | timer, 33 ms | gone; the tick of the shared solution |
| `sweepVisualizationController_` | 447 | watcher | set |
| `bandCountDisplayController_` | 453 | watcher | set |
| `crossoverParamObserver_` | 456 | watcher | set |
| `spectrumModeController_` | 462 | watcher | set |
| `crossoverDragBridge_` | 468 | listener without state | controller |
| `lastWindowWidth_`, `lastWindowHeight_` | 474-475 | not used anywhere in `src` or `tests` | not touched by the phase; dead code, reported only |
| `keyboardHandlers_` | 481 | key hook per window | set |
| `midiCCManager_` | 486 | common data | controller |
| `modPanelVisController_` | 494 | watcher | set |
| `accessibilityPrefs_` | 499 | setting of the system | controller; read in `firstOpen` |
| `presetManager_` | 505 | preset manager | controller |
| `updateChecker_` | 508 | update checker | controller; lives to the destructor |
| `updateBannerView_` | 509 | view pointer | shared solution, `banner(editor)` |
| `bulkParamLoad_` | 518 | flag, only written (`ctl.cpp:420`, `:423`) | not touched |

- `FrameInvalidationGuard` (`ctl.h:526-540`, used at `ctl.cpp:421`) hides the frame of `activeEditor_` only. After: `windows_.hideFrames()`.
- The controller is a view listener (`ctl.h:67-72`, `viewWillDelete` `ctl.cpp:1554-1559`) for the four cached selectors only. With slots both go.
- Views without a pointer in the controller: level meters, modulation sliders, `NodeEditorBorder`, compact selectors. They are found by a walk or watch by themselves.
- `VisibilityController` (`vis.h:38`) has no user left. Its `VST3Editor**` would hit the lint, so it goes.
- `CustomCurveEditor` (`views/custom_curve_editor.h`) is made nowhere outside its own files. No description is needed.
- Sub-controllers are made once per window or page by VSTGUI. `BandSubController` gets its editor (`ctl.cpp:1117-1119`). `BitwiseOpController`, `TemporalModeController`, `RingSatFreqModeController` use `WatchedControl`; `FractalModeController` keeps a raw `modeControl_` and never unregisters from it (`sub.h:501-502`). All live as long as one type page. Not a two-window matter.

**Statics (PC5)**, `const` missing on the pointers: `parameter_registration.cpp:378`, `:757`, `:775`, `:784`, `:801`, `:818`, `:831`, `:869`, `:889`, `:895`, `:901`, `:907`, `:913`, `:919`, `:925`; `views/dynamic_node_selector.cpp:170`, `:255`; `views/node_editor_border.cpp:121`. All hold fixed text. `kNodeColors`, `kCategoryColors` (`views/morph_pad.cpp:32`, `:51`), `kBandColors` (`views/spectrum_display.h:215`) and `gModSliderCreator` (`views/mod_slider.h:159`) are `const` already.

## 3. `didOpen` and `willClose`

| `didOpen` | Statement | Goes to |
|---|---|---|
| :1126 | clear `editorClosing_` | `firstOpen` (D1) |
| :1127 | `spectrumDataAvailable_ = false` | `firstOpen` |
| :1128 | `activeEditor_ = editor` | gone |
| :1130-1131 | reset `pendingMeters_`, `lastMeterTick_` | `firstOpen` |
| :1134-1136 | look-up in the bridge | `firstOpen` |
| :1138-1145 | band containers ×4 | `opened`, `watch` on Band Count |
| :1146-1151 | band count: spectrum and `setActiveBandCount` of **every** key handler | `opened`; each window's watcher serves its own spectrum and handler |
| :1154-1160 | crossovers | `opened`, `watch` on three parameters |
| :1162-1163 | spectrum mode | `opened`, `watch` |
| :1165-1175 | expanded strips ×4 | `opened`, `BandExpandAnimator` called by a watcher on Expanded and Band Count. It must know **which** of the two changed: Band Count acts at once, Expanded animates (`exp.cpp:91-105`) |
| :1177-1179 | modulation panel | `opened`, `watch`; needs a "last state" per window, or it asks for a size at every `kChanged` (`vis.h:282`, `:319-320`) |
| :1181-1190 | first size, 1000 × 600, or 830 with the panel | `opened`, with this window's editor |
| :1192-1221 | key handler, escape callback, overlay query, focus drawing | `opened` |
| :1223 | read the accessibility preferences | `firstOpen` |
| :1224-1229 | reduced motion: animations off | `opened`; the watcher must be made with the flag, or its first call animates |
| :1231-1250 | high contrast on frame, spectrum, pads, sweep, selectors | `opened`, this window's slots |
| :1252-1255 | node selection ×4 | `firstOpen`, `keepWhileOpen` |
| :1257-1270 | Bias groups ×4 | `opened`, `watch` with the function rule |
| :1272-1273 | sweep watcher | `opened`, `watch` on five parameters |
| :1275-1276 | timer | gone |
| :1278-1284 | preset browser and save dialog in the frame | `opened` |
| :1286 | `checkForUpdate(false)` | `opened`, or the shared solution if it does it for all plugins; per open as today |
| :1287 | banner `startPolling` | gone, shared solution |

| `willClose` | Statement | Goes to |
|---|---|---|
| :1390 | set `editorClosing_` | `lastClose` (and `terminate()`) |
| :1391 | stop the timer | gone |
| :1392 | `stopAnalysis` | `closing`. The view's destructor also does it (`views/spectrum_display.cpp:43-45`) |
| :1395-1406 | band and expand watchers | gone, the set owns them |
| :1407-1412 | node selection | gone; the shared solution deactivates them at the last close |
| :1413-1418 | Bias watchers | gone |
| :1419-1425 | selectors: listener, `deactivate`, null | gone. Slots empty themselves; the destructor deactivates (`views/dynamic_node_selector.cpp:58`) |
| :1426 | pads: `deactivate`, null | gone; the destructor does it (`views/morph_pad.cpp:100-101`) |
| :1427-1442 | sweep, band count, crossover, mode watchers | gone |
| :1443-1447 | take off the key hook, forget the handler | hook in `closing`, while the frame lives; the handler goes with the set |
| :1448-1451 | panel watcher | gone |
| :1452-1453, :1458 | null the pointers and the editor | gone |
| :1454-1457 | end of delivery and Tier 3 state | `lastClose` |
| :1459 | banner `stopPolling` | gone, shared solution |

| `onEditorTimer` | Statement | Goes to |
|---|---|---|
| :1291-1292 | redraw the sweep indicator | `tickWindow` |
| :1297-1316 | stall counter, look-up, start and end of Tier 3 | `tick` |
| :1317 | `spectrumDataAvailable_ = true` | `tick` |
| :1318-1323 | FIFOs and analysis of the one display | `tickWindow`. The rate is `sharedDisplay_->sampleRate` here, `cachedSpectrumSampleRate_` in the callback: one "rate to use" value in the controller is needed |
| :1325-1346 | copy samples, meters, offsets | `tick` |
| :1348-1351 | modulation sliders | `tickWindow` |
| :1352-1356 | `dt` | `tick`, one value for all windows |
| :1357-1360 | level meters | `tickWindow` |
| :1361 | clear `pendingMeters_` | `tick` takes it into the values of this tick, so every window reads the same |

**`terminate()`** (`ctl.cpp:142-150`) sets the guard, `instanceId_ = 0`, `sharedDisplay_ = nullptr`. `windows_.terminate()` comes first, so that `closing` can still take the key hook off its frame. The tick seam is called after it, with the editor still open (`T/integration/display_delivery_test.cpp:367-380`, `:784-787`), and must do nothing harmful. `updateChecker_` must outlive the banner's poll in the same tests.
**Destructor** (`ctl.cpp:77-91`): the deactivation goes. The destructor itself stays defined in the .cpp, for the `unique_ptr`s of forward-declared types.

`didOpen` uses `editor` without a check (:1188, :1193): a null editor is not a case today.

## 4. Callbacks that capture a view, a frame or a window

| Place | Captures | After |
|---|---|---|
| `ctl.cpp:1074-1076` Presets button | `editor` | `WindowRef`, or the look-up in the frame of the pressed view (second pattern of S2.6) |
| `ctl.cpp:1085-1087` Save button | `editor` | same |
| `ctl.cpp:1213-1214` overlay query | `frame` | `WindowRef` |
| `ctl.cpp:1201` `KeyboardShortcutHandler(this, frame, ...)` | keeps `frame` as a member | owned by the set, hook taken off in `closing`; allowed as an object of one window |
| `ctl.cpp:1147-1151` band count | `this`, walks all handlers | the window's own handler |
| `ctl.cpp:1204-1209` escape | `this` | stays: MIDI learn is common |
| `ctl.cpp:1275-1276` timer | `this` | gone |
| `ctl.cpp:1497`, `:1506`, `:1513` context menu | `this`, `paramId` | stays |
| `exp.cpp:254-256` end of the collapse | `container`, raw | By reading safe today: the animation holds the view (`VG/lib/animation/animator.cpp:205`) and calls the function before it lets go (:228-231). The rule of 4.1 still applies: the function gets the view as its first argument, so the capture can go |
| `ctl.cpp:888` `morphPad->setListener(editor)` | `editor` | stays, the view's own editor |
| `ctl.cpp:1116-1119` `BandSubController(bandIndex, editor)` | `editor` | stays, the sub-controller's own editor |

**Places that use "the" editor or the newest view**

- `ctl.cpp:421` (guard of a state load), `:1348-1351`, `:1357-1360` (timer), `:1144`, `:1172`, `:1179`, `:1264` (`&activeEditor_`).
- `&spectrumDisplay_`: `:1147`, `:1159`, `:1163`, `:1273`; direct at `:836-841`, `:1246`, `:1318-1322`, `:1392`, `:1612-1614`.
- `&sweepIndicator_`: `:1273`; direct at `:1248`, `:1291-1292`.
- `vis.h` and `exp.h` take `VST3Editor**`, `SpectrumDisplay**`, `SweepIndicator**` in every watcher: `vis.h:41`, `:144`, `:164`, `:272`, `:384-404`, `:410-428`, `:434-451`, `:517-544`; `exp.h:75`.

Right already: `findParameter` and `createContextMenu` work on the editor they get (`ctl.cpp:1467-1519`).

## 5. The editor for the probe

**Template** `editor` (`uidesc:516`, 1000 × 830; the window shows 600 of it without the panel).

**Switch containers.** All have `animation-time="0"`.

| Where | Control tag | Templates | Instances |
|---|---|---|---|
| `uidesc:556`, `:567`, `:578`, `:589` | `Band1TabView` to `Band4TabView` = 61455, 61711, 61967, 62223 | 2 (Main, Shape) | 4 |
| `:1316`, in `BandShapeTab` | `Band.DisplayedType`, mapped per band to 61454, 61710, 61966, 62222 | 26 | 4, only while the Shape page is built |
| `:1370`, in `BandExpandedStrip` | the same four tags | 26 | 4, always in the tree (hidden strips) |

- The tab tag has two controls each: the segment button (:554 ...) and a 1 × 1 slider (:555 ...). The type tag also has a 1 × 1 slider beside each switch (:1315, :1369).
- `BandSubController` changes the tags, so `getSwitchControlTag()` must be read from the built container, not from the file.
- `DisplayedType` belongs to a page control **and** is written by `NodeSelectionController` when Selected Node or a node's type changes. For the groups of 3.6, those parameters rule a page too and must not share a group with one.

**Pages that the plugin shows itself**

| Page | Shown by | Mark in the file |
|---|---|---|
| Bands 1 to 4 | Band Count 3843 | 9000 to 9003 (`uidesc:548`, `:559`, `:570`, `:581`) |
| Expanded strips 1 to 4 | Expanded of the band, and Band Count | 9100 to 9103 (`:594`, `:603`, `:612`, `:621`) |
| Modulation panel | 3846 | 9300 (`:668`) |
| Bias group in the expanded header | Displayed Type of the band | the Bias knob (`:1347-1350`) |

All follow parameters, so `pages` stays empty. No action is local to a window but the preset browser, the save dialog and the keys. Actions with an effect on both windows: the crossover drag (`changesOtherWindow`, one edit), a click on a pad's node, the node selector.

**Custom view classes**

| Class | Getters for `describe` | Missing |
|---|---|---|
| `LevelMeterView` | `source()`, `channel(c).peakDb()`, `.rmsDb()`, `clipLatched()`, `windowsReceivedForTest()` (`level_meter_view.h:45-58`) | none; D5 |
| `ModSlider` | `getModulationOffset()`, `getModDestId()` (`mod_slider.h:47`, `:51`), value by `CControl` | none |
| `MorphPad` | nodes, mode, position, node position, line position, type, weight, selection (`morph_pad.h:98-157`) | none needed: `morphDisabled_` is always "fewer than 2 nodes" (`morph_pad.cpp:92`, `:321`) |
| `DynamicNodeSelector` | segments and selection of `CSegmentButton`; visible | none; `getActiveNodeCount` (:97) is private or parameter-based and not needed |
| **`SpectrumDisplay`** | `getNumBands()`, `getCrossoverFrequency(i)`, `isAnalysisActive()`, `outputFIFOForTest()` (`spectrum_display.h:65`, `:75`, `:122`, `:125`) | **view mode (:246), sweep on (:218), sweep intensities (:219)** |
| **`SweepIndicator`** | `isEnabled()` (`sweep_indicator.h:47`) | **falloff, centre, width, intensity (:164-170)** |
| **`NodeEditorBorder`** | none; `getSelectedNodeFromParam` (`node_editor_border.h:68`) reads the parameter, not what is drawn | **`selectedNode_` (:73)** |

`getCrossoverFrequency(i)` answers 20 Hz for a line that the band count hides (`views/spectrum_display.cpp:68-73`): describe `getNumBands()` first.
Shared classes in the tree: `ArcKnob`, `ToggleButton`, `OutlineActionButton` ×2, the Check for Updates button, the version label, `UpdateBannerView`, the zoom menu, the preset browser, the save dialog. Their text comes from `editor_windows_describe.h`.
Not in a snapshot: the drawn curve. It lives in the display's analyzers, which run on the display's own timer (`views/spectrum_display.cpp:153-170`), not on the tick.

**How processor data arrives**

| Way | Call in a test |
|---|---|
| Block: samples, offsets, meters | `onDataExchangeBlocksReceived(0, 1, &deb, false)` with a `SpectrumBlock`, then `tickEditorTimerForTest()` (`T/unit/controller/editor_screenshot_test.cpp:113-136`, `editor_lifecycle_test.cpp:561-576`). `numSamples` must be 1 to the maximum, and `meters.numSamples` above 0 |
| The same through a message | `notify` with the fallback's message (`ctl.cpp:1631`); same path, no hook of its own needed |
| Sweep position, a read-only output parameter | `setParamNormalized(kSweepModulatedFrequencyOutputId, v)` (0x0F80) and `triggerDeferedUpdates()`. The indicator and the band intensities move only with Sweep on. The probe's parameter events cover writable parameters, so this is a delivery |
| Tier 3 | a live processor in the bridge, its ID in the state, 10 ticks without a block. Not for the probe (D9); `Disrumpo_SecondWindowKeepsTheData` may use it |
| `kLatencyOutputId` (0x0F82) | moves no view |

Modulation offsets need a Main page: with the tree not attached, step the tab containers first (`editor_lifecycle_test.cpp:433-438`).

**Untagged views that an FR names:** none for Disrumpo.

**Controls that no event moves** (candidates for `exclusions`, with what they show)

- Zero-size marks: 9000 to 9003, 9100 to 9103, 9300. They have a tag without a parameter and show nothing.
- `ZoomMenu`, Presets, Save, Check for Updates, `VersionLabel` (`uidesc:520-525`): fixed text. `UpdateBanner` (:907) moves only when an update was found. Question for all plugins, not of Disrumpo alone.
- 4 × the node selector and pad of a strip move with Active Nodes, Selected Node, Morph X and Y: no exclusion. The compact selector needs the Shape page and more than one node.

**Notes for the hooks**

- After an open, call `triggerDeferedUpdates()` once: band containers, strips, panel, Bias groups and mode get their first state from deferred updates (`vis.h:158`, `:177`, `:283`; `exp.cpp:45`; D2).
- The expanded strips animate. Expand shows the strip at once; collapse hides it in the animation's end (`exp.cpp:205-267`), which needs a timer and a message loop. In a run without one the strip stays visible in window and reference alike. No comparison may pump messages for one and not for the other.
- `HeadlessEditor` (`T/test_support/headless_editor.h`) has no plug frame. `Disrumpo_ModPanelInEveryWindow` needs one `StubPlugFrame` per editor, as `editor_lifecycle_test.cpp:228-240` does.

**Seams.** `tickEditorTimerForTest` (`ctl.h:194`) runs the whole timer body. None is missing. `spectrumDisplayForTest` (:197) and `cachedNodeSelectorsForTest` (:191) answer for the newest window; a test finds the views of a certain window through its frame, as `editor_lifecycle_test.cpp:996-998` does.

## 6. Tests that touch what moves

There is no `T/presentation/` folder. No test names `activeEditor_`, `editorClosing_`, `updateBannerView_` or a watcher member.

| Test | Uses | Effect |
|---|---|---|
| `T/unit/keyboard_shortcut_test.cpp:17`, `:202-218` | `visibility_controllers.h`, `BandCountDisplayController` | edit: fixture around `EditorWindows`; assertions stay (plan 4.3) |
| `T/unit/controller/editor_screenshot_test.cpp:16`, `:165`, `:237` | `visibility_controllers.h`, `ModPanelToggleController::kBaseHeight` | stays, if that header still exists and gives the alias |
| same, `:113-136` | delivery, tick seam | stays |
| `T/unit/menu_items_test.cpp:16` | `sub_controllers.h` | stays |
| `T/unit/controller/editor_lifecycle_test.cpp:89`, `:96`, `:325`, `:353` | `cachedNodeSelectorsForTest` | stays. :325 and :353 want an empty list with no window: the seam must give that without a set |
| same, `:441-466` | delivery before the first open, reopen, tick, `spectrumDisplayForTest` | stays only with D1 |
| same, `:516-531`, `:576`, `:604`, `:631-636`, `:713` | tick, spectrum seam | stays |
| same, `:161-182` | dependents after three rounds | stays |
| same, `:939-979`, `:983-1027` | keys and crossover drag in two windows | stays; guards the move of the key handlers and of the bridge |
| `T/integration/display_delivery_test.cpp:200`, `:232-274`, `:446-466`, `:746-748`, `:786` | tick, `spectrumDisplayForTest`, `isDataExchangeDeliveringForTest` | stays |
| same, `:335-361` | delivery without an editor | stays only with D1 |
| same, `:367-380`, `:780-790` | `terminate()` before the close, tick after it | stays; part 3, `terminate()` |
| `T/integration/data_exchange_spectrum_test.cpp:319-376`, `:636`, `:735` | delivery without an editor, `isSpectrumDataAvailable`, `getLocal*FIFO` | stays only with D1 |
| `T/unit/controller/preset_browser_load_test.cpp:206`, `preset_state_paths_test.cpp:50`, `editor_lifecycle_test.cpp:1040` | `presetManagerForTest` | stays |

Names in comments only: `T/unit/visibility_test.cpp:7`, `T/integration/expand_collapse_test.cpp:219`, `:268`, `T/unit/controller/node_proxy_wiring_test.cpp:5`, `editor_lifecycle_test.cpp:6`, `:167`, `:218-219`, `:297`, `T/CMakeLists.txt:109`.

## 7. For W27

- **Parameter 3841, Output Gain** (`uidesc:45`): `ArcKnob` at `:534`, inside the container at `:530` (no `visible` attribute), inside the header at `:517`, inside the root `editor` at `:516`. No container around it is hidden, and no switch container is around it. Holds.
- The update banner (`:907`, 0,0, 1000 × 60) covers the header, with this knob, when an update is announced.
- **`attachTree` on three systems: by reading, yes.** Disrumpo's own screenshot cases attach the tree by hand and turn a page by the parameter alone (`T/unit/controller/editor_screenshot_test.cpp:158-160`, `:230-232`, `:253-256`); they are hidden (`[.]`), so CI does not run them. Iterum (`plugins/iterum/tests/unit/vst/editor_panels_test.cpp:133-142`) and Membrum (`plugins/membrum/tests/unit/controller/test_audit_ui_controller_batch.cpp:294-300`) do the same in cases of every push.
  No view of Disrumpo overrides `attached` or `removed`, and no file in `views/` has code for one system only (the one `#ifdef _WIN32` of the controller folder is `ctl.cpp:67`). macOS and Linux stay PENDING-CI. The wiring of Ruinae's rig is not needed for Disrumpo.
- With the tree attached, `positionContainerForBand` finds a parent and keeps a strip inside 960 (`exp.cpp:191-194`): strips of bands 3 and 4 then stand at 270 instead of 480 and 720. Attached and not attached trees must not be compared with each other.
