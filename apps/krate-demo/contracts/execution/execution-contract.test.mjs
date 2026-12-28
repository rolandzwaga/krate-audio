// The execution contracts' test (Krate Demo Phase 10, tasks.md T010): specs/krate-demo-phase10/spec.md SC-007, FR-069,
// SC-026's schema case; plan.md sections 4.1 to 4.6.
//
// Layout: five schemas, `<name>.schema.json` with `$id` `urn:krate-demo:<name>:v1`. Fixtures are whole documents under
// `fixtures/{valid,invalid}/<name>/`: every valid fixture must validate; every invalid fixture must be rejected with the
// error this file's INVALID table names for it, so a fixture cannot pass by failing for an unrelated reason. Each
// `missing-<member>.json` (run-event: `<type>-missing-<member>.json`) is its base valid fixture without that one member,
// and there is one for every required member the REQUIRED tables pin.
// The `$ref` targets (the host-protocol common schema, the six logged notifications and host-log, which plugin-edit's
// `params` reach for `$defs/thread`, the Phase 5 host-session record and the Phase 9 capture record) are added before
// any compile, as src/engine/schemas.ts does.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const CONTRACTS_ROOT = path.join(CONTRACT_DIR, '..');
const FIXTURES_DIR = path.join(CONTRACT_DIR, 'fixtures');
const PACKAGE_DIR = path.join(CONTRACTS_ROOT, '..');
const DRAFT = 'https://json-schema.org/draft/2020-12/schema';

// Ajv from the orchestrator package, as contracts/capture/capture-record-contract.test.mjs loads it (a bare 'ajv' from
// this directory would resolve contracts/node_modules first).
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

const NAMES = ['run-configuration', 'run-lock', 'run-event', 'run-record', 'execution-log'];
const idOf = (name) => `urn:krate-demo:${name}:v1`;

// The `$ref` targets, in the order they are added (plan sections 3.11, 4.5).
const NOTIFICATIONS = ['host-ready', 'plugin-edit', 'plugin-restart', 'editor-closed', 'host-error', 'host-exiting'];
const REF_TARGETS = [
  'host-protocol/common.schema.json',
  ...NOTIFICATIONS.map((n) => `host-protocol/${n}.schema.json`),
  'host-protocol/host-log.schema.json',
  'host-session/host-session.schema.json',
  'capture/capture-record.schema.json',
];

// Each schema's required members, pinned here so a member cannot leave `required` unnoticed (plan sections 4.1 to 4.5).
const REQUIRED = {
  'run-configuration': ['schemaVersion', 'process', 'capture'],
  'run-lock': ['schemaVersion', 'runId', 'pid', 'startedAt', 'commandLine'],
  'run-record': ['schemaVersion', 'runId', 'pid', 'mode', 'segmentIds', 'commandLine', 'state', 'category', 'reason',
    'startedAt', 'endedAt', 'demoSha256', 'runConfigurationSha256', 'segments', 'hostSessions', 'forgotten', 'findings',
    'warnings', 'exitCode'],
  'execution-log': ['schemaVersion', 'runId', 'attemptId', 'attempt', 'segment', 'demoSha256', 'snapshotSha256',
    'validationReportSha256', 'pluginBuild', 'host', 'runConfiguration', 'runConfigurationSha256', 'outcome', 'category',
    'reason', 'startedAt', 'endedAt', 'entry', 'runTimeStarts', 'uploads', 'take', 'actions', 'hostSessionNumber',
    'runRecordPath', 'hostEvents', 'capture', 'captureRecordPath', 'captureLogPath', 'artifacts', 'findings', 'warnings',
    'cleanup'],
};
// The valid fixture each `missing-<member>.json` is cut from.
const MISSING_BASE = {
  'run-configuration': 'full.json',
  'run-lock': 'lock.json',
  'run-record': 'completed.json',
  'execution-log': 'completed.json',
};
// Plan section 4.3: the members every event carries, then each type's extra required members.
const EVENT_BASE = ['schemaVersion', 'seq', 'type', 'at', 'runId'];
const EVENT_EXTRA = {
  run_started: ['mode', 'segmentIds', 'dryRun', 'pid'],
  gate_passed: ['demoSha256', 'runConfigurationSha256', 'forgotten'],
  host_started: ['hostSessionNumber', 'recordDir'],
  run_ended: ['state', 'exitCode', 'category', 'reason'],
  segment_started: ['segmentId', 'segmentIndex', 'attemptId', 'attempt'],
  entry_applied: ['segmentId', 'attemptId', 'entryStateSha256', 'baselineSha256'],
  segment_ended: ['segmentId', 'attemptId', 'outcome', 'category', 'reason'],
  take_started: ['attemptId', 'takeId', 'contentStartSample', 'sampleRate', 'blockSize'],
  take_finished: ['attemptId', 'outcome', 'category'],
  action_started: ['attemptId', 'path', 'sample'],
  action_ended: ['attemptId', 'path', 'status', 'sample'],
  retry_scheduled: ['segmentId', 'nextAttempt', 'category', 'reason'],
  paused: ['segmentId', 'attemptId'],
  continued: ['segmentId', 'nextAttemptId'],
};

const VALID = {
  'run-configuration': ['full.json', 'minimal.json'],
  'run-lock': ['lock.json'],
  'run-event': [...Object.keys(EVENT_EXTRA).map((t) => `${t}.json`), 'gate_passed-element-areas.json'],
  'run-record': ['completed.json', 'element-not-measured.json', 'precondition-demo-file-changed.json',
    'presentation.json', 'running.json', 'warning-narration-does-not-fit.json'],
  'execution-log': ['completed.json', 'element-not-measured.json', 'entry-state-failed.json', 'measuring.json',
    'midi-controllers.json', 'narration-file.json', 'narration-voice.json', 'presentation.json'],
};

