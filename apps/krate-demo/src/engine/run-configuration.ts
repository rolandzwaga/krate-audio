// The run configuration (specs/krate-demo-phase10/spec.md DS3, FR-009 to FR-011, FR-074; plan section 3.2): the
// project root's `run-configuration.json`, `urn:krate-demo:run-configuration:v1`. Not a project kind; its raw bytes'
// hash is `runConfigurationSha256`. Its `audibleWindowMs` is the take's audible window (default 250), not the
// validator limit `LIMITS.audibleWindowMs` (src/validator/limits.ts:11), which the engine never imports (Q5).
// Signatures frozen by tasks.md T002; bodies are T030's.

import { createHash } from 'node:crypto';
import * as path from 'node:path';

import { resolveConfiguration } from '../capture/configuration.ts';
import { CaptureRefusal } from '../capture/errors.ts';
import type { CaptureConfigurationInput } from '../capture/types.ts';
import type { SeedFile, ZoomSeedDescriptor } from '../host/types.ts';
import type { RunConfiguration } from '../validator/host-profile.ts';
import { nodeEngineFs } from './fs.ts';
import type { EngineFs } from './fs.ts';
import { validatorFor } from './schemas.ts';

/** At the project root. */
export const RUN_CONFIGURATION_FILE = 'run-configuration.json';

export interface RunConfigurationFile {
  readonly schemaVersion: 1;
  readonly process: RunConfiguration;                 // src/validator/host-profile.ts:30
  readonly capture: CaptureConfigurationInput;        // src/capture/types.ts:24-31
  readonly seeds?: readonly SeedFile[];               // src/host/types.ts:18-23
  readonly zoomSeed?: ZoomSeedDescriptor;             // src/host/types.ts:24
  readonly retries: number;                           // 0..3, default 1
  /** The take's audible window (DS9): an integer >= 0, default 250. Not `LIMITS.audibleWindowMs` (Q5). */
  readonly audibleWindowMs: number;
}

export type RunConfigurationRead =
  | { readonly ok: true; readonly configuration: RunConfigurationFile; readonly sha256: string; readonly path: string }
  | { readonly ok: false; readonly reason: 'missing' | 'unreadable' | 'invalid'; readonly path: string;
      readonly pointer?: string; readonly message: string };

const SUPPORTED_VERSION = 1;
const DEFAULT_RETRIES = 1;
/** The take's audible window default (user ruling 2026-12-19, FR-074); unrelated to the validator's 1000 ms limit. */
const DEFAULT_AUDIBLE_WINDOW_MS = 250;

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function messageOf(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

/** RFC 6901 escaping of one reference token. */
function pointerToken(key: string): string {
  return key.replaceAll('~', '~0').replaceAll('/', '~1');
}

/** The member `resolveConfiguration` named in its refusal (`{ member }`, src/capture/configuration.ts:82-84). */
function refusedMember(refusal: CaptureRefusal): string {
  const data = refusal.data;
  return isRecord(data) && typeof data['member'] === 'string' ? data['member'] : '';
}

/** Plan section 3.2's reading order: bytes, fatal UTF-8 and JSON, the version, the schema, the capture rules, defaults. */
export async function readRunConfiguration(projectDir: string, fs: EngineFs = nodeEngineFs): Promise<RunConfigurationRead> {
  const file = path.join(projectDir, RUN_CONFIGURATION_FILE);
  const invalid = (pointer: string, message: string): RunConfigurationRead =>
    ({ ok: false, reason: 'invalid', path: file, pointer, message });

  let bytes: Uint8Array;
  try {
    bytes = await fs.readFile(file);
  } catch (error) {
    if (error instanceof Error && 'code' in error && error.code === 'ENOENT') {
      return { ok: false, reason: 'missing', path: file, message: `${RUN_CONFIGURATION_FILE} does not exist` };
    }
    return { ok: false, reason: 'unreadable', path: file, message: `could not be read: ${messageOf(error)}` };
  }

  let value: unknown;
  try {
    value = JSON.parse(new TextDecoder('utf-8', { fatal: true }).decode(bytes));
  } catch (error) {
    return invalid('', `not UTF-8 JSON: ${messageOf(error)}`);
  }
  if (!isRecord(value)) return invalid('', 'not a JSON object');

  // FR-069: the version alone, before the schema runs.
  const version = value['schemaVersion'];
  if (version !== SUPPORTED_VERSION) {
    const found = version === undefined ? 'missing' : JSON.stringify(version);
    return invalid('/schemaVersion', `schemaVersion ${found}, this build reads ${String(SUPPORTED_VERSION)}`);
  }

  const validate = validatorFor('urn:krate-demo:run-configuration:v1');
  if (!validate(value)) {
    const first = validate.errors?.[0];
    if (first === undefined) return invalid('', 'does not match urn:krate-demo:run-configuration:v1');
    const params: Record<string, unknown> = first.params;
    const extra = typeof params['additionalProperty'] === 'string' ? ` (${params['additionalProperty']})` : '';
    return invalid(first.instancePath, `${first.message ?? 'is invalid'}${extra}`);
  }

  // The capture's own range rules keep one owner (plan section 4.1): its refusal names the member.
  try {
    resolveConfiguration(value['capture']);
  } catch (error) {
    if (!(error instanceof CaptureRefusal)) throw error;
    const member = refusedMember(error);
    return invalid(member === '' ? '/capture' : `/capture/${pointerToken(member)}`, error.message);
  }

  // The schema has accepted every member's shape; the casts below restate it.
  const configuration: RunConfigurationFile = {
    schemaVersion: SUPPORTED_VERSION,
    process: value['process'] as RunConfiguration,
    capture: value['capture'] as CaptureConfigurationInput,
    ...(value['seeds'] === undefined ? {} : { seeds: value['seeds'] as readonly SeedFile[] }),
    ...(value['zoomSeed'] === undefined ? {} : { zoomSeed: value['zoomSeed'] as ZoomSeedDescriptor }),
    retries: (value['retries'] as number | undefined) ?? DEFAULT_RETRIES,
    audibleWindowMs: (value['audibleWindowMs'] as number | undefined) ?? DEFAULT_AUDIBLE_WINDOW_MS,
  };
  const sha256 = createHash('sha256').update(bytes).digest('hex');
  return { ok: true, configuration, sha256, path: file };
}
