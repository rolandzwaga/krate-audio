# Krate Demo Phase 27: statements for compliance.md

`compliance.md` must hold the text below in full. Started by T020 on 2026-12-28; the later tasks fill in what is still open.

## IN-4

IN-4 (Innexus) is not shown red on the unfixed code. It is the only defect id without a red run (FR-023, FR-047).

- **The defect:** any close removes `sampleDropOverlay_`, the overlay of the window opened last (`plugins/innexus/src/controller/controller.cpp:1173-1178` at the phase base). So when the first window closes, the second one loses file drop.
- **The reason:** the removal asks `getFrame()`, which is null in a headless editor (FR-010), so the unfixed code does not reach it in a test.
- **Instead:** `Innexus_DropTargetPerWindow` proves the fixed form.

## Option menus and FR-045

The popup step of FR-045 covers every popup that opens without a platform window. An option menu does not: `COptionMenu::popup`, also the menus of the arp lane headers, the condition lane and the modulation grid.

- **The reason:** VSTGUI asks `getFrame()->getPlatformFrame()` for the menu (`extern/vst3sdk/vstgui4/vstgui/lib/controls/coptionmenu.cpp:540`), and a headless frame has none. Without a frame `popup` returns false; in a tree attached by hand it would read through null (`base-check.md` 3.1, shared E7). So no test of the probe opens one.
- **What covers the rest:** the plugins keep no state for an open menu. The pick arrives in a callback that belongs to the control. Rule W5 of the lint finds a static there.

## Markers beyond FR-046

Every `editor-window-ok` marker in the tree that the table of FR-046 does not list.

| File | Symbol | Reason in the marker | Why it is allowed |
|---|---|---|---|
| `plugins/shared/src/ui/window_watcher.h` | the counter behind `WindowWatcher::liveCountForTest()` | test counter, read by shared_tests only | It exists only while `KRATE_EDITOR_WINDOWS_TEST_COUNT` is defined, which `shared_tests` alone does. No published binary has it (plan 3.2) |

## Exclusions, by plugin

The view instances that the probe excludes (FR-043), each with its reason. The task that closes a plugin replaces "open".

