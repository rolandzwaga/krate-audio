// The validation-report contract (Krate Demo Phase 7, T011): specs/krate-demo-phase7/spec.md DS16, FR-041, FR-046,
// SC-011 (contract half); plan specs/krate-demo-phase7/plan.md section 4 ("Validation-report schema fragment", PD9)
// and section 7.1 row "validation-report-contract.test.mjs".
// The valid report passes. Each required member removed in turn fails `required` at its parent; a finding of severity
// "review" (the invalid fixture) fails `enum`; 201 findings fail `maxItems`; each `allowed` shape of PD9 passes and any
// other shape fails `oneOf`.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const SCHEMA_FILE = path.join(CONTRACT_DIR, 'validation-report.schema.json');
const VALID_FILE = path.join(CONTRACT_DIR, 'fixtures', 'valid', 'report.json');
const INVALID_FILE = path.join(CONTRACT_DIR, 'fixtures', 'invalid', 'review-severity-in-findings.json');
const REPORT_ID = 'urn:krate-demo:validation-report:v1';

// Ajv from the orchestrator package, the idiom of contracts/midi-pattern/midi-pattern-contract.test.mjs:21-24.
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function pairs(errors) {
  return (errors ?? []).map((e) => [e.keyword, e.instancePath]);
}

/** The value a JSON pointer names (RFC 6901, no escapes needed here); every step must exist. */
function at(doc, pointer) {
  let node = doc;
  for (const t of pointer === '' ? [] : pointer.slice(1).split('/')) {
    assert.ok(node !== null && typeof node === 'object' && t in node, `pointer ${pointer}: no member ${t}`);
    node = node[t];
  }
  return node;
}

const ajv = new Ajv2020({ strict: true, allErrors: true });
ajv.addSchema(readJson(SCHEMA_FILE));
const validate = ajv.compile({ $ref: REPORT_ID });

/** Validates `doc` and asserts Ajv's `[keyword, instancePath]` pairs equal `expected` exactly (empty: it passes). */
function expectErrors(doc, expected, label) {
  const ok = validate(doc);
  assert.deepEqual(pairs(validate.errors), expected, label);
  assert.equal(ok, expected.length === 0, label);
}

// Each parent object and the members its schema requires (plan section 4; DS16; FR-046 for the outline members).
const REQUIRED = [
  ['', ['schemaVersion', 'valid', 'demoFile', 'snapshot', 'pluginBuild', 'limits', 'runConfiguration', 'outline',
    'findings', 'omittedFindings', 'reviewItems', 'conditionsNotChecked']],
  ['/demoFile', ['sha256', 'bytes']],
  ['/snapshot', ['sha256', 'pluginId', 'pluginVersion']],
  ['/pluginBuild', ['pluginVersion', 'bundleSha256']],
  ['/runConfiguration', ['sampleRate', 'blockSize', 'channels']],
  ['/findings/0', ['ruleId', 'severity', 'path', 'allowed', 'fixHint', 'message']],
  ['/reviewItems/0', ['ruleId', 'severity', 'path', 'narrationId', 'allowed', 'fixHint', 'message']],
  ['/outline/0', ['id', 'title', 'purpose', 'startTimeMs', 'durationMs', 'actions', 'markers', 'shots']],
  ['/outline/0/actions/0', ['path', 'type', 'atMs']],
  ['/outline/0/markers/0', ['marker', 'path', 'atMs', 'holdable']],
];

test('validation-report.schema.json: draft 2020-12, its $id, schemaVersion const 1, closed, no format keyword', () => {
  const text = fs.readFileSync(SCHEMA_FILE, 'utf8');
  const schema = JSON.parse(text);
  assert.equal(schema.$schema, 'https://json-schema.org/draft/2020-12/schema');
  assert.equal(schema.$id, REPORT_ID);
  assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
  assert.equal(schema.additionalProperties, false);
  assert.equal(/"format"\s*:/.test(text), false, 'a format keyword is present');
});

test('the valid report passes', () => {
  expectErrors(readJson(VALID_FILE), [], 'fixtures/valid/report.json');
});

