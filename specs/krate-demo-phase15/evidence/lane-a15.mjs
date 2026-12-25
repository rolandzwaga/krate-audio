// lane-a15.mjs -- lane A15 of Krate Demo Phase 15: the preview and the final video of the real demonstration, from the
// Profundum recordings of lane C14 and the user's voice files (specs/krate-demo-phase15 tasks.md T036; plan §10; spec
// SC-024). Run by the main loop after lanes U14 and C14 of Phase 14; never by an agent, never in a gate. Loads no plugin,
// installs nothing, asks nothing, opens no socket. The user's voice folder is only listed and read, and its path is in no
// record, no log of the repository and on no console line.
//
// CLI: node specs/krate-demo-phase15/evidence/lane-a15.mjs        (no arguments)
//
// Preconditions (exit 2 naming what is missing; no record is written or replaced):
//   1. apps/krate-demo/node_modules installed, FFmpeg found by the application's locateTools;
//   2. lane U14's record passed; F:/tmp/krate-demo-phase14/u14-voice-folder.json names a folder that holds every recorded
//      file with its recorded hash; lane C14's voice-first project is at F:/tmp/krate-demo-phase14/lane-c14/project-b;
//   3. in a copy of that project, `krate-demo import-voice` restores the user's voices (lane C14 ends with a longer copy of
//      the second one), and every voice/<id>.json then names the source hash of lane U14's record.
//
// Then: the hashes of every recording, log and voice file of the copy; `preview`, `export` and `export` again; the checks
// of plannedChecks(). Lane C14's project is never written to. Everything is in F:/tmp/krate-demo-phase15/lane-a15 (cleared first);
// lane U15 plays the videos from there, so keep the folder until then.
//
//   file            the application's own FR-053 check (src/assembly/check.ts) once more on the finished file
//   loudness        FFmpeg's loudnorm in its default mode over the finished file, not the application's own number
//   slates          findSlate in mode `locate` on every decoded frame that shows a recording, cropped to the picture
//   slates.control  the same check finds a slate in a render whose first run starts at the pre-roll slate. That render
//                   is made in a second copy of the project
//   voice.<id>      the imported voice against the finished file's audio, both mono at 48 kHz: the lag of the highest
//                   normalised correlation within ±500 ms of the planned start (opening title + the fit's start)
//
// Records: records/lane-a15/ (replaced by each run that is not refused): result.json, assembly.json, logs/. No media.
// Exit codes: 0 every check passed; 1 a check failed; 2 usage or a failed precondition.

import fs from 'node:fs';
import path from 'node:path';

import {
  A15_RECORD, abs, checkList, endOf, errText, headCommit, loadApp, MAIN_TS, PHASE14_SCRATCH_DIR, phaseBase, readRecord,
  RECORDS_DIR, runNode, SCRATCH_DIR, sha256File, succeeded, U14_FOLDER_FILE, U14_RECORD, writeJson,
} from './lane-common.mjs';

const SCRIPT = 'specs/krate-demo-phase15/evidence/lane-a15.mjs';
const LANE = 'lane-a15';
const OUT = `${RECORDS_DIR}/lane-a15`;

const C14_PROJECT = `${PHASE14_SCRATCH_DIR}/lane-c14/project-b`;   // lane C14's `voice_first`
const WORK = `${SCRATCH_DIR}/lane-a15`;
const PROJECT_DIR = `${WORK}/project`;
const CONTROL_DIR = `${WORK}/slate-control`;
const LOG_DIR = `${WORK}/logs`;

const ASSEMBLY = 'render/assembly.json';
const VIDEOS = { preview: 'render/preview.mp4', final: 'render/final-demo.mp4' };
// What SC-024 says no command may change.
const KEPT_FOLDERS = ['media/segments', 'execution', 'voice'];

const RATE = 48_000;
const LOUDNESS_BAR_LU = 1;
const VOICE_BAR_MS = 16.7;
const VOICE_REACH_MS = 500;
const MIN_CORRELATION = 0.5;
// A command prints every warning as `warning: <text>` (src/cli/assembly-inputs.ts `resultLines`).
const WARNING = /\bwarning\b/i;
// Hang guards, never timing bars.
const COMMAND_GUARD_MS = 15 * 60_000;
const TOOL_GUARD_MS = 5 * 60_000;

