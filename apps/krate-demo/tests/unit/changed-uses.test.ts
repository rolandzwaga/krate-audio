// Which segments of a demo file use which changed entries (specs/krate-demo-phase22/plan.md section 3.5; FR-024, FR-026,
// FR-034; SC-012's uses and pointers, whose verdicts are catalog-diff-cli.test.ts's). The change lines are written out
// here, never made by the diff; the old snapshot is example_synth's.

import { describe, expect, it } from 'vitest';

import { changedDefaults, changedUses, isProse } from '../../src/metadata/changed-uses.ts';
import type { ChangedUse } from '../../src/metadata/changed-uses.ts';
import type { ChangeEntity, ChangeLine } from '../../src/metadata/diff.ts';
import type { SnapshotMidi } from '../../src/metadata/types.ts';
import { canonicalJson } from '../../src/project/canonical.ts';
import type { DemoFile, DemoFileAction, DemoFileSegment, NarrationEntry } from '../../src/validator/types.ts';
import { exampleSnapshot } from '../helpers/demo-files.ts';

const OLD = exampleSnapshot();
const SAW = 2 / 3;

type SegmentPart = Partial<Omit<DemoFileSegment, 'id'>>;

/** One segment per part, `segment_0`, `segment_1` and so on, its members in the part's order; one narration entry each. */
function demo(parts: readonly SegmentPart[], narration: readonly Partial<NarrationEntry>[] = []): DemoFile {
  return {
    schemaVersion: 1, pluginId: 'example_synth', pluginVersion: '1.0.0.0', title: 'Uses', targetDurationMs: 1000,
    segments: parts.map((part, i) => ({
      id: `segment_${String(i)}`, title: 'Title', purpose: 'Purpose', documentationReferences: [], startTimeMs: i * 1000,
      narrationSegmentId: `narration_${String(i)}`, ...part, actions: part.actions ?? [],
    })),
    narration: parts.map((_, i) => ({
      id: `narration_${String(i)}`, demoSegmentId: `segment_${String(i)}`, text: 'Text.', estimatedDurationMs: 500,
      ...narration[i],
    })),
  };
}

/** A file whose second segment does `action` after a wait, so that no index is 0 by accident. */
const doing = (action: DemoFileAction): DemoFile => demo([{}, { actions: [{ type: 'wait', durationMs: 10 }, action] }]);

const uses = (file: DemoFile, ...lines: readonly ChangeLine[]): readonly ChangedUse[] => changedUses(file, lines, OLD);
const at = (file: DemoFile, ...lines: readonly ChangeLine[]): readonly string[] => uses(file, ...lines).map((u) => u.pointer);

const setWave = (value: number): DemoFileAction => ({ type: 'set_parameter', parameterId: 'osc.wave', value });

type Controller = SnapshotMidi['controllers'][number];
type Programs = SnapshotMidi['programs'][number];

/** The `midi` line of a new plugin whose entries are `change` of the old ones; undefined takes an entry away. */
function midiLine(member: 'controllers' | 'programs', change: (midi: SnapshotMidi) => readonly unknown[]): ChangeLine {
  if (OLD.midi === undefined) throw new Error('the example snapshot has no midi member');
  return { entity: 'midi', change: 'changed', member, from: canonicalJson(OLD.midi[member]), to: canonicalJson(change(OLD.midi)) };
}
const controllers = (change: (c: Controller) => Controller | undefined): ChangeLine =>
  midiLine('controllers', (midi) => midi.controllers.flatMap((c) => change(c) ?? []));
const programs = (change: (p: Programs) => Programs | undefined): ChangeLine =>
  midiLine('programs', (midi) => midi.programs.flatMap((p) => change(p) ?? []));

const cutoffDefault: ChangeLine = {
  entity: 'parameter', change: 'changed', id: 'filter.cutoff', member: 'default', from: '0.5', to: '0.6',
};
const sawRenamed: ChangeLine = { entity: 'value', change: 'renamed', id: 'osc.wave', name: 'Saw', from: 'Saw', to: 'Ramp' };
const sawMoved: ChangeLine = { entity: 'value', change: 'changed', id: 'osc.wave', name: 'Saw', from: String(SAW), to: '0.75' };
const roundHash: ChangeLine = {
  entity: 'preset', change: 'changed', id: 'preset.bass.round', member: 'file hash', from: 'a'.repeat(64), to: 'b'.repeat(64),
};
const bendDefault = controllers((c) => (c.type === 'pitchBend' ? { ...c, default: 0 } : c));

