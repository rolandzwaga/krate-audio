// The run loop (specs/krate-demo-phase10/spec.md DS2 to DS11, FR-002 to FR-016, FR-048, FR-053 to FR-056, FR-062,
// FR-070, FR-077; plan section 3.4): request check, run configuration, stage 1, segment ids, dry run, lock, run record,
// preconditions, session, stage 2 and `compile`, record, forget orphans, selection, segments, end-of-run cleanup, the
// final state and the exit code. `RunControl` lives in control.ts (tasks.md correction 1). Signature frozen by tasks.md
// T002; the body is T050's. The host adapter and the capture controller are reached only through `deps` (PD7): this
// module imports host and capture modules as types only, and narration likewise (specs/krate-demo-phase14/spec.md FR-026).

import * as path from 'node:path';

import type { CaptureController } from '../capture/index.ts';
import type { CliIo } from '../cli/run.ts';
import { loadValidationInputs, recordValidation, requireCurrentInputs } from '../cli/validation-inputs.ts';
import type { HostAdapter } from '../host/index.ts';
import type { PresentationSchemaDocument } from '../host/presentation-types.ts';
import { bundleSha256 } from '../metadata/bundle-hash.ts';
import type { NarrationImporter, VoiceTimings } from '../narration/index.ts';
import { openProject, ProjectError } from '../project/index.ts';
import type { ArtifactKind, ProjectManager } from '../project/index.ts';
import { canonicalJson } from '../project/canonical.ts';
import { expectedPath } from '../project/kinds.ts';
import type { ValidatedDemo, ValidationContext } from '../validator/gate.ts';
import type { ValidationReport } from '../validator/report.ts';
import { runExitCode } from './categories.ts';
import type { RunCategory, RunStop, Warning } from './categories.ts';
import { cleanupAttempt } from './cleanup.ts';
import { compiledFrom } from './compile.ts';
import type { CompiledDemo, CompiledSegment } from './compile.ts';
import type { RunControl } from './control.ts';
import { EngineError } from './errors.ts';
import { readExecutionLog } from './execution-log.ts';
import type { DryRunOutline, EngineDeps, RunRequest, RunResult } from './index.ts';
import { newRunId, readLockState, recoverStale, removeLock, RunJournal, takeLock } from './jobs.ts';
import type { Listeners, LockState, RunLock, RunRecord, RunRecordDraft } from './jobs.ts';
import { planNarration } from './narration-plan.ts';
import type { RunNarration } from './narration-plan.ts';
import { readRunConfiguration } from './run-configuration.ts';
import type { RunConfigurationFile } from './run-configuration.ts';
import { openSession, runSegmentWithRetries } from './segment.ts';
import type { RunContext, SegmentRunResult, SessionHandle } from './segment.ts';

/** The replay kinds a segment's triple is recorded as (DS13), in the order FR-070 forgets them. */
const REPLAY_KINDS: readonly ArtifactKind[] = ['execution-log', 'plugin-audio', 'screen-recording'];

/** What the loaded plugin says of its presentation. */
interface LivePresentation {
  /** Null when it gave none. */
  readonly schema: PresentationSchemaDocument | null;
  /** Its own documents for stage 2, in place of the snapshot's; both undefined without the API. */
  readonly context: Required<Pick<ValidationContext, 'presentationSchema' | 'presentationCapabilities'>>;
}

/** What the segments run with after an accepted stage 2; a revalidation replaces all of it. */
interface Stage2Accepted {
  readonly narration: RunNarration;
  readonly compiled: CompiledDemo;
  readonly reportSha256: string;
}

function messageOf(error: unknown): string {
  if (error instanceof EngineError) return `${error.name_}: ${error.message}`;
  return error instanceof Error ? error.message : String(error);
}

function isEngineError(error: unknown, name: EngineError['name_']): boolean {
  return error instanceof EngineError && error.name_ === name;
}

/** FR-013, FR-077 (plan section 3.1 "Rules"): refused before anything is read. */
function checkRequest(request: RunRequest): void {
  const ids = request.segmentIds ?? [];
  if (request.mode === 'resume' && ids.length > 0) {
    throw new EngineError('invalid_request', 'mode resume takes no segment ids (--resume cannot be combined with --segment)');
  }
  if (request.mode === 'segments' && ids.length === 0) {
    throw new EngineError('invalid_request', 'mode segments needs at least one segment id');
  }
  if (request.dryRun && request.mode === 'resume') {
    throw new EngineError('invalid_request', 'a dry run cannot resume (--dry-run cannot be combined with --resume)');
  }
}

