// Tests for lane-l22.mjs (specs/krate-demo-phase22 tasks.md T060; spec SC-029, SC-031).
// Run: node --test specs/krate-demo-phase22/evidence/lane-l22.test.mjs
// A planted repository, scratch folder and voice folder per case, all in the OS temporary folder. The application's commands
// are played by doubles that leave planted execution logs and an assembly behind, so no plugin, host, window or FFmpeg
// starts. The assembly is made by the application's own builder, and the logs pass its own reader.
import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

import { abs, laneConfiguration, loadApp } from './lane-common.mjs';
import { main, measureNotes, timingProblems } from './lane-l22.mjs';

const app = await loadApp({
  'src/assembly/build.ts': ['buildAssembly'],
  'src/assembly/constants.ts': ['DEFAULT_RENDER_SETTINGS'],
  'src/assembly/schemas.ts': ['assemblyText'],
  'src/engine/execution-log.ts': ['readExecutionLog'],
  'src/project/kinds.ts': ['expectedPath'],
});

const LOG_FIXTURE = JSON.parse(fs.readFileSync(abs('apps/krate-demo/contracts/execution/fixtures/valid/execution-log/completed.json'), 'utf8'));
const CONFIGURATION = await laneConfiguration();
const SHA = 'a'.repeat(64);
const VIDEO = 'the finished video';
const sha256 = (data) => crypto.createHash('sha256').update(data).digest('hex');
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));

function write(file, content) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, typeof content === 'string' || Buffer.isBuffer(content) ? content : `${JSON.stringify(content, null, 2)}\n`);
}
function tempDir(t) {
  const dir = fs.realpathSync.native(fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-l22-')));
  t.after(() => fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));
  return dir;
}
// Every file below `dir` with its content, by relative path.
const tree = (dir) => Object.fromEntries(fs.readdirSync(dir, { recursive: true, withFileTypes: true })
  .filter((d) => d.isFile()).map((d) => path.join(d.parentPath, d.name))
  .map((file) => [path.relative(dir, file).replaceAll('\\', '/'), fs.readFileSync(file, 'utf8')]));

// ---- planted segments, logs and assemblies ----------------------------------------------------------------------------

const NOTE = { type: 'midi', action: 'play_note', note: 48, velocity: 100, durationMs: 500 };
const PLANNED_WAIT_MS = 2000;
const LISTEN_MS = 3000;

/** Talk, then listen: a highlight, the narration wait, a marker, the note and its release. */
const TALK = [
  { type: 'presentation', action: 'highlight', elementId: 'main.mass' },
  { type: 'wait', durationMs: PLANNED_WAIT_MS, untilNarrationEnds: true },
  { type: 'capture_marker', marker: 'listen' },
  NOTE,
  { type: 'wait', durationMs: LISTEN_MS },
];
const PLAIN = [NOTE, { type: 'wait', durationMs: 5000 }];
const WITHOUT_NOTE = [NOTE, { type: 'wait', durationMs: 5000 }, { type: 'wait', durationMs: PLANNED_WAIT_MS, untilNarrationEnds: true }];

/**
 * One segment. The recording added `liveMs` before the narration wait's end, and the picture freezes there for `freezeMs`, so
 * in a segment of TALK the note starts 2000 + liveMs + freezeMs after the voice does.
 */
const talk = (id, more = {}) => ({ id, actions: TALK, voiceMs: 3700, liveMs: 2000, freezeMs: 0, ...more });
const SEGMENTS = [talk('one'), { ...talk('two'), voiceMs: 1500, liveMs: 0 }, talk('three', { liveMs: 500, freezeMs: 1500 }),
  talk('last', { actions: PLAIN, liveMs: 0 })];

const lengthOf = (actions) => actions.reduce((ms, a) => ms + (a.type === 'wait' ? a.durationMs : 0), 0);

function demoOf(segments) {
  let startTimeMs = 0;
  return {
    schemaVersion: 1, pluginId: 'example_synth', pluginVersion: '1.2.0.0', title: 'Talk, then listen', targetDurationMs: 30_000,
    demoType: 'feature_deep_dive',
    segments: segments.map(({ id, actions }) => {
      const segment = { id, title: `Part ${id}`, purpose: 'Show it.', documentationReferences: [{ catalog: 'filter.cutoff' }],
        startTimeMs, actions, narrationSegmentId: `${id}_voice` };
      startTimeMs += lengthOf(actions);
      return segment;
    }),
    narration: segments.map(({ id }) => ({ id: `${id}_voice`, demoSegmentId: id, text: `About ${id}. Now listen.`, estimatedDurationMs: 1500 })),
  };
}

