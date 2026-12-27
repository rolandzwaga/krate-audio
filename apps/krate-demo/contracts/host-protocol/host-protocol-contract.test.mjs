// The host control protocol v1 contract test (Krate Demo Phase 5, tasks.md T010): specs/krate-demo-phase5/spec.md
// FR-080 to FR-089, FR-139, SC-026 (schema half), SC-005 (a `param` entry without `transition`); plan
// specs/krate-demo-phase5/plan.md PD3 (the 26 methods and 9 notifications), section 3.3 (error names and codes),
// section 3.5 (payloads) and section 4 (contract layout, "No open object anywhere"). Phase 12 adds the eight
// `presentation.*` methods and `presentation.events` (specs/krate-demo-phase12/plan.md sections 3.4, 4.2; SC-007,
// FR-009, FR-012, FR-063); their documents are `$ref`s into contracts/presentation/, so those schemas are loaded too.
// Phase 25 adds the controller and program entries, their returns, the `midi` member of the parameter list and
// `controller_not_mapped` (specs/krate-demo-phase25/plan.md sections 4.2, 4.3; SC-016), and no method or notification.
//
// Layout: one `<stem>.schema.json` per method and notification (stem = the name with `.` -> `-`), `$id`
// `urn:krate-demo:host-protocol:v1:<stem>`, `$defs.request` / `$defs.response` (methods) or `$defs.notification`;
// `common.schema.json` holds the envelope, the shared types, the error response (`$defs.error`) and `$defs.request`, the
// dispatch over the 34 method requests. Fixtures live in `fixtures/{valid,invalid}/<dir>/*.json`, where `<dir>` is a
// schema stem, `error` (common's `$defs.error`) or `common`. Each fixture names its `$defs` target in a top-level
// `"$target"` key (`request`, `response`, `notification` or `error`); an invalid fixture may add `"$rejectedAt"`, an
// instance path at which Ajv must report an error, so it cannot pass by failing for an unrelated reason. Both keys are
// removed before validating.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:crypto, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const FIXTURES_DIR = path.join(CONTRACT_DIR, 'fixtures');
const PRESENTATION_DIR = path.join(CONTRACT_DIR, '..', 'presentation');
const LOCK_FILE = path.join(CONTRACT_DIR, 'host-protocol.lock.json');
const SCHEMA_SUFFIX = '.schema.json';
const ID_PREFIX = 'urn:krate-demo:host-protocol:v1:';
const PRESENTATION_ID_PREFIX = 'urn:krate-demo:presentation:v1:';
const DRAFT = 'https://json-schema.org/draft/2020-12/schema';

// Ajv from the orchestrator package (as contracts/project/project-contract.test.mjs does): a bare 'ajv' from this
// directory would resolve apps/krate-demo/contracts/node_modules first, the Presentation wire tests' copy.
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

// Phase 12's eight methods, in the order of its plan section 3.4.
const PRESENTATION_METHODS = [
  'presentation.getSchema', 'presentation.getState', 'presentation.getCapabilities', 'presentation.performAction',
  'presentation.setState', 'presentation.clearAllHighlights', 'presentation.resetState', 'presentation.waitForOperation',
];
// Plan PD3, in its order, plus `slate.drawn` (specs/krate-demo-phase9/plan.md PD3, section 4.2; FR-032, FR-061) and
// Phase 12's names. The test holds its own copy so the lock file cannot drift from the plan unnoticed.
const PD3_METHODS = [
  'host.capabilities', 'host.ping', 'plugin.load', 'plugin.unload', 'plugin.listParameters', 'process.configure',
  'process.start', 'process.stop', 'process.stats', 'param.set', 'param.get', 'schedule.upload', 'schedule.clear',
  'transport.panic', 'preset.load', 'state.capture', 'state.apply', 'state.reset', 'editor.open', 'editor.close',
  'window.focus', 'window.setContentScale', 'window.setSize', 'window.info', 'window.setTheme', 'host.shutdown',
  ...PRESENTATION_METHODS,
];
const PD3_NOTIFICATIONS = [
  'host.ready', 'host.heartbeat', 'host.log', 'schedule.applied', 'plugin.edit', 'plugin.restart', 'editor.closed',
  'host.error', 'host.exiting', 'slate.drawn', 'presentation.events',
];

