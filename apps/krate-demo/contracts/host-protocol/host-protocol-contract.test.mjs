// The host control protocol v1 contract test (Krate Demo Phase 5, tasks.md T010): specs/krate-demo-phase5/spec.md
// FR-080 to FR-089, FR-139, SC-026 (schema half), SC-005 (a `param` entry without `transition`); plan
// specs/krate-demo-phase5/plan.md PD3 (the 26 methods and 9 notifications), section 3.3 (error names and codes),
// section 3.5 (payloads) and section 4 (contract layout, "No open object anywhere").
//
// Layout: one `<stem>.schema.json` per method and notification (stem = the name with `.` -> `-`), `$id`
// `urn:krate-demo:host-protocol:v1:<stem>`, `$defs.request` / `$defs.response` (methods) or `$defs.notification`;
// `common.schema.json` holds the envelope, the shared types, the error response (`$defs.error`) and `$defs.request`, the
// dispatch over the 26 method requests. Fixtures live in `fixtures/{valid,invalid}/<dir>/*.json`, where `<dir>` is a
// schema stem, `error` (common's `$defs.error`) or `common`. Each fixture names its `$defs` target in a top-level
// `"$target"` key (`request`, `response`, `notification` or `error`); an invalid fixture may add `"$rejectedAt"`, an
// instance path at which Ajv must report an error, so it cannot pass by failing for an unrelated reason. Both keys are
// removed before validating.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const FIXTURES_DIR = path.join(CONTRACT_DIR, 'fixtures');
const LOCK_FILE = path.join(CONTRACT_DIR, 'host-protocol.lock.json');
const SCHEMA_SUFFIX = '.schema.json';
const ID_PREFIX = 'urn:krate-demo:host-protocol:v1:';
const DRAFT = 'https://json-schema.org/draft/2020-12/schema';

// Ajv from the orchestrator package (as contracts/project/project-contract.test.mjs does): a bare 'ajv' from this
// directory would resolve apps/krate-demo/contracts/node_modules first, the Presentation wire tests' copy.
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

// Plan PD3, in its order, plus `slate.drawn` (specs/krate-demo-phase9/plan.md PD3, section 4.2; FR-032, FR-061). The
// test holds its own copy so the lock file cannot drift from the plan unnoticed.
const PD3_METHODS = [
  'host.capabilities', 'host.ping', 'plugin.load', 'plugin.unload', 'plugin.listParameters', 'process.configure',
  'process.start', 'process.stop', 'process.stats', 'param.set', 'param.get', 'schedule.upload', 'schedule.clear',
  'transport.panic', 'preset.load', 'state.capture', 'state.apply', 'state.reset', 'editor.open', 'editor.close',
  'window.focus', 'window.setContentScale', 'window.setSize', 'window.info', 'window.setTheme', 'host.shutdown',
];
const PD3_NOTIFICATIONS = [
  'host.ready', 'host.heartbeat', 'host.log', 'schedule.applied', 'plugin.edit', 'plugin.restart', 'editor.closed',
  'host.error', 'host.exiting', 'slate.drawn',
];

// Plan section 4: "No schema defines x, y, left, top, right, bottom, rect or position" (FR-088, DS12).
const POSITIONAL = new Set(['x', 'y', 'left', 'top', 'right', 'bottom', 'rect', 'position']);
const TARGETS = new Set(['request', 'response', 'notification', 'error']);
// The invalid fixtures tasks.md T010 names (directory/file).
const REQUIRED_INVALID = [
  'common/unknown-method.json',
  'common/missing-protocol.json',
  'schedule-upload/control-change.json',
  'schedule-upload/value-1.5.json',
  'schedule-upload/param-without-transition.json',
  'process-start/negative-start.json',
  'window-info/position.json',
  'error/position.json',
];

const stemOf = (name) => name.replaceAll('.', '-');

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function schemaFiles() {
  return fs.readdirSync(CONTRACT_DIR).filter((f) => f.endsWith(SCHEMA_SUFFIX)).sort();
}

