// The plugin metadata catalog's contracts (Krate Demo Phase 6, T010): the snapshot, the authoring view and the sidecar
// (specs/krate-demo-phase6/spec.md FR-001 to FR-013; SC-003, SC-005, SC-007, SC-010, SC-011 schema halves; plan
// specs/krate-demo-phase6/plan.md section 3.3 and section 7.1 row 1; PD11, PD12, PD16).
// Every valid fixture passes. Every invalid case is a row of MUTATIONS: JSON-pointer edits applied to a copy of a valid
// fixture, and the `{keyword, instancePath}` pair(s) the row names must be among Ajv's errors. VALID_VARIANTS are
// edits that must still pass.
// Run, no network: npm run test:contracts (from apps/krate-demo).
// Built-ins only (node:test, node:assert/strict, node:fs, node:path, node:module) and the package's own Ajv.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const CONTRACT_DIR = import.meta.dirname;
const VALID_DIR = path.join(CONTRACT_DIR, 'fixtures', 'valid');

// Ajv from the orchestrator package, as contracts/project/project-contract.test.mjs does: a bare 'ajv' from this
// directory would resolve apps/krate-demo/contracts/node_modules first, the Presentation wire tests' copy.
const requireFromPackage = createRequire(new URL('../../package.json', import.meta.url));
const ajvModule = requireFromPackage('ajv/dist/2020.js');
const Ajv2020 = ajvModule.default ?? ajvModule;

const SNAPSHOT_ID = 'urn:krate-demo:plugin-metadata:v1';
const AUTHORING_ID = 'urn:krate-demo:plugin-metadata:v1:authoring-view';
const SIDECAR_ID = 'urn:krate-demo:plugin-sidecar:v1';

const SCHEMAS = [
  { file: path.join(CONTRACT_DIR, '..', 'presentation', 'common.schema.json'), id: 'urn:krate-demo:presentation:v1:common' },
  { file: path.join(CONTRACT_DIR, '..', 'midi-pattern', 'midi-pattern.schema.json'), id: 'urn:krate-demo:midi-pattern:v1' },
  { file: path.join(CONTRACT_DIR, 'authoring-view.schema.json'), id: AUTHORING_ID },
  { file: path.join(CONTRACT_DIR, 'plugin-metadata.schema.json'), id: SNAPSHOT_ID },
  { file: path.join(CONTRACT_DIR, 'sidecar.schema.json'), id: SIDECAR_ID },
];

// What the snapshot's optional `presentation` refs (Phase 12 FR-018): the plugin's own two answers.
const PRESENTATION_SCHEMA_FILES = ['element', 'get-presentation-capabilities', 'get-presentation-schema']
  .map((stem) => path.join(CONTRACT_DIR, '..', 'presentation', `${stem}.schema.json`));

// `snapshot` was written before Phase 12 and has no `presentation` and no `midi`; it must stay valid as it is.
const FIXTURES = {
  snapshot: { file: 'snapshot.json', id: SNAPSHOT_ID },
  snapshotWithPresentation: { file: 'snapshot-with-presentation.json', id: SNAPSHOT_ID },
  snapshotWithMidi: { file: 'snapshot-with-midi.json', id: SNAPSHOT_ID },
  authoring: { file: 'authoring-view.json', id: AUTHORING_ID },
  sidecar: { file: 'sidecar.json', id: SIDECAR_ID },
};

function readJson(file) {
  return JSON.parse(fs.readFileSync(file, 'utf8'));
}

function fixture(name) {
  return readJson(path.join(VALID_DIR, FIXTURES[name].file));
}

function describeErrors(errors) {
  return JSON.stringify((errors ?? []).map((e) => [e.keyword, e.instancePath]));
}

/** RFC 6901 tokens of a JSON pointer. */
function tokensOf(pointer) {
  assert.ok(pointer.startsWith('/'), `pointer ${pointer} must start with /`);
  return pointer.slice(1).split('/').map((t) => t.replaceAll('~1', '/').replaceAll('~0', '~'));
}

