# UI zoom for every Krate plugin: implementation plan

Status: plan, not started. Written 2026-11-29.

Goal: every plugin editor offers a user zoom of 100 / 125 / 150 / 175 / 200 %. The work is split into one
shared phase (Phase 0) and one phase per plugin, so each plugin can be built, tested in a host and approved
on its own. Gradus is first.

## 1. Rulings already made (user, 2026-11-29)

| ID | Ruling |
|---|---|
| R1 | Steps are 100, 125, 150, 175 and 200 %, the same five in every plugin. |
| R2 | The zoom is remembered **per plugin, per computer**. It is not a parameter and is never written to the project or preset state. |
| R3 | Every plugin offers all five steps. Because a zoomed editor can be larger than the screen, the zoom control sits in the **top-left area** of the editor so the user can always reach it to shrink back. |
| R4 | The control type (segment button or dropdown) and its exact position are decided **per plugin**, at that plugin's design gate (section 6). |
| R5 | Each plugin is a separate phase with its own host test by the user. Shared code is written once, in Phase 0. |
| R6 | Profundum's zoom becomes remembered like every other plugin's (R2). This replaces the Phase 12 ruling of 2026-10-23 ("kept for the session, not saved"). |
| R7 | Profundum gets the fifth step, 175 %: five cells in the existing 168 px control (33.6 px per cell, above the D7 minimum of 24 px). |
| R8 | Profundum keeps the SDK right-click "UI Zoom" menu, connected to the shared code so a pick from it is saved and both zoom controls follow. It is the only plugin with that menu. |
| R9 | Profundum's header zoom control moves left so it ends at or before x = 900 (the R3 limit). No exception is recorded. |

## 2. What VSTGUI already does, and what it does not

Facts from the vendored SDK (`extern/vst3sdk/vstgui4/vstgui/`), read for this plan:

- `VST3Editor::setZoomFactor(double)` (`plugin-bindings/vst3editor.cpp:600-614`) calls `CFrame::setZoom`
  (`lib/cframe.cpp:248-275`), which puts one scale transform on the frame and resizes the window. Child views
  keep their 100 % coordinates; drawing and mouse positions are scaled by the frame.
- The host's display scale (`IPlugViewContentScaleSupport`) multiplies with the zoom
  (`vst3editor.cpp:575-596`), so HiDPI needs no extra work.
- A zoom factor set **before** the editor opens is used when the frame is built (`vst3editor.cpp:2056-2094`),
  so a remembered zoom opens at the right size in one step.
- No plugin `.uidesc` uses a bitmap, so everything stays sharp at every step.

Four things VSTGUI does **not** handle. Each one shapes the shared code:

1. **`frame->getViewSize()` is the zoomed size, but child views are placed in unzoomed coordinates.** Every
   plugin sizes its overlays (preset browser, save dialog, expanded ADSR) with `frame->getViewSize()` in
   `didOpen`, and three views use it to keep a popup inside the window. With a zoom above 100 % those
   rectangles are too large. The call sites are listed per plugin in section 7.
2. **A refused resize leaves the editor inconsistent.** `CFrame::setSize` (`cframe.cpp:921-946`) asks the host
   through `VST3Editor::requestResize` (`vst3editor.cpp:628-638`). If the host refuses, or there is no
   `IPlugFrame` (every headless test today), `CFrame::setZoom` restores the old transform, but
   `VST3Editor::zoomFactor` already holds the new value (`vst3editor.cpp:605`). Profundum's zoom test passes
   because it reads only that stored value.
3. **There is no cross-platform way to read the screen size** (no such API in `vstgui/lib`). That is why R3
   is a placement rule and not an automatic cap.
4. **The SDK's built-in right-click "UI Zoom" menu fires on every right mouse-down**
   (`vst3editor.cpp:864-888`). Gradus, Iterum, Disrumpo, Ruinae and the shared arp lanes use right-click for
   their own gestures, so the shared code does **not** call `setAllowedZoomFactors`. Profundum, which has it
   today, is handled at its own gate (section 7.9).

## 3. Design of the shared code

All new code lives in `plugins/shared/` and `tests/test_helpers/`. A plugin integration is then three small
C++ edits, one `.uidesc` edit and one test.

### 3.1 Files

| File | New / changed | Purpose |
|---|---|---|
| `plugins/shared/src/ui/editor_zoom.h` | new | The five steps, the design-rectangle helper, the settings store API. |
| `plugins/shared/src/ui/editor_zoom_store.cpp` | new | Reads and writes the remembered zoom. |
| `plugins/shared/src/ui/zoom_control_view.h` | new | The two zoom controls and their factory function. |
| `plugins/shared/src/ui/krate_vst3_editor.h` | changed | Zoom API on the editor every plugin already uses. |
| `plugins/shared/tests/test_editor_zoom.cpp` | new | Unit tests of the three files above. |
| `tests/test_helpers/editor_zoom_probe.h` | new | One call that tests a plugin's zoom integration. |
| `tests/test_helpers/editor_screenshot.h` | changed | `writeZoomShots`: review images at each step. |
| `tests/test_helpers/scoped_settings_dir.h` | new | `ScopedSettingsDirRedirect`, moved out of `plugins/shared/tests/test_update_checker.cpp:83-116` so both test files use it. |
| `tools/lint-plugin-editor-baseline.js` | changed | A ratchet: each plugin that has zoom must keep its wiring (section 3.6). |

Before creating any class, search for its name in `dsp/` and `plugins/` (ODR rule in the root `CLAUDE.md`).

