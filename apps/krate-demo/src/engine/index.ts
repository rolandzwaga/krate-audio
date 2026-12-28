import * as nodeFs from 'node:fs';

import type { CaptureController } from '../capture/index.ts';
import type { FrameSource } from '../capture/seams.ts';
import { systemClock } from '../host/clock.ts';
import type { Clock } from '../host/clock.ts';
import type { HostAdapter, HostSessionOptions } from '../host/index.ts';
import type { NarrationImporter, NarrationTiming } from '../narration/index.ts';
import { validateDemo } from '../validator/gate.ts';
import type { ValidatedDemo } from '../validator/gate.ts';
import type { ValidationReport } from '../validator/report.ts';
import type { SegmentArea } from '../validator/semantic-shots.ts';
import type { Warning } from './categories.ts';
import { compile } from './compile.ts';
import type { CompiledDemo, CompiledSegment, CompileOptions, LiveAction } from './compile.ts';
import { RunControl } from './control.ts';
import * as defaults from './defaults.ts';
import { EngineError } from './errors.ts';
import { nodeEngineFs } from './fs.ts';
import type { EngineFs } from './fs.ts';
import type { Listeners, RunEvent, RunRecord } from './jobs.ts';
import { runEngine } from './run.ts';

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
  | { readonly kind: 'dry_run_refused'; readonly exitCode: 6; readonly reason: 'demo_file_changed'; readonly message: string } // section 3.9
  | { readonly kind: 'lock_held'; readonly exitCode: 6; readonly lockPath: string; readonly pid: number; readonly runId: string }
  | { readonly kind: 'ran'; readonly exitCode: 0 | 1 | 4 | 5 | 6; readonly record: RunRecord; readonly recordPath: string;
      readonly stage2Report?: ValidationReport };

export interface DryRunOutline {                                                    // FR-014
  readonly demoSha256: string;
  readonly segments: readonly {
    readonly id: string; readonly index: number; readonly durationMs: number; readonly durationSamples: number;
    readonly actionCount: number;
    readonly liveActions: readonly { readonly path: string; readonly type: LiveAction['type']; readonly atMs: number }[];
    readonly runTimeStarts: readonly { readonly path: string; readonly parameter: string; readonly clearedBy: string }[];
    readonly markers: readonly { readonly path: string; readonly marker: string; readonly atMs: number }[];
    readonly narration: NarrationTiming;                                            // krate-demo-phase14 FR-024
  }[];
  /** `narration_does_not_fit` of the outlined segments, in file order (specs/krate-demo-phase14/spec.md FR-024). */
  readonly warnings: readonly Warning[];
}

/** FR-012: every seam as data; production passes nothing. */
export interface EngineDeps {
  readonly openHost: (options: HostSessionOptions) => Promise<HostAdapter>;
  readonly createCapture: () => CaptureController | Promise<CaptureController>;
  readonly validate: typeof validateDemo;
  readonly compile: typeof compile;
  readonly clock: Clock;                                                             // src/host/clock.ts:4-10
  readonly fs: EngineFs;                                                             // plan section 3.11
  /** The engine's only way to narration (specs/krate-demo-phase14/spec.md FR-026). */
  readonly createNarration: () => NarrationImporter | Promise<NarrationImporter>;
  /** Told of a warning at once, for the CLI to print (specs/krate-demo-phase14/plan.md PD3). */
  readonly onWarning?: (warning: Warning) => void;
  /** Reads a finished recording's frames; by default the capture module's own decode (specs/krate-demo-phase23/plan.md 3.6). */
  readonly frameSource: () => FrameSource;
  /**
   * What is measured after the content of a segment, by default `seg.neededAreas ?? []`. Only lane M23 gives another
   * list; it names elements and moments and cannot change what is replayed (specs/krate-demo-phase23/plan.md PD19).
   */
  readonly neededAreas: (seg: CompiledSegment) => readonly SegmentArea[];
}

