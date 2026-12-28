// The real demo host on the fixture plugin (specs/krate-demo-phase5/plan.md section 7.4 `host-real.test.ts` row, PD17;
// tasks.md T040). OPT-IN: collected only by vitest.host.config.ts (`npm run test:host`), never by the gate; the native
// lane (T082) runs it with KRATE_DEMO_HOST_EXE (the built krate_demo_host.exe) and KRATE_DEMO_FIXTURE_VST3 (the fixture
// bundle in the build tree, never a system VST3 folder). Every file this writes is under a per-test temp directory.
//
// SC-004 native half, SC-023 real (abort -> killed, an outside kill -> crashed), SC-025 (1) and (3), SC-026 (every
// line both ways validates), SC-039 (the manifest in the exe bytes), SC-046 native, SC-047 native, SC-049 native, and
// FR-087 over a real pipe (stdin closed by the launcher handle, no host.shutdown).
//
// The launcher wraps `spawnHost` (src/host/launcher.ts) and tees the child's three pipes, so the byte counts of SC-025
// are the bytes the real child wrote, not the adapter's logs. The env override of the refusal cases replaces one of the
// two marked directories the adapter passes with an unmarked one (DS8, FR-148).

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { PassThrough } from 'node:stream';
import { setTimeout as sleep } from 'node:timers/promises';
import { fileURLToPath } from 'node:url';

import { afterEach, describe, expect, it } from 'vitest';

import { HostAdapterError, openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, ParameterIdMap, PresetPathMap, ScheduleItem, StateBlob } from '../../src/host/index.ts';
import { spawnHost } from '../../src/host/launcher.ts';
import type { HostLauncher, HostProcessLike } from '../../src/host/launcher.ts';
import { loadProtocolValidators } from '../../src/host/schemas.ts';
import type { ProtocolValidators } from '../../src/host/schemas.ts';
import type { HostSessionOptions, HostSessionRecord, VstParamId } from '../../src/host/types.ts';
import { fixtureParameterMap, requireRealHostEnv, useRealHostTempDir } from './real-host-env.ts';

const ENV = requireRealHostEnv(['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_FIXTURE_VST3']);
const HOST_EXE = envValue('KRATE_DEMO_HOST_EXE');
const FIXTURE_VST3 = envValue('KRATE_DEMO_FIXTURE_VST3');

const REPO_ROOT = fileURLToPath(new URL('../../../../', import.meta.url));
const FIXTURE_IDS_H = path.join(REPO_ROOT, 'apps', 'krate-demo', 'fixture-plugin', 'src', 'fixture_ids.h');

/** SC-047's render: 2 s of one schedule (DS10 velocities 1..127). */
const RENDER_SECONDS = 2;
const RENDER_SCHEDULE: readonly ScheduleItem[] = [
  { kind: 'note', atMs: 0, note: 60, velocity: 100, durationMs: 1500 },
  { kind: 'chord', atMs: 500, notes: [64, 67], velocity: 90, durationMs: 1000 },
];
const NULL_BAR_DB = -80;
const PRESET_ID = 'fixture.gain80';

