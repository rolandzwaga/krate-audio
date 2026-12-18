// The parameter join (specs/krate-demo-phase6/tasks.md T013; plan section 3.6 and section 7.2 row
// `metadata-join.test.ts`): DS2, FR-023 to FR-026, FR-029, SC-001 (gate), SC-002 (rule), SC-004 (gate).

import { describe, expect, it } from 'vitest';

import type { ParameterDumpEntry } from '../../src/host/types.ts';
import { MetadataError } from '../../src/metadata/errors.ts';
import { joinParameters, parameterType, type JoinedParameter } from '../../src/metadata/join.ts';
import type { Sidecar, SidecarParameter } from '../../src/metadata/types.ts';
import { dumpEntry, fixtureDump, fixtureSidecar } from '../helpers/metadata-fixtures.ts';

/** A sidecar holding only `parameters` (the join reads nothing else). */
function sidecarWith(parameters: readonly SidecarParameter[]): Sidecar {
  return { ...fixtureSidecar(), parameters, pages: [], features: [] };
}

function mapping(id: string, vstId: number, title: string, extra?: Partial<SidecarParameter>): SidecarParameter {
  return { id, vstId, title, description: `The ${title} parameter.`, ...extra };
}

/** The joined parameter with semantic ID `id`; fails the test when it is absent. */
function joined(parameters: readonly JoinedParameter[], id: string): JoinedParameter {
  const found = parameters.find((p) => p.id === id);
  if (found === undefined) throw new Error(`no joined parameter ${id}`);
  return found;
}

/** The `MetadataError` `run` throws; fails the test when it throws nothing or something else. */
function refusal(run: () => unknown): MetadataError {
  try {
    run();
  } catch (error) {
    if (error instanceof MetadataError) return error;
    throw error;
  }
  throw new Error('expected a MetadataError, nothing was thrown');
}

/** `count + 1` names for a stepped dump entry with `count` steps. */
function names(prefix: string, count: number): string[] {
  return Array.from({ length: count + 1 }, (_, i) => `${prefix} ${String(i)}`);
}

describe('DS2: parameter type from the dump', () => {
  it('type: continuous / discrete / boolean / enumerated', () => {
    expect(parameterType(dumpEntry({ id: 0, title: 'Gain', stepCount: 0 }))).toBe('continuous');
    expect(parameterType(dumpEntry({ id: 0, title: 'List0', stepCount: 0, isList: true }))).toBe('continuous');
    expect(parameterType(dumpEntry({ id: 1, title: 'Mode', stepCount: 1, isList: true }))).toBe('enumerated');
    expect(parameterType(dumpEntry({ id: 2, title: 'Shape', stepCount: 5, isList: true }))).toBe('enumerated');
    expect(parameterType(dumpEntry({ id: 3, title: 'Bypass', stepCount: 1 }))).toBe('boolean');
    expect(parameterType(dumpEntry({ id: 4, title: 'Voices', stepCount: 7 }))).toBe('discrete');
  });

  it('the join carries the derived type for each of the four', () => {
    const dump = [
      dumpEntry({ id: 10, title: 'Gain' }),
      dumpEntry({ id: 11, title: 'Bypass', stepCount: 1, valueStrings: ['Off', 'On'] }),
      dumpEntry({ id: 12, title: 'Voices', stepCount: 2, valueStrings: ['1', '2', '3'] }),
      dumpEntry({ id: 13, title: 'Shape', stepCount: 2, isList: true, valueStrings: ['Sine', 'Saw', 'Square'] }),
    ];
    const sidecar = sidecarWith([
      mapping('out.gain', 10, 'Gain'),
      mapping('out.bypass', 11, 'Bypass'),
      mapping('osc.voices', 12, 'Voices'),
      mapping('osc.shape', 13, 'Shape'),
    ]);
    const { parameters } = joinParameters(sidecar, dump);
    expect(parameters.map((p) => [p.id, p.type])).toEqual([
      ['out.gain', 'continuous'],
      ['out.bypass', 'boolean'],
      ['osc.voices', 'discrete'],
      ['osc.shape', 'enumerated'],
    ]);
  });
});

