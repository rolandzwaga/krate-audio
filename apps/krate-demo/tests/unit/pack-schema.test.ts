// The pack's self-contained demo-file schema (specs/krate-demo-phase8/tasks.md T013; plan PD1 and section 7.2's
// pack-schema.test.ts row; spec FR-004, DS5, SC-006): it compiles alone, gives the contract's verdict on every demo-file
// contract fixture, references nothing outside itself, carries its own derived $id and a $comment naming its source,
// and bundleSchema refuses what PD1 calls a defect.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { Ajv2020 } from 'ajv/dist/2020.js';
import { describe, expect, it } from 'vitest';

import { bundleDemoFileSchema, bundleSchema } from '../../src/authoring/bundle-schema.ts';
import { PackError } from '../../src/authoring/errors.ts';
import { demoFileErrors } from '../../src/validator/schemas.ts';

const CONTRACTS_DIR = fileURLToPath(new URL('../../contracts/', import.meta.url));
const DEMO_FILE_SCHEMA = path.join(CONTRACTS_DIR, 'demo-file', 'demo-file.schema.json');
const FIXTURES_DIR = path.join(CONTRACTS_DIR, 'demo-file', 'fixtures');
// 22 valid, 146 invalid: Phase 7's 142 (plan PD1), six for entry.pageId and entry.panels (krate-demo-phase12 FR-022) and
// twenty for the six controller and program actions (krate-demo-phase25 FR-016); invalid/index.json is the expectation table.
const FIXTURE_COUNT = 168;
const URN_PREFIX = 'urn:krate-demo:';
const PACK_PREFIX = 'urn:krate-demo:authoring-pack:';

function readJson(file: string): unknown {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function record(value: unknown): Record<string, unknown> {
  if (typeof value !== 'object' || value === null || Array.isArray(value)) throw new Error('not an object');
  return value as Record<string, unknown>;
}

function contractId(): string {
  const id = record(readJson(DEMO_FILE_SCHEMA)).$id;
  if (typeof id !== 'string') throw new Error('the demo-file contract has no $id');
  return id;
}

/** A fresh Ajv2020 with the validator's options (src/validator/schemas.ts:39 without `verbose`) and no other schema. */
function freshAjv(): Ajv2020 {
  return new Ajv2020({ strict: true, allErrors: true, discriminator: true });
}

function fixtureFiles(): string[] {
  const files: string[] = [];
  for (const kind of ['valid', 'invalid']) {
    const dir = path.join(FIXTURES_DIR, kind);
    for (const name of fs.readdirSync(dir).sort()) {
      if (!name.endsWith('.json')) continue;
      if (kind === 'invalid' && name === 'index.json') continue;
      files.push(path.join(dir, name));
    }
  }
  return files;
}

/** Every value of a member named `$ref`, walking objects and arrays. */
function refsOf(node: unknown): string[] {
  if (Array.isArray(node)) return node.flatMap(refsOf);
  if (typeof node !== 'object' || node === null) return [];
  return Object.entries(node).flatMap(([key, value]) =>
    key === '$ref' && typeof value === 'string' ? [value] : refsOf(value));
}

function schemaFilesUnder(dir: string): string[] {
  return fs.readdirSync(dir, { withFileTypes: true }).flatMap((entry) => {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) return entry.name === 'node_modules' ? [] : schemaFilesUnder(full);
    return entry.name.endsWith('.schema.json') ? [full] : [];
  });
}

function bundleCode(run: () => unknown): string | undefined {
  try {
    run();
  } catch (error) {
    return error instanceof PackError ? error.code : `not a PackError: ${String(error)}`;
  }
  return undefined;
}

