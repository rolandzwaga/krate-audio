// The schedule compiler (specs/krate-demo-phase7/plan.md section 3.16, PD6, section 7.2 `compile.test.ts` row; tasks.md
// T059; spec FR-051 to FR-053, SC-021, SC-022, SC-026). Sample arithmetic is recomputed here with Math.round(ms * 48)
// (48 kHz, msToSamples, src/host/transitions.ts:21-24) and ramp points every rampPointStep(256) = 64 samples
// (src/host/transitions.ts:27-29); sweep joints at start + Math.round(k * L / halfCycles) (:156). SC-012 (T060)
// compiles the Profundum fixture, tests/fixtures/demo-files/profundum/.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo, CompiledSegment } from '../../src/engine/compile.ts';
import type { WireControllerEntry, WireParamEntry } from '../../src/host/protocol.ts';
import { rampPointStep } from '../../src/host/transitions.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import type { ValidationReport } from '../../src/validator/report.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import type { ValidationContext } from '../../src/validator/gate.ts';
import { RULES } from '../../src/validator/rules.ts';
import { releaseModel, resolveSegment } from '../../src/validator/timeline.ts';
import type { ResolvedController } from '../../src/validator/timeline.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { DEMO_FILES_DIR, demoBytes, exampleContext, exampleSnapshot, oneSegmentFile, readFixtureJson } from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const tmp = useTempDir('krate-demo-p7-compile-');

const set = (parameterId: string, value: number): unknown => ({ type: 'set_parameter', parameterId, value });
const ramp = (parameterId: string, value: number, rampDurationMs: number): unknown =>
  ({ type: 'set_parameter', parameterId, value, rampDurationMs });
const sweep = (parameterId: string, from: number, to: number, durationMs: number, halfCycles: number): unknown =>
  ({ type: 'sweep_parameter', parameterId, from, to, durationMs, halfCycles });
