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
| Vorago | open (T150) |
| Iterum | open (T160) |
| Gradus | open (T170) |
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
| X-IT-1 | Iterum: controls of a page that is built again while the window is open show their hidden state only after the next change | `Iterum_RebuiltPageKeepsVisibility` | open |
| X-IN-1 | Innexus: the playback position reaches the small envelope display but not the overlay | `Innexus_OverlayShowsPlayback` | open |
| X-IN-2 | Innexus: the modulator rate knob gets another tag while the views are built, but not the value of that parameter | `Innexus_ModRateKnobValue` | open |
| X-GR-1 | Gradus: controls that depend on the source are not dimmed at open with Source = Sequencer | `Gradus_SourceDimmingAtOpen` | open |

## Plugins without a fix

The plugins in which nothing was fixed, so that their changelog gets no entry (FR-057). Open until the plugin groups are closed.
