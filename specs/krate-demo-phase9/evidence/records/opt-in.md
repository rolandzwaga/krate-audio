# Phase 9 opt-in runs (outside the gate)

Opt-in vitest files of `apps/krate-demo/tests/capture-real/` (plan.md section 7.3), run by the build agent under
D-4, ruled "yes" on 2026-12-18 (plan.md:1166, 1173; spec.md:85). They are collected only by
`vitest.capture.config.ts` (`npm run test:capture`) and never by the gate. T062 step 5 compares the SHA-256 values below
with the files at close and re-runs only a file whose hash changed.

## capture-win32

- Task: T036 (tasks.md "T036 [P] — Opt-in: the production Windows queries on the dev box"); proves R3's mitigation
  before lane C9: every embedded script of `src/capture/win32-query.ts` compiles under the real Windows PowerShell 5.1
  `Add-Type` and runs read-only (nothing recorded, moved, focused or sent).
- Date: 2026-12-19 00:34 +01:00, the dev box (Windows 11 Pro 10.0.26200, Windows PowerShell 5.1.26100.6899,
  Node v24.23.0).
- Command, from `apps/krate-demo`:
  `npm run test:capture -- tests/capture-real/capture-win32.test.ts` (log
  `F:/tmp/krate-demo-phase9/t036-capture-win32.log`), exit 0.
