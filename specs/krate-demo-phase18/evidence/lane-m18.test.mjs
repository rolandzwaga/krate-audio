// Tests for lane-m18.mjs (specs/krate-demo-phase18 tasks.md T027; spec SC-014, FR-023, FR-024, FR-037; plan 3.9, 4.2, 7.4).
// Run: node --test specs/krate-demo-phase18/evidence/lane-m18.test.mjs
// Everything is planted for an invented plugin: the commands of the application and the host sessions are scripted. Starts no
// plugin, host, recorder or FFmpeg.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { abs, laneRecords, loadApp, PHASE_TREE, readVersioned } from './lane-common.mjs';
import { decide, generationTestCommand, main, rowOf, slowSentence } from './lane-m18.mjs';

const app = await loadApp({
  'src/capture/configuration.ts': ['FIXED_BARS', 'resolveConfiguration'],
  'src/capture/wav.ts': ['analyseWav', 'readWav'],
});
const CAPTURE = { videoSize: { width: 800, height: 600 } };
const HEAD = 'c'.repeat(40);

function tempDir(t) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-p18-m18-'));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  return dir;
}

function write(dir, name, value) {
  const file = path.join(dir, name);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof value === 'string' || Buffer.isBuffer(value) ? value : JSON.stringify(value));
  return file;
}

const sha256 = (bytes) => createHash('sha256').update(bytes).digest('hex');
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));

// ---- WAVs -------------------------------------------------------------------------------------------------------------

/** A mono WAV as the host writes it. `level(sample)` is the amplitude of a tone at a quarter of the rate. */
function wavBytes(sampleRate, frames, level) {
  const head = Buffer.alloc(56);
  head.write('RIFF', 0, 'latin1');
  head.writeUInt32LE(48 + frames * 4, 4);
  head.write('WAVEfmt ', 8, 'latin1');
  head.writeUInt32LE(16, 16);
  head.writeUInt16LE(3, 20); // 32-bit float
  head.writeUInt16LE(1, 22);
  head.writeUInt32LE(sampleRate, 24);
  head.writeUInt32LE(sampleRate * 4, 28);
  head.writeUInt16LE(4, 32);
  head.writeUInt16LE(32, 34);
  head.write('fact', 36, 'latin1');
  head.writeUInt32LE(4, 40);
  head.writeUInt32LE(frames, 44);
  head.write('data', 48, 'latin1');
  head.writeUInt32LE(frames * 4, 52);
  const samples = Float32Array.from({ length: frames }, (_, i) => (i % 4 < 2 ? 1 : -1) * level(i));
  return Buffer.concat([head, Buffer.from(samples.buffer)]);
}

const LOUD = 0.5;
const RATE = 48000;
const from = (sample) => (i) => (i >= sample ? LOUD : 0);

// The table of SC-014: a note held for 5 s at 48 kHz, note-on at 0.
const ROWS = {
  'sounds at once': [() => LOUD, { passesToday: true, passesPerSegment: true, firstAudibleMs: 0 }],
  '1024 samples of silence, then sound': [from(1024), { passesToday: true, passesPerSegment: true, firstAudibleMs: 0 }],
  'sound from 740 ms on': [from(0.74 * RATE), { passesToday: false, passesPerSegment: true, firstAudibleMs: 700 }],
  'silent from 100 to 150 ms only': [
    (i) => (i >= 0.1 * RATE && i < 0.15 * RATE ? 0 : LOUD), { passesToday: false, passesPerSegment: true, firstAudibleMs: 0 }],
  'never above -60 dBFS': [() => 0.0009, { passesToday: false, passesPerSegment: false, firstAudibleMs: null }],
};
for (const [name, [level, row]] of Object.entries(ROWS)) {
  test(`rowOf, by the application's own analysis: ${name}`, async (t) => {
    const read = await app.readWav(write(tempDir(t), 'a.wav', wavBytes(RATE, 5 * RATE, level)));
    assert.equal(read.ok, true);
    assert.deepEqual(rowOf(read.wav, 0, { ...app, capture: CAPTURE }), row);
  });
}

