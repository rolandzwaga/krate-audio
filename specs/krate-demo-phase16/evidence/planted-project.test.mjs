// Tests for planted-project.mjs (specs/krate-demo-phase16 tasks.md T025; plan section 7.7; spec SC-011 [R14]).
// Run: node --test specs/krate-demo-phase16/evidence/planted-project.test.mjs
// Starts nothing: no plugin, host, recorder or FFmpeg. The project is planted once and copied for each break.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test, { after, before } from 'node:test';

import { readCaptureRecord } from '../../../apps/krate-demo/src/capture/record.ts';
import { readExecutionLog } from '../../../apps/krate-demo/src/engine/execution-log.ts';
import { readRunRecord } from '../../../apps/krate-demo/src/engine/jobs.ts';
import { readRunConfiguration } from '../../../apps/krate-demo/src/engine/run-configuration.ts';
import { bundleSha256 } from '../../../apps/krate-demo/src/metadata/bundle-hash.ts';
import { readSnapshot } from '../../../apps/krate-demo/src/metadata/snapshot.ts';
import { createNarrationImporter } from '../../../apps/krate-demo/src/narration/importer.ts';
import { sha256Hex } from '../../../apps/krate-demo/src/project/hash.ts';
import { openProject } from '../../../apps/krate-demo/src/project/index.ts';
import { KIND_RULES } from '../../../apps/krate-demo/src/project/kinds.ts';
import { indexCatalog } from '../../../apps/krate-demo/src/validator/catalog.ts';
import { indexSchema, visibleIn } from '../../../apps/krate-demo/src/validator/presentation-state.ts';
import { followView } from '../../../apps/krate-demo/src/validator/presentation-walk.ts';
import { releaseModel, resolveSegment } from '../../../apps/krate-demo/src/validator/timeline.ts';
import { listTree } from '../../../apps/krate-demo/tests/helpers/listing.ts';
import { breakProject, copyProject, plantProject } from './planted-project.mjs';
import { missingItems } from './trial-rules.mjs';

let temp;
let planted;

before(async () => {
  temp = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-planted-project-'));
  planted = await plantProject(path.join(temp, 'planted'));
});
after(() => fs.rmSync(temp, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));

const inProject = (project, file) => path.join(project.dir, ...file.split('/'));
const textOf = (project, file) => fs.readFileSync(inProject(project, file), 'utf8');
const jsonOf = (project, file) => JSON.parse(textOf(project, file));
const logFile = (segmentId) => `execution/segments/${segmentId}/execution-log.json`;
const open = (project) => openProject(project.dir, { env: project.env });
const linesOf = async (project) => (await (await open(project)).status()).lines;
const readinessOf = async (project) =>
  createNarrationImporter().readiness({ pm: await open(project), demo: jsonOf(project, 'demo.json') });

/** [{ segment, log }] of the demo file's segments, through the application's reader. */
const logsOf = (project) => jsonOf(project, 'demo.json').segments
  .map((segment) => ({ segment, log: readExecutionLog(textOf(project, logFile(segment.id))) }));

function theRunRecord(project) {
  const runs = fs.readdirSync(inProject(project, 'execution/runs'));
  assert.equal(runs.length, 1);
  const file = `execution/runs/${runs[0]}/run-record.json`;
  return { file, record: readRunRecord(textOf(project, file)) };
}

/** Every file below the copy's root with its hash. */
const hashesOf = (project) => new Map(listTree(project.root).filter((e) => e.kind === 'file').map((e) => [e.path, e.sha256]));
function changedFiles(from, to) {
  return [...new Set([...from.keys(), ...to.keys()])].filter((name) => from.get(name) !== to.get(name)).sort();
}

test('the planted project is real: the application reads it and finds nothing to do', async () => {
  const { record } = theRunRecord(planted);
  assert.equal(record.state, 'completed');

  const lines = await linesOf(planted);
  // Every kind but the files of a preset export (Phase 22) and the optional ones (Phase 23): nothing was exported with a
  // preset here, and no shot needs element areas.
  const kinds = KIND_RULES.filter((r) => r.keyedBy !== 'publishing-preset' && r.optional !== true).map((r) => r.kind);
  assert.equal(kinds.length, 12);
  assert.deepEqual([...new Set(lines.map((l) => l.kind))].sort(), kinds.sort());
  assert.deepEqual(lines.filter((l) => l.state !== 'current'), []);

  const readiness = await readinessOf(planted);
  assert.deepEqual(readiness.exportRefusals, []);
  assert.equal(readiness.previewAllowed, true);
  assert.deepEqual(readiness.segments.map((s) => s.result), ['fits', 'fits']);

  for (const { segment, log } of logsOf(planted)) {
    assert.equal(log.segment.id, segment.id);
    assert.equal(log.outcome, 'completed');
    const file = path.join(temp, `capture-${segment.id}.json`);
    fs.writeFileSync(file, JSON.stringify(log.capture));
    assert.equal(readCaptureRecord(file).outcome, 'completed');
  }
});

