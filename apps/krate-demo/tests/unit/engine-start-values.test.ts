// Run-time ramp starts and before-values (specs/krate-demo-phase10/plan.md section 3.6, PD17, R2; tasks.md T014 and
// correction 7; spec DS4 step 5, DS5 "before", FR-022, SC-009's start values at the module level). The Profundum
// fixture (tests/fixtures/demo-files/profundum/) is compiled as tests/unit/compile.test.ts:295-310 does. The host is a
// stub implementing only setParameter, loadPreset, captureState and getParameterDisplay: it keeps one value per
// parameter, `loadPreset` replaces them with the preset's values, `setParameter` overwrites one, and a read answers
// from a function of the whole state, so the order in which values were applied is visible in what is read. The program
// cases (specs/krate-demo-phase25/tasks.md T064; its plan section 3.14) also run the real adapter on the fake client.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { beforeAll, describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo, CompiledMidi, CompiledSegment, CompiledTransition } from '../../src/engine/compile.ts';
import { resolveStartValues, restingValue } from '../../src/engine/start-values.ts';
import type { EntryApplier } from '../../src/engine/start-values.ts';
import type { HostAdapter, ParameterDisplay, StateBlob } from '../../src/host/index.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { adapterMaps } from '../../src/metadata/views.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { RunConfiguration } from '../../src/validator/host-profile.ts';
import { releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR, demoBytes } from '../helpers/demo-files.ts';
import { fakeEngineHost } from '../helpers/fake-engine-host.ts';
import { useTempDir } from '../helpers/temp-dir.ts';
import { stubVst3Roots } from '../helpers/vst3-stubs.ts';

const tmp = useTempDir('krate-demo-p10-start-values-');

const RUN: RunConfiguration = { sampleRate: 48000, blockSize: 256, channels: 'stereo' };
const DIR = path.join(DEMO_FILES_DIR, 'profundum');
const SNAPSHOT_FILE = path.join(DIR, 'plugin-metadata.json');
const DEMO_FILE = path.join(DIR, 'demo.json');

let snapshot: Snapshot;
let fixture: DemoFile;
let compiled: CompiledDemo;

/** Validates `bytes` against the Profundum snapshot copy (no errors) and compiles the file at `demoFilePath`. */
async function compiledFrom(bytes: Uint8Array, demoFilePath: string): Promise<CompiledDemo> {
  const result = validateDemo(bytes, {
    snapshot,
    snapshotSha256: sha256Hex(fs.readFileSync(SNAPSHOT_FILE)),
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    runConfiguration: RUN,
  });
  expect(result.report.findings.filter((f) => f.severity === 'error')).toEqual([]);
  if (result.validated === undefined) throw new Error('not issued');
  return compile(result.validated, { demoFilePath, sampleRate: RUN.sampleRate, blockSize: RUN.blockSize });
}

beforeAll(async () => {
  snapshot = readSnapshot(SNAPSHOT_FILE);
  const bytes = new Uint8Array(fs.readFileSync(DEMO_FILE));
  fixture = JSON.parse(new TextDecoder().decode(bytes)) as DemoFile;
  compiled = await compiledFrom(bytes, DEMO_FILE);
});

function segmentNamed(id: string): CompiledSegment {
  const s = compiled.segments.find((x) => x.id === id);
  if (s === undefined) throw new Error(`no segment ${id}`);
  return s;
}

type Values = Record<string, number>;
type Display = (parameter: string, state: ReadonlyMap<string, number>) => number;

interface StubHost {
  readonly host: HostAdapter;
  readonly state: Map<string, number>;
  /** Every call in order: `set <id> <v>`, `load <presetId>`, `program <channel> <n>`, `capture`, `read <id>`, and `entry`
   *  from the applier. */
  readonly ops: string[];
  readonly calls: { set: number; load: number; capture: number; read: number; entry: number };
  /** The applier the engine's closure stands for: back to `entryValues`, counted. */
  readonly entry: EntryApplier;
}