/** Sets (or, with `remove`, deletes) the member a pointer names; every parent must exist. */
function applyEdit(doc, { pointer, value, remove }) {
  const tokens = tokensOf(pointer);
  const last = tokens.pop();
  let parent = doc;
  for (const t of tokens) {
    assert.ok(parent !== null && typeof parent === 'object' && t in parent, `pointer ${pointer}: no member ${t}`);
    parent = parent[t];
  }
  if (remove === true) {
    assert.ok(last in parent, `pointer ${pointer}: nothing to remove`);
    if (Array.isArray(parent)) parent.splice(Number(last), 1);
    else Reflect.deleteProperty(parent, last);
  } else {
    parent[last] = value;
  }
  return doc;
}

/** The edits of a row: its own `pointer` edit, then any `also` edits. */
function editsOf(row) {
  const own = row.pointer === undefined ? [] : [{ pointer: row.pointer, value: row.value, remove: row.remove }];
  return [...own, ...(row.also ?? [])];
}

function mutated(row) {
  const doc = fixture(row.fixture);
  for (const edit of editsOf(row)) applyEdit(doc, edit);
  return doc;
}

/** The pairs a row expects: `expect` when given, else its one `{keyword, instancePath}`. */
function expectedPairs(row) {
  return row.expect ?? [[row.keyword, row.instancePath]];
}

// A string of `n` code points, each outside the Basic Multilingual Plane (two UTF-16 units): Ajv must count 64, not 128.
const emoji = (n) => '\u{1F3B9}'.repeat(n);

// The bases each level of SC-003 is planted at (authoring-view fixture): the top level, a parameter, a value of the
// stepped parameter, a page, a preset and a pattern.
const PARAMETER = '/parameters/0';
const STEPPED = '/parameters/1';
const VALUE = `${STEPPED}/values/0`;
const LEVELS = [
  { level: 'top level', base: '' },
  { level: 'parameter', base: PARAMETER },
  { level: 'value', base: VALUE },
  { level: 'page', base: '/pages/0' },
  { level: 'preset', base: '/presets/0' },
  { level: 'pattern', base: '/patterns/0' },
];
const PLANTS = [
  ['vstId', 3], ['index', 2], ['x', 12], ['y', 40], ['width', 80], ['height', 20],
  ['rect', { x: 12, y: 40, width: 80, height: 20 }], ['path', 'C:\\presets\\one.vstpreset'], ['file', 'one.vstpreset'],
];

/** SC-003's plant table (FR-002, FR-013; PD16 for a value's `index` and `id`). */
function plantRows() {
  const rows = [];
  for (const { level, base } of LEVELS) {
    for (const [member, value] of PLANTS) {
      if (level === 'value' && member === 'index') continue; // a value's `index` is its step number (PD16), below
      rows.push({ name: `authoring view: ${member} planted at the ${level}`, fixture: 'authoring',
        pointer: `${base}/${member}`, value, keyword: 'additionalProperties', instancePath: base });
    }
    // `id` as an integer: a type error where the level has an `id`, an extra member where it has none.
    const hasId = level !== 'top level' && level !== 'value';
    rows.push({ name: `authoring view: an integer id at the ${level}`, fixture: 'authoring', pointer: `${base}/id`,
      value: 7, keyword: hasId ? 'type' : 'additionalProperties', instancePath: hasId ? `${base}/id` : base });
  }
  rows.push({ name: 'authoring view: a value index as a string (PD16)', fixture: 'authoring',
    pointer: `${VALUE}/index`, value: '2', keyword: 'type', instancePath: `${VALUE}/index` });
  return rows;
}