describe('SC-012 the uses of a changed entry, one case per row', () => {
  const pitchBend: DemoFileAction = { type: 'midi', action: 'pitch_bend', value: 9000 };
  const entryWave = (value: number): DemoFile =>
    demo([{}, { entry: { parameters: [{ parameterId: 'filter.cutoff', value: 0.1 }, { parameterId: 'osc.wave', value }] } }]);
  const triangleTaken: ChangeLine = {
    entity: 'value', change: 'changed', id: 'osc.wave', name: 'Triangle', from: '0.3333333333333333', to: String(SAW),
  };
  const sawTaken: ChangeLine = { ...sawMoved, to: '0.3333333333333333' };
  const events: ChangeLine = { entity: 'pattern', change: 'changed', id: 'pattern.low_pulse', member: 'events' };
  const texts: ChangeLine = { ...events, member: 'texts' };
  const pattern: DemoFileAction = { type: 'midi', action: 'play_pattern', patternId: 'pattern.low_pulse' };
  const label: ChangeLine = {
    entity: 'element', change: 'renamed', id: 'env.envelope_panel', member: 'label', from: '"Env"', to: '"Envelope"',
  };

  const rows: readonly (readonly [string, DemoFile, readonly ChangeLine[], readonly Omit<ChangedUse, 'segmentId'>[]])[] = [
    ['another default, set_parameter', doing({ type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.2 }), [cutoffDefault],
      [{ pointer: '/segments/1/actions/1/parameterId', line: cutoffDefault, weight: 'change' }]],
    ['another default, a file that does not name it', doing(setWave(SAW)), [cutoffDefault], []],
    ['a value renamed', doing(setWave(SAW)), [sawRenamed],
      [{ pointer: '/segments/1/actions/1/value', line: sawRenamed, weight: 'change' }]],
    ['a value moved', doing(setWave(SAW)), [sawMoved],
      [{ pointer: '/segments/1/actions/1/value', line: sawMoved, weight: 'change' }]],
    ['two values with exchanged numbers, entry', entryWave(SAW), [triangleTaken, sawTaken],
      [{ pointer: '/segments/1/entry/parameters/1/value', line: sawTaken, weight: 'change' }]],
    ['another value of the same parameter renamed', doing(setWave(0)), [sawRenamed], []],
    ['a preset with another file hash, load_preset', doing({ type: 'load_preset', presetId: 'preset.bass.round' }), [roundHash],
      [{ pointer: '/segments/1/actions/1/presetId', line: roundHash, weight: 'change' }]],
    ['the same, entry', demo([{}, { entry: { presetId: 'preset.bass.round' } }]), [roundHash],
      [{ pointer: '/segments/1/entry/presetId', line: roundHash, weight: 'change' }]],
    ['a pattern with other events', doing(pattern), [events],
      [{ pointer: '/segments/1/actions/1/patternId', line: events, weight: 'change' }]],
    ['a pattern with other texts only', doing(pattern), [texts],
      [{ pointer: '/segments/1/actions/1/patternId', line: texts, weight: 'to_read' }]],
    ['an element with another label', doing({ type: 'presentation', action: 'highlight', elementId: 'env.envelope_panel' }), [label],
      [{ pointer: '/segments/1/actions/1/elementId', line: label, weight: 'change' }]],
    ['the same, a panel of entry', demo([{}, { entry: { panels: [{ elementId: 'env.envelope_panel', expanded: true }] } }]), [label],
      [{ pointer: '/segments/1/entry/panels/0/elementId', line: label, weight: 'change' }]],
    ['a controller with another default, pitch_bend', doing(pitchBend), [bendDefault],
      [{ pointer: '/segments/1/actions/1', line: bendDefault, weight: 'change' }]],
    ['the same, an event of play_events',
      doing({ type: 'midi', action: 'play_events', events: [
        { timeMs: 0, type: 'noteOn', note: 60, velocity: 100 }, { timeMs: 5, type: 'controlChange', controller: 1, value: 3 },
        { timeMs: 10, type: 'pitchBend', value: 9000 }, { timeMs: 20, type: 'noteOff', note: 60 }] }), [bendDefault],
      [{ pointer: '/segments/1/actions/1/events/2', line: bendDefault, weight: 'change' }]],
  ];
  it.each(rows)('%s', (_, file, lines, expected) => {
    expect(uses(file, ...lines)).toEqual(expected.map((use) => ({ segmentId: 'segment_1', ...use })));
  });

  it("another controller's default, and every target number", () => {
    const line = controllers((c) => ({ ...c, target: c.target + 1, default: c.controller === 1 ? 5 : c.default }));
    expect(uses(doing(pitchBend), line)).toEqual([]);
    expect(at(doing({ type: 'midi', action: 'mod_wheel', value: 9 }), line)).toEqual(['/segments/1/actions/1']);
  });

  it('a covered relation changed (R7)', () => {
    const covered: ChangeLine = { entity: 'covered', change: 'changed', id: 'env.envelope_panel' };
    const file = demo([{
      entry: { panels: [{ elementId: 'env.envelope_panel', expanded: true }] },
      actions: [{ type: 'presentation', action: 'open', elementId: 'env.envelope_panel' }],
    }]);
    expect(uses(file, covered)).toEqual([]);
  });
});