describe('FR-026 / SC-004: values by name, from the plugin', () => {
  it("values are the dump's strings at i/stepCount", () => {
    const shapeNames = ['Sine', 'Triangle', 'Saw', 'Square', 'Noise'];
    const voiceNames = names('Voice', 7);
    const dump = [
      dumpEntry({ id: 1, title: 'Bypass', stepCount: 1, valueStrings: ['Off', 'On'] }),
      dumpEntry({ id: 2, title: 'Voices', stepCount: 7, valueStrings: voiceNames }),
      dumpEntry({ id: 3, title: 'Shape', stepCount: 4, isList: true, valueStrings: shapeNames }),
    ];
    const sidecar = sidecarWith([
      mapping('out.bypass', 1, 'Bypass'),
      mapping('osc.voices', 2, 'Voices'),
      mapping('osc.shape', 3, 'Shape'),
    ]);
    const { parameters, warnings } = joinParameters(sidecar, dump);
    expect(warnings).toEqual([]);

    for (const [id, stepCount, strings] of [
      ['out.bypass', 1, ['Off', 'On']],
      ['osc.voices', 7, voiceNames],
      ['osc.shape', 4, shapeNames],
    ] as const) {
      const p = joined(parameters, id);
      expect(p.stepCount).toBe(stepCount);
      expect(p.needs).toBe('values');
      const values = p.values ?? [];
      expect(values).toHaveLength(stepCount + 1);
      values.forEach((v, i) => {
        expect(v.index).toBe(i);
        expect(v.name).toBe(strings[i]);
        expect(v.normalizedValue).toBeCloseTo(i / stepCount, 12);
      });
    }
  });

  it('duplicate names give one warning', () => {
    const dump = [dumpEntry({ id: 5, title: 'Range', stepCount: 3, valueStrings: ['Low', 'Mid', 'Mid', 'High'] })];
    const { parameters, warnings } = joinParameters(sidecarWith([mapping('filter.range', 5, 'Range')]), dump);
    expect(warnings).toEqual(['filter.range: value name "Mid" appears 2 times']);
    expect(joined(parameters, 'filter.range').values?.map((v) => v.name)).toEqual(['Low', 'Mid', 'Mid', 'High']);
  });

  it('enumerated without strings is refused enumeration_unnamed', () => {
    const dump = [dumpEntry({ id: 7, title: 'Table', stepCount: 300, isList: true, valueStringsOmitted: true })];
    const error = refusal(() => joinParameters(sidecarWith([mapping('wave.table', 7, 'Table')]), dump));
    expect(error.name_).toBe('enumeration_unnamed');
    expect(error.message).toContain('wave.table');
    expect(error.message).toContain('300');
  });

  it('discrete above 256 gets a table, no values (PD11)', () => {
    const dump = [dumpEntry({ id: 8, title: 'Cents', stepCount: 300, valueStringsOmitted: true })];
    const { parameters, warnings } = joinParameters(sidecarWith([mapping('osc.cents', 8, 'Cents')]), dump);
    const p = joined(parameters, 'osc.cents');
    expect(p.type).toBe('discrete');
    expect(p.stepCount).toBe(300);
    expect(p.needs).toBe('table');
    expect(p.values).toBeUndefined();
    expect('values' in p).toBe(false);
    expect(warnings).toEqual([]);
  });

  it('a continuous parameter needs a table, a read-only non-stepped one the current display', () => {
    const dump = [
      dumpEntry({ id: 0, title: 'Gain' }),
      dumpEntry({ id: 9, title: 'Meter', isReadOnly: true, canAutomate: false, valueString: '-6.0 dB' }),
    ];
    const sidecar = sidecarWith([mapping('out.gain', 0, 'Gain'), mapping('out.meter', 9, 'Meter')]);
    const { parameters } = joinParameters(sidecar, dump);
    const gain = joined(parameters, 'out.gain');
    expect(gain.needs).toBe('table');
    expect(gain.values).toBeUndefined();
    expect('stepCount' in gain).toBe(false);
    const meter = joined(parameters, 'out.meter');
    expect(meter.needs).toBe('current');
    expect(meter.isReadOnly).toBe(true);
  });
});

describe('FR-024 / FR-025 / SC-001 (gate): hidden entries and one mapping each', () => {
  it('hidden entries are left out and reported', () => {
    const dump = [
      dumpEntry({ id: 0, title: 'Gain' }),
      dumpEntry({ id: 6, title: 'Channel Pressure', isHidden: true }),
      dumpEntry({ id: 4, title: 'Pitch Bend', isHidden: true }),
      dumpEntry({ id: 5, title: 'Sustain Pedal', isHidden: true }),
    ];
    const { parameters, hidden } = joinParameters(sidecarWith([mapping('out.gain', 0, 'Gain')]), dump);
    expect(parameters.map((p) => p.vstId)).toEqual([0]);
    expect(parameters.some((p) => p.name === 'Pitch Bend' || p.title === 'Pitch Bend')).toBe(false);
    expect(hidden).toEqual([
      { vstId: 4, title: 'Pitch Bend' },
      { vstId: 5, title: 'Sustain Pedal' },
      { vstId: 6, title: 'Channel Pressure' },
    ]);
  });

  it('a sidecar mapping a hidden ID is refused hidden_parameter_mapped', () => {
    const dump = [dumpEntry({ id: 0, title: 'Gain' }), dumpEntry({ id: 4, title: 'Pitch Bend', isHidden: true })];
    const sidecar = sidecarWith([mapping('out.gain', 0, 'Gain'), mapping('perf.bend', 4, 'Pitch Bend')]);
    const error = refusal(() => joinParameters(sidecar, dump));
    expect(error.name_).toBe('hidden_parameter_mapped');
    expect(error.message).toContain('perf.bend');
    expect(error.message).toContain('4');
    expect(error.data).toEqual({ semanticId: 'perf.bend', vstId: 4, title: 'Pitch Bend' });
  });

  it('two entries for one vstId are refused duplicate_mapping', () => {
    const dump = [dumpEntry({ id: 0, title: 'Gain' })];
    const sidecar = sidecarWith([mapping('out.gain', 0, 'Gain'), mapping('out.level', 0, 'Gain')]);
    const error = refusal(() => joinParameters(sidecar, dump));
    expect(error.name_).toBe('duplicate_mapping');
    expect(error.message).toContain('out.gain');
    expect(error.message).toContain('out.level');
    expect(error.data).toEqual({ vstId: 0, semanticIds: ['out.gain', 'out.level'] });
  });

  it('a hidden mapping is refused before a duplicate one', () => {
    const dump = [dumpEntry({ id: 0, title: 'Gain' }), dumpEntry({ id: 4, title: 'Pitch Bend', isHidden: true })];
    const sidecar = sidecarWith([
      mapping('out.gain', 0, 'Gain'),
      mapping('out.level', 0, 'Gain'),
      mapping('perf.bend', 4, 'Pitch Bend'),
    ]);
    expect(refusal(() => joinParameters(sidecar, dump)).name_).toBe('hidden_parameter_mapped');
  });
});