const plannedChecks = (narrationIds) => ({
  preview: 'krate-demo preview exits 0',
  export: 'krate-demo export exits 0',
  'export.again': 'a second export exits 0, says "up to date" and leaves the video',
  warnings: 'the export prints no warning',
  file: 'the final video passes the check of FR-053',
  loudness: `the final video is within ${LOUDNESS_BAR_LU} LU of the target`,
  slates: 'no frame of the final video shows a slate',
  'slates.control': 'the slate check finds a slate in a render that starts at one',
  ...Object.fromEntries(narrationIds.map((id) => [`voice.${id}`, `the voice is within ${VOICE_BAR_MS} ms of its place`])),
  hashes: 'no recording, log or voice file changed',
});

// ---- the voice's place ------------------------------------------------------------------------------------------------

// In place, radix 2; `sign` -1 is the forward transform, +1 the inverse one without its factor 1 / n.
function fft(re, im, sign) {
  const n = re.length;
  for (let i = 1, j = 0; i < n; i += 1) {
    let bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      [re[i], re[j]] = [re[j], re[i]];
      [im[i], im[j]] = [im[j], im[i]];
    }
  }
  for (let size = 2; size <= n; size *= 2) {
    const half = size / 2;
    for (let k = 0; k < half; k += 1) {
      const angle = (sign * 2 * Math.PI * k) / size;
      const [c, s] = [Math.cos(angle), Math.sin(angle)];
      for (let a = k; a < n; a += size) {
        const b = a + half;
        const x = re[b] * c - im[b] * s;
        const y = re[b] * s + im[b] * c;
        re[b] = re[a] - x;
        im[b] = im[a] - y;
        re[a] += x;
        im[a] += y;
      }
    }
  }
}

// Where `voice` lies in `mix`: the lag from sample `planned`, within ±`reach`, with the highest normalised correlation.
// Samples outside the mix are silence. `correlation` is 0 when either side is silent.
export function bestMatch(voice, mix, planned, reach) {
  const length = voice.length + 2 * reach;     // lag -reach + k compares voice[i] with part[k + i]
  const size = 2 ** Math.ceil(Math.log2(length));
  const part = new Float64Array(size);
  for (let i = 0; i < length; i += 1) part[i] = mix[planned - reach + i] ?? 0;
  let voiceEnergy = 0;
  for (const x of voice) voiceEnergy += x * x;

  // conj(FFT(voice)) * FFT(part), then back. No lag wraps around, since size >= length.
  const [vr, vi, pr, pi] = [new Float64Array(size), new Float64Array(size), Float64Array.from(part), new Float64Array(size)];
  vr.set(voice);
  fft(vr, vi, -1);
  fft(pr, pi, -1);
  for (let i = 0; i < size; i += 1) {
    [pr[i], pi[i]] = [vr[i] * pr[i] + vi[i] * pi[i], vr[i] * pi[i] - vi[i] * pr[i]];
  }
  fft(pr, pi, 1);

  const energy = new Float64Array(length + 1); // running sums of part's squares
  for (let i = 0; i < length; i += 1) energy[i + 1] = energy[i] + part[i] * part[i];
  let best = { lag: 0, correlation: 0 };
  for (let k = 0; k <= 2 * reach; k += 1) {
    const both = Math.sqrt(voiceEnergy * (energy[k + voice.length] - energy[k]));
    const correlation = both > 0 ? pr[k] / size / both : 0;
    if (correlation > best.correlation) best = { lag: k - reach, correlation };
  }
  return best;
}

function mono({ samples, channels, frames }) {
  const out = new Float64Array(frames);
  for (let n = 0; n < frames; n += 1) {
    for (let c = 0; c < channels; c += 1) out[n] += samples[n * channels + c] / channels;
  }
  return out;
}

// ---- preconditions ----------------------------------------------------------------------------------------------------

async function preconditions() {
  const app = await loadApp({
    'tests/assembly-real/media.ts': ['realTools'],
    'tests/assembly-real/read-back.ts': ['decodeAudio', 'lumaFrames', 'slateIn'],
    'src/assembly/check.ts': ['checkVideo'],
    'src/assembly/compositor.ts': ['createVideoCompositor'],
    'src/assembly/deps.ts': ['nodeRenderFs'],
    'src/assembly/ffmpeg.ts': ['runTool'],
    'src/assembly/schemas.ts': ['assemblyText', 'requireAssembly'],
    'src/capture/seams.ts': ['productionSeams'],
    'src/cli/narration-inputs.ts': ['loadNarrationProject'],
    'src/engine/execution-log.ts': ['readExecutionLog'],
    'src/host/clock.ts': ['systemClock'],
    'src/narration/importer.ts': ['createNarrationImporter'],
    'src/narration/voice-asset.ts': ['readVoiceAsset'],
    'src/project/kinds.ts': ['expectedPath'],
  });
  const tools = app.realTools();
  const u14 = readRecord(U14_RECORD);
  if (u14.pass !== true) throw new Error(`lane U14 did not pass: ${u14.lastLine ?? 'no last line'}`);
  const folder = path.resolve(readRecord(U14_FOLDER_FILE).folder);
  if (!fs.existsSync(`${C14_PROJECT}/project.json`)) throw new Error(`run lane C14 first (no project in ${C14_PROJECT})`);
  return { app, tools, u14, folder, head: headCommit(), base: phaseBase() };
}

