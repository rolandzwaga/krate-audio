# Krate Demo Phase 23: Visual Emphasis. Technical plan

**Status:** DRAFT plan for the reviewed spec. No implementation yet. Windows only (user ruling 2026-12-15).
**Date:** 2026-12-27. **Base:** `feat/krate-demo` at `45789ff08`.
**Spec:** `specs/krate-demo-phase23/spec.md` (DS1 to DS12, FR-001 to FR-072, SC-001 to SC-038). Plan decisions (PD) are listed in section 12.
Where a spec row itself has to say more, section 0.1 holds the text, and step 0 of section 8.5 writes it into the spec.

**THE APPLICATION CONTAINS NO AI.** Nothing here adds a model call, a speech service, an MCP server or a network call. The only processes this
phase starts are the ones of today: the demo host, `ffmpeg` and `ffprobe`, each through the one module that starts it today.

---

## 0. Reading guide and corrections to the spec

Paths are relative to `apps/krate-demo/` unless they start with `specs/`, `tools/`, `tests/test_helpers/`, `plugins/`, `extern/` or `.github/`.
`EV/` is `specs/krate-demo-phase23/evidence/`. `HELPER/` is `plugins/shared/src/presentation/helper/`. Every `file:line` was read for this plan
in the working tree at `45789ff08`. Phases 22 and 25 change several of the same files, so a task must find code **by its name, not by the line**.

**Which case of FR-066 applies (amended 2026-12-27, after Phase 22 was built at `678dbb17a`):** the code of P22 is in the tree. `layout.ts` gives the
canvas, so the upright and square parts of FR-044, FR-048 and FR-055 and of SC-012, SC-013 and SC-028 are **part of this phase**. Section 0.2 says where
everything lies on such a canvas; R9 to R12 of section 0.1 put it into the spec. The geometry functions still take one input, `CanvasShape` (section 3.9).

| # | Spec says | What the code or the tool shows | Effect |
|---|---|---|---|
| C1 | FR-040: a line that cannot fit is refused "by the existing text error" | There is none. `breakLines` limits characters and never measures text (`src/assembly/text.ts:17-38`) | 60 characters in at most 2 lines of at most 32 always fit on 16:9 (PD12). The validator's length bound is the only refusal (R1) |
| C2 | Contracts: the execution log changes "only if the plan needs a new reason for FR-028" | FR-030 also wants the measuring's times in the log, whose schema is closed (`contracts/execution/execution-log.schema.json:6`) | The log gets an optional member `measuring` and one new reason, `element_not_measured` (R2) |
| C3 | FR-036, table: `perspective` is within 0.65 px | The filter maps pixel indexes, not pixel centres. Without a correction the error was up to 0.83 px, with a half-pixel correction 0.08 px (section 1.1) | The graph writes corrected corners (section 3.11) |
| C4 | Review notes: a plain crop at rest only "if SC-031 fails" | `perspective` over half of 60 s doubled the preview's render time. P15's preview already takes 20.9 % of its length (`specs/krate-demo-phase15/evidence/records/lane-t15/result.json`), the bar is 25 % | Crop at rest from the start, `perspective` only while something moves (PD8) |
| C5 | Table of filters: `showwaves` and `showfreqs` | `showwaves` draws 16.7 ms per frame at 60 fps, not 50 ms, and both start and stop late (the spec's own numbers) | The application computes the strip's frames and pipes them to FFmpeg (PD10), as `yuva420p` and not as `gray` (section 1.1) |
| C6 | FR-010: `schemaRevision` is raised where the schema changes; SC-020: one higher than at the start | The committed listing holds the revision and the element rows, not the highlight styles | Listing `r2` equals `r1` but for its revision line, and removing the unchosen looks later changes no listing |
| C7 | FR-013: "`status` has a constant of its own" | True (`src/cli/status.ts:29`). The pack exporter also reads `const` of the schema (`src/authoring/build-pack.ts:43-51`) | Both read the versions from one function (section 3.4) |
| C8 | FR-053: a changed or unset template must be seen | `changedSettings` goes over the members of the *present* settings only (`src/assembly/configuration.ts`, `changedSettings`), so a member that disappears is not seen | It goes over the members of both (section 3.12) |
| C9 | FR-032 and FR-058: recorded inputs only when used | A rule input without its record reads as "changed" (`src/project/staleness.ts`, `setProblem`, `partProblem`) | Inputs get a condition, and "used now" against "recorded then" is compared (section 3.7) |
| C10 | FR-025: the closing slate already comes later when `finish` is late | It then keeps `slateLeadMs`, not `settleMs`, from the call (`src/capture/controller.ts:319-321`). Both are 500 by default, but the user can set them apart | `finish` uses the measuring's end too, so SC-007 holds for every configuration (section 3.6) |
| C11 | The message of FR-031 with `<krate_demo_host.exe>` | `runSegmentCommand` prints `--host <exe>` and the project's real path (`src/narration/readiness.ts:10-12`) | That function is reused unchanged. SC-009 parses the printed command with its placeholder filled in |
| C12 | FR-009: the probe judges "every declared style" | `checkReplacement` tries one other style only (`tests/test_helpers/presentation_conformance_highlight.h`, `checkReplacement`) | A new check goes over all of them (section 3.3) |
| C13 | FR-001 A: "a 3-unit frame", and the helper's "only two view classes" | A source check pins the two class names (`plugins/shared/tests/test_presentation_helper.cpp:730`) | Look A needs a third view (PD2). The check's expected list changes with it, and changes back if A is not chosen |
| C14 | FR-044: a strip lies below the picture during the shot, 20 design pixels away; the picture changes size in 400 ms at both ends | While the picture still has its full size there is no room below it. The strip would cover the plugin or the subtitle band | The strip lies at its place for the whole shot and shows the rows that already have room (R6) |
| C15 | FR-039: a callout is there for the length of the shot; FR-043 takes it away only while a view moves | While a strip's shot changes the picture's size, the element moves as well. A callout that stands still would point beside it or cover it | No callout during the size change either (R8) |

### 0.1 Text that step 0 puts into `spec.md`

R1 to R5 and R7 only make a sentence exact. **R6 and R8 are real changes** of what a viewer sees during the 400 ms at each end of a `waveform` or
`spectrum` shot, and the user sees them as such when reviewing this plan. No measured bar, no minimum length and no limit changes.
**The user agreed to R6, R8, R9 and R10 as written on 2026-12-28.**

- **R1, FR-040.** The end of the sentence, "or by the existing text error when a line cannot fit", becomes: "A text of 60 characters always
  fits: two lines of at most 32 characters, and a longer word is cut."
- **R2, Contracts, last paragraph.** Becomes: "The host protocol, the capture record and the run configuration do not change. The execution log
  gets the optional member `measuring` (FR-030) and the reason `element_not_measured` (FR-028); it gets no place." The table gets the row
  `contracts/execution/execution-log.schema.json`, and `run-record.schema.json` for the reason, both "1, stays". `run-record.schema.json` and `run-event.schema.json` also get
  `element-areas` among the kinds that a run can forget.
- **R3, FR-025.** Gets: "The closing slate comes at least the settle time after the last clearing."
- **R4, FR-036.** Gets: "The assembly states the view in effect, whose edges may lie up to half a video pixel from the one of FR-034; the 2 px
  are measured against FR-034."
- **R5, FR-045.** Gets: "For `waveform` the loudest moment is the largest absolute sample, for `spectrum` the highest column."
- **R6, FR-044 (change).** Gets: "The strip lies at its final place for the whole shot. While the picture changes size, it shows only its rows that are at least
  20 design pixels below the picture's lower edge: none in the first frames, then more, and all 140 when the picture has its reduced size. The same backwards at the end."
- **R7, FR-005.** Gets: "The darkening is there only while at least one highlighted element of look A shows."
- **R8, FR-039 and FR-043 (change).** FR-043's last sentence becomes: "While the view moves, or the picture changes size for a strip (FR-044), no callout is drawn."
  FR-039's "for the length of the shot" gets "except as FR-043 says".

- **R9, FR-044 (change).** The last sentence becomes: "On an upright canvas with at least 160 design pixels free below the subtitle band, the strip lies
  20 design pixels below that band, the picture keeps its size, and all rows show for the whole shot. On every other canvas, the square one included, the
  picture gets smaller inside the place that it has without the strip."
- **R10, FR-048 (change).** The last two sentences become: "Before is left and after is right on every canvas. Both lie in the picture's area, 32 design
  pixels apart. On an upright canvas that area is as wide as the canvas and as high as the picture is without the shot." Reason: the title and the
  subtitle band lie directly above and below the picture and do not move (FR-059). One above the other, each picture of a 1440 × 900 recording would be
  277 pixels high; side by side it is 328.
- **R11, FR-041.** Gets: "On an upright canvas box and line lie in that same area, between the two bands."
- **R12, FR-055.** Gets: "The thumbnail of P22 FR-061 shows no shot and no template."

### 0.2 Places on an upright and a square canvas


`canvasShapeOf(canvas, video, profile)` in `shot-geometry.ts` makes the `CanvasShape` from `layoutOf(canvas).places(video)` (for the preview from
`previewPlacement`). On a wide canvas `pictureArea` is what lies between the two bands of a twelfth. On an upright or square canvas (`layoutOf(...).upright`) it is
`{ x: 0, y: picture.y, width: canvas.width, height: picture.height }`, because the bands touch the picture. `freeStrip` is the place of a strip that needs no room
from the picture (R9), else `null`. `unit` is `layoutOf(canvas).scale`.

| Canvas, recording | Picture without a shot | Strip | Comparison: each picture |
|---|---|---|---|
| 1080 × 1920, 1440 × 900 | 1080 × 674 at (0, 662) | free: 1080 × 140 at (0, 1516); picture unchanged | 524 × 328 |
| 1080 × 1920, 960 × 600 | 960 × 600 at (60, 700) | free: 960 × 140 at (60, 1480) | 464 × 290 |
| 1080 × 1080, 1440 × 900 | 1080 × 674 at (0, 242) | picture 822 × 514 at the top of its place, 20 free, strip 822 × 140 | 524 × 328 |
| 1080 × 1080, 960 × 600 | 960 × 600 at (60, 280) | picture 704 × 440, 20 free, strip 704 × 140 | 464 × 290 |

A comparison's two pictures and the 32 between them are as wide as the picture without the shot, on every canvas. A free strip has empty `opening` and `closing` lists and
no `resize`. Texts of the effects keep their design sizes on every canvas: callout 34, label 32 (`comparison_label` has the same row in `TEXT_ROLES` and
`UPRIGHT_ROLES`). The cards use the same parts with `unit`, which is the canvas's width divided by 1080 on an upright canvas (FR-055). Warnings are computed for the canvas that is
exported: the preset's with `export --preset`, the default export's with `export` and `preview`.

---

## 1. Summary

New for the user:

1. A clearly visible, animated highlight in Profundum and Seraphis (builds with the Presentation API only). The user chooses it from four looks.
2. `"schemaVersion": 2` in a demo file, where a shot can carry `show`: `zoom`, `callout`, `waveform`, `spectrum` or `comparison`.
3. `krate-demo run` measures the place of an element after the content of a take, when a shot needs it.
4. `krate-demo preview` and `export` draw the five effects. No new command and no new option.
5. `"template": "krate-audio"` in `render-configuration.json`.
6. `krate-demo run --resume` keeps a segment whose recording is still right, whatever else changed in the file.

What this phase does **not** have: no new npm package, no new executable, no CMake option, no host protocol method, no plugin parameter or
state byte, no `process()` change, no `editor.uidesc` change, no `demo-ci.yml` change.

### 1.1 What was measured for this plan

FFmpeg `9.1-full_build-www.gyan.dev`, 2026-12-27, generated media only, in a folder of its own that was deleted afterwards. The machine
was not isolated, so the times are only good for comparing with each other.

| Question | Result |
|---|---|
| `perspective` (cubic, `eval=frame`), 960 × 600 enlarged to 1440 × 900, 24 frames from the whole picture to a 384 × 240 view | Worst edge error 0.83 px as written, **0.08 px** with the correction of section 3.11. No edge ever moved backwards |
| The move by `perspective`, the rest by `crop` and `scale` | 0.08 px, no jump where they meet. Odd crop offsets are exact while the picture has full colour resolution |
| The same in the preview's order (`perspective` at the recording's size, then reduced to 716 × 448) | 0.09 px |
| A rest view with fractional edges: whole-pixel crop with a margin of 2, enlarged, cropped again | 0.07 px against the view in effect, at most 0.47 px against the wanted one |
| Shrinking the whole composed canvas with `perspective`, picture from 1440 × 900 to 1184 × 740 | 0.17 px; 0 pixels of the background changed |
| 600 strip frames of 1440 × 140 made by Node and piped to FFmpeg as FFV1 | 0.05 s to compute, 0.16 s to encode, 1.7 MB, lossless. The same with colour and alpha planes (`yuva420p`, 1184 × 140): 0.27 s, 0.7 MB |
| Which pixel format keeps the strip's luma 33 and 235 in the composed video | `gray`: **no**, FFmpeg takes it as full range and the video has 44 and 218. `yuva420p` with chroma 128: 33 and 235 exactly, and rows with alpha 0 leave the canvas untouched |
| Colour tags at an `overlay` | FFmpeg converts between two inputs whose colour tags differ. Canvas and overlay both tagged BT.709: exact. Only one of them tagged: the strip's background is 1 level off, the logo's luma 90 in place of 79 |
| ASS drawing scale | A square of 100 px is right with coordinates × 4 under `\p3` and × 8 under `\p4`. `\p4` with × 4 draws it at half size |
| Writing to an FFmpeg that has ended (`-frames:v 3`, Node 24 on Windows) | The write callback and the stream's `error` event both report `EOF`, not `EPIPE`; FFmpeg's exit code is 0 |
| ASS box, 3 px line and `\fad(150,150)` | On the wanted pixels exactly; first and last visible frame as planned |
| ASS line that grows with `\t(0,400,\fscx100)` | Complete at frame 24 of 60 fps |
| Held left picture and running right picture | 0 changed samples on the left in every frame |
| 60 s export, zoom over half of it | no effect 16.8 s, crop at rest **16.5 s**, `perspective` at rest 28.1 s |
| 60 s preview, the same | no effect 4.5 s, crop at rest **5.3 s**, `perspective` at rest 10.9 s |

