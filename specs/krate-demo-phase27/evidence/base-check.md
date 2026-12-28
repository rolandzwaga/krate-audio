# Krate Demo Phase 27: base check, joined (T020; FR-062)

Phase base: `81ecb13c3`. Joined from the ten files in `base-check/` (T012 to T019). Those files hold the proof with file and line; this one holds every **difference** and what it changes. A claim that is not here holds.
All ten parts only read code. Nothing was built or run, so "goes red" is a conclusion from reading. For the join, these were read again in the source: the contradiction, the present tests of part 2, and the lane header of 4.2.

Short names as in `tasks.md`. The id in the first column of part 3 is the one of the part, so `disrumpo D1` is D1 in `base-check/disrumpo.md`.

**Result: ONE CONTRADICTION (part 1). T020 stops there.** Six more points need an answer before a later task (part 2). None of them is marked as a contradiction of an FR.

---

## 1. CONTRADICTION: what Innexus resets at the last close (innexus F8)

| | |
|---|---|
| **FR-023** | "`sharedDisplay_`, `dataExchangeActive_`, `fallbackTickCounter_`, `lastProcessedFrameCounter_` and `staleTickCount_` are data state: advanced once per tick, **reset at last close**" |
| **S1** | Data state is "reset only at first open or last close, **exactly where one window resets it today**". DS7 and the overview say the same: with one window nothing changes |
| **The fact** | `willClose` resets the first **three** (`plugins/innexus/src/controller/controller.cpp:1201-1203`). `lastProcessedFrameCounter_` and `staleTickCount_` are reset at no open and no close. They are written only in the tick (`controller_view_sync.cpp:408`, :431, :432) |
| **What a user can see** | Host idle, displays already cleared, editor closed and opened again. Today the harmonic display shows "No analysis data" (`views/harmonic_display_view.cpp:64-70`). With all five reset, the stale count runs to 3 again, an empty frame is pushed (`controller_view_sync.cpp:406-427`) and the text goes away after about 90 ms (`hasData_`, `harmonic_display_view.cpp:32`) |

**The choices**

- **(a) Reset the three that are reset today.** `lastProcessedFrameCounter_` and `staleTickCount_` stay controller data, advanced once per tick, never reset. Follows S1 and DS7. FR-023 is corrected to name three. **Recommended.**
- **(b) Reset all five,** as FR-023 is worded, and accept the change with one window. S1 and DS7 then need an exception.

No test of the phase tells the two apart, because the probe runs the same code on both sides. So it has to be decided, not found out. It binds T180.