test('rowOf: counts from the note-on, and gives no row for a WAV that ends before the note', async (t) => {
  const noteOn = 2 * RATE;
  const bytes = (frames) => wavBytes(RATE, frames, (i) => (i < noteOn || i >= noteOn + 0.3 * RATE ? LOUD : 0));
  const dir = tempDir(t);
  const { wav } = await app.readWav(write(dir, 'a.wav', bytes(7 * RATE)));
  assert.deepEqual(rowOf(wav, noteOn, { ...app, capture: CAPTURE }), { passesToday: false, passesPerSegment: true, firstAudibleMs: 300 });
  const { wav: short } = await app.readWav(write(dir, 'b.wav', bytes(7 * RATE - 1)));
  assert.throws(() => rowOf(short, noteOn, { ...app, capture: CAPTURE }), /ends/);
});

// ---- the decision -----------------------------------------------------------------------------------------------------

const GOOD = { passesToday: true, passesPerSegment: true, firstAudibleMs: 0 };
const LATE = { passesToday: false, passesPerSegment: true, firstAudibleMs: 700 };
const SILENT = { passesToday: false, passesPerSegment: false, firstAudibleMs: null };
/** The given numbers of good, late and silent presets, in this order, as p1, p2, ... */
const presets = (...counts) => [GOOD, LATE, SILENT].flatMap((row, k) => Array.from({ length: counts[k] ?? 0 }, () => row))
  .map((row, i) => ({ id: `p${i + 1}`, ...row }));

test('decide: when a remedy is needed, when to stop, and which presets are slow by the check then in use', () => {
  const cases = [
    [presets(42), GOOD, { needed: 38, passing: 42, remedy: false, stop: false, slow: [] }],
    // The four would pass the other check, but that one is not in use.
    [presets(38, 4), GOOD, { needed: 38, passing: 38, remedy: false, stop: false, slow: ['p39', 'p40', 'p41', 'p42'] }],
    [presets(37, 4, 1), GOOD, { needed: 38, passing: 37, remedy: true, stop: false, slow: ['p42'] }],
    [presets(42), LATE, { needed: 38, passing: 42, remedy: true, stop: false, slow: [] }],
    [presets(0, 38, 4), LATE, { needed: 38, passing: 0, remedy: true, stop: false, slow: ['p39', 'p40', 'p41', 'p42'] }],
    [presets(30, 7, 5), GOOD, { needed: 38, passing: 30, remedy: true, stop: true, slow: ['p38', 'p39', 'p40', 'p41', 'p42'] }],
    [presets(42), SILENT, { needed: 38, passing: 42, remedy: true, stop: true, slow: [] }],
  ];
  for (const [rows, defaultSound, decision] of cases) {
    assert.equal(rows.length, 42);
    assert.deepEqual(decide({ presets: rows, defaultSound }), decision);
  }
  assert.equal(decide({ presets: presets(11), defaultSound: GOOD }).needed, 10); // 9.9, rounded up
});

test('slowSentence: the fixed form', () => {
  assert.equal(slowSentence(LATE), 'Slow to start: first audible after about 700 ms.');
  assert.equal(slowSentence(SILENT), 'Not audible in the first 5 s.');
});

// ---- the generation test ----------------------------------------------------------------------------------------------

const HOST = `${PHASE_TREE}/bin/Release/demo_host.exe`;
const BUNDLE = `${PHASE_TREE}/VST3/Release/Alpha.vst3`;
const PLUGIN = `${BUNDLE}/Contents/x86_64-win/Alpha.vst3`;
const GENERATION_TEST = 'tests/host-real/metadata-alpha.test.ts';

test('generationTestCommand: npm without a shell, and both variables as absolute paths', () => {
  const { command, args, env } = generationTestCommand(
    { plugin: 'alpha', host: HOST, bundle: BUNDLE }, { generationTest: GENERATION_TEST }, { KEPT: '1' });
  assert.equal(command, process.execPath);
  assert.equal(args[0], path.join(path.dirname(process.execPath), 'node_modules', 'npm', 'bin', 'npm-cli.js'));
  assert.deepEqual(args.slice(1), ['--prefix', 'apps/krate-demo', 'run', 'test:host', '--', GENERATION_TEST]);
  assert.deepEqual(env, { KEPT: '1', KRATE_DEMO_HOST_EXE: abs(HOST), KRATE_DEMO_ALPHA_VST3: abs(BUNDLE) });
  assert.ok(path.isAbsolute(env.KRATE_DEMO_HOST_EXE) && path.isAbsolute(env.KRATE_DEMO_ALPHA_VST3));
});

