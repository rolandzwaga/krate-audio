// Tests for lane-s23.mjs (specs/krate-demo-phase23 tasks.md T051; plan 10 row S23; spec SC-029).
// Run: node --test specs/krate-demo-phase23/evidence/lane-s23.test.mjs
// No host, plugin, recorder, window or FFmpeg is started: every case gives main() a planted repository in a temporary folder
// and seams that write down what the lane asked for and plant what the command would have left.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { BINARIES, loadApp, RECORDS_DIR, sha256File } from './lane-common.mjs';
import { demoFile, LOOKS, main, STYLES } from './lane-s23.mjs';

const REPO = path.resolve(import.meta.dirname, '..', '..', '..');
const APP = path.join(REPO, 'apps', 'krate-demo');
const SNAPSHOT_FILE = 'plugin-metadata-profundum.json';
const FIRST = `${RECORDS_DIR}/lane-b23-first`;
const OUT = `${RECORDS_DIR}/lane-s23`;
const COMMITTED_CONFIGURATION = 'specs/krate-demo-phase16/evidence/projects/profundum/run-configuration.json';
const DECLARED = ['demo_focus', 'spotlight', 'glow', 'snap', 'tint', 'measure_dark', 'measure_light']; // plan 3.1
const WINDOW = { width: 960, height: 600 };

const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));

/** Profundum's committed snapshot with the styles that lane B23 first finds. */
function snapshotWith(styles = DECLARED) {
  const snapshot = readJson(path.join(APP, 'tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json'));
  for (const document of [snapshot.presentation.schema, snapshot.presentation.capabilities]) document.highlightStyles = [...styles];
  return snapshot;
}

function write(root, name, content) {
  const file = path.join(root, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof content === 'string' || Buffer.isBuffer(content) ? content : JSON.stringify(content));
  return file;
}

/** The first bytes of a PNG of that size. */
function png({ width, height }) {
  const bytes = Buffer.alloc(33);
  bytes.write('89504e470d0a1a0a0000000d49484452', 0, 'hex');
  bytes.writeUInt32BE(width, 16);
  bytes.writeUInt32BE(height, 20);
  return bytes;
}