describe('FR-024 what counts as a use', () => {
  it('a ramp and a sweep name the parameter', () => {
    const file = demo([{ actions: [
      { type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.2, rampDurationMs: 10 },
      { type: 'sweep_parameter', parameterId: 'filter.cutoff', from: 0, to: 1, durationMs: 100, halfCycles: 1 }] }]);
    expect(at(file, cutoffDefault)).toEqual(['/segments/0/actions/0/parameterId', '/segments/0/actions/1/parameterId']);
  });

  it('a value counts at a difference of 1e-6 and not at 2e-6', () => {
    const sine: ChangeLine = { entity: 'value', change: 'removed', id: 'osc.wave', name: 'Sine' };
    expect(at(doing(setWave(1e-6)), sine)).toEqual(['/segments/1/actions/1/value']);
    expect(at(doing(setWave(2e-6)), sine)).toEqual([]);
  });

  it("a ramp, a sweep and another parameter's number are no use of a value", () => {
    const file = demo([{ actions: [
      { type: 'set_parameter', parameterId: 'osc.wave', value: SAW, rampDurationMs: 10 },
      { type: 'sweep_parameter', parameterId: 'osc.wave', from: SAW, to: SAW, durationMs: 100, halfCycles: 1 },
      { type: 'set_parameter', parameterId: 'filter.cutoff', value: SAW }] }]);
    expect(at(file, sawRenamed)).toEqual([]);
  });

  it('an added entry has no use', () => {
    const file = demo([{ entry: { presetId: 'preset.bass.round', pageId: 'page.main' }, actions: [setWave(SAW)] }]);
    expect(at(file,
      { entity: 'parameter', change: 'added', id: 'osc.wave' }, { entity: 'preset', change: 'added', id: 'preset.bass.round' },
      { entity: 'page', change: 'added', id: 'page.main' },
      { entity: 'value', change: 'added', id: 'osc.wave', name: 'Saw', to: String(SAW) })).toEqual([]);
  });

  it('a renamed parameter is found by its old and by its new ID, with its other lines and its values', () => {
    // The old snapshot has osc.wave; the new plugin calls it osc.shape.
    const lines: readonly ChangeLine[] = [
      { entity: 'parameter', change: 'renamed', id: 'osc.shape', member: 'semantic ID', from: '"osc.wave"', to: '"osc.shape"' },
      { entity: 'parameter', change: 'changed', id: 'osc.shape', member: 'default', from: '0', to: '1' },
      { ...sawMoved, id: 'osc.shape' },
    ];
    const expected = ['/segments/1/actions/1/parameterId', '/segments/1/actions/1/parameterId', '/segments/1/actions/1/value'];
    expect(at(doing(setWave(SAW)), ...lines)).toEqual(expected);
    expect(at(doing({ type: 'set_parameter', parameterId: 'osc.shape', value: SAW }), ...lines)).toEqual(expected);
  });

  it('a renamed plugin preset is found by its old and by its new ID', () => {
    const line: ChangeLine = {
      entity: 'preset', change: 'renamed', id: 'preset.bass.soft', member: 'ID', from: 'preset.bass.round', to: 'preset.bass.soft',
    };
    for (const presetId of ['preset.bass.round', 'preset.bass.soft']) {
      expect(uses(doing({ type: 'load_preset', presetId }), line)).toEqual([
        { segmentId: 'segment_1', pointer: '/segments/1/actions/1/presetId', line, weight: 'change' }]);
    }
    expect(at(doing({ type: 'load_preset', presetId: 'preset.pad.wide' }), line)).toEqual([]);
  });

  it('a removed parameter whose ID another one took over is not matched by the old ID of that other one', () => {
    const removed: ChangeLine = { entity: 'parameter', change: 'removed', id: 'filter.cutoff' };
    const taken: ChangeLine = {
      entity: 'parameter', change: 'renamed', id: 'filter.cutoff', member: 'semantic ID', from: '"amp.level"', to: '"filter.cutoff"',
    };
    const file = doing({ type: 'set_parameter', parameterId: 'amp.level', value: 0.5 });
    expect(uses(file, removed, taken).map((u) => u.line)).toEqual([taken]);
  });
});

