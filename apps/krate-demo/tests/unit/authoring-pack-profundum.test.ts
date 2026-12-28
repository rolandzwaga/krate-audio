// The Profundum pack (specs/krate-demo-phase8/tasks.md T041, corrections 4 and 5; plan section 7.2, PD8, PD14; spec
// SC-002, SC-004's Profundum case, SC-007, SC-008): buildPack over the Phase 7 byte copy of the lane-P6 snapshot and the
// committed Profundum examples returns the five parts, its catalog validates and lists the snapshot's counts, agrees with
// the validator's tables, carries the same two documents as the example pack, and names no machine, user or path.
// And the pack of the snapshot with the presentation schema (specs/krate-demo-phase12/tasks.md T081; spec FR-030 to
// FR-033, FR-067, SC-012): every element in the plugin's order and every example; the pack above has neither.
// And the controller examples (specs/krate-demo-phase25/tasks.md T073; spec FR-045, SC-013): the pack of the snapshot with
// `midi` has the five, the older one is written without them, and a `program_change` example is refused.
// And the examples of the demo types (specs/krate-demo-phase22/tasks.md T056; spec FR-007, SC-004): the pack of the snapshot
// with a schema has all seven, the older one those that need neither a schema nor `midi`.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { beforeAll, describe, expect, it } from 'vitest';

import { buildPack } from '../../src/authoring/build-pack.ts';
import type { PackFile } from '../../src/authoring/build-pack.ts';
import type { AuthoringCatalog } from '../../src/authoring/catalog.ts';
import { validateCatalogShape } from '../../src/authoring/catalog-schema.ts';
import { checkCatalogComplete } from '../../src/authoring/complete.ts';
import { PackError } from '../../src/authoring/errors.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import type { Snapshot } from '../../src/metadata/types.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { DEMO_TYPES } from '../../src/validator/demo-types.ts';
import { validateDemo } from '../../src/validator/gate.ts';
import { renderReportText } from '../../src/validator/render-text.ts';
import { tables } from '../../src/validator/tables.ts';
import type { DemoFile } from '../../src/validator/types.ts';
import { examplePackInput } from '../helpers/authoring-fixtures.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const AUTHORING_DIR = fileURLToPath(new URL('../../authoring/', import.meta.url));
const EXAMPLES_DIR = fileURLToPath(new URL('../../authoring/examples/profundum/', import.meta.url));
const SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata.json');
const SNAPSHOT_SHA256 = 'd76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8';
/** The snapshot with the presentation schema (FR-067); `reference-files.test.ts` checks its hash. */
const SCHEMA_SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata-presentation.json');

/** The examples that move a controller; a pack of a snapshot without `midi` leaves them out (Phase 25 FR-045). */
const MIDI_EXAMPLES = [
  'action-midi-aftertouch.json',
  'action-midi-control_change.json',
  'action-midi-mod_wheel.json',
  'action-midi-pitch_bend.json',
  'action-midi-sustain_pedal.json',
];

const snapshot = readSnapshot(SNAPSHOT_FILE);
const snapshotSha256 = sha256Hex(fs.readFileSync(SNAPSHOT_FILE));
const schemaSnapshot = readSnapshot(SCHEMA_SNAPSHOT_FILE);
const schemaSnapshotSha256 = sha256Hex(fs.readFileSync(SCHEMA_SNAPSHOT_FILE));
if (schemaSnapshot.presentation === undefined) throw new Error('the snapshot has no presentation schema');
const { schema, capabilities } = schemaSnapshot.presentation;

const ordinal = (a: string, b: string): number => (a < b ? -1 : a > b ? 1 : 0);

/** The examples of the demo types, one per type but `short_feature_walkthrough` (Phase 22 FR-007). */
const TYPE_EXAMPLES = DEMO_TYPES.filter((type) => type !== 'short_feature_walkthrough')
  .map((type) => `type-${type}.json`).sort(ordinal);
const isTypeExample = (name: string): boolean => name.startsWith('type-');