// The parameter-level rows, run against the authoring view and against the snapshot's copy of it (SC-005, FR-013).
function parameterRows(fixtureName, prefix) {
  const p = `${prefix}${PARAMETER}`;
  const s = `${prefix}${STEPPED}`;
  return [
    { name: 'unknown type', pointer: `${p}/type`, value: 'stepped', keyword: 'enum', instancePath: `${p}/type` },
    { name: 'missing displayUnit', pointer: `${p}/displayUnit`, remove: true, keyword: 'required', instancePath: p },
    { name: 'missing displayFormat', pointer: `${p}/displayFormat`, remove: true, keyword: 'required', instancePath: p },
    { name: 'missing normalizedRange', pointer: `${p}/normalizedRange`, remove: true, keyword: 'required', instancePath: p },
    { name: 'normalizedRange [0, 2]', pointer: `${p}/normalizedRange`, value: [0, 2], keyword: 'const',
      instancePath: `${p}/normalizedRange/1` },
    { name: 'a stepped parameter (stepCount <= 256) without values', pointer: `${s}/values`, remove: true,
      keyword: 'required', instancePath: s },
    { name: 'a stepped parameter without stepCount', pointer: `${s}/stepCount`, remove: true, keyword: 'required',
      instancePath: s },
    { name: 'a 513-code-point description', pointer: `${p}/description`, value: 'd'.repeat(513), keyword: 'maxLength',
      instancePath: `${p}/description` },
    { name: 'a 65-emoji name (code points, PD12)', pointer: `${p}/name`, value: emoji(65), keyword: 'maxLength',
      instancePath: `${p}/name` },
  ].map((row) => ({ ...row, name: `${fixtureName}: ${row.name}`, fixture: fixtureName }));
}

// DS1's refusals, one ID each (FR-013, SC-011). The 129-character ID is made of valid segments, so the one keyword that
// refuses it is elementId's `maxLength` 128 (contracts/presentation/common.schema.json:7); every other refusal is the
// pattern's.
const ID_REFUSALS = [
  ['nine segments', 'a.b.c.d.e.f.g.h.i', 'pattern'],
  ['129 characters', `${'k'.repeat(40)}.${'m'.repeat(40)}.${'n'.repeat(40)}.${'p'.repeat(6)}`, 'maxLength'],
  ['a 49-character segment', `area.${'q'.repeat(49)}`, 'pattern'],
  ['a double underscore', 'a__b', 'pattern'],
  ['a trailing underscore', 'a_', 'pattern'],
  ['an upper-case letter', 'Main', 'pattern'],
  ['three digits', 'knob_117', 'pattern'],
  ['an [xywh] digit token', 'x12_y40', 'pattern'],
  ['an [xywh] digit segment', 'harmonic.h2', 'pattern'],
  ['two all-digit tokens', 'at_80_40', 'pattern'],
  ['a hex-like segment', 'decade1', 'pattern'],
];
const ID_ACCEPTED = ['osc2', 'env_12_mode'];

const ID_SITES = [
  { fixture: 'sidecar', pointer: '/parameters/0/id' },
  { fixture: 'snapshot', pointer: '/authoring/parameters/0/id' },
];

function idRows() {
  const rows = [];
  for (const site of ID_SITES) {
    for (const [what, id, keyword] of ID_REFUSALS) {
      rows.push({ name: `${site.fixture}: ID ${what} (${id.length > 24 ? `${id.slice(0, 20)}...` : id})`,
        fixture: site.fixture, pointer: site.pointer, value: id, keyword, instancePath: site.pointer });
    }
  }
  return rows;
}

// The pronunciation list (Phase 14 FR-038): one definition in the authoring view, used by all three schemas. Each site
// is refused at the same limits, and each reads without the member.
const PRONUNCIATION_SITES = [
  { fixture: 'sidecar', pointer: '/pronunciation' },
  { fixture: 'authoring', pointer: '/pronunciation' },
  { fixture: 'snapshot', pointer: '/authoring/pronunciation' },
];
const pronunciationEntries = (n) => Array.from({ length: n }, (_, i) => ({ term: `term ${i}`, sayAs: 'spoken' }));