// A planted repository with lane B23's first record and an earlier record of this lane, and a scratch folder.
function plant(t, { snapshot = snapshotWith(), passed = true } = {}) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-s23-'));
  t.after(() => fs.rmSync(root, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  const repo = path.join(root, 'repo');
  const scratch = path.join(root, 'scratch');
  for (const [key, file] of Object.entries(BINARIES)) write(repo, file, `the bytes of ${key}`);
  const binaries = Object.fromEntries(Object.entries(BINARIES)
    .map(([key, file]) => [key, { path: file, sha256: sha256File(path.join(repo, file)) }]));
  write(repo, `${FIRST}/result.json`, { schemaVersion: 1, lane: 'b23-first', passed, binaries });
  write(repo, `${FIRST}/${SNAPSHOT_FILE}`, snapshot);
  write(repo, `${OUT}/result.json`, { look: 'earlier' });
  write(scratch, 'earlier.txt', 'earlier');
  return { root, repo, scratch, binaries };
}

const listTree = (dir) => fs.readdirSync(dir, { recursive: true, withFileTypes: true }).map((entry) => {
  const file = path.join(entry.parentPath, entry.name);
  return entry.isDirectory() ? file : `${file} ${sha256File(file)}`;
}).sort();

/** What `krate-demo run` leaves of one segment: the log of the contract's own fixture, with the segment's name. */
function plantTake(project, id, index) {
  const log = readJson(path.join(APP, 'contracts/execution/fixtures/valid/execution-log/completed.json'));
  Object.assign(log.segment, { id, index, path: `/segments/${index}` });
  Object.assign(log.capture, {
    // The content starts 3 s into the WAV, which is 2800 ms into the picture, and lasts 6 s.
    content: { startSample: 144000, endSample: 432000 },
    latency: { preRollOffsetMs: -200, postRollOffsetMs: -200, residualMs: 0 },
  });
  Object.assign(log.capture.configuration, { videoSize: WINDOW, frameRate: 60 });
  Object.assign(log.capture.host, { sampleRate: 48000 });
  write(project, `execution/segments/${id}/execution-log.json`, log);
  write(project, `media/segments/${id}/screen-recording.mkv`, `the picture of ${id}`);
  write(project, `media/segments/${id}/plugin-audio.wav`, `the sound of ${id}`);
}

// main() on the planted folders; { code, lines, commands, tools }. `ends` gives an application command another end, `stillSize`
// a still another size, `noOutput` names a file that FFmpeg does not write.
async function lane({ repo, scratch }, argv, { ends = {}, stillSize = () => WINDOW, noOutput = null, ...seams } = {}) {
  const lines = [];
  const commands = [];
  const tools = [];
  const project = path.join(scratch, 'project');
  const app = async (label, args) => {
    commands.push(args);
    const end = { label, exitCode: 0, timedOut: false, wallMs: 1, stdout: '', stderr: '', ...ends[args[0]] };
    if (args[0] === 'init') {
      assert.ok(!fs.existsSync(project), 'nothing of the earlier run stays');
      fs.mkdirSync(project, { recursive: true });
    } else if (args[0] === 'metadata') {
      // The first start of the host has the seed that keeps the editor from asking the network.
      assert.equal(sha256File(path.join(project, 'run-configuration.json')), sha256File(COMMITTED_CONFIGURATION));
    } else if (args[0] === 'run' && end.exitCode === 0) {
      readJson(path.join(project, 'demo.json')).segments.forEach(({ id }, i) => plantTake(project, id, i));
    }
    return end;
  };
  const tool = async (label, exe, args) => {
    tools.push({ exe, args });
    const out = args.at(-1);
    const name = path.basename(out);
    if (name !== noOutput) fs.writeFileSync(out, name.endsWith('.png') ? png(stillSize(name)) : `the bytes of ${name}`);
    return { label, exitCode: 0, timedOut: false, wallMs: 1, stdout: '', stderr: '' };
  };
  const code = await main(argv, {
    repo, scratch, app, tool,
    say: (line) => lines.push(line),
    busy: () => null,
    hosts: () => [],
    desktop: async () => 'QUNS_QUIET_TIME',
    locate: () => ({ ffmpeg: 'planted-ffmpeg.exe', ffprobe: 'planted-ffprobe.exe' }),
    ...seams,
  });
  return { code, lines, commands, tools };
}

/** Exit 2, one line that says why, nothing started and nothing written. */
async function assertRefused(folders, argv, pattern, seams = {}) {
  const before = listTree(folders.root);
  const { code, lines, commands, tools } = await lane(folders, argv, seams);
  assert.equal(code, 2, lines.join('\n'));
  assert.equal(lines.length, 1);
  assert.match(lines[0], /^lane-s23: refused: /);
  assert.match(lines[0], pattern);
  assert.deepEqual([commands, tools], [[], []]);
  assert.deepEqual(listTree(folders.root), before);
}

// ---- the generated demo file ------------------------------------------------------------------------------------------

test('the four looks by name, and today\'s frame for comparison', () => {
  assert.deepEqual(LOOKS, ['spotlight', 'glow', 'snap', 'tint']);
  assert.deepEqual(STYLES, [...LOOKS, 'demo_focus']);
});

test('the demo file: version 1, one segment for each style, a ramp of Weight inside each highlight', () => {
  const demo = demoFile(snapshotWith());
  assert.equal(demo.schemaVersion, 1);
  assert.equal(demo.pluginId, 'profundum');
  assert.deepEqual(demo.segments.map(({ id }) => id), STYLES);
  for (const { id, actions, entry } of demo.segments) {
    let nowMs = 0;
    const seen = [];
    for (const action of actions) {
      seen.push({ ...action, atMs: nowMs });
      if (action.type === 'wait') nowMs += action.durationMs;
    }
    const highlights = seen.filter((a) => a.action === 'highlight');
    assert.equal(highlights.length, 1, id);
    assert.equal(highlights[0].elementId, 'the_mass.macro_weight');
    assert.deepEqual(highlights[0].arguments, { style: id });
    const [cleared] = seen.filter((a) => a.action === 'clear_highlight');
    assert.equal(cleared.elementId, 'the_mass.macro_weight');

    const ramps = seen.filter((a) => a.type === 'set_parameter');
    assert.equal(ramps.length, 1, id);
    assert.equal(ramps[0].parameterId, 'macro.weight');
    const [{ parameterId, value: from }] = entry.parameters;
    assert.equal(parameterId, 'macro.weight');
    assert.ok(Math.abs(ramps[0].value - from) >= 0.5, 'the knob visibly turns');
    // Every look is at rest 600 ms after it starts (FR-003).
    assert.ok(ramps[0].atMs >= highlights[0].atMs + 600);
    assert.ok(cleared.atMs >= ramps[0].atMs + ramps[0].rampDurationMs);
    assert.ok(nowMs <= 10_000, 'the clip is short');
  }
  // The five clips differ in the look only.
  const plain = demo.segments.map(({ actions, entry }) => JSON.stringify([entry, actions]).replace(/"style":"\w+"/, ''));
  assert.equal(new Set(plain).size, 1);
});

test('the demo file is valid by the function of krate-demo validate, without a warning', async () => {
  const { contextOf, parseSnapshot, readRunConfiguration, validateDemo } = await loadApp({
    'src/cli/validation-inputs.ts': ['contextOf'], 'src/metadata/snapshot.ts': ['parseSnapshot'],
    'src/engine/run-configuration.ts': ['readRunConfiguration'], 'src/validator/gate.ts': ['validateDemo'],
  });
  const snapshot = parseSnapshot(Buffer.from(JSON.stringify(snapshotWith())), 'planted');
  const { configuration } = await readRunConfiguration(path.dirname(path.join(REPO, COMMITTED_CONFIGURATION)));
  const judge = (demo) => validateDemo(Buffer.from(JSON.stringify(demo)), contextOf(snapshot, 'a'.repeat(64), configuration.process)).report;
  const demo = demoFile(snapshot);
  const report = judge(demo);
  assert.equal(report.valid, true, JSON.stringify(report.findings));
  assert.deepEqual(report.findings, []);
  // The positive control: another style is refused.
  const highlight = demo.segments[0].actions.find((a) => a.action === 'highlight');
  highlight.arguments.style = 'halo';
  assert.equal(judge(demo).valid, false);
});

for (const missing of STYLES) {
  test(`a snapshot without ${missing} is refused`, async (t) => {
    const snapshot = snapshotWith(DECLARED.filter((style) => style !== missing));
    assert.throws(() => demoFile(snapshot), new RegExp(missing));
    await assertRefused(plant(t, { snapshot }), ['record'], new RegExp(missing));
  });
}

// ---- record -----------------------------------------------------------------------------------------------------------

test('usage: exit 2 and nothing is started', async (t) => {
  const folders = plant(t);
  for (const argv of [[], ['now'], ['record', 'now'], ['choose'], ['choose', 'glow'], ['choose', '--look'], ['choose', '--loud', 'glow'],
    ['choose', '--look', 'glow', '--keep'], ['choose', '--look', 'glow', 'snap'], ['choose', '--look', 'glow', '--look', 'snap']]) {
    await assertRefused(folders, argv, /usage: node specs\/krate-demo-phase23\/evidence\/lane-s23\.mjs/);
  }
});

test('record: exit 2 for a missing precondition', async (t) => {
  await assertRefused(plant(t, { passed: false }), ['record'], /B23/);
  const folders = plant(t);
  await assertRefused(folders, ['record'], /busy: a build/, { busy: () => 'a build' });
  await assertRefused(folders, ['record'], /host.*42@x/, { hosts: () => ['42@x'] });
  await assertRefused(folders, ['record'], /unlocked/, { desktop: async () => 'QUNS_NOT_PRESENT' });
  await assertRefused(folders, ['record'], /unlocked/, { desktop: async () => 'unknown' });
  await assertRefused(folders, ['record'], /no ffmpeg/, { locate: () => ({ missing: 'no ffmpeg' }) });
  fs.appendFileSync(path.join(folders.repo, BINARIES.profundum), 'other');
  await assertRefused(folders, ['record'], /B23.*Profundum\.vst3 changed/);
  fs.rmSync(path.join(folders.repo, FIRST, 'result.json'));
  await assertRefused(folders, ['record'], /B23/);
});

test('record: the application makes the project, judges the file and records it; the choice stays open', async (t) => {
  const folders = plant(t);
  const { code, lines, commands } = await lane(folders, ['record']);
  assert.equal(code, 1, lines.join('\n')); // an answer is open
  assert.equal(lines.at(-1), 'lane-s23: FAIL choice (6/7 checks passed)');
  const project = path.join(folders.scratch, 'project');
  const at = (file) => path.join(folders.repo, file);
  assert.deepEqual(commands, [
    ['init', project, '--module', at('build/krate-demo-probes/VST3/Release/Profundum.vst3')],
    ['metadata', project, '--host', at(BINARIES.host), '--sidecar', path.join(REPO, 'plugins/profundum/demo/metadata.json')],
    ['validate', project],
    ['run', project, '--host', at(BINARIES.host)],
  ]);
  assert.deepEqual(readJson(path.join(project, 'demo.json')), demoFile(snapshotWith()));
  // The user sees where the clips are, and the command for the answer.
  for (const style of STYLES) assert.ok(lines.some((line) => line.includes(`clip-${style}.mp4`)), style);
  assert.ok(lines.some((line) => line.includes('lane-s23.mjs choose --look <name>')));
  // Stills only: the clips stay in the scratch folder, and no earlier choice is about these clips.
  assert.deepEqual(fs.readdirSync(at(OUT)).sort(), STYLES.map((style) => `still-${style}.png`).sort());
  for (const style of STYLES) assert.ok(fs.existsSync(path.join(folders.scratch, `clip-${style}.mp4`)));
});

test('record: each clip is its segment\'s content, each still one frame of the plugin\'s window in the middle of the ramp', async (t) => {
  const folders = plant(t);
  const { tools } = await lane(folders, ['record']);
  assert.equal(tools.length, 2 * STYLES.length);
  const [ramp] = demoFile(snapshotWith()).segments.map(({ actions }) => {
    const index = actions.findIndex((a) => a.type === 'set_parameter');
    const atMs = actions.slice(0, index).reduce((sum, a) => sum + (a.type === 'wait' ? a.durationMs : 0), 0);
    return { fromMs: atMs, toMs: atMs + actions[index].rampDurationMs };
  });
  const middle = Math.round(((2800 + (ramp.fromMs + ramp.toMs) / 2) * 60) / 1000);
  const valueOf = (args, option) => args[args.indexOf(option) + 1];
  for (const style of STYLES) {
    const media = (name) => path.join(folders.scratch, 'project', 'media', 'segments', style, name);
    const named = (name) => tools.find(({ args }) => path.basename(args.at(-1)) === name);
    const clip = named(`clip-${style}.mp4`);
    const still = named(`still-${style}.png`);
    for (const { exe, args } of [clip, still]) {
      assert.equal(exe, 'planted-ffmpeg.exe');
      assert.equal(valueOf(args, '-i'), media('screen-recording.mkv'));
      // The recording is the editor's client area. Nothing takes the screen, and nothing is added to the picture or cut off.
      assert.doesNotMatch(args.join(' '), /ddagrab|gdigrab|pad=|crop=|overlay|scale=\d/);
    }
    assert.match(valueOf(clip.args, '-vf'), /trim=start_frame=168:end_frame=528/); // 2800 ms and 8800 ms at 60 frames a second
    assert.ok(clip.args.includes(media('plugin-audio.wav')));
    assert.match(clip.args.join(' '), /-ss 3 -t 6 /);
    assert.match(valueOf(still.args, '-vf'), new RegExp(`trim=start_frame=${middle}:end_frame=${middle + 1}`));
    assert.equal(valueOf(still.args, '-frames:v'), '1');
  }
});

test('record: a red step fails the lane, and there is nothing to choose from', async (t) => {
  const cases = [
    ['project', { ends: { init: { exitCode: 1, stderr: 'no module' } } }],
    ['project', { ends: { metadata: { exitCode: 1 } } }],
    ['validate', { ends: { validate: { exitCode: 1, stdout: 'an error' } } }],
    ['run', { ends: { run: { exitCode: 4 } } }],
    ['run', { ends: { run: { exitCode: 0, timedOut: true } } }],
    ['clips', { noOutput: 'clip-snap.mp4' }],
    ['stills', { noOutput: 'still-tint.png' }],
    // More than the plugin's window: the desktop.
    ['stills', { stillSize: (name) => (name === 'still-glow.png' ? { width: 1920, height: 1080 } : WINDOW) }],
  ];
  for (const [id, seams] of cases) {
    const folders = plant(t);
    const { code, lines } = await lane(folders, ['record'], seams);
    assert.equal(code, 1, id);
    assert.match(lines.at(-1), new RegExp(`^lane-s23: FAIL ${id}\\b`), lines.join('\n'));
    const { code: chosen, lines: said } = await lane(folders, ['choose', '--look', 'glow']);
    assert.equal(chosen, 2, id);
    assert.match(said[0], /record/);
    assert.ok(!fs.existsSync(path.join(folders.repo, OUT, 'result.json')), id);
  }
});

test('record: a host that is still there fails the lane', async (t) => {
  let asked = 0;
  const hosts = () => (asked++ === 0 ? [] : ['42@x']); // the first question is the precondition's
  const { code, lines } = await lane(plant(t), ['record'], { hosts, hostGoneMs: 0 });
  assert.equal(code, 1);
  assert.match(lines.at(-1), /^lane-s23: FAIL noHostLeft\b/);
});

// ---- choose -----------------------------------------------------------------------------------------------------------

async function recorded(t) {
  const folders = plant(t);
  await lane(folders, ['record']);
  return folders;
}

test('choose: writes the look, the kept ones, the binaries and the date', async (t) => {
  const folders = await recorded(t);
  const file = path.join(folders.repo, OUT, 'result.json');
  const choose = async (...args) => {
    const before = Date.now();
    const { code, lines, commands, tools } = await lane(folders, ['choose', ...args]);
    assert.equal(code, 0, lines.join('\n'));
    assert.equal(lines.at(-1), 'lane-s23: PASS 2/2 checks');
    assert.deepEqual([commands, tools], [[], []]);
    const { date, ...result } = readJson(file);
    assert.ok(Date.parse(date) >= before && Date.parse(date) <= Date.now(), date);
    assert.ok(!/[A-Za-z]:[\\/]/.test(fs.readFileSync(file, 'utf8')), 'no absolute path');
    return result;
  };
  const always = { schemaVersion: 1, lane: 's23', passed: true, binaries: folders.binaries };
  assert.deepEqual(await choose('--look', 'spotlight'), { ...always, look: 'spotlight', keep: [] });
  // The user may think again. Both ways to name several are the same.
  assert.deepEqual(await choose('--look', 'glow', '--keep', 'tint', 'snap'), { ...always, look: 'glow', keep: ['tint', 'snap'] });
  assert.deepEqual(await choose('--keep', 'tint', '--keep', 'snap', '--look', 'glow'), { ...always, look: 'glow', keep: ['tint', 'snap'] });
});

test('choose refuses an unknown look, a look twice and --keep of the chosen one', async (t) => {
  const folders = await recorded(t);
  const refused = (args, pattern) => assertRefused(folders, ['choose', ...args], pattern);
  await refused(['--look', 'halo'], /halo.*spotlight, glow, snap, tint/);
  await refused(['--look', 'demo_focus'], /demo_focus/); // today's frame is for comparison only
  await refused(['--look', 'measure_dark'], /measure_dark/);
  await refused(['--look', 'glow', '--keep', 'halo'], /halo/);
  await refused(['--look', 'glow', '--keep', 'snap', 'snap'], /snap.*twice/);
  await refused(['--look', 'glow', '--keep', 'snap', '--keep', 'snap'], /snap.*twice/);
  await refused(['--look', 'glow', '--keep', 'glow'], /glow/);
});

test('choose refuses a run without the five clips', async (t) => {
  await assertRefused(plant(t), ['choose', '--look', 'glow'], /record/);
  for (const style of STYLES) {
    const folders = await recorded(t);
    const clip = path.join(folders.scratch, `clip-${style}.mp4`);
    fs.appendFileSync(clip, 'other'); // not the clip of the recording
    await assertRefused(folders, ['choose', '--look', 'glow'], new RegExp(`clip-${style}\\.mp4`));
    fs.rmSync(clip);
    await assertRefused(folders, ['choose', '--look', 'glow'], new RegExp(`clip-${style}\\.mp4`));
  }
});
