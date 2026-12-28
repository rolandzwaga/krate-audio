# Krate Demo Phase 10: Execution Engine, Observability and Recovery. Technical plan

**Status:** DRAFT plan for the reviewed spec. No implementation yet. Windows only (user ruling 2026-12-15).
**Date:** 2026-12-19. **Base:** `feat/krate-demo` at `aade76f88`. The only untracked path is `specs/krate-demo-phase10/`.
**Spec:** `specs/krate-demo-phase10/spec.md` (1379 lines, DS1-DS14, FR-001 to FR-077, SC-001 to SC-028). This plan follows
its decisions. Where a plan decision (PD) refines one, the PD says so and names the spec line.

**THE APPLICATION CONTAINS NO AI.** Nothing in this plan adds a model call, a speech service, an MCP server or a network
call. The engine drives the host's semantic protocol (parameter IDs, preset IDs, MIDI) and the Phase 9 capture
controller, and nothing else.

---

## 0. Reading guide and citation corrections

Every claim about existing code cites a `file:line` read for this plan at `aade76f88`. Paths are relative to
`apps/krate-demo/` unless they start with `specs/`, `tools/` or `.github/`.

The spec cites a few lines that have moved. The plan uses the lines below.

| Spec citation | Actual line(s) at `aade76f88` | Used for |
|---|---|---|
| `src/validator/gate.ts:292-297`, `:468` (`ValidatedDemo`, `isIssued`) | `src/validator/gate.ts:31-36` (`ValidatedDemo`), `:38-43` (`ValidationContext`), `:169-204` (`validateDemo`), `:207` (`isIssued`); the file has 209 lines | FR-001, SC-023 |
| `src/engine/errors.ts:5` (`EngineErrorName`) | `src/engine/errors.ts:4` | §3.12 |
| `probes/checks/no-input-injection.mjs:16-30` | `probes/checks/no-input-injection.mjs:15-30` (the `ROOTS` array; `apps/krate-demo/src` is already a root at :25) | FR-067 |
| `src/cli/validation-inputs.ts:42-55` | `:42-55` (`requireCurrentInputs`) is right; `loadValidationInputs` returns `DEFAULT_RUN_CONFIGURATION` at :111 | FR-003, FR-010 |
| demo-ci.yml "Reuse" (spec :511) and SC-017 | `.github/workflows/demo-ci.yml:106-121` lists the contract globs **explicitly**, not through `npm run test:contracts`, and so does `tools/hooks/guard-ci-gates.js:124-127`. Both need the new glob (§8). The spec's "reuse unchanged" row misses this | SC-007, SC-017 |

---

## 1. Summary

Phase 10 adds the replay. `krate-demo run <projectDir> --host <exe>` now does the following, in order:

1. Validates `demo.json` before anything starts (stage 1).
2. Takes the project lock.
3. Checks the inputs, the bundle hash and the recorder tools.
4. Opens one demo-host session.
5. Validates again with the loaded plugin's facts (stage 2).
6. Records the report, and forgets replay entries whose segment is gone.
7. Replays each segment as one take. Per attempt it: rehashes `demo.json`; resets to the baseline and verifies it; applies the entry state; resolves the run-time ramp starts off camera; opens the editor; starts the capture; uploads the schedule in pieces cut at each live `load_preset`; issues the live actions by polling; finishes the capture; reads back; closes the editor; writes the execution log; promotes and records the media.

Around that sequence the engine also owns:
- failure categories, cleanup, retries, pause and abort;
- the run record, the run event log, crash recovery and resume;
- the deterministic view of an execution log.

**New in this phase**
- `src/engine/` gains 11 modules (§3).
- `src/cli/run-command.ts` replaces `src/cli/run-gate.ts`.
- 5 contracts under `contracts/execution/`.
- 2 reference demo files with their run configurations, and a committed fixture-plugin snapshot (§3.14).
- About 13 new vitest files, plus 3 modified.
- One contract test file.
- Two lane scripts with a register.

**Unchanged:** no C++. No change to the native host, the fixture plugin or any plugin.

**Two small TypeScript additions in `src/host/`**
- `PluginInfo.tailSamples`, from FR-008.
- `HostSessionOptions.onEvent` (PD3). This one is not in the spec and is flagged as open question Q3.

---

## 2. Architecture

### 2.1 Module map

```
src/cli/main.ts ──► src/cli/run.ts ──► src/cli/run-command.ts ──► src/engine/index.ts (createExecutionEngine)
                                         │ (CliIo: stdinLines, signals)   │
                                         ▼                                ▼
                               src/engine/run-configuration.ts    src/engine/run.ts  (the run loop: gate, lock, sessions,
                               src/engine/jobs.ts (lock refusal)        │             modes, resume, forget, exit code)
                                                                        ├─► src/engine/segment.ts   (DS4 per attempt)
                                                                        │     ├─► start-values.ts  (R2, DS5 before values)
                                                                        │     ├─► pieces.ts        (PD1, PD2: pure)
                                                                        │     ├─► cleanup.ts       (FR-042)
                                                                        │     └─► execution-log.ts (builder, writer, view)
                                                                        ├─► src/engine/categories.ts (DS6, DS7: pure)
                                                                        ├─► src/engine/jobs.ts       (lock, run record, events)
                                                                        ├─► src/engine/schemas.ts    (Ajv2020, 5 schemas)
                                                                        └─► src/engine/defaults.ts   (dynamic import() of
                                                                              src/host/adapter.ts and
                                                                              src/capture/controller.ts, PD7)
```

**Imports at module load**
- `src/engine/run.ts` loads only: the validator, `src/engine/*`, `src/project/index.ts`, `src/metadata/bundle-hash.ts`, `src/cli/validation-inputs.ts`, `src/capture/configuration.ts` and `src/host/clock.ts`.
- The host adapter and the capture controller are loaded by `import()` in `src/engine/defaults.ts`, and only once stage 1 has passed (PD7).

### 2.2 Threads

| Piece | Thread |
|---|---|
| Engine, CLI, jobs, logs | Node main thread (one event loop). All engine state is mutated there, so it needs no locks |
| Stdin line reader | Node main thread (`node:readline` `'line'` events, PD13) |
| Signal handlers (`SIGINT`, `SIGBREAK`) | Node main thread (libuv delivers them as events) |
| Host: `process.stats`, `schedule.upload`, `schedule.clear`, `transport.panic`, `process.start/stop` | the host's IPC thread (`host/src/protocol.cpp:25-32`) |
| Host: `preset.load`, `param.set/get`, `state.capture/apply`, `editor.open/close` | the host's UI thread (`host/src/protocol.cpp:28-29`, :33-38) |
| Audio | the host's audio thread; the engine reaches it only through the protocol |

**Consequences**
- An abort's `schedule.clear` and `transport.panic` are answered on the IPC thread even while a `preset.load` holds the UI thread. That is what makes FR-050's 1000 ms bar possible during a slow live preset.
- Requests run concurrently over the client. Each has its own id, and the adapter reserves transition numbers before any await (`src/host/adapter.ts:465-471`).
- The IPC thread handles requests in arrival order. So an upload sent before an abort's `schedule.clear` is cleared by it.

### 2.3 Engine state machine (one run)

```
idle ─run()─► stage1 ─ok─► (dryRun? outline ─► idle)
                │fail: exit 1, nothing written
                ▼
              lock ─held─► exit 6 (lock_held), no record
                ▼
            preconditions (inputs, bundle, preflight) ─miss─► run failed, precondition_failed(...), exit 6
                ▼
            session open ─► stage2 ─fail─► shutdown, run failed (validation_failed), exit 1
                ▼
            record demo-file + validation-report ─► forget orphans ─refused─► run failed, exit 4
                ▼
            for each selected segment:  [paused? wait]  attempt loop (retries, host_failed → new session)
                ▼
            end-of-run cleanup ─► shutdown ─► run record final ─► unlock ─► exit code (5, 6, 1, 4, 0 precedence)
```

The `pause` / `continue` / `abort` operations change a single `RunControl` value (§3.4). Abort and pause also fire
FR-042 steps 1 and 2 at once (PD18).

---

## 3. Module-by-module design

### 3.1 `src/engine/index.ts` (changed)

This keeps the Phase 7 `compile` member and its R11 doc comment (`src/engine/index.ts:5-15`) and adds the operations.

```ts
import type { Clock } from '../host/clock.ts';
import type { HostAdapter, HostSessionOptions } from '../host/index.ts';           // types only
import type { CaptureController } from '../capture/index.ts';                       // types only
import type { validateDemo, ValidatedDemo } from '../validator/gate.ts';
import type { compile, CompiledDemo, CompileOptions } from './compile.ts';
import type { RunEvent } from './jobs.ts';
import type { RunRecord } from './jobs.ts';
import type { ValidationReport } from '../validator/report.ts';

export type RunMode = 'full' | 'segments' | 'resume';

/** FR-013. Never carries a ValidatedDemo or a CompiledDemo (R11, SC-023). */
export interface RunRequest {
  readonly projectDir: string;                 // absolute
  readonly hostExe: string;                    // absolute, from --host
  readonly mode: RunMode;
  readonly segmentIds?: readonly string[];     // required non-empty for 'segments'; refused with 'resume' (FR-077)
  readonly dryRun: boolean;
  readonly env: NodeJS.ProcessEnv;             // the session environment passed to openHost and TakeRequest.env (FR-023)
  readonly commandLine: readonly string[];     // written into the lock (DS10)
}

/** What `run` resolves to. Only 'ran' has a run record (FR-048: stage 1 and lock_held write none). */
export type RunResult =
  | { readonly kind: 'usage'; readonly exitCode: 2; readonly message: string }            // unknown --segment id (FR-015)
  | { readonly kind: 'stage1_failed'; readonly exitCode: 1; readonly report: ValidationReport }
  | { readonly kind: 'dry_run'; readonly exitCode: 0; readonly outline: DryRunOutline }
  | { readonly kind: 'dry_run_refused'; readonly exitCode: 6; readonly reason: 'demo_file_changed'; readonly message: string } // §3.9
  | { readonly kind: 'lock_held'; readonly exitCode: 6; readonly lockPath: string; readonly pid: number; readonly runId: string }
  | { readonly kind: 'ran'; readonly exitCode: 0 | 1 | 4 | 5 | 6; readonly record: RunRecord; readonly recordPath: string;
      readonly stage2Report?: ValidationReport };

export interface DryRunOutline {                                                    // FR-014
  readonly demoSha256: string;
  readonly segments: readonly {
    readonly id: string; readonly index: number; readonly durationMs: number; readonly durationSamples: number;
    readonly actionCount: number;
    readonly liveActions: readonly { readonly path: string; readonly type: 'load_preset'; readonly atMs: number }[];
    readonly runTimeStarts: readonly { readonly path: string; readonly parameter: string; readonly clearedBy: string }[];
    readonly markers: readonly { readonly path: string; readonly marker: string; readonly atMs: number }[];
  }[];
}

/** FR-012: every seam as data; production passes nothing. */
export interface EngineDeps {
  readonly openHost: (options: HostSessionOptions) => Promise<HostAdapter>;
  readonly createCapture: () => CaptureController | Promise<CaptureController>;
  readonly validate: typeof validateDemo;
  readonly compile: typeof compile;
  readonly clock: Clock;                                                             // src/host/clock.ts:4-10
  readonly fs: EngineFs;                                                             // §3.11
}

export interface ExecutionEngine {
  readonly component: 'engine';
  compile(validated: ValidatedDemo, options: CompileOptions): Promise<CompiledDemo>; // Phase 7, kept
  run(request: RunRequest): Promise<RunResult>;
  pause(): void;
  continue(): void;
  abort(reason: string): void;
  onEvent(listener: (event: RunEvent) => void): () => void;
}

export function createExecutionEngine(deps?: Partial<EngineDeps>): ExecutionEngine;
export { failureOutcome } from './failure.ts';
export { deterministicView, deterministicViewExclusions, compareDeterministicViews } from './execution-log.ts';
```

**Rules**
- One engine instance runs one run at a time. A second `run()` while one is active throws `EngineError('run_in_progress')`.
- `run()` with `mode: 'resume'` and a non-empty `segmentIds` throws `EngineError('invalid_request')` before stage 1. So do `mode: 'segments'` with an empty `segmentIds`, and `dryRun` with `mode: 'resume'` (FR-077, DS11).
- `pause`, `continue` and `abort` return `void`. Their effects happen on the event loop (§3.4). Called with no run active, they are no-ops; the CLI cannot call them then.
- `onEvent` listeners get every `RunEvent` in file-line order (FR-057). A listener that throws is caught, and its message is added to the run's warnings as `listener_failed`.
- **The `compile` seam cannot supply a schedule (R11, PD22).** FR-012 keeps `compile` as a seam so SC-023 can observe which `ValidatedDemo` reaches it, but `createExecutionEngine` is public, so a caller could pass a `compile` that returns a hand-built `CompiledDemo` while `openHost` and `createCapture` stay the production defaults. That would break the R11 contract `src/engine/index.ts:9-11` states and the "only this function checks the issued set" note at `src/engine/compile.ts:219-220`. So:
  - `compile.ts` gains a module-private `WeakMap<CompiledDemo, ValidatedDemo>` and an exported `compiledFrom(value: unknown): ValidatedDemo | undefined`, the pattern of `isIssued` (`src/validator/gate.ts:48`, :206-209). `compile` deep-freezes its result (a local copy of the `deepFreeze` of `src/validator/gate.ts:61-66`) and registers it before it returns.
  - `runEngine` accepts a `deps.compile` result only when `compiledFrom(result) === validated`, the very object it passed. Otherwise it throws `EngineError('invariant', 'compile seam returned a CompiledDemo that compile did not issue for this ValidatedDemo')` before any `editor.open`, `capture.start` or `schedule.upload` (non-dry run) and before the outline (dry run). The run ends as §3.9's last row.
  - The frozen result means nothing after compile can edit the schedule. `cutPieces` (§3.7) and `resolveStartValues` (§3.6) build new items and never write into the compiled forms.
  - Test spies wrap and delegate to the real `compile`, so SC-023's observation still works. SC-023 gains the case "a compile seam returning a hand-built `CompiledDemo` is refused" (§7.2).

**Defaults (production)**
- `openHost` = `defaults.openHost`, a dynamic `import('../host/adapter.ts')` followed by `openHostSession`.
- `createCapture` = `defaults.createCapture`, a dynamic `import('../capture/controller.ts')` followed by `createCaptureController()`.
- `validate` = `validateDemo`; `compile` = `compile`; `clock` = `systemClock`; `fs` = `nodeEngineFs`.

### 3.2 `src/engine/run-configuration.ts` (new, DS3, FR-009 to FR-011, FR-074)

```ts
export const RUN_CONFIGURATION_FILE = 'run-configuration.json';                     // at the project root
export interface RunConfigurationFile {
  readonly schemaVersion: 1;
  readonly process: RunConfiguration;                                                // src/validator/host-profile.ts:30
  readonly capture: CaptureConfigurationInput;                                       // src/capture/types.ts:24-31
  readonly seeds?: readonly SeedFile[];                                              // src/host/types.ts:18-23
  readonly zoomSeed?: ZoomSeedDescriptor;                                            // src/host/types.ts:24
  readonly retries: number;                                                          // 0..3, default 1
  readonly audibleWindowMs: number;                                                  // integer >= 0, default 250
}
export type RunConfigurationRead =
  | { readonly ok: true; readonly configuration: RunConfigurationFile; readonly sha256: string; readonly path: string }
  | { readonly ok: false; readonly reason: 'missing' | 'unreadable' | 'invalid'; readonly path: string;
      readonly pointer?: string; readonly message: string };
export async function readRunConfiguration(projectDir: string, fs?: EngineFs): Promise<RunConfigurationRead>;
```

**Reading order**
1. Read the bytes. ENOENT gives `missing`; any other read error gives `unreadable`.
2. Decode as fatal UTF-8 and `JSON.parse`. A failure gives `invalid` at pointer `''`.
3. Check `schemaVersion === 1` before anything else. Another value gives `invalid` at `/schemaVersion`, naming the version found (FR-069).
4. Ajv validation against `urn:krate-demo:run-configuration:v1`. The first error's `instancePath` is the pointer.
5. `resolveConfiguration(capture)` (`src/capture/configuration.ts:108-133`). This applies the capture's own range rules. Its `CaptureRefusal` names the member key, which becomes the pointer `/capture/<key>`.
6. Apply the defaults (`retries` 1, `audibleWindowMs` 250).

`sha256` is the hash of the file's raw bytes. It becomes `runConfigurationSha256` (DS3).

**No name clash in code.** `LIMITS.audibleWindowMs` (1000, `src/validator/limits.ts:11`) is a validator limit with another meaning. The engine reads only `configuration.audibleWindowMs` and never imports `LIMITS.audibleWindowMs`. The name overlap is open question Q5.

**`validate`** (FR-009, FR-010)
- `loadValidationInputs(projectDir, io, { runConfiguration })` gains an optional third argument. `validate.ts` calls `readRunConfiguration` first.
- `missing` passes `DEFAULT_RUN_CONFIGURATION` (`src/validator/host-profile.ts:33`).
- `unreadable` or `invalid` throws a `ProjectError('E_RUN_CONFIGURATION', '<path>: <pointer>: <message>')`. That error goes through `failureLine` (`src/cli/validation-inputs.ts:119-128`) and exits 1.

**`run`:** any `ok: false` is exit 2 with `krate-demo run: <path>: <reason>[ at <pointer>]: <message>`. Nothing else happens (FR-009).

### 3.3 `src/engine/jobs.ts` (new, DS10, FR-053 to FR-057, FR-070)

```ts
export const LOCK_FILE = 'execution/run.lock';
export interface RunLock { readonly schemaVersion: 1; readonly runId: string; readonly pid: number;
  readonly startedAt: string; readonly commandLine: readonly string[] }
export type LockState =
  | { readonly kind: 'none' }
  | { readonly kind: 'live'; readonly lock: RunLock; readonly path: string }
  | { readonly kind: 'stale'; readonly lock: RunLock; readonly path: string }
  | { readonly kind: 'unreadable'; readonly path: string; readonly message: string };  // treated as live (refused)

/** Shared by run, validate and metadata (PD11). Imports no host module. */
export type PidProbe = (pid: number) => 'alive' | 'gone';                          // production: processPidProbe
export const processPidProbe: PidProbe;                                           // process.kill(pid, 0): ESRCH gone, EPERM alive
export async function readLockState(projectDir: string, fs?: EngineFs, probe?: PidProbe): Promise<LockState>;
export function lockHeldLine(command: 'run' | 'validate' | 'metadata', s: Extract<LockState, { kind: 'live' | 'unreadable' }>): string;
export async function takeLock(projectDir: string, lock: RunLock, fs: EngineFs): Promise<'taken' | 'exists'>;   // open(path, 'wx')
export async function removeLock(projectDir: string, runId: string, fs: EngineFs): Promise<void>; // removes only its own

export async function recoverStale(projectDir: string, s: Extract<LockState, { kind: 'stale' }>, fs: EngineFs, clock: Clock): Promise<void>;

export class RunJournal {                       // one per run; owns run-record.json and run-events.jsonl
  constructor(projectDir: string, runId: string, fs: EngineFs, clock: Clock);
  readonly recordPath: string;                  // execution/runs/<runId>/run-record.json
  emit(event: RunEventInput): void;             // validate, append one line, deliver to listeners; ordered
  update(change: (draft: RunRecordDraft) => void): Promise<void>;   // atomic rewrite (temp file + rename), validated first
  flush(): Promise<void>;                       // waits for every queued append/rewrite
}
export function readRunRecord(text: string): RunRecord;              // version first, then schema (FR-069)
export function parseRunEvent(line: string): RunEvent;               // version first, then schema
```

**Liveness check (DS10).** A process is alive when `process.kill(pid, 0)` returns. ESRCH means stale. EPERM means a live process the caller cannot signal, so it counts as live. Signal 0 tests whether a process exists (Node v24 docs, `process.kill`). The probe is a parameter (`PidProbe`), so a vitest case can answer for a pid without a real process.