describe('Phase 25 FR-041 the uses of a midi line', () => {
  const every: readonly (readonly [string, DemoFileAction, (c: Controller) => boolean])[] = [
    ['mod_wheel', { type: 'midi', action: 'mod_wheel', value: 1 }, (c) => c.controller === 1],
    ['sustain_pedal', { type: 'midi', action: 'sustain_pedal', down: true }, (c) => c.controller === 64],
    ['aftertouch', { type: 'midi', action: 'aftertouch', value: 1 }, (c) => c.type === 'channelPressure'],
    ['control_change', { type: 'midi', action: 'control_change', controller: 74, value: 1 }, (c) => c.controller === 74],
  ];
  it.each(every)('%s: gone, or another name, default or parameterId', (_, action, own) => {
    const changes: readonly ((c: Controller) => Controller | undefined)[] = [
      () => undefined, (c) => ({ ...c, name: 'Other' }), (c) => ({ ...c, default: c.default + 1 }),
      (c) => ({ ...c, parameterId: 'amp.level' }),
    ];
    for (const change of changes) {
      expect(at(doing(action), controllers((c) => (own(c) ? change(c) : c)))).toEqual(['/segments/1/actions/1']);
      expect(at(doing(action), controllers((c) => (own(c) ? c : change(c))))).toEqual([]);
    }
  });

  it('only the channel of the action counts; none is channel 0', () => {
    const line = controllers((c) => ({ ...c, channels: c.channels.filter((n) => n !== 3) }));
    expect(at(doing({ type: 'midi', action: 'pitch_bend', value: 0 }), line)).toEqual([]);
    expect(at(doing({ type: 'midi', action: 'pitch_bend', value: 0, channel: 3 }), line)).toEqual(['/segments/1/actions/1']);
  });

  it('a program_change: its channel is gone, or it has another count or parameterId', () => {
    const file = doing({ type: 'midi', action: 'program_change', program: 2 });
    expect(at(file, programs(() => undefined))).toEqual(['/segments/1/actions/1']);
    expect(at(file, programs((p) => ({ ...p, count: 4 })))).toEqual(['/segments/1/actions/1']);
    expect(at(file, programs((p) => ({ ...p, parameterId: 'voice.mode' })))).toEqual(['/segments/1/actions/1']);
    expect(at(file, programs((p) => ({ ...p, channels: [0] })))).toEqual([]);
    expect(at(file, bendDefault)).toEqual([]);
    expect(at(doing({ type: 'midi', action: 'pitch_bend', value: 0 }), programs(() => undefined))).toEqual([]);
  });

  it('an added list affects nothing; a new snapshot without a list takes every entry away', () => {
    const file = doing({ type: 'midi', action: 'pitch_bend', value: 0 });
    expect(at(file, { ...bendDefault, change: 'added', from: 'none' })).toEqual([]);
    expect(at(file, { ...bendDefault, to: 'none' })).toEqual(['/segments/1/actions/1']);
  });

  it('a controller the old plugin did not listen to is not affected', () => {
    const file = doing({ type: 'midi', action: 'control_change', controller: 20, value: 0 });
    expect(at(file, controllers((c) => (c.controller === 74 ? { ...c, controller: 20 } : c)))).toEqual([]);
  });
});