test('the planted demo file has every point the trial asks for', () => {
  const app = { indexCatalog, resolveSegment, releaseModel, indexSchema, visibleIn, followView };
  const snapshot = readSnapshot(inProject(planted, 'metadata/plugin-metadata.json'));
  assert.deepEqual(missingItems(jsonOf(planted, 'demo.json'), snapshot, { manualSha256: planted.manualSha256 }, app), []);
});

test('it holds what the checks read: the execution logs', () => {
  const demoSha256 = sha256Hex(textOf(planted, 'demo.json'));
  const bundle = bundleSha256(planted.module);
  const host = sha256Hex(fs.readFileSync(planted.hostExe));
  const changed = new Set();
  const logs = logsOf(planted);
  assert.equal(logs.length, 2);

  for (const { segment, log } of logs) {
    assert.equal(log.demoSha256, demoSha256);
    assert.equal(log.pluginBuild.bundleSha256, bundle);
    assert.equal(log.host.exeSha256, host);

    // Every action of the file, at its place in the recording.
    assert.deepEqual(log.actions.map((a) => a.type), segment.actions.map((a) => a.type));
    const { contentStartSample } = log.take;
    assert.equal(log.capture.content.startSample, contentStartSample);
    for (const a of log.actions) {
      assert.equal(a.status, 'ok');
      assert.equal(a.started.absoluteSample, contentStartSample + a.started.sample);
      assert.equal(a.ended.absoluteSample, contentStartSample + a.ended.sample);
    }

    const changes = log.actions.filter((a) => a.type === 'set_parameter');
    assert.equal(changes.length, 1);
    for (const a of changes) {
      const action = segment.actions[Number(a.path.split('/').at(-1))];
      changed.add(action.parameterId);
      assert.equal(a.after.confirmed, true);
      assert.equal(a.after.value, action.value);
      assert.notEqual(a.before.value, a.after.value);
    }

    // The MIDI, and the upload that carried it.
    const notes = log.actions.filter((a) => a.type === 'midi');
    assert.ok(notes.length > 0);
    for (const a of notes) {
      assert.deepEqual(a.midi.map((e) => e.type), ['noteOn', 'noteOff']);
      for (const e of a.midi) assert.equal(e.absoluteSample, contentStartSample + e.sample);
      const carriers = log.uploads.filter((u) => u.actionPaths.includes(a.path));
      assert.equal(carriers.length, 1);
      assert.ok(carriers[0].result.accepted >= a.midi.length);
    }
    for (const a of changes) assert.ok(log.uploads.some((u) => u.actionPaths.includes(a.path)));

    const audio = log.capture.checks.find((c) => c.name === 'audio');
    assert.equal(audio.pass, true);
    assert.ok(audio.message.endsWith(', audible where expected'));
    assert.ok(log.capture.checks.every((c) => c.pass));
    assert.ok(Object.values(log.cleanup).every((step) => step.result === 'ok'));
  }
  assert.equal(changed.size, 2);
});

test('it holds what the checks read: the run configuration and the host session', async () => {
  const read = await readRunConfiguration(planted.dir);
  assert.equal(read.ok, true);
  const { seeds } = read.configuration;
  assert.equal(seeds.length, 1);
  assert.ok(seeds[0].sessionStartKeys.length > 0);

  const { record } = theRunRecord(planted);
  assert.equal(record.runConfigurationSha256, read.sha256);
  assert.equal(record.demoSha256, sha256Hex(textOf(planted, 'demo.json')));
  assert.equal(record.hostSessions.length, 1);
  const session = record.hostSessions[0].record;
  assert.equal(session.hostSha256, sha256Hex(fs.readFileSync(planted.hostExe)));
  assert.deepEqual(session.seeds.map((s) => s.relativePath), seeds.map((s) => s.relativePath));
  for (const s of session.seeds) assert.equal(s.sha256Before, s.sha256After);

  const logs = logsOf(planted);
  assert.deepEqual(record.segments.map((s) => s.id), logs.map(({ segment }) => segment.id));
  for (const { log } of logs) {
    assert.equal(log.runId, record.runId);
    assert.equal(log.runConfigurationSha256, read.sha256);
    assert.deepEqual(log.runConfiguration, read.configuration);
    assert.ok(record.segments[log.segment.index].attempts.some((a) => a.attemptId === log.attemptId));
  }
});

test('it holds what the checks read: the narration script and the provenance', async () => {
  const demo = jsonOf(planted, 'demo.json');
  const script = JSON.parse(fs.readFileSync(path.join(planted.scriptDir, 'narration-script.json'), 'utf8'));
  assert.deepEqual(script.segments.map((s) => [s.narrationSegmentId, s.text]), demo.narration.map((n) => [n.id, n.text]));
  assert.ok(fs.existsSync(path.join(planted.scriptDir, 'narration-script.txt')));

  assert.equal(demo.demoType, 'short_feature_walkthrough');
  const { provenance } = (await open(planted)).trace({ kind: 'final-video' });
  assert.equal(provenance.manualSha256, planted.manualSha256);
  assert.equal(provenance.model, planted.model);
  assert.match(planted.manualSha256, /^[0-9a-f]{64}$/);
  assert.notEqual(planted.model.trim(), '');
});

