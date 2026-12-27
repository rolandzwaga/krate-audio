// Tests for trial-rules.mjs (specs/krate-demo-phase16 tasks.md T014; plan section 3.9; spec SC-010).
// Run: node --test specs/krate-demo-phase16/evidence/trial-rules.test.mjs
// The snapshot is the fixture plugin's, changed in memory. No process is started and no file is written.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import test from 'node:test';

import { indexCatalog } from '../../../apps/krate-demo/src/validator/catalog.ts';
import { indexSchema, visibleIn } from '../../../apps/krate-demo/src/validator/presentation-state.ts';
import { followView } from '../../../apps/krate-demo/src/validator/presentation-walk.ts';
import { releaseModel, resolveSegment } from '../../../apps/krate-demo/src/validator/timeline.ts';
import {
  AFTER_MS, countRounds, incompleteSentence, ITEMS, LEAD_MS, MANUAL_SHA256, MANUAL_URL, MIN_CHANGE, missingItems,
  PASTE_SENTENCE, REQUEST_LINES, requestProblems16, requestText, TAIL_MS, visibleChanges,
} from './trial-rules.mjs';

const ROOT = new URL('../../../', import.meta.url);
const FIXTURE = JSON.parse(fs.readFileSync(
  new URL('apps/krate-demo/tests/fixtures/demo-files/fixture-reference/plugin-metadata.json', ROOT), 'utf8'));
const app = { indexCatalog, resolveSegment, releaseModel, indexSchema, visibleIn, followView };

const MANUAL = { manualUrl: 'https://example.com/manual/', manualSha256: 'a1'.repeat(32) };
const GAIN = 'output.gain';       // continuous, default 1
const BYPASS = 'output.bypass';   // stepped (0 and 1), default 0
const DRIVE = 'output.drive';     // planted: continuous, default 1, not automatable
const CONTROLS = 'main.controls_tab';
const ABOUT = 'main.about_tab';
const POPUP = 'controls.mode_popup';

// The fixture's snapshot with a control for every parameter on the page that shows first, and one parameter that is not
// automatable.
function snapshotWithControls() {
  const snapshot = structuredClone(FIXTURE);
  const gain = snapshot.authoring.parameters.find((p) => p.id === GAIN);
  snapshot.authoring.parameters.push({ ...gain, id: DRIVE, name: 'Drive', isAutomatable: false });
  for (const [id, parameterId] of [['controls.bypass_control', BYPASS], ['controls.drive_control', DRIVE]]) {
    snapshot.presentation.schema.elements.push({ actions: ['highlight', 'clear_highlight'], id, label: 'Control',
      parent: CONTROLS, relatedParameters: [parameterId], type: 'control' });
  }
  return snapshot;
}
const SNAPSHOT = snapshotWithControls();

const wait = (durationMs) => ({ type: 'wait', durationMs });
const set = (parameterId, value, more = {}) => ({ type: 'set_parameter', parameterId, value, ...more });
const page = (pageId) => ({ type: 'select_page', pageId });
const present = (action, elementId) => ({ type: 'presentation', action, ...(elementId === undefined ? {} : { elementId }) });
const preset = { type: 'load_preset', presetId: 'preset.any' };
const note = { type: 'midi', action: 'play_note', note: 60, velocity: 100, durationMs: 200 };

const segment = (id, actions, entry) => ({ id, actions, ...(entry === undefined ? {} : { entry }) });
const demoOf = (segments) => ({
  demoType: 'short_feature_walkthrough',
  provenance: { ...MANUAL, model: 'some model' },
  segments,
});

// The second parameter's change, always one that can be seen, with the presentation action and the note of a complete file.
const GOOD_BYPASS = segment('bypass', [present('highlight', 'controls.bypass_control'), note, wait(1000), set(BYPASS, 1), wait(1000)]);
const withCase = (actions, entry) => demoOf([segment('case', actions, entry), GOOD_BYPASS]);

const seen = (demo, snapshot = SNAPSHOT) => visibleChanges(demo, snapshot, app).map((c) => c.parameterId);
const missing = (demo) => missingItems(demo, SNAPSHOT, MANUAL, app);