/** The MIDI actions that move a controller or select a program. */
const CONTROLLER_ACTIONS = ['aftertouch', 'control_change', 'mod_wheel', 'pitch_bend', 'program_change', 'sustain_pedal'];

/** Whether a type example shows no page and no element and moves no controller. Its name does not say it. */
function needsNoSchemaAndNoMidi(name: string): boolean {
  const demo = JSON.parse(fs.readFileSync(path.join(EXAMPLES_DIR, name), 'utf8')) as DemoFile;
  return demo.segments.every(({ entry, actions }) => entry?.pageId === undefined && entry?.panels === undefined
    && actions.every((a) => a.type !== 'select_page' && a.type !== 'presentation'
      && !(a.type === 'midi' && CONTROLLER_ACTIONS.includes(a.action))));
}

let pack: readonly PackFile[] = [];
let schemaPack: readonly PackFile[] = [];
let examplePack: readonly PackFile[] = [];

beforeAll(() => {
  // The default examples root: `apps/krate-demo/authoring/examples/`.
  pack = buildPack({
    snapshot,
    snapshotSha256,
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
    krateDemoVersion: '0.1.0',
  });
  schemaPack = buildPack({
    snapshot: schemaSnapshot,
    snapshotSha256: schemaSnapshotSha256,
    pluginBuild: { pluginVersion: schemaSnapshot.build.pluginVersion, bundleSha256: schemaSnapshot.build.bundleSha256 },
    krateDemoVersion: '0.1.0',
  });
  examplePack = buildPack(examplePackInput());
});

function fileOf(files: readonly PackFile[], packPath: string): PackFile {
  const file = files.find((f) => f.path === packPath);
  if (file === undefined) throw new Error(`the pack has no ${packPath}`);
  return file;
}

const textOf = (bytes: Uint8Array): string => new TextDecoder('utf-8', { fatal: true }).decode(bytes);

function catalogOf(files: readonly PackFile[]): AuthoringCatalog {
  return JSON.parse(textOf(fileOf(files, 'catalog.json').bytes)) as AuthoringCatalog;
}

/** A literal as it may appear in a pack file: raw, with `/` separators, and JSON-escaped. */
function spellings(literal: string): string[] {
  return [...new Set([literal, literal.replaceAll('\\', '/'), JSON.stringify(literal).slice(1, -1)])];
}

/** No host name, user name, drive-letter path, adapter preset path or module path of `used` in any file. */
function expectNoMachineNames(files: readonly PackFile[], used: Snapshot): void {
  const sentinels = [
    os.hostname(),
    os.userInfo().username,
    ...used.adapter.presets.flatMap((p) => spellings(p.path)),
    ...spellings(used.build.module),
  ].filter((s) => s.length > 0);
  expect(used.adapter.presets).toHaveLength(73);
  const driveLetterPath = /(?<![A-Za-z0-9])[A-Za-z]:[\\/]/;
  for (const file of files) {
    const text = textOf(file.bytes);
    for (const sentinel of sentinels) expect(text.includes(sentinel), `${file.path} holds ${sentinel}`).toBe(false);
    expect(driveLetterPath.exec(text)?.[0], `${file.path} holds a drive-letter path`).toBeUndefined();
  }
}