// ---- the lane on a planted repository ---------------------------------------------------------------------------------

const SEED = { relativePath: 'Vendor/Alpha/update_state.json', content: '{"last": 0}\n', sessionStartKeys: ['last'] };
const LANE_RATE = 8000; // small WAVs
const CONFIGURATION = {
  schemaVersion: 1, process: { sampleRate: LANE_RATE, blockSize: 256, channels: 'mono' }, capture: CAPTURE, seeds: [SEED], retries: 1,
};
const RECORD_FILE = `${laneRecords('alpha', 'b16')}/result.json`;
const CACHE = 'VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF\nVSTWORK_INSTALL_PRESETS:BOOL=OFF\n';
const DATA_FILE = 'specs/later/evidence/acceptance-alpha.json';
const SNAPSHOT_FOLDER = 'apps/krate-demo/tests/fixtures/demo-files/alpha';
const EXAMPLE = readJson(abs('apps/krate-demo/tests/fixtures/demo-files/example/plugin-metadata.json'));

const presetId = (n) => `preset.bank.sound_${String(n).padStart(2, '0')}`;

/** The bytes of a snapshot of the invented plugin with `count` factory presets. */
function snapshotBytes(count) {
  const snapshot = structuredClone(EXAMPLE);
  const ids = Array.from({ length: count }, (_, i) => presetId(i + 1));
  snapshot.authoring.presets = ids.map((id) => ({ ...EXAMPLE.authoring.presets[0], id }));
  snapshot.adapter.presets = ids.map((id) => ({ ...EXAMPLE.adapter.presets[0], presetId: id, path: `Q:\\presets\\${id}.vstpreset` }));
  return Buffer.from(`${JSON.stringify(snapshot)}\n`);
}

/**
 * A repository in which everything the lane asks holds, and the scripted seams. `sounds` maps a preset ID, or `default`, to
 * what its session does: `level(ms since note-on)`, `loadError`, `wav: 'missing' | 'unreadable' | 'short'`, `outcome`,
 * `failures`, `stuck`. `events` lists what was started, in order.
 */
function plantLane(t, { count = 2, sounds = {} } = {}) {
  const repo = tempDir(t);
  const data = {
    schemaVersion: 1, plugin: 'alpha', bundle: BUNDLE, host: HOST, sidecar: 'plugins/alpha/demo/metadata.json',
    runConfiguration: 'specs/later/evidence/projects/alpha/run-configuration.json',
    manual: { file: 'specs/later/evidence/projects/alpha/manual.html', url: 'https://example.com/alpha/manual.html' },
    demoFile: null, trialRecord: null, segmentEdit: null, narrationEdit: null,
  };
  const laneData = {
    schemaVersion: 1, generationTest: GENERATION_TEST, snapshotFolder: SNAPSHOT_FOLDER, demonstration: 'a/b.json', coveredHighlight: null,
  };
  const record = {
    schemaVersion: 1, lane: 'b16', plugin: 'alpha', head: HEAD, pass: true,
    binaries: { host: { path: HOST, bytes: 4, sha256: sha256('host') }, plugin: { path: PLUGIN, bytes: 6, sha256: sha256('plugin') } },
  };
  const lane = {
    repo, data, laneData, record, scratch: path.join(repo, 'scratch'), snapshotFolder: path.join(repo, SNAPSHOT_FOLDER),
    records: path.join(repo, 'specs/later/evidence/records'), snapshot: snapshotBytes(count),
    events: [], commands: [], sessions: [], lines: [], appExit: {}, testExit: 0,
  };
  lane.save = () => {
    write(repo, DATA_FILE, data);
    write(repo, path.join(path.dirname(data.runConfiguration), 'lane-data.json'), laneData);
  };
  lane.save();
  write(repo, HOST, 'host');
  write(repo, PLUGIN, 'plugin');
  write(repo, `${PHASE_TREE}/CMakeCache.txt`, CACHE);
  write(repo, data.runConfiguration, CONFIGURATION);
  write(repo, RECORD_FILE, record);

  lane.seams = {
    repo, scratch: lane.scratch, say: (line) => lane.lines.push(line), gitDiffQuiet: () => 0, hosts: () => [], busy: () => null,
    head: () => HEAD, sleep: async () => {},
    runApp: async (label, args, options) => {
      lane.events.push(args[0]);
      lane.commands.push({ args, options });
      if (args[0] === 'init') fs.mkdirSync(args[1], { recursive: true });
      if (args[0] === 'metadata') write(args[1], 'metadata/plugin-metadata.json', lane.snapshot);
      return { label, exitCode: lane.appExit[args[0]] ?? 0, timedOut: false, stdout: '', stderr: 'planted reason' };
    },
    runChild: async (label, exe, args, options) => {
      lane.events.push('generation test');
      lane.commands.push({ exe, args, options });
      return { label, exitCode: lane.testExit, timedOut: false, stdout: 'planted output\n', stderr: '' };
    },
    openHostSession: async (options) => {
      lane.events.push('session');
      const session = scriptedSession(options, sounds);
      lane.sessions.push(session);
      return session;
    },
  };
  lane.run = (...options) => main([DATA_FILE, ...options], lane.seams);
  return lane;
}

