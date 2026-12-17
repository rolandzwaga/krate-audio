// SC-004, SC-006, SC-012 and SC-047 on Profundum, through the host adapter (specs/krate-demo-phase5/spec.md FR-122,
// SC-004, SC-006, SC-012, SC-047; plan.md section 7.4 row `host-profundum.adapter.test.ts`; tasks.md T043).
//
// Opt-in: collected only by vitest.host.config.ts (`npm run test:host`, plan PD17) and run only by lane P5
// (specs/krate-demo-phase5/evidence/lane-p5-profundum.mjs), which builds Profundum in the phase tree with installs OFF
// and points KRATE_DEMO_PROFUNDUM_VST3 at `<tree>/VST3/Release/Profundum.vst3`. The plugin is loaded by that explicit
// build-tree path only; every host runs with APPDATA and USERPROFILE set to the adapter's marked session directory
// (FR-100), seeded with Profundum's `update_state.json` (plan section 6, "Settings redirection") so its UpdateChecker
// reads a fresh cooldown and never fetches; every record, log and WAV goes to a per-test temporary directory.
//
// Test data (plugin-specific knowledge lives here, never in src/host):
// - The ParameterIdMap: one semantic ID `profundum.<lowerCamel name>` per ID of the SC-003 oracle
//   `apps/krate-demo/host/tests/data/profundum-parameter-ids.json`, read at run time. The oracle holds IDs only; the
//   names are the `ParameterIDs` enumerators of the oracle's own source (`plugins/profundum/src/plugin_ids.h:132-250`,
//   e.g. `kOutputGainId = 0` -> `profundum.outputGain`), also read at run time with the oracle's derivation rule
//   (`profundum-parameter-ids.md` "Rule": an enumerator without an initializer is the previous one plus one; the
//   `*ParamRangeEnd` sentinels and `kNumRoutedIds` are not ParamIDs).
// - The PresetPathMap: two factory presets from `plugins/profundum/resources/presets/` by repo path.
//
// The host delivery log read for SC-006 is the host log's JSONL (`apps/krate-demo/host/src/host_log.h:5-7`: every line
// is `{tNs, thread, event, fields}`; `apply_param` records carry `a` = scheduled absolute sample, `b` = applied absolute
// sample, `id`, `v` = value, `uploadId`, `transition`, host_log.h:27-29). The "0 messages" check for UnknownPreset reads
// the adapter's protocol log (`<workDir>/protocol.jsonl`, every sent and received line, plan section 3.21 `client.ts`).
// The null depth is spec SC-010's: 20 log10(rms(a - b) / rms(a)) per channel over the overlapping frames, worst channel,
// never a digest of float samples; the WAVs are RIFF/WAVE tag 3, 32-bit float (plan section 3.11 `WavWriter`, FR-025).

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { afterEach, describe, expect, it } from 'vitest';

import { openHostSession } from '../../src/host/adapter.ts';
import { HostAdapterError, type HostErrorName } from '../../src/host/errors.ts';
import type { HostAdapter } from '../../src/host/index.ts';
import type {
  HostEvent,
  HostOutcome,
  HostSessionOptions,
  ParameterDumpEntry,
  ParameterIdMap,
  PresetPathMap,
  ProcessConfiguration,
  SeedFile,
  StateBlob,
  VstParamId,
} from '../../src/host/types.ts';
import { requireRealHostEnv, useRealHostTempDir } from './real-host-env.ts';

const env = requireRealHostEnv(['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_PROFUNDUM_VST3']);
const HOST_EXE = env.KRATE_DEMO_HOST_EXE ?? '';
const PROFUNDUM_VST3 = env.KRATE_DEMO_PROFUNDUM_VST3 ?? '';

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
const ID_ORACLE = path.join(REPO_ROOT, 'apps/krate-demo/host/tests/data/profundum-parameter-ids.json');
const PLUGIN_IDS_H = path.join(REPO_ROOT, 'plugins/profundum/src/plugin_ids.h');
const PRESET_DIR = path.join(REPO_ROOT, 'plugins/profundum/resources/presets');

