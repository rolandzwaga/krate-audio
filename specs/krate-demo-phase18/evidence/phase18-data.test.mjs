// Tests for this phase's data files (specs/krate-demo-phase18 tasks.md T012, spec SC-012; plan 3.8, 4.3, 7.1).
// Run: node --test specs/krate-demo-phase18/evidence/phase18-data.test.mjs
// Reads files of the working tree only. Lane C18 runs it again and needs 0 skipped cases.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import test from 'node:test';

import { abs, loadApp, readAcceptanceData, readLaneData, readVersioned, seedProblem } from './lane-common.mjs';

const EVIDENCE = 'specs/krate-demo-phase18/evidence';
const DATA_FILE = `${EVIDENCE}/acceptance-seraphis.json`;
const EARLIER_DATA_FILE = 'specs/krate-demo-phase16/evidence/acceptance-profundum.json';
const PROJECT = `${EVIDENCE}/projects/seraphis`;
const ONSETS = `${EVIDENCE}/records/onsets.json`;
const TRIAL_MEMBERS = ['demoFile', 'trialRecord', 'segmentEdit', 'narrationEdit'];

const readData = () => readAcceptanceData(DATA_FILE, { needsTrial: false });
const readConfiguration = () => JSON.parse(fs.readFileSync(abs(`${PROJECT}/run-configuration.json`), 'utf8'));

// ---- the acceptance data ----------------------------------------------------------------------------------------------

test('the acceptance data of Phase 16 still reads', () => {
  assert.equal(readAcceptanceData(EARLIER_DATA_FILE).schemaVersion, 1);
});

test('the acceptance data: the plugin, its files and its manual', () => {
  const data = Object.fromEntries(Object.entries(readData()).filter(([name]) => !TRIAL_MEMBERS.includes(name)));
  assert.deepEqual(data, {
    schemaVersion: 1,
    plugin: 'seraphis',
    bundle: 'build/krate-demo-probes/VST3/Release/Seraphis.vst3',
    host: readAcceptanceData(EARLIER_DATA_FILE).host,
    sidecar: 'plugins/seraphis/demo/metadata.json',
    runConfiguration: `${PROJECT}/run-configuration.json`,
    manual: { file: `${PROJECT}/manual.html`, url: 'https://krateaudio.com/seraphis/manual.html' },
  });
});

test('the acceptance data: the four members of the trial are all null or all filled in', () => {
  const data = readData();
  const open = TRIAL_MEMBERS.filter((name) => data[name] === null);
  assert.ok(open.length === 0 || open.length === TRIAL_MEMBERS.length, `null: ${open.join(', ')}`);
  if (open.length === 0) assert.deepEqual(readAcceptanceData(DATA_FILE), data);
});

// ---- the run configuration --------------------------------------------------------------------------------------------

test('the run configuration reads through the application and keeps the editor off the network', async () => {
  const { readRunConfiguration } = await loadApp({ 'src/engine/run-configuration.ts': ['readRunConfiguration'] });
  const read = await readRunConfiguration(abs(PROJECT));
  assert.ok(read.ok, read.message);
  assert.equal(seedProblem(read.configuration), null);
});

test('the run configuration has exactly the values of FR-022', () => {
  const { audibleWindowMs: _nextCase, ...configuration } = readConfiguration();
  assert.deepEqual(configuration, {
    schemaVersion: 1,
    process: { sampleRate: 48000, blockSize: 256, channels: 'stereo' },
    capture: { videoSize: { width: 1000, height: 700 } },
    seeds: [{ relativePath: 'Krate Audio/Seraphis/update_state.json', content: '{"last_check_epoch": 0}\n', sessionStartKeys: ['last_check_epoch'] }],
    retries: 1,
  });
});

test('the window: audibleWindowMs is 0 when lane M18 asks for the remedy, else absent', () => {
  let remedy = false;
  if (fs.existsSync(abs(ONSETS))) {
    ({ remedy } = readVersioned(ONSETS, { what: 'onset record' }).decision);
    assert.equal(typeof remedy, 'boolean');
  }
  const configuration = readConfiguration();
  // The file itself: the application's reader fills in a default.
  assert.equal(Object.hasOwn(configuration, 'audibleWindowMs'), remedy);
  if (remedy) assert.equal(configuration.audibleWindowMs, 0);
});

// ---- the lane data ----------------------------------------------------------------------------------------------------

test('the lane data: the four members of plan 4.3', () => {
  assert.deepEqual(readLaneData(readData()), {
    schemaVersion: 1,
    generationTest: 'tests/host-real/metadata-seraphis.test.ts',
    snapshotFolder: 'apps/krate-demo/tests/fixtures/demo-files/seraphis',
    demonstration: 'apps/krate-demo/authoring/examples/seraphis/walkthrough-presentation.json',
    coveredHighlight: { segmentId: 'overview', clearsWithoutVisibleChange: 1 },
  });
});

// ---- the anchors ------------------------------------------------------------------------------------------------------

/** Every entry of every documentationSectionIds in a JSON value, at any depth. */
function anchorsIn(value) {
  if (typeof value !== 'object' || value === null) return [];
  return Object.entries(value).flatMap(([name, v]) => (name === 'documentationSectionIds' ? v : anchorsIn(v)));
}

/** The anchors of the sidecar that are no `id` attribute of the page. */
function missingAnchors(sidecar, html) {
  const ids = new Set([...html.matchAll(/<[a-z][^>]*?\sid="([^"]*)"/gi)].map((m) => m[1]));
  return [...new Set(anchorsIn(sidecar))].filter((anchor) => !ids.has(anchor));
}

test('the anchor check finds a planted anchor that is on no element', () => {
  const sidecar = { parameters: [{ documentationSectionIds: ['one', 'two'] }], features: [{ a: { documentationSectionIds: ['three', 'one'] } }] };
  const html = '<h1 class="x" id="one">two</h1>\n<h2\nid="two">T</h2><a href="#three" data-id="three">id="three"</a>';
  assert.deepEqual(missingAnchors(sidecar, html), ['three']);
  assert.deepEqual(missingAnchors(sidecar, `${html}<p id="three">`), []);
});

test('every anchor of the sidecar is on the manual page', (t) => {
  const { sidecar, manual } = readData();
  if (![sidecar, manual.file].every((file) => fs.existsSync(abs(file)))) {
    t.skip('W18 has not run');
    return;
  }
  const read = JSON.parse(fs.readFileSync(abs(sidecar), 'utf8'));
  assert.ok(anchorsIn(read).length > 0, `${sidecar} names no section of the manual`);
  assert.deepEqual(missingAnchors(read, fs.readFileSync(abs(manual.file), 'utf8')), []);
});
