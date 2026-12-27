// Tests for lane-e22.mjs (specs/krate-demo-phase22 tasks.md T059; plan 10, E22; spec SC-028, SC-031).
// Run: node --test specs/krate-demo-phase22/evidence/lane-e22.test.mjs
// No plugin, host or FFmpeg is started: the project is Phase 16's planted one, and the export command, ffprobe and
// FFmpeg are functions of this file that write and answer planted facts.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test, { after, before } from 'node:test';

import { requireAssembly } from '../../../apps/krate-demo/src/assembly/schemas.ts';
import { listTree } from '../../../apps/krate-demo/tests/helpers/listing.ts';
import { copyProject, plantProject } from '../../krate-demo-phase16/evidence/planted-project.mjs';
import { abs } from './lane-common.mjs';
import { evaluate, main, MEASURE_CHECKS, PRESETS, USER_CHECKS } from './lane-e22.mjs';

const PUBLISHING = abs('apps/krate-demo/publishing');
const presetOf = (id) => JSON.parse(fs.readFileSync(path.join(PUBLISHING, `${id}.json`), 'utf8'));
const SHA = 'a'.repeat(64);

let temp;
let planted;
let folders = 0;
before(async () => {
  temp = fs.mkdtempSync(path.join(os.tmpdir(), 'krate-demo-lane-e22-'));
  planted = await plantProject(path.join(temp, 'planted'));
});
after(() => fs.rmSync(temp, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }));

const newFolder = (name) => {
  folders += 1;
  return path.join(temp, `${name}-${folders}`);
};
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
const hashesOf = (dir) => listTree(dir).map((e) => [e.path, e.kind, e.sha256]);
const slashes = (text) => text.replaceAll(/\\+/g, '/');
const assertHides = (text, folder) => assert.ok(!slashes(text).includes(slashes(folder)), text);

// ---- the rules, on a planted record -----------------------------------------------------------------------------------

const LENGTH_MS = 100_000;

/** What the lane measures of a file that is exactly what `preset` asks for. */
const goodMeasure = ({ output: { size, frameRate, codec }, audioBitRate, targetLufs, truePeakDbtp }) => ({
  video: { bytes: 50_000_000, sha256: SHA }, thumbnail: { bytes: 90_000, sha256: SHA },
  width: size.width, height: size.height, sampleAspectRatio: '1:1', frameRate: `${frameRate}/1`, averageFrameRate: `${frameRate}/1`, codec,
  audioBitRate, videoMs: LENGTH_MS, audioMs: LENGTH_MS, plannedMs: LENGTH_MS, fileBitRate: 4_000_000,
  loudnessLufs: targetLufs, truePeakDbtp, editLists: 0, indexBeforeMedia: true,
});

function goodRecord() {
  const presets = Object.fromEntries(PRESETS.map((id) => [id, presetOf(id)]));
  const files = { 'media/segments/a/screen-recording.mkv': SHA, 'media/segments/a/plugin-audio.wav': 'b'.repeat(64) };
  return {
    presets,
    exports: Object.fromEntries(PRESETS.map((id) => [id, { exitCode: 0, timedOut: false }])),
    measures: Object.fromEntries(PRESETS.map((id) => [id, goodMeasure(presets[id])])),
    recordings: { before: { ...files }, copy: { ...files }, kept: { ...files } },
  };
}

const YES = { video: { answer: 'yes' }, thumbnails: { answer: 'yes' } };
const failed = (record, answers = YES) => evaluate(record, answers).filter((c) => !c.pass).map((c) => c.id);
const broken = (change) => {
  const record = goodRecord();
  change(record);
  return failed(record);
};
const measured = (id, facts) => broken(({ measures }) => Object.assign(measures[id], facts));

test('a good record passes every planned check, once each', () => {
  const checks = evaluate(goodRecord(), YES);
  assert.deepEqual(checks.map((c) => c.id), [...Object.keys(MEASURE_CHECKS), ...Object.keys(USER_CHECKS)]);
  assert.deepEqual(failed(goodRecord()), []);
  assert.deepEqual(PRESETS, ['youtube', 'instagram-reels', 'web']);
});

