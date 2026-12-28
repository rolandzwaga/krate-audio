// Lane L3: FFmpeg window capture (specs/krate-demo-phase1, task T048; plan §10 row L3, §3.6, §3.10; FR-008, FR-052,
// FR-083 (Q12 share); SC-023, SC-034). A main-loop lane: no agent runs it without --dry-run.
//
//   node specs/krate-demo-phase1/evidence/lane-l3-ffmpeg-capture.js [--dry-run] [--grabber ddagrab [--crop]]
//
// --grabber ddagrab (user ruling 2026-12-13, spec Clarifications "Session 2026-12-13 (lanes)"): the gdigrab run
// recorded only uniform frames, so this variant records the whole main monitor (ddagrab output 0) instead. Its
// records go to P1-15/ddagrab/ and records/l3-ddagrab.md, its media to F:/tmp/krate-demo-probes/P1-15/ddagrab, so
// the gdigrab evidence is never overwritten. contentShares then measure the whole monitor, so the user's six-frame
// answers decide whether the editor is visible. It also runs L2's FR-055 check (user, 2026-12-14): the step file's
// menu-and-hover pause is shown 2 s after the first change (as L2 does, so the no-change interval stays clean), the
// interaction is timed, and after the six frames the user answers whether the option menu and the tooltip appear
// in the recording. gdigrab keeps its plain pause (its run is recorded).
//
// --crop (with --grabber ddagrab only; user, 2026-12-14, after the Q12 ruling toward ddagrab): ddagrab records only
// the editor's client rectangle (video_size, offset_x, offset_y) instead of the whole monitor, to measure whether the
// 72 dropped frames of the whole-monitor run shrink. The rectangle comes from capture/window-rect.mjs: the window is
// found by its window_info title, as gdigrab and OBS find it, and measured in physical pixels relative to the main
// monitor; the spike's window_info stays free of screen coordinates (plan §3 "window_info"). It is measured again
// after the capture, and a moved or resized window fails the run. Records go to P1-15/ddagrab-crop/ and
// records/l3-ddagrab-crop.md, media to F:/tmp/krate-demo-probes/P1-15/ddagrab-crop.
//
// Real run (plan §3.10's six steps):
//   1. prints the plan;
//   2. the user confirms (FFmpeg installed, the editor window stays uncovered for about 2 minutes);
//   3. takes the FR-013 listings and the Krate module processes before;
//   4. runs: the spike in window mode, seeded (FR-046), through the probe driver's launchSpike / runSteps (FR-007);
//      `clock_sync` x 50 (FR-008, plan §3.7); the l2-l3-change-series.json schedule (FR-035's series, one note held),
//      whose "Recorder ready?" pause starts ffmpeg-probe.mjs ffmpegCapture on the window_info title; the capture runs
//      until the step file reaches `stop`, and at least 60 s after its first frame;
//   5. takes the after listings;
//   6. analyses the file (plan §3.6 "Is the editor content in the file"): ffprobe frame count, rate and duration;
//      whole-frame gray decode into frames.mjs contentShares and frame differences; the FR-035 threshold over the
//      no-change interval and the identical-frame share over the moving interval (FR-083 Q12); six PNG frames at 0 %
//      to 100 % of the file, each judged by the user "editor / black / lock screen / other". Writes P1-15
//      (result.json, env.json, command.txt, listings.json) under specs/krate-demo/probes/records/P1-15/ and
//      specs/krate-demo-phase1/evidence/records/l3.md. Media (video, WAV, spike log, PNG frames, the capture's
//      progress records) go to F:/tmp/krate-demo-probes/P1-15/; the record names each one's path, size and SHA-256
//      (plan §3.9, DS4).
//
// The step file's process_start writes its WAV to P1-05 (L2's record); this lane points it at P1-15 in memory and
// validates the result before anything is spawned, so L2's evidence is never overwritten.
//
// Change times on the video timeline (plan §10 row L3): the spike logs each applied schedule entry with its block's
// steady_clock start time (`applied` lines, thread_log.cpp drainAudioRings); the FR-008 offset brings it onto Node's
// clock. The file's first frame was captured between ffmpeg's spawn and its first frame > 0 report (ffmpeg-probe.mjs
// tSpawnNs, tFirstFrameNs), so a frame is counted in an interval only when it lies inside it for every origin in that
// span. Frame times inside the file are the video packets' pts (ffprobe -show_entries packet=pts_time,
// https://ffmpeg.org/ffprobe.html).
//
// --dry-run imports every module the lane uses, validates the step file (allowPause: true) with the WAV override,
// reports whether the spike exe, the Profundum bundle, ffmpeg and ffprobe are present (presence is not required in a
// dry run; the real run refuses without them), prints the plan and exits 0. It spawns nothing and writes nothing.
'use strict';

const { execFileSync } = require('node:child_process');
const crypto = require('node:crypto');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { pathToFileURL } = require('node:url');
const lane = require('./lane-common.js');

const { repoRoot } = lane;
const PROBES = path.join(repoRoot, 'apps', 'krate-demo', 'probes');
const MODULES = {
  driver: path.join(PROBES, 'driver', 'probe-driver.mjs'),
  launchEnv: path.join(PROBES, 'driver', 'launch-env.mjs'),
  ffmpegProbe: path.join(PROBES, 'capture', 'ffmpeg-probe.mjs'),
  windowRect: path.join(PROBES, 'capture', 'window-rect.mjs'),
  video: path.join(PROBES, 'analysis', 'video.mjs'),
  frames: path.join(PROBES, 'analysis', 'frames.mjs'),
  clock: path.join(PROBES, 'analysis', 'clock.mjs'),
  png: path.join(PROBES, 'analysis', 'png.mjs'),
};
const STEPS = path.join(PROBES, 'host-spike', 'steps', 'l2-l3-change-series.json');