/**
 * The production `frameSource`: the decode of src/capture/seams.ts, with the FFmpeg that the recorder of a run in `env`
 * uses. Both modules are loaded at the first frame, as the seams of defaults.ts are.
 */
function recordedFrames(env: NodeJS.ProcessEnv): FrameSource {
  return {
    async *frames(video, size) {
      const { locateTools } = await import('../capture/ffmpeg-recorder.ts');
      const { productionSeams } = await import('../capture/seams.ts');
      const tools = locateTools(env, nodeFs.existsSync);
      if ('missing' in tools) throw new Error(tools.missing);
      yield* productionSeams.frameSource(tools.ffmpeg).frames(video, size);
    },
  };
}

/**
 * Demo execution engine: execute validated actions deterministically (roadmap component table,
 * `Krate-demo-roadmap.md:258`). Phase 7 built its entry point, `compile`, which takes only a validation result bound to
 * the file's hash; Phase 10 builds the replay (specs/krate-demo-phase10/plan.md section 3.1): `run` validates the file
 * itself (stage 1, then stage 2 with the loaded plugin's facts) and passes only the stage-2 result to `compile`, and
 * `pause`, `continue`, `abort` and `onEvent` drive and observe the active run. No operation takes a `ValidatedDemo` or
 * a `CompiledDemo` from outside this module (R11), and `run` refuses a `compile` result that `compile` did not issue
 * for the very `ValidatedDemo` it passed (PD22), so a hand-built or edited schedule never reaches the host (roadmap
 * :2107-2108).
 */
export interface ExecutionEngine {
  readonly component: 'engine';
  compile(validated: ValidatedDemo, options: CompileOptions): Promise<CompiledDemo>; // Phase 7, kept
  run(request: RunRequest): Promise<RunResult>;
  pause(): void;
  continue(): void;
  abort(reason: string): void;
  onEvent(listener: (event: RunEvent) => void): () => void;
}

/**
 * The engine over `deps` merged on the production seams (plan section 3.1 "Defaults (production)"). One run at a time:
 * a second `run()` while one is active throws `EngineError('run_in_progress')`. `pause`, `continue` and `abort` act on
 * the active run's control and are no-ops when no run is active.
 */
export function createExecutionEngine(deps?: Partial<EngineDeps>): ExecutionEngine {
  const merged: Omit<EngineDeps, 'frameSource'> = {
    openHost: deps?.openHost ?? defaults.openHost,
    createCapture: deps?.createCapture ?? defaults.createCapture,
    validate: deps?.validate ?? validateDemo,
    compile: deps?.compile ?? compile,
    clock: deps?.clock ?? systemClock,
    fs: deps?.fs ?? nodeEngineFs,
    createNarration: deps?.createNarration ?? defaults.createNarration,
    neededAreas: deps?.neededAreas ?? ((seg) => seg.neededAreas ?? []),
    ...(deps?.onWarning === undefined ? {} : { onWarning: deps.onWarning }),
  };
  const listenerSet = new Set<(event: RunEvent) => void>();
  let active: RunControl | null = null;

  return {
    component: 'engine',
    compile,
    async run(request) {
      if (active !== null) throw new EngineError('run_in_progress', 'this engine is already running a demo file');
      const control = new RunControl();
      active = control;
      try {
        // onError: runEngine wraps it to record each listener's throw as a `listener_failed` warning of the run.
        const listeners: Listeners = { listeners: listenerSet, onError: () => undefined };
        const frameSource = deps?.frameSource ?? (() => recordedFrames(request.env));
        return await runEngine(request, { ...merged, frameSource }, control, listeners);
      } finally {
        active = null;
      }
    },
    pause() {
      active?.requestPause();
    },
    continue() {
      active?.requestContinue();
    },
    abort(reason) {
      active?.requestAbort(reason);
    },
    onEvent(listener) {
      listenerSet.add(listener);
      return () => {
        listenerSet.delete(listener);
      };
    },
  };
}

export { failureOutcome } from './failure.ts';
export { deterministicView, deterministicViewExclusions, compareDeterministicViews } from './execution-log.ts';
