// The Seraphis pack beside the Profundum pack (specs/krate-demo-phase18/tasks.md T081; spec FR-015, FR-021, SC-011): both
// are built and written to a temporary folder as `export-pack` does it, and read back from there. The three documents are
// the same bytes in both, the file lists differ only below `examples/`, the catalog holds the committed snapshot's
// counts and the covering relation, and no file names a machine, a user or a drive path.
// Seraphis listens to no controller and has no program (specs/krate-demo-phase25/tasks.md T073), so its pack has none of
// Profundum's five controller examples.
// The examples of the seven demo types are Profundum's alone (specs/krate-demo-phase22/spec.md FR-007).
// The exporter refuses a plugin without examples; `packOf` turns that refusal into a failed assertion of each case.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { afterAll, beforeAll, describe, expect, it } from 'vitest';

import { buildPack } from '../../src/authoring/build-pack.ts';
import type { AuthoringCatalog } from '../../src/authoring/catalog.ts';
import { validateCatalogShape } from '../../src/authoring/catalog-schema.ts';
import { checkCatalogComplete } from '../../src/authoring/complete.ts';
import { PackError } from '../../src/authoring/errors.ts';
import { writePack } from '../../src/authoring/write-pack.ts';
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { DEMO_TYPES } from '../../src/validator/demo-types.ts';
import { tables } from '../../src/validator/tables.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';
import { listTree } from '../helpers/listing.ts';
import { removeTempTree } from '../helpers/temp-dir.ts';

type PluginId = 'profundum' | 'seraphis';

const EXAMPLES_ROOT = fileURLToPath(new URL('../../authoring/examples/', import.meta.url));
const SNAPSHOT_FILES: Readonly<Record<PluginId, string>> = {
  profundum: path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata-presentation.json'),
  seraphis: path.join(DEMO_FILES_DIR, 'seraphis', 'plugin-metadata.json'),
};
const DOCUMENTS = ['AUTHORING.md', 'FORMAT.md', 'demo-file.schema.json'];
/** The two kinds that only a plugin with an expandable panel has. */
const PANEL_EXAMPLES = ['action-presentation-collapse.json', 'action-presentation-expand.json'];
/** The kinds that only a plugin that listens to controllers has (Phase 25 FR-045). */
const MIDI_EXAMPLES = [
  'action-midi-aftertouch.json',
  'action-midi-control_change.json',
  'action-midi-mod_wheel.json',
  'action-midi-pitch_bend.json',
  'action-midi-sustain_pedal.json',
];
/** The examples of the demo types, one per type but `short_feature_walkthrough` (Phase 22 FR-007). */
const TYPE_EXAMPLES = DEMO_TYPES.filter((type) => type !== 'short_feature_walkthrough').map((type) => `type-${type}.json`);
/** The `midi` actions that need a controller or a program of the plugin. */
const PLUGIN_MIDI_ACTIONS = ['aftertouch', 'control_change', 'mod_wheel', 'pitch_bend', 'program_change', 'sustain_pedal'];
/** FR-012: what the open drawer covers, written out by hand. */
const COVERED = [
  'cloud_view.blend',
  'cloud_view.edit_mode',
  'cloud_view.tilt',
  'macros.macro_dissolve',
  'macros.macro_entropy',
  'macros.macro_gravity',
];

const ordinal = (a: string, b: string): number => (a < b ? -1 : a > b ? 1 : 0);

/** The written pack: its files by `/`-separated path, read back from the disk. */
type WrittenPack = ReadonlyMap<string, Buffer>;

const outcomes = new Map<PluginId, WrittenPack | PackError>();
let tempDir: string | undefined;