/** The run's `lock_held` result. An unreadable lock names no run: pid 0 and an empty run id. */
function lockHeld(state: LockState, fallbackPath: string): RunResult {
  if (state.kind === 'live' || state.kind === 'stale') {
    return { kind: 'lock_held', exitCode: 6, lockPath: state.path, pid: state.lock.pid, runId: state.lock.runId };
  }
  return { kind: 'lock_held', exitCode: 6, lockPath: state.kind === 'unreadable' ? state.path : fallbackPath, pid: 0,
    runId: '' };
}

// ---- The dry-run outline (FR-014) ----------------------------------------------------------------------------------

const ACTION_PATH = /\/actions\/(0|[1-9][0-9]*)$/;

function actionIndex(pointer: string): number {
  const m = ACTION_PATH.exec(pointer);
  if (m === null) throw new EngineError('invariant', `${pointer} is not an action path`);
  return Number(m[1]);
}

/**
 * The clearing action of the span holding transition `i`: the rule of `clearingActionOf` in src/engine/start-values.ts
 * (the run-time reads' `clearedBy`), applied without a host so the outline names what the run will log.
 */
function clearedByOf(seg: CompiledSegment, i: number): string {
  let first = 0;
  for (const s of seg.spans) if (s <= i) first = s;
  const opening = seg.transitions[first];
  if (opening === undefined) throw new EngineError('invariant', `${seg.id}: span ${String(first)} has no transition`);
  const openingJ = actionIndex(opening.path);
  const loads = seg.liveActions.filter((l) => l.type === 'load_preset' && actionIndex(l.path) < openingJ);
  const lastLoad = loads.at(-1);
  const previous = first > 0 ? seg.transitions[first - 1] : undefined;
  const previousJ = previous === undefined ? -1 : actionIndex(previous.path);
  const loadSincePrevious = lastLoad !== undefined && actionIndex(lastLoad.path) > previousJ;
  const entryClearsNothing = seg.entry.presetId === undefined && seg.entry.parameters.length === 0;
  if (opening.kind === 'immediate' && !loadSincePrevious && (first > 0 || entryClearsNothing)) return opening.path;
  return lastLoad?.path ?? 'entry';
}

/** The `narration_does_not_fit` warnings of the given segments, in their order (specs/krate-demo-phase14/spec.md FR-022). */
function warningsOf(narration: RunNarration, segments: readonly CompiledSegment[]): Warning[] {
  return segments.flatMap((s) => narration.warnings.get(s.id) ?? []);
}

function outlineOf(compiled: CompiledDemo, selected: readonly CompiledSegment[], narration: RunNarration): DryRunOutline {
  const timingOf = (id: string): DryRunOutline['segments'][number]['narration'] => {
    const timing = narration.timings.get(id);
    if (timing === undefined) throw new EngineError('invariant', `segment ${id} has no narration timing`);
    return timing;
  };
  return {
    demoSha256: compiled.demoSha256,
    segments: selected.map((seg) => ({
      id: seg.id, index: seg.index, durationMs: seg.durationMs, durationSamples: seg.durationSamples,
      actionCount: seg.actionCount,
      liveActions: seg.liveActions.flatMap((l) => (l.type === 'load_preset'
        ? [{ path: l.path, type: 'load_preset' as const, atMs: l.atMs }] : [])),
      runTimeStarts: seg.transitions.flatMap((t, i) => (t.fromAtRunTime === true && 'parameter' in t
        ? [{ path: t.path, parameter: t.parameter, clearedBy: clearedByOf(seg, i) }] : [])),
      markers: seg.markers.map((m) => ({ path: m.path, marker: m.marker, atMs: m.atMs })),
      narration: timingOf(seg.id),
    })),
    warnings: warningsOf(narration, selected),
  };
}

/** The R11 guard (plan section 3.1, PD22): only what `compile` issued for this very `ValidatedDemo` is replayed. */
function requireIssuedFor(result: CompiledDemo, validated: ValidatedDemo): void {
  if (compiledFrom(result) !== validated) {
    throw new EngineError('invariant', 'compile seam returned a CompiledDemo that compile did not issue for this ValidatedDemo');
  }
}

// ---- runEngine -----------------------------------------------------------------------------------------------------

