// DS7, FR-030, SC-006 (gate): the `.vstpreset` header, the preset-tree listing and the join with the sidecar
// (specs/krate-demo-phase6/plan.md section 3.7, section 7.2 row `metadata-presets.test.ts`; tasks.md T017). Preset files
// are built with `presetBytes()` in a per-test temp tree. The `readSidecar` cases live in metadata-sidecar.test.ts
// (tasks.md correction 1); `preset_added` / `preset_removed` are drift.ts's (metadata-drift.test.ts, T014).

import { createHash } from 'node:crypto';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { describe, expect, it } from 'vitest';

import { MetadataError, type MetadataErrorName } from '../../src/metadata/errors.ts';
import { joinPresets, listPresetFiles, readPresetHeader } from '../../src/metadata/presets.ts';
import type { Sidecar, SidecarPreset } from '../../src/metadata/types.ts';
import { fixtureSidecar, presetBytes } from '../helpers/metadata-fixtures.ts';
import { useTempDir } from '../helpers/temp-dir.ts';

const CLASS_ID = '94C64960F7E844BEB439A0F395AF84C9';
const OTHER_CLASS_ID = 'E6E4FE57C136AA06A827A45704697E0B';

function writePreset(root: string, relative: string, bytes: Uint8Array): string {
  const file = path.join(root, ...relative.split('/'));
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, bytes);
  return file;
}

function sidecarWith(presets: readonly SidecarPreset[]): Sidecar {
  return { ...fixtureSidecar(), presets };
}

function caught(run: () => unknown): MetadataError {
  try {
    run();
  } catch (error) {
    expect(error).toBeInstanceOf(MetadataError);
    return error as MetadataError;
  }
  throw new Error('expected a MetadataError, nothing was thrown');
}

function expectRefusal(run: () => unknown, name: MetadataErrorName, ...named: readonly string[]): void {
  const error = caught(run);
  expect(error.name_).toBe(name);
  for (const text of named) expect(error.message).toContain(text);
}

describe('readPresetHeader', () => {
  it('header fields read: class ID, version and chunk-list offset', () => {
    const header = readPresetHeader(presetBytes(CLASS_ID, { version: 7, chunkListOffset: 52n, size: 80 }));
    expect(header).toEqual({ classId: CLASS_ID, version: 7, chunkListOffset: 52n });
  });

  it('a 47-byte file is not a readable header', () => {
    expect(readPresetHeader(presetBytes(CLASS_ID, { size: 47 }))).toBeNull();
    expect(readPresetHeader(presetBytes(CLASS_ID, { size: 48, chunkListOffset: 47n }))).toBeNull();
  });

  it('an offset below 48 or at or past the file size is not a readable header', () => {
    expect(readPresetHeader(presetBytes(CLASS_ID, { chunkListOffset: 47n, size: 64 }))).toBeNull();
    expect(readPresetHeader(presetBytes(CLASS_ID, { chunkListOffset: 64n, size: 64 }))).toBeNull();
    expect(readPresetHeader(presetBytes(CLASS_ID, { chunkListOffset: -1n, size: 64 }))).toBeNull();
    expect(readPresetHeader(presetBytes(CLASS_ID, { chunkListOffset: 63n, size: 64 }))?.chunkListOffset).toBe(63n);
    expect(readPresetHeader(presetBytes(CLASS_ID, { chunkListOffset: 48n, size: 64 }))?.chunkListOffset).toBe(48n);
  });

  it('a file not starting with VST3, or with a class ID that is not 32 hex characters, is not a readable header', () => {
    const magic = presetBytes(CLASS_ID);
    magic[3] = 0x34; // 'VST4'
    expect(readPresetHeader(magic)).toBeNull();
    expect(readPresetHeader(presetBytes(`${CLASS_ID.slice(0, 31)}G`))).toBeNull();
    expect(readPresetHeader(presetBytes(CLASS_ID.slice(0, 31)))).toBeNull();
  });
});