describe('FR-034 prose is listed to read', () => {
  const page: ChangeLine = { entity: 'page', change: 'changed', id: 'page.filter' };
  const feature: ChangeLine = { entity: 'feature', change: 'changed', id: 'feature.filter' };
  const hint: ChangeLine = { entity: 'hint', change: 'removed', id: 'hint.filter_sweep' };
  const description: ChangeLine = {
    entity: 'parameter', change: 'changed', id: 'filter.cutoff', member: 'description', from: '"a"', to: '"b"',
  };

  it('pageId, featureIds and references with a catalog member', () => {
    const file = demo([{
      documentationReferences: [{ manual: 'page.filter' }, { catalog: 'feature.filter' }],
      featureIds: ['feature.oscillator', 'feature.filter'], entry: { pageId: 'page.filter' },
      actions: [{ type: 'select_page', pageId: 'page.filter' }],
    }], [{ references: [{ catalog: 'hint.filter_sweep' }, { catalog: 'filter.cutoff' }] }]);
    const read = (pointer: string, line: ChangeLine): ChangedUse => ({ segmentId: 'segment_0', pointer, line, weight: 'to_read' });
    expect(uses(file, page, feature, hint, description)).toEqual([
      read('/segments/0/documentationReferences/1/catalog', feature),
      read('/segments/0/featureIds/1', feature),
      read('/segments/0/entry/pageId', page),
      read('/segments/0/actions/0/pageId', page),
      read('/narration/0/references/0/catalog', hint),
      read('/narration/0/references/1/catalog', description),
    ]);
  });

  it('a reference is no use of a change that is not prose, and names no element', () => {
    const file = demo([{ documentationReferences: [{ catalog: 'filter.cutoff' }, { catalog: 'page.main' }] }]);
    expect(at(file, cutoffDefault, { entity: 'element', change: 'changed', id: 'page.main', member: 'description' })).toEqual([]);
  });

  it('a changed description of a named parameter is to read', () => {
    const file = doing({ type: 'set_parameter', parameterId: 'filter.cutoff', value: 0.2 });
    expect(uses(file, description)).toEqual([
      { segmentId: 'segment_1', pointer: '/segments/1/actions/1/parameterId', line: description, weight: 'to_read' }]);
  });

  it('isProse over every entity and member', () => {
    const members: readonly (readonly [ChangeEntity, readonly string[], readonly string[]])[] = [
      ['parameter', ['description', 'anchors', 'relations', 'page', 'section'],
        ['semantic ID', 'title', 'name', 'type', 'stepCount', 'default', 'flags', 'unit', 'display table']],
      ['preset', ['tags', 'description', 'use cases'], ['file hash', 'ID']],
      ['pattern', ['texts'], ['events']],
      ['element', ['description'], ['label', 'type']],
      ['midi', [], ['controllers', 'programs']],
    ];
    for (const [entity, prose, other] of members) {
      const isProseMember = (member: string): boolean => isProse({ entity, change: 'changed', id: 'x', member });
      expect([entity, [...prose, ...other].filter(isProseMember)]).toEqual([entity, prose]);
    }
    const all: readonly ChangeEntity[] = [
      'plugin', 'parameter', 'value', 'preset', 'page', 'feature', 'hint', 'pattern', 'element', 'pronunciation', 'covered', 'midi'];
    for (const change of ['added', 'removed', 'changed'] as const) {
      expect(all.filter((entity) => isProse({ entity, change, id: 'x' }))).toEqual(['page', 'feature', 'hint', 'pronunciation', 'covered']);
    }
  });
});

describe('the order and the defaults', () => {
  const waveDefault: ChangeLine = { entity: 'parameter', change: 'changed', id: 'osc.wave', member: 'default', from: '0', to: '1' };
  const waveType: ChangeLine = { ...waveDefault, member: 'type' };

  it('by segment, by pointer in file order, by the order of the lines', () => {
    const cutoff = { parameterId: 'filter.cutoff', value: 0.1 };
    const setCutoff: DemoFileAction = { type: 'set_parameter', ...cutoff };
    // The first segment has `actions` before `entry` in the file, and an action 10 after its action 2.
    const file = demo([
      { actions: [setWave(0), setWave(SAW), ...Array<DemoFileAction>(9).fill(setCutoff)], entry: { parameters: [cutoff] } },
      { entry: { parameters: [cutoff] }, actions: [setWave(SAW)] },
    ]);
    const lines = [sawRenamed, waveType, cutoffDefault, waveDefault];
    expect(changedUses(file, lines, OLD).map((u) => `${u.segmentId} ${u.pointer} ${String(lines.indexOf(u.line))}`)).toEqual([
      'segment_0 /segments/0/actions/0/parameterId 1',
      'segment_0 /segments/0/actions/0/parameterId 3',
      'segment_0 /segments/0/actions/1/parameterId 1',
      'segment_0 /segments/0/actions/1/parameterId 3',
      'segment_0 /segments/0/actions/1/value 0',
      ...[2, 3, 4, 5, 6, 7, 8, 9, 10].map((j) => `segment_0 /segments/0/actions/${String(j)}/parameterId 2`),
      'segment_0 /segments/0/entry/parameters/0/parameterId 2',
      'segment_1 /segments/1/entry/parameters/0/parameterId 2',
      'segment_1 /segments/1/actions/0/parameterId 1',
      'segment_1 /segments/1/actions/0/parameterId 3',
      'segment_1 /segments/1/actions/0/value 0',
    ]);
  });

  it('changedDefaults gives one entry per changed default (FR-026)', () => {
    expect(changedDefaults([sawMoved, cutoffDefault, waveType, bendDefault, waveDefault])).toEqual([cutoffDefault, waveDefault]);
    expect(changedDefaults([sawMoved])).toEqual([]);
  });
});
