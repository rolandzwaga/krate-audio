// The snapshot's build, serialization and reader (specs/krate-demo-phase6/plan.md section 3.15, section 7.2 row
// `metadata-snapshot.test.ts`; tasks.md T022; FR-034, FR-050, FR-052, FR-056, SC-010). The `readOldSnapshot` case of
// that row is T024's. Expected bytes are built here from the plan's text (sorted keys, ordinal order), not from `src`.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { MetadataError } from '../../src/metadata/errors.ts';
import { validateSnapshotShape } from '../../src/metadata/schemas.ts';
import { buildSnapshot, parseSnapshot, readSnapshot, serializeSnapshot } from '../../src/metadata/snapshot.ts';
import type { DemoPattern, Snapshot } from '../../src/metadata/types.ts';
import { canonicalJson } from '../../src/project/canonical.ts';
import { EXAMPLE_DIR } from '../helpers/demo-files.ts';
import { minimalSnapshot, writeJsonFile } from '../helpers/metadata-fixtures.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const temp = useTempDir('krate-demo-metadata-snapshot-');

function thrown(fn: () => unknown): MetadataError {
  try {
    fn();
  } catch (error) {
    if (error instanceof MetadataError) return error;
    throw error;
  }
  throw new Error('expected a MetadataError, nothing was thrown');
}

function contractSnapshot(): Snapshot {
  const text = fs.readFileSync(new URL('../../contracts/plugin-metadata/fixtures/valid/snapshot.json', import.meta.url), 'utf8');
  return JSON.parse(text) as Snapshot;
}

/** A deep copy as a plain JSON record, for a test that breaks the shape on purpose. */
function asRecord(snapshot: Snapshot): Record<string, unknown> {
  return JSON.parse(JSON.stringify(snapshot)) as Record<string, unknown>;
}

function pattern(id: string): DemoPattern {
  return {
    id,
    name: id,
    description: `The ${id} pattern.`,
    durationMs: 1000,
    events: [
      { timeMs: 0, type: 'noteOn', channel: 0, note: 36, velocity: 100 },
      { timeMs: 500, type: 'noteOff', channel: 0, note: 36, velocity: 0 },
    ],
  };
}