// Every invalid fixture and the error Ajv must report for it: the instance path, plus the member a `required` or an
// `additionalProperties` error names (both report at the parent object). The `missing-*` entries are added below.
const INVALID = {
  'run-configuration': {
    'schema-version-2.json': { instancePath: '/schemaVersion' },
    'audible-window-negative.json': { instancePath: '/audibleWindowMs' },
    'audible-window-fraction.json': { instancePath: '/audibleWindowMs' },
    'audible-window-string.json': { instancePath: '/audibleWindowMs' },
    'retries-4.json': { instancePath: '/retries' },
    'process-extra-member.json': { instancePath: '/process', additionalProperty: 'pacing' },
  },
  'run-lock': {
    'schema-version-2.json': { instancePath: '/schemaVersion' },
    'run-id-malformed.json': { instancePath: '/runId' },
    'command-line-empty.json': { instancePath: '/commandLine' },
  },
  'run-event': {
    'schema-version-2.json': { instancePath: '/schemaVersion' },
    'unknown-type.json': { instancePath: '/type' },
    'run-started-dry-run.json': { instancePath: '/dryRun' },
    'extra-member.json': { instancePath: '', additionalProperty: 'x' },
    // specs/krate-demo-phase23/plan.md section 4.
    'forgotten-unknown-kind.json': { instancePath: '/forgotten/0/kind' },
  },
  'run-record': {
    'schema-version-2.json': { instancePath: '/schemaVersion' },
    'reason-disk-full.json': { instancePath: '/reason' },
    'host-session-record-invalid.json': { instancePath: '/hostSessions/0/record/outcome' },
    'segment-reason-without-category.json': { instancePath: '/segments/0/reason' },
    'unknown-state.json': { instancePath: '/state' },
    // specs/krate-demo-phase23/plan.md section 4.
    'element-not-measured-other-category.json': { instancePath: '/reason' },
    'forgotten-unknown-kind.json': { instancePath: '/forgotten/0/kind' },
  },
  'execution-log': {
    'schema-version-2.json': { instancePath: '/schemaVersion' },
    'host-session-member.json': { instancePath: '', additionalProperty: 'hostSession' },
    'capture-record-invalid.json': { instancePath: '/capture', missingProperty: 'outcome' },
    'editor-closed-extra-param.json': { instancePath: '/hostEvents/1/params', additionalProperty: 'x' },
    'slate-drawn-event.json': { instancePath: '/hostEvents/1/method' },
    'not-run-with-started.json': { instancePath: '/actions/0/started' },
    'after-value-string.json': { instancePath: '/actions/0/after/valueString' },
    // specs/krate-demo-phase12/plan.md section 4.5 (FR-037, FR-048).
    'cleanup-presentation-reset.json': { instancePath: '/cleanup/presentationReset/result' },
    'presentation-steps-7.json': { instancePath: '/presentation/steps' },
    'presentation-steps-9.json': { instancePath: '/presentation/steps' },
    'presentation-step-unknown-name.json': { instancePath: '/presentation/steps/4/name' },
    'presentation-unknown-member.json': { instancePath: '/presentation', additionalProperty: 'note' },
    // specs/krate-demo-phase14/plan.md section 4.3 (FR-023).
    'narration-voice-with-reason.json': { instancePath: '/narrationTiming/reason' },
    'narration-voice-without-hash.json': { instancePath: '/narrationTiming', missingProperty: 'voiceSha256' },
    'narration-file-with-hold.json': { instancePath: '/narrationTiming/holds' },
    'narration-file-without-reason.json': { instancePath: '/narrationTiming', missingProperty: 'reason' },
    'narration-unknown-reason.json': { instancePath: '/narrationTiming/reason' },
    'narration-without-segment-id.json': { instancePath: '/narrationTiming', missingProperty: 'narrationSegmentId' },
    'narration-empty-hold-points.json': { instancePath: '/narrationTiming/holdPoints' },
    'narration-hold-point-at-ms.json': { instancePath: '/narrationTiming/holdPoints/0', additionalProperty: 'atMs' },
    'narration-hold-ms-zero.json': { instancePath: '/narrationTiming/holds/0/holdMs' },
    // specs/krate-demo-phase25/plan.md section 4.5 (FR-048).
    'midi-pitch-bend-with-controller.json': { instancePath: '/actions/0/midi/1', additionalProperty: 'controller' },
    'midi-program-change-without-program.json': { instancePath: '/actions/0/midi/4', missingProperty: 'program' },
    'midi-param-id.json': { instancePath: '/actions/0/midi/2', additionalProperty: 'id' },
    // specs/krate-demo-phase23/spec.md FR-028, FR-030.
    'element-not-measured-other-category.json': { instancePath: '/reason' },
    'measuring-area-place.json': { instancePath: '/measuring/areas/0', additionalProperty: 'x' },
    'measuring-extra-member.json': { instancePath: '/measuring', additionalProperty: 'note' },
  },
};
for (const [name, members] of Object.entries(REQUIRED)) {
  for (const member of members) INVALID[name][`missing-${member}.json`] = { instancePath: '', missingProperty: member };
}
for (const member of EVENT_BASE) {
  INVALID['run-event'][`run_started-missing-${member}.json`] = { instancePath: '', missingProperty: member };
}
for (const [type, members] of Object.entries(EVENT_EXTRA)) {
  for (const member of members) {
    INVALID['run-event'][`${type}-missing-${member}.json`] = { instancePath: '', missingProperty: member };
  }
}

// Plan section 4.4: FR-053's 26 capture categories minus the six configuration names, host_failed and aborted.
const CONFIGURATION_CATEGORIES = ['recorder_unavailable', 'host_not_realtime', 'size_mismatch', 'window_off_output',
  'settle_too_short', 'slate_unsupported'];
// Objects keyed by element ID (krate-demo-phase12 plan section 4.5): closed by the pattern of their keys, not by a list.
const ELEMENT_MAPS = ['/$defs/presentationView/properties/expanded', '/$defs/actionPresentation/properties/checkedState'];
const POSITIONAL = new Set(['x', 'y', 'left', 'top', 'right', 'bottom', 'rect', 'position', 'offset_x', 'offset_y',
  'offsetX', 'offsetY']);

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function fixture(kind, name, file) {
  return readJson(path.join(FIXTURES_DIR, kind, name, file));
}

