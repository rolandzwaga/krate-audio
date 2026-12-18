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
import type { Sidecar } from '../../src/metadata/types.ts';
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
      { id: 'page.extra', name: 'Extra', parameterIds: ['output.gain'], parentPageId: 'page.main' },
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
