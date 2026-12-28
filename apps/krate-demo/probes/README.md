# Krate Demo probes (Phase 1)

Probe code: never shipped; Phase 5 rewrites it test-first.

These are the Phase 1 spike and its probe programs (`specs/krate-demo-phase1/`, spec, plan and tasks). They answer the
hosting questions of `specs/Krate-demo-roadmap.md` Phase 1 by measurement; the answers go to
`specs/krate-demo/probes/results.md` and the decision to `specs/krate-demo/decisions/hosting.md`. Node built-ins only:
there is no `package.json` here, and there must be no `node_modules` (the checks refuse one).

## What each probe is

| Directory | What it is |
|---|---|
| `host-spike/` | `krate_demo_host_spike`, a Windows-only C++20 VST3 host on the vendored SDK hosting classes and the editorhost platform layer; it speaks the probe JSON-RPC protocol on stdin/stdout or a local socket. `steps/` holds the step files the driver plays. |
| `driver/` | `probe-driver.mjs` (RPC client, step validation, schedule compilation, step runner), `launch-env.mjs` (redirected `APPDATA`, update-check seeding, protected-folder listings) and `run-headless.mjs` (runs every agent-run headless probe). |
| `ipc/` | `ipc-probe.mjs`: round trips, stdout containment, hang and crash containment, protocol version cases. |
| `capture/` | `obs-probe.mjs` and `obs-client.mjs` (OBS through its websocket on `127.0.0.1`), `ffmpeg-probe.mjs` and `ffmpeg-progress.mjs` (FFmpeg window capture). |
| `analysis/` | WAV, level, render-pair, image, image-pair, frames, clock, rect, PNG and video analysis used by the records. |
| `checks/` | `no-input-injection.mjs`, `spike-isolation.mjs`, `no-ai-no-network.mjs`, `check-records.mjs`; `lib/scan.mjs` is their shared file walker and comment stripper. |

## Building the spike

Only in its own tree, `build/krate-demo-probes`, configured with `-DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON` (the option is
OFF everywhere else). The configure and build commands are lane L-SPIKE in `specs/krate-demo-phase1/tasks.md`. Never
configure the probes into `build/windows-x64-release`.

## Agent lanes

Run from the repository root.

- **L-NODE-ALL**, every probe test in one command (Node runs the files in parallel):

  ```
  node --test "apps/krate-demo/probes/analysis/*.test.mjs" "apps/krate-demo/probes/checks/*.test.mjs" "apps/krate-demo/probes/driver/*.test.mjs" "apps/krate-demo/probes/capture/*.test.mjs" "apps/krate-demo/probes/ipc/*.test.mjs" "specs/krate-demo-phase1/evidence/*.test.js"
  ```

- **L-HEADLESS**, every headless probe on the spike, at most 4 jobs at a time, started detached:

  ```
  node apps/krate-demo/probes/driver/run-headless.mjs --jobs 4 > F:/tmp/krate-demo-probes/run-headless.log 2>&1
  ```

  It refuses a step file in window mode or with a `pause` step. The spike loads the plugin only by explicit path from
  the build tree, with a redirected `APPDATA`.

## Lanes run by the user

The window lanes (L1 window round trip, L2 OBS capture, L3 FFmpeg capture, L4 unattended), the timing lane L5 and the
Profundum bundle build L0 need the user, so no agent runs them. Each is a script under `specs/krate-demo-phase1/evidence/`
with its entry in `specs/krate-demo-phase1/evidence/lanes.md`; the user runs it from there.