The rows on pixel format, colour tags, drawing scale and writing to an ended FFmpeg were measured in a second session the same day, after the review of this plan.

The shape of the new shot schema (section 4.1) was compiled with Ajv 8.20.0 in the repository's strict options: version 1 refuses `show`,
version 2 accepts it, a marker without `show` and an unknown `kind` are refused.

**Not run:** no test, build, plugin, host or recording. **Not known until lane M23:** how the measuring behaves with a real plugin on a real
desktop. The build order (section 8.5) tries it with the fixture and Profundum before anything depends on it.

---

## 2. Architecture

```
 demo.json (v1 | v2) --> validator ----------------------> report, shots in words
                          semantic-shots.ts                 |
                             | neededAreas()                v
                             +------------------------> engine: CompiledSegment.neededAreas
                             |                              |
   plugin (UI thread)        |   content --> measure.ts --> capture.finish --> area.ts --> element-areas.json
   HELPER/ highlight views <-+-------- performAction(highlight, measure_dark | measure_light)      |
                             |                                                                     v
                             +--> export | preview | status --> assembly/areas.ts <----------------+
                                                                   |
 branding/<id>/template.json --> assembly/template.ts              v
                 |                         |              assembly/shots.ts  (pure: views, callouts, strips, panels)
                 +--> settings.template ---+                       |
                                                                   v
                       build.ts --> assembly.json --> render.ts --> strip.ts --> ffmpeg (strip-<k>.mkv)
                                                          +--> graph.ts, text.ts --> ffmpeg (video)
```

### 2.1 Threads and processes

| Piece | Runs on |
|---|---|
| Highlight and shade views, their drawing, `setHighlight`, the redraw request | the plugin's UI thread, inside the helper's present 10 ms tick (`HELPER/presentation_service.cpp:24`) or VSTGUI's drawing |
| Style check of a request | the calling thread, as today; it reads constant data only |
| Audio thread | nothing. No line of this phase is reachable from `process()` |
| Measuring, area finding, view arithmetic, strip pictures | Node's main thread |
| FFmpeg | child processes, one after the other. The strip's frames go to its standard input with back-pressure (section 3.10) |

### 2.2 Order of a take with a needed area

1. The content runs as today, to `contentEnd` and to the end of every issued action.
2. `measure.ts` waits until the loop has passed `max(contentEnd, last visible change + uiResponseMs)`, so the check for a changed picture sees no
   measuring.
3. The tracker of unexpected changes ends. The expected visible changes and the markers have been computed before.
4. Fixed part: reset, entry page and panels, then the segment's layout actions in order.
5. After each state that a needed area names: `measure_dark`, `measure_light`, clear, for each of its elements.
6. `capture.finish(content with the measuring's range)`: late closing slate, verification.
7. The two frames of each area are read from the recorded file, `area.ts` judges them, `element-areas.json` is written into the attempt's folder.
8. Reset, editor closed, files checked, all four artifacts promoted or none.

A segment without a needed area skips 2 to 5 and 7. The order of its messages is that of today, and its tracking ends after `finish`, as today.

---

## 3. Module design

### 3.1 The helper's looks: `HELPER/presentation_highlight_styles.{h,cpp}` (new)

Pure data and arithmetic. Any thread.

```cpp
namespace Krate::Plugins::Presentation {

/// How a highlight is drawn. Before lane S23 all of them; afterwards the chosen look, the kept ones and the two fills.
enum class HighlightLook : std::uint8_t { Frame, Spotlight, Glow, Snap, Tint, MeasureDark, MeasureLight };

struct HighlightStyle {
    std::string_view name;  // the contract's
    HighlightLook look;
};

/// `demo_focus` first. The provider declares exactly these names.
[[nodiscard]] std::span<const HighlightStyle> highlightStyles() noexcept;
/// An index into highlightStyles().
[[nodiscard]] std::optional<std::uint8_t> highlightStyleNamed(std::string_view name) noexcept;

/// What to draw at one moment. Sizes in design units.
struct HighlightDrawing {
    double frameWidth = 0.0;    // 0 = no frame
    double frameOutset = 0.0;   // `snap`: how far outside the element the frame still is
    double haloWidth = 0.0;     // `glow`
    double tint = 0.0;          // 0 to 1, over the element
    double shade = 0.0;         // 0 to 1, over everything else
    bool moving = false;
};
[[nodiscard]] HighlightDrawing highlightDrawingAt(HighlightLook look, std::chrono::nanoseconds sinceStart) noexcept;
/// The farthest that the look ever draws outside the element: 12 for `glow`, 44 for `snap`, else 0.
[[nodiscard]] double highlightReach(HighlightLook look) noexcept;

}
```

- Every movement is linear in time and clamped to its end, so a time before the start or long after it gives the first or the last value.
- **Before S23** the table is `demo_focus` (today's 2-unit frame), `spotlight`, `glow`, `snap`, `tint`, `measure_dark`, `measure_light`.
  **After it** `demo_focus` points to the chosen look; the rows, enumerators, constants and branches of the looks that nobody chose are deleted.

### 3.2 The helper's views and state (changes)

**`HELPER/presentation_overlays.{h,cpp}`**

```cpp
/// UI thread.
class PresentationHighlightView final : public VSTGUI::CView {
public:
    using Clock = std::function<std::chrono::steady_clock::time_point()>;
    PresentationHighlightView(const VSTGUI::CRect& elementRect, HighlightLook look, Clock clock);

    void setElementRect(const VSTGUI::CRect& elementRect);        // the view's own rectangle is this one plus the look's reach
    [[nodiscard]] const VSTGUI::CRect& elementRect() const noexcept;
    [[nodiscard]] HighlightLook look() const noexcept;
    /// Asks for a redraw while the look moves, and once more when it has stopped. True when it asked.
    bool refreshMovement();
private:
    void draw(VSTGUI::CDrawContext* context) override;
};

/// The darkening of look A. One per frame, below every highlight view, above the editor. UI thread.
class PresentationShadeView final : public VSTGUI::CView {
public:
    PresentationShadeView(const VSTGUI::CRect& frameRect, PresentationHighlightView::Clock clock);
    void setClearRects(const VSTGUI::CRect& frameRect, std::vector<VSTGUI::CRect> clear);
    bool refreshMovement();
};
```

- `draw` reads the clock itself and asks `highlightDrawingAt`. So a late tick can delay a redraw, but it cannot leave a wrong final state (FR-003).
- **Fills without a smoothed edge.** VSTGUI's Direct2D context fills a rectangle with smoothed edges (`d2dgraphicscontext.cpp:572-598`, no
  antialias mode is set for shapes), but it pushes clips with `D2D1_ANTIALIAS_MODE_ALIASED` (`:275-301`), and a container clips each
  child to its view size (`vstgui/lib/cviewcontainer.cpp:878-885`), both under `extern/vst3sdk/vstgui4/`. So the measuring view is exactly the
  element's rectangle and fills a rectangle 2 units larger. Its edge then comes from the clip only, and a pixel is filled or untouched.
- **The shade** is the frame's rectangle without the union of the clear ones, cut into rows of disjoint rectangles. For each one it narrows the
  clip rectangle and fills a larger one, for the same reason: neighbours neither overlap nor leave a gap.
- **A clip is only ever narrowed.** `CDrawContext::setClipRect` replaces the clip (`vstgui/lib/cdrawcontext.cpp:236-243`), and the clip that `draw` gets is the only thing that tells it
  which part is being repainted (`cviewcontainer.cpp:878-885`). So each rectangle goes through `VSTGUI::ConcatClip` (`cdrawcontext.h:279-300`): it takes the intersection with the
  present clip, and restores that clip at its end. An empty intersection draws nothing. Without this a knob that is redrawn under the shade would darken untouched pixels a second time.
  No other new view sets a clip.
- **Frames** lie just inside the element's edge, as today. The halo is drawn outside in one-unit rings with falling strength.
- Both views switch the mouse off, as today (`presentation_overlays.cpp:42`).

**`HELPER/presentation_view_state.{h,cpp}`**

```cpp
struct HighlightEntry {
    HighlightMark mark = HighlightMark::None;
    std::uint8_t style = 0;  // an index into highlightStyles(); 0 with None
    friend bool operator==(const HighlightEntry&, const HighlightEntry&) = default;
};
// PresentationViewState::highlights becomes std::vector<HighlightEntry>; elementStateOf reports the entry's name.
```

**`HELPER/presentation_editor.{h,cpp}`**

```cpp
void setHighlight(std::size_t row, HighlightEntry entry);   // was HighlightMark
[[nodiscard]] std::uint64_t overlayRedraws() const noexcept; // test access only: how often a redraw was asked for
```

- The same style again changes the mark and keeps the movement. Another style replaces the view and starts anew.
- `refreshHighlight` (:96) passes the element's rectangle on. It asks for a redraw only when the rectangle, the visibility or the movement changed.
- `refreshShade` keeps one shade view while at least one element of look A shows, and removes it with the last (R7). A second highlight of look A
  joins the full darkness; the shade does not start again.
- The order of the frame's children stays editor, shade, highlights, tooltip, preset browser, menu (`viewAboveTooltip`, :136).

**`HELPER/presentation_provider.cpp`, `presentation_element_table.cpp`, `presentation_operations.*`**

- The declared list and the capabilities come from `highlightStyles()` in place of `kHighlightStyle` (`presentation_element_table.cpp:16`, :443, :451).
- The request's style, or index 0 without one, travels with the queued operation into `changeViews`, next to `durationMs`.
- `holdsAlready` (:233) compares mark **and** style. `hasRoomForHighlight` (:224) and `sameHighlight` (:263) keep their rules.
- The check for an undeclared style (:630) keeps its answer, `undeclared_style`.

**Adapters and tables of the plugins:** `schemaRevision` 1 becomes 2 in `plugins/profundum/src/controller/presentation_schema.cpp:496` and
`plugins/seraphis/src/controller/presentation_schema.cpp:366`; the listings `presentation-schema.r2.txt` are added, `r1` stays untouched.

### 3.3 The conformance probe and the fixture plugin (changes)

- `tests/test_helpers/presentation_conformance_highlight.h`: new `checkEveryStyle(run, target)`. For each declared style: highlight the target,
  read the reported style (`highlight.style`), then `expectDrawnAtEveryScale` (`highlight.rect`). The constants `kDesignTolerance` and `kWindowTolerance`
  do not change. The comment of the hook `drawnHighlights` says that it gives the **element's** rectangle of a look that draws more.
- The hooks of Profundum and Seraphis return `highlight->elementRect()` in place of the view's size.
- Two new negative cases in `fixture-plugin/tests/fixture_conformance_negatives_behaviour_test.cpp`: a second style reported as the first, and a second
  style that lies on the neighbour.
- `fixture-plugin/src/fixture_overlays.{h,cpp}`: `FixtureHighlightOverlay` fills its rectangle black or white for the measuring styles, by the same clip rule.
  `fixture_provider.cpp`: the three styles are declared (:311, :557) and accepted (:694-702), `kFixtureSchemaRevision` goes up by one (:278).
  `host/tests/test_double_plugin.cpp:181`, :223 declare them too. That file belongs to `krate_demo_host_tests` (`host/tests/CMakeLists.txt:7-12`), so that program is in the gate (section 8.4).
- `fixture-plugin/tests/fixture_render_support.{h,cpp}` (new): draws the fixture's frame off screen with
  `VSTGUI::renderBitmapOffscreen`, as `renderFrame` of Profundum's oracle does.
- `tests/test_helpers/presentation_highlight_look_probe.h` (new): the shared body of SC-018, SC-020 and SC-021, so that Profundum and Seraphis do not
  hold two copies. It takes hooks: render the frame, set the clock, tick, highlight, the element's rectangle.
- **Redraw of a part.** `renderFrame` of both oracles gets an optional rectangle. With it, the frame is drawn whole and then, onto the same bitmap, once more with every child's clip
  bounded by that rectangle, as `CViewContainer` does for an update region. Today's renders draw everything exactly once, so none of them can see a clip that was widened.
- `plugins/profundum/tests/unit/presentation/presentation_reference_rects_test.cpp` (new), one hidden case `Profundum_ReferenceRects`, tags
  `[profundum][presentation][.][reference-rects]`. It writes `reference-rects.json` into the folder that `KRATE_DEMO_REFERENCE_RECTS_DIR` names: the editor's
  size and, for every bound element, its rectangle in design units from the live views, with the tabs above it selected first. Without
  the variable it fails with one line and writes nothing.

### 3.4 Version 2 and the shots: validator and pack

**`src/validator/schemas.ts`** gets the one place that knows the readable versions:

```ts
/** From the schema's own `schemaVersion.enum`, ascending. */
export function demoSchemaVersions(): readonly number[];   // [1, 2]
```

Users: `gate.ts` (:59, :144), the texts of `schema_version_unsupported` in `rules.ts`, `status.ts` (its constant goes away), and
`formatVersion()` in `src/authoring/build-pack.ts` (the highest one).

**`src/validator/types.ts`**

```ts
export type ShotShow =
  | { readonly kind: 'zoom'; readonly elementId: string; readonly transition?: 'move' | 'cut' }
  | { readonly kind: 'callout'; readonly elementId: string; readonly text: string }
  | { readonly kind: 'waveform' } | { readonly kind: 'spectrum' }
  | { readonly kind: 'comparison'; readonly beforeMarker: string; readonly elementId?: string;
      readonly beforeLabel?: string; readonly afterLabel?: string };
export interface DemoFileShot {
  readonly segmentId: string; readonly description: string;
  readonly fromMarker?: string; readonly toMarker?: string; readonly show?: ShotShow;
}
```

**`src/validator/semantic-shots.ts`** (new). Pure.

