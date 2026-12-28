// The six later MIDI actions end to end on the real demo host and the fixture plugin (specs/krate-demo-phase25/spec.md
// SC-015, FR-014, FR-015, FR-047, FR-049, FR-056; plan.md section 7.1 row 015; tasks.md T075).
//
// OPT-IN: collected only by vitest.host.config.ts (`npm run test:host -- tests/host-real/host-midi.test.ts`), never by the
// gate. Run by T080 (plan section 8.4) and the CI step "host midi", with KRATE_DEMO_HOST_EXE (the built
// krate_demo_host.exe) and KRATE_DEMO_FIXTURE_VST3 (the fixture bundle in the build tree, never a system VST3 folder).
//
// Each case validates and compiles a demo file built here, then does what the engine does for one attempt
// (src/engine/segment.ts `#prepare`): the verified reset, the start-value pass, the pieces, and their upload through the
// real adapter. No editor, no capture, no window. Every file is below the per-test directory of `useRealHostTempDir`.

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { setTimeout as sleep } from 'node:timers/promises';
import { fileURLToPath } from 'node:url';

import { afterEach, describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledSegment } from '../../src/engine/compile.ts';
import { cutPieces } from '../../src/engine/pieces.ts';
import type { Piece } from '../../src/engine/pieces.ts';
import { resolveStartValues } from '../../src/engine/start-values.ts';
import { openHostSession } from '../../src/host/index.ts';
import type { HostAdapter, StateBlob } from '../../src/host/index.ts';
import { spawnHost } from '../../src/host/launcher.ts';
import type { HostProcessLike } from '../../src/host/launcher.ts';
import type { WireControllerEntry } from '../../src/host/protocol.ts';
import type { HostEvent } from '../../src/host/types.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { adapterMaps } from '../../src/metadata/views.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { RunConfiguration } from '../../src/validator/host-profile.ts';
import { demoBytes } from '../helpers/demo-files.ts';
import { requireRealHostEnv, useRealHostTempDir } from './real-host-env.ts';

const ENV = requireRealHostEnv(['KRATE_DEMO_HOST_EXE', 'KRATE_DEMO_FIXTURE_VST3']);
const HOST_EXE = envValue('KRATE_DEMO_HOST_EXE');
const FIXTURE_VST3 = envValue('KRATE_DEMO_FIXTURE_VST3');

/** The committed snapshot of the fixture plugin; metadata-fixture.test.ts proves that its `midi` member is current. */
const SNAPSHOT_FILE = fileURLToPath(new URL('../fixtures/demo-files/fixture-reference/plugin-metadata.json', import.meta.url));

const RUN: RunConfiguration = { sampleRate: 48000, blockSize: 256, channels: 'stereo' };
/** Where a segment's content starts in its run: one second in, a whole second as in a take. */
const CONTENT_START = RUN.sampleRate;

/** The fixture's ParamIDs (fixture-plugin/src/fixture_ids.h); no snapshot holds the hidden ones. */
const PARAM = { gain: 0, pitchBend: 2, modWheel: 3, sustain: 4, channelPressure: 5, program: 6 } as const;
/** The controllers' parameters with their exact defaults (fixture_controller.cpp, `initialize`). */
const CONTROLLER_DEFAULTS: ReadonlyMap<number, number> = new Map([
  [PARAM.pitchBend, 0.5], [PARAM.modWheel, 0], [PARAM.sustain, 0], [PARAM.channelPressure, 0],
]);
/** fixture_ids.h `kProgramGains`: the Gain each program sets. */
const PROGRAM_GAINS = [1, 0.875, 0.75, 0.625, 0.5, 0.375, 0.25, 0.125] as const;
const LAST_PROGRAM = PROGRAM_GAINS.length - 1;
const DEFAULT_GAIN = 1;

/** SC-015: the tolerance of a Gain value (the component state holds it as a 32-bit float). */
const GAIN_TOLERANCE = 1e-6;
/** SC-001: the tolerance of a normalized controller value between its exact points. */
const VALUE_TOLERANCE = 1e-9;

