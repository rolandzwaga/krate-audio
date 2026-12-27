// Tests for lane-h18.mjs (specs/krate-demo-phase18 tasks.md T028; plan 3.9 and 7.4; spec SC-014 and SC-019).
// Run: node --test specs/krate-demo-phase18/evidence/lane-h18.test.mjs
// A planted repository, temporary folder and voice folder per case, all in the OS temporary folder, for an invented plugin.
// Every child process is played by a double that leaves the files of a planted finished project behind, so no plugin, host,
// recorder or FFmpeg starts. The checks, the application's readers and requireReady are the real ones.
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test, { after, before } from 'node:test';

import { breakProject } from '../../krate-demo-phase16/evidence/planted-project.mjs';
import { abs, APP_DIR, headCommit, laneRecords, loadApp, MAIN_TS, PHASE_TREE } from './lane-common.mjs';
import { expectedVisibleChanges, main, notificationMode, shownMoments } from './lane-h18.mjs';

const app = await loadApp({
  'src/engine/jobs.ts': ['readRunRecord'],
  'src/metadata/snapshot.ts': ['readSnapshot'],
  'src/narration/importer.ts': ['createNarrationImporter'],
  'src/project/kinds.ts': ['expectedPath'],
  'tests/helpers/assembly-project.ts': ['buildAssemblyProject'],
  'tests/helpers/fake-ffmpeg.ts': ['fakeFfmpeg'],
});

const sha256 = (data) => crypto.createHash('sha256').update(data).digest('hex');
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
function writeFile(file, content) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof content === 'string' ? content : `${JSON.stringify(content, null, 2)}\n`);
}
function editJson(file, change) {
  const value = readJson(file);
  change(value);
  writeFile(file, value);
}
const inside = (dir, relative) => path.join(dir, ...relative.split('/'));
// Every file below `dir` with its content, by relative path; links are not followed.
const tree = (dir) => Object.fromEntries(fs.readdirSync(dir, { recursive: true, withFileTypes: true })
  .filter((d) => d.isFile()).map((d) => path.join(d.parentPath, d.name)).sort()
  .map((file) => [path.relative(dir, file).replaceAll('\\', '/'), fs.readFileSync(file, 'latin1')]));