const clone = (value) => JSON.parse(JSON.stringify(value));

function describeErrors(errors) {
  return JSON.stringify((errors ?? []).map((e) => [e.keyword, e.instancePath, e.message, e.params]).slice(0, 12));
}

function hasExpectedError(errors, expected) {
  return (errors ?? []).some((e) => e.instancePath === expected.instancePath
    && (expected.missingProperty === undefined || (e.keyword === 'required' && e.params.missingProperty === expected.missingProperty))
    && (expected.additionalProperty === undefined
      || (e.keyword === 'additionalProperties' && e.params.additionalProperty === expected.additionalProperty)));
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

function schemaFile(name) {
  return path.join(CONTRACT_DIR, `${name}.schema.json`);
}

const schemas = new Map();
let ajv;
let setupError;
/** The shared strict instance: the `$ref` targets first, then the five schemas; undefined members fail by name. */
function setup() {
  if (ajv !== undefined || setupError !== undefined) {
    if (setupError !== undefined) throw setupError;
    return ajv;
  }
  try {
    const instance = new Ajv2020({ strict: true, allErrors: true });
    for (const target of REF_TARGETS) instance.addSchema(readJson(path.join(CONTRACTS_ROOT, target)));
    for (const name of NAMES) {
      assert.ok(fs.existsSync(schemaFile(name)), `${name}.schema.json is missing`);
      const schema = readJson(schemaFile(name));
      schemas.set(name, schema);
      instance.addSchema(schema);
    }
    ajv = instance;
    return ajv;
  } catch (error) {
    setupError = error;
    throw error;
  }
}

function validator(name) {
  const instance = setup();
  const validate = instance.getSchema(idOf(name));
  assert.equal(typeof validate, 'function', `${idOf(name)} did not compile`);
  return validate;
}

function listFixtures(kind, name) {
  const dir = path.join(FIXTURES_DIR, kind, name);
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir).filter((f) => f.endsWith('.json')).sort();
}

test('first: each of the five schemas compiles under strict Ajv2020 with its $ref targets added first', () => {
  setup();
  for (const name of NAMES) {
    const schema = schemas.get(name);
    try {
      ajv.getSchema(idOf(name));
    } catch (error) {
      assert.fail(`${name}.schema.json does not compile in strict mode: ${error.message}`);
    }
    assert.equal(schema.$schema, DRAFT, `${name}: $schema`);
    assert.equal(schema.$id, idOf(name), `${name}: $id`);
    assert.match(schema.$id, /:v1$/, `${name}: the $id ends :v1 (FR-069)`);
    const text = fs.readFileSync(schemaFile(name), 'utf8');
    // Ajv ships no formats and strict mode throws on an unknown one; patterns carry every string shape.
    assert.equal(/"format"\s*:/.test(text), false, `${name}: a format keyword is present`);
    for (const def of Object.keys(schema.$defs ?? {})) {
      try {
        ajv.compile({ $ref: `${idOf(name)}#/$defs/${def}` });
      } catch (error) {
        assert.fail(`${name}.schema.json#/$defs/${def} does not compile in strict mode: ${error.message}`);
      }
    }
  }
});

test('schemaVersion is const 1 at the root of every schema, and every event branch carries it (FR-069)', () => {
  setup();
  for (const name of NAMES.filter((n) => n !== 'run-event')) {
    assert.deepEqual(schemas.get(name).properties.schemaVersion, { const: 1 }, name);
  }
  const branches = schemas.get('run-event').oneOf;
  assert.equal(branches.length, 14, 'run-event: 14 branches (plan section 4.3)');
  for (const branch of branches) {
    const resolved = branch.$ref === undefined ? branch : schemas.get('run-event').$defs[branch.$ref.split('/').pop()];
    assert.deepEqual(resolved.properties.schemaVersion, { $ref: '#/$defs/schemaVersion' });
  }
  assert.deepEqual(schemas.get('run-event').$defs.schemaVersion, { const: 1 });
});

test('every object is closed and no property holds a screen position (FR-069; run-configuration /capture excepted)', () => {
  setup();
  for (const name of NAMES) {
    for (const [node, pointer] of walkSchema(schemas.get(name), '')) {
      const where = `${name}.schema.json#${pointer}`;
      // Plan section 4.1: capture is left open here; resolveConfiguration owns its members. categoryReason and an
      // if/then pair only constrain members of an object that is closed where it is defined (their `type` is there
      // for strict mode, plan section 4.4), so closing them would refuse every other member; the two source branches of
      // narrationTiming (specs/krate-demo-phase14/plan.md section 4.3) are the same.
      const open = (name === 'run-configuration' && pointer === '/properties/capture')
        || pointer.startsWith('/$defs/categoryReason') || /\/(if|then)$/.test(pointer)
        || (name === 'execution-log' && /^\/properties\/narrationTiming\/oneOf\/[01]$/.test(pointer));
      const elementMap = name === 'execution-log' && ELEMENT_MAPS.includes(pointer);
      if (elementMap) {
        assert.deepEqual(node.propertyNames, { $ref: '#/$defs/elementId' }, `${where}: the keys are element IDs`);
        assert.equal(typeof node.additionalProperties, 'object', `${where}: every value has a schema`);
      } else if (typesOf(node).includes('object') && !open) {
        assert.equal(node.additionalProperties, false, `${where}: an object without additionalProperties: false`);
      }
      for (const key of ['patternProperties', 'unevaluatedProperties', ...(elementMap ? [] : ['propertyNames'])]) {
        assert.equal(node[key], undefined, `${where}: ${key} is not used`);
      }
      for (const prop of [...Object.keys(node.properties ?? {}), ...(node.required ?? [])]) {
        assert.ok(!POSITIONAL.has(prop), `${where}: positional property "${prop}"`);
      }
    }
  }
});

