// Presentation API wire test (Krate Demo Phase 2, T016; FR-061 items 1 to 11; plan specs/krate-demo-phase2/plan.md
// §3.6). Setup, once, outside every gate: `npm ci --prefix apps/krate-demo/contracts`. Run, no network:
//   node --test "apps/krate-demo/contracts/presentation/*.test.mjs"
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module); no network module, no fetch.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const PRESENTATION_DIR = import.meta.dirname;
const CONTRACTS_DIR = path.join(import.meta.dirname, '..');
const REPO_ROOT = path.resolve(import.meta.dirname, '..', '..', '..', '..');

// PD14 / SC-013: Ajv only from this exact path, at exactly 8.20.0; checked before any test is declared and before any
// other module is loaded, so a missing install fails at once and fetches nothing.
const AJV_PKG = path.join(CONTRACTS_DIR, 'node_modules', 'ajv', 'package.json');
const AJV_MISSING_MESSAGE =
  'Ajv 8.20.0 is not installed: run `npm ci --prefix apps/krate-demo/contracts` ' +
  '(or `npm ci --offline --prefix apps/krate-demo/contracts` from a warm cache)';
if (!fs.existsSync(AJV_PKG) || JSON.parse(fs.readFileSync(AJV_PKG, 'utf8')).version !== '8.20.0') {
  throw new Error(AJV_MISSING_MESSAGE);
}

const {
  FORBIDDEN_NAMES, ALLOWED_STD_HEADERS, INTERFACE_METHODS, HEADER_FIRST_COMMENT, FR066_COMMAND,
  objectSchemasMissingClosedness, forbiddenPropertyNames, headerIncludeViolations, headerForbiddenMembers,
  headerHeadViolations, methodThreadCommentViolations, boundKeywordsOf, errorsContain, docSections,
  parseMarkdownTables, schemaRefForFixture, setAtPointer, deletePointer,
} = await import('./lib/wire-checks.mjs');
const { BOUND_ROWS } = await import('./lib/bound-table.mjs');

// ---------------------------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------------------------

const URN = 'urn:krate-demo:presentation:v1:';
const DRAFT_2020_12 = 'https://json-schema.org/draft/2020-12/schema';
const HEADER_PATH = path.join(REPO_ROOT, 'plugins', 'shared', 'src', 'presentation', 'presentation_contract.h');
const SOURCE_PLAN_PATH = path.join(REPO_ROOT, 'specs', 'ai_vst_demo_production_system_plan.md');

// FR-055: the 15 wire documents.
const SCHEMA_STEMS = [
  'common', 'element', 'state', 'event',
  'negotiate-presentation-version', 'get-presentation-capabilities', 'get-lifecycle-status',
  'get-presentation-schema', 'get-presentation-state', 'perform-presentation-action', 'set-presentation-state',
  'get-operation-status', 'cancel-operation', 'clear-all-highlights', 'reset-presentation-state',
];
const SHARED_STEMS = ['common', 'element', 'state', 'event'];
const OPERATION_STEMS = SCHEMA_STEMS.filter((s) => !SHARED_STEMS.includes(s));

// PD18: every text file is read with \r\n folded to \n.
function readText(p) {
  return fs.readFileSync(p, 'utf8').replace(/\r\n/g, '\n');
}

function readJson(p) {
  return JSON.parse(fs.readFileSync(p, 'utf8'));
}

function readFixture(relPath) {
  return readJson(path.join(PRESENTATION_DIR, relPath));
}

function clone(value) {
  return structuredClone(value);
}

function schemaFileNames() {
  return fs.readdirSync(PRESENTATION_DIR).filter((f) => f.endsWith('.schema.json')).sort();
}

function readSchemas() {
  return Object.fromEntries(schemaFileNames().map((f) => [f.slice(0, -'.schema.json'.length),
    readJson(path.join(PRESENTATION_DIR, f))]));
}

function assertFifteenSchemaFiles() {
  assert.deepEqual(schemaFileNames(), SCHEMA_STEMS.map((s) => `${s}.schema.json`).sort(),
    'the presentation directory must hold exactly the 15 schema files of FR-055');
}

// One Ajv2020 instance holding every schema file, created on first use inside a schema-dependent test, never at
// module top: a missing or invalid schema then fails those tests, not the document or teeth tests.
let ajvInstance = null;
function loadAjv() {
  if (ajvInstance) return ajvInstance;
  const ajvModule = createRequire(AJV_PKG)('./dist/2020');   // resolved inside the checked package only (PD14)
  const Ajv2020 = ajvModule.default ?? ajvModule;
  const ajv = new Ajv2020({ strict: true, allErrors: true });
  for (const f of schemaFileNames()) ajv.addSchema(readJson(path.join(PRESENTATION_DIR, f)));
  ajvInstance = ajv;
  return ajv;
}

function validatorFor(ajv, ref) {
  const validate = ajv.getSchema(ref);
  assert.equal(typeof validate, 'function', `no compiled schema for ${ref}`);
  return validate;
}

function validateDoc(ajv, ref, doc) {
  const validate = validatorFor(ajv, ref);
  const valid = validate(doc);
  return { valid, errors: validate.errors ?? [] };
}

function summarise(errors) {
  return JSON.stringify(errors.map((e) => ({ keyword: e.keyword, instancePath: e.instancePath, params: e.params })));
}