/** `exportPack`'s two steps (`src/authoring/export.ts`): the pack in memory, then the pack directory. */
async function exportTo(parentDir: string, pluginId: PluginId): Promise<WrittenPack | PackError> {
  const file = SNAPSHOT_FILES[pluginId];
  const snapshot = readSnapshot(file);
  try {
    const files = buildPack({
      snapshot,
      snapshotSha256: sha256Hex(fs.readFileSync(file)),
      pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
      krateDemoVersion: '0.1.0',
    });
    const packDir = await writePack(parentDir, snapshot.plugin.id, files);
    return new Map(listTree(packDir)
      .filter((entry) => entry.kind !== 'dir')
      .map((entry) => [entry.path, fs.readFileSync(path.join(packDir, entry.path))]));
  } catch (error) {
    if (error instanceof PackError) return error;
    throw error;
  }
}

beforeAll(async () => {
  tempDir = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p18-pack-')));
  for (const pluginId of ['profundum', 'seraphis'] as const) outcomes.set(pluginId, await exportTo(tempDir, pluginId));
});

afterAll(() => {
  if (tempDir !== undefined) removeTempTree(tempDir, []);
});

/** The written pack; a refusal of the exporter fails the case that asks, by an assertion. */
function packOf(pluginId: PluginId): WrittenPack {
  const outcome = outcomes.get(pluginId);
  const refusal = outcome instanceof PackError ? `${outcome.code}: ${outcome.message}` : undefined;
  expect(refusal, `the exporter refuses the ${pluginId} pack`).toBeUndefined();
  if (outcome === undefined || outcome instanceof PackError) throw new Error(`no ${pluginId} pack`);
  return outcome;
}

function bytesOf(pack: WrittenPack, name: string): Buffer {
  const bytes = pack.get(name);
  if (bytes === undefined) throw new Error(`the pack has no ${name}`);
  return bytes;
}

const textOf = (bytes: Uint8Array): string => new TextDecoder('utf-8', { fatal: true }).decode(bytes);

function seraphisCatalog(): AuthoringCatalog {
  return JSON.parse(textOf(bytesOf(packOf('seraphis'), 'catalog.json'))) as AuthoringCatalog;
}

const isExample = (name: string): boolean => name.startsWith('examples/');

function exampleNames(pack: WrittenPack): string[] {
  return [...pack.keys()].filter(isExample).map((name) => name.slice('examples/'.length)).sort(ordinal);
}

/** `<file>: <what>` for each machine name, user name and drive path in the files. */
function privateNames(files: WrittenPack): string[] {
  const names = [['machine name', os.hostname()], ['user name', os.userInfo().username]] as const;
  const drivePath = /(?<![A-Za-z0-9])[A-Za-z]:[\\/]/;
  return [...files].flatMap(([file, bytes]) => {
    const text = textOf(bytes);
    const found: string[] = names.filter(([, name]) => name !== '' && text.includes(name)).map(([what]) => what);
    if (drivePath.test(text)) found.push('drive path');
    return found.map((what) => `${file}: ${what}`);
  });
}

