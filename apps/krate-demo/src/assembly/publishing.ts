// The publishing presets, `publishing/<id>.json` (specs/krate-demo-phase22/plan.md section 3.9; FR-040, FR-044, FR-048):
// read, laid over the settings of the project, and compared with those of a recorded export.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

import { changedSettings } from './configuration.ts';
import type { RenderConfigurationFile } from './configuration.ts';
import { cleanText } from './cues.ts';
import type { EffectiveSettings, RecordedAssembly, Size, StaleArtifact } from './index.ts';
import { publishingPresetProblem, versionMismatch } from './schemas.ts';

/** The document (contracts/assembly/publishing-preset.schema.json). */
export interface PublishingPreset {
  readonly schemaVersion: 1; readonly id: string; readonly destination: string;
  readonly output: EffectiveSettings['output']; readonly aspectRatio: '16:9' | '9:16' | '1:1';
  readonly audioBitRate: 128000 | 256000 | 384000; readonly targetLufs: number; readonly truePeakDbtp: number;
  readonly maxDurationMs: number;
  readonly source: { readonly urls: readonly string[]; readonly readOn: string; readonly note?: string };
}
export type PresetRead =
  | { readonly ok: true; readonly preset: PublishingPreset }
  /** `file` is `publishing/<id>.json`, whatever the folder. */
  | { readonly ok: false; readonly file: string; readonly pointer: string; readonly message: string };

export const DEFAULT_PUBLISHING_DIR: string = fileURLToPath(new URL('../../publishing/', import.meta.url));

/** One line: JSON.parse quotes the text, line breaks included. */
function messageOf(error: unknown): string {
  return cleanText(error instanceof Error ? error.message : String(error));
}

/** The IDs are the `<id>.json` names of the folder, in ordinal order. */
export function presetIds(dir: string): readonly string[] {
  return fs.readdirSync(dir, { withFileTypes: true })
    .filter((entry) => entry.isFile() && path.extname(entry.name) === '.json')
    .map((entry) => path.basename(entry.name, '.json'))
    .sort();
}

/**
 * Bytes, UTF-8 and JSON, version, schema, and `id` equal to the name. An ID that `presetIds` does not give is not used
 * in a path: `status` has its ID from the manifest.
 */
export function readPreset(dir: string, id: string): PresetRead {
  const refused = (pointer: string, message: string): PresetRead =>
    ({ ok: false, file: `publishing/${id}.json`, pointer, message });

  let bytes: Uint8Array;
  try {
    if (!presetIds(dir).includes(id)) return refused('', 'does not exist');
    bytes = fs.readFileSync(path.join(dir, `${id}.json`));
  } catch (error) {
    return refused('', `could not be read: ${messageOf(error)}`);
  }

  let value: unknown;
  try {
    value = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes));
  } catch (error) {
    return refused('', `not UTF-8 JSON: ${messageOf(error)}`);
  }
  const problem = publishingPresetProblem(value);
  if (problem !== null) return refused(problem.pointer, problem.message);
  const preset = value as PublishingPreset; // the schema has accepted its shape
  if (preset.id !== id) return refused('/id', `must be ${JSON.stringify(id)}, the name of the file`);
  return { ok: true, preset };
}

/** Output, loudness and true peak are the preset's, every other member is the project's. */
export function publishedSettings(project: EffectiveSettings, preset: PublishingPreset): EffectiveSettings {
  const { output, targetLufs, truePeakDbtp } = preset;
  return { ...project, output, targetLufs, truePeakDbtp };
}

function valueText(value: number | string | Size): string {
  return typeof value === 'object' ? `${String(value.width)} x ${String(value.height)}` : String(value);
}

/** One entry for each member that the user's file sets and the preset sets too, also when both values are equal (FR-044). */
export function replacedMembers(file: RenderConfigurationFile, preset: PublishingPreset):
  readonly { readonly member: string; readonly project: string; readonly preset: string }[] {
  const members = [
    ['targetLufs', file.targetLufs, preset.targetLufs],
    ['truePeakDbtp', file.truePeakDbtp, preset.truePeakDbtp],
    ['output.size', file.output?.size, preset.output.size],
    ['output.frameRate', file.output?.frameRate, preset.output.frameRate],
    ['output.codec', file.output?.codec, preset.output.codec],
  ] as const;
  return members.flatMap(([member, project, replacement]) =>
    project === undefined ? [] : [{ member, project: valueText(project), preset: valueText(replacement) }]);
}

/**
 * What `status` reports as stale of the preset `key`. `now` holds the preset's values already (`publishedSettings`). An
 * assembly that cannot be compared is itself `modified`, so only the other three are named (FR-048).
 */
export function publishedStale(key: string, recorded: RecordedAssembly, now: EffectiveSettings, audioBitRate: number):
  readonly StaleArtifact[] {
  const others = (reason: string): readonly StaleArtifact[] => [
    { kind: 'published-subtitles', key, reason },
    { kind: 'published-thumbnail', key, reason },
    { kind: 'published-video', key, reason },
  ];
  switch (recorded.kind) {
    case 'none':
      return [];
    case 'other_version':
      return others(`the recorded assembly has ${versionMismatch(recorded.found)}`);
    case 'unreadable':
      return others(`the recorded assembly cannot be read: ${recorded.message}`);
    case 'readable': {
      const { format, settings } = recorded.assembly;
      const changed = [...changedSettings(settings, now), ...(format.audioBitRate === audioBitRate ? [] : ['audioBitRate'])];
      if (changed.length === 0) return [];
      const reason = `setting changed: ${changed.join(', ')}`;
      return [{ kind: 'published-assembly', key, reason }, ...others(reason)];
    }
  }
}