function pronunciationRows() {
  return PRONUNCIATION_SITES.flatMap(({ fixture: name, pointer }) => {
    const first = `${pointer}/0`;
    return [
      { name: 'a term of 65 characters', pointer: `${first}/term`, value: 't'.repeat(65), keyword: 'maxLength',
        instancePath: `${first}/term` },
      { name: 'an empty term', pointer: `${first}/term`, value: '', keyword: 'minLength', instancePath: `${first}/term` },
      { name: 'a sayAs of 129 characters', pointer: `${first}/sayAs`, value: 's'.repeat(129), keyword: 'maxLength',
        instancePath: `${first}/sayAs` },
      { name: 'a list of 257 entries', pointer, value: pronunciationEntries(257), keyword: 'maxItems',
        instancePath: pointer },
      { name: 'an entry without sayAs', pointer: `${first}/sayAs`, remove: true, keyword: 'required', instancePath: first },
      { name: 'an entry naming a voice', pointer: `${first}/voice`, value: 'any', keyword: 'additionalProperties',
        instancePath: first },
    ].map((row) => ({ ...row, name: `${name} pronunciation: ${row.name}`, fixture: name }));
  });
}

// The covering relation (Phase 18 FR-010): one definition in the authoring view, used by all three schemas. No fixture
// has the member, so each row plants a whole list.
const COVERED_SITES = [
  { fixture: 'sidecar', pointer: '/coveredElements' },
  { fixture: 'authoring', pointer: '/coveredElements' },
  { fixture: 'snapshot', pointer: '/authoring/coveredElements' },
];
const COVERED_ENTRY = { panelId: 'env.envelope_panel', elementIds: ['osc.wave_popup'] };
const coveredEntries = (n) => Array.from({ length: n }, (_, i) => ({ ...COVERED_ENTRY, panelId: `env.panel_${i}` }));
const coveredIds = (n) => Array.from({ length: n }, (_, i) => `osc.control_${i}`);

function coveredElementsRows() {
  return COVERED_SITES.flatMap(({ fixture: name, pointer }) => {
    const first = `${pointer}/0`;
    return [
      { name: 'an entry without panelId', value: [{ elementIds: COVERED_ENTRY.elementIds }], keyword: 'required',
        instancePath: first },
      { name: 'an entry without elementIds', value: [{ panelId: COVERED_ENTRY.panelId }], keyword: 'required',
        instancePath: first },
      { name: 'an entry with no element', value: [{ ...COVERED_ENTRY, elementIds: [] }], keyword: 'minItems',
        instancePath: `${first}/elementIds` },
      { name: 'a panelId in the wrong form', value: [{ ...COVERED_ENTRY, panelId: 'Env' }], keyword: 'pattern',
        instancePath: `${first}/panelId` },
      { name: 'an element in the wrong form', value: [{ ...COVERED_ENTRY, elementIds: ['x12_y40'] }], keyword: 'pattern',
        instancePath: `${first}/elementIds/0` },
      { name: 'an entry with a rectangle', value: [{ ...COVERED_ENTRY, rect: { x: 12, y: 40, width: 80, height: 20 } }],
        keyword: 'additionalProperties', instancePath: first },
      { name: 'a list of 65 entries', value: coveredEntries(65), keyword: 'maxItems', instancePath: pointer },
      { name: 'an entry of 65 elements', value: [{ ...COVERED_ENTRY, elementIds: coveredIds(65) }], keyword: 'maxItems',
        instancePath: `${first}/elementIds` },
    ].map((row) => ({ ...row, name: `${name} coveredElements: ${row.name}`, fixture: name, pointer }));
  });
}