**Ruling: (a).** Reset the three that are reset today; FR-023 is corrected. (main loop, 2026-12-28, under the user's blanket approval of 2026-12-25; the user may overrule.)

---

## 2. Points that need an answer before a later task

**Answered: the recommended choice for each of Q1 to Q6** (main loop, 2026-12-28, under the user's blanket approval of 2026-12-25; the user may overrule). They bind through corrections 13 to 20 of `tasks.md`.

| # | Needed by | Question | Choices | Recommended |
|---|---|---|---|---|
| Q1 | T150, T220, T230 | **When does an open preset browser close if the host terminates first?** In plan 3.3 `terminate()` runs `closing` for each open window, and plan 4 puts `closePresetBrowserIn` into `closing`. The present case "Seraphis: loading a preset from an open browser after the controller terminates is safe" requires that it is still open after `terminate()` (`plugins/seraphis/tests/unit/controller/editor_lifecycle_test.cpp:647`). And a browser opened after `terminate()` keeps its keyboard hook until the frame dies, because the later `willClose` does nothing (FR-004) (seraphis S-2, profundum P-3, vorago D1) | **(1)** The controller's `willClose` closes the browser itself, then calls `windows_.willClose(editor)`: two lines, where FR-003 and close step 1 say one. **(2)** The browser closes at `terminate()`, and the assertion at :647 changes. **(3)** `terminate()` drops the sets without `closing`; that breaks plan 4.10 (Profundum's page 0 at `terminate()`) | (1), in Seraphis, Profundum and Vorago alike. Behaviour and assertion stay |
| Q2 | T220 | **`Seraphis_MultiEditor_RefcountGatesCorrectly` opens the null editor twice and wants a count of 2** (`custom_view_test.cpp:1271`, :1317). In plan 3.3 a second `didOpen` for an open window does nothing, and FR-004 makes the null editor one key, so the count is 1 (seraphis S-1) | (1) Two real headless editors in the fixture, same assertions. (2) Count a repeated open, against plan 3.3 | (1) |
| Q3 | T230, T150 | **Three present cases use a seam that no longer reaches the window.** `Profundum_UiLayout` turns the page of an open window through the common value (`editor_layout_test.cpp:1063-1065`; profundum P-1). A Profundum and a Vorago case ask `presetBrowserViewForTest()` after `terminate()`, when no set is left (Profundum `editor_lifecycle_test.cpp:559`, Vorago :420; profundum P-2, vorago D1) | Page: press the two strips, or a setter that names the editor. Browser: look it up in the frame of the editor that the callback gets, `presetBrowserIn(frameOf(editor))`. Assertions stay | As said. The three test files join the file lists of T230 and T150, with rows in `test-edits.md` |
| Q4 | T201 | **`editorClosing_` must not become `!windows_.anyOpen()`** (plan 4.3, T201). Today data is accepted before the first editor was ever opened (`plugins/disrumpo/src/controller/controller.h:336` starts false). Cases that T201 leaves as they are deliver without an editor: `data_exchange_spectrum_test.cpp:319-376`, `display_delivery_test.cpp:335-361`, `editor_lifecycle_test.cpp:424` (disrumpo D1) | A flag of its own: set in `lastClose` and `terminate()`, cleared in `firstOpen` | That. It meets FR-021: with a window open nothing is rejected |
| Q5 | T102, T110 | **The getters of 4.2 lie in files that the scope fence (rule 1 of `tasks.md`) does not list:** eleven headers of `SH`. T102's own list allows "a view header only where PC8 needs a getter" | Widen the fence by the headers of 4.2, for `...ForTest` lines only; step 5a of T110 takes `plugins/shared/src/ui/` in | That. Without them RU-3, RU-4 and GR-3 cannot be described |
| Q6 | T102, T122 | **`PianoRollView` of Gradus cannot move in case 1.** It reads its parameters only once it is attached (`plugins/gradus/src/ui/piano_roll_view.h`, `attached`), and the probe attaches nothing there (gradus 5.5) | (a) Three getters, and the hook attaches this one view by hand, in window and reference alike. (b) `attachTree` in case 1, against plan 3.6 | (a). T122 checks that the view closes cleanly inside a tree that is not attached |

---

## 3. Every difference

"Plan" and "FR" name the text that differs. Rows of parts 1 and 2 are not repeated. Differences between a line number and the code that need no action are in the last row of 3.10.

### 3.1 Shared code, SDK, lints

| Where | Spec or plan says | What is there | What it changes |
|---|---|---|---|
| shared E1; disrumpo D6; iterum IT-4 | FR-006: each opening leaks one object per watcher | Two watchers do not leak, they use `Steinberg::owned`: Disrumpo's `crossoverParamObserver_` (`controller.cpp:1159`) and Iterum's tap editor bridge (:970). Left-over **dependents** need two windows; with one window only objects leak | The named leak cases open two windows and expect nothing of these two. Changelog words |
| shared E2 | FR-004: after a failed `open` no `willClose` comes | `open` calls none, but a host that then removes the view does cause one, with a null frame. On Wayland `open` can fail after the views were built (`vst3editor.cpp:1341-1342`) | T052 tests both |
| shared E3 | Plan 3.3: `windowOf(const CView*)` with `isChild` | `isChild` takes a non-const `CView*`; a frame is no child of itself | T052: another signature or a `const_cast`, and a test for a frame as argument |
| shared E4 | PC2: a listener on the frame | It is called after the frame has deleted its own data (`cframe.cpp:181-182`) | T052: it may only mark the set dead and unregister |
| shared E5 | Plan 3.6: after `attachTree` pages follow | Only in a tree that was never stepped; a stepped container stays empty (`uiviewswitchcontainer.cpp:44`) | T081: `attachTree` runs on a fresh tree |
| shared E6 | FR-005, SC-004: in a bare Linux test there is no timer | The platform timer is missing, the `CVSTGUITimer` **object** exists (`cvstguitimer.cpp:59-73`) | `hasTimerForTest()` means the object, not "a timer runs". Profundum's present cases need that meaning (P-6). SC-004 still does not check it on Linux |
| shared E7 | Plan 3.6: an option menu does not open headless | In a tree prepared with `attachTree` it reads through null and crashes | T080 to T085, T120 to T128: no action or popup opens one there |
| shared E8 | Plan 3.6: the text of a `CParamDisplay` | A plain one has no getter; `draw()` makes the text | T080: a derived helper, or value and `getParamStringByValue` |
| shared E9 | - | No nightly run looks for leaks (`--leak-check=no`, `detect_leaks=0`) | FR-006 is proved by the counters of `shared_tests` alone. `compliance.md` says so |
| shared E10 | FR-056 names the documents that teach the old form | One more does: `.claude/skills/code-review/VST-REVIEW.md:35`. It is not in the scope fence | T241: the main loop decides |
| shared E12 | Plan 3.4: `emplace_back` | `Entry` is an aggregate | T052: give it a constructor and build `Views` in place |
| shared part 1 | Plan 3.2: three classes watch more than one parameter | Three more in Disrumpo: `CrossoverParamObserver`, `NodeSelectionController`, `SweepVisualizationController` | T200. `WindowWatcher` takes a list, so nothing else |
| shared part 1 | FR-011: `newest()` | It is the set **made** last, not the window opened last | Meaning kept |
| shared part 4 | Plan 3.7: the shape of `lint-process-allocation-probe.js` | Its walk does not ask for a `CMakeLists.txt`; FR-050 does. The CI job runs Node 20 | T086 |
| shared part 8 | Plan 3.7, W3 | Hits in templates (`T**`, `T*&` in Ruinae) and locals (`ADSRDisplay**`, `controller_adsr.cpp:25`; two loop references) are no member or parameter of a view type | T086 decides, see 4.1 |
| profundum P-6; innexus P2 | Plan 3.3: `tickForTest()` without a window is not described | Profundum needs that it does nothing after the last close (`editor_sync_test.cpp:98-100`). Innexus needs its data part with no window at all (`test_data_exchange_pipeline.cpp:299`, :347, :377) | T052: the shared tick does nothing without a window. T180: `testTickDisplayTimer()` runs the controller's part itself then |
| innexus P7; membrum part 6; seraphis part 4; profundum part 4 | Plan 3.3: `of(editor)` | Present tests fill and use the set of the **null** editor without `didOpen` | T052: `of(nullptr)`, and `created` with a null editor, work without an open |
| seraphis S-5 | Plan 3.3: one `forEach`, not const | A `const` seam of Seraphis uses the const one (`controller.h:254-258`) | T052: a const overload too |
| profundum P-6 | Plan 3.3: no accessor for the interval | `editorSyncIntervalForTest()` wants 100 or 0 | T230: `hasTimerForTest() ? 100 : 0` |

### 3.2 Vorago (FR-026)

| Where | Spec or plan says | What is there | What it changes |
|---|---|---|---|
| D2 | Plan 4.8: `forEach(refreshGravityDisplay)` | That function also writes `gravityInert_`, a value of the controller | T150: compute it once, in `update()` and `firstOpen` |
| D3 | PC8 | `EcosystemView` has no getter | 4.2 |
| D4 | Plan 3.6: a list parameter goes to the next entry | The anchor mode starts on its last entry (Hybrid) | T083: the step wraps, or VO-1 and VO-2 stay green |
| Part 1 | FR-026: the page is per window | The visible page is already; only the value read by a new window is common | None |

### 3.3 Iterum (FR-020)

| Where | Spec or plan says | What is there | What it changes |
|---|---|---|---|
| D1 | Plan 4.2: `opened` pushes the full state once, as today | The push is in `createCustomView`, at every build of the MultiTap page (`controller.cpp:794`). `didOpen` pushes nothing | T160: `opened` pushes nothing; the push stays where it is |
| D2 | Plan 4.11, X-IT-1: the hidden state comes only with the next change | Building a page queues an update of each bound parameter (`vst3editor.cpp:150-151`), which the watchers get too | Probably "not a bug". T121: the case flushes the updates before it looks |
| D3 | Plan 7.3, IT-1: `visible` or `mouse enabled`; plan 4.2: "same enabling" | The rules change `visible` only | T087, T131: `defects.json` matches `visible` |
| D4 | Plan 4.2: Copy and Reset come from the button's editor | Neither button has one; `pattern_button_style_test.cpp:62`, :66 build them with two arguments | T160: a new argument with a default. Copy needs none |
| D5 | Plan 7.3, IT-3 | Reset writes parameters, so after the fix both tap editors change. "Does nothing after any close" is not in the action step | T121: `changesOtherWindow` true, and a named case for the second half |
| D6 | - | Two debug blocks use `activeEditor_` and are compiled only in a Debug build on Windows (:542, :618) | T160 changes them by reading |
| D7 | Plan 4.2: the reveal of taps runs for the window that sent the edit | `performEdit` does not know the window | T160: the window whose control is being edited, else the first with a tap editor; once only |
| Part 3 | Plan 4.2: one `applyVisibility(CFrame&, tags, bool)` | Two forms are needed: all controls with a tag, and the parent of the first control with a tag | T160 |

### 3.4 Gradus (FR-024)

| Where | Spec or plan says | What is there | What it changes |
|---|---|---|---|
| 5.2 | FR-059: an empty container is `page_not_built` | `EmptyContent` is an empty page on purpose; it is itself the child | T081 looks at the container's own child only |
| 5.6 | Plan 7.3, GR-3: pressed in first | Copy and Paste are entries of an option menu, and no function names the window | 4.2: getters for the header and its two callbacks |
| 4 | FR-024 | Two more places act on the newest window: a lane picked in the strip (`controller_verify_view.cpp:1126-1170`) and in the ring (:1174-1178) | Shown by the action "lane"; belongs to GR-3 in the changelog |
| 5.8 | S2.5: a late window shows the present | Playheads, ring, lane speed at 0 and the length of the delay lane are shown by the tick, not at open | T170: `opened` runs the window's sync once with all flags |
| 3 | Plan 4.6: containers that must come off the frame | None. But the ring keeps a raw pointer to `ringDataBridge_`, which now dies first (`ring_renderer.h:79`) | T170: `closing` calls `setDataSource(nullptr)` |
| 1 | FR-024: `pianoRollView_` per window | Nothing reads it | T170 may drop it |
| 5.10 | - | **X-GR-2** (new candidate): the eight depth knobs (3500 to 3507) are not bound to their parameters | FR-067: a test and a red run first; T122 |
| 5.10 | - | **X-GR-3** (new candidate): the header of the delay lane does not follow its speed (3703) | The same |
| 5.8 | X-GR-1 | Flags set while no window is open wait for the first tick | T122: drain them first, or the test hides the bug |

### 3.5 Innexus (FR-023)

| Where | Spec or plan says | What is there | What it changes |
|---|---|---|---|
| F3, P4 | IN-1: the first window freezes | For the two modulator activity views it is the **second** window | T123, T133: no activity view for the first line of IN-1 |
| P1 | Plan 4.5; S2.5 | The tick returns early without a new frame (`controller_view_sync.cpp:401-429`), so a late window would show nothing | T180: a mark per window, "has the present frame" |
| P3 | Plan 7.3, IN-2: second window | Holds for impact and bow. For modal and waveguide it can be the first, when no tick ran between the opens | T133 |
| P5 | Plan 7.3, IN-3 | The unfixed code also gives `view_missing` of the overlay and one shifted child index | T133: they belong to IN-3 |
| P6 | - | The modal and waveguide containers are not set at open, only by the tick | T180: `opened` calls that function too |
| P8 | Plan 3.6: the path holds the tag | The two rate knobs change their tag with Sync. The same for time controls in eight panels of Iterum | T080, T100: a path must survive it; one state with Sync off |
| P10 | - | A living processor is found through the state and adds data of its own. The same in Disrumpo (D9) | T123, T125: end the hook's processor before the state is used |
| P12 | FR-023: `sampleDropOverlay_` becomes per window | It has no reader left | T180 may drop it; `overlayIn<...>(frame)` finds it |
| X-IN-2 | Plan 4.11: the knob does not get the value | `setTag` itself brings it (`ccontrol.cpp:170-177`, `vst3editor.cpp:737-756`) | Probably "not a bug"; the case decides |
| Part 1 | T180: `controller_state.cpp` "keeps writing the same bytes"; "other tables of W5" | That file writes nothing; there is one table only | None |
| Candidates 1, 2 | - | Not confirmed: the Sync toggle sends each edit twice; the Tier 3 fallback blinks when the host stops | FR-067, only with a test first; T123 |

### 3.6 Membrum (FR-025)

| Where | Spec or plan says | What is there | What it changes |
|---|---|---|---|
| P1 | PC4, plan 4.7: other threads only set bits | `updateOutputBusTooltip()` runs on the caller's thread beside the queue (`controller.cpp:529`, :548, :684) | T190: a ninth flag for it |
| P2, P3 | Plan 7.3, ME-4 | After a close every pointer is null, so the off-thread call reaches no view. The null editor of section 2 crashes on today's code | T124: rebuild the staying window's page first; `REQUIRE` before the step that would crash |
| P4 | Plan 4.1: `terminate()` | Membrum has no override | T190 adds one |
| P5 | S2.5 | The status text is written only on the tick that arms it | T190: `opened` shows the present text |
| P6 | S2.2 | The pad data is refreshed only when a grid exists | T190: refresh once, then give it to each window |
| P7 | Plan 4.1's rule | Two "Browse" callbacks hold the raw editor | T190: `window.ref()` |
| P8 | Plan 7.3 | The two seams do not cover the guard of the timer body | 4.2: one tick seam |
| P9 to P12 | - | The pad grid glows by its own timer; updates must be flushed before the tick; Expand is on the Advanced page only; a preset load needs a connected processor | T124 |

### 3.7 Disrumpo (FR-021)

| Where | Spec or plan says | What is there | What it changes |
|---|---|---|---|
| D2 | Plan 4.11, X-DI-1: nothing sends a change at open | VSTGUI does, for the bound buttons | Probably "not a bug". T125: flush the updates after the open |
| D3 | Plan 7.3, DI-2: a morph pad | Pads watch their parameters themselves and freeze only at a close | T125, T135: use the spectrum or a band container |
| D5 | - | Meters use the wall clock | T125: describe `peakDb` only right after a louder delivery |
| D7 | Plan 4.3: a part of the sweep watcher stays in `tick` | There is no such part | T200, T201: the copy of the offsets goes to `tick`, all display to `tickWindow` |
| D8 | FR-059: 6 containers | 6 in the file, 12 at run time | SC-016 |
| Part 1 | FR-021 DI-3: the analysis must not restart | It does not today (`spectrum_display.cpp:143-145`) | DI-3 is red by the reset of the data alone |
| Part 1 | Plan 4.3: two places start the analysis | A third, in `createCustomView` (:837-841) | T201: `tickWindow` replaces all three |
| Part 1 | Plan 4.3: both constants are used by the screenshot test | Only `kBaseHeight` | None |
| Part 1, end | - | Not confirmed: the pad does not follow a node's type, nor the selected node | FR-067, only with a test first; T125 |

### 3.8 Ruinae (FR-022)

| Where | Spec or plan says | What is there | What it changes |
|---|---|---|---|
| D1 | FR-022 RU-4, plan 7.3: "pattern preset" acts on the wrong window | It does **nothing**: `valueChanged` compares with window 2's menu (`controller.cpp:821`). The defect stays | T087, T136: `action_no_effect`, pressed in first |
| D2 | RU-2 | Also a use after free: when the window that opened first closes first, the overlay pointer dangles | T136: that order can crash the red run. The changelog names a possible crash |
| D3 | Plan 4.4: `opened` enables paste | The lanes are often built later, with Tab_Seq | T212: the line at build stays (`controller_arp.cpp:165`) |
| D4 | RU-4 names two places | Six more act on the newest window's grid: route removal (two tabs), tab bar, heatmap, ring, and the two guards, `suppressVoiceRouteSync_` among them | T211 handles each; T126 can add "grid tab" and "route removed" |
| D5 | Edge case: a drag whose own window closes ends as today | Today it never ends: no `endEdit` comes. Plan 4.4 wants "ends the gesture once" | T211: `closing` sends it. The plan is followed |
| Part 1 | Plan 4.4: `DrawerState` with one `open` | There are two flags, target and reached | T210: keep both |
| 5.7 | - | The drawer's animation has no seam | T210: one step in a function that a seam calls. RU-3 is red without it, by the overlay's visibility |
| 5.4 | PC8: custom views have getters | Five displays, the step editor and all lanes lack some | 4.2 |
| 5.4 | Plan 3.6: class names in paths | Two classes lie in an anonymous namespace, which compilers spell differently | T080 unifies the spelling |
| Part 1 | FR-022: about 60 views | 70 members, 79 names in the inventory | None |
| Candidates | - | Not confirmed: harmonizer rows not dimmed, and Euclidean overlay not shown, when their page is built | FR-067, only with a test first; T126 |

### 3.9 Seraphis and Profundum (FR-030)

| Where | Spec or plan says | What is there | What it changes |
|---|---|---|---|
| seraphis S-3 | Plan 7.3 has no action for blend and tilt | Four session controls are moved by no event | T127 adds events, or they are `view_never_moved` |
| seraphis S-4 | Plan 4.9: `beginEditGesture(editor)` | The cloud view names no window (`cloud_view.cpp:471`) | T220: `windowOf(this)`; its constructor stays |
| shared E11 | FR-030 names three calls | `edit_sub_controller.cpp:162` and :191 send the B side from the same value | Plan 4.9 has it already |
| seraphis part 3 | - | `terminate()` sends no "closed" today; with `lastClose` it does | A small change; no present check forbids it. T220 |
| seraphis part 3 | A gesture ends as today | When the leading window closes and another stays, it stays open today | T220: `closing` ends it, only for the leading window (plan 4.9) |
| seraphis S-6, profundum P-7 | Plan and SC-012 name `presentation-schema.r1.txt` | Since phase 23 there is `r2`, the listing in force | T220, T230, T092, T093: both files stay unchanged |
| profundum P-4 | FR-030: slots | `panel` is no view | T230: a plain pointer that its destructor clears |
| profundum P-5 | - | `unregisterPanel` runs after `willClose` | T230: search with `forEach`; `of(editor)` would make a new set |
| profundum | - | Visible bug today: a tab pick in one window can throw it to the page picked in the other | Fixed by the phase; a line in the changelog |
| profundum 7 | Plan 3.9: 200 is visible at open | Only when nobody picked ADVANCED before in that controller | None for W27: each run has a new controller |

### 3.10 Lines that moved

| Where | Named | Now |
|---|---|---|
| `per_editor_views.h`, `of()` moves `Views{}` in | :29 | :31 |
| `lint-plugin-editor-baseline.js`, rule 2 | :158-163 | :147-158 |
| Disrumpo: node selection; sweep watcher; contrast and motion; `modPanelVisController_` | `controller.cpp:1247`; :1274; :1205-1243; `controller.h:491` | :1252-1255; :1272-1273; :1223-1250; :494 |
| Membrum: Expand button; end of the dimming | :912-921; :1334 | :914-922; :1330 |
| Gradus `constructArpLanes` | :215-1190 | :219-1188 |
| Seraphis `setSelectedSlot`; Profundum, first pair of the panel | :595-608; :306 | :595-610; :305 |

---

## 4. What the parts decided

### 4.1 For T086 (the lint)

**W1, VSTGUI view types** (all that derive from `CView` below `VG/lib`, `VG/uidescription`, `VG/plugin-bindings`):

`CView`, `CViewContainer`, `CFrame`, `CControl`, `CDataBrowser`, `CExternalView`, `CExternalControl`, `CGradientView`, `CLayeredViewContainer`, `CAutoAnimation`, `COnOffButton`, `CCheckBox`, `CKickButton`, `CTextButton`, `CColorChooser`, `CFontChooser`, `CKnobBase`, `CKnob`, `CAnimKnob`,
`CListControl`, `CMovieBitmap`, `CMovieButton`, `COptionMenu`, `CParamDisplay`, `CScrollbar`, `CSearchTextEdit`, `CSegmentButton`, `CSliderBase`, `CSlider`, `CVerticalSlider`, `CHorizontalSlider`, `CSpecialDigit`, `CSplashScreen`, `CAnimationSplashScreen`, `CSwitchBase`,
`CVerticalSwitch`, `CHorizontalSwitch`, `CRockerSwitch`, `CTextEdit`, `CTextLabel`, `CMultiLineTextLabel`, `CVuMeter`, `CXYPad`, `COpenGLView`, `CAutoLayoutContainerView`, `CRowColumnView`, `CScrollView`, `CShadowViewContainer`, `CSplitView`, `CTabView`, `UIViewSwitchContainer`.
Only with live editing: `UIColorSlider`, `UICrossLines`, `UIEditView`, `UIOverlayView`.

**W1, editor types:** `VST3Editor`, `AspectRatioVST3Editor`, `VSTGUIEditor`, `EditorView`, `VSTGUIEditorInterface`, `AEffGUIEditor`. `KrateVST3Editor` comes from the closure over `plugins/`.

**W2, base types of the SDK:** `CVSTGUITimer`, `IControlListener`, `IController`, `DelegationController`, `UIDescriptionViewSwitchController`, `GroupController`, `PadController`, `IDependent`, `FObject`.

**W3:** hits in Disrumpo, Iterum and `SH/update_banner_view.h:437`. The last stays in the baseline until T240 removes that overload. The lists are in `shared.md`, part 8. Locals are no hit by plan 3.7; T086 writes its choice into the header.

**W5:** besides the table of FR-046 and the two of FR-031 there is no static that can change, apart from the 19 arrays of PC5 (18 in Disrumpo, 1 in Innexus; `shared.md`, part 7).

**W6, hits outside the macro and outside `...ForTest`:** `C/seraphis/controller.h:246`, :249; `C/profundum/controller.h:248`.

### 4.2 For T102 (seams and getters)

**Tick seams**

| Plugin | Seam |
|---|---|
| Gradus | Missing. One public line, for example `void syncViewsForTest() { syncViewsFromParams(); }` |
| Membrum | One line that does what the timer body does, its guard included. The two present seams stay |
| Ruinae, Disrumpo, Innexus, Profundum | None missing: `pollProcessorDisplays()`, `tickEditorTimerForTest()`, `testTickDisplayTimer()`, `editorSyncTickForTest()` |
| Iterum, Vorago, Seraphis | No tick |

**Getters** (one read-only line each, `...ForTest`)

| Class | File | What it does not tell today |
|---|---|---|
| `EcosystemView` | `plugins/vorago/src/ui/ecosystem_view.h` | the frame it is bound to (print the contents, never the pointer) |
| `HarmonicDisplayView` | `C/innexus/views/harmonic_display_view.h` | `activeCount_` |
| `SpectrumDisplay` | `C/disrumpo/views/spectrum_display.h` | view mode, sweep on, sweep intensities |
| `SweepIndicator` | `C/disrumpo/views/sweep_indicator.h` | falloff, centre, width, intensity |
| `NodeEditorBorder` | `C/disrumpo/views/node_editor_border.h` | `selectedNode_` |
| `PianoRollView` | `plugins/gradus/src/ui/piano_roll_view.h` | steps, length, playhead (Q6) |
| `RingRenderer` | `plugins/gradus/src/ui/ring_renderer.h` | selected lane, data source |
| `MidiDelayLaneEditor` | `plugins/gradus/src/ui/midi_delay_lane_editor.h` | playhead (it serves `PlayheadOverlayView` too), header |
| `ArpLaneEditor`, `ArpModifierLane`, `ArpConditionLane`, `EnumPopupArpLane` | `SH/arp_lane_editor.h`, `arp_modifier_lane.h`, `arp_condition_lane.h`, `enum_popup_arp_lane.h` | the header (paste enabled, speed), trail steps, skipped steps |
| `ArpLaneHeader` | `SH/arp_lane_header.h` | the copy and the paste callback, see below |
| `LfoWaveformDisplay`, `RunglerDisplay`, `SampleHoldDisplay`, `RandomModDisplay` | `SH/lfo_waveform_display.h`, `rungler_display.h`, `sample_hold_display.h`, `random_mod_display.h` | everything shown (not the phase that animates) |
| `ChaosModDisplay` | `SH/chaos_mod_display.h` | model, depth |
| `StepPatternEditor` | `SH/step_pattern_editor.h` | playing, Euclidean on, hits, rotation |

No getter of their own is missing in Iterum, Membrum, Seraphis and Profundum.

**Lane copy and paste (GR-3, RU-4).** `gradus.md` asks for a seam that runs the callback. FR-047 allows only tick seams on unfixed code, and PC8 adds read-only getters. Two getters on `ArpLaneHeader` are enough: they return `copyCallback_` and `pasteCallback_` as `const` references (`arp_lane_header.h:727-728`), and the hook calls them
under the condition of the menu, `isPasteEnabled()` for paste (:255-262). So the red run needs nothing beyond PC8. Gradus' delay lane never gives the callbacks to its header; leave it out of the action.

**Shared classes without a getter:** `UpdateBannerView`, `CheckForUpdatesButton`, `VersionLabel` (`SH/update_banner_view.h:33`, :278, :406), in all nine plugins. T082 describes them once.

### 4.3 For T080 to T083 and T120 to T128: one rule for all nine plugins

- The zoom control, the update banner and the tagged controls of a closed preset browser or save dialog are moved by no event of FR-041. One rule for all plugins is needed: an event, or an exclusion where FR-043 allows it. The zoom shows session state, so it needs an event.
- After an open, flush the deferred updates before the first comparison, and before each tick.
- A look-up by tag starts at the root template: the overlays use low tags again (Iterum's `Gain` 1 and `Mode` 2 against the browser's 1 and 2).

### 4.4 For W27

The table of plan 3.9 holds for all nine: no container around the control is hidden, and none is on another page. By reading, the trees of Ruinae and Disrumpo can be attached by hand on all three systems, so the wiring of `view_lifecycle_rig.h` stays where it is (plan, review note "SC-018").