const BLOB: StateBlob = {
  component: { base64: '', sha256: '0'.repeat(64), bytes: 0 },
  controller: { base64: '', sha256: '0'.repeat(64), bytes: 0 },
};

/** The stub: the state starts at `entryValues` (as after the attempt's entry, DS4 step 4). Program n sets `programs[n]`. */
function stubHost(
  entryValues: Values, presets: Readonly<Record<string, Values>>, display?: Display, programs: Readonly<Record<number, Values>> = {},
): StubHost {
  const state = new Map(Object.entries(entryValues));
  const ops: string[] = [];
  const calls = { set: 0, load: 0, capture: 0, read: 0, entry: 0 };
  const replace = (values: Values): void => {
    state.clear();
    for (const [id, v] of Object.entries(values)) state.set(id, v);
  };
  const stub = {
    setParameter(id: string, v: number): Promise<void> {
      calls.set++;
      ops.push(`set ${id} ${String(v)}`);
      state.set(id, v);
      return Promise.resolve();
    },
    loadPreset(presetId: string): Promise<void> {
      calls.load++;
      ops.push(`load ${presetId}`);
      const values = presets[presetId];
      if (values === undefined) return Promise.reject(new Error(`no preset ${presetId}`));
      replace(values);
      return Promise.resolve();
    },
    setProgram(channel: number, program: number): Promise<void> {
      ops.push(`program ${String(channel)} ${String(program)}`);
      const values = programs[program];
      if (values === undefined) return Promise.reject(new Error(`no program ${String(program)}`));
      for (const [id, v] of Object.entries(values)) state.set(id, v);
      return Promise.resolve();
    },
    captureState(): Promise<StateBlob> {
      calls.capture++;
      ops.push('capture');
      return Promise.resolve(BLOB);
    },
    getParameterDisplay(id: string): Promise<ParameterDisplay> {
      calls.read++;
      ops.push(`read ${id}`);
      const value = display === undefined ? (state.get(id) ?? 0) : display(id, state);
      return Promise.resolve({ value, valueString: `v=${String(value)}` });
    },
  };
  const entry: EntryApplier = () => {
    calls.entry++;
    ops.push('entry');
    replace(entryValues);
    return Promise.resolve();
  };
  return { host: stub as unknown as HostAdapter, state, ops, calls, entry };
}

describe('restingValue', () => {
  it('restingValue matches resolveSegment', () => {
    const catalog = indexCatalog(snapshot);
    const release = releaseModel(RUN, undefined);
    let compared = 0;
    fixture.segments.forEach((segment, i) => {
      const resolved = resolveSegment(segment, i, catalog, release);
      const seg = compiled.segments[i];
      if (seg === undefined) throw new Error(`no compiled segment ${String(i)}`);
      expect(seg.transitions.length).toBe(resolved.transitions.length);
      seg.transitions.forEach((form, k) => {
        expect(restingValue(form), form.path).toBe(resolved.transitions[k]?.restsAt);
        compared++;
      });
    });
    expect(compared).toBe(7); // the_mass 2, bass_morph 4, glide_line 1
  });
});

