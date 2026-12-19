// Lane C9's environment (specs/krate-demo-phase9/tasks.md T050; plan.md section 7.3 row `capture-desktop.test.ts`,
// section 10 row C9; spec.md SC-011, SC-012, SC-016). In the form of tests/host-real/real-host-env.ts:13-25:
// `requireCaptureLaneEnv` throws, naming every missing variable, unless KRATE_DEMO_CAPTURE_LANE=1 and the host, the two
// plugin modules and the output folder are set, so capture-desktop.test.ts fails at collection instead of passing empty.
// Only lane C9 (specs/krate-demo-phase9/evidence/lane-c9-capture.mjs) sets them; no agent and no gate runs this.
//
// It also holds what the desktop file and its driver share: the take data reader (lane-c9-takes.json, schema version
// checked where it is read), one host session per take (plugins load from the build tree by explicit path, the host
// runs with APPDATA / USERPROFILE at the adapter's marked session directory under os.tmpdir(), DS8 / plan section 6
// item 2, seeded with the plugin's `seeds`), and the start of a take through the production CaptureController.
//
// SC-012's driver: `node tests/capture-real/capture-lane-env.ts --driver '<json>'` (Node v24 strips the types,
// https://nodejs.org/docs/latest-v24.x/api/typescript.html) runs one real take with `ddagrab` as a separate Node
// process, prints the PIDs it watches and records until capture-desktop.test.ts kills it with `taskkill /F` (a process
// kill, never input). This file imports no vitest, so the driver runs under plain Node.
//
// Nothing here reads, stores or prints a screen position: the window is found by title inside the controller, and the
// only window facts this file sees are sizes.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { createCaptureController } from '../../src/capture/controller.ts';
import type { CaptureController } from '../../src/capture/index.ts';
import { productionSeams } from '../../src/capture/seams.ts';
import type { RecorderLauncher } from '../../src/capture/seams.ts';
import type { TakeContent, TakeStarted } from '../../src/capture/types.ts';
import { openHostSession } from '../../src/host/adapter.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import { spawnHost } from '../../src/host/launcher.ts';
import type { HostLauncher } from '../../src/host/launcher.ts';
import type { MidiForm } from '../../src/host/midi.ts';
import { msToSamples } from '../../src/host/transitions.ts';
import type { TransitionForm } from '../../src/host/transitions.ts';
import type { ParameterIdMap, ScheduleItem, SeedFile, VstParamId } from '../../src/host/types.ts';

/** The variables lane C9 sets (plan section 10 row C9, step 3). */
export const CAPTURE_LANE_VARIABLES = ['KRATE_DEMO_CAPTURE_LANE', 'KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_FIXTURE_VST3',
  'KRATE_DEMO_PROFUNDUM_VST3', 'KRATE_DEMO_CAPTURE_OUT'] as const;

export interface CaptureLaneEnv {
  readonly hostExe: string;
  readonly fixtureVst3: string;
  readonly profundumVst3: string;
  /** `<KRATE_DEMO_CAPTURE_OUT>`, absolute. */
  readonly outDir: string;
}

/** The lane's variables; throws listing every missing (unset or empty) one, a lane flag other than 1, or a relative path. */
export function requireCaptureLaneEnv(): CaptureLaneEnv {
  const values: Partial<Record<(typeof CAPTURE_LANE_VARIABLES)[number], string>> = {};
  const missing: string[] = [];
  for (const name of CAPTURE_LANE_VARIABLES) {
    const value = process.env[name];
    if (value === undefined || value === '') missing.push(name);
    else values[name] = value;
  }
  if (missing.length > 0) {
    throw new Error(`capture-desktop.test.ts runs only in lane C9 and needs the environment variables ` +
      `${missing.join(', ')} (specs/krate-demo-phase9/plan.md section 7.3)`);
  }
  if (values.KRATE_DEMO_CAPTURE_LANE !== '1') {
    throw new Error('capture-desktop.test.ts runs only in lane C9: KRATE_DEMO_CAPTURE_LANE must be 1');
  }
  const env: CaptureLaneEnv = {
    hostExe: values.KRATE_DEMO_HOST_EXE ?? '',
    fixtureVst3: values.KRATE_DEMO_FIXTURE_VST3 ?? '',
    profundumVst3: values.KRATE_DEMO_PROFUNDUM_VST3 ?? '',
    outDir: values.KRATE_DEMO_CAPTURE_OUT ?? '',
  };
  for (const name of CAPTURE_LANE_VARIABLES.slice(1)) {
    const value = values[name] ?? '';
    if (!path.isAbsolute(value)) throw new Error(`lane C9: ${name} must be an absolute path, got ${value}`);
  }
  return env;
}