**A reused pid (DS10 :396, edge case :1280).** On Windows the check says only that some process has the pid. A pid reused by an unrelated process makes the lock look live, and the spec rules that such a lock is treated as live and that the refusal names the lock file. `lockHeldLine` therefore prints the pid, the run id, the lock path and the exact command to remove it once the user has checked that no `krate-demo run` with that pid is running:
`krate-demo <command>: precondition_failed: lock_held: <path> is held by run <runId>, pid <pid>, started <startedAt>. If no krate-demo run with pid <pid> is running, delete the lock: del "<path>"` (`del` works in both cmd and PowerShell, where it is an alias of `Remove-Item`). `engine-jobs.test.ts` covers the probe (§7.2 SC-011): ESRCH → stale and recovered; EPERM → live, exit 6; a pid the probe answers `alive` for while no run of it exists (reuse) → live, exit 6, and the line equals the pinned text with the `del` command. Why the start time is not recorded instead: Review notes, item 3.

**Recovery (FR-056)**
- `recoverStale` reads `execution/runs/<runId>/run-record.json`. When that record exists and is readable it sets `state: 'interrupted'`, `category: 'interrupted'` and `endedAt` to now.
- Every attempt whose outcome is still `running` becomes `interrupted`.
- The rewrite is atomic. A run event `run_ended` with `state: 'interrupted'` is appended to the dead run's `run-events.jsonl`.
- Then the stale lock is removed.
- A missing or unreadable record is not an error. Its absence is added to the new run's `warnings` as `recovered_lock_without_record`.

**Write ordering.** `RunJournal` serialises its writes through one promise chain, so events are appended in emit order. `update` rewrites the record with the rename pattern of `src/cli/validate.ts:32-56`, which retries a Windows EPERM/EBUSY on rename. That helper is moved to `src/engine/fs.ts` as `writeFileAtomic` and imported by both callers (PD10).

**Event delivery.** `emit` delivers to listeners synchronously in emit order, before the append is queued. So listener order equals line order (FR-057).

### 3.4 `src/engine/run.ts` (new: the run loop)

```ts
export async function runEngine(request: RunRequest, deps: EngineDeps, control: RunControl,
  listeners: Listeners): Promise<RunResult>;

export class RunControl {                                   // the pause / continue / abort state (DS8)
  state: 'running' | 'pause_requested' | 'paused' | 'abort_requested';
  abortReason?: string;
  readonly changed: () => Promise<void>;                    // resolves on the next state change
  readonly stopRequested: () => boolean;                    // state is pause_requested, paused or abort_requested
  waitWhilePaused(): Promise<'continue' | 'abort'>;         // 'continue' at once when not paused
  waitForContinue(): Promise<'continue' | 'abort'>;         // after a mid-take pause: resolves on continue() or abort()
  onAbortOrPause?: () => void;                              // armed by segment.ts for the attempt window (§3.5): fires FR-042 steps 1-2
}
```

**Order of `runEngine`.** Each step's failure and exit code are given.

1. **Request check** (FR-077): `invalid_request` is thrown before anything is read.
2. **Run configuration** (§3.2). The CLI reads it before calling `run` and passes nothing. The engine reads it again itself, so a direct API caller gets the same refusal. In the CLI path the file is read twice; both reads are cheap and the second hash is the one used.
3. **Stage 1** (FR-002):
   - `loadValidationInputs(projectDir, io, { runConfiguration: cfg.process })` (`src/cli/validation-inputs.ts:80-113`) gives `{pm, demoBytes, context}`.
   - `deps.validate(demoBytes, context)` gives `{report, validated?}`.
   - Invalid: `{kind: 'stage1_failed', exitCode: 1}`. 0 writes, 0 spawns.
   - The demo bytes come from `loadValidationInputs`. That is the only read of `demo.json` before compile (FR-007).
4. **Segment ids** (FR-015): every `segmentIds` entry must be a segment id of the stage-1 file. Otherwise `{kind: 'usage', exitCode: 2}`.
5. **Dry run** (FR-014):
   - `deps.compile(stage1Validated, {demoFilePath, sampleRate, blockSize})`, then the outline.
   - No lock, no spawn, no write. `compile` reads the file once to check its hash (`src/engine/compile.ts:236-247`); that read is allowed (FR-007).
   - `compile` throwing `EngineError('demo_file_changed')` (the file was edited after stage 1, `src/engine/compile.ts:238-246`) gives `{kind: 'dry_run_refused', exitCode: 6, reason: 'demo_file_changed'}`: FR-062's code 6 is "ended by `precondition_failed`, whatever the reason and whenever it was raised". Nothing is written. The result is refused by the R11 guard (§3.1) when `compiledFrom(result)` is not the stage-1 object.
6. **Lock** (FR-053, FR-056):
   - `readLockState`: `live` or `unreadable` gives `lock_held`, exit 6, no record. `stale` runs `recoverStale` and continues.
   - `takeLock` with `'wx'` (fs flags doc: "fails if the path exists"). `exists` (a race) gives `lock_held`.
   - From here, every exit path goes through `finally { journal.flush(); removeLock() }`.
7. **Run record created**: `state: 'running'`, then the `run_started` event.
8. **Preconditions** (FR-003), each a run-ending `precondition_failed(<reason>)`, exit 6:
   - `requireCurrentInputs(pm)` (`src/cli/validation-inputs.ts:42-55`) gives `input_not_current`.
   - `bundleSha256(bundlePath)` (`src/metadata/bundle-hash.ts:43`) compared with `readPluginBuild(...).bundleSha256` (`src/cli/validation-inputs.ts:57-77`). A difference gives `plugin_build_changed`; a missing bundle gives `bundle_missing`.
   - `capture = await deps.createCapture()`, then `capture.preflight(env)` (`src/capture/index.ts:11`). `ok: false` gives `recorder_unavailable`. Its `warnings` (notifications) go into the run warnings (FR-029).
