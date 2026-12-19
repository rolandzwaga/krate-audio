// The capture-record contract test (Krate Demo Phase 9, tasks.md T011): specs/krate-demo-phase9/plan.md section 4.1,
// spec FR-051, FR-053, FR-060, DS9, SC-007 (the record half) and SC-022 (the `$ref` clause).
//
// Layout: one schema, `capture-record.schema.json`, `$id` `urn:krate-demo:capture-record:v1`. Fixtures are whole
// records: `fixtures/valid/*.json` must validate; each `fixtures/invalid/*.json` must be rejected with the error this
// file's INVALID table names for it, so a fixture cannot pass by failing for an unrelated reason.
// `fixtures/stub-parent.schema.json` embeds the record by `$ref` the way Phase 10's `execution-log.json` will.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const FIXTURES_DIR = path.join(CONTRACT_DIR, 'fixtures');
const SCHEMA_FILE = path.join(CONTRACT_DIR, 'capture-record.schema.json');
const STUB_PARENT_FILE = path.join(FIXTURES_DIR, 'stub-parent.schema.json');
const RECORD_ID = 'urn:krate-demo:capture-record:v1';
const DRAFT = 'https://json-schema.org/draft/2020-12/schema';

// Ajv from the orchestrator package, as contracts/host-protocol/host-protocol-contract.test.mjs loads it (both copies
// are ajv 8.20.0; a bare 'ajv' from this directory would resolve contracts/node_modules first).
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

// FR-053's closed list, in its order. The test holds its own copy so the schema cannot drift from the spec unnoticed.
const FR053_CATEGORIES = [
  'recorder_unavailable', 'notifications_not_suppressed', 'host_not_realtime', 'size_mismatch', 'window_off_output',
  'settle_too_short', 'slate_unsupported', 'window_not_visible', 'recorder_start_timeout', 'recorder_exited',
  'recorder_stalled', 'recorder_killed', 'frames_dropped', 'slate_not_found', 'slate_late', 'content_uniform',
  'audio_invalid', 'audio_clipped', 'output_unreadable', 'duration_implausible', 'latency_drift', 'window_closed',
  'window_resized', 'window_moved', 'ui_not_updating', 'host_failed', 'aborted',
];
// Plan section 3.2's CheckName, in FR-053's run order.
const CHECK_NAMES = [
  'preflight', 'start', 'recording', 'started', 'source', 'audio', 'completed', 'readable', 'duration', 'latency',
  'not_clipped', 'window_kept', 'ui_updates',
];
// Plan section 4.1: the host-protocol rule (host-protocol-contract.test.mjs POSITIONAL) extended by the ddagrab names.
const POSITIONAL = new Set([
  'x', 'y', 'left', 'top', 'right', 'bottom', 'rect', 'position', 'offset_x', 'offset_y', 'offsetX', 'offsetY',
]);

const VALID = ['completed.json', 'failed-host.json', 'failed-before-start.json'];
// Each invalid fixture and the error Ajv must report for it: the instance path, plus the member a `required` or an
// `additionalProperties` error names (those two keywords report at the parent object).
const INVALID = {
  'missing-outcome.json': { instancePath: '', missingProperty: 'outcome' },
  'offset-member.json': { instancePath: '/recorder', additionalProperty: 'offset_x' },
  'args-offset_x.json': { instancePath: '/recorder/args/4' },
  'schema-version-2.json': { instancePath: '/schemaVersion' },
  'extra-member.json': { instancePath: '', additionalProperty: 'region' },
  'unknown-category.json': { instancePath: '/category' },
};

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function describeErrors(errors) {
  return JSON.stringify((errors ?? []).map((e) => [e.keyword, e.instancePath, e.message, e.params]).slice(0, 12));
}

function hasExpectedError(errors, expected) {
  return (errors ?? []).some((e) => e.instancePath === expected.instancePath
    && (expected.missingProperty === undefined || (e.keyword === 'required' && e.params.missingProperty === expected.missingProperty))
    && (expected.additionalProperty === undefined
      || (e.keyword === 'additionalProperties' && e.params.additionalProperty === expected.additionalProperty)));
}