describe('readSnapshot', () => {
  it('readSnapshot of a schemaVersion 2 file throws schema_version naming 2 and 1, before the schema', () => {
    const file = path.join(temp.path, 'plugin-metadata.json');
    const value = asRecord(minimalSnapshot());
    value.schemaVersion = 2;
    delete value.adapter; // also breaks the schema: the version check must come first
    writeJsonFile(file, value);

    const error = thrown(() => readSnapshot(file));
    expect(error.name_).toBe('schema_version');
    expect(error.message).toContain('snapshot schemaVersion 2, this build reads 1');
    expect(error.message).not.toContain('adapter');
    expect(JSON.stringify(error.data ?? null)).not.toContain('required');
  });

  it('readSnapshot of a schema-invalid version 1 file throws snapshot_invalid listing every issue with keyword and instance path', () => {
    const file = path.join(temp.path, 'plugin-metadata.json');
    const value = asRecord(minimalSnapshot());
    delete value.adapter;
    const build = value.build as Record<string, unknown>;
    build.bundleSha256 = 'not a hash';
    writeJsonFile(file, value);

    const issues = validateSnapshotShape(value);
    expect(issues.length).toBeGreaterThanOrEqual(2);
    expect(issues.some((i) => i.keyword === 'required' && i.instancePath === '')).toBe(true);
    expect(issues.some((i) => i.keyword === 'pattern' && i.instancePath === '/build/bundleSha256')).toBe(true);

    const error = thrown(() => readSnapshot(file));
    expect(error.name_).toBe('snapshot_invalid');
    for (const issue of issues) {
      const at = issue.instancePath === '' ? '/' : issue.instancePath;
      expect(error.message).toContain(`${at}: ${issue.keyword}`);
    }
    expect(error.data).toEqual({ issues });
  });

  // Phase 14 FR-038, SC-014: the member is optional, so a snapshot written before that phase still reads.
  it('a snapshot without the pronunciation member still reads', () => {
    const file = path.join(temp.path, 'plugin-metadata.json');
    const snapshot = minimalSnapshot();
    expect(Object.keys(snapshot.authoring)).not.toContain('pronunciation');
    writeJsonFile(file, snapshot);

    const read = readSnapshot(file);
    expect(read).toStrictEqual(snapshot);
    expect(serializeSnapshot(read)).not.toContain('pronunciation');
  });

  it('a snapshot with a pronunciation list reads with its entries', () => {
    const file = path.join(temp.path, 'plugin-metadata.json');
    const base = minimalSnapshot();
    const pronunciation = [{ term: 'Growl', sayAs: 'growl' }, { term: 'Mass', sayAs: 'mass' }];
    writeJsonFile(file, { ...base, authoring: { ...base.authoring, pronunciation } });

    expect(readSnapshot(file).authoring.pronunciation).toEqual(pronunciation);
  });

  it('readSnapshot of a non-JSON file throws snapshot_invalid', () => {
    const file = path.join(temp.path, 'plugin-metadata.json');
    fs.writeFileSync(file, '{"schemaVersion": 1, ');

    const error = thrown(() => readSnapshot(file));
    expect(error.name_).toBe('snapshot_invalid');
    expect(error.message).toContain('not JSON');
  });

  it('readSnapshot of a file that is not UTF-8 throws snapshot_invalid', () => {
    const file = path.join(temp.path, 'plugin-metadata.json');
    fs.writeFileSync(file, new Uint8Array([0x7b, 0xff, 0xfe, 0x7d]));

    const error = thrown(() => readSnapshot(file));
    expect(error.name_).toBe('snapshot_invalid');
    expect(error.message).toContain('not JSON');
  });
});

// Phase 8 PD2 (specs/krate-demo-phase8/tasks.md T012): parseSnapshot holds readSnapshot's body over given bytes.
describe('parseSnapshot', () => {
  it("parseSnapshot gives readSnapshot's result and errors for the same bytes", () => {
    const example = path.join(EXAMPLE_DIR, 'plugin-metadata.json');
    expect(parseSnapshot(fs.readFileSync(example), example)).toEqual(readSnapshot(example));

    const exampleValue = (): Record<string, unknown> =>
      JSON.parse(fs.readFileSync(example, 'utf8')) as Record<string, unknown>;
    const versionTwo = exampleValue();
    versionTwo.schemaVersion = 2;
    const schemaInvalid = exampleValue();
    delete schemaInvalid.adapter; // one required member removed

    const cases: readonly (readonly [string, string, Uint8Array | string])[] = [
      ['version-2.json', 'schema_version', `${JSON.stringify(versionTwo, null, 2)}\n`],
      ['schema-invalid.json', 'snapshot_invalid', `${JSON.stringify(schemaInvalid, null, 2)}\n`],
      ['not-json.json', 'snapshot_invalid', new Uint8Array([0x7b, 0x22, 0x61, 0x22, 0x3a, 0x20])],
    ];
    for (const [name, expectedName, bytes] of cases) {
      const file = path.join(temp.path, name);
      fs.writeFileSync(file, bytes);
      const fromRead = thrown(() => readSnapshot(file));
      const fromParse = thrown(() => parseSnapshot(fs.readFileSync(file), file));
      expect(fromRead.name_).toBe(expectedName);
      expect(fromParse.name_).toBe(expectedName);
      expect(fromParse.message).toBe(fromRead.message);
    }
  });
});

