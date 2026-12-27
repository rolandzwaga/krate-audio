// The engine's schema validators (specs/krate-demo-phase10/plan.md section 3.11; tasks.md T010; SC-007's code half):
// `validatorFor(id)` compiles each of the five execution contracts from contracts/execution/ on one shared strict Ajv
// instance, and accepts each contract's valid fixture and rejects its wrong-version fixture. The log's `measuring`
// through its builder and its reader: specs/krate-demo-phase23/spec.md FR-030.

import * as fs from 'node:fs';

import { describe, expect, it } from 'vitest';

import { buildExecutionLog, readExecutionLog } from '../../src/engine/execution-log.ts';
import type { ExecutionLog, ExecutionLogParts, MeasuringLog } from '../../src/engine/execution-log.ts';
import type { RunRecord } from '../../src/engine/jobs.ts';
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

  it('the type of a forgotten entry names element-areas, which the record and the event accept', () => {
    const forgotten: RunRecord['forgotten'] = [{ kind: 'element-areas', key: 'outro' }];
    const record = validatorFor('urn:krate-demo:run-record:v1');
    expect(record({ ...readFixture('valid', 'run-record/completed.json') as object, forgotten }),
      JSON.stringify(record.errors)).toBe(true);
    const event = validatorFor('urn:krate-demo:run-event:v1');
    expect(event({ ...readFixture('valid', 'run-event/gate_passed.json') as object, forgotten }),
      JSON.stringify(event.errors)).toBe(true);
  });
});

describe('the measuring in the execution log (Phase 23 FR-030)', () => {
  const parts: ExecutionLogParts = readExecutionLog(
    fs.readFileSync(new URL('valid/execution-log/completed.json', FIXTURES), 'utf8'));

  it('is built in the schema\'s member order, as the last member, and read back', () => {
    const measuring: MeasuringLog = { areas: [{ ms: 341, afterAction: null, elementId: 'main.filter.cutoff' }], fixedMs: 612.5 };
    const log = buildExecutionLog({ ...parts, measuring });
    expect(JSON.stringify(log.measuring)).toBe(
      '{"fixedMs":612.5,"areas":[{"elementId":"main.filter.cutoff","afterAction":null,"ms":341}]}');
    expect(Object.keys(log).at(-1)).toBe('measuring');
    const read: ExecutionLog = readExecutionLog(JSON.stringify(log));
    expect(read).toEqual(log);
  });

  it('is absent from a log without it', () => {
    expect(buildExecutionLog(parts)).not.toHaveProperty('measuring');
  });

  it('refuses a place', () => {
    const area = { elementId: 'main.filter.cutoff', afterAction: null, ms: 341, x: 12 };
    expect(() => buildExecutionLog({ ...parts, measuring: { fixedMs: 1, areas: [area] } }))
      .toThrow(/\/measuring\/areas\/0 .*\(x\)/);
  });
});
