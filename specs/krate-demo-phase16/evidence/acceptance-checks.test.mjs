// Tests for acceptance-checks.mjs (specs/krate-demo-phase16 tasks.md T033; plan sections 3.12 and 7.7; spec SC-011, R14).
// Run: node --test specs/krate-demo-phase16/evidence/acceptance-checks.test.mjs
// Starts nothing: no plugin, host, recorder or FFmpeg. The project is planted once; every case breaks a copy of its own.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test, { after, before } from 'node:test';

import { APP_MODULES, collectFacts, evaluate, PLANNED, projectState } from './acceptance-checks.mjs';
import { loadApp, sha256File, writeJson } from './lane-common.mjs';
import { breakProject, copyProject, plantProject } from './planted-project.mjs';

const OTHER_HASH = '0'.repeat(64);

let temp;
let app;
let planted;
let inputs; // without the two members that name a folder: see inputsOf
let copies; // of a run whose three regenerations went well
let last; // the last segment of the demo file, and where its changes and its notes are
let copyCount = 0;

const inProject = (project, file) => path.join(project.dir, ...file.split('/'));
const jsonOf = (project, file) => JSON.parse(fs.readFileSync(inProject(project, file), 'utf8'));
const logFile = (segmentId) => `execution/segments/${segmentId}/execution-log.json`;
const open = (project) => app.openProject(project.dir);
const runRecordFile = (project) => `execution/runs/${fs.readdirSync(inProject(project, 'execution/runs'))[0]}/run-record.json`;

function newCopy() {
  copyCount += 1;
  return copyProject(planted, path.join(temp, `copy-${copyCount}`));
}

const inputsOf = (project) => ({ ...inputs, scriptDir: project.scriptDir, traceFile: path.join(project.root, 'trace.json') });

/** What the acceptance script does before it collects: the final video's trace goes into the record folder. */
const storeTrace = async (project) =>
  writeJson(inputsOf(project).traceFile, (await open(project)).trace({ kind: 'final-video' }));

const collect = (project) => collectFacts(project.dir, inputsOf(project), app);
const failedIds = (checks) => checks.filter((c) => !c.pass).map((c) => c.id).sort();
const detailOf = (checks, id) => JSON.stringify(checks.find((c) => c.id === id).detail);

/** What the child processes of a run without a fault said. */
function goodRan() {
  const frame = (file, index, ms, value) => ({ file: `frames/${file}.png`, sha256: 'a'.repeat(64), index, ms, value });
  const maps = { dependencies: { ajv: '8.20.0' }, devDependencies: { vitest: '1.0.0' } };
  const names = ['init', 'metadata', 'validate', 'export-pack', 'narration-script', 'import-voice', 'run', 'preview', 'export'];
  return {
    noAi: { selfTest: 0, scripts: 0 },
    dependencies: { base: maps, now: structuredClone(maps) },
    planted: { validate: 1, run: 1, export: 1, runs: [], hosts: [] },
    restored: { validate: 0, run: 0 },
    commands: names.map((command, i) => ({ command, exitCode: 0, startedMs: 1000 * i, endedMs: 1000 * i + 900 })),
    previewBytes: 1234,
    frames: ['output.gain', 'output.bypass'].map((parameterId, i) => ({ parameterId, segmentId: `segment-${i}`,
      before: frame(`${i}-before`, 10, 166.7, 0.5), after: frame(`${i}-after`, 60, 1000, 0.25) })),
    hostRules: 0,
    video: { problem: null, durationMs: 15_000 },
    regen: { voice: { importVoice: 0, export: 0 }, text: { validate: 0, importVoice: 0, export: 0 },
      segment: { run: 0, export: 0 }, gate: { planted: 1, restored: 0 } },
    hosts: { before: ['17@2026-12-25T10:00:00'], after: ['17@2026-12-25T10:00:00'] },
    listings: { identical: true, lines: ['identical'] },
  };
}

/** Another take of one segment, as `run --segment` leaves it: three new artifacts and one more run. */
async function recordAgain(project, segmentId, { runId = '20261225T100000Z-beef' } = {}) {
  const pm = await open(project);
  const log = jsonOf(project, logFile(segmentId));
  fs.writeFileSync(inProject(project, logFile(segmentId)), `${JSON.stringify({ ...log, reason: null, endedAt: '2026-12-25T10:00:00.000Z' })}\n`);
  for (const kind of ['execution-log', 'screen-recording', 'plugin-audio']) {
    const file = app.expectedPath(kind, segmentId);
    if (kind !== 'execution-log') fs.appendFileSync(inProject(project, file), 'x');
    await pm.record({ kind, key: segmentId, path: file });
  }
  addRun(project, runId);
}