test('each wrong fact of a video fails its own check', () => {
  const cases = [
    ['youtube', { width: 1280, height: 720 }, 'size'],
    ['youtube', { sampleAspectRatio: '4:3' }, 'shape'],
    ['youtube', { sampleAspectRatio: 'N/A' }, 'shape'],
    ['web', { frameRate: '60/1' }, 'frameRate'],
    ['web', { averageFrameRate: '2997/100' }, 'frameRate'],
    ['web', { codec: 'hevc' }, 'codec'],
    ['youtube', { audioBitRate: 403_201 }, 'audioBitRate'],
    ['youtube', { audioBitRate: 364_799 }, 'audioBitRate'],
    ['web', { loudnessLufs: -14.9 }, 'loudness'],
    ['web', { loudnessLufs: -17.1 }, 'loudness'],
    ['web', { truePeakDbtp: -0.99 }, 'truePeak'],
    ['youtube', { videoMs: LENGTH_MS + 16.8 }, 'length'],
    ['youtube', { audioMs: LENGTH_MS - 16.8 }, 'length'],
    ['instagram-reels', { audioMs: LENGTH_MS + 33.5 }, 'length'],
    ['web', { editLists: 1 }, 'editLists'],
    ['web', { indexBeforeMedia: false }, 'index'],
    ['instagram-reels', { video: { bytes: 300_000_001, sha256: SHA } }, 'limits'],
    ['instagram-reels', { fileBitRate: 25_000_001 }, 'limits'],
  ];
  for (const [id, facts, check] of cases) assert.deepEqual(measured(id, facts), [`${id}.${check}`], JSON.stringify(facts));
});

test('the same facts at their bar pass', () => {
  const cases = [
    ['youtube', { audioBitRate: 403_200 }], ['youtube', { audioBitRate: 364_800 }],
    ['web', { loudnessLufs: -15 }], ['web', { loudnessLufs: -17 }], ['web', { truePeakDbtp: -1 }],
    ['youtube', { videoMs: LENGTH_MS + 16.667 }], ['instagram-reels', { audioMs: LENGTH_MS - 33.333 }],
    ['instagram-reels', { video: { bytes: 300_000_000, sha256: SHA }, fileBitRate: 25_000_000 }],
    ['web', { sampleAspectRatio: undefined }], // ffprobe leaves out what the file does not say
    ['youtube', { video: { bytes: 900_000_000, sha256: SHA }, fileBitRate: 60_000_000 }], // the limits are those of Reels
  ];
  for (const [id, facts] of cases) assert.deepEqual(measured(id, facts), [], JSON.stringify(facts));
});

test('a fact that could not be measured fails its check, also when JSON has made it null', () => {
  const checks = { loudnessLufs: 'loudness', truePeakDbtp: 'truePeak', audioBitRate: 'audioBitRate', videoMs: 'length', audioMs: 'length',
    plannedMs: 'length', fileBitRate: 'limits', editLists: 'editLists', indexBeforeMedia: 'index' };
  for (const [name, check] of Object.entries(checks)) {
    for (const value of [NaN, null, undefined]) {
      assert.deepEqual(measured('instagram-reels', { [name]: value }), [`instagram-reels.${check}`], `${name} ${value}`);
    }
  }
});

test('a failed export, or one without measures, fails the checks of its preset and of no other', () => {
  const ofWeb = Object.keys(MEASURE_CHECKS).filter((id) => id.startsWith('web.'));
  assert.deepEqual(broken((r) => {
    r.exports.web = { exitCode: 4, timedOut: false };
    r.measures.web = null;
  }), ofWeb);
  assert.deepEqual(broken((r) => { r.measures.web = null; }), ofWeb.filter((id) => id !== 'web.export'));
  assert.deepEqual(broken((r) => { r.exports.web = { exitCode: 0, timedOut: true }; }), ['web.export']);
});

test('a recording whose hash changed, is gone or is new fails, in the copy and in the kept project', () => {
  const file = 'media/segments/a/plugin-audio.wav';
  for (const where of ['copy', 'kept']) {
    assert.deepEqual(broken((r) => { r.recordings[where][file] = 'c'.repeat(64); }), [`recordings.${where}`]);
    assert.deepEqual(broken((r) => { delete r.recordings[where][file]; }), [`recordings.${where}`]);
    assert.deepEqual(broken((r) => { r.recordings[where].other = SHA; }), [`recordings.${where}`]);
    assert.deepEqual(broken((r) => { r.recordings[where] = null; }), [`recordings.${where}`]);
  }
  assert.deepEqual(broken((r) => { r.recordings = { before: {}, copy: {}, kept: {} }; }), ['recordings.copy', 'recordings.kept']);
});