// Checks one rejected document against its expectations: [keyword, instancePath, params?] each.
function checkRejected(failures, name, result, expectations) {
  if (result.valid) {
    failures.push(`${name}: accepted, expected a rejection`);
    return;
  }
  for (const [keyword, instancePath, params] of expectations) {
    if (!errorsContain(result.errors, keyword, instancePath, params)) {
      failures.push(`${name}: no ${keyword} at '${instancePath}'${params ? ` with ${JSON.stringify(params)}` : ''}; ` +
        `got ${summarise(result.errors)}`);
    }
  }
}

// FR-061 item 3 / item 11 and item 7: valid error object for an added `error`.
const SAMPLE_ERROR = { code: 'action_execution_failed', message: 'The action could not be completed.' };

// Letters-only identifiers (PD15).
function letterName(i) {
  let s = '';
  let n = i;
  do {
    s = String.fromCharCode(97 + (n % 26)) + s;
    n = Math.floor(n / 26) - 1;
  } while (n >= 0);
  return s;
}

// ---------------------------------------------------------------------------------------------------------------
// Item 1: the schema files
// ---------------------------------------------------------------------------------------------------------------

test('schemas: exactly 15 files, each compiles in strict mode', () => {
  assertFifteenSchemaFiles();
  const ajv = loadAjv();
  for (const stem of SCHEMA_STEMS) validatorFor(ajv, `${URN}${stem}`);
  for (const stem of OPERATION_STEMS) {
    validatorFor(ajv, `${URN}${stem}#/$defs/request`);
    validatorFor(ajv, `${URN}${stem}#/$defs/response`);
  }
});

test('schemas: $schema, $id and closed objects', () => {
  assertFifteenSchemaFiles();
  const failures = [];
  for (const [stem, schema] of Object.entries(readSchemas())) {
    if (schema.$schema !== DRAFT_2020_12) failures.push(`${stem}: $schema is ${JSON.stringify(schema.$schema)}`);
    if (schema.$id !== `${URN}${stem}`) failures.push(`${stem}: $id is ${JSON.stringify(schema.$id)}`);
    for (const pointer of objectSchemasMissingClosedness(schema)) {
      failures.push(`${stem}#${pointer}: object with properties lacks additionalProperties: false`);
    }
  }
  assert.deepEqual(failures, []);
});

// ---------------------------------------------------------------------------------------------------------------
// Items 2 and 3: the addendum examples
// ---------------------------------------------------------------------------------------------------------------

// plan §1.1: the heading each addendum example lies under in the source plan.
const ADDENDUM_FIXTURES = [
  { file: 's3.3-element.json', heading: '### 3.3 Element Metadata' },
  { file: 's4.2-state.json', heading: '### 4.2 State Inspection' },
  { file: 's4.3-select-request.json', heading: '### 4.3 Action Execution' },
  { file: 's4.3-highlight-request.json', heading: '### 4.3 Action Execution' },
  { file: 's6-highlight-request.json', heading: '## 6. Semantic Highlighting' },
  { file: 's4.4-change-list.json', heading: '### 4.4 State Setting' },
  { file: 's7-control-element.json', heading: '## 7. Relationship Between Presentation Elements and VST Parameters' },
];