function addRun(project, runId) {
  const record = jsonOf(project, runRecordFile(project));
  fs.mkdirSync(inProject(project, `execution/runs/${runId}`), { recursive: true });
  fs.writeFileSync(inProject(project, `execution/runs/${runId}/run-record.json`), JSON.stringify({ ...record, runId }));
}

before(async () => {
  temp = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-acceptance-checks-'));
  app = await loadApp(APP_MODULES);
  planted = await plantProject(path.join(temp, 'planted'));
  await storeTrace(planted);

  const demo = jsonOf(planted, 'demo.json');
  const segment = demo.segments.at(-1);
  last = { id: segment.id, narrationId: segment.narrationSegmentId,
    change: segment.actions.findIndex((a) => a.type === 'set_parameter') };
  inputs = {
    data: { segmentEdit: { segmentId: last.id, actionIndex: last.change, member: 'value', value: 0.5 } },
    demoSha256: sha256File(inProject(planted, 'demo.json')),
    runConfigurationSha256: sha256File(inProject(planted, 'run-configuration.json')),
    trial: { schemaVersion: 1, manualSha256: planted.manualSha256 },
    v16: { schemaVersion: 1, files: demo.narration.map(({ id }) => ({ narrationId: id,
      sha256: jsonOf(planted, `voice/${id}.json`).source.sha256 })) },
    bundleSha256: app.bundleSha256(planted.module),
    hostSha256: sha256File(planted.hostExe),
  };

  const { readiness } = await collect(planted);
  const same = await projectState(planted.dir, app);
  const edited = await newCopy();
  await recordAgain(edited, last.id);
  copies = {
    voice: { before: same, after: same, readiness }, text: { before: same, after: same, readiness },
    segment: { before: same, after: await projectState(edited.dir, app), readiness },
  };
});
after(() => fs.rmSync(temp, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));

// ---- the plan ---------------------------------------------------------------------------------------------------------

test('PLANNED has every check of plan section 3.12, each named after its step or group', () => {
  assert.deepEqual(Object.keys(PLANNED).sort(), ['gate.no_ai', 'gate.planted', 'gate.restored', 'cmd.all', 'cmd.preview_first',
    's1.manual', 's2.build', 's2.seeds', 's3.parameters', 's4.frames', 's4.input', 's5.midi', 's6.capture', 's7.script',
    's8.voice', 's9.video', 'fit', 'artifacts', 'trace', 'regen.voice', 'regen.text', 'regen.segment', 'regen.gate', 'cleanup',
    'system'].sort());
  for (const [id, title] of Object.entries(PLANNED)) {
    assert.match(id, /^(?:(?:s[1-9]|gate|cmd|regen)\.[a-z_]+|fit|artifacts|trace|cleanup|system)$/);
    assert.ok(title.trim() !== '', id);
  }
});

test('the planted project passes', async () => {
  const checks = evaluate({ project: await collect(planted), copies, ran: goodRan() });
  assert.deepEqual(checks.filter((c) => c.pass !== true), []);
  assert.deepEqual(checks.map((c) => c.id), Object.keys(PLANNED));
});

test('nothing collected fails every check, and nothing throws', () => {
  for (const facts of [{}, { project: null, copies: null, ran: null }, { project: {}, copies: {}, ran: {} }]) {
    assert.deepEqual(failedIds(evaluate(facts)), Object.keys(PLANNED).sort());
  }
});

// ---- one planted fault per case (plan section 7.7) --------------------------------------------------------------------

const lastLog = () => logFile(last.id);
const editChecks = (name, change) => (checks) => checks.map((c) => (c.name === name ? { ...c, ...change(c) } : c));
const audioFails = editChecks('audio', () => ({ pass: false }));
const breakLog = (at, value) => (copy) => breakProject(copy, { file: lastLog(), at, value });
const breakRun = (at, value) => (copy) => breakProject(copy, { file: runRecordFile(copy), at, value });
const breakScript = (at, value) => (copy) => breakProject(copy, { file: '../script/narration-script.json', at, value });
/** The upload that carries the last segment's notes. */
const breakUpload = (value) => (copy) => breakLog('/uploads/0/result', value)(copy);
const refused = { refused: { name: 'schedule_refused', message: 'planted' } };