describe('resolveStartValues', () => {
  it('start values with two clearing actions', async () => {
    // load_preset A, then (after settleMs) a set of X, then the non-automatable set M that opens a span with a
    // run-time ramp of Y. M is morph.edit_target, the snapshot's one non-automatable parameter.
    const A = 'preset.resonant.glide_path';
    const X = 'macro.mass';
    const M = 'morph.edit_target';
    const Y = 'macro.morph_position';
    const first = fixture.segments[0];
    const voice = fixture.narration[0];
    if (first === undefined || voice === undefined) throw new Error('the fixture lost its first segment');
    const segmentBase = Object.fromEntries(Object.entries(first).filter(([key]) => key !== 'entry')); // no entry
    const doc = {
      ...fixture,
      targetDurationMs: 2000,
      segments: [{
        ...segmentBase,
        actions: [
          { type: 'load_preset', presetId: A },                                  // j = 0
          { type: 'wait', durationMs: 300 },                                     // j = 1 (settleMs)
          { type: 'set_parameter', parameterId: X, value: 0.2 },                 // j = 2
          { type: 'set_parameter', parameterId: M, value: 1 },                   // j = 3, clears: opens a span
          { type: 'set_parameter', parameterId: Y, value: 0.8, rampDurationMs: 1000 }, // j = 4, run-time start
          { type: 'wait', durationMs: 1700 },
        ],
      }],
      narration: [{ ...voice, estimatedDurationMs: 2000 }],
    };
    const bytes = demoBytes(doc);
    const demoFilePath = path.join(tmp.path, 'demo.json');
    fs.writeFileSync(demoFilePath, bytes);
    const seg = (await compiledFrom(bytes, demoFilePath)).segments[0];
    if (seg === undefined) throw new Error('no segment');
    expect(seg.spans).toEqual([0, 1]);
    expect(seg.transitions.map((t) => ('parameter' in t ? t.parameter : t.kind))).toEqual([X, M, Y]);
    expect(seg.transitions[2]?.fromAtRunTime).toBe(true);

    const entryValues: Values = { [X]: 0.5, [Y]: 0.1, [M]: 0 };
    const presetA: Values = { [X]: 0.9, [Y]: 0.4, [M]: 0 };
    const display: Display = (id, state) => (id === Y
      ? 0.5 * (state.get(Y) ?? 0) + 0.25 * (state.get(X) ?? 0) + 0.1 * (state.get(M) ?? 0)
      : (state.get(id) ?? 0));
    const stub = stubHost(entryValues, { [A]: presetA }, display);

    const result = await resolveStartValues(stub.host, seg, stub.entry);

    // The take's order: A, then X, then M (file order).
    const fileOrder = new Map(Object.entries({ ...presetA, [X]: 0.2, [M]: 1 }));
    // A resting-values-first order: X, then A overwrites it, then M.
    const restingFirst = new Map(Object.entries({ ...presetA, [M]: 1 }));
    const expected = display(Y, fileOrder);
    expect(expected).not.toBe(display(Y, restingFirst));
    expect(result.starts).toEqual([
      { transitionIndex: 2, parameter: Y, clearedBy: '/segments/0/actions/3', value: expected, valueString: `v=${String(expected)}` },
    ]);
    expect(result.starts[0]?.value).not.toBe(display(Y, restingFirst));

    // The mutations the pass for M's span made after its reset and entry, before Y was read.
    const readY = stub.ops.lastIndexOf(`read ${Y}`);
    const reset = stub.ops.lastIndexOf('entry', readY);
    expect(stub.ops.slice(reset + 1, readY).filter((op) => !op.startsWith('read') && op !== 'capture'))
      .toEqual([`load ${A}`, `set ${X} 0.2`, `set ${M} 1`]);
    // A capture flushes the sets before the read.
    expect(stub.ops[readY - 1]).toBe('capture');

    // Before values: X read after A (0.9), M read in the state just before it (0), Y's start read after M.
    expect(result.before.get(0)).toEqual({ value: 0.9, valueString: 'v=0.9', source: 'read_stopped' });
    expect(result.before.get(1)).toEqual({ value: 0, valueString: 'v=0', source: 'read_stopped' });
    expect(result.before.get(2)).toEqual({ value: expected, valueString: `v=${String(expected)}`, source: 'read_stopped' });
    expect(result.reads).toBe(stub.calls.read);
    expect(result.reads).toBe(3);

    // The applier runs before span 1 and once after the last span; the plugin ends at the entry state.
    expect(stub.calls.entry).toBe(2);
    expect(stub.ops.at(-1)).toBe('entry');
    expect(Object.fromEntries(stub.state)).toEqual(entryValues);
  });

  it('span 0 reads', async () => {
    for (const id of ['the_mass', 'bass_morph']) {
      const seg = segmentNamed(id);
      const entryValues: Values = {
        'macro.mass': 0.6, 'core.edge': 0.45, 'macro.morph_position': 0.15, 'morph.edit_target': 0, 'morph.mod_amount': 0.35,
      };
      // Morph Position's reading depends on Edit Target, so a read made before the clearing set differs.
      const display: Display = (p, state) => (p === 'macro.morph_position'
        ? (state.get(p) ?? 0) + 0.25 * (state.get('morph.edit_target') ?? 0)
        : (state.get(p) ?? 0));
      const stub = stubHost(entryValues, {}, display);
      const result = await resolveStartValues(stub.host, seg, stub.entry);

      let readsExpected = 0;
      seg.transitions.forEach((t, k) => {
        if (t.kind === 'hold' || t.kind === 'together') throw new Error(`${t.path}: the compiler emits no ${t.kind}`);
        const earlier = seg.transitions.slice(0, k).filter((e) => e.kind !== 'hold' && e.kind !== 'together' && e.parameter === t.parameter);
        const before = result.before.get(k);
        if (earlier.length === 0) {
          readsExpected++;
          expect(before?.source, `${id} ${t.path}`).toBe('read_stopped');
        } else {
          const last = earlier[earlier.length - 1];
          if (last === undefined) throw new Error('unreachable');
          expect(before, `${id} ${t.path}`).toEqual({ value: restingValue(last), valueString: String(restingValue(last)), source: 'derived' });
        }
      });
      expect(result.before.size).toBe(seg.transitions.length);
      expect(result.reads, id).toBe(readsExpected);
      expect(result.reads, id).toBe(stub.calls.read);
      expect(stub.calls.entry, id).toBe(1);
      expect(stub.ops.at(-1)).toBe('entry');

      const runTime = seg.transitions.flatMap((t, k) => (t.fromAtRunTime === true ? [k] : []));
      expect(runTime.length, id).toBe(1);
      expect(result.starts.map((s) => s.transitionIndex), id).toEqual(runTime);
      for (const s of result.starts) {
        expect(s.value).toBe(result.before.get(s.transitionIndex)?.value);
        expect(s.valueString).toBe(result.before.get(s.transitionIndex)?.valueString);
      }
    }

    // the_mass: the entry preset cleared Mass; its ramp's start is read in the entry state.
    const mass = await resolveStartValues(...withStub('the_mass', { 'macro.mass': 0.6, 'core.edge': 0.45 }));
    expect(mass.starts).toEqual([
      { transitionIndex: 0, parameter: 'macro.mass', clearedBy: 'entry', value: 0.6, valueString: 'v=0.6' },
    ]);
    expect(mass.before.get(1)).toEqual({ value: 0.45, valueString: 'v=0.45', source: 'read_stopped' });

    // bass_morph: the non-automatable set of Edit Target at action 0 clears (plan section 3.14 bass_morph row); Morph
    // Position's start is read after it, the set's own before value in the state before it.
    const morphValues: Values = { 'macro.morph_position': 0.125, 'morph.edit_target': 0, 'morph.mod_amount': 0.35 };
    const morph = stubHost(morphValues, {}, (p, state) => (p === 'macro.morph_position'
      ? (state.get(p) ?? 0) + 0.25 * (state.get('morph.edit_target') ?? 0)
      : (state.get(p) ?? 0)));
    const bass = await resolveStartValues(morph.host, segmentNamed('bass_morph'), morph.entry);
    expect(bass.before.get(0)).toEqual({ value: 0, valueString: 'v=0', source: 'read_stopped' });
    expect(bass.starts).toEqual([
      { transitionIndex: 1, parameter: 'macro.morph_position', clearedBy: '/segments/1/actions/0', value: 0.375, valueString: 'v=0.375' },
    ]);
    expect(bass.before.get(2)).toEqual({ value: 0.35, valueString: 'v=0.35', source: 'read_stopped' });
    expect(bass.before.get(3)).toEqual({ value: 0.2, valueString: '0.2', source: 'derived' });
  });

  it('a live load_preset before the first transition is applied before the reads', async () => {
    const values: Values = { 'note.portamento': 0.05 };
    const stub = stubHost(values, { 'preset.resonant.glide_path': { 'note.portamento': 0.3 } });
    const result = await resolveStartValues(stub.host, segmentNamed('glide_line'), stub.entry);
    expect(result.starts).toEqual([
      { transitionIndex: 0, parameter: 'note.portamento', clearedBy: '/segments/2/actions/0', value: 0.3, valueString: 'v=0.3' },
    ]);
    expect(stub.ops).toEqual(['load preset.resonant.glide_path', 'capture', 'read note.portamento', 'entry']);
  });

  const ACTIONS = '/segments/0/actions/';
  const SET_M = { type: 'set_parameter', parameterId: 'morph.edit_target', value: 1 }; // not automatable: clears
  const RAMP_Y = { type: 'set_parameter', parameterId: 'macro.morph_position', value: 0.8, rampDurationMs: 1000 };
  const EDGE = { type: 'set_parameter', parameterId: 'core.edge', value: 0.2 };
  const LOAD = [{ type: 'load_preset', presetId: 'preset.resonant.glide_path' }, { type: 'wait', durationMs: 300 }];
  const PARAMETERS = [{ parameterId: 'macro.mass', value: 0.5 }];

  it.each([
    ['entry parameters, then the clearing set', { parameters: PARAMETERS }, [SET_M, RAMP_Y], `${ACTIONS}0`],
    ['an entry preset, then the clearing set', { presetId: 'preset.sub.heavy_mass' }, [SET_M, RAMP_Y], `${ACTIONS}0`],
    ['a live load_preset, then the clearing set', undefined, [...LOAD, SET_M, RAMP_Y], `${ACTIONS}2`],
    ['a live load_preset, then a set that clears nothing', undefined, [...LOAD, EDGE, RAMP_Y], `${ACTIONS}0`],
    ['an entry preset, then a set that clears nothing', { presetId: 'preset.sub.heavy_mass' }, [EDGE, RAMP_Y], 'entry'],
  ])('clearedBy names the last clearing action: %s', async (_name, entry, actions, clearedBy) => {
    const [first, voice] = [fixture.segments[0], fixture.narration[0]];
    if (first === undefined || voice === undefined) throw new Error('the fixture lost its first segment');
    const segmentBase = Object.fromEntries(Object.entries(first).filter(([key]) => key !== 'entry'));
    const waitedMs = actions.reduce((sum, a) => sum + (a.type === 'wait' && 'durationMs' in a ? a.durationMs : 0), 0);
    const bytes = demoBytes({ ...fixture, targetDurationMs: 3000 + waitedMs,
      segments: [{ ...segmentBase, ...(entry === undefined ? {} : { entry }),
        actions: [...actions, { type: 'wait', durationMs: 3000 }] }],
      narration: [{ ...voice, estimatedDurationMs: 2000 }] });
    const demoFilePath = path.join(tmp.path, 'demo.json');
    fs.writeFileSync(demoFilePath, bytes);
    const seg = (await compiledFrom(bytes, demoFilePath)).segments[0];
    if (seg === undefined) throw new Error('no segment');
    const stub = stubHost({ 'macro.morph_position': 0.1 }, { 'preset.resonant.glide_path': {} });
    const { starts } = await resolveStartValues(stub.host, seg, stub.entry);
    expect(starts.map((s) => [s.parameter, s.clearedBy])).toEqual([['macro.morph_position', clearedBy]]);
  });

  it('entry applier rejection propagates', async () => {
    const stub = stubHost({ 'macro.mass': 0.6, 'core.edge': 0.45 }, {});
    const error = new Error('entry_state_failed: the entry hash differs');
    const rejecting: EntryApplier = () => Promise.reject(error);
    await expect(resolveStartValues(stub.host, segmentNamed('the_mass'), rejecting)).rejects.toBe(error);
  });
});

