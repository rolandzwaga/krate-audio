# Base check: Vorago (T013)

Read at `81ecb13c3`. `git diff --stat 239cb3cb0 HEAD -- plugins/vorago` is empty: the plugin is as it was when the plan was read, so line numbers compare one to one.
Read only; nothing was built or run. What a test would show is said as "by reading".

Short names: `ctl.h`, `ctl.cpp` = `plugins/vorago/src/controller/controller.{h,cpp}`; `panel.h`, `panel.cpp` = `plugins/vorago/src/ui/panel_sub_controller.{h,cpp}`;
`eco.h`, `eco.cpp` = `plugins/vorago/src/ui/ecosystem_view.{h,cpp}`; `uidesc` = `plugins/vorago/resources/editor.uidesc`; `T/` = `plugins/vorago/tests/`; `vst3editor.cpp` = the VSTGUI plug-in binding below `extern/vst3sdk`.

**Result: no CONTRADICTION.** Four differences for T020, all outside the FR: D1 to D4 at the end of part 1.

## 1. Facts

| Source | Claim | Now |
|---|---|---|
| FR-026 | `didOpen` :324, `willClose` :352 | holds, `ctl.cpp:324`, `:352` |
| FR-026 | `ecosystemView_`, `gravityKnob_`, `gravityLabel_` at `controller.h:161-166` | holds, `ctl.h:162`, `:165`, `:166`. `updateBannerView_` (:163) and `activeEditor_` (:164) stand between them |
| FR-026 | The sub-controller already has its editor | holds, `panel.h:63-64` (constructor), `:81` (`editor_`); filled by `ctl.cpp:321` |
| FR-026 | `registerGravityViews` gets the window from the sub-controller | possible: the only two callers are `panel.cpp:102` and `:110`, both in a method that has `editor_` |
| FR-026 VO-1 | A second window overwrites the pointers | holds, `ctl.cpp:388-396`: each non-null argument replaces the member. `ecosystemView_` is overwritten too (`ctl.cpp:293`) |
| FR-026 VO-2 | Any close removes the dependent on the anchor mode (:355) | holds, `ctl.cpp:355-358`. The same `willClose` also nulls the knob and label pointers (`:367-368`), so the staying window is lost in two ways; a fix of the dependent alone is not enough |
| FR-026 | The mode is watched while any window is open | not so today; it is what `firstOpen` / `lastClose` give |
| FR-026 | The page is per window (DS3); a new window starts on the page chosen last | The visible page is per window already: `panel.cpp:177-192` changes only its own `pages_`. The value is one per controller (`ctl.h:169`), and a new window reads it (`panel.cpp:73`, `:87`), so it already starts on the last choice |
| FR-026 | The interface set stays | today `IMidiMapping`, `IDataExchangeReceiver` (`ctl.h:109-112`); `IDependent` comes from the base class (`update`, `ctl.h:96`) |
| Plan 4.8 | Slots `ecosystem`, `gravityKnob`, `gravityLabel`; selection `page` | fits: there is no other cached view in the controller but the banner |
| Plan 4.8 | `activePage_` at `controller.h:169` | holds |
| Plan 4.8 | `update()` runs `forEach(refreshGravityDisplay)` | `update` is `ctl.cpp:402-408`, `refreshGravityDisplay` `:410-423`. See D2 |
| Plan 7.3 VO-1 | `differs`; both open; first; Gravity knob or label; event anchor mode | holds by reading. Field `text` for the label (`ctl.cpp:420`), the tooltip for the knob (`:417`). Value, alpha and mouse state of the knob never change (`:411`) |
| Plan 7.3 VO-2 | `differs`; first closes; after-close; second | holds by reading: after the close the second window has neither the dependent nor its pointers |
| Plan 7.3 | "Iterum and Vorago have no tick" | holds: the controller has no timer. `EcosystemView` has one of its own (`eco.cpp:146-147`) |
| Plan 7.3 hooks | pages: the seven pages of the page strip; action "page" | holds, `uidesc:207`, `:211`, `:232`, `:281`, `:308`, `:337`, `:356`, `:391`; `kVoragoPageCount` = 7 (`panel.h:55`) |
| Plan 3.9 | Vorago 0 (:164) | holds, part 7 |
| Plan 4.11 | no candidate for Vorago | nothing found that needs an `X-` id |

**Differences for T020**