function scriptedSession(options, sounds) {
  const calls = [['open']];
  const call = (name, ...args) => calls.push([name, ...args]);
  let samples = 0;
  let wavPath;
  let noteOn;
  let sound = sounds.default ?? {};
  return {
    options,
    openedWithTemp: os.tmpdir(), // where the application makes the session's profile
    calls,
    get noteOn() { return noteOn; },
    async loadPreset(id) {
      call('loadPreset', id);
      sound = sounds[id] ?? {};
      if (sound.loadError) throw new Error(sound.loadError);
    },
    async configure(config) {
      call('configure', config);
      return config;
    },
    async start(file) {
      call('start');
      wavPath = file;
    },
    async stats() {
      if (!sound.stuck) samples += LANE_RATE / 4;
      return { samples: String(samples), lateBlocks: 3, maxLatenessNs: '2500000' };
    },
    async uploadSchedule(items, { atSample }) {
      call('uploadSchedule', items, { samples, atSample });
      noteOn = atSample + 7; // the summary counts, not the request
      return { firstSample: String(noteOn), lastSample: String(noteOn + 5 * LANE_RATE) };
    },
    async stop() {
      call('stop', samples);
      const level = (i) => (i < noteOn ? 0 : (sound.level ?? (() => LOUD))(((i - noteOn) * 1000) / LANE_RATE));
      const frames = sound.wav === 'short' ? noteOn + 4 * LANE_RATE : samples;
      if (sound.wav === 'unreadable') fs.writeFileSync(wavPath, 'this is not a sound file');
      else if (sound.wav !== 'missing') fs.writeFileSync(wavPath, wavBytes(LANE_RATE, frames, level));
    },
    async shutdown() {
      call('shutdown');
      const { failures = [], outcome = 'stopped' } = sound;
      return { outcome, record: { ok: outcome === 'stopped' && failures.length === 0, failures } };
    },
    async abort(reason) {
      call('abort', reason);
      return { outcome: 'killed' };
    },
  };
}

const names = ({ calls }) => calls.map(([name]) => name);