test('the required lists are the pinned ones', () => {
  setup();
  for (const [name, members] of Object.entries(REQUIRED)) {
    assert.deepEqual(schemas.get(name).required, members, `${name}: required`);
  }
  const events = schemas.get('run-event');
  for (const [type, extra] of Object.entries(EVENT_EXTRA)) {
    const branch = events.$defs[type];
    assert.ok(branch, `run-event: $defs/${type} is missing`);
    assert.deepEqual(branch.required, [...EVENT_BASE, ...extra], `run-event ${type}: required`);
    assert.deepEqual(branch.properties.type, { const: type }, `run-event ${type}: type`);
  }
});

test('the fixture directories hold exactly the listed fixtures', () => {
  for (const name of NAMES) {
    assert.deepEqual(listFixtures('valid', name), [...VALID[name]].sort(), `valid/${name}`);
    assert.deepEqual(listFixtures('invalid', name), Object.keys(INVALID[name]).sort(), `invalid/${name}`);
  }
});

test('every valid fixture validates', () => {
  for (const name of NAMES) {
    const v = validator(name);
    for (const file of VALID[name]) {
      assert.ok(v(fixture('valid', name, file)), `valid/${name}/${file} was rejected: ${describeErrors(v.errors)}`);
    }
  }
});

test('every invalid fixture is rejected with its expected error', () => {
  for (const name of NAMES) {
    const v = validator(name);
    for (const [file, expected] of Object.entries(INVALID[name])) {
      assert.equal(v(fixture('invalid', name, file)), false, `invalid/${name}/${file} was accepted`);
      assert.ok(hasExpectedError(v.errors, expected),
        `invalid/${name}/${file}: no error at ${JSON.stringify(expected)}: ${describeErrors(v.errors)}`);
    }
  }
});

test('one invalid fixture per required member: each is its base valid fixture without exactly that member', () => {
  const check = (name, file, base, member) => {
    const expected = Object.fromEntries(Object.entries(base).filter(([key]) => key !== member));
    assert.deepEqual(fixture('invalid', name, file), expected, `invalid/${name}/${file}`);
  };
  for (const [name, members] of Object.entries(REQUIRED)) {
    const base = fixture('valid', name, MISSING_BASE[name]);
    for (const member of members) check(name, `missing-${member}.json`, base, member);
  }
  for (const member of EVENT_BASE) {
    check('run-event', `run_started-missing-${member}.json`, fixture('valid', 'run-event', 'run_started.json'), member);
  }
  for (const [type, members] of Object.entries(EVENT_EXTRA)) {
    const base = fixture('valid', 'run-event', `${type}.json`);
    for (const member of members) check('run-event', `${type}-missing-${member}.json`, base, member);
  }
  // A wrong schemaVersion for each schema.
  for (const name of NAMES) {
    const file = path.join(FIXTURES_DIR, 'invalid', name, 'schema-version-2.json');
    assert.equal(readJson(file).schemaVersion, 2, `invalid/${name}/schema-version-2.json`);
  }
});

/** The protocol fixture of each logged notification, as `{ method, wallTime, params }`. */
function loggedEvent(notification, wallTime) {
  const dir = path.join(CONTRACTS_ROOT, 'host-protocol', 'fixtures', 'valid', notification);
  const file = fs.readdirSync(dir).filter((f) => f.endsWith('.json')).sort()[0];
  const message = readJson(path.join(dir, file));
  return { method: message.method, wallTime, params: message.params };
}

test('hostEvents: each of the six methods in its protocol shape passes; an extra params member or a slate.drawn fails', () => {
  const v = validator('execution-log');
  const base = fixture('valid', 'execution-log', 'completed.json');
  const log = clone(base);
  log.hostEvents = NOTIFICATIONS.map((n, i) => loggedEvent(n, `2026-12-19T10:00:0${String(i)}.000Z`));
  assert.deepEqual(log.hostEvents.map((e) => e.method),
    ['host.ready', 'plugin.edit', 'plugin.restart', 'editor.closed', 'host.error', 'host.exiting']);
  assert.ok(v(log), `the six methods: ${describeErrors(v.errors)}`);

  const closedAt = 3;
  const extra = clone(log);
  extra.hostEvents[closedAt].params.reason = 'user';
  assert.equal(v(extra), false, 'editor.closed with an extra params member was accepted');
  assert.ok(hasExpectedError(v.errors, { instancePath: `/hostEvents/${String(closedAt)}/params`, additionalProperty: 'reason' }),
    describeErrors(v.errors));

  const slate = clone(log);
  slate.hostEvents.push(loggedEvent('slate-drawn', '2026-12-19T10:00:09.000Z'));
  assert.equal(v(slate), false, 'a slate.drawn event was accepted');
  assert.ok(v.errors.some((e) => e.instancePath.startsWith('/hostEvents/6')), describeErrors(v.errors));

  const noWallTime = clone(log);
  delete noWallTime.hostEvents[0].wallTime;
  assert.equal(v(noWallTime), false, 'a logged event without wallTime was accepted');
});

test('the execution log embeds the Phase 9 capture record by $ref: a valid record passes, an invalid one fails', () => {
  const v = validator('execution-log');
  const record = readJson(path.join(CONTRACTS_ROOT, 'capture', 'fixtures', 'valid', 'completed.json'));
  const log = fixture('valid', 'execution-log', 'completed.json');
  // The valid fixture's capture is a copy of the Phase 9 fixture, so it cannot drift from it.
  assert.deepEqual(log.capture, record, 'valid/execution-log/completed.json capture is contracts/capture/fixtures/valid/completed.json');
  for (const file of fs.readdirSync(path.join(CONTRACTS_ROOT, 'capture', 'fixtures', 'valid'))) {
    const embedded = { ...log, capture: readJson(path.join(CONTRACTS_ROOT, 'capture', 'fixtures', 'valid', file)) };
    assert.ok(v(embedded), `capture/fixtures/valid/${file} embedded: ${describeErrors(v.errors)}`);
  }
  const invalid = { ...log, capture: readJson(path.join(CONTRACTS_ROOT, 'capture', 'fixtures', 'invalid', 'missing-outcome.json')) };
  assert.equal(v(invalid), false, 'an invalid capture record was accepted');
  const wrongVersion = { ...log, capture: { ...record, schemaVersion: 2 } };
  assert.equal(v(wrongVersion), false, 'a capture record of schemaVersion 2 was accepted');
  assert.ok(v.errors.some((e) => e.instancePath === '/capture/schemaVersion'), describeErrors(v.errors));
  assert.ok(v({ ...log, capture: null }), `capture null: ${describeErrors(v.errors)}`);
});