/** `--grabber <name>` (default gdigrab) and `--crop` out of argv; the rest goes to lane-common parseLaneArgs. */
function splitGrabber(argv) {
  const rest = [];
  let grabber = 'gdigrab';
  let crop = false;
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--crop') { crop = true; continue; }
    if (argv[i] !== '--grabber') { rest.push(argv[i]); continue; }
    grabber = argv[++i];
    if (grabber !== 'gdigrab' && grabber !== 'ddagrab') throw new Error(`--grabber must be gdigrab or ddagrab, got ${grabber}`);
  }
  if (crop && grabber !== 'ddagrab') throw new Error('--crop needs --grabber ddagrab');
  return { grabber, crop, rest };
}
const { grabber: GRABBER, crop: CROP, rest: LANE_ARGS } = splitGrabber(process.argv.slice(2));
const VARIANT_NAME = GRABBER === 'gdigrab' ? '' : `${GRABBER}${CROP ? '-crop' : ''}`;
const VARIANT = VARIANT_NAME === '' ? '' : `/${VARIANT_NAME}`;
const OUTPUT_IDX = 0; // ddagrab: the main monitor

const RECORD = `specs/krate-demo/probes/records/P1-15${VARIANT}`;
const LANE_RECORD = `specs/krate-demo-phase1/evidence/records/l3${VARIANT_NAME === '' ? '' : `-${VARIANT_NAME}`}.md`;
const MEDIA = `F:/tmp/krate-demo-probes/P1-15${VARIANT}`;
const VIDEO = `${MEDIA}/${GRABBER}.mkv`; // plan §3.6 "capture/ffmpeg-probe.mjs"
const WAV = `${MEDIA}/change-series.wav`;
const L1_REFERENCE_DIR = 'F:/tmp/krate-demo-probes/P1-04'; // L1's PrintWindow captures of the same editor

const CLOCK_EXCHANGES = 50; // plan §3.7 (spec FR-008: at least 20)
const MIN_SECONDS = 60; // FR-052, SC-023
const FPS = 60; // gdigrab -framerate 60 (plan §3.6); ddagrab framerate=60
const RECORDER_ANSWER_KEY = 'recorderReady'; // the step file's "Recorder ready?" pause
const FR055_ANSWER_KEY = 'menuAndHoverDone'; // the step file's menu-and-hover pause (FR-055)
const NO_CHANGE_SECONDS = 2; // as L2: the FR-055 pause comes this long after the first change
const SIX_PERCENTS = [0, 20, 40, 60, 80, 100]; // plan §3.6
const ANSWERS = ['editor', 'black', 'lock screen', 'other'];
const MOVING_TAIL_NS = 2_000_000_000n; // the series' change spacing (96000 samples at 48 kHz) after the last change
const MIN_MOVING_SECONDS = 10; // FR-083 Q12

const rel = (p) => path.relative(repoRoot, p).split(path.sep).join('/');
const importModule = (file) => import(pathToFileURL(file).href);
const sha256File = (file) => crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
const fileRef = (file) => (fs.existsSync(file)
  ? { path: file, size: fs.statSync(file).size, sha256: sha256File(file) }
  : { path: file, absent: true });
const bigintsToStrings = (value) => JSON.parse(JSON.stringify(value, (_k, v) => (typeof v === 'bigint' ? String(v) : v)));

/** The step file with process_start's WAV moved to P1-15, validated for a window run. */
function loadSteps(driver) {
  const stepsJson = JSON.parse(fs.readFileSync(STEPS, 'utf8'));
  const start = stepsJson.steps.find((s) => s.call === 'process_start');
  if (!start) throw new Error(`${rel(STEPS)} has no process_start step`);
  start.params = { ...(start.params ?? {}), wavPath: WAV };
  driver.validateSteps(stepsJson, { allowPause: true });
  const recorderPause = stepsJson.steps.find((s) => s.pause !== undefined && s.answerKey === RECORDER_ANSWER_KEY);
  if (!recorderPause) throw new Error(`${rel(STEPS)} has no pause with answerKey "${RECORDER_ANSWER_KEY}"`);
  if (!stepsJson.steps.some((s) => s.call === 'window_info' && s.saveAs === 'window')) {
    throw new Error(`${rel(STEPS)} has no window_info step saved as "window"`);
  }
  const fr055Pause = stepsJson.steps.find((s) => s.pause !== undefined && s.answerKey === FR055_ANSWER_KEY);
  if (!fr055Pause) throw new Error(`${rel(STEPS)} has no pause with answerKey "${FR055_ANSWER_KEY}"`);
  const sched = stepsJson.steps.find((s) => s.schedule !== undefined)?.schedule;
  const firstChangeOffset = [sched?.changes].flat().filter((c) => c !== undefined)[0]?.offset ?? 0;
  const sampleRate = stepsJson.steps.find((s) => s.call === 'load')?.params?.sampleRate;
  if (!Number.isInteger(sampleRate)) throw new Error(`${rel(STEPS)}: load needs an integer sampleRate`);
  return {
    stepsJson,
    recorderText: recorderPause.pause,
    fr055: { text: fr055Pause.pause, firstChangeOffset, sampleRate },
  };
}

