// FR-009, FR-056, FR-063, SC-010 (sidecar), SC-013 (content hash), plan section 6 (preset root containment): the sidecar
// reader (specs/krate-demo-phase6/plan.md section 3.5; tasks.md T020). These are plan section 7.2 row 2's `readSidecar`
// cases and row 5's three `presetRoot` cases, moved here by tasks.md correction 1 with their assertions unchanged. Every
// sidecar but the committed fixture is written to a per-test temp tree.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { describe, expect, it } from 'vitest';

import { MetadataError } from '../../src/metadata/errors.ts';
import { readSidecar } from '../../src/metadata/sidecar.ts';
import type { PronunciationEntry, Sidecar } from '../../src/metadata/types.ts';
import { fixtureSidecar, writeJsonFile } from '../helpers/metadata-fixtures.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const FIXTURE_SIDECAR = fileURLToPath(new URL('../fixtures/metadata/fixture-sidecar.json', import.meta.url));

function caught(run: () => unknown): MetadataError {
  try {
    run();
  } catch (error) {
    expect(error).toBeInstanceOf(MetadataError);
    return error as MetadataError;
  }
  throw new Error('expected a MetadataError, nothing was thrown');
}

/** The fixture sidecar with two entries in every top-level array, so each array has an order to change. */
function fullSidecar(): Sidecar {
  const base = fixtureSidecar();
  return {
    ...base,
    pages: [
      ...base.pages,
      { id: 'page.extra', name: 'Extra', parameterIds: ['output.gain'], parentPageId: 'main.controls_tab' },
    ],
    features: [
      ...base.features,
      { id: 'feature.extra', name: 'Extra', description: 'A second feature.', relatedParameterIds: ['output.gain'] },
    ],
    presets: [
      { id: 'preset.alpha', file: 'Bass/Alpha.vstpreset', description: 'The first preset.' },
      { id: 'preset.beta', file: 'Bass/Beta.vstpreset', tags: ['bass'] },
    ],
    scenarioHints: [
      { id: 'hint.alpha', title: 'Alpha', description: 'The first hint.', relatedFeatureIds: ['feature.output'] },
      { id: 'hint.beta', title: 'Beta', description: 'The second hint.', relatedFeatureIds: ['feature.extra'] },
    ],
  };
}

function reversed(sidecar: Sidecar): Sidecar {
  return {
    ...sidecar,
    parameters: [...sidecar.parameters].reverse(),
    pages: [...sidecar.pages].reverse(),
    features: [...sidecar.features].reverse(),
    presets: [...sidecar.presets].reverse(),
    scenarioHints: [...sidecar.scenarioHints].reverse(),
  };
}

describe('readSidecar: JSON, version and schema (FR-009, FR-056, SC-010)', () => {
  const tmp = useTempDir('krate-demo-p6-sidecar-');

  it('readSidecar of a schemaVersion 2 sidecar throws schema_version, message holding 2 and 1, before any schema issue', () => {
    const file = path.join(tmp.path, 'p', 'demo', 'metadata.json');
    // Also schema-invalid: an unknown top-level member and a lower-case class ID.
    writeJsonFile(file, {
      ...fixtureSidecar(),
      schemaVersion: 2,
      plugin: { id: 'fixture', classId: 'e6e4fe57c136aa06a827a45704697e0b' },
      planted: true,
    });
    const error = caught(() => readSidecar(file));
    expect(error.name_).toBe('schema_version');
    expect(error.message).toContain('sidecar schemaVersion 2, this build reads 1');
    expect(error.message).not.toContain('additionalProperties');
    expect(error.data).toBeUndefined();
  });

  it('readSidecar of a version 1 sidecar with a schema issue throws sidecar_invalid listing it', () => {
    const file = path.join(tmp.path, 'p', 'demo', 'metadata.json');
    writeJsonFile(file, { ...fixtureSidecar(), plugin: { id: 'fixture', classId: 'e6e4fe57c136aa06a827a45704697e0b' } });
    const error = caught(() => readSidecar(file));
    expect(error.name_).toBe('sidecar_invalid');
    expect(error.message).toContain('pattern');
    expect(error.message).toContain('/plugin/classId');
    const issues = (error.data as { issues: readonly { keyword: string; instancePath: string }[] }).issues;
    expect(issues).toContainEqual(expect.objectContaining({ keyword: 'pattern', instancePath: '/plugin/classId' }));
  });

  it('readSidecar of a non-JSON file throws sidecar_invalid', () => {
    const file = path.join(tmp.path, 'p', 'demo', 'metadata.json');
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, '{ "schemaVersion": 1, ');
    const error = caught(() => readSidecar(file));
    expect(error.name_).toBe('sidecar_invalid');
    expect(error.message).toContain(file);
  });
});

