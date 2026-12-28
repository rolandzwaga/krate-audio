# Base check: shared code, SDK, lints (T012)

Read at `81ecb13c3`. Read only: nothing was built, no test and no lint was run. What a test would show is said as "by reading".

Between the commit of the plan (`239cb3cb0`) and this base, `git diff --stat` shows changes in the checked folders only in `plugins/shared/src/presentation/helper`, the presentation tests and probes, `plugins/shared/CMakeLists.txt` (+1 line),
`plugins/shared/tests/CMakeLists.txt`, `presentation_schema.cpp` of Seraphis and Profundum (one line each), `demo-ci.yml` and `tools/hooks/guard-pre-pr.js`. None of them holds a fact of this list. Where a line number of the plan is off, it was already off when the plan was written.

Short names: `SH` = `plugins/shared/src/ui`; `TH` = `tests/test_helpers`; `VG` = `extern/vst3sdk/vstgui4/vstgui`; `vst3editor.cpp` = `VG/plugin-bindings/vst3editor.cpp`; `C/<p>` = `plugins/<p>/src/controller`.

**Result: no CONTRADICTION.** Twelve differences that later tasks need, E1 to E12, are in part 10.

## 1. `SH` and the watchers (FR-001 to FR-011, FR-031; plan 3.1 to 3.5)

| Source | Claim | Now |
|---|---|---|
| Plan 3.4 | `of()` makes `Views{}` and moves it in (:29) | holds, at `per_editor_views.h:31`; `of()` is :28-33 |
| Plan 3.4 | `newest`, `newestEditor` at :43-46 | holds. "Newest" is the set that was **made** last, not the window that opened last (`:43`, `:45`: `entries_.back()`) |
| Plan 3.4 | `emplace_back` | possible after `Entry` (:66-69) gets a constructor or a C++20 aggregate `emplace_back`; see E12 |
| Plan 3.4 | `take()` by `std::list::splice` | possible: the member is a `std::list` (:70). `take` does not exist yet |
| Plan 3.3 | `forEach` over ids | needed: today's `forEach` (:54-63) walks the live list and does not survive a removal inside |
| FR-007, plan 3.3 | `WatchedControl` (`watched_control.h:24-62`) | holds, :24-60. `watch()` (:34-39) does not test for null. The class is neither copied nor moved |
| FR-002, plan 3.1 | `CachedViewRegistry::track`, :28-130, limit 128 | holds, `C/ruinae/cached_view_registry.h`: class :32-130, limit :91 |
| FR-009 | `onPollTimer` is private, interval 500 ms | holds, `update_banner_view.h:222-232`, :54. No `pollForTest` yet |
| FR-009 | A found update appears in every window at its next poll | holds by reading: `hasResult()` stays true (:223), nothing is consumed by the first banner |
| FR-009 | A dismissal in one window hides the others at their next poll | holds by reading: `isVersionDismissed` is asked at every poll (:227), else `hideBanner()` (:229-230) |
| Plan 3.5 | `createSharedEditorView(..., UpdateBannerView*&)` | holds, :434-437 |
| FR-031, plan 3.5 | `oscillator_type_selector.h` :395-400, :701-749, static :1037 | holds: destructor :395-400, `openPopup` :701-727, `closePopup` :729-749, static :1037 |
| FR-031, plan 3.5 | `lfo_shape_selector.h` :330, :626-670, static :944 | holds: destructor :327-332, `openPopup` :626-649, `closePopup` :651-671, static :944 |
| Plan 3.5 | A selector without a frame opens nothing, as today | holds; today it first closes the popup of the other instance (:705-706 and :630-631), then asks for the frame |
| Plan 3.5 | The present selector tests attach by hand | holds: `test_oscillator_type_selector.cpp:289` (also :323), `test_lfo_shape_selector.cpp:226` (also :260) |
| Plan 3.5 | `plugins/shared/CMakeLists.txt:101` | holds: `src/ui/per_editor_views.h`. `watched_control.h` is not in that list |
| FR-006 | Iterum: `new X(...)` into an `IPtr`, :888-948 | holds, `C/iterum/controller.cpp` :888, :897, :906, :914, :930, :936, :942, :948. The ninth, `tapEditorBridge_` (:970), uses `owned` and does not leak |
| FR-006 | Disrumpo: the same, :1143-1272 | holds at :1143, :1146, :1163, :1171, :1179, :1253, :1263, :1272. **`crossoverParamObserver_` (:1159) uses `Steinberg::owned`** and does not leak (E1) |
| FR-006 | `IPtr::operator=(I*)` adds a reference | holds, `pluginterfaces/base/smartpointer.h:159-170`; `owned()` :240-244 |
| FR-006 | Classes that hold `VST3Editor**`, `SpectrumDisplay**`, `SweepIndicator**` | holds, list in part 8 |
| Plan 3.2 | `TapEditorParamBridge` is the model | holds, `C/iterum/tap_editor_param_bridge.h:26-85`: `addRef` and `addDependent` per parameter, the flag first in `update`, only `kChanged` |
| Plan 3.2 | Three classes watch more than one parameter | holds: `CompoundVisibilityController` (`C/iterum/visibility_controller.h:326`), `AnimatedExpandController` (`C/disrumpo/animated_expand_controller.h:39`, :46), the bridge. **More in Disrumpo:** `CrossoverParamObserver` (`visibility_controllers.h:410-428`), `NodeSelectionController` (:459-509), `SweepVisualizationController` (:517-544) |
| Plan 3.2 | `deferUpdate()` in the constructor | holds, `C/iterum/visibility_controller.h:56` |
| FR-008 | Three private guards: Iterum :268, Disrumpo :526, Ruinae :496 | holds, each `controller.h`. Used once each: `C/iterum/controller.cpp:287`, `C/disrumpo/controller.cpp:421`, `C/ruinae/controller.cpp:360`, always with `activeEditor_` |
| PC4 | `requestViewRefresh` is the only call from another thread | holds, `C/membrum/controller_view_sync.cpp:81-95` (comment :73), thread id :83. `uiThreadId_` is a plain `std::thread::id` (`controller.h:323`) |
| PC4 | Disrumpo's data callback is on the UI thread | holds, `queueOpened` `C/disrumpo/controller.cpp:1574-1580`; `editorClosing_` is tested at :1593 and :1629 |

