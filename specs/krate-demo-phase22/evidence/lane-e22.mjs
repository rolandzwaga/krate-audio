// lane-e22.mjs -- lane E22 of Krate Demo Phase 22: the recordings of one real project under three publishing presets
// (specs/krate-demo-phase22 tasks.md T059; plan 10, E22; spec SC-028, and the measures of SC-023 that need no generated
// click). Run by the main loop, then judged by the user; never by an agent, never in a gate. Loads no plugin, installs
// nothing, reads no stdin, opens no socket.
//
// CLI: node specs/krate-demo-phase22/evidence/lane-e22.mjs run <kept project>
//      node specs/krate-demo-phase22/evidence/lane-e22.mjs judge
//
// run: the preconditions first, from the kept project: its status, the three presets as the application's readPreset
// gives them, FFmpeg, and the length of the finished video, computed as the export command does. Then a copy of the
// project in F:/tmp/krate-demo-phase22/lane-e22/ (cleared first), one export for each preset there, the measures of each
// file (ffprobe, readMp4Facts, FFmpeg's loudnorm in its default mode) and the hashes of the recordings before and after.
// The kept project is only read. Its path can be a folder of the user's: `<kept project>` stands for it everywhere.
//
// judge: starts nothing. It reads answers.json, which the main loop writes from the user's words, and judges the measures
// of result.json again:
//   { "schemaVersion": 1, "answers": { "video": { "answer": "yes" },
//                                      "thumbnails": { "answer": "no", "reason": "<the user's words>" } } }
//
// Record: records/lane-e22/ (replaced by each run that is not refused, the answers with it, because they are about the
// files of that run): result.json, logs/, answers.json. Measures and hashes, no video. The videos stay in the copy until
// the user has looked at them.
//
// Exit codes: 0 passed, only with judge; 1 a check failed or the judgement is open; 2 usage or a missing precondition,
// nothing started or written. The last line is `lane-e22: PASS <n>/<n> checks` or names the checks.
import fs from 'node:fs';
import path from 'node:path';