function envValue(name: string): string {
  const value = ENV[name];
  if (value === undefined) throw new Error(`requireRealHostEnv returned no ${name}`);
  return value;
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

/** Milliseconds of the content as a sample of the run. */
const contentSample = (ms: number): number => CONTENT_START + Math.round((ms * RUN.sampleRate) / 1000);

// ---- The demo files -------------------------------------------------------------------------------------------------

type Action = Readonly<Record<string, unknown>>;

const wait = (durationMs: number): Action => ({ type: 'wait', durationMs });
const setGain = (value: number, rampDurationMs?: number): Action =>
  ({ type: 'set_parameter', parameterId: 'output.gain', value, ...(rampDurationMs === undefined ? {} : { rampDurationMs }) });
const midi = (action: string, members: Action): Action => ({ type: 'midi', action, ...members });
const note = (durationMs: number): Action => midi('play_note', { note: 60, velocity: 100, durationMs });

/** A demo file for the fixture: one segment and one narration entry per item, each as long as its waits. */
function demoFile(segments: readonly { readonly id: string; readonly actions: readonly Action[] }[]): unknown {
  let startTimeMs = 0;
  const timed = segments.map(({ id, actions }) => {
    const segment = {
      id, title: id, purpose: 'Move the controllers of the fixture.', documentationReferences: [{ catalog: 'output.gain' }],
      startTimeMs, actions, narrationSegmentId: `${id}_voice`,
    };
    startTimeMs += actions.reduce((sum, a) => sum + (a.type === 'wait' ? Number(a.durationMs) : 0), 0);
    return segment;
  });
  return {
    schemaVersion: 1, pluginId: 'fixture', pluginVersion: '0.1.0', title: 'Controllers and programs',
    targetDurationMs: startTimeMs, segments: timed,
    narration: segments.map(({ id }) => ({
      id: `${id}_voice`, demoSegmentId: id, text: 'The fixture follows.', estimatedDurationMs: 1000,
      references: [{ catalog: 'output.gain' }],
    })),
  };
}

/** Case 1: every action of the phase, a Gain ramp 300 ms after a program and a Gain set 300 ms after another one. */
const ALL_SIX_FILE = demoFile([
  {
    id: 'all_six',
    actions: [
      note(2600),
      setGain(0.9),
      wait(300),
      midi('program_change', { program: 2 }), // 300 ms
      wait(300),
      setGain(0.2, 500), // 600 ms: starts at what program 2 left
      wait(800),
      midi('program_change', { program: 5 }), // 1400 ms
      wait(300),
      setGain(0.6), // 1700 ms
      wait(300),
      midi('mod_wheel', { value: 100 }), // 2000 ms
      midi('pitch_bend', { value: 16383, rampDurationMs: 400 }),
      wait(500),
      midi('aftertouch', { value: 90, channel: 14 }), // 2500 ms
      midi('sustain_pedal', { down: true }),
      wait(500),
      midi('control_change', { controller: 1, value: 40, rampDurationMs: 200 }), // 3000 ms: the wheel again
      midi('pitch_bend', { value: 8192, rampDurationMs: 200 }),
      wait(500),
      midi('mod_wheel', { value: 0 }), // 3500 ms: everything returns
      midi('aftertouch', { value: 0, channel: 14 }),
      midi('sustain_pedal', { down: false }),
      wait(2500),
    ],
  },
  { id: 'gain_order', actions: [note(500), setGain(0.9), wait(300), midi('program_change', { program: 5 }), wait(300), setGain(0.6), wait(2500)] },
]);

/** What `all_six` sends beside the inner points of its ramps, by hand: kind, controller, channel, number, content time. */
const ALL_SIX_ARRIVALS: readonly (readonly [WireControllerEntry['kind'], number | undefined, number, number, number])[] = [
  ['programChange', undefined, 0, 2, 300],
  ['programChange', undefined, 0, 5, 1400],
  ['controlChange', 1, 0, 100, 2000],
  ['pitchBend', undefined, 0, 8192, 2000],
  ['pitchBend', undefined, 0, 16383, 2400],
  ['channelPressure', undefined, 14, 90, 2500],
  ['controlChange', 64, 0, 127, 2500],
  ['controlChange', 1, 0, 100, 3000],
  ['controlChange', 1, 0, 40, 3200],
  ['pitchBend', undefined, 0, 16383, 3000],
  ['pitchBend', undefined, 0, 8192, 3200],
  ['controlChange', 1, 0, 0, 3500],
  ['channelPressure', undefined, 14, 0, 3500],
  ['controlChange', 64, 0, 0, 3500],
];

/** Case 2: a bend ramp from 1000 to 9000 ms, with a held note and the three other controllers away from their defaults. */
const BEND_START_MS = 1000;
const BEND_MS = 8000;
const LONG_BEND_FILE = demoFile([{
  id: 'long_bend',
  actions: [
    note(9500),
    midi('mod_wheel', { value: 100 }),
    midi('aftertouch', { value: 90 }),
    midi('sustain_pedal', { down: true }),
    wait(BEND_START_MS),
    midi('pitch_bend', { value: 16383, rampDurationMs: BEND_MS }),
    wait(9000),
    midi('mod_wheel', { value: 0 }),
    midi('aftertouch', { value: 0 }),
    midi('sustain_pedal', { down: false }),
    midi('pitch_bend', { value: 8192 }),
    wait(2500),
  ],
}]);

/** Case 3: a segment that ends on program 5, then one that changes nothing. */
const PROGRAM_FILE = demoFile([
  { id: 'program_five', actions: [wait(300), midi('program_change', { program: 5 }), wait(300), note(200), wait(2400)] },
  { id: 'defaults', actions: [note(200), wait(2500)] },
]);

// ---- Compiling ------------------------------------------------------------------------------------------------------

const temp = useRealHostTempDir();

/** Validates `doc` (no finding at all) and compiles it; the segments by their IDs. */
async function compiled(doc: unknown): Promise<(id: string) => CompiledSegment> {
  const snapshot = readSnapshot(SNAPSHOT_FILE);
  const bytes = demoBytes(doc);
  const { report, validated } = validateDemo(bytes, {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(SNAPSHOT_FILE)),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    runConfiguration: RUN,
  });
  expect(report.findings).toEqual([]);
  if (validated === undefined) throw new Error('the validator issued nothing');
  const demoFilePath = path.join(temp.path, 'demo.json');
  fs.writeFileSync(demoFilePath, bytes);
  const { segments } = await compile(validated, { demoFilePath, sampleRate: RUN.sampleRate, blockSize: RUN.blockSize });
  return (id) => {
    const segment = segments.find((s) => s.id === id);
    if (segment === undefined) throw new Error(`the compiled file has no segment ${id}`);
    return segment;
  };
}