function schemaStems() {
  return schemaFiles().map((f) => f.slice(0, -SCHEMA_SUFFIX.length));
}

/** `fixtures/<kind>/<dir>/<file>.json` as `{dir, file, full}`, sorted. */
function listFixtures(kind) {
  const root = path.join(FIXTURES_DIR, kind);
  if (!fs.existsSync(root)) return [];
  const out = [];
  for (const dir of fs.readdirSync(root, { withFileTypes: true }).filter((e) => e.isDirectory())) {
    for (const file of fs.readdirSync(path.join(root, dir.name)).filter((f) => f.endsWith('.json'))) {
      out.push({ dir: dir.name, file, full: path.join(root, dir.name, file) });
    }
  }
  return out.sort((a, b) => `${a.dir}/${a.file}`.localeCompare(`${b.dir}/${b.file}`));
}

/** The schema stem a fixture directory validates against. */
function schemaStemOfDir(dir) {
  return dir === 'error' ? 'common' : dir;
}

function splitFixture(fixture) {
  const raw = readJson(fixture.full);
  assert.ok(raw !== null && typeof raw === 'object' && !Array.isArray(raw), `${fixture.dir}/${fixture.file}: not an object`);
  const { $target: target, $rejectedAt: rejectedAt, ...message } = raw;
  assert.ok(TARGETS.has(target), `${fixture.dir}/${fixture.file}: "$target" must be one of ${[...TARGETS].join(', ')}`);
  return { target, rejectedAt, message };
}

function describeErrors(errors) {
  return JSON.stringify((errors ?? []).map((e) => [e.keyword, e.instancePath, e.message]).slice(0, 12));
}

// Every schema of the directory (T011's notification files included) is registered before any compile, so the
// cross-file `$ref`s resolve.
const ajv = new Ajv2020({ strict: true, allErrors: true });
const schemas = new Map();
for (const stem of schemaStems()) {
  const schema = readJson(path.join(CONTRACT_DIR, `${stem}${SCHEMA_SUFFIX}`));
  schemas.set(stem, schema);
  ajv.addSchema(schema);
}

