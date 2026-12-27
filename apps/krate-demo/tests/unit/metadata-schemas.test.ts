// The catalog's schema checks in the orchestrator (specs/krate-demo-phase6/plan.md section 3.2, section 7.2 row
// `metadata-schemas.test.ts`; tasks.md T010): the five schemas compile strict in one Ajv, Ajv counts code points, the
// sidecar's IDs follow DS1's grammar (SC-011, vitest half), and the shared test helper's snapshot and sidecar are
// schema-valid for every later consumer. The `readSidecar` cases of that row are T020's.
// Expected values never come from the code under test: the valid inputs are the contract fixtures.

import * as fs from 'node:fs';
import { describe, expect, it } from 'vitest';

import {
  validateAuthoringViewShape,
  validatePatternShape,
  validateSidecarShape,
  validateSnapshotShape,
} from '../../src/metadata/schemas.ts';
import type { SchemaIssue } from '../../src/metadata/schemas.ts';
import { fixtureSidecar, minimalSnapshot } from '../helpers/metadata-fixtures.ts';

function contractFixture(rel: string): Record<string, unknown> {
  const value: unknown = JSON.parse(fs.readFileSync(new URL(`../../contracts/${rel}`, import.meta.url), 'utf8'));
  if (typeof value !== 'object' || value === null || Array.isArray(value)) throw new Error(`${rel} is not an object`);
  return value as Record<string, unknown>;
}

function pairs(issues: readonly SchemaIssue[]): string[][] {
  return issues.map((i) => [i.keyword, i.instancePath]);
}

const emoji = (n: number): string => '\u{1F3B9}'.repeat(n);

/** The authoring-view fixture with its first parameter's name replaced. */
function viewWithName(name: string): Record<string, unknown> {
  const view = contractFixture('plugin-metadata/fixtures/valid/authoring-view.json');
  const parameters = view.parameters as Record<string, unknown>[];
  const first = parameters[0];
  if (first === undefined) throw new Error('the authoring-view fixture has no parameter');
  first.name = name;
  return view;
}

describe('metadata schemas', () => {
  it('the five schemas compile strict', () => {
    expect(validateSnapshotShape(contractFixture('plugin-metadata/fixtures/valid/snapshot.json'))).toEqual([]);
    expect(validateAuthoringViewShape(contractFixture('plugin-metadata/fixtures/valid/authoring-view.json'))).toEqual([]);
    expect(validateSidecarShape(contractFixture('plugin-metadata/fixtures/valid/sidecar.json'))).toEqual([]);
    expect(validatePatternShape(contractFixture('midi-pattern/fixtures/valid/low-pulse.json'))).toEqual([]);
  });

  // specs/krate-demo-phase12/plan.md section 4.3: the refs into contracts/presentation/ resolve in this instance too.
  it("a snapshot with the plugin's presentation answers validates, and one with only one of them does not", () => {
    const snapshot = contractFixture('plugin-metadata/fixtures/valid/snapshot-with-presentation.json');
    expect(validateSnapshotShape(snapshot)).toEqual([]);
    const { schema } = snapshot.presentation as Record<string, unknown>;
    expect(pairs(validateSnapshotShape({ ...snapshot, presentation: { schema } }))).toEqual([['required', '/presentation']]);
  });

  // specs/krate-demo-phase25/plan.md section 4.4.
  it('a snapshot with the midi member validates, one without it stays valid, and one with half of it does not', () => {
    const { midi, ...old } = contractFixture('plugin-metadata/fixtures/valid/snapshot-with-midi.json');
    expect(validateSnapshotShape({ ...old, midi })).toEqual([]);
    expect(validateSnapshotShape(old)).toEqual([]);
    const { controllers } = midi as Record<string, unknown>;
    expect(pairs(validateSnapshotShape({ ...old, midi: { controllers } }))).toEqual([['required', '/midi']]);
  });

  it('each validator refuses what its schema refuses, with keyword, instance path and message', () => {
    const issues = validatePatternShape({ ...contractFixture('midi-pattern/fixtures/valid/low-pulse.json'), schemaVersion: 2 });
    expect(pairs(issues)).toContainEqual(['const', '/schemaVersion']);
    expect(issues.every((i) => i.message.length > 0)).toBe(true);
    expect(pairs(validateSnapshotShape({ ...minimalSnapshot(), schemaVersion: 2 }))).toContainEqual(['const', '/schemaVersion']);
    expect(pairs(validateSidecarShape({ ...fixtureSidecar(), schemaVersion: 2 }))).toContainEqual(['const', '/schemaVersion']);
    expect(pairs(validateAuthoringViewShape({ ...minimalSnapshot().authoring, x: 12 }))).toContainEqual([
      'additionalProperties',
      '',
    ]);
  });

  it('code points, not UTF-16 units', () => {
    expect(emoji(64)).toHaveLength(128);
    expect(validateAuthoringViewShape(viewWithName(emoji(64)))).toEqual([]);
    expect(pairs(validateAuthoringViewShape(viewWithName(emoji(65))))).toEqual([['maxLength', '/parameters/0/name']]);
  });

  it('validateSidecarShape refuses knob_117, x12_y40 and Main as a parameter id, each with keyword pattern', () => {
    for (const id of ['knob_117', 'x12_y40', 'Main']) {
      const sidecar = fixtureSidecar();
      const [first, ...rest] = sidecar.parameters;
      if (first === undefined) throw new Error('fixtureSidecar() has no parameter');
      const issues = validateSidecarShape({ ...sidecar, parameters: [{ ...first, id }, ...rest] });
      expect(pairs(issues), id).toEqual([['pattern', '/parameters/0/id']]);
    }
  });

  it("the helper's minimalSnapshot() and fixtureSidecar() validate", () => {
    expect(validateSnapshotShape(minimalSnapshot())).toEqual([]);
    expect(validateAuthoringViewShape(minimalSnapshot().authoring)).toEqual([]);
    expect(validateSidecarShape(fixtureSidecar())).toEqual([]);
  });
});