/** Lane P5's run configuration: realtime, the mode recorded runs use (DS6). */
const CONFIG: ProcessConfiguration = { sampleRate: 48000, blockSize: 256, channels: 'stereo', pacing: 'realtime' };

/** SC-004 / SC-012 tolerance for a continuous parameter (P1-10's criterion). */
const READBACK_TOLERANCE = 1e-6;
/** SC-006: the ramp duration. */
const RAMP_MS = 500;
/** SC-047: the render compared after a reset, and its null bar. */
const RENDER_MS = 2000;
const NULL_BAR_DB = -80;
/** SC-047's "one schedule": one bass note, the same in every render. */
const RENDER_NOTE = { kind: 'note', atMs: 100, note: 36, velocity: 100, durationMs: 1000 } as const;

const PRESETS = [
  { presetId: 'profundum.preset.bodyWave', relative: 'Animated/Body Wave.vstpreset' },
  { presetId: 'profundum.preset.deep808', relative: 'Kicks/Deep 808.vstpreset' },
] as const;

/** Profundum's update-check state (plan section 6 "Settings redirection"; update_checker.cpp `loadState`). */
const UPDATE_STATE_SEED: SeedFile = {
  relativePath: 'Krate Audio/Profundum/update_state.json',
  content: '{"last_check_epoch": 0}\n',
  sessionStartKeys: ['last_check_epoch'],
};

// ---- Test data: the ParameterIdMap and the PresetPathMap ----------------------------------------------------------

function isObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** The oracle's IDs, with its schema version checked where it is read. */
function readIdOracle(): readonly number[] {
  const parsed: unknown = JSON.parse(fs.readFileSync(ID_ORACLE, 'utf8'));
  if (!isObject(parsed) || parsed.schemaVersion !== 1 || !Array.isArray(parsed.ids)) {
    throw new Error(`${ID_ORACLE}: expected {schemaVersion: 1, ids: number[]}`);
  }
  const ids: number[] = [];
  for (const id of parsed.ids) {
    if (typeof id !== 'number' || !Number.isInteger(id) || id < 0) throw new Error(`${ID_ORACLE}: bad id ${String(id)}`);
    ids.push(id);
  }
  return ids;
}