test('a run-time finding editor_unavailable passes in the log and the run record (FR-071); another ruleId fails', () => {
  const log = fixture('valid', 'execution-log', 'entry-state-failed.json');
  const finding = { ...log.findings[0], ruleId: 'editor_unavailable', path: '/segments/0',
    value: { name: 'editor_unavailable', message: 'editor_unavailable' } };
  const vLog = validator('execution-log');
  assert.ok(vLog({ ...log, findings: [finding] }), `log: ${describeErrors(vLog.errors)}`);
  assert.equal(vLog({ ...log, findings: [{ ...finding, ruleId: 'editor_missing' }] }), false, 'ruleId editor_missing was accepted');
  const record = fixture('valid', 'run-record', 'completed.json');
  const vRecord = validator('run-record');
  assert.ok(vRecord({ ...record, findings: [finding] }), `run record: ${describeErrors(vRecord.errors)}`);
  assert.equal(vRecord({ ...record, findings: [{ ...finding, ruleId: 'editor_missing' }] }), false,
    'run record ruleId editor_missing was accepted');
});

test('a log and a run record carry the warning narration_does_not_fit (krate-demo-phase14 FR-022); another name fails', () => {
  for (const [name, file] of [['execution-log', 'narration-file.json'], ['run-record', 'warning-narration-does-not-fit.json']]) {
    const v = validator(name);
    const value = fixture('valid', name, file);
    assert.deepEqual(value.warnings.map((w) => w.name), ['narration_does_not_fit'], `${name}/${file}`);
    assert.ok(v(value), `${name}/${file}: ${describeErrors(v.errors)}`);
    const other = clone(value);
    other.warnings[0].name = 'narration_too_long';
    assert.equal(v(other), false, `${name}: the warning name narration_too_long was accepted`);
    assert.ok(hasExpectedError(v.errors, { instancePath: '/warnings/0/name' }), describeErrors(v.errors));
  }
});

test('a logged MIDI entry has the members and the range of its own type (krate-demo-phase25 FR-048)', () => {
  const v = validator('execution-log');
  const base = fixture('valid', 'execution-log', 'midi-controllers.json');
  assert.deepEqual(base.actions[0].midi.map((e) => e.type),
    ['noteOn', 'pitchBend', 'controlChange', 'channelPressure', 'programChange', 'noteOff']);
  const accepts = (i, members) => {
    const log = clone(base);
    Object.assign(log.actions[0].midi[i], members);
    return v(clone(log)); // the round trip drops a member set to undefined
  };
  // Each row: the entry, members it still passes with, and members it is refused with, one at a time.
  for (const [i, passes, refused] of [
    [0, [{ note: 127 }], [{ value: 1 }, { controller: 64 }, { program: 5 }, { type: 'pitchBend' }]],
    [1, [{ value: 0 }, { value: 16383 }],
      [{ value: 16384 }, { value: -1 }, { value: 0.5 }, { value: undefined }, { controller: 64 }, { note: 60 }]],
    [2, [{ value: 0 }, { controller: 0 }, { controller: 127 }],
      [{ value: 128 }, { controller: 128 }, { controller: undefined }, { value: undefined }, { program: 5 }]],
    [3, [{ value: 127 }], [{ value: 128 }, { value: undefined }, { controller: 64 }, { note: 60 }]],
    // The upper limit of a program is the count of the plugin, which no schema knows (FR-005, FR-016).
    [4, [{ program: 0 }, { program: 127 }, { program: 128 }, { program: 16384 }],
      [{ program: -1 }, { program: 0.5 }, { program: undefined }, { value: 5 }, { controller: 64 }]],
  ]) {
    for (const members of passes) assert.ok(accepts(i, members), `entry ${String(i)}: ${describeErrors(v.errors)}`);
    for (const members of [...refused, { channel: 16 }, { channel: undefined }, { sample: undefined },
      { absoluteSample: undefined }, { type: 'sysex' }]) {
      assert.equal(accepts(i, members), false, `entry ${String(i)} was accepted with ${Object.keys(members).join()} changed`);
    }
  }
});

// ---- Phase 12: presentation (specs/krate-demo-phase12/plan.md sections 3.13, 4.5; SC-020) ---------------------------

const NEW_WARNINGS = ['presentation_changed_unexpectedly', 'presentation_schema_differs', 'presentation_reset_failed',
  'presentation_events_dropped'];

/** `node` with every local `$ref` of `root` replaced by what it names. */
function inlined(node, root) {
  if (Array.isArray(node)) return node.map((n) => inlined(n, root));
  if (node === null || typeof node !== 'object') return node;
  if (typeof node.$ref === 'string' && node.$ref.startsWith('#/$defs/')) {
    return inlined(root.$defs[node.$ref.slice('#/$defs/'.length)], root);
  }
  return Object.fromEntries(Object.entries(node).map(([key, value]) => [key, inlined(value, root)]));
}