// Plan section 4: "No schema defines x, y, left, top, right, bottom, rect or position" (FR-088, DS12).
const POSITIONAL = new Set(['x', 'y', 'left', 'top', 'right', 'bottom', 'rect', 'position']);
// Phase 25 FR-008: what a host with controllers and programs declares, in this order.
const MIDI_KINDS = ['noteOn', 'noteOff', 'controlChange', 'pitchBend', 'channelPressure', 'programChange'];
const TARGETS = new Set(['request', 'response', 'notification', 'error']);
// The invalid fixtures tasks.md T010 names (directory/file), then those of Phase 12's T002 and Phase 25's T003.
const REQUIRED_INVALID = [
  'common/unknown-method.json',
  'common/missing-protocol.json',
  'schedule-upload/control-change-controller-128.json',
  'schedule-upload/control-change-without-controller.json',
  'schedule-upload/pitch-bend-16384.json',
  'schedule-upload/unknown-kind.json',
  'schedule-upload/value-1.5.json',
  'schedule-upload/param-without-transition.json',
  'process-start/negative-start.json',
  'window-info/position.json',
  'error/position.json',
  'host-capabilities/rung-3.json',
  'host-ready/rung-3.json',
  ...PRESENTATION_METHODS.map((m) => `${stemOf(m)}/request-extra-member.json`),
  ...PRESENTATION_METHODS.filter((m) => m !== 'presentation.waitForOperation')
    .map((m) => `${stemOf(m)}/request-without-request.json`),
  'presentation-waitForOperation/request-timeout-0.json',
  'presentation-waitForOperation/request-timeout-60001.json',
  'presentation-events/extra-member.json',
  'presentation-events/events-513.json',
  'presentation-events/dropped-0.json',
  'presentation-events/empty-without-dropped.json',
  'schedule-upload/pitch-bend-with-controller.json',
  'plugin-listParameters/midi-control-change-without-controller.json',
  'plugin-listParameters/midi-pitch-bend-with-controller.json',
  'transport-panic/returned-controller-extra-member.json',
  'process-stop/returned-controller-extra-member.json',
  'host-capabilities/control-change-supported.json',
  'error/controller-not-mapped-without-channel.json',
];

function stemOf(name) {
  return name.replaceAll('.', '-');
}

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
// The contract documents the presentation methods refer to. Ajv refuses a second schema with the same $id, so the
// directory is added once per instance.
const presentationSchemas = fs.readdirSync(PRESENTATION_DIR).filter((f) => f.endsWith(SCHEMA_SUFFIX)).sort()
  .map((f) => readJson(path.join(PRESENTATION_DIR, f)));
for (const schema of presentationSchemas) ajv.addSchema(schema);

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

test('the lock file lists exactly the 34 methods and 11 notifications', () => {
  const lock = readJson(LOCK_FILE);
  assert.equal(PD3_METHODS.length, 34);
  assert.equal(PD3_NOTIFICATIONS.length, 11);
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

  // FR-089: no method outside the 34, in both copies of the name enum and in common's request dispatch.
  const common = schemas.get('common');
  assert.deepEqual(common.$defs.methodName.enum, PD3_METHODS);
  assert.deepEqual(schemas.get('host-ready').$defs.methodName.enum, PD3_METHODS);
  assert.deepEqual(common.$defs.request.oneOf.map((b) => b.$ref),
    PD3_METHODS.map((m) => `${ID_PREFIX}${stemOf(m)}#/$defs/request`));
});

