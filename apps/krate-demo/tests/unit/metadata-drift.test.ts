// FR-033, SC-008 (pure half): the drift check between a sidecar, the plugin's dump and the preset tree
// (specs/krate-demo-phase6/plan.md section 3.11, section 7.2 row `metadata-drift.test.ts`; tasks.md T014).

import { describe, expect, it } from 'vitest';

import { driftFindings, formatDrift } from '../../src/metadata/drift.ts';
import type { DriftFinding } from '../../src/metadata/errors.ts';
import type { PresetFile } from '../../src/metadata/presets.ts';
import type { Sidecar, SidecarPreset } from '../../src/metadata/types.ts';
import { dumpEntry, fixtureDump, fixtureSidecar } from '../helpers/metadata-fixtures.ts';

/** A listed preset file; only `relative` matters to the drift check. */
function presetFile(relative: string): PresetFile {
  return {
    relative,
    absolute: `C:\\presets\\${relative.replaceAll('/', '\\')}`,
    sha256: 'c'.repeat(64),
    header: { classId: 'E6E4FE57C136AA06A827A45704697E0B', version: 1, chunkListOffset: 48n },
  };
}

function withPresets(presets: readonly SidecarPreset[]): Sidecar {
  return { ...fixtureSidecar(), presets };
}

describe('FR-033 drift kinds', () => {
  it('the fixture sidecar, dump and an empty preset tree have no finding', () => {
    expect(driftFindings(fixtureSidecar(), fixtureDump(), [])).toEqual([]);
  });

  it('parameter_added: a non-hidden dump entry no sidecar entry maps, detail ParamID <n> "<title>"', () => {
    const dump = [...fixtureDump(), dumpEntry({ id: 7, title: 'Drive' })];
    expect(driftFindings(fixtureSidecar(), dump, [])).toEqual([
      { kind: 'parameter_added', detail: 'ParamID 7 "Drive"', vstId: 7, title: 'Drive' },
    ]);
  });

  it('parameter_removed: a sidecar vstId absent from the dump', () => {
    const dump = fixtureDump().filter((e) => e.id !== 1);
    expect(driftFindings(fixtureSidecar(), dump, [])).toEqual([
      { kind: 'parameter_removed', detail: 'ParamID 1 "Bypass" (sidecar output.bypass)', vstId: 1, title: 'Bypass' },
    ]);
  });

  it('parameter_renamed: a sidecar title unequal to the dump title for its vstId', () => {
    const dump = fixtureDump().map((e) => (e.id === 0 ? { ...e, title: 'Output Gain' } : e));
    expect(driftFindings(fixtureSidecar(), dump, [])).toEqual([
      {
        kind: 'parameter_renamed',
        detail: 'ParamID 0 sidecar "Gain", plugin "Output Gain" (sidecar output.gain)',
        vstId: 0,
        title: 'Output Gain',
      },
    ]);
  });

  it('preset_added: a listed file no sidecar preset names', () => {
    const sidecar = withPresets([{ id: 'preset.init', file: 'Init.vstpreset' }]);
    const files = [presetFile('Init.vstpreset'), presetFile('Bass/Deep.vstpreset')];
    expect(driftFindings(sidecar, fixtureDump(), files)).toEqual([
      { kind: 'preset_added', detail: 'Bass/Deep.vstpreset', file: 'Bass/Deep.vstpreset' },
    ]);
  });

  it('preset_removed: a sidecar preset file not in the listing', () => {
    const sidecar = withPresets([
      { id: 'preset.init', file: 'Init.vstpreset' },
      { id: 'preset.gone', file: 'Lead/Gone.vstpreset' },
    ]);
    expect(driftFindings(sidecar, fixtureDump(), [presetFile('Init.vstpreset')])).toEqual([
      { kind: 'preset_removed', detail: 'Lead/Gone.vstpreset (sidecar preset.gone)', file: 'Lead/Gone.vstpreset' },
    ]);
  });

  it('a renamed preset file shows as one removed and one added', () => {
    const sidecar = withPresets([{ id: 'preset.init', file: 'Init.vstpreset' }]);
    const kinds = driftFindings(sidecar, fixtureDump(), [presetFile('Init2.vstpreset')]).map((f) => f.kind);
    expect(kinds).toEqual(['preset_added', 'preset_removed']);
  });

  it('a case variant of a listed file matches nothing (exact compare)', () => {
    const sidecar = withPresets([{ id: 'preset.init', file: 'init.vstpreset' }]);
    const kinds = driftFindings(sidecar, fixtureDump(), [presetFile('Init.vstpreset')]).map((f) => f.kind);
    expect(kinds).toEqual(['preset_added', 'preset_removed']);
  });

  it('hidden entries are never parameter_added', () => {
    const dump = [...fixtureDump(), dumpEntry({ id: 4, title: 'Hidden Four', isHidden: true })];
    expect(driftFindings(fixtureSidecar(), dump, [])).toEqual([]);
  });

  it('driftFindings never yields class_mismatch', () => {
    // A sidecar naming another class, every other kind present: the class is not the drift check's (plan 3.1, 3.16).
    const sidecar: Sidecar = {
      ...withPresets([{ id: 'preset.gone', file: 'Gone.vstpreset' }]),
      plugin: { id: 'fixture', classId: '0'.repeat(32) },
    };
    const dump = [dumpEntry({ id: 0, title: 'Level' }), dumpEntry({ id: 9, title: 'New' })];
    const findings = driftFindings(sidecar, dump, [presetFile('New.vstpreset')]);
    expect(findings.length).toBe(5);
    expect(findings.some((f) => f.kind === 'class_mismatch')).toBe(false);
  });
});

