// What `preview` and `export` share (specs/krate-demo-phase15/plan.md sections 2.1 and 3.11; spec FR-002, FR-003, FR-007
// to FR-009, FR-028, FR-063): the refusals, the project lock, the inputs read under it, the progress lines and the exit
// codes. Phase 22 adds the publishing preset (specs/krate-demo-phase22/plan.md sections 2.1 and 3.9; FR-043). CliIo and
// ExitCode are types only.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { createVideoCompositor } from '../assembly/compositor.ts';
import { effectiveSettings, readRenderConfiguration, RENDER_CONFIGURATION_FILE } from '../assembly/configuration.ts';
import type { RenderConfigurationFile } from '../assembly/configuration.ts';
import { PUBLISH_WORK_DIR, WORK_DIR } from '../assembly/constants.ts';
import { cleanText } from '../assembly/cues.ts';
import { nodeRenderFs } from '../assembly/deps.ts';
import type { RenderFs } from '../assembly/deps.ts';
import { AssemblyError } from '../assembly/errors.ts';
import type { AssemblyErrorCode } from '../assembly/errors.ts';
import type {
  AssemblyInput, EffectiveSettings, NamedFile, RenderJob, RenderResult, SegmentRecording, VideoCompositor,
} from '../assembly/index.ts';
import { DEFAULT_PUBLISHING_DIR, presetIds, publishedSettings, readPreset } from '../assembly/publishing.ts';
import type { PublishingPreset } from '../assembly/publishing.ts';
import { locateTools } from '../capture/ffmpeg-recorder.ts';
import { readExecutionLog } from '../engine/execution-log.ts';
import { nodeEngineFs } from '../engine/fs.ts';
import { lockHeldLine, newRunId, readLockState, recoverStale, removeLock, takeLock } from '../engine/jobs.ts';
import { systemClock } from '../host/clock.ts';
import { readSnapshot } from '../metadata/snapshot.ts';
import { NarrationError } from '../narration/errors.ts';
import { createNarrationImporter } from '../narration/importer.ts';
import type { NarrationFit, NarrationImporter } from '../narration/index.ts';
import { runSegmentCommand } from '../narration/readiness.ts';
import { ProjectError } from '../project/index.ts';
import type { ArtifactKind, StatusReport } from '../project/index.ts';
import { expectedPath } from '../project/kinds.ts';
import type { DemoFile } from '../validator/types.ts';
import { loadNarrationProject } from './narration-inputs.ts';
import type { NarrationInputs } from './narration-inputs.ts';
import { processSignals } from './run-command.ts';
import type { CliIo, ExitCode } from './run.ts';
import { parseCommand, UsageError } from './usage.ts';
import { failureLine } from './validation-inputs.ts';

type AssemblyCommand = 'preview' | 'export';

/** The render commands' seams, reached by tests only; `runCli` passes none. */
export interface AssemblyCommandDeps {
  readonly createNarration?: () => NarrationImporter;
  readonly createCompositor?: () => VideoCompositor;
  readonly locate?: typeof locateTools;
  /** For the commands' own writes: the SRT file and the assembly. */
  readonly fs?: RenderFs;
  /** The folder of the publishing presets. Default: that of the application. */
  readonly publishingDir?: string;
}

export interface ReadyProject {
  /** The second load, under the lock (PD2). */
  readonly inputs: NarrationInputs;
  readonly importer: NarrationImporter; readonly compositor: VideoCompositor;
  /** What `render-configuration.json` sets. */
  readonly configuration: RenderConfigurationFile;
  /** Only for `export --preset`; `settings` has its values already. */
  readonly preset?: PublishingPreset;
  readonly settings: EffectiveSettings; readonly recordings: ReadonlyMap<string, SegmentRecording>;
  readonly tools: RenderJob['tools']; readonly signal: AbortSignal; readonly fs: RenderFs;
}

const STOP_SIGNALS = ['SIGINT', 'SIGBREAK'] as const;

/** Plan section 3.12. */
const EXIT_CODES: Readonly<Record<AssemblyErrorCode, ExitCode>> = {
  input_changed: 1, assembly_version: 1, assembly_invalid: 1,
  write_failed: 4, tool_failed: 4, peak_over_limit: 4, check_failed: 4, stalled: 4,
  stopped: 5,
};