function envValue(name: string): string {
  const value = ENV[name];
  if (value === undefined) throw new Error(`requireRealHostEnv returned no ${name}`);
  return value;
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

let validatorsCache: ProtocolValidators | undefined;
function validators(): ProtocolValidators {
  validatorsCache ??= loadProtocolValidators();
  return validatorsCache;
}

// ---------------------------------------------------------------------------------------------------------------------
// The tee'd launcher

interface ExitInfo { readonly code: number | null; readonly signal: NodeJS.Signals | null }
type EnvOverride = (env: NodeJS.ProcessEnv) => NodeJS.ProcessEnv;

/** The real child behind a `HostProcessLike` whose three pipes are copied byte for byte into memory. */
class TappedHost implements HostProcessLike {
  readonly stdin = new PassThrough();
  readonly stdout = new PassThrough();
  readonly stderr = new PassThrough();
  readonly stdinChunks: Buffer[] = [];
  readonly stdoutChunks: Buffer[] = [];
  readonly stderrChunks: Buffer[] = [];
  /** Resolves once the child has exited and both of its output pipes have ended. */
  readonly closed: Promise<ExitInfo>;
  exit: ExitInfo | undefined;
  private readonly child: HostProcessLike;

  constructor(child: HostProcessLike) {
    this.child = child;
    const exited = new Promise<ExitInfo>((resolve) => {
      child.once('exit', (code, signal) => {
        this.exit = { code, signal };
        resolve(this.exit);
      });
    });
    const tee = (from: HostProcessLike['stdout'], to: PassThrough, chunks: Buffer[]): Promise<void> =>
      new Promise<void>((resolve) => {
        from.on('data', (chunk: Buffer) => {
          chunks.push(chunk);
          to.write(chunk);
        });
        from.on('end', () => {
          to.end();
          resolve();
        });
      });
    const outEnded = tee(child.stdout, this.stdout, this.stdoutChunks);
    const errEnded = tee(child.stderr, this.stderr, this.stderrChunks);
    this.stdin.on('data', (chunk: Buffer) => {
      this.stdinChunks.push(chunk);
    });
    this.stdin.pipe(child.stdin);
    // A write after the child died (the kill cases) is the adapter's concern, not an uncaught error of this process.
    child.stdin.on('error', () => undefined);
    this.closed = Promise.all([exited, outEnded, errEnded]).then(([info]) => info);
  }

  get pid(): number | undefined {
    return this.child.pid;
  }

  kill(): boolean {
    return this.child.kill();
  }

  once(event: 'exit', l: (code: number | null, signal: NodeJS.Signals | null) => void): this {
    this.child.once(event, l);
    return this;
  }

  stdoutBytes(): Buffer {
    return Buffer.concat(this.stdoutChunks);
  }

  stderrBytes(): Buffer {
    return Buffer.concat(this.stderrChunks);
  }

  stdinBytes(): Buffer {
    return Buffer.concat(this.stdinChunks);
  }
}

const liveTaps: TappedHost[] = [];

function tapLauncher(taps: TappedHost[], envOverride?: EnvOverride): HostLauncher {
  return (exe, args, env) => {
    const tap = new TappedHost(spawnHost(exe, args, envOverride === undefined ? env : envOverride(env)));
    taps.push(tap);
    liveTaps.push(tap);
    return tap;
  };
}

// ---------------------------------------------------------------------------------------------------------------------
// Sessions

interface SessionSetup {
  readonly options: HostSessionOptions;
  readonly taps: TappedHost[];
  readonly recordDir: string;
}

interface Session extends SessionSetup {
  readonly adapter: HostAdapter;
  readonly tap: TappedHost;
}

interface SetupOverrides {
  readonly parameterMap?: ParameterIdMap;
  readonly presetMap?: PresetPathMap;
  readonly envOverride?: EnvOverride;
}

function sessionSetup(root: string, name: string, overrides: SetupOverrides = {}): SessionSetup {
  const recordDir = path.join(root, name, 'record');
  const workDir = path.join(root, name, 'work');
  fs.mkdirSync(recordDir, { recursive: true });
  fs.mkdirSync(workDir, { recursive: true });
  const taps: TappedHost[] = [];
  return {
    options: {
      hostExe: HOST_EXE,
      modulePath: FIXTURE_VST3,
      parameterMap: overrides.parameterMap ?? fixtureParameterMap(),
      presetMap: overrides.presetMap ?? { entries: [] },
      recordDir,
      workDir,
      launcher: tapLauncher(taps, overrides.envOverride),
    },
    taps,
    recordDir,
  };
}

function onlyTap(setup: SessionSetup): TappedHost {
  expect(setup.taps).toHaveLength(1);
  const tap = setup.taps[0];
  if (tap === undefined) throw new Error('no host was launched');
  return tap;
}

async function openSession(root: string, name: string, overrides: SetupOverrides = {}): Promise<Session> {
  const setup = sessionSetup(root, name, overrides);
  const adapter = await openHostSession(setup.options);
  return { ...setup, adapter, tap: onlyTap(setup) };
}

/** The record the adapter wrote, once it exists, checked against host-session.schema.json. */
async function waitForRecord(recordDir: string): Promise<HostSessionRecord> {
  const file = path.join(recordDir, 'host-session.json');
  const deadline = Date.now() + 20_000;
  while (!fs.existsSync(file)) {
    if (Date.now() > deadline) throw new Error(`no session record at ${file} after 20 s`);
    await sleep(50);
  }
  const record = JSON.parse(fs.readFileSync(file, 'utf8')) as unknown;
  expect(validators().validateSessionRecord(record)).toEqual({ ok: true });
  return record as HostSessionRecord;
}

/** A clean end: outcome `stopped`, exit 0, the settings directory gone, SC-025 (1) and SC-026 over the whole session. */
async function shutdownClean(session: Session): Promise<HostSessionRecord> {
  const sessionDir = session.adapter.presentation.sessionDir;
  const outcome = await session.adapter.shutdown();
  expect(outcome.outcome).toBe('stopped');
  expect(outcome.record.ok).toBe(true);
  const exit = await session.tap.closed;
  expect(exit.code).toBe(0);
  expect(fs.existsSync(sessionDir)).toBe(false);
  expect(transcriptFailures(session.tap, { complete: true })).toEqual([]);
  expect(session.tap.stderrBytes().length).toBe(0);
  const written = await waitForRecord(session.recordDir);
  expect(written.outcome).toBe('stopped');
  return written;
}

// ---------------------------------------------------------------------------------------------------------------------
// The transcript (SC-025, SC-026)

function splitLines(bytes: Buffer): { readonly lines: string[]; readonly rest: string } {
  const text = bytes.toString('utf8');
  const parts = text.split('\n');
  const rest = parts.pop() ?? '';
  return { lines: parts, rest };
}

function parseLine(line: string): unknown {
  try {
    return JSON.parse(line) as unknown;
  } catch {
    return undefined;
  }
}

/**
 * Every failure of the session's two directions: each adapter-to-host line against its request schema, each
 * host-to-adapter line with `validateIncoming` (a response by the method of the request whose `id` it carries). With
 * `complete`, bytes after the last newline are non-protocol bytes (SC-025: every byte belongs to a valid line).
 */
function transcriptFailures(tap: TappedHost, options: { readonly complete: boolean }): string[] {
  const failures: string[] = [];
  const methodById = new Map<unknown, string>();

  const sent = splitLines(tap.stdinBytes());
  sent.lines.forEach((line, i) => {
    const message = parseLine(line);
    if (!isRecord(message)) {
      failures.push(`in line ${String(i + 1)}: not a JSON object`);
      return;
    }
    if (typeof message.method === 'string') methodById.set(message.id, message.method);
    const check = validators().validateRequest(message);
    if (!check.ok) failures.push(`in line ${String(i + 1)}: ${check.path} ${check.message}`);
  });

  const received = splitLines(tap.stdoutBytes());
  received.lines.forEach((line, i) => {
    const message = parseLine(line);
    if (!isRecord(message)) {
      failures.push(`out line ${String(i + 1)}: not a JSON object (${String(Buffer.byteLength(line))} bytes)`);
      return;
    }
    const check = typeof message.method === 'string'
      ? validators().validateIncoming(message)
      : validators().validateIncoming(message, methodById.get(message.id));
    if (!check.ok) failures.push(`out line ${String(i + 1)}: ${check.path} ${check.message}`);
  });
  const first = parseLine(received.lines[0] ?? '');
  if (!isRecord(first) || first.method !== 'host.ready') failures.push('out line 1: not host.ready');
  if (options.complete && received.rest !== '') {
    failures.push(`${String(Buffer.byteLength(received.rest))} stdout bytes after the last line`);
  }
  return failures;
}

function stdoutMessages(tap: TappedHost): Record<string, unknown>[] {
  return splitLines(tap.stdoutBytes()).lines.map(parseLine).filter(isRecord);
}

function readyPid(tap: TappedHost): number {
  const ready = stdoutMessages(tap).find((m) => m.method === 'host.ready');
  const params = ready?.params;
  if (!isRecord(params) || typeof params.pid !== 'number') throw new Error('no host.ready with a pid on stdout');
  return params.pid;
}

// ---------------------------------------------------------------------------------------------------------------------
// WAV files, null depth, the preset file

interface Wav {
  readonly channels: number;
  readonly sampleRate: number;
  readonly frames: number;
  readonly interleaved: Float32Array;
  /** The RIFF size matches the file and the data chunk holds whole frames inside it. */
  readonly finalised: boolean;
}

/** A WAVE_FORMAT_IEEE_FLOAT (tag 3) 32-bit file (plan section 3.11, SC-018). */
function readWav(file: string): Wav {
  const buf = fs.readFileSync(file);
  if (buf.toString('latin1', 0, 4) !== 'RIFF' || buf.toString('latin1', 8, 12) !== 'WAVE') {
    throw new Error(`${file} is not a RIFF WAVE file`);
  }
  let channels = 0;
  let sampleRate = 0;
  let blockAlign = 0;
  let dataOffset = -1;
  let dataSize = 0;
  for (let p = 12; p + 8 <= buf.length;) {
    const id = buf.toString('latin1', p, p + 4);
    const size = buf.readUInt32LE(p + 4);
    if (id === 'fmt ') {
      expect(buf.readUInt16LE(p + 8)).toBe(3);
      channels = buf.readUInt16LE(p + 10);
      sampleRate = buf.readUInt32LE(p + 12);
      blockAlign = buf.readUInt16LE(p + 20);
      expect(buf.readUInt16LE(p + 22)).toBe(32);
    } else if (id === 'data') {
      dataOffset = p + 8;
      dataSize = size;
    }
    p += 8 + size + (size % 2);
  }
  if (channels === 0 || dataOffset < 0) throw new Error(`${file} has no fmt or data chunk`);
  const available = Math.min(dataSize, buf.length - dataOffset);
  const frames = Math.floor(available / blockAlign);
  const interleaved = new Float32Array(frames * channels);
  for (let i = 0; i < interleaved.length; ++i) interleaved[i] = buf.readFloatLE(dataOffset + (i * 4));
  const finalised =
    buf.readUInt32LE(4) === buf.length - 8 && dataOffset + dataSize <= buf.length && dataSize % blockAlign === 0;
  return { channels, sampleRate, frames, interleaved, finalised };
}

/**
 * `20·log10(rms(a − b) / rms(a))` per channel over the first `frames` frames, worst channel; the TS twin of
 * host/tests/null_depth.h (floor -400 dB when identical, ceiling +400 dB when the comparison is broken).
 */
function nullDepthDb(a: Wav, b: Wav, frames: number): number {
  if (a.channels === 0 || a.channels !== b.channels || a.frames < frames || b.frames < frames || frames === 0) return 400;
  let worst = -400;
  for (let c = 0; c < a.channels; ++c) {
    let sumRef = 0;
    let sumDiff = 0;
    for (let f = 0; f < frames; ++f) {
      const x = a.interleaved[(f * a.channels) + c] ?? Number.NaN;
      const d = x - (b.interleaved[(f * b.channels) + c] ?? Number.NaN);
      sumRef += x * x;
      sumDiff += d * d;
    }
    if (!(sumRef >= 0 && sumRef <= 1e300) || !(sumDiff >= 0 && sumDiff <= 1e300)) return 400;
    let depth: number;
    if (sumDiff === 0) depth = -400;
    else if (sumRef === 0) depth = 400;
    else depth = Math.min(400, Math.max(-400, 10 * Math.log10(sumDiff / sumRef)));
    worst = Math.max(worst, depth);
  }
  return worst;
}

function peak(wav: Wav): number {
  let p = 0;
  for (const s of wav.interleaved) p = Math.max(p, Math.abs(s));
  return p;
}

/**
 * The fixture processor's class ID as `FUID::toString` writes it on Windows (COM_COMPATIBLE,
 * extern/vst3sdk/pluginterfaces/base/funknown.cpp:290-301 with from4Int :201-213): the four longs of the plain bundle's
 * `kFixtureProcessorUID` (fixture_ids.h, the `#else` branch) in upper-case hex, read at run time so it cannot drift.
 */
function fixtureClassId(): string {
  const source = fs.readFileSync(FIXTURE_IDS_H, 'utf8');
  const match = /#else[\s\S]*?kFixtureProcessorUID\(\s*0x([0-9a-f]{8}),\s*0x([0-9a-f]{8}),\s*0x([0-9a-f]{8}),\s*0x([0-9a-f]{8})\s*\)/i
    .exec(source);
  if (match === null) throw new Error(`no kFixtureProcessorUID in ${FIXTURE_IDS_H}`);
  return match.slice(1, 5).join('').toUpperCase();
}

/**
 * A `.vstpreset` of `state` in the SDK's layout (extern/vst3sdk/public.sdk/source/vst/vstpresetfile.h:30-56,
 * vstpresetfile.cpp:26-40): header `VST3`, version 1, the 32-character class ID, the chunk-list offset; the `Comp` and
 * `Cont` data; the list `List`, count, then per chunk its ID, int64 offset and int64 size. Little-endian.
 */
function writeVstPreset(file: string, classId: string, state: StateBlob): void {
  expect(classId).toHaveLength(32);
  const comp = Buffer.from(state.component.base64, 'base64');
  const cont = Buffer.from(state.controller.base64, 'base64');
  const headerSize = 4 + 4 + 32 + 8;
  const listOffset = headerSize + comp.length + cont.length;
  const header = Buffer.alloc(headerSize);
  header.write('VST3', 0, 'latin1');
  header.writeInt32LE(1, 4);
  header.write(classId, 8, 'latin1');
  header.writeBigInt64LE(BigInt(listOffset), 40);
  const list = Buffer.alloc(4 + 4 + (2 * 20));
  list.write('List', 0, 'latin1');
  list.writeInt32LE(2, 4);
  list.write('Comp', 8, 'latin1');
  list.writeBigInt64LE(BigInt(headerSize), 12);
  list.writeBigInt64LE(BigInt(comp.length), 20);
  list.write('Cont', 28, 'latin1');
  list.writeBigInt64LE(BigInt(headerSize + comp.length), 32);
  list.writeBigInt64LE(BigInt(cont.length), 40);
  fs.writeFileSync(file, Buffer.concat([header, comp, cont, list]));
}

// ---------------------------------------------------------------------------------------------------------------------
// Runs

async function waitForSamples(adapter: HostAdapter, target: number): Promise<void> {
  const deadline = Date.now() + 30_000;
  while (Number((await adapter.stats()).samples) < target) {
    if (Date.now() > deadline) throw new Error(`the run did not reach sample ${String(target)} in 30 s`);
    await sleep(100);
  }
}

async function sampleRateOf(adapter: HostAdapter): Promise<number> {
  const config = await adapter.configure({ pacing: 'realtime' });
  if (config.sampleRate === undefined) throw new Error('process.configure returned no sampleRate');
  return config.sampleRate;
}

/** One realtime run of `schedule` from sample 0, at least `RENDER_SECONDS` long; the WAV it wrote. */
async function render(adapter: HostAdapter, wavPath: string, schedule: readonly ScheduleItem[] = RENDER_SCHEDULE): Promise<Wav> {
  const sampleRate = await sampleRateOf(adapter);
  await adapter.uploadSchedule(schedule, { atSample: 0 });
  await adapter.start(wavPath, { startSample: 0 });
  await waitForSamples(adapter, sampleRate * RENDER_SECONDS);
  const summary = await adapter.stop();
  expect(summary.wavRingOverflows).toBe(0);
  const wav = readWav(wavPath);
  expect(wav.finalised).toBe(true);
  expect(wav.frames).toBeGreaterThanOrEqual(sampleRate * RENDER_SECONDS);
  return wav;
}

// ---------------------------------------------------------------------------------------------------------------------
// The host log (FR-087)

function hostLogLines(file: string): Record<string, unknown>[] {
  return fs
    .readFileSync(file, 'utf8')
    .split('\n')
    .filter((line) => line.trim() !== '')
    .map(parseLine)
    .filter(isRecord)
    .map((line) => (isRecord(line.fields) ? { ...line, ...line.fields } : line));
}

/**
 * A note-off of `note` in the delivery log: a `panic` record, or an `apply_event` record of a `noteOff` (plan section
 * 3.10 record kinds), naming the note. The record kind is read from `event` or `kind`, whichever the line carries.
 */
function noteOffLogged(lines: readonly Record<string, unknown>[], note: number): boolean {
  return lines.some((line) => {
    const kind = line.event ?? line.kind;
    const namesNote = line.note === note || line.pitch === note || line.id === note;
    return namesNote && (kind === 'panic' || (kind === 'apply_event' && Object.values(line).includes('noteOff')));
  });
}

function unloadSteps(line: Record<string, unknown> | undefined): unknown[] {
  const steps = line?.steps;
  return Array.isArray(steps) ? (steps as unknown[]) : [];
}

// ---------------------------------------------------------------------------------------------------------------------
// Real Documents listing (SC-049): path, kind and SHA-256 per file, or null when the folder does not exist.

function documentsListing(dir: string): readonly string[] | null {
  if (!fs.existsSync(dir)) return null;
  const out: string[] = [];
  const walk = (d: string): void => {
    for (const name of fs.readdirSync(d)) {
      const full = path.join(d, name);
      const st = fs.lstatSync(full);
      const rel = path.relative(dir, full);
      if (st.isSymbolicLink()) out.push(`link ${rel}`);
      else if (st.isDirectory()) {
        out.push(`dir ${rel}`);
        walk(full);
      } else out.push(`file ${rel} ${createHash('sha256').update(fs.readFileSync(full)).digest('hex')}`);
    }
  };
  walk(dir);
  return out.sort();
}

// ---------------------------------------------------------------------------------------------------------------------

describe('the real demo host on the fixture (opt-in)', () => {
  const temp = useRealHostTempDir();

  // Registered after the temp-dir hooks, so it runs before the directory is removed: no child outlives its case.
  afterEach(async () => {
    const alive = liveTaps.splice(0).filter((tap) => tap.exit === undefined);
    for (const tap of alive) tap.kill();
    await Promise.race([Promise.all(alive.map((tap) => tap.closed)), sleep(10_000)]);
    if (alive.length > 0) await sleep(500);
  });

  it('SC-039: the exe embeds a manifest naming Common Controls 6.0.0.0', () => {
    const bytes = fs.readFileSync(HOST_EXE).toString('latin1');
    const manifests = bytes.match(/<assembly\b[\s\S]*?<\/assembly>/g) ?? [];
    const named = manifests.some((manifest) =>
      (manifest.match(/<assemblyIdentity\b[^>]*>/g) ?? []).some(
        (identity) =>
          /name\s*=\s*(["'])Microsoft\.Windows\.Common-Controls\1/.test(identity) &&
          /version\s*=\s*(["'])6\.0\.0\.0\1/.test(identity), // the linker writes single quotes
      ),
    );
    expect(named).toBe(true);
  });

  it('SC-004, SC-046 immediate, SC-025 (1), SC-026: every automatable parameter set and read back, clean pipes', async () => {
    const session = await openSession(temp.path, 'sc004');
    const dump = await session.adapter.listParameters();
    for (const { semanticId, vstId } of fixtureParameterMap().entries) {
      const entry = dump.find((e) => e.id === vstId);
      expect(entry, `dump entry for ${semanticId}`).toBeDefined();
      if (entry === undefined || !entry.canAutomate || entry.isReadOnly) continue;
      for (const requested of [0.25, 0.75]) {
        const target = entry.stepCount > 0 ? Math.round(requested * entry.stepCount) / entry.stepCount : requested;
        await session.adapter.setParameter(semanticId, target);
        const readBack = await session.adapter.getParameter(semanticId);
        if (entry.stepCount > 0) expect(readBack).toBe(target);
        else expect(Math.abs(readBack - target)).toBeLessThanOrEqual(1e-6);
      }
    }
    await shutdownClean(session);
  });

  it('FR-071 (spec B-13): launched hidden by spawnHost, the editor stays visible through window.focus', async () => {
    // spawnHost passes windowsHide, so the host's STARTUPINFO says SW_HIDE, which Windows applies to the process's first
    // ShowWindow call whatever it asks for; window.focus's ShowWindow must not be that call.
    const session = await openSession(temp.path, 'b13');
    await session.adapter.presentation.openEditor('krate-demo-b13');
    const focused = await session.adapter.presentation.focus();
    expect(focused.visible).toBe(true);
    expect((await session.adapter.presentation.info()).visible).toBe(true);
    await session.adapter.presentation.closeEditor();
    await shutdownClean(session);
  });

  it('SC-004: a map naming a ParamID absent from the dump fails ParameterMapMismatch naming it', async () => {
    const absent = 4242 as VstParamId;
    const setup = sessionSetup(temp.path, 'sc004-mismatch', {
      parameterMap: { entries: [...fixtureParameterMap().entries, { semanticId: 'absent', vstId: absent }] },
    });
    const error: unknown = await openHostSession(setup.options).then(
      () => undefined,
      (e: unknown) => e,
    );
    expect(error).toBeInstanceOf(HostAdapterError);
    if (!(error instanceof HostAdapterError)) return;
    expect(error.name_).toBe('ParameterMapMismatch');
    expect(`${error.message} ${JSON.stringify(error.data)}`).toContain(String(absent));
  });

  it('SC-046 ramp: after the awaited ramp getParameter is exactly the target', async () => {
    const session = await openSession(temp.path, 'sc046');
    await sampleRateOf(session.adapter);
    await session.adapter.start(path.join(temp.path, 'sc046.wav'), { startSample: 0 });
    await session.adapter.setParameter('gain', 0.6, { rampDurationMs: 500 });
    expect(await session.adapter.getParameter('gain')).toBe(0.6);
    await session.adapter.stop();
    await shutdownClean(session);
  });

  it('SC-047: resetToKnownState restores the default and a registered baseline; renders null at <= -80 dB', async () => {
    const presetPath = path.join(temp.path, 'fixture-gain80.vstpreset');
    const presetMap: PresetPathMap = { entries: [{ presetId: PRESET_ID, path: presetPath }] };
    const wav = (name: string): string => path.join(temp.path, `${name}.wav`);

    const a = await openSession(temp.path, 'sc047-a', { presetMap });
    const sampleRate = await sampleRateOf(a.adapter);
    const frames = sampleRate * RENDER_SECONDS;
    const afterLoad = await a.adapter.captureState();

    // Default baseline: parameters, a preset and notes, then reset.
    await a.adapter.setParameter('gain', 0.8);
    writeVstPreset(presetPath, fixtureClassId(), await a.adapter.captureState());
    await a.adapter.setParameter('gain', 0.3);
    await a.adapter.setParameter('bypass', 1);
    await a.adapter.loadPreset(PRESET_ID);
    expect(Math.abs((await a.adapter.getParameter('gain')) - 0.8)).toBeLessThanOrEqual(1e-6);
    await render(a.adapter, wav('a-notes'));
    await a.adapter.resetToKnownState();
    expect((await a.adapter.captureState()).component.base64).toBe(afterLoad.component.base64);
    const defaultRender = await render(a.adapter, wav('a-default'));

    // Registered baseline S, captured after changes.
    await a.adapter.setParameter('gain', 0.4);
    const registered = await a.adapter.captureState();
    a.adapter.registerBaseline(registered);
    await a.adapter.setParameter('gain', 0.9);
    await a.adapter.loadPreset(PRESET_ID);
    await render(a.adapter, wav('a-notes-2'));
    await a.adapter.resetToKnownState();
    const restored = await a.adapter.captureState();
    expect(restored.component.base64).toBe(registered.component.base64);
    expect(restored.component.sha256).toBe(registered.component.sha256);
    const registeredRender = await render(a.adapter, wav('a-registered'));
    await shutdownClean(a);

    // A fresh session renders the same schedule at the default, then with S applied.
    const b = await openSession(temp.path, 'sc047-b');
    const freshDefault = await render(b.adapter, wav('b-default'));
    await b.adapter.applyState(registered);
    const freshRegistered = await render(b.adapter, wav('b-registered'));
    await shutdownClean(b);

    expect(peak(freshDefault)).toBeGreaterThan(1e-3);
    expect(peak(freshRegistered)).toBeGreaterThan(1e-3);
    expect(nullDepthDb(freshDefault, defaultRender, frames)).toBeLessThanOrEqual(NULL_BAR_DB);
    expect(nullDepthDb(freshRegistered, registeredRender, frames)).toBeLessThanOrEqual(NULL_BAR_DB);
  });

  it('SC-049: a session leaves its Documents\\Krate Audio empty and the real one unchanged', async () => {
    const realProfile = process.env.USERPROFILE ?? os.homedir();
    const realDocuments = path.join(realProfile, 'Documents', 'Krate Audio');
    const before = documentsListing(realDocuments);

    const session = await openSession(temp.path, 'sc049');
    await session.adapter.setParameter('gain', 0.5);
    await render(session.adapter, path.join(temp.path, 'sc049.wav'));
    const sessionDocuments = path.join(session.adapter.presentation.sessionDir, 'Documents', 'Krate Audio');
    // The session's Documents is never the real one (os.tmpdir() sits inside USERPROFILE on Windows, so the session
    // directory may too; spec B-6).
    expect(path.relative(realDocuments, sessionDocuments).startsWith('..')).toBe(true);
    const inside = documentsListing(sessionDocuments);
    expect(inside === null || inside.length === 0).toBe(true);
    await shutdownClean(session);

    expect(documentsListing(realDocuments)).toEqual(before);
  });

  for (const unmarked of ['APPDATA', 'USERPROFILE'] as const) {
    it(`SC-025 (3), SC-049: ${unmarked} unmarked alone -> no stdout, one stderr line, non-zero exit, refused`, async () => {
      const unmarkedDir = path.join(temp.path, 'unmarked');
      fs.mkdirSync(unmarkedDir, { recursive: true });
      const setup = sessionSetup(temp.path, `refused-${unmarked}`, {
        envOverride: (env) => ({ ...env, [unmarked]: unmarkedDir }),
      });
      const error: unknown = await openHostSession(setup.options).then(
        () => undefined,
        (e: unknown) => e,
      );
      expect(error).toBeInstanceOf(Error);
      const tap = onlyTap(setup);
      const exit = await tap.closed;
      expect(exit.code).not.toBe(0);
      expect(exit.code).not.toBeNull();
      expect(tap.stdoutBytes().length).toBe(0);
      const stderr = tap.stderrBytes().toString('utf8');
      expect(stderr.endsWith('\n')).toBe(true);
      expect(stderr.split('\n').filter((line) => line.trim() !== '')).toHaveLength(1);
      expect(stderr.match(/\n/g)).toHaveLength(1);
      const record = await waitForRecord(setup.recordDir);
      expect(record.outcome).toBe('refused');
      expect(record.ok).toBe(false);
    });
  }

  it('SC-023: abort("test") mid-run records killed with the logs and wavMayBeTruncated', async () => {
    const session = await openSession(temp.path, 'sc023-abort');
    await sampleRateOf(session.adapter);
    await session.adapter.uploadSchedule(RENDER_SCHEDULE, { atSample: 0 });
    await session.adapter.start(path.join(temp.path, 'sc023-abort.wav'), { startSample: 0 });
    await sleep(300);
    const outcome = await session.adapter.abort('test');
    expect(outcome.outcome).toBe('killed');
    expect(outcome.record.endReason).toBe('abort: test');
    expect(outcome.record.wavMayBeTruncated).toBe(true);
    expect(fs.existsSync(outcome.record.hostLog)).toBe(true);
    expect(fs.existsSync(outcome.record.protocolLog)).toBe(true);
    await session.tap.closed;
    expect(transcriptFailures(session.tap, { complete: false })).toEqual([]);
    const written = await waitForRecord(session.recordDir);
    expect(written.outcome).toBe('killed');
    // The orchestrator is alive and the ended session refuses further calls.
    const after: unknown = await session.adapter.stats().then(() => undefined, (e: unknown) => e);
    expect(after).toBeInstanceOf(HostAdapterError);
    if (after instanceof HostAdapterError) expect(after.name_).toBe('host_aborted');
  });

  it('SC-023: the host killed from outside (process.kill of the host.ready PID) records crashed', async () => {
    const session = await openSession(temp.path, 'sc023-crash');
    const pid = readyPid(session.tap);
    expect(pid).toBe(session.tap.pid);
    await sampleRateOf(session.adapter);
    await session.adapter.uploadSchedule(RENDER_SCHEDULE, { atSample: 0 });
    await session.adapter.start(path.join(temp.path, 'sc023-crash.wav'), { startSample: 0 });
    await sleep(300);
    process.kill(pid);
    await session.tap.closed;
    const record = await waitForRecord(session.recordDir);
    expect(record.outcome).toBe('crashed');
    expect(record.wavMayBeTruncated).toBe(true);
    expect(fs.existsSync(record.hostLog)).toBe(true);
    expect(fs.existsSync(record.protocolLog)).toBe(true);
    expect(transcriptFailures(session.tap, { complete: false })).toEqual([]);
    const after: unknown = await session.adapter.stats().then(() => undefined, (e: unknown) => e);
    expect(after).toBeInstanceOf(HostAdapterError);
    if (after instanceof HostAdapterError) expect(after.name_).toBe('host_crashed');
  });

  it('FR-087 over a real pipe: state round trip, a 4000-entry upload, three held notes, stdin closed', async () => {
    const session = await openSession(temp.path, 'fr087');
    const sampleRate = await sampleRateOf(session.adapter);

    // state.capture / state.apply round trip.
    await session.adapter.setParameter('gain', 0.7);
    const captured = await session.adapter.captureState();
    await session.adapter.setParameter('gain', 0.2);
    await session.adapter.applyState(captured);
    expect((await session.adapter.captureState()).component.base64).toBe(captured.component.base64);

    // 4000 immediate sets of gain, 20 ms apart (one per block window): one schedule.upload line of more than 64 KiB.
    const sets: ScheduleItem[] = Array.from({ length: 4000 }, (_, i) => ({
      kind: 'immediate' as const,
      parameter: 'gain',
      value: i % 2 === 0 ? 0.25 : 0.75,
      atMs: i * 20,
    }));
    const upload = await session.adapter.uploadSchedule(sets, { atSample: 0 });
    expect(upload.accepted).toBe(4000);
    const uploadLine = splitLines(session.tap.stdinBytes()).lines.find((line) => line.includes('"schedule.upload"'));
    expect(uploadLine).toBeDefined();
    expect(Buffer.byteLength(uploadLine ?? '')).toBeGreaterThan(64 * 1024);

    // A run with three notes held (released only by the shutdown chain).
    const held = [60, 64, 67];
    await session.adapter.uploadSchedule(
      [{ kind: 'chord', atMs: 0, notes: held, velocity: 100, durationMs: 600_000 }],
      { atSample: 0 },
    );
    const wavPath = path.join(temp.path, 'fr087.wav');
    await session.adapter.start(wavPath, { startSample: 0 });
    await waitForSamples(session.adapter, sampleRate / 2);

    // The launcher handle closes the child's stdin; no host.shutdown is sent.
    session.tap.stdin.end();
    const exit = await session.tap.closed;
    expect(exit.code).toBe(0);
    const sentMethods = splitLines(session.tap.stdinBytes()).lines.map(parseLine).filter(isRecord).map((m) => m.method);
    expect(sentMethods).not.toContain('host.shutdown');

    const messages = stdoutMessages(session.tap);
    const last = messages.at(-1);
    expect(last?.method).toBe('host.exiting');
    expect(last?.params).toEqual({ reason: 'stdin_closed' });
    expect(transcriptFailures(session.tap, { complete: true })).toEqual([]);
    expect(session.tap.stderrBytes().length).toBe(0);

    const record = await waitForRecord(session.recordDir);
    expect(record.outcome).toBe('stopped');
    expect(record.exit.code).toBe(0);
    expect(record.runs).toHaveLength(1);
    const run = record.runs[0];
    expect(run?.wavPath).toBe(wavPath);
    const wav = readWav(wavPath);
    expect(wav.finalised).toBe(true);
    expect(wav.frames).toBeGreaterThan(0);
    expect(run?.frames).toBe(wav.frames);

    // The host log: the three note-offs, and every unload step on thread ui (the file and the host.log notification).
    const log = hostLogLines(record.hostLog);
    for (const note of held) expect(noteOffLogged(log, note), `note-off of ${String(note)}`).toBe(true);
    const unloadLine = log.find((line) => line.event === 'unload');
    expect(unloadLine?.thread).toBe('ui');
    const fileSteps = unloadSteps(unloadLine);
    expect(fileSteps.length).toBeGreaterThan(0);
    for (const step of fileSteps) expect(isRecord(step) ? step.thread : undefined).toBe('ui');
    const unloadNote = messages.find((m) => m.method === 'host.log' && isRecord(m.params) && m.params.event === 'unload');
    const noteParams = isRecord(unloadNote?.params) ? unloadNote.params : undefined;
    const noteSteps = unloadSteps(isRecord(noteParams?.fields) ? noteParams.fields : undefined);
    expect(noteSteps.length).toBeGreaterThan(0);
    for (const step of noteSteps) expect(isRecord(step) ? step.thread : undefined).toBe('ui');
  });
});
