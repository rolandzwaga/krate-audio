// The Profundum pack (specs/krate-demo-phase8/tasks.md T041, corrections 4 and 5; plan section 7.2, PD8, PD14; spec
// SC-002, SC-004's Profundum case, SC-007, SC-008): buildPack over the Phase 7 byte copy of the lane-P6 snapshot and the
// committed Profundum examples returns the five parts, its catalog validates and lists the snapshot's counts, agrees with
// the validator's tables, carries the same two documents as the example pack, and names no machine, user or path.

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
import { readSnapshot } from '../../src/metadata/snapshot.ts';
import { sha256Hex } from '../../src/project/hash.ts';
import { tables } from '../../src/validator/tables.ts';
import { examplePackInput } from '../helpers/authoring-fixtures.ts';
import { DEMO_FILES_DIR } from '../helpers/demo-files.ts';

const AUTHORING_DIR = fileURLToPath(new URL('../../authoring/', import.meta.url));
const EXAMPLES_DIR = fileURLToPath(new URL('../../authoring/examples/profundum/', import.meta.url));
const SNAPSHOT_FILE = path.join(DEMO_FILES_DIR, 'profundum', 'plugin-metadata.json');
const SNAPSHOT_SHA256 = 'd76dcdf0e15820902f8a7b1c4989e66d7e1619781df9e1feec14018b2f57d7d8';

const snapshot = readSnapshot(SNAPSHOT_FILE);
const snapshotSha256 = sha256Hex(fs.readFileSync(SNAPSHOT_FILE));

const ordinal = (a: string, b: string): number => (a < b ? -1 : a > b ? 1 : 0);

let pack: readonly PackFile[] = [];
let examplePack: readonly PackFile[] = [];

beforeAll(() => {
  // The default examples root: `apps/krate-demo/authoring/examples/`.
  pack = buildPack({
    snapshot,
    snapshotSha256,
    pluginBuild: { pluginVersion: snapshot.build.pluginVersion, bundleSha256: snapshot.build.bundleSha256 },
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

describe('buildPack (the Profundum pack, T041)', () => {
  it('the snapshot copy is the Phase 7 fixture, by hash', () => {
    expect(snapshotSha256).toBe(SNAPSHOT_SHA256);
    expect(snapshot.plugin.id).toBe('profundum');
  });

  it('SC-002 buildPack returns all five parts and catalog.json validates', () => {
    const examples = fs.readdirSync(EXAMPLES_DIR).sort(ordinal);
    expect(examples.length).toBeGreaterThan(0);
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
    const sentinels = [
      os.hostname(),
      os.userInfo().username,
      ...snapshot.adapter.presets.flatMap((p) => spellings(p.path)),
      ...spellings(snapshot.build.module),
    ].filter((s) => s.length > 0);
    expect(snapshot.adapter.presets).toHaveLength(73);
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
});