describe('FR-023 / FR-029: which side each member comes from', () => {
  it('isAutomatable equals canAutomate; name defaults to title', () => {
    const dump = [
      dumpEntry({ id: 0, title: 'Gain', canAutomate: true }),
      dumpEntry({ id: 1001, title: 'Edit Target', stepCount: 1, isList: true, canAutomate: false, valueStrings: ['A', 'B'] }),
    ];
    const sidecar = sidecarWith([
      mapping('out.gain', 0, 'Gain'),
      mapping('edit.target', 1001, 'Edit Target', { name: 'Edit target' }),
    ]);
    const { parameters } = joinParameters(sidecar, dump);
    for (const p of parameters) {
      const entry = dump.find((d) => d.id === p.vstId) as ParameterDumpEntry;
      expect(p.isAutomatable).toBe(entry.canAutomate);
    }
    expect(joined(parameters, 'edit.target').isAutomatable).toBe(false);
    expect(joined(parameters, 'edit.target').type).toBe('enumerated');
    expect(joined(parameters, 'out.gain').name).toBe('Gain');
    expect(joined(parameters, 'edit.target').name).toBe('Edit target');
    expect(joined(parameters, 'edit.target').title).toBe('Edit Target');
  });

  it('dump facts from the dump, semantic facts from the sidecar, normalizedRange [0, 1], VST-ID order', () => {
    const dump = [
      dumpEntry({ id: 3, title: 'Cutoff', units: 'Hz', defaultNormalizedValue: 0.25, isReadOnly: false }),
      dumpEntry({ id: 0, title: 'Gain', units: 'dB', defaultNormalizedValue: 0.75 }),
    ];
    const sidecar = sidecarWith([
      mapping('filter.cutoff', 3, 'Cutoff', {
        page: 'page.filter',
        section: 'Filter',
        relatedParameterIds: ['out.gain'],
        documentationSectionIds: ['filter-cutoff'],
      }),
      mapping('out.gain', 0, 'Gain'),
    ]);
    const { parameters, hidden, warnings } = joinParameters(sidecar, dump);
    expect(hidden).toEqual([]);
    expect(warnings).toEqual([]);
    expect(parameters.map((p) => p.vstId)).toEqual([0, 3]);
    const cutoff = joined(parameters, 'filter.cutoff');
    expect(cutoff).toEqual({
      id: 'filter.cutoff',
      name: 'Cutoff',
      description: 'The Cutoff parameter.',
      type: 'continuous',
      normalizedRange: [0, 1],
      defaultNormalizedValue: 0.25,
      displayUnit: 'Hz',
      isAutomatable: true,
      isReadOnly: false,
      page: 'page.filter',
      section: 'Filter',
      relatedParameterIds: ['out.gain'],
      documentationSectionIds: ['filter-cutoff'],
      vstId: 3,
      title: 'Cutoff',
      needs: 'table',
    });
    expect(joined(parameters, 'out.gain').normalizedRange).toEqual([0, 1]);
    expect(joined(parameters, 'out.gain').displayUnit).toBe('dB');
    expect(joined(parameters, 'out.gain').defaultNormalizedValue).toBeCloseTo(0.75, 12);
  });

  it('the fixture sidecar joins with the fixture dump', () => {
    const { parameters, hidden, warnings } = joinParameters(fixtureSidecar(), fixtureDump());
    expect(hidden).toEqual([]);
    expect(warnings).toEqual([]);
    expect(parameters.map((p) => [p.id, p.type, p.needs])).toEqual([
      ['output.gain', 'continuous', 'table'],
      ['output.bypass', 'boolean', 'values'],
    ]);
    expect(joined(parameters, 'output.bypass').values).toEqual([
      { index: 0, name: 'Off', normalizedValue: 0 },
      { index: 1, name: 'On', normalizedValue: 1 },
    ]);
  });
});
