// The engine's schema validators (specs/krate-demo-phase10/plan.md section 3.11; tasks.md T010; SC-007's code half):
// `validatorFor(id)` compiles each of the five execution contracts from contracts/execution/ on one shared strict Ajv
// instance, and accepts each contract's valid fixture and rejects its wrong-version fixture.

import * as fs from 'node:fs';

import { describe, expect, it } from 'vitest';

import { executionAjv, validatorFor } from '../../src/engine/schemas.ts';
import type { ExecutionSchemaId } from '../../src/engine/schemas.ts';

const FIXTURES = new URL('../../contracts/execution/fixtures/', import.meta.url);

/** Each contract, its valid fixture and its wrong-version fixture. */
const CASES: readonly (readonly [ExecutionSchemaId, string])[] = [
  ['urn:krate-demo:run-configuration:v1', 'run-configuration/full.json'],
  ['urn:krate-demo:run-lock:v1', 'run-lock/lock.json'],
  ['urn:krate-demo:run-event:v1', 'run-event/run_started.json'],
  ['urn:krate-demo:run-record:v1', 'run-record/completed.json'],
  ['urn:krate-demo:execution-log:v1', 'execution-log/completed.json'],
];

function readFixture(kind: 'valid' | 'invalid', file: string): unknown {
  return JSON.parse(fs.readFileSync(new URL(`${kind}/${file}`, FIXTURES), 'utf8'));
}

describe('engine schemas', () => {
  it.each(CASES)('validatorFor(%s) accepts the valid fixture and rejects the wrong version', (id, file) => {
    const validate = validatorFor(id);
    const valid = readFixture('valid', file);
    expect(validate(valid), JSON.stringify(validate.errors)).toBe(true);
    const wrongVersion = readFixture('invalid', `${file.split('/')[0] ?? ''}/schema-version-2.json`);
    expect(validate(wrongVersion)).toBe(false);
    expect(validate.errors?.some((e) => e.instancePath === '/schemaVersion')).toBe(true);
  });

  it('validatorFor returns the same compiled function on a second call', () => {
    expect(validatorFor('urn:krate-demo:run-lock:v1')).toBe(validatorFor('urn:krate-demo:run-lock:v1'));
  });

  it('executionAjv() is one instance (identity on two calls)', () => {
    expect(executionAjv()).toBe(executionAjv());
  });
});
