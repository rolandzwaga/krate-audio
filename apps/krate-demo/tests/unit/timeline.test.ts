// Plan 3.8, PD5 to PD8 (spec DS4, DS6, DS8, DS10, DS11): the one timeline resolver and the timeline rules
// (specs/krate-demo-phase7/tasks.md T022). Each SC-005 case asserts the value the other reading of the row would change.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { compile } from '../../src/engine/compile.ts';
import type { CompiledDemo } from '../../src/engine/compile.ts';
import { failureOutcome } from '../../src/engine/failure.ts';
import { indexCatalog } from '../../src/validator/catalog.ts';
import { compareFindings, finding } from '../../src/validator/findings.ts';
import type { Finding } from '../../src/validator/findings.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import { DEFAULT_RUN_CONFIGURATION } from '../../src/validator/host-profile.ts';
import type { PluginFacts } from '../../src/validator/host-profile.ts';
import { LIMITS } from '../../src/validator/limits.ts';
import { resolvePointer } from '../../src/validator/pointer.ts';
import { releaseModel, resolveSegment, timelineFindings } from '../../src/validator/timeline.ts';
import type { ResolvedSegment } from '../../src/validator/timeline.ts';
import type { DemoFile, DemoFileSegment } from '../../src/validator/types.ts';
import { demoBytes, exampleContext, exampleSnapshot, oneSegmentFile } from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const catalog = indexCatalog(exampleSnapshot());
const release = releaseModel(DEFAULT_RUN_CONFIGURATION, undefined);

// Action builders (the canonical spellings of DS2).
const set = (parameterId: string, value: number): unknown => ({ type: 'set_parameter', parameterId, value });
const ramp = (parameterId: string, value: number, rampDurationMs: number): unknown =>
  ({ type: 'set_parameter', parameterId, value, rampDurationMs });
const sweep = (parameterId: string, from: number, to: number, durationMs: number, halfCycles: number): unknown =>
  ({ type: 'sweep_parameter', parameterId, from, to, durationMs, halfCycles });