test('a log with the eight steps, the three states, live.presentation, a finding with presentation and a reset passes', () => {
  const v = validator('execution-log');
  const log = fixture('valid', 'execution-log', 'presentation.json');
  assert.deepEqual(log.presentation.steps.map((s) => s.name), ['open_editor', 'discover_schema', 'query_state',
    'clear_highlights', 'close_popups', 'select_page', 'set_panels', 'verify']);
  assert.deepEqual(Object.keys(log.presentation), ['schema', 'steps', 'capturedState', 'verifiedState', 'restoredState']);
  assert.equal(log.actions.filter((a) => a.live?.presentation !== undefined).length, 2);
  assert.equal(log.findings[0].presentation.errorCode, 'action_execution_failed');
  assert.equal(log.cleanup.presentationReset.result, 'ok');
  assert.ok(v(log), describeErrors(v.errors));

  // Every member but `steps` may be absent: a state that was never queried is not there (FR-037).
  const steps = log.presentation.steps
    .map(({ name }) => ({ name, result: name === 'open_editor' ? 'ok' : 'not_supported', at: null }));
  assert.ok(v({ ...log, presentation: { steps } }), describeErrors(v.errors));
  assert.equal(v({ ...log, presentation: { schema: log.presentation.schema } }), false, 'presentation without steps was accepted');
  assert.ok(hasExpectedError(v.errors, { instancePath: '/presentation', missingProperty: 'steps' }), describeErrors(v.errors));

  // The unknown member is what refuses presentation-unknown-member.json, not the order of the others.
  const unknown = fixture('invalid', 'execution-log', 'presentation-unknown-member.json');
  delete unknown.presentation.note;
  assert.notDeepEqual(Object.keys(unknown.presentation), Object.keys(log.presentation));
  assert.ok(v(unknown), describeErrors(v.errors));
});

test('the new members are closed: an element state, an error code or a member outside the contract fails', () => {
  const v = validator('execution-log');
  const base = fixture('valid', 'execution-log', 'presentation.json');
  const refused = (what, expected, change) => {
    const log = clone(base);
    change(log);
    assert.equal(v(log), false, `${what} was accepted`);
    assert.ok(hasExpectedError(v.errors, expected), `${what}: ${describeErrors(v.errors)}`);
  };
  const live = '/actions/2/live/presentation';
  refused('live.presentation without operationId', { instancePath: live, missingProperty: 'operationId' },
    (l) => { delete l.actions[2].live.presentation.operationId; });
  refused('live.presentation without status', { instancePath: live, missingProperty: 'status' },
    (l) => { delete l.actions[2].live.presentation.status; });
  refused('a checked state with a position', { instancePath: `${live}/checkedState/page.filter`, additionalProperty: 'x' },
    (l) => { l.actions[2].live.presentation.checkedState['page.filter'].x = 12; });
  refused('a checked state of no element ID', { instancePath: `${live}/checkedState` },
    (l) => { l.actions[2].live.presentation.checkedState['Page 1'] = {}; });
  refused('an unknown contract code', { instancePath: '/actions/3/live/presentation/error/code' },
    (l) => { l.actions[3].live.presentation.error.code = 'paint_failed'; });
  refused('a finding without errorCode', { instancePath: '/findings/0/presentation', missingProperty: 'errorCode' },
    (l) => { delete l.findings[0].presentation.errorCode; });
  refused('a step result outside the list', { instancePath: '/presentation/steps/0/result' },
    (l) => { l.presentation.steps[0].result = 'skipped'; });
  refused('an expansion that is no boolean', { instancePath: '/presentation/verifiedState/expanded/main.mod_panel' },
    (l) => { l.presentation.verifiedState.expanded['main.mod_panel'] = 1; });
});

test('presentationReset is not_applicable or a cleanup step in the log and the run record; the bare string ok fails', () => {
  const vLog = validator('execution-log');
  const vRecord = validator('run-record');
  const log = fixture('valid', 'execution-log', 'completed.json');
  const record = fixture('valid', 'run-record', 'presentation.json');
  const check = (presentationReset, ok) => {
    const cleanup = { ...log.cleanup, presentationReset };
    const what = JSON.stringify(presentationReset);
    assert.equal(vLog({ ...log, cleanup }), ok, `log ${what}: ${describeErrors(vLog.errors)}`);
    const withCleanup = clone(record);
    withCleanup.hostSessions[0].cleanup = cleanup;
    assert.equal(vRecord(withCleanup), ok, `run record ${what}: ${describeErrors(vRecord.errors)}`);
  };
  const at = '2026-12-19T10:01:29.250Z';
  check('not_applicable', true);
  check({ result: 'ok', at }, true);
  check({ result: 'failed', at, detail: 'main.mod_panel: expanded is true' }, true);
  check({ result: 'skipped', at: null }, true);
  check('ok', false);
  check({ result: 'done', at }, false);
});

test('a log and a run record carry each of the four presentation warnings (PD12); another name fails', () => {
  for (const name of ['execution-log', 'run-record']) {
    const v = validator(name);
    const value = fixture('valid', name, 'presentation.json');
    for (const warning of NEW_WARNINGS) {
      const warnings = [{ name: warning, message: 'main.mod_panel', segmentId: 'intro' }];
      assert.ok(v({ ...value, warnings }), `${name} ${warning}: ${describeErrors(v.errors)}`);
    }
    assert.equal(v({ ...value, warnings: [{ name: 'presentation_changed', message: 'x', segmentId: null }] }), false,
      `${name}: the warning name presentation_changed was accepted`);
  }
});

test('the run record\'s finding and warning are the execution log\'s', () => {
  setup();
  const log = schemas.get('execution-log');
  const record = schemas.get('run-record');
  for (const def of ['runTimeFinding', 'warning']) {
    assert.deepEqual(inlined(record.$defs[def], record), inlined(log.$defs[def], log), def);
  }
});

test('the copies of the presentation contract\'s definitions are equal to it', () => {
  setup();
  const log = schemas.get('execution-log');
  const contract = readJson(path.join(CONTRACTS_ROOT, 'presentation', 'common.schema.json'));
  for (const [copy, original] of [['elementId', 'elementId'], ['elementState', 'elementState'], ['contractError', 'error'],
    ['errorCode', 'errorCode'], ['contractSegmentId', 'segmentId'], ['operationId', 'operationId'],
    ['schemaRevision', 'schemaRevision'], ['schemaGeneration', 'schemaGeneration']]) {
    assert.ok(log.$defs[copy], `execution-log: $defs/${copy} is missing`);
    assert.deepEqual(inlined(log.$defs[copy], log), inlined(contract.$defs[original], contract), copy);
  }
  assert.deepEqual(log.$defs.actionPresentation.properties.status, contract.$defs.operationStatus);
});

// ---- Phase 23: the measuring of elements (specs/krate-demo-phase23/spec.md FR-028 to FR-030; plan.md section 4) -----