## 2. The order of calls in VSTGUI and the SDK (FR-001, FR-004, FR-005, FR-010, FR-059)

| Source | Claim | Now |
|---|---|---|
| FR-001 | Views are built in `enableEditing`, before `didOpen` (:1330, :1365) | holds, `vst3editor.cpp:1330`, :1365; the frame is made at :1307, so it exists while `createCustomView` runs |
| FR-004, PC2 | A failed `open`: frame deleted, no `didOpen` (:1330-1335) | holds |
| FR-004 | A failed `open`: no `willClose` | `open` itself calls none. **But a host that then removes the view does cause one** (E2): `VSTGUIEditor::attached` drops the false of `open` (`public.sdk/source/vst/vstguieditor.cpp:169-179`), `removed()` always calls `close()` (:183-190), and `close()` always calls `willClose` (`vst3editor.cpp:1377-1378`), with a null frame. It changes nothing for other windows under FR-004's first sentence |
| Plan 3.3 | The frame and its views live in `willClose` (:1372-1378) | holds: `willClose` :1378, parameter listeners :1380-1383, `removeAll` :1408, frame closed :1409-1418 |
| PC1, FR-010 | Frame and parent are set in `CView::attached` | holds, `VG/lib/cview.cpp:446-464` (parent :451, frame :452); `getFrame` :1137 |
| Plan 3.1 | `beforeDelete` asserts that no listener is left (:240-247) | holds, `cview.cpp:240-248`. Unregistering inside the call is safe: `DispatchList::remove` marks the entry (`VG/lib/dispatchlist.h:105-106`) and `postForEach` erases it |
| Plan 3.1 | `ViewListenerAdapter` | holds, `VG/lib/iviewlistener.h:83`; `registerViewListener` `VG/lib/cview.h:403` |
| PC1 | `CViewContainer::isChild(view, true)` searches all levels (`cviewcontainer.h:76`) | holds, body `cviewcontainer.cpp:621-646`. **It takes a non-const `CView*`** (E3) |
| Plan 3.5 | `getChildViewsOfType<T>(list, true)` | holds, `cviewcontainer.h:100`, :315-333 |
| FR-059 | `CFrame::open` returns before it attaches (:206-209) | holds, `VG/lib/cframe.cpp:206-209` |
| PC2 | A listener on the frame sees its death | holds, with a limit: `CFrame::beforeDelete` (`cframe.cpp:142-185`) deletes the frame's own data (:181-182) **before** the listeners run (E4). The child views are gone by then (:151) |
| FR-059 | `UIViewSwitchContainer` stays empty until attached (:166-172) | holds, `VG/uidescription/uiviewswitchcontainer.cpp:166-173` |
| Plan 3.6 | `valueChanged`: `min(int(norm * count), count - 1)` | holds, :273-282 (formula :275-276) |
| Plan 3.6 | `switchContainerAttached` :243-259, `getSwitchControlTag` h:97, `setAnimationTime` | holds; `getController()` is public (h:24), `setCurrentViewIndex` h:27, `setAnimationTime` h:30 |
| Plan 3.6 | `attachTree` after which the pages follow by themselves | holds by reading for a **fresh** tree only (E5) |
| Plan 3.3 | `CVSTGUITimer` with a function (`cvstguitimer.h:22`) | holds |
| FR-005 | Without a run loop on Linux there is no timer | true of the platform timer only. The `CVSTGUITimer` object always exists (`cvstguitimer.cpp:59-73`) (E6) |
| Plan 3.6 | An option menu needs the platform frame (`coptionmenu.cpp:540`) | holds. Without a frame `popup` returns false (:529-530); **in a hand-attached tree it dereferences null** (E7) |
| FR-012 | `countDependencies` (`updatehandler.h:115`) | holds |
| FR-006 | An update already queued can be ignored | holds by reading: `removeDependent` (`updatehandler.cpp:236-350`) also takes the dependent out of a running update (:245-257) |
| FR-059 | 19 switch containers: Ruinae 10, Disrumpo 6, Iterum, Gradus, Membrum 1 each | holds; 0 in the other four |