describe('readSidecar: the sorted-content hash (SC-013, plan section 3.5 step 4)', () => {
  const tmp = useTempDir('krate-demo-p6-sidecar-');

  it('reordered top-level arrays give the same sha256, one changed description a different one', () => {
    const original = fullSidecar();
    const a = path.join(tmp.path, 'a', 'demo', 'metadata.json');
    const b = path.join(tmp.path, 'b', 'demo', 'metadata.json');
    const c = path.join(tmp.path, 'c', 'demo', 'metadata.json');
    const d = path.join(tmp.path, 'd', 'demo', 'metadata.json');
    writeJsonFile(a, original);
    writeJsonFile(b, reversed(original));
    const [gain, bypass] = original.parameters;
    if (gain === undefined || bypass === undefined) throw new Error('fullSidecar: two parameters expected');
    writeJsonFile(c, { ...original, parameters: [{ ...gain, description: 'A changed description.' }, bypass] });
    // The order of a list inside an entry is content: it is kept, so swapping it changes the hash.
    const [page] = original.pages;
    if (page === undefined) throw new Error('fullSidecar: a page expected');
    writeJsonFile(d, {
      ...original,
      pages: [{ ...page, parameterIds: [...page.parameterIds].reverse() }, ...original.pages.slice(1)],
    });

    const hashA = readSidecar(a).sha256;
    expect(hashA).toMatch(/^[0-9a-f]{64}$/);
    expect(fs.readFileSync(a)).not.toEqual(fs.readFileSync(b));
    expect(readSidecar(b).sha256).toBe(hashA);
    expect(readSidecar(c).sha256).not.toBe(hashA);
    expect(readSidecar(d).sha256).not.toBe(hashA);
  });
});