const inProject = (projectDir: string, relative: string): string => path.join(projectDir, ...relative.split('/'));
const messageOf = (error: unknown): string => (error instanceof Error ? error.message : String(error));

export const linesText = (lines: readonly string[]): string => lines.map((line) => `${line}\n`).join('');

/** Where a settings file is wrong, and how. */
const problemText = (file: string, { pointer, message }: { readonly pointer: string; readonly message: string }): string =>
  `${file}${pointer === '' ? '' : ` at ${pointer}`}: ${message}`;

/** A system error of Node, such as ENOSPC. The codes of this application's own errors have another form. */
function isSystemError(error: unknown): error is Error {
  return error instanceof Error && 'code' in error && typeof error.code === 'string' && /^E[A-Z0-9]+$/.test(error.code);
}

/** Runs a step that writes: its system errors become `write_failed` (R5). */
async function writing<T>(step: () => Promise<T>): Promise<T> {
  try {
    return await step();
  } catch (error) {
    if (isSystemError(error)) throw new AssemblyError('write_failed', error.message, { cause: error });
    throw error;
  }
}

/** The two tables of plan section 3.12. */
function failureOf(command: AssemblyCommand, error: unknown): { readonly exitCode: ExitCode; readonly line: string } {
  const named = (code: AssemblyErrorCode): { readonly exitCode: ExitCode; readonly line: string } =>
    ({ exitCode: EXIT_CODES[code], line: `krate-demo ${command}: ${code}: ${messageOf(error)}\n` });
  if (error instanceof AssemblyError) return named(error.code);
  if ((error instanceof NarrationError && error.name_ === 'track_write_failed')
    || (error instanceof ProjectError && error.code === 'E_WRITE_FAILED')) return named('write_failed');
  return { exitCode: 1, line: failureLine(command, error) };
}

/** The lock steps of `beginWrite` (src/cli/import-voice.ts): the run ID the lock is removed with, or the refusal. */
async function takeProjectLock(command: AssemblyCommand, projectDir: string, args: readonly string[],
  io: CliIo): Promise<{ readonly runId: string } | { readonly refusal: string }> {
  const state = await readLockState(projectDir);
  if (state.kind === 'live' || state.kind === 'unreadable') return { refusal: lockHeldLine(command, state) };
  if (state.kind === 'stale') {
    const warning = await recoverStale(projectDir, state, nodeEngineFs, systemClock);
    if (warning !== null) io.stderr(`krate-demo ${command}: warning: ${warning.name}: ${warning.message}\n`);
  }
  const now = new Date();
  const runId = newRunId(now);
  const lock = { schemaVersion: 1, runId, pid: process.pid, startedAt: now.toISOString(),
    commandLine: ['krate-demo', command, ...args] } as const;
  if (await takeLock(projectDir, lock, nodeEngineFs) === 'exists') {
    return { refusal: `krate-demo ${command}: precondition_failed: lock_held: another command has just taken the project's lock` };
  }
  return { runId };
}

/** The preset with this ID, or the refusal: exit 2 with the list for an ID that no file has, 1 for a broken file. */
function choosePreset(id: string, dir: string):
  { readonly preset: PublishingPreset } | { readonly exitCode: ExitCode; readonly refusal: string } {
  const ids = presetIds(dir);
  if (!ids.includes(id)) {
    const list = ids.map((known) => {
      const read = readPreset(dir, known);
      return `${known}: ${read.ok ? read.preset.destination : problemText(read.file, read)}`;
    });
    return { exitCode: 2, refusal: [`unknown preset '${id}', the presets are:`, ...list].join('\n') };
  }
  const read = readPreset(dir, id);
  return read.ok ? { preset: read.preset } : { exitCode: 1, refusal: problemText(read.file, read) };
}

interface LockedJob {
  readonly command: AssemblyCommand; readonly args: readonly string[]; readonly io: CliIo; readonly deps: AssemblyCommandDeps;
  readonly projectDir: string; readonly configuration: RenderConfigurationFile; readonly tools: RenderJob['tools'];
  readonly preset: PublishingPreset | undefined;
  readonly signal: AbortSignal; readonly work: (ready: ReadyProject) => Promise<ExitCode>;
}