test('measuring is optional and holds times only: a place or any other member inside it fails (FR-030)', () => {
  const v = validator('execution-log');
  const base = fixture('valid', 'execution-log', 'measuring.json');
  assert.equal(fixture('valid', 'execution-log', 'completed.json').measuring, undefined);
  assert.deepEqual(base.measuring.areas.map((a) => a.afterAction), [null, 2]);
  assert.ok(v(base), describeErrors(v.errors));
  const refused = (what, expected, change) => {
    const log = clone(base);
    change(log.measuring);
    assert.equal(v(log), false, `${what} was accepted`);
    assert.ok(hasExpectedError(v.errors, expected), `${what}: ${describeErrors(v.errors)}`);
  };
  for (const member of ['x', 'y', 'width', 'height', 'note']) {
    refused(`measuring.${member}`, { instancePath: '/measuring', additionalProperty: member },
      (m) => { m[member] = 12; });
    refused(`an area's ${member}`, { instancePath: '/measuring/areas/1', additionalProperty: member },
      (m) => { m.areas[1][member] = 12; });
  }
  for (const member of ['fixedMs', 'areas']) {
    refused(`measuring without ${member}`, { instancePath: '/measuring', missingProperty: member },
      (m) => { Reflect.deleteProperty(m, member); });
  }
  for (const member of ['elementId', 'afterAction', 'ms']) {
    refused(`an area without ${member}`, { instancePath: '/measuring/areas/0', missingProperty: member },
      (m) => { Reflect.deleteProperty(m.areas[0], member); });
  }
  refused('a negative fixedMs', { instancePath: '/measuring/fixedMs' }, (m) => { m.fixedMs = -1; });
  refused('a negative ms', { instancePath: '/measuring/areas/0/ms' }, (m) => { m.areas[0].ms = -1; });
  refused('an afterAction of -1', { instancePath: '/measuring/areas/0/afterAction' }, (m) => { m.areas[0].afterAction = -1; });
  refused('no element ID', { instancePath: '/measuring/areas/0/elementId' }, (m) => { m.areas[0].elementId = 'Page 1'; });
  // As many as contracts/assembly/element-areas.schema.json holds: a take without a needed area is not measured.
  refused('no areas', { instancePath: '/measuring/areas' }, (m) => { m.areas = []; });
  refused('17 areas', { instancePath: '/measuring/areas' },
    (m) => { m.areas = Array.from({ length: 17 }, () => m.areas[0]); });
});

test('element_not_measured is a reason of capture_failed only, in the log and the run record (FR-028)', () => {
  for (const name of ['execution-log', 'run-record']) {
    const v = validator(name);
    const value = fixture('valid', name, 'element-not-measured.json');
    assert.deepEqual([value.category, value.reason], ['capture_failed', 'element_not_measured'], name);
    assert.ok(v(value), `${name}: ${describeErrors(v.errors)}`);
    for (const category of ['precondition_failed', 'host_failed', 'editor_unavailable', 'action_failed', null]) {
      assert.equal(v({ ...value, category }), false, `${name}: ${String(category)} with element_not_measured was accepted`);
      assert.ok(hasExpectedError(v.errors, { instancePath: '/reason' }), describeErrors(v.errors));
    }
  }
});

test('the run record and the run event list the same four forgotten kinds', () => {
  setup();
  const kinds = ['execution-log', 'screen-recording', 'plugin-audio', 'element-areas'];
  assert.deepEqual(schemas.get('run-record').properties.forgotten.items.properties.kind.enum, kinds);
  assert.deepEqual(schemas.get('run-event').$defs.forgotten.properties.kind.enum, kinds);
  for (const [name, file] of [['run-record', 'element-not-measured.json'], ['run-event', 'gate_passed-element-areas.json']]) {
    assert.deepEqual(fixture('valid', name, file).forgotten.map((f) => f.kind), kinds, `${name}/${file}`);
  }
});

test('the execution log has no hostSession member and requires hostSessionNumber', () => {
  const v = validator('execution-log');
  const log = fixture('valid', 'execution-log', 'completed.json');
  assert.equal(v({ ...log, hostSession: { number: 1 } }), false, 'a hostSession member was accepted');
  const without = clone(log);
  delete without.hostSessionNumber;
  assert.equal(v(without), false, 'a log without hostSessionNumber was accepted');
  assert.ok(hasExpectedError(v.errors, { instancePath: '', missingProperty: 'hostSessionNumber' }), describeErrors(v.errors));
});

test('the run record embeds the Phase 5 host-session record by $ref: a valid record passes, an invalid one fails', () => {
  const v = validator('run-record');
  const sessionDir = path.join(CONTRACTS_ROOT, 'host-session', 'fixtures');
  const record = fixture('valid', 'run-record', 'completed.json');
  assert.deepEqual(record.hostSessions[0].record, readJson(path.join(sessionDir, 'valid', 'stopped-ok.json')),
    'valid/run-record/completed.json hostSessions[0].record is contracts/host-session/fixtures/valid/stopped-ok.json');
  for (const file of fs.readdirSync(path.join(sessionDir, 'valid')).filter((f) => !f.startsWith('marker-'))) {
    const embedded = clone(record);
    embedded.hostSessions[0].record = readJson(path.join(sessionDir, 'valid', file));
    assert.ok(v(embedded), `host-session/fixtures/valid/${file} embedded: ${describeErrors(v.errors)}`);
  }
  const invalid = clone(record);
  invalid.hostSessions[0].record = readJson(path.join(sessionDir, 'invalid', 'outcome-aborted.json'));
  assert.equal(v(invalid), false, 'an invalid host-session record was accepted');
  assert.ok(v.errors.some((e) => e.instancePath === '/hostSessions/0/record/outcome'), describeErrors(v.errors));
  const nullRecord = clone(record);
  nullRecord.hostSessions[0].record = null;
  assert.ok(v(nullRecord), `record null: ${describeErrors(v.errors)}`);
});