/** The execution log of a segment, the contract's fixture with this segment's actions, content and timing. */
function logOf({ id, actions, voiceMs, liveMs, timing }, index, { rate = 48_000, startSample = 96_000 } = {}) {
  const template = LOG_FIXTURE.actions[0];
  const at = (ms) => Math.round((ms * rate) / 1000);
  let cursorMs = 0;
  let addedMs = 0;
  const wait = actions.findIndex((a) => a.untilNarrationEnds === true);
  const records = actions.map((action, j) => {
    const sample = at(cursorMs + addedMs);
    const { midi: _, ...bare } = template;
    const record = { ...bare, path: `/segments/${index}/actions/${j}`, type: action.type, cursorMs, sample, absoluteSample: startSample + sample,
      started: { ...template.started, sample, absoluteSample: startSample + sample },
      ...(action.type !== 'midi' ? {} : { midi: [['noteOn', 0], ['noteOff', action.durationMs]].map(([type, ms]) =>
        ({ type, note: action.note, velocity: 100, channel: 0, sample: at(cursorMs + addedMs + ms), absoluteSample: startSample + at(cursorMs + addedMs + ms) })) }) };
    if (action.type === 'wait') cursorMs += action.durationMs;
    if (j === wait) addedMs = liveMs;
    return record;
  });
  return {
    ...structuredClone(LOG_FIXTURE), segment: { id, index, path: `/segments/${index}` }, actions: records,
    capture: { ...structuredClone(LOG_FIXTURE.capture), content: { startSample, endSample: startSample + at(lengthOf(actions) + liveMs) } },
    narrationTiming: timing ?? { narrationSegmentId: `${id}_voice`, voiceState: 'current', voiceSha256: SHA, voiceDurationMs: voiceMs,
      source: 'voice', holdPoints: [{ actionIndex: null, marker: null }], holds: liveMs > 0 ? [{ actionIndex: wait, holdMs: liveMs }] : [] },
  };
}

/** The assembly that the application's own builder makes of such recordings. */
function assemblyOf(segments, { rate = 48_000, startSample = 96_000 } = {}) {
  const demo = demoOf(segments);
  const items = [];
  const recordings = new Map();
  let startMs = 0;
  for (const { id, actions, voiceMs, liveMs, freezeMs } of segments) {
    const contentMs = lengthOf(actions) + liveMs;
    items.push({ kind: 'segment', segmentId: id, startMs, contentMs, voiceState: 'current', result: 'fits', missingMs: freezeMs,
      holds: freezeMs > 0 ? [{ marker: null, atContentMs: PLANNED_WAIT_MS + liveMs, holdMs: freezeMs, place: 'narration_wait' }] : [],
      narration: { narrationSegmentId: `${id}_voice`, source: 'voice', startMs, endMs: startMs + voiceMs, voicePath: `voice/${id}_voice.wav` } });
    recordings.set(id, { video: { path: app.expectedPath('screen-recording', id), sha256: SHA }, audio: { path: app.expectedPath('plugin-audio', id), sha256: SHA },
      videoSize: { width: 960, height: 600 }, frameRate: 60, sampleRate: rate, channels: 2,
      content: { startSample, endSample: startSample + Math.round((contentMs * rate) / 1000) }, preRollOffsetMs: -198.19 });
    startMs += contentMs + freezeMs;
  }
  return app.buildAssembly({ profile: 'export', demo, fit: { items, durationMs: startMs }, recordings,
    settings: { ...app.DEFAULT_RENDER_SETTINGS, closingLines: ['Example Synth'] },
    narrationTrack: { path: 'media/narration.wav', sha256: SHA } });
}

const logsOf = (segments, options) => new Map(segments.map((s, i) => [s.id, logOf(s, i, options)]));
const measured = (segments, options) => measureNotes(demoOf(segments), logsOf(segments, options), assemblyOf(segments, options));

