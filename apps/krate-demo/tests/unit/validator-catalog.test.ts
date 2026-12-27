// Plan 3.7 (the lookups FR-023, FR-024 and FR-030 read; DS7 steps): the catalog index over the example snapshot
// (specs/krate-demo-phase7/tasks.md T014), and its MIDI lookups (specs/krate-demo-phase25/tasks.md T020).

import { describe, expect, it } from 'vitest';

import type { DemoParameter, Snapshot, SnapshotMidi } from '../../src/metadata/types.ts';
import { indexCatalog, matchesStep, stepsOf } from '../../src/validator/catalog.ts';
import { exampleSnapshot } from '../helpers/demo-files.ts';

const snapshot = exampleSnapshot();
const index = indexCatalog(snapshot);

function param(id: string): DemoParameter {
  const p = snapshot.authoring.parameters.find((candidate) => candidate.id === id);
  if (p === undefined) throw new Error(`example snapshot has no parameter ${id}`);
  return p;
}

const sorted = (ids: Iterable<string>): string[] => [...ids].sort();

describe('indexCatalog over the example snapshot', () => {
  it('names the plugin', () => {
    expect(index.pluginId).toBe('example_synth');
    expect(index.pluginVersion).toBe('1.2.0.0');
  });

  it('lists the eight parameters, two presets, two pages, two features and two patterns', () => {
    expect(sorted(index.parameters.keys())).toEqual(
      sorted([
        'filter.cutoff',
        'filter.resonance',
        'amp.level',
        'env.attack',
        'osc.wave',
        'osc.octave',
        'voice.mode',
        'meter.level',
      ]),
    );
    expect(index.parameters.get('osc.wave')).toBe(param('osc.wave'));
    expect(sorted(index.presets)).toEqual(['preset.bass.round', 'preset.pad.wide']);
    expect(sorted(index.pages)).toEqual(['page.filter', 'page.main']);
    expect(sorted(index.features.keys())).toEqual(['feature.filter', 'feature.oscillator']);
    expect(index.features.get('feature.filter')?.id).toBe('feature.filter');
    expect(sorted(index.patterns.keys())).toEqual(['pattern.chord_stab', 'pattern.low_pulse']);
    expect(index.patterns.get('pattern.low_pulse')?.id).toBe('pattern.low_pulse');
  });

  it('allIds holds every one of those IDs plus the scenario hint', () => {
    const expected = [
      ...index.parameters.keys(),
      ...index.presets,
      ...index.pages,
      ...index.features.keys(),
      ...index.patterns.keys(),
      'hint.filter_sweep',
    ];
    expect(sorted(index.allIds)).toEqual(sorted(expected));
    expect(index.allIds.size).toBe(17);
  });

  it('vstIdOf equals snapshot.adapter.parameters', () => {
    expect([...index.vstIdOf]).toEqual(snapshot.adapter.parameters.map((p) => [p.semanticId, p.vstId]));
    expect(index.vstIdOf.get('osc.octave')).toBe(5);
  });
});

