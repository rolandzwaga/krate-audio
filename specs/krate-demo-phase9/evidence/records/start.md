# Phase 9 start record (T001)

Written by the main loop on 2026-12-19 from T001's measured output (build run `wf_f855be20-2ea`, T001 result in its
journal). T001 measured every item below, then stopped at its name check on the `readWav` hit. The main loop ruled
that hit harmless (tasks.md T001 step 5, commit 94d99fde) and resumed with T001 unblocked, so T001 did not run again
to write this file. Nothing below is re-measured or added.

## Phase base: 94d99fde0641214a4af7a495d4bbc4a1dd234d98

The parent of Phase 9's first build commit. T001 read HEAD as b99b7473a2f071cbad44db8698e260562dd19949
("docs(krate-demo): phase 9 spec, plan and tasks (capture controller, ddagrab)"); the only commit between it and the
base is 94d99fde, which adds the name-check ruling to `specs/krate-demo-phase9/tasks.md` (docs only).

## Starting status

```
git status --porcelain=v1 --untracked-files=all
(printed nothing)
```

Branch: feat/krate-demo.

## Rulings

- plan.md:1166: "Ruled 2026-12-18 by the user: D-1, D-2, D-3 and D-4 as recommended below".
- spec.md:79-86 records each one as recommended. D-4 is yes: the build agent may run `capture-ffmpeg.test.ts` and
  `capture-win32.test.ts` outside the gate.

## Amendments

Each bracketed term is in its row:

- A-1 FR-037 `extractplanes`: spec.md:462
- A-2 SC-003 `color_space=unknown`: spec.md:687-689
- A-3 FR-032 `removedSample`: spec.md:428-429; FR-033 `0.2.0`: spec.md:432-433
- A-4 FR-030 `InvalidParams`: spec.md:406
- A-5 roadmap Phase 10 `urn:krate-demo:capture-record:v1`: specs/Krate-demo-roadmap.md:1292-1294 (Phase 10 starts at :1282)
- A-6 FR-016 `child_process`: spec.md:334
- A-7 FR-002 `refusal` (as "refusals"): spec.md:248
- A-8 SC-010 `rawvideo`: spec.md:735-736
- A-9 FR-020 `invalid_configuration`: spec.md:351-353
- A-10 FR-053 `hostReason`: spec.md:555-560; FR-005 `no_take`: spec.md:268; FR-025 `unknown`: spec.md:388-389
- A-11 FR-021 `slateLeadMs`: spec.md:356-357

## Tools

- node v24.23.0
- Ajv 8.20.0 (required)
- `ffmpeg version 9.1-full_build-www.gyan.dev Copyright (c) 2000-2026 the FFmpeg developers`
- `ffprobe version 9.1-full_build-www.gyan.dev Copyright (c) 2007-2026 the FFmpeg developers`
- Windows PowerShell 5.1.26100.6899

## Phase tree

`build/krate-demo-probes/CMakeCache.txt` did not exist at T001 (build/ held only windows-ninja and
windows-x64-release); T003 configures the tree.

## Name check

```
grep -rnwE "SlatePattern|SlateOverlay|SlateTarget|SlateSignal|SlateRequest|RunClock" dsp plugins apps tests --include=*.h --include=*.hpp --include=*.cpp
(printed nothing, exit 1)
```

From `apps/krate-demo`, the TypeScript search of tasks.md T001 step 5 over `src tests` printed one hit:

```
tests/host-real/host-real.test.ts:317: function readWav(file: string): Wav
```

Main-loop ruling 2026-12-19 (option a, tasks.md T001 step 5): a file-local, unexported helper of an opt-in test
(only `test:host` runs it) that imports nothing from `src/capture`; TypeScript modules do not share names, so it cannot
clash with the exported `readWav` of `src/capture/wav.ts`. Accepted.

## FFmpeg n9.1 source

Tag n9.1 exists. Read:

- https://raw.githubusercontent.com/FFmpeg/FFmpeg/n9.1/libavfilter/vsrc_ddagrab.c
- https://raw.githubusercontent.com/FFmpeg/FFmpeg/n9.1/libavutil/hwcontext_d3d11va.c

PD10 holds:

- (a) vsrc_ddagrab.c:878, no device in the graph:
  `ret = av_hwdevice_ctx_create(&dda->device_ref, AV_HWDEVICE_TYPE_D3D11VA, NULL, NULL, 0);`
- (b) vsrc_ddagrab.c:195 `hr = IDXGIDevice_GetParent(dxgi_device, &IID_IDXGIAdapter, (void**)&dxgi_adapter);` and
  :203 `hr = IDXGIAdapter_EnumOutputs(dxgi_adapter, dda->output_idx, &dxgi_output);`
- (c) hwcontext_d3d11va.c `d3d11va_device_create` (:621): `adapter = -1` (:632); with device NULL and no vendor_id
  (:646-658), `pAdapter` stays NULL (:660-670), and :681 calls
  `mD3D11CreateDevice(pAdapter, pAdapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, ...)`: the device is
  created on the default adapter.

## Date

2026-12-19
