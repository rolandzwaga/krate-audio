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
| T132 | Plan 7.3, GR-3: `action_wrong_window`, action "lane copy and paste" | **Copy and Paste of a lane have no effect in any window, also with one open.** The controller gives the callbacks to the lane (`controller_arp.cpp:151-155`), and the lane keeps them and the paste flag in members of its own (`SH/arp_lane_editor.h:344-351`, `arp_modifier_lane.h:274-281`, `arp_condition_lane.h:306-313`, `enum_popup_arp_lane.h:259-264`). Its header, which opens the menu, never gets them, and a header without callbacks opens none (`arp_lane_header.h:246`). No commit ever passed them on (`git log --all -S"header_.setCopyPasteCallbacks"` is empty) | GR-3 is shown by the action "lane", pressed in first (row 4 above): `defects.json` is corrected. The copy and paste half of GR-3 holds by reading only: unfixed code does not reach it |
| T132 | - | **X-GR-4** (new): the dead Copy and Paste. `Gradus_LaneHeadersOfferCopyAndPaste`, and `action_no_effect` of "lane copy and paste" in both windows | The cure is in the four lane classes of `SH` (rule 9: a red case in `shared_tests` first), and correction 18 opens them for getters only. Without it `Gradus_ClipboardAcrossWindows` cannot go green in T170. RU-4 has the same cause: T136 |

**Red run (T132).** GR-1 to GR-3 are red and X-GR-1 to X-GR-4 have the outcome "red". `Gradus_EditorWindows` took 8.1 s, so it is split by close order: 1.9 s, 3.3 s (`_FirstCloses`) and 3.0 s (`_SecondCloses`); `Gradus_TwoInstances` takes 0.7 s.
`view_never_moved`, `page_not_built`, `not_described`, `exclusion_unused` and `excluded_view_moved` are 0. The 2487 findings, each with its cause:

| Findings | What | Cause |
|---|---|---|
| 1986 | The nine lanes with the knobs and the overlay of the Delay lane (all 35 `view_missing` are here: its new length builds other knobs) | GR-1 while both windows are open and in the first one after the second closed; GR-2 in the second one after the first closed |
| 14, 34, 9 | The ring, the Markov matrix, what the pin row shows | The same two: `ringDisplay_`, `ringDataBridge_`, `markovEditor_` and `pinFlagStrip_` are the ones of the newest window, and null after any close |
| 224 | Alpha and mouse of the controls that Source rules | The same two: the walk takes the frame of `activeEditor_` (`controller_view_sync.cpp`, `kDirtyArpSourceMode`) |
| 209, 5 | Visibility of the controls of the chosen lane, and of the pin row | GR-3 while both are open, GR-2 after a close: the choice shows and hides through the same pointers (`controller_verify_view.cpp:1126-1170`) |
| 2 | `action_wrong_window`: "lane" and "lane by ring", pressed in first | GR-3 |
| 4 | `action_no_effect` and `host_edits` of "lane copy and paste" | X-GR-4 |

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
| T133 | Plan 7.3, IN-2: event exciter type | The line is there at "open" already: the second window keeps the Impact and the Bow knobs of the template, both visible, where its reference hides them (Exciter Type is Residual). The probe reports a view and field once per window, so "param 805" gives no new line | IN-2 is shown by the event "open" on these two containers: `defects.json` is corrected. IN-1 needs displays only, so the two share no line |
| T133 | X-IN-2 | **Not a bug.** The case was red at first through its own value: 0.25 lies between two of the 30 note values (`note_value.h:124`), and the knob showed the entry, 7/29. With a value that is an entry it is green, as `setTag` brings it | The case is corrected, before the red commit. T180 changes nothing for it |
| T133 | Rule of the probe: the second instance stands still | In a new controller the third tick without a frame clears the displays (`controller_view_sync.cpp:406-427`), and the harmonic display drops "No analysis data". `Innexus_TwoInstances` took that for a leak. It is a clock of the controller, not something that the first instance does | That case gives its controllers three ticks before they open a window. The other two cases keep new controllers, so the change stays checked between windows |
| T133 | Candidate 1, now **X-IN-3** | **Confirmed.** One press on Sync sends `beginEdit`, `performEdit` and `endEdit` twice. `Innexus_SyncPressIsOneEdit` | T180, in `modulator_sub_controller.cpp`. `WatchedControl` with a delegating sub-controller is also in Iterum (`delay_time_sync_controller.h:63`) and Disrumpo (`sub_controllers.h:339`, :411, :482): not run there; T135, T160 |
| T133 | Candidate 2, now **X-IN-4** | **Confirmed.** With the shared buffer and a host that has stopped, the displays come back 10 times in 60 ticks. `Innexus_StoppedHostClearsDisplaysOnce` | T180, in `controller_view_sync.cpp`, within correction 13 |

