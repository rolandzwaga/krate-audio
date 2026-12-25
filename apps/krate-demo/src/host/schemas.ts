// The adapter's schema checks (specs/krate-demo-phase5/plan.md section 3.21 `schemas.ts`, PD14, section 4): Ajv2020
// strict over every schema of contracts/host-protocol/, contracts/host-session/ and contracts/presentation/ (the
// documents the `presentation.*` methods carry, specs/krate-demo-phase12/plan.md section 3.5), compiled once per process
// and resolved from import.meta.url (T062).

import * as fs from 'node:fs';
import { Ajv2020 } from 'ajv/dist/2020.js';
import type { AnySchemaObject, ErrorObject, ValidateFunction } from 'ajv/dist/2020.js';
import { METHODS, NOTIFICATIONS } from './protocol.ts';

/** A schema verdict: on failure the Ajv instance path and message (PD14's `protocol_violation: <path> <message>`). */
export type SchemaCheck =
  | { readonly ok: true }
  | { readonly ok: false; readonly path: string; readonly message: string };

export interface ProtocolValidators {
  /** A host-to-adapter line: a notification by its `method`, a response by the pending request's method. */
  validateIncoming(message: unknown, pendingMethod?: string): SchemaCheck;
  /** An adapter-to-host request line, by its `method`. */
  validateRequest(message: unknown): SchemaCheck;
  validateSessionRecord(record: unknown): SchemaCheck;
  validateSessionMarker(marker: unknown): SchemaCheck;
}

const CONTRACT_DIRS = ['host-protocol', 'host-session', 'presentation'] as const;
const SCHEMA_SUFFIX = '.schema.json';
const PROTOCOL_ID = 'urn:krate-demo:host-protocol:v1:';
const SESSION_RECORD_ID = 'urn:krate-demo:host-session:v1';
const SESSION_MARKER_ID = 'urn:krate-demo:session-marker:v1';

const OK: SchemaCheck = { ok: true };

/** The schema file stem of a method or notification (plan section 4: `.` becomes `-`, camelCase kept). */
function stemOf(name: string): string {
  return name.replaceAll('.', '-');
}

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

function fail(path: string, message: string): SchemaCheck {
  return { ok: false, path, message };
}

/**
 * The most specific of Ajv's errors: the deepest instance path, the first on a tie. A `oneOf` over two shapes reports
 * every branch's errors and then the `oneOf` itself at the parent; the deepest names the member that broke the contract
 * (a `plugin.edit` `phase` of "drag" is reported at `/params/phase`, D-6).
 */
function pickError(errors: readonly ErrorObject[]): SchemaCheck {
  let best: ErrorObject | undefined;
  let bestDepth = -1;
  for (const error of errors) {
    const depth = error.instancePath === '' ? 0 : error.instancePath.split('/').length - 1;
    if (depth > bestDepth) {
      best = error;
      bestDepth = depth;
    }
  }
  if (best === undefined) return fail('', 'failed its schema');
  const extra = best.keyword === 'additionalProperties' ? ` (${String(best.params.additionalProperty)})` : '';
  return fail(best.instancePath, `${best.message ?? best.keyword}${extra}`);
}

function run(validate: ValidateFunction, value: unknown): SchemaCheck {
  return validate(value) ? OK : pickError(validate.errors ?? []);
}

function readSchema(url: URL): AnySchemaObject {
  const schema: unknown = JSON.parse(fs.readFileSync(url, 'utf8'));
  if (!isRecord(schema)) throw new Error(`${url.href} is not a JSON object`);
  return schema;
}

/** True when a method schema's `$defs.response` is itself an error reply (`window.setTheme` always answers `unsupported`). */
function responseIsError(schema: AnySchemaObject | undefined): boolean {
  const defs: unknown = schema?.$defs;
  const response = isRecord(defs) ? defs.response : undefined;
  return isRecord(response) && Array.isArray(response.required) && response.required.includes('error');
}

function createValidators(): ProtocolValidators {
  const ajv = new Ajv2020({ strict: true, allErrors: true });
  const byId = new Map<string, AnySchemaObject>();
  for (const dir of CONTRACT_DIRS) {
    const base = new URL(`../../contracts/${dir}/`, import.meta.url);
    for (const file of fs.readdirSync(base).filter((f) => f.endsWith(SCHEMA_SUFFIX)).sort()) {
      const schema = readSchema(new URL(file, base));
      if (typeof schema.$id === 'string') byId.set(schema.$id, schema);
      ajv.addSchema(schema);
    }
  }
  const compileRef = (ref: string): ValidateFunction => ajv.compile({ $ref: ref });

  const requests = new Map<string, ValidateFunction>();
  const responses = new Map<string, ValidateFunction>();
  // Methods whose own response schema defines the error they answer: every reply is checked by that schema.
  const errorOnly = new Set<string>();
  for (const method of METHODS) {
    const id = `${PROTOCOL_ID}${stemOf(method)}`;
    requests.set(method, compileRef(`${id}#/$defs/request`));
    responses.set(method, compileRef(`${id}#/$defs/response`));
    if (responseIsError(byId.get(id))) errorOnly.add(method);
  }
  const notifications = new Map<string, ValidateFunction>();
  for (const name of NOTIFICATIONS) {
    notifications.set(name, compileRef(`${PROTOCOL_ID}${stemOf(name)}#/$defs/notification`));
  }
  const errorResponse = compileRef(`${PROTOCOL_ID}common#/$defs/error`);
  const sessionRecord = compileRef(SESSION_RECORD_ID);
  const sessionMarker = compileRef(SESSION_MARKER_ID);

  return {
    validateIncoming(message, pendingMethod) {
      if (!isRecord(message)) return fail('', 'must be object');
      if ('method' in message) {
        const validate = typeof message.method === 'string' ? notifications.get(message.method) : undefined;
        if (validate === undefined) return fail('/method', 'must name one of the host notifications');
        return run(validate, message);
      }
      if ('error' in message && (pendingMethod === undefined || !errorOnly.has(pendingMethod))) {
        return run(errorResponse, message);
      }
      const validate = pendingMethod === undefined ? undefined : responses.get(pendingMethod);
      if (validate === undefined) return fail('/id', 'must answer a pending request');
      return run(validate, message);
    },
    validateRequest(message) {
      if (!isRecord(message)) return fail('', 'must be object');
      const validate = typeof message.method === 'string' ? requests.get(message.method) : undefined;
      if (validate === undefined) return fail('/method', 'must name one of the host methods');
      return run(validate, message);
    },
    validateSessionRecord(record) {
      return run(sessionRecord, record);
    },
    validateSessionMarker(marker) {
      return run(sessionMarker, marker);
    },
  };
}

let validators: ProtocolValidators | undefined;

/** The validators, compiled on the first call and shared by every later one (once per process, PD14). */
export function loadProtocolValidators(): ProtocolValidators {
  validators ??= createValidators();
  return validators;
}

export function validateIncoming(message: unknown, pendingMethod?: string): SchemaCheck {
  return loadProtocolValidators().validateIncoming(message, pendingMethod);
}

export function validateSessionRecord(record: unknown): SchemaCheck {
  return loadProtocolValidators().validateSessionRecord(record);
}

export function validateSessionMarker(marker: unknown): SchemaCheck {
  return loadProtocolValidators().validateSessionMarker(marker);
}