describe('export-pack (the Seraphis pack beside the Profundum pack, T081)', () => {
  it('SC-011 FORMAT.md, demo-file.schema.json and AUTHORING.md are equal byte for byte in both packs', () => {
    const profundum = packOf('profundum');
    const seraphis = packOf('seraphis');
    for (const name of DOCUMENTS) {
      expect(bytesOf(seraphis, name).length, name).toBeGreaterThan(0);
      expect(bytesOf(seraphis, name).equals(bytesOf(profundum, name)), name).toBe(true);
    }
  });

  it('SC-011 the two file lists differ only below examples/', () => {
    const outside = (pack: WrittenPack): string[] => [...pack.keys()].filter((name) => !isExample(name)).sort(ordinal);
    const expected = [...DOCUMENTS, 'catalog.json'].sort(ordinal);
    expect(outside(packOf('profundum'))).toEqual(expected);
    expect(outside(packOf('seraphis'))).toEqual(expected);
  });

  it("SC-011 the pack has the 23 examples: Profundum's 26 without the five controller files, expand and collapse, no type example, byte for byte", () => {
    const seraphis = packOf('seraphis');
    const all = exampleNames(packOf('profundum'));
    expect(all.filter((name) => name.startsWith('type-'))).toEqual([...TYPE_EXAMPLES].sort(ordinal));
    const profundum = all.filter((name) => !TYPE_EXAMPLES.includes(name));
    expect(profundum).toHaveLength(26);
    const shared = profundum.filter((name) => !MIDI_EXAMPLES.includes(name));
    expect(shared).toHaveLength(21);
    const names = exampleNames(seraphis);
    expect(names).toHaveLength(23);
    expect(names).toEqual([...shared, ...PANEL_EXAMPLES].sort(ordinal));
    for (const name of names) {
      const source = fs.readFileSync(path.join(EXAMPLES_ROOT, 'seraphis', name));
      expect(bytesOf(seraphis, `examples/${name}`).equals(source), name).toBe(true);
    }
  });

  it('FR-045 the catalog supports none of the six controller and program actions and lists no controller and no program', () => {
    const catalog = seraphisCatalog();
    const six = catalog.actions.filter((kind) => kind.type === 'midi' && PLUGIN_MIDI_ACTIONS.includes(kind.action ?? ''));
    expect(six.map((kind) => kind.action ?? '').sort(ordinal)).toEqual(PLUGIN_MIDI_ACTIONS);
    expect(six.filter((kind) => kind.supported)).toEqual([]);
    expect(catalog.midiControllers).toEqual([]);
    expect(catalog.midiPrograms).toEqual([]);
  });

  it('SC-011 the catalog has 107 parameters, 245 elements, 42 presets and 7 pages', () => {
    const catalog = seraphisCatalog();
    expect({
      parameters: catalog.parameters.length,
      elements: catalog.elements?.length,
      presets: catalog.presets.length,
      pages: catalog.pages.length,
    }).toEqual({ parameters: 107, elements: 245, presets: 42, pages: 7 });
  });

  it('FR-021 the catalog validates and has no difference from the tables of the committed snapshot', () => {
    const catalog = seraphisCatalog();
    expect(validateCatalogShape(catalog)).toEqual([]);
    expect(checkCatalogComplete(catalog, tables(readSnapshot(SNAPSHOT_FILES.seraphis)))).toEqual([]);
    expect(catalog.snapshot.sha256).toBe(sha256Hex(fs.readFileSync(SNAPSHOT_FILES.seraphis)));
  });

  it('FR-015 exactly the six elements of FR-012 carry coveredWhileExpanded, each with the drawer', () => {
    const covered = (seraphisCatalog().elements ?? [])
      .filter((element) => 'coveredWhileExpanded' in element)
      .map((element) => ({ id: element.id, panels: element.coveredWhileExpanded }))
      .sort((a, b) => ordinal(a.id, b.id));
    expect(covered).toEqual(COVERED.map((id) => ({ id, panels: ['drawer'] })));
  });

  it('SC-011 no file of either pack holds a drive path, the user name or the machine name', () => {
    expect(privateNames(packOf('profundum'))).toEqual([]);
    expect(privateNames(packOf('seraphis'))).toEqual([]);
  });

  it('the scan finds each of the three when it is planted, and takes no URL for a drive path', () => {
    const planted: WrittenPack = new Map([
      ['machine', os.hostname()],
      ['user', os.userInfo().username],
      ['raw', 'C:\\x'],
      ['escaped', JSON.stringify('C:\\x')],
      ['slashes', 'C:/x'],
      ['url', 'https://0.0/'],
    ].map(([name = '', text = '']) => [name, Buffer.from(text)] as const));
    expect(privateNames(planted)).toEqual(expect.arrayContaining([
      'machine: machine name', 'user: user name', 'raw: drive path', 'escaped: drive path', 'slashes: drive path',
    ]));
    expect(privateNames(planted)).not.toContain('url: drive path');
  });
});