const FAULTS = [
  ['provenance with another manual hash', ['s1.manual'],
    (copy) => breakProject(copy, { file: 'project.json', at: '/provenance/manualSha256', value: OTHER_HASH })],
  ['provenance with an empty model', ['s1.manual'],
    (copy) => breakProject(copy, { file: 'project.json', at: '/provenance/model', value: '' })],
  ['a log of another bundle', ['s2.build'], breakLog('/pluginBuild/bundleSha256', OTHER_HASH)],
  ['a log of another host', ['s2.build'], breakLog('/host/exeSha256', OTHER_HASH)],
  ['no run configuration in the project', ['s2.seeds'], (copy) => fs.rmSync(inProject(copy, 'run-configuration.json'))],
  ['another run configuration than the data file\'s', ['s2.seeds'],
    (copy) => breakProject(copy, { file: 'run-configuration.json', at: '/seeds/0/content', value: '{}\n' })],
  ['a run under another run configuration', ['s2.seeds'], breakRun('/runConfigurationSha256', OTHER_HASH)],
  ['a host session without seeds', ['s2.seeds'], breakRun('/hostSessions/0/record/seeds', [])],
  ['a seed that changed', ['s2.seeds'], breakRun('/hostSessions/0/record/seeds/0/sha256After', OTHER_HASH)],
  ['a host session without a record', ['s2.seeds'], breakRun('/hostSessions/0/record', null)],
  ['the second parameter is not confirmed', ['s3.parameters'],
    (copy) => breakLog(`/actions/${last.change}/after/confirmed`, false)(copy)],
  ['the second parameter\'s action failed', ['s3.parameters'],
    (copy) => breakLog(`/actions/${last.change}/status`, 'failed')(copy)],
  ['an upload that the host refused', ['s5.midi'], breakUpload(refused)],
  ['an upload that was not sent', ['s5.midi'], breakUpload('not_sent')],
  ['an upload with fewer accepted entries than note events', ['s5.midi'], breakUpload((r) => ({ ...r, accepted: 1 }))],
  ['a MIDI action that no upload carries', ['s5.midi'], breakLog('/uploads', [])],
  ['a log for another demo file', ['s5.midi'], breakLog('/demoSha256', OTHER_HASH)],
  ['an audio check that measured no sound', ['s5.midi'],
    breakLog('/capture/checks', editChecks('audio', () => ({ message: '480000 frames, every sample finite' })))],
  // Step 6 asks for every check.
  ['an audio check that failed', ['s5.midi', 's6.capture'], breakLog('/capture/checks', audioFails)],
  ['a recording that is not completed', ['s6.capture'],
    breakLog('/capture', (capture) => ({ ...capture, outcome: 'failed', category: 'frames_dropped' }))],
  ['another failed check of the recording', ['s6.capture'], breakLog('/capture/checks', (checks) => {
    const other = checks.find((c) => c.name !== 'audio').name;
    return editChecks(other, () => ({ pass: false }))(checks);
  })],
  ['a script without the last entry', ['s7.script'], breakScript('/segments/1', undefined)],
  ['a script with another text', ['s7.script'], breakScript('/segments/1/text', 'Another text.')],
  ['a voice from another file than V16\'s', ['s8.voice'],
    (copy) => breakProject(copy, { file: `voice/${last.narrationId}.json`, at: '/source/sha256', value: OTHER_HASH })],
  ['a voice longer than the recording can be frozen for', ['fit'],
    (copy) => breakProject(copy, { file: `voice/${last.narrationId}.json`, at: '/wav/durationMs', value: 60_000 })],
  ['an artifact that is not recorded', ['artifacts'], (copy) => {
    const at = jsonOf(copy, 'project.json').artifacts.findIndex((e) => e.kind === 'screen-recording' && e.key === last.id);
    return breakProject(copy, { file: 'project.json', at: `/artifacts/${at}`, value: undefined });
  }],
  ['a whole kind that is not recorded', ['artifacts'], (copy) => {
    const at = jsonOf(copy, 'project.json').artifacts.findIndex((e) => e.kind === 'subtitles');
    return breakProject(copy, { file: 'project.json', at: `/artifacts/${at}`, value: undefined });
  }],
  ['an artifact without one of its inputs', ['artifacts'], (copy) => {
    const at = jsonOf(copy, 'project.json').artifacts.findIndex((e) => e.kind === 'final-video');
    return breakProject(copy, { file: 'project.json', at: `/artifacts/${at}/inputs/0`, value: undefined });
  }],
  ['an artifact that was modified', ['artifacts'],
    (copy) => fs.appendFileSync(inProject(copy, app.expectedPath('screen-recording', last.id)), 'x')],
  ['a cleanup step that failed', ['cleanup'], breakLog('/cleanup/stateReset/result', 'failed')],
];