/** Plan section 3.4's sixteen steps. Every exit path after the lock goes through `journal.flush()` and `removeLock`. */
export async function runEngine(request: RunRequest, deps: EngineDeps, control: RunControl,
  listeners: Listeners): Promise<RunResult> {
  // 1. The request.
  checkRequest(request);

  // 2. The run configuration (FR-009): any refusal is a usage error, before anything else is read.
  const cfgRead = await readRunConfiguration(request.projectDir, deps.fs);
  if (!cfgRead.ok) {
    const at = cfgRead.pointer === undefined ? '' : ` at ${cfgRead.pointer === '' ? '/' : cfgRead.pointer}`;
    return { kind: 'usage', exitCode: 2, message: `${cfgRead.path}: ${cfgRead.reason}${at}: ${cfgRead.message}` };
  }
  const cfg = cfgRead.configuration;

  // 3. Stage 1 (FR-002): its bytes are the only read of demo.json before compile (FR-007).
  const io: CliIo = { cwd: request.projectDir, env: request.env, stdout: () => undefined, stderr: () => undefined };
  // An input that is not current is FR-003's first precondition, after the lock (`preconditions`), not a refusal here.
  const inputs = await loadValidationInputs(request.projectDir, io, { runConfiguration: cfg.process,
    deferCurrency: true });
  const stage1 = deps.validate(inputs.demoBytes, inputs.context);
  if (!stage1.report.valid || stage1.validated === undefined) {
    return { kind: 'stage1_failed', exitCode: 1, report: stage1.report };
  }
  const stage1Validated = stage1.validated;

  // 4. The segment ids (FR-015), before stage 2.
  const fileIds = stage1Validated.document.segments.map((s) => s.id);
  if (request.mode === 'segments') {
    const unknown = (request.segmentIds ?? []).filter((id) => !fileIds.includes(id));
    if (unknown.length > 0) {
      return { kind: 'usage', exitCode: 2, message: `unknown segment ${unknown.map((id) => `'${id}'`).join(', ')}: ` +
        `the file's segments are ${fileIds.join(', ')}` };
    }
  }
  const named = new Set(request.mode === 'segments' ? request.segmentIds ?? [] : fileIds);
  const projectDir = inputs.pm.projectDir;
  const demoFilePath = path.join(projectDir, ...expectedPath('demo-file', undefined).split('/'));
  const compileOptions = { demoFilePath, sampleRate: cfg.process.sampleRate, blockSize: cfg.process.blockSize };

  // 5. The dry run (FR-014): the narration planned with stage 1's facts, compile and the outline; no lock, no spawn, no
  // write.
  if (request.dryRun) {
    const demo = stage1Validated.document;
    const importer = await deps.createNarration();
    const narration = planNarration(importer, stage1Validated, demo, await importer.voiceTimings({ pm: inputs.pm, demo }));
    let compiled: CompiledDemo;
    try {
      compiled = await deps.compile(stage1Validated, { ...compileOptions, holds: narration.holds });
    } catch (error) {
      if (!isEngineError(error, 'demo_file_changed')) throw error;
      return { kind: 'dry_run_refused', exitCode: 6, reason: 'demo_file_changed', message: messageOf(error) };
    }
    requireIssuedFor(compiled, stage1Validated);
    return { kind: 'dry_run', exitCode: 0,
      outline: outlineOf(compiled, compiled.segments.filter((s) => named.has(s.id)), narration) };
  }

  // 6. The lock (FR-053, FR-056).
  const warnings: Warning[] = [];
  const lockState = await readLockState(projectDir, deps.fs);
  if (lockState.kind === 'live' || lockState.kind === 'unreadable') return lockHeld(lockState, '');
  if (lockState.kind === 'stale') {
    const recovered = await recoverStale(projectDir, lockState, deps.fs, deps.clock);
    if (recovered !== null) warnings.push(recovered);
  }
  const runId = newRunId(new Date());
  const lock: RunLock = { schemaVersion: 1, runId, pid: process.pid, startedAt: new Date().toISOString(),
    commandLine: [...request.commandLine] };
  if (await takeLock(projectDir, lock, deps.fs) === 'exists') {
    return lockHeld(await readLockState(projectDir, deps.fs), path.join(projectDir, 'execution', 'run.lock'));
  }

  const journal = new RunJournal(projectDir, runId, deps.fs, deps.clock, {
    listeners: listeners.listeners,
    onError: (message) => {
      warnings.push({ name: 'listener_failed', message, segmentId: null });
      listeners.onError(message);
    },
  });
  try {
    return await afterLock({ request, deps, control, cfg, cfgSha256: cfgRead.sha256, inputs, stage1Validated, named,
      projectDir, demoFilePath, compileOptions, runId, journal, warnings });
  } finally {
    try {
      await journal.flush();
    } finally {
      await removeLock(projectDir, runId, deps.fs);
    }
  }
}

