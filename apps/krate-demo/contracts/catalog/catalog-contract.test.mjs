// The catalog contract (Krate Demo Phase 8, T010): specs/krate-demo-phase8/spec.md FR-010, FR-012, FR-060's contract
// half and SC-003; plan specs/krate-demo-phase8/plan.md PD5 and section 4 ("Catalog contract fixtures").
// fixtures/valid/example-catalog.json passes, and so does example-catalog-pronunciation.json, the same catalog with the
// optional pronunciation list (specs/krate-demo-phase14/spec.md FR-040), and example-catalog-elements.json, the same
// catalog with the optional elements, highlightStyles and maxHighlights (specs/krate-demo-phase12/spec.md FR-030), and
// example-catalog-covered.json, the elements catalog with an element an expanded panel covers
// (specs/krate-demo-phase18/spec.md FR-015).
// Every fixtures/invalid/*.json fails with
// exactly the [keyword, instancePath] pairs fixtures/invalid/index.json names for it: one file per required member
// removed (15), one per forbidden member (vstId, index, x, y, width, height, path) planted at the top level, in
// parameters[0] and in presets[0] (21), schema-version-2.json, pronunciation-without-sayAs.json, four over the
// elements catalog: planted-x-element.json, element-label-for-name.json (the presentation schema's own member name),
// element-default-unknown-member.json and max-highlights-zero.json, and two over the covered catalog:
// covered-empty.json and covered-duplicate.json, and four over the example catalog's controllers and programs
// (specs/krate-demo-phase25/spec.md FR-044): planted-vstId-controller.json, controller-with-parameterId.json,
// controller-channel-16.json and program-count-one.json. The pronunciation, elements and covered catalogs are from before
// that phase: they have none of its members and stay valid.
// The change report (Krate Demo Phase 22, T021): specs/krate-demo-phase22/spec.md FR-031; plan
// specs/krate-demo-phase22/plan.md section 4.3. Its fixtures are named change-report-* and are checked against
// change-report.schema.json: two valid ones (the plan's example, and one with every entity) and 11 invalid ones.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const CONTRACTS_DIR = path.join(CONTRACT_DIR, '..');
const SCHEMA_FILE = path.join(CONTRACT_DIR, 'catalog.schema.json');
const VALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'valid');
const INVALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'invalid');
const CATALOG_ID = 'urn:krate-demo:catalog:v1';
const REPORT_SCHEMA_FILE = path.join(CONTRACT_DIR, 'change-report.schema.json');
const REPORT_ID = 'urn:krate-demo:change-report:v1';
const REPORT_PREFIX = 'change-report-';

/** The schemas the catalog and the change report reference, added before them (plan PD5, the order of src/metadata/schemas.ts). */
const REFERENCED_SCHEMAS = [
  'presentation/common.schema.json',
  'midi-pattern/midi-pattern.schema.json',
  'plugin-metadata/authoring-view.schema.json',
  'validation-report/validation-report.schema.json',
];

const VALID_FILES = ['example-catalog-covered.json', 'example-catalog-elements.json', 'example-catalog-pronunciation.json',
  'example-catalog.json'];
const VALID_REPORT_FILES = ['change-report-every-entity.json', 'change-report-example.json'];
const INVALID_COUNT = 59;

/** The members a catalog may leave out: every other one is required. */
const OPTIONAL_MEMBERS = ['pronunciation', 'elements', 'highlightStyles', 'maxHighlights', 'midiControllers', 'midiPrograms'];

// Ajv from the orchestrator package, as contracts/demo-file/demo-file-contract.test.mjs does.
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function pairsOf(errors) {
  return (errors ?? []).map((e) => [e.keyword, e.instancePath]);
}

function sortPairs(pairs) {
  return [...pairs].sort((a, b) => (a[0] + '\0' + a[1] < b[0] + '\0' + b[1] ? -1 : a[0] + '\0' + a[1] > b[0] + '\0' + b[1] ? 1 : 0));
}