9. **Session open** (§3.5 `openSession`). A failure to open (any rejection of `deps.openHost`) gives `precondition_failed(host_start_failed)`, exit 6.
10. **Stage 2** (FR-004, FR-008):
    - `deps.validate(demoBytes, {...context, pluginFacts: {buses, tailSamples}})`, using `pluginInfo()` with the new `tailSamples`.
    - Invalid: `host.shutdown()`, the run is `failed` with `validation_failed`, exit 1. No `process.start`, `editor.open` or capture call has been made.
    - Valid: `deps.compile(stage2Validated, …)`. This is the only `compile` call of a non-dry run (SC-023). Its result passes the R11 guard (§3.1) or the run ends as §3.9's last row.
    - `compile` throwing `EngineError('demo_file_changed')` (an edit during stage 2 or the session open reaches `compile`'s read first, `src/engine/compile.ts:236-246`): `host.shutdown()`, the run is `failed` with `precondition_failed(demo_file_changed)` at `/`, exit 6, every selected segment `not_run`, no `editor.open` or capture call. Any other `EngineError` from `compile` (`not_validated`, `run_configuration_changed`) cannot happen with the engine's own arguments; it is an engine defect and ends the run as §3.9's last row (Q1).
11. **Record** (FR-005, DS13): `recordValidation(pm, report)`, extracted from `src/cli/validate.ts:75-118` steps (4)-(6) (PD10). That is `demo-file`, then `validation/validation-report.json` written atomically, then `validation-report`. Then the `gate_passed` event.
12. **Forget orphans** (FR-070):
    - Collect every manifest entry of kinds `execution-log`, `screen-recording` and `plugin-audio` whose key is not a stage-2 segment id. `pm.forget({kind, key})` (`src/project/index.ts:70`) each, in kind-then-key order.
    - Each one goes to `forgotten[]` and a `forgotten` field of the `gate_passed` event. A refusal gives `artifact_write_failed` for the run, exit 4.
    - This applies to the full, segment and resume modes alike.
13. **Selection:**
    - `full` takes every segment in file order.
    - `segments` takes the named ids, in file order.
    - `resume` (FR-055) takes each segment unless all three replay kinds are `current` in `pm.status()` and the recorded `execution/segments/<id>/execution-log.json` names this run's `demoSha256` and `runConfigurationSha256`. That log is read by `readExecutionLog`; one that cannot be read means "run it". The other segments are `kept`.
14. **Segments.** For each selected segment `i`:
    - `await control.waitWhilePaused()`. `'abort'` leaves the remaining segments `not_run` and ends the run `aborted`.
    - `runSegmentWithRetries(i)` (§3.5). The FR-006 rehash is not done here: it is step 0 of every attempt (§3.5), so a retry, the attempt after a `host_failed` and the attempt that `continue` starts after a pause each rehash before their take.
    - A run-ending category (`precondition_failed`, `aborted`) stops the loop. All others continue (FR-016).
15. **End-of-run cleanup** (FR-042, "at the end of every run"):
    - Alive session: `cleanupAttempt` (§3.8) with no take and no editor open, its record stored as `hostSessions[].cleanup`, then `host.shutdown()`, which panics first (`src/host/adapter.ts:386-397`), and its `HostOutcome.record` is embedded in `hostSessions[]`.
    - Ended session: `shutdown()` sends nothing and returns the outcome it already has (`src/host/adapter.ts:395`).
16. **Final state and exit code** (FR-048, FR-062): §3.9 `runExitCode`. The record's final `state`, then `run_ended`, then `flush`, then `removeLock`.

**Entering the run loop.** `abort(reason)` sets `abort_requested` and calls `control.onAbortOrPause?.()`. The hook is armed for the whole attempt window, from step 1 of `runAttempt` until `capture.finish` has resolved (§3.5 step 12), so it is armed while `openEditor` and `capture.start` are pending. Outside that window (between segments, during stage 2, while paused) it is unset: no loop runs and nothing is scheduled, so there is nothing to clear. The engine also sees the request at its next check: `control.stopRequested()` is read before every upload, every live call and every promotion step (§3.5), and in the take poll. The attempt remembers that its hook fired, so a `continue` that arrives before that check does not undo the pause: the take has already been ended, the attempt ends `paused`, and the segment runs again (FR-075).

### 3.5 `src/engine/segment.ts` (new: DS4, one attempt)

```ts
export interface SessionHandle {
  readonly number: number;                        // 1-based in the run (hostSessions[] index + 1)
  readonly host: HostAdapter;
  readonly recordDir: string; readonly workDir: string;   // execution/runs/<runId>/host-sessions/<n>/{record,work}
  readonly baseline: StateBlob; readonly baselineSha256: string;
  readonly ready: HostEvent & { method: 'host.ready' } | null;   // PD3
  ended: boolean;
}
export async function openSession(ctx: RunContext): Promise<SessionHandle>;

export interface AttemptResult {
  readonly attemptId: string; readonly attempt: number; readonly countsAsRetry: boolean;
  readonly outcome: 'completed' | 'failed' | 'aborted' | 'paused';
  readonly failure?: SegmentFailure;              // §3.9
  readonly log: ExecutionLog | null;              // null only when the log itself could not be written
  readonly sessionEnded: boolean;                 // the caller opens a new session before the next attempt
  readonly warnings: readonly Warning[];
}
export async function runAttempt(ctx: RunContext, session: SessionHandle, seg: CompiledSegment,
  attemptId: string, attempt: number): Promise<AttemptResult>;
export async function runSegmentWithRetries(ctx: RunContext, segIndex: number): Promise<SegmentRunResult>;
```

**`openSession`**
1. The bundle check is repeated for every session after the first (FR-044).
2. `deps.openHost({hostExe, modulePath, classId, parameterMap, presetMap, seeds, zoomSeed, recordDir, workDir, env, onEvent, clock})`:
   - `parameterMap` and `presetMap` come from `adapterMaps(snapshot)` (`src/metadata/views.ts:24`);
   - `seeds` and `zoomSeed` are copied from the run configuration (FR-011);
   - `onEvent` is the PD3 addition.
3. `baseline = await host.captureState()`. This runs right after open, so it equals the adapter's own baseline (`src/host/adapter.ts:248`).
4. `baselineSha256 = stateSha256(baseline)`, where `stateSha256(b) = sha256(b.component.sha256 + '\n' + b.controller.sha256)` and the parts are `src/host/types.ts:145-146`.
5. `hostSessions[]` gains `{number, recordDir}`, then the `host_started` event.

**`runAttempt`.** The DS4 steps, each tagged with its FR.

0. **Rehash** (FR-006, DS2 "before each take"): `sha256(await deps.fs.readFile(demoFilePath))` against `compiled.demoSha256`. This is the first step of **every** attempt: the first, a retry, the attempt on a new session after `host_failed`, and the attempt `continue` starts after a mid-take pause. A difference returns `{outcome: 'failed', failure: precondition_failed(demo_file_changed) at /segments/<i>}` before the attempt directory, `segment_started` or any host call. No attempt is recorded for it. The caller ends the run (run-ending, exit 6); this segment and every later one are `not_run` (an earlier failed or aborted attempt of this segment stays listed under its `attempts`), and no further take starts.
1. **Attempt directory** (FR-058): `execution/segments/<id>/attempts/<attemptId>/` is created with `mkdir -p`. The four paths are `screen-recording.mkv`, `plugin-audio.wav`, `capture-record.json` and `capture-log.jsonl`, all absolute, distinct and inside an existing folder (`src/capture/controller.ts:183-203`). Then `segment_started`. **`control.onAbortOrPause` is armed here** (PD18): from now until step 12 has resolved, `abort()` / `pause()` call `fireClearAndPanic` synchronously, and, once step 8 has called `capture.start`, `capture.abort(reason)` too (§3.8). After every await of steps 2 to 6, `control.stopRequested()` is checked; a request leads to §3.8 cleanup with no take.
2. **Loop stopped** (DS4 step 2): `stats()`, and when `processing`, `stop()`. A take never leaves the loop running (`src/capture/controller.ts:304-344`), so normally nothing is sent.
3. **Reset** (FR-019): `resetToKnownState()`, then `captureState()`. A hash other than `baselineSha256` gives `entry_state_failed` at `/segments/<i>`.
4. **Entry** (FR-020, FR-021):
   - `loadPreset(entry.presetId)` when present; a rejection gives `entry_state_failed` at `/segments/<i>/entry/presetId`.
   - Then each `setParameter(id, v)` in listed order; a rejection gives `.../entry/parameters/<k>`.
   - `entryState = captureState()` flushes the queued sets (Phase 5 FR-143/144).
   - The log gets `entry.state = {sha256: stateSha256(entryState), component, controller}`. This is a refinement of the spec's `{sha256, base64}`: the blob has two parts, `src/host/types.ts:145-146`.
   - Then `entry_applied`.
5. **Run-time starts and before-values** (FR-022, DS5): `resolveStartValues(...)` (§3.6). It ends in the verified reset plus entry again, and must reach the same entry hash. A different hash gives `entry_state_failed` at `/segments/<i>`.
6. **Pieces** (FR-024): `cutPieces(seg, startValues)` (§3.7) gives `Piece[]`.
7. **Editor** (FR-071): `presentation.openEditor('Krate Demo ' + attemptId)`.
   - A `HostAdapterError` gives `editor_unavailable(open)`.
   - A `host_hung`, `host_crashed` or `host_aborted` rejection gives `host_failed(<outcome>)`, with the outcome taken from `host.shutdown()`'s `HostOutcome`.
8. **Capture start** (FR-023):
   - `capture.start({takeId: attemptId, host, editorTitle, process: {...cfg.process, pacing: 'realtime'}, env: request.env, paths, configuration: cfg.capture})`. The capture controller configures the host and starts the loop itself (`src/capture/controller.ts:454`, :468).
   - `CaptureTakeFailed(record)` is classified by `record.category` (§3.9). `CaptureRefusal` is an engine defect: `engine_defect` after the FR-042 cleanup and `host.abort()`, never retried (Q1, ruled 2026-12-19).
   - An abort or pause while `start` is pending: the armed hook has already sent `schedule.clear` and `transport.panic` and called `capture.abort(reason)`, which the controller accepts in the `starting` state (`src/capture/controller.ts:346-354`, `t.state === 'starting' ? 'start' : 'recording'`). `start` then settles as an `aborted` record (§3.9 row `aborted`). The engine goes to §3.8 cleanup and uploads nothing.
   - Then `take_started` with the `TakeStarted` fields.
9. **Piece 0** (FR-024): when `control.stopRequested()` is false, `uploadSchedule(piece0.items, {atSample: contentStartSample + piece0.baseSamples})`. `baseSamples` is 0 for piece 0, and piece 0 is uploaded even when it is empty. When a stop was requested, the upload is not sent (`uploads[0].result = 'not_sent'`) and §3.8 cleanup runs.
10. **Take poll** (FR-025): `stats()` is asked for every 5 ms, waited for with `waitUntil` (`src/host/clock.ts`; PD4 as amended 2026-12-25), also while an earlier answer or an upload is still to come (`TakePoll`); a loop takes the newest answer. A take the capture ended by itself (`capture.status().state` `failed`: the recorder exited, the window closed) is seen at the next tick; the take's record, read through `capture.abort`, names the failure (FR-045). Each answer:
    - checks `control`: abort or pause leads to §3.8 cleanup;
    - gives `loop = Number(stats.samples)`;
    - for the next live action `L` with `target = contentStartSample + L.sample`, when `loop >= target`:
      - **late:** `(loop - target) * 1000 / sr > 50` makes `L` `action_failed` (late). `loadPreset` is not sent;
      - otherwise, issue: `loadPreset(L.presetId)` without awaiting in the poll, after a last `control.stopRequested()` check in the same synchronous turn. Its resolution is captured.
    - when the issued `loadPreset` has resolved, the next tick's `stats()` sample is the **completion sample**:
      - more than `LIMITS.settleMs` (300, `src/validator/limits.ts:11`) after `target` gives `action_failed` (not completed);
      - a rejection gives `action_failed` (a refusal such as `preset_refused`), unless it is a host-end error, which gives `host_failed`;
      - otherwise, when `control.stopRequested()` is false, upload piece k+1 at `contentStartSample + piece.baseSamples`. A `HostAdapterError('schedule_in_past')` gives `action_failed`.
    - when no live action remains and `loop >= contentStartSample + seg.durationSamples`, leave the loop.
    - each live action's `live` sub-object holds `{issueSample, issuedAt, completedAt, completionSample, latenessMs}` (FR-025). A late action that was not issued holds `{latenessMs}` only, with `latenessMs > 50`.
11. **Markers** (FR-026, PD5): every `capture_marker` is delayable (Phase 7 DS8, `specs/krate-demo-phase7/spec.md:292`; `authoring/FORMAT.md:664` "delayable: takes effect at the later of its cursor time and the completion of the must-complete action before it"). For every marker, `effectiveSample = max(contentStartSample + m.sample, C)`, where `C` is the completion sample of the last must-complete live action before the marker in file order; a marker with no such action keeps `contentStartSample + m.sample`. The compiled `holdable` flag (`src/engine/compile.ts:42`, from `src/validator/timeline.ts:208-211`) is a different property (DS10 of Phase 7: no note sounding, no transition running, no must-complete action settling) and is **not** a condition here: a marker that a live action can delay lies inside that action's settle window and so is never `holdable`, and a `holdable` condition would make the delay rule dead code. The log keeps the compiled content-relative `sample`. `live = {effectiveSample, delayedBy}` holds the run-variable part, and `TakeContent.markers[k].sample` is `effectiveSample`.
12. **Finish** (FR-026, DS9): `capture.finish({contentEndSample, markers, audibleIntervals, visibleChanges: []})`.
    - `audibleIntervals` come from `audibleIntervals(seg.midi, cfg.audibleWindowMs)` (§3.7).
    - The controller places the post-roll slate, then clears the schedule, panics and stops the loop (`src/capture/controller.ts` `finish`, `#releaseAll`).
    - Then `take_finished` with `{outcome, category}`. **`control.onAbortOrPause` is disarmed** once `finish` has resolved: the loop is stopped and the recorder has ended.
13. **Readbacks** (DS5, FR-032): only when the record is `completed` and `control.stopRequested()` is false. `getParameterDisplay(p)` for every parameter whose last change in the segment is a transition, attached as `after.readback` to that transition.
14. **Close editor** (FR-071): `presentation.closeEditor()`.
    - A rejection after a completed take adds the warning `editor_unavailable(close)`, keeps the attempt `completed` and marks the session for abort after promotion.
    - In cleanup it is a failed step (FR-042).
15. **Completion check** (FR-027): the record is `completed` and every action `ok`. Then, **before any target is touched**, the attempt directory's video and WAV are hashed and compared with `record.files.video.sha256` and `.wav.sha256`. A difference is `artifact_write_failed` and nothing is renamed or recorded.
16. **Write and promote, all or nothing** (FR-036, FR-059, DS1, DS13, PD21). An abort or pause requested before this step makes the attempt `aborted`: nothing is promoted or recorded (FR-052). Otherwise:
    1. The log is validated and written to the attempt directory.
    2. **Back up** each target that exists: `media/segments/<id>/screen-recording.mkv`, `.../plugin-audio.wav` and `execution/segments/<id>/execution-log.json` are each renamed to `<target>.prev-<attemptId>`, and the earlier manifest entries of the three kinds for this key are kept in memory (`pm.entries()`, `src/project/index.ts:68`).
    3. **Move in:** rename the video, rename the WAV, hash both promoted files against the record (FR-027's literal clause; a same-volume rename moves the bytes that step 15 hashed), write the log to `execution/segments/<id>/execution-log.json` with `writeFileAtomic`.
    4. **Record**, media first (DS13): `pm.record` `screen-recording`, then `plugin-audio`, then `execution-log`.
    5. **Commit:** remove the three backups.
    - **Rollback.** Any failure in 2 to 4 (a second rename that throws EBUSY because a player holds `plugin-audio.wav`, a hash difference, a log write error, any `pm.record` throw) undoes what was done, in reverse: each moved-in file is moved back to the attempt directory, each backup is renamed back to its target, and each kind already recorded in this promotion is recorded again from the restored file (`pm.record` hashes the file on disk, so the manifest gets the earlier hash back) or forgotten when it had no earlier entry. Then the attempt is `artifact_write_failed`. So the earlier triple's bytes and manifest hashes are as they were (DS1 "A failed attempt promotes and records nothing", FR-059).
    - A rollback step that itself fails is logged as the warning `promotion_rollback_failed` naming the path, in the attempt log, the run record and the report. The segment's entries then read `modified` or `missing` in `pm.status()`, so `--resume` re-runs the segment (FR-055) and nothing claims the triple is current.
    - Then `segment_ended`.

**Run-time starts and the take.** No `param.get` is sent during a take. Step 13 runs after `capture.finish` has stopped the loop (SC-009).

**`runSegmentWithRetries`** (FR-044 to FR-046, FR-075)

```ts
let retriesUsed = 0;
for (let n = 1; ; n++) {
  const session = ctx.session?.ended === false ? ctx.session : await openSession(ctx);   // DS4 step 1
  const r = await runAttempt(ctx, session, seg, attemptIdOf(ctx.runId, seg.index, n), n);   // step 0 rehashes
  if (r.sessionEnded) ctx.session = null;
  if (r.outcome === 'paused') {                                             // FR-075: no retry used
    if (await ctx.control.waitForContinue() === 'abort') return abortedWhilePaused(r);   // DS8: run ends aborted, exit 5
    continue;                                                               // the next attempt rehashes first (step 0)
  }
  if (r.outcome !== 'failed') return r;
  if (isRunEnding(r.failure)) return r;                                     // precondition_failed, incl. demo_file_changed
  const cls = retryClassOf(r.failure);                                     // §3.9
  if (cls !== 'retried' || retriesUsed >= ctx.cfg.retries) return r;
  retriesUsed++; ctx.journal.emit({type: 'retry_scheduled', ...});
}
```

`waitForContinue()` resolves `'continue'` on `continue()` and `'abort'` on `abort()`. `abortedWhilePaused` returns a segment result with outcome `aborted` and no new attempt: the paused attempt is already listed as `paused` (its take ended `aborted`, nothing promoted), no further `capture.start` is called, and the run ends `aborted`, exit 5, with the lock removed (DS8, FR-052).

**Attempt ids (PD6).** `attemptId = <runId>-<segIndex>-<n>`, with `runId = <yyyymmddThhmmssZ>-<4 hex>`. The longest form is `20261219T120000Z-ab12-99-99`, 27 characters. That fits the capture's `TAKE_ID` pattern `^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$` (`src/capture/types.ts:33`).

### 3.6 `src/engine/start-values.ts` (new: R2 and DS5 "before")

```ts
export interface StartValue {
  readonly transitionIndex: number;          // index into seg.transitions
  readonly parameter: string;
  readonly clearedBy: string;                // the clearing action's path, or 'entry'
  readonly value: number; readonly valueString: string;
}
export interface BeforeValue { readonly value: number; readonly valueString: string; readonly source: 'read_stopped' | 'derived' }
export interface StartValuesResult {
  readonly starts: readonly StartValue[];                       // → log runTimeStarts[]
  readonly before: ReadonlyMap<number, BeforeValue>;            // per transition index
  readonly reads: number;                                       // param.get count (all before the take)
}
export async function resolveStartValues(host: HostAdapter, seg: CompiledSegment, entry: EntryApplier,
  baselineSha256: string): Promise<StartValuesResult>;
```

**One pass per span (PD17).** `seg.spans` holds the span start indices into `seg.transitions` (`src/engine/compile.ts:40-41`).

Span 0 (entry-cleared), in the state after the entry:
- for every transition `t` in span 0 that is the first change of its parameter in the segment, `getParameterDisplay(t.parameter)` gives `before` with `read_stopped`;
- a `fromAtRunTime` transition also takes its `from` and `StartValue{clearedBy: 'entry'}` from that read;
- a later transition of the same parameter gets `before` = the earlier transition's `restsAt`, with `derived`.

Span `s` ≥ 1, opened by the clearing action `C` (a `load_preset` live action, or an instant set of a non-automatable parameter):
1. Reset and verify, then entry.
2. **One walk in file order** over the actions before `C` (by action index `j`, as §3.7 parses it), applying each in turn:
   - a transition (immediate, ramp, sweep, or a `together` member): its **resting value**, `setParameter(p, restsAt)`;
   - an earlier clearing action: a `loadPreset(presetId)` for a live `load_preset`, or `setParameter(p, value)` for a non-automatable instant set.

   Actions that change no parameter (MIDI, waits, markers) are skipped. Two passes (all resting values first, then all clearing actions) would be wrong: with `load_preset A` at `j = 0`, a set of `X` at `j = 1` and a non-automatable set `M` at `j = 2` that opens a span with a run-time ramp of `Y`, the take loads A, then sets X, then sets M, while a resting-values-first pass would set X and then let A overwrite it, so `Y`'s start would be read from a state the take never has.
3. Apply `C` itself, then flush with `captureState()`.
4. Read the span's first-change parameters, as for span 0.

DS4 step 5's state just before `C` is the entry state plus every earlier transition's resting value and every earlier clearing action, applied in the order the take applies them, which is file order. `transition_crosses_state_change` (Phase 7 DS6) guarantees that no transition runs across `C`. So this state equals the take's state at `C`, apart from the run-variable timing of the live load, which DS14 confines to silence. `engine-segment.test.ts` `start values with two clearing actions` pins it (§7.3 FR-022).

**`clearedBy`** is the last of `CompiledSegment.clears` (the validator's clearing actions, copied by `compile`) before the ramp in file order, else `'entry'`. The log and the dry-run outline take it from the same function (`clearingActionOf`). It was first derived from the span's opening transition, which gave `'entry'` for a non-automatable set in a segment with entry parameters (compliance fix 2026-12-25).

After the last span the plugin is reset and verified, and the entry is applied again. Its `captureState()` hash must equal the entry hash of step 4 (§3.5); otherwise `entry_state_failed`.

**Where `restsAt` comes from.** `restsAt` per transition comes from the compiled forms, with the rule of `src/validator/timeline.ts:33-40` and :153: an immediate's `value`, a ramp's `to`, and for a sweep `to` when `halfCycles` is odd, `from` when it is even. `start-values.ts` holds `restingValue(form)`. A vitest case compares it with `resolveSegment(...).transitions[k].restsAt` for every transition of the three R2 fixture segments, so the two cannot drift.

### 3.7 `src/engine/pieces.ts` (new: pure, PD1, PD2, DS9)

```ts
export interface Piece {
  readonly index: number;
  readonly afterLiveAction: string | null;        // the live action's path this piece waits for (null for piece 0)
  readonly actionPaths: readonly string[];        // the actions whose items it carries, file order
  readonly baseMs: number;                        // B: 0 for piece 0
  readonly baseSamples: number;                   // B * sr / 1000, an exact integer
  readonly items: readonly ScheduleItem[];        // forms with atMs rebased by -B; every ramp has `from`
  readonly transitionPaths: readonly string[];    // one per transition the adapter will number, in upload order (PD2)
}
export function cutPieces(seg: CompiledSegment, starts: readonly StartValue[], sampleRate: number): readonly Piece[];
export function gridMs(sampleRate: number): number;              // 1000 / gcd(sampleRate, 1000)
export function audibleIntervals(seg: CompiledSegment, contentStartSample: number, sampleRate: number,
  audibleWindowMs: number): readonly { startSample: number; endSample: number }[];
```

**Cutting (DS4 step 5).**
- The action index `j` of every compiled transition and MIDI form is parsed from its `path` (`/segments/<i>/actions/<j>`, `src/engine/failure.ts:19`).
- With live actions at indices `L0 < L1 < …`, piece 0 holds `j < L0` and piece k+1 holds `Lk < j < Lk+1`.
- An action's items stay in its piece even when they sound later.

**Rebasing (PD1).**
- `B` for piece k ≥ 1 is the largest multiple of `gridMs(sr)` that is ≤ the earliest `atMs` among its items. `gridMs` is 1 ms at 48 kHz and 10 ms at 44.1 kHz.
- Every form's `atMs` (and a MIDI form's start) becomes `atMs - B`.
- Why the samples are equal:
  - the adapter turns ms into samples as `Math.round(ms * sr / 1000)` (`src/host/transitions.ts:21-24`; MIDI rounds each event once, `src/host/midi.ts:74-75`);
  - ramp points are offsets from the ramp's start (`src/host/transitions.ts:35-49`);
  - `B * sr / 1000` is an integer;
  - every demo-file time is an integer ms (`contracts/demo-file/demo-file.schema.json`).
  - So `atSample + round((atMs - B)·sr/1000) = contentStart + round(atMs·sr/1000)` for every item. SC-009 and SC-025 assert it item by item against one whole upload.
- **Slack lost:** at 44.1 kHz up to 9 ms between the live action's completion and the next piece's base (open question Q4).

**Transition mapping (PD2).**
- `uploadSchedule` numbers the transitions of one call consecutively from a session-wide counter (`src/host/adapter.ts:327-329`, :465-471). One transition per immediate, ramp or sweep, and one per `together` member (`src/host/transitions.ts:100-103`).
- `UploadSummary.transitions` lists them (`src/host/types.ts:137-143`).
- So the k-th transition path of a piece maps to `summary.transitions[k]`. The engine asserts `summary.transitions.length === piece.transitionPaths.length`. A mismatch is an engine invariant defect (open question Q1).
- `confirmed` is true when a `schedule.applied` of the take lists that number in `completedTransitions` (`src/host/types.ts:265`).

**Ramp starts.** Every `fromAtRunTime` transition has `from` set from `starts` before cutting. `cutPieces` throws `RangeError` when a ramp still lacks `from`, so the adapter never needs `current()` (`src/host/transitions.ts:144`), which would be a `param.get` during the take.

**Audible intervals (DS9, FR-074).**
- For every note-on in `seg.midi`, expanded with `expandMidi` (`src/host/midi.ts`) in content-relative samples: `[on, min(off, on + round(W·sr/1000)))`.
- Clipped to `[0, durationSamples)` and shifted by `contentStartSample`.
- Empty when `W = 0`.
- Zero-length intervals are dropped.

### 3.8 `src/engine/cleanup.ts` (new, FR-042, FR-043, FR-050, FR-051)

```ts
export type CleanupStepName = 'scheduleCleared' | 'notesReleased' | 'captureStopped' | 'processStopped'
  | 'editorClosed' | 'stateReset';
export interface CleanupStepResult { readonly result: 'ok' | 'failed' | 'skipped' | 'not_applicable';
  readonly at: string | null; readonly detail?: string }
export type CleanupRecord = Readonly<Record<CleanupStepName, CleanupStepResult>> & { readonly presentationReset: 'not_applicable' };

export function fireClearAndPanic(host: HostAdapter, clock: Clock): Promise<{ cleared: CleanupStepResult; released: CleanupStepResult }>;
export async function cleanupAttempt(ctx: RunContext, session: SessionHandle, take: TakeHandle | null,
  early: Promise<{ cleared; released }> | null, reason: string): Promise<{ record: CleanupRecord; sessionEnded: boolean }>;
```

**Order and timing.**
- `fireClearAndPanic` sends `clearSchedule()` and then `panic()` without waiting for the first reply. Both are IPC-thread requests (`host/src/protocol.cpp:31-32`), answered in order.
- `control.onAbortOrPause` calls it synchronously from `abort()` / `pause()`. That puts both requests on the wire in the same event-loop turn, which is how FR-050's 1000 ms bar is met even when the engine is inside a long await such as `capture.start`. The hook is armed from `runAttempt` step 1 until `capture.finish` has resolved (step 12), so it covers `openEditor` and a pending `capture.start` (up to `startTimeoutMs`). Once step 8 has called `capture.start`, the hook also calls `capture.abort(reason)` (a `CaptureRefusal('no_take')` is caught: no take to end), which the controller accepts in the `starting` state (`src/capture/controller.ts:346-354`) and which ends the recorder and the loop the controller has started (`src/capture/controller.ts:466-468`).
- FR-050's second clause, "no new action, upload or live call", is held by the `control.stopRequested()` check that precedes every `uploadSchedule`, every `loadPreset` and every readback (§3.5 steps 9, 10, 13). The check and the send are in one synchronous turn, so no request is sent after the hook has fired.
- `cleanupAttempt` then:
  - awaits those two;
  - calls `capture.abort(reason)` when the controller's `status().state` is not idle. It returns the existing completion when one exists (`src/capture/controller.ts:346-354`), and this stops the recorder and the loop;
  - calls `stop()` when `stats().processing`;
  - calls `closeEditor()` when the engine opened it and has not closed it;
  - calls `resetToKnownState()` and verifies it by hash.
- Each step gets a wall time and a result.
- The first failed step aborts the session (`host.abort(reason)`, outcome `killed`, `src/host/adapter.ts:400-407`). The remaining steps are `skipped`.

**A take that the capture ends itself** (compliance fix 2026-12-25, SC-004). The controller stops the loop before the engine sees the failure, so it sends `clearSchedule()` and then `panic()` before every stop that it decides on (`#releaseAll`: a detected failure, and `finish`). In `capture.abort` it only panics, because the engine has cleared the schedule before that call.

**After `host_failed`.** Steps 1, 2, 4, 5 and 6 are `not_applicable`. Step 3 runs, because `capture.abort` ends the recorder. The session's `HostOutcome` comes from `host.shutdown()`, which returns the recorded outcome without sending anything (`src/host/adapter.ts:386-397`, :112-131).

**Invariant (FR-043).** When `cleanupAttempt` returns, either `sessionEnded` is true, or the last three steps were `ok` and the reset hash matched.

**Timing (FR-051).** The recorder quit and the loop stop happen inside `capture.abort`. That is bounded by the controller's `quitGraceMs` (default 15000, `src/capture/configuration.ts:36`), and the engine adds no waits. Their wall times are logged from the capture events (`CaptureEvent` `state`) and from the `stop` `host.log` event.

### 3.9 `src/engine/categories.ts` (new: pure, DS6, DS7, FR-039, FR-072)

```ts
export type ConfigurationCategory = 'recorder_unavailable' | 'host_not_realtime' | 'size_mismatch'
  | 'window_off_output' | 'settle_too_short' | 'slate_unsupported';
export type PreconditionReason = 'input_not_current' | 'plugin_build_changed' | 'bundle_missing' | 'host_start_failed'
  | 'lock_held' | 'demo_file_changed' | ConfigurationCategory;
export type HostFailedReason = 'crashed' | 'hung' | 'killed';
export type RunCategory = 'validation_failed' | 'precondition_failed' | 'entry_state_failed' | 'action_failed'
  | 'capture_failed' | 'host_failed' | 'editor_unavailable' | 'artifact_write_failed' | 'engine_defect' | 'aborted'
  | 'interrupted';
export type SegmentFailure =
  | { readonly category: 'precondition_failed'; readonly reason: PreconditionReason; readonly path: string; readonly message: string }
  | { readonly category: 'capture_failed'; readonly reason: Exclude<FailureCategory, ConfigurationCategory | 'host_failed' | 'aborted'>; ... }
  | { readonly category: 'host_failed'; readonly reason: HostFailedReason; ... }
  | { readonly category: 'editor_unavailable'; readonly reason: 'open' | 'close'; ... }
  | { readonly category: 'entry_state_failed' | 'action_failed' | 'artifact_write_failed' | 'aborted'; ... };

export type RetryClass = 'retried' | 'never_retried' | 'configuration' | 'mapped';
export const CAPTURE_CATEGORY_CLASS: { readonly [K in FailureCategory]: RetryClass } = { /* 26 entries */ };
export function classifyCaptureCategory(c: FailureCategory, hostOutcome: () => HostFailedReason): SegmentFailure;
export function classifyHostOutcome(o: HostSessionOutcome): HostFailedReason;   // crashed|refused → crashed; hung → hung;
                                                                               // killed|version_mismatch → killed (Q2)
export function retryClassOf(f: SegmentFailure): RetryClass;                   // non-capture categories: never_retried,
                                                                               // host_failed: retried
export function runExitCode(r: { aborted: boolean; precondition: boolean; validationFailed: boolean;
  anyFailed: boolean }): 0 | 1 | 4 | 5 | 6;                                    // precedence 5, 6, 1, 4, 0 (DS6)
```

`CAPTURE_CATEGORY_CLASS` uses a mapped type over `FailureCategory` (`src/capture/types.ts:9-14`). A new Phase 9 category without an entry therefore fails `npm run typecheck`.

**The classes (DS7)**

| Class | Count | Members |
|---|---|---|
| Retried | 13 | `recorder_start_timeout`, `recorder_stalled`, `recorder_exited`, `recorder_killed`, `frames_dropped`, `slate_not_found`, `slate_late`, `duration_implausible`, `latency_drift`, `window_not_visible`, `ui_not_updating`, `content_uniform`, `host_failed` |
| Never retried | 6 | `audio_invalid`, `audio_clipped`, `window_closed`, `window_resized`, `window_moved`, `output_unreadable` |
| Configuration | 6 | `recorder_unavailable`, `host_not_realtime`, `size_mismatch`, `window_off_output`, `settle_too_short`, `slate_unsupported` |
| Mapped | 1 | `aborted` |

**Error-to-category table (the error model).** Exactly one category per failure (FR-039).

| Source | Condition | Category (reason) | Path |
|---|---|---|---|
| `validateDemo` stage 1 / 2 | `!report.valid` | `validation_failed` | report findings |
| lock | live or unreadable lock | `precondition_failed(lock_held)` | `/` |
| `requireCurrentInputs` | `ProjectError E_INPUT_*` | `precondition_failed(input_not_current)` | `/` |
| bundle | hash differs / ENOENT | `precondition_failed(plugin_build_changed / bundle_missing)` | `/` |
| `capture.preflight` | `ok: false` | `precondition_failed(recorder_unavailable)` | `/` |
| `openHost` | any rejection | `precondition_failed(host_start_failed)` | `/` |
| `compile` (dry run, §3.4 step 5) | `EngineError('demo_file_changed')` | `precondition_failed(demo_file_changed)`: `dry_run_refused`, exit 6, nothing written | `/` |
| `compile` (non-dry run, §3.4 step 10) | `EngineError('demo_file_changed')` | `precondition_failed(demo_file_changed)`, run-ending, exit 6, every segment `not_run` | `/` |
| `compile` | any other `EngineError`, or a result the R11 guard refuses (§3.1) | engine defect: the last row of this table (Q1) | `/` |
| FR-006 rehash (`runAttempt` step 0, every attempt) | differs | `precondition_failed(demo_file_changed)`, run-ending, exit 6 | `/segments/<i>` |
| reset / entry / R2 pass | hash differs, `HostAdapterError` other than host-end | `entry_state_failed` | `/segments/<i>`, `/segments/<i>/entry/presetId`, `/segments/<i>/entry/parameters/<k>` |
| `openEditor` | `HostAdapterError` (not host-end) | `editor_unavailable(open)` | `/segments/<i>` |
| `closeEditor` after a completed take | rejection | warning `editor_unavailable(close)` | `/segments/<i>` |
| `capture.start` / `finish` | `record.category` configuration | `precondition_failed(<category>)` | `/segments/<i>` |
| `capture.start` / `finish` | `record.category` `host_failed` | `host_failed(<session outcome>)` | `/segments/<i>` |
| `capture.start` / `finish` | `record.category` `aborted` | `aborted` (abort) or the pause path | `/segments/<i>` |
| `capture.start` / `finish` | any other `record.category` | `capture_failed(<category>)` | `/segments/<i>` |
| live action | late / not completed / refused / `schedule_in_past` | `action_failed` via `failureOutcome` | the action path |
| any host call | `HostAdapterError` `host_crashed`, `host_hung`, `host_aborted`, `host_protocol_violation` | `host_failed(<outcome from HostOutcome>)` | `/segments/<i>` |
| promotion / record / log write | any error, a log that fails its schema, a hash that differs from the record (FR-027) | `artifact_write_failed`, after the §3.5 step 16 rollback | `/segments/<i>` |
| `pm.forget` | refusal | `artifact_write_failed` (run-ending) | `/` |
| anything else | an unexpected throw in the attempt, or an engine defect in the run loop (a `compile` row above) | cleanup, `host.abort`, `host_failed(killed)` (Q1); outside an attempt it is run-ending and every remaining segment is `not_run` | `/segments/<i>`, or `/` outside an attempt |

**Findings.** Every `action_failed` goes through `failureOutcome(compiled, [path])` (`src/engine/failure.ts:32-69`), which supplies the finding; `#statusOf` decides the statuses (FR-040). `entry_state_failed` builds its own `RunTimeFinding` with `ruleId: 'entry_state_failed'`. For that, `src/validator/findings.ts:24-27` widens `ruleId` to `'action_failed' | 'entry_state_failed'`. Messages hold no measured times; those live in `live` (DS12).

### 3.10 `src/engine/execution-log.ts` (new, FR-031 to FR-038, FR-076)

```ts
export interface ExecutionLog {
  readonly schemaVersion: 1;
  readonly runId: string; readonly attemptId: string; readonly attempt: number;
  readonly segment: { readonly id: string; readonly index: number; readonly path: string };
  readonly demoSha256: string; readonly snapshotSha256: string; readonly validationReportSha256: string;
  readonly pluginBuild: { readonly pluginVersion: string; readonly bundleSha256: string };
  readonly host: { readonly version: string; readonly exeSha256: string };
  readonly runConfiguration: RunConfigurationFile; readonly runConfigurationSha256: string;
  readonly outcome: 'completed' | 'failed' | 'aborted';
  readonly category: RunCategory | null; readonly reason: string | null;
  readonly startedAt: string; readonly endedAt: string;
  readonly entry: { readonly resetVerified: boolean; readonly baselineSha256: string; readonly presetId?: string;
    readonly parameters: readonly { parameterId: string; value: number }[];
    readonly state: { readonly sha256: string; readonly component: StateBytes; readonly controller: StateBytes } | null };
  readonly runTimeStarts: readonly { parameter: string; clearedBy: string; value: number; valueString: string;
    transitionPath: string }[];
  readonly uploads: readonly { index: number; actionPaths: string[]; baseMs: number; atSample: number;
    result: { accepted: number; transitionCount: number; firstSample: number; lastSample: number }
          | { refused: { name: string; message: string } } | 'not_sent' }[];
  readonly take: { takeId: string; contentStartSample: number; wavStartSample: number | null; sampleRate: number;
    blockSize: number; startedAt: string } | null;
  readonly actions: readonly ActionRecord[];
  readonly hostSessionNumber: number; readonly runRecordPath: string;
  readonly hostEvents: readonly LoggedHostEvent[];
  readonly capture: CaptureRecord | null;            // $ref urn:krate-demo:capture-record:v1 (PD14: null when no take)
  readonly captureRecordPath: string | null; readonly captureLogPath: string | null;
  readonly artifacts: readonly { kind: 'screen-recording' | 'plugin-audio'; path: string; sha256: string }[];
  readonly findings: readonly RunTimeFinding[]; readonly warnings: readonly Warning[];
  readonly cleanup: CleanupRecord;
}
export interface ActionRecord {
  readonly path: string; readonly type: string; readonly timingClass: TimingClass;
  readonly cursorMs: number; readonly sample: number; readonly absoluteSample: number | null;
  readonly status: 'ok' | 'failed' | 'not_run';
  readonly started: { wallTime: string; sample: number; absoluteSample: number | null } | null;  // null for not_run
  readonly ended: { wallTime: string; sample: number; absoluteSample: number | null };
  readonly before?: { value: number; valueString: string; source: 'read_stopped' | 'derived' };
  readonly after?: { value: number; valueString: null; source: 'scheduled'; confirmed: boolean;
    readback?: { value: number; valueString: string; source: 'read_after_take' } };
  readonly midi?: readonly { type: 'noteOn' | 'noteOff'; note: number; velocity: number; channel: number;
    sample: number; absoluteSample: number | null }[];
  readonly live?: { issueSample?: number; issuedAt?: string; completedAt?: string; completionSample?: number;
    latenessMs?: number; effectiveSample?: number; delayedBy?: number };
}
/** The six listed notifications, each with the closed `params` of its HostEvent member (src/host/types.ts:243-282). */
export type LoggedHostEvent = { readonly wallTime: string } & Extract<HostEvent, { method:
  'host.ready' | 'plugin.edit' | 'plugin.restart' | 'editor.closed' | 'host.error' | 'host.exiting' }>;
export function readExecutionLog(text: string): ExecutionLog;          // version first (FR-069), then the schema
export async function writeExecutionLog(file: string, log: ExecutionLog, fs: EngineFs): Promise<string>;   // sha256
export const DETERMINISTIC_VIEW_EXCLUSIONS: readonly string[];          // JSON Pointer patterns, '*' = any index
export function deterministicViewExclusions(): readonly string[];
export function deterministicView(log: ExecutionLog): unknown;
export function compareDeterministicViews(a: ExecutionLog, b: ExecutionLog): { equal: true } | { equal: false; pointer: string };
```

**Action timestamps (FR-031).** `started.sample` and `ended.sample` are content-relative:
- a scheduled action uses its compiled sample (start) and its last item's sample (end);
- a live action uses its measured issue and completion samples (the same facts as in `live`), so the deterministic view leaves both out for live actions (user ruling 2026-12-24); its compiled sample is the action's own `sample`;
- a wait or marker uses its cursor.

The wall times are taken when the engine sends or observes:
- a scheduled action uses the take poll that first sees the loop at or past its sample (`started`; the same look emits its `action_started`, so an action that ends `not_run` has neither; compliance fix 2026-12-25: it was the upload of its piece). Its `ended` is the `schedule.applied` that completes it for a transition; for a note, wait or marker, which no notification names, the take poll that first sees the loop at or past its end sample; `take_finished` when neither was seen (compliance fix 2026-12-25: `ended` was the attempt's end for all of them);
- this is a log of what the engine did, not a claim about audio timing.

**`hostEvents[]` (FR-034, PD3).** Every log starts with its session's `host.ready`, copied from the session, so a segment run alone and the same segment in a full run carry the same event list. Then come the session events observed between this attempt's `segment_started` and its end: `plugin.edit`, `plugin.restart`, `editor.closed`, `host.error`, `host.exiting`. `slate.drawn`, `schedule.applied` and heartbeats are not listed.

**`uploads[].result` (refinement of the spec's "the host's UploadSummary").** The log keeps `accepted`, `transitionCount`, `firstSample` and `lastSample`. It does not copy the session-wide `uploadId` and transition numbers (`src/host/types.ts:137-143`), which differ between a full run and a re-run of the same segment by construction. If they were copied, DS12's closed list could not hold SC-003's equal-view bar. `firstSample` and `lastSample` are absolute host samples, so they are already excluded.

**`take.wavStartSample` (PD15)** is taken from the `host.log` `start` event's `fields.startSample` (`src/host/types.ts:231`). The capture controller starts the loop without `startSample` (`src/capture/controller.ts:468`), and the host then starts at 0 (`host/src/host_methods.cpp:299-318`). `null.mjs` uses frame index = `contentStartSample - wavStartSample`.

**`DETERMINISTIC_VIEW_EXCLUSIONS` (DS12).** This is the closed list, pinned by SC-027.

```
/runId  /attemptId  /attempt  /hostSessionNumber  /startedAt  /endedAt  /runRecordPath
/captureRecordPath  /captureLogPath
/take/takeId  /take/contentStartSample  /take/wavStartSample  /take/startedAt
/uploads/*/atSample  /uploads/*/result/firstSample  /uploads/*/result/lastSample
/actions/*/absoluteSample  /actions/*/started/wallTime  /actions/*/started/absoluteSample
/actions/*/ended/wallTime  /actions/*/ended/absoluteSample  /actions/*/midi/*/absoluteSample
/actions/*[live]/started/sample  /actions/*[live]/ended/sample  /actions/*/live
/hostEvents/*/wallTime  /hostEvents/*/params/pid
/artifacts/*/sha256
/cleanup/*/at
/capture/takeId /capture/failures /capture/warnings /capture/tools /capture/recorder /capture/host /capture/files
/capture/content /capture/slates /capture/latency /capture/markers /capture/audio /capture/notificationState
/capture/outputIdx /capture/checks/*/message /capture/checks/*/measured
```

`*[live]` names only the entries that have a `live` member, so a scheduled action's samples stay compared (user ruling 2026-12-24).

Each entry is one of DS12's classes:
- wall times;
- ids and the attempt number;
- `hostSessionNumber`;
- absolute samples;
- `live`;
- the capture run-variable members;
- host event wall times and the pid;
- media hashes;
- paths that contain a run or attempt id.

`artifacts[].path` (`media/segments/<id>/...`) contains neither id, so it stays compared.

`deterministicView` deletes exactly these members, in a structured clone. `compareDeterministicViews` walks both views in key order and returns the first differing JSON Pointer. So a drift of `entry.baselineSha256` reports `/entry/baselineSha256` (FR-076).

**Write (FR-036).**
1. Ajv-validate the log.
2. Serialise with 2-space indentation and a trailing newline.
3. Write to `<file>.tmp-<pid>`, then rename with the retry helper.

A log that fails its own schema throws `EngineError('invariant')`, which the attempt maps to `artifact_write_failed`. It is not written and not recorded.

### 3.11 `src/engine/fs.ts`, `src/engine/schemas.ts`, `src/engine/defaults.ts` (new)

```ts
// fs.ts: the FR-012 fs seam; production wraps node:fs/promises.
export interface EngineFs {
  readFile(p: string): Promise<Uint8Array>;
  writeFile(p: string, data: string | Uint8Array, opts?: { flag?: 'w' | 'wx' }): Promise<void>;
  appendFile(p: string, data: string): Promise<void>;
  rename(from: string, to: string): Promise<void>;
  mkdir(p: string): Promise<void>;                 // recursive
  rm(p: string): Promise<void>;                    // file only, force
  stat(p: string): Promise<{ size: number } | null>;
}
export const nodeEngineFs: EngineFs;
export async function writeFileAtomic(fs: EngineFs, target: string, text: string): Promise<void>;  // moved from validate.ts:32-56

// schemas.ts: one Ajv2020 instance (strict), loaded from contracts/ by import.meta.url, as src/capture/record.ts does.
export function executionAjv(): Ajv2020;   // addSchema(host-protocol common + the six notification schemas of §4.5,
                                            //   host-session, capture-record, run-lock, run-event, run-record,
                                            //   run-configuration, execution-log); compile by $id
export function validatorFor(id: ExecutionSchemaId): ValidateFunction;
```

**Ajv order.** The `$ref` targets are added before the schemas that refer to them: `addSchema(hostSession)` and `addSchema(captureRecord)` first, then `compile(executionLog)` resolves `$ref: "urn:krate-demo:capture-record:v1"` by `$id`. This follows the Ajv 8.20.0 guide "Combining schemas" (github.com/ajv-validator/ajv/blob/v8.20.0/docs/guide/combining-schemas.md).

**The fs seam.** `fs` is the only path the engine uses to write, and the FR-006 rehash reads through it. The other two FR-007 reads do not: `loadValidationInputs` reads `demo.json` with `fs.readFileSync` (`src/cli/validation-inputs.ts:6`, :100) and `compile` with `fsp.readFile` (`src/engine/compile.ts:236`). Neither is changed for the seam (the first is shared with `validate`, the second is Phase 7's R11 check). So:
- **FR-007's counting test** does not count through `EngineFs`. `engine-gate.test.ts` `demo.json read only by inputs, compile and rehash` replaces `node:fs` and `node:fs/promises` with `vi.mock(..., async (importOriginal) => ...)` wrappers that delegate to the real module and count reads **keyed by the resolved path** of the project's `demo.json` (the pattern of `tests/unit/capture-record.test.ts:40-41`). The engine runs with the production `nodeEngineFs`, which delegates to `node:fs/promises`, so all three read sites are counted. Bars: a non-dry run of a two-segment file with retries 1 whose segment 1 fails once retriably reads `demo.json` exactly 1 (stage 1) + 1 (`compile`) + 3 (one per attempt) times; a dry run reads it 1 + 1 times; no other path's reads are counted, so `run-configuration.json`, the snapshot and the manifest never shift the count.
- **SC-006's change cases** do not key on a global call count either. They write new bytes to the project's real `demo.json` on disk at the moment the case names, from a hook of the fake that runs at that moment: the `validate` spy after its stage-2 call (change between stage 2 and `compile`), the scripted capture's failing `finish` (change before a retry), the fake host while the run is paused (change during a pause), the scripted capture's completed `finish` of segment 1 (change between segments).

### 3.12 Changes to existing modules

| File | Change | Why |
|---|---|---|
| `src/engine/errors.ts:4` | `EngineErrorName` gains `'invalid_request' \| 'run_in_progress' \| 'invariant'`. DS6 categories are values (`SegmentFailure`), never thrown names | FR-013, FR-077 |
| `src/engine/compile.ts:222-261` (`compile`) | Deep-freezes its result and registers it in a module-private `WeakMap<CompiledDemo, ValidatedDemo>`; exports `compiledFrom(value)`. The R11 doc comment (:210-221) gains one sentence naming the guard. No other change: the hash check (:236-246) stays the only read | R11, PD22 |
| `src/host/types.ts:176-192` | `PluginInfo` gains `readonly tailSamples: string` | FR-008 |
| `src/host/adapter.ts:232` | `this.#pluginInfo = {..., tailSamples: loaded.tailSamples}`, taken from `WirePluginLoadResult.tailSamples` (`src/host/protocol.ts:110`) | FR-008, SC-022 |
| `src/host/types.ts:32-46` | `HostSessionOptions` gains `readonly onEvent?: (event: HostEvent) => void` | PD3 |
| `src/host/adapter.ts:686-739` (`openHostSession`) | Registers `options.onEvent` on the client before `adapter.open()` awaits `ready()`. `host.ready` arrives before `openHostSession` resolves (`src/host/client.ts:183-216`, :296-304), so a listener added after open never sees it | PD3 |
| `src/validator/findings.ts:24-27` | `ruleId: 'action_failed' \| 'entry_state_failed'` | FR-037, R10 |
| `src/cli/run.ts:15` | `ExitCode = 0 \| 1 \| 2 \| 3 \| 4 \| 5 \| 6`. 3 stays for the other stubs; `run` never returns it | FR-062 |
| `src/cli/run.ts:17-22` | `CliIo` gains `readonly stdinLines?: () => LineSource` and `readonly signals?: SignalSeam` (PD13) | FR-073 |
| `src/cli/run.ts:67` | `if (first === 'run') return runRunCommand(rest, io);` | FR-061 |
| `src/cli/run-gate.ts` | Deleted. `RUN_NOT_IMPLEMENTED_LINE` (:12) and the exit-3 path (:31-32) go. The stage-1 rendering moves to `run-command.ts` | FR-061, FR-062 |
| `src/cli/usage.ts:17` | `RUN_USAGE = 'Usage: krate-demo run <projectDir> --host <krate_demo_host.exe> [--dry-run] [--segment <id>]... [--resume]'` | FR-061 |
| `src/cli/usage.ts:84-88` | `run` parses `{host: {type:'string'}, 'dry-run': {type:'boolean'}, segment: {type:'string', multiple:true}, resume: {type:'boolean'}}`. A missing `--host`, `--dry-run` with `--resume`, and `--resume` with `--segment` are `UsageError` | FR-061, FR-077 |
| `src/cli/help.ts:14` | `run <projectDir> --host <exe> [--dry-run] [--segment <id>]... [--resume]   validate demo.json, then replay it` | FR-061 |
| `src/cli/validation-inputs.ts:80-113` | The optional `{ runConfiguration }` argument replaces the fixed `DEFAULT_RUN_CONFIGURATION` (:111) | FR-010 |
| `src/cli/validate.ts:58-125` | Reads the run configuration (§3.2), refuses on a live lock (exit 6), and calls the extracted `recordValidation` (steps 4-6, :75-118) | FR-009, FR-053, PD10 |
| `src/cli/metadata.ts:122-182` | Refuses on a live lock before any write (exit 6) | FR-053 |
| `authoring/FORMAT.md:746-758` | The "Failed actions" subsection gains one paragraph on `entry_state_failed`: the segment runs no action, has no recording, and later segments still run. No member of the demo file changes, so the demo-file schema and the examples do not change (§4.7) | Spec :504 |

### 3.13 `src/cli/run-command.ts` (new, FR-061 to FR-063, FR-073)

```ts
export interface LineSource extends AsyncIterable<string> { close(): void }
export interface SignalSeam {
  on(name: 'SIGINT' | 'SIGBREAK', handler: () => void): void;
  off(name: 'SIGINT' | 'SIGBREAK', handler: () => void): void;
}
export const processSignals: SignalSeam;                               // process.on / process.off
export function readlineLines(input: NodeJS.ReadableStream): LineSource;   // node:readline, crlfDelay: Infinity

export interface RunCommandDeps { readonly engine?: Partial<EngineDeps> }
export async function runRunCommand(args: readonly string[], io: CliIo, deps?: RunCommandDeps): Promise<ExitCode>;
export function renderRunReport(record: RunRecord): string;              // FR-063, pinned by SC-018
export function progressLine(event: RunEvent): string | null;           // one line per segment-level event
```

**Flow**
1. `parseCommand('run', args)`. `UsageError` gives exit 2.
2. `readRunConfiguration`. Not `ok` gives exit 2.
3. Create the engine.
4. Bind controls:
   - `signals = io.signals ?? processSignals`; `on('SIGINT', h)` and `on('SIGBREAK', h)` with `h = () => engine.abort('signal <name>')`;
   - when `io.stdinLines` is given, iterate its lines. `pause`, `continue` and `abort` (trimmed, case-sensitive) call the engine. Any other line prints `krate-demo run: ignored stdin line '<line>' (pause, continue, abort)` to stderr;
   - `engine.onEvent(e => { const l = progressLine(e); if (l) io.stderr(l) })`.
5. `result = await engine.run(...)`.
6. `finally`: `off` both signals, then `lines.close()`.
7. Print by kind:
   - `stage1_failed`: `renderReportText(report)` on stdout;
   - `lock_held`: `lockHeldLine`;
   - `dry_run`: the outline;
   - `dry_run_refused`: `krate-demo run: precondition_failed: demo_file_changed: <message>` on stderr;
   - `ran`: `renderRunReport(record)` on stdout, plus the stage-2 rendering when present.
8. Return `result.exitCode`.

`main.ts` passes `stdinLines: () => readlineLines(process.stdin)` and leaves `signals` unset, so `processSignals` is used.

**Why `stdinLines` is optional in `CliIo`.** Leaving it out keeps every existing `CliIo` literal in the tests compiling. A test that leaves it out runs with no line commands, which is never production. Only `main.ts` binds stdin.

**readline.** `createInterface` starts reading input at once, so the source queues `'line'` events into an array that the iterator drains. No line is lost before iteration starts (Node v24 readline docs). `close()` calls `rl.close()`.

### 3.14 Reference files (FR-064 to FR-066, DS14)

Both live under `tests/fixtures/demo-files/`, which `tools/lint-demo-plugin-names.js` skips (`SKIP_DIRS`, :29). Each directory holds `demo.json`, `run-configuration.json` and a `README.md` that gives every choice its source line. Cursor semantics are FORMAT.md's: only `wait` moves the cursor; a note, a ramp or a sweep starts at the cursor and runs alongside (the existing fixture's overlapping notes rely on it, `tests/fixtures/demo-files/profundum/README.md` "`glide_line`"). Times below are cursor ms within the segment.

**Release used for every silence and `segment_not_ended` computation.** Stage 1 has no plugin facts, so `releaseModel` gives `LIMITS.releaseAllowanceMs` = 2000 ms (`src/validator/timeline.ts:23-31`, `src/validator/limits.ts:12`). Stage 2 uses the plugin's `tailSamples`: Profundum reported 64870 at load (`specs/krate-demo/probes/results.md:32`), `ceil(64870 · 1000 / 48000)` = 1352 ms at 48 kHz, and its `getTailSamples` reads the amp release of the state in effect (`plugins/profundum/src/processor/processor.cpp:51`, :632). Every window below is computed with the larger, 2000 ms. The README also states the Amp Release of the preset in effect before the live load (read from that preset's file by the task, cited by path); if `600 + that release` exceeds the load's cursor, the task lengthens the `wait` before the load, never the rule.

#### `profundum-reference/` (FR-064)

`demo.json`: `pluginId` `profundum`, `pluginVersion` `1.1.3.1`, `targetDurationMs` 18000, validated against the lane-P6 snapshot copy `tests/fixtures/demo-files/profundum/plugin-metadata.json` (Profundum 1.1.3.1, its README :9-14). **DS14 entry values**, in every segment's `entry.parameters` (IDs from that snapshot): `motion.source` 0 (Off, `plugins/profundum/MANUAL.md:405`), `field.motion_depth` 0 (0 %, :325), `motion.cycle_retrigger` 1 (On, :414), and `morph.mod_source` 0 (Off), so no preset's free-running Morph Mod Cycle (:461) runs.

| Segment (`startTimeMs`, duration) | Entry | Actions (cursor ms) |
|---|---|---|
| `the_mass` (0, 5500) | `preset.sub.heavy_mass` + the four DS14 values | the existing fixture's `the_mass` actions unchanged (`tests/fixtures/demo-files/profundum/demo.json`): 0 `play_pattern` `pattern.low_octave_walk`; 0 ramp `macro.mass` → 0.3 over 1500 (run-time start); 0 `wait` 2000; 2000 `play_note` 36 v100 1500 ms; 2000 sweep `core.edge` 0.3 ↔ 0.7, 1200 ms, `halfCycles` 3; 2000 `wait` 3500; 5500 `capture_marker` `mass_heavy` |
| `bass_morph` (5500, 5000) | the four DS14 values (no preset) | the existing `bass_morph` actions unchanged: 0 set `morph.edit_target` 1 (not automatable, a mid-segment clearing action with no live load); 0 ramp `macro.morph_position` → 1 over 2000 (run-time start); 0 `play_chord` [36, 43] 2000 ms; 0 `wait` 2000; 2000 `play_events` note 36 on at 0, off at 1000; 2000 set `morph.mod_amount` 0.2; 2000 ramp `morph.mod_amount` → 0.8 over 800 (numeric start); 2000 `wait` 3000 |
| `preset_change` (10500, 7600) | `preset.resonant.glide_path` + the four DS14 values | j0 0 `play_note` 36 v100 600 ms; j1 0 ramp `note.portamento` → 0.4 over 400 (run-time start, span 0); j2 `wait` 3000; **j3 3000 `load_preset` `preset.resonant.legato_line`** (the one mid-segment live action); j4 `wait` 300; j5-j8 3300 instant sets `motion.source` 0, `field.motion_depth` 0, `motion.cycle_retrigger` 1, `morph.mod_source` 0 (the loaded preset may set them; four distinct parameters in one 500 ms window is the limit, `src/validator/limits.ts:11`); j9 `wait` 600; j10 3900 ramp `note.portamento` → 0.6 over 500 (run-time start, span 1, cleared by j3); j11 3900 `play_note` 36 v100 1100 ms; j12 `wait` 1000; j13 4900 `play_note` 43 v100 700 ms (overlaps j11: a legato glide); j14 `wait` 2700 |

The narration and the `documentationReferences` of `the_mass` and `bass_morph` are copied from the existing fixture; `preset_change` references `hint.mono_glide_line` and the manual section `header-controls`, as `glide_line` does there. The three segments give: instant sets, ramps (run-time and numeric starts), a sweep, waits, notes, a pattern and a chord, entry presets and entry parameters, and exactly one mid-segment `load_preset` (FR-064).

**The silent window of j3 (DS14), as the README shows it:**

| Quantity | Value | Source |
|---|---|---|
| last earlier note-off | 600 (j0) | j0 `durationMs` |
| plus the release allowance | 600 + 2000 = **2600** | the release paragraph above |
| last earlier transition end | 400 (j1) | j1 `rampDurationMs` |
| the load's cursor | **3000**, settle end 3300 | j2; `LIMITS.settleMs` 300 |
| the next note's start | **3900** (j11) | ≥ 3000 + 300, FORMAT.md's settle rule |

So the plugin is silent over `[2600, 3900)` and the load and its settle lie inside it. `null.mjs` prints the same window per run with the measured issue and completion samples (§10.2). `segment_not_ended`: the last note-off 5600 (j13) + 2000 = 7600 = the segment's end (`src/validator/timeline.ts:320`).

`run-configuration.json`: `schemaVersion` 1; `process` `{sampleRate: 48000, blockSize: 256, channels: "stereo"}` (`DEFAULT_RUN_CONFIGURATION`, `src/validator/host-profile.ts:33`, so `gridMs` is 1, R3); `capture.videoSize` 960 x 600; `seeds` = the lane C9 seed member for member (`specs/krate-demo-phase9/evidence/lane-c9-takes.json`, the Profundum `seeds` entry: `relativePath` `Krate Audio/Profundum/update_state.json`, `content` `{"last_check_epoch": 0}\n`, `sessionStartKeys` `["last_check_epoch"]`); `retries` 1; `audibleWindowMs` 250.

#### `fixture-reference/` (FR-065)

`demo.json`: `pluginId` `fixture` (the sidecar's `plugin.id`, `tests/fixtures/metadata/fixture-sidecar.json`), `pluginVersion` = the committed snapshot's build version, `targetDurationMs` 7500. Parameter `output.gain` (vstId 0, `fixture_ids.h:27`; a voice's amplitude is `0.1 · velocity · gain`, `fixture_processor.cpp:26`). No live action and no preset. Every segment's `featureIds` is `["feature.output"]` and its `documentationReferences` is `[{"catalog": "feature.output"}]` (the sidecar's one feature).

| Segment (`startTimeMs`, duration) | Entry | Actions (cursor ms) |
|---|---|---|
| `gain_ramp` (0, 4000) | `output.gain` 0.5 | 0 `play_note` 60 v100 1500 ms; 0 ramp `output.gain` → 1.0 over 1000 (numeric start from the entry); 0 `wait` 1500; 1500 set `output.gain` 0.25; 1500 `play_note` 64 v100 500 ms; 1500 `wait` 2500 (note-off 2000 + 2000 = 4000) |
| `gain_sweep` (4000, 3500) | `output.gain` 0.5 | 0 `play_chord` [60, 67] v100 1500 ms; 0 sweep `output.gain` 0.2 ↔ 0.8, 1200 ms, `halfCycles` 3; 0 `wait` 3500 (1500 + 2000); 3500 `capture_marker` `sweep_done` |

`gain_sweep` is segment 2, the segment SC-003's fixture re-run uses. `run-configuration.json`: as Profundum's without `seeds` (the fixture has no UpdateChecker, `lane-c9-takes.json` fixture `seedsWhy`), `capture.videoSize` 600 x 400.

**The fixture snapshot (FR-066).** The repo has no fixture-plugin snapshot: `tests/fixtures/demo-files/` holds `example/` and `profundum/` only, and `buildFixtureProject` writes `minimalSnapshot()` (`tests/helpers/fixture-project.ts:163`), not the fixture plugin's. The phase commits `tests/fixtures/demo-files/fixture-reference/plugin-metadata.json`, a byte copy of the snapshot the **real** generator writes for the fixture plugin, as the Profundum copy was made from lane P6 (its README :9-14):
1. Build `krate_demo_host` and `KrateDemoFixture` in `build/krate-demo-probes` after `checkInstallsOff` (neither target installs anything, so an agent runs this; never `Profundum`).
2. In `F:/tmp/krate-demo-phase10/fixture-snapshot/`: `krate-demo init <dir> --module build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3` (`src/cli/usage.ts:12`), then `krate-demo metadata <dir> --host build/krate-demo-probes/bin/Release/krate_demo_host.exe --sidecar tests/fixtures/metadata/fixture-sidecar.json` (`src/cli/usage.ts:14-15`). `metadata` opens no editor (no `openEditor` call in `src/metadata/`), and the same generator runs on the fixture in CI's `native-windows` job (`.github/workflows/demo-ci.yml:374`).
3. Copy the project's `plugin-metadata` file (`expectedPath('plugin-metadata')`, `src/cli/validation-inputs.ts:34`) with `cp`, record its SHA-256 in `fixture-reference/README.md`, then delete the temporary project.

**The FR-066 test** (`tests/unit/reference-files.test.ts`): for each directory it reads `plugin-metadata.json` (the fixture's own; Profundum's from `../profundum/`) and **fails with the missing path named** when it is absent, checks the snapshot's SHA-256 against the README, then runs `validateDemo` on `demo.json` with that snapshot, its hash, the snapshot's `build` as the plugin build, the reference `run-configuration.json`'s `process` and no `pluginFacts`, and requires 0 errors. It then asserts the FR-064 / FR-065 content listed in §7.3 and the silent window above, computed from `resolveSegment` (`src/validator/timeline.ts`).

---

## 4. Contracts

All five schemas are in `contracts/execution/`. Each is JSON Schema draft 2020-12 with `$id` `urn:krate-demo:<name>:v1`, `schemaVersion: {"const": 1}` and `additionalProperties: false` on every object (FR-069).

| Contract | File | Version | Writer | Reader that checks the version first |
|---|---|---|---|---|
| `urn:krate-demo:execution-log:v1` | `execution-log.schema.json` | `schemaVersion: 1` | `writeExecutionLog` (§3.10) | `readExecutionLog` (resume, FR-055); validated before every write (FR-036) |
| `urn:krate-demo:run-record:v1` | `run-record.schema.json` | 1 | `RunJournal.update` | `readRunRecord` (recovery FR-056; the lane) |
| `urn:krate-demo:run-lock:v1` | `run-lock.schema.json` | 1 | `takeLock` | `readLockState` (run, validate, metadata) |
| `urn:krate-demo:run-event:v1` | `run-event.schema.json` | 1 | `RunJournal.emit` (validated per line) | `parseRunEvent`; the contract test |
| `urn:krate-demo:run-configuration:v1` | `run-configuration.schema.json` | 1 | the user | `readRunConfiguration` (run, validate) |
| `urn:krate-demo:capture-record:v1` | Phase 9, unchanged | 1 | capture | embedded by `$ref`; Phase 9's `readCaptureRecord` (`src/capture/index.ts:20`) |
| `urn:krate-demo:host-session:v1` | Phase 5, unchanged | 1 | adapter | embedded by `$ref` in `hostSessions[].record` |
| validation report | Phase 7, unchanged | its version | `recordValidation` | unchanged |

**Version check.** Every reader parses JSON, reads `schemaVersion` alone, and refuses any value other than 1 with `EngineError('invariant', '<file>: schemaVersion <found>, this build reads 1')` before the Ajv call. For the run configuration that refusal is exit 2 (§3.2). For a resume's log it means "re-run the segment".

### 4.1 `run-configuration.schema.json`

```json
{
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "$id": "urn:krate-demo:run-configuration:v1",
  "type": "object", "additionalProperties": false,
  "required": ["schemaVersion", "process", "capture"],
  "properties": {
    "schemaVersion": { "const": 1 },
    "process": { "type": "object", "additionalProperties": false, "required": ["sampleRate", "blockSize", "channels"],
      "properties": { "sampleRate": { "type": "integer", "minimum": 8000 }, "blockSize": { "type": "integer", "minimum": 1 },
                      "channels": { "enum": ["stereo", "mono"] } } },
    "capture": { "type": "object", "required": ["videoSize"],
      "properties": { "videoSize": { "type": "object", "additionalProperties": false, "required": ["width", "height"],
        "properties": { "width": { "type": "integer" }, "height": { "type": "integer" } } } } },
    "seeds": { "type": "array", "items": { "type": "object", "additionalProperties": false, "required": ["relativePath", "content"],
      "properties": { "relativePath": { "type": "string", "minLength": 1 }, "content": { "type": "string" },
                      "sessionStartKeys": { "type": "array", "items": { "type": "string" } } } } },
    "zoomSeed": { "type": "object", "additionalProperties": false, "required": ["relativePath", "key", "steps"],
      "properties": { "relativePath": { "type": "string" }, "key": { "type": "string" },
                      "steps": { "type": "array", "items": { "type": "number" } } } },
    "retries": { "type": "integer", "minimum": 0, "maximum": 3, "default": 1 },
    "audibleWindowMs": { "type": "integer", "minimum": 0, "default": 250 }
  }
}
```

`capture` is left open to its other members here. `resolveConfiguration` (`src/capture/configuration.ts:108-133`) refuses unknown members and out-of-range values by name. That keeps one owner for the capture rules; a second copy in this schema could drift. `-1`, `1.5` and `"250"` for `audibleWindowMs` fail at `/audibleWindowMs` (SC-026).

### 4.2 `run-lock.schema.json`

Required: `schemaVersion` (const 1), `runId` (pattern `^[0-9]{8}T[0-9]{6}Z-[0-9a-f]{4}$`), `pid` (integer ≥ 1), `startedAt` (date-time string, ms, `Z`), `commandLine` (array of string, minItems 1).

### 4.3 `run-event.schema.json`

Every event has `schemaVersion` (const 1), `seq` (integer ≥ 0, consecutive per run), `type`, `at` (wall time) and `runId`. The rest depends on `type`, through a `oneOf` of 14 closed objects, each with `type: {"const": ...}`:

| `type` | Extra required members |
|---|---|
| `run_started` | `mode`, `segmentIds` (array), `dryRun: false`, `pid` |
| `gate_passed` | `demoSha256`, `runConfigurationSha256`, `forgotten` (array of `{kind, key}`) |
| `host_started` | `hostSessionNumber`, `recordDir` |
| `run_ended` | `state`, `exitCode` (or null for `interrupted`), `category` (DS6 name or null), `reason` (or null) |
| `segment_started` | `segmentId`, `segmentIndex`, `attemptId`, `attempt` |
| `entry_applied` | `segmentId`, `attemptId`, `entryStateSha256`, `baselineSha256` |
| `segment_ended` | `segmentId`, `attemptId`, `outcome`, `category`, `reason` |
| `take_started` | `attemptId`, `takeId`, `contentStartSample`, `sampleRate`, `blockSize` |
| `take_finished` | `attemptId`, `outcome` (`completed`/`failed`), `category` (capture category or null) |
| `action_started` | `attemptId`, `path`, `sample` |
| `action_ended` | `attemptId`, `path`, `status`, `sample` |
| `retry_scheduled` | `segmentId`, `nextAttempt`, `category`, `reason` |
| `paused` | `segmentId` (or null between segments), `attemptId` (or null) |
| `continued` | `segmentId` (or null), `nextAttemptId` (or null) |

### 4.4 `run-record.schema.json`

```json
{ "$id": "urn:krate-demo:run-record:v1", "type": "object", "additionalProperties": false,
  "required": ["schemaVersion", "runId", "pid", "mode", "segmentIds", "commandLine", "state", "category", "reason",
               "startedAt", "endedAt", "demoSha256", "runConfigurationSha256", "segments", "hostSessions",
               "forgotten", "findings", "warnings", "exitCode"],
  "properties": {
    "state": { "enum": ["running", "paused", "completed", "failed", "aborted", "interrupted"] },
    "category": { "enum": [null, "validation_failed", "precondition_failed", "entry_state_failed", "action_failed",
      "capture_failed", "host_failed", "editor_unavailable", "artifact_write_failed", "engine_defect", "aborted",
      "interrupted"] },
    "segments": { "type": "array", "items": { "$ref": "#/$defs/segment" } },
    "hostSessions": { "type": "array", "items": { "type": "object", "additionalProperties": false,
      "required": ["number", "recordDir", "endedAt", "record"],
      "properties": { "number": { "type": "integer", "minimum": 1 }, "recordDir": { "type": "string" },
        "endedAt": { "type": ["string", "null"] },
        "record": { "oneOf": [{ "$ref": "urn:krate-demo:host-session:v1" }, { "type": "null" }] },
        "cleanup": { "$ref": "#/$defs/cleanup" } } } },
    "forgotten": { "type": "array", "items": { "type": "object", "additionalProperties": false,
      "required": ["kind", "key"], "properties": { "kind": { "enum": ["execution-log", "screen-recording", "plugin-audio"] },
      "key": { "type": "string" } } } }
  },
  "allOf": [ { "$ref": "#/$defs/categoryReason" } ],
  "$defs": {
    "categoryReason": { "type": "object", "description": "DS6: reason is required exactly for the four categories that carry one, from their closed list",
      "oneOf": [
        { "type": "object", "properties": { "category": { "const": "precondition_failed" }, "reason": { "enum": ["input_not_current",
          "plugin_build_changed", "bundle_missing", "host_start_failed", "lock_held", "demo_file_changed",
          "recorder_unavailable", "host_not_realtime", "size_mismatch", "window_off_output", "settle_too_short",
          "slate_unsupported"] } } },
        { "type": "object", "properties": { "category": { "const": "capture_failed" }, "reason": { "enum": ["<the 18 non-configuration, non-host, non-aborted names>"] } } },
        { "type": "object", "properties": { "category": { "const": "host_failed" }, "reason": { "enum": ["crashed", "hung", "killed"] } } },
        { "type": "object", "properties": { "category": { "const": "editor_unavailable" }, "reason": { "enum": ["open", "close"] } } },
        { "type": "object", "properties": { "category": { "enum": [null, "validation_failed", "entry_state_failed", "action_failed",
          "artifact_write_failed", "engine_defect", "aborted", "interrupted"] }, "reason": { "const": null } } } ] },
    "segment": { "type": "object", "additionalProperties": false,
      "required": ["id", "index", "outcome", "category", "reason", "attempts"],
      "properties": { "outcome": { "enum": ["pending", "running", "completed", "failed", "not_run", "kept", "aborted",
        "interrupted"] },
        "attempts": { "type": "array", "items": { "type": "object", "additionalProperties": false,
          "required": ["attemptId", "attempt", "dir", "outcome", "category", "reason", "countsAsRetry",
                       "hostSessionNumber", "logPath"],
          "properties": { "outcome": { "enum": ["running", "completed", "failed", "aborted", "paused", "interrupted"] } } } } },
      "allOf": [ { "$ref": "#/$defs/categoryReason" } ] } } }
```

The fixture placeholder `<the 18 ...>` is written out in the file as the literal list. That list is `FailureCategory` minus the 6 configuration names, `host_failed` and `aborted`, which is 18 names, and the contract test pins it against `src/capture/types.ts:9-14`.

**Strict mode needs a `type` on every sub-schema that uses `properties`.** The schemas compile under `new Ajv2020({ strict: true, allErrors: true })`, as `src/capture/record.ts:47` does. A sub-schema reached through `$ref`, `allOf`, `oneOf` or `if/then` inherits no `type` from its parent, so a branch with `properties` and no `type` fails compilation with `strict mode: missing type "object" for keyword "properties"` (Ajv's `strictTypes`). Every such branch in §4.4 and §4.5 therefore carries its own `"type": "object"`, as each `categoryReason` branch above does, and so do the `segment` and `attempts` items, the `if/then` branches of §4.5 and every closed object in all five schemas. The contract test's first case compiles each of the five schemas with that strict Ajv instance and fails on any strict-mode error (§4.6).

`findings` items take the `RunTimeFinding` form (`src/validator/findings.ts:24-27`) as a local `$def`. `warnings` items are `{name, message, segmentId|null}`. `name` is a closed enum: `notifications_not_suppressed`, `editor_unavailable_close`, `listener_failed`, `recovered_lock_without_record`, `promotion_rollback_failed` (§3.5 step 16) and the capture record's warning names.

### 4.5 `execution-log.schema.json`

The members of §3.10's interface, with these specifics:
- Required: every member of the interface, `capture` and `take` included, nullable where marked.
- `capture`: `{"oneOf": [{"$ref": "urn:krate-demo:capture-record:v1"}, {"type": "null"}]}`.
- No `hostSession` member. Closed objects make one invalid, and SC-007 has a fixture for it.
- `before.source` is an enum of `read_stopped` and `derived`; `after.source` is `const: "scheduled"`; `after.valueString` is `const: null`; `readback.source` is `const: "read_after_take"` (FR-032).
- `actions[].status` is an enum of `ok`, `failed` and `not_run`. With `not_run`, `started` must be null: an `if/then` on `status`.
- `cleanup`: six step objects plus `presentationReset: {"const": "not_applicable"}`.
- `category` and `reason` reuse the run record's `categoryReason` shape, copied as a local `$def`. The contract test asserts the two copies are equal, so they cannot drift.
- `hostEvents` items: a `oneOf` of six closed branches, one per listed method (§3.10 `LoggedHostEvent`). Each branch is `{"type": "object", "additionalProperties": false, "required": ["method", "wallTime", "params"], "properties": {"method": {"const": "<method>"}, "wallTime": {...}, "params": {"$ref": "urn:krate-demo:host-protocol:v1:<name>#/$defs/notification/properties/params"}}}` for `host-ready`, `plugin-edit`, `plugin-restart`, `editor-closed`, `host-error` and `host-exiting`. Each of those six host-protocol schemas defines its closed notification `params` there (`contracts/host-protocol/editor-closed.schema.json` `$defs.notification`, and the same `$defs.notification.properties.params` in the other five). So a logged event has the same closed shape the host protocol already enforces, no screen coordinate can enter through it, and `executionAjv` adds those six schemas and `contracts/host-protocol/common.schema.json` before compiling the log (§3.11).

### 4.6 Fixtures and the contract test

`contracts/execution/fixtures/{valid,invalid}/<schema>/*.json` and `contracts/execution/execution-contract.test.mjs`. The test follows the pattern of `contracts/capture/capture-record-contract.test.mjs:1-40`: `node:test`, the package's Ajv through `createRequire(new URL('../../package.json', import.meta.url))`, and an `INVALID` table naming the expected error of each invalid fixture. Its cases are SC-007's list, item by item:
- **first:** each of the five schemas compiles under `new Ajv2020({ strict: true, allErrors: true })` with the `$ref` targets added first; a strict-mode error fails the case by name;
- one invalid fixture per required member, plus a wrong `schemaVersion`, for each of the five schemas;
- an execution log whose `hostEvents` holds an `editor.closed` event with an extra `params` member fails; one with each of the six methods in its protocol shape passes; one with a `slate.drawn` event fails;
- an execution log embedding the Phase 9 valid fixture record (`contracts/capture/fixtures/valid/`) by `$ref` passes; one embedding an invalid one fails;
- an execution log with a `hostSession` member fails; one without `hostSessionNumber` fails;
- a run record with a valid and with an invalid Phase 5 host-session record in `hostSessions[].record`;
- a run record with `precondition_failed` / `demo_file_changed` passes; one with reason `disk_full` fails.

### 4.7 Demo-file schema, FORMAT.md and the examples

**No demo-file schema change in this phase.** `audibleWindowMs` is run-configuration data (FR-074). A byte check "unchanged across a run" could never fail, because a run writes none of those files, and a before/after-the-phase byte check is not available because this phase edits FORMAT.md (below). SC-026's "schema and FORMAT unchanged" case (`run-configuration.test.ts`) therefore asserts three things that fail if `audibleWindowMs` leaks into the demo-file contract:
- `contracts/demo-file/demo-file.schema.json`, walked as JSON, has no `audibleWindowMs` key in any `properties` object or `required` list at any depth;
- `authoring/FORMAT.md` mentions `audibleWindowMs` only where it already names the validator limit: today that is one line, the `feature_not_demonstrated` row of the rule table (`authoring/FORMAT.md:845`, the text of `src/validator/rules.ts:222`). The test pins the list of FORMAT.md lines that contain the token, by text, so a new mention (a member description, a run-configuration paragraph) fails it;
- no file under `src/validator/` reads a run-configuration `audibleWindowMs`: a source scan pins every occurrence of the token there, all of them the validator limit (Q5): its definition (`src/validator/limits.ts:11`), `LIMITS.audibleWindowMs` in `src/validator/quality.ts` (:17, :57, :70, :74), the PD7 comment (`quality.ts:15`) and the two rule descriptions (`src/validator/rules.ts:222`, :225). Any other occurrence fails, and so does any `src/validator/` import of `src/engine/run-configuration.ts`.

FORMAT.md does change, in one prose paragraph in "Failed actions" (`authoring/FORMAT.md:746-758`). That paragraph and the `tests/unit/format-doc.test.ts:417` pin of `entry_state_failed` are edited in **one** task, so the doc and its test never disagree. The binding rule (a schema change moves FORMAT.md and the examples in the same step) is not triggered, because no schema member changes. Phase 8's catalogue hash of FORMAT.md, if the authoring pack copies it, is regenerated in that same task. The task runs `npm test -- format-doc authoring` to find any pinned copy.

---

## 5. Dependencies

No new runtime or dev dependency. No model, speech or MCP SDK, and no network module.

| Dependency | Version | Where pinned | Checked against |
|---|---|---|---|
| Node.js | `^24.12.0` (type stripping; `node src/cli/main.ts`) | `package.json:7` | Node v24 docs: process "Signal events" and `process.kill` (https://nodejs.org/docs/latest-v24.x/api/process.html); fs flags `'wx'` (https://nodejs.org/docs/latest-v24.x/api/fs.html, "File system flags"); readline `createInterface`, `'line'`, `crlfDelay`, `rl.close()` (https://nodejs.org/docs/latest-v24.x/api/readline.html) |
| ajv | 8.20.0 (`ajv/dist/2020.js`, strict) | `package.json:20`; `contracts/package.json` | Ajv v8.20.0 "Combining schemas" (`addSchema` then `compile`, `$ref` by `$id`), https://github.com/ajv-validator/ajv/blob/v8.20.0/docs/guide/combining-schemas.md |
| vitest | 5.1.2 | `package.json:28` | the existing `expectTypeOf` pattern (`tests/unit/host-api-types.test.ts`) |
| typescript | 6.0.3 | `package.json:25` | `tsc --noEmit -p tsconfig.json` (`package.json:10`) |
| eslint / typescript-eslint | 10.17.0 / 8.76.0 | `package.json:24`, :26 | unchanged config |
| @types/node | 24.19.5 | `package.json:23` | `fs.d.ts` `'wx'` / `rename` (spec DS10 :384, :398) |
| FFmpeg / ffprobe | the user's (lane only) | not a dependency; found by `locateTools` | Phase 9 |

---

## 6. Safety design

1. **Real setup untouched (binding).**
   - **Plugin path.** The engine loads the plugin only through the project's `pluginModule`, an explicit build-tree path checked by `checkModulePath` (`src/host/adapter.ts:688`).
   - **Session directories.** Every session's settings directory is Phase 5's marked temporary directory (`HostPresentationPort.sessionDir`, `src/host/types.ts:288`), and seeds are written only there (FR-011, FR-060).
   - **Engine writes.** The engine writes only under `projectDir` (FR-060), through `EngineFs`. A vitest case, SC-013's "paths" clause, wraps the fs seam and asserts every written path is inside the project.
   - **Tests** create projects under `useTempDir()` (`tests/helpers/temp-dir.ts:55`). They redirect the VST3 roots and settings with `stubVst3Roots(root).overrides` (`tests/helpers/vst3-stubs.ts:20`), as the capture rig does (`tests/unit/capture-takes.test.ts:184`). They use only the fake launcher, so no real process starts.
   - **The editor's zoom memory** lives in the session directory (Phase 5), never in the user's settings.
2. **No AI, no network.** `src/engine/` imports no `node:net`, `node:http`, `node:https`, `node:dgram` or `child_process` (SC-014). `tools/lint-demo-no-ai.js` already scans all of `src/` and keeps `RECORDER_ALLOWANCE = []` (`tools/lint-demo-no-ai.js:71`).
3. **No input injection, semantic only.**
   - The engine has no screen coordinate. The editor title is a string, and window queries stay in Phase 9.
   - `no-input-injection.mjs` already covers `apps/krate-demo/src` (`probes/checks/no-input-injection.mjs:25`). It gains the lane root `specs/krate-demo-phase10/evidence` (FR-067).
4. **Hash-bound replay (R11).**
   - Only the stage-2 `ValidatedDemo` reaches `compile`, and `compile` checks the hash again (`src/engine/compile.ts:236-247`).
   - The `compile` seam cannot supply a schedule: a result that `compile` did not issue for that very `ValidatedDemo` is refused, and the issued result is frozen (§3.1, PD22).
   - FR-006 rehashes as step 0 of every attempt, retries and the attempt after a pause included (§3.5).
   - No public operation takes a `ValidatedDemo` or `CompiledDemo` (SC-023).
5. **One parameter path.** Parameters are set through `HostAdapter.setParameter` / `uploadSchedule` only (FR-028). No editor control is ever touched.
6. **Audio.** Every failure, abort and pause clears the schedule, then panics, before `stop` (FR-042). No audio device is opened: the sound is the host's WAV.
7. **Processes.** The engine spawns nothing. The host and the recorder are started by `src/host/launcher.ts:29` (`spawn` with `stdio`, `windowsHide` and `env` only) and `src/capture/seams.ts:65` ("never `detached`"). A non-detached child does not die merely because its parent is killed with `taskkill /F`; each has its own mechanism, and none is assumed:
   - **The demo host** exits when its stdin reaches end of file: `RpcServer::readInput` calls `closeInput("stdin_closed")` on `Eof` (`host/src/rpc_server.cpp:245`, Phase 5 FR-087). Killing Node closes the pipe's write end, so the host sees EOF.
   - **FFmpeg** is put by libuv into a job object with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` for every child spawned without `UV_PROCESS_DETACHED`, so Windows kills it when Node's handles close (Phase 9 FR-015, `specs/krate-demo-phase9/spec.md:327-339`, citing libuv `src/win/process.c`). The repo creates no job object itself; libuv does. Phase 9 proved it by measurement: lane C9's driver-kill take left no `ffmpeg.exe` (`specs/krate-demo-phase9/evidence/records/lane-c9/result.json`, check `sc012.noRecorderLeft`, pass). The same libuv job holds the host, as a second mechanism beside the stdin EOF.
   - **Lane C10 step 6** is what proves both for this phase's engine path (SC-011): 5 s after `taskkill /F` of the Node run, no `krate_demo_host.exe` or `ffmpeg.exe` of that run remains. If it fails, the lane stops and a task fixes the side that survived (for the host, its EOF handling; for the recorder, the spawn options), followed by lane B10 and C10 again. The bar is not relaxed.
8. **Threads.** Every GUI change happens on the host's UI thread through the protocol (`editor.open/close`, `preset.load`). The engine never touches a window.
9. **Unvalidated file never replayed.** Stage 1, stage 2, `compile`'s own hash check and FR-006 cover this. A file changed mid-run, including during a pause or between a failed attempt and its retry, stops the run before its next take.

---

## 7. Test plan

**Where the tests run**
- vitest cases run in `npm test` (`orchestrator-windows`, demo-ci.yml). None of them opens a real window, starts a real host or recorder, or writes outside a temp directory.
- C++: none (no C++ change). The `[.][krate-demo-host-window]` cases are not run by this phase.
- Lane cases are in §10.

### 7.1 New test helpers

| Helper | What it is |
|---|---|
| `tests/helpers/fake-engine-host.ts` (PD9) | Built on `FakeHostCore.on(method, …)` (`tests/helpers/fake-host-core.ts:199`). Its fake clock advances the sample counter with time, so `process.stats` reports `samples`. It tracks sounding notes from uploaded note entries applied by sample, and `transport.panic` releases them. It emits `schedule.applied` with `completedTransitions` once a transition's last point is passed. Its state model is a `stateHash` that `state.apply` / `preset.load` / `param.set` change and `state.capture` reports, so that `state.apply(baseline)` restores it. It also has `presetLoadDelayMs`, `crashAtSample`, `hangAt`, `editorOpenError`, `editorCloseError`, `paramGet` values, and counters `spawns`, `received[]`, `uploads[]`. For FR-022's order case it keeps a value per parameter that `preset.load` resets to that preset's values and `param.set` overwrites, and `param.get` can answer from a function of that state. Per session it takes a post-load state hash (`baselineBySession[]`), so SC-028 can give two sessions different baselines |
| `tests/helpers/capture-rig.ts` (PD8) | Extracted from `tests/unit/capture-takes.test.ts:166-330`, which then imports it. It holds the real controller over fake recorder and tools seams |
| `tests/helpers/scripted-capture.ts` | A `CaptureController` fake whose `start` / `finish` resolve or fail with a scripted `CaptureRecord` category per attempt. It records its call order |
| `tests/helpers/engine-project.ts` | `buildEngineProject(root, {demo, snapshot, runConfiguration?, bundle})`. It writes a project with `plugin-build` and `plugin-metadata` recorded current (as `buildFixtureProject`, `tests/helpers/fixture-project.ts:194`, does), using the Profundum snapshot copy (`tests/fixtures/demo-files/profundum/plugin-metadata.json`) and a stub bundle |
| `tests/helpers/import-graph.ts` | Gains `runtimeImportGraph(entry, { dynamic: false })` (static edges only) |

### 7.2 Per SC

| SC | File | Test name | Assertion | Lane / job |
|---|---|---|---|---|
| SC-001 | `specs/krate-demo-phase10/evidence/lane-c10.mjs`, `null.mjs` | `sc001` | 5 runs exit 0; every take `completed`; per segment and pair, worst-channel null ≤ −80 dB over the content interval; every rms(a) ≥ −60 dBFS; the 5 deterministic views are equal (first differing pointer printed) | Lane C10 |
| SC-002 | `tests/unit/engine-modes.test.ts` | `dry run spawns nothing`, `--segment runs only it`, `full runs all in order`, `resume after action_failed runs segment 2 only`, `unknown segment exits 2 before a host`, `resume with segment is refused` | launcher `spawns` 0, no lock file, the temp-dir listing unchanged; `segment_started` ids; `kept` 1 and 3; exit 2; `EngineError('invalid_request')` | vitest, orchestrator-windows |
| SC-003 | `lane-c10.mjs` | `sc003-fixture`, `sc003-profundum` | `--segment` re-run vs the full run's segment 2: null ≤ −80 dB and equal views, `entry.baselineSha256` included | Lane C10 |
| SC-004 | `tests/unit/engine-failures.test.ts` | `capture failure retried once then capture_failed`, `action timeout`, `host crash`, `failed precondition`, `editor unavailable on open`, `editor unavailable on close` | each case's bars as listed in spec :970-989: call order `schedule.clear` < `transport.panic` < `process.stop`; 0 sounding notes; `capture.status().state` idle; state hash = baseline; record `state`; exit code | vitest |
| SC-005 | `tests/unit/engine-log.test.ts` | `log completeness on the profundum fixture` | start/end pairs; `before.source`; `after.value === restsAt`; `confirmed` iff the index was listed; two after values; readback only on the last change, none after a clearing action; every MIDI event has both samples; `hostSessionNumber` present, no `hostSession`; `hostSessions[]` holds the record | vitest |
| SC-006 | `tests/unit/engine-gate.test.ts` | `invalid file`, `changed before first take`, `changed between segments`, `changed between stage 2 and compile`, `dry run: changed between stage 1 and compile`, `changed before a retry`, `changed during a pause, then continue`, `edited after validate, invalid`, `edited after validate, still valid` | 0 spawns / 0 recorder starts / 0 files; `precondition_failed(demo_file_changed)` exit 6, `not_run`; the stage-1 report `demoFile.sha256` equals the new hash; manifest record order and capture call order. Every change is written to the real `demo.json` by a fake's hook at the named moment (§3.11), never keyed on a call count. `between stage 2 and compile`: `host.shutdown` received, 0 `editor.open`, 0 `capture.start`, every segment `not_run`. Dry run: `dry_run_refused`, exit 6, 0 spawns, the temp-dir listing unchanged. `before a retry` (retries 1; attempt 1 fails `frames_dropped` and its `finish` writes the bytes): exactly 1 attempt directory and 1 `capture.start`, exit 6, no `retry_scheduled` event, the segment `not_run` with attempt 1 listed `failed`. `during a pause, then continue`: 0 `capture.start` after `continue`, exit 6, the segment `not_run`, the lock removed | vitest |
| SC-007 | `contracts/execution/execution-contract.test.mjs` | one `test` per §4.6 item | valid pass / invalid fail with the named error | `npm run test:contracts`; demo-ci.yml contract step |
| SC-008 | `engine-gate.test.ts` | `stage 2 refuses on buses` | `validation_failed`, exit 1, `host.shutdown` received, 0 `process.start`, 0 `editor.open`, 0 capture calls | vitest |
| SC-009 | `tests/unit/engine-segment.test.ts` | `run-time starts: the_mass`, `…bass_morph`, `…glide_line` | first item of each run-time ramp = the fake `param.get` value at the clearing point; 0 `param.get` between `take_started` and `take_finished`; upload count 1, 1, 2; the 2nd `glide_line` upload after `preset.load` resolved; the absolute samples equal the single-upload expansion item by item | vitest |
| SC-010 | `engine-failures.test.ts` | `invariant after every failure case` (a `describe.each` over the SC-004 cases plus `entry_state_failed`) | `(alive && hash == baseline && notes == 0 && !processing) xor ended`, with `ended` outcome `crashed` or `killed` | vitest |
| SC-011 | `tests/unit/engine-jobs.test.ts`, `run-cli.test.ts` | `live lock refuses run / validate / metadata`, `stale lock is recovered`, `EPERM counts as live`, `reused pid counts as live and names the delete command` (an injected `PidProbe`, §3.3) | exit 6, the line names the path and the pid, the listing is unchanged; the old record is `interrupted`; ESRCH → stale and recovered; EPERM → live, exit 6; the reuse case's line equals the pinned `lockHeldLine` text including `del "<path>"` | vitest; hard kill: Lane C10 |
| SC-012 | `engine-failures.test.ts` | `frames_dropped retried`, `recorder_killed retried`, `audio_invalid not retried`, `output_unreadable not retried`, `action_failed not retried`, `every FailureCategory classified` | attempt directories counted; the 26 names listed in the test; disjoint classes; union = all | vitest + typecheck |
| SC-013 | `tests/unit/engine-records.test.ts` | `manifest after a completed run`, `attempt dirs hold record and log`, `failed attempt keeps the earlier triple`, `rollback: first rename EBUSY`, `rollback: second (WAV) rename EBUSY`, `rollback: promoted hash differs`, `rollback: log write fails`, `rollback: execution-log record throws`, `rollback that fails is a warning`, `every write inside the project` | `expectedPath(kind, id)` (`src/project/kinds.ts:160-165`); in every `rollback:` case, after a first completed run recorded a triple: the SHA-256 of the three target files and their three manifest hashes equal their values before the second run, no `*.prev-*` file remains, the attempt is `artifact_write_failed`; the fs seam throws at the named call only (by path and operation, not by call count); `rollback that fails` (the restore rename also throws): warning `promotion_rollback_failed` in the attempt log, the run record and the report, and `pm.status()` shows the segment's entries not `current`; the fs-seam path log is inside `projectDir` | vitest |
| SC-014 | `tests/unit/source-scan.test.ts` (modified), scripts | `engine imports no child_process / network module` | regex scan of `src/engine/**`; `check:no-ai`, `check:plugin-names`, `no-input-injection.mjs` exit 0 | vitest + the demo-ci lint steps |
| SC-015 | `tests/unit/run-cli.test.ts`, `run-gate-cli.test.ts` (modified) | `usage and help pinned`, `each exit code`, `no run-configuration`, `invalid run-configuration names the pointer`, `precondition after segment 1 (demo changed / window_off_output)`, `validate falls back`, `stage-1 path imports no host module` | as spec :1066-1078; the static graph of `src/cli/run-command.ts` reaches no `src/host/{launcher,client,adapter,index}.ts`, no `src/capture/{controller,seams}.ts`, no `src/metadata/index.ts` | vitest |
| SC-016 | `lane-c10.mjs` | `sc016` | listing `identical`; every seed `sha256Before == sha256After`; session dirs under `os.tmpdir()` with marker; the Profundum seed present (else exit 2); written paths inside the lane project or the session dirs | Lane C10 |
| SC-017 | demo-ci.yml `orchestrator-windows` | typecheck, lint, test, contract tests | green on the roadmap PR | CI (user), PENDING-CI |
| SC-018 | `engine-jobs.test.ts`, `run-cli.test.ts` | `event sequence for two segments`, `every events line validates`, `listener order equals the file lines`, `report text pinned`, `progress lines pinned` | `toEqual(PINNED_TYPES)`; `parseRunEvent` per line; a listener's received events deep-equal the parsed `run-events.jsonl` lines, in order (FR-057); `toBe(PINNED_REPORT)`; the stderr lines of a two-segment run equal `PINNED_PROGRESS` (one `progressLine` per segment-level event, FR-063) | vitest |
| SC-019 | `lane-c10.mjs` | `sc019` | 3 runs of the fixture reference, exit 0, completed, null ≤ −80 dB, equal views | Lane C10 |
| SC-020 | `tests/unit/engine-pause-abort.test.ts`, `run-cli.test.ts` | `abort mid-take`, `abort while capture.start is pending`, `pause while capture.start is pending`, `pause mid-take then continue`, `abort while paused mid-segment`, `abort during promotion`, `pause between segments`, `stdin pause/continue/abort`, `unknown stdin line`, `SIGINT seam`, `SIGBREAK seam`, `production signal binding` | fake-clock times: `schedule.clear` and `transport.panic` ≤ 1000 ms after the call; recorder ended and loop stopped ≤ `quitGraceMs + 2000`; every cleanup step logged; 0 notes; record `aborted` / `paused`; exit 5; lock gone. `abort mid-take` and `abort during promotion` (FR-052): no file under `media/segments/<active id>/` changed (SHA-256 listing before and after) and no replay kind recorded for the active segment by this run. `… while capture.start is pending` (scripted capture whose `start` settles 5 s of fake time later): `schedule.clear` then `transport.panic` ≤ 1000 ms after the call, `capture.abort` called, 0 `schedule.upload` and 0 `preset.load` after the call. `abort while paused mid-segment`: 0 further `capture.start`, record `aborted`, exit 5, lock removed. `unknown stdin line` (`foo`): exactly one stderr line `krate-demo run: ignored stdin line 'foo' (pause, continue, abort)`, and the run goes on to exit 0. `process.listenerCount('SIGINT')` +1 during, back after; `process.emit('SIGINT')` aborts | vitest; real timings: Lane C10 |
| SC-021 | `engine-log.test.ts` | `notification warning flows to log, record and report` | the warning name in all three | vitest |
| SC-022 | `engine-gate.test.ts` | `tailSamples reaches pluginInfo and stage 2` | `pluginInfo().tailSamples === fake value`; the stage-2 `validate` spy got `pluginFacts.tailSamples` | vitest |
| SC-023 | `tests/unit/engine-api-types.test.ts`; `engine-gate.test.ts` | type-level; `compile gets the stage-2 object`; `a compile seam returning a hand-built CompiledDemo is refused`; `compile's result is frozen` | `expectTypeOf<Parameters<ExecutionEngine['run']>>()` contains neither type at any depth (a recursive `DeepContains` helper); `// @ts-expect-error` lines; the runtime `compile` spy (wrapping and delegating to the real one) called once `toBe(stage2.validated)`; the dry run calls it once with stage 1; a seam returning a hand-built object, or the real result of another `ValidatedDemo`, ends the run by §3.9's last row with 0 `editor.open`, 0 `capture.start`, 0 `schedule.upload` (dry run: no outline); a write into any nested member of a real result throws `TypeError` | typecheck + vitest |
| SC-024 | `engine-modes.test.ts` | `orphans forgotten on full run`, `…on resume`, `dry run forgets nothing`, `forget refused ends the run exit 4` | `forget` spy calls; `forgotten[]`; `status` has no `:s2` and no entry is blocked by a reason naming `:s2`; the files are still on disk. `forget refused` (the `pm.forget` seam throws): category `artifact_write_failed`, state `failed`, exit 4, 0 `capture.start`, every segment `not_run` | vitest |
| SC-025 | `engine-segment.test.ts` | `late preset fails and later actions unrun`, `late live action is not issued`, `next piece schedule_in_past`, `in-time preset runs later actions` | no upload holds a later action's item; `not_run`; the first two cleanup calls; applied samples = single upload. `late live action` (the fake clock's `process.stats` jumps 60 ms past the target): `action_failed`, 0 `preset.load` received, later actions `not_run`, `live` = `{latenessMs}` with `latenessMs > 50`. `in-time preset`: the log's `live` holds `issueSample`, `issuedAt`, `completedAt`, `completionSample` and `latenessMs ≤ 50` (FR-025) | vitest |
| SC-026 | `engine-segment.test.ts`, `run-configuration.test.ts` | `audible intervals default`, `600`, `0`, `refuses -1 / 1.5 / "250"`, `audibleWindowMs stays out of the demo-file contract`, `window change re-runs on resume` | interval lists; exit 2 with `/audibleWindowMs`; the three §4.7 checks (no schema key at any depth; FORMAT.md's and `src/validator/`'s occurrence lists pinned); the resume re-runs | vitest |
| SC-027 | `engine-log.test.ts` | `deterministic view` | `deterministicViewExclusions()` equals the pinned list; views equal for the excluded members only; different for `outcome`, check `name/pass/bar`, `bars`, `entry.baselineSha256`, `runConfigurationSha256`, with the pointer reported | vitest |
| SC-028 | `engine-failures.test.ts` | `crash once then completes`, `crash every attempt`, `hung and killed retried`, `retries 0`, `bundle changed before the retry session` | launcher spawns 2; two attempt dirs; record embedded; exit 4; the later segment on a third session. `crash once then completes`: the fake launcher's second session reports a different post-load state hash, and attempt 1's `entry.baselineSha256` equals session 1's while attempt 2's equals session 2's (FR-076: no session's baseline is registered into another). `bundle changed`: the stub bundle's bytes change after attempt 1's crash, so the retry session's FR-003 check (FR-044) gives `precondition_failed(plugin_build_changed)`, exit 6, 1 spawn only, the segment `not_run` with attempt 1 listed | vitest |

### 7.3 Per FR (the cases that prove each one)

| FR | Proven by |
|---|---|
| FR-001 | SC-023 (`engine-api-types`, `engine-gate` `compile gets the stage-2 object`) |
| FR-002 | SC-006 `invalid file`; SC-015 `stage-1 path imports no host module` |
| FR-003 | SC-004 `failed precondition`; `engine-gate.test.ts` `input not current exits 6`, `recorder unavailable exits 6 before any spawn` |
| FR-004 | SC-008 |
| FR-005 | SC-006 `still valid` (record order); SC-013 |
| FR-006 | SC-006 (`changed before first take`, `between segments`, `between stage 2 and compile`, the dry-run case, `before a retry`, `during a pause, then continue`), SC-015 (demo changed before segment 2) |
| FR-007 | `engine-gate.test.ts` `demo.json read only by inputs, compile and rehash`: `node:fs` and `node:fs/promises` mocked with delegating wrappers that count reads keyed by `demo.json`'s resolved path (§3.11); reads = 1 (stage 1) + 1 (`compile`) + one per attempt (3 in the retry scenario), and 1 + 1 for a dry run |
| FR-008 | SC-022 |
| FR-009, FR-010 | `run-configuration.test.ts` (missing / unreadable / invalid / version 2 / pointer); SC-015 |
| FR-011 | `engine-segment.test.ts` `seeds and zoomSeed passed unchanged` (an `openHost` spy compares by reference); `metadata-command.test.ts` `the project's run-configuration.json seeds both host sessions` |
| FR-012 | every engine test injects the seams; `engine-api-types` checks the `EngineDeps` member names |
| FR-013, FR-077 | SC-002 item 6; `run-cli.test.ts` |
| FR-014 | SC-002 item 1; `engine-modes.test.ts` `dry run outline` (pinned outline for the profundum fixture) |
| FR-015 to FR-018 | SC-002 |
| FR-019 to FR-021 | `engine-segment.test.ts` `reset verified`, `reset hash differs → entry_state_failed`, `entry preset refused → path /entry/presetId`, `entry parameter refused → /entry/parameters/1`, `entry.state embedded` |
| FR-022 | SC-009; `engine-segment.test.ts` `restingValue matches resolveSegment`; `start values with two clearing actions` (`load_preset A`, a set of `X`, a non-automatable set `M` opening a span with a run-time ramp of `Y`; the fake host keeps a value per parameter that `preset.load` resets to the preset's values and `param.set` overwrites, and answers `param.get` for `Y` from a function of that state: the run-time start equals the value after A, X, M in file order, and differs from the value a resting-values-first order would give); `runTimeStarts in the log` (for `the_mass`, `bass_morph` and `glide_line`, the log's `runTimeStarts[]` equals `{parameter, clearedBy ('entry' or the clearing action's path), value, valueString, transitionPath}` from the fake `param.get`), also with entry parameters before the clearing set; `engine-start-values.test.ts` `clearedBy names the last clearing action`; `engine-modes.test.ts` `dry run outline: entry parameters do not hide the action that cleared` |
| FR-023 | `engine-segment.test.ts` `TakeRequest fields` (scripted capture records the request; `env` is the request env, not `process.env`) |
| FR-024, FR-025 | SC-009, SC-025 (all three FR-025 failure branches: late, not completed, `schedule_in_past`; and the `live` members); `tests/unit/engine-pieces.test.ts` (pure: cut by action index, rebasing equality at 44.1/48/96 kHz, `gridMs`, transition mapping) |
| FR-026 | SC-026; `engine-segment.test.ts` `marker effective sample after a delayed live action`: a marker 100 ms after a `load_preset` whose fake completion lands 200 ms after its sample; `TakeContent.markers[k].sample` equals the completion sample and `live.delayedBy` is the 100 ms difference in samples, although that marker's compiled `holdable` is false; a marker with no earlier live action keeps `contentStartSample + m.sample` |
| FR-027 | `engine-records.test.ts` `promoted hash mismatch → artifact_write_failed` (checked before any rename: no target touched) and the SC-013 `rollback:` cases |
| FR-028 | `source-scan.test.ts` `engine sets parameters only through the adapter` (no `presentation.*` call other than open/close/info in `src/engine`) |
| FR-029 | SC-021 |
| FR-030 | SC-014 |
| FR-031 to FR-035 | SC-005; `engine-log.test.ts` `host.ready copied into every attempt log` |
| FR-036 | `engine-log.test.ts` `log failing its schema is artifact_write_failed and not recorded` |
| FR-037 | `engine-log.test.ts` `finding form and report rendering` |
| FR-038, FR-076 | SC-027 |
| FR-039 | SC-004, SC-012 (the category table drives a `describe.each`) |
| FR-040, FR-041 | SC-025; `engine-failures.test.ts` `entry_state_failed runs no action, later segments run` |
| FR-042, FR-043 | SC-004, SC-010, SC-020 |
| FR-044 to FR-046 | SC-012, SC-028 (incl. the per-session baseline and the bundle check of the retry session) |
| FR-047 | SC-015 (`window_off_output` at segment 2); `engine-failures.test.ts` `configuration category from capture.start ends the run exit 6` (one per the 5 take-level names) |
| FR-048 | `engine-jobs.test.ts` `final state per outcome` and `stage-1 / lock_held write no record` |
| FR-049, FR-050, FR-073, FR-075 | SC-020 (incl. `abort while capture.start is pending`, `abort while paused mid-segment`, `unknown stdin line`) |
| FR-051, FR-052 | SC-020 (FR-052's "no promoted file for the active segment": `abort mid-take`, `abort during promotion`) |
| FR-053 to FR-057 | SC-011, SC-018; `engine-jobs.test.ts` `listener that throws is a warning` |
| FR-058 to FR-060 | SC-013 |
| FR-061 to FR-063 | SC-015, SC-018 |
| FR-064 to FR-066 | `tests/unit/reference-files.test.ts` (§3.14): each directory's snapshot exists (else the case fails naming the path) and hashes as its README states; both files pass `validateDemo` with their snapshots; the fixture file uses only `output.gain` and notes and has ≥ 2 segments; Profundum has ≥ 3 segments, set, ramp, sweep, wait, notes, pattern or chord, entry preset and parameters, and exactly one mid-segment `load_preset`; the silence rule is computed from `resolveSegment` (every earlier note-off + release allowance and every earlier transition end < the preset's cursor); the three DS14 parameter values (and `morph.mod_source` Off) are in every entry and are set again after the mid-segment load; the silent window equals the README's table; `run-configuration.json` is valid and holds the seed member for member as lane C9's Profundum `seeds` entry (`lane-c9-takes.json`) and `videoSize` 960 x 600 / 600 x 400 |
| FR-067 | SC-014 |
| FR-068 | `engine-records.test.ts` `every write inside the project`; review of the helpers (all use `useTempDir`) |
| FR-069 | SC-007 (wrong version per schema); `run-configuration.test.ts` `version 2 refused by name` |
| FR-070 | SC-024 (incl. `forget refused ends the run exit 4`) |
| FR-071 | SC-004 (open / close cases); `engine-failures.test.ts` `editor close failure in cleanup aborts the session` |
| FR-072 | SC-012 `every FailureCategory classified` + typecheck |
| FR-074 | SC-026 |

### 7.4 The failing test comes first

The task list writes every engine test before the module it covers. The first run of each must fail on an assertion, not only on a missing import. The orchestrator-side rule is the same as for C++: no gate is green until the test was seen red.

### 7.5 Modified tests

| File | Change |
|---|---|
| `tests/unit/run-gate-cli.test.ts` | `RUN_LINE` (:21) and the exit-3 case (:73) go. `RUN_USAGE` (:22) takes FR-061's line. The :117-140 graph case is rewritten for `src/cli/run-command.ts` with `{dynamic: false}`; the forbidden list adds `src/capture/controller.ts` and `src/capture/seams.ts`. A runtime companion case runs an invalid file through `runRunCommand` with the fake launcher and asserts 0 spawns |
| `tests/unit/source-scan.test.ts:161-200` | `child_process` allowed only under `src/host/` and in `src/capture/seams.ts` (unchanged). A new case: `src/engine/**` imports none of `node:net`, `node:http`, `node:https`, `node:dgram` |
| `tests/unit/format-doc.test.ts:417` | Also pins `entry_state_failed` in "Failed actions" |
| `tests/unit/capture-takes.test.ts:166-330` | Imports the extracted rig. Its assertions are unchanged |

---

## 8. Build integration

| Item | Change |
|---|---|
| `package.json:13` `test:contracts` | Appends `"contracts/execution/*.test.mjs"` |
| `package.json` other scripts | None. `test`, `typecheck` and `lint` pick the new files up by their globs |
| `.github/workflows/demo-ci.yml:110` | The contract-tests command line appends `"contracts/execution/*.test.mjs"`. The error text (:111) and the count step's label (:113) gain "execution" |
| `tools/hooks/guard-ci-gates.js:124-127` | The `demo-ci.yml` NODE_SUITES entry appends `'contracts/execution/*.test.mjs'`. `tools/lint-gate-mirrors-ci.js` then sees the mirror match (it compares quoted globs with `*`) |
| `tests/unit/contract-globs.test.ts` | No change. It checks that every `test:contracts` glob names existing files, so it fails until `execution-contract.test.mjs` exists. That makes it the failing-first test of the contract task |
| `apps/krate-demo/probes/checks/no-input-injection.mjs:15-30` | `ROOTS` gains `{ root: 'specs/krate-demo-phase10/evidence', exts: ['.js', '.mjs', '.json'] }` |
| `tools/lint-demo-no-ai.js` | No change (`src/` is already scanned; `RECORDER_ALLOWANCE = []`, :71) |
| `tools/lint-demo-plugin-names.js` | No change. The new engine code holds no plugin name. The reference files live under `tests/fixtures/`, a directory the lint skips (`SKIP_DIRS`, `tools/lint-demo-plugin-names.js:29`), as it skips the existing `profundum/` fixture |
| CMake | No change (no C++) |
| clang-tidy | No target change (no C++) |
| `tools/affected-tests.js`, `tools/tidy-changed-files.js`, `tools/header-consumers.js` scan roots | No change (no C++) |
| `.gitignore` | `specs/krate-demo-phase10/evidence/records/lane-c10/listing-*.json` (local only, as lane C9) |
| `tests/fixtures/demo-files/fixture-reference/plugin-metadata.json` | New committed fixture, produced once by the real generator on the build-tree fixture plugin (§3.14 steps 1-3: `krate_demo_host` and `KrateDemoFixture` only, installs checked off, never a plugin bundle that installs). `reference-files.test.ts` fails when it is missing |

**Local commands for the build stage**, run from `apps/krate-demo`: `npm run typecheck`, `npm run lint`, `npm test`, `npm run test:contracts`, `npm run check:no-ai`, `npm run check:plugin-names` and `node probes/checks/no-input-injection.mjs`. No C++ gate exists in this phase, so `tools/run-gate.js` is not used. vitest uses its own worker pool. One heavy job runs at a time.

---

## 9. Plugin-side changes

**None.** No change to any plugin, the shared plugin code, the native demo host (`apps/krate-demo/host/`) or the fixture plugin. The phase needs:
- no pluginval run;
- no `tools/gen-screenshots.js` run;
- no editor-baseline, state-path, allocation or block-rate lint change.

Profundum and the fixture plugin are only built (lane B10) and loaded by explicit path (lane C10). The one agent-run native step is the fixture snapshot of §3.14: `krate_demo_host` and `KrateDemoFixture` built in `build/krate-demo-probes` (neither installs anything; `checkInstallsOff` first) and `krate-demo metadata` run on the build-tree bundle, which opens no editor.

---

## 10. Lanes that need the user or the main loop

No agent runs any of these. Each script lives under `specs/krate-demo-phase10/evidence/` and has an entry in `evidence/lanes.md`, in the form of `specs/krate-demo-phase9/evidence/lanes.md`: Lane / SC / Why a lane / What the runner and user do first / Exact command / What it runs / Record / Pass / Status, plus "Order and stop rule" and "PENDING-CI".

**Shared rules**
- Each script takes no argument, reads no stdin except the run it drives, asks nothing and opens no socket.
- A failed precondition is exit 2 with the cause named, before anything is launched or written.
- `lane-common.mjs` re-exports Phase 9's `busyMachine`, `requireTool`, `sha256File`, `writeJson`, `headCommit`, `listing`, `compareListings`, `checkInstallsOff`, `PHASE_TREE`, and adds `RECORDS_DIR`, `phaseBase()` (reading `records/start.md`) and `requireLaneB10ForHead()`.

### 10.1 Lane B10: the phase build (main loop)

| Field | Value |
|---|---|
| SC | None of its own: lane C10 checks against it |
| What the user does first | Nothing. Installs are OFF in `build/krate-demo-probes` and are checked first |
| Runner preconditions (exit 2) | `busyMachine()` null; CMake answers; `checkInstallsOff` (both install lines OFF); `tools/check-build-warnings.js` present; HEAD and the phase base readable |
| Command | `node specs/krate-demo-phase10/evidence/lane-b10-build.mjs` |
| What it runs | `"C:/Program Files/CMake/bin/cmake.exe" --build build/krate-demo-probes --config Release --target Profundum krate_demo_host krate_demo_host_tests KrateDemoFixture -- -m:2 /nr:false`, then `node tools/check-build-warnings.js <log>`, then the four binaries recorded with SHA-256 (as `specs/krate-demo-phase9/evidence/lane-b9-build.mjs:35-51`) |
| Record | `evidence/records/lane-b10/build.log`, `result.json` |
| Pass | `lane-b10-build: PASS <n>/<n> checks` |

### 10.2 Lane C10: replay on the desktop (main loop, unattended on the user's prepared desktop)

| Field | Value |
|---|---|
| SC | SC-001, SC-003, SC-011 (hard kill), SC-016, SC-019, SC-020 (real timings) |
| What the user does first | Unlock the desktop and leave it. Turn Windows notifications off (Do Not Disturb). Make sure the editor opens on the primary monitor. Have FFmpeg on `PATH` or in `KRATE_DEMO_FFMPEG`. `npm ci` already run in `apps/krate-demo` |
| Runner preconditions (exit 2, nothing launched) | Windows; an unlocked desktop (notification state neither `QUNS_NOT_PRESENT` nor `unknown`); `busyMachine()` null; FFmpeg found by the controller's `locateTools`; `requireLaneB10ForHead()`; both reference projects' inputs exist; the Profundum reference `run-configuration.json` holds the update-state seed member for member (FR-064) |
| Command | `node specs/krate-demo-phase10/evidence/lane-c10.mjs` |
| What it runs | (1) `system-listing.mjs --out` before. (2) Profundum project in `F:/tmp/krate-demo-phase10/profundum/`: `krate-demo init --module <B10 Profundum.vst3>`, copy the reference `demo.json` and `run-configuration.json`, `metadata --host <B10 host> --sidecar <sidecar>`, `validate`, then 5 × `run --host <exe>` (SC-001). (3) Fixture project in `F:/tmp/krate-demo-phase10/fixture/`: the same with the fixture bundle, then 3 × `run` (SC-019). (4) In each project, `run --segment <segment 2 id>` (SC-003). (5) One more Profundum `run`, with `pause`, `continue` and `abort` written to its stdin (from the second take's `take_started` event line on stderr: `pause`; after `paused`: `continue`; after the next `take_started`: `abort`); every write time is recorded (SC-020). (6) One more run killed with `taskkill /F /PID <node pid>` 2 s after a `take_started`; 5 s later no `krate_demo_host.exe` or `ffmpeg.exe` with that run's session or parent remains (process listing); then `run --resume` must exit 0 (SC-011). (7) `system-listing.mjs --out` after, then `--compare`; every run record's `hostSessions[].record.seeds` has `sha256Before == sha256After`; every session dir lies under `os.tmpdir()` with its marker; the two `metadata` commands run with `TEMP` and `TMP` under `F:/tmp/krate-demo-phase10/metadata-tmp` and their sessions' seeds are checked too (SC-016). (8) `node specs/krate-demo-phase10/evidence/null.mjs` over the recorded WAVs: worst-channel null per pair and segment, reference floors, the live actions' silent windows. (9) The deterministic views compared through the engine's exported `compareDeterministicViews`, on logs loaded with `readExecutionLog` (never a plain `JSON.parse`, FR-069) |
| Record | `evidence/records/lane-c10/`: per run its `run-record.json`, `run-events.jsonl`, the per-segment `execution-log.json` and `capture-record.json`; `null.json`; `deterministic-views.json` (the exclusion list and the comparison); `pause-abort.json` (each stdin write time, the protocol-log times of `transport.panic`, recorder exit and loop stop); `hard-kill.json`; `sessions.json`; `listing-before.json` and `listing-after.json` (local, `.gitignore`); `result.json` (pass or fail per SC). No media file enters the repo |
| Pass | `lane-c10: PASS <n>/<n> checks`. Every bar as in the SC rows. A bar is never relaxed |

**`null.mjs`**
- Imports `readWav` from `apps/krate-demo/src/capture/wav.ts:67` through Node 24 type stripping, and in the same way `readExecutionLog` (§3.10) and `readRunRecord` (§3.3) from `apps/krate-demo/src/engine/`.
- **Version first (FR-069).** Every execution log is loaded with `readExecutionLog` and every run record with `readRunRecord`, both of which check `schemaVersion` before any other member, then the schema. `lane-c10.mjs` does the same for every log and record it reads (steps 6, 7 and 9). A refusal by either is a lane precondition failure: exit 2, the file and the reason named, before any comparison.
- Aligns each WAV at `contentStartSample − wavStartSample` from the execution log.
- Computes `20·log10(rms(a−b)/rms(a))` per channel over `[contentStart, contentEnd)`. That is the form of `apps/krate-demo/tests/host-real/host-profundum.adapter.test.ts:24-25`.
- Refuses a channel whose rms(a) is below −60 dBFS (SC-001's floor).
- Never computes a digest of float samples.

### 10.3 Lane CI (user)

| Field | Value |
|---|---|
| SC | SC-017 |
| What the user does first | Opens the roadmap PR (the user opens PRs; feature-branch pushes run no CI) |
| Script | none; `orchestrator-windows` in `.github/workflows/demo-ci.yml` |
| Record | `evidence/lanes.md` "PENDING-CI" table: the run URL and the job's result, filled in by the main loop once the user reports it |

**Order:** B10, then C10, then CI. C10 refuses unless B10's record names the current HEAD and its binaries still hash as recorded. A commit after B10 means B10 runs again. **Stop rule:** a lane that fails stops the order; the cause is fixed in code and the failed lane re-runs from B10 when the fix touched code. No bar is changed.

**Not needed this phase:** pluginval, `tools/gen-screenshots.js`, voice files, an authoring trial and a CPU lane (spec :1195).

---

## 11. Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| R1 | The controller state hash changes once an editor has been open (a plugin writes UI state into its controller state). The post-cleanup reset would then fail FR-019 | Reset applies the full baseline (component and controller, `src/host/adapter.ts:288-292`). Lane C10 runs 5 + 3 complete runs, so a drift shows as `entry_state_failed` on segment 2 of the first run. The fix is a ruling (compare the component hash only), never a relaxed bar |
| R2 | A live `load_preset` lands on a different block per run, and the audio around it differs | DS14: the reference file places it in silence, and the README shows the window. `null.mjs` prints the window; the null covers the whole content interval |
| R3 | PD1's 44.1 kHz grid loses up to 9 ms of the settle margin, making `schedule_in_past` more likely after a slow preset | The reference files and the fake tests use 48 kHz (`gridMs` 1). The loss is logged per piece (`baseMs` vs the earliest item ms). Q4 asks the user |
| R4 | A pause or abort during `capture.start` (up to `startTimeoutMs`) | The hook is armed from `runAttempt` step 1 to step 12 (§3.5), so `fireClearAndPanic` and `capture.abort(reason)` run from `abort()` / `pause()` itself while `start` is pending; `capture.abort` takes the `starting` state (`src/capture/controller.ts:346-354`); every upload and live call checks `control.stopRequested()` first. SC-020's `abort while capture.start is pending` and `pause while capture.start is pending` test it |
| R5 | Polling `process.stats` every 5 ms competes with the capture's own `hostPollMs` polls | The P1-20 stdio round trip median is 32.6 µs, p99 about 140 µs (`specs/krate-demo/probes/results.md`). 200 polls a second (PD4) are well under 2 % of one core. `stats` runs on the IPC thread, never the UI thread. The wait between two polls is what costs: `waitUntil` keeps about one core busy in the orchestrator during a take (8.3 s of CPU time in 10 s, measured 2026-12-25), because no Node timer on Windows is finer than the 15.6 ms system tick |
| R6 | Windows `rename` over a media file that a player holds open, at any of the promotion's steps | Promotion is all or nothing (§3.5 step 16, PD21): hashes are checked before any rename, existing targets are backed up, and any later failure restores the backups and the manifest entries. SC-013 throws EBUSY on the first and on the second (WAV) rename, makes a hash differ, and makes the log write and the `execution-log` record fail; each asserts the earlier triple's bytes and manifest hashes are unchanged |
| R7 | The lock's pid is reused by an unrelated process after a hard kill | Treated as live (DS10 :396, spec edge case :1280). The refusal names the lock file and prints the exact `del` command (§3.3). `engine-jobs.test.ts` covers ESRCH, EPERM and reuse through the injected `PidProbe`. Lane C10's hard kill is followed at once by `--resume`, so a reuse within seconds is unlikely and would show as an exit 6 that names it |
| R8 | The capture record's `warnings` / `notificationState` vary between lane runs and leak into the log's own `warnings`, so the views differ | The log's `warnings[]` copies only the capture warning **names** (FR-029). The lane runs with Do Not Disturb on, as lane C9 did, so the names are identical run to run. A mismatch is reported by pointer |
| R9 | A `schedule.applied` arrives after `capture.finish` stopped the loop, so `confirmed` stays false for the last transition | The host sends one `schedule.applied` per upload with `final` set once every entry is applied or dropped, or at a final flush (`host/src/process_loop.cpp:955-982`; `final` in `src/host/types.ts:266`). The engine collects events until `capture.finish` resolves. A transition ending past `contentEnd` cannot pass the Phase 7 timeline |
| R10 | The ~2000-line engine grows past the "minimum code" bar | Each module above has one job. `pieces.ts`, `categories.ts` and the view are pure and unit-tested; the I/O stays in `segment.ts`, `run.ts` and `jobs.ts` |

---

## 12. Plan decisions (PD) and open questions

| PD | Decision | Refines |
|---|---|---|
| PD1 | Piece rebasing on the `gridMs` grid; piece 0 always uploaded | DS4 step 5, FR-024 |
| PD2 | Transition k of a piece ↔ `UploadSummary.transitions[k]`, counts asserted | DS5 `confirmed` |
| PD3 | `HostSessionOptions.onEvent` so that `host.ready` is seen; every log copies its session's `host.ready` | FR-034 (Q3) |
| PD4 | Live deadlines on the sample clock, polled every 5 ms through the clock seam without a timer (amended 2026-12-25: a 10 ms timer gave a mean period of 15 ms on Windows. Amended again the same day: a question no longer waits for the last answer, because a slow answer of the host, up to 29 ms, delayed it past 10 ms. On the real host without editor and recorder 0 of 19960 gaps between two questions pass 10 ms; in real takes a few do, up to 16.5 ms, when Windows does not run the thread or Node collects garbage, so by the user ruling of 2026-12-25 at least 99 % of a take's gaps are 10 ms or less; `evidence/records/poll-period.md`); completion = the first stats after `loadPreset` resolves; late → not issued | FR-025 |
| PD5 | Marker effective sample in `live`: every marker is delayed to the completion of the last must-complete live action before it, with no `holdable` condition | FR-026, DS12, Phase 7 DS8 |
| PD6 | `runId` / `attemptId` forms | DS1 |
| PD7 | `run-gate.ts` removed; host and capture loaded by dynamic `import()` after stage 1; the static graph test | SC-015 |
| PD8 | The capture rig extracted to a helper | SC-004 etc. |
| PD9 | `fake-engine-host.ts` | the vitest cases |
| PD10 | `recordValidation` and `writeFileAtomic` extracted and shared | FR-005 |
| PD11 | One lock reader for run, validate and metadata | FR-053 |
| PD12 | `ExitCode` 0..6; `runRunCommand(args, io, deps?)` | FR-062 |
| PD13 | `CliIo.stdinLines?` / `signals?` | FR-073 |
| PD14 | `capture` / `captureRecordPath` null when no take started | the Contracts list (spec :1224) |
| PD15 | `take.wavStartSample` from `host.log` `start` | the lane null |
| PD16 | Sessions are opened lazily and reused, ended by `shutdown()`, and their records embedded | DS4 step 1 |
| PD17 | One start-value pass per span, then reset and entry again, verified | DS4 step 5 |
| PD18 | Abort and pause fire FR-042 steps 1-2 synchronously, through a hook armed from `runAttempt` step 1 until `capture.finish` resolves (and `capture.abort` once `start` was called); every upload, live call and readback checks `control.stopRequested()` first | FR-050 |
| PD19 | The log's `uploads[].result` drops the session counters `uploadId` / transition numbers | the Contracts list (spec :1218), DS12 |
| PD20 | `entry.state` holds both state parts plus their combined hash | FR-021 |
| PD21 | Promotion is all or nothing: hashes checked before any rename, targets backed up, any later failure rolled back (files and manifest entries) | DS1, FR-027, FR-059 |
| PD22 | `compile` brands and freezes its result; the engine refuses a `compile` seam result that `compile` did not issue for the very `ValidatedDemo` it passed | R11, FR-012 |
| PD23 | The FR-006 rehash is step 0 of every attempt (first, retry, after `host_failed`, after a pause) | FR-006, DS2 |

**Open questions** (each has a default the build uses unless the user rules otherwise)

**Rulings 2026-12-19 (user, after the plan stage):** Q1 takes the alternative: a new DS6 name `engine_defect`, never
retried (spec DS6, DS7; it ends the segment, exit 4, like `action_failed`; the `RunCategory` union and the run-record
enums above carry it). Q2 and Q5 keep their defaults (main loop). Q3: the `onEvent` hook is allowed. Q4: accept the
grid loss and log the margin used. Q6: record the upload summary without `uploadId` and the transition numbers (PD19);
DS12's closed list stays as ruled.

1. **Q1. An error outside every expected set.** For example a `CaptureRefusal` from `start`, a transition-count mismatch, or a non-host-end `HostAdapterError` on piece 0. Default: the FR-042 cleanup, then `host.abort()`, then `host_failed(killed)`, which is retried. Alternative: a new DS6 name such as `engine_defect`, never retried.
2. **Q2. The `version_mismatch` session outcome mid-run.** Default: `host_failed(killed)`, with the true outcome kept in the embedded host-session record. `refused` maps to `crashed`.
3. **Q3. The PD3 `HostSessionOptions.onEvent` addition in `src/host/`.** The spec names no `src/host` change beyond `tailSamples`. Without it `host.ready` (and the pid) never reaches `hostEvents[]`, because it arrives before `openHostSession` resolves.
4. **Q4. The PD1 grid at 44.1 kHz** loses up to 9 ms of a live action's settle margin. Default: accept it and log it. Alternative: refuse a run configuration whose `sampleRate` is not a multiple of 1000 (exit 2).
5. **Q5. The name `audibleWindowMs`** is both the run-configuration member (default 250, DS3) and `LIMITS.audibleWindowMs` (1000, `src/validator/limits.ts:11`), which has another meaning. Default: keep both names, with a comment at each, and never import the limit into the engine. Alternative: rename the limit in the validator (a separate change).
6. **Q6. PD19:** the spec's contract says `uploads[]` holds "the host's UploadSummary". Copied whole, its session-scoped `uploadId` and transition numbers would make SC-003's equal-view bar fail by construction, and they are not in DS12's closed list. Default: record the summary without them (PD19). Alternative: add them to DS12's list, which needs a ruling because the list is closed.

---

## Review notes

Revision of 2026-12-19 after the plan challenge (lenses spec-coverage, contract-safety, dep-reality). Every blocker and major is applied in full; the minors are applied except where an item below says otherwise. No threshold was relaxed.

1. **Duplicate findings.** The two FR-006 findings (rehash once per segment) are one defect, fixed by PD23 (§3.5 step 0). The two FR-050 findings (hook armed after `capture.start`) are one defect, fixed by PD18's new arming window (§3.5 step 1, §3.8) and the `control.stopRequested()` checks.
2. **Process lifetime (dep-reality, §6.7): applied, one claim corrected.** The plan's old wording ("not detached, so they die with Node") was wrong and is replaced by the mechanism per process. The finding's statement that no job object exists is true of the repo's own code but not of the processes: libuv puts every child spawned without `UV_PROCESS_DETACHED` into a job object with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`. Phase 9 FR-015 (`specs/krate-demo-phase9/spec.md:327-339`) cites the libuv source for this, and lane C9 measured it (`records/lane-c9/result.json`, `sc012.noRecorderLeft`). The host also exits on stdin EOF (`host/src/rpc_server.cpp:245`). Lane C10 step 6 is the proof for this phase.
3. **Stale lock and pid reuse (dep-reality, §3.3): applied in part; recording the process start time is rejected.**
   - Applied: the injected `PidProbe`, vitest cases for ESRCH, EPERM and a reused pid, and the exact `del` command in `lockHeldLine`.
   - Rejected, recording the start time or image name and treating a mismatch as stale. First, the spec rules the opposite: a lock whose pid now belongs to an unrelated live process "is not stale. The refusal names the lock file, so the user can delete it" (`spec.md` DS10 :396; edge case :1280). Changing that is a spec change and needs the user's ruling. Second, Node v24 has no API that returns another process's start time or image name on Windows. Reading it needs a `child_process` call (`tasklist`, WMI) or a native addon, and FR-030 / SC-014 forbid `child_process` in `src/engine/`. If the user wants it, it is a spec question for the next grill, not a plan change.
4. **`compile` seam (contract-safety): option 1 applied, option 2 rejected.** FR-012 (`spec.md:567-574`) names `compile` as a seam "so SC-023 can observe which `ValidatedDemo` reaches `compile`". Option 2 (an `onCompile` observer) would remove a seam the spec requires. Option 1 (brand, freeze and identity check, PD22) keeps the seam and closes the hole.
5. **FR-007 read counting (spec-coverage): the path-keyed mock was chosen, not threading `EngineFs` through `loadValidationInputs` and `compile`.** The first is shared with `validate`, and the second is Phase 7's R11 check. Mocking `node:fs` and `node:fs/promises` by path (the pattern of `tests/unit/capture-record.test.ts:40-41`) counts all three read sites without changing either.
6. **Fixture snapshot (spec-coverage): the real generator's output was chosen, not a hand-built snapshot.** A snapshot hand-built from `fixture-sidecar.json` and `fixture_ids.h` would have to guess the adapter data (ranges, defaults, display tables) that the generator reads from the plugin. The generator step is agent-runnable because neither `krate_demo_host` nor `KrateDemoFixture` installs anything, and `metadata` opens no editor (§3.14).
7. **Dry-run `demo_file_changed` (spec-coverage, minor): exit 6 was chosen, not exit 1.** FR-062 defines code 6 as "ended by `precondition_failed`, whatever the reason and whenever it was raised", and `demo_file_changed` is a `precondition_failed` reason (DS6). The file was valid at stage 1, so exit 1 ("validation failed") would misstate the cause.