test('three presets that agree in one of the five values do not prove it', () => {
  assert.deepEqual(broken(({ presets, measures }) => {
    presets.web.targetLufs = -14;
    measures.web.loudnessLufs = -14;
  }), ['values']);
});

test('a missing answer and a "no" each fail their check', () => {
  const answered = (answers) => failed(goodRecord(), answers);
  assert.deepEqual(answered(null), ['user.video', 'user.thumbnails']);
  assert.deepEqual(answered({ video: YES.video }), ['user.thumbnails']);
  assert.deepEqual(answered({ ...YES, video: { answer: 'no', reason: 'the picture is too small' } }), ['user.video']);
  assert.deepEqual(answered({ ...YES, thumbnails: { answer: 'maybe' } }), ['user.thumbnails']);

  const detail = (answers) => JSON.stringify(evaluate(goodRecord(), answers).find((c) => c.id === 'user.video').detail);
  assert.match(detail(null), /no answer yet/);
  assert.match(detail({ video: { answer: 'no', reason: 'the picture is too small' } }), /the picture is too small/);
  assert.match(detail({ video: { answer: 'no' } }), /without a reason/);
});

// ---- the run ----------------------------------------------------------------------------------------------------------

function box(name, ...parts) {
  const content = Buffer.concat(parts);
  const header = Buffer.alloc(8);
  header.writeUInt32BE(8 + content.length);
  header.write(name, 4, 'latin1');
  return Buffer.concat([header, content]);
}

function mp4({ editList = false, indexFirst = true } = {}) {
  const moov = box('moov', box('trak', ...(editList ? [box('edts', box('elst', Buffer.alloc(8)))] : [])));
  const mdat = box('mdat', Buffer.alloc(16));
  return Buffer.concat([box('ftyp', Buffer.alloc(8)), ...(indexFirst ? [moov, mdat] : [mdat, moov])]);
}

const end = (label, exitCode, stdout = '', stderr = '') => ({ label, exitCode, timedOut: false, wallMs: 5, stdout, stderr });

/** The lane's seams, with the export, ffprobe and FFmpeg played by this file. `calls` lists what was started. */
function seamsFor({ publishingDir = PUBLISHING, video = {}, exportFails, onExport = () => {} } = {}) {
  const calls = [];
  const said = [];
  const root = newFolder('lane');

  const runApp = async (label, args) => {
    const [command, project, option, id] = args;
    calls.push([command, option, id]);
    assert.notEqual(path.resolve(project), path.resolve(planted.dir));
    onExport(project, id);
    if (id === exportFails) return end(label, 4, '', 'krate-demo export: tool_failed: planted\n');
    const { output: { size, frameRate }, audioBitRate } = presetOf(id);
    const dir = path.join(project, 'publish', id);
    fs.mkdirSync(dir, { recursive: true });
    const assembly = readJson(path.join(project, 'render', 'assembly.json'));
    Object.assign(assembly.format, size, { frameRate, audioBitRate, editList: false });
    assembly.totalFrames = 10 * frameRate;
    const text = JSON.stringify(assembly);
    requireAssembly(text); // the planted file is one the application accepts
    fs.writeFileSync(path.join(dir, 'assembly.json'), text);
    fs.writeFileSync(path.join(dir, 'video.mp4'), mp4(video[id]));
    fs.writeFileSync(path.join(dir, 'thumbnail.jpg'), `thumbnail of ${id}`);
    return end(label, 0);
  };

  const runChild = async (label, exe, args) => {
    calls.push([exe]);
    const file = args.find((a) => a.endsWith('video.mp4'));
    const { output: { size, frameRate, codec }, audioBitRate, targetLufs } = presetOf(path.basename(path.dirname(file)));
    if (exe === 'FFPROBE') {
      const rate = `${frameRate}/1`;
      return end(label, 0, JSON.stringify({ format: { bit_rate: '4000000' }, streams: [
        { codec_type: 'video', codec_name: codec, ...size, sample_aspect_ratio: '1:1', r_frame_rate: rate, avg_frame_rate: rate,
          duration: '10.000000' },
        { codec_type: 'audio', codec_name: 'aac', bit_rate: String(audioBitRate), duration: '10.000000' },
        { codec_type: 'data', duration: '10.000000' }] }));
    }
    assert.equal(exe, 'FFMPEG');
    return end(label, 0, '', `[Parsed_loudnorm_0 @ 0]\n{\n\t"input_i" : "${targetLufs.toFixed(2)}",\n\t"input_tp" : "-1.45",\n`
      + '\t"normalization_type" : "dynamic"\n}\nsize=N/A\n');
  };

  const seams = { say: (line) => said.push(line), recordsDir: path.join(root, 'records'), scratch: path.join(root, 'scratch'),
    publishingDir, runApp, runChild, tools: () => ({ ffmpeg: 'FFMPEG', ffprobe: 'FFPROBE' }) };
  const records = path.join(seams.recordsDir, 'lane-e22');
  return { seams, calls, said, records, result: () => readJson(path.join(records, 'result.json')) };
}