**Red run (T133).** IN-1 to IN-3 are red, IN-4 has its reason; X-IN-1, X-IN-3 and X-IN-4 are "red", X-IN-2 is "not a bug". `Innexus_EditorWindows` takes 1.3 s and `Innexus_TwoInstances` 0.6 s, so nothing is split. `Innexus_TwoInstances` is green.
`red-run.mjs` itself still ends with `RED RUN FAIL`, only because of the comment and the empty line around the getter that T102 added to `harmonic_display_view.h`; its rule allows one-line `...ForTest` functions and nothing else. The same in Vorago and Gradus. **Settled by correction 23:** the run says `RED RUN PASS`.
`view_never_moved`, `page_not_built`, `not_described`, `exclusion_unused` and `excluded_view_moved` are 0. The 154 findings, each with its cause:

| Findings | What | Cause |
|---|---|---|
| 30, 9, 2 | The harmonic, confidence, memory and evolution displays; the small envelope display; the one of the overlay (only after the second window closed) | IN-1: the pointers are the ones of the newest window, and null after any close |
| 12 | The two activity views: of the second window while both are open, of the one that stays after a close | IN-1, "first free slot" (F3) |
| 24, 9 | Text and tooltip of the file name; visibility of its container | IN-1 |
| 63 | Visibility of the Impact, Bow, Modal and Waveguide knobs, of Feedback and of Latency Mode | IN-2 while both are open: Modal and Waveguide are frozen in the first window, the others in the second (P3). After a close IN-1: the pointers are null, and so is the editor in which they would be looked up |
| 4 | `view_missing` of the envelope overlay in the second window | IN-3 (P5) |
| 1 | `action_wrong_window`: "expand envelope", pressed in second | IN-3 |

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

**Red run (T134).** ME-1 to ME-4 are red by the lines of plan 7.3, so `defects.json` stays as it was; the hooks and the cases of T124 needed no change. There is no `X-` id. `Membrum_EditorWindows` takes about 2 s and `Membrum_TwoInstances` 0.6 s, so nothing is split.
`Membrum_TwoInstances` and `Membrum_ParameterTabsInBothWindows` are green on this code: neither belongs to an id, and SC-018 keeps what already works.
`red-run.mjs` itself ends with `RED RUN FAIL`, only because of the comment and the empty line around the tick seam that T102 added to `controller.h`; the same as in Vorago, Gradus and Innexus (3.5). **Settled by correction 23:** the run says `RED RUN PASS`.
`view_never_moved`, `page_not_built`, `not_described`, `exclusion_unused` and `excluded_view_moved` are 0. The 256 findings, each with its cause:

| Findings | What | Cause |
|---|---|---|
| 108 | First window while both are open: the pad grid, the meters, the two readouts, the status line, the preset names, the pitch and filter envelopes, the size knob and its label, the morph controls, the Output Bus tooltip | ME-1: the pointers are the ones of the newest window |
| 60 | The same phase and window: alpha and mouse of the context-only controls | ME-1: the dimming walks the frame of `activeEditor_` only (`controller_view_sync.cpp:356-366`) |
| 81 | The window that stays after a close: the same views | ME-2: null pointers, no editor to walk, no tick. The meters stop falling and the status line stays or never comes, because the guard of the tick returns |
| 2 | The glow of the pad grid in a window that opens after the close | ME-2: without a tick nobody empties the fold of `pendingMeters_`, so quiet meters never replace the loud ones (`controller.cpp:1397-1427`, :1430-1440) |
| 4 | `view_missing` of the filter envelope overlay in the second window | ME-3 |
| 1 | `action_wrong_window`: "expand filter envelope", pressed in second | ME-3 |