// Names files only: the folder's path is the user's.
function requireSources(u14, folder) {
  if (!fs.existsSync(folder)) throw new Error('the voice folder of lane U14 is gone');
  for (const f of u14.files) {
    const file = path.join(folder, f.name);
    if (!fs.existsSync(file)) throw new Error(`voice file ${f.name} is not in the folder of lane U14`);
    if (sha256File(file) !== f.sha256) throw new Error(`voice file ${f.name} is not the one lane U14 recorded`);
  }
}

// The copy with the user's own voices back in it. A failure is a precondition too.
async function restoreProject({ app, u14, folder }, command) {
  fs.rmSync(WORK, { recursive: true, force: true });
  fs.mkdirSync(LOG_DIR, { recursive: true });
  fs.cpSync(C14_PROJECT, PROJECT_DIR, { recursive: true });
  const r = await command('import-voice', ['import-voice', PROJECT_DIR, '--from', folder]);
  if (!succeeded(r)) throw new Error(`krate-demo import-voice failed: ${JSON.stringify(endOf(r))}`);
  for (const f of u14.files) {
    const name = `voice/${f.narrationSegmentId}.json`;
    const voice = app.readVoiceAsset(fs.readFileSync(`${PROJECT_DIR}/${name}`, 'utf8'));
    if (voice.source.sha256 !== f.sha256) {
      throw new Error(`${name} was made from ${voice.source.sha256}, lane U14 recorded ${f.sha256} for ${f.name}`);
    }
  }
}

// ---- the checks -------------------------------------------------------------------------------------------------------

function keptHashes() {
  const hashes = {};
  for (const top of KEPT_FOLDERS) {
    for (const entry of fs.readdirSync(`${PROJECT_DIR}/${top}`, { recursive: true, withFileTypes: true })) {
      if (!entry.isFile()) continue;
      const file = path.join(entry.parentPath, entry.name);
      hashes[path.relative(PROJECT_DIR, file).split(path.sep).join('/')] = sha256File(file);
    }
  }
  return hashes;
}

const videoFacts = (relative) => {
  const file = path.resolve(PROJECT_DIR, relative);
  return { path: file.split(path.sep).join('/'), bytes: fs.statSync(file).size, sha256: sha256File(file) };
};

async function measureLoudness({ app, tools }, video) {
  const r = await app.productionSeams.runTool(tools.ffmpeg, ['-hide_banner', '-nostdin', '-i', video, '-map', '0:a:0',
    '-af', 'loudnorm=print_format=json', '-f', 'null', '-'], { env: { ...process.env }, timeoutMs: TOOL_GUARD_MS });
  const json = /\{[^{}]*"input_i"[^{}]*\}/.exec(r.stderr)?.[0];
  if (r.status !== 0 || json === undefined) throw new Error(`loudnorm gave no numbers: ${r.error ?? r.stderr.slice(-500)}`);
  const { input_i: lufs, input_tp: truePeak } = JSON.parse(json);
  return { lufs: Number(lufs), truePeakDbtp: Number(truePeak) };
}

// `searched` counts the frames that show a recording; `found` holds the numbers of those with a slate.
async function findSlates({ app, tools }, video, { pieces }) {
  const found = [];
  let [frames, searched, at] = [0, 0, 0];
  for await (const frame of app.lumaFrames(tools, video)) {
    while (at < pieces.length - 1 && frames >= pieces[at].fromFrame + pieces[at].frames) at += 1;
    const piece = pieces[at];
    if (piece.kind !== 'card') {
      searched += 1;
      if (app.slateIn(frame, piece.placement).found) found.push(frames);
    }
    frames += 1;
  }
  return { frames, searched, found };
}

const jobFor = ({ tools }, projectDir) => ({ projectDir: path.resolve(projectDir), tools, env: { ...process.env },
  signal: new AbortController().signal, onProgress: () => {} });

