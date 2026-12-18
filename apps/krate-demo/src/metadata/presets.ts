// Factory presets from the repo tree (specs/krate-demo-phase6/plan.md section 3.7; DS7, FR-030): the `.vstpreset`
// header, the listing and the join with the sidecar.

import * as fs from 'node:fs';
import * as path from 'node:path';

import { sha256Hex } from '../project/hash.ts';
import { MetadataError } from './errors.ts';
import type { AdapterView, DemoPreset, Sidecar } from './types.ts';

export interface PresetHeader { readonly classId: string; readonly version: number; readonly chunkListOffset: bigint }

/** The header's size and magic (extern/vst3sdk/public.sdk/source/vst/vstpresetfile.h:30-40). */
const HEADER_BYTES = 48;
const MAGIC = 'VST3';
const CLASS_ID_PATTERN = /^[0-9A-Fa-f]{32}$/;
const PRESET_EXTENSION = '.vstpreset';

function ascii(bytes: Uint8Array, start: number, end: number): string {
  return String.fromCharCode(...bytes.subarray(start, end));
}

/**
 * `null` = not a readable header: under 48 bytes, no `VST3` magic, a class ID that is not 32 ASCII hex characters, or
 * a chunk-list offset outside 48 <= offset < size (`readChunkList` seeks there, vstpresetfile.cpp:265-281).
 */
export function readPresetHeader(bytes: Uint8Array): PresetHeader | null {
  if (bytes.byteLength < HEADER_BYTES || ascii(bytes, 0, 4) !== MAGIC) return null;
  const classId = ascii(bytes, 8, 40);
  if (!CLASS_ID_PATTERN.test(classId)) return null;
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const chunkListOffset = view.getBigInt64(40, true);
  if (chunkListOffset < BigInt(HEADER_BYTES) || chunkListOffset >= BigInt(bytes.byteLength)) return null;
  return { classId, version: view.getInt32(4, true), chunkListOffset };
}

export interface PresetFile {
  /** `/`-separated, relative to the preset root. */
  readonly relative: string;
  readonly absolute: string;
  readonly sha256: string;
  readonly header: PresetHeader | null;
}

/** Every `*.vstpreset` below the root, recursively, ordered by `relative`; links and junctions are skipped. */
export function listPresetFiles(presetRoot: string): readonly PresetFile[] {
  const root = path.resolve(presetRoot);
  let isDirectory: boolean;
  try {
    isDirectory = fs.statSync(root).isDirectory();
  } catch {
    isDirectory = false; // missing (ENOENT, ENOTDIR): refused below, the same as a non-directory
  }
  if (!isDirectory) throw new MetadataError('preset_root_missing', `preset root ${root} does not exist or is not a directory`);

  const found: PresetFile[] = [];
  const walk = (dir: string, segments: readonly string[]): void => {
    for (const name of fs.readdirSync(dir)) {
      const absolute = path.join(dir, name);
      const stat = fs.lstatSync(absolute);
      if (stat.isSymbolicLink()) continue; // the preset tree is the repo's: a link is never followed (plan 3.7)
      if (stat.isDirectory()) {
        walk(absolute, [...segments, name]);
      } else if (stat.isFile() && name.toLowerCase().endsWith(PRESET_EXTENSION)) {
        const bytes = fs.readFileSync(absolute);
        found.push({
          relative: [...segments, name].join('/'),
          absolute,
          sha256: sha256Hex(bytes),
          header: readPresetHeader(bytes),
        });
      }
    }
  };
  walk(root, []);
  return found.sort((a, b) => (a.relative < b.relative ? -1 : a.relative > b.relative ? 1 : 0));
}

/** The file stem, and the first directory below the root (`""` for a file directly in the root). */
function treeFacts(relative: string): { readonly name: string; readonly category: string } {
  const segments = relative.split('/');
  const fileName = segments[segments.length - 1] ?? relative;
  return {
    name: fileName.slice(0, fileName.length - PRESET_EXTENSION.length),
    category: segments.length > 1 ? (segments[0] ?? '') : '',
  };
}

/**
 * Joins the sidecar's presets with the listing. Drift (an unnamed file, a missing file) is drift.ts's and runs first;
 * then, in order: `duplicate_preset_file`, `preset_unreadable`, `foreign_preset` (plan 3.7).
 */
export function joinPresets(
  sidecar: Sidecar,
  files: readonly PresetFile[],
  classId: string,
): { readonly presets: readonly DemoPreset[]; readonly adapter: AdapterView['presets'] } {
  const namedBy = new Map<string, string>();
  for (const preset of sidecar.presets) {
    const first = namedBy.get(preset.file);
    if (first !== undefined) {
      throw new MetadataError(
        'duplicate_preset_file',
        `sidecar presets ${first} and ${preset.id} both name the file ${preset.file}`,
      );
    }
    namedBy.set(preset.file, preset.id);
  }

  const byRelative = new Map(files.map((f) => [f.relative, f]));
  const presets: DemoPreset[] = [];
  const adapter: { presetId: string; path: string; sha256: string }[] = [];
  for (const preset of sidecar.presets) {
    const file = byRelative.get(preset.file);
    if (file === undefined) {
      throw new Error(`joinPresets: ${preset.file} is not in the listing; drift runs before the join (plan 3.7)`);
    }
    if (file.header === null) {
      throw new MetadataError('preset_unreadable', `preset ${preset.id}: ${file.relative} is not a readable preset header`);
    }
    if (file.header.classId !== classId) {
      throw new MetadataError(
        'foreign_preset',
        `preset ${preset.id}: ${file.relative} belongs to class ${file.header.classId}, the loaded class is ${classId}`,
      );
    }
    const { name, category } = treeFacts(file.relative);
    presets.push({
      id: preset.id,
      name,
      category,
      ...(preset.description !== undefined ? { description: preset.description } : {}),
      ...(preset.tags !== undefined ? { tags: preset.tags } : {}),
      ...(preset.useCases !== undefined ? { useCases: preset.useCases } : {}),
    });
    adapter.push({ presetId: preset.id, path: file.absolute, sha256: file.sha256 });
  }
  return { presets, adapter };
}