test('a run record with precondition_failed / demo_file_changed passes; one with reason disk_full fails', () => {
  const v = validator('run-record');
  const record = fixture('valid', 'run-record', 'precondition-demo-file-changed.json');
  assert.equal(record.category, 'precondition_failed');
  assert.equal(record.reason, 'demo_file_changed');
  assert.ok(v(record), describeErrors(v.errors));
  assert.equal(v({ ...record, reason: 'disk_full' }), false, 'reason disk_full was accepted');
  assert.ok(v.errors.some((e) => e.instancePath === '/reason'), describeErrors(v.errors));
  // A reason is carried exactly by the four categories that have one (DS6).
  assert.equal(v({ ...record, reason: null }), false, 'precondition_failed without a reason was accepted');
  assert.equal(v({ ...record, category: 'action_failed' }), false, 'action_failed with a reason was accepted');
  assert.ok(v({ ...record, category: 'action_failed', reason: null }), describeErrors(v.errors));
  assert.ok(v({ ...record, category: 'host_failed', reason: 'hung' }), describeErrors(v.errors));
  assert.ok(v({ ...record, category: 'editor_unavailable', reason: 'open' }), describeErrors(v.errors));
  assert.ok(v({ ...record, category: 'capture_failed', reason: 'frames_dropped' }), describeErrors(v.errors));
  assert.equal(v({ ...record, category: 'capture_failed', reason: 'recorder_unavailable' }), false,
    'capture_failed with a configuration reason was accepted');
});

test('the capture_failed reasons are FailureCategory minus the six configuration names, host_failed and aborted, plus element_not_measured', () => {
  setup();
  const source = fs.readFileSync(path.join(PACKAGE_DIR, 'src', 'capture', 'types.ts'), 'utf8');
  const declaration = /export type FailureCategory =([^;]+);/.exec(source);
  assert.ok(declaration, 'src/capture/types.ts declares FailureCategory');
  const all = [...declaration[1].matchAll(/'([a-z_]+)'/g)].map((m) => m[1]);
  assert.equal(all.length, 26, 'FailureCategory has 26 names');
  const expected = all.filter((c) => !CONFIGURATION_CATEGORIES.includes(c) && c !== 'host_failed' && c !== 'aborted');
  assert.equal(expected.length, 18);
  // The engine's own reason (specs/krate-demo-phase23/spec.md FR-028): the capture record does not know it.
  assert.ok(!all.includes('element_not_measured'));
  expected.push('element_not_measured');
  for (const name of ['run-record', 'execution-log']) {
    const branch = schemas.get(name).$defs.categoryReason.oneOf
      .find((b) => b.properties.category.const === 'capture_failed');
    assert.ok(branch, `${name}: categoryReason has a capture_failed branch`);
    assert.deepEqual(branch.properties.reason.enum, expected, `${name}: capture_failed reasons`);
  }
  // The preconditions' configuration reasons are the same six names.
  const precondition = schemas.get('run-record').$defs.categoryReason.oneOf
    .find((b) => b.properties.category.const === 'precondition_failed');
  assert.deepEqual(precondition.properties.reason.enum.slice(-6), CONFIGURATION_CATEGORIES);
});

test('the run record\'s and the execution log\'s categoryReason $defs are deep-equal', () => {
  setup();
  assert.deepEqual(schemas.get('execution-log').$defs.categoryReason, schemas.get('run-record').$defs.categoryReason);
});

test('the run record\'s hostSessions[].cleanup is the execution log\'s cleanup: optional, closed, seven steps (FR-042)', () => {
  setup();
  const record = schemas.get('run-record');
  const log = schemas.get('execution-log');
  assert.deepEqual(record.$defs.cleanup, log.properties.cleanup);
  assert.deepEqual(log.properties.cleanup.required, ['scheduleCleared', 'notesReleased', 'captureStopped',
    'processStopped', 'editorClosed', 'stateReset', 'presentationReset']);
  assert.deepEqual(record.$defs.cleanupStep, log.$defs.cleanupStep);
  const v = validator('run-record');
  const base = fixture('valid', 'run-record', 'completed.json');
  assert.ok(v(base), describeErrors(v.errors)); // a record written before the member existed
  const { cleanup } = fixture('valid', 'execution-log', 'completed.json');
  const withCleanup = clone(base);
  withCleanup.hostSessions[0].cleanup = cleanup;
  assert.ok(v(withCleanup), describeErrors(v.errors));
  const partial = clone(withCleanup);
  delete partial.hostSessions[0].cleanup.stateReset;
  assert.equal(v(partial), false, 'a cleanup without stateReset was accepted');
  assert.ok(v.errors.some((e) => e.instancePath === '/hostSessions/0/cleanup' && e.params.missingProperty === 'stateReset'),
    describeErrors(v.errors));
});

test('audibleWindowMs -1, 1.5 and "250" fail at /audibleWindowMs (SC-026); 0 and 600 pass', () => {
  const v = validator('run-configuration');
  const base = fixture('valid', 'run-configuration', 'full.json');
  for (const value of [-1, 1.5, '250']) {
    assert.equal(v({ ...base, audibleWindowMs: value }), false, `audibleWindowMs ${JSON.stringify(value)} was accepted`);
    assert.ok(v.errors.length > 0 && v.errors.every((e) => e.instancePath === '/audibleWindowMs'), describeErrors(v.errors));
  }
  for (const value of [0, 600]) assert.ok(v({ ...base, audibleWindowMs: value }), describeErrors(v.errors));
});

test('an action that did not run has no start (if/then on status)', () => {
  const v = validator('execution-log');
  const log = fixture('valid', 'execution-log', 'entry-state-failed.json');
  const notRun = log.actions.findIndex((a) => a.status === 'not_run');
  assert.ok(notRun >= 0, 'entry-state-failed.json lists a not_run action');
  assert.equal(log.actions[notRun].started, null);
  const started = clone(log);
  started.actions[notRun].started = { wallTime: '2026-12-19T10:00:00.000Z', sample: 0, absoluteSample: null };
  assert.equal(v(started), false, 'a not_run action with a start was accepted');
  assert.ok(v.errors.some((e) => e.instancePath === `/actions/${String(notRun)}/started`), describeErrors(v.errors));
});