test('Phase 25 leaves the lock file as it was', () => {
  // The SHA-256 of the committed file (LF; a Windows checkout may hold CRLF): no method and no notification is new.
  const text = fs.readFileSync(LOCK_FILE, 'utf8').replaceAll('\r\n', '\n');
  assert.equal(createHash('sha256').update(text, 'utf8').digest('hex'),
    'c02d4254a45c6a089a7c0a7d7b430582a20eb2c47eb086d881e7b27af1676b0e');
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

test('the presentation documents are references into the contract, loaded once, and every $ref of the new files resolves', () => {
  assert.ok(presentationSchemas.length > 0, 'no presentation schemas');
  for (const schema of presentationSchemas) {
    assert.ok(schema.$id.startsWith(PRESENTATION_ID_PREFIX), `${schema.$id}: $id prefix`);
    assert.throws(() => ajv.addSchema(schema), /already exists/, `${schema.$id} is not loaded in this instance`);
  }
  for (const name of [...PRESENTATION_METHODS, 'presentation.events']) {
    const refs = [];
    for (const [node] of walkSchema(schemas.get(stemOf(name)), '')) {
      if (typeof node.$ref === 'string') refs.push(node.$ref);
    }
    assert.ok(refs.some((r) => r.startsWith(PRESENTATION_ID_PREFIX)), `${name}: refers to no contract document`);
    for (const ref of refs) {
      const absolute = ref.startsWith('#') ? `${ID_PREFIX}${stemOf(name)}${ref}` : ref;
      assert.doesNotThrow(() => ajv.compile({ $ref: absolute }), `${name}: ${ref} does not resolve`);
    }
  }
  // Plan section 3.4: seven methods carry the contract's own documents under `request` and `response`, never a copy.
  const documents = {
    'presentation.getSchema': 'get-presentation-schema',
    'presentation.getState': 'get-presentation-state',
    'presentation.getCapabilities': 'get-presentation-capabilities',
    'presentation.performAction': 'perform-presentation-action',
    'presentation.setState': 'set-presentation-state',
    'presentation.clearAllHighlights': 'clear-all-highlights',
    'presentation.resetState': 'reset-presentation-state',
  };
  for (const [method, document] of Object.entries(documents)) {
    const { request, response } = schemas.get(stemOf(method)).$defs;
    assert.deepEqual(request.properties.params.properties,
      { request: { $ref: `${PRESENTATION_ID_PREFIX}${document}#/$defs/request` } }, `${method}: params`);
    const responses = [...walkSchema(response, '')].map(([node]) => node.properties?.response).filter((r) => r !== undefined);
    assert.deepEqual(responses, [{ $ref: `${PRESENTATION_ID_PREFIX}${document}#/$defs/response` }], `${method}: response`);
  }
});

test('an old host (26 methods, rung 1) and a new one (34, rung 2) are both valid in host.capabilities and host.ready', () => {
  const capabilitiesOf = {
    'host-capabilities': (message) => message.result,
    'host-ready': (message) => message.params.capabilities,
  };
  for (const [dir, of] of Object.entries(capabilitiesOf)) {
    const seen = listFixtures('valid').filter((f) => f.dir === dir).map(splitFixture)
      .filter(({ target }) => target !== 'request').map(({ message }) => of(message));
    const shapes = new Set(seen.map((c) => `${String(c.methods.length)} methods, rung ${String(c.presentation.rung)}`));
    assert.deepEqual([...shapes].sort(), ['26 methods, rung 1', '34 methods, rung 2'], dir);
    assert.deepEqual(seen.find((c) => c.methods.length === 34).methods, PD3_METHODS, dir);
  }
});

/** The message of one valid fixture. */
function validMessage(dir, file) {
  const found = listFixtures('valid').find((f) => f.dir === dir && f.file === file);
  assert.ok(found, `valid fixture ${dir}/${file} is missing`);
  return splitFixture(found).message;
}

/** A copy of `object` that lacks the member `name`. */
function omit(object, name) {
  return Object.fromEntries(Object.entries(object).filter(([key]) => key !== name));
}

test('schedule.upload: one upload carries the four controller and program kinds, each number within its range', () => {
  const message = validMessage('schedule-upload', 'controllers.json');
  assert.deepEqual(message.params.entries.map((e) => e.kind).sort(),
    ['channelPressure', 'controlChange', 'pitchBend', 'programChange']);
  const validate = validatorFor('schedule-upload', 'request');
  const accepts = (entry) => validate({ ...message, params: { baseSample: 0, entries: [entry] } });
  const RANGES = {
    controlChange: { controller: [0, 127], value: [0, 127], channel: [0, 15] },
    pitchBend: { value: [0, 16383], channel: [0, 15] },
    channelPressure: { value: [0, 127], channel: [0, 15] },
    programChange: { program: [0, null], channel: [0, 15] }, // the count is the plugin's: the host checks it
  };
  for (const [kind, members] of Object.entries(RANGES)) {
    const entry = { sample: 0, kind, ...Object.fromEntries(Object.keys(members).map((name) => [name, 0])) };
    for (const [name, [min, max]] of Object.entries(members)) {
      for (const value of [min, max ?? 1000]) {
        assert.ok(accepts({ ...entry, [name]: value }), `${kind} ${name} ${value}: ${describeErrors(validate.errors)}`);
      }
      for (const value of [min - 1, ...(max === null ? [] : [max + 1]), 0.5]) {
        assert.equal(accepts({ ...entry, [name]: value }), false, `${kind} ${name} ${value} was accepted`);
        assert.ok(validate.errors.some((e) => e.instancePath === `/params/entries/0/${name}`),
          `${kind} ${name} ${value}: ${describeErrors(validate.errors)}`);
      }
      // Only the channel may be left out: the host reads 0.
      assert.equal(accepts(omit(entry, name)), name === 'channel', `${kind} without ${name}`);
    }
    assert.equal(accepts({ ...entry, note: 60 }), false, `${kind} with a foreign member was accepted`);
  }
});

test('transport.panic and process.stop: returnedControllers is optional and lists closed {id, value} pairs', () => {
  for (const [dir, bare] of [['transport-panic', 'response.json'], ['process-stop', 'response.json']]) {
    assert.equal(validMessage(dir, bare).result.returnedControllers, undefined, `${dir}: the reply of an older host`);
    const message = validMessage(dir, 'response-returned-controllers.json');
    const validate = validatorFor(dir, 'response');
    const accepts = (returnedControllers) => validate({ ...message, result: { ...message.result, returnedControllers } });
    assert.ok(message.result.returnedControllers.length > 1, dir);
    assert.ok(accepts([]), dir);
    for (const bad of [{ id: 2 }, { value: 0.5 }, { id: -1, value: 0.5 }, { id: 2, value: 1.5 }]) {
      assert.equal(accepts([bad]), false, `${dir}: ${JSON.stringify(bad)} was accepted`);
    }
  }
});

test('plugin.listParameters: midi is full, empty or absent; controller belongs to controlChange alone', () => {
  assert.equal(validMessage('plugin-listParameters', 'response.json').result.midi, undefined);
  assert.deepEqual(validMessage('plugin-listParameters', 'response-midi-empty.json').result.midi,
    { controllers: [], programs: [] });
  const message = validMessage('plugin-listParameters', 'response-midi.json');
  const { midi } = message.result;
  assert.deepEqual([...new Set(midi.controllers.map((c) => c.kind))].sort(), ['channelPressure', 'controlChange', 'pitchBend']);
  assert.ok(midi.programs.length > 0);
  const validate = validatorFor('plugin-listParameters', 'response');
  const accepts = (changed) => validate({ ...message, result: { ...message.result, midi: changed } });
  for (const controller of midi.controllers) {
    for (const name of Object.keys(controller)) {
      assert.equal(accepts({ ...midi, controllers: [omit(controller, name)] }), false,
        `${controller.kind} without ${name} was accepted`);
    }
    const highest = controller.kind === 'pitchBend' ? 16383 : 127;
    assert.ok(accepts({ ...midi, controllers: [{ ...controller, default: highest }] }), describeErrors(validate.errors));
    assert.equal(accepts({ ...midi, controllers: [{ ...controller, default: highest + 1 }] }), false, controller.kind);
    assert.equal(accepts({ ...midi, controllers: [{ ...controller, target: 1 }] }), false, controller.kind);
  }
  assert.equal(accepts({ controllers: [] }), false, 'midi without programs was accepted');
  assert.equal(accepts({ programs: [] }), false, 'midi without controllers was accepted');
  const [program] = midi.programs;
  assert.equal(accepts({ ...midi, programs: [{ ...program, count: 1 }] }), false, 'a count of 1 was accepted');
  assert.equal(accepts({ ...midi, programs: [{ ...program, name: 'x' }] }), false, 'a foreign program member was accepted');
});

test('midi of host.capabilities is the document of an older host or the six kinds, never a mix', () => {
  const older = { supported: ['noteOn', 'noteOff'], unsupported: ['controlChange', 'pitchBend'] };
  const newer = { supported: MIDI_KINDS, unsupported: [] };
  assert.deepEqual(validMessage('host-capabilities', 'response.json').result.midi, older);
  assert.deepEqual(validMessage('host-ready', 'ready.json').params.capabilities.midi, older);
  assert.deepEqual(validMessage('host-ready', 'with-controllers.json').params.capabilities.midi, newer);
  const message = validMessage('host-capabilities', 'with-controllers.json');
  assert.deepEqual(message.result.midi, newer);
  const validate = validatorFor('host-capabilities', 'response');
  const accepts = (midi) => validate({ ...message, result: { ...message.result, midi } });
  for (const whole of [older, newer]) assert.ok(accepts(whole), describeErrors(validate.errors));
  for (const mixed of [
    { ...newer, unsupported: older.unsupported },
    { ...older, unsupported: [] },
    { ...newer, supported: [...MIDI_KINDS].reverse() },
    { ...newer, supported: MIDI_KINDS.slice(0, 5) },
  ]) {
    assert.equal(accepts(mixed), false, `${JSON.stringify(mixed)} was accepted`);
  }
});

test('error -32023 is controller_not_mapped and names the kind and the channel', () => {
  const message = validMessage('error', 'controller-not-mapped.json');
  assert.equal(message.error.code, -32023);
  const validate = validatorFor('common', 'error');
  const accepts = (error) => validate({ ...message, error: { ...message.error, ...error } });
  const { data } = message.error;
  for (const kind of MIDI_KINDS.slice(2)) assert.ok(accepts({ data: { ...data, kind } }), kind);
  assert.equal(accepts({ data: { ...data, kind: 'noteOn' } }), false, 'a note was accepted');
  assert.equal(accepts({ data: { ...data, extra: 1 } }), false, 'a foreign member was accepted');
  assert.equal(accepts({ code: -32022 }), false, 'the code of another name was accepted');
});

test('presentation.events: 512 events pass, 513 do not; empty only with dropped; the order rule is written down', () => {
  const tooMany = listFixtures('invalid').find((f) => f.dir === 'presentation-events' && f.file === 'events-513.json');
  assert.ok(tooMany, 'invalid fixture presentation-events/events-513.json is missing');
  const { message } = splitFixture(tooMany);
  assert.equal(message.params.events.length, 513);
  const validate = validatorFor('presentation-events', 'notification');
  const withParams = (params) => ({ ...message, params });
  const full = withParams({ events: message.params.events.slice(0, 512) });
  assert.ok(validate(full), `512 events were rejected: ${describeErrors(validate.errors)}`);
  assert.ok(validate(withParams({ events: [], dropped: 1 })), `empty with dropped: ${describeErrors(validate.errors)}`);
  assert.equal(validate(withParams({ events: [] })), false, 'empty without dropped was accepted');
  // Phase 12 plan PD3: a client relies on this order, so it is part of the contract's text.
  assert.match(schemas.get('presentation-events').$comment, /before the answer to a wait/);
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