interface LockedRun {
  readonly request: RunRequest;
  readonly deps: EngineDeps;
  readonly control: RunControl;
  readonly cfg: RunConfigurationFile;
  readonly cfgSha256: string;
  readonly inputs: Awaited<ReturnType<typeof loadValidationInputs>>;
  readonly stage1Validated: ValidatedDemo;
  readonly named: ReadonlySet<string>;
  readonly projectDir: string;
  readonly demoFilePath: string;
  readonly compileOptions: { readonly demoFilePath: string; readonly sampleRate: number; readonly blockSize: number };
  readonly runId: string;
  readonly journal: RunJournal;
  readonly warnings: Warning[];
}

/** Steps 7 to 16, holding the lock. */
async function afterLock(run: LockedRun): Promise<RunResult> {
  const { request, deps, control, cfg, cfgSha256, inputs, stage1Validated, named, projectDir, journal, warnings } = run;
  const fileSegments = stage1Validated.document.segments.map((s, index) => ({ id: s.id, index }));
  const listed = fileSegments.filter((s) => named.has(s.id));

  // 7. The run record and `run_started`.
  await journal.update((d) => {
    d.mode = request.mode;
    d.segmentIds = listed.map((s) => s.id);
    d.commandLine = [...request.commandLine];
    d.demoSha256 = stage1Validated.demoSha256;
    d.runConfigurationSha256 = cfgSha256;
    d.segments = listed.map((s) => ({ id: s.id, index: s.index, outcome: 'pending', category: null, reason: null,
      attempts: [] }));
    d.warnings = structuredClone(warnings);
  });
  journal.emit({ type: 'run_started', mode: request.mode, segmentIds: listed.map((s) => s.id), dryRun: false,
    pid: process.pid });

  let stop: RunStop | null;
  let pm: ProjectManager = inputs.pm;
  // The last stage 2's results (a box: TypeScript does not see a closure's assignment).
  const stage2: { report: ValidationReport | undefined; accepted: Stage2Accepted | null } = { report: undefined,
    accepted: null };
  let ctx: RunContext | null = null;
  const results: SegmentRunResult[] = [];

  try {
    // 8. The project as it is now that the lock is held: a manager writes back the manifest it opened, so the inputs' one
    // would drop what another command recorded before the lock (specs/krate-demo-phase14/plan.md PD14). Then the
    // preconditions (FR-003), in order, before any host.
    pm = await openProject(projectDir, { env: request.env });
    stop = await preconditions(run, pm);
    let capture: CaptureController | null = null;
    if (stop === null) {
      capture = await deps.createCapture();
      const preflight = await capture.preflight(request.env);
      if (preflight.ok) {
        for (const w of preflight.warnings) warnings.push({ name: w.name, message: w.message, segmentId: null });
      } else {
        stop = { kind: 'precondition', reason: 'recorder_unavailable' };
      }
    }

    if (stop === null && capture !== null) {
      // The voices, asked once for the whole run and before any host waits (specs/krate-demo-phase14/spec.md FR-019, PD11).
      const importer = await deps.createNarration();
      const voices = await importer.voiceTimings({ pm, demo: stage1Validated.document });

      // Stage 2 (FR-004, FR-008): validation with the loaded plugin's facts and schema, narration, compile, then step
      // 11, the report recorded (FR-005, tasks.md correction 6). A refused one leaves what was accepted before.
      const runStage2 = async (host: HostAdapter, live: LivePresentation): Promise<{ readonly ok: true }
        | { readonly stop: RunStop }> => {
        warnOfOtherSchema(run, live.schema);
        const info = host.pluginInfo();
        const stage2Context: ValidationContext = { ...inputs.context, ...live.context,
          pluginFacts: { buses: info.buses, tailSamples: info.tailSamples } };
        const { report, validated } = deps.validate(inputs.demoBytes, stage2Context);
        stage2.report = report;
        if (!report.valid || validated === undefined) return { stop: { kind: 'validation' } };
        const narration = planNarration(importer, validated, validated.document, voices);
        const compiledNow = await compileStage2(run, validated, narration);
        if ('stop' in compiledNow) return compiledNow;
        const recorded = await recordReport(run, pm, report, stage2Context);
        if ('stop' in recorded) return recorded;
        pm = recorded.pm;
        stage2.accepted = { narration, compiled: compiledNow.compiled, reportSha256: recorded.reportSha256 };
        return { ok: true };
      };

      const context: RunContext = {
        request, deps, cfg, cfgSha256, runId: run.runId, projectDir, demoFilePath: run.demoFilePath,
        get pm() {
          return pm;
        },
        snapshot: inputs.context.snapshot,
        pluginBuild: inputs.context.pluginBuild,
        bundlePath: inputs.pm.pluginModule,
        get validationReportSha256() {
          return acceptedOf(stage2.accepted).reportSha256;
        },
        get compiled() {
          return acceptedOf(stage2.accepted).compiled;
        },
        capture, control, journal, session: null, sessions: [], warnings,
        get narration() {
          return acceptedOf(stage2.accepted).narration.timings;
        },
        get narrationWarnings() {
          return acceptedOf(stage2.accepted).narration.warnings;
        },
        // The reset comes first: a schema generation counts within one plugin instance, and the next attempt makes a new
        // one (specs/krate-demo-phase12/plan.md PD22). A host that fails here rejects, as in every other host call.
        revalidate: async ({ host }) => {
          await host.resetToKnownState();
          return runStage2(host, await livePresentation(host));
        },
      };
      ctx = context;

      // 9. The session (plan section 3.5 `openSession`) and what stage 2 asks of its plugin: any rejection is
      // host_start_failed.
      let session: SessionHandle | null = null;
      let live: LivePresentation | null = null;
      try {
        session = await openSession(context);
        live = await livePresentation(session.host);
      } catch {
        stop = { kind: 'precondition', reason: 'host_start_failed' };
      }

      // 10. and 11. Stage 2 with its report, then 12. the orphans forgotten (FR-070).
      if (session !== null && live !== null) {
        const result = await runStage2(session.host, live);
        stop = 'stop' in result ? result.stop : await forgetOrphans(run, pm, ids(context.compiled));
      }

      // 13. The selection, its narration warnings told before the first take, and 14. the segments.
      if (stop === null) {
        const { compiled, narration } = acceptedOf(stage2.accepted);
        const selected = await selection(run, pm, compiled, importer, voices);
        for (const warning of warningsOf(narration, selected)) warn(run, warning);
        for (const { index } of selected) {
          if (await holdBetweenSegments(run) === 'abort') {
            stop = { kind: 'aborted' };
            break;
          }
          const result = await runSegmentWithRetries(context, index);
          results.push(result);
          if (result.stop !== undefined) stop = result.stop;
          if (result.runEnding) break;
        }
      }
    }
  } catch (error) {
    // Plan section 3.9's last row outside an attempt: run-ending, every remaining segment not_run (Q1).
    stop = { kind: 'failed', category: 'engine_defect' };
    await abortLiveSessions(ctx, `engine defect: ${messageOf(error)}`);
  }

  // 15. End-of-run cleanup: every live session shut down (it panics first), every ended one's record embedded.
  await endSessions(run, ctx);

  // 16. The final state, `run_ended` and the exit code.
  return finish(run, stop, results, stage2.report);
}