describe('FR-033 order and report', () => {
  it('findings sorted by kind, then VST ID or file', () => {
    const sidecar: Sidecar = {
      ...fixtureSidecar(),
      parameters: [
        { id: 'p.twelve', vstId: 12, title: 'Twelve', description: 'x' },
        { id: 'p.ten', vstId: 10, title: 'Ten', description: 'x' },
        { id: 'p.two', vstId: 2, title: 'Two', description: 'x' },
        { id: 'p.three', vstId: 3, title: 'Three', description: 'x' },
      ],
      presets: [
        { id: 'preset.b', file: 'b.vstpreset' },
        { id: 'preset.a', file: 'B/a.vstpreset' },
      ],
    };
    const dump = [
      dumpEntry({ id: 3, title: 'Three!' }),
      dumpEntry({ id: 2, title: 'Two!' }),
      dumpEntry({ id: 21, title: 'TwentyOne' }),
      dumpEntry({ id: 100, title: 'Hundred' }),
      dumpEntry({ id: 9, title: 'Nine' }),
    ];
    const files = [presetFile('z.vstpreset'), presetFile('A/y.vstpreset')];
    const findings = driftFindings(sidecar, dump, files);
    expect(findings.map((f) => [f.kind, f.vstId ?? f.file])).toEqual([
      ['parameter_added', 9],
      ['parameter_added', 21],
      ['parameter_added', 100],
      ['parameter_removed', 10],
      ['parameter_removed', 12],
      ['parameter_renamed', 2],
      ['parameter_renamed', 3],
      ['preset_added', 'A/y.vstpreset'],
      ['preset_added', 'z.vstpreset'],
      ['preset_removed', 'B/a.vstpreset'],
      ['preset_removed', 'b.vstpreset'],
    ]);
  });

  it('findings listed one per line and in data', () => {
    const sidecar = withPresets([{ id: 'preset.gone', file: 'Gone.vstpreset' }]);
    const dump = [
      dumpEntry({ id: 0, title: 'Level' }),
      dumpEntry({ id: 5, title: 'Drive' }),
    ];
    const findings: readonly DriftFinding[] = driftFindings(sidecar, dump, [presetFile('Bass/New.vstpreset')]);
    expect(formatDrift(findings)).toBe(
      'parameter_added: ParamID 5 "Drive"\n' +
        'parameter_removed: ParamID 1 "Bypass" (sidecar output.bypass)\n' +
        'parameter_renamed: ParamID 0 sidecar "Gain", plugin "Level" (sidecar output.gain)\n' +
        'preset_added: Bass/New.vstpreset\n' +
        'preset_removed: Gone.vstpreset (sidecar preset.gone)\n',
    );
    // The same list, one line per finding, is the data a caller raises with (tasks.md T014: `{ findings: f }`).
    const lines = formatDrift(findings).split('\n').slice(0, -1);
    expect(lines).toEqual(findings.map((f) => `${f.kind}: ${f.detail}`));
  });

  it('an empty list formats to the empty string', () => {
    expect(formatDrift([])).toBe('');
  });
});