// Phase 14 FR-038, SC-014 (specs/krate-demo-phase14/tasks.md T012).
describe('readSidecar: the pronunciation list (Phase 14 FR-038, SC-014)', () => {
  const tmp = useTempDir('krate-demo-p14-sidecar-');

  const LIST: readonly PronunciationEntry[] = [
    { term: 'mass', sayAs: 'mass, as in weight' },
    { term: 'Sub Weight', sayAs: 'sub weight' },
    { term: 'Growl', sayAs: 'growl' },
  ];

  function sidecarWith(name: string, pronunciation: readonly PronunciationEntry[]): string {
    const file = path.join(tmp.path, name, 'demo', 'metadata.json');
    writeJsonFile(file, { ...fixtureSidecar(), pronunciation });
    return file;
  }

  const entries = (count: number): PronunciationEntry[] =>
    Array.from({ length: count }, (_, i) => ({ term: `term ${String(i)}`, sayAs: 'spoken' }));

  it('a sidecar without the list keeps its hash', () => {
    // Measured with the reader as it was before Phase 14 changed it (commit a7ac01feb), on the two-page sidecar of
    // Phase 12 FR-059. The same reader gives the one-page sidecar the hash of
    // specs/krate-demo-phase14/evidence/records/start.md "Sidecar hashes".
    expect(readSidecar(FIXTURE_SIDECAR).sha256).toBe('3cbdd88a68586fc885093a311e88ee09245566fb055add3d3e13225e5aec33da');
  });

  it('reordering the list leaves the hash unchanged', () => {
    const inOrder = readSidecar(sidecarWith('a', LIST));
    const reordered = readSidecar(sidecarWith('b', [...LIST].reverse()));
    expect(reordered.sha256).toBe(inOrder.sha256);
    // Only the hash is sorted: the sidecar is returned as written.
    expect(inOrder.sidecar.pronunciation).toEqual(LIST);
    expect(inOrder.sha256).not.toBe(readSidecar(FIXTURE_SIDECAR).sha256);
  });

  it('a changed entry changes the hash', () => {
    const [first, ...rest] = LIST;
    if (first === undefined) throw new Error('LIST is empty');
    const original = readSidecar(sidecarWith('a', LIST)).sha256;
    expect(readSidecar(sidecarWith('b', [{ ...first, sayAs: 'mahss' }, ...rest])).sha256).not.toBe(original);
    expect(readSidecar(sidecarWith('c', [{ ...first, term: 'Mass' }, ...rest])).sha256).not.toBe(original);
    expect(readSidecar(sidecarWith('d', rest)).sha256).not.toBe(original);
  });

  it('the largest list with the longest members reads', () => {
    const list = [{ term: 't'.repeat(64), sayAs: 's'.repeat(128) }, ...entries(255)];
    expect(readSidecar(sidecarWith('a', list)).sidecar.pronunciation).toHaveLength(256);
  });

  describe('refusals', () => {
    it.each([['Mass', 'mass'], ['Mass', 'Mass']])('a duplicate term: %s beside %s, both named', (a, b) => {
      const file = sidecarWith('a', [{ term: a, sayAs: 'one' }, { term: 'Growl', sayAs: 'growl' }, { term: b, sayAs: 'two' }]);
      const error = caught(() => readSidecar(file));
      expect(error.name_).toBe('sidecar_invalid');
      expect(error.message).toContain(file);
      expect(error.message).toContain(`"${a}" and "${b}"`);
      expect(error.message).not.toContain('Growl');
    });

    it.each([
      ['a term of 65 characters', [{ term: 't'.repeat(65), sayAs: 'spoken' }], 'maxLength', '/pronunciation/0/term'],
      ['a sayAs of 129 characters', [{ term: 'term', sayAs: 's'.repeat(129) }], 'maxLength', '/pronunciation/0/sayAs'],
      ['a list of 257 entries', entries(257), 'maxItems', '/pronunciation'],
    ])('%s', (_name, list, keyword, instancePath) => {
      const error = caught(() => readSidecar(sidecarWith('a', list)));
      expect(error.name_).toBe('sidecar_invalid');
      expect((error.data as { issues: unknown }).issues).toEqual([expect.objectContaining({ keyword, instancePath })]);
    });
  });
});