describe('a program_change in the start-value pass (phase 25 FR-047, SC-014)', () => {
  const GAIN = 'global.output_gain';
  const MODE = 'morph.edit_target'; // not automatable: its set clears and opens a span
  const at = (j: number): string => `/segments/0/actions/${String(j)}`;
  const set = (j: number, parameter: string, value: number): CompiledTransition =>
    ({ kind: 'immediate', parameter, value, atMs: j * 300, path: at(j) });
  const program = (j: number, n: number, channel?: number): CompiledMidi =>
    ({ kind: 'program', atMs: j * 300, program: n, ...(channel === undefined ? {} : { channel }), path: at(j) });

  /** A compiled segment with the given lists and nothing else that the pass reads. */
  function segmentOf(lists: Pick<CompiledSegment, 'transitions' | 'spans' | 'clears' | 'midi'> & Partial<CompiledSegment>): CompiledSegment {
    return { ...segmentNamed('bass_morph'), liveActions: [], ...lists };
  }

  it('[set Gain, program_change, set Gain] is replayed in file order', async () => {
    const stub = stubHost({ [GAIN]: 1 }, {}, undefined, { 3: { [GAIN]: 0.625 } });
    const seg = segmentOf({
      transitions: [set(0, GAIN, 0.2), set(2, GAIN, 0.4)], spans: [0, 1], clears: [at(1)], midi: [program(1, 3, 2)],
    });
    const result = await resolveStartValues(stub.host, seg, stub.entry);
    expect(stub.ops).toEqual([
      `read ${GAIN}`, `set ${GAIN} 0.2`, 'capture',
      'entry', `set ${GAIN} 0.2`, 'program 2 3', 'capture', `read ${GAIN}`, `set ${GAIN} 0.4`, 'capture',
      'entry',
    ]);
    // The second set's before value is what the program left, not the first set's value.
    expect(result.before.get(1)).toEqual({ value: 0.625, valueString: 'v=0.625', source: 'read_stopped' });
  });

  it('a program keeps its place among presets and sets', async () => {
    const PRESET = 'preset.resonant.glide_path';
    const load = segmentNamed('glide_line').liveActions.find((a) => a.type === 'load_preset');
    if (load === undefined) throw new Error('the fixture lost its live load_preset');
    const stub = stubHost({ [GAIN]: 1, [MODE]: 0 }, { [PRESET]: { [GAIN]: 0.9, [MODE]: 0 } }, undefined,
      { 1: { [GAIN]: 0.875 }, 7: { [GAIN]: 0.125 } });
    const seg = segmentOf({
      transitions: [set(2, GAIN, 0.2), set(4, MODE, 1)], spans: [0, 1], clears: [at(0), at(1), at(3), at(4)],
      midi: [program(0, 1), program(3, 7)], liveActions: [{ ...load, presetId: PRESET, path: at(1) }],
    });
    await resolveStartValues(stub.host, seg, stub.entry);
    const walk = stub.ops.slice(stub.ops.indexOf('entry') + 1, stub.ops.indexOf(`read ${MODE}`));
    expect(walk).toEqual(['program 0 1', `load ${PRESET}`, `set ${GAIN} 0.2`, 'program 0 7', 'capture']); // no channel: 0
  });

  it('a program after the opening transition of a span is no step of that span', async () => {
    const stub = stubHost({ [GAIN]: 1 }, {}); // the stub refuses every program
    const seg = segmentOf({ transitions: [set(0, GAIN, 0.2)], spans: [0], clears: [at(1)], midi: [program(1, 3)] });
    await resolveStartValues(stub.host, seg, stub.entry);
    expect(stub.ops).toEqual([`read ${GAIN}`, `set ${GAIN} 0.2`, 'capture', 'entry']);
  });

  it('a ramp after a program reads its start value', async () => {
    const stub = stubHost({ [GAIN]: 1 }, {}, undefined, { 4: { [GAIN]: 0.5 } });
    const ramp: CompiledTransition =
      { kind: 'ramp', parameter: GAIN, to: 0.9, durationMs: 500, atMs: 300, fromAtRunTime: true, path: at(1) };
    const seg = segmentOf({ transitions: [ramp], spans: [0], clears: [at(0)], midi: [program(0, 4)] });
    const result = await resolveStartValues(stub.host, seg, stub.entry);
    expect(result.starts).toEqual([{ transitionIndex: 0, parameter: GAIN, clearedBy: at(0), value: 0.5, valueString: 'v=0.5' }]);
    expect(stub.ops).toEqual(['program 0 4', 'capture', `read ${GAIN}`, 'entry']);
  });

  /**
   * The requests of one walk through the real adapter on the fake client: [set Gain, `midi`, set Gain], then the set of a
   * non-automatable parameter, which opens the span that is read. The list ends before that span's first read.
   */
  async function walkRequests(midi: readonly CompiledMidi[]): Promise<{ method: string; params: unknown }[]> {
    const { parameterMap, presetMap } = adapterMaps(snapshot);
    const [recordDir, workDir, modulePath] = [path.join(tmp.path, 'record'), path.join(tmp.path, 'work'), path.join(tmp.path, 'Plugin.vst3')];
    for (const dir of [recordDir, workDir, modulePath]) fs.mkdirSync(dir, { recursive: true });
    const hostExe = path.join(tmp.path, 'krate_demo_host.exe');
    fs.writeFileSync(hostExe, 'not a real host: the fake launcher never starts it');
    const fake = fakeEngineHost({ midi: { controllers: [], programs: [{ channel: 0, id: 900002, count: 8 }] } });
    try {
      const adapter = await fake.openHost({
        hostExe, modulePath, parameterMap, presetMap, recordDir, workDir,
        env: { ...process.env, ...stubVst3Roots(tmp.path).overrides },
      });
      const received = fake.sessions[0]?.received ?? [];
      let walkStart: number | undefined;
      const entry: EntryApplier = async () => {
        await adapter.resetToKnownState();
        walkStart ??= received.length; // the first call is before span 1, the second after the last span
      };
      const seg = segmentOf({
        transitions: [set(0, GAIN, 0.2), set(2, GAIN, 0.4), set(3, MODE, 1)], spans: [0, 2], clears: [at(3)], midi,
      });
      await resolveStartValues(adapter, seg, entry);
      const requests = received.slice(walkStart).map(({ method, params }) => ({ method, params }));
      return requests.slice(0, requests.findIndex((r) => r.method === 'param.get'));
    } finally {
      for (const session of fake.sessions) if (!session.exited) session.process.exitWith(1, null);
    }
  }

  it('through the real adapter every value is delivered in its place', async () => {
    const gain = adapterMaps(snapshot).parameterMap.entries.find((e) => e.semanticId === GAIN)?.vstId;
    const requests = await walkRequests([program(1, 3)]);
    expect(requests.map((r) => r.method)).toEqual([
      'param.set', 'state.capture', 'param.set', 'state.capture', 'param.set', 'state.capture',
    ]);
    expect(requests.filter((r) => r.method === 'param.set').map((r) => r.params)).toEqual([
      { id: gain, value: 0.2 }, { id: 900002, value: 3 / 7 }, { id: gain, value: 0.4 },
    ]);
  });

  it('a file without a program sends the requests of today', async () => {
    expect((await walkRequests([])).map((r) => r.method)).toEqual(['param.set', 'param.set', 'state.capture']);
  });
});

/** The arguments for one segment of the fixture over a plain stub. */
function withStub(id: string, values: Values): [HostAdapter, CompiledSegment, EntryApplier] {
  const stub = stubHost(values, {});
  return [stub.host, segmentNamed(id), stub.entry];
}
