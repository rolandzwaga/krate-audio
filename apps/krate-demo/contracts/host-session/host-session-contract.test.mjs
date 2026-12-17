// The host session record and session marker contract test (Krate Demo Phase 5, tasks.md T012):
// specs/krate-demo-phase5/spec.md FR-090, FR-091, FR-148 and SC-026's session half; plan
// specs/krate-demo-phase5/plan.md section 4 rows "Session record" and "Session marker", PD15, PD16, D-6.
// Every valid fixture passes; every invalid fixture fails with the keyword and instance path its index.json names.
// A fixture whose name starts `marker-` is a session marker (`.krate-demo-session`), every other one a session record.
// The `marker-*` fixtures are also read by the host's session_env_test.cpp (T023): keep their names.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const VALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'valid');
const INVALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'invalid');
const INDEX_FILE = 'index.json';

// Ajv from the orchestrator package (as contracts/project/project-contract.test.mjs): a bare 'ajv' from this directory
// would resolve apps/krate-demo/contracts/node_modules first, the Presentation wire tests' copy.
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

const SIX_OUTCOMES = ['stopped', 'crashed', 'hung', 'killed', 'refused', 'version_mismatch'];
const ADAPTER_CAUSED = ['version_mismatch', 'hung', 'killed'];
const POSITIONAL = ['x', 'y', 'left', 'top', 'right', 'bottom', 'rect', 'position'];

const CONTRACTS = {
  record: { schemaFile: 'host-session.schema.json', id: 'urn:krate-demo:host-session:v1' },
  marker: { schemaFile: 'session-marker.schema.json', id: 'urn:krate-demo:session-marker:v1' },
};

const REQUIRED_VALID = [
  'stopped-ok.json', 'crashed.json', 'version-mismatch-protocol-violation.json', 'killed-abort.json', 'marker-valid.json',
];
const REQUIRED_INVALID = {
  'version-mismatch-no-reason.json': ['required', ''],
  'hung-no-reason.json': ['required', ''],
  'ok-with-failure.json': ['maxItems', '/failures'],
  'no-failures-key.json': ['required', ''],
  'outcome-aborted.json': ['enum', '/outcome'],
  'marker-v2.json': ['const', '/schemaVersion'],
  'marker-missing-pid.json': ['required', ''],
  'marker-extra-key.json': ['additionalProperties', ''],
  'marker-string-pid.json': ['type', '/adapterPid'],
};

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function listJson(dir) {
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir, { withFileTypes: true })
    .filter((e) => e.isFile() && e.name.endsWith('.json') && e.name !== INDEX_FILE)
    .map((e) => e.name)
    .sort();
}

function readIndex() {
  const file = path.join(INVALID_DIR, INDEX_FILE);
  assert.ok(fs.existsSync(file), `fixtures/invalid/${INDEX_FILE} is missing`);
  const index = readJson(file);
  assert.ok(index !== null && typeof index === 'object' && !Array.isArray(index),
    `${INDEX_FILE} must map file name to [keyword, instancePath]`);
  return index;
}

function contractOf(fixtureName) {
  return fixtureName.startsWith('marker-') ? 'marker' : 'record';
}

function describeErrors(errors) {
  return JSON.stringify((errors ?? []).map((e) => [e.keyword, e.instancePath, e.params]));
}

// Compiled once, strict: a strict-mode objection to either schema fails the run here, before any fixture.
const ajv = new Ajv2020({ strict: true, allErrors: true });
const validators = {};
for (const [name, contract] of Object.entries(CONTRACTS)) {
  validators[name] = ajv.compile(readJson(path.join(CONTRACT_DIR, contract.schemaFile)));
}

function validRecord() {
  return readJson(path.join(VALID_DIR, 'stopped-ok.json'));
}

function errorsOf(validate, doc) {
  const ok = validate(doc);
  return { ok, errors: validate.errors ?? [] };
}

// Every object schema in a schema document (a JSON walk over every subschema).
function walkSchemas(node, at, visit) {
  if (Array.isArray(node)) {
    node.forEach((child, i) => walkSchemas(child, `${at}/${i}`, visit));
    return;
  }
  if (node === null || typeof node !== 'object') return;
  visit(node, at);
  for (const [key, child] of Object.entries(node)) {
    // `properties` / `$defs` map names to schemas; the names themselves are not schemas.
    if ((key === 'properties' || key === '$defs') && child !== null && typeof child === 'object') {
      for (const [name, sub] of Object.entries(child)) walkSchemas(sub, `${at}/${key}/${name}`, visit);
    } else if (key !== 'const' && key !== 'enum' && key !== 'required') {
      walkSchemas(child, `${at}/${key}`, visit);
    }
  }
}

