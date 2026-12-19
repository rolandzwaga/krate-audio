// The execution contracts' validators (specs/krate-demo-phase10/plan.md sections 3.11, 4): one Ajv2020 instance
// (strict), loaded from contracts/ by import.meta.url as src/capture/record.ts does, with every `$ref` target added
// before the schemas that refer to it (Ajv 8.20.0 guide "Combining schemas",
// github.com/ajv-validator/ajv/blob/v8.20.0/docs/guide/combining-schemas.md). Built on the first call.

import * as fs from 'node:fs';

import { Ajv2020 } from 'ajv/dist/2020.js';
import type { ValidateFunction } from 'ajv/dist/2020.js';

/** The five Phase 10 contracts (plan section 4). */
export type ExecutionSchemaId =
  | 'urn:krate-demo:run-configuration:v1'
  | 'urn:krate-demo:run-lock:v1'
  | 'urn:krate-demo:run-event:v1'
  | 'urn:krate-demo:run-record:v1'
  | 'urn:krate-demo:execution-log:v1';

/**
 * Added in this order, every `$ref` target first: the host-protocol common schema, the six logged notifications (the
 * execution log's `hostEvents[].params`) and host-log (plugin-edit's `params` reach its `$defs/thread`), the Phase 5
 * host-session record (the run record's `hostSessions[].record`), the Phase 9 capture record (the execution log's
 * `capture`, the run event's `take_finished.category`), then the five execution contracts; the execution log refers
 * to the run configuration too.
 */
const SCHEMA_FILES: readonly string[] = [
  'host-protocol/common.schema.json',
  'host-protocol/host-ready.schema.json',
  'host-protocol/plugin-edit.schema.json',
  'host-protocol/plugin-restart.schema.json',
  'host-protocol/editor-closed.schema.json',
  'host-protocol/host-error.schema.json',
  'host-protocol/host-exiting.schema.json',
  'host-protocol/host-log.schema.json',
  'host-session/host-session.schema.json',
  'capture/capture-record.schema.json',
  'execution/run-lock.schema.json',
  'execution/run-event.schema.json',
  'execution/run-record.schema.json',
  'execution/run-configuration.schema.json',
  'execution/execution-log.schema.json',
];

const CONTRACTS_URL = new URL('../../contracts/', import.meta.url);

function isRecord(value: unknown): value is Record<string, unknown> {
  return typeof value === 'object' && value !== null && !Array.isArray(value);
}

let instance: Ajv2020 | undefined;

/** The shared strict instance with every schema of `SCHEMA_FILES` added; validators are compiled by `$id` on demand. */
export function executionAjv(): Ajv2020 {
  if (instance === undefined) {
    const ajv = new Ajv2020({ strict: true, allErrors: true });
    for (const file of SCHEMA_FILES) {
      const url = new URL(file, CONTRACTS_URL);
      const schema: unknown = JSON.parse(fs.readFileSync(url, 'utf8'));
      if (!isRecord(schema)) throw new Error(`${url.href} is not a JSON object`);
      ajv.addSchema(schema);
    }
    instance = ajv;
  }
  return instance;
}

/** The compiled validator of one contract; Ajv keeps it, so a second call returns the same function. */
export function validatorFor(id: ExecutionSchemaId): ValidateFunction {
  const validate = executionAjv().getSchema(id);
  if (validate === undefined) throw new Error(`${id} is not among the execution contracts`);
  return validate;
}