- **D1. A present test reads a seam after `terminate()`.** `T/unit/controller/editor_lifecycle_test.cpp:417-425` runs in the `afterTerminate` callback, with the editor still open, and requires `presetBrowserViewForTest() != nullptr` (:420-421).
  Plan 4.1 step 3 makes `terminate()` call `windows_.terminate()`, which drops every set; a seam that answers from `newest()` (step 7) is then null and the test is red. Plan 7.5 does not list it.
  Way out without a changed assertion: line 420 reads `Krate::Plugins::presetBrowserIn(Krate::Plugins::frameOf(editor))`; the callback already gets the editor. One row in `test-edits.md`, assertions the same.
  Second effect of the same step: `closing` runs in `terminate()`, so `closePresetBrowserIn` runs there. If the user opens the browser after that, the real `willClose` finds no set and does not close it, so its keyboard hook stays registered at the frame until the frame goes (`preset_browser_view.cpp:1037-1045`: the destructor needs a frame to take it off).
  Today `ctl.cpp:361` closes it. By reading, no headless test reaches this, because a browser without an attached frame registers no hook (:1027-1035). T150 decides whether that path counts.
- **D2. `gravityInert_` must not hang on a window.** It is written inside `refreshGravityDisplay` (`ctl.cpp:414`). When that becomes a function per window, the value is right only if a window exists. Compute it once in `update()` and in `firstOpen`, then show it with `forEach`.
- **D3. `EcosystemView` has no getter (PC8).** Part 5.
- **D4. The anchor mode's default is the last entry.** The list is Free, Keyed, Hybrid (`T/unit/controller/editor_layout_test.cpp:1458-1462`) and the default is Hybrid (2 of 0 to 2). "A list parameter goes to the next entry" (plan 3.6, case 1) must wrap to 0, or the event moves nothing and VO-1 and VO-2 stay green.

## 2. Members

| Member | Line in `ctl.h` | Kind (S1) | After |
|---|---|---|---|
| `presetManager_` | 155 | preset manager | controller |
| `updateChecker_` | 156 | update checker | controller |
| `cachedFrame_` | 158 | data from the processor | controller. It is reset at no open and no close today, and that stays |
| `dataExchangeReceiver_` | 159 | transport of that data | controller |
| `ecosystemView_` | 162 | view pointer | slot `ecosystem`. Its only reader is the seam at :143-145 |
| `updateBannerView_` | 163 | view pointer | shared solution (`banner(editor)`) |
| `activeEditor_` | 164 | "the" editor | gone |
| `gravityKnob_` | 165 | view pointer | slot `gravityKnob` |
| `gravityLabel_` | 166 | view pointer | slot `gravityLabel` |
| `anchorParamObserved_` | 168 | parameter watched for all windows | controller; set in `firstOpen`, null after `lastClose` |
| `activePage_` | 169 | selection | the page moves to the set (selection `page`); the member stays as "last chosen" |
| `gravityInert_` | 170 | mirror of a parameter | controller (D2) |

The sub-controller is made once per window by VSTGUI. Its members stay: `owner_`, `editor_`, `pages_`, `pageStrip_` (`panel.h:80-83`). `pages_` and `pageStrip_` are raw pointers into the template's fixed tree; there is no `UIViewSwitchContainer`, so nothing rebuilds them while the window is open.

There is no listener object, no watcher object, no controller timer and no editor counter.

## 3. `didOpen` and `willClose`

| `didOpen` | Statement | Goes to |
|---|---|---|
| :325 | `activeEditor_ = editor` | gone |
| :329 | look-up of the frame | `window.frame()` |
| :330-332 | `addPresetBrowser(*frame, *presetManager_, ...)` | `opened` |
| :335-340 | `getParameter(kResonanceAnchorModeId)`, `addDependent(this)` | `firstOpen` |
| :341 | `refreshGravityDisplay()` | `opened`, for this window; the inert flag before it (D2) |
| :344-346 | `updateChecker_->checkForUpdate(false)` | `opened` (plan 4.1 step 4) |
| :347-349 | `updateBannerView_->startPolling()` | gone, shared solution |

| `willClose` | Statement | Goes to |
|---|---|---|
| :355-358 | `removeDependent(this)`, null | `lastClose`. `lastClose` runs after the set is gone, and `forEach` skips it, so no late update reaches a dead view |
| :361 | `closePresetBrowserIn(frameOf(editor))` | `closing`. It unhooks the keyboard hook while the frame lives |
| :362-365 | banner: stop polling, null | gone, shared solution |
| :366-369 | null of the three views and `activeEditor_` | gone |

`created`: the page of the new window = `activePage_`. It runs in time: `createSubController("VoragoPanel")` (`uidesc:155`, `ctl.cpp:314-322`) is the first call that names the editor, and the pages and the strip read the page only later, in `verifyView`.
`tick`, `tickWindow`: empty.
`terminate()` (`ctl.cpp:135-147`): `windows_.terminate()` first; its `lastClose` does what :138-141 does by hand today. `updateChecker_` and `presetManager_` still live to the destructor (:142-145).

