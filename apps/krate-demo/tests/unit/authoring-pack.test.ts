// The pack's files (specs/krate-demo-phase8/tasks.md T030, correction 3; plan section 3.2, PD8, PD14 and section 7.2;
// spec FR-003, FR-004, FR-030 to FR-032, SC-007, SC-008): buildPack over the example pack input returns the five parts
// in ordinal path order, byte copies of the two documents and the examples, the bundled schema and a catalog equal to the
// committed contract fixture, and nothing that names this machine, its user, a path or today.

import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { beforeAll, describe, expect, it } from 'vitest';

import { buildPack } from '../../src/authoring/build-pack.ts';
import type { PackFile } from '../../src/authoring/build-pack.ts';
import { bundleDemoFileSchema } from '../../src/authoring/bundle-schema.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { AUTHORING_EXAMPLES_DIR, examplePackInput } from '../helpers/authoring-fixtures.ts';

const AUTHORING_DIR = fileURLToPath(new URL('../../authoring/', import.meta.url));
const VALID_FIXTURE_FILE = fileURLToPath(
  new URL('../../contracts/catalog/fixtures/valid/example-catalog.json', import.meta.url),
);

const input = examplePackInput();
const pluginId = input.snapshot.plugin.id;
const exampleDir = path.join(AUTHORING_EXAMPLES_DIR, pluginId);

/** The neutral tree's sixteen names in ordinal order. */
const EXAMPLE_NAMES = [
  'action-capture_marker.json',
  'action-load_preset.json',
  'action-midi-aftertouch.json',
  'action-midi-control_change.json',
  'action-midi-mod_wheel.json',
  'action-midi-pitch_bend.json',
  'action-midi-play_chord.json',
  'action-midi-play_events.json',
  'action-midi-play_note.json',
  'action-midi-play_pattern.json',
  'action-midi-program_change.json',
  'action-midi-sustain_pedal.json',
  'action-set_parameter.json',
  'action-sweep_parameter.json',
  'action-wait.json',
  'walkthrough.json',
];

let pack: readonly PackFile[] = [];

beforeAll(() => {
  pack = buildPack(input);
});

function fileOf(files: readonly PackFile[], packPath: string): PackFile {
  const file = files.find((f) => f.path === packPath);
  if (file === undefined) throw new Error(`the pack has no ${packPath}`);
  return file;
}

const textOf = (bytes: Uint8Array): string => new TextDecoder('utf-8', { fatal: true }).decode(bytes);

/** A literal as it may appear in a pack file: raw, with `/` separators, and JSON-escaped. */
function spellings(literal: string): string[] {
  return [...new Set([literal, literal.replaceAll('\\', '/'), JSON.stringify(literal).slice(1, -1)])];
}

/** YYYY-MM-DD of `date`, in local time and in UTC. */
function todaySpellings(date: Date): string[] {
  const pad = (n: number): string => String(n).padStart(2, '0');
  const local = `${String(date.getFullYear())}-${pad(date.getMonth() + 1)}-${pad(date.getDate())}`;
  return [...new Set([local, date.toISOString().slice(0, 10)])];
}

describe('buildPack (the example pack)', () => {
  it('buildPack returns exactly the five parts', () => {
    expect(pluginId).toBe('example_synth');
    expect(pack.map((f) => f.path)).toEqual([
      'AUTHORING.md',
      'FORMAT.md',
      'catalog.json',
      'demo-file.schema.json',
      ...EXAMPLE_NAMES.map((name) => `examples/${name}`),
    ]);
    // PD8: ordinal (UTF-16 code unit) order of the pack path.
    const paths = pack.map((f) => f.path);
    expect([...paths].sort((a, b) => (a < b ? -1 : a > b ? 1 : 0))).toEqual(paths);
  });

  it('krate-demo-phase22 FR-030 finished changes are changes.json after catalog.json, and nothing else differs', () => {
    const changes = new TextEncoder().encode('{}\n');
    const withChanges = buildPack({ ...input, changes });
    const paths = pack.map((f) => f.path);
    expect(withChanges.map((f) => f.path)).toEqual([...paths.slice(0, 3), 'changes.json', ...paths.slice(3)]);
    expect(fileOf(withChanges, 'changes.json').bytes).toBe(changes);
    expect(withChanges.filter((f) => f.path !== 'changes.json')).toEqual(pack);
  });

  it('SC-007 FORMAT.md and AUTHORING.md are byte copies', () => {
    for (const name of ['FORMAT.md', 'AUTHORING.md']) {
      const source = fs.readFileSync(path.join(AUTHORING_DIR, name));
      expect(sha256Hex(fileOf(pack, name).bytes), name).toBe(sha256Hex(source));
      expect(fileOf(pack, name).bytes.length, name).toBe(source.length);
    }
  });

  it('SC-008 two builds are byte-identical', () => {
    const again = buildPack(examplePackInput());
    expect(again.map((f) => f.path)).toEqual(pack.map((f) => f.path));
    for (const file of pack) {
      expect(sha256Hex(fileOf(again, file.path).bytes), file.path).toBe(sha256Hex(file.bytes));
    }
  });

  it("SC-008 no temp path, user name, host name, the snapshot's build.module, a drive-letter path or today's date in any file", () => {
    const sentinels = [
      ...spellings(os.tmpdir()),
      os.userInfo().username,
      os.hostname(),
      ...spellings(input.snapshot.build.module),
      ...todaySpellings(new Date()),
    ].filter((s) => s.length > 0);
    const driveLetterPath = /(?<![A-Za-z0-9])[A-Za-z]:[\\/]/;
    for (const file of pack) {
      const text = textOf(file.bytes);
      for (const sentinel of sentinels) expect(text.includes(sentinel), `${file.path} holds ${sentinel}`).toBe(false);
      expect(driveLetterPath.exec(text)?.[0], `${file.path} holds a drive-letter path`).toBeUndefined();
    }
  });

  it('PD14 no pack file contains a CR byte', () => {
    for (const file of pack) expect(file.bytes.includes(0x0d), file.path).toBe(false);
  });

  it("the committed valid contract fixture equals the pack's catalog.json", () => {
    const fixture = fs.readFileSync(VALID_FIXTURE_FILE);
    const catalog = fileOf(pack, 'catalog.json').bytes;
    expect(sha256Hex(catalog)).toBe(sha256Hex(fixture));
    expect(textOf(catalog)).toBe(fixture.toString('utf8'));
  });

  it('examples are copied byte for byte', () => {
    for (const name of EXAMPLE_NAMES) {
      const source = fs.readFileSync(path.join(exampleDir, name));
      expect(sha256Hex(fileOf(pack, `examples/${name}`).bytes), name).toBe(sha256Hex(source));
    }
  });

  it('demo-file.schema.json is bundleDemoFileSchema() serialised', () => {
    const expected = `${JSON.stringify(bundleDemoFileSchema(), null, 2)}\n`;
    expect(textOf(fileOf(pack, 'demo-file.schema.json').bytes)).toBe(expected);
  });
});