/** Every subschema of `node`, with its JSON pointer. `const` / `enum` values are data, not schemas. */
function* walkSchema(node, pointer) {
  if (node === null || typeof node !== 'object') return;
  yield [node, pointer];
  for (const key of ['properties', '$defs', 'dependentSchemas']) {
    for (const [name, sub] of Object.entries(node[key] ?? {})) yield* walkSchema(sub, `${pointer}/${key}/${name}`);
  }
  for (const key of ['oneOf', 'anyOf', 'allOf', 'prefixItems']) {
    for (const [i, sub] of (node[key] ?? []).entries()) yield* walkSchema(sub, `${pointer}/${key}/${i}`);
  }
  for (const key of ['items', 'if', 'then', 'else', 'not', 'additionalProperties', 'contains']) {
    if (node[key] !== undefined) yield* walkSchema(node[key], `${pointer}/${key}`);
  }
}

function typesOf(node) {
  if (node.type === undefined) return [];
  return Array.isArray(node.type) ? node.type : [node.type];
}

const clone = (value) => JSON.parse(JSON.stringify(value));

// The schema is read and compiled once; a missing file fails every case below by name (the red of T011).
const schemaText = fs.existsSync(SCHEMA_FILE) ? fs.readFileSync(SCHEMA_FILE, 'utf8') : undefined;
const schema = schemaText === undefined ? undefined : JSON.parse(schemaText);
const ajv = new Ajv2020({ strict: true, allErrors: true });
let validate;
function validator() {
  assert.ok(schema, `${path.basename(SCHEMA_FILE)} is missing`);
  if (validate === undefined) {
    ajv.addSchema(schema);
    validate = ajv.getSchema(RECORD_ID);
  }
  return validate;
}

function completedFixture() {
  return readJson(path.join(FIXTURES_DIR, 'valid', 'completed.json'));
}

test('the schema compiles in strict mode, with its $id and no format keyword', () => {
  const v = validator();
  assert.equal(typeof v, 'function');
  assert.equal(schema.$schema, DRAFT);
  assert.equal(schema.$id, RECORD_ID);
  // Ajv ships no formats and strict mode throws on an unknown one; patterns carry every string shape.
  assert.equal(/"format"\s*:/.test(schemaText), false, 'a format keyword is present');
  assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
  // Every definition compiles on its own, so a strict-mode objection in an unused corner fails here too.
  for (const def of Object.keys(schema.$defs)) {
    assert.doesNotThrow(() => ajv.compile({ $ref: `${RECORD_ID}#/$defs/${def}` }), `$defs/${def} does not compile`);
  }
});

test('category is FR-053\'s 27 names and the check table covers every check name', () => {
  validator();
  assert.equal(FR053_CATEGORIES.length, 27);
  assert.deepEqual(schema.$defs.category.enum, FR053_CATEGORIES);
  assert.deepEqual(schema.$defs.checkName.enum, CHECK_NAMES);
  // `measured` and `bar` are closed only through the per-name if/then table, so every name must have its branch.
  const covered = schema.$defs.check.allOf.flatMap((branch) => {
    const name = branch.if.properties.name;
    return name.const !== undefined ? [name.const] : name.enum;
  });
  assert.deepEqual([...covered].sort(), [...CHECK_NAMES].sort());
  assert.equal(new Set(covered).size, covered.length, 'a check name has two branches');
});

test('the fixtures plan section 4.1 names exist, and no other', () => {
  const list = (dir) => fs.readdirSync(path.join(FIXTURES_DIR, dir)).filter((f) => f.endsWith('.json')).sort();
  assert.deepEqual(list('valid'), [...VALID].sort());
  assert.deepEqual(list('invalid'), Object.keys(INVALID).sort());
  assert.ok(fs.existsSync(STUB_PARENT_FILE), 'fixtures/stub-parent.schema.json is missing');
});

test('every valid fixture validates', () => {
  const v = validator();
  for (const file of VALID) {
    const record = readJson(path.join(FIXTURES_DIR, 'valid', file));
    assert.ok(v(record), `valid/${file} was rejected: ${describeErrors(v.errors)}`);
  }
});

test('every invalid fixture is rejected at its expected instance path', () => {
  const v = validator();
  for (const [file, expected] of Object.entries(INVALID)) {
    const record = readJson(path.join(FIXTURES_DIR, 'invalid', file));
    assert.equal(v(record), false, `invalid/${file} was accepted`);
    assert.ok(hasExpectedError(v.errors, expected),
      `invalid/${file}: no error at ${JSON.stringify(expected)}: ${describeErrors(v.errors)}`);
  }
});

