// SC-026, the gate half: every message the gate's host sessions carried validates against the host protocol schemas
// (specs/krate-demo-phase5/spec.md SC-026; plan.md section 7.4 row `host-gate-messages.test.ts`, section 7.1 "Message
// log for SC-026", section 8 "Gate lanes"; tasks.md T041).
//
// Opt-in: collected only by vitest.host.config.ts (`npm run test:host`, plan PD17). The NATIVE lane (and CI
// `native-windows`) creates a directory under the OS temp directory, points KRATE_DEMO_HOST_MESSAGE_DIR at it, runs the
// host gate shards (host_test_support.h: InMemoryTransport appends every line in either direction to
// `<dir>/<case>-<pid>-<n>.jsonl` as `{"dir": "out"|"in", "line": <the line as a string>}`), then runs this file with the
// same variable.
//
// Rules (plan section 7.4, binding): every `out` line validates with `validateIncoming` (a response by the method of the
// logged request with its id, a notification by its own method) and every `in` line with the request schemas, both
// Ajv2020 strict over the real schemas (src/host/schemas.ts); the run fails when the directory is missing or empty or
// holds no `host.ready`, no `host.heartbeat`, no error response or no `schedule.applied`, so a lane that lost the logs
// cannot pass; a failure names the file, the line number and the Ajv path.
//
// One reading of the row (recorded in the T041 notes): the gate cases feed the host deliberately invalid requests (a
// value of 1.5 and a `param` entry without `transition`, plan section 7.1 row SC-005; a line that is not JSON, row
// FR-054; a wrong or missing `protocol`, the error fixtures). Those `in` lines cannot validate. Such a line passes only
// when the host refused it in the same file after it: by an error response carrying the line's id, or, when the id
// cannot be read (not JSON, no integer id), by an error response with `id: null` or `host.exiting {reason:
// "framing_error"}`. Every `out` line validates without exception.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { beforeAll, describe, expect, it } from 'vitest';

import { METHODS, type HostMethod } from '../../src/host/protocol.ts';
import { loadProtocolValidators, type ProtocolValidators, type SchemaCheck } from '../../src/host/schemas.ts';
import { requireRealHostEnv } from './real-host-env.ts';

const env = requireRealHostEnv(['KRATE_DEMO_HOST_MESSAGE_DIR']);
const MESSAGE_DIR = env.KRATE_DEMO_HOST_MESSAGE_DIR ?? '';

/** One record of a message log: its file, 1-based line number, direction and the raw line it carried. */
interface LogRecord {
  readonly file: string;
  readonly lineNumber: number;
  readonly dir: 'in' | 'out';
  readonly line: string;
  /** The parsed line, or undefined when it is not JSON. */
  readonly message: unknown;
}

/** What the scan found: the failures (file:line: reason) and the evidence kinds it saw on `out` lines. */
interface ScanResult {
  readonly files: readonly string[];
  readonly recordCount: number;
  readonly failures: readonly string[];
  readonly seen: {
    hostReady: number;
    hostHeartbeat: number;
    errorResponse: number;
    scheduleApplied: number;
    refusedInvalidRequests: number;
  };
}

