// A voice asset's record, `voice/<id>.json`, and the voice states (specs/krate-demo-phase14/plan.md sections 3.10 and
// 4.2; spec FR-014, FR-018).

import * as fs from 'node:fs';
import * as fsp from 'node:fs/promises';
import * as path from 'node:path';

import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject, ValidateFunction } from 'ajv/dist/2020.js';

import type { NarrationProject, VoiceTiming } from './index.ts';

export const VOICE_ASSET_SCHEMA_VERSION = 1;

/** `urn:krate-demo:voice-asset:v1` (plan section 4.2). */
export interface VoiceAssetRecord {
  readonly schemaVersion: 1;
  readonly narrationSegmentId: string;
  readonly wav: { readonly sha256: string; readonly frames: number; readonly channels: 1 | 2;
    readonly sampleRate: 48000; readonly durationMs: number };
  readonly measured: { readonly leadingSilenceMs: number; readonly trailingSilenceMs: number; readonly peakDbfs: number };
  /** `fileName` never holds a folder. */
  readonly source: { readonly fileName: string; readonly sha256: string; readonly container: string; readonly codec: string };
  readonly textSha256: string;
  readonly tools: { readonly ffmpeg: string; readonly krateDemo: string };
}

const SCHEMA_URL = new URL('../../contracts/narration/voice-asset.schema.json', import.meta.url);

let validator: ValidateFunction | undefined;

/** The schema's validator, compiled on the first call. */
function recordValidator(): ValidateFunction {
  validator ??= new Ajv2020({ strict: true })
    .compile(JSON.parse(fs.readFileSync(SCHEMA_URL, 'utf8')) as AnySchemaObject);
  return validator;
}

/** The record, or what is wrong with it: one line that completes "<the file> ...". */
function parseRecord(text: string): VoiceAssetRecord | string {
  let value: unknown;
  try {
    value = JSON.parse(text);
  } catch {
    return 'is not JSON';
  }
  if (typeof value !== 'object' || value === null || Array.isArray(value)) return 'is not a JSON object';
  const found = 'schemaVersion' in value ? value.schemaVersion : undefined;
  if (found !== VOICE_ASSET_SCHEMA_VERSION) {
    return `has schemaVersion ${found === undefined ? 'missing' : JSON.stringify(found)}, ` +
      `this build reads ${String(VOICE_ASSET_SCHEMA_VERSION)}`;
  }
  const validate = recordValidator();
  if (!validate(value)) {
    const error = validate.errors?.[0];
    return `fails its schema at ${error?.instancePath === '' ? '/' : String(error?.instancePath)}: ${String(error?.message)}`;
  }
  return value as unknown as VoiceAssetRecord;
}

/** Version first, then the schema. */
export function readVoiceAsset(text: string): VoiceAssetRecord {
  const record = parseRecord(text);
  if (typeof record === 'string') throw new Error(`the voice record ${record}`);
  return record;
}

/** The record of the WAV with this hash, or why the voice is unusable (FR-018). */
async function recordOf(projectDir: string, narrationSegmentId: string,
  wavSha256: string): Promise<VoiceAssetRecord | string> {
  const name = `voice/${narrationSegmentId}.json`;
  let text: string;
  try {
    text = await fsp.readFile(path.join(projectDir, name), 'utf8');
  } catch (error) {
    if (error instanceof Error && 'code' in error && error.code === 'ENOENT') return `${name} is missing`;
    throw error;
  }
  const record = parseRecord(text);
  if (typeof record === 'string') return `${name} ${record}`;
  if (record.narrationSegmentId !== narrationSegmentId) {
    return `${name} names another narration segment, ${record.narrationSegmentId}`;
  }
  return record.wav.sha256 === wavSha256 ? record : `${name} names another WAV`;
}

/**
 * Every narration segment's voice state (plan section 3.10's table), by demo segment ID like `VoiceTimings`, in the
 * demo file's segment order. A good record is given with `stale` as well as with `current`.
 */
export async function voiceStates(
  project: NarrationProject,
): Promise<ReadonlyMap<string, VoiceTiming & { readonly record?: VoiceAssetRecord }>> {
  const { pm, demo } = project;
  const status = project.status ?? await pm.status();
  const states = new Map<string, VoiceTiming & { readonly record?: VoiceAssetRecord }>();
  for (const { id: demoSegmentId, narrationSegmentId } of demo.segments) {
    const ids = { narrationSegmentId, demoSegmentId };
    const artifact = status.lines.find((l) => l.kind === 'voice-audio' && l.key === narrationSegmentId)?.state;
    const entry = pm.entries().find((e) => e.kind === 'voice-audio' && e.key === narrationSegmentId);
    if (entry === undefined || artifact === undefined || artifact === 'not-recorded' || artifact === 'missing') {
      states.set(demoSegmentId, { ...ids, state: 'missing' });
      continue;
    }
    if (artifact === 'modified') {
      states.set(demoSegmentId, { ...ids, state: 'unusable', reason: 'the WAV was changed' });
      continue;
    }
    // Not modified, so the entry's hash is the hash of the WAV on disk.
    const record = await recordOf(pm.projectDir, narrationSegmentId, entry.sha256);
    if (typeof record === 'string') {
      states.set(demoSegmentId, { ...ids, state: 'unusable', reason: record });
    } else if (artifact === 'stale') {
      states.set(demoSegmentId, { ...ids, state: 'stale', record });
    } else {
      states.set(demoSegmentId, { ...ids, state: 'current', sha256: entry.sha256, durationMs: record.wav.durationMs, record });
    }
  }
  return states;
}