for (const [name, wanted, plant] of FAULTS) {
  test(`planted fault: ${name}`, async () => {
    const copy = await newCopy();
    await plant(copy);
    await storeTrace(copy); // after the fault, as the script does: the trace of the project as it is
    const checks = evaluate({ project: await collect(copy), copies, ran: goodRan() });
    assert.deepEqual(failedIds(checks), [...wanted].sort(), JSON.stringify(checks.filter((c) => !c.pass)));
  });
}

test('planted fault: no trace stored, or one of another state', async () => {
  const copy = await newCopy();
  assert.deepEqual(failedIds(evaluate({ project: await collect(copy), copies, ran: goodRan() })), ['trace']);

  const trace = (await open(copy)).trace({ kind: 'final-video' });
  writeJson(inputsOf(copy).traceFile, { ...trace, root: { ...trace.root, sha256: OTHER_HASH } });
  assert.deepEqual(failedIds(evaluate({ project: await collect(copy), copies, ran: goodRan() })), ['trace']);
});

test('a segment without a log is a fact and fails', async () => {
  const copy = await newCopy();
  fs.rmSync(inProject(copy, lastLog()));
  await storeTrace(copy);
  const project = await collect(copy);
  assert.deepEqual(project.segments.map((s) => s.id), jsonOf(copy, 'demo.json').segments.map((s) => s.id));
  assert.equal(project.segments.at(-1).log, null);

  const checks = evaluate({ project, copies, ran: goodRan() });
  // The build, the recording and the artifact, and each other check whose evidence was in that log: the second parameter,
  // the segment's notes, its cleanup, and whether its narration fits a recording that nobody has.
  assert.deepEqual(failedIds(checks), ['artifacts', 'cleanup', 'fit', 's2.build', 's3.parameters', 's5.midi', 's6.capture']);
  for (const id of ['s2.build', 's5.midi', 's6.capture', 'cleanup']) assert.match(detailOf(checks, id), new RegExp(last.id), id);
});

test('a log of another version is no log', async () => {
  const copy = await newCopy();
  const log = jsonOf(copy, lastLog());
  fs.writeFileSync(inProject(copy, lastLog()), JSON.stringify({ ...log, schemaVersion: 2 }));
  const { log: read, problem } = (await collect(copy)).segments.at(-1);
  assert.equal(read, null);
  assert.match(problem, /schemaVersion 2, this build reads 1/);
});

// ---- what the child processes said ------------------------------------------------------------------------------------

/** Every member of `ran`, and the checks that need it. A list is one member. */
const NEEDED_BY = {
  'noAi.selfTest': ['gate.no_ai'], 'noAi.scripts': ['gate.no_ai'],
  'dependencies.base': ['gate.no_ai'], 'dependencies.now': ['gate.no_ai'],
  'planted.validate': ['gate.planted'], 'planted.run': ['gate.planted'], 'planted.export': ['gate.planted'],
  'planted.runs': ['gate.planted'], 'planted.hosts': ['gate.planted'],
  'restored.validate': ['gate.restored'], 'restored.run': ['gate.restored'],
  commands: ['cmd.all', 'cmd.preview_first', 's9.video'], previewBytes: ['cmd.preview_first'],
  frames: ['s4.frames'], hostRules: ['s4.input'],
  'video.problem': ['s9.video'], 'video.durationMs': ['s9.video'],
  'regen.voice.importVoice': ['regen.voice'], 'regen.voice.export': ['regen.voice'],
  'regen.text.validate': ['regen.text'], 'regen.text.importVoice': ['regen.text'], 'regen.text.export': ['regen.text'],
  'regen.segment.run': ['regen.segment'], 'regen.segment.export': ['regen.segment'],
  'regen.gate.planted': ['regen.gate'], 'regen.gate.restored': ['regen.gate'],
  'hosts.before': ['cleanup'], 'hosts.after': ['cleanup'],
  'listings.identical': ['system'],
};
// Whole maps, and the listing's lines, which are evidence for a reader only.
const NOT_SPLIT = ['dependencies.base', 'dependencies.now'];
const NO_VERDICT = ['listings.lines'];

