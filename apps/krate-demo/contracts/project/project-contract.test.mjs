// The project manifest and plugin-build contracts (Krate Demo Phase 4, T006): specs/krate-demo-phase4/spec.md FR-033,
// FR-034, FR-039 (schema half); the schema halves of SC-003 (an unknown kind) and SC-016 (a `password` member);
// plan specs/krate-demo-phase4/plan.md section 4 and section 7, row "SC-003, SC-016 schema halves; FR-034".
// The four published kinds, keyed by the preset: specs/krate-demo-phase22/plan.md 3.9, tasks.md T025.
// element-areas, keyed by the demo segment and gated like a recording: specs/krate-demo-phase23/plan.md 3.7, tasks.md T032.
// Every valid fixture passes; every invalid fixture fails with the keyword and instance path its index.json names.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const FIXTURES_DIR = path.join(CONTRACT_DIR, 'fixtures');
const INDEX_FILE = 'index.json';

// Ajv from the orchestrator package (plan PD3): a bare 'ajv' from this directory would resolve
// apps/krate-demo/contracts/node_modules first, the Presentation wire tests' copy.
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

// The two contracts, each with its fixture directories and the cases FR-034 requires at least.
const CONTRACTS = [
  {
    name: 'project',
    schemaFile: 'project.schema.json',
    id: 'urn:krate-demo:project:v1',
    validDir: path.join(FIXTURES_DIR, 'valid'),
    invalidDir: path.join(FIXTURES_DIR, 'invalid'),
    requiredValid: ['empty.json', 'full.json', 'replay-map-part.json'],
    requiredInvalid: {
      'replay-map-with-demo-sha.json': ['oneOf', '/artifacts/0/inputs/1'],
      'unknown-kind.json': ['enum', '/artifacts/0/kind'],
      'unknown-top-member.json': ['additionalProperties', ''],
      'password-entry-member.json': ['additionalProperties', '/artifacts/0'],
      'keyed-kind-without-key.json': ['required', '/artifacts/0'],
      'published-kind-without-key.json': ['required', '/artifacts/0'],
      'element-areas-without-key.json': ['required', '/artifacts/0'],
      'element-areas-without-gated-by.json': ['required', '/artifacts/0'],
      'unkeyed-kind-with-key.json': ['false schema', '/artifacts/0/key'],
      'key-with-separator.json': ['pattern', '/artifacts/0/key'],
      'schema-version-2.json': ['const', '/schemaVersion'],
      'missing-sha256.json': ['required', '/artifacts/0'],
      'upper-case-sha256.json': ['pattern', '/artifacts/0/sha256'],
      'provenance-string.json': ['type', '/provenance'],
    },
  },
  {
    name: 'plugin-build',
    schemaFile: 'plugin-build.schema.json',
    id: 'urn:krate-demo:plugin-build:v1',
    validDir: path.join(FIXTURES_DIR, 'plugin-build', 'valid'),
    invalidDir: path.join(FIXTURES_DIR, 'plugin-build', 'invalid'),
    requiredValid: ['one.json'],
    requiredInvalid: {
      'schema-version-2.json': ['const', '/schemaVersion'],
      'missing-bundle-sha256.json': ['required', ''],
      'unknown-member.json': ['additionalProperties', ''],
      'array.json': ['type', ''],
      'relative-module.json': ['pattern', '/module'],
    },
  },
];

const ALL_KINDS = [
  'demo-file', 'plugin-metadata', 'plugin-build', 'validation-report', 'execution-log', 'screen-recording',
  'plugin-audio', 'element-areas', 'voice-audio', 'narration-track', 'subtitles', 'assembly-config', 'final-video',
  'published-assembly', 'published-subtitles', 'published-thumbnail', 'published-video',
];
const REPLAY_KINDS = ['execution-log', 'screen-recording', 'plugin-audio', 'element-areas'];
const PUBLISHED_KINDS = ALL_KINDS.filter((kind) => kind.startsWith('published-'));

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

function readIndex(dir) {
  const file = path.join(dir, INDEX_FILE);
  assert.ok(fs.existsSync(file), `${path.relative(CONTRACT_DIR, file)} is missing`);
  const index = readJson(file);
  assert.ok(index !== null && typeof index === 'object' && !Array.isArray(index),
    `${INDEX_FILE} must map file name to [keyword, instancePath]`);
  return index;
}

function describeErrors(errors) {
  return JSON.stringify((errors ?? []).map((e) => [e.keyword, e.instancePath]));
}

// Compiled once, strict: a strict-mode objection to either schema fails the run here, before any fixture (plan R8).
const ajv = new Ajv2020({ strict: true, allErrors: true });
const validators = new Map();
for (const contract of CONTRACTS) {
  const schema = readJson(path.join(CONTRACT_DIR, contract.schemaFile));
  validators.set(contract.name, ajv.compile(schema));
}