test('the request holds its values and no placeholder', () => {
  const text = requestText(MANUAL);
  assert.ok(text.includes('a clearly visible change'));
  assert.ok(text.includes(MANUAL.manualUrl));
  assert.ok(text.includes(MANUAL.manualSha256));
  assert.ok(!/[<>]/.test(text));
  assert.ok(text.startsWith('# Request\n') && text.endsWith('as model.\n'));
  for (const placeholder of [MANUAL_URL, MANUAL_SHA256]) {
    assert.equal(REQUEST_LINES.join('\n').split(placeholder).length, 2, placeholder);
  }
  assert.ok(requestText({ ...MANUAL, manualUrl: 'https://example.com/$&/' }).includes('https://example.com/$&/'));
});

test('requestProblems16 accepts the template and reports every departure from it', () => {
  const filled = requestText(MANUAL).replace('Approximate duration:', 'Approximate duration: 60 seconds');
  const problems = (text) => requestProblems16(text, SNAPSHOT.authoring, MANUAL);
  assert.deepEqual(problems(filled), []);
  assert.deepEqual(problems(filled.replaceAll('\n', '\r\n')), []);
  assert.notDeepEqual(problems(requestText(MANUAL)), [], 'the duration is a required field');

  const changes = {
    'a changed fixed line': filled.replace('- A MIDI phrase.', '- A MIDI chord.'),
    'a missing fixed line': filled.replace('- A MIDI phrase.\n', ''),
    'an added line': `${filled}- One more wish.\n`,
    'a missing blank line before the fixed lines': filled.replace('\n\nThe file must', '\nThe file must'),
    'a missing field': filled.replace('Tone:\n', ''),
    'another manual hash': filled.replace(MANUAL.manualSha256, 'b2'.repeat(32)),
    'another manual URL': filled.replace(MANUAL.manualUrl, 'https://example.com/other/'),
    'a field that names a catalog entry': filled.replace('Audience:', `Audience: people who like ${GAIN}`),
  };
  for (const [name, text] of Object.entries(changes)) {
    assert.notEqual(text, filled, name);
    assert.notDeepEqual(problems(text), [], name);
  }
  assert.ok(problems(changes['a field that names a catalog entry']).some((p) => p.includes(GAIN)));
});

test('one table for the texts: every condition of a visible change is in the request and in item 3', () => {
  const request = REQUEST_LINES.join('\n');
  const conditions = {
    'two parameters': ['at least two of the parameters that change', 'at least two of the changed parameters'],
    'the control shows': ["the page with the parameter's control is on screen", 'the control on screen'],
    'the time before': ['from at least 0.1 seconds before the change starts', 'from 0.1 seconds before the change'],
    'the time after': ['until at least 0.6 seconds after it has ended', 'until 0.6 seconds after it'],
    'inside the segment': ['in the same segment', 'in the same segment'],
    'no popup': ['no popup open', 'no popup open'],
    'no other change': ['no other change of the same parameter', 'no other change of the same parameter'],
    'no preset': ['no preset load', 'no preset load'],
    'no set of a parameter that is not automatable': [
      'no set of a parameter that is not automatable', 'no set of a parameter that is not automatable'],
    'the size': ['a clearly visible change from the value it had', 'a clearly visible change from the value it had'],
    'the value before is known': ['is unknown: set the parameter once', 'is unknown after a preset load or such a set'],
  };
  for (const [name, [inRequest, inItem]] of Object.entries(conditions)) {
    assert.ok(request.includes(inRequest), `request: ${name}`);
    assert.ok(ITEMS[3].includes(inItem), `item 3: ${name}`);
  }
  // The numbers in the words are the numbers of the rule.
  assert.equal(LEAD_MS, 100);
  assert.equal(AFTER_MS + TAIL_MS, 600);
  assert.equal(MIN_CHANGE, 0.10);
});