## 4. Callbacks and "the" editor

**Callbacks that capture a view, a frame or a window:** none in the controller or the sub-controller.

| Closure | Captures | Verdict |
|---|---|---|
| `ctl.cpp:126-128` state requester | the controller | stays |
| `ctl.cpp:129-132` load provider | the controller | stays |
| `ctl.cpp:174` mirror of a load | the controller | stays |
| `eco.cpp:146-147` timer of the view | the view itself | stays: the view owns the timer and stops it in `removed` and in its destructor (:135-140, :152-159) |

**An editor held by pointer:** `panel.h:81`. It is used for `openPresetBrowser(editor_)` (`panel.cpp:147`) and lives in the window's own tree. It stays and becomes the key for `windows_.of(editor_)`.

**Places that use "the" editor or "the" view**

| Place | Use | After |
|---|---|---|
| `ctl.cpp:325`, `:369` | write `activeEditor_` | gone |
| `ctl.cpp:385` | `presetBrowserViewForTest()` | `newestEditor()` inside `...ForTest` (D1) |
| `ctl.h:143-145` | `ecosystemViewForTest()` | `newest()` |
| `ctl.cpp:293` | `ecosystemView_` | slot of `editor` |
| `ctl.cpp:298-299` | `updateBannerView_` by reference | the overload with a slot |
| `ctl.cpp:416-422` | knob and label | every window |
| `panel.cpp:73`, `:87` | `owner_->activePage()` while building | page of the window |
| `panel.cpp:142-143` | pick: `setActivePage`, `applyPage(owner_->activePage())` | write the page of the window and the last chosen one; apply the page of the window |

`panel.cpp:87` fires `valueChanged` while the strip is built, so :142 writes the page back. With `created` in place the value is the same one, so nothing changes.
`createCustomView` handles `EcosystemView` (`ctl.cpp:292-295`) before the shared views; the order does not matter for the move.

## 5. The editor for the probe

**Template:** `"editor"` (`uidesc:153`), 1100 x 760, `sub-controller="VoragoPanel"`.
**Switch containers:** none.

**Pages the plugin shows itself:** seven siblings in `page-area` (`uidesc:209`), `uidesc-label` `page-0` (:211) to `page-6` (:391). They are driven by the page strip, a `CSegmentButton` (:207) that gets the tag 9100 in `panel.cpp:83`.
Drive it as `T/unit/controller/editor_layout_test.cpp:1338-1339`: `segment->setSelectedSegment(k); segment->valueChanged();`. Host edits: 0 (`panel.cpp:156-172`). `effect`: the index of the visible page container.

**Untagged views an FR names:** the Gravity label, `uidesc:186`, `uidesc-label="macro-gravity-label"`. By reading, its path is `0:CViewContainer/1:CViewContainer/0:CViewContainer/9:CTextLabel` (root, `concept-band`, `macros-left`, tenth child).
The Gravity knob is its neighbour, child 8 (`uidesc:185`), and has the tag 104 (`uidesc:50`, `kMacroGravityId`). The red run confirms both paths.

**Custom view classes**

| Class | Where | Getters that describe it |
|---|---|---|
| `Vorago::UI::EcosystemView` | `uidesc:190`; `eco.h:44` | **none.** `frame_`, `fade_`, `drawList_`, `lastSeq_` are private (`eco.h:146-152`). `hasTimerForTest()` (:60) says nothing about the picture; `onTimerForTest` (:64) changes the view |
| `Krate::Plugins::OutlineBrowserButton` | `uidesc:159` | `title()` (`outline_button.h:131`) |
| `Krate::Plugins::ArcKnob` | macros and pages | a `CControl`; the generic fields do |
| `Krate::Plugins::ZoomOptionMenu` | `uidesc:162` | a `COptionMenu`; the generic fields do |
| `Krate::Plugins::UpdateBannerView` | `uidesc:417` | visibility; no getter for the text (`message_`) |
| `Krate::Plugins::CheckForUpdatesButton` | `uidesc:171` | none (`checking_`, `showUpToDate_` are private, `update_banner_view.h:394-396`) |
| `Krate::Plugins::VersionLabel` | `uidesc:172` | none (`text_` is private, `update_banner_view.h:421`) |
| `Krate::Plugins::PresetBrowserView` | overlay, sibling of the root in the frame | `isOpen()`; it builds a tab bar with `getSelectedTab()` (`category_tab_bar.h:26`), buttons and labels |