for (const contract of CONTRACTS) {
  const validate = validators.get(contract.name);

  test(`${contract.name}: the schema is draft 2020-12 with $id ${contract.id} and no format keyword`, () => {
    const text = fs.readFileSync(path.join(CONTRACT_DIR, contract.schemaFile), 'utf8');
    const schema = JSON.parse(text);
    assert.equal(schema.$schema, 'https://json-schema.org/draft/2020-12/schema');
    assert.equal(schema.$id, contract.id);
    assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
    assert.equal(schema.additionalProperties, false);
    // Timestamps are a pattern: Ajv ships no formats, and strict mode throws on an unknown one (plan PD2).
    assert.equal(/"format"\s*:/.test(text), false, 'a format keyword is present');
  });

  test(`${contract.name}: every FR-034 case has its fixture`, () => {
    const valid = listJson(contract.validDir);
    for (const name of contract.requiredValid) assert.ok(valid.includes(name), `valid fixture ${name} is missing`);
    const index = readIndex(contract.invalidDir);
    for (const [name, expected] of Object.entries(contract.requiredInvalid)) {
      assert.deepEqual(index[name], expected, `invalid fixture ${name} is not indexed as ${JSON.stringify(expected)}`);
    }
  });

  test(`${contract.name}: every invalid fixture is listed and every listed file exists`, () => {
    const index = readIndex(contract.invalidDir);
    const onDisk = listJson(contract.invalidDir);
    assert.ok(onDisk.length > 0, 'no invalid fixture');
    assert.deepEqual(Object.keys(index).sort(), onDisk);
    for (const [name, row] of Object.entries(index)) {
      assert.ok(Array.isArray(row) && row.length === 2 && row.every((v) => typeof v === 'string'),
        `${name}: the row must be [keyword, instancePath]`);
    }
  });

  for (const name of listJson(contract.validDir)) {
    test(`valid fixture ${contract.name}/${name} passes`, () => {
      const ok = validate(readJson(path.join(contract.validDir, name)));
      assert.ok(ok, `rejected: ${describeErrors(validate.errors)}`);
    });
  }

  const index = fs.existsSync(path.join(contract.invalidDir, INDEX_FILE)) ? readIndex(contract.invalidDir) : {};
  for (const name of listJson(contract.invalidDir)) {
    const row = index[name] ?? ['(not indexed)', '(not indexed)'];
    const [keyword, instancePath] = row;
    test(`invalid fixture ${contract.name}/${name} fails with ${keyword} at '${instancePath}'`, () => {
      const ok = validate(readJson(path.join(contract.invalidDir, name)));
      assert.equal(ok, false, 'accepted by the schema');
      const errors = validate.errors ?? [];
      assert.ok(errors.some((e) => e.keyword === keyword && e.instancePath === instancePath),
        `no ${keyword} at '${instancePath}'; got ${describeErrors(errors)}`);
    });
  }
}

// The fixtures carry the shape their names claim, so a valid verdict proves what FR-034 says it does.
test('project: the full valid fixture holds every kind, gatedBy on the replay kinds and open provenance', () => {
  const doc = readJson(path.join(FIXTURES_DIR, 'valid', 'full.json'));
  assert.deepEqual([...new Set(doc.artifacts.map((e) => e.kind))].sort(), [...ALL_KINDS].sort());
  for (const entry of doc.artifacts) {
    assert.equal(Object.hasOwn(entry, 'gatedBy'), REPLAY_KINDS.includes(entry.kind), `${entry.kind}: gatedBy`);
  }
  const forms = new Set(doc.artifacts.flatMap((e) => e.inputs.map((i) => ('set' in i ? 'set' : 'part' in i ? 'part' : 'whole'))));
  assert.deepEqual([...forms].sort(), ['part', 'set', 'whole']);
  for (const member of ['manualUrl', 'model', 'note']) {
    assert.ok(Object.hasOwn(doc.provenance, member), `provenance.${member} is missing`);
  }
});

test('project: the four published entries of web are valid, and each is refused without its key', () => {
  const validate = validators.get('project');
  const doc = readJson(path.join(FIXTURES_DIR, 'valid', 'full.json'));
  const published = doc.artifacts.filter((e) => PUBLISHED_KINDS.includes(e.kind));
  assert.deepEqual(published.map((e) => [e.kind, e.key]), PUBLISHED_KINDS.map((kind) => [kind, 'web']));
  assert.ok(validate(doc), `rejected: ${describeErrors(validate.errors)}`);
  for (const entry of published) {
    const { key, ...keyless } = entry;
    assert.equal(key, 'web');
    assert.equal(validate({ ...doc, artifacts: [keyless] }), false, `${entry.kind} without a key is accepted`);
    assert.ok((validate.errors ?? []).some((e) => e.keyword === 'required' && e.instancePath === '/artifacts/0' &&
      e.params.missingProperty === 'key'), `${entry.kind}: got ${describeErrors(validate.errors)}`);
  }
});