test('sizes: 0.10 of the range for a continuous parameter, another step for a stepped one', () => {
  const change = (parameterId, from, to) => segment('case',
    [wait(1000), set(parameterId, to), wait(1000)], { parameters: [{ parameterId, value: from }] });
  const counts = (...args) => seen(demoOf([change(...args)])).length === 1;
  assert.equal(counts(GAIN, 0.5, 0.59), false);
  assert.equal(counts(GAIN, 0.5, 0.6), true);
  assert.equal(counts(GAIN, 0.6, 0.5), true);
  assert.equal(counts(BYPASS, 0, 1), true);
  assert.equal(counts(BYPASS, 0, 0.4), false);

  const stepped = structuredClone(SNAPSHOT);
  stepped.authoring.parameters.find((p) => p.id === BYPASS).stepCount = 20;
  assert.deepEqual(seen(demoOf([change(BYPASS, 0.5, 0.55)]), stepped), [BYPASS], 'one step of 20 is less than 0.10');
  assert.deepEqual(missing(demoOf([change(GAIN, 0.5, 0.59), GOOD_BYPASS])), [3]);
  assert.deepEqual(missing(demoOf([change(GAIN, 0.5, 0.6), GOOD_BYPASS])), []);
});

// Beside each case the other parameter's change can be seen, so every one of them is also "one parameter right but not two".
const LOW = set(GAIN, 0.2);
const NOT_SEEN = {
  "the control's page is never shown": [[wait(1000), LOW, wait(1000)], { pageId: ABOUT }],
  'the page is left 599 ms after the change': [[wait(1000), LOW, wait(599), page(ABOUT), wait(1000)]],
  'the page is left exactly 500 ms after the change': [[wait(1000), LOW, wait(500), page(ABOUT), wait(1000)]],
  'the page is shown 99 ms before the change': [[page(CONTROLS), wait(99), LOW, wait(1000)], { pageId: ABOUT }],
  'the page is left 600 ms after the start of a ramp': [
    [wait(1000), set(GAIN, 0.2, { rampDurationMs: 300 }), wait(600), page(ABOUT), wait(1000)]],
  'the value does not change': [[wait(1000), set(GAIN, 1), wait(1000)]],
  'the change is at time 0': [[LOW, wait(1000)]],
  'the change is at 99 ms': [[wait(99), LOW, wait(1000)]],
  'the segment ends 599 ms after the change': [[wait(1000), LOW, wait(599)]],
  'a popup is open': [[present('open', POPUP), wait(1000), LOW, wait(1000), present('close', POPUP), wait(500)]],
  'a popup opens 300 ms after the change': [[wait(1000), LOW, wait(300), present('open', POPUP), wait(1000)]],
  'a second set of the same parameter 200 ms later': [[wait(1000), LOW, wait(200), set(GAIN, 0.25), wait(1000)]],
  'a load_preset 200 ms later': [[wait(1000), LOW, wait(200), preset, wait(1000)]],
  'a set of a not automatable parameter 200 ms later': [[wait(1000), LOW, wait(200), set(DRIVE, 0.95), wait(1000)]],
  'a load_preset before it, with no set in between': [[preset, wait(1000), LOW, wait(1000)]],
  'a set of a not automatable parameter before it, with no set in between': [[set(DRIVE, 0.95), wait(1000), LOW, wait(1000)]],
  'an entry preset, with no set in between': [[wait(1000), LOW, wait(1000)], { presetId: 'preset.any' }],
};
for (const [name, [actions, entry]] of Object.entries(NOT_SEEN)) {
  test(`point 3, reported as missing: ${name}`, () => {
    const demo = withCase(actions, entry);
    assert.deepEqual(seen(demo), [BYPASS]);
    assert.deepEqual(missing(demo), [3]);
  });
}

const SEEN = {
  'a change at 100 ms': [[wait(100), LOW, wait(1000)]],
  'a page that stays 600 ms': [[wait(1000), LOW, wait(600), page(ABOUT), wait(1000)]],
  'a segment that ends 600 ms after the change': [[wait(1000), LOW, wait(600)]],
  'a page shown before the change': [[page(CONTROLS), wait(300), LOW, wait(1000)], { pageId: ABOUT }],
  'a page that stays 600 ms after the end of a ramp': [
    [wait(1000), set(GAIN, 0.2, { rampDurationMs: 300 }), wait(900), page(ABOUT), wait(1000)]],
  'a change after a load_preset and a set': [[preset, wait(500), set(GAIN, 0.9), wait(500), LOW, wait(1000)]],
  'a change after an entry preset and an entry parameter': [
    [wait(1000), LOW, wait(1000)], { presetId: 'preset.any', parameters: [{ parameterId: GAIN, value: 0.9 }] }],
  'a popup that was closed before': [
    [present('open', POPUP), wait(500), present('close', POPUP), wait(500), LOW, wait(1000)]],
  'a popup that a reset closed before': [
    [present('open', POPUP), wait(500), present('reset_presentation_state'), wait(500), LOW, wait(1000)]],
};
for (const [name, [actions, entry]] of Object.entries(SEEN)) {
  test(`point 3, not missing: ${name}`, () => {
    const demo = withCase(actions, entry);
    assert.deepEqual(seen(demo), [GAIN, BYPASS]);
    assert.deepEqual(missing(demo), []);
  });
}