// The final video's assembly, but its first run starts at the first segment's pre-roll slate; gives what was changed.
async function renderControl(pre, assembly, firstSegmentId) {
  const { app } = pre;
  const log = app.readExecutionLog(fs.readFileSync(`${PROJECT_DIR}/${app.expectedPath('execution-log', firstSegmentId)}`, 'utf8'));
  const slateMs = log.capture?.slates.preRoll?.firstFrameMs ?? null;
  if (slateMs === null) throw new Error(`the log of ${firstSegmentId} names no pre-roll slate`);
  const changed = structuredClone(assembly);
  const run = changed.pieces.find((p) => p.kind === 'run' && p.file === app.expectedPath('screen-recording', firstSegmentId));
  if (run === undefined) throw new Error(`the assembly shows no run of ${firstSegmentId}`);
  const from = run.sourceFrom;
  run.sourceFrom = Math.round((slateMs * run.sourceFrameRate) / 1000);
  fs.cpSync(PROJECT_DIR, CONTROL_DIR, { recursive: true });
  fs.writeFileSync(`${CONTROL_DIR}/${ASSEMBLY}`, app.assemblyText(changed));
  await app.createVideoCompositor().render({ ...jobFor(pre, CONTROL_DIR), assemblyPath: ASSEMBLY, outputPath: VIDEOS.final });
  return { assembly: changed, segmentId: firstSegmentId, sourceFrom: { real: from, control: run.sourceFrom } };
}

async function judge(pre, command, record, check) {
  const { app, tools, u14 } = pre;
  const finalVideo = path.resolve(PROJECT_DIR, VIDEOS.final);
  const before = keptHashes();
  record.keptFiles = before;

  try {
    // ---- the commands -------------------------------------------------------------------------------------------------
    const preview = await command('preview', ['preview', PROJECT_DIR]);
    check('preview', succeeded(preview), endOf(preview));
    const exported = await command('export', ['export', PROJECT_DIR]);
    if (!check('export', succeeded(exported), endOf(exported))) throw new Error('krate-demo export failed');
    const warned = exported.text.split(/\r?\n/).filter((l) => WARNING.test(l));
    check('warnings', warned.length === 0, { lines: warned });
    record.videos.final = videoFacts(VIDEOS.final);
    const again = await command('export-again', ['export', PROJECT_DIR]);
    const kept = sha256File(finalVideo) === record.videos.final.sha256;
    check('export.again', succeeded(again) && /up to date/i.test(again.text) && kept, { sameVideo: kept, ...endOf(again) });
    if (succeeded(preview)) record.videos.preview = videoFacts(VIDEOS.preview);

    // ---- the finished file --------------------------------------------------------------------------------------------
    const assemblyText = fs.readFileSync(`${PROJECT_DIR}/${ASSEMBLY}`, 'utf8');
    const assembly = app.requireAssembly(assemblyText);
    fs.writeFileSync(abs(`${OUT}/assembly.json`), assemblyText);
    let problem = null;
    try {
      await app.checkVideo(path.basename(finalVideo), assembly, { ...jobFor(pre, PROJECT_DIR), work: path.dirname(finalVideo),
        run: app.runTool, clock: app.systemClock, fs: app.nodeRenderFs });
    } catch (err) {
      problem = errText(err);
    }
    check('file', problem === null, { problem });

    const { targetLufs, openingTitleMs } = assembly.settings;
    const loudness = { targetLufs, ...await measureLoudness(pre, finalVideo) };
    check('loudness', Math.abs(loudness.lufs - targetLufs) <= LOUDNESS_BAR_LU, loudness);

    // ---- the voices ---------------------------------------------------------------------------------------------------
    const inputs = await app.loadNarrationProject(path.resolve(PROJECT_DIR), { ...process.env });
    const segments = (await app.createNarrationImporter().fit(inputs)).items.filter((x) => x.kind === 'segment');
    const video = await app.decodeAudio(tools, finalVideo);
    if (video.sampleRate !== RATE) throw new Error(`the final video's audio has ${video.sampleRate} Hz, not ${RATE}`);
    const mix = mono(video);
    for (const { narrationSegmentId: id } of u14.files) {
      const narration = segments.find((s) => s.narration.narrationSegmentId === id)?.narration;
      if (narration?.source !== 'voice') {
        check(`voice.${id}`, false, { problem: 'the fit has no voice for it' });
        continue;
      }
      const voice = await app.decodeAudio(tools, path.resolve(PROJECT_DIR, narration.voicePath));
      if (voice.sampleRate !== RATE) throw new Error(`${narration.voicePath} has ${voice.sampleRate} Hz, not ${RATE}`);
      const plannedMs = openingTitleMs + narration.startMs;
      const { lag, correlation } = bestMatch(mono(voice), mix, Math.round((plannedMs * RATE) / 1000), (VOICE_REACH_MS * RATE) / 1000);
      const errorMs = (lag * 1000) / RATE;
      check(`voice.${id}`, Math.abs(errorMs) <= VOICE_BAR_MS && correlation >= MIN_CORRELATION, { plannedMs, errorMs, correlation });
    }

    // ---- the slates ---------------------------------------------------------------------------------------------------
    const real = await findSlates(pre, finalVideo, assembly);
    check('slates', real.found.length === 0 && real.searched > 0 && real.frames === assembly.totalFrames, real);
    const control = await renderControl(pre, assembly, inputs.demo.segments[0].id);
    const seen = await findSlates(pre, path.resolve(CONTROL_DIR, VIDEOS.final), control.assembly);
    check('slates.control', seen.found.length >= 1, { segmentId: control.segmentId, sourceFrom: control.sourceFrom, ...seen });
  } finally {
    // Also after a failure: what a failed command changed is worth knowing.
    const after = keptHashes();
    const changed = [...new Set([...Object.keys(before), ...Object.keys(after)])].filter((f) => before[f] !== after[f]);
    check('hashes', changed.length === 0, { files: Object.keys(before).length, changed });
  }
}