// ---- The take data (specs/krate-demo-phase9/evidence/lane-c9-takes.json) -------------------------------------------

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
export const TAKES_FILE = path.join(REPO_ROOT, 'specs/krate-demo-phase9/evidence/lane-c9-takes.json');

export interface LaneRange { readonly fromMs: number; readonly toMs: number }
export interface LaneContent {
  readonly durationMs: number;
  readonly midi: readonly MidiForm[];
  readonly transitions: readonly TransitionForm[];
  readonly audibleIntervals: readonly { readonly startMs: number; readonly endMs: number }[];
  readonly visibleChanges: readonly { readonly atMs: number; readonly label: string }[];
}
export interface LanePlugin {
  readonly key: string;
  readonly moduleVariable: 'KRATE_DEMO_FIXTURE_VST3' | 'KRATE_DEMO_PROFUNDUM_VST3';
  readonly parameterMap: ParameterIdMap;
  readonly editorTitlePrefix: string;
  readonly contentScale: number;
  readonly videoSize: { readonly width: number; readonly height: number };
  readonly seeds: readonly SeedFile[];
  readonly content: LaneContent;
  readonly avStep: { readonly atMs: number; readonly before: LaneRange; readonly after: LaneRange } | null;
}
export interface LaneFailureTake {
  readonly takeId: string;
  readonly kind: 'host_kill' | 'driver_kill';
  readonly plugin: string;
  /** host_kill: after the content start; driver_kill: after the driver reports recording. */
  readonly killAfterMs: number;
}
export interface LaneTakes {
  readonly process: {
    readonly sampleRate: number; readonly blockSize: number; readonly channels: 'stereo' | 'mono';
    readonly pacing: 'realtime';
  };
  readonly frameRate: number;
  readonly takesPerPlugin: number;
  readonly searchLeadMs: number;
  readonly plugins: readonly LanePlugin[];
  readonly failureTakes: readonly LaneFailureTake[];
}

type Json = Record<string, unknown>;