for (const [name, contract] of Object.entries(CONTRACTS)) {
  test(`${name}: the schema is draft 2020-12 with $id ${contract.id}, schemaVersion const 1, no format keyword`, () => {
    const text = fs.readFileSync(path.join(CONTRACT_DIR, contract.schemaFile), 'utf8');
    const schema = JSON.parse(text);
    assert.equal(schema.$schema, 'https://json-schema.org/draft/2020-12/schema');
    assert.equal(schema.$id, contract.id);
    assert.equal(schema.type, 'object');
    assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
    assert.ok(schema.required.includes('schemaVersion'), 'schemaVersion is not required');
    // Ajv ships no formats, and strict mode throws on an unknown one: timestamps and hashes are patterns.
    assert.equal(/"format"\s*:/.test(text), false, 'a format keyword is present');
  });

  test(`${name}: no object without additionalProperties: false and no positional property`, () => {
    const schema = readJson(path.join(CONTRACT_DIR, contract.schemaFile));
    const open = [];
    const positional = [];
    walkSchemas(schema, '', (node, at) => {
      const isObject = node.type === 'object' || (Array.isArray(node.type) && node.type.includes('object'));
      if (isObject && node.additionalProperties !== false) open.push(at || '/');
      if (node.properties && typeof node.properties === 'object') {
        for (const prop of Object.keys(node.properties)) {
          if (POSITIONAL.includes(prop)) positional.push(`${at}/properties/${prop}`);
        }
      }
    });
    assert.deepEqual(open, [], 'object schemas without additionalProperties: false');
    assert.deepEqual(positional, [], 'positional properties');
  });
}

test('every required fixture exists and every invalid fixture is indexed', () => {
  const valid = listJson(VALID_DIR);
  for (const fixture of REQUIRED_VALID) assert.ok(valid.includes(fixture), `valid fixture ${fixture} is missing`);
  const index = readIndex();
  for (const [fixture, expected] of Object.entries(REQUIRED_INVALID)) {
    assert.deepEqual(index[fixture], expected, `invalid fixture ${fixture} is not indexed as ${JSON.stringify(expected)}`);
  }
  assert.deepEqual(Object.keys(index).sort(), listJson(INVALID_DIR));
  for (const [fixture, row] of Object.entries(index)) {
    assert.ok(Array.isArray(row) && row.length === 2 && row.every((v) => typeof v === 'string'),
      `${fixture}: the row must be [keyword, instancePath]`);
  }
});

for (const fixture of listJson(VALID_DIR)) {
  test(`valid fixture ${fixture} passes the ${contractOf(fixture)} schema`, () => {
    const validate = validators[contractOf(fixture)];
    const { ok, errors } = errorsOf(validate, readJson(path.join(VALID_DIR, fixture)));
    assert.ok(ok, `rejected: ${describeErrors(errors)}`);
  });
}

{
  const index = fs.existsSync(path.join(INVALID_DIR, INDEX_FILE)) ? readIndex() : {};
  for (const fixture of listJson(INVALID_DIR)) {
    const [keyword, instancePath] = index[fixture] ?? ['(not indexed)', '(not indexed)'];
    test(`invalid fixture ${fixture} fails the ${contractOf(fixture)} schema with ${keyword} at '${instancePath}'`, () => {
      const validate = validators[contractOf(fixture)];
      const { ok, errors } = errorsOf(validate, readJson(path.join(INVALID_DIR, fixture)));
      assert.equal(ok, false, 'accepted by the schema');
      assert.ok(errors.some((e) => e.keyword === keyword && e.instancePath === instancePath),
        `no ${keyword} at '${instancePath}'; got ${describeErrors(errors)}`);
    });
  }
}

// The valid fixtures carry the shape their names claim, so a valid verdict proves what FR-090 / FR-091 say.
test('the valid record fixtures hold the outcomes and fields their names claim', () => {
  const read = (f) => readJson(path.join(VALID_DIR, f));
  const stopped = read('stopped-ok.json');
  assert.equal(stopped.outcome, 'stopped');
  assert.equal(stopped.ok, true);
  assert.deepEqual(stopped.failures, []);
  const crashed = read('crashed.json');
  assert.equal(crashed.outcome, 'crashed');
  assert.equal(crashed.wavMayBeTruncated, true);
  const mismatch = read('version-mismatch-protocol-violation.json');
  assert.equal(mismatch.outcome, 'version_mismatch');
  assert.equal(mismatch.endReason, 'protocol_violation: /params/phase must be equal to one of the allowed values');
  const killed = read('killed-abort.json');
  assert.equal(killed.outcome, 'killed');
  assert.match(killed.endReason, /^abort: ./);
});

test('six outcomes only', () => {
  const schema = readJson(path.join(CONTRACT_DIR, CONTRACTS.record.schemaFile));
  assert.deepEqual([...schema.properties.outcome.enum].sort(), [...SIX_OUTCOMES].sort());
  const validate = validators.record;
  for (const outcome of SIX_OUTCOMES) {
    const doc = { ...validRecord(), outcome, ok: outcome === 'stopped' };
    if (ADAPTER_CAUSED.includes(outcome)) doc.endReason = 'abort: user';
    const { ok, errors } = errorsOf(validate, doc);
    assert.ok(ok, `${outcome} rejected: ${describeErrors(errors)}`);
  }
  const { ok, errors } = errorsOf(validate, readJson(path.join(INVALID_DIR, 'outcome-aborted.json')));
  assert.equal(ok, false, 'outcome "aborted" accepted');
  assert.ok(errors.some((e) => e.keyword === 'enum' && e.instancePath === '/outcome'), describeErrors(errors));
});