/** A publishing folder with `change` applied to one preset. */
function publishingWith(id, change) {
  const dir = newFolder('publishing');
  fs.cpSync(PUBLISHING, dir, { recursive: true });
  fs.writeFileSync(path.join(dir, `${id}.json`), JSON.stringify({ ...presetOf(id), ...change }));
  return dir;
}

async function assertRefused(argv, pattern, { lane = seamsFor(), ...seams } = {}) {
  assert.equal(await main(argv, { ...lane.seams, ...seams }), 2);
  assert.match(lane.said.at(-1), /^lane-e22: refused: /);
  assert.match(lane.said.at(-1), pattern);
  assert.deepEqual(lane.calls, []);
  assert.equal(fs.existsSync(lane.seams.recordsDir), false);
  assert.equal(fs.existsSync(lane.seams.scratch), false);
  return lane.said.join('\n');
}

test('exit 2 before any export: usage, no project, FFmpeg missing', async () => {
  for (const argv of [[], ['run'], ['judge', 'x'], ['go', planted.dir], ['run', planted.dir, 'x']]) await assertRefused(argv, /usage: node /);
  const nothing = path.join(temp, 'nothing');
  assertHides(await assertRefused(['run', nothing], /<kept project>/), nothing);
  await assertRefused(['run', planted.dir], /ffmpeg not found/, { tools: () => ({ missing: 'ffmpeg not found' }) });
});

test('exit 2 before any export: the video is longer than the shortest maxDurationMs of the three presets', async () => {
  for (const id of PRESETS) {
    const said = await assertRefused(['run', planted.dir], /is [\d.]+ s long, .* takes at most 1\.0 s/,
      { publishingDir: publishingWith(id, { maxDurationMs: 1000 }) });
    assert.ok(said.includes(presetOf(id).destination), said);
  }
  // A preset the lane does not export has no say.
  const lane = seamsFor({ publishingDir: publishingWith('square-post', { maxDurationMs: 1000 }) });
  assert.equal(await main(['run', planted.dir], lane.seams), 1);
  assert.match(lane.said.at(-1), /pending-judgement/);
});

test('exit 2 before any export: a preset that readPreset refuses', async () => {
  for (const change of [{ schemaVersion: 2 }, { id: 'other' }, { audioBitRate: 192_000 }]) {
    await assertRefused(['run', planted.dir], /publishing\/web\.json/, { publishingDir: publishingWith('web', change) });
  }
});

test('exit 2 before any export: a recording that is not current', async () => {
  for (const name of ['screen-recording.mkv', 'plugin-audio.wav']) {
    const copy = await copyProject(planted, newFolder('stale'));
    fs.appendFileSync(path.join(copy.dir, 'media', 'segments', 'gain', name), 'x');
    assertHides(await assertRefused(['run', copy.dir], /segment gain: .* is modified/), copy.dir);
  }
});

test('exit 2: a kept project in the lane\'s own folder, which a run clears, stays as it is', async () => {
  const lane = seamsFor();
  const { dir } = await copyProject(planted, path.join(lane.seams.scratch, 'x'));
  const files = hashesOf(dir);
  assert.equal(await main(['run', dir], lane.seams), 2);
  assert.match(lane.said.at(-1), /^lane-e22: refused: .*scratch folder/);
  assert.deepEqual(hashesOf(dir), files);
  assert.deepEqual(lane.calls, []);
});