describe('serializeSnapshot', () => {
  it('serializeSnapshot is canonicalJson + "\\n"', () => {
    const snapshot = contractSnapshot();
    const text = serializeSnapshot(snapshot);
    expect(text).toBe(`${canonicalJson(snapshot)}\n`);
    expect(text.endsWith('}\n')).toBe(true);
    expect(text.indexOf('\n')).toBe(text.length - 1);
  });

  it('serializeSnapshot round-trips through readSnapshot', () => {
    for (const [name, snapshot] of [['minimal', minimalSnapshot()], ['contract', contractSnapshot()]] as const) {
      const file = path.join(temp.path, `${name}.json`);
      fs.writeFileSync(file, serializeSnapshot(snapshot));
      const read = readSnapshot(file);
      expect(read).toEqual(snapshot);
      expect(serializeSnapshot(read)).toBe(fs.readFileSync(file, 'utf8'));
    }
  });
});

describe('buildSnapshot', () => {
  it('buildSnapshot orders parameters by vstId and pages, features, presets, hints and patterns by id, keeps list members in order, sets schemaVersion 1 and generatedBy from thisTool()', () => {
    const base = minimalSnapshot();
    const param = base.authoring.parameters[0];
    if (param === undefined) throw new Error('minimalSnapshot has no parameter');
    // VST IDs 10, 2, 7 given in that order; ordinal by number, not by string ("10" < "2").
    const parameters = [
      { ...param, id: 'p.ten', relatedParameterIds: ['p.two', 'p.seven'] },
      { ...param, id: 'p.two' },
      { ...param, id: 'p.seven', documentationSectionIds: ['zeta', 'alpha'] },
    ];
    const adapterParameters = [
      { semanticId: 'p.ten', vstId: 10, title: 'Ten' },
      { semanticId: 'p.two', vstId: 2, title: 'Two' },
      { semanticId: 'p.seven', vstId: 7, title: 'Seven' },
    ];
    // Ordinal UTF-16 order: 'B' (0x42) before 'a' (0x61), as `<` compares; localeCompare would put 'a' first.
    const pages = [
      { id: 'page.b', name: 'b', parameterIds: ['p.two', 'p.ten'] },
      { id: 'page.B', name: 'B', parameterIds: ['p.seven'] },
      { id: 'page.a', name: 'a', parameterIds: [] },
    ];
    const features = [
      { id: 'feature.z', name: 'Z', description: 'Z.', relatedParameterIds: ['p.ten', 'p.two'] },
      { id: 'feature.a', name: 'A', description: 'A.', relatedParameterIds: ['p.seven'] },
    ];
    const presets = [
      { id: 'preset.b', name: 'B', category: 'Bass', tags: ['dark', 'big'] },
      { id: 'preset.a', name: 'A', category: 'Bass' },
    ];
    const scenarioHints = [
      { id: 'hint.y', title: 'Y', description: 'Y.', relatedFeatureIds: ['feature.z', 'feature.a'] },
      { id: 'hint.x', title: 'X', description: 'X.', relatedFeatureIds: ['feature.a'] },
    ];
    const patterns = [pattern('pattern.slow'), pattern('pattern.fast')];
    const adapterPresets = [
      { presetId: 'preset.b', path: 'C:\\p\\b.vstpreset', sha256: 'c'.repeat(64) },
      { presetId: 'preset.a', path: 'C:\\p\\a.vstpreset', sha256: 'd'.repeat(64) },
    ];
    const sourcePatterns = [
      { id: 'pattern.slow', sha256: 'e'.repeat(64) },
      { id: 'pattern.fast', sha256: 'f'.repeat(64) },
    ];

    const built = buildSnapshot({
      plugin: base.plugin,
      build: base.build,
      sources: { sidecarSha256: base.sources.sidecarSha256, patterns: sourcePatterns },
      authoring: { plugin: base.authoring.plugin, parameters, pages, features, presets, scenarioHints, patterns },
      adapter: { parameters: adapterParameters, presets: adapterPresets },
      patterns,
    });

    const pkg = JSON.parse(fs.readFileSync(new URL('../../package.json', import.meta.url), 'utf8')) as { version: string };
    expect(built.schemaVersion).toBe(1);
    expect(built.generatedBy).toEqual({ name: 'krate-demo', version: pkg.version });

    expect(built.adapter.parameters.map((p) => p.vstId)).toEqual([2, 7, 10]);
    expect(built.authoring.parameters.map((p) => p.id)).toEqual(['p.two', 'p.seven', 'p.ten']);
    expect(built.authoring.pages.map((p) => p.id)).toEqual(['page.B', 'page.a', 'page.b']);
    expect(built.authoring.features.map((f) => f.id)).toEqual(['feature.a', 'feature.z']);
    expect(built.authoring.presets.map((p) => p.id)).toEqual(['preset.a', 'preset.b']);
    expect(built.authoring.scenarioHints.map((h) => h.id)).toEqual(['hint.x', 'hint.y']);
    expect(built.authoring.patterns.map((p) => p.id)).toEqual(['pattern.fast', 'pattern.slow']);
    expect(built.patterns.map((p) => p.id)).toEqual(['pattern.fast', 'pattern.slow']);
    expect(built.adapter.presets.map((p) => p.presetId)).toEqual(['preset.a', 'preset.b']);
    expect(built.sources.patterns.map((p) => p.id)).toEqual(['pattern.fast', 'pattern.slow']);

    // List members inside an entry keep their order (prose order, plan section 3.15).
    expect(built.authoring.parameters.find((p) => p.id === 'p.ten')?.relatedParameterIds).toEqual(['p.two', 'p.seven']);
    expect(built.authoring.parameters.find((p) => p.id === 'p.seven')?.documentationSectionIds).toEqual(['zeta', 'alpha']);
    expect(built.authoring.pages.find((p) => p.id === 'page.b')?.parameterIds).toEqual(['p.two', 'p.ten']);
    expect(built.authoring.features.find((f) => f.id === 'feature.z')?.relatedParameterIds).toEqual(['p.ten', 'p.two']);
    expect(built.authoring.presets.find((p) => p.id === 'preset.b')?.tags).toEqual(['dark', 'big']);
    expect(built.authoring.scenarioHints.find((h) => h.id === 'hint.y')?.relatedFeatureIds).toEqual(['feature.z', 'feature.a']);
    expect(built.patterns.find((p) => p.id === 'pattern.fast')?.events.map((e) => e.type)).toEqual(['noteOn', 'noteOff']);

    // The members it was given pass through unchanged.
    expect(built.plugin).toEqual(base.plugin);
    expect(built.build).toEqual(base.build);
    expect(built.sources.sidecarSha256).toBe(base.sources.sidecarSha256);
    expect(built.authoring.plugin).toEqual(base.authoring.plugin);

    // The inputs are not reordered in place.
    expect(parameters.map((p) => p.id)).toEqual(['p.ten', 'p.two', 'p.seven']);
    expect(pages.map((p) => p.id)).toEqual(['page.b', 'page.B', 'page.a']);
  });

  it('buildSnapshot gives the same bytes for the top-level arrays in any order', () => {
    const base = minimalSnapshot();
    const parts = {
      plugin: base.plugin,
      build: base.build,
      sources: {
        sidecarSha256: base.sources.sidecarSha256,
        patterns: [
          { id: 'pattern.b', sha256: 'e'.repeat(64) },
          { id: 'pattern.a', sha256: 'f'.repeat(64) },
        ],
      },
      authoring: { ...base.authoring, patterns: [pattern('pattern.b'), pattern('pattern.a')] },
      adapter: base.adapter,
      patterns: [pattern('pattern.b'), pattern('pattern.a')],
    };
    const reversed = {
      ...parts,
      sources: { ...parts.sources, patterns: [...parts.sources.patterns].reverse() },
      authoring: { ...parts.authoring, patterns: [...parts.authoring.patterns].reverse() },
      patterns: [...parts.patterns].reverse(),
    };
    const first = buildSnapshot(parts);
    expect(validateSnapshotShape(first)).toEqual([]);
    expect(serializeSnapshot(buildSnapshot(reversed))).toBe(serializeSnapshot(first));
  });
});
