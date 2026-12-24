# Implementation Plan: Krate Demo Phase 9, the Capture Controller

**Spec:** `specs/krate-demo-phase9/spec.md` (DS1 to DS11, FR-001 to FR-066, SC-001 to SC-023, Clarifications of
2026-12-18).
**Branch:** `feat/krate-demo`. HEAD at writing: `3523c84b1`; the working tree holds only the untracked
`specs/krate-demo-phase9/`. The build stage records its phase base (the parent of Phase 9's first code commit) in
`specs/krate-demo-phase9/evidence/records/start.md` and `evidence/lanes.md`.
**Status:** plan, not implemented. Windows only (user ruling 2026-12-15). No product plugin changes. The demo host, its
tests and the fixture install nothing, so agents build and run them; lanes B9, C9, T9 and CI are never an agent step
(section 10). Four decisions are the user's (section 13); the plan is written to each recommendation.
**Date:** 2026-12-18.

Read for this plan: the spec in full; roadmap Phase 9 (`specs/Krate-demo-roadmap.md:1241-1280`), Decisions (:46-99),
Cross-Cutting Constraints (:2123-2183); `specs/krate-demo/probes/results.md` P1-15 (:456-504) and P1-17 (:566-592);
the Phase 5 plan's build-integration and lane sections (`specs/krate-demo-phase5/plan.md:23-49`, :1409-1530) for the
form; and every repo, SDK and Windows SDK file cited below, each opened this session. Outside facts were checked this
session against the pages and measurements named in section 5.

---

## 1. Build order

Each group writes its failing tests first. Lanes are those of `.claude/workflows/krate-demo-phase.js`: NATIVE (capped
build `-m:2 /nr:false` in `build/krate-demo-probes`, `run-gate.js --share 4`, `lint-odr` + tidy), ORCH (typecheck,
lint, vitest, `npm run test:contracts`, the `node --test` files, `check:no-ai`, `check:plugin-names`) and TOOLING
(`node --check`, self-tests, `yaml valid`, the scope lints).

| Group | Files | Lanes | Proves |
|---|---|---|---|
| G1 protocol contracts | `contracts/host-protocol/{schedule-upload,host-capabilities,host-ready,slate-drawn}.schema.json`, `host-protocol.lock.json`, `host-protocol-contract.test.mjs`, `fixtures/{valid,invalid}/{schedule-upload,slate-drawn,host-capabilities,host-ready}/*` | ORCH | SC-007 protocol half, FR-061 |
| G2 capture contract | `contracts/capture/{capture-record.schema.json,capture-record-contract.test.mjs,fixtures/**}`, `package.json` (`test:contracts`), `tools/hooks/guard-ci-gates.js` NODE_SUITES, `.github/workflows/demo-ci.yml` contract step | ORCH, TOOLING | SC-007 record half, SC-022 `$ref` clause, FR-060 |
| G3 host slate, audio side | `host/src/{schedule.h,schedule.cpp,capacity_ledger.h,capacity_ledger.cpp,process_loop.h,process_loop.cpp,host_log.h,slate_pattern.h}`, `host/tests/{slate_test.cpp,alloc_test.cpp,host_test_access.cpp,host_test_support.h,CMakeLists.txt,data/slate-pattern-golden.json}`, `host/tests/host-source-rules.test.mjs` | NATIVE, ORCH (`node --test`) | SC-008, FR-030, FR-031 audio half, FR-065 |
| G4 host slate, UI side | `host/src/{slate_overlay.h,slate_overlay.cpp,editor_window.h,editor_window.cpp,host_methods.cpp,host_app.cpp}`, `host/CMakeLists.txt` (sources, libraries, version), `host/tests/slate_window_test.cpp` (hidden) | NATIVE (build; hidden cases compile only) | FR-031 UI half, FR-032, FR-033; SC-009 by lane C9 |
| G5 adapter | `src/host/{protocol.ts,types.ts,adapter.ts,index.ts}`, `tests/helpers/fake-host-core.ts`, `tests/unit/host-slate.test.ts` | ORCH | FR-034, SC-007 adapter half |
| G6 capture core (pure) | `src/capture/{types.ts,errors.ts,configuration.ts,progress.ts,region.ts,slate.ts,wav.ts,verify.ts,record.ts}`, `tests/unit/capture-{slate,latency,audio,verify,ui,record}.test.ts` (`capture-verify.test.ts` holds the pure `verify*` cases only, on hand-built `TakeFacts`), `tests/helpers/{capture-frames.ts,capture-wav.ts}` | ORCH | SC-001 verification math, SC-002, SC-003, SC-004, SC-019 |
| G7 capture processes | `src/capture/{seams.ts,ffmpeg-recorder.ts,win32-query.ts,controller.ts,index.ts}`, `tests/helpers/{fake-recorder.ts,fake-capture-tools.ts}`, `tests/unit/capture-{controller,preflight,failure,region,notifications,paths,takes}.test.ts` (`capture-takes.test.ts` holds SC-001's 19 controller-level cases), `tests/unit/{source-scan,interfaces}.test.ts` | ORCH | SC-001 controller half, SC-005, SC-006, SC-018, SC-020, SC-022, SC-023 |
| G8 opt-in FFmpeg and Windows-query cases | `vitest.capture.config.ts`, `tests/capture-real/{capture-ffmpeg.test.ts,capture-win32.test.ts,recorder-driver.ts,capture-desktop.test.ts,capture-lane-env.ts,av-check.ts}`, `package.json` (`test:capture`), `tsconfig.json` (`include`) | ORCH, then the agent's opt-in run of `capture-ffmpeg.test.ts` and `capture-win32.test.ts` (no recording, no desktop capture) | SC-010, SC-021; the production Windows queries before lane C9 (R3) |
| G9 input-injection check | `apps/krate-demo/probes/checks/no-input-injection.mjs` | TOOLING | SC-013, FR-063 |
| G10 lanes | `specs/krate-demo-phase9/evidence/{lanes.md,lane-common.mjs,lane-b9-build.mjs,lane-c9-capture.mjs,lane-c9-takes.json,lane-t9-cpu.mjs,check-no-kind-change.mjs}` | TOOLING (`node --check`; `check-no-kind-change.mjs` is run, section 8) | the lane scripts; SC-009, SC-011, SC-012, SC-015, SC-016 by the lanes; SC-022's `git diff` clause |
| G11 closing | none (logs under `F:/tmp/gate/krate-demo-phase9/closing/`) | `lint-odr`, tidy on the changed files, the opt-in `test:capture -- tests/capture-real/capture-ffmpeg.test.ts tests/capture-real/capture-win32.test.ts`, `node apps/krate-demo/probes/checks/no-input-injection.mjs` on the tree, `node specs/krate-demo-phase9/evidence/check-no-kind-change.mjs` | SC-013, SC-014, SC-010, SC-021, SC-022 `git diff` clause |

G1, G2, G6 and G9 are independent. G3 needs G1 (the wire form). G4 needs G3. G5 needs G1. G7 needs G5 and G6. G8
needs G7. G10 any time; G11 last.

---

## 2. Plan decisions (PD)

### PD1. The slate is drawn by a DirectComposition visual on the editor's top-level window (FR-031)

The spec leaves the drawing method to this stage (spec Review notes, :885-886). Two methods were weighed:

- **A host child window over the plugin's view.** VSTGUI's own frame is a child window
  (`WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS`) and, when VSTGUI's DirectComposition factory exists,
  `WS_EX_NOREDIRECTIONBITMAP` with its content in a DirectComposition visual bound to that child
  (`extern/vst3sdk/vstgui4/vstgui/lib/platform/win32/win32frame.cpp:138-157`), created through
  `CreateTargetForHwnd (window, false, ...)` (`win32directcomposition.cpp:450`). How DWM orders a GDI sibling against
  a sibling whose content is a DirectComposition visual is not documented on the pages read. **Rejected:** the slate
  could be hidden under the plugin's own content, which only a desktop lane could find.
- **A DirectComposition target bound to the editor's top-level window with `topmost = TRUE`.** Documented layering:
  "Conceptually, each window consists of four layers: 1. The contents drawn directly to the window handle ... 2. An
  optional DirectComposition visual tree. 3. The contents of all child windows, if any. 4. Another optional
  DirectComposition visual tree (this is the topmost layer)"; `topmost` TRUE means "the visual tree should be displayed
  on top of the children of the window"; the window may be top-level or child and "must belong to the calling process";
  "At most, only two composition targets can be created for each window ... one topmost and one not topmost"
  (`IDCompositionDevice::CreateTargetForHwnd`,
  https://learn.microsoft.com/en-us/windows/win32/api/dcomp/nf-dcomp-idcompositiondevice-createtargetforhwnd, updated
  2024-02-22, read 2026-12-18; Windows 8+). The editor's top-level window is the host's (`editor_window.cpp`
  `Window::make`, the editorhost `window.cpp`); the plugin's view is its child. **Chosen.** It takes no focus and no
  input (a visual is not a window), changes no plugin state, reads no screen position, and is above whatever the
  plugin draws by any means. Decision D-1 (section 13).

The overlay owns one D3D11 device (`D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, ..., D3D11_CREATE_DEVICE_BGRA_SUPPORT, ...)`,
falling back to `D3D_DRIVER_TYPE_WARP` on failure), one `IDCompositionDevice` from its `IDXGIDevice`
(`DCompositionCreateDevice`), one topmost target, one visual and one `IDCompositionSurface` per prepared slate
(`CreateSurface(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, ...)`). The pattern is written through
`IDCompositionSurface::BeginDraw(nullptr, __uuidof(ID3D11Texture2D), ..., &offset)`, one
`ID3D11DeviceContext::UpdateSubresource` of the CPU-built BGRA image at `offset`, then `EndDraw` (BeginDraw: "the
retrieved offset is not necessarily the same as the top-left corner ... the application still needs to transform its
rendering primitives"; "the first time ... the update rectangle must cover the entire surface"; "The update takes
effect only after the application calls EndDraw and then calls ... Commit",
https://learn.microsoft.com/en-us/windows/win32/api/dcomp/nf-dcomp-idcompositionsurface-begindraw, read 2026-12-18).
Show = `visual->SetContent(surface)`, `target->SetRoot(visual)`, `Commit()`, `WaitForCommitCompletion()` ("Waits for
the composition engine to finish processing the previous call to the IDCompositionDevice::Commit method",
https://learn.microsoft.com/en-us/windows/win32/api/dcomp/nf-dcomp-idcompositiondevice-waitforcommitcompletion), then
`DwmFlush()` (spec FR-032's citation), then `steadyNowNs()`. Remove = `SetRoot(nullptr)` ("If visual is NULL, the
visual tree is empty", https://learn.microsoft.com/en-us/windows/win32/api/dcomp/nf-dcomp-idcompositiontarget-setroot),
`Commit`, `WaitForCommitCompletion`, `DwmFlush`, stamp. The visual sits at offset (0, 0) of the target. Whether that
origin is the client area's corner is not stated on the pages read (risk R1): the pre-roll full-frame rule of FR-035
and SC-009 both fail if it is not, and the fix is a visual offset by the non-client inset, which is a size
(`AdjustWindowRectExForDpi`, as `editor_window.cpp`'s `windowSizeFor` already computes), never a screen position.

### PD2. The slate pattern, format 1 (FR-030, FR-031, FR-035)

- Grid: 16 columns × 10 rows over the whole client area. Column c spans x ∈ [⌊c·W/16⌋, ⌊(c+1)·W/16⌋), row r spans
  y ∈ [⌊r·H/10⌋, ⌊(r+1)·H/10⌋), so the cells tile W × H exactly. Smallest region 128 × 80 (8 × 8 px cells, FR-031);
  at the five zoom steps of a 960 × 600 editor (`plugins/shared/src/ui/editor_zoom.h:28`, steps 1.0 to 2.0) the cells
  are 60 × 60 to 120 × 120. The fixture plugin's editor is fixed at 600 × 400
  (`apps/krate-demo/fixture-plugin/resources/editor.uidesc:23`, `size`, `minSize` and `maxSize` all "600, 400"), which
  gives cells of 37 or 38 × 40 px, above FR-031's 8 × 8; SC-003 decodes at that size too (section 7.2).
- Colours: black (B, G, R = 0, alpha 255) and white (255, 255, 255, 255) only. Measured on the dev box 2026-12-18 with
  FFmpeg 9.1 and the FR-011 encoder arguments (`-c:v libx264 -preset ultrafast -crf 0 -pix_fmt yuv444p`): black
  decodes to Y 16, white to Y 235, mid-grey #808080 to Y 126 (`color=black|white|gray`, `format=bgra`, decoded with
  `-f rawvideo -pix_fmt yuv444p`). For R = G = B every BT.601 or BT.709 matrix gives the same Y (the luma coefficients
  sum to 1), and ffprobe reports `color_space=unknown` for such a file (measured), so the pattern is independent of the
  matrix question SC-003 raises (section 14, A-2).
- Ring (the 48 cells of row 0, row 9, column 0, column 15): white when (r + c) is odd, black when even.
- Data (the 14 × 8 = 112 interior cells, row-major): 56 bits, each bit two consecutive cells (Manchester: 1 =
  white then black, 0 = black then white). Bits, most significant first: the 32-bit token; CRC-16/CCITT-FALSE
  (polynomial 0x1021, initial 0xFFFF, no reflection, no final XOR) over the token's four bytes big-endian; the format
  marker byte 0xA5.
- Decision rule (the finder, PD7): a cell's colour is its mean Y over the inner half of the cell (the middle 50 % in
  each axis), white when the mean is ≥ 126 (the measured mid-grey code value; the midpoint of 16 and 235 is 125.5).
  The error check is all of: the 48 ring cells match, every Manchester pair differs, the marker byte is 0xA5, the CRC
  matches. A frame that passes is "a slate"; its token equal to the take's token is "this take's slate" (FR-035).
- One source of truth for both languages: `apps/krate-demo/host/tests/data/slate-pattern-golden.json` holds, for five
  tokens (0, 1, 0xFFFFFFFF, 0x12345678, 0xA5A5A5A5), the 160 cell colours row-major. The C++ encoder (`slate_pattern.h`)
  and the TypeScript encoder (`src/capture/slate.ts`) each have a case reading it (section 7).

### PD3. `slate.drawn` and the slate capability (FR-032, FR-033)

- Capability member: `slate: { "version": 1 }` in `host.capabilities` and `host.ready`'s `capabilities`; `version` 1
  names PD2's format. It is **optional** in both schemas, so a host built before Phase 9 still passes the adapter's
  schema check and the controller sees the member missing and fails the take with `slate_unsupported` (FR-041) instead
  of the adapter killing the host as a protocol violation (`src/host/client.ts:348`, the schema-failure path).
- `KRATE_DEMO_HOST_VERSION` goes from `0.1.0` to `0.2.0` (`apps/krate-demo/host/CMakeLists.txt:37`).
- `slate.drawn` params: `{ slateId, run, scheduledSample, drawnSample, removedSample, paced, ok, reason }`.
  `drawnSample` / `removedSample` are `sampleCount` or `null`; `ok: true` ⇒ both non-null and `reason` null;
  `ok: false` ⇒ `drawnSample` null and `reason` ∈ `editor_closed`, `editor_unavailable`, `not_reached`,
  `signal_overflow`, `compositor_failed` (an `ok: false` after a draw cannot happen: a slate that was drawn and then
  lost its editor reports `ok: true` with the removal stamped at the close). `paced` is the run's pacing; in an
  unpaced run `drawnSample` is the end sample of the last block the audio thread published at the stamp
  (`publishLastBlock`, `process_loop.cpp:1635-1644`), since unpaced blocks have no wall-clock schedule; the
  controller never accepts an unpaced take (FR-006), so it never reads that form.
- Stamp in a realtime run: `drawnSample = startSample + ⌊d / 10⁹⌋ · sr + round((d mod 10⁹) · sr / 10⁹)` with
  `d = tStamp − t0` in ns, the inverse of `offsetNs` (`process_loop.cpp:89-92`) in integers (no overflow below 2⁶³ for
  any run under 13 h at 192 kHz). `t0` is the paced origin `runAudio` takes (`process_loop.cpp:1659`), published by
  the audio thread before its first block (PD5).
- The upload refusals of FR-030 use names the protocol already has (no new error name, so `common.schema.json`'s error
  table and `errors.h:20-42` do not change): no open editor → `editor_unavailable` (-32018) at
  `/params/entries/<i>/kind`; two slates whose holds overlap (within the upload, or against a slate committed for the
  run or the start queue) → `InvalidParams` (-32602) at `/params/entries/<i>/sample`, message "slate hold overlaps
  slate <id>"; `holdMs` outside 100..5000 → `value_out_of_range` at `/params/entries/<i>/holdMs`; a non-integer or
  out-of-range `slateId` / `token` → `InvalidParams` at its path; a `slateId` already used in the run (earlier in the
  same upload, or committed for the run or the start queue) → `InvalidParams` at `/params/entries/<i>/slateId`, message
  "slateId <id> already used in this run" (FR-030 "`slateId` is unique within the run"; the controller matches
  `slate.drawn` by `slateId`, so a duplicate would make the notifications ambiguous).

### PD4. One CaptureController instance, one take at a time; failures are records, refusals are errors

- `start` and `finish` resolve with data; every take-ending failure of FR-053's closed list becomes a **record**
  (outcome `failed`, written to `recordPath`): `start` rejects with `CaptureTakeFailed` carrying that record, and
  `finish` resolves with it. A failure detected while recording moves the take to `failed` at once (recorder stopped,
  panic, loop stopped) and is returned by the next `finish` or `abort`.
- Caller mistakes are **refusals**, thrown as `CaptureRefusal` before any state changes and before any file is
  written: `take_in_progress` (FR-002), `no_take`, `invalid_configuration` (a named region mode, margin or `outputIdx`,
  odd or below 128 × 80 `videoSize`, a value out of range; FR-020), `invalid_path` (a path that is not an absolute
  local file path, or the record and log paths equal), `outside_content` (FR-004, FR-050), `window_title_ambiguous`
  (more than one top-level window carries the title, FR-023). They are not FR-053 categories and never reach a record.
- An editor that is not open at `start`, or no window found by the title, is the category `window_closed` (FR-047's
  category; the evidence names which). This and the other producers FR-053's table does not list (a `slate.drawn`
  failure, a `setContentScale` refusal, a window hidden at `finish`, a `notificationState` of `unknown`, a repeated
  `ScheduleInPast`) are listed in amendment A-10 (section 14), each with its gate case.

### PD5. Audio-to-UI slate signal (FR-031)

The audio thread's `applyEntry` (`process_loop.cpp:485-583`) gains `case ScheduleEntry::Kind::Slate`: it pushes a
`SlateSignal { run, slateId, scheduledSample, appliedSample, block }` into `RunResources::slates`
(`SpscRing<SlateSignal>`, capacity 16, allocated in `allocate()` on the UI thread at start like `live`,
`process_loop.cpp:224-260`; `SpscRing::tryPush` is the producer-only, non-allocating push, `spsc_ring.h:18-37`), writes
the same signal into a fixed `std::array<SlateSignal, 16>` slate log (store, then count with release; read by tests
only; reset with the run's resources in `allocate()`). The log is bounded, not a ring: the audio thread writes it only
while its count is below 16 and never wraps; a 17th or later signal of the run still goes to the ring, is not written
to the log, and increments `slateLogOverflow` (a relaxed atomic counter beside it, read by tests). FR-030 limits only
overlapping holds, so a run can carry more than 16 slates (`holdMs` down to 100, PD3); the bound keeps the audio thread
inside the array whatever the count. It then writes one audio log record `kAudioLogApplySlate = 8` (`a` scheduled, `b` applied, `id` slateId; a new row in
`host_log.h:43-49`), and counts the entry applied like a note (`appliedCount`, not held for `process()`). A full ring
counts the entry dropped, and the UI reports `signal_overflow` at run end. The writer thread's `serviceOnWriter`
(`process_loop.cpp:1064-1088`) already posts one `drainOnUi(false)` when the mirror or the schedule has news; the
schedule's `progress` counter already moves for an applied slate entry, so the post happens without a new trigger.
`drainOnUi` (`process_loop.cpp:916-966`) pops the ring and hands each signal to the bound `SlateTarget` (PD6). The audio
thread never waits, locks or allocates for a slate; the host source rules (`host-source-rules.test.mjs:21-27`) keep
covering `process_loop.cpp` and `schedule.cpp`.

### PD6. The slate lifecycle on the UI thread

`EditorWindow` implements a new interface `SlateTarget` (declared in `process_loop.h`; UI thread only except
`acceptsSlates()`):

```cpp
struct SlateSignal { std::uint32_t run; std::uint32_t slateId; std::int64_t scheduledSample;
                     std::int64_t appliedSample; std::int64_t block; };
struct SlateRequest { std::uint32_t slateId; std::uint32_t token; std::uint32_t holdMs; std::int64_t scheduledSample; };
struct RunClock { std::uint32_t run; std::int64_t startSample; std::int64_t t0Ns; std::uint32_t sampleRate; bool paced;
                  std::int64_t lastBlockEndSample; };
class SlateTarget {
public:
    virtual ~SlateTarget() = default;
    [[nodiscard]] virtual bool acceptsSlates() const noexcept = 0;            // any thread: an atomic, true while open
    virtual void prepareSlate(const SlateRequest& request) = 0;               // UI: render the surface ahead
    virtual void slateReached(const SlateSignal& signal, const RunClock& clock) = 0; // UI: show, stamp, arm the hold
    virtual void runEnded(std::uint32_t run) = 0;                             // UI: report every slate never reached
};
```

- **Upload (IPC thread):** `ProcessLoop::scheduleUpload` passes `slateTarget_->acceptsSlates()` and the configured
  sample rate in `UploadContext`; after a successful commit it posts `prepareSlate` for each slate entry to the UI
  thread (`owner.dispatcher_.post`, as `serviceOnWriter` posts its drains).
- **Prepare (UI):** create the device, the target and the visual on first use after the editor opened; render the
  pattern for the client size into a surface keyed by `slateId`.
- **Reached (UI):** re-render if the client size changed since prepare; show (PD1); stamp `drawnSample` (PD3); arm
  `SetTimer(hwnd_, kSlateHoldTimerId, holdMs, nullptr)` on the editor window, whose existing subclass procedure
  (`EditorWindow::subclassProc`) handles that `WM_TIMER` id (a timer message, never an input message); on the timer:
  remove, stamp `removedSample` with the same `RunClock`, `KillTimer`, then `server_.notify("slate.drawn", ...)` with
  `ok: true` (one notification per slate, after its removal, as FR-032 and FR-003's wait need both samples).
- **Editor closes** (`closeWindow`, every path): a showing slate is removed and reported `ok: true` with the close as its
  removal; every prepared slate not yet reached is reported `ok: false, reason: "editor_closed"`; the overlay releases
  its target, visual, surfaces and devices before the window is destroyed.
- **Run ends** (`finishStopOnUi` after its final drain, `process_loop.cpp:972-983`): `runEnded(run)` reports every
  prepared slate of that run not reached as `ok: false, reason: "not_reached"`.
- **No editor bound or open** (headless): `slateReached` with no open editor reports `ok: false,
  reason: "editor_unavailable"`; this is the path SC-008's injected batch takes.
- A failure of any DirectComposition or D3D11 call reports `ok: false, reason: "compositor_failed"` with the HRESULT
  in the host log line `slate` (`log_.line("slate", {...})`).

### PD7. The slate finder (FR-035, SC-003)

Input: one luma frame (the decoded Y plane, `Uint8Array` W × H, PD9) and the take's token.

1. **Full-frame decode.** Read the 160 cells on the full-frame grid (PD2). If the error check passes, compute each
   cell's purity over the whole cell (share of its pixels on the decided side of 126). All 160 purities ≥ 0.98 ⇒
   `{ found: true, token, position: (0, 0), size: (W, H) }`.
2. **Locate.** Otherwise, or when step 1 decoded with a purity below 0.98, binarize the frame at 126 and fit the
   slate's grid lines: the column profile P(x) = number of rows where pixel (x, y) differs from (x − 1, y), the row
   profile Q(y) likewise. Fit (x0, w) maximizing Σ_{c=1..15} P(x0 + ⌊c·w/16⌋), first with w = W (x0 ∈ (−W, W)), then,
   when the best same-size score is below half of the full-frame grid's score on a reference rendering, over
   w ∈ [⌈W/2⌉, 2W]; (y0, h) the same with Q. Decode on the fitted grid using only cells with at least 50 % of their area
   inside the frame; the error check needs every data cell and at least 40 of the 48 ring cells inside.
   Result `{ found, token, position: (x0, y0), size: (w, h) }`.
3. **Classify** (per FR-035): pre-roll found with position ≠ (0, 0) ⇒ `window_moved`; size ≠ (W, H) ⇒
   `window_resized`; post-roll position or size ≠ the pre-roll slate's ⇒ the same two. Another token, or no decode
   ⇒ "not this take's slate". Positions stay in memory and in the take log only (DS9).

Cost: step 1 reads 160 cells (cheap, every frame of pass 1); step 2 runs only on frames whose step 1 failed with at
least 32 ring cells matching (a displaced slate) **or** decoded with any cell purity below 0.98 (a slate shifted by
less than half a cell still decodes in step 1: at 60-px cells a 10-px shift leaves the inner-half samples [15, 45) of
each cell inside the shifted cell [10, 70), at a purity near 50/60, so step 2 must run to classify it `window_moved`,
SC-003). Content frames fail step 1's error check with few ring cells matching and never reach step 2.

### PD8. Two decode passes over the recording (FR-037, FR-041, FR-048)

Pass 1 (every frame, streaming, nothing kept but per-frame summaries): full-frame slate decode and purity (PD7 step
1, step 2 when flagged), the uniform flag (every Y within ±2 of the frame mean, FR-041 (c)), and the consecutive
difference count (pixels with |ΔY| > 2 against the previous frame, FR-048). From the summaries: both slates, the
offsets, F, the noise threshold. Pass 2 (only when `visibleChanges` is non-empty): for each visible change at video
time t, keep the last frame before t as a reference and count the differing pixels of every frame in
[t, t + `uiResponseMs`]. Nothing holds more than two luma frames at a time (1 920 × 1 200 = 2.3 MB each).

### PD9. Frames, timestamps and file facts (FR-037, FR-044)

- **Frames:** `ffmpeg -v error -i <video> -fps_mode passthrough -vf extractplanes=y -f rawvideo -pix_fmt gray pipe:1`,
  read in W × H byte chunks. Measured 2026-12-18 on FFmpeg 9.1: `extractplanes=y` hands the Y plane through
  unchanged (a white `yuv444p` frame reads 235, not range-expanded); 3 frames of 16 × 16 gave 768 bytes.
- **Timestamps:** `ffprobe -v error -select_streams v:0 -show_entries frame=best_effort_timestamp_time -of json
  <video>`. Measured: the field exists on FFmpeg 9.1 for a Matroska file, and Matroska stores milliseconds (frame 1 of
  a 60/1 stream reads `0.017000`), so video time has 1 ms resolution; FR-036's one-frame bar (16.7 ms at 60 fps) is
  unaffected. The ffprobe documentation page (https://ffmpeg.org/ffprobe.html, read 2026-12-18) does not name the field,
  so SC-010's opt-in case pins it on the installed FFmpeg (section 11, R4).
- **Stream facts:** `ffprobe -v error -select_streams v -count_frames -show_entries
  stream=codec_name,pix_fmt,width,height,avg_frame_rate,nb_read_frames -show_entries format=duration -of json
  <video>`. Measured: `codec_name` `h264`, `pix_fmt` `yuv444p`, `avg_frame_rate` `60/1`, `nb_read_frames` a string
  (`"12"`), `color_range` `tv`. The pipe's frame count, ffprobe's timestamp count and `nb_read_frames` must agree
  (FR-037, FR-044). The specifier is `v` (every video stream), not `v:0`, so `streams` lists them all and FR-044's
  "one video stream" is the length of that list (https://ffmpeg.org/ffprobe.html#Stream-specifiers-1, read 2026-12-19: "'v' matches all video streams");
  the other facts are the first stream's. (Compliance remediation, 2026-12-19: the `v:0` command could not see a
  second video stream.)

### PD10. The DXGI output of the primary monitor (FR-026)

`ddagrab` creates its D3D11 device with `av_hwdevice_ctx_create(..., AV_HWDEVICE_TYPE_D3D11VA, NULL, NULL, 0)` when
the graph gives none, takes the adapter of that device (`IDXGIDevice_GetParent(..., &IID_IDXGIAdapter, ...)`) and calls
`IDXGIAdapter_EnumOutputs(dxgi_adapter, dda->output_idx, ...)` (FFmpeg `libavfilter/vsrc_ddagrab.c` at tag n8.0,
https://raw.githubusercontent.com/FFmpeg/FFmpeg/n8.0/libavfilter/vsrc_ddagrab.c, read 2026-12-18; it also clamps an
oversize `video_size` silently and does not check the offsets, so verification 5's size check is the guard). A NULL
adapter is the default adapter, the first one `IDXGIFactory1::EnumAdapters` returns
(https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-d3d11createdevice). So `win32-query.ts`
enumerates adapter 0's outputs and takes the index whose `DXGI_OUTPUT_DESC.Monitor` equals
`MonitorFromPoint((0, 0), MONITOR_DEFAULTTOPRIMARY)`; no such output ⇒ `window_off_output`. The build stage re-reads
the same file at tag n9.1 and `libavutil/hwcontext_d3d11va.c`'s NULL-device path before T-tasks depend on it (task
note). The C# interop declares the COM interfaces in vtable order from the Windows SDK header
`C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared/dxgi.h`: `IDXGIObject` (SetPrivateData,
SetPrivateDataInterface, GetPrivateData, GetParent; :325-346), `IDXGIFactory` `7b7166ec-21c7-44ae-b21a-c9ae321ae369`
(EnumAdapters, MakeWindowAssociation, GetWindowAssociation, CreateSwapChain, CreateSoftwareAdapter; :2101-2126),
`IDXGIFactory1` `770aae78-f26f-4dba-a829-253c83d1b387` (EnumAdapters1, IsCurrent; :2553-2562), `IDXGIAdapter`
`2411e7e1-12ac-4ccf-bd14-9798e8534dc0` (EnumOutputs, GetDesc, CheckInterfaceSupport; :1325-1338), `IDXGIOutput`
`ae02eedb-c735-4690-8d52-5a8dc20213aa` (GetDesc first; :1503-1507).

### PD11. `child_process` in `src/capture/`

`tests/unit/source-scan.test.ts:169-205` allows `child_process` only under `src/host/` (Phase 5 FR-137), and
`src/host/launcher.ts:1-2` says it is the only module that imports it. The recorder, ffprobe, the frame decoder and the
PowerShell queries need it. The rule becomes: `child_process` is allowed in `src/host/` and in exactly one capture file,
`src/capture/seams.ts` (the production defaults of FR-016); `ffmpeg-recorder.ts`, `win32-query.ts` and the controller
reach processes only through the seams. `worker_threads` stays forbidden everywhere. The test gains the case "allowed
in capture/seams.ts, refused in capture/controller.ts". Decision D-2 (section 13), because it changes a Phase 5 rule.

### PD12. Host death and session outcome

The `HostAdapter` has no "ended" event; every call on an ended session rejects with `host_crashed`, `host_hung`,
`host_aborted` or `host_protocol_violation` (`src/host/adapter.ts:101-122`), and `abort()` on an ended session only
returns the stored outcome (`adapter.ts:383-390`: it acts only while `#endError` is undefined and the client is
alive). The controller therefore polls `host.stats()` every `hostPollMs` (default 500 ms) while a take is live; a
rejection with one of those four names ⇒ `host_failed`, and the controller then awaits `host.abort('capture: host
ended')`, which returns the `HostOutcome` (`recordPath`, `record.outcome`) without touching the dead process. The poll
also feeds `status()`. `editor.closed` (`onEvent`) ⇒ `window_closed` at once.

---

## 3. Module-by-module design

### 3.1 `src/capture/index.ts` (changed, FR-001)

```ts
/**
 * Capture controller: record plugin video and audio (roadmap component table, `Krate-demo-roadmap.md:261`). Built in
 * Phase 9: one take per demo segment, FFmpeg ddagrab of the editor's client rectangle, the host WAV, two sync slates,
 * the six verifications of plan §13.3, a versioned capture record.
 */
export interface CaptureController {
  readonly component: 'capture';
  preflight(env: NodeJS.ProcessEnv): Promise<PreflightResult>;
  start(take: TakeRequest): Promise<TakeStarted>;          // rejects CaptureTakeFailed (record) or CaptureRefusal
  finish(content: TakeContent): Promise<CaptureRecord>;    // resolves completed or failed; CaptureRefusal on misuse
  abort(reason: string): Promise<CaptureRecord>;           // any take state; `aborted` unless already failed; no take ⇒ CaptureRefusal `no_take` (A-10)
  status(): CaptureStatus;
  onEvent(listener: (event: CaptureEvent) => void): () => void;
}
export { createCaptureController } from './controller.ts';
export { CaptureRefusal, CaptureTakeFailed } from './errors.ts';
export { readCaptureRecord } from './record.ts';
export type { CaptureConfigurationInput, CaptureEvent, CaptureRecord, CaptureStatus, FailureCategory, PreflightResult,
  TakeContent, TakeRequest, TakeStarted } from './types.ts';
export type { CaptureSeams, FrameSource, MediaProbe, RecorderLauncher, RecorderProcessLike, ToolRunner } from './seams.ts';
```

`tests/unit/interfaces.test.ts` changes with it: `capture` leaves `MARKER_ONLY` (:43-45), joins the list of built
components whose doc comment no longer says "defines its operations" (:71), and the type pins (:92-93, :101) become
`keyof CaptureController` = `'component' | 'preflight' | 'start' | 'finish' | 'abort' | 'status' | 'onEvent'`.

### 3.2 `src/capture/types.ts` and `errors.ts`

```ts
export type FailureCategory =
  | 'recorder_unavailable' | 'notifications_not_suppressed' | 'host_not_realtime' | 'size_mismatch'
  | 'window_off_output' | 'settle_too_short' | 'slate_unsupported' | 'window_not_visible' | 'recorder_start_timeout'
  | 'recorder_exited' | 'recorder_stalled' | 'recorder_killed' | 'frames_dropped' | 'slate_not_found' | 'slate_late'
  | 'content_uniform' | 'audio_invalid' | 'audio_clipped' | 'output_unreadable' | 'duration_implausible'
  | 'latency_drift' | 'window_closed' | 'window_resized' | 'window_moved' | 'ui_not_updating' | 'host_failed' | 'aborted';
export type CheckName = 'preflight' | 'start' | 'recording' | 'started' | 'source' | 'audio' | 'completed' | 'readable'
  | 'duration' | 'latency' | 'not_clipped' | 'window_kept' | 'ui_updates';          // FR-053's run order
export type TakeState = 'idle' | 'starting' | 'recording' | 'finishing' | 'completed' | 'failed';
export type NotificationState = 'QUNS_NOT_PRESENT' | 'QUNS_BUSY' | 'QUNS_RUNNING_D3D_FULL_SCREEN'
  | 'QUNS_PRESENTATION_MODE' | 'QUNS_ACCEPTS_NOTIFICATIONS' | 'QUNS_QUIET_TIME' | 'QUNS_APP' | 'unknown';

export interface CaptureConfigurationInput {           // FR-020; every member but videoSize has a default
  readonly videoSize: { readonly width: number; readonly height: number };
  readonly frameRate?: number; readonly contentScale?: number;
  readonly slateLeadMs?: number; readonly holdMs?: number; readonly settleMs?: number; readonly minSettlePairs?: number;
  readonly slateMarginMs?: number; readonly uiResponseMs?: number;
  readonly startTimeoutMs?: number; readonly quitGraceMs?: number; readonly stallMs?: number; readonly hostPollMs?: number;
  readonly audioFloorDbfs?: number; readonly notificationPolicy?: 'warn';
}
export interface TakeRequest {
  readonly takeId: string;                       // ^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$; names the take in the record
  readonly host: HostAdapter;                    // an open session with its editor open
  readonly editorTitle: string;                  // the title given to editor.open (FR-023)
  readonly process: ProcessConfiguration;        // applied by configure(); pacing must be 'realtime' (FR-006)
  readonly env: NodeJS.ProcessEnv;               // FR-010: never process.env implicitly
  readonly paths: { readonly video: string; readonly wav: string; readonly record: string; readonly log: string };
  readonly configuration: CaptureConfigurationInput;
}
export interface TakeStarted {
  readonly takeId: string; readonly contentStartSample: number; readonly sampleRate: number; readonly blockSize: number;
}
export interface TakeContent {
  readonly contentEndSample: number;
  readonly markers: readonly { readonly path: string; readonly marker: string; readonly sample: number }[];
  readonly audibleIntervals: readonly { readonly startSample: number; readonly endSample: number }[];
  readonly visibleChanges: readonly { readonly sample: number; readonly label?: string }[];
}
export interface CaptureStatus {
  readonly state: TakeState; readonly frames: number; readonly dropFrames: number; readonly dupFrames: number;
  readonly errors: readonly { readonly category: FailureCategory; readonly message: string }[];
}
export type CaptureEvent =
  | { readonly type: 'state'; readonly state: TakeState; readonly atMs: number }
  | { readonly type: 'progress'; readonly frames: number; readonly dropFrames: number; readonly dupFrames: number }
  | { readonly type: 'failure'; readonly category: FailureCategory; readonly message: string };
export type PreflightResult =
  | { readonly ok: true; readonly ffmpeg: string; readonly ffprobe: string; readonly ffmpegVersion: string;
      readonly ffprobeVersion: string; readonly notificationState: NotificationState;
      readonly warnings: readonly { readonly name: 'notifications_not_suppressed'; readonly message: string }[] }
  | { readonly ok: false; readonly category: 'recorder_unavailable' | 'notifications_not_suppressed'; readonly message: string };
// CaptureRecord: the TypeScript form of the schema of section 4.1, written out member by member.
```

`errors.ts`: `class CaptureRefusal extends Error { readonly name_: 'take_in_progress' | 'no_take' |
'invalid_configuration' | 'invalid_path' | 'outside_content' | 'window_title_ambiguous'; readonly data?: unknown }`
(the `name_` pattern of `src/host/errors.ts`) and `class CaptureTakeFailed extends Error { readonly record:
CaptureRecord }`.

### 3.3 `src/capture/configuration.ts` (FR-020, FR-021)

`resolveConfiguration(input: unknown): ResolvedConfiguration` (throws `CaptureRefusal('invalid_configuration')`).
Defaults: `frameRate` 60 (integer 24..60), `contentScale` 1 (0.5..4), `slateLeadMs` 500, `holdMs` 500 (100..5000,
the host's range), `settleMs` 500, `minSettlePairs` 15, `slateMarginMs` 1000, `uiResponseMs` 500, `startTimeoutMs`
10 000, `quitGraceMs` 15 000, `stallMs` 3 000, `hostPollMs` 500, `audioFloorDbfs` −60, `notificationPolicy` `warn`.
Fixed bars (not configurable, recorded in the record's `bars`): dropped ratio 0.001, duration tolerance 0.005, latency
residual one frame period, RMS window 50 ms, uniform tolerance ±2, change tolerance > 2 code values, purity 0.98.
FR-020 lists "the bars of FR-041, FR-044 and FR-045" among the configuration; this plan fixes them instead, so no
caller can relax a verification bar, and records the change as amendment A-9 (section 14). They are still part of the
configuration the record carries (`bars`), which keeps FR-020's "the record carries the configuration it ran with".
Refused by name: any member outside the list (so `regionMode`, `margin`, `outputIdx` are named in the message);
`videoSize` not two even integers ≥ (128, 80). `settleTooShort(c)`: `⌊settleMs × frameRate ÷ 1000⌋ < minSettlePairs + 2`
(500 ms at 60 fps holds 30 frames and passes; 250 ms holds 15 and fails, SC-019).

### 3.4 `src/capture/seams.ts` (FR-016; the one capture file that imports `node:child_process`, PD11)

```ts
export interface RecorderProcessLike {
  readonly pid: number | undefined; readonly stdin: Writable; readonly stdout: Readable; readonly stderr: Readable;
  kill(): boolean;
  once(event: 'exit', l: (code: number | null, signal: NodeJS.Signals | null) => void): this;
}
export type RecorderLauncher = (exe: string, args: readonly string[], env: NodeJS.ProcessEnv) => RecorderProcessLike;
export interface ToolResult { readonly status: number | null; readonly stdout: string; readonly stderr: string;
  readonly error?: string }
export type ToolRunner = (exe: string, args: readonly string[],
  options: { readonly env: NodeJS.ProcessEnv; readonly timeoutMs: number }) => Promise<ToolResult>;
export interface MediaProbe {
  streamFacts(video: string): Promise<StreamFacts>;            // PD9 stream facts
  frameTimesMs(video: string): Promise<readonly number[]>;     // PD9 timestamps
}
export interface FrameSource {
  frames(video: string, size: { readonly width: number; readonly height: number }): AsyncIterable<Uint8Array>;
}
export interface CaptureSeams {
  readonly launchRecorder: RecorderLauncher; readonly runTool: ToolRunner;
  readonly mediaProbe: (ffprobeExe: string) => MediaProbe; readonly frameSource: (ffmpegExe: string) => FrameSource;
  readonly clock: Clock;                         // src/host/clock.ts:4-10; systemClock by default
  readonly token: () => number;                  // crypto.randomInt(0, 2 ** 32)
}
export const productionSeams: CaptureSeams;
```

Production defaults: `launchRecorder` = `spawn(exe, args, recorderSpawnOptions(env))` with the exported
`recorderSpawnOptions(env) = { stdio: ['pipe', 'pipe', 'pipe'], windowsHide: true, env }`, never `detached` and never
`shell` (FR-011, FR-015; a gate case pins the object's exact keys, section 7.2), with the `'error'`-without-`'exit'` guard of
`src/host/launcher.ts:28-45`; `runTool` = `execFile(exe, args, { env, timeout, windowsHide: true, encoding: 'utf8',
maxBuffer: 64 MiB })`; `mediaProbe` runs PD9's two ffprobe commands through `runTool`; `frameSource` spawns PD9's
decode and yields chunks of exactly W × H bytes (a trailing partial chunk is an error). `token` uses `crypto.randomInt`
(Node v24: `max - min` must be less than 2⁴⁸,
https://nodejs.org/docs/latest-v24.x/api/crypto.html#cryptorandomintmin-max-callback).

### 3.5 `src/capture/ffmpeg-recorder.ts` (FR-010 to FR-015)

```ts
export const DDAGRAB_OPTIONS = ['output_idx', 'draw_mouse', 'framerate', 'video_size', 'offset_x', 'offset_y'] as const;
export function locateTools(env: NodeJS.ProcessEnv, exists: (p: string) => boolean):
  { ffmpeg: string; ffprobe: string } | { missing: string };          // KRATE_DEMO_FFMPEG, then PATH with PATHEXT
export async function checkRecorder(run: ToolRunner, ffmpeg: string, ffprobe: string, env: NodeJS.ProcessEnv):
  Promise<{ ok: true; ffmpegVersion: string; ffprobeVersion: string } | { ok: false; message: string }>;
export interface RecorderRegion { readonly outputIdx: number; readonly offsetX: number; readonly offsetY: number;
  readonly width: number; readonly height: number }
export function encoderArgs(videoPath: string): string[];          // FR-011's encoder half, shared with SC-010
export function recorderArgs(region: RecorderRegion, frameRate: number, videoPath: string): string[];
export function recordedArgs(region: RecorderRegion, frameRate: number, videoPath: string): RecordedArg[]; // no offsets
export class FfmpegRecording {                                     // one spawned recorder, owned by the controller
  constructor(launch: RecorderLauncher, clock: Clock, exe: string, args: readonly string[], env: NodeJS.ProcessEnv,
    limits: { startTimeoutMs: number; quitGraceMs: number; stallMs: number; maxDropRatio: number },
    onFailure: (category: 'recorder_start_timeout' | 'recorder_exited' | 'recorder_stalled' | 'frames_dropped', message: string) => void);
  readonly firstFrame: Promise<{ startDelayMs: number; atMs: number }>;   // FR-012
  quit(): Promise<{ exitCode: number | null; killed: boolean; progressEnded: boolean; quitAtMs: number; exitAtMs: number }>; // FR-013
  kill(): void;                                                    // FR-015 (1)
  status(): { frames: number; dropFrames: number; dupFrames: number; reports: number };
  readonly reports: readonly ProgressReport[]; readonly stderrTail: string;  // last 64 KiB (ffmpeg-probe.mjs:44)
}
```

- `locateTools` follows `apps/krate-demo/probes/capture/ffmpeg-probe.mjs:48-83` (PATH split by `path.delimiter`,
  `PATHEXT` on Windows, `KRATE_DEMO_FFMPEG` first), reading only the `env` argument; the miss message names
  `KRATE_DEMO_FFMPEG`, `PATH` and the missing executable.
- `checkRecorder` runs `ffmpeg -hide_banner -h filter=ddagrab` (exit 0, `Filter ddagrab` printed, each of
  `DDAGRAB_OPTIONS` present as an option line; `dup_frames` is not required, FR-011) and `-version` of both tools (first
  line kept).
- `encoderArgs(videoPath)` = `['-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '0', '-pix_fmt', 'yuv444p', '-an',
  '-progress', 'pipe:1', '-y', <absolute video path>]`. `recorderArgs` = `['-hide_banner', '-f', 'lavfi', '-i',
  'ddagrab=output_idx=<n>:framerate=<fr>:draw_mouse=0:video_size=<w>x<h>:offset_x=<x>:offset_y=<y>', '-vf',
  'hwdownload,format=bgra', ...encoderArgs(videoPath)]` (DS7; the probe's form `ffmpeg-probe.mjs:91-109` plus
  `-pix_fmt yuv444p` and `-an`). The source half (`ddagrab`, `hwdownload`) cannot run on a rawvideo pipe, so SC-010
  feeds its slate frames to `encoderArgs` itself (section 7.3, amendment A-8): both the recorder and SC-010 call the one
  function, and a gate case pins `recorderArgs`' exact array (section 7.2), so a dropped `-pix_fmt yuv444p`, `-an`,
  `draw_mouse=0` or `-progress pipe:1` fails a gate case. `recordedArgs` is the record's form: `{ source: 'ddagrab', output_idx, framerate,
  draw_mouse, video_size: { width, height } }` plus `{ arg }` items for the literal arguments (DS9, FR-051).
- Progress: `progress.ts` is the TypeScript rewrite of `probes/capture/ffmpeg-progress.mjs:11-58` (numeric keys
  `frame`, `fps`, `dup_frames`, `drop_frames`, `out_time_us`; `speed`; a report ends at `progress=`).
- Detection while recording (FR-014): process exit before `quit()` ⇒ `recorder_exited`; no report for `stallMs` after
  the first ⇒ `recorder_stalled`; `drop_frames ÷ (frame + drop_frames)` > 0.001 with `frame + drop_frames` ≥ 1000
  (a ratio over fewer slots is not yet meaningful; the final check of FR-044 has no floor) ⇒ `frames_dropped`.
  Each kills the child (FR-015 (1)).
- Stop: write `q` to stdin, await `progress=end` and exit 0 within `quitGraceMs`; past it `kill()` and
  `recorder_killed`.
- FR-015 (2): one `process.on('exit')` listener per live recording kills the child; removed on its exit.

### 3.6 `src/capture/win32-query.ts` (FR-023, FR-025, FR-026, FR-063)

```ts
export interface WindowMeasurement {
  readonly found: boolean; readonly matches: number;                         // top-level windows with exactly this title
  readonly client?: { readonly x: number; readonly y: number; readonly w: number; readonly h: number };
  readonly primary?: { readonly left: number; readonly top: number; readonly right: number; readonly bottom: number };
  readonly onPrimary?: boolean; readonly dxgiPrimaryOutput?: number | null; readonly dpi?: number;
}
export function measureWindow(run: ToolRunner, env: NodeJS.ProcessEnv, title: string): Promise<WindowMeasurement>;
export function primaryOutputIndex(run: ToolRunner, env: NodeJS.ProcessEnv): Promise<number | null>;  // PD10 alone
export function notificationState(run: ToolRunner, env: NodeJS.ProcessEnv): Promise<NotificationState>;
export function measurementForLog(m: WindowMeasurement): Record<string, unknown>;  // no x / y / monitor edges (DS9)
```

One embedded Windows PowerShell 5.1 script per query, passed `-NoProfile -NonInteractive -ExecutionPolicy Bypass
-EncodedCommand` with the title in an environment variable (the route of `probes/capture/window-rect.mjs:13-49,
72-83`), on a thread set to `DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2` so every rectangle is in physical pixels.
`Add-Type` declares: user32 `EnumWindows` + `GetWindowTextW` (the exact-title count), `FindWindowW`, `GetClientRect`,
`ClientToScreen`, `MonitorFromWindow`, `MonitorFromPoint` (`MONITOR_DEFAULTTOPRIMARY` = 1), `GetMonitorInfoW`,
`GetDpiForWindow`, `SetThreadDpiAwarenessContext`; dxgi `CreateDXGIFactory1` and the COM interfaces of PD10; shell32
`SHQueryUserNotificationState` (values 1 to 7: `QUNS_NOT_PRESENT` 1, `QUNS_BUSY` 2, `QUNS_RUNNING_D3D_FULL_SCREEN` 3,
`QUNS_PRESENTATION_MODE` 4, `QUNS_ACCEPTS_NOTIFICATIONS` 5, `QUNS_QUIET_TIME` 6, `QUNS_APP` 7,
https://learn.microsoft.com/en-us/windows/win32/api/shellapi/ne-shellapi-query_user_notification_state, read
2026-12-18). Read-only: no call that moves, sizes, shows, focuses or sends anything; this is enforced, not only
promised: `tests/unit/source-scan.test.ts` gains a case that collects every function name declared after a
`DllImport` attribute in `win32-query.ts` (its `EntryPoint` when given, else the `extern` method name) and requires
the set to equal exactly `EnumWindows`, `GetWindowTextW`, `FindWindowW`, `GetClientRect`, `ClientToScreen`,
`MonitorFromWindow`, `MonitorFromPoint`, `GetMonitorInfoW`, `GetDpiForWindow`, `SetThreadDpiAwarenessContext`,
`CreateDXGIFactory1`, `SHQueryUserNotificationState`; any other import (`SetWindowPos`, `MoveWindow`, `ShowWindow`,
`SetForegroundWindow`, `SetFocus`, `SetWindowText`, ...) fails, and a planted copy with one extra import is caught.
`measureWindow` calls `primaryOutputIndex`'s script part for `dxgiPrimaryOutput`; the separate export lets the opt-in
case run the DXGI lookup alone. The embedded C# stays within C# 5 syntax (no `$"..."` interpolation, no `?.`, no
expression-bodied members, no `nameof`): `Add-Type` in Windows PowerShell 5.1 compiles with the .NET Framework
compiler, and an opt-in case compiles every script on the dev box before lane C9 (section 7.3, `capture-win32.test.ts`).
A query that fails or times out (30 s) gives `unknown` (notifications) or `found: false` with the error in the take
log. The take log receives a measurement only through `measurementForLog`: `found`, `matches`, the client size, `dpi`,
`onPrimary` and `dxgiPrimaryOutput`, never the client position or the monitor's edges (DS9 keeps the crop rectangle to
memory and the FFmpeg arguments, section 3.11). This file holds the string `user32.dll` and gets the `node-user32-ffi`
exemption (FR-063, section 3.15).

### 3.7 `src/capture/region.ts` (FR-022, FR-026)

`editorRegion(m: WindowMeasurement): { ok: true; region: RecorderRegion } | { ok: false; category: 'window_closed' |
'window_off_output'; message: string }`: not found ⇒ `window_closed`; `onPrimary` false (client area not wholly inside
the primary monitor's rectangle, the rule of `window-rect.mjs:57-66`) or `dxgiPrimaryOutput` null ⇒ `window_off_output`;
else `offsetX = client.x − primary.left`, `offsetY = client.y − primary.top`, `width = client.w − client.w % 2`,
`height = client.h − client.h % 2`. `sameRectangle(a, b)` compares position and size for FR-023 / FR-047.

### 3.8 `src/capture/slate.ts` (PD2, PD7)

```ts
export const SLATE_FORMAT = 1;
export function slateCells(token: number): Uint8Array;                    // 160 entries, 1 = white, row-major
export function renderSlateBgra(token: number, width: number, height: number): Uint8Array;   // tests and SC-010
export function bgraToLimitedLuma(bgra: Uint8Array): Uint8Array;          // BT.601 limited, rounded (SC-003)
export interface SlateHit { readonly found: boolean; readonly token?: number;
  readonly position?: { readonly x: number; readonly y: number }; readonly size?: { readonly width: number; readonly height: number };
  readonly purityOk?: boolean }
export function findSlate(luma: Uint8Array, width: number, height: number, mode: 'full' | 'locate'): SlateHit;
export function crc16CcittFalse(bytes: Uint8Array): number;
```

### 3.9 `src/capture/wav.ts` (FR-042, FR-046)

`readWav(path)`: RIFF/WAVE, `fmt ` format tag 3, 32-bit float, interleaved, as the host writes it
(`apps/krate-demo/host/src/wav_writer.h:1-3`); anything else is `audio_invalid` with the reason. `analyseWav(wav,
config, contentRange, audibleIntervals)`: frames, rate, channels, all samples finite (`Number.isFinite`), per-channel
peak, whole-file RMS dBFS, the 50 ms window RMS rule of FR-042 (windows tiled from each interval's start, only those
wholly inside; for "at least one window inside the content", windows tiled from the content start). WAV sample n is
transport sample n: the controller always starts the run at sample 0 (`HostAdapter.start(wavPath)` without
`startSample`).

### 3.10 `src/capture/verify.ts` (FR-036, FR-040 to FR-050)

Pure functions over the take's facts (the per-frame summaries of PD8 pass 1, timestamps, stream facts, progress, the
host's slate notifications, the WAV analysis, the window measurements and `window.info` snapshots):

```ts
export function verifyStarted(f: TakeFacts): CheckResult;     // FR-040
export function verifySource(f: TakeFacts): CheckResult;      // FR-041 (a) (b) (c)
export function verifyAudio(f: TakeFacts): CheckResult;       // FR-042
export function verifyCompleted(f: TakeFacts): CheckResult;   // FR-043
export function verifyReadable(f: TakeFacts): CheckResult;    // FR-044, FR-037 counts
export function verifyDuration(f: TakeFacts): CheckResult;    // FR-045
export function verifyLatency(f: TakeFacts): CheckResult;     // FR-036
export function verifyNotClipped(f: TakeFacts): CheckResult;  // FR-046
export function verifyWindowKept(f: TakeFacts): CheckResult;  // FR-047, FR-035 positions
export function verifyUiUpdates(f: TakeFacts, pass2: UiPass): CheckResult;  // FR-048
export function mapMarkers(f: TakeFacts, markers: TakeContent['markers']): RecordMarker[];   // FR-050
export interface CheckResult { readonly name: CheckName; readonly pass: boolean; readonly category: FailureCategory | null;
  readonly measured: Record<string, unknown>; readonly bar: Record<string, unknown>; readonly message: string }
```

Rules, in the record's terms:

- **Offsets (FR-036):** `offsetMs(slate) = tVideo(slate.firstFrame) − drawnSample ÷ sampleRate × 1000`;
  `residual = post − pre`; pass when |residual| ≤ 1000 ÷ frameRate.
- **"In the first frames" (FR-041 (b)):** `tVideo(pre.firstFrame) − tVideo(frame 0) ≤ slateLeadMs + 500 + slateMarginMs`.
- **Consecutive frames (FR-041 (a)):** `holdFrames = ⌊holdMs × frameRate ÷ 1000⌋`; each slate needs ≥ holdFrames − 2.
- **Uniform (FR-041 (c)):** zero frames flagged uniform between `pre.lastFrame` and `post.firstFrame` (exclusive).
- **Readable (FR-044):** one video stream; `codec_name` `h264`; `pix_fmt` `yuv444p`; width × height = `videoSize`;
  `avg_frame_rate` = `<frameRate>/1`; `nb_read_frames` = recorder's final `frame` = pipe count = timestamp count;
  ratio `drop ÷ (frames + drop)` ≤ 0.001 else `frames_dropped`.
- **Duration (FR-045):** `lo = (quitAtMs − firstFrameAtMs) × fr ÷ 1000 × 0.995`, `hi = (exitAtMs − firstFrameAtMs +
  startDelayMs) × fr ÷ 1000 × 1.005`; frames ∈ [lo, hi] (amendment A-13: FFmpeg records until it reads `q`).
- **UI updates (FR-048):** F = the first frame after the pre-roll slate whose full-frame decode no longer finds the
  token; pairs (j − 1, j) with j − 1 ≥ F + 1 and tVideo(j) < tVideo of the content start (content start sample mapped
  by the pre-roll offset); fewer than `minSettlePairs` pairs ⇒ `settle_too_short`; threshold = max diff over them;
  each visible change at video time t needs a frame in [t, t + uiResponseMs] whose diff against the last frame before t
  exceeds the threshold, else `ui_not_updating`.
- **Window kept (FR-047):** fails `window_closed` on an `editor.closed`, on `open` false in the finish `window.info`
  snapshot, or on `visible` false in it (the start side's visibility is the `focus()` answer of start step 6, which a
  hidden window already failed); `window_resized` when the snapshot's width, height or content scale differs from the
  start snapshot (start step 4), or the finish measurement's size differs; `window_moved` when the finish
  measurement's position differs or the post-roll slate's position differs from the pre-roll's (FR-035). Evidence
  `measured { sizeStart, sizeFinish, visibleFinish, movedBetween, slateMoved }` (sizes only, never a position).
- **Markers (FR-050):** `videoMs = sample ÷ sr × 1000 + preOffset`; `frameIndex` = the last frame with tVideo ≤
  videoMs (binary search over the timestamps, so a gap is handled).

### 3.11 `src/capture/record.ts` (FR-051, FR-052, FR-060, FR-066)

`writeCaptureRecord(path, record)`: validates against `contracts/capture/capture-record.schema.json` (Ajv2020 strict,
compiled once per process, resolved from `import.meta.url` as `src/host/schemas.ts:82-111` does), then writes
`JSON.stringify(record, null, 2) + '\n'` through a temporary file in the same directory and a rename. A record that
fails its own schema is a defect: the controller throws, never writes it. `readCaptureRecord(path)`: parses, refuses
`schemaVersion !== 1` by name (`capture_record_version`, before the schema check), then validates. `TakeLog`: an
append-only JSON-lines writer (`fs.appendFileSync` per line; a take writes at most a few hundred lines) with one line per
progress report (`type: 'progress'`), state change (`{ t, type: 'state', from, to }`), host event acted on
(`type: 'host_event'`), tool invocation (`{ exe, args }`, `type: 'tool'`; the recorder's full arguments including the
region offsets go here and only here, DS9), window measurement (`type: 'window'`, through `measurementForLog`: size,
match count, primary-monitor and output facts, never a position or a monitor edge), the slate sub-rectangle of FR-035
(`type: 'slate_position'`, which FR-035 places in the log), and at the end the stderr tail (`type: 'stderr_tail'`). On a
failed region check only (`window_off_output`, or `dxgiPrimaryOutput` null), one `type: 'outputs'` line lists adapter
0's outputs by index, `DeviceName`, size and whether its monitor is the primary (R3's diagnosis), again without a
desktop position. So the log carries exactly the screen positions DS9 and FR-035 allow: the FFmpeg offsets and the
slate's position inside the frame.

### 3.12 `src/capture/controller.ts` (FR-001 to FR-006, FR-024, FR-054, FR-055)

`createCaptureController(seams?: Partial<CaptureSeams>): CaptureController`. The sequence:

**`start(take)`** (state `idle` → `starting`; refusals first: `take_in_progress`, `invalid_configuration`,
`invalid_path`):
1. `preflight(take.env)` (FR-010, FR-025): tools, `ddagrab` options, versions, notification state; a miss is a failed
   record (`recorder_unavailable`, or `notifications_not_suppressed` under `refuse`); under `warn` the warning is kept.
   The notification rule: `QUNS_ACCEPTS_NOTIFICATIONS` **and** `unknown` (a query that failed or timed out, which
   cannot show that notifications are suppressed) both count as "not suppressed": under `warn` each adds the warning
   `notifications_not_suppressed` (for `unknown` the message names the failed query and its error), under `refuse`
   each fails the preflight with `notifications_not_suppressed`. Every other state gives neither. The record's
   `notificationState` holds `unknown` as read, so a failed query is never a silent pass (SC-020; amendment A-10).
2. `settle_too_short` (FR-020) and `host_not_realtime` when `take.process.pacing !== 'realtime'` (FR-006).
3. `host.capabilities()`: `slate?.version === 1`, else `slate_unsupported` (FR-041).
4. `host.presentation.info()` (kept as the start snapshot for FR-047): `open` false ⇒ `window_closed` (A-10).
   `contentScale` ≠ the current one ⇒ `host.presentation.setContentScale(f)` (an `unsupported` answer ⇒
   `size_mismatch` with that evidence: the requested scale cannot give the configured size; A-10).
5. `measureWindow` by `editorTitle` (measurement 1 of 2, FR-023): `matches > 1` ⇒ refusal `window_title_ambiguous`
   (nothing has started); `editorRegion` (`window_closed` / `window_off_output`); region size ≠ `videoSize` ⇒
   `size_mismatch` (DS11).
6. `host.presentation.focus()`: `visible` false ⇒ `window_not_visible` (FR-024).
7. `host.configure(take.process)`; effective `pacing` ≠ `realtime` ⇒ `host_not_realtime` (FR-006).
8. `host.start(paths.wav)` (DS2); state `recording` from here on for failure handling; start the host poll (PD12) and
   subscribe `onEvent` (`editor.closed`, `slate.drawn`).
9. Launch the recorder (`recorderArgs`); await `firstFrame` within `startTimeoutMs` (FR-012).
10. `host.stats()`: `loopSample = lastBlock === null ? 0 : lastBlock.projectTimeSamples + blockSize` (the adapter's own
    rule, `adapter.ts:521-523`); upload `[{ kind: 'slate', slateId: 1, token, holdMs }]` at
    `loopSample + msToSamples(slateLeadMs)` (`msToSamples`, `src/host/transitions.ts:21-24`). The host refuses an
    upload whose sample the loop has already passed with `ScheduleInPast` (-32013, `apps/krate-demo/host/src/errors.h:33`);
    the 500 ms lead makes that a race of the `stats()` round trip only, so one refusal is retried once with a fresh
    `stats()`; a second fails the take with `slate_not_found`, the host error's name and `data.loopSample` in the
    message (A-10).
11. Await `slate.drawn` for slate 1 within `slateLeadMs + holdMs + slateMarginMs + 2000` ms; `ok: false` with reason
    `editor_closed` ⇒ `window_closed`; `ok: false` with any other reason (`editor_unavailable`, `not_reached`,
    `signal_overflow`, `compositor_failed`) or no notification in time ⇒ `slate_not_found`. In each case the failure
    message carries the host's `reason` verbatim (or "no slate.drawn within <n> ms"), and the take log holds the
    notification, so a host drawing failure is told apart from a recording-side miss by its evidence (A-10).
12. Resolve `{ contentStartSample, sampleRate, blockSize }`, `contentStartSample` = `removedSample + msToSamples(settleMs)`
    rounded up to a whole second (a multiple of `sampleRate`; FR-021 amendment A-12, user ruling 2026-12-24).

**`finish(content)`** (`recording` → `finishing`; refusals: `no_take`; `outside_content` for any marker, interval or
visible change outside [contentStart, contentEnd]):
1. `host.stats()` → `loopSample` (start step 10's rule). The post-roll slate's sample is
   `postSample = max(contentEndSample + msToSamples(settleMs), loopSample + msToSamples(slateLeadMs))`. The first term
   is FR-021's placement and is the one used when `finish` is called before the content has played out (the
   on-time case). The second wins when the caller calls `finish` late, after its content and more than
   `settleMs − slateLeadMs` past its end (the natural Phase 10 use: it knows `contentEndSample` and waits for playback);
   without it the upload would be behind the loop and refused `ScheduleInPast`. With the later placement: FR-021 still
   holds, since `settleMs` is the minimum gap that keeps slate and content apart and the gap is only longer (A-11);
   FR-041 (c)'s uniform check runs over the longer interval between the slates, in which the editor is still showing;
   FR-036's residual reads the post-roll slate's own `drawnSample`, so the placement does not enter it; the record's
   `slates.postRoll.scheduledSample` shows where it went. Upload `slateId: 2` at `postSample` (the same one-retry rule
   on `ScheduleInPast` as start step 10) and await its `slate.drawn` (timeout: `postSample − loopSample` in ms plus
   `holdMs + slateMarginMs + 2000` ms; failures map as start step 11).
2. `recording.quit()` (FR-013); then `host.panic()` (FR-055) and `host.stop()` (its `StopSummary.frames` is FR-042's
   expected frame count, `src/host/types.ts:95-106`); `host.presentation.info()` snapshot (FR-047's finish side:
   `open`, `visible`, size); `measureWindow` (measurement 2 of 2, after the recorder stopped so PowerShell's start-up
   does not compete with the capture).
3. Pass 1 and pass 2 (PD8), stream facts and timestamps (PD9), the WAV analysis, the checks in FR-053 order, markers.
4. Hash the video and the WAV (SHA-256 streamed), write the record and close the log; state `completed` or `failed`.

**Detected failure** (any state from `recording`): record the category, `recording.kill()` if alive, `host.panic()`
then `host.stop()` when the host answers (FR-055; a dead host holds no notes), stop the poll, keep every file, state
`failed`; `finish` / `abort` then completes the record (checks that cannot run are listed with `pass: false` and the
message "not run: <cause>").

**`abort(reason)`**: the same path with category `aborted` (unless a failure was already recorded); from `idle` (and
after a take has already returned its record) it is a refusal `no_take` and writes no record: no take exists, so there
is no record path, log path, note or recorder to act on. FR-005 says "from any state" and "returns a record"; this
reading is amendment A-10's FR-005 row.

### 3.13 Host protocol and adapter (FR-030 to FR-034)

- `src/host/protocol.ts`: `NOTIFICATIONS` gains `'slate.drawn'` (:33-37); `WireSlateEntry { sample; kind: 'slate';
  slateId: number; token: number; holdMs: number }`; `schedule.upload`'s `entries` union gains it (:72).
- `src/host/types.ts`: `HostCapabilities` gains `readonly slate?: { readonly version: 1 }` (:170-181); `HostEvent`
  gains `{ method: 'slate.drawn'; params: SlateDrawn }` (:213-252); `ScheduleItem` (:55) becomes
  `TransitionForm | MidiForm | SlateForm` with `SlateForm = { kind: 'slate'; slateId: number; token: number; holdMs: number }`
  placed at the upload's `atSample` (offset 0).
- `src/host/adapter.ts` `#upload` (:463-480) maps slate forms to entries at sample 0 and appends them; schema checks are
  the existing ones (`src/host/schemas.ts`), which compile every schema file of `contracts/host-protocol/` including
  `slate-drawn.schema.json` (:82-111).
- `tests/helpers/fake-host-core.ts` (:54-345): options `slate?: boolean` (default true: capabilities carry
  `slate: { version: 1 }`), `slateDrawDelaySamples?: number` (default 480), `slateOutcome?: (id) => 'ok' |
  'editor_closed' | 'none'`; a sample clock that advances with the injected clock while processing (so `process.stats`
  reports `blocks`, `samples` and `lastBlock` from elapsed time), and for every accepted slate entry a timer that emits
  `slate.drawn` at its removal; `slateReason?: (id) => string` picks the `ok: false` reason (default
  `editor_closed`), and an upload whose sample lies behind the fake loop is refused `ScheduleInPast` (-32013) with
  `data.loopSample`, as the real host does, with `forceScheduleInPast?: number` refusing the next n slate uploads.
  Every upload is recorded with its `entries` and `atSample` for the cases that assert a slate's placement.
  `host.ready`'s `hostVersion` stays `0.0.0`.

### 3.14 Demo host, C++ (FR-030 to FR-033, FR-065)

| File | Change |
|---|---|
| `host/src/schedule.h` | `Kind { Param, NoteOn, NoteOff, Slate }` (:34); `ScheduleEntry` gains `std::uint32_t slateId = 0; std::uint32_t token = 0; std::uint32_t holdMs = 0;`; `UploadContext` (:58-64) gains `bool editorOpen = false; std::uint32_t sampleRate = 48000;`; the header comment's validation order gains the slate rules |
| `host/src/schedule.cpp` | `kind == "slate"` before the unknown-kind branch (:149-168); the PD3 refusals; slate entries skip the dump and event-bus checks; `holdSamples = holdMs × sampleRate ÷ 1000` for the overlap check |
| `host/src/capacity_ledger.{h,cpp}` | `firstOverflow` and `commit` (:52-88) skip `Slate` entries (a slate is neither a point nor an event); new `std::map<std::int64_t, std::int64_t> slates_` (start → end) and `std::set<std::uint32_t> slateIds_` committed and cleared with the rest; `firstSlateOverlap(entries, sampleRate) const` and `firstDuplicateSlateId(entries) const` (within the upload and against `slateIds_`, PD3) |
| `host/src/process_loop.{h,cpp}` | `SlateSignal`, `SlateRequest`, `RunClock`, `SlateTarget` (PD6); `bindSlateTarget(SlateTarget*)` (UI thread, before any run); `RunResources::slates` (PD5), the bounded slate log (`std::array<SlateSignal, 16>`, written only while its count < 16, never wrapped) and its `slateLogOverflow` counter (PD5); `std::atomic<std::int64_t> runT0Ns_` stored (release) by `runAudio` right after `t0` (:1659); `applyEntry` case `Slate`; `drainOnUi` pops the ring; `finishStopOnUi` calls `runEnded`; `scheduleUpload` fills `editorOpen` / `sampleRate` and posts `prepareSlate`; `stats()` unchanged |
| `host/src/host_log.h` | `kAudioLogApplySlate = 8` ("apply_slate") with its row in the header comment |
| `host/src/slate_pattern.h` (new, header-only, std only) | `namespace Krate::DemoHost::SlatePattern`: `kColumns`, `kRows`, `kMinCellPx`, `kFormatMarker`; `crc16(std::uint32_t)`; `cells(std::uint32_t) -> std::array<std::uint8_t, 160>`; `columnSpan(int, int)`, `rowSpan(int, int)`; `renderBgra(token, w, h, std::span<std::uint32_t>)`; `decodeLuma(std::span<const std::uint8_t>, w, h, stride) -> std::optional<std::uint32_t>` (test use) |
| `host/src/slate_overlay.{h,cpp}` (new, UI thread) | `class SlateOverlay { bool prepare(HWND, std::uint32_t slateId, std::uint32_t token, std::int32_t w, std::int32_t h); std::optional<std::int64_t> show(std::uint32_t slateId); std::optional<std::int64_t> hide(); void release() noexcept; HRESULT lastError() const; }` (PD1); `Microsoft::WRL::ComPtr` for every COM pointer |
| `host/src/editor_window.{h,cpp}` | implements `SlateTarget`; owns `SlateOverlay`; `std::atomic<bool> open_` for `acceptsSlates()`; `subclassProc` handles `WM_TIMER` id `kSlateHoldTimerId`; `closeWindow` reports per PD6 and releases the overlay before `finishClose` destroys the window. The header rule "No screen position is read, stored or reported anywhere" (:6-7) stays true |
| `host/src/host_methods.cpp` | `capabilities()` (:246-260) gains `{"slate", {{"version", 1}}}` |
| `host/src/host_app.cpp` | after `editor_` is created (:119-121): `loop_->bindSlateTarget(editor_.get())` |
| `host/CMakeLists.txt` | `src/slate_overlay.cpp` in `krate_demo_host_core` (:28-33); `target_link_libraries(... d3d11 dxgi dcomp dwmapi)` (:36); `KRATE_DEMO_HOST_VERSION="0.2.0"` (:37) |

Threads: `schedule.cpp` and the ledger run on the IPC thread under `scheduleMutex_` as today; `applyEntry` on the audio
thread; `drainOnUi`, `finishStopOnUi`, `EditorWindow`, `SlateOverlay` on the UI thread; `serviceOnWriter` on the
writer thread posts only. Error model: upload refusals as PD3; draw failures as `slate.drawn ok: false` (PD6); nothing
throws across a thread.

### 3.15 `apps/krate-demo/probes/checks/no-input-injection.mjs` (FR-063)

`ROOTS` (:15-23) gains four roots: `{ root: 'apps/krate-demo/src', exts: ['.ts'] }`,
`{ root: 'apps/krate-demo/tests/capture-real', exts: ['.ts'] }` (the opt-in and lane C9 code that drives the host
and FFmpeg on the user's desktop: `capture-desktop.test.ts`, `capture-win32.test.ts`, `recorder-driver.ts`,
`av-check.ts`, `capture-lane-env.ts`), `{ root: 'apps/krate-demo/host/tests', exts: ['.cpp', '.h'] }` (the host test
code, including `slate_window_test.cpp`'s Desktop Duplication and `ClientToScreen` calls; `host-source-rules.test.mjs`
scans `host/src` only, its header :5-6, and is not a `.cpp`, so its planted strings stay outside this root; a search of
`host/tests/*.{cpp,h}` on 2026-12-18 found no hit of the check's patterns) and `{ root:
'specs/krate-demo-phase9/evidence', exts: ['.js', '.mjs', '.json'] }`; `langOf` (:60) classes `.ts` as `js`;
`EXEMPTIONS` (:55-57) gains `{ relPath: 'apps/krate-demo/src/capture/win32-query.ts', pattern: 'node-user32-ffi' }`;
`ROOT_CASES` gains one caught case per new root (a `.ts` case under `apps/krate-demo/src`, a `.ts` case under
`apps/krate-demo/tests/capture-real`, a `.cpp` case under `apps/krate-demo/host/tests`, an `.mjs` case under the Phase 9
evidence root; SC-013) and a caught `SendInput(` case inside `apps/krate-demo/src/capture/win32-query.ts` (the
exemption covers one pattern only). The check must exit 0
on the tree: `src/host/launcher.ts` and every other `src` file hold no hit (the build stage runs it before adding the
roots, and any hit is a finding for the user, never a new exemption).

---

## 4. Contracts

### 4.1 `contracts/capture/capture-record.schema.json` (new, FR-060)

`$schema` draft 2020-12, `$id` `urn:krate-demo:capture-record:v1`, `additionalProperties: false` on every object, no
`format` keyword (the host-protocol rule, `host-protocol-contract.test.mjs:158`). Top level (all required unless
marked):

```json
{
  "schemaVersion": { "const": 1 },
  "takeId": { "type": "string", "pattern": "^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$" },
  "outcome": { "enum": ["completed", "failed"] },
  "category": { "oneOf": [{ "$ref": "#/$defs/category" }, { "type": "null" }] },
  "failures": { "type": "array", "items": { "$ref": "#/$defs/failure" } },
  "warnings": { "type": "array", "items": { "$ref": "#/$defs/warning" } },
  "configuration": { "$ref": "#/$defs/configuration" },
  "bars": { "$ref": "#/$defs/bars" },
  "tools": { "$ref": "#/$defs/tools" },
  "recorder": { "$ref": "#/$defs/recorder" },
  "host": { "$ref": "#/$defs/host" },
  "files": { "$ref": "#/$defs/files" },
  "content": { "oneOf": [{ "$ref": "#/$defs/sampleRange" }, { "type": "null" }] },
  "slates": { "type": "object", "additionalProperties": false, "required": ["preRoll", "postRoll"],
    "properties": { "preRoll": { "$ref": "#/$defs/slateOrNull" }, "postRoll": { "$ref": "#/$defs/slateOrNull" } } },
  "latency": { "oneOf": [{ "$ref": "#/$defs/latency" }, { "type": "null" }] },
  "markers": { "type": "array", "items": { "$ref": "#/$defs/marker" } },
  "checks": { "type": "array", "items": { "$ref": "#/$defs/check" } },
  "audio": { "oneOf": [{ "$ref": "#/$defs/audio" }, { "type": "null" }] },
  "notificationState": { "enum": ["QUNS_NOT_PRESENT", "QUNS_BUSY", "QUNS_RUNNING_D3D_FULL_SCREEN",
    "QUNS_PRESENTATION_MODE", "QUNS_ACCEPTS_NOTIFICATIONS", "QUNS_QUIET_TIME", "QUNS_APP", "unknown"] },
  "outputIdx": { "oneOf": [{ "type": "integer", "minimum": 0 }, { "type": "null" }] }
}
```

`$defs` (each closed): `category` (FR-053's 26 names; 27 until the 2026-12-19 ruling removed `notifications_not_suppressed`), `failure {check, category, message}`, `warning {name:
"notifications_not_suppressed", message}`, `configuration` (section 3.3's members, `videoSize {width, height}`),
`bars {maxDropRatio, durationTolerance, residualMs, rmsWindowMs, uniformTolerance, changeTolerance, purity}`,
`tools {ffmpeg {path, version}, ffprobe {path, version}}`, `recorder {args, startDelayMs, exitCode, killed,
progressEnded, frames, dropFrames, dupFrames, reports}` with `args` items `oneOf` `{arg: string}` (pattern
`^(?!.*offset_[xy])(?!.*ddagrab=).*$`) or `{source: "ddagrab", output_idx, framerate, draw_mouse, video_size {width,
height}}`, `host {pacing, sampleRate, blockSize, channels, hostVersion, slateVersion, sessionRecord (string | null)}`,
`files {video, wav: {path, bytes, sha256} | null each; log: string}`, `sampleRange {startSample, endSample}`,
`slate {slateId, scheduledSample, drawnSample, removedSample, firstFrame, firstFrameMs, lastFrame, lastFrameMs,
consecutiveFrames, offsetMs, size {width, height}, hostReason (string | null: the `slate.drawn` reason of an
`ok: false`, A-10)}`, `latency {preRollOffsetMs, postRollOffsetMs, residualMs}`,
`marker {path, marker, sample, videoMs, frameIndex}`, `check {name, pass, category, message, measured, bar}` where
`measured` and `bar` are closed objects per check name (an `if`/`then` per name; members: started `{startDelayMs}` /
`{startTimeoutMs}`; source `{preConsecutive, postConsecutive, preFirstMs, uniformFrames}` / `{minConsecutive,
firstWithinMs}`; audio `{frames, expectedFrames, sampleRate, channels, finite, quietWindows}` / `{floorDbfs}`;
completed `{exitCode, progressEnded, killed, hostOutcome}` / `{}`; readable `{codec, pixFmt, width, height, frameRate,
frames, dropRatio}` / `{width, height, frameRate, maxDropRatio}`; duration `{frames, lo, hi}` / `{tolerance}`; latency
`{residualMs}` / `{maxMs}`; not_clipped `{peak}` / `{below}`; window_kept `{sizeStart, sizeFinish, visibleFinish,
movedBetween, slateMoved}` / `{}`; ui_updates `{threshold, pairs, seen, missed}` / `{minPairs, responseMs}`; the preflight / start /
recording checks `{}` / `{}`), `audio {peak (number array per channel), rmsDbfs, frames, sampleRate, channels}`. A
`sampleCount` is a non-negative integer (a take is far below 2⁵³). **No member can hold a screen position or offset:**
the contract test walks every property name of every `$defs` entry and refuses `x`, `y`, `left`, `top`, `right`,
`bottom`, `rect`, `position`, `offset_x`, `offset_y`, `offsetX`, `offsetY` (the host-protocol rule of
`host-protocol-contract.test.mjs:48`, extended by the two ddagrab names). `region` is not a member: the size is
`configuration.videoSize` and the output is `outputIdx` (DS9).

Version check where read: `readCaptureRecord` (section 3.11) refuses any `schemaVersion` but 1 by name before the
schema runs; Phase 10 embeds the record in `execution-log.json` by `$ref` to `urn:krate-demo:capture-record:v1` and
must name both paths it passes (FR-066; the handoff line goes into Phase 10's roadmap carrier in section 14, A-5);
Phase 15 reads `latency.preRollOffsetMs`, `slates` and `markers` and checks `schemaVersion` 1.

Fixtures: `fixtures/valid/{completed.json, failed-host.json, failed-before-start.json}`; `fixtures/invalid/{missing-outcome.json,
offset-member.json, args-offset_x.json, schema-version-2.json, extra-member.json, unknown-category.json}`;
`fixtures/stub-parent.schema.json` (a parent whose `capture` member is `{ "$ref": "urn:krate-demo:capture-record:v1" }`,
SC-022). `capture-record-contract.test.mjs` (node:test, Ajv 2020 from `contracts/node_modules`) accepts each valid
fixture, rejects each invalid one at its expected instance path, validates `completed.json` through the stub parent,
and runs the property-name walk.

### 4.2 Host protocol (FR-061; protocol major 1, additive, DS3; host version 0.2.0)

- `schedule-upload.schema.json`: `entries.items.oneOf` gains `{ "$ref": "#/$defs/slateEntry" }`;
  `slateEntry { sample (sampleCount), kind: const "slate", slateId (integer 1..4294967295), token (integer
  0..4294967295), holdMs (integer 100..5000) }`, closed; the `$comment` names the slate (FR-030).
- `slate-drawn.schema.json` (new): `$defs.notification` with PD3's params (closed; `drawnSample` / `removedSample`
  `sampleCount | null`; `reason` enum of PD3 or null; an `if ok then reason null and drawnSample non-null` clause).
- `host-capabilities.schema.json` and `host-ready.schema.json`: `capabilities.properties.slate =
  { "type": "object", "additionalProperties": false, "required": ["version"], "properties": { "version": { "const": 1 } } }`,
  not in `required` (PD3).
- `host-protocol.lock.json`: `notifications` gains `"slate.drawn"` (10); `methods` unchanged (26).
- `host-protocol-contract.test.mjs`: `PD3_NOTIFICATIONS` (:43-46) gains `slate.drawn`; the lock test (:168-175)
  pins the 26 and the 10; fixtures `valid/schedule-upload/slate.json`, `valid/slate-drawn/{ok,editor-closed}.json`,
  `valid/host-capabilities/with-slate.json`, `valid/host-capabilities/without-slate.json`,
  `invalid/schedule-upload/slate-{hold-zero,token-negative,extra-member}.json`,
  `invalid/slate-drawn/{ok-with-reason,position-member}.json`. The "no x, y, left, top, right, bottom, rect or
  position" rule (:48) covers the new file unchanged.

No demo-file schema change, so `FORMAT.md` and the examples are untouched; no change to the manifest, metadata, catalog,
validation-report, presentation or host-session schemas.

---

## 5. Dependencies

| Dependency | Version | Verified against | Why |
|---|---|---|---|
| Node.js | `^24.12.0` (`apps/krate-demo/package.json:7`) | `node:child_process` `spawn` / `execFile` (https://nodejs.org/docs/latest-v24.x/api/child_process.html, as `src/host/launcher.ts:19-21` cites it), `crypto.randomInt` (section 3.4), `process` `'exit'` (spec FR-015's page) | built-ins only; no npm package is added |
| ajv | 8.20.0 (`package.json:19`) | `src/host/schemas.ts:6` (`Ajv2020`, strict) | the record schema check, as for the host protocol |
| FFmpeg / ffprobe | 9.1 "Gauss", `ffmpeg version 9.1-full_build-www.gyan.dev` on the dev box (`results.md` P1-15 Environment) | spec DS7 / FR-011 pages; this session's measurements: `-pix_fmt yuv444p` file reads `h264`, `yuv444p`, `60/1`, `nb_read_frames`; `best_effort_timestamp_time` present, ms resolution in Matroska; `extractplanes=y` keeps limited-range Y; black / white / grey → Y 16 / 235 / 126; `color_space=unknown`. `vsrc_ddagrab.c` at n8.0 for the adapter rule (PD10) | the one recorder (Q12); an external tool the user installs, never the application |
| Windows PowerShell | 5.1 (`powershell.exe`, as `window-rect.mjs:75`) | the probe's measured route (P1-15 crop run) | read-only window, monitor, DXGI and notification queries without an npm FFI package |
| Win32 user32 / shell32 / dxgi | Windows 11 26200 | the pages cited in 3.6 and PD10; Windows SDK 10.0.26100.0 `shared/dxgi.h` lines in PD10 | FR-023, FR-025, FR-026 |
| Direct3D 11, DirectComposition, DWM | Windows SDK 10.0.26100.0 (`d3d11.lib`, `dxgi.lib`, `dcomp.lib`, `dwmapi.lib`) | the four Microsoft pages of PD1; spec FR-032 for `DwmFlush` | the slate overlay (PD1) |
| DXGI Desktop Duplication | same SDK | spec SC-009's page (`DXGI_OUTDUPL_FRAME_INFO.LastPresentTime`) | the hidden window case only (test code) |
| VST3 SDK editorhost | vendored | `extern/vst3sdk/vstgui4/vstgui/lib/platform/win32/win32frame.cpp:138-157`, `win32directcomposition.cpp:450` | read to choose PD1; nothing new is compiled from it |

No model, speech or MCP library; no network module. `tools/lint-demo-no-ai.js` stays as it is: its native rules list
socket and HTTP headers and calls only (:66-69), none of which the overlay uses, and `RECORDER_ALLOWANCE` stays `[]`
(:71; DS8).

---

## 6. Safety design

1. **Plugins** load only by explicit path from `build/krate-demo-probes` (fixture: `VST3/Release/KrateDemoFixture.vst3`;
   Profundum: `VST3/Release/Profundum.vst3`, built only by lane B9), through the host's module path guard (Phase 5).
   No gate case loads a product plugin.
2. **Settings:** every host session runs with `APPDATA` / `USERPROFILE` at the adapter's marked session directory
   (`sessionEnv`, `src/host/adapter.ts:90-99`); the hidden window cases hold the scoped profile of `host/tests/scoped_user_profile.h`.
   No Windows setting is changed: the notification state, monitors and windows are only read (3.6).
   **Seeds:** a fresh session directory has no update-check cooldown, so a real product plugin's `UpdateChecker`
   fetches its feed when the editor opens (`checkForUpdate(false)` passes the cooldown test,
   `plugins/shared/src/update/update_checker.cpp:35-43`, and `performCheck` fetches, :178-179). Phase 1 measured it:
   an unseeded Profundum session wrote `update_state.json` after the feed answered, and the named suppression route is
   the seeded `update_state.json` (`specs/krate-demo/probes/results.md` P1-23, :716-724). Phase 5 seeds every
   real-Profundum session that way (`apps/krate-demo/tests/host-real/host-profundum.adapter.test.ts:8, 77-80, 179`).
   So every host session that loads a product plugin passes that plugin's seeds through the adapter's `seeds` option
   (`adapter.ts:686-692`). The seeds are lane data, never in `src`: `lane-c9-takes.json` holds a per-plugin `seeds`
   list (Profundum: `{ relativePath: 'Krate Audio/Profundum/update_state.json', content: '{"last_check_epoch": 0}\n',
   sessionStartKeys: ['last_check_epoch'] }`, the Phase 5 seed; the fixture: `[]`, it has no `UpdateChecker`), and
   `capture-desktop.test.ts` passes it. Each session's record carries every seed's SHA-256 before and after (the
   adapter's `seeds` evidence, `adapter.ts:654-658`); lane C9 copies them into its record and fails if any differs,
   which would show that the plugin fetched and rewrote its state, an outbound call and a possible update banner in the
   recorded frame.
3. **Files:** the controller writes exactly four paths, all given by the caller and checked absolute and local
   (`path.isAbsolute`, no `\\?\` / UNC / URL prefix) with record ≠ log: the video (by FFmpeg), the WAV (by the host),
   the record and the log. Gate cases give `useTempDir` paths (`tests/helpers/temp-dir.ts`) and assert a before/after
   listing (SC-022); `test:capture` writes under `os.tmpdir()`; lanes under `F:/tmp/krate-demo-phase9/`, with only
   records, lane logs and take-log summaries (size, SHA-256, line counts) in `specs/krate-demo-phase9/evidence/records/`;
   a take log, which holds the FFmpeg offsets (DS9), is never committed.
4. **Processes:** FFmpeg ends by `q`, by `kill()` past `quitGraceMs`, by the controller on any failure or abort, by
   the `'exit'` listener on an orderly Node exit, and by libuv's kill-on-close job object on a hard kill of Node
   (FR-015; never `detached`; measured by SC-021 and SC-012). ffprobe, the decode pipe and PowerShell run under
   `execFile` timeouts (60 s, 600 s for the decode, 30 s) and are killed past them. The host is stopped through the
   protocol and killed by the adapter on a hang (Phase 5).
5. **Notes:** `panic()` before `stop()` on every path while the host answers (FR-055; SC-018 checks the order on the
   fake host).
6. **Never in a test or a gate:** the desktop, `ddagrab`, a real window, a product plugin, a system VST3 folder,
   ProgramData, the user's settings, the network, a plugin bundle build. Gate vitest cases reach FFmpeg, ffprobe,
   PowerShell and the decoder only through the FR-016 seams, and no gate case mutates `process.env` or `PATH`.
7. **No input:** the overlay is a composition visual (no window, no focus, no message); the hold timer is `WM_TIMER`;
   the window queries are read-only, and the DllImport allow-list case (3.6) holds `win32-query.ts` to read-only
   entry points. `no-input-injection.mjs` scans, after this phase: its existing roots (`apps/krate-demo/probes`,
   `specs/krate-demo-phase1/evidence`, `apps/krate-demo/fixture-plugin`, `plugins/shared/src/presentation`,
   `specs/krate-demo-phase3/evidence`) plus `apps/krate-demo/src` (`.ts`), `apps/krate-demo/tests/capture-real`
   (`.ts`), `apps/krate-demo/host/tests` (`.cpp`, `.h`) and `specs/krate-demo-phase9/evidence` (3.15).
   `host-source-rules.test.mjs` keeps scanning `apps/krate-demo/host/src`.

---

## 7. Test plan

### 7.1 `krate_demo_host_tests` (C++, Catch2)

Gate (no editor opened, run through `node tools/run-gate.js --share 4 --bin build/krate-demo-probes/bin/Release
--filter '[krate-demo]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' krate_demo_host_tests`):

| Case (file `slate_test.cpp` unless named) | Tags | Asserts |
|---|---|---|
| `KrateDemoHost_SlateUploadNeedsEditor` | `[krate-demo][host][schedule]` | through the protocol (`HostSessionFixture`), a `slate` entry with no editor open is refused `editor_unavailable` at `/params/entries/0/kind` (SC-008) |
| `KrateDemoHost_SlateHoldsMayNotOverlap` | same | `validateUpload` with `editorOpen = true`: two slates 0.2 s apart with 0.5 s holds refused `InvalidParams` at the second's `/sample`; against a committed slate likewise; `holdMs` 99 and 5001 refused `value_out_of_range`; a second entry with the same `slateId` in one upload, and an upload reusing a `slateId` committed earlier in the run, refused `InvalidParams` at `/params/entries/<i>/slateId` (SC-008, FR-030) |
| `KrateDemoHost_SlateLogBounded` | same | 17 slate entries 0.2 s apart injected through `HostTestAccess::enqueueBatch`, unpaced run: `HostTestAccess::slateLog` has length 16 (never 17, never wrapped: entries 1 to 16 in order), `slateLogOverflow == 1`, and `appliedCount` counts all 17 (PD5) |
| `KrateDemoHost_SlateNotCountedAsEvent` | same | a slate on the same sample as `maxEventsPerBlock / 2` notes is accepted (ledger) |
| `KrateDemoHost_SlatePublishedOnItsSample` | same | a batch with one `Slate` entry injected through `HostTestAccess::enqueueBatch` (no editor, no seam opens one), run unpaced and realtime (2 s): the slate log holds one signal with `appliedSample == scheduledSample`; `slate.drawn` arrives with `ok: false, reason: "editor_unavailable"` (SC-008) |
| `KrateDemoHost_SlateNotReachedReported` | same | a slate scheduled after the run's stop: `ok: false, reason: "not_reached"` once |
| `KrateDemoHost_SlatePatternGolden` | `[krate-demo][host][slate]` | `SlatePattern::cells` equals `data/slate-pattern-golden.json` for the five tokens; `decodeLuma` of `renderBgra` (converted to limited Y) gives the token back at 128 × 80, 600 × 400 (the fixture editor) and 960 × 600; one flipped cell fails the check |
| `KrateDemoHost_CapabilitiesAdvertiseSlate` | `[krate-demo][host][protocol]` | `host.capabilities` and `host.ready` carry `slate.version == 1` and `hostVersion == "0.2.0"` |
| `alloc_test.cpp` `KrateDemoHost_AudioThreadAllocatesNothing` (extended) | `[krate-demo][host][alloc]` | the protocol upload of the ramp and the notes stays as it is (`alloc_test.cpp:144-145`: no editor is open, so a `slate` entry in that upload would be refused `editor_unavailable`, PD3); before the run, 4 slate entries (`kSlates = 4`, at distinct samples inside `kRunBlocks`, holds not overlapping) are injected with `HostTestAccess::enqueueBatch`, the route `KrateDemoHost_SlatePublishedOnItsSample` uses; zero allocations on the audio thread; non-vacuity gains `CHECK(HostTestAccess::slateLog(app).size() == kSlates)` beside the points and events checks (:159-163), so the case fails if no slate went through `applyEntry` (SC-008 last clause) |

`HostTestAccess` (test-only definition, `host_test_access.cpp`) gains `enqueueBatch(HostApp&, std::unique_ptr<ScheduleBatch>)`,
`slateLog(HostApp&) -> std::vector<SlateSignal>` and `slateLogOverflow(HostApp&) -> std::uint32_t` (both read after
the run stopped); the alloc case reaches the `HostApp&` through the fixture's existing `app()`
(`host/tests/host_test_support.h:159`). The executable's one allocation-override
TU stays `host_alloc_overrides.cpp` (`host/tests/CMakeLists.txt:9`); it does not link KrateDSP, so no
`pinSimdDispatchForTests()` change.

Hidden (`slate_window_test.cpp`, `[.][krate-demo-host-window]`, run by lane C9 only, fixture plugin, scoped profile):

| Case | Asserts |
|---|---|
| `KrateDemoHostWindow_SlateOnComposedScreen` | 5 repetitions: realtime run, slate scheduled 0.5 s ahead; `slate.drawn ok: true`, 0 ≤ `drawnSample − scheduledSample` ≤ 0.1 s of samples; a Desktop Duplication session on the primary output (`IDXGIOutput1::DuplicateOutput`, `AcquireNextFrame`) finds the first frame whose client rectangle (read in test code through `HostTestAccess::editorHwnd` + `ClientToScreen`; the host reads none) decodes to the token with `SlatePattern::decodeLuma`; its `LastPresentTime` (QPC), mapped onto `steadyNowNs()` by reading both clocks back to back, lies within 16.7 ms of the stamped time (SC-009) |
| `KrateDemoHostWindow_SlateEditorClosedPending` | a slate pending when the editor closes reports `ok: false, reason: "editor_closed"` (SC-009) |

`host/tests/CMakeLists.txt` adds `slate_test.cpp` and `slate_window_test.cpp` to the enumerated list (:7-43); the
core's PUBLIC `d3d11 dxgi dcomp dwmapi` reach the test executable through `krate_demo_host_core` (:54-62).

### 7.2 vitest gate (`tests/unit/`, default config, every file under `useTempDir`)

| File | Cases (SC) |
|---|---|
| `capture-slate.test.ts` | golden cells; 1 000 random tokens (seeded) decode at the five zoom-step sizes after `bgraToLimitedLuma`; 100 of them also at 600 × 400 (the fixture editor, PD2) with a full-frame hit at (0, 0) and size 600 × 400; one flipped cell fails; a foreign token is "not this take's slate"; full-frame slate at (0, 0); pre-roll covering less than the frame or shifted ⇒ `window_moved`; another size ⇒ `window_resized`; post-roll 10 px right, clipped ⇒ `window_moved`; post-roll of another size ⇒ `window_resized` (SC-003) |
| `capture-latency.test.ts` | synthetic summaries + timestamps with a known shift: exact offsets; post 2 frames off ⇒ `latency_drift`, 1 frame passes; 1 and 3 dropped frames (timestamp gaps) between the slates and no shift pass; a real 2-frame shift fails; marker video time and frame index, also across a gap; marker outside content refused `outside_content` (SC-004) |
| `capture-audio.test.ts` | synthetic float WAVs (`tests/helpers/capture-wav.ts`): every SC-002 case, including the empty-interval cases and the measured peak / RMS in the record (SC-002) |
| `capture-verify.test.ts` (G6) | the pure `verify*` functions on hand-built `TakeFacts`: each check's pass and fail edge with its `measured` / `bar`; a `FrameSource` count different from the timestamp count (and from `nb_read_frames`) gives `output_unreadable` in `verifyReadable` (FR-037) |
| `capture-takes.test.ts` (G7) | SC-001's 19 cases, each through the controller with the fakes (7 pass, 12 injected), asserting the named category and that the record lists the failing check; one take whose `FrameSource` yields one frame fewer than the `MediaProbe`'s timestamps fails `output_unreadable` (FR-037); one take with two failing checks (a NaN sample: `audio_invalid`, verification 3; and a 2-frame post-roll shift: `latency_drift`, FR-036) lists both failures and has `category` `audio_invalid`, the earlier in FR-053's order |
| `capture-ui.test.ts` | every SC-019 case, including `settle_too_short` at 14 / 15 pairs and the 250 ms / 500 ms configuration refusal |
| `capture-controller.test.ts` | SC-018's cases one by one (state and status, `recorder_killed`, `recorder_stalled`, `frames_dropped` while recording, `window_not_visible`, `window_resized`, `window_moved`, odd size rounded down, `size_mismatch` before launch, record `args` without offsets while the launched list has them, `transport.panic` before `process.stop`, out-of-content refusals). Plus: **exact recorder arguments** (FR-011): the fake launcher's received array equals `['-hide_banner', '-f', 'lavfi', '-i', 'ddagrab=output_idx=0:framerate=60:draw_mouse=0:video_size=960x600:offset_x=<x>:offset_y=<y>', '-vf', 'hwdownload,format=bgra', '-c:v', 'libx264', '-preset', 'ultrafast', '-crf', '0', '-pix_fmt', 'yuv444p', '-an', '-progress', 'pipe:1', '-y', <abs video path>]` element by element, and `recorderSpawnOptions(env)` has exactly the keys `stdio`, `windowsHide`, `env` (no `shell`, no `detached`); **FR-015 (2)**: `process.listenerCount('exit')` is n before a take, n + 1 while recording, n after `finish`, after a failed take and after `abort`; **FR-021**: an on-time `finish` uploads slate 2 at exactly `contentEndSample + msToSamples(settleMs)`; **late `finish`** (fake clock moved 3 s past content end): slate 2 uploaded at `loopSample + msToSamples(slateLeadMs)`, the take `completed`, `slates.postRoll.scheduledSample` equal to it; **`ScheduleInPast`** once at start step 10: retried and the take proceeds; twice: `slate_not_found` naming `ScheduleInPast`; **A-10 producers**, one case each: editor not open at `start` ⇒ `window_closed` (evidence "editor not open"); no window with the title ⇒ `window_closed` (evidence "no window"); `setContentScale` unsupported ⇒ `size_mismatch` before launch; slate 1 `ok: false, editor_closed` ⇒ `window_closed`; slate 1 `ok: false` with `compositor_failed`, `not_reached`, `signal_overflow` and `editor_unavailable` ⇒ `slate_not_found` with the reason in the message and in `slates.preRoll.hostReason`; no `slate.drawn` in time ⇒ `slate_not_found`; finish `window.info` `visible: false` ⇒ `window_closed` with `visibleFinish: false`; `abort` with no take ⇒ refusal `no_take`, no file written; **FR-052 take log**: after a scripted take the log holds ≥ 1 line of each type `progress`, `state` (every transition with its `t`), `host_event` (each `slate.drawn` acted on), `tool`, `window` (2 lines, no member `x`, `y`, `left`, `top`, `right`, `bottom`), `slate_position` and one final `stderr_tail` |
| `capture-failure.test.ts` | SC-005: host killed mid-take ⇒ `host_failed` with the session record path, log and partial files kept, fake recorder ended within `quitGraceMs`, no `completed`; `editor.closed` ⇒ `window_closed`; `abort` ⇒ `aborted` with `transport.panic` recorded; early recorder exit ⇒ `recorder_exited`; after every case no fake process is left unexited |
| `capture-preflight.test.ts` | SC-006: empty `PATH` and no `KRATE_DEMO_FFMPEG` names both; missing `offset_x` named; missing `dup_frames` passes; no slate capability ⇒ `slate_unsupported` before any launch; `pacing: "unpaced"` requested and `unpaced` returned ⇒ `host_not_realtime` before `process.start` |
| `capture-notifications.test.ts` | SC-020 through the `ToolRunner` fake: `QUNS_ACCEPTS_NOTIFICATIONS` under `refuse` fails before launch and loop start; under `warn` proceeds with the warning; `QUNS_QUIET_TIME` gives neither; a failing query (non-zero exit) and a timed-out query each give `notificationState: "unknown"` with the warning under `warn`, and fail the preflight with `notifications_not_suppressed` under `refuse` (3.12 step 1) |
| `capture-region.test.ts` | SC-023: named region mode / margin / `outputIdx` refused; exactly two measurements (start before launch, finish); moved / resized at finish; off-primary ⇒ `window_off_output` before `process.start` and launch; DXGI output 1 ⇒ `output_idx=1` in the launched list and `outputIdx: 1` in the record; the lock lists no window-move method |
| `capture-paths.test.ts` | SC-022: no `capture-record` / `capture-log` project kind (`src/project/kinds.ts`); a take writes the record and the log at the two given paths and no other file besides the video and the WAV (listing before / after). The `git diff` clause is not here: this file also runs in CI, whose `actions/checkout` has no `fetch-depth` (`.github/workflows/demo-ci.yml:56`; the action's README, input `fetch-depth`: "Number of commits to fetch. 0 indicates all history ... Default: 1", https://github.com/actions/checkout), so the phase base is absent there; the clause is `check-no-kind-change.mjs` (section 8) |
| `capture-record.test.ts` | `readCaptureRecord` refuses `schemaVersion` 2 by name; a written record validates; a record failing its schema is never written |
| `host-slate.test.ts` | the adapter maps a `SlateForm` to a `slate` entry at offset 0; `slate.drawn` reaches `onEvent` schema-checked; a capability-less `host.ready` passes the adapter |
| `source-scan.test.ts` (changed) | PD11's rule and its own cases; the `win32-query.ts` DllImport allow-list (3.6): the declared set equals the twelve names exactly, and a planted copy with `SetWindowPos` added is caught |
| `interfaces.test.ts` (changed) | section 3.1 |

Helpers: `fake-recorder.ts` (an in-memory `RecorderProcessLike`: scripted progress reports on the injected clock, `q`
handling, ignore-`q`, early exit, stall, growing `drop_frames`, writes a placeholder video file), `fake-capture-tools.ts`
(a `ToolRunner` answering `-h filter=ddagrab`, `-version`, the PowerShell queries from per-case data; a `MediaProbe`
and `FrameSource` over synthetic frames and timestamps), `capture-frames.ts` (synthetic luma sequences: slates at given
frames, noise, frozen stretches, gaps), `capture-wav.ts`.

### 7.3 Opt-in vitest (`npm run test:capture`, `vitest.capture.config.ts`, include `tests/capture-real/**/*.test.ts`, timeout 300 s)

| File | Runs where | Cases |
|---|---|---|
| `capture-ffmpeg.test.ts` | the dev box with FFmpeg on `PATH` / `KRATE_DEMO_FFMPEG`; no desktop; the build agent may run it outside the gate (G8, G11) | SC-010: slate frames (`renderSlateBgra`) written to the stdin of an FFmpeg launched through the production `RecorderLauncher` (`productionSeams.launchRecorder`, so `recorderSpawnOptions` is the one used) with `['-hide_banner', '-f', 'rawvideo', '-pix_fmt', 'bgra', '-s', '<W>x<H>', '-r', '60', '-i', 'pipe:0', ...encoderArgs(<abs path>)]` (the production `encoderArgs`, 3.5; stdin closed after the last frame, exit 0 and `progress=end` awaited; amendment A-8: a rawvideo pipe of slate frames replaces `testsrc2` here because `testsrc2` cannot carry the slate pattern), at 960 × 600 and 600 × 400, read back with the production `MediaProbe` and `FrameSource`: `h264`, `yuv444p`, size, `60/1`, `best_effort_timestamp_time` present, every slate frame decodes to its token. One case runs the real `locateTools` on `PATH`. SC-021: `node tests/capture-real/recorder-driver.ts` launches FFmpeg through the production `RecorderLauncher` with `-f lavfi -i testsrc2=s=320x240:r=60` in place of `ddagrab`, prints FFmpeg's PID after the first report; the case runs `taskkill /F /PID <driver>` and polls `tasklist /FI "PID eq <ffmpeg pid>"` for 5 s |
| `capture-win32.test.ts` | the dev box, no recording and no desktop capture (read-only queries only); the build agent may run it outside the gate (G8, G11) | the production `win32-query.ts` through `productionSeams.runTool`, so every embedded script is compiled by the real Windows PowerShell 5.1 `Add-Type` (C# 5, 3.6) before lane C9: `measureWindow` for a title that matches nothing (a fresh random string) gives `found: false`, `matches: 0` and no error; `notificationState` returns one of the seven `QUNS_*` names, never `unknown`; `primaryOutputIndex` returns a non-null integer on the dev box (R3) |
| `capture-desktop.test.ts` | lane C9 only: throws at collection unless `KRATE_DEMO_CAPTURE_LANE=1` and the host, fixture and Profundum paths are set (`capture-lane-env.ts`, the pattern of `tests/host-real/real-host-env.ts`) | first, per plugin, a size check before any take: open the editor at the take data's `contentScale`, read `window.info` and `measureWindow`; their size (rounded down to even) must equal the plugin's `videoSize` in `lane-c9-takes.json`, else the file stops with the measured and configured sizes and no take runs. Then SC-011's 10 takes, SC-012's host-kill take and driver-kill take with `ddagrab`, from `evidence/lane-c9-takes.json`, each host session opened with that plugin's `seeds` (section 6 item 2); the independent audio-visual check (`av-check.ts`) per fixture take. Per host session it writes to the lane's output `sessions.json` one entry: the take id, `host.presentation.sessionDir`, whether the session marker `.krate-demo-session` was present while the host ran, and the session record's `seeds` (`relativePath`, `sha256Before`, `sha256After`) (SC-016 second clause) |

### 7.4 `node --test` and tooling

`contracts/capture/capture-record-contract.test.mjs` and the changed `host-protocol-contract.test.mjs` (SC-007, SC-022);
`host/tests/host-source-rules.test.mjs` unchanged in rules, run on the changed host tree (FR-065);
`node apps/krate-demo/probes/checks/no-input-injection.mjs --self-test` and the tree run (SC-013);
`npm run check:no-ai`, `npm run check:plugin-names` (SC-013, FR-064).

### 7.5 SC map

| SC | Proof | Lane |
|---|---|---|
| SC-001 | `capture-verify.test.ts` (pure, G6), `capture-takes.test.ts` (controller, G7) | ORCH |
| SC-002 | `capture-audio.test.ts` | ORCH |
| SC-003 | `capture-slate.test.ts`; C++ `KrateDemoHost_SlatePatternGolden` | ORCH, NATIVE |
| SC-004 | `capture-latency.test.ts` | ORCH |
| SC-005 | `capture-failure.test.ts` | ORCH |
| SC-006 | `capture-preflight.test.ts` | ORCH |
| SC-007 | the two contract tests; `host-slate.test.ts`; `capture-record.test.ts` | ORCH |
| SC-008 | `slate_test.cpp`, `alloc_test.cpp` | NATIVE |
| SC-009 | `slate_window_test.cpp` (hidden) | lane C9 |
| SC-010 | `capture-ffmpeg.test.ts` | opt-in (agent, no desktop) |
| SC-011, SC-012 | `capture-desktop.test.ts` | lane C9 |
| SC-013 | `no-input-injection.mjs --self-test` + tree, `check:no-ai`, `check:plugin-names` | TOOLING, ORCH |
| SC-014 | `check-build-warnings.js` on the NATIVE log; `run-clang-tidy.ps1 -Target krate-demo` | NATIVE closing |
| SC-015 | `lane-t9-cpu.mjs` | lane T9 |
| SC-016 | listings and `sessions.json` in lane C9 | lane C9 |
| SC-017 | `demo-ci.yml` `orchestrator-windows`, `native-windows` | CI (PENDING-CI) |
| SC-018 | `capture-controller.test.ts` | ORCH |
| SC-019 | `capture-ui.test.ts` | ORCH |
| SC-020 | `capture-notifications.test.ts` | ORCH |
| SC-021 | `capture-ffmpeg.test.ts`; lane C9 with `ddagrab` | opt-in, lane C9 |
| SC-022 | `capture-paths.test.ts`, contract test; the `git diff` clause by `check-no-kind-change.mjs` | ORCH; TOOLING and G11 (local only) |
| SC-023 | `capture-region.test.ts` | ORCH |

CI proves SC-017 only: `orchestrator-windows` (typecheck, lint, vitest, the contract step with the capture glob, the
host source rules, no-ai, plugin names) and `native-windows` (the build of `krate_demo_host krate_demo_host_tests
KrateDemoFixture ...`, the warning check, `ci-test-shard.js` over `krate_demo_host_tests` with the per-push filter,
which drops `[.]`).

---

## 8. Build integration

- **`apps/krate-demo/package.json`:** `test:contracts` gains `"contracts/capture/*.test.mjs"` (`contract-globs.test.ts`
  requires every glob to match files); new `"test:capture": "vitest run --config vitest.capture.config.ts"`.
  `tsconfig.json` `include` gains `vitest.capture.config.ts`. No dependency is added.
- **CMake:** no new target and no root change: `apps/krate-demo/host` is already added under `KRATE_PRESENTATION_API`
  (root `CMakeLists.txt:686-690`), installs nothing (`host/CMakeLists.txt:46`), and the fixture keeps its Phase 3
  wiring. Changes are confined to `host/CMakeLists.txt` (section 3.14) and `host/tests/CMakeLists.txt` (7.1). A new
  source file needs one reconfigure of `build/krate-demo-probes`, which the NATIVE lane does itself.
- **Reach tools and clang-tidy:** unchanged. `apps/krate-demo/host` is already in `SCAN_ROOTS` of
  `tools/affected-tests.js:49` and `tools/tidy-changed-files.js:40`, in `tools/header-consumers.js:41`, and in the
  `krate-demo` target of `tools/run-clang-tidy.ps1:308-314`; `run-clang-tidy.sh` stays unchanged (Krate Demo is
  Windows-only, Phase 5 DS14). This phase adds no first C++ under a new root.
- **`.github/workflows/demo-ci.yml`:** the contract step's command and its two messages (:106-121) gain
  `"contracts/capture/*.test.mjs"` and "capture"; nothing else (the native job's target list and test manifest already
  cover `krate_demo_host_tests`, and the new libraries are in the Windows SDK of `windows-2022`).
- **SC-022's `git diff` clause (local, never in CI):** `specs/krate-demo-phase9/evidence/check-no-kind-change.mjs`
  (built-ins only) reads the phase base from `evidence/records/start.md`, confirms the commit exists
  (`git cat-file -e <base>^{commit}`), runs `git diff --name-only <base>` and exits 1 naming any hit of
  `apps/krate-demo/src/project/kinds.ts` or `apps/krate-demo/contracts/project/**` (Phase 4's layout contract), 0 on
  none, 2 naming the cause when `start.md` or the commit is missing (never a silent pass). It runs in the TOOLING lane,
  in G11 and in the comply step, all on the dev box's full clone. The chosen route is this script, not
  `fetch-depth: 0` on the orchestrator job: the vitest gate stays independent of history depth, and `demo-ci.yml`'s
  checkout (:56) and its gate mirror do not change.
- **Commit-gate mirror:** `tools/hooks/guard-ci-gates.js` NODE_SUITES' `demo-ci.yml` entry (:123-128) gains
  `'contracts/capture/*.test.mjs'`; `node tools/lint-gate-mirrors-ci.js` green.
- **Gate lanes:** NATIVE: capped build `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config
  Release --target krate_demo_host krate_demo_host_tests KrateDemoFixture -- -m:2 /nr:false` to a log,
  `node tools/check-build-warnings.js <log>`, then the run-gate command of 7.1, then
  `npm run test:host -- tests/host-real/host-gate-messages.test.ts` with `KRATE_DEMO_HOST_MESSAGE_DIR` as Phase 5 runs
  it (the gate's host messages, now including `slate.drawn ok: false`, validate against the new schemas). ORCH:
  `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`, `node --test
  apps/krate-demo/host/tests/host-source-rules.test.mjs`, `npm run check:no-ai`, `npm run check:plugin-names`.
  TOOLING: `no-input-injection.mjs --self-test` and tree run, `node --check` on the lane scripts,
  `node specs/krate-demo-phase9/evidence/check-no-kind-change.mjs`, `yaml valid` on `demo-ci.yml`,
  `lint-gate-mirrors-ci.js`, the scope lints. Closing: `lint-odr`, `pwsh -NoProfile -File
  tools/run-clang-tidy.ps1 -Target krate-demo -BuildDir build/windows-ninja -Jobs 4` (changed files), the opt-in
  `npm run test:capture -- tests/capture-real/capture-ffmpeg.test.ts tests/capture-real/capture-win32.test.ts`,
  `check-no-kind-change.mjs`.

---

## 9. Plugin-side changes

None. No file under `plugins/` changes; no parameter, state byte, `process()`, uidesc, view or resource of any product
plugin is touched, so no XSLT, screenshot refresh or pluginval is needed and the default look cannot change. The lints
that walk `plugins/` (`lint-plugin-editor-baseline`, `lint-plugin-state-paths`, `lint-audio-thread-allocations`,
`lint-process-allocation-probe`, `lint-block-rate-probe`, `lint-option-menu-popup`) stay green because nothing they
read changes. The fixture plugin is not changed either: lane C9 uses its existing `Gain` slider and voice level.

---

## 10. Lanes that need the user or the main loop

Each is a script under `specs/krate-demo-phase9/evidence/` with an entry in `evidence/lanes.md` (Phase 5's field
table: SC, why a lane, what the runner does first, exact command, what it runs, record, pass, status).
`evidence/lane-common.mjs` re-exports Phase 5's helpers (`busyMachine`, `requireTool`, `sha256File`, `writeJson`,
`headCommit`, `phaseBase`, `listing`, `compareListings`, `checkInstallsOff`; `specs/krate-demo-phase5/evidence/
lane-common.mjs:13-79`) with `RECORDS_DIR = 'specs/krate-demo-phase9/evidence/records'`. Order: B9, C9, T9, then CI.
Every script reads no stdin, opens no socket, and exits 2 naming the reason on a failed precondition before anything
is launched or written.

| Lane | First | Command | Runs | Record |
|---|---|---|---|---|
| B9 build (main loop) | nothing else running (`busyMachine()` null) | `node specs/krate-demo-phase9/evidence/lane-b9-build.mjs` | `checkInstallsOff` on `build/krate-demo-probes/CMakeCache.txt` (both install lines OFF, else stop); one capped build `--target Profundum krate_demo_host krate_demo_host_tests KrateDemoFixture -- -m:2 /nr:false` to `build.log`; `check-build-warnings.js` exit 0 | `records/lane-b9/{build.log,result.json}`: HEAD, phase base, SHA-256 of `krate_demo_host.exe`, `krate_demo_host_tests.exe`, the fixture binary, the `Profundum.vst3` binary |
| C9 desktop capture (main loop, unattended under the 2026-12-15 ruling) | the user unlocked the desktop and left it, turned Windows notifications off (Do Not Disturb), and the editor opens on the primary monitor; FFmpeg on `PATH` or in `KRATE_DEMO_FFMPEG`; the script checks: unlocked (`notificationState` ≠ `QUNS_NOT_PRESENT`), `busyMachine()` null, `ffmpeg -hide_banner -h filter=ddagrab` prints `Filter ddagrab`, and the four binaries match lane B9's record for HEAD (it builds nothing) | `node specs/krate-demo-phase9/evidence/lane-c9-capture.mjs` | (1) listing before; (2) the two hidden cases `KrateDemoHostWindow_SlateOnComposedScreen`, `_SlateEditorClosedPending` by name from the phase tree's test exe — a failure stops the lane before any take (risk R1); (3) `npm run test:capture -- tests/capture-real/capture-desktop.test.ts` with `KRATE_DEMO_CAPTURE_LANE=1`, `KRATE_DEMO_HOST_EXE`, `KRATE_DEMO_FIXTURE_VST3`, `KRATE_DEMO_PROFUNDUM_VST3`, `KRATE_DEMO_CAPTURE_OUT=F:/tmp/krate-demo-phase9` (first the per-plugin size check of 7.3, which stops the lane before any take on a mismatch; then 10 takes, host-kill take, driver-kill take with `ddagrab`, every Profundum session seeded); (4) the notification state read with Do Not Disturb on; (5) the six-frame PNGs of the first take of each plugin under `F:/tmp/krate-demo-phase9/` (`ffmpeg -ss`), for the user's look; (6) listing after and comparison; every `sessions.json` entry's directory lies under `os.tmpdir()` with its marker present, and every seed's `sha256Before` equals its `sha256After` (SC-016, section 6 item 2) | `records/lane-c9/`: per take the capture record, ffprobe JSON, the AV-check numbers, and the take log's size, SHA-256 and line count per `type` (the log itself stays under `F:/tmp/krate-demo-phase9/`: it holds the FFmpeg offsets and the slate position, which DS9 allows in the log but which are not committed); `sessions.json` (session directories, marker, seed hashes); `hidden-cases.log`, `notification-state.json`, `listing-{before,after}.json`, `result.json` (pass / fail per SC-009, SC-011, SC-012, SC-016 both clauses, SC-021; the seed check); media size and SHA-256 only (no image or media in the repo) |
| T9 CPU (main loop, alone, idle) | nothing else running, not straight after a heavy job; lane B9's record for HEAD | `node specs/krate-demo-phase9/evidence/lane-t9-cpu.mjs` | the SC-015 sequence: `node tools/run-cpu-tests.js --check --no-long --bin build/krate-demo-probes/bin/Release --base <phase base> krate_demo_host_tests`, on STALE / NOT BUILT one capped build of `krate_demo_host_tests` then `--check` again (a second failure ends the lane); the same without `--check`, alone; on `SKIP krate_demo_host_tests (no timing case affected` the fallback `pwsh -NoProfile -File tools/pin-perf-cores.ps1 -Exe build/krate-demo-probes/bin/Release/krate_demo_host_tests.exe -InputFile <file naming KrateDemoHost_RealtimePacingBound>`; fails unless that case ran and passed | `records/lane-t9/result.json` and the run log |
| CI (the user) | the user opens the roadmap-wide pull request | none | `demo-ci.yml` | PENDING-CI rows in `compliance.md` |

`lane-c9-takes.json` holds the plugin-specific data (allowed in evidence; `lint-demo-plugin-names.js` reads only the
orchestrator's `src`): per plugin the parameter map entries, the editor title prefix, `contentScale` 1, `videoSize`
from that plugin's own editor size (the fixture: 600 × 400, `apps/krate-demo/fixture-plugin/resources/editor.uidesc:23`;
Profundum: 960 × 600, `plugins/profundum/resources/editor.uidesc:133` and `results.md` P1-13 / P1-23 "960 x 600, content
scale 1"; one size for both would refuse every fixture take with `size_mismatch` at start step 5), checked against
`window.info` and `measureWindow` before any take (7.3), the `seeds` (section 6 item 2), the content (note sequence; fixture gain step 0.25 → 1.0
on the `Gain` parameter, tag 0, during a held note; Profundum's named parameter changes), the audible intervals and
the visible changes per SC-011's rules. Not needed: pluginval, `gen-screenshots.js`, voice files, an authoring trial.

---

## 11. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | The DirectComposition visual's origin is the window rectangle, not the client area, so the slate sits offset by the title bar and frame | Found by the first hidden case in lane C9, which runs before any take and stops the lane; the fix is a visual offset by the non-client inset from `AdjustWindowRectExForDpi` (a size). SC-003 and FR-035's pre-roll rule also catch it in every take |
| R2 | The DirectComposition commit or `DwmFlush` does not bound the present, so `drawnSample` lags the first recorded slate frame by more than a frame and SC-009's 16.7 ms bar fails | The pre-roll offset absorbs a constant lag and the residual cancels it (FR-036); SC-009 measures the stamp itself with `LastPresentTime`; a failure is reported to the user with the measured lag, never answered by widening the bar |
| R3 | PowerShell's DXGI COM interop (PD10) has a vtable error, a marshalling error or a C# compile error, and returns a wrong output index or nothing | `capture-region.test.ts` covers the controller's use; the opt-in `capture-win32.test.ts` (7.3) compiles and runs every production query on the dev box in G8 and G11, before lane C9, and requires a non-null primary output index; the lane's first take checks ffprobe's width / height and the slate at (0, 0), which a wrong output cannot pass; on a failed region check the take log lists adapter 0's outputs by index, `DeviceName`, size and primary flag (3.11), without a desktop position |
| R4 | A later FFmpeg drops `best_effort_timestamp_time` or changes `extractplanes` | SC-010's opt-in case pins both on the installed FFmpeg; the preflight records both versions in every record |
| R5 | The frame decode of a long take is slow (two passes) | Y plane only (one third of `yuv444p`); pass 2 runs only with visible changes; a 60 s 960 × 600 take is ~2 GB of luma per pass through a pipe; the lane records the verification wall clock per take, and a take whose verification exceeds its own length is reported for a follow-up, not hidden |
| R6 | libuv does not put the recorder into its job object (an `ERROR_ACCESS_DENIED` assignment), so a hard-killed Node leaves FFmpeg running | SC-021 measures it on the dev box and SC-012 under the lane; a failure is a finding for the user (a native job-object helper is the alternative and needs a decision) |
| R7 | The fake host's sample clock and vitest fake timers interact badly with real child processes | Gate cases use only in-memory processes on fake timers; the one real-process path is opt-in |
| R8 | `measureWindow`'s PowerShell `Add-Type` compile (about 1 to 2 s per call) delays `start` | Measured once before launch and once after the recorder stopped; neither falls inside the recording |
| R9 | Changing `PD3_NOTIFICATIONS` and the capabilities schemas breaks a Phase 5 or Phase 6 test that pins them | G1 runs the whole contract suite and G5 the whole vitest suite; `ipc_test.cpp` and `window_headless_test.cpp` are in the NATIVE gate |
| R10 | The slate entry's `appliedCount` changes a Phase 5 `schedule.applied` assertion | Only uploads that carry slates have them; no Phase 5 case uploads one |

---

## 12. Name check (ODR, FR-140 form)

New C++ names, each searched with `grep -rn` over `dsp/ plugins/ apps/ tests/` on 2026-12-18 (`Slate` occurs only as
`kSlate` in `plugins/shared/tests/test_color_scheme.cpp:30`, a different identifier in another namespace):
`Krate::DemoHost::SlatePattern` (namespace), `SlateOverlay`, `SlateTarget`, `SlateSignal`, `SlateRequest`, `RunClock`.
The build stage re-runs the search and `lint-odr` before each class is written.

---

## 13. Decisions needed

**Ruled 2026-12-18 by the user: D-1, D-2, D-3 and D-4 as recommended below.**

| # | Decision | Recommendation (the plan is written to it) |
|---|---|---|
| D-1 | How the slate is drawn (FR-031; spec Review notes left it to this stage) | A DirectComposition topmost target on the editor's top-level window (PD1): documented to sit above every child window, including VSTGUI's own DirectComposition content. A GDI child window is simpler but its order against VSTGUI's content is undocumented |
| D-2 | Phase 5's rule "child_process only under `src/host/`" (FR-137 there) | Extend it to exactly `src/capture/seams.ts` (PD11), with a test case |
| D-3 | Whether a title matching two windows is a refusal or a failed take | A refusal (`window_title_ambiguous`) before anything starts (PD4): it is the caller's naming error, and no recording exists to keep |
| D-4 | Whether the build agent may run `capture-ffmpeg.test.ts` (FFmpeg, no desktop, no install, a `taskkill` of its own child driver) and `capture-win32.test.ts` (read-only window, monitor, DXGI and notification queries; nothing recorded, moved or sent) | Yes, outside the gate, in G8 and G11 (section 7.3); the spec calls them opt-in, not a lane |

---

## 14. Spec amendments this plan needs

| # | Where | Amendment |
|---|---|---|
| A-1 | FR-037 | The `FrameSource` yields the **Y plane** (`-vf extractplanes=y -f rawvideo -pix_fmt gray`), measured to keep limited-range values; every frame check reads luminance only, so no RGB conversion is needed |
| A-2 | SC-003 | The software conversion is BGRA → limited-range Y (the finder's input) rather than BGRA → `yuv444p` → BGRA; the matrix question is moot for a black-and-white slate (PD2: Y is 16 / 235 under any matrix, and ffprobe reports `color_space=unknown`) |
| A-3 | FR-032, FR-033 | Name the members this plan fixes: capability `slate: { version: 1 }` (optional in the schema, PD3), `slate.drawn` params `{ slateId, run, scheduledSample, drawnSample, removedSample, paced, ok, reason }`; host version 0.2.0 |
| A-4 | FR-030 | The overlap refusal is `InvalidParams` (-32602) at the entry's `/sample`, and `holdMs` is 100..5000 (`value_out_of_range`): no new host error name |
| A-5 | FR-066 / roadmap Phase 10 | Phase 10's carrier names the two paths and the `$ref` (`urn:krate-demo:capture-record:v1`), so its spec cannot drop them |
| A-6 | FR-016 | Add: `child_process` is imported in `src/capture/seams.ts` only (PD11, D-2) |
| A-7 | FR-002 / FR-053 | State PD4's split: caller mistakes are named refusals that write no record; FR-053's categories are take outcomes |
| A-8 | FR-062 / SC-010 | The SC-010 case feeds synthetic slate frames to FFmpeg as a rawvideo pipe (`-f rawvideo -pix_fmt bgra -s WxH -r 60 -i pipe:0`) in place of `testsrc2`, launched through the production `RecorderLauncher` and followed by the production `encoderArgs` (3.5) that `recorderArgs` also uses. Reason: the case must decode the slate after the real encoder, and `testsrc2` cannot carry the slate pattern; the `ddagrab` half (`hwdownload`) cannot run on a pipe. `testsrc2` stays the source of SC-021's driver. A gate case pins `recorderArgs`' exact array (7.2) |
| A-9 | FR-020 | The bars of FR-041 (c), FR-044 and FR-045 (and the other bars of 3.3) are fixed and recorded in the record's `bars`, never configurable, so no caller can relax a verification bar; a configuration naming one is refused `invalid_configuration` |
| A-10 | FR-053, FR-005, FR-025, FR-047 | FR-053's table gains these producers (no new category; the closed list of 27 and the schema enum are unchanged): `window_closed` from an editor not open at `start` (`window.info` `open` false) or no window with the title at start step 5, from `slate.drawn ok: false, reason: editor_closed`, and from a finish `window.info` with `visible` false (FR-047 "stayed open, visible"; evidence `visibleFinish`); `slate_not_found` from `slate.drawn ok: false` with `editor_unavailable`, `not_reached`, `signal_overflow` or `compositor_failed`, from no `slate.drawn` within its timeout, and from a second `ScheduleInPast` refusal of a slate upload, the host's reason or error kept verbatim in the failure message, in `slates.<slate>.hostReason` and in the take log; `size_mismatch` from an `unsupported` `setContentScale` answer at start step 4. FR-025: a notification query that fails or times out is `unknown` and counts as not suppressed (`warn`: the warning; `refuse`: the preflight fails). FR-005: `abort` with no take is the refusal `no_take` and writes no record (no record path exists). Each producer has a `capture-controller.test.ts` or `capture-notifications.test.ts` case (7.2) |
| A-11 | FR-021 / FR-004 | The post-roll slate is placed at `max(contentEnd + settleMs, loopSample + slateLeadMs)` (3.12 finish step 1): `settleMs` is the minimum gap between content and slate, and a `finish` called after the content has played out places the slate at the earliest sample the loop can still take, instead of an upload the host refuses `ScheduleInPast`. No new name |
| A-12 | FR-021 | User ruling 2026-12-24: the content starts on the first whole second of the host's sample clock at or after the pre-roll slate's removal + `settleMs` (3.12 start step 12), so every take of a demo starts at the same sample |
| A-13 | FR-045 | User ruling 2026-12-25: the duration check's upper bound runs to the recorder's exit instead of the moment `q` was written, because FFmpeg reads `q` once per `-stats_period` and records until then; the lower bound and the tolerance are unchanged |

---

## Review notes

- Measurements made for this plan (2026-12-18, FFmpeg 9.1 on the dev box, synthetic `lavfi` sources only, files in the
  session scratchpad, deleted after): the `yuv444p` stream facts, `best_effort_timestamp_time` with 1 ms Matroska
  resolution, `extractplanes=y` keeping Y 235, and Y 16 / 235 / 126 for black / white / grey. No desktop was
  captured.
- Numeric defaults are the spec's proposals unless named here: the slate grid (16 × 10), CRC-16/CCITT-FALSE, marker
  0xA5, threshold 126, purity 0.98, `hostPollMs` 500, the 1 000-slot floor before `frames_dropped` may fire while
  recording, the `holdMs` range 100..5000, the PowerShell timeout 30 s. No bar of the roadmap, the Decisions log, a
  probe result or the spec is relaxed.
- Review round of 2026-12-18 (spec-coverage, contract-safety, dep-reality lenses): every major is applied (fixture
  `videoSize` 600 × 400 and the lane's pre-take size check; `encoderArgs` shared by the recorder and SC-010 with an
  exact-array gate case and A-8; the alloc case's slates through `enqueueBatch` with a `slateLog` non-vacuity check;
  SC-022's `git diff` clause moved out of the CI-run vitest gate into `check-no-kind-change.mjs`; the late `finish`
  placement, A-11; A-9 for the fixed bars; A-10 for the added FR-053 producers; Profundum's update-state seed in lane
  C9). Every minor is applied as well. Where an issue offered two routes: SC-022 uses the local script, not
  `fetch-depth: 0` (the CI checkout and its gate mirror stay unchanged); the take log is limited to what DS9 and FR-035
  allow (option (a), so no DS9 amendment), and lane C9 commits only its size, SHA-256 and line counts; `abort` with no
  take stays a refusal (A-10's FR-005 row) because with no take there is no record path to write to; a late `finish`
  moves the post-roll slate instead of being refused, so Phase 10's natural call works.
- Partly rejected: the suggestion to consider a distinct category for `compositor_failed`. FR-053's list is closed and
  is the record schema's enum; a new category would be a spec change the issue does not require. A host drawing
  failure is told apart from a recording-side miss by its evidence (the host `reason` in the failure message, in
  `slates.<slate>.hostReason` and in the take log), as A-10 states. If the user wants a separate category, it is a
  spec amendment plus one enum value and one case.