- Cases (all through `productionSeams.runTool`; each requires every PowerShell run it caused to exit 0 with no
  `error`, because a failed query reads like "no window"):
  1. `measureWindow` for a fresh random title (`krate-demo-no-such-window-<uuid>`) gives `{ found: false, matches: 0 }`.
  2. `notificationState` is one of the seven `QUNS_*` names, never `unknown`.
  3. `primaryOutputIndex` is a non-null integer >= 0.
  4. `listOutputs` (the fourth embedded script) lists adapter 0 with exactly one primary output, at
     `primaryOutputIndex`; every output has a positive size. (Beyond plan 7.3's three named cases: it makes "every
     embedded script compiles" true for `OUTPUTS_SCRIPT` too.)
- Last lines:

```
 Test Files  1 passed (1)
      Tests  4 passed (4)
   Start at  00:34:25
   Duration  2.66s (tests 97%, transform 2%, import 1%)
```

- Values read on the dev box at the run (a scratch call of the same production functions, not a test):
  `{"state":"QUNS_ACCEPTS_NOTIFICATIONS","index":0,"outputs":[{"index":0,"primary":true}]}`.
- SHA-256 at the run:
  - `apps/krate-demo/src/capture/win32-query.ts`: `34cafbafd44453ae1338ea85bbc81ebc21cd48239351acec7b4432e3b639b463`
  - `apps/krate-demo/tests/capture-real/capture-win32.test.ts`:
    `1852ffd255d04a595b041f2ac48e352cc3e0e0f27e8dc74c9f8b8a022b33de29`
- `win32-query.ts` needed no fix.

## capture-ffmpeg

- Task: T041 (tasks.md "T041 [P] — Opt-in: real FFmpeg without a desktop"); proves SC-010 and SC-021 (with
  `testsrc2`), R4 and R6 on the dev box (plan.md section 7.3 row `capture-ffmpeg.test.ts`, amendment A-8). No desktop
  recorded, no window opened; every file in one `os.tmpdir()` directory (`krate-demo-capture-ffmpeg-*`), removed after
  (none left after the run; `tasklist /FI "IMAGENAME eq ffmpeg.exe"` printed "No tasks" after it).
- Date: 2026-12-19 00:54 +01:00, the dev box (Windows 11 Pro 10.0.26200, Node v24.23.0,
  `ffmpeg version 9.1-full_build-www.gyan.dev`, `ffprobe version 9.1-full_build-www.gyan.dev`, both on `PATH`,
  `KRATE_DEMO_FFMPEG` unset).
- Command, from `apps/krate-demo`:
  `npm run test:capture -- tests/capture-real/capture-ffmpeg.test.ts` (log
  `F:/tmp/krate-demo-phase9/t041-capture-ffmpeg.log`), exit 0. Red first: the same command before
  `recorder-driver.ts` existed failed SC-021 only ("Cannot find module ... recorder-driver.ts"; log
  `F:/tmp/krate-demo-phase9/t041-red.log`).
- Cases:
  1. The real `locateTools` on `PATH` (an env copy without `KRATE_DEMO_FFMPEG`) finds `ffmpeg.exe` and `ffprobe.exe`,
     and `checkRecorder` through `productionSeams.runTool` accepts them (`ok: true`, both `-version` lines). (Beyond
     plan 7.3's "one case runs the real `locateTools`": it pins `checkRecorder`'s `-h filter=ddagrab` parsing on the
     installed FFmpeg before lane C9's preflight.)
  2. and 3. SC-010 at 960 x 600 and 600 x 400: 24 BGRA frames (18 `renderSlateBgra` slates with distinct tokens,
     including 0 and 0xFFFFFFFF, and every fourth a grey frame) piped to FFmpeg launched through
     `productionSeams.launchRecorder` with `['-hide_banner', '-f', 'rawvideo', '-pix_fmt', 'bgra', '-s', '<W>x<H>',
     '-r', '60', '-i', 'pipe:0', ...encoderArgs(<.mkv under the temp dir>)]`; exit 0, last report `progress=end` at
     `frame=24`; the production `MediaProbe`: `h264`, `yuv444p`, the size, `60/1`, `nb_read_frames` 24, 24
     `best_effort_timestamp_time` values each within 1 ms of i / 60 s (R4); the production `FrameSource`: 24 luma
     frames, every slate frame decodes (`findSlate`, `full`) to its token with every cell pure at (0, 0) and the frame
     size, every grey frame decodes to nothing.
  4. SC-021: `node tests/capture-real/recorder-driver.ts <.mkv>` (not detached) records `-f lavfi -i
     testsrc2=s=320x240:r=60` through the production `RecorderLauncher` and `FfmpegRecording` and prints FFmpeg's PID
     after the first frame; the case checks that PID is a live `ffmpeg.exe`, runs `taskkill /F /PID <driver>` (exit 0),
     then polls `tasklist /FI "PID eq <pid>"` every 250 ms: no process remained within 5 s, so R6 did not show on the dev box.
     The case proves the outcome SC-021 asks for, not its cause: FFmpeg's `-progress pipe:1` stdout also breaks when
     the driver dies, so this run does not tell the job object apart from a pipe-write failure.
- Last lines:

```
 Test Files  1 passed (1)
      Tests  4 passed (4)
   Start at  00:54:19
   Duration  2.21s (tests 98%, transform 2%, import 1%)
```

- SHA-256 at the run:
  - `apps/krate-demo/src/capture/seams.ts`: `952554def98939af4aac6e58b18bf6d1e0949b71104f078a7b091d048b563911`
  - `apps/krate-demo/src/capture/ffmpeg-recorder.ts`: `d020f58e54c8f410a1913c927de7fac15de98fd5f3a76352a28ec740d803ca97`
  - `apps/krate-demo/src/capture/slate.ts`: `f810046f74c6a1aa4e69c2094120d00dcf25853be406420a262cf02097f8b2b8`
  - `apps/krate-demo/src/capture/progress.ts`: `f32e52572810c926ddd68a8296c2033b7a69364a96adb2b7f0a83c9cf29f68ea`
  - `apps/krate-demo/tests/capture-real/capture-ffmpeg.test.ts`:
    `0fd16c8a32b956e8a89b5622935a2c14f6d6e66474c6060f5186d1cf7daccb8d`
  - `apps/krate-demo/tests/capture-real/recorder-driver.ts`:
    `daa7ce3210e34c0256dde2544257b80c5558e3596852ceb3e7317649aedd2e62`
- No source file needed a fix.