test('a copy is the same project in another folder', async () => {
  const copy = await copyProject(planted, path.join(temp, 'copy'));
  assert.notEqual(copy.dir, planted.dir);
  assert.deepEqual(new Map(listTree(copy.dir).map((e) => [e.path, e.sha256])),
    new Map(listTree(planted.dir).map((e) => [e.path, e.sha256])));
  assert.ok(copy.scriptDir.startsWith(copy.root));
  assert.ok(fs.existsSync(path.join(copy.scriptDir, 'narration-script.json')));
  assert.deepEqual((await linesOf(copy)).filter((l) => l.state !== 'current'), []);
});

test('a break stays one break', async () => {
  const last = jsonOf(planted, 'demo.json').segments.at(-1);
  const log = logFile(last.id);
  const change = last.actions.findIndex((a) => a.type === 'set_parameter');
  const original = hashesOf(planted);
  let copies = 0;

  /** Breaks a fresh copy; the files that changed, by their path below the copy's root. */
  const breakCopy = async (edit) => {
    copies += 1;
    const copy = await copyProject(planted, path.join(temp, `break-${copies}`));
    const before = hashesOf(copy);
    await breakProject(copy, edit);
    return { copy, changed: changedFiles(before, hashesOf(copy)) };
  };
  const nothingStale = async (copy) => assert.deepEqual((await linesOf(copy)).filter((l) => l.state !== 'current'), []);

  // An artifact: the file and the manifest. What was made from it is current again, so nothing else is wrong.
  const confirmed = await breakCopy({ file: log, at: `/actions/${change}/after/confirmed`, value: false });
  assert.deepEqual(confirmed.changed, [`project/${log}`, 'project/project.json']);
  const expected = jsonOf(planted, log);
  expected.actions[change].after.confirmed = false;
  assert.deepEqual(readExecutionLog(textOf(confirmed.copy, log)), expected);
  await nothingStale(confirmed.copy);

  // The value may be made from the old one.
  const failed = await breakCopy({ file: log, at: '/capture/checks',
    value: (checks) => checks.map((c) => (c.name === 'audio' ? { ...c, message: 'every sample finite' } : c)) });
  assert.equal(jsonOf(failed.copy, log).capture.checks.find((c) => c.name === 'audio').message, 'every sample finite');
  await nothingStale(failed.copy);

  // A file that is no artifact, a file beside the project, and the manifest itself: that file alone.
  const { file: runRecord } = theRunRecord(planted);
  const unseeded = await breakCopy({ file: runRecord, at: '/hostSessions/0/record/seeds', value: [] });
  assert.deepEqual(unseeded.changed, [`project/${runRecord}`]);
  assert.deepEqual(theRunRecord(unseeded.copy).record.hostSessions[0].record.seeds, []);
  const script = await breakCopy({ file: '../script/narration-script.json', at: '/segments/1/text', value: 'Another text.' });
  assert.deepEqual(script.changed, ['script/narration-script.json']);
  const model = await breakCopy({ file: 'project.json', at: '/provenance/model', value: '' });
  assert.deepEqual(model.changed, ['project/project.json']);
  assert.equal((await open(model.copy)).trace({ kind: 'final-video' }).provenance.model, '');
  await nothingStale(model.copy);

  // `undefined` takes the member away.
  const noSeeds = await breakCopy({ file: 'run-configuration.json', at: '/seeds', value: undefined });
  assert.deepEqual(noSeeds.changed, ['project/run-configuration.json']);
  assert.equal(Object.hasOwn(jsonOf(noSeeds.copy, 'run-configuration.json'), 'seeds'), false);

  // The voice that needs more time than the recording can be frozen for.
  const voice = `voice/${last.narrationSegmentId}.json`;
  const long = await breakCopy({ file: voice, at: '/wav/durationMs', value: 60_000 });
  assert.deepEqual(long.changed, [`project/${voice}`]);
  assert.deepEqual((await readinessOf(long.copy)).segments.map((s) => s.result), ['fits', 'does_not_fit']);

  // A break that changes nothing, or that names no member, is a mistake in the case.
  await assert.rejects(breakCopy({ file: log, at: `/actions/${change}/after/confirmed`, value: true }), /changes nothing/);
  await assert.rejects(breakCopy({ file: log, at: '/actions/99/after/confirmed', value: false }), /no member/);
  await assert.rejects(breakCopy({ file: log, at: '/cleanup/typo', value: 1 }), /no member/);

  assert.deepEqual(changedFiles(original, hashesOf(planted)), []); // the original was never touched
});