ME-4 is red in both sections: three view calls on the other thread with a window open, the tooltip set at once (P1), the grid unchanged after the next tick; and in the interval before `didOpen` the grid follows at once.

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
| T135 | Part 1, end | **Confirmed, both**, with one window open: **X-DI-2** (new), `Disrumpo_MorphPadFollowsNodeType`, and **X-DI-3** (new), `Disrumpo_MorphPadFollowsSelectedNode` | T201. The cure is in `views/morph_pad.cpp`, which T201 opens for `const` on tables only: its file list needs it |
| T135 | D2; plan 4.11, X-DI-1 | **Not a bug**, as D2 expected: a new window shows Dry and Both once the updates of its open are delivered | T201 changes nothing for it; the case only loses its tag |
| T135 | Row T133, candidate 1 of Innexus | **Confirmed here too: X-DI-4** (new). One pick in the menu of the Bitwise, Temporal, Ring Saturation and Fractal pages (`sub_controllers.h:281`, :354, :425, :490) is two gestures for the host; in the Chaos page, which has no sub-controller, it is one. `Disrumpo_ShapeMenuPickIsOneEdit` counts `beginEdit`, not `performEdit`: VSTGUI sends two writes for a pick in any menu, because `updateControlValue` calls `valueChanged` on the control that is being edited (`vst3editor.cpp`) | T200, in `sub_controllers.h` |
| T135 | Plan 3.6: on every page all parameters move as one event | That event leaves a type page: Selected Node and the types of the nodes move too, and `NodeSelectionController` then shows the type of the new node. So most controls on the 26 type pages were seen with one value only: 917 `view_never_moved` | The hooks show each type once more, with other shape values (26 more pages, "type N with other shapes"). Now 0 |
| T135 | SC-016: at most 5 s for each case | **Not reached, and not reachable by the split by close order.** The 12 containers (D8) give more than 200 page events. Alone: `Disrumpo_EditorWindows` 15 s, `_FirstCloses` 25 s, `_SecondCloses` 24 s, `_TwoInstances` 20 s, which has no close order to split by. Before the 26 pages above, the three orders took 55 s in one case and `_TwoInstances` 17 s | **Open, needs an answer before lane S27.** Either the probe gets faster, or it can split a case by its pages (a change in `TH`), or SC-016 gets another number for Disrumpo |

**Red run (T135).** DI-1 to DI-4 are red by the lines of plan 7.3; X-DI-1 is "not a bug", X-DI-2 to X-DI-4 are "red". `Disrumpo_EditorWindows` is split by close order, but each part is still above 5 s (the last row above).
`Disrumpo_NodeChangeWritesOnce` and `Disrumpo_ModPanelInEveryWindow` are red too, and so is `Disrumpo_ParameterTabsInBothWindows`, in its section on the modulation panel only; the tabs and the type controls work today. `Disrumpo_TwoInstances` is green.
`red-run.mjs` itself ends with `RED RUN FAIL`, only because of the comments and the empty lines around the getters that T102 added to `node_editor_border.h`, `spectrum_display.h` and `sweep_indicator.h`; the same as in Vorago, Gradus, Innexus and Membrum. **Settled by correction 23:** the run says `RED RUN PASS`.
`view_never_moved`, `page_not_built`, `not_described`, `exclusion_unused` and `excluded_view_moved` are 0. The 661 findings, each with its cause. The causes come from reading the code; no build with a single one removed was made:

| Findings | What | Cause |
|---|---|---|
| 209 | First window while both are open: meters, modulation sliders, spectrum, sweep indicator | DI-2: the pointers are the ones of the newest window, and the tick walks the frame of `activeEditor_` |
| 62 | The same: visibility and place of the bands, their strips, the Bias knobs and the modulation panel | DI-2: the watchers were replaced, and they look in `activeEditor_` |
| 84 | A Bias or shape knob that differs in the last bit (0.1 and 0.099999994), in both windows and also after the second one closed | DI-2 and DI-4: the `NodeSelectionController` of the first window still runs beside the one of the second, and each copies through `float`. `Disrumpo_NodeChangeWritesOnce` shows the same |
| 146 | The window that stays after a close: meters, sliders, spectrum, sweep indicator | DI-1: no tick, and the data is dropped |
| 42 | The same: visibility and place of the containers | DI-2: `activeEditor_` is null |
| 28 | Second window after the first one closed: morph pads, node selectors | DI-2: `willClose` deactivates the cached pads and selectors, and those are the ones of the second window |
| 74, 16 | The same: the node border, the type, the knobs and sliders of the shown node, and the type page (all `view_extra` and `view_missing`) | Follows from the row above: the selector no longer puts Selected Node back when Active Nodes shrinks (`clampSelectedNode()`), so the band shows another node |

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
| T136 | Row above | **Confirmed, both**, with one window open: **X-RU-1** (new), `Ruinae_HarmonizerRowsDimmedAtOpen`, and **X-RU-2** (new), `Ruinae_EuclideanOverlayAtOpen` | T210 to T212 |
| T136 | Plan 7.3, RU-4: `action_wrong_window`, action "lane copy and paste" | The same as X-GR-4 (3.4): the lanes keep the callbacks, no header gets them, and no menu opens, also with one window. **X-RU-3** (new): `Ruinae_LaneHeadersOfferCopyAndPaste`, and `action_no_effect` of that action in both windows | RU-4 is shown by "pattern invert" and "pattern preset": `defects.json` is corrected. Its copy and paste half holds by reading only. The cure is the one of X-GR-4 in `SH`; without it `Ruinae_ClipboardAcrossWindows` cannot go green |
| T136 | Plan 7.3, RU-1: the step editor never follows again after the second window closed | It does. A page of the main tab is built anew whenever it is shown, and `verifyView` then caches the views of the one window that is left. Only the page that is open at the close stays frozen, here Sound | RU-1 is shown by the three envelope displays of that page, in both lines: `defects.json` is corrected |
| T136 | D2 | **Confirmed.** After the first window has closed, the probe ends with an exception. A trial build whose hook kept the overlay alive ran to its end, so the freed overlay is the cause; the trial is gone from the tree | `Ruinae_EditorWindows_FirstCloses` and `Ruinae_EditorWindowsShort` print no report on this code. No id needs one |