## 3. `TH` and the snapshot (FR-004, FR-040 to FR-049; plan 3.6)

| Source | Claim | Now |
|---|---|---|
| FR-040, plan 3.6 | `ProbeEditor`, `preset_browser_probe.h:55-85` | holds, :58-85. It derives from `VST3Editor`, not `KrateVST3Editor`, so the zoom control gets no editor (`SH/zoom_control_view.h:167`: `dynamic_cast` answers null) |
| Plan 3.6 | `press(CView&)` | holds, `preset_browser_probe.h:131-134` |
| FR-004 | `terminate_with_editor_open_probe.h` | holds, `terminateControllerWithEditorOpen` :52 |
| Plan 3.6 | `ScopedSettingsDirRedirect`, `TempPresetDirs`, `ScopedInMemoryEditorZoomStore`, `ensureVstguiInitialized` | hold: `scoped_settings_dir.h:19-90`, `temp_preset_dirs.h:15`, `editor_zoom_probe.h:53`, `editor_lifecycle_harness.h:63` |
| Plan 3.6 | `last_check_epoch` stops the request | holds: written at `plugins/shared/src/update/update_checker.cpp:265`, 24 h rule at :43 |
| Plan 3.6 | Tooltip attribute | holds: `kCViewTooltipAttribute`, `VG/lib/cview.h:42`; read with `getAttribute` (:279). There is no `getTooltipText` |
| Plan 3.6 | Menu entries: title, checked, enabled | hold, `VG/lib/controls/coptionmenu.h:68`, :70, :77, :254-256 |
| Plan 3.6 | "For a `CTextLabel` or `CParamDisplay`: the text" | `CTextLabel::getText()` holds (`ctextlabel.h:32`). **A plain `CParamDisplay` has no getter for its text** (E8) |
| Plan 3.6 | The tests that attach a tree or step pages | hold: `plugins/iterum/tests/unit/vst/editor_panels_test.cpp:134-143`; `plugins/membrum/tests/unit/controller/test_audit_ui_controller_batch.cpp:294-300`. Ruinae has a third way, listeners bound by hand: `plugins/ruinae/tests/unit/controller/view_lifecycle_rig.h:249-279` |
| PC8 | Getters of custom views, four examples | hold: `C/disrumpo/views/morph_pad.h:98-150`, `C/innexus/views/memory_slot_status_view.h:27`, `plugins/gradus/src/ui/pin_flag_strip.h:45`, :62, `SH/category_tab_bar.h:26` |
| FR-049 | The present two-window tests | `editor_windows_test.cpp` exists for Seraphis and Profundum, both in `tests/CMakeLists.txt:16`. Those of Disrumpo and Gradus are in the reports of T017 and T014 |
| FR-049, FR-030 | `Seraphis_SlotBarShowsTheSelectedSlot`, :198-205 | holds |