```ts
/** `afterAction`: the index in the segment's `actions` of the last layout action before the moment; null: the entry state. */
export interface NeededArea { readonly elementId: string; readonly afterAction: number | null }
/** A needed area with the shots that read it (indexes in `shots`), in file order. Never empty when it comes from a demo file. */
export interface SegmentArea extends NeededArea { readonly shotIndexes: readonly number[] }

/** An active shot in the file's own times. `startMs` and `endMs` count from the segment's start. */
export interface PlacedShot {
  readonly shotIndex: number; readonly segmentId: string; readonly show: ShotShow;
  readonly startMs: number; readonly endMs: number;
  /** For `comparison`. */
  readonly beforeMs?: number;
  /** Present when the shot starts or ends at a marker: only then, so that the assembly takes the recorded moment. */
  readonly fromMarker?: string; readonly toMarker?: string;
}
/** The active shots of a valid file, in file order. A file of version 1 has none. */
export function activeShots(demo: DemoFile): readonly PlacedShot[];
/** Each pair once, by layout action and then by element. The start of a comparison's "before" counts with its own moment. */
export function neededAreas(demo: DemoFile, segmentId: string, index: PresentationIndex | null): readonly SegmentArea[];
/** The areas that one shot reads, `before` first. */
export function areasOfShot(shot: PlacedShot, demo: DemoFile, index: PresentationIndex | null): readonly NeededArea[];
/** True for the actions of the spec's term "Layout action". `open` and `close` count on a panel only. Takes a file's action, or `{ type, ...presentation }` of a `LiveAction`. */
export function isLayoutAction(action: { readonly type: string; readonly action?: string; readonly elementId?: string }, index: PresentationIndex | null): boolean;

export function checkShots(ctx: SemanticContext): readonly Finding[];
```

- The file is written in two steps (section 8.5). The engine needs `NeededArea`, `SegmentArea` and `isLayoutAction` for the measuring, so these come first, in step 5; everything that reads `shots` follows in step 8.
- `checkShots` runs in the semantic phase, after the segment, marker and presentation checks. It uses `followView` (`presentation-walk.ts`) for what shows at the
  start of a shot and at `beforeMarker`, `coveredBy` for a covering panel, and `EXPANSION_ACTIONS` of `presentation-state.ts:20`, which becomes exported.
- Findings point to `/shots/<i>` or the member below it. A shot with an unknown segment or marker gets that one finding and no later one.
- "At the start of the shot" is after all actions that stand before the marker in the file, so two actions at one moment keep their order.
- The length bounds go into `LIMITS` (`limits.ts`): `shotMsMin` 1000, `shotMoveMsMin` 2000, `areasPerSegmentMax` 16, `calloutCharactersMax` 60,
  `comparisonLabelCharactersMax` 24.