| Plugin | Excluded instances and reasons |
|---|---|
| Vorago | `0:CViewContainer/0:CViewContainer/1:OutlineBrowserButton#9000`: the fixed face of the Presets button<br>`0:CViewContainer/0:CViewContainer/12:CheckForUpdatesButton`: the fixed face of a button<br>`0:CViewContainer/0:CViewContainer/13:VersionLabel`: the version<br>`0:CViewContainer/4:UpdateBannerView`: the notice of a newer version, for which no test sends a request<br>`1:PresetBrowserView/4:OutlineBrowserButton#1`: the fixed face of the Save button<br>`1:PresetBrowserView/5:OutlineBrowserButton#3`: the fixed face of the Import button<br>`1:PresetBrowserView/7:OutlineBrowserButton#5`: the fixed face of the Close button<br>`1:PresetBrowserView/8:CViewContainer/2:OutlineBrowserButton#10`: the fixed face of Save in the save dialog<br>`1:PresetBrowserView/8:CViewContainer/3:OutlineBrowserButton#11`: the fixed face of Cancel in the save dialog<br>`1:PresetBrowserView/9:CViewContainer/2:OutlineBrowserButton#20`: the fixed face of Delete in the delete dialog<br>`1:PresetBrowserView/9:CViewContainer/3:OutlineBrowserButton#21`: the fixed face of Cancel in the delete dialog<br>`1:PresetBrowserView/10:CViewContainer/2:OutlineBrowserButton#30`: the fixed face of Overwrite in the overwrite dialog<br>`1:PresetBrowserView/10:CViewContainer/3:OutlineBrowserButton#31`: the fixed face of Cancel in the overwrite dialog |
| Iterum | `0:CViewContainer/1:UIViewSwitchContainer[5]/0:CViewContainer/3:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[5]/0:CViewContainer/4:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[5]/0:CViewContainer/5:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[5]/0:CViewContainer/6:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/2:CViewContainer/3:VersionLabel`: the version<br>`0:CViewContainer/2:CViewContainer/4:CheckForUpdatesButton`: the fixed face of a button<br>`0:CViewContainer/2:CViewContainer/5:OutlineActionButton`: the fixed face of the Save Preset button<br>`0:CViewContainer/2:CViewContainer/6:OutlineActionButton`: the fixed face of the Presets button<br>`0:CViewContainer/3:UpdateBannerView`: the notice of a newer version, for which no test sends a request<br>`1:PresetBrowserView/4:OutlineBrowserButton#1`: the fixed face of the Save button<br>`1:PresetBrowserView/5:OutlineBrowserButton#3`: the fixed face of the Import button<br>`1:PresetBrowserView/7:OutlineBrowserButton#5`: the fixed face of the Close button<br>`1:PresetBrowserView/8:CViewContainer/2:OutlineBrowserButton#10`: the fixed face of a dialog button<br>`1:PresetBrowserView/8:CViewContainer/3:OutlineBrowserButton#11`: the fixed face of a dialog button<br>`1:PresetBrowserView/9:CViewContainer/2:OutlineBrowserButton#20`: the fixed face of a dialog button<br>`1:PresetBrowserView/9:CViewContainer/3:OutlineBrowserButton#21`: the fixed face of a dialog button<br>`1:PresetBrowserView/10:CViewContainer/2:OutlineBrowserButton#30`: the fixed face of a dialog button<br>`1:PresetBrowserView/10:CViewContainer/3:OutlineBrowserButton#31`: the fixed face of a dialog button<br>`2:SavePresetDialogView/0:CViewContainer/2:OutlineBrowserButton#100`: the fixed face of a dialog button<br>`2:SavePresetDialogView/0:CViewContainer/3:OutlineBrowserButton#101`: the fixed face of a dialog button<br>`0:CViewContainer/1:UIViewSwitchContainer[6]/0:CViewContainer/3:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[6]/0:CViewContainer/4:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[6]/0:CViewContainer/5:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[9]/0:CViewContainer/3:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[9]/0:CViewContainer/4:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[8]/0:CViewContainer/3:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[8]/0:CViewContainer/5:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[8]/0:CViewContainer/6:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[0]/0:CViewContainer/3:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[0]/0:CViewContainer/4:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[0]/0:CViewContainer/5:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[0]/0:CViewContainer/6:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[0]/0:CViewContainer/7:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[1]/0:CViewContainer/3:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[1]/0:CViewContainer/4:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[1]/0:CViewContainer/5:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[2]/0:CViewContainer/3:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[2]/0:CViewContainer/4:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[2]/0:CViewContainer/5:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[3]/0:CViewContainer/3:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[3]/0:CViewContainer/4:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[3]/0:CViewContainer/5:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[3]/0:CViewContainer/6:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[4]/0:CViewContainer/3:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[4]/0:CViewContainer/4:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[7]/0:CViewContainer/3:FieldsetContainer`: a fixed title and frame<br>`0:CViewContainer/1:UIViewSwitchContainer[7]/0:CViewContainer/4:FieldsetContainer`: a fixed title and frame |
| Gradus | `0:CViewContainer/2:CViewContainer/25:CViewContainer/0:OutlineActionButton`: the fixed face of the Presets button<br>`0:CViewContainer/2:CViewContainer/26:CViewContainer/0:OutlineActionButton`: the fixed face of the Save button<br>`0:CViewContainer/44:CViewContainer/7:CheckForUpdatesButton`: the fixed face of a button<br>`0:CViewContainer/44:CViewContainer/9:VersionLabel`: the version<br>`0:CViewContainer/46:UpdateBannerView`: the notice of a newer version, for which no test sends a request<br>`11:PresetBrowserView/4:OutlineBrowserButton#1`: the fixed face of the Save button<br>`11:PresetBrowserView/5:OutlineBrowserButton#3`: the fixed face of the Import button<br>`11:PresetBrowserView/7:OutlineBrowserButton#5`: the fixed face of the Close button<br>`11:PresetBrowserView/8:CViewContainer/2:OutlineBrowserButton#10`: the fixed face of a dialog button<br>`11:PresetBrowserView/8:CViewContainer/3:OutlineBrowserButton#11`: the fixed face of a dialog button<br>`11:PresetBrowserView/9:CViewContainer/2:OutlineBrowserButton#20`: the fixed face of a dialog button<br>`11:PresetBrowserView/9:CViewContainer/3:OutlineBrowserButton#21`: the fixed face of a dialog button<br>`11:PresetBrowserView/10:CViewContainer/2:OutlineBrowserButton#30`: the fixed face of a dialog button<br>`11:PresetBrowserView/10:CViewContainer/3:OutlineBrowserButton#31`: the fixed face of a dialog button<br>`12:SavePresetDialogView/0:CViewContainer/4:OutlineBrowserButton#100`: the fixed face of a dialog button<br>`12:SavePresetDialogView/0:CViewContainer/5:OutlineBrowserButton#101`: the fixed face of a dialog button |
| Innexus | open (T180) |
| Membrum | open (T190) |
| Disrumpo | open (T201) |
| Ruinae | open (T212) |
| Seraphis | open (T220) |
| Profundum | open (T230) |

