// Plan 3.7 (the lookups FR-023, FR-024 and FR-030 read; DS7 steps): the catalog index over the example snapshot
// (specs/krate-demo-phase7/tasks.md T014).

import { describe, expect, it } from 'vitest';

import type { DemoParameter } from '../../src/metadata/types.ts';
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