function membersOf(value, prefix = '') {
  return Object.entries(value).flatMap(([name, v]) => {
    const at = `${prefix}${name}`;
    return typeof v !== 'object' || v === null || Array.isArray(v) || NOT_SPLIT.includes(at) ? [at] : membersOf(v, `${at}.`);
  });
}
function without(ran, member) {
  const names = member.split('.');
  const name = names.pop();
  delete names.reduce((node, n) => node[n], ran)[name];
  return ran;
}

test('a missing fact fails its check', async () => {
  const project = await collect(planted);
  assert.deepEqual(membersOf(goodRan()).filter((m) => !NO_VERDICT.includes(m)).sort(), Object.keys(NEEDED_BY).sort());
  for (const [member, wanted] of Object.entries(NEEDED_BY)) {
    assert.deepEqual(failedIds(evaluate({ project, copies, ran: without(goodRan(), member) })), [...wanted].sort(), member);
  }
  for (const [name, id] of [['voice', 'regen.voice'], ['text', 'regen.text'], ['segment', 'regen.segment']]) {
    assert.deepEqual(failedIds(evaluate({ project, copies: { ...copies, [name]: undefined }, ran: goodRan() })), [id]);
    for (const part of ['before', 'after', 'readiness']) {
      const broken = { ...copies, [name]: { ...copies[name], [part]: undefined } };
      assert.deepEqual(failedIds(evaluate({ project, copies: broken, ran: goodRan() })), [id], `${name}.${part}`);
    }
  }
});

test('a child process that said something else fails its check', async () => {
  const project = await collect(planted);
  const command = (ran, name) => ran.commands.find((c) => c.command === name);
  const cases = [
    ['a hit of the no-AI check', ['gate.no_ai'], (r) => { r.noAi.scripts = 1; }],
    ['another dependency than at the phase base', ['gate.no_ai'], (r) => { r.dependencies.now.dependencies.other = '1.0.0'; }],
    ['the planted file accepted', ['gate.planted'], (r) => { r.planted.export = 0; }],
    ['the planted file refused as a usage error', ['gate.planted'], (r) => { r.planted.run = 2; }],
    ['a run folder of the planted file', ['gate.planted'], (r) => { r.planted.runs = ['20261225T100000Z-beef']; }],
    ['a host for the planted file', ['gate.planted'], (r) => { r.planted.hosts = ['18@2026-12-25T10:00:00']; }],
    ['the right file refused', ['gate.restored'], (r) => { r.restored.validate = 1; }],
    ['a command that never ran', ['cmd.all'], (r) => { r.commands = r.commands.filter((c) => c.command !== 'export-pack'); }],
    ['a command that failed', ['cmd.all'], (r) => { command(r, 'narration-script').exitCode = 1; }],
    ['an export that failed', ['cmd.all', 's9.video'], (r) => { command(r, 'export').exitCode = 4; }],
    ['a preview after the export', ['cmd.preview_first'], (r) => { command(r, 'preview').endedMs = 9999; }],
    ['an empty preview', ['cmd.preview_first'], (r) => { r.previewBytes = 0; }],
    ['one frame pair', ['s4.frames'], (r) => { r.frames.pop(); }],
    ['two pairs of one parameter', ['s4.frames'], (r) => { r.frames[1].parameterId = r.frames[0].parameterId; }],
    ['a pair with a problem', ['s4.frames'], (r) => { r.frames[1] = { parameterId: 'output.bypass', problem: 'no frame' }; }],
    ['a pair without its second frame', ['s4.frames'], (r) => { delete r.frames[1].after.sha256; }],
    ['a host source that could send input', ['s4.input'], (r) => { r.hostRules = 1; }],
    ['a video that failed its check', ['s9.video'], (r) => { r.video.problem = 'the width is 1, expected 2'; }],
    ['a video shorter than the content', ['s9.video'], (r) => { r.video.durationMs = 7999; }],
    ['an export refused after a new voice', ['regen.voice'], (r) => { r.regen.voice.export = 1; }],
    ['the planted file exported in the copy', ['regen.gate'], (r) => { r.regen.gate.planted = 0; }],
    ['a host left running', ['cleanup'], (r) => { r.hosts.after.push('99@2026-12-25T11:00:00'); }],
    ['another system folder', ['system'], (r) => { r.listings = { identical: false, lines: ['changed: x'] }; }],
  ];
  for (const [name, wanted, change] of cases) {
    const ran = goodRan();
    change(ran);
    assert.deepEqual(failedIds(evaluate({ project, copies, ran })), [...wanted].sort(), name);
  }
  // A host that ended while the script ran is not its doing.
  assert.deepEqual(failedIds(evaluate({ project, copies, ran: { ...goodRan(), hosts: { before: ['17@x'], after: [] } } })), []);
});