import {
  abs, checkList, errText, headCommit, laneRecords, laneScratch, loadApp, readVersioned, RECORDS_DIR, redactor, runApp, runChild,
  writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase22/evidence/lane-e22.mjs';
const LANE = 'lane-e22';
const USAGE = `usage: node ${SCRIPT} run <kept project> | judge`;

const REELS = 'instagram-reels';
/** In the order of the exports. */
export const PRESETS = Object.freeze(['youtube', REELS, 'web']);

const AUDIO_RATE_BAR = 0.05;
const LOUDNESS_BAR_LU = 1;
// SC-028: a destination's own limits, which no member of a preset holds.
const REELS_MAX_BYTES = 300_000_000;
const REELS_MAX_BIT_RATE = 25_000_000;

const PRESET_CHECKS = {
  export: 'krate-demo export --preset exits 0',
  size: 'the picture has the preset\'s size',
  shape: 'the picture has the preset\'s shape',
  frameRate: 'the frame rate is the preset\'s',
  codec: 'the video codec is the preset\'s',
  audioBitRate: `the bit rate of the sound is within ${AUDIO_RATE_BAR * 100} % of the preset's`,
  loudness: `the loudness is within ${LOUDNESS_BAR_LU} LU of the preset's`,
  truePeak: 'the true peak is at or under the preset\'s limit',
  length: 'picture and sound are within one frame of the assembly\'s length',
  editLists: 'the file has no edit list',
  index: 'the index comes before the media data',
};
/** What `run` measures, by check. */
export const MEASURE_CHECKS = Object.freeze({
  ...Object.fromEntries(PRESETS.flatMap((id) => Object.entries(PRESET_CHECKS).map(([check, title]) => [`${id}.${check}`, title]))),
  [`${REELS}.limits`]: `the file is at most ${REELS_MAX_BYTES / 1e6} MB and ${REELS_MAX_BIT_RATE / 1e6} Mbit/s`,
  values: 'size, shape, frame rate, loudness and audio bit rate each take at least two values',
  'recordings.copy': 'the exports changed no recording and no log',
  'recordings.kept': 'the kept project\'s recordings and logs are as before',
});
export const USER_CHECKS = Object.freeze({
  'user.video': 'the user accepts the upright video',
  'user.thumbnails': `the user accepts the thumbnails of youtube and ${REELS}`,
});

// ---- the rules --------------------------------------------------------------------------------------------------------

// A value that could not be measured is NaN or, after JSON, null: it passes no bar.
const near = (value, target, tolerance) => Number.isFinite(value) && Math.abs(value - target) <= tolerance;
const atMost = (value, limit) => Number.isFinite(value) && value <= limit;

/** `16:9` for the picture as a player shows it. ffprobe leaves out a sample aspect ratio that the file does not state. */
function shapeOf({ width, height, sampleAspectRatio }) {
  const [x, y] = (sampleAspectRatio ?? '1:1').split(':').map(Number);
  const gcd = (a, b) => (b > 0 ? gcd(b, a % b) : a); // ends for NaN too
  const [w, h] = [width * x, height * y];
  return `${w / gcd(w, h)}:${h / gcd(w, h)}`;
}

/** The checks of one preset without its prefix: id to [pass, detail]. */
function presetResults(id, preset, exported, m) {
  const results = { export: [exported?.exitCode === 0 && !exported.timedOut, exported ?? 'not run'] };
  const names = Object.keys(PRESET_CHECKS).slice(1).concat(id === REELS ? ['limits'] : []);
  if (!m) return { ...results, ...Object.fromEntries(names.map((name) => [name, [false, 'not measured']])) };

  const { output: { size, frameRate, codec }, audioBitRate, targetLufs, truePeakDbtp } = preset;
  const rate = `${frameRate}/1`;
  const frameMs = 1000 / frameRate + 0.001; // ffprobe gives whole microseconds
  return {
    ...results,
    size: [m.width === size.width && m.height === size.height, { width: m.width, height: m.height }],
    shape: [shapeOf(m) === preset.aspectRatio, { shape: shapeOf(m) }],
    frameRate: [m.frameRate === rate && m.averageFrameRate === rate, { frameRate: m.frameRate, average: m.averageFrameRate }],
    codec: [m.codec === codec, { codec: m.codec }],
    audioBitRate: [near(m.audioBitRate, audioBitRate, audioBitRate * AUDIO_RATE_BAR), { measured: m.audioBitRate, preset: audioBitRate }],
    loudness: [near(m.loudnessLufs, targetLufs, LOUDNESS_BAR_LU), { measured: m.loudnessLufs, preset: targetLufs }],
    truePeak: [atMost(m.truePeakDbtp, truePeakDbtp), { measured: m.truePeakDbtp, preset: truePeakDbtp }],
    length: [Number.isFinite(m.plannedMs) && near(m.videoMs, m.plannedMs, frameMs) && near(m.audioMs, m.plannedMs, frameMs),
      { videoMs: m.videoMs, audioMs: m.audioMs, plannedMs: m.plannedMs }],
    editLists: [m.editLists === 0, { editLists: m.editLists }],
    index: [m.indexBeforeMedia === true, { indexBeforeMedia: m.indexBeforeMedia }],
    ...(id === REELS ? { limits: [atMost(m.video.bytes, REELS_MAX_BYTES) && atMost(m.fileBitRate, REELS_MAX_BIT_RATE),
      { bytes: m.video.bytes, bitRate: m.fileBitRate }] } : {}),
  };
}

/** Which of the five values are the same in all presets. */
function sameValues(presets) {
  const values = {
    size: ({ output: { size } }) => `${size.width} x ${size.height}`, shape: (p) => p.aspectRatio,
    frameRate: (p) => p.output.frameRate, loudness: (p) => p.targetLufs, audioBitRate: (p) => p.audioBitRate,
  };
  return Object.keys(values).filter((name) => new Set(PRESETS.map((id) => values[name](presets[id]))).size < 2);
}

function hashResult(from, to) {
  if (!to) return [false, 'not read again'];
  const changed = [...new Set([...Object.keys(from), ...Object.keys(to)])].filter((file) => from[file] !== to[file]);
  const files = Object.keys(from).length;
  return [files > 0 && changed.length === 0, { files, changed }];
}

function answerResult(given) {
  if (given?.answer === undefined) return [false, 'no answer yet'];
  if (given.answer === 'yes') return [true, given];
  if (given.answer !== 'no') return [false, `the answer is ${JSON.stringify(given.answer)}, neither "yes" nor "no"`];
  return [false, given.reason ? given : 'no, without a reason: ask the user for it'];
}

/**
 * Judges the record of a run: `presets`, `exports` and `measures` by preset ID, and `recordings`, whose three members map
 * a file to its hash. Without `answers` only what was measured; null is "the user has not answered yet". Gives
 * [{ id, pass, detail }] in the order of MEASURE_CHECKS and USER_CHECKS.
 */
export function evaluate({ presets, exports: exported, measures, recordings }, answers) {
  const results = {
    values: [sameValues(presets).length === 0, { theSameInAll: sameValues(presets) }],
    'recordings.copy': hashResult(recordings.before, recordings.copy),
    'recordings.kept': hashResult(recordings.before, recordings.kept),
    'user.video': answerResult(answers?.video),
    'user.thumbnails': answerResult(answers?.thumbnails),
  };
  for (const id of PRESETS) {
    for (const [name, result] of Object.entries(presetResults(id, presets[id], exported[id], measures[id]))) results[`${id}.${name}`] = result;
  }
  const planned = { ...MEASURE_CHECKS, ...(answers === undefined ? {} : USER_CHECKS) };
  return Object.keys(planned).map((id) => ({ id, pass: results[id][0], detail: results[id][1] }));
}

// ---- preconditions ----------------------------------------------------------------------------------------------------

const APP_MODULES = {
  'src/assembly/configuration.ts': ['effectiveSettings', 'readRenderConfiguration'],
  'src/assembly/mp4-boxes.ts': ['readMp4Facts'],
  'src/assembly/publishing.ts': ['DEFAULT_PUBLISHING_DIR', 'readPreset'],
  'src/assembly/schemas.ts': ['requireAssembly'],
  'src/assembly/timeline.ts': ['frameAt'],
  'src/capture/ffmpeg-recorder.ts': ['locateTools'],
  'src/cli/assembly-inputs.ts': ['recordingProblems'],
  'src/cli/narration-inputs.ts': ['loadNarrationProject'],
  'src/metadata/snapshot.ts': ['readSnapshot'],
  'src/narration/importer.ts': ['createNarrationImporter'],
  'src/project/hash.ts': ['hashFile'],
  'src/project/kinds.ts': ['expectedPath'],
  'src/project/paths.ts': ['isInside'],
};
const RECORDED_KINDS = ['execution-log', 'screen-recording', 'plugin-audio'];

const inProject = (project, relative) => path.join(project, ...relative.split('/'));

/** Without links, so that no other spelling of a path hides it. */
function realPath(folder) {
  return fs.existsSync(folder) ? fs.realpathSync.native(folder) : path.resolve(folder);
}

function readPresets(app, publishingDir) {
  return Object.fromEntries(PRESETS.map((id) => {
    const read = app.readPreset(publishingDir ?? app.DEFAULT_PUBLISHING_DIR, id);
    if (!read.ok) throw new Error(`${read.file}${read.pointer === '' ? '' : ` at ${read.pointer}`}: ${read.message}`);
    return [id, read.preset];
  }));
}

/** The length of the finished video in ms, rounded as the export with the strictest preset does; throws when it takes less. */
async function requireLength(app, kept, inputs, presets) {
  const read = await app.readRenderConfiguration(kept);
  if (!read.ok) throw new Error(`render-configuration.json${read.pointer === '' ? '' : ` at ${read.pointer}`}: ${read.message}`);
  const { plugin } = app.readSnapshot(inProject(kept, app.expectedPath('plugin-metadata', undefined)));
  const { openingTitleMs, closingCardMs } = app.effectiveSettings(read.configuration, plugin);
  const { durationMs } = await app.createNarrationImporter().fit(inputs);

  const strictest = Object.values(presets).reduce((least, preset) => (preset.maxDurationMs < least.maxDurationMs ? preset : least));
  const { frameRate } = strictest.output;
  const lengthMs = (app.frameAt(openingTitleMs + durationMs + closingCardMs, frameRate) * 1000) / frameRate;
  if (lengthMs > strictest.maxDurationMs) {
    throw new Error(`the finished video is ${(lengthMs / 1000).toFixed(1)} s long, ${strictest.destination} takes at most `
      + `${(strictest.maxDurationMs / 1000).toFixed(1)} s; use a shorter project`);
  }
  return lengthMs;
}

/** All a run needs, from the kept project. Starts nothing, writes nothing, throws what does not hold. */
async function preconditions(kept, scratch, { publishingDir, tools: locate }) {
  const app = await loadApp(APP_MODULES);
  const presets = readPresets(app, publishingDir);
  const [from, to] = [realPath(kept), realPath(abs(scratch))];
  if (app.isInside(to, from) || app.isInside(from, to)) {
    throw new Error('the kept project and the lane\'s scratch folder, which a run clears, lie inside each other');
  }

  const inputs = await app.loadNarrationProject(kept, { ...process.env });
  const { lines } = app.recordingProblems(kept, inputs.demo, inputs.status);
  const refusals = [...lines, ...(await app.createNarrationImporter().readiness(inputs)).exportRefusals];
  if (refusals.length > 0) throw new Error(refusals.join('\n'));
  const lengthMs = await requireLength(app, kept, inputs, presets);

  const tools = locate === undefined ? app.locateTools({ ...process.env }, fs.existsSync) : locate();
  if ('missing' in tools) throw new Error(tools.missing);
  return { app, presets, inputs, lengthMs, tools, head: headCommit() };
}

// ---- the measures -----------------------------------------------------------------------------------------------------

/** The output of a tool that ended well. */
async function toolOutput(run, label, exe, args) {
  const end = await run(label, exe, args);
  if (end.exitCode === 0 && !end.timedOut) return end;
  throw new Error(`${label} ${end.timedOut ? 'ran into its time limit' : `ended with exit code ${end.exitCode}`}: ${end.stderr.slice(-500)}`);
}

/** FFmpeg's loudnorm in its default mode (https://ffmpeg.org/ffmpeg-filters.html#loudnorm), not the application's own number. */
async function loudnessOf(run, { ffmpeg }, video) {
  const { stderr } = await toolOutput(run, 'loudnorm', ffmpeg, ['-hide_banner', '-nostdin', '-nostats', '-i', video, '-map', '0:a:0',
    '-af', 'loudnorm=print_format=json', '-f', 'null', '-']);
  const json = /\{[^{}]*"input_i"[^{}]*\}/.exec(stderr)?.[0];
  if (json === undefined) throw new Error('loudnorm printed no measurement');
  const { input_i: lufs, input_tp: peak, normalization_type: mode } = JSON.parse(json);
  if (mode !== 'dynamic') throw new Error(`loudnorm measured in its ${mode} mode`);
  return { loudnessLufs: Number(lufs), truePeakDbtp: Number(peak) };
}

/** The facts `presetResults` judges, of the files in publish/<id>/ of `project`. */
async function measure({ app, tools }, run, project, id) {
  const file = (kind) => inProject(project, app.expectedPath(kind, id));
  const video = file('published-video');
  const { stdout } = await toolOutput(run, 'ffprobe', tools.ffprobe, ['-v', 'error', '-show_streams', '-show_format', '-of', 'json', video]);
  const { streams, format } = JSON.parse(stdout);
  const [picture, sound] = ['video', 'audio'].map((kind) => {
    const found = streams.filter((s) => s.codec_type === kind);
    if (found.length !== 1) throw new Error(`the file has ${found.length} ${kind} streams, not one`);
    return found[0];
  });
  const assembly = app.requireAssembly(fs.readFileSync(file('published-assembly'), 'utf8'));
  return {
    video: await app.hashFile(video), thumbnail: await app.hashFile(file('published-thumbnail')),
    width: picture.width, height: picture.height, sampleAspectRatio: picture.sample_aspect_ratio, codec: picture.codec_name,
    frameRate: picture.r_frame_rate, averageFrameRate: picture.avg_frame_rate,
    audioBitRate: Number(sound.bit_rate), fileBitRate: Number(format.bit_rate),
    videoMs: Number(picture.duration) * 1000, audioMs: Number(sound.duration) * 1000,
    plannedMs: (assembly.totalFrames * 1000) / assembly.format.frameRate,
    ...await loudnessOf(run, tools, video), ...await app.readMp4Facts(video),
  };
}

/** The recordings and logs of every segment, by path, each with its SHA-256; a file that is gone has none. */
async function recordingHashes({ app, inputs }, project) {
  const hashes = {};
  for (const { id } of inputs.demo.segments) {
    for (const relative of RECORDED_KINDS.map((kind) => app.expectedPath(kind, id))) {
      const file = inProject(project, relative);
      if (fs.existsSync(file)) hashes[relative] = (await app.hashFile(file)).sha256;
    }
  }
  return hashes;
}

// ---- run --------------------------------------------------------------------------------------------------------------

function report(checks, planned, say) {
  const { check, finish } = checkList(LANE, planned, say);
  for (const { id, pass, detail } of checks) check(id, pass, detail);
  return finish(null);
}

function askTheUser(project, records, say) {
  const published = (id, name) => path.join(project, 'publish', id, name);
  say('\nThe user looks at these files and answers yes or no, with a reason for a no:');
  say(`  video: is the upright video acceptable?\n    ${published(REELS, 'video.mp4')}`);
  say(`  thumbnails: are both thumbnails acceptable?\n    ${published('youtube', 'thumbnail.jpg')}\n    ${published(REELS, 'thumbnail.jpg')}`);
  say(`The main loop writes the answers to ${records}/answers.json (its form is at the top of ${SCRIPT}), then runs`);
  say(`  node ${SCRIPT} judge\n`);
}

async function run(folder, seams) {
  const kept = path.resolve(folder);
  const clean = redactor(kept, '<kept project>');
  const say = (line) => seams.say(clean(line));
  let ready;
  try {
    ready = await preconditions(kept, seams.scratch, seams);
  } catch (err) {
    say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  const records = laneRecords('e22', seams.recordsDir);
  const project = path.join(abs(seams.scratch), 'project');
  for (const dir of [records, seams.scratch]) {
    fs.rmSync(abs(dir), { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
    fs.mkdirSync(abs(dir), { recursive: true });
  }
  const { inputs, presets, lengthMs } = ready;
  say(`a project of ${inputs.demo.pluginId}, "${inputs.demo.title}"; the finished video is ${(lengthMs / 1000).toFixed(1)} s long`);

  const record = {
    schemaVersion: 1, lane: 'e22', script: SCRIPT, head: ready.head, startedAt: new Date().toISOString(),
    plugin: inputs.demo.pluginId, demoSha256: inputs.demoSha256, lengthMs, presets, exports: {}, measures: {},
    recordings: { before: await recordingHashes(ready, kept), copy: null, kept: null }, problems: [], answers: null,
  };
  const failure = (what, err) => {
    record.problems.push(`${what}: ${errText(err)}`);
    say(`  ${what}: ${errText(err)}`);
  };
  try {
    await fs.promises.cp(kept, project, { recursive: true });
    for (const id of PRESETS) {
      const end = await seams.runApp(`export ${id}`, ['export', project, '--preset', id], { clean, log: `${records}/logs/export-${id}.log` });
      const { exitCode, timedOut, wallMs } = end;
      record.exports[id] = { exitCode, timedOut, wallMs };
      say(`  export ${id}: exit code ${exitCode}${timedOut ? ' (time limit)' : ''}, ${(wallMs / 1000).toFixed(1)} s`);
      if (exitCode !== 0 || timedOut) {
        failure(`export ${id}`, end.stderr.trim());
        continue; // the other presets are measured all the same
      }
      try {
        record.measures[id] = await measure(ready, seams.runChild, project, id);
      } catch (err) {
        failure(`measuring ${id}`, err);
      }
    }
    record.recordings.copy = await recordingHashes(ready, project);
    record.recordings.kept = await recordingHashes(ready, kept);
  } catch (err) {
    failure('stopped', err);
  }

  const { checks, pass, lastLine } = report(evaluate(record), MEASURE_CHECKS, say);
  writeJson(`${records}/result.json`, clean({ ...record, finishedAt: new Date().toISOString(), checks,
    verdict: pass ? 'pending-judgement' : 'failed', pass: false }));
  if (pass) askTheUser(project, records, say);
  say(`record ${records}/result.json`);
  say(pass ? `${LANE}: pending-judgement: ${checks.length}/${checks.length} checks passed; open: ${Object.keys(USER_CHECKS).join(', ')}`
    : lastLine);
  return 1;
}

// ---- judge ------------------------------------------------------------------------------------------------------------

function judge({ say, recordsDir }) {
  const records = laneRecords('e22', recordsDir);
  const [resultFile, answersFile] = ['result.json', 'answers.json'].map((name) => `${records}/${name}`);
  let record;
  let answers = null;
  try {
    if (!fs.existsSync(abs(resultFile))) throw new Error(`run lane-e22.mjs run first (${resultFile} is missing)`);
    record = readVersioned(resultFile, { what: 'lane E22\'s record' });
    if (fs.existsSync(abs(answersFile))) ({ answers = null } = readVersioned(answersFile, { what: 'the user\'s answers' }));
  } catch (err) {
    say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  const { checks, pass, lastLine } = report(evaluate(record, answers), { ...MEASURE_CHECKS, ...USER_CHECKS }, say);
  writeJson(resultFile, { ...record, answers, checks, verdict: pass ? 'passed' : 'failed', pass });
  say(lastLine);
  return pass ? 0 : 1;
}

/** Resolves the exit code. The seams are for the tests; `tools` gives what locateTools does. */
export async function main(argv, seams = {}) {
  const used = { say: console.log, recordsDir: RECORDS_DIR, scratch: laneScratch('e22'), runApp, runChild, ...seams };
  const [command, folder] = argv;
  if (command === 'run' && argv.length === 2) return run(folder, used);
  if (command === 'judge' && argv.length === 1) return judge(used);
  used.say(`${LANE}: refused: ${USAGE}`); // repeats no argument: it could be the user's folder
  return 2;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