test('the lane: snapshot, generation test, then each sound in a session of its own', async (t) => {
  const lane = plantLane(t);
  const tempBefore = os.tmpdir();
  assert.equal(await lane.run(), 0, lane.lines.join('\n'));
  assert.deepEqual(lane.events, ['init', 'metadata', 'generation test', 'session', 'session', 'session']);

  const folder = path.join(lane.scratch, 'alpha', 'lane-m18');
  const project = path.join(folder, 'project');
  const at = (file) => path.join(lane.repo, file);
  const [init, metadata, generation] = lane.commands;
  assert.deepEqual(init.args, ['init', project, '--module', at(BUNDLE)]);
  assert.deepEqual(metadata.args, ['metadata', project, '--host', at(HOST), '--sidecar', at(lane.data.sidecar)]);
  assert.deepEqual(fs.readFileSync(path.join(project, 'run-configuration.json')), fs.readFileSync(at(lane.data.runConfiguration)));
  for (const { options } of lane.commands) {
    for (const name of ['TEMP', 'TMP']) assert.ok(options.env[name].startsWith(`${folder}${path.sep}`), options.env[name]);
  }
  assert.equal(generation.args.at(-1), GENERATION_TEST);
  assert.equal(generation.options.env.KRATE_DEMO_ALPHA_VST3, at(BUNDLE));

  const [defaultSound, first] = lane.sessions;
  assert.deepEqual(names(defaultSound), ['open', 'configure', 'start', 'uploadSchedule', 'stop', 'shutdown']);
  assert.deepEqual(names(first), ['open', 'loadPreset', 'configure', 'start', 'uploadSchedule', 'stop', 'shutdown']);
  assert.deepEqual(first.calls[1], ['loadPreset', presetId(1)]);
  assert.deepEqual(first.calls[2], ['configure', { ...CONFIGURATION.process, pacing: 'realtime' }]);
  const [, items, { samples, atSample }] = first.calls[4];
  assert.deepEqual(items, [{ kind: 'note', atMs: 0, note: 60, velocity: 100, durationMs: 5000 }]);
  assert.ok(samples >= LANE_RATE, `${samples} samples before the note`);
  assert.ok(atSample > samples, 'the note is not in the past');
  assert.ok(first.calls[5][1] >= first.noteOn + 5.1 * LANE_RATE, 'the recording goes on past the note');

  const { options } = first;
  assert.equal(options.hostExe, at(HOST));
  assert.equal(options.modulePath, at(BUNDLE));
  assert.equal(options.classId, EXAMPLE.plugin.classId);
  assert.equal(options.parameterMap.entries.length, EXAMPLE.adapter.parameters.length);
  assert.deepEqual(options.presetMap.entries.map((e) => e.presetId), [presetId(1), presetId(2)]);
  assert.equal(new Set(lane.sessions.map((s) => s.options.workDir)).size, 3);
  assert.ok(lane.sessions.every((s) => s.options.workDir.startsWith(`${folder}${path.sep}`)));
  // The host refuses a profile that does not lie directly under its own TEMP.
  for (const { options: { env }, openedWithTemp } of lane.sessions) {
    assert.deepEqual([env.TEMP, env.TMP], [openedWithTemp, openedWithTemp]);
    assert.ok(openedWithTemp.startsWith(`${folder}${path.sep}`), openedWithTemp);
  }
  assert.equal(os.tmpdir(), tempBefore);
});

test('43 sessions for 42 presets, the seeds in each; onsets.json has one preset per line, the snapshot its README', async (t) => {
  const lane = plantLane(t, { count: 42, sounds: {
    default: { level: (ms) => (ms >= 740 ? LOUD : 0) },
    [presetId(3)]: { level: () => 0 },
    [presetId(5)]: { level: (ms) => (ms >= 120 ? LOUD : 0) },
  } });
  assert.equal(await lane.run(), 0, lane.lines.join('\n'));
  assert.equal(lane.sessions.length, 43);
  for (const { options } of lane.sessions) assert.deepEqual(options.seeds, [SEED]);

  const file = path.join(lane.records, 'onsets.json');
  const text = fs.readFileSync(file, 'utf8');
  const onsets = readVersioned(file);
  assert.deepEqual(Object.keys(onsets), ['schemaVersion', 'lane', 'plugin', 'head', 'snapshotSha256', 'note', 'process', 'floorDbfs',
    'windowMs', 'defaultSound', 'presets', 'decision']);
  const { presets: rows, ...rest } = onsets;
  assert.deepEqual(rest, {
    schemaVersion: 1, lane: 'm18', plugin: 'alpha', head: HEAD, snapshotSha256: sha256(lane.snapshot),
    note: { midi: 60, velocity: 100, holdMs: 5000 }, process: CONFIGURATION.process, floorDbfs: -60, windowMs: 50,
    defaultSound: { passesToday: false, passesPerSegment: true, firstAudibleMs: 700 },
    decision: { needed: 38, passing: 40, remedy: true, stop: false, slow: [presetId(3)] },
  });
  assert.deepEqual(rows.map(({ id }) => id), Array.from({ length: 42 }, (_, i) => presetId(i + 1)));
  assert.deepEqual(rows[2], { id: presetId(3), passesToday: false, passesPerSegment: false, firstAudibleMs: null });
  assert.deepEqual(rows[4], { id: presetId(5), passesToday: false, passesPerSegment: true, firstAudibleMs: 100 });
  const presetLines = text.split('\n').filter((line) => line.includes('"id"'));
  assert.deepEqual(presetLines.map((line) => JSON.parse(line.replace(/,$/, ''))), rows);

  assert.deepEqual(fs.readFileSync(path.join(lane.snapshotFolder, 'plugin-metadata.json')), lane.snapshot);
  const readme = fs.readFileSync(path.join(lane.snapshotFolder, 'README.md'), 'utf8');
  assert.ok(readme.includes(`Snapshot SHA-256: \`${sha256(lane.snapshot)}\``));
  assert.ok(readme.includes(HEAD));
  assert.ok(readme.includes(`lane-m18.mjs ${DATA_FILE}\``));

  const result = readVersioned(path.join(lane.records, 'lane-m18', 'result.json'));
  assert.deepEqual([result.lane, result.plugin, result.head, result.pass], ['m18', 'alpha', HEAD, true]);
  assert.ok(result.checks.length > 0 && result.checks.every((c) => c.pass));
  assert.equal(typeof result.wallMs, 'number');
  assert.equal(result.sounds.length, 43);
  assert.deepEqual([result.sounds[1].id, result.sounds[1].lateBlocks], [presetId(1), 3]);

  const output = lane.lines.join('\n');
  assert.ok(output.includes(`${presetId(3)}: Not audible in the first 5 s.`));
  assert.ok(!output.includes(`${presetId(5)}: `)); // it passes the check that is then in use
  assert.match(lane.lines.at(-1), /^lane-m18: PASS/);
});