// ---- main -------------------------------------------------------------------------------------------------------------

async function main(argv) {
  if (argv.length !== 0) {
    process.stderr.write(`${LANE}: unexpected argument "${argv[0]}"\nusage: node ${SCRIPT} (no arguments)\n`);
    return 2;
  }
  let hide = (text) => text;
  const say = (line) => console.log(hide(line));
  const commands = [];
  const command = async (name, args) => {
    const r = await runNode([MAIN_TS, ...args], `${LOG_DIR}/${name}.log`, COMMAND_GUARD_MS);
    commands.push({ name, command: hide(`node ${MAIN_TS} ${args.join(' ')}`), exitCode: r.code, wallMs: r.wallMs });
    say(`-- ${name}: exit ${r.code}${r.timedOut ? ' (hang guard)' : ''}, ${r.wallMs} ms`);
    return { ...r, text: hide(r.text) };
  };

  let pre;
  try {
    pre = await preconditions();
    const { folder } = pre;
    // The path in both spellings, and as it stands in a JSON string. Set before anything in the folder is read.
    const spellings = new Set([folder, folder.replaceAll('\\', '/'), folder.replaceAll('\\', '\\\\')]);
    const pattern = new RegExp([...spellings].map((s) => RegExp.escape(s)).join('|'), 'gi');
    hide = (text) => text.replace(pattern, () => '<voice folder>');
    requireSources(pre.u14, folder);
    await restoreProject(pre, command);
  } catch (err) {
    say(`${LANE}: refused: ${errText(err)}`);
    return 2;
  }

  fs.rmSync(abs(OUT), { recursive: true, force: true });
  fs.mkdirSync(abs(`${OUT}/logs`), { recursive: true });
  const record = {
    schemaVersion: 1, script: SCRIPT, command: `node ${SCRIPT}`, task: 'T036 (lane A15; plan §10; SC-024)',
    startedAt: new Date().toISOString(), head: pre.head, phaseBase: pre.base,
    environment: { node: process.version, work: WORK }, source: C14_PROJECT, voiceSources: pre.u14.files,
    commands, videos: {}, keptFiles: {}, stopped: null,
  };
  const { check, finish } = checkList(LANE, plannedChecks(pre.u14.files.map((f) => f.narrationSegmentId)), say);
  try {
    await judge(pre, command, record, check);
  } catch (err) {
    record.stopped = hide(errText(err));
    say(`-- stopped: ${record.stopped}`);
  }

  Object.assign(record, { finishedAt: new Date().toISOString() }, finish(record.stopped));
  for (const name of fs.readdirSync(LOG_DIR)) {
    fs.writeFileSync(abs(`${OUT}/logs/${name}`), hide(fs.readFileSync(`${LOG_DIR}/${name}`, 'utf8')));
  }
  writeJson(A15_RECORD, record);
  console.log(`record ${A15_RECORD}`);
  console.log(record.lastLine);
  return record.pass ? 0 : 1;
}

if (import.meta.main) process.exitCode = await main(process.argv.slice(2));