const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const note = (n: number, durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_note', note: n, velocity: 100, durationMs });
const chord = (notes: readonly number[], durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_chord', notes, velocity: 90, durationMs });
const events = (list: readonly unknown[]): unknown => ({ type: 'midi', action: 'play_events', events: list });
const on = (timeMs: number, n: number): unknown => ({ timeMs, type: 'noteOn', channel: 0, note: n, velocity: 100 });
const off = (timeMs: number, n: number): unknown => ({ timeMs, type: 'noteOff', channel: 0, note: n });
const pattern = (patternId: string): unknown => ({ type: 'midi', action: 'play_pattern', patternId });
const loadPreset = (): unknown => ({ type: 'load_preset', presetId: 'preset.bass.round' });
const marker = (m: string): unknown => ({ type: 'capture_marker', marker: m });

/** 48 kHz: the default run configuration (DS17). */
const at48k = (ms: number): number => Math.round(ms * 48);

/** Validates `doc` (no errors), writes it to the temp directory and compiles it under the validated configuration. */
async function compiledOf(
  doc: unknown, context: ValidationContext = exampleContext(),
): Promise<{ readonly report: ValidationReport; readonly compiled: CompiledDemo; readonly segment: CompiledSegment }> {
  const bytes = demoBytes(doc);
  const result = validateDemo(bytes, context);
  expect(result.report.findings.filter((f) => f.severity === 'error')).toEqual([]);
  if (result.validated === undefined) throw new Error('not issued');
  const demoFilePath = path.join(tmp.path, 'demo.json');
  fs.writeFileSync(demoFilePath, bytes);
  const { sampleRate, blockSize } = result.validated.runConfiguration;
  const compiled = await compile(result.validated, { demoFilePath, sampleRate, blockSize });
  const segment = compiled.segments[0];
  if (segment === undefined) throw new Error('no segment');
  return { report: result.report, compiled, segment };
}

/** The dry param entries of one transition number. */
const ofTransition = (s: CompiledSegment, n: number): readonly WireParamEntry[] => s.dry.params.filter((e) => e.transition === n);

/** FR-052: every noteOn has a later noteOff of the same channel and note at or before durationSamples. */
function leavesNoNoteOn(s: CompiledSegment): boolean {
  return s.dry.notes.every((e, i) => {
    if (e.kind !== 'noteOn') return true;
    const offEntry = s.dry.notes.slice(i + 1).find((o) => o.kind === 'noteOff' && o.channel === e.channel && o.note === e.note);
    return offEntry !== undefined && Number(offEntry.sample) <= s.durationSamples;
  });
}

/** Each item without its `path` (the action's index, which swaps with the action by design). */
const withoutPath = (items: readonly object[]): Record<string, unknown>[] =>
  items.map((item) => Object.fromEntries(Object.entries(item).filter(([key]) => key !== 'path')));

describe('SC-022 same time (DS4)', () => {
  it('SC-022 two lists, same sample: a note and an instant set at one cursor; swapping them changes neither list', async () => {
    const a = (await compiledOf(oneSegmentFile([wait(1000), note(60, 500), set('filter.cutoff', 0.3), wait(3000)]))).segment;
    expect(a.transitions).toEqual([
      { kind: 'immediate', parameter: 'filter.cutoff', value: 0.3, atMs: 1000, path: '/segments/0/actions/2' },
    ]);
    expect(a.midi).toEqual([
      { kind: 'note', atMs: 1000, note: 60, velocity: 100, durationMs: 500, path: '/segments/0/actions/1' },
    ]);
    expect(a.dry.params).toEqual([{ sample: at48k(1000), kind: 'param', id: 0, value: 0.3, transition: 0 }]);
    expect(a.dry.notes[0]).toEqual({ sample: at48k(1000), kind: 'noteOn', channel: 0, note: 60, velocity: 100 });
    expect(a.dry.params[0]?.sample).toBe(a.dry.notes[0]?.sample);

    const b = (await compiledOf(oneSegmentFile([wait(1000), set('filter.cutoff', 0.3), note(60, 500), wait(3000)]))).segment;
    expect(b.dry.params).toEqual(a.dry.params);
    expect(b.dry.notes).toEqual(a.dry.notes);
    expect(withoutPath(b.transitions)).toEqual(withoutPath(a.transitions));
    expect(withoutPath(b.midi)).toEqual(withoutPath(a.midi));
  });

  it('SC-022 two instant sets of different parameters keep file order', async () => {
    const s = (await compiledOf(oneSegmentFile([
      wait(100), set('filter.resonance', 0.4), set('filter.cutoff', 0.3), note(60, 500), wait(3000),
    ]))).segment;
    expect(s.dry.params).toEqual([
      { sample: at48k(100), kind: 'param', id: 1, value: 0.4, transition: 0 },
      { sample: at48k(100), kind: 'param', id: 0, value: 0.3, transition: 1 },
    ]);
    const swapped = (await compiledOf(oneSegmentFile([
      wait(100), set('filter.cutoff', 0.3), set('filter.resonance', 0.4), note(60, 500), wait(3000),
    ]))).segment;
    expect(swapped.dry.params).toEqual([
      { sample: at48k(100), kind: 'param', id: 0, value: 0.3, transition: 0 },
      { sample: at48k(100), kind: 'param', id: 1, value: 0.4, transition: 1 },
    ]);
  });
});

describe('SC-026 entry', () => {
  it('SC-026 entry: absent → parameters [] and no presetId; present → both carried, not counted in durationMs', async () => {
    const actions = [ramp('filter.cutoff', 0.9, 1000), note(60, 1000), wait(3000)];
    const none = await compiledOf(oneSegmentFile(actions));
    for (const s of none.compiled.segments) {
      expect(s.entry).toEqual({ parameters: [] });
      expect('presetId' in s.entry).toBe(false);
      // krate-demo-phase12 FR-022: no member for what the file does not name.
      expect('page' in s.entry || 'panels' in s.entry).toBe(false);
    }

    const entry = { presetId: 'preset.pad.wide', parameters: [{ parameterId: 'filter.cutoff', value: 0.3 }] };
    const withEntry = (await compiledOf(oneSegmentFile(actions, { segment: { entry } }))).segment;
    expect(withEntry.entry).toEqual(entry);
    expect(withEntry.durationMs).toBe(3000);
    expect(withEntry.durationSamples).toBe(at48k(3000));
    expect(withEntry.durationMs).toBe(none.segment.durationMs);
    // The entry is applied before the first action: no transition, and the ramp starts from the entry's value.
    expect(withEntry.transitions).toEqual([
      { kind: 'ramp', parameter: 'filter.cutoff', to: 0.9, durationMs: 1000, atMs: 0, from: 0.3, path: '/segments/0/actions/0' },
    ]);
    expect(withEntry.dry.params.every((e) => e.transition === 0)).toBe(true);
  });
});

describe('SC-021 run-time ramps (DS6)', () => {
  it('SC-021 a ramp after a non-automatable set at one cursor: no finding, no from, fromAtRunTime true', async () => {
    const { report, segment } = await compiledOf(oneSegmentFile([
      set('voice.mode', 1), ramp('filter.cutoff', 0.9, 1000), note(60, 1000), wait(3000),
    ]));
    expect(report.findings).toEqual([]);
    expect(segment.transitions[1]).toEqual({
      kind: 'ramp', parameter: 'filter.cutoff', to: 0.9, durationMs: 1000, atMs: 0, fromAtRunTime: true,
      path: '/segments/0/actions/1',
    });
    expect(segment.transitions[1] !== undefined && 'from' in segment.transitions[1]).toBe(false);
    // The dry expansion throws nothing and starts the run-time ramp at the snapshot default (0.5), DS6's stand-in.
    expect(ofTransition(segment, 1)[0]).toEqual({ sample: 0, kind: 'param', id: 0, value: 0.5, transition: 1 });
  });

  it('SC-021 an instant set of the ramped parameter after the clear gives a numeric from', async () => {
    const { segment } = await compiledOf(oneSegmentFile([
      set('voice.mode', 1), set('filter.cutoff', 0.4), ramp('filter.cutoff', 0.9, 1000), note(60, 1000), wait(3000),
    ]));
    expect(segment.transitions[2]).toEqual({
      kind: 'ramp', parameter: 'filter.cutoff', to: 0.9, durationMs: 1000, atMs: 0, from: 0.4, path: '/segments/0/actions/2',
    });
    expect(segment.transitions[2] !== undefined && 'fromAtRunTime' in segment.transitions[2]).toBe(false);
  });

  it('SC-021 a ramp after a load_preset is run-time; ramp_start_unknown is not a rule', async () => {
    const { segment } = await compiledOf(oneSegmentFile([
      loadPreset(), wait(300), ramp('filter.cutoff', 0.9, 1000), note(60, 1000), wait(3000),
    ]));
    expect(segment.transitions).toEqual([
      { kind: 'ramp', parameter: 'filter.cutoff', to: 0.9, durationMs: 1000, atMs: 300, fromAtRunTime: true, path: '/segments/0/actions/2' },
    ]);
    expect(ofTransition(segment, 0)[0]?.value).toBe(0.5);
    expect(RULES.map((r) => r.id as string)).not.toContain('ramp_start_unknown');
  });
});

describe('PD6 spans', () => {
  it('PD6 spans: a set before a clear does not seed a run-time ramp\'s dry start', async () => {
    const { segment } = await compiledOf(oneSegmentFile([
      set('filter.cutoff', 0.3), note(60, 200), wait(100), loadPreset(), wait(300), ramp('filter.cutoff', 0.9, 1000),
      note(62, 1000), wait(3000),
    ]));
    expect(segment.spans).toEqual([0, 1]);
    expect(segment.transitions.map((t) => [t.kind, t.path])).toEqual([
      ['immediate', '/segments/0/actions/0'], ['ramp', '/segments/0/actions/5'],
    ]);
    expect(segment.transitions[1]).toMatchObject({ fromAtRunTime: true });
    expect(ofTransition(segment, 0)).toEqual([{ sample: 0, kind: 'param', id: 0, value: 0.3, transition: 0 }]);
    // Expanded in one call the ramp would start at the set's 0.3 (src/host/transitions.ts:145); per span it starts at 0.5.
    expect(ofTransition(segment, 1)[0]).toEqual({ sample: at48k(400), kind: 'param', id: 0, value: 0.5, transition: 1 });
  });

  it('no transitions: no spans; one span: [0]', async () => {
    expect((await compiledOf(oneSegmentFile([note(60, 500), wait(3000)]))).segment.spans).toEqual([]);
    expect((await compiledOf(oneSegmentFile([loadPreset(), wait(300), set('filter.cutoff', 0.2), note(60, 500), wait(3000)])))
      .segment.spans).toEqual([0]);
  });
});

describe('FR-051 and FR-053 the compiled segment', () => {
  it('sample arithmetic: ramp points every rampPointStep(256) = 64, sweep joints, notes, live actions, markers', async () => {
    expect(rampPointStep(256)).toBe(64);
    const { compiled, segment: s } = await compiledOf(oneSegmentFile([
      wait(250), loadPreset(), wait(333), ramp('filter.cutoff', 0.9, 1000), sweep('filter.resonance', 0.2, 0.8, 999, 3),
      note(60, 500), wait(3000), marker('end'),
    ]));
    expect(compiled.runConfiguration).toEqual({ sampleRate: 48000, blockSize: 256, channels: 'stereo' });
    expect(compiled.presentationSchema).toBeUndefined();
    expect(s).toMatchObject({ id: 'intro', index: 0, startTimeMs: 0, actionCount: 8, durationMs: 3583 });
    expect(s.durationSamples).toBe(at48k(3583));

    expect(s.transitions).toEqual([
      { kind: 'ramp', parameter: 'filter.cutoff', to: 0.9, durationMs: 1000, atMs: 583, fromAtRunTime: true, path: '/segments/0/actions/3' },
      { kind: 'sweep', parameter: 'filter.resonance', from: 0.2, to: 0.8, durationMs: 999, halfCycles: 3, atMs: 583, path: '/segments/0/actions/4' },
    ]);
    expect(s.spans).toEqual([0]);

    const start = at48k(583);
    const rampLength = at48k(1000);
    const rampSamples: number[] = [];
    for (let k = 0; k * 64 < rampLength; k++) rampSamples.push(start + k * 64);
    rampSamples.push(start + rampLength);
    const rampEntries = ofTransition(s, 0);
    expect(rampEntries.map((e) => e.sample)).toEqual(rampSamples);
    expect(rampEntries[0]?.value).toBe(0.5); // run-time ramp: the snapshot default stands in
    expect(rampEntries.at(-1)?.value).toBe(0.9);
    expect(rampEntries.every((e) => e.id === 0)).toBe(true);

    const sweepLength = at48k(999);
    const sweepEntries = ofTransition(s, 1);
    const valueAt = (sample: number): number | undefined => sweepEntries.find((e) => e.sample === sample)?.value;
    expect(valueAt(start)).toBe(0.2);
    expect(valueAt(start + Math.round((1 * sweepLength) / 3))).toBe(0.8);
    expect(valueAt(start + Math.round((2 * sweepLength) / 3))).toBe(0.2);
    expect(valueAt(start + Math.round((3 * sweepLength) / 3))).toBe(0.8);
    expect(sweepEntries.at(-1)?.sample).toBe(start + sweepLength);
    expect(sweepEntries.every((e) => e.id === 1)).toBe(true);

    expect(s.midi).toEqual([
      { kind: 'note', atMs: 583, note: 60, velocity: 100, durationMs: 500, path: '/segments/0/actions/5' },
    ]);
    expect(s.dry.notes).toEqual([
      { sample: start, kind: 'noteOn', channel: 0, note: 60, velocity: 100 },
      { sample: at48k(1083), kind: 'noteOff', channel: 0, note: 60 },
    ]);
    expect(s.liveActions).toEqual([{
      path: '/segments/0/actions/1', type: 'load_preset', atMs: 250, sample: at48k(250), timingClass: 'must_complete',
      presetId: 'preset.bass.round',
    }]);
    expect(s.markers).toEqual([{ path: '/segments/0/actions/7', marker: 'end', atMs: 3583, sample: at48k(3583), holdable: true }]);
    expect(leavesNoNoteOn(s)).toBe(true);
  });

  it('MIDI forms: play_events and play_pattern become sequences of events, play_chord a chord; FR-052 holds', async () => {
    const chordStab = (readFixtureJson('example/plugin-metadata.json') as {
      authoring: { patterns: { id: string; events: unknown[] }[] };
    }).authoring.patterns.find((p) => p.id === 'pattern.chord_stab');
    if (chordStab === undefined) throw new Error('no pattern.chord_stab');
    const { segment: s } = await compiledOf(oneSegmentFile([
      events([on(0, 48), off(300, 48)]), wait(500), pattern('pattern.chord_stab'), wait(1000), chord([60, 64], 400), wait(2500),
    ]));
    expect(s.midi).toEqual([
      { kind: 'sequence', atMs: 0, path: '/segments/0/actions/0', steps: [
        { kind: 'event', event: { timeMs: 0, type: 'noteOn', channel: 0, note: 48, velocity: 100 } },
        { kind: 'event', event: { timeMs: 300, type: 'noteOff', channel: 0, note: 48 } },
      ] },
      { kind: 'sequence', atMs: 500, path: '/segments/0/actions/2', steps: chordStab.events.map((event) => ({ kind: 'event', event })) },
      { kind: 'chord', atMs: 1500, notes: [60, 64], velocity: 90, durationMs: 400, path: '/segments/0/actions/4' },
    ]);
    expect(s.dry.notes.filter((e) => e.kind === 'noteOn').map((e) => [e.note, e.sample])).toEqual([
      [48, 0], [60, at48k(500)], [64, at48k(500)], [67, at48k(500)], [60, at48k(1500)], [64, at48k(1500)],
    ]);
    expect(s.durationSamples).toBe(at48k(4000));
    expect(leavesNoNoteOn(s)).toBe(true);
  });

  it('presentation live actions carry their action, element, arguments and class; the schema identity is carried', async () => {
    const presentationSchema = readFixtureJson('example/presentation-schema.json');
    const { compiled, segment: s } = await compiledOf(oneSegmentFile([
      { type: 'presentation', action: 'select', elementId: 'main.filter_tab' },
      { type: 'presentation', action: 'highlight', elementId: 'filter.cutoff_control', arguments: { style: 'demo_focus' } },
      wait(300), note(60, 500), wait(2500),
    ]), exampleContext({ presentationSchema }));
    expect(compiled.presentationSchema).toEqual({ pluginId: 'example_synth', schemaRevision: 1, schemaGeneration: 1 });
    expect(s.liveActions).toEqual([
      { path: '/segments/0/actions/0', type: 'presentation', atMs: 0, sample: 0, timingClass: 'must_complete',
        presentation: { action: 'select', elementId: 'main.filter_tab' } },
      { path: '/segments/0/actions/1', type: 'presentation', atMs: 0, sample: 0, timingClass: 'concurrent',
        presentation: { action: 'highlight', elementId: 'filter.cutoff_control', arguments: { style: 'demo_focus' } } },
    ]);
  });
});

/** The entries of one resolved movement at 48 kHz: a ramp is a point every 64 samples, equal whole values left out. */
function controllerEntries(c: ResolvedController): WireControllerEntry[] {
  const entry = (sample: number, value: number): WireControllerEntry => {
    if (c.type !== 'controlChange') return { sample, kind: c.type, channel: c.channel, value };
    if (c.controller === undefined) throw new Error(`${c.path} has no controller number`);
    return { sample, kind: c.type, channel: c.channel, controller: c.controller, value };
  };
  const start = at48k(c.startMs);
  const length = at48k(c.endMs) - start;
  const out: WireControllerEntry[] = [];
  let last: number | undefined;
  for (let offset = 0; offset < length; offset += 64) {
    const value = Math.round(c.from + ((c.to - c.from) * offset) / length);
    if (value !== last) out.push(entry(start + offset, value));
    last = value;
  }
  return [...out, entry(start + length, c.to)];
}

describe('krate-demo-phase25 SC-014: the controller actions (T070)', () => {
  const midi = (action: string, members: Record<string, unknown>): unknown => ({ type: 'midi', action, ...members });
  const ACTIONS = [
    note(60, 500),
    midi('pitch_bend', { value: 16383, rampDurationMs: 400 }),
    midi('sustain_pedal', { down: true }),
    wait(400),
    midi('pitch_bend', { value: 8192, rampDurationMs: 201 }),
    midi('control_change', { controller: 1, value: 100, channel: 2 }),
    midi('aftertouch', { value: 90, rampDurationMs: 300 }),
    wait(333),
    midi('mod_wheel', { value: 0, rampDurationMs: 100 }),
    midi('aftertouch', { value: 0 }),
    midi('sustain_pedal', { down: false }),
    wait(500),
    midi('program_change', { program: 5, channel: 3 }),
    wait(300),
    events([{ timeMs: 10, type: 'pitchBend', channel: 1, value: 9000 }, on(20, 48),
      { timeMs: 50, type: 'pitchBend', channel: 1, value: 8192 }, off(200, 48)]),
    wait(3000),
  ];
  const at = (j: number): string => `/segments/0/actions/${String(j)}`;

  it('each action is a control or a program form; a second ramp starts where the first ended', async () => {
    const { segment: s } = await compiledOf(oneSegmentFile(ACTIONS));
    expect(s.midi.filter((m) => m.kind === 'control' || m.kind === 'program')).toEqual([
      { kind: 'control', atMs: 0, type: 'pitchBend', value: 16383, ramp: { from: 8192, durationMs: 400 }, path: at(1) },
      { kind: 'control', atMs: 0, type: 'controlChange', controller: 64, value: 127, path: at(2) },
      { kind: 'control', atMs: 400, type: 'pitchBend', value: 8192, ramp: { from: 16383, durationMs: 201 }, path: at(4) },
      { kind: 'control', atMs: 400, type: 'controlChange', controller: 1, value: 100, channel: 2, path: at(5) },
      { kind: 'control', atMs: 400, type: 'channelPressure', value: 90, ramp: { from: 0, durationMs: 300 }, path: at(6) },
      // The wheel is one parameter on every channel: it starts where the control_change on channel 2 left it.
      { kind: 'control', atMs: 733, type: 'controlChange', controller: 1, value: 0, ramp: { from: 100, durationMs: 100 }, path: at(8) },
      { kind: 'control', atMs: 733, type: 'channelPressure', value: 0, path: at(9) },
      { kind: 'control', atMs: 733, type: 'controlChange', controller: 64, value: 0, path: at(10) },
      { kind: 'program', atMs: 1233, program: 5, channel: 3, path: at(12) },
    ]);
    expect(s.midi).toHaveLength(11);
  });

  it("dry.controllers has every controller entry at the resolver's times, dry.notes the notes only", async () => {
    const doc = oneSegmentFile(ACTIONS);
    const { segment: s } = await compiledOf(doc);
    const source = (doc as unknown as DemoFile).segments[0];
    if (source === undefined) throw new Error('no segment');
    const resolved = resolveSegment(source, 0, indexCatalog(exampleSnapshot()), releaseModel(DEFAULT_RUN_CONFIGURATION, undefined));
    expect(resolved.controllers).toHaveLength(10);
    const program: WireControllerEntry = { sample: at48k(1233), kind: 'programChange', channel: 3, program: 5 };
    expect(s.dry.controllers).toEqual(
      [...resolved.controllers.flatMap(controllerEntries), program].sort((a, b) => Number(a.sample) - Number(b.sample)));
    expect(s.dry.notes).toEqual([
      { sample: 0, kind: 'noteOn', channel: 0, note: 60, velocity: 100 },
      { sample: at48k(500), kind: 'noteOff', channel: 0, note: 60 },
      { sample: at48k(1553), kind: 'noteOn', channel: 0, note: 48, velocity: 100 },
      { sample: at48k(1733), kind: 'noteOff', channel: 0, note: 48 },
    ]);
    expect(leavesNoNoteOn(s)).toBe(true);
  });
});

describe('SC-012 the Profundum fixture compiled', () => {
  it('SC-012 Profundum at 48 kHz, block 256', async () => {
    const dir = path.join(DEMO_FILES_DIR, 'profundum');
    const snapshotFile = path.join(dir, 'plugin-metadata.json');
    const demoFilePath = path.join(dir, 'demo.json');
    const snapshot = readSnapshot(snapshotFile);
    const result = validateDemo(new Uint8Array(fs.readFileSync(demoFilePath)), {
      snapshot,
      snapshotSha256: sha256Hex(fs.readFileSync(snapshotFile)),
      pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
      runConfiguration: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
    });
    expect(result.report.findings.filter((f) => f.severity === 'error')).toEqual([]);
    if (result.validated === undefined) throw new Error('not issued');
    // The dry expansion through expandTransitions and expandMidi throws nothing: compile resolves.
    const compiled = await compile(result.validated, { demoFilePath, sampleRate: 48000, blockSize: 256 });
    expect(rampPointStep(256)).toBe(64);
    expect(compiled.segments.length).toBeGreaterThanOrEqual(3);

    const release = at48k(LIMITS.releaseAllowanceMs); // DS4 "Sounding": no pluginFacts, so the allowance
    const seen = { ramps: 0, runTimeRamps: 0, sweeps: 0, notes: 0, markers: 0, liveActions: 0 };
    for (const s of compiled.segments) {
      expect(s.durationSamples).toBe(at48k(s.durationMs));
      // krate-demo-phase12 T062: a file without presentation actions gets none of their members.
      expect('page' in s.entry || 'panels' in s.entry, s.id).toBe(false);
      for (const a of s.liveActions) expect('pageTabs' in a, a.path).toBe(false);

      // Every action and marker position.
      for (const a of s.liveActions) {
        expect(a.sample, a.path).toBe(at48k(a.atMs));
        seen.liveActions++;
      }
      for (const m of s.markers) {
        expect(m.sample, m.path).toBe(at48k(m.atMs));
        seen.markers++;
      }

      // Every transition's start and end, ramp points every 64 samples, sweep joints.
      s.transitions.forEach((t, n) => {
        if (t.kind === 'hold' || t.kind === 'together') throw new Error(`${t.path}: the compiler emits no ${t.kind}`);
        const samples = ofTransition(s, n).map((e) => Number(e.sample));
        const start = at48k(t.atMs);
        switch (t.kind) {
          case 'immediate':
            expect(samples, t.path).toEqual([start]);
            break;
          case 'ramp': {
            const length = at48k(t.durationMs);
            expect(start + length, t.path).toBe(at48k(t.atMs + t.durationMs));
            const expected: number[] = [];
            for (let offset = 0; offset < length; offset += 64) expected.push(start + offset);
            expected.push(start + length);
            expect(samples, t.path).toEqual(expected);
            // DS6, Q2: a numeric from, or run-time with no from.
            if (t.fromAtRunTime === true) {
              expect('from' in t, t.path).toBe(false);
              seen.runTimeRamps++;
            } else {
              expect(typeof t.from, t.path).toBe('number');
            }
            seen.ramps++;
            break;
          }
          case 'sweep': {
            const length = at48k(t.durationMs);
            expect(start + length, t.path).toBe(at48k(t.atMs + t.durationMs));
            const expected: number[] = [];
            let joint = 0;
            for (let k = 1; k <= t.halfCycles; k++) {
              const next = Math.round((k * length) / t.halfCycles);
              for (let offset = joint; offset < next; offset += 64) expected.push(start + offset);
              joint = next;
            }
            expected.push(start + length);
            expect(samples, t.path).toEqual(expected);
            seen.sweeps++;
            break;
          }
        }
      });

      // Every note event's sample, recomputed from the MIDI forms' millisecond times.
      const expectedNotes: string[] = [];
      for (const m of s.midi) {
        if (m.kind === 'note' || m.kind === 'chord') {
          const notes = m.kind === 'note' ? [m.note] : m.notes;
          for (const n of notes) {
            expectedNotes.push(`noteOn ${String(m.channel ?? 0)} ${String(n)} ${String(at48k(m.atMs))}`);
            expectedNotes.push(`noteOff ${String(m.channel ?? 0)} ${String(n)} ${String(at48k(m.atMs + m.durationMs))}`);
          }
        } else if (m.kind === 'sequence') {
          for (const step of m.steps) {
            if (step.kind !== 'event') throw new Error(`${m.path}: a compiled sequence holds events only`);
            const e = step.event;
            expectedNotes.push(`${e.type} ${String(e.channel ?? 0)} ${String(e.note)} ${String(at48k(m.atMs + e.timeMs))}`);
          }
        }
      }
      const actualNotes = s.dry.notes.map((e) => `${e.kind} ${String(e.channel)} ${String(e.note)} ${String(Number(e.sample))}`);
      expect([...actualNotes].sort(), s.id).toEqual([...expectedNotes].sort());
      seen.notes += actualNotes.length;

      // Every noteOn has its noteOff at or before durationSamples, and every note-off plus the release is at or
      // before the segment's end.
      expect(leavesNoNoteOn(s), s.id).toBe(true);
      for (const e of s.dry.notes) {
        if (e.kind === 'noteOff') expect(Number(e.sample) + release, `${s.id} note ${String(e.note)}`).toBeLessThanOrEqual(s.durationSamples);
      }
    }
    expect(seen.ramps).toBeGreaterThan(0);
    expect(seen.runTimeRamps).toBeGreaterThanOrEqual(1);
    expect(seen.sweeps).toBeGreaterThan(0);
    expect(seen.notes).toBeGreaterThan(0);
    expect(seen.markers).toBeGreaterThan(0);
    expect(seen.liveActions).toBeGreaterThan(0);
  });
});