## 4. Tools and workflows (FR-049 to FR-055; plan 3.7, 3.8)

| Source | Claim | Now |
|---|---|---|
| PC6, plan 3.8 | Rule 2 at `lint-plugin-editor-baseline.js:158-163` | the rule is as described, at :147-158: `startPolling(` :153, `stopPolling(` :154 |
| FR-053 | Rule 9 is free | holds: rules 1 to 8 in the header :19-46; self-test :202-274; walk :281-286 |
| Plan 3.7 | `lint-process-allocation-probe.js` as the shape | holds: `codeOnly` :45-87, `--self-test`, exit 0, 1, 2. **Its walk (:102-109) does not ask for a `CMakeLists.txt`**, FR-050 does |
| FR-054, plan 3.7 | Job `generated-artifacts`, `submodules: false` (`ci.yml:174-182`) | holds, :174, :181; the editor lint is the step :233-236. The job runs **Node 20** (:186) |
| FR-054 | `guard-ci-gates.js`, `lint-gate-mirrors-ci.js` | hold: `tools/hooks/guard-ci-gates.js:58-61`; the mirror lint reads `node tools/lint-*.js [--flags]` (:41), so the new name fits |
| FR-049 | Valgrind: `[lifecycle]` of nine programs in turn, one step of 60 min | holds, `valgrind-nightly.yml:152-169`, :155; 50 to 80 times native :6. It runs with `--leak-check=no` (:165) |
| FR-049 | Full suites under AddressSanitizer every night | holds for the new cases while they carry none of the tags that the lane leaves out: `[performance]`, `[perf]`, `[benchmark]`, `[long]`, `[wallclock]` (`tools/ci-test-shard.js:130`). It runs only after a change (`sanitizers-nightly.yml`, job `check-activity`), and with `detect_leaks=0` (`ci.yml:1829`) (E9) |
| FR-050, FR-051, FR-068 | The new lint, its baseline and `two_window_check` do not exist | holds |

## 5. Documents (FR-056 to FR-058)