// The snapshot's `presentation` (Phase 12 FR-018, SC-009): both answers, closed at every level.
const PRESENTATION_ROWS = [
  { name: 'no capabilities', pointer: '/presentation/capabilities', remove: true, keyword: 'required',
    instancePath: '/presentation' },
  { name: 'no schema', pointer: '/presentation/schema', remove: true, keyword: 'required',
    instancePath: '/presentation' },
  { name: 'a third member', pointer: '/presentation/state', value: {}, keyword: 'additionalProperties',
    instancePath: '/presentation' },
  { name: 'capabilities without maxHighlights', pointer: '/presentation/capabilities/maxHighlights', remove: true,
    keyword: 'required', instancePath: '/presentation/capabilities' },
  { name: 'a schema without elements', pointer: '/presentation/schema/elements', remove: true, keyword: 'required',
    instancePath: '/presentation/schema' },
  { name: 'an element with a coordinate', pointer: '/presentation/schema/elements/0/x', value: 12,
    keyword: 'additionalProperties', instancePath: '/presentation/schema/elements/0' },
  { name: 'null, no way to say "no API"', pointer: '/presentation', value: null, keyword: 'type',
    instancePath: '/presentation' },
].map((row) => ({ ...row, name: `snapshot presentation: ${row.name}`, fixture: 'snapshotWithPresentation' }));

// The snapshot's `midi` (Phase 25 FR-041, SC-016), closed at every level: no ParamID has a place in it.
const MIDI_CONTROLLER = '/midi/controllers/0';
const MIDI_PROGRAM = '/midi/programs/0';
const MIDI_ROWS = [
  { name: 'programs with count 1', pointer: `${MIDI_PROGRAM}/count`, value: 1, keyword: 'minimum',
    instancePath: `${MIDI_PROGRAM}/count` },
  { name: 'a controller on channel 16', pointer: `${MIDI_CONTROLLER}/channels/0`, value: 16, keyword: 'maximum',
    instancePath: `${MIDI_CONTROLLER}/channels/0` },
  { name: 'programs on channel 16', pointer: `${MIDI_PROGRAM}/channels/0`, value: 16, keyword: 'maximum',
    instancePath: `${MIDI_PROGRAM}/channels/0` },
  { name: 'a channel listed twice', pointer: `${MIDI_CONTROLLER}/channels`, value: [3, 3], keyword: 'uniqueItems',
    instancePath: `${MIDI_CONTROLLER}/channels` },
  { name: 'no channel', pointer: `${MIDI_CONTROLLER}/channels`, value: [], keyword: 'minItems',
    instancePath: `${MIDI_CONTROLLER}/channels` },
  { name: 'target 0', pointer: `${MIDI_CONTROLLER}/target`, value: 0, keyword: 'minimum',
    instancePath: `${MIDI_CONTROLLER}/target` },
  { name: 'controller 128', pointer: '/midi/controllers/1/controller', value: 128, keyword: 'maximum',
    instancePath: '/midi/controllers/1/controller' },
  { name: 'default 16384', pointer: `${MIDI_CONTROLLER}/default`, value: 16384, keyword: 'maximum',
    instancePath: `${MIDI_CONTROLLER}/default` },
  { name: 'an unknown type', pointer: `${MIDI_CONTROLLER}/type`, value: 'polyPressure', keyword: 'enum',
    instancePath: `${MIDI_CONTROLLER}/type` },
  { name: 'an empty name', pointer: `${MIDI_CONTROLLER}/name`, value: '', keyword: 'minLength',
    instancePath: `${MIDI_CONTROLLER}/name` },
  { name: 'no controller list', pointer: '/midi/controllers', remove: true, keyword: 'required', instancePath: '/midi' },
  { name: 'no program list', pointer: '/midi/programs', remove: true, keyword: 'required', instancePath: '/midi' },
  { name: 'a third member', pointer: '/midi/notes', value: [], keyword: 'additionalProperties', instancePath: '/midi' },
  { name: 'a controller with a ParamID', pointer: `${MIDI_CONTROLLER}/vstId`, value: 3, keyword: 'additionalProperties',
    instancePath: MIDI_CONTROLLER },
  { name: 'programs with a ParamID', pointer: `${MIDI_PROGRAM}/id`, value: 6, keyword: 'additionalProperties',
    instancePath: MIDI_PROGRAM },
  { name: 'null, no way to say "listens to nothing"', pointer: '/midi', value: null, keyword: 'type', instancePath: '/midi' },
].map((row) => ({ ...row, name: `snapshot midi: ${row.name}`, fixture: 'snapshotWithMidi' }));