**For T102: one read-only line in `eco.h`**, for example `[[nodiscard]] const EcosystemFrame* frameForTest() const noexcept { return frame_; }`.
`describe` then prints the contents (sequence, focus voice, active voices, agents, links), never the pointer. The fade table is left out: only the view's own timer moves it, and that is made in `attached` (`eco.cpp:142-150`), which the probe's comparisons never call.
Limit: the view draws straight from the controller's one `cachedFrame_` (`ctl.cpp:293`), so both windows describe the same bytes by construction. The getter proves that the view is bound, not that it repaints.

**Processor data:** one kind, `EcosystemFrame`. One delivery, "ecosystem frame", as `T/unit/controller/ecosystem_consumer_test.cpp:67-74`:

```cpp
Steinberg::Vst::DataExchangeBlock block{};
block.data = &frame;                       // a Vorago::EcosystemFrame
block.size = sizeof(Vorago::EcosystemFrame);
controller.onDataExchangeBlocksReceived(Vorago::kEcosystemFrameUserContextId, 1, &block, 0);
```

The second way, the message `"DataExchange"` through `notify` (same test, :97-107), ends in the same function (`ctl.cpp:262`); one delivery is enough. `showsProcessorData`: `EcosystemView` only.

**Controls that no event moves**

| View | What it shows | Proposal |
|---|---|---|
| PRESETS button, tag 9000 | a fixed face | exclusion |
| `VersionLabel`, `CheckForUpdatesButton` | version; the state of a check the user starts | exclusion |
| `ZoomOptionMenu`, no tag (-1) | the zoom step of its own window | no exclusion if zoom counts as live. Needs an event, or one rule for all nine plugins |
| `UpdateBannerView` | an update that was found; hidden in the seeded profile | the same |
| tagged controls of the closed preset browser (tags 1 to 5, and the dialog tags 10 to 31, `preset_browser_view.h:35-51`) | an overlay | the same: no parameter event reaches them |

The last three rows are not special to Vorago; T082, T083 and T120 decide them once.

**Parameters without a control:** 4 (`SustainPedal`) and 5 (`ChannelPressure`), `T/unit/controller/editor_lifecycle_test.cpp:225-233`.

**Seams that tick:** the controller has no tick, so none is missing.

## 6. Tests that touch what moves

There is no `presentation/` folder below `T/`.

| Test | Name used | After |
|---|---|---|
| `T/unit/controller/editor_lifecycle_test.cpp:237`, `:254` | `ecosystemViewForTest` (non-null while open, null after close) | name stays |
| same file `:238`, `:242`, `:255` | `presetBrowserViewForTest` | name stays |
| same file `:420` | the same, after `terminate()` | **needs an edit or a decision, D1** |
| same file `:241`, `:422` | static `openPresetBrowser(editor)` | stays |
| `T/integration/preset_browser_test.cpp:276`, `:291`, `:292`, `:299` | `presetBrowserViewForTest`; null after the close at :299 | name stays |
| `T/unit/controller/editor_layout_test.cpp:1321` | `ecosystemViewForTest` | name stays |
| same file `:1327`, `:1342` | `activePage()` | stays: "last chosen", and equal with one window |
| same file `:1437` | `presetBrowserViewForTest` | name stays |
| same file `:1488`, `:1495` | `gravityDisplayInertForTest` | name stays (D2) |
| `T/unit/controller/ecosystem_consumer_test.cpp:59`, `:75`, `:84`, `:94`, `:106`, `:117` | `cachedEcosystemFrame` | stays, controller data |
| `T/unit/controller/ecosystem_view_test.cpp:339`, `:513` | constructor of `EcosystemView` | stays |

`setActivePage`, `registerGravityViews`, `refreshGravityDisplay` and `VoragoPanelSubController` are called by no test (one comment, `editor_layout_test.cpp:5`), so new arguments break nothing.

**Other places for T150 and T020:** `plugins/vorago/CMakeLists.txt:36-37` lists the controller files one by one; the new `editor_views.h` goes beside them. `specs/krate-demo-phase19/plan.md:691-692` names `setActivePage` and `applyPage` (for `moved-names.md` when they change).

## 7. For W27

Parameter 0 is `kMasterGainId` (`plugins/vorago/src/plugin_ids.h:95`), control tag `MasterGain` = 0 (`uidesc:44`). **Confirmed:**

- Its control is the `CSlider` at `uidesc:164`, 90 x 16.
- Around it are the container `header` (`uidesc:157`) and the root template (`uidesc:153`). Neither is hidden, and the plugin hides only `page-0` to `page-6` (`panel.cpp:73`, `:184`), which are elsewhere in the tree.
- There is no switch container in this editor.
- The update banner lies over the header (`uidesc:417`, 0, 0, 1100 x 60) but is hidden from its constructor on (`update_banner_view.h:39`). If the profile of the run let an update be found, the banner would cover the slider; the seeded `update_state.json` prevents that.