describe('the pack demo-file schema', () => {
  it('the pack schema compiles in a fresh Ajv2020 holding no other schema', () => {
    const ajv = freshAjv();
    expect(() => ajv.compile(bundleDemoFileSchema())).not.toThrow();
  });

  it('agrees with the contract schema on every fixture', () => {
    const files = fixtureFiles();
    expect(files.length).toBe(FIXTURE_COUNT);
    const validate = freshAjv().compile(bundleDemoFileSchema());
    const disagreements: string[] = [];
    for (const file of files) {
      const value = readJson(file);
      const bundled = validate(value);
      const contract = demoFileErrors(value).length === 0;
      if (bundled !== contract) disagreements.push(`${path.relative(FIXTURES_DIR, file)}: pack ${String(bundled)}, contract ${String(contract)}`);
    }
    expect(disagreements).toEqual([]);
  });

  it('holds no reference to another resource', () => {
    const schema = bundleDemoFileSchema();
    const refs = refsOf(schema);
    expect(refs.length).toBeGreaterThan(0);
    expect(refs.filter((ref) => !ref.startsWith('#'))).toEqual([]);
    // PD1's key: <resource slug>.<definition name>, the slug being the $id without urn:krate-demo: and ':' -> '.'.
    const external = refsOf(readJson(DEMO_FILE_SCHEMA)).filter((ref) => !ref.startsWith('#'));
    expect(external.length).toBeGreaterThan(0);
    const defs = record(schema.$defs);
    for (const ref of new Set(external)) {
      const [resourceId = '', pointer = ''] = ref.split('#');
      const key = `${resourceId.slice(URN_PREFIX.length).replaceAll(':', '.')}.${pointer.split('/').at(-1) ?? ''}`;
      expect(refs, ref).toContain(`#/$defs/${key}`);
      expect(defs[key], ref).toBeDefined();
    }
  });

  it('carries $id urn:krate-demo:authoring-pack:demo-file:v1 and a $comment naming urn:krate-demo:demo-file:v1', () => {
    const sourceId = contractId();
    expect(sourceId.startsWith(URN_PREFIX)).toBe(true);
    const derivedId = PACK_PREFIX + sourceId.slice(URN_PREFIX.length);
    expect(derivedId).toBe('urn:krate-demo:authoring-pack:demo-file:v1');

    const schema = bundleDemoFileSchema();
    expect(schema.$id).toBe(derivedId);
    expect(schema.$comment).toBe(
      `Derived from ${sourceId} for the authoring pack; validate a demo file with krate-demo validate.`,
    );

    const sourceKeys = Object.keys(record(readJson(DEMO_FILE_SCHEMA)));
    expect(sourceKeys.slice(0, 2).sort()).toEqual(['$id', '$schema']);
    const expectedKeys = [...sourceKeys];
    expectedKeys.splice(sourceKeys.indexOf('$id') + 1, 0, '$comment');
    expect(Object.keys(schema)).toEqual(expectedKeys);

    const contractIds = schemaFilesUnder(CONTRACTS_DIR).map((file) => record(readJson(file)).$id);
    expect(contractIds).toContain(sourceId);
    expect(contractIds).not.toContain(derivedId);
  });

  const resource = {
    $id: 'urn:krate-demo:test:v1:common',
    $defs: { name: { type: 'string' }, alias: { $ref: '#/$defs/name' } },
  };
  const rootReferring = (ref: string, extra: Record<string, unknown> = {}): object => ({
    $schema: 'https://json-schema.org/draft/2020-12/schema',
    $id: 'urn:krate-demo:test:v1',
    ...extra,
    type: 'object',
    properties: { a: { $ref: ref } },
    $defs: { local: { type: 'integer' } },
  });

  it.each([
    ['a copied definition holding a $ref', rootReferring('urn:krate-demo:test:v1:common#/$defs/alias')],
    ['a pointer that resolves to nothing', rootReferring('urn:krate-demo:test:v1:common#/$defs/missing')],
    ['a key clash in $defs', {
      ...rootReferring('urn:krate-demo:test:v1:common#/$defs/name'),
      $defs: { 'test.v1.common.name': { type: 'number' } },
    }],
    ['a source that already has a top-level $comment',
      rootReferring('urn:krate-demo:test:v1:common#/$defs/name', { $comment: 'already here' })],
  ])('bundleSchema refuses %s', (_what, root) => {
    expect(bundleCode(() => bundleSchema(root, [resource]))).toBe('E_SCHEMA_BUNDLE');
  });
});