const MUTATIONS = [
  ...plantRows(),
  ...parameterRows('authoring', ''),
  ...parameterRows('snapshot', '/authoring'),
  ...idRows(),
  ...pronunciationRows(),
  ...coveredElementsRows(),
  ...PRESENTATION_ROWS,
  ...MIDI_ROWS,
  { name: 'snapshot: schemaVersion 2', fixture: 'snapshot', pointer: '/schemaVersion', value: 2, keyword: 'const',
    instancePath: '/schemaVersion' },
  { name: 'sidecar: schemaVersion 2', fixture: 'sidecar', pointer: '/schemaVersion', value: 2, keyword: 'const',
    instancePath: '/schemaVersion' },
  { name: 'sidecar: a lower-case plugin.classId', fixture: 'sidecar', pointer: '/plugin/classId',
    value: 'e6e4fe57c136aa06a827a45704697e0b', keyword: 'pattern', instancePath: '/plugin/classId' },
  { name: 'snapshot: an adapter.parameters entry without title', fixture: 'snapshot',
    pointer: '/adapter/parameters/0/title', remove: true, keyword: 'required', instancePath: '/adapter/parameters/0' },
  { name: 'snapshot: a snapshot member the contract does not name', fixture: 'snapshot', pointer: '/generatedAt',
    value: '2026-12-18T00:00:00.000Z', keyword: 'additionalProperties', instancePath: '' },
  { name: 'snapshot: an upper-case bundleSha256', fixture: 'snapshot', pointer: '/build/bundleSha256',
    value: 'A'.repeat(64), keyword: 'pattern', instancePath: '/build/bundleSha256' },
  { name: 'snapshot: a relative build.module', fixture: 'snapshot', pointer: '/build/module',
    value: 'build/Fixture.vst3', keyword: 'pattern', instancePath: '/build/module' },
  { name: 'sidecar: an absolute presetRoot', fixture: 'sidecar', pointer: '/presetRoot', value: 'C:/presets',
    keyword: 'pattern', instancePath: '/presetRoot' },
  { name: 'sidecar: a parameter carrying a type (no dump fact in the sidecar, FR-023)', fixture: 'sidecar',
    pointer: '/parameters/0/type', value: 'continuous', keyword: 'additionalProperties', instancePath: '/parameters/0' },
  { name: 'sidecar: a preset file with a backslash', fixture: 'sidecar', pointer: '/presets/0/file',
    value: 'Bass\\One.vstpreset', keyword: 'pattern', instancePath: '/presets/0/file' },
];

