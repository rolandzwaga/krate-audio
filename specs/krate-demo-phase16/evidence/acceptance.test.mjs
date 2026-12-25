// Tests for acceptance.mjs (specs/krate-demo-phase16 tasks.md T040; plan sections 2.1 and 3.12; spec SC-011 and SC-022).
// Run: node --test specs/krate-demo-phase16/evidence/acceptance.test.mjs
// A planted repository, temporary folder and voice folder per case, all in the OS temporary folder. Every child process is
// played by a double that leaves the files of a planted finished project behind, so no plugin, host, recorder or FFmpeg
// starts. The checks, the readers and `validate` are the real ones.
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test, { after, before } from 'node:test';

import { PLANNED } from './acceptance-checks.mjs';
import { main } from './acceptance.mjs';
import { abs, APP_DIR, loadApp, MAIN_TS } from './lane-common.mjs';
import { breakProject, plantProject } from './planted-project.mjs';
import { fillRecord, plantTrial } from './planted-trial.mjs';
import { recordMarkdown, settle } from './trial-record.mjs';
import { requestText } from './trial-rules.mjs';

const app = await loadApp({
  'src/cli/validate.ts': ['validateCommand'],
  'src/project/index.ts': ['openProject'],
  'src/project/kinds.ts': ['expectedPath'],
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
// Every file below `dir` with its content, by relative path.
const tree = (dir) => Object.fromEntries(fs.readdirSync(dir, { recursive: true, withFileTypes: true })
  .filter((d) => d.isFile()).map((d) => path.join(d.parentPath, d.name)).sort()
  .map((file) => [path.relative(dir, file).replaceAll('\\', '/'), fs.readFileSync(file, 'latin1')]));

// By real path: the application stores real paths, and the temporary folder can be a short name.
const ROOT = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-acceptance-')));
after(() => fs.rmSync(ROOT, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
const BASE = path.join(ROOT, 'base');
const RECORDS = 'specs/krate-demo-phase16/evidence/records';
const TOOLS = { ffmpeg: 'planted/ffmpeg.exe', ffprobe: 'planted/ffprobe.exe' };

let planted;
let env;   // of every command of the application that a case runs
let demo;  // the acceptance file
let known; // the plugin's parameter IDs
let caseCount = 0;

// ---- the planted inputs -------------------------------------------------------------------------------------------------

// Everything one plugin's lane reads, in the repository every case gets a copy of. The trial is finished and confirmed, and
// its last round is the planted project's demo.json.
async function plantInputs(plugin) {
  const at = (relative) => path.join(BASE, 'repository', relative);
  const manual = 'the planted manual';
  const provenance = { manualUrl: 'https://example.com/manual.html', manualSha256: sha256(manual) };
  fs.mkdirSync(at('trials'), { recursive: true });
  const trial = await plantTrial(at('trials'), { plugin, rounds: [{ demo }], finished: false });
  writeFile(path.join(trial, 'manual.html'), manual);
  writeFile(path.join(trial, 'request.md'),
    requestText(provenance).replace('Approximate duration:', 'Approximate duration: about 8 seconds'));
  editJson(path.join(trial, 'trial.json'), (t) => { t.manualSha256 = provenance.manualSha256; });
  settle(trial);
  writeFile(path.join(trial, 'record.md'), recordMarkdown(trial));
  fillRecord(trial);
  const demoFile = path.join(trial, 'rounds', '1', 'demo.json');
  const demoSha256 = sha256(fs.readFileSync(demoFile));
  editJson(path.join(trial, 'trial.json'), (t) => {
    t.finishedAt = '2026-12-25T12:00:00.000Z';
    t.confirmation = { demoSha256, at: '2026-12-25T12:05:00.000Z' };
  });

  const relative = (file) => path.relative(at('.'), file).replaceAll('\\', '/');
  writeFile(at(`acceptance-${plugin}.json`), {
    schemaVersion: 1, plugin, bundle: 'build/A.vst3', host: 'build/host.exe', sidecar: 'planted/metadata.json',
    runConfiguration: `planted/${plugin}/run-configuration.json`, manual: { file: 'planted/manual.html', url: provenance.manualUrl },
    demoFile: relative(demoFile), trialRecord: relative(trial),
    segmentEdit: { segmentId: 'gain', actionIndex: demo.segments[0].actions.findIndex((a) => a.type === 'set_parameter'),
      member: 'value', value: 0.5 },
    narrationEdit: { narrationId: demo.narration[1].id, text: 'Another text, about as long.' },
  });
  fs.cpSync(path.join(planted.dir, 'run-configuration.json'), at(`planted/${plugin}/run-configuration.json`));
  writeFile(at(`${RECORDS}/lane-b16-${plugin}/result.json`), {
    schemaVersion: 1, lane: 'b16', plugin, head: 'a'.repeat(40), pass: true,
    binaries: { host: { path: 'build/host.exe', sha256: 'b'.repeat(64) },
      plugin: { path: 'build/A.vst3/Contents/x86_64-win/A.vst3', sha256: 'b'.repeat(64) } },
  });
  writeFile(at(`${RECORDS}/lane-v16-${plugin}/record.json`), {
    schemaVersion: 1, lane: 'v16', plugin, head: 'a'.repeat(40), demoSha256, trialRecord: relative(trial), pass: true,
    files: demo.narration.map(({ id, text }, i) => ({ narrationId: id, text, name: `${id}.wav`, bytes: 8,
      sha256: sha256(`source ${i + 1}`), durationMs: 2500, kept: false })),
  });
}

before(async () => {
  planted = await plantProject(path.join(ROOT, 'planted'));
  env = { ...planted.env };
  for (const name of Object.keys(env)) {
    if (/^(?:APPDATA|LOCALAPPDATA|ProgramData|TEMP|TMP)$/i.test(name)) env[name] = path.join(ROOT, 'settings');
  }
  demo = readJson(path.join(planted.dir, 'demo.json'));
  known = new Set(readJson(path.join(planted.dir, 'metadata/plugin-metadata.json')).authoring.parameters.map((p) => p.id));
  const build = path.join(BASE, 'repository', 'build');
  fs.cpSync(planted.module, path.join(build, 'A.vst3'), { recursive: true });
  fs.cpSync(planted.hostExe, path.join(build, 'host.exe'));
  writeFile(path.join(BASE, 'repository', 'planted', 'metadata.json'), {});
  demo.narration.forEach(({ id }, i) => {
    // The planted voice records name the hashes of these texts.
    assert.equal(readJson(path.join(planted.dir, 'voice', `${id}.json`)).source.sha256, sha256(`source ${i + 1}`));
    writeFile(path.join(BASE, 'My Voices', 'takes', `${id}.wav`), `source ${i + 1}`);
  });
  for (const plugin of ['alpha', 'beta']) await plantInputs(plugin);
});

// ---- the double of every child process ----------------------------------------------------------------------------------

const optionOf = (args, name) => args[args.indexOf(name) + 1];
const inside = (dir, file) => path.join(dir, ...file.split('/'));
const isFinished = (dir) => path.basename(dir) === 'project'; // the finished project's folder, and not a copy's

const hasUnknownParameter = (dir) => readJson(path.join(dir, 'demo.json')).segments
  .some((s) => s.actions.some((a) => a.parameterId !== undefined && !known.has(a.parameterId)));

/** Another take of one segment, as `run --segment` leaves it: three new artifacts and one more run. */
async function recordAgain(dir, segmentId) {
  const pm = await app.openProject(dir, { env });
  const runs = inside(dir, 'execution/runs');
  const minute = String(fs.readdirSync(runs).length).padStart(2, '0'); // another one per take
  const endedAt = `2026-12-25T10:${minute}:00.000Z`;
  for (const kind of ['execution-log', 'screen-recording', 'plugin-audio']) {
    const file = app.expectedPath(kind, segmentId);
    if (kind === 'execution-log') editJson(inside(dir, file), (log) => { log.endedAt = endedAt; });
    else fs.appendFileSync(inside(dir, file), 'x');
    await pm.record({ kind, key: segmentId, path: file });
  }
  const runId = `20261225T10${minute}00Z-beef`;
  const record = readJson(path.join(runs, fs.readdirSync(runs)[0], 'run-record.json'));
  writeFile(path.join(runs, runId, 'run-record.json'), { ...record, runId });
  for (const kind of ['narration-track', 'subtitles', 'assembly-config', 'final-video']) {
    await pm.record({ kind, path: app.expectedPath(kind, undefined) }); // `export` makes them again
  }
}

const setVoiceLength = (dir, narrationId, durationMs) =>
  breakProject({ dir, env }, { file: `voice/${narrationId}.json`, at: '/wav/durationMs', value: durationMs });

async function validate(dir) {
  let output = '';
  const print = (text) => { output += text; };
  assert.equal(await app.validateCommand([dir], { cwd: dir, env, stdout: print, stderr: print }), 0, output);
}

// The planted project as it was finished, over what the commands before it left; the second call changes nothing.
function finishProject(dir) {
  if (fs.existsSync(path.join(dir, 'execution'))) return;
  for (const name of ['demo.json', 'run-configuration.json']) {
    assert.deepEqual(fs.readFileSync(path.join(dir, name)), fs.readFileSync(path.join(planted.dir, name)), name);
  }
  fs.cpSync(planted.dir, dir, { recursive: true });
}

/** What each command of the application leaves behind. */
const COMMANDS = {
  init(dir, args, p) {
    assert.equal(fs.existsSync(dir), false, 'init makes the project');
    assert.equal(optionOf(args, '--module'), path.join(p.repoRoot, 'build', 'A.vst3'));
    writeFile(path.join(dir, 'project.json'), {});
  },
  metadata(dir, args, p) {
    assert.deepEqual(fs.readFileSync(path.join(dir, 'run-configuration.json')), fs.readFileSync(p.configuration), 'before metadata');
    assert.equal(optionOf(args, '--sidecar'), path.join(p.repoRoot, 'planted', 'metadata.json'));
    fs.cpSync(inside(planted.dir, 'metadata'), inside(dir, 'metadata'), { recursive: true });
  },
  validate: (dir) => (isFinished(dir) ? undefined : validate(dir)),
  'export-pack': (dir, args) => assert.ok(fs.statSync(optionOf(args, '--out')).isDirectory()),
  'narration-script': (dir, args) => fs.cpSync(planted.scriptDir, optionOf(args, '--out'), { recursive: true }),
  async 'import-voice'(dir, args, p, cwd) {
    const from = path.resolve(cwd, optionOf(args, '--from'));
    if (isFinished(dir)) {
      assert.equal(from, p.voices);
      finishProject(dir);
      return;
    }
    const confirmed = args.includes('--confirm-text') ? optionOf(args, '--confirm-text') : undefined;
    for (const { id, text } of readJson(path.join(dir, 'demo.json')).narration) {
      const file = path.join(from, `${id}.wav`);
      if (!fs.existsSync(file)) continue;
      const record = inside(dir, `voice/${id}.json`);
      const source = sha256(fs.readFileSync(file));
      if (source !== readJson(record).source.sha256) {
        editJson(record, (r) => {
          r.source.sha256 = source;
          r.wav.durationMs += 1000;
        });
      } else if (id === confirmed) {
        editJson(record, (r) => { r.textSha256 = sha256(text); });
        await (await app.openProject(dir, { env })).record({ kind: 'voice-audio', key: id, path: app.expectedPath('voice-audio', id) });
      }
    }
  },
  async run(dir, args) {
    if (!args.includes('--segment')) {
      finishProject(dir);
      return;
    }
    if (!isFinished(dir)) await validate(dir);
    await recordAgain(dir, optionOf(args, '--segment'));
  },
  status() {},
  preview: (dir) => writeFile(path.join(dir, 'render', 'preview.mp4'), 'the preview'),
  export() {},
};

// A short name of a child process, by which the cases compare the order. `!` is a demo file with an unknown parameter.
function nameOf(exe, args) {
  if (exe === TOOLS.ffprobe) return 'frame times';
  if (exe === TOOLS.ffmpeg) return args.includes('-vf') ? 'frame' : 'replacement';
  if (exe === 'git') return 'git show';
  if (exe !== 'app') return args[0] === '--test' ? 'host rules' : `no-ai ${args[1]}`;
  const [command, dir] = args;
  const place = isFinished(dir) ? '' : `${path.basename(dir)}: `;
  const segment = args.includes('--segment') ? ` --segment ${optionOf(args, '--segment')}` : '';
  const wrong = fs.existsSync(path.join(dir, 'demo.json')) && hasUnknownParameter(dir) ? '!' : '';
  return `${place}${command}${segment}${wrong}`;
}

/** `fail` gives a child another exit code, by its name; `then` runs after one that did its work. */
function double(p, { fail = {}, then = {} } = {}) {
  const play = async (exe, args, { cwd, log, clean = (s) => s } = {}) => {
    const name = nameOf(exe, args);
    p.calls.push(name);
    p.children.push({ name, exe, args, cwd });
    const exitCode = fail[name] ?? (name.endsWith('!') ? 1 : 0);
    let stdout = `${name} in ${cwd}\n`;
    if (exitCode === 0) {
      if (exe === 'app') await COMMANDS[args[0]](args[1], args, p, cwd);
      if (name === 'git show') stdout = fs.readFileSync(path.join(APP_DIR, 'package.json'), 'utf8');
      if (name === 'frame times') {
        // Sixty frames per second, five milliseconds late: an index divided by the rate is not the frame's time.
        stdout = JSON.stringify({ frames: Array.from({ length: 600 },
          (_, i) => ({ best_effort_timestamp_time: (i / 60 + 0.005).toFixed(6) })) });
      }
      if (exe === TOOLS.ffmpeg) writeFile(path.resolve(cwd ?? '.', args.at(-1)), `${name} ${args.join(' ')}`);
      await then[name]?.(args[1]);
    }
    // As an error of the application could name the folder it was started in.
    const stderr = exitCode === 0 ? '' : `planted end of ${name} at ${String(cwd).replaceAll('\\', '/').toUpperCase()}\n`;
    const end = { label: name, exitCode, timedOut: false, wallMs: 1, stdout: clean(stdout), stderr: clean(stderr) };
    if (log !== undefined) writeFile(log, `${end.stdout}${end.stderr}`);
    return end;
  };
  const mainFile = path.join(APP_DIR, MAIN_TS);
  return {
    runApp: (label, args, options) => play('app', args, { ...options, cwd: APP_DIR }),
    runChild: (label, exe, args, options) => (args[0] === mainFile ? play('app', args.slice(1), options) : play(exe, args, options)),
  };
}

/** Plays the check of the final video. The fake looks for the assembly in the folder above its own, as in a render. */
function checker(options) {
  const { run } = app.fakeFfmpeg(options);
  return (job, clock) => run({ ...job, cwd: path.join(job.cwd, 'work'),
    args: job.args.map((arg) => (arg.endsWith('.mp4') ? `../${arg}` : arg)) }, clock);
}

// ---- a case -------------------------------------------------------------------------------------------------------------

function plant(plugin = 'alpha', dir = undefined) {
  if (dir === undefined) {
    caseCount += 1;
    dir = path.join(ROOT, `case-${caseCount}`);
    fs.cpSync(BASE, dir, { recursive: true });
  }
  const repoRoot = path.join(dir, 'repository');
  const recordOf = (lane, name) => path.join(repoRoot, RECORDS, `lane-${lane}-${plugin}`, name);
  const p = { dir, plugin, repoRoot, scratch: path.join(dir, 'tmp', 'phase'), voices: path.join(dir, 'My Voices', 'takes'),
    data: path.join(repoRoot, `acceptance-${plugin}.json`), v16: recordOf('v16', 'record.json'), b16: recordOf('b16', 'result.json'),
    recordDir: recordOf('a16', ''), configuration: path.join(repoRoot, 'planted', plugin, 'run-configuration.json'),
    lines: [], calls: [], children: [], hostLists: [] };
  p.lane = path.join(p.scratch, plugin, 'lane-a16');
  p.trial = path.join(repoRoot, readJson(p.data).trialRecord);
  p.result = () => readJson(path.join(p.recordDir, 'result.json'));
  p.main = (argv, options, seams) => {
    for (const list of [p.lines, p.calls, p.children]) list.length = 0;
    return main(argv, {
      say: (line) => p.lines.push(line), repoRoot, scratch: p.scratch, ...double(p, options), runTool: checker(),
      listing: (file) => {
        p.calls.push('listing');
        writeFile(file, 'the listing');
        return { file, code: 0, error: null };
      },
      compareListings: () => ({ identical: true, lines: ['identical'] }),
      hosts: () => p.hostLists.shift() ?? ['17@before'],
      busy: () => null, desktop: async () => 'QUNS_ACCEPTS_NOTIFICATIONS', tools: () => TOOLS, problems: () => [],
      ...seams,
    });
  };
  p.run = (options, seams) => p.main([p.data, '--voices', p.voices], options, seams);
  p.judge = () => p.main([p.data, '--judge']);
  p.answer = (...answers) => {
    let i = 0;
    const file = path.join(p.recordDir, 'judgement.md');
    writeFile(file, fs.readFileSync(file, 'utf8').replace(/^Answer:.*$/gm, () => `Answer: ${answers[i++] ?? answers.at(-1)}`));
  };
  return p;
}

const failedIds = (result) => result.checks.filter((c) => !c.pass).map((c) => c.id).sort();
const detailOf = (result, id) => JSON.stringify(result.checks.find((c) => c.id === id).detail);

// A run in which exactly these checks fail: exit 1 and a complete record. Gives the record.
async function ended(p, wanted, options, seams) {
  assert.equal(await p.run(options, seams), 1, p.lines.join('\n'));
  const result = p.result();
  assert.deepEqual(failedIds(result), [...wanted].sort(), p.lines.join('\n'));
  assert.deepEqual(result.checks.map((c) => c.id), Object.keys(PLANNED));
  for (const c of result.checks) assert.deepEqual(Object.keys(c), ['id', 'pass', 'detail']);
  assert.deepEqual(Object.keys(result), ['schemaVersion', 'lane', 'plugin', 'head', 'demoSha256', 'verdict', 'pass', 'checks', 'video',
    'frames', 'commands', 'trace']);
  assert.deepEqual([result.verdict, result.pass], [wanted.length === 0 ? 'pending-judgement' : 'failed', false]);
  if (wanted.length > 0) assert.match(p.lines.at(-1), /^lane-a16: FAIL /);
  return result;
}

const FIRST = ['no-ai --self-test', 'no-ai --root', 'git show', 'listing', 'init', 'metadata', 'validate!', 'run!', 'export!', 'validate',
  'export-pack', 'narration-script'];
const LAST = ['status', 'preview', 'export', 'status', 'host rules', 'frame times', 'frame', 'frame', 'frame times', 'frame', 'frame',
  'replacement', 'copy-voice: import-voice', 'copy-voice: export', 'copy-text: validate', 'copy-text: import-voice', 'copy-text: export',
  'copy-segment: run --segment gain', 'copy-segment: export', 'copy-gate: export!', 'copy-gate: export', 'listing'];

// ---- preconditions ------------------------------------------------------------------------------------------------------

const demoOf = (p) => readJson(path.join(p.repoRoot, readJson(p.data).demoFile));
const editData = (change) => (p) => editJson(p.data, change);
const editVoices = (change) => (p) => change((name) => path.join(p.voices, name));
const PRECONDITIONS = [
  ['a null member of the data file', /demoFile still null/, editData((d) => { d.demoFile = null; })],
  ['a data file of version 2', /schemaVersion 2, this script reads 1/, editData((d) => { d.schemaVersion = 2; })],
  ['a missing voice file', /gain_voice\.wav is missing/, editVoices((at) => fs.rmSync(at('gain_voice.wav')))],
  ['a changed voice file', /gain_voice\.wav is not the file/, editVoices((at) => writeFile(at('gain_voice.wav'), 'other'))],
  ['one voice file too many', /gain_voice\.mp3/, editVoices((at) => writeFile(at('gain_voice.mp3'), 'other'))],
  ['a voice file of no entry', /other\.wav/, editVoices((at) => writeFile(at('other.wav'), 'other'))],
  ['no voice folder', /no such folder/, (p) => fs.rmSync(p.voices, { recursive: true })],
  // The run would delete it.
  ['a voice folder in the scratch folder', /is inside/, (p) => {
    const moved = path.join(p.lane, 'takes');
    fs.cpSync(p.voices, moved, { recursive: true });
    p.voices = moved;
  }],
  ['no V16 record', /run lane V16 first/, (p) => fs.rmSync(p.v16)],
  ['a V16 record that did not pass', /lane V16/, (p) => editJson(p.v16, (r) => { r.pass = false; })],
  ['a V16 record of another plugin', /lane V16/, (p) => editJson(p.v16, (r) => { r.plugin = 'beta'; })],
  ['a V16 record for another demo.json', /another demo\.json/, (p) => editJson(p.v16, (r) => { r.demoSha256 = '0'.repeat(64); })],
  ['a trial without a confirmation', /no confirmation/, (p) => editJson(path.join(p.trial, 'trial.json'), (t) => { delete t.confirmation; })],
  ['a demo file that is not the last round\'s', /not the demo\.json of the last round/, (p) => {
    writeFile(path.join(p.repoRoot, 'other.json'), { ...demoOf(p), title: 'Another one' });
    editJson(p.data, (d) => { d.demoFile = 'other.json'; });
  }],
  ['no B16 record', /run lane B16 first/, (p) => fs.rmSync(p.b16)],
  ['an unusable B16 record', /the build did not pass/, () => {}, { problems: () => ['the build did not pass'] }],
  ['a B16 record of another host', /another plugin or host/, (p) => editJson(p.b16, (r) => { r.binaries.host.path = 'build/other.exe'; })],
  ['no run configuration', /run configuration/, (p) => fs.rmSync(p.configuration)],
  ['a run configuration without seeds', /has no seeds/, (p) => editJson(p.configuration, (c) => { delete c.seeds; })],
  ['seeds without sessionStartKeys', /sessionStartKeys/, (p) => editJson(p.configuration, (c) => { delete c.seeds[0].sessionStartKeys; })],
  ['a locked desktop', /desktop is locked/, () => {}, { desktop: async () => 'QUNS_NOT_PRESENT' }],
  ['a desktop whose state is unknown', /desktop/, () => {}, { desktop: async () => 'unknown' }],
  ['a busy machine', /busy: cl\.exe/, () => {}, { busy: () => 'cl.exe (pid 5)' }],
  ['no FFmpeg', /ffmpeg not found/, () => {}, { tools: () => ({ missing: 'ffmpeg not found' }) }],
  ['a one-segment edit that changes nothing', /segmentEdit/, editData((d) => { d.segmentEdit.value = 0.25; })],
  ['a one-segment edit of an action without that member', /segmentEdit/, editData((d) => { d.segmentEdit.member = 'to'; })],
  ['a one-segment edit of no segment', /segmentEdit/, editData((d) => { d.segmentEdit.segmentId = 'nowhere'; })],
  ['a narration edit with the same text', /narrationEdit/, editData((d) => { d.narrationEdit.text = demo.narration[1].text; })],
  ['a narration edit of no entry', /narrationEdit/, editData((d) => { d.narrationEdit.narrationId = 'nowhere'; })],
];

// Exit 2 with the reason in the last line, no child started and not one file other than before.
async function refused(p, argv, pattern, seams) {
  const from = tree(p.dir);
  assert.equal(await p.main(argv, undefined, seams), 2, p.lines.join('\n'));
  assert.match(p.lines.at(-1), /^lane-a16: refused: /);
  assert.match(p.lines.at(-1), pattern);
  assert.doesNotMatch(p.lines.join('\n'), /My Voices/i);
  assert.deepEqual(p.calls, []);
  assert.deepEqual(tree(p.dir), from);
}

for (const [name, pattern, change, seams] of PRECONDITIONS) {
  test(`preconditions: ${name}`, async () => {
    const p = plant();
    writeFile(path.join(p.recordDir, 'result.json'), 'an earlier record'); // it stays
    change(p);
    await refused(p, [p.data, '--voices', p.voices], pattern, seams);
  });
}

test('preconditions: no --voices, or another usage error', async () => {
  const p = plant();
  for (const argv of [[], [p.data], [p.data, '--voices'], [p.voices, '--voices', p.data], [p.data, p.voices],
    [p.data, '--judge', p.voices], [p.data, '--voices', p.voices, '--judge']]) {
    await refused(p, argv, /usage: node specs\/krate-demo-phase16\/evidence\/acceptance\.mjs/);
  }
});

// ---- the run ------------------------------------------------------------------------------------------------------------

test('the order, and every input is found with an empty scratch folder and no trial project left', async () => {
  const p = plant();
  assert.equal(fs.existsSync(p.scratch), false);
  const inputs = tree(p.dir);
  let finished;
  const result = await ended(p, [], { then: { replacement: () => { finished = tree(path.join(p.lane, 'project')); } } });
  assert.deepEqual(p.calls, [...FIRST, 'import-voice', 'run', ...LAST]);
  assert.match(p.lines.at(-1), /^lane-a16: pending-judgement: 25\/25 checks passed/);

  // Nothing writes to the finished project once the copies are made (DS9), and no input changed.
  assert.deepEqual(tree(path.join(p.lane, 'project')), finished);
  const now = tree(p.dir);
  for (const [name, content] of Object.entries(inputs)) assert.equal(now[name], content, name);

  const video = path.join(p.lane, 'project', 'render', 'final-demo.mp4');
  assert.deepEqual(result.video, { file: video, bytes: fs.statSync(video).size, sha256: sha256(fs.readFileSync(video)) });
  assert.equal(result.demoSha256, readJson(p.v16).demoSha256);
  assert.equal(result.trace, 'trace.json');
  assert.equal(readJson(path.join(p.recordDir, 'trace.json')).root.sha256, result.video.sha256);
  assert.match(fs.readFileSync(path.join(p.recordDir, 'judgement.md'), 'utf8'), /^Answer:$/m);
  assert.ok(result.commands.length > 20);
  for (const c of result.commands.filter(({ log }) => log !== null)) assert.ok(fs.existsSync(path.join(p.recordDir, c.log)), c.log);
});

test('the order: with VOICE_FIRST false the recording comes before the voice', async () => {
  const p = plant();
  await ended(p, [], {}, { voiceFirst: false });
  assert.deepEqual(p.calls, [...FIRST, 'run', 'import-voice', ...LAST]);
});

test('nothing is resumed: what an earlier run left is gone', async () => {
  const p = plant();
  writeFile(path.join(p.lane, 'project', 'old.txt'), 'old');
  writeFile(path.join(p.recordDir, 'frames', 'old.png'), 'old');
  await ended(p, []);
  assert.equal(fs.existsSync(path.join(p.recordDir, 'frames', 'old.png')), false);
});

const allBut = (...ids) => Object.keys(PLANNED).filter((id) => !ids.includes(id));

test('a no-AI hit stops before init', async () => {
  for (const name of ['no-ai --self-test', 'no-ai --root']) {
    const p = plant();
    await ended(p, allBut(), { fail: { [name]: 1 } });
    assert.deepEqual(p.calls, FIRST.slice(0, 2));
  }
});

test('fewer than two visible changes left stop before the first run', async () => {
  const p = plant();
  const withoutControl = (dir) => editJson(path.join(dir, 'metadata/plugin-metadata.json'), ({ presentation: { schema } }) => {
    schema.elements = schema.elements.filter((e) => !e.relatedParameters?.includes('output.bypass'));
  });
  const result = await ended(p, allBut('gate.no_ai'), { then: { metadata: withoutControl } });
  assert.deepEqual(p.calls, FIRST.slice(0, 6));
  assert.match(detailOf(result, 's4.frames'), /1 parameter.*visible/);
});

test('a child that fails ends the run with every later check counted as failed', async () => {
  for (const [name, passed, calls] of [
    ['metadata', ['gate.no_ai'], FIRST.slice(0, 6)],
    ['import-voice', ['gate.no_ai', 'gate.planted'], [...FIRST, 'import-voice']],
    ['preview', ['gate.no_ai', 'gate.planted', 'gate.restored'], [...FIRST, 'import-voice', 'run', 'status', 'preview']],
  ]) {
    const p = plant();
    const result = await ended(p, allBut(...passed), { fail: { [name]: 4 } });
    assert.deepEqual(p.calls, calls);
    assert.match(detailOf(result, 'system'), new RegExp(`${name} ended with exit code 4`));
    assert.ok(p.lines.some((line) => line.includes('planted end of')), 'its output is shown');
  }
});

test('the planted error accepted, a host started for it, a host left over', async () => {
  await ended(plant(), ['gate.planted'], { fail: { 'export!': 0 } });

  const started = plant();
  // Before the first command, around the planted file, after the last command.
  started.hostLists.push(['17@before'], ['17@before'], ['17@before', '18@planted']);
  await ended(started, ['gate.planted']);

  const left = plant();
  await ended(left, ['cleanup'], { then: { 'copy-gate: export': () => left.hostLists.push(['17@before', '19@left']) } });
  assert.ok(left.lines.some((line) => /19@left.*does not end it/.test(line)), left.lines.join('\n'));
});

test('a segment that needs recording again gets one run --segment, not two', async () => {
  const tooLong = (dir) => setVoiceLength(dir, 'gain_voice', 8000);
  const again = 'run --segment gain';
  const count = (p) => p.calls.filter((c) => c.startsWith('run --segment')).length;
  const repaired = plant();
  await ended(repaired, [], { then: { run: tooLong, [again]: (dir) => setVoiceLength(dir, 'gain_voice', 2500) } });
  assert.equal(count(repaired), 1);

  // Still too long: no second try, and the fit fails, also in the copies.
  const stays = plant();
  await ended(stays, ['fit', 'regen.segment', 'regen.text', 'regen.voice'], { then: { run: tooLong } });
  assert.equal(count(stays), 1);
});

test('the voice folder is in no file of the record and in no output line', async () => {
  const p = plant();
  for (const options of [{}, { fail: { 'import-voice': 1 } }]) {
    await p.run(options);
    const output = p.lines.join('\n');
    const files = tree(p.recordDir);
    for (const [name, text] of Object.entries({ ...files, output })) assert.doesNotMatch(text, /My Voices|[\\/]takes/i, name);
    assert.ok(Object.values(files).some((text) => text.includes('<voices>')));
    // import-voice writes its arguments into the project's lock file.
    for (const c of p.children) assert.doesNotMatch(c.args.join(' '), /My Voices/i, c.name);
  }
  assert.match(p.lines.join('\n'), /<voices>/);
});

// ---- the copies ---------------------------------------------------------------------------------------------------------

test('the replacement voice takes the segment with the most freeze time left', async () => {
  // Each voice in turn already needs a frozen picture, so the other segment has more time left.
  for (const [longer, wanted] of [['gain_voice', 'bypass_voice'], ['bypass_voice', 'gain_voice']]) {
    const p = plant();
    await ended(p, [], { then: { run: (dir) => setVoiceLength(dir, longer, 5000) } });
    const made = p.children.find((c) => c.name === 'replacement');
    assert.equal(made.cwd, p.voices);
    assert.equal(optionOf(made.args, '-i'), `${wanted}.wav`);
    assert.equal(optionOf(made.args, '-af'), 'apad=pad_dur=1000ms');
    assert.equal(path.basename(made.args.at(-1)), `${wanted}.wav`);
    const imported = p.children.find((c) => c.name === 'copy-voice: import-voice');
    assert.equal(path.resolve(imported.cwd, optionOf(imported.args, '--from')), path.dirname(made.args.at(-1)));
  }
});

test('the changed text is confirmed for its entry, and the changed segment is the data file\'s', async () => {
  const p = plant();
  await ended(p, []);
  const text = p.children.find((c) => c.name === 'copy-text: import-voice');
  assert.equal(optionOf(text.args, '--confirm-text'), 'bypass_voice');
  assert.equal(text.cwd, p.voices);
  const inCopy = (name) => readJson(path.join(p.lane, name, 'demo.json'));
  assert.equal(inCopy('copy-text').narration[1].text, 'Another text, about as long.');
  assert.equal(inCopy('copy-segment').segments[0].actions.find((a) => a.type === 'set_parameter').value, 0.5);
});

test('a change that is too long fails its check, and the message blames the change', async () => {
  for (const [name, id] of [['voice', 'gain_voice'], ['text', 'bypass_voice']]) {
    const p = plant();
    const result = await ended(p, [`regen.${name}`],
      { then: { [`copy-${name}: import-voice`]: (dir) => setVoiceLength(dir, id, 60_000) } });
    assert.match(detailOf(result, `regen.${name}`), /the change is too long for the recording/);
    assert.ok(!p.calls.includes(`copy-${name}: export`), 'export would only refuse it');
  }
});

test('a copy that goes wrong fails its own check only', async () => {
  for (const [child, id] of [['replacement', 'voice'], ['copy-text: import-voice', 'text'], ['copy-segment: export', 'segment'],
    ['copy-gate: export', 'gate']]) {
    await ended(plant(), [`regen.${id}`], { fail: { [child]: 1 } });
  }
});

// ---- the evidence of steps 4 and 9 --------------------------------------------------------------------------------------

test('extraction takes the frame at the pair\'s index', async () => {
  const p = plant();
  const { frames } = await ended(p, []);
  assert.deepEqual(frames.map((f) => [f.parameterId, f.segmentId]), [['output.gain', 'gain'], ['output.bypass', 'bypass']]);
  assert.deepEqual([frames[1].before.value, frames[1].after.value], [0, 1]);
  const made = p.children.filter((c) => c.name === 'frame');
  assert.equal(made.length, 4);
  frames.flatMap((f) => [f.before, f.after]).forEach(({ index, ms, file, sha256: hash }, i) => {
    const { args } = made[i];
    assert.equal(optionOf(args, '-vf'), `select=eq(n\\,${index})`);
    assert.equal(optionOf(args, '-frames:v'), '1');
    assert.ok(!args.includes('-ss'));
    assert.ok(Math.abs(ms - (index * 1000 / 60 + 5)) < 0.01, `frame ${index} at ${ms} ms`);
    const png = path.join(p.recordDir, file);
    assert.equal(path.resolve(args.at(-1)), png);
    assert.equal(sha256(fs.readFileSync(png)), hash);
    assert.match(optionOf(args, '-i'), new RegExp(`${i < 2 ? 'gain' : 'bypass'}.screen-recording\\.mkv$`));
  });
  assert.ok(frames[0].before.index < frames[0].after.index);
});

test('a frame that cannot be made, or a host source that could send input, fails step 4', async () => {
  const result = await ended(plant(), ['s4.frames'], { fail: { frame: 1 } });
  assert.match(detailOf(result, 's4.frames'), /output\.gain/);
  await ended(plant(), ['s4.input'], { fail: { 'host rules': 1 } });
});

test('a final video that fails its check', async () => {
  const runTool = checker({ editProbe: (answer) => { answer.streams[0].width = 1; } });
  const result = await ended(plant(), ['s9.video'], {}, { runTool });
  assert.match(detailOf(result, 's9.video'), /width is 1/);
});

test('another system listing, or none', async () => {
  await ended(plant(), ['system'], {}, { compareListings: () => ({ identical: false, lines: ['changed: x'] }) });
  const result = await ended(plant(), ['system'], {}, { listing: (file) => ({ file, code: 1, error: 'unreadable' }) });
  assert.match(detailOf(result, 'system'), /unreadable/);
});

// ---- the verdict --------------------------------------------------------------------------------------------------------

test('the verdict', async () => {
  const p = plant();
  const pending = await ended(p, []);
  const judged = async (exitCode, verdict) => {
    assert.equal(await p.judge(), exitCode, p.lines.join('\n'));
    assert.deepEqual(p.result(), { ...pending, verdict, pass: verdict === 'passed' });
    assert.deepEqual(p.calls, [], '--judge starts no child');
  };
  await judged(1, 'pending-judgement');
  p.answer('yes');
  await judged(0, 'passed');
  assert.match(p.lines.at(-1), /^lane-a16: PASS 25\/25 checks/);

  p.answer('yes', 'no', 'yes');
  await judged(1, 'failed');
  p.answer('yes', '', 'yes');
  await judged(1, 'pending-judgement');
  p.answer('perhaps');
  await judged(1, 'pending-judgement');

  p.answer('yes');
  const frame = path.join(p.recordDir, pending.frames[0].after.file);
  const bytes = fs.readFileSync(frame);
  fs.appendFileSync(frame, 'x');
  await judged(1, 'pending-judgement');
  assert.match(p.lines.join('\n'), /frames\/.*\.png/);
  fs.rmSync(frame);
  await judged(1, 'pending-judgement');
  fs.writeFileSync(frame, bytes);
  await judged(0, 'passed');

  const setCheck = (pass) => {
    pending.checks[3].pass = pass;
    writeFile(path.join(p.recordDir, 'result.json'), pending);
  };
  setCheck(false);
  await judged(1, 'failed');
  setCheck(true);

  writeFile(path.join(p.recordDir, 'judgement.md'), '# something else\n');
  await judged(1, 'pending-judgement');
  fs.rmSync(path.join(p.recordDir, 'judgement.md'));
  await judged(1, 'pending-judgement');
});

test('--judge without a record, or with one of another version, is refused', async () => {
  const p = plant();
  await refused(p, [p.data, '--judge'], /run lane A16 first/);
  writeFile(path.join(p.recordDir, 'result.json'), { schemaVersion: 2 });
  await refused(p, [p.data, '--judge'], /schemaVersion 2, this script reads 1/);
});

test('two data files in turn', async () => {
  const alpha = plant();
  await ended(alpha, []);
  const recordsOf = (plugin) => Object.entries(tree(path.join(alpha.repoRoot, RECORDS)))
    .filter(([name]) => name.split('/')[0].endsWith(`-${plugin}`));
  const from = recordsOf('alpha');
  assert.ok(from.length > 5);

  const beta = plant('beta', alpha.dir);
  await ended(beta, []);
  assert.deepEqual(recordsOf('alpha'), from);
  beta.answer('yes');
  // Nothing but the plugin's name is read of the data file.
  editJson(beta.data, (d) => { d.demoFile = null; });
  assert.equal(await beta.judge(), 0, beta.lines.join('\n'));
  assert.equal(beta.result().plugin, 'beta');
  assert.deepEqual(recordsOf('alpha'), from);

  // Lane V16 of beta with other recordings.
  editJson(beta.v16, (r) => { r.files[0].sha256 = '1'.repeat(64); });
  await ended(alpha, []);
});

// ---- names --------------------------------------------------------------------------------------------------------------

test('no plugin name in the script, with a positive control', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders under plugins/ except shared, in any letter case.
  const names = fs.readdirSync(abs('plugins'), { withFileTypes: true })
    .filter((d) => d.isDirectory() && d.name.toLowerCase() !== 'shared').map((d) => d.name.toLowerCase());
  const found = (text) => names.filter((name) => text.toLowerCase().includes(name));
  assert.deepEqual(found(`the voices of ${names[0].toUpperCase()}`), [names[0]]);
  for (const file of ['acceptance.mjs', 'acceptance.test.mjs']) {
    assert.deepEqual(found(fs.readFileSync(path.join(import.meta.dirname, file), 'utf8')), [], file);
  }
});