### 3.2 `editor_zoom.h`

```cpp
namespace Krate::Plugins {

inline constexpr std::array<double, 5> kEditorZoomSteps{1.0, 1.25, 1.5, 1.75, 2.0};

/// Index of the step nearest to `factor`.
[[nodiscard]] int nearestEditorZoomStep(double factor) noexcept;

/// `viewSize` divided by the scale of `transform`: the rectangle a child view must use to cover the editor.
[[nodiscard]] VSTGUI::CRect designRectOf(const VSTGUI::CRect& viewSize, const VSTGUI::CGraphicsTransform& transform);

/// designRectOf(frame.getViewSize(), frame.getTransform()). Use this wherever code used frame->getViewSize().
[[nodiscard]] VSTGUI::CRect frameDesignRect(const VSTGUI::CFrame& frame);

/// The remembered step for `pluginName`; 0 (100 %) when nothing is stored or the file is unreadable or invalid.
[[nodiscard]] int loadEditorZoomStep(const std::string& pluginName);
void saveEditorZoomStep(const std::string& pluginName, int step);

/// Tests only: keep the values in memory for this process, so no test reads or writes the user's settings.
void useInMemoryEditorZoomStoreForTest(bool on);

}
```

- `frameDesignRect` divides by the frame **transform**, not by `CFrame::getZoom()`: a zoom applied at open
  sets the transform without updating `getZoom()` (`vst3editor.cpp:2079-2081`).
- The store file is `Platform::getAppSettingsDirectory(pluginName) / "ui_state.json"`
  (`plugins/shared/src/platform/preset_paths.cpp:53`), next to the update checker's `update_state.json`, with
  the content `{"zoom_percent": 150}`. A percent integer survives a later change of the step list; load snaps
  it to the nearest step. `nlohmann_json` is already linked (`plugins/shared/CMakeLists.txt:109`).
- `pluginName` is the same string the plugin's update config uses (for Gradus,
  `plugins/gradus/src/update/gradus_update_config.h:10`), so both files share one directory.
- All calls are on the UI thread. Nothing here is reachable from the audio thread.

### 3.3 `KrateVST3Editor` zoom API (`krate_vst3_editor.h`)

```cpp
/// Call once, right after construction in createView. Loads the remembered step and applies it before the
/// frame exists, so the editor opens at that size.
void enableZoom(std::string pluginName);

[[nodiscard]] bool zoomEnabled() const noexcept;
[[nodiscard]] int zoomStep() const noexcept;

/// Clamps `step`, applies it, checks that the frame took it, saves it, and refreshes every zoom control.
void setZoomStep(int step);

void registerZoomControl(IEditorZoomControl* control);
void unregisterZoomControl(IEditorZoomControl* control);
```

Required behaviour of `setZoomStep`:

1. Call `setZoomFactor(kEditorZoomSteps[step])`.
2. If a frame exists and its transform scale is not `step factor x getContentScaleFactor()`, the host refused
   the resize (section 2, point 2): call `setZoomFactor` with the previous step, do not save, and leave the
   controls on the previous step.
3. Otherwise save the step and call `refreshZoomDisplay()` on each registered control.

`setZoomStep` must save and refresh even when the editor is already at that factor. `VST3Editor::setZoomFactor`
returns early in that case (`vst3editor.cpp:602-603`), and Profundum's right-click menu (R8) sets the factor
before `setZoomStep` is called (section 7.9).

`IEditorZoomControl` is a one-method interface (`virtual void refreshZoomDisplay() = 0;`) declared in
`editor_zoom.h`.

The editor never calls `setAllowedZoomFactors` (section 2, point 4).

### 3.4 The two controls (`zoom_control_view.h`)

Both subclass a stock VSTGUI control, so each plugin styles them in its own `.uidesc` with the same
attributes it already uses for its segment buttons and dropdowns. VSTGUI applies the attributes of the
`class` named in the `.uidesc` to a view returned by `createCustomView`
(`uidescription/uidescription.cpp:682-688`).

| Custom view name | C++ class | Base | For |
|---|---|---|---|
| `ZoomSegments` | `ZoomSegmentButton` | `VSTGUI::CSegmentButton` | Editors with about 190 px of free width in the top-left area. |
| `ZoomMenu` | `ZoomOptionMenu` | `VSTGUI::COptionMenu` | Dense editors: about 54 x 18 px, shows the current step, opens a five-entry menu. |

```cpp
/// Returns the control for "ZoomSegments" / "ZoomMenu", nullptr for any other name.
VSTGUI::CView* createZoomControlView(VSTGUI::UTF8StringPtr name, const VSTGUI::UIAttributes& attributes,
                                     VSTGUI::VST3Editor* editor);
```

Rules for both classes:

- The constructor builds the five entries ("100%" .. "200%") from `kEditorZoomSteps`. The control has no
  tag (`-1`) and no listener, so it can never reach `performEdit`.
- `valueChanged()` is overridden to call `editor->setZoomStep(selected index)`.
- The constructor registers with the editor and shows the current step; the destructor unregisters. (Not
  `attached()` / `removed()`: a headless editor never attaches its views, and `VST3Editor::close` destroys every
  view while the editor is alive. Found in Phase 0.)
- `editor` is `dynamic_cast` to `KrateVST3Editor`. When that fails or zoom is not enabled (several test
  helpers build a plain `VSTGUI::VST3Editor`, for example `tests/test_helpers/shared_editor_views_probe.h:55`),
  the control is still created, shows 100 % and ignores clicks. It must never return `nullptr` for its own
  name and never crash.