const VALID_VARIANTS = [
  { name: 'snapshot: midi with two empty lists, a plugin that listens to nothing (Phase 25 FR-041)', fixture: 'snapshot',
    pointer: '/midi', value: { controllers: [], programs: [] } },
  { name: 'snapshot: programs with a parameterId (Phase 25 FR-041)', fixture: 'snapshotWithMidi',
    pointer: `${MIDI_PROGRAM}/parameterId`, value: 'output.bypass' },
  { name: 'snapshot: scenarioHints [] (SC-007)', fixture: 'snapshot', pointer: '/authoring/scenarioHints', value: [] },
  { name: 'sidecar: scenarioHints [] (SC-007)', fixture: 'sidecar', pointer: '/scenarioHints', value: [] },
  { name: 'authoring view: a 64-emoji name (code points, PD12)', fixture: 'authoring', pointer: `${PARAMETER}/name`,
    value: emoji(64) },
  { name: 'authoring view: a 512-code-point description', fixture: 'authoring', pointer: `${PARAMETER}/description`,
    value: 'd'.repeat(512) },
  { name: 'authoring view: a discrete parameter of 300 steps without values (PD11)', fixture: 'authoring',
    pointer: `${STEPPED}/stepCount`, value: 300, also: [{ pointer: `${STEPPED}/values`, remove: true },
      { pointer: `${STEPPED}/displayFormat`, value: { kind: 'table', default: '150', points: Array.from({ length: 11 },
        (_, i) => ({ normalizedValue: i / 10, display: String(i * 30) })) } }] },
  ...ID_SITES.flatMap((site) => ID_ACCEPTED.map((id) => ({ name: `${site.fixture}: ID ${id} accepted (SC-011)`,
    fixture: site.fixture, pointer: site.pointer, value: id }))),
  ...PRONUNCIATION_SITES.flatMap(({ fixture: name, pointer }) => [
    { name: `${name}: no pronunciation member (Phase 14 FR-038)`, fixture: name, pointer, remove: true },
    { name: `${name}: 256 pronunciation entries, a term of 64 and a sayAs of 128 characters`, fixture: name, pointer,
      value: [{ term: 't'.repeat(64), sayAs: 's'.repeat(128) }, ...pronunciationEntries(255)] },
  ]),
  ...COVERED_SITES.flatMap(({ fixture: name, pointer }) => [
    { name: `${name}: no coveredElements member (Phase 18 FR-010)`, fixture: name, pointer, value: [COVERED_ENTRY],
      also: [{ pointer, remove: true }] },
    { name: `${name}: 64 coveredElements entries, one of 64 elements`, fixture: name, pointer,
      value: [{ ...COVERED_ENTRY, elementIds: coveredIds(64) }, ...coveredEntries(63)] },
    { name: `${name}: an element listed twice in one coveredElements entry (the generator names it, Phase 18 PD2)`,
      fixture: name, pointer, value: [{ ...COVERED_ENTRY, elementIds: ['osc.wave_popup', 'osc.wave_popup'] }] },
  ]),
];

// Compiled once, strict: a strict-mode objection to any schema fails the run here, before any fixture.
const ajv = new Ajv2020({ strict: true, allErrors: true });
for (const file of [...SCHEMAS.map((s) => s.file), ...PRESENTATION_SCHEMA_FILES]) ajv.addSchema(readJson(file));
const validators = new Map(Object.values(FIXTURES).map(({ id }) => [id, ajv.compile({ $ref: id })]));

function validatorFor(fixtureName) {
  return validators.get(FIXTURES[fixtureName].id);
}

for (const { file, id } of SCHEMAS.slice(2)) {
  test(`${path.basename(file)}: draft 2020-12, $id ${id}, closed at the top, no format keyword`, () => {
    const text = fs.readFileSync(file, 'utf8');
    const schema = JSON.parse(text);
    assert.equal(schema.$schema, 'https://json-schema.org/draft/2020-12/schema');
    assert.equal(schema.$id, id);
    if (id !== AUTHORING_ID) assert.deepEqual(schema.properties.schemaVersion, { const: 1 });
    assert.equal(schema.additionalProperties, false);
    // Ajv ships no formats, and strict mode throws on an unknown one.
    assert.equal(/"format"\s*:/.test(text), false, 'a format keyword is present');
  });
}