| Source | Claim | Now |
|---|---|---|
| FR-056 | Root `CLAUDE.md:155` | holds, :155-159; the polling words of PC6 are :141-143 |
| FR-056 | `THREAD-SAFETY.md`, two sections | hold, `.claude/skills/vst-guide/THREAD-SAFETY.md:135` and :222; `activeEditor_` at :148, :176, :227, :270 |
| FR-056 | Pitfall 11 of `PITFALLS.md` | holds, :410-440: three-point clearing. It does not name `activeEditor_` |
| FR-056 | Seraphis "Teardown discipline", Profundum "Sync timer" | hold, `plugins/seraphis/CLAUDE.md:209-217`, `plugins/profundum/CLAUDE.md:115-117` |
| FR-056 | No other document teaches the old form | **one more does**: `.claude/skills/code-review/VST-REVIEW.md:35` (`activeEditor_ = nullptr`) (E10) |
| FR-057 | `[Unreleased]` in each changelog | holds, line 8 of all nine `plugins/<p>/CHANGELOG.md` |
| FR-058 | `specs/krate-demo-phase20/plan.md:585` names a thing that goes | holds: "The editor has one active-editor pointer" |

## 6. Seraphis and Profundum (FR-030)

| Claim | Now |
|---|---|
| Raw pointers in `EditorViews` | holds, `C/seraphis/controller.h:480-489`, `C/profundum/controller.h:441-452` |
| `editorOpenCount_` | holds, Seraphis only: `controller.h:470`, `controller.cpp:210`, :460-465, :502-511. `stopPolling` :482, `forget` :486 |
| `stopEditorSyncTimer` | holds, Profundum only: `controller.h:400`, `controller.cpp:1092`, called at :188 and in `willClose`; timer `controller.h:454` |
| `setSelectedSlot` :595-608 | holds, :595-610; the member is `controller.h:500` |
| `owner_->selectedSlot()` in `edit_sub_controller.cpp:160`, :173, :190 | holds. **:162 and :191 also use `owner_->blendSourceSlot()`**, which is made from the same member (`C/seraphis/controller.h:232`) (E11) |
| `processor.cpp:4123-4126` | holds, `plugins/seraphis/src/processor/processor.cpp:4123-4127` |
| Page and tab of Profundum | `activePage_`, `activeTab_` `controller.h:458-459`. In an ON build the opening and the close of the newest editor set both to 0; that is inside `KRATE_PRESENTATION_API` |

More on both is in the reports of T019.

## 7. FR-046: the statics

The search covered 261 files: `plugins/<p>/src/{controller,ui,update}` of nine plugins and `plugins/shared/src/{ui,display,midi,platform,preset,update}`, once with a pattern search and once with a small scan that knows scopes. Both agree. Limit: a static made by an SDK macro is not seen. Disrumpo, Ruinae and Innexus have no `src/ui`.

| Below `plugins/shared/src/` | Now |
|---|---|
| `ui/editor_zoom_store.cpp:25`, :30 | holds |
| `ui/x11_frame_lifecycle.cpp:23` | holds |
| `ui/host_run_loop_bridge.cpp:118` | holds: `static const auto`, a constant handle to an object that changes |
| `display/shared_display_bridge.cpp:11` | holds |
| `preset/preset_manager.cpp:96` | holds |
| `update/libcurl_fetch.cpp:72`, :73 | holds |
| The two of FR-031 | hold, part 1 |
| Any other static or namespace-scope variable that can change | **none**, apart from the 19 arrays below |
| FR-055: seven test counters, `presentation/helper/presentation_test_seams.cpp:17-47` | holds: :17, :22, :27, :32, :37, :42, :47. Nothing else in `parameters`, `processor`, `presentation` but two constant `iid` |

**The 19 arrays without the second `const` (PC5): the count holds.**

