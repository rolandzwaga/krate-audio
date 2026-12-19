// The capture record's writer and reader and the take log (specs/krate-demo-phase9/plan.md section 3.11; FR-051,
// FR-052, FR-060, FR-066; DS9). The record is checked against contracts/capture/capture-record.schema.json by Ajv2020
// strict, compiled once per process and resolved from import.meta.url (the route of src/host/schemas.ts:82-111).

import { randomBytes } from 'node:crypto';
import * as fs from 'node:fs';
import * as nodePath from 'node:path';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { ValidateFunction } from 'ajv/dist/2020.js';
import type { Clock } from '../host/clock.ts';
import type { HostEvent } from '../host/types.ts';
import type { ProgressReport } from './progress.ts';
import type { CaptureRecord, TakeState } from './types.ts';
import { measurementForLog } from './win32-query.ts';
import type { WindowMeasurement } from './win32-query.ts';

export const CAPTURE_RECORD_SCHEMA_ID = 'urn:krate-demo:capture-record:v1';

const SCHEMA_URL = new URL('../../contracts/capture/capture-record.schema.json', import.meta.url);
const SUPPORTED_VERSION = 1;

/** A record the reader or writer refuses: a version other than 1, or text that is not a record of the schema. */
export type CaptureRecordErrorName = 'capture_record_version' | 'capture_record_invalid';

/** The machine name in `name_`, the plain-text reason in `message` (the `src/host/errors.ts` pattern). */
export class CaptureRecordError extends Error {
  readonly name_: CaptureRecordErrorName;

  constructor(name: CaptureRecordErrorName, message: string) {
    super(message);
    this.name = 'CaptureRecordError';
    this.name_ = name;
  }
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

let validator: ValidateFunction | undefined;

/** The schema's validator, compiled on the first call and shared by every later one. */
function recordValidator(): ValidateFunction {
  if (validator === undefined) {
    const schema: unknown = JSON.parse(fs.readFileSync(SCHEMA_URL, 'utf8'));
    if (!isRecord(schema)) throw new Error(`${SCHEMA_URL.href} is not a JSON object`);
    validator = new Ajv2020({ strict: true, allErrors: true }).compile(schema);
  }
  return validator;
}

/** Undefined when the value is a record of the schema, else the first errors as `<instance path> <message>`. */
function schemaProblem(value: unknown): string | undefined {
  const validate = recordValidator();
  if (validate(value)) return undefined;
  const errors = (validate.errors ?? []).slice(0, 5).map((e) => {
    const extra = e.keyword === 'additionalProperties' ? ` (${String(e.params.additionalProperty)})` : '';
    return `${e.instancePath === '' ? '/' : e.instancePath} ${e.message ?? e.keyword}${extra}`;
  });
  return errors.length === 0 ? 'failed its schema' : errors.join('; ');
}

/** Validates against the schema, then writes through a temporary file in the same directory and a rename. */
export function writeCaptureRecord(path: string, record: CaptureRecord): void {
  const problem = schemaProblem(record);
  if (problem !== undefined) {
    throw new CaptureRecordError('capture_record_invalid', `the capture record for ${path} fails its schema: ${problem}`);
  }
  const text = `${JSON.stringify(record, null, 2)}\n`;
  // `<target>.<pid>.<8 hex>.tmp` beside the target, so the rename never crosses a volume (src/cli/validate.ts:45-47).
  const tmp = nodePath.join(nodePath.dirname(path),
    `${nodePath.basename(path)}.${String(process.pid)}.${randomBytes(4).toString('hex')}.tmp`);
  try {
    fs.writeFileSync(tmp, text, 'utf8');
    fs.renameSync(tmp, path);
  } catch (error) {
    fs.rmSync(tmp, { force: true });
    throw error;
  }
}

/** Refuses any `schemaVersion` but 1 by name (`capture_record_version`) before the schema runs, then validates. */
export function readCaptureRecord(path: string): CaptureRecord {
  let value: unknown;
  try {
    value = JSON.parse(fs.readFileSync(path, 'utf8'));
  } catch (error) {
    if (!(error instanceof SyntaxError)) throw error;
    throw new CaptureRecordError('capture_record_invalid', `${path} is not JSON: ${error.message}`);
  }
  if (!isRecord(value)) throw new CaptureRecordError('capture_record_invalid', `${path} is not a JSON object`);
  if (value.schemaVersion !== SUPPORTED_VERSION) {
    throw new CaptureRecordError('capture_record_version',
      `${path} has schemaVersion ${value.schemaVersion === undefined ? 'missing' : JSON.stringify(value.schemaVersion)}; this reader reads ${String(SUPPORTED_VERSION)} only`);
  }
  const problem = schemaProblem(value);
  if (problem !== undefined) {
    throw new CaptureRecordError('capture_record_invalid', `${path} is not a capture record: ${problem}`);
  }
  return value as unknown as CaptureRecord;
}

/**
 * The take log: append-only JSON lines, one per call, each stamped with the clock's time. It carries exactly the screen
 * positions DS9 and FR-035 allow: the FFmpeg offsets in a `tool` line and the slate's position inside the frame.
 */
export class TakeLog {
  readonly #path: string;
  readonly #clock: Clock;

  constructor(path: string, clock: Clock) {
    this.#path = path;
    this.#clock = clock;
  }

  /** One line per call (`fs.appendFileSync`: a take writes at most a few hundred lines, plan 3.11). */
  #append(line: Record<string, unknown>): void {
    fs.appendFileSync(this.#path, `${JSON.stringify({ t: this.#clock.now(), ...line })}\n`, 'utf8');
  }

  /** `type: 'progress'`. */
  progress(report: ProgressReport): void {
    this.#append({ type: 'progress', ...report });
  }

  /** `{ t, type: 'state', from, to }`. */
  state(from: TakeState, to: TakeState): void {
    this.#append({ type: 'state', from, to });
  }

  /** `type: 'host_event'`: a host event the controller acted on. */
  hostEvent(event: HostEvent): void {
    this.#append({ type: 'host_event', method: event.method, params: event.params });
  }

  /** `{ exe, args, type: 'tool' }`: the recorder's full arguments, region offsets included, go here and only here. */
  tool(exe: string, args: readonly string[]): void {
    this.#append({ type: 'tool', exe, args });
  }

  /** `type: 'window'`, through `measurementForLog` (no position, no monitor edge). */
  window(when: 'start' | 'finish', m: WindowMeasurement): void {
    this.#append({ type: 'window', when, ...measurementForLog(m) });
  }

  /** `type: 'slate_position'`: the slate's sub-rectangle inside the frame (FR-035). */
  slatePosition(
    slateId: number,
    position: { readonly x: number; readonly y: number },
    size: { readonly width: number; readonly height: number },
  ): void {
    this.#append({ type: 'slate_position', slateId, position: { x: position.x, y: position.y },
      size: { width: size.width, height: size.height } });
  }

  /** `type: 'outputs'`: adapter 0's outputs, on a failed region check only (R3). */
  outputs(
    list: readonly { readonly index: number; readonly deviceName: string; readonly width: number; readonly height: number;
      readonly primary: boolean }[],
  ): void {
    this.#append({ type: 'outputs', outputs: list.map((o) => ({ index: o.index, deviceName: o.deviceName,
      width: o.width, height: o.height, primary: o.primary })) });
  }

  /** `type: 'stderr_tail'`, at the end. */
  stderrTail(text: string): void {
    this.#append({ type: 'stderr_tail', text });
  }
}