const compiled = new Map();
/** The validator of one of the two schemas, compiled on first use by `$ref` to its `$id`. */
function validator(schemaFile, id) {
  let validate = compiled.get(id);
  if (validate === undefined) {
    const ajv = new Ajv2020({ strict: true, allErrors: true });
    for (const file of REFERENCED_SCHEMAS) ajv.addSchema(readJson(path.join(CONTRACTS_DIR, file)));
    ajv.addSchema(readJson(schemaFile));
    validate = ajv.compile({ $ref: id });
    compiled.set(id, validate);
  }
  return validate;
}

/** The exact sorted [keyword, instancePath] pairs of validating `doc` as a catalog; [] when it passes. */
function errorPairs(doc) {
  const validate = validator(SCHEMA_FILE, CATALOG_ID);
  return validate(doc) ? [] : sortPairs(pairsOf(validate.errors));
}

/** The same for a change report. */
function reportErrorPairs(doc) {
  const validate = validator(REPORT_SCHEMA_FILE, REPORT_ID);
  return validate(doc) ? [] : sortPairs(pairsOf(validate.errors));
}

test('catalog.schema.json: draft 2020-12, its $id, schemaVersion and formatVersion const 1, closed', () => {
  const schema = readJson(SCHEMA_FILE);
  assert.equal(schema.$schema, 'https://json-schema.org/draft/2020-12/schema');
  assert.equal(schema.$id, CATALOG_ID);
  assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
  assert.deepEqual(schema.properties.formatVersion, { const: 1 });
  assert.equal(schema.additionalProperties, false);
  for (const name of OPTIONAL_MEMBERS) assert.ok(name in schema.properties, `no optional member ${name}`);
  assert.deepEqual(
    [...schema.required].sort(),
    Object.keys(schema.properties).filter((name) => !OPTIONAL_MEMBERS.includes(name)).sort(),
  );
});

test(`the valid fixture set is exactly ${[...VALID_REPORT_FILES, ...VALID_FILES].join(' and ')}`, () => {
  const files = fs.readdirSync(VALID_DIR).filter((f) => f.endsWith('.json')).sort();
  assert.deepEqual(files, [...VALID_REPORT_FILES, ...VALID_FILES]);
});

for (const file of VALID_FILES) {
  test(`valid: ${file}`, () => {
    assert.deepEqual(errorPairs(readJson(path.join(VALID_DIR, file))), []);
  });
}

test('example-catalog-elements.json has a selected tab, an expanded panel and a nested element', () => {
  const { elements, highlightStyles, maxHighlights } = readJson(path.join(VALID_DIR, 'example-catalog-elements.json'));
  assert.ok(elements.some((e) => e.type === 'tab' && e.default?.selected === true));
  assert.ok(elements.some((e) => e.type === 'panel' && e.default?.expanded === true));
  const ids = new Set(elements.map((e) => e.id));
  assert.ok(elements.some((e) => e.parent !== undefined && ids.has(e.parent)));
  assert.ok(highlightStyles.length > 0);
  assert.ok(maxHighlights >= 1);
});

test('example-catalog-covered.json has an element that an expandable panel outside it covers', () => {
  const { elements } = readJson(path.join(VALID_DIR, 'example-catalog-covered.json'));
  const covered = elements.filter((e) => e.coveredWhileExpanded !== undefined);
  assert.deepEqual(covered.map((e) => e.coveredWhileExpanded), [['env.envelope_panel']]);
  assert.ok(elements.some((e) => e.id === 'env.envelope_panel' && e.actions.includes('expand')));
  assert.notEqual(covered[0].parent, 'env.envelope_panel');
});

test('a plugin without a presentation schema: elements [] with neither highlight member is valid', () => {
  const catalog = readJson(path.join(VALID_DIR, 'example-catalog.json'));
  delete catalog.highlightStyles;
  delete catalog.maxHighlights;
  assert.deepEqual(errorPairs({ ...catalog, elements: [] }), []);
});

