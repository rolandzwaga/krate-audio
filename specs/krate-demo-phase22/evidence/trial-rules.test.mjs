// Tests for trial-rules.mjs (specs/krate-demo-phase22 tasks.md T033; plan sections 3.10 and 10; spec FR-009, SC-022).
// Run: node --test specs/krate-demo-phase22/evidence/trial-rules.test.mjs
// The snapshot is the committed Profundum one, changed in memory. No process is started and no file is written.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import test from 'node:test';

import { diffSnapshots, readOldSnapshot } from '../../../apps/krate-demo/src/metadata/diff.ts';
import {
  changedCopy, FIELDS, incompleteMessage, MANUAL_SHA256, MANUAL_URL, PASTE_SENTENCE, REQUEST_LINES, requestText, SENTENCES,
  typeProblems,
} from './trial-rules.mjs';

const ROOT = new URL('../../../', import.meta.url);
const read = (file) => fs.readFileSync(new URL(file, ROOT), 'utf8').replaceAll('\r\n', '\n');
const SNAPSHOT = JSON.parse(read('apps/krate-demo/tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json'));

const MANUAL = { manualUrl: 'https://example.com/manual/', manualSha256: 'a1'.repeat(32) };

/** The one text block of plan 3.10. */
function planRequest() {
  const section = read('specs/krate-demo-phase22/plan.md').split('### 3.10 Documents\n')[1].split('\n### ')[0];
  const blocks = [...section.matchAll(/^```text\n([\s\S]*?)^```$/gm)].map(([, text]) => text);
  assert.equal(blocks.length, 1);
  return blocks[0];
}

// ---- the request ----------------------------------------------------------------------------------------------------

test('the request is the text of plan 3.10', () => {
  assert.equal(`${REQUEST_LINES.join('\n')}\n`, planRequest());
});

test('requestText fills in the manual and leaves empty fields empty', () => {
  const expected = planRequest().replace(MANUAL_URL, MANUAL.manualUrl).replace(MANUAL_SHA256, MANUAL.manualSha256);
  assert.equal(requestText(MANUAL), expected);
  assert.ok(!/[<>]/.test(expected));
});

test('requestText fills in the six fields and adds nothing else', () => {
  const fields = {
    type: 'preset_showcase', duration: '60 seconds', audience: 'producers', tone: 'calm', depth: 'light',
    musicalStyle: 'techno, with $& and <manual URL>',
  };
  assert.deepEqual(Object.keys(FIELDS), Object.keys(fields));
  const lines = requestText({ ...MANUAL, ...fields }).split('\n');
  const empty = requestText(MANUAL).split('\n');
  assert.equal(lines.length, empty.length);
  assert.deepEqual(lines.filter((line, i) => line !== empty[i]), [
    'Video type: preset_showcase', 'Approximate duration: 60 seconds', 'Audience: producers', 'Tone: calm', 'Depth: light',
    'Musical style: techno, with $& and <manual URL>',
  ]);
});

test('the paste sentence is the one of the Phase 16 trial', () => {
  assert.equal(PASTE_SENTENCE, 'Fix the findings in this report and return the whole corrected file.');
});

// ---- the type check -------------------------------------------------------------------------------------------------

const used = { id: 'used', actions: [{ type: 'wait', durationMs: 1000, untilNarrationEnds: true }, { type: 'midi' }] };
const plain = { id: 'plain', actions: [{ type: 'wait', durationMs: 1000 }, { type: 'midi' }] };
const demoOf = (demoType, segments, provenance = { ...MANUAL, model: 'some model' }) => ({ demoType, provenance, segments });

// Stands for the application's hasUsedNarrationWait, which the caller binds to the catalog. It also checks the index.
const appFor = (demo) => ({
  hasUsedNarrationWait: (segment, index) => {
    assert.equal(demo.segments[index], segment);
    return segment.actions.some((a) => a.untilNarrationEnds === true);
  },
});
const problems = (demo, type) => typeProblems(demo, { type, manualSha256: MANUAL.manualSha256 }, appFor(demo));

test('a complete file has no problem', () => {
  assert.deepEqual(problems(demoOf('preset_showcase', [plain]), 'preset_showcase'), []);
});

test('another demoType, or none, gives its sentence', () => {
  assert.deepEqual(problems(demoOf('product_overview', [plain]), 'preset_showcase'), [SENTENCES.type]);
  assert.deepEqual(problems(demoOf(undefined, [plain]), 'preset_showcase'), [SENTENCES.type]);
});