test('the planted logs are logs of the application', () => {
  for (const log of logsOf(SEGMENTS).values()) assert.doesNotThrow(() => app.readExecutionLog(JSON.stringify(log)));
});

// ---- the first note after the voice -----------------------------------------------------------------------------------

test('a note 300 ms after the voice passes, one 299 ms after it does not', () => {
  // By a live hold, by a freeze of the picture, and by both; at both rates and with another start of the content.
  for (const options of [{}, { rate: 44_100, startSample: 48_000 }]) {
    for (const [liveMs, freezeMs] of [[2000, 0], [0, 2000], [1300, 700]]) {
      const lead = talk('lead', { actions: PLAIN, liveMs: 0 }); // the measured segment does not start at 0
      const good = measured([lead, talk('part', { liveMs, freezeMs })], options);
      assert.deepEqual([good.rows.map((r) => r.gapMs), good.withoutNote, good.tooEarly], [[300], [], []]);

      const early = measured([lead, talk('part', liveMs > 0 ? { liveMs: liveMs - 1, freezeMs } : { liveMs, freezeMs: freezeMs - 1 })], options);
      assert.deepEqual([early.rows[0].gapMs, early.withoutNote], [299, []]);
      assert.equal(early.tooEarly.length, 1);
      assert.match(early.tooEarly[0], /^part: .*299 ms/);
    }
  }
});

test('the voice\'s length counts with its fraction', () => {
  assert.deepEqual(measured([talk('part', { voiceMs: 3699.6 })]).tooEarly, []);
  const late = measured([talk('part', { voiceMs: 3700.4 })]);
  assert.deepEqual([late.rows[0].gapMs, late.tooEarly.length], [299.6, 1]);
});

test('the times are those of the finished video', () => {
  const { rows } = measured([talk('lead', { actions: PLAIN, liveMs: 0 }), talk('part')]);
  const from = app.DEFAULT_RENDER_SETTINGS.openingTitleMs + 5000;
  assert.deepEqual(rows, [{ segmentId: 'part', waitAction: 1, voiceEndMs: from + 3700, noteMs: from + 4000, gapMs: 300 }]);
});

test('a segment whose narration wait is followed by no note', () => {
  const { withoutNote, tooEarly, rows } = measured([talk('part'), talk('silent', { actions: WITHOUT_NOTE })]);
  assert.deepEqual([withoutNote, tooEarly, rows.map((r) => r.segmentId)], [['silent'], [], ['part', 'silent']]);
  assert.equal(rows[1].gapMs, null);
});

test('a segment without a narration wait is not measured', () => {
  assert.deepEqual(measured([talk('plain', { actions: PLAIN })]), { rows: [], withoutNote: [], tooEarly: [] });
});

test('another voice in the assembly than in the recording, and a note that is in no part', () => {
  const segments = [talk('part')];
  const demo = demoOf(segments);
  const other = measureNotes(demo, logsOf(segments), assemblyOf([talk('part', { voiceMs: 3000 })]));
  assert.match(other.tooEarly[0], /^part: .*another voice/);

  const assembly = assemblyOf(segments);
  const none = measureNotes(demo, logsOf(segments), { ...assembly, audio: { ...assembly.audio, plugin: [] } });
  assert.match(none.tooEarly[0], /^part: .*not in the assembly/);
});

test('a segment that was recorded with a misfit, without a voice, or by an older build', () => {
  const timing = (reason) => ({ narrationSegmentId: 'part_voice', voiceState: 'current', voiceSha256: SHA, voiceDurationMs: 20_000,
    source: 'file', reason, holdPoints: [{ actionIndex: null, marker: null }], holds: [] });
  const problems = (more, change = (log) => log) => {
    const segments = [talk('good'), talk('part', more)];
    return timingProblems(demoOf(segments), new Map([...logsOf(segments)].map(([id, log]) => [id, id === 'part' ? change(log) : log])));
  };
  assert.deepEqual(problems({}), []);
  assert.deepEqual(problems({ timing: timing('live_bound') }), ['part: recorded with the file\'s timing (live_bound)']);
  // The fault counts in a segment without a narration wait too.
  assert.deepEqual(problems({ actions: PLAIN, timing: timing('timeline_limit') }), ['part: recorded with the file\'s timing (timeline_limit)']);
  assert.deepEqual(problems({ timing: { ...timing('no_current_voice'), voiceState: 'missing' } }),
    ['part: recorded with the file\'s timing (no_current_voice)']);
  assert.equal(problems({}, ({ narrationTiming: _, ...log }) => log).length, 1);
});

