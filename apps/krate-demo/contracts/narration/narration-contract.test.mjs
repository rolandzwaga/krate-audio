// The narration contracts (Krate Demo Phase 14, T010): specs/krate-demo-phase14/spec.md FR-044 and SC-016's schema half;
// plan specs/krate-demo-phase14/plan.md sections 4.1 and 4.2.
// Two schemas: narration-script (fixtures named script-*) and voice-asset (fixtures named voice-*). Every
// fixtures/valid/*.json passes its schema. Every fixtures/invalid/*.json fails with exactly the [keyword, instancePath]
// pairs fixtures/invalid/index.json names for it.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const CONTRACTS_DIR = path.join(CONTRACT_DIR, '..');
const VALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'valid');
const INVALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'invalid');

/** By the fixture names' prefix. */
const SCHEMAS = {
  script: { file: 'narration-script.schema.json', id: 'urn:krate-demo:narration-script:v1' },
  voice: { file: 'voice-asset.schema.json', id: 'urn:krate-demo:voice-asset:v1' },
};

const VALID_FILES = ['script-full.json', 'script-minimal.json', 'voice-mono.json', 'voice-stereo.json'];
const INVALID_COUNT = 38;

// Ajv from the orchestrator package, as contracts/catalog/catalog-contract.test.mjs does.
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function readSchema(name) {
  return readJson(path.join(CONTRACT_DIR, SCHEMAS[name].file));
}

function fixtureFiles(dir) {
  return fs.readdirSync(dir).filter((f) => f.endsWith('.json') && f !== 'index.json').sort();
}

function sortPairs(pairs) {
  return pairs.map((pair) => JSON.stringify(pair)).sort();
}

const compiled = new Map();
/** A schema's validator, compiled on first use. The common schema holds the grammar of the script's pluginId. */
function validator(name) {
  if (!compiled.has(name)) {
    const ajv = new Ajv2020({ strict: true, allErrors: true });
    ajv.addSchema(readJson(path.join(CONTRACTS_DIR, 'presentation', 'common.schema.json')));
    compiled.set(name, ajv.compile(readSchema(name)));
  }
  return compiled.get(name);
}

/** The exact sorted [keyword, instancePath] pairs of a fixture under the schema its name says; [] when it passes. */
function errorPairs(dir, file) {
  const validate = validator(file.split('-')[0]);
  const doc = readJson(path.join(dir, file));
  return validate(doc) ? [] : sortPairs(validate.errors.map((e) => [e.keyword, e.instancePath]));
}

/** Every subschema of `type: object`, with its place in the schema. */
function objectSchemas(node, at = '#') {
  if (node === null || typeof node !== 'object') return [];
  const here = node.type === 'object' ? [[at, node]] : [];
  return here.concat(Object.entries(node).flatMap(([key, child]) => objectSchemas(child, `${at}/${key}`)));
}

for (const [name, { file, id }] of Object.entries(SCHEMAS)) {
  test(`${file}: draft 2020-12, its $id, schemaVersion const 1`, () => {
    const schema = readSchema(name);
    assert.equal(schema.$schema, 'https://json-schema.org/draft/2020-12/schema');
    assert.equal(schema.$id, id);
    assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
  });

  test(`${file}: compiles under Ajv strict`, () => {
    assert.equal(typeof validator(name), 'function');
  });

  test(`${file}: closed at every level, every member required`, () => {
    const objects = objectSchemas(readSchema(name));
    assert.equal(objects[0]?.[0], '#');
    for (const [at, schema] of objects) {
      // The one map: its member names are the demo file's own terms, so only its values can be constrained.
      if (at.endsWith('/pronunciationHints')) {
        assert.deepEqual(schema.additionalProperties, { type: 'string', minLength: 1 }, at);
        continue;
      }
      assert.equal(schema.additionalProperties, false, at);
      assert.deepEqual([...schema.required].sort(), Object.keys(schema.properties).sort(), at);
    }
  });

  test(`${file}: its demoId is the demo file's`, () => {
    const demoFile = readJson(path.join(CONTRACTS_DIR, 'demo-file', 'demo-file.schema.json'));
    assert.deepEqual(readSchema(name).$defs.demoId, demoFile.$defs.demoId);
  });
}

test('acceptedExtensions lists .wav, .flac, .mp3 and .m4a', () => {
  assert.deepEqual(readSchema('script').properties.acceptedExtensions.const, ['.wav', '.flac', '.mp3', '.m4a']);
});

test('the valid fixture set is exactly the named files', () => {
  assert.deepEqual(fixtureFiles(VALID_DIR), VALID_FILES);
});

for (const file of VALID_FILES) {
  test(`valid: ${file}`, () => {
    assert.deepEqual(errorPairs(VALID_DIR, file), []);
  });
}

test('every invalid file is listed', () => {
  const index = readJson(path.join(INVALID_DIR, 'index.json'));
  const files = fixtureFiles(INVALID_DIR);
  assert.deepEqual(Object.keys(index).sort(), files);
  assert.equal(files.length, INVALID_COUNT);
  for (const [file, pairs] of Object.entries(index)) {
    assert.ok(Array.isArray(pairs) && pairs.length > 0, `${file} names no pair`);
    for (const pair of pairs) assert.ok(Array.isArray(pair) && pair.length === 2, `${file}: ${JSON.stringify(pair)}`);
  }
});

const INDEX_FILE = path.join(INVALID_DIR, 'index.json');
const INVALID_INDEX = fs.existsSync(INDEX_FILE) ? readJson(INDEX_FILE) : {};
for (const [file, pairs] of Object.entries(INVALID_INDEX)) {
  test(`invalid: ${file} fails with exactly ${pairs.map(([k, p]) => `${k} at '${p}'`).join(', ')}`, () => {
    assert.deepEqual(errorPairs(INVALID_DIR, file), sortPairs(pairs));
  });
}
