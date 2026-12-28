// lane-t15-speed.mjs -- lane T15 of Krate Demo Phase 15: how long one preview and one export take (specs/krate-demo-phase15
// tasks.md T036; plan §10; spec SC-023, FR-070). Run by the main loop, alone on the machine; never by an agent, never in a
// gate. The user does nothing first. Loads no plugin, installs nothing, asks nothing, opens no socket.
//
// CLI: node specs/krate-demo-phase15/evidence/lane-t15-speed.mjs        (no arguments)
//
// Preconditions (exit 2, nothing launched or written): busyMachine() null, as lane C14; apps/krate-demo/node_modules
// installed; FFmpeg found by the application's locateTools.
//
// Then, in F:/tmp/krate-demo-phase15/lane-t15 (cleared first):
//   1. seven recordings of 8 s by tests/assembly-real/media.ts, their bit rates measured;
//   2. a valid project with these recordings and a voice in every segment. The project helper
//      (tests/helpers/assembly-project.ts) reaches a module that imports `vitest`, which only works inside Vitest, so this
//      step is a child `vitest run` of a file this script writes into the scratch folder;
//   3. busyMachine() again, since steps 1 and 2 take a while: a machine that became busy ends the lane with exit 2 and
//      leaves the previous record;
//   4. `krate-demo preview`, then `krate-demo export`, once each, as child processes: their wall clock against 25 % and
//      100 % of the length of the video each one made.
// A red result means a look at the machine's load first, then a defect or a new ruling. No bar and no quality setting
// moves (FR-070).
//
// Record: records/lane-t15/result.json (replaced by each run that is not refused).
// Exit codes: 0 every check passed; 1 a check failed; 2 usage or a failed precondition.

import fs from 'node:fs';
import path from 'node:path';