- Example `.uidesc` lines (colours and fonts are the plugin's own tokens):

```xml
<view custom-view-name="ZoomSegments" class="CSegmentButton" origin="500, 8" size="190, 20"
      style="horizontal" selection-mode="Single" font="..." text-color="..." tooltip="Editor zoom"/>
<view custom-view-name="ZoomMenu" class="COptionMenu" origin="216, 4" size="54, 18"
      font="..." font-color="..." back-color="..." frame-color="..." tooltip="Editor zoom"/>
```

Verified in Phase 0: the `CSegmentButton` creator replaces the entries only when the `.uidesc` gives
`segment-names` (`uidescription/viewcreator/segmentbuttoncreator.cpp:156-158`), and the `COptionMenu` creator
only sets style bits. `test_editor_zoom.cpp` asserts five entries and the `.uidesc` styling on controls built
through a real `UIDescription`.

### 3.5 Test support

**`tests/test_helpers/editor_zoom_probe.h`**: one function a plugin's test calls.

```cpp
struct EditorZoomExpectation {
    const char* pluginName;        // as passed to enableZoom
    const char* templateName;      // "editor"
    int controls = 1;              // zoom controls in the template
};

/// Opens the plugin's editor headlessly with a stub host frame and checks the whole zoom contract.
void exerciseEditorZoom(Steinberg::Vst::EditController& controller, const std::string& uidescAbsolutePath,
                        const EditorZoomExpectation& expect);
```

The probe builds the `KrateVST3Editor` itself and calls `enableZoom(expect.pluginName)`, as every existing editor
test builds its editor from an absolute `.uidesc` path; a plugin's `createView` uses the bundle-relative
`"editor.uidesc"`, which a test executable cannot resolve. The lint (3.6) checks that `createView` calls
`enableZoom`.

Two facts of a headless editor shape the probe (found in Phase 0): its views are never attached, so they have no
parent links and the probe walks down from the frame to find a control's rectangle; and a stub host must accept the
open and refuse only later, because a frame whose first size was refused stays 0 x 0 and zooms without a resize.

It checks, with the in-memory store switched on:

1. The built tree holds exactly `expect.controls` zoom controls, each with five entries.
2. For every step, driven through each control: `editor->zoomStep()` is the step, the frame transform scale is
   the step factor, every zoom control shows the step, and the store holds it.
3. **Reachability (R3):** each control's rectangle, in template coordinates, lies inside
   `kZoomReachableDesignWidth = 900` by `kZoomReachableDesignHeight = 450`. At 200 % that is 1800 x 900
   pixels, which fits a 1920 x 1080 screen with room for the host's window frame. A plugin may pass a
   different pair only by a recorded user ruling.
4. Closing and reopening builds an editor that starts at the stored step.
5. `controller.getParameterCount()` is the same before and after, and the editor's component handler saw no
   `beginEdit` / `performEdit` / `endEdit`.
6. With the stub host frame set to refuse `resizeView`, a step change leaves the step, the controls and the
   store unchanged (section 3.3, behaviour 2).

The stub `IPlugFrame` answers `resizeView` by calling `view->onSize(newSize)` and returning `kResultTrue`, as
a host does. `plugins/shared/tests/test_x11_frame_lifecycle.cpp` already has a stub frame to copy from.

**`writeZoomShots(root, dir)`** in `editor_screenshot.h`: writes `zoom-125.png`, `zoom-150.png`,
`zoom-175.png` and `zoom-200.png` of the template root, using the existing `writeShot(root, rect, file, scale)`
with the step as the scale. A draw context scaled by the step is what the frame zoom does, so these show
soft hairlines and clipped text without a host. They are review images written to a temp directory, never
committed and never asserted on.

### 3.6 Lint ratchet

`tools/lint-plugin-editor-baseline.js` gets a list `ZOOM_PLUGINS` (empty after Phase 0, one name added per
plugin phase). For each listed plugin it requires: `enableZoom(` and `createZoomControlView(` in the
controller sources, at least one `ZoomSegments` or `ZoomMenu` in `editor.uidesc`, a call of
`exerciseEditorZoom` in its tests, and **no** `frame->getViewSize()` / `getFrame()->getViewSize()` in its
`src/`. When the last plugin is done the list is replaced by "every directory under `plugins/`" (section 8).

## 4. Phase 0: shared code (about half a day)

Branch: one branch for the whole roadmap, created from `origin/main` (for example `feature/ui-zoom`).

| Step | Work | Verify |
|---|---|---|
| 0.1 | Move `ScopedSettingsDirRedirect` to `tests/test_helpers/scoped_settings_dir.h`; `test_update_checker.cpp` includes it. | `shared_tests` update-checker cases still green. |
| 0.2 | Write `test_editor_zoom.cpp` first (red): `nearestEditorZoomStep`; `designRectOf` at each step; store round trip, missing file, corrupt file, out-of-range value, value between steps (all against a redirected settings directory); in-memory mode touches no file. | Fails to compile or fails. |
| 0.3 | Implement `editor_zoom.h` and `editor_zoom_store.cpp`. | 0.2 cases green. |
| 0.4 | Add the control cases (red): each control built through a real `UIDescription` with a `class` attribute has five entries; a plain `VST3Editor` gives an inert control; with a `KrateVST3Editor` and the stub host frame, `valueChanged` changes the step, both controls follow, the store is written; a refusing host frame changes nothing. | Red. |
| 0.5 | Implement the `KrateVST3Editor` zoom API and `zoom_control_view.h`. | 0.4 green. |
| 0.6 | Write `editor_zoom_probe.h` and `writeZoomShots`. A `shared_tests` case runs the probe against a small test `.uidesc` that places one control of each kind. | Green. |
| 0.7 | Add the empty `ZOOM_PLUGINS` ratchet to the lint, with a new `--self-test` mode that checks the zoom rules on generated fixtures; CI runs both (`.github/workflows/ci.yml`). A plugin whose `.uidesc` already places a zoom control is checked even before it is listed. | `node tools/lint-plugin-editor-baseline.js` and its self-test pass. |
| 0.8 | Build with zero warnings, then gate. `krate_vst3_editor.h` and `editor_screenshot.h` are **modified** shared headers: every plugin's controller and every plugin's screenshot case compiles them, so every plugin test target is rebuilt once. Run `node tools/affected-tests.js` first to see the reach, then `node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' <the executables it names>`. | `GATE GREEN`. |
| 0.9 | `./tools/run-clang-tidy.ps1 -Target shared -BuildDir build/windows-ninja` (changed files only), `node tools/check-portability.js`. | No warnings. |

No pluginval in Phase 0: no plugin's behaviour changes until a plugin calls `enableZoom`.

Phase 0 ends with no user-visible change. Commit when the user approves; never push.

## 5. The per-plugin procedure

Every plugin phase follows these nine steps. Section 7 lists what is specific to each plugin.

| Step | Work | Verify |
|---|---|---|
| P.1 | **Design gate (user decides, R4).** Read the header in the `.uidesc` (not only the screenshot: hidden views such as Innexus's Latency selector take space too), propose a control type and position; the user confirms or changes it. Then place it with an XSLT stylesheet `specs/ui-zoom/xslt/<plugin>-zoom.xsl`, applied to one element only: `npx xslt3` to a temp file, `node specs/ui-zoom/xslt/splice-block.js <uidesc> <xslt-out> <spliced> '<opening-tag prefix>'`, then prove the splice with `npx xslt3 -xsl:specs/ui-zoom/xslt/identity.xsl` on the spliced file and `cmp` against the XSLT output (a whole-file XSLT pass reformats hundreds of unrelated lines). | User's answer recorded in section 6; `cmp` identical. |
| P.2 | **Failing test first.** Add `<Plugin>_EditorZoom` to the plugin's editor test file; it calls `exerciseEditorZoom`. | Red: no zoom control in the tree. |
| P.3 | **Wire the controller.** (a) `createView`: `editor->enableZoom("<PluginName>")`. (b) `createCustomView`: `if (auto* z = Krate::Plugins::createZoomControlView(name, attributes, editor)) return z;` beside the `createSharedEditorView` call. (c) Replace every `frame->getViewSize()` with `Krate::Plugins::frameDesignRect(*frame)` (sites in section 7). | Builds with zero warnings. |
| P.4 | **Zoom audit of the plugin's own views.** Review each site section 7 lists for the plugin, and grep its `src/` for `getViewSize()` on a frame, `getCurrentMouseLocation`, `COffscreenContext`, `requestResize` and `setEditorSizeConstrains`. A value that is compared with or added to child coordinates must be in design coordinates. | Each site noted as safe or fixed, with a test for each fix. |
| P.5 | **Build and gate.** Build the plugin and its test target, then `node tools/run-gate.js --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' <plugin>_tests` (default scope: the cases the change reaches). If a shared header was modified in P.4, `node tools/header-consumers.js --tag '[<plugin>]'` names the other executables to add. | `GATE GREEN`; `<Plugin>_EditorZoom` green. |
| P.6 | **Review images.** Add a hidden `[.][zoom-shots]` case (or extend the plugin's `[.][screenshots][site]` case) that calls `writeZoomShots`; read the four PNGs. Look for clipped text, overlapping controls, and hairlines that turn soft at 125 % and 175 %. | Findings fixed or listed for the user. |
| P.7 | **Static checks.** pluginval at strictness 5 (the editor changed, so it can see the change); `./tools/run-clang-tidy.ps1 -Target <plugin> -BuildDir build/windows-ninja`; `node tools/lint-plugin-editor-baseline.js` with the plugin added to `ZOOM_PLUGINS`; `node tools/check-portability.js`. | All pass. |
| P.8 | **Documentation.** `CHANGELOG.md` bullet (add to the unreleased entry; if the top entry is already released on `origin`, bump the minor version in `version.json` and open a new entry); a "Zoom" paragraph in `MANUAL.md` where the plugin has one; one line in the plugin's `CLAUDE.md`; `node tools/gen-screenshots.js <plugin>` because the editor changed. Grep the plugin's tests for the changed doc paths: some tests read the manual. | Docs tests green; images refreshed. |
| P.9 | **Host test by the user** (checklist below), then commit on approval. Never push. | User's approval. |

### Host test checklist (Plugin Buddy, about 10 minutes per plugin)

1. Open the editor: it opens at 100 % (first run) and the zoom control shows 100 %.
2. Pick each of the five steps: the window resizes at once, nothing is cut off, text is sharp.
3. At 150 %: turn a knob, drag a slider, open every dropdown and popup, open the preset browser and the save
   dialog (centred, fully visible), hover for a tooltip, type into a text field if the plugin has one.
4. Use the plugin's own right-click gestures: no extra "UI Zoom" menu appears.
5. At 200 %: the zoom control is still on screen; go back to 100 %.
6. Set 150 %, close and reopen the editor: it opens at 150 %.
7. Remove the plugin and load a new instance: it opens at 150 %.
8. Save the project at 150 %, set 100 %, reload the project: the zoom stays at 100 % (it is not in the project).
9. Open two instances: changing one does not resize the other.

If step 6 or 7 opens at the wrong window size in a host, the fallback is to apply the stored step in `didOpen`
(Profundum's current, working path: `plugins/profundum/src/controller/controller.cpp:1044-1048`) instead of
before the frame exists. Read the host's resize calls before switching.

## 6. Control type and position per plugin

Proposals from the current screenshots (`plugins/<plugin>/images/`). Positions are in 100 % editor
coordinates and are confirmed or changed at each plugin's P.1 gate. "Reachable" means inside 900 x 450
(section 3.5, check 3).

| Plugin | Editor | At 200 % | Proposal | Why |
|---|---|---|---|---|
| Gradus | 1100 x 816 | 2200 x 1632 | **Dropdown** labelled "Zoom", first control of the Pattern row at (8, 13) in that row, 56 x 18; every other control of the row moves right by 64 | **Ruled by the user 2026-11-29**: the UI is crowded, so a dropdown, left of Pattern, labelled like every control in the row. |
| Innexus | 800 x 1035 | 1600 x 2070 | **Dropdown** labelled "Zoom" after the title, header (186, 15), 56 x 18; the title labels trimmed to 170 px | **Ruled by the user 2026-11-29.** The Load-to-Gain gap first proposed is taken by the Latency selector (Sidechain mode), so no segment button fits. |
| Ruinae | 1400 x 800 | 2800 x 1600 | **Segments** (100/125/150/175/200 %), unlabelled, right of Save at (630, 8), 230 x 25, styled like the SOUND/MOD/FX/SEQ tabs; nothing else moves | **Ruled by the user 2026-11-29.** Free from Save (ends x 610) to the settings gear (x 1308). The settings drawer is not reachable at 200 %. |
| Vorago | 1100 x 760 | 2200 x 1520 | **Dropdown** labelled "Zoom" (label-left, like Voices / Seed) right after PRESETS: label (222, 11, 40 x 14), menu (266, 9, 56 x 18). Room made by narrowing the Gain and Saturation sliders 120 → 90, the Seed menu 80 → 72 and the Saturation label 70 → 60, and shifting the controls after PRESETS right | **Ruled by the user 2026-11-29.** The gap after PRESETS is only 48 px and every header control carries a label. |
| Disrumpo | 1000 x 830, resizable | 2000 x 1660 | **Dropdown** labelled "Zoom" after the title, styled like the header's Bands / OS Max menus: label (130, 5, 60 x 15) above the menu (130, 23, 60 x 20); the title label trimmed 200 → 110 (its text ends near x 125); nothing else moves | **Ruled by the user 2026-11-29.** The gap first proposed is gone (Check for Updates ends at 550, the version starts at 560); the title label had 125 px of empty width. **Free resize (ruled the same day): a zoom pick keeps the user's dragged size, scaled** (what `CFrame::setZoom` does), and the drag limits scale with it. |
| Membrum | 1280 x 800 | 2560 x 1600 | **Segments** (100/125/150/175/200 %), unlabelled, in the top strip of the middle column: (8, 4), 240 x 20 in the `EditorDefault` middle column, right after the selected-pad `UIViewSwitchContainer`, so it draws over the strip of both its templates (editor x 648 to 888); styled like Membrum's accent-framed menus | **Ruled by the user 2026-11-29.** No header; the strip left of the Advanced button (x 952) is free in both views; the "Advanced" button sits beyond x = 900. Outside the switch container on purpose: one control for both views, not rebuilt by a Simple/Advanced toggle, and seen by the headless probe (a switch container builds no template until attached; the first try inside both templates read 0 controls). Its overlap with the switch container is in `tests/uidesc_overlaps_allowed.json`. |
| Iterum | 940 x 608 | 1880 x 1216 | **Dropdown** with a "Zoom" label above it, between the logo and the mode tabs: label (128, 6, 56 x 12), menu (128, 20, 56 x 24), styled like Iterum's other dropdowns. The mode tab strip moves from (130, 790 wide) to (194, 726 wide): 72.6 px per tab instead of 79 | **Ruled by the user 2026-11-29.** The footer is off-screen at 175 % and 200 % on 1080p. |
| Seraphis | 1000 x 700 | 2000 x 1400 | **Dropdown** labelled "Zoom" right after the wordmark: label (118, 9, 28 x 14), menu (148, 7, 50 x 18). Re-pack: wordmark box 112 → 100, Gain slider 110 → 80, Voices menu 56 → 50, Limit 70 → 60, the three header freeze toggles 88/90/88 → 80; the controls between shift; version and PRESETS stay | **Ruled by the user 2026-11-29.** The header is packed edge to edge and every control carries a label. |
| Profundum | 960 x 600 | 1920 x 1200 | Keep its **segments** (header and SETTINGS tab), now five cells in the same 168 px (R7); header control moved left to end at or before x = 900 (R9) | Already shipped and ratified; rulings R6-R9 made 2026-11-29. |

## 7. Plugin phases

Recommended order after Gradus runs from least to most risk. The phases are independent, so the user can
reorder them. Times are agent working time; add the 10-minute host test.

### 7.1 Gradus (first; 2 to 3 hours)

- `createView`: `plugins/gradus/src/controller/controller.cpp:256-264`.
- `createCustomView`: `controller.cpp:266-313`.
- Overlay sites to change to `frameDesignRect`: `controller.cpp:329` (preset browser `:333-335`, save dialog
  `:338-341`).
- Audit sites: the speed-curve overlays (`controller_verify_view.cpp:868-919`) take their rectangle from
  `detailStrip_->getViewSize()`, which is already in design coordinates: expected safe, confirm in the review
  images. `src/ui/midi_delay_lane_editor.h` and `src/ui/piano_roll_view.h` handle right-click. The shared arp
  lane headers pop up menus at `localToFrame` positions (`plugins/shared/src/ui/arp_lane_header.h:241, 515,
  560`, `enum_popup_arp_lane.h:414-427`) and show tooltips through `translateToGlobal`
  (`arp_lane_header.h:291`); `COptionMenu::popup(frame, where)` adds the menu to the frame as a child, so
  design coordinates are correct: expected safe, confirm in the host test (checklist step 3).
- Test file: `plugins/gradus/tests/unit/ui/editor_lifecycle_test.cpp` (add `Gradus_EditorZoom`).
- `.uidesc`: the header is the top of the `editor` template (`resources/editor.uidesc:140`); the footer
  container is at `:635`.
- Gradus is the first real use of the shared code. Anything the shared code got wrong is fixed in
  `plugins/shared/` here, with a shared test, not worked around in Gradus.

### 7.2 Innexus (1 to 2 hours)

- `createView`: `plugins/innexus/src/controller/controller.cpp:930`.
- Overlay sites: `controller.cpp:1102` (preset browser `:1107`, save dialog `:1112`, expanded ADSR overlay
  `:1120`, and a full-frame view built from `frameSize.getWidth()/getHeight()` at `:1128`).
- The shared `ADSRExpandedOverlayView` sizes its panel from the rectangle it is given
  (`plugins/shared/src/ui/adsr_expanded_overlay.h:118-120`), so the call site fix is enough.
- 800 x 1035 is taller than a 1080p screen at 125 %. The reachability rule covers this; say so in the manual.

### 7.3 Vorago (1 to 2 hours)

- `createView`: `plugins/vorago/src/controller/controller.cpp:277`. Overlay site: `:398`.
- The root sub-controller `VoragoPanelSubController` claims only controls with a `session-tag`; the zoom
  control has none and must stay that way.
- The binding tests count registered IDs bound in the `.uidesc`; a tag-less custom view does not change them.
  Run them.

### 7.4 Seraphis (2 hours, header re-pack included)

- `createView`: `plugins/seraphis/src/controller/controller.cpp:445`. Overlay site: `:622`.
- `src/ui/cloud_view.cpp:363` draws into a `COffscreenContext` at scale 1. Read the surrounding code: if it
  is a test-only probe it needs nothing; if it feeds the screen, pass the frame's scale.
- `DrawerContainer` uses absolute window rectangles (`kCollapsedRect`, `kOpenRect`). They are child
  coordinates, so expected safe; confirm at 150 % that the drawer opens and closes at the right place.
- The custom-view roster is closed at three classes (`plugins/seraphis/CLAUDE.md`). The zoom control is a
  shared class created through `createCustomView`, like the preset button; record that in the leaf file.

### 7.5 Iterum (2 hours)

- `createView`: `plugins/iterum/src/controller/controller.cpp:383`.
- Overlay sites: `controller.cpp:988-993` and `:1015`. Popup bounds: `src/ui/tap_pattern_editor.cpp:654`.
- Tests: `plugin_tests`. No DSP or output changes, so `approval_tests` is not reached.
- Position is open (section 6): bring two mock crops to the gate.

### 7.6 Ruinae (3 hours)

- `createView` uses the subclass `RuinaeEditor` (`plugins/ruinae/src/controller/controller.cpp:105-110`); it
  inherits the zoom API.
- Overlay sites: `controller.cpp:503-513` and `:523-524`.
- Two shared selectors clamp their popup to `frame->getViewSize()`:
  `plugins/shared/src/ui/lfo_shape_selector.h:688` and `oscillator_type_selector.h:769`. Change both to
  `frameDesignRect`. Ruinae is their only user (`plugins/ruinae/src/entry.cpp:29-30`); they are still
  modified shared headers, so run `tools/header-consumers.js` for the gate.
- `plugins/shared/src/ui/mod_matrix_grid.h` has eight coordinate-conversion sites: audit each.
- Largest editor (2800 x 1600 at 200 %): the review images matter most here.
- **Done 2026-11-29.** Both selectors use `frameDesignRect`; regression cases "LfoShapeSelector / OscillatorTypeSelector
  popup stays inside the editor at 200 % zoom" (`shared_tests`) were red before (popup bottom 266 in a 200 px
  editor). Mod matrix audit: the four menus (`mod_matrix_grid.h:840-946`) pop up through
  `COptionMenu::popup(frame, where)`, which adds the menu to the frame in design coordinates
  (`coptionmenu.cpp:593-595`): zoom-safe; the other sites (`:264, 340, 398, 748`) are local layout. Not zoom
  related, found here: both selectors open their popup from their *parent's* origin, not their own
  (`computePopupRect` maps the parent-local point (0, 0)), so in Ruinae the popup sits 16 or 76 px left of the
  control. Fixed on the user's instruction ("fix it now"): `computePopupRect` maps the control's own origin; cases
  "LfoShapeSelector / OscillatorTypeSelector popup opens under the selector" were red before (left 8, expected 84 /
  24). The mod matrix grid is a `CViewContainer`, whose `localToFrame` adds its own origin: not affected. `splice-block.js` gained the insertion form (the last prefix may name
  an element only the XSLT output has).

### 7.7 Membrum (2 hours)

- `createView`: `plugins/membrum/src/controller/controller.cpp:691`.
- Overlay sites: `controller.cpp:1218` (kit and pad browsers and save dialogs `:1226-1252`, filter envelope
  overlay `:1264`).
- No header exists; the proposal uses the empty strip above the Macros panel.

### 7.8 Disrumpo (about half a day)

The only editor the user can resize freely (`resources/editor.uidesc:516`, min 834 x 500, max 1400 x 870).

- `createView` and the size limits: `plugins/disrumpo/src/controller/controller.cpp:866-883`.
- Overlay sites: `controller.cpp:1584-1589`.
- The mod-panel toggle reads `frame->getViewSize()` and resizes the editor
  (`src/controller/visibility_controllers.h:326-334`). Under zoom that rectangle is in zoomed pixels while
  `setEditorSizeConstrains` takes unzoomed sizes; `VST3Editor` multiplies the limits by the scale itself
  (`vst3editor.cpp:1467-1489`). This code needs a test at a zoom above 100 % before it is changed.
- Questions for its gate: after a free resize, does a zoom change keep the user's size (scaled) or return to
  the design size? `CFrame::setZoom` scales the current size, so "keep, scaled" is what the SDK does.
- Views autosize on a host-driven resize; check that the overlays added to the frame follow.
- **Done 2026-11-29.** `requestResize` asks the host for window pixels, and the stored zoom is applied before
  `didOpen` (`vst3editor.cpp:1330` then `:1365`), so both self-sizing sites asked for the unzoomed size: `didOpen`
  (`controller.cpp`, 1000 x 600 (+230)) and the mod panel toggle (`visibility_controllers.h`, which also took its width
  from the zoomed frame). Both now pass the design size through the new shared `frameWindowSize` (inverse of
  `frameDesignRect`; shared case "windowSizeOf applies the frame scale"). Red first: "keeps its zoom when it opens and
  when the mod panel toggles" read 1000 x 600 at 150 % (expected 1500 x 900) and 830 for the panel (expected 1245).
  The ruled resize behaviour is pinned by "keeps a dragged size, scaled" (1200 x 700 → 1800 x 1050 at 150 %). The
  probe's step 2 now scales the editor's area as it opened (`frameDesignRect`), not the template root: equal for
  every other plugin, and Disrumpo opens at 600 tall from an 830 template.

### 7.9 Profundum (2 to 3 hours; a migration, with rulings)

Profundum has its own zoom today: four steps, session only, two `CSegmentButton`s on session tag 9300 driven
by `ProfundumPanelSubController`, plus the SDK right-click menu (`controller.cpp:1044-1048, 1093-1121`).
Migrating replaces that with the shared code. Rulings made 2026-11-29:

1. **R6:** the zoom is remembered, like every other plugin's.
2. **R7:** five cells in the existing 168 px control (33.6 px per cell; the D7 minimum is 24 px).
3. **R8:** the SDK right-click "UI Zoom" menu stays. Wiring: Profundum calls
   `setAllowedZoomFactors({kEditorZoomSteps...})` itself after `enableZoom`, and its `onZoomChanged(editor,
   newZoom)` calls `static_cast<Krate::Plugins::KrateVST3Editor*>(editor)->setZoomStep(
   Krate::Plugins::nearestEditorZoomStep(newZoom))`, so a pick from the menu is saved and both controls follow
   (section 3.3, last paragraph). A test drives the menu's command path (`VST3Editor::onCommandMenuItemSelected`,
   category "Zoom", `vst3editor.cpp:1574-1582`) and checks the store and both controls.
4. **R9:** move the header zoom control left so it ends at or before x = 900; the probe runs with the default
   900 x 450 limit. Re-pack the header at the P.1 design gate. **Re-pack ruled 2026-11-29:** the MAIN / ADVANCED
   page strip narrows 200 → 150 (560 to 710; 75 px per cell, "ADVANCED" is about 55 px); the ZOOM label and the
   168 px segments move from x 780 to x 726, ending at 894. Nothing left of the page strip moves.

**Done 2026-11-29.** `Controller::configureEditorZoom` (createView and the tests' `HeadlessEditor`) enables the shared
zoom and sets the SDK menu's allowed factors to `kEditorZoomSteps`; `onZoomChanged` calls `setZoomStep(nearest)`. The
session zoom is gone (`kZoomSteps`, `zoomIndex_`, `zoomStep`, `setZoomStep`, the sub-controller's 9300 handling; 13
session tags). Both controls are `ZoomSegments` (`specs/ui-zoom/xslt/profundum-zoom.xsl`; the file's opening comment
is outside the spliced elements and was copied from the XSLT output before the identity check). Red first:
`Profundum_UiZoom` and `Profundum_EditorZoom` found 0 of 2 controls. `Profundum_UiZoom` drives both controls and the
menu command (`ICommandMenuItemTarget::onCommandMenuItemSelected`, category "Zoom"); the layout test measures the
untagged zoom controls like tagged ones (hit target, tooltip, overlap).

The two existing controls are `CSegmentButton`s on session tag 9300. Replace both with the shared
`ZoomSegments` view (header and SETTINGS tab, `expect.controls = 2`).

Then: remove `kZoomSteps`, `zoomIndex_`, `setZoomStep`, `zoomStep` and the tag-9300 handling; update
`Profundum_UiZoom`, `Profundum_UiLayout`, `tests/ui_strings_test_table.h`, `specs/profundum-phase12-ui/design/
accessibility-scaling.md` (D7), `MANUAL.md` (lines 64-73 and 505), `CHANGELOG.md` and the leaf `CLAUDE.md`.

## 8. Close-out (after the last plugin, about 1 hour)

1. `ZOOM_PLUGINS` in the lint becomes "every directory under `plugins/`".
2. Root `CLAUDE.md`, section "Every Plugin Editor Carries the Update Check and the Version Label": add the
   zoom control, `enableZoom`, `frameDesignRect` and the `exerciseEditorZoom` test to the baseline every new
   plugin ships.
3. `specs/_architecture_/` shared-UI reference: add the three new shared files.

**Done 2026-11-29.** The lint's `ZOOM_PLUGINS` list is gone: rules 5-7 apply to every plugin directory (self-test: 12
cases, "a plugin without zoom fails every zoom rule" replaces the unlisted-plugin cases). Root `CLAUDE.md` names the
zoom in the editor baseline; `specs/_architecture_/plugin-architecture.md` has an "Editor Zoom" section (the shared
files, the probe, the `frameDesignRect` / `frameWindowSize` rule).

## 9. Risks

| Risk | Where it shows | Handling |
|---|---|---|
| A host refuses or mishandles the resize | Host test steps 2, 6, 7 | `setZoomStep` reverts on refusal (3.3); the `didOpen` fallback (section 5). |
| An overlay or popup is placed from the zoomed frame size | Preset browser off-centre, popups outside the window | `frameDesignRect` at every listed site; the lint forbids `frame->getViewSize()` in migrated plugins. |
| Tests read or write the user's real settings file | A developer's zoom changes test results | The probe and every zoom test use the in-memory store; store tests use a redirected directory. |
| Soft 1 px lines at 125 % and 175 % | Review images | Cosmetic; fix only where it reads as a defect, per plugin. |
| Native text-edit fields scale wrongly | Host test step 3 | VSTGUI scales the platform text field by the view's transform; if a host shows otherwise, read `CTextEdit` before changing anything. |
| macOS and Linux differ | Not testable on the Windows box | `check-portability.js` per phase; the zoom path is plain VSTGUI with no platform code. Unverified on those systems until CI or a tester runs it. |
| A zoomed editor larger than the screen | Small displays | R3 placement rule, enforced by the probe. |
| On Linux an option menu's list opens at zoom x the menu's position | User report 2026-12-14 (Bitwig, Gradus at 150 %): every dropdown and code-popped menu, every plugin | VSTGUI's `GenericOptionMenu` (the only menu Linux has) places the list from the menu's rectangle in window pixels inside a container that uses design coordinates. Fixed at build time by `cmake/KrateVstguiPatch.cmake`; test "An option menu's list opens at the menu in a zoomed X11 editor" (`shared_tests`, `[x11]`). Sections 7.1 and 7.6 called these menus zoom-safe from the Windows host test, which only ever shows native menus. |

## 10. Parked: found during the roll-out, not caused by zoom

Picked up after the last plugin phase (user, 2026-11-29: "first we'll fix all the UI scaling").

| Found | Plugin | Issue |
|---|---|---|
| Seraphis host test | Seraphis | In EDIT mode a partial only drags horizontally (stereo position); a vertical drag (frequency ratio, per `MANUAL.md` "Edit mode") does nothing, at 100 % too. `CloudView::onMouseMoved` does send the ratio edit (`plugins/seraphis/src/ui/cloud_view.cpp:496-508`), so the loss is further on. Start with a failing test. |
| Gradus zoom review images | Gradus | In the audition footer the "Vol" and "Decay" labels overlap their knobs (already in the committed `hero.png` before zoom). |

**Both fixed 2026-11-29.**
- Seraphis: the cause was not the processor. `CloudView` sent its drag values through the raw `sendEditMessage`,
  which never touches the controller's display mirror; only the gesture path (`beginEditGesture` /
  `onEditGestureValue` / `endEditGesture`, FR-046 clause 3, FR-048) does, and nothing called it. In silence the
  view draws the slot from that mirror, so a dragged partial snapped back, and a later Alt drag carried the stale
  ratio to the processor and undid the edit. The drag now runs through the gesture path. Red first:
  `Seraphis_CloudView_VerticalDragKeepsThePartialWhereItWasDropped` (mirror 4.0 after a drop at 4.47). A partial
  still moves only between its neighbours (`setPartial`'s monotone window, by design); the manual now says so.
  The Blend and Tilt sliders (`edit_sub_controller.cpp`) bypassed the gesture path the same way; fixed too on the
  user's go-ahead: their begin / value / end now run through it, and Blend's kind 7 goes through the new
  `Controller::sendEditAndMirror` so the mirror latches the same pristine A. Red first:
  `Seraphis_EditSliders_MoveTheDisplayedSlot` (mirror tilt 0 after +6 dB/oct; slot unchanged after a full blend).
- Gradus: captions moved left of their controls (ruled), knobs and menu keep their size
  (`specs/ui-zoom/xslt/gradus-footer.xsl`; `splice-block.js` gained `--out-first` / `--out-last`). Red first:
  "Gradus footer captions sit clear of their audition controls".

## 11. What is not in this plan

- Free drag-to-resize of the fixed-size editors (`AspectRatioVST3Editor` exists in the SDK for that).
- A screen-size-aware cap of the offered steps.
- Any change to parameters, state formats or presets.
