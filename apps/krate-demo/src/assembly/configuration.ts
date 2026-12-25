// The user's settings, `render-configuration.json` (specs/krate-demo-phase15/plan.md sections 3.2, 4.1; FR-058, FR-062,
// FR-069, FR-071): read, completed with the defaults, and compared with those of a recorded assembly.

import * as fs from 'node:fs/promises';
import * as path from 'node:path';

import { canonicalJson } from '../project/canonical.ts';
import { DEFAULT_RENDER_SETTINGS } from './constants.ts';
import { cleanText } from './cues.ts';
import type { EffectiveSettings, RecordedAssembly, Size, StaleArtifact } from './index.ts';
import { renderConfigurationProblem, versionMismatch } from './schemas.ts';

export const RENDER_CONFIGURATION_FILE = 'render-configuration.json';

/** The document as the user writes it (contracts/assembly/render-configuration.schema.json). */
export interface RenderConfigurationFile extends Partial<Omit<EffectiveSettings, 'output'>> {
  readonly schemaVersion: 1;
  readonly output?: { readonly size?: Size; readonly frameRate?: 30 | 60; readonly codec?: 'h264' | 'hevc' };
}
export type RenderConfigurationRead =
  /** A missing file is `{ schemaVersion: 1 }`, so every default applies. */
  | { readonly ok: true; readonly configuration: RenderConfigurationFile }
  | { readonly ok: false; readonly pointer: string; readonly message: string };

/** One line: JSON.parse quotes the text, line breaks included. */
function messageOf(error: unknown): string {
  return cleanText(error instanceof Error ? error.message : String(error));
}

/** The reading order of `readRunConfiguration` (src/engine/run-configuration.ts): bytes, UTF-8 and JSON, version, schema. */
export async function readRenderConfiguration(projectDir: string): Promise<RenderConfigurationRead> {
  let bytes: Uint8Array;
  try {
    bytes = await fs.readFile(path.join(projectDir, RENDER_CONFIGURATION_FILE));
  } catch (error) {
    if (error instanceof Error && 'code' in error && error.code === 'ENOENT') {
      return { ok: true, configuration: { schemaVersion: 1 } };
    }
    return { ok: false, pointer: '', message: `could not be read: ${messageOf(error)}` };
  }

  let value: unknown;
  try {
    value = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes));
  } catch (error) {
    return { ok: false, pointer: '', message: `not UTF-8 JSON: ${messageOf(error)}` };
  }
  const problem = renderConfigurationProblem(value);
  if (problem !== null) return { ok: false, ...problem };
  return { ok: true, configuration: value as RenderConfigurationFile }; // the schema has accepted its shape
}

/** The closing lines are cleaned, and one that is then empty is left out: a snapshot may have an empty vendor. */
export function effectiveSettings(file: RenderConfigurationFile,
  plugin: { readonly name: string; readonly vendor: string }): EffectiveSettings {
  const defaults = DEFAULT_RENDER_SETTINGS;
  return {
    openingTitleMs: file.openingTitleMs ?? defaults.openingTitleMs,
    closingCardMs: file.closingCardMs ?? defaults.closingCardMs,
    sectionTitleMs: file.sectionTitleMs ?? defaults.sectionTitleMs,
    closingLines: (file.closingLines ?? [plugin.name, plugin.vendor]).map(cleanText).filter((line) => line !== ''),
    drawSubtitles: file.drawSubtitles ?? defaults.drawSubtitles,
    voiceLevelDb: file.voiceLevelDb ?? defaults.voiceLevelDb,
    pluginLevelDb: file.pluginLevelDb ?? defaults.pluginLevelDb,
    loweringDb: file.loweringDb ?? defaults.loweringDb,
    targetLufs: file.targetLufs ?? defaults.targetLufs,
    truePeakDbtp: file.truePeakDbtp ?? defaults.truePeakDbtp,
    output: { ...defaults.output, ...file.output },
  };
}

/** The names of the members whose effective values differ. */
export function changedSettings(recorded: EffectiveSettings, now: EffectiveSettings): readonly string[] {
  const members = Object.keys(now) as (keyof EffectiveSettings)[];
  return members.filter((member) => canonicalJson(recorded[member]) !== canonicalJson(now[member]));
}

/** The subtitles depend on one setting only, the length of the opening title: it moves every cue (FR-062). */
export function staleArtifacts(recorded: RecordedAssembly, now: EffectiveSettings): readonly StaleArtifact[] {
  const assemblyAndVideo = (reason: string): readonly StaleArtifact[] =>
    [{ kind: 'assembly-config', reason }, { kind: 'final-video', reason }];
  switch (recorded.kind) {
    case 'none':
      return [];
    case 'other_version':
      return assemblyAndVideo(`the recorded assembly has ${versionMismatch(recorded.found)}`);
    case 'unreadable':
      return assemblyAndVideo(`the recorded assembly cannot be read: ${recorded.message}`);
    case 'readable': {
      const changed = changedSettings(recorded.assembly.settings, now);
      if (changed.length === 0) return [];
      const subtitles: readonly StaleArtifact[] = changed.includes('openingTitleMs')
        ? [{ kind: 'subtitles', reason: 'setting changed: openingTitleMs' }] : [];
      return [...subtitles, ...assemblyAndVideo(`setting changed: ${changed.join(', ')}`)];
    }
  }
}