test('the record validates when embedded by $ref from a parent schema (SC-022, Phase 10\'s execution log)', () => {
  validator();
  const parent = readJson(STUB_PARENT_FILE);
  assert.deepEqual(parent.properties.capture, { $ref: RECORD_ID });
  const validateParent = ajv.compile(parent);
  const embedded = { capture: completedFixture() };
  assert.ok(validateParent(embedded), `completed.json through the stub parent: ${describeErrors(validateParent.errors)}`);
  const wrongVersion = { capture: { ...completedFixture(), schemaVersion: 2 } };
  assert.equal(validateParent(wrongVersion), false, 'schemaVersion 2 through the stub parent was accepted');
  assert.ok(validateParent.errors.some((e) => e.instancePath === '/capture/schemaVersion'), describeErrors(validateParent.errors));
});

test('every object is closed and no property can hold a screen position or offset (DS9)', () => {
  validator();
  for (const [node, pointer] of walkSchema(schema, '')) {
    const where = `capture-record.schema.json#${pointer}`;
    if (typesOf(node).includes('object')) {
      assert.equal(node.additionalProperties, false, `${where}: an object without additionalProperties: false`);
    }
    for (const key of ['patternProperties', 'unevaluatedProperties', 'propertyNames', 'dependentRequired']) {
      assert.equal(node[key], undefined, `${where}: ${key} is not used (every object is closed by its properties)`);
    }
    if (node.additionalProperties !== undefined) {
      assert.equal(node.additionalProperties, false, `${where}: additionalProperties other than false`);
    }
    for (const name of [...Object.keys(node.properties ?? {}), ...(node.required ?? [])]) {
      assert.ok(!POSITIONAL.has(name), `${where}: positional property "${name}"`);
    }
  }
  // Every $defs entry that describes an object is closed (the walk above covers the nested ones).
  for (const [name, def] of Object.entries(schema.$defs)) {
    if (typesOf(def).includes('object')) assert.equal(def.additionalProperties, false, `$defs/${name} is open`);
  }
});

test('a literal recorder argument never carries ddagrab= or an offset, and the source object holds no offset', () => {
  const v = validator();
  const base = completedFixture();
  const sourceAt = base.recorder.args.findIndex((a) => a.source === 'ddagrab');
  assert.ok(sourceAt >= 0, 'completed.json stores the ddagrab source object');
  for (const arg of [
    'ddagrab=output_idx=0:framerate=60:draw_mouse=0:video_size=600x400',
    'offset_y=230',
    'hwdownload,format=bgra:offset_x=0',
  ]) {
    const record = clone(base);
    record.recorder.args[sourceAt] = { arg };
    assert.equal(v(record), false, `{ arg: "${arg}" } was accepted`);
    assert.ok(v.errors.some((e) => e.instancePath === `/recorder/args/${sourceAt}`), describeErrors(v.errors));
  }
  for (const member of ['offset_x', 'offset_y']) {
    const record = clone(base);
    record.recorder.args[sourceAt] = { ...record.recorder.args[sourceAt], [member]: 412 };
    assert.equal(v(record), false, `the ddagrab source with ${member} was accepted`);
  }
});

test('outcome and category agree, and each check\'s evidence is closed per its name', () => {
  const v = validator();
  const completedWithCategory = { ...completedFixture(), category: 'aborted' };
  assert.equal(v(completedWithCategory), false, 'a completed record with a category was accepted');
  const failedWithout = { ...readJson(path.join(FIXTURES_DIR, 'valid', 'failed-host.json')), category: null };
  assert.equal(v(failedWithout), false, 'a failed record without a category was accepted');

  const base = completedFixture();
  const latencyAt = base.checks.findIndex((c) => c.name === 'latency');
  const clippedAt = base.checks.findIndex((c) => c.name === 'not_clipped');
  assert.ok(latencyAt >= 0 && clippedAt >= 0, 'completed.json lists the latency and not_clipped checks');
  // Another check's evidence under this check's name.
  const swapped = clone(base);
  swapped.checks[latencyAt].measured = clone(base.checks[clippedAt].measured);
  assert.equal(v(swapped), false, 'the latency check with not_clipped evidence was accepted');
  // A member outside the check's evidence.
  const extra = clone(base);
  extra.checks[latencyAt].measured.slateX = 10;
  assert.equal(v(extra), false, 'an extra measured member was accepted');
  // A check that ran without its bar.
  const noBar = clone(base);
  noBar.checks[latencyAt].bar = {};
  assert.equal(v(noBar), false, 'the latency check without its bar was accepted');
});