// The parsed ```json blocks between a heading line and the next heading of the same or a higher level.
function jsonBlocksUnder(markdown, heading) {
  const lines = markdown.split('\n');
  const start = lines.indexOf(heading);
  if (start < 0) return null;
  const level = /^#+/.exec(heading)[0].length;
  const blocks = [];
  let inBlock = false;
  let current = [];
  let inOtherFence = false;
  for (let i = start + 1; i < lines.length; i++) {
    const line = lines[i];
    const trimmed = line.trim();
    if (!inBlock && !inOtherFence) {
      const h = /^(#+)\s/.exec(line);
      if (h && h[1].length <= level) break;
      if (trimmed === '```json') {
        inBlock = true;
        current = [];
      } else if (trimmed.startsWith('```')) {
        inOtherFence = true;
      }
    } else if (inOtherFence) {
      if (trimmed === '```') inOtherFence = false;
    } else if (trimmed === '```') {
      inBlock = false;
      try {
        blocks.push(JSON.parse(current.join('\n')));
      } catch {
        // a block that is not JSON cannot be the fixture's source
      }
    } else {
      current.push(line);
    }
  }
  return blocks;
}

test('addendum: fixtures equal the plan\'s JSON blocks', () => {
  const plan = readText(SOURCE_PLAN_PATH);
  const failures = [];
  for (const { file, heading } of ADDENDUM_FIXTURES) {
    const fixture = readFixture(`fixtures/addendum/${file}`);
    const blocks = jsonBlocksUnder(plan, heading);
    if (blocks === null) {
      failures.push(`${file}: heading ${JSON.stringify(heading)} not found in the source plan`);
      continue;
    }
    const matched = blocks.some((b) => {
      try {
        assert.deepStrictEqual(fixture, b);
        return true;
      } catch {
        return false;
      }
    });
    if (!matched) failures.push(`${file}: equals none of the ${blocks.length} json block(s) under ${heading}`);
  }
  assert.deepEqual(failures, []);
});

test('addendum: fixtures validate', () => {
  const ajv = loadAjv();
  const failures = [];
  for (const { file } of ADDENDUM_FIXTURES) {
    const rel = `fixtures/addendum/${file}`;
    const result = validateDoc(ajv, schemaRefForFixture(rel), readFixture(rel));
    if (!result.valid) failures.push(`${file}: ${summarise(result.errors)}`);
  }
  assert.deepEqual(failures, []);
});

// FR-061 item 3: the 21 mutations of spec.md (the FR-061 table), three per example.
const ADDENDUM_MUTATIONS = [
  { file: 's3.3-element.json', name: 'type -> dropdown',
    mutate: (d) => { d.type = 'dropdown'; }, expect: [['enum', '/type']] },
  { file: 's3.3-element.json', name: 'label -> 65 characters',
    mutate: (d) => { d.label = 'a'.repeat(65); }, expect: [['maxLength', '/label']] },
  { file: 's3.3-element.json', name: 'actions -> [open, select]',
    mutate: (d) => { d.actions = ['open', 'select']; },
    expect: [['enum', '/actions/1'], ['if', '', { failingKeyword: 'then' }]] },
  { file: 's4.2-state.json', name: 'selectedTab -> 129 characters',
    mutate: (d) => { d.selectedTab = 'a'.repeat(129); }, expect: [['maxLength', '/selectedTab']] },
  { file: 's4.2-state.json', name: 'add scrollPosition',
    mutate: (d) => { d.scrollPosition = 0; },
    expect: [['additionalProperties', '', { additionalProperty: 'scrollPosition' }]] },
  { file: 's4.2-state.json', name: 'open -> "false"',
    mutate: (d) => { d.elements['oscillator.waveform_popup'].open = 'false'; },
    expect: [['type', '/elements/oscillator.waveform_popup/open']] },
  { file: 's4.3-select-request.json', name: 'action -> click',
    mutate: (d) => { d.action = 'click'; }, expect: [['enum', '/action']] },
  { file: 's4.3-select-request.json', name: 'elementId -> 129 characters',
    mutate: (d) => { d.elementId = 'a'.repeat(129); }, expect: [['maxLength', '/elementId']] },
  { file: 's4.3-select-request.json', name: 'arguments on select',
    mutate: (d) => { d.arguments = { style: 'demo_focus' }; }, expect: [['if', '', { failingKeyword: 'then' }]] },
  { file: 's4.3-highlight-request.json', name: 'action -> glow',
    mutate: (d) => { d.action = 'glow'; }, expect: [['enum', '/action']] },
  { file: 's4.3-highlight-request.json', name: 'arguments.style -> 49 characters',
    mutate: (d) => { d.arguments.style = 'a'.repeat(49); }, expect: [['maxLength', '/arguments/style']] },
  { file: 's4.3-highlight-request.json', name: 'add arguments.colour',
    mutate: (d) => { d.arguments.colour = 'red'; },
    expect: [['additionalProperties', '/arguments', { additionalProperty: 'colour' }]] },
  { file: 's6-highlight-request.json', name: 'durationMs -> 600001',
    mutate: (d) => { d.arguments.durationMs = 600001; }, expect: [['maximum', '/arguments/durationMs']] },
  { file: 's6-highlight-request.json', name: 'elementId -> filter..cutoff_control',
    mutate: (d) => { d.elementId = 'filter..cutoff_control'; }, expect: [['pattern', '/elementId']] },
  { file: 's6-highlight-request.json', name: 'add top-level x',
    mutate: (d) => { d.x = 1; }, expect: [['additionalProperties', '', { additionalProperty: 'x' }]] },
  { file: 's4.4-change-list.json', name: 'changes[0].property -> cutoff',
    mutate: (d) => { d.changes[0].property = 'cutoff'; }, expect: [['enum', '/changes/0/property']] },
  { file: 's4.4-change-list.json', name: 'changes[1].value -> "yes"',
    mutate: (d) => { d.changes[1].value = 'yes'; }, expect: [['type', '/changes/1/value']] },
  { file: 's4.4-change-list.json', name: 'changes[0].elementId -> 129 characters',
    mutate: (d) => { d.changes[0].elementId = 'a'.repeat(129); }, expect: [['maxLength', '/changes/0/elementId']] },
  { file: 's7-control-element.json', name: 'type -> knob',
    mutate: (d) => { d.type = 'knob'; }, expect: [['enum', '/type']] },
  { file: 's7-control-element.json', name: 'relatedParameters -> 17 identifiers',
    mutate: (d) => { d.relatedParameters = Array.from({ length: 17 }, (_, i) => `filter.param_${letterName(i)}`); },
    expect: [['maxItems', '/relatedParameters']] },
  { file: 's7-control-element.json', name: 'actions -> [highlight, select]',
    mutate: (d) => { d.actions = ['highlight', 'select']; },
    expect: [['enum', '/actions/1'], ['if', '', { failingKeyword: 'then' }]] },
];

test('addendum: the 21 mutations are rejected', () => {
  assert.equal(ADDENDUM_MUTATIONS.length, 21);
  const ajv = loadAjv();
  const failures = [];
  for (const { file, name, mutate, expect } of ADDENDUM_MUTATIONS) {
    const rel = `fixtures/addendum/${file}`;
    const doc = clone(readFixture(rel));
    mutate(doc);
    checkRejected(failures, `${file}: ${name}`, validateDoc(ajv, schemaRefForFixture(rel), doc), expect);
  }
  assert.deepEqual(failures, []);
});

// ---------------------------------------------------------------------------------------------------------------
// Item 4: identifiers
// ---------------------------------------------------------------------------------------------------------------

test('identifiers: pattern verdicts', () => {
  const fixture = readFixture('fixtures/identifiers.json');
  assert.equal(fixture.fixtureVersion, 1, 'identifiers.json fixtureVersion');
  assert.ok(Array.isArray(fixture.elementIds) && fixture.elementIds.length > 0, 'elementIds entries');
  assert.ok(Array.isArray(fixture.segmentIds) && fixture.segmentIds.length > 0, 'segmentIds entries');
  const ajv = loadAjv();
  const elementId = validatorFor(ajv, `${URN}common#/$defs/elementId`);
  const segmentId = validatorFor(ajv, `${URN}common#/$defs/segmentId`);
  const failures = [];
  for (const [list, validate, def] of [[fixture.elementIds, elementId, 'elementId'],
    [fixture.segmentIds, segmentId, 'segmentId']]) {
    for (const entry of list) {
      if (validate(entry.id) !== entry.valid) {
        failures.push(`${def} ${JSON.stringify(entry.id)} (${entry.rule}): expected ${entry.valid ? 'valid' : 'invalid'}`);
      }
    }
  }
  assert.deepEqual(failures, []);
});

// ---------------------------------------------------------------------------------------------------------------
// Items 5 and 6: forbidden names, the header
// ---------------------------------------------------------------------------------------------------------------

test('schemas: no forbidden property name', () => {
  assertFifteenSchemaFiles();
  const hits = [];
  for (const [stem, schema] of Object.entries(readSchemas())) {
    for (const { path: p, name } of forbiddenPropertyNames(schema, FORBIDDEN_NAMES)) hits.push(`${stem}#${p} (${name})`);
  }
  assert.deepEqual(hits, []);
});

test('FR-066: the published covering command passes the timing check of tools/run-gate.js', () => {
  // run-gate.js refuses a filter missing any of its timing exclusions (GATE RED usage); read them from its source.
  const runGate = readText(path.join(REPO_ROOT, 'tools', 'run-gate.js'));
  const list = runGate.match(/for \(const t of \[((?:\s*'[^']*',?)+)\s*\]\)/);
  assert.ok(list, 'the timing-exclusion list in tools/run-gate.js');
  const required = [...list[1].matchAll(/'([^']*)'/g)].map((m) => m[1]);
  assert.ok(required.length > 0);
  const filter = FR066_COMMAND.match(/--filter '([^']*)'/);
  assert.ok(filter, 'FR066_COMMAND has a --filter');
  for (const term of filter[1].split(',')) {
    assert.deepEqual(required.filter((t) => !term.includes(t)), [], `filter term ${term}`);
  }
});

test('header: includes, members, head comment and thread comments', () => {
  const text = readText(HEADER_PATH);
  assert.deepEqual(headerIncludeViolations(text, ALLOWED_STD_HEADERS), [], 'include allow-list (FR-022)');
  assert.deepEqual(headerForbiddenMembers(text, FORBIDDEN_NAMES), [], 'forbidden member names (FR-052)');
  assert.deepEqual(headerHeadViolations(text), [], 'head comments (FR-022, FR-066)');
  assert.deepEqual(methodThreadCommentViolations(text, INTERFACE_METHODS), [], '// Thread: comments (FR-024)');
});

// ---------------------------------------------------------------------------------------------------------------
// Item 7: hand-written valid fixtures
// ---------------------------------------------------------------------------------------------------------------

// FR-055 "Required" column: the first required field of each fixture's document, or null for a document with none.
const REQUIRED_FIRST = {
  'negotiate-presentation-version.request.json': 'min',
  'negotiate-presentation-version.response.agreed.json': 'apiVersion',
  'negotiate-presentation-version.response.unsupported.json': 'apiVersion',
  'get-presentation-capabilities.request.json': null,
  'get-presentation-capabilities.response.json': 'apiVersion',
  'get-lifecycle-status.request.json': null,
  'get-lifecycle-status.response.json': 'apiVersion',
  'get-presentation-schema.request.json': null,
  'get-presentation-schema.response.json': 'apiVersion',
  'get-presentation-state.request.json': null,
  'get-presentation-state.response.json': 'apiVersion',
  'perform-presentation-action.response.json': 'apiVersion',
  'set-presentation-state.response.rejected.json': 'apiVersion',
  'get-operation-status.request.json': 'operationId',
  'get-operation-status.response.completed.json': 'apiVersion',
  'get-operation-status.response.failed.json': 'apiVersion',
  'get-operation-status.response.cancelled.json': 'apiVersion',
  'cancel-operation.request.json': 'operationId',
  'cancel-operation.response.json': 'apiVersion',
  'clear-all-highlights.request.json': null,
  'clear-all-highlights.response.json': 'apiVersion',
  'reset-presentation-state.request.json': null,
  'reset-presentation-state.response.json': 'apiVersion',
  'event.presentation_state_changed.json': 'type',
  'event.selected_tab_changed.json': 'type',
  'event.element_visibility_changed.json': 'type',
  'event.action_completed.json': 'type',
  'event.action_failed.json': 'type',
  'event.schema_changed.json': 'type',
};

test('valid fixtures: 29 documents validate and each mutation is rejected', () => {
  assert.equal(Object.keys(REQUIRED_FIRST).length, 29);
  const files = fs.readdirSync(path.join(PRESENTATION_DIR, 'fixtures', 'valid')).filter((f) => f.endsWith('.json'));
  assert.deepEqual(files.sort(), Object.keys(REQUIRED_FIRST).sort(), 'fixtures/valid/ holds exactly the 29 documents');
  const ajv = loadAjv();
  const failures = [];
  for (const file of files) {
    const rel = `fixtures/valid/${file}`;
    const ref = schemaRefForFixture(rel);
    const doc = readFixture(rel);
    const result = validateDoc(ajv, ref, doc);
    if (!result.valid) failures.push(`${file}: ${summarise(result.errors)}`);
    const mutated = clone(doc);
    const first = REQUIRED_FIRST[file];
    if (first === null) {
      mutated.unexpected = 0;
      checkRejected(failures, `${file}: add unexpected`, validateDoc(ajv, ref, mutated),
        [['additionalProperties', '', { additionalProperty: 'unexpected' }]]);
    } else {
      if (!Object.hasOwn(mutated, first)) {
        failures.push(`${file}: has no required field ${first}`);
        continue;
      }
      deletePointer(mutated, `/${first}`);
      checkRejected(failures, `${file}: delete ${first}`, validateDoc(ajv, ref, mutated),
        [['required', '', { missingProperty: first }]]);
    }
  }
  assert.deepEqual(failures, []);
});

// ---------------------------------------------------------------------------------------------------------------
// Item 8: every bound at its limit
// ---------------------------------------------------------------------------------------------------------------

function boundKey(file, schemaPath, keyword) {
  return `${file}#${schemaPath} ${keyword}`;
}

test('bounds: every bound keyword has a row; each holds at its limit and fails one past it', () => {
  assertFifteenSchemaFiles();
  const found = [];
  for (const [stem, schema] of Object.entries(readSchemas())) {
    for (const { schemaPath, keyword } of boundKeywordsOf(schema)) found.push(boundKey(stem, schemaPath, keyword));
  }
  assert.ok(found.length > 0, 'the schemas carry no bound keyword at all');
  const listed = BOUND_ROWS.map((r) => boundKey(r.file, r.schemaPath, r.keyword));
  const foundSet = new Set(found);
  const listedSet = new Set(listed);
  assert.equal(listedSet.size, listed.length, 'BOUND_ROWS lists a bound twice');
  assert.deepEqual(found.filter((k) => !listedSet.has(k)), [], 'bound keywords with no BOUND_ROWS row');
  assert.deepEqual(listed.filter((k) => !foundSet.has(k)), [], 'stale BOUND_ROWS rows');

  const ajv = loadAjv();
  const failures = [];
  for (const row of BOUND_ROWS) {
    const name = `${boundKey(row.file, row.schemaPath, row.keyword)} via ${row.fixture} ${row.pointer}`;
    const ref = schemaRefForFixture(row.fixture);
    const base = readFixture(row.fixture);
    const atLimit = setAtPointer(clone(base), row.pointer, clone(row.atLimit));
    const at = validateDoc(ajv, ref, atLimit);
    if (!at.valid) failures.push(`${name}: at its limit rejected: ${summarise(at.errors)}`);
    const pastLimit = setAtPointer(clone(base), row.pointer, clone(row.pastLimit));
    checkRejected(failures, `${name}: one past its limit`, validateDoc(ajv, ref, pastLimit),
      [[row.keyword, row.pointer]]);
  }
  assert.deepEqual(failures, []);
});

// ---------------------------------------------------------------------------------------------------------------
// Item 9: the checks have teeth (pure functions on planted inputs)
// ---------------------------------------------------------------------------------------------------------------

// A minimal header that passes every head and thread check; each teeth case plants one violation in it.
function plantedHeader({ firstComment = HEADER_FIRST_COMMENT, secondComment, dropThreadFor } = {}) {
  const second = secondComment ?? [
    '// Test reach: run',
    `//   ${FR066_COMMAND}   # gate-all-ok: wire schemas under apps/ are outside affected-tests SCAN_ROOTS`,
  ];
  const lines = ['#pragma once'];
  if (firstComment !== null) lines.push(firstComment);
  lines.push('', ...second, '', '#include <string>', '', 'class IPlanted {', 'public:');
  for (const method of INTERFACE_METHODS) {
    if (method !== dropThreadFor) lines.push('    // Thread: any non-audio thread.');
    lines.push(`    virtual void ${method}() noexcept = 0;`);
  }
  lines.push('};', '');
  return lines.join('\n');
}

test('teeth: planted inputs are reported', () => {
  // The clean planted header passes, so each planted violation below is what the check reports.
  const clean = plantedHeader();
  assert.deepEqual(headerHeadViolations(clean), []);
  assert.deepEqual(methodThreadCommentViolations(clean, INTERFACE_METHODS), []);
  assert.deepEqual(headerIncludeViolations(clean, ALLOWED_STD_HEADERS), []);

  // Item 5: a schema fragment with a property named x.
  const fragment = { type: 'object', additionalProperties: false, properties: { x: { type: 'number' } } };
  assert.deepEqual(forbiddenPropertyNames(fragment, FORBIDDEN_NAMES), [{ path: '/properties/x', name: 'x' }]);

  // Item 6: a non-standard include, a member named rect, and a call that is not a member.
  assert.deepEqual(headerIncludeViolations(`${clean}#include "pluginterfaces/base/funknown.h"\n`, ALLOWED_STD_HEADERS),
    ['#include "pluginterfaces/base/funknown.h"']);
  assert.deepEqual(headerForbiddenMembers('struct Planted {\n    int rect = 0;\n};\n', FORBIDDEN_NAMES), ['rect']);
  assert.deepEqual(headerForbiddenMembers(
    'struct Planted {\n    std::string id;\n    std::size_t length() const noexcept {\n        return id.size();\n' +
    '    }\n};\n', FORBIDDEN_NAMES), []);

  // FR-022: the version comment removed, and changed to (API 1.1).
  assert.ok(headerHeadViolations(plantedHeader({ firstComment: null })).length > 0, 'version comment removed');
  assert.ok(headerHeadViolations(plantedHeader({
    firstComment: HEADER_FIRST_COMMENT.replace('(API 1.0)', '(API 1.1)'),
  })).length > 0, 'version comment changed to (API 1.1)');

  // FR-066: a second comment without the command, and one without gate-all-ok:.
  assert.ok(headerHeadViolations(plantedHeader({ secondComment: ['// Test reach: run the gate.'] }))
    .some((v) => v.includes('FR-066')), 'second comment without the FR-066 command');
  assert.ok(headerHeadViolations(plantedHeader({ secondComment: [`//   ${FR066_COMMAND}   # reason: planted`] }))
    .some((v) => v.includes('gate-all-ok')), 'second comment without gate-all-ok:');

  // FR-024: one // Thread: line removed names that method.
  assert.deepEqual(methodThreadCommentViolations(plantedHeader({ dropThreadFor: 'getLifecycleStatus' }),
    INTERFACE_METHODS), ['getLifecycleStatus']);

  // PD18: the same three-section document with \n and with \r\n line ends.
  const lf = '# Title\n\nintro\n\n## One\nfirst body\n\n## Two\nsecond body\nmore\n\n## Three\nthird body\n';
  const crlf = lf.replace(/\n/g, '\r\n');
  const fromLf = docSections(lf);
  assert.deepEqual(fromLf.map((s) => s.heading), ['One', 'Two', 'Three']);
  assert.deepEqual(docSections(crlf), fromLf);
});

// ---------------------------------------------------------------------------------------------------------------
// Item 10: the specification document (SC-001, SC-002, SC-018, SC-021)
// ---------------------------------------------------------------------------------------------------------------

// The document's data module is loaded inside the document tests, so its absence fails only those.
let docRequirements = null;
async function loadDocRequirements() {
  docRequirements ??= await import('./lib/doc-requirements.mjs');
  return docRequirements;
}

async function loadDocument() {
  const req = await loadDocRequirements();
  const text = readText(path.join(REPO_ROOT, req.DOC_RELATIVE_PATH));
  return { req, text, sections: docSections(text) };
}

// Markdown formatting is not content: backticks are stripped and whitespace runs collapsed before a string match.
function plain(s) {
  return s.replace(/`/g, '').replace(/\s+/g, ' ').trim();
}

function sectionBody(sections, heading) {
  const section = sections.find((s) => s.heading === heading);
  assert.ok(section, `the document has no section "## ${heading}"`);
  return section.body;
}

function tableWithHeader(body, header, where) {
  const table = parseMarkdownTables(body).find((t) => t.header.map(plain).join('|') === header.join('|'));
  assert.ok(table, `section "${where}" has no table with header | ${header.join(' | ')} |`);
  return table;
}

function rowSetKey(cells) {
  return JSON.stringify(cells);
}

test('document: title, status line and sections in order', async () => {
  const { req, text, sections } = await loadDocument();
  const lines = text.split('\n');
  assert.equal(lines[0], req.DOC_TITLE, 'the first line is the title');
  const status = lines.slice(1).find((l) => l.trim() !== '');
  assert.equal(status, req.DOC_STATUS_LINE, 'the first non-blank line after the title is the status line');
  assert.deepEqual(sections.map((s) => s.heading), req.DOC_SECTIONS.map((s) => s.heading));
});

test('document: section phrases', async () => {
  const { req, sections } = await loadDocument();
  const failures = [];
  for (const { heading, phrases } of req.DOC_SECTIONS) {
    const section = sections.find((s) => s.heading === heading);
    if (!section) {
      failures.push(`no section "## ${heading}"`);
      continue;
    }
    const body = plain(section.body);
    for (const phrase of phrases) {
      if (!body.includes(plain(phrase))) failures.push(`## ${heading}: missing ${JSON.stringify(phrase)}`);
    }
  }
  // Section 16 also names every FR-052 forbidden name, backticked.
  const securityHeading = req.DOC_SECTIONS[15].heading;
  const security = sections.find((s) => s.heading === securityHeading);
  if (security) {
    for (const name of FORBIDDEN_NAMES) {
      if (!security.body.includes(`\`${name}\``)) failures.push(`## ${securityHeading}: missing \`${name}\``);
    }
  }
  assert.deepEqual(failures, []);
});

test('document: operations table', async () => {
  const { req, sections } = await loadDocument();
  const table = tableWithHeader(sectionBody(sections, 'Operations'), req.OPERATIONS_TABLE.header, 'Operations');
  const actual = table.rows.map((r) => rowSetKey(r.map(plain))).sort();
  const expected = req.OPERATIONS_TABLE.rows.map((r) => rowSetKey(r.map(plain))).sort();
  assert.deepEqual(actual, expected);
});

test('document: errors and check-step tables', async () => {
  const { req, sections } = await loadDocument();
  const body = sectionBody(sections, 'Errors');
  const codes = tableWithHeader(body, req.ERROR_CODE_TABLE.header, 'Errors');
  assert.deepEqual(codes.rows.map((r) => rowSetKey(r.map(plain))).sort(),
    req.ERROR_CODE_TABLE.rows.map((r) => rowSetKey(r.map(plain))).sort(), 'error-code table');
  const steps = tableWithHeader(body, req.CHECK_STEP_TABLE.header, 'Errors');
  assert.deepEqual(steps.rows.map((r) => [plain(r[0] ?? ''), plain(r[2] ?? '')]),
    req.CHECK_STEP_TABLE.rows.map(([step, code]) => [plain(step), plain(code)]), 'check-step table, in order');
});

test('document: initial-state table', async () => {
  const { req, sections } = await loadDocument();
  const where = 'Lifecycle, capture and restoration';
  const table = tableWithHeader(sectionBody(sections, where), req.INITIAL_STATE_TABLE.header, where);
  const operationNames = new Set(req.OPERATIONS_TABLE.rows.map((r) => r[0]));
  assert.equal(table.rows.length, req.INITIAL_STATE_TABLE.rows.length, 'initial-state row count');
  const failures = [];
  req.INITIAL_STATE_TABLE.rows.forEach(([stepWords, operations], i) => {
    const [stepCell = '', operationCell = ''] = table.rows[i];
    if (!plain(stepCell).startsWith(plain(stepWords))) {
      failures.push(`row ${i + 1}: step ${JSON.stringify(stepCell)} does not start with ${JSON.stringify(stepWords)}`);
    }
    const named = [...operationCell.matchAll(/`([^`]+)`/g)].map((m) => m[1]).filter((n) => operationNames.has(n));
    if (JSON.stringify([...new Set(named)].sort()) !== JSON.stringify([...operations].sort())) {
      failures.push(`row ${i + 1}: operations ${JSON.stringify(named)}, expected ${JSON.stringify(operations)}`);
    }
  });
  assert.deepEqual(failures, []);
});

test('document: wire-form table matches the directory', async () => {
  const { req, sections } = await loadDocument();
  const table = tableWithHeader(sectionBody(sections, 'Wire form'), req.WIRE_FORM_TABLE.header, 'Wire form');
  // The file column names a schema file; a `#/$defs/...` fragment after it still names that file.
  const named = table.rows.map((r) => `${plain(r[0]).split('#')[0]}.schema.json`).sort();
  assert.deepEqual(named, schemaFileNames());
});

test('document: proved-by table', async () => {
  const { req, sections } = await loadDocument();
  const table = tableWithHeader(sectionBody(sections, 'Proved by'), req.PROVED_BY_TABLE.header, 'Proved by');
  const failures = [];
  const frOf = (row) => (/^FR-\d{3}/.exec(plain(row[0] ?? '')) ?? [''])[0];
  const actualFrs = table.rows.map(frOf).sort();
  const expectedFrs = req.PROVED_BY_TABLE.rows.map((r) => r.fr).sort();
  if (JSON.stringify(actualFrs) !== JSON.stringify(expectedFrs)) {
    failures.push(`FR rows ${JSON.stringify(actualFrs)}, expected ${JSON.stringify(expectedFrs)}`);
  }
  for (const { fr, phases } of req.PROVED_BY_TABLE.rows) {
    const row = table.rows.find((r) => frOf(r) === fr);
    if (!row) continue;
    const last = plain(row[row.length - 1]);
    const hasPhase = (n) => new RegExp(`\\bPhase\\s+${n}\\b`).test(last);
    if (phases.length === 0 ? ![3, 11, 17].some(hasPhase) : !phases.every(hasPhase)) {
      failures.push(`${fr}: "Proved by" names ${phases.length ? `Phase ${phases.join(', ')}` : 'none of Phase 3, 11, 17'}` +
        `: ${JSON.stringify(last)}`);
    }
    if (!/roadmap line/i.test(last)) failures.push(`${fr}: "Proved by" cites no roadmap line: ${JSON.stringify(last)}`);
  }
  assert.deepEqual(failures, []);
});

// Phase 3 FR-104 / SC-021 (plan specs/krate-demo-phase3/plan.md §3.10): the transport dispatches by operation name,
// so the v0 sentence is scoped to the C++ provider. A phrase list cannot say "absent", hence its own case.
test('document: the dispatch sentence is scoped to the C++ provider', async () => {
  const { req, text } = await loadDocument();
  const whole = plain(text);
  const count = (sentence) => whole.split(plain(sentence)).length - 1;
  assert.equal(count(req.UNSCOPED_DISPATCH_SENTENCE), 0, `${JSON.stringify(req.UNSCOPED_DISPATCH_SENTENCE)} occurs`);
  assert.equal(count(req.SCOPED_DISPATCH_SENTENCE), 1, `${JSON.stringify(req.SCOPED_DISPATCH_SENTENCE)} count`);
});

test('document: R11 section', async () => {
  const { req, sections } = await loadDocument();
  const heading = req.DOC_SECTIONS[18].heading;
  const body = plain(sectionBody(sections, heading));
  assert.deepEqual(req.R11_REQUIREMENTS.filter((p) => !body.includes(plain(p))), [],
    `phrases missing from "## ${heading}"`);
});

// ---------------------------------------------------------------------------------------------------------------
// Item 11: tooltip parent, element state, events and error rules (31 mutations, plan §3.6)
// ---------------------------------------------------------------------------------------------------------------

const V = 'fixtures/valid/';

test('conditionals: tooltip parent, element state, events and error rules', () => {
  const ajv = loadAjv();
  const failures = [];
  let count = 0;
  const reject = (rel, name, mutate, expect) => {
    count++;
    const doc = clone(readFixture(rel));
    mutate(doc);
    checkRejected(failures, `${rel}: ${name}`, validateDoc(ajv, schemaRefForFixture(rel), doc), expect);
  };

  // FR-005: a tooltip without parent (in the schema response).
  const schemaResponse = readFixture(`${V}get-presentation-schema.response.json`);
  const tooltip = (schemaResponse.elements ?? []).findIndex((e) => e.type === 'tooltip');
  assert.ok(tooltip >= 0, 'the schema-response fixture holds a tooltip element');
  reject(`${V}get-presentation-schema.response.json`, 'tooltip without parent',
    (d) => { delete d.elements[tooltip].parent; },
    [['required', `/elements/${tooltip}`, { missingProperty: 'parent' }]]);

  // FR-007 / Q4: an element carrying state.
  reject('fixtures/addendum/s3.3-element.json', 'element with state', (d) => { d.state = { open: true }; },
    [['additionalProperties', '', { additionalProperty: 'state' }]]);

  // FR-021: every per-type required event field deleted in turn (13).
  const eventFields = {
    presentation_state_changed: ['elementId', 'state'],
    selected_tab_changed: ['elementId', 'state'],
    element_visibility_changed: ['elementId', 'state'],
    action_completed: ['operationId', 'status'],
    action_failed: ['operationId', 'status', 'error'],
    schema_changed: ['schemaRevision', 'schemaGeneration'],
  };
  for (const [type, fields] of Object.entries(eventFields)) {
    for (const field of fields) {
      reject(`${V}event.${type}.json`, `delete ${field}`, (d) => { deletePointer(d, `/${field}`); },
        [['required', '', { missingProperty: field }]]);
    }
  }

  // PD9: event status narrowing (2).
  reject(`${V}event.action_completed.json`, 'status -> failed', (d) => { d.status = 'failed'; },
    [['const', '/status'], ['if', '', { failingKeyword: 'then' }]]);
  reject(`${V}event.action_failed.json`, 'status -> completed', (d) => { d.status = 'completed'; },
    [['enum', '/status'], ['if', '', { failingKeyword: 'then' }]]);

  // FR-015: a selected change takes only true (1).
  reject('fixtures/addendum/s4.4-change-list.json', 'selected change with value false',
    (d) => { d.changes[0].value = false; },
    [['const', '/changes/0/value'], ['if', '/changes/0', { failingKeyword: 'then' }]]);

  // FR-015: a change result carries error exactly when failed (2).
  const rejected = `${V}set-presentation-state.response.rejected.json`;
  const failedResult = (readFixture(rejected).results ?? []).findIndex((r) => r.outcome === 'failed');
  assert.ok(failedResult >= 0, 'the DS4-rejected response holds a failed result');
  reject(rejected, 'failed result without error', (d) => { delete d.results[failedResult].error; },
    [['required', `/results/${failedResult}`, { missingProperty: 'error' }]]);
  reject(`${V}get-operation-status.response.completed.json`, 'applied result with error',
    (d) => { d.results[0].error = clone(SAMPLE_ERROR); }, [['false schema', '/results/0/error']]);

  // PD9 / FR-055: a response or operation record carries error exactly when failed (or cancelled) (11).
  for (const file of ['perform-presentation-action.response.json', 'clear-all-highlights.response.json',
    'reset-presentation-state.response.json']) {
    reject(`${V}${file}`, 'accepted with error', (d) => { d.error = clone(SAMPLE_ERROR); },
      [['false schema', '/error'], ['if', '', { failingKeyword: 'else' }]]);
    reject(`${V}${file}`, 'failed without error', (d) => { d.status = 'failed'; delete d.error; },
      [['required', '', { missingProperty: 'error' }], ['if', '', { failingKeyword: 'then' }]]);
  }
  reject(rejected, 'failed without error', (d) => { delete d.error; },
    [['required', '', { missingProperty: 'error' }]]);
  reject(rejected, 'accepted with error', (d) => { d.status = 'accepted'; }, [['false schema', '/error']]);
  reject(`${V}get-operation-status.response.failed.json`, 'failed without error', (d) => { delete d.error; },
    [['required', '', { missingProperty: 'error' }]]);
  reject(`${V}get-operation-status.response.cancelled.json`, 'cancelled without error', (d) => { delete d.error; },
    [['required', '', { missingProperty: 'error' }]]);
  reject(`${V}get-operation-status.response.completed.json`, 'completed with error',
    (d) => { d.error = clone(SAMPLE_ERROR); }, [['false schema', '/error']]);

  assert.equal(count, 31, 'item 11 runs 31 mutations');
  assert.deepEqual(failures, []);
});