test('every object of the three schemas is additionalProperties: false (FR-002)', () => {
  const open = [];
  const visit = (node, where) => {
    if (Array.isArray(node)) {
      node.forEach((n, i) => visit(n, `${where}/${i}`));
      return;
    }
    if (node === null || typeof node !== 'object') return;
    const conditional = /\/(?:if|then|else)(?:\/|$)/.test(where);
    if ('properties' in node && !conditional && node.additionalProperties !== false) open.push(where);
    for (const [k, v] of Object.entries(node)) visit(v, `${where}/${k}`);
  };
  for (const { file } of SCHEMAS.slice(2)) visit(readJson(file), path.basename(file));
  assert.deepEqual(open, []);
});

test('the DS4 bundle-hash definition is the snapshot schema\'s $comment on build.bundleSha256', () => {
  const schema = readJson(path.join(CONTRACT_DIR, 'plugin-metadata.schema.json'));
  const comment = schema.properties.build.properties.bundleSha256.$comment;
  assert.equal(typeof comment, 'string');
  for (const words of ['canonical listing of the bundle', 'ordinal UTF-8 order', 'single file',
    'bundle_link_refused']) {
    assert.ok(comment.includes(words), `the $comment lacks "${words}"`);
  }
});

for (const name of Object.keys(FIXTURES)) {
  test(`valid fixture ${FIXTURES[name].file} passes`, () => {
    const validate = validatorFor(name);
    assert.ok(validate(fixture(name)), `rejected: ${describeErrors(validate.errors)}`);
  });
}

test('the fixtures carry every level SC-003 plants at, and the snapshot\'s authoring view is the authoring fixture', () => {
  const view = fixture('authoring');
  for (const member of ['parameters', 'pages', 'features', 'presets', 'scenarioHints', 'patterns']) {
    assert.ok(view[member].length > 0, `authoring view: ${member} is empty`);
  }
  assert.ok(view.parameters[1].values.length > 0, 'the stepped parameter has no values');
  const snapshot = fixture('snapshot');
  assert.deepEqual(snapshot.authoring, view);
  assert.deepEqual(snapshot.patterns, view.patterns);
  assert.ok(fixture('sidecar').scenarioHints.length > 0, 'sidecar: scenarioHints is empty');
});

test('the two snapshot fixtures differ in `presentation` only (Phase 12 FR-018)', () => {
  const { presentation, ...rest } = fixture('snapshotWithPresentation');
  assert.ok(presentation.schema.elements.length > 0, 'no element');
  const old = fixture('snapshot');
  assert.equal('presentation' in old, false);
  assert.deepEqual(rest, old);
});

test('the snapshot fixture with `midi` differs from the old one in that member only (Phase 25 FR-041)', () => {
  const { midi, ...rest } = fixture('snapshotWithMidi');
  assert.ok(midi.controllers.length > 0 && midi.programs.length > 0, 'an empty list');
  const old = fixture('snapshot');
  assert.equal('midi' in old, false);
  assert.deepEqual(rest, old);
});

test('the 64- and 65-emoji names are 128 and 130 UTF-16 units (the code-point rows prove what they claim)', () => {
  assert.equal(emoji(64).length, 128);
  assert.equal(emoji(65).length, 130);
  assert.equal([...emoji(65)].length, 65);
});

for (const row of MUTATIONS) {
  const pairs = expectedPairs(row);
  test(`${row.name} is refused with ${pairs.map(([k, p]) => `${k} at '${p}'`).join(', ')}`, () => {
    const validate = validatorFor(row.fixture);
    assert.equal(validate(mutated(row)), false, 'accepted by the schema');
    const errors = validate.errors ?? [];
    for (const [keyword, instancePath] of pairs) {
      assert.ok(errors.some((e) => e.keyword === keyword && e.instancePath === instancePath),
        `no ${keyword} at '${instancePath}'; got ${describeErrors(errors)}`);
    }
  });
}

for (const row of VALID_VARIANTS) {
  test(`${row.name} passes`, () => {
    const validate = validatorFor(row.fixture);
    assert.ok(validate(mutated(row)), `rejected: ${describeErrors(validate.errors)}`);
  });
}