// specs/krate-demo-phase12/spec.md FR-029, SC-020: optional, so fixtures/valid/report.json, written before it, passes.
test('presentationSchema: exactly pluginId, schemaRevision and schemaGeneration', () => {
  const dir = path.join(CONTRACT_DIR, 'fixtures');
  assert.equal('presentationSchema' in readJson(VALID_FILE), false, 'report.json is a report without the member');
  const file = path.join(dir, 'valid', 'presentation-schema.json');
  const identity = readJson(file).presentationSchema;
  assert.deepEqual(Object.keys(identity).sort(), ['pluginId', 'schemaGeneration', 'schemaRevision']);
  expectErrors(readJson(file), [], 'fixtures/valid/presentation-schema.json');
  expectErrors(readJson(path.join(dir, 'invalid', 'presentation-schema-fourth-member.json')),
    [['additionalProperties', '/presentationSchema']], 'presentation-schema-fourth-member.json');
  for (const member of Object.keys(identity)) {
    const doc = readJson(file);
    Reflect.deleteProperty(doc.presentationSchema, member);
    expectErrors(doc, [['required', '/presentationSchema']], `without ${member}`);
  }
  for (const member of ['schemaRevision', 'schemaGeneration']) {
    const doc = readJson(file);
    doc.presentationSchema[member] = 0;
    expectErrors(doc, [['minimum', `/presentationSchema/${member}`]], `${member} 0`);
  }
});

test('REQUIRED equals the schema required lists, and the valid fixture carries every one', () => {
  const schema = readJson(SCHEMA_FILE);
  const where = {
    '': schema, '/demoFile': schema.properties.demoFile, '/snapshot': schema.properties.snapshot,
    '/pluginBuild': schema.properties.pluginBuild, '/runConfiguration': schema.properties.runConfiguration,
    '/findings/0': schema.$defs.finding, '/reviewItems/0': schema.$defs.reviewItem,
    '/outline/0': schema.$defs.outlineSegment, '/outline/0/actions/0': schema.$defs.outlineAction,
    '/outline/0/markers/0': schema.$defs.outlineMarker,
  };
  const doc = readJson(VALID_FILE);
  for (const [parent, members] of REQUIRED) {
    assert.deepEqual([...where[parent].required].sort(), [...members].sort(), `schema required at ${parent}`);
    assert.deepEqual(Object.keys(at(doc, parent)).filter((k) => members.includes(k)).sort(), [...members].sort(),
      `the valid fixture carries every required member of ${parent === '' ? '(top level)' : parent}`);
  }
});

for (const [parent, members] of REQUIRED) {
  for (const member of members) {
    test(`removing ${parent}/${member} fails required at ${parent === '' ? '(top level)' : parent}`, () => {
      const doc = readJson(VALID_FILE);
      Reflect.deleteProperty(at(doc, parent), member);
      expectErrors(doc, [['required', parent]], `${parent}/${member}`);
      assert.equal(validate.errors[0].params.missingProperty, member);
    });
  }
}

test('a finding of severity "review" fails enum (fixtures/invalid)', () => {
  expectErrors(readJson(INVALID_FILE), [['enum', '/findings/4/severity']], 'review-severity-in-findings.json');
});

test('findings: 200 pass, 201 fail maxItems', () => {
  const doc = readJson(VALID_FILE);
  const one = doc.findings[0];
  doc.findings = Array.from({ length: 200 }, () => JSON.parse(JSON.stringify(one)));
  expectErrors(doc, [], '200 findings');
  doc.findings.push(JSON.parse(JSON.stringify(one)));
  expectErrors(doc, [['maxItems', '/findings']], '201 findings');
});

const ALLOWED_SHAPES = [
  ['{min,max}', { min: 0, max: 1 }],
  ['{values}', { values: ['filter.cutoff', 'filter.resonance'] }],
  ['{values,more}', { values: ['filter.cutoff'], more: 40 }],
  ['{steps} named', { steps: [{ name: 'Saw', value: 0 }, { name: 'Sine', value: 1 }] }],
  ['{steps,more} unnamed', { steps: [{ value: 0 }, { value: 0.5 }], more: 293 }],
  ['{description}', { description: 'a narration entry ID' }],
];