test('ok and failures required', () => {
  const validate = validators.record;
  const missing = (doc) => {
    const { ok, errors } = errorsOf(validate, doc);
    assert.equal(ok, false, 'accepted');
    return errors.filter((e) => e.keyword === 'required' && e.instancePath === '').map((e) => e.params.missingProperty);
  };
  assert.ok(missing(readJson(path.join(INVALID_DIR, 'no-failures-key.json'))).includes('failures'));
  const noOk = validRecord();
  delete noOk.ok;
  assert.ok(missing(noOk).includes('ok'));
});

test('ok true only with stopped and no failures', () => {
  const validate = validators.record;
  const withFailure = errorsOf(validate, readJson(path.join(INVALID_DIR, 'ok-with-failure.json')));
  assert.equal(withFailure.ok, false, 'ok: true with a failure accepted');
  assert.ok(withFailure.errors.some((e) => e.keyword === 'maxItems' && e.instancePath === '/failures'),
    describeErrors(withFailure.errors));
  for (const outcome of SIX_OUTCOMES.filter((o) => o !== 'stopped')) {
    const doc = { ...validRecord(), outcome, ok: true, endReason: 'abort: user' };
    const { ok, errors } = errorsOf(validate, doc);
    assert.equal(ok, false, `ok: true with outcome ${outcome} accepted`);
    assert.ok(errors.some((e) => e.keyword === 'const' && e.instancePath === '/outcome'), describeErrors(errors));
  }
  // ok: false stays valid for a stopped run that recorded a failure (FR-025, FR-039).
  const failed = { ...validRecord(), ok: false, failures: [{ name: 'wav_ring_overflow', count: 3 }] };
  assert.ok(validate(failed), describeErrors(validate.errors));
});

test('endReason required for version_mismatch, hung and killed', () => {
  const validate = validators.record;
  for (const fixture of ['version-mismatch-no-reason.json', 'hung-no-reason.json']) {
    const { ok, errors } = errorsOf(validate, readJson(path.join(INVALID_DIR, fixture)));
    assert.equal(ok, false, `${fixture} accepted`);
    assert.ok(errors.some((e) => e.keyword === 'required' && e.params.missingProperty === 'endReason'),
      `${fixture}: ${describeErrors(errors)}`);
  }
  for (const outcome of ADAPTER_CAUSED) {
    const doc = { ...validRecord(), outcome, ok: false };
    delete doc.endReason;
    const { ok, errors } = errorsOf(validate, doc);
    assert.equal(ok, false, `${outcome} without endReason accepted`);
    assert.ok(errors.some((e) => e.keyword === 'required' && e.params.missingProperty === 'endReason'),
      `${outcome}: ${describeErrors(errors)}`);
    const empty = errorsOf(validate, { ...doc, endReason: '' });
    assert.equal(empty.ok, false, `${outcome} with an empty endReason accepted`);
  }
  // The outcomes the adapter did not cause need no reason.
  for (const outcome of ['stopped', 'crashed', 'refused']) {
    const doc = { ...validRecord(), outcome, ok: false };
    delete doc.endReason;
    assert.ok(validate(doc), `${outcome}: ${describeErrors(validate.errors)}`);
  }
});

test('marker: wrong version, missing field, extra key, string pid rejected', () => {
  const validate = validators.marker;
  const valid = readJson(path.join(VALID_DIR, 'marker-valid.json'));
  assert.deepEqual(Object.keys(valid).sort(), ['adapterPid', 'createdEpochSeconds', 'schemaVersion']);
  assert.ok(validate(valid), describeErrors(validate.errors));
  const cases = [
    ['marker-v2.json', (e) => e.keyword === 'const' && e.instancePath === '/schemaVersion'],
    ['marker-missing-pid.json', (e) => e.keyword === 'required' && e.params.missingProperty === 'adapterPid'],
    ['marker-extra-key.json', (e) => e.keyword === 'additionalProperties' && e.instancePath === ''],
    ['marker-string-pid.json', (e) => e.keyword === 'type' && e.instancePath === '/adapterPid'],
  ];
  for (const [fixture, expected] of cases) {
    const { ok, errors } = errorsOf(validate, readJson(path.join(INVALID_DIR, fixture)));
    assert.equal(ok, false, `${fixture} accepted`);
    assert.ok(errors.some(expected), `${fixture}: ${describeErrors(errors)}`);
  }
  // Every other field shape the host checks by hand (plan PD16): non-negative integers only.
  for (const [field, value] of [['createdEpochSeconds', -1], ['adapterPid', 1.5], ['createdEpochSeconds', '1']]) {
    assert.equal(validate({ ...valid, [field]: value }), false, `${field} = ${JSON.stringify(value)} accepted`);
  }
});