test('project: an element-areas entry without its key or without gatedBy is refused for exactly that member', () => {
  const validate = validators.get('project');
  for (const [name, missing] of [['without-key', 'key'], ['without-gated-by', 'gatedBy']]) {
    const doc = readJson(path.join(FIXTURES_DIR, 'invalid', `element-areas-${name}.json`));
    assert.equal(doc.artifacts[0].kind, 'element-areas');
    assert.equal(validate(doc), false, `${name} is accepted`);
    const required = (validate.errors ?? []).filter((e) => e.keyword === 'required');
    assert.deepEqual(required.map((e) => e.params.missingProperty), [missing]);
  }
});

test('project: the empty valid fixture has no artifact', () => {
  assert.deepEqual(readJson(path.join(FIXTURES_DIR, 'valid', 'empty.json')).artifacts, []);
});

test('project: the password fixture is refused for its password member (SC-016 schema half)', () => {
  const validate = validators.get('project');
  assert.equal(validate(readJson(path.join(FIXTURES_DIR, 'invalid', 'password-entry-member.json'))), false);
  assert.ok((validate.errors ?? []).some((e) => e.keyword === 'additionalProperties' &&
    e.instancePath === '/artifacts/0' && e.params.additionalProperty === 'password'),
  `got ${describeErrors(validate.errors)}`);
});

// Krate Demo Phase 6, T011: the replay-map part form (specs/krate-demo-phase6/plan.md PD7 and section 7.1 row 3;
// SC-027, SC-023 schema half, SC-014 manifest half; FR-053, FR-057).
const SHA256 = /^[0-9a-f]{64}$/;

test('project: a replay entry with the replay-map part form validates (SC-027)', () => {
  const validate = validators.get('project');
  const doc = readJson(path.join(FIXTURES_DIR, 'valid', 'replay-map-part.json'));
  const replays = doc.artifacts.filter((e) => REPLAY_KINDS.includes(e.kind));
  assert.ok(replays.length > 0, 'the fixture holds no replay entry');
  for (const entry of replays) {
    assert.equal(entry.inputs.length, 3, `${entry.kind}: three inputs`);
    const [segment, replayMap, build] = entry.inputs;
    assert.equal(segment.kind, 'demo-file');
    assert.match(segment.part, /^segment-replay:/);
    assert.ok(Object.hasOwn(segment, 'demoFileSha256'), `${entry.kind}: the segment part carries demoFileSha256`);
    assert.deepEqual(Object.keys(replayMap), ['kind', 'part', 'fingerprint', 'snapshotSha256']);
    assert.equal(replayMap.kind, 'plugin-metadata');
    assert.equal(replayMap.part, 'replay-map');
    assert.match(replayMap.fingerprint, SHA256);
    assert.match(replayMap.snapshotSha256, SHA256);
    assert.deepEqual(Object.keys(build), ['kind', 'sha256']);
    assert.equal(build.kind, 'plugin-build');
  }
  assert.ok(validate(doc), `rejected: ${describeErrors(validate.errors)}`);
});

test('project: the demo-file part form still validates beside the replay-map form', () => {
  const validate = validators.get('project');
  const doc = readJson(path.join(FIXTURES_DIR, 'valid', 'full.json'));
  assert.ok(doc.artifacts.some((e) => e.inputs.some((i) => i.kind === 'demo-file' && 'demoFileSha256' in i)),
    'full.json holds no demo-file part input');
  assert.ok(validate(doc), `rejected: ${describeErrors(validate.errors)}`);
});

test('project: a replay-map form carrying demoFileSha256 is refused by oneOf at the input', () => {
  const validate = validators.get('project');
  const doc = readJson(path.join(FIXTURES_DIR, 'invalid', 'replay-map-with-demo-sha.json'));
  const input = doc.artifacts[0].inputs[1];
  assert.equal(input.kind, 'plugin-metadata');
  assert.equal(input.part, 'replay-map');
  assert.ok(Object.hasOwn(input, 'demoFileSha256'), 'the fixture input carries no demoFileSha256');
  assert.equal(validate(doc), false, 'accepted by the schema');
  const errors = validate.errors ?? [];
  assert.ok(errors.some((e) => e.keyword === 'oneOf' && e.instancePath === '/artifacts/0/inputs/1'),
    `no oneOf at '/artifacts/0/inputs/1'; got ${describeErrors(errors)}`);
  // The refusal is the input's alone: every other input of the entry matches exactly one branch.
  assert.ok(errors.every((e) => e.instancePath.startsWith('/artifacts/0/inputs/1')),
    `an error outside the replay-map input; got ${describeErrors(errors)}`);
});

test('project: schemaVersion stays const 1 and no sidecar or host member is added (FR-053, FR-057)', () => {
  const schema = readJson(path.join(CONTRACT_DIR, 'project.schema.json'));
  assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
  for (const member of ['sidecar', 'host']) {
    assert.equal(Object.hasOwn(schema.properties, member), false, `top-level properties.${member}`);
    assert.equal(Object.hasOwn(schema.$defs.entry.properties, member), false, `entry properties.${member}`);
  }
  assert.ok(schema.$defs.input.oneOf.some((branch) => branch.$ref === '#/$defs/snapshotPartInput'),
    'input oneOf has no snapshotPartInput branch');
});