- `rules.ts`: `unknown_shot_marker`, `shot_time_invalid`, `shot_conflict`, `shot_layout_changes`, `shot_not_measurable`. The registry then has 63 rules.
- **Overlap:** two shots overlap when each starts before the other ends. Shots that touch do not. The allowed pairs are one table
  (`callout` with `waveform`, `spectrum`, and `zoom` when the callout names the zoom's element or one inside it by `ancestors`).

**Measuring styles stay hidden (FR-019).** `presentationTable` in `src/validator/tables.ts:70-93` leaves out every style that begins with `measure_`; the
catalog (`catalog.ts:64-82`) and completion (`complete.ts:151-158`) read that table. The style check in `semantic-host.ts` asks the snapshot today, so
it gets the table's list. `shot_not_measurable` asks the snapshot itself.

**Report text:** `render-text.ts:43` and `outlineOf` in `report.ts` print a note as today, and an active shot as one more line under its segment, for example
`zoom on main.weight_control, from marker weight_up to the end`. The report's schema does not change.

**`schema-findings.ts`:** `findingOf` drops the error of the `if` keyword, because its cause is reported beside it; the discriminator of
`$defs/show` gets the key `kind`; `dependentRequired` gets the message "`fromMarker` is only allowed together with `show`".

**Documents:** `authoring/FORMAT.md`, `AUTHORING.md`, `GUIDE.md`, and one example `walkthrough-emphasis.json` per plugin (section 4.1).

### 3.5 Finding an area: `src/capture/area.ts` (new), pure

```ts
export interface Area { readonly x: number; readonly y: number; readonly width: number; readonly height: number }
export type AreaResult =
  | { readonly found: true; readonly area: Area }
  /** `why` names no place (FR-033). */
  | { readonly found: false; readonly why: 'no_filled_rectangle' | 'not_filled' | 'too_small' | 'wrong_size' };

/** Two luma pictures of `size`, limited range as FFmpeg's `extractplanes=y` gives them. */
export function findArea(dark: Uint8Array, light: Uint8Array, size: Size): AreaResult;
```

A pixel counts when it is at most 40 in `dark` and at least 215 in `light`. The box is the bounding box of all counting pixels, so a second changed
spot far away makes the box larger and fails the 98 %. Black and white of the recorder's BT.601 limited range are 16 and 235, far from both limits.

### 3.6 Measuring in a take

**`src/engine/measure.ts`** (new)

```ts
export interface MeasureIo {
  readonly presentation: PresentationIo;                       // src/engine/presentation.ts
  readonly waitUntilSample: (sample: number) => Promise<void>; // polls the host as the content's loop does
  readonly checkStop: () => void;                              // throws StopRequested
  readonly sampleRate: number; readonly frameRate: number;
}
export interface MeasuredArea extends SegmentArea {
  /** The moments whose frames are read: the middle of each stretch. */
  readonly darkSample: number; readonly lightSample: number;
}
export interface MeasuringLog {
  readonly fixedMs: number;
  readonly areas: readonly { readonly elementId: string; readonly afterAction: number | null; readonly ms: number }[];
}
export type MeasureOutcome =
  | { readonly ok: true; readonly range: SampleRange; readonly areas: readonly MeasuredArea[]; readonly log: MeasuringLog }
  | { readonly ok: false; readonly failure: SegmentFailure };

export function measureElements(io: MeasureIo, seg: CompiledSegment, areas: readonly SegmentArea[], afterSample: number): Promise<MeasureOutcome>;
/** The failure of FR-028 for one area: its path and message as "Which shot" below says. */
export function areaFailure(seg: CompiledSegment, area: SegmentArea, what: { readonly refused: ContractError } | { readonly unusable: string }): SegmentFailure;

/** Reads the frames of the finished recording and judges them. */
export function readAreas(source: FrameSource, video: string, size: Size, measured: readonly MeasuredArea[],
  frameOf: (sample: number) => number): Promise<ElementAreas['areas'] | { readonly failed: MeasuredArea; readonly why: string }>;
```

- **Steps:** `resetState`, then `runInitialSteps`-style entry (page and panels of `seg.entry`), then the layout actions through `issueAction`. For each
  area `performAction {highlight, style: measure_dark}`, held for 8 frames after the operation's end, then `measure_light`, 8 frames, then
  `clear_highlight`. Each step is followed to its end with the present 5 s limit. `measure.ts` reaches the host only through functions of `src/engine/presentation.ts`, as
  `tests/unit/source-scan.test.ts:336` demands.
- **Which frame:** the sixth of the eight. The screen shows a change up to about three frames after the operation's end, so frames 4 to 8 of each stretch are safe,
  and frame 6 is their middle. This gives the "at least six frames" of FR-026 as well.
- **Time:** two stretches are 267 ms at 60 frames per second, and each of the three operations takes about one tick of 10 ms and one poll. The bar of 500 ms (SC-037) holds
  at the default of 60 frames per second; at 30 a stretch is twice as long.
- **Errors:** a refused or failed operation gives `action_failed` with the contract's error; its retry rule is that of `retryVerdictOf` today. An unusable picture gives
  `capture_failed`, reason `element_not_measured`, class `retried`.
- **Which shot (FR-028).** The path of either finding is `/shots/<i>` of the area's first shot. The message names the element and all shots of the area, for example "shots 2 and 4: the place of
  main.weight_control could not be measured (not_filled)". When the fixed part fails, the finding is that of the first area that is not measured yet. An area without a shot (lane M23 only) has the
  segment's path, `/segments/<n>`, and names the element.
- **`readAreas`** goes once through `FrameSource.frames` (`src/capture/seams.ts`, the decode that the slate check uses) and keeps only the wanted frames.

**`src/engine/segment.ts`** (change). `#finishTake` computes markers and visible changes first. When there are areas to measure, it then ends the tracking, measures, and calls `finish`; without
one it calls `finish` and then ends the tracking, as today. `onAbortOrPause` stays armed until
`finish` has returned, so an abort during the measuring takes today's path: notes off, reset, recorder and host stopped. After `#checkFiles` the
areas are read and written to `<attempt>/element-areas.json`. `#promote` and `#rollback` treat this file as a fourth one:

- With areas: backed up, moved, hashed and recorded after the three, under the kind `element-areas`.
- Without areas, but with an earlier file or entry: the file is backed up and removed, and the entry is forgotten (`pm.forget`, `src/project/index.ts:70`). A rollback puts both back.
- `REPLAY_KINDS` stays the three kinds in every place that asks whether "all replay artifacts are current". The orphans have a list of their own, see `run.ts` below.
- The file is written with the hash and size of the recording as the capture record names them, which `#checkFiles` has just compared with the file.

**`src/engine/compile.ts`:** `CompiledSegment` gets `readonly neededAreas?: readonly SegmentArea[]`, only when there are any, like `holds?` today. A file of version 1 has none.

**`src/engine/index.ts`:** `EngineDeps` gets two members:

```ts
/** By default the capture module's own. Tests give frames. */
readonly frameSource: () => FrameSource;
/** What is measured after the content of a segment. By default `(seg) => seg.neededAreas ?? []`. Only lane M23 gives another list. */
readonly neededAreas: (seg: CompiledSegment) => readonly SegmentArea[];
```

- **The seam cannot change what is replayed (PD19).** `segment.ts` asks it once, when the content has ended. It gives element IDs and action indexes and nothing else. Each one is checked first: the element is in the validated
  schema, offers `highlight` and is no popup or tooltip; `afterAction` is null or a layout action of this very segment; at most 16 areas. Anything else throws `EngineError('invariant')`, and the attempt fails as `engine_defect`.
- The guard for the schedule stays as it is: `compile` freezes and registers its result (`compile.ts:66`, :363-371), and `run.ts` refuses every other object (`requireIssuedFor`, :122-126, called at :182 and :457). No file under
  `src/cli/` sets the seam; `source-scan.test.ts` gets a case for that.

**`src/capture/types.ts`:** `TakeContent` gets `readonly measuring?: { readonly startSample: number; readonly endSample: number }`. `finish` refuses a range that starts
before `contentEndSample`, and places the closing slate at `max(contentEnd + settle, measuring end + settle, loop + slateLead)`. `verifySource`
(`verify.ts`) leaves out the frames whose time lies inside the range, 100 ms added at its end for the screen's delay. The capture record holds nothing new.

**`src/engine/run.ts`:** `logNamesThisRun` drops the comparison of `demoSha256` and keeps `runConfigurationSha256`. `selection` also asks whether every needed area
is there (`src/assembly/areas.ts` below, same function as `status`). `forgetOrphans` (:496-520) filters on `REPLAY_KINDS` today; it gets its own list, `FORGOTTEN_KINDS`: the three and `element-areas`. Without that, the areas of a segment that was
removed from the file would stay in the manifest, stale for ever, and every `assembly-config` that reads the set `element-areas` would be refused, with no command to repair it. `ForgottenKind` in `jobs.ts:309` gets the
fourth name too.

### 3.7 Project manager

**`src/project/kinds.ts`**

```ts
export type RuleInput =
  | { readonly type: 'whole'; readonly kind: ArtifactKind }
  | { readonly type: 'set'; readonly kind: ArtifactKind; readonly when?: 'shots' }
  | { readonly type: 'part'; readonly part: PartName; readonly when?: 'shots' };
export interface KindRule { /* as today */ readonly optional?: true }   // `status` prints no "not-recorded" line for it
```

- New kind `element-areas` after `plugin-audio`: keyed by demo segment, `execution/segments/<key>/element-areas.json`, `REPLAY_INPUTS`, `replay: true`, `optional: true`.
- New demo-file part `shots`: the canonical JSON of the active shots without `description`. A note is no part of it, so editing a note changes nothing.
- **The part and the condition read raw bytes.** `partFingerprint` works on whatever JSON is on the disk, which may never have been validated. So neither calls `activeShots`. An entry of `shots` counts as active when it is an object with a
  member `show`, in a document whose `schemaVersion` is 2. A `shots` that is no array, an entry that is no object and an unknown marker never throw.
- `assembly-config` gets `{part: 'shots', when: 'shots'}` and `{set: 'element-areas', when: 'shots'}` at the end of its list. `final-video` depends on
  `assembly-config` as a whole, so it becomes stale with it, as today.
- **`when: 'shots'`** holds when the file on disk has an active shot; the set also needs one recorded `element-areas` entry. `inputRecords` (`record.ts`) writes a
  conditional input only then. `firstProblem` (`staleness.ts`) compares: used now and recorded, as today; used in one of the two only, `part shots changed` or
  `set element-areas changed`; in neither, nothing. So a manifest of a project without shots has the bytes of today.

### 3.8 The areas for assembly: `src/assembly/areas.ts` (new)

```ts
export interface ElementAreas {                                // contracts/assembly/element-areas.schema.json
  readonly schemaVersion: 1; readonly segmentId: string;
  readonly recording: { readonly sha256: string; readonly width: number; readonly height: number };
  readonly areas: readonly (NeededArea & Area)[];
}
export type AreasRead =
  | { readonly kind: 'none' } | { readonly kind: 'readable'; readonly areas: ElementAreas }
  | { readonly kind: 'problem'; readonly message: string };    // another version, not valid, other recording, not current

export function readElementAreas(projectDir: string, segmentId: string, recordingSha256: string,
  status: StatusReport): AreasRead;
/** Every needed area without a matching one, in file order. Empty for a file without area shots. */
export function missingAreas(demo: DemoFile, index: PresentationIndex | null,
  areas: ReadonlyMap<string, AreasRead>): readonly { readonly segmentId: string; readonly elementId: string; readonly why: string }[];
/** `segment <id>: the place of <elementId> is not measured in the current recording; run <runSegmentCommand>` */
export function missingAreaLine(projectDir: string, segmentId: string, elementId: string): string;
```

- `export`: these lines join `exportRefusals` before anything is built, exit 1. `preview`: they join the lines it prints at its end, and the shots that need them are
  left out of the assembly. `status`: one line per element under the segment. `run --resume`: such a segment is not kept.
- `AssemblyInput` gets three optional members, absent when unused: `shots` (the placed shots that can be drawn), `areas` (by segment), and on each `SegmentRecording` the
  recorded `markers` from the execution log's capture record.
- `index.ts` stays types only. `areas.ts` reads files and starts no process.

### 3.9 From shots to places: `src/assembly/shots.ts` (new), pure

```ts
/** Everything the arithmetic needs of a canvas (section 0.2). Another canvas gives other values, never another function. */
export interface CanvasShape {
  readonly canvas: Size; readonly unit: number;               // design pixels to canvas pixels
  readonly picture: Placement;                                // placePicture | previewPlacement
  readonly pictureArea: Placement;                            // between the bands (section 0.2)
  /** A strip's place where the picture keeps its size (R9), else null. */
  readonly freeStrip: Placement | null;
}
export interface LaidShots {
  readonly parts: readonly PicturePart[];                     // absolute frames, only where something differs from today
  readonly callouts: readonly Callout[]; readonly strips: readonly Strip[]; readonly labels: readonly DrawnText[];
  readonly warnings: readonly string[];
}
export function layShots(input: AssemblyInput, format: Format, shape: CanvasShape): LaidShots;

/** FR-034. */
export function viewOf(area: Area, recording: Size, proportions: Size): SourceRect;
/** The whole-pixel numbers that show `view` at `at`, and the view that they really show (R4). */
export function restingView(view: SourceRect, recording: Size, at: Size): RestingView;
/** 0 to 1, for frame `n` of `frames`: smooth at both ends, 1 on the last frame. */
export function progress(n: number, frames: number): number;  // u = (n + 1) / frames; 3u² - 2u³
/** FR-041 and FR-042. */
export function placeCallout(box: Size, element: Placement, free: Placement, picture: Placement, unit: number): CalloutPlace;
```

**Times.** A marker's content time is `(sample - content.startSample) / sampleRate`, from the capture record. Live holds are part of the content and lie after
their marker (`src/engine/apply-holds.ts:20-23`), so the marker is already before the time that the engine added. For the freezes of the assembly the video time of content
moment `c` is `opening + segment start + c + every freeze at a moment earlier than c`. A freeze **at** `c` does not count, so it belongs to what comes after (FR-016). A shot without
`fromMarker` starts at the first picture frame of its segment, the lead-in of the first segment included. One without `toMarker` ends at the first frame of the next segment, or at the
end of the last. All frames come from absolute times through `frameAt`, as in P15.

**Closing movements (FR-072).** A movement of 400 ms ends with the shot. When the shot has no `toMarker` and the voice still speaks during it, it starts at the
end of the voice. With fewer than 2 frames left it is a cut at the shot's end.

**Two zooms that touch** share one movement: the first one's closing is dropped, and the second one's opening goes from the first view to the second. The second one's `transition` decides. No part between them has the whole recording as its view.

**Change of size for a strip (R6).** The four edges of the picture go in a straight line with `progress`, from the full place to the reduced one. `pictureDuring(resize, n)`, exported, gives the place at one frame; the graph's expression follows
the same line. The strip lies at its final place from the shot's first frame to its last. In a frame of the change it shows the rows from `picture's lower edge + 20 design pixels` down, rounded up to an even row. At 1080p these are 0 rows
in the first 5 of 24 frames, then 4, 12, 20 and so on up to 140. `layShots` writes the first row that shows for each such frame into the assembly (section 3.11).

**Movement of a view.** `x`, `y`, `width` and `height` go in a straight line with `progress`. An element's edge on the screen is then a fraction of two linear functions of the progress. Such
a function has no turning point, so an edge can never go back (FR-036).

**View:** 15 % of the longer side as margin on every side, widened to the proportions, at least 40 % of the recording's width, moved inside. Over 90 % of the recording's area: whole picture and the
warning of FR-038. Enlargement = picture width of the **export** ÷ view width; above 2.5: the warning of FR-071. `warnings` are computed for the export's shape in both commands.

**Numbers at 1920 × 1080 for a 960 × 600 recording**

| Effect | Places |
|---|---|
| Zoom | The picture stays at 1440 × 900 at (240, 90) |
| Strip | Picture 1184 × 740 at (368, 90), 20 free, strip 1184 × 140 at (368, 850). Both together fill the 900 of the picture's area |
| Comparison | Two pictures 704 × 440, 32 apart, at x 240 and 976; the label above each; the block of label and picture in the middle of the area |

**Callout.** The box is as wide as its longest line plus 16 on each side, and as high as its lines (34 × 1.33 each) plus 10 above and below. The line width comes from a committed table of the font's advance widths,
`src/assembly/segoe-widths.ts` (new, printable ASCII, every other character as wide as the widest). It is made once by `EV/segoe-widths.mjs` from the font file's `hmtx` table. The box may lie anywhere in
the canvas outside the two text bands. The first of right, left, above, below that fits without touching the element is taken. The pointer goes from the middle of the box's side
to the nearest point of the element's edge. Coordinates are rounded so that box and line stay outside the element's pixels. During a zoom at rest "the element" is its place in the zoomed picture, computed from the view in effect
(FR-043). No callout is drawn in a frame in which a view moves or the picture changes size (FR-043 with R8), so a callout can get two or three stretches, each with its own fades.

### 3.10 The strip: `src/assembly/strip.ts` (new)

```ts
/** One frame's luma, `width * height` bytes: 33 for the background, 235 for the drawing. `window`: the last 50 ms at 48 kHz, one channel. */
export function drawWaveform(window: Float32Array, peak: number, size: Size, out: Uint8Array): void;
export function spectrumColumns(window: Float32Array, columns: number): Float32Array;                 // dB, before scaling
export function drawSpectrum(columns: Float32Array, highestDb: number, size: Size, out: Uint8Array): void;
/** The frames of one strip, in order, each a whole `yuva420p` picture. Reads the decoded plugin sound of P15 (`SampleSource`). */
export function stripFrames(strip: Strip, assembly: Assembly, source: SampleSource): Iterable<Uint8Array>;
```

- The sound is `pluginBlock` of `mix.ts`: the plugin's parts at their places in the mix, without gain and without the lowering. The two channels are averaged. During a freeze it is 0, so the
  strip is empty then, which is what is heard (FR-046).
- **Waveform:** least and greatest sample per column, `0.45 × height ÷ peak` each way from the middle. A column whose samples are all 0 draws nothing.
- **Spectrum:** the 2400 samples under a Hann window, filled with zeros to 8192, through a real FFT in this file (about 40 lines, no package). Column `i` stands for `20 · 1000^(i / (columns - 1))` Hz and takes the largest bin of its range, or
  the interpolated one where a column is narrower than a bin. Height `0.9 × height × (1 + dB below the highest ÷ 60)`, never below 0.
- **Peak** and **highest** are those of the whole segment, computed once before the first frame, at the video's frame times.
- **A frame** has the four planes of `yuva420p`: luma, two chroma planes of 128, and alpha, 0 for the rows that do not show yet (R6) and 255 for all others. Width and height are even. Not `gray`: FFmpeg reads that as full range, and the strip would come out with
  44 and 218 in place of 33 and 235 (section 1.1), more than the bar of 8 allows.
- **Encoding:** one FFmpeg call per strip, `-f rawvideo -pix_fmt yuva420p -s <w>x<h> -r <rate> -i pipe:0 -c:v ffv1 -pix_fmt yuva420p strip-<k>.mkv` in the work folder. The luma is limited range as it is written, so nothing is converted.
- **The pipe.** `ToolJob` in `src/assembly/ffmpeg.ts` gets `readonly input?: Iterable<Uint8Array>`; with it `stdio[0]` is a pipe, else `ignore` as today. The writer waits for `drain` when `write` returns false, and ends the pipe after the last frame.
  - **No write error is an error of its own.** A handler on `stdin` takes them all, whatever their code: on Windows an FFmpeg that has ended gives `EOF`, elsewhere `EPIPE`, a destroyed stream `ERR_STREAM_DESTROYED`. After one, no further frame is written. FFmpeg's exit code decides.
  - The wait for `drain` also ends when the child closes, when the job stalls and when it is stopped, so the writer never outlives the child.
  - `ffmpeg.ts` stays the only file of `src/assembly/` that starts a process.
- For the preview the same functions draw at its size and rate.

### 3.11 The assembly and the filter graph

New optional members, all absent when unused, so today's documents keep their bytes:

```ts
export interface SourceRect { readonly x: number; readonly y: number; readonly width: number; readonly height: number } // may be fractional
export interface RestingView {
  readonly kind: 'rest'; readonly view: SourceRect;            // the one in effect
  readonly crop: Placement; readonly scaled: Size; readonly cut: { readonly x: number; readonly y: number };
}
export interface MovingView {
  readonly kind: 'move'; readonly from: SourceRect; readonly to: SourceRect;
  readonly startFrame: number; readonly frames: number;        // absolute, so a part may start in the middle of a movement
}
export interface PicturePart {
  readonly fromFrame: number; readonly frames: number;
  readonly placement?: Placement;                              // default: the piece's
  readonly view?: RestingView | MovingView;                    // default: the whole recording
  readonly resize?: { readonly from: Placement; readonly to: Placement; readonly startFrame: number; readonly frames: number };
  readonly before?: { readonly sourceFrame: number; readonly placement: Placement; readonly view?: RestingView };
  readonly strip?: number;                                     // an index into `strips`
}
// Piece 'run' and 'held': readonly parts?: readonly PicturePart[]   covers the piece without a gap
// Assembly: readonly callouts?: readonly Callout[]; readonly strips?: readonly Strip[]; readonly cards?: CardDrawing
export interface Callout {
  readonly fromFrame: number; readonly toFrame: number; readonly fadeMs: number; readonly size: number;
  readonly box: Placement; readonly lines: readonly string[];
  readonly pointer?: { readonly fromX: number; readonly fromY: number; readonly toX: number; readonly toY: number; readonly width: number };
}
export interface Strip {
  readonly kind: 'waveform' | 'spectrum'; readonly place: Placement; readonly fromFrame: number; readonly toFrame: number;
  readonly soundFrom: number; readonly soundTo: number;        // the segment in the mix, 48 kHz samples; the scale's reference
  readonly windowMs: 50; readonly fill: 0.9; readonly rangeDb?: 60;
  /** While the picture changes size (R6): the first row that shows, one even number per frame from `fromFrame`, and per frame up to `toFrame`. All rows show between the two. */
  readonly opening: readonly number[]; readonly closing: readonly number[];
}
```

`TextRole` gets `comparison_label` (32 design pixels).

**A piece is never split (PD9).** Which recorded frame shows at which moment is decided by the piece, as today. Only after that, on the video's own frames, the stream
is cut into its parts. So an effect can never move a frame, and a hold inside an effect needs no rule of its own.

**`src/assembly/graph.ts`** (change). A piece without `parts` gives the text of today, character for character. With parts:

1. `trim, setpts, fps`, `tpad` and the cut to the piece's length, then `split` into its parts and `trim` for each.
2. A part at rest: `crop=<crop>:exact=1, scale=<scaled>:flags=lanczos:<BT.601 to BT.709>, crop=<cut>, format=yuv420p, pad`.
3. A part with a moving view. Export: `scale` to the picture's size, `perspective`, `format=yuv420p`, `pad`. Preview: `perspective` at the recording's size, then `scale`.
4. `resize`: the padded canvas through `perspective`; the clamped border is the background.
5. `before`: a second read of the same recording, one frame, cloned; `overlay` with `eof_action=repeat`.
6. `strip`: `overlay` with `alpha=straight` of the strip's file, cut to the part's frames, after the `resize` of that part.
7. `concat` of the parts. They all have the canvas's size, rate and format.

**Colour tags at an `overlay`.** FFmpeg converts silently between two inputs whose tags differ (section 1.1). So both inputs of every overlay carry `TAG_BT709` (`graph.ts:30`): the strip, the logo, and the canvas under them. The `before` picture and the
running one both come from the same BT.601 to BT.709 `scale` and are tagged by it. A graph without `parts` and without `cards` has no overlay and keeps its text.

**The half-pixel correction (C3).** For an input of `W × H` and a view of width `w` and height `h` with its corner at `(x, y)`, all in the filter's pixels, the corners are
`x + (w/W - 1)/2`, `x + w + (w/W - 1)/2`, and the same with `h/H` for the rows. `on` counts from 1 in each part, so the graph writes `(on - 1 + <offset>)` with the part's distance from `startFrame`. Options: `interpolation=cubic:sense=source:eval=frame`.

**Inputs:** the recordings, the audio and the chapters keep their numbers. Strips and the logo come after them.

**`src/assembly/text.ts`** (change). `assText` writes the callouts as events of a layer above the texts: box `{\an7\pos(0,0)\p1\fad(…)}`, pointer as a filled four-sided shape with `\p3` and coordinates × 4, text `\an5`. `\p<n>` divides by 2^(n-1), so `\p3` means quarter pixels; one constant holds the pair, `{ tag: '\\p3', scale: 4 }`. Colours: white on
`#141414`, pointer white. A callout's text goes through `escapeAss` like every other text. Without callouts and cards the file has the bytes of today.

**`src/assembly/build.ts`, `index.ts`:** `buildAssembly` calls `layShots` and joins its parts to the pieces. `VideoCompositor` gets `warnings(input: AssemblyInput): readonly string[]`, also pure; the
commands print each as `warning: <text>`. `build` keeps its signature.

**`src/assembly/render.ts`:** `requireInputs` also checks the logo; strips are made after the audio and before the picture.

### 3.12 Cards: `src/assembly/template.ts` (new), `branding/krate-audio/`

```ts
export interface CardTemplate {                                 // contracts/assembly/card-template.schema.json
  readonly schemaVersion: 1; readonly id: string; readonly logo: string;
  readonly colours: { readonly background: string; readonly text: string; readonly accent: string };
  readonly entranceMs: number; readonly logoHeight: number; readonly accentLine: { readonly width: number; readonly height: number };
}
export function shippedTemplates(brandingDir?: string): readonly string[];                  // folder names, sorted
export function readTemplate(id: string, brandingDir?: string): CardTemplate & { readonly sha256: string; readonly logoSha256: string };
```

- `brandingDir` is `branding/` of the application, found from the module's own URL. An ID is compared with `shippedTemplates` **before** it becomes part of a path. Refusals name the file: unknown ID (with the list), other version, invalid, logo missing.
- `EffectiveSettings` gets `template?: { id, sha256, logoSha256 }`, absent when unset. So the present comparison of settings makes `assembly-config` and `final-video` stale after a changed logo or colour. `changedSettings` goes over the members of both documents (C8).
- `Assembly.cards` holds the finished places: colours, logo (`{ templateId, file, sha256, placement }` for each card) and the line with its growing time. The renderer
  finds the logo in `branding/<templateId>/` and checks its hash, so the assembly holds no absolute path.
- The logo: `[<logo>]scale=<w>:<h>:flags=lanczos:out_color_matrix=bt709:out_range=tv,format=yuva420p,<TAG_BT709>`, then `overlay=<x>:<y>:alpha=straight` on the card's colour source, which gets `<TAG_BT709>` too, only when it has a logo. The matrix in `scale` alone
  is not enough: over an untagged canvas FFmpeg converts back to BT.601 (section 1.1). The line is an ASS shape, `\an5\fscx0\t(0,<ms>,\fscx100)`. Title and closing lines move down by half of the logo block, and keep their sizes unless they would leave the canvas; then the logo gets smaller.
- `render-configuration.json` with an unknown template is refused by `readRenderConfiguration`'s caller with exit 2, like any other wrong setting.

### 3.13 Commands (changes)

| File | Change |
|---|---|
| `src/cli/assembly-inputs.ts` | Reads the areas and the template under the lock, gives them to `assemblyInputOf`; `readRecording` also returns the markers; prints the compositor's warnings |
| `src/cli/export.ts` | Lines of `missingAreaLine` join the refusals |
| `src/cli/preview.ts` | The same lines at the end; shots without an area left out |
| `src/cli/status.ts`, `format-status.ts` | Both versions; one line per missing area; template problems like settings problems. **The areas are looked at only under a current, valid report** bound to the file's hash, by the checks of `loadNarrationProject` (`src/cli/narration-inputs.ts`), because `missingAreas` is defined for a valid file only. Otherwise, and only when the raw file has an active shot (section 3.7), one line: `element areas not checked: <that check's message>`, which names the command to run |
| `src/cli/run-command.ts` | Prints the measuring's times in the segment's summary; no place |
| `src/engine/deps` wiring in `src/cli/` | `frameSource`. Never `neededAreas` |

### 3.14 Documents

`FORMAT.md`: title, `schemaVersion` row, rows of `shots`, a section "Shots" with one runnable example per kind, the limits, the five rules, the looks of the styles in one sentence each, what changes the layout, and that an area belongs to the values at the end
of the content. `AUTHORING.md`: highlight the control that changes from just before to just after, one at a time; when each kind helps; emphasis helps only when it is rare; new files have version 2. `GUIDE.md`: shots, template, when to record again, the rebuild of the plugins, and "A sharp zoom"
with `zoomSeed` and 2.5 times. `presentation-api.md` and `presentation-implementers-guide.md` as FR-062 says.

### 3.15 Error model

| Where | Error | Surface |
|---|---|---|
| Validator | the five rules and the reused ones | `validate` exit 1; `run` refuses. An invalid file is never replayed |
| Plugin | undeclared style | `validation_failed` / `undeclared_style`, as today |
| Measuring, plugin refuses | `action_failed` with `contractError` | the attempt fails, retry as today for that code, nothing promoted |
| Measuring, picture unusable | `capture_failed` / `element_not_measured` | retried like `content_uniform`'s class `retried`; then the segment fails, exit 4 |
| `element-areas.json` cannot be written or promoted | `artifact_write_failed` | rollback of all four |
| Area missing, other version or other recording | `missingAreaLine` | `export` 1; `preview` 0 with the line; `status` 0 with the line |
| Area shots in a file that is not validated, or changed since | `loadNarrationProject`'s refusal | `export` and `preview` refuse as today; `status` 0 with "element areas not checked" |
| A list of areas from the engine's seam that does not fit the file | `EngineError('invariant')` | the attempt fails as `engine_defect` |
| Template | `TemplateProblem` with the file's name | exit 2; `status` prints it |
| Strip or picture render | `AssemblyError` `tool_failed`, `stalled`, `stopped`, `write_failed` | 4 or 5, as today. The old video stays |
| Built assembly fails its schema | plain `Error`, a defect | as today |

---

## 4. Contracts

| Contract | Version | Change | Where the version is checked |
|---|---|---|---|
| `contracts/demo-file/demo-file.schema.json` | 1 and 2 | section 4.1. In the **same commit** (step 8): `FORMAT.md` with a runnable example for each kind, and both `walkthrough-emphasis.json`. All present examples, trials and rule fixtures must still validate there | `src/validator/gate.ts` before the schema; `src/cli/status.ts`; both through `demoSchemaVersions()` |
| `contracts/validation-report/validation-report.schema.json` | 1 | five rule IDs in its closed list | as today |
| `contracts/catalog/catalog.schema.json` | 1 | `formatVersion`: `{ "enum": [1, 2] }` | the contract test |
| `contracts/assembly/element-areas.schema.json` | 1, new | section 4.2 | `readElementAreas`: version, then schema; the engine checks what it writes |
| `contracts/assembly/card-template.schema.json` | 1, new | section 3.12 | `readTemplate`: version, then schema |
| `contracts/assembly/assembly.schema.json` | 1 | the optional members of section 3.11; `settings.template` | `readAssembly`. An older build refuses the new members, the schema is closed |
| `contracts/assembly/render-configuration.schema.json` | 1 | `"template": { "type": "string", "pattern": "^[a-z][a-z0-9-]{0,31}$" }` | `readRenderConfiguration` |
| `contracts/project/project.schema.json` | 1 | `element-areas` in `kind`, `keyedKind` and `replayKind`; `shots` in `partName` | the manifest reader, as today |
| `contracts/execution/execution-log.schema.json`, `run-record.schema.json` | 1 | reason `element_not_measured` in both copies of `categoryReason`; optional `measuring` in the log | `readExecutionLog`, as today |
| `contracts/execution/run-record.schema.json:43`, `run-event.schema.json:45` | 1 | `element-areas` in the closed list `forgotten[].kind`, in both files | as today |
| `specs/krate-demo/contracts/presentation-api.md` | 1.0, stays | FR-062 | the provider's negotiation, as today |

### 4.1 `demo-file.schema.json` (fragment)

```json
"schemaVersion": { "enum": [1, 2] },
"shots": { "type": "array" },
...
"if":   { "properties": { "schemaVersion": { "const": 1 } } },
"then": { "properties": { "shots": { "type": "array", "items": { "$ref": "#/$defs/shotNote" } } } },
"else": { "properties": { "shots": { "type": "array", "items": { "$ref": "#/$defs/shot" } } } },

"shot": {
  "type": "object", "additionalProperties": false, "required": ["segmentId", "description"],
  "properties": { "segmentId": {}, "description": {}, "fromMarker": {}, "toMarker": {}, "show": { "$ref": "#/$defs/show" } },
  "dependentRequired": { "fromMarker": ["show"], "toMarker": ["show"] }
},
"show": {
  "type": "object", "required": ["kind"], "properties": { "kind": { "type": "string" } },
  "discriminator": { "propertyName": "kind" },
  "oneOf": [{ "$ref": "#/$defs/showZoom" }, { "$ref": "#/$defs/showCallout" }, { "$ref": "#/$defs/showWaveform" },
            { "$ref": "#/$defs/showSpectrum" }, { "$ref": "#/$defs/showComparison" }]
}
```

`shotNote` is today's `$defs/shot`, unchanged. `shots` itself has no bound today and gets none. `kind` must stand in `$defs/show` itself, because Ajv's `strictRequired` refuses a `required` name without a property beside it (seen in the check of section 1.1). The
discriminator's rules: https://ajv.js.org/json-schema.html#discriminator. The present fixture for an unsupported version, `schema-version-2.json`, becomes one of version 3.

### 4.2 `element-areas.schema.json` (fragment)

```json
{ "$id": "urn:krate-demo:element-areas:v1", "type": "object", "additionalProperties": false,
  "required": ["schemaVersion", "segmentId", "recording", "areas"],
  "properties": {
    "schemaVersion": { "const": 1 }, "segmentId": { "$ref": "#/$defs/demoId" },
    "recording": { "required": ["sha256", "width", "height"], "...": "closed" },
    "areas": { "type": "array", "minItems": 1, "maxItems": 16, "items": {
      "required": ["elementId", "afterAction", "x", "y", "width", "height"],
      "properties": { "afterAction": { "type": ["integer", "null"], "minimum": 0 }, "width": { "type": "integer", "minimum": 8 } } } } } }
```

### 4.3 The messages of the measuring

No method, notification or schema of the host protocol changes. The measuring uses `presentation.resetState`, `presentation.setState`, `presentation.performAction` and
`presentation.waitForOperation`. One area is three pairs of these:

```json
{ "jsonrpc": "2.0", "protocol": 1, "id": 91, "method": "presentation.performAction", "params": { "request": {
  "elementId": "main.weight_control", "action": "highlight", "arguments": { "style": "measure_dark" },
  "schemaRevision": 2, "schemaGeneration": 1 } } }
{ "jsonrpc": "2.0", "protocol": 1, "id": 91, "result": { "response": { "apiVersion": { "major": 1, "minor": 0 }, "operationId": 40, "status": "accepted" } } }
```

The plugin's events arrive in today's notification of `contracts/host-protocol/presentation-events.schema.json`. No message holds a place.

---

## 5. Dependencies

No new npm package, no new tool, no SDK class that the repository does not already use. None is a model SDK, a speech SDK or an MCP library.

| Dependency | Version | Verified against |
|---|---|---|
| Node | ^24.12.0 (`package.json`) | `stdin` as a pipe and back-pressure: https://nodejs.org/docs/latest-v24.x/api/child_process.html, https://nodejs.org/docs/latest-v24.x/api/stream.html#writablewritechunk-encoding-callback |
| ajv | 8.20.0 | https://ajv.js.org/json-schema.html (discriminator, `if`, `dependentRequired`) and the check of section 1.1 |
| vitest, typescript, eslint, typescript-eslint, vite, @types/node | 5.1.2, 6.0.3, 10.17.0, 8.76.0, 8.4.4, 24.19.5 | unchanged |
| FFmpeg | `9.1-full_build-www.gyan.dev` | https://ffmpeg.org/ffmpeg-filters.html: `perspective` (11.196), `crop`, `scale`, `overlay`, `split`, `tpad`, `concat`, `ass` (11.5); options also read with `ffmpeg -h filter=<name>` of this build |
| ASS override tags `\p`, `\fad`, `\t`, `\fscx`, `\an`, `\pos` | libass of that build | measured, section 1.1, the scale of `\p3` included |
| FFmpeg's `overlay` options `alpha`, `format`, `eof_action`; `rawvideo` input in `yuva420p` | the build above | `ffmpeg -h filter=overlay` of this build; the colours measured, section 1.1 |
| VSTGUI (vendored) | `extern/vst3sdk/vstgui4` | `vstgui/lib/platform/win32/direct2d/d2dgraphicscontext.cpp:275-301`, `:572-598`; `vstgui/lib/cviewcontainer.cpp:878-885`; `vstgui/lib/cdrawcontext.cpp:236-243` and `cdrawcontext.h:279-300` (`ConcatClip`); `CView::setMouseEnabled`, `renderBitmapOffscreen` as used today in `HELPER/presentation_overlays.cpp:42` and `plugins/profundum/tests/unit/presentation/presentation_oracle.cpp`, `renderFrame` |
| Catch2 | the tree's | unchanged |

---

## 6. Safety design

- **Where plugins come from.** Gate tests load no bundle but the fixture, from the build tree by path. The plugin cases use editors compiled into `profundum_tests` and `seraphis_tests`. Lanes load
  `build/krate-demo-probes/VST3/Release/<Plugin>.vst3` by full path. No code path of this phase looks into a system VST3 folder.
- **Install switches.** `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` are ON by default. Every lane script reads both from the tree's `CMakeCache.txt` before it builds and after it, and stops with exit 2 when one is ON. Lanes
  B17 and B16 have the function for it.
- **Settings.** C++ tests of the zoom use `tests/test_helpers/scoped_settings_dir.h`; the plugin test programs start through
  `specs/krate-demo-phase17/evidence/test-profile.mjs`, which redirects the user profile. In real recordings the host session has its own redirected profile, where `zoomSeed` and the update seed are written. The
  user's remembered zoom is neither read nor written.
- **Files.** The engine writes inside the project only. Tests use `tests/helpers/temp-dir.ts`. Strips and texts go to `render/.work`, which the lock's holder removes. A template ID is checked against the shipped list before it is part of a path.
  Areas are written only after the recording's hash is known.
- **Notes and processes on an abort.** The measuring starts after the last note's end. The hook of `segment.ts` (`onAbortOrPause`) stays armed until `finish` returns: it sends clear and panic at once, ends the take, and the cleanup resets the presentation, closes
  the editor and stops recorder and host. A test aborts in every step of the measuring.
- **Audio thread.** No code of this phase is reachable from `process()`. The present probe and lint prove it again (SC-036, SC-023).
- **UI thread.** Every new view call happens in `setHighlight`, `refreshOverlays` or `draw`, which run on the UI thread today; `PresentationUiThreadCheck` notes the first two.
- **No place leaves the recording.** `area.ts` failures have a closed list of words. A gate case searches every message, log, finding, event and console line of a full run for the numbers of the measured rectangle (SC-005).
- **Untrusted files.** `element-areas.json`, the template and the demo file are read as version, then schema, then use. Texts reach FFmpeg only as files, through `escapeAss`.
- **Never in a test or a gate:** a system plug-in folder, `C:/ProgramData/Krate Audio`, the user's settings, the network, a real desktop, a build of a plugin bundle, pluginval, `tools/gen-screenshots.js`, an LLM, voice files, CI triggers. The hidden case
  `Profundum_ReferenceRects` runs in lanes only.

---

## 7. Test plan

Lanes: **O** = orchestrator (`npm test`, vitest, and `npm run test:contracts`, `node --test`), **P** = `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"`,
**N** = native (Catch2 through `run-gate.js`), **T** = tooling (`node --test "EV/*.test.mjs"`), **F** = real FFmpeg (`npm run test:assembly`, opt-in, never in CI), **U** = a lane of section 10. New
test files are in `tests/unit/` unless a folder is given.

### 7.1 Helpers and phase-base fixtures

- **Phase base, written by the unchanged code in step 1:**
  - `tests/fixtures/assembly/phase23-base/`: assembly, preview assembly, SRT and manifest as text, for four projects of `tests/helpers/assembly-project.ts`: one segment; three segments with voices and holds; a file with
    shots as notes; all settings changed. Hashes of generated sound files are replaced by one word. The filter graph, the ASS and the chapter text of each are kept too, although the spec does not ask for them: they show that the video's instructions did not change.
  - `tests/fixtures/demo-files/phase23-base-reports/`: the validation report's JSON and text for every example under `authoring/examples/` and every accepted trial file under `specs/krate-demo/trials/`.
  - `tests/fixtures/engine/phase23-base-messages.json`: every message that the engine sends to the fake host, method and parameters in order, for a run of Profundum's `walkthrough-presentation.json`, which has layout actions and highlights. The words that differ
    from run to run (attempt and take IDs, folders, times) are replaced by one word each. Written before `segment.ts` changes; a list made later would only confirm the new code.
  - `.gitattributes`: `apps/krate-demo/tests/fixtures/assembly/phase23-base/** text eol=lf` and the same for `apps/krate-demo/tests/fixtures/engine/**`; the reports' folder is covered by the present line for `tests/fixtures/demo-files/`. `branding/** text eol=lf` with `*.png binary`, because the template is hashed.
- **`tests/helpers/fake-presentation.ts`** draws: the fake host knows a rectangle for each element and, when a measuring highlight is on, the frames that its fake `FrameSource` gives have it filled. Faults to plan: refuse a highlight, smear the edge, add a second spot, give one picture only.
- **`tests/helpers/scripted-capture.ts`** accepts and records `measuring`.
- **`tests/helpers/assembly-project.ts`** gets options for shots, areas, markers and a template.
- **`tests/assembly-real/media.ts`** gets a recording with a coloured rectangle at a given place and P15's frame number in each frame. `read-back.ts` gets the edge search (`edgesOf(frame, colour)`, with a fraction of a pixel from the
  neighbour's value) and the strip's column reader.
- **C++:** `tests/test_helpers/presentation_highlight_look_probe.h`, `fixture-plugin/tests/fixture_render_support.{h,cpp}` (section 3.3). No new test executable, so the rules for a new one (one allocation override, `pinSimdDispatchForTests()`) do not apply.

### 7.2 Success criteria

| SC | Test file: cases | Assertion | Lane |
|---|---|---|---|
| 001 | `demo-versions.test.ts`: "every example and trial has the report of the phase base", "version 2 is accepted", "version 1 refuses each new member", "version 3 names both versions", "status reads version 2" | Text equality with the fixture; rule IDs and the message | O |
| 002 | `contracts/demo-file/demo-file-contract.test.mjs` with `fixtures/{valid,invalid}/shot-*.json` | One valid per kind; one invalid per missing, extra or misplaced member; `kind: "highlight"` refused | O |
| 003 | `validator-shots.test.ts`; `validator-rules.test.ts` with five new fixture folders and more pairs for reused rules | Exactly the expected rule and path. A table over all 25 ordered pairs of kinds. One refusing file for each layout action, panel `open` and `close` included; popup `open` accepted. Report text and schema. **Each trigger on its own**, see the table below | O |
| 004 | `measure-styles-hidden.test.ts` | No string that begins with `measure_` in the catalog and in any file of the pack; `invalid_action_arguments`; the snapshot still has both | O |
| 005 | `no-coordinates.test.ts` (extended), `measuring-no-place.test.ts` | Exactly 23 pointers, each still there; every name reported when planted; the demo-file schema has 0. In a full fake run with a rectangle of four unlikely numbers none of them, and no pair of them, is in a message, log, finding, event or console line. Every message is valid by its schema | O |
| 006 | `capture-area.test.ts` | 20 rectangles × 3 sizes with noise of ± 4: exact; the four refusals by their word | O |
| 007 | `engine-measure.test.ts` | The list of operations equals the expected one; sample order; the slate at least `settleMs` after the last clear, also with `slateLeadMs` 100 and `settleMs` 700; 3 shots with 2 pairs give 2 areas; messages without an area shot equal `phase23-base-messages.json`; times in the log; uniform frames inside pass, one in the content fails. **FR-030:** with areas the log has no `presentation_changed_unexpectedly`, and `visibleChanges` and `markers` given to `capture.finish` equal those of the same segment without the shot. Counter-case: a real unexpected change in the content, in a segment with areas, is still reported once. **FR-029:** the file has the `sha256`, width and height of the promoted recording, and the manifest one `element-areas` entry | O |
| 007, the seam | `engine-needed-areas.test.ts`; `source-scan.test.ts` | An unknown element, an element without `highlight`, a popup, an `afterAction` that is no layout action of the segment, and 17 areas are each refused with `engine_defect`, and nothing is promoted. A valid list of the seam is measured, with an unchanged schedule. A copied `CompiledDemo`, and one with other `neededAreas`, are still refused by `requireIssuedFor`. No file under `src/cli/` names the seam | O |
| 008 | `engine-measure-failures.test.ts` | Refusal, unusable picture, failing write, failing record, abort in each of the measuring's steps: category, untouched earlier files and manifest bytes, panic sent, reset done, attempt folder kept as today. **The finding:** `/shots/<i>` and the element; an area that shots 1 and 3 share has the path of shot 1 and names both; a failed fixed part names the first area; an area without a shot has the segment's path. **An earlier file (FR-029):** a take after the shot is gone leaves no `element-areas.json` and no entry; when that promotion fails, at the removal, at the `forget` and at a later record, file and entry are back, byte for byte | O |
| 009 | `shots-staleness.test.ts`, `run-resume-shots.test.ts` | Each change of FR-032: recordings current, video stale, 0 segments recorded. New element: export 1 with the line and 0 starts of FFmpeg, status the same line, preview 0 with the line and without that effect only, resume records that one. The printed command with `<exe>` replaced goes through `parseCommand`. The four reasons to record again. **A removed segment:** two segments with areas, one is removed, `run --resume`: `export` exits 0, the manifest has no entry of the removed one, and the run record lists four forgotten kinds. **Files that are not valid:** `status` with an unknown marker in a shot prints "element areas not checked" and exits 0; `parts.test.ts` gives the part `shots` and the condition a `shots` that is a number, entries that are null, and `show` in a version 1 file: no throw | O |
| 010 | `assembly-unchanged.test.ts` | The phase-base texts, byte for byte | O |
| 011 | `shots-view.test.ts` | Property checks over 5 sizes × 9 places; 100 % against 150 %; 89 % and 91 %; 2.4 and 2.6; 40 % is not widened | O |
| 011, FR-035 | `shots-view.test.ts`: "two zooms that touch" | For move/move, move/cut, cut/move and cut/cut: one transition, whose `from` is the first view and whose `to` is the second; no part from the first zoom's first rest to the second one's last has the whole recording as its view. Two zooms one frame apart do go back to the whole picture | O |
| 012 | `shots-callout.test.ts` | 5 sizes × 200 places from a seeded generator: inside, outside the bands, 0 pixels in common with the element, or the warning. **FR-043 and R8:** a callout over a zoom, once on the zoom's element and once on one inside it: the pointer ends on the edge of the element's place in the zoomed picture, computed in the test from the area and the formula of FR-034. No callout has a frame in which a view moves or the picture changes size | O |
| 013 | `shots-strip-panels.test.ts` | No overlap, proportions, the strip's sources, `windowMs` 50. **R6:** in every frame of both size changes the first row that shows lies at least 20 design pixels below the picture's lower edge and less than 2 rows further; the number of rows never falls while opening and never rises while closing; all rows between the two; the strip is there from the shot's first frame to its last | O |
| 014 | `assembly-shots-same.test.ts` | Two builds byte-equal, the second in a child process (`tests/helpers/build-assembly-child.ts`); frames, cues, chapters and audio plan equal those without shots | O |
| 015 | `card-template.test.ts`, `branding-names.test.ts`; `contracts/assembly/assembly-contract.test.mjs` | Shipped file valid; three refusals with the file's name; stale after a changed logo and after removing the member; one planted ID found and no other | O |
| 016 | `format-doc.test.ts`, `authoring-doc.test.ts`, `guide-doc.test.ts`, `authoring-examples-*.test.ts`, `contracts/catalog/catalog-contract.test.mjs`; `apps/krate-demo/contracts/presentation/highlighting-text.test.mjs` (new) | Members, rules and limits named; examples valid; `formatVersion` 2 and equal to the highest version; both style names; the sentence of FR-062; the entry in the guide is gone | O, P |
| 017 | `package.test.ts` (exists), the npm checks; one `.test.mjs` for each lane script | 0 findings; `dependencies` and `devDependencies` as listed; one planted bad record for each bar is refused | O, T |
| 018 | `presentation_highlight_look_test.cpp` in both plugins: `<Plugin>_HighlightLook` | The spec's table of times and values; pixels unchanged from 600 to 5000 ms; the picture after the clearing; the 95 % bar | N |
| 018, names | `EV/highlight-styles.test.mjs` | After S23: the names in the source equal the choice in `lane-s23/result.json`, 0 literals or enumerators of another look; `highlightStyles` in the schema and the capabilities of each changed metadata fixture equal the same list | T |
| 019 | `<Plugin>_PresentationConformance`, fixture conformance and its two new negatives | The probe has no finding; each negative has exactly its own | N |
| 020 | `<Plugin>_HighlightMeasureStyles`; `KrateDemoFixture_MeasureStyles`; `Profundum_PresentationSchemaRevision` and its Seraphis counterpart | ≥ 98 % inside, 0 outside, at every step of `kScaleSteps`; the fixture at one scale; revision 2, listing `r2` | N |
| 021 | `<Plugin>_HighlightLookSeveral` | Side by side and nested; shade once; menu and tooltip equal with and without; changed style reported and drawn | N |
| 018, 021, redraw of a part | `<Plugin>_HighlightLookPartialRedraw` | For every look, in its final state: the frame drawn whole, then once more for a rectangle of 30 × 20 units, on the shade only, across an element's edge, and at zoom 125 %. No pixel inside or outside the rectangle differs from the whole drawing by more than 2 code values | N |
| 022 | `<Plugin>_HighlightLookCleanEnd`, tag `[lifecycle]` | 0 views; `overlayRedraws()` unchanged over ten ticks; `tickCount` stops after the close; state bytes and parameters equal | N |
| 035 | `shots-edges.test.ts` | First and last frames for all five kinds between two neighbours; titles, cues and chapters equal; without `toMarker` | O |
| 036 | steps 4 and 14 of section 8.5 | logs of the build, made after the object folders were removed (section 8.4), of clang-tidy, the two allocation cases, the two lints, `git diff --name-only <base>` without `.uidesc` | N, T |
| 024 | `tests/assembly-real/shots-zoom.test.ts`, `shots-callout.test.ts`, `shots-strip.test.ts`, `shots-comparison.test.ts`, `cards.test.ts` | The spec's table, bar 8 of 255. Read from the **composed video**, not from the strip's file or the ASS text: the strip's background has the canvas's luma and its drawing 235, both within the bar; during the size change the rows above the first one that shows are the canvas's; box and pointer lie at their places, which fails when the drawing scale is wrong; a coloured test logo and a half-transparent one have their BT.709 colour over the card. `shots-zoom` renders two touching zooms, `shots-callout` a callout inside a zoom | F |
| 025 | `shots-zoom.test.ts`: "an edge never goes back" | ≤ 0.5 px over all frames of both movements | F |
| 026 | `tests/assembly-real/shots-holds.test.ts` | The four holds, the neighbour segments, the end of the voice | F |
| 027 | `tests/assembly-real/shots-sound.test.ts` | Equal number of frames; difference of the decoded sound below -80 dBFS | F |
| 028 | the files of SC-024 with `profile: 'preview'` | The same bars, scaled. Then the same files exported with the presets `instagram-reels` (1080 × 1920) and `square-post` (1080 × 1080): the bars of SC-024 at the places of section 0.2 | F |
| 029 to 033, 037, 038, 023 | section 10 | | U |
| 034 | `demo-ci.yml` | below | CI |

**The triggers of SC-003.** One refused and one just accepted file for each row, with the exact path.

| Rule | Refused | Accepted beside it |
|---|---|---|
| `unknown_shot_marker` | an unknown name in `fromMarker`, in `toMarker` and in `show/beforeMarker`; a marker of another segment | the segment's own marker in each |
| `shot_time_invalid`, order | `toMarker` equal to and before `fromMarker`; `beforeMarker` equal to and after the start | `toMarker` 1000 ms (or 2000 ms) after; `beforeMarker` just before the start |
| `shot_time_invalid`, length | 1999 ms for `zoom` with `move`, with the default transition, and for `comparison`; 999 ms for `zoom` with `cut`, `callout`, `waveform`, `spectrum` | 2000 ms and 1000 ms |
| `shot_not_measurable` | a snapshot without `measure_dark`, one without `measure_light`; a popup; a tooltip; 17 areas in a segment | both styles; 16 areas; `waveform` with neither style |
| `shot_conflict`, `shot_layout_changes` | the 25 pairs and the layout actions, above | a shot that touches; a layout action at the shot's start |
| reused rules | `unknown_demo_segment`, `unknown_element`, `unsupported_action`, `presentation_unavailable`, `element_unavailable` at the start and at `beforeMarker` | |

- **What only CI can prove (SC-034):** job `orchestrator-windows` for SC-001 to SC-017 and SC-035 without the `EV/` cases; job `native-windows` for SC-018 to SC-022, its warning check and its presentation bundle check, on the runner's compiler. PENDING-CI until the roadmap's one pull request.
- **Tags of the new C++ cases:** `[profundum]` or `[seraphis]`, `[presentation]`, `[highlight-look]`; `[lifecycle]` for the clean end; the fixture's case has `[krate-demo][fixture]`. None asserts a wall clock, so none has `[wallclock]`. None is `[long]`:
  a render of the editor is a few milliseconds, and the cases move a test clock. A case that reads more than 15 s is split by look.

### 7.3 Functional requirements

| FR | Proof |
|---|---|
| 001, 003 | SC-018; `test_presentation_helper_styles.cpp` in `shared_tests` (new): `Shared_PresentationHighlightStyles`, tags `[presentation][helper]`, the arithmetic of `highlightDrawingAt` before 0, at each end and long after |
| 002 | SC-029, SC-018 names |
| 004, 009 | SC-019 |
| 005, 007 | SC-021; `shared_tests` for the no-op rule with another style and for a replaced view |
| 006 | SC-022, SC-038 |
| 008, 010 | SC-020 |
| 011, 065 | SC-023, SC-036; `tools/lint-presentation-api-guard.js`; `tools/check-presentation-absent.js` |
| 012, 021, 061, 062 | SC-016, SC-033 |
| 013, 022 | SC-001 |
| 014, 015 | SC-002 |
| 016 | `shots-times.test.ts` (freeze and live hold at both ends of a shot), SC-026 |
| 017, 018, 020, 051 | SC-003 |
| 019 | SC-004 |
| 023, 033 | SC-005 |
| 024, 026 | SC-007 |
| 025 | SC-007, SC-037 |
| 030 | SC-007 (warning, visible changes and markers, with the counter-case; times in the log), SC-037 |
| 027 | SC-006, SC-037 |
| 028 | SC-008, "The finding" |
| 029 | SC-007 for the file and its entry; SC-008, "An earlier file" |
| 031, 032, 067, 060 | SC-009 |
| 034, 038, 071 | SC-011, SC-024 |
| 035 | `shots-view.test.ts` "two zooms that touch", SC-024, SC-025 |
| 036, 037 | SC-024, SC-025, SC-026, SC-030 |
| 039 to 042 | SC-012, SC-024, SC-030 |
| 043 | SC-012 (callout over a zoom), SC-024 (the same, rendered) |
| 044 to 047, 070 | SC-013, SC-024; `strip.test.ts`: peak column of a tone, height of the loudest moment, silence |
| 048 to 050 | SC-013, SC-024 |
| 052 to 054 | SC-015, SC-024 |
| 055 | the card cases over a wide, an upright and a square canvas (`assembly-build.test.ts`, `cards.test.ts`) |
| 056, 057 | SC-014, SC-027 |
| 058 | SC-010; a manifest of a project without shots, compared byte for byte |
| 059, 072 | SC-035, SC-026 |
| 063, 064 | SC-017 |
| 066 | step 0's record in `EV/records/start.md` |
| 068, 069 | `EV/amended-rows.test.mjs`: each row of the spec's table names this phase in its document; SC-002 for the refused `kind` |
| 066 | the same file: `EV/records/start.md` says that `layout.ts` was there |

### 7.4 Existing tests that change

No bar is loosened and no assertion is removed without a successor. `EV/test-edits.md` lists each edit with its reason, as in Phases 17 and 18.

| Test | Change |
|---|---|
| `presentation_highlight_test.cpp` (both plugins) | The outline's pixels are those of the chosen look; overlay rectangles come from `elementRect()` |
| `presentation_oracle.cpp`, `overlayRects` and the reported style in `readViews` (both) | The element's rectangle; the style of the live view |
| `presentation_errors_test.cpp`, `presentation_schema_test.cpp` (both) | `highlightStyles`, `schemaRevision` 2, the listing's name |
| `plugins/shared/tests/test_presentation_helper.cpp:714-746` | Three view classes while look A exists |
| `plugins/shared/tests/test_presentation_helper_panels.cpp:140`, `…_bindings.cpp` | The new constructor and entry type |
| `fixture_schema_test.cpp`, `host/tests/test_double_plugin.cpp` and its users in `krate_demo_host_tests` | Three styles, the revision |
| `tests/host-real/metadata-fixture.test.ts` | The stored schema declares both measuring styles and the new revision |
| `assembly-ffmpeg.test.ts` | The options of a job with `input`; the pipe cases of section 11 |
| `contracts/execution/execution-contract.test.mjs`, `engine-jobs.test.ts`, `engine-modes.test.ts` | Four kinds can be forgotten; three when the segment had no areas |
| `no-coordinates.test.ts` | 14 becomes 23 exceptions, two more start schemas, four more names |
| `contracts/demo-file/fixtures/invalid/schema-version-2.json` | becomes version 3 |
| `gate.test.ts`, `status-cli.test.ts` | "only version read" becomes both versions |
| `validator-registry.test.ts`, `rules-table.test.ts`, `format-doc.test.ts`, `catalog-complete.test.ts`, `authoring-catalog.test.ts` | Five rows; `formatVersion` 2 |
| `rules-table.test.ts`, `manifest.test.ts`, `not-recorded.test.ts`, `parts.test.ts` | One kind and one part more; no `not-recorded` line for it |
| `run-cli-run.test.ts`, `engine-modes.test.ts` | Resume after a changed file hash keeps the segment |
| `authoring-examples-{profundum,seraphis}.test.ts`, `authoring-pack-*.test.ts` | One more example |
| `assembly-schemas.test.ts` | New optional members, each refused when misspelled |

---

## 8. Build integration

### 8.1 `package.json`, configuration

No new script and no new dependency. The globs of `test:contracts` cover the new contract cases, those of `test:host` the new `measure-fixture.test.ts`. `.gitattributes` as in section 7.1.

### 8.2 CMake and clang-tidy

- `plugins/shared/CMakeLists.txt:205-215`: `presentation_highlight_styles.cpp` joins `krate_presentation_helper`. The target exists only with `KRATE_PRESENTATION_API`, so no helper file names the option.
- `plugins/shared/tests/CMakeLists.txt`, `plugins/profundum/tests/CMakeLists.txt` (`if(KRATE_PRESENTATION_API)`, :171-198), its Seraphis counterpart, and `fixture-plugin/tests/CMakeLists.txt`: the new files. New test files carry the unity-build namespace of their neighbours (`tools/wrap-test-unity.js`).
- No new target, option or executable. The first C++ under `apps/krate-demo/` came in Phase 5: the target `krate-demo` is in `tools/run-clang-tidy.ps1` (:88, :308). It is not in the `.sh`, because Krate Demo is Windows-only. Nothing to add.

### 8.3 CI and the commit gate

- `.github/workflows/demo-ci.yml` does not change. `orchestrator-windows` runs vitest and the contract globs; `native-windows` builds the plugins with the API on, and runs `[presentation]`, `[ui]` and `[lifecycle]` of both plugins, `shared_tests` and the fixture's tests.
- CI has no FFmpeg, so `test:assembly` does not run there.
- Lints that must stay green: `lint-plugin-presentation.js`, `lint-presentation-api-guard.js`, `lint-audio-thread-allocations.js`, `lint-process-allocation-probe.js`, `lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-demo-no-ai.js`, `lint-demo-plugin-names.js`,
  `lint-apple-globals.js`, `lint-finite-bitmask.js`, `lint-serial-test-runs.js`, `lint-test-scope.js`, `lint-tidy-scope.js`, `lint-site-seo.js` (the documents of the plugins do not change).

### 8.4 Gates per task

- **TypeScript tasks:** `npm run typecheck`, `npm run lint`, `npx vitest run`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names`. Tasks that touch the filter graph, strips or cards also `npm run test:assembly`, alone.
- **C++ tasks**, in the tree `build/krate-demo-probes`. When it does not exist (`tools/clean-test-output.js --apply` deletes it at the end of a phase), it is configured with both installs OFF:
  ```bash
  "C:/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON \
    -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"
  "C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target krate_demo_host KrateDemoFixture \
    shared_tests profundum_tests seraphis_tests krate_demo_fixture_tests krate_demo_host_tests -- -m:2 /nr:false
  node specs/krate-demo-phase17/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release --share 4 \
    --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.],[krate-demo][fixture]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.],[krate-demo][host]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' \
    shared_tests profundum_tests seraphis_tests krate_demo_fixture_tests krate_demo_host_tests
  ```
  The fixture's cases carry `[krate-demo][fixture]` and the host's `[krate-demo][host]`, and a comma starts a new alternative that needs its own exclusions. The cap `-m:2` is the roadmap's (`specs/Krate-demo-roadmap.md:2214`). The host, the fixture plugin and the test programs install nothing.
  The targets `Profundum` and `Seraphis` themselves are built in lane B23 only. A build log goes through `tools/check-build-warnings.js`.
- **The log of SC-036** (steps 4 and 14). An incremental build prints a file's warnings only when it compiles that file. So the step first removes these object folders of `build/krate-demo-probes` by their full names, builds with the command above, and gives **that** log to `check-build-warnings.js`:
  `plugins/shared/krate_presentation_helper.dir`, `plugins/shared/tests/shared_tests.dir`, `plugins/profundum/profundum_core.dir`, `plugins/profundum/tests/profundum_tests.dir`, `plugins/seraphis/seraphis_core.dir`, `plugins/seraphis/tests/seraphis_tests.dir`, and under `apps/krate-demo/`
  `fixture-plugin/krate_demo_fixture_core.dir`, `fixture-plugin/tests/krate_demo_fixture_tests.dir` and `host/tests/krate_demo_host_tests.dir`. The two `_core` libraries belong to it, because the plugins' schemas are compiled there (`plugins/profundum/CMakeLists.txt:85-87`). The log must name every changed `.cpp` file.
- **Real host, agent** (step 5, after the build above, in `apps/krate-demo`). It opens no editor:
  ```bash
  KRATE_DEMO_HOST_EXE=F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe \
  KRATE_DEMO_FIXTURE_VST3=F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3 \
  npm run test:host -- tests/host-real/metadata-fixture.test.ts
  ```
  `measure-fixture.test.ts` opens a real editor window. It needs `KRATE_DEMO_PRESENTATION_EDITOR=1` as well, like `presentation-fixture.test.ts:24-27`, and no agent sets that variable. Lane M23 runs it.
- `run-gate.js` runs only what the change reaches. One heavy job at a time. No timing case is reached, so there is no CPU lane.
- clang-tidy as SC-036 says, one target after the other.

### 8.5 Order of work

Every step starts with its failing test. The main loop commits; no agent commits, pushes or triggers CI.

**First half**

0. Section 0.1 into `spec.md`; `EV/records/start.md` with the phase base, whether P22's code is there, and what the trees' switches are. The amendments of FR-068 and FR-069: `specs/Krate-demo-roadmap.md:2083`, :1631; `specs/krate-demo-phase10/spec.md` FR-055;
   `specs/krate-demo-phase15/spec.md:315` (FR-023), :337 (FR-029), :439 (FR-066); `specs/krate-demo-phase22/spec.md:439` (FR-058), :440 (FR-059). Each gets one sentence that names this phase; no row is rewritten. Section 0.2 into P22's spec and tasks, unless `layout.ts` exists. `EV/amended-rows.test.mjs`.
1. The phase-base fixtures of section 7.1, the host messages included, and the tests of SC-001 (first part), SC-010 and the message comparison of SC-007, green on the unchanged code.
2. `presentation_highlight_styles`, the views, the view state, the editor, the provider; `shared_tests`.
3. The probe with all styles, the fixture plugin, the host's test double, the two plugins' schemas and listings, the look, measuring, several, partial-redraw and clean-end cases, the hidden reference case.
4. The build and clang-tidy part of SC-036 for these files.
5. Types first: `src/validator/semantic-shots.ts` with `NeededArea`, `SegmentArea` and `isLayoutAction` only, its unit test (each layout action, panel and popup `open` and `close`), and `EXPANSION_ACTIONS` exported; `src/assembly/areas.ts` with the type `ElementAreas` only, and `element-areas.schema.json`.
   Then `area.ts`; `measure.ts`, `TakeContent.measuring`, `segment.ts`, the seam `EngineDeps.neededAreas`, the three execution schemas; `element-areas` in the kinds and in `FORGOTTEN_KINDS`. `CompiledSegment.neededAreas` is declared here, and `compile.ts` fills it in step 9. Until then the unit tests and lane M23 give their lists through the seam.
   The agent builds the host, the fixture and their tests (section 8.4) and runs `metadata-fixture.test.ts` with the real host. It also writes `tests/host-real/measure-fixture.test.ts`: `measureElements` against the real host and the fixture plugin, without a recorder, for the operations and their times. That case
   opens a window, so lane M23 runs it first.
6. `lane-common.mjs`, `lane-b23.mjs`, `lane-s23.mjs`, `lane-m23.mjs` with their tests, `lanes.md`.

**First stop:** B23 first, S23, M23. A failed M23 ends the phase here.

**Second half**

7. The choice of S23 becomes `demo_focus`; the looks that nobody chose go, with their cases and, without look A, the shade view and its row in the class list. `AUTHORING.md` and `FORMAT.md` describe the styles that are left.
8. **One commit:** demo-file schema, `demoSchemaVersions()` and its users, the rest of `semantic-shots.ts` (`activeShots`, `neededAreas`, `areasOfShot`, `checkShots`), rules, limits, tables, report text, `FORMAT.md` with its runnable examples, both `walkthrough-emphasis.json`, the parts of `AUTHORING.md` about shots and
   "new files have version 2", catalog schema and `formatVersion`, `no-coordinates.test.ts`. All examples and trials still validate in the same commit.
   The metadata fixtures of Profundum and Seraphis under `tests/fixtures/demo-files/` that hold a presentation schema get the revision and the styles. **Not the styles of B23 first as they are:** its snapshots still name all four looks. The task takes those snapshots and replaces `highlightStyles`, in the schema and in the capabilities, by the final list of
   step 7: `demo_focus`, the kept looks, `measure_dark`, `measure_light`. `EV/highlight-styles.test.mjs` compares each changed fixture with the table in `presentation_highlight_styles.cpp`, and lane B23 final compares the plugins' own answers with the fixtures.
9. `compile.ts` with needed areas; the part `shots`, conditional inputs; the rule of `--resume`; the rest of `areas.ts` with `export`, `preview` and `status`.
10. `shots.ts`, `segoe-widths.ts`, the assembly schema, `build.ts`.
11. `graph.ts`, `text.ts`: zoom, callout, comparison. `test:assembly`.
12. `strip.ts`, `ffmpeg.ts` with an input, the strip in the graph. `test:assembly`.
13. `template.ts`, `branding/`, cards. `test:assembly`.
14. `GUIDE.md`, the presentation contract and the implementer's guide; the C++ part of SC-036 for the final files.
15. The lane scripts R23, P23, A23 and `trial.mjs` with their tests; `compliance.md`.

Steps 10 and 12's `strip.ts` touch no common file and can run side by side. **Second stop:** A23, B23 final, R23, P23, T23, CI.

---

## 9. Plugin-side changes

| Plugin | Files |
|---|---|
| Shared helper | `HELPER/presentation_highlight_styles.{h,cpp}` (new), `presentation_overlays.*`, `presentation_view_state.*`, `presentation_editor.*`, `presentation_provider.*`, `presentation_operations.*`, `presentation_element_table.cpp`, `plugins/shared/CMakeLists.txt`; tests |
| Profundum | `src/controller/presentation_schema.cpp` (one number); `tests/unit/presentation/*`, `tests/data/presentation-schema.r2.txt`, `tests/CMakeLists.txt`; one line in `CLAUDE.md` about the hidden case |
| Seraphis | the same without the hidden case |
| Other plugins | none. A plugin that gets the API later has the looks from the helper |

- **`editor.uidesc`:** no change, so no XSLT. Highlights are views of the frame.
- **The default look of a published editor cannot change:** the helper is not built without the option. So there is no lane for `tools/gen-screenshots.js`.
- **State, parameters, `process()`:** no change. Everything is in controller and editor code of ON builds. `lint-presentation-api-guard.js` holds the option to those folders.
- **`CHANGELOG.md`:** no entry, because no published build changes.

---

## 10. Lanes that need the user or the main loop

No agent runs any of them. `EV/lanes.md` gives each one its entry in the form of Phase 17. All scripts print one line per check and end with `<lane>: PASS n/n checks` or `<lane>: FAIL <first check>`. Exit codes: 0 passed, 1 a check failed or an answer is open, 2 usage or a
precondition, and then nothing was written. Before anything heavy each asks `busyMachine()`. Records hold no folder of the user.

**`EV/lane-common.mjs`** takes `busyMachine`, `requireTool`, `sha256File`, `writeJson`, `headCommit`, `listing`, `compareListings`, `checkInstallsOff`, `bundleOf`, `loadApp`, `checkList`, `readVersioned`, `redactor` from Phase 16's file by name. It has its own record folder, scratch folder `F:/tmp/krate-demo-phase23`, `phaseBase()`
and child runner, because those of Phases 16 and 17 are bound to their own folders. A project is seeded from `specs/krate-demo-phase16/evidence/projects/profundum/run-configuration.json`, whose update seed keeps the editor from asking the network.

| Lane | First | Script | Checks and record |
|---|---|---|---|
| **B23 first** | The user closes every host that has Profundum or Seraphis loaded | `node EV/lane-b23.mjs first` | Switches OFF before and after; capped build (`-m:2 /nr:false`) of `krate_demo_host`, `KrateDemoFixture`, `Profundum`, `Seraphis` in the ON tree; warnings 0; listing of the system folders unchanged; `metadata` for both plugins, whose snapshots declare the measuring styles and revision 2. `<records>/lane-b23-first/` |
| **S23** | Desktop unlocked, notifications off, mouse and keyboard alone. Then the user watches | `node EV/lane-s23.mjs record`, then `choose --look <name> [--keep <name>...]` | One generated `demo.json` of version 1 in the lane's scratch project, with five segments: one for each look, whose `highlight` names the style, and one with `demo_focus`, today's frame. In each a ramp sweeps Weight on the Main page while it is highlighted. The file goes through `krate-demo validate` and `krate-demo run` like any other; the lane sends nothing to the host itself. The four looks are declared in the snapshot of B23 first, so the file is valid. The clip and a still of each segment. `choose` refuses an unknown look. `<records>/lane-s23/result.json`, `still-<look>.png` (the plugin's window only) |
| **M23** | Nothing more, same session | `node EV/lane-m23.mjs` | First `measure-fixture.test.ts` with the fixture plugin and its window (section 8.4); a red one ends the lane. Then writes the reference rectangles by `Profundum_ReferenceRects` through `test-profile.mjs`; picks at least five elements by rule: one at the editor's edge, one under 40 units, one section, two more, all with whole-unit edges, and four layout actions before the last. Records a validated version 1 file with these layout actions at 100 % and 150 %, by `createExecutionEngine({ neededAreas })`: the seam of section 3.6 gives the elements, with no shot (`shotIndexes: []`); `compile`, `validate` and the schedule are the production ones. Compares as SC-037 says, places and times. `<records>/lane-m23/result.json` |
| **A23** | Nothing | `node EV/lane-a23-asan.mjs` | Pattern of `lane-a17-asan.mjs`: `build-asan` with `ENABLE_ASAN`, both installs OFF, capped; `run-gate.js --share 4` with, for both plugins, `[presentation][lifecycle]`, `[presentation][conformance]` and `[highlight-look]`, and for the fixture `[krate-demo][lifecycle]`, `KrateDemoFixture_PresentationConformance`, `KrateDemoFixture_ConformanceNegatives_Behaviour` (it holds the two new negatives of SC-019) and `KrateDemoFixture_MeasureStyles`. `REQUIRED_CASES` has by name, for each plugin: the cases that lane A17 requires, `_PresentationConformance` among them, and `_HighlightLook`, `_HighlightMeasureStyles`, `_PresentationSchemaRevision`, `_HighlightLookSeveral`, `_HighlightLookPartialRedraw`, `_HighlightLookCleanEnd`. The new ones all carry `[highlight-look]`; `_PresentationSchemaRevision` exists with `[presentation]` only, so the filter has it by name. A required case that the filter does not select fails the lane. 0 reports. `<records>/lane-a23/` |
| **B23 final** | As B23 first | `node EV/lane-b23.mjs final` | The ON bundles again. OFF tree `F:/tmp/krate-demo-phase23/off-tree` with `KRATE_PRESENTATION_API=OFF` and both installs OFF: both bundles and three test programs, 0 warnings; SC-023's gate, with both allocation cases in the log; `check-presentation-absent.js` 0 and 1; the two fingerprint pairs; pluginval at strictness 5 by path behind the test profile; `metadata`, whose `highlightStyles` and `schemaRevision` equal those of the committed fixtures for both plugins; `export-pack`. The tree is deleted at the end in every case. `<records>/lane-b23/` |
| **R23** | As S23, and one AI-generated voice file for each narration entry in a folder outside the repository | `node EV/lane-r23.mjs run --voices <folder>`, then `judge` | Records the Profundum example at 100 % and 150 %, imports the voices, exports both. Checks of SC-030 and the two time bars. `judge` asks the six questions of SC-030, a fixed list in the script, and writes the answers: Is the control that is being changed easy to find (this one is also SC-029's)? Does each zoom show what the voice talks about? Do the labels point to the right control? Is the text easy to read? Does nothing important lie under a label? Do the cards look right? `<records>/lane-r23/` |
| **P23** | The machine is left alone | `node EV/lane-p23-speed.mjs` | Pattern of `lane-t15-speed.mjs`: a generated project of at least 60 s, a zoom over half of it and one of each other kind; export ≤ 100 %, preview ≤ 25 % of its length. `<records>/lane-p23/result.json` |
| **T23** | A new chat of an LLM of the user's choice with only the pack, `manual.html` and the printed request | `node EV/trial.mjs start`, `round <record> <reply file>`, `--check <record>` | SC-033, at most five paste-backs. `specs/krate-demo/trials/<date>-profundum-phase23-<n>/` |
| **CI** | The user opens the roadmap's one pull request | `demo-ci.yml` | A line in `<records>/ci.md` |

**R23's search in the video (SC-030).** The script cuts the element out of the recorded frame at the reference rectangle, enlarges it by the factor of FR-034, and compares it with the video's frame at every offset up to 20 px and every size up to 3 % away. First in steps of 4 px at a quarter of the resolution, then around the
best places in single pixels, on luma, by normalised correlation. The found place at a correlation of at least 0.95 gives the four edges. The counter-check moves the views in a copy of the assembly by 10 recorded pixels, renders it, and must be refused. The formula of FR-034 is written again in the
script, so a mistake in `shots.ts` cannot confirm itself.

**Restarts** are those of the spec (:660). `lane-r23` and `lane-m23` refuse to start when the hashes of host and plugin differ from B23's record.

---

## 11. Risks and mitigations

| Risk | Mitigation |
|---|---|
| The measuring does not work with a real plugin on a real desktop: something lies over the window, the screen is later than expected, the desktop's scaling smooths an edge | Lane M23 before anything depends on it. The sixth of eight frames has 5 frames of delay before it and 2 after it. A picture that does not fit is refused, never guessed. If M23 shows a longer delay, the number of held frames is one constant and the 500 ms bar has about 150 ms to spare |
| A filled rectangle has a smoothed edge at 125 % or 150 % | The fill's edge comes from an aliased clip (section 3.2). SC-020 checks it off screen at every step of the probe, M23 on a real screen |
| Speed of the preview: P15 left 4 % of the length | Crop at rest (section 1.1). `perspective` runs for 400 ms at each end of a shot. P23 judges it. If it fails, the preview's movements can use a wider step than each frame without touching the export |
| Zoom and rest do not join | Movement ends at the view in effect (R4); SC-024 and SC-025 read every frame of both movements |
| The strip's piped frames block FFmpeg or Node | Back-pressure, one strip after the other, the present stall limit of 60 s, a stop between two frames. `assembly-ffmpeg.test.ts` gets a child that reads slowly, one that ends early and one that never reads. The one that ends early is a **real child process** (`process.execPath` with a short script that reads 3 frames and exits with 0, then with 3), because a fake stream would only repeat an assumed error code: on Windows it is `EOF`, not `EPIPE`. It must resolve with the child's exit code, without an unhandled error, and without writing on |
| A partial redraw darkens twice under look A | Every clip of the shade is an intersection (section 3.2); `<Plugin>_HighlightLookPartialRedraw` draws a part a second time onto the same bitmap |
| The engine's seam for M23 is used to replay something else | It gives element IDs only, each one checked, after the content; `requireIssuedFor` is untouched (PD19) |
| Long shots with a strip on a small machine | The frames are made one at a time; memory is one frame and the decoded sound that P15 already holds |
| The new resume rule keeps a segment that should be recorded | It keeps a segment only by the same inputs that `status` calls current, and SC-009 has a case for each reason to record |
| An edited file of an existing project makes everything stale once | A manifest without shots keeps its bytes (SC-010), and conditional inputs are compared only when used |
| Look A darkens the whole editor and could redraw it at every tick | The redraw is asked for during 300 ms only. SC-022 counts the redraws after the movement |
| Two editor windows on one controller | One is served, as today; the views live in `PresentationEditor` of that window and go with it. The present two-editor cases run again |
| Phase 22 or 25 is built in between | Step 0 checks; code is found by name; the geometry has the canvas as input |
| The font's widths differ on another Windows | The table is data in the repository, so the box is always the same. Text is centred in the box with 16 design pixels to spare on each side, and SC-024 measures it |
| Two stops with the user in one phase | Both are in the spec. The first half can be committed and is complete without the second |

---

## 12. Plan decisions

- **PD1.** The names of the styles live in one table of the helper. Schema, capabilities, checks, drawing and the reported state read it, so no list can differ.
- **PD2.** Look A's darkness is a view of its own, one per frame. If each highlight darkened its surroundings, two of them would darken twice and hide each other (FR-005).
- **PD3.** The time of a movement is read when it is drawn. The tick only asks for a redraw.
- **PD4.** Measuring styles are ordinary styles of the contract. No operation, message or capability is added.
- **PD5.** The frames of the measuring are read from the finished file, not from a live capture. It is the file that is cut later, and the decoder is the one of the slate check. It costs one more pass over the file.
- **PD6.** `element-areas` is not one of the "three replay kinds": `REPLAY_KINDS` stays three wherever "all replay artifacts are current" is asked, because the absence of areas is normal. It is promoted and rolled back with them, and it is forgotten with them when its segment is removed; for that `run.ts` has a list of its own.
- **PD7.** A shot whose area is missing disappears as a whole from the preview. A comparison with one of two areas would show something else than asked for.
- **PD8.** `crop` at rest, `perspective` only in movement (C4).
- **PD9.** A piece is not split; its parts are cut after the choice of the frames. Splitting it would round the source's place anew at each cut.
- **PD10.** The application draws the strips and FFmpeg only encodes them. Scale, window and end are then exact and testable without FFmpeg. The frames are `yuva420p`: the luma is then taken as it is, and alpha hides the rows that have no room yet.
- **PD11.** The strip is there for the whole shot and shows the rows that have room below the picture (R6). The other way, to have no strip during the size changes, would leave a shot of 1000 ms with 200 ms of strip. The minimum lengths of FR-017 therefore stay.
- **PD12.** Callouts have at most 32 characters in a line. 60 characters in two lines always fit: `breakLines` breaks at words first, and fills lines when that needs three.
- **PD13.** The line widths of callouts come from a table in the source, not from a measurement at run time. Otherwise two machines could write different assemblies (FR-056).
- **PD14.** The movement curve is `3u² - 2u³` on all four numbers of the view. An edge then moves in one direction only.
- **PD15.** A shot from the start of the first segment begins with the first picture frame after the opening card, the lead-in included. FR-014's "start of the segment" for the picture is where the segment's picture starts.
- **PD16.** Warnings come from a second pure function of the compositor. `build` keeps its result, and a warning is no part of the assembly.
- **PD17.** The template's hashes are part of the effective settings. The present comparison then finds every change, and the project's schema needs no input for a file outside the project.
- **PD18.** `run --resume` asks the same function as `status` and `export` whether an area is missing, so the three can never disagree.
- **PD19.** The engine learns of needed areas through `CompiledSegment`, and asks for them through one narrow seam, `EngineDeps.neededAreas`. Lane M23 gives its own list there, without a shot in the file. It cannot wrap `compile`: the engine refuses every schedule that `compile` did not issue for this very validation result, and that guard must not get a way round it.
  The seam can name what is measured after the content, never what is replayed.
- **PD20.** The new optional members of the assembly, the project and the log change no existing contract's version, because each schema is closed and an older build refuses them clearly. Only the demo file steps up (DS5).

---

## Review notes

- The spec's proposals (sizes, colours, times) stand unchanged here; they are constants or data.
- C1 to C15 correct the spec or make it exact. R1 to R8 are the sentences for it. None lowers a bar. R6 and R8 change what shows during the 400 ms in which the picture changes size.
- The one part that no test in the gate can prove is the measuring on a real screen. That is why the phase stops after its first half.
- No question is open. The user's own decisions in this phase are the look in S23, the answers in R23 and the trial in T23. R6 and R8 are for the user to see in the review of this plan.
- **Review of 2026-12-27.** No issue was rejected. Three were solved in another way than suggested, or go further:
  - *R6:* the strip is drawn during the size changes too. So FR-044 holds as far as there is room, and the minimum of 1000 ms does not have to rise.
  - *Logo:* the suggested `scale=…:out_color_matrix=bt709` alone still gave BT.601 colours over the untagged colour source of a card (luma 91 in place of 79). Both inputs of the overlay carry the BT.709 tags.
  - *Real host in step 5:* the measuring needs an open editor, and an agent opens no real window. The agent runs `metadata-fixture.test.ts`; the measuring with the fixture is the first check of lane M23.