test('--snapshot: the snapshot and the generation test, no onset, and the measured onsets stay', async (t) => {
  const lane = plantLane(t);
  const onsets = write(lane.records, 'onsets.json', 'measured before');
  assert.equal(await lane.run('--snapshot'), 0, lane.lines.join('\n'));
  assert.deepEqual(lane.events, ['init', 'metadata', 'generation test']);
  assert.equal(fs.readFileSync(onsets, 'utf8'), 'measured before');
  assert.equal(readJson(path.join(lane.records, 'lane-m18', 'result.json')).pass, true);
  assert.ok(fs.readFileSync(path.join(lane.snapshotFolder, 'README.md'), 'utf8').includes(`${DATA_FILE} --snapshot\``));
});

// ---- what goes wrong --------------------------------------------------------------------------------------------------

/** Exit 1, and the last line names the check. An earlier onsets.json was there. Gives the whole output. */
async function failsAt(lane, check) {
  write(lane.records, 'onsets.json', 'measured before');
  assert.equal(await lane.run(), 1);
  assert.match(lane.lines.at(-1), new RegExp(`^lane-m18: FAIL .*\\b${check}\\b`));
  assert.equal(readJson(path.join(lane.records, 'lane-m18', 'result.json')).pass, false);
  return lane.lines.join('\n');
}
const hasOnsets = (lane) => fs.existsSync(path.join(lane.records, 'onsets.json'));

test('a preset that is refused: its session is aborted and no other one is measured', async (t) => {
  const lane = plantLane(t, { count: 3, sounds: { [presetId(1)]: { loadError: 'planted refusal' } } });
  assert.match(await failsAt(lane, 'onsets'), new RegExp(`${presetId(1)}: planted refusal`));
  assert.equal(lane.sessions.length, 2);
  assert.deepEqual(names(lane.sessions[1]), ['open', 'loadPreset', 'abort']);
  assert.match(lane.sessions[1].calls[2][1], /planted refusal/);
  assert.ok(!hasOnsets(lane));
});

const NO_ROW = {
  'no WAV': [{ wav: 'missing' }, /missing/],
  'a file that is no WAV': [{ wav: 'unreadable' }, /not a RIFF/],
  'a WAV shorter than the note': [{ wav: 'short' }, /ends/],
  'a host that crashed': [{ outcome: 'crashed' }, /crashed/],
  'a recording with a gap': [{ failures: [{ name: 'wav_ring_overflow', count: 2 }] }, /wav_ring_overflow/],
};
for (const [name, [sound, reason]] of Object.entries(NO_ROW)) {
  test(`no row for ${name}: the preset is named, exit 1`, async (t) => {
    const lane = plantLane(t, { sounds: { [presetId(1)]: sound } });
    assert.match(await failsAt(lane, 'onsets'), new RegExp(`${presetId(1)}: .*${reason.source}`));
    assert.equal(lane.sessions.length, 2);
    assert.ok(!hasOnsets(lane));
  });
}