import {
  APP_DIR, busyMachine, checkList, endOf, errText, headCommit, loadApp, MAIN_TS, phaseBase, RECORDS_DIR, runNode,
  SCRATCH_DIR, succeeded, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase15/evidence/lane-t15-speed.mjs';
const LANE = 'lane-t15';
const RESULT = `${RECORDS_DIR}/lane-t15/result.json`;

const WORK = `${SCRATCH_DIR}/lane-t15`;
const RECORDING_DIR = `${WORK}/recordings`;
const PROJECT_ROOT = `${WORK}/project-root`;
const LOG_DIR = `${WORK}/logs`;
const BUILDER = `${WORK}/build-project.test.mjs`;
const BUILDER_CONFIG = `${WORK}/vitest.config.mjs`;
const BUILDER_INPUT = `${WORK}/build-input.json`;
const BUILDER_OUTPUT = `${WORK}/build-output.json`;

// SC-023's workload: with the opening title of 3 s and the closing card of 4 s, 7 x 8 s make 63 s.
const SEGMENTS = 7;
const CONTENT_MS = 8000;
const VOICE_MS = 7000;
const MIN_BIT_RATE = 1_200_000;
const MIN_LENGTH_S = 60;
// SC-023's bars, as shares of the video's length.
const BARS = { preview: 0.25, export: 1 };
const VIDEOS = { preview: 'render/preview.mp4', export: 'render/final-demo.mp4' };
// Q7's format and FR-070's quality, as the export's assembly has to hold them.
const EXPORT_FORMAT = { width: 1920, height: 1080, frameRate: 60, videoCodec: 'h264', crf: 18, audioCodec: 'aac',
  audioBitRate: 256_000 };
// Hang guards, never timing bars.
const BUILD_GUARD_MS = 5 * 60_000;
const COMMAND_GUARD_MS = 15 * 60_000;
const TOOL_GUARD_MS = 60_000;

const PLANNED = {
  bitrate: `every recording has at least ${MIN_BIT_RATE / 1e6} Mbit/s`,
  preview: 'krate-demo preview exits 0',
  export: 'krate-demo export exits 0',
  format: 'the export has the format of Q7, CRF 18 and AAC at 256 kbit/s',
  length: `both videos last at least ${MIN_LENGTH_S} s`,
  'preview.speed': `the preview takes at most ${BARS.preview * 100} % of the video's length`,
  'export.speed': `the export takes at most ${BARS.export * 100} % of the video's length`,
};

const importPath = (file) => JSON.stringify(path.join(APP_DIR, file).split(path.sep).join('/'));

// Step 2's test file. `it` is Vitest's global (`globals: true`), since nothing resolves `vitest` from the scratch folder.
// The helper gives every segment a stand-in video and a tone; the generated recordings replace them and are then named
// by the log and recorded, as a real take's files are.
const builderSource = () => `import * as fs from 'node:fs';
import * as path from 'node:path';
import { sha256Hex } from ${importPath('src/project/hash.ts')};
import { expectedPath } from ${importPath('src/project/kinds.ts')};
import { buildAssemblyProject } from ${importPath('tests/helpers/assembly-project.ts')};

const { root, segments, recordings } = JSON.parse(fs.readFileSync(${JSON.stringify(BUILDER_INPUT)}, 'utf8'));

it('builds the project of lane T15', async () => {
  const project = await buildAssemblyProject(root, { segments });
  for (const { id, video, audio } of recordings) {
    const fileOf = (kind) => path.join(project.dir, ...expectedPath(kind, id).split('/'));
    const factsOf = (kind) => {
      const data = fs.readFileSync(fileOf(kind));
      return { path: fileOf(kind), bytes: data.length, sha256: sha256Hex(data) };
    };
    fs.copyFileSync(video, fileOf('screen-recording'));
    fs.copyFileSync(audio, fileOf('plugin-audio'));
    const log = JSON.parse(fs.readFileSync(fileOf('execution-log'), 'utf8'));
    for (const artifact of log.artifacts) artifact.sha256 = factsOf(artifact.kind).sha256;
    Object.assign(log.capture.files, { video: factsOf('screen-recording'), wav: factsOf('plugin-audio') });
    fs.writeFileSync(fileOf('execution-log'), JSON.stringify(log, null, 2) + '\\n');
    const { pm } = await project.open();
    for (const kind of ['execution-log', 'screen-recording', 'plugin-audio']) {
      await pm.record({ kind, key: id, path: expectedPath(kind, id) });
    }
  }
  fs.writeFileSync(${JSON.stringify(BUILDER_OUTPUT)}, JSON.stringify({ dir: project.dir }));
});
`;

async function preconditions() {
  const busy = busyMachine();
  if (busy) throw new Error(`the machine is busy: ${busy}`);
  const app = await loadApp({
    'tests/assembly-real/media.ts': ['LATENCIES_MS', 'realTools', 'writeRecording'],
    'src/assembly/schemas.ts': ['requireAssembly'],
    'src/capture/seams.ts': ['productionSeams'],
  });
  return { app, tools: app.realTools(), head: headCommit(), base: phaseBase() };
}

async function toolOutput(app, exe, args) {
  const r = await app.productionSeams.runTool(exe, args, { env: { ...process.env }, timeoutMs: TOOL_GUARD_MS });
  if (r.status !== 0) throw new Error(`${path.basename(exe)} failed: ${r.error ?? r.stderr}`);
  return r.stdout;
}

// Step 1. The bit rate is that of the whole file over its own length.
async function makeRecordings({ app, tools }) {
  const made = [];
  for (let i = 0; i < SEGMENTS; i += 1) {
    const id = `segment_${i + 1}`;
    const r = await app.writeRecording(tools, path.resolve(RECORDING_DIR), id, {
      contentMs: CONTENT_MS, preRollOffsetMs: app.LATENCIES_MS[i % app.LATENCIES_MS.length],
      tone: { frequencyHz: 220 * (i + 1), rmsDbfs: -20 },
    });
    const bitRate = Math.round((fs.statSync(r.video).size * 8 * r.frameRate) / r.frames);
    made.push({ id, ...r, bitRate });
    console.log(`-- recording ${id}: ${r.frames} frames, ${(bitRate / 1e6).toFixed(2)} Mbit/s`);
  }
  return made;
}

// Step 2; gives the project folder.
async function buildProject(recordings) {
  writeJson(BUILDER_INPUT, {
    root: path.resolve(PROJECT_ROOT),
    segments: recordings.map(({ id, videoSize, frameRate, sampleRate, channels, content, preRollOffsetMs }) => ({
      id, contentMs: CONTENT_MS, voice: { durationMs: VOICE_MS },
      recording: { videoSize, frameRate, sampleRate, channels, startSample: content.startSample, preRollOffsetMs },
    })),
    recordings: recordings.map(({ id, video, audio }) => ({ id, video, audio })),
  });
  fs.writeFileSync(BUILDER, builderSource());
  fs.writeFileSync(BUILDER_CONFIG, `export default ${JSON.stringify({ root: WORK,
    test: { include: [path.basename(BUILDER)], environment: 'node', globals: true, testTimeout: BUILD_GUARD_MS } })};\n`);
  console.log('-- the project is built in a child `vitest run`, because its helper reaches a module that imports vitest');
  const r = await runNode(['node_modules/vitest/vitest.mjs', 'run', '--config', BUILDER_CONFIG],
    `${LOG_DIR}/build-project.log`, BUILD_GUARD_MS);
  if (!succeeded(r) || !fs.existsSync(BUILDER_OUTPUT)) throw new Error(`the project was not built: ${JSON.stringify(endOf(r))}`);
  return JSON.parse(fs.readFileSync(BUILDER_OUTPUT, 'utf8')).dir;
}

// Step 4. A command that failed ends it: without its video there is nothing to compare.
async function measure({ app, tools }, projectDir, record, check) {
  for (const [command, video] of Object.entries(VIDEOS)) {
    const r = await runNode([MAIN_TS, command, projectDir], `${LOG_DIR}/${command}.log`, COMMAND_GUARD_MS);
    if (!check(command, succeeded(r), endOf(r))) throw new Error(`krate-demo ${command} failed`);
    const probed = JSON.parse(await toolOutput(app, tools.ffprobe,
      ['-v', 'error', '-show_entries', 'format=duration', '-of', 'json', path.join(projectDir, video)]));
    const videoLengthS = Number(probed.format?.duration);
    if (!(videoLengthS > 0)) throw new Error(`ffprobe names no duration of ${video}`);
    const wallS = r.wallMs / 1000;
    const ratio = wallS / videoLengthS;
    record.commands[command] = { command: `node ${MAIN_TS} ${command} ${projectDir}`, wallS, videoLengthS, ratio, bar: BARS[command] };
    console.log(`-- ${command}: ${wallS.toFixed(1)} s for ${videoLengthS.toFixed(1)} s of video, ${(100 * ratio).toFixed(1)} %`);
  }
  const { format } = app.requireAssembly(fs.readFileSync(path.join(projectDir, 'render', 'assembly.json'), 'utf8'));
  record.exportFormat = format;
  check('format', Object.entries(EXPORT_FORMAT).every(([k, v]) => format[k] === v), { expected: EXPORT_FORMAT, found: format });
  const runs = record.commands;
  const lengths = { preview: runs.preview.videoLengthS, export: runs.export.videoLengthS };
  check('length', Object.values(lengths).every((s) => s >= MIN_LENGTH_S), lengths);
  for (const command of Object.keys(VIDEOS)) check(`${command}.speed`, runs[command].ratio <= BARS[command], runs[command]);
}

async function main(argv) {
  if (argv.length !== 0) {
    process.stderr.write(`${LANE}: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)\n`);
    return 2;
  }
  let pre;
  try {
    pre = await preconditions();
  } catch (err) {
    console.log(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  fs.rmSync(WORK, { recursive: true, force: true });
  for (const d of [RECORDING_DIR, PROJECT_ROOT, LOG_DIR]) fs.mkdirSync(d, { recursive: true });
  const record = {
    schemaVersion: 1, script: SCRIPT, command: `node ${SCRIPT}`, task: 'T036 (lane T15; plan §10; SC-023)',
    startedAt: new Date().toISOString(), head: pre.head, phaseBase: pre.base,
    environment: { node: process.version, ffmpeg: null, work: WORK },
    projectBuiltIn: 'a child vitest run: tests/helpers/assembly-project.ts reaches a module that imports vitest',
    recordings: [], commands: {}, exportFormat: null, stopped: null,
  };
  const { check, finish } = checkList(LANE, PLANNED);
  try {
    record.environment.ffmpeg = (await toolOutput(pre.app, pre.tools.ffmpeg, ['-version'])).split(/\r?\n/)[0];
    const recordings = await makeRecordings(pre);
    record.recordings = recordings.map(({ id, frames, frameRate, videoSize, bitRate }) => ({ id, frames, frameRate, videoSize, bitRate }));
    check('bitrate', recordings.every((r) => r.bitRate >= MIN_BIT_RATE), record.recordings);
    const projectDir = await buildProject(recordings);
    const busy = busyMachine();
    if (busy) {
      console.log(`${LANE}: refused: the machine became busy before the measurement: ${busy}`);
      return 2;
    }
    await measure(pre, projectDir, record, check);
  } catch (err) {
    record.stopped = errText(err);
    console.log(`-- stopped: ${record.stopped}`);
  }

  Object.assign(record, { finishedAt: new Date().toISOString() }, finish(record.stopped));
  writeJson(RESULT, record);
  console.log(`record ${RESULT}`);
  console.log(record.lastLine);
  return record.pass ? 0 : 1;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