/** Steps 6, 7 and 13 of plan section 2.1. */
async function underLock(job: LockedJob): Promise<ExitCode> {
  const { command, io, deps, projectDir, configuration, preset, signal } = job;
  const lock = await writing(() => takeProjectLock(command, projectDir, job.args, io));
  if ('refusal' in lock) {
    io.stderr(`${lock.refusal}\n`);
    return 6;
  }

  const renderFs = deps.fs ?? nodeRenderFs;
  // An export without a preset leaves `publish/` alone (Phase 22 FR-049).
  const workFolders = [WORK_DIR, ...(preset === undefined ? [] : [PUBLISH_WORK_DIR])];
  /** What cannot be removed is left for the next command; it does not change how this one ended. */
  const cleanUp = async (what: string, remove: () => Promise<void>): Promise<void> => {
    try {
      await remove();
    } catch (error) {
      io.stderr(`krate-demo ${command}: warning: ${what} could not be removed: ${messageOf(error)}\n`);
    }
  };
  try {
    const inputs = await loadNarrationProject(projectDir, io.env);
    const { plugin } = readSnapshot(inProject(projectDir, expectedPath('plugin-metadata', undefined)));
    for (const folder of workFolders) await writing(() => renderFs.rm(inProject(projectDir, folder)));
    const { lines, recordings } = recordingProblems(projectDir, inputs.demo, inputs.status);
    if (lines.length > 0) {
      io.stderr(lines.map((line) => `${line}\n`).join(''));
      return 1;
    }
    if (signal.aborted) throw new AssemblyError('stopped', 'stopped before the video was made');
    const settings = effectiveSettings(configuration, plugin);
    const ready: ReadyProject = {
      inputs, recordings, signal, configuration,
      ...(preset === undefined ? { settings } : { preset, settings: publishedSettings(settings, preset) }),
      importer: (deps.createNarration ?? createNarrationImporter)(),
      compositor: (deps.createCompositor ?? createVideoCompositor)(),
      tools: job.tools, fs: renderFs,
    };
    return await writing(() => job.work(ready));
  } finally {
    for (const folder of workFolders) await cleanUp(folder, () => renderFs.rm(inProject(projectDir, folder)));
    await cleanUp('the project\'s lock', () => removeLock(projectDir, lock.runId, nodeEngineFs));
  }
}

/**
 * Steps 1 to 7 and 13 of plan section 2.1 around `work`, and the exit code of every error. `args` are the command's own
 * arguments, without its name.
 */
export async function withAssemblyProject(command: 'preview' | 'export', args: readonly string[], io: CliIo,
  deps: AssemblyCommandDeps, work: (ready: ReadyProject) => Promise<ExitCode>): Promise<ExitCode> {
  let parsed;
  try {
    parsed = parseCommand(command, args);
  } catch (error) {
    if (!(error instanceof UsageError)) throw error;
    io.stderr(`krate-demo ${command}: ${error.message}\n${error.usage}\n`);
    return 2;
  }

  try {
    // Before the lock, so that a wrong ID or a broken preset leaves no trace in the project (Phase 22 PD22).
    let preset: PublishingPreset | undefined;
    if (parsed.sub === 'export' && parsed.preset !== undefined) {
      const chosen = choosePreset(parsed.preset, deps.publishingDir ?? DEFAULT_PUBLISHING_DIR);
      if ('refusal' in chosen) {
        io.stderr(`krate-demo ${command}: ${chosen.refusal}\n`);
        return chosen.exitCode;
      }
      ({ preset } = chosen);
    }

    const projectDir = path.resolve(io.cwd, parsed.projectDir);
    const lock = await readLockState(projectDir);
    if (lock.kind === 'live' || lock.kind === 'unreadable') {
      io.stderr(`${lockHeldLine(command, lock)}\n`);
      return 6;
    }
    await loadNarrationProject(projectDir, io.env); // an early refusal, before a lock is written; loaded again under it
    const read = await readRenderConfiguration(projectDir);
    if (!read.ok) {
      io.stderr(`krate-demo ${command}: ${problemText(RENDER_CONFIGURATION_FILE, read)}\n`);
      return 2;
    }
    const tools = (deps.locate ?? locateTools)(io.env, fs.existsSync);
    if ('missing' in tools) {
      io.stderr(`krate-demo ${command}: ${tools.missing}\n`);
      return 1;
    }

    // From here on a stop has to clean up. Before, it may end the process.
    const controller = new AbortController();
    const stop = (): void => {
      controller.abort();
    };
    const signals = io.signals ?? processSignals;
    for (const name of STOP_SIGNALS) signals.on(name, stop);
    try {
      return await underLock({ command, args, io, deps, projectDir, configuration: read.configuration, tools, preset,
        signal: controller.signal, work });
    } finally {
      for (const name of STOP_SIGNALS) signals.off(name, stop);
    }
  } catch (error) {
    const { exitCode, line } = failureOf(command, error);
    io.stderr(line);
    return exitCode;
  }
}