// By real path: the application stores real paths, and the temporary folder can be a short name.
const ROOT = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-h18-')));
after(() => fs.rmSync(ROOT, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
const BASE = path.join(ROOT, 'base');
const TOOLS = { ffmpeg: 'planted/ffmpeg.exe', ffprobe: 'planted/ffprobe.exe' };

const EVIDENCE = 'specs/later-phase/evidence';
const CONFIGURATION = `${EVIDENCE}/projects/alpha/run-configuration.json`;
const LANE_DATA = `${EVIDENCE}/projects/alpha/lane-data.json`;
const DEMONSTRATION = 'planted/examples/walkthrough.json';
const HOST = `${PHASE_TREE}/bin/Release/demo_host.exe`;
const BUNDLE = `${PHASE_TREE}/VST3/Release/Alpha.vst3`;
const PLUGIN = `${BUNDLE}/Contents/x86_64-win/Alpha.vst3`;
const BUILD_RECORD = `${laneRecords('alpha', 'b16')}/result.json`;
const CACHE = 'VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF\nVSTWORK_INSTALL_PRESETS:BOOL=OFF\n';
const AUDIBLE = 'audible where expected';
const PASSAGE_LOG = 'execution/segments/passage/execution-log.json';
const SOUND_LOG = 'execution/segments/sound/execution-log.json';

let planted; // the finished project: { dir, env, scriptDir, runId }
let demo;
let snapshot;
let caseCount = 0;

// ---- the planted finished project -----------------------------------------------------------------------------------------

const wait = (durationMs) => ({ type: 'wait', durationMs });
const show = (action, elementId) => ({ type: 'presentation', action, ...(elementId === undefined ? {} : { elementId }) });

// Silent: a control lit, a panel opened over it, the hidden highlight cleared, the panel closed. Four actions, three of
// which show.
const PASSAGE = [show('highlight', 'controls.gain_control'), wait(1000), show('expand', 'controls.tone_panel'), wait(1000),
  show('clear_all_highlights'), wait(1000), show('collapse', 'controls.tone_panel'), wait(1000)];
const SOUND = [{ type: 'midi', action: 'play_note', note: 48, velocity: 100, durationMs: 3000 }, wait(1000),
  { type: 'set_parameter', parameterId: 'output.gain', value: 0.25, rampDurationMs: 500 }, wait(2000),
  { type: 'set_parameter', parameterId: 'output.bypass', value: 1 }, wait(3000)];

const checkIndex = (log, name) => log.capture.checks.findIndex((c) => c.name === name);

/** The attempts of a segment in the run record: all but the last failed and counted as a retry. */
const attemptsOf = (runId, index, count) => Array.from({ length: count }, (_, i) => {
  const attemptId = `${runId}-${index}-${i + 1}`;
  const last = i === count - 1;
  return { attemptId, attempt: i + 1, dir: `execution/runs/${runId}/${attemptId}`, outcome: last ? 'completed' : 'failed',
    category: last ? null : 'capture_failed', reason: last ? null : 'frames_dropped', countsAsRetry: !last, hostSessionNumber: 1,
    logPath: `execution/runs/${runId}/${attemptId}/execution-log.json` };
});

async function plantFinished(root) {
  fs.mkdirSync(root, { recursive: true });
  snapshot = structuredClone(app.readSnapshot(path.join(APP_DIR, 'tests/fixtures/demo-files/fixture-reference/plugin-metadata.json')));
  snapshot.presentation.schema.elements.push({ actions: ['highlight', 'clear_highlight'], id: 'controls.bypass_control',
    label: 'Bypass', parent: 'main.controls_tab', relatedParameters: ['output.bypass'], type: 'control' });
  // The fixture has no factory preset. A plugin ships some, and the lane refuses a snapshot without one.
  snapshot.adapter.presets.push({ path: 'C:\\planted\\One.vstpreset', presetId: 'preset.planted.one', sha256: sha256('one') });
  const project = await app.buildAssemblyProject(root, { snapshot,segments: [['passage', PASSAGE], ['sound', SOUND]]
    .map(([id, actions]) => ({ id, actions, voice: { durationMs: 2500 }, recording: false })) });

  // Before the recordings, whose logs hold the hash of the file.
  editJson(project.paths.runConfiguration, (c) => {
    c.seeds = [{ relativePath: 'Vendor/Alpha/update_state.json', content: '{"last": 0}\n', sessionStartKeys: ['last'] }];
  });
  await project.editDemo((d) => d);
  for (const [id, seen] of [['passage', 3], ['sound', 0]]) {
    await project.recordSegment(id, { holds: [], startSample: 96_000 });
    const file = app.expectedPath('execution-log', id);
    editJson(inside(project.dir, file), (log) => {
      const ui = log.capture.checks[checkIndex(log, 'ui_updates')];
      ui.measured = { ...ui.measured, seen, missed: 0 };
      if (id === 'sound') log.capture.checks[checkIndex(log, 'audio')].message += `, ${AUDIBLE}`;
      // As a real log names FFmpeg below the user's profile.
      log.capture.tools.ffmpeg.path = path.join(ROOT, 'Some User', 'links', 'ffmpeg.exe');
    });
    await (await project.open()).pm.record({ kind: 'execution-log', key: id, path: file });
  }
  await project.recordAssembled();

  const { runId, demoSha256, runConfigurationSha256 } = readJson(inside(project.dir, PASSAGE_LOG));
  const record = {
    ...readJson(path.join(APP_DIR, 'contracts/execution/fixtures/valid/run-record/completed.json')),
    runId, demoSha256, runConfigurationSha256, segmentIds: ['passage', 'sound'],
    // The first one needed the one retry that is allowed.
    segments: [['passage', 2], ['sound', 1]].map(([id, count], index) =>
      ({ id, index, outcome: 'completed', category: null, reason: null, attempts: attemptsOf(runId, index, count) })),
  };
  app.readRunRecord(JSON.stringify(record)); // throws when the application would refuse it
  writeFile(inside(project.dir, `execution/runs/${runId}/run-record.json`), record);
  const scriptDir = path.join(root, 'script');
  await app.createNarrationImporter().writeScript(await project.open(), scriptDir);
  return { dir: project.dir, env: project.env, scriptDir, runId };
}

before(async () => {
  planted = await plantFinished(path.join(ROOT, 'planted'));
  demo = readJson(path.join(planted.dir, 'demo.json'));
  const at = (relative) => inside(path.join(BASE, 'repository'), relative);
  writeFile(at(`${EVIDENCE}/acceptance-alpha.json`), {
    schemaVersion: 1, plugin: 'alpha', bundle: BUNDLE, host: HOST, sidecar: 'planted/metadata.json', runConfiguration: CONFIGURATION,
    manual: { file: 'planted/manual.html', url: 'https://example.com/manual.html' },
    demoFile: null, trialRecord: null, segmentEdit: null, narrationEdit: null,
  });
  writeFile(at(LANE_DATA), {
    schemaVersion: 1, generationTest: 'tests/host-real/metadata-alpha.test.ts', snapshotFolder: 'planted/snapshot',
    demonstration: DEMONSTRATION, coveredHighlight: { segmentId: 'passage', clearsWithoutVisibleChange: 1 },
  });
  for (const [from, to] of [['run-configuration.json', CONFIGURATION], ['demo.json', DEMONSTRATION]]) {
    fs.mkdirSync(path.dirname(at(to)), { recursive: true });
    fs.copyFileSync(path.join(planted.dir, from), at(to));
  }
  writeFile(at('planted/metadata.json'), {});
  writeFile(at(HOST), 'host');
  writeFile(at(PLUGIN), 'plugin');
  writeFile(at(`${PHASE_TREE}/CMakeCache.txt`), CACHE);
  writeFile(at(BUILD_RECORD), {
    schemaVersion: 1, lane: 'b16', plugin: 'alpha', head: 'c'.repeat(40), pass: true,
    binaries: { host: { path: HOST, sha256: sha256('host') }, plugin: { path: PLUGIN, sha256: sha256('plugin') } },
  });
  for (const { id } of demo.narration) writeFile(path.join(BASE, 'My Voices', 'takes', `${id}.wav`), `the voice ${id}`);
});

// ---- the double of every child process ------------------------------------------------------------------------------------

const BEFORE_VOICES = ['init', 'metadata', 'validate', 'narration-script'];
const optionOf = (args, name) => args[args.indexOf(name) + 1];

/** What each command of the application leaves behind. */
const COMMANDS = {
  init(dir, args, p) {
    assert.equal(fs.existsSync(dir), false, 'init makes the project');
    assert.equal(optionOf(args, '--module'), inside(p.repoRoot, BUNDLE));
    writeFile(path.join(dir, 'project.json'), {});
  },
  metadata(dir, args, p) {
    assert.deepEqual(fs.readFileSync(path.join(dir, 'run-configuration.json')), fs.readFileSync(p.at(CONFIGURATION)), 'the seeds');
    assert.equal(optionOf(args, '--host'), inside(p.repoRoot, HOST));
    assert.equal(optionOf(args, '--sidecar'), inside(p.repoRoot, 'planted/metadata.json'));
    fs.cpSync(path.join(planted.dir, 'metadata'), path.join(dir, 'metadata'), { recursive: true });
  },
  validate: (dir, args, p) =>
    assert.deepEqual(fs.readFileSync(path.join(dir, 'demo.json')), fs.readFileSync(p.at(DEMONSTRATION)), 'byte for byte'),
  'narration-script': (dir, args) => fs.cpSync(planted.scriptDir, optionOf(args, '--out'), { recursive: true }),
  'import-voice': (dir, args, p, cwd) => assert.equal(path.resolve(cwd, optionOf(args, '--from')), p.voices),
  run: (dir) => fs.cpSync(planted.dir, dir, { recursive: true }),
  preview() {},
  export() {},
  status() {},
};

/** `fail` gives a child another exit code, by its name; `then` runs after one that did its work. */
function double(p, { fail = {}, then = {} } = {}) {
  const play = async (exe, args, { cwd, env, log, clean = (s) => s } = {}) => {
    const name = exe === TOOLS.ffprobe ? 'frame times' : exe === TOOLS.ffmpeg ? 'frame' : args[0];
    p.children.push({ name, exe, args, cwd, env });
    const exitCode = fail[name] ?? 0;
    // The commands of prepare are not told the voice folder.
    const read = BEFORE_VOICES.includes(name) ? p.repoRoot : p.voices;
    let stdout = `${name} read ${read} and ${read.replaceAll('\\', '/')} and ${JSON.stringify(read)}, ${p.home}\\links\n`;
    if (exitCode === 0) {
      if (exe === 'app') await COMMANDS[name](args[1], args, p, cwd);
      if (name === 'frame times') {
        // Five milliseconds late: an index divided by the rate is not the frame's time.
        stdout = JSON.stringify({ frames: Array.from({ length: 700 },
          (_, i) => ({ best_effort_timestamp_time: (i / 60 + 0.005).toFixed(6) })) });
      }
      if (name === 'frame') writeFile(args.at(-1), `picture ${optionOf(args, '-i')} ${optionOf(args, '-vf')}`);
      await then[name]?.(args[1]);
    }
    const end = { label: name, exitCode, timedOut: false, wallMs: 1, stdout: clean(stdout),
      stderr: clean(exitCode === 0 ? '' : `planted end of ${name} at ${cwd}\n`) };
    if (log !== undefined) writeFile(log, `${end.stdout}${end.stderr}`);
    return end;
  };
  const mainFile = path.join(APP_DIR, MAIN_TS);
  return {
    runApp: (label, args, options) => play('app', args, { ...options, cwd: APP_DIR }),
    runChild: (label, exe, args, options) => (args[0] === mainFile ? play('app', args.slice(1), options) : play(exe, args, options)),
  };
}

/** Plays ffprobe and the full decode. The fake looks for the assembly in the folder above its own, as in a render. */
function videoTool(p, options) {
  const { run } = app.fakeFfmpeg(options);
  return (job, clock) => {
    p.children.push({ name: 'video tool', ...job });
    return run({ ...job, cwd: path.join(job.cwd, 'work'),
      args: job.args.map((arg) => (arg.endsWith('.mp4') ? `../${arg}` : arg)) }, clock);
  };
}

// ---- a case ---------------------------------------------------------------------------------------------------------------

function plant() {
  caseCount += 1;
  const dir = path.join(ROOT, `case-${caseCount}`);
  fs.cpSync(BASE, dir, { recursive: true });
  const repoRoot = path.join(dir, 'repository');
  const p = { dir, repoRoot, scratch: path.join(dir, 'tmp', 'phase'), voices: path.join(dir, 'My Voices', 'takes'),
    home: path.join(ROOT, 'Some User'), at: (relative) => inside(repoRoot, relative), lines: [], children: [], seams: {} };
  p.data = p.at(`${EVIDENCE}/acceptance-alpha.json`);
  p.records = p.at(`${EVIDENCE}/records/lane-h18`);
  p.project = path.join(p.scratch, 'alpha', 'lane-h18', 'project');
  p.judgement = path.join(p.records, 'judgement.md');
  p.result = () => readJson(path.join(p.records, 'result.json'));
  p.main = (argv, options = {}) => {
    p.lines.length = 0;
    p.children.length = 0;
    return main(argv, {
      say: (line) => p.lines.push(line), repoRoot, scratch: p.scratch, home: p.home, ...double(p, options),
      runTool: videoTool(p, options.video), gitDiffQuiet: () => 0, hosts: () => [], busy: () => null,
      desktop: async () => 'QUNS_ACCEPTS_NOTIFICATIONS', notifications: async () => 'PriorityOnly', tools: () => TOOLS, ...p.seams,
    });
  };
  p.prepare = (options) => p.main(['prepare', p.data], options);
  p.run = (options) => p.main(['run', p.data, '--voices', p.voices], options);
  p.judge = (...more) => p.main(['judge', p.data, ...more]);
  // Fills in every row of judgement.md; `change` may give another end of a row, by its number.
  p.answer = (change = () => undefined) => {
    let row = 0;
    const lines = fs.readFileSync(p.judgement, 'utf8').split('\n').map((line) => (/^\| (?:parameter|covered)-\d \|/.test(line)
      ? line.replace(/\|\s*\|\s*\|$/, `| ${change(row++) ?? 'pass | seen in both frames'} |`) : line));
    writeFile(p.judgement, lines.join('\n'));
    return row;
  };
  return p;
}

async function prepared(options) {
  const p = plant();
  assert.equal(await p.prepare(options), 0, p.lines.join('\n'));
  return p;
}

/** A planted run in which every check passes, before the judgement. */
async function recorded() {
  const p = await prepared();
  assert.equal(await p.run(), 1, p.lines.join('\n'));
  assert.equal(p.result().verdict, 'pending-judgement', p.lines.join('\n'));
  return p;
}

const failedIds = (result) => result.checks.filter((c) => !c.pass).map((c) => c.id);
const callsOf = (p) => p.children.map((c) => c.name);

// ---- prepare and run ------------------------------------------------------------------------------------------------------

test('prepare: the unchanged commands in order, the script\'s path and one file name per narration entry', async () => {
  const p = await prepared();
  assert.deepEqual(callsOf(p), ['init', 'metadata', 'validate', 'narration-script']);
  const output = p.lines.join('\n');
  assert.ok(output.includes(path.join(p.scratch, 'alpha', 'lane-h18', 'script', 'narration-script.txt')), output);
  assert.equal(demo.narration.length, 2);
  for (const { id, text } of demo.narration) assert.ok(p.lines.some((l) => l.includes(`${id}.wav`) && l.includes(text)), output);
  assert.match(p.lines.at(-1), /^lane-h18: PASS /);
  // The children's temporary folder is the lane's own.
  const tmp = path.join(p.scratch, 'alpha', 'lane-h18', 'tmp');
  for (const { env } of p.children) assert.deepEqual([env.TEMP, env.TMP], [tmp, tmp]);
});

test('prepare: a command that fails gives exit 1 with its name, and run is refused after it', async () => {
  for (const [name, count] of [['metadata', 2], ['validate', 3], ['narration-script', 4]]) {
    const p = plant();
    assert.equal(await p.prepare({ fail: { [name]: 1 } }), 1);
    assert.equal(p.children.length, count);
    assert.match(p.lines.at(-1), new RegExp(`^lane-h18: FAIL .*cmd\\.${name}`));
    assert.ok(p.lines.some((line) => line.includes(`planted end of ${name}`)), 'its output is shown');
    assert.equal(await p.run(), 2);
    assert.match(p.lines.at(-1), /run prepare first/);
  }
});

test('a snapshot without factory presets: prepare ends with exit 2 after metadata, and run is refused after it', async () => {
  const p = plant();
  const withoutPresets = (dir) => editJson(path.join(dir, 'metadata', 'plugin-metadata.json'), (s) => { s.adapter.presets = []; });
  assert.equal(await p.prepare({ then: { metadata: withoutPresets } }), 2, p.lines.join('\n'));
  assert.match(p.lines.at(-1), /^lane-h18: refused: .*no factory preset/);
  assert.deepEqual(callsOf(p), ['init', 'metadata']);
  assert.ok(!fs.existsSync(path.join(p.project, 'demo.json')) && !fs.existsSync(path.join(p.records, 'prepare.json')));
  assert.equal(await p.run(), 2);
  assert.match(p.lines.at(-1), /run prepare first/);
  assert.deepEqual(p.children, []);
});

test('run: all checks pass, exit 1 with "pending judgement", and the record', async () => {
  const p = await recorded();
  assert.deepEqual(callsOf(p).slice(0, 5), ['import-voice', 'run', 'preview', 'export', 'status']);
  assert.match(p.lines.at(-1), /^lane-h18: pending judgement: /);
  const result = p.result();
  assert.equal(Object.keys(result)[0], 'schemaVersion');
  const video = inside(p.project, 'render/final-demo.mp4');
  const { schemaVersion, lane, plugin, head, demoSha256, verdict, pass } = result;
  assert.deepEqual({ schemaVersion, lane, plugin, head, demoSha256, verdict, pass }, { schemaVersion: 1, lane: 'h18', plugin: 'alpha',
    head: headCommit(), demoSha256: sha256(fs.readFileSync(p.at(DEMONSTRATION))), verdict: 'pending-judgement', pass: false });
  assert.equal(result.video.file, video);
  assert.equal(result.video.sha256, sha256(fs.readFileSync(video)));
  // Every command of FR-025, those of prepare too.
  const commands = ['init', 'metadata', 'validate', 'narration-script', 'import-voice', 'run', 'preview', 'export', 'status'];
  assert.deepEqual(result.commands.map((c) => c.command), commands);
  assert.deepEqual(result.checks.map((c) => c.id), [...commands.map((c) => `cmd.${c}`), 'attempts', 'artifacts', 'video', 'r1.missed',
    'r1.seen', 'audio', 'cleanup', 'frames']);
  const files = Object.keys(tree(p.records));
  for (const { log } of result.commands) assert.ok(files.includes(log), log);
  for (const name of ['ffprobe.json', 'execution-log.json', 'judgement.md']) assert.ok(files.includes(name), name);
  assert.equal(readJson(path.join(p.records, 'execution-log.json')).segment.id, 'passage');
  assert.deepEqual(files.filter((name) => /\.(?:mp4|mkv|wav)$/i.test(name)), []);
  assert.equal(await p.run(), 2, 'a recorded project is not recorded over');
  assert.match(p.lines.at(-1), /run prepare again/);
});

test('import-voice starts in the voice folder with --from ., so no argument names the folder', async () => {
  const p = await recorded();
  const { args, cwd } = p.children.find((c) => c.name === 'import-voice');
  assert.equal(cwd, p.voices);
  assert.deepEqual(args, ['import-voice', p.project, '--from', '.']);
  for (const c of p.children) assert.doesNotMatch(c.args.join(' '), /My Voices/i, c.name);
});

test('run: a command that fails ends it; every later check counts as failed', async () => {
  const p = await prepared();
  assert.equal(await p.run({ fail: { preview: 4 } }), 1);
  assert.deepEqual(callsOf(p), ['import-voice', 'run', 'preview']);
  assert.match(p.lines.at(-1), /^lane-h18: FAIL cmd\.preview, cmd\.export, cmd\.status, attempts, artifacts/);
  assert.equal(p.result().verdict, 'failed');
});

// ---- one planted fault each -----------------------------------------------------------------------------------------------

const editProject = (file, at, value) => (dir) => breakProject({ dir, env: planted.env }, { file, at, value });
const checkOf = (file, name) => checkIndex(readJson(inside(planted.dir, file)), name);
const FAULTS = {
  'a segment with a third attempt': ['attempts', /passage: 3 attempts/, () => ({ then: { run: (dir) =>
    editJson(inside(dir, `execution/runs/${planted.runId}/run-record.json`), (r) => {
      r.segments[0].attempts = attemptsOf(planted.runId, 0, 3);
    }) } })],
  'a missing artifact kind': ['artifacts', /subtitles/, () => ({ then: { export: (dir) =>
    editJson(path.join(dir, 'project.json'), (m) => { m.artifacts = m.artifacts.filter((a) => a.kind !== 'subtitles'); }) } })],
  'a deleted artifact': ['artifacts', /plugin-audio:sound: missing/, () => ({ then: { export: (dir) =>
    fs.rmSync(inside(dir, 'media/segments/sound/plugin-audio.wav')) } })],
  'another width of the video': ['video', /width.*1280/, () => ({ video: { editProbe: (a) => { a.streams[0].width = 1280; } } })],
  'another frame rate of the video': ['video', /30\/1/, () => ({ video: { editProbe: (a) => { a.streams[0].r_frame_rate = '30/1'; } } })],
  'another codec of the video': ['video', /hevc/, () => ({ video: { editProbe: (a) => { a.streams[0].codec_name = 'hevc'; } } })],
  'another sample rate of the video': ['video', /44100/, () => ({ video: { editProbe: (a) => { a.streams[1].sample_rate = '44100'; } } })],
  // Only the application's own check sees it.
  'a video that does not decode': ['video', /exit status/, () => ({ video: { on: { 'full decode': () => ({ exitCode: 1 }) } } })],
  'one visible change too many': ['r1.seen', /4 visible changes seen, 3 expected/, () => ({ then: { run:
    editProject(PASSAGE_LOG, `/capture/checks/${checkOf(PASSAGE_LOG, 'ui_updates')}/measured/seen`, 4) } })],
  'a missed visible change': ['r1.missed', /1 visible change/, () => ({ then: { run:
    editProject(PASSAGE_LOG, `/capture/checks/${checkOf(PASSAGE_LOG, 'ui_updates')}/measured/missed`, 1) } })],
  'notes that were not listened for': ['audio', /segment sound/, () => ({ then: { run:
    editProject(SOUND_LOG, `/capture/checks/${checkOf(SOUND_LOG, 'audio')}/message`, (m) => m.replace(`, ${AUDIBLE}`, '')) } })],
  'notes that were not heard': ['audio', /segment sound/, () => ({ then: { run:
    editProject(SOUND_LOG, `/capture/checks/${checkOf(SOUND_LOG, 'audio')}/pass`, false) } })],
  'a cleanup step that failed': ['cleanup', /segment sound.*notesReleased/, () => ({ then: { run:
    editProject(SOUND_LOG, '/cleanup/notesReleased/result', 'failed') } })],
  'a frame that cannot be made': ['frames', /parameter-1/, () => ({ fail: { frame: 1 } })],
};
for (const [name, [id, detail, options]] of Object.entries(FAULTS)) {
  test(`run fails ${id} for ${name}`, async () => {
    const p = await prepared();
    assert.equal(await p.run(options()), 1);
    const result = p.result();
    assert.deepEqual(failedIds(result), [id], p.lines.join('\n'));
    assert.match(JSON.stringify(result.checks.find((c) => c.id === id).detail), detail);
    assert.match(p.lines.at(-1), new RegExp(`^lane-h18: FAIL ${id.replace('.', '\\.')} `));
    assert.deepEqual([result.verdict, result.pass], ['failed', false]);
    // No judgement saves it.
    if (fs.existsSync(p.judgement)) p.answer();
    assert.equal(await p.judge(), 1);
    assert.match(p.lines.at(-1), /^lane-h18: FAIL run/);
    assert.equal(p.result().pass, false);
  });
}

test('run fails cleanup for a host process that is left, and does not end it', async () => {
  const p = await prepared();
  let ended = false;
  p.seams.hosts = () => (ended ? ['19@left'] : []);
  assert.equal(await p.run({ then: { status: () => { ended = true; } } }), 1);
  assert.deepEqual(failedIds(p.result()), ['cleanup']);
  assert.ok(p.lines.some((line) => /19@left/.test(line)));
});

test('expectedVisibleChanges: presentation actions and page selections, minus the clears that show nothing', () => {
  const segment = { actions: [...PASSAGE, { type: 'select_page', pageId: 'page.a' }, ...SOUND] };
  assert.equal(expectedVisibleChanges(segment, { segmentId: 'passage', clearsWithoutVisibleChange: 1 }), 4);
  assert.equal(expectedVisibleChanges(segment, { segmentId: 'passage', clearsWithoutVisibleChange: 2 }), 3);
  assert.equal(expectedVisibleChanges(segment, null), 5);
});

test('coveredHighlight null: the first segment is read, nothing is subtracted, and only the parameter pairs are judged', async () => {
  const p = plant();
  editJson(p.at(LANE_DATA), (d) => { d.coveredHighlight = null; });
  assert.equal(await p.prepare(), 0, p.lines.join('\n'));
  assert.equal(await p.run(), 1);
  const result = p.result();
  assert.deepEqual(failedIds(result), ['r1.seen']);
  assert.match(JSON.stringify(result.checks.find((c) => c.id === 'r1.seen').detail), /3 visible changes seen, 4 expected/);
  assert.deepEqual(result.frames.map((f) => f.id), ['parameter-1', 'parameter-2']);
});

// ---- the frames -----------------------------------------------------------------------------------------------------------

test('the frames: two changes of different parameters, and four of the covered passage', async () => {
  const p = await recorded();
  const { frames } = p.result();
  assert.deepEqual(frames.map((f) => [f.id, f.segmentId]), [['parameter-1', 'sound'], ['parameter-2', 'sound'],
    ['covered-1', 'passage'], ['covered-2', 'passage']]);
  const all = frames.flatMap((f) => [f.first, f.second]);
  const made = p.children.filter((c) => c.name === 'frame');
  assert.equal(made.length, 8);
  all.forEach(({ file, sha256: hash, index, ms }, i) => {
    assert.equal(optionOf(made[i].args, '-vf'), `select=eq(n\\,${index})`);
    assert.equal(sha256(fs.readFileSync(path.join(p.records, file))), hash);
    assert.match(file, /^frames\/.*\.png$/);
    assert.ok(Math.abs(ms - (index * 1000 / 60 + 5)) < 0.01, `frame ${index} at ${ms} ms`);
  });
  // The content starts at 2000 ms - 198.19 ms of the recording; the panel opens 1000 ms later and the clear follows after 2000 ms.
  const start = 2000 - 198.19;
  const [lit, open, beforeClear, afterClear] = all.slice(4).map((f) => f.ms - start);
  assert.ok(lit >= 500 && lit < 1000, `highlighted at ${lit}`);
  assert.ok(open >= 1500 && open < 2000, `open at ${open}`);
  assert.ok(beforeClear > open && beforeClear < 2000, `before the clear at ${beforeClear}`);
  assert.ok(afterClear >= 2500 && afterClear < 3000, `after the clear at ${afterClear}`);
});

test('shownMoments: a demonstration without two visible changes, or without the passage, is refused by prepare', async () => {
  const laneData = { coveredHighlight: { segmentId: 'passage', clearsWithoutVisibleChange: 1 } };
  assert.equal(shownMoments(demo, snapshot, laneData).length, 4);
  const without = (change) => {
    const other = structuredClone(demo);
    change(other);
    return () => shownMoments(other, snapshot, laneData);
  };
  assert.throws(without((d) => { d.segments[1].actions = d.segments[1].actions.filter((a) => a.parameterId !== 'output.bypass'); }), /1 parameter/);
  for (const action of ['highlight', 'expand', 'clear_all_highlights']) {
    assert.throws(without((d) => { d.segments[0].actions = d.segments[0].actions.filter((a) => a.action !== action); }), /segment passage/);
  }

  const p = plant();
  editJson(p.at(LANE_DATA), (d) => { d.coveredHighlight.segmentId = 'sound'; });
  assert.equal(await p.prepare(), 1);
  assert.match(p.lines.at(-1), /^lane-h18: FAIL frames /);
});

// ---- the judgement --------------------------------------------------------------------------------------------------------

test('judge: a passed judgement prints the video\'s path and SHA-256 and exits 0 without a question', async () => {
  const p = await recorded();
  const { video } = p.result();
  assert.equal(p.answer(), 4);
  assert.equal(await p.judge(), 0, p.lines.join('\n'));
  assert.deepEqual(p.children, [], 'it starts nothing');
  const output = p.lines.join('\n');
  assert.ok(output.includes(video.file) && output.includes(video.sha256), output);
  assert.doesNotMatch(output, /\?/);
  assert.match(p.lines.at(-1), /^lane-h18: PASS /);
  assert.deepEqual([p.result().verdict, p.result().pass], ['passed', true]);
});

test('judge: a missing, an unfilled and a failed judgement each give exit 1 and name the check', async () => {
  const p = await recorded();
  const open = fs.readFileSync(p.judgement, 'utf8');
  const judged = async (verdict, pattern) => {
    assert.equal(await p.judge(), 1, p.lines.join('\n'));
    assert.match(p.lines.at(-1), /^lane-h18: FAIL judge /);
    assert.match(p.lines.join('\n'), pattern);
    assert.deepEqual([p.result().verdict, p.result().pass], [verdict, false]);
  };
  await judged('pending-judgement', /parameter-1: not filled in/);
  const answered = async (change, verdict, pattern) => {
    writeFile(p.judgement, open);
    p.answer(change);
    await judged(verdict, pattern);
  };
  await answered((i) => (i === 2 ? 'fail | the panel is not open' : undefined), 'failed', /covered-1: fail/);
  await answered((i) => (i === 3 ? 'pass | ' : undefined), 'pending-judgement', /covered-2: no reason/);
  await answered((i) => (i === 0 ? 'perhaps | not sure' : undefined), 'pending-judgement', /parameter-1: not filled in/);

  writeFile(p.judgement, open);
  p.answer();
  const full = fs.readFileSync(p.judgement, 'utf8');
  writeFile(p.judgement, full.split('\n').filter((l) => !l.startsWith('| covered-2 ')).join('\n'));
  await judged('pending-judgement', /covered-2: no row/);
  writeFile(p.judgement, full.replace(p.result().frames[0].first.sha256, '0'.repeat(64)));
  await judged('pending-judgement', /parameter-1: .*other frames/);
  fs.rmSync(p.judgement);
  await judged('pending-judgement', /judgement\.md is missing/);

  // A picture that was changed after the run.
  writeFile(p.judgement, full);
  const picture = path.join(p.records, p.result().frames[0].first.file);
  const bytes = fs.readFileSync(picture);
  fs.appendFileSync(picture, 'x');
  await judged('pending-judgement', /changed since the run/);
  fs.writeFileSync(picture, bytes);
  assert.equal(await p.judge(), 0, p.lines.join('\n'));

  fs.appendFileSync(p.result().video.file, 'x');
  assert.equal(await p.judge(), 1);
  assert.match(p.lines.at(-1), /^lane-h18: FAIL video /);
});

test('judge: without a record of this plugin and version it is refused', async () => {
  const p = plant();
  const refused = async (pattern) => {
    const from = tree(p.dir);
    assert.equal(await p.judge(), 2);
    assert.match(p.lines.at(-1), pattern);
    assert.deepEqual(tree(p.dir), from);
  };
  await refused(/^lane-h18: refused: .*run/);
  writeFile(path.join(p.records, 'result.json'), { schemaVersion: 2 });
  await refused(/schemaVersion 2, this script reads 1/);
  writeFile(path.join(p.records, 'result.json'), { schemaVersion: 1, plugin: 'beta' });
  await refused(/beta/);
});

// ---- the kept copy --------------------------------------------------------------------------------------------------------

test('--keep copies the project and compares, and no record or line names the folder', async () => {
  const p = await recorded();
  p.answer();
  const keep = path.join(p.dir, 'My Videos', 'kept');
  assert.equal(await p.judge('--keep', keep), 0, p.lines.join('\n'));
  const project = tree(p.project);
  assert.deepEqual(tree(keep), project);
  const { keptCopy, pass } = p.result();
  assert.equal(pass, true);
  assert.equal(keptCopy.files, Object.keys(project).length);
  const isClean = () => {
    for (const [name, text] of Object.entries({ ...tree(p.records), output: p.lines.join('\n') })) assert.doesNotMatch(text, /My Videos/i, name);
  };
  isClean();

  const another = path.join(p.dir, 'My Videos', 'second');
  p.seams.beforeCheck = () => {
    fs.appendFileSync(path.join(another, 'demo.json'), 'x');
    fs.rmSync(path.join(another, 'project.json'));
  };
  assert.equal(await p.judge('--keep', another), 1);
  assert.match(p.lines.at(-1), /^lane-h18: FAIL keep /);
  assert.match(p.lines.join('\n'), /demo\.json.*project\.json: missing/s);
  isClean();
  // The judgement stands, and so does the first copy.
  assert.deepEqual([p.result().pass, p.result().keptCopy], [true, keptCopy]);
});

test('--keep is not made before the judgement has passed', async () => {
  const p = await recorded();
  const keep = path.join(p.dir, 'kept');
  assert.equal(await p.judge('--keep', keep), 1);
  assert.equal(fs.existsSync(keep), false);
});

test('--keep refuses a folder that is not empty, inside the repository or inside the temporary folder, by real path', async () => {
  const p = await recorded();
  p.answer();
  const full = path.join(p.dir, 'full');
  writeFile(path.join(full, 'mine.txt'), 'mine');
  const cases = [[full, /not empty/], [path.join(full, 'mine.txt'), /no folder/]];
  for (const [root, what] of [[p.repoRoot, /inside the repository/], [path.dirname(p.scratch), /inside the temporary folder/]]) {
    const link = path.join(p.dir, `way into ${path.basename(root)}`);
    fs.symlinkSync(root, link, 'junction');
    cases.push([path.join(root, 'new'), what], [path.join(link, 'new'), what]);
  }
  const from = tree(p.dir);
  for (const [folder, pattern] of cases) {
    assert.equal(await p.judge('--keep', folder), 2, folder);
    assert.match(p.lines.at(-1), pattern);
    assert.ok(!p.lines.join('\n').includes(path.basename(folder)), 'the folder is not named');
    assert.deepEqual(tree(p.dir), from);
  }
});

// ---- private data ---------------------------------------------------------------------------------------------------------

test('after a passing run no record holds the voice folder in any spelling, nor the user\'s profile', async () => {
  const p = await recorded();
  p.answer();
  assert.equal(await p.judge(), 0);
  const files = tree(p.records);
  const spellings = [p.voices, p.voices.replaceAll('\\', '/'), JSON.stringify(p.voices).slice(1, -1)];
  assert.equal(new Set(spellings).size, 3);
  for (const [name, text] of Object.entries(files)) {
    for (const spelling of spellings) assert.ok(!text.toLowerCase().includes(spelling.toLowerCase()), `${name}: ${spelling}`);
    assert.doesNotMatch(text, /My Voices|Some User/i, name);
  }
  // It was there to be found.
  assert.ok(Object.values(files).some((text) => text.includes('<voices>')));
  assert.match(files['execution-log.json'], /<home>/);

  const failing = await prepared();
  assert.equal(await failing.run({ fail: { 'import-voice': 1 } }), 1);
  assert.doesNotMatch(`${failing.lines.join('\n')}${Object.values(tree(failing.records)).join('\n')}`, /My Voices|Some User/i);
});

// ---- preconditions --------------------------------------------------------------------------------------------------------

/** Exit 2 with the reason in the last line, no child started and not one file other than before. */
async function refused(p, argv, pattern) {
  const from = tree(p.dir);
  assert.equal(await p.main(argv), 2, p.lines.join('\n'));
  assert.match(p.lines.at(-1), /^lane-h18: refused: /);
  assert.match(p.lines.at(-1), pattern);
  assert.doesNotMatch(p.lines.join('\n'), /My Voices/i);
  assert.deepEqual(p.children, []);
  assert.deepEqual(tree(p.dir), from);
}

const NOT_READY = {
  'no run configuration': [/run-configuration\.json/, (p) => fs.rmSync(p.at(CONFIGURATION))],
  'a configuration without a session-start seed': [/sessionStartKeys/, (p) => editJson(p.at(CONFIGURATION), (c) => { delete c.seeds[0].sessionStartKeys; })],
  'no build record': [/run lane B18 first/, (p) => fs.rmSync(p.at(BUILD_RECORD))],
  'a build that did not pass': [/did not pass/, (p) => editJson(p.at(BUILD_RECORD), (r) => { r.pass = false; })],
  'a changed host': [/demo_host\.exe \(host\) changed/, (p) => writeFile(p.at(HOST), 'other')],
  'a changed plugin': [/Alpha\.vst3 \(plugin\) changed/, (p) => writeFile(p.at(PLUGIN), 'other')],
  'changed build inputs': [/changed since the build/, (p) => { p.seams.gitDiffQuiet = () => 1; }],
  'a data file with another host': [/other_host\.exe/, (p) => editJson(p.data, (d) => { d.host = `${PHASE_TREE}/bin/Release/other_host.exe`; })],
  'a data file with another bundle': [/Other\.vst3/, (p) => editJson(p.data, (d) => { d.bundle = `${PHASE_TREE}/VST3/Release/Other.vst3`; })],
  'the bundle switch ON': [/VSTWORK_COPY_TO_VST3_FOLDER/, (p) =>
    writeFile(p.at(`${PHASE_TREE}/CMakeCache.txt`), CACHE.replace('FOLDER:BOOL=OFF', 'FOLDER:BOOL=ON'))],
  'the preset switch ON': [/VSTWORK_INSTALL_PRESETS/, (p) =>
    writeFile(p.at(`${PHASE_TREE}/CMakeCache.txt`), CACHE.replace('PRESETS:BOOL=OFF', 'PRESETS:BOOL=ON'))],
  'another host process': [/another host process/, (p) => { p.seams.hosts = () => ['17@before']; }],
  'a busy machine': [/busy: cl\.exe/, (p) => { p.seams.busy = () => 'cl.exe (pid 5)'; }],
};
for (const [name, [pattern, change]] of Object.entries(NOT_READY)) {
  test(`prepare and run refuse ${name}`, async () => {
    const fresh = plant();
    change(fresh);
    await refused(fresh, ['prepare', fresh.data], pattern);
    const p = await prepared();
    change(p);
    await refused(p, ['run', p.data, '--voices', p.voices], pattern);
  });
}

const moveVoices = (p, folder) => {
  fs.cpSync(p.voices, folder, { recursive: true });
  p.voices = folder;
};
const NO_RUN = {
  'a locked desktop': [/desktop is locked/, (p) => { p.seams.desktop = async () => 'QUNS_NOT_PRESENT'; }],
  'a desktop whose state is unknown': [/not known whether the desktop is unlocked/, (p) => { p.seams.desktop = async () => 'unknown'; }],
  'notifications that are on': [/notifications are on/, (p) => { p.seams.notifications = async () => 'Unrestricted'; }],
  'no FFmpeg': [/ffmpeg not found/, (p) => { p.seams.tools = () => ({ missing: 'ffmpeg not found' }); }],
  'no voice folder': [/no such folder/, (p) => fs.rmSync(p.voices, { recursive: true })],
  'a voice folder inside the repository': [/inside the repository/, (p) => moveVoices(p, p.at('takes'))],
  'a voice folder inside the temporary folder': [/inside the temporary folder/, (p) => moveVoices(p, path.join(p.dir, 'tmp', 'takes'))],
  'a link to a folder inside the repository': [/inside the repository/, (p) => {
    moveVoices(p, p.at('takes'));
    p.voices = path.join(p.dir, 'way in');
    fs.symlinkSync(p.at('takes'), p.voices, 'junction');
  }],
  'a missing voice file': [/passage_voice/, (p) => fs.rmSync(path.join(p.voices, 'passage_voice.wav'))],
  'two voice files for one entry': [/passage_voice/, (p) => writeFile(path.join(p.voices, 'passage_voice.mp3'), 'another')],
  'another demonstration than the prepared one': [/run prepare again/, (p) => editJson(p.at(DEMONSTRATION), (d) => { d.title = 'Another'; })],
  'another run configuration than the prepared one': [/run prepare again/, (p) => editJson(p.at(CONFIGURATION), (c) => { c.retries = 0; })],
  'a prepared project of another commit': [/run prepare again/, (p) => editJson(path.join(p.records, 'prepare.json'), (r) => { r.head = 'd'.repeat(40); })],
  'no prepared project': [/run prepare first/, (p) => fs.rmSync(p.scratch, { recursive: true })],
};
for (const [name, [pattern, change]] of Object.entries(NO_RUN)) {
  test(`run refuses ${name}`, async () => {
    const p = await prepared();
    change(p);
    await refused(p, ['run', p.data, '--voices', p.voices], pattern);
  });
}

test('lane data that names no segment of the demonstration, or no demonstration, is refused', async () => {
  const p = plant();
  editJson(p.at(LANE_DATA), (d) => { d.coveredHighlight.segmentId = 'nowhere'; });
  await refused(p, ['prepare', p.data], /segment nowhere/);
  editJson(p.at(LANE_DATA), (d) => { d.demonstration = 'planted/nothing.json'; });
  await refused(p, ['prepare', p.data], /nothing\.json/);
});

test('usage: exit 2, and no argument is repeated', async () => {
  const p = plant();
  for (const argv of [[], [p.data], ['prepare'], ['prepare', p.voices], ['prepare', p.data, 'more'], ['run', p.data],
    ['run', p.data, '--voices'], ['run', p.voices, '--voices', p.data], ['judge', p.data, '--keep'], ['judge', p.data, '--keep', 'My Voices'],
    ['judge', p.data, p.voices]]) {
    await refused(p, argv, /usage: node specs\/krate-demo-phase18\/evidence\/lane-h18\.mjs/);
  }
});

test('notificationMode: the answer of Windows, and unknown for anything else; unknown is said and does not refuse', async () => {
  const asked = [];
  const mode = (answer) => notificationMode(async (exe, args, options) => {
    asked.push({ exe, args, options });
    if (answer instanceof Error) throw answer;
    return { status: 0, stdout: '', stderr: '', ...answer };
  }, {});
  for (const name of ['Unrestricted', 'PriorityOnly', 'AlarmsOnly']) assert.equal(await mode({ stdout: `${name}\r\n` }), name);
  for (const answer of [{ stdout: 'Other' }, { status: 1, stdout: 'AlarmsOnly' }, { status: null, error: 'timeout' }, new Error('gone')]) {
    assert.equal(await mode(answer), 'unknown');
  }
  assert.equal(asked[0].exe, 'powershell.exe');
  assert.ok(asked[0].options.timeoutMs > 0);

  const p = await prepared();
  p.seams.notifications = async () => 'unknown';
  assert.equal(await p.run(), 1);
  assert.ok(p.lines.some((line) => /not known whether notifications are off/.test(line)));
  assert.equal(p.result().verdict, 'pending-judgement');
});

// ---- names ----------------------------------------------------------------------------------------------------------------

test('no plugin name in the script, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(abs('plugins'), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`a video of ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['lane-h18.mjs', 'lane-h18.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(path.join(import.meta.dirname, file), 'utf8')), [], file);
  }
});