// ---- the lane ---------------------------------------------------------------------------------------------------------

const EXAMPLE = 'apps/krate-demo/authoring/examples/profundum/type-feature_deep_dive.json';
const TREE = 'build/krate-demo-probes';
const HOST = `${TREE}/bin/Release/krate_demo_host.exe`;
const BUNDLE = `${TREE}/VST3/Release/Profundum.vst3`;
const RECORDS = 'specs/krate-demo-phase22/evidence/records/lane-l22';

function plant(t, segments = SEGMENTS) {
  const dir = tempDir(t);
  const p = { dir, repo: path.join(dir, 'repository').replaceAll('\\', '/'), scratch: path.join(dir, 'scratch'),
    voices: path.join(dir, 'My Voices', 'takes'), segments, lines: [], calls: [] };
  p.project = path.join(p.scratch, 'project');
  p.records = path.join(p.repo, RECORDS);
  write(path.join(p.repo, TREE, 'CMakeCache.txt'), 'VSTWORK_COPY_TO_VST3_FOLDER:BOOL=OFF\nVSTWORK_INSTALL_PRESETS:BOOL=OFF\n');
  write(path.join(p.repo, HOST), 'host');
  write(path.join(p.repo, BUNDLE, 'Contents/x86_64-win/Profundum.vst3'), 'plugin');
  write(path.join(p.repo, 'plugins/profundum/demo/metadata.json'), {});
  write(path.join(p.repo, EXAMPLE), demoOf(segments));
  for (const { id } of segments) write(path.join(p.voices, `${id}_voice.wav`), `the voice of ${id}`);

  // The commands of the application. `fail` names one that ends with exit code 1.
  const command = (args, options, cwd) => {
    p.calls.push({ args, cwd });
    const [name] = args;
    const exitCode = p.fail === name ? 1 : 0;
    if (name === 'init') write(path.join(p.project, 'project.json'), {});
    if (exitCode === 0 && name === 'run') {
      for (const [id, log] of logsOf(p.segments)) write(path.join(p.project, app.expectedPath('execution-log', id)), log);
    }
    if (exitCode === 0 && name === 'export') {
      write(path.join(p.project, app.expectedPath('assembly-config', undefined)), app.assemblyText(assemblyOf(p.segments)));
      write(path.join(p.project, app.expectedPath('final-video', undefined)), VIDEO);
    }
    const seen = ['import-voice', 'run', 'export'].includes(name) ? p.voices : 'its input'; // `prepare` is given no folder
    const stdout = options.clean(`${name} read ${seen}\n`);
    const stderr = options.clean(exitCode === 0 ? '' : `cannot read ${seen.replaceAll('\\', '/').toUpperCase()}\n`);
    write(options.log, `${stdout}${stderr}`);
    return Promise.resolve({ label: name, exitCode, timedOut: false, wallMs: 1, stdout, stderr });
  };
  const seams = {
    repo: p.repo, scratch: p.scratch, say: (line) => p.lines.push(line), head: () => 'b'.repeat(40), hosts: () => [], busy: () => null,
    desktop: () => Promise.resolve('QUNS_ACCEPTS_NOTIFICATIONS'), tools: () => ({ ffmpeg: 'ffmpeg.exe', ffprobe: 'ffprobe.exe' }),
    app: (label, args, options) => command(args, options),
    child: (label, exe, args, options) => command(args.slice(1), options, options.cwd),
  };
  p.main = (argv, more = {}) => {
    p.lines.length = 0;
    p.calls.length = 0;
    return main(argv, { ...seams, ...more });
  };
  p.run = (more) => p.main(['run', '--voices', p.voices], more);
  p.commands = () => p.calls.map(({ args }) => args[0]);
  p.result = () => readJson(path.join(p.records, 'result.json'));
  p.answer = (change) => {
    const file = path.join(p.records, 'answers.json');
    write(file, { ...readJson(file), ...change });
  };
  return p;
}