for (const [label, allowed] of ALLOWED_SHAPES) {
  test(`allowed ${label} passes in a finding and in a review item`, () => {
    const doc = readJson(VALID_FILE);
    doc.findings[0].allowed = allowed;
    doc.reviewItems[0].allowed = allowed;
    expectErrors(doc, [], label);
  });
}

const OTHER_SHAPES = [
  ['a fifth shape {range}', { range: [0, 1] }],
  ['two shapes at once {min,max,description}', { min: 0, max: 1, description: 'a range' }],
  ['an empty object', {}],
  ['{min} alone', { min: 0 }],
  ['{values} with more 0', { values: ['a'], more: 0 }],
];

for (const [label, allowed] of OTHER_SHAPES) {
  test(`allowed ${label} fails oneOf`, () => {
    const doc = readJson(VALID_FILE);
    doc.findings[0].allowed = allowed;
    assert.equal(validate(doc), false, label);
    assert.ok(pairs(validate.errors).some(([k, p]) => k === 'oneOf' && p === '/findings/0/allowed'),
      `${label}: ${JSON.stringify(pairs(validate.errors))}`);
  });
}

const MUTATIONS = [
  { name: 'schemaVersion 2', edit: (d) => { d.schemaVersion = 2; }, expect: [['const', '/schemaVersion']] },
  { name: 'a member the contract does not name', edit: (d) => { d.generatedAt = 'now'; },
    expect: [['additionalProperties', '']] },
  { name: 'channels "surround"', edit: (d) => { d.runConfiguration.channels = 'surround'; },
    expect: [['enum', '/runConfiguration/channels']] },
  { name: 'an unknown condition', edit: (d) => { d.conditionsNotChecked = ['release_tail', 'midi_tail']; },
    expect: [['enum', '/conditionsNotChecked/1']] },
  { name: 'a repeated condition', edit: (d) => { d.conditionsNotChecked = ['release_tail', 'release_tail']; },
    expect: [['uniqueItems', '/conditionsNotChecked']] },
  { name: 'a limit that is not an integer', edit: (d) => { d.limits.settleMs = 300.5; },
    expect: [['type', '/limits/settleMs']] },
  { name: 'a limit the report does not name', edit: (d) => { d.limits.extraMax = 1; },
    expect: [['additionalProperties', '/limits']] },
  { name: 'a negative action time', edit: (d) => { d.outline[0].actions[0].atMs = -1; },
    expect: [['minimum', '/outline/0/actions/0/atMs']] },
  { name: 'a marker without a boolean holdable', edit: (d) => { d.outline[0].markers[0].holdable = 'no'; },
    expect: [['type', '/outline/0/markers/0/holdable']] },
  { name: 'a shot that is not a string', edit: (d) => { d.outline[0].shots[0] = { description: 'x' }; },
    expect: [['type', '/outline/0/shots/0']] },
  { name: 'a review item of severity "error"', edit: (d) => { d.reviewItems[0].severity = 'error'; },
    expect: [['const', '/reviewItems/0/severity']] },
  { name: 'a sha256 in upper case', edit: (d) => { d.demoFile.sha256 = d.demoFile.sha256.toUpperCase(); },
    expect: [['pattern', '/demoFile/sha256']] },
  { name: 'a path that is not a JSON Pointer', edit: (d) => { d.findings[0].path = 'narration/0'; },
    expect: [['pattern', '/findings/0/path']] },
  { name: 'a negative omittedFindings', edit: (d) => { d.omittedFindings = -1; },
    expect: [['minimum', '/omittedFindings']] },
];

for (const m of MUTATIONS) {
  test(`${m.name} fails`, () => {
    const doc = readJson(VALID_FILE);
    m.edit(doc);
    expectErrors(doc, m.expect, m.name);
  });
}