/** The version of a capture record that this build does not read, or null. */
function otherCaptureVersion(text: string): string | null {
  let log: { readonly schemaVersion?: unknown; readonly capture?: { readonly schemaVersion?: unknown } | null } | null;
  try {
    log = JSON.parse(text) as typeof log;
  } catch {
    return null; // `readExecutionLog` refuses it
  }
  if (log?.schemaVersion !== 1 || typeof log.capture !== 'object' || log.capture === null) return null;
  const { schemaVersion } = log.capture;
  if (schemaVersion === 1) return null;
  return schemaVersion === undefined ? 'missing' : JSON.stringify(schemaVersion);
}

/** What the segment's log says about its recording, or in one line why it cannot be used (FR-028). */
function readRecording(projectDir: string, segmentId: string): SegmentRecording | string {
  let log;
  try {
    const text = fs.readFileSync(inProject(projectDir, expectedPath('execution-log', segmentId)), 'utf8');
    // Before the log's schema, which would only call another version invalid.
    const found = otherCaptureVersion(text);
    if (found !== null) return `the capture record in execution-log.json: schemaVersion ${found}, this build reads 1`;
    log = readExecutionLog(text);
  } catch (error) {
    return cleanText(messageOf(error));
  }
  const { capture, artifacts } = log;
  if (capture === null) return 'the execution log has no capture record';
  const { content, latency, configuration, host } = capture;
  if (content === null) return 'the capture record has no content range';
  if (latency === null) return 'the capture record has no latency';
  const named = (kind: 'screen-recording' | 'plugin-audio'): NamedFile | undefined => {
    const artifact = artifacts.find((a) => a.kind === kind);
    return artifact && { path: expectedPath(kind, segmentId), sha256: artifact.sha256 };
  };
  const video = named('screen-recording');
  const audio = named('plugin-audio');
  if (video === undefined || audio === undefined) return 'the execution log does not name both recordings';
  return {
    video, audio, videoSize: configuration.videoSize, frameRate: configuration.frameRate,
    sampleRate: host.sampleRate, channels: host.channels === 'mono' ? 1 : 2,
    content, preRollOffsetMs: latency.preRollOffsetMs,
  };
}

/**
 * Every line starts with `segment <id>:` and ends with the one command that repairs it (Phase 16 FR-007); `recordings`
 * holds the segments without a problem, by demo segment ID.
 */
export function recordingProblems(projectDir: string, demo: DemoFile, status: StatusReport):
  { readonly lines: readonly string[]; readonly recordings: ReadonlyMap<string, SegmentRecording> } {
  const lines: string[] = [];
  const recordings = new Map<string, SegmentRecording>();
  for (const { id } of demo.segments) {
    const stateOf = (kind: ArtifactKind): string => {
      const line = status.lines.find((l) => l.kind === kind && l.key === id);
      return `${line?.state ?? 'not-recorded'}${line?.reason === undefined ? '' : ` (${line.reason})`}`;
    };
    const notCurrent = (kind: ArtifactKind): readonly string[] =>
      (stateOf(kind) === 'current' ? [] : [`${kind} is ${stateOf(kind)}`]);

    // The log's content comes before its state, so that a newer log is not called modified (PD3).
    const readable = !['missing', 'not-recorded'].includes(stateOf('execution-log'));
    const recording = readable ? readRecording(projectDir, id) : undefined;
    const problems = [
      ...(typeof recording === 'string' ? [recording] : notCurrent('execution-log')),
      ...notCurrent('screen-recording'),
      ...notCurrent('plugin-audio'),
    ];
    if (problems.length > 0) lines.push(`segment ${id}: ${problems.join('; ')}; run ${runSegmentCommand(projectDir, id)}`);
    else if (typeof recording === 'object') recordings.set(id, recording);
  }
  return { lines, recordings };
}