/** `name` (ffmpeg or ffprobe) from the KRATE_DEMO_FFMPEG folder, else from PATH; null when absent. Spawns nothing. */
function findTool(name, toolPath, env = process.env) {
  if (env.KRATE_DEMO_FFMPEG) {
    const exe = toolPath(name, env);
    return fs.existsSync(exe) ? exe : null;
  }
  const exts = process.platform === 'win32'
    ? (env.PATHEXT || '.EXE').split(';').filter(Boolean)
    : [''];
  for (const dir of (env.PATH || env.Path || '').split(path.delimiter)) {
    if (!dir) continue;
    for (const ext of exts) {
      const candidate = path.join(dir, name + ext);
      if (fs.existsSync(candidate) && fs.statSync(candidate).isFile()) return candidate;
    }
  }
  return null;
}

/** Imports and checks for both modes. */
async function prepare() {
  const mods = {};
  for (const [key, file] of Object.entries(MODULES)) mods[key] = await importModule(file);
  const { stepsJson, recorderText, fr055 } = loadSteps(mods.driver);
  const spike = lane.spikeExe();
  const bundle = path.resolve(repoRoot, stepsJson.module);
  const ffmpeg = findTool('ffmpeg', mods.video.toolPath);
  const ffprobe = findTool('ffprobe', mods.video.toolPath);
  const missing = [
    ['spike exe', spike, fs.existsSync(spike)],
    ['Profundum bundle (lane L0 builds it)', bundle, fs.existsSync(bundle)],
    ['ffmpeg (KRATE_DEMO_FFMPEG folder or PATH)', ffmpeg ?? 'not found', ffmpeg !== null],
    ['ffprobe (KRATE_DEMO_FFMPEG folder or PATH)', ffprobe ?? 'not found', ffprobe !== null],
  ].filter(([, , ok]) => !ok).map(([what, p]) => `${what}: ${p}`);
  return { mods, stepsJson, recorderText, fr055, spike, bundle, ffmpeg, ffprobe, missing };
}

function planLines(p) {
  return [
    `Lane L3: FFmpeg ${GRABBER} capture (about 2 min). Profundum's real editor opens on the desktop.`,
    '  1. You confirm FFmpeg is installed and that the editor window stays uncovered and not minimised while it is',
    `     recorded${GRABBER === 'ddagrab' ? `, on the main monitor (${CROP ? 'only the editor rectangle is recorded: never move or resize the window' : 'the whole monitor is recorded'})` : ''}. Never open the preset browser.`,
    ...(CROP ? ['     A menu or tooltip reaching past the editor rectangle is cut off in the recording.'] : []),
    '  2. FR-013 listings and Krate module processes before.',
    `  3. The spike (${p.spike}) in window mode, seeded, with ${rel(STEPS)}`,
    `     (${p.stepsJson.plugin}, ${p.stepsJson.module}); its WAV goes to ${WAV}.`,
    `  4. clock_sync x ${CLOCK_EXCHANGES}; at "${p.recorderText}" ffmpeg ${GRABBER === 'ddagrab' ? `ddagrab starts on monitor ${OUTPUT_IDX}${CROP ? ' (the editor client rectangle, found by its title)' : ''}` : 'gdigrab starts on the window title'}, then the`,
    `     change series (one note held, 20 MorphPosition changes 2 s apart) runs; the capture lasts >= ${MIN_SECONDS} s`,
    `     and ends before the spike stops. Video: ${VIDEO}.`,
    '  5. FR-013 listings after.',
    '  6. Analysis: ffprobe frame count, rate, duration; contentShares (black, uniform); the FR-035 threshold over the',
    '     no-change interval and the identical-frame share over the moving interval; six PNG frames, each judged by',
    '     you as "editor / black / lock screen / other".',
    ...(GRABBER === 'ddagrab' ? [
      `  FR-055: ${NO_CHANGE_SECONDS} s after the first change you open one parameter option menu (a dropdown; never the`,
      '     preset browser), close it with Esc, hover one control until its tooltip shows, then move the pointer off the',
      '     editor. After the six frames you answer whether the menu and the tooltip appear in the recording.',
    ] : []),
    `  Records: ${RECORD}/ (result.json, env.json, command.txt, listings.json); ${LANE_RECORD}.`,
  ];
}

// ---------------------------------------------------------------------------------------------------------------
// Analysis
// ---------------------------------------------------------------------------------------------------------------

/** Spike-clock times of the schedule's applied entries, from the spike log and the uploaded schedule. */
function appliedTimes(logFile, uploaded) {
  const out = [];
  if (!fs.existsSync(logFile)) return out;
  for (const line of fs.readFileSync(logFile, 'utf8').split(/\r?\n/)) {
    if (line === '') continue;
    const entry = JSON.parse(line);
    if (entry.event !== 'applied') continue;
    const e = uploaded.entries[entry.entryIndex];
    out.push({
      entryIndex: entry.entryIndex,
      op: e?.op ?? null,
      id: e?.id ?? null,
      scheduledSample: entry.scheduledSample,
      appliedSample: entry.appliedSample,
      spikeNs: BigInt(entry.startNs), // the block's start on the spike's steady_clock
    });
  }
  return out.sort((a, b) => a.appliedSample - b.appliedSample);
}

/** Indices [first, last] of the frames inside [aNs, bNs] (relative to originLo) for every origin in [0, spanNs]. */
function framesInside(relNs, spanNs, aNs, bNs) {
  let first = -1;
  let last = -1;
  relNs.forEach((t, i) => {
    if (t >= aNs && t + spanNs <= bNs) {
      if (first < 0) first = i;
      last = i;
    }
  });
  return first < 0 ? null : { first, last };
}