// ---- Sessions -------------------------------------------------------------------------------------------------------

interface Session {
  readonly adapter: HostAdapter;
  readonly events: readonly HostEvent[];
  /** The engine's state hash of the plugin as it was loaded. */
  readonly baseline: string;
}

const children: HostProcessLike[] = [];
const openAdapters = new Set<HostAdapter>();

/** Signal 0 only asks whether the process exists (Node `process.kill`). */
function isRunning(pid: number): boolean {
  try {
    process.kill(pid, 0);
    return true;
  } catch {
    return false;
  }
}

// Registered after useRealHostTempDir, so it runs before the directory is removed (vitest runs "after" hooks in reverse).
afterEach(async () => {
  for (const adapter of openAdapters) {
    // A case that failed mid-session is the reported failure; here its host only has to end.
    await adapter.shutdown().catch(() => undefined);
  }
  openAdapters.clear();
  const started = children.splice(0);
  const left = started.filter(({ pid }) => pid !== undefined && isRunning(pid));
  for (const child of left) child.kill();
  expect(started.length, 'the case started a host').toBeGreaterThan(0);
  expect(left.map(({ pid }) => pid), 'host processes left').toEqual([]);
}, 60_000);

/** The engine's state hash (src/engine/segment.ts `stateSha256`). */
function stateHash({ component, controller }: StateBlob): string {
  return createHash('sha256').update(`${component.sha256}\n${controller.sha256}`).digest('hex');
}

/** The Gain in the component state: its first member, a little-endian float (fixture_processor.cpp `getState`). */
function gainOf(state: StateBlob): number {
  return Buffer.from(state.component.base64, 'base64').readFloatLE(0);
}

async function openSession(): Promise<Session> {
  const [recordDir, workDir] = [path.join(temp.path, 'record'), path.join(temp.path, 'work')];
  fs.mkdirSync(recordDir);
  fs.mkdirSync(workDir);
  const events: HostEvent[] = [];
  const adapter = await openHostSession({
    hostExe: HOST_EXE,
    modulePath: FIXTURE_VST3,
    ...adapterMaps(readSnapshot(SNAPSHOT_FILE)),
    recordDir,
    workDir,
    launcher: (exe, args, env) => {
      const child = spawnHost(exe, args, env);
      children.push(child);
      return child;
    },
    onEvent: (event) => events.push(event),
  });
  openAdapters.add(adapter);
  await adapter.configure({ ...RUN, pacing: 'realtime' });
  return { adapter, events, baseline: stateHash(await adapter.captureState()) };
}