test("point 3, not missing: a not automatable parameter's own set", () => {
  const demo = withCase([wait(1000), set(DRIVE, 0.2), wait(1000)]);
  assert.deepEqual(seen(demo), [DRIVE, BYPASS]);
  assert.deepEqual(missing(demo), []);
});

test('point 3: a control under an open panel that covers it does not show', () => {
  const PANEL = 'controls.tone_panel';
  const covered = snapshotWithControls();
  covered.authoring.coveredElements = [{ panelId: PANEL, elementIds: ['controls.bypass_control'] }];
  const change = (expanded, ...before) => demoOf([segment('case', [...before, wait(1000), set(BYPASS, 1), wait(1000)],
    { panels: [{ elementId: PANEL, expanded }] })]);
  assert.deepEqual(seen(change(false), covered), [BYPASS], 'collapsed');
  assert.deepEqual(seen(change(true), covered), [], 'expanded');
  assert.deepEqual(seen(change(true, present('collapse', PANEL)), covered), [BYPASS], 'collapsed before the change');
  assert.deepEqual(seen(change(true)), [BYPASS], 'expanded, in a snapshot without the relation');
});

test('point 3: two visible changes of one parameter are one parameter', () => {
  const demo = demoOf([segment('case',
    [note, page(CONTROLS), wait(1000), LOW, wait(1000), set(GAIN, 0.8), wait(1000), set(BYPASS, 1), wait(100)])]);
  assert.deepEqual(seen(demo), [GAIN, GAIN]);
  assert.deepEqual(missing(demo), [3]);
});

test('visibleChanges names the change, its control, its values and its time', () => {
  const demo = demoOf([GOOD_BYPASS, segment('ramp', [wait(1000), set(GAIN, 0.2, { rampDurationMs: 300 }), wait(1000)])]);
  assert.deepEqual(visibleChanges(demo, SNAPSHOT, app), [
    { segmentId: 'bypass', parameterId: BYPASS, actionPath: '/segments/0/actions/3', elementId: 'controls.bypass_control',
      before: 0, after: 1, startMs: 1000, endMs: 1000 },
    { segmentId: 'ramp', parameterId: GAIN, actionPath: '/segments/1/actions/1', elementId: 'controls.gain_control',
      before: 1, after: 0.2, startMs: 1000, endMs: 1300 },
  ]);
});

test('a snapshot without a presentation schema has no visible change', () => {
  const { presentation: _dropped, ...without } = SNAPSHOT;
  assert.deepEqual(seen(withCase([wait(1000), LOW, wait(1000)]), without), []);
});

test('points 1, 2, 4, 5 and 6: each missing one is named, several in ascending order', () => {
  const gain = segment('gain', [wait(1000), LOW, wait(1000)]);
  const bypassWithout = (...types) => ({ ...GOOD_BYPASS, actions: GOOD_BYPASS.actions.filter((a) => !types.includes(a.type)) });
  const complete = demoOf([gain, GOOD_BYPASS]);
  assert.deepEqual(missing(complete), []);
  assert.deepEqual(missing(demoOf([gain, bypassWithout('presentation')])), [1]);
  assert.deepEqual(missing(demoOf([gain, bypassWithout('midi')])), [4]);
  // One changed parameter cannot give two visible changes, so point 2 never comes without point 3.
  assert.deepEqual(missing(demoOf([gain, bypassWithout('set_parameter')])), [2, 3]);

  const { demoType: _type, ...untyped } = complete;
  assert.deepEqual(missing(untyped), [5]);
  const { provenance, ...unsourced } = complete;
  assert.deepEqual(missing(unsourced), [6]);
  assert.deepEqual(missing({ ...complete, provenance: { ...provenance, manualSha256: 'b2'.repeat(32) } }), [6]);
  assert.deepEqual(missing({ ...complete, provenance: { ...provenance, model: '' } }), [6]);
  assert.deepEqual(missing({ ...complete, provenance: { ...provenance, model: '  ' } }), [6]);
  assert.deepEqual(missing({ ...complete, provenance: MANUAL }), [6], 'no model');

  assert.deepEqual(missing(demoOf([gain, bypassWithout('presentation', 'midi')])), [1, 4]);
  assert.deepEqual(missing({ segments: [segment('empty', [wait(1000)])] }), [1, 2, 3, 4, 5, 6]);
});