async function analyse({ mods, capture, clock, uploaded, logFile }) {
  const { video, frames, png } = mods;
  const out = { errors: [] };

  // File facts (FR-052, SC-023).
  const counted = await video.ffprobeJson(video.countFramesArgs(VIDEO));
  const stream = counted.streams?.[0] ?? {};
  const shape = await video.ffprobeJson(['-v', 'error', '-select_streams', 'v:0',
    '-show_entries', 'stream=width,height:format=duration,start_time', '-of', 'json', VIDEO]);
  const w = shape.streams?.[0]?.width;
  const h = shape.streams?.[0]?.height;
  const packets = await video.ffprobeJson(['-v', 'error', '-select_streams', 'v:0',
    '-show_entries', 'packet=pts_time', '-of', 'json', VIDEO]);
  const pts = (packets.packets ?? []).map((p) => Number(p.pts_time)).filter(Number.isFinite).sort((a, b) => a - b);
  const tFirst = capture.tFirstFrameNs === null ? null : BigInt(capture.tFirstFrameNs);
  const tQuit = capture.tQuitNs === null ? null : BigInt(capture.tQuitNs);
  const wallSeconds = tFirst !== null && tQuit !== null ? Number(tQuit - tFirst) / 1e9 : null;
  out.file = {
    width: w ?? null,
    height: h ?? null,
    frameCount: stream.nb_read_frames === undefined ? null : Number(stream.nb_read_frames),
    avgFrameRate: stream.avg_frame_rate ?? null,
    streamDuration: stream.duration ?? null,
    formatDuration: shape.format?.duration ?? null,
    formatStartTime: shape.format?.start_time ?? null,
    packets: pts.length,
    // The wall-clock length: first frame > 0 report to `q` (ffmpeg-probe.mjs). The first frame was captured up to the
    // start delay before that report, so the true length is longer by at most startDelayNs.
    wallSeconds,
    wallMethod: 'tQuitNs - tFirstFrameNs (Node hrtime); true length longer by at most startDelayNs',
    frameStats: wallSeconds !== null && stream.nb_read_frames !== undefined
      ? frames.frameStats(Number(stream.nb_read_frames), wallSeconds, FPS) : null,
  };
  if (!(w > 0 && h > 0)) throw new Error(`ffprobe gave no frame size for ${VIDEO}`);

  // One gray pass: content shares and whole-frame differences (plan §3.6, FR-083 Q12).
  const shares = { frames: 0, black: 0, uniform: 0 };
  const diffs = [];
  let prev = null;
  const gray = await video.decodeFrames(VIDEO, { pixFmt: 'gray', w, h }, (frame) => {
    const c = frames.classifyFrame(frame);
    shares.frames++;
    if (c.black) shares.black++;
    if (c.uniform) shares.uniform++;
    diffs.push(prev === null ? null : frames.frameDiff(prev, frame.data));
    prev = frame.data;
  });
  out.contentShares = shares;
  out.measuredNotBlack = shares.frames > 0 && shares.black === 0 && shares.uniform === 0;

  // Frame times relative to the file's first frame.
  let relNs;
  if (pts.length === gray.frames) {
    relNs = pts.map((t) => Math.round((t - pts[0]) * 1e9));
    out.frameTimes = 'video packet pts (ffprobe packet=pts_time), relative to the first';
  } else {
    relNs = diffs.map((_d, i) => Math.round((i * 1e9) / FPS));
    out.frameTimes = `index / ${FPS} (packet count ${pts.length} != decoded frames ${gray.frames})`;
  }

  // Change times on the video's Node-clock timeline (FR-008), and the two intervals.
  const applied = appliedTimes(logFile, uploaded);
  const noteOn = applied.find((a) => a.op === 'note_on');
  const changes = applied.filter((a) => a.op === 'param');
  const originLo = BigInt(capture.tSpawnNs);
  const spanNs = tFirst === null ? null : Number(tFirst - originLo);
  const toRel = (spikeNs) => Number(spikeNs - clock.offsetNs - originLo); // spike -> Node -> relative to originLo
  out.timeline = {
    clockDomain: 'Node process.hrtime.bigint() ns; spike times converted with the FR-008 offset (spike minus Node)',
    originLoNs: String(originLo),
    originHiNs: tFirst === null ? null : String(tFirst),
    originSpanNs: spanNs,
    originMethod: 'the first frame in the file was captured between ffmpeg spawn and its first frame > 0 report',
    appliedEntries: applied.length,
    changes: changes.length,
  };
  if (!noteOn || changes.length === 0 || spanNs === null) {
    out.errors.push('no note_on / param applied lines in the spike log, or no first frame: intervals not placed');
  } else {
    const noChange = framesInside(relNs, spanNs, toRel(noteOn.spikeNs), toRel(changes[0].spikeNs));
    const moving = framesInside(relNs, spanNs, toRel(changes[0].spikeNs),
      toRel(changes[changes.length - 1].spikeNs + MOVING_TAIL_NS));
    out.noChangeInterval = noChange && {
      ...noChange,
      fromNoteOnToFirstChangeSeconds: Number(changes[0].spikeNs - noteOn.spikeNs) / 1e9,
      framesSeconds: (relNs[noChange.last] - relNs[noChange.first]) / 1e9,
    };
    out.movingInterval = moving && {
      ...moving,
      framesSeconds: (relNs[moving.last] - relNs[moving.first]) / 1e9,
    };
    if (!noChange || noChange.last <= noChange.first) {
      out.errors.push('the no-change interval holds fewer than two frames: no threshold');
    } else if (!moving || moving.last <= moving.first) {
      out.errors.push('the moving interval holds fewer than two frames: no identical share');
    } else {
      const threshold = frames.calibrateThreshold(diffs.slice(noChange.first + 1, noChange.last + 1));
      out.threshold = threshold;
      out.identicalShare = frames.identicalShare(diffs.slice(moving.first + 1, moving.last + 1), threshold);
      out.movingIntervalAtLeast10s = out.movingInterval.framesSeconds >= MIN_MOVING_SECONDS;
    }
  }

  // Six frames at 0 % to 100 % of the file's duration, as PNG (rgb24 pass, the whole frame).
  const lastRel = relNs[relNs.length - 1];
  const wanted = new Map();
  for (const percent of SIX_PERCENTS) {
    const target = (lastRel * percent) / 100;
    let best = 0;
    relNs.forEach((t, i) => { if (Math.abs(t - target) < Math.abs(relNs[best] - target)) best = i; });
    wanted.set(percent, best);
  }
  const byIndex = new Map([...wanted].map(([percent, index]) => [index, percent]));
  const sixDir = `${MEDIA}/six-frames`;
  fs.mkdirSync(sixDir, { recursive: true });
  const six = [];
  await video.decodeFrames(VIDEO, { rect: { x: 0, y: 0, w, h }, pixFmt: 'rgb24' }, (frame) => {
    if (!byIndex.has(frame.index)) return;
    const rgba = new Uint8Array(w * h * 4);
    for (let i = 0, j = 0; i < frame.data.length; i += 3, j += 4) {
      rgba[j] = frame.data[i];
      rgba[j + 1] = frame.data[i + 1];
      rgba[j + 2] = frame.data[i + 2];
      rgba[j + 3] = 255;
    }
    for (const [percent, index] of wanted) {
      if (index !== frame.index) continue;
      const file = `${sixDir}/frame-${String(percent).padStart(3, '0')}pct.png`;
      fs.writeFileSync(file, png.encodePng(rgba, w, h));
      six.push({ percent, index, seconds: relNs[index] / 1e9, file });
    }
  });
  out.sixFrames = six.sort((a, b) => a.percent - b.percent);
  return out;
}