| File | Line and symbol |
|---|---|
| `C/disrumpo/parameter_registration.cpp` (15) | :378 `pointNames`, :757 `activeNodesParamNames`, :775 `morphSmoothingNames`, :784 `morphXLinkNames`, :801 `morphYLinkNames`, :818 `selectedNodeNames`, :831 `displayedTypeNames`, :869 `bandTabViewNames`, :889 `nodeTypeNames` (two dimensions), :895 `nodeDriveNames`, :901 `nodeMixNames`, :907 `nodeToneNames`, :913 `nodeBiasNames`, :919 `nodeFoldsNames`, :925 `nodeBitDepthNames` |
| `C/disrumpo/views/dynamic_node_selector.cpp` (2) | :170 `nodeLabels`, :255 `nodeNames` |
| `C/disrumpo/views/node_editor_border.cpp` (1) | :121 `nodeLabels` |
| `C/innexus/views/confidence_indicator_view.cpp` (1) | :65 `noteNames` |

`static constexpr const char* x[]` is constant and is no hit.

## 8. For the lint (T086, T101)

**W1: VSTGUI view types** (everything below `VG/lib`, `VG/uidescription`, `VG/plugin-bindings` that derives from `CView`):

`CView`, `CViewContainer`, `CFrame`, `CControl`, `CDataBrowser`, `CExternalView`, `CExternalControl`, `CGradientView`, `CLayeredViewContainer`, `CAutoAnimation`, `COnOffButton`, `CCheckBox`, `CKickButton`, `CTextButton`, `CColorChooser`, `CFontChooser`, `CKnobBase`, `CKnob`, `CAnimKnob`,
`CListControl`, `CMovieBitmap`, `CMovieButton`, `COptionMenu`, `CParamDisplay`, `CScrollbar`, `CSearchTextEdit`, `CSegmentButton`, `CSliderBase`, `CSlider`, `CVerticalSlider`, `CHorizontalSlider`, `CSpecialDigit`, `CSplashScreen`, `CAnimationSplashScreen`, `CSwitchBase`,
`CVerticalSwitch`, `CHorizontalSwitch`, `CRockerSwitch`, `CTextEdit`, `CTextLabel`, `CMultiLineTextLabel`, `CVuMeter`, `CXYPad`, `COpenGLView`, `CAutoLayoutContainerView`, `CRowColumnView`, `CScrollView`, `CShadowViewContainer`, `CSplitView`, `CTabView`, `UIViewSwitchContainer`.

Only with live editing: `UIColorSlider`, `UICrossLines`, `UIEditView`, `UIOverlayView`.

**W1: editor types:** `VST3Editor` (`vst3editor.h:106`), `AspectRatioVST3Editor` (:232), `VSTGUIEditor` (`public.sdk/source/vst/vstguieditor.h:36`), `EditorView` (`public.sdk/source/vst/vsteditcontroller.h:120`), `VSTGUIEditorInterface` (`VG/lib/cframe.h:296`), `AEffGUIEditor`. `KrateVST3Editor` (`SH/krate_vst3_editor.h:38`) comes from the closure over `plugins/`.

**W2: base types from the SDK:** `CVSTGUITimer`, `IControlListener`, `IController` (derives from it, `VG/uidescription/icontroller.h:19`), `DelegationController`, `UIDescriptionViewSwitchController`, `GroupController`, `PadController`, `IDependent`, `FObject`.

**W3: hits today**

| File | Lines |
|---|---|
| `C/disrumpo/animated_expand_controller.h`, `.cpp` | `VST3Editor**` h:38, :75; cpp:22 |
| `C/disrumpo/visibility_controllers.h` | `VST3Editor**` :41, :129, :144, :164, :253, :272, :373; `SpectrumDisplay**`, `SweepIndicator**` :389, :400, :415, :425, :437, :448, :521, :522, :536, :537 |
| `C/disrumpo/visibility_controllers.cpp` | :25, :73, :125, :540, :541 |
| `C/iterum/visibility_controller.h` | `VST3Editor**` :41, :160, :184, :205, :307, :329, :434 |
| `SH/update_banner_view.h` | `UpdateBannerView*&` :437. It stays until no plugin uses that form (plan 3.5), so its baseline entry stays as long |
| Ruinae, templates | `C/ruinae/cached_view_registry.h:47` (`T**`), `C/ruinae/controller.h:264` (`T*&`): the lint sees the letter `T`, not a view type |