/** Step 8's first two checks (FR-003): the inputs current, then the bundle hash; null when both pass. */
async function preconditions(run: LockedRun, pm: ProjectManager): Promise<RunStop | null> {
  try {
    await requireCurrentInputs(pm);
  } catch (error) {
    if (error instanceof ProjectError) return { kind: 'precondition', reason: 'input_not_current' };
    throw error;
  }
  let actual: string;
  try {
    actual = bundleSha256(pm.pluginModule);
  } catch {
    return { kind: 'precondition', reason: 'bundle_missing' };
  }
  if (actual !== run.inputs.context.pluginBuild.bundleSha256) return { kind: 'precondition', reason: 'plugin_build_changed' };
  return null;
}

/** Records a warning of the run and tells the CLI of it at once. */
function warn(run: LockedRun, warning: Warning): void {
  run.warnings.push(warning);
  run.deps.onWarning?.(warning);
}

/**
 * The presentation documents of the plugin instance that is loaded now (specs/krate-demo-phase12/plan.md section 3.11).
 * Without the API, or with a host of rung 1, there are none, so stage 2 refuses a file with presentation actions and
 * runs one without (FR-039). A plugin that refuses its schema gives its error document, which the validator refuses with
 * the plugin's own message.
 */
async function livePresentation(host: HostAdapter): Promise<LivePresentation> {
  const api = host.presentationApi;
  const answer = api.rung === 2 ? await api.getCapabilities() : null;
  if (answer?.supported !== true) {
    return { schema: null, context: { presentationSchema: undefined, presentationCapabilities: undefined } };
  }
  const { capabilities } = answer;
  const schema = await api.getSchema();
  if (schema.ok) {
    return { schema: schema.value, context: { presentationSchema: schema.value, presentationCapabilities: capabilities } };
  }
  const refusal = { apiVersion: capabilities.apiVersion, error: schema.error };
  return { schema: null, context: { presentationSchema: refusal, presentationCapabilities: capabilities } };
}