async function prepared(t, segments) {
  const p = plant(t, segments);
  assert.equal(await p.main(['prepare']), 0, p.lines.join('\n'));
  return p;
}
async function recorded(t) {
  const p = await prepared(t);
  assert.equal(await p.run(), 1, p.lines.join('\n'));
  assert.match(p.lines.at(-1), /^lane-l22: pending-judgement: 7\/7 checks passed; pace /);
  return p;
}

// Exit 2, the reason in the last line, no command started and no file other than before.
async function refused(p, argv, pattern, more) {
  const before = tree(p.dir);
  assert.equal(await p.main(argv, more), 2, p.lines.join('\n'));
  assert.match(p.lines.at(-1), /^lane-l22: refused: /);
  assert.match(p.lines.at(-1), pattern);
  assert.doesNotMatch(p.lines.join('\n'), /My Voices/i);
  assert.deepEqual(p.calls, []);
  assert.deepEqual(tree(p.dir), before);
}
const runRefused = (p, pattern, more) => refused(p, ['run', '--voices', p.voices], pattern, more);

// Exit 1 with exactly these failed checks.
async function failed(p, argv, ids) {
  assert.equal(await p.main(argv), 1, p.lines.join('\n'));
  assert.match(p.lines.at(-1), new RegExp(`^lane-l22: FAIL ${ids.join(', ')} \\(`));
}

test('prepare: the project with its seed, the example as demo.json, and the names of the voice files', async (t) => {
  const p = await prepared(t);
  assert.match(p.lines.at(-1), /^lane-l22: PASS (\d)\/\1 checks$/);
  assert.deepEqual(p.commands(), ['init', 'metadata', 'validate', 'narration-script']);
  assert.deepEqual(p.calls[0].args.slice(2), ['--module', abs(`${p.repo}/${BUNDLE}`)]);
  assert.ok(fs.readFileSync(path.join(p.project, 'run-configuration.json')).equals(CONFIGURATION));
  assert.ok(fs.readFileSync(path.join(p.project, 'demo.json')).equals(fs.readFileSync(path.join(p.repo, EXAMPLE))));
  for (const { id } of SEGMENTS) assert.ok(p.lines.some((line) => line.includes(`${id}_voice.wav`)), id);
});

test('prepare: refused, and nothing starts', async (t) => {
  const p = plant(t);
  await refused(p, ['prepare'], /host .*runs/, { hosts: () => ['1@x'] });
  await refused(p, ['prepare'], /busy: cl\.exe/, { busy: () => 'cl.exe' });
  const cache = path.join(p.repo, TREE, 'CMakeCache.txt');
  const text = fs.readFileSync(cache, 'utf8');
  fs.writeFileSync(cache, text.replace('PRESETS:BOOL=OFF', 'PRESETS:BOOL=ON'));
  await refused(p, ['prepare'], /VSTWORK_INSTALL_PRESETS/);
  fs.writeFileSync(cache, text);
  fs.rmSync(path.join(p.repo, HOST));
  await refused(p, ['prepare'], /krate_demo_host\.exe is missing.*B22/);
});

test('prepare: never over an existing project, and a failed one leaves none', async (t) => {
  const p = plant(t);
  p.fail = 'metadata';
  await failed(p, ['prepare'], ['project', 'demo', 'script', 'waits']);
  assert.ok(!fs.existsSync(p.project));
  p.fail = undefined;
  assert.equal(await p.main(['prepare']), 0, p.lines.join('\n'));
  await refused(p, ['prepare'], /exists/);
});

test('prepare: an example with a narration wait without a note, or with two waits, is found before the recording', async (t) => {
  await failed(plant(t, [...SEGMENTS, talk('silent', { actions: WITHOUT_NOTE })]), ['prepare'], ['waits']);
  await failed(plant(t, SEGMENTS.slice(1)), ['prepare'], ['waits']);
});