/** The user's judgement of each frame (plan §3.6: theirs, never inferred from the metrics). */
async function askSixFrames(six) {
  if (fs.existsSync(L1_REFERENCE_DIR)) {
    console.log(`For comparison, L1's PrintWindow captures of the same editor are in ${L1_REFERENCE_DIR}.`);
  }
  for (const f of six) {
    let answer = null;
    for (let tries = 0; tries < 3 && answer === null; tries++) {
      const a = String(await lane.ask(`Frame at ${f.percent} % (${f.file}): ${ANSWERS.join(' / ')}? `)).trim().toLowerCase();
      if (ANSWERS.includes(a)) answer = a;
    }
    f.answer = answer ?? 'unanswered';
    f.answeredBy = 'the user';
  }
  return six;
}

/**
 * FR-055 (ddagrab): the user looks at the interaction in the file and answers whether the menu and the tooltip
 * appear. The file's time 0 is its first frame, captured between ffmpeg's spawn and its first frame > 0 report, so
 * the interaction's place in the file is given from the latest origin (a lower bound) and widened by the start delay.
 */
async function askFr055(interaction, capture) {
  const first = capture?.tFirstFrameNs ? BigInt(capture.tFirstFrameNs) : null;
  const slack = capture?.startDelayNs ? Number(capture.startDelayNs) / 1e9 : 0;
  let videoSeconds = null;
  if (interaction && first !== null) {
    const from = Math.max(0, Number(interaction.fromNs - first) / 1e9);
    const to = Number(interaction.toNs - first) / 1e9 + slack;
    videoSeconds = [Number(from.toFixed(1)), Number(to.toFixed(1))];
  }
  const where = videoSeconds ? `between ${videoSeconds[0]} s and ${videoSeconds[1]} s` : 'during the change series';
  console.log(`FR-055: open ${VIDEO} in a player and look ${where} of the recording.`);
  const choose = async (question) => {
    for (;;) {
      const a = String(await lane.ask(`${question} (yes / no) `)).trim().toLowerCase();
      if (a === 'yes' || a === 'y') return 'yes';
      if (a === 'no' || a === 'n') return 'no';
    }
  };
  return {
    videoSeconds,
    interaction: interaction && { fromNs: String(interaction.fromNs), toNs: String(interaction.toNs) },
    menu: await choose('Does the option menu (the dropdown list) appear in the recording?'),
    tooltip: await choose('Does the tooltip appear in the recording?'),
    answeredBy: 'the user (FR-055); the agent claims nothing from the metrics',
  };
}

// ---------------------------------------------------------------------------------------------------------------
// Run
// ---------------------------------------------------------------------------------------------------------------

function envFields(p, loadResult) {
  const binary = path.join(p.bundle, 'Contents', 'x86_64-win', path.basename(p.bundle));
  const stat = (f) => (fs.existsSync(f) ? { path: f, size: fs.statSync(f).size, mtime: fs.statSync(f).mtime.toISOString() } : { path: f, absent: true });
  const firstLine = (exe) => execFileSync(exe, ['-hide_banner', '-version'], { encoding: 'utf8', windowsHide: true }).split(/\r?\n/)[0];
  return {
    gitHead: execFileSync('git', ['rev-parse', 'HEAD'], { cwd: repoRoot, encoding: 'utf8' }).trim(),
    module: stat(binary),
    classId: p.stepsJson.uid ?? null,
    pluginVersion: loadResult?.classInfo?.version ?? null,
    windowsBuild: os.release(),
    node: process.version,
    spikeExe: stat(p.spike),
    ffmpeg: { path: p.ffmpeg, version: firstLine(p.ffmpeg) },
    ffprobe: { path: p.ffprobe, version: firstLine(p.ffprobe) },
  };
}