test('a good run: the three exports in order in a copy, the measures, and the judgement still open', async () => {
  const files = hashesOf(planted.dir);
  const lane = seamsFor();
  assert.equal(await main(['run', planted.dir], lane.seams), 1);

  const count = Object.keys(MEASURE_CHECKS).length;
  assert.equal(lane.said.at(-1), `lane-e22: pending-judgement: ${count}/${count} checks passed; open: user.video, user.thumbnails`);
  assert.deepEqual(lane.calls, PRESETS.flatMap((id) => [['export', '--preset', id], ['FFPROBE'], ['FFMPEG']]));
  assert.deepEqual(hashesOf(planted.dir), files); // the kept project is only read

  const record = lane.result();
  assert.equal(record.schemaVersion, 1);
  assert.equal(record.pass, false);
  assert.equal(record.checks.length, count);
  assert.ok(record.lengthMs > 0);
  assert.equal(record.measures.web.plannedMs, 10_000);
  assert.deepEqual(Object.keys(record.recordings.before).sort(), ['bypass', 'gain'].flatMap((id) => [
    `execution/segments/${id}/execution-log.json`, `media/segments/${id}/plugin-audio.wav`,
    `media/segments/${id}/screen-recording.mkv`]).sort());

  // Measures and hashes, no video, and never where the kept project is: it can be a folder of the user's.
  assert.deepEqual(listTree(lane.records).filter((e) => e.kind === 'file').map((e) => e.path), ['result.json']);
  assertHides(JSON.stringify(record) + lane.said.join('\n'), planted.dir);
  for (const file of ['instagram-reels/video.mp4', 'youtube/thumbnail.jpg', 'instagram-reels/thumbnail.jpg']) {
    assert.ok(lane.said.some((line) => slashes(line).includes(`publish/${file}`)), file);
  }
});

test('a run reads the boxes of the files, and finds a recording that an export changed', async () => {
  const lane = seamsFor({ video: { web: { editList: true }, youtube: { indexFirst: false } },
    onExport: (project, id) => {
      if (id === 'web') fs.appendFileSync(path.join(project, 'media', 'segments', 'gain', 'plugin-audio.wav'), 'x');
    } });
  assert.equal(await main(['run', planted.dir], lane.seams), 1);
  assert.match(lane.said.at(-1), /^lane-e22: FAIL youtube\.index, web\.editLists, recordings\.copy \(/);
});

test('a failed export does not end the run', async () => {
  const lane = seamsFor({ exportFails: 'youtube' });
  assert.equal(await main(['run', planted.dir], lane.seams), 1);
  assert.deepEqual(lane.calls.filter(([command]) => command === 'export').map(([, , id]) => id), PRESETS);
  assert.match(lane.said.at(-1), /^lane-e22: FAIL youtube\.export, /);
  assert.doesNotMatch(lane.said.at(-1), /web|instagram/);
  assert.ok(lane.said.some((line) => line.includes('tool_failed')));
});

// ---- the judgement ----------------------------------------------------------------------------------------------------

test('judge: exit 2 without a run; then no answers, a missing one, a "no" and twice "yes"; a new run asks again', async () => {
  const lane = seamsFor();
  await assertRefused(['judge'], /run lane-e22\.mjs run first/, { lane });

  await main(['run', planted.dir], lane.seams);
  const file = path.join(lane.records, 'answers.json');
  const judged = async (answers) => {
    if (answers !== undefined) fs.writeFileSync(file, JSON.stringify({ schemaVersion: 1, answers }));
    const code = await main(['judge'], lane.seams);
    return [code, lane.said.at(-1), lane.result().pass];
  };
  const total = Object.keys(MEASURE_CHECKS).length + 2;
  const fail = (ids, n) => [1, `lane-e22: FAIL ${ids} (${total - n}/${total} checks passed)`, false];
  assert.deepEqual(await judged(undefined), fail('user.video, user.thumbnails', 2));
  assert.deepEqual(await judged({ video: YES.video }), fail('user.thumbnails', 1));
  assert.deepEqual(await judged({ ...YES, video: { answer: 'no', reason: 'too small' } }), fail('user.video', 1));
  assert.deepEqual(await judged(YES), [0, `lane-e22: PASS ${total}/${total} checks`, true]);
  assert.deepEqual(lane.result().answers, YES);

  // Another version is refused, and the record stays as it was.
  fs.writeFileSync(file, JSON.stringify({ schemaVersion: 2, answers: YES }));
  assert.deepEqual([await main(['judge'], lane.seams), lane.result().pass], [2, true]);

  // The verdict comes from the measures, not from an earlier verdict.
  const record = lane.result();
  record.measures.web.loudnessLufs = -10;
  fs.writeFileSync(path.join(lane.records, 'result.json'), JSON.stringify(record));
  assert.deepEqual(await judged(YES), fail('web.loudness', 1));

  // The answers were about the files of the run before.
  await main(['run', planted.dir], lane.seams);
  assert.equal(fs.existsSync(file), false);
});