test('a select_page and a sweep serve as well as a presentation action and a set', () => {
  const sweep = { type: 'sweep_parameter', parameterId: GAIN, from: 1, to: 0.2, durationMs: 500, halfCycles: 1 };
  const demo = demoOf([segment('case', [page(CONTROLS), note, wait(500), sweep, wait(1500), set(BYPASS, 1), wait(600)])]);
  assert.deepEqual(missing(demo), []);
});

test('the sentences', () => {
  assert.equal(incompleteSentence([3, 5]),
    `The file is valid, but the request asks for more. Missing: ${ITEMS[3]}; ${ITEMS[5]}. Return the whole corrected file.`);
  assert.ok(!incompleteSentence([1, 2, 3, 4, 5, 6]).includes('\n'));
  assert.deepEqual(Object.keys(ITEMS), ['1', '2', '3', '4', '5', '6']);
  assert.ok(Object.isFrozen(ITEMS));
  assert.equal(PASTE_SENTENCE, 'Fix the findings in this report and return the whole corrected file.');
});

test('the count: the first complete round decides', () => {
  // One argument per round: a number of errors, or the missing points of a valid file.
  const count = (...rounds) => countRounds(rounds.map((r, k) => (typeof r === 'number'
    ? { round: k + 1, errors: r, missing: [] } : { round: k + 1, errors: 0, missing: r })));

  assert.deepEqual(count(5, 4, 3, 2, 1, []),
    { barRound: 6, pasteBacks: 5, polishRounds: [], lastComplete: true, meetsBar: true }, 'complete in round 6');
  assert.deepEqual(count(6, 5, 4, 3, 2, 1, []),
    { barRound: 7, pasteBacks: 6, polishRounds: [], lastComplete: true, meetsBar: false }, 'complete in round 7');
  for (const valid of [1, 2, 3]) {
    const rounds = [1, 2, 3, 4, 5, 6].map((n) => (n < valid ? 1 : [3]));
    assert.deepEqual(count(...rounds, []),
      { barRound: 7, pasteBacks: 6, polishRounds: [], lastComplete: true, meetsBar: false }, `valid in ${valid}, complete in 7`);
  }
  assert.deepEqual(count(2, 1, [3, 5], [3], []),
    { barRound: 5, pasteBacks: 4, polishRounds: [], lastComplete: true, meetsBar: true }, 'valid in 3, complete in 5');
  assert.deepEqual(count(1, [], [3]),
    { barRound: 2, pasteBacks: 1, polishRounds: [3], lastComplete: false, meetsBar: true }, 'the last round is incomplete');
  assert.deepEqual(count(1, [], 2),
    { barRound: 2, pasteBacks: 1, polishRounds: [3], lastComplete: false, meetsBar: true }, 'the last round is invalid');
  assert.deepEqual(count(1, [4]),
    { barRound: null, pasteBacks: null, polishRounds: [], lastComplete: false, meetsBar: false }, 'never complete');
  assert.deepEqual(count(),
    { barRound: null, pasteBacks: null, polishRounds: [], lastComplete: false, meetsBar: false }, 'no round');
});

test('no plugin name in the module, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(new URL('plugins/', ROOT), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`a file for ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['trial-rules.mjs', 'trial-rules.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(new URL(file, import.meta.url), 'utf8')), [], file);
  }
});