const wait = (durationMs: number): unknown => ({ type: 'wait', durationMs });
const note = (n: number, durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_note', note: n, velocity: 100, durationMs });
const chord = (notes: readonly number[], durationMs: number): unknown =>
  ({ type: 'midi', action: 'play_chord', notes, velocity: 100, durationMs });
const events = (list: readonly unknown[]): unknown => ({ type: 'midi', action: 'play_events', events: list });
const on = (timeMs: number, n: number): unknown => ({ timeMs, type: 'noteOn', channel: 0, note: n, velocity: 100 });
const off = (timeMs: number, n: number): unknown => ({ timeMs, type: 'noteOff', channel: 0, note: n });
const pattern = (patternId: string): unknown => ({ type: 'midi', action: 'play_pattern', patternId });
const loadPreset = (): unknown => ({ type: 'load_preset', presetId: 'preset.bass.round' });
const highlight = (): unknown => ({ type: 'presentation', action: 'highlight', elementId: 'filter.cutoff' });
const marker = (m: string): unknown => ({ type: 'capture_marker', marker: m });
const pedal = (down: boolean, channel?: number): unknown =>
  ({ type: 'midi', action: 'sustain_pedal', down, ...(channel === undefined ? {} : { channel }) });
const mod = (value: number, rampDurationMs?: number): unknown =>
  ({ type: 'midi', action: 'mod_wheel', value, ...(rampDurationMs === undefined ? {} : { rampDurationMs }) });
const program = (n: number): unknown => ({ type: 'midi', action: 'program_change', program: n });

interface Case { readonly file: DemoFile; readonly source: DemoFileSegment; readonly resolved: ResolvedSegment }

function resolve(actions: readonly unknown[], segment?: Record<string, unknown>, index = catalog): Case {
  const file = oneSegmentFile(actions, segment === undefined ? {} : { segment }) as unknown as DemoFile;
  const source = file.segments[0];
  if (source === undefined) throw new Error('oneSegmentFile gave no segment');
  return { file, source, resolved: resolveSegment(source, 0, index, release) };
}

/** The timeline findings of one segment; every finding's `value` is the member at its path (FR-042). */
function findingsOf(actions: readonly unknown[], segment?: Record<string, unknown>, index = catalog): readonly Finding[] {
  const { file, source, resolved } = resolve(actions, segment, index);
  const found = timelineFindings(resolved, source);
  for (const f of found) {
    const at = resolvePointer(file, f.path);
    expect(at.found, f.path).toBe(true);
    expect(f.value, f.path).toEqual(at.value);
  }
  return found;
}

const rules = (found: readonly Finding[]): string[] => found.map((f) => f.ruleId);
const at = (found: readonly Finding[], ruleId: string): string[] =>
  found.filter((f) => f.ruleId === ruleId).map((f) => f.path);

function facts(tailSamples?: string): PluginFacts {
  return {
    buses: { audioInputs: [], audioOutputs: [{ name: 'Main', channels: 2 }], eventInputs: 1 },
    ...(tailSamples === undefined ? {} : { tailSamples }),
  };
}

describe('releaseModel (DS4 "Sounding")', () => {
  it('no facts: releaseAllowanceMs, not from the plugin tail', () => {
    expect(releaseModel(DEFAULT_RUN_CONFIGURATION, undefined)).toEqual({ releaseMs: 2000, fromPluginTail: false });
    expect(releaseModel(DEFAULT_RUN_CONFIGURATION, facts())).toEqual({ releaseMs: 2000, fromPluginTail: false });
  });

  it('a finite tail converts with Math.ceil at the run rate (64870 samples at 48 kHz is 1352 ms, not 1351)', () => {
    expect(releaseModel(DEFAULT_RUN_CONFIGURATION, facts('64870'))).toEqual({ releaseMs: 1352, fromPluginTail: true });
  });

  it('kInfiniteTail and a value that is not an integer fall back to the allowance', () => {
    expect(releaseModel(DEFAULT_RUN_CONFIGURATION, facts('4294967295'))).toEqual({ releaseMs: 2000, fromPluginTail: false });
    expect(releaseModel(DEFAULT_RUN_CONFIGURATION, facts('abc'))).toEqual({ releaseMs: 2000, fromPluginTail: false });
  });
});

describe('the cursor (DS4)', () => {
  it('SC-005 (2) only wait advances: a 2000 ms ramp then a play_note puts the note at 0, not 2000', () => {
    const { resolved } = resolve([ramp('filter.cutoff', 0.9, 2000), note(60, 500), wait(3000)]);
    expect(resolved.notes.map((n) => n.onMs)).toEqual([0]);
    expect(resolved.actions.map((a) => a.atMs)).toEqual([0, 0, 0]);
    expect(resolved.durationMs).toBe(3000);
    expect(resolved.actions[0]?.endMs).toBe(2000);
    expect(resolved.actions[1]).toMatchObject({ type: 'midi', action: 'play_note', endMs: 500, timingClass: 'fixed' });
    expect(resolved.actions[2]).toMatchObject({ type: 'wait', timingClass: null });
    expect(resolved.actions[2]?.endMs).toBeUndefined();
  });

  it('SC-005 (4) event times are relative to the action: wait 1000, then timeMs 0 is at 1000', () => {
    const { resolved } = resolve([wait(1000), events([on(0, 60), off(500, 60)]), wait(2500)]);
    expect(resolved.notes).toEqual([
      { path: '/segments/0/actions/1/events/0', channel: 0, note: 60, onMs: 1000, offMs: 1500, soundsUntilMs: 3500 },
    ]);
    expect(resolved.actions[1]?.endMs).toBe(1500);
  });

  it('play_note and play_chord give one note per pitch; the action path; segment index in the path', () => {
    const source = resolve([chord([60, 64], 400), wait(2400)]).source;
    const resolved = resolveSegment(source, 2, catalog, release);
    expect(resolved.index).toBe(2);
    expect(resolved.notes.map((n) => [n.path, n.note, n.onMs, n.offMs])).toEqual([
      ['/segments/2/actions/0', 60, 0, 400],
      ['/segments/2/actions/0', 64, 0, 400],
    ]);
  });

  it('a pattern gives its events from the catalog; an unknown pattern gives no notes and no end', () => {
    const { resolved } = resolve([wait(100), pattern('pattern.low_pulse'), pattern('pattern.nope'), wait(3000)]);
    expect(resolved.notes.map((n) => [n.note, n.onMs, n.offMs])).toEqual([[36, 100, 500], [36, 600, 1000]]);
    expect(resolved.actions[1]?.endMs).toBe(1100);
    expect(resolved.actions[2]?.endMs).toBeUndefined();
  });

  it('copies the segment identity, the start time and the entry', () => {
    const { resolved } = resolve([wait(1000)], {
      startTimeMs: 5000, entry: { presetId: 'preset.pad.wide', parameters: [{ parameterId: 'filter.cutoff', value: 0.3 }] },
    });
    expect(resolved).toMatchObject({ index: 0, id: 'intro', startTimeMs: 5000, durationMs: 1000 });
    expect(resolved.entry).toEqual({ presetId: 'preset.pad.wide', parameters: [{ parameterId: 'filter.cutoff', value: 0.3 }] });
    expect(resolve([wait(1000)]).resolved.entry).toEqual({ parameters: [] });
  });
});

describe('contradictory_parameter (DS4 "Overlap", PD7)', () => {
  it('SC-005 (3) two overlapping ramps of one parameter are refused at the later one', () => {
    const found = findingsOf([ramp('filter.cutoff', 0.9, 2000), wait(1000), ramp('filter.cutoff', 0.1, 2000), wait(2000)]);
    expect(rules(found)).toEqual(['contradictory_parameter']);
    expect(at(found, 'contradictory_parameter')).toEqual(['/segments/0/actions/2']);
  });

  it('SC-005 (3) ramps of two parameters may overlap', () => {
    expect(findingsOf([ramp('filter.cutoff', 0.9, 2000), wait(1000), ramp('filter.resonance', 0.5, 2000), wait(2000)]))
      .toEqual([]);
  });

  it('a ramp may start on the millisecond the previous one ends', () => {
    expect(findingsOf([ramp('filter.cutoff', 0.9, 2000), wait(2000), ramp('filter.cutoff', 0.1, 1000), wait(1000)]))
      .toEqual([]);
  });

  it('an instant set inside a ramp of its parameter is refused at the set', () => {
    const found = findingsOf([ramp('filter.cutoff', 0.9, 2000), wait(1000), set('filter.cutoff', 0.3), wait(1000)]);
    expect(at(found, 'contradictory_parameter')).toEqual(['/segments/0/actions/2']);
  });

  it('at one cursor: set then ramp is the defined start, ramp then set is refused; a sweep counts as a ramp', () => {
    expect(findingsOf([set('filter.cutoff', 0.2), ramp('filter.cutoff', 0.9, 1000), wait(1000)])).toEqual([]);
    expect(at(findingsOf([ramp('filter.cutoff', 0.9, 1000), set('filter.cutoff', 0.2), wait(1000)]), 'contradictory_parameter'))
      .toEqual(['/segments/0/actions/1']);
    expect(at(findingsOf([sweep('filter.cutoff', 0.2, 0.8, 1000, 2), wait(500), ramp('filter.cutoff', 0.1, 500), wait(500)]),
      'contradictory_parameter')).toEqual(['/segments/0/actions/2']);
  });
});

describe('settle_too_short (DS8)', () => {
  it('SC-005 (5a) load_preset then a note 100 ms later is refused at the note', () => {
    const found = findingsOf([loadPreset(), wait(100), note(60, 100), wait(2200)]);
    expect(rules(found)).toEqual(['settle_too_short']);
    expect(at(found, 'settle_too_short')).toEqual(['/segments/0/actions/2']);
  });

  it('SC-005 (5b) the rule is a cursor difference: wait 300 is accepted, wait 299 is refused', () => {
    expect(findingsOf([loadPreset(), wait(300), note(60, 100), wait(2100)])).toEqual([]);
    expect(rules(findingsOf([loadPreset(), wait(299), note(60, 100), wait(2100)]))).toEqual(['settle_too_short']);
  });

  it('SC-005 (5c) a concurrent highlight directly after load_preset is exempt; the next fixed action is not', () => {
    expect(findingsOf([loadPreset(), highlight(), wait(300)])).toEqual([]);
    const found = findingsOf([loadPreset(), highlight(), marker('m'), note(60, 100), wait(2100)]);
    expect(at(found, 'settle_too_short')).toEqual(['/segments/0/actions/3']);
  });
});

describe('capture markers (DS10, PD7)', () => {
  it('SC-005 (7a) a marker during a sounding note is not holdable', () => {
    const { resolved } = resolve([note(60, 1000), wait(500), marker('mid'), wait(2500)]);
    expect(resolved.markers).toEqual([{ path: '/segments/0/actions/2', marker: 'mid', atMs: 500, holdable: false }]);
  });

  it('SC-005 (7b) sounding includes the release: 10 ms after the note-off no, 2000 and 2001 ms after yes', () => {
    const holdableAfter = (gapMs: number): boolean | undefined =>
      resolve([note(60, 1000), wait(1000 + gapMs), marker('m'), wait(100)]).resolved.markers[0]?.holdable;
    expect(holdableAfter(10)).toBe(false);
    expect(holdableAfter(2000)).toBe(true);
    expect(holdableAfter(2001)).toBe(true);
  });

  it('a running transition and a settling must-complete action make a marker not holdable', () => {
    expect(resolve([ramp('filter.cutoff', 0.9, 1000), wait(999), marker('m'), wait(1)]).resolved.markers[0]?.holdable)
      .toBe(false);
    expect(resolve([ramp('filter.cutoff', 0.9, 1000), wait(1000), marker('m')]).resolved.markers[0]?.holdable).toBe(true);
    expect(resolve([loadPreset(), wait(299), marker('m'), wait(1)]).resolved.markers[0]?.holdable).toBe(false);
    expect(resolve([loadPreset(), wait(300), marker('m')]).resolved.markers[0]?.holdable).toBe(true);
  });

  it('duplicate_marker names the second marker\'s /marker', () => {
    const found = findingsOf([marker('a'), wait(100), marker('b'), marker('a'), wait(100)]);
    expect(rules(found)).toEqual(['duplicate_marker']);
    expect(at(found, 'duplicate_marker')).toEqual(['/segments/0/actions/3/marker']);
    expect(found[0]?.value).toBe('a');
  });

  it('the 65th marker is a semantic-phase schema_violation allowing 0 to 64', () => {
    const markers = Array.from({ length: 65 }, (_, i) => marker(`m${String(i)}`));
    expect(findingsOf([...markers.slice(0, 64), wait(100)])).toEqual([]);
    const found = findingsOf([...markers, wait(100)]);
    expect(rules(found)).toEqual(['schema_violation']);
    const f = found[0];
    if (f === undefined) throw new Error('no finding');
    expect(f.path).toBe('/segments/0/actions/64');
    expect(f.allowed).toEqual({ min: 0, max: LIMITS.markersPerSegmentMax });
    // Semantic phase: it sorts after a schema-phase finding at a later pointer.
    const schemaPhase = finding('schema_violation', '/segments/0/actions/70', { allowed: { min: 0, max: 1 }, message: 'x' });
    expect(compareFindings(f, schemaPhase)).toBeGreaterThan(0);
  });
});

describe('known start values (DS6) and spans (PD6)', () => {
  const rampOf = (c: Case, parameterId = 'filter.cutoff') => {
    const t = c.resolved.transitions.find((x) => x.parameterId === parameterId && x.kind === 'ramp');
    if (t === undefined) throw new Error(`no ramp of ${parameterId}`);
    return t;
  };

  it('a ramp with no clear starts from the snapshot default', () => {
    const t = rampOf(resolve([ramp('filter.cutoff', 0.9, 1000), wait(1000)]));
    expect(t).toMatchObject({ kind: 'ramp', from: 0.5, to: 0.9, fromAtRunTime: false, startMs: 0, endMs: 1000, restsAt: 0.9 });
  });

  it('after load_preset with no set since, the ramp starts at run time with no from', () => {
    const c = resolve([loadPreset(), wait(300), ramp('filter.cutoff', 0.9, 1000), wait(1000)]);
    const t = rampOf(c);
    expect(t.fromAtRunTime).toBe(true);
    expect('from' in t).toBe(false);
    expect(c.resolved.clears).toEqual([{ path: '/segments/0/actions/0', atMs: 0, kind: 'load_preset' }]);
    expect(timelineFindings(c.resolved, c.source)).toEqual([]);
  });

  it('after an instant set of a non-automatable parameter likewise; an instant set of the ramped parameter gives a from', () => {
    const cleared = resolve([set('voice.mode', 1), wait(100), ramp('filter.cutoff', 0.9, 1000), wait(1000)]);
    expect(rampOf(cleared).fromAtRunTime).toBe(true);
    expect('from' in rampOf(cleared)).toBe(false);
    expect(cleared.resolved.clears).toEqual([{ path: '/segments/0/actions/0', atMs: 0, kind: 'non_automatable_set' }]);
    const reset = resolve([set('voice.mode', 1), wait(100), set('filter.cutoff', 0.4), ramp('filter.cutoff', 0.9, 1000), wait(1000)]);
    expect(rampOf(reset)).toMatchObject({ from: 0.4, fromAtRunTime: false });
    const afterPreset = resolve([loadPreset(), wait(300), set('filter.cutoff', 0.4), ramp('filter.cutoff', 0.9, 1000), wait(1000)]);
    expect(rampOf(afterPreset)).toMatchObject({ from: 0.4, fromAtRunTime: false });
  });

  it('the entry preset and an entry set of a non-automatable parameter clear too, in listed order', () => {
    const actions = [ramp('filter.cutoff', 0.9, 1000), wait(1000)];
    expect(rampOf(resolve(actions, { entry: { presetId: 'preset.bass.round' } })).fromAtRunTime).toBe(true);
    expect(rampOf(resolve(actions, { entry: { parameters: [{ parameterId: 'voice.mode', value: 1 }] } })).fromAtRunTime)
      .toBe(true);
    expect(rampOf(resolve(actions, { entry: { parameters: [{ parameterId: 'filter.cutoff', value: 0.3 }] } })))
      .toMatchObject({ from: 0.3, fromAtRunTime: false });
    expect(rampOf(resolve(actions, { entry: { parameters: [
      { parameterId: 'filter.cutoff', value: 0.3 }, { parameterId: 'voice.mode', value: 1 },
    ] } })).fromAtRunTime).toBe(true);
    expect(rampOf(resolve(actions, { entry: { parameters: [
      { parameterId: 'voice.mode', value: 1 }, { parameterId: 'filter.cutoff', value: 0.3 },
    ] } }))).toMatchObject({ from: 0.3, fromAtRunTime: false });
    expect(rampOf(resolve(actions, { entry: { presetId: 'preset.bass.round', parameters: [
      { parameterId: 'filter.cutoff', value: 0.3 },
    ] } }))).toMatchObject({ from: 0.3, fromAtRunTime: false });
  });

  it('an unknown parameter neither clears nor gets a known value', () => {
    const c = resolve([set('filter.nope', 0.1), ramp('filter.nope', 0.2, 100), wait(100), ramp('filter.cutoff', 0.9, 1000), wait(1000)]);
    expect(c.resolved.clears).toEqual([]);
    expect(rampOf(c, 'filter.nope').fromAtRunTime).toBe(true);
    expect(rampOf(c)).toMatchObject({ from: 0.5, fromAtRunTime: false });
  });

  it('span changes at each clearing action (PD6); the non-automatable set opens its span', () => {
    const { resolved } = resolve([
      ramp('filter.cutoff', 0.9, 500), wait(500), loadPreset(), wait(300), ramp('filter.resonance', 0.5, 500), wait(500),
      set('voice.mode', 1), set('filter.cutoff', 0.2), wait(100),
    ]);
    expect(resolved.transitions.map((t) => [t.path, t.kind, t.span])).toEqual([
      ['/segments/0/actions/0', 'ramp', 0],
      ['/segments/0/actions/4', 'ramp', 1],
      ['/segments/0/actions/6', 'immediate', 2],
      ['/segments/0/actions/7', 'immediate', 2],
    ]);
    expect(resolved.transitions[2]).toMatchObject({ startMs: 1300, endMs: 1300, value: 1, restsAt: 1 });
  });

  it('SC-021 sweep then ramp: the ramp starts where the sweep rests (to for 3 half-cycles, from for 2)', () => {
    const after = (halfCycles: number) => rampOf(resolve([
      sweep('filter.cutoff', 0.2, 0.8, 1000, halfCycles), wait(1000), ramp('filter.cutoff', 0.5, 1000), wait(1000),
    ]));
    expect(after(3)).toMatchObject({ from: 0.8, fromAtRunTime: false });
    expect(after(2)).toMatchObject({ from: 0.2, fromAtRunTime: false });
  });
});

describe('transition_crosses_state_change (DS6 window rule, PD7)', () => {
  it('PD7 set then ramp at one cursor: no finding, the ramp is run-time', () => {
    const c = resolve([set('voice.mode', 1), ramp('filter.cutoff', 0.9, 1000), wait(1000)]);
    expect(timelineFindings(c.resolved, c.source)).toEqual([]);
    expect(c.resolved.transitions[1]?.fromAtRunTime).toBe(true);
  });

  it('PD7 ramp then set at one cursor: refused at the set', () => {
    const found = findingsOf([ramp('filter.cutoff', 0.9, 1000), set('voice.mode', 1), wait(1000)]);
    expect(rules(found)).toEqual(['transition_crosses_state_change']);
    expect(at(found, 'transition_crosses_state_change')).toEqual(['/segments/0/actions/1']);
  });

  it('a load_preset inside a running ramp is refused at the load; one where the ramp ends is not', () => {
    const found = findingsOf([ramp('filter.cutoff', 0.9, 1000), wait(500), loadPreset(), wait(500)]);
    expect(at(found, 'transition_crosses_state_change')).toEqual(['/segments/0/actions/2']);
    expect(findingsOf([ramp('filter.cutoff', 0.9, 1000), wait(1000), loadPreset(), wait(300)])).toEqual([]);
  });
});

describe('the segment end (DS4 "Duration", Q4)', () => {
  it('segment_not_ended: the release outlasts the final cursor (allowance 2000)', () => {
    const found = findingsOf([note(60, 1000), wait(2999)]);
    expect(rules(found)).toEqual(['segment_not_ended']);
    expect(at(found, 'segment_not_ended')).toEqual(['/segments/0/actions/0']);
    expect(findingsOf([note(60, 1000), wait(3000)])).toEqual([]);
  });

  it('note_past_segment_end: the note-off is after the final cursor (a play_events note names its event)', () => {
    expect(at(findingsOf([note(60, 1000), wait(999)]), 'note_past_segment_end')).toEqual(['/segments/0/actions/0']);
    expect(at(findingsOf([events([on(0, 60), off(1000, 60)]), wait(999)]), 'note_past_segment_end'))
      .toEqual(['/segments/0/actions/0/events/0']);
  });

  it('transition_past_segment_end: a ramp ends after the final cursor', () => {
    const found = findingsOf([ramp('filter.cutoff', 0.9, 1000), wait(999)]);
    expect(rules(found)).toEqual(['transition_past_segment_end']);
    expect(at(found, 'transition_past_segment_end')).toEqual(['/segments/0/actions/0']);
  });
});

describe('note_retriggered (PD7)', () => {
  it('a note-on of a held note is refused at the later note', () => {
    const found = findingsOf([note(60, 1000), wait(500), note(60, 500), wait(3000)]);
    expect(rules(found)).toEqual(['note_retriggered']);
    expect(at(found, 'note_retriggered')).toEqual(['/segments/0/actions/2']);
  });

  it('a note-on at the earlier note\'s off is allowed; inside play_events the event is named', () => {
    expect(findingsOf([events([on(0, 60), off(500, 60), on(500, 60), off(900, 60)]), wait(2900)])).toEqual([]);
    const found = findingsOf([events([on(0, 60), on(100, 60), off(500, 60)]), wait(2500)]);
    expect(at(found, 'note_retriggered')).toEqual(['/segments/0/actions/0/events/1']);
  });
});

// Phase 25 (specs/krate-demo-phase25/plan.md sections 3.11 and 3.12): all times with the release of 2000 ms.
describe('controllers and the pedal in the resolver', () => {
  const ALL_CHANNELS = Array.from({ length: 16 }, (_, c) => c);
  const cc = (timeMs: number, controller: number, value: number, channel = 0): unknown =>
    ({ timeMs, type: 'controlChange', channel, controller, value });
  const bendEvent = (timeMs: number, value: number): unknown => ({ timeMs, type: 'pitchBend', channel: 0, value });
  const pedalEntry = (target: number, channels: readonly number[]) =>
    ({ type: 'controlChange' as const, controller: 64, name: `Pedal ${String(target)}`, channels: [...channels], default: 0, target });
  /** Two pedals that share nothing: one listens on channel 0, the other on channel 1. */
  const twoPedals = indexCatalog({
    ...exampleSnapshot(), midi: { controllers: [pedalEntry(1, [0]), pedalEntry(2, [1])], programs: [] },
  });

  /** When the only note of the segment is silent. */
  const soundsUntil = (actions: readonly unknown[], index = catalog): number | undefined => {
    const { notes } = resolve(actions, undefined, index).resolved;
    expect(notes).toHaveLength(1);
    return notes[0]?.soundsUntilMs;
  };

  it('SC-010 a note-off at 1000 under a pedal released at 3000 sounds until 5000; the end at 4999 is refused, 5000 not', () => {
    const held = (restMs: number): readonly unknown[] => [pedal(true), note(60, 1000), wait(3000), pedal(false), wait(restMs)];
    expect(soundsUntil(held(2000))).toBe(5000);
    expect(findingsOf(held(2000))).toEqual([]);
    const found = findingsOf(held(1999));
    expect(rules(found)).toEqual(['segment_not_ended']);
    expect(at(found, 'segment_not_ended')).toEqual(['/segments/0/actions/1']);
    expect(found[0]?.message).toContain('held by the pedal until 3000 ms and sounds until 5000 ms');
    expect(found[0]?.fixHint).toContain('Lift the pedal earlier');
  });

  it('SC-010 the pedal on channel 1 holds a note of channel 0 when both have one target, and not with two targets', () => {
    const actions = [pedal(true, 1), note(60, 1000), wait(3000), pedal(false, 1), wait(2000)];
    expect(soundsUntil(actions)).toBe(5000);
    expect(soundsUntil(actions, twoPedals)).toBe(3000);
    expect(findingsOf(actions, undefined, twoPedals)).toEqual([]);
    // Its own pedal does hold it there.
    expect(soundsUntil([pedal(true, 0), note(60, 1000), wait(3000), pedal(false, 0), wait(2000)], twoPedals)).toBe(5000);
  });

  it('SC-010 a note-off at the moment the pedal goes down is held; one millisecond earlier it is not', () => {
    const pressedAt = (ms: number): readonly unknown[] =>
      [note(60, 1000), wait(ms), pedal(true), wait(3000 - ms), pedal(false), wait(2000)];
    expect(soundsUntil(pressedAt(1000))).toBe(5000);
    expect(soundsUntil(pressedAt(1001))).toBe(3000);
  });

  it('SC-010 a pedal lifted and pressed again at 3000, in either file order, holds until the next lift plus the release', () => {
    for (const group of [[pedal(false), pedal(true)], [pedal(true), pedal(false)]]) {
      const actions = [pedal(true), note(60, 1000), wait(3000), ...group, wait(1000), pedal(false), wait(2000)];
      expect(soundsUntil(actions)).toBe(6000);
      expect(findingsOf(actions)).toEqual([]);
    }
  });

  it('SC-010 pressed and then lifted at 3000 as the last movements: the later of the segment\'s end and 5000', () => {
    const actions = (restMs: number): readonly unknown[] =>
      [pedal(true), note(60, 1000), wait(3000), pedal(true), pedal(false), wait(restMs)];
    expect(soundsUntil(actions(3000))).toBe(6000);
    expect(findingsOf(actions(3000))).toEqual([]);
    expect(soundsUntil(actions(1000))).toBe(5000);
    expect(rules(findingsOf(actions(1000)))).toEqual(['segment_not_ended']);
    // No marker after the note-on is holdable: the note sounds to the end.
    const marked = [pedal(true), note(60, 1000), marker('a'), wait(3000), pedal(true), pedal(false), marker('b'), wait(2999),
      marker('c'), wait(1)];
    expect(resolve(marked).resolved.markers.map((m) => [m.atMs, m.holdable])).toEqual([[0, false], [3000, false], [5999, false]]);
  });

  it('SC-010 lifted and then pressed at 3000 as the last movements: only pedal_not_released, at the press', () => {
    for (const restMs of [3000, 1000]) {
      const actions = [pedal(true), note(60, 1000), wait(3000), pedal(false), pedal(true), wait(restMs)];
      expect(soundsUntil(actions)).toBe(3000 + restMs);
      const found = findingsOf(actions);
      expect(rules(found)).toEqual(['pedal_not_released']);
      expect(at(found, 'pedal_not_released')).toEqual(['/segments/0/actions/4']);
    }
  });

  it('SC-010 a pedal that never goes up holds to the segment\'s end and gives no segment_not_ended', () => {
    const actions = [pedal(true), note(60, 1000), wait(1500)];
    expect(soundsUntil(actions)).toBe(1500);
    expect(rules(findingsOf(actions))).toEqual(['pedal_not_released']);
  });

  it('SC-010 no marker is holdable before the held note is silent, in a controller ramp, or in settleMs after a program', () => {
    const holdable = (actions: readonly unknown[]): boolean | undefined => resolve(actions).resolved.markers[0]?.holdable;
    const held = (gapMs: number): readonly unknown[] =>
      [pedal(true), note(60, 1000), wait(3000), pedal(false), wait(gapMs), marker('m'), wait(100)];
    expect([held(0), held(1999), held(2000)].map(holdable)).toEqual([false, false, true]);
    const ramped = (ms: number): readonly unknown[] => [mod(90, 1000), wait(ms), marker('m'), wait(1000)];
    // At 1000 the wheel rests at 90, away from its default: that blocks nothing (FR-039).
    expect([ramped(0), ramped(999), ramped(1000)].map(holdable)).toEqual([false, false, true]);
    const programmed = (ms: number): readonly unknown[] => [program(3), wait(ms), marker('m'), wait(1000)];
    expect([programmed(0), programmed(299), programmed(300)].map(holdable)).toEqual([false, false, true]);
  });

  it('FR-031 collects the six spellings in time order, each with the value it starts from', () => {
    const { resolved } = resolve([
      events([bendEvent(0, 9000), cc(700, 1, 20, 3), cc(1500, 64, 0)]),
      wait(500), mod(90, 100), wait(500),
      { type: 'midi', action: 'pitch_bend', value: 8192, rampDurationMs: 200, channel: 2 },
      { type: 'midi', action: 'aftertouch', value: 5 },
      { type: 'midi', action: 'control_change', controller: 1, value: 0 },
      pedal(true), wait(1000),
    ]);
    expect(resolved.controllers.map((c) => [c.path.slice('/segments/0/actions/'.length), c.type, c.controller, c.channel,
      c.startMs, c.endMs, c.from, c.to])).toEqual([
      ['0/events/0', 'pitchBend', undefined, 0, 0, 0, 8192, 9000],
      ['2', 'controlChange', 1, 0, 500, 600, 0, 90],
      ['0/events/1', 'controlChange', 1, 3, 700, 700, 90, 20],
      ['4', 'pitchBend', undefined, 2, 1000, 1200, 9000, 8192],
      ['5', 'channelPressure', undefined, 0, 1000, 1000, 0, 5],
      ['6', 'controlChange', 1, 0, 1000, 1000, 20, 0],
      ['7', 'controlChange', 64, 0, 1000, 1000, 0, 127],
      ['0/events/2', 'controlChange', 64, 0, 1500, 1500, 127, 0],
    ]);
    expect(resolved.actions.map((a) => a.endMs)).toEqual([1500, undefined, 600, undefined, 1200, undefined, undefined, undefined, undefined]);
  });

  it('FR-031 a load_preset and a program_change put the start values back; a non-automatable set does not', () => {
    const fromAfter = (clear: unknown): number | undefined =>
      resolve([mod(90), wait(300), clear, wait(300), mod(0, 100), wait(100)]).resolved.controllers[1]?.from;
    expect([loadPreset(), program(1), set('voice.mode', 1)].map(fromAfter)).toEqual([0, 0, 90]);
  });

  it('leaves out a controller the plugin does not listen to and one that moves a catalog parameter', () => {
    const control = (controller: number): unknown => ({ type: 'midi', action: 'control_change', controller, value: 9 });
    expect(resolve([control(3), control(74), events([cc(0, 3, 9), cc(0, 74, 9)]), wait(1000)]).resolved.controllers).toEqual([]);
    const old = exampleSnapshot();
    delete (old as { midi?: unknown }).midi;
    expect(resolve([pedal(true), mod(9), program(1), wait(1000)], undefined, indexCatalog(old)).resolved.controllers).toEqual([]);
  });

  it('FR-037 a program_change opens a span and clears the known values, like a load_preset', () => {
    const { resolved } = resolve([
      set('filter.cutoff', 0.2), wait(300), program(5), wait(300), ramp('filter.cutoff', 0.9, 100), wait(100),
    ]);
    expect(resolved.clears).toEqual([{ path: '/segments/0/actions/2', atMs: 300, kind: 'program_change' }]);
    expect(resolved.transitions.map((t) => [t.span, t.fromAtRunTime])).toEqual([[0, false], [1, true]]);
  });

  it('FR-037 a program parameter in the catalog is known after a program_change', () => {
    const index = indexCatalog({
      ...exampleSnapshot(),
      midi: { controllers: [], programs: [{ channels: ALL_CHANNELS, count: 8, parameterId: 'filter.cutoff' }] },
    });
    const { resolved } = resolve([
      program(5), wait(300), ramp('filter.cutoff', 0.9, 100), ramp('filter.resonance', 0.5, 100), wait(100),
    ], undefined, index);
    expect(resolved.transitions[0]).toMatchObject({ parameterId: 'filter.cutoff', from: 5 / 7, fromAtRunTime: false });
    expect(resolved.transitions[1]).toMatchObject({ parameterId: 'filter.resonance', fromAtRunTime: true });
    expect(resolved.transitions[1]).not.toHaveProperty('from');
  });
});

// The compile points (tasks.md T059): SC-005 (1) and (6) and the compile half of PD7 set then ramp, on files that are
// validated, written to a temp directory and compiled.
describe('compiled timeline points (T059)', () => {
  const tmp = useTempDir('krate-demo-p7-timeline-');

  async function compiledOf(doc: unknown): Promise<CompiledDemo> {
    const bytes = demoBytes(doc);
    const result = validateDemo(bytes, exampleContext());
    expect(result.report.findings.filter((f) => f.severity === 'error')).toEqual([]);
    if (result.validated === undefined) throw new Error('not issued');
    const demoFilePath = path.join(tmp.path, 'demo.json');
    fs.writeFileSync(demoFilePath, bytes);
    return compile(result.validated, { demoFilePath, sampleRate: 48000, blockSize: 256 });
  }

  /** `oneSegmentFile` plus a second segment `outro` at `startTimeMs` with its narration entry. */
  function twoSegmentFile(first: readonly unknown[], second: readonly unknown[], startTimeMs: number, targetDurationMs: number): unknown {
    const file = oneSegmentFile(first, { targetDurationMs }) as { segments: unknown[]; narration: unknown[] };
    return {
      ...file,
      segments: [...file.segments, {
        id: 'outro', title: 'Outro', purpose: 'Show the resonance.', documentationReferences: [{ catalog: 'filter.resonance' }],
        startTimeMs, actions: [...second], narrationSegmentId: 'outro_voice',
      }],
      narration: [...file.narration, {
        id: 'outro_voice', demoSegmentId: 'outro', text: 'This is the resonance.', estimatedDurationMs: 1000,
        references: [{ catalog: 'filter.resonance' }],
      }],
    };
  }

  it('SC-005 (1) timestamps are segment-relative: a segment at startTimeMs 30000 compiles its first note to sample 0, not 1440000', async () => {
    const compiled = await compiledOf(twoSegmentFile(
      [note(60, 500), wait(3000)], [note(64, 500), wait(3000)], 30000, 33000,
    ));
    const outro = compiled.segments[1];
    expect(outro).toMatchObject({ id: 'outro', index: 1, startTimeMs: 30000, durationMs: 3000 });
    expect(outro?.midi[0]).toMatchObject({ kind: 'note', atMs: 0, note: 64 });
    expect(outro?.dry.notes[0]).toEqual({ sample: 0, kind: 'noteOn', channel: 0, note: 64, velocity: 100 });
    expect(outro?.dry.notes[0]?.sample).not.toBe(1440000);
    expect(outro?.durationSamples).toBe(144000);
  });

  it('SC-005 (6) failed actions: the segment stops at the failure, later segments run in full', async () => {
    const compiled = await compiledOf(twoSegmentFile(
      [set('filter.cutoff', 0.3), wait(100), note(60, 500), ramp('filter.cutoff', 0.8, 500), wait(3000), marker('end')],
      [note(64, 500), wait(3000)], 5000, 8000,
    ));
    expect(compiled.segments.map((s) => s.actionCount)).toEqual([6, 2]);
    const outcome = failureOutcome(compiled, ['/segments/0/actions/3']);
    expect(outcome.status).toBe('failed');
    expect(outcome.segments).toEqual([
      { id: 'intro', runs: true, failedActionIndex: 3, notRunActionIndices: [4, 5], recordingUsable: false },
      { id: 'outro', runs: true, notRunActionIndices: [], recordingUsable: true },
    ]);
    expect(outcome.cleanup).toEqual({ releaseNotes: true, resetPresentationState: true });
    expect(outcome.findings.map((f) => [f.ruleId, f.severity, f.path])).toEqual([['action_failed', 'error', '/segments/0/actions/3']]);
  });

  it('PD7 set then ramp at one cursor, compile half: the ramp has no from and fromAtRunTime true', async () => {
    const compiled = await compiledOf(oneSegmentFile([set('voice.mode', 1), ramp('filter.cutoff', 0.9, 1000), note(60, 1000), wait(3000)]));
    const t = compiled.segments[0]?.transitions[1];
    expect(t).toEqual({
      kind: 'ramp', parameter: 'filter.cutoff', to: 0.9, durationMs: 1000, atMs: 0, fromAtRunTime: true,
      path: '/segments/0/actions/1',
    });
    expect(t !== undefined && 'from' in t).toBe(false);
  });
});