const targetValidators = new Map();
function validatorFor(stem, target) {
  const key = `${stem}#${target}`;
  if (!targetValidators.has(key)) {
    const schema = schemas.get(stem);
    assert.ok(schema, `no schema ${stem}${SCHEMA_SUFFIX}`);
    assert.ok(schema.$defs?.[target], `${stem}${SCHEMA_SUFFIX} has no $defs.${target}`);
    targetValidators.set(key, ajv.compile({ $ref: `${ID_PREFIX}${stem}#/$defs/${target}` }));
  }
  return targetValidators.get(key);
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

test('every schema compiles and its $id is urn:krate-demo:host-protocol:v1:<stem>', () => {
  const stems = schemaStems();
  assert.ok(stems.includes('common'), 'common.schema.json is missing');
  for (const stem of stems) {
    const schema = schemas.get(stem);
    assert.equal(schema.$schema, DRAFT, `${stem}: $schema`);
    assert.equal(schema.$id, `${ID_PREFIX}${stem}`, `${stem}: $id`);
    const text = fs.readFileSync(path.join(CONTRACT_DIR, `${stem}${SCHEMA_SUFFIX}`), 'utf8');
    // Ajv ships no formats and strict mode throws on an unknown one; patterns carry every string shape.
    assert.equal(/"format"\s*:/.test(text), false, `${stem}: a format keyword is present`);
    // A root holds only $defs, so compiling the root compiles nothing: every definition is compiled on its own, and a
    // strict-mode objection anywhere fails here.
    assert.ok(Object.keys(schema.$defs ?? {}).length > 0, `${stem}: no $defs`);
    for (const def of Object.keys(schema.$defs)) {
      assert.doesNotThrow(() => validatorFor(stem, def), `${stem}#/$defs/${def} does not compile`);
    }
  }
});

test('the lock file lists exactly the 26 methods and 10 notifications', () => {
  const lock = readJson(LOCK_FILE);
  assert.equal(lock.schemaVersion, 1);
  assert.equal(lock.protocol, 1);
  assert.equal(lock.idPrefix, ID_PREFIX);
  assert.deepEqual(lock.methods, PD3_METHODS);
  assert.deepEqual(lock.notifications, PD3_NOTIFICATIONS);
  assert.deepEqual(Object.keys(lock).sort(), ['idPrefix', 'methods', 'notifications', 'protocol', 'schemaVersion']);

  // Every lock entry has its schema file and every schema file is in the lock (common aside).
  const expected = ['common', ...PD3_METHODS.map(stemOf), ...PD3_NOTIFICATIONS.map(stemOf)].sort();
  assert.deepEqual(schemaStems(), expected);

  for (const method of PD3_METHODS) {
    const schema = schemas.get(stemOf(method));
    assert.ok(schema.$defs?.request && schema.$defs?.response, `${method}: $defs.request and $defs.response`);
    assert.deepEqual(schema.$defs.request.properties?.method, { const: method }, `${method}: request method const`);
    assert.equal(schema.$defs.notification, undefined, `${method}: a method file holds no notification`);
  }
  for (const name of PD3_NOTIFICATIONS) {
    const schema = schemas.get(stemOf(name));
    assert.ok(schema.$defs?.notification, `${name}: $defs.notification`);
    assert.equal(schema.$defs.request, undefined, `${name}: a notification file holds no request`);
    assert.equal(schema.$defs.response, undefined, `${name}: a notification file holds no response`);
  }

  // FR-089: no method outside the 26, in the name enum and in common's request dispatch.
  const common = schemas.get('common');
  assert.deepEqual(common.$defs.methodName.enum, PD3_METHODS);
  assert.deepEqual(common.$defs.request.oneOf.map((b) => b.$ref),
    PD3_METHODS.map((m) => `${ID_PREFIX}${stemOf(m)}#/$defs/request`));
});

test('every method and notification has its valid fixtures, and the named invalid ones exist', () => {
  const valid = listFixtures('valid');
  const invalid = listFixtures('invalid');
  const stems = new Set(schemaStems());
  for (const f of [...valid, ...invalid]) {
    assert.ok(f.dir === 'error' || stems.has(f.dir), `fixture directory ${f.dir} names no schema`);
  }
  const targetsOf = (dir) => new Set(valid.filter((f) => f.dir === dir).map((f) => splitFixture(f).target));
  for (const method of PD3_METHODS) {
    const t = targetsOf(stemOf(method));
    assert.ok(t.has('request') && t.has('response'), `${method}: needs a valid request and a valid response fixture`);
  }
  for (const name of PD3_NOTIFICATIONS) {
    assert.ok(targetsOf(stemOf(name)).has('notification'), `${name}: needs a valid notification fixture`);
  }
  assert.ok(targetsOf('error').has('error'), 'error: needs a valid error fixture');
  const invalidNames = new Set(invalid.map((f) => `${f.dir}/${f.file}`));
  for (const name of REQUIRED_INVALID) assert.ok(invalidNames.has(name), `invalid fixture ${name} is missing`);
});

test('every valid fixture validates', () => {
  const fixtures = listFixtures('valid');
  assert.ok(fixtures.length > 0, 'no valid fixtures');
  for (const f of fixtures) {
    const { target, message } = splitFixture(f);
    const validate = validatorFor(schemaStemOfDir(f.dir), target);
    assert.ok(validate(message), `valid/${f.dir}/${f.file} was rejected: ${describeErrors(validate.errors)}`);
  }
});

test('every invalid fixture is rejected', () => {
  const fixtures = listFixtures('invalid');
  assert.ok(fixtures.length > 0, 'no invalid fixtures');
  for (const f of fixtures) {
    const { target, rejectedAt, message } = splitFixture(f);
    const validate = validatorFor(schemaStemOfDir(f.dir), target);
    assert.equal(validate(message), false, `invalid/${f.dir}/${f.file} was accepted`);
    if (rejectedAt !== undefined) {
      assert.ok(validate.errors.some((e) => e.instancePath === rejectedAt),
        `invalid/${f.dir}/${f.file}: no error at ${rejectedAt}: ${describeErrors(validate.errors)}`);
    }
  }
});

test('no object without additionalProperties: false and no positional property', () => {
  for (const [stem, schema] of schemas) {
    for (const [node, pointer] of walkSchema(schema, '')) {
      if (pointer === '') continue; // the root holds $defs only
      const where = `${stem}${SCHEMA_SUFFIX}#${pointer}`;
      const isObject = typesOf(node).includes('object');
      if (isObject) assert.equal(node.additionalProperties, false, `${where}: an object without additionalProperties: false`);
      // A `properties` keyword only binds a typed object, so no closed-looking schema escapes the rule above.
      if (node.properties !== undefined) assert.ok(isObject, `${where}: properties without type "object"`);
      for (const key of ['patternProperties', 'unevaluatedProperties', 'propertyNames']) {
        assert.equal(node[key], undefined, `${where}: ${key} is not used (every object is closed by its properties)`);
      }
      for (const name of [...Object.keys(node.properties ?? {}), ...(node.required ?? [])]) {
        assert.ok(!POSITIONAL.has(name), `${where}: positional property "${name}"`);
      }
    }
    const root = schema;
    assert.deepEqual(Object.keys(root).filter((k) => !['$schema', '$id', '$comment', '$defs'].includes(k)), [],
      `${stem}: the root holds only $schema, $id, $comment and $defs`);
  }
});

test('every message carries jsonrpc 2.0 and protocol 1', () => {
  // Structure: every message definition requires both members, each common's envelope definition by reference or an
  // inline schema with the same `const`.
  const ENVELOPE = { jsonrpc: '2.0', protocol: 1 };
  for (const [stem, schema] of schemas) {
    const envelopeRef = (name) => [`${ID_PREFIX}common#/$defs/${name}`, ...(stem === 'common' ? [`#/$defs/${name}`] : [])];
    for (const target of TARGETS) {
      const def = schema.$defs?.[target];
      if (def === undefined || (stem === 'common' && target === 'request')) continue;
      const where = `${stem}#/$defs/${target}`;
      for (const [member, value] of Object.entries(ENVELOPE)) {
        assert.ok(def.required?.includes(member), `${where}: ${member} is not required`);
        const prop = def.properties?.[member] ?? {};
        assert.ok(envelopeRef(member).includes(prop.$ref) || prop.const === value,
          `${where}: ${member} is neither common's definition nor const ${JSON.stringify(value)}`);
      }
      assert.equal(def.required.includes('id'), target !== 'notification', `${where}: id presence`);
    }
  }
  const common = schemas.get('common');
  assert.deepEqual(common.$defs.jsonrpc, { type: 'string', const: '2.0' });
  assert.deepEqual(common.$defs.protocol, { type: 'integer', const: 1 });

  // Behaviour: every valid fixture fails once its envelope is broken.
  for (const f of listFixtures('valid')) {
    const { target, message } = splitFixture(f);
    const validate = validatorFor(schemaStemOfDir(f.dir), target);
    const name = `valid/${f.dir}/${f.file}`;
    const without = (m, key) => Object.fromEntries(Object.entries(m).filter(([k]) => k !== key));
    for (const [label, mutate] of [
      ['protocol 2', (m) => ({ ...m, protocol: 2 })],
      ['protocol "1"', (m) => ({ ...m, protocol: '1' })],
      ['no protocol', (m) => without(m, 'protocol')],
      ['jsonrpc 1.0', (m) => ({ ...m, jsonrpc: '1.0' })],
      ['no jsonrpc', (m) => without(m, 'jsonrpc')],
    ]) {
      assert.equal(validate(mutate(message)), false, `${name} with ${label} was accepted`);
    }
  }
});