test('a host whose samples stand still does not hold the lane', async (t) => {
  const lane = plantLane(t, { sounds: { default: { stuck: true } } });
  assert.match(await failsAt(lane, 'onsets'), /default sound: .*sample/);
  assert.deepEqual(names(lane.sessions[0]), ['open', 'configure', 'start', 'abort']);
});

test('a decision to stop: exit 1, ask the user; the measurement is kept', async (t) => {
  const lane = plantLane(t, { sounds: { default: { level: () => 0 } } });
  assert.match(await failsAt(lane, 'decision'), /ask the user/);
  assert.equal(readJson(path.join(lane.records, 'onsets.json')).decision.stop, true);
});

test('a failed command, metadata that is no snapshot and a red generation test end the lane before the onsets', async (t) => {
  const failed = plantLane(t);
  failed.appExit.metadata = 3;
  assert.match(await failsAt(failed, 'snapshot'), /metadata ended with exit code 3: planted reason/);
  const invalid = plantLane(t);
  invalid.snapshot = Buffer.from('{"schemaVersion": 1}');
  await failsAt(invalid, 'snapshot');
  for (const lane of [failed, invalid]) assert.ok(!fs.existsSync(lane.snapshotFolder));
  const red = plantLane(t);
  red.testExit = 1;
  assert.match(await failsAt(red, 'generation'), /planted output/);
  for (const lane of [failed, invalid, red]) {
    assert.equal(lane.sessions.length, 0);
    assert.ok(hasOnsets(lane)); // nothing was measured in its place
  }
});

test('a host process that is left at the end: exit 1 with its process ID', async (t) => {
  const lane = plantLane(t);
  let asked = 0;
  lane.seams.hosts = () => (asked++ === 0 ? [] : ['4711@2026-01-01T00:00:00']);
  assert.match(await failsAt(lane, 'cleanup'), /4711@/);
});

test('a snapshot without factory presets: exit 2, nothing written', async (t) => {
  const lane = plantLane(t, { count: 0 });
  assert.equal(await lane.run(), 2);
  assert.match(lane.lines.at(-1), /^lane-m18: refused: .*no factory preset/);
  assert.deepEqual(lane.events, ['init', 'metadata']);
  assert.ok(!fs.existsSync(lane.snapshotFolder) && !fs.existsSync(lane.records));
});

test('no record holds the user\'s home folder', async (t) => {
  const lane = plantLane(t, { sounds: { [presetId(1)]: { loadError: `cannot read ${path.join(os.homedir(), 'AppData', 'a.log')}` } } });
  await failsAt(lane, 'onsets');
  const text = fs.readFileSync(path.join(lane.records, 'lane-m18', 'result.json'), 'utf8');
  assert.match(text, /cannot read <home>/);
  assert.ok(!text.toLowerCase().includes(JSON.stringify(os.homedir()).slice(1, -1).toLowerCase()));
});

