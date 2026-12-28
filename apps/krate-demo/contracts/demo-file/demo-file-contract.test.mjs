// The demo-file contract (Krate Demo Phase 7, T010): specs/krate-demo-phase7/spec.md DS1, DS2, DS12, DS15, FR-001 to
// FR-008, the schema halves of SC-026 (Q6) and SC-027 (Q7), and Q8; plan specs/krate-demo-phase7/plan.md section 4
// ("Contract fixtures") and section 7.1 row 1.
// Every fixtures/valid/*.json passes (one per action variant, plus with-entry.json, without-entry.json and
// entry-page-and-panels.json, the two entry members of specs/krate-demo-phase12/spec.md FR-022). Every
// fixtures/invalid/*.json fails with exactly the [keyword, instancePath] pairs fixtures/invalid/index.json names for it
// (one file per required member, per closed object and per count or length bound).
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const SCHEMA_FILE = path.join(CONTRACT_DIR, 'demo-file.schema.json');
const PRESENTATION_DIR = path.join(CONTRACT_DIR, '..', 'presentation');
const VALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'valid');
const INVALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'invalid');
const DEMO_FILE_ID = 'urn:krate-demo:demo-file:v1';

// One valid file per action variant of DS2 and DS13 and of specs/krate-demo-phase25/spec.md FR-016, plus the two entry files of SC-026 and Phase 12's.
const VALID_FILES = [
  'set-parameter-instant.json', 'set-parameter-ramp.json', 'sweep-parameter.json', 'wait.json',
  'midi-play-note.json', 'midi-play-chord.json', 'midi-play-events.json', 'midi-play-pattern.json',
  'midi-pitch-bend.json', 'midi-mod-wheel.json', 'midi-sustain-pedal.json', 'midi-aftertouch.json',
  'midi-control-change.json', 'midi-program-change.json',
  'load-preset.json', 'select-page.json', 'presentation-element.json', 'presentation-elementless.json',
  'capture-marker.json', 'with-entry.json', 'without-entry.json', 'entry-page-and-panels.json',
];

// Ajv from the orchestrator package, as contracts/midi-pattern/midi-pattern-contract.test.mjs does.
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

let compiled = null;
/** The demo-file validator, compiled on first use (the three presentation schemas added first, plan section 4). */
function validator() {
  if (compiled !== null) return compiled;
  const ajv = new Ajv2020({ strict: true, allErrors: true, discriminator: true });
  for (const name of ['common', 'element', 'get-presentation-schema']) {
    ajv.addSchema(readJson(path.join(PRESENTATION_DIR, `${name}.schema.json`)));
  }
  ajv.addSchema(readJson(SCHEMA_FILE));
  compiled = ajv.getSchema(DEMO_FILE_ID);
  assert.ok(compiled, `${DEMO_FILE_ID} did not compile`);
  return compiled;
}

/** The exact sorted [keyword, instancePath] pairs of validating `doc`; [] when it passes. */
function errorPairs(doc) {
  const validate = validator();
  return validate(doc) ? [] : sortPairs(pairsOf(validate.errors));
}

/** Resolves a local `#/$defs/<name>` reference of the demo-file schema; any other node is returned as is. */
function resolveLocal(schema, node) {
  if (node && typeof node.$ref === 'string' && node.$ref.startsWith('#/$defs/')) {
    return resolveLocal(schema, schema.$defs[node.$ref.slice('#/$defs/'.length)]);
  }
  return node;
}

/** Every schema object below `node` (the node included), depth first. */
function schemaNodes(node, out = []) {
  if (node === null || typeof node !== 'object') return out;
  if (!Array.isArray(node)) out.push(node);
  for (const value of Object.values(node)) schemaNodes(value, out);
  return out;
}

/** A copy of the with-entry fixture, the file every in-test mutation starts from. */
function baseDoc() {
  return readJson(path.join(VALID_DIR, 'with-entry.json'));
}

test('demo-file.schema.json: draft 2020-12, its $id, schemaVersion const 1, closed, no format keyword', () => {
  const text = fs.readFileSync(SCHEMA_FILE, 'utf8');
  const schema = JSON.parse(text);
  assert.equal(schema.$schema, 'https://json-schema.org/draft/2020-12/schema');
  assert.equal(schema.$id, DEMO_FILE_ID);
  assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
  assert.equal(schema.additionalProperties, false);
  assert.equal(/"format"\s*:/.test(text), false, 'a format keyword is present');
});