describe('listPresetFiles', () => {
  const temp = useTempDir('krate-demo-p6-presets-');

  it('root missing → preset_root_missing naming the resolved path', () => {
    const root = path.join(temp.path, 'p', 'resources', 'presets');
    expectRefusal(() => listPresetFiles(root), 'preset_root_missing', path.resolve(root));
  });

  it('a root that is a file → preset_root_missing naming the resolved path', () => {
    const root = path.join(temp.path, 'presets');
    fs.writeFileSync(root, 'not a directory');
    expectRefusal(() => listPresetFiles(root), 'preset_root_missing', path.resolve(root));
  });

  it('root with .gitkeep only → []', () => {
    const root = path.join(temp.path, 'fixture-presets');
    fs.mkdirSync(root);
    fs.writeFileSync(path.join(root, '.gitkeep'), '');
    const files = listPresetFiles(root);
    expect(files).toEqual([]);
    expect(joinPresets(sidecarWith([]), files, CLASS_ID)).toEqual({ presets: [], adapter: [] });
  });

  it('name and category from the tree; adapter path absolute with the file SHA-256', () => {
    const root = path.join(temp.path, 'presets');
    const init = presetBytes(CLASS_ID, { version: 1, size: 64 });
    const kick = presetBytes(CLASS_ID, { version: 1, size: 72 });
    const rumble = presetBytes(CLASS_ID, { version: 1, size: 96 });
    const initFile = writePreset(root, 'Init.vstpreset', init);
    const kickFile = writePreset(root, 'Kicks/Deep Kick.vstpreset', kick);
    const rumbleFile = writePreset(root, 'Sub/Low/Rumble.vstpreset', rumble);
    writePreset(root, 'Kicks/readme.txt', new Uint8Array([1, 2, 3]));

    const files = listPresetFiles(root);
    expect(files.map((f) => f.relative).sort()).toEqual([
      'Init.vstpreset',
      'Kicks/Deep Kick.vstpreset',
      'Sub/Low/Rumble.vstpreset',
    ]);
    for (const f of files) {
      expect(path.isAbsolute(f.absolute)).toBe(true);
      expect(f.header).toEqual({ classId: CLASS_ID, version: 1, chunkListOffset: 48n });
    }

    const sidecar = sidecarWith([
      { id: 'preset.init', file: 'Init.vstpreset' },
      { id: 'preset.deep-kick', file: 'Kicks/Deep Kick.vstpreset', description: 'A deep kick.', tags: ['kick'], useCases: ['A four-on-the-floor pattern.'] },
      { id: 'preset.rumble', file: 'Sub/Low/Rumble.vstpreset' },
    ]);
    const joined = joinPresets(sidecar, files, CLASS_ID);

    const byId = new Map(joined.presets.map((p) => [p.id, p]));
    expect(byId.get('preset.init')).toEqual({ id: 'preset.init', name: 'Init', category: '' });
    expect(byId.get('preset.deep-kick')).toEqual({
      id: 'preset.deep-kick',
      name: 'Deep Kick',
      category: 'Kicks',
      description: 'A deep kick.',
      tags: ['kick'],
      useCases: ['A four-on-the-floor pattern.'],
    });
    expect(byId.get('preset.rumble')).toEqual({ id: 'preset.rumble', name: 'Rumble', category: 'Sub' });
    expect(joined.presets).toHaveLength(3);

    const sha = (bytes: Uint8Array): string => createHash('sha256').update(bytes).digest('hex');
    const adapter = new Map(joined.adapter.map((a) => [a.presetId, a]));
    expect(joined.adapter).toHaveLength(3);
    expect(adapter.get('preset.init')).toEqual({ presetId: 'preset.init', path: initFile, sha256: sha(init) });
    expect(adapter.get('preset.deep-kick')).toEqual({ presetId: 'preset.deep-kick', path: kickFile, sha256: sha(kick) });
    expect(adapter.get('preset.rumble')).toEqual({ presetId: 'preset.rumble', path: rumbleFile, sha256: sha(rumble) });
    for (const a of joined.adapter) expect(path.isAbsolute(a.path)).toBe(true);
  });

  it('a link inside the root is skipped and not followed', () => {
    const root = path.join(temp.path, 'presets');
    writePreset(root, 'Kicks/Kick.vstpreset', presetBytes(CLASS_ID));
    const outside = path.join(temp.path, 'elsewhere');
    writePreset(outside, 'Stray.vstpreset', presetBytes(CLASS_ID));
    temp.junction(path.join(root, 'Linked'), outside);
    expect(fs.existsSync(path.join(root, 'Linked', 'Stray.vstpreset'))).toBe(true);

    expect(listPresetFiles(root).map((f) => f.relative)).toEqual(['Kicks/Kick.vstpreset']);
  });
});

describe('joinPresets', () => {
  const temp = useTempDir('krate-demo-p6-presets-');

  it('47-byte file → preset_unreadable naming the file', () => {
    const root = path.join(temp.path, 'presets');
    writePreset(root, 'Kicks/Short.vstpreset', presetBytes(CLASS_ID, { size: 47 }));
    const files = listPresetFiles(root);
    expect(files).toHaveLength(1);
    expect(files[0]?.header).toBeNull();
    expectRefusal(
      () => joinPresets(sidecarWith([{ id: 'preset.short', file: 'Kicks/Short.vstpreset' }]), files, CLASS_ID),
      'preset_unreadable',
      'Kicks/Short.vstpreset',
    );
  });

  it('other class → foreign_preset naming the file', () => {
    const root = path.join(temp.path, 'presets');
    writePreset(root, 'Kicks/Kick.vstpreset', presetBytes(CLASS_ID));
    writePreset(root, 'Sub/Alien.vstpreset', presetBytes(OTHER_CLASS_ID));
    const sidecar = sidecarWith([
      { id: 'preset.kick', file: 'Kicks/Kick.vstpreset' },
      { id: 'preset.alien', file: 'Sub/Alien.vstpreset' },
    ]);
    expectRefusal(() => joinPresets(sidecar, listPresetFiles(root), CLASS_ID), 'foreign_preset', 'Sub/Alien.vstpreset');
  });

  it('two sidecar presets naming one file → duplicate_preset_file naming both IDs and the file', () => {
    const root = path.join(temp.path, 'presets');
    writePreset(root, 'Kicks/Kick.vstpreset', presetBytes(CLASS_ID));
    const sidecar = sidecarWith([
      { id: 'preset.kick-a', file: 'Kicks/Kick.vstpreset' },
      { id: 'preset.kick-b', file: 'Kicks/Kick.vstpreset' },
    ]);
    expectRefusal(
      () => joinPresets(sidecar, listPresetFiles(root), CLASS_ID),
      'duplicate_preset_file',
      'preset.kick-a',
      'preset.kick-b',
      'Kicks/Kick.vstpreset',
    );
  });
});