// One planted defect each: what to break, and what the message must name.
const configure = (lane, value) => write(lane.repo, lane.data.runConfiguration, { ...CONFIGURATION, ...value });
const rebuild = (lane, value) => write(lane.repo, RECORD_FILE, { ...lane.record, ...value });
const cache = (lane, off, on) => write(lane.repo, `${PHASE_TREE}/CMakeCache.txt`, CACHE.replace(off, on));
const rename = (lane, value) => {
  Object.assign(lane.data, value);
  lane.save();
};
const DEFECTS = {
  'no run configuration': [(lane) => fs.rmSync(path.join(lane.repo, lane.data.runConfiguration)), /run-configuration\.json/],
  'a run configuration the application refuses': [(lane) => configure(lane, { retries: 9 }), /\/retries/],
  'a configuration without a session-start seed': [
    (lane) => configure(lane, { seeds: [{ ...SEED, sessionStartKeys: undefined }] }), /sessionStartKeys/],
  'no build record': [(lane) => fs.rmSync(path.join(lane.repo, RECORD_FILE)), /lane-b16-alpha\/result\.json is missing/],
  'a build record of another plugin': [(lane) => rebuild(lane, { plugin: 'beta' }), /about beta/],
  'a build record of another version': [(lane) => rebuild(lane, { schemaVersion: 2 }), /schemaVersion 2/],
  'a build that did not pass': [(lane) => rebuild(lane, { pass: false }), /did not pass/],
  'a build record without binaries': [(lane) => rebuild(lane, { binaries: { host: null, plugin: null } }), /no host binary/],
  'a changed host': [(lane) => write(lane.repo, HOST, 'other'), /demo_host\.exe \(host\) changed/],
  'a changed plugin': [(lane) => write(lane.repo, PLUGIN, 'other'), /Alpha\.vst3 \(plugin\) changed/],
  'a missing binary': [(lane) => fs.rmSync(path.join(lane.repo, PLUGIN)), /Alpha\.vst3 \(plugin\) is missing/],
  'changed build inputs': [(lane) => { lane.seams.gitDiffQuiet = () => 1; }, /changed since the build/],
  'a build commit outside the history': [(lane) => { lane.seams.gitDiffQuiet = () => 128; }, /history/],
  'a record of another host': [(lane) => rename(lane, { host: `${PHASE_TREE}/bin/Release/other_host.exe` }), /other_host\.exe/],
  'a record of another plugin binary': [(lane) => rename(lane, { bundle: `${PHASE_TREE}/VST3/Release/Beta.vst3` }), /Beta\.vst3/],
  'the bundle switch ON': [(lane) => cache(lane, 'FOLDER:BOOL=OFF', 'FOLDER:BOOL=ON'), /VSTWORK_COPY_TO_VST3_FOLDER/],
  'the preset switch ON': [(lane) => cache(lane, 'PRESETS:BOOL=OFF', 'PRESETS:BOOL=ON'), /VSTWORK_INSTALL_PRESETS/],
  'another host process': [(lane) => { lane.seams.hosts = () => ['4711@2026-01-01T00:00:00']; }, /4711@/],
  'a process list that cannot be read': [(lane) => { lane.seams.hosts = () => { throw new Error('process list unreadable'); }; }, /unreadable/],
  'a busy machine': [(lane) => { lane.seams.busy = () => 'cl.exe (pid 12)'; }, /busy: cl\.exe/],
  'a broken data file': [(lane) => rename(lane, { extra: 1 }), /unknown member extra/],
  'broken lane data': [(lane) => {
    lane.laneData.schemaVersion = 2;
    lane.save();
  }, /lane-data\.json.*schemaVersion 2/],
};
for (const [name, [plant, pattern]] of Object.entries(DEFECTS)) {
  test(`exit 2 and nothing started: ${name}`, async (t) => {
    const lane = plantLane(t);
    plant(lane);
    for (const options of [[], ['--snapshot']]) {
      assert.equal(await lane.run(...options), 2);
      assert.match(lane.lines.at(-1), /^lane-m18: refused: /);
      assert.match(lane.lines.at(-1), pattern);
    }
    assert.deepEqual(lane.events, []);
    assert.ok(!fs.existsSync(lane.scratch) && !fs.existsSync(lane.records) && !fs.existsSync(lane.snapshotFolder));
  });
}

test('usage: exit 2, nothing started', async (t) => {
  const lane = plantLane(t);
  const outside = write(tempDir(t), 'acceptance-alpha.json', lane.data);
  for (const argv of [[], ['--snapshot'], [DATA_FILE, '--other'], [DATA_FILE, '--snapshot', 'x'], ['no/such.json'], [outside]]) {
    assert.equal(await main(argv, lane.seams), 2, argv.join(' '));
    assert.match(lane.lines.at(-1), /^lane-m18: refused: /);
  }
  assert.deepEqual(lane.events, []);
});

test('lane-m18.mjs names no plugin', () => {
  // The rule of tools/lint-demo-plugin-names.js: the folders of plugins/ but `shared`, in any letter case.
  const folders = fs.readdirSync(abs('plugins'), { withFileTypes: true }).filter((d) => d.isDirectory()).map((d) => d.name.toLowerCase())
    .filter((name) => name !== 'shared');
  assert.ok(folders.length > 0);
  const text = fs.readFileSync(path.join(import.meta.dirname, 'lane-m18.mjs'), 'utf8').toLowerCase();
  assert.deepEqual(folders.filter((name) => text.includes(name)), []);
});