describe('buildPack (the Profundum pack, T041)', () => {
  it('the snapshot copy is the Phase 7 fixture, by hash', () => {
    expect(snapshotSha256).toBe(SNAPSHOT_SHA256);
    expect(snapshot.plugin.id).toBe('profundum');
  });

  it('SC-002 buildPack returns all five parts and catalog.json validates', () => {
    // This snapshot has no presentation schema and no `midi`, so the examples that need one of them are left out
    // (Phase 12 FR-033, Phase 25 FR-045, Phase 22 FR-007).
    const examples = fs.readdirSync(EXAMPLES_DIR).sort(ordinal)
      .filter((name) => (isTypeExample(name) ? needsNoSchemaAndNoMidi(name)
        : !name.includes('presentation') && name !== 'action-select_page.json' && !MIDI_EXAMPLES.includes(name)));
    expect(examples.filter((name) => !isTypeExample(name))).toHaveLength(10);
    expect(pack.map((f) => f.path)).toEqual([
      'AUTHORING.md',
      'FORMAT.md',
      'catalog.json',
      'demo-file.schema.json',
      ...examples.map((name) => `examples/${name}`),
    ]);
    const catalog = catalogOf(pack);
    expect(validateCatalogShape(catalog)).toEqual([]);
    expect(catalog.snapshot.sha256).toBe(SNAPSHOT_SHA256);
  });

  it('SC-002 counts: 91 parameters, 5 pages, 15 features, 73 presets, 10 scenario hints, 3 patterns', () => {
    const catalog = catalogOf(pack);
    expect({
      parameters: catalog.parameters.length,
      pages: catalog.pages.length,
      features: catalog.features.length,
      presets: catalog.presets.length,
      scenarioHints: catalog.scenarioHints.length,
      patterns: catalog.patterns.length,
    }).toEqual({ parameters: 91, pages: 5, features: 15, presets: 73, scenarioHints: 10, patterns: 3 });
  });

  it('SC-004 no difference for the Profundum pack', () => {
    expect(checkCatalogComplete(catalogOf(pack), tables(snapshot))).toEqual([]);
  });

  it('SC-007 FORMAT.md and AUTHORING.md are identical in the example and the Profundum packs', () => {
    for (const name of ['FORMAT.md', 'AUTHORING.md']) {
      const source = sha256Hex(fs.readFileSync(path.join(AUTHORING_DIR, name)));
      expect(sha256Hex(fileOf(pack, name).bytes), `${name} (Profundum pack)`).toBe(source);
      expect(sha256Hex(fileOf(examplePack, name).bytes), `${name} (example pack)`).toBe(source);
      expect(Buffer.from(fileOf(pack, name).bytes).equals(Buffer.from(fileOf(examplePack, name).bytes)), name).toBe(true);
    }
  });

  it('SC-008 no host name, user name, drive-letter path or adapter preset path in any file', () => {
    expectNoMachineNames(pack, snapshot);
  });

  it('PD14 no pack file contains a CR byte', () => {
    for (const file of pack) expect(file.bytes.includes(0x0d), file.path).toBe(false);
  });

  it('SC-012 without a presentation schema elements is [], and there is no highlight style and no limit', () => {
    const catalog = catalogOf(pack);
    expect(snapshot.presentation).toBeUndefined();
    expect(catalog.elements).toEqual([]);
    expect('highlightStyles' in catalog).toBe(false);
    expect('maxHighlights' in catalog).toBe(false);
  });
});