/** One line per removed segment that still has a recorded log (PD4, R3). */
export function removedSegmentLines(demo: DemoFile, status: StatusReport, projectDir: string): readonly string[] {
  // A run of any segment forgets the removed ones (Phase 10 FR-070).
  const run = runSegmentCommand(projectDir, demo.segments[0]?.id ?? '<id>');
  return status.lines.flatMap(({ kind, key }) =>
    (kind === 'execution-log' && key !== undefined && !demo.segments.some((s) => s.id === key)
      ? [`segment ${key}: removed from demo.json but still recorded; run ${run}`] : []));
}

/** Prints everything that stands in the way of an export (FR-004). Gives whether there is anything. */
export async function refuseExport({ inputs, importer }: ReadyProject, io: CliIo): Promise<boolean> {
  const refusals = [...(await importer.readiness(inputs)).exportRefusals,
    ...removedSegmentLines(inputs.demo, inputs.status, inputs.projectDir)];
  if (refusals.length > 0) io.stderr(linesText(refusals));
  return refusals.length > 0;
}

/** The narration track, built unless it is current. A new one can make later artifacts stale, so `status` is of after it. */
export async function bringNarrationTrack({ inputs, importer }: ReadyProject, fit: NarrationFit):
  Promise<{ readonly track: NamedFile; readonly status: StatusReport }> {
  const { pm } = inputs;
  let { status } = inputs;
  if (status.lines.find((line) => line.kind === 'narration-track')?.state !== 'current') {
    await importer.buildNarrationTrack(inputs, fit);
    status = await pm.status();
  }
  const track = pm.entries().find((entry) => entry.kind === 'narration-track');
  if (track === undefined) throw new Error('the narration track is not recorded');
  return { track: { path: track.path, sha256: track.sha256 }, status };
}

export function assemblyInputOf(ready: ReadyProject, profile: AssemblyInput['profile'], fit: NarrationFit,
  narrationTrack: NamedFile): AssemblyInput {
  const { inputs, recordings, settings, preset } = ready;
  return { profile, demo: inputs.demo, fit, recordings, settings, narrationTrack,
    ...(preset === undefined ? {} : { publishing: { audioBitRate: preset.audioBitRate } }) };
}

/** Renders with the `rendering <n> %` lines (plan section 3.11). */
export function renderWithProgress(ready: ReadyProject, paths: Pick<RenderJob, 'assemblyPath' | 'outputPath'>,
  io: CliIo): Promise<RenderResult> {
  let printed = 0;
  return ready.compositor.render({
    ...paths, projectDir: ready.inputs.projectDir, tools: ready.tools, env: io.env, signal: ready.signal,
    onProgress: (doneFrames, totalFrames) => {
      const percent = Math.floor((100 * doneFrames) / totalFrames);
      if (percent < printed + 5) return;
      printed = percent;
      io.stdout(`rendering ${String(percent)} %\n`);
    },
  });
}

/** FR-009's closing lines, then the warnings. */
export function resultLines(outputPath: string, result: RenderResult): readonly string[] {
  const level = (value: number | null, unit: string): string => (value === null ? 'silent' : `${value.toFixed(1)} ${unit}`);
  const gain = (db: number | null): string => {
    if (db === null) return 'silent';
    const rounded = Math.round(db * 10) / 10;
    return rounded === 0 ? '0.0 dB' : `${rounded > 0 ? '+' : ''}${rounded.toFixed(1)} dB`;
  };
  const { voice, plugin, mix } = result.gainsDb;
  return [
    `video: ${outputPath}`,
    `duration: ${(result.durationMs / 1000).toFixed(1)} s`,
    `loudness: ${level(result.loudnessLufs, 'LUFS')}`,
    `true peak: ${level(result.truePeakDbtp, 'dBTP')}`,
    `gains: voice ${gain(voice)}, plugin ${gain(plugin)}, mix ${gain(mix)}`,
    `FFmpeg: ${result.ffmpegVersion}`,
    ...result.warnings.map((warning) => `warning: ${warning}`),
  ];
}