test('FR-007 every record object is closed (the two dispatch objects close in their branches, the one map by its values)', () => {
  const schema = readJson(SCHEMA_FILE);
  const open = [];
  for (const node of schemaNodes(schema)) {
    if (node.type !== 'object' || node.properties === undefined) continue;
    if (node.discriminator !== undefined) continue; // `midi`, `presentation`: every nested branch is closed
    if (node.additionalProperties !== false) open.push(Object.keys(node.properties).join(','));
  }
  assert.deepEqual(open, []);
  const hints = resolveLocal(schema, schema.$defs.narration).properties.pronunciationHints;
  assert.equal(typeof hints.additionalProperties, 'object', 'pronunciationHints is the one map');
  for (const name of ['midi', 'presentation']) {
    for (const branch of schema.$defs[name].oneOf) {
      assert.equal(resolveLocal(schema, branch).additionalProperties, false, `a ${name} branch is open`);
    }
  }
});

test('DS1 the two discriminators: the tag required inside every branch, no mapping', () => {
  const schema = readJson(SCHEMA_FILE);
  const action = schema.$defs.action;
  assert.deepEqual(action.discriminator, { propertyName: 'type' });
  assert.equal(action.oneOf.length, 8);
  for (const ref of action.oneOf) assert.ok(resolveLocal(schema, ref).required.includes('type'), ref.$ref);
  for (const name of ['midi', 'presentation']) {
    assert.deepEqual(schema.$defs[name].discriminator, { propertyName: 'action' });
    for (const ref of schema.$defs[name].oneOf) {
      const branch = resolveLocal(schema, ref);
      assert.ok(branch.required.includes('type') && branch.required.includes('action'), ref.$ref);
    }
  }
  const titles = schema.$defs.presentation.oneOf.map((ref) => resolveLocal(schema, ref).title);
  assert.deepEqual(titles, ['element', 'elementless']);
});

test('the presentation element branch action enum equals common.schema.json actionType', () => {
  const schema = readJson(SCHEMA_FILE);
  const common = readJson(path.join(PRESENTATION_DIR, 'common.schema.json'));
  const element = resolveLocal(schema, schema.$defs.presentationElement);
  assert.deepEqual(element.properties.action.enum, common.$defs.actionType.enum);
  const elementless = resolveLocal(schema, schema.$defs.presentationElementless);
  assert.deepEqual(elementless.properties.action.enum, ['clear_all_highlights', 'reset_presentation_state']);
});

test('Q7 narration text states minLength 1 and estimatedDurationMs is required', () => {
  const schema = readJson(SCHEMA_FILE);
  const narration = resolveLocal(schema, schema.properties.narration.items);
  assert.equal(narration.properties.text.minLength, 1);
  assert.ok(narration.required.includes('estimatedDurationMs'));
});

test('the valid fixture set is exactly one file per action variant plus the three entry files', () => {
  const files = fs.readdirSync(VALID_DIR).filter((f) => f.endsWith('.json')).sort();
  assert.deepEqual(files, [...VALID_FILES].sort());
});

for (const file of VALID_FILES) {
  test(`valid/${file} passes`, () => {
    assert.deepEqual(errorPairs(readJson(path.join(VALID_DIR, file))), []);
  });
}

test('the invalid index names exactly the invalid files, each with at least one pair', () => {
  const index = readJson(path.join(INVALID_DIR, 'index.json'));
  const files = fs.readdirSync(INVALID_DIR).filter((f) => f.endsWith('.json') && f !== 'index.json').sort();
  assert.deepEqual(Object.keys(index).sort(), files);
  for (const [file, pairs] of Object.entries(index)) {
    assert.ok(Array.isArray(pairs) && pairs.length > 0, `${file} names no pair`);
    for (const pair of pairs) assert.ok(Array.isArray(pair) && pair.length === 2, `${file}: ${JSON.stringify(pair)}`);
  }
});

const INVALID_INDEX = fs.existsSync(path.join(INVALID_DIR, 'index.json')) ? readJson(path.join(INVALID_DIR, 'index.json')) : {};
for (const [file, pairs] of Object.entries(INVALID_INDEX)) {
  test(`invalid/${file} fails with exactly ${pairs.map(([k, p]) => `${k} at '${p}'`).join(', ')}`, () => {
    assert.deepEqual(errorPairs(readJson(path.join(INVALID_DIR, file))), sortPairs(pairs));
  });
}

test('Phase 25 FR-016, FR-018 the six controller and program actions; the event types stay as they were', () => {
  const schema = readJson(SCHEMA_FILE);
  assert.deepEqual(schema.$defs.midi.oneOf.map((ref) => resolveLocal(schema, ref).properties.action.const), [
    'play_note', 'play_chord', 'play_events', 'play_pattern', 'pitch_bend', 'mod_wheel', 'sustain_pedal', 'aftertouch',
    'control_change', 'program_change',
  ]);
  assert.deepEqual(schema.$defs.midiEvent.properties.type.enum, ['noteOn', 'noteOff', 'controlChange', 'pitchBend']);
});

// specs/krate-demo-phase22/spec.md FR-001, by hand.
const DEMO_TYPES = [
  'short_feature_walkthrough', 'product_overview', 'full_feature_walkthrough', 'feature_deep_dive', 'preset_showcase',
  'sound_design_tutorial', 'promotional_clip', 'feature_update',
];