async function realRun(p) {
  const { driver, launchEnv, ffmpegProbe, windowRect, clock: clockMod } = p.mods;
  await lane.confirmOrExit(`FFmpeg is installed, and you will keep the editor window uncovered and not minimised${GRABBER === 'ddagrab' ? ' on the main monitor' : ''}${CROP ? ', never moving or resizing it,' : ''} for about 2 minutes (never opening the preset browser). Start?`);
  const confirmedAt = new Date().toISOString();
  const command = ['node', ...process.argv.slice(1)].map((a) => (/\s/.test(a) ? `"${a}"` : a)).join(' ');

  const before = await lane.listingsBefore();
  fs.mkdirSync(MEDIA, { recursive: true });

  const failures = [];
  const run = { ok: false };
  const vars = {};
  let spawned;
  let stray = 0;
  let capturePromise = null;
  let releaseDuring = () => {};
  const duringDone = new Promise((resolve) => { releaseDuring = resolve; });
  let captureResult = null;
  let interaction = null; // FR-055 (ddagrab): Node-clock start and end of the menu-and-hover step
  let crop = null; // --crop: { title, before, region, after, unchanged }
  let clock = null;
  let steps = null;
  let cleanup = null;

  const finishCapture = async () => {
    if (capturePromise === null || captureResult !== null) return;
    releaseDuring();
    try {
      captureResult = await capturePromise;
    } catch (err) {
      captureResult = { errors: [{ stage: 'ffmpegCapture', message: err.message }] };
    }
    if (crop !== null) {
      try {
        crop.after = windowRect.measureWindow(crop.title);
        crop.unchanged = JSON.stringify(crop.after) === JSON.stringify(crop.before);
      } catch (err) {
        crop.after = { error: err.message };
        crop.unchanged = false;
      }
    }
  };

  try {
    spawned = await driver.launchSpike({
      exe: p.spike,
      steps: p.stepsJson,
      recordDir: MEDIA,
      onStray: (bytes) => { stray += bytes.length; },
    });
    run.ready = spawned.ready;
    run.args = spawned.launch.args;
    const exited = new Promise((resolve) => spawned.child.once('exit', (code, signal) => resolve({ code, signal })));

    // FR-008: clock_sync x 50 at the start of the run.
    const exchanges = [];
    for (let i = 0; i < CLOCK_EXCHANGES; i++) {
      const t0 = process.hrtime.bigint();
      const r = await spawned.client.call('clock_sync', { t0: String(t0) });
      const t1 = process.hrtime.bigint();
      exchanges.push({ t0, s: BigInt(r.s), t1 });
    }
    clock = { exchanges: exchanges.length, ...clockMod.calibrate(exchanges) };

    // The recorder hook: the "Recorder ready?" pause starts the capture; `stop` waits for it to end.
    const prompt = async (text) => {
      if (GRABBER === 'ddagrab' && text === p.fr055.text) {
        // As L2: shown only after the no-change interval and the first change, with the guidance; timed.
        const target = vars.schedule.baseSample + p.fr055.firstChangeOffset + NO_CHANGE_SECONDS * p.fr055.sampleRate;
        for (;;) {
          const stats = await spawned.client.call('process_stats', {});
          if (stats.currentSample >= target) break;
          await new Promise((resolve) => setTimeout(resolve, 100));
        }
        console.log('FR-055: open one parameter option menu (a dropdown; never the preset browser), close it with Esc,');
        console.log('then hover one control until its tooltip shows, then move the pointer off the editor.');
        const fromNs = process.hrtime.bigint();
        const answer = await lane.ask(`${text} `);
        interaction = { fromNs, toNs: process.hrtime.bigint() };
        return answer;
      }
      if (text !== p.recorderText) return lane.ask(`${text} `);
      const title = vars.window?.title;
      if (typeof title !== 'string' || title === '') throw new Error('window_info gave no window title');
      let region = null;
      if (CROP) {
        const before = windowRect.measureWindow(title);
        crop = { title, before, region: null, after: null, unchanged: null };
        region = windowRect.regionOnMonitor(before);
        crop.region = region;
      }
      let started;
      const startedPromise = new Promise((resolve) => { started = resolve; });
      capturePromise = ffmpegProbe.ffmpegCapture({
        title,
        outPath: VIDEO,
        minSeconds: MIN_SECONDS,
        ffmpegExe: p.ffmpeg,
        grabber: GRABBER,
        outputIdx: OUTPUT_IDX,
        region,
        during: () => { started(); return duringDone; },
      });
      await Promise.race([
        startedPromise,
        capturePromise.then((r) => {
          throw new Error(`ffmpeg ended before its first frame: ${JSON.stringify(r.errors)}`);
        }),
      ]);
      console.log(GRABBER === 'ddagrab'
        ? `Recording monitor ${OUTPUT_IDX} (${region ? `the "${title}" client rectangle ${JSON.stringify(region)}` : `"${title}" on it`}) to ${VIDEO}.`
        : `Recording "${title}" to ${VIDEO}.`);
      return 'ffmpeg recording (answered by the lane)';
    };
    const client = {
      call: async (method, params, opts) => {
        if (method === 'stop') await finishCapture();
        return spawned.client.call(method, params, opts);
      },
    };
    const driverLog = `${MEDIA}/driver-log.jsonl`;
    const result = await driver.runSteps(p.stepsJson, {
      client,
      prompt,
      vars,
      log: (entry) => fs.appendFileSync(driverLog, `${JSON.stringify(bigintsToStrings({ t: Date.now(), ...entry }))}\n`),
      modulePath: spawned.launch.modulePath,
      appData: spawned.launch.appData,
    });
    steps = result.records;
    const exit = await Promise.race([exited, new Promise((resolve) => setTimeout(() => resolve(null), 30_000))]);
    if (exit === null) throw new Error('the spike did not exit within 30 s after stop');
    run.exitCode = exit.code;
    run.ok = exit.code === 0;
  } catch (err) {
    run.error = { name: err.name, message: err.message, code: err.code, data: err.data };
    failures.push(`run: ${err.message}`);
  } finally {
    if (spawned && spawned.child.exitCode === null) spawned.child.kill();
    await finishCapture();
    if (spawned) {
      spawned.client.close();
      run.exitCode ??= spawned.child.exitCode;
      run.strayStdoutBytes = stray;
      // As lane-common withLaunchEnv: the spike removes its probe root; a marker-guarded leftover is deleted here.
      const probeRoot = spawned.launch.probeRoot;
      cleanup = { removedBySpike: launchEnv.checkRemoved(probeRoot), deletedByLauncher: false, leftInPlace: false };
      if (!cleanup.removedBySpike) {
        if (fs.existsSync(path.join(probeRoot, launchEnv.MARKER))) {
          fs.rmSync(probeRoot, { recursive: true, force: true });
          cleanup.deletedByLauncher = true;
        } else {
          cleanup.leftInPlace = true;
        }
      }
    }
  }
  const after = await lane.listingsAfter(before);
  lane.writeRecord(`${RECORD}/listings.json`, { before, after });
  if (after.outcome === 'changed') failures.push('FR-013: a protected root changed');
  if (cleanup?.leftInPlace) failures.push('FR-012: the probe root was left without its marker');

  // Capture checks (FR-052).
  if (captureResult === null) failures.push('the capture never started');
  else {
    fs.writeFileSync(`${MEDIA}/capture.json`, `${JSON.stringify(captureResult, null, 2)}\n`);
    if ((captureResult.errors ?? []).length > 0) failures.push(`ffmpegCapture: ${JSON.stringify(captureResult.errors)}`);
    if (crop !== null && crop.unchanged !== true) {
      failures.push(`--crop: the window moved, resized or vanished during the capture: before ${JSON.stringify(crop.before)}, after ${JSON.stringify(crop.after)}`);
    }
    if (captureResult.exitCode !== 0) failures.push(`ffmpeg exited ${captureResult.exitCode}`);
  }

  // SC-034: the seed file before and after.
  const seedAfter = vars.appdataBeforeStop?.updateState ?? null;
  const seed = spawned ? {
    path: spawned.launch.seedPath,
    content: spawned.launch.seedContent,
    sha256Before: spawned.launch.seedSha256,
    after: seedAfter,
    equal: seedAfter !== null && typeof seedAfter === 'object' && seedAfter.sha256 === spawned.launch.seedSha256,
  } : null;
  if (seed && !seed.equal) failures.push('SC-034: the seeded update_state.json changed or is absent at the snapshot');

  // Analysis and the user's six-frame answer (and, for ddagrab, the FR-055 answers).
  let analysis = null;
  let fr055 = null;
  const uploaded = steps?.find((r) => r.kind === 'schedule')?.params;
  if (captureResult !== null && fs.existsSync(VIDEO) && clock !== null && uploaded) {
    try {
      analysis = await analyse({ mods: p.mods, capture: captureResult, clock, uploaded, logFile: `${MEDIA}/spike-log.jsonl` });
      for (const e of analysis.errors) failures.push(`analysis: ${e}`);
      await askSixFrames(analysis.sixFrames);
      if (GRABBER === 'ddagrab') fr055 = await askFr055(interaction, captureResult);
    } catch (err) {
      failures.push(`analysis: ${err.message}`);
    }
  } else {
    failures.push('analysis skipped: no video, no clock calibration or no uploaded schedule');
  }
  const sixAnswers = analysis?.sixFrames?.map((f) => f.answer) ?? [];
  const allEditor = sixAnswers.length === SIX_PERCENTS.length && sixAnswers.every((a) => a === 'editor');

  const loadResult = steps?.find((r) => r.kind === 'call' && r.method === 'load')?.result;
  const capture = captureResult && {
    ffmpeg: captureResult.ffmpeg,
    args: captureResult.args,
    grabber: captureResult.grabber ?? GRABBER,
    outputIdx: captureResult.outputIdx ?? null,
    region: captureResult.region ?? null,
    title: captureResult.title,
    startDelayMs: captureResult.startDelayMs ?? null,
    startDelayNs: captureResult.startDelayNs ?? null,
    tSpawnNs: captureResult.tSpawnNs ?? null,
    tFirstFrameNs: captureResult.tFirstFrameNs ?? null,
    tQuitNs: captureResult.tQuitNs ?? null,
    progressFrames: captureResult.frames ?? null,
    droppedFrames: captureResult.dropFrames ?? null,
    duplicatedFrames: captureResult.dupFrames ?? null,
    progressReports: captureResult.records?.length ?? 0,
    endedWithProgressEnd: captureResult.endedWithProgressEnd ?? null,
    exitCode: captureResult.exitCode ?? null,
    killed: captureResult.killed ?? null,
    errors: captureResult.errors ?? [],
  };
  const result = bigintsToStrings({
    lane: 'L3',
    probe: 'P1-15',
    grabber: GRABBER,
    steps: rel(STEPS),
    wavOverride: WAV,
    confirmedAt,
    run,
    probeRoot: cleanup,
    window: vars.window ?? null,
    editor: vars.editor ?? null,
    pauses: steps?.filter((r) => r.kind === 'pause').map((r) => ({ text: r.text, answer: r.answer })) ?? [],
    clock: clock && { ...clock, domain: 'offset = spike steady_clock minus Node hrtime, ns (FR-008)' },
    capture,
    analysis,
    fr052: {
      measuredNotBlack: analysis?.measuredNotBlack ?? null,
      sixFramesAllEditor: allEditor,
      editorContentVisible: analysis?.measuredNotBlack === true && allEditor,
    },
    fr055,
    crop,
    seed,
    listingsOutcome: after.outcome,
    media: [VIDEO, WAV, `${MEDIA}/spike-log.jsonl`, `${MEDIA}/spike-stderr.txt`, `${MEDIA}/driver-log.jsonl`,
      `${MEDIA}/capture.json`,
      ...(analysis?.sixFrames ?? []).map((f) => f.file)].map(fileRef),
    failures,
  });
  lane.writeRecord(`${RECORD}/result.json`, result);
  lane.writeRecord(`${RECORD}/command.txt`, `${command}\n`);
  try {
    lane.writeRecord(`${RECORD}/env.json`, envFields(p, loadResult));
  } catch (err) {
    failures.push(`env.json: ${err.message}`);
  }

  const a = analysis ?? {};
  const md = [
    `# Lane L3: FFmpeg ${GRABBER === 'gdigrab' ? 'window' : `${GRABBER} (monitor ${OUTPUT_IDX}${CROP ? ', editor rectangle' : ''})`} capture`,
    '',
    `- **Confirmed by the user:** ${confirmedAt}`,
    `- **Command:** \`${command}\``,
    `- **Step file:** \`${rel(STEPS)}\` (process_start WAV moved to \`${WAV}\`)`,
    `- **Spike:** exit ${run.exitCode ?? 'none'}${run.error ? `, error: ${run.error.message}` : ''}; probe root ${cleanup ? JSON.stringify(cleanup) : 'n/a'}`,
    `- **FR-013 listings:** \`${RECORD}/listings.json\`, outcome **${after.outcome}**`,
    `- **Clock (FR-008):** ${clock ? `${clock.exchanges} exchanges, offset ${clock.offsetNs} ns, smallest round trip ${clock.minRttNs} ns, bound ${clock.boundNs} ns` : 'not calibrated'}`,
    `- **Capture:** start delay ${capture?.startDelayMs ?? 'n/a'} ms; dropped ${capture?.droppedFrames ?? 'n/a'}, duplicated ${capture?.duplicatedFrames ?? 'n/a'}; ffmpeg exit ${capture?.exitCode ?? 'n/a'}`,
    `- **File:** ${a.file ? `${a.file.frameCount} frames, ${a.file.avgFrameRate} fps, duration ${a.file.formatDuration ?? a.file.streamDuration} s, ${a.file.width} x ${a.file.height}; wall clock ${a.file.wallSeconds} s` : 'n/a'}`,
    `- **contentShares:** ${a.contentShares ? JSON.stringify(a.contentShares) : 'n/a'}`,
    `- **Identical-frame share (moving interval, FR-083 Q12):** ${a.identicalShare ?? 'n/a'} over ${a.movingInterval ? `${a.movingInterval.framesSeconds} s` : 'n/a'}; threshold ${a.threshold ?? 'n/a'} from a ${a.noChangeInterval ? `${a.noChangeInterval.framesSeconds} s` : 'n/a'} no-change interval`,
    `- **Six frames (the user's answers):** ${(a.sixFrames ?? []).map((f) => `${f.percent} %: ${f.answer}`).join('; ') || 'n/a'}`,
    `- **FR-052 editor content visible:** ${result.fr052.editorContentVisible} (measured not black: ${result.fr052.measuredNotBlack}; all six "editor": ${allEditor})`,
    ...(GRABBER === 'ddagrab'
      ? [`- **FR-055:** menu ${fr055?.menu ?? 'n/a'}, tooltip ${fr055?.tooltip ?? 'n/a'}${fr055?.videoSeconds ? ` (interaction at ${fr055.videoSeconds[0]} s to ${fr055.videoSeconds[1]} s of the file)` : ''}`]
      : []),
    ...(CROP
      ? [`- **Crop (--crop):** client rectangle ${crop?.region ? JSON.stringify(crop.region) : 'n/a'} on monitor ${OUTPUT_IDX} (physical pixels, window dpi ${crop?.before?.dpi ?? 'n/a'}); unchanged after the capture: ${crop?.unchanged ?? 'n/a'}`]
      : []),
    `- **SC-034 seed unchanged:** ${seed ? seed.equal : 'n/a'}`,
    `- **Record:** \`${RECORD}/result.json\`, \`env.json\`, \`command.txt\`; media under \`${MEDIA}\` (paths, sizes, SHA-256 in result.json)`,
    '',
    '## Verdict',
    '',
    failures.length === 0 ? 'Every step completed.' : failures.map((f) => `- ${f}`).join('\n'),
    '',
  ].join('\n');
  lane.writeRecord(LANE_RECORD, md);
  console.log(`Wrote ${RECORD}/ and ${LANE_RECORD}.`);
  for (const f of failures) console.log(`FAILED: ${f}`);
  return failures.length === 0 ? 0 : 1;
}

async function main(argv) {
  const { dryRun } = lane.parseLaneArgs(LANE_ARGS);
  const p = await prepare();
  for (const l of planLines(p)) console.log(l);
  if (dryRun) {
    if (p.missing.length > 0) console.log(`Missing (the real run refuses until present):\n  ${p.missing.join('\n  ')}`);
    console.log(`Dry run: modules imported, ${rel(STEPS)} validated with the WAV override. Nothing spawned.`);
    return 0;
  }
  if (p.missing.length > 0) {
    console.log(`Missing, so the lane cannot run:\n  ${p.missing.join('\n  ')}`);
    return 1;
  }
  return realRun(p);
}

main(process.argv.slice(2)).then(
  (code) => { process.exitCode = code; },
  (err) => { console.error(err.message); process.exitCode = 2; },
);