/**
 * FR-035: warns, once per run, when the snapshot's schema is not the live one, by its numbers or by its content. A
 * snapshot or a plugin without a schema gives nothing to compare.
 */
function warnOfOtherSchema(run: LockedRun, live: PresentationSchemaDocument | null): void {
  const name = 'presentation_schema_differs';
  const stored = run.inputs.context.snapshot.presentation?.schema;
  if (stored === undefined || live === null || run.warnings.some((w) => w.name === name)) return;
  if (canonicalJson(stored) === canonicalJson(live)) return;
  const numbers = (s: PresentationSchemaDocument): string =>
    `revision ${String(s.schemaRevision)}, generation ${String(s.schemaGeneration)}`;
  warn(run, { name, segmentId: null, message: `the stored presentation schema (${numbers(stored)}) differs from the ` +
    `loaded plugin's (${numbers(live)}); the file is judged by the loaded plugin's. Run krate-demo metadata ` +
    'to store it' });
}

/** Step 10's compile: `demo_file_changed` is run-ending precondition; any other refusal, or the R11 guard, a defect. */
async function compileStage2(run: LockedRun, validated: ValidatedDemo, narration: RunNarration):
  Promise<{ readonly compiled: CompiledDemo } | { readonly stop: RunStop }> {
  let result: CompiledDemo;
  try {
    result = await run.deps.compile(validated, { ...run.compileOptions, holds: narration.holds });
  } catch (error) {
    if (isEngineError(error, 'demo_file_changed')) return { stop: { kind: 'precondition', reason: 'demo_file_changed' } };
    throw error;
  }
  requireIssuedFor(result, validated);
  return { compiled: result };
}

/** Step 11 (tasks.md correction 6): `recordValidation`'s refusals mapped to the run's. */
async function recordReport(run: LockedRun, pm: ProjectManager, report: ValidationReport,
  context: ValidationContext): Promise<{ readonly pm: ProjectManager; readonly reportSha256: string } | { readonly stop: RunStop }> {
  let result;
  try {
    result = await recordValidation(pm, report, context, run.request.env);
  } catch (error) {
    if (error instanceof ProjectError && error.code === 'E_WRITE_FAILED') {
      return { stop: { kind: 'failed', category: 'artifact_write_failed' } };
    }
    // An input edited on disk since step 8 and not re-recorded: the report's record refuses it, as step 8 would have.
    if (error instanceof ProjectError && (error.code === 'E_INPUT_NOT_CURRENT' || error.code === 'E_INPUT_NOT_RECORDED')) {
      return { stop: { kind: 'precondition', reason: 'input_not_current' } };
    }
    throw error;
  }
  if (result.ok) return { pm: result.pm, reportSha256: result.reportSha256 };
  switch (result.step) {
    case 'demo_changed': return { stop: { kind: 'precondition', reason: 'demo_file_changed' } };
    case 'snapshot_changed': return { stop: { kind: 'precondition', reason: 'input_not_current' } };
    case 'build_changed': return { stop: { kind: 'precondition', reason: 'plugin_build_changed' } };
    case 'provenance_bounds': return { stop: { kind: 'failed', category: 'artifact_write_failed' } };
  }
}

function acceptedOf(accepted: Stage2Accepted | null): Stage2Accepted {
  if (accepted === null) throw new EngineError('invariant', 'stage 2 has not accepted the file yet');
  return accepted;
}

function ids(compiled: CompiledDemo): ReadonlySet<string> {
  return new Set(compiled.segments.map((s) => s.id));
}