**Red run (T136).** `RED RUN PASS`. RU-1 to RU-5 are red, X-RU-1 to X-RU-3 have the outcome "red". `Ruinae_EditorWindows` is split by close order, because the crash would take the findings of the other two orders with it: 3.9 s, 4.4 s until the crash (`_FirstCloses`) and 4.7 s (`_SecondCloses`), with the start of the profile; `Ruinae_TwoInstances` takes 3.5 s.
`Ruinae_TwoInstances` and `Ruinae_ParameterTabsInBothWindows` are green on this code. `Ruinae_GridDragIsOneGesture`, `Ruinae_ClipboardAcrossWindows` and `Ruinae_NewWindowStartsAnew` are red. With one window open every action but "lane copy and paste" did what its hook expects, the number of edits included.
`view_never_moved`, `page_not_built`, `not_described`, `exclusion_unused` and `excluded_view_moved` are 0 in the two orders that end. The 179 findings, each with its cause, from reading the code:

| Findings | What | Cause |
|---|---|---|
| 68 + 68 | First window while both are open, the same in two orders: envelopes, morph pad, rings, grid, heatmap, source displays, step editor, lanes, and what the controller shows, hides or dims | RU-1: the pointers are the ones of the window whose page was built last |
| 6 + 6 | Both windows while both are open: the gear and the view behind the drawer | RU-3 |
| 1 + 1 | `view_missing` of the envelope overlay in the second window | RU-2 |
| 7 | First window after the second closed: the envelopes, the rings and the mixer groups of the Sound page | RU-1: null pointers |
| 4 | The same: the envelope overlay does not open | RU-1: `willClose` of the newest window sets its pointer to null |
| 4 | The same: the gear and the view behind the drawer | RU-3: the flags of the drawer are common to all windows and are reset at the close |
| 3 | `action_wrong_window`: "expand envelope" for each envelope, pressed in second | RU-2 |
| 1 | `action_wrong_window`: "settings drawer", pressed in first | RU-3 |
| 6 | "pattern invert" and "pattern preset", pressed in either window: the effect, and the missing edits of the preset | RU-4. In the second window too, because the page of the first one was built last there |
| 4 | `action_no_effect` and `host_edits` of "lane copy and paste" | X-RU-3 |

The trial build of D2 also gave the order in which the first window closes. Beside the findings above it has 4: the overlay is missing in the window that stays and in one that opens later (RU-2), and the gear of the window that stays is wrong twice (RU-3).

**TIDY of the group (T136).** `run-clang-tidy.ps1` looks at `src` only for Iterum, Disrumpo, Ruinae, Innexus, Gradus and Membrum, so its 0 files say nothing about their tests. clang-tidy was run on the seven `editor_windows_test.cpp` by name, with the compile database of `build/windows-ninja` and without the two Catch2 checks that the script filters. Ruinae, Innexus, Gradus and Membrum have 0 warnings.
**Open, five warnings in files of other tasks:** `modernize-use-integer-sign-comparison` in Vorago :30, Iterum :101 and Disrumpo :101; `performance-inefficient-vector-operation` in Iterum :190 and Disrumpo :86. They have to go before the red commit, and the `red/<plugin>.txt` of these three hold the hashes of the files as they are now.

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
**Corrected by T132:** no lane gives them to its header, so both getters return an empty function in both plugins, and `isPasteEnabled()` stays false (3.4, X-GR-4).

**Shared classes without a getter:** `UpdateBannerView`, `CheckForUpdatesButton`, `VersionLabel` (`SH/update_banner_view.h:33`, :278, :406), in all nine plugins. T082 describes them once.

### 4.3 For T080 to T083 and T120 to T128: one rule for all nine plugins

- The zoom control, the update banner and the tagged controls of a closed preset browser or save dialog are moved by no event of FR-041. One rule for all plugins is needed: an event, or an exclusion where FR-043 allows it. The zoom shows session state, so it needs an event.
- After an open, flush the deferred updates before the first comparison, and before each tick.
- A look-up by tag starts at the root template: the overlays use low tags again (Iterum's `Gain` 1 and `Mode` 2 against the browser's 1 and 2).

### 4.4 For W27

The table of plan 3.9 holds for all nine: no container around the control is hidden, and none is on another page. By reading, the trees of Ruinae and Disrumpo can be attached by hand on all three systems, so the wiring of `view_lifecycle_rig.h` stays where it is (plan, review note "SC-018").