// Phase 18 FR-010, SC-004 (specs/krate-demo-phase18/tasks.md T020).
describe('readSidecar: the covered elements (Phase 18 FR-010, SC-004)', () => {
  const tmp = useTempDir('krate-demo-p18-sidecar-');

  type Covered = NonNullable<Sidecar['coveredElements']>;
  const FIRST = { panelId: 'env.drawer_panel', elementIds: ['osc.wave_popup', 'osc.level_control'] };
  const SECOND = { panelId: 'mod.matrix_panel', elementIds: ['lfo.rate_control'] };

  function read(name: string, sidecar: Sidecar): ReturnType<typeof readSidecar> {
    const file = path.join(tmp.path, name, 'demo', 'metadata.json');
    writeJsonFile(file, sidecar);
    return readSidecar(file);
  }
  const readCovered = (name: string, coveredElements: Covered): ReturnType<typeof readSidecar> =>
    read(name, { ...fixtureSidecar(), coveredElements });

  it('a sidecar without the member keeps its hash', () => {
    // Measured with the reader as it was before Phase 18 changed it (commit e4e8ec4b7).
    expect(read('a', fullSidecar()).sha256).toBe('8a4dd3e130e3d62ac330a2e301087c42b725387627249d140f2afc2dc9004515');
  });

  it('another order of the entries leaves the hash unchanged', () => {
    const inOrder = readCovered('a', [FIRST, SECOND]);
    const reordered = readCovered('b', [SECOND, FIRST]);
    expect(reordered.sha256).toBe(inOrder.sha256);
    // Only the hash is sorted: the sidecar is returned as written.
    expect(reordered.sidecar.coveredElements).toEqual([SECOND, FIRST]);
    expect(inOrder.sha256).not.toBe(read('c', fixtureSidecar()).sha256);
  });

  it('another order inside elementIds, another element and a removed entry change the hash', () => {
    const original = readCovered('a', [FIRST, SECOND]).sha256;
    const swapped = { ...FIRST, elementIds: [...FIRST.elementIds].reverse() };
    expect(readCovered('b', [swapped, SECOND]).sha256).not.toBe(original);
    expect(readCovered('c', [FIRST, { ...SECOND, elementIds: ['lfo.depth_control'] }]).sha256).not.toBe(original);
    expect(readCovered('d', [FIRST]).sha256).not.toBe(original);
  });

  it('an entry that breaks the shape is refused with its place', () => {
    const error = caught(() => readCovered('a', [FIRST, { ...SECOND, elementIds: [] }]));
    expect(error.name_).toBe('sidecar_invalid');
    expect((error.data as { issues: unknown }).issues).toEqual([
      expect.objectContaining({ keyword: 'minItems', instancePath: '/coveredElements/1/elementIds' }),
    ]);
  });
});

describe('readSidecar: the preset root stays inside the plugin directory (plan section 6, DS7)', () => {
  const tmp = useTempDir('krate-demo-p6-sidecar-');

  function sidecarAt(presetRoot: string): string {
    const file = path.join(tmp.path, 'p', 'demo', 'metadata.json');
    writeJsonFile(file, { ...fixtureSidecar(), presetRoot });
    return file;
  }

  it('presetRoot ../../outside → preset_root_outside naming the resolved path', () => {
    fs.mkdirSync(path.join(tmp.path, 'outside'));
    const file = sidecarAt('../../outside');
    const error = caught(() => readSidecar(file));
    expect(error.name_).toBe('preset_root_outside');
    expect(error.message).toContain(path.join(tmp.path, 'outside'));
    expect(error.message).toContain(path.join(tmp.path, 'p'));
  });

  it('presetRoot reaching out through a junction inside the plugin directory → preset_root_outside', () => {
    const outside = path.join(tmp.path, 'outside');
    fs.mkdirSync(path.join(outside, 'presets'), { recursive: true });
    const file = sidecarAt('../link/presets');
    tmp.junction(path.join(tmp.path, 'p', 'link'), outside);
    const error = caught(() => readSidecar(file));
    expect(error.name_).toBe('preset_root_outside');
    expect(error.message).toContain(path.join(tmp.path, 'p', 'link', 'presets'));
  });

  it('presetRoot ../resources/presets inside the plugin directory accepted', () => {
    const root = path.join(tmp.path, 'p', 'resources', 'presets');
    fs.mkdirSync(root, { recursive: true });
    const file = sidecarAt('../resources/presets');
    const loaded = readSidecar(file);
    expect(path.isAbsolute(loaded.presetRoot)).toBe(true);
    expect(loaded.presetRoot).toBe(root);
    expect(loaded.path).toBe(file);
  });
});

describe('the committed fixture sidecar (FR-063)', () => {
  it('the committed fixture sidecar reads', () => {
    const loaded = readSidecar(FIXTURE_SIDECAR);
    expect(loaded.sidecar.schemaVersion).toBe(1);
    expect(loaded.sidecar.parameters.map((p) => p.vstId)).toEqual([0, 1]);
    expect(loaded.sidecar).toEqual(fixtureSidecar());
    expect(loaded.presetRoot).toBe(path.join(path.dirname(FIXTURE_SIDECAR), 'fixture-presets'));
    expect(fs.statSync(loaded.presetRoot).isDirectory()).toBe(true);
    expect(fs.readdirSync(loaded.presetRoot)).toEqual(['.gitkeep']);
  });
});