Not members or parameters, so outside plan 3.7 although inside FR-050's "anywhere in UI code": the local `ADSRDisplay** displayPtr` (`C/ruinae/controller_adsr.cpp:25`) and the loop references `C/profundum/controller.cpp:938`, `C/seraphis/controller.cpp:616`. T086 decides; the first goes with Ruinae's change anyway. `C/disrumpo/visibility_controllers.cpp:695` is a `Parameter*&`, no view.

**W6: uses of `newest()` and `newestEditor()`**

| Place | Allowed by the rule? |
|---|---|
| `C/seraphis/controller.cpp:529` | yes, inside the macro |
| `C/seraphis/controller.cpp:554`, `C/seraphis/controller.h:271` | yes, `presetBrowserForTest`, `macroRingsForTest` |
| `C/seraphis/controller.h:246`, :249 | **hit**: `cloudView()`, `drawer()` |
| `C/profundum/controller.cpp:125`, :136 | yes, inside the macro |
| `C/profundum/controller.cpp:1019`, :1063 | yes, inside the macro |
| `C/profundum/controller.cpp:1072`, `controller.h:261`, :332 | yes, `...ForTest` |
| `C/profundum/controller.h:248` | **hit**: the function `newestEditor()` of the controller itself. Plan 3.7 excepts the two functions of the shared files only |
| `plugins/profundum/src/ui/presentation_adapter.cpp:70` | yes, the whole file is inside the macro (:7 to :76) |

## 9. Consumers and names

| What | Who |
|---|---|
| `per_editor_views.h` | `controller.h` of Disrumpo (:32, :481), Gradus (:12, :245), Profundum (:43, :452), Seraphis (:32, :489); `plugins/shared/CMakeLists.txt:101`. No test and no app includes it directly |
| `update_banner_view.h`, plugins | `C/<p>/controller.cpp` of all nine; also Seraphis `presentation_schema.cpp`; Innexus `controller_adsr.cpp`, `controller_state.cpp`, `controller_view_sync.cpp`; Profundum `controller.h`; Ruinae `controller_presets.cpp` |
| `update_banner_view.h`, tests | Gradus `unit/ui/update_check_test.cpp`; Membrum `unit/controller/update_check_test.cpp`; Profundum `unit/controller/editor_layout_test.cpp`, `unit/presentation/presentation_oracle.cpp`; Seraphis `unit/presentation/presentation_oracle.cpp`, `presentation_schema_test.cpp`; `TH/shared_editor_views_probe.h`, `TH/terminate_with_editor_open_probe.h` |
| `createSharedEditorView` (nine callers) | `C/<p>/controller.cpp`: Disrumpo :1092, Gradus :322, Innexus :1035, Iterum :801, Membrum :735, Profundum :958, Seraphis :401, Vorago :298; Ruinae `controller_presets.cpp:245` |
| The two pickers | Ruinae (`resources/editor.uidesc`, `src/entry.cpp`, `editor_screenshot_test.cpp`; the oscillator one also `view_lifecycle_rig.h`), the two shared tests. The oscillator one also in `tools/control_testbench` (`resources/testbench.uidesc`, `src/control_registry.cpp`, `src/mocks/plugin_ids.h`) |
| `apps/` | uses none of these |

**None of the planned names exists** in `plugins`, `dsp`, `tests`, `tools`, `apps`, `.github` or `.claude`: `ViewSlot`, `WindowWatcher`, `ParameterLogic`, `EditorWindows` and every `EditorWindows...` type of plan 3.6, `WindowRef`, `InvalidationGuard`, `ProbeWindow`, `checkEditorWindows`, `checkEditorWindowsShort`, `checkTwoInstances`,
`describeSharedView`, `attachTree`, `hideFrames`, `tickForTest`, `pollForTest`, `KRATE_EDITOR_WINDOWS_TEST_COUNT`, `editor-window-ok`. No file of plan 3.1 to 3.3, 3.6, 3.7, 3.9 or correction 7 exists.