/** Step 12 (FR-070): every replay entry whose key is no segment id, forgotten in kind-then-key order. */
async function forgetOrphans(run: LockedRun, pm: ProjectManager, segmentIds: ReadonlySet<string>): Promise<RunStop | null> {
  const orphans = pm.entries()
    .flatMap((e) => (REPLAY_KINDS.includes(e.kind) && e.key !== undefined && !segmentIds.has(e.key)
      ? [{ kind: e.kind as 'execution-log' | 'plugin-audio' | 'screen-recording', key: e.key }] : []))
    .sort((a, b) => (a.kind === b.kind ? a.key.localeCompare(b.key) : a.kind.localeCompare(b.kind)));
  const forgotten: typeof orphans = [];
  let stop: RunStop | null = null;
  for (const orphan of orphans) {
    try {
      await pm.forget(orphan);
    } catch {
      stop = { kind: 'failed', category: 'artifact_write_failed' };
      break;
    }
    forgotten.push(orphan);
  }
  await run.journal.update((d) => {
    d.forgotten = forgotten.map((f) => ({ kind: f.kind, key: f.key }));
  });
  if (stop === null) {
    run.journal.emit({ type: 'gate_passed', demoSha256: run.stage1Validated.demoSha256,
      runConfigurationSha256: run.cfgSha256, forgotten: forgotten.map((f) => ({ kind: f.kind, key: f.key })) });
  }
  return stop;
}

/**
 * Step 13: the selected segments in file order. `resume` (FR-055) keeps a segment whose three replay kinds are
 * `current` and whose recorded execution log names this run's demo and run-configuration hashes; a log that cannot be
 * read means "run it", and so does a voice that only a new recording can fit (specs/krate-demo-phase14/spec.md FR-025).
 * Kept segments are recorded `kept`.
 */
async function selection(run: LockedRun, pm: ProjectManager, compiled: CompiledDemo, importer: NarrationImporter,
  voices: VoiceTimings): Promise<readonly CompiledSegment[]> {
  const listed = compiled.segments.filter((s) => run.named.has(s.id));
  if (run.request.mode !== 'resume') return listed;
  const status = await pm.status();
  const project = { pm, demo: run.stage1Validated.document, status };
  const kept = new Set<string>();
  for (const seg of listed) {
    const current = REPLAY_KINDS.every((kind) =>
      status.lines.some((l) => l.kind === kind && l.key === seg.id && l.state === 'current'));
    if (current && await logNamesThisRun(run, compiled, seg.id)
      && await importer.segmentResult(project, seg.id, voices) !== 'needs_rerecording') kept.add(seg.id);
  }
  if (kept.size > 0) {
    await run.journal.update((d) => {
      for (const s of d.segments) if (kept.has(s.id)) s.outcome = 'kept';
    });
  }
  return listed.filter((s) => !kept.has(s.id));
}

async function logNamesThisRun(run: LockedRun, compiled: CompiledDemo, segmentId: string): Promise<boolean> {
  const file = path.join(run.projectDir, ...expectedPath('execution-log', segmentId).split('/'));
  try {
    const log = readExecutionLog(new TextDecoder().decode(await run.deps.fs.readFile(file)));
    return log.demoSha256 === compiled.demoSha256 && log.runConfigurationSha256 === run.cfgSha256;
  } catch {
    return false;
  }
}

/**
 * Step 14's wait before a segment (DS8 "between segments, pause simply waits"): a pause requested while no attempt runs
 * is reached here, recorded `paused` with a `paused` event naming no segment, and held until `continue` or `abort`.
 */
async function holdBetweenSegments(run: LockedRun): Promise<'continue' | 'abort'> {
  const { control, journal } = run;
  if (control.state === 'abort_requested') return 'abort';
  if (control.state === 'running') return 'continue';
  control.markPaused();
  await journal.update((d) => {
    d.state = 'paused';
  });
  journal.emit({ type: 'paused', segmentId: null, attemptId: null });
  if (await control.waitWhilePaused() === 'abort') return 'abort';
  await journal.update((d) => {
    d.state = 'running';
  });
  journal.emit({ type: 'continued', segmentId: null, nextAttemptId: null });
  return 'continue';
}

/** Q1 outside an attempt: every live session is aborted (outcome `killed`). */
async function abortLiveSessions(ctx: RunContext | null, reason: string): Promise<void> {
  for (const s of ctx?.sessions ?? []) {
    if (s.ended) continue;
    s.ended = true;
    await s.host.abort(reason).catch(() => undefined);
  }
}