describe('buildPack (the Profundum pack with a presentation schema, T081)', () => {
  it('SC-012 the pack holds the five parts with all 26 examples and those of the seven demo types, byte for byte', () => {
    const examples = fs.readdirSync(EXAMPLES_DIR).sort(ordinal);
    expect(examples.filter((name) => !isTypeExample(name))).toHaveLength(26);
    expect(examples.filter(isTypeExample)).toEqual(TYPE_EXAMPLES);
    expect(examples).toEqual(expect.arrayContaining(MIDI_EXAMPLES));
    expect(schemaPack.map((f) => f.path)).toEqual([
      'AUTHORING.md',
      'FORMAT.md',
      'catalog.json',
      'demo-file.schema.json',
      ...examples.map((name) => `examples/${name}`),
    ]);
    for (const name of examples) {
      const source = fs.readFileSync(path.join(EXAMPLES_DIR, name));
      expect(Buffer.from(fileOf(schemaPack, `examples/${name}`).bytes).equals(source), name).toBe(true);
    }
  });

  it("SC-012 all 275 elements are in the catalog, in the plugin's order, with their actions and defaults", () => {
    const catalog = catalogOf(schemaPack);
    expect(schema.elements).toHaveLength(275);
    expect(catalog.elements).toEqual(schema.elements.map((e) => ({
      id: e.id,
      type: e.type,
      name: e.label,
      ...(e.description === undefined ? {} : { description: e.description }),
      ...(e.parent === undefined ? {} : { parent: e.parent }),
      actions: e.actions,
      relatedParameters: e.relatedParameters ?? [],
      ...(e.default === undefined ? {} : { default: e.default }),
    })));
    expect(catalog.highlightStyles).toEqual(capabilities.highlightStyles);
    expect(catalog.maxHighlights).toBe(capabilities.maxHighlights);
  });

  it('SC-012 the catalog validates and has no difference from the tables', () => {
    const catalog = catalogOf(schemaPack);
    expect(validateCatalogShape(catalog)).toEqual([]);
    expect(checkCatalogComplete(catalog, tables(schemaSnapshot))).toEqual([]);
    expect(catalog.snapshot.sha256).toBe(schemaSnapshotSha256);
  });

  it('SC-012 every exported example validates with 0 errors, 0 warnings and 0 review items', () => {
    const exported = schemaPack.filter((f) => f.path.startsWith('examples/'));
    expect(exported).toHaveLength(26 + TYPE_EXAMPLES.length);
    for (const { path: name, bytes } of exported) {
      const { report } = validateDemo(bytes, {
        snapshot: schemaSnapshot,
        snapshotSha256: schemaSnapshotSha256,
        pluginBuild: { pluginVersion: schemaSnapshot.build.pluginVersion, bundleSha256: schemaSnapshot.build.bundleSha256 },
        presentationSchema: schema,
        presentationCapabilities: capabilities,
      });
      expect(
        { findings: report.findings, omittedFindings: report.omittedFindings, reviewItems: report.reviewItems },
        `${name}: ${renderReportText(report)}`,
      ).toEqual({ findings: [], omittedFindings: 0, reviewItems: [] });
    }
  });

  it('FORMAT.md and AUTHORING.md are equal in both Profundum packs', () => {
    for (const name of ['FORMAT.md', 'AUTHORING.md']) {
      expect(Buffer.from(fileOf(schemaPack, name).bytes).equals(Buffer.from(fileOf(pack, name).bytes)), name).toBe(true);
    }
  });

  it('no host name, user name, drive-letter path or adapter preset path in any file', () => {
    expectNoMachineNames(schemaPack, schemaSnapshot);
  });

  it('PD14 no pack file contains a CR byte', () => {
    for (const file of schemaPack) expect(file.bytes.includes(0x0d), file.path).toBe(false);
  });
});

describe('buildPack (a planted program_change example, Phase 25 T073)', () => {
  const temp = useTempDir('krate-demo-p25-pack-');

  it('SC-013 the Profundum pack refuses an example of program_change, which its catalog marks unsupported', () => {
    const planted = 'action-midi-program_change.json';
    const target = path.join(temp.path, 'profundum');
    fs.cpSync(EXAMPLES_DIR, target, { recursive: true });
    const input = {
      snapshot: schemaSnapshot,
      snapshotSha256: schemaSnapshotSha256,
      pluginBuild: { pluginVersion: schemaSnapshot.build.pluginVersion, bundleSha256: schemaSnapshot.build.bundleSha256 },
      krateDemoVersion: '0.1.0',
      examplesRoot: temp.path,
    };
    expect(buildPack(input)).toHaveLength(schemaPack.length);

    fs.copyFileSync(path.join(target, 'action-midi-play_note.json'), path.join(target, planted));
    let refusal: unknown;
    try {
      buildPack(input);
    } catch (error) {
      refusal = error;
    }
    if (!(refusal instanceof PackError)) throw new Error('the pack was not refused');
    expect(refusal.code).toBe('E_EXAMPLE_COVERAGE');
    expect(refusal.subject).toBe(planted);
    expect(refusal.message).toContain('names the action kind midi program_change, which the catalog marks unsupported');
  });
});