## Other editor bugs

Candidates of another class (FR-067, plan 4.11). The outcome is `red` (the bug is then fixed, with a changelog entry), `not a bug` (the test was green on the unfixed code), or "waits for the user" with what the fix would need.

| Id | Candidate | Test | Outcome |
|---|---|---|---|
| X-DI-1 | Disrumpo: with Spectrum Mode on Dry or Both, a new window draws Wet until the mode changes | `Disrumpo_SpectrumModeAtOpen` | open |
| X-IT-1 | Iterum: controls of a page that is built again while the window is open show their hidden state only after the next change | `Iterum_RebuiltPageKeepsVisibility` | not a bug |
| X-IN-1 | Innexus: the playback position reaches the small envelope display but not the overlay | `Innexus_OverlayShowsPlayback` | open |
| X-IN-2 | Innexus: the modulator rate knob gets another tag while the views are built, but not the value of that parameter | `Innexus_ModRateKnobValue` | open |
| X-GR-1 | Gradus: controls that depend on the source are not dimmed at open with Source = Sequencer | `Gradus_SourceDimmingAtOpen` | red |
| X-GR-2 | Gradus: a depth knob of the speed curves does not show its own parameter | `Gradus_SpeedCurveDepthKnobs` | red |
| X-GR-3 | Gradus: the header of the Delay lane does not show the lane's speed | `Gradus_DelayLaneSpeedInHeader` | red |
| X-GR-4 | Gradus: Copy and Paste of a lane do nothing, also with one window: the lanes never give the callbacks to their header (`plugins/shared/src/ui`) | `Gradus_LaneHeadersOfferCopyAndPaste` | red |
| X-RU-1 | Ruinae: the harmonizer rows of unused voices are not dimmed when the page is built | `Ruinae_HarmonizerRowsDimmedAtOpen` | open |
| X-RU-2 | Ruinae: the lanes do not show the Euclidean overlay when the page is built with Euclidean on | `Ruinae_EuclideanOverlayAtOpen` | open |
| X-RU-3 | Ruinae: the same as X-GR-4 | `Ruinae_LaneHeadersOfferCopyAndPaste` | open |
| X-IN-3 | Innexus: one press on the modulator's Sync sends the host every edit twice | `Innexus_SyncPressIsOneEdit` | open |
| X-IN-4 | Innexus: with the shared buffer and a stopped host, the displays come back again and again | `Innexus_StoppedHostClearsDisplaysOnce` | open |
| X-IT-2 | Iterum: one press on a time sync control sends the host every edit twice, as X-IN-3 | `Iterum_SyncPressIsOneEdit` | red |
| X-DI-2 | Disrumpo: the morph pad does not follow the type of a node | `Disrumpo_MorphPadFollowsNodeType` | open |
| X-DI-3 | Disrumpo: the morph pad does not follow the selected node | `Disrumpo_MorphPadFollowsSelectedNode` | open |
| X-DI-4 | Disrumpo: one pick in the menu of four type pages is two gestures for the host | `Disrumpo_ShapeMenuPickIsOneEdit` | open |

## Plugins without a fix

The plugins in which nothing was fixed, so that their changelog gets no entry (FR-057). Open until the plugin groups are closed.