describe('the MIDI index (specs/krate-demo-phase25/plan.md section 3.10)', () => {
  const withoutMidi: { -readonly [K in keyof Snapshot]: Snapshot[K] } = { ...snapshot };
  delete withoutMidi.midi;
  const MIDI: SnapshotMidi = {
    controllers: [
      { type: 'pitchBend', name: 'Pitch Bend', channels: [0, 1], default: 8192, target: 1 },
      { type: 'controlChange', controller: 1, name: 'Mod Wheel', channels: [0], default: 0, target: 2 },
      { type: 'controlChange', controller: 1, name: 'Mod Wheel B', channels: [1], default: 10, target: 3 },
      { type: 'channelPressure', name: 'Mod Wheel', channels: [0], default: 0, target: 2 },
      { type: 'controlChange', controller: 74, name: 'Cutoff', channels: [0], default: 64, target: 4, parameterId: 'filter.cutoff' },
    ],
    programs: [
      { channels: [0, 1], count: 8 },
      { channels: [9], count: 4, parameterId: 'osc.wave' },
    ],
  };
  const { midi } = indexCatalog({ ...snapshot, midi: MIDI });

  it('a snapshot without midi is not known and finds nothing', () => {
    const none = indexCatalog(withoutMidi).midi;
    expect(none.known).toBe(false);
    expect(none.controllers).toEqual([]);
    expect(none.programs).toEqual([]);
    expect(none.controllerAt('pitchBend', undefined, 0)).toBeUndefined();
    expect(none.programsAt(0)).toBeUndefined();
  });

  it('a snapshot with two empty lists is known: the plugin listens to nothing', () => {
    const empty = indexCatalog({ ...snapshot, midi: { controllers: [], programs: [] } }).midi;
    expect(empty.known).toBe(true);
    expect(empty.controllerAt('controlChange', 1, 0)).toBeUndefined();
    expect(empty.programsAt(0)).toBeUndefined();
  });

  it('keeps every entry in the order of the snapshot, its channels as a set', () => {
    expect(midi.known).toBe(true);
    expect(midi.controllers).toEqual(MIDI.controllers.map((c) => ({ ...c, channels: new Set(c.channels) })));
    expect(midi.programs).toEqual(MIDI.programs.map((p) => ({ ...p, channels: new Set(p.channels) })));
  });

  it('controllerAt finds by type, number and channel', () => {
    expect(midi.controllerAt('pitchBend', undefined, 1)?.name).toBe('Pitch Bend');
    expect(midi.controllerAt('controlChange', 1, 0)?.name).toBe('Mod Wheel');
    expect(midi.controllerAt('controlChange', 1, 1)?.name).toBe('Mod Wheel B');
    expect(midi.controllerAt('channelPressure', undefined, 0)?.type).toBe('channelPressure');
  });

  it('controllerAt finds nothing on another channel or for another number', () => {
    expect(midi.controllerAt('pitchBend', undefined, 2)).toBeUndefined();
    expect(midi.controllerAt('channelPressure', undefined, 1)).toBeUndefined();
    expect(midi.controllerAt('controlChange', 74, 1)).toBeUndefined();
    expect(midi.controllerAt('controlChange', 2, 0)).toBeUndefined();
  });

  it('programsAt finds the programs of a channel', () => {
    expect(midi.programsAt(1)?.count).toBe(8);
    expect(midi.programsAt(9)?.count).toBe(4);
    expect(midi.programsAt(2)).toBeUndefined();
  });

  it('two entries of one target keep it', () => {
    expect(midi.controllerAt('controlChange', 1, 0)?.target).toBe(2);
    expect(midi.controllerAt('channelPressure', undefined, 0)?.target).toBe(2);
  });

  it('passes parameterId on, and only where the snapshot has one', () => {
    expect(midi.controllerAt('controlChange', 74, 0)?.parameterId).toBe('filter.cutoff');
    expect(midi.programsAt(9)?.parameterId).toBe('osc.wave');
    expect(midi.controllers.filter((c) => 'parameterId' in c)).toHaveLength(1);
    expect(midi.programs.filter((p) => 'parameterId' in p)).toHaveLength(1);
  });
});

describe('stepsOf (DS7)', () => {
  it('a continuous parameter is continuous', () => {
    expect(stepsOf(param('filter.cutoff'))).toBe('continuous');
  });

  it('osc.wave lists the four named entries of its values', () => {
    expect(stepsOf(param('osc.wave'))).toEqual([
      { name: 'Sine', normalizedValue: 0 },
      { name: 'Triangle', normalizedValue: 1 / 3 },
      { name: 'Saw', normalizedValue: 2 / 3 },
      { name: 'Square', normalizedValue: 1 },
    ]);
  });

  it('osc.octave (no values list) has 301 unnamed steps k / 300', () => {
    const steps = stepsOf(param('osc.octave'));
    if (steps === 'continuous') throw new Error('osc.octave is stepped');
    expect(steps).toHaveLength(301);
    steps.forEach((step, k) => {
      expect(step).toEqual({ normalizedValue: k / 300 });
      expect('name' in step).toBe(false);
    });
  });
});

describe('matchesStep (DS7, within 1e-6)', () => {
  it('osc.wave accepts 1/3 + 9e-7 and refuses 1/3 + 2e-6', () => {
    expect(matchesStep(param('osc.wave'), 1 / 3 + 9e-7)).toBe(true);
    expect(matchesStep(param('osc.wave'), 1 / 3 + 2e-6)).toBe(false);
  });

  it('osc.octave accepts 150/300', () => {
    expect(matchesStep(param('osc.octave'), 150 / 300)).toBe(true);
  });
});
