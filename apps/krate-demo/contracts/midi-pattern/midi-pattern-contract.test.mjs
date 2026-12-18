// The MIDI pattern contract (Krate Demo Phase 6, T010): specs/krate-demo-phase6/spec.md DS11, FR-010, FR-013; the
// schema halves of SC-010 and SC-012; plan specs/krate-demo-phase6/plan.md section 3.3 and section 7.1 row 2.
// The valid fixture passes. Every MUTATIONS row edits a copy of it by JSON pointer and names the `{keyword,
// instancePath}` pairs Ajv must report, each asserted exactly. The ordering, closure, no re-start and
// `timeMs <= durationMs` rules are the loader's (plan section 3.8), not this schema's.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const SCHEMA_FILE = path.join(CONTRACT_DIR, 'midi-pattern.schema.json');
const COMMON_FILE = path.join(CONTRACT_DIR, '..', 'presentation', 'common.schema.json');
const VALID_FILE = path.join(CONTRACT_DIR, 'fixtures', 'valid', 'low-pulse.json');
const PATTERN_ID = 'urn:krate-demo:midi-pattern:v1';

// Ajv from the orchestrator package, as contracts/project/project-contract.test.mjs does.
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function describeErrors(errors) {
  return JSON.stringify((errors ?? []).map((e) => [e.keyword, e.instancePath]));
}

/** Sets the member a JSON pointer names (RFC 6901, no escapes needed here); every parent must exist. */
function applyEdit(doc, pointer, value) {
  const tokens = pointer.slice(1).split('/');
  const last = tokens.pop();
  let parent = doc;
  for (const t of tokens) {
    assert.ok(parent !== null && typeof parent === 'object' && t in parent, `pointer ${pointer}: no member ${t}`);
    parent = parent[t];
  }
  parent[last] = value;
  return doc;
}

const MUTATIONS = [
  { name: 'a controlChange event', pointer: '/events/0',
    value: { timeMs: 0, type: 'controlChange', channel: 0, controller: 1, value: 64 }, expect: [['oneOf', '/events/0']] },
  { name: 'a pitchBend event', pointer: '/events/0', value: { timeMs: 0, type: 'pitchBend', channel: 0, value: 8192 },
    expect: [['oneOf', '/events/0']] },
  { name: 'a noteOn of velocity 0', pointer: '/events/0/velocity', value: 0,
    expect: [['oneOf', '/events/0'], ['minimum', '/events/0/velocity']] },
  { name: 'channel 16', pointer: '/events/0/channel', value: 16,
    expect: [['oneOf', '/events/0'], ['maximum', '/events/0/channel']] },
  { name: 'note 128', pointer: '/events/0/note', value: 128,
    expect: [['oneOf', '/events/0'], ['maximum', '/events/0/note']] },
  { name: 'durationMs 600001', pointer: '/durationMs', value: 600001, expect: [['maximum', '/durationMs']] },
  { name: 'schemaVersion 2', pointer: '/schemaVersion', value: 2, expect: [['const', '/schemaVersion']] },
  { name: 'an ID outside the grammar', pointer: '/id', value: 'knob_117', expect: [['pattern', '/id']] },
  { name: 'a member the contract does not name', pointer: '/channelMap', value: [], expect: [['additionalProperties', '']] },
];

const ajv = new Ajv2020({ strict: true, allErrors: true });
ajv.addSchema(readJson(COMMON_FILE));
ajv.addSchema(readJson(SCHEMA_FILE));
const validate = ajv.compile({ $ref: PATTERN_ID });

test('midi-pattern.schema.json: draft 2020-12, its $id, schemaVersion const 1, closed, no format keyword', () => {
  const text = fs.readFileSync(SCHEMA_FILE, 'utf8');
  const schema = JSON.parse(text);
  assert.equal(schema.$schema, 'https://json-schema.org/draft/2020-12/schema');
  assert.equal(schema.$id, PATTERN_ID);
  assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
  assert.equal(schema.additionalProperties, false);
  assert.equal(schema.$defs.noteOn.additionalProperties, false);
  assert.equal(schema.$defs.noteOff.additionalProperties, false);
  assert.equal(/"format"\s*:/.test(text), false, 'a format keyword is present');
});

test('the valid fixture passes and holds a noteOff with velocity 0 and one without velocity', () => {
  const doc = readJson(VALID_FILE);
  assert.ok(validate(doc), `rejected: ${describeErrors(validate.errors)}`);
  const offs = doc.events.filter((e) => e.type === 'noteOff');
  assert.ok(offs.some((e) => e.velocity === 0), 'no noteOff with velocity 0');
  assert.ok(offs.some((e) => !('velocity' in e)), 'no noteOff without velocity');
});

for (const row of MUTATIONS) {
  test(`${row.name} is refused with ${row.expect.map(([k, p]) => `${k} at '${p}'`).join(', ')}`, () => {
    const doc = applyEdit(readJson(VALID_FILE), row.pointer, row.value);
    assert.equal(validate(doc), false, 'accepted by the schema');
    const errors = validate.errors ?? [];
    for (const [keyword, instancePath] of row.expect) {
      assert.ok(errors.some((e) => e.keyword === keyword && e.instancePath === instancePath),
        `no ${keyword} at '${instancePath}'; got ${describeErrors(errors)}`);
    }
  });
}