// ---- the regeneration checks ------------------------------------------------------------------------------------------

test('projectState names the runs, their sessions and every replay artifact', async () => {
  const state = await projectState(planted.dir, app);
  assert.equal(state.runs.length, 1);
  assert.equal(state.sessions.length, 1);
  assert.equal(state.replay.length, 6); // two segments, three kinds
  for (const r of state.replay) {
    assert.match(r.recorded, /^[0-9a-f]{64}$/);
    assert.equal(r.onDisk, r.recorded);
  }
});

test('the regeneration checks', async () => {
  const project = await collect(planted);
  const first = jsonOf(planted, 'demo.json').segments[0].id;

  /** The failed IDs when `change` happened in the copy between the two states. */
  const judged = async (name, change) => {
    const copy = await newCopy();
    const from = await projectState(copy.dir, app);
    await change(copy);
    const state = { before: from, after: await projectState(copy.dir, app), readiness: project.readiness };
    return failedIds(evaluate({ project, copies: { ...copies, [name]: state }, ran: goodRan() }));
  };
  const audio = (segmentId) => app.expectedPath('plugin-audio', segmentId);
  const otherByte = (copy) => {
    const file = inProject(copy, audio(last.id));
    const data = fs.readFileSync(file);
    data[data.length - 1] ^= 1;
    fs.writeFileSync(file, data);
  };
  const otherHash = (copy) => {
    const at = jsonOf(copy, 'project.json').artifacts.findIndex((e) => e.kind === 'plugin-audio' && e.key === last.id);
    return breakProject(copy, { file: 'project.json', at: `/artifacts/${at}/sha256`, value: OTHER_HASH });
  };

  for (const name of ['voice', 'text']) {
    const id = `regen.${name}`;
    assert.deepEqual(await judged(name, () => {}), [], name);
    assert.deepEqual(await judged(name, (copy) => addRun(copy, '20261225T100000Z-beef')), [id], 'a new run');
    assert.deepEqual(await judged(name, (copy) => fs.mkdirSync(inProject(copy, 'execution/runs/20261225T100000Z-beef'))), [id],
      'a new folder without a record');
    assert.deepEqual(await judged(name, breakRun('/hostSessions', (s) => [...s, { ...s[0], number: 2 }])), [id], 'a new session');
    assert.deepEqual(await judged(name, otherByte), [id], 'one byte on disk');
    assert.deepEqual(await judged(name, otherHash), [id], 'a hash in the manifest');
  }

  assert.deepEqual(await judged('segment', (copy) => recordAgain(copy, last.id)), []);
  assert.deepEqual(await judged('segment', async (copy) => {
    await recordAgain(copy, last.id);
    await recordAgain(copy, first);
  }), ['regen.segment'], 'a second segment');
  assert.deepEqual(await judged('segment', (copy) => addRun(copy, '20261225T100000Z-beef')), ['regen.segment'],
    'the changed segment was not recorded');
  assert.deepEqual(await judged('segment', () => {}), ['regen.segment'], 'nothing happened');
});

test('a change that is too long is named as the cause, not the application', async () => {
  const project = await collect(planted);
  const copy = await newCopy();
  await breakProject(copy, { file: `voice/${last.narrationId}.json`, at: '/wav/durationMs', value: 60_000 });
  const { readiness } = await collect(copy);
  for (const name of ['voice', 'text']) {
    const checks = evaluate({ project, copies: { ...copies, [name]: { ...copies[name], readiness } }, ran: goodRan() });
    assert.deepEqual(failedIds(checks), [`regen.${name}`]);
    assert.match(detailOf(checks, `regen.${name}`), /the change is too long for the recording, this is no fault of the application/);
  }
});

// ---- the module -------------------------------------------------------------------------------------------------------

test('collecting changes nothing in the project', async () => {
  const listing = () => fs.readdirSync(planted.root, { recursive: true, withFileTypes: true }).filter((e) => e.isFile())
    .map((e) => path.join(e.parentPath, e.name)).sort().map((file) => [file, sha256File(file)]);
  const from = listing();
  await collect(planted);
  await projectState(planted.dir, app);
  assert.deepEqual(listing(), from);
});

test('no plugin name in the module, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(new URL('../../../plugins/', import.meta.url), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`a file for ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['acceptance-checks.mjs', 'acceptance-checks.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(new URL(file, import.meta.url), 'utf8')), [], file);
  }
});