function isObject(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function isHostMethod(value: unknown): value is HostMethod {
  return typeof value === 'string' && (METHODS as readonly string[]).includes(value);
}

/** A request id the host can echo: a non-negative safe integer (common.schema.json `requestId`). */
function readableId(message: unknown): number | undefined {
  if (!isObject(message)) return undefined;
  const id = message.id;
  return typeof id === 'number' && Number.isSafeInteger(id) && id >= 0 ? id : undefined;
}

function isNotification(message: unknown, method: string): boolean {
  return isObject(message) && message.method === method && !('id' in message);
}

function isErrorResponse(message: unknown): message is Record<string, unknown> & { id: unknown } {
  return isObject(message) && 'error' in message && 'id' in message && !('method' in message);
}

function describeCheck(check: SchemaCheck): string {
  if (check.ok) return 'ok';
  return `Ajv path "${check.path === '' ? '/' : check.path}": ${check.message}`;
}

function parseJson(text: string): { ok: true; value: unknown } | { ok: false } {
  try {
    return { ok: true, value: JSON.parse(text) as unknown };
  } catch {
    return { ok: false };
  }
}

/** Reads every `.jsonl` file of `dir` (sorted by name) into records; malformed records are failures. */
function readLogs(dir: string, failures: string[]): { files: string[]; records: LogRecord[][] } {
  if (!fs.existsSync(dir) || !fs.statSync(dir).isDirectory()) {
    throw new Error(`KRATE_DEMO_HOST_MESSAGE_DIR ${dir} is not a directory: the lane lost the gate's message logs`);
  }
  const files = fs
    .readdirSync(dir, { withFileTypes: true })
    .filter((entry) => entry.isFile() && entry.name.endsWith('.jsonl'))
    .map((entry) => entry.name)
    .sort();
  if (files.length === 0) {
    throw new Error(`KRATE_DEMO_HOST_MESSAGE_DIR ${dir} holds no .jsonl file: the gate wrote no message log`);
  }

  const perFile: LogRecord[][] = [];
  for (const file of files) {
    const records: LogRecord[] = [];
    const text = fs.readFileSync(path.join(dir, file), 'utf8');
    const lines = text.split('\n');
    for (let index = 0; index < lines.length; ++index) {
      const raw = (lines[index] ?? '').replace(/\r$/, '');
      if (raw === '') continue;
      const lineNumber = index + 1;
      const where = `${file}:${String(lineNumber)}`;
      const record = parseJson(raw);
      if (!record.ok || !isObject(record.value)) {
        failures.push(`${where}: the log record is not a JSON object {dir, line}`);
        continue;
      }
      const { dir: direction, line } = record.value;
      if ((direction !== 'in' && direction !== 'out') || typeof line !== 'string' || Object.keys(record.value).length !== 2) {
        failures.push(`${where}: the log record is not {"dir": "in"|"out", "line": <string>}`);
        continue;
      }
      const parsed = parseJson(line);
      records.push({ file, lineNumber, dir: direction, line, message: parsed.ok ? parsed.value : undefined });
    }
    perFile.push(records);
  }
  return { files, records: perFile };
}

/** True when an `out` record after `index` refuses the `in` line at `index` (see the header's reading). */
function refusedLater(records: readonly LogRecord[], index: number, id: number | undefined): boolean {
  for (let later = index + 1; later < records.length; ++later) {
    const record = records[later];
    if (record?.dir !== 'out') continue;
    const message = record.message;
    if (id !== undefined) {
      if (isErrorResponse(message) && message.id === id) return true;
      continue;
    }
    if (isErrorResponse(message) && message.id === null) return true;
    if (isNotification(message, 'host.exiting') && isObject(message) && isObject(message.params) &&
        message.params.reason === 'framing_error') {
      return true;
    }
  }
  return false;
}

function scanMessageLogs(dir: string, validators: ProtocolValidators): ScanResult {
  const failures: string[] = [];
  const { files, records: perFile } = readLogs(dir, failures);
  const seen = { hostReady: 0, hostHeartbeat: 0, errorResponse: 0, scheduleApplied: 0, refusedInvalidRequests: 0 };
  let recordCount = 0;

  for (const records of perFile) {
    // One file is one transport, one host session: request ids are matched within it, in line order.
    const pendingMethods = new Map<number, string>();
    records.forEach((record, index) => {
      recordCount += 1;
      const where = `${record.file}:${String(record.lineNumber)} (${record.dir})`;
      const message = record.message;

      if (record.dir === 'in') {
        const id = readableId(message);
        if (id !== undefined && isObject(message) && typeof message.method === 'string') {
          pendingMethods.set(id, message.method);
        }
        const check: SchemaCheck =
          message === undefined ? { ok: false, path: '', message: 'the line is not JSON' } : validators.validateRequest(message);
        if (check.ok) return;
        if (refusedLater(records, index, id)) {
          seen.refusedInvalidRequests += 1;
          return;
        }
        failures.push(`${where}: an invalid request the host did not refuse; ${describeCheck(check)}`);
        return;
      }

      if (message === undefined) {
        failures.push(`${where}: the host wrote a line that is not JSON`);
        return;
      }
      let pendingMethod: HostMethod | undefined;
      const isNotificationLine = isObject(message) && 'method' in message;
      if (!isNotificationLine) {
        const id = readableId(message);
        const method = id === undefined ? undefined : pendingMethods.get(id);
        if (id !== undefined) pendingMethods.delete(id);
        if (isHostMethod(method)) pendingMethod = method;
        else if (!isErrorResponse(message)) {
          failures.push(`${where}: a response with id ${JSON.stringify(readableId(message) ?? null)} answers no logged request`);
          return;
        }
      }
      const check = validators.validateIncoming(message, pendingMethod);
      if (!check.ok) {
        failures.push(`${where}${pendingMethod === undefined ? '' : ` [${pendingMethod}]`}: ${describeCheck(check)}`);
        return;
      }
      if (isNotification(message, 'host.ready')) seen.hostReady += 1;
      if (isNotification(message, 'host.heartbeat')) seen.hostHeartbeat += 1;
      if (isNotification(message, 'schedule.applied')) seen.scheduleApplied += 1;
      if (isErrorResponse(message)) seen.errorResponse += 1;
    });
  }

  return { files, recordCount, failures, seen };
}

describe('SC-026 gate half: the gate message logs validate against the host protocol schemas', () => {
  let result: ScanResult | undefined;
  let scanError: Error | undefined;

  beforeAll(() => {
    try {
      result = scanMessageLogs(MESSAGE_DIR, loadProtocolValidators());
    } catch (error) {
      scanError = error instanceof Error ? error : new Error(String(error));
    }
  });

  function scanned(): ScanResult {
    if (scanError !== undefined) throw scanError;
    if (result === undefined) throw new Error('the message logs were not scanned');
    return result;
  }

  it('the directory exists and holds at least one .jsonl file with records', () => {
    const scan = scanned();
    expect(scan.files.length).toBeGreaterThan(0);
    expect(scan.recordCount).toBeGreaterThan(0);
  });

  it('every out line validates with validateIncoming and every in line with the request schemas (Ajv2020 strict)', () => {
    const scan = scanned();
    expect(scan.failures, scan.failures.slice(0, 50).join('\n')).toEqual([]);
  });

  it('the logs hold host.ready, host.heartbeat, an error response and schedule.applied', () => {
    const { seen } = scanned();
    expect({
      hostReady: seen.hostReady > 0,
      hostHeartbeat: seen.hostHeartbeat > 0,
      errorResponse: seen.errorResponse > 0,
      scheduleApplied: seen.scheduleApplied > 0,
    }).toEqual({ hostReady: true, hostHeartbeat: true, errorResponse: true, scheduleApplied: true });
  });
});