test('run: import, run, export, then the times; the judgement stays open', async (t) => {
  const p = await recorded(t);
  assert.deepEqual(p.commands(), ['import-voice', 'run', 'export']);
  const [voice, run] = p.calls;
  assert.deepEqual([voice.args.slice(1), voice.cwd], [[p.project, '--from', '.'], p.voices]);
  assert.deepEqual(run.args.slice(1), [p.project, '--host', abs(`${p.repo}/${HOST}`)]);

  const result = p.result();
  assert.deepEqual([result.schemaVersion, result.lane, result.pass, result.checks.every((c) => c.pass)], [1, 'l22', false, true]);
  assert.deepEqual(result.segments.map(({ segmentId, gapMs }) => [segmentId, gapMs]), [['one', 300], ['two', 500], ['three', 300]]);
  assert.equal(result.video.sha256, sha256(VIDEO));
  const answers = readJson(path.join(p.records, 'answers.json'));
  assert.deepEqual([answers.videoSha256, answers.pace], [sha256(VIDEO), null]);
  for (const name of ['one.execution-log.json', 'last.execution-log.json', 'assembly.json']) {
    assert.ok(fs.existsSync(path.join(p.records, 'measured', name)), name);
  }
});

test('the voice folder is in no line and in no file', async (t) => {
  const p = await prepared(t);
  p.fail = 'import-voice'; // its error names the folder with other slashes and letters
  await failed(p, ['run', '--voices', p.voices], ['import-voice', 'run', 'timing', 'export', 'note', 'gap']);
  assert.deepEqual(p.commands(), ['import-voice']);
  assert.match(p.lines.join('\n'), /<voices>/);
  assert.doesNotMatch(p.lines.join('\n'), /My Voices/i);
  for (const [name, text] of Object.entries(tree(p.dir))) assert.doesNotMatch(text, /My Voices/i, name);
});