/** ParamID -> enumerator name of `ParameterIDs`, by the oracle's derivation rule (profundum-parameter-ids.md "Rule"). */
function readEnumeratorNames(): ReadonlyMap<number, string> {
  const text = fs.readFileSync(PLUGIN_IDS_H, 'utf8');
  const open = /enum\s+ParameterIDs\b[^{]*\{/.exec(text);
  if (open === null) throw new Error(`${PLUGIN_IDS_H}: enum ParameterIDs not found`);
  const bodyStart = open.index + open[0].length;
  const bodyEnd = text.indexOf('};', bodyStart);
  if (bodyEnd < 0) throw new Error(`${PLUGIN_IDS_H}: enum ParameterIDs has no closing brace`);
  const body = text.slice(bodyStart, bodyEnd).replace(/\/\/[^\n]*/g, '');

  const names = new Map<number, string>();
  let next = 0;
  for (const raw of body.split(',')) {
    const token = raw.trim();
    if (token === '') continue;
    const m = /^(k\w+)(?:\s*=\s*(\d+))?$/.exec(token);
    if (m === null) throw new Error(`${PLUGIN_IDS_H}: unexpected enumerator "${token}"`);
    const name = m[1] ?? '';
    const value = m[2] === undefined ? next : Number(m[2]);
    next = value + 1;
    if (name.endsWith('ParamRangeEnd') || name === 'kNumRoutedIds') continue;
    if (names.has(value)) throw new Error(`${PLUGIN_IDS_H}: two enumerators have the value ${String(value)}`);
    names.set(value, name);
  }
  return names;
}

/** `kOutputGainId` -> `profundum.outputGain`. */
function semanticIdOf(enumerator: string): string {
  const m = /^k(\w+)Id$/.exec(enumerator);
  const stem = m?.[1];
  if (stem === undefined || stem === '') throw new Error(`enumerator ${enumerator} is not k<Name>Id`);
  return `profundum.${stem.charAt(0).toLowerCase()}${stem.slice(1)}`;
}

function profundumParameterMap(): ParameterIdMap {
  const names = readEnumeratorNames();
  const entries = readIdOracle().map((id) => {
    const name = names.get(id);
    if (name === undefined) throw new Error(`oracle ID ${String(id)} has no enumerator in ${PLUGIN_IDS_H}`);
    return { semanticId: semanticIdOf(name), vstId: id as VstParamId };
  });
  if (new Set(entries.map((e) => e.semanticId)).size !== entries.length) throw new Error('semantic IDs are not unique');
  return { entries };
}

function profundumPresetMap(): PresetPathMap {
  return { entries: PRESETS.map((p) => ({ presetId: p.presetId, path: path.join(PRESET_DIR, p.relative) })) };
}

const PARAMETER_MAP = profundumParameterMap();
const PRESET_MAP = profundumPresetMap();
const SEMANTIC_BY_VST = new Map<number, string>(PARAMETER_MAP.entries.map((e) => [e.vstId, e.semanticId]));

// ---- Sessions -----------------------------------------------------------------------------------------------------

const temp = useRealHostTempDir();
const openSessions = new Set<HostAdapter>();
let sessionCount = 0;

interface Session {
  readonly adapter: HostAdapter;
  readonly dir: string;
  readonly applied: Extract<HostEvent, { method: 'schedule.applied' }>['params'][];
}

function sessionOptions(dir: string, overrides: Partial<HostSessionOptions> = {}): HostSessionOptions {
  const recordDir = path.join(dir, 'record');
  const workDir = path.join(dir, 'work');
  fs.mkdirSync(recordDir, { recursive: true });
  fs.mkdirSync(workDir, { recursive: true });
  return {
    hostExe: HOST_EXE,
    modulePath: PROFUNDUM_VST3,
    parameterMap: PARAMETER_MAP,
    presetMap: PRESET_MAP,
    seeds: [UPDATE_STATE_SEED],
    recordDir,
    workDir,
    ...overrides,
  };
}

async function openProfundum(name: string): Promise<Session> {
  sessionCount += 1;
  const dir = path.join(temp.path, `${String(sessionCount)}-${name}`);
  const adapter = await openHostSession(sessionOptions(dir));
  openSessions.add(adapter);
  const applied: Session['applied'] = [];
  adapter.onEvent((event) => {
    if (event.method === 'schedule.applied') applied.push(event.params);
  });
  return { adapter, dir, applied };
}

/** Shuts the session down and checks it ended clean, with the update-check seed untouched. */
async function closeSession(session: Session): Promise<HostOutcome> {
  openSessions.delete(session.adapter);
  const outcome = await session.adapter.shutdown();
  expect(outcome.outcome).toBe('stopped');
  expect(outcome.record.ok).toBe(true);
  for (const seed of outcome.record.seeds) expect(seed.sha256After, seed.relativePath).toBe(seed.sha256Before);
  return outcome;
}

// Registered after useRealHostTempDir, so it runs before the directory is removed: vitest's default `sequence.hooks`
// is 'stack', "after" hooks in reverse order (https://github.com/vitest-dev/vitest/blob/main/docs/config/sequence.md).
afterEach(async () => {
  const left = [...openSessions];
  openSessions.clear();
  for (const adapter of left) {
    try {
      await adapter.shutdown();
    } catch {
      // A test that failed mid-session may have ended its host already; its own assertion is the reported failure.
    }
  }
});

// ---- Helpers ------------------------------------------------------------------------------------------------------

async function failure(promise: Promise<unknown>): Promise<unknown> {
  try {
    await promise;
  } catch (error: unknown) {
    return error;
  }
  throw new Error('expected a rejection, the call resolved');
}

function expectHostError(error: unknown, name: HostErrorName): HostAdapterError {
  expect(error).toBeInstanceOf(HostAdapterError);
  const typed = error as HostAdapterError;
  expect(typed.name_).toBe(name);
  return typed;
}

function semanticOf(entry: ParameterDumpEntry): string {
  const id = SEMANTIC_BY_VST.get(entry.id);
  if (id === undefined) throw new Error(`dump entry ${String(entry.id)} is not mapped`);
  return id;
}

/** The mapped dump entries SC-004 sets: `canAutomate` and not `isReadOnly`. */
function settable(dump: readonly ParameterDumpEntry[]): readonly ParameterDumpEntry[] {
  return dump.filter((e) => SEMANTIC_BY_VST.has(e.id) && e.canAutomate && !e.isReadOnly);
}

/** A stepped parameter's normalized value nearest `v` (SC-004: "the step nearest each"). */
function nearestStep(entry: ParameterDumpEntry, v: number): number {
  return Math.round(v * entry.stepCount) / entry.stepCount;
}

async function expectReadback(adapter: HostAdapter, entry: ParameterDumpEntry, expected: number): Promise<void> {
  const id = semanticOf(entry);
  const read = await adapter.getParameter(id);
  if (entry.stepCount > 0) expect(read, `${id} (stepCount ${String(entry.stepCount)})`).toBe(expected);
  else expect(Math.abs(read - expected), `${id}: read ${String(read)}, set ${String(expected)}`).toBeLessThanOrEqual(READBACK_TOLERANCE);
}

async function readAll(adapter: HostAdapter): Promise<ReadonlyMap<string, number>> {
  const values = new Map<string, number>();
  for (const { semanticId } of PARAMETER_MAP.entries) values.set(semanticId, await adapter.getParameter(semanticId));
  return values;
}

function sleep(ms: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

/** Polls `stats()` until the run has written `frames` WAV frames. */
async function waitForWavFrames(adapter: HostAdapter, frames: number): Promise<void> {
  const deadline = Date.now() + 60_000;
  while ((await adapter.stats()).wavFrames < frames) {
    if (Date.now() > deadline) throw new Error(`the run did not reach ${String(frames)} WAV frames within 60 s`);
    await sleep(100);
  }
}

/** Some audible change before a reset: the first `count` settable continuous parameters to a value off their default. */
async function changeParameters(adapter: HostAdapter, dump: readonly ParameterDumpEntry[], count: number): Promise<void> {
  const continuous = settable(dump).filter((e) => e.stepCount === 0 && !e.isHidden && !e.isBypass).slice(0, count);
  expect(continuous.length).toBe(count);
  for (const entry of continuous) {
    await adapter.setParameter(semanticOf(entry), entry.defaultNormalizedValue < 0.5 ? 0.8 : 0.2);
  }
}

/** Plays a note in a run of its own (SC-047 "play notes"). */
async function playNotes(session: Session, config: ProcessConfiguration, name: string): Promise<void> {
  const sampleRate = config.sampleRate ?? 0;
  await session.adapter.uploadSchedule([{ kind: 'chord', atMs: 50, notes: [36, 43], velocity: 110, durationMs: 300 }], {
    atSample: 0,
  });
  await session.adapter.start(path.join(session.dir, `${name}.wav`), { startSample: 0 });
  await waitForWavFrames(session.adapter, Math.round((sampleRate * 600) / 1000));
  await session.adapter.stop();
}

/** SC-047's render: RENDER_NOTE from sample 0, at least RENDER_MS of audio; returns the WAV path. */
async function render(session: Session, config: ProcessConfiguration, name: string): Promise<string> {
  const sampleRate = config.sampleRate ?? 0;
  const wavPath = path.join(session.dir, `${name}.wav`);
  await session.adapter.uploadSchedule([RENDER_NOTE], { atSample: 0 });
  await session.adapter.start(wavPath, { startSample: 0 });
  await waitForWavFrames(session.adapter, Math.round((sampleRate * RENDER_MS) / 1000));
  await session.adapter.stop();
  return wavPath;
}

// ---- WAV and null depth -------------------------------------------------------------------------------------------

interface FloatWav {
  readonly sampleRate: number;
  readonly channels: readonly Float32Array[];
}

/** RIFF/WAVE, format tag 3, 32-bit float, interleaved (plan section 3.11 `WavWriter`). */
function readFloatWav(file: string): FloatWav {
  const buf = fs.readFileSync(file);
  if (buf.toString('ascii', 0, 4) !== 'RIFF' || buf.toString('ascii', 8, 12) !== 'WAVE') throw new Error(`${file}: not RIFF/WAVE`);
  let format: { tag: number; channels: number; sampleRate: number; bits: number } | undefined;
  let data: { offset: number; size: number } | undefined;
  let pos = 12;
  while (pos + 8 <= buf.length) {
    const id = buf.toString('ascii', pos, pos + 4);
    const size = buf.readUInt32LE(pos + 4);
    const body = pos + 8;
    if (id === 'fmt ') {
      format = {
        tag: buf.readUInt16LE(body),
        channels: buf.readUInt16LE(body + 2),
        sampleRate: buf.readUInt32LE(body + 4),
        bits: buf.readUInt16LE(body + 14),
      };
    } else if (id === 'data') {
      data = { offset: body, size: Math.min(size, buf.length - body) };
    }
    pos = body + size + (size & 1);
  }
  if (format === undefined || data === undefined) throw new Error(`${file}: no fmt or data chunk`);
  if (format.tag !== 3 || format.bits !== 32 || format.channels < 1) {
    throw new Error(`${file}: expected 32-bit float (tag 3), got tag ${String(format.tag)}, ${String(format.bits)} bits`);
  }
  const frames = Math.floor(data.size / (4 * format.channels));
  const channels = Array.from({ length: format.channels }, () => new Float32Array(frames));
  for (let f = 0; f < frames; f++) {
    for (let c = 0; c < format.channels; c++) {
      const channel = channels[c];
      if (channel !== undefined) channel[f] = buf.readFloatLE(data.offset + 4 * (f * format.channels + c));
    }
  }
  return { sampleRate: format.sampleRate, channels };
}

/** Spec SC-010: 20 log10(rms(a - b) / rms(a)) over `frames`, per channel, the worst (highest) channel. */
function worstNullDepthDb(a: FloatWav, b: FloatWav, frames: number): number {
  expect(b.channels.length).toBe(a.channels.length);
  let worst = Number.NEGATIVE_INFINITY;
  a.channels.forEach((ca, c) => {
    const cb = b.channels[c] ?? new Float32Array(0);
    expect(ca.length).toBeGreaterThanOrEqual(frames);
    expect(cb.length).toBeGreaterThanOrEqual(frames);
    let sumA = 0;
    let sumD = 0;
    for (let n = 0; n < frames; n++) {
      const x = ca[n] ?? 0;
      const d = x - (cb[n] ?? 0);
      sumA += x * x;
      sumD += d * d;
    }
    expect(sumA, `channel ${String(c)} of the reference render is silent`).toBeGreaterThan(0);
    const depth = sumD === 0 ? Number.NEGATIVE_INFINITY : 10 * Math.log10(sumD / sumA);
    worst = Math.max(worst, depth);
  });
  return worst;
}

function expectRendersNull(wavA: string, wavB: string): void {
  const a = readFloatWav(wavA);
  const b = readFloatWav(wavB);
  expect(b.sampleRate).toBe(a.sampleRate);
  const depth = worstNullDepthDb(a, b, Math.round((a.sampleRate * RENDER_MS) / 1000));
  expect(depth, `null depth ${String(depth)} dB`).toBeLessThanOrEqual(NULL_BAR_DB);
}

// ---- Logs ---------------------------------------------------------------------------------------------------------

function jsonLines(file: string): unknown[] {
  return fs
    .readFileSync(file, 'utf8')
    .split(/\r?\n/)
    .filter((line) => line.trim() !== '')
    .map((line): unknown => JSON.parse(line));
}

/**
 * The methods of the requests the adapter sent, in order. A request is the only message with both a top-level
 * `method` and a top-level `id` (responses have no `method`, notifications no `id`); a line wrapping the message
 * (`{line: ...}`) is unwrapped first.
 */
function sentRequestMethods(protocolLog: string): string[] {
  const methods: string[] = [];
  for (const record of jsonLines(protocolLog)) {
    let message: unknown = record;
    if (isObject(record) && typeof record.line === 'string') message = JSON.parse(record.line);
    else if (isObject(record) && isObject(record.line)) message = record.line;
    if (isObject(message) && typeof message.method === 'string' && typeof message.id === 'number') {
      methods.push(message.method);
    }
  }
  return methods;
}

interface AppliedParam {
  readonly scheduled: number;
  readonly applied: number;
  readonly value: number;
}

/** The host log's `apply_param` records of one ParamID, in log order (host_log.h:27-29). */
function appliedParams(hostLog: string, vstId: number): AppliedParam[] {
  const out: AppliedParam[] = [];
  for (const line of jsonLines(hostLog)) {
    if (!isObject(line) || line.event !== 'apply_param' || !isObject(line.fields)) continue;
    const f = line.fields;
    if (Number(f.id) !== vstId) continue;
    out.push({ scheduled: Number(f.a), applied: Number(f.b), value: Number(f.v) });
  }
  return out;
}

function recordPath(outcome: HostOutcome, file: string): string {
  return path.resolve(path.dirname(outcome.recordPath), file);
}

// ---- Cases --------------------------------------------------------------------------------------------------------

describe('Profundum through the host adapter (lane P5)', () => {
  it('the ParameterIdMap covers the oracle and every mapped ParamID is in the real dump (FR-102, SC-004)', async () => {
    expect(PARAMETER_MAP.entries.length).toBe(readIdOracle().length);
    for (const preset of PRESET_MAP.entries) expect(fs.existsSync(preset.path), preset.path).toBe(true);

    const session = await openProfundum('map-check');
    const dumpIds = new Set<number>((await session.adapter.listParameters()).map((e) => e.id));
    const missing = PARAMETER_MAP.entries.filter((e) => !dumpIds.has(e.vstId));
    expect(missing).toEqual([]);
    await closeSession(session);
  });

  it('a map with one ParamID absent from the dump fails the load with ParameterMapMismatch naming it (SC-004)', async () => {
    // 1012 is kNumRoutedIds (plugin_ids.h:250), the route-table size, not a ParamID.
    const absent = { semanticId: 'profundum.absentParameter', vstId: 1012 as VstParamId };
    sessionCount += 1;
    const dir = path.join(temp.path, `${String(sessionCount)}-map-mismatch`);
    const options = sessionOptions(dir, { parameterMap: { entries: [...PARAMETER_MAP.entries, absent] } });

    const error = expectHostError(await failure(openHostSession(options)), 'ParameterMapMismatch');
    expect(error.message).toContain(absent.semanticId);
    const listed = JSON.stringify(error.data);
    expect(listed).toContain(`"semanticId":"${absent.semanticId}"`);
    expect(listed).toContain('"vstId":1012');
    expect(listed).not.toContain('"semanticId":"profundum.outputGain"');
  });

  it('every automatable, writable parameter is set to 0.25 and 0.75 and read back by semantic ID (SC-004)', async () => {
    const session = await openProfundum('set-every-parameter');
    const targets = settable(await session.adapter.listParameters());
    expect(targets.length).toBeGreaterThan(0);

    for (const entry of targets) {
      for (const v of [0.25, 0.75]) {
        const value = entry.stepCount > 0 ? nearestStep(entry, v) : v;
        await session.adapter.setParameter(semanticOf(entry), value);
        await expectReadback(session.adapter, entry, value);
      }
    }
    await closeSession(session);
  });

  it('a 500 ms ramp on a continuous and on a stepped parameter is delivered on its samples and ends on the target (SC-006)', async () => {
    const session = await openProfundum('ramps');
    const dump = await session.adapter.listParameters();
    const candidates = settable(dump).filter((e) => !e.isHidden && !e.isBypass);
    const continuous = candidates.find((e) => e.stepCount === 0);
    const stepped = candidates.find((e) => e.stepCount >= 2 && e.stepCount <= 256);
    expect(continuous, 'a continuous automatable parameter').toBeDefined();
    expect(stepped, 'a stepped automatable parameter').toBeDefined();
    if (continuous === undefined || stepped === undefined) return;

    const config = await session.adapter.configure(CONFIG);
    const blockSize = config.blockSize ?? 0;
    const sampleRate = config.sampleRate ?? 0;
    await session.adapter.start(path.join(session.dir, 'ramps.wav'), { startSample: 0 });

    const ramps: { entry: ParameterDumpEntry; target: number }[] = [];
    for (const entry of [continuous, stepped]) {
      const id = semanticOf(entry);
      const current = await session.adapter.getParameter(id);
      const goal = current < 0.5 ? 0.75 : 0.25;
      const target = entry.stepCount > 0 ? nearestStep(entry, goal) : goal;
      expect(target).not.toBe(current);
      await session.adapter.setParameter(id, target, { rampDurationMs: RAMP_MS });
      // FR-147: the awaited ramp has its last point applied and mirrored, so the controller holds the target.
      expect(await session.adapter.getParameter(id), id).toBe(target);
      ramps.push({ entry, target });
    }

    const stats = await session.adapter.stats();
    expect(stats.droppedLogRecords).toBe(0);
    await session.adapter.stop();
    const outcome = await closeSession(session);

    expect(session.applied.length).toBeGreaterThan(0);
    for (const applied of session.applied) {
      expect(applied.mismatches).toBe(0);
      expect(applied.dropped).toBe(0);
    }

    const hostLog = recordPath(outcome, outcome.record.hostLog);
    const requestedSamples = Math.round((RAMP_MS * sampleRate) / 1000);
    for (const { entry, target } of ramps) {
      const id = semanticOf(entry);
      const points = appliedParams(hostLog, entry.id);
      expect(points.length, `${id}: apply_param records`).toBeGreaterThanOrEqual(2);
      for (const p of points) expect(p.applied, `${id}: scheduled ${String(p.scheduled)}`).toBe(p.scheduled);
      const first = points[0];
      const last = points[points.length - 1];
      if (first === undefined || last === undefined) return;
      expect(last.value, `${id}: last applied value`).toBe(target);
      expect(Math.abs(last.applied - first.applied - requestedSamples), `${id}: applied span`).toBeLessThanOrEqual(blockSize);
    }
  });

  it('loadPreset of two factory presets reads back as a fresh controller reads their captured state (SC-012)', async () => {
    const session = await openProfundum('presets');
    const initial = await session.adapter.captureState();
    const loaded: string[] = [];

    for (const preset of PRESETS) {
      await session.adapter.loadPreset(preset.presetId);
      const values = await readAll(session.adapter);
      const state = await session.adapter.captureState();
      // Non-vacuity: the preset changed the state, and differs from the other preset.
      expect(state.component.sha256, preset.presetId).not.toBe(initial.component.sha256);
      expect(loaded, preset.presetId).not.toContain(state.component.sha256);
      loaded.push(state.component.sha256);

      const fresh = await openProfundum(`fresh-${preset.presetId}`);
      await fresh.adapter.applyState(state);
      const freshValues = await readAll(fresh.adapter);
      for (const [id, value] of values) {
        const freshValue = freshValues.get(id) ?? Number.NaN;
        expect(Math.abs(value - freshValue), `${preset.presetId} ${id}: ${String(value)} vs ${String(freshValue)}`).toBeLessThanOrEqual(
          READBACK_TOLERANCE,
        );
      }
      await closeSession(fresh);
    }
    await closeSession(session);
  });

  it('a preset ID absent from the PresetPathMap rejects UnknownPreset with 0 messages sent (SC-012)', async () => {
    const session = await openProfundum('unknown-preset');
    await session.adapter.stats();
    expectHostError(await failure(session.adapter.loadPreset('profundum.preset.notInTheMap')), 'UnknownPreset');
    await session.adapter.stats();
    const outcome = await closeSession(session);

    const methods = sentRequestMethods(recordPath(outcome, outcome.record.protocolLog));
    expect(methods).toContain('plugin.load');
    expect(methods).not.toContain('preset.load');
    // The two `process.stats` markers are adjacent: nothing was sent between them.
    const before = methods.indexOf('process.stats');
    expect(before).toBeGreaterThanOrEqual(0);
    expect(methods[before + 1]).toBe('process.stats');
  });

  it('resetToKnownState() with the default baseline restores the state after load and renders as a fresh session (SC-047)', async () => {
    const session = await openProfundum('reset-default');
    const afterLoad = await session.adapter.captureState();
    const dump = await session.adapter.listParameters();
    const config = await session.adapter.configure(CONFIG);

    await changeParameters(session.adapter, dump, 4);
    await session.adapter.loadPreset(PRESETS[0].presetId);
    await playNotes(session, config, 'notes');
    const changed = await session.adapter.captureState();
    expect(changed.component.sha256).not.toBe(afterLoad.component.sha256);

    await session.adapter.resetToKnownState();
    const reset = await session.adapter.captureState();
    expect(reset.component.base64).toBe(afterLoad.component.base64);
    const wavReset = await render(session, config, 'after-reset');
    await closeSession(session);

    const fresh = await openProfundum('reset-default-fresh');
    const freshConfig = await fresh.adapter.configure(CONFIG);
    const wavFresh = await render(fresh, freshConfig, 'fresh');
    await closeSession(fresh);

    expectRendersNull(wavFresh, wavReset);
  });

  it('resetToKnownState() with a registered baseline restores it byte for byte and renders as a session applying it (SC-047)', async () => {
    const session = await openProfundum('reset-registered');
    const afterLoad = await session.adapter.captureState();
    const dump = await session.adapter.listParameters();
    const config = await session.adapter.configure(CONFIG);

    await session.adapter.loadPreset(PRESETS[1].presetId);
    await changeParameters(session.adapter, dump, 2);
    const baseline: StateBlob = await session.adapter.captureState();
    expect(baseline.component.sha256).not.toBe(afterLoad.component.sha256);
    session.adapter.registerBaseline(baseline);

    await changeParameters(session.adapter, dump, 4);
    await session.adapter.loadPreset(PRESETS[0].presetId);
    await playNotes(session, config, 'notes');
    const changed = await session.adapter.captureState();
    expect(changed.component.sha256).not.toBe(baseline.component.sha256);

    await session.adapter.resetToKnownState();
    const reset = await session.adapter.captureState();
    expect(reset.component.base64).toBe(baseline.component.base64);
    expect(reset.controller.base64).toBe(baseline.controller.base64);
    const wavReset = await render(session, config, 'after-reset');
    await closeSession(session);

    const fresh = await openProfundum('reset-registered-fresh');
    const freshConfig = await fresh.adapter.configure(CONFIG);
    await fresh.adapter.applyState(baseline);
    const wavFresh = await render(fresh, freshConfig, 'fresh');
    await closeSession(fresh);

    expectRendersNull(wavFresh, wavReset);
  });
});