The same words elsewhere, without a clash:

| Word | Where |
|---|---|
| `Hooks` | aliases in the block-rate tests of the plugins, in their own namespaces; the planned one is nested |
| `Window` | `class Window` in Seraphis `editor_windows_test.cpp:51` (anonymous namespace); a forward declaration in `apps/krate-demo/host/src/editor_window.h:37` |
| `windowOf` | free functions in `dsp/tests/unit/systems/seraphis_engine_test.cpp:3597` and Profundum `state_restore_render_test.cpp:94` |
| `EditorViews` | nested in the controllers of Seraphis and Profundum; both may stay |
| `WindowRef` | a comment of the SDK (`pluginterfaces/gui/iplugview.h:64`) names the macOS type of that name. Inside `Krate::Plugins` ours is found first; keep it out of the global namespace and use no `using namespace Krate::Plugins` next to it |

## 10. Differences that later tasks must know

| # | Difference | For |
|---|---|---|
| E1 | Of Disrumpo's watchers, `crossoverParamObserver_` does not leak today, nor does Iterum's tap editor bridge. A leak count before the fix must leave these two out | named leak cases of Iterum and Disrumpo; changelogs |
| E2 | After a failed `open` a host can cause a `willClose` without a `didOpen`, with `getFrame()` null. The case for unpaired calls should do that. On Linux with Wayland `open` can also fail **after** the views were built, with the frame alive (`vst3editor.cpp:1341-1342`): then the set has views and lives until `willClose` | T052, tests of FR-004 |
| E3 | `isChild` wants `CView*`; `windowOf(const CView*)` needs a `const_cast` or another signature. The frame is no child of itself, so a frame as argument needs its own test | T052 |
| E4 | The listener on the frame (PC2) may only mark the set dead and unregister itself. A `CFrame` function called there works on deleted data | T052 |
| E5 | `currentViewIndex` is not reset by `attached`, which empties the container; `setCurrentViewIndex` with the same index then does nothing (`uiviewswitchcontainer.cpp:44`). A container that was stepped first and attached later stays empty. `attachTree` must run on a tree that was never stepped | T081 |
| E6 | On bare Linux the pointer of a `CVSTGUITimer` is not null although nothing fires. `hasTimerForTest()` must not be read as "a timer runs" | T052, SC-004 |
| E7 | No action or popup of the probe may open an option menu in a tree prepared with `attachTree`: it would crash, not fail | T080 to T085 |
| E8 | The text of a plain `CParamDisplay` is made in `draw()` (`cparamdisplay.cpp:180-192`) from the value and a protected function (h:131). VST3Editor sets that function for a control with a parameter (`vst3editor.cpp:144-146`). A probe reaches it through a derived helper that names the member, or compares value and `getParamStringByValue` | T080 |
| E9 | No nightly run looks for leaks: Valgrind has `--leak-check=no`, AddressSanitizer `detect_leaks=0`. FR-006 is proved only by the counters of `shared_tests` | SC-004, `compliance.md` |
| E10 | `VST-REVIEW.md:35` of the code-review skill teaches `activeEditor_`. It is not in FR-056 and not in the file list of the phase; the main loop decides | T241 |
| E11 | `blendSourceSlot()` must follow the slot of the window too, not only the three calls that FR-030 names | the Seraphis tasks |
| E12 | `Entry` is an aggregate. `emplace_back(editor)` on it needs C++20 parenthesised aggregate initialisation, which not every Clang has (not checked here for the CI versions); a constructor is the safe form. `Views` must then be built in place, not from a temporary | T052 |

Not read here: the view classes one by one for getters (PC8) and the present two-window tests of Disrumpo and Gradus; both belong to T013 to T019.