test('Phase 22 FR-001 demoType: exactly the eight types, each accepted, and none required', () => {
  assert.deepEqual(readJson(SCHEMA_FILE).properties.demoType, { enum: DEMO_TYPES });
  for (const demoType of DEMO_TYPES) assert.deepEqual(errorPairs({ ...baseDoc(), demoType }), [], demoType);
  const { demoType, ...without } = baseDoc();
  assert.ok(DEMO_TYPES.includes(demoType));
  assert.deepEqual(errorPairs(without), []);
  const unknown = readJson(path.join(INVALID_DIR, 'demo-type-unknown.json')).demoType;
  assert.equal(DEMO_TYPES.includes(unknown), false, unknown);
});

test('Phase 22 FR-010 untilNarrationEnds: optional, only true, and refused on every action but wait', () => {
  const plain = readJson(path.join(VALID_DIR, 'wait.json'));
  const index = plain.segments[0].actions.findIndex((a) => a.type === 'wait');
  const withValue = (value) => {
    const doc = JSON.parse(JSON.stringify(plain));
    doc.segments[0].actions[index].untilNarrationEnds = value;
    return errorPairs(doc);
  };
  assert.deepEqual(errorPairs(plain), []);
  assert.deepEqual(withValue(true), []);
  for (const value of [false, 'true', 1, null]) {
    assert.deepEqual(withValue(value), [['const', `/segments/0/actions/${index}/untilNarrationEnds`]], JSON.stringify(value));
  }
  const refusedOn = new Set();
  for (const file of VALID_FILES) {
    const doc = readJson(path.join(VALID_DIR, file));
    for (const [i, action] of doc.segments[0].actions.entries()) {
      if (action.type === 'wait') continue;
      const copy = JSON.parse(JSON.stringify(doc));
      copy.segments[0].actions[i].untilNarrationEnds = true;
      assert.deepEqual(errorPairs(copy), [['additionalProperties', `/segments/0/actions/${i}`]], `${file} ${action.type}`);
      refusedOn.add(action.type);
    }
  }
  assert.deepEqual([...refusedOn].sort(),
    ['capture_marker', 'load_preset', 'midi', 'presentation', 'select_page', 'set_parameter', 'sweep_parameter']);
});

test('SC-026 / Q6 entry is optional: absent and present both pass, and no required array names it', () => {
  const withEntry = readJson(path.join(VALID_DIR, 'with-entry.json'));
  const withoutEntry = readJson(path.join(VALID_DIR, 'without-entry.json'));
  assert.ok(withEntry.segments.every((s) => s.entry !== undefined && s.entry.presetId && s.entry.parameters.length > 0));
  assert.ok(withoutEntry.segments.every((s) => !('entry' in s)));
  assert.deepEqual(errorPairs(withEntry), []);
  assert.deepEqual(errorPairs(withoutEntry), []);
  const requiring = schemaNodes(readJson(SCHEMA_FILE)).filter((n) => Array.isArray(n.required) && n.required.includes('entry'));
  assert.deepEqual(requiring, []);
});

test('Phase 12 FR-022 entry.pageId and entry.panels: each optional, 64 panels pass, one member of a panel may not be missing', () => {
  const both = readJson(path.join(VALID_DIR, 'entry-page-and-panels.json'));
  const [segment] = both.segments;
  const { pageId, panels } = segment.entry;
  for (const entry of [{ pageId }, { panels }]) {
    assert.deepEqual(errorPairs({ ...both, segments: [{ ...segment, entry }] }), [], `only ${Object.keys(entry)[0]}`);
  }
  const over = readJson(path.join(INVALID_DIR, 'entry-panels-over-max.json'));
  assert.equal(over.segments[0].entry.panels.length, 65);
  over.segments[0].entry.panels.pop();
  assert.deepEqual(errorPairs(over), []);
  both.segments[0].entry.panels[0].expanded = 1;
  assert.deepEqual(errorPairs(both), [['type', '/segments/0/entry/panels/0/expanded']]);
});

test('SC-027 / Q7 an empty text is minLength at /narration/0/text', () => {
  const doc = baseDoc();
  doc.narration[0].text = '';
  assert.deepEqual(errorPairs(doc), [['minLength', '/narration/0/text']]);
});

test('SC-027 / Q7 a missing estimatedDurationMs is required at /narration/0', () => {
  const doc = baseDoc();
  delete doc.narration[0].estimatedDurationMs;
  assert.deepEqual(errorPairs(doc), [['required', '/narration/0']]);
});

test('Q8 a string value is type at /segments/0/actions/0/value', () => {
  const doc = baseDoc();
  assert.equal(doc.segments[0].actions[0].type, 'set_parameter');
  doc.segments[0].actions[0].value = 'saw';
  assert.deepEqual(errorPairs(doc), [['type', '/segments/0/actions/0/value']]);
});