/** The reset of an attempt, verified against the baseline. The files here have no `entry`, so nothing is applied after it. */
async function verifiedReset({ adapter, baseline }: Session): Promise<void> {
  await adapter.resetToKnownState();
  expect(stateHash(await adapter.captureState())).toBe(baseline);
}

/** Reset, start-value pass, pieces: what the engine does before a take. */
async function prepare(session: Session, segment: CompiledSegment): Promise<readonly Piece[]> {
  expect(segment.entry).toEqual({ parameters: [] });
  await verifiedReset(session);
  const { starts } = await resolveStartValues(session.adapter, segment, () => verifiedReset(session));
  return cutPieces(segment, starts, RUN.sampleRate);
}

/** Uploads the pieces and starts a run, its content at `CONTENT_START`. */
async function play({ adapter }: Session, segment: CompiledSegment, pieces: readonly Piece[]): Promise<void> {
  for (const piece of pieces) await adapter.uploadSchedule(piece.items, { atSample: CONTENT_START + piece.baseSamples });
  await adapter.start(path.join(temp.path, `${segment.id}.wav`), { startSample: 0 });
}

async function waitForSample(adapter: HostAdapter, sample: number): Promise<void> {
  const deadline = Date.now() + 60_000;
  while (Number((await adapter.stats()).samples) < sample) {
    if (Date.now() > deadline) throw new Error(`the run did not reach sample ${String(sample)} in 60 s`);
    await sleep(50);
  }
}

/** The edit controller's current values, the hidden parameters included. */
async function currentValues(adapter: HostAdapter): Promise<(id: number) => number> {
  const dump = await adapter.listParameters();
  return (id) => {
    const entry = dump.find((e) => e.id === id);
    if (entry === undefined) throw new Error(`the plugin lists no ParamID ${String(id)}`);
    return entry.value;
  };
}

type LogLine = Readonly<Record<string, unknown>>;

/** Ends the session cleanly and reads its host log: `event` and the fields of each line. */
async function endAndReadLog({ adapter }: Session): Promise<(event: string) => readonly LogLine[]> {
  const { outcome, record } = await adapter.shutdown();
  openAdapters.delete(adapter);
  expect(outcome).toBe('stopped');
  expect(record.ok).toBe(true);
  expect(record.exit.code).toBe(0);
  const lines = fs.readFileSync(record.hostLog, 'utf8').split('\n').filter((line) => line !== '')
    .map((line) => JSON.parse(line) as unknown).filter(isRecord);
  return (event) => lines.flatMap((line) => (line.event === event && isRecord(line.fields) ? [line.fields] : []));
}

/** The number a controller entry carries: its value, or its program. */
const numberOf = (e: WireControllerEntry): number => (e.kind === 'programChange' ? e.program : e.value);

/** The ParamID the fixture gives a controller entry. */
function targetOf(e: WireControllerEntry): number {
  switch (e.kind) {
    case 'pitchBend':
      return PARAM.pitchBend;
    case 'channelPressure':
      return PARAM.channelPressure;
    case 'programChange':
      return PARAM.program;
    case 'controlChange':
      return e.controller === 1 ? PARAM.modWheel : PARAM.sustain;
  }
}

/**
 * The SDK's `midi7BitToNormalized` and `midi14BitToNormalized` (extern/vst3sdk/public.sdk/source/vst/utility/midiconvert.h),
 * which spec DS5 and SC-001 name. The number is scaled to 32 bits with its centre (64 or 8192) at 0.5 exactly, so it is not
 * `number / largest`: 100 of 127 is 0.785714, not 0.787402.
 */
function sdkNormalized(kind: WireControllerEntry['kind'], number: number): number {
  let bits: number;
  if (kind === 'pitchBend') {
    const low = number & 0x1fff;
    bits = (number << 18) | (number > 8192 ? (low << 5) | (low >> 8) : 0);
  } else {
    const low = (number & 0x3f) | ((number & 0x3f) << 6);
    bits = (number << 25) | (number > 64 ? (low << 13) | (low << 1) | (low >> 11) : 0);
  }
  const scaled = bits >>> 0; // unsigned, as the SDK's uint32_t
  return scaled <= 0x80000000 ? scaled / 0x80000000 / 2 : scaled / 0xffffffff;
}