test('each missing or wrong provenance member gives the one sentence', () => {
  const full = { ...MANUAL, model: 'some model' };
  const without = (member) => Object.fromEntries(Object.entries(full).filter(([key]) => key !== member));
  const wrong = [
    without('manualUrl'), without('manualSha256'), without('model'), {},
    { ...full, manualSha256: 'b2'.repeat(32) }, { ...full, model: '  ' },
  ];
  for (const provenance of wrong) {
    assert.deepEqual(problems(demoOf('preset_showcase', [plain], provenance), 'preset_showcase'), [SENTENCES.provenance]);
  }
  assert.deepEqual(problems({ demoType: 'preset_showcase', segments: [plain] }, 'preset_showcase'), [SENTENCES.provenance]);
});

test('an in-depth type needs three segments with a used narration wait', () => {
  for (const type of ['feature_deep_dive', 'sound_design_tutorial']) {
    assert.deepEqual(problems(demoOf(type, [used, plain, { ...used }]), type), [SENTENCES.narrationWaits], type);
    assert.deepEqual(problems(demoOf(type, [used, plain, { ...used }, { ...used }]), type), [], type);
  }
  assert.deepEqual(problems(demoOf('product_overview', [plain]), 'product_overview'), []);
});

test('the next message holds every sentence and asks for the whole file', () => {
  const found = problems(demoOf('product_overview', [plain], {}), 'feature_deep_dive');
  assert.deepEqual(found, [SENTENCES.type, SENTENCES.provenance, SENTENCES.narrationWaits]);
  const message = incompleteMessage(found);
  for (const sentence of found) assert.ok(message.includes(sentence));
  assert.ok(message.endsWith('Return the whole corrected file.'));
  assert.ok(!message.includes('\n'));
});

// ---- the changed copy -----------------------------------------------------------------------------------------------

test('the changed copy is a readable older snapshot that differs in four lines', () => {
  const before = JSON.stringify(SNAPSHOT);
  const copy = changedCopy(SNAPSHOT);
  assert.equal(JSON.stringify(SNAPSHOT), before, 'the input is not changed');

  const old = readOldSnapshot(Buffer.from(JSON.stringify(copy)));
  assert.ok(old.ok, old.reason);
  const lines = diffSnapshots(old, SNAPSHOT);
  assert.deepEqual(lines.map(({ entity, change }) => `${entity} ${change}`),
    ['plugin version', 'plugin bundle', 'parameter added', 'preset added']);
  const [version, bundle, parameter, preset] = lines;
  assert.deepEqual([version.from, version.to], ['1.1.3.0', '1.1.3.1']);
  assert.match(bundle.from, /^[0-9a-f]{64}$/);

  const { authoring, adapter } = SNAPSHOT;
  const without = (list, key, id) => list.filter((entry) => entry[key] !== id);
  assert.deepEqual(copy.authoring.parameters, without(authoring.parameters, 'id', parameter.id));
  assert.deepEqual(copy.adapter.parameters, without(adapter.parameters, 'semanticId', parameter.id));
  assert.deepEqual(copy.authoring.presets, without(authoring.presets, 'id', preset.id));
  assert.deepEqual(copy.adapter.presets, without(adapter.presets, 'presetId', preset.id));
  assert.equal(copy.authoring.parameters.length, authoring.parameters.length - 1);
  assert.equal(copy.authoring.presets.length, authoring.presets.length - 1);
});

test('the parameter taken out is one that a demonstration can show', () => {
  const kept = new Set(changedCopy(SNAPSHOT).authoring.parameters.map((p) => p.id));
  const [taken] = SNAPSHOT.authoring.parameters.filter((p) => !kept.has(p.id));
  assert.ok(taken.isAutomatable && !taken.isReadOnly);
  assert.ok(SNAPSHOT.presentation.schema.elements.some((e) => e.relatedParameters?.includes(taken.id)));
});

test('the version goes down also in front of a zero', () => {
  for (const [version, lower] of [['1.1.3.1', '1.1.3.0'], ['2.0.0', '1.0.0'], ['1.4', '1.3']]) {
    const copy = changedCopy({ ...SNAPSHOT, plugin: { ...SNAPSHOT.plugin, version } });
    assert.deepEqual([copy.plugin.version, copy.build.pluginVersion, copy.authoring.plugin.version], [lower, lower, lower]);
  }
});