function isObject(value: unknown): value is Json {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function bad(where: string, what: string): Error {
  return new Error(`${TAKES_FILE}: ${where} ${what}`);
}

function obj(value: unknown, where: string): Json {
  if (!isObject(value)) throw bad(where, 'must be an object');
  return value;
}

function arr(value: unknown, where: string): readonly unknown[] {
  if (!Array.isArray(value)) throw bad(where, 'must be an array');
  return value;
}

function num(o: Json, key: string, where: string, min = 0): number {
  const v = o[key];
  if (typeof v !== 'number' || !Number.isFinite(v) || v < min) throw bad(`${where}.${key}`, `must be a number ≥ ${String(min)}`);
  return v;
}

function int(o: Json, key: string, where: string, min = 0): number {
  const v = num(o, key, where, min);
  if (!Number.isInteger(v)) throw bad(`${where}.${key}`, 'must be an integer');
  return v;
}

function str(o: Json, key: string, where: string): string {
  const v = o[key];
  if (typeof v !== 'string' || v === '') throw bad(`${where}.${key}`, 'must be a non-empty string');
  return v;
}

function range(value: unknown, where: string): LaneRange {
  const o = obj(value, where);
  const r = { fromMs: num(o, 'fromMs', where), toMs: num(o, 'toMs', where) };
  if (r.toMs <= r.fromMs) throw bad(where, 'must end after it starts');
  return r;
}

/** A schedule form: its `kind` is checked here, the rest by the host adapter where it expands it (Phase 5). */
function form(value: unknown, where: string, kinds: readonly string[]): Json {
  const o = obj(value, where);
  if (typeof o.kind !== 'string' || !kinds.includes(o.kind)) throw bad(`${where}.kind`, `must be one of ${kinds.join(', ')}`);
  return o;
}

function readPlugin(value: unknown, where: string): LanePlugin {
  const o = obj(value, where);
  const moduleVariable = str(o, 'moduleVariable', where);
  if (moduleVariable !== 'KRATE_DEMO_FIXTURE_VST3' && moduleVariable !== 'KRATE_DEMO_PROFUNDUM_VST3') {
    throw bad(`${where}.moduleVariable`, 'must be KRATE_DEMO_FIXTURE_VST3 or KRATE_DEMO_PROFUNDUM_VST3');
  }
  const entries = arr(o.parameterMap, `${where}.parameterMap`).map((e, i) => {
    const w = `${where}.parameterMap[${String(i)}]`;
    const entry = obj(e, w);
    return { semanticId: str(entry, 'semanticId', w), vstId: int(entry, 'vstId', w) as VstParamId };
  });
  const size = obj(o.videoSize, `${where}.videoSize`);
  const seeds = arr(o.seeds, `${where}.seeds`).map((s, i): SeedFile => {
    const w = `${where}.seeds[${String(i)}]`;
    const seed = obj(s, w);
    const keys = seed.sessionStartKeys === undefined ? [] : arr(seed.sessionStartKeys, `${w}.sessionStartKeys`)
      .map((k) => {
        if (typeof k !== 'string') throw bad(`${w}.sessionStartKeys`, 'must hold strings');
        return k;
      });
    if (typeof seed.content !== 'string') throw bad(`${w}.content`, 'must be a string');
    return { relativePath: str(seed, 'relativePath', w), content: seed.content, sessionStartKeys: keys };
  });
  const c = obj(o.content, `${where}.content`);
  const cw = `${where}.content`;
  const content: LaneContent = {
    durationMs: num(c, 'durationMs', cw, 1),
    midi: arr(c.midi, `${cw}.midi`).map((m, i) => form(m, `${cw}.midi[${String(i)}]`, ['note', 'chord', 'sequence',
      'wait']) as unknown as MidiForm),
    transitions: arr(c.transitions, `${cw}.transitions`).map((t, i) => form(t, `${cw}.transitions[${String(i)}]`,
      ['immediate', 'ramp', 'hold', 'sweep', 'together']) as unknown as TransitionForm),
    audibleIntervals: arr(c.audibleIntervals, `${cw}.audibleIntervals`).map((a, i) => {
      const w = `${cw}.audibleIntervals[${String(i)}]`;
      const r = range({ fromMs: obj(a, w).startMs, toMs: obj(a, w).endMs }, w);
      return { startMs: r.fromMs, endMs: r.toMs };
    }),
    visibleChanges: arr(c.visibleChanges, `${cw}.visibleChanges`).map((v, i) => {
      const w = `${cw}.visibleChanges[${String(i)}]`;
      const change = obj(v, w);
      return { atMs: num(change, 'atMs', w), label: str(change, 'label', w) };
    }),
  };
  let avStep: LanePlugin['avStep'] = null;
  if (o.avStep !== null) {
    const a = obj(o.avStep, `${where}.avStep`);
    avStep = { atMs: num(a, 'atMs', `${where}.avStep`), before: range(a.before, `${where}.avStep.before`),
      after: range(a.after, `${where}.avStep.after`) };
    if (!(avStep.before.toMs <= avStep.atMs && avStep.atMs <= avStep.after.fromMs)) {
      throw bad(`${where}.avStep`, 'must lie between its before and after ranges');
    }
  }
  return {
    key: str(o, 'key', where),
    moduleVariable,
    parameterMap: { entries },
    editorTitlePrefix: str(o, 'editorTitlePrefix', where),
    contentScale: num(o, 'contentScale', where, Number.MIN_VALUE),
    videoSize: { width: int(size, 'width', `${where}.videoSize`, 2), height: int(size, 'height', `${where}.videoSize`, 2) },
    seeds,
    content,
    avStep,
  };
}

/** lane-c9-takes.json, version-checked where it is read: anything but `schemaVersion: 1` is refused by name first. */
export function readLaneTakes(file: string = TAKES_FILE): LaneTakes {
  const root = obj(JSON.parse(fs.readFileSync(file, 'utf8')), 'the file');
  if (root.schemaVersion !== 1) {
    throw new Error(`${file}: schemaVersion ${JSON.stringify(root.schemaVersion)} is not 1, the version this reader knows`);
  }
  const p = obj(root.process, 'process');
  if (p.pacing !== 'realtime') throw bad('process.pacing', 'must be realtime (FR-006)');
  if (p.channels !== 'stereo' && p.channels !== 'mono') throw bad('process.channels', 'must be stereo or mono');
  const plugins = arr(root.plugins, 'plugins').map((v, i) => readPlugin(v, `plugins[${String(i)}]`));
  const keys = new Set(plugins.map((pl) => pl.key));
  if (keys.size !== plugins.length) throw bad('plugins', 'must have unique keys');
  const failureTakes = arr(root.failureTakes, 'failureTakes').map((v, i): LaneFailureTake => {
    const w = `failureTakes[${String(i)}]`;
    const f = obj(v, w);
    const kind = str(f, 'kind', w);
    const plugin = str(f, 'plugin', w);
    if (!keys.has(plugin)) throw bad(`${w}.plugin`, `names no plugin of this file: ${plugin}`);
    if (kind === 'host_kill') {
      return { takeId: str(f, 'takeId', w), kind, plugin, killAfterMs: num(f, 'killAfterContentStartMs', w) };
    }
    if (kind === 'driver_kill') {
      return { takeId: str(f, 'takeId', w), kind, plugin, killAfterMs: num(f, 'killAfterRecordingMs', w) };
    }
    throw bad(`${w}.kind`, 'must be host_kill or driver_kill');
  });
  return {
    process: { sampleRate: int(p, 'sampleRate', 'process', 1), blockSize: int(p, 'blockSize', 'process', 1),
      channels: p.channels, pacing: 'realtime' },
    frameRate: int(root, 'frameRate', 'the file', 1),
    takesPerPlugin: int(root, 'takesPerPlugin', 'the file', 1),
    searchLeadMs: num(obj(root.avCheck, 'avCheck'), 'searchLeadMs', 'avCheck'),
    plugins,
    failureTakes,
  };
}

export function lanePlugin(takes: LaneTakes, key: string): LanePlugin {
  const plugin = takes.plugins.find((p) => p.key === key);
  if (plugin === undefined) throw new Error(`${TAKES_FILE}: no plugin ${key}`);
  return plugin;
}

// ---- One host session per take --------------------------------------------------------------------------------------

/** The session directory's marker (src/host/session-dir.ts:15). */
const SESSION_MARKER = '.krate-demo-session';

export interface LaneSession {
  readonly adapter: HostAdapter;
  /** The host's `APPDATA` / `USERPROFILE`: the adapter's marked directory under os.tmpdir() (DS8). */
  readonly sessionDir: string;
  hostPid(): number | undefined;
  markerPresent(): boolean;
}

/** Opens the plugin by its build-tree path from the lane's variables, with its seeds, recording under `dir`. */
export async function openLaneSession(env: CaptureLaneEnv, plugin: LanePlugin, dir: string): Promise<LaneSession> {
  const modulePath = plugin.moduleVariable === 'KRATE_DEMO_FIXTURE_VST3' ? env.fixtureVst3 : env.profundumVst3;
  const recordDir = path.join(dir, 'host-record');
  const workDir = path.join(dir, 'host-work');
  fs.mkdirSync(recordDir, { recursive: true });
  fs.mkdirSync(workDir, { recursive: true });
  let pid: number | undefined;
  // spawnHost unchanged; the wrapper only keeps the host's PID, for SC-012's kill and its check.
  const launcher: HostLauncher = (exe, args, childEnv) => {
    const child = spawnHost(exe, args, childEnv);
    pid = child.pid;
    return child;
  };
  const adapter = await openHostSession({ hostExe: env.hostExe, modulePath, parameterMap: plugin.parameterMap,
    presetMap: { entries: [] }, seeds: plugin.seeds, recordDir, workDir, launcher });
  const sessionDir = adapter.presentation.sessionDir;
  return {
    adapter,
    sessionDir,
    hostPid: () => pid,
    markerPresent: () => fs.existsSync(path.join(sessionDir, SESSION_MARKER)),
  };
}

export interface TakePaths { readonly video: string; readonly wav: string; readonly record: string; readonly log: string }

export function takePaths(takeDir: string): TakePaths {
  return { video: path.join(takeDir, 'video.mkv'), wav: path.join(takeDir, 'audio.wav'),
    record: path.join(takeDir, 'record.json'), log: path.join(takeDir, 'take-log.jsonl') };
}

export interface StartedTake {
  readonly controller: CaptureController;
  readonly started: TakeStarted;
  readonly content: TakeContent;
  readonly paths: TakePaths;
  readonly editorTitle: string;
  ffmpegPid(): number | undefined;
}

/**
 * Opens the editor under a title unique to the take, starts the take through the production controller (its
 * `launchRecorder` wrapped only to keep FFmpeg's PID) and uploads the plugin's content at the content start.
 */
export async function startLaneTake(takes: LaneTakes, plugin: LanePlugin, session: LaneSession, takeId: string,
  takeDir: string): Promise<StartedTake> {
  const editorTitle = `${plugin.editorTitlePrefix} ${takeId}`;
  await session.adapter.presentation.openEditor(editorTitle);
  let pid: number | undefined;
  const launchRecorder: RecorderLauncher = (exe, args, childEnv) => {
    const child = productionSeams.launchRecorder(exe, args, childEnv);
    pid = child.pid;
    return child;
  };
  const controller = createCaptureController({ launchRecorder });
  const paths = takePaths(takeDir);
  const started = await controller.start({
    takeId,
    host: session.adapter,
    editorTitle,
    process: takes.process,
    env: { ...process.env },
    paths,
    configuration: { videoSize: plugin.videoSize, contentScale: plugin.contentScale, frameRate: takes.frameRate },
  });
  const at = (ms: number): number => started.contentStartSample + msToSamples(ms, started.sampleRate);
  const items: ScheduleItem[] = [...plugin.content.transitions, ...plugin.content.midi];
  await session.adapter.uploadSchedule(items, { atSample: started.contentStartSample });
  const content: TakeContent = {
    contentEndSample: at(plugin.content.durationMs),
    markers: [],
    audibleIntervals: plugin.content.audibleIntervals.map((a) => ({ startSample: at(a.startMs), endSample: at(a.endMs) })),
    visibleChanges: plugin.content.visibleChanges.map((v) => ({ sample: at(v.atMs), label: v.label })),
  };
  return { controller, started, content, paths, editorTitle, ffmpegPid: () => pid };
}

// ---- SC-012's driver ---------------------------------------------------------------------------------------------------

function say(line: string): void {
  process.stdout.write(`${line}\n`);
}

/** Opens a session, starts a take and keeps recording until this process is killed. */
async function runDriver(argument: string): Promise<void> {
  const env = requireCaptureLaneEnv();
  const parsed: unknown = JSON.parse(argument);
  if (!isObject(parsed) || typeof parsed.takeId !== 'string' || typeof parsed.takeDir !== 'string' ||
    typeof parsed.plugin !== 'string' || !path.isAbsolute(parsed.takeDir)) {
    throw new Error('the driver argument must be {"takeId": string, "takeDir": absolute path, "plugin": string}');
  }
  const takes = readLaneTakes();
  const plugin = lanePlugin(takes, parsed.plugin);
  fs.mkdirSync(parsed.takeDir, { recursive: true });
  const session = await openLaneSession(env, plugin, parsed.takeDir);
  say(`session-dir ${session.sessionDir}`);
  say(`marker-present ${String(session.markerPresent())}`);
  say(`host-pid ${String(session.hostPid() ?? 'none')}`);
  const take = await startLaneTake(takes, plugin, session, parsed.takeId, parsed.takeDir);
  say(`ffmpeg-pid ${String(take.ffmpegPid() ?? 'none')}`);
  say('recording');
  // The live host and recorder keep this process running; the interval makes sure of it until the kill.
  setInterval(() => undefined, 60_000);
}

const entry = process.argv[1];
if (entry !== undefined && path.resolve(entry) === fileURLToPath(import.meta.url)) {
  const [flag, argument] = process.argv.slice(2);
  if (flag !== '--driver' || argument === undefined) {
    process.stderr.write('usage: node tests/capture-real/capture-lane-env.ts --driver \'<json>\'\n');
    process.exit(2);
  }
  try {
    await runDriver(argument);
  } catch (error) {
    process.stderr.write(`capture-lane-env driver: ${error instanceof Error ? error.message : String(error)}\n`);
    process.exit(1);
  }
}