test('the controllers and programs: absent, empty, and a program with a parameterId are valid', () => {
  const catalog = readJson(path.join(VALID_DIR, 'example-catalog.json'));
  assert.deepEqual(catalog.midiControllers.map((c) => [c.type, c.controller]),
    [['pitchBend', undefined], ['controlChange', 1], ['controlChange', 64], ['channelPressure', undefined]]);
  assert.equal(catalog.midiPrograms.length, 1);
  const { midiControllers, midiPrograms, ...older } = catalog;
  assert.deepEqual(errorPairs(older), []);
  assert.deepEqual(errorPairs({ ...older, midiControllers: [], midiPrograms: [] }), []);
  assert.deepEqual(errorPairs({ ...older, midiControllers, midiPrograms: [{ ...midiPrograms[0], parameterId: 'voice.mode' }] }), []);
  for (const file of VALID_FILES.filter((name) => name !== 'example-catalog.json')) {
    const before = readJson(path.join(VALID_DIR, file));
    assert.ok(!('midiControllers' in before) && !('midiPrograms' in before), file);
  }
});

// The entities and the change words of src/metadata/diff.ts with Phase 22's `value`, by hand.
const CHANGE_ENTITIES = ['plugin', 'parameter', 'value', 'preset', 'page', 'feature', 'hint', 'pattern', 'element',
  'pronunciation', 'covered', 'midi'];
const CHANGE_WORDS = ['version', 'bundle', 'added', 'removed', 'renamed', 'changed', 'schema'];

test('change-report.schema.json: draft 2020-12, its $id, schemaVersion const 1, closed, every member required', () => {
  const schema = readJson(REPORT_SCHEMA_FILE);
  assert.equal(schema.$schema, 'https://json-schema.org/draft/2020-12/schema');
  assert.equal(schema.$id, REPORT_ID);
  assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
  for (const object of [schema, schema.$defs.side]) {
    assert.equal(object.additionalProperties, false);
    assert.deepEqual([...object.required].sort(), Object.keys(object.properties).sort());
  }
});

test('change-report.schema.json: a line is closed, has the members of a ChangeLine, and exactly its entities and words', () => {
  const { line } = readJson(REPORT_SCHEMA_FILE).$defs;
  assert.equal(line.additionalProperties, false);
  assert.deepEqual(line.required, ['entity', 'change']);
  assert.deepEqual(Object.keys(line.properties).sort(), ['change', 'entity', 'from', 'id', 'member', 'name', 'to']);
  assert.deepEqual([...line.properties.entity.enum].sort(), [...CHANGE_ENTITIES].sort());
  assert.deepEqual([...line.properties.change.enum].sort(), [...CHANGE_WORDS].sort());
});

for (const file of VALID_REPORT_FILES) {
  test(`valid: ${file}`, () => {
    assert.deepEqual(reportErrorPairs(readJson(path.join(VALID_DIR, file))), []);
  });
}

test('change-report-every-entity.json has a line of every entity', () => {
  const { changes } = readJson(path.join(VALID_DIR, 'change-report-every-entity.json'));
  assert.deepEqual([...new Set(changes.map((line) => line.entity))].sort(), [...CHANGE_ENTITIES].sort());
});

test('a change report without a change is valid', () => {
  const report = readJson(path.join(VALID_DIR, 'change-report-example.json'));
  assert.deepEqual(reportErrorPairs({ ...report, changes: [] }), []);
});

test('every invalid file is listed', () => {
  const index = readJson(path.join(INVALID_DIR, 'index.json'));
  const files = fs.readdirSync(INVALID_DIR).filter((f) => f.endsWith('.json') && f !== 'index.json').sort();
  assert.deepEqual(Object.keys(index).sort(), files);
  assert.equal(files.length, INVALID_COUNT);
  for (const [file, pairs] of Object.entries(index)) {
    assert.ok(Array.isArray(pairs) && pairs.length > 0, `${file} names no pair`);
    for (const pair of pairs) assert.ok(Array.isArray(pair) && pair.length === 2, `${file}: ${JSON.stringify(pair)}`);
  }
});

const INVALID_INDEX = fs.existsSync(path.join(INVALID_DIR, 'index.json')) ? readJson(path.join(INVALID_DIR, 'index.json')) : {};
for (const [file, pairs] of Object.entries(INVALID_INDEX)) {
  test(`invalid: ${file} fails with exactly ${pairs.map(([k, p]) => `${k} at '${p}'`).join(', ')}`, () => {
    const pairsFor = file.startsWith(REPORT_PREFIX) ? reportErrorPairs : errorPairs;
    assert.deepEqual(pairsFor(readJson(path.join(INVALID_DIR, file))), sortPairs(pairs));
  });
}