/** The normalized value of a controller entry: exact at 0, at the largest number and at the default (spec DS5). */
function expectNormalized(line: LogLine, e: WireControllerEntry): void {
  const number = numberOf(e);
  const largest = e.kind === 'pitchBend' ? 16383 : e.kind === 'programChange' ? LAST_PROGRAM : 127;
  const what = `${e.kind} ${String(number)}`;
  if (number === 0) expect(line.value, what).toBe(0);
  else if (number === largest) expect(line.value, what).toBe(1);
  else if (e.kind === 'pitchBend' && number === 8192) expect(line.value, what).toBe(0.5);
  else {
    const expected = e.kind === 'programChange' ? number / largest : sdkNormalized(e.kind, number);
    expect(Math.abs(Number(line.value) - expected), what).toBeLessThanOrEqual(VALUE_TOLERANCE);
  }
}

// ---- Cases ----------------------------------------------------------------------------------------------------------

describe('the later MIDI actions on the real host and the fixture (opt-in)', () => {
  it('SC-015 all six actions arrive at their samples', async () => {
    const segmentOf = await compiled(ALL_SIX_FILE);
    const allSix = segmentOf('all_six');
    const gainOrder = segmentOf('gain_order');
    const session = await openSession();
    const { adapter, events } = session;

    // The start-value pass over [set Gain, program, set Gain]: the state it left before each reset it asked for.
    expect(gainOrder.spans).toEqual([0, 1]);
    const leftGain: number[] = [];
    const order = await resolveStartValues(adapter, gainOrder, async () => {
      leftGain.push(gainOf(await adapter.captureState()));
      await verifiedReset(session);
    });
    // The program came after the first set, and the second set after the program.
    expect(Math.abs((order.before.get(1)?.value ?? Number.NaN) - PROGRAM_GAINS[5])).toBeLessThanOrEqual(GAIN_TOLERANCE);
    expect(leftGain).toHaveLength(2);
    expect(Math.abs((leftGain.at(-1) ?? Number.NaN) - 0.6)).toBeLessThanOrEqual(GAIN_TOLERANCE);

    await play(session, allSix, await prepare(session, allSix));
    await waitForSample(adapter, CONTENT_START + allSix.durationSamples);
    // The Gain set 300 ms after program 5 holds in the edit controller and in the processor's state.
    expect(Math.abs((await adapter.getParameter('output.gain')) - 0.6)).toBeLessThanOrEqual(GAIN_TOLERANCE);
    const summary = await adapter.stop();
    expect(summary.returnedControllers).toEqual([]); // the file returned them all
    expect(Math.abs(gainOf(await adapter.captureState()) - 0.6)).toBeLessThanOrEqual(GAIN_TOLERANCE);
    const linesOf = await endAndReadLog(session);

    // Every controller and program entry once, in order, at its sample.
    const { controllers, params, notes } = allSix.dry;
    const controllerLines = linesOf('apply_controller');
    const arrived = controllerLines.map((l) => ({
      kind: l.kind, controller: l.controller, channel: l.channel, number: l.number, id: l.id, scheduled: l.scheduled,
    }));
    expect(arrived).toEqual(controllers.map((e) => ({
      kind: e.kind, controller: e.kind === 'controlChange' ? e.controller : undefined, channel: e.channel, number: numberOf(e),
      id: targetOf(e), scheduled: CONTENT_START + Number(e.sample),
    })));
    controllers.forEach((e, i) => {
      expectNormalized(controllerLines[i] ?? {}, e);
    });
    for (const [kind, controller, channel, number, atMs] of ALL_SIX_ARRIVALS) {
      expect(arrived).toContainEqual(expect.objectContaining({ kind, controller, channel, number, scheduled: contentSample(atMs) }));
    }

    // The parameter points and the notes too: `a` is the scheduled sample, `b` the applied one.
    const paramLines = linesOf('apply_param');
    expect(paramLines.map((l) => [l.id, l.a])).toEqual(params.map((e) => [e.id, CONTENT_START + Number(e.sample)]));
    const noteLines = linesOf('apply_event');
    expect(noteLines.map((l) => l.a)).toEqual(notes.map((e) => CONTENT_START + Number(e.sample)));
    const differences = [
      ...controllerLines.map((l) => Number(l.applied) - Number(l.scheduled)),
      ...[...paramLines, ...noteLines].map((l) => Number(l.b) - Number(l.a)),
    ];
    expect(differences.filter((d) => d !== 0)).toEqual([]);
    const finals = events.flatMap((e) => (e.method === 'schedule.applied' && e.params.final ? [e.params] : []));
    expect(finals.reduce((sum, f) => sum + f.applied, 0)).toBe(controllers.length + params.length + notes.length);
    expect(finals.map((f) => [f.dropped, f.mismatches])).toEqual(finals.map(() => [0, 0]));

    // The Gain ramp 300 ms after program 2 starts at the Gain of that program.
    const rampStart = paramLines.find((l) => l.a === contentSample(600));
    expect(rampStart?.id).toBe(PARAM.gain);
    expect(Math.abs(Number(rampStart?.v) - PROGRAM_GAINS[2])).toBeLessThanOrEqual(GAIN_TOLERANCE);
  });

  it('SC-015 a panic in the middle of a bend returns every controller', async () => {
    const segment = (await compiled(LONG_BEND_FILE))('long_bend');
    const session = await openSession();
    const { adapter } = session;

    await play(session, segment, await prepare(session, segment));
    await waitForSample(adapter, contentSample(BEND_START_MS + 1500));
    const moved = await currentValues(adapter);
    for (const [id, rest] of CONTROLLER_DEFAULTS) expect(moved(id), `ParamID ${String(id)} before the panic`).not.toBe(rest);

    const released = await adapter.panic();
    // Read before any stop or reset.
    const values = await currentValues(adapter);
    expect((await adapter.stats()).processing).toBe(true);
    for (const [id, rest] of CONTROLLER_DEFAULTS) expect(values(id), `ParamID ${String(id)} after the panic`).toBe(rest);
    expect(released.notes).toEqual([{ channel: 0, note: 60 }]);
    expect(released.controllers).toHaveLength(4);
    expect(released.controllers).toEqual(expect.arrayContaining([
      { type: 'pitchBend', value: 8192 },
      { type: 'controlChange', controller: 1, value: 0 },
      { type: 'controlChange', controller: 64, value: 0 },
      { type: 'channelPressure', value: 0 },
    ]));

    const summary = await adapter.stop();
    expect(summary.releasedNotes).toEqual([]);
    expect(summary.returnedControllers).toEqual([]);
    const linesOf = await endAndReadLog(session);

    // `stop()` panics first and does not hand that reply on: the log shows that it returned nothing more.
    const returns = linesOf('return_controller');
    expect(new Map(returns.map((l) => [l.id, l.value]))).toEqual(CONTROLLER_DEFAULTS);
    expect(returns).toHaveLength(CONTROLLER_DEFAULTS.size);
    // The panic did come during the ramp: its last point is neither its start nor its end.
    const bends = linesOf('apply_controller').filter((l) => l.kind === 'pitchBend');
    expect(bends.length).toBeGreaterThan(1);
    const last = Number(bends.at(-1)?.number);
    expect(last).toBeGreaterThan(8192);
    expect(last).toBeLessThan(16383);
    expect(Number(bends.at(-1)?.applied)).toBeLessThan(contentSample(BEND_START_MS + BEND_MS));
  });

  it('SC-015 no program carries over', async () => {
    const segmentOf = await compiled(PROGRAM_FILE);
    const first = segmentOf('program_five');
    const second = segmentOf('defaults');
    const session = await openSession();
    const { adapter, baseline } = session;

    await play(session, first, await prepare(session, first));
    await waitForSample(adapter, CONTENT_START + first.durationSamples);
    // The program did arrive, and it set the Gain.
    const onFive = await currentValues(adapter);
    expect(onFive(PARAM.program)).toBeCloseTo(5 / LAST_PROGRAM, 9);
    expect(onFive(PARAM.gain)).toBeCloseTo(PROGRAM_GAINS[5], 6);
    await adapter.stop();
    expect(stateHash(await adapter.captureState())).not.toBe(baseline);

    await adapter.resetToKnownState();
    const reset = await currentValues(adapter);
    expect(reset(PARAM.program)).toBe(0);
    expect(stateHash(await adapter.captureState())).toBe(baseline);

    // The second segment runs on the default program and the default Gain, in the edit controller and in the processor.
    await play(session, second, await prepare(session, second));
    await waitForSample(adapter, contentSample(100));
    const running = await currentValues(adapter);
    expect((await adapter.stats()).processing).toBe(true);
    expect(running(PARAM.program)).toBe(0);
    expect(running(PARAM.gain)).toBe(DEFAULT_GAIN);
    await adapter.stop();
    const after = await adapter.captureState();
    expect(gainOf(after)).toBe(DEFAULT_GAIN);
    expect(stateHash(after)).toBe(baseline);
    await endAndReadLog(session);
  });
});