test('run: each planted fault fails its own check', async (t) => {
  const p = await prepared(t);
  const args = ['run', '--voices', p.voices];
  const change = (more) => SEGMENTS.map((s) => (s.id === 'one' ? { ...s, ...more } : s));
  p.segments = change({ liveMs: 1999 });
  await failed(p, args, ['gap']);
  assert.equal(p.result().segments[0].gapMs, 299);
  assert.ok(!fs.existsSync(path.join(p.records, 'answers.json')));

  const timing = { narrationSegmentId: 'one_voice', voiceState: 'current', voiceSha256: SHA, voiceDurationMs: 3700, source: 'file',
    reason: 'live_bound', holdPoints: [{ actionIndex: null, marker: null }], holds: [] };
  p.segments = change({ timing });
  await failed(p, args, ['timing']);

  p.segments = SEGMENTS;
  p.fail = 'export';
  await failed(p, args, ['export', 'note', 'gap']);
  p.fail = undefined;

  let asked = 0; // a host is there only after the run
  assert.equal(await p.run({ hosts: () => (asked++ === 0 ? [] : ['7@x']) }), 1);
  assert.match(p.lines.at(-1), /^lane-l22: FAIL cleanup \(/);
});

test('run: a wait without a note fails the check of the notes', async (t) => {
  const p = await prepared(t);
  // The file has the note, and the log of the recording has none.
  const strip = () => {
    const file = path.join(p.project, app.expectedPath('execution-log', 'two'));
    const log = readJson(file);
    write(file, { ...log, actions: log.actions.map(({ midi: _, ...a }) => a) });
  };
  let asked = 0;
  const run = p.run({ app: async (label, args, options) => {
    asked++;
    for (const [id, log] of logsOf(p.segments)) write(path.join(p.project, app.expectedPath('execution-log', id)), log);
    strip();
    write(path.join(p.project, app.expectedPath('assembly-config', undefined)), app.assemblyText(assemblyOf(p.segments)));
    write(path.join(p.project, app.expectedPath('final-video', undefined)), VIDEO);
    write(options.log, '');
    return { label, exitCode: 0, timedOut: false, wallMs: 1, stdout: '', stderr: '' };
  } });
  assert.equal(await run, 1);
  assert.equal(asked, 2);
  assert.match(p.lines.at(-1), /^lane-l22: FAIL note \(/);
});

test('run: refused without its preconditions, and nothing starts', async (t) => {
  const p = plant(t);
  await runRefused(p, /prepare/);
  await p.main(['prepare']);

  await refused(p, ['run', '--voices', path.join(p.dir, 'My Voices', 'none')], /no such folder/);
  const inside = path.join(p.repo, 'My Voices');
  fs.mkdirSync(inside);
  await refused(p, ['run', '--voices', inside], /inside the repository/);
  fs.rmdirSync(inside);

  const voice = path.join(p.voices, 'two_voice.wav');
  fs.renameSync(voice, path.join(p.voices, 'other.wav'));
  await runRefused(p, /no voice file for two_voice/);
  fs.renameSync(path.join(p.voices, 'other.wav'), voice);
  fs.copyFileSync(voice, path.join(p.voices, 'two_voice.MP3'));
  await runRefused(p, /more than one voice file for two_voice/);
  fs.rmSync(path.join(p.voices, 'two_voice.MP3'));

  await runRefused(p, /host .*runs/, { hosts: () => ['1@x'] });
  await runRefused(p, /busy/, { busy: () => 'cl.exe' });
  for (const state of ['QUNS_NOT_PRESENT', 'unknown']) await runRefused(p, /desktop/, { desktop: () => Promise.resolve(state) });
  await runRefused(p, /no ffmpeg/, { tools: () => ({ missing: 'no ffmpeg' }) });

  const demo = path.join(p.project, 'demo.json');
  const bytes = fs.readFileSync(demo);
  write(demo, demoOf([talk('one')]));
  await runRefused(p, /demo\.json is not/);
  fs.writeFileSync(demo, bytes);

  assert.equal(await p.run(), 1);
  assert.match(p.lines.at(-1), /pending-judgement/); // the same project without a fault
});

test('run: refused without the seed in the project\'s own run configuration', async (t) => {
  const p = await prepared(t);
  const file = path.join(p.project, 'run-configuration.json');
  const { seeds, ...rest } = JSON.parse(CONFIGURATION);
  write(file, rest);
  await runRefused(p, /no seeds.*network/);
  write(file, { ...rest, seeds: seeds.map(({ sessionStartKeys: _, ...seed }) => seed) });
  await runRefused(p, /sessionStartKeys.*network/);
  fs.rmSync(file);
  await runRefused(p, /run-configuration\.json/);
});

test('judge: yes passes; a missing file, an open answer, a no and an answer about another video fail', async (t) => {
  const p = await recorded(t);
  const file = path.join(p.records, 'answers.json');
  const open = fs.readFileSync(file);
  await failed(p, ['judge'], ['pace']);
  p.answer({ pace: 'no', reason: 'too slow' });
  await failed(p, ['judge'], ['pace']);
  assert.match(p.lines.join('\n'), /too slow/);
  p.answer({ pace: 'maybe' });
  await failed(p, ['judge'], ['pace']);
  p.answer({ pace: 'yes', videoSha256: SHA });
  await failed(p, ['judge'], ['pace']);
  fs.rmSync(file);
  await failed(p, ['judge'], ['pace']);
  assert.equal(p.result().pass, false);

  fs.writeFileSync(file, open);
  p.answer({ pace: 'yes' });
  assert.equal(await p.main(['judge']), 0, p.lines.join('\n'));
  assert.equal(p.lines.at(-1), 'lane-l22: PASS 8/8 checks');
  assert.equal(p.result().pass, true);
  assert.equal(await p.main(['judge']), 0); // again, from its own record
  assert.deepEqual(p.calls, []);
});

test('judge: a yes does not make up for a failed check, and a run takes back an old answer', async (t) => {
  const p = await recorded(t);
  p.answer({ pace: 'yes' });
  const result = p.result();
  write(path.join(p.records, 'result.json'), { ...result, checks: result.checks.map((c) => (c.id === 'gap' ? { ...c, pass: false } : c)) });
  await failed(p, ['judge'], ['gap']);
  write(path.join(p.records, 'result.json'), { ...result, checks: result.checks.filter((c) => c.id !== 'note') });
  await failed(p, ['judge'], ['note']);

  assert.equal(await p.run(), 1);
  await failed(p, ['judge'], ['pace']);
  p.fail = 'run';
  await failed(p, ['run', '--voices', p.voices], ['run', 'timing', 'export', 'note', 'gap']);
  assert.ok(!fs.existsSync(path.join(p.records, 'answers.json')));
});

test('usage: exit 2, and the line repeats no argument', async (t) => {
  const p = plant(t);
  for (const argv of [[], ['prepare', p.voices], ['run'], ['run', p.voices], ['run', '--voices'], ['run', '--voices', p.voices, 'x'],
    ['judge', p.voices], [p.voices]]) {
    await refused(p, argv, /usage: node .*lane-l22\.mjs/);
  }
  await refused(p, ['judge'], /run/); // no record yet
});