/**
 * Step 15: FR-042's cleanup on each live session, its steps recorded in the session's run record entry, then
 * `shutdown()` on every session (an ended one returns its outcome). A failed step aborts the session (cleanup.ts).
 */
async function endSessions(run: LockedRun, ctx: RunContext | null): Promise<void> {
  if (ctx === null) return;
  for (const s of ctx.sessions) {
    if (!s.ended) {
      const { record: cleanup } = await cleanupAttempt(ctx, s, { captureStarted: false, editorOpen: false,
        hostFailed: false }, null, 'end of the run');
      await run.journal.update((d) => {
        const entry = d.hostSessions.find((h) => h.number === s.number);
        if (entry !== undefined) entry.cleanup = { ...cleanup };
      });
    }
    s.ended = true;
    let record;
    try {
      ({ record } = await s.host.shutdown());
    } catch {
      continue;
    }
    await run.journal.update((d) => {
      const entry = d.hostSessions.find((h) => h.number === s.number);
      if (entry === undefined || entry.record !== null) return;
      entry.endedAt = record.endedAt;
      entry.record = structuredClone(record) as RunRecordDraft['hostSessions'][number]['record'];
    });
  }
  ctx.session = null;
}

/** Step 16 (FR-048, FR-062): the final state by precedence 5, 6, 1, 4, 0 (DS6), `run_ended`, the result. */
async function finish(run: LockedRun, stop: RunStop | null, results: readonly SegmentRunResult[],
  stage2Report: ValidationReport | undefined): Promise<RunResult> {
  const { control, journal } = run;
  const precondition = stop?.kind === 'precondition'
    ? stop.reason
    : results.flatMap((r) => (r.failure?.category === 'precondition_failed' ? [r.failure.reason] : []))[0];
  const failedSegment = results.find((r) => r.outcome === 'failed');
  const aborted = stop?.kind === 'aborted' || results.some((r) => r.outcome === 'aborted')
    || control.state === 'abort_requested';
  const validationFailed = stop?.kind === 'validation';
  const anyFailed = failedSegment !== undefined || stop?.kind === 'failed';
  const exitCode = runExitCode({ aborted, precondition: precondition !== undefined, validationFailed, anyFailed });

  let category: RunCategory | null = null;
  let reason: string | null = null;
  if (aborted) {
    category = 'aborted';
  } else if (precondition !== undefined) {
    category = 'precondition_failed';
    reason = precondition;
  } else if (validationFailed) {
    category = 'validation_failed';
  } else if (stop?.kind === 'failed') {
    category = stop.category;
  } else if (failedSegment?.failure !== undefined) {
    category = failedSegment.failure.category;
    reason = 'reason' in failedSegment.failure ? failedSegment.failure.reason : null;
  }
  const state = aborted ? 'aborted' : exitCode === 0 ? 'completed' : 'failed';

  // The draft as written, kept by the change callback (a box: TypeScript does not see a callback's assignment).
  const written: { draft: RunRecordDraft | null } = { draft: null };
  await journal.update((d) => {
    for (const s of d.segments) {
      if (s.outcome === 'pending') s.outcome = 'not_run';
      if (s.outcome === 'running') {
        // An engine defect escaped the attempt (plan section 3.9's last row).
        s.outcome = 'failed';
        s.category = 'engine_defect';
        s.reason = null;
        for (const a of s.attempts) {
          if (a.outcome !== 'running') continue;
          a.outcome = 'failed';
          a.category = 'engine_defect';
          a.reason = null;
        }
      }
    }
    d.state = state;
    d.category = category;
    d.reason = reason;
    d.exitCode = exitCode;
    d.endedAt = new Date().toISOString();
    d.warnings = structuredClone(run.warnings);
    written.draft = d;
  });
  const warningsWritten = run.warnings.length;
  journal.emit({ type: 'run_ended', state, exitCode, category, reason });
  if (run.warnings.length > warningsWritten) {
    // A listener threw on this last event (FR-057): the record gets that warning too.
    await journal.update((d) => {
      d.warnings = structuredClone(run.warnings);
      written.draft = d;
    });
  }
  if (written.draft === null) throw new EngineError('invariant', 'the final run record was not written');
  const record: RunRecord = structuredClone(written.draft);
  return { kind: 'ran', exitCode, record, recordPath: journal.recordPath,
    ...(stage2Report === undefined ? {} : { stage2Report }) };
}
